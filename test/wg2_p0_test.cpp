module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

using namespace Mk::wg2;

// —— 数据视图 ——

TEST(Wg2P0, VirtualListVariableRowsOnlyVisitViewportAndTarget) {
	RowHeights heights(100000, 20);
	heights.set(1, 60);
	EXPECT_EQ(heights.rowAt(19), 0);
	EXPECT_EQ(heights.rowAt(79), 1);
	EXPECT_EQ(heights.rowAt(80), 2);
	EXPECT_FLOAT_EQ(heights.offset(99999), 2000020);
	EXPECT_THROW(heights.set(2, 0), std::invalid_argument);
	wg2test::Harness h;
	VirtualList<"varying"> list;
	list.rowCount = heights.count();
	list.heights = &heights;
	list.scrollTo = 99999;
	std::vector<int> rows;
	list.text = [&](int row) { rows.push_back(row); return std::to_string(row); };
	h.layoutFrame(list, Rect{0, 0, 400, 200});
	EXPECT_LT(rows.size(), 20u);
	EXPECT_TRUE(std::ranges::contains(rows, 99999));
}

TEST(Wg2P0, NaturalCellCompare) {
	EXPECT_TRUE(detail::cellLess("2", "10"));
	EXPECT_TRUE(detail::cellLess("file2", "file10"));
	EXPECT_FALSE(detail::cellLess("file10", "file2"));
	EXPECT_TRUE(detail::cellLess("a", "b"));
	EXPECT_FALSE(detail::cellLess("b", "a"));
	EXPECT_TRUE(detail::cellLess("a1b", "a1c"));
	EXPECT_FALSE(detail::cellLess("same", "same"));
}

TEST(Wg2P0, VirtualListHintUsesAvailableOrFixedHeight) {
	VirtualList<Id("vl")> list;
	list.rowCount = 5000;
	EXPECT_FLOAT_EQ(list.hint(Size{320.0f, 200.0f}).w, 320.0f);
	EXPECT_FLOAT_EQ(list.hint(Size{320.0f, 200.0f}).h, 200.0f);
	list.height = 80.0f;
	EXPECT_FLOAT_EQ(list.hint(Size{320.0f, 200.0f}).h, 80.0f);
}

TEST(Wg2P0, VirtualListDrawsLargeDataWithoutCrash) {
	wg2test::Harness h;
	VirtualList<Id("vl")> list;
	list.rowCount = 100000;
	list.text = [](int i) { return "row " + std::to_string(i); };
	h.layoutFrame(list, Rect{0.0f, 0.0f, 400.0f, 200.0f});
	EXPECT_GT(h.frameCount(), 0);
}

TEST(Wg2P0, DataTableSortsByColumn) {
	DataTable<Id("dt")> t;
	t.headers = {"name", "count"};
	t.rowCount = 3;
	const char* names[] = {"b", "a", "c"};
	const char* counts[] = {"10", "2", "1"};
	t.cell = [&](int r, int c) { return std::string(c == 0 ? names[r] : counts[r]); };

	SortState specs{};
	specs.dirty = true;
	specs.specs.push_back(SortSpec{1, SortDirection::Ascending});   // 第一列

	t.rebuildOrder(specs);
	EXPECT_EQ(t.order, (std::vector<int>{1, 0, 2}));   // a, b, c

	specs.specs[0].columnUserId = 2;   // 第二列：1, 2, 10
	t.rebuildOrder(specs);
	EXPECT_EQ(t.order, (std::vector<int>{2, 1, 0}));

	specs.specs[0].direction = SortDirection::Descending;
	t.rebuildOrder(specs);
	EXPECT_EQ(t.order, (std::vector<int>{0, 1, 2}));
}

TEST(Wg2P0, DataTableDrawsInFrame) {
	wg2test::Harness h;
	DataTable<Id("dt")> t;
	t.headers = {"a", "b"};
	t.rowCount = 2000;
	t.cell = [](int r, int c) { return std::to_string(c == 0 ? r : r * 2); };
	h.layoutFrame(t, Rect{0.0f, 0.0f, 500.0f, 300.0f});
	EXPECT_GT(h.frameCount(), 0);
}

// —— 拖放 ——

TEST(Wg2P0, DragPayloadTypeIsStablePerType) {
	const std::string a = payloadType<int>();
	const std::string b = payloadType<int>();
	const std::string c = payloadType<float>();
	EXPECT_EQ(a, b);
	EXPECT_NE(a, c);
	EXPECT_LT(a.size(), 32u);   // 原生负载类型名长度上限（≤32 字符）
}

// —— 对话框族 ——

TEST(Wg2P0, ToastExpiresAfterTtl) {
	ToastHost t;
	t.toast("a", 1.0f);
	t.toast("b", 5.0f);
	t.advance(0.5f);
	EXPECT_EQ(t.items.size(), 2u);
	t.advance(0.6f);
	ASSERT_EQ(t.items.size(), 1u);
	EXPECT_EQ(t.items[0].text, "b");
	t.advance(10.0f);
	EXPECT_TRUE(t.items.empty());
}

TEST(Wg2P0, ConfirmDialogShowSetsContent) {
	ConfirmDialog d;
	d.show("标题", "内容");
	EXPECT_TRUE(d.open);
	EXPECT_EQ(d.title, "标题");
	EXPECT_EQ(d.text, "内容");
}

TEST(Wg2P0, SpinnerAndToastsDrawInFrame) {
	wg2test::Harness h;
	ToastHost toasts;
	toasts.toast("hello");
	Spinner<Id("spin")> spinner;
	h.inFrame([&] {
		toasts.draw(Rect{0.0f, 0.0f, 800.0f, 600.0f});
		spinner.draw(Rect{0.0f, 0.0f, 24.0f, 24.0f});
	});
	EXPECT_GT(h.frameCount(), 0);
}

// —— 输入 ——

TEST(Wg2P0, MultilineInputBufferAndHint) {
	wg2test::Harness h;
	InputTextMultiline<Id("ml"), 128> in;
	in.setText("hello\nworld");
	EXPECT_STREQ(in.c_str(), "hello\nworld");
	h.inFrame([&] {
		const Size s = in.hint(Size{300.0f, 0.0f});
		EXPECT_FLOAT_EQ(s.w, 300.0f);
		EXPECT_GT(s.h, 0.0f);
	});
}

// —— 焦点 / 指针 ——

TEST(Wg2P0, FocusRequestConsumedByDraw) {
	wg2test::Harness h;
	Button<Id("b")> btn;
	btn.label = "ok";
	requestFocus(btn);
	EXPECT_TRUE(widgetChrome(btn).focusRequest);
	h.layoutFrame(btn, Rect{10.0f, 10.0f, 80.0f, 24.0f});
	EXPECT_FALSE(widgetChrome(btn).focusRequest);
}

TEST(Wg2P0, CursorMapping) {
	// Cursor → 原生枚举的映射已收进后端实现（公开接口只暴露 Cursor），
	// 这里在真实上下文中把全部枚举值经框架入口下发一次，覆盖映射表的所有分支。
	wg2test::Harness h;
	h.inFrame([&] {
		for (const Cursor c : {Cursor::Arrow, Cursor::TextInput, Cursor::Hand, Cursor::ResizeEW,
				Cursor::ResizeNS, Cursor::ResizeAll, Cursor::NotAllowed}) {
			setCursor(c);
		}
	});
	SUCCEED();
}

TEST(Wg2P0, VirtualListScrollToSubmitsOffscreenTarget) {
	wg2test::Harness h;
	VirtualList<Id("vl-scroll")> list;
	list.rowCount = 500;
	bool sawTarget = false;
	list.text = [&](int i) {
		if (i == 499) sawTarget = true;
		return std::to_string(i);
	};
	list.scrollTo = 499;   // 末尾行在可见区外：旧实现 clipper 不提交它，SetScrollHereY 永远不执行
	h.layoutFrame(list, Rect{0.0f, 0.0f, 320.0f, 200.0f});
	EXPECT_EQ(list.scrollTo, -1);   // 一次性请求已消费
	EXPECT_TRUE(sawTarget);         // 目标行确实被提交（滚动定位得以触发）
	sawTarget = false;
	h.layoutFrame(list, Rect{0.0f, 0.0f, 320.0f, 200.0f});   // 滚动在下一帧生效：可见区应落在末尾附近
	EXPECT_TRUE(sawTarget);
}

TEST(Wg2P0, DataTableSortExtractsColumnKeysOnce) {
	DataTable<Id("dt-keys")> t;
	t.headers = {"value"};
	t.rowCount = 64;
	int cellCalls = 0;
	t.cell = [&](int row, int) {
		++cellCalls;
		return std::to_string((row * 37) % 64);
	};
	SortState specs{};
	specs.dirty = true;
	specs.specs.push_back(SortSpec{1, SortDirection::Ascending});

	t.rebuildOrder(specs);
	EXPECT_EQ(cellCalls, 64);   // 每行只抽一次 key（旧实现比较器里反复调 cell：2*n*log n 次）
	for (int i = 0; i < t.rowCount; ++i) {
		EXPECT_EQ((t.order[static_cast<std::size_t>(i)] * 37) % 64, i);   // 排序结果仍正确
	}
}

TEST(Wg2P0, VirtualListHeightCorrectionPreservesFirstVisibleRow) {
	wg2test::Harness h;
	RowHeights heights(1000, 24);
	VirtualList<"anchor"> list;
	list.rowCount = heights.count();
	list.heights = &heights;
	std::vector<int> rows;
	list.text = [&](int row) { rows.push_back(row); return std::to_string(row); };
	auto draw = [&] {
		rows.clear();
		h.layoutFrame(list, {0, 0, 320, 180});
		return rows.empty() ? -1 : rows.front();
	};
	list.scrollTo = 500;
	draw();
	draw();
	const auto before = draw();
	ASSERT_GT(before, 480);
	heights.set(10, 240);
	EXPECT_EQ(draw(), before);
	EXPECT_EQ(draw(), before);
}

TEST(Wg2P0, VirtualListStableAnchorFollowsFilteredRows) {
	wg2test::Harness h;
	for (const bool variable : {false, true}) {
		VirtualList<"reorder"> list;
		std::vector<int> keys(1000);
		std::iota(keys.begin(), keys.end(), 1500);
		RowHeights heights(1000, 24);
		list.rowKeys = keys;
		list.rowCount = 1000;
		list.rowHeight = 20;
		if (variable) list.heights = &heights;
		std::vector<int> drawn;
		list.text = [&](int row) {
			drawn.push_back(keys.at(row));
			return std::to_string(keys.at(row));
		};
		auto draw = [&] {
			drawn.clear();
			h.layoutFrame(list, {0, 0, 320, 180});
			return drawn.empty() ? -1 : drawn.front();
		};
		list.scrollTo = 500;
		draw();
		draw();
		const int anchor = draw();
		ASSERT_GT(anchor, 1950);
		keys.erase(keys.begin(), keys.begin() + 170);
		list.rowKeys = keys;
		list.rowCount = int(keys.size());
		heights = RowHeights(int(keys.size()), 24);
		draw();
		EXPECT_EQ(draw(), anchor);
		EXPECT_EQ(draw(), anchor);
	}
}
