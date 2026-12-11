module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :backend;
import :style;

namespace {
std::unordered_map<ImGuiContext*, std::function<Mk::wg2::FontHandle()>>& monoProviders() {
	static std::unordered_map<ImGuiContext*, std::function<Mk::wg2::FontHandle()>> map;
	return map;
}
std::vector<Mk::wg2::Glyph>& extraGlyphPairs() {
	static std::vector<Mk::wg2::Glyph> v;
	return v;
}
} // namespace

namespace Mk::wg2 {

FontHandle defaultFont() {
	if (!ImGui::GetCurrentContext()) return FontHandle{};
	return FontHandle{static_cast<void*>(ImGui::GetIO().FontDefault)};
}
void setMonoFontProvider(std::function<FontHandle()> fn) {
	if (ImGuiContext* ctx = ImGui::GetCurrentContext()) monoProviders()[ctx] = std::move(fn);
}
FontHandle monoFont() {
	if (ImGuiContext* ctx = ImGui::GetCurrentContext()) {
		auto& map = monoProviders();
		const auto it = map.find(ctx);
		if (it != map.end() && it->second) {
			if (FontHandle f = it->second()) return f;
		}
	}
	return defaultFont();
}
void clearFonts() { monoProviders().clear(); }
void clearMonoFontProvider(NativeContextHandle ctx) {
	if (ctx) monoProviders().erase(static_cast<ImGuiContext*>(ctx));
}

void setExtraGlyphs(std::span<const Glyph> ranges) {
	auto& v = extraGlyphPairs();
	v.clear();
	for (std::size_t i = 0; i + 1 < ranges.size(); i += 2) {
		if (ranges[i] == 0 && ranges[i + 1] == 0) break;
		v.push_back(ranges[i]);
		v.push_back(ranges[i + 1]);
	}
}

const std::vector<Glyph>& fontGlyphRanges() {
	static std::vector<Glyph> combined;
	static const bool full = [] {
		const char* v = std::getenv("MKUI_FONT_FULL_CJK");
		return v && *v && *v != '0';
	}();
	if (full) {
		// 全量 CJK：由窗口实现直接使用原生范围表（这里返回空表示"用后端默认全量"）
		static std::vector<Glyph> fullRange;
		if (fullRange.empty()) {
			const ImWchar* base = ImGui::GetIO().Fonts->GetGlyphRangesChineseFull();
			for (const ImWchar* p = base; *p;) {
				fullRange.push_back(*p++);
				fullRange.push_back(*p++);
			}
			fullRange.push_back(0);
		}
		return fullRange;
	}

	combined.clear();
	const ImWchar* base = ImGui::GetIO().Fonts->GetGlyphRangesChineseSimplifiedCommon();
	for (const ImWchar* p = base; *p;) {
		combined.push_back(*p++);
		combined.push_back(*p++);
	}
	for (const Glyph c : extraGlyphPairs()) combined.push_back(c);
	combined.push_back(0);
	return combined;
}

FontScope::FontScope(FontHandle font) {
	if (font.native) {
		backend::PushFont(font);
		pushed = true;
	}
}
FontScope::~FontScope() {
	if (pushed) backend::PopFont();
}

} // namespace Mk::wg2
