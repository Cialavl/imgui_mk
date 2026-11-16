#pragma once
#include <functional>
#include <string>
#include <utility>
#include <imgui.h>
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/widget.h>

// Mk::wg2 基础原子控件：直接 template struct，无 Node、无函数指针表。

namespace Mk::wg2 {

template<FixedString Id>
struct Label {
	static constexpr auto id = Id;

	std::string text;
	// 拉取式文本：每帧取（标题/状态这类随外部状态变化的文本）
	std::function<std::string()> textFn;
	int textColor = -1;   // -1 = 默认；否则用该 ImGuiCol（随主题变化）

	Label() = default;
	Label(std::string t) : text(std::move(t)) {}

	Size hint(const Size&) const {
		if (textFn) {
			const std::string shown = textFn();
			const ImVec2 s = detail::cachedTextSize(shown);
			return Size{s.x, s.y};
		}
		const ImVec2 s = detail::cachedTextSize(text);
		return Size{s.x, s.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		if (textFn) text = textFn();
		if (textColor >= 0)
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(static_cast<ImGuiCol>(textColor)));
		// 容器给了宽度时按宽度省略，避免长文本被右缘硬切（r.w == 0 为流式上下文，原样输出）
		if (r.w > 0.0f && detail::cachedTextSize(text).x > r.w) {
			const std::string clipped = detail::ellipsize(text, r.w);
			ImGui::TextUnformatted(clipped.c_str());
		}
		else {
			ImGui::TextUnformatted(text.c_str());
		}
		if (textColor >= 0) ImGui::PopStyleColor();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct Button {
	static constexpr auto id = Id;

	std::string label;
	std::function<void()> onClick;

	Button() = default;
	Button(std::string l, std::function<void()> cb = {})
		: label(std::move(l)), onClick(std::move(cb)) {}

	template<class F>
	void setOnClick(F&& cb) { onClick = std::forward<F>(cb); }

	Size hint(const Size&) const {
		const ImVec2 s = detail::cachedTextSize(label);
		const ImGuiStyle& st = ImGui::GetStyle();
		return Size{
			s.x + st.FramePadding.x * 2.0f + st.ItemInnerSpacing.x * 2.0f,
			ImGui::GetFrameHeight()
		};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (ImGui::Button(label.c_str())) {
			if (onClick) onClick();
		}
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct TextColored {
	static constexpr auto id = Id;

	std::string text;
	ImVec4 color{0.92f, 0.92f, 0.94f, 1.0f};

	TextColored() = default;
	TextColored(std::string t, ImVec4 c = {0.92f, 0.92f, 0.94f, 1.0f})
		: text(std::move(t)), color(c) {}

	Size hint(const Size&) const {
		const ImVec2 s = detail::cachedTextSize(text);
		return Size{s.x, s.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		ImGui::TextColored(color, "%s", text.c_str());
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct Separator {
	static constexpr auto id = Id;


	Size hint(const Size&) const {
		return Size{0.0f, ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		ImGui::Separator();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};


template<FixedString Id>
struct InvisibleButton {
	static constexpr auto id = Id;
	std::string idname;
	ImVec2 size{64.0f, 24.0f};
	ImGuiButtonFlags flags = 0;
	std::function<void()> onClick;

	Size hint(const Size&) const { return Size{size.x, size.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (ImGui::InvisibleButton(cid, size, flags) && onClick) onClick();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct ArrowButton {
	static constexpr auto id = Id;
	std::string idname;
	ImGuiDir direction = ImGuiDir_Right;
	std::function<void()> onClick;

	Size hint(const Size&) const { return Size{ImGui::GetFrameHeight(), ImGui::GetFrameHeight()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (ImGui::ArrowButton(cid, direction) && onClick) onClick();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct TextLink {
	static constexpr auto id = Id;
	std::string label;
	std::function<void()> onClick;

	Size hint(const Size&) const { const ImVec2 s = detail::cachedTextSize(label); return Size{s.x, s.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { if (ImGui::TextLink(label.c_str()) && onClick) onClick(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct TextLinkOpenURL {
	static constexpr auto id = Id;
	std::string label;
	std::string url;             // 空 = 以 label 作为 URL

	Size hint(const Size&) const { const ImVec2 s = detail::cachedTextSize(label); return Size{s.x, s.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { ImGui::TextLinkOpenURL(label.c_str(), url.empty() ? nullptr : url.c_str()); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct TextDisabled {
	static constexpr auto id = Id;
	std::string text;

	Size hint(const Size&) const { const ImVec2 s = detail::cachedTextSize(text); return Size{s.x, s.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { ImGui::TextDisabled("%s", text.c_str()); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct Bullet {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{ImGui::GetTreeNodeToLabelSpacing(), ImGui::GetTextLineHeight()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { ImGui::Bullet(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 裸绘制桥：把普通 callable 包装成静态控件（可再被 AnyWidget::own 包装）
template<FixedString Id, class F>
struct FnWidget {
	static constexpr auto id = Id;

	F fn;

	FnWidget() = default;
	FnWidget(F f) : fn(std::move(f)) {}

	// 裸绘制默认占一行高：hint 为 0 时容器会给 0 高度，绘制内容会盖到下一个控件上
	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 220.0f, ImGui::GetFrameHeight()};
	}
	Policy policy() const { return Policy{Policy::Expanding, Policy::Preferred}; }

	void draw(const Rect& r) {
		ImGui::SetCursorPos(ImVec2(r.x, r.y));
		fn();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 每帧驱动控件：不占布局空间，draw 时执行 fn。
// 放在树的最前面即可"每帧先更新状态、再由后面的控件拉取"——取代窗口级的每帧回调。
template<FixedString Id>
struct Update {
	static constexpr auto id = Id;

	std::function<void()> fn;

	Size hint(const Size&) const { return Size{0.0f, 0.0f}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) { if (fn) fn(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 弹性空白：HBox 里推挤后续控件到右端；width>0 时固定宽
template<FixedString Id>
struct Spacer {
	static constexpr auto id = Id;
	float width = 0.0f;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		return Size{width > 0.0f ? width : avail.w, 0.0f};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) { ImGui::Dummy(ImVec2(r.w > 0.0f ? r.w : 0.0f, r.h > 0.0f ? r.h : 0.0f)); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 小按钮：与 ImGui::SmallButton 等价，带点击回调
template<FixedString Id>
struct SmallButton {
	static constexpr auto id = Id;
	std::string label;
	std::function<void()> onClick;

	Size hint(const Size&) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		return Size{detail::cachedTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f,
		            ImGui::GetFrameHeight()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (ImGui::SmallButton(label.c_str()) && onClick) onClick();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 水平分隔线（对应 ImGui::Separator）：高度 = 行距
template<FixedString Id>
struct Rule {
	static constexpr auto id = Id;

	Size hint(const Size& avail) const {
		if (!widgetChrome(*this).visible) return Size{0.0f, 0.0f};
		return Size{avail.w, ImGui::GetStyle().ItemSpacing.y};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) { ImGui::Separator(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 将下一段文本基线对齐到带 Frame 的控件；本身不占布局空间。
template<FixedString Id>
struct AlignTextToFramePadding {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) { ImGui::AlignTextToFramePadding(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 流式上下文中的强制换行与垂直间隔。
template<FixedString Id>
struct NewLine {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) { ImGui::NewLine(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct Spacing {
	static constexpr auto id = Id;
	Size hint(const Size&) const { return Size{}; }
	Policy policy() const { return Policy{Policy::Fixed, Policy::Fixed}; }
	void draw(const Rect&) { ImGui::Spacing(); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// BeginGroup/EndGroup：子控件作为一个整体参与 item 查询和流式布局。
template<FixedString Id, class Child>
struct Group {
	static constexpr auto id = Id;
	Child child;

	Size hint(const Size& avail) const { return hintOf(child, avail); }
	Policy policy() const { return policyOf(child); }
	void draw(const Rect& r) {
		ImGui::BeginGroup();
		drawWidget(child, r);
		ImGui::EndGroup();
	}

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: Group child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// PushClipRect/PopClipRect RAII：裁剪子控件绘制与命中测试。
template<FixedString Id, class Child>
struct ClipRect {
	static constexpr auto id = Id;
	Child child;

	Size hint(const Size& avail) const { return hintOf(child, avail); }
	Policy policy() const { return policyOf(child); }
	void draw(const Rect& r) {
		// 布局 Rect 是窗口局部坐标；PushClipRect 需要屏幕坐标，用当前光标屏幕位置换算
		const ImVec2 origin = ImGui::GetCursorScreenPos();
		ImGui::PushClipRect(origin, ImVec2(origin.x + r.w, origin.y + r.h), true);
		drawWidget(child, r);
		ImGui::PopClipRect();
	}

	template<FixedString First, FixedString... Rest>
	constexpr decltype(auto) at() & {
		static_assert(fixed_equal<Child::id, First>(), "wg2: ClipRect child id mismatch");
		if constexpr (sizeof...(Rest) == 0) return (child);
		else return child.template at<Rest...>();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
