// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "PostFX.h"
#include "GfxSettings.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "post.vert.h"
#include "bloom_down.frag.h"
#include "bloom_up.frag.h"
#include "tonemap.frag.h"
#include "doppler.frag.h"
#include "histogram.comp.h"
#include "adapt.comp.h"
#include "localgrid.comp.h"
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {
	constexpr uint32_t MAX_SETS = 32;
	constexpr uint32_t MAX_STORAGE = 2 * MAX_SETS; // (the meter sets' histogram and state, the state set)
	constexpr uint32_t HIST_BINS = 256; // as in exposure.glsl

	// auto-exposure parameters (see adapt.comp)
	struct AdaptParams {
		float dt, key, minLogExp, maxLogExp, lowPct, highPct, speedUp, speedDown;
		float strength, darkLogLum, minLitFrac;
		float flameFrac;   // fraction of the image left out as flames (the brightest)
		float logLumMin, logLumRange, rangeStops, arithmetic;
		float subjectLogLum, subjectWeight, invPreExp, nightBias;
		float veilX, veilY, veilZ, veilK, invProjX, invProjY, sunU, sunV;
		float litWhite, litNight, litSun, litLamps, litPart;
		float sunCap, sunShut, sunOpen, cabinExp, cabinLit;
		float balance, openRate, brightPull, litOver, lifted;
	};

	void MemoryBarrier (VkCommandBuffer cmd, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
		VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess)
	{
		VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
		mb.srcStageMask = srcStage, mb.srcAccessMask = srcAccess;
		mb.dstStageMask = dstStage, mb.dstAccessMask = dstAccess;
		VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		di.memoryBarrierCount = 1;
		di.pMemoryBarriers = &mb;
		vkCmdPipelineBarrier2 (cmd, &di);
	}

	double Now ()
	{
		using namespace std::chrono;
		return duration<double> (steady_clock::now().time_since_epoch()).count();
	}
}

void PostFX::SetStyle (int style)
{
	look = Look ();
	if (style == vkc::GfxSettings::STYLE_CINEMATIC) {
		look.key = 0.18f;
		look.subjectStops = 0.3f;
		look.contrast = 1.4f;
		look.saturation = 1.15f;
		look.white = 3.0f;
		look.fill = 0.03f;
		look.nightBias = 0.08f;
		look.litWhite = 0.5f;
		look.glow = 0.3f;
		look.glareScale = 0.4f, look.glareFalloff = 0.6f, look.veilScale = 0.25f;
	}
	// (the balanced picture; ORBITER_VK_BALANCE=0: without it, for pictures of before and after)
	static const bool balanced = !getenv ("ORBITER_VK_BALANCE") || atoi (getenv ("ORBITER_VK_BALANCE"));
	if (style == vkc::GfxSettings::STYLE_CINEMATIC && balanced) {
		look.balanced = true;
		look.flameContrast = look.contrast, look.contrast = 1.22f;
		look.loSlope = 0.6f, look.loMost = 2.5f, look.hiPivot = 1.2f, look.hiSlope = 0.75f;
		look.floorLight = 0.1f, look.shipOver = 2.5f, look.shipShare = 0.65f, look.brightPull = 0.45f;
		look.shipNight = 0.2f, look.nightEV = -2.5f, look.starEV = -5.5f;
		look.bandShown = 2.7f, look.airglowShown = 2.5f;
		if (const char *e = getenv ("ORBITER_VK_SHOWN")) sscanf (e, "%f,%f", &look.bandShown, &look.airglowShown);
		if (const char *e = getenv ("ORBITER_VK_BALANCE_PRM"))
			sscanf (e, "%f,%f,%f,%f,%f,%f,%f,%f,%f,%f,%f", &look.loSlope, &look.hiSlope, &look.loMost, &look.hiPivot, &look.floorLight, &look.shipOver, &look.nightEV, &look.starEV, &look.contrast, &look.brightPull, &look.shipShare);
	}
	if (style == vkc::GfxSettings::STYLE_CINEMATIC) {
		look.sunsets = 2.0f;
		if (const char *e = getenv ("ORBITER_VK_SUNSETS")) look.sunsets = std::clamp ((float)atof (e), 0.0f, 3.0f);
	}
	if (const char *e = getenv ("ORBITER_VK_LOOK"))
		sscanf (e, "%f,%f,%f,%f,%f,%f,%f,%f", &look.key, &look.contrast, &look.saturation, &look.fill, &look.nightBias, &look.glow, &look.subjectStops, &look.white);
	if (const char *e = getenv ("ORBITER_VK_LIT_WHITE")) look.litWhite = (float)atof (e); // (0: no rule)
}

bool PostFX::Init (vkc::Context *c)
{
	ctx = c;
	glareShare = vkc::Gfx ().lensGlare;
	if (const char *e = getenv ("ORBITER_VK_GLARE")) sscanf (e, "%f,%f", &glareShare, &glareFalloff), glareEnv = true;
	if (const char *e = getenv ("ORBITER_VK_FLARE")) ghostShare = (float)atof (e);
	eyeStrength = vkc::Gfx ().eyeAdaptation;
	if (const char *e = getenv ("ORBITER_VK_EYE")) sscanf (e, "%f,%f,%d", &eyeStrength, &eyeThreshold, &eyeLevel);
	eyeLevel = std::clamp (eyeLevel, 0, LEVELS - 1);
	SetStyle (vkc::Gfx ().pictureStyle);
	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sci.maxLod = 0.0f;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &sampler));

	VkDescriptorSetLayoutBinding b{};
	b.binding = 0;
	b.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	b.descriptorCount = 1;
	b.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	lci.bindingCount = 1;
	lci.pBindings = &b;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &setLayout));

	VkDescriptorPoolSize ps[3] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 * MAX_SETS }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 * MAX_STORAGE }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, MAX_SETS } };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = MAX_SETS;
	pci.poolSizeCount = 3;
	pci.pPoolSizes = ps;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));

	// auto-exposure: scene image, histogram and state for the compute passes;
	// the state alone for tone mapping
	VkDescriptorSetLayoutBinding mb[5]{};
	mb[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	mb[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	mb[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	mb[3] = { 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	mb[4] = { 4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	lci.bindingCount = 5;
	lci.pBindings = mb;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &meterSetLayout));
	VkDescriptorSetLayoutBinding sb = { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
	lci.bindingCount = 1;
	lci.pBindings = &sb;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &stateSetLayout));

	VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 12 * sizeof(float) };
	VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	plci.setLayoutCount = 1;
	plci.pSetLayouts = &setLayout;
	plci.pushConstantRangeCount = 1;
	plci.pPushConstantRanges = &pcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &layout));
	VkDescriptorSetLayout five[5] = { setLayout, setLayout, stateSetLayout, setLayout, setLayout }; // (scene, glare, exposure, the eye's local adaptation, the local exposure's grid)
	VkPushConstantRange tpcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 31 * sizeof(float) }; // (tonemap.frag)
	plci.pPushConstantRanges = &tpcr;
	plci.setLayoutCount = 5;
	plci.pSetLayouts = five;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &toneLayout));
	VkPushConstantRange cpcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(AdaptParams) };
	plci.setLayoutCount = 1;
	plci.pSetLayouts = &meterSetLayout;
	plci.pPushConstantRanges = &cpcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &meterLayout));

	// the local exposure's grid: scene, exposure, cells, grid
	{
		VkDescriptorSetLayoutBinding gb[4] = {
			{ 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
			{ 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
			{ 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
			{ 3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr } };
		lci.bindingCount = 4, lci.pBindings = gb;
		VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &gridSetLayout));
		VkPushConstantRange gpcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 8 };
		plci.setLayoutCount = 1, plci.pSetLayouts = &gridSetLayout, plci.pPushConstantRanges = &gpcr;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &gridLayout));
		gridPipe = CreateComputePipeline (spv_localgrid_comp, spv_localgrid_comp_size, gridLayout);
		gridBuf = ctx->CreateBuffer (2 * GRID_X * GRID_Y * GRID_Z * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
		VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		ici.imageType = VK_IMAGE_TYPE_3D, ici.format = VK_FORMAT_R16G16B16A16_SFLOAT;
		ici.extent = { GRID_X, GRID_Y, GRID_Z };
		ici.mipLevels = ici.arrayLayers = 1, ici.samples = VK_SAMPLE_COUNT_1_BIT, ici.tiling = VK_IMAGE_TILING_OPTIMAL;
		ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		VmaAllocationCreateInfo aci{};
		aci.usage = VMA_MEMORY_USAGE_AUTO;
		VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &gridImg.image, &gridImg.alloc, nullptr));
		VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		vci.image = gridImg.image, vci.viewType = VK_IMAGE_VIEW_TYPE_3D, vci.format = ici.format;
		vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
		VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &gridImg.view));
		VkImage img = gridImg.image;
		ctx->ImmediateSubmit ([img](VkCommandBuffer cmd) {
			vkc::ImageBarrier (cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
		});
	}

	// the state is host-visible so that it can be inspected; it starts at
	// exposure 1 (log2 0)
	histBuf = ctx->CreateBuffer (2 * HIST_BINS * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
	stateBuf = ctx->CreateBuffer (9 * sizeof(float), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
	memset (stateBuf.mapped, 0, 9 * sizeof(float));
	autoExposure = vkc::Gfx ().autoExposure;

	vs = ctx->CreateShaderModule (spv_post_vert, spv_post_vert_size);
	downPipe = CreatePipeline (spv_bloom_down_frag, spv_bloom_down_frag_size, vkc::HdrFormat (), false, layout);
	upPipe = CreatePipeline (spv_bloom_up_frag, spv_bloom_up_frag_size, vkc::HdrFormat (), true, layout);
	tonePipe = CreatePipeline (spv_tonemap_frag, spv_tonemap_frag_size, ctx->colorFormat, false, toneLayout);
	{
		// relativistic view: scene + prepass, the camera's velocity and its vessel
		VkPushConstantRange dpcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 12 * sizeof(float) };
		VkDescriptorSetLayout two[2] = { setLayout, setLayout };
		VkPipelineLayoutCreateInfo dlci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		dlci.setLayoutCount = 2, dlci.pSetLayouts = two;
		dlci.pushConstantRangeCount = 1, dlci.pPushConstantRanges = &dpcr;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &dlci, nullptr, &dopplerLayout));
		dopplerPipe = CreatePipeline (spv_doppler_frag, spv_doppler_frag_size, vkc::HdrFormat (), false, dopplerLayout);
	}
	histPipe = CreateComputePipeline (spv_histogram_comp, spv_histogram_comp_size, meterLayout);
	adaptPipe = CreateComputePipeline (spv_adapt_comp, spv_adapt_comp_size, meterLayout);
	return true;
}

void PostFX::Shutdown ()
{
	if (!ctx) return;
	DestroyTargets ();
	VkPipeline pipes[] = { downPipe, upPipe, tonePipe, histPipe, adaptPipe, dopplerPipe, gridPipe };
	for (auto p : pipes) vkDestroyPipeline (ctx->device, p, nullptr);
	vkDestroyShaderModule (ctx->device, vs, nullptr);
	vkDestroyPipelineLayout (ctx->device, layout, nullptr);
	vkDestroyPipelineLayout (ctx->device, toneLayout, nullptr);
	vkDestroyPipelineLayout (ctx->device, dopplerLayout, nullptr);
	vkDestroyPipelineLayout (ctx->device, meterLayout, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, meterSetLayout, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, stateSetLayout, nullptr);
	vkDestroyPipelineLayout (ctx->device, gridLayout, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, gridSetLayout, nullptr);
	ctx->DestroyBuffer (gridBuf);
	ctx->DestroyImage (gridImg);
	ctx->DestroyBuffer (histBuf);
	ctx->DestroyBuffer (stateBuf);
	vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, setLayout, nullptr);
	vkDestroySampler (ctx->device, sampler, nullptr);
	ctx = nullptr;
}

VkPipeline PostFX::CreatePipeline (const unsigned char *fsCode, size_t fsSize, VkFormat fmt, bool additive, VkPipelineLayout pl)
{
	VkShaderModule fs = ctx->CreateShaderModule (fsCode, fsSize);
	VkPipelineShaderStageCreateInfo stages[2] = {
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" },
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" }
	};
	VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
	ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
	vps.viewportCount = 1;
	vps.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
	rs.polygonMode = VK_POLYGON_MODE_FILL;
	rs.cullMode = VK_CULL_MODE_NONE;
	rs.lineWidth = 1.0f;
	VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
	ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	VkPipelineColorBlendAttachmentState cba{};
	cba.colorWriteMask = 0xF;
	if (additive) {
		cba.blendEnable = VK_TRUE;
		cba.srcColorBlendFactor = cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
		cba.colorBlendOp = VK_BLEND_OP_ADD;
		cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
		cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		cba.alphaBlendOp = VK_BLEND_OP_ADD;
	}
	VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
	cb.attachmentCount = 1;
	cb.pAttachments = &cba;
	VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
	dy.dynamicStateCount = 2;
	dy.pDynamicStates = dyn;
	VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
	rci.colorAttachmentCount = 1;
	rci.pColorAttachmentFormats = &fmt;
	VkGraphicsPipelineCreateInfo gpi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
	gpi.pNext = &rci;
	gpi.stageCount = 2;
	gpi.pStages = stages;
	gpi.pVertexInputState = &vi;
	gpi.pInputAssemblyState = &ia;
	gpi.pViewportState = &vps;
	gpi.pRasterizationState = &rs;
	gpi.pMultisampleState = &ms;
	gpi.pDepthStencilState = &ds;
	gpi.pColorBlendState = &cb;
	gpi.pDynamicState = &dy;
	gpi.layout = pl;
	VkPipeline pipe = VK_NULL_HANDLE;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &pipe));
	vkDestroyShaderModule (ctx->device, fs, nullptr);
	return pipe;
}

VkPipeline PostFX::CreateComputePipeline (const unsigned char *code, size_t size, VkPipelineLayout pl)
{
	VkShaderModule cs = ctx->CreateShaderModule (code, size);
	VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
	cpi.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, cs, "main" };
	cpi.layout = pl;
	VkPipeline pipe = VK_NULL_HANDLE;
	VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &cpi, nullptr, &pipe));
	vkDestroyShaderModule (ctx->device, cs, nullptr);
	return pipe;
}

void PostFX::ExposureState (float &logExposure, float &avgLogLum) const
{
	const float *s = (const float*)stateBuf.mapped;
	logExposure = s ? s[0] : 0.0f;
	avgLogLum = s ? s[1] : 0.0f;
}

float PostFX::ShownLogExposure ()
{
	const float *s = (const float*)stateBuf.mapped;
	if (!s) return 0.0f;
	const float e = s[0], n = s[6];
	if (n != seenCount) {
		const float d = std::fmod (n - seenCount + 65536.0f, 65536.0f);
		seenRate = d < 8.0f ? (e - seenExp) / d : 0.0f;
		seenExp = e, seenCount = n;
	}
	const float ahead = std::fmod ((float)(meterCount % 65536) + 1.0f - n + 65536.0f, 65536.0f);
	return e + std::clamp (seenRate * (ahead < 8.0f ? ahead : 0.0f), -2.0f, 2.0f);
}

VkDescriptorSet PostFX::AllocSet (VkImageView view)
{
	VkDescriptorSet set = VK_NULL_HANDLE;
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool;
	dai.descriptorSetCount = 1;
	dai.pSetLayouts = &setLayout;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &set));
	setsMade++;
	VkDescriptorImageInfo dii{ sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
	VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
	wr.dstSet = set;
	wr.descriptorCount = 1;
	wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	wr.pImageInfo = &dii;
	vkUpdateDescriptorSets (ctx->device, 1, &wr, 0, nullptr);
	return set;
}

void PostFX::CreateTargets ()
{
	VkExtent2D e = ctx->Extent();
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		l.extent = { std::max (1u, e.width >> (i + 1)), std::max (1u, e.height >> (i + 1)) };
		VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		ici.imageType = VK_IMAGE_TYPE_2D;
		ici.format = vkc::HdrFormat ();
		ici.extent = { l.extent.width, l.extent.height, 1 };
		ici.mipLevels = 1;
		ici.arrayLayers = 1;
		ici.samples = VK_SAMPLE_COUNT_1_BIT;
		ici.tiling = VK_IMAGE_TILING_OPTIMAL;
		ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		VmaAllocationCreateInfo aci{};
		aci.usage = VMA_MEMORY_USAGE_AUTO;
		VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &l.img.image, &l.img.alloc, nullptr));
		VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		vci.image = l.img.image;
		vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
		vci.format = vkc::HdrFormat ();
		vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
		VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &l.img.view));
		VkImage img = l.img.image;
		ctx->ImmediateSubmit ([img](VkCommandBuffer cmd) {
			vkc::ImageBarrier (cmd, img, VK_IMAGE_ASPECT_COLOR_BIT,
				VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
		});
		l.set = AllocSet (l.img.view);
	}

	// tone mapping's exposure state (the pool is reset with the targets)
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool;
	dai.descriptorSetCount = 1;
	dai.pSetLayouts = &stateSetLayout;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &stateSet));
	setsMade++;
	VkDescriptorBufferInfo sbi{ stateBuf.buffer, 0, VK_WHOLE_SIZE };
	VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
	wr.dstSet = stateSet, wr.dstBinding = 0, wr.descriptorCount = 1;
	wr.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wr.pBufferInfo = &sbi;
	vkUpdateDescriptorSets (ctx->device, 1, &wr, 0, nullptr);
	gridSet = AllocSet (gridImg.view);
	generation = ctx->SwapchainGeneration();
}

void PostFX::DestroyTargets ()
{
	if (generation == ~0u) return;
	ctx->WaitIdle ();
	vkResetDescriptorPool (ctx->device, pool, 0);
	setsMade = 0;
	for (auto &l : levels) {
		ctx->DestroyImage (l.img);
		l.set = VK_NULL_HANDLE;
	}
	sceneSet = meterSet = stateSet = gridIn = gridSet = VK_NULL_HANDLE;
	if (relImg.image) ctx->DestroyImage (relImg);
	relImg = vkc::Image ();
	relSet = prepassSet = VK_NULL_HANDLE, prepassView = VK_NULL_HANDLE;
	inputs.clear();
	generation = ~0u;
}

void PostFX::SessionEnd ()
{
	DestroyTargets ();
}

void PostFX::SelectInput (VkImageView view)
{
	for (auto &in : inputs)
		if (in.view == view && in.raw == rawView && in.lifted == liftedView) {
			sceneSet = in.scene, meterSet = in.meter, gridIn = in.grid;
			return;
		}
	InputSets in{ view, AllocSet (view), VK_NULL_HANDLE, rawView, VK_NULL_HANDLE, liftedView };
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool;
	dai.descriptorSetCount = 1;
	dai.pSetLayouts = &meterSetLayout;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &in.meter));
	setsMade++;
	VkDescriptorImageInfo dii{ sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }, rii{ sampler, rawView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }, lii{ sampler, liftedView ? liftedView : rawView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
	VkDescriptorBufferInfo hbi{ histBuf.buffer, 0, VK_WHOLE_SIZE }, sbi{ stateBuf.buffer, 0, VK_WHOLE_SIZE };
	VkWriteDescriptorSet wr[4]{};
	for (auto &w : wr) w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, w.descriptorCount = 1, w.dstSet = in.meter;
	wr[3].dstBinding = 3, wr[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, wr[3].pImageInfo = &rii;
	wr[0].dstBinding = 0, wr[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, wr[0].pImageInfo = &dii;
	wr[1].dstBinding = 1, wr[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wr[1].pBufferInfo = &hbi;
	wr[2].dstBinding = 2, wr[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wr[2].pBufferInfo = &sbi;
	vkUpdateDescriptorSets (ctx->device, 4, wr, 0, nullptr);
	wr[3].dstBinding = 4, wr[3].pImageInfo = &lii;
	vkUpdateDescriptorSets (ctx->device, 1, wr + 3, 0, nullptr);
	dai.pSetLayouts = &gridSetLayout;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &in.grid));
	setsMade++;
	VkDescriptorBufferInfo cbi{ gridBuf.buffer, 0, VK_WHOLE_SIZE };
	VkDescriptorImageInfo gii{ VK_NULL_HANDLE, gridImg.view, VK_IMAGE_LAYOUT_GENERAL };
	for (auto &w : wr) w.dstSet = in.grid;
	wr[1].dstBinding = 1, wr[1].pBufferInfo = &sbi;
	wr[2].dstBinding = 2, wr[2].pBufferInfo = &cbi;
	wr[3].dstBinding = 3, wr[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, wr[3].pImageInfo = &gii;
	vkUpdateDescriptorSets (ctx->device, 4, wr, 0, nullptr);
	inputs.push_back (in);
	sceneSet = in.scene, meterSet = in.meter, gridIn = in.grid;
}

void PostFX::Pass (VkPipeline pipe, VkPipelineLayout pl, VkDescriptorSet src, const void *pc, uint32_t pcSize)
{
	VkCommandBuffer cmd = ctx->Cmd();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1, &src, 0, nullptr);
	vkCmdPushConstants (cmd, pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0, pcSize, pc);
	vkCmdDraw (cmd, 3, 1, 0, 0);
}

void PostFX::Apply (VkImageView input, VkExtent2D inputSize, VkImageView raw)
{
	if (!ctx->InFrame()) return;
	// (made again for a new swapchain; and before the pool runs out: each new
	// input image - a scene's, a history's, a prepass's - takes sets of its
	// own, and the pool cannot free one by one. Here, before this frame binds
	// any of them)
	if (generation != ctx->SwapchainGeneration() || setsMade + 5 > MAX_SETS) {
		DestroyTargets ();
		CreateTargets ();
	}
	rawView = raw;
	VkExtent2D e = ctx->Extent();
	if (rel.on && rel.prepass) Doppler (input, inputSize); // (relativistic view: shifted before the exposure)
	SelectInput (input);
	if (autoExposure) Meter ();
	if (look.balanced && balance > 0.0f) LocalGrid ();

	// the lens's glare: the scene downsampled into the level chain (no
	// threshold - the lens spreads a share of all light) ...
	const float threshold = 0.0f, falloff = glareEnv ? glareFalloff : look.glareFalloff;
	const float glare = glareEnv ? glareShare : glareShare * look.glareScale;
	for (int i = 0; i < LEVELS; i++) {
		Level &l = levels[i];
		ctx->BindTarget ({ l.img.image, l.img.view, vkc::HdrFormat (), l.extent });
		VkExtent2D se = i ? levels[i-1].extent : inputSize;
		// (the Sun's disc, from the scene itself: sunHold of its light)
		const float sunR = i || !sunOnScreen || sunHold >= 1.0f ? 0.0f : 1.5f * sunDiscR + 4.0f / se.height;
		float pc[9] = { 1.0f / se.width, 1.0f / se.height, i ? 0.0f : threshold, 0.5f * threshold, sunUV[0], sunUV[1], sunR, sunHold, 8.0f * preExp };
		Pass (downPipe, layout, i ? levels[i-1].set : sceneSet, pc, sizeof(pc));
	}
	// ... and added back up the chain with a widening blur
	for (int i = LEVELS - 1; i > 0; i--) {
		ctx->BindTarget ({ levels[i-1].img.image, levels[i-1].img.view, vkc::HdrFormat (), levels[i-1].extent });
		float pc[4] = { 1.0f / levels[i].extent.width, 1.0f / levels[i].extent.height, falloff, 0.0f };
		Pass (upPipe, layout, levels[i].set, pc, sizeof(pc));
	}

	// tone mapping into the backbuffer
	ctx->BindBackbuffer (false);
	VkCommandBuffer cmd = ctx->Cmd();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, tonePipe);
	// (the eye's local adaptation: level eyeLevel of the glare chain holds
	// the scene averaged over it and the coarser levels, weights falloff^j)
	VkDescriptorSet sets[5] = { sceneSet, levels[0].set, stateSet, levels[eyeLevel].set, gridSet };
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, toneLayout, 0, 5, sets, 0, nullptr);
	float norm = 0.0f, eyeNorm = 0.0f;
	for (int i = 0; i < LEVELS; i++) norm += std::pow (falloff, (float)i);
	for (int i = eyeLevel; i < LEVELS; i++) eyeNorm += std::pow (falloff, (float)(i - eyeLevel));
	// (the look's white: the shoulder's span to it, 0: never)
	const float whiteX = look.white > 1.0f ? (look.white - 0.6f) / 0.4f : 0.0f;
	const float bal = look.balanced ? balance : 0.0f;
	float pc[31] = { exposure, glare, ghostShare * (1.0f - starView), e.height ? (float)e.width / e.height : 1.0f,
		autoExposure ? 1.0f : 0.0f, sunUV[0], sunUV[1], sunOnScreen ? 1.0f : 0.0f,
		look.flameContrast + (look.contrast - look.flameContrast) * (look.balanced ? bal : 1.0f), norm, sunDiscR, look.saturation,
		veilDir[0], veilDir[1], veilDir[2], veilK, invProj[0], invProj[1], 1.0f / preExp, look.glow,
		eyeStrength, eyeThreshold, 1.0f / eyeNorm, whiteX,
		std::log2 (floorExposure), sunHold, look.loSlope, look.hiSlope, look.loMost, look.hiPivot + 6.0f * starView, bal };
	vkCmdPushConstants (cmd, toneLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), pc);
	vkCmdDraw (cmd, 3, 1, 0, 0);
}

void PostFX::LocalGrid ()
{
	ctx->EndTarget ();
	VkCommandBuffer cmd = ctx->Cmd();
	auto image = [&](VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 s0, VkAccessFlags2 a0, VkPipelineStageFlags2 s1, VkAccessFlags2 a1) {
		vkc::ImageBarrier (cmd, gridImg.image, VK_IMAGE_ASPECT_COLOR_BIT, from, to, s0, a0, s1, a1);
	};
	MemoryBarrier (cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
	vkCmdFillBuffer (cmd, gridBuf.buffer, 0, VK_WHOLE_SIZE, 0);
	MemoryBarrier (cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);
	image (VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, gridPipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, gridLayout, 0, 1, &gridIn, 0, nullptr);
	struct { float logScale; int mode; } pc = { std::log2 (exposure / preExp), 0 };
	if (!autoExposure) pc.logScale -= ((const float*)stateBuf.mapped)[0];
	VkExtent2D e = ctx->Extent();
	vkCmdPushConstants (cmd, gridLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
	vkCmdDispatch (cmd, (e.width / 6 + 8) / 8, (e.height / 6 + 8) / 8, 1);
	MemoryBarrier (cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	pc.mode = 1;
	vkCmdPushConstants (cmd, gridLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
	vkCmdDispatch (cmd, (GRID_X + 7) / 8, (GRID_Y + 7) / 8, 1);
	image (VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
}

void PostFX::Doppler (VkImageView &input, VkExtent2D &inputSize)
{
	VkExtent2D e = ctx->Extent();
	if (!relImg.image) {
		VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		ici.imageType = VK_IMAGE_TYPE_2D;
		ici.format = vkc::HdrFormat ();
		ici.extent = { e.width, e.height, 1 };
		ici.mipLevels = 1, ici.arrayLayers = 1;
		ici.samples = VK_SAMPLE_COUNT_1_BIT;
		ici.tiling = VK_IMAGE_TILING_OPTIMAL;
		ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		VmaAllocationCreateInfo aci{};
		aci.usage = VMA_MEMORY_USAGE_AUTO;
		VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &relImg.image, &relImg.alloc, nullptr));
		VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		vci.image = relImg.image;
		vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
		vci.format = ici.format;
		vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
		VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &relImg.view));
		VkImage img = relImg.image;
		ctx->ImmediateSubmit ([img](VkCommandBuffer cmd) {
			vkc::ImageBarrier (cmd, img, VK_IMAGE_ASPECT_COLOR_BIT,
				VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
		});
		relSet = AllocSet (relImg.view);
	}
	if (rel.prepass != prepassView) prepassSet = AllocSet (rel.prepass), prepassView = rel.prepass;
	SelectInput (input);
	ctx->BindTarget ({ relImg.image, relImg.view, vkc::HdrFormat (), e });
	VkCommandBuffer cmd = ctx->Cmd();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, dopplerPipe);
	VkDescriptorSet sets[2] = { sceneSet, prepassSet };
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, dopplerLayout, 0, 2, sets, 0, nullptr);
	float pc[12] = { rel.beta[0], rel.beta[1], rel.beta[2], 1.0f / rel.fx,
		rel.self[0], rel.self[1], rel.self[2], rel.self[3], 1.0f / rel.fy, 0.0f, 0.0f, 0.0f };
	vkCmdPushConstants (cmd, dopplerLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), pc);
	vkCmdDraw (cmd, 3, 1, 0, 0);
	input = relImg.view, inputSize = e;
}

void PostFX::Meter ()
{
	// compute passes run outside rendering scopes; the scene image rests in
	// shader-read layout
	ctx->EndTarget ();
	VkCommandBuffer cmd = ctx->Cmd();
	VkExtent2D e = ctx->Extent();
	double t = Now ();
	float dt = lastMeterTime < 0.0 ? 0.0f : (float)vkc::FrameDt (std::min (t - lastMeterTime, 0.5));
	lastMeterTime = t;
	// (for the first half second, and the first 30 frames, the exposure snaps to its target, as a
	// camera set up before the shot: a night scenario no longer opens
	// black and fades in over 20 stops; the scene's first frames - tiles
	// arriving - each met as they are)
	if (firstMeterTime < 0.0) firstMeterTime = t;
	if (t - firstMeterTime < 0.5 || meterCount < snapTo) dt = meterCount ? 0.6f : 100.0f;
	// (six tenths of the way each frame: what is drawn by an earlier frame's exposure answers two frames late, and all the
	// way at once the odd and the even frames each kept an exposure of their own, 13 stops apart in a reentry's glow)
	meterCount++;

	// previous frame's use of the histogram and state is complete
	MemoryBarrier (cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_TRANSFER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);
	vkCmdFillBuffer (cmd, histBuf.buffer, 0, VK_WHOLE_SIZE, 0);
	MemoryBarrier (cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);

	AdaptParams ap{};
	ap.dt = dt;
	ap.minLogExp = std::log2 (minExposure), ap.maxLogExp = std::log2 (std::max (maxExposure, minExposure));
	ap.lowPct = meterLow, ap.highPct = meterHigh;
	ap.flameFrac = meterFlames;
	ap.minLitFrac = 0.02f;
	// the camera (exposure plan M1): full compensation, as a reflected-light
	// meter: the mean luminance L (the light averaged, not its log)
	// read as EV100 = log2 (L 100 / K), K = 12.5, and a camera at that
	// EV saturating at 1.2 2^EV100 (ISO 100, q 0.65) - the mean shown at
	// 12.5 / (1.2 100) = 0.104 of white; adapting in 1-2 s each way
	// (decision D3: 90 % in 1.5 s),
	// the histogram over 68 stops (the sky's 2^-30 to an accretion disc's
	// 2^+26), black below what any exposure shows (the darkest sky
	// 2^-33) or a sensor's range below the image's brightest part
	ap.key = look.key * std::exp2 (keyStops);
	ap.arithmetic = 1.0f;
	// (the balanced picture: 90 % in half a second - the eye is not kept waiting at each turn of the view)
	ap.speedUp = ap.speedDown = 1.5f + 3.5f * (look.balanced ? balance : 0.0f);
	ap.strength = adaptStrength;
	ap.darkLogLum = -33.0f;
	ap.logLumMin = -40.0f, ap.logLumRange = 68.0f;
	ap.rangeStops = 16.0f;
	// (the subject's reading keeps the camera's key, 12.5 / 120, whatever
	// the frame's: an incident reading shows a white surface facing the
	// light near white - look.subjectStops brighter)
	ap.subjectLogLum = subjectLogLum + std::log2 (look.key * 120.0f / 12.5f) - look.subjectStops, ap.subjectWeight = subjectWeight;
	// (balanced: by the Earth's light on the Moon it is night for the ship as for the ground)
	if (look.balanced) ap.subjectLogLum += balance * look.shipNight * std::clamp (-8.3f - subjectLogLum, 0.0f, 12.0f);
	ap.veilX = veilDir[0], ap.veilY = veilDir[1], ap.veilZ = veilDir[2], ap.veilK = veilK;
	ap.invProjX = invProj[0], ap.invProjY = invProj[1];
	ap.invPreExp = 1.0f / preExp;
	ap.sunU = sunOnScreen ? sunUV[0] : -9.0f, ap.sunV = sunUV[1];
	ap.nightBias = look.nightBias;
	ap.litWhite = std::log2 (std::max (look.litWhite, 1e-3f)), ap.litLamps = litLamps, ap.litPart = litPart;
	ap.litNight = look.litWhite > 0.0f ? litNight : 0.0f, ap.litSun = look.litWhite > 0.0f ? litSun : 0.0f;
	ap.sunCap = std::log2 (std::max (std::min (sunCap, maxExposure), minExposure)), ap.sunShut = sunShut, ap.sunOpen = sunOpen;
	ap.cabinExp = cabinExp / exposure, ap.cabinLit = cabinLit;
	ap.balance = look.balanced ? balance : 0.0f, ap.openRate = openRate, ap.brightPull = brightPull, ap.litOver = litOver, ap.lifted = anyLifted ? 1.0f : 0.0f;
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, meterLayout, 0, 1, &meterSet, 0, nullptr);
	vkCmdPushConstants (cmd, meterLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ap), &ap);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, histPipe);
	vkCmdDispatch (cmd, (e.width / 2 + 15) / 16, (e.height / 2 + 15) / 16, 1);
	MemoryBarrier (cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);

	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, adaptPipe);
	vkCmdPushConstants (cmd, meterLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ap), &ap);
	vkCmdDispatch (cmd, 1, 1, 1);
	MemoryBarrier (cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_HOST_READ_BIT);
}
