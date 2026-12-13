module mkui_gallery:pages_foundation;
import std;
import mkui;
import :snippets;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

inline auto baseLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("l1"_id, "布局函数描述控件树"),
		label("l2"_id, "窗口持有控件，屏幕保存 View"),
		label("l3"_id, "window[\"a\"_id][\"b\"_id] 逐层检查路径"),
		label("l4"_id, "运行时增删的部分使用 RuntimeList、RuntimeTabs 或 RuntimeGrid"),
		button("btn"_id, "点我看看行为"), labelText("clicks"_id));
}

struct PageBase {
	static constexpr const char* title = "基础：布局和控件访问";
	static constexpr const char* desc = "用 column 声明布局，在成员函数中按 ID 访问控件。";
	static constexpr std::string_view code = snips::kBase;
	decltype(Mk::ui::part(baseLayout())) root{baseLayout()};
	int clicks = 0;

	void configure(Mk::window&) {
		root["btn"_id].onClick([this] { ++clicks; });
		auto& w_clicks = root["clicks"_id];
		w_clicks.name = "点击次数";
		w_clicks.valueFn = [this] { return std::to_string(clicks); };
	}
};

inline auto lifecycleLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		row("buttons"_id).children(button("add"_id, "添加动态叶子"), button("remove"_id, "移除动态叶子")),
		checkBox("hide"_id), labelText("state"_id), labelText("note"_id),
		label("when_text"_id, "（setVisibleFn 控制的文本，mute 时隐藏）"),
		runtimeList("dynamic"_id));
}

struct PageLifecycle {
	static constexpr const char* title = "基础：生命周期";
	static constexpr const char* desc = "wg2 静态树没有全局 Node 状态机；动态叶子通过 RuntimeList opt-in，"
										"setVisibleFn 负责显示/隐藏。";
	static constexpr std::string_view code = snips::kLife;

	decltype(Mk::ui::part(lifecycleLayout())) root{lifecycleLayout()};

	bool mute = false;

	void configure(Mk::window&) {

		auto& w_add = root["buttons"_id]["add"_id];
		w_add.onClick = [this] {
			auto label = std::make_unique<ui::Label<"leaf">>("动态叶子（wg2 RuntimeList 项）");
			ui::AnyWidget any = ui::AnyWidget::own(std::move(label));
			any.idname = "lifeLeaf";
			root["dynamic"_id].add(std::move(any));
		};
		auto& w_remove = root["buttons"_id]["remove"_id];
		w_remove.onClick = [this] { root["dynamic"_id].removeLast(); };
		auto& w_hide = root["hide"_id];
		w_hide.name = "隐藏叶子（setVisibleFn 返回 false）";
		w_hide.checked = &mute;
		auto& w_state = root["state"_id];
		w_state.name = "叶子状态";
		w_state.valueFn = [this] {
			return root["dynamic"_id].size() ? std::string("有叶子") : std::string("无叶子");
		};
		auto& w_note = root["note"_id];
		w_note.name = "说明";
		w_note.value = "勾选：setVisibleFn 控制控件隐藏/恢复。";

		ui::setVisibleFn(root["when_text"_id], [this] { return !mute; });
	}
};

inline auto nestedLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("intro"_id, "布局步骤：hint（计算尺寸）→ draw（求解并递归子节点）"),
		row("row"_id).children(
			column("col"_id).children(sliderF("volume"_id), checkBox("mute"_id)),
			column("rightCol"_id).children(label("right"_id, "H 行右格"))),
		label("note"_id, "布局数据约束：子控件在父容器内，路径访问全程一致。"));
}

struct PageLayout {
	static constexpr const char* title = "布局：行列嵌套";
	static constexpr const char* desc =
		"一行中放入两列。每层布局有自己的 ID，子控件路径从所在区域开始。";
	static constexpr std::string_view code = snips::kLayout;

	decltype(Mk::ui::part(nestedLayout())) root{nestedLayout()};

	float volume = 0.6f;
	bool mute = false;

	void configure(Mk::window&) {

		auto& w_volume = root["row"_id]["col"_id]["volume"_id];
		w_volume.name = "音量";
		w_volume.value = &volume;

		auto& w_mute = root["row"_id]["col"_id]["mute"_id];
		w_mute.name = "静音";
		w_mute.checked = &mute;
	}
};

inline auto splitLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("intro"_id, "分格演示：SplitH 权重分割 / SplitV 垂直分割 / Wrap 换行 / Grid 网格"),
		row("splitH"_id).children(label("sfA"_id, ""), label("sfB"_id, ""), label("sfC"_id, "")),
		column("splitV"_id).children(label("svA"_id, ""), label("svB"_id, "")),
		wrap("wrap"_id, label("wA"_id, ""), label("wB"_id, ""), label("wC"_id, ""), label("wD"_id, "")),
		grid("grid"_id, label("g00"_id, ""), label("g01"_id, ""), label("g02"_id, ""), label("g10"_id, ""), label("g11"_id, ""), label("g12"_id, "")));
}

struct PageSplit {
	static constexpr const char* title = "分格模式";
	static constexpr const char* desc =
		"wg2 SplitH/SplitV 是 HBox/VBox 别名；stretch 与 fixed size 由 setStretch/sizeOf 设置。"
		"Wrap 换行、Grid 固定列网格。";
	static constexpr std::string_view code = snips::kSplit;

	decltype(Mk::ui::part(splitLayout())) root{splitLayout()};

	void configure(Mk::window&) {

		auto& w_sfA = root["splitH"_id]["sfA"_id];
		w_sfA.text = "fixed 160";
		ui::setSizeOverrides(w_sfA, {.fixedW = 160.0f});
		auto& w_sfB = root["splitH"_id]["sfB"_id];
		w_sfB.text = "stretch 1";
		ui::setStretch(w_sfB, 1.0f);
		auto& w_sfC = root["splitH"_id]["sfC"_id];
		w_sfC.text = "stretch 2";
		ui::setStretch(w_sfC, 2.0f);

		auto& w_svA = root["splitV"_id]["svA"_id];
		w_svA.text = "fixed 44";
		ui::setSizeOverrides(w_svA, {.fixedH = 44.0f});
		auto& w_svB = root["splitV"_id]["svB"_id];
		w_svB.text = "VSplit stretch";
		ui::setStretch(w_svB, 1.0f);

		root["wrap"_id]["wA"_id].text = "换行一";
		root["wrap"_id]["wB"_id].text = "换行二（较长项）";
		root["wrap"_id]["wC"_id].text = "换行三";
		root["wrap"_id]["wD"_id].text = "换行四";

		root["grid"_id].cols = 3;
		root["grid"_id]["g00"_id].text = "格 0-0";
		root["grid"_id]["g01"_id].text = "格 0-1";
		root["grid"_id]["g02"_id].text = "格 0-2";
		root["grid"_id]["g10"_id].text = "格 1-0";
		root["grid"_id]["g11"_id].text = "格 1-1";
		root["grid"_id]["g12"_id].text = "格 1-2";
	}
};

inline auto wg2Layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("title"_id, "这是 Mk::wg2 静态树（PageDemo 演示槽内渲染）"),
		row("row"_id).children(button("add"_id, "添加 wg2 动态项"), labelText("count"_id)),
		scroll("listwin"_id, runtimeList("list"_id)));
}

struct PageWg2 {
	static constexpr const char* title = "wg2：静态树 + 动态列表 opt-in";
	static constexpr const char* desc = "静态布局中的滚动区域可以包含动态列表，添加和移除只影响列表中的项目。";
	static constexpr std::string_view code = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        label("title"_id, "这是 Mk::wg2 静态树（PageDemo 演示槽内渲染）"),
        row("row"_id).children(button("add"_id, "添加 wg2 动态项"), labelText("count"_id)),
        scroll("listwin"_id, runtimeList("list"_id)));
}
using View = decltype(layout())::View;)cpp";

	decltype(Mk::ui::part(wg2Layout())) root{wg2Layout()};

	int clicks = 0;

	void configure(Mk::window&) {

		root["row"_id]["count"_id].name = "clicks";
		root["row"_id]["count"_id].valueFn = [this] { return std::to_string(clicks); };

		auto& w_listwin = root["listwin"_id];
		w_listwin.height = 180.0f;
		w_listwin.idname = "wg2:list";

		root["row"_id]["add"_id].onClick = [this] {
			++clicks;
			auto label = std::make_unique<ui::Label<"item">>("wg2 动态项 #" + std::to_string(clicks));
			ui::AnyWidget any = ui::AnyWidget::own(std::move(label));
			any.idname = "wg2item" + std::to_string(clicks);
			root["listwin"_id]["list"_id].add(std::move(any));
		};
	}
};

inline auto wg2CatalogLayout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		separatorText("input_head"_id),
		row("input_row"_id)
			.children(checkBox("check"_id), inputText<32>("text"_id),
					  sliderF("volume"_id)),
		separatorText("display_head"_id),
		row("display_row"_id).children(progressBar("bar"_id), labelText("count"_id)),
		colored("colored"_id, label("color_label"_id, "")),
		tooltip("tip"_id, button("tip_btn"_id, "")),
		scroll("tabwin"_id, tabBar("tabs"_id, tab("tab_a"_id, label("tab_a_text"_id, "")), tab("tab_b"_id, label("tab_b_text"_id, "")))));
}

struct PageWg2Catalog {
	static constexpr const char* title = "wg2：控件巡礼";
	static constexpr const char* desc = "输入、显示、装饰件、页签等控件全部是直接 struct，"
										"经 VBox/HBox/SubWindow 编译期组合，字符串路径访问。";
	static constexpr std::string_view code = R"cpp(auto layout() {
    using namespace Mk::ui;
    return column("root"_id).children(
        separatorText("input_head"_id),
        row("input_row"_id)
            .children(checkBox("check"_id), inputText<32>("text"_id),
                      sliderF("volume"_id)),
        separatorText("display_head"_id),
        row("display_row"_id).children(progressBar("bar"_id), labelText("count"_id)),
        colored("colored"_id, label("color_label"_id, "")),
        tooltip("tip"_id, button("tip_btn"_id, "")),
        scroll("tabwin"_id, tabBar("tabs"_id, tab("tab_a"_id, label("tab_a_text"_id, "")), tab("tab_b"_id, label("tab_b_text"_id, "")))));
}
using View = decltype(layout())::View;)cpp";

	decltype(Mk::ui::part(wg2CatalogLayout())) root{wg2CatalogLayout()};

	int clicks = 0;

	float volume = 0.6f;
	bool checked = false;

	void configure(Mk::window&) {

		root["input_head"_id].name = "输入";
		auto& w_check = root["input_row"_id]["check"_id];
		w_check.name = "静音";
		w_check.checked = &checked;
		auto& w_text = root["input_row"_id]["text"_id];
		w_text.name = "文本";
		w_text.setName("hello wg2");
		auto& w_volume = root["input_row"_id]["volume"_id];
		w_volume.name = "音量";
		w_volume.value = &volume;

		root["display_head"_id].name = "显示";
		root["display_row"_id]["bar"_id].fraction = &volume;
		root["display_row"_id]["count"_id].name = "clicks";
		root["display_row"_id]["count"_id].valueFn = [this] { return std::to_string(clicks); };

		root["colored"_id].color = ui::Vec4(0.4f, 0.9f, 0.6f, 1.0f);
		root["colored"_id]["color_label"_id].text = "Colored 装饰件";

		auto& w_tip_btn = root["tip"_id]["tip_btn"_id];
		w_tip_btn.label = "悬停看提示";
		w_tip_btn.onClick = [this] { ++clicks; };
		root["tip"_id].text = "这是 Tooltip 装饰件";

		auto& w_tabwin = root["tabwin"_id];
		w_tabwin.height = 170.0f;
		w_tabwin.idname = "wg2catalog:tabs";
		root["tabwin"_id]["tabs"_id]["tab_a"_id].title = "页 A";
		root["tabwin"_id]["tabs"_id]["tab_a"_id]["tab_a_text"_id].text = "编译期 Tab A";
		root["tabwin"_id]["tabs"_id]["tab_b"_id].title = "页 B";
		root["tabwin"_id]["tabs"_id]["tab_b"_id]["tab_b_text"_id].text = "编译期 Tab B";
	}
};
} // namespace gallery
