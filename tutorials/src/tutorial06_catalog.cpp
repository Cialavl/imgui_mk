// 教程 06：控件目录巡礼。文档：lessons/lesson-06-widget-catalog.md
// 输入 / 选择 / 显示 / 颜色 / 表格 / 树 / 页签 / 弹窗 一次看全，放进可滚动的子窗口。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <array>
#include <string>
#include <vector>

using namespace Mk::wg2;

namespace {
const char* const kItems[] = {"Alpha", "Beta", "Gamma"};
}

int main() {
	Mk::MainWindow<> mainWindow("教程06：控件目录", 1280, 900);

	bool flag = true, sel = false, popupOpen = false;
	int intVal = 40, combo = 0, radio = 1, listSel = 0;
	float vol = 0.6f, drag = 1.5f, frac = 0.4f;
	std::array<float, 3> rgb{0.85f, 0.35f, 0.25f};
	std::vector<float> plot(64, 0.5f);
	const char* headers[] = {"名称", "数值"};
	std::vector<std::vector<std::string>> rows = {{"alpha", "1"}, {"beta", "2"}};

	VBox<Id("root"),
		SubWindow<Id("catalog"), VBox<Id("list"),
			SeparatorText<Id("secInput")>,
			HBox<Id("rowInput"),
				InputText<Id("txt"), 64>,
				InputInt<Id("int")>,
				SliderF<Id("vol")>,
				DragF<Id("drag")>>,
			SeparatorText<Id("secPick")>,
			HBox<Id("rowPick"),
				CheckBox<Id("flag")>,
				Combo<Id("combo")>,
				RadioGroup<Id("radio")>,
				ListBox<Id("listSel")>>,
			SeparatorText<Id("secShow")>,
			ProgressBar<Id("bar")>,
			PlotLines<Id("plot")>,
			LabelText<Id("frame")>,
			SeparatorText<Id("secColor")>,
			ColorEdit3<Id("rgb")>,
			SeparatorText<Id("secTable")>,
			TextTable<Id("table")>,
			SeparatorText<Id("secTree")>,
			Collapsing<Id("coll"), Label<Id("collText")>>,
			Tree<Id("tree"), Label<Id("treeText")>>,
			SeparatorText<Id("secTab")>,
			TabBar<Id("tabs"),
				Tab<Id("tab1"), Label<Id("tab1Text")>>,
				Tab<Id("tab2"), Label<Id("tab2Text")>>>,
			SeparatorText<Id("secPopup")>,
			Button<Id("openPopup")>,
			Popup<Id("popup"), Label<Id("popupText")>>>>>
		root;

	auto& list = root.at<Id("catalog"), Id("list")>();

	list.at<Id("secInput")>().name = "输入类";
	list.at<Id("rowInput"), Id("txt")>().name = "文本";
	list.at<Id("rowInput"), Id("txt")>().setName("可编辑");
	list.at<Id("rowInput"), Id("int")>().name = "整数";
	list.at<Id("rowInput"), Id("int")>().value = &intVal;
	list.at<Id("rowInput"), Id("vol")>().name = "滑块";
	list.at<Id("rowInput"), Id("vol")>().value = &vol;
	list.at<Id("rowInput"), Id("drag")>().name = "拖拽";
	list.at<Id("rowInput"), Id("drag")>().value = &drag;

	list.at<Id("secPick")>().name = "选择类";
	list.at<Id("rowPick"), Id("flag")>().name = "勾选";
	list.at<Id("rowPick"), Id("flag")>().checked = &flag;
	list.at<Id("rowPick"), Id("combo")>().name = "下拉";
	list.at<Id("rowPick"), Id("combo")>().items = kItems;
	list.at<Id("rowPick"), Id("combo")>().count = 3;
	list.at<Id("rowPick"), Id("combo")>().current = &combo;
	list.at<Id("rowPick"), Id("radio")>().items = kItems;
	list.at<Id("rowPick"), Id("radio")>().count = 3;
	list.at<Id("rowPick"), Id("radio")>().current = &radio;
	list.at<Id("rowPick"), Id("listSel")>().name = "列表";
	list.at<Id("rowPick"), Id("listSel")>().items = kItems;
	list.at<Id("rowPick"), Id("listSel")>().count = 3;
	list.at<Id("rowPick"), Id("listSel")>().current = &listSel;

	list.at<Id("secShow")>().name = "显示类";
	list.at<Id("bar")>().fraction = &frac;
	list.at<Id("bar")>().overlay = "进度";
	list.at<Id("plot")>().name = "曲线";
	list.at<Id("plot")>().values = &plot;
	list.at<Id("frame")>().name = "帧";
	list.at<Id("frame")>().valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

	list.at<Id("secColor")>().name = "颜色";
	list.at<Id("rgb")>().name = "RGB";
	list.at<Id("rgb")>().color = &rgb;

	list.at<Id("secTable")>().name = "表格";
	list.at<Id("table")>().headers = headers;
	list.at<Id("table")>().headerCount = 2;
	list.at<Id("table")>().rows = &rows;
	list.at<Id("table")>().idname = "catalogTable";

	list.at<Id("secTree")>().name = "折叠 / 树";
	list.at<Id("coll")>().title = "折叠面板";
	list.at<Id("coll")>().defaultOpen = true;
	list.at<Id("coll")>().child.text = "展开后的内容";
	list.at<Id("tree")>().title = "树节点";
	list.at<Id("tree")>().defaultOpen = true;
	list.at<Id("tree"), Id("treeText")>().text = "叶子";

	list.at<Id("secTab")>().name = "页签";
	list.at<Id("tabs")>().idname = "catalogTabs";
	list.at<Id("tabs"), Id("tab1")>().title = "第一页";
	list.at<Id("tabs"), Id("tab1"), Id("tab1Text")>().text = "第一页的内容";
	list.at<Id("tabs"), Id("tab2")>().title = "第二页";
	list.at<Id("tabs"), Id("tab2"), Id("tab2Text")>().text = "第二页的内容";

	list.at<Id("secPopup")>().name = "弹窗";
	list.at<Id("openPopup")>().label = "打开弹窗";
	list.at<Id("openPopup")>().onClick = [&] { popupOpen = true; };
	list.at<Id("popup")>().idname = "catalogPopup";
	list.at<Id("popup")>().open = &popupOpen;
	list.at<Id("popup"), Id("popupText")>().text = "这是一个普通弹窗";

	root.at<Id("catalog")>().idname = "catalogScroll";
	root.at<Id("catalog")>().height = 720.0f;
	root.at<Id("catalog")>().border = true;

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
