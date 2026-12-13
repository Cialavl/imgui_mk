module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 窗口级布局。场景编号 A01–A09、A11 见 docs/archive/mkui-legacy.md#layout-cases。
// 用离线 Harness 直接驱动 Mk::wg2::detail::WindowLayoutEngine（窗口 render 每帧做的同一件事），
// 不创建真实 SDL3 窗口。

using namespace Mk::wg2;
using Engine = Mk::wg2::detail::WindowLayoutEngine;
using Mk::wg2::BorrowedWidget;
using wg2test::Harness;

namespace {

struct Probe {
	float w = 0.0f, h = 0.0f;
	Rect last{};
	int draws = 0;
	bool activeSeen = false;
	std::function<void()> onDraw;

	Size hint(const Size&) const { return Size{w, h}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		last = r;
		++draws;
		if (onDraw) onDraw();
	}
	ChromeSlot chromeSlot{};
};

struct FillProbe {
	Rect last{};
	int draws = 0;

	Size hint(const Size&) const { return Size{0.0f, 0.0f}; }
	Policy policy() const { return Policy{Policy::Expanding, Policy::Expanding}; }
	void draw(const Rect& r) { last = r; ++draws; }
	ChromeSlot chromeSlot{};
};

// 自绘"图表"：窗口局部矩形转屏幕坐标后做命中测试，记录是否被拖动/按下
struct ChartProbe {
	Rect last{};
	int presses = 0;

	Size hint(const Size&) const { return Size{0.0f, 0.0f}; }
	Policy policy() const { return Policy{Policy::Expanding, Policy::Expanding}; }
	void draw(const Rect& r) {
		last = r;
		// drawWidget 已把光标定位到 r 的窗口局部原点：其屏幕位置就是矩形屏幕原点
		const Vec2 screen = Mk::wg2::backend::GetCursorScreenPos();
		const Hit hit = hitTest("window-chart", Rect{screen.x, screen.y, r.w, r.h});
		if (hit.pressed) ++presses;
	}
	ChromeSlot chromeSlot{};
};

auto frameOf(Engine& engine, float w = 800.0f, float h = 600.0f) {
	return [&engine, w, h] {
		engine.draw(Rect{0.0f, 0.0f, w, h});
	};
}

} // namespace

// A01 单控件：中央项获得扣除内边距后的整个内容区，只登记一个子项
TEST(Wg2Layout, WindowSingleCentralGetsWholeContent) {
	Harness harness;
	Engine engine;
	engine.setPadding(Insets{12.0f, 12.0f, 12.0f, 12.0f});
	FillProbe table;
	engine.mount(BorrowedWidget::of(table));
	EXPECT_EQ(engine.size(), 1u);

	harness.inFrame(frameOf(engine));
	EXPECT_FLOAT_EQ(table.last.x, 12.0f);
	EXPECT_FLOAT_EQ(table.last.y, 12.0f);
	EXPECT_FLOAT_EQ(table.last.w, 800.0f - 24.0f);
	EXPECT_FLOAT_EQ(table.last.h, 600.0f - 24.0f);
	EXPECT_FLOAT_EQ(engine.contentRect().w, 776.0f);
	EXPECT_FLOAT_EQ(engine.contentRect().h, 576.0f);
}

// A02 工作台纵排：700 可用高、上下内边距 12、间距 8，工具栏 48 / 状态栏 24 / 编辑区权重 1
TEST(Wg2Layout, WindowColumnWorkbenchSizes) {
	Harness harness;
	Engine engine;
	engine.setColumnLayout(8.0f);
	engine.setPadding(Insets{0.0f, 12.0f, 0.0f, 12.0f});

	Probe toolbar, editor, status;
	Mk::wg2::setSizeOverrides(toolbar, {.fixedH = 48.0f});
	Mk::wg2::setSizeOverrides(status, {.fixedH = 24.0f});
	Mk::wg2::setStretch(editor, 1.0f);

	engine.mount(BorrowedWidget::of(toolbar));
	engine.mount(BorrowedWidget::of(editor));
	engine.mount(BorrowedWidget::of(status));

	harness.inFrame([&] { engine.draw(Rect{0.0f, 0.0f, 400.0f, 700.0f}); });
	EXPECT_FLOAT_EQ(toolbar.last.h, 48.0f);
	EXPECT_FLOAT_EQ(status.last.h, 24.0f);
	EXPECT_FLOAT_EQ(editor.last.h, 588.0f);
	EXPECT_FLOAT_EQ(toolbar.last.y, 12.0f);
	EXPECT_FLOAT_EQ(editor.last.y, 12.0f + 48.0f + 8.0f);
	EXPECT_FLOAT_EQ(status.last.y, 12.0f + 48.0f + 8.0f + 588.0f + 8.0f);

	// 隐藏状态栏：只余一处间距，编辑区高 620
	Mk::wg2::setVisible(status, false);
	const int statusDraws = status.draws;
	harness.inFrame([&] { engine.draw(Rect{0.0f, 0.0f, 400.0f, 700.0f}); });
	EXPECT_FLOAT_EQ(editor.last.h, 620.0f);
	EXPECT_EQ(status.draws, statusDraws);
}

// A03 中央项原位替换：新控件占第二格，旧控件停止提交，兄弟项各保留一个实例
TEST(Wg2Layout, WindowCentralReplacementKeepsSlot) {
	Harness harness;
	Engine engine;
	engine.setColumnLayout(4.0f);
	Probe toolbar, editorA, editorB, status;
	engine.mount(BorrowedWidget::of(toolbar));
	const auto editorASlot = engine.mount(BorrowedWidget::of(editorA));
	engine.mount(BorrowedWidget::of(status));

	harness.inFrame(frameOf(engine));
	const Rect slot = editorA.last;
	const int aDraws = editorA.draws;

	ASSERT_TRUE(engine.replace(editorASlot, BorrowedWidget::of(editorB)));
	harness.inFrame(frameOf(engine));
	EXPECT_EQ(engine.size(), 3u);
	EXPECT_EQ(editorA.draws, aDraws);                 // 旧控件停止提交
	EXPECT_FLOAT_EQ(editorB.last.y, slot.y);          // 仍为第二项
	EXPECT_FLOAT_EQ(editorB.last.h, slot.h);
	EXPECT_EQ(toolbar.draws, 2);
	EXPECT_EQ(status.draws, 2);
}

// A04 边距更新 + 固定尺寸按钮的点击区域
TEST(Wg2Layout, WindowPaddingUpdateAndFixedButtonHitArea) {
	Harness harness;
	Engine engine;
	Probe content;
	engine.setPadding({8, 8, 8, 8});
	const auto slot = engine.mount(BorrowedWidget::of(content));
	harness.inFrame(frameOf(engine));
	EXPECT_FLOAT_EQ(engine.padding().left, 8.0f);
	EXPECT_FLOAT_EQ(engine.padding().top, 8.0f);

	engine.setPadding({16, 0, 16, 0});
	EXPECT_EQ(slot, engine.mount(BorrowedWidget::of(content)));
	harness.inFrame(frameOf(engine));
	EXPECT_FLOAT_EQ(engine.padding().left, 16.0f);
	EXPECT_FLOAT_EQ(engine.padding().bottom, 0.0f);   // 省略 padY → 取零
	EXPECT_FLOAT_EQ(engine.padding().top, 0.0f);
	EXPECT_FLOAT_EQ(engine.contentRect().x, 16.0f);

	// 右下对齐的固定 120×36 按钮：文字右侧留白内点击也触发
	Engine anchored;
	anchored.setAnchorLayout();
	Button<Id("win-ok")> ok;
	ok.label = "OK";
	int clicks = 0;
	ok.onClick = [&] { ++clicks; };
	Mk::wg2::setFixedSize(ok, 120.0f, 36.0f);
	anchored.mount(BorrowedWidget::of(ok), Placement::align(Align::End, Align::End));
	Probe anchorProbe;   // 同一放置参数的纯探针：验证引擎分配矩形
	Mk::wg2::setFixedSize(anchorProbe, 120.0f, 36.0f);
	anchored.mount(BorrowedWidget::of(anchorProbe), Placement::align(Align::End, Align::End));
	harness.inFrame([&] { anchored.draw(Rect{0.0f, 0.0f, 500.0f, 300.0f}); });
	EXPECT_FLOAT_EQ(anchorProbe.last.x, 380.0f);
	EXPECT_FLOAT_EQ(anchorProbe.last.y, 264.0f);
	const Rect okRect = itemStateOf(ok).rect;
	EXPECT_NEAR(okRect.x, 380.0f, 0.5f);
	EXPECT_NEAR(okRect.y, 264.0f, 0.5f);
	EXPECT_NEAR(okRect.w, 120.0f, 0.5f);
	EXPECT_NEAR(okRect.h, 36.0f, 0.5f);
	harness.click(okRect.x + 110.0f, okRect.y + 28.0f,
		[&] { anchored.draw(Rect{0.0f, 0.0f, 500.0f, 300.0f}); });
	EXPECT_EQ(clicks, 1);
}

// A05 行列切换 + 移除前序兄弟：输入内容与焦点保留，只登记一次
TEST(Wg2Layout, WindowLayoutSwitchKeepsInputStateAndFocus) {
	Harness harness;
	Engine engine;
	Probe spacer;
	InputText<Id("win-input")> input;
	input.name = "input";
	const auto spacerSlot = engine.mount(BorrowedWidget::of(spacer));
	engine.mount(BorrowedWidget::of(input));

	harness.inFrame(frameOf(engine));
	const Rect inputRect = itemStateOf(input).rect;
	harness.click(inputRect.x + inputRect.w * 0.5f, inputRect.y + inputRect.h * 0.5f, frameOf(engine));
	harness.typeText("abc");
	harness.inFrame(frameOf(engine));
	ASSERT_EQ(std::string(input.c_str()), "abc");

	engine.remove(spacerSlot);
	engine.setRowLayout();
	harness.inFrame(frameOf(engine));
	EXPECT_EQ(engine.size(), 1u);
	EXPECT_EQ(std::string(input.c_str()), "abc");
	EXPECT_TRUE(Mk::wg2::hasFocus(input));
}

// A06 锚点与缩放：距右 16 距上 12 的 96 宽按钮；between(16,16) 随内容区加宽
TEST(Wg2Layout, WindowAnchorPlacementTracksContentResize) {
	Harness harness;
	Engine engine;
	engine.setAnchorLayout();
	Probe corner;
	corner.w = 96.0f;
	corner.h = 20.0f;
	engine.mount(BorrowedWidget::of(corner), Placement::anchors(Axis::end(16.0f), Axis::start(12.0f)));

	FillProbe spanning;
	engine.mount(BorrowedWidget::of(spanning), Placement::anchors(Axis::between(16.0f, 16.0f), Axis::fill()));

	harness.inFrame([&] { engine.draw(Rect{0.0f, 0.0f, 1000.0f, 300.0f}); });
	EXPECT_FLOAT_EQ(corner.last.x, 888.0f);
	EXPECT_FLOAT_EQ(corner.last.y, 12.0f);
	EXPECT_FLOAT_EQ(spanning.last.w, 968.0f);

	harness.inFrame([&] { engine.draw(Rect{0.0f, 0.0f, 1200.0f, 300.0f}); });
	EXPECT_FLOAT_EQ(corner.last.x, 1088.0f);
	EXPECT_FLOAT_EQ(corner.last.y, 12.0f);
	EXPECT_FLOAT_EQ(spanning.last.w, 1168.0f);
}

// A07 叠放输入：上层复位按钮只触发一次；可穿透装饰标签不挡图表拖动
TEST(Wg2Layout, WindowOverlayPassthroughAndTopmostInput) {
	Harness harness;
	Engine engine;
	engine.setOverlayLayout();

	ChartProbe chart;
	Button<Id("win-reset")> reset;
	reset.label = "reset";
	int resets = 0;
	reset.onClick = [&] { ++resets; };
	Mk::wg2::setFixedSize(reset, 96.0f, 32.0f);

	// 装饰项本身是"可交互"控件（InvisibleButton）覆盖整块内容区：
	// 配置为指针穿透后，它不得抢走图表的按下/拖动
	struct InteractiveDecoration {
		Size hint(const Size&) const { return Size{0.0f, 0.0f}; }
		Policy policy() const { return Policy{Policy::Expanding, Policy::Expanding}; }
		void draw(const Rect& r) {
			const Vec2 screen = Mk::wg2::backend::GetCursorScreenPos();
			Mk::wg2::backend::InvisibleButton("window-deco", Vec2{r.w, r.h});
			(void)screen;
		}
		ChromeSlot chromeSlot{};
	} decoration;

	engine.mount(BorrowedWidget::of(chart));
	engine.mount(BorrowedWidget::of(reset), Placement::align(Align::End, Align::End));
	engine.mount(BorrowedWidget::of(decoration),
		Placement::fill().withPointerPassthrough(true));

	const auto frame = [&] { engine.draw(Rect{0.0f, 0.0f, 600.0f, 400.0f}); };
	harness.inFrame(frame);
	const Rect resetRect = itemStateOf(reset).rect;
	harness.click(resetRect.x + resetRect.w * 0.5f, resetRect.y + resetRect.h * 0.5f, frame);
	EXPECT_EQ(resets, 1);

	// 装饰标签覆盖的图表区域按下：图表收到按下（拖动开始）
	const int pressesBefore = chart.presses;
	harness.mouseTo(100.0f, 100.0f);
	harness.inFrame(frame);
	harness.mouseDown();
	harness.inFrame(frame);
	harness.mouseUp();
	harness.inFrame(frame);
	EXPECT_GT(chart.presses, pressesBefore);
}

// A08 回调中变更：移除尚未绘制的项本帧跳过；新增项下一帧出现一次；自移除安全
TEST(Wg2Layout, WindowMutateDuringDrawCallbacks) {
	Harness harness;
	Engine engine;
	Probe a, b, c;
	engine.mount(BorrowedWidget::of(a));
	const auto bSlot = engine.mount(BorrowedWidget::of(b));

	a.onDraw = [&] {
		engine.remove(bSlot);
		engine.mount(BorrowedWidget::of(c));
	};
	harness.inFrame(frameOf(engine));
	EXPECT_EQ(a.draws, 1);
	EXPECT_EQ(b.draws, 0);        // 尚未绘制的 B 本帧跳过
	EXPECT_EQ(c.draws, 0);        // 新增在下一帧布局出现
	EXPECT_EQ(engine.size(), 2u); // a + c

	harness.inFrame(frameOf(engine));
	EXPECT_EQ(c.draws, 1);

	// 自移除：回调返回后不再访问该对象，后续帧安全
	Engine self;
	Probe solo;
	const auto soloSlot = self.mount(BorrowedWidget::of(solo));
	solo.onDraw = [&] { self.remove(soloSlot); };
	harness.inFrame([&] { self.draw(Rect{0.0f, 0.0f, 400.0f, 300.0f}); });
	harness.inFrame([&] { self.draw(Rect{0.0f, 0.0f, 400.0f, 300.0f}); });
	EXPECT_EQ(self.size(), 0u);
}

// A09 极小窗口：可用跨度最低为零；父边界外无点击；恢复后再次可交互
TEST(Wg2Layout, WindowTinySizeClampsAndRecovers) {
	Harness harness;
	Engine engine;
	engine.setPadding(Insets{10.0f, 10.0f, 10.0f, 10.0f});
	Button<Id("win-tiny")> button;
	button.label = "tiny";
	int clicks = 0;
	button.onClick = [&] { ++clicks; };
	engine.mount(BorrowedWidget::of(button));

	harness.inFrame([&] { engine.draw(Rect{0.0f, 0.0f, 5.0f, 5.0f}); });
	EXPECT_LE(engine.contentRect().w, 0.0f);
	EXPECT_LE(engine.contentRect().h, 0.0f);
	harness.click(2.0f, 2.0f, [&] { engine.draw(Rect{0.0f, 0.0f, 5.0f, 5.0f}); });
	EXPECT_EQ(clicks, 0);

	harness.inFrame(frameOf(engine));
	const Rect r = itemStateOf(button).rect;
	EXPECT_GT(r.w, 0.0f);
	harness.click(r.x + r.w * 0.5f, r.y + r.h * 0.5f, frameOf(engine));
	EXPECT_EQ(clicks, 1);
}

// A11 屏幕根控件与独立状态栏同时参与布局。
TEST(Wg2Layout, WindowCentralPlusIndependentStatusBar) {
	Harness harness;
	Engine engine;
	engine.setColumnLayout(6.0f);
	Probe compositeRoot, status;
	engine.mount(BorrowedWidget::of(compositeRoot));
	engine.mount(BorrowedWidget::of(status));
	EXPECT_EQ(engine.size(), 2u);
	EXPECT_TRUE(engine.contains(&compositeRoot));

	harness.inFrame(frameOf(engine));
	EXPECT_LT(compositeRoot.last.y, status.last.y);
	EXPECT_FLOAT_EQ(status.last.y, compositeRoot.last.y + compositeRoot.last.h + 6.0f);
	EXPECT_FLOAT_EQ(status.last.w, compositeRoot.last.w);
}

TEST(Wg2Layout, WindowSlotsDoNotReviveWhenReused) {
	Engine engine;
	Probe a, b;
	const auto first = engine.mount(BorrowedWidget::of(a));
	EXPECT_EQ(first, engine.mount(BorrowedWidget::of(a)));
	ASSERT_TRUE(engine.remove(first));
	const auto next = engine.mount(BorrowedWidget::of(b));
	EXPECT_EQ(first.slot, next.slot);
	EXPECT_NE(first.generation, next.generation);
	EXPECT_FALSE(engine.remove(first));
	EXPECT_FALSE(engine.replace(first, BorrowedWidget::of(a)));
	EXPECT_TRUE(engine.contains(&b));
}

TEST(Wg2Layout, WindowEdgeDockReservesDividersAndReleasesHiddenPanels) {
	for (bool right : {true, false}) {
		Rect central{0, 0, 1440, 900};
		using Mk::wg2::detail::takeEdge;
		auto log = takeEdge(central, Mk::Embedded::bottom(200));
		EXPECT_FLOAT_EQ(log.panel.w, 1440);
		takeEdge(central, Mk::Embedded::left(240));
		if (right) takeEdge(central, Mk::Embedded::right(320));
		EXPECT_FLOAT_EQ(central.w, right ? 872 : 1196);
		EXPECT_FLOAT_EQ(central.h - 48 - 8, 640);
		takeEdge(central, Mk::Embedded::right(2000));
		EXPECT_FLOAT_EQ(central.w, 0);
	}
}

TEST(Wg2Layout, WindowRedistributesSaturatedStretchAndRespectsMinimum) {
	std::array<LayoutItem, 3> items;
	for (auto& item : items) {
		item.canGrow = item.canShrink = true;
		item.hint = 20.f;
		item.stretch = 1;
	}
	items[0].mx = 30;
	items[1].mx = 60;
	items[2].mn = 40;
	std::array<float, 3> widths{};
	detail::solveRow(items, 3, 180.f, widths);
	EXPECT_EQ(widths, (std::array{30.f, 60.f, 90.f}));
	detail::solveRow(items, 3, 60.f, widths);
	EXPECT_EQ(widths, (std::array{10.f, 10.f, 40.f}));
	items[2].stretch = 0;
	detail::solveRow(items, 3, 180.f, widths);
	EXPECT_EQ(widths, (std::array{30.f, 60.f, 90.f}));
	EXPECT_FLOAT_EQ(detail::makeLayoutItemCore({5, 10}, {}, 0, {.minW = 40}, true).hint, 40.f);
}

TEST(Wg2Layout, WindowEdgeCompressionPreservesCenterAndPreferredExtent) {
	const auto left = Mk::Embedded::left(240).limits(120, 360);
	const auto right = Mk::Embedded::right(320).limits(200, 400);
	EXPECT_THROW(Mk::Embedded::left(20).limits(25, 100), std::invalid_argument);
	EXPECT_THROW(Mk::Embedded::fill().limits(1, 20), std::invalid_argument);
	for (const auto span : {1440.f, 548.f, 5.f, 1440.f}) {
		detail::EdgeBudget budget(100);
		budget.include(left);
		budget.include(right);
		auto l = budget.take(left, span);
		auto r = budget.take(right, span - l.extent - 4);
		EXPECT_LE(l.extent, l.maximum);
		EXPECT_LE(r.extent, r.maximum);
		EXPECT_FLOAT_EQ(l.extent, span == 1440 ? 240.f : span == 548 ? 180.f : 120.f);
		EXPECT_FLOAT_EQ(r.extent, span == 1440 ? 320.f : span == 548 ? 260.f : 200.f);
		if (span == 548) EXPECT_FLOAT_EQ(span - l.extent - r.extent - 8, 100.f);
	}
}

TEST(Wg2Layout, WindowHostChangeRestoresOnlyLiveFocusedLeaf) {
	Engine engine;
	VBox<"root", InputText<"field">, Button<"other">> root;
	engine.mount(BorrowedWidget::of(root));
	engine.commit();
	auto& field = root.at<"field">();
	field.setText("preserved");
	auto& node = widgetChrome(field);
	node.focused = node.item.active = node.hintCache.valid = true;
	node.ensureCold().cache.valid = true;
	engine.hostChanged();
	EXPECT_TRUE(node.focusRequest);
	EXPECT_FALSE(node.item.active || node.hintCache.valid || node.cold->cache.valid);
	EXPECT_FALSE(widgetChrome(root.at<"other">()).focusRequest);
	EXPECT_STREQ(field.c_str(), "preserved");
	engine.clear();
}

TEST(Wg2Layout, WindowReattachDuringDrawKeepsOneBindingAndSkipsOldSlot) {
	Harness h;
	Probe a{120, 30}, b{120, 30};
	Engine e;
	e.mount(BorrowedWidget::of(a));
	auto old = e.mount(BorrowedWidget::of(b));
	e.commit();
	decltype(old) fresh;
	a.onDraw = [&] {
		if (fresh) return;
		EXPECT_TRUE(e.remove(old));
		fresh = e.mount(BorrowedWidget::of(b));
		EXPECT_FALSE(e.remove(old));
		EXPECT_NE(old, fresh);
	};
	h.inFrame(frameOf(e));
	EXPECT_EQ(b.draws, 0);
	h.inFrame(frameOf(e));
	EXPECT_EQ(b.draws, 1);
	EXPECT_EQ(e.size(), 2u);
	EXPECT_EQ(widgetChrome(b).object, &b);
	e.clear();
	EXPECT_EQ(widgetChrome(b).object, nullptr);
}

TEST(Wg2Layout, WindowReplacementCanRestoreOriginalBeforeNextLayout) {
	Harness h;
	Probe a{120, 30}, b{120, 30}, c{120, 30};
	Engine e;
	e.mount(BorrowedWidget::of(a));
	auto target = e.mount(BorrowedWidget::of(b));
	e.commit();
	a.onDraw = [&] {
		if (a.draws > 1) return;
		EXPECT_TRUE(e.replace(target, BorrowedWidget::of(c)));
		EXPECT_TRUE(e.replace(target, BorrowedWidget::of(b)));
	};
	h.inFrame(frameOf(e));
	EXPECT_EQ(b.draws + c.draws, 0);
	EXPECT_FALSE(widgetChrome(c).object);
	h.inFrame(frameOf(e));
	EXPECT_EQ(b.draws, 1);
	EXPECT_EQ(c.draws, 0);
	e.clear();
}

TEST(Wg2Layout, WindowReusesUnaffectedRectanglesWithoutSkippingInteraction) {
	Harness h;
	Probe a{100, 24}, b{110, 24};
	Engine engine;
	engine.setAnchorLayout();
	auto position = Placement::align(Align::Start, Align::Start);
	auto first = engine.mount(BorrowedWidget::of(a), position);
	engine.mount(BorrowedWidget::of(b), position);
	auto frame = [&] {
		detail::LayoutSample sample;
		detail::layoutSample = &sample;
		h.inFrame(frameOf(engine));
		detail::layoutSample = nullptr;
		return sample.arranged;
	};
	EXPECT_EQ(frame(), 2u);
	EXPECT_EQ(frame(), 0u);
	a.w = 124;
	EXPECT_EQ(frame(), 1u);
	engine.setPlacement(first, Placement::anchors(Axis::end(10), Axis::start(5)));
	EXPECT_EQ(frame(), 1u);
	EXPECT_FLOAT_EQ(a.last.x, 666);
	EXPECT_EQ(a.draws, 4);
	EXPECT_EQ(b.draws, 4);
}
