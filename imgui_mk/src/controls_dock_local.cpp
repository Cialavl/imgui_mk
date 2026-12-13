module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :controls_dock;

// controls_dock 分区的原生操作补充实现。
// 只有本实现单元包含原生头文件；接口分区（.cppm）仍不出现任何后端类型。

namespace Mk::wg2::detail {

bool readDockDrag(const char* type, void* target, std::size_t size, bool& released) {
	const auto* payload = ImGui::GetDragDropPayload();
	if (!payload || !payload->IsDataType(type) || payload->DataSize != int(size) ||
		!ImGui::IsMousePosValid() || ImGui::GetIO().AppFocusLost) return false;
	std::memcpy(target, payload->Data, size);
	released = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
	return true;
}

void previewDock(const Rect& area) {
	ImGui::GetForegroundDrawList()->AddRectFilled({area.x, area.y}, {area.x + area.w, area.y + area.h},
		ImGui::GetColorU32(ImGuiCol_HeaderActive, .42f));
}

} // namespace Mk::wg2::detail
