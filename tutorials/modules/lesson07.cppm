// 教程 07：布局系统。文档：lessons/lesson-07-layout.md
// VBox / HBox / Grid / Wrap / Overlay；尺寸覆盖（fixed / min / max / stretch）与外边距。
//
// 模块化（新框架 API）：原 .state.size / .state.stretch 改为 sizeOf() / setStretch()。
export module mkui_tutorial.lesson07;

import std;
import mkui;

using namespace Mk::wg2;

export int run() {
	Mk::MainWindow<> mainWindow("教程07：布局", 1280, 800);

	VBox<Id("root"),
		Label<Id("note1")>,
		HBox<Id("rowA"), Button<Id("fixedBtn")>, Button<Id("stretchBtn")>>,
		Label<Id("note2")>,
		HBox<Id("rowB"), Button<Id("s1")>, Button<Id("s2")>>,
		Label<Id("note3")>,
		Grid<Id("grid"),
			Button<Id("g0")>, Button<Id("g1")>,
			Button<Id("g2")>, Button<Id("g3")>>,
		Label<Id("note4")>,
		Wrap<Id("wrap"),
			Button<Id("w0")>, Button<Id("w1")>, Button<Id("w2")>,
			Button<Id("w3")>, Button<Id("w4")>>,
		Label<Id("note5")>,
		Overlay<Id("ov"),
			Label<Id("ovText")>,
			Offset<Id("ovOff"), Button<Id("ovBtn")>>>>
		root;

	root.at<Id("note1")>().text = "HBox：固定宽 220 + 剩余空间给 stretch";
	root.at<Id("rowA"), Id("fixedBtn")>().label = "固定 220";
	sizeOf(root.at<Id("rowA"), Id("fixedBtn")>()).fixedW = 220.0f;   // 原 .state.size.fixedW
	root.at<Id("rowA"), Id("stretchBtn")>().label = "占领剩余宽度";
	setStretch(root.at<Id("rowA"), Id("stretchBtn")>(), 1.0f);        // 原 .state.stretch

	root.at<Id("note2")>().text = "HBox：1 : 2 的伸缩比例";
	root.at<Id("rowB"), Id("s1")>().label = "1 份";
	setStretch(root.at<Id("rowB"), Id("s1")>(), 1.0f);
	root.at<Id("rowB"), Id("s2")>().label = "2 份";
	setStretch(root.at<Id("rowB"), Id("s2")>(), 2.0f);

	root.at<Id("note3")>().text = "Grid：两列，行高取该行最大子项";
	root.at<Id("grid")>().cols = 2;
	root.at<Id("grid")>().spacing = 10.0f;
	root.at<Id("grid"), Id("g0")>().label = "(0,0)";
	root.at<Id("grid"), Id("g1")>().label = "(0,1)";
	root.at<Id("grid"), Id("g2")>().label = "(1,0)";
	root.at<Id("grid"), Id("g3")>().label = "(1,1)";

	root.at<Id("note4")>().text = "Wrap：宽度不够自动换行（拖窄窗口试试）";
	root.at<Id("wrap")>().spacing = 8.0f;
	root.at<Id("wrap"), Id("w0")>().label = "项 0";
	root.at<Id("wrap"), Id("w1")>().label = "项 1";
	root.at<Id("wrap"), Id("w2")>().label = "项 2";
	root.at<Id("wrap"), Id("w3")>().label = "项 3";
	root.at<Id("wrap"), Id("w4")>().label = "项 4";

	root.at<Id("note5")>().text = "Overlay：叠放，用 Offset 把按钮往右下挪 8em / 1.2em";
	root.at<Id("ov"), Id("ovText")>().text = "底层文本（被按钮盖住的是它）";
	root.at<Id("ov"), Id("ovOff")>().dxEm = 8.0f;
	root.at<Id("ov"), Id("ovOff")>().dyEm = 1.2f;
	root.at<Id("ov"), Id("ovOff")>().child.label = "浮在上层的按钮";

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
