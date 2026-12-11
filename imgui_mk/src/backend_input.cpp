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

bool InputScalar(std::string_view label, ScalarDataType dataType, void* data,
	const void* step, const void* stepFast, const char* format, InputTextFlags flags) {
	std::string l(label);
	return ImGui::InputScalar(l.c_str(), toImGuiDataType(dataType), data, step, stepFast, format,
		toImGuiInputTextFlags(flags));
}
bool InputScalarN(std::string_view label, ScalarDataType dataType, void* data, int components,
	const void* step, const void* stepFast, const char* format, InputTextFlags flags) {
	std::string l(label);
	return ImGui::InputScalarN(l.c_str(), toImGuiDataType(dataType), data, components, step, stepFast, format,
		toImGuiInputTextFlags(flags));
}
bool SliderScalar(std::string_view label, ScalarDataType dataType, void* data, const void* min, const void* max,
	const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::SliderScalar(l.c_str(), toImGuiDataType(dataType), data, min, max, format,
		toImGuiSliderFlags(flags));
}
bool SliderScalarN(std::string_view label, ScalarDataType dataType, void* data, int components,
	const void* min, const void* max, const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::SliderScalarN(l.c_str(), toImGuiDataType(dataType), data, components, min, max, format,
		toImGuiSliderFlags(flags));
}
bool VSliderScalar(std::string_view label, Vec2 size, ScalarDataType dataType, void* data,
	const void* min, const void* max, const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::VSliderScalar(l.c_str(), toIm(size), toImGuiDataType(dataType), data, min, max, format,
		toImGuiSliderFlags(flags));
}
bool SliderAngle(std::string_view label, float* valueRad, float degMin, float degMax,
	const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::SliderAngle(l.c_str(), valueRad, degMin, degMax, format, toImGuiSliderFlags(flags));
}
bool DragScalar(std::string_view label, ScalarDataType dataType, void* data, float speed,
	const void* min, const void* max, const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::DragScalar(l.c_str(), toImGuiDataType(dataType), data, speed, min, max, format,
		toImGuiSliderFlags(flags));
}
bool DragScalarN(std::string_view label, ScalarDataType dataType, void* data, int components, float speed,
	const void* min, const void* max, const char* format, SliderFlags flags) {
	std::string l(label);
	return ImGui::DragScalarN(l.c_str(), toImGuiDataType(dataType), data, components, speed, min, max, format,
		toImGuiSliderFlags(flags));
}
bool DragFloatRange2(std::string_view label, float* currentMin, float* currentMax, float speed,
	float min, float max, const char* format, const char* formatMax, SliderFlags flags) {
	std::string l(label);
	return ImGui::DragFloatRange2(l.c_str(), currentMin, currentMax, speed, min, max, format, formatMax,
		toImGuiSliderFlags(flags));
}
bool DragIntRange2(std::string_view label, int* currentMin, int* currentMax, float speed,
	int min, int max, const char* format, const char* formatMax, SliderFlags flags) {
	std::string l(label);
	return ImGui::DragIntRange2(l.c_str(), currentMin, currentMax, speed, min, max, format, formatMax,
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
