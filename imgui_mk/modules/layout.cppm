export module mkui:layout;
import std;
import :types;
import :backend;
import :widget;

// Mk::wg2 布局分区：静态容器、动态容器、控件树遍历/挂载与原生作用域容器。
//
//   · static_layout：VBox / HBox / Grid / Wrap / Overlay 静态容器与两遍布局求解器
//   · dynamic：AnyWidget 类型擦除，RuntimeList / RuntimeTabs / RuntimeGrid 动态容器
//   · widgets/scopes：ComboBox / ListBoxScope / WindowMenuBar / RichTooltip 原生 Begin/End 作用域
//
// 所有后端调用都经 backend:: 同名入口；本分区公开签名不出现任何后端原生类型。

export namespace Mk::wg2 {

// ============ 窗口级布局公开类型 ============
//
// 窗口的内容槽持有控件根和放置参数，业务通过 View 借用当前内容。
// 直接子项按登记顺序参与布局，位置和内容的有效期见 docs/mkui-design.md#layout-changes。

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
	constexpr bool operator==(const Axis&) const = default;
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
	constexpr bool operator==(const Placement&) const = default;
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
	it.mn = std::min(it.mn, it.mx);
	it.hint = std::clamp(it.hint, it.mn, it.mx);

	const Policy::Kind kind = axis ? p.h : p.v;
	it.stretch = stretch;
	it.shrinkPriority = ov.shrinkPriority;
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
	it.crossMin = std::min(it.crossMin, it.crossMax);
	it.cross = std::clamp(it.cross, it.crossMin, it.crossMax);
	if (it.crossFixed >= 0) it.crossFixed = it.cross;
	return it;
}

// 可见序列与测量同时生成。绘制回调即使改变其他子项的显隐，也不会错用已分配的轨道。
template<class... Cs>
std::size_t collectItems(const std::tuple<Cs...>& children, bool axis, float cross,
	std::array<LayoutItem, sizeof...(Cs)>& out, bool* included = nullptr) {
	std::size_t count = 0;
	auto collect = [&](const auto& child) {
		const auto& st = widgetChrome(child);
		const bool show = st.shown();
		if (included) *included++ = show;
		if (!show) return;
		const Size hint = hintOf(child, Size{axis ? 0.f : cross, axis ? cross : 0.f});
		out[count++] = makeLayoutItemCore(hint, policyOf(child), st.stretch, st.sizeOrEmpty(), axis);
	};
	std::apply([&](const auto&... c) { (collect(c), ...); }, children);
	return count;
}

// 行列求解器：接受任意连续容器（静态容器用栈数组、窗口用自己的缓冲区）。
inline float solveRow(std::span<const LayoutItem> items, std::size_t count, float room,
	std::span<float> out) {
	double used = 0;
	int priority = std::numeric_limits<int>::min();
	for (std::size_t i = 0; i < count; ++i) {
		const auto& item = items[i];
		out[i] = std::clamp(item.hint, item.mn, item.mx);
		used += out[i];
		if (item.canShrink) priority = std::max(priority, item.shrinkPriority);
	}
	if (used > room) {
		double deficit = used - room;
		// 默认单组仍按容量同比例扣减。无需排序或改变绘制顺序。
		while (deficit > 0) {
			double capacity = 0;
			int next = std::numeric_limits<int>::min();
			bool more = false;
			for (std::size_t i = 0; i < count; ++i) {
				const auto& item = items[i];
				if (!item.canShrink) continue;
				if (item.shrinkPriority == priority) capacity += out[i] - item.mn;
				if (item.shrinkPriority < priority) {
					next = std::max(next, item.shrinkPriority);
					more = true;
				}
			}
			if (capacity > 0) {
				const double ratio = std::min(1.0, deficit / capacity);
				for (std::size_t i = 0; i < count; ++i)
					if (items[i].canShrink && items[i].shrinkPriority == priority)
						out[i] = std::max(items[i].mn, float(out[i] - (out[i] - items[i].mn) * ratio));
				deficit -= capacity;
			}
			if (!more) break;
			priority = next;
		}
		return float(std::max(0.0, deficit));
	}

	// 每轮耗尽余量或至少有一个条目触顶，触顶项不再参与下一轮分配。
	double remaining = room - used;
	for (int tier = 0; tier < 3 && remaining > 0; ++tier) {
		auto weight = [&](std::size_t i) -> double {
			const auto& item = items[i];
			if (!item.canGrow || out[i] >= item.mx) return 0;
			if (tier == 0) return std::max(0.f, item.stretch);
			if (tier == 1) return item.wantsExpand ? 1 : 0;
			return 1;
		};
		while (remaining > 0) {
			double total = 0;
			for (std::size_t i = 0; i < count; ++i) total += weight(i);
			if (total <= 0) break;
			const double unit = remaining / total;
			double excess = 0;
			for (std::size_t i = 0; i < count; ++i) {
				const double share = unit * weight(i);
				if (!share) continue;
				const double desired = out[i] + share;
				out[i] = float(std::min(desired, double(items[i].mx)));
				if (desired > items[i].mx) excess += desired - items[i].mx;
			}
			remaining = excess;
		}
	}
	return 0.f;
}

// 输入按值比较，包含动态测量、可见项顺序与主轴约束。命中时仍提交所有交互项。
class TrackCache {
	std::vector<LayoutItem> previous_;
	std::vector<float> tracks_;
	float room_ = 0;
	float deficit_{};
public:
	float deficit() const { return deficit_; }
	std::span<const float> solve(std::span<const LayoutItem> items, float room) {
		if (room != room_ || !std::ranges::equal(items, previous_)) {
			tracks_.resize(items.size());
			previous_.assign(items.begin(), items.end());
			deficit_ = solveRow(items, items.size(), room, tracks_);
			room_ = room;
		}
		return tracks_;
	}
};

template<class W, FixedString Key>
consteval bool childIdMatches() {
	if constexpr (requires { W::id; }) {
		return fixed_equal<W::id, Key>();
	} else {
		return false;
	}
}

template<FixedString Key, class W>
consteval std::size_t matchesIn() {
	constexpr std::size_t own = childIdMatches<W, Key>() ? 1 : 0;
	if constexpr (requires(W& w) { w.panelObject(); }) return own;
	else if constexpr (requires(W& w) { std::tuple_size<decltype(w.children)>::value; })
		return own + []<class... C>(std::tuple<C...>*) {
			return (matchesIn<Key, C>() + ... + 0);
		}(static_cast<decltype(std::declval<W&>().children)*>(nullptr));
	else if constexpr (requires(W& w) { w.child.chromeSlot; })
		return own + matchesIn<Key, decltype(std::declval<W&>().child)>();
	else return own;
}

template<FixedString Key, class W, bool Root = false>
decltype(auto) findStatic(W& w) {
	if constexpr (!Root && childIdMatches<W, Key>()) return accessNode(w);
	else if constexpr (requires { std::tuple_size<decltype(w.children)>::value; }) {
		constexpr auto index = []<class... C>(std::tuple<C...>*) {
			static_assert((matchesIn<Key, C>() + ... + 0) == 1, "MKUI: expected a unique static descendant");
			std::size_t i = 0;
			((matchesIn<Key, C>() != 0 || (++i, false)) || ...);
			return i;
		}(static_cast<decltype(w.children)*>(nullptr));
		return findStatic<Key>(std::get<index>(w.children));
	} else if constexpr (requires { w.child; }) return findStatic<Key>(w.child);
	else static_assert(sizeof(W) == 0, "MKUI: unknown descendant");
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
// 布局算法借用节点地址。窗口槽独占根的存储，读区结束后才允许释放。
// 控件状态仍保存在控件自身的 ChromeSlot 里，地址稳定，因此身份独立于数组下标。
namespace detail {
// 挂载失败时只撤回成功登记的链接。卸载无需再次调用业务访问函数。
struct TreeBinding {
	struct Entry { void* object; void (*release)(void*) noexcept; Chrome* chrome{}; };
	void invalidateWeak() noexcept {
		for (auto& e : entries) if (e.chrome) e.chrome->invalidateWeak();
	}
	std::vector<Entry> entries;
	void reset() noexcept {
		while (!entries.empty()) {
			auto entry = entries.back();
			entries.pop_back();
			entry.release(entry.object);
		}
	}

	template<class Storage>
	void bind(Storage& storage, Mk::WindowCore* owner, Chrome* parent, Chrome**& tail) {
		auto& node = widgetRef(storage);
		using W = std::remove_reference_t<decltype(node)>;
		if constexpr (HasChromeSlot<W>) {
			auto& link = widgetChrome(node);
			if (link.object) throw std::invalid_argument("MKUI: widget already mounted");
			entries.push_back({&node, [](void* p) noexcept {
				auto& w = *static_cast<W*>(p);
				auto& st = widgetChrome(w);
				if constexpr (requires { typename W::DynamicContainer; }) w.disconnectChildren();
				if constexpr (requires { w.bindProperties(PropertyLink{nullptr}); }) w.bindProperties(PropertyLink{nullptr});
				st.invalidateWeak();
				if constexpr (requires { w.enabled.bind(nullptr); w.visible.bind(nullptr); }) {
					w.enabled.bind(nullptr);
					w.visible.bind(nullptr);
				}
				st.releaseInput();
				st.consumeChange();
				st.owner = nullptr;
				st.object = nullptr;
				st.first = st.next = st.parent = nullptr;
				st.hintCache.valid = false;
				st.focusRequest = st.focused = false;
				if constexpr (requires { w.detachResource(); }) w.detachResource();
			}, &link});
			if constexpr (requires { node.bindProperties(PropertyLink{&link}); }) node.bindProperties(PropertyLink{&link});
			if constexpr (requires { node.enabled.bind(&link); node.visible.bind(&link); }) {
				node.enabled.bind(&link);
				node.visible.bind(&link);
			}
			link.owner = owner;
			link.object = &node;
			link.parent = parent;
			if (tail) *tail = &link;
			tail = &link.next;
			if constexpr (requires { typename W::DynamicContainer; }) node.connectChildren(link);
			auto** childTail = &link.first;
			visitChildren(node, [&](auto& child) { bind(child, owner, &link, childTail); });
		} else {
			visitChildren(node, [&](auto& child) { bind(child, owner, parent, tail); });
		}
		if constexpr (requires { node.activatePanel(owner); }) node.activatePanel(owner);
		if constexpr (requires { typename W::FrameworkPage; }) {
			if constexpr (requires { node.releasePage(); }) {
				// 先预留清理记录的空间，装配未成功时不调用卸载钩子。
				entries.push_back({&node, [](void* p) noexcept { static_cast<W*>(p)->releasePage(); }});
				try { node.assemblePage(); }
				catch (...) { entries.pop_back(); throw; }
			} else node.assemblePage();
		}
	}
};
} // namespace detail

namespace detail {
// 唯一持有者是布局槽（或正在退出的读区）。视图仅保存弱引用。
struct LayoutContent {
	std::shared_ptr<void> root;
	std::string_view name;
	bool live = true;
};
}

struct BorrowedWidget {
	void* object = nullptr;
	void (*bindFn)(void*, Mk::WindowCore*, detail::TreeBinding&) = nullptr;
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
		b.bindFn = [](void* p, Mk::WindowCore* owner, detail::TreeBinding& binding) {
			Chrome** tail = nullptr;
			try { binding.bind(*static_cast<T*>(p), owner, nullptr, tail); }
			catch (...) { binding.reset(); throw; }
		};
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

template<FixedString Id, class R, class Bases, class... Children>
struct BasicVBoxStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicVBoxStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Column;
	bool stableHint() const { return true; }
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	Property<float, Dirty::MeasureLayout> spacing{-1.f}, marginX{-1.f}, marginY{-1.f};
	void bindProperties(detail::PropertyLink link) { link(spacing, marginX, marginY); }

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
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
		std::array<bool, sizeof...(Children)> included{};
		std::size_t source = 0;
		const std::size_t n = detail::collectItems(children, false, innerW, items, included.data());
		// 子项之间还要插入 sp 间距：先扣掉再求解，否则最后一子项整体溢出 (n-1)*sp
		const float gaps = n > 1 ? sp * static_cast<float>(n - 1) : 0.0f;
		const auto tracks = trackCache.solve(std::span(items).first(n), r.h - 2 * my - gaps);
		if (detail::trace) detail::trace->deficit({0, trackCache.deficit()});

		std::size_t vi = 0;
		float y = r.y + my;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (!included[source++]) return;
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

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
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
	EnabledFlag enabled;
	VisibleFlag visible;
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
	detail::TrackCache trackCache;
	float mainAxisDeficit() const { return trackCache.deficit(); }
};

template<FixedString Id, class R, class... Children>
using BasicVBox = BasicVBoxStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using VBox = BasicVBox<Id, void, Children...>;

// 只求解，不重建控件。宽度决定方向，分配宽度后才测量所需高度。
struct SplitOptions {
	float gap{};
	float firstFraction = .5f, firstStackedFraction = .5f;
	Size firstMinimum{}, secondMinimum{};
};

struct SplitResult {
	bool horizontal{};
	Rect first{}, second{};
	Size firstHint{}, secondHint{};
	Size deficit{}; // 显式下限仍放不下，调用者可据此选择滚动或单栏切换。
};

template<class A, class B>
SplitResult responsiveSplit(Rect r, const A& first, const B& second, SplitOptions options = {}) {
	const float gap = std::max(0.f, options.gap);
	const auto minimum = [](const auto& child, Size requested) {
		const auto item = detail::makeLayoutItemCore({}, policyOf(child), 0,
			widgetChrome(child).sizeOrEmpty(), true);
		return Size{std::max(requested.w, item.mn),
			std::max(requested.h, std::max(item.crossFixed, item.crossMin))};
	};
	const Size a = minimum(first, options.firstMinimum), b = minimum(second, options.secondMinimum);
	const bool horizontal = r.w >= a.w + gap + b.w;
	const float room = std::max(0.f, (horizontal ? r.w : r.h) - gap);
	const float low = horizontal ? a.w : a.h;
	const float high = room - (horizontal ? b.w : b.h);
	const float portion = room * std::clamp(horizontal ? options.firstFraction : options.firstStackedFraction, 0.f, 1.f);
	const float extent = high >= low ? std::clamp(portion, low, high) : portion;
	const float width = std::max(0.f, r.w), height = std::max(0.f, r.h);
	const Rect x{r.x, r.y, horizontal ? extent : width, horizontal ? height : extent};
	const Rect y = horizontal ? Rect{r.x + extent + gap, r.y, room - extent, height}
		: Rect{r.x, r.y + extent + gap, width, room - extent};
	const Size deficit{std::max(0.f, std::max(a.w, b.w) - width),
		std::max(0.f, (horizontal ? std::max(a.h, b.h) : a.h + gap + b.h) - height)};
	return {horizontal, x, y, hintOf(first, {x.w, 0}), hintOf(second, {y.w, 0}), deficit};
}

// ============ 水平盒 ============

template<FixedString Id, class R, class Bases, class... Children>
struct BasicHBoxStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicHBoxStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Row;
	bool stableHint() const { return true; }
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	Property<float, Dirty::MeasureLayout> spacing{-1.f}, marginX{-1.f}, marginY{-1.f};
	void bindProperties(detail::PropertyLink link) { link(spacing, marginX, marginY); }

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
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
		std::array<bool, sizeof...(Children)> included{};
		std::size_t source = 0;
		const std::size_t n = detail::collectItems(children, true, innerH, items, included.data());
		// 同上：列间距先扣除，避免末列被挤出容器右缘
		const float gaps = n > 1 ? sp * static_cast<float>(n - 1) : 0.0f;
		const auto tracks = trackCache.solve(std::span(items).first(n), r.w - 2 * mx - gaps);
		if (detail::trace) detail::trace->deficit({trackCache.deficit(), 0});

		std::size_t vi = 0;
		float x = r.x + mx;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (!included[source++]) return;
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

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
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
	EnabledFlag enabled;
	VisibleFlag visible;
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
	detail::TrackCache trackCache;
	float mainAxisDeficit() const { return trackCache.deficit(); }
};

template<FixedString Id, class R, class... Children>
using BasicHBox = BasicHBoxStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using HBox = BasicHBox<Id, void, Children...>;

// SplitH / SplitV：当前求解器已支持 stretch，语义与 HBox / VBox 相同。
template<FixedString Id, class... Children>
using SplitH = HBox<Id, Children...>;

template<FixedString Id, class... Children>
using SplitV = VBox<Id, Children...>;

// ============ 网格 ============

namespace detail {
// 两种网格都按实际列宽测量。只在绘制时保存各行高度，单独查询期望尺寸无需分配。
struct GridMetrics {
	std::size_t cols;
	float gapX, gapY, width;
	std::size_t count{};
	float widest{}, height{}, rowHeight{};

	GridMetrics(int columns, float inner, float x, float y)
		: cols(std::max(1, columns)), gapX(x), gapY(y) {
		if (cols > 1 && inner > 0) gapX = std::min(x, inner / float(cols - 1));
		width = std::max(0.f, (inner - gapX * float(cols - 1)) / float(cols));
	}

	void add(Size hint, const Policy& policy, const Chrome& chrome, std::span<float> rows) {
		const auto cell = makeLayoutItemCore(hint, policy, chrome.stretch, chrome.sizeOrEmpty(), true);
		widest = std::max(widest, cell.hint);
		if (count % cols == 0) {
			if (count) height += gapY;
			rowHeight = 0;
		}
		if (cell.cross > rowHeight) {
			height += cell.cross - rowHeight;
			rowHeight = cell.cross;
		}
		if (!rows.empty()) rows[count / cols] = rowHeight;
		++count;
	}

	Size size(float mx, float my) const {
		const auto used = std::min(cols, count);
		return {float(used) * widest + (used ? float(used - 1) * gapX : 0) + 2 * mx, height + 2 * my};
	}
};
} // namespace detail

template<FixedString Id, class R, class Bases, class... Children>
struct BasicGridStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicGridStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Grid;
	bool stableHint() const { return true; }
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	void bindProperties(detail::PropertyLink link) { link(cols, spacing, marginX, marginY); }
	Property<int, Dirty::MeasureLayout> cols{3};
	Property<float, Dirty::MeasureLayout> spacing{-1.0f};
	Property<float, Dirty::MeasureLayout> marginX{-1.0f};
	Property<float, Dirty::MeasureLayout> marginY{-1.0f};

private:
	detail::GridMetrics measure(float innerW, std::span<float> rows = {}, bool* included = nullptr) const {
		detail::GridMetrics grid(cols, innerW, detail::spacingX(spacing), detail::spacingY(spacing));
		auto visit = [&](const auto& child) {
			const auto& chrome = widgetChrome(child);
			const bool show = chrome.shown();
			if (included) *included++ = show;
			if (show) grid.add(hintOf(child, {grid.width, 0}), policyOf(child), chrome, rows);
		};
		std::apply([&](const auto&... child) { (visit(child), ...); }, children);
		return grid;
	}

public:
	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return {};
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		return measure(std::max(0.f, avail.w - 2 * mx)).size(mx, my);
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const Vec2 saved = backend::GetCursorPos();
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		std::array<float, sizeof...(Children)> rows{};
		std::array<bool, sizeof...(Children)> included{};
		const auto grid = measure(std::max(0.f, r.w - 2 * mx), rows, included.data());
		float y = r.y + my;
		std::size_t source{}, index{};
		auto drawCell = [&](auto& child) {
			if (!included[source++]) return;
			const auto row = index / grid.cols;
			const auto col = index % grid.cols;
			const auto x = r.x + mx + float(col) * (grid.width + grid.gapX);
			drawWidget(child, {x, y, grid.width, rows[row]});
			if (++index % grid.cols == 0) y += rows[row] + grid.gapY;
		};
		std::apply([&](auto&... child) { (drawCell(child), ...); }, children);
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

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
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
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R, class... Children>
using BasicGrid = BasicGridStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using Grid = BasicGrid<Id, void, Children...>;

// ============ 自动换行 ============

template<FixedString Id, class R, class Bases, class... Children>
struct BasicWrapStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicWrapStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Wrap;
	bool stableHint() const { return true; }
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	void bindProperties(detail::PropertyLink link) { link(spacing, marginX, marginY); }
	Property<float, Dirty::MeasureLayout> spacing{-1.0f};
	Property<float, Dirty::MeasureLayout> marginX{-1.0f};
	Property<float, Dirty::MeasureLayout> marginY{-1.0f};

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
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
		std::array<bool, sizeof...(Children)> included{};
		std::size_t source = 0;
		detail::collectItems(children, true, 0.0f, items, included.data());
		std::size_t vi = 0;
		float x = innerX, y = innerY, rowH = 0.0f;

		std::apply([&](auto&... child) {
			auto one = [&](auto& w) {
				if (!included[source++]) return;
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

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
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
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R, class... Children>
using BasicWrap = BasicWrapStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using Wrap = BasicWrap<Id, void, Children...>;

// ============ 覆盖盒 ============

template<FixedString Id, class R, class Bases, class... Children>
struct BasicOverlayStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicOverlayStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Overlay;
	bool stableHint() const { return true; }
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	void bindProperties(detail::PropertyLink link) { link(marginX, marginY); }
	Property<float, Dirty::MeasureLayout> marginX{-1.0f};
	Property<float, Dirty::MeasureLayout> marginY{-1.0f};

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
		const float mx = detail::marginX(marginX), my = detail::marginY(marginY);
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).shown()) return;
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
				if (widgetChrome(child).shown()) drawWidget(child, inner);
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

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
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
	EnabledFlag enabled;
	VisibleFlag visible;
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R, class... Children>
using BasicOverlay = BasicOverlayStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using Overlay = BasicOverlay<Id, void, Children...>;

// ============ 动态层 ============
// 只有真正需要运行时增删/查找的控件才使用。
//
// AnyWidget = 拥有具体静态控件的类型擦除包装。
// RuntimeList = 动态垂直列表，具备：
//   · 渲染期 add 延迟（pending）
//   · remove 墓碑（不搬移正在遍历的 vector）
//   · findById 运行时查找
// 普通静态控件不携带这些能力。

struct NodeId {
	std::uint32_t slot{};
	std::uint64_t generation{};
	bool operator==(const NodeId&) const = default;
	explicit operator bool() const { return generation != 0; }
};

namespace detail { class DynamicIndex; }

class AnyWidget {
	friend class detail::DynamicIndex;
	using Owner = std::unique_ptr<void, void(*)(void*)>;
	Owner storage_{nullptr, [](void*) {}};
	BorrowedWidget widget_;
	detail::TreeBinding binding_;
	NodeId id_;
	void requireDetached() const {
		// 索引持有包装对象地址，解绑记录持有底层对象地址。挂载期间两者都不能被替换。
		if (id_ || !binding_.entries.empty() || chromeSlot.chrome.object || (valid() && widget_.chrome().object))
			throw std::logic_error("MKUI: detach the widget before moving it");
	}
public:
	AnyWidget() = default;
	AnyWidget(const AnyWidget&) = delete;
	AnyWidget& operator=(const AnyWidget&) = delete;
	AnyWidget(AnyWidget&& other) { *this = std::move(other); }
	AnyWidget& operator=(AnyWidget&& other) {
		if (this == &other) return *this;
		requireDetached();
		other.requireDetached();
		idname = std::move(other.idname);
		chromeSlot = std::move(other.chromeSlot);
		auto previous = std::move(storage_);
		widget_ = std::exchange(other.widget_, {});
		storage_ = std::move(other.storage_);
		return *this;
	}
	~AnyWidget() { binding_.reset(); }

	template<StaticWidget W>
	static AnyWidget own(std::unique_ptr<W> w) {
		AnyWidget a;
		if (!w) return a;
		a.widget_ = BorrowedWidget::of(*w);
		a.storage_ = Owner(w.release(), [](void* p) { delete static_cast<W*>(p); });
		return a;
	}
	NodeId nodeId() const { return id_; }
	bool valid() const { return storage_ != nullptr; }
	// 类型擦除只改变访问方式，显隐、尺寸和失效仍归同一个已挂载的子节点。
	friend Chrome& widgetChrome(AnyWidget& w);
	friend Chrome& widgetChrome(const AnyWidget& w);
	Size hint(const Size& avail) const { return valid() ? widget_.hint(avail) : Size{}; }
	Policy policy() const { return valid() ? widget_.policy() : Policy{}; }
	void draw(const Rect& r) const {
		if (!valid()) return;
		backend::PushID(storage_.get());
		struct Scope { ~Scope() { backend::PopID(); } } scope;
		widget_.draw(r);
	}

	void bindProperties(detail::PropertyLink link) { link(idname); }
	Property<std::string, Dirty::Paint> idname;
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{};
};

inline Chrome& widgetChrome(AnyWidget& w) {
	return w.valid() ? w.widget_.chrome() : w.chromeSlot.chrome;
}
inline Chrome& widgetChrome(const AnyWidget& w) {
	return widgetChrome(const_cast<AnyWidget&>(w));
}

namespace detail {
// 动态子项拥有自己的解绑记录。撤销索引与释放控件分开，允许回调移除自身。
class DynamicIndex {
	static constexpr auto none = std::numeric_limits<std::uint32_t>::max();
	struct Slot {
		AnyWidget* item{};
		std::uint64_t generation{};
		std::uint32_t prev = none, next = none;
	};
	std::vector<Slot> slots_;
	std::uint32_t free_ = none, last_ = none;
	Chrome* parent_{};
	Chrome& chrome(std::uint32_t i) const { return slots_[i].item->widget_.chrome(); }
public:
	AnyWidget* find(NodeId id) const {
		if (!id || id.slot >= slots_.size()) return nullptr;
		const auto& s = slots_[id.slot];
		return s.generation == id.generation ? s.item : nullptr;
	}
	void connect(Chrome& parent) { parent_ = &parent; }
	void attach(AnyWidget& w) {
		if (!parent_) return;
		if (free_ == none) {
			slots_.emplace_back();
			free_ = static_cast<std::uint32_t>(slots_.size() - 1);
		}
		w.widget_.bindFn(w.widget_.object, parent_->owner, w.binding_);
		const auto index = free_;
		auto& slot = slots_[index];
		free_ = slot.next;
		slot.item = &w;
		slot.prev = last_;
		slot.next = none;
		w.id_ = {index, ++slot.generation};
		chrome(index).parent = parent_;
		w.bindProperties(PropertyLink{&chrome(index)});
		if (last_ == none) parent_->first = &chrome(index);
		else {
			slots_[last_].next = index;
			chrome(last_).next = &chrome(index);
		}
		last_ = index;
		parent_->invalidate(Dirty::Structure);
	}
	void unlink(AnyWidget& w) noexcept {
		const auto id = std::exchange(w.id_, {});
		if (!find(id)) return;
		w.bindProperties(PropertyLink{nullptr});
		auto& slot = slots_[id.slot];
		if (slot.prev == none) parent_->first = chrome(id.slot).next;
		else {
			slots_[slot.prev].next = slot.next;
			chrome(slot.prev).next = chrome(id.slot).next;
		}
		if (slot.next == none) last_ = slot.prev;
		else slots_[slot.next].prev = slot.prev;
		auto& link = chrome(id.slot);
		link.parent = link.next = nullptr;
		slot.item = nullptr;
		if (slot.generation != std::numeric_limits<std::uint64_t>::max()) {
			slot.next = free_;
			free_ = id.slot;
		}
		parent_->invalidate(Dirty::Structure);
	}
	void disconnect() noexcept {
		while (last_ != none) {
			auto& item = *slots_[last_].item;
			unlink(item);
			item.binding_.reset();
		}
		parent_ = nullptr;
	}
};

// 装配回调可能再次入队，先取出旧批次，整个装配过程不跨回调持有队列迭代器。
template<class T, class Append>
void flushDynamic(std::vector<std::unique_ptr<T>>& items,
		std::vector<std::pair<std::uint64_t, T>>& pending, std::uint64_t& clearEpoch, Append append) {
	if (clearEpoch && clearEpoch != RenderScope::epoch) {
		std::erase(items, nullptr);
		clearEpoch = 0;
	}
	if (pending.empty() || (g_RenderDepth && pending.front().first == RenderScope::epoch)) return;
	auto ready = std::exchange(pending, {});
	if (g_RenderDepth) {
		auto next = std::ranges::find_if(ready, [](const auto& p) { return p.first == RenderScope::epoch; });
		std::move(next, ready.end(), std::back_inserter(pending));
		ready.erase(next, ready.end());
	}
	for (auto& entry : ready) append(std::move(entry.second));
}
} // namespace detail

template<FixedString Id = FixedString<1>{}, class R = void>
class RuntimeList : public WidgetResource<R> {
public:
	using DynamicContainer = void;
	void connectChildren(Chrome& parent) {
		index_.connect(parent);
		for (auto& slot : items_) if (slot) index_.attach(*slot);
	}
	void disconnectChildren() noexcept {
		index_.disconnect();

	}
	AnyWidget* find(NodeId node) const { return index_.find(node); }
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(idname, spacing, marginX, marginY); }
	Property<std::string, Dirty::Paint> idname;

	Property<float, Dirty::MeasureLayout> spacing{-1.0f};
	Property<float, Dirty::MeasureLayout> marginX{-1.0f};
	Property<float, Dirty::MeasureLayout> marginY{-1.0f};

	// —— 运行时增删（渲染回调内安全）——
	void add(AnyWidget w) {
		if (!w.valid()) return;
		if (g_RenderDepth > 0 || !pending_.empty()) {
			pending_.emplace_back(g_RenderDepth ? detail::RenderScope::epoch : 0, std::move(w));
			chromeSlot.chrome.invalidate(Dirty::Structure);
			return;
		}
		append(std::move(w));
	}

	void removeAt(std::size_t index) {
		if (index >= items_.size() || !items_[index]) return;
		index_.unlink(*items_[index]);
		detail::RenderScope::remove(items_[index]);
	}

	void removeLast() {
		if (!pending_.empty()) { pending_.pop_back(); return; }
		for (auto i = items_.size(); i > 0; --i)
			if (items_[i - 1]) { removeAt(i - 1); return; }
	}

	void clear() {
		for (auto& slot : items_) if (slot) index_.unlink(*slot);
		pending_.clear();
		if (!g_RenderDepth) { items_.clear(); clearEpoch_ = 0; return; }
		for (auto& slot : items_) detail::RenderScope::remove(slot);
		clearEpoch_ = detail::RenderScope::epoch;
	}

	void compact() {
		if (g_RenderDepth) return;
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
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
		detail::RenderScope read;
		flushPending();
		const float mx = detailMarginX(), my = detailMarginY();
		const float innerW = std::max(0.0f, avail.w - mx * 2.0f);

		float h = 0.0f, w = 0.0f;
		std::size_t n = 0;
		for (auto& slot : items_) {
			if (!slot || !widgetChrome(*slot).shown()) continue;
			const Size s = slot->hint(Size{innerW, 0.0f});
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
		detail::RenderScope scope;
		flushPending();

		const Vec2 saved = backend::GetCursorPos();
		const float mx = detailMarginX(), my = detailMarginY();
		const float sp = detailSpacingY();
		const float innerW = std::max(0.0f, r.w - mx * 2.0f);

		// 先确定各行占用的空间。绘制回调移除后续行时，本帧保留空位。
		rows_.clear();
		for (std::size_t i = 0; i < items_.size(); ++i) {
			auto& slot = items_[i];
			if (!slot || !widgetChrome(*slot).shown()) continue;
			rows_.emplace_back(i, slot->hint(Size{innerW, 0.0f}).h);
		}
		float y = r.y + my;
		for (const auto [i, height] : rows_) {
			if (auto& slot = items_[i]) slot->draw({r.x + mx, y, innerW, height});
			y += height + sp;
		}
		backend::SetCursorPos(saved);
	}

	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	std::vector<std::pair<std::size_t, float>> rows_;
	mutable detail::DynamicIndex index_;
	void append(AnyWidget item) const {
		auto slot = std::make_unique<AnyWidget>(std::move(item));
		items_.push_back(std::move(slot));
		try { index_.attach(*items_.back()); }
		catch (...) { items_.pop_back(); throw; }
	}
	mutable std::uint64_t clearEpoch_{};
	void flushPending() const {
		detail::flushDynamic(items_, pending_, clearEpoch_, [this](auto item) { append(std::move(item)); });
	}

	float detailSpacingY() const { return spacing >= 0.0f ? spacing.get() : backend::Style().itemSpacing.y; }
	float detailMarginX() const { return marginX >= 0.0f ? marginX.get() : backend::Style().windowPadding.x; }
	float detailMarginY() const { return marginY >= 0.0f ? marginY.get() : backend::Style().windowPadding.y; }

	mutable std::vector<std::unique_ptr<AnyWidget>> items_;
	mutable std::vector<std::pair<std::uint64_t, AnyWidget>> pending_;

};

// ============ RuntimeTabs：动态页签容器 ============

template<FixedString Id = FixedString<1>{}, class R = void>
class RuntimeTabs : public WidgetResource<R> {
public:
	using DynamicContainer = void;
	void connectChildren(Chrome& parent) {
		index_.connect(parent);
		for (auto& slot : items_) if (slot) index_.attach(slot->widget);
	}
	void disconnectChildren() noexcept {
		index_.disconnect();

	}
	AnyWidget* find(NodeId node) const { return index_.find(node); }
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(idname, flags, closeRequest); }
	Property<std::string, Dirty::Paint> idname;
	Property<TabBarFlags, Dirty::Paint> flags{0};
	Property<std::string, Dirty::Layout> closeRequest;

	void add(std::string title, AnyWidget w, TabItemFlags itemFlags = 0) {
		if (!w.valid()) return;
		Entry e;
		e.title = std::move(title);
		e.flags = itemFlags;
		e.widget = std::move(w);
		if (g_RenderDepth > 0 || !pending_.empty()) {
			pending_.emplace_back(g_RenderDepth ? detail::RenderScope::epoch : 0, std::move(e));
			chromeSlot.chrome.invalidate(Dirty::Structure);
			return;
		}
		append(std::move(e));
	}

	void removeAt(std::size_t index) {
		if (index >= items_.size() || !items_[index]) return;
		index_.unlink(items_[index]->widget);
		closeRequest = items_[index]->title;
		detail::RenderScope::remove(items_[index]);
	}

	void removeLast() {
		if (!pending_.empty()) { pending_.pop_back(); return; }
		for (auto i = items_.size(); i > 0; --i)
			if (items_[i - 1]) { removeAt(i - 1); return; }
	}

	void clear() {
		for (auto& slot : items_) if (slot) index_.unlink(slot->widget);
		pending_.clear();
		if (!g_RenderDepth) { items_.clear(); clearEpoch_ = 0; return; }
		for (auto& slot : items_) detail::RenderScope::remove(slot);
		clearEpoch_ = detail::RenderScope::epoch;
	}

	void compact() {
		if (g_RenderDepth) return;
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
		if (!widgetChrome(*this).shown()) return Size{0.0f, 0.0f};
		detail::RenderScope read;
		flushPending();
		float w = 0.0f, h = 0.0f;
		for (auto& slot : items_) {
			if (!slot || !widgetChrome(slot->widget).shown()) continue;
			const Size s = slot->widget.hint(avail);
			w = std::max(w, s.w);
			h = std::max(h, s.h);
		}
		return Size{w, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		detail::RenderScope scope;
		flushPending();
		// 空页签条会让原生后端误判为持续显示，第一张重新出现的页要再等一帧。
		const auto first = std::ranges::find_if(items_, [](const auto& slot) {
			return slot && widgetChrome(slot->widget).shown();
		});
		if (first == items_.end()) {
			closeRequest.clear();
			return;
		}
		const std::string_view tid = idname.empty() ? std::string_view(id.data, id.size) : std::string_view(idname);
		if (backend::BeginTabBar(tid, flags)) {
			if (!closeRequest.empty()) {
				backend::SetTabItemClosed(closeRequest);
				closeRequest.clear();
			}
			bool active = false;
			for (auto it = first; it != items_.end(); ++it) {
				auto& slot = *it;
				if (!slot || !widgetChrome(slot->widget).shown()) continue;
				// 页签身份：优先 idname，否则用稳定序号（标题可能重复，不能拿标题当后端 ID）
				if (slot->widget.idname.empty()) backend::PushID(slot.get());
				else backend::PushID(std::string_view(slot->widget.idname));
				// 页签按标题自然宽（默认会拉满整条）
				backend::SetNextItemWidth(detail::cachedTextSize(slot->title).x
					+ backend::Style().framePadding.x * 2.0f + 12.0f);
				if (backend::BeginTabItem(slot->title, slot->flags)) {
					active = true;
					// 用页签条之后的当前光标作为内容起点（直接传页签栏矩形会画重叠）
					const Vec2 p = backend::GetCursorPos();
					const Vec2 av = backend::GetContentRegionAvail();
					slot->widget.draw(Rect{p.x, p.y,
						std::max(0.0f, av.x), std::max(0.0f, av.y)});
					backend::EndTabItem();
				}
				backend::PopID();
			}
			backend::EndTabBar();
			if (!active) requestFrame();
		}

	}

	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	struct Entry {
		std::string title;
		TabItemFlags flags = 0;
		AnyWidget widget;
	};

	mutable detail::DynamicIndex index_;
	void append(Entry item) const {
		auto slot = std::make_unique<Entry>(std::move(item));
		items_.push_back(std::move(slot));
		try { index_.attach(items_.back()->widget); }
		catch (...) { items_.pop_back(); throw; }
	}
	mutable std::uint64_t clearEpoch_{};
	void flushPending() const {
		detail::flushDynamic(items_, pending_, clearEpoch_, [this](auto item) { append(std::move(item)); });
	}

	mutable std::vector<std::unique_ptr<Entry>> items_;
	mutable std::vector<std::pair<std::uint64_t, Entry>> pending_;

};

// ============ RuntimeGrid：动态网格容器 ============

template<FixedString Id = FixedString<1>{}, class R = void>
class RuntimeGrid : public WidgetResource<R> {
public:
	using DynamicContainer = void;
	void connectChildren(Chrome& parent) {
		index_.connect(parent);
		for (auto& slot : items_) if (slot) index_.attach(*slot);
	}
	void disconnectChildren() noexcept {
		index_.disconnect();

	}
	AnyWidget* find(NodeId node) const { return index_.find(node); }
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(idname, cols, spacing, marginX, marginY); }
	Property<std::string, Dirty::Paint> idname;

	Property<int, Dirty::MeasureLayout> cols{3};
	Property<float, Dirty::MeasureLayout> spacing{-1.0f};
	Property<float, Dirty::MeasureLayout> marginX{-1.0f};
	Property<float, Dirty::MeasureLayout> marginY{-1.0f};

	void add(AnyWidget w) {
		if (!w.valid()) return;
		if (g_RenderDepth > 0 || !pending_.empty()) {
			pending_.emplace_back(g_RenderDepth ? detail::RenderScope::epoch : 0, std::move(w));
			chromeSlot.chrome.invalidate(Dirty::Structure);
			return;
		}
		append(std::move(w));
	}

	void removeAt(std::size_t index) {
		if (index >= items_.size() || !items_[index]) return;
		index_.unlink(*items_[index]);
		detail::RenderScope::remove(items_[index]);
	}

	void removeLast() {
		if (!pending_.empty()) { pending_.pop_back(); return; }
		for (auto i = items_.size(); i > 0; --i)
			if (items_[i - 1]) { removeAt(i - 1); return; }
	}

	void clear() {
		for (auto& slot : items_) if (slot) index_.unlink(*slot);
		pending_.clear();
		if (!g_RenderDepth) { items_.clear(); clearEpoch_ = 0; return; }
		for (auto& slot : items_) detail::RenderScope::remove(slot);
		clearEpoch_ = detail::RenderScope::epoch;
	}

	void compact() {
		if (g_RenderDepth) return;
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
		if (!widgetChrome(*this).shown()) return {};
		detail::RenderScope read;
		flushPending();
		const float mx = detailMarginX(), my = detailMarginY();
		return measure(std::max(0.f, avail.w - 2 * mx)).size(mx, my);
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		detail::RenderScope scope;
		flushPending();
		const Vec2 saved = backend::GetCursorPos();
		const float mx = detailMarginX(), my = detailMarginY();
		const auto colsNow = std::size_t(std::max(1, cols.get()));
		rowDrawScratch_.resize((items_.size() + colsNow - 1) / colsNow);
		visible_.clear();
		const auto grid = measure(std::max(0.f, r.w - 2 * mx), rowDrawScratch_, &visible_);
		float y = r.y + my;
		for (std::size_t i = 0; i < visible_.size(); ++i) {
			const auto row = i / grid.cols;
			const auto col = i % grid.cols;
			const auto x = r.x + mx + float(col) * (grid.width + grid.gapX);
			// 回调可以删除后续兄弟。保留本帧轨道，下轮布局再压缩空位。
			if (auto& item = items_[visible_[i]]) {
				if (grid.width > 0.f) item->draw({x, y, grid.width, rowDrawScratch_[row]});
				else widgetChrome(*item).releaseSubtree();
			}
			if (col + 1 == grid.cols) y += rowDrawScratch_[row] + grid.gapY;
		}
		backend::SetCursorPos(saved);
	}

	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	mutable detail::DynamicIndex index_;
	void append(AnyWidget item) const {
		auto slot = std::make_unique<AnyWidget>(std::move(item));
		items_.push_back(std::move(slot));
		try { index_.attach(*items_.back()); }
		catch (...) { items_.pop_back(); throw; }
	}
	mutable std::uint64_t clearEpoch_{};
	void flushPending() const {
		detail::flushDynamic(items_, pending_, clearEpoch_, [this](auto item) { append(std::move(item)); });
	}

	float detailSpacingX() const { return spacing >= 0.0f ? spacing.get() : backend::Style().itemSpacing.x; }
	float detailSpacingY() const { return spacing >= 0.0f ? spacing.get() : backend::Style().itemSpacing.y; }
	float detailMarginX() const { return marginX >= 0.0f ? marginX.get() : backend::Style().windowPadding.x; }
	float detailMarginY() const { return marginY >= 0.0f ? marginY.get() : backend::Style().windowPadding.y; }

	mutable std::vector<std::unique_ptr<AnyWidget>> items_;
	mutable std::vector<std::pair<std::uint64_t, AnyWidget>> pending_;

	detail::GridMetrics measure(float innerW, std::span<float> rows = {},
		std::vector<std::size_t>* visible = nullptr) const {
		detail::GridMetrics grid(cols, innerW, detailSpacingX(), detailSpacingY());
		for (std::size_t i = 0; i < items_.size(); ++i) {
			auto* slot = items_[i].get();
			if (!slot) continue;
			const auto& chrome = widgetChrome(*slot);
			if (!chrome.shown()) continue;
			grid.add(slot->hint({grid.width, 0}), slot->policy(), chrome, rows);
			if (visible) visible->push_back(i);
		}
		return grid;
	}
	std::vector<std::size_t> visible_;
	std::vector<float> rowDrawScratch_;
};

// ============ 原生 Begin/End 作用域容器 ============
// 内容仍是 wg2 静态控件树，不退回裸后端调用。

template<FixedString Id, class R, class Bases, class... Children>
struct BasicComboBoxStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicComboBoxStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr auto id = Id;
	std::tuple<Children...> children;
	void bindProperties(detail::PropertyLink link) { link(name, preview, previewFn, flags); }
	Property<std::string, Dirty::Measure> name;
	Property<std::string, Dirty::Paint> preview;
	Property<std::function<std::string()>, Dirty::Paint> previewFn;
	Property<ComboFlags, Dirty::Paint> flags{0};

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 220.0f, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		const std::string_view label = name.empty() ? std::string_view(id.data, id.size) : std::string_view(name);
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, label));
		const auto dynamicPreview = previewFn ? previewFn() : std::string{};
		if (!backend::BeginCombo(label, previewFn ? dynamicPreview : preview.get(), flags)) return;
		detail::drawFlowChildren(children);
		backend::EndCombo();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }
	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::childIndexById<Key, Children...>(); }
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
using BasicComboBox = BasicComboBoxStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using ComboBox = BasicComboBox<Id, void, Children...>;

template<FixedString Id, class R, class Bases, class... Children>
struct BasicListBoxScopeStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicListBoxScopeStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr auto id = Id;
	std::tuple<Children...> children;
	void bindProperties(detail::PropertyLink link) { link(name, size); }
	Property<std::string, Dirty::Measure> name;
	Property<Vec2, Dirty::Measure> size{Vec2{0.0f, 0.0f}};   // 非零值覆盖布局 hint；负值保留原生对齐语义

	Size hint(const Size& avail) const {
		const Size content = detail::flowChildrenHint(children, avail);
		const float w = size.get().x != 0.0f ? size.get().x : (avail.w > 0.0f ? avail.w : std::max(220.0f, content.w));
		const float h = size.get().y != 0.0f ? size.get().y : content.h + backend::Style().windowPadding.y * 2.0f;
		return Size{w, h};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		const std::string_view label = name.empty() ? std::string_view(id.data, id.size) : std::string_view(name);
		const Vec2 sz{r.w != 0.0f ? r.w : size.get().x, r.h != 0.0f ? r.h : size.get().y};
		if (!backend::BeginListBox(label, sz)) return;
		detail::drawFlowChildren(children);
		backend::EndListBox();
	}

	template<std::size_t I> constexpr decltype(auto) child() & { return std::get<I>(children); }
	template<std::size_t I> constexpr decltype(auto) child() const & { return std::get<I>(children); }
	template<FixedString Key>
	static consteval std::size_t childIndex() { return detail::childIndexById<Key, Children...>(); }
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
using BasicListBoxScope = BasicListBoxScopeStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using ListBoxScope = BasicListBoxScope<Id, void, Children...>;

template<FixedString Id, class R, class Bases, class... Children>
struct BasicWindowMenuBarStorage;

template<FixedString Id, class R, class... Bases, class... Children>
struct BasicWindowMenuBarStorage<Id, R, std::tuple<Bases...>, Children...> : Bases... {
	static constexpr bool independentSurface = true;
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
using BasicWindowMenuBar = BasicWindowMenuBarStorage<Id, R, detail::ResourceBases<R>, Children...>;

template<FixedString Id, class... Children>
using WindowMenuBar = BasicWindowMenuBar<Id, void, Children...>;

// 富内容 Tooltip。默认跟随前一个 item；forPreviousItem=false 时用 BeginTooltip，
// 可由 when 控制显隐（空回调表示每次提交都显示）。
template<FixedString Id, class Child, class R = void, class = detail::ResourceBases<R>>
struct RichTooltip;

template<FixedString Id, class Child, class R, class... Bases>
struct RichTooltip<Id, Child, R, std::tuple<Bases...>> : Bases... {
	static constexpr bool independentSurface = true;
	static constexpr auto id = Id;
	Child child;
	void bindProperties(detail::PropertyLink link) { link(forPreviousItem, when); }
	Property<bool, Dirty::Measure> forPreviousItem{true};
	Property<std::function<bool()>, Dirty::Measure> when;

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

	template<FixedString Key>
	constexpr decltype(auto) operator[](IdTag<Key>) & { return detail::accessNode(at<Key>()); }
	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: RichTooltip child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
