// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Clouds.h"
#include "GfxSettings.h"
#include "PlanetSurface.h"
#include "VkTexture.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>

#include "cloudnoise.comp.h"
#include "cloudmap.vert.h"
#include "cloudmap.frag.h"
#include "clouds.comp.h"
#include "cloudweather.comp.h"
#include "ggclouds.comp.h"
#include <cstring>
#include <string>
#include <sstream>
#include <fstream>
#include "cloudcomp.frag.h"
#include "post.vert.h"

namespace {
	constexpr uint32_t SHAPE_SIZE = 128, DETAIL_SIZE = 32, MAP_SIZE = 1024; // (the maps around the camera: 195 m a texel)
	const VkFormat OUT_FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;

	struct MarchParams {
		float shell[4], mapCentre[4], mapEast[4], mapNorth[4], ambient[4], proj[4], noise[4], hist[4];
	};
	struct WeatherParams { float shell[4], centre[4], east[4], north[4], noise[4], sun[4], reliefX[4], reliefY[4]; };
	// clouds.comp's last camera, in the gas giants' parameter slot of the
	// frame (the two are never drawn in the same frame)
	struct EarthHistCam { float rot[3][4], cam[4]; };

	// ggclouds.comp's parameters (std430: arrays of vec4)
	constexpr int GG_LAYERS = 4, GG_STORMS = 16, GG_TOWERS = 64, GG_FLASHES = 8, GG_BOLTV = 128;
	struct GGParams {
		float layer[GG_LAYERS][4], albedo[GG_LAYERS][4], lmisc[GG_LAYERS][4];
		float haze[4], hazeH[4];
		float jets[64];
		float storm[GG_STORMS][4], stormP[GG_STORMS][4];
		float misc[4], misc2[4];
		float tower[GG_TOWERS][4], towerP[GG_TOWERS][4];
		float flash[GG_FLASHES][4]; // position (planet frame), brightness
		float flashInfo[4];         // count, diffusion length [m]
		float prevRot[3][4];        // last frame's camera frame -> planet frame (columns)
		float prevCam[4];           // its position (planet frame); w: history valid
		float pres[16];             // log2 of the pressure [bar] at 16 radii (presInfo)
		float presInfo[4];          // the first of them [m], their spacing [m]
		float gasK[4], rayK[4];     // the gas's absorption and Rayleigh scattering per bar (rgb)
		float vortex[4];            // storms' swirl speed [m/s], core radius (share), tower spin speed [m/s], spiral twist [rad]
		float bolt[GG_BOLTV][4];    // lightning channels: vertices (planet frame), brightness (negative: a channel's first vertex)
		float boltInfo[4];          // vertex count
		float mapInfo[4];           // the cloud layer's rotation [rad], 0, 0, 0
		float gasD[4];              // the gas's absorption per bar more below the pressure w [bar] (rgb)
		float mapLevels[4];         // the map's luminance: belts below, zones above; its white
		float popup[4];             // pop-up clouds: density, their deck, the band's base and top radius [m]
		float mapCal[GG_LAYERS][4]; // the map's colour calibration for each deck (rgb)
		float chromo[4];            // the chromophores' layer: base, top radius [m], strength
		float chromoCal[4];         // ... the map's colour calibration at its top (rgb)
	};

	uint32_t Pcg (uint32_t v)
	{
		uint32_t state = v * 747796405u + 2891336453u;
		uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
		return (word >> 22u) ^ word;
	}
	double Unit16 (uint32_t h) { return (h & 0xffffu) / 65535.0; }
	struct GGPush { float proj[4], ambient[4], slot[4]; };
	// a layout transition of one mip level of a colour image
	void LevelBarrier (VkCommandBuffer cmd, VkImage im, uint32_t level, VkImageLayout from, VkImageLayout to,
		VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess)
	{
		VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
		b.srcStageMask = srcStage, b.srcAccessMask = srcAccess, b.dstStageMask = dstStage, b.dstAccessMask = dstAccess;
		b.oldLayout = from, b.newLayout = to;
		b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		b.image = im;
		b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, level, 1, 0, 1 };
		VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		di.imageMemoryBarrierCount = 1, di.pImageMemoryBarriers = &b;
		vkCmdPipelineBarrier2 (cmd, &di);
	}
}

vkc::Image VolumetricClouds::CreateImage (VkImageType type, VkFormat fmt, VkExtent3D e, VkImageUsageFlags usage, uint32_t mips)
{
	vkc::Image im;
	VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	ici.imageType = type;
	ici.format = fmt;
	ici.extent = e;
	ici.mipLevels = mips;
	ici.arrayLayers = 1;
	ici.samples = VK_SAMPLE_COUNT_1_BIT;
	ici.tiling = VK_IMAGE_TILING_OPTIMAL;
	ici.usage = usage;
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &im.image, &im.alloc, nullptr));
	VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	vci.image = im.image;
	vci.viewType = type == VK_IMAGE_TYPE_3D ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
	vci.format = fmt;
	vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &im.view));
	return im;
}

bool VolumetricClouds::Init (vkc::Context *c, TextureManager *tm, VkDescriptorSetLayout atmLayout)
{
	ctx = c, texmgr = tm;
	enabled = vkc::Gfx ().clouds;

	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &repeatSampler));
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &clampSampler));
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
	sci.maxLod = VK_LOD_CLAMP_NONE;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &mipSampler));

	// noise volumes, generated once
	// (with mip chains, for the gas giants' march: the noise filtered to
	// the pixels' footprint far away; the views of the other users take
	// only the full resolution)
	const uint32_t sizes[2] = { SHAPE_SIZE, DETAIL_SIZE };
	vkc::Image *noise[2] = { &shapeNoise, &detailNoise };
	VkImageView *mipViews[2] = { &shapeMipView, &detailMipView };
	uint32_t mips[2];
	for (int i = 0; i < 2; i++) {
		mips[i] = 1;
		while ((sizes[i] >> mips[i]) > 0) mips[i]++;
		*noise[i] = CreateImage (VK_IMAGE_TYPE_3D, VK_FORMAT_R8_UNORM, { sizes[i], sizes[i], sizes[i] },
			VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, mips[i]);
		VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		vci.image = noise[i]->image;
		vci.viewType = VK_IMAGE_VIEW_TYPE_3D;
		vci.format = VK_FORMAT_R8_UNORM;
		vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips[i], 0, 1 };
		VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, mipViews[i]));
	}
	{
		VkDescriptorSetLayoutBinding b{ 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
		VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
		lci.bindingCount = 1;
		lci.pBindings = &b;
		VkDescriptorSetLayout l;
		VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &l));
		VkPushConstantRange pcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 2 * sizeof(int) };
		VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		plci.setLayoutCount = 1, plci.pSetLayouts = &l;
		plci.pushConstantRangeCount = 1, plci.pPushConstantRanges = &pcr;
		VkPipelineLayout pl;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &pl));
		VkShaderModule cs = ctx->CreateShaderModule (spv_cloudnoise_comp, spv_cloudnoise_comp_size);
		VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
		cpi.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, cs, "main" };
		cpi.layout = pl;
		VkPipeline pipe;
		VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &cpi, nullptr, &pipe));
		VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 };
		VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
		pci.maxSets = 2, pci.poolSizeCount = 1, pci.pPoolSizes = &ps;
		VkDescriptorPool tmp;
		VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &tmp));
		VkDescriptorSetLayout ls[2] = { l, l };
		VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		dai.descriptorPool = tmp, dai.descriptorSetCount = 2, dai.pSetLayouts = ls;
		VkDescriptorSet s[2];
		VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, s));
		VkDescriptorImageInfo ii[2] = { { VK_NULL_HANDLE, shapeNoise.view, VK_IMAGE_LAYOUT_GENERAL }, { VK_NULL_HANDLE, detailNoise.view, VK_IMAGE_LAYOUT_GENERAL } };
		VkWriteDescriptorSet wr[2]{};
		for (int i = 0; i < 2; i++) {
			wr[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			wr[i].dstSet = s[i], wr[i].descriptorCount = 1;
			wr[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, wr[i].pImageInfo = &ii[i];
		}
		vkUpdateDescriptorSets (ctx->device, 2, wr, 0, nullptr);
		VkImage imgs[2] = { shapeNoise.image, detailNoise.image };
		ctx->ImmediateSubmit ([&](VkCommandBuffer cmd) {
			vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
			for (int i = 0; i < 2; i++) {
				LevelBarrier (cmd, imgs[i], 0, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
					VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
				int p[2] = { (int)(i ? DETAIL_SIZE : SHAPE_SIZE), i };
				vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &s[i], 0, nullptr);
				vkCmdPushConstants (cmd, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(p), p);
				uint32_t g = (uint32_t)(p[0] + 3) / 4;
				vkCmdDispatch (cmd, g, g, g);
				// the mip chain: each level halved from the one above (the
				// volume tileable: 2:1 averages of whole texel pairs)
				LevelBarrier (cmd, imgs[i], 0, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
					VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
				for (uint32_t m = 1; m < mips[i]; m++) {
					LevelBarrier (cmd, imgs[i], m, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
						VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
					int32_t a = (int32_t)(sizes[i] >> (m - 1)), b = (int32_t)(sizes[i] >> m);
					VkImageBlit bl{};
					bl.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m - 1, 0, 1 };
					bl.srcOffsets[1] = { a, a, a };
					bl.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1 };
					bl.dstOffsets[1] = { b, b, b };
					vkCmdBlitImage (cmd, imgs[i], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, imgs[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
					LevelBarrier (cmd, imgs[i], m, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
						VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
				}
				for (uint32_t m = 0; m < mips[i]; m++)
					LevelBarrier (cmd, imgs[i], m, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
						VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
			}
		});
		vkDestroyDescriptorPool (ctx->device, tmp, nullptr);
		vkDestroyPipeline (ctx->device, pipe, nullptr);
		vkDestroyShaderModule (ctx->device, cs, nullptr);
		vkDestroyPipelineLayout (ctx->device, pl, nullptr);
		vkDestroyDescriptorSetLayout (ctx->device, l, nullptr);
	}

	// coverage, weather, skip and shadow map (rest in shader-read layout)
	coverage = CreateImage (VK_IMAGE_TYPE_2D, VK_FORMAT_R8_UNORM, { MAP_SIZE, MAP_SIZE, 1 }, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
	const VkImageUsageFlags mu = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	weather = CreateImage (VK_IMAGE_TYPE_2D, VK_FORMAT_R8G8B8A8_UNORM, { MAP_SIZE, MAP_SIZE, 1 }, mu);
	skip = CreateImage (VK_IMAGE_TYPE_2D, VK_FORMAT_R8_UNORM, { MAP_SIZE / 8, MAP_SIZE / 8, 1 }, mu);
	shadow = CreateImage (VK_IMAGE_TYPE_2D, VK_FORMAT_R8G8_UNORM, { MAP_SIZE, MAP_SIZE, 1 }, mu);
	relief = CreateImage (VK_IMAGE_TYPE_2D, VK_FORMAT_R16_SFLOAT, { RELIEF_SIZE, RELIEF_SIZE, 1 }, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
	VkImage maps[5] = { coverage.image, weather.image, skip.image, shadow.image, relief.image };
	ctx->ImmediateSubmit ([&maps](VkCommandBuffer cmd) {
		for (VkImage im : maps)
			vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	});

	auto graphicsPipe = [this](const unsigned char *vsc, size_t vss, const unsigned char *fsc, size_t fss, VkPipelineLayout layout,
		VkFormat fmt, bool tileVertices, bool scene) {
		VkShaderModule vs = ctx->CreateShaderModule (vsc, vss), fs = ctx->CreateShaderModule (fsc, fss);
		VkPipelineShaderStageCreateInfo stages[2] = {
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" },
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" } };
		VkVertexInputBindingDescription bind{ 0, sizeof(NTVERTEX), VK_VERTEX_INPUT_RATE_VERTEX };
		VkVertexInputAttributeDescription attr[3] = {
			{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(NTVERTEX, x) },
			{ 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(NTVERTEX, nx) },
			{ 2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(NTVERTEX, tu) } };
		VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
		if (tileVertices) {
			vi.vertexBindingDescriptionCount = 1, vi.pVertexBindingDescriptions = &bind;
			vi.vertexAttributeDescriptionCount = 3, vi.pVertexAttributeDescriptions = attr;
		}
		VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
		ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
		vps.viewportCount = 1, vps.scissorCount = 1;
		VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
		rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
		VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
		ms.rasterizationSamples = scene ? ctx->sceneSamples : VK_SAMPLE_COUNT_1_BIT;
		VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
		VkPipelineColorBlendAttachmentState cba{};
		cba.colorWriteMask = 0xF;
		if (scene) { // src + dst * src.a
			cba.blendEnable = VK_TRUE;
			cba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE, cba.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
			cba.colorBlendOp = VK_BLEND_OP_ADD;
			cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO, cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
			cba.alphaBlendOp = VK_BLEND_OP_ADD;
		}
		VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
		cb.attachmentCount = 1, cb.pAttachments = &cba;
		VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
		VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
		dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
		VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
		rci.colorAttachmentCount = 1, rci.pColorAttachmentFormats = &fmt;
		if (scene) rci.depthAttachmentFormat = ctx->depthFormat;
		VkGraphicsPipelineCreateInfo gpi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
		gpi.pNext = &rci;
		gpi.stageCount = 2, gpi.pStages = stages;
		gpi.pVertexInputState = &vi, gpi.pInputAssemblyState = &ia, gpi.pViewportState = &vps;
		gpi.pRasterizationState = &rs, gpi.pMultisampleState = &ms, gpi.pDepthStencilState = &ds;
		gpi.pColorBlendState = &cb, gpi.pDynamicState = &dy, gpi.layout = layout;
		VkPipeline pipe;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &pipe));
		vkDestroyShaderModule (ctx->device, vs, nullptr);
		vkDestroyShaderModule (ctx->device, fs, nullptr);
		return pipe;
	};

	// coverage pass: tile textures (texture manager sets), tile -> map transform
	VkDescriptorSetLayout texLayout = texmgr->Layout();
	VkPushConstantRange cpcr{ VK_SHADER_STAGE_VERTEX_BIT, 0, 20 * sizeof(float) };
	VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	plci.setLayoutCount = 1, plci.pSetLayouts = &texLayout;
	plci.pushConstantRangeCount = 1, plci.pPushConstantRanges = &cpcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &coverageLayout));
	coveragePipe = graphicsPipe (spv_cloudmap_vert, spv_cloudmap_vert_size, spv_cloudmap_frag, spv_cloudmap_frag_size,
		coverageLayout, VK_FORMAT_R8_UNORM, true, false);

	// the weather, skip and shadow map
	{
		VkDescriptorSetLayoutBinding b[8];
		for (uint32_t i = 0; i < 8; i++) b[i] = { i, i < 4 || i == 7 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
		VkDescriptorSetLayoutCreateInfo wl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
		wl.bindingCount = 8, wl.pBindings = b;
		VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &wl, nullptr, &weatherSetLayout));
		VkPushConstantRange r{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(WeatherParams) };
		VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		pl.setLayoutCount = 1, pl.pSetLayouts = &weatherSetLayout;
		pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &r;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &pl, nullptr, &weatherLayout));
		VkShaderModule m = ctx->CreateShaderModule (spv_cloudweather_comp, spv_cloudweather_comp_size);
		VkComputePipelineCreateInfo c{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
		c.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, "main" };
		c.layout = weatherLayout;
		VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &c, nullptr, &weatherPipe));
		vkDestroyShaderModule (ctx->device, m, nullptr);
		VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 5 }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 3 } };
		VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
		pci.maxSets = 1, pci.poolSizeCount = 2, pci.pPoolSizes = ps;
		VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &weatherPool));
		VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		dai.descriptorPool = weatherPool, dai.descriptorSetCount = 1, dai.pSetLayouts = &weatherSetLayout;
		VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &weatherSet));
		const VkImageLayout RO = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, GE = VK_IMAGE_LAYOUT_GENERAL;
		VkDescriptorImageInfo ii[8] = { { clampSampler, coverage.view, RO }, { mipSampler, shapeMipView, RO }, { mipSampler, detailMipView, RO },
			{ clampSampler, weather.view, GE }, { VK_NULL_HANDLE, weather.view, GE }, { VK_NULL_HANDLE, skip.view, GE }, { VK_NULL_HANDLE, shadow.view, GE }, { clampSampler, relief.view, RO } };
		VkWriteDescriptorSet wr[8]{};
		for (uint32_t i = 0; i < 8; i++) {
			wr[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			wr[i].dstSet = weatherSet, wr[i].dstBinding = i, wr[i].descriptorCount = 1;
			wr[i].descriptorType = b[i].descriptorType, wr[i].pImageInfo = &ii[i];
		}
		vkUpdateDescriptorSets (ctx->device, 8, wr, 0, nullptr);
	}

	// ray-march: weather, noise, prepass, output; the planet's atmosphere
	VkDescriptorSetLayoutBinding mb[11];
	for (uint32_t i = 0; i < 4; i++) mb[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	mb[4] = { 4, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	mb[5] = { 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }; // (gas giant decks)
	// (gas giant decks' history: light and distance, read and written, two each)
	mb[6] = { 6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	mb[7] = { 7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	mb[8] = { 8, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	mb[9] = { 9, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
	mb[10] = { 10, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }; // (the skip map)
	VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	lci.bindingCount = 11, lci.pBindings = mb;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &marchSetLayout));
	VkDescriptorSetLayout ml[2] = { marchSetLayout, atmLayout };
	VkPushConstantRange mpcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(MarchParams) };
	plci.setLayoutCount = 2, plci.pSetLayouts = ml;
	plci.pPushConstantRanges = &mpcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &marchLayout));
	VkShaderModule cs = ctx->CreateShaderModule (spv_clouds_comp, spv_clouds_comp_size);
	VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
	cpi.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, cs, "main" };
	cpi.layout = marchLayout;
	VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &cpi, nullptr, &marchPipe));
	vkDestroyShaderModule (ctx->device, cs, nullptr);
	cs = ctx->CreateShaderModule (spv_ggclouds_comp, spv_ggclouds_comp_size);
	cpi.stage.module = cs;
	VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &cpi, nullptr, &ggPipe));
	vkDestroyShaderModule (ctx->device, cs, nullptr);
	ggBuf = ctx->CreateBuffer (vkc::FRAMES_IN_FLIGHT * sizeof(GGParams), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
	memset (ggBuf.mapped, 0, vkc::FRAMES_IN_FLIGHT * sizeof(GGParams));

	// composite
	VkDescriptorSetLayoutBinding cbnd{ 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
	lci.bindingCount = 1, lci.pBindings = &cbnd;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &compSetLayout));
	plci.setLayoutCount = 1, plci.pSetLayouts = &compSetLayout;
	VkPushConstantRange ccpr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 20 * sizeof(float) };
	plci.pushConstantRangeCount = 1, plci.pPushConstantRanges = &ccpr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &compLayout));
	compPipe = graphicsPipe (spv_post_vert, spv_post_vert_size, spv_cloudcomp_frag, spv_cloudcomp_frag_size,
		compLayout, ctx->sceneFormat, false, true);

	VkDescriptorPoolSize ps[3] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 10 }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 5 },
		{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1 } };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = 2, pci.poolSizeCount = 3, pci.pPoolSizes = ps;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));
	return true;
}

void VolumetricClouds::Shutdown ()
{
	if (!ctx) return;
	ctx->WaitIdle ();
	DropRelief ();
	VkPipeline pipes[] = { marchPipe, compPipe, coveragePipe, ggPipe, weatherPipe };
	ctx->DestroyBuffer (ggBuf);
	for (int k = 0; k < 2; k++) ctx->DestroyImage (ggHist[k]), ctx->DestroyImage (ggDepth[k]);
	for (auto p : pipes) vkDestroyPipeline (ctx->device, p, nullptr);
	VkPipelineLayout pls[] = { marchLayout, compLayout, coverageLayout, weatherLayout };
	for (auto p : pls) vkDestroyPipelineLayout (ctx->device, p, nullptr);
	vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	vkDestroyDescriptorPool (ctx->device, weatherPool, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, weatherSetLayout, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, marchSetLayout, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, compSetLayout, nullptr);
	vkDestroySampler (ctx->device, repeatSampler, nullptr);
	vkDestroySampler (ctx->device, clampSampler, nullptr);
	vkDestroySampler (ctx->device, mipSampler, nullptr);
	vkDestroyImageView (ctx->device, shapeMipView, nullptr);
	vkDestroyImageView (ctx->device, detailMipView, nullptr);
	ctx->DestroyImage (shapeNoise);
	ctx->DestroyImage (detailNoise);
	for (vkc::Image *im : { &coverage, &weather, &skip, &shadow, &relief }) ctx->DestroyImage (*im);
	ctx->DestroyImage (output);
	ctx = nullptr;
}

void VolumetricClouds::CreateOutput (VkImageView prepass)
{
	ctx->WaitIdle ();
	ctx->DestroyImage (output);
	for (int k = 0; k < 2; k++) ctx->DestroyImage (ggHist[k]), ctx->DestroyImage (ggDepth[k]);
	vkResetDescriptorPool (ctx->device, pool, 0);
	VkExtent2D r = ctx->RenderExtent ();
	outExtent = { (r.width + 1) / 2, (r.height + 1) / 2 };
	output = CreateImage (VK_IMAGE_TYPE_2D, OUT_FORMAT, { outExtent.width, outExtent.height, 1 }, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
	VkImage img = output.image;
	ctx->ImmediateSubmit ([img](VkCommandBuffer cmd) {
		vkc::ImageBarrier (cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	});
	// (the gas giant decks' history: in the general layout, read and written)
	for (int k = 0; k < 2; k++) {
		ggHist[k] = CreateImage (VK_IMAGE_TYPE_2D, OUT_FORMAT, { outExtent.width, outExtent.height, 1 }, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
		ggDepth[k] = CreateImage (VK_IMAGE_TYPE_2D, VK_FORMAT_R32_SFLOAT, { outExtent.width, outExtent.height, 1 }, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
		VkImage hi = ggHist[k].image, di = ggDepth[k].image;
		ctx->ImmediateSubmit ([hi, di](VkCommandBuffer cmd) {
			for (VkImage im : { hi, di })
				vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
					VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);
		});
	}
	ggHistValid = earthHistValid = false;
	VkDescriptorSetLayout l[2] = { marchSetLayout, compSetLayout };
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool, dai.descriptorSetCount = 2, dai.pSetLayouts = l;
	VkDescriptorSet s[2];
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, s));
	marchSet = s[0], compSet = s[1];
	VkDescriptorImageInfo ii[7] = {
		{ clampSampler, weather.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
		{ mipSampler, shapeMipView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
		{ mipSampler, detailMipView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
		{ clampSampler, prepass, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
		{ VK_NULL_HANDLE, output.view, VK_IMAGE_LAYOUT_GENERAL },
		{ clampSampler, output.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
		{ clampSampler, skip.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
	VkWriteDescriptorSet wr[7]{};
	for (uint32_t i = 0; i < 7; i++) {
		wr[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		wr[i].dstSet = i != 5 ? marchSet : compSet;
		wr[i].dstBinding = i < 5 ? i : i == 5 ? 0 : 10;
		wr[i].descriptorCount = 1;
		wr[i].descriptorType = i == 4 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		wr[i].pImageInfo = &ii[i];
	}
	vkUpdateDescriptorSets (ctx->device, 7, wr, 0, nullptr);
	VkDescriptorBufferInfo gbi{ ggBuf.buffer, 0, VK_WHOLE_SIZE };
	VkWriteDescriptorSet gw{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
	gw.dstSet = marchSet, gw.dstBinding = 5, gw.descriptorCount = 1;
	gw.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, gw.pBufferInfo = &gbi;
	vkUpdateDescriptorSets (ctx->device, 1, &gw, 0, nullptr);
	{
		VkDescriptorImageInfo hs[2], ds[2], hw[2], dw[2];
		for (int k = 0; k < 2; k++) {
			hs[k] = { clampSampler, ggHist[k].view, VK_IMAGE_LAYOUT_GENERAL };
			ds[k] = { clampSampler, ggDepth[k].view, VK_IMAGE_LAYOUT_GENERAL };
			hw[k] = { VK_NULL_HANDLE, ggHist[k].view, VK_IMAGE_LAYOUT_GENERAL };
			dw[k] = { VK_NULL_HANDLE, ggDepth[k].view, VK_IMAGE_LAYOUT_GENERAL };
		}
		VkWriteDescriptorSet w4[4]{};
		const VkDescriptorImageInfo *inf[4] = { hs, ds, hw, dw };
		for (int k = 0; k < 4; k++) {
			w4[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			w4[k].dstSet = marchSet, w4[k].dstBinding = 6 + k, w4[k].descriptorCount = 2;
			w4[k].descriptorType = k < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
			w4[k].pImageInfo = inf[k];
		}
		vkUpdateDescriptorSets (ctx->device, 4, w4, 0, nullptr);
	}
	outPrepass = prepass;
	generation = ctx->SwapchainGeneration ();
}

// The maps around the camera, made anew when it has moved by two texels or
// so, every few frames (the wind), and in a time warp every frame
void VolumetricClouds::DropRelief ()
{
	if (reliefJob.valid ()) reliefJob.get ();
	if (reliefTiles) ReleaseTileCache (reliefTiles), reliefTiles = nullptr;
	reliefPlanet = reliefJobPlanet = nullptr, reliefWeight = 0.0;
}

bool VolumetricClouds::UpdateRelief (const Frame &f)
{
	const VECTOR3 up = unit (f.camPlanet);
	const bool wait = vkc::FrameDt (-1.0) >= 0.0; // (a fixed frame time: the same pictures each time)
	bool changed = false;
	if (reliefPlanet && reliefPlanet != f.hPlanet) reliefPlanet = nullptr, reliefWeight = 0.0, changed = true;
	if (f.base > 10e3) return changed; // (high decks: Venus, Titan)
	const double R = f.planetRadius;
	if (!reliefJob.valid () && (!reliefPlanet || length (up - reliefC) * R > RELIEF_MOVE)) {
		if (reliefTiles && reliefJobPlanet != f.hPlanet) ReleaseTileCache (reliefTiles), reliefTiles = nullptr;
		if (!reliefTiles) reliefTiles = InitTileCache (32);
		reliefJobPlanet = f.hPlanet;
		reliefJob = std::async (std::launch::async, [hp = f.hPlanet, up, R, tiles = reliefTiles] {
			Relief r;
			const VECTOR3 ref = fabs (up.y) < 0.999 ? _V(0, 1, 0) : _V(1, 0, 0);
			r.c = up, r.e = unit (crossp (ref, up)), r.n = crossp (up, r.e);
			// the ground every 440 m, the higher of each 2x2
			const int S = RELIEF_SIZE, M = 2 * S;
			const double d = 2.0 * RELIEF_RANGE / M / R;
			const int lvl = 7 + std::clamp ((int)std::log2 (PI * R / (200.0 * 256.0)), 1, 12); // (samples some 200 to 400 m apart; the core's levels count from 7)
			std::vector<float> h (S * S, -1e4f), g (S * S);
			for (int bj = 0; bj < M; bj += 64) for (int bi = 0; bi < M; bi += 64) // (by blocks: few tiles at a time)
				for (int j = bj; j < bj + 64; j++) for (int i = bi; i < bi + 64; i++) {
					VECTOR3 u = unit (up + r.e * ((i + 0.5 - S) * d) + r.n * ((j + 0.5 - S) * d));
					float e = (float)oapiSurfaceElevationEx (hp, atan2 (u.z, u.x), asin (std::clamp (u.y, -1.0, 1.0)), lvl, tiles);
					float &t = h[(j / 2) * S + i / 2];
					t = std::max (t, e);
				}
			// the envelope: a cap over each summit, 120 m lower 1.5 km from it, 470 m at 3 km; smoothed
			const int W = 6;
			const double cell = 2.0 * RELIEF_RANGE / S;
			auto pass = [&](int dx, int dy, auto op) {
				for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
					auto at = [&](int k) { return h[std::clamp (j + k * dy, 0, S - 1) * S + std::clamp (i + k * dx, 0, S - 1)]; };
					g[j * S + i] = op (at);
				}
				h.swap (g);
			};
			auto cap = [&](auto at) {
				float m = at (0);
				for (int k = -W; k <= W; k++) m = std::max (m, (float)(at (k) - 470.0 * (k * cell / 3000.0) * (k * cell / 3000.0)));
				return m;
			};
			auto blur = [](auto at) { return 0.25f * (at (-1) + at (1)) + 0.5f * at (0); };
			pass (1, 0, cap), pass (0, 1, cap);
			pass (1, 0, blur), pass (0, 1, blur);
			r.h = std::move (h);
			return r;
		});
	}
	if (reliefJob.valid () && (wait || reliefJob.wait_for (std::chrono::seconds (0)) == std::future_status::ready)) {
		Relief r = reliefJob.get ();
		if (reliefJobPlanet == f.hPlanet) {
			const int n = RELIEF_SIZE * RELIEF_SIZE;
			vkc::Buffer st = ctx->CreateBuffer (n * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
			uint16_t *p = (uint16_t*)st.mapped;
			for (int i = 0; i < n; i++) {
				// (a half float: 0 and up; lower ground is of no account)
				float v = std::max (r.h[i], 0.0f);
				int ex; float m = std::frexp (v, &ex); // (v = m 2^ex, m 0.5..1)
				p[i] = v < 1.0f ? 0 : (uint16_t)(((ex + 14) << 10) + std::min ((int)((2.0f * m - 1.0f) * 1024.0f), 1023));
			}
			VkImage im = relief.image;
			VkBuffer sb = st.buffer;
			ctx->Upload ([im, sb](VkCommandBuffer cmd) {
				vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
					VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
				VkBufferImageCopy c{};
				c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
				c.imageExtent = { RELIEF_SIZE, RELIEF_SIZE, 1 };
				vkCmdCopyBufferToImage (cmd, sb, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
				vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
					VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
			}, st, n * sizeof(uint16_t));
			// (the first one about a planet: eased in, unless waited for)
			if (!reliefPlanet) reliefWeight = wait ? 1.0 : 0.0;
			reliefPlanet = f.hPlanet, reliefC = r.c, reliefE = r.e, reliefN = r.n;
			changed = true;
		}
	}
	if (reliefPlanet && reliefWeight < 1.0) {
		reliefWeight = std::min (1.0, reliefWeight + vkc::FrameDt (oapiGetSysStep ()) / 1.5);
		if (reliefWeight >= 1.0) changed = true;
	}
	return changed;
}

void VolumetricClouds::UpdateMaps (const Frame &f, double base, double top)
{
	const bool newRelief = UpdateRelief (f);
	VECTOR3 up = unit (f.camPlanet);
	const double texel = 2.0 * RANGE / MAP_SIZE;
	double drift = 0.0;
	for (int k = 0; k < 3; k++) drift = std::max (drift, (double)fabsf (f.windOffset[k] - mapWind[k]));
	if (earthHistValid && !newRelief && mapAge < 8 && length (up * length (mapC) - mapC) < 2.0 * texel && drift < 0.25 * texel &&
		fabs (base - mapBase) < 1.0 && dotp (f.sunDir, mapSun) > cos (0.1 * RAD)) {
		mapAge++;
		return;
	}
	mapAge = 0, mapBase = base, mapSun = f.sunDir;
	for (int k = 0; k < 3; k++) mapWind[k] = f.windOffset[k];

	// a square of +-RANGE around the point below the camera, in the local
	// horizontal frame (planet frame axes: y towards the pole)
	VECTOR3 ref = fabs (up.y) < 0.999 ? _V(0, 1, 0) : _V(1, 0, 0);
	VECTOR3 east = unit (crossp (ref, up)), north = crossp (up, east), C = up * base;
	mapC = C, mapE = east, mapN = north;
	// the planet's cloud tiles into the coverage map
	double H = RANGE;
	Mat4 toMap = Mat4::Identity ();
	toMap.m[0] = east.x / H, toMap.m[4] = east.y / H, toMap.m[8] = east.z / H, toMap.m[12] = -dotp (C, east) / H;
	toMap.m[1] = north.x / H, toMap.m[5] = north.y / H, toMap.m[9] = north.z / H, toMap.m[13] = -dotp (C, north) / H;
	// depth: height above the map plane, clipped beyond +-50 km (the far side
	// of the planet)
	const double DZ = 50e3;
	toMap.m[2] = up.x / (2.0 * DZ), toMap.m[6] = up.y / (2.0 * DZ), toMap.m[10] = up.z / (2.0 * DZ), toMap.m[14] = 0.5 - dotp (C, up) / (2.0 * DZ);
	ctx->BindTarget ({ coverage.image, coverage.view, VK_FORMAT_R8_UNORM, { MAP_SIZE, MAP_SIZE } });
	VkCommandBuffer cmd = ctx->Cmd ();
	VkClearAttachment ca{ VK_IMAGE_ASPECT_COLOR_BIT, 0, {{{ 0.0f, 0.0f, 0.0f, 0.0f }}} };
	VkClearRect cr{ { { 0, 0 }, { MAP_SIZE, MAP_SIZE } }, 0, 1 };
	vkCmdClearAttachments (cmd, 1, &ca, 1, &cr);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, coveragePipe);
	f.clouds->RenderCoverage (toMap, coverageLayout, C, H * 1.5);
	ctx->EndTarget ();

	// the weather and the skip map, then the shadows
	cmd = ctx->Cmd ();
	const VkImageLayout RO = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, GE = VK_IMAGE_LAYOUT_GENERAL;
	const VkPipelineStageFlags2 CS = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, ALL = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	for (VkImage im : { weather.image, skip.image, shadow.image })
		vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, RO, GE, ALL, VK_ACCESS_2_SHADER_READ_BIT, CS, VK_ACCESS_2_SHADER_WRITE_BIT);
	WeatherParams w{};
	w.shell[0] = (float)base, w.shell[1] = (float)top, w.shell[2] = extinction;
	for (int k = 0; k < 3; k++) {
		w.centre[k] = (float)C.data[k], w.east[k] = (float)east.data[k], w.north[k] = (float)north.data[k];
		w.noise[k] = f.windOffset[k], w.sun[k] = (float)f.sunDir.data[k];
	}
	w.centre[3] = (float)H, w.east[3] = (float)MAP_SIZE;
	w.north[3] = (float)f.base;
	if (reliefPlanet) {
		const double s = 1.0 / (2.0 * RELIEF_RANGE), o = f.planetRadius + f.base;
		w.reliefX[0] = (float)(dotp (east, reliefE) * s), w.reliefX[1] = (float)(dotp (north, reliefE) * s), w.reliefX[2] = (float)(dotp (up, reliefE) * o * s + 0.5);
		w.reliefY[0] = (float)(dotp (east, reliefN) * s), w.reliefY[1] = (float)(dotp (north, reliefN) * s), w.reliefY[2] = (float)(dotp (up, reliefN) * o * s + 0.5);
		w.reliefX[3] = (float)reliefWeight;
		// (the clouds go against the noise's drift: Scene::RenderVolumetricClouds)
		VECTOR3 wind = _V(-8.0, 0.0, -5.0);
		double wx = dotp (wind, east), wy = dotp (wind, north), wl = std::max (std::hypot (wx, wy), 1e-3);
		w.noise[3] = (float)(wx / wl), w.sun[3] = (float)(wy / wl);
	}
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, weatherPipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, weatherLayout, 0, 1, &weatherSet, 0, nullptr);
	for (int pass = 0; pass < 2; pass++) {
		w.shell[3] = (float)pass;
		vkCmdPushConstants (cmd, weatherLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(w), &w);
		vkCmdDispatch (cmd, MAP_SIZE / 8, MAP_SIZE / 8, 1);
		// (the shadows read the weather: its layout stays, the set has it as a storage image too)
		if (!pass) vkc::ImageBarrier (cmd, weather.image, VK_IMAGE_ASPECT_COLOR_BIT, GE, GE, CS, VK_ACCESS_2_SHADER_WRITE_BIT, CS, VK_ACCESS_2_SHADER_READ_BIT);
	}
	for (VkImage im : { weather.image, skip.image, shadow.image })
		vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, GE, RO, CS, VK_ACCESS_2_SHADER_WRITE_BIT, ALL, VK_ACCESS_2_SHADER_READ_BIT);
}

void VolumetricClouds::Shell (double cloudAlt, double ground, double camAlt, double &base, double &top, double &layer, double &range)
{
	// the low clouds of a planet like the Earth: from 1.2 km above the ground
	// to towers of 6 km, whatever the altitude its 2D layer is drawn at from
	// space; high decks (Venus, Titan) about their layer
	if (cloudAlt < 10e3) base = ground + 1200.0, top = base + 4800.0;
	else base = cloudAlt - 1500.0, top = cloudAlt + 1500.0;
	// the 2D layer continues them: near their middle, up to its own altitude
	// from space
	double s = std::clamp ((camAlt - MAX_CAM_ALT) / 110e3, 0.0, 1.0);
	layer = cloudAlt < 10e3 ? base + 1500.0 + (cloudAlt - base - 1500.0) * s * s * (3.0 - 2.0 * s) : cloudAlt;
	// (from high up a shorter reach: the 2D layer has taken over below the
	// camera before they end)
	double u = std::clamp ((camAlt - 0.5 * MAX_CAM_ALT) / (0.5 * MAX_CAM_ALT), 0.0, 1.0);
	range = RANGE + (0.85 * MAX_CAM_ALT - RANGE) * u;
}

void VolumetricClouds::Render (const Frame &f)
{
	if (!active) earthHistValid = false; // (not drawn last frame: no history)
	ggHistValid = false; // (the history images are shared)
	active = false;
	if (!enabled || !f.clouds) return;
	if (generation != ctx->SwapchainGeneration () || outPrepass != f.prepass) CreateOutput (f.prepass);

	double R = f.planetRadius;
	double base = R + f.base, top = R + f.top;
	UpdateMaps (f, base, top);

	// ray-march
	VkCommandBuffer cmd = ctx->Cmd ();
	vkc::ImageBarrier (cmd, output.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
		VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
	MarchParams p{};
	p.shell[0] = (float)base, p.shell[1] = (float)top, p.shell[2] = f.range, p.shell[3] = 3.14159265f; // (the sunlight as it is: exposure plan M2)
	for (int k = 0; k < 3; k++) p.mapCentre[k] = (float)mapC.data[k], p.mapEast[k] = (float)mapE.data[k], p.mapNorth[k] = (float)mapN.data[k];
	p.mapCentre[3] = (float)RANGE, p.mapNorth[3] = extinction;
	p.ambient[0] = f.ambient[0], p.ambient[1] = f.ambient[1], p.ambient[2] = f.ambient[2], p.ambient[3] = (float)(frameNo++ % 64);
	p.proj[0] = f.fx, p.proj[1] = f.fy, p.proj[2] = (float)outExtent.width, p.proj[3] = (float)outExtent.height;
	p.noise[0] = f.windOffset[0], p.noise[1] = f.windOffset[1], p.noise[2] = f.windOffset[2];
	// temporal accumulation (clouds.comp): the last frame's camera; none
	// after a jump
	if (earthHistValid && length (f.camPlanet - ggPrevCam) > 5e3) earthHistValid = false;
	uint32_t fi = ctx->FrameIndex ();
	{
		EarthHistCam &hc = *(EarthHistCam*)((char*)ggBuf.mapped + fi * sizeof(GGParams));
		const MATRIX3 &pr = earthHistValid ? ggPrevRot : f.viewToPlanet;
		const double pm[9] = { pr.m11, pr.m21, pr.m31, pr.m12, pr.m22, pr.m32, pr.m13, pr.m23, pr.m33 }; // (columns)
		for (int c = 0; c < 3; c++) {
			for (int k = 0; k < 3; k++) hc.rot[c][k] = (float)pm[c * 3 + k];
			hc.rot[c][3] = 0.0f;
		}
		VECTOR3 pc0 = earthHistValid ? ggPrevCam : f.camPlanet;
		// (the camera's move since, from doubles: clouds.comp History)
		VECTOR3 dc = f.camPlanet - pc0;
		hc.cam[0] = (float)dc.x, hc.cam[1] = (float)dc.y, hc.cam[2] = (float)dc.z, hc.cam[3] = 0.0f;
		// (still for a few frames: the samples kept sharp, only averaged
		// over frames)
		bool still = false;
		if (earthHistValid) {
			VECTOR3 fz = _V(f.viewToPlanet.m13, f.viewToPlanet.m23, f.viewToPlanet.m33), pz = _V(pr.m13, pr.m23, pr.m33);
			still = length (f.camPlanet - pc0) < 1.0 && dotp (fz, pz) > cos (0.02 * RAD) && oapiGetTimeAcceleration () < 2.0;
		}
		earthStill = still ? earthStill + 1 : 0;
		p.hist[0] = (float)(fi * sizeof(GGParams) / 16), p.hist[1] = (float)ggParity;
		p.hist[2] = !earthHistValid ? 0.0f : earthStill >= 4 ? 2.0f : 1.0f;
		static const bool temporal = !getenv ("ORBITER_VK_CLOUD_TEMPORAL") || atoi (getenv ("ORBITER_VK_CLOUD_TEMPORAL")) != 0; // (0: each frame's march as it is, for comparisons)
		if (!temporal) p.hist[2] = -1.0f;
		static_assert (sizeof(GGParams) % 16 == 0, "GGParams: whole vec4s");
		// (the history written last frame, read now)
		VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
		mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, mb.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
		mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, mb.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
		VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		dep.memoryBarrierCount = 1, dep.pMemoryBarriers = &mb;
		vkCmdPipelineBarrier2 (cmd, &dep);
	}
	VkDescriptorSet sets[2] = { marchSet, f.atmSet };
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, marchPipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, marchLayout, 0, 2, sets, 0, nullptr);
	vkCmdPushConstants (cmd, marchLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(p), &p);
	vkCmdDispatch (cmd, (outExtent.width + 7) / 8, (outExtent.height + 7) / 8, 1);
	vkc::ImageBarrier (cmd, output.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	memcpy (shadowMap, p.mapCentre, sizeof(shadowMap));
	memcpy (shadowNoise, p.noise, sizeof(shadowNoise));
	shadowShell[0] = p.shell[0], shadowShell[1] = p.shell[1], shadowShell[2] = extinction, shadowShell[3] = (float)(R + f.layerAlt);
	ggPrevCam = f.camPlanet, ggPrevRot = f.viewToPlanet;
	earthHistValid = true;
	ggParity ^= 1;
	active = true;
}

void VolumetricClouds::Composite (const float prm[20])
{
	if (!active) return;
	VkCommandBuffer cmd = ctx->Cmd ();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compPipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compLayout, 0, 1, &compSet, 0, nullptr);
	vkCmdPushConstants (cmd, compLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 20 * sizeof(float), prm);
	vkCmdDraw (cmd, 3, 1, 0, 0);
}

// ======================================================================
// Gas giants

double VolumetricClouds::Decks::Top () const
{
	double t = 0.0;
	for (const Deck &d : decks) t = std::max (t, d.top);
	return std::max (t, towerTop);
}

double VolumetricClouds::Decks::CloudTop () const
{
	double t = -1e30;
	for (const Deck &d : decks) if (d.ext >= 1e-4) t = std::max (t, d.top);
	return t > -1e30 ? t : 0.0;
}

double VolumetricClouds::Decks::ColumnAbove (double alt, double mu) const
{
	double tau = 0.0;
	for (const Deck &d : decks)
		tau += d.ext * 0.35 * d.coverage * std::clamp (d.top - std::max (alt, d.base), 0.0, d.top - d.base);
	tau += hazeExt * hazeH * exp (-alt / hazeH);
	return tau / std::max (mu, 0.08);
}

double VolumetricClouds::Decks::Light (double alt, double mu, double bar, double *direct) const
{
	const double GC = 0.85;
	double ta = GasAbs (1, bar), ts = gasRay[1] * bar, te = ta + ts;
	for (const Deck &d : decks) {
		double tau = d.ext * 0.35 * d.coverage * std::clamp (d.top - std::max (alt, d.base), 0.0, d.top - d.base);
		te += tau, ta += tau * (1.0 - d.albedo[1]), ts += tau * d.albedo[1] * (1.0 - GC);
	}
	double th = hazeExt * hazeH * exp (-alt / hazeH);
	te += th, ta += th * (1.0 - haze[1]), ts += th * haze[1] * 0.4;
	double m = std::max (mu, 0.08);
	double dir = exp (-te / m);
	double tot = exp (-sqrt (3.0 * ta * (ta + ts))) / (1.0 + 0.75 * ts / m);
	if (direct) *direct = dir;
	return std::max (dir, tot);
}

bool VolumetricClouds::LoadDecks (const char *planet, Decks &dk)
{
	std::ifstream ifs (std::string ("Config/VK/GasGiant/") + planet + ".cfg");
	if (!ifs) return false;
	dk = Decks();
	std::string line;
	while (std::getline (ifs, line)) {
		size_t c = line.find (';');
		if (c != std::string::npos) line.erase (c);
		std::istringstream ss (line);
		std::string key;
		if (!(ss >> key)) continue;
		if (key == "LAYER") {
			Deck d{};
			int towers = 0;
			if (ss >> d.base >> d.top >> d.ext >> d.scale >> d.albedo[0] >> d.albedo[1] >> d.albedo[2] >> d.coverage >> d.contrast >> towers) {
				d.towers = towers != 0;
				if (!(ss >> d.holes)) d.holes = 0.0f;
				if (!(ss >> d.stretch)) d.stretch = 1.0f;
				if (dk.decks.size() < (size_t)GG_LAYERS) dk.decks.push_back (d);
			}
		} else if (key == "HAZE") ss >> dk.haze[0] >> dk.haze[1] >> dk.haze[2] >> dk.hazeExt >> dk.hazeH;
		else if (key == "TOWERTOP") ss >> dk.towerTop;
		else if (key == "STRETCH") ss >> dk.stretch;
		else if (key == "TINT") ss >> dk.tint;
		else if (key == "CHROMO") ss >> dk.chromoBase >> dk.chromoTop >> dk.chromoStrength;
		else if (key == "FOLDS") ss >> dk.folds >> dk.lanes;
		else if (key == "REACH") ss >> dk.reach;
		else if (key == "POPUPS") ss >> dk.popups;
		else if (key == "GAS") {
			ss >> dk.gasAbs[0] >> dk.gasAbs[1] >> dk.gasAbs[2] >> dk.gasRay[0] >> dk.gasRay[1] >> dk.gasRay[2];
			float d[3];
			double p;
			if (ss >> d[0] >> d[1] >> d[2] >> p) memcpy (dk.gasDeep, d, sizeof(d)), dk.gasDeepP = p;
		}
		else if (key == "VORTEX") ss >> dk.vortexV >> dk.vortexCore >> dk.towerSpin >> dk.vortexTwist;
	}
	return !dk.decks.empty();
}

void VolumetricClouds::RenderGasGiant (const GasGiantFrame &f)
{
	if (!active) ggHistValid = false; // (not drawn last frame: no history)
	earthHistValid = false; // (the history images are shared)
	active = false;
	if (!enabled || !f.decks || f.decks->decks.empty()) return;
	if (generation != ctx->SwapchainGeneration () || outPrepass != f.prepass) CreateOutput (f.prepass);
	const Decks &dk = *f.decks;
	const double R = f.radius;
	// the march's reach: 2000 km, from high above to the horizon (the
	// decks fade into the planet map beyond)
	double cl = length (f.camPlanet);
	const double RANGE = std::max (2000e3, sqrt (std::max (cl * cl - R * R, 0.0)) + 2000e3);
	// (fading out towards their reach, their folds first: the map's own
	// look where the cloud layer takes over)
	double hRel = (cl - R - dk.Top ()) / dk.reach;
	ggOpacity = (float)std::clamp ((1.0 - hRel) / 0.3, 0.0, 1.0);
	float foldFade = (float)std::clamp ((0.7 - hRel) / 0.4, 0.0, 1.0);

	uint32_t fi = ctx->FrameIndex ();
	GGParams &g = ((GGParams*)ggBuf.mapped)[fi];
	memset (&g, 0, sizeof(g));
	// the jets at the clouds, and their share at each deck's height
	double clng = atan2 (f.camPlanet.z, f.camPlanet.x), clat = asin (std::clamp (f.camPlanet.y / cl, -1.0, 1.0));
	double ujMax = 0.0, latMax = 0.0;
	for (int i = 0; i < 64; i++) {
		double lat = (-90.0 + 180.0 * i / 63.0) * RAD;
		g.jets[i] = (float)oapiGetWindVector (f.hPlanet, clng, lat, 0.0, 0).x;
		if (fabs (g.jets[i]) > ujMax) ujMax = fabs (g.jets[i]), latMax = lat;
	}
	for (size_t i = 0; i < dk.decks.size(); i++) {
		const Deck &d = dk.decks[i];
		g.layer[i][0] = (float)(R + d.base), g.layer[i][1] = (float)(R + d.top);
		g.layer[i][2] = (float)d.ext, g.layer[i][3] = (float)(1.0 / d.scale);
		for (int k = 0; k < 3; k++) g.albedo[i][k] = d.albedo[k];
		g.albedo[i][3] = d.coverage;
		g.lmisc[i][0] = d.contrast, g.lmisc[i][1] = d.stretch, g.lmisc[i][3] = d.holes;
		double um = oapiGetWindVector (f.hPlanet, clng, latMax, 0.5 * (d.base + d.top), 0).x;
		g.lmisc[i][2] = ujMax > 0.0 ? (float)(um / oapiGetWindVector (f.hPlanet, clng, latMax, 0.0, 0).x) : 1.0f;
	}
	for (int k = 0; k < 3; k++) g.haze[k] = dk.haze[k];
	g.haze[3] = (float)dk.hazeExt;
	g.hazeH[0] = (float)dk.hazeH, g.hazeH[1] = (float)dk.decks.size();
	g.hazeH[2] = (float)fmod (f.time, 1e5), g.hazeH[3] = (float)RANGE;
	// the storm cells within range (their towers)
	STORMCELL cells[GG_STORMS];
	// (within 2000 km: their towers and moats; beyond, too small to matter)
	int ns = oapiGetStormCells (f.hPlanet, clng, clat, std::min (RANGE, 2000e3), cells, GG_STORMS);
	for (int i = 0; i < ns; i++) {
		double cla = cos (cells[i].lat);
		g.storm[i][0] = (float)(cla * cos (cells[i].lng)), g.storm[i][1] = (float)sin (cells[i].lat), g.storm[i][2] = (float)(cla * sin (cells[i].lng));
		g.storm[i][3] = (float)cells[i].radius;
		g.stormP[i][0] = (float)cells[i].strength;
		g.stormP[i][1] = (float)(cells[i].id & 0xffffffu); // (exact in a float)
	}
	g.misc[0] = (float)ns, g.misc[1] = f.surfaceInPrepass ? 1.0f : 0.0f, g.misc[2] = (float)R, g.misc[3] = (float)(R + dk.towerTop);
	// the storms' towers: six per cell about its centre (stable: hashed
	// from the cell's identity), rising from the lowest deck's base
	int nt = 0;
	double baseR = R + dk.decks.back().base, topR = R + dk.towerTop;
	for (int i = 0; i < ns && nt < GG_TOWERS; i++) {
		VECTOR3 c = _V(g.storm[i][0], g.storm[i][1], g.storm[i][2]);
		VECTOR3 e = unit (_V(-c.z, 0.0, c.x)), n = crossp (c, e);
		double Rc = cells[i].radius, s = cells[i].strength;
		for (int k = 0; k < 6 && nt < GG_TOWERS; k++) {
			uint32_t h0 = Pcg (cells[i].id * 8u + (uint32_t)k), h1 = Pcg (h0);
			double th = PI2 * Unit16 (h0), dist = 0.45 * Rc * sqrt (Unit16 (h0 >> 16));
			VECTOR3 tdir = unit (c + (e * cos (th) + n * sin (th)) * (dist / R));
			g.tower[nt][0] = (float)tdir.x, g.tower[nt][1] = (float)tdir.y, g.tower[nt][2] = (float)tdir.z;
			g.tower[nt][3] = (float)(1.8 * Rc * (0.05 + 0.06 * Unit16 (h1)) * (0.6 + 0.4 * s)); // (the column's radius: wide, cumulonimbus)
			g.towerP[nt][0] = (float)(baseR + (topR - baseR) * (0.55 + 0.45 * Unit16 (h1 >> 16)) * (0.7 + 0.3 * s));
			g.towerP[nt][1] = (float)s;
			g.towerP[nt][2] = (float)(7.1 * k + 3.3 * (cells[i].id % 97));
			g.towerP[nt][3] = 0.0f;
			nt++;
		}
		// (the cell's tallest tower carries its anvil: one per storm)
		int first = nt - 6 < 0 ? 0 : nt - 6, best = first;
		for (int k = first; k < nt; k++) if (g.towerP[k][0] > g.towerP[best][0]) best = k;
		if (nt > first) g.towerP[best][3] = 1.0f;
	}
	g.misc2[3] = (float)nt;

	// Lightning: each tower flashes at random (more often the stronger its
	// storm), decided per 0.1 s of simulated time from hashes (the same
	// flashes at any frame rate); a flash lasts 0.2-0.5 s, two to four
	// strokes, somewhere in the tower's column between its base (the water
	// deck) and 20 km below the 1-bar level
	flashes.clear ();
	// (the flashes heard: forgotten when long over)
	for (auto it = heardFlashes.begin (); it != heardFlashes.end (); ) it = f.time - it->second > 5.0 || it->second > f.time + 1.0 ? heardFlashes.erase (it) : std::next (it);
	{
		const double SLOT = 0.1, MAXDUR = 0.6;
		double t = f.time;
		VECTOR3 pp;
		MATRIX3 prot;
		oapiGetGlobalPos (f.hPlanet, &pp);
		oapiGetRotationMatrix (f.hPlanet, &prot);
		struct Lit { VECTOR3 pl; double b; uint32_t seed; VECTOR3 up, out, n, edge; };
		std::vector<Lit> lit;
		for (int i = 0; i < nt; i++) {
			double s = g.towerP[i][1];
			double rate = 0.5 * s * s; // [1/s] (Juno: flashes every second or so in active storms)
			VECTOR3 c = _V(g.tower[i][0], g.tower[i][1], g.tower[i][2]);
			if (length (c * R - f.camPlanet) > 600e3) continue;
			VECTOR3 e = unit (_V(-c.z, 0.0, c.x)), n = crossp (c, e);
			uint32_t id = Pcg ((uint32_t)(g.towerP[i][2] * 10.0f) + 0x9e37u); // (the tower's identity: stable)
			for (int64_t k = (int64_t)floor ((t - MAXDUR) / SLOT); k <= (int64_t)floor (t / SLOT); k++) {
				uint32_t h0 = Pcg (id ^ Pcg ((uint32_t)k)), h1 = Pcg (h0), h2 = Pcg (h1), h3 = Pcg (h2);
				if (Unit16 (h0) >= rate * SLOT) continue;
				double t0 = (k + Unit16 (h0 >> 16)) * SLOT, dur = 0.2 + 0.3 * Unit16 (h1);
				double age = t - t0;
				if (age < 0.0 || age > dur) continue;
				// (strokes: sharp rises, quick decays)
				int ns = 2 + (int)(Unit16 (h1 >> 16) * 2.99);
				double b = 0.0;
				for (int j = 0; j < ns; j++) {
					double ts = dur * j / ns + 0.03 * Unit16 (Pcg (h3 + j));
					if (age >= ts) b = std::max (b, exp (-(age - ts) / 0.04));
				}
				double alt = (dk.decks.back().base + 10e3) + (std::min (-20e3, dk.towerTop) - dk.decks.back().base - 10e3) * Unit16 (h2);
				double lean = 0.35 * (alt - dk.decks.back().base);
				double rt = g.tower[i][3], a = PI2 * Unit16 (h2 >> 16), rr = 0.5 * rt * Unit16 (h3);
				VECTOR3 pl = c * (R + alt) + e * (lean + rr * cos (a)) + n * (rr * sin (a));
				VECTOR3 out = unit (e * cos (a) + n * sin (a));
				// its thunder (the core's sound: the channel's N-waves, heard as
				// they arrive), posted once per flash, within 100 km: its channel
				// 10-25 km from the tower's flank out into the clear air, some 10x
				// Earth lightning's energy per metre (Juno, Galileo: Jupiter's
				// flashes are the stronger)
				const uint64_t key = ((uint64_t)id << 32) | (uint32_t)k;
				if (!heardFlashes.count (key) && length (pl - f.camPlanet) < 100e3) {
					heardFlashes[key] = t;
					VECTOR3 flank = c * (R + alt) + e * lean + out * (0.9 * rt);
					VECTOR3 way = unit (out + c * (0.6 * (Unit16 (h3 >> 8) - 0.5)));
					VECTOR3 gs = pp + mul (prot, flank), gd = mul (prot, way);
					oapiAudioLightning (f.hPlanet, gs, gd, 10e3 + 15e3 * Unit16 (h3 >> 4), 1e6, ns, dur, h3);
				}
				lit.push_back ({ pl, b * (0.5 + 0.5 * Unit16 (h3 >> 16)), Pcg (h3 ^ 0x5bd1e995u), c, out, unit (n * cos (a) - e * sin (a)),
					c * (R + alt) + e * lean + out * (0.9 * rt) }); // (the tower's flank, out from the flash)
			}
		}
		// (a test flash ahead of the camera, lit throughout: tuning the
		// channels' look; ORBITER_VK_GG_TESTFLASH = its distance [m])
		if (const char *tf = getenv ("ORBITER_VK_GG_TESTFLASH")) {
			VECTOR3 fwd = _V(f.viewToPlanet.m13, f.viewToPlanet.m23, f.viewToPlanet.m33), up = unit (f.camPlanet);
			VECTOR3 side = unit (crossp (up, fwd));
			VECTOR3 pl = f.camPlanet + fwd * atof (tf);
			lit.push_back ({ pl, 1.0, 0x1234567u, up, side, unit (crossp (side, up)), pl });
		}
		std::sort (lit.begin(), lit.end(), [&](const Lit &a, const Lit &b) {
			return length (a.pl - f.camPlanet) < length (b.pl - f.camPlanet); });
		int nf = std::min ((int)lit.size(), GG_FLASHES);
		for (int i = 0; i < nf; i++) {
			g.flash[i][0] = (float)lit[i].pl.x, g.flash[i][1] = (float)lit[i].pl.y, g.flash[i][2] = (float)lit[i].pl.z;
			g.flash[i][3] = (float)lit[i].b;
			flashes.push_back ({ pp + mul (prot, lit[i].pl), lit[i].b });
		}
		g.flashInfo[0] = (float)nf, g.flashInfo[1] = 5e3f;

		// the channels of the flashes near the camera: a stroke 10-25 km
		// long from the tower's flank by the flash into the clear air beside
		// it (outwards from its axis, tilted up or down), jagged
		// (midpoint displacement), with two branches (the same channel
		// through the flash's strokes)
		int nv = 0;
		auto rnd = [](uint32_t &h) { h = Pcg (h); return Unit16 (h) * 2.0 - 1.0; };
		const int NSEG = 32, NBR = 3, BRSEG = 9;
		for (int i = 0; i < nf && nv + NSEG + 1 + NBR * (BRSEG + 1) <= GG_BOLTV; i++) {
			const Lit &l = lit[i];
			if (l.b < 0.02 || length (l.pl - f.camPlanet) > 400e3) continue;
			uint32_t h = l.seed;
			double len = 10e3 + 15e3 * (0.5 + 0.5 * rnd (h));
			VECTOR3 axis = unit (l.out + l.up * (0.4 * rnd (h)) + l.n * (0.3 * rnd (h)));
			// (rough at all scales: the displacement falling off slower than
			// the segments shorten)
			VECTOR3 p[NSEG + 1];
			p[0] = l.edge, p[NSEG] = l.edge + axis * len;
			for (int step = NSEG; step > 1; step /= 2)
				for (int a = 0; a < NSEG; a += step) {
					double amp = 0.22 * len * pow ((double)step / NSEG, 0.7);
					p[a + step / 2] = (p[a] + p[a + step]) * 0.5 + l.up * (amp * rnd (h)) + l.n * (amp * rnd (h)) + axis * (0.3 * amp * rnd (h));
				}
			auto put = [&](const VECTOR3 &v, double b) {
				g.bolt[nv][0] = (float)v.x, g.bolt[nv][1] = (float)v.y, g.bolt[nv][2] = (float)v.z, g.bolt[nv][3] = (float)b; nv++; };
			for (int k = 0; k <= NSEG; k++) put (p[k], k == 0 ? -l.b : l.b);
			for (int br = 0; br < NBR; br++) {
				int a = 4 + (int)((0.5 + 0.5 * rnd (h)) * (NSEG - 8));
				VECTOR3 q = p[a], dir = unit (axis + l.up * rnd (h) + l.n * rnd (h));
				double seg = len * (0.25 + 0.15 * rnd (h)) / BRSEG;
				put (q, -0.4 * l.b);
				for (int k = 0; k < BRSEG; k++) {
					dir = unit (dir + (l.up * rnd (h) + l.n * rnd (h) + axis * rnd (h)) * 0.7);
					q += dir * seg;
					put (q, 0.4 * l.b * (1.0 - (double)k / (BRSEG + 1)));
				}
			}
		}
		g.boltInfo[0] = (float)nv;
	}
	g.misc2[0] = (float)dk.stretch, g.misc2[1] = (float)dk.tint, g.misc2[2] = (float)f.floorRadius;
	// the planet map as seen from afar: the cloud layer's (it turns against
	// the planet); its colours with the haze and the gas above each deck
	// taken out (their absorption, there and back at about 40 degrees
	// elevation): the decks' own colours, seen through them, match the map
	{
		const bool *hc = (const bool*)oapiGetObjectParam (f.hPlanet, OBJPRM_PLANET_HASCLOUDS);
		const double *rot = (const double*)oapiGetObjectParam (f.hPlanet, OBJPRM_PLANET_CLOUDROTATION);
		g.mapInfo[0] = hc && *hc && rot ? (float)*rot : 0.0f;
		for (size_t i = 0; i <= dk.decks.size(); i++) {
			double top = i < dk.decks.size() ? dk.decks[i].top : dk.chromoTop; // (the last: the chromophores')
			ATMPARAM prm;
			oapiGetPlanetAtmParams (f.hPlanet, R + top, &prm);
			double bar = prm.p / 1e5;
			for (int k = 0; k < 3; k++) {
				double tau = dk.GasAbs (k, bar) + dk.hazeExt * dk.hazeH * exp (-top / dk.hazeH) * (1.0 - dk.haze[k]);
				for (const Deck &d : dk.decks)
					if (d.ext < 2e-5 && d.top > top)
						tau += d.ext * 0.5 * d.coverage * (d.top - std::max (d.base, top)) * (1.0 - d.albedo[k]);
				(i < dk.decks.size() ? g.mapCal[i] : g.chromoCal)[k] = (float)exp (std::min (2.0 * tau / 0.65, 2.0));
			}
		}
		g.chromo[0] = (float)(R + dk.chromoBase), g.chromo[1] = (float)(R + dk.chromoTop), g.chromo[2] = (float)dk.chromoStrength;
		g.chromo[3] = dk.folds * foldFade, g.chromoCal[3] = dk.lanes * foldFade;
		g.mapInfo[1] = ggOpacity;
		g.mapInfo[2] = (float)std::clamp ((hRel - 0.2) / 0.4, 0.0, 1.0);
	}
	// the gas: pressure from the floor to above the decks, absorption and
	// scattering per bar
	{
		double r0 = f.floorRadius, r1 = R + std::max (dk.Top (), dk.towerTop) + 20e3, dr = (r1 - r0) / 15.0;
		for (int i = 0; i < 16; i++) {
			ATMPARAM prm;
			oapiGetPlanetAtmParams (f.hPlanet, r0 + dr * i, &prm);
			g.pres[i] = (float)std::log2 (std::max (prm.p, 1e-3) / 1e5);
		}
		g.presInfo[0] = (float)r0, g.presInfo[1] = (float)dr;
		for (int k = 0; k < 3; k++) g.gasK[k] = dk.gasAbs[k], g.rayK[k] = dk.gasRay[k], g.gasD[k] = dk.gasDeep[k];
		g.gasD[3] = (float)dk.gasDeepP;
		for (int k = 0; k < 3; k++) g.mapLevels[k] = dk.mapLevels[k];
		// (the pop-up clouds rise from the highest cloud deck)
		for (size_t i = 0; i < dk.decks.size() && dk.popups > 0.0f; i++)
			if (dk.decks[i].ext >= 2e-5) {
				g.popup[0] = dk.popups, g.popup[1] = (float)i;
				g.popup[2] = (float)(R + dk.decks[i].top - 4e3), g.popup[3] = (float)(R + dk.decks[i].top + 16e3);
				break;
			}
		g.vortex[0] = (float)dk.vortexV, g.vortex[1] = (float)dk.vortexCore, g.vortex[2] = (float)dk.towerSpin, g.vortex[3] = (float)dk.vortexTwist;
	}

	// the last frame's camera (temporal accumulation; not after a jump)
	if (ggHistValid && length (f.camPlanet - ggPrevCam) > 50e3) ggHistValid = false;
	const MATRIX3 &pr = ggHistValid ? ggPrevRot : f.viewToPlanet;
	const double pm[9] = { pr.m11, pr.m21, pr.m31, pr.m12, pr.m22, pr.m32, pr.m13, pr.m23, pr.m33 }; // (columns)
	for (int c = 0; c < 3; c++) for (int k = 0; k < 3; k++) g.prevRot[c][k] = (float)pm[c * 3 + k];
	VECTOR3 pc0 = ggHistValid ? ggPrevCam : f.camPlanet;
	{
		// (the camera's move since, from doubles: ggclouds.comp History - its
		// positions, some 7e7 m from Jupiter's centre, resolve 8 m in floats)
		VECTOR3 dc = f.camPlanet - pc0;
		g.prevCam[0] = (float)dc.x, g.prevCam[1] = (float)dc.y, g.prevCam[2] = (float)dc.z, g.prevCam[3] = ggHistValid ? 1.0f : 0.0f;
	}
	// (half the tiles marched per frame only with the camera nearly still:
	// moving fast, the reprojected tiles would not match the marched ones)
	// (still for several frames: a camera moved only every other frame
	// is not still)
	bool still = false;
	if (ggHistValid) {
		VECTOR3 fz = _V(f.viewToPlanet.m13, f.viewToPlanet.m23, f.viewToPlanet.m33), pz = _V(pr.m13, pr.m23, pr.m33);
		// (nor with lightning: the light changes from frame to frame)
		still = length (f.camPlanet - pc0) < 200.0 && dotp (fz, pz) > cos (0.05 * RAD) && g.flashInfo[0] == 0.0f
			&& oapiGetTimeAcceleration () < 2.0; // (nor with the clouds moving fast)
	}
	ggStill = still ? ggStill + 1 : 0;
	if (ggStill >= 4) g.prevCam[3] = 2.0f;

	VkCommandBuffer cmd = ctx->Cmd ();
	vkc::ImageBarrier (cmd, output.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
		VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
	{
		// (the history written last frame, read now)
		VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
		mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, mb.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
		mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, mb.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
		VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		dep.memoryBarrierCount = 1, dep.pMemoryBarriers = &mb;
		vkCmdPipelineBarrier2 (cmd, &dep);
	}
	GGPush p{};
	p.proj[0] = f.fx, p.proj[1] = f.fy, p.proj[2] = (float)outExtent.width, p.proj[3] = (float)outExtent.height;
	p.ambient[0] = f.sky[0], p.ambient[1] = f.sky[1], p.ambient[2] = f.sky[2], p.ambient[3] = (float)(frameNo++ % 64);
	p.slot[0] = (float)fi, p.slot[1] = (float)ggParity;
	VkDescriptorSet sets[2] = { marchSet, f.atmSet };
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, ggPipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, marchLayout, 0, 2, sets, 0, nullptr);
	vkCmdPushConstants (cmd, marchLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(p), &p);
	vkCmdDispatch (cmd, (outExtent.width + 7) / 8, (outExtent.height + 7) / 8, 1);
	vkc::ImageBarrier (cmd, output.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	shadowMap[3] = 0.0f; // (no coverage map: the planet's 2D cloud shadows)
	ggPrevCam = f.camPlanet, ggPrevRot = f.viewToPlanet;
	ggHistValid = true;
	ggParity ^= 1;
	active = true;
}
