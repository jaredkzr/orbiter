// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Fracture walls: where a part broke off a vessel, its skin ends in an
// open edge. A thin wall is put along each such edge, reaching inward
// from it, so that the cut looks like torn structure of some depth
// instead of a paper-thin shell (on the vessel and on the piece). The
// inside of the skin is drawn too (dark), seen through the gap.
//
// The triangles at the fracture can be cut along a torn surface between
// the parts (Field), the same for the vessel and for the pieces broken off
// it: the break does not follow the edges of the mesh's triangles, which
// are long on low-poly meshes (ORBITER_VK_FRACTURE=walls: it does).
// =======================================================================

#ifndef __FRACTURE_H
#define __FRACTURE_H

#include "OrbiterAPI.h"
#include "VkMesh.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace fracture {

	/// Whether the triangles are cut along the torn surface (Field):
	/// ORBITER_VK_FRACTURE=cut (default) or walls (the walls along the edges
	/// of the mesh's triangles only)
	bool CutTriangles ();

	/// The time taken by the steps of a job, to the log (ORBITER_VK_FRACTURE_LOG=1)
	class Timing {
	public:
		explicit Timing (const char *what);
		~Timing ();
		void Mark (const char *step);
	private:
		std::string line;
		double t0 = 0.0, last = 0.0;
		long faults = 0;
		double sys = 0.0;
	};

	/// The torn surface between the parts of a vessel: the part at a point
	/// (VESSEL::GetPartAt) is that at the point displaced by noise. The same
	/// for the vessel and the pieces broken off it (seed: from its name).
	/// Made on the main thread, from the vessel's structure as it is then;
	/// read on any.
	class Field {
	public:
		Field (OBJHANDLE hVessel, double size, uint32_t seed);
		~Field ();
		Field (const Field &) = delete;
		Field &operator= (const Field &) = delete;
		int PartAt (const VECTOR3 &p) const;      ///< (vessel frame)
		double Resolution () const { return h; }  ///< [m] the cuts follow the surface to about this
	private:
		PARTMAPHANDLE map;
		uint32_t seed;
		double cell, h;
	};

	/// Cuts a triangle (v: its corners; ofs is added to them for side) where
	/// side changes, finer than h [m]: the pieces where side is true are
	/// added to keep, the others to lose (three vertices each, the
	/// triangle's winding). Returns 0 if all of it is on the side (none
	/// added), 1 if none of it (none added), 2 if it was cut.
	int Cut (const NTVERTEX *v, const VECTOR3 &ofs, const std::function<bool (const VECTOR3 &)> &side, double h,
		std::vector<NTVERTEX> &keep, std::vector<NTVERTEX> &lose);

	/// What Cut asks about a triangle, looked up once for every cut of it:
	/// the part at each corner of its grid, and where along each edge of the
	/// grid between two parts it changes (< 0: a third lies between them)
	struct Memo {
		std::vector<int16_t> part;
		std::vector<std::pair<uint32_t, float>> cross; ///< (by the corners' numbers, ascending)
	};
	void Remember (const NTVERTEX *v, const std::function<int (const VECTOR3 &)> &partAt, double h, Memo &memo);
	/// Cut with what was looked up (its side: sideOf the part there); the
	/// same pieces to the bit
	int Cut (const NTVERTEX *v, const Memo &memo, const std::function<bool (int)> &sideOf, const std::function<int (const VECTOR3 &)> &partAt, double h,
		std::vector<NTVERTEX> &keep, std::vector<NTVERTEX> &lose);

	/// Work for later (walls, a piece's skin), on a few threads kept for it,
	/// beside the frames: in order of asking, those first before all others
	void Later (std::function<void ()> job, bool first = false);

	/// fn (i) for all of 0..n-1 on a few threads, done on return
	void Share (size_t n, const std::function<void (size_t)> &fn, unsigned threads = 4);

	/// The points at which Cut asks for the side of a triangle: where one
	/// side has them all, it is not cut
	void Samples (const NTVERTEX *v, double h, const std::function<void (const VECTOR3 &)> &at);

	/// Groups whose triangles are cut along the torn surface: drawn, opaque
	/// (the same on the vessel and on the pieces: from the mesh template)
	bool Cuttable (MESHHANDLE hm, DWORD g);

	/// The distance t along a ray (o, d) to a triangle, into best if it is
	/// nearer than that and beyond eps
	void RayTriangle (const VECTOR3 *p, const VECTOR3 &o, const VECTOR3 &d, double eps, double &best);

	/// A triangle of the skin
	struct Tri {
		VECTOR3 p[3];     ///< corners (a common frame for all triangles)
		VECTOR3 n;        ///< outward normal (unit)
		uint32_t src = 0; ///< where it came from (walls are returned by it)
		bool kept = true; ///< still there (false: broken off)
		bool open = false;///< at the fracture: its unshared edges are cut
	};

	/// The walls along the cut edges: edges of kept triangles shared with a
	/// triangle that broke off, or not shared at all on a triangle marked
	/// open. Corners shared within weld [m] are one; an edge with corners of
	/// other triangles on it (cut finer there) is in pieces between them. depth [m]: the walls'
	/// mean depth (varied along the cut, seeded by seed). out[src]: three
	/// vertices per triangle (both sides), in the triangles' frame. ray: the
	/// distance along a ray (origin, direction, at most) to the skin, if tris
	/// are not all of it (else it is found among them).
	typedef std::function<double (const VECTOR3 &, const VECTOR3 &, double)> RayFn;
	void Walls (const std::vector<Tri> &tris, double depth, double weld, uint32_t seed,
		std::vector<std::vector<NTVERTEX>> &out, const RayFn &ray = nullptr);

	/// The walls' depth [m] for a vessel of size (radius) [m]
	double WallDepth (double vesselSize);
	/// ... and how far [m] from the cut the skin facing it is looked for
	double WallReach (double vesselSize);

	/// A material for the walls (charred, dark and rough), or for the inside
	/// of the skin
	VkMesh::Part WallPart (bool interior = false);

	/// The inside of a triangle of the skin (seen through the gap where a
	/// part broke off): its back, facing inward, ofs [m] inside it
	void AddInside (const NTVERTEX &a, const NTVERTEX &b, const NTVERTEX &c, double ofs, std::vector<NTVERTEX> &out);
	/// ... one of its vertices, for triangles that share them (in the order a, c, b)
	NTVERTEX InsideVertex (const NTVERTEX &v, double ofs);

	/// Triangles as mesh parts (16-bit indices: split as needed): walls,
	/// the inside of the skin, or with the texture and material of proto
	void AddParts (const std::vector<NTVERTEX> &vtx, std::vector<VkMesh::Part> &parts, bool interior = false);
	void AddParts (const std::vector<NTVERTEX> &vtx, std::vector<VkMesh::Part> &parts, const VkMesh::Part &proto);

} // namespace fracture

#endif // !__FRACTURE_H
