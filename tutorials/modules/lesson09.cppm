// 教程 09：主窗口拥有状态，检查器按窗口 ID 读取，父窗口关闭后一起退出。
export module mkui_tutorial.lesson09;
import std;
import mkui;

using namespace Mk::wg2;
using Mk::ui::operator""_id;

struct AppState {
	int clicks{};
	float volume = 0.5f;
};

namespace DashboardUI {
auto layout() {
	using namespace Mk::ui;
	return column("root"_id).children(
		label("intro"_id, ""),
		labelText("stats"_id),
		button("count"_id, ""),
		sliderF("vol"_id),
		button("show"_id, ""));
}
using View = decltype(layout())::View;
}

struct Dashboard {
	AppState state;
	Mk::WindowId inspector;
	DashboardUI::View window;

	explicit Dashboard(Mk::window& win) : window(win.mountLayout(DashboardUI::layout())) {
		window["intro"_id].text = "检查器关闭时隐藏，主窗口关闭时两者一起退出。";
		window["stats"_id].name = "主窗口统计";
		window["stats"_id].valueFn = [this] {
			return std::format("帧 {} | 点击 {} | 音量 {:.0f}%", window.frameIndex(), state.clicks, state.volume * 100);
		};
		window["count"_id].label = "计数";
		window["count"_id].onClick = [this] { ++state.clicks; refreshInspector(); };
		window["vol"_id].name = "音量";
		window["vol"_id].value = &state.volume;
		window["vol"_id].onChange = [this](float) { refreshInspector(); };
		window["show"_id].label = "显示检查器";
		window["show"_id].onClick = [this] {
			if (auto* child = Mk::engine().getWindow(inspector)) child->show();
		};
	}

	void refreshInspector() {
		if (auto* child = Mk::engine().getWindow(inspector)) child->requestFrame();
	}
};

namespace InspectorUI {
auto layout() {
	using namespace Mk::ui;
	return column("ins"_id).children(
		label("title"_id, ""),
		labelText("stats"_id),
		progressBar("bar"_id));
}
using View = decltype(layout())::View;
}

struct Inspector {
	Mk::WindowId owner;
	InspectorUI::View window;

	explicit Inspector(Mk::window& win) : window(win.mountLayout(InspectorUI::layout())) {
		win.onCloseRequest([this] { return onCloseRequest(); });
		window["title"_id].text = "检查器读取主窗口的状态";
		window["stats"_id].name = "状态";
		window["stats"_id].valueFn = [this] {
			auto* host = Mk::engine().find<Dashboard>(owner);
			return host ? std::format("点击 {} 次 | 本窗口帧 {}", host->state.clicks, window.frameIndex()) : "-";
		};
		window["bar"_id].fractionFn = [this] {
			auto* host = Mk::engine().find<Dashboard>(owner);
			return host ? host->state.volume : 0.0f;
		};
		window["bar"_id].overlay = "音量";
	}

	Mk::CloseAction onCloseRequest() const { return Mk::CloseAction::Hide; }
};

export int run() {
	auto& engine = Mk::engine();
	auto main = engine.create<Dashboard>("教程09：多窗口", 1100, 800);
	auto inspector = main.createChild<Inspector>("检查器", Mk::Floating().size(460, 640).center());
	main.get()->inspector = inspector.id();
	inspector.get()->owner = main.id();
	main.show();
	inspector.show();
	return engine.run();
}
