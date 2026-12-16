export module mkui:types;
import std;

// Mk::wg2 —— 框架值类型层（公开接口不出现任何原生 ImGui 类型）。
//
// 本分区只包含纯数据与纯逻辑类型：几何/颜色/键位/资源句柄/标志位、
// 控件状态槽（Chrome）与几何缓存容器。所有与渲染后端相关的操作都在
// 其它分区声明、由 src/ 下的实现单元完成调用。

export namespace Mk {
class WindowCore;
template<class T> class View;
template<class T> class Window;
class EngineCore;

struct WindowId {
	std::uint32_t slot{};
	std::uint64_t generation{};
	explicit operator bool() const { return generation != 0; }
	bool operator==(const WindowId&) const = default;
};

struct MountHandle {
	WindowId owner{};
	std::uint32_t slot{};
	std::uint64_t generation{};
	explicit operator bool() const { return generation != 0; }
	bool operator==(const MountHandle&) const = default;
};

struct Embedded {
	enum class Edge { Top, Bottom, Left, Right, Fill };
	Edge edge;
	float extent{};
	float minExtent = 1.f, maxExtent = std::numeric_limits<float>::max();
	Embedded limits(float minimum, float maximum) const {
		Embedded result{edge, extent, minimum, maximum};
		if (!result.valid() || edge == Edge::Fill) throw std::invalid_argument("MKUI: invalid panel limits");
		return result;
	}
	static Embedded top(float h) { return {Edge::Top, h}; }
	static Embedded bottom(float h) { return {Edge::Bottom, h}; }
	static Embedded left(float w) { return {Edge::Left, w}; }
	static Embedded right(float w) { return {Edge::Right, w}; }
	static Embedded fill() { return {Edge::Fill}; }
	bool valid() const {
		if (edge == Edge::Fill) return extent == 0 && minExtent == 1.f && maxExtent == std::numeric_limits<float>::max();
		return edge >= Edge::Top && edge <= Edge::Right && std::isfinite(minExtent) && std::isfinite(maxExtent)
			&& minExtent > 0 && minExtent <= extent && extent <= maxExtent;
	}
};

// 原生客户区物理像素，不含标题和边框。
struct ClientPixels {
	int width{}, height{};
	bool operator==(const ClientPixels&) const = default;
};

struct Floating {
	int width = 960, height = 640;
	bool centered{}, modalWindow{};
	ClientPixels minimum{};
	Floating& minimumClientSize(ClientPixels value) { minimum = value; return *this; }
	Floating& size(int w, int h) { width = w; height = h; return *this; }
	Floating& center() { centered = true; return *this; }
	Floating& modal() { modalWindow = true; return *this; }
	bool valid() const { return width > 0 && height > 0 && minimum.width >= 0 && minimum.height >= 0; }
};

enum class Dirty : std::uint8_t { None = 0, Measure = 1, Layout = 2, MeasureLayout = 3, Paint = 4, Structure = 8 };
enum class NodeKind { Engine, Window, Layout, Widget };
namespace wg2 { struct Chrome; }

class NodeView {
public:
	NodeView() = default;
	explicit NodeView(wg2::Chrome* node) : node_(node) {}
	explicit NodeView(Mk::WindowCore* w) : window_(w) {}
	explicit NodeView(EngineCore* e) : engine_(e) {}
	explicit operator bool() const;
	NodeKind kind() const;
	NodeView parent() const;
	Mk::WindowCore* window() const;
	Mk::WindowCore* rootWindow() const;
	void visitChildren(const std::function<void(NodeView)>& visitor) const;
	const void* address() const;
private:
	wg2::Chrome* node_{};
	Mk::WindowCore* window_{};
	EngineCore* engine_{};
};
}

export namespace Mk::wg2 {

// ============ 基础布局类型 ============

struct Vec2 {
	float x = 0.0f, y = 0.0f;
	constexpr Vec2() = default;
	constexpr Vec2(float xx, float yy) : x(xx), y(yy) {}
	constexpr explicit Vec2(float v) : x(v), y(v) {}
};

constexpr Vec2 operator+(const Vec2& a, const Vec2& b) { return {a.x + b.x, a.y + b.y}; }
constexpr Vec2 operator-(const Vec2& a, const Vec2& b) { return {a.x - b.x, a.y - b.y}; }
constexpr Vec2 operator*(const Vec2& a, float s) { return {a.x * s, a.y * s}; }
constexpr Vec2 operator/(const Vec2& a, float s) { return {a.x / s, a.y / s}; }
constexpr bool operator==(const Vec2& a, const Vec2& b) { return a.x == b.x && a.y == b.y; }

struct Vec4 {
	float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
	constexpr Vec4() = default;
	constexpr Vec4(float xx, float yy, float zz, float ww) : x(xx), y(yy), z(zz), w(ww) {}
	constexpr explicit Vec4(float v) : x(v), y(v), z(v), w(v) {}
	constexpr bool operator==(const Vec4&) const = default;
};

using Color32 = std::uint32_t;   // 0xAABBGGRR（与图形 API 的打包顺序一致）
using Glyph = std::uint16_t;     // 字符集范围表里的码点（BMP）

struct Size {
	constexpr bool operator==(const Size&) const = default;
	float w = 0.0f, h = 0.0f;
};

struct Rect {
	float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
	Rect() = default;
	Rect(float xx, float yy, float ww, float hh) : x(xx), y(yy), w(ww), h(hh) {}
};

// ============ 资源句柄（不透明，后端解析） ============

struct FontHandle {
	void* native = nullptr;
	constexpr FontHandle() = default;
	constexpr explicit FontHandle(void* p) : native(p) {}
	explicit constexpr operator bool() const { return native != nullptr; }
	constexpr bool operator==(const FontHandle&) const = default;
};

struct TextureHandle {
	std::uintptr_t id = 0;
	constexpr TextureHandle() = default;
	constexpr explicit TextureHandle(std::uintptr_t v) : id(v) {}
	explicit constexpr operator bool() const { return id != 0; }
	constexpr bool operator==(const TextureHandle&) const = default;
};

// 原生窗口/上下文句柄：只在实现单元与测试适配层之间传递，公开 API 不使用
using NativeWindowHandle = void*;
using NativeContextHandle = void*;

// ============ 值枚举 ============

enum class Cursor { Arrow, TextInput, Hand, ResizeEW, ResizeNS, ResizeAll, NotAllowed };

enum class Key : std::int32_t {
	A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
	Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9,
	Enter, Escape, Space, Tab, Backspace, Delete, Insert, Home, End,
	PageUp, PageDown, Left, Right, Up, Down,
	F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
	Unknown
};

enum class Cond { Always, Appearing };
enum class Modifier { Ctrl, Shift, Alt, Super };
enum class Dir { Left, Right, Up, Down };
enum class SortDirection { None, Ascending, Descending };
enum class MouseButton : int { Left = 0, Right = 1, Middle = 2, Extra1 = 3, Extra2 = 4 };

// 标量控件支持的数据类型
enum class ScalarDataType {
	S8, U8, S16, U16, S32, U32, S64, U64, Float, Double
};

// 主题色槽（对应引擎样式表里的颜色索引）
enum class ColorSlot : int {
	Text, TextDisabled, WindowBg, ChildBg, PopupBg, Border, BorderShadow,
	FrameBg, FrameBgHovered, FrameBgActive,
	TitleBg, TitleBgActive, TitleBgCollapsed, MenuBarBg,
	ScrollbarBg, ScrollbarGrab, ScrollbarGrabHovered, ScrollbarGrabActive,
	CheckMark, SliderGrab, SliderGrabActive,
	Button, ButtonHovered, ButtonActive,
	Header, HeaderHovered, HeaderActive,
	Separator, SeparatorHovered, SeparatorActive,
	ResizeGrip, ResizeGripHovered, ResizeGripActive,
	Tab, TabHovered, TabActive, TabUnfocused, TabUnfocusedActive,
	PlotLines, PlotHistogram,
	TableHeaderBg, TableBorderStrong, TableBorderLight,
	TextSelectedBg, TextLink, DragDropTarget, NavCursor, ModalWindowDimBg
};

// 样式变量（压栈/弹栈）：区分标量组与向量组
enum class StyleVar { WindowPadding, FramePadding, ItemSpacing, ChildRounding, FrameRounding,
	PopupRounding, TabRounding, GrabRounding, ChildBorderSize, FrameBorderSize };

// ============ 标志位（框架自有取值，后端显式映射到原生枚举） ============

using WindowFlags = std::uint32_t;
using ChildFlags = std::uint32_t;
using TabBarFlags = std::uint32_t;
using TabItemFlags = std::uint32_t;
using TableFlags = std::uint32_t;
using TableColumnFlags = std::uint32_t;
using TreeNodeFlags = std::uint32_t;
using SelectableFlags = std::uint32_t;
using ComboFlags = std::uint32_t;
using PopupFlags = std::uint32_t;
using ColorEditFlags = std::uint32_t;
using InputTextFlags = std::uint32_t;
using SliderFlags = std::uint32_t;
using DragDropFlags = std::uint32_t;
using MultiSelectFlags = std::uint32_t;
using HoveredFlags = std::uint32_t;
using ButtonFlags = std::uint32_t;

namespace winflags {
inline constexpr WindowFlags None = 0;
inline constexpr WindowFlags NoTitleBar = 1u << 0;
inline constexpr WindowFlags NoResize = 1u << 1;
inline constexpr WindowFlags NoMove = 1u << 2;
inline constexpr WindowFlags NoCollapse = 1u << 3;
inline constexpr WindowFlags NoBringToFrontOnFocus = 1u << 4;
inline constexpr WindowFlags NoScrollbar = 1u << 5;
inline constexpr WindowFlags NoScrollWithMouse = 1u << 6;
inline constexpr WindowFlags NoNavFocus = 1u << 7;
inline constexpr WindowFlags NoBackground = 1u << 8;
inline constexpr WindowFlags NoSavedSettings = 1u << 9;
inline constexpr WindowFlags AlwaysAutoResize = 1u << 10;
inline constexpr WindowFlags AlwaysVerticalScrollbar = 1u << 11;
inline constexpr WindowFlags HorizontalScrollbar = 1u << 12;
inline constexpr WindowFlags MenuBar = 1u << 13;
} // namespace winflags

namespace childflags {
inline constexpr ChildFlags None = 0;
inline constexpr ChildFlags Borders = 1u << 0;
inline constexpr ChildFlags AlwaysUseWindowPadding = 1u << 1;
} // namespace childflags

namespace tabbarflags {
inline constexpr TabBarFlags None = 0;
inline constexpr TabBarFlags Reorderable = 1u << 0;
inline constexpr TabBarFlags FittingPolicyScroll = 1u << 1;
} // namespace tabbarflags

namespace tabitemflags {
inline constexpr TabItemFlags None = 0;
inline constexpr TabItemFlags NoReorder = 1u << 0;
inline constexpr TabItemFlags SetSelected = 1u << 1;
inline constexpr TabItemFlags Trailing = 1u << 2;
inline constexpr TabItemFlags UnsavedDocument = 1u << 3;
} // namespace tabitemflags

namespace tableflags {
inline constexpr TableFlags None = 0;
inline constexpr TableFlags Borders = 1u << 0;
inline constexpr TableFlags BordersInnerV = 1u << 1;
inline constexpr TableFlags Hideable = 1u << 2;
inline constexpr TableFlags Reorderable = 1u << 3;
inline constexpr TableFlags Resizable = 1u << 4;
inline constexpr TableFlags RowBg = 1u << 5;
inline constexpr TableFlags ScrollY = 1u << 6;
inline constexpr TableFlags Sortable = 1u << 7;
inline constexpr TableFlags SortTristate = 1u << 8;
} // namespace tableflags

namespace tablecolflags {
inline constexpr TableColumnFlags None = 0;
inline constexpr TableColumnFlags AngledHeader = 1u << 0;
inline constexpr TableColumnFlags DefaultSort = 1u << 1;
inline constexpr TableColumnFlags WidthFixed = 1u << 2;
inline constexpr TableColumnFlags WidthStretch = 1u << 3;
} // namespace tablecolflags

namespace treeflags {
inline constexpr TreeNodeFlags None = 0;
inline constexpr TreeNodeFlags DefaultOpen = 1u << 0;
inline constexpr TreeNodeFlags Framed = 1u << 1;
inline constexpr TreeNodeFlags SpanAvailWidth = 1u << 2;
} // namespace treeflags

namespace selectableflags {
inline constexpr SelectableFlags None = 0;
inline constexpr SelectableFlags AllowDoubleClick = 1u << 0;
inline constexpr SelectableFlags SpanAllColumns = 1u << 1;
} // namespace selectableflags

namespace comboflags {
inline constexpr ComboFlags None = 0;
inline constexpr ComboFlags HeightSmall = 1u << 0;
} // namespace comboflags

namespace popupflags {
inline constexpr PopupFlags None = 0;
inline constexpr PopupFlags MouseButtonLeft = 1u << 0;
inline constexpr PopupFlags MouseButtonRight = 1u << 1;
inline constexpr PopupFlags NoOpenOverItems = 1u << 2;
} // namespace popupflags

namespace coloreditflags {
inline constexpr ColorEditFlags None = 0;
inline constexpr ColorEditFlags AlphaPreviewHalf = 1u << 0;
inline constexpr ColorEditFlags DisplayRGB = 1u << 1;
} // namespace coloreditflags

namespace inputtextflags {
inline constexpr InputTextFlags None = 0;
inline constexpr InputTextFlags AllowTabInput = 1u << 0;
inline constexpr InputTextFlags CallbackCharFilter = 1u << 1;
inline constexpr InputTextFlags CallbackResize = 1u << 2;
inline constexpr InputTextFlags CharsDecimal = 1u << 3;
inline constexpr InputTextFlags CharsHexadecimal = 1u << 4;
inline constexpr InputTextFlags CharsNoBlank = 1u << 5;
} // namespace inputtextflags

namespace sliderflags {
inline constexpr SliderFlags None = 0;
inline constexpr SliderFlags AlwaysClamp = 1u << 0;
inline constexpr SliderFlags Logarithmic = 1u << 1;
} // namespace sliderflags

namespace dragdropflags {
inline constexpr DragDropFlags None = 0;
inline constexpr DragDropFlags SourceAllowNullID = 1u << 0;
} // namespace dragdropflags

namespace multiselectflags {
inline constexpr MultiSelectFlags None = 0;
inline constexpr MultiSelectFlags ClearOnClickVoid = 1u << 0;
inline constexpr MultiSelectFlags ClearOnEscape = 1u << 1;
} // namespace multiselectflags

namespace hoveredflags {
inline constexpr HoveredFlags None = 0;
inline constexpr HoveredFlags ChildWindows = 1u << 0;
} // namespace hoveredflags

namespace buttonflags {
inline constexpr ButtonFlags None = 0;
inline constexpr ButtonFlags MouseButtonLeft = 1u << 0;
} // namespace buttonflags

// ============ 编译期字符串 ID ============

template<std::size_t N>
struct FixedString {
	char data[N]{};

	constexpr FixedString() = default;
	constexpr FixedString(const char (&s)[N]) {
		for (std::size_t i = 0; i < N; ++i) data[i] = s[i];
	}

	static constexpr std::size_t size = N == 0 ? 0 : N - 1;

	constexpr bool operator==(const FixedString&) const = default;

	template<std::size_t M>
	constexpr bool operator==(const FixedString<M>& other) const {
		if constexpr (N != M) return false;
		else {
			for (std::size_t i = 0; i < N; ++i) if (data[i] != other.data[i]) return false;
			return true;
		}
	}

	constexpr char operator[](std::size_t i) const { return data[i]; }
};

template<std::size_t N>
FixedString(const char (&)[N]) -> FixedString<N>;

template<std::size_t N>
constexpr FixedString<N> Id(const char (&s)[N]) { return FixedString<N>{s}; }

template<FixedString Key>
struct IdTag {};

inline constexpr FixedString<1> kNoId{""};

template<FixedString A, FixedString B>
consteval bool fixed_equal() {
	if constexpr (A.size != B.size) return false;
	else {
		for (std::size_t i = 0; i < A.size; ++i) if (A.data[i] != B.data[i]) return false;
		return true;
	}
}

// ============ Qt 式尺寸协议 ============

struct Policy {
	enum Kind : unsigned char { Fixed, Minimum, Maximum, Preferred, Expanding, Ignored };
	Kind h = Preferred, v = Preferred;
	constexpr bool canGrow(Kind k) const { return k == Minimum || k == Preferred || k == Expanding; }
	constexpr bool canShrink(Kind k) const { return k == Maximum || k == Preferred || k == Expanding || k == Ignored; }
	constexpr bool wantsExpand(Kind k) const { return k == Expanding; }
};

struct SizeOverrides {
	bool operator==(const SizeOverrides&) const = default;
	float minW = -1.0f, minH = -1.0f;
	float maxW = -1.0f, maxH = -1.0f;
	float prefW = -1.0f, prefH = -1.0f;
	float fixedW = -1.0f, fixedH = -1.0f;

	float minWEm = -1.0f, minHEm = -1.0f;
	float maxWEm = -1.0f, maxHEm = -1.0f;
	float prefWEm = -1.0f, prefHEm = -1.0f;
	float fixedWEm = -1.0f, fixedHEm = -1.0f;
	int shrinkPriority{};   // 同一主轴上，数值大的先收缩
	bool requireFullText{}; // 诊断时检查文案是否完整
	bool warnOnCompression{}; // 只提示自然尺寸被压缩，不参与求解
};

// ============ 控件样式覆盖 ============

struct WidgetStyle {
	bool operator==(const WidgetStyle&) const = default;
	std::optional<Vec4> text;
	std::optional<Vec4> background;
	std::optional<Vec4> hovered;
	std::optional<Vec4> active;
	std::optional<Vec4> border;
	std::optional<float> rounding;
	std::optional<float> borderSize;
	std::optional<Vec2> padding;
	std::optional<Vec2> spacing;
	std::optional<FontHandle> font;

	bool empty() const {
		return !(text || background || hovered || active || border
			|| rounding || borderSize || padding || spacing || font);
	}
};

// 最近一次绘制提交的原生 item 状态
struct ItemState {
	bool hovered = false;
	bool active = false;
	bool edited = false;
	bool activated = false;
	bool deactivated = false;
	bool deactivatedAfterEdit = false;
	bool visible = false;
	bool toggledOpen = false;
	std::uint64_t id = 0;
	Rect rect{};
};

// ============ 几何 / 顶点缓存 ============

struct DrawVertex {
	Vec2 pos{};
	Vec2 uv{};
	Color32 col = 0;
};

using DrawIndex = std::uint16_t;

// 一个控件的绘制输出快照。顶点是屏幕坐标，回放时按新原点平移。
struct CachedGeometry {
	std::vector<DrawVertex> vtx;
	std::vector<DrawIndex> idx;
	TextureHandle texture{};
	NativeContextHandle context = nullptr;
	bool usesFontAtlas = false;
	std::uint64_t texStamp = 0;
	Vec2 origin{};
	Vec4 clip{};
	Vec2 size{};
	std::uint64_t sig = 0;
	std::uint64_t gen = 0;
	bool valid = false;
	// 录制期暂存（后端使用）
	int recordVtx = 0;
	int recordIdx = 0;

	void clear() {
		vtx.clear();
		idx.clear();
		valid = false;
	}
};

// ============ 控件状态槽 ============

struct HintCache {
	Size avail{-1.0f, -1.0f};
	Size size{0.0f, 0.0f};
	FontHandle font{};
	float fontPx = -1.0f;
	std::uint64_t epoch = 0, fontVersion = 0, styleVersion = 0;
	std::uint64_t version{};
	Vec2 padding{}, innerSpacing{}, spacing{}, windowPadding{};
	bool valid = false, persistent = false;
};

// 冷字段：绝大多数控件不用（样式覆盖/尺寸覆盖/谓词可见性/几何缓存）
// 只在首次取得弱引用时分配。复制控件的样式不会复制节点身份。
struct NodeLifetime {
	std::shared_ptr<char> token;
	NodeLifetime() = default;
	NodeLifetime(const NodeLifetime&) {}
	NodeLifetime& operator=(const NodeLifetime&) { token.reset(); return *this; }
};
template<class T>
class WeakNode {
	friend struct Chrome;
	std::weak_ptr<char> token_;
	T* node_{};
	WeakNode(const std::shared_ptr<char>& token, T* node) noexcept : token_(token), node_(node) {}
public:
	WeakNode() = default;
	[[nodiscard]] T* get() const noexcept { return token_.expired() ? nullptr : node_; }
};

template<class T, Dirty Impact, class Editor> class Property;

namespace detail {
// 局部试算只覆盖测量读取。真实节点的版本、显隐、焦点和尺寸均不变。
struct MeasureOverrides {
	using Length = Property<float, Dirty::MeasureLayout, void>;
	std::map<Chrome*, bool, std::less<>> visibility;
	std::map<Chrome*, SizeOverrides, std::less<>> sizes;
	std::map<Length*, float, std::less<>> lengths;
};
inline thread_local const MeasureOverrides* measuring{};
}

struct ChromeCold {
	NodeLifetime lifetime;
	mutable std::uint64_t visibilityEpoch{};
	mutable bool visibility{};
	std::function<bool()> visibleFn;
	SizeOverrides size;
	WidgetStyle style;
	CachedGeometry cache;
};

struct Chrome {
	// 仅借用已挂载对象。静态节点无需单独分配拓扑或样式数据。
	Mk::WindowCore* owner{};
	Chrome* parent{};
	Chrome* first{};
	Chrome* next{};
	const void* object{};
	Dirty dirty{};
	std::uint64_t version{};
	void invalidate(Dirty reason);
	// 同一批变更每个节点只登记一次，解绑时可直接从所属窗口摘除。
	Chrome* pendingNext{};
	Chrome** pendingLink{};
	void consumeChange() noexcept {
		if (pendingLink) {
			*pendingLink = pendingNext;
			if (pendingNext) pendingNext->pendingLink = pendingLink;
			pendingNext = nullptr;
			pendingLink = nullptr;
		}
		dirty = Dirty::None;
	}
	void releaseInput() noexcept;
	void releaseSubtree() noexcept {
		releaseInput();
		for (auto* p = first; p; p = p->next) p->releaseSubtree();
	}
	bool visible = true;
	bool enabled = true;
	bool focusRequest = false;
	bool focused = false;
	float stretch = 0.0f;
	HintCache hintCache;
	ItemState item;
	std::unique_ptr<ChromeCold> cold;

	Chrome() = default;
	Chrome(const Chrome& other)
		: visible(other.visible), enabled(other.enabled), focusRequest(other.focusRequest),
		  focused(other.focused), stretch(other.stretch), hintCache(other.hintCache),
		  item(other.item),
		  cold(other.cold ? std::make_unique<ChromeCold>(*other.cold) : nullptr) {}
	Chrome& operator=(const Chrome& other) {
		if (this != &other) {
			visible = other.visible;
			enabled = other.enabled;
			focusRequest = other.focusRequest;
			focused = other.focused;
			stretch = other.stretch;
			hintCache = other.hintCache;
			item = other.item;
			cold = other.cold ? std::make_unique<ChromeCold>(*other.cold) : nullptr;
		}
		return *this;
	}
	Chrome(Chrome&&) noexcept = default;
	Chrome& operator=(Chrome&&) noexcept = default;

	bool shown() const;
	bool hasCold() const { return cold != nullptr; }
	void invalidateWeak() noexcept {
		if (cold) cold->lifetime.token.reset();
	}
	WeakNode<void> weakAddress(void* root) {
		auto& token = ensureCold().lifetime.token;
		if (!token) token = std::make_shared<char>();
		return {token, root};
	}
	template<class T> WeakNode<T> weak(T& node) {
		auto& token = ensureCold().lifetime.token;
		if (!token) token = std::make_shared<char>();
		return {token, &node};
	}
	ChromeCold& ensureCold() {
		if (!cold) cold = std::make_unique<ChromeCold>();
		return *cold;
	}
	const SizeOverrides& sizeOrEmpty() const {
		if (auto* plan = detail::measuring) {
			auto it = plan->sizes.find(this);
			if (it != plan->sizes.end()) return it->second;
		}
		static const SizeOverrides kEmpty{};
		return cold ? cold->size : kEmpty;
	}
	const WidgetStyle& styleOrEmpty() const {
		static const WidgetStyle kEmpty{};
		return cold ? cold->style : kEmpty;
	}
};

namespace detail {
struct TreeBinding;
class DynamicIndex;

// 只有挂载事务能建立/解除属性与节点之间的链接。
class PropertyLink {
	friend struct TreeBinding;
	friend class DynamicIndex;
class DynamicIndex;
	Chrome* node_;
	explicit PropertyLink(Chrome* node) : node_(node) {}
public:
	template<class... P>
	void operator()(P&... properties) const noexcept {
		((properties.node_ = node_), ...);
	}
};

// 固定长度输入框只比较可见的 C 字符串，忽略编辑后残留的尾字节。
template<std::size_t N>
bool sameValue(const std::array<char, N>& a, const std::array<char, N>& b) {
	return std::strncmp(a.data(), b.data(), N) == 0;
}

template<class T>
bool sameValue(const T& a, const T& b) {
	if constexpr (requires { a == b; }) return a == b;
	else return false; // 不可比较的自定义绘制器
}

// 捕获闭包没有通用相等关系。空函数和同一普通函数指针可以识别。
template<class Result, class... Args>
bool sameValue(const std::function<Result(Args...)>& a, const std::function<Result(Args...)>& b) {
	if (!a || !b) return !a && !b;
	using Fn = Result(*)(Args...);
	const auto* left = a.template target<Fn>();
	const auto* right = b.template target<Fn>();
	return left && right && *left == *right;
}

template<class T>
bool sameValue(const std::vector<std::function<T>>& a, const std::vector<std::function<T>>& b) {
	return std::ranges::equal(a, b, [](const auto& l, const auto& r) { return sameValue(l, r); });
}
// 仅结构属性需要额外记录集合的修改代次，供派生索引在未挂载时也能正确更新。
template<Dirty D>
struct StructureRevision { void advance() {} };
template<>
struct StructureRevision<Dirty::Structure> {
	std::uint64_t number{};
	void advance() { ++number; }
};
} // namespace detail

// 赋值只更新目标控件，不复制节点链接。原生编辑操作仅向指定的控件实现开放。
template<class T, Dirty Impact, class Editor = void>
class Property : private detail::StructureRevision<Impact> {
	friend class detail::PropertyLink;
	friend Editor;
	T value_{};
	Chrome* node_{};
	template<class U>
	static void normalize(U&) {}
	template<std::size_t N>
	static void normalize(std::array<char, N>& value) {
		static_assert(N > 0);
		value.back() = '\0';
	}
	T& edit() noexcept { return value_; }
	void changed() { this->advance(); if (node_) node_->invalidate(Impact); }
public:
	Property() = default;
	explicit(!std::is_arithmetic_v<T>) Property(T initial) : value_(std::move(initial)) { normalize(value_); }
	Property(const char* initial) requires std::same_as<T, std::string> : value_(initial) {}
	Property(const Property& other) requires std::copy_constructible<T> : value_(other.value_) {}
	Property(Property&& other) requires std::copy_constructible<T>
		: value_(other.node_ ? other.value_ : std::move(other.value_)) {}
	Property(Property&& other) requires (!std::copy_constructible<T>)
		: value_(std::move(other.value_)) { other.changed(); }
	Property& operator=(const Property& other) requires std::copy_constructible<T> {
		if (this != &other) *this = other.value_;
		return *this;
	}
	Property& operator=(Property&& other) requires (!std::copy_constructible<T>) {
		if (this != &other) {
			*this = std::move(other.value_);
			other.changed();
		}
		return *this;
	}
	Property& operator=(T next) {
		normalize(next);
		if (!detail::sameValue(value_, next)) {
			value_ = std::move(next);
			changed();
		}
		return *this;
	}
	Property& operator=(const char* text) requires std::same_as<T, std::string> {
		if (value_ != text) { value_ = text; changed(); }
		return *this;
	}
	std::uint64_t revision() const requires (Impact == Dirty::Structure) { return this->number; }
	const T& get() const noexcept {
		if constexpr (std::is_same_v<Property, detail::MeasureOverrides::Length>) {
			if (auto* plan = detail::measuring) {
				auto it = plan->lengths.find(this);
				if (it != plan->lengths.end()) return it->second;
			}
		}
		return value_;
	}
	operator const T&() const noexcept { return get(); }
	operator std::string_view() const requires std::same_as<T, std::string> { return value_; }
	T operator->() const requires std::is_pointer_v<T> { return value_; }
	explicit operator bool() const requires (!std::is_arithmetic_v<T> && !std::is_pointer_v<T>
			&& requires(const T& v) { static_cast<bool>(v); }) {
		return static_cast<bool>(value_);
	}
	template<class... Args> requires std::invocable<const T&, Args...>
	decltype(auto) operator()(Args&&... args) const {
		return std::invoke(value_, std::forward<Args>(args)...);
	}
	template<class U> requires (std::is_arithmetic_v<T> && std::is_arithmetic_v<U>)
	bool operator==(U rhs) const { return get() == rhs; }
	bool operator==(const char* rhs) const requires std::same_as<T, std::string> { return value_ == rhs; }
	bool operator==(const T& rhs) const { return detail::sameValue(get(), rhs); }
	template<Dirty Other, class E>
	bool operator==(const Property<T, Other, E>& rhs) const { return detail::sameValue(get(), rhs.get()); }

	// 字符串与集合只提供只读视图。批量修改先复制 get()，再一次性赋回。
	auto c_str() const requires std::same_as<T, std::string> { return value_.c_str(); }
	bool empty() const requires requires(const T& v) { v.empty(); } { return value_.empty(); }
	auto size() const requires requires(const T& v) { v.size(); } { return value_.size(); }
	auto data() const requires requires(const T& v) { v.data(); } { return value_.data(); }
	auto begin() const requires requires(const T& v) { v.begin(); } { return value_.begin(); }
	auto end() const requires requires(const T& v) { v.end(); } { return value_.end(); }
	decltype(auto) operator[](std::size_t i) const requires requires(const T& v) { v[i]; } {
		return value_[i];
	}
	void clear() requires requires(T& v) { v.clear(); } {
		if (!value_.empty()) { value_.clear(); changed(); }
	}
	template<class U = T> requires requires(T& v, typename U::value_type e) { v.push_back(std::move(e)); }
	void push_back(typename U::value_type element) {
		value_.push_back(std::move(element));
		changed();
	}
};

// 构造期保存显式初值；挂载后直接访问 Chrome，与 setEnabled/setVisible 共用状态。
template<bool Chrome::*Field, Dirty Impact>
class ChromeFlag {
	Chrome* chrome_{};
	std::optional<bool> initial_;
public:
	ChromeFlag() = default;
	ChromeFlag(const ChromeFlag& other) : initial_(bool(other)) {}
	ChromeFlag& operator=(const ChromeFlag& other) { return *this = bool(other); }
	void bind(Chrome* chrome) noexcept {
		if (!chrome && chrome_) initial_ = chrome_->*Field;
		chrome_ = chrome;
		if (chrome && initial_) chrome->*Field = *initial_;
	}
	operator bool() const { return chrome_ ? chrome_->*Field : initial_.value_or(true); }
	ChromeFlag& operator=(bool value) {
		if (!chrome_) initial_ = value;
		else if (chrome_->*Field != value) {
			chrome_->*Field = value;
			if (!value) chrome_->releaseSubtree();
			chrome_->invalidate(Impact);
		}
		return *this;
	}
};
using EnabledFlag = ChromeFlag<&Chrome::enabled, Dirty::Paint>;
using VisibleFlag = ChromeFlag<&Chrome::visible, Dirty::MeasureLayout>;

// 控件只借用应用对象。
template<class... R> struct MultiResources {};
template<class T, class... R>
using ResourcePack = std::conditional_t<sizeof...(R) == 0, T, MultiResources<T, R...>>;

template<class R>
struct WidgetResource {
	using ResourceType = R;
	static_assert(std::is_object_v<R> && !std::is_pointer_v<R>,
		"MKUI resource must be an object type, not a pointer or reference");
	R* resource() const noexcept { return borrowed_; }
	void invalidate(this auto& self) {
		self.chromeSlot.chrome.invalidate(Dirty::MeasureLayout);
	}
	template<class T> requires std::convertible_to<T*, R*>
	void rebind(this auto& self, T& value) {
		if (self.borrowed_ == std::addressof(value)) return;
		self.borrowed_ = std::addressof(value);
		self.chromeSlot.chrome.invalidate(Dirty::MeasureLayout);
	}
	void detachResource() noexcept { borrowed_ = nullptr; }
private:
	R* borrowed_ = nullptr;
};

template<class... R>
struct WidgetResource<MultiResources<R...>> {
	template<class T> requires ((std::size_t(std::same_as<T, R>) + ...) == 1)
	T* resource() const noexcept { return std::get<T*>(sources_); }
	template<std::size_t Index> auto resource() const noexcept { return std::get<Index>(sources_); }
	template<class... V> requires (sizeof...(V) == sizeof...(R) && (std::convertible_to<V*, R*> && ...))
	void rebind(this auto& self, V&... values) {
		auto next = std::tuple<R*...>{std::addressof(values)...};
		if (self.sources_ == next) return;
		self.sources_ = next;
		self.invalidate();
	}
	void invalidate(this auto& self) { self.chromeSlot.chrome.invalidate(Dirty::MeasureLayout); }
	void detachResource() noexcept { sources_ = {}; }
private:
	std::tuple<R*...> sources_{};
};
template<>
struct WidgetResource<void> {};

namespace detail {
// 聚合类型必须展开为空基类列表。即使是空基类也会占用旧式 {name, ...} 的首个初值。
template<class R>
using ResourceBases = std::conditional_t<std::same_as<R, void>, std::tuple<>, std::tuple<WidgetResource<R>>>;
} // namespace detail

struct ChromeSlot {
	Chrome chrome;
};

namespace detail {
// 工厂组件占用父布局中的固定位置。构造前槽为空，完成装配后访问的始终是组件本身。
template<FixedString Key, class W>
struct ComponentStorage {
	static constexpr auto id = Key;
	std::optional<W> value;
};

template<class W>
constexpr W& widgetRef(W& widget) { return widget; }
template<FixedString Key, class W>
constexpr W& widgetRef(ComponentStorage<Key, W>& slot) { return *slot.value; }
template<FixedString Key, class W>
constexpr const W& widgetRef(const ComponentStorage<Key, W>& slot) { return *slot.value; }

// 渲染使用承载节点，业务下标取得该位置的组件实例。
template<class W>
constexpr decltype(auto) accessNode(W& storage) {
	auto& object = widgetRef(storage);
	if constexpr (requires { object.panelObject(); }) return object.panelObject();
	else return (object);
}

template<class W>
concept HasChromeSlot = requires(W& w) {
	{ w.chromeSlot } -> std::convertible_to<ChromeSlot&>;
};
} // namespace detail

template<class W>
inline Chrome& widgetChrome(W&& w) {
	using T = std::remove_cvref_t<W>;
	return detail::widgetRef(const_cast<T&>(w)).chromeSlot.chrome;
}

template<class W>
inline NodeView nodeOf(W& w) { return NodeView(&widgetChrome(w)); }

template<class W>
inline const void* parentOf(W& w) { return nodeOf(w).parent().address(); }

// 布局条目（静态求解器内部使用）
struct LayoutItem {
	bool operator==(const LayoutItem&) const = default;
	float hint = 0.0f;
	float mn = 0.0f;
	float mx = 1.0e9f;
	bool canGrow = false;
	bool canShrink = false;
	bool wantsExpand = false;
	float stretch = 0.0f;
	float cross = 0.0f;
	float crossMin = 0.0f;
	float crossMax = 1.0e9f;
	float crossFixed = -1.0f;
	bool hasFixed = false;   // 该轴显式固定尺寸覆盖
	int shrinkPriority{};
	bool hasPref = false;    // 该轴显式首选尺寸覆盖
};

// ============ 渲染深度 / 续帧请求 ============

inline thread_local int g_RenderDepth = 0;
inline thread_local int g_FrameRequests = 0;

inline void requestFrame() { ++g_FrameRequests; }

inline int consumeFrameRequests() {
	const int n = g_FrameRequests;
	g_FrameRequests = 0;
	return n;
}

// ============ 字体/缓存代数 ============

namespace detail {
std::uint64_t fontGeneration();
void bumpFontGeneration();
std::uint64_t cacheGeneration();
void bumpCacheGeneration();
void forgetGenerations();

inline thread_local std::uint64_t dynamicReads{};
inline thread_local int g_LayoutDepth = 0;
inline std::uint64_t& layoutEpoch() { static std::uint64_t epoch = 1; return epoch; }

// 测量、绘制和检查器遍历共享最外层读区。撤销链接立即生效，
// 已在调用栈上的动态控件由读区持有，最后一个读者离开时释放。
struct RenderScope {
	using Retired = std::unique_ptr<void, void(*)(void*)>;
	static inline thread_local std::uint64_t epoch{};
	static auto& retired() {
		static thread_local std::vector<Retired> items;
		return items;
	}
	RenderScope() { if (g_RenderDepth++ == 0) ++epoch; }
	~RenderScope() {
		if (--g_RenderDepth == 0 && !retired().empty()) {
			auto release = std::move(retired());
		}
	}
	template<class T>
	static void remove(std::unique_ptr<T>& slot) {
		if (!g_RenderDepth) { slot.reset(); return; }
		if (slot) {
			retired().emplace_back(slot.get(), [](void* p) { delete static_cast<T*>(p); });
			slot.release();
		}
	}
	RenderScope(const RenderScope&) = delete;
	RenderScope& operator=(const RenderScope&) = delete;
};

struct LayoutScope {
	RenderScope read;
	LayoutScope() {
		if (g_LayoutDepth++ == 0) ++layoutEpoch();
	}
	~LayoutScope() { --g_LayoutDepth; }
	LayoutScope(const LayoutScope&) = delete;
	LayoutScope& operator=(const LayoutScope&) = delete;
};

inline std::uint64_t& cacheHits() { static std::uint64_t n = 0; return n; }
inline std::uint64_t& cacheMisses() { static std::uint64_t n = 0; return n; }
inline std::uint64_t& textMeasureMisses() { static std::uint64_t n = 0; return n; }

} // namespace detail

inline bool Chrome::shown() const {
	if (auto* plan = detail::measuring) {
		auto it = plan->visibility.find(this);
		if (it != plan->visibility.end()) return it->second;
		// 已在本轮求值的可见性继续沿用快照。单独试算不写入真实节点。
		if (cold && cold->visibleFn) {
			if (detail::g_LayoutDepth && cold->visibilityEpoch == detail::layoutEpoch()) return cold->visibility;
			return cold->visibleFn();
		}
	}
	if (!cold || !cold->visibleFn) return visible;
	++detail::dynamicReads;
	if (!detail::g_LayoutDepth) return cold->visibleFn();
	if (cold->visibilityEpoch != detail::layoutEpoch()) {
		cold->visibility = cold->visibleFn();
		cold->visibilityEpoch = detail::layoutEpoch();
	}
	return cold->visibility;
}

// ============ 表格排序 / 多选 / 拖放 的公开值类型 ============

struct SortSpec {
	int columnUserId = 0;
	SortDirection direction = SortDirection::None;
};

struct SortState {
	bool dirty = false;
	std::vector<SortSpec> specs;
};

struct MultiSelectIo {
	std::int64_t rangeSrcItem = -1;
	std::int64_t navIdItem = -1;
	bool navIdSelected = false;
};

struct DragDropPayload {
	std::string_view type;
	const void* data = nullptr;
	std::size_t size = 0;
	constexpr operator bool() const { return data != nullptr; }
};

// 列表裁剪器（只提交可见行）：实现单元持有原生裁剪器
class ListClipper {
public:
	ListClipper();
	~ListClipper();
	ListClipper(const ListClipper&) = delete;
	ListClipper& operator=(const ListClipper&) = delete;

	void begin(int itemsCount, float itemHeight);
	void includeItem(int index);
	bool step();
	int displayStart() const;
	int displayEnd() const;

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

// 文本编辑回调上下文：只在本帧回调期间有效
class TextEditData {
public:
	explicit TextEditData(void* native = nullptr) : native_(native) {}
	void* native() const { return native_; }

	bool isResizeEvent() const;
	int bufferLength() const;
	char* buffer();
	int cursorPos() const;
	void setCursorPos(int pos);
	int selectionStart() const;
	int selectionEnd() const;
	void deleteChars(int pos, int bytes);
	void insertChars(int pos, std::string_view text);

private:
	void* native_ = nullptr;
};

// 选择模型：单选 / Ctrl 多选 / Shift 连选（纯逻辑，列表与表格共用）
struct SelectionModel {
	std::vector<int> items;
	int anchor = -1;
	int primary = -1;

	bool empty() const { return items.empty(); }
	std::size_t size() const { return items.size(); }
	bool contains(int i) const { return std::binary_search(items.begin(), items.end(), i); }

	void clear() {
		items.clear();
		anchor = -1;
		primary = -1;
	}
	void selectOnly(int i) {
		items.assign(1, i);
		anchor = i;
		primary = i;
	}
	void add(int i) {
		if (!contains(i)) items.insert(std::lower_bound(items.begin(), items.end(), i), i);
		primary = i;
	}
	void remove(int i) {
		auto it = std::lower_bound(items.begin(), items.end(), i);
		if (it != items.end() && *it == i) items.erase(it);
		if (primary == i) primary = items.empty() ? -1 : items.back();
	}
	void toggle(int i) {
		if (contains(i)) remove(i);
		else add(i);
		anchor = i;
	}
	void selectRange(int a, int b) {
		const int lo = std::min(a, b);
		const int hi = std::max(a, b);
		items.clear();
		for (int i = lo; i <= hi; ++i) items.push_back(i);
		primary = b;
	}
	void click(int i, bool ctrl, bool shift) {
		if (shift && anchor >= 0) {
			selectRange(anchor, i);
			return;
		}
		if (ctrl) {
			toggle(i);
			return;
		}
		selectOnly(i);
	}
};

namespace detail {
// 显示行号只在当前视图有效，内容和选区用稳定键。只有重排或换键时重建索引。
using RowKeys = Property<std::vector<int>, Dirty::Structure>;
class RowProjection {
	int count_ = -1;
	std::uint64_t keysRevision_{}, orderRevision_{}, version_{};
	std::vector<int> display_;
	std::unordered_map<int, int> positions_;
	bool ordered_{};
	// 校验失败保留上一次有效投影，绘制入口可跳过当前帧，待计数和行键同步。
	const char* update(int count, const RowKeys& keys, const RowKeys* order) {
		const auto revision = order ? order->revision() : 0;
		if (count >= 0 && count_ == count && keysRevision_ == keys.revision() &&
			orderRevision_ == revision && ordered_ == bool(order)) return nullptr;
		if (count < 0 || (!keys.empty() && keys.size() != std::size_t(count)) ||
			(order && order->size() != std::size_t(count)))
			return "MKUI: row key/order count mismatch";
		std::vector<int> display;
		std::unordered_map<int, int> positions;
		if (order || !keys.empty()) {
			display.reserve(count);
			positions.reserve(count);
			for (int i = 0; i < count; ++i) {
				const int source = order ? (*order)[i] : i;
				if (source < 0 || source >= count) return "MKUI: invalid row index";
				const int key = keys.empty() ? source : keys[source];
				if (key < 0 || !positions.emplace(key, i).second)
					return "MKUI: row keys must be unique and non-negative";
				display.push_back(key);
			}
		}
		ordered_ = bool(order);
		count_ = count;
		keysRevision_ = keys.revision();
		orderRevision_ = revision;
		display_ = std::move(display);
		positions_ = std::move(positions);
		++version_;
		return nullptr;
	}
public:
	bool sync(int count, const RowKeys& keys, const RowKeys* order = nullptr) {
		const auto before = version_;
		if (auto* error = update(count, keys, order)) throw std::invalid_argument(error);
		return before != version_;
	}
	bool ready(int count, const RowKeys& keys, const RowKeys* order = nullptr) {
		return update(count, keys, order) == nullptr;
	}
	std::uint64_t version() const { return version_; }
	int key(int row) const { return display_.empty() ? row : display_.at(row); }
	int position(int key) const {
		if (display_.empty()) return key >= 0 && key < count_ ? key : -1;
		auto at = positions_.find(key);
		return at == positions_.end() ? -1 : at->second;
	}
	void click(SelectionModel& model, int row, bool ctrl, bool shift) const {
		const int from = position(model.anchor);
		if (!shift || from < 0) return model.click(key(row), ctrl, false);
		model.items.clear();
		for (int i = std::min(row, from); i <= std::max(row, from); ++i)
			model.items.push_back(key(i));
		std::ranges::sort(model.items);
		model.primary = key(row);
	}
};
} // namespace detail

// 原生多选模型：持久选择键 + Begin/End 两端应用选择请求（实现见 src/models.cpp）
class MultiSelectModel {
public:
	MultiSelectModel();
	~MultiSelectModel();
	MultiSelectModel(const MultiSelectModel&) = delete;
	MultiSelectModel& operator=(const MultiSelectModel&) = delete;

	MultiSelectFlags flags = multiselectflags::ClearOnEscape | multiselectflags::ClearOnClickVoid;
	// 将业务行键映射到存储 ID，未指定 rowKeys 时传入源行号。
	std::function<std::int64_t(int)> storageIdFor;
	void* userData = nullptr;

	int size();
	bool empty();
	void clear();
	bool contains(int index);
	void setSelected(int index, bool selected);

	MultiSelectIo begin(int itemsCount, const detail::RowProjection* rows = nullptr);
	void item(int key) const;
	void end(const detail::RowProjection* rows = nullptr);

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

// 搜索过滤框（对应原生 filter）
class SearchFilter {
public:
	SearchFilter();
	~SearchFilter();
	SearchFilter(const SearchFilter&) = delete;
	SearchFilter& operator=(const SearchFilter&) = delete;

	bool draw(std::string_view label, float width = 0.0f);
	bool passFilter(std::string_view text) const;
	bool active() const;
	void clear();
	std::string preview() const;

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

} // namespace Mk::wg2