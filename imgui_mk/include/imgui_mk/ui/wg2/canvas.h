#pragma once
// Mk::wg2 · 画布 / 度量 / 交互补充层
//
// 目的：让应用层不再直接调用 ImGui。
//   - Canvas：把 ImDrawList 的绘制原语包成 mkui 类型（Rect / Color32 / 字号）
//   - metrics：补上"指定字号量字 / 时间 / 输入 / 悬停 / 剪贴板 / 滚动"等度量与状态
//   - hitTest：自绘控件的命中测试（替代 InvisibleButton + IsItemHovered/IsItemActive）
//   - Col / WinFlag / Key：主题色、窗口标志、快捷键的 mkui 常量（应用层不写 ImGuiCol_* 等）
//   - window/popup 辅助：尺寸/位置/居中/关闭弹窗
//
// 说明：本头文件是 mkui 的一部分，内部仍以 ImGui 实现；应用代码只使用这里的 API。
#include <imgui.h>
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/font.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace Mk::wg2 {

// ============ 基础类型别名 ============
using Vec2 = ImVec2;
using Vec4 = ImVec4;
using Color32 = ImU32;
using Glyph = ImWchar;

// ============ 主题色索引（应用层不直接写 ImGuiCol_*） ============
// 用法：label.textColor = mk::Col::TextDisabled;（int 常量）
//       card.background = mk::col(mk::Col::ChildBg);（转成 ImGuiCol）
namespace Col {
inline constexpr int Text = ImGuiCol_Text;
inline constexpr int TextDisabled = ImGuiCol_TextDisabled;
inline constexpr int WindowBg = ImGuiCol_WindowBg;
inline constexpr int ChildBg = ImGuiCol_ChildBg;
inline constexpr int PopupBg = ImGuiCol_PopupBg;
inline constexpr int Border = ImGuiCol_Border;
inline constexpr int Separator = ImGuiCol_Separator;
inline constexpr int FrameBg = ImGuiCol_FrameBg;
inline constexpr int Button = ImGuiCol_Button;
inline constexpr int Header = ImGuiCol_Header;
inline constexpr int SliderGrab = ImGuiCol_SliderGrab;
inline constexpr int CheckMark = ImGuiCol_CheckMark;
} // namespace Col

inline ImGuiCol col(int index) { return static_cast<ImGuiCol>(index); }

// ============ 窗口标志（ChildRegion::flags / PopupModal::flags 等直接赋值） ============
enum WinFlag : int {
	WinNone = 0,
	WinNoScrollbar = ImGuiWindowFlags_NoScrollbar,
	WinNoScrollWithMouse = ImGuiWindowFlags_NoScrollWithMouse,
	WinNoBackground = ImGuiWindowFlags_NoBackground,
	WinNoResize = ImGuiWindowFlags_NoResize,
};

// ============ 颜色工具 ============
inline Color32 color(const Vec4& c) { return ImGui::GetColorU32(c); }
inline Color32 color(const Vec4& c, float alpha) {
	return ImGui::GetColorU32(Vec4{c.x, c.y, c.z, c.w * alpha});
}
inline Color32 color(int colIndex) { return ImGui::GetColorU32(col(colIndex)); }
inline Vec4 toVec4(Color32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

inline Color32 withAlpha(Color32 c, float alpha) {
	const float a = std::clamp(alpha, 0.0f, 1.0f);
	return (c & 0x00FFFFFFu) | (static_cast<Color32>(a * 255.0f + 0.5f) << IM_COL32_A_SHIFT);
}

inline Color32 mix(Color32 a, Color32 b, float t) {
	const Vec4 ca = toVec4(a);
	const Vec4 cb = toVec4(b);
	t = std::clamp(t, 0.0f, 1.0f);
	return color(Vec4{ca.x + (cb.x - ca.x) * t, ca.y + (cb.y - ca.y) * t,
		ca.z + (cb.z - ca.z) * t, ca.w + (cb.w - ca.w) * t});
}

// ============ 度量 / 状态（补 core.h 的 metrics） ============
namespace metrics {

// 指定字号量字（应用层按 fs*k 排版时用；core.h 的 textSize 只按当前默认字号）
inline Vec2 textSizeAt(float size, std::string_view s) {
	if (s.empty()) return Vec2{0.0f, 0.0f};
	return ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, s.data(), s.data() + s.size());
}

inline float time() { return static_cast<float>(ImGui::GetTime()); }
inline float deltaTime() { return ImGui::GetIO().DeltaTime; }
inline float mouseWheel() { return ImGui::GetIO().MouseWheel; }
inline float framerate() { return ImGui::GetIO().Framerate; }

inline Vec2 cursorScreenPos() { return ImGui::GetCursorScreenPos(); }
inline Vec2 mousePos() { const ImVec2 p = ImGui::GetMousePos(); return Vec2{p.x, p.y}; }
inline bool mouseDown(int button = 0) { return ImGui::IsMouseDown(button); }
inline bool mouseClicked(int button = 0) { return ImGui::IsMouseClicked(button); }
// 子窗口内「当前内容区」的屏幕矩形：Canvas 绘制用屏幕坐标，而 core.h 的 contentRect() 是窗口局部坐标
inline Rect screenContentRect() {
	const Vec2 p = ImGui::GetCursorScreenPos();
	const Vec2 a = ImGui::GetContentRegionAvail();
	return Rect{p.x, p.y, a.x > 0.0f ? a.x : 0.0f, a.y > 0.0f ? a.y : 0.0f};
}
inline void setCursorScreenPos(const Vec2& p) { ImGui::SetCursorScreenPos(p); }
inline bool windowHovered() { return ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows); }
inline bool mouseHoveringRect(const Rect& r) {
	return ImGui::IsMouseHoveringRect(Vec2{r.x, r.y}, Vec2{r.x + r.w, r.y + r.h});
}

inline void scrollHereY(float centerRatio = 0.5f) { ImGui::SetScrollHereY(centerRatio); }
inline void tooltip(std::string_view text) {
	if (text.empty()) return;
	ImGui::SetTooltip("%.*s", static_cast<int>(text.size()), text.data());
}
inline std::string clipboard() {
	const char* text = ImGui::GetClipboardText();
	return text ? std::string(text) : std::string();
}

} // namespace metrics

// ============ 自绘控件命中测试 ============
struct Hit {
	bool pressed = false;
	bool hovered = false;
	bool active = false;
};

inline Hit hitTest(std::string_view label, const Rect& r) {
	const std::string id(label.empty() ? "##hit" : label);
	ImGui::SetCursorScreenPos(Vec2{r.x, r.y});
	Hit h;
	h.pressed = ImGui::InvisibleButton(id.c_str(), Vec2{std::max(1.0f, r.w), std::max(1.0f, r.h)});
	h.hovered = ImGui::IsItemHovered();
	h.active = ImGui::IsItemActive();
	return h;
}

inline Hit hitTest(int id, std::string_view label, const Rect& r) {
	ImGui::PushID(id);
	const Hit h = hitTest(label, r);
	ImGui::PopID();
	return h;
}

namespace detail {
inline std::size_t utf8Len(unsigned char c) {
	if (c < 0x80) return 1;
	if ((c >> 5) == 0x06) return 2;
	if ((c >> 4) == 0x0E) return 3;
	if ((c >> 3) == 0x1E) return 4;
	return 1;
}
} // namespace detail

// ============ 画布：ImDrawList 的 mkui 封装 ============
class Canvas {
public:
	Canvas() = default;
	explicit Canvas(ImDrawList* list) : list_(list) {}

	static Canvas window() { return Canvas(ImGui::GetWindowDrawList()); }
	bool valid() const { return list_ != nullptr; }

	void rectFilled(const Vec2& a, const Vec2& b, Color32 c, float rounding = 0.0f) {
		list_->AddRectFilled(a, b, c, rounding);
	}
	void rectFilled(const Rect& r, Color32 c, float rounding = 0.0f) {
		rectFilled(Vec2{r.x, r.y}, Vec2{r.x + r.w, r.y + r.h}, c, rounding);
	}
	void rect(const Vec2& a, const Vec2& b, Color32 c, float rounding = 0.0f, float thickness = 1.0f) {
		list_->AddRect(a, b, c, rounding, thickness);   // 1.92：AddRect 参数序改为 (rounding, thickness, flags)
	}
	void rect(const Rect& r, Color32 c, float rounding = 0.0f, float thickness = 1.0f) {
		rect(Vec2{r.x, r.y}, Vec2{r.x + r.w, r.y + r.h}, c, rounding, thickness);
	}
	void line(const Vec2& a, const Vec2& b, Color32 c, float thickness = 1.0f) {
		list_->AddLine(a, b, c, thickness);
	}
	void circle(const Vec2& center, float radius, Color32 c, int segments = 0, float thickness = 1.0f) {
		list_->AddCircle(center, radius, c, segments, thickness);
	}
	void circleFilled(const Vec2& center, float radius, Color32 c, int segments = 0) {
		list_->AddCircleFilled(center, radius, c, segments);
	}
	void multiColorRect(const Vec2& a, const Vec2& b, Color32 ul, Color32 ur, Color32 br, Color32 bl) {
		list_->AddRectFilledMultiColor(a, b, ul, ur, br, bl);
	}
	void text(const Vec2& pos, std::string_view s, Color32 c, float size = 0.0f) {
		if (s.empty()) return;
		const float px = size > 0.0f ? size : ImGui::GetFontSize();
		list_->AddText(ImGui::GetFont(), px, pos, c, s.data(), s.data() + s.size());
	}
	void pathClear() { list_->PathClear(); }
	void pathLineTo(const Vec2& p) { list_->PathLineTo(p); }
	void pathStroke(Color32 c, bool closed = false, float thickness = 1.0f) {
		list_->PathStroke(c, thickness, closed ? ImDrawFlags_Closed : 0);   // 1.92：PathStroke 改为 (col, thickness, flags)
	}
	void pathFillConvex(Color32 c) { list_->PathFillConvex(c); }
	void pushClip(const Rect& r) {
		list_->PushClipRect(Vec2{r.x, r.y}, Vec2{r.x + r.w, r.y + r.h}, true);
	}
	void popClip() { list_->PopClipRect(); }

	// UTF-8 自动换行文本：返回占用高度（maxLines > 0 时超出省略）
	float textWrapped(const Rect& box, std::string_view s, Color32 c, float size = 0.0f, int maxLines = 0) {
		if (box.w <= 0.0f || s.empty()) return 0.0f;
		const float px = size > 0.0f ? size : ImGui::GetFontSize();
		const float lineH = px * 1.45f;
		float y = box.y;
		int lines = 0;
		std::size_t pos = 0;
		while (pos < s.size()) {
			if (maxLines > 0 && lines >= maxLines) break;
			std::size_t lineEnd = s.find('\n', pos);
			if (lineEnd == std::string_view::npos) lineEnd = s.size();
			std::size_t start = pos;
			while (start < lineEnd) {
				std::size_t best = start;
				for (std::size_t i = start; i < lineEnd;) {
					const std::size_t n = detail::utf8Len(static_cast<unsigned char>(s[i]));
					const std::size_t j = std::min(lineEnd, i + n);
					const float w = metrics::textSizeAt(px, s.substr(start, j - start)).x;
					if (w > box.w && best > start) break;
					best = j;
					i = j;
				}
				if (best == start) best = std::min(lineEnd, start + detail::utf8Len(static_cast<unsigned char>(s[start])));
				text(Vec2{box.x, y}, s.substr(start, best - start), c, px);
				y += lineH;
				++lines;
				if (maxLines > 0 && lines >= maxLines) return y - box.y;
				start = best;
			}
			pos = lineEnd + 1;
		}
		return y - box.y;
	}

private:
	ImDrawList* list_ = nullptr;
};

// ============ 窗口 / 弹窗辅助 ============
// Begin 之前的尺寸/位置设置（弹窗是 auto-fit 的，必须在 Begin 前给定尺寸）
inline void setNextWindowSize(const Vec2& size, bool always = true) {
	ImGui::SetNextWindowSize(size, always ? ImGuiCond_Always : ImGuiCond_Appearing);
}
inline void setNextWindowPos(const Vec2& pos, bool appearingOnly = true) {
	ImGui::SetNextWindowPos(pos, appearingOnly ? ImGuiCond_Appearing : ImGuiCond_Always);
}
inline void windowSetSize(const Vec2& size) { ImGui::SetWindowSize(size); }
inline void windowSetPos(const Vec2& pos) { ImGui::SetWindowPos(pos); }
inline bool windowAppearing() { return ImGui::IsWindowAppearing(); }
inline Vec2 mainViewportCenter() {
	const ImGuiViewport* vp = ImGui::GetMainViewport();
	return Vec2{vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f};
}
inline void closePopup() { ImGui::CloseCurrentPopup(); }

// ============ 快捷键键位（应用层不写 ImGuiKey_*） ============
enum class Key : int {
	A = ImGuiKey_A, B = ImGuiKey_B, C = ImGuiKey_C, D = ImGuiKey_D, E = ImGuiKey_E,
	F = ImGuiKey_F, G = ImGuiKey_G, H = ImGuiKey_H, I = ImGuiKey_I, J = ImGuiKey_J,
	K = ImGuiKey_K, L = ImGuiKey_L, M = ImGuiKey_M, N = ImGuiKey_N, O = ImGuiKey_O,
	P = ImGuiKey_P, Q = ImGuiKey_Q, R = ImGuiKey_R, S = ImGuiKey_S, T = ImGuiKey_T,
	U = ImGuiKey_U, V = ImGuiKey_V, W = ImGuiKey_W, X = ImGuiKey_X, Y = ImGuiKey_Y, Z = ImGuiKey_Z,
	Digit0 = ImGuiKey_0, Digit1 = ImGuiKey_1, Digit2 = ImGuiKey_2, Digit3 = ImGuiKey_3,
	Digit4 = ImGuiKey_4, Digit5 = ImGuiKey_5, Digit6 = ImGuiKey_6, Digit7 = ImGuiKey_7,
	Digit8 = ImGuiKey_8, Digit9 = ImGuiKey_9,
	Enter = ImGuiKey_Enter, Escape = ImGuiKey_Escape, Space = ImGuiKey_Space,
	F1 = ImGuiKey_F1, F2 = ImGuiKey_F2, F3 = ImGuiKey_F3, F4 = ImGuiKey_F4,
	F5 = ImGuiKey_F5, F6 = ImGuiKey_F6, F7 = ImGuiKey_F7, F8 = ImGuiKey_F8,
	F9 = ImGuiKey_F9, F10 = ImGuiKey_F10, F11 = ImGuiKey_F11, F12 = ImGuiKey_F12,
	PageUp = ImGuiKey_PageUp, PageDown = ImGuiKey_PageDown,
	Left = ImGuiKey_LeftArrow, Right = ImGuiKey_RightArrow, Up = ImGuiKey_UpArrow, Down = ImGuiKey_DownArrow,
};

inline ImGuiKey toImGuiKey(Key key) { return static_cast<ImGuiKey>(key); }

template<class WindowT>
inline void addShortcut(WindowT& window, Key key, std::function<void()> fn,
	bool ctrl = false, bool shift = false, bool alt = false) {
	window.addShortcut(toImGuiKey(key), std::move(fn), ctrl, shift, alt);
}

} // namespace Mk::wg2
