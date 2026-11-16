#pragma once
// Mk::wg2 右键菜单封装
#include <imgui.h>

namespace Mk::wg2 {

// 当前 item 上右键弹出（控件绘制之后调用）
template <class F>
bool contextMenu(const char* id, F&& items, ImGuiPopupFlags flags = ImGuiPopupFlags_MouseButtonRight) {
	if (ImGui::BeginPopupContextItem(id, flags)) {
		items();
		ImGui::EndPopup();
		return true;
	}
	return false;
}

// 窗口空白处右键弹出
template <class F>
bool contextMenuWindow(const char* id, F&& items,
	ImGuiPopupFlags flags = ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems) {
	if (ImGui::BeginPopupContextWindow(id, flags)) {
		items();
		ImGui::EndPopup();
		return true;
	}
	return false;
}

// 所有 ImGui 窗口之外的空白处右键弹出
template <class F>
bool contextMenuVoid(const char* id, F&& items, ImGuiPopupFlags flags = ImGuiPopupFlags_MouseButtonRight) {
	if (ImGui::BeginPopupContextVoid(id, flags)) {
		items();
		ImGui::EndPopup();
		return true;
	}
	return false;
}

} // namespace Mk::wg2
