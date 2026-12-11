// 教程 03：wg2 对象树。文档：lessons/lesson-03-oop-widget-tree.md
// 编译期树（VBox / HBox / SubWindow）+ 动态列表（RuntimeList 墓碑增删）。
//
// 模块化（新框架 API）：When 已删除，显隐改用 setVisibleFn；旧 .state.enabled 改用 setEnabled。
export module mkui_tutorial.lesson03;

import std;
import mkui;

using namespace Mk::wg2;

// 列表项类型：同一个 struct，靠 text 区分内容
using ListItem = Label<Id("item")>;

export int run() {
	Mk::MainWindow<> mainWindow("教程03：wg2 对象树", 1280, 800);

	// 状态全部外置（main 栈上，覆盖 run()）
	int frames = 0, added = 0;
	float volume = 0.6f;
	bool mute = false, showSettings = true;

	// 原 When<settings> 包装删除：设置组直接进树，显隐由 setVisibleFn 谓词决定
	VBox<Id("root"),
		LabelText<Id("status")>,
		HBox<Id("toolbar"),
			Button<Id("add")>,
			Button<Id("del")>,
			Button<Id("toggle")>>,
		VBox<Id("settingsGroup"),
			Label<Id("hint")>,
			SliderF<Id("vol")>,
			CheckBox<Id("mute")>>,
		SubWindow<Id("listwin"), RuntimeList<Id("list")>>>
		root;

	auto& list = root.at<Id("listwin"), Id("list")>();
	auto& settingsGroup = root.at<Id("settingsGroup")>();

	root.at<Id("status")>().name = "状态";
	root.at<Id("status")>().valueFn = [&] {
		return "第 " + std::to_string(mainWindow.frameIndex()) + " 帧 | 列表 " + std::to_string(list.size())
			+ " 项（渲染回调内增删安全）";
	};

	root.at<Id("toolbar"), Id("add")>().label = "添加";
	root.at<Id("toolbar"), Id("add")>().onClick = [&] {
		auto item = std::make_unique<ListItem>();
		item->text = "列表项 #" + std::to_string(++added);
		AnyWidget w = AnyWidget::own(std::move(item));
		w.idname = "item" + std::to_string(added);
		list.add(std::move(w));            // 渲染回调内 add：下一帧生效
	};
	root.at<Id("toolbar"), Id("del")>().label = "删除末项";
	root.at<Id("toolbar"), Id("del")>().onClick = [&] { list.removeLast(); };
	root.at<Id("toolbar"), Id("toggle")>().label = "显示/隐藏设置区";
	root.at<Id("toolbar"), Id("toggle")>().onClick = [&] { showSettings = !showSettings; };

	settingsGroup.at<Id("hint")>().text = "设置组（setVisibleFn 整组显隐）";
	settingsGroup.at<Id("vol")>().name = "音量";
	settingsGroup.at<Id("vol")>().value = &volume;
	settingsGroup.at<Id("mute")>().name = "静音";
	settingsGroup.at<Id("mute")>().checked = &mute;

	root.at<Id("listwin")>().idname = "listwin";
	root.at<Id("listwin")>().height = 220.0f;
	root.at<Id("listwin")>().border = true;

	// 拉取式显隐（原 When::showFn）：整组是否参与布局/绘制每帧由谓词决定
	setVisibleFn(settingsGroup, [&] { return showSettings; });
	settingsGroup.at<Id("mute")>().onChange = [&](bool v) {
		setEnabled(settingsGroup.at<Id("vol")>(), !v);   // 事件式：勾选变化才改（原 .state.enabled）
	};

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
