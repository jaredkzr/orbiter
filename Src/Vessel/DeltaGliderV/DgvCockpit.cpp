#include "DgvCockpit.h"
#include "DeltaGliderV.h"
#include "DgvHull.h"
#include "DgvPanel.h"
#include "DgvPanelBar.h"
#include "DgvPanelDock.h"
#include "DgvPanelRx.h"
#include "DgvPanelSeat.h"
#include "DgvPayloadMesh.h"
#include "DgvPanelSys.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cctype>

namespace {
// The pilot's eye: squarely before Main and the strip of keys under it (1080 + 48 px x 0.62 mm fill 40 degrees at 0.961 m; all of
// it drawn to SCALE in the vessel)
const double SCALE = dgvpanel::SCALE, DISTANCE = 0.961 * SCALE, LOWER = 24 * 0.62e-3 * SCALE;
VECTOR3 Eye () { return dgvpanel::ORIGIN + dgvpanel::W_AXIS * DISTANCE - dgvpanel::V_AXIS * LOWER + _V(0, 0.040, 0); }   // (4 cm up: the runway in sight over the glare shield at 10 degrees nose up)
const double BOARD_R = 0.11;                               // [m] the stowed kneeboard, to the pointer
const double LEVEL_LOOK = -16 * RAD;                       // the look ahead: all of Main and the windscreen
const VECTOR3 PASSENGER_EYE = _V(-0.62, 1.12, 4.78);         // in the front left one of the four seats (dgv_seat.py PASSENGERS)
VECTOR3 OnPanel (double x, double v, double w) { return dgvpanel::ORIGIN + (_V(x, 0, 0) + dgvpanel::V_AXIS * v + dgvpanel::W_AXIS * w) * SCALE; }
// click areas: the pages' controls from AID_CONTROL on, AID_PAGE for each page
const VECTOR3 MODULE_EYE = _V(0, 0.80, 1.35);               // in the living module, between table and galley (its floor: -0.49)
const VECTOR3 AISLE = _V(0, 1.25, 4.85);                    // out of the seat, between the passengers'
const VECTOR3 MASK_BOX = {-0.300, 1.340, 6.231};              // the pilot's oxygen mask is in it (dgv_safety.py PBOX)
const int AID_FIT = 1200, AID_KNEE = 1290;                  // (over the panel's: registered after them)
const int AID_CABIN = 90, AID_VIEW = 98, AID_TOP = 99, AID_CONTROL = 100, AID_PAGE = 200;
// keys and switches on systems controls, all pages; a key is lit while `load` has power (none: while it is on)
const struct { const char *key, *control, *load; } SWITCH[] = {
	{"KeyLevel", "hov_level", nullptr}, {"KeyHoldVS", "hov_vs", nullptr}, {"KeyLanding", "lt_land", "lt_land"}, {"KeyNav", "lights", "lights"},
	{"KeyStrobe", "lt_strobe", "lt_strobe"}, {"KeyCabin", "lt_cabin", "lt_cabin"}, {"TogParkBrk", "park_brk", nullptr},
	{"TogRx1Manual", "rx1_manual", nullptr}, {"TogRx1Start", "rx1_mstart", nullptr}, {"TogRx1Inhibit", "rx1_inhibit", nullptr},
	{"TogRx2Manual", "rx2_manual", nullptr}, {"TogRx2Start", "rx2_mstart", nullptr}, {"TogRx2Inhibit", "rx2_inhibit", nullptr},
	{"TogXfeed", "x_feed", nullptr}, {"TogRxPump", "rx_pump", nullptr}, {"KeyCountAudio", "rx_count", nullptr}, {"KeyCallouts", "callouts", nullptr},
	{"TogBattery", "bat", nullptr}, {"TogTieAB", "tie_ab", nullptr}, {"TogTieBE", "tie_b_ess", nullptr}, {"TogTieAE", "tie_a_ess", nullptr},
	{"TogAvionics", "avionics", nullptr}, {"TogHud", "hud", nullptr}, {"TogDispL", "mfd_l", nullptr}, {"TogDispR", "mfd_r", nullptr},
	{"TogMainV", "main_valves", nullptr}, {"TogHoverV", "aux_valves", nullptr}, {"TogRcsV", "rcs_valves", nullptr},
	{"TogHydraulic", "hydraulics", nullptr}, {"TogDump", "h2_dump", nullptr}, {"TogCabinPump", "cab_pump", nullptr},
	{"TogHeater", "cabin_heater", nullptr}, {"TogWindshield", "windshield", nullptr}, {"TogO2", "o2_reg", nullptr},
	{"TogScrubber", "scrubber", nullptr}, {"TogLockInner", "inner_valve", nullptr}, {"TogLockOuter", "outer_valve", nullptr},
	{"TogNoseInner", "nose_in", nullptr}, {"TogNoseOuter", "nose_out", nullptr}, {"TogCabVent", "cab_vent", nullptr},
	{"BrkAvionics", "cb_avionics", nullptr}, {"BrkHud", "cb_hud", nullptr}, {"BrkDispL", "cb_mfd_l", nullptr}, {"BrkDispR", "cb_mfd_r", nullptr},
	{"BrkO2", "cb_o2", nullptr}, {"BrkScrubber", "cb_scrubber", nullptr}, {"BrkRcsV", "cb_rcs", nullptr}, {"BrkMainV", "cb_main", nullptr},
	{"BrkRxPump", "cb_rx_pump", nullptr}, {"BrkBay", "cb_bay", nullptr}, {"BrkAuxV", "cb_aux", nullptr}, {"BrkHydraulic", "cb_hydraulics", nullptr},
	{"BrkCabinPump", "cb_cab_pump", nullptr}, {"BrkLights", "cb_lights", nullptr}, {"BrkHeater", "cb_heater", nullptr},
	{"BrkWindshield", "cb_windshield", nullptr},
	{"KeyDockLight", "lt_dock", "lt_dock"}, {"KeyFlood", "lt_flood", "lt_flood"}, {"KeyArea", "lt_area", "lt_area"}, {"TogBayPower", "bay_power", nullptr},
};
const struct { const char *key; int door; bool inverse; } DOOR[] = { // (inverse: the lever's lower end is open)
	{"TogRetro", DeltaGliderV::RCOVER, false}, {"LeverGear", DeltaGliderV::GEAR, true}, {"LeverAirbrake", DeltaGliderV::BRAKE, false},
	{"LeverNosecone", DeltaGliderV::NOSE, true}, {"TogHatch", DeltaGliderV::HATCH, false}, {"TogBay", DeltaGliderV::BAY, false},
};
const char *CAMKEY[DgvCameras::NCAM] = {"KeyCamOff", "KeyCamNose", "KeyCamBelly", "KeyCamBay", "KeyCamTail", "KeyCamApproach"};
const double CABIN_TEMP[5] = {285, 289, 293, 297, 300};  // [K] the CABIN TEMP rotary: 12, 16, 20, 24, 27 C
int CabinTempAt (double K) { int b = 0; for (int i = 1; i < 5; i++) if (std::fabs (K - CABIN_TEMP[i]) < std::fabs (K - CABIN_TEMP[b])) b = i; return b; }
const struct { const char *key; int mode; } HUDKEY[] = {
	{"KeyHudOff", HUD_NONE}, {"KeyHudOrbit", HUD_ORBIT},
	{"KeyHudSurf", HUD_SURFACE}, {"KeyHudDock", HUD_DOCKING},
};
bool Starts (const char *s, const char *with) { return !std::strncmp (s, with, std::strlen (with)); }
bool Seat (const std::string &id) { return id == "seat" || Starts (id.c_str (), "pax"); }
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
const struct { const char *key; int mode; } NAV[] = {
	{"KeyKillR", NAVMODE_KILLROT}, {"KeyHoldAtt", NAVMODE_HOLDATT}, {"KeyHrlvl", NAVMODE_HLEVEL},
	{"KeyProG", NAVMODE_PROGRADE}, {"KeyRetG", NAVMODE_RETROGRADE},
	{"KeyNmlP", NAVMODE_NORMAL}, {"KeyNmlM", NAVMODE_ANTINORMAL},
	{"KeyHoldAlt", NAVMODE_HOLDALT},
};

// The dock release's gas strut, the handle at x of its way: turned about its foot [rad], drawn out [m]; its arm about the handle's pin (1: the longest)
struct Strut { double turn, drawn, arm; };
Strut StrutAt (double x)
{
	using namespace dgvdock;
	static const Control &c = *std::find_if (CONTROL, CONTROL + NCONTROL, [](const Control &q) { return q.group == G_LeverDockRelease; });
	const VECTOR3 foot = STRUT_FOOT - c.pivot, head = STRUT_HEAD - c.pivot, rest = head - foot;   // (all in the plane the handle turns in)
	const double a = x * c.travel;
	const VECTOR3 now = head * cos (a) + crossp (c.axis, head) * sin (a) - foot, way = unit (now);
	return {std::asin (crossp (unit (rest), way).x), length (now) - length (rest), length (crossp (foot, way)) / length (head)};
}
}

DgvCockpit::DgvCockpit (DeltaGliderV &s) : ship (s), roam (s), loose (s), fit (s), knee (s, fit, loose), comfort (s, loose), safety (s, loose) {}

DgvCockpit::~DgvCockpit ()
{
	for (auto *m : moves) {
		if (m->Type () == MGROUP_TRANSFORM::ROTATE) delete (MGROUP_ROTATE*)m;
		else delete (MGROUP_TRANSLATE*)m;
	}
	for (Page &p : page) if (p.dyn) oapiDestroySurface (p.dyn);
	if (viewer) oapiDestroySurface (viewer);
}

int DgvCockpit::Find (const char *name) const
{
	const auto &parts = page[at].parts;
	for (size_t i = 0; i < parts.size (); i++) if (!std::strcmp (parts[i].name, name)) return (int)i;
	return -1;
}

template <class C, class D, class L> void DgvCockpit::Setup (Page &p, const C *c, int nc, const D *d, int nd, const L *l, int nl)
{
	for (int i = 0; i < nl; i++) p.lit.push_back ({l[i].name, l[i].group});
	p.shown.assign (nl, -1);
	for (int i = 0; i < nc; i++) {
		Part q = {c[i].name, c[i].quad, c[i].travel, c[i].stops};
		auto is = [&](const char *with) { return Starts (q.name, with); };
		std::unique_ptr<UINT[]> grp (new UINT[2]);
		grp[0] = c[i].group;
		UINT ngrp = 1;                                    // (a key's lit bar, a button's lamp move with it)
		for (int k = 0; k < nl && ngrp < 2; k++)
			if (std::string (l[k].name) == std::string ("Lit") + q.name || (is ("Btn") && std::string (l[k].name) == std::string ("Lamp") + (q.name + 3))) grp[ngrp++] = l[k].group;
		// throttles, knobs and wheels go both ways from where they are modelled: the state 0.5
		const bool main = is ("LeverMain"), turns = is ("Wheel") || is ("Knob"), rot = turns || is ("Tog") || is ("Guard") || is ("Rot") || is ("LeverDock");
		const double rest = main || turns ? 0.5 : 0, full = main ? 2 * q.travel : q.travel;
		if (is ("LeverGear") || is ("LeverAirbrake") || is ("LeverNosecone")) q.rate = 4;
		else if (is ("Lever") || turns) q.rate = 1e9;    // (a lever is where the hand is)
		else if (is ("Guard")) q.rate = 5;
		MGROUP_TRANSFORM *m = rot ? (MGROUP_TRANSFORM*)new MGROUP_ROTATE (p.mesh, grp.get (), ngrp, c[i].pivot, c[i].axis, (float)full)
			: (MGROUP_TRANSFORM*)new MGROUP_TRANSLATE (p.mesh, grp.get (), ngrp, c[i].axis * full);
		groups.push_back (std::move (grp));
		moves.push_back (m);
		q.anim = ship.CreateAnimation (rest);
		ship.AddAnimationComponent (q.anim, 0, 1, m);
		q.pos = q.want = rest;
		p.parts.push_back (q);
	}
	// the displays: texels a page pixel (0.62 mm), from the size of their quads
	const MESHGROUP *g = nd ? oapiMeshGroup (ship.GetMeshTemplate (p.mesh), d[0].group) : nullptr;
	for (int i = 0; i < nd; i++) {
		double scale = 2, x[2] = {0, 0};
		int found = 0;
		for (DWORD k = 0; g && k < g->nVtx; k++) {
			const NTVERTEX &v = g->Vtx[k];
			if (std::fabs (v.tv * p.H - d[i].y0) > 0.3) continue;
			if (std::fabs (v.tu * p.W - d[i].x0) < 0.3) x[0] = v.x, found |= 1;
			if (std::fabs (v.tu * p.W - d[i].x1) < 0.3) x[1] = v.x, found |= 2;
		}
		if (found == 3 && x[1] > x[0]) scale = (d[i].x1 - d[i].x0) / ((x[1] - x[0]) / (0.00062 * SCALE));
		p.glass.push_back ({d[i].name, d[i].x0, d[i].y0, d[i].x1, d[i].y1, scale});
	}
}

void DgvCockpit::Init (int id, UINT meshidx)
{
	Page &p = page[id];
	p.mesh = meshidx;
#define SETUP(n) p.parts0 = n::G_Parts, p.ink = n::G_Ink, p.tex = n::T_Dyn, p.W = n::DYN_W, p.H = n::DYN_H, Setup (p, n::CONTROL, n::NCONTROL, n::DISPLAY, n::NDISPLAY, n::LIT, n::NLIT)
	if (id == SYSTEMS) SETUP (dgvsys);
	else if (id == DOCKING) SETUP (dgvdock);
	else if (id == REACTORS) SETUP (dgvrx);
	else if (id == BAR) { p.parts0 = dgvbar::G_Parts, p.ink = dgvbar::G_Ink; Setup (p, dgvbar::CONTROL, dgvbar::NCONTROL, (const dgvpanel::Display*)nullptr, 0, dgvbar::LIT, dgvbar::NLIT); }
	else SETUP (dgvpanel);
#undef SETUP
	if (id == DOCKING) {                                   // the dock release's strut: the states are its turn [rad] and what is drawn out of it [m]
		static UINT grp[2] = {dgvdock::G_DockStrut, dgvdock::G_DockRod};
		moves.push_back (new MGROUP_ROTATE (p.mesh, grp, 1, dgvdock::STRUT_FOOT, _V(1,0,0), 1));
		ANIMATIONCOMPONENT_HANDLE foot = ship.AddAnimationComponent (strutTurn = ship.CreateAnimation (0), 0, 1, moves.back ());
		moves.push_back (new MGROUP_TRANSLATE (p.mesh, grp + 1, 1, unit (dgvdock::STRUT_HEAD - dgvdock::STRUT_FOOT)));
		ship.AddAnimationComponent (strutDraw = ship.CreateAnimation (0), 0, 1, moves.back (), foot);
	}
	if (id != MAIN) return;
	const UINT mesh = meshidx;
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
	auto lamp = [&](const VECTOR3 &p, double range) {
		LightEmitter *l = (LightEmitter*)ship.AddPointLight (p, range, 0.09, 0, 1, soft, soft, none);
		l->SetVisibility (LightEmitter::VIS_COCKPIT);
		l->Activate (false);
		return l;
	};
	fill = lamp (OnPanel (0, 0.35, 0.95), 3);
	for (int i = 0; i < 2; i++) lens[i] = lamp (_V(i ? 0.34 : -0.34, 1.60, 4.86), 2.6);
	lens[2] = lamp (_V(0, 1.05, 3.40), 2.0);
	lens[3] = lamp (_V(0, -0.15, 7.90), 3.0);
	lens[4] = lamp (_V(0, 0.42, 6.15), 1.5), lens[5] = lamp (_V(0, 0.30, 3.40), 1.2);
	for (int i = 0; i < 2; i++) room[i] = lamp (_V(0, 0.90, i ? 2.0 : 0.65), 2.4);
	const COLOUR4 red = {5e-3f, 4e-4f, 2.5e-4f, 0};
	for (int i = 0; i < 2; i++) {
		emer[i] = (LightEmitter*)ship.AddPointLight (dgvliving::ORIGIN + dgvliving::EMER[i], 2.4, 0.09, 0, 1, red, red, none);
		emer[i]->SetVisibility (LightEmitter::VIS_COCKPIT), emer[i]->Activate (false);
	}
	for (int i = 0; i < 4; i++) {
		read[i] = (LightEmitter*)ship.AddSpotLight (dgvliving::ORIGIN + dgvliving::READ[i].at, dgvliving::READ[i].dir, 2.2, 0.05, 0, 1, 45 * RAD, 95 * RAD, soft, soft, none);
		read[i]->SetVisibility (LightEmitter::VIS_COCKPIT), read[i]->Activate (false);
	}
	wash = lamp (_V(-0.64, 0.95, 2.40), 1.5);
	const COLOUR4 reading = {3.0e-2f, 2.7e-2f, 2.3e-2f, 0};
	for (int i = 0; i < 2; i++) {
		const person::Vec a = dgvloose::LAMP_AT[i], d = dgvloose::POD_DOWN;
		podLight[i] = (LightEmitter*)ship.AddSpotLight (_V(a.x + 0.014 * d.x, a.y + 0.014 * d.y, a.z + 0.014 * d.z), _V(0, -1, 0), 2.4, 0.05, 0, 1, 24 * RAD, 62 * RAD, reading, reading, none);
		podLight[i]->SetVisibility (LightEmitter::VIS_COCKPIT), podLight[i]->Activate (false);
	}
	for (int i = 0; i < 2; i++) suit[i] = lamp (_V(i ? -0.60 : 0.60, 0.28, 7.135), 1.0);
}

// Where the pages stand round the seat (DgvPanelSeat.h PLACE): turned to the pilot by yaw (right) and pitch (up), smaller
namespace {
struct Stand { VECTOR3 middle; MATRIX3 turn; double scale; };
Stand StandOf (int p)
{
	const auto &P = dgvseat::PLACE[p];
	const double a = P.yaw * RAD, b = P.pitch * RAD, sa = sin (a), ca = cos (a), sb = sin (b), cb = cos (b);
	const VECTOR3 X = _V(ca, 0, -sa), V = _V(sa * sb, cb, ca * sb), W = _V(-sa * cb, sb, -ca * cb), v = dgvpanel::V_AXIS, w = dgvpanel::W_AXIS;
	Stand s = {P.middle, {}, P.scale};                     // (the rotation that takes the modelled page's axes there)
	const double x[3] = {X.x, X.y, X.z}, y[3] = {V.x, V.y, V.z}, z[3] = {W.x, W.y, W.z};
	for (int i = 0; i < 3; i++) s.turn.data[3*i] = x[i], s.turn.data[3*i+1] = y[i] * v.y + z[i] * w.y, s.turn.data[3*i+2] = y[i] * v.z + z[i] * w.z;
	return s;
}
}

VECTOR3 DgvCockpit::InPlace (int p, const VECTOR3 &q) const
{
	if (p == MAIN || p == BAR) return q;
	const Stand s = StandOf (p);
	return s.middle + mul (s.turn, q - dgvpanel::ORIGIN) * s.scale;
}

void DgvCockpit::Place (int p) const
{
	if (p == MAIN || p == BAR) return;
	const Stand s = StandOf (p);
	ship.SetMeshTransform (page[p].mesh, InPlace (p, _V(0,0,0)), s.turn, s.scale);
}

// An area at the top of the view that works nothing: it keeps the menu bar out of the way (core: VirtualCockpit::ControlAtTop),
// until the pointer touches the screen's top edge. Over a windscreen it leaves the corners to the info boxes
void DgvCockpit::Top () const
{
	VECTOR3 dir = dgvpanel::W_AXIS * -1.0, eye = EyeAt ();
	if (oapiCameraInternal ()) {                         // (the head turns, and the eye moves with it)
		VECTOR3 g, p;
		MATRIX3 R;
		oapiCameraGlobalDir (&g), oapiCameraGlobalPos (&p);
		ship.GetRotationMatrix (R), ship.Global2Local (p, eye);
		dir = tmul (R, g);
	}
	VECTOR3 right = crossp (_V(0,1,0), dir);
	if (length (right) < 1e-3) return;
	normalise (right);
	const VECTOR3 up = crossp (dir, right);
	const double t = tan (oapiCameraAperture ()), half = 0.5;
	auto at = [&](double x, double y) { return eye + dir + right * (x * t) + up * (y * t); };
	oapiVCSetAreaClickmode_Quadrilateral (AID_TOP, at (-half, 0.99), at (half, 0.99), at (-half, 0.85), at (half, 0.85));
}

void DgvCockpit::Look (int p)
{
	if (!oapiCameraInternal ()) return;
	Turn (p == MAIN && view == SEAT ? _V(0, sin (LEVEL_LOOK), cos (LEVEL_LOOK)) : unit ((p == BOARD ? knee.Middle (true) : StandOf (p).middle) - EyeAt ()), p);   // (Main: as when one sits down)
}

void DgvCockpit::Turn (const VECTOR3 &to, int p)
{
	const VECTOR3 way[2] = {Camera ().dir, to};
	double yaw[2], pitch[2];
	for (int i = 0; i < 2; i++) yaw[i] = std::atan2 (way[i].x, way[i].z), pitch[i] = std::asin (std::clamp (way[i].y, -1.0, 1.0));
	if (view >= MODULE) yaw[1] = yaw[0] + std::remainder (yaw[1] - yaw[0], 2 * PI);   // (the short way round; in the seat past the windscreen)
	turnFrom[0] = yaw[0], turnFrom[1] = pitch[0], turnTo[0] = yaw[1], turnTo[1] = pitch[1], turning = 1, turnsTo = p;
}

bool DgvCockpit::PanelKey (int dir)
{
	if (!shown || view != SEAT || !oapiCameraInternal () || dir < 0 || dir > 3) return false;
	// from a console to the one to the left, right, above, below; -1: on to the neighbour position (the passenger's seat)
	static const int TO[5][4] = {{DOCKING, REACTORS, -1, SYSTEMS}, {DOCKING, REACTORS, MAIN, BOARD}, {-1, MAIN, MAIN, SYSTEMS}, {MAIN, -1, MAIN, SYSTEMS}, {DOCKING, MAIN, SYSTEMS, -1}};
	int on = turning > 0 ? turnsTo : LookedAt ();
	if (turning <= 0 && AtBoard (on)) on = BOARD;
	const int to = TO[on < 0 ? MAIN : on][dir];
	if (to < 0) return on >= 0 && dir != 0;
	Look (to);
	return true;
}

bool DgvCockpit::Checklist ()
{
	if (!shown || view >= PASSENGER) return false;
	const bool there = AtBoard (LookedAt ());
	knee.Toggle ();
	if (view == SEAT && (knee.Open () || there)) Look (knee.Open () ? BOARD : MAIN);   // (the eyes go with it, and ahead again)
	return true;
}

bool DgvCockpit::AtBoard (int page) const
{
	if (view != SEAT || !oapiCameraInternal ()) return false;
	const VECTOR3 dir = Camera ().dir, eye = EyeAt ();
	const double c = dotp (dir, unit (knee.Middle () - eye));
	return c > cos (20 * RAD) && (page < 0 || c > dotp (dir, unit (StandOf (page).middle - eye)));
}

int DgvCockpit::LookedAt () const
{
	if (!oapiCameraInternal ()) return -1;
	const VECTOR3 dir = Camera ().dir, eye = EyeAt ();
	int best = -1;
	double most = cos (28 * RAD);
	for (int p = MAIN; p < BAR; p++) if (const double c = dotp (dir, unit (StandOf (p).middle - eye)); c > most) most = c, best = p;
	return best;
}

void DgvCockpit::Lean ()
{
	if (view >= MODULE || !oapiCameraInternal ()) return;
	VECTOR3 g;
	MATRIX3 R;
	oapiCameraGlobalDir (&g);
	ship.GetRotationMatrix (R);
	const VECTOR3 dir = tmul (R, g);
	const double yaw = std::atan2 (dir.x, dir.z), t = std::clamp ((std::fabs (yaw) - 95 * RAD) / (45 * RAD), 0.0, 1.0);
	const double x = (yaw < 0 ? -0.32 : 0.32) * t * t * (3 - 2 * t);
	if (std::fabs (x - leant) < 1e-4) return;
	leant = x;
}

bool DgvCockpit::HasModule () const { return ship.Host ().Active () && ship.Host ().Sys ().Control ("module") != 0; }

VECTOR3 DgvCockpit::EyeAt () const
{
	return view == PASSENGER ? PASSENGER_EYE + _V(pax & 1 ? 1.24 : 0, 0, pax & 2 ? -0.62 : 0) : view >= MODULE ? (roam.Ready () ? roam.Eye () : AISLE) : Eye () + fit.EyeShift ();
}

bool DgvCockpit::Load (int id)
{
	if (id < 0 || id > FREE || (id == MODULE && !HasModule ())) return false;
	if (id < SEAT) id = SEAT;
	LetGo ();
	const bool was = shown;
	if (id >= MODULE) roam.Enter (id == MODULE ? MODULE_EYE : AISLE);
	if (id >= MODULE && !Free ()) freeAt = oapiGetSysTime ();
	view = id, at = MAIN, turning = 0;
	for (int i = 0; i < NPAGE; i++) {
		ship.SetMeshVisibilityMode (page[i].mesh, MESHVIS_VC);
		Place (i);
	}
	ship.SetMeshVisibilityMode (seat, MESHVIS_VC);
	if (id < MODULE) loose.PutBack ();                    // (sitting down: hands free)
	if (!was) loose.Calm ();
	loose.Show (true), fit.Show (true), comfort.Show (true), safety.Show (true);
	if (!was || length (EyeAt () - camera) > 2) glide = 1, camera = EyeAt ();
	else glide = 0, from = camera;                       // (from one place to the next: the head moves there)
	ship.SetCameraOffset (put = camera);
	ship.SetCameraCatchAngle (view >= MODULE ? 0 : 5 * RAD);
	ship.SetCameraStrapped (view < MODULE);               // (not floating about)
	fill->SetPosition (_V(0, 1.36, 5.55));
	ship.SetCameraDefaultDirection (_V(0, 0, 1));          // (level: the head turns about the upright)
	if (view >= MODULE) ship.SetCameraRotationRange (100, 100, 0.48 * PI, 0.48 * PI);   // (round and round)
	else ship.SetCameraRotationRange ((view == PASSENGER ? 0.55 : 0.9) * PI, 0.9 * PI, 0.5 * PI, 0.4 * PI);   // (a passenger: round by the aisle)
	// (left, right, above, below)
	const int next[FREE - SEAT + 1][4] = {{PASSENGER, -1, -1, -1}, {HasModule () ? MODULE : -1, SEAT, FREE, -1}, {-1, PASSENGER, -1, -1}, {PASSENGER, SEAT, -1, -1}};
	const int *to = next[view - SEAT];
	oapiVCSetNeighbours (to[0], to[1], to[2], to[3]);
	static VCMFDSPEC mfd[2] = {};
	const UINT mesh = page[MAIN].mesh;
	mfd[0].nmesh = mfd[1].nmesh = mesh, mfd[0].ngroup = dgvpanel::G_MfdLDisplay, mfd[1].ngroup = dgvpanel::G_MfdRDisplay;
	oapiVCRegisterMFD (MFD_LEFT, &mfd[0]);
	oapiVCRegisterMFD (MFD_RIGHT, &mfd[1]);
	if (hud.size > 0 && view < PASSENGER) oapiVCRegisterHUD (&hud);
	oapiVCRegisterArea (AID_TOP, PANEL_REDRAW_NEVER, PANEL_MOUSE_IGNORE);   // (first, so that a control on it is found over it)
	auto fitting = [](int i) { oapiVCRegisterArea (AID_FIT + i, PANEL_REDRAW_NEVER, PANEL_MOUSE_LBDOWN | PANEL_MOUSE_LBUP); };
	if (view == SEAT || view == PASSENGER) for (int i = 0; i < DgvFit::VISOR; i++) fitting (i);   // (the shades: at the windows, behind all else)
	if (view == SEAT) for (int i = 0; i < 7; i++) oapiVCRegisterArea (AID_CABIN + i, PANEL_REDRAW_NEVER, PANEL_MOUSE_LBDOWN | PANEL_MOUSE_LBUP);
	Top ();
	for (int p = 0; p < NPAGE; p++) if (view < PASSENGER) {   // (out of a passenger's reach)
		const auto &parts = page[p].parts;
		for (size_t i = 0; i < parts.size (); i++) {
			const int aid = AID_CONTROL + p * AID_PAGE + (int)i;
			VECTOR3 q[4];
			for (int k = 0; k < 4; k++) q[k] = InPlace (p, parts[i].quad[k]);
			oapiVCRegisterArea (aid, PANEL_REDRAW_NEVER, PANEL_MOUSE_LBDOWN | PANEL_MOUSE_LBPRESSED | PANEL_MOUSE_LBUP | PANEL_MOUSE_RBDOWN | PANEL_MOUSE_RBPRESSED | PANEL_MOUSE_RBUP);
			oapiVCSetAreaClickmode_Quadrilateral (aid, q[0], q[1], q[2], q[3]);
		}
	}
	if (view == SEAT || view == PASSENGER) for (int i = DgvFit::VISOR; i < DgvFit::NTHING; i++) fitting (i);
	if (view < PASSENGER) oapiVCRegisterArea (AID_KNEE, PANEL_REDRAW_NEVER, PANEL_MOUSE_LBDOWN);
	if (view >= MODULE) {
		oapiVCRegisterArea (AID_VIEW, PANEL_REDRAW_NEVER, PANEL_MOUSE_LBDOWN | PANEL_MOUSE_LBPRESSED | PANEL_MOUSE_LBUP);
		for (int p = 0; p < NPAGE; p++) for (size_t i = 0; i < page[p].parts.size (); i++) if (TwoButtons (page[p].parts[i].name))   // (over the view's: elsewhere the right button turns the head)
			oapiVCRegisterArea (AID_CONTROL + p * AID_PAGE + (int)i, PANEL_REDRAW_NEVER, PANEL_MOUSE_LBDOWN | PANEL_MOUSE_LBPRESSED | PANEL_MOUSE_LBUP | PANEL_MOUSE_RBDOWN | PANEL_MOUSE_RBPRESSED | PANEL_MOUSE_RBUP);
		Pointer ();
	}
	leant = 0;
	shown = fresh = seated = true;
	look[0] = view == MODULE ? PI : 0, look[1] = view == SEAT ? LEVEL_LOOK : (view >= MODULE ? -10 : -4) * RAD;
	oapiCameraSetCockpitHome (look[0], look[1]);
	Hull (false);
	return true;
}

void DgvCockpit::Leave ()
{
	if (!shown) return;
	shown = false;
	LetGo ();
	for (LightEmitter *l : flood) l->Activate (false);
	fill->Activate (false);
	for (LightEmitter *l : lens) l->Activate (false);
	for (LightEmitter *l : room) l->Activate (false);
	for (LightEmitter *l : emer) l->Activate (false);
	for (LightEmitter *l : podLight) l->Activate (false);
	loose.PutBack (), loose.Show (false), fit.Show (false), comfort.Show (false), safety.Show (false);
	knee.Show (false), knee.Step (0);
	if (hiss) oapiAudioStop (hiss), hiss = 0, hissNow = 0;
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
	Group (0, dgvhull::G_LampCabin, show);
	for (int g : {dgvhull::G_Structure, dgvhull::G_Hatch, dgvhull::G_Hatch_mech, dgvhull::G_Inner, dgvhull::G_MechFwd}) Group (0, g, show);
}

void DgvCockpit::VisualCreated (VISHANDLE vis)
{
	visual = vis;
	fresh = true;
	fit.VisualCreated (vis), knee.VisualCreated (vis), comfort.VisualCreated (vis), safety.VisualCreated (vis);
	if (shown) Hull (false);
}

void DgvCockpit::Group (UINT m, UINT group, bool show)
{
	DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, m) : nullptr;
	if (!dev) return;
	GROUPEDITSPEC ge = {};
	ge.flags = show ? GRPEDIT_DELUSERFLAG : GRPEDIT_ADDUSERFLAG;
	ge.UsrFlag = m ? 0x2 : 0x10000000;                   // (hidden; the hull's: hidden from the cockpit only, VkMesh::GRP_OUTSIDE - the outside cameras see them)
	oapiEditMeshGroup (dev, group, &ge);
}

void DgvCockpit::Lit (const std::string &name, bool on)
{
	Page &p = page[at];
	const std::string bar = "Lit" + name, lamp = "Lamp" + (name.compare (0, 3, "Btn") ? name : name.substr (3));
	for (size_t i = 0; i < p.lit.size (); i++) {
		if (p.lit[i].first != bar && p.lit[i].first != lamp) continue;
		if (AllLamps ()) on = true;
		if (p.shown[i] == (int)on) return;
		p.shown[i] = on;
		Group (p.mesh, p.lit[i].second, on);
		return;
	}
}

void DgvCockpit::Want (const char *name, double pos)
{
	const int i = Find (name);
	if (i >= 0) page[at].parts[i].want = pos;
}

void DgvCockpit::LetGo ()
{
	for (int i = 0; i < 2; i++) if (held == (i ? "BtnRx2Hold" : "BtnRx1Hold")) ship.Host ().SetControl (i ? "rx2_cool" : "rx1_cool", 0);
	if (held == "LeverBrakeL" || held == "LeverBrakeR") ship.SetWheelbrakeLevel (0);
	held.clear ();
	grab = -1, throws = false;
	if (fit.Hand () >= 0) fit.LetGo ();
}

int DgvCockpit::RxMode (int rx) const { return Sw (rx ? "rx2" : "rx1") != 0 ? 1 + (int)std::lround (Sw (rx ? "rx2_mode" : "rx1_mode")) : 0; }

bool DgvCockpit::SetRxMode (int rx, int pos)
{
	auto &h = ship.Host ();
	if (pos > 0) h.SetControl (rx ? "rx2_mode" : "rx1_mode", pos - 1);
	return h.SetControl (rx ? "rx2" : "rx1", pos > 0 ? 1 : 0);
}

// ==============================================================
// The pilot's hands

void DgvCockpit::Lever (const std::string &name, double y, bool both)
{
	const double up = std::clamp (1 - y, 0.0, 1.0);        // 0 at the slot's lower end
	if (name == "LeverHover" && ship.Host ().Active () && ship.Host ().Sys ().Control ("hov_vs") != 0) ship.Host ().SetControl ("hov_vs", 0); // (the hand takes it back)
	if (name == "LeverHover") { ship.SetThrusterGroupLevel (THGROUP_HOVER, up < 0.04 ? 0 : (up - 0.04) / 0.96); return; }
	const double zero = dgvpanel::MAIN_RETRO / (dgvpanel::MAIN_RETRO + page[at].parts[Find (name.c_str ())].travel);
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
	if (name == "TogLockInner" || name == "TogLockOuter") { ship.ToggleAirlock (name == "TogLockInner" ? osys::Airlock::INNER : osys::Airlock::OUTER); return; }
	if (name == "TogNoseInner" || name == "TogNoseOuter") { ship.ToggleNose (name == "TogNoseInner" ? osys::Airlock::INNER : osys::Airlock::OUTER); return; }
	if (name == "TogCabVent") { ship.ToggleCabinVent (); return; }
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
	for (auto &k : DOOR) if (name == k.key) { ship.Command ((DeltaGliderV::DoorId)k.door, ship.door[k.door].target < 0.5); return; }
	if (name == "TogRadiator") { ship.ToggleRadiator (); return; }
	if (name == "TogGimbalAuto") { ship.SetGimbalAuto (!ship.GimbalAuto ()); return; }
	if (name == "KeyVector") {
		if (!ship.GimbalAuto ()) ship.Notice ("Set gimbal control to AUTO for thrust vectoring");
		else ship.SetVectoring (!ship.Vectoring ());
		return;
	}
	if (name == "KeyGimbal") { ship.GimbalWindow (); return; }
	if (name == "BtnAutoStart") { ship.Host ().QuickStart (); return; }
	if (name == "TogShutdown") { ship.MasterShutdown (); lifted.erase ("Shutdown"); return; }   // (its guard falls shut)
	if (name == "BtnRx1Scram" || name == "BtnRx2Scram") { const int i = name[5] - '1'; scram[i] = ship.Host ().SetControl (i ? "rx2_scram" : "rx1_scram", 1); return; }
	if (name == "BtnRx1Hold" || name == "BtnRx2Hold") { ship.Host ().SetControl (name[5] == '2' ? "rx2_cool" : "rx1_cool", 1); return; }
	if (name == "KeyPayload") { ship.PayloadWindow (); return; }
	if (Starts (name.c_str (), "KeySlot")) { if (Power ("avionics")) ship.ChooseCargo (name[7] - '0'); return; }
	if (Starts (name.c_str (), "KeyFn")) { if (Power ("avionics")) ship.CargoFunction (ship.CargoSlot (), name[5] - '0'); return; }
	if (name == "KeyArm") { const int k = ship.CargoSlot (); ship.ArmCargo (k, !ship.CargoArmed (k)); return; }
	if (name == "BtnRelease") { ship.ReleaseCargo (ship.CargoSlot ()); return; }
	if (name == "LeverDockRelease") { drawing = true; return; }   // (it undocks at the end of its way: StepPage)
	for (int i = 0; i < DgvCameras::NCAM; i++) if (name == CAMKEY[i]) { ship.cameras.at = i; return; }
	if (name == "KeyExtViewer") { ViewerKey (); return; }
	if (name == "KeyApproach") { ApproachKey (); return; }
	if (Starts (name.c_str (), "Mfd")) {
		const int mfd = name[3] == 'R' ? MFD_RIGHT : MFD_LEFT;
		const std::string k = name.substr (4);
		if (k == "Pwr") oapiToggleMFD_on (mfd);
		else if (k == "Sel") oapiSendMFDKey (mfd, OAPI_KEY_F1);
		else if (k == "Mnu") oapiSendMFDKey (mfd, OAPI_KEY_GRAVE);
		return;
	}
}

bool DgvCockpit::Mouse (int id, int event, const VECTOR3 &m)
{
	if (grab >= 0 && (event & PANEL_MOUSE_LBUP)) {
		if (grabbed < 0.3) ship.pod.lamp[grab] = !ship.pod.lamp[grab], oapiAudioClick (1);
		grab = -1;
		return true;
	}
	if (fit.Hand () >= 0 && (event & PANEL_MOUSE_LBUP)) { fit.LetGo (); return true; }
	if (id == AID_KNEE) { if (!ship.Host ().CrewLocked () && (event & PANEL_MOUSE_LBDOWN)) { if (view == SEAT && knee.Usable () && turning <= 0 && !AtBoard (-1)) Look (BOARD); else if (knee.Stowed () || knee.Stows (m.x, m.y)) Checklist (); else if (knee.Usable ()) knee.Click (m.x, m.y); } return true; }   // (out, but at the edge of the view: the eyes to it first)
	if (id >= AID_FIT && id < AID_FIT + DgvFit::NTHING) { if (!ship.Host ().CrewLocked () && (event & PANEL_MOUSE_LBDOWN)) fit.Grab (id - AID_FIT); return true; }
	if (id >= AID_CABIN && id < AID_VIEW) {                // from the pilot's seat: the mascot, the pod
		if (ship.Host ().CrewLocked () || !(event & PANEL_MOUSE_LBDOWN)) return false;
		if (id == AID_CABIN) return loose.Click (loose.Count () - 1, Camera ().dir);
		if (id == AID_CABIN + 5) return safety.Click (DgvSafety::BOXES);   // (the pilot's mask box, his mask)
		if (id == AID_CABIN + 6) return safety.Click (safety.Worn () ? DgvSafety::WORN : DgvSafety::MASK + 4);
		return Use ((id < AID_CABIN + 3 ? "pod_lamp" : "pod_vent") + std::to_string ((id - AID_CABIN - 1) % 2));
	}
	if (id == AID_VIEW) {                                  // out of the seat: a ray from the eye
		if (ship.Host ().CrewLocked ()) return false;
		const double x = 2 * m.x - 1, y = 1 - 2 * m.y;
		if (event & PANEL_MOUSE_LBDOWN) {
			const Pick q = At (x, y);
			grip = q.part, gripPage = q.page;
			if (q.knee) { knee.Click (q.u, q.v); return true; }
			if (q.fit >= 0) { fit.Grab (q.fit); return true; }
			if (q.part >= 0) return Work (q.page, q.part, event, _V(q.u, q.v, 0));
			if (q.held) { if (!comfort.UseHeld ()) loose.Draw (throws = true); return true; }
			if (q.drop >= 0) { comfort.TouchDrop (q.drop, sight.dir); return true; }
			if (q.loose >= 0) return loose.Click (q.loose, sight.dir);
			const bool way = q.seen.thing && (Starts (q.seen.thing->id.c_str (), "lock_") || Starts (q.seen.thing->id.c_str (), "nose_"));   // (a hatch: also with the extinguisher in hand)
			if (safety.Fights (q.safe) && !way && !(Rack (q) && loose.Slot (q.seen.at) >= 0)) { safety.Spray (true); return true; }
			if (q.safe >= 0) return safety.Click (q.safe);
			if (q.key >= 0) { comfort.Press (q.key % DgvComfort::NKEY, q.key / DgvComfort::NKEY); return true; }
			if (Rack (q)) if (const int i = loose.Slot (q.seen.at); i >= 0) return loose.Out (i) ? loose.Return (i) : loose.Click (i, sight.dir);
			if (comfort.CameraHeld ()) { comfort.Shoot (); return true; }
			if (q.seen.dist > 0 && q.seen.dist < 1.4 && comfort.UsePlace (q.seen.at)) return true;
			if (q.seen.thing && !(loose.Held () >= 0 && Seat (q.seen.thing->id))) return Use (q.seen.thing->id);   // (hands full: nobody sits down)
			if (loose.Held () >= 0) loose.Draw (throws = true);
			return throws;
		}
		if (safety.Spraying () && (event & PANEL_MOUSE_LBUP)) { safety.Spray (false); return true; }
		if (throws && (event & PANEL_MOUSE_LBUP)) {
			loose.LetGo (unit (sight.dir + sight.right * (x * sight.tx) + sight.up * (y * sight.ty)));
			throws = false;
			return true;
		}
		if (grip < 0) return false;
		double u = 0.5, v = 0.5, t;
		OnQuad (gripPage, grip, sight.eye, unit (sight.dir + sight.right * (x * sight.tx) + sight.up * (y * sight.ty)), u, v, t);
		const bool ok = Work (gripPage, grip, event, _V(std::clamp (u, 0.0, 1.0), std::clamp (v, 0.0, 1.0), 0));
		if (event & PANEL_MOUSE_LBUP) grip = -1;
		return ok;
	}
	int i = id - AID_CONTROL, p = i < 0 ? 0 : i / AID_PAGE;
	i -= p * AID_PAGE;
	if (view >= MODULE) {
		if (i < 0 || p >= NPAGE || i >= (int)page[p].parts.size ()) return false;
		if (event & (PANEL_MOUSE_LBDOWN | PANEL_MOUSE_RBDOWN)) grip = InReach (p, i, m.x, m.y) ? i : -1, gripPage = p;
		if (grip != i || gripPage != p) return false;
		const bool ok = Work (p, i, event, m);
		if (event & (PANEL_MOUSE_LBUP | PANEL_MOUSE_RBUP)) grip = -1;
		return ok;
	}
	if (view >= PASSENGER) return false;
	if (i < 0 || p >= NPAGE || i >= (int)page[p].parts.size ()) return false;
	return Work (p, i, event, m);
}

bool DgvCockpit::Work (int p, int i, int event, const VECTOR3 &m)
{
	at = p;
	if (event & (PANEL_MOUSE_LBDOWN | PANEL_MOUSE_RBDOWN)) touched = p * 1000 + i;
	if (touchOnly) return true;
	const Part &part = page[at].parts[i];
	std::string name = part.name;
	const bool down = event & (PANEL_MOUSE_LBDOWN | PANEL_MOUSE_RBDOWN), up = event & (PANEL_MOUSE_LBUP | PANEL_MOUSE_RBUP);
	if (ship.Host ().CrewLocked ()) return false;
	const bool right = event & (PANEL_MOUSE_RBDOWN | PANEL_MOUSE_RBPRESSED | PANEL_MOUSE_RBUP);
	if (name == "LeverBrakeL" || name == "LeverBrakeR") {  // springs back when let go; the right button: both
		ship.SetWheelbrakeLevel (up ? 0 : std::clamp ((m.y - 0.1) / 0.7, 0.0, 1.0), right ? 0 : name == "LeverBrakeL" ? 1 : 2);
		return true;
	}
	if (name == "LeverRx1Drums" || name == "LeverRx2Drums") {
		if (!up) ship.Host ().SetControl (name[7] == '2' ? "rx2_drums" : "rx1_drums", std::clamp ((0.94 - m.y) / 0.88, 0.0, 1.0));
		return true;
	}
	// a guarded switch: the first click lifts the guard, the next work the switch; the right button shuts the guard, which
	// puts the switch back
	const bool isGuard = !name.compare (0, 5, "Guard");
	if (isGuard || (!name.compare (0, 3, "Tog") && Has ("Guard" + name.substr (3)))) {
		if (!down) return true;
		const std::string item = name.substr (isGuard ? 5 : 3);
		const char *control = nullptr;
		for (auto &k : SWITCH) if ("Tog" + item == k.key) control = k.control;
		const bool on = control && Sw (control) != 0;
		if (event & PANEL_MOUSE_RBDOWN) { lifted.erase (item); if (on) Press ("Tog" + item); }
		else if (!on && !lifted.count (item)) lifted.insert (item);
		else lifted.insert (item), Press ("Tog" + item);
		return true;
	}
	if (!name.compare (0, 9, "LeverMain") || name == "LeverHover") { if (!up) Lever (name, m.y, !right); return true; }
	if (!name.compare (0, 3, "Rot")) {                     // the left half a step back, the right half a step on
		if (!down) return true;
		const int dir = m.x < 0.5 ? -1 : 1;
		if (name == "RotRx1Mode" || name == "RotRx2Mode") { const int r = name[5] - '1'; SetRxMode (r, std::clamp (RxMode (r) + dir, 0, 4)); }
		else if (name == "RotCabinTemp") ship.Host ().SetControl ("cabin_temp_set", CABIN_TEMP[std::clamp (CabinTempAt (Sw ("cabin_temp_set")) + dir, 0, 4)]);
		else if (name == "RotRcsMode") ship.SetAttitudeMode (std::clamp (ship.GetAttitudeMode () + dir, 0, 2));
		else ship.SetADCtrlMode (dir > 0 ? 7 : 0);
		return true;
	}
	if (!name.compare (0, 4, "Knob") || !name.compare (0, 5, "Wheel")) { // left half (the trim: upper): less, right half: more, while held
		if (up) return true;
		const double dt = down ? 0.02 : std::min (0.1, oapiGetSysStep ()), dir = (name == "WheelTrim" ? m.y : m.x) < 0.5 ? -1 : 1;
		if (name == "KnobPanel") light = std::clamp (light + dir * dt * 0.6, 0.0, 1.0);
		else if (name == "KnobHudBrt") oapiSetHUDIntensity (std::clamp (oapiGetHUDIntensity () + dir * dt * 0.6, 0.0, 1.0));
		else if (name == "WheelTrim") {
			ship.SetControlSurfaceLevel (AIRCTRL_ELEVATORTRIM, std::clamp (ship.GetControlSurfaceLevel (AIRCTRL_ELEVATORTRIM) + dir * dt * 0.25, -1.0, 1.0));
			trimAt += dir * dt * 0.15;
		} else if (name == "WheelZoom") {
			ship.cameras.Zoom (std::exp (dir * dt * 1.2));
			zoomAt -= dir * dt * 0.15;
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
	if (up) LetGo ();
	else held = name;
	return true;
}

// ==============================================================
// Out of the seat

DgvCockpit::Sight DgvCockpit::Camera () const
{
	VECTOR3 g, p;
	MATRIX3 R;
	Sight s;
	oapiCameraGlobalDir (&g), oapiCameraGlobalPos (&p);
	ship.GetRotationMatrix (R), ship.Global2Local (p, s.eye);
	s.dir = tmul (R, g);
	const double c = std::max (1e-6, std::hypot (s.dir.x, s.dir.z));
	s.right = _V(s.dir.z / c, 0, -s.dir.x / c);
	s.up = crossp (s.dir, s.right);
	DWORD w = 16, h = 9, bpp;
	oapiGetViewportSize (&w, &h, &bpp);
	s.ty = tan (oapiCameraAperture ()), s.tx = s.ty * w / std::max<DWORD> (h, 1);
	return s;
}

void DgvCockpit::PutCamera (double dt)
{
	if (!oapiCameraInternal ()) return;
	const VECTOR3 to = EyeAt () + _V(leant, 0, 0);
	glide = std::min (1.0, glide + dt / 0.8);
	camera = glide < 1 ? from + (to - from) * (glide * glide * (3 - 2 * glide)) : to;
	VECTOR3 o = camera;
	if (view >= MODULE) {                                  // (the core turns the head about the neck; out here the eye itself stays where it is, clear of the walls)
		const VECTOR3 d = Camera ().dir;
		const double ct = std::max (1e-6, std::hypot (d.x, d.z)), st = d.y, sp = -d.x / ct, cp = d.z / ct;
		o -= _V(0.1 * sp * st - 0.08 * sp * ct, 0.1 * ct + 0.08 * st - 0.1, -0.1 * cp * st + 0.08 * cp * ct - 0.08);
	}
	if (length (o - put) > 1e-5) ship.SetCameraOffset (put = o);
}

void DgvCockpit::Pointer ()
{
	if (view < MODULE || !oapiCameraInternal ()) return;
	sight = Camera ();
	const Sight &s = sight;
	auto at = [&](double x, double y) { return s.eye + s.dir + s.right * (x * s.tx) + s.up * (y * s.ty); };
	oapiVCSetAreaClickmode_Quadrilateral (AID_VIEW, at (-1, 1), at (1, 1), at (-1, -1), at (1, -1));
	for (int p = 0; p < NPAGE; p++) for (size_t i = 0; i < page[p].parts.size (); i++) if (TwoButtons (page[p].parts[i].name)) {
		VECTOR3 q[4];
		for (int k = 0; k < 4; k++) q[k] = InPlace (p, page[p].parts[i].quad[k]);
		if (!InReach (p, (int)i, 0.5, 0.5)) {                // (out of the way: behind the head)
			const VECTOR3 o = s.eye - s.dir;
			q[0] = o, q[1] = o + s.right * 0.001, q[2] = o - s.up * 0.001, q[3] = q[1] - s.up * 0.001;
		}
		oapiVCSetAreaClickmode_Quadrilateral (AID_CONTROL + p * AID_PAGE + (int)i, q[0], q[1], q[2], q[3]);
	}
}

bool DgvCockpit::TwoButtons (const char *name) { return Starts (name, "Guard") || Starts (name, "LeverMain") || Starts (name, "LeverBrake"); }

bool DgvCockpit::InReach (int p, int i, double u, double v)
{
	using namespace dgvcabin;
	VECTOR3 q[3];
	for (int k = 0; k < 3; k++) q[k] = InPlace (p, page[p].parts[i].quad[k]);
	const VECTOR3 to = q[0] + (q[1] - q[0]) * u + (q[2] - q[0]) * v - sight.eye;
	const double d = length (to);
	if (d > 1.2 || d < 1e-3) return false;
	const DgvRoam::Seen seen = roam.Look (to / d);
	const int on = seen.part == PANEL ? MAIN : seen.part == PAGE_SYS ? SYSTEMS : seen.part == PAGE_DOCK ? DOCKING : seen.part == PAGE_RX ? REACTORS : seen.part == STRIP ? BAR : -1;
	return on == p && std::fabs (seen.dist - d) < 0.06;
}

bool DgvCockpit::OnQuad (int p, int i, const VECTOR3 &eye, const VECTOR3 &dir, double &u, double &v, double &dist) const
{
	VECTOR3 q[3];
	for (int k = 0; k < 3; k++) q[k] = InPlace (p, page[p].parts[i].quad[k]);
	const VECTOR3 a = q[1] - q[0], b = q[2] - q[0], n = crossp (a, b);
	const double d = dotp (n, dir);
	if (std::fabs (d) < 1e-12) return false;
	dist = dotp (n, q[0] - eye) / d;
	const VECTOR3 r = eye + dir * dist - q[0];
	u = dotp (r, a) / dotp (a, a), v = dotp (r, b) / dotp (b, b);
	return dist > 0 && u >= 0 && u <= 1 && v >= 0 && v <= 1;
}

DgvCockpit::Pick DgvCockpit::At (double x, double y)
{
	using namespace dgvcabin;
	Pick k;
	const VECTOR3 dir = unit (sight.dir + sight.right * (x * sight.tx) + sight.up * (y * sight.ty));
	k.seen = roam.Look (dir);
	if ((k.held = loose.OverHeld (sight.eye, dir))) return k;
	k.drop = comfort.DropAt (sight.eye, dir, std::min (1.3, k.seen.dist > 0 ? k.seen.dist : 1.3));
	if (k.drop >= 0) return k;
	if (safety.Worn () && y < -0.62 && std::fabs (x) * sight.tx < 0.5 * sight.ty) { k.safe = DgvSafety::WORN; return k; }
	if ((k.safe = safety.MaskAt (sight.eye, dir, std::min (1.3, k.seen.dist > 0 ? k.seen.dist : 1.3))) >= 0) return k;
	k.loose = loose.Look (sight.eye, dir, std::min (1.3, k.seen.dist > 0 ? k.seen.dist + 0.01 : 1.3));
	if (k.loose >= 0) return k;
	if ((k.seen.part == COMFORT || k.seen.part == BOARD) && k.seen.dist < 1.3 && (k.key = comfort.KeyAt (k.seen.at)) >= 0) return k;
	if (k.seen.dist > 0 && k.seen.dist < 1.4 && !(k.seen.part == SAFE && loose.Slot (k.seen.at) >= 0) && (k.safe = safety.At (k.seen.part, k.seen.at)) >= 0) return k;
	const double before = k.seen.dist > 0 ? k.seen.dist + 0.03 : 9;
	double fd = before;
	k.fit = fit.Look (sight.eye, dir, fd);
	if (VECTOR3 q[4]; knee.Usable ()) {
		knee.Quad (q);
		const VECTOR3 a = q[1] - q[0], b = q[2] - q[0], n = crossp (b, a), r = sight.eye - q[0];   // (n: towards its reader)
		const double c = dotp (n, dir), t = c < 0 ? -dotp (n, r) / c : -1;
		const VECTOR3 at = r + dir * t;
		const double u = dotp (at, a) / dotp (a, a), v = dotp (at, b) / dotp (b, b);
		if (t > 0 && t < std::min (1.2, before) && u >= 0 && u <= 1 && v >= 0 && v <= 1) { k.knee = true, k.fit = -1, k.u = u, k.v = v; return k; }
	}
	if (k.fit >= 0) return k;
	const int p = k.seen.part == PANEL ? MAIN : k.seen.part == PAGE_SYS ? SYSTEMS : k.seen.part == PAGE_DOCK ? DOCKING : k.seen.part == PAGE_RX ? REACTORS : k.seen.part == STRIP ? BAR : -1;
	if (p < 0 || k.seen.dist > 1.2) return k;
	double best = 0.06;                                    // [m] a control's face from what the ray met
	for (size_t i = 0; i < page[p].parts.size (); i++) {
		double u, v, t;
		if (!OnQuad (p, (int)i, sight.eye, dir, u, v, t) || std::fabs (t - k.seen.dist) > best) continue;
		best = std::fabs (t - k.seen.dist) + 1e-9, k.page = p, k.part = (int)i, k.u = u, k.v = v;
	}
	return k;
}

std::string DgvCockpit::Under (double x, double y)
{
	if (!Points () || ship.Host ().CrewLocked ()) return "";
	if (!Free ()) {                                       // (seated: the panel speaks for itself; the rest)
		const Sight s = Camera ();
		const VECTOR3 dir = unit (s.dir + s.right * (x * s.tx) + s.up * (y * s.ty));
		double d = 9;
		if (view == SEAT) {
			auto over = [&](const VECTOR3 &c, double r) { const VECTOR3 to = c - s.eye; const double t = dotp (to, dir); return t > 0 && length (to - dir * t) < r; };
			for (int i = 0; i < 2; i++) {
				const person::Vec l = dgvloose::LAMP_AT[i], v = dgvloose::VENT_AT[i];
				if (over (_V(l.x, l.y, l.z), 0.030)) return ship.pod.lamp[i] ? "Reading lamp off (hold to aim)" : "Reading lamp on (hold to aim)";
				if (over (_V(v.x, v.y, v.z), 0.035)) return ship.pod.vent[i] ? "Close the air outlet" : "Open the air outlet";
			}
			if (safety.Worn () ? y < -0.62 && std::fabs (x) * s.tx < 0.5 * s.ty : safety.MaskOut (4) && over (safety.MaskPlace (4), 0.06)) return safety.Words (safety.Worn () ? DgvSafety::WORN : DgvSafety::MASK + 4);
			if (over (MASK_BOX, 0.07)) return safety.Words (DgvSafety::BOXES);
			if (over (loose.At (loose.Count () - 1), 0.05)) return loose.Words (loose.Count () - 1);
			if (knee.Stowed () && over (knee.Middle (), BOARD_R)) return "Take the kneeboard";
			if (VECTOR3 q[4]; knee.Usable ()) {
				knee.Quad (q);
				if (over ((q[1] + q[2]) * 0.5, 0.12)) return "";
			}
		}
		return fit.Words (fit.Look (s.eye, dir, d));
	}
	const Pick q = At (x, y);
	if (q.knee) return "";
	if (q.fit >= 0) return fit.Words (q.fit);
	if (q.held) { const std::string s = comfort.HeldWords (); return s.empty () ? "Release the " + comfort.Name (loose.Held ()) + " (hold to throw)" : s; }
	if (q.drop >= 0) return comfort.DropWords (q.drop);
	if (q.loose >= 0) return loose.Words (q.loose);
	const bool way = q.seen.thing && (Starts (q.seen.thing->id.c_str (), "lock_") || Starts (q.seen.thing->id.c_str (), "nose_"));
	if (safety.Fights (q.safe) && !way && !(Rack (q) && loose.Slot (q.seen.at) >= 0)) return safety.Charge () > 0 ? "Hold to spray (" + std::to_string ((int)std::lround (safety.Charge () * 100)) + "%)" : "Extinguisher empty";
	if (q.safe >= 0) return safety.Words (q.safe);
	if (q.key >= 0) return comfort.KeyWords (q.key);
	if (q.part >= 0) return "";
	if (Rack (q)) if (const int i = loose.Slot (q.seen.at); i >= 0) return loose.SlotWords (i);
	if (comfort.CameraHeld ()) return "Take a photo";
	if (q.seen.dist > 0 && q.seen.dist < 1.4) if (const std::string s = comfort.PlaceWords (q.seen.at); !s.empty ()) return s;
	if (q.seen.thing && !(loose.Held () >= 0 && Seat (q.seen.thing->id))) return q.seen.thing->words;
	return loose.Held () >= 0 ? "Release the " + comfort.Name (loose.Held ()) + " (hold to throw)" : "";
}

bool DgvCockpit::Use (const std::string &id)
{
	using osys::Airlock;
	auto clear = [&](dgvcabin::Part p) { if (roam.InWay (p)) { ship.Notice ("You are blocking the door"); return false; } return true; };
	if (id == "seat") { oapiSetPanel (SEAT); return true; }
	if (Starts (id.c_str (), "pax")) { pax = id[3] - '0'; oapiSetPanel (PASSENGER); return true; }
	if (id == "lock_in") return clear (dgvcabin::LOCK_IN) && ship.ToggleAirlock (Airlock::INNER);
	if (id == "lock_out") return clear (dgvcabin::LOCK_OUT) && ship.ToggleAirlock (Airlock::OUTER);
	if (id == "nose_in") return clear (dgvcabin::NOSE_IN) && ship.ToggleNose (Airlock::INNER);
	if (id == "nose_out") return clear (dgvcabin::PETAL) && ship.ToggleNose (Airlock::OUTER);
	if (ship.Suits ().Toggle (id.c_str ())) return true;
	if (Starts (id.c_str (), "pod_lamp")) { grab = id[8] - '0', grabbed = 0; return true; }   // (a click: on or off; held: it follows the pointer)
	if (Starts (id.c_str (), "pod_vent")) { const int i = id[8] - '0'; ship.pod.vent[i] = !ship.pod.vent[i]; oapiAudioClick (1); return true; }
	if (Starts (id.c_str (), "m:")) {
		const OBJHANDLE m = roam.Module ();
		double open = 0;
		if (id == "m:WcA" && m && oapiVesselChannel (m, "on:WcA", &open) && open && !clear (dgvcabin::Part (dgvcabin::MOVE + 6))) return false;
		return m && oapiVesselAction (m, ("use:" + id.substr (2)).c_str ());
	}
	if (Starts (id.c_str (), "mod_")) return ship.Host ().SetControl (id.c_str (), Sw (id.c_str ()) != 0 ? 0 : 1);
	return false;
}

void DgvCockpit::Small (double own)
{
	const person::Space &rooms = roam.Rooms ();
	const Sight s = oapiCameraInternal () ? Camera () : sight;
	if (grab >= 0 && (grabbed += own) >= 0.3) {            // the lamp shines where the pointer is
		const VECTOR3 dir = unit (s.dir + s.right * (pointX * s.tx) + s.up * (pointY * s.ty));
		const double d = rooms.Ray (dgvcabin::V (s.eye), dgvcabin::V (dir), 3);
		if (d > 0) ship.pod.aim[grab] = s.eye + dir * d, ship.pod.lamp[grab] = true;
	}
	const bool power = ship.Host ().Active () && ship.Host ().Sys ().Elec ().BatterySoc ("bat") > 0, air = ship.Blows ();   // (the reading lamps: straight off the battery, to find the switches by)
	int show = 0;
	for (int i = 0; i < 2; i++) {
		const bool on = power && ship.pod.lamp[i];
		const VECTOR3 at = _V(dgvloose::LAMP_AT[i].x, dgvloose::LAMP_AT[i].y, dgvloose::LAMP_AT[i].z), d = ship.pod.aim[i] - at;
		podLight[i]->Activate (on), podLight[i]->SetIntensity (1);
		if (on && length (d) > 0.05) podLight[i]->SetDirection (unit (d));
		show |= (on ? 1 : 0) << i | (ship.pod.vent[i] ? 0 : 4) << i;
	}
	if (fresh || show != podShown) {
		for (int i = 0; i < 2; i++) Group (loose.Rack (), dgvloose::LAMP[i], show >> i & 1), Group (loose.Rack (), dgvloose::DEAD[i], !(show >> i & 1)), Group (loose.Rack (), dgvloose::SHUT[i], show >> i & 4);
		podShown = show;
	}
	const double loud = air ? 0.004 * (ship.pod.vent[0] + ship.pod.vent[1]) * AUDIO_LEVEL_PA / 0.1 : 0;   // [4 mPa: 46 dB each]
	hissNow += std::min (1.0, own / 0.3) * (loud - hissNow);
	if (hissNow > 1e-5 && !hiss) hiss = oapiAudioPlayOn (AUDIO_BUS_COCKPIT, "Sound/Generated/hiss_in.flac", hissNow, true);
	else if (hiss && hissNow > 1e-5) oapiAudioSet (hiss, hissNow, -1);
	else if (hiss) oapiAudioStop (hiss), hiss = 0;
	loose.Step (rooms, s.eye, s.right, s.up, s.dir, own, true);
	loose.Keep (HasModule () ? -0.1 : 2.75);
	if (view == SEAT) PodAreas ();
	safety.Step (rooms, {s.eye, s.right, s.up, s.dir, s.tx, s.ty}, unit (s.dir + s.right * (pointX * s.tx) + s.up * (pointY * s.ty)), roam.Module (), Free () && !roam.Walks (), own);
	if (Free ()) roam.Push (safety.Push ());
}

void DgvCockpit::Fittings (double own)
{
	const Sight s = oapiCameraInternal () ? Camera () : sight;
	knee.Show (true);
	knee.Step (own), knee.Draw (fonts, Power ("avionics"));
	auto lay = [&](int id, const VECTOR3 *q) {
		const VECTOR3 o = s.eye - s.dir;                     // (none: out of the way, behind the head)
		if (q) oapiVCSetAreaClickmode_Quadrilateral (id, q[0], q[1], q[2], q[3]);
		else oapiVCSetAreaClickmode_Quadrilateral (id, o, o + s.right * 0.001, o - s.up * 0.001, o + (s.right - s.up) * 0.001);
	};
	VECTOR3 q[4];
	if (view < PASSENGER) {
		knee.Quad (q);
		if (knee.Stowed ()) {                                // (by the seat it is seen along its face: a square towards the eye)
			const VECTOR3 c = knee.Middle ();
			for (int i = 0; i < 4; i++) q[i] = c + s.right * (i & 1 ? BOARD_R : -BOARD_R) + s.up * (i & 2 ? -BOARD_R : BOARD_R);
		}
		lay (AID_KNEE, knee.Usable () || knee.Stowed () ? q : nullptr);
	}
	fit.Step (own, s.eye, unit (s.dir + s.right * (pointX * s.tx) + s.up * (pointY * s.ty)));
	if (view < MODULE) for (int i = 0; i < DgvFit::NTHING; i++) fit.Quad (i, q), lay (AID_FIT + i, fit.Near (i, s.eye) ? q : nullptr);
}

void DgvCockpit::PodAreas ()
{
	const Sight s = Camera ();
	auto over = [&](int id, const VECTOR3 &c, double r) { oapiVCSetAreaClickmode_Quadrilateral (id, c - s.right * r + s.up * r, c + s.right * r + s.up * r, c - s.right * r - s.up * r, c + s.right * r - s.up * r); };
	over (AID_CABIN, loose.At (loose.Count () - 1), 0.05);
	over (AID_CABIN + 5, MASK_BOX, 0.07);
	if (safety.Worn ()) over (AID_CABIN + 6, s.eye + s.dir * 0.5 - s.up * (s.ty * 0.5 * 0.86), s.ty * 0.5 * 0.24);   // (its rim, at the bottom of the view)
	else over (AID_CABIN + 6, safety.MaskOut (4) ? safety.MaskPlace (4) : s.eye - s.dir, safety.MaskOut (4) ? 0.06 : 0.001);
	for (int i = 0; i < 2; i++) {
		const person::Vec l = dgvloose::LAMP_AT[i], v = dgvloose::VENT_AT[i];
		over (AID_CABIN + 1 + i, _V(l.x, l.y, l.z), 0.030), over (AID_CABIN + 3 + i, _V(v.x, v.y, v.z), 0.035);
	}
}

DgvCockpit::Keyed DgvCockpit::ControlUnder (double x, double y) const
{
	static const struct { const char *part; Keyed is; } HAS[] = {
		{"LeverGear", {"Landing gear", {"gear"}}}, {"LeverAirbrake", {"Airbrake", {"airbrake_out"}}}, {"LeverNosecone", {"Nose cone", {"nose_cone"}}},
		{"TogHatch", {"Top hatch", {"hatch"}}}, {"TogBay", {"Payload bay doors", {"bay_doors"}}}, {"TogRetro", {"Retro doors", {"retro_doors"}}},
		{"TogRadiator", {"Radiator", {"radiator"}}}, {"TogLockInner", {"Inner airlock", {"airlock_inner"}}}, {"TogLockOuter", {"Outer airlock", {"airlock_outer"}}},
		{"KeyLanding", {"Landing light", {"landing_light"}}}, {"KeyNav", {"Navigation lights", {"nav_lights"}}}, {"KeyStrobe", {"Beacon, strobes", {"strobes"}}},
		{"KeyCabin", {"Cabin light", {"cabin_light"}}}, {"KeyDockLight", {"Docking light", {"docking_light"}}}, {"KeyFlood", {"Floodlights", {"floodlights"}}}, {"KeyArea", {"Area lights", {"area_lights"}}},
		{"TogParkBrk", {"Parking brake", {"parking_brake"}}}, {"LeverBrakeL", {"Wheel brakes", {"brakes", "brake_left"}}}, {"LeverBrakeR", {"Wheel brakes", {"brakes", "brake_right"}}},
		{"KeyLevel", {"Hover: hold level", {"hover_level"}}}, {"KeyHoldVS", {"Hover: hold vertical speed", {"hover_speed"}}}, {"KeyHoldAlt", {"Hold altitude", {"hold_altitude"}}},
		{"KeyKillR", {"Stop rotation", {"stop_rotation"}}}, {"KeyHrlvl", {"Level with the horizon", {"level"}}}, {"KeyProG", {"Prograde", {"prograde"}}},
		{"KeyRetG", {"Retrograde", {"retrograde"}}}, {"KeyNmlP", {"Orbit normal", {"normal"}}}, {"KeyNmlM", {"Orbit antinormal", {"antinormal"}}},
		{"LeverMainL", {"Main engines", {"throttle_up", "throttle_down"}}}, {"LeverMainR", {"Main engines", {"throttle_up", "throttle_down"}}},
		{"LeverHover", {"Hover engines", {"hover_up", "hover_down"}}}, {"WheelTrim", {"Trim", {"trim_down", "trim_up"}}},
		{"RotRcsMode", {"RCS", {"rcs"}}}, {"RotAfCtrl", {"Control surfaces", {"surfaces"}}}, {"KeyHudColour", {"HUD colour", {"hud_colour"}}},
		{"LeverDockRelease", {"Undock", {"undock"}}}, {"KeyPayload", {"Payload", {"payload_window"}}},
		{"KeyHoldAtt", {"Hold attitude", {"hold_attitude"}}}, {"KeyGimbal", {"Gimbals", {"gimbals"}}},
	};
	if (!shown || view >= PASSENGER) return {};
	const Sight s = Camera ();
	const VECTOR3 dir = unit (s.dir + s.right * (x * s.tx) + s.up * (y * s.ty));
	const char *hit = nullptr;
	double best = 9, u, v, t;
	for (int p = 0; p < NPAGE; p++)
		for (size_t i = 0; i < page[p].parts.size (); i++)
			if (OnQuad (p, (int)i, s.eye, dir, u, v, t) && t < best) best = t, hit = page[p].parts[i].name;
	if (hit) for (const auto &h : HAS) if (!std::strcmp (h.part, hit)) return h.is;
	return {};
}

bool DgvCockpit::InFront (double &x, double &y)
{
	if (!Free () || ship.Host ().CrewLocked ()) return false;
	x = pointX, y = pointY;
	if (std::fabs (x) <= 1 && std::fabs (y) <= 1 && !Under (x, y).empty ()) return true;
	x = y = 0;
	return !Under (0, 0).empty ();
}

bool DgvCockpit::UseInFront ()
{
	double x, y;
	if (!InFront (x, y)) return false;
	const VECTOR3 at = _V ((x + 1) / 2, (1 - y) / 2, 0);   // (as a click there)
	const bool r = Mouse (AID_VIEW, PANEL_MOUSE_LBDOWN | PANEL_MOUSE_LBPRESSED, at);
	Mouse (AID_VIEW, PANEL_MOUSE_LBUP, at);
	return r;
}

void DgvCockpit::GetUp ()
{
	if (ship.Host ().CrewLocked ()) return;
	oapiSetPanel (Free () ? SEAT : FREE);
}

bool DgvCockpit::Keys (char *state)
{
	if (!Free () || !oapiCameraInternal () || KEYDOWN (state, OAPI_KEY_LCONTROL) || KEYDOWN (state, OAPI_KEY_RCONTROL) || KEYDOWN (state, OAPI_KEY_LALT) || KEYDOWN (state, OAPI_KEY_RALT)) return false;
	auto key = [&](int k) { const bool d = KEYDOWN (state, k) != 0; RESETKEY (state, k); return d ? 1.0 : 0.0; };
	const double ahead = key (OAPI_KEY_W) - key (OAPI_KEY_S), aside = key (OAPI_KEY_D) - key (OAPI_KEY_A), up = key (OAPI_KEY_E) - key (OAPI_KEY_Q);
	if (!ahead && !aside && !up) return false;
	const Sight s = Camera ();
	const VECTOR3 fwd = roam.Walks () ? _V(-s.right.z, 0, s.right.x) : s.dir;
	VECTOR3 w = fwd * ahead + s.right * aside;
	if (length (w) > 1) normalise (w);
	w.y += up;
	roam.Ask ({w.x, w.y, w.z});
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
	if (!shown || oapiGetFocusObject () != ship.GetHandle ()) {   // (the glass cockpit, from outside: the music goes on, meals cool)
		comfort.Step (nullptr, {Eye (), _V(1, 0, 0), _V(0, 1, 0), _V(0, 0, 1), 0.5}, roam.Module (), dt);
		safety.Quiet ();
		return;
	}
	const bool power = Power ("avionics");
	if (power && !powered && !fresh) upAt = oapiGetSysTime ();   // (not on coming into the cockpit of a running ship)
	powered = power;
	if (fresh) lightShown = -1, frostShown = -1, drawnAt = -1;
	if (seated && oapiCameraInternal ()) oapiCameraSetCockpitDir (look[0], look[1]), seated = false;   // (the first look; loaded from outside: on coming in)
	const double own = oapiGetTimeAcceleration () == 1 ? oapiGetSimStep () : dt;   // (the pilot moves in real time; the same but for fixed steps: tests)
	if (Free ()) {
		if (ship.Host ().CrewLocked ()) roam.Ask ({});
		roam.Step (own);
		const VECTOR3 e = roam.Eye ();
		if (!HasModule () && e.z < 2.8) roam.Enter (AISLE);   // (the room it was in has been taken off)
	}
	if (turning > 0 && oapiCameraInternal ()) {            // the head on its way to a page
		turning = std::max (0.0, turning - own / 0.4);
		const double s = 1 - turning * turning * (3 - 2 * turning);
		oapiCameraSetCockpitDir (-(turnFrom[0] + (turnTo[0] - turnFrom[0]) * s), turnFrom[1] + (turnTo[1] - turnFrom[1]) * s);
	}
	Lean ();
	PutCamera (own);
	Top ();
	Pointer ();
	Small (own);
	{
		const Sight s = oapiCameraInternal () ? Camera () : sight;
		comfort.Step (&roam.Rooms (), {s.eye, s.right, s.up, s.dir, oapiCameraAperture ()}, roam.Module (), own);
	}
	Fittings (own);
	for (int i = 0; i < 2; i++) {                          // the button's contact stays closed until the reactor has scrammed
		const char *c = i ? "rx2_scram" : "rx1_scram";
		if (scram[i] && ship.Host ().Active () && ship.Host ().Sys ().Elec ().ReactorState (i ? "rx2" : "rx1") != osys::Electrical::RxState::On
			&& ship.Host ().Sys ().Elec ().ReactorState (i ? "rx2" : "rx1") != osys::Electrical::RxState::Starting) { ship.Host ().SetControl (c, 0); scram[i] = false; }
	}
	Alarms ();
	if (dt > 0) {
		VECTOR3 a;
		ship.GetFeltAcceleration (a);
		gLoad += std::min (1.0, dt / 0.2) * (length (a) / 9.80665 - gLoad);
	}
	// (with the lamps out, what daylight comes in at the windows and is thrown about: enough to find the switches by.
	// None where the Sun is behind the planet)
	double day = 0, sunlight = 0;
	VECTOR3 here;
	ship.GetGlobalPos (here);
	if (const OBJHANDLE sun = oapiGetLightSource (here, &sunlight), body = ship.GetSurfaceRef (); sun && sunlight > 1e-6 && body && body != sun) {   // (none between the stars)
		VECTOR3 up, s;
		ship.GetRelativePos (body, up), ship.GetRelativePos (sun, s);
		const double r = length (up), dip = std::sqrt (std::max (0.0, 1 - std::pow (std::min (1.0, oapiGetSize (body) / r), 2)));
		day = std::clamp ((-dotp (up, s) / (r * length (s)) + dip) / 0.2, 0.0, 1.0);
	}
	const double inside = std::max ((double)cabin, 0.35 * day * (1 - 0.85 * fit.Closed ()));   // (less with the shades down)
	fill->Activate (inside > 0);
	fill->SetIntensity (inside);
	const bool night = HasModule () && ship.Host ().Sys ().Control ("mod_night") != 0;
	double supply = 0;                                     // the module's lamps hang on its own supply, the emergency lamps on a battery
	const bool lit = HasModule () && ship.Host ().Sys ().Control ("mod_light") != 0 && ship.Host ().Channel ("sys:load:module_env", supply) && supply > 0;
	for (LightEmitter *l : emer) l->Activate (HasModule () && ship.Host ().Sys ().Control ("mod_emer") != 0);
	for (LightEmitter *l : room) l->Activate (lit), l->SetIntensity (night ? 0.5 : 1.25);
	const OBJHANDLE living = lit ? roam.Module () : nullptr;
	auto module = [&](const std::string &c) { double v = 0; return living && oapiVesselChannel (living, c.c_str (), &v) ? v : 0.0; };
	for (int i = 0; i < 4; i++) read[i]->Activate (module ("on:Read" + std::to_string (i)) > 0), read[i]->SetIntensity (1.2);
	for (int i = 0; i < 2; i++) suit[i]->Activate (cabin > 0 && ship.Suits ().At (i) > 0), suit[i]->SetIntensity (1.5 * cabin);   // (the strips in the suit lockers)
	const VECTOR3 e = EyeAt ();
	wash->Activate (living && (module ("at:WcA") > 0.05 || (e.x < -0.40 && e.z > 1.95 && e.z < 2.80))), wash->SetIntensity (night ? 0.5 : 1.0);   // (behind its shut door it is out of sight)

	for (LightEmitter *l : lens) l->Activate (cabin > 0), l->SetIntensity ((l == lens[2] ? 1.8 : l == lens[3] ? 5 : l == lens[4] ? 0.4 : l == lens[5] ? 0.5 : 0.7) * cabin);
	// the panel light: a flood lamp under the glare shield, and the lettering lit from behind
	const double lamp = power ? light : 0;
	const bool relight = lamp != lightShown;
	if (relight) for (LightEmitter *l : flood) l->Activate (lamp > 0.01), l->SetIntensity (4 * lamp * lamp);
	lookedAt = LookedAt ();
	for (at = 0; at < NPAGE; at++) {
		StepPage (dt, power);
		if (relight) Letters (lamp);
	}
	lightShown = lamp;
	at = MAIN;
	Ice ();
	if (fresh || (cabin > 0) != lensShown) {
		Group (seat, dgvseat::G_LampCabin, lensShown = cabin > 0);
		GROUPEDITSPEC ge = {};
		ge.flags = GRPEDIT_ADDUSERFLAG, ge.UsrFlag = 0x08000000;   // (a cabin's mesh, see Letters)
		if (DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, seat) : nullptr) oapiEditMeshGroup (dev, 0, &ge);
	}
	const double now = oapiGetSysTime ();                  // (20 pictures a second are enough for the instruments)
	if (fresh || drawnAt < 0 || (!power && !dark)) { drawnAt = now, dark = !power, nextPage = NPAGE; Draw (); }
	else if (power) {                                      // (one page a frame: all in one made that frame a millisecond longer)
		if (nextPage >= NPAGE && (now - drawnAt > 0.05 || now < drawnAt)) drawnAt = now, dark = false, nextPage = 0;
		while (nextPage < NPAGE && !page[nextPage].W) nextPage++;
		if (nextPage < NPAGE) { at = nextPage++; DrawPage (); at = MAIN; }
	}
	fresh = false;
}

void DgvCockpit::StepPage (double dt, bool power)
{
	Page &pg = page[at];
	if (fresh) {
		pg.shown.assign (pg.lit.size (), -1);
	}
	// the parts
	if (at == MAIN) {
		const char *mains[2] = {"LeverMainL", "LeverMainR"};
		for (int i = 0; i < 2; i++) {
			const double l = ship.GetThrusterLevel (ship.GetGroupThruster (THGROUP_MAIN, i)), r = ship.GetThrusterLevel (ship.GetGroupThruster (THGROUP_RETRO, i));
			Want (mains[i], 0.5 + 0.5 * (l > 0 ? l : -r * dgvpanel::MAIN_RETRO / pg.parts[Find (mains[i])].travel));
		}
		Want ("LeverHover", ship.GetThrusterGroupLevel (THGROUP_HOVER));
		Want ("LeverBrakeL", ship.GetWheelbrakeLevel (1));
		Want ("LeverBrakeR", ship.GetWheelbrakeLevel (2));
		Want ("RotRcsMode", ship.GetAttitudeMode () / 2.0);
		Want ("RotAfCtrl", ship.GetADCtrlMode () ? 1 : 0);
		Want ("KnobHudBrt", oapiGetHUDIntensity ());
		Want ("WheelTrim", trimAt - std::floor (trimAt));
		Want ("KnobPanel", light);
		Want ("WheelVS", wheelAt - std::floor (wheelAt));
	}
	for (int i = 0; i < 2; i++) {
		Want (i ? "RotRx2Mode" : "RotRx1Mode", RxMode (i) / 4.0);
		Want (i ? "LeverRx2Drums" : "LeverRx1Drums", Sw (i ? "rx2_drums" : "rx1_drums"));
	}
	Want ("RotCabinTemp", CabinTempAt (Sw ("cabin_temp_set")) / 4.0);
	Want ("WheelZoom", zoomAt - std::floor (zoomAt));
	Want ("TogRadiator", ship.door[DeltaGliderV::RADIATOR].target);
	Want ("TogGimbalAuto", ship.GimbalAuto ());
	if (const int i = Find ("LeverDockRelease"); i >= 0) {  // on a gas strut: a second's pull to the end of its way, where it undocks
		Part &p = page[at].parts[i];
		const bool out = held == p.name;
		if (!out) drawing = false;
		if (fresh) p.pos = drawSpeed = 0;
		const double was = p.pos;
		for (double left = dt; left > 0 && (out || p.pos > 0); left -= 0.005) {   // the strut sets the speed: it bites as its arm grows, a cushion at the end; let go, it draws the handle home
			const double h = std::min (left, 0.005), arm = StrutAt (p.pos).arm;
			const double v = (out ? 1.75 * std::min (1.0, 0.3 + 7 * (1 - p.pos)) : -1.8 * arm) / (1 + arm * arm);
			drawSpeed += (v - drawSpeed) * (1 - std::exp (-h / 0.1));
			p.pos += drawSpeed * h;
			if (p.pos <= 0 || p.pos >= 1) p.pos = p.pos >= 1, drawSpeed = 0;
		}
		p.want = p.pos;
		if (p.pos != was || fresh) {
			const Strut s = StrutAt (p.pos);
			ship.SetAnimation (p.anim, p.pos), ship.SetAnimation (strutTurn, s.turn), ship.SetAnimation (strutDraw, s.drawn);
		}
		if (drawing && p.pos >= 1) { drawing = false; if (ship.DockCount () && ship.DockingStatus (0)) ship.Undock (0); }
	}
	Want ("TogShutdown", 0), Want ("GuardShutdown", lifted.count ("Shutdown") ? 1 : 0);
	for (auto &k : DOOR) { const double t = ship.door[k.door].target; Want (k.key, k.inverse ? 1 - t : t); }
	for (auto &k : SWITCH) {
		const bool on = Sw (k.control) != 0;
		if (Starts (k.key, "Brk")) Want (k.key, on ? 0 : 1);        // (in: closed)
		else if (Starts (k.key, "Tog")) {
			Want (k.key, on);
			Want ((std::string ("Guard") + (k.key + 3)).c_str (), on || lifted.count (k.key + 3));
		} else Lit (k.key, k.load ? Power (k.load) : power && on);
	}
	for (Part &p : pg.parts) {
		const char *n = p.name;
		if (Starts (n, "Key") || Starts (n, "Mfd") || Starts (n, "Btn")) p.want = held == n ? 1 : 0;
		if (p.pos == p.want && !fresh) continue;
		const double d = p.want - p.pos, m = p.rate * dt;
		p.pos = fresh || std::fabs (d) <= m ? p.want : p.pos + (d > 0 ? m : -m);
		ship.SetAnimation (p.anim, p.pos);
	}
	// what is lit
	for (auto &n : NAV) Lit (n.key, power && ship.GetNavmodeState (n.mode));
	const int mode = oapiGetHUDMode ();
	for (auto &k : HUDKEY) Lit (k.key, power && mode == k.mode);
	Lit ("KeyStartStop", power && ship.StopwatchRuns ());
	for (int i = 0; i < DgvCameras::NCAM; i++) Lit (CAMKEY[i], power && ship.cameras.at == i);
	for (int i = 0; i < 2; i++) {
		const char *rx = i ? "rx2" : "rx1";
		const bool on = ship.Host ().Active ();
		Lit (i ? "BtnRx2Scram" : "BtnRx1Scram", on && ship.Host ().Sys ().Elec ().ReactorState (rx) == osys::Electrical::RxState::Scrammed);
		Lit (i ? "BtnRx2Hold" : "BtnRx1Hold", on && ship.Host ().Sys ().Elec ().CoolFlow (rx) > 0);
	}
	const DgvDoor &gear = ship.door[DeltaGliderV::GEAR];   // green: down and locked; dark: up; blinking: moving
	const bool blink = std::fmod (oapiGetSysTime (), 0.5) < 0.3, gearLamp = power && (gear.Moving () ? blink : gear.pos >= 1);
	for (const char *g : {"GearNose", "GearLeft", "GearRight"}) Lit (g, gearLamp);
	Lit ("BtnMasterWarning", lampWarn);                    // (on their own cells: they light without power too)
	Lit ("BtnMasterCaution", lampCaution);
	for (const char *k : {"KeyHudColour", "KeyReset"}) Lit (k, false);
	const int slot = ship.CargoSlot ();
	const osys::PayloadType *cargo = ship.CargoType (slot);
	for (int k = 1; k <= 4; k++) Lit ("KeySlot" + std::to_string (k), power && k == slot);
	for (int k = 1; k <= osys::PayloadType::KEYS; k++) {
		double v = 0;
		Lit ("KeyFn" + std::to_string (k), power && cargo && k <= (int)cargo->keys.size () && ship.CargoValue (slot, cargo->keys[k - 1].lit, v) && v > 0);
	}
	Lit ("KeyArm", power && ship.CargoArmed (slot));
	Lit ("KeyPayload", power && ship.PayloadWindowOpen ());
	Lit ("KeyLampTest", false);
	Lit ("KeyExtViewer", power && CameraMfd::Open (&ship));
	Lit ("KeyApproach", power && CameraMfd::Open (&ship) && ship.cameras.at == DgvCameras::APPROACH);
	Lit ("KeyVector", power && ship.Vectoring () && ship.GimbalPower ());
	Lit ("KeyGimbal", power && ship.GimbalWindowOpen ());
}

// a page's lettering, lit from behind
void DgvCockpit::Letters (double lamp)
{
	const Page &pg = page[at];
	DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, pg.mesh) : nullptr;
	MESHHANDLE tpl = ship.GetMeshTemplate (pg.mesh);
	if (!dev || !tpl) return;
	const DWORD mi = oapiMeshGroup (tpl, pg.ink)->MtrlIdx;
	MATERIAL m = *oapiMeshMaterial (tpl, mi);
	m.emissive.r = (float)(0.8 * lamp), m.emissive.g = (float)(0.78 * lamp), m.emissive.b = (float)(0.7 * lamp);
	GROUPEDITSPEC ge = {};
	ge.flags = GRPEDIT_ADDUSERFLAG;
	ge.UsrFlag = 0x08000000;                             // (the mark of a cabin's mesh: VkMesh::GRP_CABIN)
	oapiEditMeshGroup (dev, pg.parts0, &ge);
	oapiSetMaterial (dev, mi, &m);
}

// the ice on the windscreen: ten thin sheets, their opacity growing with the square of the ice (rim, half, closed: 0.04, 0.25, 0.95)
void DgvCockpit::Ice ()
{
	if (std::fabs (ship.frost - frostShown) <= (ship.frost > 0 && ship.frost < 1 ? 0.004 : 0)) return;
	const Page &pg = page[MAIN];
	DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, pg.mesh) : nullptr;
	MESHHANDLE tpl = ship.GetMeshTemplate (pg.mesh);
	if (!dev || !tpl) return;
	const DWORD mi = oapiMeshGroup (tpl, dgvpanel::G_Frost)->MtrlIdx;
	MATERIAL m = *oapiMeshMaterial (tpl, mi);
	m.diffuse.a = (float)(0.95 * ship.frost * ship.frost);
	oapiSetMaterial (dev, mi, &m);
	Group (pg.mesh, dgvpanel::G_Frost, ship.frost > 0.02);
	frostShown = ship.frost;
}

// ==============================================================
// The instruments

void DgvCockpit::Draw ()
{
	for (at = 0; at < NPAGE; at++) if (page[at].W) DrawPage ();
	at = MAIN;
}

// the side consoles' windows are larger than what is written in them was laid out for: by how much
double DgvCockpit::Larger (const Glass &q) const
{
	if ((at != DOCKING && at != REACTORS) || q.name == "WinPayload") return 1;
	const double h = (q.y1 - q.y0) / q.scale + 2;
	const auto is = [&](const char *with) { return Starts (q.name.c_str (), with); };
	const double as = is ("Gimbals") ? 154 : is ("ReadInterlock") ? 32 : is ("Win") && !is ("WinRx") ? 24 : h;
	return std::max (1.0, h / as);
}

void DgvCockpit::DrawPage ()
{
	DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, page[at].mesh) : nullptr;
	if (!dev) { drawnAt = -1; return; }
	Page &p = page[at];
	if (!p.dyn) p.dyn = oapiCreateSurfaceEx (p.W, p.H, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET | OAPISURFACE_SKETCHPAD);
	oapi::Sketchpad *skp = p.dyn ? oapiGetSketchpad (p.dyn) : nullptr;
	if (!skp) return;
	if (fresh) oapiSetTexture (dev, p.tex, p.dyn);
	{ DgvDraw all (skp, fonts, 0, 0, p.W, p.H, 1); all.Box (-1, -1, all.W + 2, all.H + 2, DgvDraw::BLACK); }
	if (Power ("avionics")) for (size_t i = 0; i < p.glass.size (); i++) {
		const Glass &q = p.glass[i];
		DgvDraw d (skp, fonts, q.x0, q.y0, q.x1, q.y1, q.scale * Larger (q));
		// just switched on: one after another they wake, test themselves, and work
		const double t = Awake () - 0.3 - 0.13 * (i * 5 % 9);
		if (t < 0) continue;
		if (t < 0.9) {
			const double h = std::min (18.0, 0.6 * d.H);
			if (d.H > 60) d.Frame (4, 4, d.W - 8, d.H - 8, DgvDraw::GREEN);
			d.Text (d.W / 2, d.H / 2 + 0.36 * h, d.H <= 60 ? std::string ((size_t)std::clamp (d.W / h, 2.0, 8.0), '8') : d.W > 120 ? "SELF TEST" : "TEST", h, DgvDraw::GREEN);
			continue;
		}
		if (at == MAIN) DrawDisplay (q.name, d);
		else if (at == SYSTEMS) DrawSystems (q.name, d);
		else if (at == DOCKING) DrawDocking (q.name, d);
		else DrawReactors (q.name, d);
	}
	oapiReleaseSketchpad (skp);
	if (at == DOCKING) DrawViewer ();
}

void DgvCockpit::DrawViewer ()
{
	DEVMESHHANDLE dev = ship.GetDevMesh (visual, page[DOCKING].mesh);
	const int W = 2 * DgvCameras::H * 8 / 9, H = DgvCameras::H;   // (the screen: 16 : 9)
	if (!viewer) viewer = oapiCreateSurfaceEx (W, H, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET | OAPISURFACE_SKETCHPAD);
	if (!viewer) return;
	if (fresh) oapiSetTexture (dev, dgvdock::T_View, viewer), viewerDark = false;
	const bool on = Power ("avionics") && ship.cameras.at;
	if (!on && viewerDark) return;
	viewerDark = !on;
	if (oapi::Sketchpad *skp = oapiGetSketchpad (viewer)) {
		{ DgvDraw d (skp, fonts, 0, 0, W, H, 1); if (!on) d.Box (-1, -1, d.W + 2, d.H + 2, DgvDraw::BLACK); }
		if (on) ship.cameras.Draw (skp, fonts, W, H);
		oapiReleaseSketchpad (skp);
	}
}

void DgvCockpit::ViewerKey ()
{
	const int cam = ship.CameraMode (), now = oapiGetMFDMode (MFD_RIGHT);
	if (!Power ("mfd_r")) return;
	if (now != cam) { mfdBefore = now; oapiOpenMFD (cam, MFD_RIGHT); }
	else oapiOpenMFD (mfdBefore >= 0 ? mfdBefore : MFD_MAP, MFD_RIGHT);
}

void DgvCockpit::ApproachKey ()
{
	if (!Power ("mfd_r")) return;
	const bool open = oapiGetMFDMode (MFD_RIGHT) == ship.CameraMode ();
	if (!open || ship.cameras.at == DgvCameras::APPROACH) ViewerKey ();
	if (!open || ship.cameras.at != DgvCameras::APPROACH) ship.cameras.at = DgvCameras::APPROACH;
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
	else if (name == "Compass") { if (oapiGetHUDMode () == HUD_DOCKING) DrawProximity (d); else DrawCompass (d); }
	else if (Starts (name.c_str (), "Warn")) DrawLegend (name, d);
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
		if (y > d.H - 48) continue;                        // (the numbers along the lower edge)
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
	const double q = ship.GetDynPressure () / 1e3;
	box (78, d.H - 27, air ? Fmt (q < 99.95 ? "%.1f" : "%.0f", q) : "- - -", "Q kPa", d.H - 32);
	if (ship.Host ().Active ()) box (150, d.H - 27, Fmt ("%.0f", ship.SkinHottest () - 273.15), "HULL °C", d.H - 32);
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
	const double lvl[5] = {ship.MainThrust (0), ship.MainThrust (1), ship.HoverThrust (), ship.MainHydrogen (), ship.RcsPropellant ()};
	const char *name[5] = {"THR L", "THR R", "HOV", "H2", "RCS"};
	const double u = d.W / 5, top = 8, h = d.H - 62;
	for (int i = 0; i < 5; i++) {
		const double x = u * (i + 0.5), v = std::clamp (lvl[i], 0.0, 1.0);
		const DWORD col = i < 3 ? DgvDraw::GREEN : v < 0.1 ? DgvDraw::RED : i == 3 ? DgvDraw::BLUE : DgvDraw::YELLOW;
		d.Box (x - 6, top + 2 + (h - 4) * (1 - v), 12, (h - 4) * v, col);
		d.Frame (x - 8, top, 16, h, DgvDraw::RGB_ (205, 208, 212), 1.3);
		if (i < 3) {                                         // (the lever's place: apart from the bar when the engine does not follow)
			const double y = top + 2 + (h - 4) * (1 - std::clamp (i < 2 ? ship.GetThrusterLevel (ship.GetGroupThruster (THGROUP_MAIN, i)) : ship.GetThrusterGroupLevel (THGROUP_HOVER), 0.0, 1.0));
			d.Line (x - 11, y, x + 11, y, DgvDraw::WHITE, 1.5);
		}
		d.Text (x, top + h + 13, name[i], 9.5, DgvDraw::WHITE);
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
