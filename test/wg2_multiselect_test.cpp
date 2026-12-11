module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

using namespace Mk::wg2;
using wg2test::Harness;

TEST(Wg2P1, NativeMultiSelectHandlesMouseRangesAndSelectAll) {
	Harness h;
	h.enableKeyboardNav();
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
	const float rowStride = list.rowHeight + backend::Style().itemSpacing.y;
	const float firstRowY = bounds.y + backend::Style().windowPadding.y + list.rowHeight * 0.5f;
	const auto rowY = [&](int row) { return firstRowY + row * rowStride; };
	auto body = [&] { layout(list, bounds); };

	h.click(40.0f, rowY(0), body);
	EXPECT_EQ(lastRow, 0);
	ASSERT_EQ(selection.size(), 1);
	EXPECT_TRUE(selection.contains(0));

	h.modifierDown(Modifier::Ctrl);
	h.inFrame(body);
	ASSERT_TRUE(h.modifierHeld(Modifier::Ctrl));
	h.click(40.0f, rowY(2), body);
	h.modifierUp(Modifier::Ctrl);
	EXPECT_EQ(lastRow, 2);
	ASSERT_EQ(selection.size(), 2);
	EXPECT_TRUE(selection.contains(0));
	EXPECT_TRUE(selection.contains(2));

	h.modifierDown(Modifier::Shift);
	h.inFrame(body);
	ASSERT_TRUE(h.modifierHeld(Modifier::Shift));
	h.click(40.0f, rowY(4), body);
	h.modifierUp(Modifier::Shift);
	EXPECT_EQ(lastRow, 4);
	ASSERT_EQ(selection.size(), 3);
	EXPECT_FALSE(selection.contains(0));
	EXPECT_TRUE(selection.contains(2));
	EXPECT_TRUE(selection.contains(3));
	EXPECT_TRUE(selection.contains(4));
	EXPECT_TRUE(legacy.empty());

	h.modifierDown(Modifier::Ctrl);
	h.keyDown(Key::A);
	h.inFrame(body);
	h.keyUp(Key::A);
	h.modifierUp(Modifier::Ctrl);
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
