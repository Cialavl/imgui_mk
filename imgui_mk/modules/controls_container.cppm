export module mkui:controls_container;
import std;
import :types;
import :backend;
import :widget;
import :layout;

// Mk::wg2 编译期容器/复合控件。
// 旧 wg 里这些控件通过 node.add 挂运行时子节点；这里改为模板参数 children。
// 原生绘制/度量一律经 Mk::wg2::backend；本分区的公开签名不出现任何原生类型。

namespace Mk::wg2::detail {

// backend 未覆盖的少量原生操作：本分区内部使用，实现在 src/controls_container_local.cpp。
// （非导出声明：模板实例化时按定义期已解析的符号链接，不进入公开 API。）
// 名字带本分区前缀：同一模块里其它分区也可能放同名 detail 辅助，避免重复定义。
Vec2 containerItemRectMin();
Vec2 containerItemRectMax();
float containerStyleIndentSpacing();
float containerStyleWindowRounding();
bool containerCollapsingHeaderVisible(std::string_view label, bool* visible, TreeNodeFlags flags);
bool containerScrollDebugEnabled();
void containerScrollDebugLog(const char* tag, float scrollY, float scrollMaxY);
void containerScrollDebugLog(const char* tag, float scrollY, float scrollMaxY, float contentH, float windowH);

} // namespace Mk::wg2::detail

export namespace Mk::wg2 {

// ============ SubWindow（独立滚动的子窗口区域） ============

template<FixedString Id, class... Children>
struct SubWindow {
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	float width = 0.0f;    // 0 = 填满可用宽度
	float height = 0.0f;   // 0 = 按内容
	bool border = true;
	Vec2 padding{-1.0f, -1.0f};   // 内容内边距：<0 用主题 WindowPadding
	float spacing = -1.0f;
	std::string idname;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		const float w = width > 0.0f ? width : avail.w;
		if (height > 0.0f) return Size{w, height};

		const float sp = spacing >= 0.0f ? spacing : backend::Style().itemSpacing.y;
		const Vec2 wpad = backend::Style().windowPadding;
		const float pad = wpad.y * 2.0f;
		// 子窗口内容区比外框窄（左右 WindowPadding）：量子项时按内容宽，绘制时才能对齐
		const float innerW = std::max(0.0f, w - wpad.x * 2.0f);
		float h = 0.0f;
		std::size_t n = 0;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).visible) return;
				h += hintOf(child, Size{innerW, avail.h}).h;
				++n;
			};
			(one(c), ...);
		}, children);
		if (n > 1) h += sp * static_cast<float>(n - 1);
		return Size{w, n == 0 ? avail.h : h + pad};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const float hGuard = r.h > 1.0f ? r.h : backend::GetFrameHeight() * 2.0f;
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (padding.x >= 0.0f) backend::PushStyleVarVec2(StyleVar::WindowPadding, padding);
		const bool open = backend::BeginChild(cid, Vec2{r.w, hGuard},
			border ? childflags::Borders : childflags::None, 0);
		if (open) {
			if (detail::containerScrollDebugEnabled()) {
				const Vec2 crMin = backend::GetWindowContentRegionMin();
				const Vec2 crMax = backend::GetWindowContentRegionMax();
				detail::containerScrollDebugLog(cid, backend::GetScrollY(), backend::GetScrollMaxY(),
					crMax.y - crMin.y, backend::GetWindowHeight());
			}
			// 子项按内容区（去掉左右 WindowPadding）定位与定宽，否则右侧标签会被子窗口裁掉
			const Vec2 origin = backend::GetCursorPos();
			const float innerW = std::max(0.0f, backend::GetContentRegionAvail().x);
			const float sp = spacing >= 0.0f ? spacing : backend::Style().itemSpacing.y;
			float y = 0.0f;
			std::apply([&](auto&... c) {
				auto one = [&](auto& child) {
					if (!widgetChrome(child).visible) return;
					const Size s = hintOf(child, Size{innerW, r.h - y});
					drawWidget(child, Rect{origin.x, origin.y + y, innerW, s.h});
					y += s.h + sp;
				};
				(one(c), ...);
			}, children);
		}
		backend::EndChild();   // BeginChild 即使返回 false 也必须配对 EndChild
		if (padding.x >= 0.0f) backend::PopStyleVar();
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
using Panel = SubWindow<Id, Children...>;

// ============ Tab / TabBar（编译期页签：按钮页签条 + 可见内容区） ============
//
// 页签条由本控件自己排版（每个页签是一颗按钮），当前页的内容排在条下面；
// 非当前页的内容用引擎的 setVisible 关掉——不参与布局/命中/绘制，也不会画到邻居上。
//   · 页签内容区的「可见/隐藏」归 TabBar 所有：每帧按 active 下发（应用不要自己 setVisible(Tab)，
//     要隐藏整页用 Tab::open 或把该页从树里去掉）；TabBar 自身显隐才用 setVisible(TabBar)。
//
// 不用原生页签栏：原生页签栏的右缘取自「窗口工作区右缘」（WorkRect.Max.x），
// 放进比窗口窄的容器（侧边导航右侧的内容列、卡片、网格单元、停靠面板）时，
// 条与内容会按整窗坐标空间排版——跨列、压到侧边导航上、或右侧被裁掉（显示不全）。
// 这里所有几何都从容器给的 Rect 推出来，并整体裁剪到该 Rect。

namespace detail {

// 页签按钮宽：文本 + 内边距。hint（条自然宽）与 draw（逐颗排布）共用一份公式，避免两处漂移
inline float tabHeaderWidth(const char* text, float padX) {
	const float tw = cachedTextSize(text ? std::string_view(text) : std::string_view{}).x;
	return tw + padX * 2.0f + backend::Style().itemInnerSpacing.x * 2.0f;
}
inline float tabBarHeight() { return backend::GetFrameHeight(); }

// 子项类别：TabItemButton 用 tabButton 标记自己只占页签条；其余子项按 Tab（页）处理
template<class C>
consteval bool isStripButton() { return requires { C::tabButton; }; }

template<class... Cs>
consteval std::size_t countTabPages() {
	std::size_t n = 0;
	((n += (isStripButton<Cs>() ? std::size_t{0} : std::size_t{1})), ...);
	return n;
}

template<class T>
concept HasOpenMember = requires(const T& t) { t.open; };

// 页签是否已关闭（Tab::open 非空且为 false）
template<class T>
inline bool tabClosed(const T& tab) {
	if constexpr (requires { tab.open; }) return tab.open != nullptr && !*tab.open;
	else return false;
}

} // namespace detail

template<FixedString Id, class... Children>
struct Tab {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	std::string title;
	bool* open = nullptr;            // 非空：页签带关闭按钮；置 false 后整页隐藏
	TabItemFlags flags = 0;          // 兼容字段：只有 SetSelected 有意义（切到该页并保持）

	Size hint(const Size& avail) const {
		// 内容纵向堆叠（与 draw 一致）：宽取最大、高求和；avail 原样下传
		// （需要「填满剩余高度」的内容如 ChildRegion/Chart 依赖 avail.h）。
		// 不看自己的 visible：可见性由 TabBar 按当前页下发，否则切页当帧会量成 0 高。
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!renderable(child)) return;
				const Size s = hintOf(child, avail);
				w = std::max(w, s.w);
				h += s.h;
			};
			(one(c), ...);
		}, children);
		return Size{w, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		// 有矩形（TabBar 驱动）：严格按 r 定位 + 裁剪，内容绝不越出内容区；
		// 剩余高度逐行下传（与 SubWindow 一致），填满型子控件才有高度可用。
		// 无矩形（流式上下文）：沿用当前光标逐行排布。
		const bool bounded = r.w > 0.0f && r.h > 0.0f;
		const Vec2 cursor = backend::GetCursorPos();
		const Vec2 clipMin = backend::GetCursorScreenPos();
		if (bounded) backend::PushClipRect(clipMin, Vec2{clipMin.x + r.w, clipMin.y + r.h}, true);
		const float x = bounded ? r.x : cursor.x;
		const float w = bounded ? r.w : std::max(0.0f, backend::GetContentRegionAvail().x);
		const float bottom = bounded ? r.y + r.h : 0.0f;
		float y = bounded ? r.y : cursor.y;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (!renderable(child)) return;
				const Size s = hintOf(child, Size{w, bounded ? std::max(0.0f, bottom - y) : 0.0f});
				drawWidget(child, Rect{x, y, w, s.h});
				y += s.h;
			};
			(one(c), ...);
		}, children);
		if (bounded) backend::PopClipRect();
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

template<FixedString Id>
struct TabItemButton {
	static constexpr auto id = Id;
	static constexpr bool tabButton = true;   // 标记：TabBar 把它排在页签条里，而不是当内容页
	std::string title;
	TabItemFlags flags = 0;                   // 条上按钮认 tabitemflags::Trailing（贴条右端）
	std::function<void()> onClick;

	Size hint(const Size&) const { return Size{}; }   // 只占页签条，不占页面内容区
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect& r) {
		// 页签条给定了矩形就按矩形画（宽度由条统一分配），流式上下文按自然宽
		const bool bounded = r.w > 0.0f && r.h > 0.0f;
		const char* label = title.empty() ? " " : title.c_str();
		if (bounded) backend::SetCursorPos(Vec2{r.x, r.y});
		const bool pressed = bounded
			? backend::Button(label, Vec2{r.w, r.h})
			: backend::Button(label);
		if (pressed && onClick) onClick();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class... Children>
struct TabBar {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	std::string idname;               // 兼容字段：不再有原生页签栏 ID，绘制身份由控件 Id 决定
	TabBarFlags flags = 0;            // 兼容字段：静态页签不能重排，Reorderable 等原生条 flags 不再生效
	std::string closeRequest;         // 关闭标题匹配的第一个页签（该页有 open 指针时置 false）
	int active = 0;                   // 当前页序号（只数 Tab 子项，TabItemButton 不计入）
	float barHeight = 0.0f;           // 页签条高度；0 = 按 padding.y / FramePadding 算（或一帧高）
	float spacing = -1.0f;            // 页签条与内容区之间；<0 = ItemSpacing.y
	Vec2 padding{-1.0f, -1.0f};       // 页签按钮内边距；<0 = FramePadding（X 参与宽度、Y 参与条高）

	// 页数（编译期已知：只数 Tab 子项）
	static constexpr int pageCount() { return static_cast<int>(detail::countTabPages<Children...>()); }

	// 切页：越界夹到合法范围
	void select(int page) {
		const int n = pageCount();
		active = n > 0 ? std::clamp(page, 0, n - 1) : 0;
	}

	// 第 page 个页签按钮的宽度（供测试/应用算点击位置。不含条内间距，也不含右缘截断）
	float headerWidth(int page) const {
		float w = 0.0f;
		std::size_t idx = 0;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				using C = std::remove_cvref_t<decltype(child)>;
				if constexpr (!detail::isStripButton<C>()) {
					if (static_cast<int>(idx) == page) w = stripItemWidth(child);
					++idx;
				}
				(void)child;
			};
			(one(c), ...);
		}, children);
		return w;
	}

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		const float bar = barHeightOf();
		const float gap = spacingOf();
		// 内容区拿得到的高度：avail.h 有值就扣掉条与间距，填满型内容（ChildRegion 等）才不会量成 0 高
		const float contentAvail = avail.h > 0.0f ? std::max(0.0f, avail.h - bar - gap) : 0.0f;
		const int page = resolvedPage();
		float contentH = 0.0f, contentW = 0.0f;
		if (page >= 0) {
			std::size_t idx = 0;
			std::apply([&](const auto&... c) {
				auto one = [&](const auto& child) {
					using C = std::remove_cvref_t<decltype(child)>;
					if constexpr (!detail::isStripButton<C>()) {
						if (static_cast<int>(idx) == page) {
							const Size s = hintOf(child, Size{avail.w, contentAvail});
							contentH = s.h;
							contentW = s.w;
						}
						++idx;
					}
					(void)child;
				};
				(one(c), ...);
			}, children);
		}
		return Size{std::max(avail.w, std::max(stripWidth(), contentW)), bar + gap + contentH};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		consumeCloseRequest();          // 关闭请求与几何无关：先消费，别因本帧尺寸退化成残留
		if (!(r.w > 0.0f) || !(r.h > 0.0f)) return;
		const backend::StyleSnapshot st = backend::Style();
		const float bar = std::min(barHeightOf(), r.h);
		const float gap = spacingOf();
		const Vec2 saved = backend::GetCursorPos();
		const Vec2 clipMin = backend::GetCursorScreenPos();   // = r 左上角（drawWidget 已按矩形定位光标）
		// 整块裁剪：页签条/内容区任何情况下都不越出控件矩形（否则会压到侧边导航等邻居上）
		backend::PushClipRect(clipMin, Vec2{clipMin.x + r.w, clipMin.y + r.h}, true);

		// —— 页签条：按声明顺序把 Tab / TabItemButton 排成一行按钮 ——
		const int pageBefore = resolvedPage();
		active = pageBefore >= 0 ? pageBefore : 0;   // 归一化 active（SetSelected / 关闭页回退都落到这里）
		const float minHeaderW = detail::tabHeaderWidth("", effPadX());   // 只剩内边距时也不画（避免 1px 按钮）
		const float rightEdge = r.x + r.w;
		// 尾巴分组（TabItemButton + Trailing）先量总宽：它们贴条右端，前导组不能压过去
		float trailingW = 0.0f;
		int trailingN = 0;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (!wantsTrailing(child)) return;
				if (!widgetChrome(child).visible) return;
				if (trailingN > 0) trailingW += st.itemSpacing.x;
				trailingW += stripItemWidth(child);
				++trailingN;
			};
			(one(c), ...);
		}, children);
		const float leadRight = rightEdge - trailingW - (trailingN > 0 ? st.itemSpacing.x : 0.0f);
		float x = r.x;
		bool firstItem = true;
		std::size_t tabIdx = 0;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				using C = std::remove_cvref_t<decltype(child)>;
				constexpr bool stripButton = detail::isStripButton<C>();
				if constexpr (stripButton) {
					if (wantsTrailing(child)) return;              // 尾巴组在第二趟画
					if (!widgetChrome(child).visible) return;      // 条上按钮的可见性归应用
				}
				else {
					// Tab 的可见性由本控件按当前页下发：条上仍要画（否则切页后找不到按钮）
					if (detail::tabClosed(child)) { ++tabIdx; return; }
				}
				if (!firstItem) x += st.itemSpacing.x;
				firstItem = false;
				const float room = leadRight - x;
				if (room < minHeaderW) {   // 条放不下：整颗不画（不做 1px 残条，也不压邻居）
					if constexpr (!stripButton) ++tabIdx;
					return;
				}
				const float bw = std::min(stripItemWidth(child), room);
				if constexpr (stripButton) {
					// 条上按钮：控件自己画（drawWidget 负责 ID/样式/禁用/item 状态），
					// 外观统一成「未选中页签」，与旁边页签同一底色
					backend::PushStyleColor(ColorSlot::Button, backend::GetStyleColorVec4(ColorSlot::Tab));
					backend::PushStyleColor(ColorSlot::ButtonHovered, backend::GetStyleColorVec4(ColorSlot::TabHovered));
					backend::PushStyleColor(ColorSlot::ButtonActive, backend::GetStyleColorVec4(ColorSlot::TabHovered));
					drawWidget(child, Rect{x, r.y, bw, bar});
					backend::PopStyleColor(3);
					x += bw;
				}
				else {
					const bool selected = static_cast<int>(tabIdx) == pageBefore;
					auto& chrome = widgetChrome(child);
					detail::StyleScope styleScope(chrome.styleOrEmpty());
					if (!chrome.enabled) backend::BeginDisabled(true);
					backend::PushID(std::string_view(child.id.data, child.id.size));   // 同名标题的页签各用各的 ID
					// 关闭按钮只在还有标题位置时画：太窄就只画标题，避免它压到前一颗页签上
					const float minTitleW = detail::tabHeaderWidth("", effPadX());
					const float closeW = (bw >= closeButtonWidth(child) + minTitleW) ? closeButtonWidth(child) : 0.0f;
					backend::PushStyleColor(ColorSlot::Button, backend::GetStyleColorVec4(selected ? ColorSlot::TabActive : ColorSlot::Tab));
					backend::PushStyleColor(ColorSlot::ButtonHovered, backend::GetStyleColorVec4(ColorSlot::TabHovered));
					backend::PushStyleColor(ColorSlot::ButtonActive, backend::GetStyleColorVec4(selected ? ColorSlot::TabActive : ColorSlot::TabHovered));
					backend::PushStyleColor(ColorSlot::Text, backend::GetStyleColorVec4(selected ? ColorSlot::Text : ColorSlot::TextDisabled));
					const bool padPushed = padding.x >= 0.0f;
					if (padPushed) backend::PushStyleVarVec2(StyleVar::FramePadding, padding);
					backend::SetCursorPos(Vec2{x, r.y});
					const std::string label = child.title.empty() ? std::string(" ") : child.title;
					const bool pressed = backend::Button(label, Vec2{std::max(1.0f, bw - closeW), bar});
					if (padPushed) backend::PopStyleVar();
					backend::PopStyleColor(4);
					if (pressed) active = static_cast<int>(tabIdx);
					if (closeW > 0.0f) {
						// 关闭按钮紧贴页签右侧（同一 ID 域：每个页签只关自己）
						backend::SetCursorPos(Vec2{x + bw - closeW, r.y});
						backend::PushStyleColor(ColorSlot::Button, backend::GetStyleColorVec4(ColorSlot::TabActive));
						backend::PushStyleColor(ColorSlot::ButtonHovered, backend::GetStyleColorVec4(ColorSlot::Text));
						backend::PushStyleColor(ColorSlot::ButtonActive, backend::GetStyleColorVec4(ColorSlot::Text));
						if (backend::Button("x##close", Vec2{closeW, bar})) *child.open = false;
						backend::PopStyleColor(3);
					}
					backend::PopID();
					if (!chrome.enabled) backend::EndDisabled();
					++tabIdx;
					x += bw;
				}
			};
			(one(c), ...);
		}, children);
		// 尾巴组：从右缘往左量，按声明顺序从 leadRight+间距 开始排（右对齐）
		if (trailingN > 0) {
			float tx = rightEdge - trailingW;
			bool firstTrailing = true;
			std::apply([&](auto&... c) {
				auto one = [&](auto& child) {
					if (!wantsTrailing(child)) return;
					if (!widgetChrome(child).visible) return;
					if (!firstTrailing) tx += st.itemSpacing.x;
					firstTrailing = false;
					const float bw = stripItemWidth(child);
					backend::PushStyleColor(ColorSlot::Button, backend::GetStyleColorVec4(ColorSlot::Tab));
					backend::PushStyleColor(ColorSlot::ButtonHovered, backend::GetStyleColorVec4(ColorSlot::TabHovered));
					backend::PushStyleColor(ColorSlot::ButtonActive, backend::GetStyleColorVec4(ColorSlot::TabHovered));
					drawWidget(child, Rect{tx, r.y, bw, bar});
					backend::PopStyleColor(3);
					tx += bw;
				};
				(one(c), ...);
			}, children);
		}

		// 页签条底线：宽度严格等于控件宽（视觉上把条与内容区隔开）
		backend::DrawLine(backend::WindowDrawList(), Vec2{clipMin.x, clipMin.y + bar},
			Vec2{clipMin.x + r.w, clipMin.y + bar}, backend::GetStyleColorU32(ColorSlot::Border), 1.0f);

		// —— 内容区：只有当前页参与绘制；其余页 setVisible(false)，整块裁剪到内容矩形 ——
		const int page = resolvedPage();   // 点击可能已改 active：同帧切到新页
		const Rect content{r.x, r.y + bar + gap, r.w, std::max(0.0f, r.h - bar - gap)};
		std::size_t idx = 0;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				using C = std::remove_cvref_t<decltype(child)>;
				if constexpr (detail::isStripButton<C>()) {
					(void)child;
				}
				else {
					const bool show = static_cast<int>(idx) == page && !detail::tabClosed(child);
					if (widgetChrome(child).visible != show) setVisible(child, show);
					if (show && content.w > 0.0f && content.h > 0.0f) drawWidget(child, content);
					++idx;
				}
			};
			(one(c), ...);
		}, children);

		backend::PopClipRect();
		backend::SetCursorPos(saved);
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

private:
	float spacingOf() const { return spacing >= 0.0f ? spacing : backend::Style().itemSpacing.y; }

	float effPadX() const { return padding.x >= 0.0f ? padding.x : backend::Style().framePadding.x; }

	// 页签条高度：显式 barHeight > padding.y 推导 > 一帧高（X/Y 对称：padding.y 同时决定条高与文字位置）
	float barHeightOf() const {
		if (barHeight > 0.0f) return barHeight;
		if (padding.y >= 0.0f) return backend::GetFontSize() + padding.y * 2.0f;
		return detail::tabBarHeight();
	}

	// 关闭按钮宽（方形，贴页签右侧）；没有 open 指针的页签返回 0
	static float closeButtonWidth(const auto& tab) {
		// 注意：MSVC 在「类模板的静态成员函数模板」里对推导参数直接写
		// `if constexpr (requires { tab.open; })` 会错误地求值为 false（本仓实测），
		// 因此用命名空间作用域的命名 concept 做探测（同样语义，稳定）。
		using TabT = std::remove_cvref_t<decltype(tab)>;
		if constexpr (detail::HasOpenMember<TabT>) {
			if (tab.open != nullptr) return backend::GetFrameHeight();
		}
		(void)tab;
		return 0.0f;
	}

	// 条上按钮是否要求贴右端（TabItemButton::flags & Trailing）
	static bool wantsTrailing(const auto& child) {
		using C = std::remove_cvref_t<decltype(child)>;
		if constexpr (detail::isStripButton<C>()) return (child.flags & tabitemflags::Trailing) != 0;
		else return false;
	}

	// 一个条上条目的总宽（页签 = 文本按钮 + 可选关闭按钮）
	float stripItemWidth(const auto& child) const {
		using C = std::remove_cvref_t<decltype(child)>;
		float w = detail::tabHeaderWidth(child.title.c_str(), effPadX());
		if constexpr (!detail::isStripButton<C>()) w += closeButtonWidth(child);
		return w;
	}

	// 页签条的自然宽（hint 用：放进 HBox/Grid 时按它占位）
	float stripWidth() const {
		const float sp = backend::Style().itemSpacing.x;
		float w = 0.0f;
		bool first = true;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				using C = std::remove_cvref_t<decltype(child)>;
				if constexpr (detail::isStripButton<C>()) {
					if (!widgetChrome(child).visible) return;
				}
				else if (detail::tabClosed(child)) {
					return;
				}
				if (!first) w += sp;
				first = false;
				w += stripItemWidth(child);
			};
			(one(c), ...);
		}, children);
		return w;
	}

	// 当前应显示的页：SetSelected 强制 > active；夹到合法范围；当前页被关闭则退到第一个未关闭页
	int resolvedPage() const {
		const int n = pageCount();
		if (n <= 0) return -1;
		int forced = -1;
		int firstOpen = -1;
		std::size_t idx = 0;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				using C = std::remove_cvref_t<decltype(child)>;
				if constexpr (!detail::isStripButton<C>()) {
					const int i = static_cast<int>(idx);
					if (!detail::tabClosed(child)) {
						if (firstOpen < 0) firstOpen = i;
						if constexpr (requires { child.flags; }) {
							if (child.flags & tabitemflags::SetSelected) forced = i;
						}
					}
					++idx;
				}
				(void)child;
			};
			(one(c), ...);
		}, children);
		int page = std::clamp(forced >= 0 ? forced : active, 0, n - 1);
		if (firstOpen >= 0 && page != firstOpen) {
			// 该页已被关闭（open == false）→ 落到第一个未关闭页
			bool closed = false;
			std::size_t k = 0;
			std::apply([&](const auto&... c) {
				auto one = [&](const auto& child) {
					using C = std::remove_cvref_t<decltype(child)>;
					if constexpr (!detail::isStripButton<C>()) {
						if (static_cast<int>(k) == page && detail::tabClosed(child)) closed = true;
						++k;
					}
					(void)child;
				};
				(one(c), ...);
			}, children);
			if (closed) page = firstOpen;
		}
		return page;
	}

	// closeRequest：按标题找到第一个页签（有 open 指针就置 false），然后消费掉请求
	void consumeCloseRequest() {
		if (closeRequest.empty()) return;
		bool matched = false;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				using C = std::remove_cvref_t<decltype(child)>;
				if constexpr (!detail::isStripButton<C>()) {
					if (!matched && child.title == closeRequest) {
						matched = true;
						if constexpr (requires { child.open; }) {
							if (child.open != nullptr) *child.open = false;
						}
					}
				}
				(void)child;
			};
			(one(c), ...);
		}, children);
		closeRequest.clear();
	}
};

// ============ Collapsing（折叠面板，单编译期子控件） ============

template<FixedString Id, class Child>
struct Collapsing {
	static constexpr auto id = Id;

	Child child;
	std::string title;
	bool defaultOpen = false;
	TreeNodeFlags flags = 0;
	bool* visible = nullptr;   // 非空时显示原生关闭按钮
	// 上一帧是否展开：hint 据此感知开合（首帧取 defaultOpen，保证 hint/draw 顺序确定）
	mutable bool lastOpen = defaultOpen;

	Size hint(const Size& avail) const {
		const float header = backend::GetFrameHeight() + backend::Style().itemSpacing.y;
		if (!lastOpen) return Size{avail.w, header};   // 收起：只占表头一行
		const Size cs = hintOf(child, avail);
		return Size{std::max(avail.w, cs.w), header + cs.h};
	}

	Policy policy() const { return policyOf(child); }

	void draw(const Rect& r) {
		const TreeNodeFlags effective = flags | (defaultOpen ? treeflags::DefaultOpen : 0u);
		const char* label = title.empty() ? id.data : title.c_str();
		lastOpen = visible
			? detail::containerCollapsingHeaderVisible(label, visible, effective)
			: backend::CollapsingHeader(label, effective);
		if (lastOpen) {
			const float header = backend::GetFrameHeight() + backend::Style().itemSpacing.y;
			const Rect inner{r.x, r.y + header, r.w, std::max(0.0f, r.h - header)};
			drawWidget(child, inner);
		}
	}

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: Collapsing child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 可滚动区：无标题的 SubWindow（带边框、内容超出即滚动），语义别名
template<FixedString Id, class... Children>
using ScrollArea = SubWindow<Id, Children...>;

// 命令式子区域：对应原生 BeginChild/EndChild 用法
//   region.body = [&](const Vec2& inner){ ... 在这里画任意内容 ... };
//   区域大小由布局给定，内边距/边框/滚动条由本控件统一处理
template<FixedString Id>
struct ChildRegion {
	static constexpr auto id = Id;

	Vec2 padding{-1.0f, -1.0f};        // <0 用主题 WindowPadding
	float height = 0.0f;               // >0 固定高（hint 用），0 = 填满可用高
	bool border = false;
	WindowFlags flags = 0;
	std::string idname;
	std::function<void(const Vec2&)> body;   // 收到内容区左上角

	Size hint(const Size& avail) const { return Size{avail.w, height > 0.0f ? height : avail.h}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		backend::SetCursorPos(Vec2{r.x, r.y});   // 容器给的矩形是窗口局部坐标：先按它定位
		const Vec2 sz(r.w > 0.0f ? r.w : 1.0f, r.h > 0.0f ? r.h : 1.0f);
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (padding.x >= 0.0f) backend::PushStyleVarVec2(StyleVar::WindowPadding, padding);
		const bool open = backend::BeginChild(cid, sz, border ? childflags::Borders : childflags::None, flags);
		if (open) {
			static const bool dbgScroll = detail::containerScrollDebugEnabled();
			if (dbgScroll) {
				detail::containerScrollDebugLog(cid, backend::GetScrollY(), backend::GetScrollMaxY());
			}
			const Vec2 cp = backend::GetCursorPos();
			if (body) body(cp);
		}
		backend::EndChild();   // 即使 BeginChild 返回 false 也必须配对
		if (padding.x >= 0.0f) backend::PopStyleVar();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ Card（卡片容器：底色 + 圆角 + 描边 + 内边距） ============
// 应用层不直接画背景：卡片样式统一由框架提供。
//   - 单个子控件（通常是 HBox/VBox 组成的行/列）
//   - margin 外面距、padding 内边距、rounding 圆角、background 底色、border 描边

template<FixedString Id, class Child>
struct Card {
	static constexpr auto id = Id;

	Child child;

	float marginX = -1.0f, marginY = -1.0f;     // <0 → WindowPadding
	float paddingX = -1.0f, paddingY = -1.0f;   // <0 → WindowPadding
	float rounding = -1.0f;                     // <0 → WindowRounding
	bool border = true;
	ColorSlot background = ColorSlot::MenuBarBg;   // 主题色，随换肤

	Size hint(const Size& avail) const {
		const float mx = marginX >= 0.0f ? marginX : backend::Style().windowPadding.x;
		const float my = marginY >= 0.0f ? marginY : backend::Style().windowPadding.y;
		const float px = paddingX >= 0.0f ? paddingX : backend::Style().windowPadding.x;
		const float py = paddingY >= 0.0f ? paddingY : backend::Style().windowPadding.y;
		const Size inner = hintOf(child, Size{std::max(0.0f, avail.w - (mx + px) * 2.0f), 0.0f});
		return Size{inner.w + (mx + px) * 2.0f, inner.h + (my + py) * 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const float mx = marginX >= 0.0f ? marginX : backend::Style().windowPadding.x;
		const float my = marginY >= 0.0f ? marginY : backend::Style().windowPadding.y;
		const float px = paddingX >= 0.0f ? paddingX : backend::Style().windowPadding.x;
		const float py = paddingY >= 0.0f ? paddingY : backend::Style().windowPadding.y;

		const Rect box{r.x + mx, r.y + my,
			std::max(0.0f, r.w - mx * 2.0f), std::max(0.0f, r.h - my * 2.0f)};
		if (box.w <= 0.0f || box.h <= 0.0f) return;

		const Vec2 p = backend::GetCursorScreenPos();
		const backend::NativeDrawList dl = backend::WindowDrawList();
		const float rad = rounding >= 0.0f ? rounding : detail::containerStyleWindowRounding();
		const Vec2 p0(p.x + (box.x - r.x), p.y + (box.y - r.y));
		const Vec2 p1(p0.x + box.w, p0.y + box.h);
		backend::DrawRectFilled(dl, p0, p1, backend::GetStyleColorU32(background), rad);
		if (border) backend::DrawRect(dl, p0, p1, backend::GetStyleColorU32(ColorSlot::Border), rad, 1.0f);   // 1.92：AddRect 参数序

		const Rect content{box.x + px, box.y + py,
			std::max(0.0f, box.w - px * 2.0f), std::max(0.0f, box.h - py * 2.0f)};
		layout(child, content);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 导航树 / 页面宿主（框架层） ============
//   NavTree  : 侧栏导航树（WinUI NavigationView 风格）：分组节点可展开/收起，叶子节点就是页
//   PageHost : 按页序号渲染一页（类型擦除的渲染回调）
//   PageBook : 用布局容器 HBox<NavTree, PageHost> 组合页簿——宽度切分交给布局引擎
//              （导航固定 em 宽度，宿主 stretch 吃剩余），页簿只下发/收回选中页。
//   选中页归 PageBook 所有；分组展开状态归导航控件自己（控件数据，不经过引擎登记）。

namespace detail {

// 按可用宽度截断并加省略号（UTF-8 安全，按当前字体度量）
inline std::string ellipsizeToWidth(const char* text, float avail) {
	return ellipsize(std::string_view(text ? text : ""), avail);
}

} // namespace detail

// ---------- 导航树 ----------

struct NavNode {
	std::string label;
	bool group = false;        // true = 分组节点（可展开），false = 页
	bool expanded = true;      // 分组的展开状态
	std::vector<NavNode> children;
};

template<FixedString Id>
struct NavTree {
	static constexpr auto id = Id;

	std::vector<NavNode> roots;
	int selected = 0;                // 选中页序号（DFS 叶子顺序）：页簿每帧写入，点击时回写
	std::vector<std::size_t> open_;  // 建树时的打开路径（下标链；不存指针，避免扩容失效）

	// —— 建树：声明顺序即 DFS 叶子顺序 ——
	// addGroup 开一个顶层分组（自动结束上一个顶层分组），其后的 addPage 进入该组
	void addGroup(std::string title) {
		open_.clear();
		roots.push_back(NavNode{std::move(title), true, true, {}});
		open_.push_back(roots.size() - 1);
	}
	// 在当前分组里再开一个子分组（可嵌套）
	void beginGroup(std::string title) {
		auto& kids = currentChildren();
		kids.push_back(NavNode{std::move(title), true, true, {}});
		open_.push_back(kids.size() - 1);
	}
	void endGroup() {
		if (!open_.empty()) open_.pop_back();
	}
	// 叶子节点（页）：放进当前分组，没有分组时挂在根上
	void addPage(std::string title) {
		currentChildren().push_back(NavNode{std::move(title), false, true, {}});
	}

	int pageCount() const { return countLeaves(roots); }

	// 第 page 个叶子的文本；越界返回空串
	const char* pageTitle(int page) const {
		int idx = 0;
		const char* hit = titleAt(roots, page, idx);
		return hit ? hit : "";
	}

	// 可见行数（收起的分组不显示子项）
	int visibleRows() const { return countVisible(roots); }

	Size hint(const Size& avail) const {
		const float rowH = backend::GetFrameHeight();
		return Size{avail.w > 0.0f ? avail.w : 12.0f * backend::GetFontSize(),
			rowH * static_cast<float>(visibleRows())};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		// BeginChild 即使返回 false 也必须配对 EndChild
		backend::SetCursorPos(Vec2{r.x, r.y});   // 按矩形定位（容器给窗口局部坐标）
		// 侧栏：比内容区略深一档的底色 + 内边距，形成清晰的层级
		backend::PushStyleColor(ColorSlot::ChildBg, backend::GetStyleColorVec4(ColorSlot::MenuBarBg));
		backend::PushStyleVarVec2(StyleVar::WindowPadding, Vec2{8.0f, 8.0f});
		const bool open = backend::BeginChild("wg2_navtree", Vec2{r.w, r.h}, childflags::Borders, 0);
		if (open) {
			backend::PushStyleVarVec2(StyleVar::ItemSpacing, Vec2{backend::Style().itemSpacing.x, 4.0f});
			int leaf = 0;
			drawNodes(roots, 0, leaf);
			backend::PopStyleVar();
		}
		backend::EndChild();
		backend::PopStyleVar();
		backend::PopStyleColor();
	}

	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
private:
	std::vector<NavNode>& currentChildren() {
		std::vector<NavNode>* kids = &roots;
		for (const std::size_t i : open_) {
			if (i >= kids->size()) return roots;   // 兜底：路径失效就回根
			kids = &(*kids)[i].children;
		}
		return *kids;
	}

	static int countLeaves(const std::vector<NavNode>& nodes) {
		int n = 0;
		for (const auto& node : nodes) n += node.group ? countLeaves(node.children) : 1;
		return n;
	}

	static int countVisible(const std::vector<NavNode>& nodes) {
		int n = 0;
		for (const auto& node : nodes) {
			++n;
			if (node.group && node.expanded) n += countVisible(node.children);
		}
		return n;
	}

	static const char* titleAt(const std::vector<NavNode>& nodes, int want, int& idx) {
		for (const auto& node : nodes) {
			if (node.group) {
				if (const char* hit = titleAt(node.children, want, idx)) return hit;
			} else {
				if (idx++ == want) return node.label.c_str();
			}
		}
		return nullptr;
	}

	// 一行节点：分组画箭头 + 次要色文字；叶子画选中强调条 + 正文色
	void drawNodes(std::vector<NavNode>& nodes, int depth, int& leaf) {
		const backend::StyleSnapshot st = backend::Style();
		const float rowH = backend::GetFrameHeight();
		const float indentStep = detail::containerStyleIndentSpacing() * 0.62f;
		const backend::NativeDrawList dl = backend::WindowDrawList();

		bool first = true;
		for (auto& node : nodes) {
			if (node.group && depth == 0 && !first) backend::Dummy(Vec2{0.0f, st.itemSpacing.y * 1.5f});
			first = false;
			backend::PushID(static_cast<const void*>(&node));
			if (depth > 0) backend::SetCursorPosX(backend::GetCursorPos().x + static_cast<float>(depth) * indentStep);

			const bool isLeaf = !node.group;
			const bool sel = isLeaf && leaf == selected;
			const float rowW = backend::GetContentRegionAvail().x;
			const bool pressed = backend::Selectable("##row", sel, selectableflags::None, Vec2{rowW, rowH});

			const Vec2 rmin = detail::containerItemRectMin();
			const Vec2 rmax = detail::containerItemRectMax();
			const float cy = 0.5f * (rmin.y + rmax.y);
			float textX = rmin.x + st.framePadding.x;

			if (node.group) {
				// 展开箭头：两笔线画出来，和字体无关（▸ / ▾）
				const float a = backend::GetFontSize() * 0.20f;
				const Color32 arrow = backend::GetStyleColorU32(ColorSlot::Text, 0.80f);
				if (node.expanded) {
					backend::DrawLine(dl, Vec2{textX - a, cy - a * 0.55f}, Vec2{textX, cy + a * 0.45f}, arrow, 1.0f);
					backend::DrawLine(dl, Vec2{textX + a, cy - a * 0.55f}, Vec2{textX, cy + a * 0.45f}, arrow, 1.0f);
				} else {
					backend::DrawLine(dl, Vec2{textX - a * 0.55f, cy - a}, Vec2{textX + a * 0.45f, cy}, arrow, 1.0f);
					backend::DrawLine(dl, Vec2{textX - a * 0.55f, cy + a}, Vec2{textX + a * 0.45f, cy}, arrow, 1.0f);
				}
				textX += a * 2.0f + st.itemInnerSpacing.x;
				const float avail = rmax.x - textX - st.framePadding.x;
				const std::string clipped = detail::ellipsizeToWidth(node.label.c_str(), avail);
				backend::DrawText(dl, Vec2{textX, cy - backend::GetTextLineHeight() * 0.5f},
					clipped, backend::GetStyleColorU32(ColorSlot::TextDisabled), 0.0f);
				if (pressed) node.expanded = !node.expanded;
			} else {
				textX += indentStep * 0.25f;
				const float avail = rmax.x - textX - st.framePadding.x;
				const std::string clipped = detail::ellipsizeToWidth(node.label.c_str(), avail);
				backend::DrawText(dl, Vec2{textX, cy - backend::GetTextLineHeight() * 0.5f},
					clipped, sel ? backend::GetStyleColorU32(ColorSlot::CheckMark) : backend::GetStyleColorU32(ColorSlot::Text), 0.0f);
				if (sel) {
					// WinUI 式左侧强调条（贴在行首）
					const float barW = std::max(2.0f, backend::GetFontSize() * 0.16f);
					const float pad = st.framePadding.y * 0.5f;
					backend::DrawRectFilled(dl, Vec2{rmin.x + 1.0f, rmin.y + pad},
						Vec2{rmin.x + 1.0f + barW, rmax.y - pad},
						backend::GetStyleColorU32(ColorSlot::CheckMark), barW * 0.5f);
				}
				if (pressed) selected = leaf;
			}

			backend::PopID();

			if (node.group) {
				if (node.expanded) drawNodes(node.children, depth + 1, leaf);
				else leaf += countLeaves(node.children);   // 收起也占页序号，页面索引保持稳定
			} else {
				++leaf;
			}
		}
	}
};

// ---------- 页面宿主 ----------

template<FixedString Id>
struct PageHost {
	static constexpr auto id = Id;

	int page = 0;                    // 要渲染的页序号（独立使用时）
	const int* selected = nullptr;   // 跟随某个选中页（页簿接线：与导航同帧切换）
	std::vector<std::function<void(const Rect&)>> pages;

	template<class F>
	void addPage(F&& render) { pages.push_back(std::forward<F>(render)); }

	int pageCount() const { return static_cast<int>(pages.size()); }

	Size hint(const Size& avail) const { return Size{avail.w, avail.h}; }
	Policy policy() const { return Policy{}; }

	// 页面自己负责滚动层；宿主只把矩形交给当前页
	void draw(const Rect& r) {
		const int p = selected ? *selected : page;
		const int cnt = pageCount();
		if (p < 0 || p >= cnt || !pages[static_cast<std::size_t>(p)]) return;
		// 每页独立 ID 域：各页的同名子窗口/滚动位置不再互相串（否则 30 个页面共用一个子窗口 ID）
		backend::PushID(p);
		pages[static_cast<std::size_t>(p)](r);
		backend::PopID();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 页脚占位：没有页脚时保持零高度（默认）
struct EmptyFooter {
	static constexpr auto id = Mk::wg2::Id("footer");
	Size hint(const Size&) const { return Size{0.0f, 0.0f}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 侧栏宽度（字号倍数）
inline constexpr float kNavWidthEm = 10.0f;

// ---------- 页簿：导航树 + 页面宿主，用布局容器合成 ----------
//   宽度切分交给 HBox：导航固定 em 宽度，宿主 stretch 吃掉剩余；
//   页簿只做两件事——下发选中页、收回点击。

template<FixedString Id, class Footer = EmptyFooter>
struct PageBook {
	static constexpr auto id = Id;

	using Nav  = NavTree<Mk::wg2::Id("nav")>;
	using Host = PageHost<Mk::wg2::Id("host")>;
	using Root = HBox<Id, Nav, VBox<Mk::wg2::Id("main"), Host, Footer>>;   // 导航 +（页面 + 页脚）

	static constexpr float kNavWidthEm = Mk::wg2::kNavWidthEm;

	Root root;
	int current = 0;              // 当前页序号（叶子顺序，不含分组）

	PageBook() {
		auto& n = nav();
		auto& h = host();
		h.selected = &n.selected;                     // 宿主跟随导航选中页：点击后同帧换页
		Mk::wg2::sizeOf(n).fixedWEm = kNavWidthEm;    // 导航宽度按字号
		auto& m = root.at<Mk::wg2::Id("main")>();
		Mk::wg2::setStretch(m, 1.0f);                 // 右列吃掉剩余宽度
		Mk::wg2::setStretch(h, 1.0f);                 // 页面吃掉右列剩余高度
		root.marginX = 0.0f;                         // 整块内容区自己贴边
		root.marginY = 0.0f;
	}

	Nav& nav() { return root.at<Mk::wg2::Id("nav")>(); }
	const Nav& nav() const { return root.at<Mk::wg2::Id("nav")>(); }
	Host& host() { return root.at<Mk::wg2::Id("main"), Mk::wg2::Id("host")>(); }
	const Host& host() const { return root.at<Mk::wg2::Id("main"), Mk::wg2::Id("host")>(); }
	Footer& footer() { return root.at<Mk::wg2::Id("main"), Footer::id>(); }
	const Footer& footer() const { return root.at<Mk::wg2::Id("main"), Footer::id>(); }

	template<class F>
	void addPage(std::string title, F&& render) {
		nav().addPage(std::move(title));
		host().addPage(std::forward<F>(render));
	}
	void addGroup(std::string title) { nav().addGroup(std::move(title)); }
	void beginGroup(std::string title) { nav().beginGroup(std::move(title)); }
	void endGroup() { nav().endGroup(); }

	int pageCount() const { return host().pageCount(); }

	// 选中页：越界夹到合法范围（无页时归 0）
	void select(int page) {
		const int n = pageCount();
		current = n > 0 ? std::clamp(page, 0, n - 1) : 0;
	}
	const char* currentTitle() const { return nav().pageTitle(current); }

	Size hint(const Size& avail) const { return Size{avail.w, avail.h}; }
	Policy policy() const { return policyOf(root); }

	void draw(const Rect& r) {
		nav().selected = current;                     // 选中页归页簿：导航只显示
		host().page = current;
		Mk::wg2::layout(root, r);                     // 布局容器统一切分宽度
		current = nav().selected;                     // 点击导航：收回选中页
		host().page = current;
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 对话框族：确认框 / Toast / 加载指示器 ============

// ============ 确认框（模态） ============
struct ConfirmDialog {
	static constexpr auto id = Id("confirm");

	std::string idname = "wg2_confirm";
	std::string title = "确认";
	std::string text;
	std::string okLabel = "确定";
	std::string cancelLabel = "取消";
	bool open = false;
	std::function<void()> onOk;
	std::function<void()> onCancel;

	void show(std::string t, std::string body) {
		title = std::move(t);
		text = std::move(body);
		open = true;
	}

	Size hint(const Size&) const { return Size{0.0f, 0.0f}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (open) {
			backend::OpenPopup(idname);
			open = false;
		}
		backend::SetNextWindowSize(Vec2{360.0f, 0.0f}, Cond::Appearing);
		if (!backend::BeginPopupModal(idname, nullptr, winflags::AlwaysAutoResize)) return;
		backend::TextUnformatted(title);
		backend::Separator();
		backend::TextWrapped(text);
		backend::Spacing();
		if (backend::Button(okLabel, Vec2{96.0f, 0.0f})) {
			if (onOk) onOk();
			backend::CloseCurrentPopup();
		}
		backend::SameLine();
		if (backend::Button(cancelLabel, Vec2{96.0f, 0.0f})) {
			if (onCancel) onCancel();
			backend::CloseCurrentPopup();
		}
		backend::EndPopup();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ Toast（右下角堆叠，自动过期） ============
struct ToastHost {
	static constexpr auto id = Id("toasts");

	struct Item {
		std::string text;
		float ttl = 3.0f;
		float life = 0.0f;
	};
	std::vector<Item> items;

	void toast(std::string text, float seconds = 3.0f) {
		items.push_back(Item{std::move(text), seconds > 0.0f ? seconds : 0.1f, 0.0f});
	}

	// 推进生命周期（draw 里用帧 dt；测试可直接调）
	void advance(float dt) {
		for (auto& it : items) it.life += dt;
		items.erase(std::remove_if(items.begin(), items.end(),
			[](const Item& it) { return it.life >= it.ttl; }), items.end());
	}

	Size hint(const Size&) const { return Size{0.0f, 0.0f}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		advance(backend::IO().deltaTime);
		if (items.empty()) return;
		requestFrame();   // 过期/淡出期间持续出帧（事件驱动下不会自动重绘）
		const backend::NativeDrawList dl = backend::WindowDrawList();
		// 布局 Rect 是窗口局部坐标；DrawList 用屏幕坐标，先取 Rect 原点的屏幕位置
		const Vec2 origin = backend::GetCursorScreenPos();
		const float pad = 10.0f;
		float y = origin.y + r.h - pad;
		for (auto it = items.rbegin(); it != items.rend(); ++it) {
			const float remain = it->ttl - it->life;
			const float alpha = std::min(1.0f, remain / 0.4f);   // 最后 0.4s 淡出
			const Vec2 ts = detail::cachedTextSize(it->text);
			const float w = ts.x + pad * 2.0f;
			const float h = ts.y + pad;
			const Vec2 p0{origin.x + r.w - w - pad, y - h};
			const Vec2 p1{p0.x + w, y};
			backend::DrawRectFilled(dl, p0, p1, backend::GetStyleColorU32(ColorSlot::PopupBg, alpha), 6.0f);
			backend::DrawRect(dl, p0, p1, backend::GetStyleColorU32(ColorSlot::Border, alpha), 6.0f);
			backend::DrawText(dl, Vec2{p0.x + pad, p0.y + pad * 0.5f},
				it->text, backend::GetStyleColorU32(ColorSlot::Text, alpha), 0.0f);
			y -= h + 6.0f;
		}
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 加载指示器（不确定进度） ============
template<FixedString Id>
struct Spinner {
	static constexpr auto id = Id;

	float radius = 8.0f;
	float thickness = 2.0f;
	Color32 color = 0;   // 0 = 主题文字色

	Size hint(const Size&) const { return Size{radius * 2.0f + 4.0f, radius * 2.0f + 4.0f}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		requestFrame();   // 旋转动画：需要持续出帧
		const backend::NativeDrawList dl = backend::WindowDrawList();
		// 布局 Rect 是窗口局部坐标；DrawList 用屏幕坐标
		const Vec2 origin = backend::GetCursorScreenPos();
		const Vec2 c(origin.x + r.w * 0.5f, origin.y + r.h * 0.5f);
		const Color32 col = color ? color : backend::GetStyleColorU32(ColorSlot::Text);
		const float t = static_cast<float>(backend::GetTime());
		const float a0 = std::fmod(t * 6.0f, 6.2831853f);
		backend::DrawPathClear(dl);
		constexpr int kSeg = 24;
		for (int i = 0; i <= kSeg; ++i) {
			const float a = a0 + static_cast<float>(i) / kSeg * 3.6f;
			backend::DrawPathLineTo(dl, Vec2{c.x + std::cos(a) * radius, c.y + std::sin(a) * radius});
		}
		backend::DrawPathStroke(dl, col, false, thickness);   // 1.92：PathStroke 改为 (col, thickness, flags)
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 文件对话框（Windows：系统对话框的异步封装） ============
//
// 打开 / 保存 / 选文件夹都跑在专用 worker 线程（STA COM），主循环不冻结；
// 主循环每帧调 poll() 取结果——完成返回 true，路径为空串表示用户取消。
//
//   Mk::wg2::FileDialog dlg;
//   dlg.open("打开文件", {{"文本", "*.txt;*.md"}, {"所有文件", "*.*"}});
//   // 或 dlg.save("保存为", "untitled.txt");  dlg.pickFolder("选择曲库目录");
//   ...
//   std::string path;
//   if (dlg.poll(path) && !path.empty()) { /* 使用 path */ }
//
// 原生 Windows/COM 实现见 src/controls_container_local.cpp。

class FileDialog {
public:
	struct Filter {
		std::string name;     // 过滤器显示名，如 "文本文件"
		std::string pattern;  // 分号分隔，如 "*.txt;*.md"
	};

	enum class Kind { Open, Save, Folder };

	FileDialog() = default;
	FileDialog(const FileDialog&) = delete;
	FileDialog& operator=(const FileDialog&) = delete;
	~FileDialog() {
		if(m_Worker.joinable()) m_Worker.join();
	}

	// 打开文件（busy 中调用为空操作）
	void open(std::string title = "打开文件", std::vector<Filter> filters = {}) {
		start(Kind::Open, std::move(title), std::move(filters), {});
	}

	// 保存文件：defaultName 为建议文件名
	void save(std::string title = "保存文件", std::string defaultName = {},
		std::vector<Filter> filters = {}) {
		start(Kind::Save, std::move(title), std::move(filters), std::move(defaultName));
	}
		// 选择文件夹（曲库根目录等）
		void pickFolder(std::string title = "选择文件夹") {
			start(Kind::Folder, std::move(title), {}, {});
		}

		bool busy() const { return m_State == State::Opening; }

		// 完成则取走结果并回到空闲：返回 true，outPath 为选中路径（取消为空串）
		bool poll(std::string& outPath) {
			if(m_State != State::Done) return false;
			if(m_Worker.joinable()) m_Worker.join();
			m_State = State::Idle;
			outPath = std::move(m_Path);
			return true;
		}

	private:
		enum class State { Idle, Opening, Done };

		void start(Kind kind, std::string title, std::vector<Filter> filters, std::string defaultName) {
			if(m_State == State::Opening) return;
			if(m_Worker.joinable()) m_Worker.join();
			m_Path.clear();
			m_State = State::Opening;
			m_Worker = std::thread(&FileDialog::run, this, kind,
				std::move(title), std::move(filters), std::move(defaultName));
		}

		// 原生 IFileDialog 实现：Windows 分支在 src/controls_container_local.cpp（STA COM worker 线程）
		void run(Kind kind, std::string title, std::vector<Filter> filters, std::string defaultName);

		std::thread m_Worker;
		std::atomic<State> m_State{State::Idle};
		std::string m_Path;   // worker 写入先于 state=Done（release/acquire 保序）
	};

} // namespace Mk::wg2
