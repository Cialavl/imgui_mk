module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :backend;

namespace Mk::wg2::backend {

namespace {
ImGuiInputTextFlags toImGuiInputTextFlags(InputTextFlags flags) {
	int out = 0;
	if (flags & inputtextflags::AllowTabInput) out |= ImGuiInputTextFlags_AllowTabInput;
	if (flags & inputtextflags::CallbackCharFilter) out |= ImGuiInputTextFlags_CallbackCharFilter;
	if (flags & inputtextflags::CallbackResize) out |= ImGuiInputTextFlags_CallbackResize;
	if (flags & inputtextflags::CharsDecimal) out |= ImGuiInputTextFlags_CharsDecimal;
	if (flags & inputtextflags::CharsHexadecimal) out |= ImGuiInputTextFlags_CharsHexadecimal;
	if (flags & inputtextflags::CharsNoBlank) out |= ImGuiInputTextFlags_CharsNoBlank;
	return static_cast<ImGuiInputTextFlags>(out);
}

ImGuiSliderFlags toImGuiSliderFlags(SliderFlags flags) {
	int out = 0;
	if (flags & sliderflags::AlwaysClamp) out |= ImGuiSliderFlags_AlwaysClamp;
	if (flags & sliderflags::Logarithmic) out |= ImGuiSliderFlags_Logarithmic;
	return static_cast<ImGuiSliderFlags>(out);
}

ImGuiDataType toImGuiDataType(ScalarDataType type) {
	switch (type) {
	case ScalarDataType::S8: return ImGuiDataType_S8;
	case ScalarDataType::U8: return ImGuiDataType_U8;
	case ScalarDataType::S16: return ImGuiDataType_S16;
	case ScalarDataType::U16: return ImGuiDataType_U16;
	case ScalarDataType::S32: return ImGuiDataType_S32;
	case ScalarDataType::U32: return ImGuiDataType_U32;
	case ScalarDataType::S64: return ImGuiDataType_S64;
	case ScalarDataType::U64: return ImGuiDataType_U64;
	case ScalarDataType::Float: return ImGuiDataType_Float;
	case ScalarDataType::Double:
	default: return ImGuiDataType_Double;
	}
}

ImVec2 toIm(Vec2 v) { return ImVec2(v.x, v.y); }

struct CallbackBridge {
	TextEditCallback callback = nullptr;
	void* userData = nullptr;
};

int textCallbackTrampoline(ImGuiInputTextCallbackData* data) {
	auto* bridge = static_cast<CallbackBridge*>(data->UserData);
	if (!bridge || !bridge->callback) return 0;
	TextEditData view(data);
	return bridge->callback(&view, bridge->userData);
}
} // namespace

// ============ 输入框 ============

bool InputText(std::string_view label, char* buf, std::size_t bufSize, InputTextFlags flags,
	TextEditCallback callback, void* userData) {
	std::string l(label);
	CallbackBridge bridge{callback, userData};
	return ImGui::InputText(l.c_str(), buf, bufSize, toImGuiInputTextFlags(flags),
		callback ? &textCallbackTrampoline : nullptr, &bridge);
}
bool InputTextWithHint(std::string_view label, std::string_view hint, char* buf, std::size_t bufSize,
	InputTextFlags flags, TextEditCallback callback, void* userData) {
	std::string l(label);
	std::string h(hint);
	CallbackBridge bridge{callback, userData};
	return ImGui::InputTextWithHint(l.c_str(), h.c_str(), buf, bufSize, toImGuiInputTextFlags(flags),
		callback ? &textCallbackTrampoline : nullptr, &bridge);
}
bool InputTextMultiline(std::string_view label, char* buf, std::size_t bufSize, Vec2 size,
	InputTextFlags flags, TextEditCallback callback, void* userData) {
	std::string l(label);
	CallbackBridge bridge{callback, userData};
	return ImGui::InputTextMultiline(l.c_str(), buf, bufSize, toIm(size), toImGuiInputTextFlags(flags),
		callback ? &textCallbackTrampoline : nullptr, &bridge);
}

// ============ 标量 / 滑块 / 拖拽 ============

const char* NumericFormat(ScalarDataType type, const char* format) {
	if (!format) return nullptr;
	// ImGui 把调用方格式传给 printf 系列。拒绝额外参数、动态宽度和不匹配的类型。
	std::string_view rest(format);
	bool converted = false;
	auto consume = [&](char c) {
		if (!rest.starts_with(c)) return false;
		rest.remove_prefix(1);
		return true;
	};
	auto digits = [&] {
		unsigned n = 0;
		while (!rest.empty() && rest.front() >= '0' && rest.front() <= '9') {
			n = n * 10 + (rest.front() - '0');
			if (n > 512) return false;
			rest.remove_prefix(1);
		}
		return true;
	};
	while (!rest.empty()) {
		auto pos = rest.find('%');
		if (pos == rest.npos) break;
		rest.remove_prefix(pos + 1);
		if (consume('%')) continue;
		if (converted) return nullptr;
		converted = true;
		while (!rest.empty() && std::string_view("-+ #0").contains(rest.front())) rest.remove_prefix(1);
		if (!digits() || (consume('.') && !digits())) return nullptr;
		const bool floating = type == ScalarDataType::Float || type == ScalarDataType::Double;
		if (floating) {
			consume('l');
		} else if (type == ScalarDataType::S64 || type == ScalarDataType::U64) {
			if (rest.starts_with("ll")) rest.remove_prefix(2);
			else if (rest.starts_with("I64")) rest.remove_prefix(3);
			else return nullptr;
		} else if (consume('h')) consume('h');
		const std::string_view conversions = floating ? "aAeEfFgG" : "diuoxX";
		if (rest.empty() || !conversions.contains(rest.front())) return nullptr;
		rest.remove_prefix(1);
	}
	return format;
}

bool InputScalar(std::string_view label, ScalarDataType dataType, void* data,
	const void* step, const void* stepFast, const char* format, InputTextFlags flags) {
	std::string l(label);
	return ImGui::InputScalar(l.c_str(), toImGuiDataType(dataType), data, step, stepFast, NumericFormat(dataType, format),
		toImGuiInputTextFlags(flags));
}
bool InputScalarN(std::string_view label, ScalarDataType dataType, void* data, int components,
	const void* step, const void* stepFast, const char* format, InputTextFlags flags) {
	std::string l(label);
	return ImGui::InputScalarN(l.c_str(), toImGuiDataType(dataType), data, components, step, stepFast, NumericFormat(dataType, format),
		toImGuiInputTextFlags(flags));
}
bool SliderScalar(std::string_view label, ScalarDataType dataType, void* data, const void* min, const void* max,
	const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::SliderScalar(l.c_str(), toImGuiDataType(dataType), data, min, max, NumericFormat(dataType, format),
		toImGuiSliderFlags(flags));
}
bool SliderScalarN(std::string_view label, ScalarDataType dataType, void* data, int components,
	const void* min, const void* max, const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::SliderScalarN(l.c_str(), toImGuiDataType(dataType), data, components, min, max, NumericFormat(dataType, format),
		toImGuiSliderFlags(flags));
}
bool VSliderScalar(std::string_view label, Vec2 size, ScalarDataType dataType, void* data,
	const void* min, const void* max, const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::VSliderScalar(l.c_str(), toIm(size), toImGuiDataType(dataType), data, min, max, NumericFormat(dataType, format),
		toImGuiSliderFlags(flags));
}
bool SliderAngle(std::string_view label, float* valueRad, float degMin, float degMax,
	const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::SliderAngle(l.c_str(), valueRad, degMin, degMax, NumericFormat(ScalarDataType::Float, format), toImGuiSliderFlags(flags));
}
bool DragScalar(std::string_view label, ScalarDataType dataType, void* data, float speed,
	const void* min, const void* max, const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::DragScalar(l.c_str(), toImGuiDataType(dataType), data, speed, min, max, NumericFormat(dataType, format),
		toImGuiSliderFlags(flags));
}
bool DragScalarN(std::string_view label, ScalarDataType dataType, void* data, int components, float speed,
	const void* min, const void* max, const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::DragScalarN(l.c_str(), toImGuiDataType(dataType), data, components, speed, min, max, NumericFormat(dataType, format),
		toImGuiSliderFlags(flags));
}
bool DragFloatRange2(std::string_view label, float* currentMin, float* currentMax, float speed,
	float min, float max, const char* format, const char* formatMax, SliderFlags flags) {
	std::string l(label);
	return ImGui::DragFloatRange2(l.c_str(), currentMin, currentMax, speed, min, max,
		NumericFormat(ScalarDataType::Float, format), NumericFormat(ScalarDataType::Float, formatMax),
		toImGuiSliderFlags(flags));
}
bool DragIntRange2(std::string_view label, int* currentMin, int* currentMax, float speed,
	int min, int max, const char* format, const char* formatMax, SliderFlags flags) {
	std::string l(label);
	return ImGui::DragIntRange2(l.c_str(), currentMin, currentMax, speed, min, max,
		NumericFormat(ScalarDataType::S32, format), NumericFormat(ScalarDataType::S32, formatMax),
		toImGuiSliderFlags(flags));
}

} // namespace Mk::wg2::backend

namespace Mk::wg2 {

// ============ 文本编辑上下文（TextEditData 方法实现） ============

bool TextEditData::isResizeEvent() const {
	auto* data = static_cast<ImGuiInputTextCallbackData*>(native_);
	return data && (data->EventFlag & ImGuiInputTextFlags_CallbackResize) != 0;
}
int TextEditData::bufferLength() const {
	auto* data = static_cast<ImGuiInputTextCallbackData*>(native_);
	return data ? data->BufTextLen : 0;
}
char* TextEditData::buffer() {
	auto* data = static_cast<ImGuiInputTextCallbackData*>(native_);
	return data ? data->Buf : nullptr;
}
int TextEditData::cursorPos() const {
	auto* data = static_cast<ImGuiInputTextCallbackData*>(native_);
	return data ? data->CursorPos : 0;
}
void TextEditData::setCursorPos(int pos) {
	if (auto* data = static_cast<ImGuiInputTextCallbackData*>(native_)) data->CursorPos = pos;
}
int TextEditData::selectionStart() const {
	auto* data = static_cast<ImGuiInputTextCallbackData*>(native_);
	return data ? data->SelectionStart : 0;
}
int TextEditData::selectionEnd() const {
	auto* data = static_cast<ImGuiInputTextCallbackData*>(native_);
	return data ? data->SelectionEnd : 0;
}
void TextEditData::deleteChars(int pos, int bytes) {
	if (auto* data = static_cast<ImGuiInputTextCallbackData*>(native_)) data->DeleteChars(pos, bytes);
}
void TextEditData::insertChars(int pos, std::string_view text) {
	if (auto* data = static_cast<ImGuiInputTextCallbackData*>(native_)) {
		std::string copy(text);
		data->InsertChars(pos, copy.c_str());
	}
}

} // namespace Mk::wg2
