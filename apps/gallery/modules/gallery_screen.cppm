module mkui_gallery:screen;
import std;
import mkui;
import :actions;
import :app;
import :inspector;
import :pages;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

namespace GalleryUI {
inline auto layout() {
	using namespace Mk::ui;
	return column("galleryLayout"_id)
		.margin(0)
		.spacing(0)
		.children(
			customWidget("menuBar"_id, [] { return MenuBar{}; }),
			customWidget("content"_id, [] { return ContentArea{}; }));
}

}

struct GalleryScreen {
	Mk::EventBus* events{};
	static constexpr auto title = "mkui Widget Gallery";
	Mk::View<GalleryScreen> window;
	auto layout() { return GalleryUI::layout(); }
	Mk::EventSubscription theme, rescale, toggle;

	MenuBar& menu() { return window["menuBar"_id]; }

	ContentArea& content() { return window["content"_id]; }

	void init() {
		auto& win = window.host();
		menu().configure(win);
		content().configure(win);
		events = &win.events();
		window.addAuxFont(0.85f);
		ui::setMonoFontProvider([this] { return window.auxFont(); });
		ui::setStretch(content(), 1);
	}
};

using GalleryHandle = Mk::WindowRef<GalleryScreen>;
using InspectorHandle = Mk::WindowRef<InspectorScreen>;

inline void bindGallery(GalleryHandle main, InspectorHandle inspector) {
	auto& screen = *main.get();
	inspector.get()->parent = main.id();
	screen.events->emit(InspectorConnected{inspector.id()});

	screen.theme = screen.events->on<Mk::ThemeChanged>([main](const Mk::ThemeChanged& change) {
		if (auto* w = main.getWindow()) w->setTheme(change.theme);
	});
	screen.rescale = screen.events->on<Rescale>([main](const Rescale& change) {
		if (auto* w = main.getWindow()) w->rescale(change.pixels);
	});
	screen.toggle = screen.events->on<ToggleInspector>([inspector](const ToggleInspector&) {
		if (auto* w = inspector.getWindow()) {
			if (w->visible())
				inspector.hide();
			else
				inspector.show();
		}
	});
}
} // namespace gallery
