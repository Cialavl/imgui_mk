// 教程 04：原子控件与状态外置绑定。文档：lessons/lesson-04-functional-core.md
// 控件 = 普通 struct（数据 + hint/policy/draw）；同一变量被多个控件绑定 = 同帧联动。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <cmath>
#include <cstdio>
#include <string>

using namespace Mk::wg2;

int main() {
	Mk::MainWindow<> mainWindow("教程04：原子控件", 1280, 800);

	// 状态全部外置；树组装一次，长期存活
	int clicks = 0;
	float volume = 0.6f;   // 被两个滑块绑定 → 拖任意一个，另一个同帧跟随
	float wave = 0.5f;

	VBox<Id("root"),
		LabelText<Id("frameText")>,
		LabelText<Id("waveText")>,
		SeparatorText<Id("sep1")>,
		SliderF<Id("volA")>,
		SubWindow<Id("sub4"), SliderF<Id("volB")>>,
		HBox<Id("btnRow"), Button<Id("count")>, LabelText<Id("clicksText")>>,
		Label<Id("note")>>
		root;

	root.at<Id("frameText")>().name = "帧";
	root.at<Id("frameText")>().valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

	root.at<Id("waveText")>().name = "正弦值";
	root.at<Id("waveText")>().valueFn = [&] {
		char buf[32];
		const float w = 0.5f + 0.5f * std::sin(static_cast<float>(mainWindow.frameIndex()) * 0.05f);
		std::snprintf(buf, sizeof buf, "%.3f", w);
		return std::string(buf);
	};

	root.at<Id("sep1")>().name = "同一变量绑两个滑块";
	root.at<Id("volA")>().name = "音量 A（树上部）";
	root.at<Id("volA")>().value = &volume;

	root.at<Id("sub4")>().idname = "sub4";
	root.at<Id("sub4")>().height = 90.0f;
	root.at<Id("sub4"), Id("volB")>().name = "音量 B（子窗口内，同一变量）";
	root.at<Id("sub4"), Id("volB")>().value = &volume;

	root.at<Id("btnRow"), Id("count")>().label = "计数";
	root.at<Id("btnRow"), Id("count")>().onClick = [&] { ++clicks; };
	root.at<Id("btnRow"), Id("clicksText")>().name = "点击";
	root.at<Id("btnRow"), Id("clicksText")>().valueFn = [&] { return std::to_string(clicks); };

	root.at<Id("note")>().text = "拖动任意滑块：另一处同帧跟随（绑定同一变量）";

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
