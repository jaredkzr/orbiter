// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "ShockWaves.h"
#include "VkMesh.h"
#include "OrbiterAPI.h"
#include <algorithm>
#include <cmath>
#include "plasma_flow.vert.h"
#include "plasma_flow.frag.h"
#include "plasma_vol.vert.h"
#include "shock_env.comp.h"
#include "shock.frag.h"
#include "shock_vapour.frag.h"

namespace {
	// (as shock.glsl)
	constexpr uint32_t TILE = 256, TILES_N = 2, TILES = TILES_N * TILES_N, CELLS = 32;
	constexpr float FLOW_W = 1.3f, ENV_W = 4.0f;
	constexpr VkFormat FLOW_FORMAT = VK_FORMAT_R16G16_SFLOAT, ENV_FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;
	constexpr double MIN_PX = 0.004; // a ship's size over its distance from which it is drawn

	struct FlowPC { float toFlow[16], scale[4]; };
	struct EnvPC { int32_t mode; float beta[TILES], blunt[TILES]; };
	struct DrawPC { float toFlow[16], tile[4], box[4], look[4], misc[4]; }; // (shock_ray.glsl)
	static_assert (sizeof (DrawPC) <= 128, "push constants");

	double Rise (double x, double a, double b)
	{
		x = std::clamp ((x - a) / (b - a), 0.0, 1.0);
		return x * x * (3.0 - 2.0 * x);
	}
	double Beta (double mach) { return std::sqrt (std::max (mach * mach - 1.0, 0.0)); }
}

float ShockState::ShockOf (double mach, double rho)
{
	// (the light is bent by the density's jump: with the air's density,
	// shown a little beyond that high up, gone from some 30 km)
	return (float)(Rise (mach, 1.0, 1.12) * std::pow (std::clamp (rho / 1.225, 0.0, 1.5), 0.6) * Rise (rho, 0.012, 0.08));
}

float ShockState::ConeOf (double mach, double humidity)
{
	return (float)(Rise (mach, 0.90, 0.975) * (1.0 - Rise (mach, 1.04, 1.16)) * humidity);
}

float ShockState::WingOf (double mach, double humidity, double load)
{
	return (float)(Rise (load, 3.0, 7.0) * Rise (mach, 0.25, 0.5) * (1.0 - Rise (mach, 1.3, 2.0)) * humidity);
}

bool ShockRenderer::Init (vkc::Context *c, VkDescriptorSetLayout frameLayout, VkImageView detailNoise)
{
	ctx = c, detailView = detailNoise;
	if (ctx->sceneSamples != VK_SAMPLE_COUNT_1_BIT) return false; // (as the heat shimmer)

	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	auto sampler = [&](VkFilter f, VkSamplerAddressMode m, VkSampler &s) {
		sci.magFilter = sci.minFilter = f, sci.addressModeU = sci.addressModeV = sci.addressModeW = m;
		VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &s));
	};
	sampler (VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, linearClamp);
	sampler (VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, nearestClamp);
	sampler (VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, repeatSampler);
	points = ctx->CreateBuffer ((8 * TILES + 4 * TILES * CELLS * CELLS) * sizeof (float), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);

	const VkDescriptorType CI = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SI = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	const VkShaderStageFlags CS = VK_SHADER_STAGE_COMPUTE_BIT, FS = VK_SHADER_STAGE_FRAGMENT_BIT;
	auto setLayout = [this](const std::vector<VkDescriptorSetLayoutBinding> &b) {
		VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
		lci.bindingCount = (uint32_t)b.size (), lci.pBindings = b.data ();
		VkDescriptorSetLayout l;
		VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &l));
		return l;
	};
	envSetLayout = setLayout ({ { 0, CI, 1, CS, nullptr }, { 1, SI, 1, CS, nullptr }, { 2, SB, 1, CS, nullptr } });
	drawSetLayout = setLayout ({ { 0, CI, 1, FS, nullptr }, { 1, CI, 1, FS, nullptr }, { 2, CI, 1, FS, nullptr },
		{ 3, CI, 1, FS, nullptr }, { 4, CI, 1, FS, nullptr }, { 5, SB, 1, FS, nullptr } });
	VkDescriptorPoolSize psz[3] = { { CI, 6 }, { SI, 1 }, { SB, 2 } };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = 2, pci.poolSizeCount = 3, pci.pPoolSizes = psz;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));
	VkDescriptorSetLayout sl[2] = { envSetLayout, drawSetLayout };
	VkDescriptorSet sets[2];
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool, dai.descriptorSetCount = 2, dai.pSetLayouts = sl;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, sets));
	envSet = sets[0], drawSet = sets[1];

	auto pipeLayout = [this](std::vector<VkDescriptorSetLayout> s, VkShaderStageFlags st, uint32_t size) {
		VkPushConstantRange r{ st, 0, size };
		VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		l.setLayoutCount = (uint32_t)s.size (), l.pSetLayouts = s.data ();
		l.pushConstantRangeCount = 1, l.pPushConstantRanges = &r;
		VkPipelineLayout p;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &l, nullptr, &p));
		return p;
	};
	flowLayout = pipeLayout ({}, VK_SHADER_STAGE_VERTEX_BIT, sizeof (FlowPC));
	envLayout = pipeLayout ({ envSetLayout }, CS, sizeof (EnvPC));
	drawLayout = pipeLayout ({ frameLayout, drawSetLayout }, VK_SHADER_STAGE_VERTEX_BIT | FS, sizeof (DrawPC));

	{
		VkShaderModule m = ctx->CreateShaderModule (spv_shock_env_comp, spv_shock_env_comp_size);
		VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
		cpi.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, "main" };
		cpi.layout = envLayout;
		VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &cpi, nullptr, &envPipe));
		vkDestroyShaderModule (ctx->device, m, nullptr);
	}

	// the raster passes: the flow map (MIN), the refraction (over the scene), the vapour (over it, by its cover)
	VkVertexInputBindingDescription bind{ 0, 8 * sizeof (float), VK_VERTEX_INPUT_RATE_VERTEX }; // (NTVERTEX)
	VkVertexInputAttributeDescription attr{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 };
	VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}, viNone = vi;
	vi.vertexBindingDescriptionCount = 1, vi.pVertexBindingDescriptions = &bind;
	vi.vertexAttributeDescriptionCount = 1, vi.pVertexAttributeDescriptions = &attr;
	VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
	ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
	vps.viewportCount = 1, vps.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
	rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
	VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
	ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
	dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
	auto blend = [](VkBlendFactor src, VkBlendFactor dst, VkBlendOp op, VkColorComponentFlags mask) {
		VkPipelineColorBlendAttachmentState a{};
		a.blendEnable = VK_TRUE, a.colorWriteMask = mask;
		a.srcColorBlendFactor = a.srcAlphaBlendFactor = src, a.dstColorBlendFactor = a.dstAlphaBlendFactor = dst;
		a.colorBlendOp = a.alphaBlendOp = op;
		return a;
	};
	const VkBlendFactor ONE = VK_BLEND_FACTOR_ONE;
	auto make = [&](const unsigned char *v, size_t vn, const unsigned char *f, size_t fn, const VkPipelineVertexInputStateCreateInfo &in,
		std::vector<VkPipelineColorBlendAttachmentState> att, std::vector<VkFormat> fmt, VkFormat depth, VkPipelineLayout layout) {
		VkShaderModule m[2] = { ctx->CreateShaderModule (v, vn), ctx->CreateShaderModule (f, fn) };
		VkPipelineShaderStageCreateInfo st[2] = {
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, m[0], "main" },
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, m[1], "main" } };
		VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
		cb.attachmentCount = (uint32_t)att.size (), cb.pAttachments = att.data ();
		VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
		rci.colorAttachmentCount = (uint32_t)fmt.size (), rci.pColorAttachmentFormats = fmt.data (), rci.depthAttachmentFormat = depth;
		VkGraphicsPipelineCreateInfo g{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
		g.pNext = &rci, g.stageCount = 2, g.pStages = st, g.pVertexInputState = &in, g.pInputAssemblyState = &ia;
		g.pViewportState = &vps, g.pRasterizationState = &rs, g.pMultisampleState = &ms, g.pDepthStencilState = &ds;
		g.pColorBlendState = &cb, g.pDynamicState = &dy, g.layout = layout;
		VkPipeline p;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &g, nullptr, &p));
		for (VkShaderModule x : m) vkDestroyShaderModule (ctx->device, x, nullptr);
		return p;
	};
	flowPipe = make (spv_plasma_flow_vert, spv_plasma_flow_vert_size, spv_plasma_flow_frag, spv_plasma_flow_frag_size, vi,
		{ blend (ONE, ONE, VK_BLEND_OP_MIN, 0x3) }, { FLOW_FORMAT }, VK_FORMAT_UNDEFINED, flowLayout);
	const auto mask = blend (ONE, ONE, VK_BLEND_OP_MAX, VK_COLOR_COMPONENT_R_BIT);
	const std::vector<VkFormat> scene = { ctx->sceneFormat, VK_FORMAT_R8_UNORM }; // (Scene::REACTIVE_FORMAT)
	pipe[0] = make (spv_plasma_vol_vert, spv_plasma_vol_vert_size, spv_shock_frag, spv_shock_frag_size, viNone,
		{ blend (ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_OP_ADD, 0x7), mask }, scene, ctx->depthFormat, drawLayout);
	pipe[1] = make (spv_plasma_vol_vert, spv_plasma_vol_vert_size, spv_shock_vapour_frag, spv_shock_vapour_frag_size, viNone,
		{ blend (ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, 0x7), mask }, scene, ctx->depthFormat, drawLayout);
	return true;
}

void ShockRenderer::Shutdown ()
{
	if (!ctx) return;
	FreeImages ();
	if (points.buffer) ctx->DestroyBuffer (points);
	for (VkPipeline *p : { &flowPipe, &envPipe, &pipe[0], &pipe[1] }) if (*p) vkDestroyPipeline (ctx->device, *p, nullptr), *p = VK_NULL_HANDLE;
	for (VkPipelineLayout l : { flowLayout, envLayout, drawLayout }) if (l) vkDestroyPipelineLayout (ctx->device, l, nullptr);
	for (VkDescriptorSetLayout l : { envSetLayout, drawSetLayout }) if (l) vkDestroyDescriptorSetLayout (ctx->device, l, nullptr);
	if (pool) vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	for (VkSampler s : { linearClamp, nearestClamp, repeatSampler }) if (s) vkDestroySampler (ctx->device, s, nullptr);
	ctx = nullptr;
}

vkc::Image ShockRenderer::MakeImage (VkFormat fmt, uint32_t w, uint32_t h, VkImageUsageFlags usage)
{
	vkc::Image im;
	VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	ici.imageType = VK_IMAGE_TYPE_2D, ici.format = fmt, ici.extent = { w, h, 1 };
	ici.mipLevels = 1, ici.arrayLayers = 1, ici.samples = VK_SAMPLE_COUNT_1_BIT;
	ici.tiling = VK_IMAGE_TILING_OPTIMAL, ici.usage = usage;
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &im.image, &im.alloc, nullptr));
	VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	vci.image = im.image, vci.viewType = VK_IMAGE_VIEW_TYPE_2D, vci.format = fmt;
	vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &im.view));
	return im;
}

void ShockRenderer::FreeImages ()
{
	if (!flowMap.image) return;
	ctx->WaitIdle ();
	for (vkc::Image *im : { &flowMap, &envMap, &source }) ctx->DestroyImage (*im);
	ready = false;
}

void ShockRenderer::CreateImages ()
{
	FreeImages ();
	const VkExtent2D e = ctx->RenderExtent ();
	flowMap = MakeImage (FLOW_FORMAT, TILE * TILES_N, TILE * TILES_N, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
	envMap = MakeImage (ENV_FORMAT, TILE * TILES_N, TILE * TILES_N, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
	source = MakeImage (ctx->sceneFormat, e.width, e.height, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
	const VkImage a = flowMap.image, b = envMap.image, c = source.image;
	ctx->ImmediateSubmit ([a, b, c](VkCommandBuffer cmd) {
		for (VkImage im : { a, b, c })
			vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
				im == b ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	});
	gen = ctx->SwapchainGeneration ();
}

void ShockRenderer::SetPrepass (VkImageView prepass)
{
	if (!pipe[0] || !wanted) return;
	const bool anew = gen != ctx->SwapchainGeneration () || !flowMap.image;
	if (!anew && prepass == prepassView && ready) return;
	if (anew) CreateImages ();
	else ctx->WaitIdle (); // (the sets may be in use)
	prepassView = prepass;
	if (!prepassView || !detailView) return;
	const VkImageLayout G = VK_IMAGE_LAYOUT_GENERAL, R = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	const VkDescriptorType CI = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	VkDescriptorImageInfo ii[7] = { { nearestClamp, flowMap.view, R }, { VK_NULL_HANDLE, envMap.view, G },
		{ linearClamp, envMap.view, G }, { nearestClamp, flowMap.view, R }, { nearestClamp, prepassView, R },
		{ linearClamp, source.view, R }, { repeatSampler, detailView, R } };
	VkDescriptorBufferInfo bi{ points.buffer, 0, VK_WHOLE_SIZE };
	VkWriteDescriptorSet w[9]{};
	for (uint32_t i = 0; i < 9; i++) {
		w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, w[i].descriptorCount = 1;
		if (i < 7) {
			w[i].dstSet = i < 2 ? envSet : drawSet, w[i].dstBinding = i < 2 ? i : i - 2;
			w[i].descriptorType = i == 1 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : CI, w[i].pImageInfo = &ii[i];
		} else {
			w[i].dstSet = i == 7 ? envSet : drawSet, w[i].dstBinding = i == 7 ? 2 : 5;
			w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[i].pBufferInfo = &bi;
		}
	}
	vkUpdateDescriptorSets (ctx->device, 9, w, 0, nullptr);
	ready = true;
}

void ShockRenderer::Begin (VkDescriptorSet fs, double simt)
{
	frameSet = fs, prepared = false;
	ships.clear ();
	time = (float)std::fmod (simt, 1000.0);
	if (simt != lastSimT) frameNo++, lastSimT = simt; // (the march's jitter: the same while paused)
}

int ShockRenderer::Add (const ShockState &st, double size, const VECTOR3 &centre)
{
	ShockState s = st;
	if (level <= 0) s.shock = 0.0f;
	if (!vapour) s.cone = s.wing = 0.0f;
	const double dist = std::max (length (centre), 1.0), px = size / dist;
	if (!On () || size <= 0.0 || px < MIN_PX || std::max ({ s.shock, s.cone, s.wing }) < 0.01f) return -1;
	wanted = true; // (the images: made at the next frame's start)
	if (!ready) return -1;
	Ship sh;
	sh.s = s, sh.size = size, sh.px = px, sh.dist = dist;
	// the flow's frame: s downstream, x, y across it, turning with the ship
	VECTOR3 e3 = -unit (s.dirView), e1 = unit (crossp (e3, s.refView)), e2 = crossp (e3, e1);
	MATRIX3 R = _M (e1.x, e1.y, e1.z, e2.x, e2.y, e2.z, e3.x, e3.y, e3.z);
	const double k = 1.0 / size;
	sh.toFlow = Mat4::Scale (k, k, k) * Mat4::FromRotTrans (R, -mul (R, centre));
	ships.push_back (std::move (sh));
	return (int)ships.size () - 1;
}

void ShockRenderer::AddMesh (int i, const VkMesh *mesh, const Mat4 &mv, const std::vector<Mat4> *grpT, const std::vector<uint8_t> *grpVis)
{
	if (i < 0 || i >= (int)ships.size () || !mesh || !mesh->VertexBuffer () || !mesh->IndexBuffer ()) return;
	ships[i].meshes.push_back ({ mesh, mv, grpT, grpVis });
}

void ShockRenderer::Prepare ()
{
	if (!Pending ()) return;
	std::sort (ships.begin (), ships.end (), [](const Ship &a, const Ship &b) { return a.px > b.px; });
	if (ships.size () > TILES) ships.resize (TILES);
	std::reverse (ships.begin (), ships.end ()); // (drawn from the farthest)

	VkCommandBuffer cmd = ctx->Cmd ();
	const VkPipelineStageFlags2 CS = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, FS = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
	const VkAccessFlags2 RD = VK_ACCESS_2_SHADER_READ_BIT, WR = VK_ACCESS_2_SHADER_WRITE_BIT;
	vkc::ImageBarrier (cmd, flowMap.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		CS | FS, RD, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
	VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	ca.imageView = flowMap.view, ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	ca.clearValue.color = { { 1000.0f, 1000.0f, 0.0f, 0.0f } };
	VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
	ri.renderArea = { { 0, 0 }, { TILE * TILES_N, TILE * TILES_N } };
	ri.layerCount = 1, ri.colorAttachmentCount = 1, ri.pColorAttachments = &ca;
	vkCmdBeginRendering (cmd, &ri);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, flowPipe);
	FlowPC fp{};
	fp.scale[0] = 1.0f / FLOW_W;
	EnvPC ep{};
	for (uint32_t i = 0; i < ships.size (); i++) {
		const Ship &sh = ships[i];
		ep.beta[i] = (float)Beta (sh.s.mach);
		ep.blunt[i] = (float)(0.03 + 0.10 * std::exp (-2.0 * (sh.s.mach - 1.0)));
		const uint32_t x = i % TILES_N * TILE, y = i / TILES_N * TILE;
		VkViewport vp{ (float)x, (float)y, (float)TILE, (float)TILE, 0.0f, 1.0f };
		VkRect2D sc{ { (int32_t)x, (int32_t)y }, { TILE, TILE } };
		vkCmdSetViewport (cmd, 0, 1, &vp);
		vkCmdSetScissor (cmd, 0, 1, &sc);
		for (const MeshRef &m : sh.meshes) {
			VkDeviceSize ofs = 0;
			VkBuffer vb = m.mesh->VertexBuffer ();
			vkCmdBindVertexBuffers (cmd, 0, 1, &vb, &ofs);
			vkCmdBindIndexBuffer (cmd, m.mesh->IndexBuffer (), 0, VK_INDEX_TYPE_UINT16);
			for (uint32_t g = 0; g < m.mesh->nGroup (); g++) {
				const VkMesh::Group &grp = m.mesh->GetGroup (g);
				if (!grp.nIndex || (grp.usrFlag & VkMesh::GRP_HIDDEN) || grp.transparent) continue;
				if (m.grpVis && g < m.grpVis->size () && !(*m.grpVis)[g]) continue;
				(sh.toFlow * (m.grpT && g < m.grpT->size () ? m.mv * (*m.grpT)[g] : m.mv)).ToFloat (fp.toFlow);
				vkCmdPushConstants (cmd, flowLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof (fp), &fp);
				vkCmdDrawIndexed (cmd, grp.nIndex, 1, grp.firstIndex, grp.vertexOffset, 0);
			}
		}
	}
	vkCmdEndRendering (cmd);
	vkc::ImageBarrier (cmd, flowMap.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, CS | FS, RD);

	auto barrier = [cmd](VkPipelineStageFlags2 s0, VkAccessFlags2 a0, VkPipelineStageFlags2 s1, VkAccessFlags2 a1) {
		VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
		mb.srcStageMask = s0, mb.srcAccessMask = a0, mb.dstStageMask = s1, mb.dstAccessMask = a1;
		VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		dep.memoryBarrierCount = 1, dep.pMemoryBarriers = &mb;
		vkCmdPipelineBarrier2 (cmd, &dep);
	};
	barrier (FS, RD, CS, RD | WR);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, envPipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, envLayout, 0, 1, &envSet, 0, nullptr);
	const uint32_t groups[3] = { CELLS / 8, 1, TILE / 8 };
	for (int mode = 0; mode < 3; mode++) {
		ep.mode = mode;
		vkCmdPushConstants (cmd, envLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof (ep), &ep);
		vkCmdDispatch (cmd, groups[mode], groups[mode], (uint32_t)ships.size ());
		barrier (CS, WR, CS | FS, RD | WR);
	}

	// the scene so far
	bool any = false;
	for (const Ship &sh : ships) any |= sh.s.shock > 0.0f;
	if (any) {
		const VkImage scene = ctx->SceneImage ();
		const VkExtent2D e = ctx->RenderExtent ();
		const VkPipelineStageFlags2 ALL = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, TR = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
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
	}
	ctx->GpuMark ("shock surfaces");
	prepared = true;
}

void ShockRenderer::Draw ()
{
	if (!prepared || !Pending ()) return;
	VkCommandBuffer cmd = ctx->Cmd ();
	const VkDescriptorSet sets[2] = { frameSet, drawSet };
	const float res = ctx->RenderExtent ().height / 1440.0f;
	for (int pass = 0; pass < 2; pass++) {
		bool bound = false;
		for (uint32_t i = 0; i < ships.size (); i++) {
			const Ship &sh = ships[i];
			const ShockState &s = sh.s;
			if (pass == 0 ? s.shock <= 0.0f : std::max (s.cone, s.wing) <= 0.0f) continue;
			if (!bound) {
				vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[pass]);
				vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, drawLayout, 0, 2, sets, 0, nullptr);
				bound = true;
			}
			DrawPC p{};
			sh.toFlow.ToFloat (p.toFlow);
			p.tile[0] = (float)i, p.tile[1] = (float)Beta (s.mach), p.tile[2] = (float)sh.size;
			p.box[3] = time, p.misc[0] = (float)(frameNo & 63), p.misc[1] = s.sinAoA;
			if (pass == 0) {
				p.tile[3] = ENV_W;
				p.box[0] = -1.4f, p.box[2] = std::min (1.5f + 4.0f * (float)Beta (s.mach), 9.0f);
				// (a small ship's waves bend the picture by less of it)
				const float far_ = (float)Rise (sh.px, MIN_PX, 0.06);
				const bool strong = level > 1;
				p.look[0] = (strong ? 9.0f : 1.8f) * res * s.shock * far_;
				p.look[1] = (strong ? 0.30f : 0.055f) * s.shock * far_;
				p.look[2] = 0.0012f / res; // (some 1.5 pixels)
			} else {
				p.tile[3] = 2.6f;
				p.box[0] = -1.3f, p.box[2] = 1.8f;
				const float far_ = (float)Rise (sh.px, MIN_PX, 2.0 * MIN_PX);
				p.look[0] = s.cone * far_, p.look[1] = s.wing * far_, p.look[2] = s.sunlight;
			}
			vkCmdPushConstants (cmd, drawLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof (p), &p);
			vkCmdDraw (cmd, 36, 1, 0, 0);
		}
	}
	ctx->GpuMark ("shocks");
}
