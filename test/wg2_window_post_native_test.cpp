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
	decltype(Mk::ui::widget<Mk::wg2::Label<"probe">>())::View rootView;
	Mk::wg2::Label<"probe">& root;
	Mk::CloseAction action = Mk::CloseAction::Close;
	std::function<void()> onCleanup;
	explicit PostScreen(Mk::window& w) : rootView(w.mountLayout(Mk::ui::widget<Mk::wg2::Label<"probe">>())), root(rootView.root()) {
		w.onCloseRequest([this] { return action; });
		w.onClosing([this] { if (onCleanup) onCleanup(); });
	}
};

TEST(Wg2PostNative, ChangedControlWakesIdleHost) {
	auto handle = Mk::engine().create<PostScreen>("property wake", 320, 180);
	ASSERT_TRUE(handle);
	auto& win = *handle.getWindow();
	auto& title = handle.get()->root;
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	unsigned long long last = 0;
	bool changed = false;
	win.onFrame([&] {
		const auto frame = win.frameIndex();
		if (changed) {
			EXPECT_GT(frame, last);
			win.requestClose();
			return;
		}
		// 空闲逻辑 tick 不提交 GPU 帧。此时只改属性，下一轮应恢复提交。
		if (frame && frame == last) {
			title.text = "updated";
			changed = true;
		} else if (std::chrono::steady_clock::now() > deadline) {
			win.requestClose();
		}
		last = frame;
	});
	handle.show();
	Mk::engine().run();
	EXPECT_TRUE(changed);
}

struct UpdateScreen {
	decltype(Mk::ui::widget<Mk::wg2::VBox<"root", Mk::wg2::FnWidget<"source", std::function<void()>>, Mk::wg2::Label<"result">>>())::View rootView;
	Mk::wg2::VBox<"root", Mk::wg2::FnWidget<"source", std::function<void()>>, Mk::wg2::Label<"result">>& root;
	int draws{};
	std::uint64_t initial{};
	explicit UpdateScreen(Mk::window& w) : rootView(w.mountLayout(Mk::ui::widget<Mk::wg2::VBox<"root", Mk::wg2::FnWidget<"source", std::function<void()>>, Mk::wg2::Label<"result">>>())), root(rootView.root()) {
		root.at<"source">().fn = [this] {
			if (++draws == 1) {
				initial = Mk::wg2::widgetChrome(root).version;
				auto& label = root.at<"result">();
				label.text = "one";
				label.text = "two";
			}
		};
	}
};

TEST(Wg2PostNative, DrawingKeepsNextBatchAndDeduplicatesParents) {
	auto handle = Mk::engine().create<UpdateScreen>("queued properties", 300, 200);
	auto& w = *handle.getWindow();
	w.setContinuousRendering(true);
	w.onFrame([&] {
		auto& s = *handle.get();
		auto& result = Mk::wg2::widgetChrome(s.root.at<"result">());
		if (s.draws == 1) {
			EXPECT_NE(result.dirty, Mk::Dirty::None);
			EXPECT_EQ(Mk::wg2::widgetChrome(s.root).version, s.initial + 1);
		}
		if (s.draws == 2) {
			EXPECT_EQ(result.dirty, Mk::Dirty::None);
			EXPECT_EQ(s.root.at<"result">().text, "two");
			w.requestClose();
		}
	});
	handle.show();
	Mk::engine().run();
	EXPECT_FALSE(handle);
}

struct UploadScreen {
	decltype(Mk::ui::widget<Mk::wg2::Image<"texture">>())::View imageView;
	Mk::wg2::Image<"texture">& image;
	decltype(Mk::ui::label(Mk::wg2::IdTag<"caption">{}, "纹理更新"))::View labelView;
	Mk::wg2::Label<"caption">& label;
	explicit UploadScreen(Mk::window& w) : imageView(w.mountLayout(Mk::ui::widget<Mk::wg2::Image<"texture">>())), image(imageView.root()), labelView(w.mountLayout(Mk::ui::label(Mk::wg2::IdTag<"caption">{}, "纹理更新"))), label(labelView.root()) {
	}
};

TEST(Wg2PostNative, ResizeAndReplaceTextureWhilePeerRenders) {
	auto& app = Mk::engine();
	auto source = app.create<UploadScreen>("upload host", 360, 240);
	auto peer = app.create<PostScreen>("upload peer", 320, 200);
	auto& w = *source.getWindow();
	auto& other = *peer.getWindow();
	int frames{}, otherFrames{};
	w.setContinuousRendering(true);
	other.setContinuousRendering(true);
	w.setFrameLimit(120);
	w.onFrame([&] {
		auto& image = source.get()->image;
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
		if (frames == 18) w.requestClose();
	});
	other.onFrame([&] {
		++otherFrames;
		if (!source || otherFrames > 200) other.requestClose();
	});
	source.show();
	peer.show();
	app.run();
	EXPECT_EQ(frames, 18);
	EXPECT_GT(otherFrames, 1);
	EXPECT_FALSE(source || peer);
}

TEST(Wg2PostNative, IdleWakePostsAnEventToTheUiThread) {
	auto winHandle = Mk::engine().create<PostScreen>("post idle", 320, 180);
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
				win.requestClose();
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
	auto root = app.create<PostScreen>("modal root", 400, 250);
	auto first = root.createChild<PostScreen>("modal outer", Mk::Floating().size(320, 180).modal());
	auto second = first.createChild<PostScreen>("modal inner", Mk::Floating().size(260, 150).modal());
	auto peer = app.create<PostScreen>("modal peer", 350, 210);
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
			root.requestClose();
		}
	});
	app.run();
	EXPECT_EQ(ticks, 4);
}

TEST(Wg2PostNative, WorkspaceRejectsModalInInactiveBranchAtomically) {
	auto& app = Mk::engine();
	auto root = app.create<PostScreen>("editor", 600, 340);
	auto first = root.createChild<PostScreen>("first", Mk::Embedded::fill());
	auto second = root.createChild<PostScreen>("second", Mk::Embedded::fill());
	auto inner = first.createChild<PostScreen>("inner", Mk::Embedded::left(150));
	auto modal = inner.createChild<PostScreen>("modal", Mk::Floating().size(300, 180).modal());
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
	root.requestClose();
	app.run();
}

TEST(Wg2PostNative, ActiveModalCannotBeDockedByWorkspaceRestore) {
	auto& app = Mk::engine();
	auto root = app.create<PostScreen>("root", 640, 360);
	auto panel = root.createChild<PostScreen>("panel", Mk::Embedded::right(180));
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
			root.requestClose();
		}
	});
	app.run();
	EXPECT_EQ(tick, 12);
}

TEST(Wg2PostNative, KeyEventsStayWithTheirWindowContext) {
	auto leftHandle = Mk::engine().create<PostScreen>("keyboard left", 320, 180);
	auto& left = *leftHandle.getWindow();
	auto rightHandle = Mk::engine().create<PostScreen>("keyboard right", 320, 180);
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
		if (left.frameIndex() >= 4) left.requestClose();
	});
	right.onFrame([&] {
		if (wg2test::keyPressed(Key::F11)) ++receivedB;
		EXPECT_FALSE(wg2test::keyPressed(Key::F10));
		if (right.frameIndex() >= 4) right.requestClose();
	});
	Mk::engine().run();
	EXPECT_EQ(receivedA, 1);
	EXPECT_EQ(receivedB, 1);
}

TEST(Wg2PostNative, MinimizedReceivesAllOutcomesBeforeFirstRestoredFrame) {
	auto winHandle = Mk::engine().create<PostScreen>("post minimized", 320, 180);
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
		win.requestClose();
	});
	Mk::engine().run();
	EXPECT_FALSE(winHandle);
}

TEST(Wg2PostNative, VisibilityPostsWaitUntilAfterFirstFrame) {
	auto handle = Mk::engine().create<PostScreen>("batch and visibility", 320, 180);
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
			handle.requestClose();
		}
	});
	handle.show();
	Mk::engine().run();
	EXPECT_EQ(frames, 2);
}

TEST(Wg2PostNative, CloseButtonHidesBeforeQueuedActionsRun) {
	auto winHandle = Mk::engine().create<PostScreen>("post hidden", 320, 180);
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
	win.onFrame([&] { win.requestClose(); });
	Mk::engine().run();
	EXPECT_EQ(calls, 1);
}

TEST(Wg2PostNative, ParentCloseCancelsBothBatchesAndPreservesOtherWindow) {
	auto parentHandle = Mk::engine().create<PostScreen>("post parent", 320, 180);
	auto& parent = *parentHandle.getWindow();
	auto childHandle = parentHandle.createChild<PostScreen>("post child", Mk::Floating().size(320, 180));
	auto& child = *childHandle.getWindow();
	auto otherHandle = Mk::engine().create<PostScreen>("post other", 320, 180);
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
	ASSERT_TRUE(alias.getWindow()->post([alias] { alias.requestClose(); }));
	ASSERT_TRUE(old.post([] { ADD_FAILURE() << "closed parent"; }));
	ASSERT_TRUE(child.post([] { ADD_FAILURE() << "closed child"; }));
	ASSERT_TRUE(other.post([&] {
		++delivered;
		other.requestClose();
	}));
	Mk::engine().run();
	EXPECT_EQ(closed, 1);
	EXPECT_EQ(delivered, 1);
	auto replacementHandle = Mk::engine().create<PostScreen>("post replacement", 320, 180);
	auto& replacement = *replacementHandle.getWindow();
	ASSERT_TRUE(replacement.valid());
	EXPECT_FALSE(old.post([] {}));
	ASSERT_TRUE(replacement.post([&] { replacement.requestClose(); }));
	Mk::engine().run();
}

TEST(Wg2PostNative, CloseRacesWithProducersAndRejectsLatePosts) {
	auto winHandle = Mk::engine().create<PostScreen>("post close", 320, 180);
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
	winHandle.requestClose();
	closed.count_down();
	worker.join();
	Mk::engine().run();
	EXPECT_FALSE(ui.post([] {}));
}

TEST(Wg2PostNative, CopiedHandleAndNestedRunShareOneBatch) {
	auto win = Mk::engine().create<PostScreen>("post copied", 320, 180);
	const auto alias = win;
	auto poster = alias.getWindow()->poster();
	int calls = 0;
	ASSERT_TRUE(poster.post([&] {
		++calls;
		EXPECT_THROW(Mk::engine().run(), std::logic_error);
		win.requestClose();
		EXPECT_FALSE(alias);
	}));
	ASSERT_TRUE(poster.post([] { ADD_FAILURE() << "cancelled by close"; }));
	Mk::engine().run();
	EXPECT_EQ(calls, 1);
	EXPECT_FALSE(poster.post([] {}));
}

struct ShortcutPanel {
	decltype(Mk::ui::widget<Mk::wg2::FnWidget<"render", std::function<void()>>>())::View renderView;
	Mk::wg2::FnWidget<"render", std::function<void()>>& render;
	int calls{}, painted{};
	explicit ShortcutPanel(Mk::window& w) : renderView(w.mountLayout(Mk::ui::widget<Mk::wg2::FnWidget<"render", std::function<void()>>>())), render(renderView.root()) {
		w.addShortcut(Mk::wg2::Key::F10, [this] { ++calls; });
		render.fn = [this] {
			if (wg2test::keyPressed(Mk::wg2::Key::F10)) painted = calls;
		};
	}
};

TEST(Wg2PostNative, ShortcutUpdatesModelBeforeDrawingSameFrame) {
	auto h = Mk::engine().create<ShortcutPanel>("shortcut order", 320, 200);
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
			h.requestClose();
		}
	});
	Mk::engine().run();
	EXPECT_EQ(tick, 9);
}

TEST(Wg2PostNative, InactiveTabDoesNotReportTransientShow) {
	auto root = Mk::engine().create<PostScreen>("tab signals", 620, 320);
	auto a = root.createChild<PostScreen>("first", Mk::Embedded::fill());
	auto b = root.createChild<PostScreen>("second", Mk::Embedded::fill());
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
			root.requestClose();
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
