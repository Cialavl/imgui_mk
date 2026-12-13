#include "frame_stats.h"
#include "vulkan_private.h"
#include <cstdarg>

namespace mkui_native {
namespace {

// 控制台、管道或文件的写入可能长时间阻塞。生产者仅复制已格式化的定长记录，
// 永远不在队列锁内操作流，也不保留窗口、帧或调用方字符串的指针。
struct FrameLog {
	struct Line {
		std::FILE* stream;
		char text[640];
	};
	std::array<Line, 512> lines;
	std::mutex mutex;
	std::condition_variable pending;
	std::size_t head{}, count{};
	uint64_t dropped{};
	bool stopping{};
	std::thread worker{[this] { write(); }};

	~FrameLog() {
		{ std::lock_guard lock(mutex); stopping = true; }
		pending.notify_one();
		worker.join();
	}

	void push(const Line& line) {
		std::lock_guard lock(mutex);
		if (count == lines.size()) { ++dropped; return; }
		lines[(head + count) % lines.size()] = line;
		if (++count == 1) pending.notify_one();
	}

	void write() {
		std::unique_lock lock(mutex);
		for (;;) {
			pending.wait(lock, [&] { return count || stopping; });
			if (!count) break;
			const auto line = lines[head];
			head = (head + 1) % lines.size();
			--count;
			lock.unlock();
			const auto begin = seconds();
			std::fputs(line.text, line.stream);
			if (line.stream == stdout) std::fflush(stdout);
			const auto elapsed = seconds() - begin;
			if (elapsed > .004)
				std::fprintf(stderr, "[mkui] write-log=%.3fms at=%.6f\n", elapsed * 1000, begin);
			lock.lock();
		}
		lock.unlock();
		if (dropped) std::fprintf(stderr, "[mkui] dropped-logs=%llu\n", dropped);
	}
};

// 先于 UI 引擎构造，最后排空。未启用诊断时不分配队列，也不启动线程。
std::once_flag startLog;
std::unique_ptr<FrameLog> frameLog;
}

void frameStat(std::FILE* stream, const char* format, ...) noexcept {
	try {
		std::call_once(startLog, [] { frameLog = std::make_unique<FrameLog>(); });
		FrameLog::Line line{stream};
		va_list args;
		va_start(args, format);
		const int size = std::vsnprintf(line.text, sizeof(line.text), format, args);
		va_end(args);
		if (size < 0) return;
		if (size >= sizeof(line.text)) line.text[sizeof(line.text) - 2] = '\n';
		frameLog->push(line);
	} catch (...) {
		// 诊断资源不可用时不影响窗口的生命周期。
	}
}

namespace {
struct Scheduler {
	std::mutex mutex;
	std::condition_variable changed;
	std::vector<Renderer*> windows;
	std::size_t start{};
	bool stopping{};
	std::thread thread, maintenance, creation;
	std::condition_variable maintenanceRequested, creationRequested;

	Scheduler() : thread([this] { run(); }) {}
	~Scheduler() {
		{ std::lock_guard lock(mutex); stopping = true; }
		changed.notify_all();
		creationRequested.notify_one();
		maintenanceRequested.notify_one();
		if (creation.joinable()) creation.join();
		if (maintenance.joinable()) maintenance.join();
		thread.join();
	}
	void run();
	void prepare(bool creating);
};

template<class T>
std::shared_ptr<T> sharedInstance() {
	// Only the SDL thread acquires/releases these references.
	static std::weak_ptr<T> weak;
	auto existing = weak.lock();
	if (existing) return existing;
	auto result = std::make_shared<T>();
	weak = result;
	return result;
}

enum class Job { None, Resize, Destroy };

enum class State { Queued, Preparing, Active, Draining, Recovering, SurfaceLost, Failed, Closing, Released };

void logFrame(const FramePacket& frame, uint64_t dropped, const Target& target) {
	frameStat(stderr, "[mkui][%llu] present-request=%llu binding=%llu epoch=%llu chain=%llu geometry=%zu textures=%zu replaced=%llu "
		"build=%.2fms snapshot=%.2fms queue=%.2fms acquire=%.2fms record=%.2fms submit=%.2fms present=%.3fms input=%.3fms dispatch=%.3fms at=%.6f retired=%zu slots=%zu\n",
		frame.window, frame.serial, frame.binding, frame.epoch, frame.chain,
		frame.vertices.size() * sizeof(ImDrawVert) + frame.indices.size() * sizeof(ImDrawIdx)
		+ frame.commands.size() * sizeof(Draw), frame.textureBytes, dropped,
		frame.buildBegin ? (frame.snapshotBegin - frame.buildBegin) * 1000 : 0,
		frame.snapshotBegin ? (frame.published - frame.snapshotBegin) * 1000 : 0,
		(frame.taken - frame.published) * 1000, (frame.acquired - frame.taken) * 1000,
		(frame.recorded - frame.acquired) * 1000, (frame.submitted - frame.recorded) * 1000,
		(frame.presented - frame.submitted) * 1000, frame.input ? (frame.presented - frame.input) * 1000 : 0,
		frame.input ? (frame.dispatched - frame.input) * 1000 : 0, frame.presented, target.retired.size(),
		static_cast<std::size_t>(std::ranges::count_if(target.slots, [](auto& slot) { return slot.pending; })));
}
}

struct Renderer {
	std::shared_ptr<Device> device = sharedInstance<Device>();
	SDL_Window* window{};
	VkSurfaceKHR surface{};
	std::unique_ptr<Target> target;
	TextureVersions versions;
	std::shared_ptr<Scheduler> scheduler;
	uint64_t id{}, binding{1}, serial{};
	std::atomic_uint64_t epoch{};
	bool visible = true, closing = false;
	int width{}, height{};
	std::atomic<State> state{State::Active};
	std::atomic<VkPresentModeKHR> mode{VK_PRESENT_MODE_MAX_ENUM_KHR};
	std::atomic_uint64_t dropped{}, lastPresented{};
	std::optional<FramePacket> latest;
	double retry{}, collectAt{};
	double delay = .002;
	Job job{};

	double backoff() {
		const double next = seconds() + delay;
		delay = std::min(.032, 2 * delay);
		return next;
	}
	bool initialized = false;

	void prepareTarget(int w, int h) {
		if (device->lost) throw VulkanError(VK_ERROR_DEVICE_LOST);
		try {
			const auto begin = device->stats ? seconds() : 0;
			target->init(surface);
			if (device->stats) frameStat(stderr, "[mkui][%llu] target init=%.3fms at=%.6f\n",
				id, (seconds() - begin) * 1000, begin);
			if (!target->resize(w, h, true))
				throw std::runtime_error("initial swapchain extent unavailable");
		} catch (const VulkanError& e) {
			if (e.result == VK_ERROR_DEVICE_LOST) device->lost = true;
			throw;
		}
		mode = target->mode.load();
	}

	void createTarget(bool prepareAsync = false) {
		auto& d = *device;
		if (surface) SDL_Vulkan_DestroySurface(d.instance, surface, nullptr);
		surface = {};
		if (!d.calls.surface(window, d.instance, nullptr, &surface)) throw std::runtime_error(SDL_GetError());
		if (!d.handle) d.select(surface);
		if (d.lost) throw VulkanError(VK_ERROR_DEVICE_LOST);
		SDL_GetWindowSizeInPixels(window, &width, &height);
		target = std::make_unique<Target>(d);
		if (prepareAsync) state = State::Queued;
		else prepareTarget(width, height);
	}

	~Renderer() {
		target.reset();
		if (initialized) versions.detach();
		if (surface) SDL_Vulkan_DestroySurface(device->instance, surface, nullptr);
	}

	// One submitter for all windows. A retry never keeps a pointer to ImGui data.
	bool draw(FramePacket& frame) {
		if (!frame.taken) frame.taken = seconds();
		try {
			if (!target->render(frame, epoch)) return false;
			mode = target->mode.load();
			lastPresented = frame.serial;
			if (device->stats) logFrame(frame, dropped, *target);
		} catch (const VulkanError& e) {
			if (e.result == VK_ERROR_OUT_OF_DATE_KHR) { target->rebuild = true; return false; }
			if (e.result == VK_ERROR_SURFACE_LOST_KHR) {
				std::fprintf(stderr, "[mkui][%llu] surface lost, retiring chain %llu\n", id, target->generation);
				state = State::Draining;
				return true;
			}
			if (e.result == VK_ERROR_DEVICE_LOST) device->lost = true;
			throw;
		}
		return true;
	}

	void updateExtent(bool shown, int w, int h) {
		if (visible == shown && width == w && height == h) return;
		++epoch;
		retry = 0;
		delay = .002;
		visible = shown;
		width = w;
		height = h;
		if (latest) { ++dropped; latest.reset(); }
	}
};

namespace {
// 新浮窗首次建链与活动窗口的重建、回收分开执行，避免浮窗阻塞主窗调尺寸。
// 首次建链独占 Preparing 目标，维护线程只处理调度线程移交的非空 job。
// 二者均不接触 SDL、ImGui 或提交队列。UI 仍可替换 latest，返回后调度线程重查请求。
void Scheduler::prepare(bool creating) {
	auto& requested = creating ? creationRequested : maintenanceRequested;
	std::unique_lock lock(mutex);
	std::size_t next{};
	while (!stopping) {
		Renderer* selected = nullptr;
		for (std::size_t i = 0; i < windows.size(); ++i) {
			auto pos = (next + i) % windows.size();
			auto* r = windows[pos];
			if (creating ? r->state != State::Queued : r->job == Job::None) continue;
			selected = r;
			next = pos + 1;
			break;
		}
		if (!selected) {
			requested.wait(lock);
			continue;
		}
		auto& r = *selected;
		const auto job = r.job;
		const bool resize = job == Job::Resize;
		if (resize && (r.state != State::Active || !r.latest || !r.visible)) {
			r.job = Job::None;
			changed.notify_all();
			continue;
		}
		if (creating) r.state = State::Preparing;
		const int w = resize ? r.latest->width : r.width;
		const int h = resize ? r.latest->height : r.height;
		const bool sync = resize && r.latest->vsync;
		const auto epoch = r.epoch.load();
		lock.unlock();
		State result = State::Active;
		bool retry = false;
		const auto begin = r.device->stats ? seconds() : 0;
		try {
			if (job == Job::Destroy) {
				r.target.reset();
			} else if (resize) {
				if (r.device->lost) throw VulkanError(VK_ERROR_DEVICE_LOST);
				r.target->collect();
				retry = !r.target->resize(w, h, sync);
			} else {
				r.prepareTarget(w, h);
			}
		} catch (const VulkanError& e) {
			if (resize && e.result == VK_ERROR_OUT_OF_DATE_KHR) retry = true;
			else if (resize && e.result == VK_ERROR_SURFACE_LOST_KHR) result = State::Draining;
			else {
				if (e.result == VK_ERROR_DEVICE_LOST) r.device->lost = true;
				std::fprintf(stderr, "[mkui][%llu] target preparation: %s\n", r.id, e.what());
				result = State::Failed;
			}
		} catch (const std::exception& e) {
			std::fprintf(stderr, "[mkui][%llu] target preparation: %s\n", r.id, e.what());
			result = State::Failed;
		}
		if (begin && job != Job::None)
			frameStat(stderr, "[mkui][%llu] %s=%.3fms at=%.6f\n", r.id,
				resize ? "rebuild" : "destroy-target", (seconds() - begin) * 1000, begin);
		lock.lock();
		r.job = Job::None;
		if (job == Job::Destroy) {
			if (r.closing) {
				std::erase(windows, selected);
				r.state = State::Released;
			} else r.state = State::SurfaceLost;
		} else if (r.closing) {
			r.state = State::Closing;
		} else if (r.state != State::Failed) {
			r.state = result;
			r.retry = retry && r.epoch == epoch ? r.backoff() : 0;
			if (!retry) r.delay = .002;
		}
		changed.notify_all();
		if (!resize || result != State::Active) {
			lock.unlock();
			notifyUI();
			lock.lock();
		}
	}
}

void Scheduler::run() {
	std::unique_lock lock(mutex);
	while (!stopping) {
		double sleep = 0;
		bool stats = false;
		Renderer* selected = nullptr;
		for (std::size_t i = 0; i < windows.size(); ++i) {
			const auto pos = (start + i) % windows.size();
			auto* r = windows[pos];
			if (r->job != Job::None) continue;
			const auto state = r->state.load();
			const bool retiring = state == State::Closing || state == State::Draining;
			const bool drawing = state == State::Active && r->latest && r->visible;
			if (!retiring && !drawing && (state != State::Active || !r->collectAt)) continue;
			const double delay = (retiring || drawing ? r->retry : r->collectAt) - seconds();
			if (delay > 0) {
				stats |= r->device->stats;
				sleep = sleep > 0 ? std::min(sleep, delay) : delay;
				continue;
			}
			selected = r;
			start = pos + 1;
			break;
		}
		if (!selected) {
			if (sleep > 0) {
				const auto startWait = stats ? seconds() : 0;
				changed.wait_for(lock, std::chrono::duration<double>(sleep));
				if (stats && seconds() - startWait > sleep + .003)
					frameStat(stderr, "[mkui] sleep=%.3fms delay=%.3fms at=%.6f\n", sleep * 1000,
						(seconds() - startWait) * 1000, startWait);
			} else changed.wait(lock);
			continue;
		}
		auto& r = *selected;
		if (r.state == State::Closing || r.state == State::Draining || !r.latest || !r.visible) {
			// 隐藏和空闲宿主同样回收最后一批帧槽。查询 GPU 回执时不占用发布锁。
			bool idle = false;
			lock.unlock();
			const auto started = r.device->stats ? seconds() : 0;
			try { idle = !r.target || r.target->idle(); }
			catch (const VulkanError& e) {
				std::fprintf(stderr, "[mkui][%llu] release: %s\n", r.id, e.what());
				if (e.result == VK_ERROR_DEVICE_LOST) r.device->lost = true;
			}
			if (started && seconds() - started > .004)
				frameStat(stderr, "[mkui][%llu] collect=%.3fms at=%.6f\n", r.id, (seconds() - started) * 1000, started);
			lock.lock();
			r.collectAt = idle ? 0 : r.backoff();
			if (idle) r.delay = .002;
			if (r.state != State::Closing && r.state != State::Draining) continue;
			if (!idle) { r.retry = r.collectAt; continue; }
			r.latest.reset();
			r.job = Job::Destroy;
			maintenanceRequested.notify_one();
			continue;
		}
		if (!r.target->matches(r.latest->width, r.latest->height, r.latest->vsync)) {
			r.job = Job::Resize;
			maintenanceRequested.notify_one();
			continue;
		}
		auto frame = std::exchange(r.latest, std::nullopt);
		lock.unlock();
		bool complete = true;
		bool failed = false;
		const auto started = r.device->stats ? seconds() : 0;
		try { complete = r.draw(*frame); }
		catch (const std::exception& e) {
			std::fprintf(stderr, "[mkui][%llu] Vulkan submit: %s\n", r.id, e.what());
			failed = true;
		}
		if (started && !complete)
			frameStat(stderr, "[mkui][%llu] retry=%llu epoch=%llu live=%llu attempt=%.3fms at=%.6f\n",
				r.id, frame->serial, frame->epoch, r.epoch.load(), (seconds() - started) * 1000, started);
		lock.lock();
		if (r.closing) r.state = State::Closing;
		else if (failed) r.state = State::Failed;
		if (complete) r.delay = .002;
		r.collectAt = seconds() + .002;
		if (r.state == State::Active && !complete) {
			if (frame->epoch == r.epoch && !r.latest) {
				r.retry = seconds() + .002;
				r.latest = std::move(frame);
			} else ++r.dropped;
		}
		if (failed) {
			lock.unlock();
			notifyUI();
			lock.lock();
		}
	}
}
}

Renderer* createRenderer(SDL_Window* window, bool prepareAsync) {
	try {
		static uint64_t next{};
		auto r = std::make_unique<Renderer>();
		r->id = ++next;
		r->window = window;
		r->createTarget(prepareAsync);
		{
			r->versions.attach();
			r->initialized = true;
			r->scheduler = sharedInstance<Scheduler>();
			std::lock_guard lock(r->scheduler->mutex);
			auto& scheduler = *r->scheduler;
			if (!scheduler.maintenance.joinable())
				scheduler.maintenance = std::thread([&scheduler] { scheduler.prepare(false); });
			if (prepareAsync && !scheduler.creation.joinable())
				scheduler.creation = std::thread([&scheduler] { scheduler.prepare(true); });
			scheduler.windows.push_back(r.get());
			if (prepareAsync) scheduler.creationRequested.notify_one();
		}
		return r.release();
	} catch (const std::exception& e) {
		std::fprintf(stderr, "[mkui] Vulkan window: %s\n", e.what());
		return nullptr;
	}
}

bool submitFrame(Renderer* r, int width, int height, bool vsync, double inputAt, double dispatchAt, double buildBegin) {
	if (r->state != State::Active) return true;
	try {
		auto* data = ImGui::GetDrawData();
		auto frame = r->versions.capture(data, r->id);
		frame.window = r->id;
		frame.serial = ++r->serial;
		frame.input = inputAt;
		frame.dispatched = dispatchAt;
		frame.buildBegin = buildBegin;
		frame.width = width;
		frame.height = height;
		frame.vsync = vsync;
		frame.published = seconds();
		{
			std::lock_guard lock(r->scheduler->mutex);
			if (r->state != State::Active) return true;
			r->updateExtent(true, width, height);
			frame.epoch = r->epoch;
			frame.binding = r->binding;
			if (r->latest) ++r->dropped;
			r->latest = std::move(frame);
		}
		r->scheduler->changed.notify_one();
		return true;
	} catch (const std::exception& e) {
		std::fprintf(stderr, "[mkui][%llu] Vulkan frame: %s\n", r->id, e.what());
		r->state = State::Failed;
		return false;
	}
}

bool pollRenderer(Renderer* r, bool visible, int width, int height) {
	std::unique_lock lock(r->scheduler->mutex);
	const auto previous = r->epoch.load();
	r->updateExtent(visible, width, height);
	if (r->state == State::SurfaceLost && visible && width > 0 && height > 0) {
		try {
			r->state = State::Recovering;
			r->latest.reset();
			lock.unlock();
			r->createTarget();
			lock.lock();
			++r->epoch;
			r->state = State::Active;
			return true;
		} catch (const std::exception& e) {
			std::fprintf(stderr, "[mkui] surface recreation: %s\n", e.what());
			r->state = State::Failed;
		}
	}
	return previous != r->epoch;
}

// A host can gain or lose embedded content without changing its pixel extent.
void invalidateFrames(Renderer* r) {
	std::lock_guard lock(r->scheduler->mutex);
	++r->epoch;
	++r->binding;
	if (r->latest) { ++r->dropped; r->latest.reset(); }
	r->retry = 0;
}

bool rendererReady(Renderer* r) { return r->state == State::Active; }
bool rendererFailed(Renderer* r) { return r->device->lost || r->state == State::Failed; }
VkPresentModeKHR effectiveMode(Renderer* r) { return r->mode; }

bool releaseRenderer(Renderer* r, bool wait) {
	{
		auto& scheduler = *r->scheduler;
		std::unique_lock lock(scheduler.mutex);
		if (r->state != State::Released) {
			if (!r->closing) ++r->epoch;
			r->closing = true;
			if (r->state != State::Preparing) r->state = State::Closing;
			scheduler.changed.notify_all();
			if (!wait) return false;
			scheduler.changed.wait(lock, [&] { return r->state == State::Released; });
		}
	}
	if (r->device->stats) frameStat(stderr, "[mkui][%llu] released epoch=%llu replaced=%llu\n",
		r->id, r->epoch.load(), r->dropped.load());
	std::unique_ptr<Renderer> released(r);
	return true;
}

} // namespace mkui_native
