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

TEST(Wg2P1, NativeMultiSelectBusinessKeysSurviveFilterAndShiftRange) {
	Harness h;
	h.enableKeyboardNav();
	MultiSelectModel selection;
	VirtualList<"stable"> list;
	list.rowCount = 5;
	list.rowKeys = {70, 99, 30, 811, 28};
	list.rowHeight = 20;
	list.text = [&](int row) { return std::to_string(list.rowKeys[row]); };
	list.multiSelect = &selection;
	const Rect bounds{20, 20, 260, 200};
	auto body = [&] { layout(list, bounds); };
	auto y = [&](int row) {
		return bounds.y + backend::Style().windowPadding.y + 10 + row * (20 + backend::Style().itemSpacing.y);
	};
	h.click(40, y(1), body);
	EXPECT_EQ(selection.size(), 1);
	EXPECT_TRUE(selection.contains(99));
	list.rowKeys = {99, 28, 811, 30};
	list.rowCount = 4;
	h.inFrame(body);
	EXPECT_TRUE(selection.contains(99));
	h.modifierDown(Modifier::Shift);
	h.inFrame(body);
	h.click(40, y(2), body);
	h.modifierUp(Modifier::Shift);
	h.inFrame(body);
	EXPECT_TRUE(selection.contains(99));
	EXPECT_TRUE(selection.contains(28));
	EXPECT_TRUE(selection.contains(811));
	EXPECT_EQ(selection.size(), 3);
}

TEST(Wg2P1, NativeMultiSelectTableDoesNotRetainBorrowedMapping) {
	Harness h;
	MultiSelectModel selection;
	int tag{};
	selection.userData = &tag;
	selection.storageIdFor = [](int key) { return std::int64_t(key + 20); };
	selection.setSelected(17, true);
	{
		DataTable<"keyed"> table;
		table.headers = {"number"};
		table.rowKeys = {17, 300, 9};
		table.rowCount = 3;
		table.cell = [](int row, int) { return std::to_string(3 - row); };
		table.multiSelect = &selection;
		h.layoutFrame(table, {0, 0, 360, 200});
		EXPECT_EQ(selection.userData, &tag);
		EXPECT_TRUE(selection.contains(17));
		EXPECT_EQ(selection.storageIdFor(1), 21);
	}
	EXPECT_TRUE(selection.contains(17));
	EXPECT_FALSE(selection.contains(9));
}

TEST(Wg2P1, SelectionModelUsesVisualRangeWithSparseSortedKeys) {
	detail::RowKeys keys, order;
	keys = {70, 99, 30, 811, 28};
	order = {4, 1, 3, 0, 2};
	detail::RowProjection rows;
	EXPECT_TRUE(rows.sync(5, keys, &order));
	EXPECT_FALSE(rows.sync(5, keys, &order));
	SelectionModel selection;
	rows.click(selection, 1, false, false);
	rows.click(selection, 3, false, true);
	EXPECT_EQ(selection.items, (std::vector<int>{70, 99, 811}));
	EXPECT_EQ(selection.primary, 70);
	order = {1, 3, 2, 0, 4};
	EXPECT_TRUE(rows.sync(5, keys, &order));
	EXPECT_EQ(rows.position(selection.anchor), 0);
	rows.click(selection, 1, false, true);
	EXPECT_EQ(selection.items, (std::vector<int>{99, 811}));
	keys = {70, 99, 99, 811, 28};
	EXPECT_THROW(rows.sync(5, keys, &order), std::invalid_argument);
	EXPECT_EQ(rows.key(1), 811);
	EXPECT_THROW(rows.sync(4, keys), std::invalid_argument);
}

TEST(Wg2P1, InconsistentRowKeysSkipDrawingAndRecoverNextFrame) {
	Harness h;
	int calls{};
	VirtualList<"partial"> list;
	list.rowCount = 3;
	list.rowKeys = {1, 2};
	list.text = [&](int i) { ++calls; return std::to_string(i); };
	DataTable<"duplicate"> table;
	table.headers = {"column"};
	table.rowCount = 3;
	table.rowKeys = {1, 1, 2};
	table.cell = [&](int i, int) { ++calls; return std::to_string(i); };
	auto body = [&] {
		const auto before = backend::GetID("sentinel");
		layout(list, {0, 0, 300, 150});
		layout(table, {0, 155, 300, 150});
		EXPECT_EQ(before, backend::GetID("sentinel"));
	};
	h.inFrame(body);
	EXPECT_EQ(calls, 0);
	list.rowKeys = {1, 2, -1};
	table.rowKeys = {1, 2, 3};
	table.order = {1, 2, 3};
	h.inFrame(body);
	EXPECT_EQ(calls, 0);
	list.rowKeys = {1, 2, 3};
	table.order = {0, 1, 2};
	h.inFrame(body);
	EXPECT_GE(calls, 6);
}

TEST(Wg2P1, NativeMultiSelectRebindAndScrollFromCallbackTakeEffectNextFrame) {
	Harness h;
	MultiSelectModel first, second;
	VirtualList<"rebind"> list;
	list.rowCount = 3;
	list.rowKeys = {21, 33, 45};
	list.rowHeight = 20;
	list.multiSelect = &first;
	first.setSelected(45, true);
	bool rebind = true;
	list.text = [&](int row) {
		if (std::exchange(rebind, false)) {
			EXPECT_TRUE(first.contains(45));
			list.multiSelect = &second;
			list.scrollTo = 2;
		}
		return std::to_string(row);
	};
	const Rect bounds{20, 20, 260, 200};
	h.layoutFrame(list, bounds);
	EXPECT_EQ(list.scrollTo.get(), 2);
	h.layoutFrame(list, bounds);
	EXPECT_EQ(list.scrollTo.get(), -1);
	EXPECT_TRUE(first.contains(45));
	EXPECT_TRUE(second.empty());
}
