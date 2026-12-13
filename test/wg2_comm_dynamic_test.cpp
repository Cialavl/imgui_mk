module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 第四层 · 动态容器：RuntimeList / RuntimeTabs / RuntimeGrid / AnyWidget

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;
using wg2test::CaptureProbe;
using wg2test::FnProbe;   // 绘制时刻钩子（原 wg2::Update 的测试替身）

TEST(Wg2Comm, RuntimeListExposesTypedChildrenById) {
	Harness h;
	RuntimeList<Id("list")> list;
	list.spacing = 0.0f;
	list.marginX = 0.0f;
	list.marginY = 0.0f;

	auto make = [](const char* idname, float w, float hgt) {
		auto p = std::make_unique<RectProbe<Id("item")>>();
		p->w = w;
		p->h = hgt;
		AnyWidget a = AnyWidget::own(std::move(p));
		a.idname = idname;
		return a;
	};

	list.add(make("a", 10.0f, 5.0f));
	list.add(make("b", 20.0f, 7.0f));
	EXPECT_EQ(list.size(), 2u);
	ASSERT_NE(list.findById("b"), nullptr);
	EXPECT_FLOAT_EQ(list.findById("b")->hint(Size{100.0f, 0.0f}).h, 7.0f);

	h.inFrame([&] {
		EXPECT_FLOAT_EQ(list.hint(Size{100.0f, 0.0f}).h, 12.0f);
		layout(list, Rect{0.0f, 0.0f, 100.0f, 40.0f});
	});

	list.removeAt(0);
	EXPECT_EQ(list.size(), 1u);
	EXPECT_EQ(list.findById("a"), nullptr);
	list.clear();
	EXPECT_EQ(list.size(), 0u);
}

TEST(Wg2Comm, RuntimeTabsAreFoundByTitleOrId) {
	Harness h;
	RuntimeTabs<Id("tabs")> tabs;
	tabs.idname = "dyn-tabs";

	auto p1 = std::make_unique<RectProbe<Id("p1")>>();
	p1->h = 6.0f;
	AnyWidget w1 = AnyWidget::own(std::move(p1));
	w1.idname = "page_a";
	tabs.add("Page A", std::move(w1));

	auto p2 = std::make_unique<RectProbe<Id("p2")>>();
	p2->h = 8.0f;
	AnyWidget w2 = AnyWidget::own(std::move(p2));
	w2.idname = "page_b";
	tabs.add("Page B", std::move(w2));

	EXPECT_EQ(tabs.size(), 2u);
	EXPECT_NE(tabs.findById("Page A"), nullptr);   // 按标题查
	EXPECT_NE(tabs.findById("page_b"), nullptr);   // 按 idname 查

	h.inFrame([&] { layout(tabs, Rect{0.0f, 0.0f, 200.0f, 80.0f}); });
	tabs.removeLast();
	EXPECT_EQ(tabs.size(), 1u);
}

TEST(Wg2Comm, AnyWidgetMovesOwnershipAndKeepsBehaviour) {
	auto p = std::make_unique<RectProbe<Id("x")>>();
	p->h = 5.0f;
	AnyWidget a = AnyWidget::own(std::move(p));
	EXPECT_TRUE(a.valid());
	EXPECT_FLOAT_EQ(a.hint(Size{10.0f, 0.0f}).h, 5.0f);

	AnyWidget b = std::move(a);
	EXPECT_FALSE(a.valid());
	EXPECT_TRUE(b.valid());
	EXPECT_FLOAT_EQ(b.hint(Size{10.0f, 0.0f}).h, 5.0f);

	AnyWidget empty;
	EXPECT_FALSE(empty.valid());
	EXPECT_FLOAT_EQ(empty.hint(Size{10.0f, 0.0f}).h, 0.0f);
}

TEST(Wg2Comm, RuntimeGridArrangesDynamicChildren) {
	Harness h;
	RuntimeGrid<Id("grid")> grid;
	grid.cols = 2;
	grid.spacing = 10.0f;
	grid.marginX = 0.0f;
	grid.marginY = 0.0f;

	Mk::wg2::Rect a{}, b{}, c{};
	auto add = [&](Mk::wg2::Rect* out, const char* idname) {
		auto p = std::make_unique<CaptureProbe>();
		p->out = out;
		AnyWidget w = AnyWidget::own(std::move(p));
		w.idname = idname;
		grid.add(std::move(w));
	};
	add(&a, "a");
	add(&b, "b");
	add(&c, "c");
	EXPECT_EQ(grid.size(), 3u);
	EXPECT_NE(grid.findById("c"), nullptr);

	h.inFrame([&] { layout(grid, Mk::wg2::Rect{0.0f, 0.0f, 110.0f, 100.0f}); });

	// 列宽 = (110 - 10) / 2 = 50；第二行 y = 行高 10 + 间距 10
	EXPECT_FLOAT_EQ(a.x, 0.0f);
	EXPECT_FLOAT_EQ(a.w, 50.0f);
	EXPECT_FLOAT_EQ(b.x, 60.0f);
	EXPECT_FLOAT_EQ(c.y, 20.0f);

	grid.removeLast();
	EXPECT_EQ(grid.size(), 2u);
}

TEST(Wg2Comm, DynamicContainersAggregateHint) {
	Harness h;
	auto make = [](const char* idname, float w, float hgt) {
		auto p = std::make_unique<RectProbe<Id("item")>>();
		p->w = w;
		p->h = hgt;
		AnyWidget a = AnyWidget::own(std::move(p));
		a.idname = idname;
		return a;
	};

	RuntimeTabs<Id("tabs")> tabs;
	tabs.add("Tab A", make("t1", 10.0f, 20.0f));
	tabs.add("Tab B", make("t2", 30.0f, 40.0f));

	RuntimeList<Id("list")> list;
	list.spacing = 8.0f;
	list.marginX = 0.0f;
	list.marginY = 0.0f;
	list.add(make("a", 12.0f, 24.0f));
	list.add(make("b", 40.0f, 50.0f));

	RuntimeGrid<Id("grid")> grid;
	grid.cols = 2;
	grid.spacing = 8.0f;
	grid.marginX = 0.0f;
	grid.marginY = 0.0f;
	grid.add(make("g1", 10.0f, 20.0f));
	grid.add(make("g2", 30.0f, 40.0f));
	grid.add(make("g3", 50.0f, 60.0f));

	h.inFrame([&] {
		const Size ts = tabs.hint(Size{100.0f, 0.0f});
		EXPECT_FLOAT_EQ(ts.w, 30.0f);       // 取子项最大值
		EXPECT_FLOAT_EQ(ts.h, 40.0f);

		const Size ls = list.hint(Size{100.0f, 0.0f});
		EXPECT_FLOAT_EQ(ls.w, 40.0f);
		EXPECT_FLOAT_EQ(ls.h, 82.0f);       // 24 + 8 + 50

		const Size gs = grid.hint(Size{100.0f, 0.0f});
		EXPECT_FLOAT_EQ(gs.w, 108.0f);      // 50*2 + 8
		EXPECT_FLOAT_EQ(gs.h, 108.0f);      // 40 + 8 + 60
	});
}

TEST(Wg2Comm, AnyWidgetMoveCarriesChrome) {
	Harness h;
	AnyWidget a = AnyWidget::own(std::make_unique<RectProbe<Id("move")>>());
	setVisible(a, false);

	AnyWidget b = std::move(a);
	EXPECT_FALSE(widgetChrome(b).visible);        // 状态随对象迁移（内嵌槽随对象 move）
}

// 方案 A 的核心收益：状态随控件对象生命周期；地址复用不会继承上一个对象的状态
TEST(Wg2Comm, EmbeddedChromeDoesNotLeakAcrossAddressReuse) {
	Harness h;
	{
		Label<Id("reuse")> first;
		first.text = "first";
		setVisible(first, false);
		setFixedSize(first, 10.0f, 10.0f);
		EXPECT_FALSE(widgetChrome(first).visible);
	}
	{
		Label<Id("reuse")> second;   // 栈地址大概率与 first 相同
		EXPECT_TRUE(widgetChrome(second).visible);       // 不继承旧状态
		EXPECT_LT(sizeOf(second).fixedW, 0.0f);
	}

	// 拷贝控件 = 连同配置一起复制（旧实现状态留在旧地址）
	Label<Id("copy")> a;
	a.text = "copy";
	setVisible(a, false);
	Label<Id("copy")> b = a;
	EXPECT_FALSE(widgetChrome(b).visible);
}

// 渲染期删除：旧实现在 draw 回调里 removeAt 会析构正在绘制的控件（UAF）。
// 修复后删除延迟到帧末，本帧剩余项照常绘制。
TEST(Wg2Comm, RuntimeListRemoveInsideDrawIsDeferred) {
	Harness h;
	RuntimeList<Id("list")> list;
	list.spacing = 0.0f;
	list.marginX = 0.0f;
	list.marginY = 0.0f;

	int draws = 0;
	for (int i = 0; i < 3; ++i) {
		auto w = std::make_unique<FnProbe<Id("row")>>();
		w->fn = [&list, &draws, i] {
			++draws;
			if (i == 0) list.removeAt(0);   // 第 0 项在绘制自己时删除自己
		};
		list.add(AnyWidget::own(std::move(w)));
	}

	h.inFrame([&] { layout(list, Rect{0.0f, 0.0f, 100.0f, 80.0f}); });
	EXPECT_EQ(draws, 3);        // 本帧 3 项都画到（删除被延迟）
	EXPECT_EQ(list.size(), 2u); // 逻辑上已移除

	// 延迟销毁的对象在帧末释放；下一帧不应崩溃、也不应重复删除
	h.inFrame([&] { layout(list, Rect{0.0f, 0.0f, 100.0f, 80.0f}); });
	EXPECT_EQ(draws, 5);
	EXPECT_EQ(list.size(), 2u);
}

TEST(Wg2Comm, RuntimeListClearInsideDrawIsDeferred) {
	Harness h;
	RuntimeList<Id("list")> list;
	list.spacing = 0.0f;
	list.marginX = 0.0f;
	list.marginY = 0.0f;

	auto w0 = std::make_unique<FnProbe<Id("clear")>>();
	w0->fn = [&list] { list.clear(); };
	list.add(AnyWidget::own(std::move(w0)));
	auto w1 = std::make_unique<RectProbe<Id("item")>>();
	list.add(AnyWidget::own(std::move(w1)));

	h.inFrame([&] { layout(list, Rect{0.0f, 0.0f, 100.0f, 80.0f}); });
	EXPECT_EQ(list.size(), 0u);   // 渲染期 clear 立即生效
	h.inFrame([&] { layout(list, Rect{0.0f, 0.0f, 100.0f, 80.0f}); });
	EXPECT_EQ(list.size(), 0u);

	list.add(AnyWidget::own(std::make_unique<RectProbe<Id("after")>>()));
	EXPECT_EQ(list.size(), 1u);   // clear 后仍可继续使用
}

TEST(Wg2Comm, RuntimeTabsRemoveInsideDrawIsDeferred) {
	Harness h;
	RuntimeTabs<Id("tabs")> tabs;
	tabs.idname = "dyn-tabs-uaf";

	auto w0 = std::make_unique<FnProbe<Id("close")>>();
	w0->fn = [&tabs] { tabs.removeAt(0); };   // 当前页签内容里关闭自己
	AnyWidget a = AnyWidget::own(std::move(w0));
	a.idname = "t0";
	tabs.add("Tab 0", std::move(a));
	tabs.add("Tab 1", AnyWidget::own(std::make_unique<RectProbe<Id("p1")>>()));

	h.inFrame([&] { layout(tabs, Rect{0.0f, 0.0f, 200.0f, 80.0f}); });
	EXPECT_EQ(tabs.size(), 1u);
	h.inFrame([&] { layout(tabs, Rect{0.0f, 0.0f, 200.0f, 80.0f}); });
	EXPECT_EQ(tabs.size(), 1u);
}

TEST(Wg2Comm, RuntimeGridRemoveInsideDrawIsDeferred) {
	Harness h;
	RuntimeGrid<Id("grid")> grid;
	grid.cols = 2;
	grid.spacing = 0.0f;
	grid.marginX = 0.0f;
	grid.marginY = 0.0f;

	auto w0 = std::make_unique<FnProbe<Id("row")>>();
	w0->fn = [&grid] { grid.removeAt(0); };
	grid.add(AnyWidget::own(std::move(w0)));
	grid.add(AnyWidget::own(std::make_unique<RectProbe<Id("p2")>>()));

	h.inFrame([&] { layout(grid, Rect{0.0f, 0.0f, 100.0f, 80.0f}); });
	EXPECT_EQ(grid.size(), 1u);
	h.inFrame([&] { layout(grid, Rect{0.0f, 0.0f, 100.0f, 80.0f}); });
	EXPECT_EQ(grid.size(), 1u);
}
TEST(Wg2Comm, RuntimeVisitSkipsRemovedSiblingsAndDefersDestruction) {
	RuntimeList<"visiting"> list;
	auto a = std::make_unique<RectProbe<"a">>();
	auto b = std::make_unique<RectProbe<"b">>();
	auto c = std::make_unique<RectProbe<"c">>();
	auto* first = a.get();
	auto* last = c.get();
	list.add(AnyWidget::own(std::move(a)));
	list.add(AnyWidget::own(std::move(b)));
	list.add(AnyWidget::own(std::move(c)));
	Mk::wg2::detail::TreeBinding tree;
	BorrowedWidget::of(list).bindFn(&list, nullptr, tree);
	int visits{};
	nodeOf(list).visitChildren([&](Mk::NodeView current) {
		if (++visits == 1) {
			list.removeAt(0);
			list.removeAt(1);
			EXPECT_EQ(current.address(), first);
			list.add(AnyWidget::own(std::make_unique<RectProbe<"d">>()));
		} else EXPECT_EQ(current.address(), last);
	});
	EXPECT_EQ(visits, 2);
	EXPECT_EQ(list.size(), 2u);
	tree.reset();
}

TEST(Wg2Comm, RuntimeClearThenAddSurvivesNextNestedFrame) {
	Harness h;
	RuntimeList<"outer"> outer;
	auto inner = std::make_unique<RuntimeList<"nested">>();
	auto* target = inner.get();
	int draws{};
	auto first = std::make_unique<FnProbe<"first">>();
	first->fn = [&] {
		target->clear();
		auto replacement = std::make_unique<FnProbe<"replacement">>();
		replacement->fn = [&] { ++draws; };
		target->add(AnyWidget::own(std::move(replacement)));
	};
	inner->add(AnyWidget::own(std::move(first)));
	outer.add(AnyWidget::own(std::move(inner)));
	h.layoutFrame(outer, {0, 0, 240, 120});
	EXPECT_EQ(draws, 0);
	h.layoutFrame(outer, {0, 0, 240, 120});
	EXPECT_EQ(draws, 1);
	h.layoutFrame(outer, {0, 0, 240, 120});
	EXPECT_EQ(draws, 2);
}

TEST(Wg2Comm, RuntimeContainersSkipHiddenSlotsAndKeepLookup) {
	Harness h;
	RuntimeList<"list"> list;
	RuntimeGrid<"grid"> grid;
	grid.cols = 2;
	auto check = [&](auto& container, bool vertical) {
		container.spacing = 6;
		container.marginX = container.marginY = 0;
		bool shown{};
		int pulls{};
		RectProbe<"row">* last{};
		for (int i = 0; i < 3; ++i) {
			auto item = std::make_unique<RectProbe<"row">>();
			last = item.get();
			item->h = i == 1 ? 80.f : 10.f;
			if (i == 1) setVisibleFn(*item, [&] { ++pulls; return shown; });
			auto owned = AnyWidget::own(std::move(item));
			owned.idname = std::to_string(i);
			container.add(std::move(owned));
		}
		h.inFrame([&] {
			detail::LayoutScope scope;
			EXPECT_FLOAT_EQ(container.hint({106, 0}).h, vertical ? 26 : 10);
			layout(container, {0, 0, 106, 120});
			EXPECT_FLOAT_EQ(last->last.x, vertical ? 0 : 56);
			EXPECT_FLOAT_EQ(last->last.y, vertical ? 16 : 0);
			EXPECT_EQ(pulls, 1);
		});
		EXPECT_EQ(container.size(), 3u);
		ASSERT_NE(container.findById("1"), nullptr);
		shown = true;
		h.layoutFrame(container, {0, 0, 106, 120});
		EXPECT_FLOAT_EQ(last->last.y, vertical ? 102 : 86);
		EXPECT_EQ(pulls, 2);
		container.clear();
	};
	check(list, true);
	check(grid, false);
}

TEST(Wg2Comm, RuntimeListRemovalPreservesAllocatedRowsUntilNextLayout) {
	Harness h;
	RuntimeList<"list"> list;
	list.marginX = list.marginY = 0;
	list.spacing = 5;
	bool removed = false;
	auto first = std::make_unique<FnProbe<"first">>();
	first->fn = [&] { if (!std::exchange(removed, true)) list.removeAt(1); };
	list.add(AnyWidget::own(std::move(first)));
	auto middle = std::make_unique<RectProbe<"middle">>();
	middle->h = 20;
	list.add(AnyWidget::own(std::move(middle)));
	auto last = std::make_unique<RectProbe<"last">>();
	auto* row = last.get();
	row->h = 10;
	list.add(AnyWidget::own(std::move(last)));
	h.layoutFrame(list, {0, 0, 100, 80});
	EXPECT_FLOAT_EQ(row->last.y, 30);
	list.compact();
	h.layoutFrame(list, {0, 0, 100, 80});
	EXPECT_FLOAT_EQ(row->last.y, 5);
}

TEST(Wg2Comm, RuntimeGridRemovalPreservesAllocatedCellsUntilNextLayout) {
	Harness h;
	RuntimeGrid<"grid"> grid;
	grid.cols = 2;
	grid.marginX = grid.marginY = grid.spacing = 0;
	auto first = std::make_unique<FnProbe<"first">>();
	first->fn = [&] { grid.removeAt(1); };
	grid.add(AnyWidget::own(std::move(first)));
	grid.add(AnyWidget::own(std::make_unique<RectProbe<"removed">>()));
	auto last = std::make_unique<RectProbe<"last">>();
	auto* cell = last.get();
	cell->h = 20;
	grid.add(AnyWidget::own(std::move(last)));
	h.layoutFrame(grid, {0, 0, 100, 80});
	EXPECT_FLOAT_EQ(cell->last.x, 0);
	EXPECT_FLOAT_EQ(cell->last.h, 20);
	h.layoutFrame(grid, {0, 0, 100, 80});
	EXPECT_FLOAT_EQ(cell->last.x, 50);
}

TEST(Wg2Comm, RuntimeTabsUseTheMountedChildForVisibility) {
	Harness h;
	RuntimeTabs<"tabs"> tabs;
	auto child = std::make_unique<RectProbe<"tab">>();
	auto* page = child.get();
	page->h = 70;
	auto owned = AnyWidget::own(std::move(child));
	owned.idname = "tab";
	tabs.add("first", std::move(owned));
	auto* item = tabs.findById("tab");
	ASSERT_NE(item, nullptr);
	EXPECT_EQ(&widgetChrome(*item), &widgetChrome(*page));
	setVisible(*item, false);
	h.inFrame([&] {
		EXPECT_FLOAT_EQ(tabs.hint({240, 150}).h, 0);
		layout(tabs, {0, 0, 240, 150});
	});
	EXPECT_EQ(page->drawCount, 0);
	setVisible(*item, true);
	h.layoutFrame(tabs, {0, 0, 240, 150});
	EXPECT_EQ(page->drawCount, 1);
}

TEST(Wg2Comm, AnyWidgetRejectsMovingOrOverwritingAnIndexedChild) {
	RuntimeList<"host"> list;
	auto item = AnyWidget::own(std::make_unique<RectProbe<"row">>());
	item.idname = "row";
	list.add(std::move(item));
	detail::TreeBinding binding;
	BorrowedWidget::of(list).bindFn(&list, nullptr, binding);
	auto* mounted = list.findById("row");
	ASSERT_NE(mounted, nullptr);
	const auto id = mounted->nodeId();
	ASSERT_TRUE(id);
	auto replacement = AnyWidget::own(std::make_unique<RectProbe<"other">>());
	EXPECT_THROW(AnyWidget{std::move(*mounted)}, std::logic_error);
	EXPECT_THROW(*mounted = std::move(replacement), std::logic_error);
	EXPECT_TRUE(replacement.valid());
	EXPECT_EQ(mounted->nodeId(), id);
	EXPECT_EQ(list.findById("row"), mounted);
	binding.reset();
	EXPECT_FALSE(mounted->nodeId());
	*mounted = std::move(replacement);
	EXPECT_TRUE(mounted->valid());
	EXPECT_FALSE(replacement.valid());
}
