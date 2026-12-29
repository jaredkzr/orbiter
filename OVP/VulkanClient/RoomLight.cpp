// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "RoomLight.h"
#include "room_trace.comp.h"

void RoomLight::Init (vkc::Context *c)
{
	ctx = c;
	VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	ici.imageType = VK_IMAGE_TYPE_2D;
	ici.format = VK_FORMAT_R32_SFLOAT;
	ici.extent = { SIZE, SIZE, 1 };
	ici.mipLevels = 1;
	ici.arrayLayers = LAYERS;
	ici.samples = VK_SAMPLE_COUNT_1_BIT;
	ici.tiling = VK_IMAGE_TILING_OPTIMAL;
	ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &map.image, &map.alloc, nullptr));
	VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	vci.image = map.image;
	vci.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
	vci.format = ici.format;
	vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, LAYERS };
	VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &map.view));
	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &sampler));
	// (in general layout for good; no light until the first frame's rays)
	ctx->ImmediateSubmit ([this](VkCommandBuffer cmd) {
		VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
		b.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
		b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
		b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
		b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		b.image = map.image;
		b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, LAYERS };
		VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		dep.imageMemoryBarrierCount = 1;
		dep.pImageMemoryBarriers = &b;
		vkCmdPipelineBarrier2 (cmd, &dep);
		VkClearColorValue none{};
		vkCmdClearColorImage (cmd, map.image, VK_IMAGE_LAYOUT_GENERAL, &none, 1, &b.subresourceRange);
		b.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
		b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
		b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
		b.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
		b.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
		vkCmdPipelineBarrier2 (cmd, &dep);
	});
}

void RoomLight::InitRT (VkDescriptorSetLayout frame, VkDescriptorSetLayout rtScene, VkDescriptorSetLayout rtTex)
{
	VkDescriptorSetLayoutBinding b{ 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	lci.bindingCount = 1;
	lci.pBindings = &b;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &setLayout));
	VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1 };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = 1;
	pci.poolSizeCount = 1;
	pci.pPoolSizes = &ps;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool;
	dai.descriptorSetCount = 1;
	dai.pSetLayouts = &setLayout;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &set));
	VkDescriptorImageInfo dii{ VK_NULL_HANDLE, map.view, VK_IMAGE_LAYOUT_GENERAL };
	VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
	w.dstSet = set;
	w.descriptorCount = 1;
	w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
	w.pImageInfo = &dii;
	vkUpdateDescriptorSets (ctx->device, 1, &w, 0, nullptr);

	VkDescriptorSetLayout sl[4] = { setLayout, frame, rtScene, rtTex };
	VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	plci.setLayoutCount = 4;
	plci.pSetLayouts = sl;
	VkPushConstantRange pcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 2 * sizeof(int32_t) };
	plci.pushConstantRangeCount = 1;
	plci.pPushConstantRanges = &pcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &layout));
	VkShaderModule cs = ctx->CreateShaderModule (spv_room_trace_comp, spv_room_trace_comp_size);
	VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
	cpi.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, cs, "main" };
	cpi.layout = layout;
	VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &cpi, nullptr, &pipe));
	vkDestroyShaderModule (ctx->device, cs, nullptr);
}

void RoomLight::Shutdown ()
{
	if (!ctx) return;
	if (pipe) vkDestroyPipeline (ctx->device, pipe, nullptr), pipe = VK_NULL_HANDLE;
	if (layout) vkDestroyPipelineLayout (ctx->device, layout, nullptr);
	if (pool) vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	if (setLayout) vkDestroyDescriptorSetLayout (ctx->device, setLayout, nullptr);
	vkDestroySampler (ctx->device, sampler, nullptr);
	ctx->DestroyImage (map);
	ctx = nullptr;
}

void RoomLight::Begin ()
{
	for (int i = 0; i < LAMPS; i++)
		if (!(used & (1u << i))) keys[i] = 0; // (not asked for in the last frame)
	used = fresh = 0;
}

int RoomLight::Slot (uint64_t key, int light)
{
	if (!Enabled ()) return -1;
	int at = -1;
	for (int i = 0; i < LAMPS && at < 0; i++) if (keys[i] == key) at = i;
	if (light < 0) return at;
	for (int i = 0; i < LAMPS && at < 0; i++) if (!keys[i]) at = i, fresh |= 1u << i;
	if (at >= 0) keys[at] = key, lights[at] = light, used |= 1u << at;
	return at;
}

void RoomLight::Trace (VkDescriptorSet frameSet, VkDescriptorSet rtSet, VkDescriptorSet texSet)
{
	if (!Enabled () || !used) return;
	frameNo++;
	VkCommandBuffer cmd = ctx->Cmd ();
	const VkPipelineStageFlags2 CS = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, ALL = CS | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
	VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	b.srcStageMask = ALL, b.srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
	b.dstStageMask = CS, b.dstAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
	VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dep.memoryBarrierCount = 1;
	dep.pMemoryBarriers = &b;
	vkCmdPipelineBarrier2 (cmd, &dep);
	VkDescriptorSet s[4] = { set, frameSet, rtSet, texSet };
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 4, s, 0, nullptr);
	for (uint32_t i = 0; i < (uint32_t)LAMPS; i++) {
		if (!(used & (1u << i))) continue;
		for (uint32_t k = 0; k < PARTS; k++) {
			if (!(fresh & (1u << i)) && (i + k + frameNo) % PARTS) continue;
			const int32_t pc[2] = { (int32_t)(i * PARTS + k), lights[i] };
			vkCmdPushConstants (cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), pc);
			vkCmdDispatch (cmd, SIZE / 8, SIZE / 8, 1);
		}
	}
	// (the tables, from all four of each)
	b.srcStageMask = CS, b.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
	b.dstStageMask = CS, b.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
	vkCmdPipelineBarrier2 (cmd, &dep);
	for (int32_t step = -1; step >= -2; step--) {
		for (uint32_t i = 0; i < (uint32_t)LAMPS; i++) {
			if (!(used & (1u << i))) continue;
			const int32_t pc[2] = { (int32_t)i, step };
			vkCmdPushConstants (cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), pc);
			vkCmdDispatch (cmd, SIZE / 32, SIZE / 32, 1);
		}
		if (step == -1) vkCmdPipelineBarrier2 (cmd, &dep);
	}
	b.dstStageMask = ALL, b.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
	vkCmdPipelineBarrier2 (cmd, &dep);
}
