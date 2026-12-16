export module mkui:window_layout;
import std;
import :types;
import :backend;
import :widget;
import :layout;

// 窗口级内容布局引擎（Mk::WindowCore 的内部实现，导出供实现单元与离线测试驱动）。
//
// 窗口持有直接子项的挂载记录（顺序 + 放置参数 + 位置代次），每个窗口内容槽持有自己的根对象：
//   · 登记时只借用对象地址与共享操作表（BorrowedWidget），身份独立于数组下标；
//   · 布局和绘制在帧内完成：先构造本帧快照，再布局，再按登记顺序（底→顶）经 drawWidget 提交；
//   · 绘制回调里的增删改立即生效于登记表、本帧快照不变，因此“移除尚未绘制的项”会跳过，
//     而新增/替换在下一帧布局出现（docs/mkui-design.md#layout-changes）。
//
// 布局策略：ColumnLayout（默认，纵向）、RowLayout（横向）复用静态容器的测量/伸缩规则，
// 交叉轴按 Placement 对齐；OverlayLayout（叠放）与 AnchorLayout（自由定位）按两轴锚点求解。

export namespace Mk::wg2::detail {

struct DockRegion { Rect panel, splitter; };

// 先为中央内容、同轴其他面板与分隔条保留最小空间。收缩不写回拖动期望值。
struct EdgeBudget {
	static constexpr float divider = 4.f;
	double reserved{}, flexible{};
	explicit EdgeBudget(float center) : reserved(center) {}
	void include(const Embedded& dock) {
		reserved += dock.minExtent + divider;
		flexible += dock.extent - dock.minExtent;
	}
	struct Allocation { float extent, maximum; };
	Allocation take(const Embedded& dock, float span) {
		const double room = std::max(0.0, span - reserved);
		const double extra = dock.extent - dock.minExtent;
		const double ratio = flexible > room ? room / flexible : 1.0;
		reserved -= dock.minExtent + divider;
		flexible -= extra;
		return {float(dock.minExtent + extra * ratio), std::min(dock.maxExtent, float(dock.minExtent + room))};
	}
};

// 按上下左右的顺序逐条切走边缘。极小窗口保留原期望尺寸，恢复时重新求解。
inline DockRegion takeEdge(Rect& remaining, Embedded dock, float divider = 4) {
	using Edge = Embedded::Edge;
	const bool vertical = dock.edge == Edge::Top || dock.edge == Edge::Bottom;
	const bool end = dock.edge == Edge::Right || dock.edge == Edge::Bottom;
	float& origin = vertical ? remaining.y : remaining.x;
	float& length = vertical ? remaining.h : remaining.w;
	const float span = std::max(0.f, length);
	const float extent = std::clamp(dock.extent, 0.f, span);
	const float gap = std::min(divider, span - extent);
	DockRegion result{remaining, remaining};
	(vertical ? result.panel.h : result.panel.w) = extent;
	(vertical ? result.splitter.h : result.splitter.w) = gap;
	(vertical ? result.panel.y : result.panel.x) += end ? span - extent : 0;
	(vertical ? result.splitter.y : result.splitter.x) += end ? span - extent - gap : extent;
	origin += end ? 0 : extent + gap;
	length = std::max(0.f, span - extent - gap);
	return result;
}

class WindowLayoutEngine {
public:
	enum class Strategy : unsigned char { Column, Row, Overlay, Anchor };

	WindowLayoutEngine();
	~WindowLayoutEngine();
	WindowLayoutEngine(const WindowLayoutEngine&) = delete;
	WindowLayoutEngine& operator=(const WindowLayoutEngine&) = delete;

	// —— 布局策略（切换后保留登记顺序与控件身份） ——
	void setColumnLayout(float spacing = -1.0f);
	void setRowLayout(float spacing = -1.0f);
	void setOverlayLayout();
	void setAnchorLayout();
	Strategy strategy() const;

	// —— 四边内边距（布局前扣除一次） ——
	void setPadding(const Insets& insets);
	const Insets& padding() const;

	// —— 直接子项登记 ——
	MountHandle mount(const BorrowedWidget& widget, std::optional<Placement> placement = {}, std::shared_ptr<LayoutContent> content = {});
	bool setPlacement(MountHandle handle, const Placement& placement);
	bool remove(MountHandle handle);
	bool replace(MountHandle handle, const BorrowedWidget& widget, std::shared_ptr<LayoutContent> content = {});
	void setOwner(Mk::WindowCore& owner, WindowId id);
	void commit();
	Size minimumSize() const;
	void hostChanged();
	void releaseInput();
	void clear();
	void visit(const std::function<void(NodeView)>& fn) const;
	bool empty() const;
	std::size_t size() const;
	bool contains(const void* object) const;

	// 最近一次布局的内容区（窗口局部坐标；未布局过为零矩形）
	Rect contentRect() const;
	// 最近一次传入的可用矩形（扣除内边距之前）
	const Rect& availableRect() const;

	// 帧驱动：available = 当前光标处的可用矩形（窗口局部坐标）。
	// 内部扣除内边距、布局、裁剪并绘制所有直接子项；返回内容区。
	Rect draw(const Rect& available, BorrowedWidget fill = {});

private:
	struct Item {
		std::shared_ptr<LayoutContent> content;
		BorrowedWidget widget;
		Placement placement = Placement::fill();
		bool explicitPlacement{};
		std::uint64_t generation{}, revision{};
		TreeBinding binding;
	};

	struct FrameItem {
		BorrowedWidget widget;
		Placement placement;
		bool explicitPlacement;
		MountHandle handle;
		std::uint64_t revision;
	};

	// 键包含实际求解输入，未接入属性通知的自定义 hint 变化也能使缓存失效。
	struct RectKey {
		MountHandle handle;
		std::uint64_t revision;
		Strategy strategy;
		Placement placement;
		Size content;
		Vec2 origin;
		float pos, length, xHint, xMin, xMax, yHint, yMin, yMax;
		bool operator==(const RectKey&) const = default;
	};
	struct CachedRect {
		RectKey key{};
		Rect rect{};
		bool valid{};
	};

	struct State {
		Mk::WindowCore* owner{};
		WindowId id{};
		bool committed{};
		std::vector<Item> items;
		std::vector<std::uint32_t> freeSlots;
		// 容器与第一个成员可以同址，状态槽才唯一标识一个控件。
		std::unordered_map<const Chrome*, std::uint32_t> index;
		std::vector<MountHandle> order;
		struct Retired {
			std::shared_ptr<LayoutContent> content;
			TreeBinding binding;
		};
		std::unordered_map<Chrome*, Retired> retired;
		void checkName(const std::shared_ptr<LayoutContent>& content, const Item* previous = nullptr) const {
			if (!content || content->name.empty()) return;
			for (const auto& item : items)
				if (&item != previous && item.content && item.content->name == content->name)
					throw std::invalid_argument("MKUI: duplicate layout ID");
		}
		unsigned readers{};
		std::vector<FrameItem> frame;
		std::vector<Rect> rects;
		std::vector<CachedRect> rectCache;
		std::vector<char> explicitWidth;
		std::vector<char> explicitHeight;
		std::vector<LayoutItem> solveItems;
		TrackCache tracks;
		std::vector<std::size_t> solveMap;
		Strategy strategy = Strategy::Column;
		float spacing = -1.0f;
		Insets padding{};
		Rect available{};
		Rect content{};
		bool hasContent = false;
		bool drawing = false;

		bool valid(MountHandle h) const {
			if (layoutSample) ++layoutSample->checks;
			return h && h.owner == id && h.slot < items.size()
				&& items[h.slot].generation == h.generation && items[h.slot].widget.object;
		}
		bool current(const FrameItem& e) const {
			return !e.handle || (valid(e.handle) && items[e.handle.slot].revision == e.revision);
		}
		void bind(const BorrowedWidget& widget, TreeBinding& binding) {
			if (!committed) return;
			// 同一读区先撤销再挂回时复用仍存活的绑定，位置句柄和输入 ID 另行生成。
			if (auto old = retired.extract(&widget.chrome())) {
				binding = std::move(old.mapped().binding);
				return;
			}
			widget.bindFn(widget.object, owner, binding);
		}
		void retire(Item& item) {
			if (committed && (drawing || readers)) {
				auto& st = item.widget.chrome();
				auto& pending = retired.try_emplace(&st).first->second;
				pending.content = item.content;
				pending.binding = std::move(item.binding);
				if (item.content) item.content->live = false;
				pending.binding.invalidateWeak();
				st.releaseSubtree();
			} else {
				if (item.content) item.content->live = false;
				item.binding.reset();
			}
		}
		void finish() {
			drawing = false;
			if (readers) return;
			for (auto& [node, tree] : retired) tree.binding.reset();
			retired.clear();
			if (order.size() != index.size())
				std::erase_if(order, [&](MountHandle h) { return !valid(h); });
		}
	};

	std::unique_ptr<State> m_State;
};

// ============ 单轴求解 ============

// 剩余空间内的对齐偏移（缺省靠起端）
inline float wlAlignOffset(Align align, float leftover) {
	if (leftover <= 0.0f) return 0.0f;
	switch (align) {
	case Align::Center: return leftover * 0.5f;
	case Align::End: return leftover;
	default: return 0.0f;
	}
}

struct WlAxisSolve {
	float pos = 0.0f;
	float size = 0.0f;
};

// 单轴锚点求解（需求文档 §4）：
//   单边锚定/居中：尺寸取自然/固定值并受范围约束，少用两端留白；
//   双端锚定/填充：先算可用跨度，再按范围约束收缩，余量按对齐参数定位。
inline WlAxisSolve wlSolveAxis(const Axis& axis, const LayoutItem& item, Align align, float contentSize) {
	WlAxisSolve out;
	const float mn = std::max(0.0f, item.mn);
	const float mx = std::max(mn, item.mx);
	const float natural = std::clamp(item.hint, mn, mx);

	if (axis.isSpan()) {
		float span = contentSize;
		float origin = 0.0f;
		if (axis.kind == Axis::Kind::Between) {
			origin = axis.a;
			span = std::max(0.0f, contentSize - axis.a - axis.b);
		}
		out.size = std::clamp(span, mn, mx);
		const float leftover = span - out.size;
		if (axis.kind == Axis::Kind::Between) {
			out.pos = origin + wlAlignOffset(align, leftover);
		}
		else {
			out.pos = wlAlignOffset(align, leftover);
		}
		return out;
	}

	out.size = natural;
	// 单边锚定/居中：位置由锚点决定（尺寸为自然/固定值并受范围约束）；
	// 对齐参数只在“跨度收缩后留下余量”的 Fill/Between 情况使用（见上）。
	switch (axis.kind) {
	case Axis::Kind::Start:
		out.pos = axis.a;
		break;
	case Axis::Kind::End:
		// end(d)：距末端 d（距离存放在 a；b 只用于 between 的末端留白）
		out.pos = contentSize - axis.a - out.size;
		break;
	case Axis::Kind::Center:
	default:
		out.pos = (contentSize - out.size) * 0.5f;
		break;
	}
	return out;
}

inline Rect wlMakeRect(const WlAxisSolve& x, const WlAxisSolve& y, const Rect& content) {
	return Rect{content.x + x.pos, content.y + y.pos, x.size, y.size};
}

// ============ 构造 / 策略 / 内边距 ============

inline WindowLayoutEngine::WindowLayoutEngine() : m_State(std::make_unique<State>()) {}
inline WindowLayoutEngine::~WindowLayoutEngine() = default;

inline void WindowLayoutEngine::setColumnLayout(float spacing) {
	m_State->strategy = Strategy::Column;
	m_State->spacing = spacing;
}
inline void WindowLayoutEngine::setRowLayout(float spacing) {
	m_State->strategy = Strategy::Row;
	m_State->spacing = spacing;
}
inline void WindowLayoutEngine::setOverlayLayout() { m_State->strategy = Strategy::Overlay; }
inline void WindowLayoutEngine::setAnchorLayout() { m_State->strategy = Strategy::Anchor; }
inline WindowLayoutEngine::Strategy WindowLayoutEngine::strategy() const { return m_State->strategy; }

inline void WindowLayoutEngine::setPadding(const Insets& insets) { m_State->padding = insets; }
inline const Insets& WindowLayoutEngine::padding() const { return m_State->padding; }

// ============ 直接子项登记 ============

inline void WindowLayoutEngine::setOwner(Mk::WindowCore& owner, WindowId id) {
	m_State->owner = &owner;
	m_State->id = id;
}

inline void WindowLayoutEngine::commit() {
	auto& s = *m_State;
	if (s.committed) return;
	try {
		for (auto h : s.order) {
			if (!s.valid(h)) continue;
			auto& item = s.items[h.slot];
			item.widget.bindFn(item.widget.object, s.owner, item.binding);
		}
		s.committed = true;
	} catch (...) { clear(); throw; }
}

inline Size WindowLayoutEngine::minimumSize() const {
	const auto& s = *m_State;
	Size result{};
	const bool column = s.strategy == Strategy::Column;
	const bool row = s.strategy == Strategy::Row;
	const float gap = s.spacing >= 0 ? s.spacing : (column ? backend::Style().itemSpacing.y : backend::Style().itemSpacing.x);
	bool first = true;
	for (const auto h : s.order) {
		if (!s.valid(h)) continue;
		const auto& node = s.items[h.slot].widget.chrome();
		if (!node.shown()) continue;
		auto item = makeLayoutItemCore({}, {}, 0.f, node.sizeOrEmpty(), true);
		const float minH = item.crossFixed >= 0 ? item.crossFixed : item.crossMin;
		result.w = row ? result.w + item.mn + (first ? 0 : gap) : std::max(result.w, item.mn);
		result.h = column ? result.h + minH + (first ? 0 : gap) : std::max(result.h, minH);
		first = false;
	}
	return result;
}

inline void WindowLayoutEngine::releaseInput() {
	auto& s = *m_State;
	for (auto h : s.order) if (s.valid(h)) s.items[h.slot].widget.chrome().releaseSubtree();
}

// 承载切换保留逻辑节点。仅将仍挂载的焦点叶子交给新上下文，丢弃旧宿主的捕获和缓存。
inline void WindowLayoutEngine::hostChanged() {
	auto reset = [](auto& visit, Chrome& st) -> void {
		if (!st.first && st.focused && st.enabled && st.visible) st.focusRequest = true;
		st.releaseInput();
		st.hintCache.valid = false;
		if (st.cold) st.cold->cache.valid = false;
		for (auto* child = st.first; child; child = child->next) visit(visit, *child);
	};
	auto& s = *m_State;
	for (auto h : s.order) if (s.valid(h)) reset(reset, s.items[h.slot].widget.chrome());
}

inline MountHandle WindowLayoutEngine::mount(const BorrowedWidget& widget, std::optional<Placement> placement, std::shared_ptr<LayoutContent> content) {
	if (!widget.valid()) return {};
	auto& s = *m_State;
	if (auto it = s.index.find(&widget.chrome()); it != s.index.end()) {
		MountHandle h{s.id, it->second, s.items[it->second].generation};
		if (placement) setPlacement(h, *placement);
		return h;
	}
	s.checkName(content);
	if (s.freeSlots.empty()) {
		s.freeSlots.push_back(static_cast<std::uint32_t>(s.items.size()));
		try { s.items.emplace_back(); }
		catch (...) { s.freeSlots.pop_back(); throw; }
	}
	const auto slot = s.freeSlots.back();
	auto& item = s.items[slot];
	const MountHandle h{s.id, slot, ++item.generation};
	s.order.push_back(h);
	try {
		s.index.emplace(&widget.chrome(), slot);
		s.bind(widget, item.binding);
	} catch (...) {
		s.index.erase(&widget.chrome());
		s.order.pop_back();
		throw;
	}
	s.freeSlots.pop_back();
	item.widget = widget;
	item.content = std::move(content);
	item.explicitPlacement = placement.has_value();
	item.placement = placement.value_or(Placement::fill());
	return h;
}

inline bool WindowLayoutEngine::setPlacement(MountHandle h, const Placement& placement) {
	auto& s = *m_State;
	if (!s.valid(h)) return false;
	auto& item = s.items[h.slot];
	item.placement = placement;
	item.explicitPlacement = true;
	return true;
}

inline bool WindowLayoutEngine::remove(MountHandle h) {
	auto& s = *m_State;
	if (!s.valid(h)) return false;
	auto& item = s.items[h.slot];
	s.retire(item);
	s.index.erase(&item.widget.chrome());
	item.widget = {};
	auto released = std::move(item.content);
	if (item.generation != std::numeric_limits<std::uint64_t>::max()) s.freeSlots.push_back(h.slot);
	return true;
}

inline bool WindowLayoutEngine::replace(MountHandle h, const BorrowedWidget& widget, std::shared_ptr<LayoutContent> content) {
	auto& s = *m_State;
	if (!s.valid(h) || !widget.valid()) return false;
	auto& item = s.items[h.slot];
	if (&widget.chrome() == &item.widget.chrome()) return true;
	s.checkName(content, &item);
	if (!s.index.emplace(&widget.chrome(), h.slot).second) return false;
	TreeBinding fresh;
	try {
		s.bind(widget, fresh);
		s.retire(item);
	} catch (...) {
		fresh.reset();
		s.index.erase(&widget.chrome());
		throw;
	}
	s.index.erase(&item.widget.chrome());
	item.binding = std::move(fresh);
	item.widget = widget;
	auto released = std::exchange(item.content, std::move(content));
	++item.revision;
	return true;
}

inline void WindowLayoutEngine::clear() {
	auto& s = *m_State;
	if (s.readers || s.drawing) {
		for (auto h : s.order) if (s.valid(h)) remove(h);
		return;
	}
	for (auto& item : s.items) {
		if (item.content) item.content->live = false;
		item.binding.invalidateWeak();
	}
	for (auto& item : s.items) {
		item.binding.reset();
		item.widget = {};
		item.content.reset();
	}
	s.index.clear();
	s.order.clear();
	s.frame.clear();
	s.finish();
}

inline void WindowLayoutEngine::visit(const std::function<void(NodeView)>& fn) const {
	auto& s = *m_State;
	struct Reader {
		State& s;
		~Reader() { if (!--s.readers && !s.drawing) s.finish(); }
	};
	++s.readers;
	Reader guard{s};
	std::vector<std::pair<MountHandle, std::uint64_t>> snapshot;
	snapshot.reserve(s.index.size());
	for (auto h : s.order) if (s.valid(h)) snapshot.emplace_back(h, s.items[h.slot].revision);
	for (auto [h, revision] : snapshot)
		if (s.valid(h) && s.items[h.slot].revision == revision)
			fn(NodeView(&s.items[h.slot].widget.chrome()));
}
inline bool WindowLayoutEngine::empty() const { return m_State->index.empty(); }
inline std::size_t WindowLayoutEngine::size() const { return m_State->index.size(); }
inline bool WindowLayoutEngine::contains(const void* object) const { return std::ranges::any_of(m_State->items, [object](const Item& item) { return item.widget.object == object; }); }

inline Rect WindowLayoutEngine::contentRect() const { return m_State->content; }
inline const Rect& WindowLayoutEngine::availableRect() const { return m_State->available; }

// ============ 帧驱动：布局 + 绘制 ============

inline Rect WindowLayoutEngine::draw(const Rect& available, BorrowedWidget fill) {
	State& s = *m_State;
	if (s.drawing) return s.content;   // 防御：重入（理论上不会发生）
	s.drawing = true;
	struct Guard { State& s; ~Guard() { s.finish(); } } guard{s};
	LayoutScope scope;
	const auto strategy = s.strategy;
	TraceNode windowNode;
	if (trace) {
		const auto cursor = backend::GetCursorPos();
		backend::SetCursorPos({available.x, available.y});
		const auto role = strategy == Strategy::Row ? LayoutRole::Row
			: strategy == Strategy::Column ? LayoutRole::Column : LayoutRole::Overlay;
		windowNode.begin("@window", role, available, Chrome{});
		backend::SetCursorPos(cursor);
	}
	s.available = available;
	const float width = std::max(0.0f, available.w);
	const float height = std::max(0.0f, available.h);
	s.content = Rect{available.x + s.padding.left, available.y + s.padding.top,
		std::max(0.0f, width - s.padding.left - s.padding.right),
		std::max(0.0f, height - s.padding.top - s.padding.bottom)};
	s.hasContent = true;

	// 本帧快照：布局与绘制只使用快照，回调里的增删改从下一帧起生效
	s.frame.clear();
	for (auto h : s.order) {
		if (!s.valid(h)) continue;
		const auto& item = s.items[h.slot];
		s.frame.push_back({item.widget, item.placement, item.explicitPlacement, h, item.revision});
	}
	if (fill.valid()) s.frame.push_back({fill, Placement::fill(), true, {}, 0});
	const std::size_t count = s.frame.size();
	s.rects.assign(count, Rect{});
	s.rectCache.resize(count);
	s.explicitWidth.assign(count, 0);
	s.explicitHeight.assign(count, 0);

	const Size contentSize{s.content.w, s.content.h};
	auto* sample = layoutSample;
	const double solveStart = sample ? backend::Now() : 0;
	double measured{};
	auto measure = [&](const FrameItem& entry, Size size) {
		if (!sample) return entry.widget.hint(size);
		const double start = backend::Now();
		const auto hint = entry.widget.hint(size);
		measured += backend::Now() - start;
		return hint;
	};
	auto arrange = [&](std::size_t i, const LayoutItem& x, const LayoutItem& y, float pos, float length, auto solve) {
		const auto& entry = s.frame[i];
		const RectKey key{entry.handle, entry.revision, strategy, entry.placement, contentSize,
			{s.content.x, s.content.y}, pos, length, x.hint, x.mn, x.mx, y.hint, y.mn, y.mx};
		auto& cache = s.rectCache[i];
		if (cache.valid && cache.key == key) {
			if (sample) ++sample->reused;
		} else {
			cache = {key, solve(), true};
			if (sample) ++sample->arranged;
		}
		s.rects[i] = cache.rect;
	};
	if (strategy == Strategy::Column || strategy == Strategy::Row) {
		const bool column = strategy == Strategy::Column;
		const float spacing = s.spacing >= 0.0f ? s.spacing
			: (column ? backend::Style().itemSpacing.y : backend::Style().itemSpacing.x);
		s.solveItems.clear();
		s.solveMap.clear();
		for (std::size_t i = 0; i < count; ++i) {
			const FrameItem& entry = s.frame[i];
			if (!s.current(entry)) continue;
			const Chrome& chrome = entry.widget.chrome();
			if (!chrome.shown()) continue;   // 隐藏项不占位
			const Size hintSize = column ? measure(entry, Size{contentSize.w, 0.0f})
			                             : measure(entry, Size{0.0f, contentSize.h});
			const LayoutItem layoutItem = makeLayoutItemCore(hintSize, entry.widget.policy(), chrome.stretch,
				chrome.sizeOrEmpty(), /*axis=*/!column);
			s.solveItems.push_back(layoutItem);
			s.solveMap.push_back(i);
		}
		const std::size_t solveCount = s.solveItems.size();
		const float mainSize = column ? contentSize.h : contentSize.w;
		const float budget = column ? height - s.padding.top - s.padding.bottom
			: width - s.padding.left - s.padding.right;
		const float gaps = solveCount > 1 ? spacing * static_cast<float>(solveCount - 1) : 0.0f;
		const auto tracks = s.tracks.solve(s.solveItems, budget - gaps);
		if (trace) trace->deficit(column ? Size{0, s.tracks.deficit()} : Size{s.tracks.deficit(), 0});
		float mainPos = column ? s.content.y : s.content.x;
		for (std::size_t k = 0; k < solveCount; ++k) {
			const std::size_t i = s.solveMap[k];
			const FrameItem& entry = s.frame[i];
			const LayoutItem& item = s.solveItems[k];
			float length = tracks[k];
			if (solveCount == 1) {
				length = item.hasFixed || item.hasPref ? std::min(item.hint, tracks[k])
					: std::clamp(mainSize, item.mn, item.mx);
			}
			const Axis& crossAxis = column ? entry.placement.horizontal : entry.placement.vertical;
			const Align crossAlign = column ? entry.placement.alignX : entry.placement.alignY;
			LayoutItem crossItem;   // 交叉轴：用同一测量的交叉字段求解
			crossItem.hint = item.cross;
			crossItem.mn = item.crossMin;
			crossItem.mx = item.crossMax;
			if (item.crossFixed >= 0.f) {
				crossItem.mn = crossItem.mx = std::min(item.crossFixed, column ? contentSize.w : contentSize.h);
			}
			arrange(i, crossItem, {}, mainPos, length, [&] {
				const auto cross = wlSolveAxis(crossAxis, crossItem, crossAlign,
					column ? contentSize.w : contentSize.h);
				return column
					? Rect{s.content.x + cross.pos, mainPos, cross.size, length}
					: Rect{mainPos, s.content.y + cross.pos, length, cross.size};
			});
			s.explicitWidth[i] = static_cast<char>(
				entry.explicitPlacement && (column ? crossAxis.isSpan() : false));
			s.explicitHeight[i] = static_cast<char>(
				entry.explicitPlacement && (column ? false : crossAxis.isSpan()));
			mainPos += length + spacing;
		}
	}
	else {
		for (std::size_t i = 0; i < count; ++i) {
			const FrameItem& entry = s.frame[i];
			if (!s.current(entry)) continue;
			const Chrome& chrome = entry.widget.chrome();
			if (!chrome.shown()) continue;
			const Size natural = measure(entry, contentSize);
			const LayoutItem itemX = makeLayoutItemCore(natural, entry.widget.policy(), chrome.stretch,
				chrome.sizeOrEmpty(), true);
			const LayoutItem itemY = makeLayoutItemCore(natural, entry.widget.policy(), chrome.stretch,
				chrome.sizeOrEmpty(), false);
			arrange(i, itemX, itemY, 0, 0, [&] {
				const auto x = wlSolveAxis(entry.placement.horizontal, itemX, entry.placement.alignX, contentSize.w);
				const auto y = wlSolveAxis(entry.placement.vertical, itemY, entry.placement.alignY, contentSize.h);
				return wlMakeRect(x, y, s.content);
			});
			s.explicitWidth[i] = static_cast<char>(entry.explicitPlacement && entry.placement.horizontal.isSpan());
			s.explicitHeight[i] = static_cast<char>(entry.explicitPlacement && entry.placement.vertical.isSpan());
		}
	}

	const double drawStart = sample ? backend::Now() : 0;
	if (sample) {
		sample->measureSeconds += measured;
		sample->arrangeSeconds += drawStart - solveStart - measured;
	}
	// —— 绘制：整块裁剪到内容区，超出父边界的绘制与命中都不可见 ——
	const Vec2 savedCursor = backend::GetCursorPos();
	backend::SetCursorPos(Vec2{available.x, available.y});
	const Vec2 screenOrigin = backend::GetCursorScreenPos();
	const Vec2 clipMin{screenOrigin.x + s.content.x - available.x, screenOrigin.y + s.content.y - available.y};
	const Vec2 clipMax{clipMin.x + s.content.w, clipMin.y + s.content.h};
	struct ContentScope {
		Vec2 cursor;
		bool clipped;
		~ContentScope() {
			if (clipped) backend::PopClipRect();
			backend::SetCursorPos(cursor);
		}
	} contentScope{savedCursor, s.content.w > 0.0f && s.content.h > 0.0f};
	if (contentScope.clipped) backend::PushClipRect(clipMin, clipMax, true);
	// 叠放/锚点策略允许重叠：只有“更上层还有交互控件”的层需要 AllowOverlap
	// （允许后继层抢走命中）；最上层的交互控件保持普通 hover 语义，不受延迟影响。
	const bool overlapStrategy = strategy == Strategy::Overlay || strategy == Strategy::Anchor;
	std::size_t topInteractive = count;
	if (overlapStrategy) {
		for (std::size_t i = count; i-- > 0;) {
			if (!s.frame[i].placement.pointerPassthrough && s.rects[i].w > 0 && s.rects[i].h > 0) {
				topInteractive = i;
				break;
			}
		}
	}
	auto drawOne = [&](std::size_t i) {
		const FrameItem& entry = s.frame[i];
		if (!entry.widget.valid()) return;
		if (!s.current(entry)) return;   // 绘制期间被移除：本帧跳过
		const Rect& r = s.rects[i];
		if (s.content.w <= 0 || s.content.h <= 0 || r.w <= 0 || r.h <= 0 ||
			r.x + r.w <= s.content.x || r.y + r.h <= s.content.y ||
			r.x >= s.content.x + s.content.w || r.y >= s.content.y + s.content.h) {
			entry.widget.chrome().releaseSubtree();
			return;
		}
		const SizeAuthorityScope authority{SizeAuthority{
			s.explicitWidth[i] != 0, s.explicitHeight[i] != 0}};
		struct Identity {
			bool active;
			~Identity() { if (active) { backend::PopID(); backend::PopID(); backend::PopID(); } }
		} identity{s.committed && bool(entry.handle)};
		if (identity.active) {
			backend::PushID(int(entry.handle.slot));
			backend::PushID(int(entry.handle.generation));
			backend::PushID(int(entry.revision));
		}
		struct LayerScope {
			bool passthrough, overlap;
			~LayerScope() {
				if (passthrough || overlap) backend::PopItemFlag();
				if (passthrough) backend::EndHoverIsolation();
			}
		} layer{entry.placement.pointerPassthrough, overlapStrategy && i < topInteractive};
		if (layer.passthrough) {
			backend::BeginHoverIsolation();
			backend::PushItemFlagDisabled();
		} else if (layer.overlap) backend::PushItemFlagAllowOverlap();
		entry.widget.draw(r);
	};
	// 按登记顺序从底到顶绘制
	for (std::size_t i = 0; i < count; ++i) drawOne(i);
	if (sample) sample->drawSeconds += backend::Now() - drawStart;

	return s.content;
}

} // namespace Mk::wg2::detail