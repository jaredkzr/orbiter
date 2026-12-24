// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The outside cameras of vessels (oapiRenderView): the target the scene is
// drawn into from the camera's place (Scene::RenderView), its exposure, and
// the finished picture on the vessel's surface
// =======================================================================

#ifndef __VIEWCAMERA_H
#define __VIEWCAMERA_H

#include "VkContext.h"

class ViewCamera {
public:
	bool Init (vkc::Context *ctx);
	void Shutdown ();

	/// the target and depth buffer of a w x h picture (made anew if the size changed)
	void Size (uint32_t w, uint32_t h);
	vkc::Target Color () const { return { color.image, color.view, ctx->sceneFormat, size }; }
	vkc::Target Depth () const { return { depth.image, depth.view, ctx->depthFormat, size }; }
	/// Meter the picture drawn and put it on a surface. dt: time since the
	/// last one [s]; < 0: another camera (its exposure adapts at once)
	void Develop (const vkc::Target &surf, float dt, bool cabin = false);   // cabin: a camera in the cabin, exposed for what is bright: the view through a window

private:
	vkc::Context *ctx = nullptr;
	vkc::Image color, depth;
	VkExtent2D size = { 0, 0 };
	vkc::Buffer state;                                  // the exposure
	VkSampler sampler = VK_NULL_HANDLE;
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;             // of the present size's set
	VkDescriptorSet set = VK_NULL_HANDLE;
	VkPipelineLayout layout = VK_NULL_HANDLE;
	VkPipeline meterPipe = VK_NULL_HANDLE, drawPipe = VK_NULL_HANDLE;
	void Free ();
};

#endif // !__VIEWCAMERA_H
