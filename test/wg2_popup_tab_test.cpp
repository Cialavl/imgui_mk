#include <gtest/gtest.h>
#include "wg2_test_harness.h"
#include <memory>

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

TEST(Wg2Component, PopupExposesNativeFlagsAndClosableModalState) {
	Harness h;
	Popup<Id("popup-options"), RectProbe<Id("popup-child")>> popup;
	popup.idname = "popup-options-window";
	popup.flags = ImGuiWindowFlags_AlwaysAutoResize;
	popup.openFlags = ImGuiPopupFlags_MouseButtonLeft;
	popup.open = true;
	h.inFrame([&] { layout(popup, Rect{0.0f, 0.0f, 120.0f, 60.0f}); });
	EXPECT_EQ(popup.at<Id("popup-child")>().drawCount, 1);

	PopupModal<Id("modal-options"), RectProbe<Id("modal-child")>> modal;
	modal.idname = "modal-options-window";
	modal.flags = ImGuiWindowFlags_AlwaysAutoResize;
	bool windowOpen = true;
	modal.windowOpen = &windowOpen;
	modal.open = true;
	h.inFrame([&] { layout(modal, Rect{0.0f, 0.0f, 120.0f, 60.0f}); });
	EXPECT_TRUE(windowOpen);
	EXPECT_EQ(modal.at<Id("modal-child")>().drawCount, 1);

	windowOpen = false;   // 模拟原生右上角关闭
	h.inFrame([&] { layout(modal, Rect{0.0f, 0.0f, 120.0f, 60.0f}); });
	EXPECT_FALSE(modal.alive);
	EXPECT_EQ(modal.at<Id("modal-child")>().drawCount, 1);
}

TEST(Wg2Component, StaticTabBarSupportsButtonsFlagsAndCloseRequest) {
	Harness h;
	TabBar<Id("advanced-tabs"),
		Tab<Id("page"), RectProbe<Id("page-content")>>,
		TabItemButton<Id("add-tab")>>
		tabs;
	tabs.idname = "advanced-tabs-window";
	tabs.flags = ImGuiTabBarFlags_Reorderable;
	tabs.at<Id("add-tab")>().title = "+";
	tabs.at<Id("add-tab")>().flags = ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoReorder;
	tabs.at<Id("page")>().title = "Main";
	tabs.at<Id("page")>().flags = ImGuiTabItemFlags_UnsavedDocument;
	tabs.at<Id("page"), Id("page-content")>().h = 10.0f;

	h.inFrame([&] {
		const Size hint = tabs.hint(Size{240.0f, 0.0f});
		EXPECT_GE(hint.h, ImGui::GetFrameHeight() + 10.0f);   // 按钮页签不额外占内容高度
		layout(tabs, Rect{0.0f, 0.0f, 240.0f, 100.0f});
	});

	EXPECT_EQ((tabs.at<Id("page"), Id("page-content")>().drawCount), 1);
	EXPECT_NE(itemStateOf(tabs.at<Id("add-tab")>()).id, 0u);

	tabs.closeRequest = "Main";
	h.inFrame([&] { layout(tabs, Rect{0.0f, 0.0f, 240.0f, 100.0f}); });
	EXPECT_TRUE(tabs.closeRequest.empty());   // 已在 TabBar 绘制时消费
}

TEST(Wg2Component, RuntimeTabsSupportPerItemFlagsAndCloseNotification) {
	Harness h;
	RuntimeTabs<Id("dynamic-advanced-tabs")> tabs;
	tabs.idname = "dynamic-advanced-tabs-window";
	tabs.flags = ImGuiTabBarFlags_Reorderable;
	auto page = std::make_unique<RectProbe<Id("dynamic-page")>>();
	page->h = 8.0f;
	auto* pagePtr = page.get();
	tabs.add("Dynamic", AnyWidget::own(std::move(page)), ImGuiTabItemFlags_UnsavedDocument);

	h.inFrame([&] { layout(tabs, Rect{0.0f, 0.0f, 240.0f, 100.0f}); });
	EXPECT_EQ(pagePtr->drawCount, 1);
	tabs.removeAt(0);
	EXPECT_EQ(tabs.size(), 0u);
	EXPECT_EQ(tabs.closeRequest, "Dynamic");
	h.inFrame([&] {
		EXPECT_FALSE(contextMenuVoid("void-menu", [] {}));
		layout(tabs, Rect{0.0f, 0.0f, 240.0f, 100.0f});
	});
	EXPECT_TRUE(tabs.closeRequest.empty());
}

TEST(Wg2Component, StaticTabBarKeepsTabsWithSameTitleApart) {
	Harness h;
	TabBar<Id("dup-tabs"),
		Tab<Id("dup-one"), RectProbe<Id("dup-one-body")>>,
		Tab<Id("dup-two"), RectProbe<Id("dup-two-body")>>>
		tabs;
	tabs.idname = "dup-tabs-bar";
	auto& one = tabs.at<Id("dup-one")>();
	auto& two = tabs.at<Id("dup-two")>();
	one.title = "Dup";
	two.title = "Dup";
	auto& oneBody = tabs.at<Id("dup-one"), Id("dup-one-body")>();
	auto& twoBody = tabs.at<Id("dup-two"), Id("dup-two-body")>();
	oneBody.h = 8.0f;
	twoBody.h = 8.0f;
	auto body = [&] { layout(tabs, Rect{0.0f, 0.0f, 240.0f, 100.0f}); };

	h.inFrame(body);
	h.inFrame(body);
	// 同名页签不再共用一个 tab：默认只提交第一个页签的内容（旧实现两页 ID 冲突、同时提交）
	EXPECT_GE(oneBody.drawCount, 1);
	EXPECT_EQ(twoBody.drawCount, 0);

	two.flags = ImGuiTabItemFlags_SetSelected;   // 切到第二个同名页签
	h.inFrame(body);                              // 选中请求在下一帧生效
	const int oneBefore = oneBody.drawCount;
	const int twoBefore = twoBody.drawCount;
	h.inFrame(body);
	EXPECT_GE(twoBody.drawCount - twoBefore, 1);
	EXPECT_EQ(oneBody.drawCount - oneBefore, 0);
	two.flags = 0;
}

// 按钮页签条：点标题按钮切页（不再依赖 ImGui 原生页签的选中逻辑）
TEST(Wg2Component, StaticTabBarButtonStripSwitchesPageOnClick) {
	Harness h;
	TabBar<Id("strip-tabs"),
		Tab<Id("strip-a"), RectProbe<Id("strip-a-body")>>,
		Tab<Id("strip-b"), RectProbe<Id("strip-b-body")>>>
		tabs;
	tabs.at<Id("strip-a")>().title = "One";
	tabs.at<Id("strip-b")>().title = "Two";
	auto& bodyA = tabs.at<Id("strip-a"), Id("strip-a-body")>();
	auto& bodyB = tabs.at<Id("strip-b"), Id("strip-b-body")>();
	bodyA.h = 8.0f;
	bodyB.h = 8.0f;

	const Rect bar{10.0f, 10.0f, 240.0f, 100.0f};
	auto frame = [&] { layout(tabs, bar); };
	float clickX = 0.0f, clickY = 0.0f;
	h.inFrame([&] {   // 字体度量只在帧内可用：条宽/条高在帧内算好
		layout(tabs, bar);
		clickX = bar.x + tabs.headerWidth(0) + ImGui::GetStyle().ItemSpacing.x
			+ tabs.headerWidth(1) * 0.5f;
		clickY = bar.y + ImGui::GetFrameHeight() * 0.5f;
	});
	EXPECT_EQ(tabs.active, 0);
	EXPECT_EQ(bodyB.drawCount, 0);

	h.click(clickX, clickY, frame);
	EXPECT_EQ(tabs.active, 1);
	EXPECT_GE(bodyB.drawCount, 1);
}

// 内容区用引擎可见性开合：非当前页 setVisible(false)——不参与布局/命中/绘制
TEST(Wg2Component, StaticTabBarTogglesPageVisibilityByActivePage) {
	Harness h;
	TabBar<Id("vis-tabs"),
		Tab<Id("vis-a"), RectProbe<Id("vis-a-body")>>,
		Tab<Id("vis-b"), RectProbe<Id("vis-b-body")>>>
		tabs;
	tabs.at<Id("vis-a")>().title = "A";
	tabs.at<Id("vis-b")>().title = "B";
	auto& tabA = tabs.at<Id("vis-a")>();
	auto& tabB = tabs.at<Id("vis-b")>();
	auto& bodyA = tabs.at<Id("vis-a"), Id("vis-a-body")>();
	auto& bodyB = tabs.at<Id("vis-b"), Id("vis-b-body")>();
	bodyA.h = 8.0f;
	bodyB.h = 8.0f;

	h.inFrame([&] { layout(tabs, Rect{0.0f, 0.0f, 240.0f, 100.0f}); });
	EXPECT_TRUE(widgetChrome(tabA).visible);
	EXPECT_FALSE(widgetChrome(tabB).visible);
	const int aBefore = bodyA.drawCount;

	tabs.select(1);
	h.inFrame([&] { layout(tabs, Rect{0.0f, 0.0f, 240.0f, 100.0f}); });
	EXPECT_FALSE(widgetChrome(tabA).visible);
	EXPECT_TRUE(widgetChrome(tabB).visible);
	EXPECT_EQ(bodyA.drawCount, aBefore);   // 隐藏页不再绘制
	EXPECT_GE(bodyB.drawCount, 1);
}

// 可关闭页签：closeRequest 命中标题且页签带 open 指针 ⇒ 置 false，并回落到未关闭页
TEST(Wg2Component, StaticTabBarClosesPageThroughOpenPointer) {
	Harness h;
	bool openA = true;
	bool openB = true;
	TabBar<Id("close-tabs"),
		Tab<Id("close-a"), RectProbe<Id("close-a-body")>>,
		Tab<Id("close-b"), RectProbe<Id("close-b-body")>>>
		tabs;
	tabs.at<Id("close-a")>().title = "A";
	tabs.at<Id("close-a")>().open = &openA;
	tabs.at<Id("close-b")>().title = "B";
	tabs.at<Id("close-b")>().open = &openB;
	auto& bodyA = tabs.at<Id("close-a"), Id("close-a-body")>();
	auto& bodyB = tabs.at<Id("close-b"), Id("close-b-body")>();
	bodyA.h = 8.0f;
	bodyB.h = 8.0f;

	auto frame = [&] { layout(tabs, Rect{0.0f, 0.0f, 240.0f, 100.0f}); };
	h.inFrame(frame);
	EXPECT_EQ(tabs.active, 0);

	tabs.closeRequest = "A";
	h.inFrame(frame);
	EXPECT_FALSE(openA);
	EXPECT_EQ(tabs.active, 1);   // 当前页被关 ⇒ 落到第一个未关闭页
	EXPECT_GE(bodyB.drawCount, 1);
}

// 条上按钮：前导/尾巴两种位置，onClick 生效且不计入页序号
TEST(Wg2Component, StaticTabBarStripButtonsFireWithoutChangingPageIndices) {
	Harness h;
	TabBar<Id("btn-tabs"),
		TabItemButton<Id("lead-add")>,
		Tab<Id("btn-a"), RectProbe<Id("btn-a-body")>>,
		Tab<Id("btn-b"), RectProbe<Id("btn-b-body")>>,
		TabItemButton<Id("trail-add")>>
		tabs;
	tabs.at<Id("lead-add")>().title = "<";
	tabs.at<Id("btn-a")>().title = "A";
	tabs.at<Id("btn-b")>().title = "B";
	tabs.at<Id("trail-add")>().title = "+";
	tabs.at<Id("trail-add")>().flags = ImGuiTabItemFlags_Trailing;   // 贴条右端
	int clicks = 0;
	tabs.at<Id("lead-add")>().onClick = [&] { ++clicks; };
	tabs.at<Id("trail-add")>().onClick = [&] { ++clicks; };
	EXPECT_EQ(tabs.pageCount(), 2);   // 条上按钮不占页序号

	const Rect bar{10.0f, 10.0f, 240.0f, 100.0f};
	auto frame = [&] { layout(tabs, bar); };
	float leadX = 0.0f, trailX = 0.0f, clickY = 0.0f;
	h.inFrame([&] {
		layout(tabs, bar);
		const float padX = ImGui::GetStyle().FramePadding.x;
		leadX = bar.x + detail::tabHeaderWidth("<", padX) * 0.5f;
		trailX = bar.x + bar.w - detail::tabHeaderWidth("+", padX) * 0.5f;   // 尾巴按钮贴右端
		clickY = bar.y + ImGui::GetFrameHeight() * 0.5f;
	});
	h.click(leadX, clickY, frame);
	EXPECT_EQ(clicks, 1);
	h.click(trailX, clickY, frame);
	EXPECT_EQ(clicks, 2);
	EXPECT_EQ(tabs.active, 0);        // 条上按钮不切页
}

// 关闭按钮：靠页签 ID 隔离——同名标题下只关自己那颗
TEST(Wg2Component, StaticTabBarCloseButtonClosesOnlyItsOwnPage) {
	Harness h;
	bool openA = true;
	bool openB = true;
	TabBar<Id("x-tabs"),
		Tab<Id("x-a"), RectProbe<Id("x-a-body")>>,
		Tab<Id("x-b"), RectProbe<Id("x-b-body")>>>
		tabs;
	tabs.at<Id("x-a")>().title = "Same";
	tabs.at<Id("x-a")>().open = &openA;
	tabs.at<Id("x-b")>().title = "Same";
	tabs.at<Id("x-b")>().open = &openB;
	auto& bodyB = tabs.at<Id("x-b"), Id("x-b-body")>();
	bodyB.h = 8.0f;

	const Rect bar{10.0f, 10.0f, 240.0f, 100.0f};
	auto frame = [&] { layout(tabs, bar); };
	float closeX = 0.0f, clickY = 0.0f;
	h.inFrame([&] {
		layout(tabs, bar);
		const float padX = ImGui::GetStyle().FramePadding.x;
		const float hwA = detail::tabHeaderWidth("Same", padX) + ImGui::GetFrameHeight();   // 标题 + 关闭钮
		closeX = bar.x + hwA - ImGui::GetFrameHeight() * 0.5f;
		clickY = bar.y + ImGui::GetFrameHeight() * 0.5f;
	});
	h.click(closeX, clickY, frame);
	EXPECT_FALSE(openA);
	EXPECT_TRUE(openB);   // 同名页签的关闭钮没有串到第二颗
	h.inFrame(frame);
	EXPECT_EQ(tabs.active, 1);   // 当前页被关，回落到未关闭页
	EXPECT_GE(bodyB.drawCount, 1);
}

// 覆盖项一致性：barHeight/spacing/padding 改的是「hint 与 draw 同一份几何」
TEST(Wg2Component, StaticTabBarOverridesKeepHintAndDrawInSync) {
	Harness h;
	TabBar<Id("ov-tabs"), Tab<Id("ov-a"), RectProbe<Id("ov-body")>>> tabs;
	tabs.at<Id("ov-a")>().title = "A";
	tabs.at<Id("ov-a"), Id("ov-body")>().h = 10.0f;
	tabs.barHeight = 30.0f;
	tabs.spacing = 7.0f;
	tabs.padding = ImVec2(10.0f, 5.0f);

	h.inFrame([&] {
		EXPECT_NEAR(tabs.hint(Size{200.0f, 0.0f}).h, 30.0f + 7.0f + 10.0f, 0.01f);
		layout(tabs, Rect{5.0f, 6.0f, 200.0f, 100.0f});
		const Rect& body = tabs.at<Id("ov-a"), Id("ov-body")>().last;
		EXPECT_FLOAT_EQ(body.y, 6.0f + 30.0f + 7.0f);   // 条高 + 间距
		EXPECT_FLOAT_EQ(body.x, 5.0f);
		EXPECT_FLOAT_EQ(body.w, 200.0f);
	});

	tabs.barHeight = 0.0f;   // 条高改由 padding.y 推导：字号 + 2*padding.y（X/Y 对称）
	h.inFrame([&] {
		const float bar = ImGui::GetFontSize() + 5.0f * 2.0f;
		EXPECT_NEAR(tabs.hint(Size{200.0f, 0.0f}).h, bar + 7.0f + 10.0f, 0.01f);
	});
}
