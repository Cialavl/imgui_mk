module;
#include <imgui.h>

module mkui_test_support;

import std;
import mkui;

namespace wg2test {

namespace {
ImGuiContext* g_context = nullptr;
ImGuiWindowFlags hostFlags() {
	return ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
		| ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar;
}
} // namespace

void createContext() {
	g_context = ImGui::CreateContext();
}
void destroyContext() {
	if (g_context) {
		ImGui::DestroyContext(g_context);
		g_context = nullptr;
	}
}
bool hasContext() { return ImGui::GetCurrentContext() != nullptr; }

void setDisplaySize(Mk::wg2::Vec2 size) { ImGui::GetIO().DisplaySize = ImVec2(size.x, size.y); }
void setDeltaTime(float dt) { ImGui::GetIO().DeltaTime = dt; }
void setKeyboardNavEnabled(bool on) {
	if (on) ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	else ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
}
void addDefaultFont(float sizePixels) {
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.LogFilename = nullptr;
	ImFontConfig cfg;
	cfg.SizePixels = sizePixels;
	io.Fonts->AddFontDefaultVector(&cfg);
	io.Fonts->Build();
}
void setupOfflineRenderer() {
	// 离线夹具没有后端：给图集一个伪 TexID（等价于"图集已上传"）
	setAtlasTextureId(1);
}
void setAtlasTextureId(std::uint64_t id) {
	ImGui::GetIO().Fonts->SetTexID(static_cast<ImTextureID>(id));
}
std::uint64_t lastDrawTextureId() {
	const auto& commands = ImGui::GetWindowDrawList()->CmdBuffer;
	for (int i = commands.Size - 1; i >= 0; --i) {
		if (commands[i].ElemCount != 0) return commands[i].GetTexID();
	}
	return 0;
}
int checkMarkVertices() {
	const auto color = ImGui::GetColorU32(ImGuiCol_CheckMark);
	int count{};
	for (const auto& vertex : ImGui::GetWindowDrawList()->VtxBuffer)
		if (vertex.col == color) ++count;
	return count;
}
int fontCount() { return ImGui::GetIO().Fonts->Fonts.Size; }
Mk::wg2::FontHandle fontAt(int index) {
	ImFontAtlas* atlas = ImGui::GetIO().Fonts;
	if (!atlas || index < 0 || index >= atlas->Fonts.Size) return Mk::wg2::FontHandle{};
	return Mk::wg2::FontHandle{static_cast<void*>(atlas->Fonts[index])};
}
Mk::wg2::FontHandle defaultFontHandle() {
	return Mk::wg2::FontHandle{static_cast<void*>(ImGui::GetIO().FontDefault)};
}

void newFrame() { ImGui::NewFrame(); }
void renderFrame() { ImGui::Render(); }
void beginHostWindow() { ImGui::Begin("wg2-test-host", nullptr, hostFlags()); }
void endHostWindow() { ImGui::End(); }
void setNextWindowPos(Mk::wg2::Vec2 pos) { ImGui::SetNextWindowPos(ImVec2(pos.x, pos.y)); }
void setNextWindowSize(Mk::wg2::Vec2 size) { ImGui::SetNextWindowSize(ImVec2(size.x, size.y)); }

void injectMousePos(float x, float y) { ImGui::GetIO().AddMousePosEvent(x, y); }
void injectMouseButton(int button, bool down) { ImGui::GetIO().AddMouseButtonEvent(button, down); }
void injectKey(Mk::wg2::Key key, bool down) {
	ImGui::GetIO().AddKeyEvent(static_cast<ImGuiKey>(Mk::wg2::backend::KeyNativeCode(key)), down);
}
void injectModifier(Mk::wg2::Modifier modifier, bool down) {
	ImGui::GetIO().AddKeyEvent(static_cast<ImGuiKey>(Mk::wg2::backend::ModifierNativeCode(modifier)), down);
}
void injectText(const char* utf8) { ImGui::GetIO().AddInputCharactersUTF8(utf8); }

bool keyPressed(Mk::wg2::Key key, bool repeat) { return ImGui::IsKeyPressed(static_cast<ImGuiKey>(Mk::wg2::backend::KeyNativeCode(key)), repeat); }
bool modifierState(Mk::wg2::Modifier modifier) {
	ImGuiIO& io = ImGui::GetIO();
	switch (modifier) {
	case Mk::wg2::Modifier::Shift: return io.KeyShift;
	case Mk::wg2::Modifier::Alt: return io.KeyAlt;
	case Mk::wg2::Modifier::Super: return io.KeySuper;
	case Mk::wg2::Modifier::Ctrl:
	default: return io.KeyCtrl;
	}
}

} // namespace wg2test
