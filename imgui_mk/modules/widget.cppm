export module mkui:widget;
import std;
import :types;
import :backend;
import :style;

// Mk::wg2 静态控件协议与统一渲染包装（含画布/度量/交互补充层）。
//
// 控件 = 普通 struct：static constexpr id + hint(Size) + policy() + draw(Rect)，
// 并内嵌 ChromeSlot 承载引擎状态。所有原生绘制/度量通过 backend 执行，
// 本分区的公开签名不出现任何 ImGui 类型。

export namespace Mk::wg2 {

// 诊断只在订阅的帧内收集。矩形统一为 ImGui 屏幕坐标；不可测数据保持空值。
enum class LayoutRole { Custom, Row, Column, Grid, Wrap, Overlay, Text, Button, Field, Surface, Part };
enum class LayoutIssueKind {
	MinimumExceeded, Overflow, HitConflict, TextTruncated,
	CompressedBelowHint, Clipped, PartOverlap
};
enum class LayoutSeverity { Warning, Error };
constexpr std::string_view layoutIssueName(LayoutIssueKind kind) {
	switch (kind) {
	case LayoutIssueKind::MinimumExceeded: return "MinimumExceeded";
	case LayoutIssueKind::Overflow: return "Overflow";
	case LayoutIssueKind::HitConflict: return "HitConflict";
	case LayoutIssueKind::TextTruncated: return "TextTruncated";
	case LayoutIssueKind::CompressedBelowHint: return "CompressedBelowHint";
	case LayoutIssueKind::Clipped: return "Clipped";
	case LayoutIssueKind::PartOverlap: return "PartOverlap";
	}
	return "Unknown";
}
enum class LayoutHitState { Available, Disabled, Clipped, NoSubmissionData, Replayed, Unknown };
inline constexpr std::size_t noLayoutNode = std::size_t(-1);

struct LayoutRecord {
	std::string path;
	std::size_t parent = noLayoutNode;
	LayoutRole role{};
	float fontSize{};
	std::optional<Size> measured;
	Size minimum{};
	Rect allocated{}, clip{};
	std::optional<Rect> submitted, hit;
	bool replayed{};
	bool reported{};       // 自绘控件主动上报，未上报不代表通过检查
	bool allowOverlap{};   // 装饰或有意叠放的自绘子项
	bool checkOverlap{};   // 两个都声明互斥的可见主体才检查相交
	bool enabled = true;   // 含父级禁用
	std::optional<Rect> childBounds; // ChildRegion 贴边范围，随内容滚动，未扣祖先裁剪
	std::optional<bool> previewFits; // 当前下拉预览和标签能否按完整内边距排下

	LayoutHitState hitState() const {
		if (replayed) return LayoutHitState::Replayed;
		if (!enabled) return LayoutHitState::Disabled;
		if (!submitted) return LayoutHitState::NoSubmissionData;
		if (!hit) return LayoutHitState::Unknown;
		if (hit->w > 0 && hit->h > 0) return LayoutHitState::Available;
		return LayoutHitState::Clipped;
	}
};

struct LayoutIssue {
	LayoutIssueKind kind{};
	std::size_t node{}, sibling = noLayoutNode;
	Size excess{};
	LayoutSeverity severity() const {
		return kind == LayoutIssueKind::CompressedBelowHint ? LayoutSeverity::Warning : LayoutSeverity::Error;
	}
};

struct LayoutFrame {
	WindowId window{};
	std::uint64_t frame{};
	std::vector<LayoutRecord> records;
	std::vector<LayoutIssue> issues;
};

namespace detail {
struct LayoutTrace {
	LayoutFrame frame;
	std::unordered_map<const Chrome*, Size> measured;
	std::size_t current = noLayoutNode;
	void deficit(Size amount);
	void finish(bool outline);
};
inline thread_local LayoutTrace* trace{};
struct TraceNode {
	LayoutTrace* owner{};
	std::uint64_t previousItem{};
	bool requireText{}, warnOnCompression{};
	void begin(std::string_view name, LayoutRole role, const Rect& bounds, const Chrome& st);
	void end(const ItemState& item);
	~TraceNode() {
		if (owner) owner->current = owner->frame.records[owner->current].parent;
	}
};
struct TraceScope {
	LayoutTrace* previous;
	explicit TraceScope(LayoutTrace* next) : previous(std::exchange(trace, next)) {}
	~TraceScope() { trace = previous; }
	TraceScope(const TraceScope&) = delete;
	TraceScope& operator=(const TraceScope&) = delete;
};
}

// 自绘控件在 draw 中可上报屏幕坐标的主体和实际命中矩形。未上报时保持未知。
inline void reportLayoutItem(Rect submitted, std::optional<Rect> hit = {}) {
	auto* trace = detail::trace;
	if (!trace || trace->current == noLayoutNode) return;
	auto& record = trace->frame.records[trace->current];
	record.submitted = submitted;
	record.hit = record.enabled ? hit : std::nullopt;
	record.reported = true;
}

// 同一自绘节点可以依次上报多个局部项。主体、命中区域均为屏幕坐标。
struct LayoutPartOptions {
	std::optional<Rect> hit;
	std::optional<Size> measured; // 文本省略前的自然尺寸
	bool requireFullText{};
	bool requireUnclipped{};
	bool checkOverlap{};
	bool allowOverlap{};
};

namespace detail {
void appendLayoutPart(LayoutTrace&, std::string_view, Rect, const LayoutPartOptions&);

// 仅修正当前子窗的像素取整。进入嵌套窗口时不能沿用外层内容边界。
struct ChildContentScope {
	backend::NativeDrawList list;
	Rect bounds;
	const ChildContentScope* previous;
	explicit ChildContentScope(Rect allocation);
	~ChildContentScope();
	ChildContentScope(const ChildContentScope&) = delete;
	ChildContentScope& operator=(const ChildContentScope&) = delete;
};
Rect boundChildContent(Rect content);
}
inline void reportLayoutPart(std::string_view name, Rect body, const LayoutPartOptions& options = {}) {
	auto* trace = detail::trace;
	if (trace && trace->current != noLayoutNode)
		detail::appendLayoutPart(*trace, name, body, options);
}

using LayoutCallback = std::function<void(const LayoutFrame&)>;
struct LayoutSubscription {
	LayoutCallback callback;
	bool outline{};
};
using LayoutToken = std::shared_ptr<const LayoutSubscription>;

// ============ 后端辅助函数（实现：src/widget_support.cpp / src/canvas.cpp） ============

namespace detail {
// 仅基准调用者在 UI 线程的采样区间内绑定，正常帧不读取计时器。
struct LayoutSample {
	std::uint64_t checks{}, measures{}, hits{}, arranged{}, reused{}, dirty{};
	double measureSeconds{}, arrangeSeconds{}, drawSeconds{};
};
inline thread_local LayoutSample* layoutSample{};

// 同一布局周期内测量和绘制共享动态文本，不回写静态属性。
class TextSnapshot {
	mutable std::string text_;
	mutable std::uint64_t epoch_{};
public:
	std::string_view read(const std::string& fallback, const std::function<std::string()>& provider) const {
		if (!provider) return fallback;
		if (!g_LayoutDepth || epoch_ != layoutEpoch()) {
			text_ = provider();
			epoch_ = layoutEpoch();
		}
		return text_;
	}
};

Vec2 cachedTextSize(std::string_view text, bool hideHash = false, float wrap = -1.0f);
Vec2 cachedTextSizeC(const char* text);
std::uint64_t takeTextMeasureMisses();
std::string ellipsize(std::string_view text, float avail);
float frameH();
float frameWidthFor(float totalW, std::string_view label);
void captureItemState(Chrome& chrome);
void resetItemState(Chrome& chrome);
void settleCursorBounds();
void replayCachedGeometry(const CachedGeometry& geometry, Vec2 delta);
bool geometryCacheEnabled();
std::uint64_t styleCacheSignature(const WidgetStyle& style);
bool tryReplayCachedGeometry(CachedGeometry& cache, std::uint64_t sig, const Rect& rect);
void beginGeometryRecord(CachedGeometry& cache);
void endGeometryRecord(CachedGeometry& cache, std::uint64_t sig, const Rect& rect);
} // namespace detail

// 文本内容哈希（几何缓存签名用）：FNV-1a，返回非 0（0 表示不参与缓存）
inline std::uint64_t hashText(std::string_view text) {
	std::uint64_t h = 1469598103934665603ull;
	for (unsigned char c : text) {
		h ^= c;
		h *= 1099511628211ull;
	}
	return h != 0 ? h : 1;
}

// UTF-8 首字节 -> 码点字节数
inline std::size_t utf8CharLen(unsigned char c) {
	if (c < 0x80) return 1;
	if ((c >> 5) == 0x06) return 2;
	if ((c >> 4) == 0x0E) return 3;
	if ((c >> 3) == 0x1E) return 4;
	return 1;
}

// ============ 控件协议 ============

namespace detail {
template<class W>
inline void pushWidgetId(const W& w) {
	if constexpr (requires { W::id; }) {
		if constexpr (W::id.size > 0) {
			backend::PushID(std::string_view(W::id.data, W::id.size));
			return;
		}
	}
	backend::PushID(static_cast<const void*>(&w));
}

template<class W>
inline bool renderableWith(const W& w, const Chrome& st) {
	if (!st.shown()) return false;
	if constexpr (requires { w.shouldRender(); }) return w.shouldRender();
	else return true;
}
} // namespace detail

template<class W>
inline bool renderable(const W& w) {
	return detail::renderableWith(w, widgetChrome(w));
}

template<class W>
concept HasRoot = requires(W& w) { w.root; } || requires(W& w) { w.root(); };

template<class W>
requires HasRoot<W>
inline decltype(auto) rootOf(W& w) {
	if constexpr (requires { w.root; } && !requires { w.root(); }) return (w.root);
	else return w.root();
}

template<class W>
inline Size hintOf(const W& w, const Size& avail);

namespace detail {
class StyleScope {
public:
	explicit StyleScope(const WidgetStyle& style);
	~StyleScope();
	StyleScope(const StyleScope&) = delete;
	StyleScope& operator=(const StyleScope&) = delete;

private:
	int colors_ = 0;
	int vars_ = 0;
	bool fontPushed_ = false;
};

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
		return Size{};
	}
}
} // namespace detail

template<class W>
inline Size hintOf(const W& storage, const Size& avail) {
	const auto& w = detail::widgetRef(storage);
	auto& st = widgetChrome(w);
	// 测量和绘制使用相同的局部字号、内边距与间距。
	const auto& overrides = st.styleOrEmpty();
	std::optional<detail::StyleScope> local;
	if (overrides.font || overrides.padding || overrides.spacing) local.emplace(overrides);
	// 候选树与实际布局可能宽度相同，不能复用或污染实际树的测量缓存。
	if (detail::measuring || detail::g_LayoutDepth <= 0) return detail::hintOfUncached(w, avail);

	auto& cache = st.hintCache;
	const std::uint64_t epoch = detail::layoutEpoch();
	const FontHandle font = backend::GetFont();
	const float fontPx = backend::GetFontSize();
	bool stable = false;
	if constexpr (requires { w.stableHint(); }) stable = st.owner && w.stableHint();
	if (!stable) ++detail::dynamicReads;
	const auto reads = detail::dynamicReads;
	const auto style = backend::Style();
	if (cache.valid && (cache.epoch == epoch || (stable && cache.persistent)) && cache.version == st.version &&
		cache.fontVersion == detail::fontGeneration() && cache.styleVersion == detail::cacheGeneration() &&
		cache.spacing == style.itemSpacing && cache.windowPadding == style.windowPadding &&
		cache.padding.x == style.framePadding.x && cache.padding.y == style.framePadding.y &&
		cache.innerSpacing.x == style.itemInnerSpacing.x && cache.innerSpacing.y == style.itemInnerSpacing.y &&
		cache.font == font && cache.fontPx == fontPx
		&& cache.avail.w == avail.w && cache.avail.h == avail.h) {
		if (detail::layoutSample) ++detail::layoutSample->hits;
		if (!cache.persistent) ++detail::dynamicReads;
		if (detail::trace) detail::trace->measured[&st] = cache.size;
		return cache.size;
	}
	if (detail::layoutSample) ++detail::layoutSample->measures;
	const Size s = detail::hintOfUncached(w, avail);
	cache.avail = avail;
	if (detail::trace) detail::trace->measured[&st] = s;
	cache.size = s;
	cache.font = font;
	cache.fontPx = fontPx;
	cache.epoch = epoch;
	cache.fontVersion = detail::fontGeneration();
	cache.styleVersion = detail::cacheGeneration();
	cache.version = st.version;
	cache.padding = style.framePadding;
	cache.innerSpacing = style.itemInnerSpacing;
	cache.spacing = style.itemSpacing;
	cache.windowPadding = style.windowPadding;
	cache.persistent = stable && reads == detail::dynamicReads;
	cache.valid = true;
	return s;
}

template<class W>
inline Policy policyOf(const W& storage) {
	const auto& w = detail::widgetRef(storage);
	if constexpr (requires { w.policy(); }) return w.policy();
	else if constexpr (requires { rootOf(w); }) return policyOf(rootOf(w));
	else return Policy{};
}

template<class W>
concept WidgetObject = requires(const W& w, const Size& avail) {
	{ hintOf(w, avail) } -> std::convertible_to<Size>;
	{ policyOf(w) } -> std::convertible_to<Policy>;
} && (requires(W& mw, const Rect& rr) { mw.draw(rr); } || requires(W& mw) { rootOf(mw); })
  && detail::HasChromeSlot<std::remove_cvref_t<W>>;

template<class W>
concept StaticWidget = WidgetObject<std::remove_cvref_t<decltype(detail::widgetRef(std::declval<W&>()))>>;

// ============ 尺寸权威（显式固定/填充轴影响实际控件尺寸） ============
// 布局分配给控件的矩形可能大于控件自然尺寸（容器交叉轴铺满、窗口 Fill 锚点等）。
// 控件只在「该轴被显式约束」时才按矩形尺寸绘制与命中：固定/首选/最小/最大覆盖，
// 或窗口/布局显式声明的 Fill/Between 跨度。其余情况保留自然尺寸（旧行为）。
namespace detail {
struct SizeAuthority {
	bool width = false;
	bool height = false;
};

// 当前绘制调用的尺寸权威位（线程内栈式保存/恢复）
inline SizeAuthority& drawSizeAuthority() {
	static thread_local SizeAuthority authority{};
	return authority;
}

// 控件的尺寸覆盖是否显式约束了该轴
inline bool sizeOverrideExplicit(const Chrome& st, bool horizontal) {
	const SizeOverrides& ov = st.sizeOrEmpty();
	return horizontal
		? (ov.fixedW >= 0.0f || ov.prefW >= 0.0f || ov.minW >= 0.0f || ov.maxW >= 0.0f
			|| ov.fixedWEm >= 0 || ov.prefWEm >= 0 || ov.minWEm >= 0 || ov.maxWEm >= 0)
		: (ov.fixedH >= 0.0f || ov.prefH >= 0.0f || ov.minH >= 0.0f || ov.maxH >= 0.0f
			|| ov.fixedHEm >= 0 || ov.prefHEm >= 0 || ov.minHEm >= 0 || ov.maxHEm >= 0);
}

struct SizeAuthorityScope {
	SizeAuthority saved;
	explicit SizeAuthorityScope(const SizeAuthority& current) : saved(drawSizeAuthority()) {
		drawSizeAuthority() = current;
	}
	~SizeAuthorityScope() { drawSizeAuthority() = saved; }
	SizeAuthorityScope(const SizeAuthorityScope&) = delete;
	SizeAuthorityScope& operator=(const SizeAuthorityScope&) = delete;
};
} // namespace detail

namespace detail {
template<class W>
inline std::uint64_t widgetCacheSignature(const W& w) {
	if constexpr (requires { w.cacheSignature(); }) return w.cacheSignature();
	else return 0;
}

template<class W, class F>
void visitChildren(W& node, F fn) {
	if constexpr (requires { node.visitChildren(fn); }) node.visitChildren(fn);
	else if constexpr (requires { std::tuple_size<decltype(node.children)>::value; })
		std::apply([&](auto&... child) { (fn(child), ...); }, node.children);
	else if constexpr (requires { widgetRef(node.child).chromeSlot; }) fn(node.child);
	else if constexpr (requires { widgetRef(node.root).chromeSlot; }) fn(node.root);
}

template<class W>
void releaseEmpty(W& storage) {
	auto& widget = widgetRef(storage);
	auto& st = widgetChrome(widget);
	if (st.owner) st.releaseSubtree();
	else {
		st.releaseInput();
		visitChildren(widget, [](auto& child) {
			if constexpr (requires { widgetRef(child).chromeSlot; }) releaseEmpty(child);
		});
	}
}

// ImGui 的窗口裁剪同时参与鼠标命中。仅压绘制列表的裁剪栈无法限制点击。
struct AllocationClip {
	bool active;
	AllocationClip(bool bounded, const Rect& r) : active(bounded) {
		if (!active) return;
		const auto p = backend::GetCursorScreenPos();
		backend::PushClipRect(p, {p.x + r.w, p.y + r.h}, true);
	}
	~AllocationClip() { if (active) backend::PopClipRect(); }
	AllocationClip(const AllocationClip&) = delete;
	AllocationClip& operator=(const AllocationClip&) = delete;
};

// 用户回调可修改 enabled 或提前退出。仅按进入时压入的状态退栈。
struct WidgetScope {
	bool disabled;
	template<class W>
	WidgetScope(const W& widget, bool enabled) : disabled(!enabled) {
		pushWidgetId(widget);
		if (disabled) backend::BeginDisabled(true);
	}
	~WidgetScope() {
		if (disabled) backend::EndDisabled();
		backend::PopID();
	}
	WidgetScope(const WidgetScope&) = delete;
	WidgetScope& operator=(const WidgetScope&) = delete;
};
} // namespace detail

// ============ 统一渲染包装 ============

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void drawWidget(W& storage, const Rect& r) {
	auto& widget = detail::widgetRef(storage);
	auto& st = widgetChrome(widget);
	if (!st.owner) st.dirty = Dirty::None;
	using Widget = std::remove_cvref_t<decltype(widget)>;
	constexpr bool bounded = !requires { requires Widget::independentSurface; };
	auto beginTrace = [&](detail::TraceNode& node) {
		std::string_view name;
		if constexpr (requires { Widget::id.data; }) name = {Widget::id.data, Widget::id.size};
		LayoutRole role = bounded ? LayoutRole::Custom : LayoutRole::Surface;
		if constexpr (requires { Widget::layoutRole; }) role = Widget::layoutRole;
		node.begin(name, role, r, st);
	};
	const bool empty = bounded && (r.w <= 0 || r.h <= 0);
	if (empty) {
		// 零尺寸不调用 draw，也不移动光标或提交原生项。
		if (detail::trace && st.sizeOrEmpty().warnOnCompression && detail::renderableWith(widget, st)) {
			if (!detail::trace->measured.contains(&st)) (void)hintOf(widget, {});
			detail::TraceNode node;
			beginTrace(node);
			node.end({});
		}
		detail::releaseEmpty(widget);
		return;
	}
	detail::resetItemState(st);
	if (!detail::renderableWith(widget, st)) return;
	// 直接 layout 的根控件可能没有经过父级测量。
	if (detail::trace && st.sizeOrEmpty().warnOnCompression && !detail::trace->measured.contains(&st))
		(void)hintOf(widget, {});
	backend::SetCursorPos(Vec2{r.x, r.y});
	detail::AllocationClip clip(bounded, r);
	detail::WidgetScope widgetScope(widget, st.enabled);
	if (r.w > 0.0f) backend::SetNextItemWidth(r.w);

	if (st.focusRequest) {
		backend::SetKeyboardFocusHere();
		st.focusRequest = false;
	}

	detail::StyleScope styleScope(st.styleOrEmpty());
	detail::TraceNode diagnostic;
	if (detail::trace) beginTrace(diagnostic);
	// 尺寸权威：继承调用方（窗口/布局）声明的显式轴，并合并控件自身的尺寸覆盖；
	// 只看本控件自己的绘制，子控件各自重新计算（drawWidget 递归时再叠加）。
	const detail::SizeAuthority inheritedAuthority = detail::drawSizeAuthority();
	const detail::SizeAuthorityScope authorityScope{detail::SizeAuthority{
		inheritedAuthority.width || detail::sizeOverrideExplicit(st, true),
		inheritedAuthority.height || detail::sizeOverrideExplicit(st, false)}};
	if constexpr (requires { widget.draw(r); }) {
		const bool cacheable = st.enabled && r.w > 0.0f && r.h > 0.0f && detail::geometryCacheEnabled();
		const std::uint64_t wsig = cacheable ? detail::widgetCacheSignature(widget) : 0;
		const std::uint64_t sig = wsig != 0 ? (wsig ^ detail::styleCacheSignature(st.styleOrEmpty())) : 0;
		if (sig != 0) {
			auto& cache = st.ensureCold().cache;
			if (!detail::tryReplayCachedGeometry(cache, sig, r)) {
				detail::beginGeometryRecord(cache);
				widget.draw(r);
				detail::endGeometryRecord(cache, sig, r);
			} else if (auto* trace = detail::trace) {
				trace->frame.records[trace->current].replayed = true;
			}
		}
		else {
			widget.draw(r);
		}
	}
	else if constexpr (requires { rootOf(widget); }) {
		drawWidget(rootOf(widget), r);
		if constexpr (requires { widget.overlays(); }) {
			std::apply([&](auto&... overlay) { (drawWidget(overlay, r), ...); }, widget.overlays());
		}
	}

	detail::captureItemState(st);
	if (diagnostic.owner) diagnostic.end(st.item);
	(void)styleScope;

	detail::settleCursorBounds();
}

// 流式包装：跟随光标排布（弹窗/菜单/主菜单栏等流式上下文专用）
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void drawFlow(W& storage) {
	auto& widget = detail::widgetRef(storage);
	auto& st = widgetChrome(widget);
	if (!st.owner) st.dirty = Dirty::None;
	detail::resetItemState(st);
	if (!detail::renderableWith(widget, st)) return;
	detail::WidgetScope widgetScope(widget, st.enabled);
	if (st.focusRequest) {
		backend::SetKeyboardFocusHere();
		st.focusRequest = false;
	}
	detail::StyleScope styleScope(st.styleOrEmpty());
	if constexpr (requires { widget.draw(Rect{}); }) {
		widget.draw(Rect{0.0f, 0.0f, 0.0f, 0.0f});
	}
	else if constexpr (requires { rootOf(widget); }) {
		drawFlow(rootOf(widget));
	}
	detail::captureItemState(st);
	detail::settleCursorBounds();
}

// 根节点入口：静态树只需 layout(root, hostRect)
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void layout(W& w, const Rect& host) {
	detail::LayoutScope scope;
	drawWidget(w, host);
}

// ============ 尺寸覆盖 / 状态便捷函数 ============

namespace detail {
inline void validateSize(const SizeOverrides& next) {
	auto axis = [](float min, float max, float pref, float fixed) {
		return std::isfinite(min) && std::isfinite(max) && std::isfinite(pref) && std::isfinite(fixed)
			&& (min < 0 || max < 0 || min <= max);
	};
	if (!axis(next.minW, next.maxW, next.prefW, next.fixedW)
		|| !axis(next.minH, next.maxH, next.prefH, next.fixedH)
		|| !axis(next.minWEm, next.maxWEm, next.prefWEm, next.fixedWEm)
		|| !axis(next.minHEm, next.maxHEm, next.prefHEm, next.fixedHEm))
		throw std::invalid_argument("MKUI: invalid size range");
}

inline void applySize(Chrome& st, const SizeOverrides& next) {
	if (next == st.sizeOrEmpty()) return;
	st.ensureCold().size = next;
	st.invalidate(Dirty::MeasureLayout);
}

inline void applyVisibility(Chrome& st, bool visible) {
	if (st.visible == visible) return;
	st.visible = visible;
	if (!visible) st.releaseSubtree();
	st.invalidate(Dirty::MeasureLayout);
}
} // namespace detail

// 整体替换。只改部分字段时使用 updateSizeOverrides 或单属性入口。
template<StaticWidget W>
inline void setSizeOverrides(W&& w, const SizeOverrides& next) {
	detail::validateSize(next);
	detail::applySize(widgetChrome(w), next);
}

template<StaticWidget W, class Edit>
inline void updateSizeOverrides(W&& w, Edit&& edit) {
	auto next = widgetChrome(w).sizeOrEmpty();
	std::invoke(std::forward<Edit>(edit), next);
	setSizeOverrides(w, next);
}

template<StaticWidget W>
inline void setFixedWidth(W&& w, float pixels) {
	updateSizeOverrides(w, [=](auto& s) { s.fixedW = pixels; s.fixedWEm = -1; });
}

template<StaticWidget W>
inline void setFixedHeight(W&& w, float pixels) {
	updateSizeOverrides(w, [=](auto& s) { s.fixedH = pixels; s.fixedHEm = -1; });
}

template<StaticWidget W>
inline void setRequireFullText(W&& w, bool required = true) {
	updateSizeOverrides(w, [=](auto& s) { s.requireFullText = required; });
}

template<StaticWidget W>
inline void setWarnOnCompression(W&& w, bool enabled = true) {
	updateSizeOverrides(w, [=](auto& s) { s.warnOnCompression = enabled; });
}

// 候选方案只借用节点和属性。若控件被移动、替换或卸载，应重新建立方案。
class LayoutCandidate {
	detail::MeasureOverrides overrides_;
public:
	template<StaticWidget W>
	void setVisible(W& w, bool visible) {
		auto& st = widgetChrome(w);
		if (st.cold && st.cold->visibleFn)
			throw std::invalid_argument("MKUI: candidate visibility conflicts with visibleFn");
		overrides_.visibility[&st] = visible;
	}

	template<StaticWidget W>
	void setSizeOverrides(W& w, const SizeOverrides& size) {
		detail::validateSize(size);
		overrides_.sizes[&widgetChrome(w)] = size;
	}

	// 第一次编辑取正式约束的快照，后续只编辑本方案。回调或校验失败不改变原方案。
	template<StaticWidget W, class Edit>
	void updateSizeOverrides(W& w, Edit&& edit) {
		auto& st = widgetChrome(w);
		const auto it = overrides_.sizes.find(&st);
		auto next = it == overrides_.sizes.end() ? st.sizeOrEmpty() : it->second;
		std::invoke(std::forward<Edit>(edit), next);
		setSizeOverrides(w, next);
	}

	template<StaticWidget W>
	void setFixedWidth(W& w, float pixels) {
		updateSizeOverrides(w, [=](auto& s) { s.fixedW = pixels; s.fixedWEm = -1; });
	}

	template<StaticWidget W>
	void setFixedHeight(W& w, float pixels) {
		updateSizeOverrides(w, [=](auto& s) { s.fixedH = pixels; s.fixedHEm = -1; });
	}

	template<StaticWidget W>
	void setRequireFullText(W& w, bool required = true) {
		updateSizeOverrides(w, [=](auto& s) { s.requireFullText = required; });
	}

	template<StaticWidget W>
	void setWarnOnCompression(W& w, bool enabled = true) {
		updateSizeOverrides(w, [=](auto& s) { s.warnOnCompression = enabled; });
	}

	void setLength(Property<float, Dirty::MeasureLayout>& property, float value) {
		if (!std::isfinite(value)) throw std::invalid_argument("MKUI: invalid layout length");
		overrides_.lengths[&property] = value;
	}

	template<StaticWidget W>
	Size measureAtWidth(const W& w, float width) const {
		if (!std::isfinite(width) || width < 0)
			throw std::invalid_argument("MKUI: invalid measurement width");
		// 即使 hint 抛出异常也恢复外层测量环境。候选项不会写进本帧诊断。
		struct Restore {
			const detail::MeasureOverrides* prior;
			~Restore() { detail::measuring = prior; }
		} restore{std::exchange(detail::measuring, &overrides_)};
		detail::TraceScope silence(nullptr);
		detail::RenderScope read;
		if (!widgetChrome(w).shown()) return {};
		return hintOf(w, {width, 0});
	}

	void apply() const {
		if (detail::measuring) throw std::logic_error("MKUI: cannot apply while measuring");
		for (const auto& [node, visible] : overrides_.visibility)
			if (node->cold && node->cold->visibleFn)
				throw std::logic_error("MKUI: candidate visibility conflicts with visibleFn");
		for (const auto& [node, size] : overrides_.sizes) detail::applySize(*node, size);
		for (const auto& [property, value] : overrides_.lengths) *property = value;
		for (const auto& [node, visible] : overrides_.visibility) detail::applyVisibility(*node, visible);
	}
};

template<StaticWidget W>
inline Size measureAtWidth(const W& w, float width) {
	// 自定义 hint 调用此函数递归测量时，继续使用当前候选方案。
	if (!detail::measuring) return LayoutCandidate{}.measureAtWidth(w, width);
	if (!std::isfinite(width) || width < 0)
		throw std::invalid_argument("MKUI: invalid measurement width");
	if (!widgetChrome(w).shown()) return {};
	return hintOf(w, {width, 0});
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setFixedSize(W&& w, float width, float height) {
	auto size = widgetChrome(w).sizeOrEmpty();
	size.fixedW = width;
	size.fixedH = height;
	setSizeOverrides(w, size);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setPrefSize(W&& w, float width, float height) {
	auto size = widgetChrome(w).sizeOrEmpty();
	size.prefW = width;
	size.prefH = height;
	setSizeOverrides(w, size);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setMinSize(W&& w, float width, float height) {
	auto size = widgetChrome(w).sizeOrEmpty();
	size.minW = width;
	size.minH = height;
	setSizeOverrides(w, size);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setMaxSize(W&& w, float width, float height) {
	auto size = widgetChrome(w).sizeOrEmpty();
	size.maxW = width;
	size.maxH = height;
	setSizeOverrides(w, size);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setVisible(W&& w, bool v) {
	detail::applyVisibility(widgetChrome(w), v);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setEnabled(W&& w, bool v) {
	auto& st = widgetChrome(w);
	if (st.enabled == v) return;
	st.enabled = v;
	if (!v) st.releaseSubtree();
	st.invalidate(Dirty::Paint);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setShrinkPriority(W&& w, int priority) {
	auto size = widgetChrome(w).sizeOrEmpty();
	size.shrinkPriority = priority;
	setSizeOverrides(w, size);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setStretch(W&& w, float s) {
	auto& st = widgetChrome(w);
	if (st.stretch == s) return;
	st.stretch = s;
	st.invalidate(Dirty::Layout);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setVisibleFn(W&& w, std::function<bool()> fn) {
	auto& st = widgetChrome(w);
	if (st.hasCold() ? detail::sameValue(st.cold->visibleFn, fn) : !fn) return;
	st.ensureCold().visibleFn = std::move(fn);
	st.invalidate(Dirty::MeasureLayout);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline const WidgetStyle& styleOf(W&& w) { return widgetChrome(w).styleOrEmpty(); }

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setStyle(W&& w, WidgetStyle style) {
	auto& st = widgetChrome(w);
	const auto& old = st.styleOrEmpty();
	if (old == style) return;
	const bool geometry = old.padding != style.padding || old.spacing != style.spacing || old.font != style.font;
	st.ensureCold().style = std::move(style);
	st.invalidate(geometry ? Dirty::MeasureLayout : Dirty::Paint);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void clearStyle(W&& w) { setStyle(w, {}); }

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void requestFocus(W&& w) {
	auto& st = widgetChrome(w);
	if (st.focusRequest) return;
	st.focusRequest = true;
	st.invalidate(Dirty::Paint);
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline bool hasFocus(W&& w) { return widgetChrome(w).focused; }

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

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline const SizeOverrides& sizeOf(W&& w) { return widgetChrome(w).sizeOrEmpty(); }

// ============ 画布 / 度量 / 交互 ============

struct Hit {
	bool pressed = false;
	bool hovered = false;
	bool active = false;
};

Hit hitTest(std::string_view label, const Rect& rect);
Hit hitTest(int id, std::string_view label, const Rect& rect);

// 限高排版拥有分行文本，测量和绘制复用同一结果。空行也占一行。
struct WrappedTextLayout {
	Rect box;
	float fontSize{}, lineHeight{}, height{};
	std::vector<std::string> lines;
	bool truncated{};
};

class Canvas {
public:
	Canvas() = default;

	static Canvas window();
	bool valid() const { return list_ != nullptr; }

	void rectFilled(const Vec2& a, const Vec2& b, Color32 c, float rounding = 0.0f);
	void rectFilled(const Rect& r, Color32 c, float rounding = 0.0f);
	void rect(const Vec2& a, const Vec2& b, Color32 c, float rounding = 0.0f, float thickness = 1.0f);
	void rect(const Rect& r, Color32 c, float rounding = 0.0f, float thickness = 1.0f);
	void line(const Vec2& a, const Vec2& b, Color32 c, float thickness = 1.0f);
	void circle(const Vec2& center, float radius, Color32 c, int segments = 0, float thickness = 1.0f);
	void circleFilled(const Vec2& center, float radius, Color32 c, int segments = 0);
	void multiColorRect(const Vec2& a, const Vec2& b, Color32 ul, Color32 ur, Color32 br, Color32 bl);
	void text(const Vec2& pos, std::string_view s, Color32 c, float size = 0.0f);
	void pathClear();
	void pathLineTo(const Vec2& p);
	void pathStroke(Color32 c, bool closed = false, float thickness = 1.0f);
	void pathFillConvex(Color32 c);
	void pushClip(const Rect& r);
	void popClip();
	float textWrapped(const Rect& box, std::string_view s, Color32 c, float size = 0.0f, int maxLines = 0);
	void textWrapped(const WrappedTextLayout& text, Color32 c);

private:
	explicit Canvas(backend::NativeDrawList list) : list_(list) {}
	backend::NativeDrawList list_ = nullptr;
};

// ============ 度量 / 状态 ============

namespace metrics {
float fontSize();
float lineHeight();
float frameHeight();
Vec2 itemSpacing();
Vec2 windowPadding();
Vec2 textSize(std::string_view text, float wrapWidth = -1.0f);
unsigned int frameCount();
Vec2 cursorPos();
Vec2 availRegion();

Vec2 textSizeAt(float size, std::string_view s);
WrappedTextLayout wrapText(Rect box, std::string_view text, float size = 0.f, int maxLines = 0);
float time();
float deltaTime();
float mouseWheel();
float framerate();
Vec2 cursorScreenPos();
Vec2 mousePos();
bool mouseDown(int button = 0);
bool mouseClicked(int button = 0);
Rect screenContentRect();
void setCursorScreenPos(const Vec2& p);
bool windowHovered();
bool mouseHoveringRect(const Rect& r);
void scrollHereY(float centerRatio = 0.5f);
void tooltip(std::string_view text);
std::string clipboard();
} // namespace metrics

// ============ 坐标换算（容器内部使用） ============

Vec2 toWindowLocal(const Vec2& screenPos);
void placeCursorWindow(const Rect& r);
void placeCursorScreen(const Rect& r);
Rect contentRect();

// ============ 剪贴板 / 鼠标指针 ============

inline void setClipboard(const std::string& text) { backend::SetClipboardText(text); }

inline void setCursor(Cursor c) { backend::SetMouseCursor(c); }
inline void cursorOnHover(Cursor c) { if (backend::IsItemHovered()) backend::SetMouseCursor(c); }

// ============ 窗口 / 弹窗辅助 ============

void setNextWindowSize(const Vec2& size, bool always = true);
void setNextWindowPos(const Vec2& pos, bool appearingOnly = true);
void windowSetSize(const Vec2& size);
void windowSetPos(const Vec2& pos);
bool windowAppearing();
Vec2 mainViewportCenter();
inline void closePopup() { backend::CloseCurrentPopup(); }

// 兼容旧名（canvas.h 的窗口标志常量）
enum WinFlag : WindowFlags {
	WinNone = 0,
	WinNoScrollbar = winflags::NoScrollbar,
	WinNoScrollWithMouse = winflags::NoScrollWithMouse,
	WinNoBackground = winflags::NoBackground,
	WinNoResize = winflags::NoResize,
};

// ============ 快捷键注册辅助 ============

template<class WindowT>
inline void addShortcut(WindowT& window, Key key, std::function<void()> fn,
	bool ctrl = false, bool shift = false, bool alt = false) {
	window.addShortcut(key, std::move(fn), ctrl, shift, alt);
}

} // namespace Mk::wg2
