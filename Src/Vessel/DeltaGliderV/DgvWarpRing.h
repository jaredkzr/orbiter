// The warp drive's payload as it is seen: its mast, the ring's links and leaves and the two booms moved by one number, how
// far the ring is unfolded, and its light. In the bay the ship says how far and how bright (dgv:warp:way, dgv:warp:field,
// dgv:warp:energy: DgvWarpDrive); torn loose, the ring stays as it was, dark.
#pragma once
#include "Orbitersdk.h"
#include <memory>
#include <vector>

class DgvWarpRing {
public:
	DgvWarpRing (VESSEL4 &v, UINT mesh, double mass, double size);
	void Step (double simdt, OBJHANDLE ship);                // ship: the one it is aboard, or none
	void Visual (VISHANDLE vis) { visual = vis, shown = -1; }
	void Break () { broken = true; }                         // a part of it has broken off
	bool Broken () const { return broken; }
	bool ParseLine (const char *line);
	void Save (FILEHANDLE scn) const;

private:
	void Pose ();
	void Glow (double simdt, double field, double energy);
	MGROUP_TRANSFORM *Keep (MGROUP_TRANSFORM *t) { parts.emplace_back (t); return t; }
	VESSEL4 &v;
	UINT mesh;
	double mass, size;
	double way = 0, posed = -1;                              // 0 folded .. 1 the ring closed; as last drawn
	bool broken = false;
	double light = 0, phase = 0, shown = -1;                 // the field's as seen: it never jumps; its swell; as last put on the mesh
	double sun = -1;                                         // the sunlight its field is seen in, followed slowly; -1: no field
	VECTOR3 body = {0, 0, 0};                                // its moments of inertia, folded
	VISHANDLE visual = nullptr;
	UINT mast[4], turn, joint[12], leaf[13], rise, tilt, reach;
	LightEmitter *lamp[6];
	std::vector<std::unique_ptr<MGROUP_TRANSFORM>> parts;
};
