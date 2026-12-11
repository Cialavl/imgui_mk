module;
#include <imgui.h>
#include <GLFW/glfw3.h>

module mkui;

import std;
import :types;
import :backend;
import :style;

namespace Mk::wg2 {

namespace {
ImVec4 toIm(Vec4 v) { return ImVec4(v.x, v.y, v.z, v.w); }
ImVec2 toIm(Vec2 v) { return ImVec2(v.x, v.y); }

float pick(float absOrSentinel, float ratio, float fontSize) {
	return absOrSentinel >= 0.0f ? absOrSentinel : ratio * fontSize;
}
} // namespace

namespace detail {

Theme& defaultThemeSlot() {
	static Theme theme = Theme::dark();
	return theme;
}

void applyThemeToContext(NativeContextHandle ctx, const Theme& t) {
	if (!ctx) return;
	detail::bumpCacheGeneration();
	ImGuiContext* previous = ImGui::GetCurrentContext();
	ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx));
	ImGuiStyle& s = ImGui::GetStyle();

	s.WindowRounding = t.rounding;
	s.ChildRounding = t.rounding;
	s.PopupRounding = t.rounding;
	s.FrameRounding = t.frameRounding;
	s.GrabRounding = t.frameRounding;
	s.ScrollbarRounding = t.rounding;
	s.TabRounding = t.frameRounding;

	const float F = t.fontSize;
	const float D = t.density > 0.0f ? t.density : 1.0f;
	s.WindowPadding = ImVec2(pick(t.windowPadding, 0.40f, F) * D, pick(t.windowPadding, 0.40f, F) * D);
	s.FramePadding = ImVec2(pick(t.framePaddingX, 0.38f, F) * D, pick(t.framePaddingY, 0.16f, F) * D);
	s.ItemSpacing = ImVec2(pick(t.itemSpacingX, 0.42f, F) * D, pick(t.itemSpacingY, 0.23f, F) * D);
	s.IndentSpacing = pick(t.indentWidth, 0.90f, F) * D;
	s.GrabMinSize = 0.55f * F * D;
	s.ScrollbarSize = 0.78f * F * D;
	s.WindowBorderSize = 1.0f;
	s.ChildBorderSize = 1.0f;
	s.FrameBorderSize = 0.0f;
	s.WindowTitleAlign = ImVec2(0.0f, 0.5f);
	s.ButtonTextAlign = ImVec2(0.5f, 0.5f);

	ImVec4* c = s.Colors;
	c[ImGuiCol_Text] = toIm(t.text);
	c[ImGuiCol_TextDisabled] = toIm(t.textDisabled);
	c[ImGuiCol_WindowBg] = toIm(t.windowBg);
	c[ImGuiCol_ChildBg] = toIm(t.childBg);
	c[ImGuiCol_PopupBg] = ImVec4(t.popupBg.x, t.popupBg.y, t.popupBg.z, 0.98f);
	c[ImGuiCol_Border] = toIm(t.border);
	c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
	c[ImGuiCol_FrameBg] = toIm(t.frameBg);
	c[ImGuiCol_FrameBgHovered] = toIm(t.frameBgHover);
	c[ImGuiCol_FrameBgActive] = toIm(t.frameBgActive);
	c[ImGuiCol_TitleBg] = toIm(t.header);
	c[ImGuiCol_TitleBgActive] = toIm(t.headerActive);
	c[ImGuiCol_TitleBgCollapsed] = toIm(t.header);
	c[ImGuiCol_MenuBarBg] = toIm(t.header);
	c[ImGuiCol_ScrollbarBg] = toIm(t.frameBg);
	c[ImGuiCol_ScrollbarGrab] = toIm(t.border);
	c[ImGuiCol_ScrollbarGrabHovered] = toIm(t.textDisabled);
	c[ImGuiCol_ScrollbarGrabActive] = toIm(t.text);
	c[ImGuiCol_CheckMark] = toIm(t.accent);
	c[ImGuiCol_SliderGrab] = toIm(t.accent);
	c[ImGuiCol_SliderGrabActive] = toIm(t.accentActive);
	c[ImGuiCol_Button] = toIm(t.button);
	c[ImGuiCol_ButtonHovered] = toIm(t.buttonHovered);
	c[ImGuiCol_ButtonActive] = toIm(t.buttonActive);
	c[ImGuiCol_Header] = toIm(t.header);
	c[ImGuiCol_HeaderHovered] = toIm(t.headerHovered);
	c[ImGuiCol_HeaderActive] = toIm(t.headerActive);
	c[ImGuiCol_Separator] = toIm(t.border);
	c[ImGuiCol_SeparatorHovered] = toIm(t.headerHovered);
	c[ImGuiCol_SeparatorActive] = toIm(t.accent);
	c[ImGuiCol_ResizeGrip] = toIm(t.border);
	c[ImGuiCol_ResizeGripHovered] = toIm(t.accentHover);
	c[ImGuiCol_ResizeGripActive] = toIm(t.accentActive);
	c[ImGuiCol_Tab] = toIm(t.header);
	c[ImGuiCol_TabHovered] = toIm(t.accentHover);
	c[ImGuiCol_TabActive] = toIm(t.accent);
	c[ImGuiCol_TabUnfocused] = toIm(t.header);
	c[ImGuiCol_TabUnfocusedActive] = toIm(t.headerHovered);
	c[ImGuiCol_PlotLines] = toIm(t.accent);
	c[ImGuiCol_PlotHistogram] = toIm(t.accent);
	c[ImGuiCol_TableHeaderBg] = toIm(t.header);
	c[ImGuiCol_TableBorderStrong] = toIm(t.border);
	c[ImGuiCol_TableBorderLight] = ImVec4(t.border.x, t.border.y, t.border.z, t.border.w * 0.5f);
	c[ImGuiCol_TextSelectedBg] = ImVec4(t.accent.x, t.accent.y, t.accent.z, 0.35f);
	c[ImGuiCol_TextLink] = toIm(t.textLink);
	c[ImGuiCol_DragDropTarget] = toIm(t.accent);
	c[ImGuiCol_NavCursor] = toIm(t.accent);
	c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.10f, 0.10f, 0.12f, 0.55f);
	ImGui::SetCurrentContext(previous);
}

void pushTheme(const Theme& t) {
	backend::PushStyleColor(ColorSlot::Text, t.text);
	backend::PushStyleColor(ColorSlot::TextDisabled, t.textDisabled);
	backend::PushStyleColor(ColorSlot::WindowBg, t.windowBg);
	backend::PushStyleColor(ColorSlot::ChildBg, t.childBg);
	backend::PushStyleColor(ColorSlot::PopupBg, t.popupBg);
	backend::PushStyleColor(ColorSlot::Border, t.border);
	backend::PushStyleColor(ColorSlot::FrameBg, t.frameBg);
	backend::PushStyleColor(ColorSlot::FrameBgHovered, t.frameBgHover);
	backend::PushStyleColor(ColorSlot::FrameBgActive, t.frameBgActive);
	backend::PushStyleColor(ColorSlot::TextLink, t.textLink);
	backend::PushStyleColor(ColorSlot::TextSelectedBg,
		Vec4(t.accent.x, t.accent.y, t.accent.z, 0.35f));
	backend::PushStyleColor(ColorSlot::Button, t.button);
	backend::PushStyleColor(ColorSlot::ButtonHovered, t.buttonHovered);
	backend::PushStyleColor(ColorSlot::ButtonActive, t.buttonActive);
	backend::PushStyleColor(ColorSlot::Header, t.header);
	backend::PushStyleColor(ColorSlot::HeaderHovered, t.headerHovered);
	backend::PushStyleColor(ColorSlot::HeaderActive, t.headerActive);
	backend::PushStyleColor(ColorSlot::CheckMark, t.accent);
	backend::PushStyleColor(ColorSlot::SliderGrab, t.accent);
	backend::PushStyleColor(ColorSlot::SliderGrabActive, t.accentActive);
	backend::PushStyleColor(ColorSlot::Separator, t.border);
	backend::PushStyleColor(ColorSlot::PlotLines, t.accent);
	backend::PushStyleColor(ColorSlot::PlotHistogram, t.accent);
	backend::PushStyleColor(ColorSlot::Tab, t.header);
	backend::PushStyleColor(ColorSlot::TabHovered, t.accentHover);
	backend::PushStyleColor(ColorSlot::TabActive, t.accent);
	backend::PushStyleColor(ColorSlot::TableHeaderBg, t.header);

	const float D = t.density > 0.0f ? t.density : 1.0f;
	backend::PushStyleVarFloat(StyleVar::FrameRounding, t.frameRounding);
	backend::PushStyleVarVec2(StyleVar::FramePadding,
		Vec2(pick(t.framePaddingX, 0.38f, t.fontSize) * D, pick(t.framePaddingY, 0.16f, t.fontSize) * D));
	backend::PushStyleVarVec2(StyleVar::ItemSpacing,
		Vec2(pick(t.itemSpacingX, 0.42f, t.fontSize) * D, pick(t.itemSpacingY, 0.23f, t.fontSize) * D));
}

void popTheme() {
	backend::PopStyleColor(27);
	backend::PopStyleVar(3);
}

} // namespace detail

void applyTheme(const Theme& theme) { detail::applyThemeToContext(backend::GetCurrentContext(), theme); }
const Theme& defaultTheme() { return detail::defaultThemeSlot(); }
void setDefaultTheme(const Theme& theme) { detail::defaultThemeSlot() = theme; }

float dpiScale() {
	static const float cached = [] {
		if (!glfwInit()) return 1.0f;
		if (GLFWmonitor* m = glfwGetPrimaryMonitor()) {
			float x = 1.0f, y = 1.0f;
			glfwGetMonitorContentScale(m, &x, &y);
			return (x > 0.0f && y > 0.0f) ? (x + y) * 0.5f : 1.0f;
		}
		return 1.0f;
	}();
	return cached;
}

Theme scaledForMonitor(const Theme& theme) {
	Theme r = theme;
	r.fontSize = theme.fontSize * dpiScale();
	return r;
}

Color32 color(const Vec4& c) { return backend::ColorU32(c); }
Color32 color(const Vec4& c, float alpha) { return backend::ColorU32(c, alpha); }
Color32 color(ColorSlot slot) { return backend::GetStyleColorU32(slot); }
Color32 color(ColorSlot slot, float alpha) { return backend::GetStyleColorU32(slot, alpha); }
Vec4 toVec4(Color32 c) {
	const float a = static_cast<float>((c >> 24) & 0xFF) / 255.0f;
	const float b = static_cast<float>((c >> 16) & 0xFF) / 255.0f;
	const float g = static_cast<float>((c >> 8) & 0xFF) / 255.0f;
	const float r = static_cast<float>(c & 0xFF) / 255.0f;
	return Vec4{r, g, b, a};
}
Color32 withAlpha(Color32 c, float alpha) {
	const float a = std::clamp(alpha, 0.0f, 1.0f);
	const Color32 ai = static_cast<Color32>(a * 255.0f + 0.5f);
	return (c & 0x00FFFFFFu) | (ai << 24);
}
Color32 mix(Color32 a, Color32 b, float t) {
	const Vec4 ca = toVec4(a);
	const Vec4 cb = toVec4(b);
	t = std::clamp(t, 0.0f, 1.0f);
	return color(Vec4{ca.x + (cb.x - ca.x) * t, ca.y + (cb.y - ca.y) * t,
		ca.z + (cb.z - ca.z) * t, ca.w + (cb.w - ca.w) * t});
}

} // namespace Mk::wg2
