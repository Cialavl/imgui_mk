#include "frame_stats.h"
#include "vulkan_private.h"

namespace mkui_native {
namespace {
bool has(const std::vector<VkExtensionProperties>& extensions, const char* name) {
	return std::ranges::any_of(extensions, [name](auto& item) {
		return std::strcmp(name, item.extensionName) == 0;
	});
}
}

Device::Device() {
	uint32_t count{};
	auto required = SDL_Vulkan_GetInstanceExtensions(&count);
	if (!required) throw std::runtime_error(SDL_GetError());
	std::vector<const char*> names(required, required + count);
	check(vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr));
	std::vector<VkExtensionProperties> extensions(count);
	check(vkEnumerateInstanceExtensionProperties(nullptr, &count, extensions.data()));
	maintenance = has(extensions, VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME)
		&& has(extensions, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME)
		&& has(extensions, VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
	if (maintenance) {
		names.push_back(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);
		names.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
		names.push_back(VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
	}
	VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
	app.pApplicationName = "MKUI";
	app.apiVersion = VK_API_VERSION_1_0;
	VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
	info.pApplicationInfo = &app;
	info.enabledExtensionCount = uint32_t(names.size());
	info.ppEnabledExtensionNames = names.data();
	check(vkCreateInstance(&info, nullptr, &instance));
}

void Device::select(VkSurfaceKHR surface) {
	uint32_t n{};
	check(vkEnumeratePhysicalDevices(instance, &n, nullptr));
	std::vector<VkPhysicalDevice> devices(n);
	check(vkEnumeratePhysicalDevices(instance, &n, devices.data()));
	for (auto candidate : devices) {
		check(vkEnumerateDeviceExtensionProperties(candidate, nullptr, &n, nullptr));
		std::vector<VkExtensionProperties> extensions(n);
		check(vkEnumerateDeviceExtensionProperties(candidate, nullptr, &n, extensions.data()));
		if (!has(extensions, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) continue;
		vkGetPhysicalDeviceQueueFamilyProperties(candidate, &n, nullptr);
		std::vector<VkQueueFamilyProperties> families(n);
		vkGetPhysicalDeviceQueueFamilyProperties(candidate, &n, families.data());
		graphicsFamily = presentFamily = UINT32_MAX;
		for (uint32_t i = 0; i < n; ++i) {
			VkBool32 canPresent{};
			check(vkGetPhysicalDeviceSurfaceSupportKHR(candidate, i, surface, &canPresent));
			if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) graphicsFamily = i;
			if (canPresent) presentFamily = i;
			if (presentFamily == i && graphicsFamily == i) break;
		}
		if (graphicsFamily == UINT32_MAX || presentFamily == UINT32_MAX) continue;

		VkPhysicalDeviceSwapchainMaintenance1FeaturesEXT feature{
			VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SWAPCHAIN_MAINTENANCE_1_FEATURES_EXT};
		if (maintenance && has(extensions, VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME)) {
			auto getFeatures = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2KHR>(
				vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceFeatures2KHR"));
			VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &feature};
			if (getFeatures) getFeatures(candidate, &features);
		}
		if (!feature.swapchainMaintenance1) continue;
		const char* names[]{VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME};
		float priority = 1;
		VkDeviceQueueCreateInfo queues[2]{};
		for (int i = 0; i < 2; ++i) {
			queues[i].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
			queues[i].queueFamilyIndex = i ? presentFamily : graphicsFamily;
			queues[i].queueCount = 1;
			queues[i].pQueuePriorities = &priority;
		}
		VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
		if (maintenance) info.pNext = &feature;
		info.queueCreateInfoCount = graphicsFamily == presentFamily ? 1 : 2;
		info.pQueueCreateInfos = queues;
		info.enabledExtensionCount = maintenance ? 2 : 1;
		info.ppEnabledExtensionNames = names;
		check(vkCreateDevice(candidate, &info, nullptr, &handle));
		gpu = candidate;
		vkGetDeviceQueue(handle, graphicsFamily, 0, &graphics);
		vkGetDeviceQueue(handle, presentFamily, 0, &present);
		if (stats) {
			VkPhysicalDeviceProperties properties{};
			vkGetPhysicalDeviceProperties(candidate, &properties);
			frameStat(stderr, "[mkui] Vulkan presentFences=%d gpu=%s driver=%u\n",
				maintenance, properties.deviceName, properties.driverVersion);
		}
		return;
	}
	throw std::runtime_error("Vulkan requires graphics, presentation and VK_EXT_swapchain_maintenance1 present fences");
}

uint32_t Device::memoryType(uint32_t bits, VkMemoryPropertyFlags flags) const {
	VkPhysicalDeviceMemoryProperties props;
	vkGetPhysicalDeviceMemoryProperties(gpu, &props);
	for (uint32_t i = 0; i < props.memoryTypeCount; ++i)
		if ((bits & (1u << i)) && (props.memoryTypes[i].propertyFlags & flags) == flags) return i;
	throw std::runtime_error("No appropriate Vulkan memory type");
}

Device::~Device() {
	pipelines.clear();
	if (handle) vkDestroyDevice(handle, nullptr);
	if (instance) vkDestroyInstance(instance, nullptr);
}
} // namespace mkui_native
