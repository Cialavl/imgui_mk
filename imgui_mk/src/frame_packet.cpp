#include "vulkan_private.h"

namespace mkui_native {
namespace {
void resetState(const ImDrawList*, const ImDrawCmd*) {}
void linear(const ImDrawList*, const ImDrawCmd*) {}
void nearest(const ImDrawList*, const ImDrawCmd*) {}

std::shared_ptr<Pixels> snapshot(ImTextureData& texture, uint64_t version, const std::shared_ptr<Pixels>& old) {
	auto pixels = std::make_shared<Pixels>();
	pixels->version = version;
	pixels->width = texture.Width;
	pixels->height = texture.Height;
	const auto rect = texture.UpdateRect;
	if (texture.Status == ImTextureStatus_WantUpdates && old &&
		old->width == texture.Width && old->height == texture.Height &&
		rect.w && rect.h && rect.x + rect.w <= texture.Width && rect.y + rect.h <= texture.Height) {
		pixels->previous = old->version;
		pixels->dirty = rect;
		// 只有 UI 目录独占时才转移底图。邮箱或录制中的帧始终持有独立的只读版本。
		if (old.use_count() == 1) pixels->rgba = std::move(old->rgba);
	}
	const bool patch = !pixels->rgba.empty();
	if (!patch) pixels->rgba.resize(std::size_t(texture.Width) * texture.Height * 4, 255);
	const int x = patch ? rect.x : 0, y = patch ? rect.y : 0;
	const int w = patch ? rect.w : texture.Width, h = patch ? rect.h : texture.Height;
	for (int row = y; row < y + h; ++row) {
		auto offset = std::size_t(row) * texture.Width + x;
		if (texture.Format == ImTextureFormat_RGBA32)
			std::memcpy(pixels->rgba.data() + offset * 4, texture.Pixels + offset * 4, std::size_t(w) * 4);
		else for (int i = 0; i < w; ++i) pixels->rgba[(offset + i) * 4 + 3] = texture.Pixels[offset + i];
	}
	return pixels;
}
}

void TextureVersions::attach() {
	auto& io = ImGui::GetIO();
	io.BackendRendererName = "MKUI Vulkan";
	io.BackendRendererUserData = this;
	io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures;
	auto& platform = ImGui::GetPlatformIO();
	platform.DrawCallback_ResetRenderState = resetState;
	platform.DrawCallback_SetSamplerLinear = linear;
	platform.DrawCallback_SetSamplerNearest = nearest;
}

void TextureVersions::detach() {
	auto& io = ImGui::GetIO();
	for (auto* texture : ImGui::GetPlatformIO().Textures) {
		texture->SetTexID(ImTextureID_Invalid);
		texture->SetStatus(ImTextureStatus_Destroyed);
	}
	current.clear();
	io.BackendRendererUserData = nullptr;
	io.BackendRendererName = nullptr;
	io.BackendFlags &= ~(ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures);
	ImGui::GetPlatformIO().ClearRendererHandlers();
}

FramePacket TextureVersions::capture(ImDrawData* data, uint64_t window) {
	FramePacket frame;
	frame.window = window;
	frame.snapshotBegin = seconds();
	// All ImGui reads and status changes occur on the UI thread.
	if (data->Textures) for (auto* tex : *data->Textures) {
		switch (tex->Status) {
		case ImTextureStatus_WantCreate:
		case ImTextureStatus_WantUpdates: {
			auto prior = current.find(tex->TexID);
			const std::shared_ptr<Pixels> empty;
			auto pixels = snapshot(*tex, ++next, prior != current.end() ? prior->second : empty);
			frame.textureBytes += pixels->rgba.size();
			current.erase(tex->TexID);
			current.emplace(next, std::move(pixels));
			tex->SetTexID(next);
			tex->SetStatus(ImTextureStatus_OK);
			break;
		}
		case ImTextureStatus_WantDestroy:
			current.erase(tex->TexID);
			tex->SetTexID(ImTextureID_Invalid);
			tex->SetStatus(ImTextureStatus_Destroyed);
			break;
		default: break;
		}
	}

	frame.origin = data->DisplayPos;
	frame.size = data->DisplaySize;
	frame.scale = data->FramebufferScale;
	frame.vertices.reserve(data->TotalVtxCount);
	frame.indices.reserve(data->TotalIdxCount);
	for (const auto* list : data->CmdLists) {
		const auto vertex = uint32_t(frame.vertices.size());
		const auto index = uint32_t(frame.indices.size());
		frame.vertices.insert(frame.vertices.end(), list->VtxBuffer.begin(), list->VtxBuffer.end());
		frame.indices.insert(frame.indices.end(), list->IdxBuffer.begin(), list->IdxBuffer.end());
		for (const auto& cmd : list->CmdBuffer) {
			if (auto cb = cmd.UserCallback) {
				if (cb == resetState || cb == ImDrawCallback_ResetRenderState) frame.commands.push_back({Draw::Reset});
				else if (cb == linear) frame.commands.push_back({Draw::Linear});
				else if (cb == nearest) frame.commands.push_back({Draw::Nearest});
				else throw std::runtime_error("unsupported ImDrawCallback on window " + std::to_string(window));
			} else if (cmd.ElemCount) {
				auto found = current.find(cmd.GetTexID());
				if (found == current.end()) throw std::runtime_error("Unregistered Vulkan texture");
				frame.commands.push_back({Draw::Elements, cmd.ClipRect, cmd.ElemCount, index + cmd.IdxOffset,
					vertex + cmd.VtxOffset, found->second});
			}
		}
	}
	return frame;
}
} // namespace mkui_native
