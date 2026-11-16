#include <gtest/gtest.h>
#include "wg2_test_harness.h"

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

TEST(Wg2Component, ComboBoxDrawsStaticChildrenWhenOpen) {
	Harness h;
	ComboBox<Id("combo"), RectProbe<Id("combo-child")>> combo;
	combo.name = "Choices";
	combo.preview = "Choose";
	const Rect bounds{20.0f, 20.0f, 220.0f, 26.0f};
	auto body = [&] { layout(combo, bounds); };

	h.inFrame(body);
	EXPECT_EQ(combo.at<Id("combo-child")>().drawCount, 0);

	h.click(40.0f, 30.0f, body);
	const int openedFrames = combo.at<Id("combo-child")>().drawCount;
	EXPECT_GT(openedFrames, 0);
	h.inFrame(body);
	EXPECT_EQ(combo.at<Id("combo-child")>().drawCount, openedFrames + 1);
}

TEST(Wg2Component, ListBoxScopeDrawsAllStaticChildren) {
	Harness h;
	ListBoxScope<Id("list"), RectProbe<Id("first")>, RectProbe<Id("second")>> list;
	list.name = "Items";
	list.size = ImVec2(220.0f, 100.0f);

	h.inFrame([&] {
		const Size hint = list.hint(Size{300.0f, 0.0f});
		EXPECT_FLOAT_EQ(hint.w, 220.0f);
		EXPECT_FLOAT_EQ(hint.h, 100.0f);
		layout(list, Rect{20.0f, 20.0f, 220.0f, 100.0f});
	});

	EXPECT_EQ(list.at<Id("first")>().drawCount, 1);
	EXPECT_EQ(list.at<Id("second")>().drawCount, 1);
}

TEST(Wg2Component, WindowMenuBarUsesCurrentWindow) {
	Harness h;
	WindowMenuBar<Id("window-menu"), RectProbe<Id("menu-child")>> menu;

	h.inFrame([&] {
		ImGui::Begin("menu-host", nullptr, ImGuiWindowFlags_MenuBar);
		layout(menu, Rect{});
		ImGui::End();
	}, false);

	EXPECT_EQ(menu.at<Id("menu-child")>().drawCount, 1);
}

TEST(Wg2Component, RichTooltipDrawsChildForHoveredItem) {
	Harness h;
	ImGui::GetStyle().HoverFlagsForTooltipMouse = ImGuiHoveredFlags_None;
	Button<Id("tooltip-target")> target;
	target.label = "Target";
	RichTooltip<Id("rich-tooltip"), RectProbe<Id("tooltip-child")>> tooltip;
	auto body = [&] {
		layout(target, Rect{20.0f, 20.0f, 100.0f, 26.0f});
		layout(tooltip, Rect{});
	};

	h.inFrame(body);
	EXPECT_EQ(tooltip.at<Id("tooltip-child")>().drawCount, 0);

	h.mouseTo(30.0f, 30.0f);
	h.inFrame(body);
	EXPECT_EQ(tooltip.at<Id("tooltip-child")>().drawCount, 1);
}
