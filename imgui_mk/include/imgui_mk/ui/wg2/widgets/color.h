#pragma once
#include <array>
#include <functional>
#include <string>
#include <imgui.h>
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/widget.h>

// Mk::wg2 颜色控件与位标志。

namespace Mk::wg2 {

inline void setColorEditOptions(ImGuiColorEditFlags flags) { ImGui::SetColorEditOptions(flags); }

template<FixedString Id>
struct ColorEdit3 {
	static constexpr auto id = Id;
	std::string name;
	std::array<float, 3>* color = nullptr;
	ImGuiColorEditFlags flags = 0;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 260.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		ImGui::ColorEdit3(name.c_str(), color->data(), flags);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct ColorEdit4 {
	static constexpr auto id = Id;
	std::string name;
	std::array<float, 4>* color = nullptr;
	ImGuiColorEditFlags flags = 0;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 260.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		ImGui::ColorEdit4(name.c_str(), color->data(), flags);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct ColorPicker3 {
	static constexpr auto id = Id;
	std::string name;
	std::array<float, 3>* color = nullptr;
	ImGuiColorEditFlags flags = 0;

	Size hint(const Size&) const { return Size{260.0f, 320.0f}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		ImGui::ColorPicker3(name.c_str(), color->data(), flags);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct ColorPicker4 {
	static constexpr auto id = Id;
	std::string name;
	std::array<float, 4>* color = nullptr;
	ImGuiColorEditFlags flags = 0;
	const std::array<float, 4>* refColor = nullptr;

	Size hint(const Size&) const { return Size{260.0f, 320.0f}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!color) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		ImGui::ColorPicker4(name.c_str(), color->data(), flags, refColor ? refColor->data() : nullptr);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};


template<FixedString Id>
struct ColorButton {
	static constexpr auto id = Id;
	std::string idname;
	ImVec4 color{1.0f, 1.0f, 1.0f, 1.0f};
	ImGuiColorEditFlags flags = 0;
	ImVec2 size{0.0f, 0.0f};
	std::function<void()> onClick;

	Size hint(const Size&) const {
		const float side = size.y > 0.0f ? size.y : ImGui::GetFrameHeight();
		return Size{size.x > 0.0f ? size.x : side, side};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		const char* cid = idname.empty() ? id.data : idname.c_str();
		if (ImGui::ColorButton(cid, color, flags, size) && onClick) onClick();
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
		const float w = ImGui::CalcTextSize(name.c_str()).x
			+ ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
		return Size{w, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (flags) ImGui::CheckboxFlags(name.c_str(), flags, mask);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
