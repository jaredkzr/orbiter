// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The field about a ship under way on its warp drive (oapiGetWarpState):
// a thin shell round it that bends the light of the sky behind it near its
// rim and glows faintly there, and threads of light that run past along the
// course. Drawn over the finished scene from a copy of it (warp_field.frag).
// From within the ship (warp_seat.frag) threads that come out of the course
// ahead and a faint light round it, added to the scene: no copy. Not with multisampling (as the
// shock waves, ShockWaves.h).
// =======================================================================

#ifndef __WARPFIELD_H
#define __WARPFIELD_H

#include "VkContext.h"
#include "VkMath.h"
#include <vector>

class WarpFieldRenderer {
public:
	bool Init (vkc::Context *ctx, VkDescriptorSetLayout frameLayout);
	void Shutdown ();
	/// the opaque scene's view depth (Scene::BeginFrame; the images are made there once wanted)
	void SetPrepass (VkImageView prepass);
	/// start of the frame's ships; white: the scene value shown as white
	void Begin (VkDescriptorSet frameSet, double simt, float white);
	bool On () const { return pipe && level > 0; }
	/// a ship of radius size [m] at centre, its course dir, an axis across it ref (view space);
	/// strength 0..1, speed [m/s]; inside: seen from within it
	void Add (double strength, double speed, double size, const VECTOR3 &centre, const VECTOR3 &dir, const VECTOR3 &ref, bool inside);
	/// whether a copy of the scene is wanted: a ship seen from outside
	bool Pending () const { for (const Ship &s : ships) if (!s.inside) return true; return false; }
	/// the copy of the scene (outside rendering scopes)
	void Prepare ();
	/// into the scene with the reactive mask bound
	void Draw ();
	int level = 2;       ///< 0 off, 1 subtle, 2 medium, 3 strong

private:
	struct Ship { double strength, run, size, dist; Mat4 toField; bool inside; };
	void CreateImages ();
	void FreeImages ();

	vkc::Context *ctx = nullptr;
	VkPipelineLayout layout = VK_NULL_HANDLE;
	VkPipeline pipe = VK_NULL_HANDLE, seat = VK_NULL_HANDLE; // (from outside, from within)
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkDescriptorSet set = VK_NULL_HANDLE, frameSet = VK_NULL_HANDLE;
	VkSampler linearClamp = VK_NULL_HANDLE, nearestClamp = VK_NULL_HANDLE;
	vkc::Image source;
	VkImageView prepassView = VK_NULL_HANDLE;
	uint32_t gen = ~0u;       // the swapchain's generation the image is of
	bool wanted = false, outside = false, ready = false, prepared = false; // (outside: the copy's image wanted)
	double lastSimT = -1e30, step = 0.0, run = 0.0; // [s], and how far the threads have run [sizes]
	float white = 1.0f;
	std::vector<Ship> ships;
};

#endif // !__WARPFIELD_H
