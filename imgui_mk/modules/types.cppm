export module mkui:types;
import std;

// Mk::wg2 —— 框架值类型层（公开接口不出现任何原生 ImGui 类型）。
//
// 本分区只包含纯数据与纯逻辑类型：几何/颜色/键位/资源句柄/标志位、
// 控件状态槽（Chrome）与几何缓存容器。所有与渲染后端相关的操作都在
// 其它分区声明、由 src/ 下的实现单元完成调用。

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
	float minW = -1.0f, minH = -1.0f;
	float maxW = -1.0f, maxH = -1.0f;
	float prefW = -1.0f, prefH = -1.0f;
	float fixedW = -1.0f, fixedH = -1.0f;

	float minWEm = -1.0f, minHEm = -1.0f;
	float maxWEm = -1.0f, maxHEm = -1.0f;
	float prefWEm = -1.0f, prefHEm = -1.0f;
	float fixedWEm = -1.0f, fixedHEm = -1.0f;
};

// ============ 控件样式覆盖 ============

struct WidgetStyle {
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
	std::uint64_t epoch = 0;
	bool valid = false;
};

// 冷字段：绝大多数控件不用（样式覆盖/尺寸覆盖/谓词可见性/父节点/几何缓存）
struct ChromeCold {
	std::function<bool()> visibleFn;
	SizeOverrides size;
	WidgetStyle style;
	const void* parent = nullptr;
	CachedGeometry cache;
};

struct Chrome {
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

	bool shown() const { return cold && cold->visibleFn ? cold->visibleFn() : visible; }
	bool hasCold() const { return cold != nullptr; }
	ChromeCold& ensureCold() {
		if (!cold) cold = std::make_unique<ChromeCold>();
		return *cold;
	}
	const SizeOverrides& sizeOrEmpty() const {
		static const SizeOverrides kEmpty{};
		return cold ? cold->size : kEmpty;
	}
	const WidgetStyle& styleOrEmpty() const {
		static const WidgetStyle kEmpty{};
		return cold ? cold->style : kEmpty;
	}
};

struct ChromeSlot {
	Chrome chrome;
};

namespace detail {
template<class W>
concept HasChromeSlot = requires(W& w) {
	{ w.chromeSlot } -> std::convertible_to<ChromeSlot&>;
};
} // namespace detail

template<class W>
inline Chrome& widgetChrome(W&& w) {
	using T = std::remove_cvref_t<W>;
	return const_cast<T&>(w).chromeSlot.chrome;
}

template<class W>
inline void setParent(W& w, const void* parent) { widgetChrome(w).ensureCold().parent = parent; }

template<class W>
inline const void* parentOf(W& w) {
	const Chrome& st = widgetChrome(w);
	return st.hasCold() ? st.cold->parent : nullptr;
}

// 布局条目（静态求解器内部使用）
struct LayoutItem {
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
inline std::uint64_t& fontGeneration() { static std::uint64_t gen = 1; return gen; }
inline void bumpFontGeneration() { ++fontGeneration(); }

inline std::uint64_t& cacheGeneration() { static std::uint64_t gen = 1; return gen; }
inline void bumpCacheGeneration() { ++cacheGeneration(); }

inline thread_local int g_LayoutDepth = 0;
inline std::uint64_t& layoutEpoch() { static std::uint64_t epoch = 1; return epoch; }

struct LayoutScope {
	LayoutScope() {
		++g_LayoutDepth;
		++layoutEpoch();
	}
	~LayoutScope() { --g_LayoutDepth; }
	LayoutScope(const LayoutScope&) = delete;
	LayoutScope& operator=(const LayoutScope&) = delete;
};

inline std::uint64_t& cacheHits() { static std::uint64_t n = 0; return n; }
inline std::uint64_t& cacheMisses() { static std::uint64_t n = 0; return n; }
inline std::uint64_t& textMeasureMisses() { static std::uint64_t n = 0; return n; }

struct RenderScope {
	RenderScope() { ++g_RenderDepth; }
	~RenderScope() { --g_RenderDepth; }
	RenderScope(const RenderScope&) = delete;
	RenderScope& operator=(const RenderScope&) = delete;
};
} // namespace detail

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

// 原生多选模型：持久选择键 + Begin/End 两端应用选择请求（实现见 src/models.cpp）
class MultiSelectModel {
public:
	MultiSelectModel();
	~MultiSelectModel();
	MultiSelectModel(const MultiSelectModel&) = delete;
	MultiSelectModel& operator=(const MultiSelectModel&) = delete;

	MultiSelectFlags flags = multiselectflags::ClearOnEscape | multiselectflags::ClearOnClickVoid;
	// 排序视图可覆盖：显示行索引 → 持久选择键（默认恒等）
	std::function<std::int64_t(int)> storageIdFor;
	void* userData = nullptr;

	int size();
	bool empty();
	void clear();
	bool contains(int index);
	void setSelected(int index, bool selected);

	MultiSelectIo begin(int itemsCount);
	void item(int index) const;
	void end();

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