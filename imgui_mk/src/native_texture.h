#pragma once
#include <imgui.h>
#include <imgui_internal.h>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <memory>
#include <vector>

namespace mkui_native {

// UI thread only. Keep the ImTextureData address stable until the renderer acknowledges deletion.
struct TextureSlot {
	ImGuiContext* owner{};
	const void* domain{};
	std::uint32_t generation{};
	std::unique_ptr<ImTextureData> data;

	std::uintptr_t id(std::size_t index) const {
		return (std::uintptr_t(generation) << 32) | (index + 1);
	}
};
inline std::vector<TextureSlot> textures;
inline thread_local const void* textureDomain{};
struct DomainScope {
	const void* previous;
	explicit DomainScope(const void* domain) : previous(textureDomain) { textureDomain = domain; }
	~DomainScope() { textureDomain = previous; }
};

// 旧宿主可能还有未取走的帧。新宿主登记独立副本，旧帧仍引用原像素版本。
struct RetiredTexture {
	ImGuiContext* owner{};
	std::unique_ptr<ImTextureData> data;
};
inline std::vector<RetiredTexture> retiredTextures;
class TextureTransfer {
	struct Copy {
		TextureSlot* slot;
		ImGuiContext* destination;
		std::unique_ptr<ImTextureData> data;
	};
	std::vector<Copy> copies;
public:
	void stage(const void* domain, ImGuiContext* destination) {
		for (auto& slot : textures) {
			if (!slot.data || slot.domain != domain || slot.owner == destination || slot.data->WantDestroyNextFrame) continue;
			auto replacement = std::make_unique<ImTextureData>();
			replacement->Create(ImTextureFormat_RGBA32, slot.data->Width, slot.data->Height);
			std::memcpy(replacement->Pixels, slot.data->Pixels, slot.data->GetSizeInBytes());
			replacement->UseColors = true;
			copies.push_back({&slot, destination, std::move(replacement)});
		}
	}
	void commit() {
		retiredTextures.reserve(retiredTextures.size() + copies.size());
		auto* previous = ImGui::GetCurrentContext();
		for (auto& copy : copies) {
			auto& slot = *copy.slot;
			retiredTextures.push_back({slot.owner, std::move(slot.data)});
			retiredTextures.back().data->WantDestroyNextFrame = true;
			slot.data = std::move(copy.data);
			slot.owner = copy.destination;
			ImGui::SetCurrentContext(copy.destination);
			ImGui::RegisterUserTexture(slot.data.get());
		}
		ImGui::SetCurrentContext(previous);
		copies.clear();
	}
};
inline void releaseTextures(const void* domain) {
	for (auto& slot : textures)
		if (slot.domain == domain && slot.data) slot.data->WantDestroyNextFrame = true;
}

inline TextureSlot* lookup(std::uintptr_t id) {
	auto index = static_cast<std::uint32_t>(id) - 1u;
	if (index >= textures.size()) return nullptr;
	auto& entry = textures[index];
	return entry.data && entry.id(index) == id && !entry.data->WantDestroyNextFrame ? &entry : nullptr;
}

inline ImTextureRef resolve(std::uintptr_t id) {
	if (auto* slot = lookup(id); slot && slot->owner == ImGui::GetCurrentContext())
		return slot->data->GetTexRef();
	// Invalidated or foreign handles must never become stale GPU descriptors.
	return {};
}

inline std::uintptr_t handleOf(ImTextureRef ref) {
	if (ref._TexData) {
		for (std::size_t i = 0; i < textures.size(); ++i)
			if (textures[i].data.get() == ref._TexData) return textures[i].id(i);
		return 0;
	}
	return static_cast<std::uintptr_t>(ref._TexID);
}

// Only force removal after backend shutdown.
inline void collectTextures(bool shutdown = false) {
	std::erase_if(retiredTextures, [shutdown](auto& old) {
		if (old.owner != ImGui::GetCurrentContext()) return false;
		if (!shutdown && old.data->Status != ImTextureStatus_Destroyed) return false;
		ImGui::UnregisterUserTexture(old.data.get());
		return true;
	});
	for (auto& slot : textures) {
		if (slot.owner != ImGui::GetCurrentContext() || !slot.data) continue;
		if (!shutdown && slot.data->Status != ImTextureStatus_Destroyed) continue;
		ImGui::UnregisterUserTexture(slot.data.get());
		slot.owner = nullptr;
		slot.data.reset();
	}
}
} // namespace mkui_native
