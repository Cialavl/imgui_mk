module;
#include <gtest/gtest.h>
#ifdef _WIN32
#include <windows.h>
#include <SDL3/SDL.h>
#endif

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

#ifdef _WIN32
namespace {

struct PostScreen {
	const char* title = "PostScreen";
	Mk::View<PostScreen> window;
	auto layout() { return Mk::ui::widget<Mk::wg2::Label<"probe">>(); }
	Mk::CloseAction action = Mk::CloseAction::Close;
	std::function<void()> onCleanup;
	void init() {
		auto& w = window.host();
		w.onCloseRequest([this] { return action; });
		w.onClosing([this] { if (onCleanup) onCleanup(); });
	}
};

TEST(Wg2PostNative, ChangedControlWakesIdleHost) {
	Mk::Window<PostScreen> handleOwner(Mk::Floating{}.size(320, 180));
	handleOwner.setTitle("property wake");
	auto handle = handleOwner.weak();
	ASSERT_TRUE(handle);
	auto& win = *handle.getWindow();
	auto& title = handle.get()->window.root();
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	unsigned long long last = 0;
	bool changed = false;
	win.onFrame([&] {
		const auto frame = win.frameIndex();
		if (changed) {
			EXPECT_GT(frame, last);
			win.close();
			return;
		}
		// 空闲逻辑 tick 不提交 GPU 帧。此时只改属性，下一轮应恢复提交。
		if (frame && frame == last) {
			title.text = "updated";
			changed = true;
		} else if (std::chrono::steady_clock::now() > deadline) {
			win.close();
		}
		last = frame;
	});
	handle.show();
	Mk::engine().run();
	EXPECT_TRUE(changed);
}

struct UpdateScreen {
	const char* title = "UpdateScreen";
	Mk::View<UpdateScreen> window;
	auto layout() { return Mk::ui::widget<Mk::wg2::VBox<"root", Mk::wg2::FnWidget<"source", std::function<void()>>, Mk::wg2::Label<"result">>>(); }
	int draws{};
	std::uint64_t initial{};
	void init() {
		window.root().at<"source">().fn = [this] {
			if (++draws == 1) {
				initial = Mk::wg2::widgetChrome(window.root()).version;
				auto& label = window.root().at<"result">();
				label.text = "one";
				label.text = "two";
			}
		};
	}
};

TEST(Wg2PostNative, DrawingKeepsNextBatchAndDeduplicatesParents) {
	Mk::Window<UpdateScreen> handleOwner(Mk::Floating{}.size(300, 200));
	handleOwner.setTitle("queued properties");
	auto handle = handleOwner.weak();
	auto& w = *handle.getWindow();
	w.setContinuousRendering(true);
	w.onFrame([&] {
		auto& s = *handle.get();
		auto& result = Mk::wg2::widgetChrome(s.window.root().at<"result">());
		if (s.draws == 1) {
			EXPECT_NE(result.dirty, Mk::Dirty::None);
			EXPECT_EQ(Mk::wg2::widgetChrome(s.window.root()).version, s.initial + 1);
		}
		if (s.draws == 2) {
			EXPECT_EQ(result.dirty, Mk::Dirty::None);
			EXPECT_EQ(s.window.root().at<"result">().text, "two");
			w.close();
		}
	});
	handle.show();
	Mk::engine().run();
	EXPECT_FALSE(handle);
}

struct UploadScreen {
	const char* title = "UploadScreen";
	Mk::View<UploadScreen> window;
	auto layout() { return Mk::ui::column(Mk::wg2::IdTag<"root">{}).children(
		Mk::ui::widget<Mk::wg2::Image<"texture">>(),
		Mk::ui::label(Mk::wg2::IdTag<"caption">{}, "纹理更新")); }
};

TEST(Wg2PostNative, ResizeAndReplaceTextureWhilePeerRenders) {
	auto& app = Mk::engine();
	Mk::Window<UploadScreen> sourceOwner(Mk::Floating{}.size(360, 240));
	sourceOwner.setTitle("upload host");
	auto source = sourceOwner.weak();
	Mk::Window<PostScreen> peerOwner(Mk::Floating{}.size(320, 200));
	peerOwner.setTitle("upload peer");
	auto peer = peerOwner.weak();
	auto& w = *source.getWindow();
	auto& other = *peer.getWindow();
	int frames{}, otherFrames{};
	w.setContinuousRendering(true);
	other.setContinuousRendering(true);
	w.setFrameLimit(120);
	w.onFrame([&] {
		auto& image = source.get()->window[Mk::wg2::IdTag<"texture">{}];
		const auto old = image.tex.get();
		++frames;
		const std::array<std::uint8_t, 4> pixel{std::uint8_t(frames), 120, 180, 255};
		const auto fresh = Mk::wg2::loadTextureRGBA(pixel, 1, 1);
		EXPECT_TRUE(fresh);
		image.tex = fresh;
		if (old) {
			Mk::wg2::deleteTexture(old);
			EXPECT_NE(Mk::wg2::textureOr(old), old);
		}
		if (frames % 3 == 0) {
			auto rect = w.layoutState();
			rect.width = 320 + 10 * frames;
			w.restoreLayout(rect);
			w.rescale(frames % 2 ? 18.f : 16.f);
		}
		if (frames == 18) w.close();
	});
	other.onFrame([&] {
		++otherFrames;
		if (!source || otherFrames > 200) other.close();
	});
	source.show();
	peer.show();
	app.run();
	EXPECT_EQ(frames, 18);
	EXPECT_GT(otherFrames, 1);
	EXPECT_FALSE(source || peer);
}

TEST(Wg2PostNative, IdleWakePostsAnEventToTheUiThread) {
	Mk::Window<PostScreen> winHandleOwner(Mk::Floating{}.size(320, 180));
	winHandleOwner.setTitle("post idle");
	auto winHandle = winHandleOwner.weak();
	auto& win = *winHandle.getWindow();
	ASSERT_TRUE(win.valid());
	win.hide();
	const auto uiThread = std::this_thread::get_id();
	int calls = 0;
	auto startProducer = [&] {
		Mk::wg2::backend::PollEvents();
		GetQueueStatus(QS_POSTMESSAGE);
		std::jthread producer([&, ui = win.poster()] {
			EXPECT_TRUE(ui.post([&] {
				EXPECT_EQ(std::this_thread::get_id(), uiThread);
				EXPECT_FALSE(win.visible());
				++calls;
				EXPECT_EQ(win.frameIndex(), 0u);
				win.close();
			}));
		});
		producer.join();
		EXPECT_TRUE(SDL_HasEvents(SDL_EVENT_USER, SDL_EVENT_LAST));
	};
	ASSERT_TRUE(win.post(startProducer));
	Mk::engine().run();
	EXPECT_EQ(calls, 1);
	EXPECT_FALSE(winHandle);
}

TEST(Wg2PostNative, NestedModalsBlockOnlyTheirOwnWindowHierarchy) {
	auto& app = Mk::engine();
	Mk::Window<PostScreen> rootOwner(Mk::Floating{}.size(400, 250));
	rootOwner.setTitle("modal root");
	auto root = rootOwner.weak();
	Mk::Window<PostScreen> firstOwner(rootOwner, Mk::Floating().size(320, 180).modal());
	firstOwner.setTitle("modal outer");
	auto first = firstOwner.weak();
	Mk::Window<PostScreen> secondOwner(firstOwner, Mk::Floating().size(260, 150).modal());
	secondOwner.setTitle("modal inner");
	auto second = secondOwner.weak();
	Mk::Window<PostScreen> peerOwner(Mk::Floating{}.size(350, 210));
	peerOwner.setTitle("modal peer");
	auto peer = peerOwner.weak();
	root.show();
	first.show();
	second.show();
	peer.show();
	Mk::wg2::backend::PollEvents();
	auto closeButton = [](std::string_view title) {
		int count{};
		auto** windows = SDL_GetWindows(&count);
		SDL_WindowID id{};
		for (int i = 0; i < count; ++i)
			if (title == SDL_GetWindowTitle(windows[i])) id = SDL_GetWindowID(windows[i]);
		SDL_free(windows);
		ASSERT_NE(id, 0u);
		SDL_Event close{};
		close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
		close.window.windowID = id;
		EXPECT_TRUE(SDL_PushEvent(&close));
	};
	closeButton("modal root");
	closeButton("modal outer");
	closeButton("modal peer");
	second.dock(Mk::Embedded::fill());
	int ticks{};
	root.getWindow()->setContinuousRendering(true);
	root.getWindow()->onFrame([&] {
		++ticks;
		if (ticks == 2) {
			EXPECT_TRUE(first && second);
			EXPECT_FALSE(peer);
			if (second) EXPECT_FALSE(second.getWindow()->embedded());
			second.hide();
			closeButton("modal outer");
		}
		if (ticks == 4) {
			EXPECT_FALSE(first || second);
			root.close();
		}
	});
	app.run();
	EXPECT_EQ(ticks, 4);
}

TEST(Wg2PostNative, WorkspaceRejectsModalInInactiveBranchAtomically) {
	auto& app = Mk::engine();
	Mk::Window<PostScreen> rootOwner(Mk::Floating{}.size(600, 340));
	rootOwner.setTitle("editor");
	auto root = rootOwner.weak();
	Mk::Window<PostScreen> firstOwner(rootOwner, Mk::Embedded::fill());
	firstOwner.setTitle("first");
	auto first = firstOwner.weak();
	Mk::Window<PostScreen> secondOwner(rootOwner, Mk::Embedded::fill());
	secondOwner.setTitle("second");
	auto second = secondOwner.weak();
	Mk::Window<PostScreen> innerOwner(firstOwner, Mk::Embedded::left(150));
	innerOwner.setTitle("inner");
	auto inner = innerOwner.weak();
	Mk::Window<PostScreen> modalOwner(innerOwner, Mk::Floating().size(300, 180).modal());
	modalOwner.setTitle("modal");
	auto modal = modalOwner.weak();
	auto& w = *root.getWindow();
	w.setLayoutKey("editor");
	first.getWindow()->setLayoutKey("first");
	second.getWindow()->setLayoutKey("second");
	inner.getWindow()->setLayoutKey("inner");
	modal.getWindow()->setLayoutKey("modal");
	root.show();
	first.show();
	inner.show();
	second.show();
	const auto saved = w.saveWorkspace();
	EXPECT_TRUE(second.getWindow()->visible());
	EXPECT_FALSE(inner.getWindow()->visible());
	auto invalid = saved;
	const std::string hidden = "\"modal\" \"inner\" -1 0 0 0 0 1 ";
	auto pos = invalid.find(hidden);
	ASSERT_NE(pos, std::string::npos);
	invalid.replace(pos, hidden.size(), "\"modal\" \"inner\" -1 0 0 0 1 1 ");
	EXPECT_FALSE(w.restoreWorkspace(invalid));
	EXPECT_EQ(saved, w.saveWorkspace());
	EXPECT_FALSE(modal.getWindow()->visible());
	second.hide();
	(void)w.saveWorkspace();
	modal.show();
	EXPECT_TRUE(modal.getWindow()->visible());
	EXPECT_TRUE(w.restoreWorkspace(saved));
	EXPECT_FALSE(modal.getWindow()->visible());
	EXPECT_TRUE(second.getWindow()->visible());
	root.close();
	app.run();
}

TEST(Wg2PostNative, ActiveModalCannotBeDockedByWorkspaceRestore) {
	auto& app = Mk::engine();
	Mk::Window<PostScreen> rootOwner(Mk::Floating{}.size(640, 360));
	rootOwner.setTitle("root");
	auto root = rootOwner.weak();
	Mk::Window<PostScreen> panelOwner(rootOwner, Mk::Embedded::right(180));
	panelOwner.setTitle("panel");
	auto panel = panelOwner.weak();
	auto& w = *root.getWindow();
	w.setLayoutKey("owner");
	panel.getWindow()->setLayoutKey("panel");
	root.show();
	panel.show();
	const auto saved = w.saveWorkspace();
	w.setContinuousRendering(true);
	int tick{};
	const double deadline = Mk::wg2::backend::Now() + 3;
	w.onFrame([&] {
		if (tick == 4 && panel.getWindow()->embedded() && Mk::wg2::backend::Now() < deadline) return;
		if (++tick == 2) panel.floatOut(Mk::Floating().size(300, 200).modal());
		if (tick == 5) {
			EXPECT_TRUE(panel.getWindow()->visible());
			EXPECT_FALSE(panel.getWindow()->embedded());
			EXPECT_FALSE(w.restoreWorkspace(saved));
		}
		if (tick == 8) {
			EXPECT_FALSE(panel.getWindow()->embedded());
			panel.hide();
			EXPECT_TRUE(w.restoreWorkspace(saved));
		}
		if (tick == 12) {
			EXPECT_TRUE(panel.getWindow()->embedded());
			EXPECT_TRUE(panel.getWindow()->visible());
			root.close();
		}
	});
	app.run();
	EXPECT_EQ(tick, 12);
}

TEST(Wg2PostNative, KeyEventsStayWithTheirWindowContext) {
	Mk::Window<PostScreen> leftHandleOwner(Mk::Floating{}.size(320, 180));
	leftHandleOwner.setTitle("keyboard left");
	auto leftHandle = leftHandleOwner.weak();
	auto& left = *leftHandle.getWindow();
	Mk::Window<PostScreen> rightHandleOwner(Mk::Floating{}.size(320, 180));
	rightHandleOwner.setTitle("keyboard right");
	auto rightHandle = rightHandleOwner.weak();
	auto& right = *rightHandle.getWindow();
	ASSERT_TRUE(left.valid() && right.valid());
	left.show();
	right.show();
	Mk::wg2::backend::PollEvents();
	int n{};
	auto** windows = SDL_GetWindows(&n);
	SDL_WindowID a{}, b{};
	for (int i = 0; i < n; ++i) {
		const auto title = std::string_view(SDL_GetWindowTitle(windows[i]));
		if (title == "keyboard left") a = SDL_GetWindowID(windows[i]);
		if (title == "keyboard right") b = SDL_GetWindowID(windows[i]);
	}
	SDL_free(windows);
	ASSERT_TRUE(a && b && a != b);
	auto sendKey = [](SDL_WindowID id, SDL_Keycode code, SDL_Scancode scan) {
		SDL_Event focus{};
		focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
		focus.window.windowID = id;
		EXPECT_TRUE(SDL_PushEvent(&focus));
		SDL_Event key{};
		key.type = SDL_EVENT_KEY_DOWN;
		key.key.down = true;
		key.key.windowID = id;
		key.key.key = code;
		key.key.scancode = scan;
		EXPECT_TRUE(SDL_PushEvent(&key));
	};
	sendKey(a, SDLK_F10, SDL_SCANCODE_F10);
	sendKey(b, SDLK_F11, SDL_SCANCODE_F11);
	using Mk::wg2::Key;
	int receivedA{}, receivedB{};
	left.setContinuousRendering(true);
	right.setContinuousRendering(true);
	left.onFrame([&] {
		if (wg2test::keyPressed(Key::F10)) ++receivedA;
		EXPECT_FALSE(wg2test::keyPressed(Key::F11));
		if (left.frameIndex() >= 4) left.close();
	});
	right.onFrame([&] {
		if (wg2test::keyPressed(Key::F11)) ++receivedB;
		EXPECT_FALSE(wg2test::keyPressed(Key::F10));
		if (right.frameIndex() >= 4) right.close();
	});
	Mk::engine().run();
	EXPECT_EQ(receivedA, 1);
	EXPECT_EQ(receivedB, 1);
}

TEST(Wg2PostNative, MinimizedReceivesAllOutcomesBeforeFirstRestoredFrame) {
	Mk::Window<PostScreen> winHandleOwner(Mk::Floating{}.size(320, 180));
	winHandleOwner.setTitle("post minimized");
	auto winHandle = winHandleOwner.weak();
	auto& win = *winHandle.getWindow();
	ASSERT_TRUE(win.valid());
	win.show();
	const auto handle = reinterpret_cast<HWND>(win.nativeWindowHandle());
	ShowWindow(handle, SW_MINIMIZE);
	ASSERT_TRUE(IsIconic(handle));
	const auto before = win.frameIndex();
	std::vector<int> outcomes;
	std::jthread worker([&, ui = win.poster()] {
		for (int outcome : {1, -1, 0}) {
			EXPECT_TRUE(ui.post([&, outcome] {
				EXPECT_TRUE(IsIconic(handle));
				EXPECT_EQ(win.frameIndex(), before);
				outcomes.push_back(outcome);
			}));
		}
	});
	worker.join();
	ASSERT_TRUE(win.post([&] {
		EXPECT_EQ(outcomes, (std::vector<int>{1, -1, 0}));
		EXPECT_TRUE(win.post([&] {
			EXPECT_TRUE(IsIconic(handle));
			EXPECT_EQ(win.frameIndex(), before);
			ShowWindow(handle, SW_RESTORE);
		}));
	}));
	win.onFrame([&] {
		EXPECT_EQ(win.frameIndex(), before + 1);
		EXPECT_EQ(outcomes, (std::vector<int>{1, -1, 0}));
		win.close();
	});
	Mk::engine().run();
	EXPECT_FALSE(winHandle);
}

TEST(Wg2PostNative, VisibilityPostsWaitUntilAfterFirstFrame) {
	Mk::Window<PostScreen> handleOwner(Mk::Floating{}.size(320, 180));
	handleOwner.setTitle("batch and visibility");
	auto handle = handleOwner.weak();
	auto& win = *handle.getWindow();
	std::string order;
	int frames{};
	win.setContinuousRendering(true);
	win.onShow([&] {
		order += 'S';
		EXPECT_TRUE(win.post([&] { order += 'N'; }));
	});
	ASSERT_TRUE(win.post([&] { order += 'Q'; }));
	win.onFrame([&] {
		if (++frames == 1) {
			EXPECT_EQ(order, "SQ");
			order += 'F';
		} else {
			EXPECT_EQ(order, "SQFN");
			handle.close();
		}
	});
	handle.show();
	Mk::engine().run();
	EXPECT_EQ(frames, 2);
}

TEST(Wg2PostNative, CloseButtonHidesBeforeQueuedActionsRun) {
	Mk::Window<PostScreen> winHandleOwner(Mk::Floating{}.size(320, 180));
	winHandleOwner.setTitle("post hidden");
	auto winHandle = winHandleOwner.weak();
	auto& win = *winHandle.getWindow();
	ASSERT_TRUE(win.valid());
	win.show();
	winHandle.get()->action = Mk::CloseAction::Hide;
	int calls = 0;
	ASSERT_TRUE(win.post([&] {
		EXPECT_FALSE(win.visible());
		++calls;
		winHandle.get()->action = Mk::CloseAction::Close;
		win.show();
	}));
	EXPECT_EQ(calls, 0);
	SendMessageW(reinterpret_cast<HWND>(win.nativeWindowHandle()), WM_CLOSE, 0, 0);
	ASSERT_TRUE(win.post([&] { EXPECT_TRUE(win.visible()); }));
	win.onFrame([&] { win.close(); });
	Mk::engine().run();
	EXPECT_EQ(calls, 1);
}

TEST(Wg2PostNative, ParentCloseCancelsBothBatchesAndPreservesOtherWindow) {
	Mk::Window<PostScreen> parentHandleOwner(Mk::Floating{}.size(320, 180));
	parentHandleOwner.setTitle("post parent");
	auto parentHandle = parentHandleOwner.weak();
	auto& parent = *parentHandle.getWindow();
	Mk::Window<PostScreen> childHandleOwner(parentHandleOwner, Mk::Floating().size(320, 180));
	childHandleOwner.setTitle("post child");
	auto childHandle = childHandleOwner.weak();
	auto& child = *childHandle.getWindow();
	Mk::Window<PostScreen> otherHandleOwner(Mk::Floating{}.size(320, 180));
	otherHandleOwner.setTitle("post other");
	auto otherHandle = otherHandleOwner.weak();
	auto& other = *otherHandle.getWindow();
	ASSERT_TRUE(parent.valid() && child.valid() && other.valid());
	const auto old = parent.poster();
	const auto alias = parentHandle;
	const auto childPoster = child.poster();
	int closed = 0;
	int delivered = 0;
	parentHandle.get()->onCleanup = [&] {
		++closed;
		EXPECT_TRUE(parent.valid());
		EXPECT_GT(parent.layoutState().width, 0);
		EXPECT_FALSE(old.post([] {}));
		EXPECT_FALSE(childPoster.post([] {}));
	};
	ASSERT_TRUE(alias.getWindow()->post([alias] { alias.close(); }));
	ASSERT_TRUE(old.post([] { ADD_FAILURE() << "closed parent"; }));
	ASSERT_TRUE(child.post([] { ADD_FAILURE() << "closed child"; }));
	ASSERT_TRUE(other.post([&] {
		++delivered;
		other.close();
	}));
	Mk::engine().run();
	EXPECT_EQ(closed, 1);
	EXPECT_EQ(delivered, 1);
	Mk::Window<PostScreen> replacementHandleOwner(Mk::Floating{}.size(320, 180));
	replacementHandleOwner.setTitle("post replacement");
	auto replacementHandle = replacementHandleOwner.weak();
	auto& replacement = *replacementHandle.getWindow();
	ASSERT_TRUE(replacement.valid());
	EXPECT_FALSE(old.post([] {}));
	ASSERT_TRUE(replacement.post([&] { replacement.close(); }));
	Mk::engine().run();
}

TEST(Wg2PostNative, CloseRacesWithProducersAndRejectsLatePosts) {
	Mk::Window<PostScreen> winHandleOwner(Mk::Floating{}.size(320, 180));
	winHandleOwner.setTitle("post close");
	auto winHandle = winHandleOwner.weak();
	auto& win = *winHandle.getWindow();
	ASSERT_TRUE(win.valid());
	auto ui = win.poster();
	ASSERT_TRUE(ui.post([] { ADD_FAILURE() << "closed before run"; }));
	std::barrier start(2);
	std::latch closed(1);
	std::jthread worker([&, ui] {
		start.arrive_and_wait();
		for (int i = 0; i < 100; ++i) {
			if (!ui.post([] { ADD_FAILURE() << "cancelled task"; })) break;
		}
		closed.wait();
		EXPECT_FALSE(ui.post([] {}));
	});
	start.arrive_and_wait();
	winHandle.close();
	closed.count_down();
	worker.join();
	Mk::engine().run();
	EXPECT_FALSE(ui.post([] {}));
}

TEST(Wg2PostNative, CopiedHandleAndNestedRunShareOneBatch) {
	Mk::Window<PostScreen> winOwner(Mk::Floating{}.size(320, 180));
	winOwner.setTitle("post copied");
	auto win = winOwner.weak();
	const auto alias = win;
	auto poster = alias.getWindow()->poster();
	int calls = 0;
	ASSERT_TRUE(poster.post([&] {
		++calls;
		EXPECT_THROW(Mk::engine().run(), std::logic_error);
		win.close();
		EXPECT_FALSE(alias);
	}));
	ASSERT_TRUE(poster.post([] { ADD_FAILURE() << "cancelled by close"; }));
	Mk::engine().run();
	EXPECT_EQ(calls, 1);
	EXPECT_FALSE(poster.post([] {}));
}

struct ShortcutPanel {
	const char* title = "ShortcutPanel";
	Mk::View<ShortcutPanel> window;
	auto layout() { return Mk::ui::widget<Mk::wg2::FnWidget<"render", std::function<void()>>>(); }
	int calls{}, painted{};
	void init() {
		auto& w = window.host();
		w.addShortcut(Mk::wg2::Key::F10, [this] { ++calls; });
		window.root().fn = [this] {
			if (wg2test::keyPressed(Mk::wg2::Key::F10)) painted = calls;
		};
	}
};

TEST(Wg2PostNative, ShortcutUpdatesModelBeforeDrawingSameFrame) {
	Mk::Window<ShortcutPanel> hOwner(Mk::Floating{}.size(320, 200));
	hOwner.setTitle("shortcut order");
	auto h = hOwner.weak();
	auto& w = *h.getWindow();
	w.setContinuousRendering(true);
	h.show();
	int tick{};
	w.onFrame([&] {
		if (++tick == 3) {
			auto* focused = SDL_GetKeyboardFocus();
			EXPECT_TRUE(focused);
			if (!focused) return;
			SDL_Event key{};
			key.type = SDL_EVENT_KEY_DOWN;
			key.key.windowID = SDL_GetWindowID(focused);
			key.key.down = true;
			key.key.key = SDLK_F10;
			key.key.scancode = SDL_SCANCODE_F10;
			EXPECT_TRUE(SDL_PushEvent(&key));
		}
		if (tick == 9) {
			EXPECT_EQ(h.get()->calls, 1);
			EXPECT_EQ(h.get()->painted, 1);
			h.close();
		}
	});
	Mk::engine().run();
	EXPECT_EQ(tick, 9);
}

TEST(Wg2PostNative, InactiveTabDoesNotReportTransientShow) {
	Mk::Window<PostScreen> rootOwner(Mk::Floating{}.size(620, 320));
	rootOwner.setTitle("tab signals");
	auto root = rootOwner.weak();
	Mk::Window<PostScreen> aOwner(rootOwner, Mk::Embedded::fill());
	aOwner.setTitle("first");
	auto a = aOwner.weak();
	Mk::Window<PostScreen> bOwner(rootOwner, Mk::Embedded::fill());
	bOwner.setTitle("second");
	auto b = bOwner.weak();
	std::string events;
	a.getWindow()->onShow([&] { events += 'A'; });
	a.getWindow()->onHide([&] { events += 'a'; });
	b.getWindow()->onShow([&] { events += 'B'; });
	b.getWindow()->onHide([&] { events += 'b'; });
	auto& w = *root.getWindow();
	w.setContinuousRendering(true);
	int tick{};
	w.onFrame([&] {
		if (++tick == 4) {
			EXPECT_EQ(events, "B");
			EXPECT_FALSE(a.getWindow()->visible());
			b.hide();
		}
		if (tick == 9) {
			EXPECT_TRUE(a.getWindow()->visible());
			EXPECT_EQ(std::ranges::count(events, 'A'), 1);
			EXPECT_EQ(std::ranges::count(events, 'b'), 1);
			EXPECT_EQ(std::ranges::count(events, 'a'), 0);
			root.close();
		}
	});
	root.show();
	a.show();
	b.show();
	Mk::engine().run();
	EXPECT_EQ(tick, 9);
}

} // namespace
#endif
