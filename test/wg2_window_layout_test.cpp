module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 窗口级布局（docs/wg2/window-layout-requirements.md 验收项 A01–A09、A11）。
// 用离线 Harness 直接驱动 Mk::wg2::detail::WindowLayoutEngine（窗口 render 每帧做的同一件事），
// 不创建真实 GLFW 窗口。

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
	engine.setCentralWidget(BorrowedWidget::of(table));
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
	Mk::wg2::sizeOf(toolbar).fixedH = 48.0f;
	Mk::wg2::sizeOf(status).fixedH = 24.0f;
	Mk::wg2::setStretch(editor, 1.0f);

	engine.addWidget(BorrowedWidget::of(toolbar));
	engine.setCentralWidget(BorrowedWidget::of(editor));
	engine.addWidget(BorrowedWidget::of(status));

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
	engine.addWidget(BorrowedWidget::of(toolbar));
	engine.setCentralWidget(BorrowedWidget::of(editorA));
	engine.addWidget(BorrowedWidget::of(status));

	harness.inFrame(frameOf(engine));
	const Rect slot = editorA.last;
	const int aDraws = editorA.draws;

	engine.setCentralWidget(BorrowedWidget::of(editorB));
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
	engine.setCentralWidget(BorrowedWidget::of(content), 8.0f, 8.0f);
	harness.inFrame(frameOf(engine));
	EXPECT_FLOAT_EQ(engine.padding().left, 8.0f);
	EXPECT_FLOAT_EQ(engine.padding().top, 8.0f);

	engine.setCentralWidget(BorrowedWidget::of(content), 16.0f);   // padY 省略 → 0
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
	anchored.addWidget(BorrowedWidget::of(ok), Placement::align(Align::End, Align::End));
	Probe anchorProbe;   // 同一放置参数的纯探针：验证引擎分配矩形
	Mk::wg2::setFixedSize(anchorProbe, 120.0f, 36.0f);
	anchored.addWidget(BorrowedWidget::of(anchorProbe), Placement::align(Align::End, Align::End));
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
	engine.addWidget(BorrowedWidget::of(spacer));
	engine.addWidget(BorrowedWidget::of(input));

	harness.inFrame(frameOf(engine));
	const Rect inputRect = itemStateOf(input).rect;
	harness.click(inputRect.x + inputRect.w * 0.5f, inputRect.y + inputRect.h * 0.5f, frameOf(engine));
	harness.typeText("abc");
	harness.inFrame(frameOf(engine));
	ASSERT_EQ(std::string(input.c_str()), "abc");

	engine.removeWidget(BorrowedWidget::of(spacer).object);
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
	engine.addWidget(BorrowedWidget::of(corner), Placement::anchors(Axis::end(16.0f), Axis::start(12.0f)));

	FillProbe spanning;
	engine.addWidget(BorrowedWidget::of(spanning), Placement::anchors(Axis::between(16.0f, 16.0f), Axis::fill()));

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

	engine.addWidget(BorrowedWidget::of(chart));
	engine.addWidget(BorrowedWidget::of(reset), Placement::align(Align::End, Align::End));
	engine.addWidget(BorrowedWidget::of(decoration),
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
	engine.addWidget(BorrowedWidget::of(a));
	engine.addWidget(BorrowedWidget::of(b));

	a.onDraw = [&] {
		engine.removeWidget(BorrowedWidget::of(b).object);
		engine.addWidget(BorrowedWidget::of(c));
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
	self.addWidget(BorrowedWidget::of(solo));
	solo.onDraw = [&] { self.removeWidget(BorrowedWidget::of(solo).object); };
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
	engine.setCentralWidget(BorrowedWidget::of(button));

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

// A11 旧装配入口：中央项 + 独立状态栏都参与窗口布局（setContent 仍走中央项）
TEST(Wg2Layout, WindowCentralPlusIndependentStatusBar) {
	Harness harness;
	Engine engine;
	engine.setColumnLayout(6.0f);
	Probe compositeRoot, status;
	engine.setCentralWidget(BorrowedWidget::of(compositeRoot));
	engine.addWidget(BorrowedWidget::of(status));
	EXPECT_EQ(engine.size(), 2u);
	EXPECT_EQ(engine.centralWidget(), static_cast<const void*>(&compositeRoot));

	harness.inFrame(frameOf(engine));
	EXPECT_LT(compositeRoot.last.y, status.last.y);
	EXPECT_FLOAT_EQ(status.last.y, compositeRoot.last.y + compositeRoot.last.h + 6.0f);
	EXPECT_FLOAT_EQ(status.last.w, compositeRoot.last.w);
}