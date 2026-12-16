module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

TEST(Wg2Component, GenericTableRunsArbitraryRowContent) {
	Harness h;
	Table<Id("generic-table")> table;
	table.idname = "generic-table-window";
	table.columns = {
		{"Name", tablecolflags::WidthFixed, 100.0f, 1},
		{"Value", tablecolflags::WidthStretch, 0.0f, 2},
	};
	table.rowCount = 2;
	table.flags = tableflags::Borders | tableflags::RowBg | tableflags::ScrollY;
	table.freezeRows = 1;
	table.rowMinHeight = 22.0f;
	int cells = 0;
	table.row = [&](int row) {
		for (int column = 0; column < 2; ++column) {
			backend::TableSetColumnIndex(column);
			++cells;
			backend::TextRaw(std::to_string(row) + "/" + std::to_string(column));
			if (column == 1) backend::SmallButton("cell-button");
		}
	};

	h.inFrame([&] {
		EXPECT_GT(table.hint(Size{300.0f, 0.0f}).h, 0.0f);
		layout(table, Rect{20.0f, 20.0f, 320.0f, 160.0f});
	});
	EXPECT_EQ(cells, 4);   // 2 行 × 2 列，单元格内可提交任意框架控件
}

TEST(Wg2Component, TextAndFnTableExposeFlagsAndWidgetCells) {
	Harness h;
	const char* headers[] = {"A", "B"};
	std::vector<std::vector<std::string>> rows = {{"0", "1"}};
	TextTable<Id("text-flags")> text;
	text.headers = headers;
	text.headerCount = 2;
	text.rows = &rows;
	text.flags = tableflags::Borders | tableflags::Resizable;
	text.showHeaders = false;
	text.rowMinHeight = 20.0f;

	FnTable<Id("fn-widget")> fn;
	fn.headers = headers;
	fn.headerCount = 2;
	fn.rowCount = 2;
	fn.flags = tableflags::BordersInnerV;
	fn.rowMinHeight = 20.0f;
	int widgetCells = 0;
	fn.setCellWidget([&](int, int) {
		++widgetCells;
		backend::TextUnformatted("widget");
	});

	h.inFrame([&] {
		layout(text, Rect{20.0f, 20.0f, 260.0f, 100.0f});
		layout(fn, Rect{20.0f, 140.0f, 260.0f, 100.0f});
	});
	EXPECT_EQ(widgetCells, 4);
}

TEST(Wg2Component, SelectableUsesNaturalSizeInFlow) {
	Harness h;
	Selectable<"flow"> row;
	row.name = "Row";
	h.inFrame([&] {
		row.draw({});
		const auto item = backend::ItemStateSnapshot();
		EXPECT_GT(item.rectMax.x - item.rectMin.x, backend::CalcTextSize("Row").x);
		EXPECT_GE(item.rectMax.y - item.rectMin.y, backend::CalcTextSize("Row").y);
	});
}

TEST(Wg2Component, SelectableSupportsFlagsAndClickCallback) {
	Harness h;
	bool selected = false;
	int clicks = 0;
	Selectable<Id("selectable-full")> selectable;
	selectable.name = "Row";
	selectable.selected = &selected;
	selectable.flags = selectableflags::AllowDoubleClick;
	selectable.onClick = [&] { ++clicks; };
	auto body = [&] { layout(selectable, Rect{20.0f, 20.0f, 200.0f, 24.0f}); };

	h.click(30.0f, 30.0f, body);
	EXPECT_TRUE(selected);
	EXPECT_EQ(clicks, 1);
}

TEST(Wg2Component, TreeAndCollapsingExposeNativeFlagsAndClosePointer) {
	Harness h;
	Tree<Id("tree-flags"), RectProbe<Id("tree-child")>> tree;
	tree.title = "Tree";
	tree.defaultOpen = true;
	tree.flags = treeflags::SpanAvailWidth;
	tree.at<Id("tree-child")>().h = 10.0f;
	tree.at<"tree-child">().w = 30.f;

	bool visible = true;
	Collapsing<Id("collapsing-flags"), RectProbe<Id("collapsing-child")>> collapsing;
	collapsing.title = "Collapsing";
	collapsing.defaultOpen = true;
	collapsing.flags = treeflags::Framed;
	collapsing.visible = &visible;
	collapsing.at<Id("collapsing-child")>().h = 10.0f;

	h.inFrame([&] {
		layout(tree, Rect{20.0f, 20.0f, 240.0f, 100.0f});
		layout(collapsing, Rect{20.0f, 140.0f, 240.0f, 100.0f});
	});
	EXPECT_EQ(tree.at<Id("tree-child")>().drawCount, 1);
	EXPECT_EQ(collapsing.at<Id("collapsing-child")>().drawCount, 1);

	visible = false;
	h.inFrame([&] { layout(collapsing, Rect{20.0f, 140.0f, 240.0f, 100.0f}); });
	EXPECT_EQ(collapsing.at<Id("collapsing-child")>().drawCount, 1);   // 隐藏后不再提交内容
}

TEST(Wg2Component, ComboAndListBoxExposePopupSizing) {
	Harness h;
	int comboIndex = 0, listIndex = 1;
	const char* const items[] = {"A", "B", "C"};
	Combo<Id("combo-sizing")> combo;
	combo.name = "Combo";
	combo.items = items;
	combo.count = 3;
	combo.current = &comboIndex;
	combo.popupMaxHeightInItems = 2;
	ListBox<Id("list-sizing")> list;
	list.name = "List";
	list.items = items;
	list.count = 3;
	list.current = &listIndex;
	list.heightInItems = 4;

	h.inFrame([&] {
		layout(combo, Rect{20.0f, 20.0f, 220.0f, 24.0f});
		layout(list, Rect{20.0f, 55.0f, 220.0f, 100.0f});
	});
}
