// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "ControlsUI.h"
#include "ControlsHost.h"
#include "Orbiter.h"
#include "Vessel.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstring>

extern Orbiter *g_pOrbiter;
extern Vessel *g_focusobj;

namespace controlsui {

using controls::Combo;
using controls::Function;

namespace {

/// Functions that are one row together
const std::vector<Row> &Pairs ()
{
	static const std::vector<Row> p = {
		{"Nose down, up", {"pitch_down", "pitch_up"}}, {"Yaw", {"yaw_left", "yaw_right"}}, {"Roll", {"roll_left", "roll_right"}},
		{"Forward, back", {"move_forward", "move_back"}}, {"Left, right", {"move_left", "move_right"}}, {"Up, down", {"move_up", "move_down"}},
		{"Nose down, up", {"fine_pitch_down", "fine_pitch_up"}}, {"Yaw", {"fine_yaw_left", "fine_yaw_right"}}, {"Roll", {"fine_roll_left", "fine_roll_right"}},
		{"Forward, back", {"fine_forward", "fine_back"}}, {"Left, right", {"fine_left", "fine_right"}}, {"Up, down", {"fine_up", "fine_down"}},
		{"Throttle", {"throttle_up", "throttle_down"}}, {"Full throttle, off", {"throttle_full", "throttle_cut"}},
		{"Full main, retro (held)", {"main_held", "retro_held"}}, {"Hover", {"hover_up", "hover_down"}}, {"Retro", {"retro_up", "retro_down"}},
		{"Scramjets", {"scramjet_up", "scramjet_down"}}, {"Pods", {"pods_up", "pods_down"}},
		{"Prograde, retrograde", {"prograde", "retrograde"}}, {"Normal, antinormal", {"normal", "antinormal"}},
		{"Wheel brakes, left, right", {"brake_left", "brake_right"}}, {"Trim", {"trim_down", "trim_up"}},
		{"Airbrake", {"airbrake_out", "airbrake_in"}}, {"Outer, inner airlock", {"airlock_outer", "airlock_inner"}},
		{"Robot arm: grapple, stow", {"arm_grapple", "arm_stow"}}, {"HUD, mode", {"hud", "hud_mode"}},
		{"Panel, seat", {"panel_left", "panel_right", "panel_up", "panel_down"}}, {"Lean", {"lean_left", "lean_right", "lean_forward", "lean_back"}},
		{"Shift the panel", {"shift_left", "shift_right", "shift_up", "shift_down"}}, {"Left, right MFD", {"mfd_left", "mfd_right"}},
		{"Look", {"look_left", "look_right", "look_up", "look_down"}}, {"Camera round the ship", {"orbit_left", "orbit_right", "orbit_up", "orbit_down"}},
		{"Ground camera: tilt", {"tilt_left", "tilt_right", "tilt_up", "tilt_down"}}, {"Closer, farther", {"closer", "farther"}},
		{"Next, previous camera", {"camera_next", "camera_previous"}}, {"Wider, narrower view", {"zoom_out", "zoom_in"}},
		{"Wider, narrower, one step", {"zoom_out_step", "zoom_in_step"}}, {"Names in the sky, on the ground", {"names_sky", "names_ground"}},
		{"Slower, faster", {"time_slower", "time_faster"}}, {"Save, load (hold)", {"save", "load"}}, {"Previous, next ship", {"ship_previous", "ship_next"}},
		{"Move", {"walk_ahead", "walk_left", "walk_back", "walk_right"}}, {"Up, down", {"walk_up", "walk_down"}}, {"Turn", {"turn_left", "turn_right"}},
		{"Turn 90 degrees", {"build_left", "build_right"}}, {"Turn 15 degrees", {"build_left_fine", "build_right_fine"}}, {"Undo, redo", {"build_undo", "build_redo"}},
	};
	return p;
}

std::string Lower (std::string s)
{
	for (char &c : s) c = (char)tolower ((unsigned char)c);
	return s;
}

bool ShipHas (ControlsHost &c, Vessel *v, const Function &f)
{
	const controls::Ship *s = c.Of (v).player;
	if (f.ofShip) return s && s->Has (f.id);
	return !s || !s->lacks.count (f.id);
}

/// A key cap at p; returns its width. on: lit
float Cap (ImDrawList *dl, ImVec2 p, const std::string &t, bool on)
{
	const ImVec2 ts = ImGui::CalcTextSize (t.c_str ()), pad (ui::Px (7), ui::Px (3));
	const ImVec2 q (p.x + ts.x + 2 * pad.x, p.y + ts.y + 2 * pad.y);
	if (dl) {
		dl->AddRectFilled (p, q, on ? ui::Col32 (ui::ACCENT, 0.35f) : ui::Col32 (ui::RAISED), ui::Px (4));
		dl->AddRect (p, q, ui::Col32 (on ? ui::ACCENT : ui::LINE), ui::Px (4));
		dl->AddText (ImVec2 (p.x + pad.x, p.y + pad.y), ui::Col32 (ui::TEXT), t.c_str ());
	}
	return q.x - p.x;
}

} // namespace

std::string KeysOf (Orbiter *o, const Row &r)
{
	std::string s;
	for (const std::string &id : r.ids) {
		const std::string k = o->Controls ().Key (id, r.ids.size () == 1);
		if (!k.empty ()) s += (s.empty () ? "" : "  ") + k;
	}
	for (const char *m : {"", "Alt+", "Ctrl+", "Shift+"}) { // (the four arrows in one)
		const std::string a (m);
		if (s == a + "Left  " + a + "Right  " + a + "Up  " + a + "Down") return a + "Arrows";
	}
	return s;
}

std::vector<Section> Sheet (Orbiter *o, Vessel *v)
{
	ControlsHost &c = o->Controls ();
	std::vector<Section> out;
	const controls::Ship *s = c.Of (v).player;
	std::vector<std::string> done;
	auto row = [&](const Function &f, bool ship) {
		Row r;
		if (std::find (done.begin (), done.end (), f.id) != done.end ()) return r;
		for (const Row &p : Pairs ()) if (std::find (p.ids.begin (), p.ids.end (), f.id) != p.ids.end ()) {
			for (const std::string &id : p.ids) {
				const Function *g = c.player.Find (id);
				if (g && c.player.HasKey (id) && ShipHas (c, v, *g)) r.ids.push_back (id);
			}
			if (r.ids.size () > 1) r.label = p.label;
		}
		if (r.ids.size () < 2) r.ids.assign (1, f.id), r.label = ship ? c.Label (f.id, v) : f.label;
		for (const std::string &id : r.ids) done.push_back (id);
		return r;
	};
	if (s) {
		Section sec {v->Name (), {}};
		for (const Function &f : c.player.Functions ())
			if (s->Has (f.id) && c.player.HasKey (f.id) && !(f.places == controls::CABIN)) {
				Row r = row (f, true);
				if (!r.ids.empty ()) sec.rows.push_back (r);
			}
		if (!sec.rows.empty ()) out.push_back (sec);
	}
	for (const Function &f : c.player.Functions ()) {
		if (!c.player.HasKey (f.id) || !ShipHas (c, v, f)) continue;
		if (f.places == controls::CABIN && !(s && s->Has ("leave_seat"))) continue;
		Row r = row (f, false);
		if (r.ids.empty ()) continue;
		auto at = std::find_if (out.begin () + (s && !out.empty () ? 1 : 0), out.end (), [&](const Section &x) { return x.title == f.group; });
		if (at == out.end ()) out.push_back ({f.group, {}}), at = out.end () - 1;
		at->rows.push_back (r);
	}
	return out;
}

// =======================================================================
// The settings' page

void KeysPage::Function (Orbiter *o, const controls::Function &f, float w)
{
	ControlsHost &c = o->Controls ();
	const float h = ui::Px (40), kx = w * 0.46f, sx = w * 0.71f;
	const ImVec2 p = ImGui::GetCursorScreenPos ();
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	ImGui::PushID (f.id.c_str ());
	ImGui::PushClipRect (p, ImVec2 (p.x + kx - ui::Px (8), p.y + h), true);
	ui::PushFont (ui::GetFonts ().medium, ui::SIZE_BODY);
	dl->AddText (ImVec2 (p.x + ui::Px (6), p.y + (h - ImGui::GetTextLineHeight ()) * 0.5f), ui::Col32 (ui::TEXT), f.label.c_str ());
	ui::PopFont ();
	ImGui::PopClipRect ();
	const controls::Keys k = c.player.KeysOf (f.id), as = f.keys[c.player.Current ()];
	ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL);
	for (int i = 0; i < 2; i++) {
		const std::string t = k[i] ? k[i].Text () : "+";
		const ImVec2 ts = ImGui::CalcTextSize (t.c_str ());
		const float bw = std::max (ts.x + ui::Px (18), ui::Px (28)), bh = ui::Px (26);
		const ImVec2 q (p.x + (i ? sx : kx), p.y + (h - bh) * 0.5f);
		ImGui::SetCursorScreenPos (q);
		ImGui::PushID (i);
		if (ImGui::InvisibleButton ("##key", ImVec2 (bw, bh))) id = f.id, slot = i, key = Combo (), taken.clear (), open = true;
		uianchor::SetItem (("keys." + f.id + (i ? ".2" : "")).c_str ());
		ui::ReportItem (t.c_str ());
		const bool hot = ImGui::IsItemHovered () || ImGui::IsItemFocused (), own = k[i] != as[i];
		ImGui::PopID ();
		const ImVec2 e (q.x + bw, q.y + bh);
		if (k[i] || hot) dl->AddRectFilled (q, e, ui::Col32 (hot ? ui::RAISED_HOVER : ui::RAISED), ui::Px (4));
		dl->AddRect (q, e, ui::Col32 (own && k[i] ? ui::ACCENT : k[i] || hot ? ui::LINE : ui::DIVIDER), ui::Px (4));
		dl->AddText (ImVec2 (q.x + (bw - ts.x) * 0.5f, q.y + (bh - ts.y) * 0.5f), ui::Col32 (k[i] ? ui::TEXT : ui::TEXT_FAINT), t.c_str ());
	}
	ui::PopFont ();
	if (c.player.Changed (f.id)) {
		ImGui::SetCursorScreenPos (ImVec2 (p.x + w - ImGui::GetFrameHeight () - ui::Px (4), p.y + (h - ImGui::GetFrameHeight ()) * 0.5f));
		if (ui::IconButton (ICON_LC_ROTATE_CCW, "Reset")) {
			c.player.Reset (f.id);
			c.Save ();
		}
		uianchor::SetItem (("keys." + f.id + ".reset").c_str ());
	}
	dl->AddLine (ImVec2 (p.x, p.y + h), ImVec2 (p.x + w, p.y + h), ui::Col32 (ui::DIVIDER), std::max (1.0f, ui::Scale ()));
	ImGui::SetCursorScreenPos (p);
	ImGui::Dummy (ImVec2 (w, h));
	ImGui::PopID ();
}

void KeysPage::Assign (Orbiter *o)
{
	ControlsHost &c = o->Controls ();
	if (open) {
		ImGui::OpenPopup ("##assign");
		open = false;
		if (!reset) c.Listen (true);
	}
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImGui::SetNextWindowPos (ImVec2 (vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.45f), ImGuiCond_Always, ImVec2 (0.5f, 0.5f));
	ImGui::SetNextWindowSize (ImVec2 (ui::Px (440), 0));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2 (ui::Px (24), ui::Px (22)));
	const bool shown = ImGui::BeginPopupModal ("##assign", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
	ImGui::PopStyleVar ();
	if (!shown) {
		if (c.Listening ()) c.Listen (false);         // (the window around it has gone)
		return;
	}
	bool done = false;
	const controls::Function *f = c.player.Find (id);
	ui::PushFont (ui::GetFonts ().strong, ui::SIZE_TITLE - 2.0f);
	ImGui::TextUnformatted (reset ? "Reset all keys" : f ? f->label.c_str () : "");
	ui::PopFont ();
	ImGui::Dummy (ImVec2 (0, ui::Px (10)));
	const float bw = (ImGui::GetContentRegionAvail ().x - ui::Px (12)) * 0.5f;
	const ImVec2 size (bw, ui::Px (42));
	ImGui::PushItemFlag (ImGuiItemFlags_NoNav, true); // (the keys are for the function, not for the buttons)
	if (reset) {
		if (ui::PrimaryButton ("Reset", size)) c.player.ResetAll (), c.Save (), done = true;
		uianchor::SetItem ("keys.reset.yes");
	} else {
		const controls::Combo now = f ? c.player.KeysOf (id)[slot] : Combo ();
		Combo k;
		if (c.Listening ()) switch (c.Heard (k)) {
		case ControlsHost::CANCEL: done = true; break;
		case ControlsHost::KEY:
			c.Listen (false);
			key = k, taken.clear ();
			for (const auto &x : c.player.Taken (id, k)) if (std::find (taken.begin (), taken.end (), x.b) == taken.end ()) taken.push_back (x.b);
			if (taken.empty ()) c.player.Set (id, slot, k), c.Save (), done = true;
			break;
		default: break;
		}
		const Combo show = key ? key : now;
		const ImVec2 p = ImGui::GetCursorScreenPos ();
		ui::PushFont (ui::GetFonts ().mono, ui::SIZE_BODY);
		const float cw = Cap (ImGui::GetWindowDrawList (), p, show ? show.Text () : " ", true), ch = ImGui::GetTextLineHeight () + ui::Px (6);
		ui::PopFont ();
		if (key) {
			std::string names;
			for (const std::string &t : taken) names += (names.empty () ? "" : ", ") + c.Label (t);
			ImGui::SetCursorScreenPos (ImVec2 (p.x + cw + ui::Px (14), p.y + ui::Px (2)));
			ImGui::PushTextWrapPos (0.0f);
			ImGui::TextUnformatted (names.c_str ());
			ImGui::PopTextWrapPos ();
			uianchor::SetItem ("keys.assign.taken");
		} else {
			ImGui::SetCursorScreenPos (ImVec2 (p.x + cw + ui::Px (14), p.y + ui::Px (2)));
			ui::TextDim ("Press a key");
		}
		ImGui::SetCursorScreenPos (ImVec2 (p.x, std::max (p.y + ch, ImGui::GetItemRectMax ().y) + ui::Px (18)));
		if (key) {
			if (ui::PrimaryButton (ICON_LC_ARROW_LEFT_RIGHT "  Swap", size)) {
				for (size_t i = 1; i < taken.size (); i++) { // (the first gets the key in exchange, others lose theirs)
					const controls::Keys q = c.player.KeysOf (taken[i]);
					for (int j = 0; j < 2; j++) if (controls::Clash (q[j], key)) c.player.Set (taken[i], j, Combo ());
				}
				c.player.Swap (id, slot, taken[0], key);
				c.Save ();
				done = true;
			}
			uianchor::SetItem ("keys.assign.swap");
		} else {
			ImGui::BeginDisabled (!now);
			if (ui::SecondaryButton ("Remove", size)) c.player.Set (id, slot, Combo ()), c.Save (), done = true;
			ImGui::EndDisabled ();
			uianchor::SetItem ("keys.assign.remove");
		}
	}
	ImGui::SameLine (0, ui::Px (12));
	done |= ui::SecondaryButton ("Cancel", size);
	uianchor::SetItem ("keys.assign.cancel");
	ImGui::PopItemFlag ();
	if ((reset || key) && ImGui::IsKeyPressed (ImGuiKey_Escape, false)) done = true;
	if (done) {
		c.Listen (false);
		id.clear (), taken.clear (), key = Combo (), reset = false;
		ImGui::CloseCurrentPopup ();
	}
	ImGui::EndPopup ();
}

void KeysPage::Draw (Orbiter *o)
{
	ControlsHost &c = o->Controls ();
	const float W = ImGui::GetContentRegionAvail ().x, gap = ui::Px (16);
	const float gw = std::min (ui::Px (190), W * 0.28f);

	// the layout, the search, reset
	static const char *const LAYOUTS[] = {"Kerbal", "Orbiter"};
	int l = c.player.Current ();
	const float fh = ImGui::GetFrameHeight ();
	const float rw = ui::Px (100), sw = std::min (ui::Px (220), W * 0.32f);
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2 (0, 0));
	if (ImGui::BeginChild ("##layout", ImVec2 (std::min (ui::Px (220), W * 0.34f), fh + ui::Px (6)), 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground))
		if (ui::Segmented ("##layouts", LAYOUTS, 2, &l)) c.player.Use ((controls::Layout)l), c.Save ();
	ImGui::EndChild ();
	uianchor::SetItem ("keys.layout");
	ImGui::PopStyleVar ();
	ImGui::SameLine (W - rw - sw - ui::Px (10));
	ui::SearchField ("##keysearch", "Search", filter, sizeof (filter), sw, true);
	uianchor::SetItem ("keys.search");
	ImGui::SameLine (W - rw);
	if (ui::SecondaryButton (ICON_LC_ROTATE_CCW "  Reset", ImVec2 (rw, fh))) reset = open = true, id.clear ();
	uianchor::SetItem ("keys.reset");
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));

	std::string flt = Lower (filter);
	while (!flt.empty () && flt.back () == ' ') flt.pop_back ();
	std::vector<std::string> groups;
	for (const auto &f : c.player.Functions ()) if (std::find (groups.begin (), groups.end (), f.group) == groups.end ()) {
		if (f.group == "Fine attitude" && !c.player.UsesRcsMode ()) continue; // (fine control is a key of its own there)
		groups.push_back (f.group);
	}
	const float H = std::max (ui::Px (240), ImGui::GetContentRegionAvail ().y - ui::Px (8));
	const ImVec2 p = ImGui::GetCursorScreenPos ();
	if (ImGui::BeginChild ("##groups", ImVec2 (gw, H), 0, ImGuiWindowFlags_NoBackground))
		for (const std::string &g : groups) {
			if (ui::ListRow (g.c_str (), nullptr, g.c_str (), nullptr, flt.empty () && g == group)) group = g, filter[0] = 0;
			uianchor::SetItem (("keys.group." + g).c_str ());
		}
	ImGui::EndChild ();
	ImGui::SetCursorScreenPos (ImVec2 (p.x + gw + gap, p.y));
	if (ImGui::BeginChild ("##keys", ImVec2 (W - gw - gap, H), 0, ImGuiWindowFlags_NoBackground)) {
		const float w = ImGui::GetContentRegionAvail ().x - ui::Px (6);
		int n = 0;
		std::string last;
		// (by value: the ids; the table's functions do not move while they are drawn)
		for (const auto &f : c.player.Functions ()) {
			if (flt.empty () ? f.group != group : Lower (f.label + " " + c.Key (f.id, true)).find (flt) == std::string::npos) continue;
			if (std::find (groups.begin (), groups.end (), f.group) == groups.end ()) continue;
			if (!flt.empty () && f.group != last) ui::SectionHeader (f.group.c_str ()), last = f.group;
			Function (o, f, w);
			n++;
		}
		if (!n) ui::TextDim ("Nothing found");
	}
	ImGui::EndChild ();
	Assign (o);
}

// =======================================================================
// This ship's keys

void LoadBar (Orbiter *o)
{
	const double x = o->QuickLoadHeld ();
	if (x <= 0) return;
	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImDrawList *dl = ImGui::GetForegroundDrawList ();
	const float w = ui::Px (260), h = ui::Px (46);
	const ImVec2 p (vp->Pos.x + (vp->Size.x - w) * 0.5f, vp->Pos.y + vp->Size.y * 0.42f);
	dl->AddRectFilled (p, ImVec2 (p.x + w, p.y + h), ui::Col32 (ui::PANEL, 0.95f), ui::Px (8));
	ui::PushFont (ui::GetFonts ().medium, ui::SIZE_BODY);
	const ImVec2 t = ImGui::CalcTextSize ("Load");
	dl->AddText (ImVec2 (p.x + (w - t.x) * 0.5f, p.y + ui::Px (8)), ui::Col32 (ui::TEXT), "Load");
	ui::PopFont ();
	const float y = p.y + h - ui::Px (10), a = p.x + ui::Px (14), b = p.x + w - ui::Px (14);
	dl->AddRectFilled (ImVec2 (a, y), ImVec2 (b, y + ui::Px (3)), ui::Col32 (ui::RAISED), ui::Px (2));
	dl->AddRectFilled (ImVec2 (a, y), ImVec2 (a + (b - a) * (float)x, y + ui::Px (3)), ui::Col32 (ui::ACCENT), ui::Px (2));
}

void Overlay::Display ()
{
	LoadBar (g_pOrbiter);
	ControlsHost &c = g_pOrbiter->Controls ();
	if (!c.overlay || !g_focusobj || g_focusobj->Destroyed ()) return;
	Vessel *v = g_focusobj;

	// four columns: the ship; turning and moving; engines, autopilots; view, time
	auto pick = [&](const char *title, std::initializer_list<const char*> ids) {
		Section s {title, {}};
		std::vector<std::string> done;
		for (const char *id : ids) {
			const controls::Function *f = c.player.Find (id);
			if (!f || !c.player.HasKey (id) || !ShipHas (c, v, *f) || std::find (done.begin (), done.end (), id) != done.end ()) continue;
			Row r {c.Label (id, v), {id}};
			for (const Row &p : Pairs ()) if (p.ids[0] == id) {
				Row q {p.label, {}};
				for (const std::string &i : p.ids) {
					const controls::Function *g = c.player.Find (i);
					if (g && c.player.HasKey (i) && ShipHas (c, v, *g)) q.ids.push_back (i);
				}
				if (q.ids.size () > 1) r = q;
			}
			for (const std::string &i : r.ids) done.push_back (i);
			s.rows.push_back (r);
		}
		return s;
	};
	std::vector<std::vector<Section>> cols;
	if (c.Place (v) == controls::CABIN)
		cols = {{pick ("Out of the seat", {"walk_ahead", "walk_up", "turn_left", "look_left", "use", "leave_seat"})}};
	else {
		Section ship {"Ship", {}};
		for (Section &s : Sheet (g_pOrbiter, v)) if (s.title == v->Name ()) { ship.rows = s.rows; break; }
		ship.rows.erase (std::remove_if (ship.rows.begin (), ship.rows.end (), [](const Row &r) {
			static const char *const ELSEWHERE[] = {"scramjet_up", "pods_up", "stage", "hud", "hud_mode"};
			return std::any_of (std::begin (ELSEWHERE), std::end (ELSEWHERE), [&](const char *e) { return r.ids[0] == e; });
		}), ship.rows.end ());
		for (Row &r : pick ("", {"undock"}).rows) ship.rows.push_back (r);
		cols = {{ship},
			{pick ("Turn", {"pitch_down", "yaw_left", "roll_left"}), pick ("Move", {"move_forward", "move_left", "move_up"}),
				pick ("Control", {"rcs", "rcs_mode", "fine", "surfaces", "brakes", "brake_left", "trim_down", "trim_zero"})},
			{pick ("Engines", {"throttle_up", "throttle_full", "throttle_cut", "main_held", "hover_up", "retro_up", "scramjet_up", "pods_up", "stage"}),
				pick ("Autopilots", {"hold_attitude", "stop_rotation", "prograde", "normal", "level", "hold_altitude"})},
			{pick ("View", {"view", "cockpit_mode", "camera_next", "map", "hud", "ship_previous", "ships"}),
				pick ("Time", {"time_slower", "time_real", "pause", "save"})}};
		if (cols[0][0].rows.empty ()) cols.erase (cols.begin ());
	}

	const ImGuiViewport *vp = ImGui::GetMainViewport ();
	const float pad = ui::Px (26), gap = ui::Px (36), cw = std::min (ui::Px (340), (vp->Size.x - 2 * pad - ui::Px (40)) / cols.size () - gap);
	const float rh = ui::Px (30), hh = ui::Px (36);
	const float w = cols.size () * (cw + gap) - gap + 2 * pad;
	float h = 0;
	for (const auto &col : cols) {
		float y = 0;
		for (const Section &s : col) if (!s.rows.empty ()) y += hh + s.rows.size () * rh + ui::Px (14);
		h = std::max (h, y);
	}
	h += 2 * ui::Px (18) - ui::Px (14);
	const ImVec2 at (vp->Pos.x + (vp->Size.x - w) * 0.5f, vp->Pos.y + ui::Px (70));
	ImDrawList *dl = ImGui::GetForegroundDrawList ();
	dl->AddRectFilled (at, ImVec2 (at.x + w, at.y + h), ui::Col32 (ui::PANEL, 0.94f), ui::Px (10));
	dl->AddRect (at, ImVec2 (at.x + w, at.y + h), ui::Col32 (ui::LINE), ui::Px (10));
	const ui::Fonts &fonts = ui::GetFonts ();
	for (size_t i = 0; i < cols.size (); i++) {
		const float x = at.x + pad + i * (cw + gap);
		float y = at.y + ui::Px (18);
		for (const Section &s : cols[i]) {
			if (s.rows.empty ()) continue;
			ui::PushFont (fonts.medium, ui::SIZE_SMALL);
			std::string t;
			for (char ch : s.title) t += (char)toupper ((unsigned char)ch), t += ' ';
			dl->AddText (ImVec2 (x, y + ui::Px (4)), ui::Col32 (ui::TEXT_DIM), t.c_str ());
			ui::PopFont ();
			dl->AddLine (ImVec2 (x, y + hh - ui::Px (9)), ImVec2 (x + cw, y + hh - ui::Px (9)), ui::Col32 (ui::DIVIDER), std::max (1.0f, ui::Scale ()));
			y += hh;
			for (const Row &r : s.rows) {
				ui::PushFont (fonts.mono, ui::SIZE_SMALL);
				float kx = x + cw;
				const float ch = ImGui::GetTextLineHeight () + ui::Px (6);
				for (size_t k = r.ids.size (); k-- > 0;) {
					const std::string text = c.Key (r.ids[k]);
					kx -= Cap (nullptr, ImVec2 (), text, false);
					const bool on = c.State (r.ids[k], v) > 0.5 || std::find (c.held.begin (), c.held.end (), r.ids[k]) != c.held.end ();
					Cap (dl, ImVec2 (kx, y + (rh - ch) * 0.5f), text, on);
					kx -= ui::Px (6);
				}
				ui::PopFont ();
				ui::PushFont (fonts.body, ui::SIZE_BODY);
				dl->PushClipRect (ImVec2 (x, y), ImVec2 (kx, y + rh), true);
				dl->AddText (ImVec2 (x, y + (rh - ImGui::GetTextLineHeight ()) * 0.5f), ui::Col32 (ui::TEXT), r.label.c_str ());
				dl->PopClipRect ();
				ui::PopFont ();
				y += rh;
			}
			y += ui::Px (14);
		}
	}
}

} // namespace controlsui
