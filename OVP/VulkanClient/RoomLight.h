// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The light of lamps in a ship's rooms, bays and wells (LightEmitter::
// SetEnclosed, and cockpit lamps seen from outside): it ends at the first
// thing it meets, and so gets out through openings and windows only. A map
// round each lamp holds how far its light goes in each direction (hardware
// ray queries against the ship as it stands in this frame, its doors with
// it); the shaders look it up (lights.glsl RoomVis). For any number of
// lamps, in all passes: the rays per pixel (RTLighting) are for the first
// four lights, and let light out of a hull, as emitters may sit inside it.
// =======================================================================

#ifndef __ROOMLIGHT_H
#define __ROOMLIGHT_H

#include "VkContext.h"
#include <cstdint>

class RoomLight {
public:
	static constexpr int LAMPS = 32;
	static constexpr uint32_t SIZE = 256; // texels each way: 0.7 degrees
	static constexpr uint32_t PARTS = 4;  // a map is four, a part of a texel apart (lights.glsl ROOM_AT), each traced every fourth frame (a lamp's first at once)
	static constexpr uint32_t LAYERS = LAMPS * PARTS + 16; // the last: how near (two) and how far (two) each part of each map goes, how high (two) and how low (two) it ends, 64 x 64 a lamp; and eight for the making of them

	/// The maps exist without ray tracing too (the frame set names them).
	void Init (vkc::Context *ctx);
	/// frame: frame set layout; rtScene, rtTex: the ray tracing scene's
	void InitRT (VkDescriptorSetLayout frame, VkDescriptorSetLayout rtScene, VkDescriptorSetLayout rtTex);
	void Shutdown ();
	bool Enabled () const { return pipe != VK_NULL_HANDLE; }

	/// The map of a lamp (key: its ship and number), -1: none free. A lamp
	/// keeps its map from frame to frame. light: its number in the main view's
	/// frame.lights (-1: another view, which has the main view's maps only)
	int Slot (uint64_t key, int light);
	/// The main view's lights are about to ask for their maps
	void Begin ();
	/// Trace the maps asked for since Begin (outside rendering scopes, after
	/// the ray tracing scene is built)
	void Trace (VkDescriptorSet frameSet, VkDescriptorSet rtSet, VkDescriptorSet texSet);

	VkImageView View () const { return map.view; }
	VkSampler Sampler () const { return sampler; }

private:
	vkc::Context *ctx = nullptr;
	vkc::Image map;
	VkSampler sampler = VK_NULL_HANDLE;
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkDescriptorSet set = VK_NULL_HANDLE;
	VkPipelineLayout layout = VK_NULL_HANDLE;
	VkPipeline pipe = VK_NULL_HANDLE;
	uint64_t keys[LAMPS] = {}; // (0: free)
	int lights[LAMPS] = {};
	uint32_t used = 0, fresh = 0, frameNo = 0; // a bit for each map asked for; for each new one
};

#endif // !__ROOMLIGHT_H
