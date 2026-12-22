#include "DgvCockpit.h"
#include "DeltaGliderV.h"
#include "DgvHull.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
// The camera: squarely in front of the panel's middle, 0.92 m off (a page of 1080 px x 0.62 mm fills 40 degrees), looking
// 17 degrees down, over the panel's top edge at the windscreen.
const double DISTANCE = 0.92;
VECTOR3 Eye () { return dgvpanel::ORIGIN + dgvpanel::W_AXIS * DISTANCE; }
VECTOR3 OnPanel (double x, double v, double w) { return dgvpanel::ORIGIN + _V(x, 0, 0) + dgvpanel::V_AXIS * v + dgvpanel::W_AXIS * w; }
const int AID_CONTROL = 100;
const struct { const char *key; UINT lit; } LIT[] = {
#define L(k) {#k, dgvpanel::G_Lit##k}
	L (KeyLevel), L (KeyHoldVS), L (KeyHoldAlt), L (KeyKillR), L (KeyHrlvl), L (KeyProG), L (KeyRetG), L (KeyNmlP), L (KeyNmlM), L (KeyLanding), L (KeyCabin)
#undef L
};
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
	if (keyFont) oapiReleaseFont (keyFont);
	if (readFont) oapiReleaseFont (readFont);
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
		for (auto &l : LIT) if (!std::strcmp (l.key, c.name)) grp[i][ngrp++] = l.lit;
		p.rot = !std::strncmp (c.name, "Tog", 3) || !std::strncmp (c.name, "Guard", 5) || !std::strncmp (c.name, "Knob", 4) || !std::strncmp (c.name, "Wheel", 5);
		// levers and wheel both ways from where they are modelled: the state 0.5
		const bool main = !std::strncmp (c.name, "LeverMain", 9), turns = !std::strncmp (c.name, "Wheel", 5) || !std::strncmp (c.name, "Knob", 4);
		const bool both = main || turns;
		const double rest = both ? 0.5 : 0;
		if (!std::strncmp (c.name, "Lever", 5) || turns) p.rate = 1e9;   // (a lever is where the hand is)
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
	static VCMFDSPEC mfd = {0, 0};
	mfd.nmesh = mesh, mfd.ngroup = dgvpanel::G_MfdDisplay;
	oapiVCRegisterMFD (MFD_LEFT, &mfd);
	for (size_t i = 0; i < parts.size (); i++) {
		const dgvpanel::Control &c = dgvpanel::CONTROL[parts[i].c];
		const int aid = AID_CONTROL + (int)i;
		oapiVCRegisterArea (aid, PANEL_REDRAW_NEVER, PANEL_MOUSE_LBDOWN | PANEL_MOUSE_LBPRESSED | PANEL_MOUSE_LBUP | PANEL_MOUSE_RBDOWN | PANEL_MOUSE_RBPRESSED | PANEL_MOUSE_RBUP);
		oapiVCSetAreaClickmode_Quadrilateral (aid, c.quad[0], c.quad[1], c.quad[2], c.quad[3]);
	}
	shown = labels = fresh = true;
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
	fresh = labels = true;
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
	if (name == "KeyLevel") { ship.Host ().Toggle ("hov_level"); return; }
	if (name == "KeyHoldVS") { ship.Host ().Toggle ("hov_vs"); return; }
	if (name == "KeyLanding") { ship.Host ().Toggle ("lt_land"); return; }
	if (name == "KeyCabin") { ship.Host ().Toggle ("lt_cabin"); return; }
	if (name == "TogRetro") { ship.Command (DeltaGliderV::RCOVER, ship.door[DeltaGliderV::RCOVER].target < 0.5); return; }
	if (name == "TogBay") { ship.Command (DeltaGliderV::BAY, ship.door[DeltaGliderV::BAY].target < 0.5); return; }
	if (name == "MfdPwr") { oapiToggleMFD_on (MFD_LEFT); return; }
	if (name == "MfdSel") { oapiSendMFDKey (MFD_LEFT, OAPI_KEY_F1); return; }
	if (name == "MfdMnu") { oapiSendMFDKey (MFD_LEFT, OAPI_KEY_GRAVE); return; }
}

bool DgvCockpit::Mouse (int id, int event, const VECTOR3 &p)
{
	int i = id - AID_CONTROL;
	if (i < 0 || i >= (int)parts.size ()) return false;
	std::string name = dgvpanel::CONTROL[parts[i].c].name;
	const bool down = event & (PANEL_MOUSE_LBDOWN | PANEL_MOUSE_RBDOWN), up = event & (PANEL_MOUSE_LBUP | PANEL_MOUSE_RBUP);
	if (ship.Host ().CrewLocked ()) return false;
	if (!name.compare (0, 5, "Lever")) { if (!up) Lever (name, p.y, !(event & (PANEL_MOUSE_RBDOWN | PANEL_MOUSE_RBPRESSED))); return true; }
	if (name == "KnobPanel" || name == "WheelVS") {        // left half: less, right half: more, while held
		if (up) return true;
		const double dt = down ? 0.02 : std::min (0.1, oapiGetSysStep ()), dir = p.x < 0.5 ? -1 : 1;
		if (name == "KnobPanel") light = std::clamp (light + dir * dt * 0.6, 0.0, 1.0);
		else if (ship.Host ().Active ()) {
			const double vs = ship.Host ().Sys ().Control ("hov_set");
			ship.Host ().SetControl ("hov_set", down ? std::round (vs * 10 + dir) / 10 : vs + dir * dt * 4);
			wheelAt -= dir * dt * 0.15;
		}
		return true;
	}
	// a guarded switch: the first click lifts the guard, the next works the switch; the right button shuts the guard
	if (name == "GuardBay" || name == "TogBay") {
		if (!down) return true;
		if (event & PANEL_MOUSE_RBDOWN) guard = false;
		else if (!guard) guard = true;
		else Press ("TogBay");
		return true;
	}
	const bool mfdKey = !name.compare (0, 4, "MfdL") || !name.compare (0, 4, "MfdR");
	if (mfdKey) {
		const int bt = (name[3] == 'R' ? 6 : 0) + name[4] - '1';
		oapiProcessMFDButton (MFD_LEFT, bt, event);
	} else if (down) Press (name);
	held = up ? "" : name;
	return true;
}

// ==============================================================
// The panel follows the ship

void DgvCockpit::Step (double dt)
{
	if (!shown || oapiGetFocusObject () != ship.GetHandle ()) return;
	if (fresh) { lit.assign (lit.size (), -1); lightShown = -1; text[0].clear (); }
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
	Want ("TogBay", ship.door[DeltaGliderV::BAY].target);
	Want ("GuardBay", guard ? 1 : 0);
	Want ("KnobPanel", light);
	Want ("WheelVS", wheelAt - std::floor (wheelAt));
	for (Part &p : parts) {
		const char *n = dgvpanel::CONTROL[p.c].name;
		if (!std::strncmp (n, "Key", 3) || !std::strncmp (n, "Mfd", 3)) p.want = held == n ? 1 : 0;
		if (p.pos == p.want && !fresh) continue;
		const double d = p.want - p.pos, m = p.rate * dt;
		p.pos = std::fabs (d) <= m ? p.want : p.pos + (d > 0 ? m : -m);
		ship.SetAnimation (p.anim, p.pos);
	}
	auto &host = ship.Host ();
	auto on = [&](const char *load) { return host.Active () && host.Sys ().Elec ().LoadPowered (load); };
	const bool power = on ("avionics");
	for (auto &n : NAV) Lit (n.lit, power && ship.GetNavmodeState (n.mode));
	auto sw = [&](const char *c) { return host.Active () && host.Sys ().Control (c) != 0; };
	Lit (dgvpanel::G_LitKeyLevel, power && sw ("hov_level"));
	Lit (dgvpanel::G_LitKeyHoldVS, power && sw ("hov_vs"));
	Lit (dgvpanel::G_LitKeyLanding, on ("lt_land"));
	Lit (dgvpanel::G_LitKeyCabin, on ("lt_cabin"));
	const double cover = ship.door[DeltaGliderV::RCOVER].pos;
	Lit (dgvpanel::G_WinRetroOpen, power && cover >= 1);
	Lit (dgvpanel::G_WinRetroClosed, power && cover <= 0);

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
			const DWORD mi = oapiMeshGroup (tpl, dgvpanel::G_Backlight)->MtrlIdx;
			MATERIAL m = *oapiMeshMaterial (tpl, mi);
			m.emissive.r = (float)(0.8 * lamp), m.emissive.g = (float)(0.78 * lamp), m.emissive.b = (float)(0.7 * lamp);
			GROUPEDITSPEC ge = {};                       // (added to the plates below)
			ge.flags = GRPEDIT_ADDUSERFLAG;
			ge.UsrFlag = 8 | 0x08000000; // (additive; and the mark of a cabin's mesh: VkMesh::GRP_CABIN)
			oapiEditMeshGroup (dev, dgvpanel::G_Backlight, &ge);
			oapiSetMaterial (dev, mi, &m);
		}
	}
	char a[24], b[24];
	std::snprintf (a, sizeof a, "%+.1f", host.Active () ? host.Sys ().Control ("hov_set") : 0.0);
	if (ship.GetNavmodeState (NAVMODE_HOLDALT)) std::snprintf (b, sizeof b, "%.0f", ship.GetAltitude (ALTMODE_GROUND));
	else std::strcpy (b, "- - -");
	if (!power) a[0] = b[0] = 0;
	if (fresh || labels || text[0] != a || text[1] != b) { text[0] = a; text[1] = b; Draw (); }
	fresh = false;
}

void DgvCockpit::Draw ()
{
	DEVMESHHANDLE dev = visual ? ship.GetDevMesh (visual, mesh) : nullptr;
	if (!dev) return;
	if (!dyn) {
		dyn = oapiCreateSurfaceEx (1024, 512, OAPISURFACE_TEXTURE | OAPISURFACE_RENDERTARGET | OAPISURFACE_SKETCHPAD);
		keyFont = oapiCreateFont (-40, true, (char*)"Sans", FONT_BOLD);
		readFont = oapiCreateFont (-104, true, (char*)"Fixed", FONT_BOLD);
	}
	if (!dyn) return;
	oapi::Sketchpad *skp = oapiGetSketchpad (dyn);
	if (!skp) return;
	labels = false;
	oapiSetTexture (dev, dgvpanel::T_Dyn, dyn);
	oapi::Brush *black = oapiCreateBrush (0x000000);
	skp->SetBrush (black);
	skp->SetPen (nullptr);
	skp->Rectangle (-1, -1, 1026, 514);
	skp->SetBackgroundMode (oapi::Sketchpad::BK_TRANSPARENT);
	skp->SetFont (keyFont);
	skp->SetTextColor (0xE0E0E0);
	skp->SetTextAlign (oapi::Sketchpad::CENTER, oapi::Sketchpad::TOP);
	for (int i = 0; i < 12; i++) {
		const char *s = text[0].empty () ? nullptr : oapiMFDButtonLabel (MFD_LEFT, i);
		if (s) skp->Text (64 + 128 * (i / 6), 83 * (i % 6) + 22, s, (int)std::strlen (s));
	}
	skp->SetFont (readFont);
	skp->SetTextColor (0x4AE619);
	skp->SetTextAlign (oapi::Sketchpad::RIGHT, oapi::Sketchpad::TOP);
	for (int k = 0; k < 2; k++) skp->Text (1000, 135 * k + 12, text[k].c_str (), (int)text[k].size ());
	skp->SetBrush (nullptr);
	skp->SetFont (nullptr);
	oapiReleaseSketchpad (skp);
	oapiReleaseBrush (black);
}

bool DgvCockpit::Redraw (int, int) { return false; }
