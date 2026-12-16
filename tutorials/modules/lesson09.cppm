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
}

struct Dashboard {
	AppState state;
	Mk::WindowId inspector;
	static constexpr auto title = "教程09：多窗口";
	Mk::View<Dashboard> window;
	auto layout() { return DashboardUI::layout(); }

	void init() {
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
}

struct Inspector {
	Mk::WindowId owner;
	static constexpr auto title = "检查器";
	Mk::View<Inspector> window;
	auto layout() { return InspectorUI::layout(); }

	void init() {
		auto& win = window.host();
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
	Mk::Window<Dashboard> main(Mk::Floating{}.size(1100, 800));
	Mk::Window<Inspector> inspector(main, Mk::Floating().size(460, 640).center());
	main->inspector = inspector.id();
	inspector->owner = main.id();
	main.show();
	inspector.show();
	return engine.run();
}
