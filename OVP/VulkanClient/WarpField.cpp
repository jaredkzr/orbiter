// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "WarpField.h"
#include "AO.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "warp_table.comp.h"
#include "warp_stars.comp.h"
#include "warp_lens.vert.h"
#include "warp_lens.frag.h"
#include "warp_star.vert.h"
#include "warp_star.frag.h"

namespace {
	constexpr uint32_t TABLE_T = 256, TABLE_PSI = 128; // (warpframe.glsl WF_T, WF_PSI)
	constexpr int REST_FRAMES = 1800;                  // without a field until the memory is given back
	constexpr int WAIT_FRAMES = 600;                   // without memory until it is asked for again
	constexpr uint32_t CELLS = 2 * (TABLE_T - 1) * (TABLE_PSI - 1);

	const VkPipelineStageFlags2 CS = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, FS = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
		VS = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, TR = VK_PIPELINE_STAGE_2_TRANSFER_BIT, DI = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT,
		ALL = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	const VkAccessFlags2 RD = VK_ACCESS_2_SHADER_READ_BIT, WR = VK_ACCESS_2_SHADER_WRITE_BIT;
	const VkImageLayout RO = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, GEN = VK_IMAGE_LAYOUT_GENERAL, UNDEF = VK_IMAGE_LAYOUT_UNDEFINED,
		SRC = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, DST = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

	void MemoryBarrier (VkCommandBuffer cmd, VkPipelineStageFlags2 s, VkAccessFlags2 sa, VkPipelineStageFlags2 d, VkAccessFlags2 da)
	{
		VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
		mb.srcStageMask = s, mb.srcAccessMask = sa, mb.dstStageMask = d, mb.dstAccessMask = da;
		VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		dep.memoryBarrierCount = 1, dep.pMemoryBarriers = &mb;
		vkCmdPipelineBarrier2 (cmd, &dep);
	}
}

bool WarpFieldRenderer::Init (vkc::Context *c, GalaxySky *s, StarField *stars)
{
	ctx = c, sky = s;
	if (!sky || !sky->Ready () || ctx->sceneSamples != VK_SAMPLE_COUNT_1_BIT) return false;
	if (const char *e = getenv ("ORBITER_VK_WARP_FACE")) faceSize = (uint32_t)std::clamp (atoi (e), 128, 4096); // (tests: the pictures' size)
	if (const char *e = getenv ("ORBITER_VK_WARP_MEMORY")) most = (VkDeviceSize)std::max (atof (e), 0.0) * 1048576 + 1; // (tests: as if there were no more [MB])

	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &nearest));
	sci.magFilter = sci.minFilter = VK_FILTER_LINEAR, sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR, sci.maxLod = VK_LOD_CLAMP_NONE;
	if (ctx->deviceFeatures.samplerAnisotropy) sci.anisotropyEnable = VK_TRUE, sci.maxAnisotropy = std::min (8.0f, ctx->deviceProps.limits.maxSamplerAnisotropy);
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &aniso));

	const VkDescriptorType CI = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	const VkShaderStageFlags C = VK_SHADER_STAGE_COMPUTE_BIT, V = VK_SHADER_STAGE_VERTEX_BIT, F = VK_SHADER_STAGE_FRAGMENT_BIT;
	const VkDescriptorSetLayoutBinding bd[10] = {
		{ 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, C | V | F, nullptr }, { 1, CI, 1, C | F, nullptr }, { 2, CI, 1, F, nullptr }, { 3, CI, 1, F, nullptr },
		{ 4, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, C, nullptr }, { 5, SB, 1, C, nullptr }, { 6, SB, 1, C, nullptr }, { 7, SB, 1, C | V, nullptr }, { 8, SB, 1, C, nullptr }, { 9, CI, 1, F, nullptr } };
	VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	lci.bindingCount = 10, lci.pBindings = bd;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &setLayout));
	const VkDescriptorPoolSize ps[4] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2 }, { CI, 8 }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 }, { SB, 8 } };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = 2, pci.poolSizeCount = 4, pci.pPoolSizes = ps;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));
	const VkDescriptorSetLayout two[2] = { setLayout, setLayout };
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool, dai.descriptorSetCount = 2, dai.pSetLayouts = two;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, set));
	for (auto &u : frameBuf) u = ctx->CreateBuffer (sizeof (Frame), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
	bins.Init (ctx, sky, stars);
	CreatePipelines ();
	return true;
}

void WarpFieldRenderer::Shutdown ()
{
	if (!ctx) return;
	ctx->WaitIdle ();
	FreeImages ();
	bins.Shutdown ();
	for (auto &u : frameBuf) if (u.buffer) ctx->DestroyBuffer (u);
	for (VkPipeline *p : { &tablePipe, &starsPipe, &lensPipe, &starPipe }) if (*p) vkDestroyPipeline (ctx->device, *p, nullptr), *p = VK_NULL_HANDLE;
	for (VkPipelineLayout l : { compLayout, drawLayout }) if (l) vkDestroyPipelineLayout (ctx->device, l, nullptr);
	if (pool) vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	if (setLayout) vkDestroyDescriptorSetLayout (ctx->device, setLayout, nullptr);
	for (VkSampler s : { nearest, aniso }) if (s) vkDestroySampler (ctx->device, s, nullptr);
	ctx = nullptr;
}

void WarpFieldRenderer::CreatePipelines ()
{
	VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	pl.setLayoutCount = 1, pl.pSetLayouts = &setLayout;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &pl, nullptr, &compLayout));
	const VkDescriptorSetLayout sl[2] = { sky->DrawLayout (), setLayout };
	pl.setLayoutCount = 2, pl.pSetLayouts = sl;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &pl, nullptr, &drawLayout));

	auto compute = [&](const unsigned char *code, size_t size, VkPipeline &pipe) {
		VkShaderModule cs = ctx->CreateShaderModule (code, size);
		VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
		cpi.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, cs, "main" };
		cpi.layout = compLayout;
		VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &cpi, nullptr, &pipe));
		vkDestroyShaderModule (ctx->device, cs, nullptr);
	};
	compute (spv_warp_table_comp, spv_warp_table_comp_size, tablePipe);
	compute (spv_warp_stars_comp, spv_warp_stars_comp_size, starsPipe);

	VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
	ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
	vps.viewportCount = 1, vps.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
	rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
	VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
	ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	// (where the scene is no nearer than the depth drawn at: the sky and the bodies in it)
	VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	ds.depthTestEnable = ds.depthWriteEnable = VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_GREATER; // (written: what stood there unbent is not there, for the upscaler)
	const VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
	dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
	VkPipelineColorBlendAttachmentState att[2]{};
	att[0].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
	att[1].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
	VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
	cb.attachmentCount = 2, cb.pAttachments = att;
	const VkFormat fmt[2] = { ctx->sceneFormat, AmbientOcclusion::VELOCITY_FORMAT };
	VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
	rci.colorAttachmentCount = 2, rci.pColorAttachmentFormats = fmt, rci.depthAttachmentFormat = ctx->depthFormat;
	const VkShaderModule m[4] = { ctx->CreateShaderModule (spv_warp_lens_vert, spv_warp_lens_vert_size), ctx->CreateShaderModule (spv_warp_lens_frag, spv_warp_lens_frag_size),
		ctx->CreateShaderModule (spv_warp_star_vert, spv_warp_star_vert_size), ctx->CreateShaderModule (spv_warp_star_frag, spv_warp_star_frag_size) };
	VkPipelineShaderStageCreateInfo st[2] = {
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, m[0], "main" },
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, m[1], "main" } };
	VkGraphicsPipelineCreateInfo g{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
	g.pNext = &rci, g.stageCount = 2, g.pStages = st, g.pVertexInputState = &vi, g.pInputAssemblyState = &ia;
	g.pViewportState = &vps, g.pRasterizationState = &rs, g.pMultisampleState = &ms, g.pDepthStencilState = &ds;
	g.pColorBlendState = &cb, g.pDynamicState = &dy, g.layout = drawLayout;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &g, nullptr, &lensPipe));
	// (the stars: added, where the sky was drawn; the motion stays the sky's there)
	ds.depthWriteEnable = VK_FALSE, ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
	st[0].module = m[2], st[1].module = m[3], ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
	att[0].blendEnable = VK_TRUE, att[0].colorBlendOp = att[0].alphaBlendOp = VK_BLEND_OP_ADD, att[1].colorWriteMask = 0;
	att[0].srcColorBlendFactor = att[0].dstColorBlendFactor = att[0].srcAlphaBlendFactor = att[0].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &g, nullptr, &starPipe));
	for (VkShaderModule x : m) vkDestroyShaderModule (ctx->device, x, nullptr);
}

static VkImageCreateInfo ImageInfo (VkExtent2D e, VkFormat f, VkImageUsageFlags use, uint32_t mips = 1, uint32_t layers = 1)
{
	VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	ici.imageType = VK_IMAGE_TYPE_2D, ici.format = f, ici.extent = { e.width, e.height, 1 };
	ici.mipLevels = mips, ici.arrayLayers = layers, ici.samples = VK_SAMPLE_COUNT_1_BIT, ici.tiling = VK_IMAGE_TILING_OPTIMAL, ici.usage = use;
	return ici;
}

void WarpFieldRenderer::LogMemory () const
{
	VkDeviceSize all = bins.Bytes () + sprites.size + drawArgs.size, sharp = 0;
	auto add = [&](const vkc::Image &i, VkDeviceSize &to) {
		if (!i.image) return;
		VmaAllocationInfo info{};
		vmaGetAllocationInfo (ctx->allocator, i.alloc, &info);
		to += info.size;
	};
	for (const vkc::Image *i : { &table[0], &table[1], &face[0], &depth[0], &faces[0] }) add (*i, all);
	for (const vkc::Image *i : { &face[1], &depth[1], &faces[1] }) add (*i, sharp);
	oapiWriteLogV ("VulkanClient: the warp field's lens: %.0f MB, the picture as large as the scene (%u x %u) %.0f MB", all / 1048576.0, sharpSize.width, sharpSize.height, sharp / 1048576.0);
}

bool WarpFieldRenderer::Room (VkDeviceSize bytes) { taken += bytes; return !most || taken < most; }

// the pictures of planets (k: 0: the layers, 1: the one as large as the scene) and what they are drawn into
bool WarpFieldRenderer::CreatePictures (int k)
{
	const VkImageAspectFlags C = VK_IMAGE_ASPECT_COLOR_BIT;
	if (k) sharpSize = ctx->RenderExtent ();
	const VkExtent2D e = FaceExtent (k ? LAYERS : 0);
	const uint32_t layers = k ? 1 : LAYERS;
	faceMips[k] = 1;
	while (faceMips[k] < 6 && std::max (e.width, e.height) >> faceMips[k]) faceMips[k]++;
	const VkDeviceSize px = (VkDeviceSize)e.width * e.height;
	if (!Room (px * 12 + px * 8 * layers * 4 / 3) ||
		!ctx->TryImage (ImageInfo (e, ctx->sceneFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT), VK_IMAGE_VIEW_TYPE_2D, C, face[k]) ||
		!ctx->TryImage (ImageInfo (e, ctx->depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT), VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_DEPTH_BIT, depth[k]) ||
		!ctx->TryImage (ImageInfo (e, ctx->sceneFormat, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, faceMips[k], layers), VK_IMAGE_VIEW_TYPE_2D_ARRAY, C, faces[k])) {
		FreePictures (k);
		return false;
	}
	Clear (faces[k], faceMips[k], layers);
	generation[k]++;
	return true;
}

void WarpFieldRenderer::FreePictures (int k)
{
	for (vkc::Image *im : { &face[k], &depth[k], &faces[k] }) {
		if (im->image) ctx->DeferDestroy ([c = ctx, i = *im] () mutable { c->DestroyImage (i); });
		*im = vkc::Image ();
	}
	if (k) for (bool &r : rebind) r = true;
}

bool WarpFieldRenderer::CreateImages ()
{
	taken = 0;
	bool ok = Room ((VkDeviceSize)TABLE_T * TABLE_PSI * 32);
	for (auto &t : table) ok = ok && ctx->TryImage (ImageInfo ({ TABLE_T, TABLE_PSI }, VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT), VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_COLOR_BIT, t);
	ok = ok && Room ((VkDeviceSize)STAR_CAP * 16) && ctx->TryBuffer ((VkDeviceSize)STAR_CAP * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, sprites);
	ok = ok && ctx->TryBuffer (16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, drawArgs);
	ok = ok && (!bins.Ready () || (Room (34 << 20) && bins.Ensure ()));
	ok = ok && CreatePictures (0);
	if (!ok) { FreeImages (); return false; }

	for (int k = 0; k < 2; k++) {
		const VkDescriptorBufferInfo ub{ frameBuf[k].buffer, 0, VK_WHOLE_SIZE }, sb[4] = { { bins.Ready () ? bins.Offsets () : sprites.buffer, 0, VK_WHOLE_SIZE },
			{ bins.Ready () ? bins.Records () : sprites.buffer, 0, VK_WHOLE_SIZE }, { sprites.buffer, 0, VK_WHOLE_SIZE }, { drawArgs.buffer, 0, VK_WHOLE_SIZE } };
		const VkDescriptorImageInfo ii[4] = { { nearest, table[k].view, GEN }, { nearest, table[1 - k].view, GEN }, { aniso, faces[0].view, RO }, { VK_NULL_HANDLE, table[k].view, GEN } };
		VkWriteDescriptorSet w[9]{};
		for (uint32_t i = 0; i < 9; i++) {
			w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, w[i].dstSet = set[k], w[i].dstBinding = i, w[i].descriptorCount = 1;
			w[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : i < 4 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : i == 4 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			if (i == 0) w[i].pBufferInfo = &ub;
			else if (i < 5) w[i].pImageInfo = &ii[i - 1];
			else w[i].pBufferInfo = &sb[i - 5];
		}
		vkUpdateDescriptorSets (ctx->device, 9, w, 0, nullptr);
		rebind[k] = true;
	}
	ctx->EndTarget ();
	for (auto &t : table) vkc::ImageBarrier (ctx->Cmd (), t.image, VK_IMAGE_ASPECT_COLOR_BIT, UNDEF, GEN, ALL, 0, CS | FS, RD | WR);
	LogMemory ();
	return true;
}

void WarpFieldRenderer::FreeImages () // (the sets are written anew only after the frames that read them)
{
	for (int k = 0; k < 2; k++) FreePictures (k);
	for (auto &t : table) {
		if (t.image) ctx->DeferDestroy ([c = ctx, i = t] () mutable { c->DestroyImage (i); });
		t = vkc::Image ();
	}
	for (vkc::Buffer *b : { &sprites, &drawArgs }) {
		if (b->buffer) ctx->DeferDestroy ([c = ctx, i = *b] () mutable { c->DestroyBuffer (i); });
		*b = vkc::Buffer ();
	}
	bins.Free ();
}

void WarpFieldRenderer::Clear (const vkc::Image &im, uint32_t mips, uint32_t layers)
{
	ctx->EndTarget ();
	VkCommandBuffer cmd = ctx->Cmd ();
	VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
	b.srcStageMask = ALL, b.dstStageMask = TR, b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	b.oldLayout = UNDEF, b.newLayout = DST, b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	b.image = im.image, b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers };
	VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dep.imageMemoryBarrierCount = 1, dep.pImageMemoryBarriers = &b;
	vkCmdPipelineBarrier2 (cmd, &dep);
	const VkClearColorValue black{};
	vkCmdClearColorImage (cmd, im.image, DST, &black, 1, &b.subresourceRange);
	b.srcStageMask = TR, b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT, b.dstStageMask = ALL, b.dstAccessMask = RD, b.oldLayout = DST, b.newLayout = RO;
	vkCmdPipelineBarrier2 (cmd, &dep);
}

void WarpFieldRenderer::Rest ()
{
	if (wait > 0) wait--;
	if (!faces[0].image || ++resting < REST_FRAMES) return; // (long after the last frame that read them)
	FreeImages ();
}

WarpFieldRenderer::Frame *WarpFieldRenderer::Begin (bool sharp)
{
	resting = 0;
	if (wait > 0) { wait--; return nullptr; }
	if (!faces[0].image && !CreateImages ()) {
		oapiWriteLog ((char*)"VulkanClient: no memory for the warp field's lens: not drawn");
		wait = WAIT_FRAMES;
		return nullptr;
	}
	// the picture as large as the scene: made where there is none, or the scene has another size
	const VkExtent2D now = ctx->RenderExtent ();
	dull = sharp ? 0 : std::min (dull + 1, REST_FRAMES);
	if (Sharp () && (dull >= REST_FRAMES || now.width != sharpSize.width || now.height != sharpSize.height)) FreePictures (1);
	if (waitSharp > 0) waitSharp--;
	else if (sharp && !Sharp ()) {
		const VkDeviceSize was = taken;
		if (CreatePictures (1)) rebind[0] = rebind[1] = true, LogMemory ();
		else waitSharp = WAIT_FRAMES;
		taken = was;
	}
	cur = 1 - cur;
	if (rebind[cur]) { // (the frame that used this set is done)
		const VkDescriptorImageInfo ii{ aniso, Sharp () ? faces[1].view : faces[0].view, RO };
		VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
		w.dstSet = set[cur], w.dstBinding = 9, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w.pImageInfo = &ii;
		vkUpdateDescriptorSets (ctx->device, 1, &w, 0, nullptr);
		rebind[cur] = false;
	}
	Frame &f = *(Frame*)frameBuf[cur].mapped;
	memset (&f, 0, sizeof (f));
	return &f;
}

void WarpFieldRenderer::Trace (bool stars)
{
	ctx->EndTarget ();
	VkCommandBuffer cmd = ctx->Cmd ();
	MemoryBarrier (cmd, FS | CS, RD, CS, WR);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, compLayout, 0, 1, &set[cur], 0, nullptr);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, tablePipe);
	vkCmdDispatch (cmd, TABLE_T / 8, TABLE_PSI / 8, 1);
	MemoryBarrier (cmd, CS, WR, CS | FS, RD);
	starsOn = stars && bins.Bin (cmd);
	if (starsOn) {
		ctx->GpuMark ("warp star bins");
		const VkDrawIndirectCommand none{ 4, 0, 0, 0 };
		MemoryBarrier (cmd, DI | VS, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | RD, TR | CS, VK_ACCESS_2_TRANSFER_WRITE_BIT | WR);
		vkCmdUpdateBuffer (cmd, drawArgs.buffer, 0, sizeof (none), &none);
		MemoryBarrier (cmd, TR, VK_ACCESS_2_TRANSFER_WRITE_BIT, CS, RD | WR);
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, compLayout, 0, 1, &set[cur], 0, nullptr);
		vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, starsPipe);
		vkCmdDispatch (cmd, (CELLS + 63) / 64, 1, 1);
		MemoryBarrier (cmd, CS, WR, DI | VS, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | RD);
	}
	ctx->GpuMark ("warp rays");
}

void WarpFieldRenderer::StoreFace (int layer)
{
	ctx->EndTarget ();
	const bool big = layer == LAYERS;
	const VkExtent2D e = FaceExtent (layer);
	const uint32_t mips = faceMips[big];
	const VkImage store = faces[big].image, source = face[big].image;
	if (big) layer = 0;
	VkCommandBuffer cmd = ctx->Cmd ();
	const VkAccessFlags2 TRD = VK_ACCESS_2_TRANSFER_READ_BIT, TWR = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	auto level = [&](uint32_t mip, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 s, VkAccessFlags2 sa, VkPipelineStageFlags2 d, VkAccessFlags2 da) {
		VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
		b.srcStageMask = s, b.srcAccessMask = sa, b.dstStageMask = d, b.dstAccessMask = da, b.oldLayout = from, b.newLayout = to;
		b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		b.image = store, b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, (uint32_t)layer, 1 };
		VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		dep.imageMemoryBarrierCount = 1, dep.pImageMemoryBarriers = &b;
		vkCmdPipelineBarrier2 (cmd, &dep);
	};
	vkc::ImageBarrier (cmd, source, VK_IMAGE_ASPECT_COLOR_BIT, RO, SRC, ALL, RD, TR, TRD);
	VkImage from = source;
	for (uint32_t m = 0; m < mips; m++) {
		level (m, UNDEF, DST, ALL, RD, TR, TWR);
		auto at = [&](uint32_t n) { return VkOffset3D{ (int32_t)std::max (e.width >> n, 1u), (int32_t)std::max (e.height >> n, 1u), 1 }; };
		VkImageBlit r{};
		r.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m ? m - 1 : 0, m ? (uint32_t)layer : 0, 1 };
		r.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, (uint32_t)layer, 1 };
		r.srcOffsets[1] = at (m ? m - 1 : 0), r.dstOffsets[1] = at (m);
		vkCmdBlitImage (cmd, from, SRC, store, DST, 1, &r, m && ctx->sceneFormat == VK_FORMAT_R16G16B16A16_SFLOAT ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
		level (m, DST, SRC, TR, TWR, TR, TRD);
		from = store;
	}
	for (uint32_t m = 0; m < mips; m++) level (m, SRC, RO, TR, TRD, ALL, RD);
	vkc::ImageBarrier (cmd, source, VK_IMAGE_ASPECT_COLOR_BIT, SRC, RO, TR, TRD, ALL, RD);
}

void WarpFieldRenderer::Draw (const vkc::Target &velocity)
{
	ctx->BindSceneWithMask (velocity, nullptr, true);
	VkCommandBuffer cmd = ctx->Cmd ();
	const VkDescriptorSet sets[2] = { sky->DrawSet (), set[cur] };
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, drawLayout, 0, 2, sets, 0, nullptr);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lensPipe);
	vkCmdDraw (cmd, 3, 1, 0, 0);
	ctx->GpuMark ("warp sky");
	if (!starsOn) return;
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, starPipe);
	vkCmdDrawIndirect (cmd, drawArgs.buffer, 0, 1, 0);
	ctx->GpuMark ("warp stars");
}
