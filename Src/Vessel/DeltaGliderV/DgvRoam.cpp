#include "DgvRoam.h"
#include "DeltaGliderV.h"
#include "DgvFit.h"
#include "DgvSafety.h"
#include <algorithm>
#include <chrono>
#include <cmath>

using namespace dgvcabin;
using person::Vec;

namespace {
VECTOR3 W (const Vec &v) { return _V(v.x, v.y, v.z); }
}

void DgvRoam::Build ()
{
	const auto t0 = std::chrono::steady_clock::now ();
	solids = std::make_unique<person::Solids> ();
	for (auto &q : Pieces ()) {
		static const char *const PATH[NMESH] = {"DeltaGliderV\\dgvp", "DeltaGliderV\\dgvp_sys", "DeltaGliderV\\dgvp_dock", "DeltaGliderV\\dgvp_rx", "DeltaGliderV\\dgvp_bar",
			"DeltaGliderV\\dgvp_seat", "DeltaGliderV\\dgvp_lock", "DeltaGliderV\\dgvp_nose", "DeltaGliderV\\dgvb", "DeltaGliderV\\Payloads\\living_module_in", "DeltaGliderV\\dgvp_lockers", "DeltaGliderV\\dgvp_rack", "DeltaGliderV\\dgvp_comfort", "DeltaGliderV\\dgvp_board", "DeltaGliderV\\dgvp_safety", "DeltaGliderV\\dgvp_safety_mod"};
		const MESHHANDLE m = oapiLoadMeshGlobal (PATH[q.mesh]);
		std::vector<float> t;
		for (unsigned g : q.groups) {
			const MESHGROUP *mg = m && g < oapiMeshGroupCount (m) ? oapiMeshGroup (m, g) : nullptr;
			if (mg) for (DWORD i = 0; i < mg->nIdx; i++) {
				const NTVERTEX &v = mg->Vtx[mg->Idx[i]];
				const VECTOR3 p = PlaceOf (q.mesh) >= 0 ? Placed (q.mesh, _V(v.x, v.y, v.z)) : _V(v.x, v.y, v.z);
				t.insert (t.end (), {(float)p.x, (float)p.y, (float)p.z});
			}
		}
		body[q.part] = solids->Add (t);
	}
	noseEnd = solids->Add (Quad (OUT_NOSE)), bayEnd = solids->Add (Quad (OUT_BAY));
	mover = std::make_unique<person::Mover> (*solids);
	const Vec lo = {-9, -9, -9}, hi = {9, 9, 9};
	auto all = [&](const char *id, Part p, double reach) { things.all.push_back ({id, "", body[p], lo, hi, reach}); };
	all ("seat", PILOT, 1.5);
	// (the seats alone: the deck's plates and those of the wall behind are in the same mesh)
	for (int i = 0; i < 4; i++) things.all.push_back ({"pax" + std::to_string (i), "Sit down", body[PAX], {i & 1 ? 0.18 : -1.0, 0.04, i & 2 ? 3.93 : 4.42}, {i & 1 ? 1.0 : -0.18, 1.32, i & 2 ? 4.42 : 9}, 1.4});
	all ("lock_in", LOCK_IN, 1.3), all ("lock_out", LOCK_OUT, 1.3), all ("nose_in", NOSE_IN, 1.1);
	for (int i = 0; i < 8; i++) all ("nose_out", Part (PETAL + i), 1.3);
	const char *key[3] = {"mod_night", "mod_light", "mod_emer"};
	for (int i = 0; i < 3; i++) { const VECTOR3 k = dgvliving::KEY[i]; things.all.push_back ({key[i], "", body[ROOM], {k.x - 0.064, k.y - 0.036, k.z - 0.04}, {k.x + 0.064, k.y + 0.036, k.z + 0.04}, 1.2}); }
	auto box = [&](const char *id, Part p, const VECTOR3 &c, double x, double y, double z, double reach) { things.all.push_back ({id, "", body[p], {c.x - x, c.y - y, c.z - z}, {c.x + x, c.y + y, c.z + z}, reach}); };
	box ("lock_in", LOCK_WALLS, _V(0.56, 0.72, 3.90), 0.11, 0.17, 0.16, 1.2), box ("lock_out", LOCK_WALLS, _V(-0.60, 0.72, 2.95), 0.11, 0.17, 0.16, 1.2);   // (the doors' hand wheels)
	box ("nose_in", NOSE_WALLS, _V(0.405, -0.34, 6.93), 0.08, 0.10, 0.10, 1.2);   // (the hatch's handle in the nose)
	for (int i = 0; i < 2; i++) {                          // (the overhead pod: part of the shell)
		box (("pod_lamp" + std::to_string (i)).c_str (), SHELL, W (dgvloose::LAMP_AT[i]), 0.035, 0.035, 0.035, 1.3);
		box (("pod_vent" + std::to_string (i)).c_str (), SHELL, W (dgvloose::VENT_AT[i]), 0.040, 0.040, 0.040, 1.3);
	}
	for (int i = 0; i < dgvlockers::NMOVE; i++) all (dgvlockers::MOVE[i].id, Part (SUIT + i), 1.2);
	for (int i = 0; i < dgvliving::NMOVE; i++) { const auto &m = dgvliving::MOVE[i]; all ((std::string ("m:") + dgvliving::MOVE[m.on < 0 ? i : m.on].id).c_str (), Part (MOVE + i), 1.4); }
	all ("m:Table", TABLE_A, 1.2), all ("m:Table", TABLE_B, 1.2), all ("m:Table", TABLE_LEG, 1.2);
	all ("m:BedL", BUNK_L, 1.2), all ("m:BedR", BUNK_R, 1.2), all ("m:BedL", EXT_L, 1.2), all ("m:BedR", EXT_R, 1.2);
	for (int i = 0; i < 3; i++) all (i == 0 ? "m:CupA" : i == 1 ? "m:CupB" : "m:Book", Part (LOOSE + i), 1.2);
	for (int i = 0; i < 4; i++) box (("m:Read" + std::to_string (i)).c_str (), ROOM, dgvliving::READ[i].at, 0.06, 0.07, 0.06, 1.3);
	box ("m:Tap", ROOM, dgvliving::TAP + _V(0.05, 0.03, 0.05), 0.13, 0.18, 0.20, 1.3);
	oapiWriteLogV ("%s: the cabin as solids: %d triangles, %.0f ms", ship.GetName (), (int)solids->Triangles (), std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count ());
}

OBJHANDLE DgvRoam::Module () const
{
	double v;
	if (ship.Host ().Active () && ship.Host ().Sys ().Control ("module") != 0)
		for (int i = 0; i < 5; i++) if (OBJHANDLE h = ship.Payload (i)) if (oapiVesselChannel (h, "dgv:night", &v)) return h;
	return nullptr;
}

void DgvRoam::Doors ()
{
	doors.lockIn = ship.Lock ().Pos (osys::Airlock::INNER), doors.lockOut = ship.Lock ().Pos (osys::Airlock::OUTER);
	doors.noseIn = ship.NoseHatch (osys::Airlock::INNER), doors.noseOut = ship.NoseHatch (osys::Airlock::OUTER);
	doors.port = ship.door[DeltaGliderV::NOSE].pos;
	const OBJHANDLE m = Module ();
	module = m != nullptr;
	auto at = [&](const char *id) { double v = 0; return module && oapiVesselChannel (m, (std::string ("at:") + id).c_str (), &v) ? v : 0.0; };
	rooms.table = at ("Table"), rooms.bedL = at ("BedL"), rooms.bedR = at ("BedR");
	rooms.loose[0] = at ("CupA"), rooms.loose[1] = at ("CupB"), rooms.loose[2] = at ("Book");
	for (int i = 0; i < dgvliving::NMOVE; i++) rooms.open[i] = at (dgvliving::MOVE[i].id);
	for (int i = 0; i < dgvlockers::NMOVE; i++) rooms.suit[i] = ship.Suits ().At (i);
	rooms.seat[0] = ship.Fittings ().Seat (DgvFit::SLIDE), rooms.seat[1] = ship.Fittings ().Seat (DgvFit::HEIGHT);
	solids->Place (body[PILOT], PoseOf (PILOT, doors, rooms));
	solids->Solid (body[BOARD], module), solids->Solid (body[SAFE_MOD], module);
	for (int i = 0; i < dgvsafety::NMOVE; i++) rooms.safe[i] = ship.Safety ().Open (i);
	for (int p = ROOM; p < NPART; p++) {
		solids->Place (body[p], PoseOf ((Part)p, doors, rooms));
		if (p == SAFE_DOOR + dgvsafety::ACCESS3) solids->Solid (body[p], module);
		if (InModule (p)) solids->Solid (body[p], module && (p < LOOSE || p >= LOOSE_END || rooms.table <= 0));
	}
	solids->Place (noseEnd, PoseOf (PORT, doors, rooms));
	solids->Solid (bayEnd, !module);
}

void DgvRoam::Offer ()
{
	auto &sys = ship.Host ();
	auto say = [&](const char *id, const std::string &s) { for (auto &t : things.all) if (t.id == id) t.words = s; };
	auto on = [&](const char *c) { return sys.Active () && sys.Sys ().Control (c) != 0; };
	say ("seat", "Sit down");
	say ("lock_in", on ("inner_valve") ? "Close the inner door" : "Open the inner door");
	say ("lock_out", on ("outer_valve") ? "Close the outer door" : "Open the outer door");
	say ("nose_in", on ("nose_in") ? "Close the inner hatch" : "Open the inner hatch");
	say ("nose_out", on ("nose_out") ? "Close the outer hatch" : "Open the outer hatch");
	for (int i = 0; i < 2; i++) {
		say (i ? "pod_lamp1" : "pod_lamp0", ship.pod.lamp[i] ? "Reading lamp off (hold: aim it)" : "Reading lamp on (hold: aim it)");
		say (i ? "pod_vent1" : "pod_vent0", ship.pod.vent[i] ? "Shut the air outlet" : "Open the air outlet");
	}
	for (int i = 0; i < dgvlockers::NMOVE; i++) say (dgvlockers::MOVE[i].id, ship.Suits ().Goal (i) ? dgvlockers::MOVE[i].shuts : dgvlockers::MOVE[i].opens);
	if (const OBJHANDLE m = Module ()) {
		auto is = [&](const std::string &id) { double v = 0; return oapiVesselChannel (m, ("on:" + id).c_str (), &v) && v != 0; };
		for (auto &q : dgvliving::MOVE) if (q.on < 0) say ((std::string ("m:") + q.id).c_str (), is (q.id) ? q.shuts : q.opens);
		const bool bed = is ("BedL") || is ("BedR") || rooms.bedL > 0 || rooms.bedR > 0;
		say ("m:Table", !is ("Table") ? "Fold the table away" : bed ? "" : "Set the table up");
		for (const char *b : {"BedL", "BedR"}) say ((std::string ("m:") + b).c_str (), is (b) ? "Fold the bed away" : "Pull the bed down");
		for (const char *c : {"CupA", "CupB"}) say ((std::string ("m:") + c).c_str (), is (c) ? "Put the pouch back" : walks ? "" : "Let the pouch float");
		say ("m:Book", is ("Book") ? "Put the checklist back" : walks ? "" : "Let the checklist float");
		for (int i = 0; i < 4; i++) { const std::string id = "Read" + std::to_string (i); say (("m:" + id).c_str (), is (id) ? "Reading lamp off" : "Reading lamp on"); }
		say ("m:Tap", is ("Tap") ? "Shut the water" : "Run the water");
	}
	say ("mod_night", on ("mod_night") ? "Day" : "Night");
	say ("mod_light", on ("mod_light") ? "Lights off" : "Lights on");
	say ("mod_emer", on ("mod_emer") ? "Emergency lights off" : "Emergency lights on");
}

const person::Space &DgvRoam::Rooms ()
{
	if (!solids) Build ();
	Doors ();
	return *solids;
}

void DgvRoam::Enter (const VECTOR3 &eye)
{
	if (!solids) Build ();
	Doors (), Offer ();
	mover->Put (V (eye));
	wish = {};
}

VECTOR3 DgvRoam::Eye () const { return W (mover->Eye ()); }

void DgvRoam::Step (double dt)
{
	if (!solids) return;
	Doors (), Offer ();
	// on its feet where there is weight: on the ground, in the air, over the hover engines; floating in space
	walks = dgvmove::Weight (ship, dt, load, walks);
	mover->Step (dt, {wish, walks});
	wish = {};
}

DgvRoam::Seen DgvRoam::Look (const VECTOR3 &dir) const
{
	Seen s;
	if (!solids) return s;
	const person::Seen q = things.Look (*solids, mover->Eye (), V (dir));
	if (q.body < 0) return s;
	s.at = W (q.at), s.dist = q.dist;
	if (q.thing >= 0 && !things.all[q.thing].words.empty ()) s.thing = &things.all[q.thing];
	for (int p = 0; p < NPART; p++) if (body[p] == q.body) s.part = (Part)p;
	return s;
}

bool DgvRoam::InWay (Part p) const
{
	if (!solids) return false;
	const VECTOR3 e = Eye ();
	if (p == NOSE_IN) return e.z > 6.55 && e.z < 7.75 && std::fabs (e.x) < 0.45 && e.y > -0.45;   // (it swings down from the roof)
	if (p == LOCK_IN) return e.z > 3.45 && e.z < 4.05 && std::fabs (e.x) < 0.65;
	if (p == LOCK_OUT) return e.z > 2.60 && e.z < 3.15 && std::fabs (e.x) < 0.65;
	if (p == Part (MOVE + 6)) return e.x > -0.60 && e.x < -0.20 && e.z > 2.00 && e.z < 2.80;   // (the washroom's doorway)
	if (p == PETAL) return e.z > 8.1 + (doors.port > 0.45 ? 1.15 * (doors.port - 0.45) / 0.55 : 0);
	return false;
}
