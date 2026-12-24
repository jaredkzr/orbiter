// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Shadows.h"
#include "Scene.h"
#include "VkMesh.h"
#include "VkTexture.h"
#include <cmath>

#include "shadow.vert.h"
#include "shadow_alpha.vert.h"
#include "shadow_alpha.frag.h"
#include "shadow_inst.vert.h"
#include "shadow_impostor_inst.vert.h"
#include "shadow_building.vert.h"

namespace {
	// depth range of the shadow volume, in units of its radius: casters
	// up to DEPTH_NEAR radii towards the sun, receivers DEPTH_FAR beyond
	constexpr double DEPTH_NEAR = 4.0, DEPTH_FAR = 2.0;
	const VkFormat DEPTH_FORMAT = VK_FORMAT_D32_SFLOAT;
}

bool ShadowMap::Init (vkc::Context *c, VkDescriptorSetLayout texLayout)
{
	ctx = c;
	VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	ici.imageType = VK_IMAGE_TYPE_2D;
	ici.format = DEPTH_FORMAT;
	ici.extent = { SIZE, SIZE, 1 };
	ici.mipLevels = 1;
	ici.arrayLayers = 1;
	ici.samples = VK_SAMPLE_COUNT_1_BIT;
	ici.tiling = VK_IMAGE_TILING_OPTIMAL;
	ici.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &depth.image, &depth.alloc, nullptr));
	VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	vci.image = depth.image;
	vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
	vci.format = DEPTH_FORMAT;
	vci.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
	VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &depth.view));
	VkImage img = depth.image;
	ctx->ImmediateSubmit ([img](VkCommandBuffer cmd) {
		vkc::ImageBarrier (cmd, img, VK_IMAGE_ASPECT_DEPTH_BIT,
			VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	});

	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sci.compareEnable = VK_TRUE;
	sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL; // lit if not behind the stored depth
	sci.maxLod = 0.0f;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &sampler));
	sci.magFilter = sci.minFilter = VK_FILTER_NEAREST; // the depths themselves, not comparisons
	sci.compareEnable = VK_FALSE;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &depthSampler));

	VkPushConstantRange pcr{ VK_SHADER_STAGE_VERTEX_BIT, 0, 20 * sizeof(float) }; // (a matrix; the buildings' casters also the camera's altitude)
	VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	plci.pushConstantRangeCount = 1;
	plci.pPushConstantRanges = &pcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &layout));

	VkShaderModule vs = ctx->CreateShaderModule (spv_shadow_vert, spv_shadow_vert_size);
	VkPipelineShaderStageCreateInfo stage{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" };
	VkVertexInputBindingDescription bind{ 0, sizeof(NTVERTEX), VK_VERTEX_INPUT_RATE_VERTEX };
	VkVertexInputAttributeDescription attr{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(NTVERTEX, x) };
	VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	vi.vertexBindingDescriptionCount = 1;
	vi.pVertexBindingDescriptions = &bind;
	vi.vertexAttributeDescriptionCount = 1;
	vi.pVertexAttributeDescriptions = &attr;
	VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
	ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
	vps.viewportCount = 1;
	vps.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
	rs.polygonMode = VK_POLYGON_MODE_FILL;
	rs.cullMode = VK_CULL_MODE_NONE;
	rs.depthBiasEnable = VK_TRUE;
	rs.depthBiasConstantFactor = 1.5f;
	rs.depthBiasSlopeFactor = 2.0f;
	rs.lineWidth = 1.0f;
	VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
	ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	ds.depthTestEnable = VK_TRUE;
	ds.depthWriteEnable = VK_TRUE;
	ds.depthCompareOp = VK_COMPARE_OP_LESS;
	VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
	VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
	dy.dynamicStateCount = 2;
	dy.pDynamicStates = dyn;
	VkFormat depthFormat = DEPTH_FORMAT;
	VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
	rci.depthAttachmentFormat = depthFormat;
	VkGraphicsPipelineCreateInfo gpi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
	gpi.pNext = &rci;
	gpi.stageCount = 1;
	gpi.pStages = &stage;
	gpi.pVertexInputState = &vi;
	gpi.pInputAssemblyState = &ia;
	gpi.pViewportState = &vps;
	gpi.pRasterizationState = &rs;
	gpi.pMultisampleState = &ms;
	gpi.pDepthStencilState = &ds;
	gpi.pColorBlendState = &cb;
	gpi.pDynamicState = &dy;
	gpi.layout = layout;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &pipeline));
	{ // (terrain tiles' compact vertices: the position snorm16, 24 bytes a vertex)
		VkVertexInputBindingDescription cbind{ 0, 24, VK_VERTEX_INPUT_RATE_VERTEX };
		VkVertexInputAttributeDescription cattr{ 0, 0, VK_FORMAT_R16G16B16A16_SNORM, 0 };
		VkPipelineVertexInputStateCreateInfo cvi = vi;
		cvi.pVertexBindingDescriptions = &cbind;
		cvi.pVertexAttributeDescriptions = &cattr;
		VkGraphicsPipelineCreateInfo cgpi = gpi;
		cgpi.pVertexInputState = &cvi;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &cgpi, nullptr, &compactPipeline));
	}
	vkDestroyShaderModule (ctx->device, vs, nullptr);

	// alpha-tested casters: the texture decides where there is a shadow
	VkPushConstantRange apcr{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 20 * sizeof(float) };
	plci.pushConstantRangeCount = 1;
	plci.pPushConstantRanges = &apcr;
	plci.setLayoutCount = 1;
	plci.pSetLayouts = &texLayout;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &alphaLayout));
	VkShaderModule avs = ctx->CreateShaderModule (spv_shadow_alpha_vert, spv_shadow_alpha_vert_size);
	VkShaderModule afs = ctx->CreateShaderModule (spv_shadow_alpha_frag, spv_shadow_alpha_frag_size);
	VkPipelineShaderStageCreateInfo astages[2] = {
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, avs, "main" },
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, afs, "main" }
	};
	VkVertexInputAttributeDescription aattr[2] = {
		{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(NTVERTEX, x) },
		{ 2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(NTVERTEX, tu) }
	};
	vi.vertexAttributeDescriptionCount = 2;
	vi.pVertexAttributeDescriptions = aattr;
	gpi.stageCount = 2;
	gpi.pStages = astages;
	gpi.layout = alphaLayout;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &alphaPipeline));
	vkDestroyShaderModule (ctx->device, avs, nullptr);

	// instanced casters: transforms per instance (binding 1)
	VkShaderModule ivs = ctx->CreateShaderModule (spv_shadow_inst_vert, spv_shadow_inst_vert_size);
	astages[0].module = ivs;
	VkVertexInputBindingDescription ibind[2] = {
		{ 0, sizeof(NTVERTEX), VK_VERTEX_INPUT_RATE_VERTEX },
		{ 1, 48, VK_VERTEX_INPUT_RATE_INSTANCE }
	};
	VkVertexInputAttributeDescription iattr[5] = {
		{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(NTVERTEX, x) },
		{ 2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(NTVERTEX, tu) },
		{ 3, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0 },
		{ 4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16 },
		{ 5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 32 }
	};
	vi.vertexBindingDescriptionCount = 2;
	vi.pVertexBindingDescriptions = ibind;
	vi.vertexAttributeDescriptionCount = 5;
	vi.pVertexAttributeDescriptions = iattr;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &instPipeline));
	vkDestroyShaderModule (ctx->device, ivs, nullptr);
	// impostors: the normal tells the top quad
	VkShaderModule pvs = ctx->CreateShaderModule (spv_shadow_impostor_inst_vert, spv_shadow_impostor_inst_vert_size);
	astages[0].module = pvs;
	VkVertexInputAttributeDescription pattr[6] = {
		{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(NTVERTEX, x) },
		{ 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(NTVERTEX, nx) },
		{ 2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(NTVERTEX, tu) },
		{ 3, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0 },
		{ 4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16 },
		{ 5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 32 }
	};
	vi.vertexAttributeDescriptionCount = 6;
	vi.pVertexAttributeDescriptions = pattr;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &impPipeline));
	vkDestroyShaderModule (ctx->device, pvs, nullptr);
	// buildings of the cities (building.glsl): depth only
	VkShaderModule bvs = ctx->CreateShaderModule (spv_shadow_building_vert, spv_shadow_building_vert_size);
	stage.module = bvs;
	VkVertexInputBindingDescription bbind[2] = {
		{ 0, Scene::BUILDING_VERTEX, VK_VERTEX_INPUT_RATE_VERTEX },
		{ 1, Scene::BUILDING_INSTANCE, VK_VERTEX_INPUT_RATE_INSTANCE }
	};
	VkVertexInputAttributeDescription battr[8] = {
		{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 },
		{ 1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12 },
		{ 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 24 },
		{ 3, 0, VK_FORMAT_R32G32B32_SFLOAT, 40 },
		{ 4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0 },
		{ 5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16 },
		{ 6, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 32 },
		{ 7, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 48 }
	};
	vi.vertexBindingDescriptionCount = 2;
	vi.pVertexBindingDescriptions = bbind;
	vi.vertexAttributeDescriptionCount = 8;
	vi.pVertexAttributeDescriptions = battr;
	gpi.stageCount = 1;
	gpi.pStages = &stage;
	gpi.layout = layout;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &bldPipeline));
	vkDestroyShaderModule (ctx->device, bvs, nullptr);
	vkDestroyShaderModule (ctx->device, afs, nullptr);
	return true;
}

void ShadowMap::Shutdown ()
{
	if (!ctx) return;
	vkDestroyPipeline (ctx->device, pipeline, nullptr);
	vkDestroyPipeline (ctx->device, compactPipeline, nullptr);
	vkDestroyPipelineLayout (ctx->device, layout, nullptr);
	vkDestroyPipeline (ctx->device, alphaPipeline, nullptr);
	vkDestroyPipeline (ctx->device, instPipeline, nullptr);
	vkDestroyPipeline (ctx->device, impPipeline, nullptr);
	vkDestroyPipeline (ctx->device, bldPipeline, nullptr);
	vkDestroyPipelineLayout (ctx->device, alphaLayout, nullptr);
	vkDestroySampler (ctx->device, sampler, nullptr);
	vkDestroySampler (ctx->device, depthSampler, nullptr);
	ctx->DestroyImage (depth);
	ctx = nullptr;
}

void ShadowMap::Begin (const VECTOR3 &c, double r, const VECTOR3 &sunDir)
{
	radius = r;
	sun = sunDir;
	// light frame: f points along the sunlight, ex/ey span the map
	VECTOR3 f = -sunDir;
	VECTOR3 ref = fabs (f.y) < 0.9 ? _V(0, 1, 0) : _V(1, 0, 0);
	VECTOR3 ex = unit (crossp (ref, f));
	VECTOR3 ey = crossp (f, ex);

	// move the centre in whole texels across the map, so that the shadow
	// edges don't crawl when the camera moves
	double texel = TexelSize ();
	double cx = dotp (c, ex), cy = dotp (c, ey);
	centre = c + ex * (std::floor (cx / texel) * texel - cx) + ey * (std::floor (cy / texel) * texel - cy);

	// orthographic projection of the shadow volume (depth 0 towards the sun)
	double dn = DEPTH_NEAR * r, df = DEPTH_FAR * r;
	Mat4 m = Mat4::Identity ();
	m.m[0] = ex.x / r; m.m[4] = ex.y / r; m.m[8]  = ex.z / r;
	m.m[1] = ey.x / r; m.m[5] = ey.y / r; m.m[9]  = ey.z / r;
	m.m[2] = f.x / (dn + df); m.m[6] = f.y / (dn + df); m.m[10] = f.z / (dn + df);
	m.m[14] = dn / (dn + df);
	lightVP = m;

	ctx->BindDepthTarget ({ depth.image, depth.view, DEPTH_FORMAT, { SIZE, SIZE } });
	vkCmdBindPipeline (ctx->Cmd(), VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
	active = true;
}

void ShadowMap::End ()
{
	if (!active) return;
	ctx->EndTarget ();
	active = false;
}

void ShadowMap::DrawMesh (const VkMesh *mesh, const Mat4 &model,
	const std::vector<Mat4> *groupTransforms, const std::vector<uint8_t> *groupVisible)
{
	if (!active || !mesh->VertexBuffer() || !mesh->IndexBuffer()) return;
	VkCommandBuffer cmd = ctx->Cmd();
	VkDeviceSize ofs = 0;
	VkBuffer vb = mesh->VertexBuffer();
	vkCmdBindVertexBuffers (cmd, 0, 1, &vb, &ofs);
	vkCmdBindIndexBuffer (cmd, mesh->IndexBuffer(), 0, VK_INDEX_TYPE_UINT16);
	Mat4 mvp0 = lightVP * model;
	bool alphaBound = false;
	for (uint32_t g = 0; g < mesh->nGroup(); g++) {
		const VkMesh::Group &grp = mesh->GetGroup (g);
		if (!grp.nIndex || grp.transparent || (grp.usrFlag & (VkMesh::GRP_HIDDEN | VkMesh::GRP_OUTSIDE | VkMesh::GRP_NOSHADOW))) continue;
		if (groupVisible && g < groupVisible->size() && !(*groupVisible)[g]) continue;
		Mat4 mvp = (groupTransforms && g < groupTransforms->size()) ? mvp0 * (*groupTransforms)[g] : mvp0;
		float f[20];
		mvp.ToFloat (f);
		bool alpha = grp.alphaTest > 0.0f && grp.tex;
		if (alpha != alphaBound) {
			vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alpha ? alphaPipeline : pipeline);
			alphaBound = alpha;
		}
		if (alpha) {
			f[16] = grp.alphaTest, f[17] = f[18] = f[19] = 0.0f;
			vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaLayout, 0, 1, &grp.tex->set, 0, nullptr);
			vkCmdPushConstants (cmd, alphaLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 20 * sizeof(float), f);
		} else
			vkCmdPushConstants (cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, 16 * sizeof(float), f);
		vkCmdDrawIndexed (cmd, grp.nIndex, 1, grp.firstIndex, grp.vertexOffset, 0);
	}
	if (alphaBound) vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
}

void ShadowMap::DrawMeshInstanced (const VkMesh *mesh, VkBuffer inst, VkDeviceSize instOfs, uint32_t count, const VECTOR3 &origin)
{
	DrawMeshInstanced (mesh, inst, instOfs, count, _M(1,0,0, 0,1,0, 0,0,1), origin, false);
}

void ShadowMap::DrawMeshInstanced (const VkMesh *mesh, VkBuffer inst, VkDeviceSize instOfs, uint32_t count,
	const MATRIX3 &R, const VECTOR3 &origin, bool impostor)
{
	if (!active || !count || !mesh->VertexBuffer() || !mesh->IndexBuffer()) return;
	VkCommandBuffer cmd = ctx->Cmd();
	VkBuffer vbs[2] = { mesh->VertexBuffer(), inst };
	VkDeviceSize ofs[2] = { 0, instOfs };
	vkCmdBindVertexBuffers (cmd, 0, 2, vbs, ofs);
	vkCmdBindIndexBuffer (cmd, mesh->IndexBuffer(), 0, VK_INDEX_TYPE_UINT16);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impostor ? impPipeline : instPipeline);
	Mat4 mvp = lightVP * Mat4::FromRotTrans (R, origin - centre);
	VECTOR3 sl = tmul (R, sun); // (the sun in the frame of the transforms)
	float f[20];
	mvp.ToFloat (f);
	for (uint32_t g = 0; g < mesh->nGroup(); g++) {
		const VkMesh::Group &grp = mesh->GetGroup (g);
		if (!grp.nIndex || grp.transparent || !grp.tex || (grp.usrFlag & (VkMesh::GRP_HIDDEN | VkMesh::GRP_OUTSIDE | VkMesh::GRP_NOSHADOW))) continue;
		f[16] = grp.alphaTest, f[17] = (float)sl.x, f[18] = (float)sl.y, f[19] = (float)sl.z; // (alpha 0: no texels discarded)
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaLayout, 0, 1, &grp.tex->set, 0, nullptr);
		vkCmdPushConstants (cmd, alphaLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 20 * sizeof(float), f);
		vkCmdDrawIndexed (cmd, grp.nIndex, count, grp.firstIndex, grp.vertexOffset, 0);
	}
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
}

void ShadowMap::DrawBuildings (VkBuffer vb, VkBuffer ib, uint32_t firstIndex, uint32_t nIndex, VkBuffer inst, VkDeviceSize instOfs,
	uint32_t count, const MATRIX3 &R, const VECTOR3 &origin, float camAlt)
{
	if (!active || !count || !nIndex) return;
	VkCommandBuffer cmd = ctx->Cmd();
	VkBuffer vbs[2] = { vb, inst };
	VkDeviceSize ofs[2] = { 0, instOfs };
	vkCmdBindVertexBuffers (cmd, 0, 2, vbs, ofs);
	vkCmdBindIndexBuffer (cmd, ib, 0, VK_INDEX_TYPE_UINT16);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bldPipeline);
	float f[20] = {};
	(lightVP * Mat4::FromRotTrans (R, origin - centre)).ToFloat (f);
	f[16] = camAlt;
	vkCmdPushConstants (cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(f), f);
	vkCmdDrawIndexed (cmd, nIndex, count, firstIndex, 0, 0);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
}

void ShadowMap::DrawGeometry (VkBuffer vb, VkBuffer ib, uint32_t nIdx, const Mat4 &model, uint32_t firstIdx)
{
	if (!active) return;
	VkCommandBuffer cmd = ctx->Cmd();
	VkDeviceSize ofs = 0;
	vkCmdBindVertexBuffers (cmd, 0, 1, &vb, &ofs);
	vkCmdBindIndexBuffer (cmd, ib, 0, VK_INDEX_TYPE_UINT16);
	float f[16];
	(lightVP * model).ToFloat (f);
	vkCmdPushConstants (cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(f), f);
	vkCmdDrawIndexed (cmd, nIdx, 1, firstIdx, 0, 0);
}

void ShadowMap::DrawCompact (VkBuffer vb, VkBuffer ib, uint32_t nIdx, const Mat4 &model, uint32_t firstIdx)
{
	if (!active) return;
	VkCommandBuffer cmd = ctx->Cmd();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compactPipeline);
	DrawGeometry (vb, ib, nIdx, model, firstIdx);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline); // (the casters' after it)
}

bool ShadowMap::MayCast (const VECTOR3 &gpos, double rad) const
{
	// the shadow volume: the map's square across, from DEPTH_NEAR radii
	// towards the sun to DEPTH_FAR beyond (tested as a bounding sphere)
	return length (gpos - centre) - rad < radius * (DEPTH_NEAR + 1.5);
}

Mat4 ShadowMap::ReceiverMatrix (const VECTOR3 &camPos, const MATRIX3 &camRot) const
{
	// view space -> global relative to the shadow centre -> shadow clip -> texture coordinates
	Mat4 bias = Mat4::Identity ();
	bias.m[0] = 0.5; bias.m[12] = 0.5;
	bias.m[5] = 0.5; bias.m[13] = 0.5;
	return bias * lightVP * Mat4::FromRotTrans (camRot, camPos - centre);
}
