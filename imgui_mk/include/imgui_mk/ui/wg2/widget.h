#pragma once
#include <imgui.h>
#include <array>
#include <concepts>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <functional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <imgui_mk/ui/wg2/core.h>

// Mk::wg2 静态控件协议与统一渲染包装。
//
// 静态控件 = 普通 struct，满足 StaticWidget：
//   static constexpr auto id;
//   Size hint(const Size& avail) const;
//   Policy policy() const;
//   void draw(const Rect& bounds);
//
// 状态（可见性 / 可用性 / 尺寸覆盖 / 布局权重 / 样式作用域）不写进业务成员：
// 由内嵌的 ChromeSlot 承载，读取入口是 widgetChrome(w)，外部用 setVisible / setFixedSize / setStretch 配置。
//
// 容器用 drawWidget() 包装子节点，统一处理：
//   visible 跳过、enabled 禁用、ImGui ID、样式作用域、item 宽度。

namespace Mk::wg2 {

namespace detail {
// 控件身份（ImGui ID）：优先用编译期唯一 Id（控件搬移/vector 重分配后 ID 不变），
// 没声明 id 或 id 为空（临时控件/动态条目）时回落到对象地址。
template<class W>
inline void pushWidgetId(const W& w) {
	if constexpr (requires { W::id; }) {
		if constexpr (W::id.size > 0) {
			ImGui::PushID(W::id.data, W::id.data + W::id.size);
			return;
		}
	}
	ImGui::PushID(static_cast<const void*>(&w));
}

// 已取得 Chrome 的渲染开关判定：drawWidget 内部复用同一次取槽
template<class W>
inline bool renderableWith(const W& w, const Chrome& st) {
	if (!st.shown()) return false;
	if constexpr (requires { w.shouldRender(); }) return w.shouldRender();
	else return true;
}
} // namespace detail

// 渲染开关：引擎可见性（setVisible / setVisibleFn）+ 控件可选 shouldRender()
template<class W>
inline bool renderable(const W& w) {
	return detail::renderableWith(w, widgetChrome(w));
}

// 组合控件的布局根：成员 root，或 root() 访问器（外部接口保持不变）
template<class W>
concept HasRoot = requires(W& w) { w.root; } || requires(W& w) { w.root(); };

template<class W>
requires HasRoot<W>
inline decltype(auto) rootOf(W& w) {
	if constexpr (requires { w.root; } && !requires { w.root(); }) return (w.root);
	else return w.root();
}

// 尺寸/策略：控件可自带 hint/policy；组合控件由框架转发给它的 root。
template<class W>
inline Size hintOf(const W& w, const Size& avail);

namespace detail {
// 不带缓存的度量（组合控件递归转发到 root；root 的 hint 仍走带缓存的 hintOf）
template<class W>
inline Size hintOfUncached(const W& w, const Size& avail) {
	if constexpr (requires { w.hint(avail); }) {
		return w.hint(avail);
	}
	else if constexpr (requires { rootOf(w); }) {
		const auto& r = rootOf(w);
		if (!renderable(r)) return Size{};
		return hintOf(r, avail);
	}
	else {
		// 兼容既有组合控件：协议不完整时按 0 尺寸处理（加 static_assert 会破坏 PageDemo 这类只写 hint/draw 的组件）
		return Size{};
	}
}
} // namespace detail

template<class W>
inline Size hintOf(const W& w, const Size& avail) {
	// layout() 外直接度量：保持原语义，不进缓存（测试/应用直接 .hint() 调用）
	if (detail::g_LayoutDepth <= 0) return detail::hintOfUncached(w, avail);

	auto& st = widgetChrome(w);
	auto& cache = st.hintCache;
	const std::uint64_t epoch = detail::layoutEpoch();
	const ImFont* font = ImGui::GetFont();
	const float fontPx = ImGui::GetFontSize();
	if (cache.valid && cache.epoch == epoch && cache.font == font && cache.fontPx == fontPx
		&& cache.avail.w == avail.w && cache.avail.h == avail.h) {
		return cache.size;
	}
	const Size s = detail::hintOfUncached(w, avail);
	cache.avail = avail;
	cache.size = s;
	cache.font = font;
	cache.fontPx = fontPx;
	cache.epoch = epoch;   // 代数：进 layout / 改状态都会推进，旧值自动失效
	cache.valid = true;
	return s;
}

template<class W>
inline Policy policyOf(const W& w) {
	if constexpr (requires { w.policy(); }) return w.policy();
	else if constexpr (requires { rootOf(w); }) return policyOf(rootOf(w));
	else return Policy{};
}

// 静态控件：完整协议（hint/policy/draw），或只声明 root 的组合控件（框架驱动绘制）。
template<class W>
concept StaticWidget = requires(const W& w, const Size& avail) {
	{ hintOf(w, avail) } -> std::convertible_to<Size>;
	{ policyOf(w) } -> std::convertible_to<Policy>;
} && (requires(W& mw, const Rect& rr) { mw.draw(rr); } || requires(W& mw) { rootOf(mw); })
  && detail::HasChromeSlot<std::remove_cvref_t<W>>;   // 状态槽是协议的一部分

namespace detail {
inline float frameH() { return ImGui::GetFrameHeight(); }

// 有右侧标签时，设置 frame 宽度使 item 总宽恰为 totalW。
inline float frameWidthFor(float totalW, const char* name) {
	if (totalW <= 0.0f) return totalW;
	const float lw = (name && name[0])
		? ImGui::CalcTextSize(name).x + ImGui::GetStyle().ItemInnerSpacing.x
		: 0.0f;
	const float w = totalW - lw;
	return w > 0.0f ? w : totalW;
}

// UTF-8 首字节 -> 码点字节数（非法首字节按 1 字节前进，保证不越界）
inline std::size_t utf8CharLen(unsigned char c) {
	if (c < 0x80) return 1;
	if ((c >> 5) == 0x06) return 2;
	if ((c >> 4) == 0x0E) return 3;
	if ((c >> 3) == 0x1E) return 4;
	return 1;
}

// 文本度量缓存（跨帧）：同一文案/字体/字号/换行宽只做一次 CalcTextSize。
// 控件 hint 会被祖先逐层重复调用（同一标签 3~5 次/帧），且静态文案跨帧完全不变——
// 这是布局的主要 CPU 成本之一，所以缓存不再按帧失效。
// 有效性凭据：ImGui 上下文 + ImFont* + 字号 + 字体代数（图集重建时由框架自增）。
// 上下文指针用于隔离（测试里每个 Harness 一个上下文，地址可能复用）。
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

inline std::array<TextMeasureEntry, kTextMeasureSlots>& textMeasureCache() {
	static std::array<TextMeasureEntry, kTextMeasureSlots> cache{};
	return cache;
}

// 诊断计数（窗口帧统计用）：本帧真正调用 CalcTextSize 的次数
inline std::uint64_t& textMeasureMisses() { static std::uint64_t n = 0; return n; }
inline std::uint64_t takeTextMeasureMisses() {
	const std::uint64_t n = textMeasureMisses();
	textMeasureMisses() = 0;
	return n;
}

inline ImVec2 cachedTextSize(const char* data, std::size_t len,
	bool hideHash = false, float wrap = -1.0f) {
	const ImFont* font = ImGui::GetFont();
	const ImGuiContext* ctx = ImGui::GetCurrentContext();
	const float fontPx = ImGui::GetFontSize();
	const std::uint64_t gen = fontGeneration();
	std::uint64_t h = 1469598103934665603ull;   // FNV-1a
	for (std::size_t i = 0; i < len; ++i) {
		h ^= static_cast<unsigned char>(data[i]);
		h *= 1099511628211ull;
	}
	auto& cache = textMeasureCache();
	TextMeasureEntry& e = cache[(h ^ (reinterpret_cast<std::uintptr_t>(font) >> 4)
		^ (reinterpret_cast<std::uintptr_t>(ctx) >> 4)
		^ (gen * 2654435761ull)) & (kTextMeasureSlots - 1)];
	if (e.hash == h && e.len == len && e.ctx == ctx && e.font == font
		&& e.gen == gen && e.fontPx == fontPx && e.wrap == wrap && e.hideHash == hideHash) {
		return e.size;
	}
	++textMeasureMisses();
	const ImVec2 s = ImGui::CalcTextSize(data, data + len, hideHash, wrap);
	e = TextMeasureEntry{h, len, wrap, font, ctx, gen, fontPx, hideHash, s};
	return s;
}

inline ImVec2 cachedTextSize(const std::string& text, float wrap = -1.0f) {
	return cachedTextSize(text.data(), text.size(), false, wrap);
}

inline ImVec2 cachedTextSize(const char* text) {
	return text ? cachedTextSize(text, std::char_traits<char>::length(text)) : ImVec2{};
}

// 文本内容哈希（几何缓存签名用）：FNV-1a，返回值保证非 0（0 表示"不参与缓存"）
inline std::uint64_t hashText(std::string_view text) {
	std::uint64_t h = 1469598103934665603ull;
	for (unsigned char c : text) {
		h ^= c;
		h *= 1099511628211ull;
	}
	return h != 0 ? h : 1;
}

// 截断文本至指定显示宽（含 "..."）；不超宽则原样返回。只在码点边界切除，
// 避免半个汉字被 ImGui 当非法 UTF-8 渲染成 '?'。
// 实现：对「前缀宽度 + 省略号」在码点边界上二分——O(log n) 次测量，
// 不构造中间子串（旧实现逐码点 substr 整段重测，O(n²) + 每步一次分配）。
// 关键：每次测量都走跨帧度量缓存——导航栏/列表这类「文案和宽度都不变」的场景，
// 第二帧起二分全程命中缓存（只剩哈希 + 查表），不再重复排版测量。
inline std::string ellipsize(std::string_view text, float avail) {
	if (avail <= 0.0f || text.empty()) return std::string(text);
	const char* data = text.data();
	const std::size_t size = text.size();
	auto prefixWidth = [&](std::size_t cut) {
		return cachedTextSize(data, cut).x;
	};
	if (prefixWidth(size) <= avail) return std::string(text);
	const float dotsW = cachedTextSize("...").x;
	std::size_t lo = 0, hi = size, best = 0;
	while (lo < hi) {
		std::size_t mid = lo + (hi - lo + 1) / 2;
		// 前缀 [0, mid) 必须以码点起始结尾：是 UTF-8 续字节则回退到码点边界
		while (mid > 0 && (static_cast<unsigned char>(data[mid]) & 0xC0) == 0x80) --mid;
		if (mid <= lo) break;   // 没有更靠右的合法边界可探
		if (prefixWidth(mid) + dotsW <= avail) { best = mid; lo = mid; }
		else hi = mid - 1;
	}
	return std::string(text.substr(0, best)) + "...";
}
} // namespace detail

// ============ 样式作用域 ============
// 把 WidgetStyle 的覆盖项压进 ImGui 样式栈，析构时弹回（RAII）。
namespace detail {
struct StyleScope {
	int colors = 0;
	int vars = 0;
	bool fontPushed = false;

	explicit StyleScope(const WidgetStyle& s) {
		// 1.92：PushFont 需要基准字号（该字体装入时的 LegacySize），全局缩放系数仍会乘上去
		if (s.font && *s.font) { ImGui::PushFont(*s.font, (*s.font)->LegacySize); fontPushed = true; }
		if (s.text) { ImGui::PushStyleColor(ImGuiCol_Text, *s.text); ++colors; }
		if (s.background) {
			ImGui::PushStyleColor(ImGuiCol_Button, *s.background);
			ImGui::PushStyleColor(ImGuiCol_FrameBg, *s.background);
			ImGui::PushStyleColor(ImGuiCol_Header, *s.background);
			ImGui::PushStyleColor(ImGuiCol_Tab, *s.background);
			colors += 4;
		}
		if (s.hovered) {
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, *s.hovered);
			ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, *s.hovered);
			ImGui::PushStyleColor(ImGuiCol_HeaderHovered, *s.hovered);
			colors += 3;
		}
		if (s.active) {
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, *s.active);
			ImGui::PushStyleColor(ImGuiCol_FrameBgActive, *s.active);
			ImGui::PushStyleColor(ImGuiCol_HeaderActive, *s.active);
			colors += 3;
		}
		if (s.border) { ImGui::PushStyleColor(ImGuiCol_Border, *s.border); ++colors; }
		if (s.rounding) {
			ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, *s.rounding);
			ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, *s.rounding);
			ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, *s.rounding);
			ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, *s.rounding);
			ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, *s.rounding);
			vars += 5;
		}
		if (s.borderSize) {
			ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, *s.borderSize);
			ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, *s.borderSize);
			vars += 2;
		}
		if (s.padding) { ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, *s.padding); ++vars; }
		if (s.spacing) { ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, *s.spacing); ++vars; }
	}

	~StyleScope() {
		if (fontPushed) ImGui::PopFont();
		if (colors > 0) ImGui::PopStyleColor(colors);
		if (vars > 0) ImGui::PopStyleVar(vars);
	}

	StyleScope(const StyleScope&) = delete;
	StyleScope& operator=(const StyleScope&) = delete;
};

inline void captureItemState(Chrome& st) {
	st.focused = ImGui::IsItemFocused();
	st.item.hovered = ImGui::IsItemHovered();
	st.item.active = ImGui::IsItemActive();
	st.item.edited = ImGui::IsItemEdited();
	st.item.activated = ImGui::IsItemActivated();
	st.item.deactivated = ImGui::IsItemDeactivated();
	st.item.deactivatedAfterEdit = ImGui::IsItemDeactivatedAfterEdit();
	st.item.visible = ImGui::IsItemVisible();
	st.item.toggledOpen = ImGui::IsItemToggledOpen();
	st.item.id = ImGui::GetItemID();
	const ImVec2 mn = ImGui::GetItemRectMin();
	const ImVec2 mx = ImGui::GetItemRectMax();
	st.item.rect = Rect{mn.x, mn.y, mx.x - mn.x, mx.y - mn.y};
}

inline void resetItemState(Chrome& st) {
	st.focused = false;
	st.item = ItemState{};
}
} // namespace detail

// ============ 几何缓存（方案 B）============
// 控件可选声明 cacheSignature()：返回内容签名（0 = 不参与缓存）。
// 内容 / 尺寸 / 样式 / 主题 / 字体都不变时，回放上一次录制的几何，跳过 draw() 里的
// 排版与顶点生成；同时用 ItemAdd 提交「只有矩形与 ID」的 item，让 hover / 点击 /
// itemStateOf / 工具提示与正常绘制完全一致（这是跳过 draw() 后唯一必须补的东西）。
namespace detail {

// 压测/对比开关：MKUI_NO_GEOMETRY_CACHE=1 关闭几何缓存（等价于每帧重绘）
inline bool geometryCacheEnabled() {
	static const bool on = std::getenv("MKUI_NO_GEOMETRY_CACHE") == nullptr;
	return on;
}


// 控件内容签名：没声明 cacheSignature() 的控件不参与缓存
template<class W>
inline std::uint64_t widgetCacheSignature(const W& w) {
	if constexpr (requires { w.cacheSignature(); }) return w.cacheSignature();
	else return 0;
}

// 样式覆盖参与签名：WidgetStyle 变了，烘焙进顶点的颜色/圆角/字体就变了
inline std::uint64_t styleCacheSignature(const WidgetStyle& s) {
	std::uint64_t h = 1469598103934665603ull;   // FNV-1a
	auto mix = [&h](std::uint64_t v) { h ^= v; h *= 1099511628211ull; };
	auto mixColor = [&](const std::optional<ImVec4>& c) {
		if (!c) { mix(0); return; }
		mix(1);
		mix(static_cast<std::uint64_t>(c->x * 255.0f));
		mix(static_cast<std::uint64_t>(c->y * 255.0f));
		mix(static_cast<std::uint64_t>(c->z * 255.0f));
		mix(static_cast<std::uint64_t>(c->w * 255.0f));
	};
	mixColor(s.text);
	mixColor(s.background);
	mixColor(s.hovered);
	mixColor(s.active);
	mixColor(s.border);
	mix(s.rounding ? static_cast<std::uint64_t>(*s.rounding * 16.0f) + 1 : 0);
	mix(s.borderSize ? static_cast<std::uint64_t>(*s.borderSize * 16.0f) + 1 : 0);
	mix(s.font ? reinterpret_cast<std::uintptr_t>(*s.font) : 0);
	// 父级 PushStyleColor / 主题给出的「有效颜色」也烘焙在顶点里，必须参与签名
	mix(ImGui::GetColorU32(ImGuiCol_Text));
	mix(ImGui::GetColorU32(ImGuiCol_TextDisabled));
	mix(ImGui::GetColorU32(ImGuiCol_Separator));
	mix(static_cast<std::uint64_t>(ImGui::GetStyle().Alpha * 255.0f));
	return h;
}

} // namespace detail

// ============ 统一渲染包装 ============

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void drawWidget(W& widget, const Rect& r) {
	auto& st = widgetChrome(widget);      // 控件状态统一问引擎要
	detail::resetItemState(st);
	if (!st.shown()) return;              // 引擎可见性：先判，省掉后续工作

	ImGui::SetCursorPos(ImVec2(r.x, r.y));
	// ID 来自编译期 Id（地址无关）；没有 Id 的临时/动态控件回落地址
	detail::pushWidgetId(widget);
	if (!detail::renderableWith(widget, st)) {   // 控件自身条件（如弹窗只在打开时提交）
		ImGui::PopID();
		return;
	}
	if (!st.enabled) ImGui::BeginDisabled();
	if (r.w > 0.0f) ImGui::SetNextItemWidth(r.w);

	if (st.focusRequest) {   // 焦点请求：作用于本控件绘制的第一个 item
		ImGui::SetKeyboardFocusHere();
		st.focusRequest = false;
	}

	detail::StyleScope styleScope(st.styleOrEmpty());
	if constexpr (requires { widget.draw(r); }) {
		// 缓存条件：启用 + 有尺寸 + 有内容签名（禁用态/流式上下文/一次性控件不缓存）
		// 只有控件自己声明了 cacheSignature() 才参与缓存：控件签名为 0 表示「不缓存」，
		// 不能再用样式签名 XOR 出非 0 值（那会让按钮这类交互控件也被缓存、draw 被跳过）。
		const bool cacheable = st.enabled && r.w > 0.0f && r.h > 0.0f && detail::geometryCacheEnabled();
		const std::uint64_t wsig = cacheable ? detail::widgetCacheSignature(widget) : 0;
		const std::uint64_t sig = wsig != 0
			? (wsig ^ detail::styleCacheSignature(st.styleOrEmpty()))
			: 0;
		if (sig != 0) {
			auto& cache = st.ensureCold().cache;
			const ImVec2 origin = ImGui::GetCursorScreenPos();
			if (cache.valid && cache.sig == sig && cache.gen == detail::cacheGeneration()
				&& cache.size.x == r.w && cache.size.y == r.h
				&& cache.texStamp == detail::atlasTexStamp()) {   // 1.92：图集重打包后 UV 全变，必须重录
				// 命中：提交 item（hover/点击/工具提示照常）+ 回放几何
				++detail::cacheHits();
				if (detail::geometryCacheDebug()) {
					std::printf("[cache] HIT  rect=(%.0f,%.0f,%.0f,%.0f) origin=(%.0f,%.0f) cachedOrigin=(%.0f,%.0f) vtx=%d\n",
						r.x, r.y, r.w, r.h, origin.x, origin.y, cache.origin.x, cache.origin.y,
						static_cast<int>(cache.vtx.size()));
					std::fflush(stdout);
				}
				const float bb[4] = {origin.x, origin.y, r.w, r.h};
				detail::submitCachedItem(bb, ImGui::GetID("##wg2cached"));
				detail::replayCachedGeometry(cache, ImVec2(origin.x - cache.origin.x, origin.y - cache.origin.y));
			}
			else {
				// 未命中：正常绘制并录制（只在「没换纹理/裁剪、确实产生了几何」时录制）
				++detail::cacheMisses();
				ImDrawList* dl = ImGui::GetWindowDrawList();
				if (detail::geometryCacheDebug() && dl->_VtxCurrentIdx != static_cast<unsigned int>(dl->VtxBuffer.Size)) {
					std::printf("[cache] !! invariant broken BEFORE record: _VtxCurrentIdx=%u VtxSize=%d cmdVtxOffset=%u\n",
						dl->_VtxCurrentIdx, dl->VtxBuffer.Size, dl->_CmdHeader.VtxOffset);
					std::fflush(stdout);
				}
				const int vtx0 = dl->VtxBuffer.Size;
				const int idx0 = dl->IdxBuffer.Size;
				const int cmd0 = dl->CmdBuffer.Size;
				widget.draw(r);
				const int vtx1 = dl->VtxBuffer.Size;
				const int idx1 = dl->IdxBuffer.Size;
				const int cmd1 = dl->CmdBuffer.Size;
				if (cmd1 == cmd0 && vtx1 > vtx0 && idx1 > idx0 && dl->CmdBuffer.Size > 0) {
					cache.vtx.assign(dl->VtxBuffer.Data + vtx0, dl->VtxBuffer.Data + vtx1);
					// 索引存「相对本控件顶点基址」的偏移：回放时整体平移到新基址。
					// 直接存绝对索引会在回放时被再加一次基址（画面表现为文字缺字/错位）。
					cache.idx.resize(static_cast<std::size_t>(idx1 - idx0));
					for (int k = 0; k < idx1 - idx0; ++k) {
						cache.idx[static_cast<std::size_t>(k)] =
							static_cast<ImDrawIdx>(dl->IdxBuffer[idx0 + k] - static_cast<unsigned int>(vtx0));
					}
					// 1.92：存纹理引用而不是 TexID——此刻图集可能还没上传，调 GetTexID() 会断言
					cache.texture = dl->CmdBuffer.back().TexRef;
					cache.texStamp = detail::atlasTexStamp();
					cache.origin = origin;
					cache.size = ImVec2(r.w, r.h);
					cache.sig = sig;
					cache.gen = detail::cacheGeneration();
					cache.valid = true;
					if (detail::geometryCacheDebug()) {
						std::printf("[cache] REC  rect=(%.0f,%.0f,%.0f,%.0f) origin=(%.0f,%.0f) vtx=%d idx=%d tex=%llu\n",
							r.x, r.y, r.w, r.h, origin.x, origin.y,
							static_cast<int>(cache.vtx.size()), static_cast<int>(cache.idx.size()),
							static_cast<unsigned long long>(cache.texture._TexID));
						std::fflush(stdout);
					}
				}
				else {
					cache.clear();
				}
			}
		}
		else {
			widget.draw(r);
		}
	}
	else if constexpr (requires { rootOf(widget); }) {
		drawWidget(rootOf(widget), r);   // 组合控件：框架画 root
		if constexpr (requires { widget.overlays(); }) {
			std::apply([&](auto&... overlay) { (drawWidget(overlay, r), ...); }, widget.overlays());
		}
	}

	detail::captureItemState(st);
	(void)styleScope;

	// 纯自绘控件没有提交 item：补回 1.91 的「SetCursorPos 扩边界」语义（1.92 会断言）
	detail::settleCursorBounds();
	if (!st.enabled) ImGui::EndDisabled();
	ImGui::PopID();
}

// 流式包装：跟随光标排布（弹窗/菜单/主菜单栏等流式上下文专用）。
// 流式上下文中的子项应为流式原子（Label/Button/MenuItem…，draw() 忽略 rect）；
// 容器请用 drawWidget 显式定位。
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void drawFlow(W& widget) {
	auto& st = widgetChrome(widget);
	detail::resetItemState(st);
	if (!st.shown()) return;
	detail::pushWidgetId(widget);
	if (!renderable(widget)) {
		ImGui::PopID();
		return;
	}
	if (!st.enabled) ImGui::BeginDisabled();
	detail::StyleScope styleScope(st.styleOrEmpty());
	if constexpr (requires { widget.draw(Rect{}); }) {
		widget.draw(Rect{0.0f, 0.0f, 0.0f, 0.0f});
	}
	else if constexpr (requires { rootOf(widget); }) {
		drawWidget(rootOf(widget), Rect{0.0f, 0.0f, 0.0f, 0.0f});
	}
	detail::captureItemState(st);
	detail::settleCursorBounds();
	if (!st.enabled) ImGui::EndDisabled();
	ImGui::PopID();
}

// 根节点入口：静态树只需 layout(root, hostRect)
// 进入 layout 推进度量代数并开启 hint 缓存作用域：本次 layout 内同一子树只测一次。
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void layout(W& w, const Rect& host) {
	detail::LayoutScope scope;
	drawWidget(w, host);
}

// ============ 尺寸覆盖便捷函数 ============

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setFixedSize(W&& w, float width, float height) {
	auto& st = widgetChrome(w);
	++detail::layoutEpoch(); // 状态变更：失效布局期 hint 缓存
	auto& size = st.ensureCold().size;
	size.fixedW = width;
	size.fixedH = height;
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setPrefSize(W&& w, float width, float height) {
	auto& st = widgetChrome(w);
	++detail::layoutEpoch(); // 状态变更：失效布局期 hint 缓存
	auto& size = st.ensureCold().size;
	size.prefW = width;
	size.prefH = height;
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setMinSize(W&& w, float width, float height) {
	auto& st = widgetChrome(w);
	++detail::layoutEpoch(); // 状态变更：失效布局期 hint 缓存
	auto& size = st.ensureCold().size;
	size.minW = width;
	size.minH = height;
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setMaxSize(W&& w, float width, float height) {
	auto& st = widgetChrome(w);
	++detail::layoutEpoch(); // 状态变更：失效布局期 hint 缓存
	auto& size = st.ensureCold().size;
	size.maxW = width;
	size.maxH = height;
}

// 可见性 / 可用性 / 布局权重：统一入口
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setVisible(W&& w, bool v) { widgetChrome(w).visible = v; ++detail::layoutEpoch(); }

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setEnabled(W&& w, bool v) { widgetChrome(w).enabled = v; ++detail::layoutEpoch(); }

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setStretch(W&& w, float s) { widgetChrome(w).stretch = s; ++detail::layoutEpoch(); }

// 拉取式可见性：每帧求值，优先于 setVisible
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setVisibleFn(W&& w, std::function<bool()> fn) { widgetChrome(w).ensureCold().visibleFn = std::move(fn); ++detail::layoutEpoch(); }

// —— 样式覆盖（所有控件通用：原子控件、容器、组合控件）——
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline WidgetStyle& styleOf(W&& w) {
	auto& st = widgetChrome(w);
	const bool wasCold = st.hasCold();
	WidgetStyle& style = st.ensureCold().style;
	(void)wasCold;
	++detail::layoutEpoch();   // 返回引用后可能被就地修改：失效布局期 hint 缓存
	return style;
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setStyle(W&& w, WidgetStyle style) { widgetChrome(w).ensureCold().style = std::move(style); ++detail::layoutEpoch(); }

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void clearStyle(W&& w) {
	auto& st = widgetChrome(w);
	if (st.hasCold()) st.cold->style = WidgetStyle{};
	++detail::layoutEpoch();
}

// 焦点：请求下一次绘制把键盘焦点给该控件 / 查询最近一帧是否拥有焦点
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void requestFocus(W&& w) { widgetChrome(w).focusRequest = true; }

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline bool hasFocus(W&& w) { return widgetChrome(w).focused; }

// 最近一帧原生 item 状态。 edited/activated/deactivated 是逐帧脉冲，矩形使用屏幕坐标。
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline const ItemState& itemStateOf(W&& w) { return widgetChrome(w).item; }

template<class W> requires StaticWidget<std::remove_cvref_t<W>>
inline bool wasEdited(W&& w) { return itemStateOf(w).edited; }
template<class W> requires StaticWidget<std::remove_cvref_t<W>>
inline bool wasActivated(W&& w) { return itemStateOf(w).activated; }
template<class W> requires StaticWidget<std::remove_cvref_t<W>>
inline bool wasDeactivated(W&& w) { return itemStateOf(w).deactivated; }
template<class W> requires StaticWidget<std::remove_cvref_t<W>>
inline bool wasDeactivatedAfterEdit(W&& w) { return itemStateOf(w).deactivatedAfterEdit; }
template<class W> requires StaticWidget<std::remove_cvref_t<W>>
inline bool isVisibleInClip(W&& w) { return itemStateOf(w).visible; }

// 单边尺寸设置：sizeOf(w).fixedW / .prefWEm / .maxH ...
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline SizeOverrides& sizeOf(W&& w) {
	auto& st = widgetChrome(w);
	const bool wasCold = st.hasCold();
	SizeOverrides& size = st.ensureCold().size;
	(void)wasCold;
	++detail::layoutEpoch();   // 返回引用后可能被就地修改：失效布局期 hint 缓存
	return size;
}

} // namespace Mk::wg2
