module;
#include <gtest/gtest.h>

module mkui_tests;
import std;
import mkui;
import mkui_test_support;

using namespace Mk::wg2;

TEST(Wg2P3, PanelsLandInRootGroup) {
	DockSpace dock;
	const int a = dock.addPanel("A", [](const Rect&) {});
	const int b = dock.addPanel("B", [](const Rect&) {});

	EXPECT_EQ(dock.root(), 0);
	EXPECT_TRUE(dock.isLeaf(0));
	EXPECT_EQ(dock.leafPanels(0), (std::vector<int>{a, b}));
	EXPECT_EQ(dock.leafOf(b), 0);
	EXPECT_EQ(dock.leafCount(), 1);
	EXPECT_EQ(dock.panelCount(), 2);
}

TEST(Wg2P3, DockRightSplitsLeaf) {
	DockSpace dock;
	const int a = dock.addPanel("A", [](const Rect&) {});
	const int b = dock.addPanel("B", [](const Rect&) {});

	ASSERT_TRUE(dock.dockPanel(b, 0, DockEdge::Right));
	EXPECT_FALSE(dock.isLeaf(0));
	EXPECT_EQ(dock.leafCount(), 2);
	EXPECT_EQ(dock.leafOf(a), 1);
	EXPECT_EQ(dock.leafOf(b), 2);
	EXPECT_EQ(dock.leafPanels(1), (std::vector<int>{a}));
	EXPECT_EQ(dock.leafPanels(2), (std::vector<int>{b}));
}

TEST(Wg2P3, DockTopPutsPanelFirst) {
	DockSpace dock;
	const int a = dock.addPanel("A", [](const Rect&) {});
	const int b = dock.addPanel("B", [](const Rect&) {});
	ASSERT_TRUE(dock.dockPanel(b, 0, DockEdge::Top));
	EXPECT_EQ(dock.leafPanels(1), (std::vector<int>{b}));   // 新面板在上
	EXPECT_EQ(dock.leafPanels(2), (std::vector<int>{a}));
}

TEST(Wg2P3, MovePanelBetweenLeaves) {
	DockSpace dock;
	const int a = dock.addPanel("A", [](const Rect&) {});
	const int b = dock.addPanel("B", [](const Rect&) {});
	ASSERT_TRUE(dock.dockPanel(b, 0, DockEdge::Right));

	ASSERT_TRUE(dock.movePanel(b, 1));
	EXPECT_EQ(dock.leafPanels(dock.root()), (std::vector<int>{a, b}));
	EXPECT_EQ(dock.leafCount(), 1);
	EXPECT_EQ(dock.leafOf(b), dock.root());
}

TEST(Wg2P3, ThreePanelSequenceStructure) {
	DockSpace dock;
	const int v = dock.addPanel("V", [](const Rect&) {});
	const int s = dock.addPanel("S", [](const Rect&) {});
	const int p = dock.addPanel("P", [](const Rect&) {});
	ASSERT_TRUE(dock.dockPanel(s, dock.root(), DockEdge::Left));
	ASSERT_TRUE(dock.dockPanel(p, dock.leafOf(v), DockEdge::Right));
	EXPECT_EQ(dock.leafCount(), 3);
	EXPECT_EQ(dock.leafOf(s), 1);
	EXPECT_EQ(dock.leafOf(v), 3);
	EXPECT_EQ(dock.leafOf(p), 4);
	EXPECT_EQ(dock.leafPanels(3), (std::vector<int>{v}));
	EXPECT_EQ(dock.leafPanels(4), (std::vector<int>{p}));
}

TEST(Wg2P3, PanelsDrawInsideTheirOwnChildWindows) {
	wg2test::Harness h;
	DockSpace dock;
	bool drawn[3] = {false, false, false};
	float widths[3] = {0.0f, 0.0f, 0.0f};
	float xs[3] = {-1.0f, -1.0f, -1.0f};
	const int v = dock.addPanel("V", [&](const Rect& r) { drawn[0] = true; widths[0] = r.w; xs[0] = r.x; });
	const int s = dock.addPanel("S", [&](const Rect& r) { drawn[1] = true; widths[1] = r.w; xs[1] = r.x; });
	const int p = dock.addPanel("P", [&](const Rect& r) { drawn[2] = true; widths[2] = r.w; xs[2] = r.x; });
	ASSERT_TRUE(dock.dockPanel(s, dock.root(), DockEdge::Left));
	ASSERT_TRUE(dock.dockPanel(p, dock.leafOf(v), DockEdge::Right));

	h.layoutFrame(dock, Rect{0.0f, 0.0f, 600.0f, 300.0f});

	EXPECT_TRUE(drawn[0]);
	EXPECT_TRUE(drawn[1]);
	EXPECT_TRUE(drawn[2]);
	EXPECT_GT(widths[1], 0.0f);   // 层级列
	EXPECT_GT(widths[0], 0.0f);   // 视口列
	EXPECT_GT(widths[2], 0.0f);   // 属性列
	EXPECT_FLOAT_EQ(xs[0], 0.0f); // 面板内容在各自子窗口内，坐标从 0 起
	EXPECT_FLOAT_EQ(xs[2], 0.0f);
}

TEST(Wg2P3, SerializeRoundTrip) {
	DockSpace a;
	a.addPanel("A", [](const Rect&) {});
	a.addPanel("B", [](const Rect&) {});
	ASSERT_TRUE(a.dockPanel(1, 0, DockEdge::Right));
	a.configurePanel(0, "first");
	a.configurePanel(1, "second");
	const std::string text = a.serialize();

	DockSpace b;
	b.addPanel("A", [](const Rect&) {});
	b.addPanel("B", [](const Rect&) {});
	b.configurePanel(0, "second");
	b.configurePanel(1, "first");
	ASSERT_TRUE(b.deserialize(text));

	EXPECT_EQ(b.nodeCount(), a.nodeCount());
	EXPECT_EQ(b.leafCount(), a.leafCount());
	EXPECT_EQ(b.leafOf(0), a.leafOf(1));
	EXPECT_EQ(b.leafOf(1), a.leafOf(0));

	EXPECT_FALSE(b.deserialize("garbage"));
}

TEST(Wg2P3, DrawsPanelsInFrame) {
	wg2test::Harness h;
	DockSpace dock;
	bool drawn = false;
	dock.addPanel("A", [&drawn](const Rect&) { drawn = true; });
	h.layoutFrame(dock, Rect{0.0f, 0.0f, 600.0f, 400.0f});
	EXPECT_TRUE(drawn);
}

TEST(Wg2P3, SplitCreatesTwoLeaves) {
	DockSpace dock;
	const int a = dock.addPanel("A", [](const Rect&) {});
	ASSERT_TRUE(dock.split(0, DockAxis::Vertical, 0.5f));
	EXPECT_EQ(dock.leafCount(), 2);
	EXPECT_EQ(dock.leafOf(a), 1);
	EXPECT_TRUE(dock.leafPanels(2).empty());
}

TEST(Wg2P3, DeserializeRejectsBrokenStructureAndKeepsOldTree) {
	DockSpace dock;
	dock.addPanel("A", [](const Rect&) {});
	dock.addPanel("B", [](const Rect&) {});
	ASSERT_TRUE(dock.dockPanel(1, 0, DockEdge::Right));
	dock.configurePanel(0, "0");
	dock.configurePanel(1, "1");
	const std::string before = dock.serialize();
	EXPECT_FALSE(dock.deserialize("DOCK 2 1 0\nL 2 0 0 0"));
	EXPECT_FALSE(dock.deserialize("DOCK 2 3 0\nS 1 1.2 1 2\nL 1 0 0\nL 1 0 1"));
	const int nodesBefore = dock.nodeCount();
	const int leavesBefore = dock.leafCount();

	// 子节点索引越界
	EXPECT_FALSE(dock.deserialize("DOCK 2 3 0\nS 1 0.5 9 2\nL 1 0 0\nL 1 0 1\n"));
	// 自引用（环）
	EXPECT_FALSE(dock.deserialize("DOCK 2 3 0\nS 1 0.5 2 1\nL 1 0 0\nS 1 0.5 2 2\n"));
	// 同一节点被两个父节点引用
	EXPECT_FALSE(dock.deserialize("DOCK 2 4 0\nS 1 0.5 1 2\nL 1 0 0\nS 1 0.5 3 1\nL 1 0 1\n"));
	// 叶子 panel id 越界（本 dock 只有 2 个面板）
	EXPECT_FALSE(dock.deserialize("DOCK 2 3 0\nS 1 0.5 1 2\nL 1 0 0\nL 1 0 99\n"));

	EXPECT_EQ(dock.nodeCount(), nodesBefore);
	EXPECT_EQ(dock.leafCount(), leavesBefore);
	EXPECT_EQ(dock.serialize(), before);   // 非法输入不改变旧树
}

TEST(Wg2P3, SplitMoveAndRemovalKeepSurvivingActiveTabs) {
	DockSpace dock;
	for (const auto& name : {"A", "B", "C", "D"}) {
		auto id = dock.addPanel(name, [](const Rect&) {});
		dock.configurePanel(id, name);
	}
	dock.selectPanel(2);
	ASSERT_TRUE(dock.dockPanel(0, dock.root(), DockEdge::Right));
	EXPECT_TRUE(dock.activePanel(2));
	EXPECT_TRUE(dock.activePanel(0));
	ASSERT_TRUE(dock.movePanel(1, dock.leafOf(0)));
	EXPECT_TRUE(dock.activePanel(2));
	EXPECT_TRUE(dock.activePanel(1));
	dock.selectPanel(3);
	dock.removePanel(0);
	EXPECT_TRUE(dock.activePanel(3));
	EXPECT_TRUE(dock.activePanel(1));
	EXPECT_FALSE(dock.activePanel(0));
	EXPECT_TRUE(dock.split(dock.leafOf(3), DockAxis::Vertical));
	EXPECT_TRUE(dock.activePanel(3));
	const auto saved = dock.serialize();
	EXPECT_FALSE(dock.split(dock.leafOf(2), DockAxis::Horizontal, std::numeric_limits<float>::quiet_NaN()));
	EXPECT_EQ(saved, dock.serialize());
}

TEST(Wg2P3, PanelIdsSurviveRemovalAndNeverRetargetNewPanels) {
	DockSpace dock;
	auto add = [&](const char* key) {
		const int id = dock.addPanel(key, [](const Rect&) {});
		dock.configurePanel(id, key);
		return id;
	};
	const int first = add("A"), middle = add("B"), last = add("C");
	dock.removePanel(first);
	dock.removePanel(last);
	const int next = add("D");
	EXPECT_GT(next, last);
	EXPECT_EQ(dock.panelIdAt(0), middle);
	EXPECT_EQ(dock.panelIdAt(1), next);
	EXPECT_EQ(dock.panelIdAt(2), -1);
	EXPECT_EQ(dock.panel(first), nullptr);
	EXPECT_EQ(dock.panel(last), nullptr);
	EXPECT_FALSE(dock.dockPanel(last, dock.root(), DockEdge::Right));
	EXPECT_THROW(dock.renamePanel(first, "stale", "A"), std::out_of_range);
	ASSERT_NE(dock.panel(middle), nullptr);
	EXPECT_EQ(dock.panel(middle)->key, "B");
	dock.selectPanel(next);
	const auto saved = dock.serialize();
	DockSpace copy(dock);
	ASSERT_TRUE(copy.deserialize(saved, true));
	EXPECT_TRUE(copy.activePanel(next));
	copy.removePanel(middle);
	EXPECT_GT(copy.addPanel("E", {}), next);
	EXPECT_EQ(dock.serialize(), saved);
}

TEST(Wg2P3, StrictWorkspaceRejectsEmptySplitWithoutChangingTree) {
	DockSpace dock;
	dock.addPanel("A", [](const Rect&) {});
	dock.configurePanel(0, "a");
	const auto before = dock.serialize();
	EXPECT_FALSE(dock.deserialize("DOCK 2 3 0\nS 0 0.5 1 2\nL 1 0 a\nL 0 0\n", true));
	EXPECT_EQ(before, dock.serialize());
}

TEST(Wg2P3, ManyTabsRoundTripWithAllRegisteredKeys) {
	DockSpace dock;
	for (int i = 0; i < 300; ++i) {
		dock.addPanel("same", [](const Rect&) {});
		dock.configurePanel(i, std::to_string(i));
	}
	dock.selectPanel(287);
	const auto saved = dock.serialize();
	dock.selectPanel(0);
	EXPECT_TRUE(dock.deserialize(saved, true));
	EXPECT_TRUE(dock.activePanel(287));
}

TEST(Wg2P3, PanelIdScopeSurvivesEarlierSiblingRemoval) {
	wg2test::Harness h;
	DockSpace dock;
	std::vector<std::uint64_t> ids;
	dock.addPanel("A", [](const Rect&) {});
	dock.addPanel("B", [&](const Rect&) { ids.push_back(backend::GetID("editor")); });
	dock.selectPanel(1);
	h.layoutFrame(dock, {0, 0, 600, 300});
	dock.removePanel(0);
	h.layoutFrame(dock, {0, 0, 600, 300});
	ASSERT_EQ(ids.size(), 2u);
	EXPECT_EQ(ids[0], ids[1]);
}

TEST(Wg2P3, EditingTreeDuringDrawSkipsRemovedLeafAndRetainsCallback) {
	wg2test::Harness h;
	DockSpace dock;
	std::string calls;
	auto state = std::make_shared<int>(10);
	std::weak_ptr<int> alive = state;
	dock.addPanel("self", [&, own = std::move(state)](const Rect&) {
		calls += 'A';
		dock.removePanel(1);
		dock.removePanel(0);
		dock.addPanel("next", [&](const Rect&) { calls += 'C'; });
		EXPECT_FALSE(alive.expired());
		EXPECT_EQ(*own, 10);
	});
	dock.addPanel("removed", [&](const Rect&) { calls += 'B'; });
	ASSERT_TRUE(dock.dockPanel(1, 0, DockEdge::Right));
	h.layoutFrame(dock, {0, 0, 600, 300});
	EXPECT_EQ(calls, "A");
	EXPECT_TRUE(alive.expired());
	h.layoutFrame(dock, {0, 0, 600, 300});
	EXPECT_EQ(calls, "AC");
}

namespace {
void dragDockTab(wg2test::Harness& h, DockSpace& dock, Vec2 from, Vec2 to) {
	auto frame = [&] { h.layoutFrame(dock, {0, 0, 600, 300}); };
	frame();
	h.mouseTo(from.x, from.y);
	frame();
	h.mouseDown();
	frame();
	h.mouseTo(from.x + 12, from.y + 6);
	frame();
	h.mouseTo(to.x, to.y);
	frame();
	frame();
	h.mouseUp();
	frame();
	frame();
}
}

TEST(Wg2P3, CloseButtonReleasesStandalonePanelAndPreservesManagedPanels) {
	wg2test::Harness h;
	DockSpace dock;
	auto state = std::make_shared<int>(1);
	std::weak_ptr<int> alive = state;
	dock.addPanel("A", [own = std::move(state)](const Rect&) {});
	dock.configurePanel(0, "a");
	int requests{};
	dock.addPanel("B", [](const Rect&) {});
	dock.configurePanel(1, "b", [&] { ++requests; });
	const auto draw = [&] { layout(dock, {0, 0, 600, 300}); };
	float x{};
	h.inFrame([&] {
		draw();
		x = backend::CalcTextSize("A").x + 16 + backend::Style().framePadding.x * 3
			+ backend::CalcTextSize("x").x * .5f;
	});
	h.click(x, 8, draw);
	ASSERT_EQ(dock.panelCount(), 1);
	EXPECT_TRUE(alive.expired());
	EXPECT_TRUE(dock.deserialize(dock.serialize(), true));
	h.click(x, 8, draw);
	EXPECT_EQ(requests, 1);
	EXPECT_EQ(dock.panelCount(), 1);
}

TEST(Wg2P3, DragToTabBarMergesAndCanReorderWithinGroup) {
	wg2test::Harness h;
	DockSpace dock;
	dock.addPanel("Alpha", [](const Rect&) {});
	dock.addPanel("Beta", [](const Rect&) {});
	ASSERT_TRUE(dock.dockPanel(1, 0, DockEdge::Right));
	dragDockTab(h, dock, {312, 9}, {4, 9});
	ASSERT_EQ(dock.leafCount(), 1);
	EXPECT_EQ(dock.leafPanels(dock.root()), (std::vector<int>{1, 0}));
	EXPECT_TRUE(dock.activePanel(1));
	dragDockTab(h, dock, {11, 9}, {285, 9});
	EXPECT_EQ(dock.leafPanels(dock.root()), (std::vector<int>{0, 1}));
	EXPECT_TRUE(dock.activePanel(1));
}

TEST(Wg2P3, DragToEdgeSplitsAndOutsideFloatsOnlySourcePanel) {
	wg2test::Harness h;
	DockSpace dock;
	int a{}, b{};
	dock.addPanel("Alpha", [](const Rect&) {});
	dock.addPanel("Beta", [](const Rect&) {});
	dock.configurePanel(0, "alpha", {}, [&] { ++a; });
	dock.configurePanel(1, "beta", {}, [&] { ++b; });
	dragDockTab(h, dock, {11, 9}, {585, 145});
	ASSERT_EQ(dock.leafCount(), 2);
	EXPECT_EQ(a + b, 0);
	dragDockTab(h, dock, {314, 9}, {650, 330});
	EXPECT_EQ(a, 1);
	EXPECT_EQ(b, 0);
}

TEST(Wg2P3, CopiedDockLayoutsOwnSeparatePanelMetadataAndActions) {
	DockSpace source;
	source.addPanel("first", [](const Rect&) {});
	source.configurePanel(0, "original");
	DockSpace copy(source), assigned;
	assigned = source;
	copy.renamePanel(0, "copy", "second");
	assigned.configurePanel(0, "third", [] {});
	EXPECT_EQ(source.panel(0)->title, "first");
	EXPECT_EQ(source.panel(0)->key, "original");
	EXPECT_FALSE(source.panel(0)->close);
	EXPECT_EQ(copy.panel(0)->key, "second");
	EXPECT_EQ(assigned.panel(0)->title, "first");
}
