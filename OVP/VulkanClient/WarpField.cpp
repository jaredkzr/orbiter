// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "WarpField.h"
#include <algorithm>
#include <cmath>
#include "plasma_vol.vert.h"
#include "warp_field.frag.h"
#include "warp_seat.frag.h"

namespace {
	struct DrawPC { float toField[16], shape[4], box[4], look[4], misc[4]; }; // (warp_field.frag; the box as plasma_vol.vert draws it)
	static_assert (sizeof (DrawPC) <= 128, "push constants");
	constexpr float HALF = 3.4f, AFT = -9.0f, AHEAD = 7.0f; // the box [sizes]
	constexpr float SEAT_HALF = 9.0f, SEAT_AFT = -14.0f, SEAT_AHEAD = 70.0f, SEAT_RUN = 3.0f; // from within; how much faster they run

	// subtle, medium, strong: the light bent [pixels at 1440 lines], the rim's light, the threads' (of white), their number
	const struct { float bend, rim, thread, many; } LOOK[3] = { { 7.0f, 0.10f, 0.10f, 0.06f }, { 14.0f, 0.26f, 0.24f, 0.10f }, { 26.0f, 0.60f, 0.60f, 0.17f } };
	// from within: the threads' width [of the view's height], the light round the course, the threads' (of white), their number
	const struct { float wide, glow, thread, many; } SEAT[3] = { { 0.0011f, 0.010f, 0.17f, 0.11f }, { 0.0014f, 0.022f, 0.38f, 0.20f }, { 0.0019f, 0.050f, 0.85f, 0.32f } };
}

bool WarpFieldRenderer::Init (vkc::Context *c, VkDescriptorSetLayout frameLayout)
{
	ctx = c;
	if (ctx->sceneSamples != VK_SAMPLE_COUNT_1_BIT) return false;

	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &linearClamp));
	sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &nearestClamp));

	const VkDescriptorType CI = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	const VkDescriptorSetLayoutBinding b[2] = { { 0, CI, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr }, { 1, CI, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr } };
	VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	lci.bindingCount = 2, lci.pBindings = b;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &setLayout));
	const VkDescriptorPoolSize psz{ CI, 2 };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = 1, pci.poolSizeCount = 1, pci.pPoolSizes = &psz;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool, dai.descriptorSetCount = 1, dai.pSetLayouts = &setLayout;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &set));

	const VkDescriptorSetLayout sl[2] = { frameLayout, setLayout };
	const VkPushConstantRange r{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof (DrawPC) };
	VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	pl.setLayoutCount = 2, pl.pSetLayouts = sl, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &r;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &pl, nullptr, &layout));

	VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
	ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
	vps.viewportCount = 1, vps.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
	rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
	VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
	ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	const VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
	dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
	// the scene replaced by its bent copy with the light on it; the reactive mask: the larger
	VkPipelineColorBlendAttachmentState att[2]{};
	att[0].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
	att[1].blendEnable = VK_TRUE, att[1].colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
	att[1].srcColorBlendFactor = att[1].dstColorBlendFactor = att[1].srcAlphaBlendFactor = att[1].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	att[1].colorBlendOp = att[1].alphaBlendOp = VK_BLEND_OP_MAX;
	VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
	cb.attachmentCount = 2, cb.pAttachments = att;
	const VkFormat fmt[2] = { ctx->sceneFormat, VK_FORMAT_R8_UNORM }; // (Scene::REACTIVE_FORMAT)
	VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
	rci.colorAttachmentCount = 2, rci.pColorAttachmentFormats = fmt, rci.depthAttachmentFormat = ctx->depthFormat;
	const VkShaderModule m[3] = { ctx->CreateShaderModule (spv_plasma_vol_vert, spv_plasma_vol_vert_size),
		ctx->CreateShaderModule (spv_warp_field_frag, spv_warp_field_frag_size), ctx->CreateShaderModule (spv_warp_seat_frag, spv_warp_seat_frag_size) };
	VkPipelineShaderStageCreateInfo st[2] = {
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, m[0], "main" },
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, m[1], "main" } };
	VkGraphicsPipelineCreateInfo g{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
	g.pNext = &rci, g.stageCount = 2, g.pStages = st, g.pVertexInputState = &vi, g.pInputAssemblyState = &ia;
	g.pViewportState = &vps, g.pRasterizationState = &rs, g.pMultisampleState = &ms, g.pDepthStencilState = &ds;
	g.pColorBlendState = &cb, g.pDynamicState = &dy, g.layout = layout;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &g, nullptr, &pipe));
	// (from within: added to the scene)
	st[1].module = m[2], att[0].blendEnable = VK_TRUE, att[0].colorBlendOp = att[0].alphaBlendOp = VK_BLEND_OP_ADD;
	att[0].srcColorBlendFactor = att[0].dstColorBlendFactor = att[0].srcAlphaBlendFactor = att[0].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &g, nullptr, &seat));
	for (VkShaderModule x : m) vkDestroyShaderModule (ctx->device, x, nullptr);
	return true;
}

void WarpFieldRenderer::Shutdown ()
{
	if (!ctx) return;
	FreeImages ();
	for (VkPipeline *p : { &pipe, &seat }) if (*p) vkDestroyPipeline (ctx->device, *p, nullptr), *p = VK_NULL_HANDLE;
	if (layout) vkDestroyPipelineLayout (ctx->device, layout, nullptr);
	if (setLayout) vkDestroyDescriptorSetLayout (ctx->device, setLayout, nullptr);
	if (pool) vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	for (VkSampler s : { linearClamp, nearestClamp }) if (s) vkDestroySampler (ctx->device, s, nullptr);
	ctx = nullptr;
}

void WarpFieldRenderer::FreeImages ()
{
	ready = false;
	if (!source.image) return;
	ctx->WaitIdle ();
	ctx->DestroyImage (source);
}

void WarpFieldRenderer::CreateImages ()
{
	FreeImages ();
	const VkExtent2D e = ctx->RenderExtent ();
	VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	ici.imageType = VK_IMAGE_TYPE_2D, ici.format = ctx->sceneFormat, ici.extent = { e.width, e.height, 1 };
	ici.mipLevels = 1, ici.arrayLayers = 1, ici.samples = VK_SAMPLE_COUNT_1_BIT, ici.tiling = VK_IMAGE_TILING_OPTIMAL;
	ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &source.image, &source.alloc, nullptr));
	VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	vci.image = source.image, vci.viewType = VK_IMAGE_VIEW_TYPE_2D, vci.format = ctx->sceneFormat;
	vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &source.view));
	gen = ctx->SwapchainGeneration ();
}

void WarpFieldRenderer::SetPrepass (VkImageView prepass)
{
	if (!pipe) return;
	if (!level) { FreeImages (); wanted = outside = false; return; } // (turned off: its memory back)
	if (!wanted) return;
	const bool resized = gen != ctx->SwapchainGeneration (), anew = outside && (resized || !source.image);
	if (!resized && !anew && prepass == prepassView && ready) return; // (resized: a new view, though it may have the old one's handle)
	if (anew) CreateImages ();
	else ctx->WaitIdle (), gen = ctx->SwapchainGeneration (); // (the set may be in use)
	prepassView = prepass;
	if (!prepassView) { ready = false; return; }
	const VkImageLayout R = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	const VkDescriptorImageInfo ii[2] = { { nearestClamp, prepassView, R }, { linearClamp, source.view, R } };
	VkWriteDescriptorSet w[2]{};
	const uint32_t N = source.image ? 2 : 1; // (from within the ship no copy is read: warp_seat.frag)
	for (uint32_t i = 0; i < N; i++) {
		w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, w[i].dstSet = set, w[i].dstBinding = i, w[i].descriptorCount = 1;
		w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[i].pImageInfo = &ii[i];
	}
	vkUpdateDescriptorSets (ctx->device, N, w, 0, nullptr);
	ready = true;
}

void WarpFieldRenderer::Begin (VkDescriptorSet fs, double simt, float wh)
{
	frameSet = fs, white = wh, prepared = false;
	ships.clear ();
	step = std::clamp (simt - lastSimT, 0.0, 0.1); // (the threads run by the flight's time, in fast time no faster than they can be followed)
	lastSimT = simt;
}

void WarpFieldRenderer::Add (double strength, double speed, double size, const VECTOR3 &centre, const VECTOR3 &dir, const VECTOR3 &ref, bool inside)
{
	if (!On () || strength < 0.005 || !(size > 0.0)) return;
	wanted = true, outside |= !inside; // (the image: made at the next frame's start)
	if (!ready || (!inside && !source.image) || ships.size () >= 4) return;
	const double dist = length (centre);
	if (size < 0.004 * dist) return;
	// (faster by each power of ten, from 1.5 sizes a second by a planet to some 6 between the worlds)
	if (ships.empty ()) run = std::fmod (run + step * (1.5 + 0.9 * std::max (0.0, std::log10 (std::max (speed, 1.0)) - 5.0)), 7200.0);
	Ship s;
	s.strength = strength, s.run = run, s.size = size, s.dist = dist, s.inside = inside;
	const VECTOR3 e3 = unit (dir);
	VECTOR3 e1 = crossp (e3, ref);
	if (length (e1) < 1e-3) e1 = crossp (e3, std::fabs (e3.x) < 0.7 ? _V(1, 0, 0) : _V(0, 1, 0)); // (its up along the course)
	e1 = unit (e1);
	const VECTOR3 e2 = crossp (e3, e1);
	const MATRIX3 R = _M (e1.x, e1.y, e1.z, e2.x, e2.y, e2.z, e3.x, e3.y, e3.z);
	const double k = 1.0 / size;
	s.toField = Mat4::Scale (k, k, k) * Mat4::FromRotTrans (R, -mul (R, centre));
	ships.push_back (s);
}

void WarpFieldRenderer::Prepare ()
{
	if (!Pending ()) return;
	std::sort (ships.begin (), ships.end (), [](const Ship &a, const Ship &b) { return a.dist > b.dist; });
	VkCommandBuffer cmd = ctx->Cmd ();
	const VkImage scene = ctx->SceneImage ();
	const VkExtent2D e = ctx->RenderExtent ();
	const VkPipelineStageFlags2 ALL = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, TR = VK_PIPELINE_STAGE_2_TRANSFER_BIT, FS = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
	const VkAccessFlags2 RD = VK_ACCESS_2_SHADER_READ_BIT;
	const VkImageLayout RO = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, SRC = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, DST = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	const VkImageAspectFlags C = VK_IMAGE_ASPECT_COLOR_BIT;
	vkc::ImageBarrier (cmd, scene, C, RO, SRC, ALL, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | RD, TR, VK_ACCESS_2_TRANSFER_READ_BIT);
	vkc::ImageBarrier (cmd, source.image, C, VK_IMAGE_LAYOUT_UNDEFINED, DST, FS, RD, TR, VK_ACCESS_2_TRANSFER_WRITE_BIT);
	VkImageCopy cp{};
	cp.srcSubresource = cp.dstSubresource = { C, 0, 0, 1 };
	cp.extent = { e.width, e.height, 1 };
	vkCmdCopyImage (cmd, scene, SRC, source.image, DST, 1, &cp);
	vkc::ImageBarrier (cmd, scene, C, SRC, RO, TR, VK_ACCESS_2_TRANSFER_READ_BIT, ALL, RD);
	vkc::ImageBarrier (cmd, source.image, C, DST, RO, TR, VK_ACCESS_2_TRANSFER_WRITE_BIT, FS, RD);
	prepared = true;
}

void WarpFieldRenderer::Draw ()
{
	if (ships.empty ()) return;
	VkCommandBuffer cmd = ctx->Cmd ();
	const VkDescriptorSet sets[2] = { frameSet, set };
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, sets, 0, nullptr);
	const auto &L = LOOK[std::clamp (level, 1, 3) - 1];
	const auto &S = SEAT[std::clamp (level, 1, 3) - 1];
	for (const Ship &s : ships) {
		if (!s.inside && !prepared) continue;
		DrawPC p{};
		s.toField.ToFloat (p.toField);
		const float k = (float)s.strength;
		p.shape[0] = 1.12f, p.shape[1] = 1.45f, p.shape[2] = (float)s.size, p.shape[3] = HALF; // (the shell across, along)
		p.box[0] = AFT, p.box[2] = AHEAD, p.box[3] = (float)s.run;
		p.look[0] = L.bend * ctx->RenderExtent ().height / 1440.0f * k;
		p.look[1] = L.rim * white * k, p.look[2] = L.thread * white * k, p.look[3] = L.many;
		if (s.inside) {
			p.shape[3] = SEAT_HALF, p.box[0] = SEAT_AFT, p.box[2] = SEAT_AHEAD, p.box[3] *= SEAT_RUN;
			p.look[0] = S.wide, p.look[1] = S.glow * white * k, p.look[2] = S.thread * white * k, p.look[3] = S.many;
		}
		vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, s.inside ? seat : pipe);
		vkCmdPushConstants (cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof (p), &p);
		vkCmdDraw (cmd, 36, 1, 0, 0);
	}
	ctx->GpuMark ("warp field");
}
