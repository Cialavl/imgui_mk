module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 第一层 · 表格与文件对话框

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

TEST(Wg2Component, TextTableAndFnTableDrawRows) {
	Harness h;
	const char* headers[] = {"Name", "Value"};
	std::vector<std::vector<std::string>> rows = {{"A", "1"}, {"B", "2"}};

	TextTable<Id("tt")> tt;
	tt.headers = headers;
	tt.headerCount = 2;
	tt.rows = &rows;
	tt.idname = "wg2-test-table";

	FnTable<Id("ft")> ft;
	ft.headers = headers;
	ft.headerCount = 2;
	ft.rowCount = 3;
	ft.idname = "wg2-test-fntable";
	ft.cell = [](int r, int c) { return std::to_string(r) + "," + std::to_string(c); };

	h.inFrame([&] {
		EXPECT_GT(tt.hint(Size{300.0f, 0.0f}).h, 0.0f);
		EXPECT_GT(ft.hint(Size{300.0f, 0.0f}).h, 0.0f);
		layout(tt, Rect{0.0f, 0.0f, 300.0f, 100.0f});
		layout(ft, Rect{0.0f, 120.0f, 300.0f, 100.0f});
	});
}

TEST(Wg2Component, FileDialogIdleStateIsInert) {
	FileDialog dlg;
	EXPECT_FALSE(dlg.busy());
	std::string path;
	EXPECT_FALSE(dlg.poll(path));   // 未打开时 poll 恒为 false
}

TEST(Wg2Component, FnTableOnlySubmitsVisibleRows) {
	Harness h;
	const char* headers[]{"Label"};
	FnTable<"virtual"> table;
	table.headers = headers;
	table.headerCount = 1;
	table.rowCount = 100000;
	table.flags = tableflags::ScrollY;
	table.outerSize = Vec2{300, 160};
	int submitted{};
	table.cell = [&](int row, int) { ++submitted; return std::to_string(row); };
	for (int frame = 0; frame < 2; ++frame) {
		submitted = 0;
		h.layoutFrame(table, {0, 0, 300, 160});
		EXPECT_GT(submitted, 0);
		EXPECT_LT(submitted, 32);
	}
}

TEST(Wg2Component, DataTableStartsUnsortedWithoutReadingOffscreenCells) {
	Harness h;
	DataTable<"unsorted"> table;
	table.headers = {"value"};
	table.rowCount = 10000;
	int calls{};
	table.cell = [&](int row, int) { ++calls; return std::to_string(10000 - row); };
	h.layoutFrame(table, {0, 0, 300, 150});
	EXPECT_GT(calls, 0);
	EXPECT_LT(calls, 32);
	EXPECT_TRUE(table.order.empty());
	table.rowCount = 3;
	SortState sort;
	sort.specs.push_back({1, SortDirection::Ascending});
	table.rebuildOrder(sort);
	EXPECT_EQ(table.order, (std::vector<int>{2, 1, 0}));
	table.rebuildOrder({});
	EXPECT_TRUE(table.order.empty());
	table.order = {1, 2, 0};
	h.layoutFrame(table, {0, 0, 300, 150});
	EXPECT_EQ(table.order, (std::vector<int>{1, 2, 0}));
}

TEST(Wg2Component, TableHintsRespectMinimumHeaderPaddingAndOuterSize) {
	Harness h;
	const char* headers[]{"Heading"};
	std::vector<std::vector<std::string>> data{{"A"}, {"B"}};
	TextTable<"text"> text;
	text.headers = headers;
	text.headerCount = 1;
	text.rows = &data;
	FnTable<"fn"> fn;
	fn.rowCount = 2;
	Table<"table"> generic;
	generic.rowCount = 2;
	h.inFrame([&] {
		const auto line = backend::GetTextLineHeight() + 2 * backend::Style().cellPadding.y;
		auto check = [&](auto& table) {
			table.rowMinHeight = 60.f;
			table.showHeaders = false;
			EXPECT_FLOAT_EQ(table.hint({260, 0}).h, 120);
			table.showHeaders = true;
			EXPECT_FLOAT_EQ(table.hint({260, 0}).h, 120 + line);
			table.outerSize = Vec2{230, 90};
			table.flags = tableflags::ScrollY;
			EXPECT_FLOAT_EQ(table.hint({260, 0}).w, 230);
			EXPECT_FLOAT_EQ(table.hint({260, 0}).h, 90);
		};
		check(text);
		check(fn);
		check(generic);
		text.outerSize = Vec2{};
		text.rowMinHeight = 0;
		text.showHeaders = false;
		data.push_back({"one\ntwo"});
		EXPECT_GE(text.hint({260, 0}).h, 3 * (line + backend::GetTextLineHeight()));
		data.back()[0] = "one";
		text.refreshRows();
		EXPECT_FLOAT_EQ(text.hint({260, 0}).h, 3 * line);
	});
}
