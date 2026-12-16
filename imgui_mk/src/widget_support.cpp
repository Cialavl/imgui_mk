module;
#include "native_texture.h"

module mkui;

import std;
import :types;
import :backend;
import :style;
import :widget;
import :layout;

namespace Mk::wg2::detail {

namespace {
std::uint64_t serial{};
struct Versions { std::uint64_t font = ++serial, style = ++serial; };
std::unordered_map<::ImGuiContext*, Versions> generations;
Versions& versions() { return generations[ImGui::GetCurrentContext()]; }
}
std::uint64_t fontGeneration() { return versions().font; }
void bumpFontGeneration() { versions().font = ++serial; }
std::uint64_t cacheGeneration() { return versions().style; }
void bumpCacheGeneration() { versions().style = ++serial; }
void forgetGenerations() { generations.erase(ImGui::GetCurrentContext()); }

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
	h = h * 1099511628211ull ^ static_cast<std::uint64_t>(tex->UniqueID);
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
	if (text.empty()) text = "";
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
	const auto key = h ^ (reinterpret_cast<std::uintptr_t>(font) >> 4)
		^ (reinterpret_cast<std::uintptr_t>(ctx) >> 4)
		^ (gen * 2654435761ull);
	TextMeasureEntry& e = cache.at(key % cache.size());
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
	// hi 为开区间，完整文本在上面已测过。按字节推进搜索边界，避免在多字节字符内停滞。
	std::size_t lo = 0, hi = size, best = 0;
	while (lo < hi) {
		const auto mid = lo + (hi - lo) / 2;
		auto cut = mid;
		while (cut > 0 && (static_cast<unsigned char>(data[cut]) & 0xC0) == 0x80) --cut;
		if (prefixWidth(cut) + dotsW <= avail) {
			best = cut;
			lo = mid + 1;
		} else hi = cut;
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

// ============ 可选的单帧布局诊断 ============
namespace {
thread_local const ChildContentScope* currentChild{};

Rect intersection(Rect a, Rect b) {
	const float x = std::max(a.x, b.x), y = std::max(a.y, b.y);
	return {x, y, std::max(0.f, std::min(a.x + a.w, b.x + b.w) - x),
		std::max(0.f, std::min(a.y + a.h, b.y + b.h) - y)};
}

Size outside(Rect r, Rect bounds) {
	return {std::max({0.f, bounds.x - r.x, r.x + r.w - bounds.x - bounds.w}),
		std::max({0.f, bounds.y - r.y, r.y + r.h - bounds.y - bounds.h})};
}
}

ChildContentScope::ChildContentScope(Rect allocation)
	: list(backend::WindowDrawList()), previous(currentChild) {
	// BeginChild 分别截断位置和大小。保留未裁剪的实际视口，不能把祖先的裁剪当成可用宽度。
	const auto* window = ImGui::GetCurrentWindow();
	auto view = window->InnerRect;
	// InnerClipRect 已叠加祖先裁剪。仅按子窗自身的描边计算可绘制的内缘。
	const float halfBorder = window->WindowBorderSize * .5f;
	const float top = (window->Flags & ImGuiWindowFlags_MenuBar) ? ImGui::GetStyle().FrameBorderSize * .5f : halfBorder;
	view.Min.x = std::floor(view.Min.x + .5f + halfBorder);
	view.Min.y = std::floor(view.Min.y + .5f + top);
	view.Max.x = std::floor(view.Max.x - halfBorder);
	view.Max.y = std::floor(view.Max.y - halfBorder);
	bounds = intersection(allocation, {view.Min.x, view.Min.y, view.GetWidth(), view.GetHeight()});
	// 内容原点随滚动移动，滚动距离不能被当作取整误差消掉。
	bounds.x -= window->Scroll.x;
	bounds.y -= window->Scroll.y;
	if (trace && trace->current != noLayoutNode)
		trace->frame.records[trace->current].childBounds = bounds;
	currentChild = this;
}

ChildContentScope::~ChildContentScope() { currentChild = previous; }

Rect boundChildContent(Rect content) {
	if (currentChild && currentChild->list == backend::WindowDrawList())
		return intersection(content, currentChild->bounds);
	return content;
}

void TraceNode::begin(std::string_view name, LayoutRole role, const Rect& bounds, const Chrome& st) {
	auto& data = *trace;
	LayoutRecord record;
	record.parent = data.current;
	record.role = role;
	if (record.parent != noLayoutNode) record.path = data.frame.records[record.parent].path;
	record.path += '/';
	if (name.empty()) record.path += std::to_string(ImGui::GetID("##node"));
	else record.path += name;
	const auto pos = ImGui::GetCursorScreenPos();
	record.allocated = {pos.x, pos.y, bounds.w, bounds.h};
	const auto clip = ImGui::GetCurrentWindow()->ClipRect;
	record.clip = {clip.Min.x, clip.Min.y, clip.GetWidth(), clip.GetHeight()};
	if (bounds.w <= 0 || bounds.h <= 0) {
		const auto local = ImGui::GetCursorPos();
		record.allocated.x += bounds.x - local.x;
		record.allocated.y += bounds.y - local.y;
		record.clip = {record.allocated.x, record.allocated.y, 0, 0};
	}
	record.fontSize = ImGui::GetFontSize();
	if (auto it = data.measured.find(&st); it != data.measured.end()) record.measured = it->second;
	const auto constraints = makeLayoutItemCore({}, {}, 0, st.sizeOrEmpty(), true);
	record.minimum = {constraints.mn, std::max(constraints.crossFixed, constraints.crossMin)};
	previousItem = ImGui::GetItemID();
	record.enabled = st.enabled && !(GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled)
		&& (record.parent == noLayoutNode || data.frame.records[record.parent].enabled);
	requireText = st.sizeOrEmpty().requireFullText;
	warnOnCompression = st.sizeOrEmpty().warnOnCompression;
	data.frame.records.push_back(std::move(record));
	data.current = data.frame.records.size() - 1;
	owner = &data;
}

namespace {
void checkNaturalSize(LayoutFrame& frame, std::size_t index, bool requireText, bool warn) {
	const auto& r = frame.records[index];
	if (!r.measured || (!requireText && !warn)) return;
	const Size missing{std::max(0.f, r.measured->w - r.allocated.w),
		std::max(0.f, r.measured->h - r.allocated.h)};
	if (requireText && (missing.w > .01f || missing.h > .01f))
		frame.issues.push_back({LayoutIssueKind::TextTruncated, index, noLayoutNode, missing});
	else if (warn && (missing.w > .5f || missing.h > .5f))
		frame.issues.push_back({LayoutIssueKind::CompressedBelowHint, index, noLayoutNode, missing});
}
}

void appendLayoutPart(LayoutTrace& trace, std::string_view name, Rect body, const LayoutPartOptions& options) {
	const auto& parent = trace.frame.records[trace.current];
	const auto index = trace.frame.records.size();
	const auto* draw = ImGui::GetWindowDrawList();
	const auto lo = draw->GetClipRectMin(), hi = draw->GetClipRectMax();
	const Rect visible = intersection(parent.clip, {lo.x, lo.y, hi.x - lo.x, hi.y - lo.y});
	LayoutRecord part;
	part.path = parent.path;
	part.path += '/';
	part.path += name;
	part.parent = trace.current;
	part.role = LayoutRole::Part;
	part.fontSize = ImGui::GetFontSize();
	part.allocated = body;
	part.submitted = body;
	part.clip = intersection(body, visible);
	part.measured = options.measured;
	part.reported = true;
	part.allowOverlap = options.allowOverlap;
	part.checkOverlap = options.checkOverlap;
	part.enabled = parent.enabled && !(GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled);
	const Rect bounds = parent.childBounds.value_or(parent.allocated);
	auto excess = outside(body, bounds);
	if (options.hit && part.enabled) {
		part.hit = intersection(*options.hit, visible);
		const auto extra = outside(*options.hit, bounds);
		excess = {std::max(excess.w, extra.w), std::max(excess.h, extra.h)};
	}
	if (excess.w > .5f || excess.h > .5f)
		trace.frame.issues.push_back({LayoutIssueKind::Overflow, index, noLayoutNode, excess});
	if (options.requireUnclipped) {
		const Size lost{body.w - part.clip.w, body.h - part.clip.h};
		if (lost.w > .5f || lost.h > .5f)
			trace.frame.issues.push_back({LayoutIssueKind::Clipped, index, noLayoutNode, lost});
	}
	trace.frame.records.push_back(std::move(part));
	checkNaturalSize(trace.frame, index, options.requireFullText, false);
}

void TraceNode::end(const ItemState& item) {
	auto& frame = owner->frame;
	const auto index = owner->current;
	auto& record = frame.records[index];
	const auto role = record.role;
	// 只有已知提交一个原生项的控件可读取最后一项。组合控件由子节点分别报告。
	if (!record.replayed && (role == LayoutRole::Button || role == LayoutRole::Field)
		&& item.id && item.id != previousItem) {
		record.submitted = item.rect;
		if (record.enabled) record.hit = intersection(item.rect, record.clip);
	} else if (!record.replayed && role == LayoutRole::Text && record.allocated.w > 0 && record.allocated.h > 0) {
		record.submitted = item.rect;
	}
	checkNaturalSize(frame, index, requireText, warnOnCompression);
	if (!record.submitted || role == LayoutRole::Surface || role == LayoutRole::Text) return;
	auto excess = outside(*record.submitted, record.childBounds.value_or(record.allocated));
	// 后端可能按像素取整。滚动视口的裁剪不改变原始分配范围。
	if (excess.w > .5f || excess.h > .5f)
		frame.issues.push_back({LayoutIssueKind::Overflow, index, noLayoutNode, excess});
}

void LayoutTrace::deficit(Size amount) {
	if (amount.w > .01f || amount.h > .01f)
		frame.issues.push_back({LayoutIssueKind::MinimumExceeded, current, noLayoutNode, amount});
}

void LayoutTrace::finish(bool outline) {
	std::unordered_map<std::size_t, std::vector<std::size_t>> siblings, parts;
	for (std::size_t i = 0; i < frame.records.size(); ++i) {
		const auto& node = frame.records[i];
		if (outline && node.clip.w > 0 && node.clip.h > 0) {
			const auto r = node.clip;
			ImGui::GetForegroundDrawList()->AddRect({r.x, r.y}, {r.x + r.w, r.y + r.h}, 0x90ffb240);
		}
		if (node.role == LayoutRole::Part) {
			if (node.allowOverlap || (!node.hit && !node.checkOverlap)) continue;
			auto& group = parts[node.parent];
			for (const auto j : group) {
				const auto& other = frame.records[j];
				if (node.hit && other.hit) {
					const auto shared = intersection(*node.hit, *other.hit);
					if (shared.w > .5f && shared.h > .5f)
						frame.issues.push_back({LayoutIssueKind::HitConflict, i, j, {shared.w, shared.h}});
				}
				if (node.checkOverlap && other.checkOverlap) {
					const auto shared = intersection(node.clip, other.clip);
					if (shared.w > .5f && shared.h > .5f)
						frame.issues.push_back({LayoutIssueKind::PartOverlap, i, j, {shared.w, shared.h}});
				}
			}
			group.push_back(i);
			continue;
		}
		if (!node.hit || node.parent == noLayoutNode) continue;
		const auto parent = frame.records[node.parent].role;
		if (parent != LayoutRole::Row && parent != LayoutRole::Column &&
			parent != LayoutRole::Grid && parent != LayoutRole::Wrap) continue;
		auto& group = siblings[node.parent];
		for (const auto j : group) {
			const auto shared = intersection(*node.hit, *frame.records[j].hit);
			if (shared.w > .5f && shared.h > .5f)
				frame.issues.push_back({LayoutIssueKind::HitConflict, i, j, {shared.w, shared.h}});
		}
		group.push_back(i);
	}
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
	mix(reinterpret_cast<std::uintptr_t>(ImGui::GetFont()));
	mix(std::bit_cast<std::uint32_t>(ImGui::GetFontSize()));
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
	if (s.font && *s.font) {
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
	// 图集用当前引用，后端上传时再解析 GPU 纹理 ID。
	const ImTextureRef texture = g.usesFontAtlas
		? ImGui::GetIO().Fonts->TexRef
		: mkui_native::resolve(g.texture.id);
	dl->PushTexture(texture);
	dl->PrimReserve(idxCount, vtxCount);
	// PrimReserve 可能切到新的 VtxOffset 并重置索引基址。
	const unsigned int base = dl->_VtxCurrentIdx;
	for (const DrawVertex& v : g.vtx) {
		dl->PrimWriteVtx(ImVec2(v.pos.x + delta.x, v.pos.y + delta.y), ImVec2(v.uv.x, v.uv.y),
			static_cast<ImU32>(v.col));
	}
	for (const DrawIndex& i : g.idx) {
		dl->PrimWriteIdx(static_cast<ImDrawIdx>(i + base));
	}
	dl->PopTexture();
}

// 以控件原点为基准比较可见区，完全可见时允许纯平移命中缓存。
static Vec4 visibleClip(const ImDrawList& list, const Rect& rect, Vec2 pos) {
	const auto lo = list.GetClipRectMin(), hi = list.GetClipRectMax();
	return {std::max(0.f, lo.x - pos.x), std::max(0.f, lo.y - pos.y),
		std::min(rect.w, hi.x - pos.x), std::min(rect.h, hi.y - pos.y)};
}

bool tryReplayCachedGeometry(CachedGeometry& cache, std::uint64_t sig, const Rect& rect) {
	if (!cache.valid) return false;
	if (cache.sig != sig || cache.gen != cacheGeneration()) return false;
	if (cache.size.x != rect.w || cache.size.y != rect.h) return false;
	if (cache.context != ImGui::GetCurrentContext()) return false;
	if (cache.usesFontAtlas && cache.texStamp != atlasTexStamp()) return false;
	if (!cache.usesFontAtlas) {
		auto* slot = mkui_native::lookup(cache.texture.id);
		if (!slot || slot->owner != ImGui::GetCurrentContext()) return false;
	}
	const ImDrawList* dl = ImGui::GetWindowDrawList();
	if (dl->CmdBuffer.empty()) return false;
	const auto current = ImGui::GetCursorScreenPos();
	if (cache.clip != visibleClip(*dl, rect, {current.x, current.y})) return false;
	if constexpr (sizeof(ImDrawIdx) == 2) {
		constexpr std::size_t indexLimit = 1u << 16;
		if (cache.vtx.size() >= indexLimit) return false;
		if (!(dl->Flags & ImDrawListFlags_AllowVtxOffset)
			&& dl->_VtxCurrentIdx + cache.vtx.size() > indexLimit) return false;
	}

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
	// 录制原点必须取「绘制前」的光标屏幕位置：回放时按新原点平移（原实现同样在 draw 前取）
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	cache.origin = Vec2{origin.x, origin.y};
	if (geometryCacheDebug() && !dl->CmdBuffer.empty() && dl->_VtxCurrentIdx + dl->CmdBuffer.back().VtxOffset
		!= static_cast<unsigned int>(dl->VtxBuffer.Size)) {
		std::printf("[cache] !! invariant broken BEFORE record: _VtxCurrentIdx=%u VtxSize=%d\n",
			dl->_VtxCurrentIdx, dl->VtxBuffer.Size);
		std::fflush(stdout);
	}
}

void endGeometryRecord(CachedGeometry& cache, std::uint64_t sig, const Rect& rect) {
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const int vtx0 = cache.recordVtx;
	const int idx0 = cache.recordIdx;
	const int vtx1 = dl->VtxBuffer.Size;
	const int idx1 = dl->IdxBuffer.Size;
	if (!(vtx1 > vtx0 && idx1 > idx0 && dl->CmdBuffer.Size > 0)) {
		cache.clear();
		return;
	}
	// 白盒录制可以截取多条命令。回放只支持一条实际覆盖这些索引的命令。
	cache.vtx.resize(static_cast<std::size_t>(vtx1 - vtx0));
	for (int k = 0; k < vtx1 - vtx0; ++k) {
		const ImDrawVert& v = dl->VtxBuffer[vtx0 + k];
		cache.vtx[static_cast<std::size_t>(k)] = DrawVertex{Vec2{v.pos.x, v.pos.y}, Vec2{v.uv.x, v.uv.y}, v.col};
	}
	cache.idx.resize(static_cast<std::size_t>(idx1 - idx0));
	const ImDrawCmd* source = nullptr;
	bool multipleCommands = false;
	for (int c = dl->CmdBuffer.Size - 1; c >= 0; --c) {
		const ImDrawCmd& cmd = dl->CmdBuffer[c];
		const int start = static_cast<int>(cmd.IdxOffset);
		const int end = start + static_cast<int>(cmd.ElemCount);
		if (end <= idx0) break;
		if (start >= idx1 || start == end) continue;
		multipleCommands |= source != nullptr;
		source = &cmd;
		for (int i = std::max(start, idx0); i < std::min(end, idx1); ++i) {
			const auto index = static_cast<std::int64_t>(cmd.VtxOffset) + dl->IdxBuffer[i] - vtx0;
			if (index < 0 || index >= vtx1 - vtx0 || index > std::numeric_limits<DrawIndex>::max()) {
				cache.clear();
				return;
			}
			cache.idx[static_cast<std::size_t>(i - idx0)] = static_cast<DrawIndex>(index);
		}
	}
	cache.valid = false;
	if (!source || multipleCommands || source->UserCallback
		|| source->IdxOffset > static_cast<unsigned int>(idx0)
		|| source->IdxOffset + source->ElemCount < static_cast<unsigned int>(idx1)) return;

	const ImTextureRef texture = source->TexRef;
	const ImTextureData* atlasTexture = ImGui::GetIO().Fonts->TexData;
	cache.usesFontAtlas = atlasTexture && texture._TexData == atlasTexture;
	cache.texture = TextureHandle{mkui_native::handleOf(texture)};
	if (!cache.usesFontAtlas && !cache.texture) return;
	cache.context = ImGui::GetCurrentContext();
	cache.texStamp = cache.usesFontAtlas ? atlasTexStamp() : 0;
	cache.size = Vec2{rect.w, rect.h};
	cache.clip = visibleClip(*dl, rect, cache.origin);
	cache.sig = sig;
	cache.gen = cacheGeneration();
	cache.valid = true;
	if (geometryCacheDebug()) {
		std::printf("[cache] REC  vtx=%d idx=%d\n", static_cast<int>(cache.vtx.size()),
			static_cast<int>(cache.idx.size()));
		std::fflush(stdout);
	}
}

} // namespace Mk::wg2::detail
