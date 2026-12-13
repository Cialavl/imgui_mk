module;
#include "native_texture.h"

module mkui;

import std;
import :types;
import :backend;
import :style;

namespace Mk::wg2::backend {

namespace {
ImVec2 toIm(Vec2 v) { return ImVec2(v.x, v.y); }
ImVec4 toIm(Vec4 v) { return ImVec4(v.x, v.y, v.z, v.w); }
ImGuiDir toImGuiDir(Dir d) {
	switch (d) {
	case Dir::Left: return ImGuiDir_Left;
	case Dir::Right: return ImGuiDir_Right;
	case Dir::Up: return ImGuiDir_Up;
	case Dir::Down: return ImGuiDir_Down;
	default: return ImGuiDir_Right;
	}
}
ImGuiTreeNodeFlags toImGuiTreeNodeFlags(TreeNodeFlags flags) {
	int out = 0;
	if (flags & treeflags::DefaultOpen) out |= ImGuiTreeNodeFlags_DefaultOpen;
	if (flags & treeflags::Framed) out |= ImGuiTreeNodeFlags_Framed;
	if (flags & treeflags::SpanAvailWidth) out |= ImGuiTreeNodeFlags_SpanAvailWidth;
	return static_cast<ImGuiTreeNodeFlags>(out);
}
ImGuiSelectableFlags toImGuiSelectableFlags(SelectableFlags flags) {
	int out = 0;
	if (flags & selectableflags::AllowDoubleClick) out |= ImGuiSelectableFlags_AllowDoubleClick;
	if (flags & selectableflags::SpanAllColumns) out |= ImGuiSelectableFlags_SpanAllColumns;
	return static_cast<ImGuiSelectableFlags>(out);
}
ImGuiButtonFlags toImGuiButtonFlags(ButtonFlags flags) {
	int out = 0;
	if (flags & buttonflags::MouseButtonLeft) out |= ImGuiButtonFlags_MouseButtonLeft;
	return static_cast<ImGuiButtonFlags>(out);
}
ImGuiColorEditFlags toImGuiColorEditFlags(ColorEditFlags flags) {
	int out = 0;
	if (flags & coloreditflags::AlphaPreviewHalf) out |= ImGuiColorEditFlags_AlphaPreviewHalf;
	if (flags & coloreditflags::DisplayRGB) out |= ImGuiColorEditFlags_DisplayRGB;
	return static_cast<ImGuiColorEditFlags>(out);
}
} // namespace

// ============ 文本 ============

void TextUnformatted(std::string_view text) {
	if (text.empty()) text = "";
	ImGui::TextUnformatted(text.data(), text.data() + text.size());
}
void TextUnformattedRange(std::string_view text, std::size_t begin, std::size_t end) {
	end = std::min(end, text.size());
	begin = std::min(begin, end);
	TextUnformatted(text.substr(begin, end - begin));
}
void TextRaw(std::string_view formatted) { TextUnformatted(formatted); }
void TextColored(Vec4 color, std::string_view text) {
	ImGui::PushStyleColor(ImGuiCol_Text, toIm(color));
	TextUnformatted(text);
	ImGui::PopStyleColor();
}
void TextDisabled(std::string_view text) {
	ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
	TextUnformatted(text);
	ImGui::PopStyleColor();
}
void TextWrapped(std::string_view text) { ImGui::TextWrapped("%s", std::string(text).c_str()); }
bool TextLink(std::string_view label) {
	std::string copy(label);
	return ImGui::TextLink(copy.c_str());
}
void TextLinkOpenURL(std::string_view label, std::string_view url) {
	std::string l(label);
	std::string u(url);
	ImGui::TextLinkOpenURL(l.c_str(), u.empty() ? nullptr : u.c_str());
}
void Bullet() { ImGui::Bullet(); }
void BulletText(std::string_view text) { ImGui::BulletText("%s", std::string(text).c_str()); }
void Separator() { ImGui::Separator(); }
void SeparatorText(std::string_view text) { ImGui::SeparatorText(std::string(text).c_str()); }
void SameLine(float offsetFromStartX, float spacing) { ImGui::SameLine(offsetFromStartX, spacing); }
void NewLine() { ImGui::NewLine(); }
void Spacing() { ImGui::Spacing(); }
void Indent(float width) { ImGui::Indent(width); }
void Unindent(float width) { ImGui::Unindent(width); }
void Dummy(Vec2 size) { ImGui::Dummy(toIm(size)); }
void AlignTextToFramePadding() { ImGui::AlignTextToFramePadding(); }
void SetTooltip(std::string_view text) { ImGui::SetTooltip("%s", std::string(text).c_str()); }
bool BeginTooltip() { return ImGui::BeginTooltip(); }
bool BeginItemTooltip() { return ImGui::BeginItemTooltip(); }
void EndTooltip() { ImGui::EndTooltip(); }
void CloseCurrentPopup() { ImGui::CloseCurrentPopup(); }

// ============ 原子控件 ============

bool Button(std::string_view label, Vec2 size) {
	std::string l(label);
	return ImGui::Button(l.c_str(), toIm(size));
}
bool SmallButton(std::string_view label) {
	std::string l(label);
	return ImGui::SmallButton(l.c_str());
}
bool ArrowButton(std::string_view id, Dir dir) {
	std::string l(id);
	return ImGui::ArrowButton(l.c_str(), toImGuiDir(dir));
}
bool InvisibleButton(std::string_view id, Vec2 size, ButtonFlags flags) {
	std::string l(id);
	return ImGui::InvisibleButton(l.c_str(), toIm(size), toImGuiButtonFlags(flags));
}
bool Checkbox(std::string_view label, bool* value) {
	std::string l(label);
	return ImGui::Checkbox(l.c_str(), value);
}
bool CheckboxFlags(std::string_view label, int* flags, int flagsValue) {
	std::string l(label);
	return ImGui::CheckboxFlags(l.c_str(), flags, flagsValue);
}
bool RadioButton(std::string_view label, bool active) {
	std::string l(label);
	return ImGui::RadioButton(l.c_str(), active);
}
bool RadioButtonPtr(std::string_view label, bool* value) {
	if (!value || !RadioButton(label, *value)) return false;
	*value = true;
	return true;
}
bool Selectable(std::string_view label, bool selected, SelectableFlags flags, Vec2 size) {
	std::string l(label);
	return ImGui::Selectable(l.c_str(), selected, toImGuiSelectableFlags(flags), toIm(size));
}
bool MenuItem(std::string_view label, std::string_view shortcut, bool selected, bool enabled) {
	std::string l(label);
	std::string s(shortcut);
	return ImGui::MenuItem(l.c_str(), s.empty() ? nullptr : s.c_str(), selected, enabled);
}
bool CollapsingHeader(std::string_view label, TreeNodeFlags flags) {
	std::string l(label);
	return ImGui::CollapsingHeader(l.c_str(), toImGuiTreeNodeFlags(flags));
}
bool TreeNodeEx(std::string_view label, TreeNodeFlags flags) {
	std::string l(label);
	return ImGui::TreeNodeEx(l.c_str(), toImGuiTreeNodeFlags(flags));
}
void TreePop() { ImGui::TreePop(); }
void SetNextItemOpen(bool open, Cond cond) {
	ImGui::SetNextItemOpen(open, cond == Cond::Appearing ? ImGuiCond_Appearing : ImGuiCond_Always);
}
void ProgressBar(float fraction, Vec2 size, std::string_view overlay) {
	std::string o(overlay);
	ImGui::ProgressBar(fraction, toIm(size), o.empty() ? nullptr : o.c_str());
}
void PlotLines(std::string_view label, const float* values, int valuesCount, int valuesOffset,
	std::string_view overlay, float scaleMin, float scaleMax, Vec2 graphSize, int stride) {
	std::string l(label);
	std::string o(overlay);
	ImGui::PlotLines(l.c_str(), values, valuesCount, valuesOffset, o.empty() ? nullptr : o.c_str(),
		scaleMin, scaleMax, toIm(graphSize), stride);
}
void PlotHistogram(std::string_view label, const float* values, int valuesCount, int valuesOffset,
	std::string_view overlay, float scaleMin, float scaleMax, Vec2 graphSize, int stride) {
	std::string l(label);
	std::string o(overlay);
	ImGui::PlotHistogram(l.c_str(), values, valuesCount, valuesOffset, o.empty() ? nullptr : o.c_str(),
		scaleMin, scaleMax, toIm(graphSize), stride);
}

void Image(TextureHandle texture, Vec2 size, Vec2 uv0, Vec2 uv1, Vec4 tintColor, Vec4 borderColor) {
	const auto ref = mkui_native::resolve(textureOr(texture).id);
	if (!ref._TexData) { ImGui::Dummy(toIm(size)); return; }
	ImGui::Image(ref, toIm(size), toIm(uv0), toIm(uv1), toIm(tintColor), toIm(borderColor));
}
bool ImageButton(std::string_view id, TextureHandle texture, Vec2 size, Vec2 uv0, Vec2 uv1,
	Vec4 backgroundColor, Vec4 tintColor) {
	std::string l(id);
	const auto ref = mkui_native::resolve(textureOr(texture).id);
	if (!ref._TexData) {
		const auto pad = ImGui::GetStyle().FramePadding;
		return ImGui::InvisibleButton(l.c_str(), {size.x + 2 * pad.x, size.y + 2 * pad.y});
	}
	return ImGui::ImageButton(l.c_str(), ref, toIm(size), toIm(uv0), toIm(uv1),
		toIm(backgroundColor), toIm(tintColor));
}

bool ColorButton(std::string_view descId, Vec4 color, ColorEditFlags flags, Vec2 size) {
	std::string l(descId);
	return ImGui::ColorButton(l.c_str(), toIm(color), toImGuiColorEditFlags(flags), toIm(size));
}
bool ColorEdit4(std::string_view label, float color[4], ColorEditFlags flags) {
	std::string l(label);
	return ImGui::ColorEdit4(l.c_str(), color, toImGuiColorEditFlags(flags));
}
bool ColorPicker4(std::string_view label, float color[4], ColorEditFlags flags) {
	std::string l(label);
	return ImGui::ColorPicker4(l.c_str(), color, toImGuiColorEditFlags(flags));
}
void SetColorEditOptions(ColorEditFlags flags) {
	ImGui::SetColorEditOptions(toImGuiColorEditFlags(flags));
}

} // namespace Mk::wg2::backend
