#pragma once
#include <imgui.h>

#include <cstdlib>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

// Mk::wg2 字体（引擎托管，带默认值）：
//   defaultFont() —— 当前上下文的默认界面字体（io.FontDefault；为空 = ImGui 图集默认字体）
//   monoFont()    —— 等宽字体：provider 给出句柄就用它，否则回退 defaultFont()，调用方不必判空
//   setMonoFontProvider() —— 应用启动时注册一次（窗口烘焙完字体后按需返回句柄）
// FontScope(nullptr) 是空操作，所以“回退到空”同样安全。

namespace Mk::wg2 {

namespace detail {
// 等宽字体 provider 按 ImGui 上下文登记：每个窗口有自己的字体图集，
// 跨上下文的 ImFont* 非法；窗口关闭时按 context 清理，避免 provider 捕获已销毁对象。
inline std::unordered_map<ImGuiContext*, std::function<ImFont*()>>& monoProviders() {
	static std::unordered_map<ImGuiContext*, std::function<ImFont*()>> map;
	return map;
}
} // namespace detail

// 默认界面字体：当前上下文（每个窗口一份图集）
inline ImFont* defaultFont() {
	if (!ImGui::GetCurrentContext()) return nullptr;
	return ImGui::GetIO().FontDefault;
}

// 注册等宽字体提供者（登记到当前 ImGui 上下文；每个窗口各自一份字体图集）
inline void setMonoFontProvider(std::function<ImFont*()> fn) {
	if (ImGuiContext* ctx = ImGui::GetCurrentContext()) {
		detail::monoProviders()[ctx] = std::move(fn);
	}
}

// 等宽字体：当前上下文未注册 provider / 还没烘焙出句柄时回退默认界面字体
inline ImFont* monoFont() {
	if (ImGuiContext* ctx = ImGui::GetCurrentContext()) {
		auto& map = detail::monoProviders();
		const auto it = map.find(ctx);
		if (it != map.end() && it->second) {
			if (ImFont* f = it->second()) return f;
		}
	}
	return defaultFont();
}

// 清空全部 provider（重建应用 / 测试夹具）
inline void clearFonts() { detail::monoProviders().clear(); }

// 窗口关闭时清理该上下文的 provider（须在销毁 ImGui 上下文前调用）
inline void clearMonoFontProvider(ImGuiContext* ctx) {
	if (ctx) detail::monoProviders().erase(ctx);
}

namespace detail {
inline std::vector<ImWchar>& extraGlyphPairs() {
	static std::vector<ImWchar> v;
	return v;
}
} // namespace detail

// 应用登记用字：把界面实际用到的码点（成对 [first,last]，0 结尾）记为预载范围。
// 在窗口创建前调用一次即可。ImGui 1.92 起字形按需加载（任意字符都能显示），
// 这里登记的范围只作为 legacy 预载提示保留，不再决定"能不能显示"。
inline void setExtraGlyphs(const ImWchar* ranges) {
	auto& v = detail::extraGlyphPairs();
	v.clear();
	if (!ranges) return;
	for (const ImWchar* p = ranges; *p; ) {
		v.push_back(*p++);
		v.push_back(*p++);
	}
}

// 字体图集字形范围：默认「常用汉字 + 应用用字」；MKUI_FONT_FULL_CJK=1 用全量 CJK。
// 1.92 动态图集不依赖它（按需栅格化），保留给 AddFont 的 legacy 预载参数。
inline const ImWchar* fontGlyphRanges() {
	static const bool full = [] {
		const char* v = std::getenv("MKUI_FONT_FULL_CJK");
		return v && *v && *v != '0';
	}();
	if (full) return ImGui::GetIO().Fonts->GetGlyphRangesChineseFull();

	static std::vector<ImWchar> combined;
	const ImWchar* base = ImGui::GetIO().Fonts->GetGlyphRangesChineseSimplifiedCommon();
	combined.clear();
	for (const ImWchar* p = base; *p; ) {
		combined.push_back(*p++);
		combined.push_back(*p++);
	}
	for (const ImWchar c : detail::extraGlyphPairs()) combined.push_back(c);
	combined.push_back(0);
	return combined.data();
}

} // namespace Mk::wg2