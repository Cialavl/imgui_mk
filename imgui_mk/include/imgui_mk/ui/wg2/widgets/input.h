#pragma once
#include <algorithm>
#include <array>
#include <concepts>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <functional>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>
#include <imgui.h>
#include <imgui_mk/ui/wg2/core.h>
#include <imgui_mk/ui/wg2/widget.h>

// Mk::wg2 输入类原子控件：直接 template struct，绑定指针与旧 wg 相同。

namespace Mk::wg2 {

template<FixedString Id>
struct CheckBox {
	static constexpr auto id = Id;

	std::string name;
	bool* checked = nullptr;
	// 勾选状态变化时回调（事件式，不必每帧轮询）
	std::function<void(bool)> onChange;

	Size hint(const Size&) const {
		const float w = ImGui::CalcTextSize(name.c_str()).x
			+ ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
		return Size{w, detail::frameH()};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!checked) return;
		if (ImGui::Checkbox(name.c_str(), checked) && onChange) onChange(*checked);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

namespace detail {

template<class Owner>
int forwardTextCallback(ImGuiInputTextCallbackData* data) {
	auto* owner = static_cast<Owner*>(data->UserData);
	return owner->callback ? owner->callback(data) : 0;
}

template<class Owner>
int stringTextCallback(ImGuiInputTextCallbackData* data) {
	auto* owner = static_cast<Owner*>(data->UserData);
	if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
		owner->text.resize(static_cast<std::size_t>(data->BufTextLen));
		data->Buf = owner->text.data();
	}
	return owner->callback ? owner->callback(data) : 0;
}

} // namespace detail

template<FixedString Id, std::size_t N = 64>
struct InputText {
	static_assert(N > 0);
	static constexpr auto id = Id;

	std::string name;
	std::string placeholder;
	std::array<char, N> buf{};
	ImGuiInputTextFlags flags = 0;   // 固定缓冲区不支持 CallbackResize；动态扩容用 InputTextString
	std::function<int(ImGuiInputTextCallbackData*)> callback;
	std::function<void(const std::string&)> onChange;

	void setName(const char* t) { std::snprintf(buf.data(), N, "%s", t); }
	void setName(const std::string& t) { setName(t.c_str()); }
	void setText(const std::string& t) { setName(t); }
	const char* c_str() const { return buf.data(); }

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 220.0f, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		const ImGuiInputTextFlags effective = flags & ~ImGuiInputTextFlags_CallbackResize;
		const std::string previous = onChange ? c_str() : std::string{};
		const auto cb = callback ? &detail::forwardTextCallback<InputText> : nullptr;
		bool changed = false;
		if (placeholder.empty()) changed = ImGui::InputText(name.c_str(), buf.data(), N, effective, cb, this);
		else changed = ImGui::InputTextWithHint(name.c_str(), placeholder.c_str(), buf.data(), N, effective, cb, this);
		if (changed && onChange && previous != c_str()) onChange(c_str());
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 动态字符串输入：始终启用原生 CallbackResize，文本长度不再受固定缓冲区限制。
template<FixedString Id>
struct InputTextString {
	static constexpr auto id = Id;

	std::string name;
	std::string placeholder;
	std::string text;
	ImGuiInputTextFlags flags = 0;
	std::function<int(ImGuiInputTextCallbackData*)> callback;
	std::function<void(const std::string&)> onChange;

	void setText(std::string value) { text = std::move(value); }
	const char* c_str() const { return text.c_str(); }
	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 220.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		const std::string previous = onChange ? text : std::string{};
		const ImGuiInputTextFlags effective = flags | ImGuiInputTextFlags_CallbackResize;
		bool changed = false;
		if (placeholder.empty()) {
			changed = ImGui::InputText(name.c_str(), text.data(), text.size() + 1,
				effective, &detail::stringTextCallback<InputTextString>, this);
		}
		else {
			changed = ImGui::InputTextWithHint(name.c_str(), placeholder.c_str(), text.data(), text.size() + 1,
				effective, &detail::stringTextCallback<InputTextString>, this);
		}
		if (changed && onChange && previous != text) onChange(text);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 多行文本输入（IME 候选框由窗口层 Platform_SetImeDataFn 定位）
template<FixedString Id, std::size_t N = 4096>
struct InputTextMultiline {
	static_assert(N > 0);
	static constexpr auto id = Id;

	std::string name;
	std::array<char, N> buf{};
	int lines = 5;           // <=0：用 height
	float height = 0.0f;     // >0 优先
	bool allowTab = false;
	ImGuiInputTextFlags flags = 0;
	std::function<int(ImGuiInputTextCallbackData*)> callback;
	std::function<void(const std::string&)> onChange;

	void setText(const std::string& t) { std::snprintf(buf.data(), N, "%s", t.c_str()); }
	const char* c_str() const { return buf.data(); }

	Size hint(const Size& avail) const {
		const float h = height > 0.0f ? height
			: (lines > 0 ? static_cast<float>(lines) * ImGui::GetTextLineHeightWithSpacing()
				: ImGui::GetTextLineHeightWithSpacing() * 5.0f);
		return Size{avail.w > 0.0f ? avail.w : 320.0f, h};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const ImGuiInputTextFlags tabFlag = allowTab ? ImGuiInputTextFlags_AllowTabInput : 0;
		const ImGuiInputTextFlags effective = (flags | tabFlag) & ~ImGuiInputTextFlags_CallbackResize;
		const std::string previous = onChange ? c_str() : std::string{};
		const auto cb = callback ? &detail::forwardTextCallback<InputTextMultiline> : nullptr;
		const bool changed = ImGui::InputTextMultiline(name.c_str(), buf.data(), N,
			ImVec2(r.w, r.h), effective, cb, this);
		if (changed && onChange && previous != c_str()) onChange(c_str());
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ImGui 标量控件支持的全部数据类型。N == 1 绑定 T，N > 1 绑定 std::array<T, N>。
template<class T>
concept ImGuiScalar = std::same_as<T, std::int8_t> || std::same_as<T, std::uint8_t>
	|| std::same_as<T, std::int16_t> || std::same_as<T, std::uint16_t>
	|| std::same_as<T, std::int32_t> || std::same_as<T, std::uint32_t>
	|| std::same_as<T, std::int64_t> || std::same_as<T, std::uint64_t>
	|| std::same_as<T, float> || std::same_as<T, double>;

namespace detail {

template<ImGuiScalar T>
inline constexpr ImGuiDataType imguiDataType = [] {
	if constexpr (std::same_as<T, std::int8_t>) return ImGuiDataType_S8;
	else if constexpr (std::same_as<T, std::uint8_t>) return ImGuiDataType_U8;
	else if constexpr (std::same_as<T, std::int16_t>) return ImGuiDataType_S16;
	else if constexpr (std::same_as<T, std::uint16_t>) return ImGuiDataType_U16;
	else if constexpr (std::same_as<T, std::int32_t>) return ImGuiDataType_S32;
	else if constexpr (std::same_as<T, std::uint32_t>) return ImGuiDataType_U32;
	else if constexpr (std::same_as<T, std::int64_t>) return ImGuiDataType_S64;
	else if constexpr (std::same_as<T, std::uint64_t>) return ImGuiDataType_U64;
	else if constexpr (std::same_as<T, float>) return ImGuiDataType_Float;
	else return ImGuiDataType_Double;
}();

template<class T, std::size_t N>
using ScalarValue = std::conditional_t<N == 1, T, std::array<T, N>>;

template<class T>
bool scalarValueChanged(const T& before, const T& after) {
	static_assert(std::is_trivially_copyable_v<T>);
	return std::memcmp(&before, &after, sizeof(T)) != 0;
}

} // namespace detail

template<FixedString Id, ImGuiScalar T, std::size_t N = 1>
struct InputScalar {
	static_assert(N > 0 && N <= static_cast<std::size_t>(std::numeric_limits<int>::max()), "wg2: component count must fit int");
	static constexpr auto id = Id;
	using Value = detail::ScalarValue<T, N>;

	std::string name;
	Value* value = nullptr;
	T step = (N == 1 && std::is_integral_v<T>) ? T{1} : T{};
	T stepFast = (N == 1 && std::is_integral_v<T>) ? T{100} : T{};
	std::string format;             // 空 = 使用 ImGui 对应类型的默认格式
	bool hideValue = false;   // true = 不显示数值文本（ImGui format 传空串）
	ImGuiInputTextFlags flags = 0;
	std::function<void(const Value&)> onChange;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 160.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!value) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		if constexpr (N == 1 && std::same_as<T, std::int32_t>) {
			if (!fmt && (flags & ImGuiInputTextFlags_CharsHexadecimal)) fmt = "%08X";
		}
		const T* stepPtr = step > T{} ? &step : nullptr;
		const T* fastPtr = stepFast > T{} ? &stepFast : nullptr;
		Value previous{};
		if (onChange) previous = *value;
		bool changed = false;
		if constexpr (N == 1) {
			changed = ImGui::InputScalar(name.c_str(), detail::imguiDataType<T>, value,
				stepPtr, fastPtr, fmt, flags);
		}
		else {
			changed = ImGui::InputScalarN(name.c_str(), detail::imguiDataType<T>, value->data(),
				static_cast<int>(N), stepPtr, fastPtr, fmt, flags);
		}
		if (changed && onChange && detail::scalarValueChanged(previous, *value)) onChange(*value);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ImGuiScalar T, std::size_t N>
using InputScalarN = InputScalar<Id, T, N>;

template<FixedString Id, ImGuiScalar T, std::size_t N = 1>
struct SliderScalar {
	static_assert(N > 0 && N <= static_cast<std::size_t>(std::numeric_limits<int>::max()), "wg2: component count must fit int");
	static constexpr auto id = Id;
	using Value = detail::ScalarValue<T, N>;

	std::string name;
	Value* value = nullptr;
	T mn = T{};
	T mx = std::is_floating_point_v<T> ? T{1} : T{100};
	std::string format;
	bool hideValue = false;   // true = 不显示数值文本（ImGui format 传空串）
	ImGuiSliderFlags flags = 0;
	std::function<void(const Value&)> onChange;

	Size hint(const Size& avail) const {
		const float fallback = std::is_floating_point_v<T> ? 200.0f : 160.0f;
		return Size{avail.w > 0.0f ? avail.w : fallback, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!value) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		Value previous{};
		if (onChange) previous = *value;
		bool changed = false;
		if constexpr (N == 1) {
			changed = ImGui::SliderScalar(name.c_str(), detail::imguiDataType<T>, value,
				&mn, &mx, fmt, flags);
		}
		else {
			changed = ImGui::SliderScalarN(name.c_str(), detail::imguiDataType<T>, value->data(),
				static_cast<int>(N), &mn, &mx, fmt, flags);
		}
		if (changed && onChange && detail::scalarValueChanged(previous, *value)) onChange(*value);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ImGuiScalar T, std::size_t N>
using SliderScalarN = SliderScalar<Id, T, N>;

template<FixedString Id, ImGuiScalar T, std::size_t N = 1>
struct DragScalar {
	static_assert(N > 0 && N <= static_cast<std::size_t>(std::numeric_limits<int>::max()), "wg2: component count must fit int");
	static constexpr auto id = Id;
	using Value = detail::ScalarValue<T, N>;

	std::string name;
	Value* value = nullptr;
	float speed = std::is_floating_point_v<T> ? 0.01f : 1.0f;
	T mn = T{};
	T mx = std::is_floating_point_v<T> ? T{10} : static_cast<T>(sizeof(T) == 1 ? 100 : 1000);
	std::string format;
	bool hideValue = false;   // true = 不显示数值文本（ImGui format 传空串）
	ImGuiSliderFlags flags = 0;
	std::function<void(const Value&)> onChange;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 160.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!value) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		Value previous{};
		if (onChange) previous = *value;
		bool changed = false;
		if constexpr (N == 1) {
			changed = ImGui::DragScalar(name.c_str(), detail::imguiDataType<T>, value,
				speed, &mn, &mx, fmt, flags);
		}
		else {
			changed = ImGui::DragScalarN(name.c_str(), detail::imguiDataType<T>, value->data(),
				static_cast<int>(N), speed, &mn, &mx, fmt, flags);
		}
		if (changed && onChange && detail::scalarValueChanged(previous, *value)) onChange(*value);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ImGuiScalar T, std::size_t N>
using DragScalarN = DragScalar<Id, T, N>;

// 范围拖拽只由 ImGui 提供 float/int 两种版本。
template<FixedString Id, class T>
requires (std::same_as<T, float> || std::same_as<T, std::int32_t>)
struct DragRange {
	static constexpr auto id = Id;
	std::string name;
	T* currentMin = nullptr;
	T* currentMax = nullptr;
	float speed = std::is_floating_point_v<T> ? 0.01f : 1.0f;
	T mn = T{};
	T mx = std::is_floating_point_v<T> ? T{10} : static_cast<T>(sizeof(T) == 1 ? 100 : 1000);
	std::string format;
	bool hideValue = false;   // true = 不显示数值文本（ImGui format 传空串）
	std::string formatMax;
	ImGuiSliderFlags flags = 0;
	std::function<void(const T&, const T&)> onChange;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 200.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!currentMin || !currentMax) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		const char* fmtMax = formatMax.empty() ? nullptr : formatMax.c_str();
		T previousMin{}, previousMax{};
		if (onChange) { previousMin = *currentMin; previousMax = *currentMax; }
		bool changed = false;
		if constexpr (std::same_as<T, float>) {
			changed = ImGui::DragFloatRange2(name.c_str(), currentMin, currentMax,
				speed, mn, mx, fmt, fmtMax, flags);
		}
		else {
			changed = ImGui::DragIntRange2(name.c_str(), currentMin, currentMax,
				speed, mn, mx, fmt, fmtMax, flags);
		}
		if (changed && onChange && (detail::scalarValueChanged(previousMin, *currentMin)
			|| detail::scalarValueChanged(previousMax, *currentMax))) onChange(*currentMin, *currentMax);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ImGuiScalar T>
struct VSliderScalar {
	static constexpr auto id = Id;
	std::string name;
	T* value = nullptr;
	ImVec2 size{40.0f, 160.0f};
	T mn = T{};
	T mx = std::is_floating_point_v<T> ? T{1} : T{100};
	std::string format;
	bool hideValue = false;   // true = 不显示数值文本（ImGui format 传空串）
	ImGuiSliderFlags flags = 0;
	std::function<void(const T&)> onChange;

	Size hint(const Size&) const { return Size{size.x, size.y}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!value) return;
		const ImVec2 sz{r.w > 0.0f ? r.w : size.x, r.h > 0.0f ? r.h : size.y};
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		const T previous = onChange ? *value : T{};
		const bool changed = ImGui::VSliderScalar(name.c_str(), sz, detail::imguiDataType<T>, value,
			&mn, &mx, fmt, flags);
		if (changed && onChange && detail::scalarValueChanged(previous, *value)) onChange(*value);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct SliderAngle {
	static constexpr auto id = Id;
	std::string name;
	float* valueRad = nullptr;
	float degMin = -360.0f, degMax = 360.0f;
	std::string format;
	bool hideValue = false;   // true = 不显示数值文本（ImGui format 传空串）
	ImGuiSliderFlags flags = 0;
	std::function<void(float)> onChange;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 160.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!valueRad) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		const char* fmt = format.empty() ? "%.0f deg" : format.c_str();
		const float previous = onChange ? *valueRad : 0.0f;
		const bool changed = ImGui::SliderAngle(name.c_str(), valueRad, degMin, degMax, fmt, flags);
		if (changed && onChange && detail::scalarValueChanged(previous, *valueRad)) onChange(*valueRad);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 兼容既有名称，同时提供与 ImGui 对应的完整向量/范围别名。
template<FixedString Id> using InputInt = InputScalar<Id, std::int32_t>;
template<FixedString Id> using InputFloat = InputScalar<Id, float>;
template<FixedString Id> using InputDouble = InputScalar<Id, double>;
template<FixedString Id> using InputInt2 = InputScalar<Id, std::int32_t, 2>;
template<FixedString Id> using InputInt3 = InputScalar<Id, std::int32_t, 3>;
template<FixedString Id> using InputInt4 = InputScalar<Id, std::int32_t, 4>;
template<FixedString Id> using InputFloat2 = InputScalar<Id, float, 2>;
template<FixedString Id> using InputFloat3 = InputScalar<Id, float, 3>;
template<FixedString Id> using InputFloat4 = InputScalar<Id, float, 4>;

template<FixedString Id> using SliderF = SliderScalar<Id, float>;
template<FixedString Id> using SliderInt = SliderScalar<Id, std::int32_t>;
template<FixedString Id> using SliderFloat = SliderScalar<Id, float>;
template<FixedString Id> using SliderFloat2 = SliderScalar<Id, float, 2>;
template<FixedString Id> using SliderFloat3 = SliderScalar<Id, float, 3>;
template<FixedString Id> using SliderFloat4 = SliderScalar<Id, float, 4>;
template<FixedString Id> using SliderInt2 = SliderScalar<Id, std::int32_t, 2>;
template<FixedString Id> using SliderInt3 = SliderScalar<Id, std::int32_t, 3>;
template<FixedString Id> using SliderInt4 = SliderScalar<Id, std::int32_t, 4>;

template<FixedString Id> using DragF = DragScalar<Id, float>;
template<FixedString Id> using DragI = DragScalar<Id, std::int32_t>;
template<FixedString Id> using DragFloat = DragScalar<Id, float>;
template<FixedString Id> using DragInt = DragScalar<Id, std::int32_t>;
template<FixedString Id> using DragFloat2 = DragScalar<Id, float, 2>;
template<FixedString Id> using DragFloat3 = DragScalar<Id, float, 3>;
template<FixedString Id> using DragFloat4 = DragScalar<Id, float, 4>;
template<FixedString Id> using DragInt2 = DragScalar<Id, std::int32_t, 2>;
template<FixedString Id> using DragInt3 = DragScalar<Id, std::int32_t, 3>;
template<FixedString Id> using DragInt4 = DragScalar<Id, std::int32_t, 4>;
template<FixedString Id> using DragFloatRange2 = DragRange<Id, float>;
template<FixedString Id> using DragIntRange2 = DragRange<Id, std::int32_t>;
template<FixedString Id> using VSliderFloat = VSliderScalar<Id, float>;
template<FixedString Id> using VSliderInt = VSliderScalar<Id, std::int32_t>;

template<FixedString Id>
struct Combo {
	static constexpr auto id = Id;
	std::string name;
	int* current = nullptr;
	const char* const* items = nullptr;
	int count = 0;
	int popupMaxHeightInItems = -1;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 220.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!current || !items) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		ImGui::Combo(name.c_str(), current, items, count, popupMaxHeightInItems);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct RadioButton {
	static constexpr auto id = Id;
	std::string name;
	bool* active = nullptr;

	Size hint(const Size&) const {
		const float w = ImGui::CalcTextSize(name.c_str()).x
			+ ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
		return Size{w, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (active) ImGui::RadioButton(name.c_str(), active);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct RadioGroup {
	static constexpr auto id = Id;
	const char* const* items = nullptr;
	int count = 0;
	int* current = nullptr;

	Size hint(const Size&) const {
		const float h = static_cast<float>(count) * detail::frameH()
			+ (count > 1 ? static_cast<float>(count - 1) * ImGui::GetStyle().ItemSpacing.y : 0.0f);
		return Size{160.0f, h};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (!items || !current) return;
		for (int i = 0; i < count; ++i) {
			bool sel = (i == *current);
			if (ImGui::RadioButton(items[i], &sel)) *current = i;
		}
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct ListBox {
	static constexpr auto id = Id;
	std::string name;
	const char* const* items = nullptr;
	int count = 0;
	int* current = nullptr;
	int heightInItems = -1;

	Size hint(const Size&) const {
		// 与 ImGui::ListBox / BeginListBox 的实际尺寸一致（见 imgui/src/imgui_widgets.cpp）：
		// 缺省行数 = min(count, 7)；行高用「行数 + 0.25」保留滚动边界；纵向内边距是 FramePadding.y
		const int rows = heightInItems < 0 ? std::min(count, 7) : heightInItems;
		const float h = ImGui::GetStyle().FramePadding.y * 2.0f
			+ ImGui::GetTextLineHeightWithSpacing() * (static_cast<float>(rows) + 0.25f);
		return Size{160.0f, static_cast<float>(static_cast<int>(h))};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!items || !current) return;
		ImGui::SetNextItemWidth(detail::frameWidthFor(r.w, name.c_str()));
		// 高度取布局给的 r.h（hint 已按 ImGui 默认行数算）；列表内容与 ImGui::ListBox 同样裁剪
		if (!ImGui::BeginListBox(name.c_str(), ImVec2(0.0f, r.h))) return;
		ImGuiListClipper clipper;
		clipper.Begin(count, ImGui::GetTextLineHeightWithSpacing());
		if (*current >= 0 && *current < count) clipper.IncludeItemByIndex(*current);
		while (clipper.Step()) {
			for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
				ImGui::PushID(i);
				const char* label = items[i] ? items[i] : "*Unknown item*";
				if (ImGui::Selectable(label, i == *current)) *current = i;
				if (i == *current) ImGui::SetItemDefaultFocus();
				ImGui::PopID();
			}
		}
		ImGui::EndListBox();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

} // namespace Mk::wg2
