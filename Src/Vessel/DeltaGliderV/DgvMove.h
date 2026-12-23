// A part of a room that a hand opens: a drawer, a flap, a door (lists: DgvPayloadMesh.h, DgvLockerMesh.h), and
// DgvMoves, which runs a list of them as animations of a vessel's mesh.
#pragma once
#include "Orbitersdk.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace dgvmove {
struct Move {
	const char *id, *opens, *shuts;   // its name; the words for a click (none: it goes with the one it rides on)
	const UINT *grp; UINT ngrp;
	int turn;                         // 0: slides, 1: turns
	VECTOR3 at, axis;                 // of the mesh's frame, as modelled: shut
	double amount, time;              // [m or rad], [s]
	int on;                           // rides on this one (-1: none)
};
inline double Ease (double s) { return s * s * (3 - 2 * s); }

// Is there weight aboard: on the ground, in the air, over the engines; not in free fall. load [g]: the caller's, smoothed
inline bool Weight (VESSEL &v, double dt, double &load, bool was)
{
	VECTOR3 F, G;
	double g = 0;
	if (v.GetWeightVector (G)) g = -(((v.GetFlightStatus () & 1) || !v.GetForceVector (F) ? G : G - F).y) / v.GetMass () / 9.80665;
	load += std::min (1.0, dt / 0.4) * (g - load);
	return v.GroundContact () || v.GetAtmPressure () > 1 || load > (was ? 0.03 : 0.08);
}
}

class DgvMoves {
public:
	void Create (VESSEL4 &v, UINT mesh, const dgvmove::Move *list, int n)
	{
		move = list, count = n;
		state.assign (n, 0), goal.assign (n, 0), anim.assign (n, 0);
		std::vector<ANIMATIONCOMPONENT_HANDLE> part (n);
		for (int i = 0; i < n; i++) {
			const dgvmove::Move &m = list[i];
			UINT *g = const_cast<UINT*> (m.grp);
			if (m.turn) trans.emplace_back (new MGROUP_ROTATE (mesh, g, m.ngrp, m.at, m.axis, (float)m.amount));
			else trans.emplace_back (new MGROUP_TRANSLATE (mesh, g, m.ngrp, m.axis * m.amount));
			anim[i] = v.CreateAnimation (0);
			part[i] = v.AddAnimationComponent (anim[i], 0, 1, trans.back ().get (), m.on >= 0 ? part[m.on] : nullptr);
		}
	}
	void Step (VESSEL4 &v, double dt, bool all)            // all: the visual is new
	{
		for (int i = 0; i < count; i++) {
			const double to = goal[Lead (i)], was = state[i], d = dt / move[i].time;
			state[i] += std::clamp (to - was, -d, d);
			if (all || state[i] != was) v.SetAnimation (anim[i], dgvmove::Ease (state[i]));
		}
	}
	int Find (const char *id) const { for (int i = 0; i < count; i++) if (!std::strcmp (move[i].id, id)) return i; return -1; }
	bool Toggle (const char *id) { const int i = Find (id); if (i < 0) return false; goal[Lead (i)] = goal[Lead (i)] > 0.5 ? 0 : 1; return true; }
	double At (int i) const { return dgvmove::Ease (state[i]); }   // how far it is open, as drawn
	double Goal (int i) const { return goal[Lead (i)]; }
private:
	int Lead (int i) const { return move[i].on >= 0 ? move[i].on : i; }
	const dgvmove::Move *move = nullptr;
	int count = 0;
	std::vector<double> state, goal;
	std::vector<UINT> anim;
	std::vector<std::unique_ptr<MGROUP_TRANSFORM>> trans;
};
