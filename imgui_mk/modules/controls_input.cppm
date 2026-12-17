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

} // namespace Mk::wg2::detail

export namespace Mk::wg2 {

// ============ 勾选 ============

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct CheckBox;

template<FixedString Id, class R, class... Bases>
struct CheckBox<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Field;
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(name, checked); }
	Property<std::string, Dirty::Measure> name;
	Property<bool*, Dirty::Paint> checked{nullptr};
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
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 单行文本输入（固定缓冲区） ============

template<FixedString Id, std::size_t N = 64, class R = void, class = detail::ResourceBases<R>>
struct InputText;

template<FixedString Id, std::size_t N, class R, class... Bases>
struct InputText<Id, N, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Field;
	static_assert(N > 0);
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(name, placeholder, buf, flags); }
	Property<std::string, Dirty::Paint> name;
	Property<std::string, Dirty::Paint> placeholder;
	Property<std::array<char, N>, Dirty::Paint, InputText> buf;
	Property<InputTextFlags, Dirty::Paint> flags{0};   // 固定缓冲区不支持 CallbackResize；动态扩容用 InputTextString
	std::function<int(TextEditData*)> callback;
	std::function<void(const std::string&)> onChange;

	void setName(const char* t) {
		std::array<char, N> next{};
		std::snprintf(next.data(), N, "%s", t);
		buf = next;
	}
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
		const auto cb = callback ? &detail::editCallbackTrampoline<InputText> : nullptr;
		bool changed = false;
		if (placeholder.empty()) changed = backend::InputText(name, buf.edit().data(), N, effective, cb, this);
		else changed = backend::InputTextWithHint(name, placeholder, buf.edit().data(), N, effective, cb, this);
		if (changed) {
			buf.changed();
			if (onChange) onChange(c_str());
		}
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 动态字符串输入：始终启用原生 CallbackResize，文本长度不再受固定缓冲区限制。
template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct InputTextString;

template<FixedString Id, class R, class... Bases>
struct InputTextString<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Field;
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(name, placeholder, text, flags); }
	Property<std::string, Dirty::Paint> name;
	Property<std::string, Dirty::Paint> placeholder;
	Property<std::string, Dirty::Paint, InputTextString> text;
	Property<InputTextFlags, Dirty::Paint> flags{0};
	std::function<int(TextEditData*)> callback;
	std::function<void(const std::string&)> onChange;

	static int resizeCallback(TextEditData* data, void* userData) {
		auto& self = *static_cast<InputTextString*>(userData);
		if (data->isResizeEvent()) {
			auto& buffer = self.text.edit();
			buffer.resize(static_cast<std::size_t>(data->bufferLength()));
			detail::textEditSetBuffer(*data, buffer.data());
		}
		return self.callback ? self.callback(data) : 0;
	}
	void setText(std::string value) { text = std::move(value); }
	const char* c_str() const { return text.c_str(); }
	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 220.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		backend::SetNextItemWidth(detail::frameWidthFor(r.w, name));
		const InputTextFlags effective = flags | inputtextflags::CallbackResize;
		bool changed = false;
		if (placeholder.empty()) {
			changed = backend::InputText(name, text.edit().data(), text.size() + 1,
				effective, &resizeCallback, this);
		}
		else {
			changed = backend::InputTextWithHint(name, placeholder, text.edit().data(), text.size() + 1,
				effective, &resizeCallback, this);
		}
		if (changed) {
			text.changed();
			if (onChange) onChange(text.get());
		}
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// ============ 多行文本输入 ============

// 多行文本输入（IME 候选框由窗口层平台回调定位）
template<FixedString Id, std::size_t N = 4096, class R = void, class = detail::ResourceBases<R>>
struct InputTextMultiline;

// 零容量版本直接编辑借用的动态字符串，适用于在多个文档间切换的编辑器。
template<FixedString Id, class R, class... Bases>
struct InputTextMultiline<Id, 0, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Field;
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(name, value, lines, flags); }
	Property<std::string, Dirty::Paint> name;
	Property<std::string*, Dirty::Paint> value{nullptr};
	Property<int, Dirty::Measure> lines{5};
	Property<InputTextFlags, Dirty::Paint> flags{0};
	std::function<void(const std::string&)> onChange;

	Size hint(const Size& avail) const {
		return {avail.w > 0.f ? avail.w : 320.f, std::max(1, lines.get()) * backend::GetTextLineHeightWithSpacing()};
	}
	Policy policy() const { return {Policy::Expanding, Policy::Expanding}; }
	void draw(const Rect& r) {
		auto* buffer = value.get();
		if (!buffer) return;
		const bool changed = backend::InputTextMultiline(name.empty() ? id.data : name.c_str(),
			buffer->data(), buffer->size() + 1, {r.w, r.h}, flags | inputtextflags::CallbackResize,
			[](TextEditData* event, void* user) {
				if (event->isResizeEvent()) {
					auto& text = *static_cast<std::string*>(user);
					text.resize(static_cast<std::size_t>(event->bufferLength()));
					detail::textEditSetBuffer(*event, text.data());
				}
				return 0;
			}, buffer);
		if (changed && onChange) onChange(*buffer);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{};
};

template<FixedString Id, std::size_t N, class R, class... Bases>
struct InputTextMultiline<Id, N, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Field;
	static_assert(N > 0);
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(name, buf, lines, height, allowTab, flags); }
	Property<std::string, Dirty::Paint> name;
	Property<std::array<char, N>, Dirty::Paint, InputTextMultiline> buf;
	Property<int, Dirty::Measure> lines{5};   // <=0：用 height
	Property<float, Dirty::Measure> height{0.0f};   // >0 优先
	Property<bool, Dirty::Paint> allowTab{false};
	Property<InputTextFlags, Dirty::Paint> flags{0};
	std::function<int(TextEditData*)> callback;
	std::function<void(const std::string&)> onChange;

	void setText(const std::string& t) {
		std::array<char, N> next{};
		std::snprintf(next.data(), N, "%s", t.c_str());
		buf = next;
	}
	const char* c_str() const { return buf.data(); }

	Size hint(const Size& avail) const {
		const float h = height > 0.0f ? height.get()
			: (lines > 0 ? static_cast<float>(lines) * backend::GetTextLineHeightWithSpacing()
				: backend::GetTextLineHeightWithSpacing() * 5.0f);
		return Size{avail.w > 0.0f ? avail.w : 320.0f, h};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const InputTextFlags tabFlag = allowTab ? inputtextflags::AllowTabInput : 0;
		const InputTextFlags effective = (flags | tabFlag) & ~inputtextflags::CallbackResize;
		const auto cb = callback ? &detail::editCallbackTrampoline<InputTextMultiline> : nullptr;
		const bool changed = backend::InputTextMultiline(name, buf.edit().data(), N,
			Vec2{r.w, r.h}, effective, cb, this);
		if (changed) {
			buf.changed();
			if (onChange) onChange(c_str());
		}
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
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

template<FixedString Id, ScalarLike T, std::size_t N = 1, class R = void, class = detail::ResourceBases<R>>
struct InputScalar;

template<FixedString Id, ScalarLike T, std::size_t N, class R, class... Bases>
struct InputScalar<Id, T, N, R, std::tuple<Bases...>> : Bases... {
	static_assert(N > 0 && N <= static_cast<std::size_t>(std::numeric_limits<int>::max()), "wg2: component count must fit int");
	static constexpr auto id = Id;
	using Value = detail::ScalarValue<T, N>;

	void bindProperties(detail::PropertyLink link) { link(name, value, step, stepFast, format, hideValue, flags); }
	Property<std::string, Dirty::Paint> name;
	Property<Value*, Dirty::Paint> value{nullptr};
	Property<T, Dirty::Paint> step{(N == 1 && std::is_integral_v<T>) ? T{1} : T{}};
	Property<T, Dirty::Paint> stepFast{(N == 1 && std::is_integral_v<T>) ? T{100} : T{}};
	Property<std::string, Dirty::Paint> format;   // 空 = 使用后端对应类型的默认格式
	Property<bool, Dirty::Paint> hideValue{false};   // true = 不显示数值文本（format 传空串）
	Property<InputTextFlags, Dirty::Paint> flags{0};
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
		const T* stepPtr = step > T{} ? &step.get() : nullptr;
		const T* fastPtr = stepFast > T{} ? &stepFast.get() : nullptr;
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
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ScalarLike T, std::size_t N, class R = void>
using InputScalarN = InputScalar<Id, T, N, R>;

template<FixedString Id, ScalarLike T, std::size_t N = 1, class R = void, class = detail::ResourceBases<R>>
struct SliderScalar;

template<FixedString Id, ScalarLike T, std::size_t N, class R, class... Bases>
struct SliderScalar<Id, T, N, R, std::tuple<Bases...>> : Bases... {
	static_assert(N > 0 && N <= static_cast<std::size_t>(std::numeric_limits<int>::max()), "wg2: component count must fit int");
	static constexpr auto id = Id;
	using Value = detail::ScalarValue<T, N>;

	void bindProperties(detail::PropertyLink link) { link(name, value, mn, mx, format, hideValue, flags); }
	Property<std::string, Dirty::Paint> name;
	Property<Value*, Dirty::Paint> value{nullptr};
	Property<T, Dirty::Paint> mn{T{}};
	Property<T, Dirty::Paint> mx{std::is_floating_point_v<T> ? T{1} : T{100}};
	Property<std::string, Dirty::Paint> format;
	Property<bool, Dirty::Paint> hideValue{false};   // true = 不显示数值文本（format 传空串）
	Property<SliderFlags, Dirty::Paint> flags{0};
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
				&mn.get(), &mx.get(), fmt, flags);
		}
		else {
			changed = backend::SliderScalarN(name, detail::scalarDataType<T>(), value->data(),
				static_cast<int>(N), &mn.get(), &mx.get(), fmt, flags);
		}
		if (changed && onChange && detail::scalarValueChanged(previous, *value)) onChange(*value);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ScalarLike T, std::size_t N, class R = void>
using SliderScalarN = SliderScalar<Id, T, N, R>;

template<FixedString Id, ScalarLike T, std::size_t N = 1, class R = void, class = detail::ResourceBases<R>>
struct DragScalar;

template<FixedString Id, ScalarLike T, std::size_t N, class R, class... Bases>
struct DragScalar<Id, T, N, R, std::tuple<Bases...>> : Bases... {
	static_assert(N > 0 && N <= static_cast<std::size_t>(std::numeric_limits<int>::max()), "wg2: component count must fit int");
	static constexpr auto id = Id;
	using Value = detail::ScalarValue<T, N>;

	void bindProperties(detail::PropertyLink link) { link(name, value, speed, mn, mx, format, hideValue, flags); }
	Property<std::string, Dirty::Paint> name;
	Property<Value*, Dirty::Paint> value{nullptr};
	Property<float, Dirty::Paint> speed{std::is_floating_point_v<T> ? 0.01f : 1.0f};
	Property<T, Dirty::Paint> mn{T{}};
	Property<T, Dirty::Paint> mx{std::is_floating_point_v<T> ? T{10} : static_cast<T>(sizeof(T) == 1 ? 100 : 1000)};
	Property<std::string, Dirty::Paint> format;
	Property<bool, Dirty::Paint> hideValue{false};   // true = 不显示数值文本（format 传空串）
	Property<SliderFlags, Dirty::Paint> flags{0};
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
				speed, &mn.get(), &mx.get(), fmt, flags);
		}
		else {
			changed = backend::DragScalarN(name, detail::scalarDataType<T>(), value->data(),
				static_cast<int>(N), speed, &mn.get(), &mx.get(), fmt, flags);
		}
		if (changed && onChange && detail::scalarValueChanged(previous, *value)) onChange(*value);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ScalarLike T, std::size_t N, class R = void>
using DragScalarN = DragScalar<Id, T, N, R>;

// 范围拖拽只由原生后端提供 float/int 两种版本。
template<FixedString Id, class T, class R = void, class = detail::ResourceBases<R>>
requires (std::same_as<T, float> || std::same_as<T, std::int32_t>)
struct DragRange;

template<FixedString Id, class T, class R, class... Bases>
struct DragRange<Id, T, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) {
		link(name, currentMin, currentMax, speed, mn, mx, format, hideValue, formatMax, flags);
	}
	Property<std::string, Dirty::Paint> name;
	Property<T*, Dirty::Paint> currentMin{nullptr};
	Property<T*, Dirty::Paint> currentMax{nullptr};
	Property<float, Dirty::Paint> speed{std::is_floating_point_v<T> ? 0.01f : 1.0f};
	Property<T, Dirty::Paint> mn{T{}};
	Property<T, Dirty::Paint> mx{std::is_floating_point_v<T> ? T{10} : static_cast<T>(sizeof(T) == 1 ? 100 : 1000)};
	Property<std::string, Dirty::Paint> format;
	Property<bool, Dirty::Paint> hideValue{false};   // true = 不显示数值文本（format 传空串）
	Property<std::string, Dirty::Paint> formatMax;
	Property<SliderFlags, Dirty::Paint> flags{0};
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
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, ScalarLike T, class R = void, class = detail::ResourceBases<R>>
struct VSliderScalar;

template<FixedString Id, ScalarLike T, class R, class... Bases>
struct VSliderScalar<Id, T, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(name, value, size, mn, mx, format, hideValue, flags); }
	Property<std::string, Dirty::Paint> name;
	Property<T*, Dirty::Paint> value{nullptr};
	Property<Size, Dirty::Measure> size{Size{40.0f, 160.0f}};
	Property<T, Dirty::Paint> mn{T{}};
	Property<T, Dirty::Paint> mx{std::is_floating_point_v<T> ? T{1} : T{100}};
	Property<std::string, Dirty::Paint> format;
	Property<bool, Dirty::Paint> hideValue{false};   // true = 不显示数值文本（format 传空串）
	Property<SliderFlags, Dirty::Paint> flags{0};
	std::function<void(const T&)> onChange;

	Size hint(const Size&) const { return Size{size.get().w, size.get().h}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!value) return;
		const Vec2 sz{r.w > 0.0f ? r.w : size.get().w, r.h > 0.0f ? r.h : size.get().h};
		const char* fmt = hideValue ? "" : (format.empty() ? nullptr : format.c_str());
		const T previous = onChange ? *value : T{};
		const bool changed = backend::VSliderScalar(name, sz, detail::scalarDataType<T>(), value,
			&mn.get(), &mx.get(), fmt, flags);
		if (changed && onChange && detail::scalarValueChanged(previous, *value)) onChange(*value);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct SliderAngle;

template<FixedString Id, class R, class... Bases>
struct SliderAngle<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) {
		link(name, valueRad, degMin, degMax, format, hideValue, flags);
	}
	Property<std::string, Dirty::Paint> name;
	Property<float*, Dirty::Paint> valueRad{nullptr};
	Property<float, Dirty::Paint> degMin{-360.0f};
	Property<float, Dirty::Paint> degMax{360.0f};
	Property<std::string, Dirty::Paint> format;
	Property<bool, Dirty::Paint> hideValue{false};   // true = 不显示数值文本（format 传空串）
	Property<SliderFlags, Dirty::Paint> flags{0};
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
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

// 兼容既有名称，同时提供与标量控件对应的完整向量/范围别名。
template<FixedString Id, class R = void> using InputInt = InputScalar<Id, std::int32_t, 1, R>;
template<FixedString Id, class R = void> using InputFloat = InputScalar<Id, float, 1, R>;
template<FixedString Id, class R = void> using InputDouble = InputScalar<Id, double, 1, R>;
template<FixedString Id, class R = void> using InputInt2 = InputScalar<Id, std::int32_t, 2, R>;
template<FixedString Id, class R = void> using InputInt3 = InputScalar<Id, std::int32_t, 3, R>;
template<FixedString Id, class R = void> using InputInt4 = InputScalar<Id, std::int32_t, 4, R>;
template<FixedString Id, class R = void> using InputFloat2 = InputScalar<Id, float, 2, R>;
template<FixedString Id, class R = void> using InputFloat3 = InputScalar<Id, float, 3, R>;
template<FixedString Id, class R = void> using InputFloat4 = InputScalar<Id, float, 4, R>;

template<FixedString Id, class R = void> using SliderF = SliderScalar<Id, float, 1, R>;
template<FixedString Id, class R = void> using SliderInt = SliderScalar<Id, std::int32_t, 1, R>;
template<FixedString Id, class R = void> using SliderFloat = SliderScalar<Id, float, 1, R>;
template<FixedString Id, class R = void> using SliderFloat2 = SliderScalar<Id, float, 2, R>;
template<FixedString Id, class R = void> using SliderFloat3 = SliderScalar<Id, float, 3, R>;
template<FixedString Id, class R = void> using SliderFloat4 = SliderScalar<Id, float, 4, R>;
template<FixedString Id, class R = void> using SliderInt2 = SliderScalar<Id, std::int32_t, 2, R>;
template<FixedString Id, class R = void> using SliderInt3 = SliderScalar<Id, std::int32_t, 3, R>;
template<FixedString Id, class R = void> using SliderInt4 = SliderScalar<Id, std::int32_t, 4, R>;

template<FixedString Id, class R = void> using DragF = DragScalar<Id, float, 1, R>;
template<FixedString Id, class R = void> using DragI = DragScalar<Id, std::int32_t, 1, R>;
template<FixedString Id, class R = void> using DragFloat = DragScalar<Id, float, 1, R>;
template<FixedString Id, class R = void> using DragInt = DragScalar<Id, std::int32_t, 1, R>;
template<FixedString Id, class R = void> using DragFloat2 = DragScalar<Id, float, 2, R>;
template<FixedString Id, class R = void> using DragFloat3 = DragScalar<Id, float, 3, R>;
template<FixedString Id, class R = void> using DragFloat4 = DragScalar<Id, float, 4, R>;
template<FixedString Id, class R = void> using DragInt2 = DragScalar<Id, std::int32_t, 2, R>;
template<FixedString Id, class R = void> using DragInt3 = DragScalar<Id, std::int32_t, 3, R>;
template<FixedString Id, class R = void> using DragInt4 = DragScalar<Id, std::int32_t, 4, R>;
template<FixedString Id, class R = void> using DragFloatRange2 = DragRange<Id, float, R>;
template<FixedString Id, class R = void> using DragIntRange2 = DragRange<Id, std::int32_t, R>;
template<FixedString Id, class R = void> using VSliderFloat = VSliderScalar<Id, float, R>;
template<FixedString Id, class R = void> using VSliderInt = VSliderScalar<Id, std::int32_t, R>;

// ============ 下拉 / 单选 / 列表 ============

enum class ComboWidth { Current, Longest };

namespace detail {
inline float comboLabelWidth(std::string_view label) {
	const float w = cachedTextSize(label, true).x;
	return w > 0 ? w + backend::Style().itemInnerSpacing.x : 0.f;
}

inline float comboRequiredWidth(std::string_view label, float textWidth) {
	// 与原生 WidthFitPreview 相同。箭头占一帧高度，描边画在框内，框宽按整像素提交。
	return std::ceil(textWidth + backend::GetFrameHeight() + 2 * backend::Style().framePadding.x)
		+ comboLabelWidth(label);
}

inline void prepareCombo(float width, std::string_view label, std::string_view preview) {
	if (width <= 0.f) return; // 流式调用沿用后端宽度
	backend::SetNextItemWidth(std::max(1.f, width - comboLabelWidth(label)));
	if (!trace || trace->current == noLayoutNode) return;
	auto& record = trace->frame.records[trace->current];
	const float required = comboRequiredWidth(label, cachedTextSize(preview, true).x);
	record.previewFits = width >= required;
	record.measured = Size{required, backend::GetFrameHeight()};
}
} // namespace detail

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct Combo;

template<FixedString Id, class R, class... Bases>
struct Combo<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto layoutRole = LayoutRole::Field;
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(name, current, index, items, count, popupMaxHeightInItems); }
	Property<std::string, Dirty::Paint> name;
	Property<int*, Dirty::Paint> current{nullptr};
	Property<const char* const*, Dirty::Paint> items{nullptr};
	Property<int, Dirty::Paint> count{0};
	Property<int, Dirty::Paint> popupMaxHeightInItems{-1};

	Property<int, Dirty::Paint> index{0};
	std::function<void(int)> onChange;

	// 有外部数据时只读写借用值。局部索引不保存指向自身的指针。
	int selection() const { return current ? *current : index.get(); }
	std::string_view preview() const {
		const int i = selection();
		if (!items || i < 0 || i >= count || !items[i]) return {};
		return items[i];
	}
	float requiredWidth(std::string_view text) const {
		detail::StyleScope style(styleOf(*this));
		return detail::comboRequiredWidth(name, detail::cachedTextSize(text, true).x);
	}
	float requiredWidth(ComboWidth mode = ComboWidth::Current) const {
		if (mode == ComboWidth::Current) return requiredWidth(preview());
		detail::StyleScope style(styleOf(*this));
		float widest{};
		if (items) {
			for (int i = 0; i < count; ++i)
				if (items[i]) widest = std::max(widest, detail::cachedTextSize(items[i], true).x);
		}
		return detail::comboRequiredWidth(name, widest);
	}
	Size hint(const Size& avail) const { return Size{avail.w > 0.0f ? avail.w : 220.0f, detail::frameH()}; }
	Policy policy() const { return Policy{}; }
	void draw(const Rect& r) {
		if (!items) return;
		detail::prepareCombo(r.w, name, preview());
		const int previous = selection();
		int next = previous;
		if (!backend::Combo(name, &next, items, count, popupMaxHeightInItems) || next == previous) return;
		if (current) *current = next;
		else index = next;
		if (onChange) onChange(next);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct RadioButton;

template<FixedString Id, class R, class... Bases>
struct RadioButton<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(name, active); }
	Property<std::string, Dirty::Measure> name;
	Property<bool*, Dirty::Paint> active{nullptr};

	Size hint(const Size&) const {
		const float w = backend::CalcTextSize(name).x
			+ backend::GetFrameHeight() + backend::Style().itemInnerSpacing.x;
		return Size{w, detail::frameH()};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (active) backend::RadioButtonPtr(name, active);
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct RadioGroup;

template<FixedString Id, class R, class... Bases>
struct RadioGroup<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(items, count, current); }
	Property<const char* const*, Dirty::Measure> items{nullptr};
	Property<int, Dirty::Measure> count{0};
	Property<int*, Dirty::Paint> current{nullptr};

	Size hint(const Size&) const {
		const float h = static_cast<float>(count) * detail::frameH()
			+ (count > 1 ? static_cast<float>(count - 1) * backend::Style().itemSpacing.y : 0.0f);
		return Size{160.0f, h};
	}
	Policy policy() const { return Policy{}; }
	void draw(const Rect&) {
		if (!items || !current) return;
		for (int i = 0; i < count; ++i) {
			backend::PushID(i);
			if (backend::RadioButton(items[i], i == *current)) *current = i;
			backend::PopID();
		}
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
	ChromeSlot chromeSlot{}; // 内嵌状态槽：状态随控件对象生命周期（方案 A）
};

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct ListBox;

template<FixedString Id, class R, class... Bases>
struct ListBox<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;
	void bindProperties(detail::PropertyLink link) { link(name, items, count, current, heightInItems); }
	Property<std::string, Dirty::Paint> name;
	Property<const char* const*, Dirty::Measure> items{nullptr};
	Property<int, Dirty::Measure> count{0};
	Property<int*, Dirty::Paint> current{nullptr};
	Property<int, Dirty::Measure> heightInItems{-1};

	Size hint(const Size&) const {
		// 与原生 ListBox / BeginListBox 的实际尺寸一致（见引擎 widgets 源码）：
		// 缺省行数 = min(count, 7)；行高用「行数 + 0.25」保留滚动边界；纵向内边距是 FramePadding.y
		const int rows = heightInItems < 0 ? std::min(count.get(), 7) : heightInItems.get();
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
	auto weak() { return chromeSlot.chrome.weak(*this); }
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

template<FixedString Id, class R = void, class = detail::ResourceBases<R>>
struct SearchCombo;

template<FixedString Id, class R, class... Bases>
struct SearchCombo<Id, R, std::tuple<Bases...>> : Bases... {
	static constexpr auto id = Id;

	void bindProperties(detail::PropertyLink link) { link(name, items, selected, index, placeholder, query); }
	Property<std::string, Dirty::Paint> name;
	Property<std::vector<std::string>, Dirty::Paint> items;
	Property<int*, Dirty::Paint> selected{nullptr};   // 选中索引（可空）
	Property<int, Dirty::Paint> index{-1};
	Property<std::string, Dirty::Paint> placeholder{"搜索..."};
	std::function<void(int)> onChange;
	Property<std::array<char, 128>, Dirty::Paint, SearchCombo> query;

	std::string_view label() const { return name.empty() ? id.data : name.c_str(); }
	int selection() const { return selected ? *selected : index.get(); }
	std::string_view preview() const {
		const int i = selection();
		if (i >= 0 && static_cast<std::size_t>(i) < items.size())
			return items[static_cast<std::size_t>(i)];
		return placeholder;
	}
	float requiredWidth(std::string_view text) const {
		detail::StyleScope style(styleOf(*this));
		return detail::comboRequiredWidth(label(), detail::cachedTextSize(text, true).x);
	}
	float requiredWidth(ComboWidth mode = ComboWidth::Current) const {
		if (mode == ComboWidth::Current) return requiredWidth(preview());
		detail::StyleScope style(styleOf(*this));
		float widest = items.empty() ? detail::cachedTextSize(placeholder, true).x : 0.f;
		for (const auto& item : items)
			widest = std::max(widest, detail::cachedTextSize(item, true).x);
		return detail::comboRequiredWidth(label(), widest);
	}
	Size hint(const Size& avail) const {
		return Size{avail.w > 0.0f ? avail.w : 220.0f, backend::GetFrameHeight()};
	}
	Policy policy() const { return Policy{}; }

	void draw(const Rect& r) {
		const auto text = preview();
		detail::prepareCombo(r.w, label(), text);
		if (backend::BeginCombo(label(), text)) {
			if (backend::InputTextWithHint("##filter", placeholder, query.edit().data(), query.size(), 0, nullptr, nullptr)) query.changed();
			backend::Separator();
			const std::vector<int> shown = detail::filterItems(items.get(), query.data());
			if (shown.empty()) backend::TextDisabled("（无匹配）");
			for (int idx : shown) {
				const bool cur = selection() == idx;
				if (backend::Selectable(items[static_cast<std::size_t>(idx)], cur)) {
					if (selected) *selected = idx;
					else index = idx;
					if (onChange) onChange(idx);
				}
				if (cur) backend::SetItemDefaultFocus();
			}
			backend::EndCombo();
		}
	}
	auto weak() { return chromeSlot.chrome.weak(*this); }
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
