module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 调度、窗口事件隔离和主题。
using namespace Mk::wg2;
using wg2test::LoopImpl;

TEST(Wg2Comm, SingleEngineOwnsAllScreens) {
	EXPECT_EQ(&Mk::engine(), &Mk::engine());
	static_assert(!std::is_copy_constructible_v<Mk::EngineCore>);
	static_assert(!std::is_constructible_v<Mk::WindowCore, const char*, int, int>);
	static_assert(!std::is_copy_constructible_v<Mk::WindowCore>);
}

TEST(Wg2Comm, RunExitsWhenAllWindowsClosed) {
	detail::WindowLoop<LoopImpl> loop;
	auto impl = std::make_shared<LoopImpl>();
	loop.add(impl);
	loop.run();
	EXPECT_TRUE(impl->closed);
	EXPECT_EQ(impl->renderCount, 0);
}

TEST(Wg2Comm, RunRendersUntilClosed) {
	detail::WindowLoop<LoopImpl> loop;
	auto main = std::make_shared<LoopImpl>();
	auto peer = std::make_shared<LoopImpl>();
	main->maxRenders = 3;
	peer->maxRenders = 1;
	loop.add(main);
	loop.add(peer);
	loop.run();
	EXPECT_EQ(main->renderCount, 3);
	EXPECT_EQ(peer->renderCount, 1);
	EXPECT_TRUE(main->closed && peer->closed);
}

TEST(Wg2Comm, NewWindowJoinsOnNextTurn) {
	struct Window : LoopImpl {
		std::function<void()> draw;
		void render() { LoopImpl::render(); draw(); }
	};
	detail::WindowLoop<Window> loop;
	auto main = std::make_shared<Window>();
	auto peer = std::make_shared<Window>();
	std::string order;
	main->maxRenders = 2;
	peer->maxRenders = 1;
	main->draw = [&] {
		order += 'A';
		if (main->renderCount == 1) loop.add(peer);
	};
	peer->draw = [&] { order += 'B'; };
	loop.add(main);
	loop.run();
	EXPECT_EQ(order, "AAB");
}

TEST(Wg2Comm, ThemeDefaultsAndMonitorScaling) {
	const Theme saved = defaultTheme();

	Theme custom = Theme::dark().withAccent(Mk::wg2::Vec4(1.0f, 0.0f, 0.0f, 1.0f)).withFontSize(20.0f);
	setDefaultTheme(custom);
	EXPECT_FLOAT_EQ(defaultTheme().fontSize, 20.0f);
	EXPECT_FLOAT_EQ(defaultTheme().accent.x, 1.0f);

	const Theme scaled = scaledForMonitor(custom);
	EXPECT_NEAR(scaled.fontSize, 20.0f * dpiScale(), 1e-3f);   // 只放大字号，其余几何随字号联动

	setDefaultTheme(saved);   // 还原，避免影响其它用例
}

// ============ 窗口事件通道 ============

namespace {

struct PingEvent {
	int value = 0;
};

struct UnusedEvent {};

} // namespace

TEST(Wg2Comm, EventBusDispatchesTypedEvents) {
	Mk::EventBus bus;

	int got = -1;
	int calls = 0;
	auto subMain = bus.on<PingEvent>([&](const PingEvent& e) {
		got = e.value;
		++calls;
	});

	bus.emit(PingEvent{42});
	EXPECT_EQ(calls, 1);
	EXPECT_EQ(got, 42);

	// 无订阅者的类型：静默 no-op（不抛、不崩）
	bus.emit(UnusedEvent{});

	// 多个订阅者都会被调用；后注册的也生效
	int a = 0, b = 0;
	auto subA = bus.on<PingEvent>([&](const PingEvent&) { ++a; });
	auto subB = bus.on<PingEvent>([&](const PingEvent&) { ++b; });
	bus.emit(PingEvent{7});
	EXPECT_EQ(a, 1);
	EXPECT_EQ(b, 1);
	EXPECT_EQ(got, 7);
	EXPECT_EQ(calls, 2);
}
// 订阅生命周期：RAII 句柄析构/重置即退订，避免回调进已销毁组件
TEST(Wg2Comm, EventSubscriptionUnsubscribes) {
	Mk::EventBus bus;
	int calls = 0;

	auto sub = bus.on<PingEvent>([&](const PingEvent&) { ++calls; });
	bus.emit(PingEvent{1});
	EXPECT_EQ(calls, 1);

	sub.reset();
	bus.emit(PingEvent{2});
	EXPECT_EQ(calls, 1);

	{
		auto scoped = bus.on<PingEvent>([&](const PingEvent&) { calls += 10; });
		bus.emit(PingEvent{3});
		EXPECT_EQ(calls, 11);
	}
	bus.emit(PingEvent{4});
	EXPECT_EQ(calls, 11);   // 作用域退出自动退订

	auto subA = bus.on<PingEvent>([&](const PingEvent&) { ++calls; });
	auto subB = std::move(subA);   // 移动句柄：所有权转移，仍只退订一次
	EXPECT_FALSE(subA.valid());
	EXPECT_TRUE(subB.valid());
	bus.emit(PingEvent{5});
	EXPECT_EQ(calls, 12);
}
TEST(Wg2Comm, EventBusPreservesListenerStateAndCancelsPendingCalls) {
	Mk::EventBus bus;
	Mk::EventSubscription sibling, added;
	std::string order;
	auto first = bus.on<PingEvent>([&, count = 0](const PingEvent&) mutable {
		order += std::to_string(++count);
		if (count == 1) {
			sibling.reset();
			added = bus.on<PingEvent>([&](const auto&) { order += 'N'; });
		}
		if (count == 3) bus.clear();
	});
	sibling = bus.on<PingEvent>([&](const auto&) { order += 'S'; });
	bus.emit(PingEvent{});
	EXPECT_EQ(order, "1");
	bus.emit(PingEvent{});
	EXPECT_EQ(order, "12N");
	bus.emit(PingEvent{});
	EXPECT_EQ(order, "12N3");
	EXPECT_FALSE(first.valid());
	EXPECT_FALSE(added.valid());
}

TEST(Wg2Comm, EventBusNestedRemovalSkipsOuterAndInnerRemainders) {
	Mk::EventBus bus;
	Mk::EventSubscription a, b;
	std::string order;
	a = bus.on<PingEvent>([&](const PingEvent& e) {
		order += 'A';
		if (!e.value) bus.emit(PingEvent{1});
		else { a.reset(); b.reset(); }
	});
	b = bus.on<PingEvent>([&](const auto&) { order += 'B'; });
	auto c = bus.on<PingEvent>([&](const auto&) { order += 'C'; });
	bus.emit(PingEvent{});
	EXPECT_EQ(order, "AACC");
	bus.emit(PingEvent{});
	EXPECT_EQ(order, "AACCC");
}
