export module mkui:layout;
import std;
import :types;
import :backend;
import :widget;

// Mk::wg2 布局分区：静态容器、动态容器、控件树遍历/挂载与原生作用域容器。
//
//   · static_layout：VBox / HBox / Grid / Wrap / Overlay 静态容器与两遍布局求解器
//   · dynamic：AnyWidget 类型擦除，RuntimeList / RuntimeTabs / RuntimeGrid 动态容器
//   · tree / mount：setupTree / readyTree 两段式初始化与 attach 挂载
//   · widgets/scopes：ComboBox / ListBoxScope / WindowMenuBar / RichTooltip 原生 Begin/End 作用域
//
// 所有后端调用都经 backend:: 同名入口；本分区公开签名不出现任何后端原生类型。

export namespace Mk::wg2 {

// ============ 窗口级布局公开类型 ============
//
// 窗口直接管理多个同级控件：窗口持有直接子项的挂载记录（顺序、放置参数、中央项标记），
// 控件对象归应用所有。类型与语义见 docs/wg2/window-layout-requirements.md。

// 四边内边距：窗口在布局前扣除一次（容器自身的内边距由该容器处理）
struct Insets {
	float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
	constexpr Insets() = default;
	constexpr Insets(float l, float t, float r, float b) : left(l), top(t), right(r), bottom(b) {}
};

// 剩余空间中的对齐方式（缺省靠起端）
enum class Align : unsigned char { Start, Center, End, Fill };

// 单轴定位表达式（需求文档 §4）：
//   start(d) 距起端 d；end(d) 距末端 d；center() 该轴居中；
//   between(a, b) 两端各留 a/b 后使用跨度；fill() 使用整段跨度。
struct Axis {
	enum class Kind : unsigned char { Start, End, Center, Between, Fill };
	Kind kind = Kind::Fill;
	float a = 0.0f;   // Start/End 的距离；Between 的起端留白
	float b = 0.0f;   // Between 的末端留白

	constexpr bool isSpan() const { return kind == Kind::Between || kind == Kind::Fill; }

	static constexpr Axis start(float d) { return Axis{Kind::Start, d, 0.0f}; }
	static constexpr Axis end(float d) { return Axis{Kind::End, d, 0.0f}; }
	static constexpr Axis center() { return Axis{Kind::Center, 0.0f, 0.0f}; }
	static constexpr Axis between(float lead, float trail) { return Axis{Kind::Between, lead, trail}; }
	static constexpr Axis fill() { return Axis{}; }
};

// 直接子项在窗口中的放置参数（对齐 / 锚点 / 指针穿透）
struct Placement {
	Axis horizontal = Axis::fill();
	Axis vertical = Axis::fill();
	Align alignX = Align::Start;
	Align alignY = Align::Start;
	bool pointerPassthrough = false;

	// 两轴填满内容区
	static constexpr Placement fill() { return Placement{}; }

	// 按自然/固定尺寸摆放，并在剩余空间内按给定方式对齐
	static constexpr Placement align(Align x, Align y) {
		Placement p;
		p.horizontal = x == Align::Fill ? Axis::fill()
			: x == Align::End ? Axis::end(0.0f)
			: x == Align::Center ? Axis::center() : Axis::start(0.0f);
		p.vertical = y == Align::Fill ? Axis::fill()
			: y == Align::End ? Axis::end(0.0f)
			: y == Align::Center ? Axis::center() : Axis::start(0.0f);
		p.alignX = x;
		p.alignY = y;
		return p;
	}

	// 显式锚点（距离均相对扣除内边距后的内容区）
	static constexpr Placement anchors(Axis h, Axis v) {
		Placement p;
		p.horizontal = h;
		p.vertical = v;
		return p;
	}

	// 装饰项：允许指针穿透到下层控件
	constexpr Placement withPointerPassthrough(bool on = true) const {
		Placement p = *this;
		p.pointerPassthrough = on;
		return p;
	}
};

// 窗口内容区布局策略
struct ColumnLayout { float spacing = -1.0f; };   // 纵向（默认）：主轴 = 垂直
struct RowLayout { float spacing = -1.0f; };      // 横向：主轴 = 水平
struct OverlayLayout {};                          // 叠放：所有项共享内容区，按登记顺序从底到顶
struct AnchorLayout {};                           // 自由定位：两轴按 Placement 锚点求解

// ============ 布局求解器内部实现 ============
// 名字留在 detail 中（不属于公开协议）；导出是为了跨分区的导出模板在消费方实例化
// 时能解析这些辅助函数（与 widget 分区 detail 入口同一策略，见 widget.cppm）。

namespace detail {

inline float spacingX(float s) { return s >= 0.0f ? s : backend::Style().itemSpacing.x; }
inline float spacingY(float s) { return s >= 0.0f ? s : backend::Style().itemSpacing.y; }
inline float marginX(float m) { return m >= 0.0f ? m : backend::Style().windowPadding.x; }
inline float marginY(float m) { return m >= 0.0f ? m : backend::Style().windowPadding.y; }

// 求解单个子项的尺寸协议（静态容器与窗口直接子项共用同一份规则）。
inline LayoutItem makeLayoutItemCore(const Size& hs, const Policy& p, float stretch, const SizeOverrides& ov,
	bool axis) {
	// em 覆盖换算：字号变化时自动跟随（字体缩放后无需应用层重设数值）
	auto emOr = [](float px, float rel) { return rel >= 0.0f ? rel * backend::GetFontSize() : px; };
	const float prefW = emOr(ov.prefW, ov.prefWEm), fixedW = emOr(ov.fixedW, ov.fixedWEm);
	const float minWv = emOr(ov.minW, ov.minWEm), maxWv = emOr(ov.maxW, ov.maxWEm);
	const float prefH = emOr(ov.prefH, ov.prefHEm), fixedH = emOr(ov.fixedH, ov.fixedHEm);
	const float minHv = emOr(ov.minH, ov.minHEm), maxHv = emOr(ov.maxH, ov.maxHEm);

	LayoutItem it;
	it.hint = axis ? hs.w : hs.h;
	it.mn = 0.0f;
	it.mx = 1.0e9f;

	if (axis) {
		if (prefW >= 0.0f) { it.hint = prefW; it.hasPref = true; }
		if (fixedW >= 0.0f) { it.hint = fixedW; it.mn = fixedW; it.mx = fixedW; it.hasFixed = true; }
		if (minWv >= 0.0f) it.mn = std::max(it.mn, minWv);
		if (maxWv >= 0.0f) it.mx = std::min(it.mx, maxWv);
	} else {
		if (prefH >= 0.0f) { it.hint = prefH; it.hasPref = true; }
		if (fixedH >= 0.0f) { it.hint = fixedH; it.mn = fixedH; it.mx = fixedH; it.hasFixed = true; }
		if (minHv >= 0.0f) it.mn = std::max(it.mn, minHv);
		if (maxHv >= 0.0f) it.mx = std::min(it.mx, maxHv);
	}
	it.mn = std::min(it.mn, it.hint);
	it.mn = std::min(it.mn, it.mx);

	const Policy::Kind kind = axis ? p.h : p.v;
	it.stretch = stretch;
	it.canGrow = p.canGrow(kind) || it.stretch > 0.0f;
	it.canShrink = p.canShrink(kind);
	it.wantsExpand = p.wantsExpand(kind) || it.stretch > 0.0f;
	it.cross = axis ? hs.h : hs.w;
	// 交叉轴覆盖：容器默认让子项铺满交叉轴；这里记录 fixed/min/max，
	// 由 draw 侧按覆盖收缩并居中（此前交叉轴覆盖完全被忽略）
	if (axis) {
		if (prefH >= 0.0f) it.cross = prefH;
		if (fixedH >= 0.0f) { it.cross = fixedH; it.crossFixed = fixedH; }
		if (minHv >= 0.0f) it.crossMin = std::max(it.crossMin, minHv);
		if (maxHv >= 0.0f) it.crossMax = std::min(it.crossMax, maxHv);
	} else {
		if (prefW >= 0.0f) it.cross = prefW;
		if (fixedW >= 0.0f) { it.cross = fixedW; it.crossFixed = fixedW; }
		if (minWv >= 0.0f) it.crossMin = std::max(it.crossMin, minWv);
		if (maxWv >= 0.0f) it.crossMax = std::min(it.crossMax, maxWv);
	}
	return it;
}

template<class W>
LayoutItem makeLayoutItem(const W& w, const Chrome& st, bool axis, float availCross) {
	if (!st.shown()) return LayoutItem{};          // 条件显隐：隐藏即不占位
	const Size hs = hintOf(w, Size{axis ? 0.0f : availCross, axis ? availCross : 0.0f});
	return makeLayoutItemCore(hs, policyOf(w), st.stretch, st.sizeOrEmpty(), axis);
}

template<class W>
void collectOne(const W& w, LayoutItem* out, std::size_t& count, bool axis, float availCross) {
	const auto& st = widgetChrome(w);
	if (!st.visible) return;
	out[count++] = makeLayoutItem(w, st, axis, availCross);
}

// 静态容器子项数编译期已知：度量结果写进调用方栈数组，避免每帧堆分配
template<class... Cs>
std::size_t collectItems(const std::tuple<Cs...>& children, bool axis, float availCross,
	std::array<LayoutItem, sizeof...(Cs)>& out) {
	std::size_t count = 0;
	std::apply([&](const auto&... c) { (collectOne(c, out.data(), count, axis, availCross), ...); }, children);
	return count;
}

// 行列求解器：接受任意连续容器（静态容器用栈数组、窗口用自己的缓冲区）。
inline void solveRow(std::span<const LayoutItem> items, std::size_t count, float room,
	std::span<float> out) {
	const int cnt = static_cast<int>(count);
	if (cnt == 0) return;

	float sumHint = 0.0f, sumShrink = 0.0f, sumStretch = 0.0f, sumExpand = 0.0f;
	for (int i = 0; i < cnt; ++i) {
		out[i] = items[i].hint;
		sumHint += items[i].hint;
		sumShrink += items[i].canShrink ? (items[i].hint - items[i].mn) : 0.0f;
		if (items[i].canGrow && items[i].stretch > 0.0f) sumStretch += items[i].stretch;
		if (items[i].canGrow && items[i].wantsExpand) sumExpand += 1.0f;
	}

	if (sumHint > room && sumShrink > 0.0f) {
		const float k = std::min(1.0f, (sumHint - room) / sumShrink);
		for (int i = 0; i < cnt; ++i) {
			if (!items[i].canShrink) continue;
			out[i] = items[i].hint - (items[i].hint - items[i].mn) * k;
		}
	}

	float used = 0.0f;
	for (float v : out) used += v;

	const float extra = room - used;
	if (extra > 0.01f) {
		if (sumStretch > 0.0f) {
			for (int i = 0; i < cnt; ++i) {
				if (items[i].canGrow && items[i].stretch > 0.0f)
					out[i] += extra * (items[i].stretch / sumStretch);
			}
		} else if (sumExpand > 0.0f) {
			for (int i = 0; i < cnt; ++i) {
				if (items[i].canGrow && items[i].wantsExpand)
					out[i] += extra / sumExpand;
			}
		} else {
			int g = 0;
			for (int i = 0; i < cnt; ++i) if (items[i].canGrow) ++g;
			if (g > 0) {
				for (int i = 0; i < cnt; ++i) if (items[i].canGrow) out[i] += extra / static_cast<float>(g);
			}
		}
	}

	for (int i = 0; i < cnt; ++i) {
		// 用 min/max 而非 std::clamp：mn/mx 此时保证有序，且 clamp 的调试期边界断言不值当
		out[i] = std::min(std::max(out[i], items[i].mn), items[i].mx);
	}
}

template<class W, FixedString Key>
consteval bool childIdMatches() {
	if constexpr (requires { W::id; }) {
		return fixed_equal<W::id, Key>();
	} else {
		return false;
	}
}

template<FixedString Key, class... Cs>
consteval std::size_t childIndexById() {
	constexpr std::size_t n = sizeof...(Cs);
	constexpr auto idx = [] {
		constexpr std::array<std::size_t, n> matches = { childIdMatches<Cs, Key>() ? 1u : 0u ... };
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

// ============ 原生作用域容器（scopes）的流式子项辅助 ============

template<class Tuple>
inline void drawFlowChildren(Tuple& children) {
	std::apply([&](auto&... child) {
		(drawFlow(child), ...);
	}, children);
}

template<class Tuple>
inline Size flowChildrenHint(const Tuple& children, const Size& avail) {
	float w = 0.0f, h = 0.0f;
	std::apply([&](const auto&... child) {
		auto one = [&](const auto& item) {
			if (!widgetChrome(item).shown()) return;
			const Size s = hintOf(item, Size{avail.w, 0.0f});
			w = std::max(w, s.w);
			h += s.h;
		};
		(one(child), ...);
	}, children);
	return Size{w, h};
}

} // namespace detail

// ============ 借用控件适配（窗口直接子项） ============
// 窗口只借用控件对象的地址（不拥有），通过共享操作表调用 hint/policy/draw；
// 控件状态仍保存在控件自身的 ChromeSlot 里，地址稳定，因此身份独立于数组下标。
struct BorrowedWidget {
	void* object = nullptr;
	Size (*hintFn)(const void*, const Size&) = nullptr;
	Policy (*policyFn)(const void*) = nullptr;
	Chrome& (*chromeFn)(void*) = nullptr;
	void (*drawFn)(void*, const Rect&) = nullptr;

	bool valid() const { return object != nullptr && hintFn != nullptr && drawFn != nullptr; }
	Size hint(const Size& avail) const { return hintFn(object, avail); }
	Policy policy() const { return policyFn(object); }
	Chrome& chrome() const { return chromeFn(object); }
	void draw(const Rect& r) const { drawFn(object, r); }

	template<class W>
	requires StaticWidget<std::remove_cvref_t<W>>
	static BorrowedWidget of(W& widget) {
		using T = std::remove_cvref_t<W>;
		BorrowedWidget b;
		b.object = static_cast<void*>(&widget);
		b.hintFn = [](const void* p, const Size& a) { return hintOf(*static_cast<const T*>(p), a); };
		b.policyFn = [](const void* p) { return policyOf(*static_cast<const T*>(p)); };
		b.chromeFn = [](void* p) -> Chrome& { return widgetChrome(*static_cast<T*>(p)); };
		b.drawFn = [](void* p, const Rect& r) { drawWidget(*static_cast<T*>(p), r); };
		return b;
	}
};

// 静态布局容器。
//
// 子节点经模板参数传入：VBox<Id("id"), A, B, C>。
// 路径访问：box.at<Id("a"), Id("b")>()；重复/缺失 ID 在编译期报错。
// 动态子集合请使用本分区的 RuntimeList。

// ============ 垂直盒 ============

template<FixedString Id, class... Children>
struct VBox {
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	float spacing = -1.0f;
	float marginX = -1.0f, marginY = -1.0f;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		const float innerW = std::max(0.0f, avail.w - mx * 2.0f);

		std::array<LayoutItem, sizeof...(Children)> items;
		const std::size_t n = detail::collectItems(children, false, innerW, items);
		const float sp = detail::spacingY(spacing);
		float h = 0.0f, w = 0.0f;
		for (std::size_t i = 0; i < n; ++i) {
			h += items[i].hint;
			w = std::max(w, items[i].cross);
		}
		if (n > 1) h += sp * static_cast<float>(n - 1);
		return Size{w + mx * 2.0f, h + my * 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const Vec2 saved = backend::GetCursorPos();
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		const float sp = detail::spacingY(spacing);
		const float innerW = std::max(0.0f, r.w - mx * 2.0f);
		const float innerH = std::max(0.0f, r.h - my * 2.0f);

		std::array<LayoutItem, sizeof...(Children)> items;
		const std::size_t n = detail::collectItems(children, false, innerW, items);
		// 子项之间还要插入 sp 间距：先扣掉再求解，否则最后一子项整体溢出 (n-1)*sp
		const float gaps = n > 1 ? sp * static_cast<float>(n - 1) : 0.0f;
		std::array<float, sizeof...(Children)> tracks{};
		detail::solveRow(items, n, std::max(0.0f, innerH - gaps), tracks);

		std::size_t vi = 0;
		float y = r.y + my;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (!widgetChrome(child).visible) return;
				const LayoutItem& li = items[vi];
				float cw = li.crossFixed >= 0.0f
					? std::min(li.crossFixed, innerW)
					: std::min(std::max(innerW, li.crossMin), li.crossMax);
				cw = std::max(0.0f, cw);
				const Rect cr{r.x + mx + (innerW - cw) * 0.5f, y, cw, tracks[vi]};
				drawWidget(child, cr);
				y += tracks[vi] + sp;
				++vi;
			};
			(one(c), ...);
		}, children);

		backend::SetCursorPos(saved);
	}

	template<std::size_t I>
	constexpr decltype(auto) child() & { return std::get<I>(children); }

	template<std::size_t I>
	constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() {
		return detail::childIndexById<Key, Children...>();
	}

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) {
			return c;
		} else {
			return c.template at<Rest...>();
		}
	}

	// const 版本：容器作为 const 成员/临时对象时按路径只读访问
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() const & {
		constexpr std::size_t idx = childIndex<First>();
		const auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) {
			return c;
		} else {
			return c.template at<Rest...>();
		}
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 水平盒 ============

template<FixedString Id, class... Children>
struct HBox {
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	float spacing = -1.0f;
	float marginX = -1.0f, marginY = -1.0f;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		const float innerH = std::max(0.0f, avail.h - my * 2.0f);

		std::array<LayoutItem, sizeof...(Children)> items;
		const std::size_t n = detail::collectItems(children, true, innerH, items);
		const float sp = detail::spacingX(spacing);
		float w = 0.0f, h = 0.0f;
		for (std::size_t i = 0; i < n; ++i) {
			w += items[i].hint;
			h = std::max(h, items[i].cross);
		}
		if (n > 1) w += sp * static_cast<float>(n - 1);
		return Size{w + mx * 2.0f, h + my * 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const Vec2 saved = backend::GetCursorPos();
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		const float sp = detail::spacingX(spacing);
		const float innerH = std::max(0.0f, r.h - my * 2.0f);
		const float innerW = std::max(0.0f, r.w - mx * 2.0f);

		std::array<LayoutItem, sizeof...(Children)> items;
		const std::size_t n = detail::collectItems(children, true, innerH, items);
		// 同上：列间距先扣除，避免末列被挤出容器右缘
		const float gaps = n > 1 ? sp * static_cast<float>(n - 1) : 0.0f;
		std::array<float, sizeof...(Children)> tracks{};
		detail::solveRow(items, n, std::max(0.0f, innerW - gaps), tracks);

		std::size_t vi = 0;
		float x = r.x + mx;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (!widgetChrome(child).visible) return;
				const LayoutItem& li = items[vi];
				float ch = li.crossFixed >= 0.0f
					? std::min(li.crossFixed, innerH)
					: std::min(std::max(innerH, li.crossMin), li.crossMax);
				ch = std::max(0.0f, ch);
				const Rect cr{x, r.y + my + (innerH - ch) * 0.5f, tracks[vi], ch};
				drawWidget(child, cr);
				x += tracks[vi] + sp;
				++vi;
			};
			(one(c), ...);
		}, children);

		backend::SetCursorPos(saved);
	}

	template<std::size_t I>
	constexpr decltype(auto) child() & { return std::get<I>(children); }

	template<std::size_t I>
	constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() {
		return detail::childIndexById<Key, Children...>();
	}

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) {
			return c;
		} else {
			return c.template at<Rest...>();
		}
	}

	// const 版本：容器作为 const 成员/临时对象时按路径只读访问
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() const & {
		constexpr std::size_t idx = childIndex<First>();
		const auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) {
			return c;
		} else {
			return c.template at<Rest...>();
		}
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// SplitH / SplitV：当前求解器已支持 stretch，语义与 HBox / VBox 相同。
template<FixedString Id, class... Children>
using SplitH = HBox<Id, Children...>;

template<FixedString Id, class... Children>
using SplitV = VBox<Id, Children...>;

// ============ 网格 ============

template<FixedString Id, class... Children>
struct Grid {
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	int cols = 3;
	float spacing = -1.0f;
	float marginX = -1.0f, marginY = -1.0f;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		const float spx = detail::spacingX(spacing), spy = detail::spacingY(spacing);
		const int c = std::max(1, cols);

		std::array<LayoutItem, sizeof...(Children)> items;
		const std::size_t n = detail::collectItems(children, true, 0.0f, items);
		const std::size_t rows = (n + static_cast<std::size_t>(c) - 1) / static_cast<std::size_t>(c);

		float w = 0.0f, h = 0.0f;
		for (std::size_t i = 0; i < n && i < static_cast<std::size_t>(c); ++i) w += items[i].hint;
		if (n > 1) w += spx * static_cast<float>(std::min<std::size_t>(n, static_cast<std::size_t>(c)) - 1);

		std::array<float, sizeof...(Children)> rowH{};
		for (std::size_t i = 0; i < n; ++i) {
			rowH[i / static_cast<std::size_t>(c)] = std::max(rowH[i / static_cast<std::size_t>(c)], items[i].cross);
		}
		for (std::size_t i = 0; i < rows; ++i) h += rowH[i];
		if (rows > 1) h += spy * static_cast<float>(rows - 1);

		(void)avail;
		return Size{w + mx * 2.0f, h + my * 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const Vec2 saved = backend::GetCursorPos();
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		const float spx = detail::spacingX(spacing), spy = detail::spacingY(spacing);
		const float innerW = std::max(0.0f, r.w - mx * 2.0f);
		const int c = std::max(1, cols);

		std::array<LayoutItem, sizeof...(Children)> items;
		const std::size_t n = detail::collectItems(children, true, 0.0f, items);
		const std::size_t rows = (n + static_cast<std::size_t>(c) - 1) / static_cast<std::size_t>(c);
		const float colW = innerW > 0.0f
			? (innerW - spx * static_cast<float>(c - 1)) / static_cast<float>(c)
			: 0.0f;

		std::array<float, sizeof...(Children)> rowH{};
		for (std::size_t i = 0; i < n; ++i) {
			rowH[i / static_cast<std::size_t>(c)] = std::max(rowH[i / static_cast<std::size_t>(c)], items[i].cross);
		}
		// 行首 y 用前缀和一次算好，避免每个单元格 O(rows²) 累加
		std::array<float, sizeof...(Children)> rowY{};
		float rowAcc = r.y + my;
		for (std::size_t i = 0; i < rows; ++i) {
			rowY[i] = rowAcc;
			rowAcc += rowH[i] + spy;
		}

		std::size_t vi = 0;
		std::apply([&](auto&... child) {
			auto one = [&](auto& w) {
				if (!widgetChrome(w).visible) return;
				const std::size_t ri = vi / static_cast<std::size_t>(c);
				const std::size_t ci = vi % static_cast<std::size_t>(c);
				const float x = r.x + mx + static_cast<float>(ci) * (colW + spx);
				drawWidget(w, Rect{x, rowY[ri], colW, rowH[ri]});
				++vi;
			};
			(one(child), ...);
		}, children);

		backend::SetCursorPos(saved);
	}

	template<std::size_t I>
	constexpr decltype(auto) child() & { return std::get<I>(children); }

	template<std::size_t I>
	constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() {
		return detail::childIndexById<Key, Children...>();
	}

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) {
			return c;
		} else {
			return c.template at<Rest...>();
		}
	}

	// const 版本：容器作为 const 成员/临时对象时按路径只读访问
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() const & {
		constexpr std::size_t idx = childIndex<First>();
		const auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) {
			return c;
		} else {
			return c.template at<Rest...>();
		}
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 自动换行 ============

template<FixedString Id, class... Children>
struct Wrap {
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	float spacing = -1.0f;
	float marginX = -1.0f, marginY = -1.0f;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		const float spx = detail::spacingX(spacing), spy = detail::spacingY(spacing);
		const float maxW = avail.w > 0.0f ? std::max(0.0f, avail.w - mx * 2.0f) : 1.0e9f;

		std::array<LayoutItem, sizeof...(Children)> items;
		const std::size_t n = detail::collectItems(children, true, 0.0f, items);
		float x = 0.0f, y = 0.0f, rowH = 0.0f, usedW = 0.0f;
		for (std::size_t i = 0; i < n; ++i) {
			const LayoutItem& it = items[i];
			if (x > 0.0f && x + it.hint > maxW) {
				y += rowH + spy;
				x = 0.0f;
				rowH = 0.0f;
			}
			x += it.hint;
			if (x > 0.0f) x += spx;   // 暂存；收尾时扣除最后一个
			rowH = std::max(rowH, it.cross);
			usedW = std::max(usedW, x);
		}
		if (rowH > 0.0f || n != 0) y += rowH;
		const float w = usedW > spx ? usedW - spx : 0.0f;
		return Size{w + mx * 2.0f, y + my * 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const Vec2 saved = backend::GetCursorPos();
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		const float spx = detail::spacingX(spacing), spy = detail::spacingY(spacing);
		const float innerX = r.x + mx, innerY = r.y + my;
		const float innerW = std::max(0.0f, r.w - mx * 2.0f);

		std::array<LayoutItem, sizeof...(Children)> items;
		detail::collectItems(children, true, 0.0f, items);
		std::size_t vi = 0;
		float x = innerX, y = innerY, rowH = 0.0f;

		std::apply([&](auto&... child) {
			auto one = [&](auto& w) {
				if (!widgetChrome(w).visible) return;
				const LayoutItem& it = items[vi];
				if (x > innerX && x + it.hint > innerX + innerW) {
					y += rowH + spy;
					x = innerX;
					rowH = 0.0f;
				}
				drawWidget(w, Rect{x, y, it.hint, it.cross});
				x += it.hint + spx;
				rowH = std::max(rowH, it.cross);
				++vi;
			};
			(one(child), ...);
		}, children);

		backend::SetCursorPos(saved);
	}

	template<std::size_t I>
	constexpr decltype(auto) child() & { return std::get<I>(children); }

	template<std::size_t I>
	constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() {
		return detail::childIndexById<Key, Children...>();
	}

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) {
			return c;
		} else {
			return c.template at<Rest...>();
		}
	}

	// const 版本：容器作为 const 成员/临时对象时按路径只读访问
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() const & {
		constexpr std::size_t idx = childIndex<First>();
		const auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) {
			return c;
		} else {
			return c.template at<Rest...>();
		}
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 覆盖盒 ============

template<FixedString Id, class... Children>
struct Overlay {
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	float marginX = -1.0f, marginY = -1.0f;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).visible) return;
				const Size s = hintOf(child, Size{std::max(0.0f, avail.w - mx * 2.0f), 0.0f});
				w = std::max(w, s.w);
				h = std::max(h, s.h);
			};
			(one(c), ...);
		}, children);
		return Size{w + mx * 2.0f, h + my * 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const Vec2 saved = backend::GetCursorPos();
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		const Rect inner{r.x + mx, r.y + my, std::max(0.0f, r.w - mx * 2.0f), std::max(0.0f, r.h - my * 2.0f)};
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (widgetChrome(child).visible) drawWidget(child, inner);
			};
			(one(c), ...);
		}, children);
		backend::SetCursorPos(saved);
	}

	template<std::size_t I>
	constexpr decltype(auto) child() & { return std::get<I>(children); }

	template<std::size_t I>
	constexpr decltype(auto) child() const & { return std::get<I>(children); }

	template<FixedString Key>
	static consteval std::size_t childIndex() {
		return detail::childIndexById<Key, Children...>();
	}

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) {
			return c;
		} else {
			return c.template at<Rest...>();
		}
	}

	// const 版本：容器作为 const 成员/临时对象时按路径只读访问
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() const & {
		constexpr std::size_t idx = childIndex<First>();
		const auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) {
			return c;
		} else {
			return c.template at<Rest...>();
		}
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 控件树遍历（Qt 式两段式初始化） ============
//   setupTree：自顶向下 setup(ctx) —— 各组件按上下文把自己配好（含登记子窗口/服务）
//   readyTree：全部 setup 完成后 ready(ctx) —— 处理跨组件依赖（如状态栏取页标题）
// 容器带 children 元组时自动递归；组合组件在 setup/ready 里调用本函数继续往下即可。

template <class W, class Ctx>
void setupTree(W& w, Ctx& ctx) {
	if constexpr (requires { w.setup(ctx); }) w.setup(ctx);
	if constexpr (requires { w.children; }) {
		std::apply([&](auto&... child) { (setupTree(child, ctx), ...); }, w.children);
	}
}

template <class W, class Ctx>
void readyTree(W& w, Ctx& ctx) {
	if constexpr (requires { w.ready(ctx); }) w.ready(ctx);
	if constexpr (requires { w.children; }) {
		std::apply([&](auto&... child) { (readyTree(child, ctx), ...); }, w.children);
	}
}

// ============ 界面接入（Qt 式父子） ============
// 把复合界面的 root 接到宿主（主窗口/父组件）上。
// 挂到窗口上通常不用手写这一行——MainWindow::setContent(ui) 会代劳。

// 接入：登记 root 的父节点（宿主窗口/父组件）
template <class Root, class Host>
void attach(Root& root, Host& host) { setParent(root, &host); }

// ============ 动态层 ============
// 只有真正需要运行时增删/查找的控件才使用。
//
// AnyWidget = 拥有具体静态控件的类型擦除包装。
// RuntimeList = 动态垂直列表，具备：
//   · 渲染期 add 延迟（pending）
//   · remove 墓碑（不搬移正在遍历的 vector）
//   · findById 运行时查找
// 普通静态控件不携带这些能力。

class AnyWidget {
public:
	using HintFn = Size(*)(void*, const Size&);
	using PolicyFn = Policy(*)(void*);
	using DrawFn = void(*)(void*, const Rect&);
	using DestroyFn = void(*)(void*);

	AnyWidget() = default;
	AnyWidget(const AnyWidget&) = delete;
	AnyWidget& operator=(const AnyWidget&) = delete;

	AnyWidget(AnyWidget&& other) noexcept
		: obj_(std::exchange(other.obj_, nullptr)),
		  hintFn_(std::exchange(other.hintFn_, nullptr)),
		  policyFn_(std::exchange(other.policyFn_, nullptr)),
		  drawFn_(std::exchange(other.drawFn_, nullptr)),
		  destroyFn_(std::exchange(other.destroyFn_, nullptr)),
		  idname(std::move(other.idname)),
		  chromeSlot(std::move(other.chromeSlot)) {}   // 内嵌状态随对象迁移

	AnyWidget& operator=(AnyWidget&& other) noexcept {
		if (this != &other) {
			reset();
			obj_ = std::exchange(other.obj_, nullptr);
			hintFn_ = std::exchange(other.hintFn_, nullptr);
			policyFn_ = std::exchange(other.policyFn_, nullptr);
			drawFn_ = std::exchange(other.drawFn_, nullptr);
			destroyFn_ = std::exchange(other.destroyFn_, nullptr);
			idname = std::move(other.idname);
			chromeSlot = std::move(other.chromeSlot);   // 内嵌状态随对象迁移
		}
		return *this;
	}

	~AnyWidget() { reset(); }

	template<StaticWidget W>
	static AnyWidget own(std::unique_ptr<W> w) {
		AnyWidget a;
		if (!w) return a;
		a.obj_ = w.release();
		a.hintFn_ = [](void* p, const Size& s) -> Size {
			return hintOf(*static_cast<const W*>(p), s);
		};
		a.policyFn_ = [](void* p) -> Policy {
			return policyOf(*static_cast<const W*>(p));
		};
		a.drawFn_ = [](void* p, const Rect& r) {
			drawWidget(*static_cast<W*>(p), r);
		};
		a.destroyFn_ = [](void* p) { delete static_cast<W*>(p); };   // 状态随对象析构
		return a;
	}

	bool valid() const { return obj_ != nullptr; }

	Size hint(const Size& avail) const {
		return hintFn_ ? hintFn_(obj_, avail) : Size{0.0f, 0.0f};
	}

	Policy policy() const {
		return policyFn_ ? policyFn_(obj_) : Policy{};
	}

	void draw(const Rect& r) const {
		if (drawFn_) drawFn_(obj_, r);
	}

	std::string idname;
	ChromeSlot chromeSlot{};   // 内嵌状态槽（AnyWidget 自身也是控件）

private:
	void reset() {
		if (obj_) {
			if (destroyFn_) destroyFn_(obj_);   // 内层控件的状态回收在 destroyFn 里
		}
		obj_ = nullptr;
		hintFn_ = nullptr;
		policyFn_ = nullptr;
		drawFn_ = nullptr;
		destroyFn_ = nullptr;
	}

	void* obj_ = nullptr;
	HintFn hintFn_ = nullptr;
	PolicyFn policyFn_ = nullptr;
	DrawFn drawFn_ = nullptr;
	DestroyFn destroyFn_ = nullptr;
};

template<FixedString Id = FixedString<1>{}>
class RuntimeList {
public:
	static constexpr auto id = Id;

	std::string idname;

	float spacing = -1.0f;
	float marginX = -1.0f, marginY = -1.0f;

	// —— 运行时增删（渲染回调内安全）——
	void add(AnyWidget w) {
		if (!w.valid()) return;
		if (g_RenderDepth > 0) {
			pending_.push_back(std::move(w));
			return;
		}
		items_.push_back(std::make_unique<AnyWidget>(std::move(w)));
	}

	void removeAt(std::size_t index) {
		if (index >= items_.size() || !items_[index]) return;
		// 渲染期延迟销毁：回调里删除本行时对象可能仍在 drawWidget 栈上
		if (g_RenderDepth > 0) {
			retired_.push_back(std::move(items_[index]));
			return;
		}
		items_[index].reset();   // 墓碑：不搬移后续元素
	}

	void removeLast() {
		if (!items_.empty()) removeAt(items_.size() - 1);
	}

	void clear() {
		if (g_RenderDepth > 0) {
			for (auto& slot : items_) {
				if (slot) retired_.push_back(std::move(slot));
			}
			pending_.clear();          // 未提交的项没人引用，可直接销毁
			clearPending_ = true;      // items_ 的 null 槽在帧末统一收掉
			return;
		}
		items_.clear();
		pending_.clear();
		retired_.clear();
	}

	void compact() {
		items_.erase(
			std::remove(items_.begin(), items_.end(), nullptr),
			items_.end());
	}

	AnyWidget* findById(std::string_view want) {
		if (g_RenderDepth == 0) compact();
		for (auto& slot : items_) {
			if (slot && slot->idname == want) return slot.get();
		}
		return nullptr;
	}

	const AnyWidget* findById(std::string_view want) const {
		for (auto& slot : items_) {
			if (slot && slot->idname == want) return slot.get();
		}
		return nullptr;
	}

	std::size_t size() const {
		std::size_t n = 0;
		for (auto& slot : items_) if (slot) ++n;
		return n + pending_.size();
	}

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		flushPending();
		const float mx = detailMarginX(), my = detailMarginY();
		const float innerW = std::max(0.0f, avail.w - mx * 2.0f);

		float h = 0.0f, w = 0.0f;
		std::size_t n = 0;
		for (auto& slot : items_) {
			if (!slot) continue;
			const Size s = slot->hint(Size{innerW, 0.0f});
			h += s.h;
			w = std::max(w, s.w);
			++n;
		}
		for (auto& p : pending_) {
			const Size s = p.hint(Size{innerW, 0.0f});
			h += s.h;
			w = std::max(w, s.w);
			++n;
		}
		const float sp = detailSpacingY();
		if (n > 1) h += sp * static_cast<float>(n - 1);
		return Size{w + mx * 2.0f, h + my * 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (g_RenderDepth == 0) retired_.clear();   // 上一帧的延迟销毁对象此时已无引用
		detail::RenderScope scope;
		flushPending();

		const Vec2 saved = backend::GetCursorPos();
		const float mx = detailMarginX(), my = detailMarginY();
		const float sp = detailSpacingY();
		const float innerW = std::max(0.0f, r.w - mx * 2.0f);

		float y = r.y + my;
		for (auto& slot : items_) {
			if (!slot) continue;
			const Size hs = slot->hint(Size{innerW, 0.0f});
			const Rect cr{r.x + mx, y, innerW, hs.h};
			slot->draw(cr);
			y += hs.h + sp;
		}

		backend::SetCursorPos(saved);
		if (clearPending_) {          // 渲染期 clear() 的收尾
			items_.clear();
			clearPending_ = false;
		}
		if (g_RenderDepth == 1) retired_.clear();   // 最外层：此时所有子绘制栈已返回
	}

	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	void flushPending() const {
		for (auto& p : pending_) {
			if (p.valid()) items_.push_back(std::make_unique<AnyWidget>(std::move(p)));
		}
		pending_.clear();
	}

	float detailSpacingY() const { return spacing >= 0.0f ? spacing : backend::Style().itemSpacing.y; }
	float detailMarginX() const { return marginX >= 0.0f ? marginX : backend::Style().windowPadding.x; }
	float detailMarginY() const { return marginY >= 0.0f ? marginY : backend::Style().windowPadding.y; }

	mutable std::vector<std::unique_ptr<AnyWidget>> items_;
	mutable std::vector<AnyWidget> pending_;
	std::vector<std::unique_ptr<AnyWidget>> retired_;   // 渲染期删除的条目，帧末释放
	bool clearPending_ = false;
};

// ============ RuntimeTabs：动态页签容器 ============

template<FixedString Id = FixedString<1>{}>
class RuntimeTabs {
public:
	static constexpr auto id = Id;

	std::string idname;
	TabBarFlags flags = 0;
	std::string closeRequest;

	void add(std::string title, AnyWidget w, TabItemFlags itemFlags = 0) {
		if (!w.valid()) return;
		Entry e;
		e.title = std::move(title);
		e.flags = itemFlags;
		e.widget = std::move(w);
		if (g_RenderDepth > 0) {
			pending_.push_back(std::move(e));
			return;
		}
		items_.push_back(std::make_unique<Entry>(std::move(e)));
	}

	void removeAt(std::size_t index) {
		if (index >= items_.size() || !items_[index]) return;
		closeRequest = items_[index]->title;
		if (g_RenderDepth > 0) {
			retired_.push_back(std::move(items_[index]));   // 渲染期延迟销毁
			return;
		}
		items_[index].reset();
	}

	void removeLast() {
		if (!items_.empty()) removeAt(items_.size() - 1);
	}

	void clear() {
		if (g_RenderDepth > 0) {
			for (auto& slot : items_) if (slot) retired_.push_back(std::move(slot));
			pending_.clear();
			clearPending_ = true;
			return;
		}
		items_.clear();
		pending_.clear();
		retired_.clear();
	}

	void compact() {
		items_.erase(std::remove(items_.begin(), items_.end(), nullptr), items_.end());
	}

	AnyWidget* findById(std::string_view want) {
		if (g_RenderDepth == 0) compact();
		for (auto& slot : items_) {
			if (slot && (slot->widget.idname == want || slot->title == want)) return &slot->widget;
		}
		return nullptr;
	}

	std::size_t size() const {
		std::size_t n = 0;
		for (auto& slot : items_) if (slot) ++n;
		return n + pending_.size();
	}

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		flushPending();
		float w = 0.0f, h = 0.0f;
		for (auto& slot : items_) {
			if (!slot) continue;
			const Size s = slot->widget.hint(avail);
			w = std::max(w, s.w);
			h = std::max(h, s.h);
		}
		for (auto& e : pending_) {
			const Size s = e.widget.hint(avail);
			w = std::max(w, s.w);
			h = std::max(h, s.h);
		}
		return Size{w, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (g_RenderDepth == 0) retired_.clear();
		detail::RenderScope scope;
		flushPending();
		const std::string_view tid = idname.empty() ? std::string_view(id.data, id.size) : std::string_view(idname);
		if (backend::BeginTabBar(tid, flags)) {
			if (!closeRequest.empty()) {
				backend::SetTabItemClosed(closeRequest);
				closeRequest.clear();
			}
			int tabSeq = 0;
			for (auto& slot : items_) {
				if (!slot) continue;
				// 页签身份：优先 idname，否则用稳定序号（标题可能重复，不能拿标题当后端 ID）
				if (slot->widget.idname.empty()) backend::PushID(tabSeq);
				else backend::PushID(std::string_view(slot->widget.idname));
				// 页签按标题自然宽（默认会拉满整条）
				backend::SetNextItemWidth(detail::cachedTextSize(slot->title).x
					+ backend::Style().framePadding.x * 2.0f + 12.0f);
				if (backend::BeginTabItem(slot->title, slot->flags)) {
					// 用页签条之后的当前光标作为内容起点（直接传页签栏矩形会画重叠）
					const Vec2 p = backend::GetCursorPos();
					const Vec2 av = backend::GetContentRegionAvail();
					slot->widget.draw(Rect{p.x, p.y,
						std::max(0.0f, av.x), std::max(0.0f, av.y)});
					backend::EndTabItem();
				}
				backend::PopID();
				++tabSeq;
			}
			backend::EndTabBar();
		}
		if (clearPending_) {
			items_.clear();
			clearPending_ = false;
		}
		if (g_RenderDepth == 1) retired_.clear();
	}

	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	struct Entry {
		std::string title;
		TabItemFlags flags = 0;
		AnyWidget widget;
	};

	void flushPending() const {
		for (auto& e : pending_) {
			if (e.widget.valid()) items_.push_back(std::make_unique<Entry>(std::move(e)));
		}
		pending_.clear();
	}

	mutable std::vector<std::unique_ptr<Entry>> items_;
	mutable std::vector<Entry> pending_;
	std::vector<std::unique_ptr<Entry>> retired_;   // 渲染期关闭的页签，帧末释放
	bool clearPending_ = false;
};

// ============ RuntimeGrid：动态网格容器 ============

template<FixedString Id = FixedString<1>{}>
class RuntimeGrid {
public:
	static constexpr auto id = Id;

	std::string idname;

	int cols = 3;
	float spacing = -1.0f;
	float marginX = -1.0f, marginY = -1.0f;

	void add(AnyWidget w) {
		if (!w.valid()) return;
		if (g_RenderDepth > 0) {
			pending_.push_back(std::move(w));
			return;
		}
		items_.push_back(std::make_unique<AnyWidget>(std::move(w)));
	}

	void removeAt(std::size_t index) {
		if (index >= items_.size() || !items_[index]) return;
		if (g_RenderDepth > 0) {
			retired_.push_back(std::move(items_[index]));   // 渲染期延迟销毁
			return;
		}
		items_[index].reset();
	}

	void removeLast() {
		if (!items_.empty()) removeAt(items_.size() - 1);
	}

	void clear() {
		if (g_RenderDepth > 0) {
			for (auto& slot : items_) if (slot) retired_.push_back(std::move(slot));
			pending_.clear();
			clearPending_ = true;
			return;
		}
		items_.clear();
		pending_.clear();
		retired_.clear();
	}

	void compact() {
		items_.erase(std::remove(items_.begin(), items_.end(), nullptr), items_.end());
	}

	AnyWidget* findById(std::string_view want) {
		if (g_RenderDepth == 0) compact();
		for (auto& slot : items_) {
			if (slot && slot->idname == want) return slot.get();
		}
		return nullptr;
	}

	std::size_t size() const {
		std::size_t n = 0;
		for (auto& slot : items_) if (slot) ++n;
		return n + pending_.size();
	}

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		flushPending();
		const float mx = detailMarginX(), my = detailMarginY();
		const float spx = detailSpacingX(), spy = detailSpacingY();
		const int c = std::max(1, cols);

		std::size_t n = 0;
		float maxW = 0.0f;
		std::vector<float>& rowH = rowHintScratch_;   // 复用容量：稳态零分配
		rowH.clear();
		float curRowH = 0.0f;

		auto feed = [&](const AnyWidget& w) {
			const Size s = w.hint(Size{avail.w > 0.0f ? avail.w : 0.0f, 0.0f});
			maxW = std::max(maxW, s.w);
			curRowH = std::max(curRowH, s.h);
			if (++n % static_cast<std::size_t>(c) == 0) {
				rowH.push_back(curRowH);
				curRowH = 0.0f;
			}
		};

		for (auto& slot : items_) if (slot) feed(*slot);
		for (auto& p : pending_) feed(p);

		if (n % static_cast<std::size_t>(c) != 0) rowH.push_back(curRowH);

		float h = 0.0f;
		for (float v : rowH) h += v;
		if (rowH.size() > 1) h += spy * static_cast<float>(rowH.size() - 1);

		const std::size_t firstRow = std::min<std::size_t>(n, static_cast<std::size_t>(c));
		const float w = firstRow == 0
			? 0.0f
			: maxW * static_cast<float>(firstRow) + spx * static_cast<float>(firstRow - 1);
		return Size{w + mx * 2.0f, h + my * 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (g_RenderDepth == 0) retired_.clear();
		detail::RenderScope scope;
		flushPending();

		const Vec2 saved = backend::GetCursorPos();
		const float mx = detailMarginX(), my = detailMarginY();
		const float spx = detailSpacingX(), spy = detailSpacingY();
		const float innerW = std::max(0.0f, r.w - mx * 2.0f);
		const int c = std::max(1, cols);
		const float colW = innerW > 0.0f
			? (innerW - spx * static_cast<float>(c - 1)) / static_cast<float>(c)
			: 0.0f;

		std::size_t ri = 0, ci = 0, seen = 0;
		std::vector<float>& rowHeights = rowDrawScratch_;   // 复用容量：稳态零分配
		rowHeights.clear();
		float rowH = 0.0f;
		for (auto& slot : items_) {
			if (!slot) continue;
			const Size s = slot->hint(Size{colW, 0.0f});
			rowH = std::max(rowH, s.h);
			++seen;
			if (++ci >= static_cast<std::size_t>(c)) {
				rowHeights.push_back(rowH);
				rowH = 0.0f;
				ci = 0;
			}
		}
		if (ci != 0 && seen != 0) rowHeights.push_back(rowH);

		ci = 0;
		ri = 0;
		float rowY = r.y + my;   // 行首 y 随行推进累计，不再对每格做 O(rows²) 前缀求和
		for (auto& slot : items_) {
			if (!slot) continue;
			const float h = rowHeights[ri];
			const float x = r.x + mx + static_cast<float>(ci) * (colW + spx);
			slot->draw(Rect{x, rowY, colW, h});
			if (++ci >= static_cast<std::size_t>(c)) {
				ci = 0;
				rowY += rowHeights[ri] + spy;
				++ri;
			}
		}

		backend::SetCursorPos(saved);
		if (clearPending_) {
			items_.clear();
			clearPending_ = false;
		}
		if (g_RenderDepth == 1) retired_.clear();
	}

	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	void flushPending() const {
		for (auto& p : pending_) {
			if (p.valid()) items_.push_back(std::make_unique<AnyWidget>(std::move(p)));
		}
		pending_.clear();
	}

	float detailSpacingX() const { return spacing >= 0.0f ? spacing : backend::Style().itemSpacing.x; }
	float detailSpacingY() const { return spacing >= 0.0f ? spacing : backend::Style().itemSpacing.y; }
	float detailMarginX() const { return marginX >= 0.0f ? marginX : backend::Style().windowPadding.x; }
	float detailMarginY() const { return marginY >= 0.0f ? marginY : backend::Style().windowPadding.y; }

	mutable std::vector<std::unique_ptr<AnyWidget>> items_;
	mutable std::vector<AnyWidget> pending_;
	std::vector<std::unique_ptr<AnyWidget>> retired_;   // 渲染期删除的条目，帧末释放
	bool clearPending_ = false;
	mutable std::vector<float> rowHintScratch_;   // hint 度量行高复用
	mutable std::vector<float> rowDrawScratch_;   // draw 行高复用
};

// ============ 原生 Begin/End 作用域容器 ============
// 内容仍是 wg2 静态控件树，不退回裸后端调用。

template<FixedString Id, class... Children>
struct ComboBox {
	static constexpr auto id = Id;
	std::tuple<Children...> children;
	std::string name;
	std::string preview;
	std::function<std::string()> previewFn;
	ComboFlags flags = 0;

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 220.0f, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		const std::string_view label = name.empty() ? std::string_view(id.data, id.size) : std::string_view(name);
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, label));
		if (previewFn) preview = previewFn();
		if (!backend::BeginCombo(label, preview, flags)) return;
		detail::drawFlowChildren(children);
		backend::EndCombo();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }
	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::childIndexById<Key, Children...>(); }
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
struct ListBoxScope {
	static constexpr auto id = Id;
	std::tuple<Children...> children;
	std::string name;
	Vec2 size{0.0f, 0.0f};       // 非零值覆盖布局 hint；负值保留原生对齐语义

	Size hint(const Size& avail) const {
		const Size content = detail::flowChildrenHint(children, avail);
		const float w = size.x != 0.0f ? size.x : (avail.w > 0.0f ? avail.w : std::max(220.0f, content.w));
		const float h = size.y != 0.0f ? size.y : content.h + backend::Style().windowPadding.y * 2.0f;
		return Size{w, h};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		const std::string_view label = name.empty() ? std::string_view(id.data, id.size) : std::string_view(name);
		const Vec2 sz{r.w != 0.0f ? r.w : size.x, r.h != 0.0f ? r.h : size.y};
		if (!backend::BeginListBox(label, sz)) return;
		detail::drawFlowChildren(children);
		backend::EndListBox();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }
	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::childIndexById<Key, Children...>(); }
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
struct WindowMenuBar {
	static constexpr auto id = Id;
	std::tuple<Children...> children;

	Size hint(const Size& avail) const { return Size{avail.w, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		// 宿主 Begin() 必须带 winflags::MenuBar。
		if (!backend::BeginMenuBar()) return;
		detail::drawFlowChildren(children);
		backend::EndMenuBar();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }
	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::childIndexById<Key, Children...>(); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		constexpr std::size_t idx = childIndex<First>();
		auto& c = std::get<idx>(children);
		if constexpr (sizeof...(Rest) == 0) return c;
		else return c.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 富内容 Tooltip。默认跟随前一个 item；forPreviousItem=false 时用 BeginTooltip，
// 可由 when 控制显隐（空回调表示每次提交都显示）。
template<FixedString Id, class Child>
struct RichTooltip {
	static constexpr auto id = Id;
	Child child;
	bool forPreviousItem = true;
	std::function<bool()> when;

	Size hint(const Size&) const { return Size{}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) {
		bool open = false;
		if (forPreviousItem) {
			open = backend::BeginItemTooltip();
		}
		else {
			if (when && !when()) return;
			open = backend::BeginTooltip();
		}
		if (!open) return;
		drawFlow(child);
		backend::EndTooltip();
	}

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: RichTooltip child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
