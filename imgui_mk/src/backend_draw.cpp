module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :backend;

namespace Mk::wg2::backend {

namespace {
ImGuiCol toImGuiCol(ColorSlot slot) {
	switch (slot) {
	case ColorSlot::Text: return ImGuiCol_Text;
	case ColorSlot::TextDisabled: return ImGuiCol_TextDisabled;
	case ColorSlot::WindowBg: return ImGuiCol_WindowBg;
	case ColorSlot::ChildBg: return ImGuiCol_ChildBg;
	case ColorSlot::PopupBg: return ImGuiCol_PopupBg;
	case ColorSlot::Border: return ImGuiCol_Border;
	case ColorSlot::BorderShadow: return ImGuiCol_BorderShadow;
	case ColorSlot::FrameBg: return ImGuiCol_FrameBg;
	case ColorSlot::FrameBgHovered: return ImGuiCol_FrameBgHovered;
	case ColorSlot::FrameBgActive: return ImGuiCol_FrameBgActive;
	case ColorSlot::TitleBg: return ImGuiCol_TitleBg;
	case ColorSlot::TitleBgActive: return ImGuiCol_TitleBgActive;
	case ColorSlot::TitleBgCollapsed: return ImGuiCol_TitleBgCollapsed;
	case ColorSlot::MenuBarBg: return ImGuiCol_MenuBarBg;
	case ColorSlot::ScrollbarBg: return ImGuiCol_ScrollbarBg;
	case ColorSlot::ScrollbarGrab: return ImGuiCol_ScrollbarGrab;
	case ColorSlot::ScrollbarGrabHovered: return ImGuiCol_ScrollbarGrabHovered;
	case ColorSlot::ScrollbarGrabActive: return ImGuiCol_ScrollbarGrabActive;
	case ColorSlot::CheckMark: return ImGuiCol_CheckMark;
	case ColorSlot::SliderGrab: return ImGuiCol_SliderGrab;
	case ColorSlot::SliderGrabActive: return ImGuiCol_SliderGrabActive;
	case ColorSlot::Button: return ImGuiCol_Button;
	case ColorSlot::ButtonHovered: return ImGuiCol_ButtonHovered;
	case ColorSlot::ButtonActive: return ImGuiCol_ButtonActive;
	case ColorSlot::Header: return ImGuiCol_Header;
	case ColorSlot::HeaderHovered: return ImGuiCol_HeaderHovered;
	case ColorSlot::HeaderActive: return ImGuiCol_HeaderActive;
	case ColorSlot::Separator: return ImGuiCol_Separator;
	case ColorSlot::SeparatorHovered: return ImGuiCol_SeparatorHovered;
	case ColorSlot::SeparatorActive: return ImGuiCol_SeparatorActive;
	case ColorSlot::ResizeGrip: return ImGuiCol_ResizeGrip;
	case ColorSlot::ResizeGripHovered: return ImGuiCol_ResizeGripHovered;
	case ColorSlot::ResizeGripActive: return ImGuiCol_ResizeGripActive;
	case ColorSlot::Tab: return ImGuiCol_Tab;
	case ColorSlot::TabHovered: return ImGuiCol_TabHovered;
	case ColorSlot::TabActive: return ImGuiCol_TabSelected;
	case ColorSlot::TabUnfocused: return ImGuiCol_TabDimmed;
	case ColorSlot::TabUnfocusedActive: return ImGuiCol_TabDimmedSelected;
	case ColorSlot::PlotLines: return ImGuiCol_PlotLines;
	case ColorSlot::PlotHistogram: return ImGuiCol_PlotHistogram;
	case ColorSlot::TableHeaderBg: return ImGuiCol_TableHeaderBg;
	case ColorSlot::TableBorderStrong: return ImGuiCol_TableBorderStrong;
	case ColorSlot::TableBorderLight: return ImGuiCol_TableBorderLight;
	case ColorSlot::TextSelectedBg: return ImGuiCol_TextSelectedBg;
	case ColorSlot::TextLink: return ImGuiCol_TextLink;
	case ColorSlot::DragDropTarget: return ImGuiCol_DragDropTarget;
	case ColorSlot::NavCursor: return ImGuiCol_NavCursor;
	case ColorSlot::ModalWindowDimBg: return ImGuiCol_ModalWindowDimBg;
	default: return ImGuiCol_Text;
	}
}
ImVec2 toIm(Vec2 v) { return ImVec2(v.x, v.y); }
ImVec4 toIm(Vec4 v) { return ImVec4(v.x, v.y, v.z, v.w); }
ImU32 toIm(Color32 c) { return static_cast<ImU32>(c); }
Color32 fromIm(ImU32 c) { return static_cast<Color32>(c); }
} // namespace

// ============ 颜色 ============

Color32 ColorU32(const Vec4& color) { return fromIm(ImGui::GetColorU32(toIm(color))); }
Color32 ColorU32(const Vec4& color, float alpha) {
	return fromIm(ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, color.w * alpha)));
}
Color32 GetStyleColorU32(ColorSlot slot) { return fromIm(ImGui::GetColorU32(toImGuiCol(slot))); }
Color32 GetStyleColorU32(ColorSlot slot, float alpha) {
	return fromIm(ImGui::GetColorU32(toImGuiCol(slot), alpha));
}
Vec4 GetStyleColorVec4(ColorSlot slot) {
	const ImVec4 c = ImGui::GetStyleColorVec4(toImGuiCol(slot));
	return Vec4{c.x, c.y, c.z, c.w};
}

// ============ 样式栈 ============

void PushStyleColor(ColorSlot slot, Vec4 color) {
	ImGui::PushStyleColor(toImGuiCol(slot), toIm(color));
}
void PushStyleColor(ColorSlot slot, Color32 color) {
	ImGui::PushStyleColor(toImGuiCol(slot), toIm(color));
}
void PopStyleColor(int count) { ImGui::PopStyleColor(count); }

namespace {
ImGuiStyleVar toImGuiStyleVarFloat(StyleVar var) {
	switch (var) {
	case StyleVar::ChildRounding: return ImGuiStyleVar_ChildRounding;
	case StyleVar::FrameRounding: return ImGuiStyleVar_FrameRounding;
	case StyleVar::PopupRounding: return ImGuiStyleVar_PopupRounding;
	case StyleVar::TabRounding: return ImGuiStyleVar_TabRounding;
	case StyleVar::GrabRounding: return ImGuiStyleVar_GrabRounding;
	case StyleVar::ChildBorderSize: return ImGuiStyleVar_ChildBorderSize;
	case StyleVar::FrameBorderSize: return ImGuiStyleVar_FrameBorderSize;
	default: return ImGuiStyleVar_FrameRounding;
	}
}
ImGuiStyleVar toImGuiStyleVarVec2(StyleVar var) {
	switch (var) {
	case StyleVar::WindowPadding: return ImGuiStyleVar_WindowPadding;
	case StyleVar::ItemSpacing: return ImGuiStyleVar_ItemSpacing;
	case StyleVar::FramePadding:
	default: return ImGuiStyleVar_FramePadding;
	}
}
} // namespace

void PushStyleVarFloat(StyleVar var, float value) {
	ImGui::PushStyleVar(toImGuiStyleVarFloat(var), value);
}
void PushStyleVarVec2(StyleVar var, Vec2 value) {
	ImGui::PushStyleVar(toImGuiStyleVarVec2(var), toIm(value));
}
void PopStyleVar(int count) { ImGui::PopStyleVar(count); }

// ============ 字体 / 文本裁剪 ============

void PushFont(FontHandle font) {
	ImFont* f = static_cast<ImFont*>(font.native);
	if (f) ImGui::PushFont(f, f->LegacySize);
}
void PopFont() { ImGui::PopFont(); }
void PushTextWrapPos(float wrapLocalPosX) { ImGui::PushTextWrapPos(wrapLocalPosX); }
void PopTextWrapPos() { ImGui::PopTextWrapPos(); }
void PushClipRect(Vec2 rectMin, Vec2 rectMax, bool intersectWithCurrentClipRect) {
	ImGui::PushClipRect(toIm(rectMin), toIm(rectMax), intersectWithCurrentClipRect);
}
void PopClipRect() { ImGui::PopClipRect(); }

// ============ 绘制列表 ============

NativeDrawList WindowDrawList() { return static_cast<NativeDrawList>(ImGui::GetWindowDrawList()); }

namespace {
ImDrawList* toList(NativeDrawList list) { return static_cast<ImDrawList*>(list); }
} // namespace

void DrawRectFilled(NativeDrawList list, Vec2 a, Vec2 b, Color32 color, float rounding) {
	toList(list)->AddRectFilled(toIm(a), toIm(b), toIm(color), rounding);
}
void DrawRect(NativeDrawList list, Vec2 a, Vec2 b, Color32 color, float rounding, float thickness) {
	toList(list)->AddRect(toIm(a), toIm(b), toIm(color), rounding, thickness, 0);
}
void DrawLine(NativeDrawList list, Vec2 a, Vec2 b, Color32 color, float thickness) {
	toList(list)->AddLine(toIm(a), toIm(b), toIm(color), thickness, ImDrawFlags_StrokeLegacy);
}
void DrawCircle(NativeDrawList list, Vec2 center, float radius, Color32 color, int segments, float thickness) {
	toList(list)->AddCircle(toIm(center), radius, toIm(color), segments, thickness);
}
void DrawCircleFilled(NativeDrawList list, Vec2 center, float radius, Color32 color, int segments) {
	toList(list)->AddCircleFilled(toIm(center), radius, toIm(color), segments);
}
void DrawRectFilledMultiColor(NativeDrawList list, Vec2 a, Vec2 b, Color32 ul, Color32 ur, Color32 br, Color32 bl) {
	toList(list)->AddRectFilledMultiColor(toIm(a), toIm(b), toIm(ul), toIm(ur), toIm(br), toIm(bl));
}
void DrawText(NativeDrawList list, Vec2 pos, std::string_view text, Color32 color, float size) {
	if (text.empty()) return;
	const float px = size > 0.0f ? size : ImGui::GetFontSize();
	toList(list)->AddText(ImGui::GetFont(), px, toIm(pos), toIm(color), text.data(), text.data() + text.size());
}
void DrawPathClear(NativeDrawList list) { toList(list)->PathClear(); }
void DrawPathLineTo(NativeDrawList list, Vec2 p) { toList(list)->PathLineTo(toIm(p)); }
void DrawPathStroke(NativeDrawList list, Color32 color, bool closed, float thickness) {
	toList(list)->PathStroke(toIm(color), thickness, closed ? ImDrawFlags_Closed : 0);
}
void DrawPathFillConvex(NativeDrawList list, Color32 color) { toList(list)->PathFillConvex(toIm(color)); }
void DrawListPushClipRect(NativeDrawList list, Vec2 rectMin, Vec2 rectMax, bool intersectWithCurrentClipRect) {
	toList(list)->PushClipRect(toIm(rectMin), toIm(rectMax), intersectWithCurrentClipRect);
}
void DrawListPopClipRect(NativeDrawList list) { toList(list)->PopClipRect(); }

} // namespace Mk::wg2::backend