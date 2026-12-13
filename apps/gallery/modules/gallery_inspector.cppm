module mkui_gallery:inspector;
import std;
import mkui;
import :actions;

namespace gallery {
using Mk::ui::operator""_id;
namespace ui = Mk::wg2;

struct InspectorState {
	float volume = 0.6f;
	bool mute{};
	int bitFlags = 0b101;
};

namespace InspectorUI {
inline auto layout() {
	using namespace Mk::ui;
	return scroll("root"_id, column<InspectorState>("settings"_id)
		.margin(0)
		.children(separatorText("head"_id), sliderF("volume"_id),
				  checkBox("mute"_id), checkboxFlags("bit1"_id),
				  checkboxFlags("bit2"_id), checkboxFlags("bit3"_id),
				  separatorText("framesHead"_id), labelText("galFrames"_id),
				  labelText("insFrames"_id), textWrapped("note"_id)));
}

using View = decltype(layout())::View;
}

struct InspectorScreen {
	InspectorState state;
	InspectorUI::View window;
	Mk::WindowId parent;

	explicit InspectorScreen(Mk::window& win) : window(win.mountLayout(InspectorUI::layout())) {
		win.onCloseRequest([] { return Mk::CloseAction::Hide; });
		auto& root = window.root();
		root.border = false;
		root.idname = "inspector_scroll";
		auto& form = window["settings"_id];
		form.rebind(state);
		form["head"_id].name = "Independent window, own demo data";
		auto& volume = form["volume"_id];
		volume.name = "Volume";
		volume.value = &form.resource()->volume;
		auto& mute = form["mute"_id];
		mute.name = "Mute";
		mute.checked = &form.resource()->mute;
		auto flag = [this](auto& bit, const char* name, int mask) {
			bit.name = name;
			bit.flags = &state.bitFlags;
			bit.mask = mask;
		};
		flag(form["bit1"_id], "Bit A", 1);
		flag(form["bit2"_id], "Bit B", 2);
		flag(form["bit3"_id], "Bit C", 4);
		form["framesHead"_id].name = "Independent frame loops";
		auto& main = form["galFrames"_id];
		main.name = "Gallery frame";
		main.valueFn = [this] { return frameText(parent); };
		auto& local = form["insFrames"_id];
		local.name = "Inspector frame";
		local.valueFn = [this] { return std::to_string(window.frameIndex()); };
		form["note"_id].text =
			"Each window has its own UI context. Closing the Inspector hides it and preserves "
			"its settings. Closing the Gallery releases both windows.";
	}
};
} // namespace gallery
