#pragma once
#include "sdl_window.h"
#include "native_calls.h"
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <unordered_map>

namespace mkui_native {

inline double seconds() {
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct VulkanError : std::runtime_error {
	VkResult result;
	explicit VulkanError(VkResult error) : runtime_error("VkResult " + std::to_string(int(error))), result(error) {}
};
inline void check(VkResult error) { if (error != VK_SUCCESS) throw VulkanError(error); }

struct UiPipeline;
struct Device {
	const NativeCalls calls = platformCalls;
	VkInstance instance{};
	VkPhysicalDevice gpu{};
	VkDevice handle{};
	VkQueue graphics{}, present{};
	uint32_t graphicsFamily{}, presentFamily{};
	bool maintenance{};
	std::atomic_bool lost{};
	// All targets use compatible single-color render passes for a given format.
	std::mutex pipelineMutex;
	std::unordered_map<VkFormat, std::shared_ptr<UiPipeline>> pipelines;
	bool stats = std::getenv("MKUI_FRAME_STATS") != nullptr;

	Device();
	~Device();
	void select(VkSurfaceKHR);
	uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags flags) const;
};

struct Presentation {
	VkSemaphore rendered{};
	VkFence presented{};
	bool outstanding{};
	bool ready(Device& device) const;
	void create(Device& device);
	void destroy(Device& device);
};

struct Image : Presentation {
	VkImageView view{};
	VkFramebuffer framebuffer{};
};

struct Chain {
	Device& d;
	VkSwapchainKHR swapchain{};
	VkExtent2D extent{};
	VkPresentModeKHR mode{};
	std::vector<Image> images;
	Presentation spare;
	uint64_t lastSubmit{};
	explicit Chain(Device& device) : d(device) {}
	~Chain();
	bool done() const;
};

struct Pixels {
	uint64_t version{}, previous{};
	int width{}, height{};
	ImTextureRect dirty{};
	std::vector<unsigned char> rgba;
};
struct Draw {
	enum Kind { Elements, Reset, Linear, Nearest } kind;
	ImVec4 clip{};
	uint32_t count{}, index{}, vertex{};
	std::shared_ptr<const Pixels> texture;
};
struct FramePacket {
	uint64_t window{}, binding{}, epoch{}, chain{}, serial{};
	int width{}, height{};
	bool vsync{};
	std::size_t textureBytes{};
	double input{}, dispatched{}, buildBegin{}, snapshotBegin{}, published{}, taken{}, acquired{}, recorded{}, submitted{}, presented{};
	ImVec2 origin{}, size{}, scale{};
	std::vector<ImDrawVert> vertices;
	std::vector<ImDrawIdx> indices;
	std::vector<Draw> commands;
};
struct TextureVersions {
	uint64_t next{};
	std::unordered_map<uint64_t, std::shared_ptr<Pixels>> current;
	void attach();
	void detach();
	FramePacket capture(ImDrawData*, uint64_t window);
};

struct Slot {
	VkCommandPool pool{};
	VkCommandBuffer cmd{};
	VkSemaphore acquired{};
	VkFence fence{};
	uint64_t serial{};
	bool pending{}, acquiring{};
	std::vector<std::shared_ptr<void>> resources;
};
struct Recorder {
	virtual ~Recorder() = default;
	virtual void prepare(Slot&, const FramePacket&) = 0;
	virtual void draw(Slot&, const FramePacket&, VkExtent2D) = 0;
};
std::unique_ptr<Recorder> createRecorder(Device&, VkRenderPass, VkFormat);

struct Target {
	Device& d;
	VkSurfaceKHR surface{};
	VkSurfaceFormatKHR format{};
	VkRenderPass pass{};
	std::unique_ptr<Chain> active;
	std::vector<std::unique_ptr<Chain>> retired;
	std::array<Slot, 2> slots{};
	std::size_t cursor{};
	std::unique_ptr<Recorder> recorder;
	bool rebuild = true;
	int width{}, height{};
	bool vsync{};
	uint64_t completed{}, lastSubmit{}, generation{};
	bool idle();
	std::atomic<VkPresentModeKHR> mode{VK_PRESENT_MODE_MAX_ENUM_KHR};

	explicit Target(Device& device) : d(device) {}
	~Target();
	void init(VkSurfaceKHR);
	bool matches(int w, int h, bool sync) const {
		return !rebuild && width == w && height == h && vsync == sync;
	}
	bool resize(int, int, bool);
	bool render(FramePacket&, const std::atomic_uint64_t& epoch);
	void consume(Slot&);
	void collect();
};

} // namespace mkui_native
