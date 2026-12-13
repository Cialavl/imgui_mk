// 教程 13：Mk::wg2 纯编译期静态树 + 动态列表 opt-in。
//
// 与教程 03 对比：
//   - 旧 wg：普通控件也携带 Node，动态列表用 node.add/remove；
//   - 新 wg2：普通控件是直接 struct，树用 VBox<...> 编译期组合；
//     只有 RuntimeList 内部使用 AnyWidget 类型擦除。
//
// 模块化（新框架 API）：原 .state.visible 改为 setVisible()。
export module mkui_tutorial.lesson13;

import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;


namespace Lesson13UI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		labelText("status"_id),
		row("toolbar"_id).children(
			button("add"_id, ""),
			button("del"_id, ""),
			button("toggle"_id, "")),
		column("settings"_id).children(
			label("hint"_id, ""),
			sliderF("volume"_id),
			checkBox("mute"_id)),
		scroll("listwin"_id, runtimeList("list"_id)));
}
using View = decltype(layout())::View;
}

struct Lesson13 {
	// 状态外置
	int added = 0;
	float volume = 0.6f;
	bool mute = false, showSettings = true;
	Lesson13UI::View window;

	explicit Lesson13(Mk::window& win) : window(win.mountLayout(Lesson13UI::layout())) {
		auto& mainWindow = win;
		// 静态路径配置：不再使用 child<数字下标>
		window["status"_id].name = "状态";
		window["status"_id].valueFn = [&] {
			return "第 " + std::to_string(mainWindow.frameIndex()) + " 帧 | 列表 "
				+ std::to_string(window["listwin"_id]["list"_id].size()) + " 项";
		};
		window["toolbar"_id]["add"_id].label = "添加";
		window["toolbar"_id]["del"_id].label = "删除末项";
		window["toolbar"_id]["toggle"_id].label = "显示/隐藏设置区";
		window["settings"_id]["hint"_id].text = "设置组（VBox 编译期子控件）";
		window["settings"_id]["volume"_id].name = "音量";
		window["settings"_id]["volume"_id].value = &volume;
		window["settings"_id]["mute"_id].name = "静音";
		window["settings"_id]["mute"_id].checked = &mute;

		window["listwin"_id].height = 200.0f;
		window["listwin"_id].idname = "listwin";

		// 动态能力只在 RuntimeList 中 opt-in
		window["toolbar"_id]["add"_id].onClick = [&] {
			++added;
			auto label = std::make_unique<Label<Id("item")>>(
				"列表项 #" + std::to_string(added));
			AnyWidget any = AnyWidget::own(std::move(label));
			any.idname = "item" + std::to_string(added);
			window["listwin"_id]["list"_id].add(std::move(any));
		};

		window["toolbar"_id]["del"_id].onClick = [&] {
			window["listwin"_id]["list"_id].removeLast();
		};

		window["toolbar"_id]["toggle"_id].onClick = [&] {
			showSettings = !showSettings;
			setVisible(window["settings"_id], showSettings);   // 事件式：只在切换时改（原 .state.visible）
		};
	}
};

export int run() {
	auto& engine = Mk::engine();
	auto screen = engine.create<Lesson13>("教程13：wg2 静态树 + 动态列表", 1280, 800);
	screen.show();
	return engine.run();
}
