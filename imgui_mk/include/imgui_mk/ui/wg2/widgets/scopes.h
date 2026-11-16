#pragma once
#include <algorithm>
#include <functional>
#include <string>
#include <tuple>
#include <imgui.h>
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/widget.h>
#include <imgui_mk/ui/wg2/static_layout.h>

// 原生 Begin/End 作用域：内容仍是 wg2 静态控件树，不退回裸 ImGui 调用。
namespace Mk::wg2 {

namespace detail {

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

template<FixedString Id, class... Children>
struct ComboBox {
	static constexpr auto id = Id;
	std::tuple<Children...> children;
	std::string name;
	std::string preview;
	std::function<std::string()> previewFn;
	ImGuiComboFlags flags = 0;

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 220.0f, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		const char* label = name.empty() ? id.data : name.c_str();
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, label));
		if (previewFn) preview = previewFn();
		if (!ImGui::BeginCombo(label, preview.c_str(), flags)) return;
		detail::drawFlowChildren(children);
		ImGui::EndCombo();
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
	ImVec2 size{0.0f, 0.0f};       // 非零值覆盖布局 hint；负值保留 ImGui 对齐语义

	Size hint(const Size& avail) const {
		const Size content = detail::flowChildrenHint(children, avail);
		const float w = size.x != 0.0f ? size.x : (avail.w > 0.0f ? avail.w : std::max(220.0f, content.w));
		const float h = size.y != 0.0f ? size.y : content.h + ImGui::GetStyle().WindowPadding.y * 2.0f;
		return Size{w, h};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		const char* label = name.empty() ? id.data : name.c_str();
		const ImVec2 sz{r.w != 0.0f ? r.w : size.x, r.h != 0.0f ? r.h : size.y};
		if (!ImGui::BeginListBox(label, sz)) return;
		detail::drawFlowChildren(children);
		ImGui::EndListBox();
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
		// 宿主 Begin() 必须带 ImGuiWindowFlags_MenuBar。
		if (!ImGui::BeginMenuBar()) return;
		detail::drawFlowChildren(children);
		ImGui::EndMenuBar();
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
			open = ImGui::BeginItemTooltip();
		}
		else {
			if (when && !when()) return;
			open = ImGui::BeginTooltip();
		}
		if (!open) return;
		drawFlow(child);
		ImGui::EndTooltip();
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
