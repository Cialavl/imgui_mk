// 教程 09：多窗口与共享状态。文档：lessons/lesson-09-multi-window.md
// 主窗口 + 检查器子窗口（mountChild：父关随关、子 X 只隐藏），共享状态经引擎注册表联动。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <string>

using namespace Mk::wg2;

// 共享状态：主窗口构造时创建并注册进引擎，任何窗口都能取到同一实例
struct AppState {
	int clicks = 0;
	float volume = 0.5f;
};

int main() {
	Mk::MainWindow<Mk::window, AppState> mainWindow("教程09：多窗口", 1100, 800);
	AppState& s = mainWindow.state<AppState>();

	VBox<Id("root"),
		Label<Id("intro")>,
		LabelText<Id("stats")>,
		Button<Id("count")>,
		SliderF<Id("vol")>>
		root;

	root.at<Id("intro")>().text = "关闭主窗口会带着检查器一起退出；检查器点 X 只是隐藏";
	root.at<Id("stats")>().name = "主窗口统计";
	root.at<Id("stats")>().valueFn = [&] {
		return "帧 " + std::to_string(mainWindow.frameIndex()) + " | 点击 " + std::to_string(s.clicks)
			+ " | 音量 " + std::to_string(static_cast<int>(s.volume * 100.0f)) + "%";
	};
	root.at<Id("count")>().label = "计数（检查器里同步看得到）";
	root.at<Id("count")>().onClick = [&] { ++s.clicks; };
	root.at<Id("vol")>().name = "音量（共享状态）";
	root.at<Id("vol")>().value = &s.volume;

	// —— 检查器子窗口：独立上下文，同一份共享状态 ——
	Mk::window inspector("检查器", 460, 640);
	AppState& is = Mk::mkui<Mk::window>::RegistrationWindow().state<AppState>();

	VBox<Id("ins"), Label<Id("insTitle")>, LabelText<Id("insStats")>, ProgressBar<Id("insBar")>>
		ins;
	ins.at<Id("insTitle")>().text = "检查器：读取同一份 AppState";
	ins.at<Id("insStats")>().name = "状态";
	ins.at<Id("insStats")>().valueFn = [&] {
		return "点击 " + std::to_string(is.clicks) + " 次；本窗口帧 " + std::to_string(inspector.frameIndex());
	};
	ins.at<Id("insBar")>().fraction = &is.volume;
	ins.at<Id("insBar")>().overlay = "音量";

	inspector.setCentralWidget(ins);
	inspector.setCloseHides(true);       // 检查器点 X 只隐藏，不退出程序

	mainWindow.mountChild(inspector);    // 主窗口关闭时检查器随之一并退出

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
