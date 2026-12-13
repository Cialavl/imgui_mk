module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

// 框架层导航/页面宿主：不依赖后端上下文的那部分逻辑

using namespace Mk::wg2;

namespace {

using Nav = NavTree<Id("nav")>;
using Host = PageHost<Id("host")>;

} // namespace

TEST(Wg2Nav, NavTreeGroupsOwnTheirPages) {
	Nav nav;
	nav.addGroup("分组 A");
	nav.addPage("页 1");
	nav.addPage("页 2");
	nav.addGroup("分组 B");   // 结束上一个顶层分组
	nav.addPage("页 3");

	ASSERT_EQ(nav.roots.size(), std::size_t{2});
	EXPECT_TRUE(nav.roots[0].group);
	EXPECT_EQ(nav.roots[0].children.size(), std::size_t{2});
	EXPECT_EQ(nav.roots[1].children.size(), std::size_t{1});
	EXPECT_EQ(nav.pageCount(), 3);
	EXPECT_STREQ(nav.pageTitle(0), "页 1");
	EXPECT_STREQ(nav.pageTitle(2), "页 3");
	EXPECT_STREQ(nav.pageTitle(3), "");       // 越界返回空串
}

TEST(Wg2Nav, NavTreeNestsSubGroupsInDfsOrder) {
	Nav nav;
	nav.addGroup("A");
	nav.addPage("a1");
	nav.beginGroup("A-1");
	nav.addPage("a1x");
	nav.endGroup();
	nav.addPage("a2");
	nav.addGroup("B");
	nav.addPage("b1");

	ASSERT_EQ(nav.roots[0].children.size(), std::size_t{3});
	EXPECT_TRUE(nav.roots[0].children[1].group);
	EXPECT_EQ(nav.pageCount(), 4);
	EXPECT_STREQ(nav.pageTitle(0), "a1");
	EXPECT_STREQ(nav.pageTitle(1), "a1x");     // 叶子按 DFS 顺序编号
	EXPECT_STREQ(nav.pageTitle(2), "a2");
	EXPECT_STREQ(nav.pageTitle(3), "b1");
}

TEST(Wg2Nav, NavTreeCollapsedGroupHidesRowsButKeepsPageIndex) {
	Nav nav;
	nav.addGroup("A");
	nav.addPage("a1");
	nav.addPage("a2");
	nav.addGroup("B");
	nav.addPage("b1");

	EXPECT_EQ(nav.visibleRows(), 5);   // 2 个分组 + 3 页
	nav.setExpanded(0, false);
	EXPECT_EQ(nav.visibleRows(), 3);   // 收起 A：A、B、b1
	EXPECT_EQ(nav.pageCount(), 3);     // 页序号不变（收起只影响显示）
	EXPECT_STREQ(nav.pageTitle(2), "b1");
}

TEST(Wg2Nav, PageHostTracksRegisteredPages) {
	Host host;
	EXPECT_EQ(host.pageCount(), 0);
	host.addPage([](const Rect&) {});
	host.addPage([](const Rect&) {});
	EXPECT_EQ(host.pageCount(), 2);
}

TEST(Wg2Nav, PageBookRegistersPages) {
	PageBook<Id("book")> book;
	book.addGroup("分组 A");
	book.addPage("页 1", [](const Rect&) {});
	book.addPage("页 2", [](const Rect&) {});
	EXPECT_EQ(book.pageCount(), 2);
	ASSERT_EQ(book.nav().roots.size(), std::size_t{1});
	EXPECT_EQ(book.nav().roots[0].children.size(), std::size_t{2});   // 1 个分组下 2 页
	EXPECT_EQ(book.current, 0);

	// 组合即布局：HBox 切片，导航固定 em 宽度、宿主 stretch 吃掉剩余
	EXPECT_FLOAT_EQ(sizeOf(book.nav()).fixedWEm, PageBook<Id("book")>::kNavWidthEm);
	EXPECT_FLOAT_EQ(widgetChrome(book.host()).stretch, 1.0f);
}

TEST(Wg2Nav, PageBookCurrentTitleFollowsSelection) {
	PageBook<Id("book2")> book;
	book.addGroup("分组 A");
	book.addPage("第一页", [](const Rect&) {});
	book.addPage("第二页", [](const Rect&) {});
	EXPECT_STREQ(book.currentTitle(), "第一页");
	book.current = 1;
	EXPECT_STREQ(book.currentTitle(), "第二页");
	book.current = 99;                 // 越界返回空串，不越界读
	EXPECT_STREQ(book.currentTitle(), "");
}

TEST(Wg2Nav, PageBookSelectClampsToRange) {
	PageBook<Id("book3")> book;
	book.addPage("A", [](const Rect&) {});
	book.addPage("B", [](const Rect&) {});

	book.select(1);
	EXPECT_EQ(book.current, 1);
	book.select(99);           // 越界夹到最后一页
	EXPECT_EQ(book.current, 1);
	book.select(-5);           // 负数夹到第一页
	EXPECT_EQ(book.current, 0);
}

// ============ 绘制路径（需要后端上下文，走夹具）============

TEST(Wg2Nav, DrawRendersWithoutCrashAndHeightMatchesVisibleRows) {
	wg2test::Harness h;
	NavTree<Id("nav")> nav;
	nav.addGroup("分组 A");
	nav.addPage("页 1");
	nav.addPage("页 2");

	h.inFrame([&] { Mk::wg2::layout(nav, Rect{0.0f, 0.0f, 300.0f, 200.0f}); });

	// 统一行高：1 个分组 + 2 页（组与页同高，WinUI NavigationView 风格）
	EXPECT_FLOAT_EQ(nav.hint(Size{300.0f, 0.0f}).h, Mk::wg2::backend::GetFrameHeight() * 3.0f);

	nav.setExpanded(0, false);   // 收起后高度跟着可见行数走
	EXPECT_FLOAT_EQ(nav.hint(Size{300.0f, 0.0f}).h, Mk::wg2::backend::GetFrameHeight());

	h.inFrame([&] { Mk::wg2::layout(nav, Rect{0.0f, 0.0f, 300.0f, 200.0f}); });   // 收起状态绘制不发散
}

TEST(Wg2Nav, PageBookDrawsCurrentPageOnly) {
	wg2test::Harness h;
	PageBook<Id("book")> book;
	int first = 0, second = 0;
	book.addGroup("分组 A");
	book.addPage("页 1", [&](const Rect&) { ++first; });
	book.addPage("页 2", [&](const Rect&) { ++second; });

	h.inFrame([&] { Mk::wg2::layout(book, Rect{0.0f, 0.0f, 600.0f, 300.0f}); });
	EXPECT_EQ(first, 1);
	EXPECT_EQ(second, 0);

	book.current = 1;                                   // 切到第二页
	h.inFrame([&] { Mk::wg2::layout(book, Rect{0.0f, 0.0f, 600.0f, 300.0f}); });
	EXPECT_EQ(first, 1);
	EXPECT_EQ(second, 1);
	EXPECT_EQ(book.nav().selected, 1);                  // 页簿每帧下发给导航
	EXPECT_EQ(book.host().page, 1);                     // 页簿每帧下发给宿主
}


TEST(Wg2Nav, ChildRegionDrawsBody) {
	wg2test::Harness h;
	ChildRegion<Id("region")> region;
	region.border = true;
	region.padding = Mk::wg2::Vec2(0.0f, 0.0f);
	int calls = 0;
	region.body = [&](const Mk::wg2::Vec2&) { ++calls; };

	h.inFrame([&] { Mk::wg2::layout(region, Rect{0.0f, 0.0f, 120.0f, 60.0f}); });
	EXPECT_EQ(calls, 1);
}
TEST(Wg2Nav, IndexFollowsStructuralEditsAndCopiedTrees) {
	NavTree<"many"> tree;
	tree.addGroup("A");
	for (int i = 0; i < 1000; ++i) tree.addPage(std::to_string(i));
	tree.addGroup("B");
	tree.addPage("later");
	EXPECT_EQ(tree.visibleRows(), 1003);
	auto copy = tree;
	tree.setExpanded(0, false);
	EXPECT_EQ(tree.visibleRows(), 3);
	EXPECT_EQ(copy.visibleRows(), 1003);
	EXPECT_STREQ(tree.pageTitle(1000), "later");
	auto nodes = tree.roots.get();
	nodes[1].children[0].label = "renamed";
	tree.roots = std::move(nodes);
	EXPECT_STREQ(tree.pageTitle(1000), "renamed");
	EXPECT_STREQ(copy.pageTitle(1000), "later");
	tree.clear();
	EXPECT_EQ(tree.visibleRows(), 0);
}

TEST(Wg2Nav, PageBookRemovalKeepsNestedGroupAndActivePageIdentity) {
	wg2test::Harness h;
	PageBook<"edit"> book;
	std::vector<std::uint64_t> ids;
	auto frame = [&] { h.layoutFrame(book, {0, 0, 640, 320}); };
	book.addPage("root", [](const Rect&) {});
	book.beginGroup("group");
	book.addPage("A", [](const Rect&) {});
	book.beginGroup("nested");
	book.addPage("B", [&](const Rect&) { ids.push_back(backend::GetID("input")); });
	book.select(2);
	frame();
	EXPECT_FALSE(book.removePage(-1));
	EXPECT_FALSE(book.removePage(3));
	EXPECT_TRUE(book.removePage(0));
	EXPECT_STREQ(book.currentTitle(), "B");
	book.addPage("C", [](const Rect&) {});
	ASSERT_EQ(book.nav().roots.size(), 1u);
	ASSERT_EQ(book.nav().roots[0].children.size(), 2u);
	EXPECT_EQ(book.nav().roots[0].children[1].children.size(), 2u);
	frame();
	ASSERT_EQ(ids.size(), 2u);
	EXPECT_EQ(ids[0], ids[1]);
	EXPECT_TRUE(book.removePage(1));
	EXPECT_STREQ(book.currentTitle(), "C");
	EXPECT_EQ(book.host().page, 1);
	EXPECT_EQ(book.nav().selected, 1);
	EXPECT_TRUE(book.removePage(1));
	EXPECT_STREQ(book.currentTitle(), "A");
	book.clearPages();
	EXPECT_EQ(book.pageCount(), 0);
	EXPECT_EQ(book.nav().visibleRows(), 0);
	EXPECT_EQ(book.current, 0);
	frame();
}

TEST(Wg2Nav, PageBookDefersDestructionUntilSelfRemovalReturns) {
	wg2test::Harness h;
	PageBook<"self"> book;
	auto owner = std::make_shared<int>(5);
	std::weak_ptr<int> weak = owner;
	std::string calls;
	book.addPage("old", [&, held = std::move(owner)](const Rect&) {
		calls += 'A';
		EXPECT_TRUE(book.removePage(0));
		EXPECT_FALSE(weak.expired());
		book.addPage("replacement", [&](const Rect&) { calls += 'C'; });
		book.select(1);
		EXPECT_EQ(*held, 5);
	});
	book.addPage("other", [&](const Rect&) { calls += 'B'; });
	auto frame = [&] { h.layoutFrame(book, {0, 0, 640, 320}); };
	frame();
	EXPECT_EQ(calls, "A");
	EXPECT_TRUE(weak.expired());
	EXPECT_STREQ(book.currentTitle(), "replacement");
	frame();
	EXPECT_EQ(calls, "AC");
}

TEST(Wg2Nav, PageBookSelectionFromCallbackAndMutablePageSurviveFrames) {
	wg2test::Harness h;
	PageBook<"select"> book;
	std::string calls;
	book.addPage("first", [&](const Rect&) { calls += 'A'; book.current = 1; });
	book.addPage("second", [&, n = 0](const Rect&) mutable {
		calls += std::to_string(++n);
		if (n == 2) book.clearPages();
	});
	for (int i = 0; i < 4; ++i) h.layoutFrame(book, {0, 0, 640, 320});
	EXPECT_EQ(calls, "A12");
	EXPECT_EQ(book.nav().pageCount(), 0);
	EXPECT_EQ(book.pageCount(), 0);
}

TEST(Wg2Nav, FailedPageRegistrationDoesNotLeaveOrphanTitle) {
	struct ThrowOnCopy {
		ThrowOnCopy() = default;
		ThrowOnCopy(const ThrowOnCopy&) { throw std::runtime_error("copy"); }
		void operator()(const Rect&) const {}
	} render;
	PageBook<"rollback"> book;
	book.addPage("kept", [](const Rect&) {});
	EXPECT_THROW(book.addPage("failed", render), std::runtime_error);
	EXPECT_EQ(book.pageCount(), 1);
	EXPECT_EQ(book.nav().pageCount(), 1);
	EXPECT_STREQ(book.currentTitle(), "kept");
}

namespace {
struct StagePage {
	using FrameworkPage = void;
	std::string* trace{};
	char tag{};
	bool fail{};
	Label<"leaf"> root;
	void assemblePage() {
		*trace += tag;
		if (fail) throw std::runtime_error("assembly");
	}
	void releasePage() noexcept { *trace += char(tag - 'A' + 'a'); }
};
struct StageRoot {
	StagePage first, second;
	ChromeSlot chromeSlot{};
	template<class F> void visitChildren(F fn) { fn(first); fn(second); }
	Size hint(const Size&) const { return {}; }
	Policy policy() const { return {}; }
	void draw(const Rect&) {}
};
}

TEST(Wg2Nav, FailedPageAssemblyReleasesOnlyCompletedPages) {
	std::string trace;
	StageRoot root{{&trace, 'A'}, {&trace, 'B', true}};
	detail::WindowLayoutEngine engine;
	engine.mount(BorrowedWidget::of(root));
	EXPECT_THROW(engine.commit(), std::runtime_error);
	EXPECT_EQ(trace, "ABa");
	EXPECT_FALSE(nodeOf(root.first.root));
	EXPECT_FALSE(nodeOf(root.second.root));
	root.second.fail = false;
	engine.mount(BorrowedWidget::of(root));
	engine.commit();
	engine.clear();
	EXPECT_EQ(trace, "ABaABba");
}

TEST(Wg2Nav, PageHostBulkAssignmentKeepsCallbackStateAndAllowsClear) {
	wg2test::Harness h;
	Host host;
	std::string calls;
	host.pages = {[&, count = 0](const Rect&) mutable {
		calls += std::to_string(++count);
		if (count == 2) host.clearPages();
	}};
	for (int i = 0; i < 3; ++i) h.layoutFrame(host, {0, 0, 480, 240});
	EXPECT_EQ(calls, "12");
	EXPECT_EQ(host.pageCount(), 0);
}

namespace {
struct FramedContent {
	static constexpr auto title = "content";
	Label<"content"> root;
};
struct TestFrame {
	Label<"frame"> root;
	FramedContent* bound{};
	bool releasedWhileMounted{};
	void bind(FramedContent& content) {
		EXPECT_TRUE(nodeOf(content.root));
		EXPECT_TRUE(nodeOf(root));
		bound = &content;
	}
	void unbind() noexcept {
		releasedWhileMounted = bound && nodeOf(bound->root) && nodeOf(root);
		bound = nullptr;
	}
	void draw(const Rect&) {}
};
}

TEST(Wg2Nav, FramedPageUnbindsBeforeReleasingContentAndReassemblesOnce) {
	using Pages = std::tuple<FramedPage<FramedContent, TestFrame>>;
	PageBook<"framed", EmptyFooter, void, Pages> book;
	auto& page = std::get<0>(book.pages);
	detail::WindowLayoutEngine engine;
	engine.commit();
	for (int i = 0; i < 2; ++i) {
		auto handle = engine.mount(BorrowedWidget::of(book));
		EXPECT_EQ(page.frame.bound, &page.content);
		EXPECT_EQ(book.pageCount(), 1);
		EXPECT_TRUE(engine.remove(handle));
		EXPECT_TRUE(page.frame.releasedWhileMounted);
		EXPECT_EQ(page.frame.bound, nullptr);
		EXPECT_FALSE(nodeOf(page.content.root));
		EXPECT_EQ(book.pageCount(), 0);
	}
}

TEST(Wg2Nav, NestedBranchesKeepPageNumbersAcrossReallocationAndExpansion) {
	NavTree<"many-groups"> tree;
	tree.addGroup("A");
	tree.beginGroup("B");
	tree.addPage("first");
	tree.endGroup();
	tree.addPage("second");
	tree.addGroup("C");
	tree.addPage("third");
	EXPECT_EQ(tree.visibleRows(), 6);
	tree.setExpanded(0, false);
	for (int i = 0; i < 50; ++i) tree.addPage(std::to_string(i));
	EXPECT_EQ(tree.visibleRows(), 53);
	EXPECT_EQ(tree.pageCount(), 53);
	EXPECT_STREQ(tree.pageTitle(0), "first");
	EXPECT_STREQ(tree.pageTitle(2), "third");
	tree.setExpanded(0, true);
	EXPECT_EQ(tree.visibleRows(), 56);
	auto copy = tree;
	tree.clear();
	EXPECT_EQ(copy.visibleRows(), 56);
	EXPECT_STREQ(copy.pageTitle(52), "49");
	EXPECT_TRUE(copy.removePage(0));
	EXPECT_STREQ(copy.pageTitle(0), "second");
}
