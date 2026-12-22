#include "DgvCockpit.h"
#include "DeltaGliderV.h"
#include "DgvHull.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cctype>

namespace {
// The camera: squarely in front of the panel's middle, 0.92 m off (a page of 1080 px x 0.62 mm fills 40 degrees), looking
// 17 degrees down, over the panel's top edge at the windscreen.
const double DISTANCE = 0.92;
VECTOR3 Eye () { return dgvpanel::ORIGIN + dgvpanel::W_AXIS * DISTANCE; }
VECTOR3 OnPanel (double x, double v, double w) { return dgvpanel::ORIGIN + _V(x, 0, 0) + dgvpanel::V_AXIS * v + dgvpanel::W_AXIS * w; }
const int AID_CONTROL = 100;
// a control's lit bar: it moves with it
const struct { const char *key; UINT lit; } LITBAR[] = {
#define L(k) {#k, dgvpanel::G_Lit##k}
	L (KeyLevel), L (KeyHoldVS), L (KeyHoldAlt), L (KeyKillR), L (KeyHrlvl), L (KeyProG), L (KeyRetG), L (KeyNmlP), L (KeyNmlM), L (KeyLanding),
	L (KeyNav), L (KeyStrobe), L (KeyCabin), L (KeyHudOff), L (KeyHudOrbit), L (KeyHudSurf), L (KeyHudDock), L (KeyHudColour), L (KeyStartStop),
	L (KeyReset), L (KeyCallouts), L (KeyExtViewer),
#undef L
	{"BtnMasterWarning", dgvpanel::G_LampMasterWarning}, {"BtnMasterCaution", dgvpanel::G_LampMasterCaution},
};
// keys that switch a systems control, lit while `load` has power (none: while it is on)
const struct { const char *key, *control, *load; UINT lit; } SWITCH[] = {
	{"KeyLevel", "hov_level", nullptr, dgvpanel::G_LitKeyLevel}, {"KeyHoldVS", "hov_vs", nullptr, dgvpanel::G_LitKeyHoldVS},
	{"KeyLanding", "lt_land", "lt_land", dgvpanel::G_LitKeyLanding}, {"KeyNav", "lights", "lights", dgvpanel::G_LitKeyNav},
	{"KeyStrobe", "lt_strobe", "lt_strobe", dgvpanel::G_LitKeyStrobe}, {"KeyCabin", "lt_cabin", "lt_cabin", dgvpanel::G_LitKeyCabin},
	{"TogParkBrk", "park_brk", nullptr, 0},
};
const struct { const char *key; int mode; UINT lit; } HUDKEY[] = {
	{"KeyHudOff", HUD_NONE, dgvpanel::G_LitKeyHudOff}, {"KeyHudOrbit", HUD_ORBIT, dgvpanel::G_LitKeyHudOrbit},
	{"KeyHudSurf", HUD_SURFACE, dgvpanel::G_LitKeyHudSurf}, {"KeyHudDock", HUD_DOCKING, dgvpanel::G_LitKeyHudDock},
};
bool Starts (const char *s, const char *with) { return !std::strncmp (s, with, std::strlen (with)); }
std::string Fmt (const char *f, double v) { char b[40]; std::snprintf (b, sizeof b, f, v); return b; }
// a length or speed in four figures: 142, 1240, 12.40k, 324.0k, 1.234M
std::string Four (double v)
{
	const double a = std::fabs (v);
	return a < 9999.5 ? Fmt ("%.0f", v) : a < 99995 ? Fmt ("%.2fk", v / 1e3) : a < 999950 ? Fmt ("%.1fk", v / 1e3) : a < 1e9 ? Fmt ("%.3fM", v / 1e6) : Fmt ("%.2fG", v / 1e9);
}
std::string Clock (double t)
{
	const long s = (long)std::floor (t);
	char b[40];
	if (s >= 360000) std::snprintf (b, sizeof b, "%ldd %02ld:%02ld", s / 86400, s / 3600 % 24, s / 60 % 60);
	else std::snprintf (b, sizeof b, "%02ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
	return b;
}
const struct { const char *key; int mode; UINT lit; } NAV[] = {
	{"KeyKillR", NAVMODE_KILLROT, dgvpanel::G_LitKeyKillR}, {"KeyHrlvl", NAVMODE_HLEVEL, dgvpanel::G_LitKeyHrlvl},
	{"KeyProG", NAVMODE_PROGRADE, dgvpanel::G_LitKeyProG}, {"KeyRetG", NAVMODE_RETROGRADE, dgvpanel::G_LitKeyRetG},
	{"KeyNmlP", NAVMODE_NORMAL, dgvpanel::G_LitKeyNmlP}, {"KeyNmlM", NAVMODE_ANTINORMAL, dgvpanel::G_LitKeyNmlM},
	{"KeyHoldAlt", NAVMODE_HOLDALT, dgvpanel::G_LitKeyHoldAlt},
};
}

DgvCockpit::DgvCockpit (DeltaGliderV &s): ship (s) {}

DgvCockpit::~DgvCockpit ()
{
	for (auto *m : moves) {
		if (m->Type () == MGROUP_TRANSFORM::ROTATE) delete (MGROUP_ROTATE*)m;
		else delete (MGROUP_TRANSLATE*)m;
	}
	if (dyn) oapiDestroySurface (dyn);
}

bool DgvCockpit::Is (int i, const char *name) const { return !std::strcmp (dgvpanel::CONTROL[parts[i].c].name, name); }

int DgvCockpit::Find (const char *name) const
{
	for (size_t i = 0; i < parts.size (); i++) if (Is ((int)i, name)) return (int)i;
	return -1;
}

void DgvCockpit::Init (UINT meshidx)
{
	mesh = meshidx;
	static UINT grp[dgvpanel::NCONTROL][2];
	for (int i = 0; i < dgvpanel::NCONTROL; i++) {
		const dgvpanel::Control &c = dgvpanel::CONTROL[i];
		Part p;
		p.c = i;
		grp[i][0] = c.group;
		UINT ngrp = 1;                                    // (a key's lit bar moves with it)
		for (auto &l : LITBAR) if (!std::strcmp (l.key, c.name)) grp[i][ngrp++] = l.lit;
		p.rot = Starts (c.name, "Tog") || Starts (c.name, "Guard") || Starts (c.name, "Knob") || Starts (c.name, "Wheel") || Starts (c.name, "Rot");
		// levers and wheel both ways from where they are modelled: the state 0.5
		const bool main = !std::strncmp (c.name, "LeverMain", 9), turns = !std::strncmp (c.name, "Wheel", 5) || !std::strncmp (c.name, "Knob", 4);
		const bool both = main || turns;
		const double rest = both ? 0.5 : 0;
		if (Starts (c.name, "LeverGear") || Starts (c.name, "LeverAirbrake")) p.rate = 4;
		else if (Starts (c.name, "Lever") || turns) p.rate = 1e9;   // (a lever is where the hand is)
		else if (!std::strncmp (c.name, "Guard", 5)) p.rate = 5;
		const double full = main ? 2 * c.travel : c.travel;
		MGROUP_TRANSFORM *m = p.rot ? (MGROUP_TRANSFORM*)new MGROUP_ROTATE (mesh, grp[i], ngrp, c.pivot, c.axis, (float)full)
			: (MGROUP_TRANSFORM*)new MGROUP_TRANSLATE (mesh, grp[i], ngrp, c.axis * full);
		moves.push_back (m);
		p.anim = ship.CreateAnimation (rest);
		ship.AddAnimationComponent (p.anim, 0, 1, m);
		p.pos = p.want = rest;
		parts.push_back (p);
	}
	// The head-up display's glass, stood upright where it is: only so its marks lie over the world outside
	if (MESHGROUP *g = oapiMeshGroup (ship.GetMeshTemplate (mesh), dgvpanel::G_Hud)) {
		double lo = 1e9, hi = -1e9, top = 0, z = 0;
		const VECTOR3 eye = Eye ();
		for (DWORD i = 0; i < g->nVtx; i++) {
			const NTVERTEX &v = g->Vtx[i];
			const double slope = (v.y - eye.y) / (v.z - eye.z);
			lo = std::min (lo, slope), hi = std::max (hi, slope), top = std::max (top, (double)v.x), z += v.z / g->nVtx;
		}
		for (DWORD i = 0; i < g->nVtx; i++) {
			NTVERTEX &v = g->Vtx[i];
			v.y = (float)(eye.y + (z - eye.z) * (v.tv < 0.5f ? hi : lo)), v.z = (float)z, v.ny = 0, v.nz = -1;
		}
		hud.nmesh = mesh, hud.ngroup = dgvpanel::G_Hud;
		hud.hudcnt = _V(0, eye.y + (z - eye.z) * (hi + lo) / 2, z);
		hud.size = (z - eye.z) * (hi - lo);
	}
	const COLOUR4 none = {0, 0, 0, 0}, warm = {1.0f, 0.93f, 0.82f, 0};
	// (the client's unit is sunlight, 1.26e5 lux: 550 cd each: a dark panel is lit well before it is bright)
	const COLOUR4 col = {warm.r * 4.4e-3f, warm.g * 4.4e-3f, warm.b * 4.4e-3f, 0};
	for (int i = 0; i < 4; i++) {
		flood[i] = (LightEmitter*)ship.AddPointLight (OnPanel (-0.45 + 0.3 * i, 0.26, 0.30), 2.5, 0.05, 0, 1, col, col, none);
		flood[i]->SetVisibility (LightEmitter::VIS_COCKPIT);
		flood[i]->Activate (false);
	}
	// the cabin lamps' light on the panel, which follows the camera's exposure (the real ones would drown it at night)
	const COLOUR4 soft = {5e-3f, 4.6e-3f, 4.0e-3f, 0};
	fill = (LightEmitter*)ship.AddPointLight (OnPanel (0, 0.35, 0.95), 3, 0.09, 0, 1, soft, soft, none);
	fill->SetVisibility (LightEmitter::VIS_COCKPIT);
	fill->Activate (false);
}

bool DgvCockpit::Load (int id)
{
	if (id != 0) return false;
	ship.SetCameraOffset (Eye ());
	ship.SetCameraDefaultDirection (dgvpanel::W_AXIS * -1.0);
	ship.SetCameraRotationRange (0.8 * PI, 0.8 * PI, 0.4 * PI, 0.4 * PI);
	oapiVCSetNeighbours (-1, -1, -1, -1);
	static VCMFDSPEC mfd[2] = {};
	mfd[0].nmesh = mfd[1].nmesh = mesh, mfd[0].ngroup = dgvpanel::G_MfdLDisplay, mfd[1].ngroup = dgvpanel::G_MfdRDisplay;
	oapiVCRegisterMFD (MFD_LEFT, &mfd[0]);
	oapiVCRegisterMFD (MFD_RIGHT, &mfd[1]);
	if (hud.size > 0) oapiVCRegisterHUD (&hud);
	for (size_t i = 0; i < parts.size (); i++) {
		const dgvpanel::Control &c = dgvpanel::CONTROL[parts[i].c];
		const int aid = AID_CONTROL + (int)i;
		oapiVCRegisterArea (aid, PANEL_REDRAW_NEVER, PANEL_MOUSE_LBDOWN | PANEL_MOUSE_LBPRESSED | PANEL_MOUSE_LBUP | PANEL_MOUSE_RBDOWN | PANEL_MOUSE_RBPRESSED | PANEL_MOUSE_RBUP);
		oapiVCSetAreaClickmode_Quadrilateral (aid, c.quad[0], c.quad[1], c.quad[2], c.quad[3]);
	}
	shown = fresh = true;
	Hull (false);
	return true;
}

void DgvCockpit::Leave ()
{
	if (!shown) return;
	shown = false;
	held.clear ();
	for (LightEmitter *l : flood) l->Activate (false);
	fill->Activate (false);
	Hull (true);
}

// the hull's plain cabin, made to be seen from outside: the panel has its own surround
void DgvCockpit::Hull (bool show)
{
	Group (0, dgvhull::G_Console, show);
	Group (0, dgvhull::G_CabinSeats, show);
	Group (0, dgvhull::G_CabinLining, show);
	Group (0, dgvhull::G_CabinShell, show);
	Group (0, dgvhull::G_CabinMech, show);
	for (int g : {dgvhull::G_Structure, dgvhull::G_Hatch, dgvhull::G_Hatch_mech, dgvhull::G_Inner, dgvhull::G_MechFwd}) Group (0, g, show);
}

void DgvCockpit::VisualCreated (VISHANDLE vis)
{
	visual = vis;
	fresh = true;
	if (shown) Hull (false);
}

void DgvCockpit::Group (UINT m, UINT group, bool show)
{
	DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, m) : nullptr;
	if (!dev) return;
	GROUPEDITSPEC ge = {};
	ge.flags = show ? GRPEDIT_DELUSERFLAG : GRPEDIT_ADDUSERFLAG;
	ge.UsrFlag = 2;
	oapiEditMeshGroup (dev, group, &ge);
}

void DgvCockpit::Lit (UINT group, bool on)
{
	if (lit.size () <= group) lit.resize (group + 1, -1);
	if (lit[group] == (int)on) return;
	lit[group] = on;
	Group (mesh, group, on);
}

void DgvCockpit::Want (const char *name, double pos)
{
	const int i = Find (name);
	if (i >= 0) parts[i].want = pos;
}

// ==============================================================
// The pilot's hands

void DgvCockpit::Lever (const std::string &name, double y, bool both)
{
	const double up = std::clamp (1 - y, 0.0, 1.0);        // 0 at the slot's lower end
	if (name == "LeverHover" && ship.Host ().Active () && ship.Host ().Sys ().Control ("hov_vs") != 0) ship.Host ().SetControl ("hov_vs", 0); // (the hand takes it back)
	if (name == "LeverHover") { ship.SetThrusterGroupLevel (THGROUP_HOVER, up < 0.04 ? 0 : (up - 0.04) / 0.96); return; }
	const double zero = dgvpanel::MAIN_RETRO / (dgvpanel::MAIN_RETRO + dgvpanel::CONTROL[parts[Find (name.c_str ())].c].travel);
	double l = up >= zero ? (up - zero) / (1 - zero) : (up - zero) / zero;
	if (std::fabs (l) < 0.06) l = 0;                       // (a notch at nought)
	else l = (l - (l > 0 ? 0.06 : -0.06)) / 0.94;
	for (int i = 0; i < 2; i++) {
		if (!both && i != (name == "LeverMainR" ? 1 : 0)) continue;
		ship.SetThrusterLevel (ship.GetGroupThruster (THGROUP_MAIN, i), std::max (l, 0.0));
		ship.SetThrusterLevel (ship.GetGroupThruster (THGROUP_RETRO, i), std::max (-l, 0.0));
	}
}

void DgvCockpit::Press (const std::string &name)
{
	for (auto &n : NAV) if (name == n.key) { ship.ToggleNavmode (n.mode); return; }
	for (auto &k : SWITCH) if (name == k.key) { ship.Host ().Toggle (k.control); return; }
	for (auto &k : HUDKEY) if (name == k.key) { if (Power ("hud")) oapiSetHUDMode (k.mode); return; }
	if (name == "KeyHudColour") { oapiToggleHUDColour (); return; }
	if (name == "BtnMasterWarning" || name == "BtnMasterCaution") {
		const auto level = name == "BtnMasterWarning" ? osys::AlertLevel::Warning : osys::AlertLevel::Caution;
		if (ship.Host ().Active ()) for (auto &a : ship.Host ().Sys ().Warn ().Active ()) if (a.level == level) seen.push_back (a.code + (level == osys::AlertLevel::Warning ? "!" : ""));
		return;
	}
	if (name == "KeyStartStop") { ship.StopwatchStart (!ship.StopwatchRuns ()); return; }
	if (name == "KeyReset") { ship.StopwatchReset (); return; }
	if (name == "LeverGear") { ship.Command (DeltaGliderV::GEAR, ship.door[DeltaGliderV::GEAR].target < 0.5); return; }
	if (name == "LeverAirbrake") { ship.Command (DeltaGliderV::BRAKE, ship.door[DeltaGliderV::BRAKE].target < 0.5); return; }
	if (name == "TogRetro") { ship.Command (DeltaGliderV::RCOVER, ship.door[DeltaGliderV::RCOVER].target < 0.5); return; }
	if (Starts (name.c_str (), "Mfd")) {
		const int mfd = name[3] == 'R' ? MFD_RIGHT : MFD_LEFT;
		const std::string k = name.substr (4);
		if (k == "Pwr") oapiToggleMFD_on (mfd);
		else if (k == "Sel") oapiSendMFDKey (mfd, OAPI_KEY_F1);
		else if (k == "Mnu") oapiSendMFDKey (mfd, OAPI_KEY_GRAVE);
		return;
	}
}

bool DgvCockpit::Mouse (int id, int event, const VECTOR3 &p)
{
	int i = id - AID_CONTROL;
	if (i < 0 || i >= (int)parts.size ()) return false;
	std::string name = dgvpanel::CONTROL[parts[i].c].name;
	const bool down = event & (PANEL_MOUSE_LBDOWN | PANEL_MOUSE_RBDOWN), up = event & (PANEL_MOUSE_LBUP | PANEL_MOUSE_RBUP);
	if (ship.Host ().CrewLocked ()) return false;
	const bool right = event & (PANEL_MOUSE_RBDOWN | PANEL_MOUSE_RBPRESSED | PANEL_MOUSE_RBUP);
	if (name == "LeverBrakeL" || name == "LeverBrakeR") {  // springs back when let go; the right button: both
		ship.SetWheelbrakeLevel (up ? 0 : std::clamp ((p.y - 0.1) / 0.7, 0.0, 1.0), right ? 0 : name == "LeverBrakeL" ? 1 : 2);
		return true;
	}
	if (name != "LeverGear" && name != "LeverAirbrake" && !name.compare (0, 5, "Lever")) { if (!up) Lever (name, p.y, !right); return true; }
	if (name == "RotRcsMode" || name == "RotAfCtrl") {     // the left half a step back, the right half a step on
		if (!down) return true;
		const int dir = p.x < 0.5 ? -1 : 1;
		if (name == "RotRcsMode") ship.SetAttitudeMode (std::clamp (ship.GetAttitudeMode () + dir, 0, 2));
		else ship.SetADCtrlMode (dir > 0 ? 7 : 0);
		return true;
	}
	if (!name.compare (0, 4, "Knob") || !name.compare (0, 5, "Wheel")) { // left half (the trim: upper): less, right half: more, while held
		if (up) return true;
		const double dt = down ? 0.02 : std::min (0.1, oapiGetSysStep ()), dir = (name == "WheelTrim" ? p.y : p.x) < 0.5 ? -1 : 1;
		if (name == "KnobPanel") light = std::clamp (light + dir * dt * 0.6, 0.0, 1.0);
		else if (name == "KnobHudBrt") oapiSetHUDIntensity (std::clamp (oapiGetHUDIntensity () + dir * dt * 0.6, 0.0, 1.0));
		else if (name == "WheelTrim") {
			ship.SetControlSurfaceLevel (AIRCTRL_ELEVATORTRIM, std::clamp (ship.GetControlSurfaceLevel (AIRCTRL_ELEVATORTRIM) + dir * dt * 0.25, -1.0, 1.0));
			trimAt += dir * dt * 0.15;
		} else if (ship.Host ().Active ()) {
			const double vs = Sw ("hov_set");
			ship.Host ().SetControl ("hov_set", down ? std::round (vs * 10 + dir) / 10 : vs + dir * dt * 4);
			wheelAt -= dir * dt * 0.15;
		}
		return true;
	}
	// a display's side keys: MfdLL1: the left display, its left column, the first key
	if (name.size () == 6 && !name.compare (0, 3, "Mfd") && (name[4] == 'L' || name[4] == 'R') && std::isdigit ((unsigned char)name[5]))
		oapiProcessMFDButton (name[3] == 'R' ? MFD_RIGHT : MFD_LEFT, (name[4] == 'R' ? 6 : 0) + name[5] - '1', event);
	else if (down) Press (name);
	held = up ? "" : name;
	return true;
}

bool DgvCockpit::Power (const char *load) const { return ship.Host ().Active () && ship.Host ().Sys ().Elec ().LoadPowered (load); }
double DgvCockpit::Sw (const char *control) const { return ship.Host ().Active () ? ship.Host ().Sys ().Control (control) : 0; }

void DgvCockpit::Alarms ()
{
	std::vector<std::string> now;
	lampWarn = lampCaution = false;
	if (ship.Host ().Active ()) for (auto &a : ship.Host ().Sys ().Warn ().Active ()) {
		const bool warn = a.level == osys::AlertLevel::Warning;
		const std::string id = a.code + (warn ? "!" : "");
		if (std::find (seen.begin (), seen.end (), id) != seen.end ()) now.push_back (id);
		else (warn ? lampWarn : lampCaution) = true;
	}
	seen = now;                                            // (an alert that ends and comes back lights the lamp again)
}

// ==============================================================
// The panel follows the ship

void DgvCockpit::Step (double dt)
{
	if (!shown || oapiGetFocusObject () != ship.GetHandle ()) return;
	if (fresh) { lit.assign (lit.size (), -1); lightShown = -1; drawnAt = -1; }
	const double z = dgvpanel::MAIN_RETRO;
	const char *mains[2] = {"LeverMainL", "LeverMainR"};
	for (int i = 0; i < 2; i++) {
		const int k = Find (mains[i]);
		if (k < 0) continue;
		const double l = ship.GetThrusterLevel (ship.GetGroupThruster (THGROUP_MAIN, i)), r = ship.GetThrusterLevel (ship.GetGroupThruster (THGROUP_RETRO, i));
		const double T = dgvpanel::CONTROL[parts[k].c].travel;
		parts[k].want = 0.5 + 0.5 * (l > 0 ? l : -r * z / T);
	}
	Want ("LeverHover", ship.GetThrusterGroupLevel (THGROUP_HOVER));
	Want ("TogRetro", ship.door[DeltaGliderV::RCOVER].target);
	Want ("LeverGear", 1 - ship.door[DeltaGliderV::GEAR].target);
	Want ("LeverAirbrake", ship.door[DeltaGliderV::BRAKE].target);
	Want ("LeverBrakeL", ship.GetWheelbrakeLevel (1));
	Want ("LeverBrakeR", ship.GetWheelbrakeLevel (2));
	Want ("TogParkBrk", Sw ("park_brk"));
	Want ("RotRcsMode", ship.GetAttitudeMode () / 2.0);
	Want ("RotAfCtrl", ship.GetADCtrlMode () ? 1 : 0);
	Want ("KnobHudBrt", oapiGetHUDIntensity ());
	Want ("WheelTrim", trimAt - std::floor (trimAt));
	Want ("KnobPanel", light);
	Want ("WheelVS", wheelAt - std::floor (wheelAt));
	for (Part &p : parts) {
		const char *n = dgvpanel::CONTROL[p.c].name;
		if (Starts (n, "Key") || Starts (n, "Mfd") || Starts (n, "Btn")) p.want = held == n ? 1 : 0;
		if (p.pos == p.want && !fresh) continue;
		const double d = p.want - p.pos, m = p.rate * dt;
		p.pos = std::fabs (d) <= m ? p.want : p.pos + (d > 0 ? m : -m);
		ship.SetAnimation (p.anim, p.pos);
	}
	const bool power = Power ("avionics");
	for (auto &n : NAV) Lit (n.lit, power && ship.GetNavmodeState (n.mode));
	for (auto &k : SWITCH) if (k.lit) Lit (k.lit, k.load ? Power (k.load) : power && Sw (k.control) != 0);
	const int mode = oapiGetHUDMode ();
	for (auto &k : HUDKEY) Lit (k.lit, power && mode == k.mode);
	Lit (dgvpanel::G_LitKeyHudColour, false);
	Lit (dgvpanel::G_LitKeyStartStop, power && ship.StopwatchRuns ());
	Lit (dgvpanel::G_LitKeyReset, false);
	Lit (dgvpanel::G_LitKeyCallouts, false);
	Lit (dgvpanel::G_LitKeyExtViewer, false);
	const DgvDoor &gear = ship.door[DeltaGliderV::GEAR];   // green: down and locked; dark: up; blinking: moving
	const bool blink = std::fmod (oapiGetSysTime (), 0.5) < 0.3, gearLamp = power && (gear.Moving () ? blink : gear.pos >= 1);
	for (UINT g : {dgvpanel::G_LampGearNose, dgvpanel::G_LampGearLeft, dgvpanel::G_LampGearRight}) Lit (g, gearLamp);
	Alarms ();
	Lit (dgvpanel::G_LampMasterWarning, lampWarn);         // (on their own cells: they light without power too)
	Lit (dgvpanel::G_LampMasterCaution, lampCaution);

	fill->Activate (cabin > 0);
	fill->SetIntensity (cabin);
	// the panel light: a flood lamp under the glare shield, and the lettering lit from behind
	const double lamp = power ? light : 0;
	if (lamp != lightShown) {
		lightShown = lamp;
		for (LightEmitter *l : flood) l->Activate (lamp > 0.01), l->SetIntensity (4 * lamp * lamp);
		DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, mesh) : nullptr;
		MESHHANDLE tpl = ship.GetMeshTemplate (mesh);
		if (dev && tpl) {
			const DWORD mi = oapiMeshGroup (tpl, dgvpanel::G_Ink)->MtrlIdx;
			MATERIAL m = *oapiMeshMaterial (tpl, mi);
			m.emissive.r = (float)(0.8 * lamp), m.emissive.g = (float)(0.78 * lamp), m.emissive.b = (float)(0.7 * lamp);
			GROUPEDITSPEC ge = {};
			ge.flags = GRPEDIT_ADDUSERFLAG;
			ge.UsrFlag = 0x08000000;                     // (the mark of a cabin's mesh: VkMesh::GRP_CABIN)
			oapiEditMeshGroup (dev, dgvpanel::G_Parts, &ge);
			oapiSetMaterial (dev, mi, &m);
		}
	}
	VECTOR3 F, G;
	if (ship.GetWeightVector (G) && dt > 0) {              // (a ship at rest on the ground has no forces worked out: it feels its weight)
		const bool rest = (ship.GetFlightStatus () & 1) || !ship.GetForceVector (F);
		gLoad += std::min (1.0, dt / 0.2) * (length (rest ? G : F - G) / ship.GetMass () / 9.80665 - gLoad);
	}
	const double now = oapiGetSysTime ();                  // (20 pictures a second are enough for the instruments)
	if (fresh || drawnAt < 0 || (power ? now - drawnAt > 0.05 : !dark)) { drawnAt = now, dark = !power; Draw (); }
	fresh = false;
}

// ==============================================================
// The instruments

void DgvCockpit::Draw ()
{
	DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, mesh) : nullptr;
	if (!dev) { drawnAt = -1; return; }
	if (!dyn) dyn = oapiCreateSurfaceEx (dgvpanel::DYN_W, dgvpanel::DYN_H, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET | OAPISURFACE_SKETCHPAD);
	oapi::Sketchpad *skp = dyn ? oapiGetSketchpad (dyn) : nullptr;
	if (!skp) return;
	if (fresh) oapiSetTexture (dev, dgvpanel::T_Dyn, dyn);
	{ DgvDraw all (skp, fonts, 0, 0, dgvpanel::DYN_W, dgvpanel::DYN_H, 1); all.Box (-1, -1, all.W + 2, all.H + 2, DgvDraw::BLACK); }
	if (Power ("avionics")) for (int i = 0; i < dgvpanel::NDISPLAY; i++) {
		const dgvpanel::Display &q = dgvpanel::DISPLAY[i];
		const std::string name = q.name;
		DgvDraw d (skp, fonts, q.x0, q.y0, q.x1, q.y1, Starts (q.name, "Label") ? 4 : 2);
		DrawDisplay (name, d);
	}
	oapiReleaseSketchpad (skp);
}

void DgvCockpit::DrawDisplay (const std::string &name, DgvDraw &d)
{
	const double my = d.H / 2;
	if (!name.compare (0, 8, "LabelMfd")) {                // LabelMfdLL1: as its key
		const char *s = oapiMFDButtonLabel (name[8] == 'R' ? MFD_RIGHT : MFD_LEFT, (name[9] == 'R' ? 6 : 0) + name[10] - '1');
		if (s) d.Text (d.W / 2, my + 3.8, s, 10.5, DgvDraw::WHITE);
	}
	else if (name == "Attitude") DrawAttitude (d);
	else if (name == "TapeAoa") {
		const bool air = ship.GetDynPressure () > 1;
		DrawTape (d, air ? ship.GetAOA () * DEG : 0, 1, air ? Fmt ("%+.1f", ship.GetAOA () * DEG) : "- - -");
	} else if (name == "TapeVs") {
		VECTOR3 v = {0, 0, 0};
		ship.GetAirspeedVector (FRAME_HORIZON, v);
		const double a = std::fabs (v.y);
		DrawTape (d, v.y, a < 100 ? 2 : a < 1000 ? 20 : 200, a < 100 ? Fmt ("%+.1f", v.y) : a < 9999 ? Fmt ("%+.0f", v.y) : Fmt ("%+.1fk", v.y / 1e3));
	}
	else if (name == "Compass") DrawCompass (d);
	else if (name == "Engines") DrawEngines (d);
	else if (name == "Surfaces") DrawSurfaces (d);
	else if (name == "ClockMet") d.Text (d.W - 6, my + 7, ship.MissionTime () < 0 ? "00:00:00" : Clock (ship.MissionTime ()), 19, DgvDraw::GREEN, 1);
	else if (name == "ClockElapsed") {
		const double t = ship.Stopwatch ();
		d.Text (d.W - 6, my + 7, t < 3600 ? Fmt ("%02.0f:", std::floor (t / 60)) + Fmt ("%04.1f", std::floor (std::fmod (t, 60) * 10) / 10) : Clock (t), 19, DgvDraw::GREEN, 1);
	}
	else if (name == "ReadVS") d.Text (d.W - 8, my + 6.5, Fmt ("%+.1f", Sw ("hov_set")), 18, DgvDraw::GREEN, 1);
	else if (name == "ReadAlt") {
		double alt = 0;
		bool ground = false;
		d.Text (d.W - 8, my + 6.5, ship.GetHoverHoldAltitude (alt, ground) ? Four (alt) : "- - -", 18, DgvDraw::GREEN, 1);
	}
	else if (name == "WinRetro") {
		const DgvDoor &q = ship.door[DeltaGliderV::RCOVER];
		d.Text (d.W / 2, my + 4.5, q.pos >= 1 ? "OPEN" : q.pos <= 0 ? "CLOSED" : "MOVING", 12.5, q.pos >= 1 ? DgvDraw::GREEN : q.pos <= 0 ? DgvDraw::WHITE : DgvDraw::AMBER);
	}
	else if (name == "WinParkBrk") { if (Sw ("park_brk") != 0) d.Text (d.W / 2, my + 4.5, "PARK BRK", 12.5, DgvDraw::AMBER); }
}

void DgvCockpit::DrawAttitude (DgvDraw &d)
{
	const auto P = DgvDraw::P;
	const DWORD W = DgvDraw::WHITE;
	const double k = 4.4, cx = d.W / 2, cy = d.H / 2, pitch = ship.GetPitch () * DEG, bank = -ship.GetBank ();   // (bank: right wing down +)
	const double ex = std::cos (bank), ey = -std::sin (bank), nx = -std::sin (bank), ny = -std::cos (bank);     // the horizon's right, its up
	const double hx = cx - nx * pitch * k, hy = cy - ny * pitch * k, far = 420;
	d.Box (-1, -1, d.W + 2, d.H + 2, DgvDraw::RGB_ (48, 122, 205));
	const double deep = far + std::fabs (pitch) * k;       // (the ground reaches the lower edge at any pitch)
	d.Fill ({P (hx - ex * far, hy - ey * far), P (hx + ex * far, hy + ey * far), P (hx + ex * far - nx * deep, hy + ey * far - ny * deep), P (hx - ex * far - nx * deep, hy - ey * far - ny * deep)},
		DgvDraw::RGB_ (142, 98, 42));
	d.Line (hx - ex * far, hy - ey * far, hx + ex * far, hy + ey * far, W, 2);
	for (int a = (int)std::ceil ((pitch - 17) / 5) * 5; a <= pitch + 17; a += 5) {
		if (!a || a > 90 || a < -90) continue;
		const double x = hx + nx * a * k, y = hy + ny * a * k, w = a % 10 ? 18 : 34;
		d.Line (x - ex * w, y - ey * w, x + ex * w, y + ey * w, W, 1.7);
		if (a % 10 == 0) for (int s : {-1, 1}) d.Text (x + s * ex * 49, y + s * ey * 49 + 4, Fmt ("%.0f", std::abs (a)), 11.5, W, 0, false);
	}
	for (int a : {-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60}) {
		const double s = std::sin (a * RAD), c = std::cos (a * RAD), l = a % 30 ? 6 : 11;
		d.Line (cx + 84 * s, cy - 84 * c, cx + (84 + l) * s, cy - (84 + l) * c, W, 1.7);
	}
	d.Fill ({P (cx + nx * 83, cy + ny * 83), P (cx + nx * 72 - ex * 6.5, cy + ny * 72 - ey * 6.5), P (cx + nx * 72 + ex * 6.5, cy + ny * 72 + ey * 6.5)}, W);
	for (int pass = 0; pass < 2; pass++) for (int s : {-1, 1})
		d.Path ({P (cx + s * 72, cy), P (cx + s * 34, cy), P (cx + s * 34, cy + 11)}, pass ? W : DgvDraw::BLACK, pass ? 4 : 7.5);
	d.Box (cx - 4, cy - 4, 8, 8, DgvDraw::BLACK);
	d.Frame (cx - 3, cy - 3, 6, 6, W, 1.8);
	// speed, altitude, Mach number, load
	const bool air = ship.GetAtmDensity () > 1e-6;
	auto box = [&](double x, double y, const std::string &v, const char *l, double ly) {
		d.Box (x, y, 68, 23, DgvDraw::RGB_ (14, 22, 34));
		d.Frame (x, y, 68, 23, DgvDraw::RGB_ (214, 218, 224), 1.2);
		d.Text (x + 62, y + 17, v, 15, W, 1);
		d.Text (x + 34, ly, l, 10.5, W);
	};
	box (4, 4, Four (air ? ship.GetAirspeed () : ship.GetGroundspeed ()), air ? "TAS m/s" : "GS m/s", 40);
	box (d.W - 72, 4, Four (ship.GetAltitude (ALTMODE_GROUND)), "ALT m", 40);
	box (4, d.H - 27, air ? Fmt ("%.2f", ship.GetMachNumber ()) : "- - -", "MACH", d.H - 32);
	box (d.W - 72, d.H - 27, Fmt ("%.1f", gLoad), "G", d.H - 32);
}

// a white tape running behind a fixed reading; 23.6 pixels a step
void DgvCockpit::DrawTape (DgvDraw &d, double value, double step, const std::string &text)
{
	const DWORD ink = DgvDraw::RGB_ (17, 17, 18);
	const double my = d.H / 2, u = 23.6, w = d.W - 15;
	d.Box (0, 0, w, d.H, DgvDraw::RGB_ (198, 200, 203));
	for (double a = std::ceil ((value / step - 3) * 2) / 2; a <= value / step + 3; a += 0.5) {
		const double y = my - (a - value / step) * u;
		const bool whole = std::fabs (a - std::round (a)) < 0.1;
		d.Line (w - (whole ? 18 : 10), y, w - 2, y, ink, whole ? 2 : 1.3);
		if (whole) d.Text (w - 22, y + 4.3, Fmt ("%.0f", std::round (a) * step + 0.0), 12, ink, 1);
	}
	d.Line (0, my, 20, my, DgvDraw::RED, 2.5);
	d.Box (18, my - 13, d.W - 20, 26, DgvDraw::BLACK);
	d.Frame (18, my - 13, d.W - 20, 26, DgvDraw::WHITE, 1.8);
	d.Text (d.W - 7, my + 5.5, text, text.size () > 6 ? 13 : 15, DgvDraw::WHITE, 1);
}

void DgvCockpit::DrawCompass (DgvDraw &d)
{
	const auto P = DgvDraw::P;
	double hdg = 0;
	oapiGetHeading (ship.GetHandle (), &hdg);
	const double cx = d.W / 2, cy = d.H / 2 + 5, r = std::min (d.W / 2, d.H / 2) - 7;
	d.Arc (cx, cy, r, 0, PI2, DgvDraw::GREY, 1.2);
	for (int a = 0; a < 360; a += 10) {
		const double t = a * RAD - hdg, s = std::sin (t), c = std::cos (t), l = a % 30 ? 5 : 9;
		d.Line (cx + r * s, cy - r * c, cx + (r - l) * s, cy - (r - l) * c, DgvDraw::WHITE, 1.3);
		if (a % 90 == 0) d.Text (cx + (r - 17) * s, cy - (r - 17) * c + 4.5, std::string (1, "NESW"[a / 90]), 13, DgvDraw::WHITE);
	}
	d.Fill ({P (cx, cy - r + 3), P (cx - 6, cy - r - 8), P (cx + 6, cy - r - 8)}, DgvDraw::RED);
	auto deg3 = [](double a) { return Fmt ("%03.0f", std::fmod (std::round (a * DEG) + 360, 360)); };
	VECTOR3 v = {0, 0, 0};
	ship.GetGroundspeedVector (FRAME_HORIZON, v);
	const bool moves = std::hypot (v.x, v.z) > 1;
	const double crs = std::atan2 (v.x, v.z), t = crs - hdg, s = std::sin (t), c = std::cos (t);
	if (moves) {                                           // the way over the ground
		const double a = r - 27;
		d.Line (cx - a * s, cy + a * c, cx + (a - 8) * s, cy - (a - 8) * c, DgvDraw::YELLOW, 2.5);
		d.Fill ({P (cx + a * s, cy - a * c), P (cx + (a - 11) * s - 5.5 * c, cy - (a - 11) * c - 5.5 * s), P (cx + (a - 11) * s + 5.5 * c, cy - (a - 11) * c + 5.5 * s)}, DgvDraw::YELLOW);
	}
	d.Text (3, 12, "CRS", 10.5, DgvDraw::WHITE, -1);
	d.Text (3, 25, moves ? deg3 (crs) : "- - -", 12, DgvDraw::YELLOW, -1);
	d.Text (d.W - 3, 12, "HDG", 10.5, DgvDraw::WHITE, 1);
	d.Text (d.W - 3, 25, deg3 (hdg), 12, DgvDraw::GREEN, 1);
}

void DgvCockpit::DrawEngines (DgvDraw &d)
{
	const double lvl[4] = {ship.GetThrusterLevel (ship.GetGroupThruster (THGROUP_MAIN, 0)), ship.GetThrusterLevel (ship.GetGroupThruster (THGROUP_MAIN, 1)), ship.MainHydrogen (), ship.RcsPropellant ()};
	const char *name[4] = {"THR L", "THR R", "H2", "RCS"};
	const double u = d.W / 4, top = 8, h = d.H - 62;
	for (int i = 0; i < 4; i++) {
		const double x = u * (i + 0.5), v = std::clamp (lvl[i], 0.0, 1.0);
		const DWORD col = i < 2 ? DgvDraw::GREEN : v < 0.1 ? DgvDraw::RED : i == 2 ? DgvDraw::BLUE : DgvDraw::YELLOW;
		d.Box (x - 6, top + 2 + (h - 4) * (1 - v), 12, (h - 4) * v, col);
		d.Frame (x - 8, top, 16, h, DgvDraw::RGB_ (205, 208, 212), 1.3);
		d.Text (x, top + h + 13, name[i], 10.5, DgvDraw::WHITE);
	}
	const auto &c = ship.Controls ();
	const double pos[3] = {(c.elevon[0] + c.elevon[1]) / 2, c.rudder, ship.GetControlSurfaceLevel (AIRCTRL_ELEVATORTRIM)};
	const char *sn[3] = {"ELEV", "RUD", "TRIM"};
	const DWORD line = DgvDraw::RGB_ (150, 200, 40);
	for (int i = 0; i < 3; i++) {
		const double x = d.W * (2 * i + 1) / 6, y = d.H - 21;
		d.Line (x - 20, y, x + 20, y, line, 1.6);
		d.Box (x - 2.5 + 18 * std::clamp (pos[i], -1.0, 1.0), y - 8, 5, 16, DgvDraw::WHITE);
		d.Text (x, d.H - 3, sn[i], 10.5, line);
	}
}

// the turn rates, 10 degrees a second full scale
void DgvCockpit::DrawSurfaces (DgvDraw &d)
{
	VECTOR3 w;
	ship.GetAngularVel (w);
	const double v[3] = {w.x * DEG, -w.y * DEG, w.z * DEG};    // nose up, to the right, right wing down
	const char *n[3] = {"PIT", "YAW", "ROL"};
	const DWORD line = DgvDraw::RGB_ (150, 200, 40);
	for (int i = 0; i < 3; i++) {
		const double x = 21, y = d.H * (2 * i + 1) / 6 + 2, a = std::clamp (v[i] / 10, -1.0, 1.0) * 120 * RAD;
		d.Arc (x, y, 16, -120 * RAD, 120 * RAD, line, 2);
		for (int t = -2; t <= 2; t++) { const double b = t * 60 * RAD; d.Line (x + 10.5 * std::sin (b), y - 10.5 * std::cos (b), x + 14 * std::sin (b), y - 14 * std::cos (b), line, 1.2); }
		d.Line (x, y, x + 12 * std::sin (a), y - 12 * std::cos (a), DgvDraw::WHITE, 2.2);
		d.Text (d.W - 2, y + 4, n[i], 10.5, line, 1);
	}
}

bool DgvCockpit::Redraw (int, int) { return false; }
