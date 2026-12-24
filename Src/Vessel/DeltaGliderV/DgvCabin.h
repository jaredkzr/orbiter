// What a head inside the DG-V can touch: the groups of the cockpit's, the airlocks', the port's and the living module's
// meshes by the part they move with, and where each part is when it is open. Used by the ship (DgvRoam) and the test
// (Tests/Person.Cabin.cpp), which reads the same mesh files.
#pragma once
#include "DgvHull.h"
#include "DgvPanel.h"
#include "DgvPanelBar.h"
#include "DgvPanelDock.h"
#include "DgvPanelLock.h"
#include "DgvPanelNose.h"
#include "DgvPanelRx.h"
#include "DgvPanelSeat.h"
#include "DgvPanelSys.h"
#include "DgvLockerMesh.h"
#include "DgvLooseMesh.h"
#include "DgvPayloadMesh.h"
#include "DgvSafetyMesh.h"
#include "Solids.h"
#include <vector>

namespace dgvcabin {

enum MeshId { MAIN, SYS, DOCK, RX, BAR, SEAT, LOCK, NOSE, HULL, MODULE, LOCKERS, THINGS, COMFORTS, BOARDS, SAFES, SAFES_MOD, NMESH };
const char *const FILES[NMESH] = {"dgvp", "dgvp_sys", "dgvp_dock", "dgvp_rx", "dgvp_bar", "dgvp_seat", "dgvp_lock", "dgvp_nose", "dgvb", "Payloads/living_module_in", "dgvp_lockers", "dgvp_rack", "dgvp_comfort", "dgvp_board", "dgvp_safety", "dgvp_safety_mod"};

// the parts; those from LOCK_IN on have a place of their own
enum Part { PANEL, PAGE_SYS, PAGE_DOCK, PAGE_RX, STRIP, SHELL, PILOT, PAX, LOCK_WALLS, NOSE_WALLS, WINDOWS, SUITS, RACK, COMFORT, BOARD, SAFE, SAFE_MOD, ROOM,   // (SAFE: the fuse and access panels, mask boxes)
	LOCK_IN, LOCK_OUT, NOSE_IN, COLLAR, PORT, PETAL, PETAL_END = PETAL + 8,
	TABLE_A = PETAL_END, TABLE_B, TABLE_LEG, BUNK_L, BUNK_R, EXT_L, EXT_R,
	LOOSE, LOOSE_END = LOOSE + 3, MOVE = LOOSE_END, MOVE_END = MOVE + dgvliving::NMOVE,   // the module's cups and book; its drawers, lockers, the washroom's door
	SUIT = MOVE_END, SUIT_END = SUIT + dgvlockers::NMOVE,   // the suit lockers' doors in the nose
	SAFE_DOOR = SUIT_END, SAFE_END = SAFE_DOOR + dgvsafety::NMOVE, NPART = SAFE_END };   // the access panels', the mask boxes'
inline bool InModule (int p) { return p == BOARD || p == SAFE_MOD || p == ROOM || (p >= TABLE_A && p < MOVE_END); }

struct Piece { Part part; MeshId mesh; std::vector<unsigned> groups; };

inline std::vector<Piece> Pieces ()
{
	std::vector<Piece> out;
	auto add = [&](Part p, MeshId m, std::vector<unsigned> g) { out.push_back ({p, m, std::move (g)}); };
	auto all = [&](Part p, MeshId m, unsigned n, std::vector<unsigned> without) {
		std::vector<unsigned> g;
		for (unsigned i = 0; i < n; i++) { bool no = false; for (unsigned w : without) no |= w == i; if (!no) g.push_back (i); }
		add (p, m, g);
	};
	all (PANEL, MAIN, dgvpanel::NGRP, {dgvpanel::G_Hud, dgvpanel::G_Frost, dgvpanel::G_Wear, dgvpanel::G_Ink});
	all (PAGE_SYS, SYS, dgvsys::NGRP, {dgvsys::SIDE_GRP[0], dgvsys::SIDE_GRP[1], dgvsys::G_Ink});
	all (PAGE_DOCK, DOCK, dgvdock::NGRP, {dgvdock::SIDE_GRP[0], dgvdock::SIDE_GRP[1], dgvdock::G_Ink});
	all (PAGE_RX, RX, dgvrx::NGRP, {dgvrx::SIDE_GRP[0], dgvrx::SIDE_GRP[1], dgvrx::G_Ink});
	all (STRIP, BAR, dgvbar::NGRP, {dgvbar::G_Ink});
	add (SHELL, SEAT, {dgvseat::G_SeatBody, dgvseat::G_SeatTrim, dgvseat::G_SeatPadsDark, dgvseat::G_SeatParts});   // (deck, walls, housings, the overhead pod)
	add (PILOT, SEAT, {dgvseat::G_PilotSlideBody, dgvseat::G_PilotSlideTrim, dgvseat::G_PilotPanBody, dgvseat::G_PilotPanTrim, dgvseat::G_PilotPanPads, dgvseat::G_PilotPanPadsDark, dgvseat::G_PilotPanParts,
		dgvseat::G_PilotBackBody, dgvseat::G_PilotBackPads, dgvseat::G_PilotBackPadsDark, dgvseat::G_PilotBackParts});
	add (PAX, SEAT, {dgvseat::G_PaxBody, dgvseat::G_PaxTrim, dgvseat::G_PaxPads, dgvseat::G_PaxPadsDark, dgvseat::G_PaxParts});
	add (LOCK_WALLS, LOCK, {dgvlock::G_LockWalls, dgvlock::G_LockTrim, dgvlock::G_LockParts});
	add (LOCK_IN, LOCK, {dgvlock::G_DoorInBody, dgvlock::G_DoorInParts});
	add (LOCK_OUT, LOCK, {dgvlock::G_DoorOutBody, dgvlock::G_DoorOutParts});
	add (NOSE_WALLS, NOSE, {dgvnose::G_NoseWalls, dgvnose::G_NoseTrim, dgvnose::G_NoseParts});
	add (NOSE_IN, NOSE, {dgvnose::G_NoseHatchBody, dgvnose::G_NoseHatchParts});
	add (WINDOWS, HULL, {dgvhull::G_Glass});
	add (COLLAR, HULL, {dgvhull::G_DockCollar1});
	add (PORT, HULL, {dgvhull::G_DockCollar2, dgvhull::G_DockRing});
	for (unsigned i = 0; i < 8; i++) add (Part (PETAL + i), HULL, {dgvhull::G_DockPetal1 + i});
	auto list = [](const unsigned *g, unsigned n) { return std::vector<unsigned> (g, g + n); };
	add (ROOM, MODULE, list (dgvliving::Body, dgvliving::NBody));
	add (TABLE_A, MODULE, list (dgvliving::TableA, dgvliving::NTableA));
	add (TABLE_B, MODULE, list (dgvliving::TableB, dgvliving::NTableB));
	add (TABLE_LEG, MODULE, list (dgvliving::Leg, dgvliving::NLeg));
	add (BUNK_L, MODULE, list (dgvliving::BunkL, dgvliving::NBunkL));
	add (BUNK_R, MODULE, list (dgvliving::BunkR, dgvliving::NBunkR));
	add (EXT_L, MODULE, list (dgvliving::ExtL, dgvliving::NExtL));
	add (EXT_R, MODULE, list (dgvliving::ExtR, dgvliving::NExtR));
	add (LOOSE, MODULE, list (dgvliving::CupA, dgvliving::NCupA)), add (Part (LOOSE + 1), MODULE, list (dgvliving::CupB, dgvliving::NCupB)), add (Part (LOOSE + 2), MODULE, list (dgvliving::Book, dgvliving::NBook));
	for (int i = 0; i < dgvliving::NMOVE; i++) add (Part (MOVE + i), MODULE, list (dgvliving::MOVE[i].grp, dgvliving::MOVE[i].ngrp));
	add (SUITS, LOCKERS, list (dgvlockers::Body, dgvlockers::NBody));
	std::vector<unsigned> still;                           // (the rack without what comes and goes on the overhead pod)
	for (unsigned i = 0; i < dgvloose::RACK_GROUPS; i++) if (i != dgvloose::LAMP[0] && i != dgvloose::LAMP[1] && i != dgvloose::SHUT[0] && i != dgvloose::SHUT[1] && i != dgvloose::DEAD[0] && i != dgvloose::DEAD[1]) still.push_back (i);
	add (RACK, THINGS, still);
	all (COMFORT, COMFORTS, dgvloose::COMFORT_GROUPS, {});
	std::vector<unsigned> cards;                           // (the board without its photographs)
	for (auto &c : dgvloose::CARD) cards.insert (cards.end (), c.begin (), c.end ());
	all (BOARD, BOARDS, dgvloose::BOARD_GROUPS, cards);
	add (SAFE, SAFES, list (dgvsafety::Body, dgvsafety::NBody)), add (SAFE_MOD, SAFES_MOD, list (dgvsafety::BodyMod, dgvsafety::NBodyMod));
	for (int i = 0; i < dgvsafety::NMOVE; i++) add (Part (SAFE_DOOR + i), i == dgvsafety::ACCESS3 ? SAFES_MOD : SAFES, list (dgvsafety::MOVE[i].grp, dgvsafety::MOVE[i].ngrp));
	for (int i = 0; i < dgvlockers::NMOVE; i++) add (Part (SUIT + i), LOCKERS, list (dgvlockers::MOVE[i].grp, dgvlockers::MOVE[i].ngrp));
	return out;
}

inline person::Vec V (const VECTOR3 &v) { return {v.x, v.y, v.z}; }
inline person::Pose Shift (const VECTOR3 &v, double k = 1) { person::Pose p; p.t = {v.x * k, v.y * k, v.z * k}; return p; }

// where the doors are: 0 shut .. 1 open; port: how far the docking ring is out
struct Doors { double lockIn = 0, lockOut = 0, noseIn = 0, noseOut = 0, port = 0; };
// the module's furniture, 0 day .. 1 night, each
struct Furniture { double table = 0, bedL = 0, bedR = 0, loose[3] = {}, open[dgvliving::NMOVE] = {}, suit[dgvlockers::NMOVE] = {}, seat[2] = {}, safe[dgvsafety::NMOVE] = {}; };   // (open: 0 shut .. 1)

inline person::Pose Moved (const dgvmove::Move *list, int i, const double *open)
{
	const dgvmove::Move &m = list[i];
	const person::Pose p = m.turn ? person::Turned (V (m.at), V (m.axis), m.amount * open[i]) : Shift (m.axis, m.amount * open[i]);
	return m.on < 0 ? p : person::Then (p, Moved (list, m.on, open));
}
inline double Ramp (double s, double a, double b) { return s <= a ? 0 : s >= b ? 1 : (s - a) / (b - a); }

// as the animations have them (DeltaGliderV::clbkSetClassCaps, DefineAnimations, DgvPayload::MakeLiving)
inline person::Pose PoseOf (Part p, const Doors &d, const Furniture &f)
{
	using namespace person;
	auto slide = [](const VECTOR3 &back, const VECTOR3 &aside, double s) { return Then (Shift (back, Ramp (s, 0, 0.25)), Shift (aside, Ramp (s, 0.25, 1))); };
	const double out = Ramp (d.port, 0.45, 1);
	if (p == LOCK_IN) return slide (dgvlock::IN_BACK, dgvlock::IN_SLIDE, d.lockIn);
	if (p == LOCK_OUT) return slide (dgvlock::OUT_BACK, dgvlock::OUT_SLIDE, d.lockOut);
	if (p == NOSE_IN) return Turned (V (dgvnose::HATCH_HINGE), {1, 0, 0}, dgvnose::HATCH_TURN * d.noseIn);
	if (p == COLLAR) return Shift (_V(0, 0, 0.55), out);
	if (p == PORT) return Shift (_V(0, 0, 1.15), out);
	if (p >= PETAL && p < PETAL_END) {
		const dgvhull::Hinge &h = dgvhull::h_nosehatch[p - PETAL];
		return Then (Turned (V (h.ref), V (h.vec), h.angle * RAD * d.noseOut), Shift (_V(0, 0, 1.15), out));
	}
	if (p == PILOT) return Shift (_V(0, f.seat[1], f.seat[0]));   // (slid along, raised; its back's lean is left out)
	if (p < ROOM || p == ROOM) return p == ROOM ? Shift (dgvliving::ORIGIN) : Pose ();
	if (p >= SAFE_DOOR) return Moved (dgvsafety::MOVE, p - SAFE_DOOR, f.safe);
	if (p >= SUIT) return Moved (dgvlockers::MOVE, p - SUIT, f.suit);
	const Pose at = Shift (dgvliving::ORIGIN);
	if (p >= MOVE) return Then (Moved (dgvliving::MOVE, p - MOVE, f.open), at);
	if (p >= LOOSE) return Then (Shift (dgvliving::LOOSE_UP[p - LOOSE], f.loose[p - LOOSE]), at);
	const bool left = p == BUNK_L || p == EXT_L;
	const double bed = left ? f.bedL : f.bedR, s = left ? -1 : 1;
	if (p == BUNK_L || p == BUNK_R) return Then (Turned (V (left ? dgvliving::BUNK_L : dgvliving::BUNK_R), {0, 0, 1}, s * 90 * RAD * (Ramp (bed, 0.4, 1) - 1)), at);
	if (p == EXT_L || p == EXT_R) return Then (Then (Shift (dgvliving::EXT_IN, s * (1 - Ramp (bed, 0, 0.3))), Shift (dgvliving::EXT_DOWN, 1 - Ramp (bed, 0.3, 0.5))), at);
	// the table: the leg on leaf B on leaf A
	const Pose A = Turned (V (dgvliving::TABLE_A), {1, 0, 0}, 90 * RAD * Ramp (f.table, 0.6, 1)), B = Then (Turned (V (dgvliving::TABLE_B), {1, 0, 0}, -180 * RAD * Ramp (f.table, 0.3, 0.6)), A);
	if (p == TABLE_A) return Then (A, at);
	if (p == TABLE_B) return Then (B, at);
	return Then (Then (Turned (V (dgvliving::LEG), {1, 0, 0}, 90 * RAD * Ramp (f.table, 0.15, 0.3)), B), at);
}

// whether a page of the panel stands somewhere else than modelled: seen from the seat (DgvPanelSeat.h PLACE; -1: not)
inline int PlaceOf (MeshId m) { return m == SYS ? 1 : m == DOCK ? 2 : m == RX ? 3 : -1; }
inline VECTOR3 Placed (MeshId m, const VECTOR3 &q)
{
	const int i = PlaceOf (m);
	if (i < 0) return q;
	const auto &P = dgvseat::PLACE[i];
	const double a = P.yaw * RAD, b = P.pitch * RAD, sa = sin (a), ca = cos (a), sb = sin (b), cb = cos (b);
	const VECTOR3 X = _V(ca, 0, -sa), Y = _V(sa * sb, cb, ca * sb), W = _V(-sa * cb, sb, -ca * cb), d = q - dgvpanel::ORIGIN;
	return P.middle + (X * d.x + Y * dotp (dgvpanel::V_AXIS, d) + W * dotp (dgvpanel::W_AXIS, d)) * P.scale;
}

// what no head goes past, drawn or not: the ways out into space and the bay (z, half its size)
struct Barrier { double x, y, z, half; };
const Barrier OUT_NOSE = {0, -0.385, 8.60, 0.75};       // in the port's ring: it moves with it
const Barrier OUT_BAY = {0, 0.35, 2.86, 1.2};               // the airlock's outer door, no module behind it
inline std::vector<float> Quad (const Barrier &b)
{
	const float x0 = (float)(b.x - b.half), x1 = (float)(b.x + b.half), y0 = (float)(b.y - b.half), y1 = (float)(b.y + b.half), z = (float)b.z;
	return {x0, y0, z, x1, y0, z, x1, y1, z, x0, y0, z, x1, y1, z, x0, y1, z};
}

} // namespace dgvcabin
