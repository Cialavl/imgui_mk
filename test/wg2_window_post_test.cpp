module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

namespace {

using Queue = Mk::wg2::detail::UiQueue;

// 模拟事件在等待边界到达。只有超时才推进虚拟时钟，区分真实通知和超时兜底。
struct Events {
	static inline double time = 0;
	static inline int turns = 0;
	static inline std::atomic<bool> signaled = false;
	static inline std::function<void()> enteringWait;

	static double now() { return time; }
	static bool notify() noexcept {
		signaled = true;
		return true;
	}
	static void poll() {
		++turns;
		signaled = false;
	}
	static void wait(double seconds) {
		++turns;
		if (enteringWait) enteringWait();
		if (!signaled.exchange(false)) time += seconds;
	}
};

struct PostedWindow {
	void onMessage(int) {}
	struct Impl {
		std::shared_ptr<Queue> posts = std::make_shared<Queue>(Events::notify);
		bool closing = false;
		bool shown = true;
		bool iconified = false;
		double interval = 0;
		std::vector<double> frames;
		std::function<void()> onRender, onUpdate, onWindowEvents;
		void processWindowEvents() { if (onWindowEvents) onWindowEvents(); }
		void updateWindow() { if (onUpdate) onUpdate(); }

		bool visible() const { return shown; }
		bool minimized() const { return iconified; }
		bool shouldClose() const { return closing || Events::turns > 40; }
		void close() { posts->stop(); }
		bool hasPostedTasks() const { return posts->pending(); }
		void preparePostedTasks() { posts->prepareBatch(); }
		void dispatchPostedTasks() {
			while (!closing && posts->runOne()) {}
		}
		double frameLimitSeconds() const { return interval; }
		void render() {
			frames.push_back(Events::now());
			if (onRender) onRender();
		}
	};
};

using Loop = Mk::wg2::detail::WindowLoop<PostedWindow::Impl, Events>;

class Wg2Post : public testing::Test {
protected:
	Loop loop;
	void SetUp() override {
		Events::time = 0;
		Events::turns = 0;
		Events::signaled = false;
	}
	void TearDown() override {
		Events::enteringWait = {};
		EXPECT_LE(Events::turns, 40) << "event loop failed to make progress";
	}
	void run() {
		loop.add(window);
		loop.run();
	}
	std::shared_ptr<PostedWindow::Impl> window = std::make_shared<PostedWindow::Impl>();
};

TEST_F(Wg2Post, WorkerWakesIdleLoopWithMoveOnlyResult) {
	window->shown = false;
	const auto uiThread = std::this_thread::get_id();
	int result = 0;
	Events::enteringWait = [&] {
		std::jthread worker([&, ui = window->posts->poster()] {
			EXPECT_TRUE(ui.post([&, data = std::make_unique<int>(42)] {
				EXPECT_EQ(std::this_thread::get_id(), uiThread);
				result += *data;
				window->closing = true;
			}));
		});
	};
	run();
	EXPECT_EQ(result, 42);
	EXPECT_EQ(Events::turns, 1);
	EXPECT_EQ(Events::time, 0);
	EXPECT_TRUE(window->frames.empty());
}

TEST_F(Wg2Post, AllBatchesFreezeBeforeCrossWindowCallbacks) {
	auto second = std::make_shared<PostedWindow::Impl>();
	std::string order;
	window->onWindowEvents = [&] {
		if (Events::turns == 1) {
			order += 'C';
			EXPECT_TRUE(second->posts->poster().post([&] {
				EXPECT_EQ(Events::turns, 2);
				order += 'N';
			}));
		}
	};
	window->onUpdate = [&] {
		if (Events::turns == 1) order += 'U';
	};
	EXPECT_TRUE(second->posts->poster().post([&] { order += 'Q'; }));
	second->onRender = [&] {
		if (Events::turns == 1) EXPECT_EQ(order, "CQU");
		else {
			EXPECT_EQ(order, "CQUN");
			window->closing = second->closing = true;
		}
	};
	loop.add(window);
	loop.add(second);
	loop.run();
	EXPECT_EQ(second->frames.size(), 2u);
	EXPECT_EQ(window->frames.size(), 2u);
}

TEST_F(Wg2Post, NestedPostsWaitForNextBatch) {
	const auto ui = window->posts->poster();
	std::string order;
	ASSERT_TRUE(ui.post([&] {
		order += 'A';
		EXPECT_TRUE(ui.post([&] {
			order += 'C';
			EXPECT_EQ(Events::turns, 2);
			window->closing = true;
		}));
		loop.run();
		EXPECT_EQ(order, "A");
	}));
	ASSERT_TRUE(ui.post([&] { order += 'B'; }));
	EXPECT_TRUE(order.empty());
	run();
	EXPECT_EQ(order, "ABC");
}

TEST_F(Wg2Post, ConcurrentProducersKeepTheirOrder) {
	constexpr int producers = 4;
	constexpr int perProducer = 128;
	std::array<int, producers> next{};
	std::atomic<int> accepted = 0;
	const auto uiThread = std::this_thread::get_id();
	std::barrier start(producers);
	std::vector<std::jthread> workers;
	for (int i = 0; i < producers; ++i) {
		workers.emplace_back([&, i, ui = window->posts->poster()] {
			start.arrive_and_wait();
			for (int n = 0; n < perProducer; ++n) {
				if (ui.post([&, i, n] {
					EXPECT_EQ(uiThread, std::this_thread::get_id());
					EXPECT_EQ(next[i]++, n);
				})) ++accepted;
			}
		});
	}
	for (auto& worker : workers) worker.join();
	ASSERT_EQ(accepted.load(), producers * perProducer);
	ASSERT_TRUE(window->posts->poster().post([&] { window->closing = true; }));
	run();
	for (int count : next) EXPECT_EQ(count, perProducer);
	EXPECT_GT(Events::turns, 1);
}

TEST_F(Wg2Post, FrameLimitDoesNotDelayDispatchOrAllowAnEarlyFrame) {
	window->interval = 0.5;
	bool received = false;
	Events::enteringWait = [&] {
		if (Events::turns != 2) return;
		std::jthread worker([&, ui = window->posts->poster()] {
			EXPECT_TRUE(ui.post([&] {
				EXPECT_EQ(window->frames.size(), 1u);
				EXPECT_EQ(Events::time, 0);
				received = true;
			}));
		});
	};
	window->onRender = [&] {
		if (window->frames.size() == 2) window->closing = true;
	};
	run();
	EXPECT_TRUE(received);
	ASSERT_EQ(window->frames.size(), 2u);
	EXPECT_GE(window->frames[1] - window->frames[0], window->interval);
}

TEST_F(Wg2Post, EachWindowHasAnIndependentDeadline) {
	auto fast = std::make_shared<PostedWindow::Impl>();
	window->interval = 0.2;
	fast->interval = 0.025;
	window->onRender = [&] { window->closing = window->frames.size() == 3; };
	fast->onRender = [&] { fast->closing = fast->frames.size() == 12; };
	loop.add(window);
	loop.add(fast);
	loop.run();
	ASSERT_EQ(window->frames.size(), 3u);
	ASSERT_EQ(fast->frames.size(), 12u);
	EXPECT_NEAR(window->frames.back(), 0.4, 0.002);
	EXPECT_NEAR(fast->frames.back(), 0.275, 0.003);
}

TEST_F(Wg2Post, FailedWakeKeepsTaskForFiniteTimeout) {
	window->shown = false;
	window->posts = std::make_shared<Queue>([]() noexcept { return false; });
	int calls = 0;
	Events::enteringWait = [&] {
		EXPECT_TRUE(window->posts->poster().post([&] {
			++calls;
			window->closing = true;
		}));
	};
	run();
	EXPECT_EQ(calls, 1);
	EXPECT_GT(Events::time, 0);
	EXPECT_LE(Events::time, 0.1);
}

TEST_F(Wg2Post, ProducerCanPostDuringDispatchAndWakeAgainAfterDrain) {
	window->shown = false;
	std::vector<int> turns;
	const auto ui = window->posts->poster();
	ASSERT_TRUE(ui.post([&] {
		turns.push_back(Events::turns);
		std::jthread worker([&, ui] {
			EXPECT_TRUE(ui.post([&] { turns.push_back(Events::turns); }));
		});
	}));
	Events::enteringWait = [&] {
		std::jthread worker([&, ui] {
			EXPECT_TRUE(ui.post([&] {
				turns.push_back(Events::turns);
				window->closing = true;
			}));
		});
	};
	run();
	EXPECT_EQ(turns, (std::vector<int>{1, 2, 3}));
	EXPECT_EQ(Events::time, 0);
}

TEST_F(Wg2Post, ExceptionAndBacklogDoNotStarveAnotherWindow) {
	auto other = std::make_shared<PostedWindow::Impl>();
	int processed = 0;
	int observed = -1;
	const auto ui = window->posts->poster();
	ASSERT_TRUE(ui.post([] { throw std::runtime_error("expected callback failure"); }));
	for (int i = 0; i < 160; ++i) {
		ASSERT_TRUE(ui.post([&] { ++processed; }));
	}
	ASSERT_TRUE(ui.post([&] { window->closing = true; }));
	ASSERT_TRUE(other->posts->poster().post([&] {
		observed = processed;
		other->closing = true;
	}));
	loop.add(window);
	loop.add(other);
	loop.run();
	EXPECT_GT(observed, 0);
	EXPECT_LT(observed, 160);
	EXPECT_EQ(processed, 160);
}

TEST_F(Wg2Post, InvalidEmptyAndThrowingTasksAreRejected) {
	struct FailingCopy {
		FailingCopy() = default;
		FailingCopy(const FailingCopy&) { throw std::bad_alloc{}; }
		void operator()() const {}
	};
	const FailingCopy task;
	const auto ui = window->posts->poster();
	static_assert(noexcept(ui.post(task)));
	EXPECT_FALSE(Mk::UiPoster{}.post([] {}));
	EXPECT_FALSE((Mk::Sender<int>{}.post(1)));
	EXPECT_FALSE(ui.post(std::function<void()>{}));
	EXPECT_FALSE(ui.post(std::move_only_function<void()>{}));
	EXPECT_FALSE(ui.post(static_cast<void(*)()>(nullptr)));
	EXPECT_FALSE(ui.post(task));
	EXPECT_FALSE(window->posts->pending());
	window->posts.reset();
	EXPECT_FALSE(ui.post([] {}));
}

TEST_F(Wg2Post, CloseCancelsPreparedAndPendingTasksOutsideLock) {
	const auto ui = window->posts->poster();
	int calls = 0;
	bool released = false;
	auto capture = std::shared_ptr<int>(&calls, [&](int*) {
		released = true;
		EXPECT_FALSE(ui.post([] {}));
	});
	ASSERT_TRUE(ui.post([&] {
		EXPECT_TRUE(ui.post([&] { ++calls; }));
		window->posts->stop();
		window->closing = true;
	}));
	ASSERT_TRUE(ui.post([&, guard = std::move(capture)] { ++calls; }));
	run();
	EXPECT_TRUE(released);
	EXPECT_EQ(calls, 0);
	EXPECT_FALSE(ui.post([] {}));
}

TEST_F(Wg2Post, CompletionSignalAndFrameConsumeResultOnlyOnce) {
	std::mutex mutex;
	std::optional<int> result;
	int consumed = 0;
	auto take = [&] {
		std::lock_guard lock(mutex);
		if (std::exchange(result, std::nullopt)) ++consumed;
	};
	std::jthread worker([&, ui = window->posts->poster()] {
		std::lock_guard lock(mutex);
		result = 1;
		EXPECT_TRUE(ui.post(take));
	});
	worker.join();
	window->onRender = [&] {
		take();
		window->closing = true;
	};
	run();
	EXPECT_EQ(consumed, 1);
}

} // namespace

TEST(Wg2PostCapacity, CountsPreparedAndPendingWithoutDroppingAcceptedMessages) {
	auto queue = std::make_shared<Mk::wg2::detail::UiQueue>([]() noexcept { return true; }, 2);
	auto send = queue->poster();
	std::vector<int> received;
	EXPECT_TRUE(send.post([&] { received.push_back(1); }));
	queue->prepareBatch();
	EXPECT_TRUE(send.post([&] { received.push_back(2); }));
	EXPECT_FALSE(send.post([] {}));
	EXPECT_TRUE(queue->runOne());
	EXPECT_TRUE(send.post([&] { received.push_back(3); }));
	queue->prepareBatch();
	while (queue->runOne()) {}
	EXPECT_EQ(received, (std::vector<int>{1, 2, 3}));
}
