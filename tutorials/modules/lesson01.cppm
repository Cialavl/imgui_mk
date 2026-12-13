// 教程 01：窗口生命周期。文档：lessons/lesson-01-window-lifecycle.md
// 实验区：按钮请求关闭观察状态表；勾选"检查器模式"后点 X 只隐藏，再点"显示窗口"复活。
//
// 模块化（新框架 API）：旧教程的 When 已删除，条件显隐改为 setVisibleFn 拉取式谓词；
// 原生窗口句柄改为 window::nativeWindowHandle()（返回 std::uintptr_t，不再暴露原生指针）。
export module mkui_tutorial.lesson01;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace Lesson01UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		labelText("frames"_id),
		separatorText("sepState"_id),
		labelText("handle"_id),
		labelText("closing"_id),
		separatorText("sepClose"_id),
		button("requestClose"_id, ""),
		separatorText("sepVeto"_id),
		checkBox("vetoSwitch"_id),
		label("vetoText"_id, ""),
		separatorText("sepLab"_id),
		label("lab"_id, ""));
}
using View = decltype(layout())::View;
}

struct Lesson01 {
	bool vetoMode = false;    // 拒绝关闭时仍保留主窗口
	// When 删除后：原 When 的子控件直接进树，显隐由 setVisibleFn 的谓词每帧决定
	Lesson01UI::View window;

	explicit Lesson01(Mk::window& win) : window(win.mountLayout(Lesson01UI::layout())) {
		win.onCloseRequest([this] { return onCloseRequest(); });
		auto& mainWindow = win;
		window["frames"_id].name = "帧";
		window["frames"_id].valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

		window["sepState"_id].name = "§1.3 状态表（点按钮前后对比）";
		window["handle"_id].name = "原生句柄";
		window["handle"_id].valueFn = [&] {
			const std::uintptr_t h = mainWindow.nativeWindowHandle();
			char buf[32];
			std::snprintf(buf, sizeof buf, "%p", reinterpret_cast<void*>(h));
			return std::string(buf);
		};
		window["closing"_id].name = "shouldClose()";
		window["closing"_id].valueFn = [&] {
			return std::string(mainWindow.shouldClose() ? "true" : "false");
		};

		window["sepClose"_id].name = "§1.5 回调里只说“想关”，真正关闭由引擎完成";
		window["requestClose"_id].label = "手动请求关闭";
		window["requestClose"_id].onClick = [&] { mainWindow.requestClose(); };

		window["sepVeto"_id].name = "关闭请求";
		window["vetoSwitch"_id].name = "暂时拒绝关闭";
		window["vetoSwitch"_id].checked = &vetoMode;
		window["vetoText"_id].text = "拒绝关闭期间仍可操作，取消勾选后再退出。";
		setVisibleFn(window["vetoText"_id], [this] { return vetoMode; });
		window["sepLab"_id].name = "练习";
		window["lab"_id].text = "依次尝试标题栏关闭按钮和手动请求关闭，观察它们是否都遵循同一决定。";
	}

	Mk::CloseAction onCloseRequest() const {
		return vetoMode ? Mk::CloseAction::Reject : Mk::CloseAction::Close;
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson01>("教程01：窗口生命周期", 1280, 800);
	screen.show();
	return engine.run();
}
