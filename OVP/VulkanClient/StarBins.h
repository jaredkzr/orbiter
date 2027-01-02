// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The star field's selection binned by direction on the GPU
// (lens_stars.comp, lensstars.glsl), for a sky that is bent: near a black
// hole (BlackHoleLens), about a warp field (WarpFieldRenderer).
// =======================================================================

#ifndef __STARBINS_H
#define __STARBINS_H

#include "VkContext.h"

class GalaxySky;
class StarField;

class StarBins {
public:
	static constexpr uint32_t CAP = 1u << 20;              ///< stars binned at most
	static constexpr uint32_t NCELL = 6 * 128 * 128;       ///< (lensstars.glsl's LENS_NCELL)

	bool Init (vkc::Context *ctx, GalaxySky *sky, StarField *stars);
	void Shutdown ();
	bool Ready () const { return pipe != VK_NULL_HANDLE; }
	/// the buffers (33 MB), made with this or at the first use; false: there is no memory for them. Given back
	bool Ensure ();
	VkDeviceSize Bytes () const { return Made () ? buf[0].size + buf[1].size + buf[2].size + buf[3].size : 0; }
	bool Made () const { return buf[3].buffer != VK_NULL_HANDLE; }
	void Free ();
	/// Bin the stars (outside rendering scopes): only when there are others, or they have moved
	/// false: no bins
	bool Bin (VkCommandBuffer cmd);
	/// (tests) Binned three times over: each time as many stars, each in its cell's range once. Logs it
	bool Check ();
	VkBuffer Offsets () const { return buf[1].buffer; }    ///< the cells' (NCELL + 1)
	VkBuffer Records () const { return buf[3].buffer; }

private:
	vkc::Context *ctx = nullptr;
	GalaxySky *sky = nullptr;
	StarField *starField = nullptr;
	struct { double pos[3] = {}, years = 0.0; float limit = 0.0f; uint32_t serial = 0; bool there = false; } done; // what is in the bins
	vkc::Buffer buf[4];                                    // counts, offsets, scratch, records
	VkDescriptorSetLayout layout = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkDescriptorSet set = VK_NULL_HANDLE;
	VkPipelineLayout pl = VK_NULL_HANDLE;
	VkPipeline pipe = VK_NULL_HANDLE;
};

#endif // !__STARBINS_H
