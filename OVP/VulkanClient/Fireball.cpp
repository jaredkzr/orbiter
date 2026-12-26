// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Fireball.h"
#include "GfxSettings.h"
#include "OrbiterAPI.h"
#include <algorithm>
#include <cmath>
#include <cstring>

#include "fireball_grid.comp.h"
#include "fireball_sun.comp.h"
#include "fireball.vert.h"
#include "fireball.frag.h"
#include "fireball_comp.frag.h"
#include "crashcolumn.comp.h"
#include "crashcolumn_sun.comp.h"
#include "crashcolumn.frag.h"
#include "post.vert.h"

struct FireballRenderer::Params { // fireball.glsl
	float toBall[16]; // view -> ball space [m]
	float centre[4];  // view space, r
	float boxMin[4];  // ball space [m], slab
	float boxMax[4];  // step [m]
	float shape[4];   // r, R, elongation, lift
	float axis[4];    // ball space, ground (ball z)
	float time[4];    // age, u, t_f, seed
	float heat[4];    // hottest [K], burn-out base, flash, density
	float flow[4];    // ring's turn [rad], ring radius / r, churn, extinction scale
	float tune[4];    // (ORBITER_VK_FIREBALL_TUNE)
	float mode[4];    // the free cloud (1), its scale [m], its peak extinction [1/m], its flash (0..1)
	float asym[4];    // its lean (ball space xy, per unit height), the finest octave's weight, its blend weight (thin air: its share)
	float adv[4];     // the noise carried outward, two phases cross-faded (phase 4c): A's scale and weight, B's scale and weight
	float adv2[4];    // the ring's turn since each phase began [rad] (A, B); each phase's number (its seed) (A, B)
	float below[4];   // the fire burning on the ground under it: where (ball space) [m], its light on what is close (0: none)
	float below2[4];  // its size [m], how far its soot is torn apart (0..1)
};

struct FireballRenderer::ColParams { // crashcolumn.glsl
	float toCol[16];  // view -> column space [m]
	float centre[4];  // view space, the fire's age [s]
	float boxMin[4];  // column space [m], slab
	float boxMax[4];  // the march's steps, a factor
	float size[4];    // the spill's half axes [m], the column's top [m], opacity
	float rise[4];    // A [m], tau [s], p, widening per metre
	float wind[4];    // [m/s], taken on within [s], seed
	float burn[4];    // start, whole spill until, last pool until [s]
	float light[4];   // [m], brightness
	float light2[4];  // [m], the finest octave's weight, the flames' height / the half width
	float pool[4][4]; // where (half axes), radius (half width), until [s]
};

namespace {
	// a smoothstep of x over 0..1 (clamped)
	double Smooth01 (double x) { x = std::clamp (x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }
	constexpr VkFormat HALF_FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;
	constexpr VkFormat OCC_FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;

	// the faces of a box (axes ex, ey, ez about c), two triangles each
	void BoxFaces (const VECTOR3 &c, const VECTOR3 &ex, const VECTOR3 &ey, const VECTOR3 &ez, const double lo[3], const double hi[3], float *out)
	{
		static const int faces[6][4] = { { 0, 1, 3, 2 }, { 4, 6, 7, 5 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 5, 7, 3 } };
		for (auto &f : faces)
			for (int i : { f[0], f[1], f[2], f[0], f[2], f[3] }) {
				VECTOR3 v = c + ex * ((i & 1) ? hi[0] : lo[0]) + ey * ((i & 2) ? hi[1] : lo[1]) + ez * ((i & 4) ? hi[2] : lo[2]);
				*out++ = (float)v.x, *out++ = (float)v.y, *out++ = (float)v.z;
			}
	}

	// debugging factors of the model and the march (ORBITER_VK_FIREBALL_TUNE=
	// raggedness,warp,erosion,emission[,extinction[,churn[,flow]]]: 1 = as tuned)
	void Tune (float t[4], float &sigma, float &churn, float &flow)
	{
		static float v[7] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
		static bool read = false;
		if (!read) {
			read = true;
			if (const char *e = getenv ("ORBITER_VK_FIREBALL_TUNE"))
				sscanf (e, "%f,%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]);
		}
		for (int i = 0; i < 4; i++) t[i] = v[i];
		sigma = v[4], churn = v[5], flow = v[6];
	}
}

void FireballRenderer::ModelTemps (double u, double &Th, double &Ts)
{
	// its temperature: the hottest gas (its core) cooling as it burns
	// (2350 K as it ignites, 2150 at full size, 1750 by 0.9 t_f, 1500
	// burned out), its surface's (the mixing layer, what is mostly seen:
	// 1890 K to 1700 K, a bright saturated orange under the march's
	// knee - at 1690 K it was a dark orange and the ball's area was all
	// its yellow-white cores - FbPlanck)
	static const double ku[] = { 0.0, 0.1, 0.25, 0.6, 0.9, 1.2, 1.8, 2.4 };
	static const double kT[] = { 2350.0, 2250.0, 2150.0, 2000.0, 1800.0, 1550.0, 1150.0, 700.0 }; // (its core)
	static const double kS[] = { 1890.0, 1860.0, 1830.0, 1780.0, 1700.0, 1540.0, 1130.0, 700.0 }; // (its surface: the mixing layer)
	Th = kT[7], Ts = kS[7];
	if (u < 0.0) u = 0.0;
	for (int k = 0; k < 7; k++)
		if (u < ku[k + 1]) {
			double f = (u - ku[k]) / (ku[k + 1] - ku[k]);
			Th = kT[k] + (kT[k + 1] - kT[k]) * f, Ts = kS[k] + (kS[k + 1] - kS[k]) * f;
			break;
		}
}

double FireballRenderer::RingTurn (double u, double tf, double R, double g)
{
	// (the integral of Lift: u - a sqrt(pi)/2 erf(u/a))
	u = Pace (std::max (u, 0.0));
	double I = u - LIFT_U * 0.886226925 * std::erf (u / LIFT_U);
	return 1.4 * sqrt (g / std::max (R, 1.0)) * tf * I;
}

bool FireballRenderer::Init (vkc::Context *c, VkDescriptorSetLayout frameLayout, VkDescriptorSetLayout atmLayout,
	VkImageView shapeNoise, VkImageView detailNoise)
{
	ctx = c;
	shapeView = shapeNoise, detailView = detailNoise;
	ApplySettings ();
	buf = ctx->CreateBuffer (sizeof(Params) * MAX_MARCHED * vkc::FRAMES_IN_FLIGHT, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
	memset (buf.mapped, 0, sizeof(Params) * MAX_MARCHED * vkc::FRAMES_IN_FLIGHT);
	colBuf = ctx->CreateBuffer (sizeof(ColParams) * MAX_COLUMNS * vkc::FRAMES_IN_FLIGHT, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
	memset (colBuf.mapped, 0, sizeof(ColParams) * MAX_COLUMNS * vkc::FRAMES_IN_FLIGHT);

	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &linearClamp));
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &repeatSampler));
	sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &nearestClamp));

	const VkDescriptorType SI = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, CI = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	const VkShaderStageFlags CS = VK_SHADER_STAGE_COMPUTE_BIT, FS = VK_SHADER_STAGE_FRAGMENT_BIT;
	auto makeLayout = [this](const std::vector<VkDescriptorSetLayoutBinding> &b) {
		VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
		lci.bindingCount = (uint32_t)b.size (), lci.pBindings = b.data ();
		VkDescriptorSetLayout l;
		VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &l));
		return l;
	};
	// compute: the grids (written A, B, C; A read), the noise, the buffer
	compSetLayout = makeLayout ({ { 0, SI, 1, CS, nullptr }, { 1, SI, 1, CS, nullptr }, { 2, SI, 1, CS, nullptr },
		{ 3, CI, 1, CS, nullptr }, { 4, CI, 1, CS, nullptr }, { 5, CI, 1, CS, nullptr }, { 6, SB, 1, CS, nullptr } });
	// march: the buffer, the grids, the noise, the prepass
	marchSetLayout = makeLayout ({ { 0, SB, 1, FS, nullptr }, { 1, CI, 1, FS, nullptr }, { 2, CI, 1, FS, nullptr },
		{ 3, CI, 1, FS, nullptr }, { 4, CI, 1, FS, nullptr }, { 5, CI, 1, FS, nullptr }, { 6, CI, 1, FS, nullptr } });
	// composite: the half-size images, the prepass, the smoke in front
	compoSetLayout = makeLayout ({ { 0, CI, 1, FS, nullptr }, { 1, CI, 1, FS, nullptr }, { 2, CI, 1, FS, nullptr },
		{ 3, CI, 1, FS, nullptr }, { 4, CI, 1, FS, nullptr } });
	VkDescriptorPoolSize ps[3] = { { SI, 2 * 3 }, { CI, 2 * (4 + 6) + 5 * vkc::FRAMES_IN_FLIGHT }, { SB, 2 * 2 } };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = 4 + vkc::FRAMES_IN_FLIGHT, pci.poolSizeCount = 3, pci.pPoolSizes = ps;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));
	VkDescriptorSetLayout ls[4 + vkc::FRAMES_IN_FLIGHT] = { compSetLayout, marchSetLayout, compSetLayout, marchSetLayout };
	for (uint32_t i = 0; i < vkc::FRAMES_IN_FLIGHT; i++) ls[4 + i] = compoSetLayout;
	VkDescriptorSet sets[4 + vkc::FRAMES_IN_FLIGHT];
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool, dai.descriptorSetCount = 4 + vkc::FRAMES_IN_FLIGHT, dai.pSetLayouts = ls;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, sets));
	compSet = sets[0], marchSet = sets[1], colCompSet = sets[2], colMarchSet = sets[3];
	for (uint32_t i = 0; i < vkc::FRAMES_IN_FLIGHT; i++) compoSet[i] = sets[4 + i];

	// compute pipelines
	{
		VkDescriptorSetLayout cl[2] = { frameLayout, compSetLayout };
		VkPushConstantRange pcr{ CS, 0, 2 * sizeof(uint32_t) };
		VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		plci.setLayoutCount = 2, plci.pSetLayouts = cl;
		plci.pushConstantRangeCount = 1, plci.pPushConstantRanges = &pcr;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &compLayout));
		auto make = [this](const unsigned char *code, size_t size) {
			VkShaderModule m = ctx->CreateShaderModule (code, size);
			VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
			cpi.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, "main" };
			cpi.layout = compLayout;
			VkPipeline p;
			VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &cpi, nullptr, &p));
			vkDestroyShaderModule (ctx->device, m, nullptr);
			return p;
		};
		gridPipe = make (spv_fireball_grid_comp, spv_fireball_grid_comp_size);
		sunPipe = make (spv_fireball_sun_comp, spv_fireball_sun_comp_size);
		colGridPipe = make (spv_crashcolumn_comp, spv_crashcolumn_comp_size);
		colSunPipe = make (spv_crashcolumn_sun_comp, spv_crashcolumn_sun_comp_size);
	}

	// the march: the box (view space), into the half-size images
	VkPipelineColorBlendAttachmentState cba{};
	cba.colorWriteMask = 0xF;
	cba.blendEnable = VK_TRUE; // premultiplied: light plus what is behind times the transmittance (alpha: their product)
	cba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
	cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	cba.colorBlendOp = VK_BLEND_OP_ADD;
	cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
	cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	cba.alphaBlendOp = VK_BLEND_OP_ADD;
	VkPipelineColorBlendAttachmentState cbm{}; // (reactive mask: the strongest)
	cbm.colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
	cbm.blendEnable = VK_TRUE;
	cbm.srcColorBlendFactor = cbm.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
	cbm.colorBlendOp = VK_BLEND_OP_MAX;
	cbm.srcAlphaBlendFactor = cbm.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	cbm.alphaBlendOp = VK_BLEND_OP_MAX;
	VkPipelineColorBlendAttachmentState cbo{}; // (occlusion: the nearest's inverse depths, the transmittances' product)
	cbo.colorWriteMask = 0xF;
	cbo.blendEnable = VK_TRUE;
	cbo.srcColorBlendFactor = cbo.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
	cbo.colorBlendOp = VK_BLEND_OP_MAX;
	cbo.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
	cbo.dstAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
	cbo.alphaBlendOp = VK_BLEND_OP_ADD;
	{
		VkDescriptorSetLayout ml[3] = { frameLayout, marchSetLayout, atmLayout };
		VkPushConstantRange pcr{ FS, 0, 3 * sizeof(uint32_t) };
		VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		plci.setLayoutCount = 3, plci.pSetLayouts = ml;
		plci.pushConstantRangeCount = 1, plci.pPushConstantRanges = &pcr;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &marchLayout));
		VkShaderModule vs = ctx->CreateShaderModule (spv_fireball_vert, spv_fireball_vert_size);
		VkShaderModule fs = ctx->CreateShaderModule (spv_fireball_frag, spv_fireball_frag_size);
		VkPipelineShaderStageCreateInfo stages[2] = {
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" },
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" } };
		VkVertexInputBindingDescription bind{ 0, 3 * sizeof(float), VK_VERTEX_INPUT_RATE_VERTEX };
		VkVertexInputAttributeDescription attr{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 };
		VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
		vi.vertexBindingDescriptionCount = 1, vi.pVertexBindingDescriptions = &bind;
		vi.vertexAttributeDescriptionCount = 1, vi.pVertexAttributeDescriptions = &attr;
		VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
		ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
		vps.viewportCount = 1, vps.scissorCount = 1;
		VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
		rs.polygonMode = VK_POLYGON_MODE_FILL;
		rs.cullMode = VK_CULL_MODE_NONE; // (the shader keeps the far side of the box)
		rs.lineWidth = 1.0f;
		VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
		ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
		VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO}; // (none: the march stops at the prepass depth)
		VkPipelineColorBlendAttachmentState cbs[3] = { cba, cbm, cbo };
		VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
		cb.attachmentCount = 3, cb.pAttachments = cbs;
		VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
		VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
		dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
		VkFormat formats[3] = { HALF_FORMAT, VK_FORMAT_R8_UNORM, OCC_FORMAT };
		VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
		rci.colorAttachmentCount = 3, rci.pColorAttachmentFormats = formats;
		rci.depthAttachmentFormat = ctx->depthFormat;
		VkGraphicsPipelineCreateInfo gpi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
		gpi.pNext = &rci;
		gpi.stageCount = 2, gpi.pStages = stages;
		gpi.pVertexInputState = &vi;
		gpi.pInputAssemblyState = &ia;
		gpi.pViewportState = &vps;
		gpi.pRasterizationState = &rs;
		gpi.pMultisampleState = &ms;
		gpi.pDepthStencilState = &ds;
		gpi.pColorBlendState = &cb;
		gpi.pDynamicState = &dy;
		gpi.layout = marchLayout;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &marchPipe));
		VkShaderModule fsc = ctx->CreateShaderModule (spv_crashcolumn_frag, spv_crashcolumn_frag_size); // (the fires' columns, the same way)
		stages[1].module = fsc;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &colMarchPipe));
		vkDestroyShaderModule (ctx->device, fsc, nullptr);
		vkDestroyShaderModule (ctx->device, vs, nullptr);
		vkDestroyShaderModule (ctx->device, fs, nullptr);

		// the composite: over the scene (with the reactive mask): the scene
		// times the transmittance, plus the light
		VkDescriptorSetLayout cl[2] = { frameLayout, compoSetLayout };
		VkPushConstantRange cpcr{ FS, 0, sizeof(uint32_t) };
		VkPipelineLayoutCreateInfo cplci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		cplci.setLayoutCount = 2, cplci.pSetLayouts = cl;
		cplci.pushConstantRangeCount = 1, cplci.pPushConstantRanges = &cpcr;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &cplci, nullptr, &compoLayout));
		VkShaderModule cvs = ctx->CreateShaderModule (spv_post_vert, spv_post_vert_size);
		VkShaderModule cfs = ctx->CreateShaderModule (spv_fireball_comp_frag, spv_fireball_comp_frag_size);
		VkPipelineShaderStageCreateInfo cst[2] = {
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, cvs, "main" },
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, cfs, "main" } };
		VkPipelineVertexInputStateCreateInfo cvi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
		VkPipelineColorBlendAttachmentState ccba = cba;
		ccba.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		ccba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
		ccba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		VkPipelineColorBlendAttachmentState ccbs[2] = { ccba, cbm };
		VkPipelineColorBlendStateCreateInfo ccb = cb;
		ccb.attachmentCount = 2, ccb.pAttachments = ccbs;
		VkPipelineMultisampleStateCreateInfo cms = ms;
		cms.rasterizationSamples = ctx->sceneSamples;
		VkFormat cformats[2] = { ctx->sceneFormat, VK_FORMAT_R8_UNORM }; // (Scene::REACTIVE_FORMAT)
		VkPipelineRenderingCreateInfo crci = rci;
		crci.colorAttachmentCount = 2, crci.pColorAttachmentFormats = cformats;
		VkGraphicsPipelineCreateInfo cgpi = gpi;
		cgpi.pNext = &crci;
		cgpi.pStages = cst;
		cgpi.pVertexInputState = &cvi;
		cgpi.pColorBlendState = &ccb;
		cgpi.pMultisampleState = &cms;
		cgpi.layout = compoLayout;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &cgpi, nullptr, &compoPipe));
		vkDestroyShaderModule (ctx->device, cvs, nullptr);
		vkDestroyShaderModule (ctx->device, cfs, nullptr);
	}

	// (no smoke volume: nothing in front)
	{
		VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		ici.imageType = VK_IMAGE_TYPE_3D, ici.format = VK_FORMAT_R16G16B16A16_SFLOAT;
		ici.extent = { 1, 1, 1 }, ici.mipLevels = 1, ici.arrayLayers = 1, ici.samples = VK_SAMPLE_COUNT_1_BIT;
		ici.tiling = VK_IMAGE_TILING_OPTIMAL, ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		VmaAllocationCreateInfo aci{};
		aci.usage = VMA_MEMORY_USAGE_AUTO;
		VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &dummyFog.image, &dummyFog.alloc, nullptr));
		VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		vci.image = dummyFog.image, vci.viewType = VK_IMAGE_VIEW_TYPE_3D, vci.format = ici.format;
		vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
		VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &dummyFog.view));
		// (and no fireball marched: the sprites' occlusion image while the
		// half-size images are not allocated - nothing begins, transmittance 1)
		ici.imageType = VK_IMAGE_TYPE_2D;
		VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &dummyOcc.image, &dummyOcc.alloc, nullptr));
		vci.image = dummyOcc.image, vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
		VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &dummyOcc.view));
		VkImage im = dummyFog.image, im2 = dummyOcc.image;
		ctx->ImmediateSubmit ([im, im2](VkCommandBuffer cmd) {
			VkClearColorValue cv{};
			cv.float32[3] = 1.0f;
			VkImageSubresourceRange rr{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
			vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
				VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
			vkCmdClearColorImage (cmd, im, VK_IMAGE_LAYOUT_GENERAL, &cv, 1, &rr);
			vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
				VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
			vkc::ImageBarrier (cmd, im2, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
				VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
			vkCmdClearColorImage (cmd, im2, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cv, 1, &rr);
			vkc::ImageBarrier (cmd, im2, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
		});
	}
	// (the half-size images: made when the first fireball is marched,
	// released with the grids two minutes after the last - AllocHalf)
	return true;
}

void FireballRenderer::ApplySettings ()
{
	// (the graphics settings' Fireballs, live; the environment's
	// ORBITER_VK_FIREBALL overrides it there; ORBITER_VK_FIREBALL_FULLRES=1
	// as before phase 6: the full resolution)
	const vkc::GfxSettings &g = vkc::Gfx ();
	enabled = g.fireballs != vkc::GfxSettings::FIREBALL_SPRITES;
	static const bool envFull = getenv ("ORBITER_VK_FIREBALL_FULLRES") && atoi (getenv ("ORBITER_VK_FIREBALL_FULLRES"));
	fullRes = envFull || g.fireballs == vkc::GfxSettings::FIREBALL_FULL;
}

void FireballRenderer::Shutdown ()
{
	if (!ctx) return;
	ctx->WaitIdle ();
	FreeGrids ();
	for (VkPipeline p : { gridPipe, sunPipe, marchPipe, compoPipe, colGridPipe, colSunPipe, colMarchPipe }) if (p) vkDestroyPipeline (ctx->device, p, nullptr);
	for (VkPipelineLayout l : { compLayout, marchLayout, compoLayout }) if (l) vkDestroyPipelineLayout (ctx->device, l, nullptr);
	vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	for (VkDescriptorSetLayout l : { compSetLayout, marchSetLayout, compoSetLayout }) if (l) vkDestroyDescriptorSetLayout (ctx->device, l, nullptr);
	for (VkSampler s : { linearClamp, repeatSampler, nearestClamp }) if (s) vkDestroySampler (ctx->device, s, nullptr);
	for (vkc::Image *im : { &halfColor, &halfMask, &halfOcc, &halfDepth, &dummyFog, &dummyOcc }) ctx->DestroyImage (*im);
	ctx->DestroyBuffer (buf);
	ctx->DestroyBuffer (colBuf);
	ctx = nullptr;
}

void FireballRenderer::AllocHalf ()
{
	// (within the frame: no wait - the images are new; FreeHalf defers)
	VkExtent2D e = ctx->RenderExtent ();
	halfFull = fullRes;
	halfExtent = halfFull ? e : VkExtent2D{ (e.width + 1) / 2, (e.height + 1) / 2 };
	auto create = [this](VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
		vkc::Image im;
		VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		ici.imageType = VK_IMAGE_TYPE_2D;
		ici.format = fmt;
		ici.extent = { halfExtent.width, halfExtent.height, 1 };
		ici.mipLevels = 1, ici.arrayLayers = 1;
		ici.samples = VK_SAMPLE_COUNT_1_BIT;
		ici.tiling = VK_IMAGE_TILING_OPTIMAL;
		ici.usage = usage;
		VmaAllocationCreateInfo aci{};
		aci.usage = VMA_MEMORY_USAGE_AUTO;
		VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &im.image, &im.alloc, nullptr));
		VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		vci.image = im.image, vci.viewType = VK_IMAGE_VIEW_TYPE_2D, vci.format = fmt;
		vci.subresourceRange = { aspect, 0, 1, 0, 1 };
		VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &im.view));
		return im;
	};
	const VkImageUsageFlags CU = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	halfColor = create (HALF_FORMAT, CU, VK_IMAGE_ASPECT_COLOR_BIT);
	halfMask = create (VK_FORMAT_R8_UNORM, CU, VK_IMAGE_ASPECT_COLOR_BIT);
	halfOcc = create (OCC_FORMAT, CU, VK_IMAGE_ASPECT_COLOR_BIT);
	halfDepth = create (ctx->depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
	// (shader-read between uses: the sprites may sample the occlusion before the first march)
	VkCommandBuffer cmd = ctx->Cmd ();
	for (VkImage im : { halfColor.image, halfMask.image, halfOcc.image })
		vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	halfAlloc = true;
	halfGen++;
	halfSwapGen = ctx->SwapchainGeneration ();
	for (auto &g : compoGen) g = ~0u;
	if (onOcclusion) onOcclusion (OcclusionView ());
}

void FireballRenderer::FreeHalf ()
{
	if (!halfAlloc) return;
	vkc::Image a = halfColor, b = halfMask, c = halfOcc, d = halfDepth;
	vkc::Context *cx = ctx;
	ctx->DeferDestroy ([cx, a, b, c, d]() mutable { cx->DestroyImage (a); cx->DestroyImage (b); cx->DestroyImage (c); cx->DestroyImage (d); });
	halfColor = halfMask = halfOcc = halfDepth = vkc::Image{};
	halfAlloc = false;
	drawn = false;
	if (onOcclusion) onOcclusion (OcclusionView ());
}

void FireballRenderer::AllocGrids ()
{
	auto create = [this](VkFormat fmt, VkExtent3D ext) {
		vkc::Image im;
		VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		ici.imageType = VK_IMAGE_TYPE_3D;
		ici.format = fmt;
		ici.extent = ext;
		ici.mipLevels = 1, ici.arrayLayers = 1;
		ici.samples = VK_SAMPLE_COUNT_1_BIT;
		ici.tiling = VK_IMAGE_TILING_OPTIMAL;
		ici.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		VmaAllocationCreateInfo aci{};
		aci.usage = VMA_MEMORY_USAGE_AUTO;
		VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &im.image, &im.alloc, nullptr));
		VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		vci.image = im.image, vci.viewType = VK_IMAGE_VIEW_TYPE_3D, vci.format = fmt;
		vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
		VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &im.view));
		return im;
	};
	const VkExtent3D full = { GX, GY, GZ * MAX_MARCHED };
	gridA = create (VK_FORMAT_R16G16B16A16_SFLOAT, full);
	gridB = create (VK_FORMAT_R16G16B16A16_SFLOAT, { GX / 2, GY / 2, GZ / 2 * MAX_MARCHED }); // (the shadows and the fire's light looking in: soft, half the resolution)
	gridC = create (VK_FORMAT_R16G16B16A16_SFLOAT, full);
	colA = create (VK_FORMAT_R16G16B16A16_SFLOAT, { CX, CY, CZ * MAX_COLUMNS });
	colB = create (VK_FORMAT_R16G16B16A16_SFLOAT, { CX / 2, CY / 2, CZ / 2 * MAX_COLUMNS });
	for (uint32_t &o : colOwner) o = 0;
	// (general layout throughout: written by compute, read by the march)
	VkImage ims[5] = { gridA.image, gridB.image, gridC.image, colA.image, colB.image };
	VkCommandBuffer cmd = ctx->Cmd ();
	for (VkImage im : ims)
		vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
			VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
	gridAlloc = true;
	// the sets of the compute passes and the march
	const VkImageLayout G = VK_IMAGE_LAYOUT_GENERAL, R = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	VkDescriptorImageInfo ci[6] = { { VK_NULL_HANDLE, gridA.view, G }, { VK_NULL_HANDLE, gridB.view, G }, { VK_NULL_HANDLE, gridC.view, G },
		{ linearClamp, gridA.view, G }, { repeatSampler, shapeView, R }, { repeatSampler, detailView, R } };
	VkDescriptorBufferInfo bi{ buf.buffer, 0, VK_WHOLE_SIZE };
	VkWriteDescriptorSet w[7]{};
	for (uint32_t i = 0; i < 7; i++) {
		w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		w[i].dstSet = compSet, w[i].dstBinding = i, w[i].descriptorCount = 1;
		if (i < 3) w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, w[i].pImageInfo = &ci[i];
		else if (i < 6) w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[i].pImageInfo = &ci[i];
		else w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[i].pBufferInfo = &bi;
	}
	vkUpdateDescriptorSets (ctx->device, 7, w, 0, nullptr);
	// (the columns' the same, with their own grids and buffer; no third grid)
	ci[0].imageView = ci[3].imageView = colA.view, ci[1].imageView = colB.view, ci[2].imageView = colB.view;
	bi.buffer = colBuf.buffer;
	for (auto &x : w) x.dstSet = colCompSet;
	vkUpdateDescriptorSets (ctx->device, 7, w, 0, nullptr);
	WriteMarchSet ();
}

void FireballRenderer::WriteMarchSet ()
{
	if (!gridAlloc || !prepassView) return;
	const VkImageLayout G = VK_IMAGE_LAYOUT_GENERAL, R = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	VkDescriptorImageInfo mi[6] = { { linearClamp, gridA.view, G }, { linearClamp, gridB.view, G }, { linearClamp, gridC.view, G },
		{ repeatSampler, shapeView, R }, { repeatSampler, detailView, R }, { nearestClamp, prepassView, R } };
	VkDescriptorBufferInfo bi{ buf.buffer, 0, VK_WHOLE_SIZE };
	VkWriteDescriptorSet w[7]{};
	for (uint32_t i = 0; i < 7; i++) {
		w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		w[i].dstSet = marchSet, w[i].dstBinding = i, w[i].descriptorCount = 1;
		if (i == 0) w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[i].pBufferInfo = &bi;
		else w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[i].pImageInfo = &mi[i - 1];
	}
	vkUpdateDescriptorSets (ctx->device, 7, w, 0, nullptr);
	mi[0].imageView = colA.view, mi[1].imageView = mi[2].imageView = colB.view;
	bi.buffer = colBuf.buffer;
	for (auto &x : w) x.dstSet = colMarchSet;
	vkUpdateDescriptorSets (ctx->device, 7, w, 0, nullptr);
}

void FireballRenderer::FreeGrids ()
{
	if (!gridAlloc) return;
	vkc::Image a = gridA, b = gridB, c = gridC, d = colA, e = colB;
	vkc::Context *cx = ctx;
	ctx->DeferDestroy ([cx, a, b, c, d, e]() mutable { for (vkc::Image *im : { &a, &b, &c, &d, &e }) cx->DestroyImage (*im); });
	gridA = gridB = gridC = colA = colB = vkc::Image{};
	gridAlloc = false;
}

void FireballRenderer::SetPrepass (VkImageView prepass)
{
	ApplySettings ();
	// the half-size images: with the swapchain and the resolution chosen;
	// made when a fireball first asks to be marched (WantsVolume, in the
	// visuals' update before this), released with the grids (Compute)
	if (halfAlloc && (halfSwapGen != ctx->SwapchainGeneration () || halfFull != fullRes)) FreeHalf ();
	if (wanted && !halfAlloc && enabled) AllocHalf ();
	if (prepass != prepassView) {
		// (the march set is bound by no frame in flight while it is written:
		// a new prepass comes with a new swapchain, after an idle wait)
		if (prepassView) ctx->WaitIdle ();
		prepassView = prepass;
		WriteMarchSet ();
		for (auto &g : compoGen) g = ~0u;
	}
}

void FireballRenderer::BeginFrame (double pxr)
{
	list.clear ();
	cols.clear ();
	frame++;
	pxPerRad = pxr;
	drawn = computed = false;
	share = 0.0;
}

bool FireballRenderer::WantsVolume (uint32_t owner, double R, double dist) const
{
	if (!enabled) return false;
	// (at a time warp beyond 100x the sprites: its whole life is a frame or
	// two - PLAN.md 2.6; the model itself is right at any warp)
	if (oapiGetTimeAcceleration () > 100.0) return false;
	auto has = [owner](const std::vector<uint32_t> &v) { return std::find (v.begin (), v.end (), owner) != v.end (); };
	bool last = has (marchedLast);
	// (large enough on screen: one marched stays so down to KEEP_PIXELS,
	// one not needs MIN_PIXELS - no flicker at the threshold; the switch
	// itself is cross-faded by its owner: Ball::fade)
	double px = R / std::max (dist, 1.0) * pxPerRad;
	if (px < (last ? KEEP_PIXELS : MIN_PIXELS)) return false;
	// (marched in the last frame; or room among those and the ones told so since)
	if (last || has (granted)) { wanted = true; return true; }
	size_t n = granted.size ();
	for (uint32_t o : marchedLast) n += std::find (granted.begin (), granted.end (), o) == granted.end () ? 1 : 0;
	if (n >= MAX_MARCHED) return false;
	granted.push_back (owner);
	wanted = true;
	return true;
}

void FireballRenderer::Add (const Ball &b)
{
	if (!enabled || b.r <= 0.0) return;
	double dist = length (b.centre);
	Entry en{};
	en.b = b, en.dist = dist;
	en.px = b.R / std::max (dist, 1.0) * pxPerRad;
	if (en.px < DRAW_PIXELS) return; // (one fading out to sprites is drawn below KEEP_PIXELS)
	wanted = true;
	list.push_back (en);
}

bool FireballRenderer::WantsColumn (uint32_t owner, double width, double dist) const
{
	if (!enabled || oapiGetTimeAcceleration () > 100.0) return false;
	bool has = false;
	int room = -1;
	for (uint32_t i = 0; i < MAX_COLUMNS; i++) {
		if (colAsked[i] == owner) has = true;
		else if (!colAsked[i]) room = (int)i;
	}
	double px = width / std::max (dist, 1.0) * pxPerRad;
	if (px < (has ? 4.0 : 6.0)) {
		for (uint32_t &o : colAsked) if (o == owner) o = 0;
		return false;
	}
	if (!has && room < 0) return false;
	if (!has) colAsked[room] = owner;
	return wanted = true;
}

void FireballRenderer::ReleaseColumn (uint32_t owner) const
{
	for (uint32_t &o : colAsked) if (o == owner) o = 0;
}

void FireballRenderer::AddColumn (const Column &c)
{
	if (!enabled || cols.size () >= MAX_COLUMNS || c.t <= c.start || c.fade <= 0.0) return;
	ColEntry e{};
	e.c = c, e.dist = length (c.centre);
	wanted = true;
	cols.push_back (e);
}

void FireballRenderer::FillColumns (uint32_t slot)
{
	// (each column keeps its slab)
	bool used[MAX_COLUMNS] = {};
	for (ColEntry &e : cols) {
		e.slab = MAX_COLUMNS;
		for (uint32_t i = 0; i < MAX_COLUMNS; i++) if (colOwner[i] == e.c.owner) e.slab = i, used[i] = true;
	}
	for (ColEntry &e : cols) if (e.slab == MAX_COLUMNS)
		for (uint32_t i = 0; i < MAX_COLUMNS; i++) if (!used[i]) { e.slab = i, used[i] = true, colOwner[i] = e.c.owner, colFrame[i] = 0; break; }
	ColParams *pm = (ColParams*)colBuf.mapped + slot * MAX_COLUMNS;
	for (ColEntry &e : cols) {
		const Column &c = e.c;
		ColParams &p = pm[e.slab];
		memset (&p, 0, sizeof(p));
		VECTOR3 ez = unit (c.up), ex = c.axis - ez * dotp (c.axis, ez);
		if (length (ex) < 1e-3) ex = crossp (ez, fabs (ez.x) < 0.9 ? _V(1, 0, 0) : _V(0, 1, 0));
		ex = unit (ex);
		VECTOR3 ey = crossp (ez, ex);
		const VECTOR3 *ax[3] = { &ex, &ey, &ez };
		for (int k = 0; k < 3; k++) {
			p.toCol[0 + k] = (float)ax[k]->x, p.toCol[4 + k] = (float)ax[k]->y, p.toCol[8 + k] = (float)ax[k]->z;
			p.toCol[12 + k] = (float)-dotp (*ax[k], c.centre);
			p.centre[k] = (float)(&c.centre.x)[k];
		}
		p.toCol[15] = 1.0f;
		p.centre[3] = (float)c.t;
		// its rise: fast off the flames, slowing as it draws air in (z =
		// A ((1 + a / tau)^p - 1)), about as the fireball's cap over it
		double w0 = 0.62 * sqrt (c.g * 2.0 * c.width), tau = 0.45 * sqrt (2.0 * c.width / c.g), pw = 0.72;
		double A = w0 * tau / pw, tauW = 2.0, widen = 0.27;
		VECTOR3 wind = _V(dotp (c.wind, ex), dotp (c.wind, ey), 0.0);
		// (its top: the first smoke's height, up to that of smoke 40 s old)
		double aTop = std::min (c.t - c.start + 1.6, 42.0);
		double top = A * (pow (1.0 + aTop / tau, pw) - 1.0);
		p.size[0] = (float)c.half, p.size[1] = (float)c.width, p.size[2] = (float)top, p.size[3] = (float)c.fade;
		p.rise[0] = (float)A, p.rise[1] = (float)tau, p.rise[2] = (float)pw, p.rise[3] = (float)widen;
		p.wind[0] = (float)wind.x, p.wind[1] = (float)wind.y, p.wind[2] = (float)tauW, p.wind[3] = (float)((c.seed % 997) / 997.0);
		p.burn[0] = (float)c.start, p.burn[1] = (float)c.tw, p.burn[2] = (float)c.tb;
		for (int i = 0; i < 4; i++) p.pool[i][0] = (float)c.pool[i].x, p.pool[i][1] = (float)c.pool[i].y, p.pool[i][2] = (float)c.pool[i].r, p.pool[i][3] = (float)c.pool[i].end;
		// (its light: over the middle of what burns, held to its size)
		double main_ = 1.0 - Smooth01 ((c.t - c.tw) / (1.2 * c.tw));
		double lx = 0.0, ly = 0.0, lw = 0.0, rs = main_ * c.width;
		for (auto &q : c.pool) {
			double g = 1.0 - Smooth01 ((c.t / std::max (q.end, 0.1) - 0.45) / 0.55);
			lx += g * q.r * q.x, ly += g * q.r * q.y, lw += g * q.r;
			if (g > 0.0) rs = std::max (rs, q.r * c.width * (0.5 + 0.5 * g));
		}
		if (lw > 0.0) lx /= lw, ly /= lw;
		p.light[0] = (float)((1.0 - main_) * lx * c.half), p.light[1] = (float)((1.0 - main_) * ly * c.width), p.light[2] = (float)(0.6 * rs);
		p.light[3] = (float)(7.0 * std::min (1.0, 1.6 * sqrt (c.flames)));
		p.light2[0] = (float)std::max (1.3 * rs, 1.0);
		double px = c.width / std::max (e.dist, 1.0) * pxPerRad;
		p.light2[1] = (float)std::clamp ((px - 30.0) / 60.0, 0.0, 1.0);
		p.light2[2] = 1.5f;
		// its box: over its sections from the ground to its top
		double lo[2] = { 0.0, 0.0 }, hi[2] = { 0.0, 0.0 };
		for (int i = 0; i <= 12; i++) {
			double z = top * i / 12.0, a = tau * (pow (1.0 + z / A, 1.0 / pw) - 1.0), ea = exp (-a / tauW);
			double w = w0 * pow (1.0 + a / tau, pw - 1.0), u = length (wind) * (1.0 - ea);
			double st = std::min (sqrt (1.0 + u * u / (w * w)), 2.5);
			for (int k = 0; k < 2; k++) {
				double cc = (&wind.x)[k] * (a - tauW * (1.0 - ea)), r = 1.7 * st * ((k ? c.width : c.half) + widen * z);
				lo[k] = std::min (lo[k], cc - r), hi[k] = std::max (hi[k], cc + r);
			}
		}
		double bmin[3] = { lo[0], lo[1], -0.1 * c.width }, bmax[3] = { hi[0], hi[1], top };
		for (int k = 0; k < 3; k++) p.boxMin[k] = (float)bmin[k], p.boxMax[k] = (float)bmax[k];
		p.boxMin[3] = (float)e.slab;
		p.boxMax[3] = (float)(px > 300.0 ? 1.0 : px > 100.0 ? 1.3 : 1.8);
		BoxFaces (c.centre, ex, ey, ez, bmin, bmax, e.box);
		// (seen from about its middle: drawn far to near)
		e.dist = length (c.centre + ex * (0.5 * (lo[0] + hi[0])) + ey * (0.5 * (lo[1] + hi[1])) + ez * (0.4 * top));
		// (its grid every other frame once the fireball is over: it changes slowly)
		e.fill = colFrame[e.slab] == 0 || frame - colFrame[e.slab] > 1 || c.t < 5.0;
		if (e.fill) colFrame[e.slab] = frame;
	}
}

void FireballRenderer::Compute (VkDescriptorSet frameSet)
{
	// the largest on screen (at most MAX_MARCHED: the others' sprites)
	std::sort (list.begin (), list.end (), [](const Entry &a, const Entry &b) { return a.px > b.px; });
	if (list.size () > MAX_MARCHED) list.resize (MAX_MARCHED);
	marchedLast.clear ();
	for (const Entry &en : list) marchedLast.push_back (en.b.owner);
	granted.clear ();
	double now = oapiGetSysTime ();
	if (list.empty () && cols.empty ()) {
		// (the grids and the half-size images released two minutes after
		// the last fireball: about 70 MB and 20 MB at 1440p)
		wanted = false;
		if (gridAlloc && now - gridIdleSince > 120.0) FreeGrids (), FreeHalf ();
		return;
	}
	ctx->EndTarget (); // (no compute work and no barriers inside a rendering scope: with columns alone too)
	gridIdleSince = now;
	if (!gridAlloc) AllocGrids ();
	if (!prepassView || !halfAlloc) return;

	uint32_t slot = ctx->FrameIndex ();
	float tune[4], tuneSigma, tuneChurn, tuneFlow;
	Tune (tune, tuneSigma, tuneChurn, tuneFlow);
	Params *pm = (Params*)buf.mapped + slot * MAX_MARCHED;
	for (size_t i = 0; i < list.size (); i++) {
		Entry &en = list[i];
		const Ball &b = en.b;
		// ball space: x along its path (horizontal), y across, z up
		VECTOR3 ez = unit (b.up);
		VECTOR3 ex = b.axis - ez * dotp (b.axis, ez);
		if (length (ex) < 1e-3) ex = crossp (ez, fabs (ez.x) < 0.9 ? _V(1, 0, 0) : _V(0, 1, 0));
		ex = unit (ex);
		VECTOR3 ey = crossp (ez, ex);
		VECTOR3 ab = _V(dotp (b.axis, ex), dotp (b.axis, ey), dotp (b.axis, ez));
		if (length (ab) > 1e-6) ab = unit (ab); else ab = _V(1, 0, 0);
		// its box: the ellipsoid drawn out along ab (semi-axes r e along it,
		// r across, widened across as it lifts), its billows out to 1.9 of
		// 0.9 r (fireball_grid.comp: the shape's reach with its displacement
		// and its lobes), and the lean of its top: the box is wider on the
		// side it leans to (phase 4c: a box of 1.85 r cut the lobed, leaning
		// ball flat - the grid fades the shape out at its faces besides)
		double r = b.r, e = std::max (b.elong, 1.0), L = std::clamp (b.lift, 0.0, 1.0);
		double lean[2] = { dotp (b.lean, ex), dotp (b.lean, ey) };
		double half[3], bmin[3], bmax[3];
		for (int k = 0; k < 3; k++) {
			double c = (&ab.x)[k];
			half[k] = 0.9 * r * 1.9 * sqrt (e * e * c * c + (1.0 - c * c)) / (k < 2 ? 1.0 - 0.12 * L : 1.0);
			if (k == 2) half[k] += 0.9 * r * 0.1; // (the lobes lifting unevenly)
			bmin[k] = -half[k], bmax[k] = half[k];
			// (its top at about 2.0 of 0.9 r, carried on by lean x (z + 0.6))
			if (k < 2) {
				double s = 0.9 * r * 2.6 * lean[k];
				if (s > 0.0) bmax[k] += s; else bmin[k] += s;
			}
		}
		// (the free cloud: a cube holding its jets, 2.6 of its scale)
		if (b.vacuum)
			for (int k = 0; k < 3; k++) bmax[k] = 2.6 * b.scale, bmin[k] = -bmax[k];
		// (nothing below the ground)
		if (b.ground > -1e8 && !b.vacuum) bmin[2] = std::min (std::max (bmin[2], b.ground - 0.05 * r), bmax[2] - 0.2 * r);
		if (b.ground > -1e8 && b.vacuum) bmin[2] = std::min (std::max (bmin[2], b.ground - 0.1 * b.scale), bmax[2] - 0.5 * b.scale); // (the free cloud on the ground: its sheet just above it)
		Params &p = pm[i];
		memset (&p, 0, sizeof(p));
		const VECTOR3 *ax[3] = { &ex, &ey, &ez };
		for (int k = 0; k < 3; k++) {
			p.toBall[0 + k] = (float)ax[k]->x;
			p.toBall[4 + k] = (float)ax[k]->y;
			p.toBall[8 + k] = (float)ax[k]->z;
			p.toBall[12 + k] = (float)-dotp (*ax[k], b.centre);
			p.boxMin[k] = (float)bmin[k], p.boxMax[k] = (float)bmax[k];
		}
		p.toBall[15] = 1.0f;
		p.centre[0] = (float)b.centre.x, p.centre[1] = (float)b.centre.y, p.centre[2] = (float)b.centre.z;
		p.boxMin[3] = (float)i;
		// the march's step: by its size on screen (finer when large; PLAN.md
		// 2.6: the levels by the screen radius), and its finest noise octave
		// (the flame's texture close up) only where it can be seen
		double cell = std::min ({ (bmax[0] - bmin[0]) / GX, (bmax[1] - bmin[1]) / GY, (bmax[2] - bmin[2]) / GZ });
		double px = r / std::max (en.dist, 1.0) * pxPerRad;
		double step = px > 700.0 ? 0.5 : px > 400.0 ? 0.6 : px > 150.0 ? 0.75 : px > 60.0 ? 1.0 : 1.4;
		// (the soot ball fading into the smoke volume's cap, 1.3-1.8 t_f: soft
		// and thinning, its box the widest - half as coarse again by the end:
		// the close view's widest frames were its costliest)
		double uu = b.t / std::max (b.tf, 1e-3);
		step *= 1.0 + 0.5 * std::clamp ((uu - 1.5) / 0.7, 0.0, 1.0);
		// (the free cloud: smooth streamers, no billows to resolve - two cells
		// a step; at the fireball's half a cell, a cloud filling the view at
		// 1440p took 3.7 ms to march)
		if (b.vacuum) step = 2.0;
		p.boxMax[3] = (float)(cell * step);
		p.asym[2] = (float)std::clamp ((px - 50.0) / 100.0, 0.0, 1.0);
		p.asym[3] = (float)std::clamp (b.blend, 0.0, 1.0);
		double tf = std::max (b.tf, 1e-3), u = b.t / tf;
		p.shape[0] = (float)r, p.shape[1] = (float)b.R, p.shape[2] = (float)e, p.shape[3] = (float)b.lift;
		p.axis[0] = (float)ab.x, p.axis[1] = (float)ab.y, p.axis[2] = (float)ab.z, p.axis[3] = (float)b.ground;
		p.time[0] = (float)b.t, p.time[1] = (float)u, p.time[2] = (float)tf, p.time[3] = (float)(b.seed % 997);
		// its temperature (ModelTemps): the hottest gas (its core) and its
		// surface (the mixing layer); the share burned out growing (the
		// outer layer from 0.3 t_f; most of it by t_f, all by 1.3 t_f); the
		// ignition flash: white-hot for its first two frames, handed over
		// to the orange ball by 0.1 s (not the lemon yellow of a hot
		// blackbody under the march's knee: fireball.frag mixes its light
		// to white by this); its density fading from 1.3 t_f as its soot
		// passes to the smoke volume (gone by 1.8 t_f)
		double Th, Ts;
		ModelTemps (u, Th, Ts);
		p.heat[0] = (float)Th;
		p.centre[3] = (float)Ts;
		p.heat[1] = (float)(-0.34 + 0.92 * u);
		p.heat[2] = (float)std::clamp ((0.13 - b.t) / 0.09, 0.0, 1.0);
		p.heat[3] = (float)(Smooth01 ((b.end - u) / (b.end > END_U ? 0.4 * b.end : b.end > 2.0 ? FADE_U : 0.5)) * std::clamp (b.fade, 0.0, 1.0)); // (the soot ball, rising, fading into the smoke volume's cap; its cross-fade with its sprites)
		p.flow[0] = (float)b.roll;
		p.flow[1] = 0.55f;
		const double paced = Pace (u) * tf; // (its billows' time)
		p.flow[2] = (float)(0.2 * paced * tuneChurn); // (boiling: the warp field drifting - 0.08 left the billows frozen in place)
		// its lean (phase 4b)
		p.asym[0] = (float)lean[0], p.asym[1] = (float)lean[1];
		// its billows carried outward with the hot gas (phase 4c): the noise
		// sampled at the coordinates scaled down about the centre, evenly, so
		// that features emerge from inside and push out keeping their shape
		// (phase 4b drew the coordinates in by a fixed length: the noise was
		// stretched along the limb into brushed streaks). Each scaling runs
		// for a period of 0.7 t_f, then a fresh phase takes over: two phases
		// half a period apart, cross-faded (a flow map), each with its own
		// seed and the ring's turn since it began - the stretch of neither
		// ever accumulates
		{
			const double period = 0.7 * tf, rate = 0.5 * tuneFlow; // (the surface's features move out by about 0.45 r per t_f)
			for (int k = 0; k < 2; k++) {
				double ts = floor ((paced + 0.5 * k * period) / period) * period - 0.5 * k * period;
				double tau = paced - ts;
				double wgt = 1.0 - fabs (2.0 * tau / period - 1.0);
				p.adv[2 * k] = (float)(1.0 / (1.0 + rate * tau / tf));
				p.adv[2 * k + 1] = (float)wgt;
				p.adv2[k] = (float)(b.roll - RingTurn (PaceInv (std::max (ts, 0.0) / tf), tf, b.R, b.g));
				p.adv2[2 + k] = (float)floor (2.0 * ts / period + 0.5); // (its number: k 0 even, k 1 odd)
			}
		}
		// (its smoke, burned out: thinner and thinner as it spreads, its edges torn)
		double late = b.vacuum ? 0.0 : std::max (u - SLOW_U, 0.0);
		p.flow[3] = (float)(tuneSigma * b.ext * pow (1.0 + late / 2.5, -1.7));
		for (int k = 0; k < 4; k++) p.tune[k] = tune[k];
		p.tune[2] *= (float)(1.0 + 0.7 * std::min (late / 8.0, 1.0));
		if (b.loose && !b.vacuum) {
			double torn = Smooth01 ((u - 1.1) / 3.0);
			p.below2[1] = (float)torn, p.flow[3] *= (float)(1.0 - 0.45 * torn);
		}
		if (b.below > 0.0) {
			VECTOR3 q = b.belowPos - b.centre;
			p.below[0] = (float)dotp (q, ex), p.below[1] = (float)dotp (q, ey), p.below[2] = (float)dotp (q, ez), p.below[3] = (float)b.below;
			p.below2[0] = (float)std::max (b.belowR, 1.0);
		}
		if (b.vacuum) {
			// the free cloud (VACUUM_PLAN.md 3.3): white-hot as it flashes
			// (its first two frames), its core cooling as it expands
			// (white to orange by 0.1 s, a dull red by 0.25, gone by 0.4), its
			// droplets and ice lit by the sun; thinning by itself (mode.z, 1 /
			// s^3), faded out over its last column depths 0.15 to 0.06 - not
			// cut when its marching ends
			double Tc = 2750.0 * pow (1.0 + b.t / 0.3, -1.1);
			p.heat[0] = (float)Tc;
			p.centre[3] = p.heat[0];
			p.heat[1] = 0.0f, p.heat[2] = 0.0f;
			double tauC = b.sigma * b.scale * 1.7724539; // (through its centre: sigma s sqrt(pi))
			p.heat[3] = (float)(Smooth01 ((tauC - 0.06) / 0.09) * std::clamp (b.fade, 0.0, 1.0));
			p.flow[0] = 0.0f;
			p.mode[0] = 1.0f, p.mode[1] = (float)b.scale, p.mode[2] = (float)b.sigma;
			p.mode[3] = (float)std::clamp (1.0 - b.t / 0.07, 0.0, 1.0);
		}
		BoxFaces (b.centre, ex, ey, ez, bmin, bmax, en.box); // (view space, the proxy drawn)
		// (its share of the view: exposure metering)
		VkExtent2D re = ctx->RenderExtent ();
		share += PI * px * px / std::max (1.0, (double)re.width * re.height);
	}
	share = std::min (share, 1.0);
	FillColumns (slot);

	VkCommandBuffer cmd = ctx->Cmd ();
	auto barrier = [cmd](VkPipelineStageFlags2 s0, VkAccessFlags2 a0, VkPipelineStageFlags2 s1, VkAccessFlags2 a1) {
		VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
		mb.srcStageMask = s0, mb.srcAccessMask = a0, mb.dstStageMask = s1, mb.dstAccessMask = a1;
		VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		dep.memoryBarrierCount = 1, dep.pMemoryBarriers = &mb;
		vkCmdPipelineBarrier2 (cmd, &dep);
	};
	const VkPipelineStageFlags2 CS = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, FS = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
	const VkAccessFlags2 RD = VK_ACCESS_2_SHADER_READ_BIT, WR = VK_ACCESS_2_SHADER_WRITE_BIT;
	// (the last frame's march read them)
	barrier (FS | CS, RD | WR, CS, RD | WR);
	const VkShaderStageFlags SC = VK_SHADER_STAGE_COMPUTE_BIT;
	uint32_t mask = 0;
	for (const ColEntry &e : cols) if (e.fill) mask |= 1u << e.slab;
	uint32_t nb = (uint32_t)list.size (), pc[2] = { slot * MAX_MARCHED, nb }, pcC[2] = { slot * MAX_COLUMNS, mask };
	VkDescriptorSet s[2] = { frameSet, compSet }, sC[2] = { frameSet, colCompSet };
	auto bind = [&](bool column) {
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, compLayout, 0, 2, column ? sC : s, 0, nullptr);
		vkCmdPushConstants (cmd, compLayout, SC, 0, sizeof(pc), column ? pcC : pc);
	};
	if (nb) {
		bind (false);
		vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, gridPipe);
		vkCmdDispatch (cmd, GX / 4, GY / 4, GZ / 4 * nb);
	}
	if (mask) {
		bind (true);
		vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, colGridPipe);
		vkCmdDispatch (cmd, CX / 4, CY / 4, CZ / 4 * MAX_COLUMNS);
	}
	barrier (CS, WR, CS, RD);
	if (mask) {
		vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, colSunPipe);
		vkCmdDispatch (cmd, CX / 8, CY / 8, CZ / 8 * MAX_COLUMNS);
	}
	if (nb) {
		bind (false);
		vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, sunPipe);
		vkCmdDispatch (cmd, GX / 8, GY / 8, GZ / 8 * nb);
	}
	barrier (CS, WR, FS, RD);
	ctx->GpuMark ("fb grid");
	computed = true;
}

void FireballRenderer::Render (VkDescriptorSet frameSet, VkDescriptorSet atmSet)
{
	drawn = false;
	if (!computed || (list.empty () && cols.empty ()) || !halfColor.image) return;
	vkc::Target t[3] = { { halfColor.image, halfColor.view, HALF_FORMAT, halfExtent },
		{ halfMask.image, halfMask.view, VK_FORMAT_R8_UNORM, halfExtent },
		{ halfOcc.image, halfOcc.view, OCC_FORMAT, halfExtent } };
	vkc::Target d{ halfDepth.image, halfDepth.view, ctx->depthFormat, halfExtent };
	// (light 0, transmittance 1; no occlusion: inverse depths 0, transmittance 1)
	const float clear[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	ctx->BindTargetsWithDepth (t, 3, d, clear);
	VkCommandBuffer cmd = ctx->Cmd ();
	// (far to near: the fireballs, then the columns' numbers from MAX_MARCHED)
	std::vector<std::pair<double, size_t>> order;
	for (size_t i = 0; i < list.size (); i++) order.push_back ({ list[i].dist, i });
	for (size_t i = 0; i < cols.size (); i++) order.push_back ({ cols[i].dist, MAX_MARCHED + i });
	std::sort (order.begin (), order.end (), [](const auto &a, const auto &b) { return a.first > b.first; });
	// (the march's jitter: a new sequence each simulation step, the same
	// while paused - a frozen fireball, not one crawling with noise)
	static uint32_t frameNo = 0;
	static double lastT = -1e30;
	double simt = oapiGetSimTime ();
	if (simt != lastT) frameNo++, lastT = simt;
	int bound = -1;
	for (const auto &o : order) {
		bool column = o.second >= MAX_MARCHED;
		size_t i = column ? o.second - MAX_MARCHED : o.second;
		if (bound != (int)column) {
			bound = column;
			vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, column ? colMarchPipe : marchPipe);
			VkDescriptorSet s[3] = { frameSet, column ? colMarchSet : marchSet, atmSet };
			vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, marchLayout, 0, 3, s, 0, nullptr);
		}
		const auto &box = column ? cols[i].box : list[i].box;
		vkc::Context::Transient vb = ctx->AllocTransient (sizeof(box));
		memcpy (vb.ptr, box, sizeof(box));
		vkCmdBindVertexBuffers (cmd, 0, 1, &vb.buffer, &vb.offset);
		uint32_t pc[3] = { ctx->FrameIndex () * (column ? MAX_COLUMNS : MAX_MARCHED) + (column ? cols[i].slab : (uint32_t)i), frameNo, halfExtent.width < ctx->RenderExtent ().width ? 2u : 1u };
		vkCmdPushConstants (cmd, marchLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), pc);
		vkCmdDraw (cmd, 36, 1, 0, 0);
	}
	ctx->EndTarget ();
	ctx->GpuMark ("fb march");
	drawn = true;
}

void FireballRenderer::Draw (VkDescriptorSet frameSet, VkImageView fog, VkSampler fogSampler)
{
	if (!drawn) return;
	uint32_t fi = ctx->FrameIndex ();
	VkImageView fv = fog ? fog : dummyFog.view;
	VkSampler fs = fog ? fogSampler : linearClamp;
	if (compoFog[fi] != fv || compoPrepass[fi] != prepassView || compoGen[fi] != halfGen) {
		// (this slot's set: not in use by a frame in flight)
		VkDescriptorImageInfo ii[5] = { { nearestClamp, halfColor.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
			{ nearestClamp, halfMask.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
			{ nearestClamp, halfOcc.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
			{ nearestClamp, prepassView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
			{ fs, fv, VK_IMAGE_LAYOUT_GENERAL } };
		VkWriteDescriptorSet w[5]{};
		for (uint32_t i = 0; i < 5; i++) {
			w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			w[i].dstSet = compoSet[fi], w[i].dstBinding = i, w[i].descriptorCount = 1;
			w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[i].pImageInfo = &ii[i];
		}
		vkUpdateDescriptorSets (ctx->device, 5, w, 0, nullptr);
		compoFog[fi] = fv, compoPrepass[fi] = prepassView, compoGen[fi] = halfGen;
	}
	VkCommandBuffer cmd = ctx->Cmd ();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compoPipe);
	VkDescriptorSet s[2] = { frameSet, compoSet[fi] };
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compoLayout, 0, 2, s, 0, nullptr);
	uint32_t on = fog ? 1u : 0u;
	vkCmdPushConstants (cmd, compoLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(on), &on);
	vkCmdDraw (cmd, 3, 1, 0, 0);
	ctx->GpuMark ("fb comp");
}
