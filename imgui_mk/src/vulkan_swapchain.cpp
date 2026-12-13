#include "frame_stats.h"
#include "vulkan_private.h"

namespace mkui_native {

void Presentation::create(Device& device) {
	VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	check(vkCreateSemaphore(device.handle, &semaphore, nullptr, &rendered));
	VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
	check(vkCreateFence(device.handle, &fence, nullptr, &presented));
}

void Presentation::destroy(Device& device) {
	vkDestroySemaphore(device.handle, rendered, nullptr);
	vkDestroyFence(device.handle, presented, nullptr);
}

bool Presentation::ready(Device& device) const {
	if (!outstanding) return true;
	const auto status = vkGetFenceStatus(device.handle, presented);
	if (status == VK_NOT_READY) return false;
	check(status);
	return true;
}

Chain::~Chain() {
	spare.destroy(d);
	for (auto& image : images) {
		vkDestroyFramebuffer(d.handle, image.framebuffer, nullptr);
		vkDestroyImageView(d.handle, image.view, nullptr);
		image.destroy(d);
	}
	vkDestroySwapchainKHR(d.handle, swapchain, nullptr);
}

bool Chain::done() const {
	return spare.ready(d) && std::ranges::all_of(images, [&](const Image& image) { return image.ready(d); });
}

namespace {
std::vector<VkSurfaceFormatKHR> formats(Device& d, VkSurfaceKHR surface) {
	uint32_t n{};
	check(vkGetPhysicalDeviceSurfaceFormatsKHR(d.gpu, surface, &n, nullptr));
	if (!n) throw std::runtime_error("No Vulkan surface formats");
	std::vector<VkSurfaceFormatKHR> list(n);
	check(vkGetPhysicalDeviceSurfaceFormatsKHR(d.gpu, surface, &n, list.data()));
	list.resize(n);
	if (list.empty()) throw std::runtime_error("No Vulkan surface formats");
	if (list.size() == 1 && list[0].format == VK_FORMAT_UNDEFINED) list[0].format = VK_FORMAT_B8G8R8A8_UNORM;
	return list;
}

VkPresentModeKHR selectMode(Device& d, VkSurfaceKHR surface, bool vsync) {
	uint32_t n{};
	check(d.calls.modes(d.gpu, surface, &n, nullptr));
	if (!n) throw std::runtime_error("No Vulkan presentation modes");
	std::vector<VkPresentModeKHR> modes(n);
	check(d.calls.modes(d.gpu, surface, &n, modes.data()));
	modes.resize(n);
	if (!vsync) {
		for (auto mode : {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR})
			if (std::ranges::contains(modes, mode)) return mode;
	}
	if (!std::ranges::contains(modes, VK_PRESENT_MODE_FIFO_KHR))
		throw std::runtime_error("Vulkan FIFO presentation unavailable");
	return VK_PRESENT_MODE_FIFO_KHR;
}
}

void Target::init(VkSurfaceKHR s) {
	surface = s;
	VkBool32 supported{};
	check(vkGetPhysicalDeviceSurfaceSupportKHR(d.gpu, d.presentFamily, surface, &supported));
	if (!supported) throw std::runtime_error("Surface incompatible with current Vulkan device");
	auto supportedFormats = formats(d, surface);
	auto nonlinear = std::ranges::find(supportedFormats, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, &VkSurfaceFormatKHR::colorSpace);
	if (nonlinear == supportedFormats.end()) throw std::runtime_error("No Vulkan sRGB nonlinear surface format");
	format = *nonlinear;
	for (auto option : supportedFormats) {
		if (option.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
			(option.format == VK_FORMAT_B8G8R8A8_UNORM || option.format == VK_FORMAT_R8G8B8A8_UNORM)) {
			format = option;
			break;
		}
	}
	VkAttachmentDescription attachment{};
	attachment.format = format.format;
	attachment.samples = VK_SAMPLE_COUNT_1_BIT;
	attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	VkAttachmentReference color{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
	VkSubpassDescription subpass{};
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	subpass.colorAttachmentCount = 1;
	subpass.pColorAttachments = &color;
	VkSubpassDependency dependency{};
	dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
	dependency.srcStageMask = dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
	rp.attachmentCount = rp.subpassCount = rp.dependencyCount = 1;
	rp.pAttachments = &attachment;
	rp.pSubpasses = &subpass;
	rp.pDependencies = &dependency;
	check(vkCreateRenderPass(d.handle, &rp, nullptr, &pass));

	for (auto& slot : slots) {
		VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
		pool.queueFamilyIndex = d.graphicsFamily;
		check(vkCreateCommandPool(d.handle, &pool, nullptr, &slot.pool));
		VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
		alloc.commandPool = slot.pool;
		alloc.commandBufferCount = 1;
		check(vkAllocateCommandBuffers(d.handle, &alloc, &slot.cmd));
		VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		check(vkCreateSemaphore(d.handle, &sem, nullptr, &slot.acquired));
		VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
		check(vkCreateFence(d.handle, &fence, nullptr, &slot.fence));
	}
	recorder = createRecorder(d, pass, format.format);
}

void Target::collect() {
	for (auto& slot : slots) {
		if (!slot.pending) continue;
		const auto status = vkGetFenceStatus(d.handle, slot.fence);
		if (status == VK_NOT_READY) continue;
		check(status);
		completed = std::max(completed, slot.serial);
		slot.pending = false;
		slot.resources.clear();
	}
	std::erase_if(retired, [&](const auto& chain) { return chain->lastSubmit <= completed && chain->done(); });
}

bool Target::resize(int w, int h, bool sync) {
	if (!w || !h) return false;
	if (matches(w, h, sync)) return true;
	if (retired.size() >= 3) return false;

	const auto query = d.stats ? seconds() : 0;
	VkSurfaceCapabilitiesKHR caps{};
	check(d.calls.capabilities(d.gpu, surface, &caps));
	if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) ||
		!caps.supportedCompositeAlpha || !caps.maxImageArrayLayers ||
		caps.minImageExtent.width > caps.maxImageExtent.width || caps.minImageExtent.height > caps.maxImageExtent.height ||
		(caps.maxImageCount && caps.maxImageCount < std::max(2u, caps.minImageCount)))
		throw std::runtime_error("Unsupported Vulkan surface capabilities");

	auto next = std::make_unique<Chain>(d);
	next->extent = caps.currentExtent;
	if (!caps.maxImageExtent.width || !caps.maxImageExtent.height) return false;
	if (next->extent.width == UINT32_MAX) {
		next->extent.width = std::clamp(uint32_t(w), caps.minImageExtent.width, caps.maxImageExtent.width);
		next->extent.height = std::clamp(uint32_t(h), caps.minImageExtent.height, caps.maxImageExtent.height);
	}
	// The native window may have changed again after the UI snapshot was published.
	else if (next->extent.width != uint32_t(w) || next->extent.height != uint32_t(h)) return false;
	if (!next->extent.width || !next->extent.height) return false;
	if (!std::ranges::any_of(formats(d, surface), [&](auto f) {
		return f.format == format.format && f.colorSpace == format.colorSpace;
	})) throw VulkanError(VK_ERROR_SURFACE_LOST_KHR);
	next->mode = selectMode(d, surface, sync);
	VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
	info.surface = surface;
	info.minImageCount = std::max(2u, caps.minImageCount);
	info.imageFormat = format.format;
	info.imageColorSpace = format.colorSpace;
	info.imageExtent = next->extent;
	info.imageArrayLayers = 1;
	info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
	uint32_t families[]{d.graphicsFamily, d.presentFamily};
	if (families[0] != families[1]) {
		info.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
		info.queueFamilyIndexCount = 2;
		info.pQueueFamilyIndices = families;
	}
	info.preTransform = caps.currentTransform;
	info.compositeAlpha = static_cast<VkCompositeAlphaFlagBitsKHR>(caps.supportedCompositeAlpha & -caps.supportedCompositeAlpha);
	info.presentMode = next->mode;
	info.clipped = VK_TRUE;
	if (active) {
		info.oldSwapchain = active->swapchain;
		retired.push_back(std::move(active));
	}
	rebuild = true;
	const auto begin = d.stats ? seconds() : 0;
	check(d.calls.create(d.handle, &info, nullptr, &next->swapchain));
	const auto created = d.stats ? seconds() : 0;
	uint32_t count{};
	check(vkGetSwapchainImagesKHR(d.handle, next->swapchain, &count, nullptr));
	std::vector<VkImage> buffers(count);
	check(vkGetSwapchainImagesKHR(d.handle, next->swapchain, &count, buffers.data()));
	next->images.resize(count);
	for (uint32_t i = 0; i < count; ++i) {
		auto& image = next->images[i];
		VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		view.image = buffers[i];
		view.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view.format = format.format;
		view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
		check(vkCreateImageView(d.handle, &view, nullptr, &image.view));
		VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
		fb.renderPass = pass;
		fb.attachmentCount = fb.layers = 1;
		fb.pAttachments = &image.view;
		fb.width = next->extent.width;
		fb.height = next->extent.height;
		check(vkCreateFramebuffer(d.handle, &fb, nullptr, &image.framebuffer));
		image.create(d);
	}
	next->spare.create(d);
	++generation;
	mode = next->mode;
	active = std::move(next);
	width = w;
	height = h;
	vsync = sync;
	rebuild = false;
	if (d.stats) frameStat(stderr, "[mkui] swapchain %dx%d images=%u mode=%d retired=%zu create=%.3fms query=%.3fms views=%.3fms at=%.6f\n",
		w, h, count, int(active->mode), retired.size(), (created - begin) * 1000,
		(begin - query) * 1000, (seconds() - created) * 1000, begin);
	return true;
}

void Target::consume(Slot& slot) {
	VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
	VkSubmitInfo consume{VK_STRUCTURE_TYPE_SUBMIT_INFO};
	consume.waitSemaphoreCount = 1;
	consume.pWaitSemaphores = &slot.acquired;
	consume.pWaitDstStageMask = &stage;
	check(vkResetFences(d.handle, 1, &slot.fence));
	check(d.calls.submit(d.graphics, 1, &consume, slot.fence));
	slot.acquiring = false;
	slot.pending = true;
	slot.serial = active->lastSubmit = ++lastSubmit;
}

bool Target::render(FramePacket& frame, const std::atomic_uint64_t& epoch) {
	if (d.lost) throw VulkanError(VK_ERROR_DEVICE_LOST);
	collect();
	auto& slot = slots[cursor];
	if (frame.epoch != epoch) return false;
	// 上次复用图像的呈现回执仍未到达，保留该代并让其他宿主运行。
	if (slot.pending || !active->spare.ready(d)) {
		if (d.stats) frameStat(stderr, "[mkui][%llu] pending=%s at=%.6f\n",
			frame.window, slot.pending ? "submit" : "present", seconds());
		return false;
	}
	frame.chain = generation;
	uint32_t index{};
	const auto acquireAt = d.stats ? seconds() : 0;
	auto status = d.calls.acquire(d.handle, active->swapchain, 0, slot.acquired, VK_NULL_HANDLE, &index);
	if (status == VK_NOT_READY || status == VK_TIMEOUT) {
		if (d.stats) frameStat(stderr, "[mkui][%llu] pending=acquire at=%.6f\n", frame.window, acquireAt);
		return false;
	}
	if (status == VK_ERROR_OUT_OF_DATE_KHR) { rebuild = true; return false; }
	if (status == VK_SUBOPTIMAL_KHR) rebuild = true;
	else check(status);
	slot.acquiring = true;
	frame.acquired = seconds();
	if (d.stats && frame.acquired - frame.taken > .004)
		frameStat(stderr, "[mkui][%llu] before-acquire=%.3fms driver-acquire=%.3fms at=%.6f\n",
			frame.window, (acquireAt - frame.taken) * 1000, (frame.acquired - acquireAt) * 1000, acquireAt);
	// 取图期间可能已换绑、隐藏或关闭。消费取图信号，再按提交回执退役该代。
	if (frame.epoch != epoch) {
		rebuild = true;
		consume(slot);
		return false;
	}
	auto& image = active->images[index];
	// 取图与上一条呈现的完成时间可不同。每代只允许一组额外同步对象。
	if (!image.ready(d)) std::swap(static_cast<Presentation&>(image), active->spare);
	if (image.outstanding) {
		check(vkResetFences(d.handle, 1, &image.presented));
		image.outstanding = false;
	}
	check(vkResetCommandPool(d.handle, slot.pool, 0));
	VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
	begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	check(vkBeginCommandBuffer(slot.cmd, &begin));
	recorder->prepare(slot, frame);
	VkClearValue clear{};
	clear.color = {{0.11f, 0.11f, 0.11f, 1}};
	VkRenderPassBeginInfo passInfo{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
	passInfo.renderPass = pass;
	passInfo.framebuffer = image.framebuffer;
	passInfo.renderArea.extent = active->extent;
	passInfo.clearValueCount = 1;
	passInfo.pClearValues = &clear;
	vkCmdBeginRenderPass(slot.cmd, &passInfo, VK_SUBPASS_CONTENTS_INLINE);
	recorder->draw(slot, frame, active->extent);
	vkCmdEndRenderPass(slot.cmd);
	check(vkEndCommandBuffer(slot.cmd));
	frame.recorded = seconds();

	VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
	submit.waitSemaphoreCount = submit.signalSemaphoreCount = submit.commandBufferCount = 1;
	submit.pWaitSemaphores = &slot.acquired;
	submit.pWaitDstStageMask = &waitStage;
	submit.pCommandBuffers = &slot.cmd;
	submit.pSignalSemaphores = &image.rendered;
	check(vkResetFences(d.handle, 1, &slot.fence));
	check(d.calls.submit(d.graphics, 1, &submit, slot.fence));
	slot.acquiring = false;
	slot.pending = true;
	slot.serial = active->lastSubmit = ++lastSubmit;
	cursor = (cursor + 1) % slots.size();
	frame.submitted = seconds();

	VkSwapchainPresentFenceInfoEXT fence{VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_FENCE_INFO_EXT};
	fence.swapchainCount = 1;
	fence.pFences = &image.presented;
	VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
	present.pNext = &fence;
	present.swapchainCount = present.waitSemaphoreCount = 1;
	present.pWaitSemaphores = &image.rendered;
	present.pSwapchains = &active->swapchain;
	present.pImageIndices = &index;
	// 已录制的纹理上传随提交生效。失效帧不再送显，图像随旧链回收。
	if (frame.epoch != epoch) {
		rebuild = true;
		return false;
	}
	status = d.calls.present(d.present, &present);
	frame.presented = seconds();
	if (status == VK_SUCCESS || status == VK_SUBOPTIMAL_KHR || status == VK_ERROR_OUT_OF_DATE_KHR
		|| status == VK_ERROR_SURFACE_LOST_KHR) image.outstanding = true;
	if (status == VK_ERROR_OUT_OF_DATE_KHR) { rebuild = true; return false; }
	if (status == VK_SUBOPTIMAL_KHR) rebuild = true;
	else check(status);
	return true;
}

bool Target::idle() {
	if (d.lost) return true;
	// 取图后录制或提交失败时，消费已安排的信号。只有提交成功才登记待回收 Fence。
	for (auto& slot : slots) {
		if (!slot.acquiring) continue;
		consume(slot);
	}
	collect();
	return completed == lastSubmit && std::ranges::none_of(slots, [](const auto& slot) { return slot.pending; })
		&& retired.empty() && (!active || active->done());
}

// 仅在未发布的构造失败、调度器确认 idle 或设备丢失后析构。
Target::~Target() {
	active.reset();
	retired.clear();
	for (auto& slot : slots) {
		vkDestroyCommandPool(d.handle, slot.pool, nullptr);
		vkDestroySemaphore(d.handle, slot.acquired, nullptr);
		vkDestroyFence(d.handle, slot.fence, nullptr);
		slot.resources.clear();
	}
	recorder.reset();
	vkDestroyRenderPass(d.handle, pass, nullptr);
}

} // namespace mkui_native
