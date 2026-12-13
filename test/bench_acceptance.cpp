module;
#include "../imgui_mk/src/frame_stats.h"
#include "../imgui_mk/src/native_calls.h"
#ifdef _WIN32
#include <windows.h>
#endif
module mkui_bench;
import std;
import mkui;
import mkui_test_support;

namespace {
using namespace Mk::wg2;
using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::seconds;
using Engine = detail::WindowLayoutEngine;

struct Samples {
	std::vector<double> values;
	void add(double seconds) { values.push_back(seconds * 1e6); }
	template<class F> void time(F&& fn) {
		const auto start = Clock::now();
		fn();
		add(std::chrono::duration<double>(Clock::now() - start).count());
	}
	void report(int round, std::string_view name) {
		if (values.empty()) return;
		std::ranges::sort(values);
		auto percentile = [&](size_t p) { return values[(values.size() * p + 99) / 100 - 1]; };
		std::println("round={} name={} n={} us median={:.3f} p95={:.3f} p99={:.3f} max={:.3f}",
			round, name, values.size(), percentile(50), percentile(95), percentile(99), values.back());
		values.clear();
	}
};

struct Leaf {
	ChromeSlot chromeSlot{};
	Size hint(const Size&) const { return {4, 4}; }
	Policy policy() const { return {}; }
	void draw(const Rect&) {}
};

struct Direct {
	std::vector<Leaf> leaves;
	Engine engine;
	Samples total, measure, arrange, draw;
	explicit Direct(int n) : leaves(n) {
		engine.setOverlayLayout();
		for (auto& leaf : leaves) engine.mount(BorrowedWidget::of(leaf));
		engine.commit();
	}
	void step() {
		detail::LayoutSample sample;
		detail::layoutSample = &sample;
		total.time([&] { engine.draw({0, 0, 640, 480}); });
		detail::layoutSample = nullptr;
		measure.add(sample.measureSeconds);
		arrange.add(sample.arrangeSeconds);
		draw.add(sample.drawSeconds);
		if (sample.checks != 3 * leaves.size() || sample.arranged + sample.reused != leaves.size())
			throw std::runtime_error("unexpected mount visits");
	}
	void report(int round) {
		const auto name = std::format("direct-{}", leaves.size());
		total.report(round, name);
		measure.report(round, name + "-measure");
		arrange.report(round, name + "-arrange");
		draw.report(round, name + "-draw");
		std::println("round={} name={} checks/frame={}", round, name, 3 * leaves.size());
	}
};

// 均为 128 个节点，每加一层容器，叶节点减少一个。
struct Tree {
	using List = RuntimeList<"branch">;
	std::unique_ptr<List> root;
	Engine engine;
	Samples construct, mount, first, repeated, frame;
	void step(int depth) {
		engine.clear();
		root.reset();
		construct.time([&] {
			root = std::make_unique<List>();
			auto* node = root.get();
			for (int level = 1; level < depth; ++level) {
				auto child = std::make_unique<List>();
				auto* current = child.get();
				node->add(AnyWidget::own(std::move(child)));
				node = current;
			}
			for (int i = depth; i < 128; ++i) node->add(AnyWidget::own(std::make_unique<Leaf>()));
		});
		mount.time([&] {
			engine.mount(BorrowedWidget::of(*root));
			engine.commit();
		});
		first.time([&] { engine.draw({0, 0, 640, 480}); });
		repeated.time([&] { (void)root->hint({640, 480}); });
		frame.time([&] { engine.draw({0, 0, 640, 480}); });
	}
	void report(int round, const std::string& name) {
		construct.report(round, name + "-construct");
		mount.report(round, name + "-mount");
		first.report(round, name + "-first");
		repeated.report(round, name + "-measure");
		frame.report(round, name + "-frame");
	}
};

struct Million {
	RowHeights heights{1000000, 24};
	VirtualList<"million"> list;
	int rows{}, peak{};
	Samples seek, frame;
	Million() {
		list.heights = &heights;
		list.rowCount = heights.count();
		list.text = [&](int i) { ++rows; return std::to_string(i); };
	}
	void step(int i) {
		const int row = int((std::int64_t(i) * 7919) % 999960);
		heights.set(row, i % 2 ? 32.f : 24.f);
		seek.time([&] {
			if (heights.rowAt(heights.offset(row)) != row) throw std::runtime_error("row mismatch");
		});
		list.scrollTo = row;
		rows = 0;
		frame.time([&] { layout(list, {0, 0, 640, 480}); });
		if (rows < 1 || rows > 25) throw std::runtime_error("invalid virtual range");
		peak = std::max(peak, rows);
	}
	void report(int round) {
		seek.report(round, "million-seek");
		frame.report(round, "million-frame");
		std::println("round={} maxRows={} heightIndexBytes={}", round, peak,
			sizeof(float) * 1000000 + sizeof(double) * 1000001);
		peak = 0;
	}
};

int offline(int warmup, int seconds, int rounds) {
	wg2test::Harness h;
	wg2test::setDisplaySize({1280, 800});
	Direct tenItems(10), medium(100), large(1000);
	Tree wide, deep;
	Million logs;
	int iteration{};
	auto step = [&] {
		h.inFrame([&] {
			tenItems.step();
			medium.step();
			large.step();
			wide.step(1);
			deep.step(16);
			logs.step(++iteration);
		});
	};
	for (int r = 1; r <= rounds; ++r) {
		for (int part = 0; part < 2; ++part) {
			auto next = Clock::now();
			const auto end = next + Seconds(part ? seconds : warmup);
			while (Clock::now() < end) {
				step();
				next += std::chrono::milliseconds(10);
				std::this_thread::sleep_until(next);
			}
			int round = part ? r : 0;
			for (auto* d : {&tenItems, &medium, &large}) d->report(round);
			wide.report(round, "wide");
			deep.report(round, "deep");
			logs.report(round);
			std::fflush(stdout);
		}
	}
	return 0;
}

double cpuTime() {
#ifdef _WIN32
	FILETIME start{}, stop{}, kernel{}, user{};
	GetProcessTimes(GetCurrentProcess(), &start, &stop, &kernel, &user);
	auto value = [](FILETIME t) { return (std::uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
	return double(value(kernel) + value(user)) / 1e7;
#else
	return double(std::clock()) / CLOCKS_PER_SEC;
#endif
}

struct IdlePanel {
	decltype(Mk::ui::label(Mk::wg2::IdTag<"status">{}, "空闲采样"))::View statusView;
	Label<"status">& status;
	explicit IdlePanel(Mk::window& w) : statusView(w.mountLayout(Mk::ui::label(Mk::wg2::IdTag<"status">{}, "空闲采样"))), status(statusView.root()) { }
};

int idle(int warmup, int seconds, int rounds) {
	static std::uint64_t waits{};
	mkui_native::platformCalls.onWait = [](double, double) { ++waits; };
	auto& app = Mk::engine();
	auto handle = app.create<IdlePanel>("Idle benchmark", 640, 480);
	auto& w = *handle.getWindow();
	w.show();
	Samples message;
	double started{}, cpu{};
	std::uint64_t frame{}, count{};
	int finished{};
	auto mark = [&] {
		frame = w.frameIndex();
		count = waits;
		cpu = cpuTime();
		started = backend::Now();
	};
	std::jthread worker([&, sender = w.poster()](std::stop_token stop) {
		auto sleep = [&](double s) {
			auto end = backend::Now() + s;
			while (!stop.stop_requested() && backend::Now() < end)
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
		};
		for (int r = 1; r <= rounds && !stop.stop_requested(); ++r) {
			sleep(warmup);
			for (int stage = 0; stage < 4; ++stage) {
				if (!sender.post([&, stage] {
					if (stage % 2) w.hide(); else w.show();
				})) return;
				// 隔离显隐切换的短期重绘与稳态采样。
				const auto settle = std::min(1.5, seconds / 8.);
				sleep(settle);
				if (!sender.post(mark)) return;
				auto end = backend::Now() + seconds / 4. - settle;
				while (!stop.stop_requested() && backend::Now() < end) {
					sleep(.1);
					if (stage >= 2 && !sender.post([&, sent = backend::Now()] {
						message.add(backend::Now() - sent);
					})) return;
				}
				if (!sender.post([&, r, stage] {
					const std::string name = std::array{"idle", "hidden", "visible-post", "hidden-post"}[stage];
					auto duration = backend::Now() - started;
					std::println("round={} name={} seconds={:.3f} waits={} frames={} cpuCorePct={:.3f}", r,
						name, duration, waits - count, w.frameIndex() - frame, 100 * (cpuTime() - cpu) / duration);
					if (stage >= 2) message.report(r, name);
					else if (stage == 1 && w.frameIndex() != frame) throw std::runtime_error("hidden redraw");
					if (stage == 3) ++finished;
					std::fflush(stdout);
				})) return;
			}
		}
		(void)sender.post([&] { w.requestClose(); });
	});
	app.run();
	worker.request_stop();
	worker.join();
	mkui_native::platformCalls = {};
	return finished == rounds ? 0 : 1;
}

struct WorkspacePanel {
	decltype(Mk::ui::widget<ProgressBar<"progress">>())::View progressView;
	ProgressBar<"progress">& progress;
	decltype(Mk::ui::label(Mk::wg2::IdTag<"status">{}, "准备"))::View statusView;
	Label<"status">& status;
	explicit WorkspacePanel(Mk::window& w) : progressView(w.mountLayout(Mk::ui::widget<ProgressBar<"progress">>())), progress(progressView.root()), statusView(w.mountLayout(Mk::ui::label(Mk::wg2::IdTag<"status">{}, "准备"))), status(statusView.root()) {
		setSizeOverrides(progress, {.fixedW = 240, .fixedH = 22});
	}
};

struct WavePanel {
	std::vector<float> data = std::vector<float>(512);
	decltype(Mk::ui::widget<PlotLines<"wave">>())::View waveView;
	PlotLines<"wave">& wave;
	explicit WavePanel(Mk::window& w) : waveView(w.mountLayout(Mk::ui::widget<PlotLines<"wave">>())), wave(waveView.root()) {
		wave.scaleMin = -1;
		wave.scaleMax = 1;
		wave.values = &data;
		wave.size = {0, 120};
		w.setContinuousRendering(true);
		w.setFrameLimit(60);
		w.onFrame([this, &w] {
			const float phase = float(w.frameIndex() % 120) * .05f;
			for (int i = 0; i < 512; ++i) data[i] = std::sin(i * .1f + phase);
		});
	}
};

struct Updates {
	detail::LayoutSample sum;
	std::uint64_t n{}, text{};
	Samples intervals;
	void add(const detail::LayoutSample& stats, double delta) {
		++n;
		sum.dirty += stats.dirty;
		sum.measures += stats.measures;
		sum.arranged += stats.arranged;
		sum.reused += stats.reused;
		sum.hits += stats.hits;
		text += detail::takeTextMeasureMisses();
		intervals.add(delta);
	}
	void report(int round, std::string_view name) {
		if (!n) return;
		auto rate = [&](std::uint64_t count) { return double(count) / n; };
		std::println("round={} name={} n={} dirty={:.3f} measures={:.3f} arranged={:.3f} reused={:.3f} hits={:.3f} text={:.3f}",
			round, name, n, rate(sum.dirty), rate(sum.measures), rate(sum.arranged), rate(sum.reused), rate(sum.hits), rate(text));
		intervals.report(round, name);
		*this = {};
	}
};

// 只记录本进程的窗口事件数量。便于区分驱动耗时、事件泵和外部窗口交互。
struct WindowActivity {
	std::atomic<unsigned> moved{}, resized{}, exposed{}, focus{}, visibility{};
	WindowActivity() {
		if (!SDL_AddEventWatch(observe, this)) throw std::runtime_error(SDL_GetError());
	}
	~WindowActivity() {
		if (SDL_WasInit(SDL_INIT_EVENTS)) SDL_RemoveEventWatch(observe, this);
	}
	static bool SDLCALL observe(void* data, SDL_Event* event) {
		auto& counts = *static_cast<WindowActivity*>(data);
		switch (event->type) {
		case SDL_EVENT_WINDOW_MOVED: ++counts.moved; break;
		case SDL_EVENT_WINDOW_RESIZED: ++counts.resized; break;
		case SDL_EVENT_WINDOW_EXPOSED: ++counts.exposed; break;
		case SDL_EVENT_WINDOW_FOCUS_GAINED:
		case SDL_EVENT_WINDOW_FOCUS_LOST: ++counts.focus; break;
		case SDL_EVENT_WINDOW_SHOWN:
		case SDL_EVENT_WINDOW_HIDDEN:
		case SDL_EVENT_WINDOW_MINIMIZED:
		case SDL_EVENT_WINDOW_RESTORED: ++counts.visibility; break;
		}
		return true;
	}

	void sample(bool gap) {
		const auto moves = moved.exchange(0), sizes = resized.exchange(0), paints = exposed.exchange(0);
		const auto changes = focus.exchange(0), shows = visibility.exchange(0);
		if (gap) std::println("window-events moved={} resized={} exposed={} focus={} visibility={}",
			moves, sizes, paints, changes, shows);
	}
};

int workspace(int warmup, int seconds, int rounds, bool switchOnly) {
	auto& app = Mk::engine();
	static float displayScale{};
	displayScale = 1.f;
	mkui_native::platformCalls.scale = [](SDL_Window*) { return displayScale; };
	auto host = app.create<WorkspacePanel>("Workspace benchmark", 960, 640);
	auto child = host.createChild<WavePanel>("Wave benchmark", Mk::Embedded::bottom(220));
	auto& w = *host.getWindow();
	auto& panel = *host.get();
	w.setFrameLimit(60);
	w.setContinuousRendering(true);
	SDL_Window* main{};
	int n{};
	auto** windows = SDL_GetWindows(&n);
	for (int i = 0; i < n; ++i) if (std::string_view(SDL_GetWindowTitle(windows[i])) == "Workspace benchmark")
		main = windows[i];
	SDL_free(windows);
	if (!main) throw std::runtime_error("workspace host missing");
	WindowActivity activity;
	static SDL_WindowID mainId{};
	mainId = SDL_GetWindowID(main);
	mkui_native::platformCalls.onWait = [](double requested, double elapsed) {
		// 工作台要求连续绘制。隐藏或最小化后阶段时长失去可比性，终止该次采样。
		if (requested >= .09) {
			auto* window = SDL_GetWindowFromID(mainId);
			if (window && (SDL_GetWindowFlags(window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED))) {
				std::fprintf(stderr, "[bench] workspace hidden or minimized, sample interrupted\n");
				SDL_Event close{};
				close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
				close.window.windowID = mainId;
				SDL_PushEvent(&close);
			}
		}
		if (elapsed > requested + .004)
			mkui_native::frameStat(stderr, "[bench] wait=%.3fms elapsed=%.3fms at=%.6f\n", requested * 1000, elapsed * 1000, backend::Now() - elapsed);
	};
	constexpr std::array names{"progress", "text", "scale", "embedded", "floating", "switch"};
	std::array<Updates, 6> phases;
	int stage = -1, switches{}, round = 1, transitions{};
	bool floating{}, scaled{};
	double start = backend::Now(), last = start, nextSwitch{};
	detail::LayoutSample stats;
	auto place = [&](bool out) {
		if (floating == out) return;
		if (out) child.floatOut(Mk::Floating().size(520, 260));
		else child.dock(Mk::Embedded::bottom(220));
		floating = out;
		++switches;
	};
	w.onFrame([&] {
		const double now = backend::Now();
		if (stage >= 0) {
			phases[stage].add(stats, now - last);
			if (now - last > .025) std::println("round={} phase={} gap={:.3f}ms from={:.6f} to={:.6f}", round, names[stage], (now - last) * 1000, last, now);
		}
		activity.sample(stage >= 0 && now - last > .025);
		stats = {};
		last = now;
		auto elapsed = now - start - warmup;
		if (elapsed >= seconds) {
			for (int i = 0; i < 6; ++i) phases[i].report(round, names[i]);
			std::println("round={} switches={} transitions={} end={:.6f}", round, switches, transitions, now);
			std::fflush(stdout);
			if (++round > rounds) {
				w.requestClose();
				return;
			}
			start = now;
			elapsed = -warmup;
			switches = transitions = 0;
		}
		const auto current = elapsed < 0 ? -1 : switchOnly ? 5 : std::min(5, int(elapsed * 6 / seconds));
		if (current != stage) {
			stage = current;
			if (stage >= 0) std::println("round={} phase={} start={:.6f}", round, names[stage], now);
			if (stage != 2) { displayScale = 1.f; scaled = false; }
			nextSwitch = now + .5;
			if (stage != 5 || switchOnly) place(stage == 4 || stage == 5);
		}
		const auto frame = w.frameIndex();
		if (stage == 0) panel.progress.value = float(frame % 100) / 100;
		if (stage == 1) panel.status.text = frame % 2 ? "准备" : "正在处理当前训练批次和工作台输入";
		if (stage == 2) {
			scaled = !scaled;
			displayScale = scaled ? 1.5f : 1.f;
		}
		if (stage >= 3) {
			SDL_Event event{};
			event.type = SDL_EVENT_MOUSE_MOTION;
			event.motion.windowID = SDL_GetWindowID(main);
			event.motion.x = 40 + float(frame % 360);
			event.motion.y = 20;
			SDL_PushEvent(&event);
		}
		if (stage == 5 && now >= nextSwitch) {
			if (child.getWindow()->embedded() != floating) ++transitions;
			place(!floating);
			auto state = w.layoutState();
			state.width = floating ? 960 : 920;
			w.restoreLayout(state);
			nextSwitch = now + .5;
		}
	});
	host.show();
	child.show();
	detail::layoutSample = &stats;
	app.run();
	detail::layoutSample = nullptr;
	mkui_native::platformCalls = {};
	return round > rounds && switches > 0 && transitions > 0 ? 0 : 1;
}
} // namespace

int runAcceptanceBench(std::string_view scenario, int warmup, int seconds, int rounds) {
	if (warmup < 0 || seconds < 1 || rounds < 1) return 2;
	try {
		if (scenario == "workspace" || scenario == "switch") return workspace(warmup, seconds, rounds, scenario == "switch");
		if (scenario == "idle") return idle(warmup, seconds, rounds);
		if (scenario == "offline") return offline(warmup, seconds, rounds);
	} catch (const std::exception& error) {
		std::println("benchmark failed: {}", error.what());
		return 1;
	}
	return 2;
}
