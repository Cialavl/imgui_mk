module mkui_gallery:pages_layout;
import std;
import mkui;
import :snippets;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

inline auto layoutBasicSpec() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("intro"_id, "HBox：三个按钮自动均分宽度（都可增长）"),
		row("row1"_id).children(button("a1"_id, "左"), button("a2"_id, "中"), button("a3"_id, "右")),
		row("row2"_id).children(button("b1"_id, "固定 160"),
								button("b2"_id, "吃掉剩余宽度（stretch = 1）")),
		column("stack"_id)
			.children(label("s1"_id, "VBox 第一行"), label("s2"_id, "VBox 第二行"),
					  label("s3"_id, "VBox 第三行")),
		label("note"_id, "把窗口拖宽：HBox 跟着变宽，VBox 只吃高度。"));
}

struct PageLayoutBasic {
	static constexpr const char* title = "布局·基础：VBox 堆叠 / HBox 横排";
	static constexpr const char* desc = "最简单的两种组合：VBox 按行堆叠、HBox 按列排布；"
										"子项间距由容器 spacing、整体边距由 marginX/marginY 控制。";
	static constexpr std::string_view code = snips::kLayoutBasic;

	decltype(Mk::ui::part(layoutBasicSpec())) root{layoutBasicSpec()};

	void configure(Mk::WindowCore&) {

		auto& b1 = root["row2"_id]["b1"_id];
		ui::setSizeOverrides(b1, {.fixedW = 160.0f});

		auto& b2 = root["row2"_id]["b2"_id];
		ui::setStretch(b2, 1.0f);
	}
};

inline auto layoutSizeSpec() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("intro"_id, "同一行三种策略：固定 170 / 期望 200 / 吃掉剩余"),
		row("row1"_id).children(button("fixed"_id, "fixedW = 170"), button("pref"_id, "prefW = 200"),
								button("stretch"_id, "stretch = 1")),
		row("row2"_id).children(button("em"_id, "prefWEm = 9（跟字号）"), label("fixedH"_id, "固定高 48"),
								button("max"_id, "maxW = 120（可被压缩）")),
		label("note"_id, "在主题页切换字号 18/24，em 宽度会跟着变，像素值不变。"));
}

struct PageLayoutSize {
	static constexpr const char* title = "布局·尺寸策略：fixed / pref / min / max / stretch / em";
	static constexpr const char* desc =
		"state.size 覆盖控件尺寸：fixedW 钉死、prefW 期望值、stretch 分配剩余、"
		"prefWEm 按字号换算（字体缩放后宽度自动跟随）。";
	static constexpr std::string_view code = snips::kLayoutSize;

	decltype(Mk::ui::part(layoutSizeSpec())) root{layoutSizeSpec()};

	void configure(Mk::WindowCore&) {

		auto& w_fixed = root["row1"_id]["fixed"_id];
		ui::setSizeOverrides(w_fixed, {.fixedW = 170.0f});
		auto& w_pref = root["row1"_id]["pref"_id];
		ui::setSizeOverrides(w_pref, {.prefW = 200.0f});
		auto& w_stretch = root["row1"_id]["stretch"_id];
		ui::setStretch(w_stretch, 1.0f);

		auto& w_em = root["row2"_id]["em"_id];
		ui::setSizeOverrides(w_em, {.prefWEm = 9.0f});
		auto& w_fixedH = root["row2"_id]["fixedH"_id];
		ui::setSizeOverrides(w_fixedH, {.fixedH = 48.0f});
		auto& w_max = root["row2"_id]["max"_id];
		ui::setSizeOverrides(w_max, {.maxW = 120.0f});
	}
};

// —— 三个演示区块各自命名 ——
inline auto layoutGridSpec() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("intro"_id, "Grid：3 列 × 2 行，列宽均分"),
		grid("grid"_id, button("g0"_id, ""), button("g1"_id, ""), button("g2"_id, ""),
			button("g3"_id, ""), button("g4"_id, ""), button("g5"_id, "")),
		label("wrapTitle"_id, "Wrap：宽度不够自动换行（拖窄窗口看效果）"),
		wrap("wrap"_id, button("w0"_id, ""), button("w1"_id, ""), button("w2"_id, ""),
			button("w3"_id, ""), button("w4"_id, ""), button("w5"_id, "")),
		label("ovTitle"_id, "Overlay：文字在底层，按钮用 Offset 浮在上面"),
		overlay("ov"_id).children(label("ovBase"_id, ""), offset("ovOff"_id, button("ovBtn"_id, ""))),
		label("note"_id, "复杂布局 = 这些容器随意嵌套，用 window[键][子键] 逐层访问。"));
}

struct PageLayoutGrid {
	static constexpr const char* title = "布局·复杂静态：Grid / Wrap / Overlay";
	static constexpr const char* desc =
		"Grid 按列数铺网格、Wrap 放不下自动换行、Overlay 同区域叠放（配合 Offset 错位）。"
		"三者都可以再套 VBox/HBox 组成任意复杂结构。";
	static constexpr std::string_view code = snips::kLayoutGrid;

	decltype(Mk::ui::part(layoutGridSpec())) root{layoutGridSpec()};

	void configure(Mk::WindowCore&) {

		auto& w_grid = root["grid"_id];
		w_grid.cols = 3;
		w_grid.spacing = 8.0f;
		std::size_t index{};
		std::apply([&index](auto&... item) { ((item.label = "格子 " + std::to_string(index++)), ...); },
				   w_grid.children);

		auto& w_wrap = root["wrap"_id];
		w_wrap.spacing = 8.0f;
		char letter = 'A';
		std::apply([&letter](auto&... item) { ((item.label = std::string("标签 ") + letter++), ...); },
				   w_wrap.children);

		root["ov"_id]["ovBase"_id].text = "底层文字（会被上面的按钮压住一部分）";
		auto& w_ovOff = root["ov"_id]["ovOff"_id];
		w_ovOff.dxEm = 9.0f;
		w_ovOff.dyEm = 0.2f;
		w_ovOff.child.label = "浮层按钮";
	}
};

// —— 工具条 + 列表区 ——

inline auto layoutRuntimeSpec() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("intro"_id, "点击添加：新项进入下方滚动区；删除总是移除末项"),
		row("bar"_id).children(button("add"_id, "添加一项"), button("del"_id, "删除末项"),
							   labelText("count"_id)),
		scroll("zone"_id, runtimeList("list"_id)),
		label("note"_id,
			  "项是 Label<Id(\"item\")> 的实例（同一类型、不同 idname），由 AnyWidget 统一持有。"));
}

struct PageLayoutRuntime {
	static constexpr const char* title = "布局·简单动态：RuntimeList 增删";
	static constexpr const char* desc = "静态树里嵌一个 RuntimeList：运行时 add/remove 项不破坏兄弟节点，"
										"渲染回调内增删也安全（墓碑 + pending）。";
	static constexpr std::string_view code = snips::kLayoutRuntime;

	decltype(Mk::ui::part(layoutRuntimeSpec())) root{layoutRuntimeSpec()};
	int added = 0;

	void configure(Mk::WindowCore&) {

		auto& w_add = root["bar"_id]["add"_id];
		w_add.onClick = [this] {
			auto item = std::make_unique<ui::Label<"item">>("列表项 #" + std::to_string(++added));
			ui::AnyWidget any = ui::AnyWidget::own(std::move(item));
			any.idname = "item" + std::to_string(added);
			root["zone"_id].child<0>().add(std::move(any));
		};

		auto& w_del = root["bar"_id]["del"_id];
		w_del.onClick = [this] { root["zone"_id].child<0>().removeLast(); };

		auto& w_count = root["bar"_id]["count"_id];
		w_count.name = "当前项数";
		w_count.valueFn = [this] { return std::to_string(root["zone"_id].child<0>().size()); };

		auto& w_zone = root["zone"_id];
		w_zone.idname = "layoutRuntimeList";
		w_zone.height = 180.0f;
		w_zone.border = true;
	}
};

// —— 工具条 + 左右两块动态区 ——

inline auto layoutDynamicSpec() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("intro"_id, "左边网格加卡片、右边页签加页；窗口变窄时网格自动压列宽"),
		row("bar"_id).children(button("addTile"_id, "网格 +1"), button("addTab"_id, "页签 +1"),
							   button("clearTiles"_id, "清空网格")),
		row("body"_id).children(scroll("gridZone"_id, runtimeGrid("grid"_id)), scroll("tabZone"_id, runtimeTabs("tabs"_id))),
		label("note"_id, "两个容器都是 wg2 的动态层（AnyWidget 类型擦除），静态树其余部分完全不受影响。"));
}

struct PageLayoutDynamic {
	static constexpr const char* title = "布局·复杂动态：RuntimeGrid + RuntimeTabs";
	static constexpr const char* desc =
		"两个动态容器并排：左边网格随窗口宽度自动排布列，右边页签运行时追加；"
		"整体由 HBox 分配，SubWindow 给各自滚动。";
	static constexpr std::string_view code = snips::kLayoutDynamic;

	decltype(Mk::ui::part(layoutDynamicSpec())) root{layoutDynamicSpec()};
	int tiles = 0;
	int tabs = 0;

	void configure(Mk::WindowCore&) {

		auto& w_body = root["body"_id];
		auto& w_grid = w_body["gridZone"_id];
		auto& w_tabs = w_body["tabZone"_id];
		auto& w_addTile = root["bar"_id]["addTile"_id];
		w_addTile.onClick = [this, &w_grid] {
			auto tile = std::make_unique<ui::Label<"tile">>("卡片 " + std::to_string(++tiles));
			ui::AnyWidget any = ui::AnyWidget::own(std::move(tile));
			any.idname = "tile" + std::to_string(tiles);
			w_grid.child<0>().add(std::move(any));
		};

		auto& w_addTab = root["bar"_id]["addTab"_id];
		w_addTab.onClick = [this, &w_tabs] {
			auto body =
				std::make_unique<ui::Label<"tabBody">>("第 " + std::to_string(++tabs) + " 页的内容");
			ui::AnyWidget any = ui::AnyWidget::own(std::move(body));
			any.idname = "tab" + std::to_string(tabs);
			w_tabs.child<0>().add("页 " + std::to_string(tabs), std::move(any));
		};

		auto& w_clearTiles = root["bar"_id]["clearTiles"_id];
		w_clearTiles.onClick = [&w_grid] { w_grid.child<0>().clear(); };

		w_grid.idname = "layoutDynGrid";
		w_grid.height = 220.0f;
		w_grid.border = true;
		w_grid.child<0>().cols = 2;
		w_grid.child<0>().spacing = 8.0f;

		w_tabs.idname = "layoutDynTabs";
		w_tabs.height = 220.0f;
		w_tabs.border = true;

		w_addTile.onClick();
		w_addTab.onClick();
	}
};

// 停靠布局：分割树 + 页签组 + 拖拽停靠（DockSpace）
struct PageDock {
	static constexpr const char* title = "停靠布局";
	static constexpr const char* desc =
		"DockSpace：分割树 + 页签组；拖页签合并、拖四边停靠、拖分隔条调比例。";
	static constexpr std::string_view code = R"(
ui::DockSpace dock;
int viewport = dock.addPanel("视口", [](const Rect& r){ ... });
int scene    = dock.addPanel("层级", [](const Rect& r){ ... });
int props    = dock.addPanel("属性", [](const Rect& r){ ... });
dock.dockPanel(scene, dock.root(), DockEdge::Left);
dock.dockPanel(props, dock.leafOf(viewport), DockEdge::Right);
)";

	// 固定尺寸宿主：演示区域里给停靠区一个确定的大小
	struct DockHost {
		static constexpr auto id = ui::Id("dockHost");
		ui::DockSpace dock;

		ui::Size hint(const ui::Size& avail) const {
			return ui::Size{avail.w > 0.0f ? avail.w : 720.0f, 420.0f};
		}

		ui::ChromeSlot chromeSlot{}; // 内嵌状态槽（进树的节点必须有）

		void draw(const ui::Rect& r) {
			const float w = std::min(r.w > 0.0f ? r.w : 720.0f, 900.0f);
			const float h = std::min(r.h > 0.0f ? r.h : 420.0f, 420.0f);
			dock.draw(ui::Rect{r.x, r.y, w, h});
		}
	};

	DockHost root;

	void configure(Mk::WindowCore&) {
		const int viewport = root.dock.addPanel("视口", [](const ui::Rect&) {
			ui::backend::TextUnformatted("Viewport");
			ui::backend::TextDisabled("拖页签到别处，或拖到叶子四边停靠");
		});
		const int scene = root.dock.addPanel("层级", [](const ui::Rect&) {
			for (int i = 0; i < 8; ++i)
				ui::backend::TextRaw(std::format("Node {}", i));
		});
		const int props = root.dock.addPanel("属性", [](const ui::Rect&) {
			ui::backend::TextUnformatted("Inspector");
			ui::backend::TextDisabled("分隔条可拖动；页签可拖走");
		});
		root.dock.dockPanel(scene, root.dock.root(), ui::DockEdge::Left);
		root.dock.dockPanel(props, root.dock.leafOf(viewport), ui::DockEdge::Right);
	}
};
} // namespace gallery
