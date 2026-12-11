// 教程 05：组合与装饰件。文档：lessons/lesson-05-combinators.md
// setEnabled（禁用）/ setVisibleFn（整段显隐）/ ItemWidth（定宽）/ Indent+Colored+Tooltip 嵌套 /
// EllipsisLabel（路径省略）。
//
// 模块化（新框架 API）：When 删除后改 setVisibleFn；禁用改 setEnabled；ImVec4 → Vec4。
export module mkui_tutorial.lesson05;

import std;
import mkui;

using namespace Mk::wg2;

export int run() {
	Mk::MainWindow<> mainWindow("教程05：组合与装饰件", 1280, 800);

	bool mute = false, showAdvanced = false, isAdmin = false;
	float volume = 0.6f, dragV = 1.0f;
	int clicksA = 0, clicksB = 0;
	const std::string longPath =
		"C:\\Examples\\Documents\\projects\\very\\deep\\dir\\file.txt";

	// 原 When<danger> / When<adv> 包装删除：子控件直接进树，显隐用 setVisibleFn
	VBox<Id("root"),
		SeparatorText<Id("sec1")>,
		HBox<Id("row1"),
			CheckBox<Id("mute")>,
			CheckBox<Id("admin")>,
			SliderF<Id("vol")>>,
		TextColored<Id("dangerText")>,
		SeparatorText<Id("sec2")>,
		HBox<Id("row2"), Button<Id("btnA")>, Button<Id("btnB")>>,
		LabelText<Id("ltA")>,
		LabelText<Id("ltB")>,
		ItemWidth<Id("iw"), InputText<Id("iwIn"), 64>>,
		Tooltip<Id("tip"), Colored<Id("col"), Indent<Id("ind"), Label<Id("nested")>>>>,
		EllipsisLabel<Id("path")>,
		DragF<Id("advDrag")>,
		LabelText<Id("ltFrame")>>
		root;

	root.at<Id("sec1")>().name = "disabled vs 显隐";
	root.at<Id("row1"), Id("mute")>().name = "静音";
	root.at<Id("row1"), Id("mute")>().checked = &mute;
	root.at<Id("row1"), Id("admin")>().name = "管理员模式";
	root.at<Id("row1"), Id("admin")>().checked = &isAdmin;
	root.at<Id("row1"), Id("vol")>().name = "音量（静音时禁用，仍渲染）";
	root.at<Id("row1"), Id("vol")>().value = &volume;

	root.at<Id("dangerText")>().text = "危险操作：仅管理员可见（setVisibleFn 整段隐藏）";
	root.at<Id("dangerText")>().color = Vec4(0.9f, 0.4f, 0.4f, 1.0f);

	root.at<Id("sec2")>().name = "装饰件嵌套";
	root.at<Id("row2"), Id("btnA")>().label = "确认 A";
	root.at<Id("row2"), Id("btnA")>().onClick = [&] { ++clicksA; };
	root.at<Id("row2"), Id("btnB")>().label = "确认 B";
	root.at<Id("row2"), Id("btnB")>().onClick = [&] { ++clicksB; };
	root.at<Id("ltA")>().name = "A 点击";
	root.at<Id("ltA")>().valueFn = [&] { return std::to_string(clicksA); };
	root.at<Id("ltB")>().name = "B 点击";
	root.at<Id("ltB")>().valueFn = [&] { return std::to_string(clicksB); };

	root.at<Id("iw")>().width = 220.0f;
	root.at<Id("iw")>().child.name = "定宽 220";
	root.at<Id("iw")>().child.setName("A");

	// 装饰件是单子容器：逐层 child 取下去（tip → colored → indent → label）
	auto& tip = root.at<Id("tip")>();
	tip.text = "三层嵌套：colored+indent+tooltip";
	auto& colored = tip.child;
	colored.color = Vec4(0.4f, 0.9f, 0.6f, 1.0f);
	auto& indent = colored.child;
	indent.amount = 24.0f;
	indent.child.text = "悬停我可看提示：colored+indent+tooltip";

	root.at<Id("path")>().text = longPath;

	root.at<Id("advDrag")>().name = "高级参数";
	root.at<Id("advDrag")>().value = &dragV;

	root.at<Id("ltFrame")>().name = "帧";
	root.at<Id("ltFrame")>().valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };
	setVisibleFn(root.at<Id("dangerText")>(), [&] { return isAdmin; });
	setVisibleFn(root.at<Id("advDrag")>(), [&] { return showAdvanced; });
	root.at<Id("row1"), Id("mute")>().onChange = [&](bool v) {
		setEnabled(root.at<Id("row1"), Id("vol")>(), !v);   // 原 .state.enabled
	};

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
