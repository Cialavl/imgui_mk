// 教程 07：布局系统。文档：lessons/lesson-07-layout.md
// VBox / HBox / Grid / Wrap / Overlay；尺寸覆盖（fixed / min / max / stretch）与外边距。
//
// 模块化（新框架 API）：原 .state.size / .state.stretch 改为 setSizeOverrides() / setStretch()。
export module mkui_tutorial.lesson07;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace Lesson07UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("note1"_id, ""),
		row("rowA"_id).children(
			button("fixedBtn"_id, ""),
			button("stretchBtn"_id, "")),
		label("note2"_id, ""),
		row("rowB"_id).children(
			button("s1"_id, ""),
			button("s2"_id, "")),
		label("note3"_id, ""),
		grid("grid"_id, button("g0"_id, ""), button("g1"_id, ""), button("g2"_id, ""),
			button("g3"_id, "")),
		label("note4"_id, ""),
		wrap("wrap"_id, button("w0"_id, ""), button("w1"_id, ""), button("w2"_id, ""),
			button("w3"_id, ""), button("w4"_id, "")),
		label("note5"_id, ""),
		overlay("ov"_id).children(
			label("ovText"_id, ""),
			offset("ovOff"_id, button("ovBtn"_id, ""))));
}
using View = decltype(layout())::View;
}

struct Lesson07 {
	Lesson07UI::View window;

	explicit Lesson07(Mk::window& win) : window(win.mountLayout(Lesson07UI::layout())) {
		window["note1"_id].text = "HBox：固定宽 220 + 剩余空间给 stretch";
		window["rowA"_id]["fixedBtn"_id].label = "固定 220";
		setSizeOverrides(window["rowA"_id]["fixedBtn"_id], {.fixedW = 220.0f});   // 原 .state.size.fixedW
		window["rowA"_id]["stretchBtn"_id].label = "占领剩余宽度";
		setStretch(window["rowA"_id]["stretchBtn"_id], 1.0f);        // 原 .state.stretch

		window["note2"_id].text = "HBox：1 : 2 的伸缩比例";
		window["rowB"_id]["s1"_id].label = "1 份";
		setStretch(window["rowB"_id]["s1"_id], 1.0f);
		window["rowB"_id]["s2"_id].label = "2 份";
		setStretch(window["rowB"_id]["s2"_id], 2.0f);

		window["note3"_id].text = "Grid：两列，行高取该行最大子项";
		window["grid"_id].cols = 2;
		window["grid"_id].spacing = 10.0f;
		window["grid"_id]["g0"_id].label = "(0,0)";
		window["grid"_id]["g1"_id].label = "(0,1)";
		window["grid"_id]["g2"_id].label = "(1,0)";
		window["grid"_id]["g3"_id].label = "(1,1)";

		window["note4"_id].text = "Wrap：宽度不够自动换行（拖窄窗口试试）";
		window["wrap"_id].spacing = 8.0f;
		window["wrap"_id]["w0"_id].label = "项 0";
		window["wrap"_id]["w1"_id].label = "项 1";
		window["wrap"_id]["w2"_id].label = "项 2";
		window["wrap"_id]["w3"_id].label = "项 3";
		window["wrap"_id]["w4"_id].label = "项 4";

		window["note5"_id].text = "Overlay：叠放，用 Offset 把按钮往右下挪 8em / 1.2em";
		window["ov"_id]["ovText"_id].text = "底层文本（被按钮盖住的是它）";
		window["ov"_id]["ovOff"_id].dxEm = 8.0f;
		window["ov"_id]["ovOff"_id].dyEm = 1.2f;
		window["ov"_id]["ovOff"_id].child.label = "浮在上层的按钮";
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson07>("教程07：布局", 1280, 800);
	screen.show();
	return engine.run();
}
