// 教程 04：原子控件与状态外置绑定。文档：lessons/lesson-04-functional-core.md
// 控件 = 普通 struct（数据 + hint/policy/draw）；同一变量被多个控件绑定 = 同帧联动。
//
// 模块化：依赖来自 import std; / import mkui;，接口单元导出 run()。
export module mkui_tutorial.lesson04;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace Lesson04UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		labelText("frameText"_id),
		labelText("waveText"_id),
		separatorText("sep1"_id),
		sliderF("volA"_id),
		scroll("sub4"_id, sliderF("volB"_id)),
		row("btnRow"_id).children(
			button("count"_id, ""),
			labelText("clicksText"_id)),
		label("note"_id, ""));
}
using View = decltype(layout())::View;
}

struct Lesson04 {
	// 状态全部外置；树组装一次，长期存活
	int clicks = 0;
	float volume = 0.6f;   // 被两个滑块绑定 → 拖任意一个，另一个同帧跟随
	float wave = 0.5f;
	Lesson04UI::View window;

	explicit Lesson04(Mk::window& win) : window(win.mountLayout(Lesson04UI::layout())) {
		auto& mainWindow = win;
		window["frameText"_id].name = "帧";
		window["frameText"_id].valueFn = [&] { return std::to_string(mainWindow.frameIndex()); };

		window["waveText"_id].name = "正弦值";
		window["waveText"_id].valueFn = [&] {
			char buf[32];
			const float w = 0.5f + 0.5f * std::sin(static_cast<float>(mainWindow.frameIndex()) * 0.05f);
			std::snprintf(buf, sizeof buf, "%.3f", w);
			return std::string(buf);
		};

		window["sep1"_id].name = "同一变量绑两个滑块";
		window["volA"_id].name = "音量 A（树上部）";
		window["volA"_id].value = &volume;

		window["sub4"_id].idname = "sub4";
		window["sub4"_id].height = 90.0f;
		window["sub4"_id]["volB"_id].name = "音量 B（子窗口内，同一变量）";
		window["sub4"_id]["volB"_id].value = &volume;

		window["btnRow"_id]["count"_id].label = "计数";
		window["btnRow"_id]["count"_id].onClick = [&] { ++clicks; };
		window["btnRow"_id]["clicksText"_id].name = "点击";
		window["btnRow"_id]["clicksText"_id].valueFn = [&] { return std::to_string(clicks); };

		window["note"_id].text = "拖动任意滑块：另一处同帧跟随（绑定同一变量）";
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson04>("教程04：原子控件", 1280, 800);
	screen.show();
	return engine.run();
}
