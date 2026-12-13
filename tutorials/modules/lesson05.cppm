// 教程 05：组合与装饰件。文档：lessons/lesson-05-combinators.md
// setEnabled（禁用）/ setVisibleFn（整段显隐）/ ItemWidth（定宽）/ Indent+Colored+Tooltip 嵌套 /
// EllipsisLabel（路径省略）。
//
// 模块化（新框架 API）：When 删除后改 setVisibleFn；禁用改 setEnabled；ImVec4 → Vec4。
export module mkui_tutorial.lesson05;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace Lesson05UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		separatorText("sec1"_id),
		row("row1"_id).children(
			checkBox("mute"_id),
			checkBox("admin"_id),
			sliderF("vol"_id)),
		textColored("dangerText"_id),
		separatorText("sec2"_id),
		row("row2"_id).children(
			button("btnA"_id, ""),
			button("btnB"_id, "")),
		labelText("ltA"_id),
		labelText("ltB"_id),
		itemWidth("iw"_id, inputText<64>("iwIn"_id)),
		tooltip("tip"_id, colored("col"_id, indent("ind"_id, label("nested"_id, "")))),
		ellipsisLabel("path"_id),
		dragF("advDrag"_id),
		labelText("ltFrame"_id));
}
using View = decltype(layout())::View;
}

struct Lesson05 {
	bool mute = false, showAdvanced = false, isAdmin = false;
	float volume = 0.6f, dragV = 1.0f;
	int clicksA = 0, clicksB = 0;
	const std::string longPath =
		"C:\\Examples\\Documents\\projects\\very\\deep\\dir\\file.txt";
	// 原 When<danger> / When<adv> 包装删除：子控件直接进树，显隐用 setVisibleFn
	Lesson05UI::View window;

	explicit Lesson05(Mk::window& win) : window(win.mountLayout(Lesson05UI::layout())) {
		auto& mainWindow = win;
		window["sec1"_id].name = "disabled vs 显隐";
		window["row1"_id]["mute"_id].name = "静音";
		window["row1"_id]["mute"_id].checked = &mute;
		window["row1"_id]["admin"_id].name = "管理员模式";
		window["row1"_id]["admin"_id].checked = &isAdmin;
		window["row1"_id]["vol"_id].name = "音量（静音时禁用，仍渲染）";
		window["row1"_id]["vol"_id].value = &volume;

		window["dangerText"_id].text = "危险操作：仅管理员可见（setVisibleFn 整段隐藏）";
		window["dangerText"_id].color = Vec4(0.9f, 0.4f, 0.4f, 1.0f);

		window["sec2"_id].name = "装饰件嵌套";
		window["row2"_id]["btnA"_id].label = "确认 A";
		window["row2"_id]["btnA"_id].onClick = [&] { ++clicksA; };
		window["row2"_id]["btnB"_id].label = "确认 B";
		window["row2"_id]["btnB"_id].onClick = [&] { ++clicksB; };
		window["ltA"_id].name = "A 点击";
		window["ltA"_id].valueFn = [&] { return std::to_string(clicksA); };
		window["ltB"_id].name = "B 点击";
		window["ltB"_id].valueFn = [&] { return std::to_string(clicksB); };

		window["iw"_id].width = 220.0f;
		window["iw"_id].child.name = "定宽 220";
		window["iw"_id].child.setName("A");

		// 装饰件是单子容器：逐层 child 取下去（tip → colored → indent → label）
		auto& tip = window["tip"_id];
		tip.text = "三层嵌套：colored+indent+tooltip";
		auto& colored = tip.child;
		colored.color = Vec4(0.4f, 0.9f, 0.6f, 1.0f);
		auto& indent = colored.child;
		indent.amount = 24.0f;
		indent.child.text = "悬停我可看提示：colored+indent+tooltip";

		window["path"_id].text = longPath;

		window["advDrag"_id].name = "高级参数";
		window["advDrag"_id].value = &dragV;

		window["ltFrame"_id].name = "帧";
		window["ltFrame"_id].valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };
		setVisibleFn(window["dangerText"_id], [&] { return isAdmin; });
		setVisibleFn(window["advDrag"_id], [&] { return showAdvanced; });
		window["row1"_id]["mute"_id].onChange = [&](bool v) {
			setEnabled(window["row1"_id]["vol"_id], !v);   // 原 .state.enabled
		};
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson05>("教程05：组合与装饰件", 1280, 800);
	screen.show();
	return engine.run();
}
