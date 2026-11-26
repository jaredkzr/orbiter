// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Debris: pieces broken off vessels (Structure.h). Rigid bodies of their
// own, not vessels: they fall under gravity and atmospheric drag, collide
// with the ground (the vertices of their hulls), with vessels, base
// structures and each other, and come to rest on the ground. They are kept
// in their own list of the planetary system (not among the vessels).
//
// A piece keeps the triangles it was made of (frame: its centre of
// gravity, axes those of the vessel when it broke off), for the graphics
// client, and a convex hull for each structural part in it.
// =======================================================================

#ifndef __DEBRIS_H
#define __DEBRIS_H

#include "Vesselbase.h"
#include "TimeData.h"
#include <string>
#include <future>
#include <memory>
#include <vector>

class Mesh;
extern TimeData td;

class Debris: public VesselBase {
	friend class Replay; // (its states shown in the instant replay)
public:
	/// make the water model on a thread of its own (pieces breaking off over
	/// a sea: a crash makes ten, 0.1-0.25 s each, needed in the same steps)
	void StartWaterModel ();
	/// The triangles of one group of a mesh of the vessel (debris frame)
	struct Group {
		const Mesh *mesh;          ///< the vessel's mesh it came from
		DWORD group;               ///< the group in that mesh
		std::vector<NTVERTEX> vtx; ///< three vertices for each triangle
		std::vector<DWORD> tris;   ///< the triangles' indices in the group (scenarios)
		Vector ofs;                ///< the mesh's offset in the debris frame
		std::vector<float> edge;   ///< for each triangle: at the fracture (1) or not (0)
		Matrix lin = Matrix (1,0,0, 0,1,0, 0,0,1); ///< [parts] the mesh's rotation times scale (p = lin p_mesh + ofs)
		bool xf = false;           ///< [parts] lin is not the identity
		int meshIdx = -1;          ///< [parts] the mesh's index in the vessel it came from (-1: not known)
	};
	/// [parts] A mesh vertex placed by its group's transform (position and
	/// normal; the offset added)
	static NTVERTEX Place (const NTVERTEX &v, const Group &g);
	/// [parts] The mesh corner for a placed triangle's corner j (a mirrored
	/// mesh's triangles are turned over, to face out)
	static int Corner (const Group &g, int j) { return (g.xf && Det (g.lin) < 0.0 && j) ? 3 - j : j; }
	static double Det (const Matrix &m) { return m.m11*(m.m22*m.m33 - m.m23*m.m32) - m.m12*(m.m21*m.m33 - m.m23*m.m31) + m.m13*(m.m21*m.m32 - m.m22*m.m31); }

	/// A piece of mass m, centre of gravity at cg in the vessel's frame,
	/// given the vessel's state s (global frame). groups: the triangles,
	/// still in the vessel's frame; parts: the vertices of each structural
	/// part in it (vessel frame), for its hulls.
	Debris (const std::string &name, const std::string &source, double m, const Vector &cg,
		const StateVectors &s, std::vector<Group> &&groups, const std::vector<std::vector<Vector>> &parts);
	~Debris ();

	int Type () const override { return OBJTP_DEBRIS; }
	/// (in a black hole's strong field: its spacetime, RelFlight.cpp)
	bool Relativistic () const override { return Swallowed () || InStrongField (); }
	const std::string &Source () const { return source; } ///< name of the vessel it broke off
	const std::vector<Group> &Groups () const { return groups; }
	const std::vector<collision::Hull> &Hulls () const { return hulls; }
	bool AtRest () const { return fstatus == FLIGHTSTATUS_LANDED; }
	bool Diverged () const { return diverged; } ///< its state went non-finite: to be removed
	double CreatedT () const { return created_t; } ///< [s] simulation time it broke off
	DWORD Serial () const { return serial; }        ///< (unique: handles may be reused)

	/// Propellant burning in it [kg] (released when its vessel broke up),
	/// burning for burnTime [s]
	void Ignite (double fuel, double burnTime);
	double Fuel () const { return fuel; }
	double BurnLeft () const;                        ///< [s] (0: not burning)
	double BurnTime () const { return burnTime; }    ///< [s] the whole burn, from Ignite
	/// Its temperature [K] when it broke off (hot parts, burned off)
	void SetTemp (double T) { temp0 = T, tempT = td.SimT1; }
	double Temp () const;                            ///< [K] cooling down
	/// Ground contacts of the last step: the fastest sliding [m/s] and the
	/// velocity change of the impact [m/s]
	double Scrape () const { return scrape; }
	double Impact () const { return impact; }
	bool Hidden () const { return hidden; }        ///< not shown (instant replay: not broken off yet)
	/// The parts of its vessel it is made of (bit i: part i, i < 64; 0: not known)
	uint64_t Parts () const { return parts; }
	/// Struck by another body (vessel or piece): closing speed [m/s], where
	/// (its frame, from its centre of gravity), when [s] (the latest blow
	/// of a step, the hardest)
	void SetHit (double v, const Vector &local);
	double Hit () const { return hit; }
	double HitT () const { return hitT; }
	const Vector &HitPos () const { return hitPos; } ///< (its frame, from its centre of gravity)
	void SetParts (uint64_t mask) { parts = mask; }
	void SetHidden (bool h) { hidden = h; }

	void Update (bool force = false) override;
	void PostUpdate () override;
	void UpdateBodyForces ();
	// atmospheric drag, from the state at the start of the step

	/// Adds a velocity change (e.g. the push of the joint that broke)
	void AddVelocity (const Vector &dv);

	/// Writes the piece to a scenario (BEGIN_DEBRIS section): its state,
	/// the triangles of the meshes it was made of (by the meshes' names) and
	/// its hulls. Pieces of meshes without a name (made by a module) are
	/// not written.
	void Write (std::ostream &os) const;
	/// Reads a piece from a scenario (after its PIECE line, up to END);
	/// null if it cannot be made
	static Debris *Read (std::istream &is, const std::string &name);

protected:
	void GetIntermediateMoments (Vector &acc, Vector &tau, const StateVectors &state, double tfrac, double dt) override;
	void InitLanded (Planet *planet, double lng, double lat, double dir, const Matrix *hrot = 0, double cgelev = 0.0, bool asComponent = false) override;
	bool CheckSurfaceContact () const override { return touching; }
	bool ThrustEngaged () const override { return false; }
	void CollectHulls (const StateVectors &s, std::vector<collision::HullRef> &hl) const override;
	double CollisionRadius () const override { return hullBound; }
	void CollectGroundContacts (const StateVectors &s, const StateVectors &sb, int body, double h,
		std::vector<contact::Point> &pts) const override;
	void WakeFromContact () override { wake = true; }
	void ContactsResolved (const std::vector<contact::Point> &pts, int index, double h, const std::vector<contact::Body> *pre = nullptr) override;
	void ContactStateChanged () override;
	const hydro::Model *WaterModel () const override;
	TOUCHDOWN_VTX *HullvtxFirst () override { return nullptr; }
	TOUCHDOWN_VTX *HullvtxNext () override { return nullptr; }

private:
	void SetRestState ();      // the state of a piece at rest on the turning ground
	std::string source;
	std::vector<Group> groups;
	std::vector<collision::Hull> hulls;
	double hullBound = 0.0;    // bounding radius of the hulls
	double area = 0.0;         // [m^2] surface area of its triangles
	Vector Fdrag, Mdrag;       // aerodynamic force (global) and torque (body frame) of the step
	/// its surface in panels for the aerodynamic forces (a part of its
	/// triangles each: centre, normal, area; its frame)
	struct Panel { Vector c, n; double a; };
	std::vector<Panel> panels;
	void MakePanels ();
	mutable bool touching = false;
	bool wake = false;
	double restTime = 0.0;     // [s] how long it has been still on the ground
	bool diverged = false;     // (its state went non-finite)
	double proxyCheckT = 0.0;  // next check for the proxy bodies
	double created_t = 0.0;    // [s] simulation time it broke off
	DWORD serial;
	double fuel = 0.0, burnEnd = 0.0, burnTime = 0.0;
	double temp0 = 0.0, tempT = 0.0;
	double scrape = 0.0, impact = 0.0;
	bool hidden = false;
	uint64_t parts = 0;
	mutable std::shared_ptr<hydro::Model> water_model; // (flooded: its structure's volume)
	mutable std::future<std::shared_ptr<hydro::Model>> water_job; // (StartWaterModel's)
	double hit = 0.0, hitT = -1e10;
	Vector hitPos;
};

#endif // !__DEBRIS_H
