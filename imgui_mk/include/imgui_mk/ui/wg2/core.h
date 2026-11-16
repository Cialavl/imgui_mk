#pragma once
#include <imgui.h>
#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <unordered_map>
#include <utility>

// Mk::wg2 —— 纯编译期静态控件体系（Node 能力按需 opt-in 到 dynamic.h）。
//
// 本文件只放与 ImGui 无关的基础类型：几何、尺寸策略、编译期字符串 ID、
// 控件状态登记表。渲染相关包装见 widget.h。

namespace Mk::wg2 {

// ============ 基础布局类型 ============

struct Size {
	float w = 0.0f, h = 0.0f;
};

struct Rect {
	float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
	Rect() = default;
	Rect(float xx, float yy, float ww, float hh) : x(xx), y(yy), w(ww), h(hh) {}
};

// ============ Qt 式尺寸协议 ============

struct Policy {
	enum Kind : unsigned char { Fixed, Minimum, Maximum, Preferred, Expanding, Ignored };
	Kind h = Preferred, v = Preferred;
	constexpr bool canGrow(Kind k) const { return k == Minimum || k == Preferred || k == Expanding; }
	constexpr bool canShrink(Kind k) const { return k == Maximum || k == Preferred || k == Expanding || k == Ignored; }
	constexpr bool wantsExpand(Kind k) const { return k == Expanding; }
};

// 显式尺寸覆盖（优先于控件 hint/policy）：负值 = 未设置
struct SizeOverrides {
	float minW = -1.0f, minH = -1.0f;
	float maxW = -1.0f, maxH = -1.0f;
	float prefW = -1.0f, prefH = -1.0f;
	float fixedW = -1.0f, fixedH = -1.0f;

	// em 版：> 0 时按当前字号换算（字体缩放后宽度自动跟随，不需要每帧同步数值）
	float minWEm = -1.0f, minHEm = -1.0f;
	float maxWEm = -1.0f, maxHEm = -1.0f;
	float prefWEm = -1.0f, prefHEm = -1.0f;
	float fixedWEm = -1.0f, fixedHEm = -1.0f;
};

// ============ 编译期字符串 ID ============
// 用法：
//   using namespace Mk::wg2;
//   Button<Id("save")> b;
//   panel.at<Id("toolbar"), Id("save")>();
//
// 支持 UDL 的编译器也可写成 "save"_id；MSVC 请使用 Id("save")。

template<std::size_t N>
struct FixedString {
	char data[N]{};   // 含结尾 '\0'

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
			for (std::size_t i = 0; i < N; ++i) {
				if (data[i] != other.data[i]) return false;
			}
			return true;
		}
	}

	constexpr char operator[](std::size_t i) const { return data[i]; }
};

template<std::size_t N>
FixedString(const char (&)[N]) -> FixedString<N>;

template<char... Cs>
consteval auto operator""_id() {
	constexpr char arr[] = {Cs..., '\0'};
	return FixedString<sizeof...(Cs) + 1>{arr};
}

// MSVC 目前不支持字符串字面量模板 UDL（"x"_id），因此提供等价函数写法：
//   Button<Id("save")>
template<std::size_t N>
constexpr FixedString<N> Id(const char (&s)[N]) {
	return FixedString<N>{s};
}

inline constexpr FixedString<1> kNoId{""};

// 不同长度 FixedString 之间的编译期比较（模板实参比较用）
template<FixedString A, FixedString B>
consteval bool fixed_equal() {
	if constexpr (A.size != B.size) return false;
	else {
		for (std::size_t i = 0; i < A.size; ++i) {
			if (A.data[i] != B.data[i]) return false;
		}
		return true;
	}
}

// —— 控件样式覆盖：只设置需要的字段，绘制时由框架压栈/弹栈 ——
//   所有控件通用（含组合控件）：颜色、圆角、边框、内边距、间距、字体。
struct WidgetStyle {
	std::optional<ImVec4> text;         // 文字色
	std::optional<ImVec4> background;   // 控件底色（按钮/输入框/表头/页签）
	std::optional<ImVec4> hovered;      // 悬停底色
	std::optional<ImVec4> active;       // 按下底色
	std::optional<ImVec4> border;       // 边框色
	std::optional<float> rounding;      // 圆角
	std::optional<float> borderSize;    // 边框粗细
	std::optional<ImVec2> padding;      // FramePadding
	std::optional<ImVec2> spacing;      // ItemSpacing
	std::optional<ImFont*> font;        // 字体（FontScope）

	bool empty() const {
		return !(text || background || hovered || active || border
			|| rounding || borderSize || padding || spacing || font);
	}
};

// 最近一次绘制提交的原生 item 状态；组合控件对应它最后提交的 item。
struct ItemState {
	bool hovered = false;
	bool active = false;
	bool edited = false;
	bool activated = false;
	bool deactivated = false;
	bool deactivatedAfterEdit = false;
	bool visible = false;
	bool toggledOpen = false;
	ImGuiID id = 0;
	Rect rect{};                 // 屏幕坐标（布局 Rect 是窗口局部坐标，不可混用）
};

// —— 控件状态：由引擎统一持有 ——
// 控件只负责 hint/policy/draw；可见性、可用性、布局权重、尺寸覆盖、样式作用域
// 都在引擎里按控件地址登记，布局与绘制统一经 widgetChrome() 取值。
// hint 度量缓存（仅 layout() 作用域内启用）：键 = avail + 字体 + 代数
struct HintCache {
	Size avail{-1.0f, -1.0f};
	Size size{0.0f, 0.0f};
	const ImFont* font = nullptr;
	float fontPx = -1.0f;
	std::uint64_t epoch = 0;
	bool valid = false;
};

// 冷字段：绝大多数控件不用（样式覆盖/尺寸覆盖/谓词可见性/父节点），按需分配，
// 避免每个控件都背 300+ 字节。热字段（visible/enabled/stretch/focus/item/hintCache）内联。
struct ChromeCold {
	std::function<bool()> visibleFn;   // 拉取式可见性：每帧求值，优先于 visible
	SizeOverrides size;                // setFixedSize / setMinSize / setPrefSize
	WidgetStyle style;                 // 每控件样式覆盖（drawWidget 压栈应用）
	const void* parent = nullptr;      // 父节点（挂载它的窗口/组件）
};

struct Chrome {
	// —— 热区：每控件每帧都会碰 ——
	bool visible = true;
	bool enabled = true;
	bool focusRequest = false;   // requestFocus 置位；drawWidget 消费（下个 item 取焦点）
	bool focused = false;        // 最近一帧是否拥有键盘焦点（hasFocus 查询）
	float stretch = 0.0f;        // 布局权重（Qt addWidget(w, stretch) 语义）
	HintCache hintCache;         // layout() 内的 hint 结果复用
	ItemState item;              // 最近一帧的原生 item 状态
	// —— 冷区：首次使用才分配 ——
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

// 控件内嵌状态槽（组合，不是继承）：控件把引擎状态作为成员持有，
// 生命周期/拷贝/移动由控件对象本身保证，地址复用、悬垂回调、全局表膨胀从结构上消失。
// 控件 struct 保持无基类；未内嵌槽位的第三方控件自动回落到全局登记表（兼容旧用法）。
struct ChromeSlot {
	Chrome chrome;
};

namespace detail {

// 控件身份 = 类型 + 地址：容器与其首个子控件地址相同（标准布局首成员规则），必须靠类型区分
struct ChromeKey {
	const void* addr;
	const std::type_info* type;
	bool operator==(const ChromeKey&) const = default;
};
struct ChromeKeyHash {
	std::size_t operator()(const ChromeKey& k) const noexcept {
		return std::hash<const void*>{}(k.addr) ^ (std::hash<const std::type_info*>{}(k.type) << 1);
	}
};

// 控件状态登记表：按（类型, 地址）索引——静态树对象地址稳定，
// 容器与其首个子控件地址相同，因此必须靠类型区分。控件应是长生命周期对象；
// 重建界面树/测试夹具用 clearChrome() 复位。
inline std::unordered_map<ChromeKey, Chrome, ChromeKeyHash>& chromeStore() {
	static std::unordered_map<ChromeKey, Chrome, ChromeKeyHash> store;
	return store;
}

// —— 查表直连缓存 ——
// 每控件每帧会被 hint/visible/draw 查询多次，unordered_map 的哈希+节点查找是主要 CPU 成本之一。
// 这里按 (地址, 类型) 做直接映射缓存（命中直接返回 Chrome*，元素引用在 unordered_map 中稳定）；
// 任何删除/搬移/清空都会推进 epoch，使旧缓存项整体失效。
struct ChromeCacheSlot {
	const void* addr = nullptr;
	const std::type_info* type = nullptr;
	Chrome* chrome = nullptr;
	std::uint64_t epoch = 0;
};
inline std::uint64_t& chromeEpoch() {
	static std::uint64_t epoch = 1;
	return epoch;
}
inline std::array<ChromeCacheSlot, 1024>& chromeCache() {
	static std::array<ChromeCacheSlot, 1024> cache{};
	return cache;
}

inline Chrome& chromeOf(const void* addr, const std::type_info* type) {
	const std::uint64_t epoch = chromeEpoch();
	const std::size_t index = (reinterpret_cast<std::uintptr_t>(addr) >> 4
		^ reinterpret_cast<std::uintptr_t>(type) >> 3) & (chromeCache().size() - 1);
	ChromeCacheSlot& slot = chromeCache()[index];
	if (slot.epoch == epoch && slot.addr == addr && slot.type == type) return *slot.chrome;

	auto& store = chromeStore();
	auto it = store.find(ChromeKey{addr, type});
	if (it == store.end()) it = store.emplace(ChromeKey{addr, type}, Chrome{}).first;
	slot = ChromeCacheSlot{addr, type, &it->second, epoch};
	return it->second;
}

// 定向删除（控件销毁/擦除状态时用）：推进 epoch 让缓存失效
inline void eraseChrome(const void* addr, const std::type_info* type) {
	chromeStore().erase(ChromeKey{addr, type});
	++chromeEpoch();
}

// —— 说明：内嵌槽位的控件不再需要 moveChrome（旧实现用于 AnyWidget 搬移时手工迁移登记项，
// 现在 Chrome 作为成员随对象一起移动/拷贝，天然正确）。
} // namespace detail

namespace detail {
// 控件是否内嵌了状态槽（有 chromeSlot 成员）；没有则回落全局登记表
template<class W>
concept HasChromeSlot = requires(W& w) {
	{ w.chromeSlot } -> std::convertible_to<ChromeSlot&>;
};
} // namespace detail

// 控件状态入口：内嵌槽直接返回成员（零查表），否则问全局登记表（兼容第三方控件）
template<class W>
inline Chrome& widgetChrome(W&& w) {
	using T = std::remove_cvref_t<W>;
	if constexpr (detail::HasChromeSlot<T>) {
		// hintOf 等 const 路径也要写缓存：控件对象本身非 const，const_cast 安全
		return const_cast<T&>(w).chromeSlot.chrome;
	}
	else {
		return detail::chromeOf(static_cast<const void*>(&w), &typeid(T));
	}
}

// 释放控件状态：只有回落全局表的控件需要显式回收；内嵌槽随对象析构
namespace detail {
template<class W>
inline void releaseChrome(W& w) {
	if constexpr (!HasChromeSlot<std::remove_cvref_t<W>>) {
		eraseChrome(static_cast<const void*>(&w), &typeid(std::remove_cvref_t<W>));
	}
}
} // namespace detail

// 清空登记表：重建界面树/测试夹具时显式重置
inline void clearChrome() {
	detail::chromeStore().clear();
	++detail::chromeEpoch();
}

// 定向回收单个控件的登记：控件销毁时用
template<class W>
inline void clearChromeFor(W& w) {
	detail::eraseChrome(static_cast<const void*>(&w), &typeid(std::remove_cvref_t<W>));
}

// 登记条目数（诊断/测试用）
inline std::size_t chromeCount() { return detail::chromeStore().size(); }

// 父节点（Qt 式控件树）：挂载时登记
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
	float cross = 0.0f;           // 交叉轴 hint（参与容器自身尺寸）
	float crossMin = 0.0f;        // 交叉轴 min/max 覆盖：未设置时 = 铺满容器交叉轴
	float crossMax = 1.0e9f;
	float crossFixed = -1.0f;     // >= 0：交叉轴固定尺寸（setFixedSize 的另一轴）
};

// ============ 渲染深度：动态容器渲染期增删保护 ============

inline thread_local int g_RenderDepth = 0;

namespace detail {
// 渲染期作用域：异常/提前返回时也能正确回退深度。
// 动态容器在渲染期删除条目时把对象移入 retired_ 延迟释放，帧末（depth 归 0）再销毁，
// 避免正在绘制的控件被析构后 drawWidget 继续写它的 Chrome（UAF）。
struct RenderScope {
	RenderScope() { ++g_RenderDepth; }
	~RenderScope() { --g_RenderDepth; }
	RenderScope(const RenderScope&) = delete;
	RenderScope& operator=(const RenderScope&) = delete;
};

// —— 布局作用域与度量缓存代数 ——
// 只有 layout() 内的 hint 会被缓存（一次 layout 里同一子树的重复测量直接复用）；
// 外部直接调用 .hint() 不进入缓存，保持原有语义。任何进入 layout 都推进代数，
// 使「组件在 draw 里改文本/尺寸后再 layout 自己」这类模式重新测量，不会读到旧值。
inline thread_local int g_LayoutDepth = 0;
inline std::uint64_t& layoutEpoch() {
	static std::uint64_t epoch = 1;
	return epoch;
}
struct LayoutScope {
	LayoutScope() {
		++g_LayoutDepth;
		++layoutEpoch();
	}
	~LayoutScope() { --g_LayoutDepth; }
	LayoutScope(const LayoutScope&) = delete;
	LayoutScope& operator=(const LayoutScope&) = delete;
};
} // namespace detail

// 度量入口：把"量字/取尺寸"的 ImGui 调用收成一处，控件与应用都不直接碰 ImGui 度量
namespace metrics {
inline float fontSize() { return ImGui::GetFontSize(); }
inline float lineHeight() { return ImGui::GetTextLineHeightWithSpacing(); }
inline float frameHeight() { return ImGui::GetFrameHeight(); }
inline ImVec2 itemSpacing() { return ImGui::GetStyle().ItemSpacing; }
inline ImVec2 windowPadding() { return ImGui::GetStyle().WindowPadding; }
inline ImVec2 textSize(const char* t, float wrapWidth = -1.0f) {
	return ImGui::CalcTextSize(t, nullptr, true, wrapWidth);
}
inline unsigned int frameCount() { return ImGui::GetFrameCount(); }
inline ImVec2 cursorPos() { return ImGui::GetCursorPos(); }
inline ImVec2 availRegion() { return ImGui::GetContentRegionAvail(); }

} // namespace metrics

// —— 矩形坐标约定 ——
// 容器传给子控件的 Rect 一律是**当前窗口局部坐标**（与 ImGui::SetCursorPos 同一空间）。
// 需要屏幕坐标（DrawList/PushClipRect/item rect）时，先按 Rect 定位光标再取 GetCursorScreenPos()，
// 或显式用 toScreenRect()。ItemState.rect 是屏幕坐标：两者不可直接比较。
inline ImVec2 toWindowLocal(const ImVec2& screenPos) {
	const ImVec2 origin = ImGui::GetWindowPos();
	return ImVec2(screenPos.x - origin.x, screenPos.y - origin.y);
}
inline void placeCursorWindow(const Rect& r) { ImGui::SetCursorPos(ImVec2(r.x, r.y)); }
// r 是屏幕坐标（不是布局 Rect 的局部约定），仅用于显式屏幕定位
inline void placeCursorScreen(const Rect& r) { ImGui::SetCursorScreenPos(ImVec2(r.x, r.y)); }
// 控件内子区域（BeginChild）的当前矩形：窗口局部坐标 + 可用区
inline Rect contentRect(void) {
	const ImVec2 p = ImGui::GetCursorPos();
	const ImVec2 av = ImGui::GetContentRegionAvail();
	return Rect{p.x, p.y, av.x > 0.0f ? av.x : 0.0f, av.y > 0.0f ? av.y : 0.0f};
}

// 字体作用域：构造 PushFont、析构 PopFont（命令式绘制区切字体的唯一入口）
struct FontScope {
	bool pushed = false;
	explicit FontScope(ImFont* f) { if (f) { ImGui::PushFont(f); pushed = true; } }
	~FontScope() { if (pushed) ImGui::PopFont(); }
	FontScope(const FontScope&) = delete;
	FontScope& operator=(const FontScope&) = delete;
};

// 剪贴板
inline void setClipboard(const std::string& text) { ImGui::SetClipboardText(text.c_str()); }

// ============ 鼠标指针形状 ============
enum class Cursor { Arrow, TextInput, Hand, ResizeEW, ResizeNS, ResizeAll, NotAllowed };

constexpr ImGuiMouseCursor toImGuiCursor(Cursor c) {
	switch (c) {
	case Cursor::TextInput: return ImGuiMouseCursor_TextInput;
	case Cursor::Hand: return ImGuiMouseCursor_Hand;
	case Cursor::ResizeEW: return ImGuiMouseCursor_ResizeEW;
	case Cursor::ResizeNS: return ImGuiMouseCursor_ResizeNS;
	case Cursor::ResizeAll: return ImGuiMouseCursor_ResizeAll;
	case Cursor::NotAllowed: return ImGuiMouseCursor_NotAllowed;
	case Cursor::Arrow:
	default: return ImGuiMouseCursor_Arrow;
	}
}

inline void setCursor(Cursor c) { ImGui::SetMouseCursor(toImGuiCursor(c)); }
inline void cursorOnHover(Cursor c) { if (ImGui::IsItemHovered()) setCursor(c); }

} // namespace Mk::wg2
