#include <gtest/gtest.h>
#include "wg2_test_harness.h"

using namespace Mk::wg2;
using wg2test::Harness;

TEST(Wg2P1, NativeMultiSelectHandlesMouseRangesAndSelectAll) {
	Harness h;
	h.io().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	MultiSelectModel selection;
	SelectionModel legacy;
	VirtualList<Id("native-list")> list;
	list.rowCount = 5;
	list.rowHeight = 20.0f;
	list.text = [](int row) { return "Row " + std::to_string(row); };
	list.multiSelect = &selection;
	list.selection = &legacy;   // 原生模型必须优先，旧模型不应重复写入
	int lastRow = -1;
	list.onSelect = [&](int row) { lastRow = row; };
	const Rect bounds{20.0f, 20.0f, 260.0f, 200.0f};
	const float rowStride = list.rowHeight + ImGui::GetStyle().ItemSpacing.y;
	const float firstRowY = bounds.y + ImGui::GetStyle().WindowPadding.y + list.rowHeight * 0.5f;
	const auto rowY = [&](int row) { return firstRowY + row * rowStride; };
	auto body = [&] { layout(list, bounds); };

	h.click(40.0f, rowY(0), body);
	EXPECT_EQ(lastRow, 0);
	ASSERT_EQ(selection.size(), 1);
	EXPECT_TRUE(selection.contains(0));

	h.io().AddKeyEvent(ImGuiMod_Ctrl, true);
	h.inFrame(body);
	ASSERT_TRUE(h.io().KeyCtrl);
	h.click(40.0f, rowY(2), body);
	h.io().AddKeyEvent(ImGuiMod_Ctrl, false);
	EXPECT_EQ(lastRow, 2);
	ASSERT_EQ(selection.size(), 2);
	EXPECT_TRUE(selection.contains(0));
	EXPECT_TRUE(selection.contains(2));

	h.io().AddKeyEvent(ImGuiMod_Shift, true);
	h.inFrame(body);
	ASSERT_TRUE(h.io().KeyShift);
	h.click(40.0f, rowY(4), body);
	h.io().AddKeyEvent(ImGuiMod_Shift, false);
	EXPECT_EQ(lastRow, 4);
	ASSERT_EQ(selection.size(), 3);
	EXPECT_FALSE(selection.contains(0));
	EXPECT_TRUE(selection.contains(2));
	EXPECT_TRUE(selection.contains(3));
	EXPECT_TRUE(selection.contains(4));
	EXPECT_TRUE(legacy.empty());

	h.io().AddKeyEvent(ImGuiMod_Ctrl, true);
	h.keyDown(ImGuiKey_A);
	h.inFrame(body);
	h.keyUp(ImGuiKey_A);
	h.io().AddKeyEvent(ImGuiMod_Ctrl, false);
	h.inFrame(body);
	EXPECT_EQ(selection.size(), 5);
}

TEST(Wg2P1, NativeMultiSelectTableKeepsSelectionAcrossSortOrder) {
	Harness h;
	MultiSelectModel selection;
	selection.setSelected(1, true);   // 持久选择原始行 1
	DataTable<Id("native-table")> table;
	table.headers = {"value"};
	table.rowCount = 3;
	table.cell = [](int row, int) { return std::to_string(row); };
	table.multiSelect = &selection;
	const Rect bounds{20.0f, 20.0f, 320.0f, 180.0f};

	h.layoutFrame(table, bounds);
	EXPECT_TRUE(selection.contains(1));

	table.order = {2, 1, 0};         // 模拟排序后的显示顺序
	h.layoutFrame(table, bounds);
	EXPECT_FALSE(selection.contains(0)); // 显示行 0 现在是原始行 2
	EXPECT_TRUE(selection.contains(1));  // 原始行 1 仍被选中
	EXPECT_FALSE(selection.contains(2));
}
