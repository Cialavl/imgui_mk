// 教程 08：主题与自适应。文档：lessons/lesson-08-theme-adaptive.md
// 运行时换肤（dark / light / 强调色）与字号重烘焙（几何随字号等比联动）。
//
// 模块化（新框架 API）：公开接口不再有 ImVec4，强调色用 Mk::wg2::Vec4。
export module mkui_tutorial.lesson08;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace Lesson08UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		row("themeRow"_id).children(
			button("dark"_id, ""),
			button("light"_id, ""),
			button("accent"_id, "")),
		row("fontRow"_id).children(
			button("smaller"_id, ""),
			button("larger"_id, ""),
			button("reset"_id, "")),
		labelText("info"_id),
		separatorText("sep"_id),
		row("sampleRow"_id).children(
			checkBox("flag"_id),
			sliderF("vol"_id)),
		label("sample"_id, ""));
}
using View = decltype(layout())::View;
}

struct Lesson08 {
	float volume = 0.6f;
	bool flag = true;
	Theme theme = Theme::dark();   // 状态外置：当前主题
	float fontSize{};
	Lesson08UI::View window;

	explicit Lesson08(Mk::window& win) : window(win.mountLayout(Lesson08UI::layout())) {
		auto& mainWindow = win;
		fontSize = mainWindow.fontSize();
		window["themeRow"_id]["dark"_id].label = "深色主题";
		window["themeRow"_id]["dark"_id].onClick = [&] {
			theme = Theme::dark();
			mainWindow.setTheme(theme.withFontSize(mainWindow.fontSize()));
		};
		window["themeRow"_id]["light"_id].label = "浅色主题";
		window["themeRow"_id]["light"_id].onClick = [&] {
			theme = Theme::light();
			mainWindow.setTheme(theme.withFontSize(mainWindow.fontSize()));
		};
		window["themeRow"_id]["accent"_id].label = "换强调色";
		window["themeRow"_id]["accent"_id].onClick = [&] {
			theme = theme.withAccent(Vec4(0.95f, 0.55f, 0.15f, 1.0f));   // ImVec4 → Vec4
			mainWindow.setTheme(theme.withFontSize(mainWindow.fontSize()));
		};

		window["fontRow"_id]["smaller"_id].label = "字号 -2";
		window["fontRow"_id]["smaller"_id].onClick = [&] { mainWindow.rescale(mainWindow.fontSize() - 2.0f); };
		window["fontRow"_id]["larger"_id].label = "字号 +2";
		window["fontRow"_id]["larger"_id].onClick = [&] { mainWindow.rescale(mainWindow.fontSize() + 2.0f); };
		window["fontRow"_id]["reset"_id].label = "回到初始字号";
		window["fontRow"_id]["reset"_id].onClick = [&] { mainWindow.rescale(fontSize); };

		window["info"_id].name = "当前状态";
		window["info"_id].valueFn = [&] {
			const Rect r = mainWindow.contentRect();
			char buf[128];
			std::snprintf(buf, sizeof buf, "字号 %.0f px | 内容区 %.0f x %.0f | DPI 缩放 %.2f",
				mainWindow.fontSize(), r.w, r.h, dpiScale());
			return std::string(buf);
		};

		window["sep"_id].name = "控件随字号等比缩放（边距/行高/内边距全部由 fontSize 推导）";
		window["sampleRow"_id]["flag"_id].name = "示例勾选";
		window["sampleRow"_id]["flag"_id].checked = &flag;
		window["sampleRow"_id]["vol"_id].name = "示例滑块";
		window["sampleRow"_id]["vol"_id].value = &volume;
		window["sample"_id].text = "换肤与改字号后，这一行和上面的控件应保持比例协调，不出现挤压";
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson08>("教程08：主题与自适应", 1200, 800);
	screen.show();
	return engine.run();
}
