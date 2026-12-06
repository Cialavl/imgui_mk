// 教程 08：主题与自适应。文档：lessons/lesson-08-theme-adaptive.md
// 运行时换肤（dark / light / 强调色）与字号重烘焙（几何随字号等比联动）。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/style.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <cmath>
#include <cstdio>
#include <string>

using namespace Mk::wg2;

int main() {
	Mk::MainWindow<> mainWindow("教程08：主题与自适应", 1200, 800);

	float volume = 0.6f;
	bool flag = true;
	Theme theme = Theme::dark();   // 状态外置：当前主题
	float fontSize = mainWindow.fontSize();

	VBox<Id("root"),
		HBox<Id("themeRow"), Button<Id("dark")>, Button<Id("light")>, Button<Id("accent")>>,
		HBox<Id("fontRow"), Button<Id("smaller")>, Button<Id("larger")>, Button<Id("reset")>>,
		LabelText<Id("info")>,
		SeparatorText<Id("sep")>,
		HBox<Id("sampleRow"), CheckBox<Id("flag")>, SliderF<Id("vol")>>,
		Label<Id("sample")>>
		root;

	root.at<Id("themeRow"), Id("dark")>().label = "深色主题";
	root.at<Id("themeRow"), Id("dark")>().onClick = [&] {
		theme = Theme::dark();
		mainWindow.setTheme(theme.withFontSize(mainWindow.fontSize()));
	};
	root.at<Id("themeRow"), Id("light")>().label = "浅色主题";
	root.at<Id("themeRow"), Id("light")>().onClick = [&] {
		theme = Theme::light();
		mainWindow.setTheme(theme.withFontSize(mainWindow.fontSize()));
	};
	root.at<Id("themeRow"), Id("accent")>().label = "换强调色";
	root.at<Id("themeRow"), Id("accent")>().onClick = [&] {
		theme = theme.withAccent(ImVec4(0.95f, 0.55f, 0.15f, 1.0f));
		mainWindow.setTheme(theme.withFontSize(mainWindow.fontSize()));
	};

	root.at<Id("fontRow"), Id("smaller")>().label = "字号 -2";
	root.at<Id("fontRow"), Id("smaller")>().onClick = [&] { mainWindow.rescale(mainWindow.fontSize() - 2.0f); };
	root.at<Id("fontRow"), Id("larger")>().label = "字号 +2";
	root.at<Id("fontRow"), Id("larger")>().onClick = [&] { mainWindow.rescale(mainWindow.fontSize() + 2.0f); };
	root.at<Id("fontRow"), Id("reset")>().label = "回到初始字号";
	root.at<Id("fontRow"), Id("reset")>().onClick = [&] { mainWindow.rescale(fontSize); };

	root.at<Id("info")>().name = "当前状态";
	root.at<Id("info")>().valueFn = [&] {
		const Rect r = mainWindow.contentRect();
		char buf[128];
		std::snprintf(buf, sizeof buf, "字号 %.0f px | 内容区 %.0f x %.0f | DPI 缩放 %.2f",
			mainWindow.fontSize(), r.w, r.h, dpiScale());
		return std::string(buf);
	};

	root.at<Id("sep")>().name = "控件随字号等比缩放（边距/行高/内边距全部由 fontSize 推导）";
	root.at<Id("sampleRow"), Id("flag")>().name = "示例勾选";
	root.at<Id("sampleRow"), Id("flag")>().checked = &flag;
	root.at<Id("sampleRow"), Id("vol")>().name = "示例滑块";
	root.at<Id("sampleRow"), Id("vol")>().value = &volume;
	root.at<Id("sample")>().text = "换肤与改字号后，这一行和上面的控件应保持比例协调，不出现挤压";

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
