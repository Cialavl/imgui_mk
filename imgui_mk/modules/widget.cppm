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

// ============ 后端辅助函数（实现：src/widget_support.cpp / src/canvas.cpp） ============

namespace detail {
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
inline Size hintOf(const W& w, const Size& avail) {
	if (detail::g_LayoutDepth <= 0) return detail::hintOfUncached(w, avail);

	auto& st = widgetChrome(w);
	auto& cache = st.hintCache;
	const std::uint64_t epoch = detail::layoutEpoch();
	const FontHandle font = backend::GetFont();
	const float fontPx = backend::GetFontSize();
	if (cache.valid && cache.epoch == epoch && cache.font == font && cache.fontPx == fontPx
		&& cache.avail.w == avail.w && cache.avail.h == avail.h) {
		return cache.size;
	}
	const Size s = detail::hintOfUncached(w, avail);
	cache.avail = avail;
	cache.size = s;
	cache.font = font;
	cache.fontPx = fontPx;
	cache.epoch = epoch;
	cache.valid = true;
	return s;
}

template<class W>
inline Policy policyOf(const W& w) {
	if constexpr (requires { w.policy(); }) return w.policy();
	else if constexpr (requires { rootOf(w); }) return policyOf(rootOf(w));
	else return Policy{};
}

template<class W>
concept StaticWidget = requires(const W& w, const Size& avail) {
	{ hintOf(w, avail) } -> std::convertible_to<Size>;
	{ policyOf(w) } -> std::convertible_to<Policy>;
} && (requires(W& mw, const Rect& rr) { mw.draw(rr); } || requires(W& mw) { rootOf(mw); })
  && detail::HasChromeSlot<std::remove_cvref_t<W>>;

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
		? (ov.fixedW >= 0.0f || ov.prefW >= 0.0f || ov.minW >= 0.0f || ov.maxW >= 0.0f)
		: (ov.fixedH >= 0.0f || ov.prefH >= 0.0f || ov.minH >= 0.0f || ov.maxH >= 0.0f);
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

// ============ 样式作用域 ============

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
inline std::uint64_t widgetCacheSignature(const W& w) {
	if constexpr (requires { w.cacheSignature(); }) return w.cacheSignature();
	else return 0;
}
} // namespace detail

// ============ 统一渲染包装 ============

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void drawWidget(W& widget, const Rect& r) {
	auto& st = widgetChrome(widget);
	detail::resetItemState(st);
	if (!st.shown()) return;

	backend::SetCursorPos(Vec2{r.x, r.y});
	detail::pushWidgetId(widget);
	if (!detail::renderableWith(widget, st)) {
		backend::PopID();
		return;
	}
	if (!st.enabled) backend::BeginDisabled(true);
	if (r.w > 0.0f) backend::SetNextItemWidth(r.w);

	if (st.focusRequest) {
		backend::SetKeyboardFocusHere();
		st.focusRequest = false;
	}

	detail::StyleScope styleScope(st.styleOrEmpty());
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
	(void)styleScope;

	detail::settleCursorBounds();
	if (!st.enabled) backend::EndDisabled();
	backend::PopID();
}

// 流式包装：跟随光标排布（弹窗/菜单/主菜单栏等流式上下文专用）
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void drawFlow(W& widget) {
	auto& st = widgetChrome(widget);
	detail::resetItemState(st);
	if (!st.shown()) return;
	detail::pushWidgetId(widget);
	if (!renderable(widget)) {
		backend::PopID();
		return;
	}
	if (!st.enabled) backend::BeginDisabled(true);
	detail::StyleScope styleScope(st.styleOrEmpty());
	if constexpr (requires { widget.draw(Rect{}); }) {
		widget.draw(Rect{0.0f, 0.0f, 0.0f, 0.0f});
	}
	else if constexpr (requires { rootOf(widget); }) {
		drawWidget(rootOf(widget), Rect{0.0f, 0.0f, 0.0f, 0.0f});
	}
	detail::captureItemState(st);
	detail::settleCursorBounds();
	if (!st.enabled) backend::EndDisabled();
	backend::PopID();
}

// 根节点入口：静态树只需 layout(root, hostRect)
template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void layout(W& w, const Rect& host) {
	detail::LayoutScope scope;
	drawWidget(w, host);
}

// ============ 尺寸覆盖 / 状态便捷函数 ============

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setFixedSize(W&& w, float width, float height) {
	auto& st = widgetChrome(w);
	++detail::layoutEpoch();
	auto& size = st.ensureCold().size;
	size.fixedW = width;
	size.fixedH = height;
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setPrefSize(W&& w, float width, float height) {
	auto& st = widgetChrome(w);
	++detail::layoutEpoch();
	auto& size = st.ensureCold().size;
	size.prefW = width;
	size.prefH = height;
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setMinSize(W&& w, float width, float height) {
	auto& st = widgetChrome(w);
	++detail::layoutEpoch();
	auto& size = st.ensureCold().size;
	size.minW = width;
	size.minH = height;
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setMaxSize(W&& w, float width, float height) {
	auto& st = widgetChrome(w);
	++detail::layoutEpoch();
	auto& size = st.ensureCold().size;
	size.maxW = width;
	size.maxH = height;
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setVisible(W&& w, bool v) { widgetChrome(w).visible = v; ++detail::layoutEpoch(); }

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setEnabled(W&& w, bool v) { widgetChrome(w).enabled = v; ++detail::layoutEpoch(); }

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setStretch(W&& w, float s) { widgetChrome(w).stretch = s; ++detail::layoutEpoch(); }

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setVisibleFn(W&& w, std::function<bool()> fn) {
	widgetChrome(w).ensureCold().visibleFn = std::move(fn);
	++detail::layoutEpoch();
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline WidgetStyle& styleOf(W&& w) {
	auto& st = widgetChrome(w);
	WidgetStyle& style = st.ensureCold().style;
	++detail::layoutEpoch();
	return style;
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void setStyle(W&& w, WidgetStyle style) {
	widgetChrome(w).ensureCold().style = std::move(style);
	++detail::layoutEpoch();
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void clearStyle(W&& w) {
	auto& st = widgetChrome(w);
	if (st.hasCold()) st.cold->style = WidgetStyle{};
	++detail::layoutEpoch();
}

template<class W>
requires StaticWidget<std::remove_cvref_t<W>>
inline void requestFocus(W&& w) { widgetChrome(w).focusRequest = true; }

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
inline SizeOverrides& sizeOf(W&& w) {
	auto& st = widgetChrome(w);
	SizeOverrides& size = st.ensureCold().size;
	++detail::layoutEpoch();
	return size;
}

// ============ 画布 / 度量 / 交互 ============

struct Hit {
	bool pressed = false;
	bool hovered = false;
	bool active = false;
};

Hit hitTest(std::string_view label, const Rect& rect);
Hit hitTest(int id, std::string_view label, const Rect& rect);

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
