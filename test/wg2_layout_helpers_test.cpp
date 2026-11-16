#include <gtest/gtest.h>
#include "wg2_test_harness.h"

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

TEST(Wg2Component, GroupAndClipRectWrapStaticChildren) {
	Harness h;
	Group<Id("group"), RectProbe<Id("group-child")>> group;
	group.at<Id("group-child")>().w = 20.0f;
	group.at<Id("group-child")>().h = 12.0f;
	ClipRect<Id("clip"), RectProbe<Id("clip-child")>> clip;
	clip.at<Id("clip-child")>().w = 12.0f;
	clip.at<Id("clip-child")>().h = 8.0f;

	h.inFrame([&] {
		layout(group, Rect{20.0f, 20.0f, 80.0f, 40.0f});
		layout(clip, Rect{20.0f, 70.0f, 40.0f, 20.0f});
	});
	EXPECT_EQ(group.at<Id("group-child")>().drawCount, 1);
	EXPECT_EQ(clip.at<Id("clip-child")>().drawCount, 1);
}

TEST(Wg2Component, AlignmentNewLineAndSpacingHelpersDraw) {
	Harness h;
	AlignTextToFramePadding<Id("align")> align;
	NewLine<Id("newline")> newline;
	Spacing<Id("spacing")> spacing;
	h.inFrame([&] {
		layout(align, Rect{20.0f, 20.0f, 0.0f, 0.0f});
		ImGui::TextUnformatted("aligned");
		layout(newline, Rect{20.0f, 50.0f, 0.0f, 0.0f});
		layout(spacing, Rect{20.0f, 70.0f, 0.0f, 0.0f});
	});
}

TEST(Wg2Component, GenericTableSupportsAngledHeadersHiddenColumnsAndCustomHeader) {
	Harness h;
	Table<Id("advanced-table")> table;
	table.columns = {
		{"A", ImGuiTableColumnFlags_AngledHeader | ImGuiTableColumnFlags_DefaultSort | ImGuiTableColumnFlags_WidthFixed, 80.0f, 1},
		{"B", ImGuiTableColumnFlags_AngledHeader | ImGuiTableColumnFlags_WidthStretch, 0.0f, 2},
	};
	table.flags = ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Hideable;
	table.angledHeaders = true;
	table.columnEnabled = {true, false};   // 隐藏第二列
	table.rowCount = 2;
	int cells = 0;
	table.row = [&](int row) {
		ImGui::TableSetColumnIndex(0);
		++cells;
		ImGui::Text("%d", row);
	};
	h.inFrame([&] { layout(table, Rect{20.0f, 20.0f, 300.0f, 140.0f}); });
	EXPECT_EQ(cells, 2);

	int customHeaders = 0;
	table.angledHeaders = false;
	table.columnEnabled.clear();
	table.headerRow = [&] {
		++customHeaders;
		ImGui::TableHeadersRow();
	};
	h.inFrame([&] { layout(table, Rect{20.0f, 20.0f, 300.0f, 140.0f}); });
	EXPECT_EQ(customHeaders, 1);
}
