#include "DgvKnee.h"
#include "DeltaGliderV.h"
#include "DgvSafety.h"
#include "DgvFit.h"
#include "DgvLoose.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace dgvfit;

namespace {
// where the board is stowed and where it is read: its middle, the way it is looked at (yaw to the right, pitch up)
const VECTOR3 STOWED = {-0.425, 0.360, 5.700}, OUT = {-0.302, 0.898, 6.041}, BASE = {-0.410, 0.470, 5.800};   // (BASE: the arm's foot, on the seat)
const double YAW[2] = {-90 * RAD, -46 * RAD}, PITCH[2] = {0, -33 * RAD};
const int TW = 800, TH = 1110;                              // the page's texture
const double SCALE = 2, ROW0 = 74, ROW = 35, FOOT = 507;    // the page in units of two texels: 400 x 555
const DWORD CREAM = DgvDraw::RGB_ (236, 231, 214), INK = DgvDraw::RGB_ (30, 32, 38), FAINT = DgvDraw::RGB_ (104, 101, 92), DONE = DgvDraw::RGB_ (20, 104, 58), NEXT = DgvDraw::RGB_ (247, 212, 130);
MATRIX3 Axes (const VECTOR3 &x, const VECTOR3 &y, const VECTOR3 &z) { return _M(x.x, y.x, z.x, x.y, y.y, z.y, x.z, y.z, z.z); }
}

DgvKnee::DgvKnee (DeltaGliderV &s, const DgvFit &f, const DgvLoose &l) : ship (s), fit (f), loose (l)
{
	using V = DeltaGliderV;
	auto sw = [this](const char *c) { return ship.Host ().Active () && ship.Host ().Sys ().Control (c) != 0; };
	auto on = [sw](std::vector<const char*> c) { return [sw, c] { for (const char *i : c) if (!sw (i)) return false; return true; }; };
	auto off = [sw](std::vector<const char*> c) { return [sw, c] { for (const char *i : c) if (sw (i)) return false; return true; }; };
	auto shut = [this](int d) { return [this, d] { return ship.door[d].pos <= 0; }; };
	auto wide = [this](int d) { return [this, d] { return ship.door[d].pos >= 1; }; };
	auto rx = [this] { if (!ship.Host ().Active ()) return false; auto &e = ship.Host ().Sys ().Elec (); return e.ReactorState ("rx1") == osys::Electrical::RxState::On && e.ReactorState ("rx2") == osys::Electrical::RxState::On; };
	auto air = [this](const char *room) { return ship.Host ().Active () ? ship.Host ().Sys ().Air ().Pressure (room) : 0.0; };
	auto stowed = [this] { for (int i = 0; i + 1 < loose.Count (); i++) if (loose.Out (i)) return false; return true; };
	auto docked = [this] { return ship.DockCount () && ship.DockingStatus (0); };
	auto rcs = [this](int m) { return [this, m] { return ship.GetAttitudeMode () == m; }; };
	auto fins = [this](bool a) { return [this, a] { return (ship.GetADCtrlMode () != 0) == a; }; };
	auto idle = [this] { return ship.GetThrusterGroupLevel (THGROUP_MAIN) <= 0 && ship.GetThrusterGroupLevel (THGROUP_HOVER) <= 0 && ship.GetThrusterGroupLevel (THGROUP_RETRO) <= 0; };
	auto quiet = [this] { if (!ship.Host ().Active ()) return false; for (auto &a : ship.Host ().Sys ().Warn ().Active ()) if (a.level == osys::AlertLevel::Warning) return false; return true; };
	auto view = [this] { double s, most = 0; for (const char *n : {"shade:L2", "shade:M", "shade:R2"}) if (fit.Get (n, s)) most = std::max (most, s); return most <= 0; };
	auto ground = [this] { return ship.GroundContact (); };
	auto fuses = [this] { for (const char *f : {"fuse_lamps", "fuse_fan", "fuse_heater", "fuse_gas", "fuse_module", "fuse_display"}) if (ship.Host ().Active () && ship.Host ().Sys ().Control (f) != osys::kFuseSound) return false; return true; };
	const std::function<bool ()> hand;                      // (none: the pilot's)
	list = {
		{"BEFORE START", {{"Battery", "ON", on ({"bat"})}, {"Bus ties", "CLOSED", on ({"tie_ab", "tie_a_ess", "tie_b_ess"})}, {"Avionics, HUD, displays", "ON", on ({"avionics", "hud", "mfd_l", "mfd_r"})},
			{"O2 regulator, scrubber", "ON", on ({"o2_reg", "scrubber"})}, {"Cabin pump, heater", "ON", on ({"cab_pump", "cabin_heater"})}, {"Reactor pump", "ON", on ({"rx_pump"})},
			{"Reactors 1 and 2", "RUNNING", rx}, {"Engine and RCS valves", "OPEN", on ({"main_valves", "aux_valves", "rcs_valves"})}, {"Hydraulic pump", "ON", on ({"hydraulics"})}, {"Seat, harness", "ADJUSTED", hand}}},
		{"BEFORE TAKE-OFF", {{"Warnings", "NONE", quiet}, {"Nose cone", "CLOSED", shut (V::NOSE)}, {"Top hatch, bay doors", "CLOSED", [this] { return ship.door[V::HATCH].pos <= 0 && ship.door[V::BAY].pos <= 0; }},
			{"Radiator", "STOWED", shut (V::RADIATOR)}, {"Airbrake", "IN", shut (V::BRAKE)}, {"Control surfaces", "ON", fins (true)}, {"Navigation lights, strobe", "ON", on ({"lights", "lt_strobe"})},
			{"Loose items", "STOWED", stowed}, {"Windscreen shades", "UP", view}, {"Elevator trim", "SET", hand}, {"Passengers", "SEATED", hand}, {"Parking brake", "RELEASED", off ({"park_brk"})}}},
		{"AFTER TAKE-OFF", {{"Climb", "POSITIVE", [this] { VECTOR3 v; return !ship.GroundContact () && ship.GetAirspeedVector (FRAME_HORIZON, v) && v.y > 3; }, true}, {"Landing gear", "UP", shut (V::GEAR)},
			{"Landing light", "OFF", off ({"lt_land"})}, {"Airbrake", "IN", shut (V::BRAKE)}, {"Retro doors", "CLOSED", shut (V::RCOVER)}, {"Cabin pressure", "STEADY", [air] { return air ("cabin") > 70e3; }},
			{"RCS, above 40 km", "ROTATION", rcs (1)}, {"Apoapsis", "CHECKED", hand}}},
		{"ORBIT", {{"Engines", "IDLE", idle}, {"Periapsis", "ABOVE 100 KM", [this] { double pe; const OBJHANDLE b = ship.GetPeDist (pe); return b && pe - oapiGetSize (b) > 100e3; }}, {"Control surfaces", "OFF", fins (false)},
			{"Radiator", "DEPLOYED", wide (V::RADIATOR)}, {"Warnings", "NONE", quiet}, {"Strobe", "OFF", off ({"lt_strobe"})}, {"Window shades", "AS REQUIRED", hand}, {"Propellant, stores", "CHECKED", hand}}},
		{"DOCKING", {{"Target, port", "SELECTED", hand}, {"Nose cone", "OPEN", wide (V::NOSE)}, {"HUD", "DOCKING", [] { return oapiGetHUDMode () == HUD_DOCKING; }}, {"Docking light", "ON", on ({"lt_dock"})},
			{"Engines", "IDLE", idle}, {"RCS", "LINEAR", rcs (2)}, {"Closing below 0.2 m/s", "CHECKED", hand}, {"Capture", "DOCKED", docked, true}, {"RCS", "OFF", rcs (0)}, {"Pressure beyond hatch", "CHECKED", hand}}},
		{"UNDOCKING", {{"Everyone", "ABOARD", hand}, {"Inner hatch", "CLOSED", [this] { return ship.NoseHatch (osys::Airlock::INNER) <= 0; }}, {"Outer hatch", "CLOSED", [this] { return ship.NoseHatch (osys::Airlock::OUTER) <= 0; }},
			{"Reactors 1 and 2", "RUNNING", rx}, {"Docking light", "ON", on ({"lt_dock"})}, {"RCS", "LINEAR", rcs (2)}, {"Port", "RELEASED", [docked] { return !docked (); }, true}, {"Clear by 50 m", "CHECKED", hand}, {"Nose cone", "CLOSED", shut (V::NOSE)}}},
		{"BEFORE ENTRY", {{"Loose items", "STOWED", stowed}, {"Nose cone", "CLOSED", shut (V::NOSE)}, {"Top hatch, bay doors", "CLOSED", [this] { return ship.door[V::HATCH].pos <= 0 && ship.door[V::BAY].pos <= 0; }},
			{"Radiator", "STOWED", shut (V::RADIATOR)}, {"Retro doors", "CLOSED", shut (V::RCOVER)}, {"Landing gear", "UP", shut (V::GEAR)}, {"Control surfaces", "ON", fins (true)}, {"RCS", "ROTATION", rcs (1)},
			{"Windscreen shades", "UP", view}, {"Nose 35 to 40 deg up", "SET", hand}}},
		{"LANDING", {{"HUD", "SURFACE", [] { return oapiGetHUDMode () == HUD_SURFACE; }}, {"Loose items", "STOWED", stowed}, {"Windscreen shades", "UP", view}, {"Landing light", "ON", on ({"lt_land"})},
			{"Speed", "BELOW 160 M/S", [this] { return ship.GetAirspeed () < 160; }}, {"Runway", "IN SIGHT", hand}, {"Landing gear", "DOWN", wide (V::GEAR)}, {"Touchdown", "ON THE GROUND", ground, true},
			{"Airbrake", "OUT", wide (V::BRAKE), true}, {"Wheel brakes", "STOPPED", [this] { return ship.GroundContact () && ship.GetGroundspeed () < 0.5; }, true}}},
		{"AFTER LANDING", {{"Throttles", "CLOSED", idle}, {"Parking brake", "SET", on ({"park_brk"})}, {"Airbrake", "IN", shut (V::BRAKE)}, {"Retro doors", "CLOSED", shut (V::RCOVER)}, {"Landing light, strobe", "OFF", off ({"lt_land", "lt_strobe"})},
			{"RCS", "OFF", rcs (0)}, {"Control surfaces", "OFF", fins (false)}, {"Reactors 1 and 2", "OFF", off ({"rx1", "rx2"})}, {"Outside air", "CHECKED", hand}, {"Top hatch", "AS REQUIRED", hand}}},
		{"SPACEWALK BY THE NOSE", {{"Suit", "ON, SEALED", hand}, {"RCS", "OFF", rcs (0)}, {"Inner hatch behind you", "CLOSED", [this] { return ship.NoseHatch (osys::Airlock::INNER) <= 0; }}, {"Nose cone", "OPEN", wide (V::NOSE)},
			{"Nose airlock", "VENTED", [air] { return air ("nose") < 1e3; }, true}, {"Outer hatch", "OPEN", [this] { return ship.NoseHatch (osys::Airlock::OUTER) >= 1; }, true}, {"Tether", "CLIPPED ON", hand},
			{"Back in: outer hatch", "CLOSED", [this] { return ship.NoseHatch (osys::Airlock::OUTER) <= 0; }}, {"Nose airlock", "PRESSURISED", [air] { return air ("nose") > 70e3; }}}},
		{"SMOKE OR FIRE", {{"Oxygen masks", "ON", on ({"masks"})}, {"The smoke's panel", "FOUND", hand}, {"Its fuse", "PULLED", hand}, {"Extinguisher", "IN HAND", [this] { return ship.Safety ().Extinguisher (); }, true}, {"Access panel", "OPEN", hand},
			{"Fire", "OUT", off ({"fire_at"})}, {"Scrubber", "ON", on ({"scrubber"})}, {"Cabin air", "CLEAR", [this] { double s = 1; return ship.Safety ().Get ("smoke", s) && s < 0.03; }}, {"Fuses", "ALL SOUND", fuses}, {"Extinguisher", "STOWED", [this] { return !loose.Out (loose.Find ("ext")); }}, {"Oxygen masks", "STOWED", off ({"mask_drop"})}}},
		{"CABIN LEAK", {{"Oxygen masks", "ON", on ({"masks"})}, {"O2 regulator", "ON", on ({"o2_reg"})}, {"Tape", "IN HAND", [this] { return loose.Held () == loose.Find ("tape"); }, true}, {"The hiss", "FOUND", hand}, {"Hole", "TAPED OVER", off ({"leak"})},
			{"Cabin pressure", "STEADY", [air] { return air ("cabin") > 70e3; }}, {"Oxygen masks", "STOWED", off ({"mask_drop"})}}},
		{"FUSES", {{"Fuse panel, over the airlock", "OPEN", [this] { return ship.Safety ().Open (0) > 0.9; }, true}, {"Red lamps", "FOUND", hand}, {"Fuses", "ALL SOUND", fuses}, {"Spare fuses", "TWO OR MORE", [this] { double n = 0; return ship.Safety ().Get ("spares", n) && n >= 2; }},
			{"Fuse panel", "CLOSED", [this] { return ship.Safety ().Open (0) <= 0; }}}},
	};
}

DgvKnee::~DgvKnee () { if (page) oapiDestroySurface (page); }

void DgvKnee::Create ()
{
	auto add = [&](const char *name) { const UINT m = ship.AddMesh (oapiLoadMeshGlobal (name)); ship.SetMeshVisibilityMode (m, MESHVIS_NEVER); return m; };
	mesh = add ("DeltaGliderV\\dgvp_knee");
	for (UINT &l : link) l = add ("DeltaGliderV\\dgvp_knee_arm");
}

int DgvKnee::Fitting () const
{
	enum { START, TAKEOFF, CLIMB, ORBIT, DOCK, UNDOCK, ENTRY, LANDING, AFTER };
	auto done = [&](int l) { for (int i = 0; i < (int)list[l].items.size (); i++) if (list[l].items[i].ship && !Done (list[l], i)) return false; return true; };
	if (ship.DockCount () && ship.DockingStatus (0)) return UNDOCK;
	if (ship.GroundContact ()) return ship.MissionTime () > 0 ? AFTER : done (START) ? TAKEOFF : START;
	double pe = 0;
	const OBJHANDLE body = ship.GetPeDist (pe);
	const double alt = ship.GetAltitude ();
	VECTOR3 v = {0, 0, 0};
	ship.GetAirspeedVector (FRAME_HORIZON, v);
	if (body && pe - oapiGetSize (body) > 80e3) {
		for (DWORD i = 0; i < oapiGetVesselCount (); i++) {  // (another ship near by, with a port)
			const OBJHANDLE o = oapiGetVesselByIndex (i);
			VECTOR3 r;
			if (o == ship.GetHandle () || !oapiGetVesselInterface (o)->DockCount () || oapiGetVesselInterface (o)->GetAttachmentStatus (oapiGetVesselInterface (o)->GetAttachmentHandle (true, 0))) continue;
			oapiGetRelativePos (o, ship.GetHandle (), &r);
			if (length (r) < 10e3) return DOCK;
		}
		return ORBIT;
	}
	return v.y > 0 ? CLIMB : alt < 30e3 ? LANDING : ENTRY;
}

void DgvKnee::Toggle ()
{
	open = !open;
	if (open) {
		const int f = Fitting ();
		int n = 0;
		for (size_t i = 0; i < list[f].items.size (); i++) n += Done (list[f], (int)i);
		if (f != at && n == (int)list[f].items.size ()) list[f].ticks = 0;   // (worked through on an earlier flight: anew)
		at = f;
	}
	oapiAudioClick (1);
}

void DgvKnee::Show (How h, const VECTOR3 &e, const VECTOR3 &r, const VECTOR3 &u, const VECTOR3 &d)
{
	if (h != how) {
		if (h == PAGE || how == PAGE) out = open ? 1 : 0;
		how = h;
	}
	eye = e, right = r, up = u, dir = d;
}

void DgvKnee::Step (double dt)
{
	const double goal = open ? 1 : 0;
	out = how == PAGE ? goal : out + std::clamp (goal - out, -dt / 0.9, dt / 0.9);
	const bool see = how == ARM || (how == PAGE && open);
	ship.SetMeshVisibilityMode (mesh, see ? MESHVIS_VC : MESHVIS_NEVER);
	for (UINT l : link) ship.SetMeshVisibilityMode (l, how == ARM ? MESHVIS_VC : MESHVIS_NEVER);
	for (List &l : list) if (&l == &list[at]) for (size_t i = 0; i < l.items.size (); i++) if (l.items[i].once && open && l.items[i].ship ()) l.ticks |= 1u << i;
	if (!see) return;
	if (how == PAGE) {                                       // at the lower left of the view
		pos = eye + dir * 0.55 - right * 0.235 - up * 0.045;
		X = right, Y = up, Z = dir;
	} else {
		const double s = out * out * (3 - 2 * out), a = YAW[0] + (YAW[1] - YAW[0]) * s, b = PITCH[0] + (PITCH[1] - PITCH[0]) * s;
		pos = STOWED + (OUT - STOWED) * s + _V(-0.05, 0.05, 0.03) * (4 * s * (1 - s)) + fit.SeatShift ();
		X = _V(cos (a), 0, -sin (a)), Z = _V(sin (a) * cos (b), sin (b), cos (a) * cos (b)), Y = crossp (Z, X);
		// the arm: two links from the seat to the board's back, the elbow outboard and down
		const VECTOR3 foot = BASE + fit.SeatShift (), tip = pos + Z * KNEE_BACK, way = tip - foot;
		const double d = std::clamp (length (way), 0.02, 2 * KNEE_LINK - 1e-4), h = std::sqrt (KNEE_LINK * KNEE_LINK - d * d / 4);
		const VECTOR3 w = way / std::max (1e-6, length (way));
		VECTOR3 side = _V(-1, -0.4, 0.5);
		side = unit (side - w * dotp (side, w));
		const VECTOR3 elbow = foot + way * 0.5 + side * h, from[2] = {foot, elbow}, to[2] = {elbow, tip};
		for (int i = 0; i < 2; i++) {
			const VECTOR3 z = unit (to[i] - from[i]), x = unit (crossp (_V(0.3, 1, 0.1), z));
			ship.SetMeshTransform (link[i], from[i], Axes (x, crossp (z, x), z));
		}
	}
	ship.SetMeshTransform (mesh, pos, Axes (X, Y, Z));
}

void DgvKnee::Quad (VECTOR3 q[4]) const
{
	const VECTOR3 c = pos + Y * KNEE_Y - Z * 0.003;
	for (int i = 0; i < 4; i++) q[i] = c + X * ((i & 1 ? 0.5 : -0.5) * KNEE_W) + Y * ((i & 2 ? -0.5 : 0.5) * KNEE_H);
}

void DgvKnee::Click (double u, double v)
{
	const double x = u * TW / SCALE, y = v * TH / SCALE;
	List &l = list[at];
	const int n = (int)list.size ();
	if (y > FOOT) {
		const int b = std::clamp ((int)(x / 100), 0, 3);
		if (b == 0) at = (at + n - 1) % n;
		else if (b == 1) l.ticks = 0;
		else if (b == 2) open = false;
		else at = (at + 1) % n;
	} else {
		const int i = (int)std::floor ((y - ROW0) / ROW);
		if (i < 0 || i >= (int)l.items.size () || (l.items[i].ship && !l.items[i].once)) return;   // (the ship's own to tell)
		l.ticks ^= 1u << i;
	}
	oapiAudioClick (2);
}

void DgvKnee::Draw (DgvFonts &fonts, bool power)
{
	const DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, mesh) : nullptr;
	if (!dev || how == HIDDEN || (!open && out <= 0 && set)) return;
	const List &l = list[at];
	std::string now = std::to_string (at) + (power ? "+" : "-");
	int done = 0;
	for (size_t i = 0; i < l.items.size (); i++) { const bool d = Done (l, (int)i); done += d, now += d ? 'x' : 'o'; }
	if (!page) page = oapiCreateSurfaceEx (TW, TH, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET | OAPISURFACE_SKETCHPAD), drawn.clear ();
	if (!page) return;
	if (!set) set = oapiSetTexture (dev, KNEE_TEX, page);
	if (now == drawn) return;
	oapi::Sketchpad *skp = oapiGetSketchpad (page);
	if (!skp) return;
	{
		DgvDraw d (skp, fonts, 0, 0, TW, TH, SCALE);
		const int n = (int)l.items.size ();
		d.Box (-1, -1, d.W + 2, d.H + 2, CREAM);
		d.Box (0, 0, d.W, 44, INK);
		d.Text (14, 30, l.title, 20, CREAM, -1);
		d.Text (d.W - 14, 30, std::to_string (done) + " / " + std::to_string (n), 18, CREAM, 1);
		d.Text (14, 63, "DGV-501", 12, FAINT, -1);
		d.Text (d.W - 14, 63, "list " + std::to_string (at + 1) + " of " + std::to_string (list.size ()), 12, FAINT, 1);
		bool next = true;
		for (int i = 0; i < n; i++) {
			const bool ok = Done (l, i), by = !l.items[i].ship;
			const double y = ROW0 + ROW * i, base = y + 23;
			const DWORD c = ok ? DONE : INK;
			if (!ok && next) d.Box (6, y + 2, d.W - 12, ROW - 4, NEXT), next = false;
			if (by) d.Frame (14, y + 9, 16, 16, c, 1.6); else d.Arc (22, y + 17, 8, 0, PI2, c, 1.6);   // (a box: the pilot's; a ring: the ship's)
			if (ok) d.Path ({DgvDraw::P (17, y + 17), DgvDraw::P (21, y + 22), DgvDraw::P (30, y + 8)}, DONE, 2.6);
			d.Text (40, base, l.items[i].what, 15, c, -1);
			d.Text (d.W - 14, base, l.items[i].state, 14.5, c, 1);
			d.Line (40, y + ROW, d.W - 14, y + ROW, FAINT, 0.5);
		}
		if (done == n) {
			d.Frame (110, FOOT - 38, 180, 30, DONE, 2);
			d.Text (d.W / 2, FOOT - 17, "COMPLETE", 18, DONE);
		}
		const char *key[4] = {"PREV", "RESET", "STOW", "NEXT"};
		for (int i = 0; i < 4; i++) d.Frame (6 + 98 * i, FOOT + 5, 94, 38, INK, 1.4), d.Text (53 + 98 * i, FOOT + 30, key[i], 15, INK);
	}
	oapiReleaseSketchpad (skp);
	drawn = now;
}

bool DgvKnee::Get (const std::string &name, double &v) const
{
	const List &l = list[at];
	int done = 0;
	for (size_t i = 0; i < l.items.size (); i++) done += Done (l, (int)i);
	if (name == "open") v = open;
	else if (name == "out") v = out;
	else if (name == "list") v = at;
	else if (name == "items") v = (double)l.items.size ();
	else if (name == "done") v = done;
	else if (!name.compare (0, 5, "tick:")) { const int i = std::atoi (name.c_str () + 5); if (i < 0 || i >= (int)l.items.size ()) return false; v = Done (l, i); }
	else return false;
	return true;
}

bool DgvKnee::Set (const std::string &name, double v)
{
	if (name == "open") open = v != 0;
	else if (name == "list") at = std::clamp ((int)std::lround (v), 0, (int)list.size () - 1);
	else return false;
	return true;
}

void DgvKnee::Save (FILEHANDLE scn) const
{
	bool any = open;
	std::string s = std::to_string (open) + " " + std::to_string (at);
	for (const List &l : list) s += " " + std::to_string (l.ticks), any |= l.ticks != 0;
	if (any) oapiWriteScenario_string (scn, (char*)"KNEE", (char*)s.c_str ());
}

bool DgvKnee::ParseLine (const char *line)
{
	if (std::strncmp (line, "KNEE ", 5)) return false;
	const char *s = line + 5;
	char *e;
	open = std::strtol (s, &e, 10) != 0, out = open ? 1 : 0, s = e;
	at = std::clamp ((int)std::strtol (s, &e, 10), 0, (int)list.size () - 1), s = e;
	for (List &l : list) { l.ticks = (unsigned)std::strtoul (s, &e, 10) & ((1u << l.items.size ()) - 1); if (e == s) break; s = e; }
	return true;
}
