export module mkui:window_layout;
import std;
import :types;
import :backend;
import :widget;
import :layout;

// 窗口级内容布局引擎（Mk::window / Mk::MainWindow 的内部实现，导出供实现单元与离线测试驱动）。
//
// 窗口持有直接子项的挂载记录（顺序 + 放置参数 + 中央项标记），控件对象归应用所有：
//   · 登记时只借用对象地址与共享操作表（BorrowedWidget），身份独立于数组下标；
//   · 宏观/绘制在帧内完成：先构造本帧快照，再布局，再按登记顺序（底→顶）经 drawWidget 提交；
//   · 绘制回调里的增删改立即生效于登记表、本帧快照不变，因此“移除尚未绘制的项”会跳过，
//     而新增/替换在下一帧布局出现（需求文档 §6）。
//
// 布局策略：ColumnLayout（默认，纵向）、RowLayout（横向）复用静态容器的测量/伸缩规则，
// 交叉轴按 Placement 对齐；OverlayLayout（叠放）与 AnchorLayout（自由定位）按两轴锚点求解。

export namespace Mk::wg2::detail {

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
	void addWidget(const BorrowedWidget& widget, const Placement& placement, bool explicitPlacement);
	void addWidget(const BorrowedWidget& widget) {
		addWidget(widget, Placement::fill(), false);
	}
	void addWidget(const BorrowedWidget& widget, const Placement& placement) {
		addWidget(widget, placement, true);
	}
	void setPlacement(const void* object, const Placement& placement, bool explicitPlacement);
	bool removeWidget(const void* object);

	// 中央项：首次追加，此后原位替换；替换时继承原位置的放置参数，尺寸约束取自新控件。
	// 重载对应“保持内边距 / 只给 padX（padY=0） / 给 padX 与 padY（更新四边）”。
	void setCentralWidget(const BorrowedWidget& widget);
	void setCentralWidget(const BorrowedWidget& widget, float padX);
	void setCentralWidget(const BorrowedWidget& widget, float padX, float padY);

	void clear();

	bool empty() const;
	std::size_t size() const;
	bool contains(const void* object) const;
	const void* centralWidget() const;

	// 最近一次布局的内容区（窗口局部坐标；未布局过为零矩形）
	Rect contentRect() const;
	// 最近一次传入的可用矩形（扣除内边距之前）
	const Rect& availableRect() const;

	// 帧驱动：available = 当前光标处的可用矩形（窗口局部坐标）。
	// 内部扣除内边距、布局、裁剪并绘制所有直接子项；返回内容区。
	Rect draw(const Rect& available);

private:
	struct Item {
		BorrowedWidget widget;
		Placement placement;
		bool explicitPlacement = false;
		bool central = false;
		bool alive = true;
	};

	struct FrameItem {
		BorrowedWidget widget;
		Placement placement;
		bool explicitPlacement = false;
	};

	struct State {
		std::vector<Item> items;
		std::vector<FrameItem> frame;
		std::vector<Rect> rects;
		std::vector<char> explicitWidth;
		std::vector<char> explicitHeight;
		std::vector<LayoutItem> solveItems;
		std::vector<float> solveTracks;
		std::vector<std::size_t> solveMap;
		Strategy strategy = Strategy::Column;
		float spacing = -1.0f;
		Insets padding{};
		Rect available{};
		Rect content{};
		bool hasContent = false;
		bool drawing = false;

		int findAlive(const void* object) const {
			for (std::size_t i = 0; i < items.size(); ++i) {
				if (items[i].alive && items[i].widget.object == object) return static_cast<int>(i);
			}
			return -1;
		}
		void compact() {
			std::erase_if(items, [](const Item& item) { return !item.alive; });
		}
		std::size_t aliveCount() const {
			std::size_t n = 0;
			for (const Item& item : items) if (item.alive) ++n;
			return n;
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

inline void WindowLayoutEngine::addWidget(const BorrowedWidget& widget, const Placement& placement,
	bool explicitPlacement) {
	if (!widget.valid()) return;
	State& s = *m_State;
	const int existing = s.findAlive(widget.object);
	if (existing >= 0) {
		// 重复添加同一对象：保留原位置与参数；显式给出放置参数时更新参数
		if (explicitPlacement) {
			s.items[static_cast<std::size_t>(existing)].placement = placement;
			s.items[static_cast<std::size_t>(existing)].explicitPlacement = true;
		}
		return;
	}
	s.items.push_back(Item{widget, placement, explicitPlacement, false, true});
}

inline void WindowLayoutEngine::setPlacement(const void* object, const Placement& placement,
	bool explicitPlacement) {
	State& s = *m_State;
	const int index = s.findAlive(object);
	if (index < 0) return;
	s.items[static_cast<std::size_t>(index)].placement = placement;
	s.items[static_cast<std::size_t>(index)].explicitPlacement = explicitPlacement;
}

inline bool WindowLayoutEngine::removeWidget(const void* object) {
	State& s = *m_State;
	const int index = s.findAlive(object);
	if (index < 0) return false;
	s.items[static_cast<std::size_t>(index)].alive = false;   // 墓碑：本帧快照绘制时跳过
	return true;
}

inline void WindowLayoutEngine::setCentralWidget(const BorrowedWidget& widget) {
	if (!widget.valid()) return;
	State& s = *m_State;
	const int central = [&] {
		for (std::size_t i = 0; i < s.items.size(); ++i) {
			if (s.items[i].alive && s.items[i].central) return static_cast<int>(i);
		}
		return -1;
	}();
	const int existing = s.findAlive(widget.object);

	if (central >= 0) {
		Item& slot = s.items[static_cast<std::size_t>(central)];
		if (slot.widget.object == widget.object) {
			slot.widget = widget;          // 同对象重复设置：只刷新操作表
			return;
		}
		if (existing >= 0 && existing != central) {
			s.items[static_cast<std::size_t>(existing)].alive = false;   // 已登记他处：撤掉重复登记
		}
		// 原位替换：继承放置参数，尺寸约束取自新控件
		slot.widget = widget;
		slot.alive = true;
		return;
	}

	if (existing >= 0) {
		s.items[static_cast<std::size_t>(existing)].central = true;   // 已登记：原地标记
		s.items[static_cast<std::size_t>(existing)].widget = widget;
		return;
	}
	s.items.push_back(Item{widget, Placement::fill(), false, true, true});
}

inline void WindowLayoutEngine::setCentralWidget(const BorrowedWidget& widget, float padX) {
	setCentralWidget(widget, padX, 0.0f);
}
inline void WindowLayoutEngine::setCentralWidget(const BorrowedWidget& widget, float padX, float padY) {
	setPadding(Insets{padX, padY, padX, padY});
	setCentralWidget(widget);
}

inline void WindowLayoutEngine::clear() {
	State& s = *m_State;
	s.items.clear();
	s.frame.clear();
	s.rects.clear();
	s.solveItems.clear();
	s.solveTracks.clear();
	s.solveMap.clear();
}

inline bool WindowLayoutEngine::empty() const { return m_State->aliveCount() == 0; }
inline std::size_t WindowLayoutEngine::size() const { return m_State->aliveCount(); }
inline bool WindowLayoutEngine::contains(const void* object) const { return m_State->findAlive(object) >= 0; }
inline const void* WindowLayoutEngine::centralWidget() const {
	for (const Item& item : m_State->items) if (item.alive && item.central) return item.widget.object;
	return nullptr;
}

inline Rect WindowLayoutEngine::contentRect() const { return m_State->content; }
inline const Rect& WindowLayoutEngine::availableRect() const { return m_State->available; }

// ============ 帧驱动：布局 + 绘制 ============

inline Rect WindowLayoutEngine::draw(const Rect& available) {
	State& s = *m_State;
	if (s.drawing) return s.content;   // 防御：重入（理论上不会发生）
	s.drawing = true;
	s.compact();
	s.available = available;
	const float width = std::max(0.0f, available.w);
	const float height = std::max(0.0f, available.h);
	s.content = Rect{available.x + s.padding.left, available.y + s.padding.top,
		std::max(0.0f, width - s.padding.left - s.padding.right),
		std::max(0.0f, height - s.padding.top - s.padding.bottom)};
	s.hasContent = true;

	// 本帧快照：布局与绘制只使用快照，回调里的增删改从下一帧起生效
	s.frame.clear();
	for (const Item& item : s.items) {
		if (item.alive) s.frame.push_back(FrameItem{item.widget, item.placement, item.explicitPlacement});
	}
	const std::size_t count = s.frame.size();
	s.rects.assign(count, Rect{});
	s.explicitWidth.assign(count, 0);
	s.explicitHeight.assign(count, 0);

	const Size contentSize{s.content.w, s.content.h};
	if (s.strategy == Strategy::Column || s.strategy == Strategy::Row) {
		const bool column = s.strategy == Strategy::Column;
		const float spacing = s.spacing >= 0.0f ? s.spacing
			: (column ? backend::Style().itemSpacing.y : backend::Style().itemSpacing.x);
		s.solveItems.clear();
		s.solveTracks.clear();
		s.solveMap.clear();
		for (std::size_t i = 0; i < count; ++i) {
			const FrameItem& entry = s.frame[i];
			const Chrome& chrome = entry.widget.chrome();
			if (!chrome.shown()) continue;   // 隐藏项不占位
			const Size hintSize = column ? entry.widget.hint(Size{contentSize.w, 0.0f})
			                             : entry.widget.hint(Size{0.0f, contentSize.h});
			const LayoutItem layoutItem = makeLayoutItemCore(hintSize, entry.widget.policy(), chrome.stretch,
				chrome.sizeOrEmpty(), /*axis=*/!column);
			s.solveItems.push_back(layoutItem);
			s.solveMap.push_back(i);
		}
		const std::size_t solveCount = s.solveItems.size();
		s.solveTracks.assign(solveCount, 0.0f);
		if (solveCount > 0) {
			const float mainSize = column ? contentSize.h : contentSize.w;
			const float gaps = solveCount > 1 ? spacing * static_cast<float>(solveCount - 1) : 0.0f;
			solveRow(std::span<const LayoutItem>(s.solveItems), solveCount,
				std::max(0.0f, mainSize - gaps), std::span<float>(s.solveTracks));
			if (solveCount == 1) {
				// 单一可见子项：整个内容区作为它的可用矩形，再应用显式尺寸规则
				const LayoutItem& item = s.solveItems[0];
				if (item.hasFixed || item.hasPref) s.solveTracks[0] = item.hint;
				else if (item.mn > 0.0f || item.mx < 1.0e9f)
					s.solveTracks[0] = std::clamp(mainSize, item.mn, item.mx);
				else s.solveTracks[0] = mainSize;
			}
		}
		float mainPos = column ? s.content.y : s.content.x;
		for (std::size_t k = 0; k < solveCount; ++k) {
			const std::size_t i = s.solveMap[k];
			const FrameItem& entry = s.frame[i];
			const LayoutItem& item = s.solveItems[k];
			const Axis& crossAxis = column ? entry.placement.horizontal : entry.placement.vertical;
			const Align crossAlign = column ? entry.placement.alignX : entry.placement.alignY;
			LayoutItem crossItem;   // 交叉轴：用同一测量的交叉字段求解
			crossItem.hint = item.cross;
			crossItem.mn = item.crossMin;
			crossItem.mx = item.crossMax;
			WlAxisSolve cross = wlSolveAxis(crossAxis, crossItem, crossAlign,
				column ? contentSize.w : contentSize.h);
			// 交叉轴固定尺寸覆盖：优先于 Fill 跨度
			if (item.crossFixed >= 0.0f) {
				cross.size = std::min(item.crossFixed, column ? contentSize.w : contentSize.h);
			}
			const Rect r = column
				? Rect{s.content.x + cross.pos, mainPos, cross.size, s.solveTracks[k]}
				: Rect{mainPos, s.content.y + cross.pos, s.solveTracks[k], cross.size};
			s.rects[i] = r;
			s.explicitWidth[i] = static_cast<char>(
				entry.explicitPlacement && (column ? crossAxis.isSpan() : false));
			s.explicitHeight[i] = static_cast<char>(
				entry.explicitPlacement && (column ? false : crossAxis.isSpan()));
			mainPos += s.solveTracks[k] + spacing;
		}
	}
	else {
		for (std::size_t i = 0; i < count; ++i) {
			const FrameItem& entry = s.frame[i];
			const Chrome& chrome = entry.widget.chrome();
			if (!chrome.shown()) continue;
			const Size natural = entry.widget.hint(contentSize);
			const LayoutItem itemX = makeLayoutItemCore(natural, entry.widget.policy(), chrome.stretch,
				chrome.sizeOrEmpty(), true);
			const LayoutItem itemY = makeLayoutItemCore(natural, entry.widget.policy(), chrome.stretch,
				chrome.sizeOrEmpty(), false);
			const WlAxisSolve x = wlSolveAxis(entry.placement.horizontal, itemX, entry.placement.alignX, contentSize.w);
			const WlAxisSolve y = wlSolveAxis(entry.placement.vertical, itemY, entry.placement.alignY, contentSize.h);
			s.rects[i] = wlMakeRect(x, y, s.content);
			s.explicitWidth[i] = static_cast<char>(entry.explicitPlacement && entry.placement.horizontal.isSpan());
			s.explicitHeight[i] = static_cast<char>(entry.explicitPlacement && entry.placement.vertical.isSpan());
		}
	}

	// —— 绘制：整块裁剪到内容区，超出父边界的绘制与命中都不可见 ——
	const Vec2 savedCursor = backend::GetCursorPos();
	backend::SetCursorPos(Vec2{available.x, available.y});
	const Vec2 screenOrigin = backend::GetCursorScreenPos();
	const Vec2 clipMin{screenOrigin.x + s.padding.left, screenOrigin.y + s.padding.top};
	const Vec2 clipMax{clipMin.x + s.content.w, clipMin.y + s.content.h};
	if (s.content.w > 0.0f && s.content.h > 0.0f) {
		backend::PushClipRect(clipMin, clipMax, true);
	}
	// 叠放/锚点策略允许重叠：只有“更上层还有交互控件”的层需要 AllowOverlap
	// （允许后继层抢走命中）；最上层的交互控件保持普通 hover 语义，不受延迟影响。
	const bool overlapStrategy = s.strategy == Strategy::Overlay || s.strategy == Strategy::Anchor;
	std::size_t topInteractive = count;
	if (overlapStrategy) {
		for (std::size_t i = count; i-- > 0;) {
			if (!s.frame[i].placement.pointerPassthrough) {
				topInteractive = i;
				break;
			}
		}
	}
	auto drawOne = [&](std::size_t i) {
		const FrameItem& entry = s.frame[i];
		if (!entry.widget.valid()) return;
		if (s.findAlive(entry.widget.object) < 0) return;   // 绘制期间被移除：本帧跳过
		const Rect& r = s.rects[i];
		if (r.w <= 0.0f || r.h <= 0.0f) return;
		if (r.x + r.w <= s.content.x || r.y + r.h <= s.content.y
			|| r.x >= s.content.x + s.content.w || r.y >= s.content.y + s.content.h) return;
		const SizeAuthorityScope authority{SizeAuthority{
			s.explicitWidth[i] != 0, s.explicitHeight[i] != 0}};
		if (entry.placement.pointerPassthrough) {
			// 装饰层：照常绘制（保持按登记顺序的视觉层叠），但不清走下层 hover/激活，
			// 且自身 item 不参与交互（Disabled 只影响命中，不改变外观）。
			backend::BeginHoverIsolation();
			backend::PushItemFlagDisabled();
			entry.widget.draw(r);
			backend::PopItemFlag();
			backend::EndHoverIsolation();
			return;
		}
		if (overlapStrategy && i < topInteractive) backend::PushItemFlagAllowOverlap();
		entry.widget.draw(r);
		if (overlapStrategy && i < topInteractive) backend::PopItemFlag();
	};
	// 按登记顺序从底到顶绘制
	for (std::size_t i = 0; i < count; ++i) drawOne(i);
	if (s.content.w > 0.0f && s.content.h > 0.0f) backend::PopClipRect();
	backend::SetCursorPos(savedCursor);

	s.drawing = false;
	return s.content;
}

} // namespace Mk::wg2::detail