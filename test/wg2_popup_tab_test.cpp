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
	EXPECT_TRUE(tabs.closeRequest.empty());   // 已在 BeginTabBar 后消费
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
