module;
#include <imgui.h>

module mkui;

import :controls_dock;

// controls_dock 分区的原生操作补充实现。
// 只有本实现单元包含原生头文件；接口分区（.cppm）仍不出现任何后端类型。

namespace Mk::wg2::detail {

// 是否有拖放负载在飞：用于拖拽期间显示叶子四边的停靠热区
bool isDragDropActive() {
	return ImGui::GetDragDropPayload() != nullptr;
}

} // namespace Mk::wg2::detail
