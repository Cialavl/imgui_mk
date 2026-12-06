// 教程 03：wg2 对象树。文档：lessons/lesson-03-oop-widget-tree.md
// 编译期树（VBox / HBox / When / SubWindow）+ 动态列表（RuntimeList 墓碑增删）。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <memory>
#include <string>

using namespace Mk::wg2;

// 列表项类型：同一个 struct，靠 text 区分内容
using ListItem = Label<Id("item")>;

int main() {
	Mk::MainWindow<> mainWindow("教程03：wg2 对象树", 1280, 800);

	// 状态全部外置（main 栈上，覆盖 run()）
	int frames = 0, added = 0;
	float volume = 0.6f;
	bool mute = false, showSettings = true;

	VBox<Id("root"),
		LabelText<Id("status")>,
		HBox<Id("toolbar"),
			Button<Id("add")>,
			Button<Id("del")>,
			Button<Id("toggle")>>,
		When<Id("settings"),
			VBox<Id("settingsGroup"),
				Label<Id("hint")>,
				SliderF<Id("vol")>,
				CheckBox<Id("mute")>>>,
		SubWindow<Id("listwin"), RuntimeList<Id("list")>>>
		root;

	auto& list = root.at<Id("listwin"), Id("list")>();
	auto& settingsGroup = root.at<Id("settings")>().child;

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

	settingsGroup.at<Id("hint")>().text = "设置组（When 整组显隐）";
	settingsGroup.at<Id("vol")>().name = "音量";
	settingsGroup.at<Id("vol")>().value = &volume;
	settingsGroup.at<Id("mute")>().name = "静音";
	settingsGroup.at<Id("mute")>().checked = &mute;

	root.at<Id("listwin")>().idname = "listwin";
	root.at<Id("listwin")>().height = 220.0f;
	root.at<Id("listwin")>().border = true;

	root.at<Id("settings")>().showFn = [&] { return showSettings; };
	settingsGroup.at<Id("mute")>().onChange = [&](bool v) {
		settingsGroup.at<Id("vol")>().state.enabled = !v;   // 事件式：勾选变化才改
	};

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
