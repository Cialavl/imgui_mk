// 教程 99：诊断面板（开发自检用）。文档：lessons/appendix-b-pitfalls.md
// 运行期关键状态一屏可见：窗口尺寸、字号、DPI、帧数、可见性、关闭状态。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/style.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <cstdio>
#include <string>

using namespace Mk::wg2;

int main() {
	Mk::MainWindow<> mainWindow("教程99：诊断面板", 1000, 720);

	VBox<Id("root"),
		SeparatorText<Id("secA")>,
		LabelText<Id("win")>,
		LabelText<Id("font")>,
		LabelText<Id("frame")>,
		SeparatorText<Id("secB")>,
		LabelText<Id("flag")>,
		Label<Id("note")>>
		root;

	root.at<Id("secA")>().name = "运行环境";
	root.at<Id("win")>().name = "窗口";
	root.at<Id("win")>().valueFn = [&] {
		const Rect r = mainWindow.contentRect();
		char buf[96];
		std::snprintf(buf, sizeof buf, "内容区 %.0f x %.0f", r.w, r.h);
		return std::string(buf);
	};
	root.at<Id("font")>().name = "字号 / DPI";
	root.at<Id("font")>().valueFn = [&] {
		char buf[96];
		std::snprintf(buf, sizeof buf, "%.0f px / 缩放 %.2f", mainWindow.fontSize(), dpiScale());
		return std::string(buf);
	};
	root.at<Id("frame")>().name = "已运行帧";
	root.at<Id("frame")>().valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

	root.at<Id("secB")>().name = "窗口状态";
	root.at<Id("flag")>().name = "可见 / 待关闭";
	root.at<Id("flag")>().valueFn = [&] {
		return std::string(mainWindow.visible() ? "可见" : "已隐藏")
			+ " | " + (mainWindow.shouldClose() ? "等待引擎销毁" : "运行中");
	};
	root.at<Id("note")>().text = "这个面板就是 docs 里排查问题的第一站：先看这里，再看崩溃日志";

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
