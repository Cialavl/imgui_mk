#include "frame_stats.h"
#include "vulkan_private.h"
#include <cmath>

namespace mkui_native {
namespace {

constexpr uint32_t vertexShader[] =
#include "ui.vert.inc"
;
constexpr uint32_t fragmentShader[] =
#include "ui.frag.inc"
;

struct Buffer {
	Device& d;
	VkBuffer buffer{};
	VkDeviceMemory memory{};
	VkDeviceSize capacity{};
	void* data{};

	explicit Buffer(Device& device) : d(device) {}
	~Buffer() {
		if (data) vkUnmapMemory(d.handle, memory);
		vkDestroyBuffer(d.handle, buffer, nullptr);
		vkFreeMemory(d.handle, memory, nullptr);
	}
	void create(VkDeviceSize size, VkBufferUsageFlags usage) {
		VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
		info.size = capacity = size;
		info.usage = usage;
		check(vkCreateBuffer(d.handle, &info, nullptr, &buffer));
		VkMemoryRequirements req{};
		vkGetBufferMemoryRequirements(d.handle, buffer, &req);
		VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
		alloc.allocationSize = req.size;
		alloc.memoryTypeIndex = d.memoryType(req.memoryTypeBits,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
		check(vkAllocateMemory(d.handle, &alloc, nullptr, &memory));
		check(vkBindBufferMemory(d.handle, buffer, memory, 0));
		check(vkMapMemory(d.handle, memory, 0, size, 0, &data));
	}
};

struct Texture {
	Device& d;
	VkDescriptorPool pool{};
	VkDescriptorSet sets[2]{};
	VkDeviceMemory memory{};
	VkImage image{};
	VkImageView view{};
	std::weak_ptr<const Pixels> version;

	explicit Texture(Device& device) : d(device) {}
	~Texture() {
		if (sets[0]) vkFreeDescriptorSets(d.handle, pool, 2, sets);
		vkDestroyImageView(d.handle, view, nullptr);
		d.calls.destroyImage(d.handle, image, nullptr);
		vkFreeMemory(d.handle, memory, nullptr);
	}

	void create(const Pixels& pixels) {
		VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		info.imageType = VK_IMAGE_TYPE_2D;
		info.format = VK_FORMAT_R8G8B8A8_UNORM;
		info.extent = {uint32_t(pixels.width), uint32_t(pixels.height), 1};
		info.mipLevels = info.arrayLayers = 1;
		info.samples = VK_SAMPLE_COUNT_1_BIT;
		info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		check(d.calls.createImage(d.handle, &info, nullptr, &image));
		VkMemoryRequirements req{};
		vkGetImageMemoryRequirements(d.handle, image, &req);
		VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
		alloc.allocationSize = req.size;
		alloc.memoryTypeIndex = d.memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		check(vkAllocateMemory(d.handle, &alloc, nullptr, &memory));
		check(vkBindImageMemory(d.handle, image, memory, 0));
		VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		vi.image = image;
		vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
		vi.format = info.format;
		vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
		check(vkCreateImageView(d.handle, &vi, nullptr, &view));
	}

	void upload(Slot& slot, const Pixels& pixels, Buffer& staging, bool patch) {
		const auto rect = pixels.dirty;
		const int x = patch ? rect.x : 0, y = patch ? rect.y : 0;
		const int w = patch ? rect.w : pixels.width, h = patch ? rect.h : pixels.height;
		if (patch) {
			for (int row = 0; row < h; ++row) {
				auto offset = std::size_t(row + y) * pixels.width + x;
				std::memcpy(static_cast<char*>(staging.data) + std::size_t(row) * w * 4,
					pixels.rgba.data() + offset * 4, std::size_t(w) * 4);
			}
		} else std::memcpy(staging.data, pixels.rgba.data(), pixels.rgba.size());
		VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
		barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.image = image;
		barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
		if (patch) {
			barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
			barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
		}
		barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		vkCmdPipelineBarrier(slot.cmd, patch ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
			VK_PIPELINE_STAGE_TRANSFER_BIT,
			0, 0, nullptr, 0, nullptr, 1, &barrier);
		VkBufferImageCopy copy{};
		copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
		copy.imageOffset = {x, y, 0};
		copy.imageExtent = {uint32_t(w), uint32_t(h), 1};
		vkCmdCopyBufferToImage(slot.cmd, staging.buffer, image, barrier.newLayout, 1, &copy);
		barrier.oldLayout = barrier.newLayout;
		barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		barrier.srcAccessMask = barrier.dstAccessMask;
		barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
		vkCmdPipelineBarrier(slot.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
			0, 0, nullptr, 0, nullptr, 1, &barrier);
	}
};

} // namespace

struct UiPipeline {
	Device& d;
	VkSampler samplers[2]{};
	VkDescriptorSetLayout setLayout{};
	VkPipelineLayout layout{};
	VkPipeline pipeline{};
	VkShaderModule modules[2]{};

	explicit UiPipeline(Device& device) : d(device) {}
	~UiPipeline() {
		for (auto shader : modules) vkDestroyShaderModule(d.handle, shader, nullptr);
		vkDestroyPipeline(d.handle, pipeline, nullptr);
		vkDestroyPipelineLayout(d.handle, layout, nullptr);
		vkDestroyDescriptorSetLayout(d.handle, setLayout, nullptr);
		for (auto sampler : samplers) vkDestroySampler(d.handle, sampler, nullptr);
	}

	void init(VkRenderPass pass) {
		for (int i = 0; i < 2; ++i) {
			VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
			info.magFilter = info.minFilter = i ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
			info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
			check(vkCreateSampler(d.handle, &info, nullptr, &samplers[i]));
		}
		VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT};
		VkDescriptorSetLayoutCreateInfo si{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
		si.bindingCount = 1;
		si.pBindings = &binding;
		check(vkCreateDescriptorSetLayout(d.handle, &si, nullptr, &setLayout));
		VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT, 0, 4 * sizeof(float)};
		VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		pl.setLayoutCount = pl.pushConstantRangeCount = 1;
		pl.pSetLayouts = &setLayout;
		pl.pPushConstantRanges = &range;
		check(vkCreatePipelineLayout(d.handle, &pl, nullptr, &layout));
		createPipeline(pass);
	}

	void createPipeline(VkRenderPass pass) {
		VkPipelineShaderStageCreateInfo stages[2]{};
		for (int i = 0; i < 2; ++i) {
			VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
			info.codeSize = i ? sizeof(fragmentShader) : sizeof(vertexShader);
			info.pCode = i ? fragmentShader : vertexShader;
			check(vkCreateShaderModule(d.handle, &info, nullptr, &modules[i]));
			stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
			stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
			stages[i].module = modules[i];
			stages[i].pName = "main";
		}
		VkVertexInputBindingDescription binding{0, sizeof(ImDrawVert), VK_VERTEX_INPUT_RATE_VERTEX};
		VkVertexInputAttributeDescription attributes[]{
			{0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(ImDrawVert, pos)},
			{1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(ImDrawVert, uv)},
			{2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(ImDrawVert, col)}
		};
		VkPipelineVertexInputStateCreateInfo vertex{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
		vertex.vertexBindingDescriptionCount = 1;
		vertex.pVertexBindingDescriptions = &binding;
		vertex.vertexAttributeDescriptionCount = 3;
		vertex.pVertexAttributeDescriptions = attributes;
		VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
		assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		VkPipelineViewportStateCreateInfo view{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
		view.viewportCount = view.scissorCount = 1;
		VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
		raster.lineWidth = 1;
		VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
		samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
		VkPipelineColorBlendAttachmentState color{};
		color.blendEnable = VK_TRUE;
		color.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		color.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		color.dstColorBlendFactor = color.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		color.colorWriteMask = 0xf;
		VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
		blend.attachmentCount = 1;
		blend.pAttachments = &color;
		VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
		VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
		dynamic.dynamicStateCount = 2;
		dynamic.pDynamicStates = states;
		VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
		info.stageCount = 2;
		info.pStages = stages;
		info.pVertexInputState = &vertex;
		info.pInputAssemblyState = &assembly;
		info.pViewportState = &view;
		info.pRasterizationState = &raster;
		info.pMultisampleState = &samples;
		info.pColorBlendState = &blend;
		info.pDynamicState = &dynamic;
		info.layout = layout;
		info.renderPass = pass;
		check(vkCreateGraphicsPipelines(d.handle, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline));
	}
};

namespace {
class VulkanRecorder final : public Recorder {
	Device& d;
	const UiPipeline& program;
	VkDescriptorPool pool{};
	std::unordered_map<uint64_t, std::shared_ptr<Texture>> textures;
	std::unordered_map<VkCommandBuffer, std::unique_ptr<Buffer>> geometry;

	// 每个录制槽缓存一个不超过 1 MiB 的传输缓冲。同帧多次上传不能复写它。
	std::unordered_map<VkCommandBuffer, std::shared_ptr<Buffer>> staging;

	void transfer(Slot& slot, const std::shared_ptr<Texture>& texture, const std::shared_ptr<const Pixels>& pixels, bool patch) {
		const auto bytes = patch ? std::size_t(pixels->dirty.w) * pixels->dirty.h * 4 : pixels->rgba.size();
		auto& cached = staging[slot.cmd];
		std::shared_ptr<Buffer> buffer;
		if (cached.use_count() == 1 && cached->capacity >= bytes) buffer = cached;
		else {
			buffer = std::make_shared<Buffer>(d);
			buffer->create(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
			if (bytes <= 1024 * 1024 && cached.use_count() <= 1) cached = buffer;
		}
		texture->version = pixels;
		slot.resources.push_back(texture);
		slot.resources.push_back(buffer);
		texture->upload(slot, *pixels, *buffer, patch);
		if (d.stats) frameStat(stderr, "[mkui] upload=%zu patch=%d\n", bytes, int(patch));
	}

	void prepareTexture(Slot& slot, const std::shared_ptr<const Pixels>& pixels) {
		auto& texture = textures[pixels->version];
		if (texture) return;
		texture = std::make_shared<Texture>(d);
		texture->create(*pixels);
		transfer(slot, texture, pixels, false);
		texture->pool = pool;
		VkDescriptorSetLayout layouts[]{program.setLayout, program.setLayout};
		VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		alloc.descriptorPool = pool;
		alloc.descriptorSetCount = 2;
		alloc.pSetLayouts = layouts;
		check(vkAllocateDescriptorSets(d.handle, &alloc, texture->sets));
		for (int i = 0; i < 2; ++i) {
			VkDescriptorImageInfo image{program.samplers[i], texture->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
			VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
			write.dstSet = texture->sets[i];
			write.descriptorCount = 1;
			write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			write.pImageInfo = &image;
			vkUpdateDescriptorSets(d.handle, 1, &write, 0, nullptr);
		}
	}

public:
	explicit VulkanRecorder(const UiPipeline& shared) : d(shared.d), program(shared) {
		VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4096};
		VkDescriptorPoolCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
		ci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
		ci.maxSets = size.descriptorCount;
		ci.poolSizeCount = 1;
		ci.pPoolSizes = &size;
		check(vkCreateDescriptorPool(d.handle, &ci, nullptr, &pool));
	}
	~VulkanRecorder() override {
		textures.clear();
		vkDestroyDescriptorPool(d.handle, pool, nullptr);
	}

	void prepare(Slot& slot, const FramePacket& frame) override {
		// 快照可被替换。只在直接前版仍驻留、无快照和在途帧引用时原位更新。
		for (const auto& cmd : frame.commands) {
			const auto& pixels = cmd.texture;
			if (!pixels || !pixels->previous) continue;
			auto old = textures.find(pixels->previous);
			if (old == textures.end() || old->second.use_count() != 1 || !old->second->version.expired()) continue;
			auto node = textures.extract(old);
			node.key() = pixels->version;
			transfer(slot, node.mapped(), pixels, true);
			textures.insert(std::move(node));
		}
		std::erase_if(textures, [](auto& entry) { return entry.second->version.expired(); });
		if (frame.vertices.empty()) return;
		auto& buffer = geometry[slot.cmd];
		const auto vertices = frame.vertices.size() * sizeof(ImDrawVert);
		const auto indices = frame.indices.size() * sizeof(ImDrawIdx);
		if (!buffer || buffer->capacity < vertices + indices) {
			buffer = std::make_unique<Buffer>(d);
			buffer->create(vertices + indices + 16384, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
		}
		std::memcpy(buffer->data, frame.vertices.data(), vertices);
		std::memcpy(static_cast<char*>(buffer->data) + vertices, frame.indices.data(), indices);
		for (auto& cmd : frame.commands) if (cmd.texture) prepareTexture(slot, cmd.texture);
	}

	void draw(Slot& slot, const FramePacket& frame, VkExtent2D extent) override {
		if (frame.vertices.empty()) return;
		auto cmd = slot.cmd;
		auto buffer = geometry.at(cmd)->buffer;
		int sampler = 0;
		auto bind = [&] {
			sampler = 0;
			vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, program.pipeline);
			VkViewport viewport{0, 0, float(extent.width), float(extent.height), 0, 1};
			vkCmdSetViewport(cmd, 0, 1, &viewport);
			const float sx = 2 / frame.size.x, sy = 2 / frame.size.y;
			float transform[]{sx, sy, -1 - frame.origin.x * sx, -1 - frame.origin.y * sy};
			vkCmdPushConstants(cmd, program.layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(transform), transform);
			VkDeviceSize offset = 0;
			vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &offset);
			vkCmdBindIndexBuffer(cmd, buffer, frame.vertices.size() * sizeof(ImDrawVert),
				sizeof(ImDrawIdx) == 2 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
		};
		bind();
		for (auto& draw : frame.commands) {
			if (draw.kind == Draw::Reset) { bind(); continue; }
			if (draw.kind != Draw::Elements) { sampler = draw.kind == Draw::Nearest; continue; }
			const float x = std::max(0.f, (draw.clip.x - frame.origin.x) * frame.scale.x);
			const float y = std::max(0.f, (draw.clip.y - frame.origin.y) * frame.scale.y);
			const float r = std::min(float(extent.width), (draw.clip.z - frame.origin.x) * frame.scale.x);
			const float b = std::min(float(extent.height), (draw.clip.w - frame.origin.y) * frame.scale.y);
			if (x >= r || y >= b) continue;
			VkRect2D clip{{int32_t(x), int32_t(y)}, {uint32_t(std::ceil(r)) - uint32_t(x), uint32_t(std::ceil(b)) - uint32_t(y)}};
			vkCmdSetScissor(cmd, 0, 1, &clip);
			auto& texture = textures.at(draw.texture->version);
			slot.resources.push_back(texture);
			vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, program.layout, 0, 1, &texture->sets[sampler], 0, nullptr);
			vkCmdDrawIndexed(cmd, draw.count, 1, draw.index, int32_t(draw.vertex), 0);
		}
	}
};
} // namespace

std::unique_ptr<Recorder> createRecorder(Device& d, VkRenderPass pass, VkFormat format) {
	// 同步建窗与异步准备可能并发查表。管线创建后只读，由设备持有到最后一个宿主退出。
	std::shared_ptr<UiPipeline> program;
	{
		std::lock_guard lock(d.pipelineMutex);
		auto& shared = d.pipelines[format];
		if (!shared) {
			auto pipeline = std::make_shared<UiPipeline>(d);
			pipeline->init(pass);
			shared = std::move(pipeline);
		}
		program = shared;
	}
	return std::make_unique<VulkanRecorder>(*program);
}
} // namespace mkui_native
