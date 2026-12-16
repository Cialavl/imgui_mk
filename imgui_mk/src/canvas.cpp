module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :backend;
import :style;
import :widget;

namespace Mk::wg2 {

// ============ 画布 ============

Canvas Canvas::window() { return Canvas(backend::WindowDrawList()); }

void Canvas::rectFilled(const Vec2& a, const Vec2& b, Color32 c, float rounding) {
	backend::DrawRectFilled(list_, a, b, c, rounding);
}
void Canvas::rectFilled(const Rect& r, Color32 c, float rounding) {
	rectFilled(Vec2{r.x, r.y}, Vec2{r.x + r.w, r.y + r.h}, c, rounding);
}
void Canvas::rect(const Vec2& a, const Vec2& b, Color32 c, float rounding, float thickness) {
	backend::DrawRect(list_, a, b, c, rounding, thickness);
}
void Canvas::rect(const Rect& r, Color32 c, float rounding, float thickness) {
	rect(Vec2{r.x, r.y}, Vec2{r.x + r.w, r.y + r.h}, c, rounding, thickness);
}
void Canvas::line(const Vec2& a, const Vec2& b, Color32 c, float thickness) {
	backend::DrawLine(list_, a, b, c, thickness);
}
void Canvas::circle(const Vec2& center, float radius, Color32 c, int segments, float thickness) {
	backend::DrawCircle(list_, center, radius, c, segments, thickness);
}
void Canvas::circleFilled(const Vec2& center, float radius, Color32 c, int segments) {
	backend::DrawCircleFilled(list_, center, radius, c, segments);
}
void Canvas::multiColorRect(const Vec2& a, const Vec2& b, Color32 ul, Color32 ur, Color32 br, Color32 bl) {
	backend::DrawRectFilledMultiColor(list_, a, b, ul, ur, br, bl);
}
void Canvas::text(const Vec2& pos, std::string_view s, Color32 c, float size) {
	if (s.empty()) return;
	backend::DrawText(list_, pos, s, c, size);
}
void Canvas::pathClear() { backend::DrawPathClear(list_); }
void Canvas::pathLineTo(const Vec2& p) { backend::DrawPathLineTo(list_, p); }
void Canvas::pathStroke(Color32 c, bool closed, float thickness) {
	backend::DrawPathStroke(list_, c, closed, thickness);
}
void Canvas::pathFillConvex(Color32 c) { backend::DrawPathFillConvex(list_, c); }
void Canvas::pushClip(const Rect& r) {
	backend::DrawListPushClipRect(list_, Vec2{r.x, r.y}, Vec2{r.x + r.w, r.y + r.h}, true);
}
void Canvas::popClip() { backend::DrawListPopClipRect(list_); }

float Canvas::textWrapped(const Rect& box, std::string_view s, Color32 c, float size, int maxLines) {
	if (box.w <= 0.0f || s.empty()) return 0.0f;
	const float px = size > 0.0f ? size : backend::GetFontSize();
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
				const std::size_t n = utf8CharLen(static_cast<unsigned char>(s[i]));
				const std::size_t j = std::min(lineEnd, i + n);
				const float w = metrics::textSizeAt(px, s.substr(start, j - start)).x;
				if (w > box.w && best > start) break;
				best = j;
				i = j;
			}
			if (best == start) best = std::min(lineEnd, start + utf8CharLen(static_cast<unsigned char>(s[start])));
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

void Canvas::textWrapped(const WrappedTextLayout& layout, Color32 c) {
	if (layout.lines.empty()) return;
	pushClip(layout.box);
	for (std::size_t i = 0; i < layout.lines.size(); ++i) {
		const float y = layout.box.y + static_cast<float>(i) * layout.lineHeight;
		text({layout.box.x, y}, layout.lines[i], c, layout.fontSize);
	}
	popClip();
}

// ============ 命中测试 ============

Hit hitTest(std::string_view label, const Rect& r) {
	std::string id(label.empty() ? "##hit" : std::string(label));
	backend::SetCursorScreenPos(Vec2{r.x, r.y});
	Hit h;
	h.pressed = backend::InvisibleButton(id, Vec2{std::max(1.0f, r.w), std::max(1.0f, r.h)});
	h.hovered = backend::IsItemHovered();
	h.active = backend::IsItemActive();
	return h;
}

Hit hitTest(int id, std::string_view label, const Rect& r) {
	backend::PushID(id);
	const Hit h = hitTest(label, r);
	backend::PopID();
	return h;
}

// ============ 度量 ============

namespace metrics {

float fontSize() { return backend::GetFontSize(); }
float lineHeight() { return backend::GetTextLineHeightWithSpacing(); }
float frameHeight() { return backend::GetFrameHeight(); }
Vec2 itemSpacing() { return backend::Style().itemSpacing; }
Vec2 windowPadding() { return backend::Style().windowPadding; }
Vec2 textSize(std::string_view text, float wrapWidth) { return backend::CalcTextSize(text, wrapWidth); }
unsigned int frameCount() { return backend::GetFrameCount(); }
Vec2 cursorPos() { return backend::GetCursorPos(); }
Vec2 availRegion() { return backend::GetContentRegionAvail(); }

Vec2 textSizeAt(float size, std::string_view s) {
	if (s.empty()) return Vec2{0.0f, 0.0f};
	const float px = size > 0.0f ? size : backend::GetFontSize();
	return backend::CalcTextSizeAt(px, s);
}

WrappedTextLayout wrapText(Rect box, std::string_view text, float size, int maxLines) {
	WrappedTextLayout result;
	result.box = box;
	result.fontSize = size > 0 ? size : fontSize();
	result.lineHeight = result.fontSize * 1.45f;
	if (text.empty()) return result;
	// 字体接口在宽度相等时停止，向上取相邻浮点数以容纳恰好贴边的码点。
	const auto fit = [&](std::string_view part, float width) -> std::size_t {
		if (part.empty() || width <= 0) return 0;
		const char* rest{};
		ImGui::GetFont()->CalcTextSizeA(result.fontSize,
			std::nextafter(width, std::numeric_limits<float>::infinity()), 0.f,
			part.data(), part.data() + part.size(), &rest);
		return static_cast<std::size_t>(rest - part.data());
	};
	const auto truncate = [&] {
		result.truncated = true;
		if (result.lines.empty()) return;
		constexpr std::string_view dots = "...";
		const float available = box.w - textSizeAt(result.fontSize, dots).x;
		if (available < 0) return;
		auto& last = result.lines.back();
		last.resize(fit(last, available));
		last += dots;
	};
	for (;;) {
		const auto end = text.find('\n');
		auto paragraph = text.substr(0, end);
		if (paragraph.ends_with('\r')) paragraph.remove_suffix(1);
		do {
			const float height = static_cast<float>(result.lines.size() + 1) * result.lineHeight;
			if (box.w <= 0 || height > box.h ||
				(maxLines > 0 && result.lines.size() >= static_cast<std::size_t>(maxLines))) {
				truncate();
				return result;
			}
			const auto count = fit(paragraph, box.w);
			if (count == 0 && !paragraph.empty()) {
				if (textSizeAt(result.fontSize, "...").x <= box.w) {
					result.lines.emplace_back("...");
					result.height = height;
				}
				result.truncated = true;
				return result;
			}
			result.lines.emplace_back(paragraph.substr(0, count));
			result.height = height;
			paragraph.remove_prefix(count);
		} while (!paragraph.empty());
		if (end == std::string_view::npos) return result;
		text.remove_prefix(end + 1);
	}
}

float time() { return static_cast<float>(backend::GetTime()); }
float deltaTime() { return backend::IO().deltaTime; }
float mouseWheel() { return backend::IO().mouseWheel; }
float framerate() { return backend::IO().framerate; }
Vec2 cursorScreenPos() { return backend::GetCursorScreenPos(); }
Vec2 mousePos() { return backend::GetMousePos(); }
bool mouseDown(int button) { return backend::IsMouseDown(static_cast<MouseButton>(button)); }
bool mouseClicked(int button) { return backend::IsMouseClicked(static_cast<MouseButton>(button)); }
Rect screenContentRect() {
	const Vec2 p = backend::GetCursorScreenPos();
	const Vec2 a = backend::GetContentRegionAvail();
	return detail::boundChildContent({p.x, p.y, std::max(0.f, a.x), std::max(0.f, a.y)});
}
void setCursorScreenPos(const Vec2& p) { backend::SetCursorScreenPos(p); }
bool windowHovered() { return backend::IsWindowHovered(hoveredflags::ChildWindows); }
bool mouseHoveringRect(const Rect& r) {
	return backend::IsMouseHoveringRect(Vec2{r.x, r.y}, Vec2{r.x + r.w, r.y + r.h});
}
void scrollHereY(float centerRatio) { backend::SetScrollHereY(centerRatio); }
void tooltip(std::string_view text) {
	if (!text.empty()) backend::SetTooltip(text);
}
std::string clipboard() { return backend::GetClipboardText(); }

} // namespace metrics

// ============ 坐标换算 ============

Vec2 toWindowLocal(const Vec2& screenPos) {
	const Vec2 origin = backend::GetWindowPos();
	return Vec2{screenPos.x - origin.x, screenPos.y - origin.y};
}
void placeCursorWindow(const Rect& r) { backend::SetCursorPos(Vec2{r.x, r.y}); }
void placeCursorScreen(const Rect& r) { backend::SetCursorScreenPos(Vec2{r.x, r.y}); }
Rect contentRect() {
	const Vec2 p = backend::GetCursorPos();
	const Vec2 av = backend::GetContentRegionAvail();
	return Rect{p.x, p.y, av.x > 0.0f ? av.x : 0.0f, av.y > 0.0f ? av.y : 0.0f};
}

// ============ 窗口 / 弹窗辅助 ============

void setNextWindowSize(const Vec2& size, bool always) {
	backend::SetNextWindowSize(size, always ? Cond::Always : Cond::Appearing);
}
void setNextWindowPos(const Vec2& pos, bool appearingOnly) {
	backend::SetNextWindowPos(pos, appearingOnly ? Cond::Appearing : Cond::Always);
}
void windowSetSize(const Vec2& size) { backend::SetWindowSize(size); }
void windowSetPos(const Vec2& pos) { backend::SetWindowPos(pos); }
bool windowAppearing() { return backend::IsWindowAppearing(); }
Vec2 mainViewportCenter() {
	const Vec2 pos = backend::MainViewportPos();
	const Vec2 size = backend::MainViewportSize();
	return Vec2{pos.x + size.x * 0.5f, pos.y + size.y * 0.5f};
}

} // namespace Mk::wg2
