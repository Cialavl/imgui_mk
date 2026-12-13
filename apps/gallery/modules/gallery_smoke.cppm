module mkui_gallery:smoke;
import std;
import mkui;
import :content;
import :pages_layout;
import :pages_foundation;
import :pages_atoms;
import :pages_containers;
import :pages_application;
import :app;
import :inspector;
import :pages;
import :screen;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

// 仅 --smoke 启用。按照导航顺序检查每个演示区的实际绘制。
template <class Page, class Visitor> void visitDemos(Page& page, Visitor& visit) {
	if constexpr (requires { page.frame; })
		visit(page.frame, page.content.title);
	else
		std::apply([&](auto&... child) { (visitDemos(child, visit), ...); }, page.children);
}

inline int runSmoke(GalleryHandle main, InspectorHandle inspector) {
	constexpr int count = 30;
	auto& view = *main.get();
	auto& content = view.content();
	auto& book = content.root;
	auto& menu = view.menu().root;
	if (book.pageCount() != count || book.nav().pageCount() != count) {
		std::cerr << "[gallery] unexpected page count\n";
		main.requestClose();
		Mk::engine().run();
		return 2;
	}
	std::bitset<count> rendered;
	bool valid = true;
	bool inspectorLight = false;
	bool inspectorDark = false;
	int frame{};
	auto check = [&](bool condition, std::string_view what) {
		if (!condition) {
			valid = false;
			std::cerr << "[gallery] frame " << frame << " failed: " << what << '\n';
		}
	};
	int registered = 0;
	auto observe = [&](PageFrame& page, std::string_view expected) {
		const int i = registered++;
		auto& draw = page.root["demo"_id].root.body;
		draw = [&, i, expected, original = std::move(draw)](const ui::Vec2& pos) {
			const auto available = ui::metrics::availRegion();
			check(available.x > 1 && available.y > 1, "empty demo");
			check(book.current == i && book.nav().selected == i, "navigation selection");
			auto& title = book.footer().root.child["stPageTitle"_id];
			check(title.textFn && title.textFn() == expected && expected == book.nav().pageTitle(i),
				  "footer");
			original(pos);
			rendered.set(i);
		};
	};
	std::apply([&](auto&... group) { (visitDemos(group, observe), ...); }, book.pages);
	check(registered == count, "catalog size");
	const int start = book.current;
	auto light = [] { return ui::backend::GetStyleColorVec4(ui::ColorSlot::WindowBg).x > 0.5f; };
	inspector.getWindow()->setContinuousRendering(true);
	inspector.getWindow()->onFrame([&, light] {
		if (light())
			inspectorLight = true;
		else if (inspectorLight)
			inspectorDark = true;
	});
	main.getWindow()->setContinuousRendering(true);
	main.getWindow()->setFrameLimit(30);
	main.getWindow()->onFrame([&] {
		++frame;
		if (!inspector) {
			check(false, "inspector released early");
			main.requestClose();
			return;
		}
		if (frame <= count) {
			if (frame > 1)
				content.stepPage(1);
			check(book.current == (start + frame - 1) % count, "page forward");
			return;
		}
		switch (frame - count) {
		case 1:
			check(rendered.all(), "page coverage");
			content.stepPage(1);
			check(book.current == start, "forward wrap");
			book.select(0);
			content.stepPage(-1);
			check(book.current == count - 1, "backward wrap");
			menu["menuTheme"_id]["miLight"_id].onClick();
			break;
		case 4:
			check(light() && !view.menu().darkActive, "light theme");
			menu["menuTheme"_id]["miDark"_id].onClick();
			break;
		case 7:
			check(!light() && view.menu().darkActive, "dark theme");
			check(inspectorLight && inspectorDark, "inspector theme");
			inspector.get()->state.volume = 0.25f;
			inspector.requestClose();
			break;
		case 9:
			check(!inspector.getWindow()->visible(), "close hides inspector");
			menu["menuWindow"_id]["miInspector"_id].onClick();
			break;
		case 12:
			check(inspector.getWindow()->visible() && inspector.get()->state.volume == 0.25f,
				  "reopen inspector");
			menu["menuFile"_id]["miExit"_id].onClick();
			break;
		case 13:
			check(false, "menu exit");
			Mk::engine().quit();
			break;
		}
	});
	const int status = Mk::engine().run();
	check(!main && !inspector && frame == count + 12, "window shutdown");
	std::println("[gallery] smoke: start={} pages={}/{} frames={} passed={}", start, rendered.count(),
				 count, frame, valid);
	return valid ? status : 2;
}
} // namespace gallery
