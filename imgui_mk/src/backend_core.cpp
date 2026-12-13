module;
#include <imgui.h>

module mkui;

import std;
import :types;
import :backend;

namespace Mk::wg2::backend {

namespace {
ImGuiMouseCursor toImGuiCursor(Cursor c) {
	switch (c) {
	case Cursor::TextInput: return ImGuiMouseCursor_TextInput;
	case Cursor::Hand: return ImGuiMouseCursor_Hand;
	case Cursor::ResizeEW: return ImGuiMouseCursor_ResizeEW;
	case Cursor::ResizeNS: return ImGuiMouseCursor_ResizeNS;
	case Cursor::ResizeAll: return ImGuiMouseCursor_ResizeAll;
	case Cursor::NotAllowed: return ImGuiMouseCursor_NotAllowed;
	case Cursor::Arrow:
	default: return ImGuiMouseCursor_Arrow;
	}
}

ImGuiKey toImGuiKey(Key key) {
	switch (key) {
	case Key::A: return ImGuiKey_A; case Key::B: return ImGuiKey_B; case Key::C: return ImGuiKey_C;
	case Key::D: return ImGuiKey_D; case Key::E: return ImGuiKey_E; case Key::F: return ImGuiKey_F;
	case Key::G: return ImGuiKey_G; case Key::H: return ImGuiKey_H; case Key::I: return ImGuiKey_I;
	case Key::J: return ImGuiKey_J; case Key::K: return ImGuiKey_K; case Key::L: return ImGuiKey_L;
	case Key::M: return ImGuiKey_M; case Key::N: return ImGuiKey_N; case Key::O: return ImGuiKey_O;
	case Key::P: return ImGuiKey_P; case Key::Q: return ImGuiKey_Q; case Key::R: return ImGuiKey_R;
	case Key::S: return ImGuiKey_S; case Key::T: return ImGuiKey_T; case Key::U: return ImGuiKey_U;
	case Key::V: return ImGuiKey_V; case Key::W: return ImGuiKey_W; case Key::X: return ImGuiKey_X;
	case Key::Y: return ImGuiKey_Y; case Key::Z: return ImGuiKey_Z;
	case Key::Digit0: return ImGuiKey_0; case Key::Digit1: return ImGuiKey_1; case Key::Digit2: return ImGuiKey_2;
	case Key::Digit3: return ImGuiKey_3; case Key::Digit4: return ImGuiKey_4; case Key::Digit5: return ImGuiKey_5;
	case Key::Digit6: return ImGuiKey_6; case Key::Digit7: return ImGuiKey_7; case Key::Digit8: return ImGuiKey_8;
	case Key::Digit9: return ImGuiKey_9;
	case Key::Enter: return ImGuiKey_Enter;
	case Key::Escape: return ImGuiKey_Escape;
	case Key::Space: return ImGuiKey_Space;
	case Key::Tab: return ImGuiKey_Tab;
	case Key::Backspace: return ImGuiKey_Backspace;
	case Key::Delete: return ImGuiKey_Delete;
	case Key::Insert: return ImGuiKey_Insert;
	case Key::Home: return ImGuiKey_Home;
	case Key::End: return ImGuiKey_End;
	case Key::PageUp: return ImGuiKey_PageUp;
	case Key::PageDown: return ImGuiKey_PageDown;
	case Key::Left: return ImGuiKey_LeftArrow;
	case Key::Right: return ImGuiKey_RightArrow;
	case Key::Up: return ImGuiKey_UpArrow;
	case Key::Down: return ImGuiKey_DownArrow;
	case Key::F1: return ImGuiKey_F1; case Key::F2: return ImGuiKey_F2; case Key::F3: return ImGuiKey_F3;
	case Key::F4: return ImGuiKey_F4; case Key::F5: return ImGuiKey_F5; case Key::F6: return ImGuiKey_F6;
	case Key::F7: return ImGuiKey_F7; case Key::F8: return ImGuiKey_F8; case Key::F9: return ImGuiKey_F9;
	case Key::F10: return ImGuiKey_F10; case Key::F11: return ImGuiKey_F11; case Key::F12: return ImGuiKey_F12;
	case Key::Unknown:
	default: return ImGuiKey_None;
	}
}

ImGuiMouseButton toImGuiMouseButton(MouseButton b) {
	switch (b) {
	case MouseButton::Right: return ImGuiMouseButton_Right;
	case MouseButton::Middle: return ImGuiMouseButton_Middle;
	case MouseButton::Extra1: return 3;
	case MouseButton::Extra2: return 4;
	case MouseButton::Left:
	default: return ImGuiMouseButton_Left;
	}
}

ImGuiCond toImGuiCond(Cond c) {
	return c == Cond::Appearing ? ImGuiCond_Appearing : ImGuiCond_Always;
}

ImVec2 toIm(Vec2 v) { return ImVec2(v.x, v.y); }
Vec2 fromIm(ImVec2 v) { return Vec2{v.x, v.y}; }
} // namespace

NativeContextHandle GetCurrentContext() { return ImGui::GetCurrentContext(); }
void SetCurrentContext(NativeContextHandle ctx) { ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx)); }
bool HasCurrentContext() { return ImGui::GetCurrentContext() != nullptr; }

void NewFrame() { ImGui::NewFrame(); }
void Render() { ImGui::Render(); }
NativeContextHandle CreateContext() { return ImGui::CreateContext(); }
void DestroyContext(NativeContextHandle ctx) { ImGui::DestroyContext(static_cast<ImGuiContext*>(ctx)); }

double GetTime() { return ImGui::GetTime(); }
unsigned int GetFrameCount() { return ImGui::GetFrameCount(); }

IoSnapshot IO() {
	ImGuiIO& io = ImGui::GetIO();
	IoSnapshot s;
	s.displaySize = fromIm(io.DisplaySize);
	s.mousePos = fromIm(io.MousePos);
	s.mouseDelta = fromIm(io.MouseDelta);
	s.deltaTime = io.DeltaTime;
	s.framerate = io.Framerate;
	s.mouseWheel = io.MouseWheel;
	s.keyCtrl = io.KeyCtrl;
	s.keyShift = io.KeyShift;
	s.keyAlt = io.KeyAlt;
	s.wantCaptureMouse = io.WantCaptureMouse;
	return s;
}

StyleSnapshot Style() {
	ImGuiStyle& st = ImGui::GetStyle();
	StyleSnapshot s;
	s.itemSpacing = fromIm(st.ItemSpacing);
	s.cellPadding = fromIm(st.CellPadding);
	s.windowPadding = fromIm(st.WindowPadding);
	s.framePadding = fromIm(st.FramePadding);
	s.itemInnerSpacing = fromIm(st.ItemInnerSpacing);
	s.alpha = st.Alpha;
	s.frameRounding = st.FrameRounding;
	s.childRounding = st.ChildRounding;
	s.scrollbarSize = st.ScrollbarSize;
	s.grabMinSize = st.GrabMinSize;
	return s;
}

float GetFontSize() { return ImGui::GetFontSize(); }
FontHandle GetFont() { return FontHandle{static_cast<void*>(ImGui::GetFont())}; }
FontHandle DefaultFont() { return FontHandle{static_cast<void*>(ImGui::GetIO().FontDefault)}; }
float GetTextLineHeight() { return ImGui::GetTextLineHeight(); }
float GetTextLineHeightWithSpacing() { return ImGui::GetTextLineHeightWithSpacing(); }
float GetFrameHeight() { return ImGui::GetFrameHeight(); }
float GetTreeNodeToLabelSpacing() { return ImGui::GetTreeNodeToLabelSpacing(); }
Vec2 CalcTextSize(std::string_view text, float wrapWidth) {
	if (text.empty()) text = "";
	return fromIm(ImGui::CalcTextSize(text.data(), text.data() + text.size(), true, wrapWidth));
}
Vec2 CalcTextSizeAt(float size, std::string_view text) {
	if (text.empty()) return Vec2{};
	const ImVec2 v = ImGui::GetFont()->CalcTextSizeA(size, std::numeric_limits<float>::max(), 0.0f,
		text.data(), text.data() + text.size());
	return fromIm(v);
}

Vec2 GetMousePos() { return fromIm(ImGui::GetMousePos()); }
bool IsKeyPressed(Key key, bool repeat) { return ImGui::IsKeyPressed(toImGuiKey(key), repeat); }
int KeyNativeCode(Key key) { return static_cast<int>(toImGuiKey(key)); }
int ModifierNativeCode(Modifier modifier) {
	switch (modifier) {
	case Modifier::Shift: return static_cast<int>(ImGuiMod_Shift);
	case Modifier::Alt: return static_cast<int>(ImGuiMod_Alt);
	case Modifier::Super: return static_cast<int>(ImGuiMod_Super);
	case Modifier::Ctrl:
	default: return static_cast<int>(ImGuiMod_Ctrl);
	}
}
bool IsMouseDown(MouseButton button) { return ImGui::IsMouseDown(toImGuiMouseButton(button)); }
bool IsMouseClicked(MouseButton button) { return ImGui::IsMouseClicked(toImGuiMouseButton(button)); }
bool IsMouseDoubleClicked(MouseButton button) { return ImGui::IsMouseDoubleClicked(toImGuiMouseButton(button)); }
bool IsMouseHoveringRect(Vec2 rectMin, Vec2 rectMax) {
	return ImGui::IsMouseHoveringRect(toIm(rectMin), toIm(rectMax));
}
bool IsAnyItemHovered() { return ImGui::IsAnyItemHovered(); }
void SetMouseCursor(Cursor cursor) { ImGui::SetMouseCursor(toImGuiCursor(cursor)); }

void SetClipboardText(std::string_view text) { ImGui::SetClipboardText(std::string(text).c_str()); }
std::string GetClipboardText() {
	const char* text = ImGui::GetClipboardText();
	return text ? std::string(text) : std::string();
}

Vec2 GetCursorPos() { return fromIm(ImGui::GetCursorPos()); }
void SetCursorPos(Vec2 pos) { ImGui::SetCursorPos(toIm(pos)); }
void SetCursorPosX(float x) { ImGui::SetCursorPosX(x); }
void SetCursorPosY(float y) { ImGui::SetCursorPosY(y); }
Vec2 GetCursorScreenPos() { return fromIm(ImGui::GetCursorScreenPos()); }
void SetCursorScreenPos(Vec2 pos) { ImGui::SetCursorScreenPos(toIm(pos)); }
Vec2 GetContentRegionAvail() { return fromIm(ImGui::GetContentRegionAvail()); }
Vec2 GetWindowContentRegionMin() { return fromIm(ImGui::GetWindowContentRegionMin()); }
Vec2 GetWindowContentRegionMax() { return fromIm(ImGui::GetWindowContentRegionMax()); }
float GetWindowHeight() { return ImGui::GetWindowHeight(); }
Vec2 GetWindowPos() { return fromIm(ImGui::GetWindowPos()); }
Vec2 MainViewportPos() { return fromIm(ImGui::GetMainViewport()->Pos); }
Vec2 MainViewportSize() { return fromIm(ImGui::GetMainViewport()->Size); }
bool IsWindowAppearing() { return ImGui::IsWindowAppearing(); }
bool IsWindowHovered(HoveredFlags flags) {
	return ImGui::IsWindowHovered((flags & hoveredflags::ChildWindows) ? ImGuiHoveredFlags_ChildWindows
	                                                                    : ImGuiHoveredFlags_None);
}
float GetScrollY() { return ImGui::GetScrollY(); }
float GetScrollMaxY() { return ImGui::GetScrollMaxY(); }
void SetScrollY(float y) { ImGui::SetScrollY(y); }
void SetScrollHereY(float centerRatio) { ImGui::SetScrollHereY(centerRatio); }

void SetNextWindowSize(Vec2 size, Cond cond) { ImGui::SetNextWindowSize(toIm(size), toImGuiCond(cond)); }
void SetNextWindowPos(Vec2 pos, Cond cond) { ImGui::SetNextWindowPos(toIm(pos), toImGuiCond(cond)); }
void SetWindowSize(Vec2 size) { ImGui::SetWindowSize(toIm(size)); }
void SetWindowPos(Vec2 pos) { ImGui::SetWindowPos(toIm(pos)); }

void PushID(std::string_view id) {
	if (id.empty()) id = "";
	ImGui::PushID(id.data(), id.data() + id.size());
}
void PushID(const void* ptr) { ImGui::PushID(ptr); }
void PushID(int intId) { ImGui::PushID(intId); }
void PopID() { ImGui::PopID(); }
std::uint64_t GetID(std::string_view id) {
	if (id.empty()) id = "";
	return static_cast<std::uint64_t>(ImGui::GetID(id.data(), id.data() + id.size()));
}
std::uint64_t GetItemID() { return static_cast<std::uint64_t>(ImGui::GetItemID()); }

ItemSnapshot ItemStateSnapshot() {
	ItemSnapshot s;
	s.hovered = ImGui::IsItemHovered();
	s.active = ImGui::IsItemActive();
	s.edited = ImGui::IsItemEdited();
	s.activated = ImGui::IsItemActivated();
	s.deactivated = ImGui::IsItemDeactivated();
	s.deactivatedAfterEdit = ImGui::IsItemDeactivatedAfterEdit();
	s.visible = ImGui::IsItemVisible();
	s.toggledOpen = ImGui::IsItemToggledOpen();
	s.focused = ImGui::IsItemFocused();
	s.id = static_cast<std::uint64_t>(ImGui::GetItemID());
	s.rectMin = fromIm(ImGui::GetItemRectMin());
	s.rectMax = fromIm(ImGui::GetItemRectMax());
	return s;
}

bool IsItemHovered(HoveredFlags flags) {
	return ImGui::IsItemHovered((flags & hoveredflags::ChildWindows) ? ImGuiHoveredFlags_ChildWindows
	                                                                  : ImGuiHoveredFlags_None);
}
bool IsItemActive() { return ImGui::IsItemActive(); }
bool IsItemEdited() { return ImGui::IsItemEdited(); }
bool IsItemActivated() { return ImGui::IsItemActivated(); }
bool IsItemDeactivated() { return ImGui::IsItemDeactivated(); }
bool IsItemDeactivatedAfterEdit() { return ImGui::IsItemDeactivatedAfterEdit(); }
bool IsItemVisible() { return ImGui::IsItemVisible(); }
bool IsItemToggledOpen() { return ImGui::IsItemToggledOpen(); }
bool IsItemFocused() { return ImGui::IsItemFocused(); }
bool IsItemClicked(MouseButton button) { return ImGui::IsItemClicked(toImGuiMouseButton(button)); }

void SetItemDefaultFocus() { ImGui::SetItemDefaultFocus(); }
void SetKeyboardFocusHere(int offset) { ImGui::SetKeyboardFocusHere(offset); }
void SetNextItemWidth(float width) { ImGui::SetNextItemWidth(width); }
void SetNextItemAllowOverlap() { ImGui::SetNextItemAllowOverlap(); }
void SetNextItemSelectionUserData(std::int64_t data) {
	ImGui::SetNextItemSelectionUserData(static_cast<ImGuiSelectionUserData>(data));
}

} // namespace Mk::wg2::backend