// 教程 03：wg2 对象树。文档：lessons/lesson-03-oop-widget-tree.md
// 编译期树（VBox / HBox / SubWindow）+ 动态列表（RuntimeList 墓碑增删）。
//
// 模块化（新框架 API）：When 已删除，显隐改用 setVisibleFn；旧 .state.enabled 改用 setEnabled。
export module mkui_tutorial.lesson03;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

// 列表项类型：同一个 struct，靠 text 区分内容
using ListItem = Label<Id("item")>;

namespace Lesson03UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		labelText("status"_id),
		row("toolbar"_id).children(
			button("add"_id, ""),
			button("del"_id, ""),
			button("toggle"_id, "")),
		column("settingsGroup"_id).children(
			label("hint"_id, ""),
			sliderF("vol"_id),
			checkBox("mute"_id)),
		scroll("listwin"_id, runtimeList("list"_id)));
}
using View = decltype(layout())::View;
}

struct Lesson03 {
	// 状态随屏幕实例一起构造和销毁
	int added = 0;
	float volume = 0.6f;
	bool mute = false, showSettings = true;
	// 原 When<settings> 包装删除：设置组直接进树，显隐由 setVisibleFn 谓词决定
	Lesson03UI::View window;

	explicit Lesson03(Mk::window& win) : window(win.mountLayout(Lesson03UI::layout())) {
		auto& mainWindow = win;
		auto& list = window["listwin"_id]["list"_id];
		auto& settingsGroup = window["settingsGroup"_id];

		window["status"_id].name = "状态";
		window["status"_id].valueFn = [&] {
			return "第 " + std::to_string(mainWindow.frameIndex()) + " 帧 | 列表 " + std::to_string(list.size())
				+ " 项（渲染回调内增删安全）";
		};

		window["toolbar"_id]["add"_id].label = "添加";
		window["toolbar"_id]["add"_id].onClick = [&] {
			auto item = std::make_unique<ListItem>();
			item->text = "列表项 #" + std::to_string(++added);
			AnyWidget w = AnyWidget::own(std::move(item));
			w.idname = "item" + std::to_string(added);
			list.add(std::move(w));            // 渲染回调内 add：下一帧生效
		};
		window["toolbar"_id]["del"_id].label = "删除末项";
		window["toolbar"_id]["del"_id].onClick = [&] { list.removeLast(); };
		window["toolbar"_id]["toggle"_id].label = "显示/隐藏设置区";
		window["toolbar"_id]["toggle"_id].onClick = [&] { showSettings = !showSettings; };

		settingsGroup["hint"_id].text = "设置组（setVisibleFn 整组显隐）";
		settingsGroup["vol"_id].name = "音量";
		settingsGroup["vol"_id].value = &volume;
		settingsGroup["mute"_id].name = "静音";
		settingsGroup["mute"_id].checked = &mute;

		window["listwin"_id].idname = "listwin";
		window["listwin"_id].height = 220.0f;
		window["listwin"_id].border = true;

		// 拉取式显隐（原 When::showFn）：整组是否参与布局/绘制每帧由谓词决定
		setVisibleFn(settingsGroup, [&] { return showSettings; });
		settingsGroup["mute"_id].onChange = [&](bool v) {
			setEnabled(settingsGroup["vol"_id], !v);   // 事件式：勾选变化才改（原 .state.enabled）
		};
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson03>("教程03：wg2 对象树", 1280, 800);
	screen.show();
	return engine.run();
}
