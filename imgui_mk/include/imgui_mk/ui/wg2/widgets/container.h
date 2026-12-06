#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <tuple>
#include <type_traits>
#include <imgui.h>
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/widget.h>
#include <imgui_mk/ui/wg2/static_layout.h>

// Mk::wg2 编译期容器/复合控件。
// 旧 wg 里这些控件通过 node.add 挂运行时子节点；这里改为模板参数 children。

namespace Mk::wg2 {

// ============ SubWindow（独立滚动的子窗口区域） ============

template<FixedString Id, class... Children>
struct SubWindow {
	static constexpr auto id = Id;

	std::tuple<Children...> children;

	float width = 0.0f;    // 0 = 填满可用宽度
	float height = 0.0f;   // 0 = 按内容
	bool border = true;
	ImVec2 padding{-1.0f, -1.0f};   // 内容内边距：<0 用主题 WindowPadding
	float spacing = -1.0f;
	std::string idname;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		const float w = width > 0.0f ? width : avail.w;
		if (height > 0.0f) return Size{w, height};

		const float sp = spacing >= 0.0f ? spacing : ImGui::GetStyle().ItemSpacing.y;
		const ImVec2 wpad = ImGui::GetStyle().WindowPadding;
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
		const float hGuard = r.h > 1.0f ? r.h : ImGui::GetFrameHeight() * 2.0f;
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (padding.x >= 0.0f) ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
		const bool open = ImGui::BeginChild(cid, ImVec2(r.w, hGuard),
			border ? ImGuiChildFlags_Borders : 0);
		if (open) {
			if (std::getenv("MKUI_SCROLL_DEBUG") != nullptr) {
				std::printf("[scroll] %s y=%.1f max=%.1f content=%.1f inner=%.1f\n",
					cid, ImGui::GetScrollY(), ImGui::GetScrollMaxY(),
					ImGui::GetWindowContentRegionMax().y - ImGui::GetWindowContentRegionMin().y,
					ImGui::GetWindowHeight());
				std::fflush(stdout);
			}
			// 子项按内容区（去掉左右 WindowPadding）定位与定宽，否则右侧标签会被子窗口裁掉
			const ImVec2 origin = ImGui::GetCursorPos();
			const float innerW = std::max(0.0f, ImGui::GetContentRegionAvail().x);
			const float sp = spacing >= 0.0f ? spacing : ImGui::GetStyle().ItemSpacing.y;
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
		ImGui::EndChild();   // BeginChild 即使返回 false 也必须配对 EndChild
		if (padding.x >= 0.0f) ImGui::PopStyleVar();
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
// 不用 ImGui::BeginTabBar：原生页签栏的右缘取自「窗口工作区右缘」（WorkRect.Max.x），
// 放进比窗口窄的容器（侧边导航右侧的内容列、卡片、网格单元、停靠面板）时，
// 条与内容会按整窗坐标空间排版——跨列、压到侧边导航上、或右侧被裁掉（显示不全）。
// 这里所有几何都从容器给的 Rect 推出来，并整体裁剪到该 Rect。

namespace detail {

// 页签按钮宽：文本 + 内边距。hint（条自然宽）与 draw（逐颗排布）共用一份公式，避免两处漂移
inline float tabHeaderWidth(const char* text, float padX) {
	const float tw = cachedTextSize(text ? text : "").x;
	return tw + padX * 2.0f + ImGui::GetStyle().ItemInnerSpacing.x * 2.0f;
}
inline float tabBarHeight() { return ImGui::GetFrameHeight(); }

// 子项类别：TabItemButton 用 tabButton 标记自己只占页签条；其余子项按 Tab（页）处理
template<class C>
consteval bool isStripButton() { return requires { C::tabButton; }; }

template<class... Cs>
consteval std::size_t countTabPages() {
	std::size_t n = 0;
	((n += (isStripButton<Cs>() ? std::size_t{0} : std::size_t{1})), ...);
	return n;
}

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
	ImGuiTabItemFlags flags = 0;     // 兼容字段：只有 SetSelected 有意义（切到该页并保持）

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
		const ImVec2 cursor = ImGui::GetCursorPos();
		const ImVec2 clipMin = ImGui::GetCursorScreenPos();
		if (bounded) ImGui::PushClipRect(clipMin, ImVec2(clipMin.x + r.w, clipMin.y + r.h), true);
		const float x = bounded ? r.x : cursor.x;
		const float w = bounded ? r.w : std::max(0.0f, ImGui::GetContentRegionAvail().x);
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
		if (bounded) ImGui::PopClipRect();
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
	ImGuiTabItemFlags flags = 0;              // 条上按钮认 ImGuiTabItemFlags_Trailing（贴条右端）
	std::function<void()> onClick;

	Size hint(const Size&) const { return Size{}; }   // 只占页签条，不占页面内容区
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect& r) {
		// 页签条给定了矩形就按矩形画（宽度由条统一分配），流式上下文按自然宽
		const bool bounded = r.w > 0.0f && r.h > 0.0f;
		const char* label = title.empty() ? " " : title.c_str();
		if (bounded) ImGui::SetCursorPos(ImVec2(r.x, r.y));
		const bool pressed = bounded
			? ImGui::Button(label, ImVec2(r.w, r.h))
			: ImGui::Button(label);
		if (pressed && onClick) onClick();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class... Children>
struct TabBar {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	std::string idname;               // 兼容字段：不再有 ImGui 页签栏 ID，绘制身份由控件 Id 决定
	ImGuiTabBarFlags flags = 0;       // 兼容字段：静态页签不能重排，Reorderable 等原生条 flags 不再生效
	std::string closeRequest;         // 关闭标题匹配的第一个页签（该页有 open 指针时置 false）
	int active = 0;                   // 当前页序号（只数 Tab 子项，TabItemButton 不计入）
	float barHeight = 0.0f;           // 页签条高度；0 = 按 padding.y / FramePadding 算（或一帧高）
	float spacing = -1.0f;            // 页签条与内容区之间；<0 = ItemSpacing.y
	ImVec2 padding{-1.0f, -1.0f};     // 页签按钮内边距；<0 = FramePadding（X 参与宽度、Y 参与条高）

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
		const ImGuiStyle& st = ImGui::GetStyle();
		const float bar = std::min(barHeightOf(), r.h);
		const float gap = spacingOf();
		const ImVec2 saved = ImGui::GetCursorPos();
		const ImVec2 clipMin = ImGui::GetCursorScreenPos();   // = r 左上角（drawWidget 已按矩形定位光标）
		// 整块裁剪：页签条/内容区任何情况下都不越出控件矩形（否则会压到侧边导航等邻居上）
		ImGui::PushClipRect(clipMin, ImVec2(clipMin.x + r.w, clipMin.y + r.h), true);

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
				if (trailingN > 0) trailingW += st.ItemSpacing.x;
				trailingW += stripItemWidth(child);
				++trailingN;
			};
			(one(c), ...);
		}, children);
		const float leadRight = rightEdge - trailingW - (trailingN > 0 ? st.ItemSpacing.x : 0.0f);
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
				if (!firstItem) x += st.ItemSpacing.x;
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
					ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Tab));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_TabHovered));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4(ImGuiCol_TabHovered));
					drawWidget(child, Rect{x, r.y, bw, bar});
					ImGui::PopStyleColor(3);
					x += bw;
				}
				else {
					const bool selected = static_cast<int>(tabIdx) == pageBefore;
					auto& chrome = widgetChrome(child);
					detail::StyleScope styleScope(chrome.styleOrEmpty());
					if (!chrome.enabled) ImGui::BeginDisabled();
					ImGui::PushID(child.id.data);   // 同名标题的页签各用各的 ID
					// 关闭按钮只在还有标题位置时画：太窄就只画标题，避免它压到前一颗页签上
					const float minTitleW = detail::tabHeaderWidth("", effPadX());
					const float closeW = (bw >= closeButtonWidth(child) + minTitleW) ? closeButtonWidth(child) : 0.0f;
					ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(selected ? ImGuiCol_TabSelected : ImGuiCol_Tab));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_TabHovered));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4(selected ? ImGuiCol_TabSelected : ImGuiCol_TabHovered));
					ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(selected ? ImGuiCol_Text : ImGuiCol_TextDisabled));
					const bool padPushed = padding.x >= 0.0f;
					if (padPushed) ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, padding);
					ImGui::SetCursorPos(ImVec2(x, r.y));
					const std::string label = child.title.empty() ? std::string(" ") : child.title;
					const bool pressed = ImGui::Button(label.c_str(), ImVec2(std::max(1.0f, bw - closeW), bar));
					if (padPushed) ImGui::PopStyleVar();
					ImGui::PopStyleColor(4);
					if (pressed) active = static_cast<int>(tabIdx);
					if (closeW > 0.0f) {
						// 关闭按钮紧贴页签右侧（同一 ID 域：每个页签只关自己）
						ImGui::SetCursorPos(ImVec2(x + bw - closeW, r.y));
						ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_TabSelected));
						ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_Text));
						ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4(ImGuiCol_Text));
						if (ImGui::Button("x##close", ImVec2(closeW, bar))) *child.open = false;
						ImGui::PopStyleColor(3);
					}
					ImGui::PopID();
					if (!chrome.enabled) ImGui::EndDisabled();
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
					if (!firstTrailing) tx += st.ItemSpacing.x;
					firstTrailing = false;
					const float bw = stripItemWidth(child);
					ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Tab));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_TabHovered));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4(ImGuiCol_TabHovered));
					drawWidget(child, Rect{tx, r.y, bw, bar});
					ImGui::PopStyleColor(3);
					tx += bw;
				};
				(one(c), ...);
			}, children);
		}

		// 页签条底线：宽度严格等于控件宽（视觉上把条与内容区隔开）
		ImGui::GetWindowDrawList()->AddLine(ImVec2(clipMin.x, clipMin.y + bar),
			ImVec2(clipMin.x + r.w, clipMin.y + bar), ImGui::GetColorU32(ImGuiCol_Border), 1.0f);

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

		ImGui::PopClipRect();
		ImGui::SetCursorPos(saved);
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
	float spacingOf() const { return spacing >= 0.0f ? spacing : ImGui::GetStyle().ItemSpacing.y; }

	float effPadX() const { return padding.x >= 0.0f ? padding.x : ImGui::GetStyle().FramePadding.x; }

	// 页签条高度：显式 barHeight > padding.y 推导 > 一帧高（X/Y 对称：padding.y 同时决定条高与文字位置）
	float barHeightOf() const {
		if (barHeight > 0.0f) return barHeight;
		if (padding.y >= 0.0f) return ImGui::GetFontSize() + padding.y * 2.0f;
		return detail::tabBarHeight();
	}

	// 关闭按钮宽（方形，贴页签右侧）；没有 open 指针的页签返回 0
	static float closeButtonWidth(const auto& tab) {
		if constexpr (requires { tab.open; }) {
			if (tab.open != nullptr) return ImGui::GetFrameHeight();
		}
		(void)tab;
		return 0.0f;
	}

	// 条上按钮是否要求贴右端（TabItemButton::flags & Trailing）
	static bool wantsTrailing(const auto& child) {
		using C = std::remove_cvref_t<decltype(child)>;
		if constexpr (detail::isStripButton<C>()) return (child.flags & ImGuiTabItemFlags_Trailing) != 0;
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
		const float sp = ImGui::GetStyle().ItemSpacing.x;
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
							if (child.flags & ImGuiTabItemFlags_SetSelected) forced = i;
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
	ImGuiTreeNodeFlags flags = 0;
	bool* visible = nullptr;   // 非空时显示原生关闭按钮
	// 上一帧是否展开：hint 据此感知开合（首帧取 defaultOpen，保证 hint/draw 顺序确定）
	mutable bool lastOpen = defaultOpen;

	Size hint(const Size& avail) const {
		const float header = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
		if (!lastOpen) return Size{avail.w, header};   // 收起：只占表头一行
		const Size cs = hintOf(child, avail);
		return Size{std::max(avail.w, cs.w), header + cs.h};
	}

	Policy policy() const { return policyOf(child); }

	void draw(const Rect& r) {
		const ImGuiTreeNodeFlags effective = flags | (defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0);
		const char* label = title.empty() ? id.data : title.c_str();
		lastOpen = visible
			? ImGui::CollapsingHeader(label, visible, effective)
			: ImGui::CollapsingHeader(label, effective);
		if (lastOpen) {
			const float header = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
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

// 命令式子区域：对应 ImGui 的 BeginChild/EndChild 用法
//   region.body = [&](const ImVec2& inner){ ... 在这里画任意内容 ... };
//   区域大小由布局给定，内边距/边框/滚动条由本控件统一处理
template<FixedString Id>
struct ChildRegion {
	static constexpr auto id = Id;

	ImVec2 padding{-1.0f, -1.0f};        // <0 用主题 WindowPadding
	float height = 0.0f;                 // >0 固定高（hint 用），0 = 填满可用高
	bool border = false;
	ImGuiWindowFlags flags = 0;
	std::string idname;
	std::function<void(const ImVec2&)> body;   // 收到内容区左上角

	Size hint(const Size& avail) const { return Size{avail.w, height > 0.0f ? height : avail.h}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		ImGui::SetCursorPos(ImVec2(r.x, r.y));   // 容器给的矩形是窗口局部坐标：先按它定位
		const ImVec2 sz(r.w > 0.0f ? r.w : 1.0f, r.h > 0.0f ? r.h : 1.0f);
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (padding.x >= 0.0f) ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
		const bool open = ImGui::BeginChild(cid, sz, border ? ImGuiChildFlags_Borders : 0, flags);
		if (open) {
			static const bool dbgScroll = std::getenv("MKUI_SCROLL_DEBUG") != nullptr;
			if (dbgScroll) {
				std::printf("[scroll] %s y=%.1f max=%.1f\n", cid, ImGui::GetScrollY(), ImGui::GetScrollMaxY());
				std::fflush(stdout);
			}
			const ImVec2 cp = ImGui::GetCursorPos();
			if (body) body(cp);
		}
		ImGui::EndChild();   // 即使 BeginChild 返回 false 也必须配对
		if (padding.x >= 0.0f) ImGui::PopStyleVar();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ Card（卡片容器：底色 + 圆角 + 描边 + 内边距） ============
// 应用层不直接碰 ImGui 画背景：卡片样式统一由框架提供。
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
	ImGuiCol background = ImGuiCol_MenuBarBg;   // 主题色，随换肤

	Size hint(const Size& avail) const {
		const float mx = marginX >= 0.0f ? marginX : ImGui::GetStyle().WindowPadding.x;
		const float my = marginY >= 0.0f ? marginY : ImGui::GetStyle().WindowPadding.y;
		const float px = paddingX >= 0.0f ? paddingX : ImGui::GetStyle().WindowPadding.x;
		const float py = paddingY >= 0.0f ? paddingY : ImGui::GetStyle().WindowPadding.y;
		const Size inner = hintOf(child, Size{std::max(0.0f, avail.w - (mx + px) * 2.0f), 0.0f});
		return Size{inner.w + (mx + px) * 2.0f, inner.h + (my + py) * 2.0f};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const float mx = marginX >= 0.0f ? marginX : ImGui::GetStyle().WindowPadding.x;
		const float my = marginY >= 0.0f ? marginY : ImGui::GetStyle().WindowPadding.y;
		const float px = paddingX >= 0.0f ? paddingX : ImGui::GetStyle().WindowPadding.x;
		const float py = paddingY >= 0.0f ? paddingY : ImGui::GetStyle().WindowPadding.y;

		const Rect box{r.x + mx, r.y + my,
			std::max(0.0f, r.w - mx * 2.0f), std::max(0.0f, r.h - my * 2.0f)};
		if (box.w <= 0.0f || box.h <= 0.0f) return;

		const ImVec2 p = ImGui::GetCursorScreenPos();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float rad = rounding >= 0.0f ? rounding : ImGui::GetStyle().WindowRounding;
		const ImVec2 p0(p.x + (box.x - r.x), p.y + (box.y - r.y));
		const ImVec2 p1(p0.x + box.w, p0.y + box.h);
		dl->AddRectFilled(p0, p1, ImGui::GetColorU32(background), rad);
		if (border) dl->AddRect(p0, p1, ImGui::GetColorU32(ImGuiCol_Border), rad, 1.0f);   // 1.92：AddRect 参数序

		const Rect content{box.x + px, box.y + py,
			std::max(0.0f, box.w - px * 2.0f), std::max(0.0f, box.h - py * 2.0f)};
		layout(child, content);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
