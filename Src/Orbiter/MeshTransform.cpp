// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [parts] Mesh instance transforms: a vessel's mesh placed by an offset, a
// rotation and a uniform scale (and mirrored, for the mirror image of a
// part). A point of the mesh is p_vessel = L p_mesh + ofs, L = rot * scale.
//
// This is a real transform, not baked copies of the meshes: the mesh stays
// shared (one template and one set of cached hulls for every instance), a
// scenario's debris lines name the mesh file, and animations stay in the
// mesh's own frame. Everything that places a mesh applies L as well as the
// offset: the graphics client (VESSEL::GetMeshTransform), the collision
// hulls (made in the mesh's frame, then placed: Vessel::Hulls), the
// structure's triangles and the debris pieces (Vessel::ExternalGroups), the
// water model's posed hulls (Vessel::WaterPose) and the virtual cockpit.
// =======================================================================

#include "Vessel.h"
#include "VesselAPI.h"
#include "Util.h"
#include <cmath>

namespace {
	const Matrix IDENTITY (1,0,0, 0,1,0, 0,0,1);

	double Det (const Matrix &m)
	{
		return m.m11*(m.m22*m.m33 - m.m23*m.m32) - m.m12*(m.m21*m.m33 - m.m23*m.m31) + m.m13*(m.m21*m.m32 - m.m22*m.m31);
	}
	// (L = s R with R orthonormal: L^-1 = L^T / s^2)
	Matrix Inverse (const Matrix &L)
	{
		double s2 = std::pow (std::fabs (Det (L)), 2.0 / 3.0);
		Matrix T (L.m11, L.m21, L.m31, L.m12, L.m22, L.m32, L.m13, L.m23, L.m33);
		if (s2 > 0.0) for (int i = 0; i < 9; i++) T.data[i] /= s2;
		return T;
	}
}

bool Vessel::SetMeshTransform (UINT idx, const Vector &ofs, const Matrix &rot, double scale)
{
	if (idx >= nmesh || !meshlist[idx] || !(scale > 0.0) || !std::isfinite (scale)) return false;
	// (rot must be a rotation, or a rotation and a mirror: orthonormal)
	Matrix RtR (rot.m11*rot.m11 + rot.m21*rot.m21 + rot.m31*rot.m31, 0, 0,
		0, rot.m12*rot.m12 + rot.m22*rot.m22 + rot.m32*rot.m32, 0,
		0, 0, rot.m13*rot.m13 + rot.m23*rot.m23 + rot.m33*rot.m33);
	double d = Det (rot);
	if (std::fabs (std::fabs (d) - 1.0) > 1e-3 || std::fabs (RtR.m11 - 1.0) > 1e-3 || std::fabs (RtR.m22 - 1.0) > 1e-3 || std::fabs (RtR.m33 - 1.0) > 1e-3)
		return false;
	MeshList *ml = meshlist[idx];
	ml->meshofs = _V(ofs.x, ofs.y, ofs.z);
	for (int i = 0; i < 9; i++) ml->meshlin.data[i] = rot.data[i] * scale;
	ml->meshxf = false;
	for (int i = 0; i < 9; i++) if (std::fabs (ml->meshlin.data[i] - IDENTITY.data[i]) > 1e-12) ml->meshxf = true;
	if (!ml->meshxf) ml->meshlin = IDENTITY;
	BroadcastVisMsg (EVENT_VESSEL_MESHOFS, idx); // (the client reads the offset and the transform again)
	return true;
}

Matrix Vessel::GetMeshLinear (UINT idx) const
{
	return (idx < nmesh && meshlist[idx]) ? meshlist[idx]->meshlin : IDENTITY;
}

bool Vessel::MeshTransformed (UINT idx) const
{
	return idx < nmesh && meshlist[idx] && meshlist[idx]->meshxf;
}

Vector Vessel::MeshToVessel (UINT idx, const Vector &p) const
{
	if (idx >= nmesh || !meshlist[idx]) return p;
	const MeshList *ml = meshlist[idx];
	return (ml->meshxf ? mul (ml->meshlin, p) : p) + MakeVector (ml->meshofs);
}

Vector Vessel::VesselToMesh (UINT idx, const Vector &p) const
{
	if (idx >= nmesh || !meshlist[idx]) return p;
	const MeshList *ml = meshlist[idx];
	Vector q (p - MakeVector (ml->meshofs));
	return ml->meshxf ? mul (Inverse (ml->meshlin), q) : q;
}

Vector Vessel::VesselDirToMesh (UINT idx, const Vector &d) const
{
	if (idx >= nmesh || !meshlist[idx] || !meshlist[idx]->meshxf) return d;
	return mul (Inverse (meshlist[idx]->meshlin), d);
}

bool Vessel::SetMeshCollision (UINT idx, int mode, const std::vector<std::vector<Vector>> *pts)
{
	if (idx >= nmesh || !meshlist[idx] || mode < 0 || mode > 2) return false;
	meshlist[idx]->collide = mode;
	meshlist[idx]->hullPts.clear();
	if (mode == 2 && pts) meshlist[idx]->hullPts = *pts;
	hulls_valid = false; // (made again)
	return true;
}

void Vessel::SetExplicitStructure (const structure::Explicit *ex)
{
	if (ex) structure_explicit.reset (new structure::Explicit (*ex));
	else structure_explicit.reset ();
	structure_gen = (unsigned)-1; // (made again)
}

// =======================================================================
// SDK

bool VESSEL::SetMeshTransform (UINT idx, const VECTOR3 &ofs, const MATRIX3 &rot, double scale) const
{
	Matrix R (rot.m11, rot.m12, rot.m13, rot.m21, rot.m22, rot.m23, rot.m31, rot.m32, rot.m33);
	return vessel->SetMeshTransform (idx, MakeVector (ofs), R, scale);
}

bool VESSEL::GetMeshTransform (UINT idx, VECTOR3 &ofs, MATRIX3 &lin) const
{
	if (idx >= vessel->nmesh || !vessel->meshlist[idx]) return false;
	ofs = vessel->meshlist[idx]->meshofs;
	const double *L = vessel->meshlist[idx]->meshlin.data;
	lin = _M(L[0], L[1], L[2], L[3], L[4], L[5], L[6], L[7], L[8]);
	return true;
}
