module mkui_gallery:pages_containers;
import std;
import mkui;
import :snippets;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

inline auto containerLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		overlay("overlay"_id)
			.children(button("overlayButton"_id, "叠放按钮"),
					  offset("overlayOffset"_id, label("overlayLabel"_id, ""))),
		collapsing("collapsing"_id, label("collLabel"_id, "")),
		tree("tree"_id, label("leaf1"_id, ""), label("leaf2"_id, "")),
		scroll("sub"_id, label("subLabel"_id, "")));
}

struct PageContainer {
	static constexpr const char* title = "容器控件";
	static constexpr const char* desc =
		"wg2 Overlay 叠放 / Collapsing / Tree / SubWindow；子节点经模板参数编译期传入。";
	static constexpr std::string_view code = snips::kContainers;

	decltype(Mk::ui::part(containerLayout())) root{containerLayout()};

	int clicks = 0;

	void configure(Mk::WindowCore&) {

		root["overlay"_id]["overlayOffset"_id]["overlayLabel"_id].text = "Overlay 叠放（重叠渲染）";
		// 叠放时错开：标签浮到按钮右侧，避免两段文字完全叠在一起看不清
		auto& w_overlayOffset = root["overlay"_id]["overlayOffset"_id];
		w_overlayOffset.dxEm = 7.5f;
		w_overlayOffset.dyEm = 0.35f;
		auto& w_overlayButton = root["overlay"_id]["overlayButton"_id];
		w_overlayButton.onClick = [this] { ++clicks; };
		auto& w_collapsing = root["collapsing"_id];
		w_collapsing.title = "折叠容器（默认展开）";
		w_collapsing.defaultOpen = true;
		root["collapsing"_id]["collLabel"_id].text = "折叠内容";
		auto& w_tree = root["tree"_id];
		w_tree.title = "树节点（默认展开）";
		w_tree.defaultOpen = true;
		root["tree"_id]["leaf1"_id].text = "叶子一";
		root["tree"_id]["leaf2"_id].text = "叶子二";
		auto& w_sub = root["sub"_id];
		w_sub.idname = "subwin";
		w_sub.height = 70.0f;
		root["sub"_id]["subLabel"_id].text = "SubWindow：嵌套滚动子窗口";
	}
};

inline auto tabLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		row("row"_id).children(
			scroll("side"_id, label("sideText"_id, "")),
			tabBar("tabs"_id,
				tab("tab1"_id, label("text1"_id, ""), button("next1"_id, "")),
				tab("tab2"_id, label("text2"_id, "")), tabItemButton("cycle"_id))),
		label("foot"_id, "条与内容都从控件矩形推出坐标：不会跨列、也不会被左侧导航遮住。"));
}

struct PageTab {
	static constexpr const char* title = "标签页";
	static constexpr const char* desc = "wg2 TabBar = 按钮页签条 + 可见内容区：条与内容都按控件矩形排，"
										"放进窄列（侧边导航右侧）也贴合页面布局；Tab::title 是页签名。";
	static constexpr std::string_view code = snips::kTabBar;

	// 左侧固定宽的「侧边导航」列 + 右侧页签列：页签条/内容都被限制在自己那一列里
	decltype(Mk::ui::part(tabLayout())) root{tabLayout()};

	void configure(Mk::WindowCore&) {
		// 左侧导航列：固定宽（em 换算，随字号走），让右侧页签只占剩下的一列
		auto& side = root["row"_id]["side"_id];
		side.idname = "tabdemo_side";
		side.height = 120.0f;
		ui::setSizeOverrides(side, {.fixedWEm = 9.0f});
		root["row"_id]["side"_id]["sideText"_id].text = "侧边导航列（固定宽）";

		// 页签：标题在 Tab::title；内容子控件只有当前页参与布局/绘制
		auto& tabs = root["row"_id]["tabs"_id];
		tabs["tab1"_id].title = "概览";
		tabs["tab1"_id]["text1"_id].text = "非当前页由 setVisible 关掉：不占布局、不响应点击。";
		auto& next = tabs["tab1"_id]["next1"_id];
		next.label = "切到第二页";
		next.onClick = [&tabs] { tabs.select(1); };
		tabs["tab2"_id].title = "详细";
		tabs["tab2"_id]["text2"_id].text = "第二页内容；点条上的「+」按钮循环切页。";

		// 页签条上的按钮：只占条、不占内容区（flags & Trailing 可贴条右端）
		auto& cycle = tabs["cycle"_id];
		cycle.title = "+";
		cycle.onClick = [&tabs] { tabs.select((tabs.active + 1) % tabs.pageCount()); };
	}
};

// —— 面板：滑块 + 帧计数 ——
inline auto menuLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(scroll("panel"_id, sliderF("slider"_id), labelText("frames"_id)),
									  label("note"_id, "面板嵌在页面内独立滚动，菜单栏固定在主窗口顶部。"));
}

struct PageMenu {
	static constexpr const char* title = "菜单与面板";
	static constexpr const char* desc = "使用 scroll 在页面中安排滑块和帧计数。独立浮动窗口见多窗口示例。";
	static constexpr std::string_view code = snips::kPanel;

	decltype(Mk::ui::part(menuLayout())) root{menuLayout()};

	float volume = 0.6f; // 本页自己的数据

	void configure(Mk::WindowCore& win) {

		auto& w_panel = root["panel"_id];
		w_panel.idname = "面板";
		w_panel.height = 110.0f;

		auto& w_slider = w_panel["slider"_id];
		w_slider.name = "面板内滑块";
		w_slider.value = &volume;

		auto& w_frames = w_panel["frames"_id];
		w_frames.name = "帧";
		w_frames.valueFn = [window = &win] { return std::to_string(window->frameIndex()); };
	}
};

inline auto tableLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(textTable("data"_id), fnTable("fn"_id));
}

struct PageTable {
	static constexpr const char* title = "表格";
	static constexpr const char* desc =
		"wg2 TextTable（数据驱动：外部 vector 只读绑定）；FnTable（单元回调 cell(r,c)）。";
	static constexpr std::string_view code = snips::kTable;

	decltype(Mk::ui::part(tableLayout())) root{tableLayout()};

	static constexpr const char* kHeaders[] = {"Name", "Value", "Note"};

	std::vector<std::vector<std::string>> rows{
		{"A", "1", "data driven"}, {"B", "2", "external vector"}, {"C", "3", "session-local"}};

	void configure(Mk::WindowCore&) {

		auto& w_data = root["data"_id];
		w_data.idname = "tbl";
		w_data.headers = kHeaders;
		w_data.headerCount = 3;
		w_data.rows = &rows;
		auto& w_fn = root["fn"_id];
		w_fn.idname = "fn";
		w_fn.headers = kHeaders;
		w_fn.headerCount = 3;
		w_fn.rowCount = 4;
		w_fn.cell = [](int r, int c) { return "r" + std::to_string(r) + "c" + std::to_string(c); };
	}
};

// —— 按钮行 / 普通弹窗 / 模态弹窗 ——

inline auto popupLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		row("buttons"_id)
			.children(button("popBtn"_id, "打开普通弹窗"), button("modalBtn"_id, "打开模态弹窗")),
		label("note"_id, "模态弹窗阻挡主窗口交互，普通弹窗可随处关闭。"), popup("pop"_id, label("popText"_id, "")),
		popupModal("modal"_id, label("modalText"_id, ""), button("modalClose"_id, "")));
}

struct PagePopup {
	static constexpr const char* title = "弹窗";
	static constexpr const char* desc =
		"wg2 Popup/PopupModal：控件自持 open 请求位，帧内 OpenPopup 自动配对。";
	static constexpr std::string_view code = snips::kPopup;

	decltype(Mk::ui::part(popupLayout())) root{popupLayout()};

	void configure(Mk::WindowCore&) {

		// 开关归弹窗控件自己：按钮只投递“请求打开”
		auto& w_pop = root["pop"_id];
		w_pop.idname = "wg2pop";
		root["pop"_id]["popText"_id].text = "wg2 普通弹窗";

		auto& w_popBtn = root["buttons"_id]["popBtn"_id];
		w_popBtn.onClick = [&w_pop] { w_pop.open = true; };

		auto& w_modal = root["modal"_id];
		w_modal.idname = "wg2modal";
		root["modal"_id]["modalText"_id].text = "wg2 模态弹窗";

		auto& w_modalBtn = root["buttons"_id]["modalBtn"_id];
		w_modalBtn.onClick = [&w_modal] { w_modal.open = true; };

		auto& w_close = root["modal"_id]["modalClose"_id];
		w_close.label = "关闭";
		w_close.onClick = [] { ui::closePopup(); };
	}
};

// —— 拾取器区：两个拾取器并排，收在折叠容器里 ——
inline auto colorLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(colorEdit3("rgb"_id), colorEdit4("rgba"_id),
									  collapsing("collapsing"_id, row("pickRow"_id).children(colorPicker3("pick3"_id), colorPicker4("pick4"_id))));
}

struct PageColor {
	static constexpr const char* title = "颜色编辑";
	static constexpr const char* desc =
		"wg2 ColorEdit3/4 与 ColorPicker3/4：std::array<float,3|4>* 绑定；拾取器可包进折叠容器。";
	static constexpr std::string_view code = snips::kColor;

	decltype(Mk::ui::part(colorLayout())) root{colorLayout()};

	std::array<float, 3> col3{0.9f, 0.3f, 0.2f};
	std::array<float, 4> col4{0.2f, 0.6f, 0.9f, 1.0f};
	std::array<float, 3> pick3{0.4f, 0.6f, 0.8f};
	std::array<float, 4> pick4{0.8f, 0.6f, 0.4f, 1.0f};

	void configure(Mk::WindowCore&) {
		auto& w_rgb = root["rgb"_id];
		w_rgb.name = "RGB";
		w_rgb.color = &col3;

		auto& w_rgba = root["rgba"_id];
		w_rgba.name = "RGBA";
		w_rgba.color = &col4;

		auto& w_box = root["collapsing"_id];
		w_box.title = "拾取器（默认展开）";
		w_box.defaultOpen = true;

		auto& w_pick3 = root["collapsing"_id]["pickRow"_id]["pick3"_id];
		w_pick3.name = "Pick RGB";
		w_pick3.color = &pick3;

		auto& w_pick4 = root["collapsing"_id]["pickRow"_id]["pick4"_id];
		w_pick4.name = "Pick RGBA";
		w_pick4.color = &pick4;
	}
};

inline auto decoLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		tooltip("tip"_id, label("tipTarget"_id, "")),
		colored("colored"_id, label("coloredText"_id, "")),
		indent("indent"_id, label("indentText"_id, "")),
		itemWidth("width"_id, dragF("drag"_id)),
		label("whenText"_id, "setVisibleFn 控制的文本，返回 false 时不渲染不占位。"),
		colored("styled"_id, button("styledBtn"_id, "")),
		button("disabled"_id, "禁用按钮（state.enabled=false）"));
}

struct PageDeco {
	static constexpr const char* title = "装饰件";
	static constexpr const char* desc = "wg2 Tooltip/Colored/Indent/ItemWidth 为编译期包装；显隐用 "
										"setVisibleFn，禁用用 setEnabled(false)。";
	static constexpr std::string_view code = snips::kDeco;

	decltype(Mk::ui::part(decoLayout())) root{decoLayout()};

	float drag = 0.5f;
	bool mute = false;

	void configure(Mk::WindowCore&) {

		root["tip"_id]["tipTarget"_id].text = "悬停看我（tooltip 演示）";
		root["tip"_id].text = "提示文本";
		root["colored"_id].color = ui::Vec4(0.4f, 0.9f, 0.6f, 1.0f);
		root["colored"_id]["coloredText"_id].text = "彩色文字（colored 包裹）";
		root["indent"_id].amount = 24.0f;
		root["indent"_id]["indentText"_id].text = "缩进的文本";
		root["width"_id].width = 180.0f;
		auto& w_drag = root["width"_id]["drag"_id];
		w_drag.name = "限宽拖拽";
		w_drag.value = &drag;

		root["styled"_id].color = ui::Vec4(0.4f, 0.7f, 1.0f, 1.0f);
		root["styled"_id]["styledBtn"_id].label = "Styled 主题按钮";
		auto& w_disabled = root["disabled"_id];
		ui::setEnabled(w_disabled, false);

		ui::setVisibleFn(root["whenText"_id], [this] { return !mute; });
	}
};
} // namespace gallery
