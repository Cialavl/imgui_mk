// 教程 02：立即模式与每帧 UI。文档：lessons/lesson-02-immediate-mode.md
// 四个实验区：计数器 / 条件渲染 / 正弦驱动 / 输入缓冲——状态全部外置。
//
// 模块化（新框架 API）：条件渲染从 When 改为 setVisibleFn（谓词每帧求值）。
export module mkui_tutorial.lesson02;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace Lesson02UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		labelText("frames"_id),
		separatorText("sep1"_id),
		row("counter"_id).children(
			button("click"_id, ""),
			labelText("clicks"_id)),
		separatorText("sep2"_id),
		checkBox("toggle"_id),
		label("cond"_id, ""),
		separatorText("sep3"_id),
		progressBar("bar"_id),
		separatorText("sep4"_id),
		inputText<128>("edit"_id),
		labelText("echo"_id));
}
using View = decltype(layout())::View;
}

struct Lesson02 {
	// §2.2 状态外置：定义为屏幕成员 —— 本课唯一的规矩
	int clicks = 0;
	bool showText = true;
	float anim = 0.0f;
	Lesson02UI::View window;

	explicit Lesson02(Mk::window& win) : window(win.mountLayout(Lesson02UI::layout())) {
		auto& mainWindow = win;
		window["frames"_id].name = "帧";
		window["frames"_id].valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

		window["sep1"_id].name = "§2.5-1 计数器：只有点击的那一帧才回调";
		window["counter"_id]["click"_id].label = "点我";
		window["counter"_id]["click"_id].onClick = [&] { ++clicks; };
		window["counter"_id]["clicks"_id].name = "点击次数";
		window["counter"_id]["clicks"_id].valueFn = [&] { return std::to_string(clicks); };

		window["sep2"_id].name = "§2.5-2 条件渲染：setVisibleFn 决定这一帧控件是否存在";
		window["toggle"_id].name = "显示下面这行文本";
		window["toggle"_id].checked = &showText;
		window["cond"_id].text = "我存在与否由每帧的 setVisibleFn 决定";

		window["sep3"_id].name = "§2.5-3 正弦驱动：没人更新它，它自己会动";
		window["bar"_id].fractionFn = [&] {
			return 0.5f + 0.5f * std::sin(static_cast<float>(mainWindow.frameIndex()) * 0.05f);
		};
		window["bar"_id].overlay = "自动动画";

		window["sep4"_id].name = "§2.5-4 输入缓冲：状态在你手里，跨帧保留";
		window["edit"_id].name = "可编辑";
		window["edit"_id].setName("初始内容（可编辑）");
		window["echo"_id].name = "缓冲区内容";
		window["echo"_id].valueFn = [&] { return std::string(window["edit"_id].c_str()); };

		// 拉取式显隐：原 When::showFn 的等价写法
		setVisibleFn(window["cond"_id], [&] { return showText; });
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson02>("教程02：立即模式", 1280, 800);
	screen.show();
	return engine.run();
}
