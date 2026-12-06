// 教程 02：立即模式与每帧 UI。文档：lessons/lesson-02-immediate-mode.md
// 四个实验区：计数器 / 条件渲染 / 正弦驱动 / 输入缓冲——状态全部外置。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <cmath>
#include <string>

using namespace Mk::wg2;

int main() {
	Mk::MainWindow<> mainWindow("教程02：立即模式", 1280, 800);

	// §2.2 状态外置：定义在回调之外、活过 run() —— 本课唯一的规矩
	int clicks = 0;
	bool showText = true;
	float anim = 0.0f;

	VBox<Id("root"),
		LabelText<Id("frames")>,
		SeparatorText<Id("sep1")>,
		HBox<Id("counter"), Button<Id("click")>, LabelText<Id("clicks")>>,
		SeparatorText<Id("sep2")>,
		CheckBox<Id("toggle")>,
		When<Id("when"), Label<Id("cond")>>,
		SeparatorText<Id("sep3")>,
		ProgressBar<Id("bar")>,
		SeparatorText<Id("sep4")>,
		InputText<Id("edit"), 128>,
		LabelText<Id("echo")>>
		root;

	root.at<Id("frames")>().name = "帧";
	root.at<Id("frames")>().valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

	root.at<Id("sep1")>().name = "§2.5-1 计数器：只有点击的那一帧才回调";
	root.at<Id("counter"), Id("click")>().label = "点我";
	root.at<Id("counter"), Id("click")>().onClick = [&] { ++clicks; };
	root.at<Id("counter"), Id("clicks")>().name = "点击次数";
	root.at<Id("counter"), Id("clicks")>().valueFn = [&] { return std::to_string(clicks); };

	root.at<Id("sep2")>().name = "§2.5-2 条件渲染：When 决定这一帧控件是否存在";
	root.at<Id("toggle")>().name = "显示下面这行文本";
	root.at<Id("toggle")>().checked = &showText;
	root.at<Id("when")>().child.text = "我存在与否由每帧的 When 决定";

	root.at<Id("sep3")>().name = "§2.5-3 正弦驱动：没人更新它，它自己会动";
	root.at<Id("bar")>().fractionFn = [&] {
		return 0.5f + 0.5f * std::sin(static_cast<float>(mainWindow.frameIndex()) * 0.05f);
	};
	root.at<Id("bar")>().overlay = "自动动画";

	root.at<Id("sep4")>().name = "§2.5-4 输入缓冲：状态在你手里，跨帧保留";
	root.at<Id("edit")>().name = "可编辑";
	root.at<Id("edit")>().setName("初始内容（可编辑）");
	root.at<Id("echo")>().name = "缓冲区内容";
	root.at<Id("echo")>().valueFn = [&] { return std::string(root.at<Id("edit")>().c_str()); };

	root.at<Id("when")>().showFn = [&] { return showText; };   // 拉取式显隐

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
