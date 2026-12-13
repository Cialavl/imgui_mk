module;
#include "native_texture.h"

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

// 在 engine() 的局部静态实例之前建立，退出时仍可供窗口关闭回调使用。
std::unordered_map<ImGuiContext*, DefaultTextureRecord> defaultTextures;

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
	auto* ctx = ImGui::GetCurrentContext();
	if (!ctx || width <= 0 || height <= 0 || width > 65535 || height > 65535) return {};
	const auto bytes = std::size_t(width) * height * 4;
	if (pixels.size() < bytes || bytes > std::numeric_limits<int>::max()) return {};
	mkui_native::collectTextures();
	auto& table = mkui_native::textures;
	std::size_t i = 0;
	while (i < table.size() && (table[i].data || table[i].generation == UINT32_MAX)) ++i;
	if (i == table.size()) table.emplace_back();
	auto& slot = table[i];
	++slot.generation;
	slot.owner = ctx;
	slot.domain = mkui_native::textureDomain;
	slot.data = std::make_unique<ImTextureData>();
	slot.data->Create(ImTextureFormat_RGBA32, width, height);
	std::memcpy(slot.data->Pixels, pixels.data(), bytes);
	slot.data->UseColors = true;
	ImGui::RegisterUserTexture(slot.data.get());
	return TextureHandle{slot.id(i)};
}

void deleteTexture(TextureHandle texture) {
	if (auto* slot = mkui_native::lookup(texture.id)) {
		slot->data->WantDestroyNextFrame = true;
		detail::bumpCacheGeneration();
	}
}

TextureHandle defaultTexture() {
	ImGuiContext* ctx = ImGui::GetCurrentContext();
	if (!ctx) return TextureHandle{};
	auto& store = defaultTextures;
	const auto it = store.find(ctx);
	if (it != store.end()) {
		const auto tex = it->second.tex;
		if (tex && !(tex.id >> 32) && !ImGui::GetIO().BackendRendererUserData) return tex;
		if (auto* slot = mkui_native::lookup(tex.id); slot && slot->owner == ctx) return tex;
		store.erase(it);
	}
	if (!ImGui::GetIO().BackendRendererUserData) return TextureHandle{};
	mkui_native::DomainScope perHost(nullptr);
	const TextureHandle tex = createPlaceholderTexture();
	if (tex) store[ctx] = DefaultTextureRecord{tex, true};
	return tex;
}

void setDefaultTexture(TextureHandle tex) {
	if (ImGuiContext* ctx = ImGui::GetCurrentContext()) {
		auto& record = defaultTextures[ctx];
		if (record.tex == tex) return;
		if (record.owned) deleteTexture(record.tex);
		record = DefaultTextureRecord{tex, false};
	}
}

void releaseDefaultTexture(NativeContextHandle handle) {
	if (!handle) return;
	auto& store = defaultTextures;
	const auto it = store.find(static_cast<ImGuiContext*>(handle));
	if (it == store.end()) return;
	if (it->second.owned && it->second.tex) deleteTexture(it->second.tex);
	store.erase(it);
}

TextureHandle textureOr(TextureHandle tex) {
	if (auto* slot = mkui_native::lookup(tex.id); slot && slot->owner == ImGui::GetCurrentContext()) return tex;
	if (tex && !(tex.id >> 32)) {
		// 离线布局保留外部标识。Vulkan 渲染时只接受本窗口登记的纹理。
		if (ImGui::GetCurrentContext() && ImGui::GetIO().BackendRendererUserData) return defaultTexture();
		return tex;
	}
	return defaultTexture();
}

void clearTextures() {
	auto& store = defaultTextures;
	for (const auto& entry : store)
		if (entry.second.owned) deleteTexture(entry.second.tex);
	store.clear();
}

} // namespace Mk::wg2
