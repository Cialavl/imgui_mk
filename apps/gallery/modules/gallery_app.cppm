module mkui_gallery:app;
import std;
import mkui;
import :actions;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

inline auto galleryMenuLayout() {
	using namespace Mk::ui;
	return menuBar("menuBarInner"_id,
		menu("menuFile"_id, menuItem("miOpen"_id), menuItem("miExit"_id)),
		menu("menuTheme"_id, menuItem("miDark"_id), menuItem("miLight"_id)),
		menu("menuWindow"_id, menuItem("miInspector"_id)),
		menu("menuHelp"_id, menuItem("miAbout"_id)));
}

inline auto aboutLayout() {
	using namespace Mk::ui;
	return popupModal("aboutPopup"_id, label("aboutText"_id, "mkui Widget Gallery\nC++23 modules + MKUI"),
		button("aboutOk"_id, "OK"));
}

struct MenuBar {
	static constexpr auto id = ui::Id("menuBar");
	decltype(Mk::ui::part(galleryMenuLayout())) root{galleryMenuLayout()};
	decltype(Mk::ui::part(aboutLayout())) about{aboutLayout()};

	// 浮层声明：框架只提交、不参与布局
	auto overlays() { return std::tie(about); }

	bool darkActive = true;
	ui::ChromeSlot chromeSlot{};
	Mk::EventSubscription themeSubscription;

	template<class Visitor> void visitChildren(Visitor visit) { visit(root); visit(about); }
	void configure(Mk::WindowCore& win) {
		Mk::EventBus& bus = win.events();

		auto& file = root["menuFile"_id];
		file.name = "File";
		auto& open = root["menuFile"_id]["miOpen"_id];
		open.name = "Open...";
		open.shortcut = "Ctrl+O";
		open.onClick = [&bus] { bus.emit(OpenFile{}); };
		auto& exit_ = root["menuFile"_id]["miExit"_id];
		exit_.name = "Exit";
		exit_.onClick = [window = &win] {
			if (window)
				window->close();
		};

		auto& theme = root["menuTheme"_id];
		theme.name = "Theme";
		auto& dark = root["menuTheme"_id]["miDark"_id];
		dark.name = "Dark";
		dark.onClick = [&bus] { bus.emit(Mk::ThemeChanged{ui::Theme::dark()}); };
		dark.selectedFn = [this] { return darkActive; };
		auto& light = root["menuTheme"_id]["miLight"_id];
		light.name = "Light";
		light.onClick = [&bus] { bus.emit(Mk::ThemeChanged{ui::Theme::light()}); };
		light.selectedFn = [this] { return !darkActive; };

		auto& window = root["menuWindow"_id];
		window.name = "Window";
		auto& insp = root["menuWindow"_id]["miInspector"_id];
		insp.name = "Show/Hide Inspector";
		insp.onClick = [&bus] { bus.emit(ToggleInspector{}); };

		auto& help = root["menuHelp"_id];
		help.name = "Help";
		auto& aboutItem = root["menuHelp"_id]["miAbout"_id];
		aboutItem.name = "About Gallery";
		aboutItem.onClick = [this] { about.open = true; };

		// 主题变化时更新勾选态（菜单自己跟踪，不依赖应用壳）
		themeSubscription = bus.on<Mk::ThemeChanged>(
			[this](const Mk::ThemeChanged& e) { darkActive = e.theme.windowBg.x < 0.5f; });

		// 菜单自己持有的 About 弹窗
		about.idname = "about";
		about["aboutOk"_id].onClick([] { ui::closePopup(); });
	}
};

inline auto statusLayout() {
	using namespace Mk::ui;
	return card("statusCard"_id)
		.margin(0)
		.padding(4)
		.child(row("statusRow"_id)
				   .margin(0)
				   .spacing(8)
				   .children(label("stPageLabel"_id, "页面"), label("stPageTitle"_id, ""),
							 spacer("stGrow"_id), labelText("stFps"_id),
							 labelText("stFrame"_id)));
}

struct StatusBar {
	static constexpr auto id = ui::Id("statusBar");
	decltype(Mk::ui::part(statusLayout())) root{statusLayout()};
	ui::ChromeSlot chromeSlot{};

	void configure(Mk::WindowCore& win) {
		root.marginY = 4;
		root.paddingX = ui::backend::Style().windowPadding.x + 12;
		root.border = true;
		root.background = ui::ColorSlot::MenuBarBg;
		auto& row = root.child;
		row["stPageLabel"_id].textColor = ui::ColorSlot::TextDisabled;
		auto& fps = row["stFps"_id];
		fps.name = "FPS";
		fps.valueFn = [] { return std::to_string(static_cast<int>(ui::backend::IO().framerate)); };
		auto& frame = row["stFrame"_id];
		frame.name = "帧";
		frame.valueFn = [window = &win] { return std::to_string(window->frameIndex()); };
	}
};
} // namespace gallery
