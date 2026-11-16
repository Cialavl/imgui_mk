#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <tuple>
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
			border ? ImGuiChildFlags_Border : 0);
		if (open) {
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

// ============ Tab / TabBar（编译期页签） ============

template<FixedString Id, class... Children>
struct Tab {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	std::string title;
	bool* open = nullptr;   // 非空时显示关闭按钮；置 false 后页签隐藏
	ImGuiTabItemFlags flags = 0;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).visible) return;
				const Size s = hintOf(child, avail);
				w = std::max(w, s.w);
				h += s.h;   // draw 是纵向堆叠（y += s.h）：与 draw 一致按高度求和，宽取最大
			};
			(one(c), ...);
		}, children);
		return Size{w, h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		// 页签内容在页签条之后流式排布：以当前光标为原点逐行下移。
		// （旧实现用 Rect{0,0,0,0} 里的绝对坐标定位，内容会被画到窗口左上角、压在页签条下面）
		const ImVec2 origin = ImGui::GetCursorPos();
		const float w = r.w > 0.0f ? r.w : ImGui::GetContentRegionAvail().x;
		float y = origin.y;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (!widgetChrome(child).visible) return;
				const Size s = hintOf(child, Size{w, 0.0f});
				drawWidget(child, Rect{origin.x, y, w, s.h});
				y += s.h;
			};
			(one(c), ...);
		}, children);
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
	static constexpr bool tabButton = true;
	std::string title;
	ImGuiTabItemFlags flags = 0;
	std::function<void()> onClick;

	Size hint(const Size&) const { return Size{}; }   // 只占页签条，不占页面内容区
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) {
		// TabItemButton 的 ImGui ID 也只由标题生成：同名按钮页签用控件 ID 隔开（显示文本不变）
		ImGui::PushID(id.data);
		if (ImGui::TabItemButton(title.c_str(), flags) && onClick) onClick();
		ImGui::PopID();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class... Children>
struct TabBar {
	static constexpr auto id = Id;

	std::tuple<Children...> children;
	std::string idname;
	ImGuiTabBarFlags flags = 0;
	std::string closeRequest;       // 下一帧 BeginTabBar 后调用 SetTabItemClosed

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		float w = 0.0f, h = 0.0f;
		std::apply([&](const auto&... c) {
			auto one = [&](const auto& child) {
				if (!widgetChrome(child).visible) return;
				if constexpr (requires { child.tabButton; }) return;
				// 同一时刻只显示一个页签的内容：跨页签取最大（页签内部的高度求和由 Tab::hint 负责）
				const Size s = hintOf(child, avail);
				w = std::max(w, s.w);
				h = std::max(h, s.h);
			};
			(one(c), ...);
		}, children);
		// 页签条（页签名那一行）本身也占高度：只报内容高会让后续控件压到页签内容上
		const float barH = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
		return Size{w, barH + h};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (!ImGui::BeginTabBar(cid, flags)) return;
		std::apply([&](auto&... c) {
			auto one = [&](auto& child) {
				if (!widgetChrome(child).visible) return;
				if constexpr (requires { child.tabButton; }) {
					drawFlow(child);   // TabItemButton::draw 内部按控件 ID 压栈，同名按钮页签不串
					return;
				}
				// BeginTabItem 的 ImGui ID 只由标题生成：同名页签会命中同一个 tab（第二个被忽略）。
				// 用控件 ID 压栈把每个页签隔开，显示文本保持不变。
				ImGui::PushID(child.id.data);
				if (!closeRequest.empty() && closeRequest == child.title) {
					// SetTabItemClosed 必须与 BeginTabItem 在同一 ID 域，否则按标题找不到要关的页签
					ImGui::SetTabItemClosed(child.title.c_str());
					closeRequest.clear();
				}
				bool* open = nullptr;
				if constexpr (requires { child.open; }) open = child.open;
				if (open && !*open) {   // 已关闭
					ImGui::PopID();
					return;
				}
				// 页签宽度取标签自然宽：容器统一设置的 SetNextItemWidth(r.w) 会把首个页签拉满整行
				const float tabW = ImGui::CalcTextSize(child.title.c_str()).x
					+ ImGui::GetStyle().FramePadding.x * 2.0f;
				ImGui::SetNextItemWidth(tabW);
				if (ImGui::BeginTabItem(child.title.c_str(), open, child.flags)) {
					drawFlow(child);   // 页签内容流式排布（位于 tab 条之后）
					ImGui::EndTabItem();
				}
				ImGui::PopID();
			};
			(one(c), ...);
		}, children);
		if (!closeRequest.empty()) closeRequest.clear();   // 没匹配到可见页签也消费掉，避免残留
		ImGui::EndTabBar();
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
		const bool open = ImGui::BeginChild(cid, sz, border ? ImGuiChildFlags_Border : 0, flags);
		if (open) {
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
		if (border) dl->AddRect(p0, p1, ImGui::GetColorU32(ImGuiCol_Border), rad, 0, 1.0f);

		const Rect content{box.x + px, box.y + py,
			std::max(0.0f, box.w - px * 2.0f), std::max(0.0f, box.h - py * 2.0f)};
		layout(child, content);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
