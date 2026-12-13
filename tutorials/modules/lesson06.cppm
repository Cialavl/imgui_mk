// 教程 06：控件目录巡礼。文档：lessons/lesson-06-widget-catalog.md
// 输入 / 选择 / 显示 / 颜色 / 表格 / 树 / 页签 / 弹窗 一次看全，放进可滚动的子窗口。
//
// 模块化（新框架 API）：Popup::open 是 bool 值（请求打开，绘制时消费），不再是外置 bool*；
// 其余控件成员名保持不变。
export module mkui_tutorial.lesson06;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace {
const char* const kItems[] = {"Alpha", "Beta", "Gamma"};
}

namespace Lesson06UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		scroll("catalog"_id, column("list"_id).children(
			separatorText("secInput"_id),
			row("rowInput"_id).children(
				inputText<64>("txt"_id),
				inputInt("int"_id),
				sliderF("vol"_id),
				dragF("drag"_id)),
			separatorText("secPick"_id),
			row("rowPick"_id).children(
				checkBox("flag"_id),
				combo("combo"_id),
				radioGroup("radio"_id),
				listBox("listSel"_id)),
			separatorText("secShow"_id),
			progressBar("bar"_id),
			plotLines("plot"_id),
			labelText("frame"_id),
			separatorText("secColor"_id),
			colorEdit3("rgb"_id),
			separatorText("secTable"_id),
			textTable("table"_id),
			separatorText("secTree"_id),
			collapsing("coll"_id, label("collText"_id, "")),
			tree("tree"_id, label("treeText"_id, "")),
			separatorText("secTab"_id),
			tabBar("tabs"_id,
				tab("tab1"_id, label("tab1Text"_id, "")),
				tab("tab2"_id, label("tab2Text"_id, ""))),
			separatorText("secPopup"_id),
			button("openPopup"_id, ""),
			popup("popup"_id, label("popupText"_id, "")))));
}
using View = decltype(layout())::View;
}

struct Lesson06 {
	bool flag = true, sel = false;
	int intVal = 40, combo = 0, radio = 1, listSel = 0;
	float vol = 0.6f, drag = 1.5f, frac = 0.4f;
	std::array<float, 3> rgb{0.85f, 0.35f, 0.25f};
	std::vector<float> plot = std::vector<float>(64, 0.5f);
	const char* headers[2] = {"名称", "数值"};
	std::vector<std::vector<std::string>> rows = {{"alpha", "1"}, {"beta", "2"}};
	Lesson06UI::View window;

	explicit Lesson06(Mk::window& win) : window(win.mountLayout(Lesson06UI::layout())) {
		auto& mainWindow = win;
		auto& list = window["catalog"_id]["list"_id];
		auto& popup = list["popup"_id];

		list["secInput"_id].name = "输入类";
		list["rowInput"_id]["txt"_id].name = "文本";
		list["rowInput"_id]["txt"_id].setName("可编辑");
		list["rowInput"_id]["int"_id].name = "整数";
		list["rowInput"_id]["int"_id].value = &intVal;
		list["rowInput"_id]["vol"_id].name = "滑块";
		list["rowInput"_id]["vol"_id].value = &vol;
		list["rowInput"_id]["drag"_id].name = "拖拽";
		list["rowInput"_id]["drag"_id].value = &drag;

		list["secPick"_id].name = "选择类";
		list["rowPick"_id]["flag"_id].name = "勾选";
		list["rowPick"_id]["flag"_id].checked = &flag;
		list["rowPick"_id]["combo"_id].name = "下拉";
		list["rowPick"_id]["combo"_id].items = kItems;
		list["rowPick"_id]["combo"_id].count = 3;
		list["rowPick"_id]["combo"_id].current = &combo;
		list["rowPick"_id]["radio"_id].items = kItems;
		list["rowPick"_id]["radio"_id].count = 3;
		list["rowPick"_id]["radio"_id].current = &radio;
		list["rowPick"_id]["listSel"_id].name = "列表";
		list["rowPick"_id]["listSel"_id].items = kItems;
		list["rowPick"_id]["listSel"_id].count = 3;
		list["rowPick"_id]["listSel"_id].current = &listSel;

		list["secShow"_id].name = "显示类";
		list["bar"_id].fraction = &frac;
		list["bar"_id].overlay = "进度";
		list["plot"_id].name = "曲线";
		list["plot"_id].values = &plot;
		list["frame"_id].name = "帧";
		list["frame"_id].valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

		list["secColor"_id].name = "颜色";
		list["rgb"_id].name = "RGB";
		list["rgb"_id].color = &rgb;

		list["secTable"_id].name = "表格";
		list["table"_id].headers = headers;
		list["table"_id].headerCount = 2;
		list["table"_id].rows = &rows;
		list["table"_id].idname = "catalogTable";

		list["secTree"_id].name = "折叠 / 树";
		list["coll"_id].title = "折叠面板";
		list["coll"_id].defaultOpen = true;
		list["coll"_id].child.text = "展开后的内容";
		list["tree"_id].title = "树节点";
		list["tree"_id].defaultOpen = true;
		list["tree"_id]["treeText"_id].text = "叶子";

		list["secTab"_id].name = "页签";
		list["tabs"_id].idname = "catalogTabs";
		list["tabs"_id]["tab1"_id].title = "第一页";
		list["tabs"_id]["tab1"_id]["tab1Text"_id].text = "第一页的内容";
		list["tabs"_id]["tab2"_id].title = "第二页";
		list["tabs"_id]["tab2"_id]["tab2Text"_id].text = "第二页的内容";

		list["secPopup"_id].name = "弹窗";
		list["openPopup"_id].label = "打开弹窗";
		list["openPopup"_id].onClick = [&] { popup.open = true; };   // 请求打开（open 是 bool 值）
		popup.idname = "catalogPopup";
		list["popup"_id]["popupText"_id].text = "这是一个普通弹窗";

		window["catalog"_id].idname = "catalogScroll";
		window["catalog"_id].height = 720.0f;
		window["catalog"_id].border = true;
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson06>("教程06：控件目录", 1280, 900);
	screen.show();
	return engine.run();
}
