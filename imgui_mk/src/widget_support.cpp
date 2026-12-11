module;
#include <imgui.h>
#include <imgui_internal.h>

module mkui;

import std;
import :types;
import :backend;
import :style;
import :widget;

namespace Mk::wg2::detail {

namespace {
using ImGuiContext = ::ImGuiContext;

struct TextMeasureEntry {
	std::uint64_t hash = 0;
	std::size_t len = 0;
	float wrap = -1.0f;
	const ImFont* font = nullptr;
	const ImGuiContext* ctx = nullptr;
	std::uint64_t gen = 0;
	float fontPx = 0.0f;
	bool hideHash = false;
	ImVec2 size{};
};

inline constexpr std::size_t kTextMeasureSlots = 2048;

std::array<TextMeasureEntry, kTextMeasureSlots>& textMeasureCache() {
	static std::array<TextMeasureEntry, kTextMeasureSlots> cache{};
	return cache;
}

bool geometryCacheDebug() {
	static const bool on = std::getenv("MKUI_CACHE_DEBUG") != nullptr;
	return on;
}

std::uint64_t atlasTexStamp() {
	ImFontAtlas* atlas = ImGui::GetIO().Fonts;
	ImTextureData* tex = atlas ? atlas->TexData : nullptr;
	if (!tex) return 0;
	std::uint64_t h = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(tex));
	h = h * 1099511628211ull ^ static_cast<std::uint64_t>(tex->Width);
	h = h * 1099511628211ull ^ static_cast<std::uint64_t>(tex->Height);
	h = h * 1099511628211ull ^ static_cast<std::uint64_t>(tex->UsedRect.w);
	h = h * 1099511628211ull ^ static_cast<std::uint64_t>(tex->UsedRect.h);
	return h;
}

void submitCachedItem(const float rect[4], unsigned long long id) {
	if (ImGui::GetCurrentContext() == nullptr) return;
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	if (window == nullptr || window->SkipItems) return;
	const ImRect bb(ImVec2(rect[0], rect[1]), ImVec2(rect[0] + rect[2], rect[1] + rect[3]));
	ImGui::ItemSize(bb);
	ImGui::ItemAdd(bb, static_cast<ImGuiID>(id));
}
} // namespace

// ============ 文本度量 ============

Vec2 cachedTextSize(std::string_view text, bool hideHash, float wrap) {
	const ImFont* font = ImGui::GetFont();
	const ImGuiContext* ctx = ImGui::GetCurrentContext();
	const float fontPx = ImGui::GetFontSize();
	const std::uint64_t gen = fontGeneration();
	std::uint64_t h = 1469598103934665603ull;
	for (unsigned char c : text) {
		h ^= c;
		h *= 1099511628211ull;
	}
	auto& cache = textMeasureCache();
	TextMeasureEntry& e = cache[(h ^ (reinterpret_cast<std::uintptr_t>(font) >> 4)
		^ (reinterpret_cast<std::uintptr_t>(ctx) >> 4)
		^ (gen * 2654435761ull)) & (kTextMeasureSlots - 1)];
	if (e.hash == h && e.len == text.size() && e.ctx == ctx && e.font == font
		&& e.gen == gen && e.fontPx == fontPx && e.wrap == wrap && e.hideHash == hideHash) {
		return Vec2{e.size.x, e.size.y};
	}
	++textMeasureMisses();
	const ImVec2 s = ImGui::CalcTextSize(text.data(), text.data() + text.size(), hideHash, wrap);
	e = TextMeasureEntry{h, text.size(), wrap, font, ctx, gen, fontPx, hideHash, s};
	return Vec2{s.x, s.y};
}

Vec2 cachedTextSizeC(const char* text) {
	if (!text) return Vec2{};
	return cachedTextSize(std::string_view(text, std::char_traits<char>::length(text)));
}

std::uint64_t takeTextMeasureMisses() {
	const std::uint64_t n = textMeasureMisses();
	textMeasureMisses() = 0;
	return n;
}

std::string ellipsize(std::string_view text, float avail) {
	if (avail <= 0.0f || text.empty()) return std::string(text);
	const char* data = text.data();
	const std::size_t size = text.size();
	auto prefixWidth = [&](std::size_t cut) { return cachedTextSize(std::string_view(data, cut)).x; };
	if (prefixWidth(size) <= avail) return std::string(text);
	const float dotsW = cachedTextSize("...").x;
	std::size_t lo = 0, hi = size, best = 0;
	while (lo < hi) {
		std::size_t mid = lo + (hi - lo + 1) / 2;
		while (mid > 0 && (static_cast<unsigned char>(data[mid]) & 0xC0) == 0x80) --mid;
		if (mid <= lo) break;
		if (prefixWidth(mid) + dotsW <= avail) {
			best = mid;
			lo = mid;
		}
		else {
			hi = mid - 1;
		}
	}
	return std::string(text.substr(0, best)) + "...";
}

// ============ 尺寸辅助 ============

float frameH() { return ImGui::GetFrameHeight(); }

float frameWidthFor(float totalW, std::string_view name) {
	if (totalW <= 0.0f) return totalW;
	const float lw = name.empty() ? 0.0f : cachedTextSize(name).x + ImGui::GetStyle().ItemInnerSpacing.x;
	const float w = totalW - lw;
	return w > 0.0f ? w : totalW;
}

// ============ item 状态捕获 ============

void captureItemState(Chrome& chrome) {
	chrome.focused = ImGui::IsItemFocused();
	chrome.item.hovered = ImGui::IsItemHovered();
	chrome.item.active = ImGui::IsItemActive();
	chrome.item.edited = ImGui::IsItemEdited();
	chrome.item.activated = ImGui::IsItemActivated();
	chrome.item.deactivated = ImGui::IsItemDeactivated();
	chrome.item.deactivatedAfterEdit = ImGui::IsItemDeactivatedAfterEdit();
	chrome.item.visible = ImGui::IsItemVisible();
	chrome.item.toggledOpen = ImGui::IsItemToggledOpen();
	chrome.item.id = static_cast<std::uint64_t>(ImGui::GetItemID());
	const ImVec2 mn = ImGui::GetItemRectMin();
	const ImVec2 mx = ImGui::GetItemRectMax();
	chrome.item.rect = Rect{mn.x, mn.y, mx.x - mn.x, mx.y - mn.y};
}

void resetItemState(Chrome& chrome) {
	chrome.focused = false;
	chrome.item = ItemState{};
}

// ============ 光标边界兜底 ============

void settleCursorBounds() {
	if (ImGui::GetCurrentContext() == nullptr) return;
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	if (window == nullptr || window->SkipItems) return;
	if (!window->DC.IsSetPos) return;
	window->DC.CursorMaxPos = ImMax(window->DC.CursorMaxPos, window->DC.CursorPos);
	window->DC.IsSetPos = false;
}

// ============ 样式签名 / 样式作用域 ============

namespace {
std::uint64_t mixColor(std::uint64_t h, const std::optional<Vec4>& c) {
	auto mix = [&h](std::uint64_t v) { h ^= v; h *= 1099511628211ull; };
	if (!c) {
		mix(0);
		return h;
	}
	mix(1);
	mix(static_cast<std::uint64_t>(c->x * 255.0f));
	mix(static_cast<std::uint64_t>(c->y * 255.0f));
	mix(static_cast<std::uint64_t>(c->z * 255.0f));
	mix(static_cast<std::uint64_t>(c->w * 255.0f));
	return h;
}
} // namespace

std::uint64_t styleCacheSignature(const WidgetStyle& s) {
	std::uint64_t h = 1469598103934665603ull;
	auto mix = [&h](std::uint64_t v) { h ^= v; h *= 1099511628211ull; };
	h = mixColor(h, s.text);
	h = mixColor(h, s.background);
	h = mixColor(h, s.hovered);
	h = mixColor(h, s.active);
	h = mixColor(h, s.border);
	mix(s.rounding ? static_cast<std::uint64_t>(*s.rounding * 16.0f) + 1 : 0);
	mix(s.borderSize ? static_cast<std::uint64_t>(*s.borderSize * 16.0f) + 1 : 0);
	mix(s.font ? reinterpret_cast<std::uintptr_t>(s.font->native) : 0);
	mix(ImGui::GetColorU32(ImGuiCol_Text));
	mix(ImGui::GetColorU32(ImGuiCol_TextDisabled));
	mix(ImGui::GetColorU32(ImGuiCol_Separator));
	mix(static_cast<std::uint64_t>(ImGui::GetStyle().Alpha * 255.0f));
	return h;
}

bool geometryCacheEnabled() {
	static const bool on = std::getenv("MKUI_NO_GEOMETRY_CACHE") == nullptr;
	return on;
}

StyleScope::StyleScope(const WidgetStyle& s) {
	if (s.font) {
		backend::PushFont(*s.font);
		fontPushed_ = true;
	}
	if (s.text) { backend::PushStyleColor(ColorSlot::Text, *s.text); ++colors_; }
	if (s.background) {
		backend::PushStyleColor(ColorSlot::Button, *s.background);
		backend::PushStyleColor(ColorSlot::FrameBg, *s.background);
		backend::PushStyleColor(ColorSlot::Header, *s.background);
		backend::PushStyleColor(ColorSlot::Tab, *s.background);
		colors_ += 4;
	}
	if (s.hovered) {
		backend::PushStyleColor(ColorSlot::ButtonHovered, *s.hovered);
		backend::PushStyleColor(ColorSlot::FrameBgHovered, *s.hovered);
		backend::PushStyleColor(ColorSlot::HeaderHovered, *s.hovered);
		colors_ += 3;
	}
	if (s.active) {
		backend::PushStyleColor(ColorSlot::ButtonActive, *s.active);
		backend::PushStyleColor(ColorSlot::FrameBgActive, *s.active);
		backend::PushStyleColor(ColorSlot::HeaderActive, *s.active);
		colors_ += 3;
	}
	if (s.border) { backend::PushStyleColor(ColorSlot::Border, *s.border); ++colors_; }
	if (s.rounding) {
		backend::PushStyleVarFloat(StyleVar::FrameRounding, *s.rounding);
		backend::PushStyleVarFloat(StyleVar::GrabRounding, *s.rounding);
		backend::PushStyleVarFloat(StyleVar::ChildRounding, *s.rounding);
		backend::PushStyleVarFloat(StyleVar::PopupRounding, *s.rounding);
		backend::PushStyleVarFloat(StyleVar::TabRounding, *s.rounding);
		vars_ += 5;
	}
	if (s.borderSize) {
		backend::PushStyleVarFloat(StyleVar::FrameBorderSize, *s.borderSize);
		backend::PushStyleVarFloat(StyleVar::ChildBorderSize, *s.borderSize);
		vars_ += 2;
	}
	if (s.padding) { backend::PushStyleVarVec2(StyleVar::FramePadding, *s.padding); ++vars_; }
	if (s.spacing) { backend::PushStyleVarVec2(StyleVar::ItemSpacing, *s.spacing); ++vars_; }
}

StyleScope::~StyleScope() {
	if (fontPushed_) backend::PopFont();
	if (colors_ > 0) backend::PopStyleColor(colors_);
	if (vars_ > 0) backend::PopStyleVar(vars_);
}

// ============ 几何缓存 ============

void replayCachedGeometry(const CachedGeometry& g, Vec2 delta) {
	if (!g.valid || g.vtx.empty() || g.idx.empty()) return;
	ImDrawList* dl = ImGui::GetWindowDrawList();
	if (dl->CmdBuffer.Size <= 0) return;
	const int idxCount = static_cast<int>(g.idx.size());
	const int vtxCount = static_cast<int>(g.vtx.size());
	dl->PushTexture(ImTextureRef(static_cast<ImTextureID>(g.texture.id)));
	const unsigned int base = dl->_VtxCurrentIdx;
	dl->PrimReserve(idxCount, vtxCount);
	for (const DrawVertex& v : g.vtx) {
		dl->PrimWriteVtx(ImVec2(v.pos.x + delta.x, v.pos.y + delta.y), ImVec2(v.uv.x, v.uv.y),
			static_cast<ImU32>(v.col));
	}
	for (const DrawIndex& i : g.idx) {
		dl->PrimWriteIdx(static_cast<ImDrawIdx>(i + base));
	}
	dl->PopTexture();
}

bool tryReplayCachedGeometry(CachedGeometry& cache, std::uint64_t sig, const Rect& rect) {
	if (!cache.valid) return false;
	if (cache.sig != sig || cache.gen != cacheGeneration()) return false;
	if (cache.size.x != rect.w || cache.size.y != rect.h) return false;
	if (cache.texStamp != atlasTexStamp()) return false;

	++cacheHits();
	const ImVec2 originIm = ImGui::GetCursorScreenPos();
	const Vec2 origin{originIm.x, originIm.y};
	if (geometryCacheDebug()) {
		std::printf("[cache] HIT  rect=(%.0f,%.0f,%.0f,%.0f) origin=(%.0f,%.0f) cachedOrigin=(%.0f,%.0f) vtx=%d\n",
			rect.x, rect.y, rect.w, rect.h, origin.x, origin.y, cache.origin.x, cache.origin.y,
			static_cast<int>(cache.vtx.size()));
		std::fflush(stdout);
	}
	const float bb[4] = {origin.x, origin.y, rect.w, rect.h};
	submitCachedItem(bb, ImGui::GetID("##wg2cached"));
	replayCachedGeometry(cache, Vec2{origin.x - cache.origin.x, origin.y - cache.origin.y});
	return true;
}

void beginGeometryRecord(CachedGeometry& cache) {
	++cacheMisses();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	cache.recordVtx = dl->VtxBuffer.Size;
	cache.recordIdx = dl->IdxBuffer.Size;
	cache.recordCmd = dl->CmdBuffer.Size;
	// 录制原点必须取「绘制前」的光标屏幕位置：回放时按新原点平移（原实现同样在 draw 前取）
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	cache.origin = Vec2{origin.x, origin.y};
	if (geometryCacheDebug() && dl->_VtxCurrentIdx != static_cast<unsigned int>(dl->VtxBuffer.Size)) {
		std::printf("[cache] !! invariant broken BEFORE record: _VtxCurrentIdx=%u VtxSize=%d\n",
			dl->_VtxCurrentIdx, dl->VtxBuffer.Size);
		std::fflush(stdout);
	}
}

void endGeometryRecord(CachedGeometry& cache, std::uint64_t sig, const Rect& rect) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const int vtx0 = cache.recordVtx;
	const int idx0 = cache.recordIdx;
	const int cmd0 = cache.recordCmd;
	const int vtx1 = dl->VtxBuffer.Size;
	const int idx1 = dl->IdxBuffer.Size;
	const int cmd1 = dl->CmdBuffer.Size;
	if (!(vtx1 > vtx0 && idx1 > idx0 && dl->CmdBuffer.Size > 0)) {
		cache.clear();
		return;
	}
	// 顶点/索引始终截取（白盒录制入口需要）；只有「本控件没有新建绘制命令」时才可作为缓存回放，
	// 否则多条命令的纹理引用无法用单条缓存表达。
	cache.vtx.resize(static_cast<std::size_t>(vtx1 - vtx0));
	for (int k = 0; k < vtx1 - vtx0; ++k) {
		const ImDrawVert& v = dl->VtxBuffer[vtx0 + k];
		cache.vtx[static_cast<std::size_t>(k)] = DrawVertex{Vec2{v.pos.x, v.pos.y}, Vec2{v.uv.x, v.uv.y}, v.col};
	}
	cache.idx.resize(static_cast<std::size_t>(idx1 - idx0));
	for (int k = 0; k < idx1 - idx0; ++k) {
		cache.idx[static_cast<std::size_t>(k)] =
			static_cast<DrawIndex>(dl->IdxBuffer[idx0 + k] - static_cast<unsigned int>(vtx0));
	}
	cache.texture = TextureHandle{static_cast<std::uintptr_t>(dl->CmdBuffer.back().TexRef._TexID)};
	cache.texStamp = atlasTexStamp();
	cache.size = Vec2{rect.w, rect.h};
	cache.sig = sig;
	cache.gen = cacheGeneration();
	cache.valid = (cmd1 == cmd0);
	if (geometryCacheDebug()) {
		std::printf("[cache] REC  vtx=%d idx=%d\n", static_cast<int>(cache.vtx.size()),
			static_cast<int>(cache.idx.size()));
		std::fflush(stdout);
	}
}

} // namespace Mk::wg2::detail