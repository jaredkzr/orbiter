// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "StarBins.h"
#include "GalaxySky.h"
#include "StarField.h"
#include <algorithm>
#include <cmath>
#include "lens_stars.comp.h"

bool StarBins::Init (vkc::Context *c, GalaxySky *g, StarField *s)
{
	ctx = c, sky = g, starField = s;
	if (!g || !s || !s->Ready ()) return false; // (the buffers only: whoever draws has them bound)
	VkDescriptorSetLayoutBinding b[4];
	for (uint32_t i = 0; i < 4; i++) b[i] = { i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	lci.bindingCount = 4, lci.pBindings = b;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &layout));
	const VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4 };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = 1, pci.poolSizeCount = 1, pci.pPoolSizes = &ps;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool, dai.descriptorSetCount = 1, dai.pSetLayouts = &layout;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &set));
	VkDescriptorSetLayout sets[2] = { starField->DrawLayout (), layout };
	VkPushConstantRange pcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 8 * sizeof(float) };
	VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	plci.setLayoutCount = 2, plci.pSetLayouts = sets;
	plci.pushConstantRangeCount = 1, plci.pPushConstantRanges = &pcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &pl));
	VkShaderModule cs = ctx->CreateShaderModule (spv_lens_stars_comp, spv_lens_stars_comp_size);
	VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
	cpi.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, cs, "main" };
	cpi.layout = pl;
	VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &cpi, nullptr, &pipe));
	vkDestroyShaderModule (ctx->device, cs, nullptr);
	return true;
}

void StarBins::Shutdown ()
{
	if (!ctx) return;
	Free ();
	if (pipe) vkDestroyPipeline (ctx->device, pipe, nullptr);
	if (pl) vkDestroyPipelineLayout (ctx->device, pl, nullptr);
	if (pool) vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	if (layout) vkDestroyDescriptorSetLayout (ctx->device, layout, nullptr);
	set = VK_NULL_HANDLE, pipe = VK_NULL_HANDLE, pl = VK_NULL_HANDLE, pool = VK_NULL_HANDLE, layout = VK_NULL_HANDLE;
	ctx = nullptr;
}

void StarBins::Free ()
{
	for (vkc::Buffer &b : buf) if (b.buffer) ctx->DestroyBuffer (b);
	done.there = false;
}

void StarBins::Ensure ()
{
	if (!ctx || buf[0].buffer) return;
	const VkBufferUsageFlags su = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	const VkDeviceSize size[4] = { (VkDeviceSize)NCELL * 4, ((VkDeviceSize)NCELL + 1) * 4, (VkDeviceSize)CAP * 16, (VkDeviceSize)CAP * 16 };
	VkDescriptorBufferInfo bi[4];
	VkWriteDescriptorSet wr[4]{};
	for (uint32_t i = 0; i < 4; i++) {
		buf[i] = ctx->CreateBuffer (size[i], su, false);
		bi[i] = { buf[i].buffer, 0, VK_WHOLE_SIZE };
		wr[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, wr[i].descriptorCount = 1, wr[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		wr[i].dstSet = set, wr[i].dstBinding = i, wr[i].pBufferInfo = &bi[i];
	}
	if (set) vkUpdateDescriptorSets (ctx->device, 4, wr, 0, nullptr);
	ctx->EndTarget ();
	VkCommandBuffer cmd = ctx->Cmd ();
	for (int i = 0; i < 2; i++) vkCmdFillBuffer (cmd, buf[i].buffer, 0, VK_WHOLE_SIZE, 0);
	VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	mb.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT, mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	mb.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, mb.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
	VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dep.memoryBarrierCount = 1, dep.pMemoryBarriers = &mb;
	vkCmdPipelineBarrier2 (cmd, &dep);
}

void StarBins::Bin (VkCommandBuffer cmd)
{
	Ensure ();
	const galactic::Observer &o = starField->CurObserver ();
	const float limit = std::min (starField->Limit (), sky->ShownLimit ());
	const double years = starField->YearsNow ();
	// (the nearest star turns by less than a hundredth of a pixel meanwhile)
	if (done.there && done.serial == starField->Serial () && std::fabs (done.limit - limit) < 0.02f && std::fabs (years - done.years) < 0.02 &&
		std::hypot (o.pos[0] - done.pos[0], o.pos[1] - done.pos[1], o.pos[2] - done.pos[2]) < 2e-6) return;
	done.there = true, done.serial = starField->Serial (), done.limit = limit, done.years = years;
	for (int k = 0; k < 3; k++) done.pos[k] = o.pos[k];
	auto barrier = [&](VkPipelineStageFlags2 src, VkAccessFlags2 sa, VkPipelineStageFlags2 dst, VkAccessFlags2 da) {
		VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
		mb.srcStageMask = src, mb.srcAccessMask = sa, mb.dstStageMask = dst, mb.dstAccessMask = da;
		VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		dep.memoryBarrierCount = 1, dep.pMemoryBarriers = &mb;
		vkCmdPipelineBarrier2 (cmd, &dep);
	};
	const VkPipelineStageFlags2 CS = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
	const VkAccessFlags2 RW = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
	// (after the last frame's sky read the bins, the star field's selection wrote its list)
	barrier (VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | CS, VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
		CS, RW);
	struct { float obs[4]; float misc[4]; } p{};
	for (int i = 0; i < 3; i++) p.obs[i] = (float)o.pos[i];
	p.obs[3] = limit;
	p.misc[0] = (float)years, p.misc[2] = (float)CAP;
	const VkDescriptorSet sets[2] = { starField->DrawSet (), set };
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 2, sets, 0, nullptr);
	for (int mode = 0; mode < 3; mode++) {
		p.misc[1] = (float)mode;
		vkCmdPushConstants (cmd, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof (p), &p);
		vkCmdDispatch (cmd, mode == 1 ? 1 : (CAP + 255) / 256, 1, 1);
		barrier (CS, RW, CS | (mode == 2 ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : 0), RW);
	}
}
