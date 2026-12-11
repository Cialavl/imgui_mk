export module mkui:controls_input;
import std;
import :types;
import :backend;
import :widget;

// mkui:controls_input —— 输入类原子控件与交互封装。
//
// 由 imgui_mk/include/imgui_mk/ui/wg2/widgets/ 下的 input.h、search.h、dragdrop.h、
// contextmenu.h 迁移：控件仍是直接 template struct（绑定指针 + 内嵌 ChromeSlot），
// 公开 API 的类型名、成员名、模板参数、函数名与语义保持不变，只把原生类型/调用
// 换成框架类型与 backend:: 同名入口。本分区不出现任何原生头文件或原生类型。
//
// 文本编辑回调通过 TextEditData 传递：后端 C 回调由本分区的模板跳板转换；
// 动态字符串输入在原生 resize 事件里同步 std::string 容量，并把新缓冲写回原生
// 编辑状态（写回动作需要原生访问，实现见 src/controls_input_local.cpp）。

namespace Mk::wg2::detail {
// 把动态字符串的新缓冲写回原生文本编辑状态（实现：src/controls_input_local.cpp）。
// 非导出：只供本分区的 inline 模板在实例化时引用。
void textEditSetBuffer(TextEditData& data, char* buf);

// 文本编辑回调跳板：把后端 C 回调转成框架回调（Owner::callback）。
// Owner 约定：成员 callback 为 std::function<int(TextEditData*)>；
// 动态字符串版本的 Owner 还需有 std::string text 成员。
template<class Owner>
inline int editCallbackTrampoline(TextEditData* data, void* userData) {
	auto* owner = static_cast<Owner*>(userData);
	return owner->callback ? owner->callback(data) : 0;
}

template<class Owner>
inline int resizeEditCallbackTrampoline(TextEditData* data, void* userData) {
	auto* owner = static_cast<Owner*>(userData);
	if (data->isResizeEvent()) {
		owner->text.resize(static_cast<std::size_t>(data->bufferLength()));
		textEditSetBuffer(*data, owner->text.data());
	}
	return owner->callback ? owner->callback(data) : 0;
}
} // namespace Mk::wg2::detail

export namespace Mk::wg2 {

// ============ 勾选 ============

template<FixedString Id>
struct CheckBox {
	static constexpr auto id = Id;

	std::string name;
	bool* checked = nullptr;
	// 勾选状态变化时回调（事件式，不必每帧轮询）
	std::function<void(bool)> onChange;

	Size hint(const Size&) const {
		const float w = backend::CalcTextSize(name).x
			+ backend::GetFrameHeight() + backend::Style().itemInnerSpacing.x;
		return Size{w, detail::frameH()};
	}

	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		if (!checked) return;
		if (backend::Checkbox(name, checked) && onChange) onChange(*checked);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 单行文本输入（固定缓冲区） ============

template<FixedString Id, std::size_t N = 64>
struct InputText {
	static_assert(N > 0);
	static constexpr auto id = Id;

	std::string name;
	std::string placeholder;
	std::array<char, N> buf{};
	InputTextFlags flags = 0;   // 固定缓冲区不支持 CallbackResize；动态扩容用 InputTextString
	std::function<int(TextEditData*)> callback;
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
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		const InputTextFlags effective = flags & ~inputtextflags::CallbackResize;
		const std::string previous = onChange ? c_str() : std::string{};
		const auto cb = callback ? &detail::editCallbackTrampoline<InputText> : nullptr;
		bool changed = false;
		if (placeholder.empty()) changed = backend::InputText(name, buf.data(), N, effective, cb, this);
		else changed = backend::InputTextWithHint(name, placeholder, buf.data(), N, effective, cb, this);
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
	InputTextFlags flags = 0;
	std::function<int(TextEditData*)> callback;
	std::function<void(const std::string&)> onChange;

	void setText(std::string value) { text = std::move(value); }
	const char* c_str() const { return text.c_str(); }
	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 220.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		const std::string previous = onChange ? text : std::string{};
		const InputTextFlags effective = flags | inputtextflags::CallbackResize;
		bool changed = false;
		if (placeholder.empty()) {
			changed = backend::InputText(name, text.data(), text.size() + 1,
				effective, &detail::resizeEditCallbackTrampoline<InputTextString>, this);
		}
		else {
			changed = backend::InputTextWithHint(name, placeholder, text.data(), text.size() + 1,
				effective, &detail::resizeEditCallbackTrampoline<InputTextString>, this);
		}
		if (changed && onChange && previous != text) onChange(text);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 多行文本输入 ============

// 多行文本输入（IME 候选框由窗口层平台回调定位）
template<FixedString Id, std::size_t N = 4096>
struct InputTextMultiline {
	static_assert(N > 0);
	static constexpr auto id = Id;

	std::string name;
	std::array<char, N> buf{};
	int lines = 5;           // <=0：用 height
	float height = 0.0f;     // >0 优先
	bool allowTab = false;
	InputTextFlags flags = 0;
	std::function<int(TextEditData*)> callback;
	std::function<void(const std::string&)> onChange;

	void setText(const std::string& t) { std::snprintf(buf.data(), N, "%s", t.c_str()); }
	const char* c_str() const { return buf.data(); }

	Size hint(const Size& avail) const {
		const float h = height > 0.0f ? height
			: (lines > 0 ? static_cast<float>(lines) * backend::GetTextLineHeightWithSpacing()
				: backend::GetTextLineHeightWithSpacing() * 5.0f);
		return Size{avail.w > 0.0f ? avail.w : 320.0f, h};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const InputTextFlags tabFlag = allowTab ? inputtextflags::AllowTabInput : 0;
		const InputTextFlags effective = (flags | tabFlag) & ~inputtextflags::CallbackResize;
		const std::string previous = onChange ? c_str() : std::string{};
		const auto cb = callback ? &detail::editCallbackTrampoline<InputTextMultiline> : nullptr;
		const bool changed = backend::InputTextMultiline(name, buf.data(), N,
			Vec2{r.w, r.h}, effective, cb, this);
		if (changed && onChange && previous != c_str()) onChange(c_str());
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 标量 / 滑块 / 拖拽 ============

// 原生标量控件支持的全部数据类型。N == 1 绑定 T，N > 1 绑定 std::array<T, N>。
template<class T>
concept ScalarLike = std::same_as<T, std::int8_t> || std::same_as<T, std::uint8_t>
	|| std::same_as<T, std::int16_t> || std::same_as<T, std::uint16_t>
	|| std::same_as<T, std::int32_t> || std::same_as<T, std::uint32_t>
	|| std::same_as<T, std::int64_t> || std::same_as<T, std::uint64_t>
	|| std::same_as<T, float> || std::same_as<T, double>;

namespace detail {

// 框架标量类型 → 后端标量数据类型（S8/U8/.../Float/Double）的常量表
template<ScalarLike T>
constexpr ScalarDataType scalarDataType() {
	if constexpr (std::same_as<T, std::int8_t>) return ScalarDataType::S8;
	else if constexpr (std::same_as<T, std::uint8_t>) return ScalarDataType::U8;
	else if constexpr (std::same_as<T, std::int16_t>) return ScalarDataType::S16;
	else if constexpr (std::same_as<T, std::uint16_t>) return ScalarDataType::U16;
	else if constexpr (std::same_as<T, std::int32_t>) return ScalarDataType::S32;
	else if constexpr (std::same_as<T, std::uint32_t>) return ScalarDataType::U32;
	else if constexpr (std::same_as<T, std::int64_t>) return ScalarDataType::S64;
	else if constexpr (std::same_as<T, std::uint64_t>) return ScalarDataType::U64;
	else if constexpr (std::same_as<T, float>) return ScalarDataType::Float;
	else return ScalarDataType::Double;
}

template<class T, std::size_t N>
using ScalarValue = std::conditional_t<N == 1, T, std::array<T, N>>;

template<class T>
bool scalarValueChanged(const T& before, const T& after) {
	static_assert(std::is_trivially_copyable_v<T>);
	return std::memcmp(&before, &after, sizeof(T)) != 0;
}

} // namespace detail

template<FixedString Id, ScalarLike T, std::size_t N = 1>
struct InputScalar {
	static_assert(N > 0 && N <= static_cast<std::size_t>(std::numeric_limits<int>::max()), "wg2: component count must fit int");
	static constexpr auto id = Id;
	using Value = detail::ScalarValue<T, N>;

	std::string name;
	Value* value = nullptr;
	T step = (N == 1 && std::is_integral_v<T>) ? T{1} : T{};
	T stepFast = (N == 1 && std::is_integral_v<T>) ? T{100} : T{};
	std::string format;             // 空 = 使用后端对应类型的默认格式
	bool hideValue = false;   // true = 不显示数值文本（format 传空串）
	InputTextFlags flags = 0;
	std::function<void(const Value&)> onChange;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 160.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!value) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		if constexpr (N == 1 && std::same_as<T, std::int32_t>) {
			if (!fmt && (flags & inputtextflags::CharsHexadecimal)) fmt = "%08X";
		}
		const T* stepPtr = step > T{} ? &step : nullptr;
		const T* fastPtr = stepFast > T{} ? &stepFast : nullptr;
		Value previous{};
		if (onChange) previous = *value;
		bool changed = false;
		if constexpr (N == 1) {
			changed = backend::InputScalar(name, detail::scalarDataType<T>(), value,
				stepPtr, fastPtr, fmt, flags);
		}
		else {
			changed = backend::InputScalarN(name, detail::scalarDataType<T>(), value->data(),
				static_cast<int>(N), stepPtr, fastPtr, fmt, flags);
		}
		if (changed && onChange && detail::scalarValueChanged(previous, *value)) onChange(*value);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ScalarLike T, std::size_t N>
using InputScalarN = InputScalar<Id, T, N>;

template<FixedString Id, ScalarLike T, std::size_t N = 1>
struct SliderScalar {
	static_assert(N > 0 && N <= static_cast<std::size_t>(std::numeric_limits<int>::max()), "wg2: component count must fit int");
	static constexpr auto id = Id;
	using Value = detail::ScalarValue<T, N>;

	std::string name;
	Value* value = nullptr;
	T mn = T{};
	T mx = std::is_floating_point_v<T> ? T{1} : T{100};
	std::string format;
	bool hideValue = false;   // true = 不显示数值文本（format 传空串）
	SliderFlags flags = 0;
	std::function<void(const Value&)> onChange;

	Size hint(const Size& avail) const {
		const float fallback = std::is_floating_point_v<T> ? 200.0f : 160.0f;
		return Size{avail.w > 0.0f ? avail.w : fallback, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!value) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		Value previous{};
		if (onChange) previous = *value;
		bool changed = false;
		if constexpr (N == 1) {
			changed = backend::SliderScalar(name, detail::scalarDataType<T>(), value,
				&mn, &mx, fmt, flags);
		}
		else {
			changed = backend::SliderScalarN(name, detail::scalarDataType<T>(), value->data(),
				static_cast<int>(N), &mn, &mx, fmt, flags);
		}
		if (changed && onChange && detail::scalarValueChanged(previous, *value)) onChange(*value);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ScalarLike T, std::size_t N>
using SliderScalarN = SliderScalar<Id, T, N>;

template<FixedString Id, ScalarLike T, std::size_t N = 1>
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
	bool hideValue = false;   // true = 不显示数值文本（format 传空串）
	SliderFlags flags = 0;
	std::function<void(const Value&)> onChange;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 160.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!value) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		Value previous{};
		if (onChange) previous = *value;
		bool changed = false;
		if constexpr (N == 1) {
			changed = backend::DragScalar(name, detail::scalarDataType<T>(), value,
				speed, &mn, &mx, fmt, flags);
		}
		else {
			changed = backend::DragScalarN(name, detail::scalarDataType<T>(), value->data(),
				static_cast<int>(N), speed, &mn, &mx, fmt, flags);
		}
		if (changed && onChange && detail::scalarValueChanged(previous, *value)) onChange(*value);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ScalarLike T, std::size_t N>
using DragScalarN = DragScalar<Id, T, N>;

// 范围拖拽只由原生后端提供 float/int 两种版本。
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
	bool hideValue = false;   // true = 不显示数值文本（format 传空串）
	std::string formatMax;
	SliderFlags flags = 0;
	std::function<void(const T&, const T&)> onChange;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 200.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!currentMin || !currentMax) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		const char* fmtMax = formatMax.empty() ? nullptr : formatMax.c_str();
		T previousMin{}, previousMax{};
		if (onChange) { previousMin = *currentMin; previousMax = *currentMax; }
		bool changed = false;
		if constexpr (std::same_as<T, float>) {
			changed = backend::DragFloatRange2(name, currentMin, currentMax,
				speed, mn, mx, fmt, fmtMax, flags);
		}
		else {
			changed = backend::DragIntRange2(name, currentMin, currentMax,
				speed, mn, mx, fmt, fmtMax, flags);
		}
		if (changed && onChange && (detail::scalarValueChanged(previousMin, *currentMin)
			|| detail::scalarValueChanged(previousMax, *currentMax))) onChange(*currentMin, *currentMax);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ScalarLike T>
struct VSliderScalar {
	static constexpr auto id = Id;
	std::string name;
	T* value = nullptr;
	Size size{40.0f, 160.0f};
	T mn = T{};
	T mx = std::is_floating_point_v<T> ? T{1} : T{100};
	std::string format;
	bool hideValue = false;   // true = 不显示数值文本（format 传空串）
	SliderFlags flags = 0;
	std::function<void(const T&)> onChange;

	Size hint(const Size&) const { return Size{size.w, size.h}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!value) return;
		const Vec2 sz{r.w > 0.0f ? r.w : size.w, r.h > 0.0f ? r.h : size.h};
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		const T previous = onChange ? *value : T{};
		const bool changed = backend::VSliderScalar(name, sz, detail::scalarDataType<T>(), value,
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
	bool hideValue = false;   // true = 不显示数值文本（format 传空串）
	SliderFlags flags = 0;
	std::function<void(float)> onChange;

	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 160.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!valueRad) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		const char* fmt = format.empty() ? "%.0f deg" : format.c_str();
		const float previous = onChange ? *valueRad : 0.0f;
		const bool changed = backend::SliderAngle(name, valueRad, degMin, degMax, fmt, flags);
		if (changed && onChange && detail::scalarValueChanged(previous, *valueRad)) onChange(*valueRad);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 兼容既有名称，同时提供与标量控件对应的完整向量/范围别名。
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

// ============ 下拉 / 单选 / 列表 ============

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
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		backend::Combo(name, current, items, count, popupMaxHeightInItems);
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id>
struct RadioButton {
	static constexpr auto id = Id;
	std::string name;
	bool* active = nullptr;

	Size hint(const Size&) const {
		const float w = backend::CalcTextSize(name).x
			+ backend::GetFrameHeight() + backend::Style().itemInnerSpacing.x;
		return Size{w, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (active) backend::RadioButtonPtr(name, active);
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
			+ (count > 1 ? static_cast<float>(count - 1) * backend::Style().itemSpacing.y : 0.0f);
		return Size{160.0f, h};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (!items || !current) return;
		for (int i = 0; i < count; ++i) {
			bool sel = (i == *current);
			if (backend::RadioButtonPtr(items[i], &sel)) *current = i;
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
		// 与原生 ListBox / BeginListBox 的实际尺寸一致（见引擎 widgets 源码）：
		// 缺省行数 = min(count, 7)；行高用「行数 + 0.25」保留滚动边界；纵向内边距是 FramePadding.y
		const int rows = heightInItems < 0 ? std::min(count, 7) : heightInItems;
		const float h = backend::Style().framePadding.y * 2.0f
			+ backend::GetTextLineHeightWithSpacing() * (static_cast<float>(rows) + 0.25f);
		return Size{160.0f, static_cast<float>(static_cast<int>(h))};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!items || !current) return;
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		// 高度取布局给的 r.h（hint 已按原生默认行数算）；列表内容与原生 ListBox 同样裁剪
		if (!backend::BeginListBox(name, Vec2(0.0f, r.h))) return;
		ListClipper clipper;
		clipper.begin(count, backend::GetTextLineHeightWithSpacing());
		if (*current >= 0 && *current < count) clipper.includeItem(*current);
		while (clipper.step()) {
			for (int i = clipper.displayStart(); i < clipper.displayEnd(); ++i) {
				backend::PushID(i);
				const char* label = items[i] ? items[i] : "*Unknown item*";
				if (backend::Selectable(label, i == *current)) *current = i;
				if (i == *current) backend::SetItemDefaultFocus();
				backend::PopID();
			}
		}
		backend::EndListBox();
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 可搜索下拉：输入过滤 + 列表选择 ============

namespace detail {
inline bool containsNoCase(const std::string& hay, const std::string& needle) {
	if (needle.empty()) return true;
	auto lower = [](unsigned char c) { return static_cast<char>(std::tolower(c)); };
	const std::size_t n = needle.size();
	if (hay.size() < n) return false;
	for (std::size_t i = 0; i + n <= hay.size(); ++i) {
		bool ok = true;
		for (std::size_t k = 0; k < n; ++k) {
			if (lower(static_cast<unsigned char>(hay[i + k])) != lower(static_cast<unsigned char>(needle[k]))) {
				ok = false;
				break;
			}
		}
		if (ok) return true;
	}
	return false;
}

// 过滤后的索引表（大小写不敏感子串）
inline std::vector<int> filterItems(const std::vector<std::string>& items, const std::string& query) {
	std::vector<int> out;
	out.reserve(items.size());
	for (int i = 0; i < static_cast<int>(items.size()); ++i) {
		if (containsNoCase(items[static_cast<std::size_t>(i)], query)) out.push_back(i);
	}
	return out;
}
} // namespace detail

template<FixedString Id>
struct SearchCombo {
	static constexpr auto id = Id;

	std::string name;
	std::vector<std::string> items;
	int* selected = nullptr;                 // 选中索引（可空）
	std::string placeholder = "搜索...";
	std::function<void(int)> onChange;
	char query[128]{};

	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 220.0f, backend::GetFrameHeight()};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect&) {
		std::string_view preview = placeholder;
		if (selected && *selected >= 0 && *selected < static_cast<int>(items.size())) {
			preview = items[static_cast<std::size_t>(*selected)];
		}
		const char* cid = name.empty() ? id.data : name.c_str();
		if (backend::BeginCombo(cid, preview)) {
			backend::InputTextWithHint("##filter", placeholder, query, sizeof(query), 0, nullptr, nullptr);
			backend::Separator();
			const std::vector<int> shown = detail::filterItems(items, query);
			if (shown.empty()) backend::TextDisabled("（无匹配）");
			for (int idx : shown) {
				const bool cur = selected && *selected == idx;
				if (backend::Selectable(items[static_cast<std::size_t>(idx)], cur)) {
					if (selected) *selected = idx;
					if (onChange) onChange(idx);
				}
				if (cur) backend::SetItemDefaultFocus();
			}
			backend::EndCombo();
		}
	}
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 拖放：类型安全的拖拽源 / 接收目标 ============
// 负载类型用 typeid hash 生成签名（原生负载类型名 ≤32 字符）。

// 负载签名：同一 T 一致，不同 T 不同
template <class T>
inline const char* payloadType() {
	static const std::string token = [] {
		std::string t = "wg2:";
		t += std::to_string(typeid(T).hash_code());
		return t;
	}();
	return token.c_str();
}

// 拖拽源：在控件绘制之后调用（依赖当前 item 的 hover 状态）
template <class T>
bool dragSource(std::string_view label, const T& payload) {
	if (!backend::BeginDragDropSource(dragdropflags::SourceAllowNullID)) return false;
	backend::SetDragDropPayload(payloadType<T>(), &payload, sizeof(T));
	if (!label.empty()) backend::TextUnformatted(label);
	backend::EndDragDropSource();
	return true;
}

// 接收目标：本帧放下成功时调用 onDrop(payload) 并返回 true
template <class T, class F>
bool dropTarget(F&& onDrop) {
	if (!backend::BeginDragDropTarget()) return false;
	bool got = false;
	const DragDropPayload payload = backend::AcceptDragDropPayload(payloadType<T>());
	if (payload && payload.data && payload.size == sizeof(T)) {
		onDrop(*static_cast<const T*>(payload.data));
		got = true;
	}
	backend::EndDragDropTarget();
	return got;
}

// ============ 右键菜单 ============

// 当前 item 上右键弹出（控件绘制之后调用）
template <class F>
bool contextMenu(std::string_view id, F&& items, PopupFlags flags = popupflags::MouseButtonRight) {
	if (backend::BeginPopupContextItem(id, flags)) {
		items();
		backend::EndPopup();
		return true;
	}
	return false;
}

// 窗口空白处右键弹出
template <class F>
bool contextMenuWindow(std::string_view id, F&& items,
	PopupFlags flags = popupflags::MouseButtonRight | popupflags::NoOpenOverItems) {
	if (backend::BeginPopupContextWindow(id, flags)) {
		items();
		backend::EndPopup();
		return true;
	}
	return false;
}

// 所有窗口之外的空白处右键弹出
template <class F>
bool contextMenuVoid(std::string_view id, F&& items, PopupFlags flags = popupflags::MouseButtonRight) {
	if (backend::BeginPopupContextVoid(id, flags)) {
		items();
		backend::EndPopup();
		return true;
	}
	return false;
}

} // namespace Mk::wg2
