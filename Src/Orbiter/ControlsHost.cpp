// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include <windows.h>
#include "ControlsHost.h"
#include "Orbiter.h"
#include "Config.h"
#include "Camera.h"
#include "Pane.h"
#include "Psys.h"
#include "Vessel.h"
#include "Log.h"
#include "Platform.h"
#include "DlgMgr.h"
#include "Dialogs.h"
#include "DlgFlightMenu.h"
#include "DlgKeyHelp.h"
#include "DlgCapture.h"
#include "MapView.h"
#include "BuilderView.h"
#include "Replay.h"
#include "GenericVessel.h"
#include "VesselDef.h"
#include "WorldSession.h"
#include "WorldStore.h"
#include "imgui.h"
#ifndef _WIN32
#include "../Platform/posix/WorldShell.h"
#endif
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>

extern Orbiter *g_pOrbiter;
extern Camera *g_camera;
extern Pane *g_pane;
extern PlanetarySystem *g_psys;
extern Vessel *g_focusobj, *g_pfocusobj;
extern TimeData td;

using controls::Combo;

namespace {

const char *const PLAYER_FILE = "Controls.cfg";
const double LOAD_HOLD = 0.7;                         // [s] quick load has to be held

std::string Slurp (const std::string &path, bool &ok)
{
	std::ifstream ifs (path);
	std::stringstream ss;
	if ((ok = ifs.good ())) ss << ifs.rdbuf ();
	return ss.str ();
}

void Report (const char *file, const controls::Findings &f)
{
	for (const auto &x : f) LOGOUT_WARN ("%s line %d: %s", file, x.line, x.text.c_str ());
}

/// A combination held, as Orbiter passes key states
void Down (char *ks, const Combo &c)
{
	if (!c) return;
	if (c.mod & controls::SHIFT) ks[(c.mod & controls::LSHIFT) ? OAPI_KEY_LSHIFT : OAPI_KEY_RSHIFT] = (char)0x80;
	if (c.mod & controls::CTRL) ks[(c.mod & controls::LCTRL) ? OAPI_KEY_LCONTROL : OAPI_KEY_RCONTROL] = (char)0x80;
	if (c.mod & controls::ALT) ks[(c.mod & controls::LALT) ? OAPI_KEY_LALT : OAPI_KEY_RALT] = (char)0x80;
	ks[c.key] = (char)0x80;
}

/// The throttle's keys are no modifiers: a ship asked for Ctrl+B must not hear one
void DropThrottle (const controls::Table &t, char *ks)
{
	for (const char *id : {"throttle_up", "throttle_down"})
		for (const Combo &c : t.KeysOf (id)) if (controls::ModOfKey (c.key)) ks[c.key] = 0;
}

} // namespace

// =======================================================================

ControlsHost::ControlsHost (const Config *_cfg): cfg (_cfg)
{
	std::string dir (cfg->CfgDirPrm.ConfigDir);
	const std::string file = orbiter::platform::ResolvePath ((dir + "Controls/Functions.cfg").c_str ());
	controls::Findings f;
	player.Load (file, f);
	Report ("Controls/Functions.cfg", f);
	script = player;
	script.Use (controls::ORBITER);
	if (const char *e = getenv ("ORBITER_KEYS")) {
		fixed = true;
		player.Use (!_stricmp (e, "Orbiter") ? controls::ORBITER : controls::KERBAL);
		return;
	}
	f.clear ();
	bool ok;
	std::string text = Slurp (PLAYER_FILE, ok);
	if (ok) {
		player.Read (text, f);
		Report (PLAYER_FILE, f);
		return;
	}
	text = Slurp ("keymap.cfg", ok);                  // (keys changed in the old file go along)
	if (!ok) return;
	const int n = player.ReadOld (text, f);
	Report ("keymap.cfg", f);
	if (n) LOGOUT ("Controls: %d keys taken over from keymap.cfg", n), Save ();
}

bool ControlsHost::Save () const
{
	if (fixed) return true;
	std::ofstream ofs (PLAYER_FILE);
	ofs << player.Write ();
	return ofs.good ();
}

bool ControlsHost::ZoomHeld (const char *kstate) const
{
	bool alt = false;
	for (const char *id : {"throttle_up", "throttle_down"}) for (const Combo &c : player.KeysOf (id)) alt |= (controls::ModOfKey (c.key) & controls::CTRL) != 0;
	return (controls::ModsDown (kstate) & (alt ? controls::ALT : controls::CTRL)) != 0;
}

void ControlsHost::Hear (unsigned key, bool down, const char *kstate)
{
	if (!listening || heard || key < 1 || key > 255) return;
	if (controls::ModOfKey ((uint8_t)key)) {          // (alone, let go again: the modifier itself is the key)
		if (down) modifier = key;
		else if (modifier == key) said = Combo {(uint8_t)key, 0}, heard = KEY;
		return;
	}
	if (!down) return;
	modifier = 0;
	const uint16_t m = controls::ModsDown (kstate);
	if (key == OAPI_KEY_ESCAPE && !m) { heard = CANCEL; return; }
	if (controls::KeyName ((uint8_t)key).empty ()) return;
	uint16_t mod = 0;                                 // (left or right: either)
	for (uint16_t kind : {controls::SHIFT, controls::CTRL, controls::ALT}) if (m & kind) mod |= kind;
	said = Combo {(uint8_t)key, mod}, heard = KEY;
}

// A ship defined by data and without a file: its actions, by the keys they
// have. What the table knows by that key gets the layout's; the others keep
// theirs where it is free, or get a free digit.
std::string ControlsHost::ShipText (Vessel *v) const
{
	const vdef::VesselDef *def = generic_vessel::DefOf ((OBJHANDLE)v);
	if (!def) return "";
	std::string out;
	std::map<std::string, bool> has;
	auto taken = [&](const Combo &k) {
		for (const auto &x : player.Functions ()) {
			if (x.ofShip ? !has.count (x.id) : !(x.places & controls::SEATED)) continue;
			for (const Combo &c : x.keys[controls::KERBAL]) if (controls::Clash (c, k)) return true;
		}
		return false;
	};
	auto line = [](const std::string &s) { std::string r (s); std::replace (r.begin (), r.end (), '|', '/'); std::replace (r.begin (), r.end (), '\n', ' '); return r; };
	std::vector<const vdef::Action*> own;
	auto tail = [&](const vdef::Action &a) {
		std::string t = a.keys.empty () ? "action " + a.id : "key " + a.keys[0];
		Combo c;
		if (!a.keys.empty () && !Combo::Parse (a.keys[0], c)) t = "action " + a.id;
		for (const auto &e : a.effects) if (e.op == "toggle" || e.op == "set") {
			t += " | state channel " + (e.target.find (':') == std::string::npos ? "anim:" + e.target : e.target);
			break;
		}
		return t;
	};
	bool stages = false;
	for (const vdef::Action &a : def->actions) {
		bool stage = false;
		for (const auto &e : a.effects) stage |= e.op == "stage";
		std::string id;
		if (stage) id = "stage";
		else {
			Combo k;
			if (!a.keys.empty () && Combo::Parse (a.keys[0], k))
				for (const auto &x : script.Functions ())
					if (x.ofShip && (x.places & controls::SEATED) && x.group != "Ship's own" && !has.count (x.id) && x.kind == controls::Kind::Press)
						for (const Combo &c : x.keys[controls::ORBITER]) if (c == k && id.empty ()) id = x.id;
			const controls::Function *same = id.empty () ? player.Find (a.id) : nullptr;
			if (same && same->ofShip && same->kind == controls::Kind::Press && !has.count (a.id)) id = a.id;
		}
		stages |= stage;
		if (id.empty ()) { own.push_back (&a); continue; }
		has[id] = true;
		out += id + " | " + tail (a) + " | label " + line (a.label.empty () ? a.id : a.label) + "\n";
	}
	if (!stages) out += "stage | key Space\n";
	std::vector<Combo> given;
	for (const vdef::Action *a : own) {
		std::string id;
		for (char c : std::string (v->ClassName ()) + "_" + a->id) id += isalnum ((unsigned char)c) ? (char)tolower ((unsigned char)c) : '_';
		auto free = [&](const Combo &k) { return k && !taken (k) && std::none_of (given.begin (), given.end (), [&](const Combo &g) { return controls::Clash (g, k); }); };
		Combo old, k;
		if (!a->keys.empty ()) Combo::Parse (a->keys[0], old);
		k = old;
		for (const char *d : {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"}) if (!free (k)) Combo::Parse (d, k);
		if (!free (k)) k = Combo ();
		if (k) given.push_back (k);
		out += "+ " + id + " | " + line (a->label.empty () ? a->id : a->label) + " | " + (k ? k.Text () : "none") + " | " + (old ? old.Text () : "none") + " | " + tail (*a) + "\n";
	}
	return out;
}

const ControlsHost::ShipKeys &ControlsHost::Of (Vessel *v)
{
	static const ShipKeys none;
	if (!v) return none;
	const std::string cls = v->ClassName () ? v->ClassName () : "";
	const bool data = v->DefCreated ();
	std::string name = cls;
	if (data) { char b[24]; snprintf (b, sizeof (b), "#%p", (const void*)generic_vessel::DefOf ((OBJHANDLE)v)); name += b; }
	const auto it = ships.find (name);
	if (it != ships.end ()) return it->second;

	ShipKeys k;
	controls::Findings f, f2;
	const std::string path = orbiter::platform::ResolvePath ((std::string (cfg->CfgDirPrm.ConfigDir) + "Vessels/" + cls + ".controls").c_str ());
	bool ok;
	std::string text = Slurp (path, ok);
	if (ok) k.own = true;
	else if (data) text = ShipText (v);
	if (ok || data) {
		k.player = &player.ParseShip (name, text, f);
		k.script = &script.ParseShip (name, text, f2);
		Report ((cls + ".controls").c_str (), f);
	}
	return ships[name] = k;
}

unsigned ControlsHost::Place (Vessel *v)
{
	const MapView *map = g_pOrbiter->GetMapView ();
	if (map && map->IsOn ()) return controls::MAP;
	if (g_camera && g_camera->IsExternal ()) return controls::OUTSIDE;
	if (State ("leave_seat", v) > 0.5) return controls::CABIN;
	return g_pane && g_pane->GetPanelMode () == 3 ? controls::SEAT : controls::PANELS;
}

std::string ControlsHost::Key (const std::string &id, bool all) const
{
	const controls::Keys k = player.KeysOf (id);
	auto text = [](const Combo &c) { const std::string t = c.Text (); return t == "LShift" ? std::string ("Shift") : t == "LCtrl" ? std::string ("Ctrl") : t; };
	if (!all) return text (k[0] ? k[0] : k[1]);
	return k[0] && k[1] ? text (k[0]) + "  " + text (k[1]) : text (k[0] ? k[0] : k[1]);
}

std::string ControlsHost::KeysInText (const std::string &text) const
{
	std::string out;
	for (size_t i = 0; i < text.size (); i++) {
		const size_t e = text[i] == '{' ? text.find ('}', i) : std::string::npos;
		const controls::Function *f = e == std::string::npos ? nullptr : player.Find (text.substr (i + 1, e - i - 1));
		if (!f) { out += text[i]; continue; }
		const std::string k = Key (f->id);
		out += k.empty () ? f->label : k;
		i = e;
	}
	return out;
}

std::string ControlsHost::Label (const std::string &id, Vessel *v)
{
	const controls::Ship *s = Of (v).player;
	if (s) {
		const auto it = s->has.find (id);
		if (it != s->has.end () && !it->second.label.empty ()) return it->second.label;
	}
	const controls::Function *f = player.Find (id);
	return f ? f->label : id;
}

double ControlsHost::State (const std::string &id, Vessel *v)
{
	if (!v) return -1;
	static const std::map<std::string, int> NAV = {{"stop_rotation", NAVMODE_KILLROT}, {"hold_attitude", NAVMODE_HOLDATT}, {"level", NAVMODE_HLEVEL},
		{"prograde", NAVMODE_PROGRADE}, {"retrograde", NAVMODE_RETROGRADE}, {"normal", NAVMODE_NORMAL}, {"antinormal", NAVMODE_ANTINORMAL}, {"hold_altitude", NAVMODE_HOLDALT}};
	const auto nav = NAV.find (id);
	if (nav != NAV.end ()) return v->NavModeActive (nav->second) ? 1 : 0;
	if (id == "rcs") return v->AttMode () ? 1 : 0;
	if (id == "fine") return fine ? 1 : 0;
	const controls::Ship *s = Of (v).player;
	if (!s) return -1;
	const auto it = s->has.find (id);
	if (it == s->has.end () || it->second.state.empty ()) return -1;
	const std::string &t = it->second.state;
	double x = -1;
	if (!t.compare (0, 5, "anim ")) return v->GetModuleInterface ()->GetAnimation ((UINT)atoi (t.c_str () + 5));
	if (!t.compare (0, 8, "channel ")) return oapiVesselChannel ((OBJHANDLE)v, t.c_str () + 8, &x) ? x : -1;
	return -1;
}

bool ControlsHost::Tell (const std::string &id, Vessel *v)
{
	const controls::Ship *s = Of (v).player;
	if (!s) return false;
	const auto it = s->has.find (id);
	if (it == s->has.end ()) return false;
	const controls::Drive &d = it->second;
	switch (d.how) {
	case controls::Drive::Key: {
		char ks[256] = {};
		Down (ks, d.key);
		const bool r = v->ConsumeBufferedKey (d.key.key, true, ks) != 0;
		ks[d.key.key] = 0;
		v->ConsumeBufferedKey (d.key.key, false, ks);
		return r;
	}
	case controls::Drive::Event: return v->ModuleEvent (d.name.c_str (), d.Next (State (id, v)).c_str ());
	case controls::Drive::Action: return oapiVesselAction ((OBJHANDLE)v, d.name.c_str ());
	case controls::Drive::Channel: {
		double x = 0;
		oapiVesselChannel ((OBJHANDLE)v, d.name.c_str (), &x);
		return oapiSetVesselChannel ((OBJHANDLE)v, d.name.c_str (), x > 0.5 ? 0 : 1);
	}
	case controls::Drive::Held: break;                // (KeysHeld)
	}
	return false;
}

// =======================================================================
// What the functions do

bool Orbiter::TurnAndMove () const { return m_controls && !m_controls->player.UsesRcsMode (); }

namespace {

struct Does {
	std::function<void (Orbiter*)> what;
	bool running = false;                             // only while the simulation runs
};

/// The key that opens a window closes it too
template<class T> void Window (DialogManager *m)
{
	if (T *d = m->EntryExists<T> (); d && d->IsActive ()) d->Deactivate ();
	else m->EnsureEntry<T> ();
}

void NextShip (Orbiter *o, int dir)
{
	std::vector<Vessel*> v;
	int at = -1;
	const Vessel *from = o->SwitchingTo () ? o->SwitchingTo () : g_focusobj;
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		Vessel *s = g_psys->GetVessel (i);
		if (s != g_focusobj && (!s->GetEnableFocus () || s->Destroyed ())) continue;
		if (s == from) at = (int)v.size ();
		v.push_back (s);
	}
	if (at < 0 || v.size () < 2) return;
	o->SwitchTo (v[(at + dir + v.size ()) % v.size ()]);
}

void Picture (Orbiter *o)
{
	o->DlgMgr ()->EnsureEntry<DlgCapture> ();
}

} // namespace

void Orbiter::FlightMenu ()
{
	if (!pDlgMgr || !gclient) return;
	DlgKeyHelp *keys = pDlgMgr->EntryExists<DlgKeyHelp>();
	if (keys && keys->IsActive()) { // (the shortcut sheet closes first)
		keys->Close();
		return;
	}
	// (a dialog with the focus closes itself on this Esc; else the dialog
	// opened last closes - focus follows the mouse, often in the view -
	// and only with none open does the menu open)
	DlgFlightMenu *menu = pDlgMgr->EntryExists<DlgFlightMenu>();
	if (!(menu && menu->IsActive()) && (pDlgMgr->DialogFocused () || pDlgMgr->CloseLastOpened ())) return;
	if (!menu) menu = pDlgMgr->MakeEntry<DlgFlightMenu>();
	menu->Toggle();
}

bool Orbiter::DoFunction (const std::string &id, bool always)
{
	const bool running = bRunning || always;
	if (g_focusobj && g_focusobj->Destroyed ()) {     // (nothing left to control; the camera, the time, the windows work on)
		static const char *const SHIP[] = {"rcs", "rcs_mode", "throttle_full", "throttle_cut", "stage", "hold_attitude", "stop_rotation", "level",
			"prograde", "retrograde", "normal", "antinormal", "hold_altitude", "trim_zero", "surfaces", "clearance", "undock", "cockpit_mode", "view"};
		if (std::any_of (std::begin (SHIP), std::end (SHIP), [&](const char *s) { return id == s; })) return true;
	}
	else if (running && m_controls->Tell (id, g_focusobj)) return true;

	typedef Orbiter O;
	auto nav = [](int mode) { return Does {[mode](O*) { g_focusobj->TglNavMode (mode); }, true}; };
	auto panel = [](int dir) { return Does {[dir](O*) { g_pane->SwitchPanel (dir); }}; };
	auto lean = [](int dir) { return Does {[dir](O*) { g_focusobj->LeanCamera (dir); }}; };
	auto builder = [](const char *what) { const std::string w (what); return Does {[w](O *o) { if (o->builderView) o->builderView->Do (w); }}; };
	static const std::map<std::string, Does> DO = {
		{"rcs", {[](O*) { g_focusobj->SetAttMode (g_focusobj->AttMode () >= 1 ? 0 : 1); }, true}},
		{"rcs_mode", {[](O*) { g_focusobj->ToggleAttMode (); }, true}},
		{"fine", {[](O *o) { o->m_controls->fine = !o->m_controls->fine; }}},
		{"throttle_full", {[](O*) { g_focusobj->SetThrusterGroupLevel (THGROUP_RETRO, 0.0); g_focusobj->SetThrusterGroupLevel (THGROUP_MAIN, 1.0); }, true}},
		{"throttle_cut", {[](O*) { g_focusobj->SetThrusterGroupLevel (THGROUP_MAIN, 0.0); g_focusobj->SetThrusterGroupLevel (THGROUP_RETRO, 0.0); }, true}},
		{"stage", {[](O*) { char ks[256] = {}; ks[OAPI_KEY_SPACE] = (char)0x80; g_focusobj->ConsumeBufferedKey (OAPI_KEY_SPACE, true, ks); }, true}},

		{"hold_attitude", nav (NAVMODE_HOLDATT)}, {"stop_rotation", nav (NAVMODE_KILLROT)}, {"level", nav (NAVMODE_HLEVEL)},
		{"prograde", nav (NAVMODE_PROGRADE)}, {"retrograde", nav (NAVMODE_RETROGRADE)},
		{"normal", nav (NAVMODE_NORMAL)}, {"antinormal", nav (NAVMODE_ANTINORMAL)}, {"hold_altitude", nav (NAVMODE_HOLDALT)},

		{"trim_zero", {[](O*) { g_focusobj->SetControlSurfaceLevel (AIRCTRL_ELEVATORTRIM, 0.0, false); }, true}},
		{"surfaces", {[](O*) { g_focusobj->ToggleADCtrlMode (); }, true}},
		{"clearance", {[](O*) { g_focusobj->IssueClearanceRequest (); }, true}},
		{"undock", {[](O*) { g_focusobj->UndockInteractive (); }, true}},

		{"cockpit_mode", {[](O*) { g_pane->TogglePanelMode (); }}},
		{"hud", {[](O*) { g_pane->ToggleHUD (); }, true}},
		{"hud_mode", {[](O*) { g_pane->SwitchHUDMode (); }, true}},
		{"hud_reference", {[](O*) { if (g_pane->GetHUD ()) g_pane->GetHUD ()->SelectReference (); }, true}},
		{"hud_target", {[](O*) { if (g_pane->GetHUD () && g_pane->GetHUD ()->Mode () == HUD_DOCKING) ((HUD_Docking*)g_pane->GetHUD ())->SelectReferenceOld (); }, true}},
		{"hud_colour", {[](O*) { g_pane->ToggleHUDColour (); }}},
		{"panel_left", panel (0)}, {"panel_right", panel (1)}, {"panel_up", panel (2)}, {"panel_down", panel (3)},
		{"lean_back", lean (0)}, {"lean_forward", lean (1)}, {"lean_left", lean (2)}, {"lean_right", lean (3)},

		{"view", {[](O *o) { o->SetView (g_focusobj, !g_camera->IsExternal ()); g_camera->ShowMode (); }}},
		{"camera_next", {[](O*) { if (g_camera->IsExternal ()) g_camera->CycleTrackMode (1); else g_pane->TogglePanelMode (); }}}, // (the next view, inside and outside)
		{"camera_previous", {[](O*) { g_camera->CycleTrackMode (-1); }}},
		{"view_reset", {[](O*) { if (g_camera->IsInternal ()) g_camera->ResetCockpitDir (); else g_camera->ResetExtView (); }}},
		{"zoom_out_step", {[](O *o) { o->SetFOV (ceil ((g_camera->Aperture () * DEG + 1e-6) / 5.0) * 5.0 * RAD); }}},
		{"zoom_in_step", {[](O *o) { o->SetFOV (floor ((g_camera->Aperture () * DEG - 1e-6) / 5.0) * 5.0 * RAD); }}},
		{"names_sky", {[](O *o) { o->TogglePlanetariumMode (); }}},
		{"names_ground", {[](O *o) { o->ToggleLabelDisplay (); }}},
		{"forces", {[](O *o) { o->pDlgMgr->EnsureEntry<DlgOptions> ()->SwitchPage ("Visual helpers"); }}},
		{"camera_window", {[](O *o) { Window<DlgCamera> (o->pDlgMgr); }}},
		{"picture", {[](O *o) { Picture (o); }}},

		{"time_faster", {[](O *o) { o->IncWarpFactor (); }, true}},
		{"time_slower", {[](O *o) { o->DecWarpFactor (); }, true}},
		{"time_real", {[](O *o) { o->SetShipWarp (0.0); o->SetWarpFactor (1.0); }, true}},
		{"pause", {[](O *o) { o->TogglePause (); }}},
		{"time_window", {[](O *o) { Window<DlgTacc> (o->pDlgMgr); }}},
		{"save", {[](O *o) { o->Quicksave (); }}},
		{"map", {[](O *o) { if (o->mapView) o->mapView->Toggle (); }}},
		{"map_window", {[](O *o) { Window<DlgMap> (o->pDlgMgr); }}},
		{"ship_previous", {[](O *o) { NextShip (o, -1); }}},
		{"ship_next", {[](O *o) { NextShip (o, 1); }}},
		{"ships", {[](O *o) { Window<DlgFocus> (o->pDlgMgr); }}},
		{"ship_last", {[](O *o) { if (g_pfocusobj) o->SwitchTo (g_pfocusobj); }}},
		{"keys", {[](O *o) { o->OpenKeyHelp (); }}},
		{"settings", {[](O *o) { Window<DlgOptions> (o->pDlgMgr); }}},
		{"builder", {[](O *o) { if (o->builderView) o->builderView->Toggle (); }}},
		{"menu_bar", {[](O *o) { CFG_UIPRM &prm = o->Cfg ()->CfgUIPrm; prm.MenuMode = prm.MenuMode == 0 ? 2 : 0; }}},
		{"menu", {[](O *o) { o->FlightMenu (); }}},
		{"replay", {[](O *o) { if (o->replay) o->replay->Toggle (); }}},
		{"recorder", {[](O *o) { if (o->bPlayback) o->EndPlayback (); else o->ToggleRecorder (); }}},
		{"recorder_window", {[](O *o) { o->pDlgMgr->EnsureEntry<DlgRecorder> (); }}},
		{"info", {[](O *o) { o->pDlgMgr->EnsureEntry<DlgInfo> (); }}},
		{"functions", {[](O *o) { o->pDlgMgr->EnsureEntry<DlgFunction> (); }}},
		{"quit", {[](O *o) {
#ifdef _WIN32
			if (o->hRenderWnd) PostMessage (o->hRenderWnd, WM_CLOSE, 0, 0);
#else
			if (o->worldShell) o->worldShell->Open (); // [start] (a world: its map; a mission: back to the world; else the launcher)
			else if (o->playerMode) o->RequestWorld ();
			else o->PlatformCloseRequest ();
#endif
		}}},

		{"node_delete", {[](O *o) { if (o->mapView) o->mapView->DeleteNode (); }}},
		{"build_left", builder ("build_left")}, {"build_right", builder ("build_right")},
		{"build_left_fine", builder ("build_left_fine")}, {"build_right_fine", builder ("build_right_fine")},
		{"build_delete", builder ("build_delete")}, {"build_undo", builder ("build_undo")},
		{"build_redo", builder ("build_redo")}, {"build_leave", builder ("build_leave")},
	};
	const auto it = DO.find (id);
	if (it == DO.end () || (it->second.running && !running)) return false;
	it->second.what (this);
	return true;
}

// =======================================================================
// Key presses, one receiver each

void Orbiter::KeysPressed (char *kstate, DIDEVICEOBJECTDATA *dod, DWORD n, bool simulated)
{
	ControlsHost &c = *m_controls;
	const controls::Table &t = simulated ? c.script : c.player;
	const bool running = bRunning || simulated;
	for (DWORD i = 0; i < n; i++) {
		const DWORD key = dod[i].dwOfs;
		const bool down = (dod[i].dwData & 0x80) != 0;
		if (!key || key > 255) continue;              // (an add-on has taken it)

		const ControlsHost::ShipKeys ship = c.Of (g_focusobj);
		const bool building = builderView && builderView->TakesKeys ();
		controls::Table::Context at;
		at.place = building ? (unsigned)controls::BUILDER : c.Place (g_focusobj);
		at.moving = g_focusobj->AttMode () == 2;
		at.ship = simulated ? ship.script : ship.player;

		if (building && !simulated) {
			if (!down) continue;
			const controls::Function *f = t.Pressed ((uint8_t)key, kstate, at);
			if (!f) {                                 // (what is not about flying works here too)
				at.place = controls::OUTSIDE;
				f = t.Pressed ((uint8_t)key, kstate, at);
				static const char *const ALSO[] = {"builder", "save", "settings", "keys", "picture", "pause"};
				if (f && std::none_of (std::begin (ALSO), std::end (ALSO), [f](const char *a) { return f->id == a; })) f = nullptr;
			}
			if (f) DoFunction (std::string (f->id));
			continue;
		}

		// the MFDs: with their key held
		const controls::Function *mfd[2] = {t.Find ("mfd_left"), t.Find ("mfd_right")};
		int id = -1;
		controls::Table::Context panes = at;
		if (simulated) panes.place = controls::COCKPIT; // (a script's reach them from outside too, as ever: the launch demos)
		for (int m = 0; m < 2; m++) if (mfd[m] && id < 0 && t.Held (*mfd[m], kstate, panes)) id = m;

		// a ship nobody has described, with the keys it was made for: as ever, it comes first
		const bool first = !ship.own && t.Current () == controls::ORBITER;
		if (first && running && g_focusobj->ConsumeBufferedKey (key, down, kstate)) continue;
		if (id >= 0) {
			if (down && running && g_pane && !controls::ModOfKey ((uint8_t)key)) g_pane->MFDConsumeKeyBuffered (id, key);
			continue;
		}
		if (down && key == OAPI_KEY_ESCAPE && !(controls::ModsDown (kstate) & (controls::CTRL | controls::ALT | controls::SHIFT))) {
			FlightMenu ();                            // (always there, whatever the keys are)
			continue;
		}
		if (down)
			if (const controls::Function *f = t.Pressed ((uint8_t)key, kstate, at)) {
				DoFunction (std::string (f->id), simulated);
				continue;
			}
		if (down && running && at.ship && t.Current () == controls::ORBITER) {
			// the old layout, and a key it has no use for in this ship: the one the ship itself always had for a function
			const uint16_t mods = controls::ModsDown (kstate);
			const controls::Function *f = nullptr;
			for (const auto &x : at.ship->has)
				if (x.second.how == controls::Drive::Key && x.second.key.key == key && controls::Table::Matches (x.second.key, mods, 0)) if (const controls::Function *g = t.Find (x.first); g && t.KeysOf (g->id) == g->keys[controls::ORBITER]) f = g;
			if (f) { DoFunction (std::string (f->id), simulated); continue; }
		}
		if (!first && !ship.own && running && !t.Uses ((uint8_t)key, kstate, at)) {
			char ks[256];
			memcpy (ks, kstate, 256);
			DropThrottle (t, ks);
			g_focusobj->ConsumeBufferedKey (key, down, ks);
		}
	}
}

// =======================================================================
// Keys held down

void Orbiter::KeysHeld (char *real, char *sim, bool running)
{
	ControlsHost &c = *m_controls;
	const ControlsHost::ShipKeys ship = c.Of (g_focusobj);
	controls::Table::Context at;
	at.place = c.Place (g_focusobj);

	// all that is held, by the player's keys and by a script's
	std::vector<const controls::Function*> held, turning, moving;
	char ks[256] = {};                                // ... as the ship hears it
	bool anySim = false, raw = false;
	auto add = [&](const controls::Table &t, char *state, const controls::Ship *s, bool simulated) {
		if (std::none_of (state, state + 256, [](char x) { return x != 0; })) return;
		at.ship = s;
		// (turning and moving on the same keys: the RCS mode decides when they are applied)
		for (int m = 0; m < (t.UsesRcsMode () ? 2 : 1); m++) {
			at.moving = m == 1;
			for (const controls::Function *f : t.HeldNow (state, at)) {
				if (f->rcs == controls::Rcs::Any && m) continue;
				if (simulated) anySim = true;
				held.push_back (f);
			}
		}
		at.moving = g_focusobj->AttMode () == 2;
		if (!ship.own) {
			const bool all = t.Current () == controls::ORBITER;
			char x[256];
			memcpy (x, state, 256);
			if (!all) DropThrottle (t, x);
			for (int k = 1; k < 256; k++) if ((x[k] & 0x80) && (all || controls::ModOfKey ((uint8_t)k) || !t.Uses ((uint8_t)k, state, at))) ks[k] = (char)0x80;
			raw |= all;
		}
		if (t.Current () == controls::ORBITER)        // (this one was a held key in the old days: scripts hold it)
			if (const controls::Function *cut = t.Find ("throttle_cut")) if (running && t.Held (*cut, state, at)) DoFunction (cut->id);
	};
	add (c.player, real, ship.player, false);
	add (c.script, sim, ship.script, true);
	auto is = [&](const char *id) { return std::any_of (held.begin (), held.end (), [id](const controls::Function *f) { return f->id == id; }); };

	// the map's own handles go before the throttle (Shift and Ctrl: fine and coarse steps)
	if (at.place == controls::MAP && ImGui::GetCurrentContext () && ImGui::IsMouseDown (ImGuiMouseButton_Left))
		held.erase (std::remove_if (held.begin (), held.end (), [](const controls::Function *f) { return f->id == "throttle_up" || f->id == "throttle_down"; }), held.end ());

	c.held.clear ();
	for (const controls::Function *f : held) c.held.push_back (f->id);
	c.overlay = is ("overlay");
	QuickLoad (is ("load"));
	CameraKeys (is);
	if (!running || g_focusobj->Destroyed ()) return;

	// ---- the ship: what it is told by held keys
	for (const controls::Function *f : held) {
		const controls::Ship *s = ship.player;
		if (!s) break;
		const auto it = s->has.find (f->id);
		if (it != s->has.end () && it->second.how == controls::Drive::Held) Down (ks, it->second.key);
	}
	if (g_focusobj->ConsumeDirectKey (ks) && raw) return; // (an undescribed ship with the old keys: as ever)

	// ---- flying
	controls::Levels now;
	now.main = g_focusobj->GetThrusterGroupLevel (THGROUP_MAIN);
	now.retro = g_focusobj->GetThrusterGroupLevel (THGROUP_RETRO);
	now.hover = g_focusobj->GetThrusterGroupLevel (THGROUP_HOVER);
	const controls::Command r = controls::Fly (held, !(anySim ? c.script : c.player).HasKey ("retro_up"), now, c.fine, td.SimDT);
	if (r.main != now.main) g_focusobj->SetThrusterGroupLevel (THGROUP_MAIN, r.main);
	if (r.retro != now.retro) g_focusobj->SetThrusterGroupLevel (THGROUP_RETRO, r.retro);
	if (r.hover != now.hover) g_focusobj->SetThrusterGroupLevel (THGROUP_HOVER, r.hover);
	if (r.mainFull) g_focusobj->OverrideMainLevel (1.0);
	if (r.retroFull) g_focusobj->OverrideMainLevel (-1.0);

	if (bEnableAtt) {
		// (a script with the old keys, one set for both, while the player's turn and move at once)
		controls::Vec turn = r.turn, move = r.move;
		if (anySim && TurnAndMove ()) { if (g_focusobj->AttMode () == 2) turn = controls::Vec (); else move = controls::Vec (); }
		auto set = [&](double v, int plus, int minus) { if (v) ctrlKeyboard[v > 0 ? plus : minus] = (DWORD)(1000 * fabs (v) + 0.5); };
		set (turn.x, THGROUP_ATT_PITCHUP, THGROUP_ATT_PITCHDOWN);
		set (turn.y, THGROUP_ATT_YAWLEFT, THGROUP_ATT_YAWRIGHT);
		set (turn.z, THGROUP_ATT_BANKRIGHT, THGROUP_ATT_BANKLEFT);
		set (move.x, THGROUP_ATT_RIGHT, THGROUP_ATT_LEFT);
		set (move.y, THGROUP_ATT_UP, THGROUP_ATT_DOWN);
		set (move.z, THGROUP_ATT_FORWARD, THGROUP_ATT_BACK);
	}

	if (r.trim > 0) g_focusobj->IncTrim (AIRCTRL_ELEVATORTRIM);
	if (r.trim < 0) g_focusobj->DecTrim (AIRCTRL_ELEVATORTRIM);
	if (r.brake[0]) g_focusobj->SetWBrakeLevel (1.0, 1, false);
	if (r.brake[1]) g_focusobj->SetWBrakeLevel (1.0, 2, false);

	// ---- the MFDs
	for (int m = 0; g_pane && m < 2; m++) { // (no pane: headless)
		const controls::Function *f = c.player.Find (m ? "mfd_right" : "mfd_left");
		at.ship = ship.player;
		if (f && g_pane->MFD (m) && c.player.Held (*f, real, at)) g_pane->MFD (m)->ConsumeKeyImmediate (real);
		f = c.script.Find (m ? "mfd_right" : "mfd_left");
		at.ship = ship.script;
		if (f && g_pane->MFD (m) && c.script.Held (*f, sim, at)) g_pane->MFD (m)->ConsumeKeyImmediate (sim);
	}
}

void Orbiter::ControlsToShip ()
{
	const bool both = TurnAndMove ();
	if (both) {                                       // (the keys do both at once; a stick has one set of axes, by the RCS mode)
		const bool move = g_focusobj->AttMode () == 2;
		for (int i = THGROUP_ATT_PITCHUP; i <= THGROUP_ATT_BACK && i < 15; i++)
			if ((i >= THGROUP_ATT_RIGHT) != move) ctrlTotal[i] -= ctrlJoystick[i], ctrlJoystick[i] = 0;
	}
	g_focusobj->ApplyUserAttitudeControls (ctrlTotal, both);
}

// =======================================================================
// Quick load: held, so that it cannot happen by mistake

std::string Orbiter::SaveToLoad () const
{
	if (!world.Active ()) return LatestQuicksave ();
	std::string err;
	for (const worlds::SaveInfo &s : worlds::Saves (world.Dir ()))
		if (s.kind == "quick" && worlds::CheckSave (s.path, err)) return std::filesystem::absolute (s.path).string ();
	for (const worlds::SaveInfo &s : worlds::Saves (world.Dir ()))
		if (worlds::CheckSave (s.path, err)) return std::filesystem::absolute (s.path).string ();
	return "";
}

void Orbiter::QuickLoad (bool held)
{
	double &t = m_controls->loadHeld;
	if (!held) { t = 0; return; }
	if (t < 0) return;                                // (done: the key is to be let go first)
	t += td.UiDT ();
	if (t < LOAD_HOLD) return;
	t = -1;
#ifndef _WIN32
	const std::string save = SaveToLoad ();
	if (save.empty ()) { oapiAddNotification (OAPINOTIF_ERROR, "No save to load", ""); return; }
	if (worldShell && worldShell->IsOn ()) worldShell->Load (save);
	else RequestRelaunch (save, true);
#endif
}

double Orbiter::QuickLoadHeld () const { return m_controls && m_controls->loadHeld > 0 ? std::min (1.0, m_controls->loadHeld / LOAD_HOLD) : 0.0; }

// =======================================================================
// The camera by keys

void Orbiter::CameraKeys (const std::function<bool (const char*)> &is)
{
	const double vmax = td.UiDT () * 1.0, dv = vmax * std::min (1.0, td.UiDT () / 0.25); // (full speed after a quarter of a second, at any frame rate)
	static double dphi = 0, dtht = 0, dphi_gm = 0, dtht_gm = 0;
	auto smooth = [&](double &v, bool minus, bool plus) { // (it starts and stops softly)
		if (minus) v = std::max (-vmax, v - dv);
		else if (plus) v = std::min (vmax, v + dv);
		else if (v < 0) v = std::min (0.0, v + dv);
		else if (v > 0) v = std::max (0.0, v - dv);
	};
	if (g_camera->IsExternal ()) {
		smooth (dphi, is ("orbit_left"), is ("orbit_right"));
		if (dphi) g_camera->ShiftPhi (dphi);
		smooth (dtht, is ("orbit_up"), is ("orbit_down"));
		if (dtht) g_camera->ShiftTheta (dtht);
		smooth (dphi_gm, is ("tilt_left"), is ("tilt_right"));
		smooth (dtht_gm, is ("tilt_up"), is ("tilt_down"));
		if (dphi_gm || dtht_gm) g_camera->Rotate (0 - dphi_gm, -dtht_gm);
		if (is ("closer"))  g_camera->ShiftDist (-td.UiDT ());
		if (is ("farther")) g_camera->ShiftDist ( td.UiDT ());
	} else {
		smooth (dphi, is ("look_left") || is ("turn_left"), is ("look_right") || is ("turn_right"));
		smooth (dtht, is ("look_up"), is ("look_down"));
		if (dphi || dtht) g_camera->Rotate (-dphi, -dtht, true);
		const double d = td.UiDT () * pConfig->CfgLogicPrm.PanelScrollSpeed;
		if (is ("shift_left"))  g_pane->ShiftPanel ( d, 0.0);
		if (is ("shift_right")) g_pane->ShiftPanel (-d, 0.0);
		if (is ("shift_up"))    g_pane->ShiftPanel (0.0,  d);
		if (is ("shift_down"))  g_pane->ShiftPanel (0.0, -d);
	}
	if (is ("zoom_out")) IncFOV ( 0.4 * g_camera->Aperture () * td.UiDT ());
	if (is ("zoom_in"))  IncFOV (-0.4 * g_camera->Aperture () * td.UiDT ());
}

DLLEXPORT const char *oapiFunctionKey (const char *function)
{
	static std::string key;
	return (key = function ? g_pOrbiter->Controls ().Key (function) : std::string ()).c_str ();
}
