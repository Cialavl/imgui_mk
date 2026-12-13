module mkui_gallery:actions;
import std;
import mkui;

namespace gallery {
namespace ui = Mk::wg2;

// 事件只在本画廊的 UI 线程上分发。跨窗口关联保存代次 ID。
struct OpenFile {};

struct ToggleInspector {};

struct InspectorConnected {
	Mk::WindowId id;
};

struct Rescale {
	float pixels;
};

inline std::string frameText(Mk::WindowId id) {
	if (const auto* window = Mk::engine().getWindow(id))
		return std::to_string(window->frameIndex());
	return "-";
}
} // namespace gallery
