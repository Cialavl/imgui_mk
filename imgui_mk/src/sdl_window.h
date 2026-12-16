#pragma once
#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <string>
#include <vector>

namespace mkui_native {
struct SdlEvents {
	ImGuiContext* context{};
	bool blocked{}, resetInput{}, close{}, dirty{}, displayChanged{};
	double inputAt{}, dispatchAt{};
	std::vector<std::string> files;
	std::vector<std::vector<std::string>> drops;
};
bool attachSDL(SDL_Window*, SdlEvents&);
void detachSDL(SDL_Window*);
void newSDLFrame(SDL_Window*);
SDL_Rect primaryArea();
float primaryScale();

struct Renderer;
void notifyUI() noexcept;
Renderer* createRenderer(SDL_Window*, bool prepareAsync);
bool rendererReady(Renderer*);
bool submitFrame(Renderer*, int width, int height, bool vsync, double inputAt, double dispatchAt, double buildBegin);
bool pollRenderer(Renderer*, bool visible, int width, int height);
void invalidateFrames(Renderer*);
bool rendererFailed(Renderer*);
VkPresentModeKHR effectiveMode(Renderer*);
bool releaseRenderer(Renderer*, bool wait);
}
