// 教程 11：异步文件对话框。文档：lessons/lesson-11-file-dialog.md
// 对话框跑在 worker 线程：主循环每帧 poll，不冻结界面。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/widgets/file.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <string>

using namespace Mk::wg2;

int main() {
	Mk::MainWindow<> mainWindow("教程11：异步文件对话框", 1100, 760);

	std::string lastPath = "（还没选过文件）";
	FileDialog dlg;   // 生命周期要覆盖 run()

	VBox<Id("root"),
		Button<Id("pick")>,
		LabelText<Id("state")>,
		LabelText<Id("path")>,
		Label<Id("note")>>
		root;

	root.at<Id("pick")>().label = "打开文件对话框";
	root.at<Id("pick")>().onClick = [&] {
		dlg.open("选择一个文件", {{"文本文件", "*.txt;*.md"}, {"所有文件", "*.*"}});
	};

	root.at<Id("state")>().name = "对话框";
	root.at<Id("state")>().valueFn = [&] {
		return dlg.busy() ? std::string("工作中（界面照常刷新）") : std::string("空闲");
	};

	root.at<Id("path")>().name = "结果";
	root.at<Id("path")>().valueFn = [&] { return lastPath; };

	root.at<Id("note")>().text = "对话框在独立线程：主窗口继续逐帧渲染，选完才回调主线程";

	// 引擎每帧替你 poll，完成时回调（空串 = 用户取消）
	mainWindow.watchFileDialog(dlg, [&](std::string path) {
		lastPath = path.empty() ? "（用户取消了）" : path;
	});
	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
