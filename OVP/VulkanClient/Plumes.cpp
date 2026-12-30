// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Plumes.h"
#include "GfxSettings.h"
#include "VkTexture.h"
#include "VesselAPI.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>

#include "plume.vert.h"
#include "plume_comp.frag.h"
#include "plume.frag.h"
#include "post.vert.h"
#include "shimmer.frag.h"
#include "scorch.vert.h"
#include "scorch.frag.h"

namespace {

	// emission colours are linear; brightness 1 is about a sunlit white surface
	// Flame: colours and brightness after photographs of launches (Shuttle
	// SRBs and SSMEs, Saturn V, Falcon 9, Delta IV, Titan II, Proton).
	// Smoke: white aluminium oxide and condensed water of solid motors in a
	// dense, lasting column; tan soot of kerosene near the ground; steam of
	// hydrogen and methane engines in dense air; brownish nitrogen dioxide
	// of hypergolic propellants.
	const PlumeClass classes[(int)PlumeType::Count] = {
		//  name          pe [Pa]  core                 bright  diamonds             bright  afterburning        bright smoke  vac   turb  flow
		//                smoke colour              opacity life  air0   air1   trail contrail light radiance jet
		// (ion: a faint, see-through blue glow - xenon or krypton ions - a
		// saturated blue, not the near-white that read as milky over the
		// sunlit Earth)
		{ "ion",          1.0,   { 0.22f, 0.38f, 1.0f }, 0.5f, { 0, 0, 0 },          0.0f, { 0, 0, 0 },          0.0f, 0.0f,  1.0f, 0.2f,  4.0f,
		                  { 0, 0, 0 },              0.0f,  0.0f, 0.0f,  1.0f, 0.0f, 0.0f, 0.0f, 0.0f },
		// (plasma: a white-hot core, blown out and blooming like a solid
		// motor's, with violet in the shock discs and the mixing layer. Its
		// light as drawn, in the violet of its afterglow (the drawn flame's
		// near-white lit the dust grey, the splash lost in it): at 60, twenty
		// times the drawn flame, the runway behind a ground run was lit
		// brighter than the jet, a pink fog it was lost in; the brighter
		// core lights the dust a hover raises at night as 60 did the dimmer one)
		{ "plasma",       5e3,   { 0.72f, 0.76f, 1.0f }, 3.0f, { 0.85f, 0.8f, 1.0f }, 6.0f, { 0.8f, 0.55f, 1.0f }, 1.2f, 0.0f,  0.8f, 0.5f, 60.0f,
		                  { 0, 0, 0 },              0.0f,  0.0f, 0.0f,  1.0f, 0.0f, 0.0f, 0.0f, 0.0f, { 0.75f, 0.5f, 1.0f } },
		// (hydrolox: no long trail - its steam is unseen beside a launch's
		// solid motors; VVessel::EmitSmoke thins its free jet's smoke too)
		{ "hydrolox",     2e4,   { 0.45f, 0.55f, 1.0f }, 0.35f, { 1.0f, 0.82f, 0.7f }, 5.0f, { 1.0f, 0.55f, 0.3f }, 0.3f, 0.0f,  0.4f, 0.6f, 200.0f,
		                  { 0.96f, 0.96f, 0.96f },  0.30f, 12.0f, 0.4f, 0.9f, 0.0f,  1.0f, 20.0f, 120.0f, { 0, 0, 0 }, 0.9f },
		{ "methalox",     4e4,   { 0.40f, 0.50f, 1.0f }, 0.6f, { 0.9f, 0.75f, 1.0f }, 5.0f, { 1.0f, 0.5f, 0.2f },  0.8f, 0.0f,  0.5f, 0.7f, 45.0f,
		                  { 0.95f, 0.95f, 0.95f },  0.22f, 10.0f, 0.5f, 0.95f, 0.2f, 0.9f, 40.0f, 150.0f },
		{ "kerolox",      7e4,   { 1.0f, 0.62f, 0.25f }, 2.5f, { 1.0f, 0.85f, 0.6f }, 5.0f, { 1.0f, 0.45f, 0.12f }, 4.0f, 0.02f, 0.35f, 1.0f, 40.0f,
		                  { 0.58f, 0.49f, 0.40f },  0.45f, 10.0f, 0.6f, 0.95f, 0.5f, 0.7f, 150.0f, 150.0f },
		{ "hypergolic",   3e4,   { 1.0f, 0.58f, 0.45f }, 0.9f, { 1.0f, 0.75f, 0.6f }, 3.0f, { 1.0f, 0.5f, 0.3f },  1.2f, 0.01f, 0.5f, 0.7f, 45.0f,
		                  { 0.74f, 0.50f, 0.32f },  0.40f, 12.0f, 0.3f, 0.9f, 0.4f, 0.0f, 60.0f, 150.0f },
		{ "solid",        7e4,   { 1.0f, 0.94f, 0.82f }, 6.0f, { 0, 0, 0 },          0.0f, { 1.0f, 0.65f, 0.3f }, 6.0f, 0.25f, 0.6f, 1.2f, 150.0f,
		                  { 0.95f, 0.95f, 0.93f },  0.85f, 40.0f, 0.0001f, 0.03f, 1.0f, 0.0f, 300.0f, 500.0f, { 1.0f, 0.48f, 0.14f } },
		// (hypergolic attitude thrusters: a thin, see-through puff, bright at the
		// nozzle only, after photographs of the Shuttle's and Dragon's RCS)
		{ "rcs",          3e3,   { 1.0f, 0.78f, 0.52f }, 1.6f, { 0, 0, 0 },          0.0f, { 1.0f, 0.6f, 0.4f },  0.3f, 0.0f,  1.0f, 0.4f, 30.0f,
		                  { 0.93f, 0.90f, 0.84f },  0.30f, 0.2f, -2.0f, -1.0f, 0.0f, 0.0f, 30.0f, 0.0f },
		// (cold gas, e.g. nitrogen: no flame; a faint frosty cone in sunlight)
		{ "coldgas",      2e3,   { 0.02f, 0.02f, 0.025f }, 1.0f, { 0, 0, 0 },        0.0f, { 0, 0, 0 },          0.0f, 0.0f,  1.0f, 0.3f, 20.0f,
		                  { 0.95f, 0.96f, 1.0f },   0.12f, 0.5f, -2.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f },
		{ "texture",      0.0,   { 1, 1, 1 },            1.0f, { 0, 0, 0 },          0.0f, { 0, 0, 0 },          0.0f, 0.0f,  1.0f, 0.0f,  0.0f,
		                  { 0, 0, 0 },              0.0f,  0.0f, 0.0f,  1.0f, 0.0f, 0.0f, 0.0f, 0.0f },
	};


	double Clamp01 (double x) { return std::clamp (x, 0.0, 1.0); }

	std::string Lower (std::string s)
	{
		for (auto &c : s) c = (char)tolower ((unsigned char)c);
		return s;
	}

	bool InGroup (VESSEL *v, THGROUP_TYPE g, THRUSTER_HANDLE th, int *idx = nullptr)
	{
		DWORD n = v->GetGroupThrusterCount (g);
		for (DWORD i = 0; i < n; i++)
			if (v->GetGroupThruster (g, i) == th) {
				if (idx) *idx = (int)i;
				return true;
			}
		return false;
	}

	// index of the thruster among the vessel's attitude thrusters (-1: none)
	int AttitudeIndex (VESSEL *v, THRUSTER_HANDLE th)
	{
		std::vector<THRUSTER_HANDLE> seen;
		for (int g = THGROUP_ATT_PITCHUP; g <= THGROUP_ATT_BACK; g++) {
			DWORD n = v->GetGroupThrusterCount ((THGROUP_TYPE)g);
			for (DWORD i = 0; i < n; i++) {
				THRUSTER_HANDLE h = v->GetGroupThruster ((THGROUP_TYPE)g, i);
				if (std::find (seen.begin(), seen.end(), h) != seen.end()) continue;
				if (h == th) return (int)seen.size();
				seen.push_back (h);
			}
		}
		return -1;
	}

} // namespace

// ======================================================================
// Engine classes and configuration

const PlumeClass &PlumeConfig::Class (PlumeType t)
{
	return classes[std::clamp ((int)t, 0, (int)PlumeType::Count - 1)];
}

DayLook DayLook::Get ()
{
	// (ORBITER_VK_PLUMEDAY=0: none)
	static const DayLook L = [] {
		const char *e = getenv ("ORBITER_VK_PLUMEDAY");
		DayLook l;
		if (!e || atoi (e)) l = { 0.35f, 0.7f, 0.35f, 1.3f, 0.45f };
		if (const char *t = getenv ("ORBITER_VK_PLUMEDAY_PRM")) sscanf (t, "%f,%f,%f,%f,%f", &l.flame, &l.most, &l.veil, &l.colour, &l.heat);
		return l;
	} ();
	return L;
}

PlumeType PlumeConfig::Infer (VESSEL *v, void *thp)
{
	THRUSTER_HANDLE th = (THRUSTER_HANDLE)thp;
	if (!th) return PlumeType::Texture; // (an exhaust without a thruster: keep the add-on's look)
	bool primary = InGroup (v, THGROUP_MAIN, th) || InGroup (v, THGROUP_RETRO, th) || InGroup (v, THGROUP_HOVER, th);
	double isp = v->GetThrusterIsp0 (th), thrust = v->GetThrusterMax0 (th);
	if (isp >= 1e6) return PlumeType::Texture; // (a helper, e.g. separation bolts)
	if (isp < 1500.0) return PlumeType::ColdGas; // (compressed gas: no combustion)
	if (!primary && AttitudeIndex (v, th) >= 0) return PlumeType::RCS;
	if (isp >= 15e3) return thrust < 5e3 ? PlumeType::Ion : PlumeType::Plasma;
	if (isp >= 4e3) return PlumeType::Hydrolox; // (and nuclear thermal: hot hydrogen)
	if (isp >= 3.4e3) return PlumeType::Methalox;
	if (isp >= 2.9e3) return thrust >= 3e5 ? PlumeType::Kerolox : PlumeType::Hypergolic;
	return thrust >= 3e5 ? PlumeType::Solid : PlumeType::Hypergolic;
}

bool PlumeConfig::ReentryLegacy (VESSEL *v)
{
	const char *cn = v->GetClassName ();
	std::string cls = cn ? cn : "";
	auto it = reentryLegacy.find (cls);
	if (it != reentryLegacy.end()) return it->second;
	// (ReentryLegacy [=] TRUE|FALSE: for the whole class; the file's other
	// lines are the core's, VESSEL::GetExhaustPlume)
	bool legacy = false;
	std::string path = "Config/VK/Plumes/" + cls + ".cfg";
	std::ifstream f (path);
	std::string line;
	while (std::getline (f, line)) {
		if (auto c = line.find (';'); c != std::string::npos) line.resize (c);
		std::istringstream ss (line);
		std::string tag, val;
		if (!(ss >> tag) || Lower (tag) != "reentrylegacy") continue;
		if ((ss >> val) && val == "=") ss >> val;
		val = Lower (val);
		legacy = val == "true" || val == "1" || val == "yes";
	}
	return reentryLegacy[cls] = legacy;
}

int PlumeConfig::TypeNamed (const char *name)
{
	std::string t = Lower (name ? name : "");
	for (int k = 0; k < (int)PlumeType::Count; k++)
		if (t == classes[k].name) return k;
	return -1;
}

PlumeClass PlumeOverride::Apply (const PlumeClass &c) const
{
	PlumeClass o = c;
	if (smoke == PLUMESMOKE_NONE) o.smokeOpacity = 0.0f, o.trail = 0.0f;
	else if (smoke == PLUMESMOKE_SPEC) {
		for (int k = 0; k < 3; k++) if (smokeAlbedo[k] >= 0.0f) o.smokeAlbedo[k] = smokeAlbedo[k];
		if (smokeOpacity >= 0.0f) o.smokeOpacity = smokeOpacity;
		if (smokeLife > 0.0f) o.smokeLife = smokeLife;
		if (smokeTrail >= 0.0f) o.trail = smokeTrail;
	}
	return o;
}

PlumeOverride PlumeConfig::Get (VESSEL *v, unsigned idx)
{
	PlumeOverride o;
	EXHAUSTSPEC es;
	if (!v->GetExhaustSpec (idx, &es)) return o;
	// (testing: ORBITER_VK_PLUME_TYPE forces the class of all engines but attitude thrusters)
	static int forced = -2;
	if (forced == -2) {
		forced = -1;
		if (const char *e = getenv ("ORBITER_VK_PLUME_TYPE")) forced = TypeNamed (e);
	}
	if (forced >= 0 && Infer (v, es.th) != PlumeType::RCS) o.type = forced;
	// the declared look (a vessel definition, the module), over the class's
	// Config/VK/Plumes rules: resolved by the core
	PLUMESPEC s;
	if (!v->GetExhaustPlume (idx, &s) || !s.flags) return o;
	if (s.flags & PLUMEF_TYPE) {
		int k = TypeNamed (s.type);
		if (k >= 0) o.type = k;
		else {
			static std::set<std::string> told;
			if (told.insert (s.type).second) oapiWriteLogV ("VulkanClient: unknown plume type %s (inferred instead)", s.type);
		}
	}
	if (s.flags & PLUMEF_SCALE) o.scale = (float)s.scale;
	if (s.flags & PLUMEF_LENGTH) o.length = (float)s.length;
	if (s.flags & PLUMEF_BRIGHTNESS) o.brightness = (float)s.brightness;
	if (s.flags & PLUMEF_SMOKE) {
		o.smoke = s.smoke;
		for (int k = 0; k < 3; k++) o.smokeAlbedo[k] = (float)s.smokeColour[k];
		o.smokeOpacity = (float)s.smokeOpacity, o.smokeLife = (float)s.smokeLife, o.smokeTrail = (float)s.smokeTrail;
	}
	if (s.flags & PLUMEF_LIGHT) o.noLight = s.light == PLUMELIGHT_NONE;
	return o;
}

// ======================================================================
// Renderer

struct PlumeRenderer::Params { // plume.glsl
	float toLocal[16]; // view -> plume space [m]: z along the flow, origin at the nozzle exit
	float shape[4];    // exit radius [m], length, jet radius after the exit (expansion), spread (tan of the half angle)
	float shape2[4];   // shock cell spacing, shock diamond strength, attitude thruster cone (1), cells of the diamonds' fade
	float core[4];     // core emission (rgb), vacuum fraction
	float diamond[4];  // shock diamond emission (rgb), spread of the mixing layer
	float outer[4];    // afterburning emission (rgb), streakiness (0..1: the lower the Isp, the more)
	float misc[4];     // time [s], turbulence drift, smoke extinction, turbulence
	float misc2[4];    // texture tint amount, seed, sunlight reaching the plume, shutter blur [exit radii]
	float bend[4];     // crossflow direction (xy, plume space), bending scale, -
	float boxMin[4];   // bounding box
	float boxMax[4];
	float hit[4];      // where the jet meets a surface, heat there (0: none)
	float hitN[4];     // surface normal (towards the jet), jet radius there
	float hit2[4];     // reach of the gas spreading along the surface, fraction of the jet blocked
};                     // (lengths in exit radii)

namespace {
	// The camera (exposure plan M2): a class's visible radiance at full
	// thrust in sea-level air [1 = a sunlit white surface, 4.0e4 cd/m^2],
	// the flame drawn and its light one value: solid motors' alumina at
	// 2400-3000 K 100-400, kerosene's soot at 2000-2300 K 12-50, hypergolics
	// and attitude thrusters a faint orange, methane and hydrogen nearly
	// invisible by day (1e-2-1e-1, 3e-3-3e-2), an ion engine about 1e-4; the
	// fictional plasma drive as its light was. 0: as drawn (cold gas, a
	// texture)
	float RealRadiance (const PlumeClass &c)
	{
		static const struct { const char *name; float L; } T[] = {
			{ "solid", 200.0f }, { "kerolox", 25.0f }, { "hypergolic", 1.0f }, { "rcs", 1.0f },
			{ "methalox", 0.05f }, { "hydrolox", 0.01f }, { "ion", 1e-4f }, { "plasma", 60.0f } };
		for (const auto &t : T) if (!strcmp (c.name, t.name)) return t.L;
		return 0.0f;
	}
	// the classes too faint to be seen by day at that: drawn brighter then (PlumeRenderer::dayShow)
	bool Faint (PlumeType t) { return t == PlumeType::Hydrolox || t == PlumeType::Methalox || t == PlumeType::Ion; }
	// the drawn emission's scale to it
	float CameraScale (const PlumeClass &c)
	{
		float real = RealRadiance (c);
		if (real <= 0.0f) return 1.0f;
		float nominal = 0.0f;
		for (int k = 0; k < 3; k++)
			nominal = std::max (nominal, 1.1f * (0.5f * c.core[k] * c.coreBrightness + 0.35f * c.outer[k] * c.outerBrightness));
		return nominal > 0.0f ? real / nominal : 1.0f;
	}
	// (shimmer.frag HeatBuffer: the slots' counts, then the sources, slot * MAX_HEAT + i, four vec4 each)
	constexpr VkDeviceSize HEAT_SRC = 4 * 16;
	constexpr VkDeviceSize HEAT_BUF = 16 + HEAT_SRC * PlumeRenderer::MAX_HEAT * vkc::FRAMES_IN_FLIGHT;
	// a flame's hot part: at most some 25 exit radii (a booster's length for
	// the Shuttle's SRBs, whose flame at sea level is drawn far longer, as
	// photographs show it): its light and the gas it spreads along a surface
	// it meets
	constexpr double HOT_LENGTH = 25.0;
}

VkDeviceSize PlumeRenderer::BufferSize () const
{
	return 16 + sizeof(Params) * MAX_PLUMES * vkc::FRAMES_IN_FLIGHT;
}

bool PlumeRenderer::Init (vkc::Context *c, VkDescriptorSetLayout frameLayout, VkDescriptorSetLayout texLayout,
	VkDescriptorSetLayout atmLayout, VkImageView shapeNoise, VkImageView detailNoise)
{
	ctx = c;
	buf = ctx->CreateBuffer (BufferSize (), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
	memset (buf.mapped, 0, BufferSize ());
	// (the hot air of fireballs and site fires for the shimmer: a slot per
	// frame in flight of a count and MAX_HEAT sources of four vec4)
	heatBuf = ctx->CreateBuffer (HEAT_BUF, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
	memset (heatBuf.mapped, 0, HEAT_BUF);
	shapeView = shapeNoise, detailView = detailNoise;
	enabled = vkc::Gfx ().plumes;
	if (const char *e = getenv ("ORBITER_VK_PLUME_FULLRES")) halfRes = atoi (e) == 0;

	VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
	sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &repeatSampler));
	sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
	sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &clampSampler));

	// prepass, plume buffer, noise volumes
	VkDescriptorSetLayoutBinding b[4]{};
	for (uint32_t i = 0; i < 4; i++)
		b[i] = { i, i == 1 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
	VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	lci.bindingCount = 4;
	lci.pBindings = b;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &setLayout));
	VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1 } };
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = 1, pci.poolSizeCount = 2, pci.pPoolSizes = ps;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &pool));
	VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	dai.descriptorPool = pool, dai.descriptorSetCount = 1, dai.pSetLayouts = &setLayout;
	VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &set));

	VkDescriptorSetLayout sets[4] = { frameLayout, setLayout, texLayout, atmLayout };
	VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 9 * sizeof(uint32_t) };
	VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	plci.setLayoutCount = 4, plci.pSetLayouts = sets;
	plci.pushConstantRangeCount = 1, plci.pPushConstantRanges = &pcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &layout));

	VkShaderModule vs = ctx->CreateShaderModule (spv_plume_vert, spv_plume_vert_size);
	VkShaderModule fs = ctx->CreateShaderModule (spv_plume_frag, spv_plume_frag_size);
	VkPipelineShaderStageCreateInfo stages[2] = {
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" },
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" }
	};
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
	ms.rasterizationSamples = ctx->sceneSamples;
	// no depth test: the march stops at the prepass depth
	VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	VkPipelineColorBlendAttachmentState cba{};
	cba.colorWriteMask = 0xF;
	cba.blendEnable = VK_TRUE; // premultiplied: emission plus the scene times the transmittance
	cba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
	cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	cba.colorBlendOp = VK_BLEND_OP_ADD;
	cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
	cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	cba.alphaBlendOp = VK_BLEND_OP_ADD;
	// reactive mask (temporal anti-aliasing): the strongest contribution
	VkPipelineColorBlendAttachmentState cbm{};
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
	VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
	VkFormat formats[2] = { ctx->sceneFormat, VK_FORMAT_R8_UNORM }; // (Scene::REACTIVE_FORMAT)
	rci.colorAttachmentCount = 2;
	rci.pColorAttachmentFormats = formats;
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
	gpi.layout = layout;
	// (ORBITER_VK_PLUME_SKIP=0: an attitude thruster's jet meeting a
	// surface marched through all its box, as before, for tests; plume.frag)
	static int skipOn = getenv ("ORBITER_VK_PLUME_SKIP") ? atoi (getenv ("ORBITER_VK_PLUME_SKIP")) : 1;
	VkSpecializationMapEntry nme{ 0, 0, sizeof(int) };
	VkSpecializationInfo nsi{ 1, &nme, sizeof(int), &skipOn };
	stages[1].pSpecializationInfo = &nsi;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &pipe));
	{
		// half resolution: into the plumes' own images (light; the
		// transmittance multiplied in alpha, from 1), single-sampled
		VkPipelineMultisampleStateCreateInfo hms = ms;
		hms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
		// (and where the plumes are: their light-weighted distance, summed)
		VkPipelineColorBlendAttachmentState cbz{};
		cbz.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
		cbz.blendEnable = VK_TRUE;
		cbz.srcColorBlendFactor = cbz.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
		cbz.colorBlendOp = VK_BLEND_OP_ADD;
		cbz.srcAlphaBlendFactor = cbz.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		cbz.alphaBlendOp = VK_BLEND_OP_ADD;
		VkPipelineColorBlendAttachmentState hcbs[3] = { cba, cbm, cbz };
		hcbs[0].srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
		hcbs[0].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		VkPipelineColorBlendStateCreateInfo hcb = cb;
		hcb.attachmentCount = 3, hcb.pAttachments = hcbs;
		VkFormat hformats[3] = { HALF_FORMAT, VK_FORMAT_R8_UNORM, HALF_Z_FORMAT };
		VkPipelineRenderingCreateInfo hrci = rci;
		hrci.colorAttachmentCount = 3;
		hrci.pColorAttachmentFormats = hformats;
		VkGraphicsPipelineCreateInfo hgpi = gpi;
		hgpi.pNext = &hrci;
		hgpi.pMultisampleState = &hms;
		hgpi.pColorBlendState = &hcb;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &hgpi, nullptr, &halfPipe));
	}
	vkDestroyShaderModule (ctx->device, vs, nullptr);
	vkDestroyShaderModule (ctx->device, fs, nullptr);
	{
		// composite (plume_comp.frag): the half-size images and the prepass
		VkDescriptorSetLayoutBinding cbd[3]{};
		for (uint32_t i = 0; i < 3; i++) cbd[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
		VkDescriptorSetLayoutCreateInfo clci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
		clci.bindingCount = 3, clci.pBindings = cbd;
		VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &clci, nullptr, &compSetLayout));
		VkDescriptorPoolSize cps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 };
		VkDescriptorPoolCreateInfo cpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
		cpci.maxSets = 1, cpci.poolSizeCount = 1, cpci.pPoolSizes = &cps;
		VK_CHECK(vkCreateDescriptorPool (ctx->device, &cpci, nullptr, &compPool));
		VkDescriptorSetAllocateInfo cdai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		cdai.descriptorPool = compPool, cdai.descriptorSetCount = 1, cdai.pSetLayouts = &compSetLayout;
		VK_CHECK(vkAllocateDescriptorSets (ctx->device, &cdai, &compSet));
		VkPipelineLayoutCreateInfo cplci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		cplci.setLayoutCount = 1, cplci.pSetLayouts = &compSetLayout;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &cplci, nullptr, &compLayout));
		VkShaderModule cvs = ctx->CreateShaderModule (spv_post_vert, spv_post_vert_size);
		VkShaderModule cfs = ctx->CreateShaderModule (spv_plume_comp_frag, spv_plume_comp_frag_size);
		VkPipelineShaderStageCreateInfo cst[2] = {
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, cvs, "main" },
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, cfs, "main" } };
		VkPipelineVertexInputStateCreateInfo cvi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
		// the scene times the plumes' transmittance, plus their light
		VkPipelineColorBlendAttachmentState ccbs[2] = { cba, cbm };
		ccbs[0].dstColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		VkPipelineColorBlendStateCreateInfo ccb = cb;
		ccb.pAttachments = ccbs;
		VkGraphicsPipelineCreateInfo cgpi = gpi;
		cgpi.pStages = cst;
		cgpi.pVertexInputState = &cvi;
		cgpi.pColorBlendState = &ccb;
		cgpi.layout = compLayout;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &cgpi, nullptr, &compPipe));
		vkDestroyShaderModule (ctx->device, cvs, nullptr);
		vkDestroyShaderModule (ctx->device, cfs, nullptr);
	}

	// heat shimmer: source, plume buffer, noise volumes, prepass; a
	// full-screen pass into the scene (single-sampled scenes only)
	shimmer = vkc::Gfx ().shimmer;
	if (ctx->sceneSamples != VK_SAMPLE_COUNT_1_BIT) shimmer = false;
	{
		VkSamplerCreateInfo lsc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
		lsc.magFilter = lsc.minFilter = VK_FILTER_LINEAR;
		lsc.addressModeU = lsc.addressModeV = lsc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		VK_CHECK(vkCreateSampler (ctx->device, &lsc, nullptr, &linearClamp));
		VkDescriptorSetLayoutBinding sb[6]{};
		for (uint32_t i = 0; i < 6; i++)
			sb[i] = { i, i == 1 || i == 5 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
		VkDescriptorSetLayoutCreateInfo slci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
		slci.bindingCount = 6, slci.pBindings = sb;
		VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &slci, nullptr, &shimmerSetLayout));
		VkDescriptorPoolSize sps[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 } };
		VkDescriptorPoolCreateInfo spci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
		spci.maxSets = 1, spci.poolSizeCount = 2, spci.pPoolSizes = sps;
		VK_CHECK(vkCreateDescriptorPool (ctx->device, &spci, nullptr, &shimmerPool));
		VkDescriptorSetAllocateInfo sdai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		sdai.descriptorPool = shimmerPool, sdai.descriptorSetCount = 1, sdai.pSetLayouts = &shimmerSetLayout;
		VK_CHECK(vkAllocateDescriptorSets (ctx->device, &sdai, &shimmerSet));
		{   // (the heat sources' buffer: fixed)
			VkDescriptorBufferInfo hbi{ heatBuf.buffer, 0, VK_WHOLE_SIZE };
			VkWriteDescriptorSet hw{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
			hw.dstSet = shimmerSet, hw.dstBinding = 5, hw.descriptorCount = 1;
			hw.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, hw.pBufferInfo = &hbi;
			vkUpdateDescriptorSets (ctx->device, 1, &hw, 0, nullptr);
		}
		VkPushConstantRange spcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 8 * sizeof(float) };
		VkPipelineLayoutCreateInfo splci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		splci.setLayoutCount = 1, splci.pSetLayouts = &shimmerSetLayout;
		splci.pushConstantRangeCount = 1, splci.pPushConstantRanges = &spcr;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &splci, nullptr, &shimmerLayout));
		VkShaderModule svs = ctx->CreateShaderModule (spv_post_vert, spv_post_vert_size);
		VkShaderModule sfs = ctx->CreateShaderModule (spv_shimmer_frag, spv_shimmer_frag_size);
		VkPipelineShaderStageCreateInfo sst[2] = {
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, svs, "main" },
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, sfs, "main" } };
		VkPipelineVertexInputStateCreateInfo svi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
		VkPipelineColorBlendAttachmentState scba{};
		scba.colorWriteMask = 0x7; // (rgb: the alpha channel of the scene is kept)
		VkPipelineColorBlendStateCreateInfo scb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
		scb.attachmentCount = 1, scb.pAttachments = &scba;
		VkPipelineRenderingCreateInfo srci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
		srci.colorAttachmentCount = 1, srci.pColorAttachmentFormats = &ctx->sceneFormat;
		srci.depthAttachmentFormat = ctx->depthFormat;
		VkGraphicsPipelineCreateInfo sgpi = gpi;
		sgpi.pNext = &srci;
		sgpi.pStages = sst;
		sgpi.pVertexInputState = &svi;
		sgpi.pColorBlendState = &scb;
		sgpi.layout = shimmerLayout;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &sgpi, nullptr, &shimmerPipe));
		vkDestroyShaderModule (ctx->device, svs, nullptr);
		vkDestroyShaderModule (ctx->device, sfs, nullptr);
	}
	{
		// scorch marks: boxes around them, the scene multiplied by their colour
		VkDescriptorSetLayout ml[2] = { frameLayout, setLayout };
		VkPushConstantRange mpcr{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 12 * sizeof(float) };
		VkPipelineLayoutCreateInfo mplci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		mplci.setLayoutCount = 2, mplci.pSetLayouts = ml;
		mplci.pushConstantRangeCount = 1, mplci.pPushConstantRanges = &mpcr;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &mplci, nullptr, &scorchLayout));
		VkShaderModule mvs = ctx->CreateShaderModule (spv_scorch_vert, spv_scorch_vert_size);
		VkShaderModule mfs = ctx->CreateShaderModule (spv_scorch_frag, spv_scorch_frag_size);
		VkPipelineShaderStageCreateInfo mst[2] = {
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, mvs, "main" },
			{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, mfs, "main" } };
		VkPipelineVertexInputStateCreateInfo mvi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
		VkPipelineColorBlendAttachmentState mcba{};
		mcba.colorWriteMask = 0x7;
		mcba.blendEnable = VK_TRUE;
		mcba.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO;
		mcba.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
		mcba.colorBlendOp = VK_BLEND_OP_ADD;
		mcba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
		mcba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		mcba.alphaBlendOp = VK_BLEND_OP_ADD;
		VkPipelineColorBlendStateCreateInfo mcb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
		mcb.attachmentCount = 1, mcb.pAttachments = &mcba;
		VkPipelineRenderingCreateInfo mrci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
		mrci.colorAttachmentCount = 1, mrci.pColorAttachmentFormats = &ctx->sceneFormat;
		mrci.depthAttachmentFormat = ctx->depthFormat;
		VkGraphicsPipelineCreateInfo mgpi = gpi;
		mgpi.pNext = &mrci;
		mgpi.pStages = mst;
		mgpi.pVertexInputState = &mvi;
		mgpi.pColorBlendState = &mcb;
		mgpi.layout = scorchLayout;
		VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &mgpi, nullptr, &scorchPipe));
		vkDestroyShaderModule (ctx->device, mvs, nullptr);
		vkDestroyShaderModule (ctx->device, mfs, nullptr);
	}
	return true;
}

void PlumeRenderer::CreateShimmerSource ()
{
	if (shimmerSrc.image) {
		ctx->WaitIdle ();
		ctx->DestroyImage (shimmerSrc);
	}
	VkExtent2D e = ctx->RenderExtent ();
	VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	ici.imageType = VK_IMAGE_TYPE_2D;
	ici.format = ctx->sceneFormat;
	ici.extent = { e.width, e.height, 1 };
	ici.mipLevels = 1, ici.arrayLayers = 1;
	ici.samples = VK_SAMPLE_COUNT_1_BIT;
	ici.tiling = VK_IMAGE_TILING_OPTIMAL;
	ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &shimmerSrc.image, &shimmerSrc.alloc, nullptr));
	VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	vci.image = shimmerSrc.image, vci.viewType = VK_IMAGE_VIEW_TYPE_2D, vci.format = ctx->sceneFormat;
	vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &shimmerSrc.view));
	VkImage img = shimmerSrc.image;
	ctx->ImmediateSubmit ([img](VkCommandBuffer cmd) {
		vkc::ImageBarrier (cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	});
	shimmerGen = ctx->SwapchainGeneration ();
	prepassView = VK_NULL_HANDLE; // (the sets are written again with the prepass)
}

void PlumeRenderer::AddHeat (const HeatSource &h)
{
	if (heat.size () < MAX_HEAT && h.r > 0.0 && (h.heat > 0.005 || h.columnHeat > 0.005 || h.ringA > 0.005)) heat.push_back (h);
}

void PlumeRenderer::Shimmer (float fx, float fy, const float jitter[2])
{
	if (!shimmer || !shimmerPipe || (list.empty() && heat.empty ()) || !prepassView) return;
	if (shimmerGen != ctx->SwapchainGeneration ()) return; // (the prepass sets the source up)
	{   // this frame's heat sources (shimmer.frag HeatSrc)
		((uint32_t*)heatBuf.mapped)[slot] = (uint32_t)heat.size ();
		for (size_t i = 0; i < heat.size (); i++) {
			const HeatSource &h = heat[i];
			float *v = (float*)((char*)heatBuf.mapped + 16 + HEAT_SRC * (slot * MAX_HEAT + i));
			v[0] = (float)h.pos.x, v[1] = (float)h.pos.y, v[2] = (float)h.pos.z, v[3] = (float)h.r;
			v[4] = (float)h.up.x, v[5] = (float)h.up.y, v[6] = (float)h.up.z, v[7] = (float)h.heat;
			v[8] = (float)h.column, v[9] = (float)h.columnHeat, v[10] = (float)h.ring, v[11] = (float)h.ringW;
			v[12] = (float)h.ringA, v[13] = (float)h.drift, v[14] = 0.0f, v[15] = 0.0f;
		}
	}
	// the scene so far into the source
	ctx->EndTarget ();
	VkCommandBuffer cmd = ctx->Cmd ();
	VkImage scene = ctx->SceneImage ();
	VkExtent2D e = ctx->RenderExtent ();
	vkc::ImageBarrier (cmd, scene, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_SHADER_READ_BIT,
		VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
	vkc::ImageBarrier (cmd, shimmerSrc.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
		VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
	VkImageCopy cp{};
	cp.srcSubresource = cp.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
	cp.extent = { e.width, e.height, 1 };
	vkCmdCopyImage (cmd, scene, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shimmerSrc.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
	vkc::ImageBarrier (cmd, scene, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
		VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	vkc::ImageBarrier (cmd, shimmerSrc.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	// the distorted background back into the scene
	ctx->BindScene (true);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shimmerPipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shimmerLayout, 0, 1, &shimmerSet, 0, nullptr);
	float pc[8] = { fx, fy, jitter[0], jitter[1], (float)e.width, (float)e.height, (float)slot, shimmerStrength };
	vkCmdPushConstants (cmd, shimmerLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), pc);
	vkCmdDraw (cmd, 3, 1, 0, 0);
}

void PlumeRenderer::Shutdown ()
{
	if (!ctx) return;
	vkDestroyPipeline (ctx->device, pipe, nullptr);
	vkDestroyPipeline (ctx->device, halfPipe, nullptr);
	vkDestroyPipeline (ctx->device, compPipe, nullptr);
	vkDestroyPipelineLayout (ctx->device, compLayout, nullptr);
	vkDestroyDescriptorPool (ctx->device, compPool, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, compSetLayout, nullptr);
	ctx->DestroyImage (halfColor);
	ctx->DestroyImage (halfMask);
	ctx->DestroyImage (halfDepth);
	ctx->DestroyImage (halfZ);
	vkDestroyPipelineLayout (ctx->device, layout, nullptr);
	vkDestroyDescriptorPool (ctx->device, pool, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, setLayout, nullptr);
	vkDestroySampler (ctx->device, clampSampler, nullptr);
	vkDestroySampler (ctx->device, repeatSampler, nullptr);
	ctx->DestroyBuffer (buf);
	ctx->DestroyBuffer (heatBuf);
	if (scorchPipe) vkDestroyPipeline (ctx->device, scorchPipe, nullptr);
	if (scorchLayout) vkDestroyPipelineLayout (ctx->device, scorchLayout, nullptr);
	if (shimmerPipe) vkDestroyPipeline (ctx->device, shimmerPipe, nullptr);
	if (shimmerLayout) vkDestroyPipelineLayout (ctx->device, shimmerLayout, nullptr);
	if (shimmerPool) vkDestroyDescriptorPool (ctx->device, shimmerPool, nullptr);
	if (shimmerSetLayout) vkDestroyDescriptorSetLayout (ctx->device, shimmerSetLayout, nullptr);
	if (linearClamp) vkDestroySampler (ctx->device, linearClamp, nullptr);
	ctx->DestroyImage (shimmerSrc);
	ctx = nullptr;
}

void PlumeRenderer::CreateHalf ()
{
	ctx->WaitIdle ();
	ctx->DestroyImage (halfColor);
	ctx->DestroyImage (halfMask);
	ctx->DestroyImage (halfDepth);
	ctx->DestroyImage (halfZ);
	VkExtent2D e = ctx->RenderExtent ();
	halfExtent = { (e.width + 1) / 2, (e.height + 1) / 2 };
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
	halfColor = create (HALF_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
	halfMask = create (VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
	halfZ = create (HALF_Z_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
	halfDepth = create (ctx->depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
	// (sampled by the particles' sets before the plumes are first drawn into
	// them: in the layout they are kept in between)
	ctx->ImmediateSubmit ([this](VkCommandBuffer cmd) {
		for (VkImage im : { halfColor.image, halfZ.image })
			vkc::ImageBarrier (cmd, im, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	});
	halfGen = ctx->SwapchainGeneration ();
	prepassView = VK_NULL_HANDLE; // (the sets are written again with the prepass)
}

void PlumeRenderer::SetPrepass (VkImageView prepass)
{
	if (shimmerPipe && shimmerGen != ctx->SwapchainGeneration ()) CreateShimmerSource ();
	if (halfRes && halfGen != ctx->SwapchainGeneration ()) CreateHalf ();
	if (prepass == prepassView) return;
	if (prepassView) ctx->WaitIdle (); // (the set may be in use)
	prepassView = prepass;
	VkDescriptorImageInfo ii[3] = {
		{ clampSampler, prepass, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
		{ repeatSampler, shapeView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
		{ repeatSampler, detailView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
	VkDescriptorBufferInfo bi{ buf.buffer, 0, BufferSize () };
	VkWriteDescriptorSet wr[4]{};
	const uint32_t binding[3] = { 0, 2, 3 };
	for (uint32_t i = 0; i < 4; i++) {
		wr[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		wr[i].dstSet = set, wr[i].descriptorCount = 1;
		if (i < 3) {
			wr[i].dstBinding = binding[i];
			wr[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			wr[i].pImageInfo = &ii[i];
		} else {
			wr[i].dstBinding = 1;
			wr[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			wr[i].pBufferInfo = &bi;
		}
	}
	vkUpdateDescriptorSets (ctx->device, 4, wr, 0, nullptr);
	if (halfColor.view) {
		VkDescriptorImageInfo ci[3] = {
			{ clampSampler, halfColor.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
			{ clampSampler, halfMask.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
			{ clampSampler, prepass, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
		VkWriteDescriptorSet cw[3]{};
		for (uint32_t i = 0; i < 3; i++) {
			cw[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			cw[i].dstSet = compSet, cw[i].dstBinding = i, cw[i].descriptorCount = 1;
			cw[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			cw[i].pImageInfo = &ci[i];
		}
		vkUpdateDescriptorSets (ctx->device, 3, cw, 0, nullptr);
	}
	if (shimmerSet) {
		VkDescriptorImageInfo si[4] = {
			{ linearClamp, shimmerSrc.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
			{ repeatSampler, shapeView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
			{ repeatSampler, detailView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
			{ clampSampler, prepass, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
		const uint32_t sbind[4] = { 0, 2, 3, 4 };
		VkWriteDescriptorSet sw[5]{};
		for (uint32_t i = 0; i < 5; i++) {
			sw[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			sw[i].dstSet = shimmerSet, sw[i].descriptorCount = 1;
			if (i < 4) sw[i].dstBinding = sbind[i], sw[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sw[i].pImageInfo = &si[i];
			else sw[i].dstBinding = 1, sw[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, sw[i].pBufferInfo = &bi;
		}
		vkUpdateDescriptorSets (ctx->device, 5, sw, 0, nullptr);
	}
}

void PlumeRenderer::BeginFrame (double t)
{
	slot = ctx->FrameIndex ();
	simt = t;
	list.clear (), throats.clear ();
	frameNo++;
	for (auto it = clips.begin (); it != clips.end ();) it = it->second.frame + 2 < frameNo ? clips.erase (it) : std::next (it);
	heat.clear ();
	((uint32_t*)buf.mapped)[slot] = 0;
	solidAngle = 0.0;
	flameRadiance = 0.0;
}

int PlumeRenderer::Add (const PlumeDraw &p, uint32_t owner, PlumeInfo *info)
{
	if (p.level <= 0.0 || p.exitRadius <= 0.0 || list.size() >= MAX_PLUMES) return -1;
	const PlumeClass &c = PlumeConfig::Class (p.type);
	double re = p.exitRadius;
	bool ion = p.type == PlumeType::Ion;

	// expansion: the exit pressure over the ambient pressure
	double k = std::min (c.exitPressure / std::max (p.ambientPressure, 1e-3), 1e5);
	double vac = ion ? 1.0 : Clamp01 ((log10 (k) - 0.5) / 3.0);
	double air = Clamp01 (p.ambientPressure / 101325.0);
	double rj = ion ? 1.0 : std::clamp (pow (k, 0.25), 0.7, 3.0);
	bool attitude = p.type == PlumeType::RCS || p.type == PlumeType::ColdGas;
	double spread = ion ? 0.12 : 0.05 + (attitude ? 0.36 : 0.5) * vac;
	double mixSpread = 0.08 * (1.0 - vac);
	double len = p.length / re * (0.45 + 0.55 * p.level) * (1.0 - 0.3 * vac);
	if (attitude) len *= 1.4; // (the cone stays visible for many nozzle lengths)
	// a jet that has lost most of its thrust to the ambient pressure (deep
	// over-expansion: the DG's engines deliver none at Venus' 92 bar)
	// collapses into a short flame at the nozzle. Down to half its vacuum
	// thrust it keeps its length: the shape's pressure dependence is the
	// expansion ratio's, above (E3)
	const double COLLAPSE_KNEE = 0.5, COLLAPSE_MIN = 0.25;
	double delivered = std::clamp (p.delivered, 0.0, 2.0);
	len *= COLLAPSE_MIN + (1.0 - COLLAPSE_MIN) * sqrt (std::min (1.0, delivered / COLLAPSE_KNEE));
	double cell = 2.6 * rj;
	double lk = (log (k) - log (0.6)) / 1.3;
	// (none where the class draws none: a solid motor's exhaust, a third
	// of it glowing alumina by mass, is opaque - photographs of the
	// Shuttle's SRBs show a smooth flame from the nozzle, no Mach discs, and
	// no cells' bulges in its envelope either)
	double diamonds = c.diamondBrightness > 0.0f ? exp (-lk * lk) * (1.0 - vac) : 0.0;
	double bright = p.level * p.brightness * p.flicker * (1.0 + (c.vacuumBrightness - 1.0) * vac);

	// plume frame (view space), turning with the vessel (p.ref): its noise,
	// streaks and heat shimmer, and where a surface cuts the jet (kept from
	// frame to frame below, clips), are in it - built from the view's axes
	// they rolled with the camera about the jet, popped where it crossed
	// 0.9 of the view's y, and a cached cut turned with the view
	VECTOR3 ez = unit (p.dir);
	VECTOR3 ex = length (p.ref) > 0.5 ? crossp (ez, p.ref) : crossp (ez, fabs (ez.y) < 0.9 ? _V(0, 1, 0) : _V(1, 0, 0));
	ex = unit (ex);
	VECTOR3 ey = crossp (ez, ex);

	// the airflow: the jet's momentum flux (thrust over the exit area)
	// against the dynamic pressure of the air across it (bending) and
	// against it (a shorter, wider plume)
	// (the delivered thrust; a jet delivering (almost) none still carries
	// its mass flow's momentum: at least 5% of the vacuum thrust's, so that
	// a crosswind bends the stub, not the unknown-thrust fallback)
	double qJet = p.thrust > 0.0 ? p.thrust * std::max (delivered, 0.05) * p.level / (PI * re * re) : 10.8 * c.exitPressure;
	double windAlong = dotp (p.wind, ez);
	VECTOR3 cross = p.wind - ez * windAlong;
	double qCross = 0.5 * p.airDensity * dotp (cross, cross);
	double bendScale = 0.0, bx = 0.0, by = 0.0, stiff = 0.0;
	if (qCross > 1e-3 * qJet && qJet > 0.0) {
		bendScale = 2.0 * sqrt (qJet / qCross); // r d (exit radii)
		stiff = std::min (0.4 * bendScale, 6.0); // the hot core near the exit resists
		VECTOR3 cu = unit (cross);
		bx = dotp (cu, ex), by = dotp (cu, ey);
	}
	if (windAlong < 0.0 && qJet > 0.0) {
		double qHead = 0.5 * p.airDensity * windAlong * windAlong;
		len /= 1.0 + 4.0 * qHead / qJet;
		spread += 0.3 * qHead / (qHead + qJet);
	}

	// bounds of the visible volume (exit radii)
	double boxZ = 1.6 * len;
	double boxR = 1.8 * (std::max (rj, 1.0) + boxZ * spread + std::max (0.0, boxZ - 0.5 * len) * mixSpread) + 0.5;
	// (PlumeBend in plume.glsl; beyond bendLimit the bent jet has mixed out)
	auto bendAt = [&](double z) {
		if (bendScale <= 0.0) return 0.0;
		const double SC = 1.46;
		double zs = std::max (z - stiff, 0.0), s = zs / (1.6 * bendScale);
		return s < SC ? bendScale * s * s * s : bendScale * SC * SC * SC + 4.0 * (zs - 1.6 * bendScale * SC);
	};
	double bendLimit = 2.2 * (0.75 * bendScale + 2.5);
	if (bendScale > 0.0) {
		// the jet ends where it has mixed out
		double lo = 0.0, hi = boxZ;
		if (bendAt (hi) > bendLimit) {
			for (int k = 0; k < 30; k++) {
				double m = 0.5 * (lo + hi);
				(bendAt (m) > bendLimit ? hi : lo) = m;
			}
			boxZ = hi;
		}
	}
	double bendMax = std::min (bendAt (boxZ), bendLimit);
	double bmin[3] = { -boxR + std::min (0.0, bx * bendMax), -boxR + std::min (0.0, by * bendMax), -0.2 };
	double bmax[3] = { boxR + std::max (0.0, bx * bendMax), boxR + std::max (0.0, by * bendMax), boxZ };

	// a surface in the way: along the (bent) jet axis and along its edge
	// (six lines at three quarters of the jet radius), in segments; the
	// fraction of the lines blocked (the axis counting double) is how much
	// of the jet the surface takes
	auto radiusAt = [&](double z) { // jet radius (exit radii)
		double bz = bendAt (z), sArc = sqrt (z * z + bz * bz);
		return 1.0 + (rj - 1.0) * (1.0 - exp (-0.8 * sArc)) + sArc * spread + std::max (0.0, sArc - 0.5 * len) * mixSpread + 0.3 * bz;
	};
	auto toView = [&](const VECTOR3 &q) { return p.pos + (ex * q.x + ey * q.y + ez * q.z) * re; };
	bool hit = false;
	double coverage = 0.0;
	VECTOR3 hitP{}, hitN{};
	if (rayCast) {
		const int SEG = 8, EDGE = 6;
		const double z0 = 0.3; // (clear of the nozzle)
		// (as far as the hot gas goes on, unseen, past the drawn flame: three
		// lengths - a hovering ship's jets splash on the ground metres below
		// the flame's end - or where a bent jet has mixed out, as boxZ. Not
		// boxZ for any bent jet: a climbing ship's slight crossflow cut the
		// splash off in a frame)
		double zHit = std::max (boxZ, 3.0 * len);
		if (bendScale > 0.0 && bendAt (zHit) > bendLimit) {
			double lo = 0.0, hi = zHit;
			for (int k = 0; k < 30; k++) {
				double m = 0.5 * (lo + hi);
				(bendAt (m) > bendLimit ? hi : lo) = m;
			}
			zHit = std::max (boxZ, hi);
		}
		double wSum = 0.0;
		VECTOR3 pSum{}, nSum{};
		for (int k = 0; k <= EDGE; k++) {
			double ang = 2.0 * PI * (k - 1) / EDGE, w = k ? 1.0 : 2.0;
			double ox = k ? cos (ang) : 0.0, oy = k ? sin (ang) : 0.0;
			auto pathPoint = [&](double z) {
				double b = bendAt (z), r = 0.75 * radiusAt (z);
				return _V(bx * b + ox * r, by * b + oy * r, z);
			};
			for (int i = 0; i < SEG; i++) {
				VECTOR3 a = pathPoint (z0 + (zHit - z0) * i / SEG), b = pathPoint (z0 + (zHit - z0) * (i + 1) / SEG);
				VECTOR3 va = toView (a), vb = toView (b);
				double segLen = length (vb - va), t;
				VECTOR3 n;
				if (segLen > 0.0 && rayCast (owner, va, (vb - va) / segLen, segLen, t, n, nullptr)) {
					VECTOR3 q = va + (vb - va) * (t / segLen) - p.pos;
					VECTOR3 hn = _V(dotp (n, ex), dotp (n, ey), dotp (n, ez));
					if (dotp (hn, b - a) > 0.0) hn = -hn; // (facing the jet)
					pSum += _V(dotp (q, ex), dotp (q, ey), dotp (q, ez)) / re * w;
					nSum += hn * w;
					wSum += w;
					break;
				}
			}
		}
		if (wSum > 0.0) {
			hit = true;
			coverage = wSum / (EDGE + 2.0);
			hitP = pSum / wSum;
			hitN = length (nSum) > 1e-6 ? unit (nSum) : _V(0, 0, -1);
			// (where the surface cuts the jet - the rays' mean hit, and their
			// normal - moves at most twice as far as the nozzle did since the
			// last frame: a flat surface followed, a step in it - one of the
			// rays meeting the deck, then the flame trench below - spread over
			// as far again as the step, at any rate of climb. Taken as it was,
			// the flame's end and its glow on the pad jumped some 5 m in a
			// frame, the cloud they light flickering)
			if (p.gposSet) {
				uint64_t key = ((uint64_t)owner << 32) ^ p.seed;
				auto it = clips.find (key);
				if (it != clips.end () && it->second.frame + 1 == frameNo) {
					double lim = 2.0 * length (p.gpos - it->second.gpos) / re;
					VECTOR3 dh = hitP - it->second.p;
					double dl = length (dh);
					if (dl > lim) hitP = it->second.p + dh * (lim / dl);
					VECTOR3 dn = hitN - it->second.n;
					double nl = length (dn), nlim = lim / std::max (length (it->second.p), 1.0); // (turned as far as the point moves, seen from the nozzle)
					if (nl > nlim) hitN = unit (it->second.n + dn * (nlim / nl));
				}
				clips[key] = { hitP, hitN, p.gpos, frameNo };
			}
		}
	}
	double hitHeat = 0.0, hitR = 0.0, reach = 0.0;
	if (hit) {
		double z = std::max (hitP.z, 0.0), bz = bendAt (z);
		double sArc = sqrt (z * z + bz * bz), xi = sArc / len;
		hitR = radiusAt (z);
		double mixed = bendScale > 0.0 ? exp (-pow (bz / (0.75 * bendScale + 2.5), 2.0)) : 1.0;
		// (the gas where it lands: cooling more slowly than the flame's light
		// along the jet, exp (-3 xi^2) - by its end, at a hover's few metres,
		// the splash was gone; the Delta-glider's now fades out by some 12 m)
		double fz = std::clamp ((xi - 2.4) / 0.6, 0.0, 1.0);
		hitHeat = exp (-0.6 * xi * xi) * (1.0 - fz * fz * (3.0 - 2.0 * fz)) * mixed;
		// the spreading gas reaches further with more of the jet's hot part
		// left (by the whole drawn length, the SRBs' 120 m flame at ignition
		// spread a glowing layer 75 m around the pad, cut off by the box);
		// the flame splashing out from under a hovering ship some twenty
		// exit radii (2.5 jet radii and 0.4 of the hot part left: 3 m under
		// the Delta-glider, hidden in its dust)
		reach = 3.5 * hitR + 0.6 * std::max (0.0, 1.6 * std::min (len, HOT_LENGTH) - sArc);
		double ext = 1.3 * reach + hitR;
		for (int k = 0; k < 3; k++) {
			double c = (&hitP.x)[k];
			bmin[k] = std::min (bmin[k], c - ext), bmax[k] = std::max (bmax[k], c + ext);
		}
		bmax[2] = std::min (bmax[2], hitP.z + ext);
		hit = hitHeat > 0.0;
	}

	Params pc{};
	const VECTOR3 *e[3] = { &ex, &ey, &ez };
	for (int i = 0; i < 3; i++) {
		pc.toLocal[0 + i] = (float)e[i]->x;
		pc.toLocal[4 + i] = (float)e[i]->y;
		pc.toLocal[8 + i] = (float)e[i]->z;
		pc.toLocal[12 + i] = (float)-dotp (*e[i], p.pos);
	}
	pc.toLocal[15] = 1.0f;
	float sh[4] = { (float)re, (float)len, (float)rj, (float)spread };
	memcpy (pc.shape, sh, sizeof(sh));
	pc.shape2[0] = (float)cell, pc.shape2[1] = (float)diamonds;
	pc.shape2[2] = attitude ? 1.0f : 0.0f;
	pc.shape2[3] = c.cellDecay > 0.0f ? c.cellDecay : 2.5f;
	double cs = CameraScale (c); // (the camera: at its real radiance)
	// (an attitude jet at night: held at its brightness by day, all of it alike, as
	// the reentry's gas is (gashue.glsl). The camera open for the night, even the last
	// hundredth of its light was white: a solid trumpet with a rim, cut off flat, and
	// its light bleached the ship from nose to tail)
	if (attitude) {
		const double MOST = 0.8, v = 1.1 * std::max ({ c.core[0], c.core[1], c.core[2] }) * c.coreBrightness * cs * exposure;
		if (v > MOST) cs *= MOST * (1.0 + 0.03 * log (v / MOST)) / v;
	}
	for (int i = 0; i < 3; i++) {
		pc.core[i] = (float)(c.core[i] * c.coreBrightness * bright * cs);
		pc.diamond[i] = (float)(c.diamond[i] * c.diamondBrightness * bright * cs);
		pc.outer[i] = (float)(c.outer[i] * c.outerBrightness * bright * pow (air, 0.7) * cs);
		pc.boxMin[i] = (float)bmin[i];
		pc.boxMax[i] = (float)bmax[i];
	}
	pc.core[3] = (float)vac;
	pc.diamond[3] = (float)mixSpread;
	pc.misc[0] = (float)fmod (simt, 1000.0);
	// the turbulence's drift: the class's rate [exit radii/s], for a small
	// nozzle at least VIS_FLOW m/s (the Delta-glider's 0.5 m nozzles drifted
	// at 30 m/s, its hover engines' at 15: smoke, not a jet), at most
	// FLOW_MAX radii/s (an eighth of the shape noise's period a frame at 30
	// fps; the finer noise beyond its period, a shimmer). The ion glow and
	// cold gas keep their own.
	const double VIS_FLOW = 300.0, FLOW_MAX = 240.0;
	double flow = c.flow;
	if (c.flow >= 30.0) flow = std::max (flow, std::min (VIS_FLOW / re, FLOW_MAX));
	pc.misc[1] = (float)flow;
	// the shutter blur (plume.glsl): how far the gas moves in an exposure
	// [exit radii] (an exhaust speed of 0.2 to 50 km/s: the faster ones,
	// helpers' with a huge Isp, are a flat glow anyway); ORBITER_VK_PLUME_BLUR=0: none
	// (testing: ORBITER_VK_PLUME_ISP [m/s] stands for every engine's Isp, as
	// ORBITER_VK_PLUME_TYPE for its class)
	const double SHUTTER = 1.0 / 60.0;
	static const bool blur = !getenv ("ORBITER_VK_PLUME_BLUR") || atoi (getenv ("ORBITER_VK_PLUME_BLUR"));
	static const double ispTest = getenv ("ORBITER_VK_PLUME_ISP") ? atof (getenv ("ORBITER_VK_PLUME_ISP")) : 0.0;
	const double isp = ispTest > 0.0 ? ispTest : p.exhaustSpeed;
	pc.misc2[3] = blur && c.flow >= 30.0 ? (float)(std::clamp (isp, 0.0, 5e4) * SHUTTER / re) : 0.0f;
	// streakiness (plume.glsl's darker streaks): the lower the Isp, the more
	// streaks at once and the finer - kerosene's and solid motors' plumes in
	// photographs are combed with them (a fuel-rich, sooty film off the
	// nozzle wall and the injector's outer ring), a hydrogen engine's are
	// clear; from none at 4400 m/s (and an unknown Isp) to all at 2900.
	// A solid motor's at most STREAK_SOLID: its plume is mostly a uniform
	// glare, the aluminium oxide's, its streaks fainter than a kerosene
	// engine's
	const double STREAK_SOLID = 0.7;
	const double sk = isp > 0.0 ? std::clamp ((4400.0 - isp) / 1500.0, 0.0, 1.0) : 0.0;
	pc.outer[3] = (float)(sk * sk * (3.0 - 2.0 * sk) * (p.type == PlumeType::Solid ? STREAK_SOLID : 1.0));
	pc.misc[2] = (float)(c.smoke * air);
	// (attitude jets: the unburnt propellant and condensed gas in the cone,
	// white in sunlight: seen in front of the lit Earth too, where the glow
	// alone was lost)
	if (attitude) pc.misc[2] = (float)(0.3 * p.level);
	pc.misc[3] = c.turbulence;
	pc.misc2[0] = p.tint ? 0.35f : 0.0f;
	pc.misc2[1] = (float)(p.seed % 1024);
	pc.misc2[2] = p.sunlight;
	pc.bend[0] = (float)bx, pc.bend[1] = (float)by, pc.bend[2] = (float)bendScale, pc.bend[3] = (float)stiff;
	{
		// (the hot, transparent jets: a solid motor's glowing alumina does not
		// cool with the gas, and the faint ones are faint as they are)
		double real = RealRadiance (c);
		pc.hit2[2] = p.type == PlumeType::Solid || real <= 1.0 ? 0.0f : (float)(vac * Clamp01 (log10 (real) / 1.4));
	}
	if (hit) {
		pc.hit[0] = (float)hitP.x, pc.hit[1] = (float)hitP.y, pc.hit[2] = (float)hitP.z, pc.hit[3] = (float)hitHeat;
		pc.hitN[0] = (float)hitN.x, pc.hitN[1] = (float)hitN.y, pc.hitN[2] = (float)hitN.z, pc.hitN[3] = (float)hitR;
		pc.hit2[0] = (float)reach;
		pc.hit2[1] = (float)coverage;
	}

	if (info) {
		// the end of the flame (where the core has cooled), and the surface
		double zEnd = std::min (len, boxZ);
		if (hit && coverage > 0.5) zEnd = std::min (zEnd, std::max (hitP.z, 0.3)); // (the jet ends at the surface)
		auto viewOf = [&](double z) {
			double b = bendAt (z);
			return p.pos + (ex * (bx * b) + ey * (by * b) + ez * z) * re;
		};
		info->end = viewOf (zEnd);
		info->endFree = viewOf (std::min (len, boxZ));
		// light: an extended source along the flame (three points: the hull
		// beside the nozzles sees the flame below it from the side); the mean
		// emission of the core (half of its peak, cooling along the flame),
		// the afterburning and the shock diamonds. (Meeting a surface: the
		// last point by the bright spot there)
		// (over its hot part, HOT_LENGTH - lit by all of a long flame, the
		// orbiter's side turned peach in sunlight)
		const double zLit = std::min (zEnd, HOT_LENGTH);
		const double zf[3] = { 0.2, 0.5, 0.9 };
		for (int k = 0; k < 3; k++) {
			info->lightPos[k] = viewOf (zf[k] * zLit);
			info->lightRadius[k] = radiusAt (zf[k] * zLit) * re;
		}
		// (the flame splashing on a surface: the last point moved there, by
		// how hot the gas is where it lands - lighting the dust it raises;
		// gone smoothly as the ship climbs. Whether the surface is within
		// the flame or below its end: moved only below it, the point jumped
		// a metre down, its radius doubled, as the end passed the ground -
		// the dust brightening in a step)
		if (hit) {
			double w = std::clamp (3.0 * hitHeat, 0.0, 1.0);
			VECTOR3 spot = p.pos + (ex * hitP.x + ey * hitP.y + ez * hitP.z) * re
				+ (ex * hitN.x + ey * hitN.y + ez * hitN.z) * (0.5 * hitR * re);
			info->lightPos[2] = info->lightPos[2] * (1.0 - w) + spot * w;
			info->lightRadius[2] = info->lightRadius[2] * (1.0 - w) + 2.0 * hitR * re * w;
		}
		double zl = 0.3 * zLit;
		// (radiance through the jet: about 1.1 times the emission per exit
		// radius; as a light, scaled to the class's radiance: the drawn one's
		// at full thrust in sea-level air to it)
		// (the camera: drawn at its real radiance, its light as drawn)
		float ls = 1.0f;
		if (c.lightRadiance > 0.0f && cs == 1.0) {
			float nominal = 0.0f;
			for (int k = 0; k < 3; k++)
				nominal = std::max (nominal, 1.1f * (0.5f * c.core[k] * c.coreBrightness + 0.35f * c.outer[k] * c.outerBrightness));
			if (nominal > 0.0f) ls = c.lightRadiance / nominal;
		}
		for (int k = 0; k < 3; k++)
			info->lightCol[k] = 1.1f * ls * (0.5f * pc.core[k] + 0.35f * pc.outer[k] + (float)(0.05 * diamonds) * pc.diamond[k]);
		// (in the class's light colour: the same luminance)
		if (c.lightTint[0] + c.lightTint[1] + c.lightTint[2] > 0.0f) {
			auto lum = [](const float *v) { return 0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2]; };
			float l = lum (info->lightCol), t = lum (c.lightTint);
			for (int k = 0; k < 3; k++) info->lightCol[k] = l * c.lightTint[k] / std::max (t, 1e-4f);
		}
		info->lightArea = 2.0 * radiusAt (zl) * re * zLit * re * (attitude ? 0.3 : 1.0); // (an attitude jet's light: its bright foot's)
		// (and the splash on a surface: the gas spread over it glows too, a
		// disc seen edge-on (its reach by the jet's width there), by its heat -
		// a hovering ship's flame cut short by the pad lit a quarter as much)
		if (hit) info->lightArea += hitHeat * coverage * 2.0 * hitR * re * reach * re;
		for (int k = 0; k < 3; k++)
			info->radiance[k] = 1.1f * (0.5f * pc.core[k] + 0.35f * pc.outer[k] + (float)(0.05 * diamonds) * pc.diamond[k]);
		info->endDir = unit (viewOf (zEnd + 0.5) - viewOf (zEnd - 0.5));
		info->endRadius = radiusAt (zEnd) * re;
		info->length = zEnd * re;
		info->hit = hit;
		info->coverage = coverage;
		info->heat = hitHeat;
		if (hit) {
			info->hitPos = p.pos + (ex * hitP.x + ey * hitP.y + ez * hitP.z) * re;
			info->hitN = ex * hitN.x + ey * hitN.y + ez * hitN.z;
		}
	}
	// the flame's solid angle (the exposure's metering leaves the flames out
	// at night): its bright part, a cylinder of the jet's mean radius as long
	// as the core, seen from the camera (not occluded)
	{
		double zL = std::min (len, boxZ), R = radiusAt (0.5 * zL) * re, Lm = zL * re;
		VECTOR3 mid = p.pos + ez * (0.5 * Lm);
		double d = length (mid);
		if (d > 1e-3) {
			double c = fabs (dotp (ez, mid / d)), s = sqrt (std::max (0.0, 1.0 - c * c));
			double om = std::min ((2.0 * R * Lm * s + PI * R * R * c) / (d * d), 2.0 * PI);
			solidAngle += om;
			if (info) info->solid = om;
			// (its core's and afterburning's drawn radiance, as the light's)
			if (om > 1e-5) {
				double L = 1.1 * (0.2126 * (0.5 * pc.core[0] + 0.35 * pc.outer[0]) + 0.7152 * (0.5 * pc.core[1] + 0.35 * pc.outer[1])
					+ 0.0722 * (0.5 * pc.core[2] + 0.35 * pc.outer[2]));
				flameRadiance = std::max (flameRadiance, L);
			}
		}
	}
	uint32_t index = slot * MAX_PLUMES + (uint32_t)list.size();
	memcpy ((char*)buf.mapped + 16 + index * sizeof(Params), &pc, sizeof(pc));
	((uint32_t*)buf.mapped)[slot] = (uint32_t)list.size() + 1;

	// bounding box (view space)
	Entry en{ owner, index, p.tint, length (p.pos), {} };
	en.pos = p.pos, en.dir = ez, en.re = re, en.cockpit = p.cockpit, en.jet = attitude;
	static const int faces[6][4] = { { 0, 1, 3, 2 }, { 4, 6, 7, 5 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 5, 7, 3 } };
	VECTOR3 corner[8];
	for (int i = 0; i < 8; i++) {
		double x = bmin[0] + (bmax[0] - bmin[0]) * (i & 1), y = bmin[1] + (bmax[1] - bmin[1]) * ((i >> 1) & 1);
		double z = (i & 4) ? bmax[2] : bmin[2];
		corner[i] = p.pos + (ex * x + ey * y + ez * z) * re;
	}
	if (Faint (p.type) && p.brightness > 0.0f && p.flicker > 0.0f && p.level > 0.0f)
		for (int k = 0; k < 3; k++) en.faint = std::max (en.faint, (float)(1.1 * (0.5 * pc.core[k] + 0.35 * pc.outer[k]) / (p.level * p.flicker)));
	int n = 0;
	for (auto &f : faces) {
		int idx[6] = { f[0], f[1], f[2], f[0], f[2], f[3] };
		for (int i : idx)
			en.box[n++] = (float)corner[i].x, en.box[n++] = (float)corner[i].y, en.box[n++] = (float)corner[i].z;
	}
	list.push_back (en);
	return (int)index;
}

void PlumeRenderer::Render (VkDescriptorSet frameSet, VkDescriptorSet atmSet, VkTexture *white)
{
	halfDrawn = layerReady = anyLifted = false;
	if (!halfRes || !halfColor.image || !prepassView || list.empty()) return;
	// (cleared to no light, full transmittance; no reactive mask; nowhere)
	vkc::Target t[3] = { { halfColor.image, halfColor.view, HALF_FORMAT, halfExtent },
		{ halfMask.image, halfMask.view, VK_FORMAT_R8_UNORM, halfExtent },
		{ halfZ.image, halfZ.view, HALF_Z_FORMAT, halfExtent } };
	vkc::Target d{ halfDepth.image, halfDepth.view, ctx->depthFormat, halfExtent };
	const float clear[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	ctx->BindTargetsWithDepth (t, 3, d, clear);
	DrawList (frameSet, atmSet, white, halfPipe, 2);
	ctx->EndTarget ();
	halfDrawn = layerReady = true;
}

void PlumeRenderer::Draw (VkDescriptorSet frameSet, VkDescriptorSet atmSet, VkTexture *white)
{
	if (halfDrawn) {
		VkCommandBuffer cmd = ctx->Cmd();
		vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compPipe);
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compLayout, 0, 1, &compSet, 0, nullptr);
		vkCmdDraw (cmd, 3, 1, 0, 0);
		halfDrawn = false;
		return;
	}
	DrawList (frameSet, atmSet, white, pipe, 1);
}

void PlumeRenderer::DrawList (VkDescriptorSet frameSet, VkDescriptorSet atmSet, VkTexture *white, VkPipeline p, uint32_t scale)
{
	if (!prepassView || list.empty()) return;
	VkCommandBuffer cmd = ctx->Cmd();
	std::vector<const Entry*> order;
	for (const Entry &en : list) order.push_back (&en);
	std::sort (order.begin(), order.end(), [](const Entry *a, const Entry *b) { return a->dist > b->dist; });
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
	VkDescriptorSet s[2] = { frameSet, set };
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, s, 0, nullptr);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 3, 1, &atmSet, 0, nullptr);
	for (const Entry *en : order) {
		VkTexture *tex = en->tint ? en->tint : white;
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 2, 1, &tex->set, 0, nullptr);
		vkc::Context::Transient vb = ctx->AllocTransient (sizeof(en->box));
		memcpy (vb.ptr, en->box, sizeof(en->box));
		vkCmdBindVertexBuffers (cmd, 0, 1, &vb.buffer, &vb.offset);
		struct { uint32_t index, scale; float exposure, lift, most, veil, colour, throatZ, throatR; } pc{ en->index, scale, exposure, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f };
		static const DayLook look = DayLook::Get ();
		if (en->cockpit) pc.lift = 0.0f, pc.most = en->jet ? 0.008f : 0.12f;   // (at night the camera is open far: a jet by the windscreen filled it with white;
			// the attitude jets, which fire all the way down, hardly more than a shimmer: two pale columns in the windscreen)
		else if (dayShow > 0.0f && en->faint > 0.0f && look.flame > 0.0f) {
			// (as bright on the screen as asked for, whatever the exposure; nothing where it is that already)
			const float lift = std::pow (std::max (look.flame / std::max (en->faint * exposure, 1e-12f), 1.0f), dayShow);
			if (lift > 1.0f) {
				pc.lift = lift, pc.most = look.most, pc.veil = look.veil, pc.colour = look.colour, anyLifted = true;
				// (its own engine's throat: up its axis, a few exit radii from the exit)
				for (const Throat &t : throats) {
					const VECTOR3 v = (t.c - en->pos) / en->re;
					const double z = dotp (v, en->dir);
					if (z < 0.0 && z > -5.0 && length (v - en->dir * z) < 0.3) pc.throatZ = (float)z, pc.throatR = (float)(t.r / en->re);
				}
			}
		}
		vkCmdPushConstants (cmd, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
		vkCmdDraw (cmd, 36, 1, 0, 0);
	}
}

void PlumeRenderer::Scorch (OBJHANDLE body, const VECTOR3 &gpos, const VECTOR3 &gnormal, double radius, double amount)
{
	if (!body || amount <= 0.0) return;
	VECTOR3 lp, bp;
	MATRIX3 R;
	oapiGetGlobalPos (body, &bp);
	oapiGetRotationMatrix (body, &R);
	lp = tmul (R, gpos - bp);
	VECTOR3 ln = tmul (R, gnormal);
	for (Mark &m : marks)
		if (m.body == body && length (m.pos - lp) < 0.5 * std::max (m.radius, radius)) {
			// (the mark moves towards the newer spot, grows and darkens)
			double w = amount / (m.dark + amount + 1e-6);
			m.pos = m.pos + (lp - m.pos) * w;
			m.radius = std::max (m.radius, radius);
			m.dark = std::min (1.0, m.dark + amount);
			return;
		}
	if (marks.size() >= 128) marks.erase (marks.begin()); // (the oldest)
	static uint32_t seed = 1;
	marks.push_back ({ body, lp, unit (ln), radius, std::min (1.0, amount), seed++ });
}

void PlumeRenderer::DrawScorch (const VECTOR3 &camPos, const MATRIX3 &camRot, VkDescriptorSet frameSet)
{
	if (marks.empty() || !prepassView || !scorchPipe) return;
	VkCommandBuffer cmd = ctx->Cmd ();
	bool bound = false;
	OBJHANDLE lastBody = nullptr;
	VECTOR3 bp{};
	MATRIX3 R{};
	for (const Mark &m : marks) {
		if (m.dark < 0.02) continue;
		if (m.body != lastBody) {
			oapiGetGlobalPos (m.body, &bp);
			oapiGetRotationMatrix (m.body, &R);
			lastBody = m.body;
		}
		VECTOR3 g = bp + mul (R, m.pos);
		if (length (g - camPos) > 20e3 + m.radius) continue;
		VECTOR3 c = tmul (camRot, g - camPos), n = tmul (camRot, mul (R, m.normal));
		if (!bound) {
			vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scorchPipe);
			VkDescriptorSet s2[2] = { frameSet, set };
			vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scorchLayout, 0, 2, s2, 0, nullptr);
			bound = true;
		}
		float pc[12] = { (float)c.x, (float)c.y, (float)c.z, (float)m.radius,
			(float)n.x, (float)n.y, (float)n.z, (float)m.dark, (float)(m.seed % 97) * 0.173f, 0, 0, 0 };
		vkCmdPushConstants (cmd, scorchLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), pc);
		vkCmdDraw (cmd, 36, 1, 0, 0);
	}
}
