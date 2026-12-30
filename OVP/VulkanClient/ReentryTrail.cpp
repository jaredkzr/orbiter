// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "ReentryTrail.h"
#include "Plasma.h"
#include "VesselAPI.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include "reentry_trail.vert.h"
#include "reentry_trail.frag.h"
#include "reentry_trail_under.frag.h"

namespace {
	// a point of the ribbon (an instance joins it and the next one)
	struct GpuPoint {
		float pos[4];   // (view), the trail's radius [m]
		float tan[4];   // along the trail (view), how far along it [m] (mod WRAP)
		float light[4]; // what of its light the air lets through (rgb), its strength
		float age[4];   // [s], its afterglow's life, its bright part's life, 1: joined to the next
	};
	struct PushConstants {
		float centre[4]; // the planet's (view), the camera's way through the air from picture to picture [m]
	};
	const double WRAP = 7.0 * 131072.0; // [m] (the noise's periods along the trail all fit in it: reentry_trail.frag)
	const double WIND_LONG = 16.0, WIND_SHORT = 4.0; // [m/s] the wind's eddies

	// how long the afterglow is seen [s], by the air's density: longest at
	// some 75-92 km of the Earth's, quenched and mixed sooner in denser air
	double Afterglow (double rho)
	{
		static const double T[6][2] = { { -6.7, 60.0 }, { -5.7, 120.0 }, { -4.4, 120.0 }, { -3.52, 45.0 }, { -3.0, 16.0 }, { -2.4, 5.0 } };
		double x = std::log10 (std::max (rho, 1e-12));
		if (x <= T[0][0]) return T[0][1];
		for (int i = 1; i < 6; i++)
			if (x < T[i][0]) return T[i - 1][1] + (T[i][1] - T[i - 1][1]) * (x - T[i - 1][0]) / (T[i][0] - T[i - 1][0]);
		return T[5][1];
	}

	// smooth noise along the trail (-1 .. 1, about .4 rms)
	double Noise (double x, uint32_t salt)
	{
		auto at = [salt](double k) {
			uint32_t h = (uint32_t)(int64_t)k * 0x8da6b343u ^ salt * 0x9e3779b9u;
			h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
			return h / 2147483648.0 - 1.0;
		};
		double i = std::floor (x), f = x - i;
		f = f * f * f * (f * (6.0 * f - 15.0) + 10.0);
		return at (i) + (at (i + 1.0) - at (i)) * f;
	}

	double Ease (double x)
	{
		x = std::clamp (x, 0.0, 1.0);
		return x * x * (3.0 - 2.0 * x);
	}

	// what the air between the camera and a point lets through of its light
	// (both from the planet's centre [m]; R its radius, d its air's density
	// at the ground, the Earth's = 1)
	void Through (const VECTOR3 &c, const VECTOR3 &p, double R, double d, float out[3])
	{
		static const double K[3] = { 1.6e-5, 2.1e-5, 3.3e-5 }; // [1/m] at the Earth's sea level: air and haze
		const double H = 7000.0;
		VECTOR3 u = p - c;
		double L = length (u), tau = 0.0;
		// (denser steps about the lowest point of the way)
		double t0 = std::clamp (-dotp (c, u) / std::max (L * L, 1.0), 0.0, 1.0);
		const int N = 8;
		for (int side = 0; side < 2; side++) {
			double w = side ? 1.0 - t0 : t0;
			if (w < 1e-6) continue;
			for (int i = 0; i < N; i++) {
				double a = (i + 0.5) / N, t = t0 + (side ? w : -w) * a * a;
				double h = length (c + u * t) - R;
				tau += std::exp (-std::clamp (h, 0.0, 2e5) / H) * 2.0 * a / N * w * L;
			}
		}
		for (int k = 0; k < 3; k++) out[k] = (float)std::exp (-K[k] * d * tau);
	}
}

bool ReentryTrails::Init (vkc::Context *c, VkDescriptorSetLayout frameLayout, VkImageView detailNoise)
{
	ctx = c;
	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &sampler));
	VkDescriptorSetLayoutBinding b{ 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
	VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	lci.bindingCount = 1, lci.pBindings = &b;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &setLayout));
	VkDescriptorPoolSize psz{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1 };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = 1, pci.poolSizeCount = 1, pci.pPoolSizes = &psz;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool, dai.descriptorSetCount = 1, dai.pSetLayouts = &setLayout;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &set));
	VkDescriptorImageInfo ii{ sampler, detailNoise, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
	VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
	w.dstSet = set, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w.pImageInfo = &ii;
	vkUpdateDescriptorSets (ctx->device, 1, &w, 0, nullptr);

	VkDescriptorSetLayout sl[2] = { frameLayout, setLayout };
	VkPushConstantRange pr{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof (PushConstants) };
	VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	plci.setLayoutCount = 2, plci.pSetLayouts = sl;
	plci.pushConstantRangeCount = 1, plci.pPushConstantRanges = &pr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &layout));

	VkVertexInputBindingDescription bind{ 0, sizeof (GpuPoint), VK_VERTEX_INPUT_RATE_INSTANCE };
	VkVertexInputAttributeDescription attr[8]; // (the point, the next one)
	for (uint32_t i = 0; i < 8; i++) attr[i] = { i, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16 * i };
	VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	vi.vertexBindingDescriptionCount = 1, vi.pVertexBindingDescriptions = &bind;
	vi.vertexAttributeDescriptionCount = 8, vi.pVertexAttributeDescriptions = attr;
	VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
	ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
	VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
	vps.viewportCount = 1, vps.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
	rs.polygonMode = VK_POLYGON_MODE_FILL;
	rs.cullMode = VK_CULL_MODE_NONE;
	rs.lineWidth = 1.0f;
	VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
	ms.rasterizationSamples = ctx->sceneSamples;
	VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	ds.depthTestEnable = VK_TRUE;
	ds.depthWriteEnable = VK_FALSE;
	ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; // reversed z
	VkPipelineColorBlendAttachmentState cba{}; // additive
	cba.colorWriteMask = 0xF;
	cba.blendEnable = VK_TRUE;
	cba.srcColorBlendFactor = cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
	cba.colorBlendOp = VK_BLEND_OP_ADD;
	cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
	cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	cba.alphaBlendOp = VK_BLEND_OP_ADD;
	VkPipelineColorBlendAttachmentState cbm{}; // reactive mask: the strongest contribution
	cbm.colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
	cbm.blendEnable = VK_TRUE;
	cbm.srcColorBlendFactor = cbm.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
	cbm.colorBlendOp = VK_BLEND_OP_MAX;
	cbm.srcAlphaBlendFactor = cbm.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	cbm.alphaBlendOp = VK_BLEND_OP_MAX;
	VkPipelineColorBlendAttachmentState cbs[2] = { cba, cbm };
	VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
	cb.attachmentCount = 2, cb.pAttachments = cbs;
	VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
	dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
	VkShaderModule mods[3] = {
		ctx->CreateShaderModule (spv_reentry_trail_vert, spv_reentry_trail_vert_size),
		ctx->CreateShaderModule (spv_reentry_trail_under_frag, spv_reentry_trail_under_frag_size),
		ctx->CreateShaderModule (spv_reentry_trail_frag, spv_reentry_trail_frag_size) };
	for (int k = 0; k < 2; k++) { // (without the reactive mask, with it)
		VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
		VkFormat formats[2] = { ctx->sceneFormat, VK_FORMAT_R8_UNORM }; // (Scene::REACTIVE_FORMAT)
		rci.colorAttachmentCount = cb.attachmentCount = 1 + k, rci.pColorAttachmentFormats = formats;
		rci.depthAttachmentFormat = ctx->depthFormat;
		VkPipelineShaderStageCreateInfo stages[2] = {
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, mods[0], "main" },
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, mods[1 + k], "main" } };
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
		gpi.layout = layout;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &pipe[k]));
	}
	for (VkShaderModule m : mods) vkDestroyShaderModule (ctx->device, m, nullptr);
	return true;
}

void ReentryTrails::Shutdown ()
{
	if (!ctx) return;
	for (VkPipeline &p : pipe) if (p) vkDestroyPipeline (ctx->device, p, nullptr), p = VK_NULL_HANDLE;
	if (layout) vkDestroyPipelineLayout (ctx->device, layout, nullptr);
	if (pool) vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	if (setLayout) vkDestroyDescriptorSetLayout (ctx->device, setLayout, nullptr);
	if (sampler) vkDestroySampler (ctx->device, sampler, nullptr);
	layout = VK_NULL_HANDLE, pool = VK_NULL_HANDLE, setLayout = VK_NULL_HANDLE, sampler = VK_NULL_HANDLE;
	trails.clear ();
}

void ReentryTrails::Lay (PlumeConfig &cfg)
{
	if (!enabled) return;
	const double simt = oapiGetSimTime ();
	for (DWORD i = 0, n = oapiGetVesselCount (); i < n; i++) {
		OBJHANDLE h = oapiGetVesselByIndex (i);
		VESSEL *v = oapiGetVesselInterface (h);
		if (!v) continue;
		OBJHANDLE body = v->GetAtmRef ();
		double rho = body ? v->GetAtmDensity () : 0.0;
		VECTOR3 air;
		if (rho <= 0.0 || !v->GetAirspeedVector (FRAME_GLOBAL, air)) continue;
		// (its strength by the gas's glow, as the plasma about the ship)
		const double V = length (air), g = SheathState::Glow (1.74e-4 * std::sqrt (rho) * V * V * V, SheathState::StagnationTemp (V, body));
		const double power = (g - 0.1) / 0.9;
		if (power <= 0.0 || V < 300.0) continue;
		auto it = trails.find (h);
		if (it != trails.end () && it->second.lastLay == simt) continue; // (paused)
		bool carried = cfg.ReentryLegacy (v); // (or part of another ship)
		for (DWORD a = 0, na = v->AttachmentCount (true); a < na && !carried; a++)
			carried = v->GetAttachmentStatus (v->GetAttachmentHandle (true, a)) != nullptr;
		if (carried) continue;

		Trail &t = trails[h];
		const double len = v->GetSize (), alt = v->GetAltitude (), dt = simt - t.lastLay;
		VECTOR3 gp, lp;
		v->GetGlobalPos (gp);
		gp -= air * (2.0 * len / V);
		oapiGlobalToLocal (body, &gp, &lp);
		// (another planet, the time gone back, the ship put elsewhere: begun anew)
		double d = 0.0;
		if (!t.pts.empty ()) {
			const Point &q = t.pts.back ();
			d = length (lp - q.pos);
			if (body != t.body || dt < 0.0 || (dt < 5.0 && std::fabs (d - V * dt) > 0.3 * V * dt + 300.0)) t.pts.clear ();
		}
		Point p{};
		p.pos = lp, p.t0 = simt;
		p.width = (float)std::max (0.6 * len, 6.0);
		p.life = (float)Afterglow (rho);
		p.bright = p.life / 34.0f; // [s] (e-fold: a bright part of some 10 s of 120)
		bool fresh = t.pts.empty () || dt > std::max (0.5, 2.5 * oapiGetSimStep ());
		if (fresh) t.start = simt;
		p.power = (float)(power * Ease ((simt - t.start) / 0.7));
		p.s = t.pts.empty () ? 0.0 : t.pts.back ().s + d;
		// the wind there, and the eddies that bend it
		{
			VECTOR3 up = unit (lp), east = unit (_V(-lp.z, 0.0, lp.x)), north = crossp (up, east);
			if (north.y < 0.0) north = -north;
			VECTOR3 w = oapiGetModelWind (body, std::atan2 (lp.z, lp.x), std::asin (up.y), alt);
			p.wind = east * w.x + up * w.y + north * w.z;
			for (int k = 0; k < 2; k++) {
				double x = p.s / (k ? 8000.0 : 27000.0);
				p.bend[k] = east * (1.6 * Noise (x, 11 + k)) + north * (1.6 * Noise (x, 21 + k)) + up * (0.7 * Noise (x, 31 + k));
			}
		}
		t.body = body, t.lastLay = simt, t.size = len;
		if (fresh) {
			p.brk = true;
			t.pts.push_back (p);
			p.brk = false;
			t.pts.push_back (p);
			continue;
		}
		// the ship's point moved on with it; left where it is once it is
		// far enough from the one before
		const Point q = t.pts[t.pts.size () - 2];
		const double step = std::clamp (V * p.life / 900.0, 100.0, 1000.0);
		t.pts.back () = p;
		if (p.s - q.s >= step) t.pts.push_back (p);
	}
}

bool ReentryTrails::Under (const VECTOR3 &camPos)
{
	OBJHANDLE hp = oapiCameraProxyGbody ();
	if (!hp) return false;
	VECTOR3 gp;
	oapiGetGlobalPos (hp, &gp);
	return length (camPos - gp) - oapiGetSize (hp) < 15e3;
}

void ReentryTrails::Draw (VkDescriptorSet frameSet, const VECTOR3 &camPos, const MATRIX3 &camRot, bool mask, OBJHANDLE own)
{
	count = 0, shown = 0.0;
	if (!enabled || trails.empty ()) return;
	const double simt = oapiGetSimTime ();
	for (auto it = trails.begin (); it != trails.end ();) {
		Trail &t = it->second;
		if (simt < t.lastLay - 1.0) t.pts.clear ();
		while (!t.pts.empty () && simt - t.pts.front ().t0 > t.pts.front ().life) t.pts.pop_front ();
		if (t.pts.empty ()) { it = trails.erase (it); continue; }
		++it;
	}
	std::vector<GpuPoint> gpu;
	std::vector<VECTOR3> vp;
	struct Part { uint32_t first, n; PushConstants pc; };
	std::vector<Part> parts;
	for (auto &kv : trails) {
		Trail &t = kv.second;
		const size_t n = t.pts.size ();
		if (n < 2 || kv.first == own) continue;
		VECTOR3 gp, cam;
		MATRIX3 R;
		oapiGetGlobalPos (t.body, &gp);
		oapiGetRotationMatrix (t.body, &R);
		cam = tmul (R, camPos - gp);
		// (from picture to picture: what passes the camera faster than it is
		// long is a blur, not a flicker)
		if (parts.empty () && !oapiGetPause ()) {
			double d = length (cam - camLast);
			camStep = d > 1e5 ? 0.0f : (float)d;
			camLast = cam;
		}
		const ATMCONST *ac = oapiGetPlanetAtmConstants (t.body);
		const double Rp = oapiGetSize (t.body), dens = ac ? ac->rho0 / 1.225 : 0.0;
		vp.resize (n);
		for (size_t i = 0; i < n; i++) {
			const Point &p = t.pts[i];
			double age = std::max (simt - p.t0, 0.0);
			// (the eddies take a while to take hold of it)
			double a = age * age / (age + 4.0);
			vp[i] = p.pos + p.wind * age + p.bend[0] * (WIND_LONG * a) + p.bend[1] * (WIND_SHORT * a);
		}
		Part part{ (uint32_t)gpu.size (), 0, {} };
		VECTOR3 c = tmul (camRot, gp - camPos);
		part.pc.centre[0] = (float)c.x, part.pc.centre[1] = (float)c.y, part.pc.centre[2] = (float)c.z, part.pc.centre[3] = camStep;
		const double head = t.pts.back ().s, sBase = std::floor (t.pts.front ().s / WRAP) * WRAP, fadeIn = 16.0 * t.size; // (as the gas about the ship fades: plasma_vol.frag's box)
		auto tangent = [&](size_t i) {
			size_t a = (i > 0 && !t.pts[i].brk) ? i - 1 : i, b = (i + 1 < n && !t.pts[i + 1].brk) ? i + 1 : i;
			VECTOR3 g = vp[b] - vp[a];
			double l = length (g);
			return l > 1e-6 ? g / l : _V(0, 0, 1);
		};
		for (size_t i = 0; i < n; i++) {
			const Point &p = t.pts[i];
			const bool joined = i + 1 < n && !t.pts[i + 1].brk;
			const Point &q = joined ? t.pts[i + 1] : p;
			const VECTOR3 a = vp[i], ab = joined ? vp[i + 1] - a : _V(0, 0, 0), ta = tangent (i), tb = joined ? tangent (i + 1) : ta;
			// (finer near the camera, and where it leaves the ship)
			int m = 1;
			if (double L = length (ab); L > 0.0) {
				double x = std::clamp (dotp (cam - a, ab) / (L * L), 0.0, 1.0);
				m = (int)std::clamp (L / std::max (0.35 * length (a + ab * x - cam), 30.0), 1.0, 24.0);
				if (head - p.s < 3000.0) m = std::max (m, 8);
				if (head - q.s < fadeIn) m = std::clamp ((int)std::ceil (6.0 * L / fadeIn), m, 96);
			}
			float la[3], lb[3];
			Through (cam, a, Rp, dens, la);
			if (joined) Through (cam, a + ab, Rp, dens, lb); else std::copy (la, la + 3, lb);
			for (int k = 0; k < m; k++) {
				const double f = (double)k / m, s = p.s + (q.s - p.s) * f, age = std::max (simt - (p.t0 + (q.t0 - p.t0) * f), 0.0);
				auto mix = [f](float x, float y) { return (float)(x + (y - x) * f); };
				VECTOR3 x = tmul (camRot, mul (R, a + ab * f - cam)), g = tmul (camRot, mul (R, unit (ta + (tb - ta) * f)));
				GpuPoint o;
				o.pos[0] = (float)x.x, o.pos[1] = (float)x.y, o.pos[2] = (float)x.z;
				o.pos[3] = (float)(mix (p.width, q.width) + 60.0 * std::pow (age, 0.82));
				o.tan[0] = (float)g.x, o.tan[1] = (float)g.y, o.tan[2] = (float)g.z, o.tan[3] = (float)std::fmod (s - sBase, WRAP);
				for (int j = 0; j < 3; j++) o.light[j] = mix (la[j], lb[j]);
				// (from the ship back: its sheath and wake over its first lengths)
				o.light[3] = mix (p.power, q.power) * (float)Ease ((head - s) / fadeIn);
				o.age[0] = (float)age, o.age[1] = mix (p.life, q.life), o.age[2] = mix (p.bright, q.bright), o.age[3] = joined ? 1.0f : 0.0f;
				gpu.push_back (o);
			}
		}
		part.n = (uint32_t)gpu.size () - part.first - 1;
		parts.push_back (part);
		count += (uint32_t)n;
		shown = std::max (shown, head - t.pts.front ().s);
	}
	if (parts.empty ()) return;
	vkc::Context::Transient tr = ctx->AllocTransient (gpu.size () * sizeof (GpuPoint));
	if (!tr.ptr) return;
	memcpy (tr.ptr, gpu.data (), gpu.size () * sizeof (GpuPoint));
	VkCommandBuffer cmd = ctx->Cmd ();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[mask]);
	VkDescriptorSet s[2] = { frameSet, set };
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, s, 0, nullptr);
	vkCmdBindVertexBuffers (cmd, 0, 1, &tr.buffer, &tr.offset);
	for (const Part &p : parts) {
		vkCmdPushConstants (cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof (p.pc), &p.pc);
		vkCmdDraw (cmd, 4, p.n, 0, p.first);
	}
	ctx->GpuMark ("reentry trails");
}
