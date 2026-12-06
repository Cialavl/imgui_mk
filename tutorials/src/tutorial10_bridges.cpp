// 教程 10：动态列表与类型擦除。文档：lessons/lesson-10-bridges.md
// RuntimeList 里放不同类型控件（Label / SliderF / ProgressBar），AnyWidget 统一持有。
#include <Mainwindow.h>
#include <imgui_mk/mkui.h>
#include <imgui_mk/ui/wg2/wg2.h>
#include <imgui_mk/window.h>

#include <memory>
#include <string>

using namespace Mk::wg2;

int main() {
	Mk::MainWindow<> mainWindow("教程10：动态列表", 1280, 800);

	int frames = 0, added = 0;
	float volume = 0.4f, progress = 0.0f;

	VBox<Id("root"),
		HBox<Id("toolbar"),
			Button<Id("addText")>,
			Button<Id("addSlider")>,
			Button<Id("addBar")>,
			Button<Id("clear")>>,
		LabelText<Id("summary")>,
		SubWindow<Id("listwin"), RuntimeList<Id("list")>>>
		root;

	auto& list = root.at<Id("listwin"), Id("list")>();

	root.at<Id("toolbar"), Id("addText")>().label = "加文本项";
	root.at<Id("toolbar"), Id("addText")>().onClick = [&] {
		auto w = std::make_unique<Label<Id("item")>>();
		w->text = "文本项 #" + std::to_string(++added);
		AnyWidget any = AnyWidget::own(std::move(w));
		any.idname = "t" + std::to_string(added);
		list.add(std::move(any));
	};
	root.at<Id("toolbar"), Id("addSlider")>().label = "加滑块项";
	root.at<Id("toolbar"), Id("addSlider")>().onClick = [&] {
		auto w = std::make_unique<SliderF<Id("item")>>();
		w->name = "滑块 #" + std::to_string(++added);
		w->value = &volume;                       // 与主状态联动
		AnyWidget any = AnyWidget::own(std::move(w));
		any.idname = "s" + std::to_string(added);
		list.add(std::move(any));
	};
	root.at<Id("toolbar"), Id("addBar")>().label = "加进度条项";
	root.at<Id("toolbar"), Id("addBar")>().onClick = [&] {
		auto w = std::make_unique<ProgressBar<Id("item")>>();
		w->fraction = &progress;
		AnyWidget any = AnyWidget::own(std::move(w));
		any.idname = "b" + std::to_string(added);
		list.add(std::move(any));
	};
	root.at<Id("toolbar"), Id("clear")>().label = "清空";
	root.at<Id("toolbar"), Id("clear")>().onClick = [&] { list.clear(); };

	root.at<Id("summary")>().name = "列表";
	root.at<Id("summary")>().valueFn = [&] {
		return "共 " + std::to_string(list.size()) + " 项（AnyWidget 统一持有，类型各不相同）";
	};

	root.at<Id("listwin")>().idname = "list10";
	root.at<Id("listwin")>().height = 420.0f;
	root.at<Id("listwin")>().border = true;

	mainWindow.setCentralWidget(root);

	Mk::mkui<Mk::window>::run();
	return 0;
}
