module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 第二层 · 嵌套组合与带内边距容器（SubWindow / TabBar / Collapsing / Tree / Offset / Indent）

using namespace Mk::wg2;
using wg2test::Harness;
using wg2test::RectProbe;

TEST(Wg2Layout, NestedContainersComposeWithoutOverflow) {
	Harness h;
	VBox<Id("root"),
		RectProbe<Id("head")>,
		HBox<Id("row"), RectProbe<Id("left")>, RectProbe<Id("right")>>,
		RectProbe<Id("tail")>>
		root;
	root.marginX = 0.0f;
	root.marginY = 0.0f;
	root.spacing = 0.0f;
	root.at<Id("head")>().h = 10.0f;
	root.at<Id("row")>().marginX = 0.0f;
	root.at<Id("row")>().marginY = 0.0f;
	root.at<Id("row")>().spacing = 0.0f;
	root.at<Id("row"), Id("left")>().w = 50.0f;
	root.at<Id("row"), Id("left")>().h = 20.0f;
	root.at<Id("row"), Id("right")>().w = 50.0f;
	root.at<Id("row"), Id("right")>().h = 20.0f;
	root.at<Id("tail")>().h = 10.0f;

	auto& left = root.at<Id("row"), Id("left")>();
	auto& right = root.at<Id("row"), Id("right")>();

	h.inFrame([&] {
		layout(root, Rect{0.0f, 0.0f, 100.0f, 40.0f});
		EXPECT_FLOAT_EQ(root.at<Id("head")>().last.y, 0.0f);
		EXPECT_FLOAT_EQ(left.last.y, 10.0f);        // HBox 行整体落在 head 之后
		EXPECT_FLOAT_EQ(right.last.x, 50.0f);
		EXPECT_FLOAT_EQ(root.at<Id("tail")>().last.y, 30.0f);
		EXPECT_FLOAT_EQ(root.at<Id("tail")>().last.y + root.at<Id("tail")>().last.h, 40.0f);
	});
}

TEST(Wg2Layout, SubWindowPadsItsChild) {
	Harness h;
	SubWindow<Id("sub"), RectProbe<Id("inner")>> sub;
	sub.idname = "sub-win";
	sub.at<"inner">().h = 10.f;
	sub.height = 60.0f;
	sub.border = true;

	h.inFrame([&] {
		EXPECT_FLOAT_EQ(sub.hint(Size{200.0f, 0.0f}).h, 60.0f);
		layout(sub, Rect{10.0f, 20.0f, 200.0f, 60.0f});
		// 子项坐标是「子窗口内容坐标」：原点 = 子窗口左上角（不是父窗口绝对坐标）
		const Rect& inner = sub.at<Id("inner")>().last;
		const float pad = Mk::wg2::backend::Style().windowPadding.x;
		EXPECT_NEAR(inner.x, pad, 1.0f);
		EXPECT_NEAR(inner.w, 200.0f - pad * 2.0f, 2.0f);
	});
}

TEST(Wg2Layout, TabBarReservesRowAndTabContentBelowIt) {
	Harness h;
	TabBar<Id("tabs"),
		Tab<Id("t1"), RectProbe<Id("c1")>>,
		Tab<Id("t2"), RectProbe<Id("c2")>>
	> tabs;
	tabs.idname = "tabs-bar";
	tabs.at<Id("t1")>().title = "One";
	tabs.at<Id("t1"), Id("c1")>().h = 10.0f;
	tabs.at<Id("t2")>().title = "Two";
	tabs.at<Id("t2"), Id("c2")>().h = 10.0f;

	auto& tab1Content = tabs.at<Id("t1"), Id("c1")>();

	h.inFrame([&] {
		const Size s = tabs.hint(Size{200.0f, 0.0f});
		// 高度包含页签条那一行（回归：漏算会让后续控件压到页签内容上）
		EXPECT_GE(s.h, Mk::wg2::backend::GetFrameHeight() + 10.0f);
		layout(tabs, Rect{0.0f, 0.0f, 200.0f, 80.0f});
		const Rect& c1 = tab1Content.last;
		EXPECT_GE(c1.y, Mk::wg2::backend::GetFrameHeight() - 1.0f);   // 内容在页签条下方
		EXPECT_LE(c1.y + c1.h, 80.0f + 1.0f);
		// 内容宽 = 控件矩形宽（不是窗口可用宽）：旧实现取窗口工作区右缘，放进窄容器会跨列
		EXPECT_FLOAT_EQ(c1.x, 0.0f);
		EXPECT_FLOAT_EQ(c1.w, 200.0f);
	});
}

TEST(Wg2Layout, CollapsingAndTreeIndentTheirChildren) {
	Harness h;
	Collapsing<Id("coll"), RectProbe<Id("cp")>> coll;
	coll.title = "Group";
	coll.defaultOpen = true;
	coll.at<Id("cp")>().h = 10.0f;

	Tree<Id("tree"), RectProbe<Id("tp")>> tree;
	tree.title = "Node";
	tree.defaultOpen = true;
	tree.at<Id("tp")>().h = 10.0f;
	tree.at<"tp">().w = 30.f;

	h.inFrame([&] {
		EXPECT_GT(coll.hint(Size{200.0f, 0.0f}).h, 10.0f);   // 含表头
		EXPECT_GT(tree.hint(Size{200.0f, 0.0f}).h, 10.0f);
		layout(coll, Rect{0.0f, 0.0f, 200.0f, 60.0f});
		layout(tree, Rect{0.0f, 80.0f, 200.0f, 60.0f});
		EXPECT_GE(coll.at<Id("cp")>().last.y, Mk::wg2::backend::GetFrameHeight() - 1.0f);
		EXPECT_GE(tree.at<Id("tp")>().last.y, 80.0f + Mk::wg2::backend::GetFrameHeight() - 1.0f);
	});
}

TEST(Wg2Layout, OffsetShiftsByEmAndIndentShiftsByPixels) {
	Harness h;
	Offset<Id("off"), RectProbe<Id("op")>> off;
	off.dxEm = 1.0f;
	off.dyEm = 0.5f;

	Indent<Id("ind"), RectProbe<Id("ip")>> ind;
	ind.amount = 16.0f;

	h.inFrame([&] {
		const float em = Mk::wg2::backend::GetFontSize();
		layout(off, Rect{0.0f, 0.0f, 200.0f, 40.0f});
		EXPECT_FLOAT_EQ(off.at<Id("op")>().last.x, em);
		EXPECT_FLOAT_EQ(off.at<Id("op")>().last.y, em * 0.5f);

		layout(ind, Rect{10.0f, 50.0f, 200.0f, 40.0f});
		EXPECT_FLOAT_EQ(ind.at<Id("ip")>().last.x, 26.0f);
	});
}

TEST(Wg2Layout, TabHintSumsVerticallyStackedChildren) {
	Harness h;
	Tab<Id("stack-tab"), Label<Id("line1")>, Label<Id("line2")>> tab;
	auto& line1 = tab.at<Id("line1")>();
	auto& line2 = tab.at<Id("line2")>();
	line1.text = "first";
	line2.text = "second";

	h.inFrame([&] {
		const Size row1 = line1.hint(Size{200.0f, 0.0f});
		const Size row2 = line2.hint(Size{200.0f, 0.0f});
		const Size s = tab.hint(Size{200.0f, 0.0f});
		// Tab 内容纵向堆叠（draw 里 y += s.h）：高度必须求和（旧实现取 max，只报一行高）
		EXPECT_GE(s.h, row1.h + row2.h - 0.5f);
		EXPECT_LE(s.h, row1.h + row2.h + 0.5f);   // 与 draw 严格一致：不额外加间距
		EXPECT_FLOAT_EQ(s.w, std::max(row1.w, row2.w));
	});
}

TEST(Wg2Layout, CollapsingAndTreeHintsFollowOpenState) {
	Harness h;
	Collapsing<Id("coll"), RectProbe<Id("cp")>> coll;
	coll.title = "Group";
	coll.defaultOpen = true;
	coll.at<Id("cp")>().h = 10.0f;
	Tree<Id("tree"), RectProbe<Id("tp")>> tree;
	tree.title = "Node";
	tree.defaultOpen = true;
	tree.at<Id("tp")>().h = 10.0f;
	h.inFrame([&] {
		// 表头高度依赖当前字体（帧外无当前字体，GetFrameHeight 只有 padding），必须在帧内算
		const float header = Mk::wg2::backend::GetFrameHeight() + Mk::wg2::backend::Style().itemSpacing.y;
		layout(coll, Rect{0.0f, 0.0f, 200.0f, 80.0f});
		layout(tree, Rect{0.0f, 100.0f, 200.0f, 80.0f});
		EXPECT_NEAR(coll.hint(Size{200.0f, 0.0f}).h, header + 10.0f, 0.5f);   // 展开：表头 + 内容
		EXPECT_NEAR(tree.hint(Size{200.0f, 0.0f}).h, header + 10.0f, 0.5f);
	});

	h.inFrame([&] {
		const float header = Mk::wg2::backend::GetFrameHeight() + Mk::wg2::backend::Style().itemSpacing.y;
		Mk::wg2::backend::SetNextItemOpen(false);   // 收起（状态由原生树节点保存）
		layout(coll, Rect{0.0f, 0.0f, 200.0f, 80.0f});
		Mk::wg2::backend::SetNextItemOpen(false);
		layout(tree, Rect{0.0f, 100.0f, 200.0f, 80.0f});
		EXPECT_NEAR(coll.hint(Size{200.0f, 0.0f}).h, header, 0.5f);   // 收起后只含表头行
		EXPECT_NEAR(tree.hint(Size{200.0f, 0.0f}).h, header, 0.5f);
	});
}

// 回归：TabBar 放进比窗口窄的列（侧边导航右侧的内容列）时，内容必须留在本列内。
// 旧实现用原生页签栏：栏右缘取窗口工作区右缘（WorkRect.Max.x），与页面布局不同坐标空间，
// 内容会跨到侧边导航列上 / 右侧被裁（显示不全）。
TEST(Wg2Layout, TabBarContentStaysInItsColumnNextToSideNav) {
	Harness h;
	HBox<Id("row"),
		RectProbe<Id("nav")>,
		TabBar<Id("col-tabs"),
			Tab<Id("col-t1"), RectProbe<Id("col-c1")>>,
			Tab<Id("col-t2"), RectProbe<Id("col-c2")>>>
	> row;
	setSizeOverrides(row.at<Id("nav")>(), {.fixedW = 150.0f});   // 侧边导航固定宽
	row.at<Id("col-tabs"), Id("col-t1")>().title = "One";
	row.at<Id("col-tabs"), Id("col-t1"), Id("col-c1")>().h = 10.0f;
	row.at<Id("col-tabs"), Id("col-t2")>().title = "Two";
	row.at<Id("col-tabs"), Id("col-t2"), Id("col-c2")>().h = 10.0f;

	h.inFrame([&] {
		layout(row, Rect{0.0f, 0.0f, 500.0f, 120.0f});   // 窗口 800 宽，TabBar 只占剩下的一列
		const Rect& nav = row.at<Id("nav")>().last;
		const Rect& c1 = row.at<Id("col-tabs"), Id("col-t1"), Id("col-c1")>().last;
		EXPECT_NEAR(nav.w, 150.0f, 0.5f);
		EXPECT_GE(c1.x, nav.w);                  // 不压到导航列上
		EXPECT_LE(c1.x + c1.w, 500.0f);          // 不超出整行
		EXPECT_LT(c1.w, 500.0f - 150.0f);        // 只有一列宽，不是整窗宽
		EXPECT_GE(c1.y, Mk::wg2::backend::GetFrameHeight() - 1.0f);   // 内容在页签条下方
	});
}

// avail.h 有值时，TabBar 把它扣掉条与间距后下传内容：填满型内容（ChildRegion 等）不会量成 0 高
TEST(Wg2Layout, TabBarContentHeightForwardsAvailToFillWidgets) {
	Harness h;
	TabBar<Id("fill-tabs"), Tab<Id("fill-page"), ChildRegion<Id("fill-region")>>> tabs;
	tabs.at<Id("fill-page")>().title = "Fill";

	h.inFrame([&] {
		const float bar = Mk::wg2::backend::GetFrameHeight();
		const float gap = Mk::wg2::backend::Style().itemSpacing.y;
		const Size s = tabs.hint(Size{200.0f, 120.0f});
		EXPECT_NEAR(s.h, 120.0f, 0.5f);      // 填满：总量恰好等于可用高
		EXPECT_NEAR(s.w, 200.0f, 0.5f);
		const Size natural = tabs.hint(Size{200.0f, 0.0f});
		EXPECT_NEAR(natural.h, bar + gap, 0.5f);   // 无可用高：只剩页签条（VBox 纵向量高就是这样）
		layout(tabs, Rect{0.0f, 0.0f, 200.0f, 120.0f});
	});
}

TEST(Wg2Layout, SubWindowUsesPerAxisPaddingAndRemainingHeight) {
	Harness h;
	SubWindow<"sub", RectProbe<"first">, RectProbe<"hidden">, ChildRegion<"fill">> sub;
	sub.at<"first">().h = 15;
	sub.at<"hidden">().h = 60;
	setVisibleFn(sub.at<"hidden">(), [] { return false; });
	sub.padding = Vec2{9, -1};
	sub.spacing = 5;
	sub.border = false;
	Vec2 inner{};
	sub.at<"fill">().padding = Vec2{-1, 4};
	sub.at<"fill">().body = [&](const Vec2& origin) { inner = origin; };
	h.inFrame([&] {
		const Vec2 theme = backend::Style().windowPadding;
		EXPECT_FLOAT_EQ(sub.hint({200, 120}).h, 120);
		layout(sub, {0, 0, 200, 120});
		const auto& first = sub.at<"first">().last;
		EXPECT_NEAR(first.x, 9, 1);
		EXPECT_NEAR(first.y, theme.y, 1);
		EXPECT_NEAR(first.w, 182, 1);
		EXPECT_NEAR(inner.x, theme.x, 1);
		EXPECT_NEAR(inner.y, 4, 1);
		EXPECT_EQ(backend::Style().windowPadding, theme);
	});
}

TEST(Wg2Layout, TreeReservesHeaderAndSkipsHiddenChildren) {
	Harness h;
	Tree<"tree", RectProbe<"off">, ChildRegion<"fill">> tree;
	tree.lastOpen = true;
	tree.at<"off">().h = 50;
	setVisibleFn(tree.at<"off">(), [] { return false; });
	h.inFrame([&] { EXPECT_FLOAT_EQ(tree.hint({200, 120}).h, 120); });
}
