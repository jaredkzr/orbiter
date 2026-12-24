#include "DgvSafety.h"
#include "DeltaGliderV.h"
#include "DgvCabin.h"
#include "DgvSafetyMesh.h"
#include "Vec.h"
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace dgvsafety;
using person::Vec;

namespace {
Vec V (const VECTOR3 &v) { return {v.x, v.y, v.z}; }
VECTOR3 W (const Vec &v) { return _V(v.x, v.y, v.z); }
const double ONE_PA = AUDIO_LEVEL_PA / 0.1;              // the level of 1 Pa for a file at -20 dBFS
const struct { const char *control, *load, *what; } FUSE_OF[NFUSE] = {{"fuse_lamps", "lt_cabin", "cabin lamps"}, {"fuse_fan", "scrubber", "cabin fan"}, {"fuse_heater", "cabin_heater", "cabin heater"},
	{"fuse_gas", "o2_reg", "oxygen supply"}, {"fuse_module", "module_env", "living module"}, {"fuse_display", "mfd_r", "right display"}};
const int FIRE_FUSE[3] = {2, 1, 4}, FIRE_DOOR[3] = {ACCESS1, ACCESS2, ACCESS3};   // whose wiring runs behind each access panel
const char *const FIRE_PLACE[3] = {"the fuse panel", "ACCESS 2, left of the airlock", "ACCESS 3, in the living module"};
const struct { VECTOR3 from, way; const char *place; } SITE[4] = {   // the holes: found from a point inside, this way
	{{0.60, 1.30, 4.45}, {1, 0.10, 0}, "right wall, by the seats"}, {{-0.55, 1.20, 5.00}, {-1, 0.12, 0}, "left wall, by the seats"},
	{{0.12, 1.30, 5.10}, {0.12, 1, 0}, "ceiling, ahead of the mask box"}, {{-0.36, 0.85, 1.42}, {-0.5, 1, 0}, "living module, left side"}};
const int SPARE_FUSES = 4, NMASKS = NMASK;
const double GROW = 70, BURN = 240, QUENCH = 2.5, SPRAY = 14, REFILL = 180, REACH = 1.6;   // [s]; [m] the mist
const double CORD[NMASK] = {0.40, 0.40, 0.40, 0.40, 0.24}, HOSE = 1.6;   // [m] how far a mask hangs down; how far its wearer may go
bool Module (int fire) { return fire == 3; }
double Fall (double x) { return x * x * (3 - 2 * x); }
}

DgvSafety::DgvSafety (DeltaGliderV &s, DgvLoose &l) : ship (s), loose (l), ext (l.Find ("ext")), tape (l.Find ("tape"))
{
	for (int i = 0; i < NMASKS; i++) {
		person::Loose &q = mask[i];
		q.shape = MASK_SHAPE, q.gyr = MASK_GYR, q.bounce = MASK_BOUNCE, q.drag = 0.6;
		q.corded = true, q.hook = MASK_HOOK[i], q.eye = MASK_EYE, q.cord = CORD[i];
	}
}

void DgvSafety::Create ()
{
	auto add = [&](const char *name) { const UINT m = ship.AddMesh (oapiLoadMeshGlobal ((std::string ("DeltaGliderV\\") + name).c_str ())); ship.SetMeshVisibilityMode (m, MESHVIS_NEVER); return m; };
	panels = add ("dgvp_safety"), panelMod = add ("dgvp_safety_mod"), rim = add ("loose_maskrim"), hole = add ("loose_leak");
	for (int i = 0; i < NMASKS; i++) maskMesh.push_back (add ("loose_mask")), hoseMesh.push_back (add ("loose_hose"));
	for (int i = 0; i < 4; i++) patchMesh.push_back (add ("loose_patch"));
	clouds = add ("dgvp_smoke");                           // (last: drawn over the others)
	doors.Create (ship, panels, MOVE, ACCESS3), modDoor.Create (ship, panelMod, MOVE + ACCESS3, 1);
	const COLOUR4 fire = {1.3e-2f, 0.60e-2f, 0.21e-2f, 0}, none = {0, 0, 0, 0};
	flame = (LightEmitter*)ship.AddPointLight (W (VENT[0]), 3, 0.05, 0, 1, fire, fire, none);
	flame->SetVisibility (LightEmitter::VIS_COCKPIT), flame->Activate (false);
}

void DgvSafety::Show (bool on)
{
	shown = on, drawn = false, leakShown = 0, taped = -1;
	ship.SetMeshVisibilityMode (panels, on ? MESHVIS_VC : MESHVIS_NEVER);
	if (on) return;
	for (UINT m : {panelMod, clouds, rim, hole}) ship.SetMeshVisibilityMode (m, MESHVIS_NEVER);
	for (auto *l : {&maskMesh, &hoseMesh, &patchMesh}) for (UINT m : *l) ship.SetMeshVisibilityMode (m, MESHVIS_NEVER);
	flame->Activate (false), smoke.clear (), haze.clear (), mist.clear (), spray = false, cloudy = false;
	Quiet ();
}

void DgvSafety::Quiet ()
{
	for (int *h : {&hiss, &jet, &crackle, &breath}) if (*h) oapiAudioStop (*h), *h = 0;
	jetNow = 0;
}

double DgvSafety::Sw (const char *c) const { return ship.Host ().Active () ? ship.Host ().Sys ().Control (c) : 0; }
void DgvSafety::Put (const std::string &c, double v) { if (ship.Host ().Active () && ship.Host ().Sys ().Control (c) != v) ship.Host ().SetControl (c, v); }
double DgvSafety::Smoke (bool module) const { return ship.Host ().Active () ? ship.Host ().Sys ().Air ().Smoke (module ? "module" : "cabin") : 0; }

double DgvSafety::Random ()
{
	if (!seed) seed = (unsigned)std::fmod (oapiGetSimMJD () * 8.64e6, 4.29e9) | 1;
	seed = seed * 1664525u + 1013904223u;
	return (seed >> 8) / 16777216.0;
}

// ==============================================================
// The faults

double DgvSafety::Feed () const
{
	return ship.Host ().Active () ? std::clamp (ship.Host ().Sys ().Air ().PO2 (Module (Fire ()) ? "module" : "cabin") / 10500 - 1, 0.0, 1.0) : 0;
}

bool DgvSafety::Fault (int kind)
{
	if (!ship.Host ().Active () || ship.Playback () || Fire () || On ("leak")) return false;   // (one at a time)
	const bool module = On ("module");
	const auto &sys = ship.Host ().Sys ();
	const bool thin = ship.GetAtmPressure () < 50e3 && sys.Air ().Pressure ("cabin") > 30e3;
	if (!kind) {
		const double r = Random ();
		kind = r < 0.40 ? 1 : r < 0.75 || !thin ? 2 : 3;
	}
	std::vector<int> can;
	if (kind == 1) {
		for (int i = 0; i < NFUSE; i++) if (Sw (FUSE_OF[i].control) == osys::kFuseSound && sys.Elec ().LoadPowered (FUSE_OF[i].load) && (i != 4 || module)) can.push_back (i);
		if (can.empty ()) return false;
		Put (FUSE_OF[can[std::min ((size_t)(Random () * can.size ()), can.size () - 1)]].control, osys::kFuseBlown);
		if (shown) oapiAudioPlayOn (AUDIO_BUS_COCKPIT, "Sound/Generated/event_relay.flac", 0.05 * ONE_PA, false);
		return true;
	}
	if (kind == 2) {                                       // (behind a panel whose circuit is live)
		for (int i = 0; i < 3; i++) if (sys.Elec ().LoadPowered (FUSE_OF[FIRE_FUSE[i]].load) && (!Module (i + 1) || module)) can.push_back (i + 1);
		if (can.empty ()) return false;
		level = 0.02, burning = quench = 0, told = false;
		Put ("fire_at", can[std::min ((size_t)(Random () * can.size ()), can.size () - 1)]);
		return true;
	}
	if (kind != 3 || !thin) return false;
	const int patched = (int)Sw ("patched");
	for (int i = 0; i < 4; i++) if (!(patched >> i & 1) && (i < 3 || module)) can.push_back (i + 1);
	if (can.empty ()) for (int i = 0; i < 3; i++) can.push_back (i + 1);
	const int at = can[std::min ((size_t)(Random () * can.size ()), can.size () - 1)];
	Put ("patched", patched & ~(1 << (at - 1)));
	Put ("leak", at);
	return true;
}

void DgvSafety::Out ()
{
	const int at = Fire ();
	level = burning = quench = 0;
	if (at) Put (FUSE_OF[FIRE_FUSE[at - 1]].control, Sw (FUSE_OF[FIRE_FUSE[at - 1]].control) == osys::kFusePulled ? osys::kFusePulled : osys::kFuseBlown);
	Put ("fire_at", 0);
}

void DgvSafety::Ship (double simdt, double own)
{
	auto &host = ship.Host ();
	if (!host.Active ()) return;
	const bool replay = ship.Playback (), focus = oapiGetFocusObject () == ship.GetHandle (), module = On ("module");
	if (!replay && Simulated () && focus && !host.CrewLocked () && oapiGetTimeAcceleration () <= 10) {
		if (wait < 0) wait = 60 * (8 + 12 * Random ());
		// (not in the middle of a climb, an entry or a burn: it waits)
		const bool busy = ship.GetDynPressure () > 500 || ship.GetThrusterGroupLevel (THGROUP_MAIN) > 0 || ship.GetThrusterGroupLevel (THGROUP_HOVER) > 0;
		if ((wait = std::max (0.0, wait - own)) == 0 && !busy) {
			wait = -1;
			if (Fault (0) && oapiGetTimeAcceleration () > 1) oapiSetTimeAcceleration (1);
		}
	}
	const int at = Fire ();
	if (at) {
		if (level <= 0) level = 0.02;                       // (a replay: it has just begun)
		const bool live = Sw (FUSE_OF[FIRE_FUSE[at - 1]].control) == osys::kFuseSound;
		burning += simdt;
		if (live && Feed () > 0) level = std::min (1.0, level + simdt / GROW);
		else level = std::max (0.0, level - simdt / 8);      // (without current, or air, it dies)
		if (!replay) {
			if (level <= 0) Out ();
			else if (burning > BURN || (Module (at) && !module)) Out ();   // (in the end it has burnt its fuse through)
		}
	} else level = burning = quench = 0;
	if (!replay && Sw ("leak") == 4 && !module) Put ("leak", 0);
	if (!replay && (ship.GroundContact () || (ship.DockCount () && ship.DockingStatus (0)))) spares = SPARE_FUSES;   // (from the stores there)
	const double burns = level * Feed (), leak = Sw ("leak");
	const struct { const char *id; double v; } derived[] = {{"fire_cab", Module (Fire ()) ? 0 : burns}, {"fire_mod", Module (Fire ()) ? burns : 0}, {"leak_cab", leak > 0 && leak < 4}, {"leak_mod", leak == 4}};
	for (auto &s : derived) if (Sw (s.id) != s.v) host.SetDerived (s.id, s.v);
	// the masks come down by themselves, once for each trouble, where faults are simulated
	const bool bad = Smoke (false) > 0.12 || host.Sys ().Air ().Pressure ("cabin") < 55e3;
	if (!bad) dropped = false;
	else if (!dropped && Simulated () && !replay) dropped = true, Put ("mask_drop", 1);
	if (!On ("mask_drop") && Mask () && !replay) Put ("masks", 0);
	if (!loose.Out (ext)) charge = std::min (1.0, charge + simdt / REFILL);
	const double open = On ("mask_drop");
	for (int i : {MASKSL, MASKSR, MASKP}) doors.Want (i, open);
	doors.Step (ship, own, !set_), modDoor.Step (ship, own, !set_), set_ = true;
}

// ==============================================================
// What a hand does

int DgvSafety::MaskAt (const VECTOR3 &eye, const VECTOR3 &dir, double nearer) const
{
	int best = -1;
	if (out) for (int i = 0; i < NMASKS; i++) if (Mask () != i + 1) for (auto &b : mask[i].shape) {
		const VECTOR3 c = W (person::Apply (mask[i].pose, b.at)) - eye;
		const double t = dotp (c, dir), r = b.r + 0.012;
		if (t > 0 && t < nearer && dotp (c, c) - t * t < r * r) nearer = t, best = MASK + i;
	}
	return best;
}

int DgvSafety::At (int part, const VECTOR3 &p) const
{
	using namespace dgvcabin;
	if (const int l = (int)Sw ("leak"); l && l == leakShown && length (p - leakAt) < 0.09) return HOLE;
	for (int i = 0; i < 6; i++) if (part == SAFE_DOOR + i) return i == MASKSL || i == MASKSR || i == MASKP ? BOXES : DOOR + i;
	if (part == SAFE) {
		if (std::fabs (p.x) < 0.22 && std::fabs (p.y - FUSE_AT[0].y) < 0.12) {
			if (Open (ACCESS1) < 0.6) return DOOR + ACCESS1;
			for (int i = 0; i < NFUSE; i++) if (std::fabs (p.x - FUSE_AT[i].x) < 0.0225 && std::fabs (p.y - FUSE_AT[i].y) < 0.045) return FUSE + i;
			if (p.x < -0.10) return SPARES;
			return -1;
		}
		if (p.x < -0.8) return DOOR + ACCESS2;
		if (p.y > 1.3 && p.z > 4) return BOXES;
	}
	if (part == SAFE_MOD) return DOOR + ACCESS3;
	return -1;
}

std::string DgvSafety::Words (int t) const
{
	if (t >= DOOR && t < NMOVE) return (t == ACCESS3 ? modDoor.Goal (0) : doors.Goal (t)) > 0.5 ? MOVE[t].shuts : MOVE[t].opens;
	if (t >= FUSE && t < FUSE + NFUSE) {
		const int i = t - FUSE, s = (int)Sw (FUSE_OF[i].control);
		const std::string what = std::string (" the fuse: ") + FUSE_OF[i].what;
		return s == osys::kFusePulled ? "Put back" + what : s == osys::kFuseBlown ? (spares > 0 ? "Change" : "No spare for") + what : "Pull" + what;
	}
	if (t == SPARES) return spares == 1 ? "1 spare fuse" : std::to_string (spares) + " spare fuses";
	if (t == HOLE) return loose.Held () == tape ? "Tape over the hole" : "Air leaks out here: tape over it (in the rack)";
	if (t >= MASK && t < MASK + NMASKS) return "Put the oxygen mask on";
	if (t == BOXES) return On ("mask_drop") ? MOVE[MASKSL].shuts : MOVE[MASKSL].opens;
	if (t == WORN) return "Take the oxygen mask off";
	return "";
}

bool DgvSafety::Click (int t)
{
	if (t >= DOOR && t < NMOVE) { oapiAudioClick (1); return t == ACCESS3 ? modDoor.Toggle (MOVE[t].id) : doors.Toggle (MOVE[t].id); }
	if (t >= FUSE && t < FUSE + NFUSE) {
		const char *c = FUSE_OF[t - FUSE].control;
		const int s = (int)Sw (c);
		if (s == osys::kFuseBlown) {
			if (spares <= 0) { ship.Notice ("No spare fuses left: there are more where the ship docks or lands"); return true; }
			spares--;
		}
		Put (c, s == osys::kFuseSound ? osys::kFusePulled : osys::kFuseSound);
		oapiAudioClick (1);
		return true;
	}
	if (t == HOLE) {
		if (loose.Held () != tape) { ship.Notice ("The tape is in the rack on the wall behind the seats"); return true; }
		const int at = (int)Sw ("leak");
		Put ("patched", (int)Sw ("patched") | 1 << (at - 1)), Put ("leak", 0);
		oapiAudioClick (2), ship.Notice ("The hole is taped over: the cabin holds its air");
		return true;
	}
	if (t >= MASK && t < MASK + NMASKS) { Put ("masks", t - MASK + 1); return true; }
	if (t == WORN) { const int m = Mask (); Put ("masks", 0); if (m) Hang (m - 1), mask[m - 1].pose.t = V (head + _V(0, -0.12, 0.12)); return true; }
	if (t == BOXES) { const bool on = On ("mask_drop"); if (on) Put ("masks", 0); Put ("mask_drop", on ? 0 : 1); oapiAudioClick (1); return true; }
	return t == SPARES;
}

void DgvSafety::Masks ()
{
	if (!On ("mask_drop")) Put ("mask_drop", 1);
	else if (!Mask ()) Put ("masks", Nearest () + 1);
	else Put ("masks", 0), Put ("mask_drop", 0);
}

int DgvSafety::Nearest () const
{
	if (!shown) return NMASKS - 1;                         // (at the flat panel: the pilot's own)
	int best = 0;
	for (int i = 1; i < NMASKS; i++) if (person::Len (V (head) - MASK_HOOK[i]) < person::Len (V (head) - MASK_HOOK[best])) best = i;
	return best;
}

bool DgvSafety::Fights (int t) const
{
	if (!Extinguisher ()) return false;
	const int f = Fire ();
	return !(t >= DOOR && t < NMOVE && Open (t) < 0.5) && !(t >= FUSE && t < FUSE + NFUSE && f != 1) && t != BOXES && t < MASK && !(t < 0 && !shown);
}

// ==============================================================
// In the cabin

bool DgvSafety::Site (const person::Space &rooms, int i, VECTOR3 &at, VECTOR3 &n) const
{
	const VECTOR3 d = unit (SITE[i].way), a = unit (crossp (d, std::fabs (d.y) < 0.8 ? _V(0, 1, 0) : _V(0, 0, 1))), b = crossp (d, a);
	VECTOR3 p[3];
	const VECTOR3 off[3] = {_V(0, 0, 0), a * 0.02, b * 0.02};
	for (int k = 0; k < 3; k++) {
		const double t = rooms.Ray (V (SITE[i].from + off[k]), V (d), 2.5);
		if (t < 0) return false;
		p[k] = SITE[i].from + off[k] + d * t;
	}
	n = unit (crossp (p[1] - p[0], p[2] - p[0]));
	if (dotp (n, d) > 0) n = n * -1.0;
	if (dotp (n, d) > -0.5) n = d * -1.0;                  // (an edge there)
	at = p[0];
	return true;
}

void DgvSafety::Group (UINT mesh, unsigned group, bool show)
{
	const DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, mesh) : nullptr;
	if (!dev) return;
	GROUPEDITSPEC ge = {};
	ge.flags = show ? GRPEDIT_DELUSERFLAG : GRPEDIT_ADDUSERFLAG, ge.UsrFlag = 0x2;
	oapiEditMeshGroup (dev, group, &ge);
}

void DgvSafety::Lay (UINT m, const VECTOR3 &at, const VECTOR3 &x, const VECTOR3 &y, const VECTOR3 &z, double s) { ship.SetMeshTransform (m, at, _M(x.x, y.x, z.x, x.y, y.y, z.y, x.z, y.z, z.z), s); }

void DgvSafety::Things (OBJHANDLE module)
{
	if (module != room || !drawn) ship.SetMeshVisibilityMode (panelMod, module ? MESHVIS_VC : MESHVIS_NEVER), leakShown = 0, taped = -1;
	room = module, drawn = true;
	if (!visual) return;
	if (!ship.GetDevMesh (visual, panels)) return;
	const bool power = ship.Host ().Active () && ship.Host ().Sys ().Elec ().LoadPowered ("avionics");
	unsigned want = 1u << 31;
	for (int i = 0; i < NFUSE; i++) want |= ((unsigned)Sw (FUSE_OF[i].control) & 3) << (2 * i);
	want |= (power ? 1u : 0) << 12 | (unsigned)spares << 13;
	if (want == look && lookAt == visual) return;
	look = want, lookAt = visual;
	for (int i = 0; i < NFUSE; i++) {
		const int s = (int)Sw (FUSE_OF[i].control);
		const bool good = power && s == osys::kFuseSound, bad = power && s == osys::kFuseBlown;
		for (unsigned g : dgvsafety::FUSE[i]) Group (panels, g, s != osys::kFusePulled);
		for (unsigned g : GOOD[i]) Group (panels, g, good);
		for (unsigned g : BAD[i]) Group (panels, g, bad);
		for (unsigned g : DARK[i]) Group (panels, g, !good && !bad);
	}
	for (int i = 0; i < NSPARE; i++) for (unsigned g : SPARE[i]) Group (panels, g, i < spares);
}

void DgvSafety::Hang (int i)
{
	person::Loose &q = mask[i];
	const bool pilot = i == NMASKS - 1;
	q.out = true, q.rests = false, q.spin = {(i & 1) ? 0.8 : -0.8, 0.4, 0};
	q.speed = V (pilot ? _V(0, -0.45, -0.35) : _V(0.05 * (i < 2 ? -1 : 1), -0.6, 0.05 * (i & 1 ? -1 : 1)));
	const double a = pilot ? PI : 0;                      // (its open side to the one who sits there)
	const double R[9] = {cos (a), 0, sin (a), 0, 1, 0, -sin (a), 0, cos (a)};
	std::copy (R, R + 9, q.pose.R);
	q.pose.t = q.hook - person::Apply ({{R[0], R[1], R[2], R[3], R[4], R[5], R[6], R[7], R[8]}, {}}, q.eye);
}

void DgvSafety::Hose (int i, const VECTOR3 &to, const VECTOR3 &side)
{
	const DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, hoseMesh[i]) : nullptr;
	const MESHHANDLE m = oapiLoadMeshGlobal ("DeltaGliderV\\loose_hose");
	const MESHGROUP *g = m ? oapiMeshGroup (m, 0) : nullptr;
	if (!dev || !g) return;
	const VECTOR3 from = W (mask[i].hook), d = to - from;
	const double l = length (d), slack = std::max (0.0, CORD[i] + 0.05 - l), sag = std::sqrt (0.375 * std::max (l, 0.02) * slack + 0.25 * slack * slack);   // (the bow of a cord longer than its way)
	const Vec w = loose.Around ().weight;
	const VECTOR3 bow = person::Len (w) > 0.5 ? unit (W (w)) : side, mid = from + d * 0.5 + bow * (sag * 1.33);
	auto at = [&](double s) { return from * ((1 - s) * (1 - s)) + mid * (2 * s * (1 - s)) + to * (s * s); };
	std::vector<NTVERTEX> v (g->Vtx, g->Vtx + g->nVtx);
	for (auto &q : v) {
		const double s = std::clamp (-(double)q.y, 0.0, 1.0);
		VECTOR3 t = at (std::min (1.0, s + 0.02)) - at (std::max (0.0, s - 0.02));
		t = length (t) > 1e-6 ? unit (t) : _V(0, -1, 0);
		const VECTOR3 a = unit (crossp (t, std::fabs (t.z) < 0.8 ? _V(0, 0, 1) : _V(1, 0, 0))), b = crossp (t, a), p = at (s) + a * q.x + b * q.z, n = unit (a * q.x + b * q.z + t * 1e-9);
		q.x = (float)p.x, q.y = (float)p.y, q.z = (float)p.z, q.nx = (float)n.x, q.ny = (float)n.y, q.nz = (float)n.z;
	}
	GROUPEDITSPEC ge = {};
	ge.flags = GRPEDIT_VTXCRD | GRPEDIT_VTXNML, ge.Vtx = v.data (), ge.nVtx = (DWORD)v.size ();
	oapiEditMeshGroup (dev, 0, &ge);
}

void DgvSafety::MasksStep (const person::Space &rooms, const Eye &eye, double own)
{
	const bool down = On ("mask_drop") && doors.At (MASKSL) > 0.55;
	if (down && !out) for (int i = 0; i < NMASKS; i++) Hang (i);
	out = down || (out && On ("mask_drop"));
	if (const int m = Mask (); m && !ship.Playback () && person::Len (V (eye.at) - MASK_HOOK[m - 1]) > HOSE) { Click (WORN); ship.Notice ("The mask's hose ends here: it has come off"); }
	const int worn = Mask ();
	for (int i = 0; i < NMASKS; i++) {
		const bool on = out && worn != i + 1, hose = out || worn == i + 1;
		ship.SetMeshVisibilityMode (maskMesh[i], on ? MESHVIS_VC : MESHVIS_NEVER), ship.SetMeshVisibilityMode (hoseMesh[i], hose ? MESHVIS_VC : MESHVIS_NEVER);
		person::Loose &q = mask[i];
		if (on) {
			// (the hose turns it: its open side comes round to the seats)
			const Vec z = {q.pose.R[2], q.pose.R[5], q.pose.R[8]};
			const Vec to = i == NMASKS - 1 ? Vec {-0.4, 0, 1} : Vec {0, 0, 1};
			q.spin = q.spin + person::Cross (z, to) * (1.5 * own);
			person::StepLoose (q, rooms, loose.Around (), own);
			const auto &R = q.pose.R;
			Lay (maskMesh[i], W (q.pose.t), _V(R[0], R[3], R[6]), _V(R[1], R[4], R[7]), _V(R[2], R[5], R[8]));
			Hose (i, W (person::Apply (q.pose, q.eye)), _V(i & 1 ? 0.8 : -0.8, 0, 0.6));
		} else if (hose) Hose (i, eye.at - eye.up * 0.20 + eye.dir * 0.04 + eye.right * 0.10, unit (eye.right + eye.up * -0.4));
	}
	ship.SetMeshVisibilityMode (rim, worn ? MESHVIS_VC : MESHVIS_NEVER);
	if (worn) {                                            // (as large in the view whatever its angle)
		const double d = 0.26, s = eye.ty * d * 0.85 / 0.115;
		Lay (rim, eye.at + eye.dir * d - eye.up * (eye.ty * d * 0.80), eye.right, eye.up, eye.dir, s);
	}
}

void DgvSafety::Jet (const person::Space &rooms, const Eye &eye, const VECTOR3 &aim, bool floats, double own)
{
	push = _V(0, 0, 0);
	if (!Extinguisher ()) spray = false;
	const bool on = spray && charge > 0;
	if (on) {
		charge = std::max (0.0, charge - own / SPRAY);
		if (charge <= 0) ship.Notice ("The extinguisher is empty: its bracket fills it in three minutes");
		if (floats) push = aim * (-0.20 * own);
		const person::Pose &p = loose.Thing (ext).pose;
		const VECTOR3 from = W (person::Apply (p, {0, 0.078, 0.128}));
		const double t = rooms.Ray (V (eye.at), V (aim), 4), far = t > 0 ? t : 4;
		const VECTOR3 to = eye.at + aim * far, way = to - from;
		const double l = std::max (0.05, length (way));
		for (emitMist += own * 80; emitMist >= 1; emitMist -= 1) {
			Puff q;
			q.grow = 0.30, q.look = (int)(Random () * 8), q.size = 0.024, q.life = std::min (0.50, l / 4.2 + 0.10), q.turn = Random () * PI2;
			q.v = way * (4.6 / l) + _V(Random () - 0.5, Random () - 0.5, Random () - 0.5) * 0.85, q.strong = 1.3, q.at = from + q.v * (own * Random ());
			if ((int)mist.size () < NQ[1]) mist.push_back (q);
		}
		const int f = Fire ();
		if (f && far < REACH && length (to - W (VENT[f - 1])) < 0.20 && !ship.Playback ()) {
			if (Open (FIRE_DOOR[f - 1]) < 0.5) { if (!told) told = true, ship.Notice ("The mist does not reach it: open the access panel"); }
			else if ((quench += own) > QUENCH) Out (), ship.Notice ("The fire is out. Its fuse has blown: change it when the smoke has cleared");
		}
	}
	if (!on) quench = std::max (0.0, quench - own * 0.5);
}

void DgvSafety::Clouds (const person::Space &rooms, const Eye &eye, double own)
{
	const bool module = room && eye.at.z < 2.9;
	const double dense = std::min (1.5, Smoke (module)), wt = person::Len (loose.Around ().weight);
	const VECTOR3 up = wt > 0.5 ? unit (W (loose.Around ().weight) * -1.0) : _V(0, 0, 0);
	const int f = Fire ();
	const double burns = level * (f ? Feed () : 0);
	auto age = [&](std::vector<Puff> &l, double drag, const VECTOR3 &lift) {
		for (size_t i = 0; i < l.size ();) {
			Puff &q = l[i];
			q.age += own, q.at += q.v * own, q.v = q.v * std::exp (-drag * own) + lift * own, q.size += q.grow * own;
			if (q.age >= q.life) l.erase (l.begin () + i);
			else i++;
		}
	};
	age (smoke, 0.35, up * 0.22), age (haze, 0.0, _V(0, 0, 0)), age (mist, 3.2, up * -1.0);
	if (f) {                                               // out of the louvres, or the open panel
		const VECTOR3 v = W (VENT[f - 1]);
		for (emit += own * (0.8 + 3.0 * burns) * (burns > 0); emit >= 1; emit -= 1) {
			Puff q;
			const double wide = f == 1 ? 0.14 : f == 2 ? 0.05 : 0.11;
			q.at = v + _V((Random () - 0.5) * wide, (Random () - 0.5) * 0.05, 0.01), q.v = _V((Random () - 0.5) * 0.20, (Random () - 0.5) * 0.20, 0.10 + 0.20 * Random ());
			q.life = 4.0 + 2.0 * Random (), q.grow = 0.050, q.size = 0.045 + 0.03 * Random (), q.strong = 0.5 + 0.6 * burns, q.look = (int)(Random () * 8), q.turn = Random () * PI2;
			if ((int)smoke.size () < 17) smoke.push_back (q);
		}
	}
	if (dense > 0.008 && haze.size () < 10 && Random () < own * 6) {   // it hangs in the room
		Puff q;
		const double a = Random () * PI2, h = Random () * 2 - 1, c = std::sqrt (1 - h * h), d = 0.6 + 1.3 * Random ();
		const VECTOR3 way = _V(c * sin (a), h * 0.7, c * cos (a));
		const double t = rooms.Ray (V (eye.at), V (unit (way)), d + 0.2);
		q.at = eye.at + unit (way) * (t > 0 ? t * 0.8 : d), q.v = _V(Random () - 0.5, (Random () - 0.5) * 0.4, Random () - 0.5) * 0.10;
		q.life = 7 + 4 * Random (), q.size = 0.20 + 0.15 * Random (), q.look = (int)(Random () * 8), q.turn = Random () * PI2, q.strong = std::min (0.55, 1.6 * dense);
		haze.push_back (q);
	}
	if (const int l = (int)Sw ("leak"); l && l == leakShown && length (eye.at - leakAt) < 3) {   // dust and moisture drawn to the hole
		for (emitLeak += own * 5; emitLeak >= 1; emitLeak -= 1) {
			const VECTOR3 a = unit (crossp (leakN, std::fabs (leakN.y) < 0.8 ? _V(0, 1, 0) : _V(1, 0, 0))), b = crossp (leakN, a);
			const double w = Random () * PI2, r = 0.05 + 0.09 * Random ();
			Puff q;
			const VECTOR3 from = leakN * (0.05 + 0.10 * Random ()) + a * (r * cos (w)) + b * (r * sin (w));
			q.at = leakAt + from, q.life = 0.9, q.v = from * (-1.0 / q.life) * 3.05, q.size = 0.005, q.strong = 0.6, q.look = (int)(Random () * 8);   // (the drag: it arrives as it ends)
			if ((int)mist.size () < NQ[1]) mist.push_back (q);
		}
	}
	const bool any = dense > 0.003 || !smoke.empty () || !haze.empty () || !mist.empty () || burns > 0;
	if (any != cloudy) ship.SetMeshVisibilityMode (clouds, (cloudy = any) ? MESHVIS_VC : MESHVIS_NEVER);
	const bool open = f && Open (FIRE_DOOR[f - 1]) > 0.25;
	flicker += (Random () - 0.5 - flicker * 0.3) * std::min (1.0, own * 18);
	flame->Activate (burns > 0.05);
	if (burns > 0.05) flame->SetPosition (W (VENT[f - 1]) + _V(0, 0, open ? 0.05 : 0.02)), flame->SetIntensity (burns * (open ? 1 : 0.22) * std::clamp (0.85 + flicker, 0.4, 1.3));
	if (!any) return;
	std::vector<Puff> s = haze;
	s.insert (s.end (), smoke.begin (), smoke.end ());
	Billboards (G_SMOKE, 0, s, eye, 1 - std::exp (-3.2 * dense)), Billboards (G_MIST, 1, mist, eye, 0);
	std::vector<Puff> fire;
	if (open && burns > 0.03) for (int i = 0; i < NQ[2]; i++) {   // tongues with weight; without, pale round flames
		Puff q;
		const double wide = f == 1 ? 0.045 : f == 2 ? 0.022 : 0.035, beat = 1 + 0.18 * sin (now * (11 + 2.3 * i) + i * 1.9) + 0.12 * flicker;
		q.at = W (VENT[f - 1]) + _V((i - 1.5) * wide, 0.012 * sin (i * 2.2), -0.022 + 0.004 * i), q.size = (wt > 0.5 ? 0.050 : 0.075) * std::sqrt (burns) * beat * (0.75 + 0.5 * std::fabs (sin (i * 2.7 + 1))), q.look = i, q.life = 0;   // (life 0: a flame)
		if (wt > 0.5) q.at += up * q.size * 0.8, q.v = up; else q.v = _V(0, 0, 0);
		fire.push_back (q);
	}
	Billboards (G_FLAME, 2, fire, eye, 0);
}

// The quads of a group, laid out facing the eye, the farthest first. A corner's number and its quad's are in where the mesh
// file has it (dgvp_smoke.msh)
void DgvSafety::Billboards (unsigned group, int kind, std::vector<Puff> &p, const Eye &eye, double veil)
{
	const DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, clouds) : nullptr;
	const MESHHANDLE m = oapiLoadMeshGlobal ("DeltaGliderV\\dgvp_smoke");
	const MESHGROUP *g = m ? oapiMeshGroup (m, group) : nullptr;
	if (!dev || !g) return;
	std::sort (p.begin (), p.end (), [&](const Puff &a, const Puff &b) { return dotp (a.at - eye.at, eye.dir) > dotp (b.at - eye.at, eye.dir); });
	std::vector<NTVERTEX> v (g->Vtx, g->Vtx + g->nVtx);
	const int n = NQ[kind];
	for (auto &q : v) {
		const int i = (int)std::lround ((q.x + 1.75) / 0.125), right = q.y > 0.5, low = q.z > 4;
		VECTOR3 at = eye.at - eye.dir, x = {0, 0, 0}, y = {0, 0, 0};   // (not used: nothing, behind the eye)
		double u0 = 0, v0 = 0, du = 1.0 / 8, dv = 1.0 / 2;
		if (veil > 0.02 && i == n - 1) {                     // the last: over the whole view
			const double d = 0.24;
			at = eye.at + eye.dir * d, x = eye.right * (eye.tx * d * 1.1), y = eye.up * (eye.ty * d * 1.1);
			u0 = std::clamp ((int)std::lround (veil / 0.55 * 8) - 1, 0, 7) / 8.0, v0 = 0.5;
			u0 += 0.03, v0 += 0.1, du = 0.06, dv = 0.3;
		} else if (i < (int)p.size ()) {
			const Puff &k = p[i];
			at = k.at;
			const VECTOR3 to = at - eye.at;
			const double d = std::max (0.01, length (to));
			if (kind == 2) {
				const bool tongue = length (k.v) > 0.5;
				y = tongue ? k.v : eye.up, x = unit (crossp (y, to / d)) * k.size * (tongue ? 0.75 : 1), y = y * k.size * (tongue ? 1.35 : 1);
				u0 = k.look % 4 / 4.0, v0 = tongue ? 0 : 0.5, du = 0.25;
			} else {
				const double c = cos (k.turn), s = sin (k.turn);
				const VECTOR3 a = unit (crossp (_V(0, 1, 0) + eye.right * 1e-6, to / d)), b = crossp (to / d, a);
				x = (a * c + b * s) * k.size, y = (b * c - a * s) * k.size;
				const double t = k.age / k.life, near_ = kind == 1 ? std::clamp ((d - 0.15) / 0.15, 0.0, 1.0) : std::clamp ((d - 0.25) / 0.35, 0.0, 1.0);   // (it fades before it is in the eye)
				const double strong = k.strong * std::min (1.0, t * 5) * Fall (std::min (1.0, (1 - t) * 1.6)) * near_;
				const int step = (int)std::lround (strong * 8) - 1;
				if (step < 0) x = y = _V(0, 0, 0);
				else u0 = std::min (step, 7) / 8.0;
				u0 += 0.002, du -= 0.004, dv = 0.496, v0 = 0.002;
			}
		}
		const VECTOR3 c = at + x * (right ? 1.0 : -1.0) + y * (low ? -1.0 : 1.0), nn = unit (_V(0, 0.7, 0) - eye.dir);
		q.x = (float)c.x, q.y = (float)c.y, q.z = (float)c.z, q.nx = (float)nn.x, q.ny = (float)nn.y, q.nz = (float)nn.z;
		q.tu = (float)(u0 + (right ? du : 0)), q.tv = (float)(v0 + (low ? dv : 0));
	}
	GROUPEDITSPEC ge = {};
	ge.flags = GRPEDIT_VTXCRD | GRPEDIT_VTXNML | GRPEDIT_VTXTEX, ge.Vtx = v.data (), ge.nVtx = (DWORD)v.size ();
	oapiEditMeshGroup (dev, group, &ge);
}

void DgvSafety::Loop (int &h, const char *file, double loud, double pan)
{
	if (loud > 1e-5 && !h) h = oapiAudioPlayOn (AUDIO_BUS_COCKPIT, file, loud, true);
	else if (loud > 1e-5) oapiAudioSet (h, loud, -1);
	else if (h) oapiAudioStop (h), h = 0;
	if (h) oapiAudioPan (h, pan);
}

void DgvSafety::Sounds (const Eye &eye, double own)
{
	const double air = ship.Host ().Active () ? std::clamp (ship.Host ().Sys ().Air ().Pressure ("cabin") / 101325.0, 0.0, 1.2) : 0;
	auto from = [&](const VECTOR3 &at, double pa, double &pan) { const VECTOR3 d = at - eye.at; const double l = std::max (0.12, length (d)); pan = 0.8 * dotp (d / l, eye.right); return pa / l * air * ONE_PA; };
	double pan = 0, loud = 0;
	const int l = (int)Sw ("leak");
	if (l && l == leakShown) loud = from (leakAt, 0.020, pan);   // (20 mPa at a metre, 60 dB: over the fans, by ear it can be found)
	Loop (hiss, "Sound/Generated/hiss_out.flac", loud, pan);
	const int f = Fire ();
	loud = 0;
	if (f && level > 0.1) loud = from (W (VENT[f - 1]), 0.012 * level * (Open (FIRE_DOOR[f - 1]) > 0.3 ? 1 : 0.4), pan);
	Loop (crackle, "Sound/Generated/fire.flac", loud, pan);
	jetNow += std::min (1.0, own / 0.06) * ((spray && charge > 0 ? 0.20 : 0) - jetNow);
	Loop (jet, "Sound/Generated/hiss_in.flac", jetNow * air * ONE_PA, 0.2);
	Loop (breath, "Sound/Cabin/mask_breath.flac", Mask () ? 0.035 * ONE_PA : 0, 0);
}

void DgvSafety::Step (const person::Space &rooms, const Eye &eye, const VECTOR3 &aim, OBJHANDLE module, bool floats, double own)
{
	now += own, head = eye.at;
	Things (module);
	const int l = (int)Sw ("leak"), p = (int)Sw ("patched") & (module ? 15 : 7);
	if (l != leakShown) {
		leakShown = l && Site (rooms, l - 1, leakAt, leakN) ? l : 0;
		ship.SetMeshVisibilityMode (hole, leakShown ? MESHVIS_VC : MESHVIS_NEVER);
		auto lay = [&](UINT m) { const VECTOR3 x = unit (crossp (leakN, std::fabs (leakN.y) < 0.8 ? _V(0, 1, 0) : _V(0, 0, 1))); Lay (m, leakAt + leakN * 0.0008, x, crossp (leakN, x), leakN); };
		if (leakShown) lay (hole);
	}
	if (p != taped) {
		taped = p;
		for (int i = 0; i < 4; i++) {
			VECTOR3 at, n;
			const bool on = (p >> i & 1) && Site (rooms, i, at, n);
			ship.SetMeshVisibilityMode (patchMesh[i], on ? MESHVIS_VC : MESHVIS_NEVER);
			if (!on) continue;
			const VECTOR3 x = unit (crossp (n, std::fabs (n.y) < 0.8 ? _V(0, 1, 0) : _V(0, 0, 1)));
			Lay (patchMesh[i], at + n * 0.0008, x, crossp (n, x), n);
		}
	}
	MasksStep (rooms, eye, own);
	Jet (rooms, eye, aim, floats, own);
	Clouds (rooms, eye, own);
	Sounds (eye, own);
}

// ==============================================================
// The display's page, the scenario

void DgvSafety::Draw (DgvDraw &d) const
{
	typedef DgvDraw D;
	const double x = 24, r = d.W - 24;
	auto row = [&](double y, const char *a, const std::string &v, DWORD col) { d.Text (x, y, a, 22, D::GREY, -1, false), d.Text (r, y, v, 22, col, 1); };
	char b[96];
	row (84, "Cabin faults", Simulated () ? "SIMULATED" : "off", Simulated () ? D::AMBER : D::WHITE);
	d.Line (x, 104, r, 104, D::RGB_ (60, 70, 64), 1.2);
	const int f = Fire (), l = (int)Sw ("leak");
	const double s = std::max (Smoke (false), On ("module") ? Smoke (true) : 0);
	std::snprintf (b, sizeof b, s > 0.12 ? "DENSE" : s > 0.03 ? "SMOKE" : s > 0.004 ? "traces" : "clear");
	row (138, "Cabin air", b, s > 0.12 ? D::RED : s > 0.03 ? D::AMBER : D::GREEN);
	row (172, "Heat behind", f ? FIRE_PLACE[f - 1] : "no panel", f ? D::RED : D::GREEN);
	row (206, "Air loss", l ? SITE[l - 1].place : "none", l ? D::AMBER : D::GREEN);
	std::string blown;
	for (auto &q : FUSE_OF) if (const int v = (int)Sw (q.control); v != osys::kFuseSound) blown += (blown.empty () ? "" : ", ") + std::string (q.what) + (v == osys::kFusePulled ? " (pulled)" : "");
	row (240, "Fuses", blown.empty () ? "all sound" : blown, blown.empty () ? D::GREEN : D::AMBER);
	row (274, "Spare fuses", std::to_string (spares), spares ? D::GREEN : D::AMBER);
	std::snprintf (b, sizeof b, "%.0f %%%s", charge * 100, loose.Out (ext) ? ", out of its bracket" : "");
	row (308, "Extinguisher", b, charge > 0.3 ? D::GREEN : D::AMBER);
	row (342, "Oxygen masks", Worn () ? "ON" : On ("mask_drop") ? "down" : "stowed", Worn () ? D::GREEN : D::WHITE);
	d.Line (x, 362, r, 362, D::RGB_ (60, 70, 64), 1.2);
	const char *a = "Nothing to do.", *c = "";
	if (f && s > 0.03) a = "Mask on. Pull the fuse, or open the panel", c = "and spray the fire (right of the airlock).";
	else if (f) a = "Pull the fuse, or open the panel and spray", c = "(extinguisher: right of the airlock).";
	else if (l) a = "Take the tape from the rack, go by the hiss,", c = "tape over the hole.";
	else if (!blown.empty ()) a = "Change or put back the fuse: the panel over", c = "the airlock's door.";
	else if (s > 0.03) a = "The scrubber clears the smoke: keep it running.";
	d.Text (x, 396, a, 21, D::WHITE, -1, false), d.Text (x, 424, c, 21, D::WHITE, -1, false);
}

bool DgvSafety::Get (const std::string &n, double &v) const
{
	if (n == "fire") v = Fire ();
	else if (n == "fire_level") v = level;
	else if (n == "leak") v = Sw ("leak");
	else if (n == "charge") v = charge;
	else if (n == "spares") v = spares;
	else if (n == "wait") v = wait;
	else if (n == "smoke") v = Smoke (false);
	else if (n == "smoke_mod") v = Smoke (true);
	else if (n == "mask") v = Mask ();
	else if (n == "masks_out") v = out;
	else if (n == "hole_x" || n == "hole_y" || n == "hole_z") v = n[5] == 'x' ? leakAt.x : n[5] == 'y' ? leakAt.y : leakAt.z;
	else if (n.size () == 7 && !n.compare (0, 4, "mask") && n[4] >= '1' && n[4] <= '5' && n[5] == ':') { const VECTOR3 p = MaskPlace (n[4] - '1'); v = n[6] == 'x' ? p.x : n[6] == 'y' ? p.y : p.z; }
	else {
		for (int i = 0; i < NMOVE; i++) if (n == MOVE[i].id) { v = Open (i); return true; }
		return false;
	}
	return true;
}

bool DgvSafety::Set (const std::string &n, double v)
{
	if (n == "fault") return Fault ((int)v);
	if (n == "seed") { seed = (unsigned)v | 1; return true; }
	if (n == "wait") { wait = v; return true; }
	if (n == "spray") { Spray (v != 0); return true; }
	for (int i = 0; i < NMOVE; i++) if (n == MOVE[i].id) { if ((Open (i) > 0.5) != (v > 0.5)) Click (i == MASKSL || i == MASKSR || i == MASKP ? (int)BOXES : i); return true; }
	return false;
}

void DgvSafety::Save (FILEHANDLE scn) const
{
	doors.Save (scn), modDoor.Save (scn);
	if (charge >= 1 && spares == SPARE_FUSES && !seed && level <= 0) return;
	char b[128];
	std::snprintf (b, sizeof b, "%.4f %d %u %.1f %.4f %.1f %d", charge, spares, seed, wait, level, burning, dropped);
	oapiWriteScenario_string (scn, (char*)"SAFETY", b);
}

bool DgvSafety::ParseLine (const char *s)
{
	if (doors.ParseLine (s) || modDoor.ParseLine (s)) return true;
	double c, w, l, t;
	int n, d;
	unsigned r;
	if (std::sscanf (s, " SAFETY %lf %d %u %lf %lf %lf %d", &c, &n, &r, &w, &l, &t, &d) != 7) return false;
	if (std::isfinite (c) && std::isfinite (w) && std::isfinite (l) && std::isfinite (t)) charge = std::clamp (c, 0.0, 1.0), spares = std::clamp (n, 0, SPARE_FUSES), seed = r, wait = w, level = std::clamp (l, 0.0, 1.0), burning = std::max (0.0, t), dropped = d != 0;
	return true;
}
