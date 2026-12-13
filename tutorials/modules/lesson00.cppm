// 教程 00：最小窗口。文档：lessons/lesson-00-setup-first-window.md
// 运行后看到一个窗口，帧数在跳——证明"每帧回调 + 框架控件"在工作。点 X 即退出。
//
// 模块化：本文件是模块接口单元（export module mkui_tutorial.lesson00）；
// 可执行目标的启动 TU（src/tutorial00_first_window.cpp）只负责 import 本模块并调用 run()。

export module mkui_tutorial.lesson00;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace Lesson00UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("title"_id, ""),
		labelText("frames"_id));
}
using View = decltype(layout())::View;
}

struct Lesson00 {
	// §0.5 界面 = wg2 静态树：结构写一次，值用 valueFn 每帧拉取
	Lesson00UI::View window;

	explicit Lesson00(Mk::window& win) : window(win.mountLayout(Lesson00UI::layout())) {
		auto& mainWindow = win;
		mainWindow.setContinuousRendering(true);
		window["title"_id].text = "你好，mkui —— 这是框架画出来的界面";
		window["frames"_id].name = "运行帧数";
		window["frames"_id].valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson00>("我的第一个 mkui 窗口", 1280, 800);
	screen.show();
	return engine.run();
}
