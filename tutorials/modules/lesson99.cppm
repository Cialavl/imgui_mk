// 教程 99：诊断面板（开发自检用）。文档：lessons/appendix-b-pitfalls.md
// 运行期关键状态一屏可见：窗口尺寸、字号、DPI、帧数、可见性、关闭状态。
//
// 模块化：Mk::wg2::dpiScale() / Rect 等来自 import mkui;，接口单元导出 run()。
export module mkui_tutorial.lesson99;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace Lesson99UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		separatorText("secA"_id),
		labelText("win"_id),
		labelText("font"_id),
		labelText("frame"_id),
		separatorText("secB"_id),
		labelText("flag"_id),
		label("note"_id, ""));
}
using View = decltype(layout())::View;
}

struct Lesson99 {
	Lesson99UI::View window;

	explicit Lesson99(Mk::window& win) : window(win.mountLayout(Lesson99UI::layout())) {
		auto& mainWindow = win;
		window["secA"_id].name = "运行环境";
		window["win"_id].name = "窗口";
		window["win"_id].valueFn = [&] {
			const Rect r = mainWindow.contentRect();
			char buf[96];
			std::snprintf(buf, sizeof buf, "内容区 %.0f x %.0f", r.w, r.h);
			return std::string(buf);
		};
		window["font"_id].name = "字号 / DPI";
		window["font"_id].valueFn = [&] {
			char buf[96];
			std::snprintf(buf, sizeof buf, "%.0f px / 缩放 %.2f", mainWindow.fontSize(), dpiScale());
			return std::string(buf);
		};
		window["frame"_id].name = "已运行帧";
		window["frame"_id].valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

		window["secB"_id].name = "窗口状态";
		window["flag"_id].name = "可见 / 待关闭";
		window["flag"_id].valueFn = [&] {
			return std::string(mainWindow.visible() ? "可见" : "已隐藏")
				+ " | " + (mainWindow.shouldClose() ? "等待引擎销毁" : "运行中");
		};
		window["note"_id].text = "这个面板就是 docs 里排查问题的第一站：先看这里，再看崩溃日志";
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson99>("教程99：诊断面板", 1000, 720);
	screen.show();
	return engine.run();
}
