module;
#include <glad/glad.h>
#include <imgui.h>

module mkui;

import std;
import :types;
import :backend;
import :style;

namespace Mk::wg2 {

namespace {
struct DefaultTextureRecord {
	TextureHandle tex{};
	bool owned = false;
};

std::unordered_map<ImGuiContext*, DefaultTextureRecord>& defaultTextureStore() {
	static std::unordered_map<ImGuiContext*, DefaultTextureRecord> store;
	return store;
}

TextureHandle createPlaceholderTexture() {
	static unsigned char px[16 * 16 * 4];
	for (int y = 0; y < 16; ++y) {
		for (int x = 0; x < 16; ++x) {
			const bool odd = ((x / 4) + (y / 4)) % 2 == 1;
			unsigned char* p = &px[(y * 16 + x) * 4];
			p[0] = p[1] = p[2] = static_cast<unsigned char>(odd ? 190 : 110);
			p[3] = 255;
		}
	}
	return loadTextureRGBA(std::span<const std::uint8_t>(px, sizeof(px)), 16, 16);
}
} // namespace

TextureHandle loadTextureRGBA(std::span<const std::uint8_t> pixels, int width, int height) {
	GLuint tex = 0;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	return TextureHandle{static_cast<std::uintptr_t>(tex)};
}

void deleteTexture(TextureHandle texture) {
	if (!texture) return;
	GLuint t = static_cast<GLuint>(texture.id);
	glDeleteTextures(1, &t);
}

TextureHandle defaultTexture() {
	ImGuiContext* ctx = ImGui::GetCurrentContext();
	if (!ctx) return TextureHandle{};
	auto& store = defaultTextureStore();
	const auto it = store.find(ctx);
	if (it != store.end()) return it->second.tex;
	if (!ImGui::GetIO().BackendRendererUserData) return TextureHandle{};
	const TextureHandle tex = createPlaceholderTexture();
	store[ctx] = DefaultTextureRecord{tex, true};
	return tex;
}

void setDefaultTexture(TextureHandle tex) {
	if (ImGuiContext* ctx = ImGui::GetCurrentContext()) {
		defaultTextureStore()[ctx] = DefaultTextureRecord{tex, false};
	}
}

void releaseDefaultTexture(NativeContextHandle handle) {
	if (!handle) return;
	auto& store = defaultTextureStore();
	const auto it = store.find(static_cast<ImGuiContext*>(handle));
	if (it == store.end()) return;
	if (it->second.owned && it->second.tex) deleteTexture(it->second.tex);
	store.erase(it);
}

TextureHandle textureOr(TextureHandle tex) { return tex ? tex : defaultTexture(); }

void clearTextures() { defaultTextureStore().clear(); }

} // namespace Mk::wg2
