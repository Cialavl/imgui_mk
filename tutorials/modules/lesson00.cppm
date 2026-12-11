// 教程 00：最小窗口。文档：lessons/lesson-00-setup-first-window.md
// 运行后看到一个窗口，帧数在跳——证明"每帧回调 + 框架控件"在工作。点 X 即退出。
//
// 模块化：本文件是模块接口单元（export module mkui_tutorial.lesson00）；
// 可执行目标的启动 TU（src/tutorial00_first_window.cpp）只负责 import 本模块并调用 run()。

export module mkui_tutorial.lesson00;

import std;
import mkui;

using namespace Mk::wg2;

export int run() {
	// §0.3 构造即注册：创建窗口 + 独立 ImGui 上下文 + 中文字体，并注册进全局引擎（§0.4）
	Mk::MainWindow<> mainWindow("我的第一个 mkui 窗口", 1280, 800);

	// §0.5 界面 = wg2 静态树：结构写一次，值用 valueFn 每帧拉取
	VBox<Id("root"),
		Label<Id("title")>,
		LabelText<Id("frames")>>
		root;
	root.at<Id("title")>().text = "你好，mkui —— 这是框架画出来的界面";
	root.at<Id("frames")>().name = "运行帧数";
	root.at<Id("frames")>().valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

	// 树挂到窗口中央：窗口每帧自动 layout，应用侧零布局调用
	mainWindow.setCentralWidget(root);

	// §0.3 引擎循环：驱动所有已注册窗口，全部关闭后才返回
	Mk::mkui<Mk::window>::run();
	return 0;
}
