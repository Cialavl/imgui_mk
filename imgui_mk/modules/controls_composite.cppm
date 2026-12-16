export module mkui:controls_composite;
import std;
import :types;
import :backend;
import :widget;
import :layout;
import :controls_input;
import :controls_container;

// Mk::wg2 复合控件补充：Tree / Menu / Popup / Table，
// 数据视图（虚拟列表 / 数据表格）与颜色控件。
//
// 所有绘制与交互都经 backend 执行；本分区的公开签名不出现任何原生后端类型。
// backend 尚未覆盖的少数原生操作（三通道颜色编辑、带参考色的取色器、带窗口标志的
// 弹窗、表格最小行高、排序脏标记清除）在 detail 中声明，由
// src/controls_composite_local.cpp 实现。

export namespace Mk::wg2 {

namespace detail {

// ============ 编译期子控件查找（复合容器用） ============
// 对应旧头文件里 widget.h 的 childIdMatches / childIndexById；本分区复用同一语义，
// 用独立名字避免与容器分区里的同名辅助冲突。

// 控件是否声明了与 Key 相同的编译期 id
template<class W, FixedString Key>
consteval bool compositeChildIdMatches() {
	if constexpr (requires { W::id; }) {
		return fixed_equal<W::id, Key>();
	}
	else {
		return false;
	}
}

// 在 Children... 里按编译期 id 找唯一子控件下标；找不到或重复时编译期报错
template<FixedString Key, class... Cs>
consteval std::size_t compositeChildIndexById() {
	constexpr std::size_t n = sizeof...(Cs);
	constexpr auto idx = [] {
		constexpr std::array<std::size_t, n> matches = {compositeChildIdMatches<Cs, Key>() ? 1u : 0u ...};
		std::size_t found = n;
		std::size_t count = 0;
		for (std::size_t i = 0; i < n; ++i) {
			if (matches[i]) {
				if (found == n) found = i;
				++count;
			}
		}
		return std::pair{found, count};
	}();
	static_assert(idx.second == 1, "wg2: static child id not found, or duplicate id");
	return idx.first;
}

// 数字感知比较："file2" < "file10"，"2" < "10"；其余按字节序
inline bool cellLess(const std::string& a, const std::string& b) {
	std::size_t i = 0;
	std::size_t j = 0;
	while (i < a.size() && j < b.size()) {
		const unsigned char ca = static_cast<unsigned char>(a[i]);
		const unsigned char cb = static_cast<unsigned char>(b[j]);
		if (std::isdigit(ca) && std::isdigit(cb)) {
			std::size_t ia = i;
			std::size_t jb = j;
			while (ia < a.size() && std::isdigit(static_cast<unsigned char>(a[ia]))) ++ia;
			while (jb < b.size() && std::isdigit(static_cast<unsigned char>(b[jb]))) ++jb;
			// 去前导零后按数值比较
			std::size_t za = i;
			std::size_t zb = j;
			while (za + 1 < ia && a[za] == '0') ++za;
			while (zb + 1 < jb && b[zb] == '0') ++zb;
			const std::size_t la = ia - za;
			const std::size_t lb = jb - zb;
			if (la != lb) return la < lb;
			const int c = a.compare(za, la, b, zb, lb);
			if (c != 0) return c < 0;
			i = ia;
			j = jb;
			continue;
		}
		if (ca != cb) return ca < cb;
		++i;
		++j;
	}
	return (a.size() - i) < (b.size() - j);
}

// ============ 原生操作补充（实现：src/controls_composite_local.cpp） ============
// backend 只提供四通道颜色编辑；三通道版本与带参考色的取色器仍需要原生入口。
bool colorEdit3Native(std::string_view label, float* color, ColorEditFlags flags);
bool colorPicker3Native(std::string_view label, float* color, ColorEditFlags flags);
bool colorPicker4Native(std::string_view label, float* color, ColorEditFlags flags, const float* refColor);
// 表格：最小行高（backend::TableNextRow 无该参数）与「已消费排序」脏标记清除
void tableNextRowNative(float minRowHeight);
void clearTableSortDirtyNative();
// 弹窗：backend::BeginPopup* 的参数是「打开标志」，弹窗窗口标志（winflags）需要单独入口
bool beginPopupWindowFlagsNative(std::string_view id, WindowFlags flags);
bool beginPopupModalWindowFlagsNative(std::string_view id, bool* open, WindowFlags flags);

} // namespace detail

// ============ Tree（可折叠节点） ============

template<FixedString Id, class R, class Bases, class... Children>
struct BasicTreeStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicTreeStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	void bindProperties(detail::PropertyLink link) { link(title, defaultOpen, flags, lastOpen); }
	Property<std::string, Dirty::Measure> title;
	Property<bool, Dirty::MeasureLayout> defaultOpen{false};
	Property<TreeNodeFlags, Dirty::Measure> flags{0};
	// 上一帧是否展开：hint 据此感知开合（首帧取 defaultOpen，保证 hint/draw 顺序确定）
	Property<bool, Dirty::MeasureLayout> lastOpen{defaultOpen.get()};

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
		float h = backend::GetFrameHeight() + backend::Style().itemSpacing.y;
		float w = backend::CalcTextSize(title).x;
		if (lastOpen) {   // 收起时只占表头一行，不按内容占满
			std::apply([&](const auto&... c) {
				auto one = [&](const auto& child) {
					if (!widgetChrome(child).shown()) return;
					const Size s = hintOf(child, {avail.w, std::max(0.f, avail.h - h)});
					h += s.h;
					w = std::max(w, s.w);
				};
				(one(c), ...);
			}, children);
		}
		return Size{std::max(avail.w, w), h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const TreeNodeFlags effective = flags | (defaultOpen ? treeflags::DefaultOpen : treeflags::None);
		const std::string_view label = title.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(title);
		lastOpen = backend::TreeNodeEx(label, effective);
		if (!lastOpen) return;

		float y = r.y + backend::GetFrameHeight() + backend::Style().itemSpacing.y;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (!widgetChrome(child).shown()) return;
				const Size s = hintOf(child, Size{r.w, std::max(0.f, r.h - (y - r.y))});
				drawWidget(child, Rect{r.x, y, s.w, s.h});
				y += s.h;
			};
			(one(c), ...);
		}, children);
		backend::TreePop();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::compositeChildIndexById<Key, Children...>(); }

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R, class... Children>
using BasicTree = BasicTreeStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using Tree = BasicTree<Id, void, Children...>;

// ============ MenuItem / Menu ============

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct MenuItem;

template<FixedString Id, class R, class... Bases>
struct MenuItem<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(name, shortcut, selected, selectedFn); }
	Property<std::string, Dirty::Measure> name;
	Property<std::string, Dirty::Measure> shortcut;
	Property<bool, Dirty::Paint> selected{false};
	Property<std::function<bool()>, Dirty::Paint> selectedFn;   // 拉取式勾选态（如"当前主题"菜单项）

	bool selectedNow() const { return selectedFn ? selectedFn() : selected.get(); }
	std::function<void()> onClick;

	template<class F>
	void setOnClick(F&& cb) { onClick = std::forward<F>(cb); }

	Size hint(const Size&) const {
		return Size{backend::CalcTextSize(name).x + 40.0f, backend::GetFrameHeight()};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (backend::MenuItem(name, shortcut, selectedNow(), true) && onClick) {
			onClick();
		}
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R, class Bases, class... Children>
struct BasicMenuStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicMenuStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	void bindProperties(detail::PropertyLink link) { link(name); }
	Property<std::string, Dirty::Measure> name;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).shown()) return;
				const Size s = hintOf(child, avail);
				w = std::max(w, s.w);
				h += s.h;
			};
			(one(c), ...);
		}, children);
		return Size{w, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!backend::BeginMenu(name)) return;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (widgetChrome(child).shown()) drawFlow(child);   // 弹菜单内流式排布（含内边距）
			};
			(one(c), ...);
		}, children);
		backend::EndMenu();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::compositeChildIndexById<Key, Children...>(); }

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R, class... Children>
using BasicMenu = BasicMenuStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using Menu = BasicMenu<Id, void, Children...>;

template<FixedString Id, class R, class Bases, class... Children>
struct BasicMenuBarStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicMenuBarStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr bool independentSurface = true;
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	Size hint(const Size&) const {
		return Size{0.0f, backend::GetFrameHeight() + 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!backend::BeginMainMenuBar()) return;   // 浮顶独立菜单栏（宿主窗口无需 MenuBar 标志）
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (widgetChrome(child).shown()) drawFlow(child);   // 流式排布：菜单从左到右跟随光标
			};
			(one(c), ...);
		}, children);
		backend::EndMainMenuBar();
		// 主菜单栏是浮顶独立窗口：宿主光标下移，防重叠
		backend::SetCursorPosY(backend::GetCursorPos().y + backend::GetFrameHeight());
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::compositeChildIndexById<Key, Children...>(); }

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R, class... Children>
using BasicMenuBar = BasicMenuBarStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using MenuBar = BasicMenuBar<Id, void, Children...>;

// ============ Popup / PopupModal ============

template<FixedString Id, class R, class Bases, class... Children>
struct BasicPopupStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicPopupStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr bool independentSurface = true;
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	void bindProperties(detail::PropertyLink link) { link(open, alive, flags, openFlags, idname, lastOpen); }
	Property<bool, Dirty::Paint> open{false};   // 置 true 请求打开；绘制时消费并清回 false
	Property<bool, Dirty::Paint> alive{false};   // 上一帧弹窗是否仍打开（shouldRender 用，免查 ID 栈）
	Property<WindowFlags, Dirty::Paint> flags{0};   // 弹窗窗口标志（winflags::X）
	Property<PopupFlags, Dirty::Paint> openFlags{0};   // 打开标志（popupflags::X，交给 OpenPopup）
	Property<std::string, Dirty::Paint> idname;
	// 上一帧弹窗是否可见：关闭时不占布局（弹窗本身是浮层，hint 关闭时返回 0）
	Property<bool, Dirty::MeasureLayout> lastOpen{false};

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
		if (!lastOpen) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).shown()) return;
				const Size s = hintOf(child, avail);
				w = std::max(w, s.w);
				h += s.h;
			};
			(one(c), ...);
		}, children);
		return Size{w, h};
	}

	Policy policy() const { return Policy{}; }

	// 打开或已打开时才需要提交（关闭状态不空转）
	bool shouldRender() const { return open || alive; }

	void draw(const Rect&) {
		const std::string_view pid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		if (open) {
			backend::OpenPopup(pid, openFlags);
			open = false;
		}
		if (!detail::beginPopupWindowFlagsNative(pid, flags)) {
			alive = false;
			lastOpen = false;
			return;
		}
		alive = true;
		lastOpen = true;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (widgetChrome(child).shown()) drawFlow(child);   // 弹窗内流式排布（含内边距）
			};
			(one(c), ...);
		}, children);
		backend::EndPopup();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::compositeChildIndexById<Key, Children...>(); }

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R, class... Children>
using BasicPopup = BasicPopupStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using Popup = BasicPopup<Id, void, Children...>;

template<FixedString Id, class R, class Bases, class... Children>
struct BasicPopupModalStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicPopupModalStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr bool independentSurface = true;
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	void bindProperties(detail::PropertyLink link) {
		link(open, alive, flags, openFlags, windowOpen, idname, lastOpen);
	}
	Property<bool, Dirty::Paint> open{false};   // 置 true 请求打开；绘制时消费并清回 false
	Property<bool, Dirty::Paint> alive{false};   // 上一帧弹窗是否仍打开
	Property<WindowFlags, Dirty::Paint> flags{0};   // 弹窗窗口标志（winflags::X）
	Property<PopupFlags, Dirty::Paint> openFlags{0};   // 打开标志（popupflags::X，交给 OpenPopup）
	Property<bool*, Dirty::Paint> windowOpen{nullptr};   // 非空时显示原生关闭按钮并回写状态
	Property<std::string, Dirty::Paint> idname;
	// 上一帧弹窗是否可见：关闭时不占布局
	Property<bool, Dirty::MeasureLayout> lastOpen{false};

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
		if (!lastOpen) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).shown()) return;
				const Size s = hintOf(child, avail);
				w = std::max(w, s.w);
				h += s.h;
			};
			(one(c), ...);
		}, children);
		return Size{w, h};
	}

	Policy policy() const { return Policy{}; }

	bool shouldRender() const { return open || alive; }

	void draw(const Rect&) {
		const std::string_view pid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		if (open) {
			backend::OpenPopup(pid, openFlags);
			open = false;
		}
		if (!detail::beginPopupModalWindowFlagsNative(pid, windowOpen, flags)) {
			alive = false;
			lastOpen = false;
			return;
		}
		alive = true;
		lastOpen = true;
		// ESC 是模态弹窗的通用关闭键：框架统一处理
		if (backend::IsKeyPressed(Key::Escape)) backend::CloseCurrentPopup();
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (widgetChrome(child).shown()) drawFlow(child);   // 模态弹窗内流式排布（含内边距）
			};
			(one(c), ...);
		}, children);
		backend::EndPopup();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::compositeChildIndexById<Key, Children...>(); }

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R, class... Children>
using BasicPopupModal = BasicPopupModalStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using PopupModal = BasicPopupModal<Id, void, Children...>;

// ============ 表格 ============

namespace detail {
inline float tableLineHeight(int lines = 1) {
	return backend::GetTextLineHeight() * float(lines) + 2 * backend::Style().cellPadding.y;
}

inline Size tableHint(Size avail, Vec2 outer, TableFlags flags, int count, float rowHeight, bool headers) {
	const float content = std::max(0, count) * rowHeight + (headers ? tableLineHeight() : 0.f);
	const bool scroll = (flags & tableflags::ScrollY) != 0;
	const float height = scroll && outer.y > 0 ? outer.y : std::max(content, outer.y);
	return {outer.x > 0 ? outer.x : avail.w, height};
}

template<class F>
void visibleTableRows(int count, F&& submit) {
	if (count <= 0) return;
	ListClipper clipper;
	clipper.begin(count, -1.f);
	while (clipper.step())
		for (int row = clipper.displayStart(); row < clipper.displayEnd(); ++row) submit(row);
}
} // namespace detail

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct TextTable;

template<FixedString Id, class R, class... Bases>
struct TextTable<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) {
		link(headers, headerCount, rows, idname, flags, outerSize, showHeaders, rowMinHeight);
	}
	Property<const char* const*, Dirty::Structure> headers{nullptr};
	Property<int, Dirty::Measure> headerCount{0};
	Property<const std::vector<std::vector<std::string>>*, Dirty::Measure> rows{nullptr};
	Property<std::string, Dirty::Paint> idname;
	Property<TableFlags, Dirty::Measure> flags{tableflags::Borders};
	Property<Vec2, Dirty::Measure> outerSize{Vec2{0.0f, 0.0f}};
	Property<bool, Dirty::Measure> showHeaders{true};
	Property<float, Dirty::Measure> rowMinHeight{0.0f};

	// 借用数据原地修改且行数未变时，由业务在 UI 线程显式通知。
	void refreshRows() {
		indexed_ = nullptr;
		chromeSlot.chrome.invalidate(Dirty::Measure);
	}

	Size hint(const Size& avail) const {
		return detail::tableHint(avail, outerSize, flags, rows ? int(rows->size()) : 0,
			measureRow(), showHeaders);
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!headers || !rows || headerCount <= 0) return;
		const std::string_view tid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		if (!backend::BeginTable(tid, headerCount, flags, outerSize)) return;
		for (int i = 0; i < headerCount; ++i) backend::TableSetupColumn(headers[i], tablecolflags::None, 0.0f, 0);
		if (showHeaders) backend::TableHeadersRow();
		const float stride = measureRow();
		detail::visibleTableRows(int(rows->size()), [&](int index) {
			const auto& row = (*rows)[index];
			detail::tableNextRowNative(stride);
			for (int i = 0; i < headerCount; ++i) {
				backend::TableNextColumn();
				if (static_cast<int>(row.size()) > i) backend::TextUnformatted(row[static_cast<std::size_t>(i)]);
			}
		});
		backend::EndTable();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	// ListClipper 使用固定步长。换数据或列数时统计一次最大行数，不在每帧扫描行文本。
	float measureRow() const {
		const auto* data = rows.get();
		if (!data || data->empty()) { indexed_ = nullptr; return 0; }
		if (indexed_ != data || indexedCount_ != data->size() || indexedCols_ != headerCount) {
			lines_ = 1;
			for (const auto& row : *data) {
				const int count = std::min(headerCount.get(), int(row.size()));
				for (int i = 0; i < count; ++i)
					lines_ = std::max(lines_, 1 + int(std::ranges::count(row[i], '\n')));
			}
			indexed_ = data;
			indexedCount_ = data->size();
			indexedCols_ = headerCount;
		}
		return std::max(detail::tableLineHeight(lines_), rowMinHeight.get());
	}
	mutable const std::vector<std::vector<std::string>>* indexed_{};
	mutable std::size_t indexedCount_{};
	mutable int indexedCols_{}, lines_{1};
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct FnTable;

template<FixedString Id, class R, class... Bases>
struct FnTable<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) {
		link(rowKeys, headers, headerCount, rowCount, cell, cellWidget, idname, flags, outerSize, showHeaders,
			rowMinHeight);
	}
	Property<const char* const*, Dirty::Structure> headers{nullptr};
	Property<int, Dirty::Measure> headerCount{0};
	Property<int, Dirty::Measure> rowCount{0};
	detail::RowKeys rowKeys;
	Property<std::function<std::string(int, int)>, Dirty::Paint> cell;
	Property<std::function<void(int, int)>, Dirty::Paint> cellWidget;
	Property<std::string, Dirty::Paint> idname;
	Property<TableFlags, Dirty::Measure> flags{tableflags::Borders};
	Property<Vec2, Dirty::Measure> outerSize{Vec2{0.0f, 0.0f}};
	Property<bool, Dirty::Measure> showHeaders{true};
	Property<float, Dirty::Measure> rowMinHeight{0.0f};

	template<class F>
	void setCell(F&& fn) { cell = std::forward<F>(fn); }
	template<class F>
	void setCellWidget(F&& fn) { cellWidget = std::forward<F>(fn); }

	Size hint(const Size& avail) const {
		return detail::tableHint(avail, outerSize, flags, rowCount,
			std::max(detail::tableLineHeight(), rowMinHeight.get()), showHeaders);
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!headers || (!cell && !cellWidget) || headerCount <= 0) return;
		const std::string_view tid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		if (!rows_.ready(rowCount, rowKeys)) return;
		if (!backend::BeginTable(tid, headerCount, flags, outerSize)) return;
		for (int i = 0; i < headerCount; ++i) backend::TableSetupColumn(headers[i], tablecolflags::None, 0.0f, 0);
		if (showHeaders) backend::TableHeadersRow();
		detail::visibleTableRows(rowCount, [&](int r) {
			detail::tableNextRowNative(rowMinHeight);
			backend::PushID(rows_.key(r));
			for (int c = 0; c < headerCount; ++c) {
				backend::TableNextColumn();
				if (cellWidget) {
					backend::PushID(c);
					cellWidget(r, c);
					backend::PopID();
				}
				else backend::TextUnformatted(cell(r, c));
			}
			backend::PopID();
		});
		backend::EndTable();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	detail::RowProjection rows_;
};

// 通用表格作用域：列定义由控件持有，行内容回调可提交任意控件。
template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct Table;

template<FixedString Id, class R, class... Bases>
struct Table<Id, R, std::tuple<Bases...>> : Bases... {
	struct Column {
		bool operator==(const Column&) const = default;
		std::string label;
		TableColumnFlags flags = 0;
		float width = 0.0f;
		std::uint64_t userId = 0;
	};

	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) {
		link(rowKeys, idname, columns, row, rowCount, flags, outerSize, freezeCols, freezeRows, showHeaders,
			angledHeaders, columnEnabled, headerRow, rowMinHeight);
	}
	Property<std::string, Dirty::Paint> idname;
	Property<std::vector<Column>, Dirty::Structure> columns;
	Property<std::function<void(int)>, Dirty::Paint> row;
	Property<int, Dirty::Measure> rowCount{0};
	detail::RowKeys rowKeys;
	Property<TableFlags, Dirty::Measure> flags{tableflags::Borders | tableflags::RowBg};
	Property<Vec2, Dirty::Measure> outerSize{Vec2{0.0f, 0.0f}};
	Property<int, Dirty::Paint> freezeCols{0};
	Property<int, Dirty::Paint> freezeRows{0};
	Property<bool, Dirty::Measure> showHeaders{true};
	Property<bool, Dirty::Paint> angledHeaders{false};   // 列需带 tablecolflags::AngledHeader
	Property<std::vector<bool>, Dirty::Structure> columnEnabled;   // 需启用 tableflags::Hideable
	Property<std::function<void()>, Dirty::Paint> headerRow;   // 自定义表头；为空时用默认/斜表头
	Property<float, Dirty::Measure> rowMinHeight{0.0f};

	Size hint(const Size& avail) const {
		return detail::tableHint(avail, outerSize, flags, rowCount,
			std::max(detail::tableLineHeight(), rowMinHeight.get()), showHeaders);
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (columns.empty() || !row) return;
		const std::string_view tid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		const int count = static_cast<int>(columns.size());
		if (!rows_.ready(rowCount, rowKeys)) return;
		if (!backend::BeginTable(tid, count, flags, outerSize)) return;
		for (const Column& column : columns) {
			backend::TableSetupColumn(column.label, column.flags, column.width, column.userId);
		}
		if (freezeCols > 0 || freezeRows > 0) backend::TableSetupScrollFreeze(freezeCols, freezeRows);
		if (columnEnabled.size() == columns.size()) {
			for (int i = 0; i < count; ++i) backend::TableSetColumnEnabled(i, columnEnabled[static_cast<std::size_t>(i)]);
		}
		if (showHeaders) {
			if (headerRow) headerRow();
			else if (angledHeaders) backend::TableAngledHeadersRow();
			else backend::TableHeadersRow();
		}
		detail::visibleTableRows(rowCount, [&](int r) {
			detail::tableNextRowNative(rowMinHeight);
			backend::PushID(rows_.key(r));
			row(r);
			backend::PopID();
		});
		backend::EndTable();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	detail::RowProjection rows_;
};

// ============ 虚拟列表 ============
// 行高是相邻行起点的距离。树状数组支持单行高度修正和按滚动偏移定位。
class RowHeights {
	std::vector<double> sums_{0};
	std::uint64_t revision_{};
	std::vector<float> heights_;
	static void validate(float h) {
		if (!std::isfinite(h) || h <= 0) throw std::invalid_argument("MKUI: invalid row height");
	}
public:
	explicit RowHeights(int count, float estimate) {
		validate(estimate);
		if (count < 0) throw std::invalid_argument("MKUI: negative row count");
		heights_.assign(count, estimate);
		sums_.resize(heights_.size() + 1);
		for (std::size_t i = 1; i < sums_.size(); ++i) sums_[i] = double(estimate) * (i & -i);
	}
	int count() const { return int(heights_.size()); }
	std::uint64_t revision() const { return revision_; }
	float height(int row) const { return heights_.at(row); }
	void set(int row, float h) {
		validate(h);
		const double delta = double(h) - std::exchange(heights_.at(row), h);
		if (!delta) return;
		++revision_;
		for (std::size_t i = std::size_t(row) + 1; i < sums_.size(); i += i & -i) sums_[i] += delta;
	}
	float offset(int row) const {
		double sum{};
		for (std::size_t i = std::clamp(row, 0, count()); i; i &= i - 1) sum += sums_[i];
		return float(sum);
	}
	int rowAt(float y) const {
		std::size_t pos{};
		double sum{};
		for (auto step = std::bit_floor(heights_.size()); step; step >>= 1) {
			const auto next = pos + step;
			if (next < sums_.size() && sum + sums_[next] <= y) {
				sum += sums_[next];
				pos = next;
			}
		}
		return int(pos);
	}
};

namespace detail {
// 保存第一可见行的业务键和行内偏移。行高变化和重新排序可以同时发生。
struct RowAnchor {
	std::uint64_t projection{};
	const RowHeights* index{};
	std::uint64_t revision{};
	int key = -1;
	float offset{}, stride{};
	float update(const RowProjection& rows, int count, float origin,
			float height, const RowHeights* heights = nullptr, bool explicitScroll = false) {
		auto top = backend::GetScrollY() - origin;
		auto start = [&](int row) { return heights ? heights->offset(row) : row * height; };
		const auto current = heights ? heights->revision() : 0;
		if (key >= 0 && !explicitScroll && (projection != rows.version() || heights != index || revision != current || stride != height)) {
			const int moved = rows.position(key);
			if (moved >= 0) {
				top += start(moved) - offset;
				backend::SetScrollY(std::max(0.f, top + origin));
			}
		}
		const int first = heights ? heights->rowAt(top) : std::max(0, int(top / height));
		*this = {rows.version(), heights, current, first < count ? rows.key(first) : -1, start(first), height};
		return top;
	}
};
} // namespace detail

// 行文本可用静态数组或 text(i) 回调；支持单选、双击激活、滚动定位。
template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct VirtualList;

template<FixedString Id, class R, class... Bases>
struct VirtualList<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) {
		link(idname, rowCount, rowKeys, heights, rowHeight, items, text, selected, selection, multiSelect,
			scrollTo, border, height);
	}
	Property<std::string, Dirty::Paint> idname;
	Property<int, Dirty::Paint> rowCount{0};
	detail::RowKeys rowKeys;
	Property<const RowHeights*, Dirty::Paint> heights{nullptr};
	Property<float, Dirty::Measure> rowHeight{0.0f};   // <=0：按字高 + 行距
	Property<const char* const*, Dirty::Paint> items{nullptr};   // 静态行文本（与 text 二选一）
	Property<std::function<std::string(int)>, Dirty::Paint> text;   // 行文本回调
	Property<int*, Dirty::Paint> selected{nullptr};   // 选中行（可空）
	Property<SelectionModel*, Dirty::Paint> selection{nullptr};   // 旧鼠标多选模型（优先于 selected）
	Property<MultiSelectModel*, Dirty::Paint> multiSelect{nullptr};   // 原生多选（最高优先级）
	std::function<void(int)> onSelect;       // 单击
	std::function<void(int)> onActivate;     // 双击
	Property<int, Dirty::Layout> scrollTo{-1};   // >=0：本帧滚动到该行（一次性）
	Property<bool, Dirty::Paint> border{true};
	Property<float, Dirty::Measure> height{0.0f};   // <=0：填满可用高度

	Size hint(const Size& avail) const {
		const float h = height > 0.0f ? height.get() : (avail.h > 0.0f ? avail.h : 240.0f);
		return Size{avail.w > 0.0f ? avail.w : 260.0f, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (!rows_.ready(rowCount, rowKeys)) return;
		const float rh = rowHeight > 0.0f ? rowHeight.get() : backend::GetTextLineHeightWithSpacing();
		const std::string_view cid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		backend::SetCursorPos(Vec2{r.x, r.y});
		const ChildFlags childFlags = border ? childflags::Borders : childflags::None;
		if (backend::BeginChild(cid, Vec2{r.w, r.h}, childFlags, winflags::AlwaysVerticalScrollbar)) {
			auto* multi = multiSelect.get();
			const int target = scrollTo;
			if (target >= 0) scrollTo = -1;
			MultiSelectIo ms{};
			if (multi) ms = multi->begin(rowCount, &rows_);
			const int count = rowCount;
			const auto* sizes = heights && heights->count() == count ? heights.get() : nullptr;
			const Vec2 origin = backend::GetCursorPos();
			const float stride = rh + backend::Style().itemSpacing.y;
			const float top = anchor_.update(rows_, count, origin.y, stride, sizes, target >= 0);
			auto submit = [&](int i, float rh) {
				const int key = rows_.key(i);
				std::string label = text ? text(i)
					: (items && i >= 0 && i < rowCount ? std::string(items[i]) : std::string());
				const bool sel = multi ? multi->contains(key)
					: (selection ? selection->contains(key) : (selected && *selected == key));
				if (multi) multi->item(key);
				backend::PushID(key);
				label += "###row";
				if (backend::Selectable(label, sel,
						selectableflags::AllowDoubleClick, Vec2{0.0f, rh})) {
					if (multi) { /* 原生 Begin/EndMultiSelect 负责写入 */ }
					else if (selection) rows_.click(*selection, i, backend::IO().keyCtrl, backend::IO().keyShift);
					else if (selected) *selected = key;
					if (onSelect) onSelect(i);
					if (backend::IsMouseDoubleClicked() && onActivate) onActivate(i);
				}
				if (i == target) backend::SetScrollHereY(0.5f);
				backend::PopID();
			};
			if (sizes) {
				const int head = sizes->rowAt(top);
				const int first = std::max(0, head - 1);
				const int last = std::min(count, sizes->rowAt(top + r.h) + 2);
				auto row = [&](int i, float offset) {
					backend::SetCursorPos({origin.x, origin.y + offset});
					submit(i, std::max(1.f, sizes->height(i) - backend::Style().itemSpacing.y));
				};
				const int anchor = multi ? int(ms.rangeSrcItem) : -1;
				const int low = std::min(anchor, target), high = std::max(anchor, target);
				if (low >= 0 && low < first) row(low, sizes->offset(low));
				if (high >= 0 && high != low && high < first) row(high, sizes->offset(high));
				float offset = sizes->offset(first);
				for (int i = first; i < last; ++i) {
					row(i, offset);
					offset += sizes->height(i);
				}
				if (low >= last && low < count) row(low, sizes->offset(low));
				if (high >= last && high != low && high < count) row(high, sizes->offset(high));
				backend::SetCursorPos({origin.x, origin.y + sizes->offset(count)});
				backend::Dummy({0, 0});
			} else {
				ListClipper clipper;
				clipper.begin(count, stride);
				if (multi && ms.rangeSrcItem != -1) clipper.includeItem(int(ms.rangeSrcItem));
				if (target >= 0 && target < count) clipper.includeItem(target);
				while (clipper.step())
					for (int i = clipper.displayStart(); i < clipper.displayEnd(); ++i) submit(i, rh);
			}
			if (multi) multi->end(&rows_);
		}
		backend::EndChild();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	detail::RowProjection rows_;
	detail::RowAnchor anchor_;
};

// ============ 数据表格 ============
// 可排序表头、可拖列宽、行选中、双击激活；行数很大也只画可见行。
template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct DataTable;

template<FixedString Id, class R, class... Bases>
struct DataTable<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) {
		link(idname, headers, rowCount, rowKeys, cell, selected, selection, multiSelect, height, rowHeight,
			extraFlags, zebra, order);
	}
	Property<std::string, Dirty::Paint> idname;
	Property<std::vector<std::string>, Dirty::Structure> headers;
	Property<int, Dirty::Measure> rowCount{0};
	detail::RowKeys rowKeys;
	Property<std::function<std::string(int row, int col)>, Dirty::Structure> cell;   // 单元格文本
	Property<int*, Dirty::Paint> selected{nullptr};   // 选中行（可空）
	Property<SelectionModel*, Dirty::Paint> selection{nullptr};   // 旧鼠标多选模型（优先于 selected）
	Property<MultiSelectModel*, Dirty::Paint> multiSelect{nullptr};   // 原生多选（最高优先级）
	std::function<void(int)> onActivate;                 // 双击
	Property<float, Dirty::Measure> height{0.0f};   // <=0：按可用高度（有上限）
	Property<float, Dirty::Measure> rowHeight{0.0f};   // <=0：按字高 + 行距
	Property<TableFlags, Dirty::Paint> extraFlags{0};
	Property<bool, Dirty::Paint> zebra{true};

	Size hint(const Size& avail) const {
		const float wanted = detail::tableLineHeight() + stride() * std::max(0, rowCount.get());
		const float h = height > 0.0f ? height.get()
			: (avail.h > 0.0f ? std::min(wanted, avail.h) : wanted);
		return Size{avail.w > 0.0f ? avail.w : 480.0f, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (headers.empty() || !cell) return;
		const bool dataChanged = count_ != rowCount.get() || keysRevision_ != rowKeys.revision()
			|| cellRevision_ != cell.revision() || headerRevision_ != headers.revision();
		if (!order.empty() && int(order.size()) != rowCount) order.clear();
		if (!project()) return;

		TableFlags flags = tableflags::Borders | tableflags::Resizable
			| tableflags::Reorderable | tableflags::Sortable | tableflags::SortTristate | tableflags::ScrollY;
		if (zebra) flags |= tableflags::RowBg;
		flags |= extraFlags;
		const std::string_view tid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		backend::SetCursorPos(Vec2{r.x, r.y});
		const int cols = static_cast<int>(headers.size());
		if (!backend::BeginTable(tid, cols, flags, Vec2{r.w, r.h})) return;

		backend::TableSetupScrollFreeze(0, 1);
		for (int c = 0; c < cols; ++c) {
			backend::TableSetupColumn(headers[static_cast<std::size_t>(c)],
				tablecolflags::None, 0.0f, static_cast<std::uint64_t>(c + 1));
		}
		backend::TableHeadersRow();

		const SortState sortState = backend::TableGetSortState();
		if (sortState.dirty || dataChanged) {
			rebuildOrder(sortState);
			if (!project()) {
				backend::EndTable();
				return;
			}
			count_ = rowCount;
			keysRevision_ = rowKeys.revision();
			headerRevision_ = headers.revision();
			cellRevision_ = cell.revision();
			detail::clearTableSortDirtyNative();
		}

		auto* multi = multiSelect.get();
		MultiSelectIo ms{};
		if (multi) ms = multi->begin(rowCount, &rows_);

		const float line = rowHeight > 0.0f ? rowHeight.get() : backend::GetTextLineHeightWithSpacing();
		ListClipper clipper;
		const float stride = this->stride();
		anchor_.update(rows_, rowCount, 0.f, stride);
		clipper.begin(rowCount, stride);
		if (multi && ms.rangeSrcItem != -1)
			clipper.includeItem(static_cast<int>(ms.rangeSrcItem));
		while (clipper.step()) {
			for (int i = clipper.displayStart(); i < clipper.displayEnd(); ++i) {
				const int row = order.empty() ? i : order[static_cast<std::size_t>(i)];
				const int key = rows_.key(i);
				backend::TableNextRow();
				const bool sel = multi ? multi->contains(key)
					: (selection ? selection->contains(key) : (selected && *selected == key));
				for (int c = 0; c < cols; ++c) {
					backend::TableSetColumnIndex(c);
					const std::string val = cell(row, c);
					if (c == 0) {
						if (multi) multi->item(key);
						backend::PushID(key);
						if (backend::Selectable(val + "###row", sel,
								selectableflags::SpanAllColumns | selectableflags::AllowDoubleClick,
								Vec2{0.0f, line})) {
							if (multi) { /* 原生 Begin/EndMultiSelect 负责写入 */ }
							else if (selection) rows_.click(*selection, i, backend::IO().keyCtrl, backend::IO().keyShift);
							else if (selected) *selected = key;
							if (backend::IsMouseDoubleClicked() && onActivate) onActivate(row);
						}
						backend::PopID();
					}
					else {
						backend::TextUnformatted(val);
					}
				}
			}
		}
		if (multi) multi->end(&rows_);
		backend::EndTable();
	}

	// 排序后的行索引（测试可直接用）
	void ensureOrder() {
		if (static_cast<int>(order.size()) != rowCount) {
			std::vector<int> rows(std::max(0, rowCount.get()));
			std::iota(rows.begin(), rows.end(), 0);
			order = std::move(rows);
		}
	}

	void rebuildOrder(const SortState& specs) {
		// 空映射表示原始行序。未要求排序时不创建 N 项排列，也不遍历单元格。
		if (specs.specs.empty() || specs.specs.front().direction == SortDirection::None) {
			if (sorted_) order.clear();
			sorted_ = false;
			return;
		}
		if (!cell) return;
		const SortSpec& spec = specs.specs[0];
		const int col = spec.columnUserId - 1;
		if (col < 0 || col >= static_cast<int>(headers.size())) return;
		ensureOrder();
		const bool asc = spec.direction != SortDirection::Descending;
		// key 一次性抽取：旧实现比较器里调 cell()，2*n*log n 次 std::function 调用 + string 分配。
		// 这里每行只取一次，比较阶段只读缓存；stable_sort 让同 key 保持当前显示顺序（与旧行为一致）。
		std::vector<std::pair<std::string, int>> keys;
		keys.reserve(order.size());
		for (const int row : order) {
			if (row < 0 || row >= rowCount) throw std::invalid_argument("MKUI: invalid sort row");
			keys.emplace_back(cell(row, col), row);
		}
		std::stable_sort(keys.begin(), keys.end(), [asc](const auto& a, const auto& b) {
			return asc ? detail::cellLess(a.first, b.first) : detail::cellLess(b.first, a.first);
		});
		std::vector<int> sorted;
		sorted.reserve(keys.size());
		for (const auto& key : keys) sorted.push_back(key.second);
		order = std::move(sorted);
		sorted_ = true;
	}

	Property<std::vector<int>, Dirty::Structure> order;
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	detail::RowProjection rows_;
	detail::RowAnchor anchor_;
	bool project() { return rows_.ready(rowCount, rowKeys, order.empty() ? nullptr : &order); }
	float stride() const {
		const float line = rowHeight > 0.f ? rowHeight.get() : backend::GetTextLineHeightWithSpacing();
		return std::max(line, backend::GetTextLineHeight()) + 2 * backend::Style().cellPadding.y;
	}
	int count_ = -1;
	bool sorted_{};
	std::uint64_t keysRevision_{}, cellRevision_{}, headerRevision_{};
};

// ============ 颜色控件与位标志 ============

inline void setColorEditOptions(ColorEditFlags flags) { backend::SetColorEditOptions(flags); }

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct ColorEdit3;

template<FixedString Id, class R, class... Bases>
struct ColorEdit3<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(name, color, flags); }
	Property<std::string, Dirty::Paint> name;
	Property<std::array<float, 3>*, Dirty::Paint> color{nullptr};
	Property<ColorEditFlags, Dirty::Paint> flags{0};

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 260.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		detail::colorEdit3Native(name, color->data(), flags);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct ColorEdit4;

template<FixedString Id, class R, class... Bases>
struct ColorEdit4<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(name, color, flags); }
	Property<std::string, Dirty::Paint> name;
	Property<std::array<float, 4>*, Dirty::Paint> color{nullptr};
	Property<ColorEditFlags, Dirty::Paint> flags{0};

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 260.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		backend::ColorEdit4(name, color->data(), flags);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct ColorPicker3;

template<FixedString Id, class R, class... Bases>
struct ColorPicker3<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(name, color, flags); }
	Property<std::string, Dirty::Measure> name;
	Property<std::array<float, 3>*, Dirty::Paint> color{nullptr};
	Property<ColorEditFlags, Dirty::Paint> flags{0};

	Size hint(const Size&) const { return Size{260.0f, 320.0f}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		detail::colorPicker3Native(name, color->data(), flags);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct ColorPicker4;

template<FixedString Id, class R, class... Bases>
struct ColorPicker4<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(name, color, flags, refColor); }
	Property<std::string, Dirty::Measure> name;
	Property<std::array<float, 4>*, Dirty::Paint> color{nullptr};
	Property<ColorEditFlags, Dirty::Paint> flags{0};
	Property<const std::array<float, 4>*, Dirty::Paint> refColor{nullptr};

	Size hint(const Size&) const { return Size{260.0f, 320.0f}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		detail::colorPicker4Native(name, color->data(), flags, refColor ? refColor->data() : nullptr);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};


template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct ColorButton;

template<FixedString Id, class R, class... Bases>
struct ColorButton<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(idname, color, flags, size); }
	Property<std::string, Dirty::Paint> idname;
	Property<Vec4, Dirty::Paint> color{Vec4{1.0f, 1.0f, 1.0f, 1.0f}};
	Property<ColorEditFlags, Dirty::Paint> flags{0};
	Property<Vec2, Dirty::Measure> size{Vec2{0.0f, 0.0f}};
	std::function<void()> onClick;

	Size hint(const Size&) const {
		const float side = size.get().y > 0.0f ? size.get().y : backend::GetFrameHeight();
		return Size{size.get().x > 0.0f ? size.get().x : side, side};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		const std::string_view cid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		if (backend::ColorButton(cid, color, flags, size) && onClick) onClick();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct CheckboxFlags;

template<FixedString Id, class R, class... Bases>
struct CheckboxFlags<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(name, flags, mask); }
	Property<std::string, Dirty::Measure> name;
	Property<int*, Dirty::Paint> flags{nullptr};
	Property<int, Dirty::Paint> mask{1};

	Size hint(const Size&) const {
		const float w = backend::CalcTextSize(name).x
			+ backend::GetFrameHeight() + backend::Style().itemInnerSpacing.x;
		return Size{w, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (flags) backend::CheckboxFlags(name, flags, mask);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
