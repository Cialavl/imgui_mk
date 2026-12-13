// 教程 10：动态列表与类型擦除。文档：lessons/lesson-10-bridges.md
// RuntimeList 里放不同类型控件（Label / SliderF / ProgressBar），AnyWidget 统一持有。
//
// 模块化：依赖来自 import std; / import mkui;，接口单元导出 run()。
export module mkui_tutorial.lesson10;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

namespace Lesson10UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		row("toolbar"_id).children(
			button("addText"_id, ""),
			button("addSlider"_id, ""),
			button("addBar"_id, ""),
			button("clear"_id, "")),
		labelText("summary"_id),
		scroll("listwin"_id, runtimeList("list"_id)));
}
using View = decltype(layout())::View;
}

struct Lesson10 {
	int added = 0;
	float volume = 0.4f, progress = 0.0f;
	Lesson10UI::View window;

	explicit Lesson10(Mk::window& win) : window(win.mountLayout(Lesson10UI::layout())) {
		auto& list = window["listwin"_id]["list"_id];

		window["toolbar"_id]["addText"_id].label = "加文本项";
		window["toolbar"_id]["addText"_id].onClick = [&] {
			auto w = std::make_unique<Label<Id("item")>>();
			w->text = "文本项 #" + std::to_string(++added);
			AnyWidget any = AnyWidget::own(std::move(w));
			any.idname = "t" + std::to_string(added);
			list.add(std::move(any));
		};
		window["toolbar"_id]["addSlider"_id].label = "加滑块项";
		window["toolbar"_id]["addSlider"_id].onClick = [&] {
			auto w = std::make_unique<SliderF<Id("item")>>();
			w->name = "滑块 #" + std::to_string(++added);
			w->value = &volume;                       // 与主状态联动
			AnyWidget any = AnyWidget::own(std::move(w));
			any.idname = "s" + std::to_string(added);
			list.add(std::move(any));
		};
		window["toolbar"_id]["addBar"_id].label = "加进度条项";
		window["toolbar"_id]["addBar"_id].onClick = [&] {
			auto w = std::make_unique<ProgressBar<Id("item")>>();
			w->fraction = &progress;
			AnyWidget any = AnyWidget::own(std::move(w));
			any.idname = "b" + std::to_string(added);
			list.add(std::move(any));
		};
		window["toolbar"_id]["clear"_id].label = "清空";
		window["toolbar"_id]["clear"_id].onClick = [&] { list.clear(); };

		window["summary"_id].name = "列表";
		window["summary"_id].valueFn = [&] {
			return "共 " + std::to_string(list.size()) + " 项（AnyWidget 统一持有，类型各不相同）";
		};

		window["listwin"_id].idname = "list10";
		window["listwin"_id].height = 420.0f;
		window["listwin"_id].border = true;
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson10>("教程10：动态列表", 1280, 800);
	screen.show();
	return engine.run();
}
