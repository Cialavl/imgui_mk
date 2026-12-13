// 教程 11：异步文件对话框。文档：lessons/lesson-11-file-dialog.md
// 对话框跑在 worker 线程：主循环每帧 poll，不冻结界面。
//
// 模块化：Mk::wg2::FileDialog 来自 import mkui;，接口单元导出 run()。
export module mkui_tutorial.lesson11;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace Lesson11UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		button("pick"_id, ""),
		labelText("state"_id),
		labelText("path"_id),
		label("note"_id, ""));
}
using View = decltype(layout())::View;
}

struct Lesson11 {
	std::string lastPath = "（还没选过文件）";
	FileDialog dlg;   // 随屏幕存活
	Lesson11UI::View window;

	explicit Lesson11(Mk::window& win) : window(win.mountLayout(Lesson11UI::layout())) {
		auto& mainWindow = win;
		window["pick"_id].label = "打开文件对话框";
		window["pick"_id].onClick = [&] {
			dlg.open("选择一个文件", {{"文本文件", "*.txt;*.md"}, {"所有文件", "*.*"}});
		};

		window["state"_id].name = "对话框";
		window["state"_id].valueFn = [&] {
			return dlg.busy() ? std::string("工作中（界面照常刷新）") : std::string("空闲");
		};

		window["path"_id].name = "结果";
		window["path"_id].valueFn = [&] { return lastPath; };

		window["note"_id].text = "SDL 异步选取文件，结果投递到发起窗口的 UI 队列";

		mainWindow.watchFileDialog(dlg, [&](FileDialog::Result result) {
			switch (result.status) {
			case FileDialog::Status::Selected: lastPath = std::move(result.path); break;
			case FileDialog::Status::Cancelled: lastPath = "（用户取消了）"; break;
			case FileDialog::Status::Failed: lastPath = "打开失败 " + result.error; break;
			}
		});
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson11>("教程11：异步文件对话框", 1100, 760);
	screen.show();
	return engine.run();
}
