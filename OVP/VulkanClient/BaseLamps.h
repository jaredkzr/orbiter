// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The lamps of a base: what holds each of its lights. The lights are given
// as points (the base's file, Config/VK/Bases, the kit's buildings); most
// had nothing at them, and glowed in the air. Each is looked up among the
// surfaces about it:
// - at a lamp of the kit's meshes: left as it is
// - at any other: a small lamp on it
// - within an arm's reach of one: a lamp on a bracket
// - else a lamp on a stake, a pole or a mast from the surface below it
// The models are one mesh of the base (a part per colour of their glasses).
//
// ORBITER_VK_BASE_LAMPS=0: none, the lights as they were (A/B).
// ORBITER_VK_LAMP_LOG=<file>: every light with what was found about it
// (Utils/BaseKit/lampcheck.py)
// =======================================================================

#ifndef __BASELAMPS_H
#define __BASELAMPS_H

#include "VkMesh.h"
#include <functional>
#include <string>
#include <vector>

namespace vklamps {

	/// where a light comes from
	enum Kind { RUNWAY, BEACON, PAD, LIGHT, FLOOD, BUILDING, BLDFLOOD, TRAIN, NKIND };

	struct Lamp {
		VECTOR3 pos;             // base frame [m]
		VECTOR3 dir{ 0, 0, 0 };  // its beam (a floodlight's)
		float col[3] = { 1, 1, 1 };
		bool flood = false;
		Kind kind = LIGHT;
		// what is about it (Survey)
		double ground = 0.0;     // the ground's height there
		double top = 0.0;        // the highest surface below it (the ground, a roof)
		bool onMesh = false;     // ... is a mesh's
		double near = 1e30;      // the nearest mesh surface within REACH, and the point there
		VECTOR3 at{ 0, 0, 0 };
		bool inside = false;     // within a closed mesh
		bool lit = false;        // a lamp of the mesh's own is there (a surface that glows)
		bool drop = false;       // buried, no way out: no light
		double pull = 0.0;       // [m] its glow this far before it (out of its glass)
		const char *held = "none"; // (Build: the model given)
	};
	constexpr double REACH = 1.7;  // [m] a bracket's
	constexpr double HELD = 0.3;   // [m] a lamp this near a surface is at it

	bool Enabled ();

	/// A mesh of the base and where it stands in the base frame (null: there)
	struct Solid { const VkMesh *mesh; const Mat4 *model; };

	/// The surfaces about the lamps; low lamps (RUNWAY, BEACON, PAD) set on the surface under
	/// them, those a little within a mesh brought out of it
	void Survey (std::vector<Lamp> &lamps, const std::vector<Solid> &solids, const std::function<double (double, double)> &groundY);

	/// Where a part of the models is seen from: within r of c, base frame [m] (r 0: from everywhere)
	struct Extent { VECTOR3 c{ 0, 0, 0 }; double r = 0.0; bool field = false; /* lamps of runways, taxiways and pads */ };

	/// The models holding the lamps (empty: none needed). The small ones (insets, stakes, lamps on
	/// walls) are apart, by squares of the ground, to be drawn near them only: seen (one for each part)
	std::vector<VkMesh::Part> Build (std::vector<Lamp> &lamps, std::vector<Extent> &seen);

	/// (ORBITER_VK_LAMP_LOG)
	void Log (const std::string &base, const std::vector<Lamp> &lamps);
}

#endif // !__BASELAMPS_H
