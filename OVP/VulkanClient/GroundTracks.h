// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Tracks of wheels and imprints of landing gear on bare ground: segments
// recorded in the body frame where a vessel's touchdown points meet the
// terrain, shaded by the tile shader as grooves with raised edges
// (tile_main.glsl's TrackShading), and scorch marks of fires and crashes.
// Per frame, the segments near each drawn
// tile are written in view space into a storage buffer (frame set binding
// 8), in runs with a head each; the tile's push constants give the heads. Not saved with the
// scenario.
// =======================================================================

#ifndef __GROUNDTRACKS_H
#define __GROUNDTRACKS_H

#include "VkContext.h"
#include "OrbiterAPI.h"
#include <deque>
#include <map>
#include <tuple>
#include <vector>

class GroundTracks {
public:
	/// one segment as the shaders see it (view space), or the head of a run of
	/// them (a: centre and radius of what they shade; b: first entry, number)
	struct GpuSeg {
		float a[4];  // start; w: half width [m]
		float b[4];  // end; w: depth [m]
		float up[4]; // surface normal; w: 0 track, 1 imprint, 2 scorch mark, 3 blast halo, 4 skid mark (paved)
	};
	static constexpr uint32_t MAX_GPU = 16384; // entries per frame (heads and segments per tile, repeated)
	static constexpr size_t MAX_SEGS = 4096;   // recorded segments (the oldest go first)

	bool Init (vkc::Context *ctx);
	void Shutdown ();
	VkBuffer Buffer (uint32_t frame) const { return buf[frame].buffer; }
	static constexpr VkDeviceSize BUFFER_SIZE = MAX_GPU * sizeof(GpuSeg);

	/// Touchdown point idx of a vessel on the ground at gpos (global), on bare
	/// terrain with normal gnormal; halfWidth, depth of the track [m]
	void Contact (OBJHANDLE vessel, int idx, OBJHANDLE body, const VECTOR3 &gpos, const VECTOR3 &gnormal, double halfWidth, double depth);
	/// ... sliding on paved ground: a dark mark, no groove; dark: 0..1
	void Skid (OBJHANDLE vessel, int idx, OBJHANDLE body, const VECTOR3 &gpos, const VECTOR3 &gnormal, double halfWidth, double dark);
	/// ... not on the ground (or on a base)
	void NoContact (OBJHANDLE vessel, int idx);
	/// A scorch mark (a fireball on the ground, a crash): radius, depth of
	/// the crater [m]
	void Scorch (OBJHANDLE body, const VECTOR3 &gpos, const VECTOR3 &gnormal, double radius, double depth);
	/// A blast zone on an airless body's regolith (a burst's gas swept it:
	/// lighter, smoother ground, the Apollo landers' halos): radius [m]
	void BlastHalo (OBJHANDLE body, const VECTOR3 &gpos, const VECTOR3 &gnormal, double radius);

	/// Start a frame (camera position and rotation, global frame)
	void BeginFrame (uint32_t frame, const VECTOR3 &camPos, const MATRIX3 &camRot);
	/// The marks on paved ground near the camera (skids, scorch marks), for the
	/// runways', pads' and roads' meshes (mesh.frag PavedMarks): the buffer's
	/// first entry (b: the first head, their number), then their runs as a
	/// tile's. From BeginFrame
	void ForPaved ();
	/// The segments on a tile of body (position ppos, rotation prot): the
	/// tile's centre direction (planet frame, unit) and angular radius
	/// [rad]; out: first head and number of heads (as floats, for the push constants)
	void ForTile (OBJHANDLE body, const VECTOR3 &ppos, const MATRIX3 &prot, const VECTOR3 &centreDir, double angRadius, float out[2]);

	size_t Segments () const { return segs.size (); }

private:
	struct Seg { OBJHANDLE body; VECTOR3 a, b, n; double hw, depth; int kind; }; // (kind: as GpuSeg::up.w)
	struct Point { OBJHANDLE body = nullptr; VECTOR3 last{}; bool contact = false; };
	vkc::Context *ctx = nullptr;
	std::deque<Seg> segs;
	std::map<std::pair<OBJHANDLE, int>, Point> points;
	vkc::Buffer buf[vkc::FRAMES_IN_FLIGHT];
	uint32_t frame = 0, used = 0;
	VECTOR3 camPos{};
	MATRIX3 camRot{};
	// segments of the body near the camera this frame: index into segs,
	// the ends' directions from the centre, the angle their width adds (and
	// its cosine and sine); in runs of GROUP (recorded in order: a run
	// lies along a track), with caps over each run and over all, so that a
	// tile tests only the runs that reach it (a takeoff roll records 4096
	// segments, the thousands of tiles each tested all: 40% of the frame)
	struct Cand { uint32_t i; VECTOR3 ua, ub; double e, ce, se; };
	struct Cap { VECTOR3 c; double r, ce, se; uint32_t begin, end; }; // (centre, angular radius, its cosine and sine)
	static constexpr uint32_t GROUP = 32;
	OBJHANDLE candBody = nullptr;
	std::vector<Cand> cand;
	std::vector<Cap> groups;
	Cap all{};
	// the heads of the tiles this frame (first, count), by centre and radius
	std::map<std::tuple<double, double, double, double>, std::pair<uint32_t, uint32_t>> tiles;
	void Add (const Seg &s);
};

#endif // !__GROUNDTRACKS_H
