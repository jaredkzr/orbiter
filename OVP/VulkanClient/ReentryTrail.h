// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The trail of a ship's reentry: the glowing air left behind it, hundreds of
// kilometres of it, cooling from white-orange through red to a dull rose
// over a minute or two (longest at 75-90 km: lower down denser air quenches
// it). Seen from afar at night, the gas that rushes past the ship is seen to
// change slowly: it stays where it was laid, at rest in the turning
// planet's air, drifts and bends with the winds, widens, its core breaks up
// into billows and knots, and it thins out.
//
// A ribbon facing the camera, of points a kilometre or so apart along the
// path (kept in the planet's frame); all that is seen in it is made in
// reentry_trail.frag from where along the path and how old it is, at every
// scale that can be seen from where the camera is. Laid for every ship in
// the air, drawn or not (from the ground its trail crosses the sky before
// the ship itself is in range). Pieces of debris keep their short trails
// (PlasmaTrail.h).
// =======================================================================

#ifndef __REENTRYTRAIL_H
#define __REENTRYTRAIL_H

#include "VkContext.h"
#include "OrbiterAPI.h"
#include "Plumes.h"
#include <deque>
#include <unordered_map>

class ReentryTrails {
public:
	bool Init (vkc::Context *ctx, VkDescriptorSetLayout frameLayout, VkImageView detailNoise);
	void Shutdown ();
	/// the points of the ships' trails where they are now (once a frame)
	void Lay (PlumeConfig &cfg);
	/// camPos, camRot: the camera (global); mask: drawn with the
	/// reactive mask, over the clouds (without: under them - see Under)
	void Draw (VkDescriptorSet frameSet, const VECTOR3 &camPos, const MATRIX3 &camRot, bool mask, OBJHANDLE own = nullptr);
	/// the camera's below the clouds: they are in front of the trails
	static bool Under (const VECTOR3 &camPos);
	uint32_t Count () const { return count; }   ///< points drawn the last frame
	double Length () const { return shown; }    ///< [m] the longest trail
	bool enabled = true;

private:
	struct Point {
		VECTOR3 pos, wind;   // where it was laid, the wind there [m/s] (the planet's frame)
		VECTOR3 bend[2];     // where the wind's eddies take it (units of their speed; long ones, short ones)
		double t0, s;        // when; how far along the trail [m]
		float width, life, bright, power; // [m] its radius; [s] its afterglow's and its bright part's life; its strength
		bool brk;            // not joined to the point before
	};
	struct Trail {
		OBJHANDLE body = nullptr;
		std::deque<Point> pts; // (the last: the ship's, moved with it)
		double lastLay = -1e30, start = 0.0, size = 0.0;
	};
	std::unordered_map<OBJHANDLE, Trail> trails;

	vkc::Context *ctx = nullptr;
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkDescriptorSet set = VK_NULL_HANDLE;
	VkSampler sampler = VK_NULL_HANDLE;
	VkPipelineLayout layout = VK_NULL_HANDLE;
	VkPipeline pipe[2] = {}; // with the reactive mask, without
	VECTOR3 camLast = { 0, 0, 0 }; // (the planet's frame)
	float camStep = 0.0f;          // [m] the camera's way through the air from picture to picture
	uint32_t count = 0;
	double shown = 0.0;
};

#endif // !__REENTRYTRAIL_H
