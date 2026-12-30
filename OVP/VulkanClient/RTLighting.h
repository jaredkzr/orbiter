// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Ray traced lighting visibility (hardware ray queries): for each pixel of
// the prepass, the visibility of the sun (soft shadows), ambient occlusion,
// the visibility of the lit planet nearby (planet light) and shadows of
// the strongest local lights. One noisy estimate per frame, accumulated
// over frames and filtered; the scene shaders read the result (frame set)
// in place of the shadow maps and screen-space ambient occlusion.
// =======================================================================

#ifndef __RTLIGHTING_H
#define __RTLIGHTING_H

#include "VkContext.h"

class RTLighting {
public:
	static constexpr VkFormat VIS_FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;
	static constexpr VkFormat LIGHT_FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT; // (8 bits: a history that moves by a 15th stops up to 0.03 short, and the glow outside a cabin's windows came out mottled)
	static constexpr int SHADOWED_LIGHTS = 4;

	/// frame: frame set layout; rtScene: ray tracing scene set layout
	/// rtTex: the ray tracing scene's bindless textures (alpha-tested foliage)
	bool Init (vkc::Context *ctx, VkDescriptorSetLayout frame, VkDescriptorSetLayout rtScene, VkDescriptorSetLayout rtTex);
	void Shutdown ();
	bool Enabled () const { return ctx != nullptr; }

	/// (Re)create the images for the current extent. Returns true if they
	/// were recreated (descriptors referring to them must be rewritten; the
	/// GPU is idle then).
	bool EnsureSize (VkImageView prepass, VkImageView velocity, VkImageView material);
	/// Trace and filter (outside rendering scopes, after the ray tracing
	/// scene is built)
	void Compute (VkDescriptorSet frameSet, VkDescriptorSet rtSet, VkDescriptorSet texSet, float fx, float fy, const float jitter[2],
		float sunRadius, bool reset);

	/// results (general layout)
	VkImageView VisView () const { return outA.view; }
	VkImageView LightView () const { return outL.view; }
	VkSampler Sampler () const { return nearest; }

	/// a local light's shadow ray is left out where the light it brings,
	/// as displayed (times the exposure), is below this
	/// (ORBITER_VK_FLAME_REACH=<threshold>; 0: always traced, as before)
	float shadowCut = 0.002f;
	/// the display's exposure (the last frame's: scene light -> display)
	float exposure = 1.0f;
	/// the brightest of the shadowed local lights, at the light itself
	/// (scene units): below shadowCut, none has a shadow to be seen, and the
	/// passes leave them out
	float lightPeak = 1e30f;
	float aoRadius = 4.0f;     // [m]
	float aoMaxDist = 2000.0f; // [m]
	static constexpr float CABIN_AO = 0.9f; // [m] the camera in a cabin (VkMesh::GRP_CABIN): its walls are nearer than aoRadius all round
	bool inCabin = false;
	bool outside = false;      // ... with lights but its lamps among the shadowed ones
	int glow = 0;              // ... which of them is the glow outside its windows (1 ..; 0: none)
	float moving[4][4] = {};   // ... things moving in it in this frame: centre (view space), reach [m]
	int nMoving = 0;
	/// a thing moving in the cabin (centre in view space, reach): beyond four, the two nearest go together
	void AddMoving (const double c[3], double r);
	bool share = true;         // in a cabin: one ray a pixel at most, the signals taking turns (ORBITER_VK_CABIN_RAYS=0: a ray each)

private:
	void CreateImages (VkImageView prepass, VkImageView velocity, VkImageView material);
	void DestroyImages ();
	vkc::Image CreateImage (VkFormat fmt);

	vkc::Context *ctx = nullptr;
	VkExtent2D extent{};
	uint32_t generation = ~0u;
	vkc::Image rawA, rawL, accA[2], accL[2], accN[2], outA, outL;
	int cur = 0;
	bool historyValid = false;
	uint32_t frameNo = 0;
	VkSampler nearest = VK_NULL_HANDLE;
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkDescriptorSet sets[2] = {};
	VkPipelineLayout traceLayout = VK_NULL_HANDLE, layout = VK_NULL_HANDLE;
	VkPipeline tracePipe = VK_NULL_HANDLE, sharedPipe[2] = {}, temporalPipe[2] = {}, filterPipe[2] = {}; // (temporal, filter: without, with local lights)
};

#endif // !__RTLIGHTING_H
