// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Shock waves and vapour about ships flying near and beyond the speed of
// sound.
// Each frame, for the largest few of them on the screen:
// - the ship's meshes are drawn seen along the flow (as for the reentry
//   plasma, Plasma.h): the flow map
// - from it, the surfaces of its shocks: the envelopes of the Mach cones of
//   all of its hull, of its wings and of its rear end (shock_env.comp)
// - the light bent by the air's jump in density at them, from a copy of the
//   scene (shock.frag), and the vapour - the cone near Mach 1, the sheets
//   over the wings in a hard turn, in moist air (shock_vapour.frag)
// Not from within the ship, nor with multisampling (as the heat shimmer).
// =======================================================================

#ifndef __SHOCKWAVES_H
#define __SHOCKWAVES_H

#include "VkContext.h"
#include "VkMath.h"
#include <vector>

class VkMesh;

/// The air about a ship this frame
struct ShockState {
	double mach = 0.0;
	float shock = 0.0f;   // the shocks' strength (0: none), by the Mach number and the air's density
	float cone = 0.0f;    // the vapour cone's density (0..1)
	float wing = 0.0f;    // the vapour's over the wings (0..1)
	float sinAoA = 0.0f;  // the flow's incidence on the wings
	float sunlight = 1.0f;
	VECTOR3 dirView{};    // its motion through the air (view space)
	VECTOR3 refView{};    // an axis of the ship across it
	/// strengths by the Mach number, the air's density [kg/m^3], its
	/// humidity (0..1) and the lift [weights on Earth]
	static float ShockOf (double mach, double rho);
	static float ConeOf (double mach, double humidity);
	static float WingOf (double mach, double humidity, double load);
};

class ShockRenderer {
public:
	bool Init (vkc::Context *ctx, VkDescriptorSetLayout frameLayout, VkImageView detailNoise);
	void Shutdown ();
	/// the opaque scene's view depth (Scene::BeginFrame; the images are made there once wanted)
	void SetPrepass (VkImageView prepass);
	/// start of the frame's ships
	void Begin (VkDescriptorSet frameSet, double simt);
	bool On () const { return pipe[0] && (level > 0 || vapour); }
	/// a ship of radius size [m] centred at centreView; its index for AddMesh (-1: not drawn)
	int Add (const ShockState &s, double size, const VECTOR3 &centreView);
	void AddMesh (int i, const VkMesh *mesh, const Mat4 &modelView, const std::vector<Mat4> *groupTransforms,
		const std::vector<uint8_t> *groupVisible);
	bool Pending () const { return !ships.empty (); }
	/// the flow maps, the shocks' surfaces, the copy of the scene (outside rendering scopes)
	void Prepare ();
	/// into the scene with the reactive mask bound
	void Draw ();
	int level = 1;       ///< the shocks' refraction: 0 off, 1 subtle, 2 strong
	bool vapour = true;

private:
	struct MeshRef { const VkMesh *mesh; Mat4 mv; const std::vector<Mat4> *grpT; const std::vector<uint8_t> *grpVis; };
	struct Ship { ShockState s; double size, px, dist; std::vector<MeshRef> meshes; Mat4 toFlow; };
	void CreateImages ();
	void FreeImages ();
	vkc::Image MakeImage (VkFormat fmt, uint32_t w, uint32_t h, VkImageUsageFlags usage);

	vkc::Context *ctx = nullptr;
	VkPipelineLayout flowLayout = VK_NULL_HANDLE, envLayout = VK_NULL_HANDLE, drawLayout = VK_NULL_HANDLE;
	VkPipeline flowPipe = VK_NULL_HANDLE, envPipe = VK_NULL_HANDLE, pipe[2] = {}; // (refraction, vapour)
	VkDescriptorSetLayout envSetLayout = VK_NULL_HANDLE, drawSetLayout = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkDescriptorSet envSet = VK_NULL_HANDLE, drawSet = VK_NULL_HANDLE, frameSet = VK_NULL_HANDLE;
	VkSampler linearClamp = VK_NULL_HANDLE, nearestClamp = VK_NULL_HANDLE, repeatSampler = VK_NULL_HANDLE;
	vkc::Image flowMap, envMap, source;
	vkc::Buffer points;
	uint32_t gen = ~0u;       // the swapchain's generation the images are of
	bool wanted = false, ready = false, prepared = false;
	VkImageView prepassView = VK_NULL_HANDLE, detailView = VK_NULL_HANDLE;
	float time = 0.0f;
	double lastSimT = -1e30;
	uint32_t frameNo = 0;
	std::vector<Ship> ships;
};

#endif // !__SHOCKWAVES_H
