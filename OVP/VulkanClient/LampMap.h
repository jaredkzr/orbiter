// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The light of a base's many lamps on the ground about it. The scene has
// MAX_LIGHTS light sources a frame: enough for a base's floodlights, not
// for its street lamps and the masts over its aprons, and those lit
// nothing. Theirs is summed here once into a map of the base's plane
// (horizontal illuminance), which the ground and what stands on it read
// (lights.glsl LampLight).
//
// ORBITER_VK_LAMP_MAP=0: none (A/B)
// =======================================================================

#ifndef __LAMPMAP_H
#define __LAMPMAP_H

#include "OrbiterAPI.h"
#include <cstdint>
#include <functional>
#include <vector>

/// a base's lamp light on the ground (LampMap.h) and where it lies
struct LampMapRef {
	class VkTexture *tex = nullptr;
	OBJHANDLE hBase = nullptr;
	double x = 0.0, z = 0.0, size = 0.0; // its centre in the base frame, its side [m]
	float night = 0.0f;                  // how far the lamps are on
	VECTOR3 at[4] = {};                  // its lamps in groups: where (base frame),
	double flux[4] = {};                 // ... and what each gives [lm] (the largest first)
};

namespace vklamps {

	/// a lamp over the ground: base frame [m]
	struct GroundLamp {
		double x, z, h; // h: above the ground
		float lux[3];   // the horizontal illuminance below it
	};

	/// ground evenly lit from masts about it (an apron, a car park, a pad), or a strip of it
	struct GroundArea {
		double x, z, dir;        // its centre, the direction of its length [rad]: x = cos dir, z = sin dir
		double halfLen, halfWid; // [m]
		float lux[3];
		double edge;             // it fades out over this distance beyond its edges [m]
	};

	/// a floodlit wall: what it throws back lights the ground before it
	struct GroundWall {
		VECTOR3 p, n; // base frame
		double flux;  // [lm]
		double h;     // above the ground
	};

	struct GroundMap {
		uint32_t n = 0;          // texels a side (0: no light)
		double x = 0, z = 0;     // its centre
		double size = 0;         // [m]
		std::vector<uint16_t> px; // half floats: r g b [1/1024 of sunlight], a: the ground's height [m]
	};

	/// the light of all of them, in at most four groups 1.5 km about (the largest first)
	void Groups (const std::vector<GroundLamp> &lamps, const std::vector<GroundArea> &areas, const std::vector<GroundWall> &walls,
		VECTOR3 at[4], double flux[4]);

	bool MapEnabled ();
	void MakeGroundMap (const std::vector<GroundLamp> &lamps, const std::vector<GroundArea> &areas, const std::vector<GroundWall> &walls,
		const std::function<double (double, double)> &groundY, GroundMap &map);
}

#endif // !__LAMPMAP_H
