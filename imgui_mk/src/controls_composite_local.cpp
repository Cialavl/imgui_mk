module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :controls_composite;

// controls_composite 分区的原生操作补充实现。
// 只有本实现单元包含原生头文件；接口分区（.cppm）仍不出现任何后端类型。

namespace Mk::wg2::detail {

namespace {

ImGuiColorEditFlags toImGuiColorEditFlags(ColorEditFlags flags) {
	int out = 0;
	if (flags & coloreditflags::AlphaPreviewHalf) out |= ImGuiColorEditFlags_AlphaPreviewHalf;
	if (flags & coloreditflags::DisplayRGB) out |= ImGuiColorEditFlags_DisplayRGB;
	return static_cast<ImGuiColorEditFlags>(out);
}

ImGuiWindowFlags toImGuiWindowFlags(WindowFlags flags) {
	int out = 0;
	if (flags & winflags::NoTitleBar) out |= ImGuiWindowFlags_NoTitleBar;
	if (flags & winflags::NoResize) out |= ImGuiWindowFlags_NoResize;
	if (flags & winflags::NoMove) out |= ImGuiWindowFlags_NoMove;
	if (flags & winflags::NoCollapse) out |= ImGuiWindowFlags_NoCollapse;
	if (flags & winflags::NoBringToFrontOnFocus) out |= ImGuiWindowFlags_NoBringToFrontOnFocus;
	if (flags & winflags::NoScrollbar) out |= ImGuiWindowFlags_NoScrollbar;
	if (flags & winflags::NoScrollWithMouse) out |= ImGuiWindowFlags_NoScrollWithMouse;
	if (flags & winflags::NoNavFocus) out |= ImGuiWindowFlags_NoNavFocus;
	if (flags & winflags::NoBackground) out |= ImGuiWindowFlags_NoBackground;
	if (flags & winflags::NoSavedSettings) out |= ImGuiWindowFlags_NoSavedSettings;
	if (flags & winflags::AlwaysAutoResize) out |= ImGuiWindowFlags_AlwaysAutoResize;
	if (flags & winflags::AlwaysVerticalScrollbar) out |= ImGuiWindowFlags_AlwaysVerticalScrollbar;
	if (flags & winflags::HorizontalScrollbar) out |= ImGuiWindowFlags_HorizontalScrollbar;
	if (flags & winflags::MenuBar) out |= ImGuiWindowFlags_MenuBar;
	return static_cast<ImGuiWindowFlags>(out);
}

} // namespace

// ============ 颜色：三通道编辑 / 取色器与带参考色的取色器 ============

bool colorEdit3Native(std::string_view label, float* color, ColorEditFlags flags) {
	std::string l(label);
	return ImGui::ColorEdit3(l.c_str(), color, toImGuiColorEditFlags(flags));
}

bool colorPicker3Native(std::string_view label, float* color, ColorEditFlags flags) {
	std::string l(label);
	return ImGui::ColorPicker3(l.c_str(), color, toImGuiColorEditFlags(flags));
}

bool colorPicker4Native(std::string_view label, float* color, ColorEditFlags flags, const float* refColor) {
	std::string l(label);
	return ImGui::ColorPicker4(l.c_str(), color, toImGuiColorEditFlags(flags), refColor);
}

// ============ 表格：最小行高 / 排序脏标记 ============

void tableNextRowNative(float minRowHeight) {
	ImGui::TableNextRow(ImGuiTableRowFlags_None, minRowHeight);
}

void clearTableSortDirtyNative() {
	if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs()) specs->SpecsDirty = false;
}

// ============ 弹窗：带窗口标志的 BeginPopup / BeginPopupModal ============
// backend 的 BeginPopup* 入口参数是「打开标志」，与旧头文件里的窗口标志不是同一组枚举，
// 这里按窗口标志映射，保持原有调用语义。

bool beginPopupWindowFlagsNative(std::string_view id, WindowFlags flags) {
	std::string l(id);
	return ImGui::BeginPopup(l.c_str(), toImGuiWindowFlags(flags));
}

bool beginPopupModalWindowFlagsNative(std::string_view id, bool* open, WindowFlags flags) {
	std::string l(id);
	return ImGui::BeginPopupModal(l.c_str(), open, toImGuiWindowFlags(flags));
}

} // namespace Mk::wg2::detail
