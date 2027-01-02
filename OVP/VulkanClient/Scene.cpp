// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Scene.h"
#include "Fracture.h"
#include <future>
#include "CityKit.h"
#include "GfxSettings.h"
#include "AO.h"
#include "light_tiles.comp.h"
#include "SSR.h"
#include "RayTracing.h"
#include "RTLighting.h"
#include "RoomLight.h"
#include "TAA.h"
#include "Fsr.h"
#include "Clouds.h"
#include "GroundTracks.h"
#include "WaterFx.h"
#include "CrashFire.h"
#include "Fireball.h"
#include "EnvProbe.h"
#include "ViewCamera.h"
#include "VObjects.h"
#include "PlanetSurface.h"
#include <chrono>
#include <random>
#include <set>
#include <unordered_map>
#include <cstdint>
#include "VObjects.h"
#include "VkMesh.h"
#include "VkTexture.h"
#include "VulkanClient.h"
#include "StarSphere.h"
#include "StarField.h"
#include "StarCatalogue.h"
#include "GalaxySky.h"
#include "BlackHoleLens.h"
#include "../../Src/Orbiter/Kerr.h"
#include "Particles.h"
#include "ParticleStream.h"
#include "Plasma.h"
#include "ShockWaves.h"
#include "WarpField.h"
#include "../../Src/Orbiter/WarpLens.h"
#include "PlanetSurface.h"
#include "Atmosphere.h"
#include "Shadows.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

#include "mesh.vert.h"
#include "mesh.frag.h"
#include "ring.vert.h"
#include "ring.frag.h"
#include "star.frag.h"
#include "starglow.vert.h"
#include "starglow.frag.h"
#include "ringshadow.frag.h"
#include "displaymask.frag.h"
#include "prepass.vert.h"
#include "prepass_inst.vert.h"
#include "mesh_inst.vert.h"
#include "impostor_inst.vert.h"
#include "prepass_impostor_inst.vert.h"
#include "building.vert.h"
#include "building.frag.h"
#include "prepass_building.vert.h"
#include "cityfar.vert.h"
#include "cityfar.frag.h"
#include "prepass_cityfar.vert.h"
#include "prepass_cityfar.frag.h"
#include "lamp.vert.h"
#include "lamp.frag.h"
#include "prepass.frag.h"
#include "particle.vert.h"
#include "particle.frag.h"

namespace {

	// Must match the Frame uniform block in frame.glsl
	constexpr int SWELL_MAX = 192; // (frame.glsl)
	struct FrameUniforms {
		float proj[16];
		float sunDir[4];
		float sunColor[4];
		float ambient[4];
		float shadowMat[3][16];   // view space -> shadow map, per cascade
		float shadowParams[3][4]; // enabled, normal offset, depth bias, texel size
		float jitter[4];       // projection jitter (NDC), render size
		float aoParams[4];     // 1/width, 1/height of the occlusion image, fraction applied to direct light, w: 1 = no occlusion
		float viewToGlobal[16];// view space -> global frame (rotation), for the environment probe
		float probe[4];        // x: environment probe valid, y: highest mip level, z: screen-space reflections valid, w: their debug view
		float rt[4];           // x: ray traced lighting valid, y: shadowed local lights
		float planetDir[4];    // direction to the planet nearby (view), w: sine of its angular radius
		float planetLight[4];  // its irradiance at normal incidence, w: present
		float lightCount[4];
		float city[4][4];      // the cities' road map (CityField): centre (view), w: present; axes x, y (view); 1/size of its levels, w: the camera's altitude above the ground [m]
		float relBeta[4];      // relativistic view: the camera's velocity (view, units of c), w: on
		float relSelf[4];      // the camera's own vessel: centre (view), radius
		float relSunDir[4];    // the sunlight on it in its frame: direction (view, aberrated)
		float relSunColor[4];  //   colour (Doppler shifted)
		float lens[4];         // a black hole's lens: centre (view), mass [m] (0: none)
		float overcast[4];     // C3: the overcast skylight in ambient (rgb), tan of the light's apparent radius (w; 0: none)
		float swellCentre[4];  // the sea's swell (Water W8): the planet's centre (view), w: radius of the water's mean surface [m] (0: off)
		float swellRef[4];     // the reference on it under the camera (view), w: range [m]
		float swellEast[4];    // its east (view), w: number of components
		float swellNorth[4];   // its north (view)
		float swellComp[SWELL_MAX][4];   // a [m], k [1/m], direction east, north
		float swellPhase[SWELL_MAX / 4][4];
		float shelterPrm[4];   // sheltered water (shelter.glsl)
		float shelterUV[2][4];
		float flameOcc[4][4];  // the dust's transmittance towards a vessel's flames: the grid's centre (view), w: the vessel (-1: none); its axes over its size (view)
		float camera[4];       // x: 1 = the camera's physical units (exposure plan M2); y: the pre-exposure P its light is written with, z: 1/P (M3)
		float skyBodyDir[4];   // the camera: the light of the bodies in the sky other than the nearby one: direction (view)
		float skyBodyLight[4]; //   irradiance (rgb) facing it
		float skyAmb[3][4];    // the night sky's light (SkyAmbient.h), per colour: (2/3) b (view), a
		float probePos[4];     // the reflections' probe: its place (view), w: 1/range [1/m]
		float lampMap[3][4];   // the base's lamps on the ground: the map's centre (view), w: 1/size (0: none); its axes x, z (view), w: how far they are on
		float down[4];         // to the centre of the body nearby (view), w: there is one
		struct {
			float pos[4];   // view space position, range
			float dir[4];   // view space direction, type (1 point, 2 spot)
			float col[4];   // colour times intensity
			float att[4];   // attenuation coefficients, cos(umbra/2)
			float spot[4];  // cos(penumbra/2)
		} lights[MAX_LIGHTS];
		RunwayGpu runways[MAX_RUNWAYS]; // (bases near the camera: VObject::CollectGroundMarks)
		PadGpu pads[MAX_PADS];
		MarkGpu marks[MAX_MARKS]; // [basebuilder] M8
	};
	static_assert (sizeof (FrameUniforms) <= 65536, "the frame's uniforms within the smallest maxUniformBufferRange");

	// shadows are cast within this range of the camera target, in units of
	// the camera distance (plus the target's size)
	// a black hole's lens is traced while the hole lies within this many
	// Einstein rings of the view (always, once its ring is this wide [rad])
	constexpr double LENS_VIEW_MARGIN = 10.0, LENS_VIEW_ALWAYS = 0.1;
	constexpr double COSMIC_BG_DOPPLER = 1.5; // the extragalactic background drawn where seen at a larger Doppler factor (at rest: ~1/30 of the darkest sky)
	constexpr double SHADOW_RANGE = 1.5;
	constexpr double SHADOW_RADIUS_MIN = 20.0, SHADOW_RADIUS_MAX = 5000.0; // [m]
	// cascades around the camera [m]; each is used if the previous one is
	// less than half its size
	constexpr double SHADOW_CAM_RADIUS[2] = { 600.0, 4000.0 };

	// Distance up to which vessel visuals are kept, in units of the vessel size
	constexpr double VESSEL_VIS_RANGE = 5e3;
	constexpr double VESSEL_VIS_MIN = 1e5; // [m]

	void MulMat4f (const float *a, const float *b, float *r) // column-major r = a*b
	{
		for (int c = 0; c < 4; c++)
			for (int rr = 0; rr < 4; rr++) {
				float s = 0.0f;
				for (int k = 0; k < 4; k++) s += a[k*4 + rr] * b[c*4 + k];
				r[c*4 + rr] = s;
			}
	}

} // namespace

Scene::Scene (VulkanClient *client) : gc(client)
{
}

Scene::~Scene ()
{
	Shutdown ();
}

VkCommandBuffer Scene::Cmd () const
{
	return ctx->Cmd();
}

bool Scene::Init ()
{
	ctx = gc->Ctx();
	// the graphics settings that apply when a session starts
	ctx->Reconfigure (vkc::Gfx ().renderScale, vkc::Gfx ().SceneSamples ());
	vkc::Gfx ().MarkSessionStart ();
	if (ctx->deviceProps.limits.maxPushConstantsSize < sizeof(MeshPushConstants))
		oapiWriteLogError ("VulkanClient: device supports only %u bytes of push constants (%zu required)",
			ctx->deviceProps.limits.maxPushConstantsSize, sizeof(MeshPushConstants));

	for (auto &sm : shadows) {
		sm = std::make_unique<ShadowMap>();
		sm->Init (ctx, gc->TexMgr()->Layout());
	}

	// per-frame uniform buffer, the shadow maps, ambient occlusion, the
	// environment probe and screen-space reflections (set 0)
	tracks = std::make_unique<GroundTracks>();
	tracks->Init (ctx);
	waterFx = std::make_unique<WaterFx>();
	crashFires = std::make_unique<CrashFires>();
	VkDescriptorSetLayoutBinding b[15]{};
	b[0].binding = 0;
	b[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	b[0].descriptorCount = 1;
	b[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT; // (ray traced reflections)
	b[1].binding = 1;
	b[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	b[1].descriptorCount = SHADOW_CASCADES;
	b[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	b[2] = b[1];
	b[2].binding = 3; // ambient occlusion
	b[2].descriptorCount = 1;
	b[3] = b[2];
	b[3].binding = 4; // environment probe
	b[3].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
	b[4] = b[2];
	b[4].binding = 5; // screen-space reflections
	b[5] = b[2];
	b[5].binding = 6; // ray traced lighting: sun, ambient occlusion, planet light
	b[6] = b[2];
	b[6].binding = 7; // ray traced lighting: local lights
	b[7].binding = 8; // ground tracks (tile shading)
	b[7].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	b[7].descriptorCount = 1;
	b[7].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	b[8] = b[2];
	b[8].binding = 9; // the cities' road map: fine and coarse level, and the far built-up map (tile shading)
	b[8].descriptorCount = 5; // (and the ground of a city's map: near, wide)
	b[9] = b[1];
	b[9].binding = 10; // the shadow maps' depths (soft shadows: blocker search)
	b[10] = b[2];
	b[10].binding = 11; // the dust's transmittance towards a vessel's flames (lights.glsl FlameOcc: sprites, surfaces, the smoke volume)
	b[10].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
	b[11].binding = 12; // the local lights per screen tile (lights.glsl LocalLighting; light_tiles.comp)
	b[11].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	b[11].descriptorCount = 1;
	b[11].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
	b[12] = b[10];
	b[12].binding = 13; // how sheltered the water is (shelter.glsl)
	b[13] = b[10];
	b[13].binding = 14; // the light of a base's lamps on the ground (lights.glsl LampLight)
	b[14] = b[10];
	b[14].binding = 15; // how far the light of lamps in rooms, bays and wells goes (lights.glsl RoomVis)
	VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	lci.bindingCount = 15;
	lci.pBindings = b;
	VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &lci, nullptr, &frameLayout));

	VkDescriptorPoolSize ps[3] = {
		{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2 * vkc::FRAMES_IN_FLIGHT },
		{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * (2 * SHADOW_CASCADES + 14) * vkc::FRAMES_IN_FLIGHT }, // (+3: the cities' far map and ground; +1 the flames' dust transmittance)
		{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 * 2 * vkc::FRAMES_IN_FLIGHT } // (ground tracks, light tiles)
	};
	VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	pci.maxSets = 2 * vkc::FRAMES_IN_FLIGHT;
	pci.poolSizeCount = 3;
	pci.pPoolSizes = ps;
	VK_CHECK(vkCreateDescriptorPool (ctx->device, &pci, nullptr, &framePool));
	probe = std::make_unique<EnvProbe>();
	probe->Init (ctx);
	viewCam = std::make_unique<ViewCamera>();
	viewCam->Init (ctx);
	if (const char *e = getenv ("ORBITER_VK_PROBE")) probeEnabled = atoi (e) != 0;
	if (ctx->sceneSamples != VK_SAMPLE_COUNT_1_BIT) probeEnabled = false; // (pipelines are multisampled)

	rooms = std::make_unique<RoomLight>();
	rooms->Init (ctx);

	// frame sets of the main view and of the environment probe
	for (uint32_t j = 0; j < 2 * vkc::FRAMES_IN_FLIGHT; j++) {
		uint32_t i = j % vkc::FRAMES_IN_FLIGHT;
		bool forProbe = j >= vkc::FRAMES_IN_FLIGHT;
		vkc::Buffer &ubo = forProbe ? probeFrameUbo[i] : frameUbo[i];
		VkDescriptorSet &set = forProbe ? probeFrameSet[i] : frameSet[i];
		ubo = ctx->CreateBuffer (sizeof(FrameUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
		memset (ubo.mapped, 0, sizeof(FrameUniforms));
		VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		dai.descriptorPool = framePool;
		dai.descriptorSetCount = 1;
		dai.pSetLayouts = &frameLayout;
		VK_CHECK(vkAllocateDescriptorSets (ctx->device, &dai, &set));
		VkDescriptorBufferInfo dbi{ ubo.buffer, 0, sizeof(FrameUniforms) };
		VkDescriptorImageInfo dii[SHADOW_CASCADES];
		for (int k = 0; k < SHADOW_CASCADES; k++)
			dii[k] = { shadows[k]->Sampler(), shadows[k]->View(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
		VkDescriptorImageInfo dii2[SHADOW_CASCADES];
		for (int k = 0; k < SHADOW_CASCADES; k++)
			dii2[k] = { shadows[k]->DepthSampler(), shadows[k]->View(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
		VkDescriptorImageInfo pii{ probe->Sampler(), probe->CubeView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
		VkDescriptorBufferInfo tbi{ tracks->Buffer (i), 0, GroundTracks::BUFFER_SIZE };
		if (!lightTileBuf[i].buffer)
			lightTileBuf[i] = ctx->CreateBuffer (LIGHT_TILES_MAX * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
		VkDescriptorBufferInfo lbi{ lightTileBuf[i].buffer, 0, LIGHT_TILES_MAX * 16 };
		VkDescriptorImageInfo rii{ rooms->Sampler(), rooms->View(), VK_IMAGE_LAYOUT_GENERAL };
		VkWriteDescriptorSet wr[7]{};
		for (auto &w : wr) w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, w.dstSet = set;
		wr[3].dstBinding = 8;
		wr[3].descriptorCount = 1;
		wr[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		wr[3].pBufferInfo = &tbi;
		wr[0].dstBinding = 0;
		wr[0].descriptorCount = 1;
		wr[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		wr[0].pBufferInfo = &dbi;
		wr[1].dstBinding = 1;
		wr[1].descriptorCount = SHADOW_CASCADES;
		wr[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		wr[1].pImageInfo = dii;
		wr[2].dstBinding = 4;
		wr[2].descriptorCount = 1;
		wr[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		wr[2].pImageInfo = &pii;
		wr[4].dstBinding = 10;
		wr[4].descriptorCount = SHADOW_CASCADES;
		wr[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		wr[4].pImageInfo = dii2;
		wr[5].dstBinding = 12;
		wr[5].descriptorCount = 1;
		wr[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		wr[5].pBufferInfo = &lbi;
		wr[6].dstBinding = 15;
		wr[6].descriptorCount = 1;
		wr[6].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		wr[6].pImageInfo = &rii;
		vkUpdateDescriptorSets (ctx->device, 7, wr, 0, nullptr);
	}
	// the light tiles' pass: the frame set, and set 1 with the prepass
	{
		VkDescriptorSetLayoutBinding pb{ 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
		VkDescriptorSetLayoutCreateInfo pci2{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
		pci2.bindingCount = 1;
		pci2.pBindings = &pb;
		VK_CHECK(vkCreateDescriptorSetLayout (ctx->device, &pci2, nullptr, &lightTileSetLayout));
		VkDescriptorPoolSize lps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1 };
		VkDescriptorPoolCreateInfo lpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
		lpci.maxSets = 1;
		lpci.poolSizeCount = 1;
		lpci.pPoolSizes = &lps;
		VK_CHECK(vkCreateDescriptorPool (ctx->device, &lpci, nullptr, &lightTilePool));
		VkDescriptorSetAllocateInfo lai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		lai.descriptorPool = lightTilePool;
		lai.descriptorSetCount = 1;
		lai.pSetLayouts = &lightTileSetLayout;
		VK_CHECK(vkAllocateDescriptorSets (ctx->device, &lai, &lightTileSet));
		VkSamplerCreateInfo nsi{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
		nsi.magFilter = nsi.minFilter = VK_FILTER_NEAREST;
		nsi.addressModeU = nsi.addressModeV = nsi.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		VK_CHECK(vkCreateSampler (ctx->device, &nsi, nullptr, &lightTileSampler));
		VkDescriptorSetLayout tl[2] = { frameLayout, lightTileSetLayout };
		VkPushConstantRange tpc{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 4 * sizeof(int32_t) };
		VkPipelineLayoutCreateInfo tplci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		tplci.setLayoutCount = 2;
		tplci.pSetLayouts = tl;
		tplci.pushConstantRangeCount = 1;
		tplci.pPushConstantRanges = &tpc;
		VK_CHECK(vkCreatePipelineLayout (ctx->device, &tplci, nullptr, &lightTileLayout));
		VkShaderModule cs = ctx->CreateShaderModule (spv_light_tiles_comp, spv_light_tiles_comp_size);
		VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
		cpi.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, cs, "main" };
		cpi.layout = lightTileLayout;
		VK_CHECK(vkCreateComputePipelines (ctx->device, VK_NULL_HANDLE, 1, &cpi, nullptr, &lightTilePipe));
		vkDestroyShaderModule (ctx->device, cs, nullptr);
	}

	// the cities' road map: none yet (a black texel), sampled with mip levels
	{
		const uint8_t none[4] = { 0, 0, 0, 0 };
		cityNone = gc->TexMgr()->CreateRGBALinear (1, 1, none);
		VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
		sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
		sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
		sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sci.maxLod = VK_LOD_CLAMP_NONE;
		sci.anisotropyEnable = ctx->deviceFeatures.samplerAnisotropy;
		sci.maxAnisotropy = 8.0f;
		VK_CHECK(vkCreateSampler (ctx->device, &sci, nullptr, &citySampler));
		for (auto &b : cityBound) std::fill (std::begin (b), std::end (b), nullptr);
	}

	ao = std::make_unique<AmbientOcclusion>();
	ao->Init (ctx);
	ssr = std::make_unique<ScreenReflections>();
	ssr->Init (ctx);
	ssr->EnsureSize (ao->PrepassView (), ao->MaterialView (), ao->VelocityView ());
	ssr->BeginFrame ();
	WriteSSRDescriptors ();
	taaEnabled = vkc::Gfx ().TemporalAA ();
	taa = std::make_unique<TemporalAA>();
	taa->Init (ctx);
	// temporal upscaler: FSR 3 if built in and set (GfxSettings); it needs a
	// single-sampled scene
	fsr = std::make_unique<FsrUpscaler>();
	// (the camera exposure model: FSR takes 16-bit scene values, not the
	// camera's 32-bit physical ones, until pre-exposure (exposure plan M3))
	useFsr = taaEnabled && FsrUpscaler::Available () && ctx->sceneSamples == VK_SAMPLE_COUNT_1_BIT && vkc::Gfx ().UseFsr () && vkc::PreExposed (); // (FSR needs the light pre-exposed, M3)
	if (useFsr) fsr->Init (ctx);
	oapiWriteLogV ("VulkanClient: temporal anti-aliasing: %s", !taaEnabled ? "off" : useFsr ? (fsr->IsFsr4 () ? "FSR 4" : "FSR 3") : "TAA");
	WriteAODescriptors ();

	atm = std::make_unique<AtmosphereRenderer>();
	atm->Init (ctx, gc->TexMgr());
	vclouds = std::make_unique<VolumetricClouds>();
	vclouds->Init (ctx, gc->TexMgr(), atm->SetLayout());
	atm->SetCloudVolume (vclouds->ShadowView (), vclouds->ClampSampler (), vclouds->ShapeMipView (), vclouds->MipSampler ());
	// ray traced reflections (hardware ray queries)
	rt = std::make_unique<RTScene>();
	if (rt->Init (ctx, gc->TexMgr()) && ssr->enabled && vkc::Gfx ().rtReflections) {
		ssr->InitRT (frameLayout, rt->SetLayout(), rt->TextureLayout(), atm->SetLayout());
		gc->TexMgr()->onDestroy = [this](VkTexture *t) { if (rt) rt->ForgetTexture (t); };
	}
	// ray traced shadows, ambient occlusion and planet light
	rtl = std::make_unique<RTLighting>();
	if (rt->Enabled ()) rtl->Init (ctx, frameLayout, rt->SetLayout(), rt->TextureLayout());
	if (rtl->Enabled ()) rooms->InitRT (frameLayout, rt->SetLayout(), rt->TextureLayout());
	rtl->EnsureSize (ao->PrepassView (), ao->VelocityView (), ao->MaterialView ());
	WriteRTLightDescriptors ();
	CreatePipelines ();
	BuildSphere ();
	tiles = std::make_unique<TileRenderer>();
	tiles->Init (ctx, gc->TexMgr(), frameLayout, atm->SetLayout());
	exhaustTex = gc->TexMgr()->Load ("Exhaust.dds");
	plumes = std::make_unique<PlumeRenderer>();
	plumes->Init (ctx, frameLayout, gc->TexMgr()->Layout(), atm->SetLayout(), vclouds->ShapeNoiseView (), vclouds->DetailNoiseView ());
	ssr->SetPlumes (plumes->Buffer (), plumes->BufferSize (), plumes->ShapeNoise (), plumes->DetailNoise ());
	plasma = std::make_unique<PlasmaRenderer>();
	plasma->Init (ctx, frameLayout, vclouds->DetailNoiseView ());
	shocks = std::make_unique<ShockRenderer>();
	shocks->Init (ctx, frameLayout, vclouds->DetailNoiseView ());
	trails = std::make_unique<PlasmaTrails>();
	trails->Init (ctx, frameLayout);
	reentryTrails = std::make_unique<ReentryTrails>();
	reentryTrails->Init (ctx, frameLayout, vclouds->DetailNoiseView ());
	particles = std::make_unique<ParticleSystem>();
	particles->SetFrameState (&frameState);
	particles->Init (ctx, gc->TexMgr(), frameLayout, atm->SetLayout(), gc->TexMgr()->Layout(), vclouds->ShapeNoiseView (), vclouds->DetailNoiseView ());
	// (the dust's transmittance towards a vessel's flames: the particles' grid)
	for (uint32_t j = 0; j < 2 * vkc::FRAMES_IN_FLIGHT; j++) {
		VkDescriptorImageInfo fi{ particles->FlameOccSampler (), particles->FlameOccView (), VK_IMAGE_LAYOUT_GENERAL };
		VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
		w.dstSet = j < vkc::FRAMES_IN_FLIGHT ? frameSet[j] : probeFrameSet[j - vkc::FRAMES_IN_FLIGHT];
		w.dstBinding = 11, w.descriptorCount = 1;
		w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w.pImageInfo = &fi;
		vkUpdateDescriptorSets (ctx->device, 1, &w, 0, nullptr);
	}
	if (rt->Enabled ()) particles->InitRT (frameLayout, rt->SetLayout(), rt->TextureLayout(), atm->SetLayout());
	fireballs = std::make_unique<FireballRenderer>();
	fireballs->Init (ctx, frameLayout, atm->SetLayout(), vclouds->ShapeNoiseView (), vclouds->DetailNoiseView ());
	fireballs->onOcclusion = [this](VkImageView v) { particles->SetFireballOcclusion (v); };
	particles->SetFireballOcclusion (fireballs->OcclusionView ());
	plumes->rayCast = [this](uint32_t owner, const VECTOR3 &vo, const VECTOR3 &vd, double maxDist, double &t, VECTOR3 &vn, int *kind) {
		VECTOR3 o = camPos + mul (camRot, vo), d = mul (camRot, vd);
		bool found = false;
		t = maxDist;
		for (auto &it : Visuals ()) {
			if (it.second->Id () == owner) continue;
			double ti;
			VECTOR3 ni;
			if (it.second->RayHit (o, d, t, ti, ni)) {
				t = ti, vn = tmul (camRot, ni), found = true;
				if (kind) *kind = it.second->LastHitKind ();
			}
		}
		return found;
	};
	{
		// glow sprite: bright core with a soft halo, zero at the edge (half
		// floats: a bright star's glow is this scaled far up, where 8 bits'
		// steps showed as rings)
		const int N = 256;
		auto half = [](float f) -> uint16_t { // (0 to 1: normal or zero)
			if (f < 6.2e-5f) return 0;
			uint32_t u;
			memcpy (&u, &f, 4);
			return (uint16_t)((((u >> 23) & 0xff) - 112) << 10 | ((u >> 13) & 0x3ff));
		};
		std::vector<uint16_t> px (N * N * 4);
		for (int y = 0; y < N; y++)
			for (int x = 0; x < N; x++) {
				double dx = (x + 0.5) / N * 2.0 - 1.0, dy = (y + 0.5) / N * 2.0 - 1.0;
				double r = std::sqrt (dx*dx + dy*dy);
				double a = r < 1.0 ? (0.75 * std::exp (-r*r*40.0) + 0.25 * std::pow (1.0 - r, 3.0)) : 0.0;
				uint16_t *p = &px[(y*N + x) * 4];
				p[0] = p[1] = p[2] = half (1.0f);
				p[3] = half ((float)std::clamp (a, 0.0, 1.0));
			}
		glowTex = gc->TexMgr()->CreateRGBAHalf (N, N, px.data());
	}

	stars = std::make_unique<StarSphere> (gc);
	stars->Init (ctx);

	// the diffuse light of the Milky Way, seen from the camera's place in
	// the Galaxy, at its real brightness (S10_RADIANCE; the exposure opens
	// up for it)
	// (the 3D star catalogue draws the stars brighter than the limit; the
	// Milky Way leaves them out. ORBITER_VK_SKY=0: no sky, for tests)
	skySettings.Load (gc);
	const char *noSky = getenv ("ORBITER_VK_SKY");
	std::unique_ptr<galactic::StarCatalogue> cat;
	if (!noSky || atoi (noSky)) cat = StarField::Load ();
	if (cat) galaxy = std::make_unique<GalaxySky> ();
	if (galaxy && galaxy->Init (ctx, SkyObserver (), *cat, skySettings)) {
		galactic::Observer o = SkyObserver ();
		starField = std::make_unique<StarField> ();
		if (!starField->Init (ctx, *galaxy, *cat, o, std::sqrt (o.pos[0] * o.pos[0] + o.pos[1] * o.pos[1] + o.pos[2] * o.pos[2]) < 0.01)) {
			oapiWriteLogError ("VulkanClient: the stars could not be set up");
			starField.reset ();
		}
		if (const char *e = getenv ("ORBITER_VK_SKY_AMBIENT")) skyAmbientScale = atof (e);
		if (skyAmbientScale > 0.0) skyStars = skyambient::Stars (*cat, *galaxy, o, galaxy->ShownLimit (), S10_RADIANCE), skyStarsObs = o;
		cat.reset ();
		// ORBITER_VK_SKY_PROBE=file.png: the baked sky's brightness in some
		// directions (log) and the whole sky as an image
		if (const char *e = getenv ("ORBITER_VK_SKY_PROBE")) {
			struct { const char *name; double l, b; } dirs[] = {
				{ "north Galactic pole", 0, 90 }, { "south Galactic pole", 0, -90 },
				{ "Galactic centre", 0, 0 }, { "Baade's window", 1.0, -3.9 }, { "Sgr star cloud", 7, -1.5 },
				{ "Scutum cloud", 27, -2 }, { "Cygnus", 77, 1 }, { "Cygnus rift", 70, 0 }, { "anticentre", 180, 0 },
				{ "Carina", 287, -1 }, { "Coalsack", 301, -1 }, { "Orion (b = -20)", 209, -19 }, { "l = 90, b = 30", 90, 30 } };
			std::vector<std::array<double, 2>> lb;
			for (auto &d : dirs) lb.push_back ({ d.l, d.b });
			std::vector<std::array<float, GalaxySky::NBAND>> v;
			if (galaxy->Probe (lb, v, e))
				for (size_t i = 0; i < v.size(); i++)
					oapiWriteLogV ("VulkanClient: sky at l = %5.1f, b = %5.1f (%s): S10 %.1f %.1f %.1f %.1f", dirs[i].l, dirs[i].b, dirs[i].name, v[i][0], v[i][1], v[i][2], v[i][3]);
		}
		// ORBITER_VK_SKY_CHECK=file (test): the baked sky against reference
		// values (lines: l b band S10 tolerance name; tolerance a fraction)
		// and the zodiacal light against the measured (within 30%)
		if (const char *e = getenv ("ORBITER_VK_SKY_CHECK")) {
			// (to the log and to the standard output: the test's)
			auto report = [](const char *fmt, auto... a) {
				char buf[512];
				snprintf (buf, sizeof(buf), fmt, a...);
				oapiWriteLogV ("VulkanClient: %s", buf);
				printf ("%s\n", buf);
				fflush (stdout);
			};
			struct Ref { double l, b, s10, tol; int band; std::string name; };
			std::vector<Ref> refs;
			std::ifstream ifs (e);
			std::string line;
			while (std::getline (ifs, line)) {
				if (line.empty () || line[0] == ';') continue;
				std::istringstream ss (line);
				Ref r;
				if (!(ss >> r.l >> r.b >> r.band >> r.s10 >> r.tol)) continue;
				std::getline (ss >> std::ws, r.name);
				refs.push_back (r);
			}
			std::vector<std::array<double, 2>> lb;
			for (auto &r : refs) lb.push_back ({ r.l, r.b });
			std::vector<std::array<float, GalaxySky::NBAND>> v;
			int pass = 0, n = (int)refs.size () + 1;
			if (refs.size () && galaxy->Probe (lb, v)) {
				for (size_t i = 0; i < refs.size (); i++) {
					double x = v[i][std::clamp (refs[i].band, 0, GalaxySky::NBAND - 1)];
					bool ok = std::abs (x / refs[i].s10 - 1.0) <= refs[i].tol;
					pass += ok;
					report ("sky check %s: %.1f S10 (reference %.1f +- %.0f%%) %s", refs[i].name.c_str (), x, refs[i].s10, refs[i].tol * 100.0, ok ? "ok" : "FAILED");
				}
			}
			double zd = galaxy->ZodiacalLight ().Deviation ();
			pass += zd <= 0.3;
			report ("sky check zodiacal light: within %.0f%% of the measured %s", zd * 100.0, zd <= 0.3 ? "ok" : "FAILED");
			report ("sky check: %d of %d %s", pass, n, pass == n && refs.size () ? "passed" : "FAILED");
		}
	}
	else galaxy.reset ();

	// a black hole: its lens on the sky (ORBITER_VK_LENS=0: none)
	if (galaxy && !(getenv ("ORBITER_VK_LENS") && !atoi (getenv ("ORBITER_VK_LENS")))) {
		bool any = false;
		for (DWORD i = 0; i < oapiGetGbodyCount (); i++)
			any |= oapiGetObjectType (oapiGetGbodyByIndex (i)) == OBJTP_BLACKHOLE;
		if (any) {
			lens = std::make_unique<BlackHoleLens> ();
			if (!lens->Init (ctx, galaxy.get (), starField.get ())) lens.reset ();
		}
	}

	if (galaxy) {
		warpField = std::make_unique<WarpFieldRenderer> ();
		warpField->Init (ctx, galaxy.get (), starField.get ());
	}

	// the sun lights the scene
	for (DWORD i = 0; i < oapiGetGbodyCount(); i++) {
		OBJHANDLE h = oapiGetGbodyByIndex (i);
		if (oapiGetObjectType (h) == OBJTP_STAR) { hSun = h; break; }
	}
	return true;
}

void Scene::Shutdown ()
{
	if (!ctx) return;
	ctx->WaitIdle ();
	camHills.Stop ();
	for (auto &it : visuals) gc->UnregisterVisObject (it.first);
	making.reset ();
	leaving.clear ();
	visuals.clear();
	visualOrder.clear ();
	ctx->Drain (); // releases deferred by the visuals use the shared renderers' pools
	if (tiles) tiles->Shutdown ();
	tiles.reset();
	if (atm) atm->Shutdown ();
	atm.reset();
	for (auto &sm : shadows) {
		if (sm) sm->Shutdown ();
		sm.reset();
	}
	if (stars) stars->Shutdown ();
	stars.reset();
	if (starField) starField->Shutdown ();
	starField.reset();
	if (lens) lens->Shutdown ();
	if (warpField) warpField->Shutdown ();
	warpField.reset();
	oapiSetWarpLens (nullptr);
	lens.reset();
	if (galaxy) galaxy->Shutdown ();
	galaxy.reset();
	if (ao) ao->Shutdown ();
	ao.reset();
	if (rtl) rtl->Shutdown ();
	rtl.reset();
	if (rooms) rooms->Shutdown ();
	rooms.reset();
	if (gc->TexMgr()) gc->TexMgr()->onDestroy = nullptr;
	if (rt) rt->Shutdown ();
	rt.reset();
	if (ssr) ssr->Shutdown ();
	ssr.reset();
	if (taa) taa->Shutdown ();
	taa.reset();
	if (crashFires) crashFires->Release (particles.get ());
	if (fireballs) fireballs->Shutdown ();
	fireballs.reset();
	if (particles) particles->Shutdown ();
	particles.reset();
	if (plumes) plumes->Shutdown ();
	if (plasma) plasma->Shutdown ();
	plasma.reset();
	if (shocks) shocks->Shutdown ();
	shocks.reset();
	if (trails) trails->Shutdown ();
	trails.reset();
	if (reentryTrails) reentryTrails->Shutdown ();
	reentryTrails.reset();
	plumes.reset();
	baseKit.reset();
	ctx->DestroyImage (reactive);
	ctx->DestroyImage (reactiveMS);
	if (vclouds) vclouds->Shutdown ();
	if (tracks) tracks->Shutdown ();
	vclouds.reset();
	if (fsr) fsr->Shutdown ();
	fsr.reset();
	ctx->DestroyBuffer (sphereVtx);
	ctx->DestroyBuffer (sphereIdx);
	for (auto &u : frameUbo) ctx->DestroyBuffer (u);
	for (auto &u : probeFrameUbo) ctx->DestroyBuffer (u);
	if (probe) probe->Shutdown ();
	if (viewCam) viewCam->Shutdown ();
	probe.reset();
	VkPipeline pipes[] = { starPipe, meshOpaque, meshBlend, meshAdditive, displayMask, ringPipe, ringShadowPipe, meshPrepass, meshOpaqueInst, meshPrepassInst, meshOpaqueImp, meshPrepassImp, meshEqualInst, meshEqualImp, buildOpaque, buildPrepass, farOpaque, farPrepass, lampPipe, starGlowPipe, particleAdditive, particleBlend };
	for (auto p : pipes) if (p) vkDestroyPipeline (ctx->device, p, nullptr);
	vkDestroyPipelineLayout (ctx->device, meshLayout, nullptr);
	vkDestroyPipelineLayout (ctx->device, particleLayout, nullptr);
	vkDestroyPipelineLayout (ctx->device, displayLayout, nullptr);
	vkDestroyPipelineLayout (ctx->device, lampLayout, nullptr);
	vkDestroyPipelineLayout (ctx->device, starGlowLayout, nullptr);
	gc->TexMgr()->Release (exhaustTex);
	gc->TexMgr()->Release (glowTex);
	if (shelterTex) gc->TexMgr()->Release (shelterTex);
	gc->TexMgr()->Release (cityNone);
	if (citySampler) vkDestroySampler (ctx->device, citySampler, nullptr);
	vkDestroyDescriptorPool (ctx->device, framePool, nullptr);
	vkDestroyDescriptorSetLayout (ctx->device, frameLayout, nullptr);
	for (auto &b : lightTileBuf) ctx->DestroyBuffer (b);
	if (lightTilePipe) vkDestroyPipeline (ctx->device, lightTilePipe, nullptr);
	if (lightTileLayout) vkDestroyPipelineLayout (ctx->device, lightTileLayout, nullptr);
	if (lightTilePool) vkDestroyDescriptorPool (ctx->device, lightTilePool, nullptr);
	if (lightTileSetLayout) vkDestroyDescriptorSetLayout (ctx->device, lightTileSetLayout, nullptr);
	if (lightTileSampler) vkDestroySampler (ctx->device, lightTileSampler, nullptr);
	ctx = nullptr;
}

// ======================================================================
// Pipelines

VkPipeline Scene::CreateMeshPipeline (bool blend, bool additive, bool depthWrite, bool prepass, bool instanced, bool impostor, MeshShader shader, bool depthEqual)
{
	const bool building = shader == MeshShader::Building, display = shader == MeshShader::DisplayMask, far_ = shader == MeshShader::FarBuilding;
	VkShaderModule vs = far_ ?
		(prepass ? ctx->CreateShaderModule (spv_prepass_cityfar_vert, spv_prepass_cityfar_vert_size)
		         : ctx->CreateShaderModule (spv_cityfar_vert, spv_cityfar_vert_size)) :
		building ?
		(prepass ? ctx->CreateShaderModule (spv_prepass_building_vert, spv_prepass_building_vert_size)
		         : ctx->CreateShaderModule (spv_building_vert, spv_building_vert_size)) :
		shader != MeshShader::Mesh && shader != MeshShader::Star && !display ? ctx->CreateShaderModule (spv_ring_vert, spv_ring_vert_size) :
		impostor ?
		(prepass ? ctx->CreateShaderModule (spv_prepass_impostor_inst_vert, spv_prepass_impostor_inst_vert_size)
		         : ctx->CreateShaderModule (spv_impostor_inst_vert, spv_impostor_inst_vert_size)) :
		instanced ?
		(prepass ? ctx->CreateShaderModule (spv_prepass_inst_vert, spv_prepass_inst_vert_size)
		         : ctx->CreateShaderModule (spv_mesh_inst_vert, spv_mesh_inst_vert_size)) :
		(prepass ? ctx->CreateShaderModule (spv_prepass_vert, spv_prepass_vert_size)
		         : ctx->CreateShaderModule (spv_mesh_vert, spv_mesh_vert_size));
	VkShaderModule fs = display ? ctx->CreateShaderModule (spv_displaymask_frag, spv_displaymask_frag_size) :
		shader == MeshShader::Star ? ctx->CreateShaderModule (spv_star_frag, spv_star_frag_size) :
		shader == MeshShader::Ring ? ctx->CreateShaderModule (spv_ring_frag, spv_ring_frag_size) :
		shader == MeshShader::RingShadow ? ctx->CreateShaderModule (spv_ringshadow_frag, spv_ringshadow_frag_size) :
		far_ ? (prepass ? ctx->CreateShaderModule (spv_prepass_cityfar_frag, spv_prepass_cityfar_frag_size)
		                : ctx->CreateShaderModule (spv_cityfar_frag, spv_cityfar_frag_size)) :
		prepass ? ctx->CreateShaderModule (spv_prepass_frag, spv_prepass_frag_size) :
		building ? ctx->CreateShaderModule (spv_building_frag, spv_building_frag_size)
		         : ctx->CreateShaderModule (spv_mesh_frag, spv_mesh_frag_size);
	VkPipelineShaderStageCreateInfo stages[2] = {
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" },
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" }
	};

	VkVertexInputBindingDescription bind[2] = {
		{ 0, sizeof(NTVERTEX), VK_VERTEX_INPUT_RATE_VERTEX },
		{ 1, INSTANCE_STRIDE, VK_VERTEX_INPUT_RATE_INSTANCE } // (instanced: rows of the transform)
	};
	VkVertexInputAttributeDescription attr[6] = {
		{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(NTVERTEX, x) },
		{ 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(NTVERTEX, nx) },
		{ 2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(NTVERTEX, tu) },
		{ 3, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0 },
		{ 4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16 },
		{ 5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 32 }
	};
	VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	vi.vertexBindingDescriptionCount = instanced ? 2 : 1;
	vi.pVertexBindingDescriptions = bind;
	vi.vertexAttributeDescriptionCount = instanced ? 6 : 3;
	vi.pVertexAttributeDescriptions = attr;
	// buildings: shapes stretched by the instances (building.glsl)
	VkVertexInputBindingDescription bbind[2] = {
		{ 0, BUILDING_VERTEX, VK_VERTEX_INPUT_RATE_VERTEX },
		{ 1, BUILDING_INSTANCE, VK_VERTEX_INPUT_RATE_INSTANCE }
	};
	VkVertexInputAttributeDescription battr[10] = {
		{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 },
		{ 1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12 },
		{ 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 24 },
		{ 3, 0, VK_FORMAT_R32G32B32_SFLOAT, 40 },
		{ 4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0 },
		{ 5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16 },
		{ 6, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 32 },
		{ 7, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 48 },
		{ 8, 1, VK_FORMAT_R32G32_SFLOAT, 64 },
		{ 9, 1, VK_FORMAT_R32G32_UINT, 72 }
	};
	// the far ones: boxes from the index (cityfar.glsl)
	VkVertexInputBindingDescription fbind = { 0, 16, VK_VERTEX_INPUT_RATE_INSTANCE };
	VkVertexInputAttributeDescription fattr = { 0, 0, VK_FORMAT_R32G32B32A32_UINT, 0 };
	if (building) {
		vi.vertexBindingDescriptionCount = 2;
		vi.pVertexBindingDescriptions = bbind;
		vi.vertexAttributeDescriptionCount = 10;
		vi.pVertexAttributeDescriptions = battr;
	} else if (far_) {
		vi.vertexBindingDescriptionCount = vi.vertexAttributeDescriptionCount = 1;
		vi.pVertexBindingDescriptions = &fbind, vi.pVertexAttributeDescriptions = &fattr;
	}

	VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
	ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

	VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
	vps.viewportCount = 1;
	vps.scissorCount = 1;

	VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
	rs.polygonMode = VK_POLYGON_MODE_FILL;
	rs.cullMode = far_ ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
	// Orbiter meshes use clockwise front faces in a left-handed frame; with the
	// y flip of the projection they remain clockwise in framebuffer coordinates
	rs.frontFace = VK_FRONT_FACE_CLOCKWISE;
	rs.lineWidth = 1.0f;

	VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
	ms.rasterizationSamples = prepass ? VK_SAMPLE_COUNT_1_BIT : ctx->sceneSamples;

	VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	ds.depthTestEnable = VK_TRUE;
	ds.depthWriteEnable = depthWrite ? VK_TRUE : VK_FALSE;
	ds.depthCompareOp = depthEqual ? VK_COMPARE_OP_EQUAL : VK_COMPARE_OP_GREATER_OR_EQUAL; // reversed z

	VkPipelineColorBlendAttachmentState cba{};
	cba.colorWriteMask = 0xF;
	if (blend) {
		cba.blendEnable = VK_TRUE;
		cba.srcColorBlendFactor = additive ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_SRC_ALPHA;
		cba.dstColorBlendFactor = additive ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		cba.colorBlendOp = VK_BLEND_OP_ADD;
		cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		cba.alphaBlendOp = VK_BLEND_OP_ADD;
		if (shader == MeshShader::Ring) // (premultiplied)
			cba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
		else if (shader == MeshShader::RingShadow) { // (multiplied)
			cba.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO, cba.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
			cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO, cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		}
	}
	VkPipelineColorBlendAttachmentState cbas[AmbientOcclusion::PREPASS_TARGETS] = { cba, cba, cba };
	VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
	if (display) cbas[0].colorWriteMask = 0; // (the mask only)
	cb.attachmentCount = prepass ? AmbientOcclusion::PREPASS_TARGETS : display ? 2 : 1;
	cb.pAttachments = cbas;

	VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
	dy.dynamicStateCount = 2;
	dy.pDynamicStates = dyn;

	VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
	const VkFormat masked[2] = { ctx->sceneFormat, REACTIVE_FORMAT };
	rci.colorAttachmentCount = prepass ? AmbientOcclusion::PREPASS_TARGETS : display ? 2 : 1;
	rci.pColorAttachmentFormats = prepass ? AmbientOcclusion::PrepassFormats () : display ? masked : &ctx->sceneFormat;
	rci.depthAttachmentFormat = ctx->depthFormat;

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
	gpi.layout = display ? displayLayout : meshLayout;
	VkPipeline pipe = VK_NULL_HANDLE;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &pipe));
	vkDestroyShaderModule (ctx->device, vs, nullptr);
	vkDestroyShaderModule (ctx->device, fs, nullptr);
	return pipe;
}

void Scene::CreatePipelines ()
{
	VkDescriptorSetLayout sets[4] = { frameLayout, gc->TexMgr()->Layout(), atm->SetLayout(), gc->TexMgr()->MapLayout() };
	VkPushConstantRange pcr{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(MeshPushConstants) };
	VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	plci.setLayoutCount = 4;
	plci.pSetLayouts = sets;
	plci.pushConstantRangeCount = 1;
	plci.pPushConstantRanges = &pcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &meshLayout));

	meshOpaque = CreateMeshPipeline (false, false, true);
	starPipe = CreateMeshPipeline (false, false, true, false, false, false, MeshShader::Star);
	meshBlend = CreateMeshPipeline (true, false, false);
	CreateDisplayMask ();
	meshAdditive = CreateMeshPipeline (true, true, false);
	ringPipe = CreateMeshPipeline (true, false, false, false, false, false, MeshShader::Ring);
	ringShadowPipe = CreateMeshPipeline (true, false, false, false, false, false, MeshShader::RingShadow);
	meshPrepass = CreateMeshPipeline (false, false, true, true);
	meshOpaqueInst = CreateMeshPipeline (false, false, true, false, true);
	meshPrepassInst = CreateMeshPipeline (false, false, true, true, true);
	meshOpaqueImp = CreateMeshPipeline (false, false, true, false, true, true);
	meshPrepassImp = CreateMeshPipeline (false, false, true, true, true, true);
	// (the plants' colour pass over the prepass's depth: only what it left in
	// front. Their texels cut out pass a >= test and, with depth written,
	// the GPU can't test before shading: some ten leaves deep over a forest)
	meshEqualInst = CreateMeshPipeline (false, false, false, false, true, false, MeshShader::Mesh, true);
	meshEqualImp = CreateMeshPipeline (false, false, false, false, true, true, MeshShader::Mesh, true);
	buildOpaque = CreateMeshPipeline (false, false, true, false, true, false, MeshShader::Building);
	buildPrepass = CreateMeshPipeline (false, false, true, true, true, false, MeshShader::Building);
	farOpaque = CreateMeshPipeline (false, false, true, false, false, false, MeshShader::FarBuilding);
	farPrepass = CreateMeshPipeline (false, false, true, true, false, false, MeshShader::FarBuilding);

	// billboards: view-space vertices, one texture
	VkDescriptorSetLayout texLayout = gc->TexMgr()->Layout();
	VkPushConstantRange ppcr{ VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(proj) + 4 * sizeof(float) }; // (+ the relativistic view's velocity)
	VkPipelineLayoutCreateInfo plci2{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	plci2.setLayoutCount = 1;
	plci2.pSetLayouts = &texLayout;
	plci2.pushConstantRangeCount = 1;
	plci2.pPushConstantRanges = &ppcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci2, nullptr, &particleLayout));
	particleAdditive = CreateParticlePipeline (true);
	particleBlend = CreateParticlePipeline (false);
	// street lamps: instanced glows, positions in a planet frame
	VkPushConstantRange lpcr{ VK_SHADER_STAGE_VERTEX_BIT, 0, 2 * 64 + 5 * 16 };
	plci2.pPushConstantRanges = &lpcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci2, nullptr, &lampLayout));
	lampPipe = CreateParticlePipeline (true, true);
	// a star's surroundings: the whole view, all in its push constants
	VkPushConstantRange spcr{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 8 * 16 };
	VkPipelineLayoutCreateInfo splci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	splci.pushConstantRangeCount = 1;
	splci.pPushConstantRanges = &spcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &splci, nullptr, &starGlowLayout));
	starGlowPipe = CreateParticlePipeline (true, false, true);
}

VkPipeline Scene::CreateParticlePipeline (bool additive, bool lamps, bool starGlow)
{
	VkShaderModule vs = starGlow ? ctx->CreateShaderModule (spv_starglow_vert, spv_starglow_vert_size) : lamps ? ctx->CreateShaderModule (spv_lamp_vert, spv_lamp_vert_size)
	                          : ctx->CreateShaderModule (spv_particle_vert, spv_particle_vert_size);
	VkShaderModule fs = starGlow ? ctx->CreateShaderModule (spv_starglow_frag, spv_starglow_frag_size) : lamps ? ctx->CreateShaderModule (spv_lamp_frag, spv_lamp_frag_size)
	                          : ctx->CreateShaderModule (spv_particle_frag, spv_particle_frag_size);
	VkPipelineShaderStageCreateInfo stages[2] = {
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" },
		{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" }
	};
	VkVertexInputBindingDescription bind{ 0, sizeof(PVtx), VK_VERTEX_INPUT_RATE_VERTEX };
	VkVertexInputAttributeDescription attr[3] = {
		{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(PVtx, x) },
		{ 1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(PVtx, u) },
		{ 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(PVtx, r) }
	};
	VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	vi.vertexBindingDescriptionCount = 1;
	vi.pVertexBindingDescriptions = &bind;
	vi.vertexAttributeDescriptionCount = 3;
	vi.pVertexAttributeDescriptions = attr;
	// (lamps: a vec4 per instance)
	VkVertexInputBindingDescription lbind{ 0, 16, VK_VERTEX_INPUT_RATE_INSTANCE };
	VkVertexInputAttributeDescription lattr{ 0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0 };
	if (lamps) {
		vi.pVertexBindingDescriptions = &lbind;
		vi.vertexAttributeDescriptionCount = 1;
		vi.pVertexAttributeDescriptions = &lattr;
	}
	if (starGlow) vi.vertexBindingDescriptionCount = vi.vertexAttributeDescriptionCount = 0;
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
	ms.rasterizationSamples = ctx->sceneSamples;
	VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	ds.depthTestEnable = VK_TRUE;
	ds.depthWriteEnable = VK_FALSE;
	ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; // reversed z
	VkPipelineColorBlendAttachmentState cba{};
	cba.colorWriteMask = 0xF;
	cba.blendEnable = VK_TRUE;
	cba.srcColorBlendFactor = lamps || starGlow ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_SRC_ALPHA;
	cba.dstColorBlendFactor = additive ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	cba.colorBlendOp = VK_BLEND_OP_ADD;
	cba.srcAlphaBlendFactor = lamps ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ZERO; // (lamp.frag: for the meter)
	cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	cba.alphaBlendOp = VK_BLEND_OP_ADD;
	VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
	cb.attachmentCount = 1;
	cb.pAttachments = &cba;
	VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
	dy.dynamicStateCount = 2;
	dy.pDynamicStates = dyn;
	VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
	rci.colorAttachmentCount = 1;
	rci.pColorAttachmentFormats = &ctx->sceneFormat;
	rci.depthAttachmentFormat = ctx->depthFormat;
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
	gpi.layout = starGlow ? starGlowLayout : lamps ? lampLayout : particleLayout;
	VkPipeline pipe = VK_NULL_HANDLE;
	VK_CHECK(vkCreateGraphicsPipelines (ctx->device, VK_NULL_HANDLE, 1, &gpi, nullptr, &pipe));
	vkDestroyShaderModule (ctx->device, vs, nullptr);
	vkDestroyShaderModule (ctx->device, fs, nullptr);
	return pipe;
}

void Scene::DrawBillboards (VkTexture *tex, bool additive, const PVtx *v, size_t n, bool seen)
{
	if (!n || !tex) return;
	VkCommandBuffer cmd = ctx->Cmd();
	vkc::Context::Transient vb = ctx->AllocTransient (n * sizeof(PVtx));
	memcpy (vb.ptr, v, n * sizeof(PVtx));
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, additive ? particleAdditive : particleBlend);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particleLayout, 0, 1, &tex->set, 0, nullptr);
	vkCmdBindVertexBuffers (cmd, 0, 1, &vb.buffer, &vb.offset);
	float ppc[20];
	memcpy (ppc, proj, sizeof(proj));
	VECTOR3 bv = seen ? _V(0, 0, 0) : RelBetaView ();
	ppc[16] = (float)bv.x, ppc[17] = (float)bv.y, ppc[18] = (float)bv.z, ppc[19] = OutP (); // (w: the pre-exposure, M3)
	vkCmdPushConstants (cmd, particleLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(ppc), ppc);
	vkCmdDraw (cmd, (uint32_t)n, 1, 0, 0);
}

// How much the lights of a town far off, seen flat, are held back (frame.glsl
// FarFlat): all of it near the ground, up to 40 m, whatever the exposure;
// from 250 m up only with the camera open, from EV100 1.5 down, all at -2
float Scene::FarHold (double height) const
{
	auto ramp = [](double x) { x = std::clamp (x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); };
	double low = 1.0 - ramp (std::log (std::max (height, 1.0) / 40.0) / std::log (250.0 / 40.0));
	double open = ramp ((1.5 - std::log2 (8333.0 / std::max ((double)OutP (), 1e-9))) / 3.5);
	return (float)(1.0 - (1.0 - low) * (1.0 - open));
}

void Scene::DrawLamps (VkBuffer buf, uint32_t count, const Mat4 &frameToView, const VECTOR3 &centre, const VECTOR3 &sun,
	float fadeFrom, float range, float halfSize, float bright, VkDeviceSize ofs)
{
	if (!count || !buf) return;
	VkCommandBuffer cmd = ctx->Cmd();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lampPipe);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lampLayout, 0, 1, &glowTex->set, 0, nullptr);
	vkCmdBindVertexBuffers (cmd, 0, 1, &buf, &ofs);
	float pc[52] = {};
	frameToView.ToFloat (pc);
	memcpy (pc + 16, proj, sizeof(float) * 16);
	// (glows at least about 1.5 pixels across)
	VkExtent2D e = ctx->RenderExtent ();
	pc[32] = (float)centre.x, pc[33] = (float)centre.y, pc[34] = (float)centre.z;
	pc[35] = 1.5f / (std::max (proj[5] < 0.0f ? -proj[5] : proj[5], 1e-3f) * (float)e.height);
	pc[36] = (float)sun.x, pc[37] = (float)sun.y, pc[38] = (float)sun.z, pc[39] = bright * OutP (); // (pre-exposed, M3)
	pc[40] = fadeFrom, pc[41] = range, pc[42] = halfSize, pc[43] = (inProbe && !inFar) || OutP () == 1.0f ? 0.0f : 1.0f / PRE_EXP_WHITE;
	VECTOR3 bv = RelBetaView ();
	pc[44] = (float)bv.x, pc[45] = (float)bv.y, pc[46] = (float)bv.z;
	pc[47] = farHold; // (frame.glsl FarFlat)
	pc[48] = oapiGetTimeAcceleration () > 2.0 ? -1.0f : (float)fmod (oapiGetSimTime (), 1800.0); // (lights that blink; time running fast: none)
	vkCmdPushConstants (cmd, lampLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), pc);
	vkCmdDraw (cmd, 6, count, 0, 0);
}

void Scene::EnsureReactiveMask ()
{
	if (reactiveGen == ctx->SwapchainGeneration ()) return;
	ctx->WaitIdle ();
	ctx->DestroyImage (reactive);
	ctx->DestroyImage (reactiveMS);
	VkExtent2D e = ctx->RenderExtent ();
	auto create = [this, e](VkSampleCountFlagBits samples, VkImageUsageFlags usage) {
		vkc::Image im;
		VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		ici.imageType = VK_IMAGE_TYPE_2D;
		ici.format = REACTIVE_FORMAT;
		ici.extent = { e.width, e.height, 1 };
		ici.mipLevels = 1;
		ici.arrayLayers = 1;
		ici.samples = samples;
		ici.tiling = VK_IMAGE_TILING_OPTIMAL;
		ici.usage = usage;
		VmaAllocationCreateInfo aci{};
		aci.usage = VMA_MEMORY_USAGE_AUTO;
		VK_CHECK(vmaCreateImage (ctx->allocator, &ici, &aci, &im.image, &im.alloc, nullptr));
		VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		vci.image = im.image;
		vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
		vci.format = REACTIVE_FORMAT;
		vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
		VK_CHECK(vkCreateImageView (ctx->device, &vci, nullptr, &im.view));
		return im;
	};
	reactive = create (VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
	if (ctx->sceneSamples != VK_SAMPLE_COUNT_1_BIT)
		reactiveMS = create (ctx->sceneSamples, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT);
	// (the images are written in every frame's scene before they are read)
	VkImage img = reactive.image;
	ctx->ImmediateSubmit ([img](VkCommandBuffer cmd) {
		vkc::ImageBarrier (cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	});
	reactiveGen = ctx->SwapchainGeneration ();
}

void Scene::BuildSphere ()
{
	// unit sphere, y axis = rotation axis, u = longitude, v = latitude
	const int nLat = 128, nLng = 256;
	std::vector<NTVERTEX> vtx;
	for (int i = 0; i <= nLat; i++) {
		double lat = PI05 - PI * i / nLat;
		for (int j = 0; j <= nLng; j++) {
			double lng = PI2 * j / nLng;
			NTVERTEX v;
			v.nx = v.x = (float)(cos(lat) * cos(lng));
			v.ny = v.y = (float)sin(lat);
			v.nz = v.z = (float)(cos(lat) * sin(lng));
			v.tu = (float)j / nLng;
			v.tv = (float)i / nLat;
			vtx.push_back (v);
		}
	}
	std::vector<uint32_t> idx32;
	for (int i = 0; i < nLat; i++)
		for (int j = 0; j < nLng; j++) {
			uint32_t a = i * (nLng+1) + j, b = a + 1, c = a + (nLng+1), d = c + 1;
			// clockwise when seen from outside (left-handed frame)
			idx32.insert (idx32.end(), { a, b, c, b, d, c });
		}
	sphereVtx = ctx->CreateDeviceBuffer (vtx.data(), vtx.size() * sizeof(NTVERTEX), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
	sphereIdx = ctx->CreateDeviceBuffer (idx32.data(), idx32.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
	sphereNIdx = (uint32_t)idx32.size();
}

// ======================================================================
// Particle textures of fires and sparks: soft round puffs, white-yellow at
// the centre to orange and red at the rim (fire: billowing), additive

VkTexture *Scene::FireTexture ()
{
	// (four puffs in the quadrants, as the particles pick one: SmokeTexture)
	if (fireTex) return fireTex;
	const int Q = 128, N = 2 * Q;
	std::vector<uint8_t> px (N * N * 4);
	for (int y = 0; y < N; y++)
		for (int x = 0; x < N; x++) {
			int k = (y / Q) * 2 + (x / Q);
			double u = ((x % Q) + 0.5) / Q * 2.0 - 1.0, v = ((y % Q) + 0.5) / Q * 2.0 - 1.0;
			double r = sqrt (u*u + v*v), a = atan2 (v, u) + 1.7 * k;
			double billow = 0.14 * sin (5.0 * a + 3.0 * r + k) + 0.09 * sin ((11.0 + k) * a - 7.0 * r) + 0.05 * sin (23.0 * a + 13.0 * r);
			double t = std::clamp (r * (1.0 + billow), 0.0, 1.0);
			double alpha = pow (std::max (1.0 - t, 0.0), 1.6);
			double heat = std::max (1.0 - 1.7 * t, 0.0); // (hot core)
			uint8_t *p = &px[(y * N + x) * 4];
			p[0] = (uint8_t)(255.0 * std::min (1.0, 0.95 + 0.05 * heat));
			p[1] = (uint8_t)(255.0 * std::min (1.0, 0.32 + 0.6 * heat));
			p[2] = (uint8_t)(255.0 * std::min (1.0, 0.06 + 0.55 * heat * heat));
			p[3] = (uint8_t)(255.0 * alpha);
		}
	fireTex = gc->TexMgr()->CreateRGBA (N, N, px.data());
	return fireTex;
}

VkTexture *Scene::FireballTexture (int stage)
{
	// flames of a fireball by their temperature: ragged tongues (fractal
	// noise eats into the puff's edge and makes holes in its thin parts),
	// a radial ramp within each; four shapes in the quadrants, as the
	// particles pick one. 0: white-yellow (the hot core, first moments),
	// 1: orange, 2: dark red (cooling, at the rim and late); 3: a soft
	// white puff without billows (vapour, lit; the plasma wake); 4: neutral
	// ragged flames, brighter inside (coloured by the particles' temperature
	// ramp: ParticleSystem::Emission::ramp); 5: a smooth glow, no
	// structure at all (the plasma wake: luminous gas, not puffs)
	stage = std::clamp (stage, 0, 5);
	if (fireballTex[stage]) return fireballTex[stage];
	static const float inner[6][3] = { { 1.0f, 0.88f, 0.50f }, { 1.0f, 0.52f, 0.12f }, { 0.75f, 0.20f, 0.04f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } };
	static const float outer[6][3] = { { 1.0f, 0.62f, 0.20f }, { 0.90f, 0.28f, 0.04f }, { 0.40f, 0.06f, 0.02f }, { 1.0f, 1.0f, 1.0f }, { 0.45f, 0.45f, 0.45f }, { 1.0f, 1.0f, 1.0f } };
	static const double erode[6] = { 0.25, 0.45, 0.6, 0.0, 0.7, 0.0 }; // (the cooler, the more ragged)
	const int Q = 128, N = 2 * Q;
	auto hash = [](int x, int y, int k) {
		uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)k * 2246822519u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return ((h ^ (h >> 16)) & 0xffffff) / 16777215.0;
	};
	auto noise = [&](double x, double y, int k) {
		int ix = (int)std::floor (x), iy = (int)std::floor (y);
		double fx = x - ix, fy = y - iy;
		fx = fx * fx * (3.0 - 2.0 * fx), fy = fy * fy * (3.0 - 2.0 * fy);
		double a = hash (ix, iy, k), b = hash (ix + 1, iy, k), c = hash (ix, iy + 1, k), d = hash (ix + 1, iy + 1, k);
		return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
	};
	std::vector<uint8_t> px (N * N * 4);
	for (int y = 0; y < N; y++)
		for (int x = 0; x < N; x++) {
			int k = (y / Q) * 2 + (x / Q) + 4 * stage;
			double u = ((x % Q) + 0.5) / Q * 2.0 - 1.0, v = ((y % Q) + 0.5) / Q * 2.0 - 1.0;
			double r = sqrt (u*u + v*v);
			double f = 0.0, amp = 0.5, fr = 3.0;
			for (int o = 0; o < 4; o++, amp *= 0.5, fr *= 2.0) f += amp * noise ((u + 1.3 * k) * fr, (v - 0.7 * k) * fr, k * 7 + o);
			f /= 0.9375; // (0..1)
			double body = 1.0 - r * r;                       // (dense in the middle)
			double c = body - erode[stage] * (1.0 - f) - 0.08 * r;
			double alpha = std::clamp (c / 0.35, 0.0, 1.0);
			alpha = alpha * alpha * (3.0 - 2.0 * alpha);
			if (stage == 3) alpha = body * body * (0.8 + 0.2 * f);
			if (stage == 5) alpha = std::max (body, 0.0) * exp (-2.5 * r * r); // (Gaussian-like, zero at the rim)
			if (r >= 1.0) alpha = 0.0;
			double h = std::clamp (1.0 - r * 1.2 + (stage == 4 ? 0.6 : 0.3) * (f - 0.5), 0.0, 1.0); // (hotter inside; neutral flames: blotchy, darker billows)
			uint8_t *p = &px[(y * N + x) * 4];
			for (int j = 0; j < 3; j++) p[j] = (uint8_t)(255.0 * (outer[stage][j] + (inner[stage][j] - outer[stage][j]) * h));
			p[3] = (uint8_t)(255.0 * alpha);
		}
	fireballTex[stage] = gc->TexMgr()->CreateRGBA (N, N, px.data());
	return fireballTex[stage];
}

VkTexture *Scene::SparkTexture ()
{
	if (sparkTex) return sparkTex;
	const int Q = 16, N = 2 * Q;
	std::vector<uint8_t> px (N * N * 4);
	for (int y = 0; y < N; y++)
		for (int x = 0; x < N; x++) {
			double u = ((x % Q) + 0.5) / Q * 2.0 - 1.0, v = ((y % Q) + 0.5) / Q * 2.0 - 1.0;
			double r = sqrt (u*u + v*v);
			double alpha = exp (-r * r * 9.0);
			uint8_t *p = &px[(y * N + x) * 4];
			p[0] = 255, p[1] = (uint8_t)(255.0 * (0.75 + 0.25 * alpha)), p[2] = (uint8_t)(255.0 * (0.35 + 0.5 * alpha));
			p[3] = (uint8_t)(255.0 * alpha);
		}
	sparkTex = gc->TexMgr()->CreateRGBA (N, N, px.data());
	return sparkTex;
}

VkTexture *Scene::FragmentTexture ()
{
	if (fragTex) return fragTex;
	// a shard in each quadrant: an irregular polygon, sharp (one texel of
	// edge), lighter towards one corner (a lit face)
	const int Q = 32, N = 2 * Q;
	std::vector<uint8_t> px (N * N * 4, 0);
	std::mt19937 rng (1234);
	std::uniform_real_distribution<double> U (0.0, 1.0);
	for (int q = 0; q < 4; q++) {
		int nv = 5 + q % 3;
		std::vector<double> ang (nv), rad (nv);
		for (int k = 0; k < nv; k++) ang[k] = (k + 0.3 + 0.4 * U (rng)) / nv * 2.0 * PI, rad[k] = 0.45 + 0.45 * U (rng);
		int ox = (q & 1) * Q, oy = (q >> 1) * Q;
		for (int y = 0; y < Q; y++)
			for (int x = 0; x < Q; x++) {
				double u = (x + 0.5) / Q * 2.0 - 1.0, v = (y + 0.5) / Q * 2.0 - 1.0;
				double a = atan2 (v, u); if (a < 0.0) a += 2.0 * PI;
				double r = sqrt (u*u + v*v);
				// (the polygon's edge in this direction)
				int k = 0;
				while (k + 1 < nv && ang[k + 1] < a) k++;
				int k0 = a < ang[0] ? nv - 1 : k, k1 = (k0 + 1) % nv;
				double a0 = ang[k0], a1 = ang[k1] + (k1 == 0 ? 2.0 * PI : 0.0), aa = a < a0 ? a + 2.0 * PI : a;
				double f = (aa - a0) / std::max (a1 - a0, 1e-6), edge = rad[k0] + (rad[k1] - rad[k0]) * f;
				double alpha = std::clamp ((edge - r) * Q * 0.5 + 0.5, 0.0, 1.0);
				uint8_t *p = &px[((oy + y) * N + ox + x) * 4];
				uint8_t c = (uint8_t)(255.0 * (0.75 + 0.25 * std::clamp (0.5 - 0.35 * (u + v), 0.0, 1.0)));
				p[0] = p[1] = p[2] = c, p[3] = (uint8_t)(255.0 * alpha);
			}
	}
	fragTex = gc->TexMgr()->CreateRGBA (N, N, px.data());
	return fragTex;
}

// ======================================================================
// Visuals

VObject *Scene::GetVisual (OBJHANDLE hObj)
{
	auto it = visuals.find (hObj);
	return it != visuals.end() ? it->second.get() : nullptr;
}

std::unique_ptr<VVessel> Scene::MakeVessel (OBJHANDLE h)
{
	// (all at once in flight - a stage let go, a payload - and for the
	// cockpit it is seen from)
	const bool some = shown && !warmingUp && !vkc::FixedFrames () && oapiGetPause () && !(oapiCameraInternal () && h == oapiCameraTarget ());
	if (making && makingOf != h) {
		if (some) return nullptr; // (one after the other)
		return std::make_unique<VVessel> (h, this);
	}
	if (!making) {
		if (!some) return std::make_unique<VVessel> (h, this);
		making = std::make_unique<VVessel> (h, this, true), makingOf = h;
	}
	if (!making->MakeMeshes (some)) return nullptr;
	makingOf = nullptr;
	return std::move (making);
}

void Scene::ForgetLeaving (OBJHANDLE hObj)
{
	leaving.erase (std::remove_if (leaving.begin (), leaving.end (), [&](const auto &l) { return l.first == hObj; }), leaving.end ());
}

void Scene::DeleteVisual (OBJHANDLE hObj, bool later)
{
	ForgetLeaving (hObj);
	if (makingOf == hObj) making.reset (), makingOf = nullptr;
	auto it = visuals.find (hObj);
	if (it == visuals.end()) return;
	gc->UnregisterVisObject (hObj);
	if (later) leaving.emplace_back (hObj, std::move (it->second));
	visuals.erase (it);
	OrderVisuals ();
}

void Scene::OrderVisuals ()
{
	std::unordered_map<OBJHANDLE, size_t> rank;
	DWORD n = oapiGetObjectCount (), nd = oapiGetDebrisCount ();
	for (DWORD i = 0; i < n; i++) rank[oapiGetObjectByIndex (i)] = i;
	for (DWORD i = 0; i < nd; i++) rank.emplace (oapiGetDebrisByIndex (i), (size_t)n + i);
	visualOrder.clear ();
	for (auto &it : visuals) visualOrder.push_back (&it);
	auto r = [&](const VisualEntry *e) { auto k = rank.find (e->first); return k != rank.end () ? k->second : SIZE_MAX; };
	std::stable_sort (visualOrder.begin (), visualOrder.end (), [&](const VisualEntry *a, const VisualEntry *b) { return r (a) < r (b); });
}

void Scene::Update ()
{
	UpdateCamera ();
	// (at another ship far away, by the camera's target: in fast time the
	// camera itself goes as far in a frame)
	const OBJHANDLE target = oapiCameraTarget ();
	jumped = target != updateTarget && updateTarget && length (camPos - updatePos) > 1e6;
	updateTarget = target;
	updatePos = camPos;
	madeOne = jumped; // (much is new already: the base there a frame later)

	DWORD n = oapiGetObjectCount();
	// what the planets with ships near their ground hold (cities, plants,
	// the bases' levelled ground), read by a thread one after the other: a
	// switch to such a ship had waited for it, 90 ms and more on Earth
	if (updates++ % 30 == 0)
		for (DWORD i = 0; i < n; i++) {
			OBJHANDLE h = oapiGetObjectByIndex (i);
			if (oapiGetObjectType (h) != OBJTP_VESSEL) continue;
			VESSEL *v = oapiGetVesselInterface (h);
			OBJHANDLE body = v ? v->GetSurfaceRef () : nullptr;
			if (body && oapiGetObjectType (body) == OBJTP_PLANET && v->GetAltitude () < 100e3 && !oapiScatterReady (body)) break;
		}
	bool wantMaking = false;
	for (DWORD i = 0; i < n; i++) {
		OBJHANDLE h = oapiGetObjectByIndex (i);
		int type = oapiGetObjectType (h);
		bool want, far = false;
		if (type == OBJTP_PLANET || type == OBJTP_STAR) {
			want = true;
		} else if (type == OBJTP_VESSEL) {
			VECTOR3 p;
			oapiGetGlobalPos (h, &p);
			double range = std::max (VESSEL_VIS_MIN, oapiGetSize (h) * VESSEL_VIS_RANGE);
			double d = length (p - camPos);
			bool have = visuals.count (h) != 0;
			want = have ? d < range * 1.2 || h == oapiGetFocusObject () : d < range, far = d > 2e3 && h != oapiCameraTarget (); // hysteresis (the ship flown: kept while its pilot looks at the world map)
		} else {
			want = false;
		}
		bool have = visuals.count (h) != 0;
		if (want && !have) {
			ForgetLeaving (h); // (it gives the vertices it moved back to the ship's meshes)
			std::unique_ptr<VObject> vo;
			if (type == OBJTP_VESSEL) {
				if (far && madeOne && !MakeNow ()) continue; // (a dot in the distance: one a frame, after what is near)
				vo = MakeVessel (h);
				if (!vo) { wantMaking |= h == makingOf; continue; }
				madeOne = true; // (up to 22 ms: the base about it from the next frame on)
			}
			else vo = std::make_unique<VPlanet> (h, this, type == OBJTP_STAR);
			VObject *raw = vo.get();
			visuals[h] = std::move (vo);
			gc->RegisterVisObject (h, (VISHANDLE)raw);
		} else if (!want && have) {
			DeleteVisual (h, !MakeNow ());
		}
	}
	if (making && !wantMaking) making.reset (), makingOf = nullptr; // (gone, or out of range)
	if (!leaving.empty () && (MakeNow () || (!madeOne && Elapsed () < 0.01) || ++leftFor > 30)) leaving.pop_back (), leftFor = 0;

	// pieces of debris near the camera (not in the object list; handles of
	// deleted pieces may be reused: told apart by their serial numbers)
	std::set<OBJHANDLE> debris;
	std::vector<VDebris*> made; // (new pieces: their geometry made together, below)
	DWORD nd = oapiGetDebrisCount();
	for (DWORD i = 0; i < nd; i++) {
		OBJHANDLE h = oapiGetDebrisByIndex (i);
		DEBRISINFO info;
		if (!oapiGetDebrisInfo (h, &info)) continue;
		debris.insert (h);
		VECTOR3 p;
		oapiGetGlobalPos (h, &p);
		double range = std::max (VESSEL_VIS_MIN, info.size * VESSEL_VIS_RANGE);
		auto it = visuals.find (h);
		VDebris *vd = it != visuals.end() ? dynamic_cast<VDebris*>(it->second.get()) : nullptr;
		if (vd && vd->Serial() != info.serial) visuals.erase (it), vd = nullptr;
		double d = length (p - camPos);
		bool want = (vd ? d < range * 1.2 : d < range) && !(info.flags & DEBRIS_FAR);
		if (want && !vd) {
			auto nd = std::make_unique<VDebris> (h, this, info.serial, true);
			made.push_back (nd.get ());
			visuals[h] = std::move (nd);
		}
		else if (!want && vd) visuals.erase (h);
	}
	// the new pieces' geometry (the fracture's cut through their triangles,
	// its walls: 50-150 ms each, ten in a crash's break-up made one after
	// another took a second of a frame) on threads of their own while the
	// other visuals update (the vessel they broke off cuts its own triangles
	// meanwhile), their meshes made before the first of them updates
	//
	// Where the vessel's skin is known (TornMap) nothing of the core is
	// needed for it: they are made beside the frames, like what the break
	// changes on the vessel, and until all of it is ready (a few frames) the
	// vessel is shown as before its break. No frame waits for them
	std::vector<std::future<void>> jobs;
	if (!made.empty ()) fracture::CutTriangles (); // (its setting read once, here)
	std::map<OBJHANDLE, uint32_t> change; // (by vessel broken now)
	for (auto &it : visuals)
		if (VVessel *vv = dynamic_cast<VVessel*>(it.second.get ())) {
			const uint32_t c = vv->FollowBreak ();
			if (!vv->Shows (c)) change[it.first] = c;
		}
	for (VDebris *d : made) {
		d->WarmSource ();
		auto c = change.find (d->Source ());
		if (c != change.end ()) d->with = c->second;
		if (d->Free ()) d->Start ();
	}
	made.clear (); // (from here: those to be shown now)
	std::map<OBJHANDLE, std::vector<VDebris*>> broken; // (by vessel: its pieces not shown yet)
	for (auto &it : visuals)
		if (VDebris *d = dynamic_cast<VDebris*>(it.second.get ()))
			if (d->Pending () && debris.count (it.first)) broken[d->Source ()].push_back (d);
	for (auto &it : visuals)
		if (VVessel *vv = dynamic_cast<VVessel*>(it.second.get ()))
			if (vv->BreakReady ()) {
				bool ready = true;
				auto b = broken.find (it.first);
				if (b != broken.end ())
					for (VDebris *d : b->second)
						if (d->Free () && d->with <= vv->BreaksShown () + 1) ready &= d->Ready ();
				if (ready) vv->ShowBreak ();
			}
	for (auto &b : broken) {
		VVessel *vv = b.first ? dynamic_cast<VVessel*>(GetVisual (b.first)) : nullptr;
		for (VDebris *d : b.second)
			if (!d->Free () || (d->Ready () && (!vv || vv->Shows (d->with)))) made.push_back (d);
	}
	for (VDebris *d : made) if (!d->Started ()) jobs.push_back (std::async (std::launch::async, [d] { d->Build (); }));
	bool joined = made.empty ();
	auto join = [&] () {
		if (joined) return;
		joined = true;
		for (auto &j : jobs) j.get ();
		for (VDebris *d : made) d->Finish ();
	};
	for (auto it = visuals.begin(); it != visuals.end(); ) {
		if (dynamic_cast<VDebris*>(it->second.get()) && !debris.count (it->first)) it = visuals.erase (it);
		else ++it;
	}
	OrderVisuals ();

	for (auto &it : Visuals ()) {
		if (!joined && std::find (made.begin (), made.end (), it.second.get ()) != made.end ()) join ();
		it.second->Update();
	}
	join ();
	if (crashFires) crashFires->Update (this); // (after the debris: a fireball registers its fire)

	// the sea field's slopes for the frame to come (UploadOcean, after the
	// depth prepass) on its thread from here: the camera and the sim time
	// are this frame's
	if (OBJHANDLE hp = oapiCameraProxyGbody ())
		if (VObject *pv = GetVisual (hp))
			if (Atmosphere *a = pv->GetAtmosphere ()) a->StartOcean (camPos);
}

// ======================================================================
// Camera

bool Scene::DetectCameraCut ()
{
	// (the global frame moves with the Sun's planets - a km a frame for one
	// near Earth - so the camera is followed relative to its target: a cut
	// is a change of target or mode, a jump off its course relative to the
	// target, or a sudden turn: e.g. to a wreck as its vessel breaks up and
	// back. History kept through one reprojects the old view as ghosts.)
	OBJHANDLE tgt = oapiCameraTarget ();
	int mode = oapiCameraMode ();
	bool inside = oapiCameraInternal ();
	nearPlane = inside ? 0.05 : 0.1;                         // (a head that moves about a cabin comes close to its walls)
	VECTOR3 tp{};
	if (tgt) oapiGetGlobalPos (tgt, &tp);
	VECTOR3 rel = camPos - tp;
	VECTOR3 fwd = { camRot.m13, camRot.m23, camRot.m33 };
	bool cut = !havePrev || !cut_.valid || tgt != cut_.target || mode != cut_.mode || inside != cut_.inside;
	if (!cut) {
		// (on its course: as it moved last frame, relative to the target)
		VECTOR3 pred = cut_.rel + (cut_.have2 ? cut_.rel - cut_.rel2 : VECTOR3{0, 0, 0});
		double tol = std::max (20.0, 0.25 * std::max (length (rel), length (cut_.rel)));
		if (length (rel - pred) > tol) cut = true;
		else if (dotp (fwd, cut_.fwd) < cos (35.0 * RAD)) cut = true; // (a turn of more than 35 deg in a frame)
	}
	cut_.rel2 = cut_.rel, cut_.have2 = cut_.valid && !cut;
	cut_.rel = rel, cut_.fwd = fwd, cut_.target = tgt, cut_.mode = mode, cut_.inside = inside, cut_.valid = true;
	static const bool logCuts = getenv ("ORBITER_VK_CUT_LOG") != nullptr;
	if (cut && logCuts) oapiWriteLogV ("VulkanClient: camera cut at frame %llu", (unsigned long long)frameNo);
	return cut;
}

void Scene::Jolt (OBJHANDLE body, const VECTOR3 &gpos, double strength, double R)
{
	// (PLAN.md section 3: amplitude by M_p^(1/3) / d^2 - about 0.7 deg at
	// 200 m for 7 t, 2 deg at most - none beyond 10 R; it arrives with the
	// sound, d / c after the flash (c: the speed of sound in the air there,
	// 340 m/s where there is none), and lasts 0.4 s. Kept in the body's
	// frame: the global frame moves a kilometre a step with the planet)
	JoltEvent j{};
	j.body = body;
	j.c = oapiGetSoundSpeed (body, &gpos);
	if (!(j.c > 0.0)) j.c = 340.0;
	oapiGlobalToLocal (body, &gpos, &j.lpos);
	j.t0 = oapiGetSimTime (), j.strength = strength, j.R = R, j.tStart = -1.0, j.amp = 0.0;
	j.phase = fmod (length (gpos), 6.28);
	jolts.push_back (j);
	static const bool joltLog = getenv ("ORBITER_VK_JOLT_LOG") != nullptr;
	if (joltLog) oapiWriteLogV ("VulkanClient: jolt registered at %.3f (R %.0f m, strength %.1f)", j.t0, R, strength);
}

std::string Scene::AntiAliasingName () const
{
	if (ctx->sceneSamples != VK_SAMPLE_COUNT_1_BIT) return "msaa" + std::to_string ((int)ctx->sceneSamples);
	return !taaEnabled ? "off" : useFsr ? (fsr && fsr->IsFsr4 () ? "fsr4" : "fsr3") : "taa";
}

void Scene::OnTimeJump ()
{
	// (the camera relative to its target may not change: not seen as a cut,
	// the reflections, traced light and anti-aliasing kept a few frames of
	// the old lighting)
	frameState.MarkDiscontinuity ();
	cut_.valid = false;
	if (vclouds) vclouds->InvalidateHistory ();
}

void Scene::UpdateCamera ()
{
	oapiCameraGlobalPos (&camPos);
	oapiCameraRotationMatrix (&camRot);
	// ORBITER_VK_SKY_LOOK=l,b: the view turned to Galactic longitude l,
	// latitude b [deg], Galactic north up (for tests of the sky)
	if (const char *e = getenv ("ORBITER_VK_SKY_LOOK")) {
		double l, b;
		if (sscanf (e, "%lf,%lf", &l, &b) == 2) {
			double G[3][3];
			galactic::EclipticToGalactic (G);
			auto toEcl = [&](double x, double y, double z) {
				return _V(G[0][0] * x + G[1][0] * y + G[2][0] * z, G[0][1] * x + G[1][1] * y + G[2][1] * z, G[0][2] * x + G[1][2] * y + G[2][2] * z);
			};
			l *= RAD, b *= RAD;
			VECTOR3 f = toEcl (cos (b) * cos (l), cos (b) * sin (l), sin (b));
			VECTOR3 n = toEcl (0, 0, 1);
			VECTOR3 u = unit (n - f * dotp (n, f));
			VECTOR3 r = crossp (u, f);
			camRot = _M(r.x, u.x, f.x, r.y, u.y, f.y, r.z, u.z, f.z);
		}
	}
	// in the cockpit the camera sits in the ship as it is drawn, with its
	// tremble (VObject::Update); the pilot's head on its spring is the core's
	// (HeadSpring.h). Any view jolted by the thud of an explosion near it (Jolt:
	// a damped shake of some tenths of a second when its sound arrives).
	// ORBITER_VK_SHAKE scales the head's motion and the jolts (0: off)
	{
		const double scale = vkc::Gfx ().cameraShake;
		oapiSetHeadMotion (scale);
		VECTOR3 shift, tgt;
		MATRIX3 rot;
		if (oapiCameraInternal () && oapiGetVesselRumble (oapiCameraTarget (), &shift, &rot)) {
			oapiGetGlobalPos (oapiCameraTarget (), &tgt);
			camPos = tgt + shift + mul (rot, camPos - tgt), camRot = mul (rot, camRot);
		}
		double p = 0.0, r = 0.0, y = 0.0;
		auto clampA = [](double x) { return std::clamp (x, -2.0 * RAD, 2.0 * RAD); };
		if (!jolts.empty ()) {
			double simt = oapiGetSimTime ();
			static const bool joltLog = getenv ("ORBITER_VK_JOLT_LOG") != nullptr;
			double jp = 0.0, jr = 0.0;
			const double dur = 0.4;
			for (auto it = jolts.begin (); it != jolts.end (); ) {
				if (simt < it->t0 || simt - it->t0 > 60.0) { it = jolts.erase (it); continue; } // (the time went back; or long gone)
				if (it->tStart < 0.0) {
					// on its way: arrived when the sound has come as far as the camera is now
					VECTOR3 g;
					oapiLocalToGlobal (it->body, &it->lpos, &g);
					double d = std::max (length (g - camPos), 1.0);
					if (simt - it->t0 < d / it->c) { ++it; continue; }
					it->tStart = it->t0 + d / it->c;
					it->amp = std::min (2.0, 2333.0 * it->strength / (d * d)) * std::clamp ((10.0 * it->R - d) / (3.0 * it->R), 0.0, 1.0) * RAD;
					if (joltLog) oapiWriteLogV ("VulkanClient: jolt arrived at %.3f from %.0f m: %.2f deg", it->tStart, d, it->amp * DEG);
				}
				double tau = simt - it->tStart;
				if (tau > dur || it->amp < 0.02 * RAD) { it = jolts.erase (it); continue; }
				if (tau >= 0.0) {
					// (a few quick shakes dying away: the first the hardest)
					double env = exp (-tau / 0.15) * (1.0 - tau / dur);
					jp += it->amp * env * sin (2.0 * PI * 7.0 * tau + it->phase);
					jr += 0.45 * it->amp * env * sin (2.0 * PI * 5.0 * tau + 0.7 + it->phase);
				}
				++it;
			}
			if (scale > 0.0 && oapiGetTimeAcceleration () <= 2.0) {
				p = clampA (p + scale * jp), r = clampA (r + scale * jr), y = clampA (y + 0.3 * scale * jr);
				if (joltLog && (jp != 0.0 || jr != 0.0)) oapiWriteLogV ("VulkanClient: jolt at %.3f: pitch %.3f deg roll %.3f deg", simt, jp * DEG, jr * DEG);
			}
		}
		if (p != 0.0 || r != 0.0 || y != 0.0) {
			double cp = cos (p), sp = sin (p), cr = cos (r), sr = sin (r), cy = cos (y), sy = sin (y);
			MATRIX3 Rx = { 1, 0, 0,  0, cp, -sp,  0, sp, cp };
			MATRIX3 Ry = { cy, 0, sy,  0, 1, 0,  -sy, 0, cy };
			MATRIX3 Rz = { cr, -sr, 0,  sr, cr, 0,  0, 0, 1 };
			camRot = mul (camRot, mul (Ry, mul (Rx, Rz)));
		}
	}
	// view = transpose(camRot): global direction -> camera frame
	MATRIX3 vt = {
		camRot.m11, camRot.m21, camRot.m31,
		camRot.m12, camRot.m22, camRot.m32,
		camRot.m13, camRot.m23, camRot.m33
	};
	view = Mat4::FromRotTrans (vt, _V(0, 0, 0));
	frameState.Advance (camPos, camRot);
	{
		// the global frame's origin moved (deep space, another star system:
		// Orbiter::UpdateOrigin): the last frame's positions kept in it into
		// the new one (the motion vectors)
		const vkframe::Snapshot &n = frameState.Now (), &p = frameState.Prev ();
		VECTOR3 dO = n.origin - p.origin;
		if (p.valid && (dO.x != 0.0 || dO.y != 0.0 || dO.z != 0.0)) {
			prevCamPos -= dO;
			for (auto &it : Visuals ()) it.second->ShiftPrev (dO);
			vkframe::Carry c = frameState.FrameCarry ();
			// (a trip at a high time warp moves it every frame: the first of them)
			if (!originMoved) oapiWriteLogV ("VulkanClient: global frame's origin moved %.6g m: the carry's shift %.6g m (camera's move in G as read %.6g m), |T| %.6g m",
				length (dO), length (c.shift), length (n.cam - p.cam), c.dist);
			originMoved = true;
		} else originMoved = false;
	}

	VkExtent2D ext = ctx->RenderExtent();
	viewW = std::max (1u, ext.width);
	viewH = std::max (1u, ext.height);
	tanAperture = tan (oapiCameraAperture());
	double fy = 1.0 / tanAperture;
	double fx = fy * viewH / viewW;

	// view (x right, y up, z forward) -> Vulkan clip (y down, reversed z, infinite far plane)
	memset (proj, 0, sizeof(proj));
	proj[0] = (float)fx;
	proj[5] = (float)-fy;
	proj[11] = 1.0f;               // w = z
	proj[14] = (float)nearPlane;   // z = near  ->  depth = near / z
	UpdateRelativity ();
}

void Scene::UpdateRelativity ()
{
	const double C = 299792458.0;
	static const bool off = getenv ("ORBITER_VK_RELVIEW") && !atoi (getenv ("ORBITER_VK_RELVIEW"));
	static const char *forced = getenv ("ORBITER_VK_RELVIEW_BETA");
	relOn = false, relBeta = _V(0, 0, 0), camVel = _V(0, 0, 0), relSelf = nullptr, relSelfRad = 0.0;
	if (off) return;
	OBJHANDLE tgt = oapiCameraTarget ();
	if (forced) {
		double b[3];
		int n = sscanf (forced, "%lf,%lf,%lf", b, b + 1, b + 2);
		if (n == 3) relBeta = _V(b[0], b[1], b[2]);
		else if (n >= 1) relBeta = _V(camRot.m13, camRot.m23, camRot.m33) * b[0];
	} else if (tgt) {
		VECTOR3 v;
		oapiGetGlobalVel (tgt, &v);
		relBeta = v / C;
	}
	double b = length (relBeta);
	if (b >= 0.999999) relBeta *= 0.999999 / b, b = 0.999999;
	camVel = relBeta * C;
	if (b < REL_VIEW_BETA) { relBeta = _V(0, 0, 0); return; }
	relOn = true;
	if (tgt && oapiGetObjectType (tgt) == OBJTP_VESSEL) {
		// (all of it: a vessel's size is its author's number, its meshes may
		// reach farther; the DG-V's fin tips did, and were drawn aberrated,
		// metres away from the rest of the fins)
		VObject *vo = GetVisual (tgt);
		relSelf = tgt, relSelfRad = std::max (1.2 * oapiGetSize (tgt), vo ? 1.05 * vo->Reach () : 0.0);
	}
}

VECTOR3 Scene::AberratedDir (const VECTOR3 &n) const
{
	double g = 1.0 / std::sqrt (1.0 - dotp (relBeta, relBeta)), nb = dotp (n, relBeta);
	return unit ((n + relBeta * (g * g / (g + 1.0) * nb + g)) / (g * (1.0 + nb)));
}

VkImageView Scene::PrepassView () const
{
	return ao ? ao->PrepassView () : VK_NULL_HANDLE;
}

void Scene::RelSelfView (float out[4]) const
{
	out[0] = out[1] = out[2] = out[3] = 0.0f;
	if (!relOn || !relSelf) return;
	VECTOR3 sp;
	oapiGetGlobalPos (relSelf, &sp);
	VECTOR3 o = view.TransformPoint (sp - camPos);
	for (int k = 0; k < 3; k++) out[k] = (float)o.data[k];
	out[3] = (float)relSelfRad;
}

namespace {
	// The Doppler shift of a linear RGB colour: as Shaders/doppler.glsl (the
	// same model and constants: reflectance from the channels, interpolated,
	// times a blackbody of the Sun's temperature; Gaussian camera channels)
	void DopplerShiftRGB (const double rgb[3], double D, double out[3])
	{
		const int N = 16;
		const double L0 = 380.0, L1 = 720.0, TSUN = 5772.0;
		auto planck = [](double l, double T) {
			double um = l * 1e-3, x = std::min (14387.77 / (um * T), 80.0);
			return 1.0 / (um * um * um * um * um * (std::exp (x) - 1.0));
		};
		auto filter = [](double l, double f[3]) {
			const double c[3] = { 600.0, 545.0, 455.0 }, w[3] = { 45.0, 40.0, 35.0 };
			for (int i = 0; i < 3; i++) { double d = (l - c[i]) / w[i]; f[i] = std::exp (-0.5 * d * d); }
		};
		auto basis = [](double l, double h[3]) {
			h[0] = h[1] = h[2] = 0.0;
			if (l >= 600.0) h[0] = 1.0;
			else if (l <= 455.0) h[2] = 1.0;
			else if (l >= 545.0) { double t = (l - 545.0) / 55.0; h[0] = t, h[1] = 1.0 - t; }
			else { double t = (l - 455.0) / 90.0; h[1] = t, h[2] = 1.0 - t; }
		};
		auto response = [&](double d, double M[3][3]) {
			for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) M[i][j] = 0.0;
			for (int k = 0; k < N; k++) {
				double l = L0 + (L1 - L0) / N * (k + 0.5), f[3], h[3];
				filter (l, f), basis (l * d, h);
				double B = planck (l, TSUN * d);
				for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) M[i][j] += f[i] * h[j] * B;
			}
		};
		double M1[3][3], MD[3][3];
		response (1.0, M1), response (D, MD);
		// the reflectance whose colour at rest is rgb (Cramer's rule)
		auto det = [](const double m[3][3]) {
			return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
			     - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
			     + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
		};
		double d0 = det (M1), rho[3];
		for (int j = 0; j < 3; j++) {
			double m[3][3];
			for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) m[i][k] = k == j ? rgb[i] : M1[i][k];
			rho[j] = std::max (det (m) / d0, 0.0);
		}
		for (int i = 0; i < 3; i++) out[i] = std::max (0.0, MD[i][0] * rho[0] + MD[i][1] * rho[1] + MD[i][2] * rho[2]);
	}
}

VECTOR3 Scene::RelApparentView (const VECTOR3 &p) const
{
	if (!relOn) return p;
	VECTOR3 b = RelBetaView ();
	double r = length (p), b2 = dotp (b, b);
	if (r <= 0.0 || b2 <= 0.0) return p;
	VECTOR3 n = p / r;
	double g = 1.0 / std::sqrt (1.0 - b2), nb = dotp (n, b);
	VECTOR3 a = (n + b * (g * g / (g + 1.0) * nb + g)) / (g * (1.0 + nb)); // (as relativity.glsl's RelAberrate)
	return a * (r * g * (1.0 + nb));
}

void Scene::StarDiscRGB (double teff, float rgb[3])
{
	// (a black body at T is the Sun's spectrum seen at Doppler factor T / T_sun)
	double one[3] = { 1.0, 1.0, 1.0 }, c[3];
	DopplerShiftRGB (one, teff / 5772.0, c);
	for (int k = 0; k < 3; k++) rgb[k] = (float)c[k];
}

void Scene::StarTint (double teff, float f[3], double share)
{
	struct Key { double t, c[3]; };
	static const Key KEYS[] = {
		{ 2400.0, { 1.00, 0.32, 0.07 } }, { 3000.0, { 1.00, 0.38, 0.09 } }, { 3600.0, { 1.00, 0.46, 0.12 } }, { 4300.0, { 1.00, 0.60, 0.22 } },
		{ 5100.0, { 1.00, 0.71, 0.36 } }, { 5772.0, { 1.00, 0.81, 0.52 } }, { 6600.0, { 1.00, 0.95, 0.85 } }, { 7600.0, { 0.92, 0.96, 1.00 } },
		{ 10000.0, { 0.68, 0.79, 1.00 } }, { 20000.0, { 0.44, 0.62, 1.00 } }, { 40000.0, { 0.36, 0.50, 1.00 } } };
	const int N = (int)(sizeof(KEYS) / sizeof(KEYS[0]));
	const double lt = std::log (std::clamp (teff, KEYS[0].t, KEYS[N - 1].t));
	int k = 0;
	while (k < N - 2 && lt > std::log (KEYS[k + 1].t)) k++;
	const double u = (lt - std::log (KEYS[k].t)) / (std::log (KEYS[k + 1].t) - std::log (KEYS[k].t));
	auto lum = [](const double *c) { return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]; };
	float p[3];
	StarDiscRGB (teff, p);
	double c[3], q[3] = { p[0], p[1], p[2] };
	for (int i = 0; i < 3; i++) c[i] = KEYS[k].c[i] + u * (KEYS[k + 1].c[i] - KEYS[k].c[i]);
	const double lc = std::max (lum (c), 1e-9), lq = std::max (lum (q), 1e-9);
	for (int i = 0; i < 3; i++) f[i] = (float)(1.0 + share * (c[i] / lc * lq / std::max (q[i], 1e-9) - 1.0));
}

void Scene::StarLightRGB (double teff, float rgb[3])
{
	// (half way to the colour of its disc, but none near the Sun's kind:
	// daylight is white)
	StarDiscRGB (teff, rgb);
	const double off = std::fabs (std::log2 (std::max (teff, 1.0) / 5772.0));
	float f[3];
	StarTint (teff, f, 0.5 * std::clamp ((off - 0.1) / 0.3, 0.0, 1.0));
	for (int i = 0; i < 3; i++) rgb[i] *= f[i];
}

void Scene::UpdateLens ()
{
	// the nearest black hole whose lens shows: its Einstein ring (sqrt (4M/r)
	// for the sky far behind it) wider than two pixels
	lensOn = false, lensDonor = nullptr;
	if (!lens || !galaxy || !skySettings.milkyWay) return;
	const double C = 299792458.0;
	OBJHANDLE best = nullptr;
	BLACKHOLEINFO bi{}, b{};
	double bestR = 0.0;
	double pix = 2.0 / (ProjX () * std::max (1.0, (double)ctx->RenderExtent ().width)); // [rad]
	for (DWORD i = 0; i < oapiGetGbodyCount (); i++) {
		OBJHANDLE h = oapiGetGbodyByIndex (i);
		if (oapiGetObjectType (h) != OBJTP_BLACKHOLE || !oapiGetBlackHoleInfo (h, &b)) continue;
		VECTOR3 hp;
		oapiGetGlobalPos (h, &hp);
		double r = length (camPos - hp) / b.M;
		double thE = std::sqrt (4.0 / r);
		if (thE < 2.0 * pix) continue;
		// (and only where it shows: in the view, or so near it that the sky
		// is bent visibly, within LENS_VIEW_MARGIN rings, where the deflection
		// thE^2 / beta is still a tenth of a ring. In a narrow view the ring
		// of a hole far away passed the size test from anywhere in the sky
		// (Nyx, 24.5 pc: below 0.45 deg aperture at 1080 lines) and the lens
		// took over the view: a white sky (its trace from 5e9 M out
		// overflowed the float, kerr.glsl KerrR, since made safe))
		if (thE < LENS_VIEW_ALWAYS) {
			VECTOR3 dv = unit (view.TransformPoint (hp - camPos));
			double off = std::acos (std::clamp (dv.z, -1.0, 1.0)); // (from the view's axis)
			double half = std::atan (std::sqrt (1.0 / (ProjX () * ProjX ()) + 1.0 / (ProjY () * ProjY ()))); // (to its corners)
			if (off > half + LENS_VIEW_MARGIN * thE) continue;
		}
		if (!best || r < bestR) best = h, bestR = r, bi = b;
	}
	if (!best) return;

	BlackHoleLens::Frame f;
	kerr::Hole K (1.0, bi.a / bi.M);
	VECTOR3 hp, hv;
	oapiGetGlobalPos (best, &hp);
	oapiGetGlobalVel (best, &hv);
	VECTOR3 rc = (camPos - hp) / bi.M;
	f.cam[0] = dotp (rc, bi.ex), f.cam[1] = dotp (rc, bi.ey), f.cam[2] = dotp (rc, bi.axis);
	f.a = K.a;
	// the camera moves with its target (relative to the hole); else at
	// rest in the coordinates; where neither can be, falling with the
	// slicing's normal observer
	double u[4];
	bool ok = false;
	OBJHANDLE tgt = oapiCameraTarget ();
	VECTOR3 v = _V(0, 0, 0);
	if (tgt) {
		oapiGetGlobalVel (tgt, &v);
		v = (v - hv) / C;
	}
	double V[3] = { dotp (v, bi.ex), dotp (v, bi.ey), dotp (v, bi.axis) };
	ok = K.CoordinateVelocity (f.cam, V, u);
	if (!ok) K.NormalObserver (f.cam, u);
	K.BoostFrame (f.cam, u, f.e);
	// view -> global (camRot) -> Kerr; Kerr -> global -> Galactic
	VECTOR3 ax[3] = { bi.ex, bi.ey, bi.axis };
	double G[3][3];
	galactic::EclipticToGalactic (G);
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) {
			f.v2k[i][j] = ax[i].x * camRot.data[j] + ax[i].y * camRot.data[3 + j] + ax[i].z * camRot.data[6 + j];
			f.k2g[i][j] = G[i][0] * ax[j].x + G[i][1] * ax[j].y + G[i][2] * ax[j].z;
		}
	f.rh = K.Horizon (), f.rm = K.InnerHorizon (), f.rph = K.PhotonOrbit (true);
	f.inside = K.R (f.cam) < f.rh;
	f.fx = ProjX (), f.fy = ProjY ();
	f.jitter[0] = jitterPixels[0], f.jitter[1] = jitterPixels[1];
	// the hole's frame relative to the cosmic background: the barycentre's
	// 369.82 km/s towards l 264.021, b 48.253 and the hole's velocity
	{
		const double DEG = 3.14159265358979323846 / 180.0;
		double l = 264.021 * DEG, bb = 48.253 * DEG;
		double Vg[3] = { std::cos (bb) * std::cos (l) * 369.82e3 / C, std::cos (bb) * std::sin (l) * 369.82e3 / C, std::sin (bb) * 369.82e3 / C };
		double hg[3];
		VECTOR3 hb = hv / C;
		for (int i = 0; i < 3; i++) hg[i] = G[i][0] * hb.x + G[i][1] * hb.y + G[i][2] * hb.z;
		double v2 = Vg[0] * Vg[0] + Vg[1] * Vg[1] + Vg[2] * Vg[2], gV = 1.0 / std::sqrt (1.0 - v2);
		double Vv = Vg[0] * hg[0] + Vg[1] * hg[1] + Vg[2] * hg[2];
		for (int i = 0; i < 3; i++) f.betaBg[i] = (Vg[i] + hg[i] / gV + Vg[i] * (gV / (1.0 + gV) * Vv)) / (1.0 + Vv);
	}
	const char *ce = getenv ("ORBITER_VK_SKY_COSMIC");
	f.cosmic = !ce || atoi (ce) != 0;
	f.stars = starField && skySettings.stars;
	lensDisc = bi.discRate > 0.0;
	ObservedPos (best, lensPos); // (drawn objects bent about where it is seen)
	lensM = bi.M;
	if (bi.discRate > 0.0) {
		f.discTK = bi.discTempScale, f.discIn = bi.isco / bi.M, f.discOut = bi.discOuter / bi.M;
		f.glowRim = bi.discGlow > 0.0 ? f.discOut : 0.0, f.glow = 0.25 * bi.discGlow;
		f.jets = bi.jets, f.jetLength = bi.jetLength / bi.M;
		// (the disc seen out to where it glows: beyond, cool and thin, the sky through it)
		const double DISC_T_MIN = 3000.0; // [K] (cooler: dark in visible light; it would hide the sky behind)
		for (double r = 1.5 * f.discIn; r < f.discOut; r *= 1.02)
			if (bi.discTempScale * std::pow (K.DiscFluxShape (r), 0.25) < DISC_T_MIN) { f.discOut = r; break; }
		f.time = oapiGetSimTime () * C / bi.M;
		// (a donor star: its stream to the disc's rim, where it strikes the
		// hot spot; the inner Lagrange point by Eggleton's Roche lobe)
		if (bi.donor) {
			VECTOR3 dp;
			oapiGetGlobalPos (bi.donor, &dp);
			VECTOR3 r = (dp - hp) / bi.M;
			double x = dotp (r, bi.ex), y = dotp (r, bi.ey);
			double q = oapiGetMass (bi.donor) / bi.mass, q3 = std::cbrt (q), q23 = q3 * q3;
			double rl = 0.49 * q23 / (0.6 * q23 + std::log1p (q3));
			f.streamA = std::sqrt (x * x + y * y);
			f.streamPhi = std::atan2 (y, x);
			f.streamL1 = f.streamA * (1.0 - rl);
			f.streamHot = bi.discOuter / bi.M;
			// (its body: drawn in the lensed sky too, for its images about the
			// hole, behind its gas)
			f.donorPos[0] = x, f.donorPos[1] = y, f.donorPos[2] = dotp (r, bi.axis);
			{
				// (its orbit's angular velocity [rad/M]: the trace sees it, and
				// its stream, where they were when the light left)
				VECTOR3 dv;
				oapiGetGlobalVel (bi.donor, &dv);
				dv = (dv - hv) / C;
				double vx = dotp (dv, bi.ex), vy = dotp (dv, bi.ey);
				f.donorOmega = x * x + y * y > 0.0 ? (x * vy - y * vx) / (x * x + y * y) : 0.0;
			}
			f.donorR = oapiGetSize (bi.donor) / bi.M;
			for (const NearStar &s : nearStars) if (s.body == bi.donor) f.donorTeff = s.teff;
			lensDonor = bi.donor;
		}
	}
	lens->Trace (f);
	lensOn = true;
	// (ORBITER_VK_LENS_DONOR_CHECK: once, after the view settled, the donor
	// where it is drawn against where the trace sees it)
	static const int donorCheck = getenv ("ORBITER_VK_LENS_DONOR_CHECK") ? std::max (atoi (getenv ("ORBITER_VK_LENS_DONOR_CHECK")), 2) : 0;
	static int donorFrame = 0;
	if (donorCheck && lensDonor && ++donorFrame == donorCheck) {
		VECTOR3 dp;
		ObservedPos (lensDonor, dp);
		VECTOR3 v = RelApparentView (view.TransformPoint (dp - camPos));
		double vd[3] = { v.x, v.y, v.z };
		lens->CheckDonor (vd);
	}
}

// ======================================================================
// Space bent about a ship's warp field

namespace {
	void Put (float (&o)[4], const VECTOR3 &v, double w) { for (int k = 0; k < 3; k++) o[k] = (float)v.data[k]; o[3] = (float)w; }
	const double WARP_FACE_WIDE = 48.0 * RAD; // a body wider than this (half its angle) takes a cube's faces, as wide
}

double Scene::WarpRadius (OBJHANDLE body) const
{
	VECTOR3 g;
	oapiGetGlobalPos (body, &g);
	const double R = oapiGetSize (body), d = length (camPos - g);
	if (d - R > 30e3) return R;
	double lng, lat, rad;
	oapiGlobalToEqu (body, camPos, &lng, &lat, &rad);
	return std::min (R + oapiSurfaceElevation (body, lng, lat), d - 0.5);
}

double Scene::WarpExtent (VPlanet *p) const
{
	return std::max ({ p->Extent (), 1.01 * p->Size (), p->Air () && p->Air ()->Present () ? p->Air ()->GlowRadius () : 0.0 });
}

void Scene::UpdateWarp ()
{
	// the field about the ship looked at or sat in, else that which looks the largest
	warpOn = warpAll = warpShown = false, warpFrame = nullptr, warpIn = 0.0;
	if (!warpField || !warpField->Can ()) { oapiSetWarpLens (nullptr); return; }
	OBJHANDLE ship = nullptr;
	double best = 0.0, R = 0.0, field = 0.0;
	for (DWORD i = 0; i < oapiGetVesselCount () && vkc::Gfx ().warpField; i++) {
		OBJHANDLE h = oapiGetVesselByIndex (i);
		double fi, ra;
		if (!oapiGetWarpField (h, &fi, &ra) || fi <= 1e-3 || !(ra > 0.0)) continue;
		VECTOR3 p;
		oapiGetGlobalPos (h, &p);
		const double d = length (p - camPos), look = h == oapiCameraTarget () ? 1e9 : ra / std::max (d, 1.0);
		if (1.5 * ra / std::max (d, 1.0) * PixPerRad () < 2.0) continue; // (a dot)
		if (look > best) best = look, ship = h, field = fi, R = ra;
	}
	// (ORBITER_VK_WARP_SPEED=<c>: drawn for this speed, for pictures and tests)
	static const double asked = getenv ("ORBITER_VK_WARP_SPEED") ? atof (getenv ("ORBITER_VK_WARP_SPEED")) : -1.0;
	// (near a black hole its lens, at speed the relativistic view: one of them)
	if (!ship || lensOn || relOn) { oapiSetWarpLens (nullptr); warpField->Rest (); return; }
	WARPSTATE st{};
	oapiGetWarpState (ship, &st);
	if (asked >= 0.0) st.speed = asked * 299792458.0;

	// its frame: the course, two axes across it
	VECTOR3 sp;
	MATRIX3 rot;
	oapiGetGlobalPos (ship, &sp);
	oapiGetRotationMatrix (ship, &rot);
	warpZ = unit (st.course);
	VECTOR3 a = mul (rot, _V(1, 0, 0));
	a -= warpZ * dotp (a, warpZ);
	if (length (a) < 0.1) a = mul (rot, _V(0, 1, 0)), a -= warpZ * dotp (a, warpZ);
	warpX = unit (a), warpY = crossp (warpZ, warpX);
	const double unitM = R / warplens::gl::WL_IN, C = 299792458.0;
	const VECTOR3 rel = (camPos - sp) / unitM;
	warpCam = _V(dotp (rel, warpX), dotp (rel, warpY), dotp (rel, warpZ));
	const bool seat = oapiCameraInternal () && oapiCameraTarget () == ship;
	warpV = seat ? warplens::SpeedSeat (field, st.speed / C) : warplens::SpeedOutside (field, st.speed / C);
	// (ORBITER_VK_WARP_BEND=0: nothing bent, all of it drawn as if: to hold against the sky drawn without)
	static const bool straight = getenv ("ORBITER_VK_WARP_BEND") && !atoi (getenv ("ORBITER_VK_WARP_BEND"));
	if (straight) warpV = 0.0;
	const warplens::gl::WlView w = warplens::View (warpV, { warpCam.x, warpCam.y, warpCam.z }, seat);
	warpAll = w.reach > 3.14f;
	warpIn = seat ? std::min (2.0 * field, 1.0) : 0.0;

	// the bodies there, the largest eight; nothing nearer than most of the way to the nearest ground is bent, nor the
	// ship (by a landed one the ground about it is as it was)
	struct Seen { VPlanet *p; VECTOR3 rel; double d, ang, R; };
	std::vector<Seen> seen;
	warpDepth = 1e30;
	for (auto &it : Visuals ()) {
		auto *p = dynamic_cast<VPlanet*> (it.second.get ());
		if (!p || p->IsStar ()) continue;
		VECTOR3 g;
		oapiGetGlobalPos (it.first, &g);
		const VECTOR3 r = g - camPos;
		const double d = length (r), sz = p->Size ();
		warpDepth = std::min (warpDepth, std::max (0.8 * (d - sz), 1.0));
		if (sz / std::max (d, sz) * PixPerRad () >= 0.5) { const double R0 = WarpRadius (it.first); seen.push_back ({ p, r, d, R0 / d, R0 }); }
	}
	warpDepth = std::max (warpDepth, length (camPos - sp) + 2.0 * R);
	std::sort (seen.begin (), seen.end (), [](const Seen &x, const Seen &y) { return x.ang > y.ang; });
	// (the body that fills the view once more, as fine as the scene: from the seat, and from in front of the wall,
	// where all is soon seen through it)
	OBJHANDLE wide = nullptr;
	if (seen.size () && (seat || length (_V(w.cam.x, w.cam.y, w.cam.z)) < 1.3 * warplens::gl::WL_OUT) &&
		asin (std::min (0.9999, WarpExtent (seen[0].p) / seen[0].d)) >= WARP_FACE_WIDE) wide = seen[0].p->Handle ();

	WarpFieldRenderer::Frame *fp = warpField->Begin (wide != nullptr);
	if (!fp) { warpAll = false, warpIn = 0.0; oapiSetWarpLens (nullptr); return; } // (no memory for it)
	if (!warpField->Sharp ()) wide = nullptr;
	WarpFieldRenderer::Frame &f = *fp;
	warpFrame = fp;
	Put (f.now.row[0], ViewDir (warpX), w.v), Put (f.now.row[1], ViewDir (warpY), w.reach), Put (f.now.row[2], ViewDir (warpZ), seat ? 1.0 : 0.0);
	auto put = [](float (&o)[4], const warplens::gl::vec3 &v) { o[0] = v.x, o[1] = v.y, o[2] = v.z; };
	put (f.now.cam, w.cam), put (f.now.pole, w.pole), put (f.now.e1, w.e1);
	const bool cont = warpHad && warpSeat == seat && warpShip == ship && havePrev && !cameraCut && warpLast.size () == sizeof (f.now);
	f.then = f.now;
	if (cont) memcpy (&f.then, warpLast.data (), sizeof (f.then));
	warpLast.assign ((const uint8_t*)&f.now, (const uint8_t*)&f.now + sizeof (f.now));
	warpSeat = seat, warpShip = ship;
	const VkExtent2D e = ctx->RenderExtent ();
	f.proj[0] = (float)(1.0 / ProjX ()), f.proj[1] = (float)(1.0 / ProjY ()), f.proj[2] = 1.0f / e.width, f.proj[3] = 1.0f / e.height;
	f.jitter[0] = jitter[0], f.jitter[1] = jitter[1], f.jitter[3] = cont ? 1.0f : 0.0f;
	const Mat4 back = prevView * view.RigidInverse ();
	for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) f.thenRow[i][j] = (float)back.m[j * 4 + i];
	f.thenRow[0][3] = prevProj[0], f.thenRow[1][3] = -prevProj[5];
	double G[3][3];
	galactic::EclipticToGalactic (G);
	for (int i = 0; i < 3; i++) Put (f.gal[i], ViewDir (_V(G[i][0], G[i][1], G[i][2])), 0.0);

	f.jitter[2] = (float)(nearPlane / std::max (warpDepth, nearPlane));
	if (seen.size () > WarpFieldRenderer::BODIES) seen.resize (WarpFieldRenderer::BODIES);
	// their pictures: one of a body, a cube's faces towards one that fills the sky (those its disc reaches)
	warpTurn++;
	WarpFace &sharp = warpFace[WarpFieldRenderer::LAYERS];
	if (warpGen[0] != warpField->Generation (false)) { for (auto &x : warpFace) x = {}; warpGen[0] = warpField->Generation (false); }
	if (warpGen[1] != warpField->Generation (true)) sharp = {}, warpGen[1] = warpField->Generation (true);
	std::vector<WarpFace> want;
	for (const Seen &s_ : seen) {
		const double half = asin (std::min (0.9999, WarpExtent (s_.p) / s_.d));
		const VECTOR3 fw = s_.rel / s_.d, ref = std::fabs (fw.y) < 0.9 ? _V(0, 1, 0) : _V(1, 0, 0), r = unit (crossp (ref, fw)), u = crossp (fw, r);
		WarpFace x{};
		x.body = s_.p->Handle ();
		if (half < WARP_FACE_WIDE) { x.tan = x.tanY = 1.02 * std::tan (half), x.r = r, x.u = u, x.f = fw; want.push_back (x); continue; }
		x.tan = x.tanY = std::tan (WARP_FACE_WIDE), x.r = r, x.u = u, x.f = fw, x.kind = 1, want.push_back (x);
		const VECTOR3 side[4] = { r, -r, u, -u };
		for (int k = 0; k < 4; k++) x.kind = 2 + k, x.f = side[k], x.u = -fw, x.r = crossp (x.u, x.f), want.push_back (x);
	}
	if (want.size () > WarpFieldRenderer::LAYERS) want.resize (WarpFieldRenderer::LAYERS);
	// (each keeps its layer, a new one takes one no longer wanted)
	bool kept[WarpFieldRenderer::LAYERS] = {};
	std::vector<int> layer (want.size (), -1);
	for (size_t i = 0; i < want.size (); i++)
		for (int k = 0; k < WarpFieldRenderer::LAYERS; k++)
			if (!kept[k] && warpFace[k].body == want[i].body && warpFace[k].kind == want[i].kind) { kept[k] = true, layer[i] = k; break; }
	// (a body whose new pictures are not all there yet keeps the old ones)
	auto complete = [&](OBJHANDLE b) {
		for (size_t i = 0; i < want.size (); i++) if (want[i].body == b && (layer[i] < 0 || !warpFace[layer[i]].taken)) return false;
		return true;
	};
	warpReady = true;
	for (const Seen &s_ : seen) {
		if (complete (s_.p->Handle ())) continue;
		bool any = false;
		for (int k = 0; k < WarpFieldRenderer::LAYERS; k++) if (warpFace[k].body == s_.p->Handle () && warpFace[k].taken) any = kept[k] = true;
		if (!any) warpReady = false;
	}
	for (size_t i = 0; i < want.size (); i++)
		for (int k = 0; k < WarpFieldRenderer::LAYERS && layer[i] < 0; k++)
			if (!kept[k]) kept[k] = true, layer[i] = k, warpFace[k] = want[i];
	for (int k = 0; k < WarpFieldRenderer::LAYERS; k++) if (!kept[k]) warpFace[k] = {};
	if (sharp.body != wide) sharp = {}, sharp.body = wide, sharp.kind = 6;
	std::sort (seen.begin (), seen.end (), [](const Seen &x, const Seen &y) { return x.d < y.d; });
	int n = 0, nf = 0;
	for (const Seen &s_ : seen) {
		const int first = nf;
		for (int k = WarpFieldRenderer::LAYERS; k >= 0; k--) { // (the finest first)
			const WarpFace &x = warpFace[k];
			if (x.body != s_.p->Handle () || !x.taken) continue;
			PutWarpFace (nf++, k);
		}
		if (nf == first) continue; // (its picture comes with this frame)
		const double sz = s_.R, air = s_.p->Air () && s_.p->Air ()->Present () ? s_.p->Air ()->AtmRadius () / sz - 1.0 : 0.0;
		Put (f.body[n], ViewDir (s_.rel / s_.d), s_.ang);
		auto t = warpThen.find (s_.p->Handle ());
		Put (f.bodyThen[n], ViewDir (t != warpThen.end () ? t->second : -s_.rel) / sz, air);
		f.bodyFace[n][0] = (float)first, f.bodyFace[n][1] = (float)(nf - first), f.bodyFace[n][2] = (float)(WarpExtent (s_.p) / sz);
		n++;
	}
	f.count[0] = (float)n, f.count[2] = (float)warpField->FaceSize (), f.count[3] = 3.0e4f;
	warpField->Trace (starField && skySettings.stars);
	// (a field that comes up waits for the pictures, some frames)
	warpOn = true, warpShown = warpReady || warpHad;
	if (!warpShown) { warpAll = false, warpIn = 0.0; oapiSetWarpLens (nullptr); return; }
	const WARPLENS lens{ true, seat, warpV, warpDepth, warpCam, { warpX, warpY, warpZ } }; // (the HUD's markers)
	oapiSetWarpLens (&lens);
}

void Scene::PutWarpFace (int i, int layer)
{
	// how the picture in this layer was taken, for the lens (in the view's axes)
	WarpFieldRenderer::Frame &f = *(WarpFieldRenderer::Frame*)warpFrame;
	const WarpFace &x = warpFace[layer];
	Put (f.faceRow[3 * i], ViewDir (x.r), 1.0 / x.tan), Put (f.faceRow[3 * i + 1], ViewDir (x.u), x.P), Put (f.faceRow[3 * i + 2], ViewDir (x.f), layer);
	// (taken from as good as here, for how high it is: as it is, its sign says - by the ground single precision has no more to say)
	VECTOR3 g;
	oapiGetGlobalPos (x.body, &g);
	const VECTOR3 now = camPos - g;
	const double R = WarpRadius (x.body), h = length (now) - R;
	const bool here = h < 30.0 || length (now - x.cam) < 1e-3 * h;
	Put (f.faceCam[i], ViewDir (x.cam) / R, (here ? -1.0 : 1.0) / x.tanY);
}

void Scene::FillWarpSky (const void *display, float starGain)
{
	const GalaxySky::Display &d = *(const GalaxySky::Display*)display;
	WarpFieldRenderer::Frame &f = *(WarpFieldRenderer::Frame*)warpFrame;
	galaxy->DisplayParams (d, f.colour);
	GalaxySky::Display s = d;
	s.gain = 1.0f;
	galaxy->DisplayParams (s, f.starColour);
	f.sky[0] = d.band - 1.0f, f.sky[1] = 1.0f / std::max (d.gain, 1e-30f), f.sky[2] = galaxy->Fade ();
	f.sky[3] = d.zodiacal && galaxy->Settings ().zodiacal ? Zodiacal::STORE_SCALE * d.zodiacalShare : 0.0f;
	const VkExtent2D e = ctx->RenderExtent ();
	f.star[0] = StarField::PSF_SIGMA, f.star[1] = (float)(starGain * ProjX () * e.width * ProjY () * e.height / 4.0 / (DEG * DEG)), f.star[2] = (float)WarpFieldRenderer::STAR_CAP;
	for (int i = 0; i < WarpFieldRenderer::FACES * 3; i += 3) f.faceRow[i + 1][3] = f.faceRow[i + 1][3] > 0.0f ? OutP () / f.faceRow[i + 1][3] : 0.0f; // (taken at another exposure)
	// the Sun, and stars near enough for a disc
	int n = 0;
	auto sun = [&](const VECTOR3 &pos, double radius, const float c[3]) {
		const VECTOR3 r = pos - camPos;
		const double dist = length (r);
		if (n >= WarpFieldRenderer::SUNS || !(dist > radius)) return;
		Put (f.sun[n], ViewDir (r / dist), radius / dist);
		const float k = StarBrightness () * OutP ();
		for (int i = 0; i < 3; i++) f.sunColour[n][i] = std::min (c[i] * k, 1e9f);
		n++;
	};
	if (hSun && sunAsBody) {
		VECTOR3 p;
		oapiGetGlobalPos (hSun, &p);
		float c[3], t[3];
		StarDiscRGB (5772.0, c), StarTint (5772.0, t);
		for (int i = 0; i < 3; i++) c[i] *= t[i];
		sun (p, oapiGetSize (hSun), c);
	}
	for (const NearStar &s_ : nearStars) {
		float c[3], t[3];
		StarDiscRGB (s_.teff, c), StarTint (s_.teff, t);
		for (int i = 0; i < 3; i++) c[i] *= t[i];
		sun (s_.pos, s_.radius, c);
	}
	f.count[1] = (float)n;
}

bool Scene::WarpSeen (VECTOR3 &dir) const
{
	return !warpShown || oapiWarpSeen (&dir, 1e30);
}

void Scene::RenderOther ()
{
	if (!warpOn) {
		if (!RenderView ()) RenderProbe ();
		return;
	}
	// with a field each has its turns, whatever else is asked for: of four the planet as fine as the scene two (or the
	// others, where there is none), the others one; the last the cockpit's cameras, every fourth of those
	// - all of them without cameras - the reflections' probe. At once those that are missing
	const uint64_t t = warpTurn % 16;
	if (!warpReady && RenderFar (false)) return;
	if (t % 2 && (RenderFar (true) || RenderFar (false))) return;
	if (t % 4 == 2 && RenderFar (false)) return;
	viewDrawn = false; // (its turn)
	if (t && RenderView ()) return;
	RenderProbe ();
}

bool Scene::AimWarpFace (WarpFace &x) const
{
	// towards what the middle of the view shows, as wide as what the rest of it shows of the body. false: nothing of it
	const warplens::gl::WlView w = warplens::View (warpV, { warpCam.x, warpCam.y, warpCam.z }, warpSeat);
	auto source = [&](double nx, double ny, VECTOR3 &s) {
		const VECTOR3 v = unit (mul (camRot, _V(nx / ProjX (), ny / ProjY (), 1.0)));
		const warplens::gl::vec4 q = warplens::gl::WlTrace (w.cam, warplens::gl::vec3 (dotp (v, warpX), dotp (v, warpY), dotp (v, warpZ)), w.v);
		s = warpX * q.x + warpY * q.y + warpZ * q.z;
		return q.w > 0.5f * warplens::gl::WL_DARK;
	};
	if (!source (0.0, 0.0, x.f)) return false;
	VECTOR3 up = mul (camRot, _V(0, 1, 0)), bp;
	up -= x.f * dotp (up, x.f);
	if (length (up) < 0.05) return false;
	x.u = unit (up), x.r = crossp (x.u, x.f);
	oapiGetGlobalPos (x.body, &bp);
	const VECTOR3 rel = bp - camPos;
	auto vis = visuals.find (x.body);
	auto *pl = vis != visuals.end () ? dynamic_cast<VPlanet*> (vis->second.get ()) : nullptr;
	if (!pl) return false;
	const double d = length (rel), lo = cos (std::min (asin (std::min (0.9999, WarpExtent (pl) / d)) + 0.05, 3.1));
	double tx = 0.0, ty = 0.0;
	for (int i = 0; i <= 10; i++) for (int j = 0; j <= 10; j++) {
		VECTOR3 s;
		if (!source (0.2 * i - 1.0, 0.2 * j - 1.0, s) || dotp (s, rel) < lo * d) continue;
		const double z = std::max (dotp (s, x.f), 0.35);
		tx = std::max (tx, std::fabs (dotp (s, x.r)) / z), ty = std::max (ty, std::fabs (dotp (s, x.u)) / z);
	}
	if (tx <= 0.0) return false;
	x.tan = std::clamp (1.08 * tx, 0.3, 2.5), x.tanY = std::clamp (1.08 * ty, 0.2, 2.5);
	return true;
}

bool Scene::RenderFar (bool fine)
{
	// the picture that is missing, or has been waiting the longest for how large it is and how far the
	// camera has moved since
	int next = -1;
	double most = 0.0;
	WarpFace &sharp = warpFace[WarpFieldRenderer::LAYERS];
	if (fine && sharp.body) {
		if (AimWarpFace (sharp)) next = WarpFieldRenderer::LAYERS;
		else sharp.taken = 0;
	}
	for (int k = 0; k < WarpFieldRenderer::LAYERS && !fine; k++) {
		const WarpFace &x = warpFace[k];
		if (!x.body) continue;
		VECTOR3 p;
		oapiGetGlobalPos (x.body, &p);
		const double h = std::max (length (camPos - p) - oapiGetSize (x.body), 1.0);
		const double want = !x.taken ? 1e9 + x.tan : (warpTurn - x.taken) * (0.05 + std::min (x.tan, 1.0)) * (1.0 + std::min (50.0 * length (camPos - p - x.cam) / h, 10.0));
		if (want > most) most = want, next = k;
	}
	if (next < 0) return false;
	WarpFace &x = warpFace[next];
	const VkExtent2D size = warpField->FaceExtent (next);
	auto vis = visuals.find (x.body);
	if (vis == visuals.end ()) return false;
	VECTOR3 bp;
	oapiGetGlobalPos (x.body, &bp);
	{ // (towards it as it is now)
		const VECTOR3 rel = bp - camPos, fw = unit (rel), ref = std::fabs (fw.y) < 0.9 ? _V(0, 1, 0) : _V(1, 0, 0), r = unit (crossp (ref, fw)), u = crossp (fw, r);
		if (x.kind == 6) {}
		else if (x.kind < 2) x.r = r, x.u = u, x.f = fw;
		else { const VECTOR3 side[4] = { r, -r, u, -u }; x.f = side[x.kind - 2], x.u = -fw, x.r = crossp (x.u, x.f); }
		if (!x.kind) {
			auto *p = static_cast<VPlanet*> (vis->second.get ());
			x.tan = x.tanY = 1.02 * std::tan (std::min (asin (std::min (0.9999, WarpExtent (p) / length (rel))), 1.2));
		}
		x.cam = -rel, x.P = preExp, x.taken = warpTurn;
	}

	// save the main view
	const MATRIX3 sCamRot = camRot;
	const Mat4 sView = view;
	float sProj[16], sJit[2] = { jitter[0], jitter[1] };
	memcpy (sProj, proj, sizeof(proj));
	const uint32_t sW = viewW, sH = viewH;
	const double sTan = tanAperture;
	const VkDescriptorSet sAtm = camAtmSet;
	const bool sClouds = cloudsActive;
	bool sShadow[SHADOW_CASCADES];
	memcpy (sShadow, shadowValid, sizeof(sShadow));

	camRot = { x.r.x, x.u.x, x.f.x,  x.r.y, x.u.y, x.f.y,  x.r.z, x.u.z, x.f.z };
	view = Mat4::FromRotTrans ({ x.r.x, x.r.y, x.r.z,  x.u.x, x.u.y, x.u.z,  x.f.x, x.f.y, x.f.z }, _V(0, 0, 0));
	viewW = size.width, viewH = size.height;
	tanAperture = x.tanY;
	memset (proj, 0, sizeof(proj));
	proj[0] = (float)(1.0 / x.tan), proj[5] = (float)(-1.0 / x.tanY), proj[11] = 1.0f, proj[14] = (float)nearPlane;
	jitter[0] = jitter[1] = 0.0f;
	cloudsActive = false;
	for (bool &v : shadowValid) v = false;
	inProbe = inView = inFar = true;

	FrameUniforms fu{};
	FillFrameUniforms (&fu);
	fu.aoParams[3] = 1.0f; // no ambient occlusion
	fu.probe[0] = probeFacesDone >= 6 ? 1.0f : 0.0f;
	fu.probe[1] = (float)(EnvProbe::LEVELS - 1);
	memcpy (probeFrameUbo[ctx->FrameIndex()].mapped, &fu, sizeof(fu));
	UpdateCamAtmSet ();

	const vkc::Target ct = warpField->FaceColor (next), dt = warpField->FaceDepth (next);
	ctx->SetSceneRedirect (&ct, &dt);
	ctx->BindScene (true);
	VObject *body = vis->second.get ();
	body->RenderSky (VObject::SKY_UPDATE);
	VkDescriptorSet fset = FrameSet ();
	vkCmdBindDescriptorSets (ctx->Cmd (), VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
	body->Render (RenderPass::Opaque);
	body->RenderSky (VObject::SKY_DRAW);
	ctx->BindScene (true);
	body->Render (RenderPass::Transparent);
	ctx->SetSceneRedirect (nullptr, nullptr);
	ctx->GpuMark ("warp planet");
	warpField->StoreFace (next);

	// restore the main view
	inProbe = inView = inFar = false;
	camRot = sCamRot, view = sView;
	memcpy (proj, sProj, sizeof(proj));
	jitter[0] = sJit[0], jitter[1] = sJit[1];
	viewW = sW, viewH = sH, tanAperture = sTan;
	camAtmSet = sAtm, cloudsActive = sClouds;
	memcpy (shadowValid, sShadow, sizeof(sShadow));
	// (this frame's lens shows it already)
	const WarpFieldRenderer::Frame &f = *(const WarpFieldRenderer::Frame*)warpFrame;
	for (int i = 0; i < WarpFieldRenderer::FACES; i++)
		if (f.faceRow[3 * i][3] > 0.0f && (int)f.faceRow[3 * i + 2][3] == next) PutWarpFace (i, next);
	ctx->GpuMark ("warp picture");
	return true;
}

Scene::NeutronLook Scene::NeutronKind (OBJHANDLE body)
{
	char name[64] = "";
	oapiGetObjectName (body, name, 64);
	const std::string n = name;
	if (n.find ("Crab") == 0) return { 1.0f, 1.0f, 1.0f, 0.0f };
	if (n.find ("Vela") == 0) return { 0.6f, 0.9f, 0.75f, 0.0f };
	if (n.find ("SGR") == 0) return { 0.0f, 0.55f, 0.9f, 1.0f };      // (a magnetar: arcs of plasma, hot spots at their feet)
	if (n.find ("RX J1856") == 0) return { 0.0f, 0.25f, 0.0f, 0.0f }; // (old, quiet, bare)
	if (n.find ("Geminga") == 0) return { 0.0f, 0.45f, 0.25f, 0.0f };
	if (n.find ("PSR J0437") == 0) return { 0.0f, 0.6f, 0.35f, 0.0f };
	return { 0.0f, 0.8f, 0.6f, 0.0f };
}

void Scene::UpdateNearStars ()
{
	const double warp = oapiGetTimeAcceleration (), dtReal = oapiGetPause () ? 0.0 : std::clamp (vkc::FrameDt (oapiGetSysStep ()), 0.0, 0.1);
	starClock = std::fmod (starClock + dtReal, 7200.0);
	starFlare += (std::clamp ((30.0 - warp) / 20.0, 0.0, 1.0) - starFlare) * (1.0 - std::exp (-dtReal / 0.7));
	for (const NearStar &s : nearStars) {
		const bool neutron = s.body && s.radius < 1e5;
		const double P = neutron ? std::fabs (oapiGetPlanetPeriod (s.body)) : (s.teff < 4000.0 ? 80.0 : s.teff < 5300.0 ? 40.0 : 25.0) * 86400.0;
		auto it = starTurn.find (s.seed);
		if (it == starTurn.end ()) starTurn[s.seed] = std::fmod (oapiGetSimTime (), std::max (P, 12.0)) / std::max (P, 12.0);
		else it->second = std::fmod (it->second + std::min (oapiGetSimStep () / std::max (P, 1e-6), dtReal / 12.0), 1.0);
	}
	nearStars.clear ();
	constexpr double AU_M = 1.49597870700e11;
	// the candidates: the Sun, the named stars near the camera, black holes'
	// accretion discs; the brightest the light (shadow maps, the sky's
	// scattering, specular), the next MAX_EXTRA_LIGHTS of note extra lights
	std::vector<StarLight> cand;
	sunAsBody = false;
	if (hSun) {
		StarLight l;
		oapiGetGlobalPos (hSun, &l.pos);
		l.radius = oapiGetSize (hSun);
		l.body = hSun;
		double d = std::max (length (l.pos - camPos), 1.0);
		l.flux = (AU_M / d) * (AU_M / d);
		sunAsBody = l.flux >= NEAR_FLUX;
		cand.push_back (l);
	}
	// (the first named star is the Galactic Centre: a point)
	int n = oapiNamedStarCount ();
	for (int i = 1; i < n; i++) {
		NAMEDSTAR s;
		// (a star of the world placed by its configuration, Hemera, the
		// S-stars: no point of the star field's, index -1)
		if (!oapiGetNamedStar (i, &s) || s.teff <= 0.0) continue;
		if (s.body) ObservedPos (s.body, s.pos); // (Hemera, fast about Nyx: seen where it was)
		double d = std::max (length (s.pos - camPos), 1.0);
		double flux = s.lumV * (AU_M / d) * (AU_M / d);
		if (flux < NEAR_FLUX) continue;
		uint32_t seed = s.index >= 0 ? (uint32_t)s.index : 0x40000000u + (uint32_t)i;
		nearStars.push_back (NearStar{ s.index, seed, s.pos, s.radius, s.teff, flux, d, s.body });
		StarLight l;
		l.pos = s.pos, l.radius = s.radius, l.teff = s.teff, l.flux = flux;
		l.sun = false, l.body = s.body;
		StarFlare fl[2];
		StarFlares (seed, s.teff, oapiGetSimTime (), fl, l.flare);
		l.flare = 1.0 + (l.flare - 1.0) * starFlare;
		cand.push_back (l);
	}
	// black holes' accretion discs: light from the hole's direction, of the
	// colour of their hot inner gas, the disc's luminosity foreshortened by
	// the angle to its axis (a face's 2 |cos i| L / (4 pi d^2); edge on at
	// least a fifth of that: the lensed far side); its bright inner part the
	// light's size (soft shadows)
	for (DWORD i = 0; i < oapiGetGbodyCount (); i++) {
		OBJHANDLE h = oapiGetGbodyByIndex (i);
		BLACKHOLEINFO bi;
		if (oapiGetObjectType (h) != OBJTP_BLACKHOLE || !oapiGetBlackHoleInfo (h, &bi) || bi.discRate <= 0.0) continue;
		VECTOR3 hp;
		oapiGetGlobalPos (h, &hp);
		VECTOR3 dv = camPos - hp;
		double d = std::max (length (dv), 10.0 * bi.M);
		double ci = std::max (std::fabs (dotp (dv, bi.axis)) / std::max (length (dv), 1.0), 0.2);
		StarLight l;
		l.pos = hp, l.radius = 10.0 * bi.M, l.teff = 0.8 * bi.discTmax;
		l.flux = bi.discLuminosity / 3.828e26 * 2.0 * ci * (AU_M / d) * (AU_M / d);
		l.sun = false, l.disc = true;
		cand.push_back (l);
	}
	std::stable_sort (cand.begin (), cand.end (), [](const StarLight &a, const StarLight &b) { return a.flux > b.flux; });
	light = StarLight ();
	if (cand.empty ()) light.flux = 0.0; // (no light)
	else light = cand[0];
	extraLights.clear ();
	for (size_t k = 1; k < cand.size () && extraLights.size () < MAX_EXTRA_LIGHTS; k++)
		if (cand[k].flux > EXTRA_LIGHT_MIN * light.flux) extraLights.push_back (cand[k]);
}

void Scene::RenderNearStars (bool transparent)
{
	// as the Sun (VPlanet): a disc far brighter than any lit surface, and
	// glare about it with a least apparent size
	constexpr float STAR_GLOW = 2.0f;
	constexpr double STAR_GLOW_SIZE = 6.0, STAR_GLOW_MIN_ANGLE = 0.02;
	for (const NearStar &s : nearStars) {
		float c[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		StarDiscRGB (s.teff, c);
		float tint[3];
		StarTint (s.teff, tint);
		for (int k = 0; k < 3; k++) c[k] *= tint[k];
		RelShiftColour (s.pos, c);
		// (its photosphere, turning: a G star in ~25 days, cool dwarfs slower;
		// a neutron star about its own axis, no faster than the eye can follow
		// (as a strobe shows it): really many turns a frame, a flicker)
		const bool neutron = s.body && s.radius < 1e5;
		auto turn = starTurn.find (s.seed);
		double ang = (turn == starTurn.end () ? 0.0 : turn->second) * 6.283185307179586;
		MATRIX3 R = _M(std::cos (ang), 0, -std::sin (ang), 0, 1, 0, std::sin (ang), 0, std::cos (ang));
		if (neutron) {
			MATRIX3 tilt; // (its spin axis)
			oapiGetPlanetObliquityMatrix (s.body, &tilt);
			R = mul (tilt, R);
		}
		if (!transparent) {
			if (PixelSize (s.radius, s.dist) < 0.5) continue;
			// (a black hole's donor seen close behind it: its images about the
			// hole, the lensed sky's (lens_trace.comp), not its mesh drawn
			// bent, the pixels' rays straight)
			if (lensOn && s.body && s.body == lensDonor) {
				double dl = length (lensPos - camPos), ds = length (s.pos - camPos), dls = length (s.pos - lensPos);
				double cosA = dotp (lensPos - camPos, s.pos - camPos) / std::max (dl * ds, 1e-30);
				double thE = ds > dl ? std::sqrt (4.0 * lensM * dls / (dl * ds)) : 0.0;
				if (cosA > std::cos (3.0 * thE + std::asin (std::min (s.radius * 1.5 / ds, 1.0)))) continue;
			}
			const float sb = StarBrightness ();
			float d[3] = { c[0] * sb, c[1] * sb, c[2] * sb };
			// (a black hole's donor, filling its Roche lobe: turning with its
			// orbit, drawn out towards the hole, its x axis; y the orbit's axis)
			VECTOR3 hx, hy;
			if (DonorFrame (s.body, s.pos, hx, hy)) {
				VECTOR3 hz = crossp (hx, hy);
				R = _M(hx.x, hy.x, hz.x, hx.y, hy.y, hz.y, hx.z, hy.z, hz.z);
				const VECTOR3 tide = _V(1, 0, 0);
				// (its Roche lobe within the mesh: star.frag's ROCHE_BOX)
				DrawStar (ModelView (s.pos, R) * Mat4::Scale (1.45 * s.radius, 0.93 * s.radius, 0.97 * s.radius), d, s.teff, s.radius, s.seed, &tide, true);
				continue;
			}
			// (a neutron star: its light bent, its disc looking larger, part of
			// its far side seen)
			if (neutron) {
				double u = std::min (2.0 * 6.6743e-11 * oapiGetMass (s.body) / (299792458.0 * 299792458.0 * s.radius), 0.6), ra = s.radius / std::sqrt (1.0 - u);
				DrawStar (ModelView (s.pos, R) * Mat4::Scale (ra, ra, ra), d, s.teff, s.radius, s.seed, nullptr, false, u, s.body);
				continue;
			}
			DrawStar (ModelView (s.pos, R) * Mat4::Scale (s.radius, s.radius, s.radius), d, s.teff, s.radius, s.seed);
			continue;
		}
		{
			const float sb = StarBrightness (), d[3] = { c[0] * sb, c[1] * sb, c[2] * sb };
			auto ramp = [](double x) { x = std::clamp (x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); };
			// (the jets come in as the star does: NEAR_FLUX)
			VECTOR3 hx, hy;
			if (!DonorFrame (s.body, s.pos, hx, hy)) DrawStarGlow (s.pos, R, d, s.teff, s.radius, s.seed, neutron ? ramp ((s.flux / NEAR_FLUX - 1.0) / 3.0) : 0.0,
				neutron ? 1.0 / std::sqrt (1.0 - std::min (2.0 * 6.6743e-11 * oapiGetMass (s.body) / (299792458.0 * 299792458.0 * s.radius), 0.6)) : 1.0, neutron ? s.body : nullptr);
		}
		VECTOR3 vp = RelApparentView (ViewPos (s.pos));
		if (vp.z <= 0.0) continue;
		// (its glare: the optics' response to its light, of its colour, as the
		// Sun's while it is a body: not its disc's radiance, a red dwarf's a
		// few hundredths of the Sun's; at least of the minimum size)
		double h = StarGlowSize (s.radius, vp.z, STAR_GLOW_SIZE, STAR_GLOW_MIN_ANGLE);
		// (at its near surface: hidden by what is in front, not by its own
		// disc, which drawn dimmer than the glare was a dark hole in it)
		double vl = length (vp), fs = vl > s.radius ? std::max (vl - 1.01 * s.radius, 0.5 * vl) / vl : 1.0;
		vp *= fs, h *= fs;
		double f = STAR_GLOW / std::max (0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2], 1e-6);
		f *= StarGlowFade (PixelSize (s.radius, s.dist));
		if (f <= 0.0) continue;
		float x = (float)vp.x, y = (float)vp.y, z = (float)vp.z, hh = (float)h;
		float r = (float)(c[0] * f), g = (float)(c[1] * f), b = (float)(c[2] * f);
		PVtx q[4] = {
			{ x - hh, y - hh, z, 0.0f, 0.0f, r, g, b, 1 }, { x + hh, y - hh, z, 1.0f, 0.0f, r, g, b, 1 },
			{ x + hh, y + hh, z, 1.0f, 1.0f, r, g, b, 1 }, { x - hh, y + hh, z, 0.0f, 1.0f, r, g, b, 1 } };
		PVtx v[6] = { q[0], q[1], q[2], q[0], q[2], q[3] };
		DrawBillboards (GlowTex (), true, v, 6, true);
	}
}

double Scene::StarDiscAngle (double *teff) const
{
	double best = 0.0;
	auto look = [&](const VECTOR3 &p, double radius, double T) {
		VECTOR3 r = p - camPos;
		double d = length (r);
		if (d <= radius) return;
		double a = std::asin (radius / d);
		VECTOR3 v = ViewDir (r / d);
		double off = std::acos (std::clamp (v.z, -1.0, 1.0)); // (from the view's axis)
		a *= std::clamp ((0.95 - (off - a)) / 0.3, 0.0, 1.0); // (from outside a 60 deg view's corners on, gradually)
		if (a > best) {
			best = a;
			if (teff) *teff = T;
		}
	};
	if (hSun && sunAsBody) {
		VECTOR3 sp;
		oapiGetGlobalPos (hSun, &sp);
		look (sp, oapiGetSize (hSun), 5772.0);
	}
	for (const NearStar &s : nearStars) look (s.pos, s.radius, s.teff);
	return best;
}

bool Scene::DonorFrame (OBJHANDLE body, const VECTOR3 &pos, VECTOR3 &x, VECTOR3 &y) const
{
	if (!body) return false;
	for (DWORD i = 0; i < oapiGetGbodyCount (); i++) {
		OBJHANDLE h = oapiGetGbodyByIndex (i);
		BLACKHOLEINFO bi;
		if (oapiGetObjectType (h) != OBJTP_BLACKHOLE || !oapiGetBlackHoleInfo (h, &bi) || bi.donor != body) continue;
		VECTOR3 hp;
		oapiGetGlobalPos (h, &hp);
		x = unit (hp - pos);
		y = unit (bi.axis - x * dotp (bi.axis, x));
		return true;
	}
	return false;
}

void Scene::RelShiftColour (const VECTOR3 &gpos, float rgb[3]) const
{
	if (!relOn) return;
	VECTOR3 n = unit (gpos - camPos);
	double b2 = dotp (relBeta, relBeta), D = (1.0 + dotp (n, relBeta)) / std::sqrt (1.0 - b2);
	double in[3] = { rgb[0], rgb[1], rgb[2] }, out[3];
	DopplerShiftRGB (in, D, out);
	for (int k = 0; k < 3; k++) rgb[k] = (float)out[k];
}

FireballRenderer *Scene::Fireballs ()
{
	return fireballs && fireballs->enabled && particles && particles->enabled ? fireballs.get () : nullptr;
}

void Scene::ObservedPos (OBJHANDLE h, VECTOR3 &p) const
{
	// (light-time: where it was when its light left it; the camera's own
	// vessel moving with it)
	if (h == relSelf) oapiGetGlobalPos (h, &p);
	else oapiGetObservedPos (h, camPos, camVel, &p);
}

bool Scene::WarmUpStep (bool report)
{
	frameNo++;
	bool busy = false;
	for (auto &it : Visuals ())
		if (VPlanet *vp = dynamic_cast<VPlanet*> (it.second.get ())) busy = vp->WarmUp (report) || busy;
	return busy;
}

void Scene::RenderShadows ()
{
	frameNo++;
	for (bool &v : shadowValid) v = false;
	// (the sea field's slopes: started in Update; here if it was not)
	if (OBJHANDLE hp = oapiCameraProxyGbody ())
		if (VObject *pv = GetVisual (hp))
			if (Atmosphere *a = pv->GetAtmosphere ()) a->StartOcean (camPos);
	// planet surfaces select their tiles and upload data first (transfers
	// end rendering scopes, and shadow maps are cleared when bound)
	// (the buildings' kit made ahead, on threads: the first base or city else waits for it)
	if (!baseKit) baseKit = std::make_unique<vkcity::Kit> (ctx, gc->TexMgr());
	else baseKit->Ready (false);
	for (double &m : prepMs) m = 0.0;
	for (auto &it : Visuals ()) it.second->PrepareFrame ();
	// (the frame-time log: "prepare" the planets' tiles, scatter, cities and
	// clouds; its parts "prep terrain" etc. are within it, not added to it)
	ctx->CpuMark ("prepare");
	if (ctx->cpuTiming) {
		static const char *names[4] = { "prep terrain", "prep scatter", "prep cities", "prep clouds" };
		for (int i = 0; i < 4; i++) if (prepMs[i] > 0.0) ctx->CpuAdd (names[i], prepMs[i]);
	}
	if (!hSun) return;
	// ray traced shadows instead (glass and probe faces are unshadowed); not in the
	// relativistic view, which has no traced lighting (without the maps the sun shone
	// through the ship: white dashes along its hinges and rims)
	if (rtl && rtl->Enabled () && !relOn) return;
	OBJHANDLE hTgt = oapiCameraTarget ();
	VECTOR3 c = camPos;
	double size = 0.0;
	if (hTgt) {
		oapiGetGlobalPos (hTgt, &c);
		size = oapiGetSize (hTgt);
	}
	VECTOR3 sp = light.pos; // (the light: the Sun, or a star near the camera)
	auto render = [&](int i, const VECTOR3 &centre, double radius) {
		VECTOR3 d = unit (sp - centre);
		if (i == 0 && relOn && relSelf) d = AberratedDir (d); // (the camera's own vessel: lit in its frame)
		shadows[i]->Begin (centre, radius, d);
		for (auto &it : Visuals ()) it.second->RenderShadow (*shadows[i]);
		shadows[i]->End ();
		shadowValid[i] = true;
	};
	// around the camera target
	double r = std::clamp (SHADOW_RANGE * length (camPos - c) + 2.0 * size, SHADOW_RADIUS_MIN, SHADOW_RADIUS_MAX);
	if (relOn && relSelf) r = std::max (relSelfRad, 1.0); // (its own light, for it alone: as fine as it can be)
	if (Sunlight (c) > 0.0) render (0, c, r); // else the region is in darkness anyway
	// around the camera, for structures and terrain beyond the first map
	if (Sunlight (camPos) <= 0.0) return;
	for (int k = 0; k < 2; k++)
		if (r < 0.5 * SHADOW_CAM_RADIUS[k]) {
			render (k + 1, camPos, SHADOW_CAM_RADIUS[k]);
			r = SHADOW_CAM_RADIUS[k];
		}
}

double Scene::SunVisibility (const VECTOR3 &gpos, OBJHANDLE exclude) const
{
	// (the light's star, the Sun or another: the bodies in front of it; a
	// black hole's disc, or a star of no body: none)
	if (light.flux <= 0.0 || light.disc || !light.body) return 1.0;
	VECTOR3 s = light.pos - gpos;
	double ds = length (s);
	double as = asin (std::min (1.0, light.radius / ds)); // angular radius of the sun
	double f = 1.0;
	auto occult = [&](OBJHANDLE h) {
		VECTOR3 pp;
		oapiGetGlobalPos (h, &pp);
		VECTOR3 p = pp - gpos;
		double dp = length (p);
		if (dp >= ds) return; // behind the sun
		double ap = asin (std::min (1.0, oapiGetSize (h) / dp)); // angular radius of the body
		double theta = acos (std::clamp (dotp (s, p) / (ds * dp), -1.0, 1.0));
		// linear transition across the penumbra
		double vis = std::clamp ((theta - (ap - as)) / (2.0 * as), 0.0, 1.0);
		f = std::min (f, vis);
	};
	// a point near the body excluded (within 1.1 of its radius: its tiles):
	// only the bodies that can eclipse the light somewhere there. Seen from
	// the body's centre c, a body h at angle thetaC from the light moves by
	// at most asin (Rr / dpc), the light by asin (Rr / dsc), and both look
	// at most as large as from Rr nearer: no eclipse anywhere if thetaC
	// less those shifts is at least their angular radii
	if (exclude) {
		VECTOR3 c;
		oapiGetGlobalPos (exclude, &c);
		double Rr = 1.1 * oapiGetSize (exclude);
		if (length (gpos - c) <= Rr) {
			EclipseCands &ec = eclipseCands[exclude];
			if (ec.frame != frameNo || ec.lightPos.x != light.pos.x || ec.lightPos.y != light.pos.y || ec.lightPos.z != light.pos.z) {
				ec.frame = frameNo, ec.lightPos = light.pos;
				ec.bodies.clear ();
				VECTOR3 sc = light.pos - c;
				double dsc = length (sc);
				for (DWORD i = 0; i < oapiGetGbodyCount(); i++) {
					OBJHANDLE h = oapiGetGbodyByIndex (i);
					if (h == light.body || h == exclude) continue;
					VECTOR3 pp;
					oapiGetGlobalPos (h, &pp);
					VECTOR3 p = pp - c;
					double dpc = length (p);
					if (dpc <= 1.001 * Rr || dsc <= 1.001 * Rr) { ec.bodies.push_back (h); continue; }
					if (dpc - Rr >= dsc + Rr) continue; // behind the sun from everywhere there
					double thetaC = atan2 (length (crossp (sc, p)), dotp (sc, p));
					double shift = asin (Rr / dpc) + asin (Rr / dsc);
					double reach = asin (std::min (1.0, oapiGetSize (h) / (dpc - Rr))) + asin (std::min (1.0, light.radius / (dsc - Rr)));
					if (thetaC - shift < reach * 1.001) ec.bodies.push_back (h);
				}
			}
			for (OBJHANDLE h : ec.bodies) occult (h);
			return f;
		}
	}
	for (DWORD i = 0; i < oapiGetGbodyCount(); i++) {
		OBJHANDLE h = oapiGetGbodyByIndex (i);
		if (h != light.body && h != exclude) occult (h);
	}
	return f;
}

double Scene::DeckTransmittance (const VECTOR3 &gpos, bool direct) const
{
	OBJHANDLE hp = oapiCameraProxyGbody ();
	if (!hp || light.flux <= 0.0) return 1.0;
	auto it = visuals.find (hp);
	if (it == visuals.end()) return 1.0;
	const VPlanet *vp = dynamic_cast<const VPlanet*>(it->second.get());
	const VolumetricClouds::Decks *dk = vp ? vp->Decks () : nullptr;
	if (!dk) return 1.0;
	VECTOR3 pp, sp = light.pos;
	oapiGetGlobalPos (hp, &pp);
	VECTOR3 r = gpos - pp;
	double rl = length (r), alt = rl - oapiGetSize (hp);
	if (alt > dk->Top () + 50e3) return 1.0;
	double mu = dotp (r / rl, unit (sp - gpos));
	if (mu < -0.1) return 0.0;
	// (the direct beam and the diffuse light under the decks and the gas)
	ATMPARAM prm;
	oapiGetPlanetAtmParams (hp, rl, &prm);
	double dir, l = dk->Light (alt, mu, prm.p / 1e5, &dir);
	return direct ? dir : l;
}

bool Scene::DeckPath (const VECTOR3 &a, const VECTOR3 &b, double &direct, double &diffuse) const
{
	direct = 1.0, diffuse = 0.0;
	OBJHANDLE hp = oapiCameraProxyGbody ();
	if (!hp) return false;
	auto it = visuals.find (hp);
	if (it == visuals.end()) return false;
	const VPlanet *vp = dynamic_cast<const VPlanet*>(it->second.get());
	const VolumetricClouds::Decks *dk = vp ? vp->Decks () : nullptr;
	if (!dk) return false;
	VECTOR3 pp;
	oapiGetGlobalPos (hp, &pp);
	double R = oapiGetSize (hp), len = length (b - a);
	// optical depths along the segment (16 samples): the decks' and haze's
	// mean extinction (as Decks::ColumnAbove), the gas's Rayleigh
	// scattering and absorption (per bar, over the local scale height)
	const int N = 16;
	double ts = 0.0, tsr = 0.0, ta = 0.0;
	for (int i = 0; i < N; i++) {
		VECTOR3 x = a + (b - a) * ((i + 0.5) / N) - pp;
		double rl = length (x), alt = rl - R, e = 0.0, ea = 0.0;
		for (const VolumetricClouds::Deck &d : dk->decks)
			if (alt > d.base && alt < d.top) e += d.ext * 0.35 * d.coverage, ea += d.ext * 0.35 * d.coverage * (1.0 - d.albedo[1]);
		e += dk->hazeExt * exp (-alt / dk->hazeH);
		ATMPARAM p0, p1;
		oapiGetPlanetAtmParams (hp, rl, &p0);
		oapiGetPlanetAtmParams (hp, rl + 1e3, &p1);
		double bar = p0.p / 1e5, ib = p1.p > 0.0 ? log (p0.p / p1.p) / 1e3 : 0.0;
		double ds = len / N;
		ts += e * ds, tsr += dk->gasRay[1] * bar * ib * ds, ta += (ea + dk->GasAbsRate (1, bar) * bar * ib) * ds;
	}
	// the beam: all of it; what the clouds scatter forwards and diffuse on
	// (conservative scattering through a slab, as Decks::Light: the
	// similarity-scaled depth; the absorption as in the diffusion)
	const double GC = 0.85;
	double tr = (1.0 - GC) * ts + tsr;
	direct = exp (-(ts + tsr + ta));
	double tot = exp (-sqrt (3.0 * ta * (ta + tr))) / (1.0 + 0.75 * tr);
	diffuse = std::max (tot - direct, 0.0);
	return true;
}

double Scene::Sunlight (const VECTOR3 &gpos)
{
	double f = SunVisibility (gpos) * DeckTransmittance (gpos);
	objLight = (float)f;
	objFill = 1.0f;
	return f;
}

double Scene::Daylight () const
{
	OBJHANDLE hp = oapiCameraProxyGbody ();
	if (!hp || hp == light.body) return 1.0;
	VECTOR3 pp;
	oapiGetGlobalPos (hp, &pp);
	const VECTOR3 r = camPos - pp;
	const double sun = asin (std::clamp (dotp (unit (r), unit (light.pos - camPos)), -1.0, 1.0));
	const double dip = acos (std::min (1.0, oapiGetSize (hp) / std::max (length (r), 1.0)));
	const double x = std::clamp ((sun + dip) * DEG / (oapiPlanetHasAtmosphere (hp) ? 5.0 : 0.5) + 1.0, 0.0, 1.0);
	return x * x * (3.0 - 2.0 * x);
}

double Scene::GroundFill (const VECTOR3 &gpos) const
{
	OBJHANDLE hp = oapiCameraProxyGbody ();
	if (!hp || hp == light.body) return 1.0;
	VECTOR3 pp;
	oapiGetGlobalPos (hp, &pp);
	const double x = std::clamp (dotp (unit (gpos - pp), unit (light.pos - gpos)) / 0.15, 0.0, 1.0);
	return x * x * (3.0 - 2.0 * x);
}

void Scene::PlanetShine (const VECTOR3 &pp, double R, const VECTOR3 &s, const VECTOR3 &p, double &tot, VECTOR3 &vec)
{
	// over the planet's cone seen from p, by solid angle (32 rings of equal
	// solid angle about the nadir by 48 directions): what each ray meets, lit
	// by cos (incidence), its share L dOmega / pi
	tot = 0.0, vec = _V(0, 0, 0);
	VECTOR3 r = p - pp;
	double d = std::max (length (r), R * (1.0 + 1e-6));
	VECTOR3 o = unit (r), nadir = -o;
	VECTOR3 e1 = unit (crossp (nadir, std::fabs (nadir.x) < 0.9 ? _V(1, 0, 0) : _V(0, 1, 0)));
	VECTOR3 e2 = crossp (nadir, e1);
	const double cmin = sqrt (std::max (0.0, 1.0 - (R / d) * (R / d))); // cos of the cone's half angle
	const int NB = 32, NP = 48;
	const double dc = (1.0 - cmin) / NB, dp = 2.0 * PI / NP, dOmega = dc * dp;
	VECTOR3 rp = o * d;
	double c0 = d * d - R * R;
	for (int i = 0; i < NB; i++) {
		double cb = 1.0 - (i + 0.5) * dc, sb = sqrt (std::max (0.0, 1.0 - cb * cb));
		for (int j = 0; j < NP; j++) {
			double ph = (j + 0.5) * dp;
			VECTOR3 u = nadir * cb + (e1 * cos (ph) + e2 * sin (ph)) * sb;
			double b = dotp (u, rp);
			double t = -b - sqrt (std::max (b * b - c0, 0.0));
			VECTOR3 n = (rp + u * t) / R;
			double cs = dotp (n, s);
			if (cs <= 0.0) continue;
			double dE = cs * dOmega / PI;
			tot += dE;
			vec += u * dE;
		}
	}
}

void Scene::BodyShine (const VECTOR3 &p, double rgb[3], VECTOR3 &vec, double &tot, bool othersOnly) const
{
	rgb[0] = rgb[1] = rgb[2] = 0.0, vec = _V(0, 0, 0), tot = 0.0;
	OBJHANDLE hp = oapiCameraProxyGbody ();
	const double flux = light.flux * light.flare;
	if (!hp || flux <= 0.0) return;
	std::vector<OBJHANDLE> bodies{ hp };
	OBJHANDLE par = oapiGetGbodyParent (hp);
	if (par && par != light.body) bodies.push_back (par);
	for (DWORD i = 0; OBJHANDLE c = oapiGetGbodyChild (hp, i); i++) bodies.push_back (c);
	VECTOR3 hpp;
	oapiGetGlobalPos (hp, &hpp);
	const double hR = oapiGetSize (hp);
	for (OBJHANDLE b : bodies) {
		if (b == light.body || (othersOnly && b == hp)) continue;
		VECTOR3 pp;
		oapiGetGlobalPos (b, &pp);
		double R = oapiGetSize (b);
		// (another body: none if its centre is behind the proxy body)
		if (b != hp) {
			VECTOR3 w = hpp - p, u = unit (pp - p);
			double tc = dotp (w, u);
			if (tc > 0.0 && tc < length (pp - p) && dotp (w, w) - tc * tc < hR * hR) continue;
		}
		double t;
		VECTOR3 v;
		PlanetShine (pp, R, unit (light.pos - pp), p, t, v);
		if (t <= 0.0) continue;
		float alb[3];
		PlanetAlbedo (b, alb);
		double l = 0.2126 * alb[0] + 0.7152 * alb[1] + 0.0722 * alb[2];
		double e = length (v);
		// (the balanced picture: moonlight by night a little blue, as the eye has it - as it is, by the Moon's
		// colour, it had made a hull cream)
		if (balanced > 0.0f && b != hp && b != par) {
			static const double COOL[3] = { 0.80, 1.01, 1.45 }; // (luminance 1)
			for (int k = 0; k < 3; k++) alb[k] = (float)(alb[k] * (1.0 + balanced * (COOL[k] - 1.0)));
		}
		for (int k = 0; k < 3; k++) rgb[k] += e * alb[k] * flux;
		vec += v * (l * flux);
		tot += t * l * flux;
	}
}

double Scene::SunHeight (OBJHANDLE planet, double *overHorizon) const
{
	VECTOR3 pp;
	oapiGetGlobalPos (planet, &pp);
	const double r = std::max (length (camPos - pp), 1.0);
	const double e = std::asin (std::clamp (dotp (camPos - pp, unit (light.pos - pp)) / r, -1.0, 1.0)) * DEG;
	if (overHorizon) *overHorizon = e + std::acos (std::clamp (oapiGetSize (planet) / r, 0.0, 1.0)) * DEG;
	return e;
}

float Scene::SunsetTime (OBJHANDLE planet) const
{
	if (sunsets <= 0.0f || !planet || planet != oapiCameraProxyGbody ()) return 0.0f;
	char name[64];
	oapiGetObjectName (planet, name, 64);
	if (strcmp (name, "Earth")) return 0.0f;
	VECTOR3 pp;
	oapiGetGlobalPos (planet, &pp);
	double over;
	const double e = SunHeight (planet, &over);
	auto ramp = [](double x) { x = std::clamp (x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); };
	// (from 10 degrees up to 5 below, from high up as much lower as the horizon seen from there; from far off, the globe as it is)
	return (float)(ramp ((10.0 - e) / 6.0) * ramp ((over + 9.0) / 4.0) * ramp ((1e7 - (length (camPos - pp) - oapiGetSize (planet))) / 8e6));
}

float Scene::SunsetRich (OBJHANDLE planet) const
{
	const float q = std::max (sunsets - 1.0f, 0.0f) * SunsetTime (planet);
	if (q <= 0.0f) return 0.0f;
	VECTOR3 pp;
	oapiGetGlobalPos (planet, &pp);
	const double t = std::clamp ((100e3 - (length (camPos - pp) - oapiGetSize (planet))) / 70e3, 0.0, 1.0);
	return q * (float)(t * t * (3.0 - 2.0 * t));
}

float Scene::StarsShown () const
{
	if (starExposure <= 0.0f || inProbe) return 1.0f;
	double share = 1.0;
	if (OBJHANDLE hp = oapiCameraProxyGbody (); hp && oapiPlanetHasAtmosphere (hp)) {
		const ATMCONST *ac = oapiGetPlanetAtmConstants (hp);
		VECTOR3 pp;
		oapiGetGlobalPos (hp, &pp);
		ATMPARAM prm;
		oapiGetPlanetAtmParams (hp, length (camPos - pp), &prm);
		const double x = ac && ac->rho0 > 0.0 ? prm.rho / ac->rho0 : 0.0; // (none below 40 km on the Earth, all from 80 km up)
		share = std::clamp ((-2.5 - std::log10 (std::max (x, 1e-9))) / 2.0, 0.0, 1.0);
		// (and under a night sky: the Sun more than 8 to 14 degrees down)
		const double down = -asin (std::clamp (dotp (unit (camPos - pp), unit (light.pos - camPos)), -1.0, 1.0)) * DEG;
		const double n = std::clamp ((down - 8.0) / 6.0, 0.0, 1.0);
		share = std::max (share, n * n * (3.0 - 2.0 * n));
	}
	const VECTOR3 fwd = { camRot.m13, camRot.m23, camRot.m33 };
	const double a = acos (std::clamp (dotp (fwd, unit (light.pos - camPos)), -1.0, 1.0)) * DEG;
	// (not with the Sun behind a planet; nor through a warp field, where the whole sky is ahead and the Sun in it)
	share *= 1.0 - 0.75 * (1.0 - std::clamp ((a - 25.0) / 45.0, 0.0, 1.0)) * (1.0 - warpIn) * SunVisibility (camPos);
	return (float)std::exp2 (share * std::max (std::log2 (starExposure / std::max (displayExposure, 1e-9f)), 0.0f));
}

// the night's air through its whole depth, and a held body's disc: as shown (1: white)
static constexpr float NIGHT_AIR = 0.0055f, DISC_SHOWN = 0.75f;

float Scene::NightAir () const
{
	if (inProbe && !inFar) return 0.0f;
	const float e = std::log2 (std::max (displayExposure, 1e-9f)); // (after the exposure as the floor of light, FillFrameUniforms)
	return balanced * NIGHT_AIR * std::exp2 (-e + std::clamp (0.6f * (e - floorCap + 2.0f), -1.5f, 0.0f));
}

float Scene::DiscHeld (OBJHANDLE hBody) const
{
	if ((inProbe && !inFar) || balanced <= 0.0f || hBody == light.body || hBody == oapiCameraProxyGbody ()) return 1.0f;
	VECTOR3 pp;
	oapiGetGlobalPos (hBody, &pp);
	const double R = oapiGetSize (hBody), ang = 2.0 * R / std::max (length (pp - camPos), R);
	const double x = std::clamp ((0.030 - ang) / 0.015, 0.0, 1.0);
	if (x <= 0.0) return 1.0f;
	float alb[3];
	PlanetAlbedo (hBody, alb);
	const double shown = 1.4 * std::max ({ alb[0], alb[1], alb[2] }) * light.flux * light.flare * displayExposure;
	return shown > DISC_SHOWN ? (float)std::pow (shown / DISC_SHOWN, -0.97 * balanced * x * x * (3.0 - 2.0 * x)) : 1.0f;
}

double Scene::DayLight (const VECTOR3 &p, double sunShare) const
{
	auto lum = [](const float c[3]) { return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]; };
	const double lightFlux = light.flux * light.flare;
	double E = lum (ambientRGB);
	if (lightFlux <= 0.0) return E;
	double f = lightFlux * sunShare * SunVisibility (p) * DeckTransmittance (p, true);
	if (OBJHANDLE hp = oapiCameraProxyGbody ()) {
		if (hp != light.body && oapiPlanetHasAtmosphere (hp)) f *= AirClear (hp, p);
		double rgb[3], tot;
		VECTOR3 vec;
		BodyShine (p, rgb, vec, tot);
		E += tot;
	}
	return E + f;
}

double Scene::AirClear (OBJHANDLE hp, const VECTOR3 &p) const
{
	VECTOR3 pp;
	oapiGetGlobalPos (hp, &pp);
	ATMPARAM prm;
	oapiGetPlanetAtmParams (hp, length (p - pp), &prm);
	double zen = acos (std::clamp (dotp (unit (p - pp), unit (light.pos - p)), -1.0, 1.0)) * DEG;
	double am = zen < 92.0 ? 1.0 / (cos (zen * RAD) + 0.50572 * pow (std::max (96.07995 - zen, 1e-3), -1.6364)) : 40.0;
	return exp (-0.2 * prm.p / 101325.0 * am);
}

void Scene::MeterLight ()
{
	// where the camera is: over the ground, in an air
	nearGround = inAir = atGround = 0.0f;
	camHeight = 1e9;
	if (OBJHANDLE hp = oapiCameraProxyGbody ()) {
		VECTOR3 gp;
		MATRIX3 R;
		oapiGetGlobalPos (hp, &gp), oapiGetRotationMatrix (hp, &R);
		VECTOR3 P = tmul (R, camPos - gp);
		double r = std::max (length (P), 1.0), alt = r - oapiGetSize (hp);
		if (alt < 15e3) {
			alt -= oapiSurfaceElevation (hp, atan2 (P.z, P.x), asin (std::clamp (P.y / r, -1.0, 1.0)));
			double t = std::clamp ((150.0 - alt) / 120.0, 0.0, 1.0), g = std::clamp ((12e3 - alt) / 9e3, 0.0, 1.0);
			atGround = (float)(t * t * (3.0 - 2.0 * t));
			nearGround = inAir = (float)(g * g * (3.0 - 2.0 * g));
		}
		camHeight = alt;
		if (camHeight < 40e3 && oapiPlanetHasAtmosphere (hp)) inAir = std::max (inAir, (float)std::clamp ((40e3 - camHeight) / 25e3, 0.0, 1.0));
	}
	// the lights near (as shown at the last exposure; collected again as they are drawn, FillFrameUniforms)
	std::vector<LightSource> ls;
	for (auto &it : Visuals ()) it.second->CollectLights (ls);
	const bool localLights = LocalLights ();
	if (!localLights) ls.erase (std::remove_if (ls.begin (), ls.end (), [](const LightSource &l) { return !l.cabin; }), ls.end ());
	const size_t nCrash = ls.size (); // (from here on a crash's fires)
	if (crashFires && localLights) crashFires->CollectLights (this, ls);
	// engine flames: what they light in the view, by the mean of it. A ship's
	// own, seen from its cockpit, light nothing there; an attitude jet's
	// pulse moves no exposure
	flamePower = flamesSeen = 0.0f;
	const uint32_t inside = [&] { auto it = oapiCameraInternal () ? visuals.find (oapiCameraTarget ()) : visuals.end (); return it != visuals.end () ? it->second->Id () : 0u; } ();
	const VECTOR3 fwd = { camRot.m13, camRot.m23, camRot.m33 };
	const double corner = atan (tanAperture * sqrt (1.0 + (double)viewW * viewW / ((double)viewH * viewH)));
	for (size_t i = 0; i < ls.size (); i++) {
		const LightSource &l = ls[i];
		if (!(l.flame || i >= nCrash) || l.att[2] <= 0.0) continue;
		const double power = (0.2126 * l.col[0] + 0.7152 * l.col[1] + 0.0722 * l.col[2]) / l.att[2] / std::max (l.lit, 1e-10f);
		flamePower += (float)power;
		if (!l.flame || l.jet || (inside && l.owner == inside)) continue;
		const VECTOR3 r = l.pos - camPos;
		const double d = std::max (length (r), 5.0), off = acos (std::clamp (dotp (fwd, r / d), -1.0, 1.0));
		const double x = std::clamp ((corner + 0.6 - off) / 0.6, 0.0, 1.0);
		const double FLAME_SEEN = 2.7; // (RHO times 23, by a launch and a glider's take-off: smoke and ground throw their light about)
		flamesSeen += (float)(FLAME_SEEN * power / (d * d) * x * x * (3.0 - 2.0 * x));
	}
	MeterSubject (ls);
}

void Scene::MeterSubject (const std::vector<LightSource> &ls)
{
	const double RHO = 12.5 * PI / 330.0;
	// (over a ground with no air the Sun low lights the ground little, whatever it
	// gives a wall that faces it: the Moon's dusk had been black. A sunlit ship
	// in the picture still counts in full, subjectLit)
	double sunShare = 1.0;
	if (OBJHANDLE hp = oapiCameraProxyGbody (); hp && nearGround > 0.0f && hp != light.body && !oapiPlanetHasAtmosphere (hp)) {
		VECTOR3 gp;
		oapiGetGlobalPos (hp, &gp);
		sunShare += nearGround * (std::clamp (2.0 * dotp (unit (camPos - gp), unit (light.pos - camPos)), 0.006, 1.0) - 1.0);
	}
	cameraLit = (float)(RHO * DayLight (camPos, sunShare));
	subjectWeight = subjectOnScreen = subjectSeen = subjectLit = subjectGas = 0.0f;
	OBJHANDLE h = oapiCameraTarget ();
	// (the cockpit too, exposure plan G4: the same light shown the same in
	// both views - the frame's mean had made the cockpit 1 to 2 stops darker)
	const bool inside = oapiCameraInternal ();
	if (!h || oapiGetObjectType (h) != OBJTP_VESSEL) return;
	VECTOR3 p;
	oapiGetGlobalPos (h, &p);
	VECTOR3 toCam = camPos - p;
	double dist = length (toCam), R = oapiGetSize (h);
	VECTOR3 v = dist > 0.0 ? toCam / dist : _V(0, 0, 1);
	// its size on the screen: its bounding sphere's diameter in screen
	// heights, faded out off the screen (by the angle from the view's axis
	// past the screen's corner)
	double a = asin (std::min (1.0, R / dist));
	double diam = tan (a) / tanAperture;
	VECTOR3 fwd = { camRot.m13, camRot.m23, camRot.m33 };
	double off = acos (std::clamp (dotp (fwd, -v), -1.0, 1.0)) - a;
	double corner = atan (tanAperture * sqrt (1.0 + (double)viewW * viewW / ((double)viewH * viewH)));
	auto smooth = [](double x, double e0, double e1) { double t = std::clamp ((x - e0) / (e1 - e0), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); };
	const double on = 1.0 - smooth (off, corner, corner + 0.1);
	double w = smooth (diam, 0.03, 0.15) * on;
	subjectSeen = inside ? 0.0f : (float)(smooth (diam, 0.004, 0.02) * on);
	// (the cockpit: a dome facing back along the view - what lies ahead, as
	// lit from the camera's side; and going over to it close outside, within
	// the vessel's size of its centre: it had not been metered there at all,
	// the exposure jumping as the camera came near)
	if (inside) v = -fwd, w = 1.0;
	else if (dist < R) v = unit (v * smooth (dist / R, 0.2, 1.0) - fwd * (1.0 - smooth (dist / R, 0.2, 1.0) + 1e-6));
	subjectOnScreen = (float)w;
	if (auto it = visuals.find (h); it != visuals.end ())
		if (const VVessel *vv = dynamic_cast<VVessel*> (it->second.get ())) {
			SheathState gas;
			if (vv->Sheath (gas)) subjectGas = gas.glow;
		}
	if (w <= 0.0 && subjectSeen <= 0.0f) return;
	// the dome: a hemisphere facing the camera takes light from direction d
	// in proportion to its cross-section that way, (1 + cos) / 2
	auto dome = [&](const VECTOR3 &d) { return 0.5 * (1.0 + dotp (d, v)); };
	auto lum = [](const float c[3]) { return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]; };
	double E = 0.0, Es = 0.0, Ep = 0.0, Ea = 0.0, Etot = 0.0;
	const double lightFlux = light.flux * light.flare;
	OBJHANDLE hp = oapiCameraProxyGbody ();
	// the star: its flux, what blocks it, the air in front of it (Earth's
	// clear air about 0.2 optical depths at the zenith, as the pressure
	// over the surface's; the air mass of a low sun, Kasten & Young 1989)
	if (lightFlux > 0.0) {
		VECTOR3 s = unit (light.pos - p);
		double f = lightFlux * SunVisibility (p) * DeckTransmittance (p, true);
		// (in a hill's shadow it is metered as if HILL_STOPS less than the
		// sunlight fell on it, not by the little that does: with its fill light
		// it is readable, darker than in the Sun, and a sunlit mountain behind
		// it keeps its shape. ORBITER_VK_HILL_STOPS=stops, 0: as in the Sun)
		static const double hillStops = getenv ("ORBITER_VK_HILL_STOPS") ? atof (getenv ("ORBITER_VK_HILL_STOPS")) : 0.75;
		if (auto it = visuals.find (h); f > 0.0 && hillStops > 0.0 && it != visuals.end ())
			if (VVessel *vv = dynamic_cast<VVessel*> (it->second.get ())) {
				// (eased over a second: a knoll's shadow has an edge of a metre)
				const double seen = vv->SunOverHills (p), least = std::exp2 (-hillStops);
				subjectSun = subjectHill == h ? subjectSun + (seen - subjectSun) * std::min (1.0, vkc::FrameDt (oapiGetSysStep ()) / 0.8) : seen;
				subjectHill = h;
				f *= least + (1.0 - least) * subjectSun;
			}
		if (hp && hp != light.body && oapiPlanetHasAtmosphere (hp)) f *= AirClear (hp, p);
		E += f * dome (s), Etot += f;
	}
	Es = E;
	// planetshine, earthshine, moonlight and ring light (as FillFrameUniforms, at the subject)
	if (hp && lightFlux > 0.0) {
		VECTOR3 pp, sp = light.pos;
		oapiGetGlobalPos (hp, &pp);
		double rgb[3], tot;
		VECTOR3 vec;
		BodyShine (p, rgb, vec, tot);
		E += 0.5 * (tot + dotp (vec, v)), Etot += tot;
		auto it = visuals.find (hp);
		VPlanet *vp = it != visuals.end () ? dynamic_cast<VPlanet*>(it->second.get ()) : nullptr;
		float rl[3];
		VECTOR3 rdir;
		if (vp && vp->RingLight (p, sp, rl, rdir)) E += lum (rl) * lightFlux * dome (rdir), Etot += lum (rl) * lightFlux;
	}
	Ep = E - Es;
	// the skylight (from all about: the ambient at the camera)
	E += lum (ambientRGB), Etot += lum (ambientRGB);
	Ea = lum (ambientRGB);
	// the local lights: everything else's, and of its own only the
	// floodlights, spots that shine along or on to its own hull (not its
	// landing and docking lights, which shine away from it, nor the lamps
	// inside it): as they light it a third of its size away, over about an
	// eighth of what is in view. Without them a ship lit by its own lamps
	// in the dark blows out. From the cockpit those with maps of their own
	// (the bay's, the area lights under the hull) light nothing in view:
	// they had made the night outside black
	static const bool dbgOn = getenv ("ORBITER_VK_SUBJECT_LOG") != nullptr;
	const bool dbg = dbgOn && frameNo % 120 == 0;
	uint32_t self = 0;
	if (auto it = visuals.find (h); it != visuals.end ()) self = it->second->Id ();
	for (const LightSource &l : ls) {
		if (l.flame) continue; // (what flames light: flamesSeen, MeterLight)
		if (l.owner == self && self) {
			if (dbg) {
				const VECTOR3 r = l.pos - p;
				oapiWriteLogV ("subject meter: own light%s%s, %.1f m from its centre, colour %.3g %.3g %.3g, attenuation %.3g %.3g %.3g, range %.0f", l.flame ? ", flame" : "", l.spot ? ", spot" : "", length (r), l.col[0], l.col[1], l.col[2], l.att[0], l.att[1], l.att[2], l.range);
			}
			if (!l.spot || (inside && l.room) || length (l.pos + l.dir * (0.25 * R) - p) > 0.85 * R) continue;
			double d2 = 0.09 * R * R, e = 0.12 * lum (l.col) * std::min (1.0 / std::max (l.att[0] + l.att[1] * sqrt (d2) + l.att[2] * d2, 1e-4), 1.0);
			E += e, Etot += e;
			continue;
		}
		VECTOR3 r = l.pos - p;
		double d = length (r);
		if (d > l.range || d < 1e-3) continue;
		double at = std::min (1.0 / std::max (l.att[0] + l.att[1] * d + l.att[2] * d * d, 1e-4), 1.0);
		double x = std::clamp (1.0 - pow (d / l.range, 4.0), 0.0, 1.0);
		at *= x * x;
		if (l.spot) at *= smooth (dotp (-r / d, l.dir), cos (0.5 * l.penumbra), cos (0.5 * l.umbra));
		E += lum (l.col) * at * dome (r / d), Etot += lum (l.col) * at;
		if (dbg && at > 0.0) oapiWriteLogV ("subject meter: light owner %u (self %u) flame %d spot %d d %.1f col %.3g at %.3g", l.owner, self, (int)l.flame, (int)l.spot, d, lum (l.col), at);
	}
	if (dbg) oapiWriteLogV ("subject meter: star %.3g planet %.3g sky %.3g lights %.3g weight %.2f", Es, Ep, Ea, E - Es - Ep - Ea, w);
	if (dbg) oapiWriteLogV ("subject meter: exposure EV100 %.2f", std::log2 (4.0e4 / 1.2 / std::max ((double)displayExposure, 1e-9)));
	if (dbg && hp && hp != light.body) {
		// (where the subject is: the star's elevation over its body's horizon)
		VECTOR3 pp;
		oapiGetGlobalPos (hp, &pp);
		double el = asin (std::clamp (dotp (unit (p - pp), unit (light.pos - pp)), -1.0, 1.0)) * DEG;
		oapiWriteLogV ("subject meter: star elevation %.1f deg at the subject, altitude %.0f km", el, (length (p - pp) - oapiGetSize (hp)) * 1e-3);
	}
	if (dbg) {
		VECTOR3 fw = { camRot.m13, camRot.m23, camRot.m33 }, s = unit (light.pos - p);
		oapiWriteLogV ("subject meter: view %.4f %.4f %.4f, star %.4f %.4f %.4f, %.1f deg apart", fw.x, fw.y, fw.z, s.x, s.y, s.z, acos (std::clamp (dotp (fw, s), -1.0, 1.0)) * DEG);
	}
	// (lit from behind, nothing lighting the side in view - a silhouette
	// against what lights it: the frame metered, as for any silhouette)
	double q = Etot > 0.0 ? E / Etot : 0.0;
	if (dbg) oapiWriteLogV ("subject meter: front share %.3f", q);
	w *= smooth (q, 0.08, 0.25);
	subjectLogLum = (float)std::log2 (std::max (RHO * E, 1e-37));
	subjectLit = (float)(RHO * Etot);
	subjectWeight = (float)w;
}

void Scene::Levels (std::vector<std::pair<const char*, double>> &l) const
{
	auto put = [&](const char *name, size_t n) { l.push_back ({ name, (double)n }); };
	put ("visuals", visuals.size ());
	put ("lights", nLights);
	if (particles) {
		const ParticlePool &p = particles->Slots ();
		put ("particles", p.Allocated ()), put ("rings", p.Rings ()), put ("holes", p.Fragments ());
	}
	put ("streams", gc->ParticleStreams ().size ());
	if (plumes) put ("plumes", plumes->Count ());
	if (trails) put ("plasmatrails", trails->Count ());
	if (reentryTrails) put ("reentrytrail", reentryTrails->Count ()), put ("reentrytrailkm", (size_t)(reentryTrails->Length () / 1e3));
	if (tracks) put ("tracks", tracks->Segments ());
	if (waterFx) put ("water", waterFx->Count ());
	if (crashFires) put ("fires", crashFires->Count ());
	if (fireballs) put ("fireballs", fireballs->Count ());
	if (rt) {
		size_t b, i, r, t;
		rt->Counts (b, i, r, t);
		put ("blaskept", b), put ("rtinst", i), put ("rtgeo", r), put ("rttex", t);
	}
	if (tiles) put ("tileloads", tiles->Loader ().Outstanding ());
}

RTScene *Scene::RT () const
{
	return rt && rt->Enabled () ? rt.get() : nullptr;
}

void Scene::SetObjectMotion (const Mat4 &modelView, const Mat4 &prevModelView)
{
	// view space now -> object -> view space then -> clip then
	Mat4 m = Mat4::FromFloat (prevProj) * prevModelView * modelView.RigidInverse ();
	m.ToFloat (objMotion);
}

Mat4 Scene::PrevModelView (const VECTOR3 &gpos, const MATRIX3 &grot) const
{
	if (!havePrev) return ModelView (gpos, grot);
	return prevView * Mat4::FromRotTrans (grot, gpos - prevCamPos);
}

Mat4 Scene::ModelView (const VECTOR3 &gpos, const MATRIX3 &grot) const
{
	return view * Mat4::FromRotTrans (grot, gpos - camPos);
}

double Scene::PixelSize (double size, double dist) const
{
	if (dist <= size) return 1e10;
	return size / (dist * tanAperture) * viewH;
}

// ======================================================================
// Rendering

void Scene::WriteAODescriptors ()
{
	VkDescriptorImageInfo dii{ ao->Sampler(), ao->View(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
	for (uint32_t j = 0; j < 2 * vkc::FRAMES_IN_FLIGHT; j++) {
		uint32_t i = j % vkc::FRAMES_IN_FLIGHT;
		VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
		wr.dstSet = j < vkc::FRAMES_IN_FLIGHT ? frameSet[i] : probeFrameSet[i];
		wr.dstBinding = 3;
		wr.descriptorCount = 1;
		wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		wr.pImageInfo = &dii;
		vkUpdateDescriptorSets (ctx->device, 1, &wr, 0, nullptr);
	}
}

void Scene::WriteRTLightDescriptors ()
{
	// (without ray tracing: the occlusion image, never read)
	bool on = rtl && rtl->Enabled ();
	VkDescriptorImageInfo dii[2] = {
		{ on ? rtl->Sampler() : ao->Sampler(), on ? rtl->VisView() : ao->View(), on ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
		{ on ? rtl->Sampler() : ao->Sampler(), on ? rtl->LightView() : ao->View(), on ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
	for (uint32_t j = 0; j < 2 * vkc::FRAMES_IN_FLIGHT; j++) {
		uint32_t i = j % vkc::FRAMES_IN_FLIGHT;
		for (int k = 0; k < 2; k++) {
			VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
			wr.dstSet = j < vkc::FRAMES_IN_FLIGHT ? frameSet[i] : probeFrameSet[i];
			wr.dstBinding = 6 + k;
			wr.descriptorCount = 1;
			wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			wr.pImageInfo = &dii[k];
			vkUpdateDescriptorSets (ctx->device, 1, &wr, 0, nullptr);
		}
	}
}

void Scene::WriteSSRDescriptors ()
{
	// (the sets of the current frame slot are not in use)
	uint32_t fi = ctx->FrameIndex();
	VkDescriptorImageInfo dii{ ssr->Sampler(), ssr->View(), VK_IMAGE_LAYOUT_GENERAL };
	for (VkDescriptorSet set : { frameSet[fi], probeFrameSet[fi] }) {
		VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
		wr.dstSet = set;
		wr.dstBinding = 5;
		wr.descriptorCount = 1;
		wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		wr.pImageInfo = &dii;
		vkUpdateDescriptorSets (ctx->device, 1, &wr, 0, nullptr);
	}
}

void Scene::SetCityMap (VkTexture *const (&map)[5], OBJHANDLE hPlanet, const VECTOR3 &centre,
	const VECTOR3 &X, const VECTOR3 &Y, double fineSize, double coarseSize, double farSize, int rules)
{
	for (int k = 0; k < 5; k++) cityMap[k] = map[k];
	cityPlanet = hPlanet;
	cityCentre = centre, cityX = X, cityY = Y;
	citySize[0] = fineSize, citySize[1] = coarseSize, citySize[2] = farSize, cityRules = rules;
}

void Scene::WriteCityDescriptors ()
{
	// (the sets of the current frame slot are not in use)
	uint32_t fi = ctx->FrameIndex();
	VkTexture *t[5];
	// (the water's shelter: its texture as FillSwell last made it)
	VkTexture *ts = shelterTex ? shelterTex : cityNone;
	if (shelterBound[fi] != ts) {
		shelterBound[fi] = ts;
		VkDescriptorImageInfo si{ citySampler, ts->img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
		for (VkDescriptorSet set : { frameSet[fi], probeFrameSet[fi] }) {
			VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
			wr.dstSet = set;
			wr.dstBinding = 13;
			wr.descriptorCount = 1;
			wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			wr.pImageInfo = &si;
			vkUpdateDescriptorSets (ctx->device, 1, &wr, 0, nullptr);
		}
	}
	// (the light of the lamps of the base nearby)
	lampRef = LampMapRef ();
	double nearest = 1e30;
	for (auto &it : Visuals ()) it.second->CollectLampMap (lampRef, nearest);
	VkTexture *tl = lampRef.tex ? lampRef.tex : cityNone;
	if (lampBound[fi] != tl) {
		lampBound[fi] = tl;
		VkDescriptorImageInfo li{ citySampler, tl->img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
		for (VkDescriptorSet set : { frameSet[fi], probeFrameSet[fi] }) {
			VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
			wr.dstSet = set;
			wr.dstBinding = 14;
			wr.descriptorCount = 1;
			wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			wr.pImageInfo = &li;
			vkUpdateDescriptorSets (ctx->device, 1, &wr, 0, nullptr);
		}
	}
	for (int k = 0; k < 5; k++) t[k] = cityMap[k] ? cityMap[k] : cityNone;
	if (std::equal (t, t + 5, cityBound[fi])) return;
	for (int k = 0; k < 5; k++) cityBound[fi][k] = t[k];
	VkDescriptorImageInfo dii[5];
	for (int k = 0; k < 5; k++) dii[k] = { citySampler, t[k]->img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
	for (VkDescriptorSet set : { frameSet[fi], probeFrameSet[fi] }) {
		VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
		wr.dstSet = set;
		wr.dstBinding = 9;
		wr.descriptorCount = 5;
		wr.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		wr.pImageInfo = dii;
		vkUpdateDescriptorSets (ctx->device, 1, &wr, 0, nullptr);
	}
}

void Scene::ApplySettings ()
{
	const vkc::GfxSettings &g = vkc::Gfx ();
	bool single = ctx->sceneSamples == VK_SAMPLE_COUNT_1_BIT;
	if (ao) ao->enabled = g.ao;
	if (ssr) ssr->enabled = g.ssr && single;
	if (vclouds) vclouds->enabled = g.clouds;
	if (plumes) plumes->enabled = g.plumes, plumes->shimmer = g.shimmer && single;
	if (particles) particles->enabled = g.particles, particles->density = std::clamp (g.particleDensity, 1.0f, 16.0f);
	if (fsr) fsr->sharpness = g.sharpness;
}

void Scene::SkyOptionsChanged ()
{
	skySettings.LoadOptions (gc);
	if (galaxy) galaxy->SetStarLimit (skySettings.starLimit);
	if (starField) starField->SetLimit (skySettings.starLimit);
}

galactic::Observer Scene::SkyObserver () const
{
	galactic::Observer o;
	o.mjd = oapiGetSimMJD ();
	// ORBITER_VK_SKY_OBSERVER=x,y,z[,t]: heliocentric Galactic position [pc]
	// (for tests: the sky seen from elsewhere in the Galaxy), reached from
	// the Sun in t seconds of simulation time if given
	if (const char *e = getenv ("ORBITER_VK_SKY_OBSERVER")) {
		double t = 0.0;
		int n = sscanf (e, "%lf,%lf,%lf,%lf", &o.pos[0], &o.pos[1], &o.pos[2], &t);
		if (n >= 3) {
			if (n == 4 && t > 0.0) {
				double f = std::clamp (oapiGetSimTime () / t, 0.0, 1.0);
				for (auto &x : o.pos) x *= f;
			}
			return o;
		}
	}
	// (from the Sun)
	VECTOR3 sp = _V(0, 0, 0);
	if (hSun) oapiGetGlobalPos (hSun, &sp);
	double p[3] = { camPos.x - sp.x, camPos.y - sp.y, camPos.z - sp.z };
	galactic::GlobalToGalactic (p, o.pos);
	return o;
}

float Scene::StarBrightness ()
{
	return (float)SUN_DISC_RADIANCE;
}

void Scene::BeginFrame ()
{
	preExpLast = preExp;
	if (waterFx) waterFx->Update (); // (before the producers: EmitDust, UpdateTracks)
	uint32_t fi = ctx->FrameIndex();
	UpdateShelter ();
	WriteCityDescriptors ();
	if (ao->EnsureSize ()) WriteAODescriptors (), WriteRTLightDescriptors (); // the GPU is idle then
	if (rtl->EnsureSize (ao->PrepassView (), ao->VelocityView (), ao->MaterialView ())) WriteRTLightDescriptors ();
	ssr->EnsureSize (ao->PrepassView (), ao->MaterialView (), ao->VelocityView ());
	ssr->BeginFrame ();
	WriteSSRDescriptors ();
	EnsureReactiveMask ();
	displayDraws.clear ();
	// (before any of their sets are bound in this frame's commands)
	plumes->SetPrepass (ao->PrepassView ());
	particles->SetPrepass (ao->PrepassView ());
	{
		VkImageView pl, pz;
		plumes->LayerViews (pl, pz);
		particles->SetPlumeLayer (pl, pz);
	}
	plasma->SetPrepass (ao->PrepassView ());
	shocks->SetPrepass (ao->PrepassView ());
	fireballs->SetPrepass (ao->PrepassView ()); // (the settings applied, the half-size images made when first wanted; particles told of OcclusionView)
	tracks->BeginFrame (fi, camPos, camRot);
	if (rt) rt->BeginFrame (), rt->spread = !warmingUp && !vkc::FixedFrames ();
	ctx->GpuMark ("begin");
	if (galaxy) {
		// (a star's ring of dust within 2000 AU: the nearest; ecliptic,
		// right-handed: Orbiter's x, z, y)
		const double AU = 1.495978707e11;
		Zodiacal::Ring ring;
		double best = 2000.0 * AU;
		for (DWORD i = 0; i < oapiGetGbodyCount (); i++) {
			OBJHANDLE h = oapiGetGbodyByIndex (i);
			DUSTRINGINFO di;
			if (oapiGetObjectType (h) != OBJTP_STAR || !oapiGetDustRing (h, &di)) continue;
			VECTOR3 sp;
			oapiGetGlobalPos (h, &sp);
			VECTOR3 o = camPos - sp;
			double d = length (o);
			if (d >= best) continue;
			best = d;
			ring.obs[0] = o.x / AU, ring.obs[1] = o.z / AU, ring.obs[2] = o.y / AU;
			ring.axis[0] = di.axis.x, ring.axis[1] = di.axis.z, ring.axis[2] = di.axis.y;
			ring.radius = di.radius / AU, ring.width = di.width / AU, ring.fraction = di.fraction, ring.lum = di.luminosity;
		}
		galaxy->SetDustRing (ring);
		galaxy->Update (SkyObserver (), vkc::FrameDt (oapiGetSysStep ()));
		if (galaxy->Ready () && galaxy->Generation () != skyAmbientGen && skyAmbientScale > 0.0) {
			skyAmbientGen = galaxy->Generation ();
			if (skyambient::Diffuse (*galaxy, S10_RADIANCE, skyDiffuse)) {
				galactic::Observer o = SkyObserver ();
				double dx = o.pos[0] - skyStarsObs.pos[0], dy = o.pos[1] - skyStarsObs.pos[1], dz = o.pos[2] - skyStarsObs.pos[2];
				if (dx * dx + dy * dy + dz * dz < 1.0) {
					skyStarsShown = skyStars;
					for (int k = 0; k < 3; k++)
						if (skyStarRatio[k] < 0.0 && skyDiffuse.m[k][0] > 0.0) skyStarRatio[k] = skyStars.m[k][0] / skyDiffuse.m[k][0];
				} else
					for (int k = 0; k < 3; k++)
						for (int j = 0; j < 4; j++) skyStarsShown.m[k][j] = skyDiffuse.m[k][j] * (skyStarRatio[k] >= 0.0 ? skyStarRatio[k] : 0.3);
				const double *d = skyDiffuse.m[1], *t = skyStarsShown.m[1];
				oapiWriteLogV ("VulkanClient: night sky light (G, scene units): diffuse %.3g + stars %.3g mean, dipole (%.2g %.2g %.2g) + (%.2g %.2g %.2g)",
					d[0], t[0], d[1], d[2], d[3], t[1], t[2], t[3]);
			}
		}
	}
	ctx->GpuMark ("skybake");
	UpdateNearStars ();
	if (starField && skySettings.stars) {
		// (the Sun is drawn as a body; the catalogue's Sun only far from it,
		// where the observer is placed elsewhere)
		galactic::Observer o = SkyObserver ();
		// (relativistic view: the velocity in the Galactic frame, brightnesses seen moving)
		double G[3][3], bg[3] = { 0.0, 0.0, 0.0 };
		galactic::EclipticToGalactic (G);
		for (int i = 0; i < 3 && relOn; i++) bg[i] = G[i][0] * relBeta.x + G[i][1] * relBeta.y + G[i][2] * relBeta.z;
		// (the stars drawn as bodies left out: the Sun while bright, those near)
		std::vector<int> excl;
		for (const NearStar &s : nearStars) if (s.index >= 0) excl.push_back (s.index);
		starField->SetExcluded (excl);
		starField->Update (o, sunAsBody, bg);
		ctx->GpuMark ("starselect");
	}
	// the previous frame does not continue into this one (camera cut)
	cameraCut = DetectCameraCut ();

	// sub-pixel projection jitter for temporal anti-aliasing (Halton 2, 3)
	jitter[0] = jitter[1] = 0.0f;
	if (taaEnabled) {
		auto halton = [](uint32_t i, uint32_t b) {
			double f = 1.0, r = 0.0;
			for (; i; i /= b) { f /= b; r += f * (i % b); }
			return r;
		};
		if (useFsr) { // the upscaler's sequence (longer when upscaling)
			FsrUpscaler::Jitter (jitterIndex++, viewW, ctx->Extent().width, jitterPixels[0], jitterPixels[1]);
		} else {
			jitterIndex = jitterIndex % 16 + 1;
			jitterPixels[0] = (float)(halton (jitterIndex, 2) - 0.5);
			jitterPixels[1] = (float)(halton (jitterIndex, 3) - 0.5);
		}
		// (Vulkan clip space: y down, as pixel rows)
		jitter[0] = 2.0f * jitterPixels[0] / viewW;
		jitter[1] = 2.0f * jitterPixels[1] / viewH;
	}
	proj[8] = jitter[0]; // clip.xy += jitter * z (= w)
	proj[9] = jitter[1];
	// (the lensed sky: its rays at the jittered pixels)
	UpdateLens ();
	UpdateWarp ();
	ctx->GpuMark ("lens");
	if (!havePrev) {
		memcpy (prevProj, proj, sizeof(prevProj));
		prevProj[8] = prevProj[9] = 0.0f;
	}
	SetObjectMotion (Mat4::Identity (), Mat4::Identity ());

	// engine plumes (reflections march through them)
	auto tc0 = std::chrono::steady_clock::now ();
	plumes->BeginFrame (oapiGetSimTime ());
	for (auto &it : Visuals ()) it.second->CollectPlumes (*plumes);
	if (reentryTrails) reentryTrails->Lay (plumes->config);
	{
		// (ORBITER_VK_PROFILE: CPU time of the plume collection, surface tests included)
		static const bool profile = getenv ("ORBITER_VK_PROFILE") && atoi (getenv ("ORBITER_VK_PROFILE"));
		static double acc = 0.0;
		static int n = 0;
		acc += std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - tc0).count ();
		if (profile && ++n == 120) {
			oapiWriteLogV ("VulkanClient: plume collection (CPU) %.3f ms, %u plumes", acc / n, plumes->Count ());
			acc = 0.0, n = 0;
		}
	}
	ssr->SetPlumeSlot (plumes->Slot ());
	// crash fireballs (marched as volumes)
	fireballs->BeginFrame (particles->PxPerRad ());
	if (fireballs->enabled)
		for (auto &it : Visuals ()) it.second->CollectFireballs (*fireballs);
	// the hot air of fireballs and site fires (the heat shimmer)
	if (plumes->shimmer) {
		for (auto &it : Visuals ()) it.second->CollectHeat (*plumes);
		if (crashFires) crashFires->CollectHeat (this, *plumes);
	}

	// the exposure of this frame, from the light there (all that is drawn is drawn for it)
	MeterLight ();
	gc->CameraExposure ();
	preExp = vkc::PreExposed () ? std::clamp (displayExposure * PRE_EXP_WHITE, 1e-6f, 1e10f) : 1.0f;

	// frame uniforms
	FrameUniforms fu{};
	FillFrameUniforms (&fu);
	fu.probe[0] = probeFacesDone >= 6 ? 1.0f : 0.0f;
	fu.probe[1] = (float)(EnvProbe::LEVELS - 1);
	// (relativistic view: no screen-space reflections, occlusion or traced lighting: they
	// rebuild positions from the depth, where geometry is seen aberrated)
	fu.probe[2] = ssr->Valid () && !cameraCut && !relOn ? 1.0f : 0.0f;
	fu.probe[3] = ssr->debug ? 1.0f : 0.0f;
	fu.rt[0] = rtl->Enabled () && !relOn ? 1.0f : 0.0f;
	if (relOn) fu.aoParams[3] = 1.0f;
	fu.rt[1] = (float)RTLighting::SHADOWED_LIGHTS;
	lightTilesOn = LightTilesWanted ();
	fu.rt[2] = lightTilesOn ? 1.0f : 0.0f; // (the probe's: 0, its view is another)
	fu.rt[3] = (float)((ctx->RenderExtent ().width + LIGHT_TILE - 1) / LIGHT_TILE);
	memcpy (frameUbo[fi].mapped, &fu, sizeof(fu));
	UpdateCamAtmSet ();
}

void Scene::UpdateCamAtmSet ()
{
	// atmosphere of the planet the camera is at, for vessels and bases
	camAtmSet = atm->NoAtmosphereSet ();
	if (OBJHANDLE hp = oapiCameraProxyGbody ()) {
		auto it = visuals.find (hp);
		if (it != visuals.end())
			if (Atmosphere *a = it->second->GetAtmosphere ())
				camAtmSet = a->Set (); // also without atmosphere: the planet is reflected
	}
}

void Scene::PlanetAlbedo (OBJHANDLE hp, float alb[3])
{
	// Bond albedo and tint of the bodies most often seen up close
	char name[64];
	oapiGetObjectName (hp, name, 64);
	struct { const char *name; float a[3]; } tab[] = {
		{ "Earth", { 0.27f, 0.30f, 0.36f } }, { "Moon", { 0.12f, 0.12f, 0.11f } },
		{ "Mars", { 0.30f, 0.20f, 0.14f } }, { "Mercury", { 0.09f, 0.09f, 0.085f } },
		{ "Venus", { 0.78f, 0.72f, 0.58f } }, { "Jupiter", { 0.36f, 0.33f, 0.28f } },
		{ "Saturn", { 0.36f, 0.33f, 0.26f } }, { "Titan", { 0.27f, 0.22f, 0.14f } } };
	for (auto &t : tab)
		if (!strcmp (name, t.name)) { for (int k = 0; k < 3; k++) alb[k] = t.a[k]; return; }
	alb[0] = alb[1] = alb[2] = 0.25f;
}

int Scene::LampGlow (OBJHANDLE hPlanet, VECTOR3 p[4], double k[4]) const
{
	if (!lampRef.tex || !LocalLights () || oapiGetBasePlanet (lampRef.hBase) != hPlanet) return 0;
	ATMPARAM prm;
	oapiGetPlanetAtmParams (hPlanet, oapiGetSize (hPlanet), &prm);
	// (scattering 1e-4/m in the air at sea level, hazy; in a thin dusty one, Mars's, 3e-5)
	double beta = 1e-4 * std::min (prm.rho / 1.225, 2.0) + (prm.rho > 1e-3 && prm.rho < 0.1 ? 3e-5 : 0.0);
	// (not where the camera has opened for the night sky, EV100 -2 to -6: the
	// base some km behind the trees had washed it out)
	double ev = std::log2 (4.0e4 / 1.2 / std::max ((double)displayExposure, 1e-9));
	beta *= std::clamp ((ev + 6.0) / 4.0, 0.0, 1.0);
	if (beta <= 1e-9) return 0;
	VECTOR3 gp;
	MATRIX3 gr;
	ObservedPos (lampRef.hBase, gp);
	oapiGetRotationMatrix (lampRef.hBase, &gr);
	int n = 0;
	for (int i = 0; i < 4 && lampRef.flux[i] > 0.0; i++) {
		p[n] = gp + mul (gr, lampRef.at[i]) - camPos;
		// (half of what the lamps give is thrown back up, evenly about: I = flux / 8 pi [cd]; scattered
		// evenly too: 1 / 4 pi; the scene's unit 4e4 cd/m2)
		k[n++] = beta * lampRef.flux[i] / (8.0 * PI) / (4.0 * PI) / 4.0e4 * lampRef.night;
	}
	return lampRef.night > 0.0f ? n : 0;
}

void Scene::ComposeClouds ()
{
	float prm[20] = { OutP (), (float)(1.0 / std::max (std::fabs (ProjX ()), 1e-6)), (float)(1.0 / std::max (std::fabs (ProjY ()), 1e-6)), 0.0f };
	if (OBJHANDLE hp = oapiCameraProxyGbody ()) {
		VECTOR3 gp, p[4];
		double k[4];
		ObservedPos (hp, gp);
		// (seen from below the clouds: from above them the lamps' air is behind)
		double below = std::clamp ((3000.0 - (length (camPos - gp) - oapiGetSize (hp))) / 1500.0, 0.0, 1.0);
		for (int i = 0, n = below > 0.0 ? LampGlow (hp, p, k) : 0; i < n; i++) {
			VECTOR3 v = view.TransformPoint (p[i]);
			prm[4 + 4 * i] = (float)v.x, prm[5 + 4 * i] = (float)v.y, prm[6 + 4 * i] = (float)v.z, prm[7 + 4 * i] = (float)(k[i] * below);
		}
	}
	vclouds->Composite (prm);
}

double Scene::AtLampLight () const
{
	if (!lampRef.tex || !LocalLights ()) return 0.0;
	VECTOR3 gp;
	MATRIX3 gr;
	ObservedPos (lampRef.hBase, gp);
	oapiGetRotationMatrix (lampRef.hBase, &gr);
	double d = length (gp + mul (gr, _V(lampRef.x, 0, lampRef.z)) - camPos) - 0.5 * lampRef.size;
	return lampRef.night * std::clamp (1.0 - d / 4000.0, 0.0, 1.0);
}

double Scene::PlanetInSky () const
{
	OBJHANDLE hp = oapiCameraProxyGbody (), par = hp ? oapiGetGbodyParent (hp) : nullptr;
	if (!par || par == light.body) return 0.0;
	VECTOR3 gp, pp;
	oapiGetGlobalPos (hp, &gp), oapiGetGlobalPos (par, &pp);
	const VECTOR3 up = camPos - gp, to = pp - camPos;
	const double s = oapiGetSize (par) / std::max (length (to), 1.0), r = length (up);
	const double dip = std::sqrt (std::max (1.0 - std::pow (oapiGetSize (hp) / std::max (r, 1.0), 2), 0.0));
	const double seen = std::clamp ((dotp (up, to) / (r * length (to)) + dip + s) / (2.0 * s), 0.0, 1.0); // (over the horizon)
	const double t = std::clamp ((s - 0.026) / 0.044, 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t) * seen;
}

bool Scene::LocalLights () const
{
	const bool *p = (const bool*)gc->GetConfigParam (CFGPRM_LOCALLIGHT);
	return !p || *p;
}

void Scene::FillFrameUniforms (void *pfu)
{
	FrameUniforms &fu = *(FrameUniforms*)pfu;
	// the cities' road map: its centre and axes in view space
	if (cityMap[0] && cityMap[1] && cityMap[2] && cityPlanet) {
		MATRIX3 Rp;
		oapiGetRotationMatrix (cityPlanet, &Rp);
		VECTOR3 gp;
		oapiGetGlobalPos (cityPlanet, &gp);
		VECTOR3 o = view.TransformPoint (gp + mul (Rp, cityCentre) - camPos);
		VECTOR3 x = view.TransformPoint (mul (Rp, cityX)), y = view.TransformPoint (mul (Rp, cityY));
		for (int k = 0; k < 3; k++) fu.city[0][k] = (float)o.data[k], fu.city[1][k] = (float)x.data[k], fu.city[2][k] = (float)y.data[k];
		fu.city[0][3] = (float)cityRules;
		fu.city[3][0] = (float)(1.0 / citySize[0]), fu.city[3][1] = (float)(1.0 / citySize[1]), fu.city[3][2] = (float)(1.0 / citySize[2]);
	}
	fu.city[1][3] = cityNear[0], fu.city[2][3] = cityNear[1]; // (cityreach.glsl)
	fu.city[3][3] = cityAlt; // (the hand-off to the night light texture: with or without the maps)
	// relativistic view: the camera's velocity, its own vessel (seen as it is)
	if (relOn) {
		VECTOR3 bv = RelBetaView ();
		for (int k = 0; k < 3; k++) fu.relBeta[k] = (float)bv.data[k];
		fu.relBeta[3] = 1.0f;
		if (relSelf) {
			VECTOR3 sp;
			oapiGetGlobalPos (relSelf, &sp);
			VECTOR3 o = view.TransformPoint (sp - camPos);
			for (int k = 0; k < 3; k++) fu.relSelf[k] = (float)o.data[k];
			fu.relSelf[3] = (float)relSelfRad;
		}
	}
	fu.jitter[0] = jitter[0], fu.jitter[1] = jitter[1];
	fu.jitter[2] = (float)viewW, fu.jitter[3] = (float)viewH;
	FillSwell (pfu);
	fu.aoParams[0] = 1.0f / ao->Extent().width;
	fu.aoParams[1] = 1.0f / ao->Extent().height;
	fu.aoParams[2] = ao->directFrac;
	memcpy (fu.proj, proj, sizeof(proj));
	// the light: the Sun, or a star near the camera; in its colour, the
	// Sun's white, fading where its flux falls below the Sun's at 100 AU
	VECTOR3 sunDir = _V(1, 0, 0);
	if (hSun || !light.sun) {
		sunDir = light.pos - camPos;
		double len = length (sunDir);
		if (len > 0) sunDir /= len;
	}
	VECTOR3 sv = view.TransformPoint (sunDir);
	fu.sunDir[0] = (float)sv.x, fu.sunDir[1] = (float)sv.y, fu.sunDir[2] = (float)sv.z;
	float lightRGB[3];
	StarLightRGB (light.teff, lightRGB);
	double lightLum = 0.2126 * lightRGB[0] + 0.7152 * lightRGB[1] + 0.0722 * lightRGB[2];
	// (decision D6: the light at its real strength, its flux at the camera,
	// near a star or 40 AU out alike; the exposure follows)
	double lightScale = light.flux / std::max (lightLum, 1e-6);
	// (the extra lights: as bright as the light's white, times their flux
	// ratio, in their colours)
	double extraBase = lightScale * std::max (lightLum, 1e-6);
	lightScale *= light.flare; // (a flaring red dwarf: its light rises)
	for (int k = 0; k < 3; k++) fu.sunColor[k] = (float)(lightRGB[k] * lightScale);
	// relativistic view: the sunlight on the camera's own vessel in its frame,
	// from the aberrated direction, Doppler shifted (radiance), on a disc 1/D^2
	// the solid angle (irradiance)
	for (int k = 0; k < 4; k++) fu.relSunDir[k] = fu.sunDir[k], fu.relSunColor[k] = fu.sunColor[k];
	// a black hole's lens on the objects behind it
	for (int k = 0; k < 4; k++) fu.lens[k] = 0.0f;
	if (lensOn) {
		VECTOR3 hv = view.TransformPoint (lensPos - camPos);
		fu.lens[0] = (float)hv.x, fu.lens[1] = (float)hv.y, fu.lens[2] = (float)hv.z, fu.lens[3] = (float)lensM;
	}
	if (relOn) {
		double b2 = dotp (relBeta, relBeta), g = 1.0 / std::sqrt (1.0 - b2), nb = dotp (sunDir, relBeta);
		VECTOR3 nv = view.TransformPoint (AberratedDir (sunDir));
		for (int k = 0; k < 3; k++) fu.relSunDir[k] = (float)nv.data[k];
		// (a black body of T seen at D: one of D T)
		double D = g * (1.0 + nb);
		float c[3];
		StarDiscRGB (light.teff * D, c);
		for (int k = 0; k < 3; k++) fu.relSunColor[k] = (float)(c[k] * lightScale / (D * D));
	}
	// ambient light: skylight in daylight inside an atmosphere (tinted
	// with the sky colour). (Decision D8: no fill light; what is in shadow is lit by real light
	// only - skylight, planetshine, the local lights. The skylight and
	// planetshine below are relative to the light at 1 AU: scaled by its
	// flux)
	const double lightFlux = light.flux * light.flare;
	groundFill = (float)GroundFill (camPos);
	fu.camera[3] = fillLight; // (the picture style's fill light, a share of the sunlight: PostFX::Look)
	fu.camera[1] = OutP (), fu.camera[2] = 1.0f / OutP (); // (the pre-exposure P and 1/P, M3)
	{
		double rgb[3], tot;
		VECTOR3 vec;
		BodyShine (camPos, rgb, vec, tot, true);
		if (length (vec) > 0.0) {
			VECTOR3 dv = view.TransformPoint (unit (vec));
			fu.skyBodyDir[0] = (float)dv.x, fu.skyBodyDir[1] = (float)dv.y, fu.skyBodyDir[2] = (float)dv.z;
			for (int k = 0; k < 3; k++) fu.skyBodyLight[k] = (float)rgb[k];
		}
	}
	// (the stars' light on the ground and the bases: near the ground only, see frame.glsl)
	if (!inProbe) fu.skyBodyDir[3] = atGround;
	if (!inProbe) farHold = FarHold (camHeight);
	// (the picture style's floor of light: as bright as the exposure asks,
	// like a cockpit's displays (CockpitGain); the real light is there besides)
	{
		// (in full to two stops below the exposure the light there allows (floorCap), less from there on: the water beside a lit city stays dark;
		// but a ship before a planet's bright rings is seen too)
		const float e = std::log2 (std::max (displayExposure, 1e-9f));
		fu.skyBodyLight[3] = inProbe && !inFar ? 0.0f : floorLight * std::exp2 (-e + std::clamp (0.6f * (e - floorCap + 2.0f), -1.5f, 0.0f));
	}
	fu.camera[0] = inProbe && !inFar ? 0.0f : farHold;
	// the night sky's light: its moments turned from the Galactic frame into view space
	if (galaxy && skyAmbientScale > 0.0) {
		double G[3][3];
		galactic::EclipticToGalactic (G);
		skyambient::Moments m = skyDiffuse;
		m.Add (skyStarsShown);
		for (int k = 0; k < 3; k++) {
			VECTOR3 e = _V(0, 0, 0);
			for (int i = 0; i < 3; i++) e += _V(G[i][0], G[i][1], G[i][2]) * m.m[k][1 + i];
			VECTOR3 v = view.TransformPoint (e) * (2.0 / 3.0);
			fu.skyAmb[k][0] = (float)(v.x * skyAmbientScale), fu.skyAmb[k][1] = (float)(v.y * skyAmbientScale), fu.skyAmb[k][2] = (float)(v.z * skyAmbientScale);
			fu.skyAmb[k][3] = (float)(m.m[k][0] * skyAmbientScale);
		}
	}
	// the reflections' probe: the surroundings of the focus vessel, and of
	// what is near it only (a night runway mirrored the daylight about a
	// vessel elsewhere)
	if (OBJHANDLE hT = oapiCameraTarget ()) {
		VECTOR3 p;
		oapiGetGlobalPos (hT, &p);
		VECTOR3 v = view.TransformPoint (p - camPos);
		fu.probePos[0] = (float)v.x, fu.probePos[1] = (float)v.y, fu.probePos[2] = (float)v.z;
		fu.probePos[3] = (float)(1.0 / std::max (PROBE_RANGE, 4.0 * oapiGetSize (hT)));
	}
	fu.ambient[0] = fu.ambient[1] = fu.ambient[2] = 0.0f;
	if (!inProbe) softSunRadius = 0.0; // (C3: only the main view sets it)
	if (OBJHANDLE hp = oapiCameraProxyGbody ()) {
		const ATMCONST *ac = oapiPlanetHasAtmosphere (hp) ? oapiGetPlanetAtmConstants (hp) : nullptr;
		if (ac && ac->rho0 > 0.0) {
			VECTOR3 pp;
			oapiGetGlobalPos (hp, &pp);
			ATMPARAM prm;
			oapiGetPlanetAtmParams (hp, length (camPos - pp), &prm);
			double f = 0.35 * std::sqrt (std::clamp (prm.rho / ac->rho0, 0.0, 1.0)) * Sunlight (camPos) * lightFlux;
			char pname[64];
			oapiGetObjectName (hp, pname, 64);
			float sky[3], tint[3];
			// (the skylight in the star's colour)
			StarLightRGB (light.teff, tint);
			double tl = std::max (1e-6, 0.2126 * tint[0] + 0.7152 * tint[1] + 0.0722 * tint[2]);
			if (OvercastSkylight (pname, sky)) { // (under a cloud deck or haze: lit mostly by the sky)
				double d = std::sqrt (std::clamp (prm.rho / ac->rho0, 0.0, 1.0)) * Sunlight (camPos) * lightFlux;
				// The haze passes on part of the light from about the sun
				// (Atmosphere.cpp OVERCAST), drawn as a soft directional light
				// (atmosphere.glsl SurfaceSunlight). Its share on level ground
				// at the camera is taken out of the skylight here, so the
				// ground's light (and the exposure) stays the same. overcast
				// gives the shaders the skylight part (shaped by the surface's
				// orientation) and the source's size (soft shadows).
				OvercastSun os;
				if (OvercastSunlight (pname, os)) {
					double h = length (camPos - pp) - oapiGetSize (hp);
					double mu = dotp (unit (camPos - pp), sunDir);
					auto smooth = [] (double x, double deck) { double t = std::clamp (x / deck, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); };
					double c = smooth (std::max (h, 0.0), os.deck);
					double m = std::max (mu, 1e-3);
					double share = mu > 0.0 ? (1.0 - c) * os.share * m * std::exp (-os.falloff * (1.0 / m - 1.0)) : 0.0;
					double disc = 0.0047; // (as RenderPrepass's sunRadius)
					if (hSun || !light.sun)
						disc = asin (std::min (1.0, light.radius / std::max (length (light.pos - camPos), 1.0)));
					double theta = (1.0 - c) * os.radius + c * disc;
					for (int k = 0; k < 3; k++) {
						float E = (float)(d * sky[k] * tint[k] / tl * (1.0 - share));
						fu.ambient[k] += E;
						fu.overcast[k] = E;
					}
					// (above the deck the sun's own disc: no soft shadows, no widened highlights - every
					// pixel took the soft path in orbit about Venus or Titan, code review m5)
					fu.overcast[3] = c < 1.0 ? (float)tan (theta) : 0.0f;
					if (!inProbe && c < 1.0) softSunRadius = theta;
				} else
					for (int k = 0; k < 3; k++) fu.ambient[k] += (float)(d * sky[k] * tint[k] / tl);
			} else {
				fu.ambient[0] += (float)(f * ac->color0.x * tint[0] / tl);
				fu.ambient[1] += (float)(f * ac->color0.y * tint[1] / tl);
				fu.ambient[2] += (float)(f * ac->color0.z * tint[2] / tl);
			}
		}
	}
	if (const float s = SunsetShare (oapiCameraProxyGbody ()); s > 0.0f) {
		// (the picture style's sunset: the sky's light is the same at every height of the Sun and goes out with
		// its disc, in two minutes from a white runway to a black one. Here it sinks before, by half until 3
		// degrees, to a tenth at the horizon - the last sunlight shows, the shade is cool -, where the light
		// of dusk takes over (frame.glsl DuskAir). Not high in the air)
		VECTOR3 pp;
		oapiGetGlobalPos (oapiCameraProxyGbody (), &pp);
		const VECTOR3 up = camPos - pp;
		const float t = std::clamp ((float)(9e3 - (length (up) - oapiGetSize (oapiCameraProxyGbody ()))) / 6e3f, 0.0f, 1.0f);
		const float h = std::clamp ((float)(1.0 - dotp (unit (up), unit (light.pos - pp)) / 0.052), 0.0f, 1.0f);
		const float q = SunsetRich (oapiCameraProxyGbody ()); // (a richer evening's sky is itself warm; the light of dusk brighter, frame.glsl)
		const float k = std::exp2 (-s * (0.8f + (2.5f + 0.7f * std::min (q, 1.0f)) * h * h * (3.0f - 2.0f * h)) * t * t * (3.0f - 2.0f * t));
		fu.ambient[0] *= k * (1.0f - 0.03f * s + 0.16f * q), fu.ambient[1] *= k * (1.0f - 0.05f * q), fu.ambient[2] *= k * (1.0f + 0.03f * s - 0.19f * q);
	}
	for (int k = 0; k < 3; k++) ambientRGB[k] = fu.ambient[k];
	// (w: the ambient's share left on the night side, at the camera: the
	// terrain's rule (tile_main.glsl: no skylight, a fraction of the ambient
	// level for the moon and the stars), for what is lit at the camera's
	// place without a surface normal of its own (the particles); 1 in
	// sunlight)
	fu.ambient[3] = 1.0f;
	if (OBJHANDLE hp = oapiCameraProxyGbody ()) {
		VECTOR3 pp;
		oapiGetGlobalPos (hp, &pp);
		const VECTOR3 down = view.TransformPoint (unit (pp - camPos));
		fu.down[0] = (float)down.x, fu.down[1] = (float)down.y, fu.down[2] = (float)down.z, fu.down[3] = oapiPlanetHasAtmosphere (hp) ? 2.0f : 1.0f;
		double s = std::clamp ((dotp (unit (camPos - pp), sunDir) + 0.25) / 0.25, 0.0, 1.0);
		fu.ambient[3] = (float)std::max (0.15 + 0.85 * s * s * (3.0 - 2.0 * s), SunVisibility (camPos));
		// (contrails: at night about a fifth, so that they darken or lighten
		// the sky by no more than that)
		if (particles) particles->contrailNight = 0.22f + 0.78f * std::clamp ((fu.ambient[3] - 0.15f) / 0.85f, 0.0f, 1.0f);
	}
	// sunlight reflected by the planet nearby (a Lambertian sphere, by its phase)
	if (OBJHANDLE hp = oapiCameraProxyGbody ())
		if (hp != light.body && light.flux > 0.0) {
			VECTOR3 pp, sp = light.pos;
			oapiGetGlobalPos (hp, &pp);
			double R = oapiGetSize (hp);
			VECTOR3 toP = pp - camPos;
			double d = std::max (length (toP), R);
			double alpha = acos (std::clamp (dotp (unit (sp - pp), unit (camPos - pp)), -1.0, 1.0));
			double phase = (sin (alpha) + (PI - alpha) * cos (alpha)) / PI;
			double e = (R / d) * (R / d) * phase;
			float alb[3];
			PlanetAlbedo (hp, alb);
			VECTOR3 dv = view.TransformPoint (toP / length (toP));
			// (from its sunlit part as seen from here, near or far, and the
			// bodies about it: earthshine on the Moon, moonlight)
			double rgb[3] = { e * alb[0] * lightFlux, e * alb[1] * lightFlux, e * alb[2] * lightFlux };
			VECTOR3 pdir = unit (toP);
			{
				double tot;
				VECTOR3 vec;
				BodyShine (camPos, rgb, vec, tot);
				e = 0.2126 * rgb[0] + 0.7152 * rgb[1] + 0.0722 * rgb[2];
				if (length (vec) > 0.0) pdir = unit (vec), dv = view.TransformPoint (pdir);
			}
			fu.planetDir[0] = (float)dv.x, fu.planetDir[1] = (float)dv.y, fu.planetDir[2] = (float)dv.z;
			fu.planetDir[3] = (float)std::min (1.0, R / d);
			for (int k = 0; k < 3; k++) fu.planetLight[k] = (float)rgb[k];
			fu.planetLight[3] = e > 1e-5 ? 1.0f : 0.0f;
			// and by its rings: one source with the planet's, from where the
			// two shine on average (the rings a broad source)
			auto it = visuals.find (hp);
			VPlanet *vp = it != visuals.end () ? dynamic_cast<VPlanet*>(it->second.get ()) : nullptr;
			float rl[3];
			VECTOR3 rdir;
			if (vp && vp->RingLight (camPos, sp, rl, rdir)) {
				double ePl = (rgb[0] + rgb[1] + rgb[2]) / std::max (lightFlux, 1e-30), eRg = rl[0] + rl[1] + rl[2];
				VECTOR3 dg = unit (pdir * ePl + rdir * eRg);
				VECTOR3 dv2 = view.TransformPoint (dg);
				fu.planetDir[0] = (float)dv2.x, fu.planetDir[1] = (float)dv2.y, fu.planetDir[2] = (float)dv2.z;
				fu.planetDir[3] = (float)std::max ((double)fu.planetDir[3], eRg > ePl ? 0.5 : 0.0);
				for (int k = 0; k < 3; k++) fu.planetLight[k] += (float)(rl[k] * lightFlux);
				fu.planetLight[3] = 1.0f;
				static double lastLog = -1e9;
				if (oapiGetSysTime () - lastLog > 10.0) {
					lastLog = oapiGetSysTime ();
					oapiWriteLogV ("VulkanClient: ring light %.4f %.4f %.4f (planet's %.4f)", rl[0], rl[1], rl[2], ePl / 3.0);
				}
			}
		}
	auto shadowUniforms = [this](const ShadowMap &sm, float *mat, float *prm) {
		sm.ReceiverMatrix (camPos, camRot).ToFloat (mat);
		double texel = sm.TexelSize ();
		prm[0] = 1.0f;
		prm[1] = (float)(1.5 * texel);                       // normal offset [m]
		prm[2] = (float)(texel / (6.0 * sm.Radius()));       // depth bias (one texel in depth units)
		prm[3] = 1.0f / ShadowMap::SIZE;
	};
	for (int i = 0; i < SHADOW_CASCADES; i++)
		if (shadowValid[i]) shadowUniforms (*shadows[i], fu.shadowMat[i], fu.shadowParams[i]);
	// the light of a base's lamps on the ground about it
	fu.lampMap[0][3] = 0.0f;
	if (lampRef.tex && LocalLights ()) {
		VECTOR3 gp;
		MATRIX3 gr;
		ObservedPos (lampRef.hBase, gp);
		oapiGetRotationMatrix (lampRef.hBase, &gr);
		VECTOR3 c = view.TransformPoint (gp + mul (gr, _V(lampRef.x, 0, lampRef.z)) - camPos);
		VECTOR3 ax[2] = { view.TransformPoint (mul (gr, _V(1, 0, 0))), view.TransformPoint (mul (gr, _V(0, 0, 1))) };
		fu.lampMap[0][0] = (float)c.x, fu.lampMap[0][1] = (float)c.y, fu.lampMap[0][2] = (float)c.z, fu.lampMap[0][3] = (float)(1.0 / lampRef.size);
		for (int k = 0; k < 2; k++) fu.lampMap[k + 1][0] = (float)ax[k].x, fu.lampMap[k + 1][1] = (float)ax[k].y, fu.lampMap[k + 1][2] = (float)ax[k].z;
		fu.lampMap[1][3] = lampRef.night;
	}
	// local light sources, nearest to the camera first
	std::vector<LightSource> ls;
	for (auto &it : Visuals ()) it.second->CollectLights (ls);
	// (EnableLocalLights = FALSE in Orbiter.cfg: none but a cabin's own, or it would be black)
	const bool localLights = LocalLights ();
	if (!localLights) ls.erase (std::remove_if (ls.begin (), ls.end (), [](const LightSource &l) { return !l.cabin; }), ls.end ());
	if (crashFires && localLights) crashFires->CollectLights (this, ls);
	// lightning in a gas giant's storms (the flashes of the last frame)
	for (const VolumetricClouds::Flash &fl : vclouds->Flashes ()) {
		if (fl.brightness <= 0.01) continue;
		// (through the clouds between: the beam, shadowed by the vessels'
		// meshes, and the diffused light, from all about: ambient)
		double dir = 1.0, dif = 0.0;
		DeckPath (fl.gpos, camPos, dir, dif);
		const float tint[3] = { 0.80f, 0.86f, 1.0f };
		double d2 = dotp (fl.gpos - camPos, fl.gpos - camPos);
		for (int k = 0; k < 3; k++) {
			float a = (float)(0.6 * dif * fl.brightness * 1.2e10 * tint[k] / (d2 + 25e6));
			fu.ambient[k] += a;
		}
		if (dir < 1e-4) continue;
		LightSource l{};
		l.pos = fl.gpos, l.dir = _V(0, 1, 0);
		for (int k = 0; k < 3; k++) l.col[k] = (float)(dir * fl.brightness * 1.2e10 * tint[k]);
		l.range = 300e3;
		l.att[0] = 25e6, l.att[1] = 0.0, l.att[2] = 1.0; // (inverse square, softened within 5 km)
		l.spot = false;
		l.owner = 0, l.shadowOfs = 0.0;
		ls.push_back (l);
	}
	std::sort (ls.begin(), ls.end(), [this](const LightSource &a, const LightSource &b) {
		return length (a.pos - camPos) - std::max (a.range, a.sortRange) < length (b.pos - camPos) - std::max (b.range, b.sortRange);
	});
	// the extra lights first (directional, ray traced shadows: the first four)
	int ne = 0;
	for (const StarLight &x : extraLights) {
		VECTOR3 r = x.pos - camPos;
		double d = std::max (length (r), 1.0);
		VECTOR3 dv = view.TransformPoint (r / d);
		float rgb[3];
		StarLightRGB (x.teff, rgb);
		double lum = std::max (0.2126 * rgb[0] + 0.7152 * rgb[1] + 0.0722 * rgb[2], 1e-6);
		double sc = extraBase / lum * x.flux / std::max (light.flux, 1e-30) * x.flare;
		auto &u = fu.lights[ne++];
		u = {};
		u.pos[3] = 1e30f;
		u.dir[0] = (float)dv.x, u.dir[1] = (float)dv.y, u.dir[2] = (float)dv.z, u.dir[3] = 3.0f;
		for (int k = 0; k < 3; k++) u.col[k] = (float)(rgb[k] * sc);
		u.att[3] = (float)std::asin (std::min (1.0, x.radius / d)); // (its angular radius: soft shadows)
	}
	int nl = (int)std::min (ls.size(), (size_t)(MAX_LIGHTS - ne));
	fu.lightCount[0] = (float)(nl + ne);
	// (those with maps of their own after the others: the rays per pixel are for the first four)
	std::stable_partition (ls.begin(), ls.begin() + nl, [](const LightSource &l) { return !l.room; });
	const bool roomView = !inProbe && !inView;
	// (what glows outside a cabin's windows: among those with rays, or it would shine through the walls)
	for (int i = 0; i < nl; i++)
		if (ls[i].window) {
			const int to = std::min (nl - 1, RTLighting::SHADOWED_LIGHTS - 1 - ne);
			if (to >= 0) std::rotate (ls.begin () + std::min (i, to), ls.begin () + (i > to ? i : i + 1), ls.begin () + std::max (i, to) + 1);
			else ls[i].col[0] = ls[i].col[1] = ls[i].col[2] = 0.0f;
			break;
		}
	if (roomView) rooms->Begin ();
	if (!inProbe && !inView) nLights = ls.size () + ne;
	if (rtl && !inProbe && !inView) rtl->outside = false, rtl->glow = 0, rtl->lightPeak = ne ? 1e30f : 0.0f;
	for (int i = 0; i < nl; i++) {
		const LightSource &l = ls[i];
		VECTOR3 p = view.TransformPoint (l.pos - camPos), d = view.TransformPoint (l.dir);
		auto &u = fu.lights[ne + i];
		u.pos[0] = (float)p.x, u.pos[1] = (float)p.y, u.pos[2] = (float)p.z, u.pos[3] = (float)l.range;
		u.dir[0] = (float)d.x, u.dir[1] = (float)d.y, u.dir[2] = (float)d.z, u.dir[3] = l.spot ? 2.0f : 1.0f;
		for (int k = 0; k < 3; k++) u.col[k] = l.col[k], u.att[k] = (float)l.att[k];
		u.col[3] = l.smoke;
		u.att[3] = l.spot ? (float)cos (0.5 * l.umbra) : (float)l.radius; // (a point light: its source's radius)
		u.spot[0] = (float)cos (0.5 * l.penumbra);
		u.spot[1] = (float)l.owner;
		const int slot = l.room && !relOn ? rooms->Slot (l.room, roomView ? ne + i : -1) : -1;
		u.spot[2] = slot >= 0 ? -1.0f - slot : (float)l.shadowOfs;
		u.spot[3] = l.flame ? 1.0f : l.cabin ? -1.0f : 0.0f;
		if (l.window) u.dir[3] = 3.0f, u.pos[3] = 1e30f; // (as a star: its direction, its angular radius)
		if (rtl && !inProbe && !inView && slot < 0 && ne + i < RTLighting::SHADOWED_LIGHTS) { // (slot: a map of its own, no rays)
			if (!l.cabin) rtl->outside = true;
			if (l.window) rtl->glow = ne + i + 1;
			// (as rtlight_trace.comp's shadowCut has it, at the light; the points of a vessel's flames count together)
			float peak = (0.2126f * u.col[0] + 0.7152f * u.col[1] + 0.0722f * u.col[2]) / std::max (u.att[0], 1.0f);
			rtl->lightPeak = std::max (rtl->lightPeak, peak * (l.spot || !(u.att[3] > 0.0f) ? 1.0f : (float)RTLighting::SHADOWED_LIGHTS));
		}
	}
	// the flames the smoke volume's light is occluded towards
	// (smoke_resolve.comp): the brightest vessel's (its flames' points by
	// their power, inverse square: col / att.z, summed), a point of them and
	// the farthest from it (soft shadows), and the next vessel's
	fu.lightCount[1] = fu.lightCount[2] = fu.lightCount[3] = -1.0f;
	{
		auto flame = [&](int i) { return fu.lights[i].dir[3] < 1.5f && fu.lights[i].att[3] > 0.0f && fu.lights[i].att[2] > 0.0f; };
		auto power = [&](int i) { const float *c = fu.lights[i].col; return (0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]) / fu.lights[i].att[2]; };
		float best[2] = { 0.0f, 0.0f };
		int pick[2] = { -1, -1 };
		for (int i = ne; i < ne + nl; i++) {
			if (!flame (i)) continue;
			float sum = 0.0f;
			bool first = true;
			for (int j = ne; j < ne + nl; j++)
				if (flame (j) && fu.lights[j].spot[1] == fu.lights[i].spot[1]) {
					if (j < i && power (j) >= power (i)) first = false;
					sum += power (j);
				}
			if (!first) continue; // (each vessel once: by its brightest point)
			if (sum > best[0]) best[1] = best[0], pick[1] = pick[0], best[0] = sum, pick[0] = i;
			else if (sum > best[1]) best[1] = sum, pick[1] = i;
		}
		if (pick[0] >= 0) {
			fu.lightCount[1] = (float)pick[0];
			float far = 1.0f;
			for (int j = ne; j < ne + nl; j++) {
				if (!flame (j) || fu.lights[j].spot[1] != fu.lights[pick[0]].spot[1]) continue;
				float d = 0.0f;
				for (int k = 0; k < 3; k++) d += (fu.lights[j].pos[k] - fu.lights[pick[0]].pos[k]) * (fu.lights[j].pos[k] - fu.lights[pick[0]].pos[k]);
				if (d > far * far) far = std::sqrt (d), fu.lightCount[2] = (float)j;
			}
		}
		if (pick[1] >= 0) fu.lightCount[3] = (float)pick[1];
		// the dust and smoke shadowing that vessel's flames: a grid around
		// the middle of its flames (their points by power), along the
		// ground, reaching below them (a hovering ship's dust on the ground
		// under it), its transmittance towards there (ParticleSystem)
		fu.flameOcc[0][3] = -1.0f;
		ParticleSystem::FlameBox fb{};
		// (ORBITER_VK_FLAME_DUST=0: none - testing)
		static const bool flameDust = !getenv ("ORBITER_VK_FLAME_DUST") || atoi (getenv ("ORBITER_VK_FLAME_DUST"));
		if (pick[0] >= 0 && particles && flameDust) {
			float owner = fu.lights[pick[0]].spot[1];
			VECTOR3 c{};
			double w = 0.0;
			for (int j = ne; j < ne + nl; j++)
				if (flame (j) && fu.lights[j].spot[1] == owner) {
					double pw = power (j);
					c += _V(fu.lights[j].pos[0], fu.lights[j].pos[1], fu.lights[j].pos[2]) * pw, w += pw;
				}
			OBJHANDLE hp = oapiCameraProxyGbody ();
			if (w > 0.0 && hp && length (c / w) < 3000.0) {
				c /= w;
				VECTOR3 lg = camPos + mul (camRot, c), pp;
				oapiGetGlobalPos (hp, &pp);
				VECTOR3 up = unit (lg - pp);
				VECTOR3 ax = crossp (up, fabs (up.y) < 0.9 ? _V(0, 1, 0) : _V(1, 0, 0));
				ax = unit (ax);
				VECTOR3 ay = crossp (up, ax);
				const double HX = ParticleSystem::FLAME_HALF_W, HZ = ParticleSystem::FLAME_HALF_H;
				fb.on = true, fb.centre = lg - up * (0.5 * HZ);
				// (the shadows towards each of its flames' points, by power - towards
				// their middle alone, the dust lit up in a few frames as that point
				// rose out of the dense dust at the jets' feet)
				for (int j = ne; j < ne + nl && fb.n < ParticleSystem::FLAME_POINTS; j++)
					if (flame (j) && fu.lights[j].spot[1] == owner) {
						fb.light[fb.n] = camPos + mul (camRot, _V(fu.lights[j].pos[0], fu.lights[j].pos[1], fu.lights[j].pos[2]));
						fb.weight[fb.n++] = power (j);
					}
				fb.ax = ax, fb.ay = ay, fb.az = up;
				VECTOR3 cv = view.TransformPoint (fb.centre - camPos);
				VECTOR3 av[3] = { view.TransformPoint (ax) / (2.0 * HX), view.TransformPoint (ay) / (2.0 * HX), view.TransformPoint (up) / (2.0 * HZ) };
				fu.flameOcc[0][0] = (float)cv.x, fu.flameOcc[0][1] = (float)cv.y, fu.flameOcc[0][2] = (float)cv.z, fu.flameOcc[0][3] = owner;
				for (int k = 0; k < 3; k++)
					fu.flameOcc[k + 1][0] = (float)av[k].x, fu.flameOcc[k + 1][1] = (float)av[k].y, fu.flameOcc[k + 1][2] = (float)av[k].z, fu.flameOcc[k + 1][3] = 0.0f;
			}
		}
		if (particles && !inProbe) particles->SetFlameBox (fb); // (the main view's: the probe's camera fills these again after Simulate)
	}
	Mat4::FromRotTrans (camRot, _V(0, 0, 0)).ToFloat (fu.viewToGlobal);
	// runways with markings of the bases near the camera
	// and landing pads
	std::vector<RunwayGpu> rws;
	std::vector<PadGpu> pads;
	std::vector<MarkGpu> marks;
	for (auto &it : Visuals ()) it.second->CollectGroundMarks (rws, pads, marks);
	memcpy (fu.runways, rws.data(), std::min (rws.size(), (size_t)MAX_RUNWAYS) * sizeof(RunwayGpu));
	memcpy (fu.pads, pads.data(), std::min (pads.size(), (size_t)MAX_PADS) * sizeof(PadGpu));
	memcpy (fu.marks, marks.data(), std::min (marks.size(), (size_t)MAX_MARKS) * sizeof(MarkGpu));
}


void Scene::RenderPrepass ()
{
	// The scene's depth starts as the prepass's: its surfaces hidden behind
	// nearer ones are not shaded (the terrain under the vessels, the far
	// side of hills). The scene's vertices are placed exactly as the
	// prepass's (invariant positions; the same transforms and meshes), so
	// that what is seen passes its depth test as before. The prepass draws
	// into the scene's depth buffer itself (a copy cost 0.1 ms). The cities'
	// buildings are in it too, so that the ground they hide is not shaded
	// (they go one by one, building.vert, nothing dithered).
	// (ORBITER_VK_CITY_DEPTH=0: into a copy of their own after it, as before)
	// (ORBITER_VK_DEPTH_REUSE=0: the scene's depth cleared, as before)
	static const bool depthReuse = [] { const char *e = getenv ("ORBITER_VK_DEPTH_REUSE"); return !e || atoi (e) != 0; }();
	bool reuse = depthReuse && ctx->sceneSamples == VK_SAMPLE_COUNT_1_BIT
		&& ao->Extent ().width == ctx->RenderExtent ().width && ao->Extent ().height == ctx->RenderExtent ().height;
	static const bool cityDepth = [] { const char *e = getenv ("ORBITER_VK_CITY_DEPTH"); return !e || atoi (e) != 0; }();
	depthKept = reuse;
	deferBuildings = reuse && !cityDepth;
	deferredBuildings.clear ();
	// (planet surfaces were prepared before the shadow maps)
	vkc::Target sd = ctx->SceneDepthTarget ();
	ao->BeginPrepass (reuse ? &sd : nullptr);
	for (auto &it : Visuals ()) {
		const bool ground = dynamic_cast<VPlanet*>(it.second.get ()) != nullptr;
		if (ground && warpAll) continue; // (seen only through the warp field: nothing stands where it is)
		objOwner = it.second->Id ();
		VECTOR3 v{};
		if (it.second->Handle ()) oapiGetGlobalVel (it.second->Handle (), &v);
		objVel[0] = (float)v.x, objVel[1] = (float)v.y, objVel[2] = (float)v.z;
		objGround = ground;
		it.second->Render (RenderPass::Depth);
	}
	objOwner = 0;
	objVel[0] = objVel[1] = objVel[2] = 0.0f;
	objGround = false;
	deferBuildings = false;
	if (reuse) {
		ctx->EndTarget ();
		ctx->SceneDepthDrawn ();
	}
	if (reuse && !deferredBuildings.empty ()) {
		ctx->CopySceneDepthTo (ao->DepthImage ());
		ao->ResumePrepass ();
		VkCommandBuffer cmd = ctx->Cmd();
		VkDescriptorSet fset = FrameSet ();
		VkDescriptorSet tset = gc->TexMgr()->White()->set, ms = gc->TexMgr()->DefaultMapSet();
		vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, buildPrepass);
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 1, 1, &tset, 0, nullptr);
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 3, 1, &ms, 0, nullptr);
		for (const DeferredBuildings &d : deferredBuildings) {
			VkBuffer vbs[2] = { d.vb, d.inst };
			VkDeviceSize ofs[2] = { 0, d.instOfs };
			vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 2, 1, &d.atmSet, 0, nullptr);
			vkCmdBindVertexBuffers (cmd, 0, 2, vbs, ofs);
			vkCmdBindIndexBuffer (cmd, d.ib, 0, VK_INDEX_TYPE_UINT16);
			vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(d.pr), d.pr);
			vkCmdDrawIndexed (cmd, d.nIndex, d.count, d.firstIndex, 0, 0);
		}
	}
	deferredBuildings.clear ();
	ctx->EndTarget ();
	ctx->GpuMark ("prepass");
	BuildLightTiles ();
	if (lightTilesOn) ctx->GpuMark ("light tiles");
	if (OBJHANDLE hp = oapiCameraProxyGbody ())
		if (VObject *pv = GetVisual (hp))
			if (Atmosphere *a = pv->GetAtmosphere ()) a->UpdateTables ();
	// the sky-view table of the air the camera is in (a look trade,
	// ORBITER_VK_SKY_LUT=1): the sky pass's light from it
	if (atm->SkyLutOn ())
		if (OBJHANDLE hp = oapiCameraProxyGbody ())
			if (VObject *pv = GetVisual (hp))
				if (Atmosphere *a = pv->GetAtmosphere ()) { a->ComputeSkyLut (); ctx->GpuMark ("sky lut"); }
	if (ao->enabled && !rtl->Enabled () && !relOn) ao->Compute (proj[0], -proj[5]);
	ctx->GpuMark ("ao");
	if (rt && rt->Enabled ()) {
		rt->Build ();
		ctx->GpuMark ("rt build");
		if (rtl->Enabled () && !relOn) {
			double sunRadius = 0.0047;
			if (hSun || !light.sun) // (the light's disc)
				sunRadius = asin (std::min (1.0, light.radius / std::max (length (light.pos - camPos), 1.0)));
			if (softSunRadius > sunRadius) sunRadius = softSunRadius; // (under an overcast: the light's apparent source, soft shadows)
			rooms->Trace (frameSet[ctx->FrameIndex()], rt->Set (), rt->TextureSet ());
			ctx->GpuMark ("room lamps");
			rtl->exposure = plumes->exposure; // (the last frame's display exposure: VulkanClient)
			rtl->inCabin = cabinDrawn && oapiCameraInternal (), cabinDrawn = false;
			rtl->Compute (frameSet[ctx->FrameIndex()], rt->Set (), rt->TextureSet (), proj[0], -proj[5], jitter, (float)sunRadius, cameraCut);
			ctx->GpuMark ("rt lighting");
		}
		ssr->SetRTSets (frameSet[ctx->FrameIndex()], rt->Set (), rt->TextureSet (), camAtmSet);
	}
	ssr->colScale = preExp / preExpLast, ssr->preExp = preExp;
	ssr->cityWater = cityMap[4] && cityAlt < 8500.0f; // (prepass_tile.frag)
	if (!relOn) ssr->Compute (proj[0], -proj[5], jitter, cameraCut);
	ctx->GpuMark ("ssr");
	{
		VkDescriptorSet rtSets[2] = { rt && rt->Enabled () ? rt->Set () : VK_NULL_HANDLE, rt && rt->Enabled () ? rt->TextureSet () : VK_NULL_HANDLE };
		VECTOR3 sunDir = _V(1, 0, 0);
		if (hSun || !light.sun) sunDir = unit (light.pos - camPos);
		// the sea field of the camera's planet (W3): this frame's slopes into its images
		if (OBJHANDLE hp = oapiCameraProxyGbody ())
			if (VObject *pv = GetVisual (hp))
				if (Atmosphere *a = pv->GetAtmosphere ()) a->UploadOcean (ctx->Cmd (), camPos);
		particles->Simulate (frameState.Now (), sunDir, frameSet[ctx->FrameIndex()], camAtmSet, rtSets[0] ? rtSets : nullptr, oapiGetSimTime ());
		particles->RenderScreenSmoke (frameSet[ctx->FrameIndex()], camRot, proj);
		ctx->GpuMark ("particles");
	}
	if (!relOn) RenderVolumetricClouds (); // (relativistic view: it marches through the depth seen)
	ctx->GpuMark ("clouds");
}

bool Scene::Carries (OBJHANDLE hShip, OBJHANDLE h)
{
	for (int depth = 0; depth < 4 && h && oapiGetObjectType (h) == OBJTP_VESSEL; depth++) {
		const VESSEL *v = oapiGetVesselInterface (h);
		OBJHANDLE up = nullptr;
		for (DWORD i = 0, n = v->AttachmentCount (true); i < n && !up; i++) up = v->GetAttachmentStatus (v->GetAttachmentHandle (true, i));
		if (up == hShip) return true;
		h = up;
	}
	return false;
}

void Scene::RenderProbe ()
{
	if (!probeEnabled) return;
	OBJHANDLE hT = oapiCameraTarget ();
	if (!hT || oapiGetObjectType (hT) != OBJTP_VESSEL) { probeFacesDone = 0; return; }
	if (hT != probeTarget) probeTarget = hT, probeFacesDone = 0;
	VECTOR3 pos;
	oapiGetGlobalPos (hT, &pos);

	// camera of the cube face (Vulkan face order +x -x +y -y +z -z): right,
	// up and forward axes (global frame)
	static const VECTOR3 F[6][3] = {
		{ {0,0,-1}, {0,1,0}, {1,0,0} },  { {0,0,1}, {0,1,0}, {-1,0,0} },
		{ {1,0,0}, {0,0,-1}, {0,1,0} },  { {1,0,0}, {0,0,1}, {0,-1,0} },
		{ {1,0,0}, {0,1,0}, {0,0,1} },   { {-1,0,0}, {0,1,0}, {0,0,-1} } };
	int f = probeFace;
	const VECTOR3 &r = F[f][0], &u = F[f][1], &fw = F[f][2];

	// save the main view
	VECTOR3 sCamPos = camPos;
	MATRIX3 sCamRot = camRot;
	Mat4 sView = view;
	float sProj[16];
	memcpy (sProj, proj, sizeof(proj));
	uint32_t sW = viewW, sH = viewH;
	double sTan = tanAperture;
	VkDescriptorSet sAtm = camAtmSet;
	bool sClouds = cloudsActive;

	camPos = pos;
	camRot = { r.x, u.x, fw.x,  r.y, u.y, fw.y,  r.z, u.z, fw.z }; // columns: camera axes
	MATRIX3 vt = { camRot.m11, camRot.m21, camRot.m31, camRot.m12, camRot.m22, camRot.m32, camRot.m13, camRot.m23, camRot.m33 };
	view = Mat4::FromRotTrans (vt, _V(0, 0, 0));
	memset (proj, 0, sizeof(proj));
	proj[0] = 1.0f, proj[5] = -1.0f, proj[11] = 1.0f, proj[14] = (float)nearPlane; // 90 degrees
	viewW = viewH = EnvProbe::SIZE;
	tanAperture = 1.0;
	cloudsActive = false;
	inProbe = true;

	FrameUniforms fu{};
	float sJit[2] = { jitter[0], jitter[1] };
	jitter[0] = jitter[1] = 0.0f;
	FillFrameUniforms (&fu);
	jitter[0] = sJit[0], jitter[1] = sJit[1];
	fu.aoParams[3] = 1.0f; // no ambient occlusion
	fu.probe[0] = 0.0f;    // reflections from the analytic environment
	memcpy (probeFrameUbo[ctx->FrameIndex()].mapped, &fu, sizeof(fu));
	UpdateCamAtmSet ();

	vkc::Target ft = probe->FaceTarget (), fd = probe->FaceDepth ();
	ctx->SetSceneRedirect (&ft, &fd);
	ctx->BindScene (true);
	// (no stars: at the probe's resolution they would cover the sky with
	// speckle, and their reflections are too faint to see)
	for (auto &it : Visuals ()) it.second->RenderSky ();
	// (nor what it carries: the lit module in a payload bay, a metre from the middle the probe is taken from, was mirrored
	// by the whole hull through its walls - bleached cream by night, its markings gone)
	for (auto &it : Visuals ())
		if (it.first != hT && !Carries (hT, it.first)) it.second->Render (RenderPass::Opaque);
	ctx->GpuMark ("probe opaque");
	ctx->BindScene (true);
	for (auto &it : Visuals ()) // cloud layers (vessel exhaust and glass are left out)
		if (dynamic_cast<VPlanet*>(it.second.get())) it.second->Render (RenderPass::Transparent);
	ctx->SetSceneRedirect (nullptr, nullptr);
	probe->StoreFace (f);
	probe->Prefilter ();

	// restore the main view
	inProbe = false;
	camPos = sCamPos, camRot = sCamRot, view = sView;
	memcpy (proj, sProj, sizeof(proj));
	viewW = sW, viewH = sH, tanAperture = sTan;
	camAtmSet = sAtm, cloudsActive = sClouds;
	probeFace = (probeFace + 1) % 6;
	if (probeFacesDone < 6) probeFacesDone++;
}

bool Scene::CockpitOf (OBJHANDLE hVessel) const
{
	return (!inView || viewCabin) && oapiCameraInternal () && oapiCameraTarget () == hVessel;
}

OBJHANDLE Scene::OwnCockpit () const
{
	OBJHANDLE h = oapiCameraTarget ();
	return h && CockpitOf (h) ? h : nullptr;
}

bool Scene::RaysInCabin () const
{
	return rtl && rtl->Enabled () && !relOn;
}

bool Scene::CabinOf (const VESSEL *vessel) const
{
	if (CockpitOf (vessel->GetHandle ())) return true;
	if ((inView && !viewCabin) || !oapiCameraInternal ()) return false;
	const OBJHANDLE ship = oapiCameraTarget ();
	for (DWORD i = 0, n = vessel->AttachmentCount (true); i < n; i++)
		if (ship && vessel->GetAttachmentStatus (vessel->GetAttachmentHandle (true, i)) == ship) return true;
	return false;
}

void Scene::SetInside (bool on)
{
	hiddenGroups = on ? VkMesh::GRP_HIDDEN | VkMesh::GRP_OUTSIDE : VkMesh::GRP_HIDDEN;
}

bool Scene::RequestView (const RENDERVIEWSPEC &spec)
{
	const VkTexture *t = (const VkTexture*)spec.surf;
	if (ctx->sceneSamples != VK_SAMPLE_COUNT_1_BIT || !t->renderTarget || oapiGetObjectType (spec.hVessel) != OBJTP_VESSEL) return false;
	for (auto &v : viewAsked) if (v.surf == spec.surf) { v = spec; return true; }
	viewAsked.push_back (spec);
	return true;
}

void Scene::DropView (const VkTexture *surf)
{
	viewAsked.erase (std::remove_if (viewAsked.begin (), viewAsked.end (), [surf](const RENDERVIEWSPEC &v) { return v.surf == (SURFHANDLE)surf; }), viewAsked.end ());
}

bool Scene::RenderView ()
{
	const bool rest = viewDrawn;
	viewDrawn = false;
	if (viewAsked.empty () || rest || relOn) return false;
	const RENDERVIEWSPEC spec = viewAsked.front ();
	viewAsked.erase (viewAsked.begin ());
	if (!oapiIsVessel (spec.hVessel) || !GetVisual (spec.hVessel)) return false;
	VkTexture *surf = (VkTexture*)spec.surf;
	viewDrawn = true;

	// save the main view
	const VECTOR3 sCamPos = camPos;
	const MATRIX3 sCamRot = camRot;
	const Mat4 sView = view;
	float sProj[16], sJit[2] = { jitter[0], jitter[1] };
	memcpy (sProj, proj, sizeof(proj));
	const uint32_t sW = viewW, sH = viewH;
	const double sTan = tanAperture;
	const VkDescriptorSet sAtm = camAtmSet;
	const bool sClouds = cloudsActive;
	bool sShadow[SHADOW_CASCADES];
	memcpy (sShadow, shadowValid, sizeof(sShadow));

	// the camera (global frame): right, up, forward
	MATRIX3 R;
	VECTOR3 vpos;
	oapiGetRotationMatrix (spec.hVessel, &R);
	oapiGetGlobalPos (spec.hVessel, &vpos);
	const VECTOR3 fw = unit (mul (R, spec.dir)), r = unit (crossp (mul (R, spec.up), fw)), u = crossp (fw, r);
	camPos = vpos + mul (R, spec.pos);
	camRot = { r.x, u.x, fw.x,  r.y, u.y, fw.y,  r.z, u.z, fw.z };
	const MATRIX3 vt = { r.x, r.y, r.z,  u.x, u.y, u.z,  fw.x, fw.y, fw.z };
	view = Mat4::FromRotTrans (vt, _V(0, 0, 0));
	viewW = surf->width, viewH = surf->height;
	tanAperture = std::tan (0.5 * spec.fov);
	memset (proj, 0, sizeof(proj));
	proj[0] = (float)(viewH / (tanAperture * viewW)), proj[5] = (float)(-1.0 / tanAperture), proj[11] = 1.0f, proj[14] = (float)nearPlane;
	jitter[0] = jitter[1] = 0.0f;
	cloudsActive = false;
	inProbe = inView = true, viewCabin = (spec.flags & RENDERVIEW_CABIN) != 0;

	// its shadows: a map about the vessel (the traced ones belong to the main view's pixels)
	if (rtl && rtl->Enabled ()) {
		for (bool &v : shadowValid) v = false;
		if (hSun && Sunlight (vpos) > 0.0) {
			shadows[0]->Begin (vpos, std::clamp (2.0 * oapiGetSize (spec.hVessel), SHADOW_RADIUS_MIN, SHADOW_RADIUS_MAX), unit (light.pos - vpos));
			for (auto &it : Visuals ()) it.second->RenderShadow (*shadows[0]);
			shadows[0]->End ();
			shadowValid[0] = true;
		}
	}

	FrameUniforms fu{};
	FillFrameUniforms (&fu);
	fu.aoParams[3] = 1.0f; // no ambient occlusion
	fu.probe[0] = probeFacesDone >= 6 ? 1.0f : 0.0f;
	fu.probe[1] = (float)(EnvProbe::LEVELS - 1);
	memcpy (probeFrameUbo[ctx->FrameIndex()].mapped, &fu, sizeof(fu));
	UpdateCamAtmSet ();

	viewCam->Size (viewW, viewH);
	const vkc::Target ct = viewCam->Color (), dt = viewCam->Depth ();
	ctx->SetSceneRedirect (&ct, &dt);
	ctx->BindScene (true);
	for (auto &it : Visuals ()) it.second->RenderSky ();
	for (auto &it : Visuals ()) it.second->Render (RenderPass::Opaque);
	ctx->BindScene (true);
	for (int k = 0; k < 2; k++) // (the cloud layers, then glass and flames before them)
		for (auto &it : Visuals ())
			if ((dynamic_cast<VPlanet*>(it.second.get()) != nullptr) == (k == 0)) it.second->Render (RenderPass::Transparent);
	ctx->SetSceneRedirect (nullptr, nullptr);

	// (another camera, or none for a while: its exposure is there at once)
	const double now = oapiGetSysTime ();
	const bool cut = viewLast.surf != spec.surf || now - viewTime > 1.0 || length (viewLast.pos - spec.pos) > 0.5 || dotp (unit (viewLast.dir), unit (spec.dir)) < 0.9;
	viewCam->Develop (surf->AsTarget (), cut ? -1.0f : (float)(now - viewTime), viewCabin);
	viewLast = spec, viewTime = now;

	// restore the main view
	inProbe = inView = viewCabin = false;
	camPos = sCamPos, camRot = sCamRot, view = sView;
	memcpy (proj, sProj, sizeof(proj));
	jitter[0] = sJit[0], jitter[1] = sJit[1];
	viewW = sW, viewH = sH, tanAperture = sTan;
	camAtmSet = sAtm, cloudsActive = sClouds;
	memcpy (shadowValid, sShadow, sizeof(sShadow));
	ctx->GpuMark ("vessel camera");
	return true;
}

bool Scene::LightTilesWanted () const
{
	// (ORBITER_VK_LIGHT_TILES=0: every surface pixel loops over all lights)
	static const bool off = [] { const char *e = getenv ("ORBITER_VK_LIGHT_TILES"); return e && *e && !atoi (e); }();
	VkExtent2D e = ctx->RenderExtent ();
	uint32_t n = ((e.width + LIGHT_TILE - 1) / LIGHT_TILE) * ((e.height + LIGHT_TILE - 1) / LIGHT_TILE);
	// (a relativistic or lensed view: the tiles' frusta are not where the
	// positions are)
	return !off && lightTilePipe && !relOn && !lensOn && n <= LIGHT_TILES_MAX
		&& ao->Extent ().width == e.width && ao->Extent ().height == e.height;
}

void Scene::BuildLightTiles ()
{
	if (!lightTilesOn) return;
	if (ao->PrepassView () != lightTilePrepass) {
		if (lightTilePrepass) vkDeviceWaitIdle (ctx->device); // (the set may be in use)
		lightTilePrepass = ao->PrepassView ();
		VkDescriptorImageInfo ii{ lightTileSampler, lightTilePrepass, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
		VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
		w.dstSet = lightTileSet, w.dstBinding = 0, w.descriptorCount = 1;
		w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w.pImageInfo = &ii;
		vkUpdateDescriptorSets (ctx->device, 1, &w, 0, nullptr);
	}
	ctx->EndTarget ();
	VkCommandBuffer cmd = ctx->Cmd ();
	VkExtent2D e = ctx->RenderExtent ();
	int32_t pc[4] = { (int32_t)e.width, (int32_t)e.height, (int32_t)((e.width + LIGHT_TILE - 1) / LIGHT_TILE), 0 };
	VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	mb.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT; // (the last frame's reads of this slot's buffer: fenced; the prepass)
	mb.srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
	mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
	mb.dstAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
	VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dep.memoryBarrierCount = 1;
	dep.pMemoryBarriers = &mb;
	vkCmdPipelineBarrier2 (cmd, &dep);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, lightTilePipe);
	VkDescriptorSet s[2] = { frameSet[ctx->FrameIndex()], lightTileSet };
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_COMPUTE, lightTileLayout, 0, 2, s, 0, nullptr);
	vkCmdPushConstants (cmd, lightTileLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), pc);
	vkCmdDispatch (cmd, (uint32_t)pc[2], (e.height + LIGHT_TILE - 1) / LIGHT_TILE, 1);
	mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
	mb.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
	mb.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
	mb.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
	vkCmdPipelineBarrier2 (cmd, &dep);
}

bool Scene::SunOnScreen (float uv[2]) const
{
	// (the lens flare's ghosts are a compact source's: none of an accretion
	// disc, spread over the sky)
	if (light.flux <= 0.0 || light.disc) return false;
	VECTOR3 sp = light.pos;
	VECTOR3 v = unit (sp - camPos);
	if (!WarpSeen (v)) return false;
	v = ViewDir (v);
	if (v.z <= 1e-3) return false;
	uv[0] = (float)(0.5 + 0.5 * proj[0] * v.x / v.z);
	uv[1] = (float)(0.5 + 0.5 * proj[5] * v.y / v.z);
	return uv[0] > -0.2f && uv[0] < 1.2f && uv[1] > -0.2f && uv[1] < 1.2f;
}

namespace {

/// How much of a star's disc (angular radius rs) the terrain of a body leaves
/// to a place o (the body's frame), towards d
double TerrainClearance (OBJHANDLE hp, double R, double top, const VECTOR3 &o, const VECTOR3 &d, double rs, std::vector<ElevationTile> *tiles, const std::atomic<bool> &stop)
{
	constexpr double STEP = 0.004, SPACING = 0.02; // (of the distance: the steps close over the ground, the samples of the data)
	int have = 99; // (the finest level asked for: one more than the data had, not a copy of a tile for each level it has not)
	auto height = [&] (double t) { // (of the line over the ground)
		const VECTOR3 p = o + d * t;
		const double r = length (p);
		const double lng = atan2 (p.z, p.x), lat = asin (std::clamp (p.y / r, -1.0, 1.0));
		// the core's level l has 2^l tiles of 256 samples from pole to pole and
		// is asked for as l + 7. Between two levels, by the distance: no jump
		// of a ridge as the place moves
		const double want = std::clamp (std::log2 (PI * R / (SPACING * t * 256.0)), 1.0, 14.0);
		double e = 0.0;
		for (int k = 0; k < 2; k++) {
			const int l = std::min ((int)want + k, have);
			int got = 0;
			const double ek = oapiSurfaceElevationEx (hp, lng, lat, l + 7, tiles, nullptr, &got);
			if (got && got - 7 < l) have = std::max (got - 7, 0) + 1;
			else if (got && l == have) have++;
			e += ek * (k ? want - floor (want) : 1.0 - (want - floor (want)));
		}
		return r - R - e;
	};
	double clear = 1.0, at = 0.0, before = 0.0, after = 0.0, last = 30.0; // (the least angle over the ground, where, the steps about it)
	for (double t = 30.0; t < 3e5 && !stop; ) {
		const VECTOR3 p = o + d * t;
		if (length (p) - R > top && dotp (p, d) > 0.0) break;
		const double h = height (t), c = h / t;
		if (after == 0.0 && at > 0.0) after = t;
		if (c < clear) clear = c, at = t, before = last, after = 0.0;
		if (clear < -4.0 * rs) return 0.0;
		last = t;
		// (farther where the ground is far below: slopes to 60 degrees or so)
		t += std::max (STEP * t, 0.5 * (h - 2.0 * rs * t));
	}
	// the crest itself, between the steps: without it a ridge came and went as
	// the steps moved over it
	if (at > 0.0 && clear < 4.0 * rs) {
		double a = before, b = after > 0.0 ? after : at;
		for (int round = 0; round < 2 && !stop; round++) {
			const double w = (b - a) / 8.0;
			for (int i = 0; i <= 8; i++) {
				const double t = a + w * i, c = height (t) / t;
				if (c < clear) clear = c, at = t;
			}
			a = std::max (at - w, before), b = std::min (at + w, std::max (after, at));
		}
	}
	return std::clamp (0.5 + 0.5 * clear / rs, 0.0, 1.0);
}

}

double Scene::TerrainSunVisibility (const VECTOR3 &gpos, HillSight &h)
{
	// (the ground's elevation along the line from the place to the star; at
	// most ten times a second, at once after a jump, the answer eased over
	// 0.1 s: the lens's stray light had shone through hills. On a thread: some
	// 15 tiles, 1-7 ms each if not yet read; waited for with a fixed frame
	// time only)
	if (h.frame == frameNo) return h.seen < 0.005 ? 0.0 : h.seen;
	h.frame = frameNo;
	const bool fixed = vkc::FrameDt (-1.0) >= 0.0;
	const double dt = vkc::FrameDt (oapiGetSysStep ());
	OBJHANDLE hp = oapiCameraProxyGbody ();
	double seen = 1.0;
	bool snap = h.seen < 0.0;
	h.wait -= dt;
	if (hp && hp != light.body) {
		VECTOR3 pp;
		oapiGetGlobalPos (hp, &pp);
		const double R = oapiGetSize (hp);
		const double *me = (const double*)oapiGetObjectParam (hp, OBJPRM_PLANET_MAXELEVATION);
		const double top = me ? *me : 0.0;
		const VECTOR3 rel = gpos - pp, d = unit (light.pos - gpos);
		const double r0 = length (rel), mu = dotp (rel, d) / r0;
		if (top > 0.0 && r0 - R < top && mu < 0.8) {
			auto take = [&] {
				h.target = h.job.get ();
				if (h.jobBody != h.body) h.body = h.jobBody, snap = true;
			};
			if (h.job.valid () && h.job.wait_for (std::chrono::seconds (0)) == std::future_status::ready) take ();
			MATRIX3 rot;
			oapiGetRotationMatrix (hp, &rot);
			const VECTOR3 o = tmul (rot, rel), dl = tmul (rot, d);
			if (!h.job.valid () && (hp != h.body || h.wait <= 0.0 || length (o - h.from) > 1000.0)) {
				// (32 tiles: the levels crossed, some two tiles each; read as needed)
				if (!h.tiles) h.tiles.reset (InitTileCache (32), ReleaseTileCache);
				if (!h.stop) h.stop = std::make_shared<std::atomic<bool>> (false);
				const double rs = std::max (asin (std::min (1.0, light.radius / length (light.pos - gpos))), 1e-4);
				h.job = std::async (std::launch::async, [hp, R, top, o, dl, rs, tiles = h.tiles, stop = h.stop] {
					return TerrainClearance (hp, R, top, o, dl, rs, tiles.get (), *stop);
				});
				h.jobBody = hp, h.from = o, h.wait = 0.1;
				if (fixed) take ();
			}
			seen = hp == h.body ? h.target : h.first;
		}
	}
	if (snap) h.seen = seen;
	h.seen += (seen - h.seen) * std::min (1.0, dt / 0.1);
	return h.seen < 0.005 ? 0.0 : h.seen;
}

bool Scene::SunAtLens (float dir[3], double &irr)
{
	irr = 0.0;
	if (light.flux <= 0.0 || light.disc) return false;
	VECTOR3 v = unit (light.pos - camPos);
	if (!WarpSeen (v)) return false;
	const VECTOR3 from = v;
	v = ViewDir (v);
	dir[0] = (float)v.x, dir[1] = (float)v.y, dir[2] = (float)v.z;
	irr = PI * light.flux * light.flare * SunVisibility (camPos) * DeckTransmittance (camPos, true);
	if (irr > 0.0) irr *= TerrainSunVisibility (camPos, camHills);
	// in a virtual cockpit no sunlight reaches the lens through the walls
	const OBJHANDLE ship = irr > 0.0 && oapiCameraInternal () && oapiCockpitMode () == COCKPIT_VIRTUAL ? oapiCameraTarget () : nullptr;
	auto it = ship ? visuals.find (ship) : visuals.end ();
	VVessel *vv = it != visuals.end () ? dynamic_cast<VVessel*>(it->second.get ()) : nullptr;
	const double seen = vv && vv->HidesFromCockpit (camPos, from) ? 0.0 : 1.0;
	lensSun = !vv || ship != lensShip ? seen : lensSun + (seen - lensSun) * std::min (1.0, vkc::FrameDt (oapiGetSysStep ()) / 0.08);
	lensShip = vv ? ship : nullptr;
	irr *= lensSun < 0.01 ? 0.0 : lensSun;
	return irr > 0.0;
}

float Scene::CloudFadeRadius () const
{
	return cloudsActive ? cloudRange : 0.0f;
}

bool Scene::CloudGround (OBJHANDLE hp, const VECTOR3 &cam, double &ground)
{
	// the ground's elevation about the camera, smooth over some 50 km: the
	// clouds' bases follow it (from the coarse elevation tiles at the corners
	// of a half-degree cell)
	const double CELL = 0.5 * RAD;
	VECTOR3 u = unit (cam);
	double lat = asin (std::clamp (u.y, -1.0, 1.0)) / CELL, lng = atan2 (u.z, u.x) / CELL;
	int i = (int)floor (lat), j = (int)floor (lng);
	// (read on a thread, 5 to 8 ms: until then the ground it was last, if it is still near there)
	auto here = [&] { return hp == cloudGroundPlanet && i == cloudGroundCell[0] && j == cloudGroundCell[1]; };
	const bool now = MakeNow ();
	if (cloudGroundJob.valid () && (now || cloudGroundJob.wait_for (std::chrono::seconds (0)) == std::future_status::ready)) {
		CloudGroundCell c = cloudGroundJob.get ();
		cloudGroundPlanet = c.hp, cloudGroundCell[0] = c.i, cloudGroundCell[1] = c.j;
		std::copy (c.h, c.h + 4, cloudGround);
	}
	if (!here () && !cloudGroundJob.valid ()) {
		cloudGroundJob = std::async (std::launch::async, [hp, i, j, CELL] {
			CloudGroundCell c{ hp, i, j, {} };
			std::vector<ElevationTile> *tiles = InitTileCache (4);
			for (int k = 0; k < 4; k++)
				c.h[k] = std::max (0.0, oapiSurfaceElevationEx (hp, (j + (k & 1)) * CELL, std::clamp ((i + (k >> 1)) * CELL, -PI05, PI05), 8, tiles));
			ReleaseTileCache (tiles);
			return c;
		});
		if (now) return CloudGround (hp, cam, ground);
	}
	if (!here ()) {
		ground = cloudGroundLast;
		return hp == cloudGroundPlanet && length (u - cloudGroundAt) < CELL;
	}
	double fy = lat - i, fx = lng - j;
	cloudGroundAt = u;
	ground = cloudGroundLast = (cloudGround[0] * (1.0 - fx) + cloudGround[1] * fx) * (1.0 - fy) + (cloudGround[2] * (1.0 - fx) + cloudGround[3] * fx) * fy;
	return true;
}

void Scene::RenderVolumetricClouds ()
{
	cloudsActive = false;
	OBJHANDLE hp = oapiCameraProxyGbody ();
	if (!hp || !vclouds->enabled) return;
	auto it = visuals.find (hp);
	if (it == visuals.end()) return;
	VPlanet *vp = dynamic_cast<VPlanet*>(it->second.get());
	Atmosphere *a = vp ? vp->GetAtmosphere () : nullptr;
	if (vp && vp->Decks () && a && a->Present ()) {
		// a gas giant: its cloud decks, within reach of them
		const VolumetricClouds::Decks *dk = vp->Decks ();
		VECTOR3 pp;
		MATRIX3 prot;
		oapiGetGlobalPos (hp, &pp);
		oapiGetRotationMatrix (hp, &prot);
		double R = oapiGetSize (hp);
		VECTOR3 cam = tmul (prot, camPos - pp);
		if (length (cam) - R > dk->Top () + dk->reach || warpAll) return;
		VolumetricClouds::GasGiantFrame f{};
		f.hPlanet = hp;
		f.decks = dk;
		f.atmSet = a->Set ();
		f.camPlanet = cam;
		f.radius = R;
		f.floorRadius = R - GG_FLOOR_DEPTH;
		f.prepass = ao->PrepassView ();
		f.fx = proj[0], f.fy = -proj[5];
		// skylight above the decks: the sunlit haze's colour
		const ATMCONST *ac = oapiGetPlanetAtmConstants (hp);
		for (int k = 0; k < 3; k++) f.sky[k] = 0.35f * (float)(ac ? (&ac->color0.x)[k] : 0.5) + 0.05f;
		f.time = oapiGetSimTime ();
		f.viewToPlanet = mul (transp (prot), camRot);
		f.surfaceInPrepass = vp->SurfaceInPrepass ();
		vclouds->RenderGasGiant (f);
		cloudsActive = vclouds->Active ();
		return;
	}
	if (!vp || !vp->CloudLayer () || !a || !a->Present ()) return;
	cloudRange = (float)VolumetricClouds::RANGE;
	VECTOR3 pp;
	MATRIX3 prot;
	oapiGetGlobalPos (hp, &pp);
	oapiGetRotationMatrix (hp, &prot);
	double R = oapiGetSize (hp);
	VECTOR3 cam = tmul (prot, camPos - pp);
	double camAlt = length (cam) - R;
	if (camAlt > 150e3) { vp->CloudLayer ()->drawScale = 1.0; return; }
	VolumetricClouds::Frame f{};
	double range;
	double ground;
	if (!CloudGround (hp, cam, ground)) return; // (come to another place: the next frame, or the one after)
	VolumetricClouds::Shell (vp->CloudAlt (), ground, camAlt, f.base, f.top, f.layerAlt, range);
	f.range = cloudRange = (float)range;
	vp->CloudLayer ()->drawScale = (R + f.layerAlt) / (R + vp->CloudAlt ());
	if (camAlt > VolumetricClouds::MAX_CAM_ALT || warpAll) return; // (the sky from within a warp field has the layer alone)
	f.hPlanet = hp;
	f.clouds = vp->CloudLayer ();
	f.atmSet = a->Set ();
	f.camPlanet = cam;
	f.planetRadius = R;
	VECTOR3 sp;
	oapiGetGlobalPos (hSun, &sp);
	f.sunDir = unit (tmul (prot, sp - pp));
	f.prepass = ao->PrepassView ();
	f.fx = proj[0], f.fy = -proj[5];
	for (int k = 0; k < 3; k++) f.ambient[k] = ambientRGB[k];
	// slow drift of the cloud shapes
	double t = fmod (oapiGetSimTime (), 1e5);
	f.windOffset[0] = (float)(8.0 * t), f.windOffset[1] = 0.0f, f.windOffset[2] = (float)(5.0 * t);
	f.viewToPlanet = mul (transp (prot), camRot);
	vclouds->Render (f);
	cloudsActive = true;
}

void Scene::Render ()
{
	VkCommandBuffer cmd = ctx->Cmd();
	uint32_t fi = ctx->FrameIndex();

	// background stars
	float viewf[16], vp[16];
	view.ToFloat (viewf);
	MulMat4f (proj, viewf, vp);
	if (galaxy) {
		// view -> ecliptic (camRot) -> Galactic
		double G[3][3], R[3][3];
		galactic::EclipticToGalactic (G);
		for (int i = 0; i < 3; i++)
			for (int j = 0; j < 3; j++)
				R[i][j] = G[i][0] * camRot.data[j] + G[i][1] * camRot.data[3 + j] + G[i][2] * camRot.data[6 + j];
		float gain = (float)S10_RADIANCE * OutP (); // (pre-exposed, M3)
		// (the balanced picture: the stars as at their own exposure where the
		// camera's is less, in vacuum - by day in an air its light hides them -,
		// fainter as the camera looks towards the Sun; the Milky Way less so)
		const float shown = StarsShown ();
		const float skyGain = gain * std::max (shown * 0.3f, 1.0f);
		gain *= shown;
		if (skySettings.milkyWay) {
			GalaxySky::Display d;
			d.gain = skyGain, d.band = bandShown, d.zodiacalShare = 1.0f - 0.85f * balanced * std::clamp ((8.0f - (15.0f - std::log2 (std::max (displayExposure, 1e-9f)))) / 5.0f, 0.0f, 1.0f);
			// (nearer the Sun than the Earth its light grows as the exposure
			// closes, and the sky is shown brighter by as much again: a white
			// sky within 0.2 AU. Held to what is seen of it at 1 AU)
			if (sunAsBody && light.sun && light.flux > 1.0) d.zodiacalShare *= (float)std::pow (light.flux, -2.2);
			// (with the exposure open for the night: all of it from EV100 8 up, little from 3 down)
			VECTOR3 bv = RelBetaView ();
			float bvf[3] = { (float)bv.x, (float)bv.y, (float)bv.z };
			if (warpOn) FillWarpSky (&d, gain);
			if (warpAll) {} // (drawn through it, later)
			else if (lensOn) lens->Render (cmd, d, StarBrightness () * OutP ()); // (near a black hole: the sky through its spacetime, the background with it, its disc)
			else if (!getenv ("ORBITER_VK_SKY_COSMIC_ONLY")) galaxy->Render (cmd, R, (float)ProjX (), (float)ProjY (), d, bvf);
			// the extragalactic background, seen moving relative to the cosmic
			// microwave background: the Solar System's barycentre at 369.82 km/s
			// towards l 264.021, b 48.253 (Planck 2018), the camera's velocity
			// added (relativistically); drawn where it is shifted to be seen
			{
				const double DEG = 3.14159265358979323846 / 180.0;
				double l = 264.021 * DEG, b = 48.253 * DEG, gd[3] = { std::cos (b) * std::cos (l), std::cos (b) * std::sin (l), std::sin (b) };
				VECTOR3 V = _V(G[0][0] * gd[0] + G[1][0] * gd[1] + G[2][0] * gd[2],
				               G[0][1] * gd[0] + G[1][1] * gd[1] + G[2][1] * gd[2],
				               G[0][2] * gd[0] + G[1][2] * gd[1] + G[2][2] * gd[2]) * (369.82e3 / 299792458.0);
				VECTOR3 v = relOn ? relBeta : _V(0, 0, 0);
				double gV = 1.0 / std::sqrt (1.0 - dotp (V, V)), Vv = dotp (V, v);
				VECTOR3 u = (V + v / gV + V * (gV / (1.0 + gV) * Vv)) / (1.0 + Vv);
				double ul = std::min (length (u), 1.0 - 1e-15);
				// (ORBITER_VK_SKY_COSMIC=0: none; ORBITER_VK_SKY_COSMIC_ONLY: it alone, the Milky Way and the stars left out)
				const char *ce = getenv ("ORBITER_VK_SKY_COSMIC");
				if (!lensOn && !warpAll && (!ce || atoi (ce) != 0) && std::sqrt ((1.0 + ul) / (1.0 - ul)) > COSMIC_BG_DOPPLER) {
					VECTOR3 uv = view.TransformPoint (u);
					float uvf[3] = { (float)uv.x, (float)uv.y, (float)uv.z };
					galaxy->RenderBackground (cmd, (float)ProjX (), (float)ProjY (), d, uvf);
				}
			}
		}
		if (warpOn && !skySettings.milkyWay) { // (the stars and the bodies alone)
			GalaxySky::Display d;
			d.gain = 0.0f;
			FillWarpSky (&d, gain);
		}
		if (starField && skySettings.stars && !lensOn && !warpAll && !getenv ("ORBITER_VK_SKY_COSMIC_ONLY")) {
			// Galactic direction -> ecliptic (G^T) -> clip
			float gvp[16];
			for (int r = 0; r < 4; r++) {
				for (int c = 0; c < 3; c++)
					gvp[c * 4 + r] = (float)(vp[r] * G[c][0] + vp[4 + r] * G[c][1] + vp[8 + r] * G[c][2]);
				gvp[12 + r] = vp[12 + r];
			}
			ctx->GpuMark ("milky way");
			// (the camera's velocity in the Galactic frame: aberrated star directions)
			float bg[3] = { 0.0f, 0.0f, 0.0f };
			for (int i = 0; i < 3 && relOn; i++) bg[i] = (float)(G[i][0] * relBeta.x + G[i][1] * relBeta.y + G[i][2] * relBeta.z);
			starField->Render (cmd, gvp, (float)ProjX (), (float)ProjY (), gain, galaxy->ShownLimit (), bg);
			ctx->GpuMark ("stars");
		}
	}
	stars->SetView (vp);

	std::vector<VObject*> list;
	for (auto &it : Visuals ()) list.push_back (it.second.get());
	if (warpAll) { // (seen from within a warp field: the bodies only through it)
		for (auto *vo : list) vo->RenderSky (VObject::SKY_UPDATE);
		list.erase (std::remove_if (list.begin (), list.end (), [](VObject *vo) { return dynamic_cast<VPlanet*> (vo) != nullptr; }), list.end ());
	}

	// skies of planetary atmospheres, over the stars: their uniforms now
	// (the scene's shaders read them), the passes after the opaque scene,
	// where it left the background (the sky pipeline's depth test: its
	// pixels only; drawn first, the sky was marched under all the ground
	// and vessels). Near a black hole as before (its gas over the scene).
	// (ORBITER_VK_SKY_FIRST=1: drawn first, for tests)
	static const bool skyFirst = [] { const char *e = getenv ("ORBITER_VK_SKY_FIRST"); return e && atoi (e) != 0; }();
	bool skyLast = !lensOn && !skyFirst;
	for (auto *vo : list) vo->RenderSky (skyLast ? VObject::SKY_UPDATE : VObject::SKY_UPDATE | VObject::SKY_DRAW);
	if (!skyLast) ctx->GpuMark ("sky");

	// scene geometry
	VkDescriptorSet fset = FrameSet ();
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
	// (the bodies beyond the air the camera looks through - the nearest
	// planet's whose sky is drawn - first, and its sky again over them: the
	// Moon by day is seen through the sky's light, its dark side lost in it
	// (drawn over the sky it showed as a dark disc near new moon). Bodies
	// drawn as meshes (a sphere, no tiles) take the air in their shader
	// (mesh.frag AerialPerspective), as do rings (ring.frag): not these)
	// (ORBITER_VK_SKY_VEIL=0: as before, for tests)
	static const bool veilOff = [] { const char *e = getenv ("ORBITER_VK_SKY_VEIL"); return e && *e && !atoi (e); }();
	VPlanet *airP = nullptr;
	for (auto *vo : list)
		if (auto *p = dynamic_cast<VPlanet*>(vo))
			if (!veilOff && p->SkyReach () > 0.0 && (!airP || p->CamDist () < airP->CamDist ())) airP = p;
	double airReach = airP ? airP->SkyReach () : 0.0;
	// The veil covers what is stored as at least as far as the nearest of
	// those bodies that can be on screen (depth bounds; reversed z: depth =
	// near / z): the scene's depth starts as the prepass's, the nearer
	// ground and vessels in it (drawn over the veil later, which was marched
	// under all of them); none when none of them is drawn
	bool veiled = false;
	double zFar = 1e300;
	for (auto *vo : list)
		if (auto *p = dynamic_cast<VPlanet*>(vo))
			if (airP && p != airP && p->Beyond (airReach)) {
				p->Render (RenderPass::Opaque);
				p->SetVeilAir (airP->Air ()); // (its cloud layer, drawn later, takes that air in its shader, as its rings do)
				double R = oapiGetSize (p->Handle ());
				if (PixelSize (R, p->CamDist ()) < 0.5) continue; // (not drawn: VPlanet::Render)
				VECTOR3 gp;
				oapiGetGlobalPos (p->Handle (), &gp);
				double z = view.TransformPoint (gp - camPos).z, r = 1.01 * R + 30e3; // (its relief and margins)
				if (z + r <= 0.0) continue; // (behind the camera)
				veiled = true;
				zFar = std::min (zFar, std::max (z - r, nearPlane));
			}
	if (veiled) {
		airP->RenderSkyVeil ((float)std::min (1.0, 1.001 * nearPlane / zFar));
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
	}
	for (auto *vo : list)
		if (auto *p = dynamic_cast<VPlanet*>(vo))
			if (!(airP && p != airP && p->Beyond (airReach))) p->Render (RenderPass::Opaque);
	if (!warpAll) RenderNearStars (false);
	ctx->GpuMark ("planets");
	for (auto *vo : list)
		if (!dynamic_cast<VPlanet*>(vo)) vo->Render (RenderPass::Opaque);
	ctx->GpuMark ("opaque");
	if (skyLast) {
		for (auto *vo : list) vo->RenderSky (VObject::SKY_DRAW);
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
		ctx->GpuMark ("sky");
	}
	// (near a black hole: its gas over what lies behind it, a donor star)
	if (lensOn) lens->RenderGas (cmd, (float)nearPlane, (float)lensM);

	// scorch marks on the ground (darkening the lit surface)
	plumes->DrawScorch (camPos, camRot, FrameSet ());

	const bool trailsUnder = cloudsActive && ReentryTrails::Under (camPos);
	// volumetric clouds over the opaque scene (a gas giant's rings, seen
	// from within its decks, beyond them)
	if (cloudsActive && !warpAll) {
		for (auto *vo : list)
			if (auto *vp = dynamic_cast<VPlanet*>(vo)) vp->RenderRingBehindDecks (), vp->RenderLayerBehindClouds ();
		ctx->BindScene (true);
		ctx->GpuMark ("cloud layers");
		// (a ship's trail high over the clouds, seen from below them)
		if (reentryTrails && trailsUnder) reentryTrails->Draw (FrameSet (), camPos, camRot, false, OwnCockpit ());
		ComposeClouds ();
	}

	std::sort (list.begin(), list.end(), [](VObject *a, VObject *b) { return a->CamDist() > b->CamDist(); });
	if (!warpAll) RenderNearStars (true); // (glare: the farthest)
	if (warpShown) {
		// the sky through a warp field, over all of it that was drawn: the planets' clouds and rings with it
		auto planet = std::stable_partition (list.begin (), list.end (), [](VObject *vo) { return dynamic_cast<VPlanet*> (vo) != nullptr; });
		for (auto it = list.begin (); it != planet; ++it) (*it)->Render (RenderPass::Transparent);
		ctx->GpuMark ("far transparent");
		warpField->Draw ({ ao->VelocityImage (), ao->VelocityView (), AmbientOcclusion::VELOCITY_FORMAT, ctx->RenderExtent () });
		ctx->BindScene (true);
		for (auto it = planet; it != list.end (); ++it) (*it)->Render (RenderPass::Transparent);
	} else
	for (auto *vo : list) vo->Render (RenderPass::Transparent);

	// heat shimmer behind the exhaust (before the plumes and particles)
	ctx->GpuMark ("transparent");
	if (!relOn) plumes->Shimmer (proj[0], -proj[5], jitter);
	ctx->GpuMark ("shimmer");

	// effects that also write the reactive mask: engine plumes, particles
	vkc::Target rt{ reactive.image, reactive.view, REACTIVE_FORMAT, ctx->RenderExtent () };
	vkc::Target rtMS{ reactiveMS.image, reactiveMS.view, REACTIVE_FORMAT, ctx->RenderExtent () };
	particles->rebindScene = [this, rt, rtMS]() { ctx->BindSceneWithMask (rt, reactiveMS.image ? &rtMS : nullptr, true); };
	plumes->Render (FrameSet (), camAtmSet, gc->TexMgr()->White()); // (at half resolution)
	// crash fireballs: their grids, marched at half resolution
	// reentry plasma: the heated hulls' meshes seen along their flow and
	// their fields (outside rendering scopes), marched after the plumes
	PlasmaRenderer *pl = Plasma ();
	if (pl) {
		pl->Begin (FrameSet (), oapiGetSimTime ());
		for (auto *vo : list) vo->DrawPlasma (*pl);
	}
	if (pl && pl->Pending ()) ctx->EndTarget (), pl->Prepare ();
	// shock waves and vapour about fast ships (a copy of the scene, bent)
	shocks->level = vkc::Gfx ().shockWaves, shocks->vapour = vkc::Gfx ().vapour;
	shocks->Begin (FrameSet (), oapiGetSimTime ());
	if (shocks->On () && !relOn) for (auto *vo : list) vo->DrawShocks (*shocks);
	if (shocks->Pending ()) ctx->EndTarget (), shocks->Prepare ();
	fireballs->Compute (FrameSet ());
	fireballs->Render (FrameSet (), camAtmSet);
	particles->fireballOcc = fireballs->Drawn ();
	particles->plumeLayer = plumes->LayerReady ();
	// (while the sky's faint light comes up or goes - StarsShown: about a second after a sunset seen from space - the
	// upscaler takes less of its history: it holds on to thin bright things with what is about them, and the stars had
	// dark rings in the brightening sky)
	const float skyNow = std::log2 (std::max (StarsShown () * 0.3f, 1.0f)), rate = std::fabs (skyNow - skyShownLast);
	skyShownLast = skyNow;
	const float quick = std::clamp ((rate - 0.004f) / 0.02f, 0.0f, 1.0f);
	ctx->maskClear = useFsr ? 0.85f * quick * quick * (3.0f - 2.0f * quick) : 0.0f;
	ctx->BindSceneWithMask (rt, reactiveMS.image ? &rtMS : nullptr);
	DrawDisplayMask ();
	shocks->Draw ();
	plumes->Draw (FrameSet (), camAtmSet, gc->TexMgr()->White());
	ctx->GpuMark ("plumes");
	// reentry plasma: the glowing gas around heated hulls and streaming off them
	if (pl) pl->Draw ();
	// their afterglows along their paths
	if (trails) trails->Draw (FrameSet (), camPos, camRot);
	if (reentryTrails && !trailsUnder) reentryTrails->Draw (FrameSet (), camPos, camRot, true, OwnCockpit ()); // (from a cockpit not its own trail: its streaks filled the windows, PlasmaRenderer's glow is there)
	particles->DrawVolume (FrameSet ());
	particles->DrawScreenSmoke (FrameSet ());
	// (over the smoke volume behind them, dimmed by its smoke in front; the
	// sprites drawn after are hidden behind them)
	if (fireballs->Drawn ()) {
		VkImageView fog = VK_NULL_HANDLE;
		VkSampler fogSmp = VK_NULL_HANDLE;
		if (!particles->VolumeFog (fog, fogSmp)) fog = VK_NULL_HANDLE;
		fireballs->Draw (FrameSet (), fog, fogSmp);
	}
	for (auto *ps : gc->ParticleStreams()) ps->Render (this);
	for (auto *vo : list) vo->DrawParticles ();
	if (crashFires) crashFires->DrawParticles (this);
	particles->DrawRetired (FrameSet ()); // (smoke of vessels whose visuals are gone)
}

VkImageView Scene::ResolveTemporal (VkExtent2D &size)
{
	KeepDisplays ();
	ssr->StoreColor (ctx->SceneImage ()); // reflected in the next frame
	VkImageView out = ctx->SceneView ();
	size = ctx->RenderExtent ();
	ctx->GpuMark ("effects");
	if (taaEnabled) {
		// rotation from the view now to the view then, for directions (sky)
		Mat4 rot = prevView * view.RigidInverse ();
		Mat4 skyMotion = Mat4::FromFloat (prevProj) * rot;
		// discard the history after a camera cut
		// (or as a warp field is there at once, or gone: not one that comes up from nothing)
		bool reset = cameraCut || (warpShown != warpHad && std::max (warpV, warpVLast) > 0.02);
		VkImageView up = VK_NULL_HANDLE;
		if (useFsr) {
			double t = std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
			FsrUpscaler::Inputs in{};
			in.color = ctx->SceneImage (), in.colorFormat = ctx->sceneFormat;
			in.depth = ctx->DepthImage ();
			in.velocity = ao->VelocityImage (), in.velocityFormat = AmbientOcclusion::VELOCITY_FORMAT;
			in.reactive = reactive.image;
			in.jitter[0] = jitterPixels[0], in.jitter[1] = jitterPixels[1];
			in.frameTime = lastFrameTime < 0.0 ? 1.0f / 60.0f : (float)vkc::FrameDt (std::min (t - lastFrameTime, 0.5));
			lastFrameTime = t;
			in.nearPlane = (float)nearPlane;
			in.fovY = (float)(2.0 * oapiCameraAperture ());
			in.reset = reset;
			in.preExposure = preExp;
			up = fsr->Dispatch (in);
			if (up) {
				out = up;
				size = ctx->Extent ();
			}
		}
		if (!up) {
			taa->exposure = displayExposure / preExp; // (the light is P times its value)
			taa->histScale = preExp / preExpLast;
			out = taa->Resolve (ctx->SceneView (), ao->PrepassView (), ao->VelocityView (), reactive.view, skyMotion,
				proj[0], -proj[5], reset);
		}
	}
	ctx->GpuMark ("upscale"); // (temporal anti-aliasing: ours, FSR 3 or FSR 4)
	warpThen.clear ();
	if (warpOn) for (auto &it : Visuals ())
		if (dynamic_cast<VPlanet*> (it.second.get ())) { VECTOR3 p; oapiGetGlobalPos (it.first, &p); warpThen[it.first] = camPos - p; }
	warpHad = warpShown, warpVLast = warpShown ? warpV : 0.0;
	// this frame's camera and object poses, for the next frame's motion
	prevCamPos = camPos;
	prevView = view;
	memcpy (prevProj, proj, sizeof(prevProj));
	prevProj[8] = prevProj[9] = 0.0f;
	havePrev = true;
	for (auto &it : Visuals ()) it.second->StorePrev ();
	return out;
}

void Scene::CreateDisplayMask ()
{
	VkDescriptorSetLayout sets[3] = { frameLayout, gc->TexMgr()->Layout(), gc->TexMgr()->Layout() };
	VkPushConstantRange pcr{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(MeshPushConstants) };
	VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	plci.setLayoutCount = 3;
	plci.pSetLayouts = sets;
	plci.pushConstantRangeCount = 1;
	plci.pPushConstantRanges = &pcr;
	VK_CHECK(vkCreatePipelineLayout (ctx->device, &plci, nullptr, &displayLayout));
	displayMask = CreateMeshPipeline (false, false, false, false, false, false, MeshShader::DisplayMask);
}

void Scene::DrawDisplayMask ()
{
	// (ORBITER_VK_DISPLAY_MASK=0: without, for comparisons)
	static const bool on = [] { const char *e = getenv ("ORBITER_VK_DISPLAY_MASK"); return !e || atoi (e) != 0; } ();
	if (displayDraws.empty () || !on) return;
	VkCommandBuffer cmd = ctx->Cmd ();
	VkDescriptorSet fset = FrameSet ();
	bool bound = false;
	for (const DisplayDraw &d : displayDraws) {
		if (!d.tex->before) continue; // (its first frame)
		if (!bound) {
			vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, displayMask);
			vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, displayLayout, 0, 1, &fset, 0, nullptr);
			bound = true;
		}
		VkDescriptorSet ts[2] = { d.tex->set, d.tex->before->set };
		vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, displayLayout, 1, 2, ts, 0, nullptr);
		MeshPushConstants pc{};
		memcpy (pc.modelView, d.modelView, sizeof(d.modelView));
		vkCmdPushConstants (cmd, displayLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
		VkDeviceSize ofs = 0;
		vkCmdBindVertexBuffers (cmd, 0, 1, &d.vb, &ofs);
		vkCmdBindIndexBuffer (cmd, d.ib, 0, VK_INDEX_TYPE_UINT16);
		vkCmdDrawIndexed (cmd, d.count, 1, d.first, d.vertexOffset, 0);
	}
}

void Scene::KeepDisplays ()
{
	std::vector<VkTexture*> done;
	for (const DisplayDraw &d : displayDraws) {
		if (std::find (done.begin (), done.end (), d.tex) != done.end ()) continue;
		done.push_back (d.tex);
		if (!d.tex->before && !(d.tex->before = gc->TexMgr ()->CreateSurface (d.tex->width, d.tex->height))) continue;
		if (done.size () == 1) ctx->EndTarget ();
		VkCommandBuffer cmd = ctx->Cmd ();
		VkImage src = d.tex->img.image, dst = d.tex->before->img.image;
		const VkImageLayout RO = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, SRC = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, DST = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		const VkPipelineStageFlags2 ALL = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, TR = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
		vkc::ImageBarrier (cmd, src, VK_IMAGE_ASPECT_COLOR_BIT, RO, SRC, ALL, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, TR, VK_ACCESS_2_TRANSFER_READ_BIT);
		vkc::ImageBarrier (cmd, dst, VK_IMAGE_ASPECT_COLOR_BIT, RO, DST, ALL, VK_ACCESS_2_SHADER_READ_BIT, TR, VK_ACCESS_2_TRANSFER_WRITE_BIT);
		VkImageCopy region{};
		region.srcSubresource = region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		region.extent = { d.tex->width, d.tex->height, 1 };
		vkCmdCopyImage (cmd, src, SRC, dst, DST, 1, &region);
		vkc::ImageBarrier (cmd, src, VK_IMAGE_ASPECT_COLOR_BIT, SRC, RO, TR, 0, ALL, VK_ACCESS_2_SHADER_READ_BIT);
		vkc::ImageBarrier (cmd, dst, VK_IMAGE_ASPECT_COLOR_BIT, DST, RO, TR, VK_ACCESS_2_TRANSFER_WRITE_BIT, ALL, VK_ACCESS_2_SHADER_READ_BIT);
	}
	displayDraws.clear ();
}

namespace { constexpr uint32_t RT_SETTLE = 30; } // [frames] a mesh drawn, and its vertices at rest, before its groups join others' in a structure for rays

void Scene::DrawMesh (const VkMesh *mesh, const Mat4 &modelView, RenderPass pass,
	const std::vector<Mat4> *groupTransforms, const std::vector<uint8_t> *groupVisible,
	const std::vector<GroupTexOverride> *texOverride, const std::vector<Mat4> *prevGroupTransforms)
{
	if (!mesh->VertexBuffer() || !mesh->IndexBuffer()) return;
	VkCommandBuffer cmd = ctx->Cmd();
	VkDeviceSize ofs = 0;
	VkBuffer vb = mesh->VertexBuffer();
	// billboards drawn in between use a different layout for set 0
	VkDescriptorSet fset = FrameSet ();
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 2, 1, &camAtmSet, 0, nullptr);
	vkCmdBindVertexBuffers (cmd, 0, 1, &vb, &ofs);
	vkCmdBindIndexBuffer (cmd, mesh->IndexBuffer(), 0, VK_INDEX_TYPE_UINT16);

	VkPipeline bound = VK_NULL_HANDLE;
	VkDescriptorSet boundTex = VK_NULL_HANDLE, boundMaps = VK_NULL_HANDLE;
	rtParts.clear ();
	if (rtJoin) {
		if (mesh->rtAnimated.size() != mesh->nGroup()) mesh->rtAnimated.assign (mesh->nGroup(), 0);
		if (mesh->rtShown.size() != mesh->nGroup()) mesh->rtShown.assign (mesh->nGroup(), 0), mesh->rtFrames = 0;
		mesh->rtFrames++, mesh->rtSteady++;
		if (mesh->rtVersion != mesh->GeomVersion()) mesh->rtVersion = mesh->GeomVersion(), mesh->rtSteady = 0;
	}
	// (the boxes of a mesh whose vertices change would be made anew each time)
	static const bool culling = !getenv ("ORBITER_VK_CULL_GROUPS") || atoi (getenv ("ORBITER_VK_CULL_GROUPS"));
	const bool cull = culling && mesh->rtSteady > RT_SETTLE && mesh->rtVersion == mesh->GeomVersion();
	if (pass == RenderPass::Depth && objCabin && rtl->Enabled () && mesh->rtSteady > RT_SETTLE)
		AddMovingGroups (mesh, modelView, groupTransforms, prevGroupTransforms, groupVisible);
	for (uint32_t g = 0; g < mesh->nGroup(); g++) {
		const VkMesh::Group &grp = mesh->GetGroup (g);
		const bool shown = grp.nIndex && !(grp.usrFlag & hiddenGroups) && !(groupVisible && g < groupVisible->size() && !(*groupVisible)[g]);
		if (rtJoin && mesh->rtShown[g] != (uint8_t)shown) { // (comes and goes: not in the joined structure, which would be built anew each time)
			mesh->rtShown[g] = shown;
			if (mesh->rtFrames > RT_SETTLE) mesh->rtAnimated[g] = 1;
		}
		if (!shown) continue;
		const GroupTexOverride *ovr = nullptr;
		if (texOverride)
			for (auto &o : *texOverride)
				if (o.group == g && !(o.off && grp.tex)) { ovr = &o; break; }
		bool transparent = ovr ? ovr->additive : grp.transparent;
		if (transparent != (pass == RenderPass::Transparent)) continue;
		// (a runway marked out on bare ground: its lines blended over the
		// terrain just drawn - in the opaque pass, under the clouds and all
		// that is transparent; not in the prepass: the ground there is the terrain's)
		bool decal = groundOn && (grp.usrFlag & VkMesh::GRP_UNPAVED);
		if (decal && pass != RenderPass::Opaque) continue;

		VkPipeline pipe = pass == RenderPass::Depth ? meshPrepass
			: decal ? meshBlend
			: !transparent ? meshOpaque : (ovr || (grp.usrFlag & VkMesh::GRP_ADDITIVE)) ? meshAdditive : meshBlend;
		if (pipe != bound) {
			vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
			bound = pipe;
		}
		// (behind the camera or beside its view, as most of a cabin is from its
		// seat: not drawn, but in the prepass its rays still need it)
		const bool unseen = cull && mesh->GroupOutOfView (g, (groupTransforms && g < groupTransforms->size()) ? modelView * (*groupTransforms)[g] : modelView, proj[0], proj[5]);
		if (unseen && (pass != RenderPass::Depth || !rt || !rt->Enabled ())) continue;

		// the group, and the triangles with another texture and material
		// (material configuration SIDE_TEXTURE)
		bool split = grp.sideTex && grp.nSide && !ovr;
		for (int part = 0; part < (split ? 2 : 1); part++) {
			uint32_t mat = part ? grp.sideMaterial : grp.material;
			uint32_t first = part ? grp.firstIndex + grp.nIndex - grp.nSide : grp.firstIndex;
			uint32_t count = part ? grp.nSide : split ? grp.nIndex - grp.nSide : grp.nIndex;
			VkTexture *tex = part ? grp.sideTex : ovr ? ovr->tex : grp.tex ? grp.tex : gc->TexMgr()->White();
			if (tex->set != boundTex) {
				vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 1, 1, &tex->set, 0, nullptr);
				boundTex = tex->set;
			}
			const TexMaps *maps = ovr ? nullptr : (!part && grp.nightMaps) ? grp.nightMaps : tex->maps;
			VkDescriptorSet ms = maps ? maps->set : gc->TexMgr()->DefaultMapSet();
			if (ms != boundMaps) {
				vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 3, 1, &ms, 0, nullptr);
				boundMaps = ms;
			}

			const MATERIAL &m = mesh->Material (mat);
			MeshPushConstants pc;
			Mat4 mv = (groupTransforms && g < groupTransforms->size()) ? modelView * (*groupTransforms)[g] : modelView;
			mv.ToFloat (pc.modelView);
			pc.diffuse[0] = m.diffuse.r, pc.diffuse[1] = m.diffuse.g, pc.diffuse[2] = m.diffuse.b, pc.diffuse[3] = m.diffuse.a;
			// (an old cockpit: its walls no more than 0.4 of what its displays - black but for their light - show; its head-up glass hardly any)
			float glow = displayGain;
			if (objOldCabin && (transparent || std::max ({ m.diffuse.r, m.diffuse.g, m.diffuse.b }) > 0.05f))
				glow = std::min (CockpitGain () * std::min ((transparent ? 0.04f : 0.4f) / std::max ({ m.emissive.r, m.emissive.g, m.emissive.b, 1e-3f }), 1.0f), 1.0f);
			pc.emissive[0] = m.emissive.r * glow, pc.emissive[1] = m.emissive.g * glow, pc.emissive[2] = m.emissive.b * glow;
			pc.emissive[3] = (grp.usrFlag & VkMesh::GRP_NOLIGHT) ? 1.0f : objFill - 1.0f; // (lit: less than all of the fill light)
			if ((grp.usrFlag & VkMesh::GRP_HEAT) && pass == RenderPass::Opaque && dayShow > 0.0f && !inProbe && !inView) {
				// (its light runs over eight decades from the first glow to 950 K: drawn together, or it
				// would come up in the last moment and be gone in a second)
				const float FULL = 6.6e-3f, e = std::max ({ m.emissive.r, m.emissive.g, m.emissive.b });
				static const float heat = DayLook::Get ().heat;
				if (e > 0.0f && heat > 0.0f) {
					const float shown = heat * std::max (std::pow (std::min (e / FULL, 1.0f), 0.2f) - 0.05f, 0.0f) / 0.95f, lift = std::pow (std::max (shown / (7.5e-3f * e * displayExposure), 1.0f), dayShow);
					for (int k = 0; k < 3; k++) pc.emissive[k] *= lift;
					VECTOR3 c;
					double r;
					if (mesh->GroupSphere (g, c, r)) plumes->AddThroat (mv.TransformPoint (c), 0.7 * r); // (a disc's: the box's half side)
				}
			}
			pc.specular[0] = objBase ? 1.0f : 0.0f; // (mesh.frag: a base's, lit as the ground about it)
			pc.specular[1] = (grp.usrFlag & VkMesh::GRP_GLASS) ? 1.0f : 0.0f; // (mesh.frag: a thick clear wall)
			pc.specular[2] = pc.specular[3] = 0.0f;
			pc.light[0] = pc.light[1] = pc.light[2] = objLight;
			pc.light[3] = objNight;
			const PBRParams &pp = mesh->PBR (mat);
			pc.pbr[0] = pp.metalness, pc.pbr[1] = pp.roughness, pc.pbr[2] = pp.reflectivity, pc.pbr[3] = pp.f0;
			memcpy (pc.heat, objHeat, sizeof(objHeat));
			pc.maps[0] = (float)((maps ? maps->flags : 0u) | (objCabin ? MAP_CABIN_BIT : objOldCabin ? MAP_OLDCABIN_BIT : 0u));
			pc.maps[1] = transparent || decal ? 1.0f : 0.0f; // not in the prepass: no ambient occlusion
			if ((grp.usrFlag & VkMesh::GRP_ADDITIVE) && (hiddenGroups & VkMesh::GRP_OUTSIDE)) pc.maps[1] = 2.0f; // (a head-up display's glass)
			pc.maps[2] = grp.alphaTest;
			// (a base's ground: its detail; -1 - (first + 512 count + 262144 kind) its
			// runways' (kind 0) or pads' (1) markings, its roads' (2) or patches' (3)
			// looks: mesh.frag)
			if (!groundOn) pc.maps[3] = 0.0f;
			else {
				const DWORD f = grp.usrFlag;
				const int *r = (f & VkMesh::GRP_RUNWAY) ? groundRw : (f & VkMesh::GRP_PAD) ? groundPad
					: (f & (VkMesh::GRP_ROAD | VkMesh::GRP_PATCH)) ? groundMark : nullptr;
				int kind = (f & VkMesh::GRP_RUNWAY) ? 0 : (f & VkMesh::GRP_PAD) ? 1 : (f & VkMesh::GRP_ROAD) ? 2 : 3;
				pc.maps[3] = r && r[1] > 0 ? -(1.0f + (float)(r[0] + 512 * std::min (r[1], 511) + 262144 * kind)) : -1.0f;
			}
			if (transparent && !ovr)
				for (int k = 0; k < 3; k++) pc.emissive[k] += objGlassGlow[k];
			if (ovr) { // self-illuminated display
				pc.diffuse[0] = pc.diffuse[1] = pc.diffuse[2] = ovr->off ? 0.005f * displayGain : displayGain;
				pc.diffuse[3] = 1.0f;
				pc.emissive[3] = 1.0f;
			}
			if (pass == RenderPass::Depth) { // model-view, motion and material (prepass.vert/frag)
				float pp[40];
				memcpy (pp, pc.modelView, sizeof(pc.modelView));
				memcpy (pp + 16, objMotion, sizeof(objMotion));
				if (groupTransforms && prevGroupTransforms && g < groupTransforms->size() &&
					memcmp ((*groupTransforms)[g].m, (*prevGroupTransforms)[g].m, sizeof(Mat4::m))) {
					// an animated group: view now -> group -> view then (as the
					// object's motion, with the group's last transform)
					Mat4 gm = Mat4::FromFloat (objMotion) * modelView * (*prevGroupTransforms)[g] * mv.AffineInverse ();
					gm.ToFloat (pp + 16);
				}
				memcpy (pp + 32, pc.pbr, sizeof(pc.pbr));
				pp[36] = pc.maps[0];
				pp[37] = std::max (pc.emissive[3], 0.0f); // unlit
				pp[38] = grp.alphaTest;
				pp[39] = 0.0f;
				vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pp), pp);
			} else {
				vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
			}
			if (!unseen) vkCmdDrawIndexed (cmd, count, 1, first, grp.vertexOffset, 0);
			if (objCabin && !unseen && pass != RenderPass::Depth && tex->renderTarget && !inProbe && !inView) {
				DisplayDraw dd{ vb, mesh->IndexBuffer (), first, count, (int32_t)grp.vertexOffset, {}, tex };
				memcpy (dd.modelView, pc.modelView, sizeof(dd.modelView));
				displayDraws.push_back (dd);
			}
			if (pass == RenderPass::Depth && rt && rt->Enabled ()) { // into the ray tracing scene
				RTScene::Part part;
				part.geo = { mesh->Id(), mesh->GeomVersion(), mesh->VertexBuffer(),
					(VkDeviceSize)grp.vertexOffset * sizeof(NTVERTEX), mesh->GroupVertexCount (g),
					mesh->IndexBuffer(), first, count };
				part.tex = tex;
				RTScene::Material &rm = part.mat;
				memcpy (rm.diffuse, pc.diffuse, sizeof(rm.diffuse));
				memcpy (rm.emissive, pc.emissive, sizeof(rm.emissive));
				rm.light = objLight;
				memcpy (rm.pbr, pc.pbr, sizeof(rm.pbr));
				rm.unlit = pc.emissive[3] > 0.5f;
				rm.alphaTest = grp.alphaTest > 0.0f;
				rm.owner = objOwner;
				rm.cabin = objCabin;
				memcpy (rm.vel, objVel, sizeof(rm.vel));
				rm.ground = objGround;
				// static groups: one instance for the mesh (below); animated
				// ones on their own
				if (mesh->rtAnimated.size() != mesh->nGroup()) mesh->rtAnimated.assign (mesh->nGroup(), 0);
				if (groupTransforms && g < groupTransforms->size() && !(*groupTransforms)[g].IsIdentity ())
					mesh->rtAnimated[g] = 1;
				if (mesh->rtAnimated[g]) rt->AddInstance (&part, 1, mv);
				else rtParts.push_back (part);
			}
		}
	}
	if (rtParts.empty()) return;
	// (a mesh whose vertices change: on its own until they have rested)
	// (a cabin's apart from the hull around it: its lamps' rays leave that out)
	if (rtJoin && mesh->rtSteady > RT_SETTLE && !memcmp (modelView.m, rtJoinMv.m, sizeof(modelView.m)))
		rtJoined[objCabin].insert (rtJoined[objCabin].end(), rtParts.begin(), rtParts.end());
	else rt->AddInstance (rtParts.data(), (uint32_t)rtParts.size(), modelView);
}

void Scene::AddMovingGroups (const VkMesh *mesh, const Mat4 &modelView, const std::vector<Mat4> *now, const std::vector<Mat4> *was, const std::vector<uint8_t> *visible)
{
	// (slower than this a shadow keeps up by itself; what is smaller than this, a needle or a knob, has hardly any)
	const double SLOW = 2e-4, SMALL = 0.03; // [m/frame], [m]
	const bool tf = now && was && now->size () == was->size ();
	double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 }; // the mesh moved as a whole
	for (uint32_t g = 0; g < mesh->nGroup (); g++) {
		const bool turned = tf && g < now->size () && memcmp ((*now)[g].m, (*was)[g].m, sizeof(Mat4::m));
		if (!objWas && !turned) continue;
		if (visible && g < visible->size () && !(*visible)[g]) continue;
		VECTOR3 c;
		double r, step = 0.0;
		if (!mesh->GroupSphere (g, c, r)) continue;
		for (int k = 0; k < 4; k++) { // (its centre, and three points about it: turning too)
			const VECTOR3 p = c + _V(k == 1 ? r : 0.0, k == 2 ? r : 0.0, k == 3 ? r : 0.0);
			VECTOR3 a = now && g < now->size () ? (*now)[g].TransformPoint (p) : p, b = turned ? (*was)[g].TransformPoint (p) : a;
			if (objWas) a = objNow->TransformPoint (a), b = objWas->TransformPoint (b);
			step = std::max (step, length (a - b));
		}
		if (step < SLOW) continue;
		const VECTOR3 v = modelView.TransformPoint (now && g < now->size () ? (*now)[g].TransformPoint (c) : c);
		if (objWas)
			for (int k = 0; k < 3; k++) lo[k] = std::min (lo[k], (&v.x)[k] - r), hi[k] = std::max (hi[k], (&v.x)[k] + r);
		else if (r > SMALL) rtl->AddMoving (&v.x, r);
	}
	if (lo[0] > hi[0]) return;
	const double c[3] = { 0.5 * (lo[0] + hi[0]), 0.5 * (lo[1] + hi[1]), 0.5 * (lo[2] + hi[2]) }, r = 0.5 * std::max ({ hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2] });
	if (r > SMALL) rtl->AddMoving (c, r);
}

void Scene::JoinRT (const Mat4 &mv)
{
	static const bool on = !getenv ("ORBITER_VK_RT_JOIN") || atoi (getenv ("ORBITER_VK_RT_JOIN"));
	rtJoin = on;
	rtJoinMv = mv;
	for (auto &j : rtJoined) j.clear ();
}

void Scene::FlushRT ()
{
	rtJoin = false;
	for (auto &j : rtJoined) {
		if (!j.empty()) rt->AddInstance (j.data(), (uint32_t)j.size(), rtJoinMv);
		j.clear ();
	}
}

void Scene::DrawMeshInstanced (const VkMesh *mesh, VkBuffer inst, VkDeviceSize instOfs, uint32_t count, RenderPass pass,
	const Mat4 *frameToView, bool impostor, float range, const float *tint)
{
	if (!count || !mesh->VertexBuffer() || !mesh->IndexBuffer() || pass == RenderPass::Transparent) return;
	VkCommandBuffer cmd = ctx->Cmd();
	VkBuffer vbs[2] = { mesh->VertexBuffer(), inst };
	VkDeviceSize ofs[2] = { 0, instOfs };
	VkDescriptorSet fset = FrameSet ();
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 2, 1, &camAtmSet, 0, nullptr);
	vkCmdBindVertexBuffers (cmd, 0, 2, vbs, ofs);
	vkCmdBindIndexBuffer (cmd, mesh->IndexBuffer(), 0, VK_INDEX_TYPE_UINT16);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pass == RenderPass::Depth ? (impostor ? meshPrepassImp : meshPrepassInst)
		: depthKept ? (impostor ? meshEqualImp : meshEqualInst) : (impostor ? meshOpaqueImp : meshOpaqueInst));

	// (the instances' transforms are relative to the camera, in the global
	// frame: the view's rotation remains)
	VkDescriptorSet boundTex = VK_NULL_HANDLE, boundMaps = VK_NULL_HANDLE;
	for (uint32_t g = 0; g < mesh->nGroup(); g++) {
		const VkMesh::Group &grp = mesh->GetGroup (g);
		if (!grp.nIndex || grp.transparent || (grp.usrFlag & VkMesh::GRP_HIDDEN)) continue;
		VkTexture *tex = grp.tex ? grp.tex : gc->TexMgr()->White();
		if (tex->set != boundTex) {
			vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 1, 1, &tex->set, 0, nullptr);
			boundTex = tex->set;
		}
		const TexMaps *maps = tex->maps;
		VkDescriptorSet ms = maps ? maps->set : gc->TexMgr()->DefaultMapSet();
		if (ms != boundMaps) {
			vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 3, 1, &ms, 0, nullptr);
			boundMaps = ms;
		}
		const MATERIAL &m = mesh->Material (grp.material);
		const PBRParams &pp = mesh->PBR (grp.material);
		MeshPushConstants pc;
		(frameToView ? *frameToView : view).ToFloat (pc.modelView);
		pc.diffuse[0] = m.diffuse.r, pc.diffuse[1] = m.diffuse.g, pc.diffuse[2] = m.diffuse.b, pc.diffuse[3] = m.diffuse.a;
		if (tint) for (int c = 0; c < 3; c++) pc.diffuse[c] *= tint[c];
		pc.emissive[0] = m.emissive.r, pc.emissive[1] = m.emissive.g, pc.emissive[2] = m.emissive.b, pc.emissive[3] = groundFill - 1.0f;
		pc.specular[0] = pc.specular[1] = pc.specular[2] = pc.specular[3] = 0.0f;
		pc.light[0] = pc.light[1] = pc.light[2] = objLight;
		pc.light[3] = objNight;
		pc.pbr[0] = pp.metalness, pc.pbr[1] = pp.roughness, pc.pbr[2] = pp.reflectivity, pc.pbr[3] = pp.f0;
		memset (pc.heat, 0, sizeof(pc.heat));
		pc.maps[0] = maps ? (float)maps->flags : 0.0f;
		pc.maps[1] = 0.0f;
		pc.maps[2] = grp.alphaTest;
		pc.maps[3] = range;
		if (pass == RenderPass::Depth) {
			float pr[40];
			memcpy (pr, pc.modelView, sizeof(pc.modelView));
			memcpy (pr + 16, objMotion, sizeof(objMotion));
			memcpy (pr + 32, pc.pbr, sizeof(pc.pbr));
			pr[36] = pc.maps[0];
			pr[37] = 0.0f;
			pr[38] = grp.alphaTest;
			pr[39] = range;
			vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pr), pr);
		} else {
			vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
		}
		vkCmdDrawIndexed (cmd, grp.nIndex, count, grp.firstIndex, grp.vertexOffset, 0);
	}
}

bool Scene::BaseKitReady () { return baseKit && baseKit->Ready (false); }

vkcity::Kit *Scene::BaseKit ()
{
	if (!baseKit || !baseKit->Ready (false)) {
		auto t0 = std::chrono::steady_clock::now ();
		if (!baseKit) baseKit = std::make_unique<vkcity::Kit> (ctx, gc->TexMgr());
		baseKit->Ready (true);
		oapiWriteLogV ("VulkanClient: the bases' building kit made in %.0f ms",
			std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count ());
	}
	return baseKit.get ();
}

void Scene::DrawBuildings (VkBuffer vb, VkBuffer ib, uint32_t firstIndex, uint32_t nIndex, VkBuffer inst, VkDeviceSize instOfs,
	uint32_t count, RenderPass pass, const Mat4 &frameToView, VkDescriptorSet kit, float hour, bool base)
{
	if (!count || !nIndex || pass == RenderPass::Transparent) return;
	if (pass == RenderPass::Depth && deferBuildings && !base) { // (RenderPrepass)
		DeferredBuildings d{ vb, ib, inst, instOfs, firstIndex, nIndex, count, camAtmSet, {} };
		frameToView.ToFloat (d.pr);
		memcpy (d.pr + 16, objMotion, sizeof(objMotion));
		d.pr[32] = 0.0f, d.pr[33] = 0.8f, d.pr[34] = 0.0f, d.pr[35] = 1.0f; // (pbr, as below)
		deferredBuildings.push_back (d);
		return;
	}
	VkCommandBuffer cmd = ctx->Cmd();
	VkBuffer vbs[2] = { vb, inst };
	VkDeviceSize ofs[2] = { 0, instOfs };
	VkDescriptorSet fset = FrameSet ();
	VkDescriptorSet ms = gc->TexMgr()->DefaultMapSet();
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
	// (the prepass reads a plain texture there: prepass.frag)
	VkDescriptorSet tset = pass == RenderPass::Depth ? gc->TexMgr()->White()->set : kit;
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 1, 1, &tset, 0, nullptr);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 2, 1, &camAtmSet, 0, nullptr);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 3, 1, &ms, 0, nullptr);
	vkCmdBindVertexBuffers (cmd, 0, 2, vbs, ofs);
	vkCmdBindIndexBuffer (cmd, ib, 0, VK_INDEX_TYPE_UINT16);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pass == RenderPass::Depth ? buildPrepass : buildOpaque);
	MeshPushConstants pc{};
	frameToView.ToFloat (pc.modelView);
	pc.diffuse[0] = pc.diffuse[1] = pc.diffuse[2] = pc.diffuse[3] = 1.0f;
	pc.light[0] = pc.light[1] = pc.light[2] = objLight;
	pc.light[3] = objNight;
	pc.emissive[3] = groundFill - 1.0f;
	pc.pbr[0] = 0.0f, pc.pbr[1] = 0.8f, pc.pbr[2] = 0.0f, pc.pbr[3] = 1.0f;
	pc.heat[0] = hour; // (building.frag: the windows lit at night)
	pc.specular[0] = base ? 1.0f : 0.0f; // (building.vert: a base's, no fade)
	if (pass == RenderPass::Depth) {
		float pr[40] = {};
		memcpy (pr, pc.modelView, sizeof(pc.modelView));
		memcpy (pr + 16, objMotion, sizeof(objMotion));
		memcpy (pr + 32, pc.pbr, sizeof(pc.pbr));
		pr[39] = base ? 1.0f : 0.0f; // (prepass_building.vert)
		vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pr), pr);
	} else {
		vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
	}
	vkCmdDrawIndexed (cmd, nIndex, count, firstIndex, 0, 0);
}

void Scene::DrawFarBuildings (VkBuffer ib, VkBuffer inst, uint32_t count, RenderPass pass, const Mat4 &frameToView, const float thin[4], float hour)
{
	if (!count || pass == RenderPass::Transparent) return;
	VkCommandBuffer cmd = ctx->Cmd();
	VkDeviceSize ofs = 0;
	VkDescriptorSet sets[4] = { FrameSet (), gc->TexMgr()->White()->set, camAtmSet, gc->TexMgr()->DefaultMapSet() };
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 4, sets, 0, nullptr);
	vkCmdBindVertexBuffers (cmd, 0, 1, &inst, &ofs);
	vkCmdBindIndexBuffer (cmd, ib, 0, VK_INDEX_TYPE_UINT16);
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pass == RenderPass::Depth ? farPrepass : farOpaque);
	if (pass == RenderPass::Depth) {
		float pr[40] = {};
		frameToView.ToFloat (pr);
		memcpy (pr + 16, objMotion, sizeof(objMotion));
		memcpy (pr + 32, thin, 4 * sizeof(float));
		vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pr), pr);
	} else {
		MeshPushConstants pc{};
		frameToView.ToFloat (pc.modelView);
		memcpy (pc.diffuse, thin, 4 * sizeof(float));
		pc.light[0] = pc.light[1] = pc.light[2] = objLight;
		pc.light[3] = objNight;
		pc.emissive[3] = groundFill - 1.0f;
		pc.pbr[1] = 0.85f, pc.pbr[3] = 1.0f;
		pc.heat[0] = hour;
		vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
	}
	vkCmdDrawIndexed (cmd, 18, count, 0, 0, 0);
}

void Scene::AddMeshRT (const VkMesh *mesh, const Mat4 &modelView, bool shadowOnly, const float *colour)
{
	if (!rt || !rt->Enabled () || !mesh->VertexBuffer()) return;
	rtParts.clear ();
	for (uint32_t g = 0; g < mesh->nGroup(); g++) {
		const VkMesh::Group &grp = mesh->GetGroup (g);
		if (!grp.nIndex || grp.transparent || (grp.usrFlag & VkMesh::GRP_HIDDEN)) continue;
		RTScene::Part part;
		part.geo = { mesh->Id(), mesh->GeomVersion(), mesh->VertexBuffer(),
			(VkDeviceSize)grp.vertexOffset * sizeof(NTVERTEX), mesh->GroupVertexCount (g),
			mesh->IndexBuffer(), grp.firstIndex, grp.nIndex };
		part.tex = grp.tex ? grp.tex : gc->TexMgr()->White();
		const MATERIAL &m = mesh->Material (grp.material);
		const PBRParams &pp = mesh->PBR (grp.material);
		RTScene::Material &rm = part.mat;
		rm.diffuse[0] = m.diffuse.r, rm.diffuse[1] = m.diffuse.g, rm.diffuse[2] = m.diffuse.b, rm.diffuse[3] = m.diffuse.a;
		if (colour) memcpy (rm.diffuse, colour, 3 * sizeof(float));
		rm.emissive[0] = m.emissive.r, rm.emissive[1] = m.emissive.g, rm.emissive[2] = m.emissive.b;
		rm.light = objLight;
		rm.pbr[0] = pp.metalness, rm.pbr[1] = pp.roughness, rm.pbr[2] = pp.reflectivity, rm.pbr[3] = pp.f0;
		rm.unlit = false;
		rm.alphaTest = grp.alphaTest > 0.0f;
		rm.owner = shadowOnly ? 0 : objOwner;
		memcpy (rm.vel, objVel, sizeof(rm.vel));
		rm.ground = objGround;
		rm.shadowOnly = shadowOnly;
		rtParts.push_back (part);
	}
	if (!rtParts.empty()) rt->AddInstance (rtParts.data(), (uint32_t)rtParts.size(), modelView);
}

void Scene::DrawStar (const Mat4 &modelView, const float rgb[3], double teff, double radius, uint32_t seed, const VECTOR3 *tide, bool roche, double compact, OBJHANDLE body)
{
	VkCommandBuffer cmd = ctx->Cmd();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, starPipe);
	VkDescriptorSet fset = FrameSet ();
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
	VkDescriptorSet ts = gc->TexMgr()->White()->set;
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 1, 1, &ts, 0, nullptr);
	VkDeviceSize ofs = 0;
	vkCmdBindVertexBuffers (cmd, 0, 1, &sphereVtx.buffer, &ofs);
	vkCmdBindIndexBuffer (cmd, sphereIdx.buffer, 0, VK_INDEX_TYPE_UINT32);
	MeshPushConstants pc{}; // (star.frag's layout)
	modelView.ToFloat (pc.modelView);
	for (int k = 0; k < 3; k++) pc.diffuse[k] = rgb[k];
	pc.diffuse[3] = 1.0f;
	// activity: cool dwarfs spotted and flaring, the Sun moderately
	double act = teff < 3900.0 ? 0.8 : teff < 5300.0 ? 0.45 : teff < 6500.0 ? 0.3 : 0.1;
	double t = oapiGetSimTime ();
	pc.emissive[0] = (float)act;
	pc.emissive[1] = (float)starClock;
	pc.emissive[2] = (float)std::clamp (1e6 / std::max (radius, 1.0), 1e-4, 0.02); // (granules ~1000 km)
	pc.emissive[3] = (float)(seed % 997);
	StarFlare fl[2];
	double boost;
	StarFlares (seed, teff, t, fl, boost);
	float *slot[2] = { pc.specular, pc.light };
	for (int k = 0; k < 2; k++) {
		slot[k][0] = (float)fl[k].dir.x, slot[k][1] = (float)fl[k].dir.y, slot[k][2] = (float)fl[k].dir.z;
		slot[k][3] = (float)(fl[k].bright * starFlare);
	}
	pc.pbr[0] = 0.06f; // (a flare's angular radius on the star)
	pc.maps[0] = 1e30f; // (the output's cap: none - PreExp holds the light in range)
	pc.maps[3] = radius < 4e7 ? 1.0f : 0.0f; // (a white dwarf: smooth)
	pc.maps[1] = (float)compact;
	pc.pbr[1] = (float)teff, pc.pbr[2] = (float)(radius / 6.957e8);
	if (tide) pc.heat[0] = (float)tide->x, pc.heat[1] = (float)tide->y, pc.heat[2] = (float)tide->z, pc.heat[3] = roche ? 2.0f : 1.0f;
	if (body) {
		const NeutronLook nl = NeutronKind (body);
		pc.heat[0] = nl.young, pc.heat[1] = nl.magnetar;
	}
	vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
	vkCmdDrawIndexed (cmd, sphereNIdx, 1, 0, 0, 0);
}

void Scene::DrawStarGlow (const VECTOR3 &pos, const MATRIX3 &R, const float rgb[3], double teff, double radius, uint32_t seed, double jets, double bent, OBJHANDLE body)
{
	if (inProbe) return;
	constexpr double JET_LENGTH = 1.5e9; // [m] (0.01 AU: across the view from where a trip arrives)
	const VECTOR3 vp = RelApparentView (ViewPos (pos));
	const double dist = length (vp), rs = radius / 6.957e8;
	if (dist <= 1.02 * radius) return;
	// (the corona: where the disc is large enough on the screen to have one)
	double show = std::clamp ((PixelSize (radius, dist) - 12.0) / 28.0, 0.0, 1.0);
	if (vp.z < -6.0 * radius) show = 0.0;
	if (show <= 0.0 && jets <= 0.0) return;
	const int kind = radius < 1e5 ? 4 : radius < 4e7 ? 3 : rs > 100.0 && teff < 7500.0 ? 2 : teff > 7500.0 ? 1 : 0;
	// (as shown: the disc's light as far as it is not far over white)
	const double E = std::max ((double)displayExposure, 1e-30), lum = 0.2126 * rgb[0] + 0.7152 * rgb[1] + 0.0722 * rgb[2];
	const double k = show * std::min (1.0, 1.1 / std::max (lum * E, 1e-30)) * OutP ();
	struct { float ax[4], ay[4], az[4], centre[4], colour[4], proj[4], prm[4], jet[4]; } pc{};
	const VECTOR3 a[3] = { _V(R.m11, R.m21, R.m31), _V(R.m12, R.m22, R.m32), _V(R.m13, R.m23, R.m33) };
	float *ax[3] = { pc.ax, pc.ay, pc.az };
	for (int i = 0; i < 3; i++) {
		VECTOR3 v = ViewDir (a[i]);
		ax[i][0] = (float)v.x, ax[i][1] = (float)v.y, ax[i][2] = (float)v.z;
	}
	pc.ax[3] = (float)(radius * bent);
	pc.centre[0] = (float)vp.x, pc.centre[1] = (float)vp.y, pc.centre[2] = (float)vp.z, pc.centre[3] = (float)kind;
	for (int i = 0; i < 3; i++) pc.colour[i] = (float)(rgb[i] * k);
	pc.proj[0] = proj[0], pc.proj[1] = proj[5], pc.proj[2] = proj[8], pc.proj[3] = proj[9];
	const NeutronLook nl = body ? NeutronKind (body) : NeutronLook{ 0.0f, 1.0f, 0.0f, 0.0f };
	// (at its near surface; a magnetar's arcs before its disc, too: drawn larger, its light bent)
	pc.prm[0] = (float)std::min (nearPlane / std::max (dist - 1.02 * radius * (nl.magnetar > 0.0f ? bent : 1.0), nearPlane), 1.0);
	pc.prm[1] = (float)starClock, pc.prm[2] = (float)(seed % 997);
	pc.prm[3] = teff < 3900.0 ? 0.8f : teff < 5300.0 ? 0.45f : 0.3f;
	pc.ay[3] = jets > 0.0 ? nl.torus : 0.0f, pc.az[3] = nl.magnetar > 0.0f ? (float)(1.0 - 1.0 / (bent * bent)) : 0.0f; // (its arcs)
	const double j = jets * nl.jet * 0.75 / E * OutP ();
	pc.jet[0] = (float)(0.5 * j), pc.jet[1] = (float)(0.75 * j), pc.jet[2] = (float)(1.25 * j), pc.jet[3] = jets > 0.0 ? (float)JET_LENGTH : 0.0f;
	VkCommandBuffer cmd = ctx->Cmd ();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, starGlowPipe);
	vkCmdPushConstants (cmd, starGlowLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
	vkCmdDraw (cmd, 3, 1, 0, 0);
}

void Scene::StarFlares (uint32_t seed, double teff, double t, StarFlare out[2], double &boost)
{
	out[0] = out[1] = StarFlare ();
	boost = 1.0;
	if (teff >= 4000.0) return; // (flares of hotter stars are faint against their discs)
	auto hash = [](uint64_t x) {
		x += 0x9e3779b97f4a7c15ull;
		x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
		x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
		x ^= x >> 31;
		return (double)(x >> 11) / (double)(1ull << 53);
	};
	// (per hour: a flare starting with probability RATE; brightness falling
	// as a power law, rare large ones; rising over 30 s, fading over
	// minutes to an hour)
	const double RATE = 0.6, HOUR = 3600.0;
	int64_t b0 = (int64_t)std::floor (t / HOUR);
	for (int64_t b = b0 - 3; b <= b0; b++) {
		uint64_t k = ((uint64_t)seed << 40) ^ (uint64_t)b * 0x100000001b3ull;
		if (hash (k) >= RATE) continue;
		double start = ((double)b + hash (k + 1)) * HOUR, dt = t - start;
		if (dt < 0.0) continue;
		double amp = std::min (30.0, 0.4 * std::pow (std::max (hash (k + 2), 1e-3), -1.2));
		double tau = 180.0 + 1500.0 * hash (k + 3);
		double f = dt < 30.0 ? amp * dt / 30.0 : amp * std::exp (-(dt - 30.0) / tau);
		if (f < 1e-3) continue;
		double lat = std::asin ((2.0 * hash (k + 4) - 1.0) * 0.7), lon = 6.283185307 * hash (k + 5);
		StarFlare s{ _V(std::cos (lat) * std::cos (lon), std::sin (lat), std::cos (lat) * std::sin (lon)), f };
		boost += f * 0.003 * 0.06 * 0.06 / 0.0036; // (its share of the disc's light, ~patch area)
		if (s.bright > out[0].bright) out[1] = out[0], out[0] = s;
		else if (s.bright > out[1].bright) out[1] = s;
	}
}

void Scene::DrawSphere (const Mat4 &modelView, const float colour[4], bool unlit, VkTexture *tex)
{
	DrawGeometry (sphereVtx.buffer, sphereIdx.buffer, sphereNIdx, modelView, tex, colour, unlit, false);
}

void Scene::DrawRing (VkBuffer vb, VkBuffer ib, uint32_t nIdx, const Mat4 &modelView, VkTexture *tex,
	const float ring[4], const float legacy[4], bool shadow)
{
	VkCommandBuffer cmd = ctx->Cmd();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow ? ringShadowPipe : ringPipe);
	VkDescriptorSet fset = FrameSet ();
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 2, 1, &camAtmSet, 0, nullptr); // (ring.frag: the air about the camera)
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 1, 1, &tex->set, 0, nullptr);
	VkDeviceSize ofs = 0;
	vkCmdBindVertexBuffers (cmd, 0, 1, &vb, &ofs);
	vkCmdBindIndexBuffer (cmd, ib, 0, VK_INDEX_TYPE_UINT32);
	MeshPushConstants pc{}; // (ring.glsl's layout)
	modelView.ToFloat (pc.modelView);
	memcpy (pc.diffuse, ring, 4 * sizeof(float));
	memcpy (pc.emissive, legacy, 4 * sizeof(float));
	vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
	vkCmdDrawIndexed (cmd, nIdx, 1, 0, 0, 0);
}

void Scene::DrawGeometry (VkBuffer vb, VkBuffer ib, uint32_t nIdx, const Mat4 &modelView,
	VkTexture *tex, const float colour[4], bool unlit, bool blend)
{
	VkCommandBuffer cmd = ctx->Cmd();
	vkCmdBindPipeline (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, blend ? meshBlend : meshOpaque);
	VkDescriptorSet fset = FrameSet ();
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &fset, 0, nullptr);
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 2, 1, &camAtmSet, 0, nullptr);
	VkDescriptorSet ts = (tex ? tex : gc->TexMgr()->White())->set;
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 1, 1, &ts, 0, nullptr);
	VkDescriptorSet ms = gc->TexMgr()->DefaultMapSet();
	vkCmdBindDescriptorSets (cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 3, 1, &ms, 0, nullptr);
	VkDeviceSize ofs = 0;
	vkCmdBindVertexBuffers (cmd, 0, 1, &vb, &ofs);
	vkCmdBindIndexBuffer (cmd, ib, 0, VK_INDEX_TYPE_UINT32);
	MeshPushConstants pc{};
	modelView.ToFloat (pc.modelView);
	memcpy (pc.diffuse, colour, 4 * sizeof(float));
	pc.light[0] = pc.light[1] = pc.light[2] = 1.0f;
	pc.light[3] = 1.0f;
	pc.pbr[1] = 1.0f; // matte, no reflections
	pc.emissive[3] = unlit ? 1.0f : 0.0f;
	pc.maps[1] = 1.0f; // not in the prepass: no ambient occlusion
	vkCmdPushConstants (cmd, meshLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
	vkCmdDrawIndexed (cmd, nIdx, 1, 0, 0, 0);
}

// How sheltered the water about the camera is, from the core (SeaShelter.h):
// two grids of SHELTER_N cells a side, made again when the camera has gone an
// eighth of one (in the background: until then the last map). Before the
// frame's descriptors are written.
void Scene::UpdateShelter ()
{
	OBJHANDLE hp = oapiCameraProxyGbody ();
	if (!hp || oapiGetObjectType (hp) != OBJTP_PLANET) return;
	const int rows0 = oapiSeaShelterRows (hp, 0);
	if (!rows0) return;
	VECTOR3 cg;
	oapiCameraGlobalPos (&cg);
	double lng, lat, rad;
	oapiGlobalToEqu (hp, cg, &lng, &lat, &rad);
	const double alt = rad - oapiGetSize (hp);
	if (alt > SHELTER_ALT) return;
	if (hp != shelterPlanet) shelterPlanet = hp, shelterHave = false;
	bool move = !shelterHave;
	int org[2][2];
	for (int g = 0; g < 2; g++) {
		shelterRows[g] = g ? oapiSeaShelterRows (hp, 1) : rows0;
		const int step = SHELTER_N / 8, half = SHELTER_N / 2;
		org[g][0] = (int)floor (((PI05 - lat) / PI * shelterRows[g] - half) / step + 0.5) * step;
		org[g][1] = (int)floor (((lng + PI) / PI * shelterRows[g] - half) / step + 0.5) * step;
		int dc = abs (org[g][1] - shelterOrg[g][1]) % (2 * shelterRows[g]);
		dc = std::min (dc, 2 * shelterRows[g] - dc);
		if (abs (org[g][0] - shelterOrg[g][0]) > step || dc > step) move = true;
	}
	if (!move) return;
	// (far from where the map is, a new scene: now, if it is the first picture; else when it is ready: 120 ms in the Alps)
	const bool jump = !shelterHave || abs (org[1][0] - shelterOrg[1][0]) > SHELTER_N / 3 || abs (org[0][0] - shelterOrg[0][0]) > SHELTER_N / 3
		|| std::min (abs (org[0][1] - shelterOrg[0][1]), 2 * rows0 - abs (org[0][1] - shelterOrg[0][1])) > SHELTER_N / 3;
	std::vector<uint16_t> m[2];
	for (int g = 0; g < 2; g++) {
		m[g].resize ((size_t)SHELTER_N * SHELTER_N);
		if (!oapiSeaShelterMap (hp, g, org[g][0], org[g][1], SHELTER_N, m[g].data (), jump && alt < 50e3 && MakeNow ())) return;
	}
	auto half = [](uint16_t v) -> uint16_t { // (v / 65535 as a half float)
		if (v < 4) return 0;
		int e;
		double m = frexp (v / 65535.0, &e); // (0.5..1)
		int q = (int)lround ((m * 2.0 - 1.0) * 1024.0) + ((e + 14) << 10);
		return (uint16_t)std::max (q, 0);
	};
	std::vector<uint16_t> px ((size_t)SHELTER_N * SHELTER_N * 4);
	for (size_t i = 0; i < m[0].size (); i++) {
		px[4 * i] = half (m[0][i]), px[4 * i + 1] = half (m[1][i]);
		px[4 * i + 2] = 0, px[4 * i + 3] = 0x3c00;
	}
	VkTexture *t = gc->TexMgr()->CreateRGBAHalf (SHELTER_N, SHELTER_N, px.data ());
	if (!t) return;
	if (shelterTex) gc->TexMgr()->Release (shelterTex);
	shelterTex = t;
	memcpy (shelterOrg, org, sizeof (org));
	shelterHave = true;
	for (VkTexture *&o : shelterBound) o = nullptr; // (a new texture may have the old one's address)
}

// The sea's swell near the camera (Water W8): the core's components about
// the point under the camera on the water's mean surface, their phases at
// this frame's time; the tile shaders raise the sea's surface by it
// (swell.glsl), so a vessel afloat rides the waves drawn.
void Scene::FillSwell (void *pfu)
{
	FrameUniforms &fu = *(FrameUniforms*)pfu;
	fu.swellCentre[3] = 0.0f;
	fu.shelterPrm[3] = 0.0f;
	if (const char *e = getenv ("ORBITER_VK_SWELL")) if (*e && !atoi (e)) return;
	OBJHANDLE hp = oapiCameraProxyGbody ();
	if (!hp || oapiGetObjectType (hp) != OBJTP_PLANET) return;
	SEAPARAM sp;
	if (!oapiGetSeaParams (hp, &sp, sizeof (sp)) || sp.hs <= 0.0) return;
	VECTOR3 pp, cg = camPos;
	oapiGetGlobalPos (hp, &pp);
	double lng, lat, rad;
	oapiGlobalToEqu (hp, cg, &lng, &lat, &rad);
	double R = oapiGetSize (hp);
	const double RANGE = 2500.0; // [m] about the point under the camera
	const bool shel = shelterHave && hp == shelterPlanet && rad - R <= SHELTER_ALT; // (UpdateShelter)
	const bool waves = rad - R <= 4.0 * RANGE;
	if (!waves && !shel) return;
	double datum = 0.0, seabed;
	oapiIsWater (hp, lng, lat, &datum, &seabed);
	static SEASWELLCOMP comp[SWELL_MAX];
	int n = waves ? oapiSeaSwellComponents (hp, lng, lat, oapiGetSimMJD (), comp, SWELL_MAX) : 0;
	if (n <= 0 && !shel) return;
	MATRIX3 Rp;
	oapiGetRotationMatrix (hp, &Rp);
	double slng = sin (lng), clng = cos (lng), slat = sin (lat), clat = cos (lat);
	VECTOR3 up = mul (Rp, _V(clat * clng, slat, clat * slng));
	VECTOR3 east = mul (Rp, _V(-slng, 0, clng)), north = mul (Rp, _V(-slat * clng, clat, -slat * slng));
	double Rs = R + datum;
	VECTOR3 c = view.TransformPoint (pp - camPos);
	VECTOR3 ref = view.TransformPoint (pp + up * Rs - camPos);
	VECTOR3 ev = view.TransformPoint (east), nv = view.TransformPoint (north);
	for (int k = 0; k < 3; k++) {
		fu.swellCentre[k] = (float)c.data[k];
		fu.swellRef[k] = (float)ref.data[k];
		fu.swellEast[k] = (float)ev.data[k];
		fu.swellNorth[k] = (float)nv.data[k];
	}
	fu.swellCentre[3] = (float)Rs;
	fu.swellRef[3] = n > 0 ? (float)RANGE : 0.0f;
	if (shel) {
		const double k0 = pow (2.0 * PI / std::max (sp.tp, 0.1), 2.0) / (GGRAV * oapiGetMass (hp) / (R * R));
		fu.shelterPrm[0] = (float)slat, fu.shelterPrm[1] = (float)clat;
		fu.shelterPrm[2] = (float)(0.625 * k0 * k0), fu.shelterPrm[3] = 1.0f; // (sea::ShelterQ)
		for (int g = 0; g < 2; g++) {
			// (the cells' centres are the texels')
			const double nr = shelterRows[g], u = (lng + PI) / PI * nr, v = (PI05 - lat) / PI * nr;
			double du = u - shelterOrg[g][1];
			du -= 2.0 * nr * floor (du / (2.0 * nr) + 0.25); // (across the date line)
			fu.shelterUV[g][0] = (float)(du / SHELTER_N), fu.shelterUV[g][1] = (float)((v - shelterOrg[g][0]) / SHELTER_N);
			fu.shelterUV[g][2] = fu.shelterUV[g][3] = (float)(nr / PI / SHELTER_N);
		}
	}
	fu.swellEast[3] = (float)n;
	for (int i = 0; i < n; i++) {
		fu.swellComp[i][0] = (float)comp[i].a, fu.swellComp[i][1] = (float)comp[i].k;
		fu.swellComp[i][2] = (float)comp[i].dx, fu.swellComp[i][3] = (float)comp[i].dz;
		fu.swellPhase[i / 4][i % 4] = (float)comp[i].phase;
	}
}
