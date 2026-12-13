#pragma once
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

namespace mkui_native {
// 平台线程创建设备时按值固定分派表。原生测试可在创建设备前替换调用，
// 渲染线程不读取平台线程局部变量，SDK 无故障开关。
struct NativeCalls {
	void (*onWait)(double requested, double elapsed){};
	decltype(&SDL_GetWindowDisplayScale) scale = SDL_GetWindowDisplayScale;
	decltype(&SDL_Vulkan_CreateSurface) surface = SDL_Vulkan_CreateSurface;
	PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR capabilities = vkGetPhysicalDeviceSurfaceCapabilitiesKHR;
	PFN_vkGetPhysicalDeviceSurfacePresentModesKHR modes = vkGetPhysicalDeviceSurfacePresentModesKHR;
	PFN_vkCreateSwapchainKHR create = vkCreateSwapchainKHR;
	PFN_vkAcquireNextImageKHR acquire = vkAcquireNextImageKHR;
	PFN_vkQueueSubmit submit = vkQueueSubmit;
	PFN_vkQueuePresentKHR present = vkQueuePresentKHR;
	PFN_vkCreateImage createImage = vkCreateImage;
	PFN_vkDestroyImage destroyImage = vkDestroyImage;
};
inline thread_local NativeCalls platformCalls;
}
