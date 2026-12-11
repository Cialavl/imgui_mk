module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 第一层 · 菜单与弹窗

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

TEST(Wg2Component, MenuBarMenuAndMenuItemDraw) {
	Harness h;
	int clicks = 0;
	MenuBar<Id("bar"),
		Menu<Id("file"),
			MenuItem<Id("open")>,
			MenuItem<Id("quit")>>>
		bar;
	bar.at<Id("file")>().name = "File";
	bar.at<Id("file"), Id("open")>().name = "Open";
	bar.at<Id("file"), Id("open")>().shortcut = "Ctrl+O";
	bar.at<Id("file"), Id("open")>().onClick = [&] { ++clicks; };
	bar.at<Id("file"), Id("quit")>().name = "Quit";

	h.inFrame([&] {
		EXPECT_GT(bar.hint(Size{0.0f, 0.0f}).h, 0.0f);
		layout(bar, Rect{0.0f, 0.0f, 300.0f, 30.0f});   // 菜单未展开：只画菜单栏
	});
	EXPECT_EQ(clicks, 0);
}

TEST(Wg2Component, PopupAndModalOpenThroughOwnState) {
	Harness h;
	Popup<Id("pop"), RectProbe<Id("pl")>> pop;
	pop.idname = "wg2-test-popup";

	// 关闭状态：BeginPopup 返回 false，子项不绘制
	h.inFrame([&] { layout(pop, Rect{0.0f, 0.0f, 100.0f, 40.0f}); });
	EXPECT_EQ(pop.at<Id("pl")>().drawCount, 0);

	pop.open = true;   // 控件自己的请求位 → 本帧 OpenPopup
	h.inFrame([&] { layout(pop, Rect{0.0f, 0.0f, 100.0f, 40.0f}); });
	EXPECT_EQ(pop.at<Id("pl")>().drawCount, 1);
	EXPECT_FALSE(pop.open);   // 一次性请求已被消费

	PopupModal<Id("modal"), RectProbe<Id("ml")>> modal;
	modal.idname = "wg2-test-modal";
	modal.open = true;
	h.inFrame([&] { layout(modal, Rect{0.0f, 0.0f, 100.0f, 40.0f}); });
	EXPECT_EQ(modal.at<Id("ml")>().drawCount, 1);
	EXPECT_FALSE(modal.open);
}

TEST(Wg2Component, ClosedPopupAndModalOccupyNoLayoutSpace) {
	{
		Harness h;
		Popup<Id("hint-popup"), RectProbe<Id("hint-popup-body")>> popup;
		popup.idname = "wg2-test-hint-popup";
		popup.at<Id("hint-popup-body")>().w = 120.0f;
		popup.at<Id("hint-popup-body")>().h = 40.0f;

		h.inFrame([&] {
			layout(popup, Rect{0.0f, 0.0f, 120.0f, 40.0f});
			const Size closed = popup.hint(Size{200.0f, 200.0f});
			EXPECT_FLOAT_EQ(closed.w, 0.0f);   // 关闭：不占布局
			EXPECT_FLOAT_EQ(closed.h, 0.0f);
		});

		popup.open = true;
		h.inFrame([&] {
			layout(popup, Rect{0.0f, 0.0f, 120.0f, 40.0f});
			const Size opened = popup.hint(Size{200.0f, 200.0f});
			EXPECT_FLOAT_EQ(opened.w, 120.0f);   // 打开：维持按内容占位
			EXPECT_FLOAT_EQ(opened.h, 40.0f);
		});
		EXPECT_TRUE(popup.alive);
	}
	{
		Harness h;
		PopupModal<Id("hint-modal"), RectProbe<Id("hint-modal-body")>> modal;
		modal.idname = "wg2-test-hint-modal";
		modal.at<Id("hint-modal-body")>().h = 30.0f;

		h.inFrame([&] {
			layout(modal, Rect{0.0f, 0.0f, 120.0f, 30.0f});
			EXPECT_FLOAT_EQ(modal.hint(Size{200.0f, 200.0f}).h, 0.0f);   // 关闭的模态不占布局
		});

		modal.open = true;
		h.inFrame([&] {
			layout(modal, Rect{0.0f, 0.0f, 120.0f, 30.0f});
			EXPECT_GT(modal.hint(Size{200.0f, 200.0f}).h, 0.0f);
		});
	}
}
