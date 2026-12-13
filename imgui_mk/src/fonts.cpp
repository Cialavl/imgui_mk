module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :backend;
import :style;
import :window;
import :engine;

namespace {
using MonoProvider = std::function<Mk::wg2::FontHandle()>;
std::unordered_map<ImGuiContext*, std::shared_ptr<MonoProvider>> monoProviders;
} // namespace

namespace Mk::wg2 {

FontHandle defaultFont() {
	if (!ImGui::GetCurrentContext()) return FontHandle{};
	return FontHandle{static_cast<void*>(ImGui::GetIO().FontDefault)};
}
void setMonoFontProvider(std::function<FontHandle()> fn) {
	if (ImGuiContext* ctx = ImGui::GetCurrentContext()) {
		if (!fn) { clearMonoFontProvider(ctx); return; }
		auto next = std::make_shared<MonoProvider>(std::move(fn));
		monoProviders[ctx].swap(next);
	}
}
FontHandle monoFont() {
	if (ImGuiContext* ctx = ImGui::GetCurrentContext()) {
		const auto it = monoProviders.find(ctx);
		if (it != monoProviders.end()) {
			// 回调可以替换或注销自己，调用结束前保留当前可调用对象。
			auto provider = it->second;
			if (FontHandle f = (*provider)()) return f;
		}
	}
	return defaultFont();
}
void clearFonts() { auto retired = std::exchange(monoProviders, {}); }
void clearMonoFontProvider(NativeContextHandle ctx) {
	if (ctx) { auto retired = monoProviders.extract(static_cast<ImGuiContext*>(ctx)); }
}

std::vector<Glyph> detail::buildGlyphRanges(std::span<const Glyph> extra) {
	// 基础范围与窗口无关，建窗前也可以查询。只有合并后的范围表由各宿主独立持有。
	static const auto base = [] {
		const char* v = std::getenv("MKUI_FONT_FULL_CJK");
		ImFontAtlas atlas;
		const auto* p = v && *v && *v != '0' ? atlas.GetGlyphRangesChineseFull()
			: atlas.GetGlyphRangesChineseSimplifiedCommon();
		const auto* first = p;
		while (*p) p += 2;
		return std::vector<Glyph>(first, p);
	}();
	std::vector<Glyph> combined;
	combined.reserve(base.size() + extra.size() + 1);
	combined.insert(combined.end(), base.begin(), base.end());
	combined.insert(combined.end(), extra.begin(), extra.end());
	combined.push_back(0);
	return combined;
}

const std::vector<Glyph>& fontGlyphRanges() {
	// 自定义字体装载器读取当前宿主的稳定范围表，包括共享图集的内嵌窗口。
	const auto ctx = backend::GetCurrentContext();
	auto& core = engine();
	core.checkThread();
	for (const auto& slot : core.slots_) {
		if (!slot.owner) continue;
		auto& w = slot.owner->native;
		if (!w.embedded() && w.m_Impl->context() == ctx) return w.m_Impl->glyphRanges();
	}
	static std::vector<Glyph> ranges;
	ranges = detail::buildGlyphRanges(core.mainWindow().extraGlyphs());
	return ranges;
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
