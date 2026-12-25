// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// What a vessel's break-up needs to know of its skin, found ahead of it on
// threads as the vessel comes into view: which parts each triangle lies in
// (by the torn surface, fracture::Field, at the points a cut would look
// at: a triangle all in one part is never cut), and a grid of the
// triangles for the rays that find how deep a wall may reach. At a break,
// only the few triangles across the tear are left to cut.
// =======================================================================

#ifndef __TORNMAP_H
#define __TORNMAP_H

#include "Fracture.h"
#include "OrbiterAPI.h"
#include "VkMath.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

class TornMap {
public:
	static constexpr uint64_t ACROSS = ~0ull; ///< (parts of a triangle: not known, to be cut to see)

	struct Mesh {
		MESHHANDLE hm = nullptr;      ///< its template (null: not used)
		Mat4 xf = Mat4::Identity ();  ///< its frame -> the vessel's
		bool mirrored = false;        ///< (its triangles are not cut)
	};
	/// The skin of hVessel (main thread); the work goes on on threads
	TornMap (OBJHANDLE hVessel, std::vector<Mesh> &&meshes, double size, uint32_t seed);
	~TornMap ();
	/// Whether it still describes a vessel's meshes
	DWORD Version () const { return version; }
	/// Until its threads are done
	void Wait () const;

	/// The parts each triangle of a group lies in (bit i: part i), null if
	/// the group's triangles are not cut
	const std::vector<uint64_t> *Parts (size_t mesh, uint32_t grp) const;
	/// What is known of a triangle across the parts (fracture::Cut), null if nothing
	const fracture::Memo *Memo (size_t mesh, uint32_t grp, uint32_t tri) const;
	const fracture::Field &Field () const { return field; }

	/// Distance along a ray (|d| = 1, vessel frame, the meshes unposed) to
	/// the nearest triangle beyond eps, maxDist if none. only: by the
	/// triangle's number, 0 for those not looked at (null: all are)
	double RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double eps, const std::vector<uint8_t> *only = nullptr) const;

	/// The triangles that may share an edge with one of another kind: kind
	/// (by the triangle's number: First + its index) has bit 0 for those
	/// kept, bit 1 for those lost. near: set for them
	void NearCut (const std::vector<uint8_t> &kind, std::vector<uint8_t> &near, unsigned threads = 1) const;
	uint32_t GroupCount (size_t mesh) const { return mesh < recs.size () ? (uint32_t)recs[mesh].grp.size () : 0; }
	uint32_t GroupTriangles (size_t mesh, uint32_t grp) const { return recs[mesh].grp[grp].ntri; }
	size_t First (size_t mesh, uint32_t grp) const { return recs[mesh].grp[grp].first; }
	size_t TriangleCount () const { return ntri; }

private:
	struct Grp { size_t first = 0; uint32_t ntri = 0; bool cut = false; std::vector<uint64_t> parts; std::unordered_map<uint32_t, fracture::Memo> memo; };
	struct Rec { Mesh m; std::vector<Grp> grp; };
	void Run ();
	void MakeGrid ();
	DWORD version;
	fracture::Field field;
	double cell;                   // [m] of the grid
	std::vector<Rec> recs;
	size_t ntri = 0;
	std::vector<float> pos;        // nine for each triangle
	float lo[3] = { 0, 0, 0 };
	int n[3] = { 0, 0, 0 };
	std::vector<uint32_t> start, items; // the triangles in each cell
	mutable std::thread worker;
	std::atomic<bool> stop{ false };
	mutable std::once_flag joined;
};

#endif // !__TORNMAP_H
