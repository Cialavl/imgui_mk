// 教程 01：窗口生命周期。文档：lessons/lesson-01-window-lifecycle.md
// 实验区：按钮请求关闭观察状态表；勾选"检查器模式"后点 X 只隐藏，再点"显示窗口"复活。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <cstdio>
#include <string>

using namespace Mk::wg2;

int main() {
	Mk::MainWindow<> mainWindow("教程01：窗口生命周期", 1280, 800);

	bool vetoMode = false;    // X 否决模式（检查器模式）
	bool hidden = false;      // 是否已被 X 隐藏

	VBox<Id("root"),
		LabelText<Id("frames")>,
		SeparatorText<Id("sepState")>,
		LabelText<Id("handle")>,
		LabelText<Id("closing")>,
		SeparatorText<Id("sepClose")>,
		Button<Id("requestClose")>,
		SeparatorText<Id("sepVeto")>,
		CheckBox<Id("vetoSwitch")>,
		When<Id("vetoHint"), Label<Id("vetoText")>>,
		When<Id("showGroup"), Button<Id("show")>>,
		SeparatorText<Id("sepLab")>,
		Label<Id("lab")>>
		root;

	root.at<Id("frames")>().name = "帧";
	root.at<Id("frames")>().valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

	root.at<Id("sepState")>().name = "§1.3 状态表（点按钮前后对比）";
	root.at<Id("handle")>().name = "getHandle()";
	root.at<Id("handle")>().valueFn = [&] {
		char buf[32];
		std::snprintf(buf, sizeof buf, "%p", static_cast<void*>(mainWindow.getHandle()));
		return std::string(buf);
	};
	root.at<Id("closing")>().name = "shouldClose()";
	root.at<Id("closing")>().valueFn = [&] {
		return std::string(mainWindow.shouldClose() ? "true" : "false");
	};

	root.at<Id("sepClose")>().name = "§1.5 回调里只说“想关”，真正关闭由引擎完成";
	root.at<Id("requestClose")>().label = "手动请求关闭";
	root.at<Id("requestClose")>().onClick = [&] { mainWindow.requestClose(); };

	root.at<Id("sepVeto")>().name = "§1.4 X 否决模式（检查器模式）";
	root.at<Id("vetoSwitch")>().name = "点 X 只隐藏窗口";
	root.at<Id("vetoSwitch")>().checked = &vetoMode;
	// 事件式：勾选变化才调框架，不轮询
	root.at<Id("vetoSwitch")>().onChange = [&](bool on) { mainWindow.setCloseHides(on); };
	root.at<Id("vetoHint")>().child.text = "否决已开启：点 X 只会隐藏，点下面的按钮复活";
	root.at<Id("showGroup")>().child.label = "显示窗口";   // When 的子控件
	root.at<Id("showGroup")>().child.onClick = [&] { mainWindow.show(); };

	root.at<Id("sepLab")>().name = "练习";
	root.at<Id("lab")>().text = "把 requestClose 换成 close() 试试（帧内销毁会崩，见 §1.5）";

	bool vetoApplied = false;   // 只在模式切换时重装 X 回调
	// 拉取式显隐：控件每帧自己问状态，外部不用同步
	root.at<Id("vetoHint")>().showFn = [&] { return vetoMode; };
	root.at<Id("showGroup")>().showFn = [&] { return vetoMode && !mainWindow.visible(); };

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
