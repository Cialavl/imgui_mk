// 教程 05：组合与装饰件。文档：lessons/lesson-05-combinators.md
// enabled（禁用）/ When（整段显隐）/ ItemWidth（定宽）/ Indent+Colored+Tooltip 嵌套 /
// EllipsisLabel（路径省略）。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <string>

using namespace Mk::wg2;

int main() {
	Mk::MainWindow<> mainWindow("教程05：组合与装饰件", 1280, 800);

	bool mute = false, showAdvanced = false, isAdmin = false;
	float volume = 0.6f, dragV = 1.0f;
	int clicksA = 0, clicksB = 0;
	const std::string longPath =
		"C:\\Users\\someone\\Documents\\projects\\very\\deep\\dir\\file.txt";

	VBox<Id("root"),
		SeparatorText<Id("sec1")>,
		HBox<Id("row1"),
			CheckBox<Id("mute")>,
			CheckBox<Id("admin")>,
			SliderF<Id("vol")>>,
		When<Id("danger"), TextColored<Id("dangerText")>>,
		SeparatorText<Id("sec2")>,
		HBox<Id("row2"), Button<Id("btnA")>, Button<Id("btnB")>>,
		LabelText<Id("ltA")>,
		LabelText<Id("ltB")>,
		ItemWidth<Id("iw"), InputText<Id("iwIn"), 64>>,
		Tooltip<Id("tip"), Colored<Id("col"), Indent<Id("ind"), Label<Id("nested")>>>>,
		EllipsisLabel<Id("path")>,
		When<Id("adv"), DragF<Id("advDrag")>>,
		LabelText<Id("ltFrame")>>
		root;

	root.at<Id("sec1")>().name = "disabled vs when";
	root.at<Id("row1"), Id("mute")>().name = "静音";
	root.at<Id("row1"), Id("mute")>().checked = &mute;
	root.at<Id("row1"), Id("admin")>().name = "管理员模式";
	root.at<Id("row1"), Id("admin")>().checked = &isAdmin;
	root.at<Id("row1"), Id("vol")>().name = "音量（静音时禁用，仍渲染）";
	root.at<Id("row1"), Id("vol")>().value = &volume;

	root.at<Id("danger")>().child.text = "危险操作：仅管理员可见（When 整段隐藏）";
	root.at<Id("danger")>().child.color = ImVec4(0.9f, 0.4f, 0.4f, 1.0f);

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
	colored.color = ImVec4(0.4f, 0.9f, 0.6f, 1.0f);
	auto& indent = colored.child;
	indent.amount = 24.0f;
	indent.child.text = "悬停我可看提示：colored+indent+tooltip";

	root.at<Id("path")>().text = longPath;

	root.at<Id("adv")>().child.name = "高级参数";
	root.at<Id("adv")>().child.value = &dragV;

	root.at<Id("ltFrame")>().name = "帧";
	root.at<Id("ltFrame")>().valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };
	root.at<Id("danger")>().showFn = [&] { return isAdmin; };
	root.at<Id("adv")>().showFn = [&] { return showAdvanced; };
	root.at<Id("row1"), Id("mute")>().onChange = [&](bool v) {
		root.at<Id("row1"), Id("vol")>().state.enabled = !v;
	};

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
