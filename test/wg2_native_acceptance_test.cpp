module;
#include <gtest/gtest.h>
#ifdef _WIN32
#include <windows.h>
#include <imm.h>
#include "../imgui_mk/src/native_calls.h"
#endif

module mkui_tests;
import std;
import mkui;

#ifdef _WIN32
namespace {
using namespace Mk::wg2;
using mkui_native::platformCalls;

struct Panel {
	const char* title = "Panel";
	Mk::View<Panel> window;
	auto layout() { return Mk::ui::label(Mk::wg2::IdTag<"title">{}, "测试窗口"); }
};

enum class Fault { None, Surface, EmptyModes, ZeroExtent, SlowChain, SlowRebuild, SlowAcquire, SlowSubmit, NotReady, Timeout, Outdated, Suboptimal, Lost, PresentLost, Submit, Device };
struct Probe {
	static inline std::atomic<Fault> fault{};
	static inline std::atomic<int> hits{}, chains{}, frames{}, consumes{}, surfaces{};
	static inline float scale{};
	static inline std::atomic<VkSwapchainKHR> primary{}, stale{};
	static inline std::atomic<bool> resume{}, timedOut{};
	static inline std::atomic<int> stalePresents{};
	static void pause() {
		const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		while (!resume && std::chrono::steady_clock::now() < limit)
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		if (!resume) timedOut = true;
	}
	static inline std::atomic<int> peers{};
	static inline std::atomic<int> images{}, destroyed{}, peak{};
	static inline std::atomic<VkSurfaceKHR> first{};
	static bool take(Fault kind) {
		if (!fault.compare_exchange_strong(kind, Fault::None)) return false;
		++hits;
		return true;
	}
	Probe() {
		hits = chains = frames = consumes = surfaces = peers = 0;
		images = destroyed = peak = 0;
		primary = stale = VK_NULL_HANDLE;
		resume = timedOut = false;
		stalePresents = 0;
		first = VK_NULL_HANDLE;
		fault = Fault::None;
		scale = 0;
		platformCalls.scale = [](SDL_Window* w) { return scale > 0 ? scale : SDL_GetWindowDisplayScale(w); };
		platformCalls.surface = [](SDL_Window* w, VkInstance i, const VkAllocationCallbacks* a, VkSurfaceKHR* s) {
			if (take(Fault::Surface)) return SDL_SetError("test: unavailable surface");
			if (!SDL_Vulkan_CreateSurface(w, i, a, s)) return false;
			if (std::string_view(SDL_GetWindowTitle(w)) == "probe") first = *s;
			++surfaces;
			return true;
		};
		platformCalls.capabilities = [](VkPhysicalDevice gpu, VkSurfaceKHR surface, VkSurfaceCapabilitiesKHR* caps) {
			auto result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, caps);
			if (result == VK_SUCCESS && surface != first && take(Fault::ZeroExtent)) caps->currentExtent = {};
			return result;
		};
		platformCalls.modes = [](VkPhysicalDevice gpu, VkSurfaceKHR surface, uint32_t* n, VkPresentModeKHR* list) {
			if (surface != first && take(Fault::EmptyModes)) { *n = 0; return VK_SUCCESS; }
			return vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, n, list);
		};
		platformCalls.create = [](VkDevice d, const VkSwapchainCreateInfoKHR* info,
				const VkAllocationCallbacks* a, VkSwapchainKHR* chain) {
			if (info->surface != first && take(Fault::SlowChain)) pause();
			if (info->surface == first && info->oldSwapchain && take(Fault::SlowRebuild)) pause();
			auto result = vkCreateSwapchainKHR(d, info, a, chain);
			if (result == VK_SUCCESS && info->surface == first) {
				primary = *chain;
				++chains;
			}
			return result;
		};
		platformCalls.acquire = [](VkDevice d, VkSwapchainKHR chain, uint64_t timeout,
				VkSemaphore semaphore, VkFence fence, uint32_t* index) {
			const bool selected = chain == primary;
			if (selected && take(Fault::NotReady)) return VK_NOT_READY;
			if (selected && take(Fault::Timeout)) return VK_TIMEOUT;
			if (selected && take(Fault::Outdated)) return VK_ERROR_OUT_OF_DATE_KHR;
			if (selected && take(Fault::Lost)) return VK_ERROR_SURFACE_LOST_KHR;
			if (selected && take(Fault::Device)) return VK_ERROR_DEVICE_LOST;
			auto result = vkAcquireNextImageKHR(d, chain, timeout, semaphore, fence, index);
			if (selected && result == VK_SUCCESS && take(Fault::SlowAcquire)) { stale = chain; pause(); }
			if (selected && result == VK_SUCCESS && take(Fault::Suboptimal)) return VK_SUBOPTIMAL_KHR;
			return result;
		};
		platformCalls.createImage = [](VkDevice d, const VkImageCreateInfo* info,
				const VkAllocationCallbacks* a, VkImage* image) {
			const auto result = vkCreateImage(d, info, a, image);
			if (result == VK_SUCCESS) {
				const int live = ++images - destroyed;
				peak = std::max(peak.load(), live);
			}
			return result;
		};
		platformCalls.destroyImage = [](VkDevice d, VkImage image, const VkAllocationCallbacks* a) {
			vkDestroyImage(d, image, a);
			if (image) ++destroyed;
		};
		platformCalls.submit = [](VkQueue q, uint32_t n, const VkSubmitInfo* info, VkFence f) {
			if (info->commandBufferCount && take(Fault::Submit)) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
			auto result = vkQueueSubmit(q, n, info, f);
			if (!info->commandBufferCount && result == VK_SUCCESS) ++consumes;
			if (info->commandBufferCount && result == VK_SUCCESS && take(Fault::SlowSubmit)) {
				stale = primary.load();
				pause();
			}
			return result;
		};
		platformCalls.present = [](VkQueue q, const VkPresentInfoKHR* info) {
			// 已提交的信号量和呈现 Fence 须由真实驱动消费后才能注入返回值。
			if (*info->pSwapchains == stale) ++stalePresents;
			auto result = vkQueuePresentKHR(q, info);
			if (result == VK_SUCCESS) {
				if (*info->pSwapchains == primary) {
					if (take(Fault::PresentLost)) return VK_ERROR_SURFACE_LOST_KHR;
					++frames;
				} else ++peers;
			}
			return result;
		};
	}
	~Probe() { platformCalls = {}; }
};

TEST(Wg2Acceptance, SurfacePreparationRollsBackAndRetries) {
	Probe probe;
	auto& app = Mk::engine();
	Mk::Window<Panel> rootOwner(Mk::Floating{}.size(480, 280));
	rootOwner.setTitle("probe");
	auto root = rootOwner.weak();
	Mk::Window<Panel> childOwner(rootOwner, Mk::Embedded::right(160));
	childOwner.setTitle("child");
	auto child = childOwner.weak();
	auto* original = child.get();
	auto& w = *root.getWindow();
	w.setContinuousRendering(true);
	int tick{};
	const double deadline = Mk::wg2::backend::Now() + 3;
	w.onFrame([&] {
		if (tick == 8 && child.getWindow()->embedded() && Mk::wg2::backend::Now() < deadline) return;
		if (++tick == 2) {
			Probe::fault = Fault::Surface;
			child.floatOut(Mk::Floating().size(300, 180));
		}
		if (tick == 5) {
			EXPECT_EQ(Probe::hits.load(), 1);
			EXPECT_EQ(child.get(), original);
			EXPECT_TRUE(child.getWindow()->embedded());
			EXPECT_EQ(child.getWindow()->nativeWindowHandle(), w.nativeWindowHandle());
			child.floatOut(Mk::Floating().size(300, 180));
		}
		if (tick == 9) {
			EXPECT_FALSE(child.getWindow()->embedded());
			EXPECT_EQ(child.get(), original);
			root.close();
		}
	});
	root.show();
	child.show();
	app.run();
	EXPECT_EQ(tick, 9);
}

TEST(Wg2Acceptance, AcquireRetryRebuildAndSurfaceRecoveryKeepPeerPresenting) {
	Probe probe;
	auto& app = Mk::engine();
	Mk::Window<Panel> mainOwner(Mk::Floating{}.size(480, 280));
	mainOwner.setTitle("probe");
	auto main = mainOwner.weak();
	Mk::Window<Panel> otherOwner(Mk::Floating{}.size(380, 200));
	otherOwner.setTitle("peer");
	auto other = otherOwner.weak();
	auto& w = *main.getWindow();
	auto& peer = *other.getWindow();
	w.setContinuousRendering(true);
	peer.setContinuousRendering(true);
	constexpr std::array faults{Fault::NotReady, Fault::Timeout, Fault::Outdated,
		Fault::Suboptimal, Fault::Lost, Fault::PresentLost};
	int step{}, baseline{}, peers{}, chains{}, surfaces{};
	const auto end = backend::Now() + 10;
	peer.onFrame([&] {
		if (!main || backend::Now() > end) {
			if (main) main.close();
			other.close();
			return;
		}
		if (Probe::hits != step || Probe::frames < baseline + 3 || Probe::peers <= peers) return;
		if (step) {
			auto last = faults[step - 1];
			if (last == Fault::Outdated || last == Fault::Suboptimal) EXPECT_GT(Probe::chains.load(), chains);
			if (last == Fault::Lost || last == Fault::PresentLost) EXPECT_GT(Probe::surfaces.load(), surfaces);
		}
		if (step == faults.size()) {
			++step;
			main.close();
			other.close();
			return;
		}
		baseline = Probe::frames;
		peers = Probe::peers;
		chains = Probe::chains;
		surfaces = Probe::surfaces;
		Probe::fault = faults[step++];
	});
	main.show();
	other.show();
	app.run();
	EXPECT_EQ(step, int(faults.size() + 1));
	EXPECT_EQ(Probe::hits.load(), faults.size());
}

TEST(Wg2Acceptance, FailedSubmitConsumesAcquireAndCloses) {
	Probe probe;
	Mk::Window<Panel> wOwner(Mk::Floating{}.size(420, 260));
	wOwner.setTitle("probe");
	auto w = wOwner.weak();
	Probe::fault = Fault::Submit;
	w.show();
	Mk::engine().run();
	EXPECT_EQ(Probe::hits.load(), 1);
	EXPECT_EQ(Probe::consumes.load(), 1);
	EXPECT_FALSE(w);
}

TEST(Wg2Acceptance, LostDeviceStopsSubmission) {
	Probe probe;
	Mk::Window<Panel> wOwner(Mk::Floating{}.size(420, 260));
	wOwner.setTitle("probe");
	auto w = wOwner.weak();
	// 在第一帧取图前注入，真实设备没有未完成的队列操作。
	Probe::fault = Fault::Device;
	w.show();
	Mk::engine().run();
	EXPECT_EQ(Probe::hits.load(), 1);
	EXPECT_EQ(Probe::frames.load(), 0);
	EXPECT_FALSE(w);
}

struct MovingImage {
	const char* title = "MovingImage";
	Mk::View<MovingImage> window;
	auto layout() { return Mk::ui::widget<Image<"texture">>(); }
	int updates{};
	void init() {
		auto& w = window.host();
		w.setContinuousRendering(true);
		w.setFrameLimit(60);
		w.onFrame([this] {
			const auto old = window.root().tex.get();
			if (old) EXPECT_EQ(textureOr(old), old);
			if (updates++ % 2) return;
			std::array<std::uint8_t, 4> pixel{std::uint8_t(updates), 130, 80, 255};
			window.root().tex = loadTextureRGBA(pixel, 1, 1);
			EXPECT_TRUE(window.root().tex.get());
			if (old) deleteTexture(old);
		});
	}
};

struct VideoSession {
	~VideoSession() { backend::ReleaseWindowBackend(); }
	int count() const {
		int n{};
		SDL_free(SDL_GetWindows(&n));
		return n;
	}
};

TEST(Wg2Acceptance, SlowSwapchainLeavesHostResponsiveAndCanBeCancelled) {
	ASSERT_TRUE(backend::AcquireWindowBackend());
	VideoSession video;
	const auto baseline = video.count();
	Probe probe;
	auto& app = Mk::engine();
	Mk::Window<Panel> rootOwner(Mk::Floating{}.size(480, 280));
	rootOwner.setTitle("probe");
	auto root = rootOwner.weak();
	Mk::Window<Panel> childOwner(rootOwner, Mk::Embedded::right(120));
	childOwner.setTitle("pending");
	auto child = childOwner.weak();
	auto* original = child.get();
	auto& w = *root.getWindow();
	w.setContinuousRendering(true);
	int firstFrame = -1, firstChain = -1;
	bool cancelled{}, posted{}, arranged{};
	const auto deadline = backend::Now() + 5;
	w.onFrame([&] {
		if (backend::Now() > deadline || Probe::timedOut) {
			ADD_FAILURE() << "main host stalled during swapchain preparation";
			Probe::resume = true;
			root.close();
			return;
		}
		EXPECT_TRUE(child.getWindow()->embedded());
		EXPECT_EQ(child.get(), original);
		if (!Probe::hits) return;
		if (firstFrame < 0) {
			firstFrame = Probe::frames;
			firstChain = Probe::chains;
			// 浮窗建链暂停时，主窗口仍须按新尺寸重建并呈现。
			auto rect = w.layoutState();
			rect.width = 520;
			w.restoreLayout(rect);
			EXPECT_TRUE(w.poster().post([&] { posted = true; }));
		} else if (!cancelled && posted && Probe::chains > firstChain && Probe::frames >= firstFrame + 3) {
			EXPECT_EQ(w.layoutState().width, 520);
			child.dock(Mk::Embedded::right(150));
			cancelled = true;
		} else if (cancelled && !Probe::resume) {
			Probe::resume = true;
		} else if (cancelled && video.count() == baseline + 1) {
			// 父窗口帧回调早于当帧的子项排列。等这一轮完成后再读边界。
			if (!std::exchange(arranged, true)) return;
			EXPECT_FLOAT_EQ(child.getWindow()->contentRect().w, 150);
			root.close();
		}
	});
	root.show();
	child.show();
	Probe::fault = Fault::SlowChain;
	child.floatOut(Mk::Floating().size(320, 200));
	app.run();
	EXPECT_TRUE(cancelled && posted);
	EXPECT_FALSE(Probe::timedOut);
	EXPECT_EQ(Probe::peers.load(), 0);
	EXPECT_EQ(video.count(), baseline);
}

TEST(Wg2Acceptance, SlowRebuildKeepsPeerPresentingAndUsesLatestExtent) {
	Probe probe;
	auto& app = Mk::engine();
	Mk::Window<Panel> mainOwner(Mk::Floating{}.size(480, 280));
	mainOwner.setTitle("probe");
	auto main = mainOwner.weak();
	Mk::Window<Panel> otherOwner(Mk::Floating{}.size(380, 200));
	otherOwner.setTitle("peer");
	auto other = otherOwner.weak();
	auto& w = *main.getWindow();
	auto& peer = *other.getWindow();
	w.setContinuousRendering(true);
	peer.setContinuousRendering(true);
	int peers = -1, frames = -1;
	bool posted{}, resized{}, recovered{};
	const auto deadline = backend::Now() + 6;
	peer.onFrame([&] {
		if (!main || backend::Now() > deadline || Probe::timedOut) {
			Probe::resume = true;
			if (main) main.close();
			other.close();
			return;
		}
		if (Probe::frames < 2 || Probe::peers < 2) return;
		if (!resized) {
			resized = true;
			Probe::fault = Fault::SlowRebuild;
			auto rect = w.layoutState();
			rect.width = 520;
			w.restoreLayout(rect);
		} else if (Probe::hits && peers < 0) {
			peers = Probe::peers;
			frames = Probe::frames;
			EXPECT_TRUE(w.poster().post([&] { posted = true; }));
			auto rect = w.layoutState();
			rect.width = 560;
			w.restoreLayout(rect);
		} else if (peers >= 0 && !Probe::resume && posted && Probe::peers >= peers + 3) {
			Probe::resume = true;
		} else if (Probe::resume && Probe::frames >= frames + 2) {
			EXPECT_EQ(w.layoutState().width, 560);
			recovered = true;
			main.close();
			other.close();
		}
	});
	main.show();
	other.show();
	app.run();
	EXPECT_TRUE(recovered && posted);
	EXPECT_FALSE(Probe::timedOut);
	EXPECT_EQ(Probe::hits.load(), 1);
}

TEST(Wg2Acceptance, IncompleteSwapchainsNeverPublishAndWorkspaceCanRetry) {
	ASSERT_TRUE(backend::AcquireWindowBackend());
	VideoSession video;
	const auto baseline = video.count();
	Probe probe;
	auto& app = Mk::engine();
	Mk::Window<Panel> rootOwner(Mk::Floating{}.size(480, 280));
	rootOwner.setTitle("probe");
	auto root = rootOwner.weak();
	Mk::Window<Panel> childOwner(rootOwner, Mk::Floating().size(300, 180));
	childOwner.setTitle("child");
	auto child = childOwner.weak();
	auto& w = *root.getWindow();
	w.setLayoutKey("owner");
	child.getWindow()->setLayoutKey("child");
	root.show();
	child.show();
	const auto saved = w.saveWorkspace();
	child.dock(Mk::Embedded::right(140));
	auto* original = child.get();
	w.setContinuousRendering(true);
	int tries{};
	const auto deadline = backend::Now() + 5;
	w.onFrame([&] {
		if (backend::Now() > deadline) {
			ADD_FAILURE() << "workspace did not settle";
			root.close();
			return;
		}
		EXPECT_EQ(original, child.get());
		if (tries == 3) {
			if (!child.getWindow()->embedded()) root.close();
			return;
		}
		if (tries) EXPECT_TRUE(child.getWindow()->embedded());
		if (!child.getWindow()->embedded() || video.count() != baseline + 1 || Probe::hits != tries) return;
		Probe::fault = std::array{Fault::ZeroExtent, Fault::EmptyModes, Fault::None}[tries++];
		EXPECT_TRUE(w.restoreWorkspace(saved));
	});
	app.run();
	EXPECT_EQ(tries, 3);
	EXPECT_EQ(Probe::hits.load(), 2);
	EXPECT_EQ(video.count(), baseline);
}

TEST(Wg2Acceptance, HiddenFramesAreDiscardedAcrossAcquireAndSubmit) {
	for (auto fault : {Fault::SlowAcquire, Fault::SlowSubmit}) {
		Probe probe;
		auto& app = Mk::engine();
		Mk::Window<Panel> handleOwner(Mk::Floating{}.size(480, 280));
		handleOwner.setTitle("probe");
		auto handle = handleOwner.weak();
		auto& w = *handle.getWindow();
		w.setContinuousRendering(true);
		Probe::fault = fault;
		const auto deadline = backend::Now() + 5;
		w.onFrame([&] {
			if (backend::Now() > deadline || Probe::timedOut) {
				ADD_FAILURE() << "in-flight frame did not recover";
				Probe::resume = true;
				handle.close();
			} else if (Probe::stale && !Probe::resume) {
				handle.hide();
				handle.show();
				Probe::resume = true;
			} else if (Probe::resume && Probe::frames >= 2) handle.close();
		});
		handle.show();
		app.run();
		EXPECT_EQ(Probe::hits.load(), 1);
		EXPECT_GE(Probe::chains.load(), 2);
		EXPECT_EQ(Probe::stalePresents.load(), 0);
		EXPECT_EQ(Probe::consumes.load(), fault == Fault::SlowAcquire ? 1 : 0);
	}
}

TEST(Wg2Acceptance, ClearingDefaultTextureRetiresOnlyOwnedPlaceholder) {
	auto& app = Mk::engine();
	Mk::Window<Panel> hostOwner(Mk::Floating{}.size(420, 240));
	hostOwner.setTitle("texture");
	auto host = hostOwner.weak();
	auto& w = *host.getWindow();
	bool checked{};
	w.onFrame([&] {
		const auto placeholder = defaultTexture();
		EXPECT_TRUE(bool(placeholder));
		setDefaultTexture(placeholder);
		clearTextures();
		const auto next = defaultTexture();
		EXPECT_TRUE(bool(next));
		EXPECT_NE(next, placeholder);
		EXPECT_EQ(textureOr(placeholder), next);
		setDefaultTexture(TextureHandle{7});
		const auto valid = defaultTexture();
		EXPECT_TRUE(bool(valid));
		EXPECT_NE(valid, TextureHandle{7});
		EXPECT_EQ(textureOr(TextureHandle{7}), valid);
		const std::array<std::uint8_t, 4> px{1, 2, 3, 255};
		const auto ownedByUser = loadTextureRGBA(px, 1, 1);
		setDefaultTexture(ownedByUser);
		clearTextures();
		EXPECT_EQ(textureOr(ownedByUser), ownedByUser);
		deleteTexture(ownedByUser);
		checked = true;
		host.close();
	});
	host.show();
	app.run();
	EXPECT_TRUE(checked);
}

TEST(Wg2Acceptance, RepeatedRebindReleasesAllTexturesAndPlatformWindows) {
	ASSERT_TRUE(backend::AcquireWindowBackend());
	VideoSession video;
	Probe probe;
	auto& app = Mk::engine();
	const int baseline = video.count();
	Mk::Window<Panel> hostOwner(Mk::Floating{}.size(580, 360));
	hostOwner.setTitle("probe");
	auto host = hostOwner.weak();
	Mk::Window<MovingImage> childOwner(hostOwner, Mk::Embedded::bottom(160));
	childOwner.setTitle("image panel");
	auto child = childOwner.weak();
	auto& w = *host.getWindow();
	w.setContinuousRendering(true);
	w.setFrameLimit(60);
	int tick{}, switches{}, peak{}, settled{};
	double deadline = backend::Now() + 10;
	w.onFrame([&] {
		++tick;
		const int count = video.count() - baseline;
		peak = std::max(peak, count);
		const bool floating = switches % 2 != 0;
		if (backend::Now() > deadline) {
			ADD_FAILURE() << "host did not settle";
			host.close();
			return;
		}
		if (child.getWindow()->embedded() == floating || count != (floating ? 2 : 1)) {
			settled = 0;
			return;
		}
		if (++settled < 8) return;
		settled = 0;
		if (switches == 12) {
			EXPECT_GT(child.get()->updates, 10);
			host.close();
			return;
		}
		if (floating) child.dock(Mk::Embedded::bottom(160));
		else child.floatOut(Mk::Floating().size(360, 220));
		auto state = w.layoutState();
		state.width = floating ? 580 : 600;
		w.restoreLayout(state);
		++switches;
	});
	host.show();
	child.show();
	app.run();
	std::println("frames={} switches={} peakWindows={} afterClose={} images={} destroyed={} peakImages={}",
		tick, switches, peak, video.count() - baseline, Probe::images.load(), Probe::destroyed.load(), Probe::peak.load());
	EXPECT_EQ(switches, 12);
	EXPECT_EQ(peak, 2);
	EXPECT_EQ(video.count(), baseline);
	EXPECT_GT(Probe::images.load(), 12);
	EXPECT_LT(Probe::peak.load(), Probe::images.load());
	EXPECT_EQ(Probe::images.load(), Probe::destroyed.load());
}

TEST(Wg2Acceptance, MainWindowAppearanceFollowsOverridesAcrossHosts) {
	auto& app = Mk::engine();
	auto& defaults = app.mainWindow();
	const auto saved = defaults.defaultTheme();
	const std::vector<Glyph> savedGlyphs(std::from_range, defaults.extraGlyphs());
	constexpr Glyph initial[]{0xE101, 0xE101, 0, 0};
	constexpr Glyph local[]{0xE102, 0xE102};
	constexpr Glyph updated[]{0xE103, 0xE103};
	defaults.setDefaultTheme(Theme::dark().withFontSize(18));
	defaults.setExtraGlyphs(initial);
	Mk::Window<Panel> mainOwner(Mk::Floating{}.size(560, 300));
	mainOwner.setTitle("main appearance");
	auto main = mainOwner.weak();
	Mk::Window<Panel> sideOwner(mainOwner, Mk::Embedded::right(240));
	sideOwner.setTitle("local appearance");
	auto side = sideOwner.weak();
	auto& root = *main.getWindow();
	auto& child = *side.getWindow();
	EXPECT_EQ(defaults.getWindow(), &root);
	EXPECT_TRUE(root.isMain());
	EXPECT_FALSE(child.isMain());
	EXPECT_EQ(child.theme(), defaults.theme());
	EXPECT_EQ(child.extraGlyphs().size(), 2u);
	child.setTheme(Theme::dark().withRounding(12));
	child.setExtraGlyphs({});
	root.setDefaultTheme(Theme::light().withFontSize(24));
	root.setExtraGlyphs(updated);
	EXPECT_TRUE(child.extraGlyphs().empty());
	EXPECT_FLOAT_EQ(child.theme().rounding, 12);
	EXPECT_FLOAT_EQ(child.theme().fontSize, 24);
	child.setExtraGlyphs(local);
	child.rescale(20);
	auto colors = Theme::dark().tokens();
	colors.bg = {0.3f, 0.4f, 0.5f, 1};
	child.setPalette(colors);
	defaults.setPalette(Theme::light().tokens());

	int stage = 0;
	const auto deadline = backend::Now() + 5;
	root.setContinuousRendering(true);
	child.setContinuousRendering(true);
	root.onFrame([&] {
		EXPECT_EQ(backend::GetStyleColorVec4(ColorSlot::WindowBg), Theme::light().windowBg);
		EXPECT_FLOAT_EQ(backend::GetFontSize(), 24);
		if (backend::Now() > deadline) main.close();
	});
	child.onFrame([&] {
		if ((stage == 1 && child.embedded()) || (stage == 3 && !child.embedded())) return;
		const auto& ranges = fontGlyphRanges();
		EXPECT_FALSE(std::ranges::contains(ranges, initial[0]));
		EXPECT_EQ(std::ranges::contains(ranges, local[0]), stage < 2);
		EXPECT_EQ(std::ranges::contains(ranges, updated[0]), stage != 1);
		EXPECT_EQ(backend::GetStyleColorVec4(ColorSlot::WindowBg),
			stage < 2 ? colors.bg : Theme::light().windowBg);
		EXPECT_FLOAT_EQ(backend::GetFontSize(), stage < 2 ? 20.f : 24.f);
		switch (stage++) {
		case 0: side.floatOut(Mk::Floating().size(360, 220)); break;
		case 1:
			child.resetTheme();
			child.resetFontSize();
			child.resetPalette();
			child.resetExtraGlyphs();
			EXPECT_EQ(child.theme(), defaults.theme());
			EXPECT_TRUE(std::ranges::equal(child.extraGlyphs(), defaults.extraGlyphs()));
			break;
		case 2: side.dock(Mk::Embedded::right(240)); break;
		case 3: main.close(); break;
		}
	});
	main.show();
	side.show();
	app.run();
	EXPECT_EQ(stage, 4);
	EXPECT_EQ(defaults.getWindow(), nullptr);
	defaults.resetPalette();
	defaults.setDefaultTheme(saved);
	defaults.setExtraGlyphs(savedGlyphs);
}

TEST(Wg2Acceptance, ScaleTransitionsAndExplicitSizeUseOneDpiFactor) {
	Probe probe;
	Probe::scale = 1;
	Mk::Window<Panel> handleOwner(Mk::Floating{}.size(480, 280));
	handleOwner.setTitle("probe");
	auto handle = handleOwner.weak();
	auto& w = *handle.getWindow();
	w.setContinuousRendering(true);
	const float initial = w.fontSize();
	int tick{};
	auto resize = [&](float scale) {
		auto r = w.layoutState();
		r.width = int(scale * 480);
		r.height = int(scale * 280);
		Probe::scale = scale;
		w.restoreLayout(r);
	};
	w.onFrame([&] {
		switch (++tick) {
		case 2: resize(1.5f); break;
		case 5: EXPECT_NEAR(w.fontSize(), initial * 1.5f, .1f); resize(2); break;
		case 8: EXPECT_NEAR(w.fontSize(), initial * 2, .1f); resize(1); break;
		case 11: EXPECT_NEAR(w.fontSize(), initial, .1f); resize(2); w.rescale(32); break;
		case 14: EXPECT_NEAR(w.fontSize(), 32.f, .1f); resize(1); break;
		case 17: EXPECT_NEAR(w.fontSize(), 16.f, .1f); Probe::scale = 1.5f; break;
		case 20: EXPECT_NEAR(w.fontSize(), 24.f, .1f); Probe::scale = 1; break;
		case 23: EXPECT_NEAR(w.fontSize(), 16.f, .1f); handle.close(); break;
		}
	});
	handle.show();
	Mk::engine().run();
	EXPECT_EQ(tick, 23);
}

TEST(Wg2Acceptance, IndependentDpiAndClientLimits) {
	Probe probe;
	Probe::scale = 1;
	Mk::Window<Panel> main(Mk::Floating{}.size(400, 300).minimumClientSize({800,720}));
	Mk::Window<Panel> other(Mk::Floating{}.size(440, 320));
	auto& w = main.host();
	auto& tool = other.host();
	w.setScalePolicy({.designFontSize=16});
	int received{};
	auto token = w.onLayoutIssue([&](const LayoutFrame& frame) {
		EXPECT_EQ(frame.window, main.id());
		EXPECT_GT(frame.frame, 0u);
		EXPECT_FALSE(frame.records.empty());
		++received;
	}, true);
	tool.setScalePolicy({.followDpi=false, .designFontSize=18});
	w.setContinuousRendering(true);
	tool.setContinuousRendering(true);
	int tick{};
	auto check = [&](float expected) { EXPECT_NEAR(w.fontSize(), expected, .05f); };
	auto checkLimit = [&] {
		auto limits = w.clientSizeLimits();
		auto size = w.layoutState();
		EXPECT_GE(size.width, limits.effective.width);
		EXPECT_GE(size.height, limits.effective.height);
		EXPECT_LE(limits.effective.height, limits.available.height);
		EXPECT_LE(limits.effective.width, limits.available.width);
	};
	w.onFrame([&] {
		switch (++tick) {
		case 2: {
			check(16); checkLimit();
			const auto hwnd = reinterpret_cast<HWND>(w.nativeWindowHandle());
			RECT outer{}, client{};
			EXPECT_TRUE(GetWindowRect(hwnd, &outer));
			EXPECT_TRUE(GetClientRect(hwnd, &client));
			const int dx = outer.right - outer.left - client.right, dy = outer.bottom - outer.top - client.bottom;
			MINMAXINFO tracking{};
			SendMessageW(hwnd, WM_GETMINMAXINFO, 0, reinterpret_cast<LPARAM>(&tracking));
			const auto limit = w.clientSizeLimits().effective;
			EXPECT_GE(tracking.ptMinTrackSize.x - dx, limit.width);
			EXPECT_GE(tracking.ptMinTrackSize.y - dy, limit.height);
			EXPECT_TRUE(SetWindowPos(hwnd, nullptr, 0, 0, 700 + dx, 600 + dy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE));
			EXPECT_TRUE(GetClientRect(hwnd, &client));
			EXPECT_GE(client.right, limit.width);
			EXPECT_GE(client.bottom, limit.height);
			Probe::scale = 1.5f; break;
		}
		case 5: EXPECT_EQ(received, 4); token.reset(); check(24); w.restoreLayout({120,100,1100,850}); break;
		case 6: {
			auto saved = w.layoutState();
			saved.maximized = true;
			w.restoreLayout(saved);
			break;
		}
		case 8: {
			check(24);
			EXPECT_TRUE(IsZoomed(reinterpret_cast<HWND>(w.nativeWindowHandle())));
			w.setMinimumClientSize({850,730});
			ShowWindow(reinterpret_cast<HWND>(tool.nativeWindowHandle()), SW_MINIMIZE);
			tool.setMinimumClientSize({550,390});
			break;
		}
		case 9:
			EXPECT_TRUE(IsZoomed(reinterpret_cast<HWND>(w.nativeWindowHandle())));
			EXPECT_TRUE(IsIconic(reinterpret_cast<HWND>(tool.nativeWindowHandle())));
			ShowWindow(reinterpret_cast<HWND>(tool.nativeWindowHandle()), SW_RESTORE);
			w.restoreLayout({120,100,900,760});
			break;
		case 10: check(24); Probe::scale = 2; break;
		case 11:
			check(32);
			EXPECT_GE(tool.layoutState().width, 550);
			tool.clearMinimumClientSize();
			Probe::scale = 1;
			break;
		case 14: check(16); Probe::scale = 1.5f; w.restoreLayout({120,100,700,600}); break;
		case 17:
			check(24); checkLimit();
			w.setScalePolicy({.designFontSize=16, .userScale=1.25f});
			w.setMinimumClientSize({1000,900});
			EXPECT_EQ(w.minimumClientSize(), (Mk::ClientPixels{1000,900}));
			break;
		case 18: check(30); checkLimit(); break;
		case 20: Probe::scale = 2; break;
		case 23:
			check(40); EXPECT_NEAR(tool.fontSize(), 18.f, .05f);
			EXPECT_EQ(tool.minimumClientSize(), Mk::ClientPixels{});
			w.rescale(32); w.setMinimumClientSize({65536,65536}); break;
		case 26:
			check(32); EXPECT_EQ(w.clientSizeLimits().effective, w.clientSizeLimits().available);
			w.clearMinimumClientSize(); Probe::scale = 1;
			w.restoreLayout({100,100,500,360}); break;
		case 29:
			check(16); EXPECT_EQ(w.minimumClientSize(), Mk::ClientPixels{});
			EXPECT_EQ(w.layoutState().width, 500);
			other.close(); main.close(); break;
		}
	});
	other.show();
	main.show();
	Mk::engine().run();
	EXPECT_EQ(tick, 29);
	EXPECT_EQ(received, 4);
}

struct Editor {
	const char* title = "Editor";
	Mk::View<Editor> window;
	auto layout() { return Mk::ui::widget<InputText<"editor", 80>>(); }
	int changes{};
	void init() {
		window.root().onChange = [this](const std::string&) { ++changes;};
	}
};

SDL_Window* findSDL(std::string_view name) {
	int n{};
	auto** list = SDL_GetWindows(&n);
	SDL_Window* match{};
	for (int i = 0; i < n; ++i)
		if (name == SDL_GetWindowTitle(list[i])) match = list[i];
	SDL_free(list);
	return match;
}

void focus(SDL_Window* window, Editor& editor) {
	SDL_RaiseWindow(window);
	auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window),
		SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
	SetForegroundWindow(hwnd);
	SetFocus(hwnd);
	requestFocus(editor.window.root());
}

void sendText(SDL_Window* window, const char* value, bool composition = false) {
	SDL_Event event{};
	if (composition) {
		event.type = SDL_EVENT_TEXT_EDITING;
		event.edit.windowID = SDL_GetWindowID(window);
		event.edit.text = value;
	} else {
		event.type = SDL_EVENT_TEXT_INPUT;
		event.text.windowID = SDL_GetWindowID(window);
		event.text.text = value;
	}
	EXPECT_TRUE(SDL_PushEvent(&event));
}

TEST(Wg2Acceptance, FileDropsKeepBatchesAndAllowCallbackReplacement) {
	auto& app = Mk::engine();
	Mk::Window<Panel> winOwner(Mk::Floating{}.size(400, 240));
	winOwner.setTitle("drop batches");
	auto win = winOwner.weak();
	auto* target = findSDL("drop batches");
	ASSERT_TRUE(target);
	auto& host = *win.getWindow();
	host.setContinuousRendering(true);
	std::vector<std::vector<std::string>> received;
	auto token = std::make_shared<int>(42);
	std::weak_ptr<int> active = token;
	host.onFilesDropped([&, keep = std::move(token)](std::vector<std::string> paths) {
		auto lifetime = active;
		received.push_back(std::move(paths));
		host.onFilesDropped([&](std::vector<std::string> more) { received.push_back(std::move(more)); });
		EXPECT_FALSE(lifetime.expired());
	});
	int tick{};
	host.onFrame([&] {
		if (++tick == 2) {
			auto send = [&](Uint32 type, const char* data = nullptr) {
				SDL_Event event{};
				event.type = type;
				event.drop.windowID = SDL_GetWindowID(target);
				event.drop.data = data;
				EXPECT_TRUE(SDL_PushEvent(&event));
			};
			send(SDL_EVENT_DROP_BEGIN);
			send(SDL_EVENT_DROP_FILE, "one.txt");
			send(SDL_EVENT_DROP_FILE, "two.txt");
			send(SDL_EVENT_DROP_COMPLETE);
			send(SDL_EVENT_DROP_BEGIN);
			send(SDL_EVENT_DROP_FILE, "三.txt");
			send(SDL_EVENT_DROP_COMPLETE);
		}
		if (tick >= 6) win.close();
	});
	win.show();
	app.run();
	EXPECT_TRUE(active.expired());
	EXPECT_EQ(received, (std::vector<std::vector<std::string>>{{"one.txt", "two.txt"}, {"三.txt"}}));
}

TEST(Wg2Acceptance, ChineseCompositionAndCandidateAreaFollowEmbeddedFocus) {
	auto& app = Mk::engine();
	Mk::Window<Panel> aOwner(Mk::Floating{}.size(640, 320));
	aOwner.setTitle("left host");
	auto a = aOwner.weak();
	Mk::Window<Editor> editorOwner(aOwner, Mk::Embedded::right(260));
	editorOwner.setTitle("nested");
	auto editor = editorOwner.weak();
	Mk::Window<Editor> bOwner(Mk::Floating{}.size(400, 200));
	bOwner.setTitle("right host");
	auto b = bOwner.weak();
	auto* left = findSDL("left host");
	auto* right = findSDL("right host");
	ASSERT_TRUE(left && right);
	auto& host = *a.getWindow();
	host.setContinuousRendering(true);
	b.getWindow()->setContinuousRendering(true);
	int tick{};
	host.onFrame([&] {
		SDL_Rect area{};
		int cursor{};
		switch (++tick) {
		case 4: focus(left, *editor.get()); break;
		case 16:
			EXPECT_EQ(SDL_GetKeyboardFocus(), left);
			EXPECT_TRUE(SDL_TextInputActive(left));
			EXPECT_FALSE(SDL_TextInputActive(right));
			EXPECT_TRUE(SDL_GetTextInputArea(left, &area, &cursor));
			EXPECT_GE(area.x, 360);
			EXPECT_LT(area.x, 640);
			EXPECT_GT(area.h, 0);
			EXPECT_GE(area.y, 0);
			EXPECT_LT(area.y + area.h, 320);
			sendText(left, "zhong", true);
			break;
		case 20:
			EXPECT_EQ(editor.get()->changes, 0);
			sendText(left, "中文");
			break;
		case 26:
			EXPECT_STREQ(editor.get()->window.root().c_str(), "中文");
			EXPECT_EQ(editor.get()->changes, 1);
			focus(right, *b.get());
			break;
		case 40:
			EXPECT_EQ(SDL_GetKeyboardFocus(), right);
			EXPECT_TRUE(SDL_TextInputActive(right));
			EXPECT_FALSE(SDL_TextInputActive(left));
			EXPECT_TRUE(SDL_GetTextInputArea(right, &area, &cursor));
			EXPECT_GE(area.x, 0);
			EXPECT_LT(area.x, 100);
			sendText(left, "过期");
			sendText(right, "wen", true);
			sendText(right, "文本");
			break;
		case 48:
			EXPECT_STREQ(b.get()->window.root().c_str(), "文本");
			EXPECT_EQ(b.get()->changes, 1);
			EXPECT_STREQ(editor.get()->window.root().c_str(), "中文");
			EXPECT_EQ(editor.get()->changes, 1);
			a.close();
			b.close();
			break;
		}
	});
	a.show();
	editor.show();
	b.show();
	app.run();
	EXPECT_EQ(tick, 48);
}


TEST(Wg2Acceptance, CapturedDragLeavesSourceAndReleasesOnce) {
	auto& app = Mk::engine();
	Mk::Window<Panel> aOwner(Mk::Floating{}.size(300, 200));
	aOwner.setTitle("drag source");
	auto a = aOwner.weak();
	Mk::Window<Panel> bOwner(Mk::Floating{}.size(300, 200));
	bOwner.setTitle("drag peer");
	auto b = bOwner.weak();
	auto* source = findSDL("drag source");
	auto* peer = findSDL("drag peer");
	ASSERT_TRUE(source && peer);
	auto id = SDL_GetWindowID(source);
	int tick{}, presses{}, releases{}, peerPresses{};
	bool down{}, outside{};
	auto motion = [&](float x) {
		SDL_Event event{};
		event.type = SDL_EVENT_MOUSE_MOTION;
		event.motion.windowID = id;
		event.motion.x = x;
		event.motion.y = 40;
		EXPECT_TRUE(SDL_PushEvent(&event));
	};
	auto button = [&](bool press) {
		SDL_Event event{};
		event.type = press ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
		event.button.windowID = id;
		event.button.button = SDL_BUTTON_LEFT;
		event.button.down = press;
		EXPECT_TRUE(SDL_PushEvent(&event));
	};
	SDL_SetWindowPosition(source, 180, 180);
	SDL_SetWindowPosition(peer, 540, 180);
	a.getWindow()->setContinuousRendering(true);
	b.getWindow()->setContinuousRendering(true);
	a.getWindow()->onFrame([&] {
		if (backend::IsMouseClicked()) ++presses;
		const bool active = backend::IsMouseDown();
		if (active && backend::GetMousePos().x > 300) outside = true;
		if (!active && down) ++releases;
		down = active;
		// SDL 自动捕获时，越界坐标仍附属于起点宿主。
		switch (++tick) {
		case 3: motion(40); button(true); break;
		case 7: motion(400); break;
		case 12: button(false); break;
		case 20: a.close(); b.close(); break;
		}
	});
	b.getWindow()->onFrame([&] { if (backend::IsMouseClicked()) ++peerPresses; });
	b.show();
	a.show();
	app.run();
	EXPECT_EQ(presses, 1);
	EXPECT_TRUE(outside);
	EXPECT_EQ(releases, 1);
	EXPECT_EQ(peerPresses, 0);
}

TEST(Wg2Acceptance, TabDragFloatsNativeHostAndDocksSameLogicalWindow) {
	struct Desktop { const char* title = "Desktop"; auto layout() { return Mk::ui::widget<Label<"desktop">>(); } };
	struct Tab {
		const char* title = "Tab";
		Mk::View<Tab> window;
		auto layout() { return Mk::ui::widget<Label<"label">>(); }
	int value{};
		void onMessage(int n) { value += n; }
	};
	auto& app = Mk::engine();
	Mk::Window<Desktop> hostOwner(Mk::Floating{}.size(640, 360));
	hostOwner.setTitle("drag tab group");
	auto host = hostOwner.weak();
	Mk::Window<Tab> aOwner(hostOwner, Mk::Embedded::fill());
	aOwner.setTitle("Alpha");
	auto a = aOwner.weak();
	Mk::Window<Tab> bOwner(hostOwner, Mk::Embedded::fill());
	bOwner.setTitle("Beta");
	auto b = bOwner.weak();
	auto& w = *host.getWindow();
	auto* source = findSDL("drag tab group");
	ASSERT_TRUE(source);
	const auto id = SDL_GetWindowID(source);
	const auto original = a.id();
	auto* model = a.get();
	auto messages = a.endpoint<int>();
	auto motion = [&](float dx, float dy) {
		auto content = w.contentRect();
		SDL_Event event{};
		event.type = SDL_EVENT_MOUSE_MOTION;
		event.motion.windowID = id;
		event.motion.x = content.x + dx;
		event.motion.y = content.y + dy;
		EXPECT_TRUE(SDL_PushEvent(&event));
	};
	auto button = [&](bool press) {
		SDL_Event event{};
		event.type = press ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
		event.button.windowID = id;
		event.button.button = SDL_BUTTON_LEFT;
		event.button.down = press;
		EXPECT_TRUE(SDL_PushEvent(&event));
	};
	int tick{};
	w.setContinuousRendering(true);
	const double deadline = Mk::wg2::backend::Now() + 3;
	w.onFrame([&] {
		if (tick == 15 && a.getWindow()->embedded() && Mk::wg2::backend::Now() < deadline) return;
		switch (++tick) {
		case 4: motion(12, 9); break;
		case 5: motion(12, 9); button(true); break;
		case 6: motion(31, 14); break;
		case 7: case 8: motion(700, 90); break;
		case 9: motion(700, 90); button(false); break;
		case 16:
			EXPECT_FALSE(a.getWindow()->embedded());
			EXPECT_NE(a.getWindow()->nativeWindowHandle(), w.nativeWindowHandle());
			EXPECT_TRUE(b.getWindow()->visible());
			EXPECT_TRUE(messages.post(2));
			a.dock(Mk::Embedded::fill());
			break;
		case 23:
			EXPECT_TRUE(a.getWindow()->embedded());
			EXPECT_EQ(a.getWindow()->nativeWindowHandle(), w.nativeWindowHandle());
			EXPECT_EQ(a.get(), model);
			EXPECT_EQ(a.id(), original);
			EXPECT_EQ(a.get()->value, 2);
			EXPECT_TRUE(a.getWindow()->visible());
			EXPECT_FALSE(b.getWindow()->visible());
			host.close();
			break;
		}
	});
	host.show();
	a.show();
	b.show();
	app.run();
	EXPECT_EQ(tick, 23);
}

TEST(Wg2Acceptance, FloatingCentersOnVisibleParentAndRecoversOffscreenLayout) {
	auto& app = Mk::engine();
	Mk::Window<Panel> hostOwner(Mk::Floating{}.size(640, 360));
	hostOwner.setTitle("partial owner");
	auto host = hostOwner.weak();
	auto& w = *host.getWindow();
	auto* source = findSDL("partial owner");
	ASSERT_TRUE(source);
	SDL_Rect area{};
	EXPECT_TRUE(SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &area));
	SDL_SetWindowPosition(source, area.x - 240, area.y + 120);
	host.show();
	w.setContinuousRendering(true);
	std::optional<Mk::Window<Panel>> childOwner;
	Mk::WindowRef<Panel> child;
	int tick{};
	w.onFrame([&] {
		switch (++tick) {
		case 3:
			child = childOwner.emplace(hostOwner, Mk::Floating().size(220, 180).center()).weak();
			child.show();
			break;
		case 8: {
			const auto parent = w.layoutState();
			auto& floating = *child.getWindow();
			auto rect = floating.layoutState();
			const int left = std::max(parent.x, area.x);
			const int right = std::min(parent.x + parent.width, area.x + area.w);
			EXPECT_NEAR(rect.x, left + (right - left - rect.width) / 2, 3);
			EXPECT_TRUE(floating.layoutReachable(rect));
			rect.width = 112;
			EXPECT_TRUE(floating.layoutReachable(rect));
			rect.x = rect.y = -900000;
			EXPECT_FALSE(floating.layoutReachable(rect));
			floating.restoreLayout(rect);
			break;
		}
		case 13:
			EXPECT_TRUE(child.getWindow()->layoutReachable(child.getWindow()->layoutState()));
			host.close();
			break;
		}
	});
	app.run();
	EXPECT_EQ(tick, 13);
}

// 只操作本测试窗口拥有的系统对话框，不向桌面发送全局按键。
TEST(Wg2Desktop, FileDialogMultiplePathsAndCancel) {
	if (!std::getenv("MKUI_DESKTOP_DIALOG")) GTEST_SKIP() << "Requires interactive Windows desktop";
	const std::filesystem::path a = std::filesystem::absolute(__FILE__);
	const auto b = a.parent_path() / "wg2_components_table_test.cpp";
	ASSERT_TRUE(std::filesystem::exists(a) && std::filesystem::exists(b));
	const auto selection = L"\"" + a.wstring() + L"\" \"" + b.wstring() + L"\"";
	auto& app = Mk::engine();
	Mk::Window<Panel> handleOwner(Mk::Floating{}.size(420, 220));
	handleOwner.setTitle("dialog owner");
	auto handle = handleOwner.weak();
	auto& w = *handle.getWindow();
	const auto owner = reinterpret_cast<HWND>(w.nativeWindowHandle());
	const auto ui = std::this_thread::get_id();
	FileDialog dialog;
	int delivered = 0;
	bool submitted = false;
	const auto deadline = backend::Now() + 10;
	w.watchFileDialog(dialog, [&](FileDialog::Result result) {
		EXPECT_EQ(std::this_thread::get_id(), ui);
		EXPECT_FALSE(dialog.busy());
		EXPECT_TRUE(result.error.empty()) << result.error;
		if (++delivered == 1) {
			EXPECT_EQ(result.status, FileDialog::Status::Selected);
			EXPECT_EQ(result.paths.size(), 2u);
			if (!result.paths.empty()) EXPECT_EQ(result.path, result.paths.front());
			for (const auto& expected : {a, b}) {
				const auto bytes = expected.u8string();
				EXPECT_TRUE(std::ranges::contains(result.paths, std::string(bytes.begin(), bytes.end())));
			}
			dialog.openMultiple("MKUI cancel batch");
		} else {
			EXPECT_EQ(result.status, FileDialog::Status::Cancelled);
			EXPECT_TRUE(result.paths.empty() && result.path.empty());
			handle.close();
		}
	});
	w.setContinuousRendering(true);
	w.onFrame([&] {
		if (w.frameIndex() == 1) {
			dialog.openMultiple("MKUI select batch", {{"C++", "*.cpp;*.h"}});
			return;
		}
		if (backend::Now() > deadline) {
			ADD_FAILURE() << "Timed out waiting for native dialog, submitted=" << submitted;
			handle.close();
			return;
		}
		auto box = FindWindowW(L"#32770", delivered ? L"MKUI cancel batch" : L"MKUI select batch");
		if (!box || GetWindow(box, GW_OWNER) != owner || !IsWindowVisible(box)) return;
		if (delivered) {
			PostMessageW(box, WM_CLOSE, 0, 0);
			return;
		}
		if (submitted) return;
		HWND edit{};
		EnumChildWindows(box, [](HWND child, LPARAM data) -> BOOL {
			wchar_t name[64]{};
			GetClassNameW(child, name, 64);
			if (std::wstring_view(name) != L"Edit" || !IsWindowVisible(child)) return TRUE;
			GetClassNameW(GetParent(child), name, 64);
			if (std::wstring_view(name) != L"ComboBox") return TRUE;
			*reinterpret_cast<HWND*>(data) = child;
			return FALSE;
		}, reinterpret_cast<LPARAM>(&edit));
		if (!edit || !SetWindowTextW(edit, selection.c_str())) return;
		submitted = PostMessageW(box, WM_COMMAND, IDOK, reinterpret_cast<LPARAM>(GetDlgItem(box, IDOK)));
	});
	handle.show();
	app.run();
	EXPECT_TRUE(submitted);
	EXPECT_EQ(delivered, 2);
}

TEST(Wg2Desktop, MixedDpiMonitors) {
	ASSERT_TRUE(backend::AcquireWindowBackend());
	VideoSession video;
	int count{};
	auto* ids = SDL_GetDisplays(&count);
	const auto primary = SDL_GetPrimaryDisplay();
	const float scale = SDL_GetDisplayContentScale(primary);
	SDL_DisplayID other{};
	for (int i = 0; i < count; ++i)
		if (std::abs(SDL_GetDisplayContentScale(ids[i]) - scale) > .01f) other = ids[i];
	SDL_free(ids);
	if (!other) GTEST_SKIP() << "Active displays=" << count << ", primary scale=" << scale
		<< ". Requires a second display with different scaling.";
	Mk::Window<Panel> hOwner(Mk::Floating{}.size(480, 280));
	hOwner.setTitle("cross-screen");
	auto h = hOwner.weak();
	auto* target = findSDL("cross-screen");
	ASSERT_TRUE(target);
	const auto base = h.getWindow()->fontSize();
	const auto startScale = SDL_GetWindowDisplayScale(target);
	auto move = [&](SDL_DisplayID monitor) {
		SDL_Rect work{};
		EXPECT_TRUE(SDL_GetDisplayUsableBounds(monitor, &work));
		EXPECT_TRUE(SDL_SetWindowPosition(target, work.x + 40, work.y + 40));
	};
	int tick{};
	h.getWindow()->setContinuousRendering(true);
	h.getWindow()->onFrame([&] {
		switch (++tick) {
		case 5: move(other); break;
		case 50:
			EXPECT_EQ(SDL_GetDisplayForWindow(target), other);
			EXPECT_NEAR(h.getWindow()->fontSize(), base * SDL_GetWindowDisplayScale(target) / startScale, 1.f);
			move(primary);
			break;
		case 95:
			EXPECT_EQ(SDL_GetDisplayForWindow(target), primary);
			EXPECT_NEAR(h.getWindow()->fontSize(), base, 1.f);
			h.close();
			break;
		}
	});
	h.show();
	Mk::engine().run();
	EXPECT_EQ(tick, 95);
}

// 仅显式启用时运行。每次按键前确认测试输入框仍是前台焦点。
TEST(Wg2Desktop, PinyinComposition) {
	if (!std::getenv("MKUI_DESKTOP_IME")) GTEST_SKIP() << "Requires interactive IME session";
	auto& app = Mk::engine();
	Mk::Window<Panel> aOwner(Mk::Floating{}.size(680, 300));
	aOwner.setTitle("IME nested host");
	auto a = aOwner.weak();
	Mk::Window<Editor> nestedOwner(aOwner, Mk::Embedded::right(280));
	nestedOwner.setTitle("IME nested");
	auto nested = nestedOwner.weak();
	Mk::Window<Editor> bOwner(Mk::Floating{}.size(540, 260));
	bOwner.setTitle("IME independent");
	auto b = bOwner.weak();
	auto* left = findSDL("IME nested host");
	auto* right = findSDL("IME independent");
	ASSERT_TRUE(left && right);
	int tick{}, nativePreedit{}, sent{}, waitFrames{};
	bool interrupted{};
	DWORD initialMode{}, initialSentence{};
	bool restore{};
	auto& w = *a.getWindow();
	w.setContinuousRendering(true);
	w.setFrameLimit(60);
	b.getWindow()->setContinuousRendering(true);
	w.onFrame([&] {
		const int part = tick / 95;
		const int step = tick++ % 95 + 1;
		auto* target = part ? right : left;
		auto& editor = part ? *b.get() : *nested.get();
		auto hwnd = reinterpret_cast<HWND>((part ? b.getWindow() : &w)->nativeWindowHandle());
		if (step == 5) focus(target, editor);
		const bool foreground = GetForegroundWindow() == hwnd;
		const bool focused = GetFocus() == hwnd && SDL_GetKeyboardFocus() == target;
		const bool editing = SDL_TextInputActive(target);
		const bool modifiers = (GetKeyState(VK_CONTROL) | GetKeyState(VK_MENU) | GetKeyState(VK_LWIN) |
			GetKeyState(VK_RWIN) | GetKeyState(VK_SHIFT)) & 0x8000;
		const bool ready = foreground && focused && editing && !modifiers;
		// 系统焦点和 SDL 文本所有权异步到达。首键之前有限等待，中途失焦就停止本段输入。
		if ((step == 15 || step == 25) && !ready && waitFrames < 120) {
			++waitFrames;
			--tick;
			return;
		}
		if (step == 15 && ready) {
			if (auto imc = ImmGetContext(hwnd)) {
				if (ImmGetConversionStatus(imc, &initialMode, &initialSentence) && !(initialMode & IME_CMODE_NATIVE))
					restore = ImmSetConversionStatus(imc, initialMode | IME_CMODE_NATIVE, initialSentence);
				ImmReleaseContext(hwnd, imc);
			}
		}
		if (step >= 25 && step < 70 && step % 5 == 0) {
			auto key = WORD("ZHONGWEN "[(step - 25) / 5]);
			if (!ready && !interrupted) {
				interrupted = true;
				std::println("host={} interrupted step={} foreground={} focus={} editing={} modifiers={}",
					part, step, foreground, focused, editing, modifiers);
			}
			if (!interrupted) {
				INPUT events[2]{};
				events[0].type = events[1].type = INPUT_KEYBOARD;
				events[0].ki.wVk = events[1].ki.wVk = key;
				events[1].ki.dwFlags = KEYEVENTF_KEYUP;
				auto count = SendInput(2, events, sizeof(INPUT));
				EXPECT_EQ(count, 2u);
				if (count == 2) ++sent;
				else interrupted = true;
			}
		}
		if (auto imc = ImmGetContext(hwnd)) {
			if (ImmGetCompositionStringW(imc, GCS_COMPSTR, nullptr, 0) > 0 && ++nativePreedit == 1) {
				CANDIDATEFORM cf{};
				COMPOSITIONFORM form{};
				SDL_Rect caret{};
				int cursor{};
				EXPECT_TRUE(ImmGetCandidateWindow(imc, 0, &cf));
				EXPECT_TRUE(ImmGetCompositionWindow(imc, &form));
				EXPECT_TRUE(SDL_GetTextInputArea(target, &caret, &cursor));
				EXPECT_FALSE(SDL_TextInputActive(part ? left : right));
				EXPECT_NEAR(cf.ptCurrentPos.x, caret.x, 2);
				EXPECT_NEAR(cf.ptCurrentPos.y, caret.y, 2);
				EXPECT_NEAR(form.ptCurrentPos.x, caret.x, 2);
				EXPECT_NEAR(form.ptCurrentPos.y, caret.y, 2);
				if (!part) EXPECT_GE(caret.x, 380);
				std::println("host={} caret={},{} nativeCandidate={},{}", part, caret.x, caret.y,
					cf.ptCurrentPos.x, cf.ptCurrentPos.y);
			}
			if (step == 95 && restore) {
				EXPECT_TRUE(ImmSetConversionStatus(imc, initialMode, initialSentence));
				restore = false;
			}
			ImmReleaseContext(hwnd, imc);
		}
		if (step == 95) {
			std::println("host={} preeditFrames={} changes={} sent={} waitFrames={}",
				part, nativePreedit, editor.changes, sent, waitFrames);
			EXPECT_EQ(sent, 9);
			sent = waitFrames = 0;
			interrupted = false;
			EXPECT_TRUE(std::string_view(editor.window.root().c_str()) == "中文");
			EXPECT_EQ(editor.changes, 1);
			EXPECT_GT(nativePreedit, 0);
			nativePreedit = 0;
			if (part) {
				EXPECT_EQ(nested.get()->changes, 1);
				a.close();
				b.close();
			}
		}
	});
	a.show();
	nested.show();
	b.show();
	app.run();
	EXPECT_EQ(tick, 190);
}
} // namespace
#endif
