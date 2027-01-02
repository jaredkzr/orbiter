// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Space bent by the field of a ship's warp drive, as it is seen: a lens
// about the ship that moves the stars, the Milky Way, the Sun, planets and
// moons behind it, and the whole sky from within the ship
// (oapiGetWarpField; the rays: warplens.glsl, the speeds they are drawn for:
// Src/Orbiter/WarpLens.h).
//
// Each frame with a field up: the rays from the camera's place are traced
// into a table (warp_table.comp); the sky is drawn through it
// (warp_lens.frag) over what was drawn of it unbent, before all that is
// near; the stars as points (warp_stars.comp). Planets come from
// pictures of their own, taken one a frame in the reflections' turn
// (Scene::RenderFar): the lens shows parts of them that are out of view or
// behind the ship. Its memory (178 MB, from the seat beside a planet
// 81 MB more at 2560x1440) is taken as a field is first seen and given back a
// while after the last; without room for it there is no lens. Without a field
// nothing runs. Not with multisampling.
// =======================================================================

#ifndef __WARPFIELD_H
#define __WARPFIELD_H

#include "VkContext.h"
#include "VkMath.h"
#include "GalaxySky.h"
#include "StarBins.h"
#include <vector>

class WarpFieldRenderer {
public:
	static constexpr int LAYERS = 12, FACES = LAYERS + 1, BODIES = 8, SUNS = 4; // (warpframe.glsl)
	static constexpr uint32_t STAR_CAP = 1u << 18;

	/// A camera's view of the field (WfView)
	struct View { float row[3][4] = {}, cam[4] = {}, pole[4] = {}, e1[4] = {}; };
	/// A frame's parameters (warpframe.glsl WarpFrame)
	struct Frame {
		View now, then;
		float proj[4], jitter[4], thenRow[3][4], gal[3][4], colour[3][4], starColour[3][4], sky[4], star[4], count[4];
		float body[BODIES][4], bodyThen[BODIES][4], bodyFace[BODIES][4];
		float faceRow[FACES * 3][4], faceCam[FACES][4];
		float sun[SUNS][4], sunColour[SUNS][4];
	};

	bool Init (vkc::Context *ctx, GalaxySky *sky, StarField *stars);
	void Shutdown ();
	bool Can () const { return lensPipe != VK_NULL_HANDLE; }

	/// A frame with a field (outside rendering scopes): the images made the first time; the
	/// parameters to be filled in until Draw. NULL: there is no memory for it. (sharp: with the
	/// picture as large as the scene, if there is room for that as well)
	Frame *Begin (bool sharp);
	bool Sharp () const { return face[1].image != VK_NULL_HANDLE; }
	/// Trace the rays and place the stars (outside rendering scopes; stars: they are shown)
	void Trace (bool stars);
	/// A frame without one
	void Rest ();

	/// the pictures of planets: the target one is drawn into, and then kept as layer
	/// (layer LAYERS: one as large as the scene, of what the seat's view shows)
	uint32_t FaceSize () const { return faceSize; }
	VkExtent2D FaceExtent (int layer) const { return layer < LAYERS ? VkExtent2D{ faceSize, faceSize } : sharpSize; }
	vkc::Target FaceColor (int layer) const { const vkc::Image &i = face[layer == LAYERS]; return { i.image, i.view, ctx->sceneFormat, FaceExtent (layer) }; }
	vkc::Target FaceDepth (int layer) const { const vkc::Image &i = depth[layer == LAYERS]; return { i.image, i.view, ctx->depthFormat, FaceExtent (layer) }; }
	void StoreFace (int layer);
	/// counts up when the images are made anew (the pictures in them gone)
	uint32_t Generation (bool sharp) const { return generation[sharp]; }

	/// The bent sky over the scene, its motion into velocity (ends the scene's scope)
	void Draw (const vkc::Target &velocity);

private:
	bool CreateImages ();
	bool CreatePictures (int k);
	void FreePictures (int k);
	void FreeImages ();
	void Clear (const vkc::Image &im, uint32_t mips, uint32_t layers);
	bool Room (VkDeviceSize bytes);
	void LogMemory () const;
	void CreatePipelines ();

	vkc::Context *ctx = nullptr;
	GalaxySky *sky = nullptr;
	StarBins bins;
	uint32_t faceSize = 1024, faceMips[2] = { 6, 6 }, generation[2] = {};
	vkc::Image table[2], face[2], depth[2];
	VkExtent2D sharpSize{};
	vkc::Image faces[2];    // kept, with mip levels: the layers, the one as large as the scene
	vkc::Buffer frameBuf[2], sprites, drawArgs;
	VkSampler nearest = VK_NULL_HANDLE, aniso = VK_NULL_HANDLE;
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkDescriptorSet set[2] = {};
	VkPipelineLayout compLayout = VK_NULL_HANDLE, drawLayout = VK_NULL_HANDLE;
	VkPipeline tablePipe = VK_NULL_HANDLE, starsPipe = VK_NULL_HANDLE, lensPipe = VK_NULL_HANDLE, starPipe = VK_NULL_HANDLE;
	int cur = 0;            // the frame's set and table (the other: the last frame's)
	int resting = 0, dull = 0; // frames without a field, without the sharp picture
	int wait = 0, waitSharp = 0; // ... until memory is asked for again
	VkDeviceSize taken = 0, most = 0; // (tests: no more than this)
	bool starsOn = false, rebind[2] = {}; // (a set to be given the sharp picture, or its absence)
};

#endif // !__WARPFIELD_H
