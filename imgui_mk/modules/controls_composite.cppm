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

template<FixedString Id, class... Children>
struct Tree {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	std::string title;
	bool defaultOpen = false;
	TreeNodeFlags flags = 0;
	// 上一帧是否展开：hint 据此感知开合（首帧取 defaultOpen，保证 hint/draw 顺序确定）
	mutable bool lastOpen = defaultOpen;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		float h = backend::GetFrameHeight() + backend::Style().itemSpacing.y;
		float w = backend::CalcTextSize(title).x;
		if (lastOpen) {   // 收起时只占表头一行，不按内容占满
			std::apply([&](const auto&... c) {
				auto one = [&](const auto& child) {
					if (!widgetChrome(child).visible) return;
					const Size s = hintOf(child, avail);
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
				if (!widgetChrome(child).visible) return;
				const Size s = hintOf(child, Size{r.w, r.h - (y - r.y)});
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

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ MenuItem / Menu ============

template<FixedString Id>
struct MenuItem {
	static constexpr auto id = Id;

	std::string name;
	std::string shortcut;
	bool selected = false;
	std::function<bool()> selectedFn;   // 拉取式勾选态（如"当前主题"菜单项）

	bool selectedNow() const { return selectedFn ? selectedFn() : selected; }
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
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class... Children>
struct Menu {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	std::string name;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).visible) return;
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
				if (widgetChrome(child).visible) drawFlow(child);   // 弹菜单内流式排布（含内边距）
			};
			(one(c), ...);
		}, children);
		backend::EndMenu();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::compositeChildIndexById<Key, Children...>(); }

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class... Children>
struct MenuBar {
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
				if (widgetChrome(child).visible) drawFlow(child);   // 流式排布：菜单从左到右跟随光标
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

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ Popup / PopupModal ============

template<FixedString Id, class... Children>
struct Popup {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	bool open = false;              // 置 true 请求打开；绘制时消费并清回 false
	bool alive = false;             // 上一帧弹窗是否仍打开（shouldRender 用，免查 ID 栈）
	WindowFlags flags = 0;          // 弹窗窗口标志（winflags::X）
	PopupFlags openFlags = 0;       // 打开标志（popupflags::X，交给 OpenPopup）
	std::string idname;
	// 上一帧弹窗是否可见：关闭时不占布局（弹窗本身是浮层，hint 关闭时返回 0）
	mutable bool lastOpen = false;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		if (!lastOpen) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).visible) return;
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
				if (widgetChrome(child).visible) drawFlow(child);   // 弹窗内流式排布（含内边距）
			};
			(one(c), ...);
		}, children);
		backend::EndPopup();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::compositeChildIndexById<Key, Children...>(); }

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class... Children>
struct PopupModal {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	bool open = false;              // 置 true 请求打开；绘制时消费并清回 false
	bool alive = false;             // 上一帧弹窗是否仍打开
	WindowFlags flags = 0;          // 弹窗窗口标志（winflags::X）
	PopupFlags openFlags = 0;       // 打开标志（popupflags::X，交给 OpenPopup）
	bool* windowOpen = nullptr;      // 非空时显示原生关闭按钮并回写状态
	std::string idname;
	// 上一帧弹窗是否可见：关闭时不占布局
	mutable bool lastOpen = false;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		if (!lastOpen) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).visible) return;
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
				if (widgetChrome(child).visible) drawFlow(child);   // 模态弹窗内流式排布（含内边距）
			};
			(one(c), ...);
		}, children);
		backend::EndPopup();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::compositeChildIndexById<Key, Children...>(); }

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 表格 ============

template<FixedString Id>
struct TextTable {
	static constexpr auto id = Id;

	const char* const* headers = nullptr;
	int headerCount = 0;
	const std::vector<std::vector<std::string>>* rows = nullptr;
	std::string idname;
	TableFlags flags = tableflags::Borders;
	Vec2 outerSize{0.0f, 0.0f};
	bool showHeaders = true;
	float rowMinHeight = 0.0f;

	Size hint(const Size& avail) const {
		const int n = rows ? static_cast<int>(rows->size()) : 0;
		const float line = backend::GetTextLineHeightWithSpacing();
		return Size{avail.w, static_cast<float>(n + 1) * (line + 4.0f) + 8.0f};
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
		for (const auto& row : *rows) {
			detail::tableNextRowNative(rowMinHeight);
			for (int i = 0; i < headerCount; ++i) {
				backend::TableNextColumn();
				if (static_cast<int>(row.size()) > i) backend::TextUnformatted(row[static_cast<std::size_t>(i)]);
			}
		}
		backend::EndTable();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct FnTable {
	static constexpr auto id = Id;

	const char* const* headers = nullptr;
	int headerCount = 0;
	int rowCount = 0;
	std::function<std::string(int, int)> cell;
	std::function<void(int, int)> cellWidget;
	std::string idname;
	TableFlags flags = tableflags::Borders;
	Vec2 outerSize{0.0f, 0.0f};
	bool showHeaders = true;
	float rowMinHeight = 0.0f;

	template<class F>
	void setCell(F&& fn) { cell = std::forward<F>(fn); }
	template<class F>
	void setCellWidget(F&& fn) { cellWidget = std::forward<F>(fn); }

	Size hint(const Size& avail) const {
		const float line = backend::GetTextLineHeightWithSpacing();
		return Size{avail.w, static_cast<float>(rowCount + 1) * (line + 4.0f) + 8.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!headers || (!cell && !cellWidget) || headerCount <= 0) return;
		const std::string_view tid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		if (!backend::BeginTable(tid, headerCount, flags, outerSize)) return;
		for (int i = 0; i < headerCount; ++i) backend::TableSetupColumn(headers[i], tablecolflags::None, 0.0f, 0);
		if (showHeaders) backend::TableHeadersRow();
		for (int r = 0; r < rowCount; ++r) {
			detail::tableNextRowNative(rowMinHeight);
			for (int c = 0; c < headerCount; ++c) {
				backend::TableNextColumn();
				if (cellWidget) cellWidget(r, c);
				else backend::TextUnformatted(cell(r, c));
			}
		}
		backend::EndTable();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 通用表格作用域：列定义由控件持有，行内容回调可提交任意控件。
template<FixedString Id>
struct Table {
	struct Column {
		std::string label;
		TableColumnFlags flags = 0;
		float width = 0.0f;
		std::uint64_t userId = 0;
	};

	static constexpr auto id = Id;
	std::string idname;
	std::vector<Column> columns;
	std::function<void(int)> row;
	int rowCount = 0;
	TableFlags flags = tableflags::Borders | tableflags::RowBg;
	Vec2 outerSize{0.0f, 0.0f};
	int freezeCols = 0;
	int freezeRows = 0;
	bool showHeaders = true;
	bool angledHeaders = false;        // 列需带 tablecolflags::AngledHeader
	std::vector<bool> columnEnabled;   // 需启用 tableflags::Hideable
	std::function<void()> headerRow;   // 自定义表头；为空时用默认/斜表头
	float rowMinHeight = 0.0f;

	Size hint(const Size& avail) const {
		const float line = backend::GetTextLineHeightWithSpacing();
		const float rows = static_cast<float>(rowCount) * std::max(line, rowMinHeight);
		return Size{avail.w, rows + (showHeaders ? line : 0.0f) + 8.0f};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (columns.empty() || !row) return;
		const std::string_view tid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		const int count = static_cast<int>(columns.size());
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
		for (int r = 0; r < rowCount; ++r) {
			detail::tableNextRowNative(rowMinHeight);
			row(r);
		}
		backend::EndTable();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 虚拟列表 ============
// 行文本可用静态数组或 text(i) 回调；支持单选、双击激活、滚动定位。
template<FixedString Id>
struct VirtualList {
	static constexpr auto id = Id;

	std::string idname;
	int rowCount = 0;
	float rowHeight = 0.0f;                  // <=0：按字高 + 行距
	const char* const* items = nullptr;      // 静态行文本（与 text 二选一）
	std::function<std::string(int)> text;    // 行文本回调
	int* selected = nullptr;                 // 选中行（可空）
	SelectionModel* selection = nullptr;     // 旧鼠标多选模型（优先于 selected）
	MultiSelectModel* multiSelect = nullptr; // 原生多选（最高优先级）
	std::function<void(int)> onSelect;       // 单击
	std::function<void(int)> onActivate;     // 双击
	int scrollTo = -1;                       // >=0：本帧滚动到该行（一次性）
	bool border = true;
	float height = 0.0f;                     // <=0：填满可用高度

	Size hint(const Size& avail) const {
		const float h = height > 0.0f ? height : (avail.h > 0.0f ? avail.h : 240.0f);
		return Size{avail.w > 0.0f ? avail.w : 260.0f, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const float rh = rowHeight > 0.0f ? rowHeight : backend::GetTextLineHeightWithSpacing();
		const std::string_view cid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		backend::SetCursorPos(Vec2{r.x, r.y});
		const ChildFlags childFlags = border ? childflags::Borders : childflags::None;
		if (backend::BeginChild(cid, Vec2{r.w, r.h}, childFlags, winflags::AlwaysVerticalScrollbar)) {
			MultiSelectIo ms{};
			if (multiSelect) ms = multiSelect->begin(rowCount);
			ListClipper clipper;
			clipper.begin(rowCount, rh);
			if (multiSelect && ms.rangeSrcItem != -1)
				clipper.includeItem(static_cast<int>(ms.rangeSrcItem));
			// 目标行在可见区外时 clipper 不会提交它，下面的 SetScrollHereY 永远轮不到：
			// 提交前先把目标行纳入本帧范围，Step 出来后即可滚动定位（本帧末尾清位）
			if (scrollTo >= 0 && scrollTo < rowCount) clipper.includeItem(scrollTo);
			while (clipper.step()) {
				for (int i = clipper.displayStart(); i < clipper.displayEnd(); ++i) {
					const std::string label = text ? text(i)
						: (items && i >= 0 && i < rowCount ? std::string(items[i]) : std::string());
					const bool sel = multiSelect ? multiSelect->contains(i)
						: (selection ? selection->contains(i) : (selected && *selected == i));
					if (multiSelect) multiSelect->item(i);
					backend::PushID(i);
					if (backend::Selectable(label, sel,
							selectableflags::AllowDoubleClick, Vec2{0.0f, rh})) {
						if (multiSelect) { /* 原生 Begin/EndMultiSelect 负责写入 */ }
						else if (selection) selection->click(i, backend::IO().keyCtrl, backend::IO().keyShift);
						else if (selected) *selected = i;
						if (onSelect) onSelect(i);
						if (backend::IsMouseDoubleClicked() && onActivate) onActivate(i);
					}
					if (i == scrollTo) backend::SetScrollHereY(0.5f);
					backend::PopID();
				}
			}
			if (multiSelect) multiSelect->end();
		}
		backend::EndChild();
		scrollTo = -1;
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 数据表格 ============
// 可排序表头、可拖列宽、行选中、双击激活；行数很大也只画可见行。
template<FixedString Id>
struct DataTable {
	static constexpr auto id = Id;

	std::string idname;
	std::vector<std::string> headers;
	int rowCount = 0;
	std::function<std::string(int row, int col)> cell;   // 单元格文本
	int* selected = nullptr;                             // 选中行（可空）
	SelectionModel* selection = nullptr;                 // 旧鼠标多选模型（优先于 selected）
	MultiSelectModel* multiSelect = nullptr;             // 原生多选（最高优先级）
	std::function<void(int)> onActivate;                 // 双击
	float height = 0.0f;                                 // <=0：按可用高度（有上限）
	float rowHeight = 0.0f;                              // <=0：按字高 + 行距
	TableFlags extraFlags = 0;
	bool zebra = true;

	Size hint(const Size& avail) const {
		const float line = backend::GetTextLineHeightWithSpacing();
		const float wanted = (static_cast<float>(rowCount) + 1.0f) * line + 10.0f;
		const float h = height > 0.0f ? height
			: (avail.h > 0.0f ? std::min(wanted, avail.h) : wanted);
		return Size{avail.w > 0.0f ? avail.w : 480.0f, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (headers.empty() || !cell) return;
		ensureOrder();

		TableFlags flags = tableflags::Borders | tableflags::Resizable
			| tableflags::Reorderable | tableflags::Sortable | tableflags::ScrollY;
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
				tablecolflags::DefaultSort, 0.0f, static_cast<std::uint64_t>(c + 1));
		}
		backend::TableHeadersRow();

		const SortState sortState = backend::TableGetSortState();
		if (sortState.dirty) {
			rebuildOrder(sortState);
			detail::clearTableSortDirtyNative();
		}

		MultiSelectIo ms{};
		if (multiSelect) {
			// 请求里的索引是当前显示行；持久选择键是排序后的原始行号。
			multiSelect->userData = this;
			multiSelect->storageIdFor = [this](int index) {
				return static_cast<std::int64_t>(order[static_cast<std::size_t>(index)]);
			};
			ms = multiSelect->begin(rowCount);
		}

		const float line = rowHeight > 0.0f ? rowHeight : backend::GetTextLineHeightWithSpacing();
		ListClipper clipper;
		clipper.begin(rowCount, line);
		if (multiSelect && ms.rangeSrcItem != -1)
			clipper.includeItem(static_cast<int>(ms.rangeSrcItem));
		while (clipper.step()) {
			for (int i = clipper.displayStart(); i < clipper.displayEnd(); ++i) {
				const int row = order[static_cast<std::size_t>(i)];
				backend::TableNextRow();
				const bool sel = multiSelect ? multiSelect->contains(i)
					: (selection ? selection->contains(row) : (selected && *selected == row));
				for (int c = 0; c < cols; ++c) {
					backend::TableSetColumnIndex(c);
					const std::string val = cell(row, c);
					if (c == 0) {
						if (multiSelect) multiSelect->item(i);
						backend::PushID(row);
						if (backend::Selectable(val, sel,
								selectableflags::SpanAllColumns | selectableflags::AllowDoubleClick,
								Vec2{0.0f, line})) {
							if (multiSelect) { /* 原生 Begin/EndMultiSelect 负责写入 */ }
							else if (selection) selection->click(row, backend::IO().keyCtrl, backend::IO().keyShift);
							else if (selected) *selected = row;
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
		if (multiSelect) multiSelect->end();
		backend::EndTable();
	}

	// 排序后的行索引（测试可直接用）
	void ensureOrder() {
		if (static_cast<int>(order.size()) != rowCount) {
			order.resize(static_cast<std::size_t>(rowCount));
			for (int i = 0; i < rowCount; ++i) order[static_cast<std::size_t>(i)] = i;
		}
	}

	void rebuildOrder(const SortState& specs) {
		ensureOrder();
		if (specs.specs.empty() || !cell) return;
		const SortSpec& spec = specs.specs[0];
		const int col = spec.columnUserId - 1;
		if (col < 0 || col >= static_cast<int>(headers.size())) return;
		const bool asc = spec.direction != SortDirection::Descending;
		// key 一次性抽取：旧实现比较器里调 cell()，2*n*log n 次 std::function 调用 + string 分配。
		// 这里每行只取一次，比较阶段只读缓存；stable_sort 让同 key 保持当前显示顺序（与旧行为一致）。
		std::vector<std::pair<std::string, int>> keys;
		keys.reserve(order.size());
		for (const int row : order) keys.emplace_back(cell(row, col), row);
		std::stable_sort(keys.begin(), keys.end(), [asc](const auto& a, const auto& b) {
			return asc ? detail::cellLess(a.first, b.first) : detail::cellLess(b.first, a.first);
		});
		for (std::size_t i = 0; i < keys.size(); ++i) {
			order[i] = keys[i].second;
		}
	}

	std::vector<int> order;
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 颜色控件与位标志 ============

inline void setColorEditOptions(ColorEditFlags flags) { backend::SetColorEditOptions(flags); }

template<FixedString Id>
struct ColorEdit3 {
	static constexpr auto id = Id;
	std::string name;
	std::array<float, 3>* color = nullptr;
	ColorEditFlags flags = 0;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 260.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		detail::colorEdit3Native(name, color->data(), flags);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct ColorEdit4 {
	static constexpr auto id = Id;
	std::string name;
	std::array<float, 4>* color = nullptr;
	ColorEditFlags flags = 0;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 260.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		backend::ColorEdit4(name, color->data(), flags);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct ColorPicker3 {
	static constexpr auto id = Id;
	std::string name;
	std::array<float, 3>* color = nullptr;
	ColorEditFlags flags = 0;

	Size hint(const Size&) const { return Size{260.0f, 320.0f}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		detail::colorPicker3Native(name, color->data(), flags);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct ColorPicker4 {
	static constexpr auto id = Id;
	std::string name;
	std::array<float, 4>* color = nullptr;
	ColorEditFlags flags = 0;
	const std::array<float, 4>* refColor = nullptr;

	Size hint(const Size&) const { return Size{260.0f, 320.0f}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		detail::colorPicker4Native(name, color->data(), flags, refColor ? refColor->data() : nullptr);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};


template<FixedString Id>
struct ColorButton {
	static constexpr auto id = Id;
	std::string idname;
	Vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
	ColorEditFlags flags = 0;
	Vec2 size{0.0f, 0.0f};
	std::function<void()> onClick;

	Size hint(const Size&) const {
		const float side = size.y > 0.0f ? size.y : backend::GetFrameHeight();
		return Size{size.x > 0.0f ? size.x : side, side};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		const std::string_view cid = idname.empty()
			? std::string_view(id.data, id.size)
			: std::string_view(idname);
		if (backend::ColorButton(cid, color, flags, size) && onClick) onClick();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct CheckboxFlags {
	static constexpr auto id = Id;
	std::string name;
	int* flags = nullptr;
	int mask = 1;

	Size hint(const Size&) const {
		const float w = backend::CalcTextSize(name).x
			+ backend::GetFrameHeight() + backend::Style().itemInnerSpacing.x;
		return Size{w, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (flags) backend::CheckboxFlags(name, flags, mask);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
