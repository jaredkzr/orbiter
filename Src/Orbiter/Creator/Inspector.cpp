// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode: the hangar's inspector (the right-hand panel) - the
// selected element's settings, and the element edits (add, delete,
// duplicate, mirror). Each control writes into the document's definition;
// an edit is committed (an undo step, checks, a respawn) when a control is
// let go (drags, text) or at once (switches, lists, buttons).
// =======================================================================

#include "Hangar.h"
#include "Stages.h" // [guided]
#include "PlainWords.h" // [guided]
#include <functional>
#include <map>
#include "PartsAero.h" // [shape-edit]
#include "KitSession.h" // [shape-edit]
#include "Build.h" // [gizmo19]
#include "Calc.h" // [r19]
#include "Vessel.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace creator {

namespace {
	using vdef::json;
	Vector V (const Vec3 &a) { return Vector (a[0], a[1], a[2]); }

	void FieldLabel (const char *text)
	{
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::TEXT_DIM));
		ImGui::TextUnformatted (text);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}
	// the second of two groups side by side, level with the first
	void NextColumn ()
	{
		float y = ImGui::GetItemRectMin().y;
		ImGui::SameLine ();
		ImGui::SetCursorScreenPos (ImVec2(ImGui::GetCursorScreenPos().x, y));
		ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset = 0.0f;
	}
	float Half () { return (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f; }

	// ---- controls that commit -----------------------------------------------

	/// A number: dragged or typed; committed when let go
	bool Num (const char *label, double *v, const char *fmt, double speed, double lo = -1e12, double hi = 1e12, float width = -FLT_MIN, const char *anchor = nullptr)
	{
		ImGui::BeginGroup ();
		if (label && *label) FieldLabel (label);
		ImGui::SetNextItemWidth (width);
		ImGui::PushID (label ? label : fmt);
		bool ch = ImGui::DragScalar ("##n", ImGuiDataType_Double, v, (float)speed, &lo, &hi, fmt, ImGuiSliderFlags_AlwaysClamp);
		if (anchor) uianchor::SetItem (anchor);
		if (ImGui::IsItemDeactivatedAfterEdit ()) Edited ();
		ImGui::PopID ();
		ImGui::EndGroup ();
		return ch;
	}
	/// Two numbers side by side
	void Num2 (const char *l1, double *v1, const char *f1, double s1, const char *l2, double *v2, const char *f2, double s2,
		double lo1 = -1e12, double lo2 = -1e12)
	{
		float w = Half ();
		Num (l1, v1, f1, s1, lo1, 1e12, w);
		NextColumn ();
		Num (l2, v2, f2, s2, lo2, 1e12, w);
	}
	/// A vector: three numbers with coloured axis tags
	bool VecField (const char *label, Vec3 &v, const char *fmt = "%.2f", double speed = 0.01)
	{
		FieldLabel (label);
		ImGui::PushID (label);
		float w = ImGui::GetContentRegionAvail().x, sp = ui::Px (6), fw = (w - 2 * sp) / 3.0f;
		static const unsigned rgb[3] = { 0xE5534B, 0x57C27A, 0x4C8DF6 };
		bool ch = false;
		for (int i = 0; i < 3; i++) {
			if (i) ImGui::SameLine (0, sp);
			ImVec2 p = ImGui::GetCursorScreenPos ();
			ImGui::PushID (i);
			ImGui::SetNextItemWidth (fw);
			ImGui::PushStyleVar (ImGuiStyleVar_FramePadding, ImVec2(ui::Px (18), ImGui::GetStyle().FramePadding.y));
			ch |= ImGui::DragScalar ("##c", ImGuiDataType_Double, &v[i], (float)speed, nullptr, nullptr, fmt);
			ImGui::PopStyleVar ();
			if (ImGui::IsItemDeactivatedAfterEdit ()) Edited ();
			ImGui::PopID ();
			float h = ImGui::GetFrameHeight ();
			ImGui::GetWindowDrawList()->AddRectFilled (ImVec2(p.x + ui::Px (5), p.y + ui::Px (6)), ImVec2(p.x + ui::Px (8), p.y + h - ui::Px (6)),
				ImGui::ColorConvertFloat4ToU32 (ui::Srgb (rgb[i])), ui::Px (1));
		}
		ImGui::PopID ();
		return ch;
	}
	/// Text: committed when let go (or Enter)
	bool Text (const char *label, std::string &s, bool mono = false, bool multiline = false, const char *anchor = nullptr)
	{
		if (label && *label) FieldLabel (label);
		char buf[1024];
		snprintf (buf, sizeof(buf), "%s", s.c_str());
		ImGui::PushID (label);
		if (mono) ui::PushFont (ui::GetFonts().mono, ui::SIZE_BODY - 1);
		ImGui::SetNextItemWidth (-FLT_MIN);
		bool ch = multiline ? ImGui::InputTextMultiline ("##t", buf, sizeof(buf), ImVec2(-FLT_MIN, ImGui::GetTextLineHeight () * 4))
		                    : ImGui::InputText ("##t", buf, sizeof(buf));
		if (anchor) uianchor::SetItem (anchor);
		if (mono) ui::PopFont ();
		if (ch) s = buf;
		bool done = ImGui::IsItemDeactivatedAfterEdit ();
		ImGui::PopID ();
		return done;
	}
	/// A switch: committed at once
	bool Switch (const char *label, bool *v)
	{
		bool r = ui::Toggle (label, v);
		if (r) Edited ();
		return r;
	}
	/// One of a list (strings): committed at once
	bool Choose (const char *label, std::string &v, const std::vector<std::string> &items, const char *none = nullptr, const char *anchor = nullptr,
		std::function<std::string (const std::string &)> words = nullptr) // ([guided] words: what each item is shown as)
	{
		if (label && *label) FieldLabel (label);
		ImGui::PushID (label);
		ImGui::SetNextItemWidth (-FLT_MIN);
		bool ch = false;
		std::string shown = v.empty () && none ? none : (words ? words (v) : v);
		if (ui::BeginCombo ("##p", shown.c_str())) {
			if (none && ui::ComboItem (none, v.empty ())) v.clear (), ch = true;
			for (auto &i : items) {
				ImGui::PushID (i.c_str ());
				if (ui::ComboItem ((words ? words (i) : i).c_str(), i == v)) v = i, ch = true;
				ImGui::PopID ();
			}
			ui::EndCombo ();
		}
		if (anchor) uianchor::SetItem (anchor);
		ImGui::PopID ();
		if (ch) Edited ();
		return ch;
	}

	void InspectorHeader (const char *icon, const char *kind)
	{
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::ACCENT));
		ImGui::Text ("%s  %s", icon, kind);
		ImGui::PopStyleColor ();
		ui::PopFont ();
	}

	// rename an element (and what refers to it)
	template <typename T> T *Find (std::vector<T> &v, const std::string &id)
	{
		for (auto &e : v) if (e.id == id) return &e;
		return nullptr;
	}
	void RenameIn (std::vector<std::string> &v, const std::string &a, const std::string &b) { for (auto &x : v) if (x == a) x = b; }
	void Rename (Kind k, const std::string &from, const std::string &to)
	{
		vdef::VesselDef &d = H().doc.def;
		switch (k) {
		case Kind::THRUSTER:
			if (auto *t = Find (d.thrusters, from)) t->id = to;
			RenameIn (d.groups.main, from, to); RenameIn (d.groups.retro, from, to); RenameIn (d.groups.hover, from, to);
			for (auto &g : d.groups.rcs) RenameIn (g.second, from, to);
			for (auto &g : d.groups.user) RenameIn (g.second, from, to);
			break;
		case Kind::TANK:
			if (auto *t = Find (d.tanks, from)) t->id = to;
			for (auto &t : d.thrusters) if (t.tank == from) t.tank = to;
			break;
		case Kind::GEAR: if (auto *t = Find (d.gear.sets, from)) t->id = to; break;
		case Kind::DOCK: if (auto *t = Find (d.docks, from)) t->id = to; break;
		case Kind::ATTACH: if (auto *t = Find (d.attachments, from)) t->id = to; break;
		case Kind::LIGHT: if (auto *t = Find (d.lights, from)) t->id = to; break;
		case Kind::ANIM:
			if (auto *t = Find (d.animations, from)) t->id = to;
			for (auto &s : d.aero.surfaces) if (s.anim == from) s.anim = to;
			for (auto &a : d.actions) for (auto &e : a.effects) if (e.target == from) e.target = to; else if (e.target == "anim:" + from) e.target = "anim:" + to;
			break;
		case Kind::ACTION: if (auto *t = Find (d.actions, from)) t->id = to; break;
		default: break;
		}
	}
	/// The element's id, editable (a rename), with duplicate, mirror and delete
	void IdRow (Kind k, bool mirror = true)
	{
		Hangar &h = H();
		std::string id = h.sel.id;
		ui::PushFont (ui::GetFonts().strong, ui::SIZE_LARGE);
		float bw = ImGui::GetFrameHeight () * (mirror ? 3.6f : 2.4f);
		ImGui::SetNextItemWidth (-bw);
		char buf[64];
		snprintf (buf, sizeof(buf), "%s", id.c_str());
		ImGui::InputText ("##id", buf, sizeof(buf));
		uianchor::SetItem ("hangar.id");
		ui::PopFont ();
		if (ImGui::IsItemDeactivatedAfterEdit () && strcmp (buf, id.c_str())) {
			std::string to = buf;
			if (!ValidClassName (to)) h.status = "An id is letters, digits, _ and -", h.statusError = true, h.statusT = 0;
			else if (NewId (h.doc.def, k, to) != to) h.status = "\"" + to + "\" is taken", h.statusError = true, h.statusT = 0;
			else { Rename (k, id, to); h.sel.id = to; Edited (); }
		}
		ImGui::SameLine ();
		if (ui::IconButton (ICON_LC_COPY, "Duplicate")) DuplicateSelected (false);
		uianchor::SetItem ("hangar.duplicate");
		if (mirror) {
			ImGui::SameLine (0, ui::Px (2));
			if (ui::IconButton (ICON_LC_FLIP_HORIZONTAL_2, "Mirror: a twin on the other side (x)")) DuplicateSelected (true);
			uianchor::SetItem ("hangar.mirror");
		}
		ImGui::SameLine (0, ui::Px (2));
		if (ui::IconButton (ICON_LC_TRASH_2, "Delete (Del)")) DeleteSelected ();
		uianchor::SetItem ("hangar.delete");
	}

	// a direction from a list of the axes (or as it is)
	bool DirPick (const char *label, Vec3 &dir)
	{
		bool ch = false;
		static const struct { const char *name; Vec3 v; } dirs[] = {
			{ "Forward  (+z)", { 0, 0, 1 } }, { "Back  (-z)", { 0, 0, -1 } }, { "Up  (+y)", { 0, 1, 0 } },
			{ "Down  (-y)", { 0, -1, 0 } }, { "Right  (+x)", { 1, 0, 0 } }, { "Left  (-x)", { -1, 0, 0 } } };
		FieldLabel (label);
		ImGui::PushID (label);
		const char *shown = "Custom";
		for (auto &d : dirs) if (std::fabs (d.v[0] - dir[0]) + std::fabs (d.v[1] - dir[1]) + std::fabs (d.v[2] - dir[2]) < 1e-6) shown = d.name;
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ui::BeginCombo ("##dir", shown)) {
			for (auto &d : dirs) if (ui::ComboItem (d.name, shown == d.name)) { dir = d.v; ch = true; }
			ui::EndCombo ();
		}
		ImGui::PopID ();
		return ch;
	}

	std::vector<std::string> Ids (const std::vector<vdef::Tank> &v) { std::vector<std::string> r; for (auto &e : v) r.push_back (e.id); return r; }
	std::vector<std::string> AnimIds () { std::vector<std::string> r; for (auto &e : H().doc.def.animations) r.push_back (e.id); return r; }

	bool InGroup (const std::vector<std::string> &g, const std::string &id) { return std::find (g.begin(), g.end(), id) != g.end(); }
	void ToggleIn (std::vector<std::string> &g, const std::string &id)
	{
		auto it = std::find (g.begin(), g.end(), id);
		if (it != g.end()) g.erase (it); else g.push_back (id);
	}
	bool Chip (const char *label, bool on)
	{
		// [impl18] on: filled with the accent, dark text and a tick; off: only an outline, dim text -
		// which one is on reads at a glance (the tester could not tell)
		ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (14));
		ImGui::PushStyleVar (ImGuiStyleVar_FramePadding, ImVec2(ui::Px (10), ui::Px (5)));
		ImGui::PushStyleVar (ImGuiStyleVar_FrameBorderSize, on ? 0.0f : ui::Px (1));
		ImGui::PushStyleColor (ImGuiCol_Button, on ? ui::Col (ui::ACCENT, 0.95f) : ui::Col (ui::WINDOW, 0.0f));
		ImGui::PushStyleColor (ImGuiCol_ButtonHovered, on ? ui::Col (ui::ACCENT, 0.80f) : ui::Col (ui::RAISED_HOVER));
		ImGui::PushStyleColor (ImGuiCol_ButtonActive, ui::Col (ui::ACCENT, 0.60f));
		ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE));
		ImGui::PushStyleColor (ImGuiCol_Text, on ? ui::Col (ui::BACKDROP) : ui::Col (ui::TEXT_DIM));
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL + 0.5f);
		bool r = ImGui::Button (label);
		ui::PopFont ();
		ImGui::PopStyleColor (5);
		ImGui::PopStyleVar (3);
		return r;
	}
	/// Chips wrapped to the width
	void ChipFlow (float &x, float w)
	{
		float iw = ImGui::GetItemRectSize().x;
		x += iw + ui::Px (6);
		ImGui::SameLine (0, ui::Px (6));
		(void)w;
	}

	// [impl18] the attitude jets (in an RCS group, not main, hover or retro)
	std::vector<std::string> RcsJets (const vdef::VesselDef &d)
	{
		std::set<std::string> big (d.groups.main.begin (), d.groups.main.end ());
		big.insert (d.groups.hover.begin (), d.groups.hover.end ());
		big.insert (d.groups.retro.begin (), d.groups.retro.end ());
		std::vector<std::string> out;
		for (const auto &t : d.thrusters) {
			if (big.count (t.id)) continue;
			for (const auto &g : d.groups.rcs) if (std::find (g.second.begin (), g.second.end (), t.id) != g.second.end ()) { out.push_back (t.id); break; }
		}
		return out;
	}
	/// [impl18] "Feed all RCS from ...": every attitude jet draws from one tank (its feed list dropped)
	void FeedAllRcs (vdef::VesselDef &d)
	{
		std::vector<std::string> jets = RcsJets (d);
		if (jets.size () < 2) return;
		std::vector<std::string> tanks;
		for (const auto &t : d.tanks) tanks.push_back (t.id);
		std::string pick;
		if (Choose ("Feed all RCS jets from", pick, tanks, "Choose a tank ...", "hangar.rcs.feedall",
			[&](const std::string &id) { return stages::TankName (d, id); }) && !pick.empty ()) {
			for (auto &t : d.thrusters)
				if (std::find (jets.begin (), jets.end (), t.id) != jets.end ()) { t.tank = pick; t.extra.erase ("feed"); }
			Hangar &h = H();
			h.status = std::to_string (jets.size ()) + " RCS jets draw from " + stages::TankName (d, pick) + " now";
			h.statusError = false, h.statusT = 0;
		}
	}

	// the json bags of the fx keys (thruster plume, sound, light; the vessel's sound)
	json &Obj (json &bag, const char *key)
	{
		if (!bag.contains (key) || !bag[key].is_object ()) bag[key] = json::object ();
		return bag[key];
	}
	double Get (const json &o, const char *key, double dflt) { return o.contains (key) && o[key].is_number () ? o[key].get<double> () : dflt; }
}

// =======================================================================
// Element edits

void AddElement (Kind k)
{
	Hangar &h = H();
	if (h.doc.readOnly) return;
	vdef::VesselDef &d = h.doc.def;
	Vector lo (-1, -1, -1), hi (1, 1, 1);
	ShipBox (lo, hi);
	Vector c = (lo + hi) * 0.5;
	Vec3 cg = Cg ();
	double weight = std::max (1.0, h.fig.full) * 9.81;
	Selection s;
	s.kind = k;
	switch (k) {
	case Kind::TANK: {
		vdef::Tank t;
		t.id = NewId (d, k, d.tanks.empty () ? "main" : "tank");
		t.capacity = std::max (100.0, std::round (0.5 * std::max (1.0, h.fig.dry) / 100) * 100);
		d.tanks.push_back (t);
		s.id = t.id;
		break;
	}
	case Kind::THRUSTER: {
		vdef::Thruster t;
		t.id = NewId (d, k, d.thrusters.empty () ? "main" : "thruster");
		t.pos = { cg[0], cg[1], lo.z };
		t.dir = { 0, 0, 1 };
		t.thrust = std::round (1.2 * weight / 100) * 100;
		t.isp = 3000;
		if (!d.tanks.empty ()) t.tank = d.tanks[0].id;
		vdef::Exhaust e;
		e.width = std::max (0.2, std::round (0.0025 * std::sqrt (t.thrust) * 10) / 10);
		e.length = 8 * e.width;
		t.exhausts.push_back (e);
		d.thrusters.push_back (t);
		if (d.groups.main.empty ()) d.groups.main.push_back (t.id);
		s.id = t.id;
		h.tool = 2; // (then a click on the mesh puts it there)
		h.status = "Thruster added: click the mesh where it goes (Place on mesh), or move it";
		h.statusError = false, h.statusT = 0;
		break;
	}
	case Kind::GEAR: {
		vdef::TouchdownSet g;
		g.id = NewId (d, k, d.gear.sets.empty () ? "gear" : "set");
		GearFromHulls (g);
		g.id = NewId (d, k, d.gear.sets.empty () ? "gear" : "set");
		d.gear.sets.push_back (g);
		s.id = g.id;
		break;
	}
	case Kind::DOCK: {
		vdef::Dock t;
		t.id = NewId (d, k, "nose");
		t.pos = { c.x, c.y, hi.z };
		t.dir = { 0, 0, 1 }, t.rot = { 0, 1, 0 };
		d.docks.push_back (t);
		s.id = t.id;
		h.tool = 2;
		break;
	}
	case Kind::ATTACH: {
		vdef::Attachment t;
		t.id = NewId (d, k, "payload");
		t.pos = { c.x, lo.y, c.z };
		t.dir = { 0, -1, 0 }, t.rot = { 0, 0, 1 };
		t.tag = "XS";
		d.attachments.push_back (t);
		s.id = t.id;
		break;
	}
	case Kind::LIGHT: {
		vdef::Light t;
		t.id = NewId (d, k, "beacon");
		t.type = "beacon";
		t.pos = { c.x, hi.y, c.z };
		t.colour = { 1, 0.2, 0.2 };
		t.size = 0.3, t.falloff = 0.4, t.period = 1.0, t.duration = 0.1;
		t.shape = "diffuse";
		d.lights.push_back (t);
		s.id = t.id;
		h.tool = 2;
		break;
	}
	case Kind::ANIM: {
		vdef::Animation a;
		a.id = NewId (d, k, "anim");
		a.duration = 5.0;
		a.sound = "motor";
		d.animations.push_back (a);
		s.id = a.id;
		break;
	}
	case Kind::ACTION: {
		vdef::Action a;
		a.id = NewId (d, k, "action");
		a.label = "New action";
		vdef::ActionEffect e;
		e.op = "toggle";
		if (!d.animations.empty ()) e.target = d.animations[0].id;
		a.effects.push_back (e);
		d.actions.push_back (a);
		s.id = a.id;
		break;
	}
	default: return;
	}
	h.sel = s;
	Edited ();
}

void DeleteSelected ()
{
	Hangar &h = H();
	if (h.doc.readOnly) return;
	vdef::VesselDef &d = h.doc.def;
	const Selection s = h.sel;
	auto erase = [&](auto &v) { v.erase (std::remove_if (v.begin(), v.end(), [&](auto &e) { return e.id == s.id; }), v.end()); };
	auto unref = [&](std::vector<std::string> &g) { g.erase (std::remove (g.begin(), g.end(), s.id), g.end()); };
	switch (s.kind) {
	case Kind::TANK: erase (d.tanks); for (auto &t : d.thrusters) if (t.tank == s.id) t.tank.clear (); break;
	case Kind::THRUSTER:
		erase (d.thrusters);
		unref (d.groups.main); unref (d.groups.retro); unref (d.groups.hover);
		for (auto &g : d.groups.rcs) unref (g.second);
		for (auto &g : d.groups.user) unref (g.second);
		for (auto it = d.groups.rcs.begin(); it != d.groups.rcs.end(); ) if (it->second.empty ()) it = d.groups.rcs.erase (it); else ++it;
		break;
	case Kind::GEAR:
		for (auto &g : d.gear.sets)
			if (g.id == s.id && s.point >= 0 && s.point < (int)g.points.size()) {
				if (g.points.size () <= 3) { h.status = "A touchdown set needs three points", h.statusError = true, h.statusT = 0; return; }
				g.points.erase (g.points.begin() + s.point);
				h.sel.point = -1;
				Edited ();
				return;
			}
		erase (d.gear.sets);
		break;
	case Kind::DOCK: erase (d.docks); break;
	case Kind::ATTACH: erase (d.attachments); break;
	case Kind::LIGHT: erase (d.lights); break;
	case Kind::ANIM: erase (d.animations); break;
	case Kind::ACTION: erase (d.actions); break;
	default: return;
	}
	h.sel = Selection ();
	h.sel.kind = s.kind;
	Edited ();
}

void DuplicateSelected (bool mirror)
{
	Hangar &h = H();
	if (h.doc.readOnly) return;
	vdef::VesselDef &d = h.doc.def;
	Selection s = h.sel;
	auto twin = [&](auto &v, auto fix) {
		for (size_t i = 0; i < v.size(); i++)
			if (v[i].id == s.id) {
				auto e = v[i];
				e.id = mirror ? TwinId (d, s.kind, s.id) : NewId (d, s.kind, s.id + "_copy");
				if (mirror) fix (e);
				v.push_back (e);
				h.sel.id = e.id;
				return true;
			}
		return false;
	};
	bool ok = false;
	switch (s.kind) {
	case Kind::THRUSTER:
		ok = twin (d.thrusters, [](vdef::Thruster &t) { t.pos = MirrorX (t.pos); t.dir = MirrorX (t.dir);
			for (auto &e : t.exhausts) { if (e.pos) e.pos = MirrorX (*e.pos); if (e.dir) e.dir = MirrorX (*e.dir); } });
		if (ok) { // (in the same groups as the original)
			std::string id = h.sel.id;
			auto join = [&](std::vector<std::string> &g) { if (InGroup (g, s.id) && !InGroup (g, id)) g.push_back (id); };
			join (d.groups.main); join (d.groups.retro); join (d.groups.hover);
			for (auto &g : d.groups.user) join (g.second);
		}
		break;
	case Kind::TANK: ok = twin (d.tanks, [](vdef::Tank &) {}); break;
	case Kind::DOCK: ok = twin (d.docks, [](vdef::Dock &t) { t.pos = MirrorX (t.pos); t.dir = MirrorX (t.dir); t.rot = MirrorX (t.rot); }); break;
	case Kind::ATTACH: ok = twin (d.attachments, [](vdef::Attachment &t) { t.pos = MirrorX (t.pos); t.dir = MirrorX (t.dir); t.rot = MirrorX (t.rot); }); break;
	case Kind::LIGHT: ok = twin (d.lights, [](vdef::Light &t) { t.pos = MirrorX (t.pos); t.dir = MirrorX (t.dir); }); break;
	case Kind::GEAR:
		for (auto &g : d.gear.sets)
			if (g.id == s.id && s.point >= 0 && s.point < (int)g.points.size()) {
				vdef::TouchdownPoint p = g.points[s.point];
				if (mirror) p.pos = MirrorX (p.pos);
				g.points.push_back (p);
				h.sel.point = (int)g.points.size() - 1;
				ok = true;
				break;
			}
		if (!ok) ok = twin (d.gear.sets, [](vdef::TouchdownSet &t) { for (auto &p : t.points) p.pos = MirrorX (p.pos); });
		break;
	case Kind::ANIM: ok = twin (d.animations, [](vdef::Animation &) {}); break;
	case Kind::ACTION: ok = twin (d.actions, [](vdef::Action &a) { a.keys.clear (); }); break;
	default: break;
	}
	if (ok) Edited ();
}

// =======================================================================
// The inspector

void HangarDlg::DrawInspector ()
{
	Hangar &h = H();
	float y = top + m;
	ImGui::SetNextWindowPos (ImVec2(ds.x - m - rw, y));
	ImGui::SetNextWindowSize (ImVec2(rw, ds.y - y - m));
	ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 0.96f));
	ImGui::PushStyleColor (ImGuiCol_Border, ui::Col (ui::LINE, 0.9f));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (10));
	ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (16), ui::Px (14)));
	bool open = ImGui::Begin ("##hinspect", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
	ImGui::PopStyleVar (2);
	ImGui::PopStyleColor (2);
	if (open) {
		ImGui::BeginDisabled (h.doc.readOnly);
		switch (h.sel.kind) {
		case Kind::GENERAL: InspectGeneral (); break;
		case Kind::MASS: InspectMass (); break;
		case Kind::CAMERA: InspectCamera (); break;
		case Kind::TANK: InspectTank (); break;
		case Kind::THRUSTER: InspectThruster (); break;
		case Kind::GROUPS: InspectGroups (); break;
		case Kind::GEAR: InspectGear (); break;
		case Kind::DOCK: InspectDock (); break;
		case Kind::ATTACH: InspectAttach (); break;
		case Kind::AERO: InspectAero (); break;
		case Kind::LIGHT: InspectLight (); break;
		case Kind::SOUND: InspectSound (); break;
		case Kind::ANIM: InspectAnim (); break;
		case Kind::ACTION: InspectAction (); break;
		default:
			ImGui::EndDisabled ();
			InspectorHeader (ICON_LC_MOUSE_POINTER_2, "NOTHING SELECTED");
			ui::TextDim ("Choose a part of the ship on the left, or click a mark in the view. "
				"Drag in the view to look around; the wheel zooms; F frames the ship.");
			if (h.doc.readOnly) {
				ImGui::Dummy (ImVec2(0, ui::Px (8)));
				ui::TextDim ("This is an example ship: it cannot be changed here. Duplicate it on the launchpad's Create page to make it your own.");
			}
			ImGui::BeginDisabled (h.doc.readOnly);
			break;
		}
		ImGui::EndDisabled ();
	}
	ImGui::End ();
}

// a list kind with nothing chosen: what it is, and adding one
static bool ListIntro (Kind k, const char *icon, const char *text)
{
	Hangar &h = H();
	if (!h.sel.id.empty ()) return false;
	InspectorHeader (icon, KindName (k));
	ui::TextDim ("%s", text);
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	if (ui::PrimaryButton ((std::string (ICON_LC_PLUS "  Add ") + (k == Kind::GEAR ? "a touchdown set" : k == Kind::ATTACH ? "an attachment" : k == Kind::ANIM ? "an animation" : k == Kind::ACTION ? "an action" : k == Kind::TANK ? "a tank" : k == Kind::THRUSTER ? "a thruster" : k == Kind::DOCK ? "a dock" : "a light")).c_str(), ImVec2(-FLT_MIN, 0)))
		AddElement (k);
	uianchor::SetItem ((std::string ("hangar.new.") + KindName (k)).c_str());
	return true;
}

// [r19] the ship's tech level (design 19, 9): another level recalculates every calculated number, after asking.
// [merge] (the model lane's block in InspectGeneral, as a function with its anchors' prefix: Systems' General
// (hangar.tech) and Build's part inspector (build.tech) show it; its logic unchanged). True: recalculated
bool TechLevelRow (vdef::VesselDef &d, const char *anchor)
{
	bool done = false;
	{
		static int ask = -1; // (the level asked about; -1 none)
		ui::SectionHeader ("Tech level");
		const tech::Level cur = tech::Of (d);
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ui::BeginCombo ("##tech", tech::Name (cur))) {
			for (tech::Level l : { tech::LEGACY, tech::REAL, tech::FUTURE })
				if (ui::ComboItem (tech::Name (l), l == cur) && l != cur) ask = (int)l;
			ui::EndCombo ();
		}
		uianchor::SetItem (anchor);
		if (ask >= 0 && (tech::Level)ask != cur) {
			ui::TextDim ("%s", calc::SetLevelQuestion ((tech::Level)ask).c_str ());
			float bw = (ImGui::GetContentRegionAvail ().x - ImGui::GetStyle ().ItemSpacing.x) / 2.0f;
			if (ui::PrimaryButton (ICON_LC_CALCULATOR "  Recalculate", ImVec2(bw, 0))) { if (calc::SetLevel (d, kit::Installed (), (tech::Level)ask)) Edited (), done = true; ask = -1; }
			uianchor::SetItem ((std::string (anchor) + ".yes").c_str ());
			ImGui::SameLine ();
			if (ui::SecondaryButton ("Cancel", ImVec2(bw, 0))) ask = -1;
			uianchor::SetItem ((std::string (anchor) + ".no").c_str ());
		} else ask = -1;
	}
	return done;
}

void HangarDlg::InspectGeneral ()
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	InspectorHeader (ICON_LC_INFO, "GENERAL");
	ImGui::BeginChild ("##ig", ImVec2(0, 0));
	if (Text ("Title", d.meta.title, false, false, "hangar.title")) Edited ();
	if (Text ("Description", d.meta.description, false, true)) Edited ();
	if (Text ("Author", d.meta.author)) Edited ();
	FieldLabel ("Class (its folder)");
	ui::PushFont (ui::GetFonts().mono, ui::SIZE_BODY - 1);
	ImGui::TextUnformatted (h.doc.path.c_str());
	ui::PopFont ();
	ui::SectionHeader ("Body");
	double size = d.size ? *d.size : 10.0;
	if (Num ("Size (mean radius)", &size, "%.2f m", 0.05, 0.1)) d.size = size;
	Vector lo, hi;
	if (ShipBox (lo, hi)) {
		if (ui::SecondaryButton (ICON_LC_SPARKLES "  Size from the mesh")) {
			d.size = std::round (0.5 * std::max ({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }) * 100) / 100;
			Edited ();
		}
	}
	Switch ("Can take the focus", &d.meta.focusable);
	TechLevelRow (d, "hangar.tech"); // [r19] (the ship's tech level; [merge] a function: Build's inspector shows it too)
	ui::SectionHeader ("Picture");
	ui::TextDim (d.meta.thumbnail.empty () ? "None yet: taken from a 3/4 view with the next Save." : ("%s (taken again with each Save)"), d.meta.thumbnail.c_str());
	if (ui::SecondaryButton (ICON_LC_CAMERA "  Take picture (this view)", ImVec2(-FLT_MIN, 0))) {
		if (d.meta.thumbnail != PICTURE) { d.meta.thumbnail = PICTURE; Edited (); }
		TakePicture (false);
	}
	uianchor::SetItem ("hangar.picture");
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void HangarDlg::InspectMass ()
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	InspectorHeader (ICON_LC_WEIGHT, "MASS AND BALANCE");
	ImGui::BeginChild ("##im", ImVec2(0, 0));
	if (d.parts.empty ()) { ui::TextDim ("No parts."); ImGui::EndChild (); return; }
	vdef::Part &p = d.parts[0];
	if (d.parts.size () > 1) ui::TextDim ("The ship has %d parts; this is its first, %s.", (int)d.parts.size(), p.id.c_str());
	ui::SectionHeader ("Empty mass");
	Num ("Mass, without fuel", &p.mass, "%.0f kg", std::max (1.0, p.mass * 0.002), 0.1, 1e12, -FLT_MIN, "hangar.mass");
	ui::SectionHeader ("Centre of gravity");
	Vec3 cg = p.cg.value_or (Vec3{ 0, 0, 0 });
	if (VecField ("Position [m] (the part's frame: its mesh's)", cg)) p.cg = cg;
	ui::TextDim ("Drag its handles in the view, or the CG symbol.");
	ui::SectionHeader ("Inertia");
	Vec3 in = p.inertia ? *p.inertia : Vec3{ 0, 0, 0 };
	if (VecField ("Moments per unit mass [m²] (x pitch, y yaw, z roll)", in, "%.2f", 0.02)) p.inertia = in;
	Vector lo, hi;
	if (ShipBox (lo, hi) && ui::SecondaryButton (ICON_LC_SPARKLES "  Inertia from the mesh's box")) {
		Vector e = hi - lo;
		p.inertia = Vec3{ std::round (0.7 * (e.y * e.y + e.z * e.z) / 12 * 100) / 100, std::round (0.7 * (e.x * e.x + e.z * e.z) / 12 * 100) / 100,
			std::round (0.7 * (e.x * e.x + e.y * e.y) / 12 * 100) / 100 };
		Edited ();
	}
	ui::SectionHeader ("With fuel");
	ui::Property ("Full:", "%.0f kg (fuel %.0f kg)", h.fig.full, h.fig.fuel);
	ImGui::EndChild ();
}

void HangarDlg::InspectCamera ()
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	InspectorHeader (ICON_LC_VIDEO, "COCKPIT CAMERA");
	ImGui::BeginChild ("##ic", ImVec2(0, 0));
	ui::TextDim ("Where the pilot sits: the glass cockpit's view (F1 in flight).");
	Vec3 p = d.cockpit.cameraPos ? *d.cockpit.cameraPos : Vec3{ 0, 0, 0 };
	if (VecField ("Position [m]", p)) d.cockpit.cameraPos = p;
	Vec3 dir = d.cockpit.cameraDir ? *d.cockpit.cameraDir : Vec3{ 0, 0, 1 };
	if (DirPick ("Looking", dir)) { d.cockpit.cameraDir = dir; if (!d.cockpit.cameraPos) d.cockpit.cameraPos = p; Edited (); }
	ImGui::EndChild ();
}

void HangarDlg::InspectTank ()
{
	Hangar &h = H();
	if (ListIntro (Kind::TANK, ICON_LC_FUEL, "Propellant: each thruster burns from one tank. Their capacities make the fuel mass.")) return;
	InspectorHeader (ICON_LC_FUEL, "TANK");
	IdRow (Kind::TANK, false); // (first: it may add or remove elements)
	vdef::Tank *t = Find (h.doc.def.tanks, h.sel.id);
	if (!t) return;
	ImGui::BeginChild ("##it", ImVec2(0, 0));
	Num ("Capacity", &t->capacity, "%.0f kg", std::max (1.0, t->capacity * 0.005), 0, 1e12, -FLT_MIN, "hangar.tank.capacity");
	Num2 ("Efficiency", &t->efficiency, "%.2f", 0.005, "Full at the start", &t->initial, "%.2f", 0.005, 0, 0);
	t->efficiency = std::clamp (t->efficiency, 0.0, 1.0); t->initial = std::clamp (t->initial, 0.0, 1.0);
	ui::SectionHeader ("Burnt by");
	int n = 0;
	for (auto &th : h.doc.def.thrusters) if (th.tank == t->id) { ui::TextDim ("%s", th.id.c_str()); n++; }
	if (!n) ui::TextDim ("No thruster yet.");
	ImGui::EndChild ();
}

void HangarDlg::InspectThruster ()
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	if (ListIntro (Kind::THRUSTER, ICON_LC_FLAME, "Engines and attitude thrusters. Add one, then click the mesh where its nozzle is (Place on mesh).")) return;
	InspectorHeader (ICON_LC_FLAME, "THRUSTER");
	IdRow (Kind::THRUSTER);
	vdef::Thruster *t = Find (d.thrusters, h.sel.id);
	if (!t) return;
	ImGui::BeginChild ("##ith", ImVec2(0, 0));
	ui::SectionHeader ("Placement");
	VecField ("Position [m]", t->pos);
	if (DirPick ("Thrust direction (it pushes this way)", t->dir)) Edited ();
	ui::SectionHeader ("Performance");
	const kit::ThrustField tf = kit::ThrustFieldFor (t->thrust);     // [thruster] (N for a few newtons, else kN)
	double tv = t->thrust / tf.per;
	if (Num ("Thrust, vacuum", &tv, tf.fmt, tf.step, 0, 1e12 / tf.per, -FLT_MIN, "hangar.thrust")) t->thrust = tv * tf.per;
	float w = Half ();
	Num ("Isp, vacuum", &t->isp, "%.0f m/s", 10, 0, 1e7, w);
	NextColumn ();
	ImGui::BeginGroup ();
	bool sl = t->ispRef.has_value ();
	double ref = sl ? *t->ispRef : t->isp;
	FieldLabel ("Isp, sea level");
	ImGui::SetNextItemWidth (w);
	ImGui::BeginDisabled (!sl);
	if (ImGui::DragScalar ("##ispsl", ImGuiDataType_Double, &ref, 10.0f, nullptr, nullptr, "%.0f m/s")) t->ispRef = ref;
	if (ImGui::IsItemDeactivatedAfterEdit ()) Edited ();
	ImGui::EndDisabled ();
	ImGui::EndGroup ();
	if (Switch ("Weaker in air (the Isp falls with pressure)", &sl)) { if (sl) t->ispRef = 0.8 * t->isp; else t->ispRef.reset (); Edited (); }
	std::vector<std::string> tanks = Ids (d.tanks);
	// [impl13] the tanks it draws from, in turn (a kit engine: those of its island, the farthest
	// first); at the Guided level the kit's, at Full the author's to change
	std::vector<std::string> feed;
	if (t->extra.contains ("feed") && t->extra["feed"].is_array ())
		for (const auto &x : t->extra["feed"]) if (x.is_string ()) feed.push_back (x.get<std::string> ());
	if (!stages::Full ()) {
		std::string was = t->tank;
		vdef::Thruster *t2 = nullptr;
		if (Choose (feed.size () > 1 ? "Tank (first of its feed)" : "Tank", t->tank, tanks, "None (no thrust)", "hangar.thruster.tank",
			[&](const std::string &id) { return stages::TankName (d, id); }) // [impl18] (the player's words)
			&& (t2 = Find (d.thrusters, h.sel.id)) != nullptr && (t = t2)->tank != was) {
			// [impl16] the feed follows the pick: the tank picked first (one not in the feed: the only one)
			auto it = std::find (feed.begin (), feed.end (), t->tank);
			if (t->tank.empty () || it == feed.end ()) feed.clear ();
			else feed.erase (it), feed.insert (feed.begin (), t->tank);
			if (feed.size () > 1) t->extra["feed"] = feed; else t->extra.erase ("feed");
			Edited ();
		}
		if (feed.size () > 1) {
			std::string l;
			for (const auto &x : feed) l += (l.empty () ? "" : ", ") + stages::TankName (d, x);
			ui::TextDim ("Draws from %s in turn: each tank emptied before the next.", l.c_str ());
		}
		// [impl18] an attitude jet: all of them fed from one tank at once
		std::vector<std::string> jets = RcsJets (d);
		if (std::find (jets.begin (), jets.end (), h.sel.id) != jets.end ()) {
			FeedAllRcs (d);
			if ((t = Find (d.thrusters, h.sel.id)) == nullptr) { ImGui::EndChild (); return; } // (an edit may have made the definition anew)
		}
	} else {
		FieldLabel ("Draws from, in turn");
		if (feed.empty () && !t->tank.empty ()) feed.push_back (t->tank);
		bool ch = false;
		for (const auto &id : tanks) {
			bool on = std::find (feed.begin (), feed.end (), id) != feed.end ();
			ImGui::PushID (id.c_str ());
			if (ImGui::Checkbox ((stages::TankName (d, id) + (stages::TankName (d, id) != id ? "  (" + id + ")" : std::string ()) + "##" + id).c_str (), &on)) { // [impl18]
				if (on) feed.push_back (id); else feed.erase (std::remove (feed.begin (), feed.end (), id), feed.end ());
				ch = true;
			}
			ImGui::PopID ();
		}
		if (ch) {
			if (feed.size () > 1) t->extra["feed"] = feed; else t->extra.erase ("feed");
			t->tank = feed.empty () ? std::string () : feed[0];
			Edited ();
		}
	}
	if (t->isp > 0 && t->thrust > 0) ui::TextDim ("Burns %.2f kg/s.", t->thrust / t->isp);
	ui::SectionHeader ("Groups");
	static const char *gn[3] = { "Main", "Hover", "Retro" };
	std::vector<std::string> *gs[3] = { &d.groups.main, &d.groups.hover, &d.groups.retro };
	std::string in;
	for (int i = 0; i < 3; i++) {
		if (i) ImGui::SameLine (0, ui::Px (6));
		bool on = InGroup (*gs[i], t->id);
		if (on) in += (in.empty () ? "" : " and ") + std::string (gn[i]);
		std::string l = std::string (on ? ICON_LC_CHECK " " : "") + gn[i] + "##" + gn[i];
		if (Chip (l.c_str(), on)) { ToggleIn (*gs[i], t->id); Edited (); }
		uianchor::SetItem ((std::string ("hangar.group.") + gn[i]).c_str());
	}
	// [impl18] (in words too: the throttle keys fire the Main group, the hover keys Hover)
	ui::TextDim ("%s", in.empty () ? "In no engine group: no key fires it (a step can)." : ("In " + in + ": " + (InGroup (d.groups.main, t->id) ? "the throttle keys (Ctrl+Num+, Num*) fire it." : InGroup (d.groups.hover, t->id) ? "the hover keys (Num0, Num.) fire it." : "the retro keys fire it.")).c_str ());
	std::string rcs;
	for (auto &g : d.groups.rcs) if (InGroup (g.second, t->id)) rcs += (rcs.empty () ? "" : ", ") + g.first;
	ui::TextDim ("Attitude (RCS): %s", rcs.empty () ? "none (Groups: Auto RCS)" : rcs.c_str());

	ui::SectionHeader ("Flame");
	if (t->exhausts.empty ()) {
		if (ui::SecondaryButton (ICON_LC_PLUS "  Add a flame")) {
			vdef::Exhaust e;
			e.width = std::max (0.2, std::round (0.0025 * std::sqrt (t->thrust) * 10) / 10);
			e.length = 8 * e.width;
			t->exhausts.push_back (e);
			Edited ();
		}
	} else {
		vdef::Exhaust &e = t->exhausts[0];
		Num2 ("Length", &e.length, "%.1f m", 0.05, "Width", &e.width, "%.2f m", 0.01, 0, 0);
	}
	json &pl = Obj (t->extra, "plume");
	std::string type = pl.contains ("type") && pl["type"].is_string () ? pl["type"].get<std::string> () : "";
	static const std::vector<std::string> types = { "hypergolic", "kerolox", "methalox", "hydrolox", "solid", "ion", "plasma", "rcs", "coldgas" };
	if (Choose ("Plume", type, types, "Automatic (from the Isp)")) {
		if (type.empty ()) pl.erase ("type"); else pl["type"] = type;
		if (pl.empty ()) t->extra.erase ("plume");
		Edited ();
	} else if (pl.empty ()) t->extra.erase ("plume");
	bool light = !(t->extra.contains ("light") && t->extra["light"] == "none");
	if (Switch ("Lights its surroundings", &light)) { if (light) t->extra.erase ("light"); else t->extra["light"] = "none"; Edited (); }
	bool gimbal = t->extra.contains ("gimbal") && t->extra["gimbal"].is_object ();
	if (Switch ("Gimbal (steers the thrust)", &gimbal)) {
		if (gimbal) t->extra["gimbal"] = { {"range", 5.0}, {"rate", 30.0} }; else t->extra.erase ("gimbal");
		Edited ();
	}
	if (gimbal) {
		json &g = t->extra["gimbal"];
		double range = Get (g, "range", 5), rate = Get (g, "rate", 30);
		float hw = Half ();
		if (Num ("Range", &range, "%.1f°", 0.1, 0, 45, hw)) g["range"] = range;
		NextColumn ();
		if (Num ("Rate", &rate, "%.0f°/s", 1, 0, 360, hw)) g["rate"] = rate;
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void HangarDlg::InspectGroups ()
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	InspectorHeader (ICON_LC_GIT_BRANCH, "THRUSTER GROUPS");
	ImGui::BeginChild ("##igr", ImVec2(0, 0));
	ui::TextDim ("The keys, the autopilots and the HUD fire thrusters by group. A thruster joins main, hover or retro in its own panel.");
	auto list = [&](const char *name, const std::vector<std::string> &g) {
		std::string s;
		for (auto &x : g) s += (s.empty () ? "" : ", ") + x;
		ui::Property (name, "%s", s.empty () ? "-" : s.c_str());
	};
	ui::SectionHeader ("Engines");
	list ("Main:", d.groups.main);
	list ("Hover:", d.groups.hover);
	list ("Retro:", d.groups.retro);
	ui::SectionHeader ("Attitude (RCS)");
	if (ui::PrimaryButton (ICON_LC_SPARKLES "  Auto RCS: groups from where they push", ImVec2(-FLT_MIN, 0))) {
		int n = AutoRcs (d, AutoInertia ()); // ([m0] the CG as the runtime's)
		Edited ();
		h.status = std::to_string (n) + " thrusters put in attitude groups";
		h.statusError = false, h.statusT = 0;
	}
	uianchor::SetItem ("hangar.autorcs");
	ui::TextDim ("Every thruster that is not main, hover or retro: turning (pitch, yaw, bank) by its torque about the CG, moving (left, right, up, down, forward, back) by its direction.");
	FeedAllRcs (d); // [impl18]
	for (const char *r : vdef::RCS_GROUPS) {
		auto it = d.groups.rcs.find (r);
		list ((std::string (r) + ":").c_str(), it == d.groups.rcs.end () ? std::vector<std::string> () : it->second);
	}
	if (!d.groups.user.empty ()) {
		ui::SectionHeader ("Your own");
		for (auto &g : d.groups.user) list ((g.first + ":").c_str(), g.second);
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void HangarDlg::InspectGear ()
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	if (ListIntro (Kind::GEAR, ICON_LC_PLANE_LANDING, "Touchdown points: where the ship meets the ground. A set needs three (the first three: its wheels); "
		"several sets switch by a condition (e.g. the gear's animation).")) {
		ImGui::Dummy (ImVec2(0, ui::Px (6)));
		double brake = d.gear.wheelBrake ? *d.gear.wheelBrake / 1000 : 0;
		if (Num ("Wheel brakes", &brake, "%.0f kN", 1, 0)) d.gear.wheelBrake = brake * 1000;
		return;
	}
	InspectorHeader (ICON_LC_PLANE_LANDING, "TOUCHDOWN SET");
	IdRow (Kind::GEAR, false);
	vdef::TouchdownSet *g = Find (d.gear.sets, h.sel.id);
	if (!g) return;
	ImGui::BeginChild ("##igear", ImVec2(0, 0));
	if (stages::Full () ? Text ("In use when (a condition; empty: otherwise)", g->when, true)
		: plainwords::Condition ("In use when", g->when, d, "otherwise (the usual set)", "hangar.gear.when")) Edited (); // [guided]
	ui::SectionHeader ("Points");
	if (ImGui::BeginTable ("##pts", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
		ImGui::TableSetupColumn ("#", ImGuiTableColumnFlags_WidthFixed, ui::Px (22));
		ImGui::TableSetupColumn ("x"); ImGui::TableSetupColumn ("y"); ImGui::TableSetupColumn ("z");
		ImGui::TableHeadersRow ();
		for (size_t i = 0; i < g->points.size(); i++) {
			ImGui::TableNextRow ();
			bool on = h.sel.point == (int)i;
			if (on) ImGui::TableSetBgColor (ImGuiTableBgTarget_RowBg0, ui::Col32 (ui::ACCENT, 0.16f));
			ImGui::TableNextColumn ();
			char lbl[16]; snprintf (lbl, sizeof(lbl), "%d", (int)i + 1);
			if (ImGui::Selectable (lbl, on, ImGuiSelectableFlags_SpanAllColumns)) h.sel.point = on ? -1 : (int)i;
			uianchor::SetItem (("hangar.point." + std::to_string (i + 1)).c_str());
			ui::PushFont (ui::GetFonts().mono, ui::SIZE_SMALL + 1);
			for (int k = 0; k < 3; k++) { ImGui::TableNextColumn (); ImGui::Text ("%.2f", g->points[i].pos[k]); }
			ui::PopFont ();
		}
		ImGui::EndTable ();
	}
	float w = Half ();
	if (ui::SecondaryButton (ICON_LC_SPARKLES "  From the mesh", ImVec2(w, 0))) { GearFromHulls (*g); h.sel.point = -1; Edited (); }
	uianchor::SetItem ("hangar.gear.frommesh");
	ImGui::SameLine ();
	if (ui::SecondaryButton (ICON_LC_PLUS "  Add a point", ImVec2(w, 0))) {
		vdef::TouchdownPoint p = g->points.empty () ? vdef::TouchdownPoint () : g->points.back ();
		g->points.push_back (p);
		h.sel.point = (int)g->points.size() - 1;
		h.tool = 2;
		Edited ();
	}
	if (h.sel.point >= 0 && h.sel.point < (int)g->points.size()) {
		vdef::TouchdownPoint &p = g->points[h.sel.point];
		ui::SectionHeader (("Point " + std::to_string (h.sel.point + 1)).c_str());
		VecField ("Position [m]", p.pos);
		Num2 ("Stiffness", &p.stiffness, "%.3g N/m", std::max (1.0, p.stiffness * 0.01), "Damping", &p.damping, "%.3g N s/m", std::max (1.0, p.damping * 0.01), 1, 0);
		Num2 ("Side friction", &p.mu, "%.2f", 0.01, "Rolling friction", &p.muLng, "%.2f", 0.005, 0, 0);
		double share = h.fig.full * 9.81 / std::max<size_t> (3, std::min<size_t> (3, g->points.size()));
		if (p.stiffness > 0) ui::TextDim ("Settles %.0f cm under its share of the weight on Earth.", 100 * share / p.stiffness);
	}
	ui::SectionHeader ("Wheels");
	bool steer = g->nosewheelSteering.value_or (d.gear.nosewheelSteering.value_or (false));
	if (Switch ("Nose-wheel steering", &steer)) { g->nosewheelSteering = steer; Edited (); }
	double brake = d.gear.wheelBrake ? *d.gear.wheelBrake / 1000 : 0;
	if (Num ("Brake force", &brake, "%.0f kN", 1, 0)) d.gear.wheelBrake = brake * 1000;
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void HangarDlg::InspectDock ()
{
	Hangar &h = H();
	if (ListIntro (Kind::DOCK, ICON_LC_LINK, "Docking ports: where another ship docks.")) return;
	InspectorHeader (ICON_LC_LINK, "DOCK");
	IdRow (Kind::DOCK);
	vdef::Dock *t = Find (h.doc.def.docks, h.sel.id);
	if (!t) return;
	ImGui::BeginChild ("##idk", ImVec2(0, 0));
	VecField ("Position [m]", t->pos);
	if (DirPick ("Facing (out of the port)", t->dir)) Edited ();
	if (DirPick ("Its up", t->rot)) Edited ();
	Switch ("Docking transmitter (IDS)", &t->ids);
	if (stages::Full () ? Text ("Captures only when (a condition; empty: always)", t->requires_, true)
		: plainwords::Condition ("Captures only when", t->requires_, h.doc.def, "always", "hangar.dock.when")) Edited (); // [guided]
	ImGui::EndChild ();
}

void HangarDlg::InspectAttach ()
{
	Hangar &h = H();
	if (ListIntro (Kind::ATTACH, ICON_LC_ANCHOR, "Attachment points: payloads hang here, or the ship hangs from a parent by one.")) return;
	InspectorHeader (ICON_LC_ANCHOR, "ATTACHMENT");
	IdRow (Kind::ATTACH);
	vdef::Attachment *t = Find (h.doc.def.attachments, h.sel.id);
	if (!t) return;
	ImGui::BeginChild ("##iat", ImVec2(0, 0));
	Switch ("The ship hangs from a parent by it", &t->toParent);
	VecField ("Position [m]", t->pos);
	if (DirPick ("Direction", t->dir)) Edited ();
	if (DirPick ("Its up", t->rot)) Edited ();
	if (Text ("Tag (what may attach; up to 7 letters)", t->tag, true)) { if (t->tag.size () > 7) t->tag.resize (7); Edited (); }
	Switch ("Loose (keeps the payload's attitude)", &t->loose);
	ImGui::EndChild ();
}

void HangarDlg::InspectAero ()
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	vdef::Aero &ae = d.aero;
	InspectorHeader (ICON_LC_WIND, "AERODYNAMICS");
	ImGui::BeginChild ("##iae", ImVec2(0, 0));
	// the model: from the shape (generated flat plates), flat plates by hand, tables, none
	bool generated = !ae.airfoils.empty () && ae.airfoils[0].extra.contains ("generated");
	bool table = !ae.airfoils.empty () && ae.airfoils[0].model.value ("type", "") == "table";
	int model = ae.airfoils.empty () ? 3 : generated ? 0 : table ? 2 : 1;
	bool fromParts = !ae.airfoils.empty () && ae.airfoils[0].extra.value ("generated", std::string ()) == "parts"; // [shape-edit]
	if (fromParts) model = 4, generated = false;
	bool canParts = fromParts;
	for (const vdef::Part &p : d.parts) if (vdef::DataOf (d, p).extra.value ("kit", json::object ()).value ("shape", std::string ()) == "panel") canParts = true;
	if (!canParts && partsaero::Uses (d, &kit::Installed ())) canParts = true; // [flights] (kit fins)
	int pick = model;
	static const char *models[] = { "From the shape", "Flat plate", "Table", "None", "From the parts" };
	ui::Segmented ("##aem", models, canParts ? 5 : 4, &pick);
	uianchor::SetItem ("hangar.aero.model");
	if (pick != model) {
		if (pick == 4) { ae.airfoils.clear (); ae.surfaces.clear (); partsaero::Make (d, &kit::Installed ()); Edited (); } // [shape-edit] [flights] (kit fins too)
		else if (pick == 0) AeroFromShape ();
		else if (pick == 3) { ae.airfoils.clear (); ae.extra.erase ("margin"); Edited (); }
		else if (pick == 1) {
			if (ae.airfoils.empty ()) {
				vdef::Airfoil a; a.id = "wing"; a.orientation = "vertical"; Vec3 cg = Cg (); a.ref = { cg[0], cg[1], cg[2] - 0.3 };
				a.chord = 5, a.area = 30, a.aspect = 2; a.model = { {"type", "flatplate"} };
				ae.airfoils.push_back (a);
			} else for (auto &a : ae.airfoils) { a.extra.erase ("generated"); if (a.model.value ("type", "") != "flatplate") a.model = { {"type", "flatplate"} }; }
			ae.extra.erase ("margin");
			Edited ();
		} else if (pick == 2) {
			// (a flat plate's coefficients sampled into a table, to edit)
			for (auto &a : ae.airfoils) {
				a.extra.erase ("generated");
				a.model = { {"type", "table"}, {"aoaDeg", {-180, -90, -20, -15, 0, 15, 20, 90, 180}},
					{"cl", {0, 0, -0.3, -1.1, 0, 1.1, 0.3, 0, 0}}, {"cm", {0, 0, 0, 0, 0, 0, 0, 0, 0}},
					{"cd", {0.05, 1.2, 0.35, 0.2, 0.02, 0.2, 0.35, 1.2, 0.05}} };
			}
			ae.extra.erase ("margin");
			Edited ();
		}
		ui::ScrollFade ();
		ImGui::EndChild ();
		return;
	}
	if (model == 0) {
		ui::TextDim ("Worked out from the mesh's silhouettes; the lift acts %.0f %% of a mean chord behind the CG, so that it flies stable. No trim for re-entry.", SHAPE_MARGIN * 100);
		if (ui::SecondaryButton (ICON_LC_SPARKLES "  Work it out again (after the mesh or CG changed)", ImVec2(-FLT_MIN, 0))) AeroFromShape ();
		uianchor::SetItem ("hangar.aero.again");
	} else if (model == 3) {
		ui::TextDim ("No wings: the ship has Orbiter's simple body drag (below). Choose From the shape for a ship that flies in air.");
	} else if (model == 4) { // [shape-edit] real balance from where the wings and fins are
		ui::TextDim ("From the parts: each wing or fin shape is an airfoil where it is, the bodies give slender-body lift; nothing is forced stable.");
		partsaero::Balance b = partsaero::Check (d);
		if (b.valid) {
			ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (b.state == "balanced" ? ui::ACCENT : b.state == "marginal" ? ui::CAUTION : ui::WARNING));
			ImGui::PushTextWrapPos (0);
			ImGui::TextUnformatted (b.text.c_str ());
			ImGui::PopTextWrapPos ();
			ImGui::PopStyleColor ();
			if (b.yaw.valid) ui::TextDim ("Pitch %.1f %%, yaw %.1f %% (5 %% is balanced)", 100 * b.pitch.share, 100 * b.yaw.share);
		}
		if (ui::SecondaryButton (ICON_LC_SCALE "  Balance it for me", ImVec2(-FLT_MIN, 0))) {
			vdef::VesselDef before = d;
			std::string said;
			bool okb = partsaero::BalanceForMe (d, kit::Installed (), said);
			h.status = said, h.statusError = !okb, h.statusT = 0;
			printf ("Creator: balance: %s\n", said.c_str ());
			if (vdef::Write (before) != vdef::Write (d)) Edited ();
		}
		uianchor::SetItem ("hangar.aero.balance");
	}
	if (model != 3) {
		ui::SectionHeader ("Wings");
		for (auto &a : ae.airfoils) {
			ImGui::PushID (a.id.c_str());
			ui::PushFont (ui::GetFonts().medium, ui::SIZE_BODY);
			ImGui::Text ("%s  (%s: %s)", a.id.c_str(), a.orientation == "vertical" ? "lift" : "side force", a.model.value ("type", "?").c_str());
			ui::PopFont ();
			ImGui::BeginDisabled (model == 0 || model == 4); // [shape-edit]
			Num2 ("Area", &a.area, "%.1f m²", 0.1, "Chord", &a.chord, "%.2f m", 0.01, 0, 0);
			Num ("Aspect ratio", &a.aspect, "%.2f", 0.01, 0);
			VecField ("Centre of pressure [m]", a.ref);
			if (model == 1) {
				json &md = a.model;
				double stall = Get (md, "stallDeg", 15), cd0 = Get (md, "cd0", 0.02);
				float w = Half ();
				if (Num ("Stall", &stall, "%.1f°", 0.1, 1, 60, w)) md["stallDeg"] = stall;
				NextColumn ();
				if (Num ("Drag at 0°", &cd0, "%.3f", 0.001, 0, 2, w)) md["cd0"] = cd0;
			} else if (model == 2 && a.model.contains ("aoaDeg") && a.model["aoaDeg"].is_array ()) {
				json &md = a.model;
				if (ImGui::BeginTable ("##tbl", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame)) {
					ImGui::TableSetupColumn ("aoa [deg]"); ImGui::TableSetupColumn ("cl"); ImGui::TableSetupColumn ("cm"); ImGui::TableSetupColumn ("cd");
					ImGui::TableHeadersRow ();
					size_t n = md["aoaDeg"].size ();
					static const char *cols[4] = { "aoaDeg", "cl", "cm", "cd" };
					for (size_t r = 0; r < n && r < 400; r++) {
						ImGui::TableNextRow ();
						for (int c = 0; c < 4; c++) {
							ImGui::TableNextColumn ();
							if (!md[cols[c]].is_array () || r >= md[cols[c]].size () || !md[cols[c]][r].is_number ()) continue;
							double v = md[cols[c]][r].get<double> ();
							ImGui::PushID ((int)(r * 4 + c));
							ImGui::SetNextItemWidth (-FLT_MIN);
							if (ImGui::DragScalar ("##v", ImGuiDataType_Double, &v, c == 0 ? 0.1f : 0.005f, nullptr, nullptr, c == 0 ? "%.1f" : "%.3f")) md[cols[c]][r] = v;
							if (ImGui::IsItemDeactivatedAfterEdit ()) Edited ();
							ImGui::PopID ();
						}
					}
					ImGui::EndTable ();
				}
			}
			ImGui::EndDisabled ();
			ImGui::PopID ();
			ImGui::Dummy (ImVec2(0, ui::Px (4)));
		}
		if (h.fig.hasCol) ui::TextDim ("Centre of lift %.2f m %s the CG.", std::fabs (h.fig.colMargin), h.fig.colMargin >= 0 ? "behind" : "AHEAD of");
	}
	ui::SectionHeader ("Control surfaces");
	for (size_t i = 0; i < ae.surfaces.size(); i++) {
		vdef::Surface &s = ae.surfaces[i];
		ImGui::PushID ((int)i);
		ui::PushFont (ui::GetFonts().medium, ui::SIZE_BODY);
		ImGui::Text ("%s  (%s)", s.id.c_str(), s.type.c_str());
		ui::PopFont ();
		ImGui::SameLine (ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight ());
		if (ui::IconButton (ICON_LC_TRASH_2, "Remove")) { ae.surfaces.erase (ae.surfaces.begin() + i); Edited (); ImGui::PopID (); break; }
		Num2 ("Area", &s.area, "%.2f m²", 0.01, "Lift change at full", &s.dcl, "%.2f", 0.01, 0, -10);
		VecField ("Where [m]", s.ref);
		std::vector<std::string> anims = AnimIds ();
		Choose ("Animation it moves", s.anim, anims, "None");
		ImGui::PopID ();
	}
	static const char *stypes[] = { "elevator", "rudder", "aileron", "flap", "elevatortrim", "ruddertrim" };
	if (ui::BeginCombo ("##addsurf", ICON_LC_PLUS "  Add a control surface")) {
		for (const char *st : stypes)
			if (ui::ComboItem (st, false)) {
				vdef::Surface s;
				s.type = st;
				s.id = st;
				for (int k = 2; std::any_of (ae.surfaces.begin(), ae.surfaces.end(), [&](auto &x) { return x.id == s.id; }); k++) s.id = std::string (st) + std::to_string (k);
				Vector lo, hi;
				s.area = 1.0, s.dcl = 1.0;
				if (ShipBox (lo, hi)) s.ref = { 0, 0, lo.z };
				if (std::string (st) == "aileron") s.ref = { hi.x * 0.8, 0, s.ref[2] };
				ae.surfaces.push_back (s);
				Edited ();
			}
		ui::EndCombo ();
	}
	ui::SectionHeader ("Body");
	Vec3 cs = ae.body.crossSections ? *ae.body.crossSections : Vec3{ 0, 0, 0 };
	if (VecField ("Cross sections [m²] (x, y, z)", cs, "%.1f", 0.1)) ae.body.crossSections = cs;
	Vec3 rd = ae.body.rotDrag ? *ae.body.rotDrag : Vec3{ 0, 0, 0 };
	if (VecField ("Rotation drag (pitch, yaw, roll)", rd, "%.3f", 0.001)) ae.body.rotDrag = rd;
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void HangarDlg::InspectLight ()
{
	Hangar &h = H();
	if (ListIntro (Kind::LIGHT, ICON_LC_LIGHTBULB, "Beacons (navigation lights, strobes) and lights that shine on things (spot, point).")) return;
	InspectorHeader (ICON_LC_LIGHTBULB, "LIGHT");
	IdRow (Kind::LIGHT);
	vdef::Light *l = Find (h.doc.def.lights, h.sel.id);
	if (!l) return;
	ImGui::BeginChild ("##il", ImVec2(0, 0));
	static const std::vector<std::string> types = { "beacon", "point", "spot" };
	Choose ("Kind", l->type, types);
	VecField ("Position [m]", l->pos);
	if (l->type == "beacon") {
		FieldLabel ("Colour");
		float c[3] = { (float)l->colour[0], (float)l->colour[1], (float)l->colour[2] };
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ImGui::ColorEdit3 ("##col", c, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) l->colour = { c[0], c[1], c[2] };
		if (ImGui::IsItemDeactivatedAfterEdit ()) Edited ();
		static const std::vector<std::string> shapes = { "compact", "diffuse", "star" };
		Choose ("Shape", l->shape, shapes);
		Num2 ("Size", &l->size, "%.2f m", 0.01, "Falloff", &l->falloff, "%.2f", 0.01, 0, 0);
		Num2 ("Flashes every", &l->period, "%.2f s", 0.01, "for", &l->duration, "%.2f s", 0.01, 0, 0);
	} else {
		FieldLabel ("Colour");
		float c[3] = { (float)l->diffuse[0], (float)l->diffuse[1], (float)l->diffuse[2] };
		if (ImGui::ColorEdit3 ("##dif", c, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) { l->diffuse[0] = c[0], l->diffuse[1] = c[1], l->diffuse[2] = c[2]; l->specular = l->diffuse; }
		if (ImGui::IsItemDeactivatedAfterEdit ()) Edited ();
		Num2 ("Range", &l->range, "%.0f m", 1, "Intensity", &l->intensity, "%.2f", 0.01, 0, 0);
		if (l->type == "spot") {
			if (DirPick ("Shining", l->dir)) Edited ();
			Num2 ("Cone, inner", &l->umbra, "%.0f°", 0.5, "outer", &l->penumbra, "%.0f°", 0.5, 0, 0);
		}
	}
	ui::SectionHeader ("When it is on");
	bool on = l->on;
	if (l->onWhen.empty ()) { if (Switch ("On", &on)) l->on = on; }
	if (stages::Full () ? Text ("Or when (a condition, e.g. switch:nav)", l->onWhen, true)
		: plainwords::Condition ("Or when", l->onWhen, h.doc.def, "only as set above", "hangar.light.when")) Edited (); // [guided]
	ImGui::EndChild ();
}

void HangarDlg::InspectSound ()
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	InspectorHeader (ICON_LC_VOLUME_2, "SOUND AND PLUMES");
	ImGui::BeginChild ("##isnd", ImVec2(0, 0));
	ui::TextDim ("Engines sound and look as their thrust and Isp suggest; these change that. The test fire (above the view) lets you hear and see them.");
	ui::SectionHeader ("The ship's sound");
	json &s = Obj (d.extra, "sound");
	static const struct { const char *key, *label; } keys[] = {
		{ "engine_level", "Engines, loudness" }, { "engine_pitch", "Engines, pitch" }, { "rumble", "Rumble" },
		{ "rcs_level", "Attitude thrusters" }, { "air_level", "Air rushing past" }, { "contact_level", "Ground contact" } };
	for (auto &k : keys) {
		double v = Get (s, k.key, 1.0);
		if (Num (k.label, &v, "%.2f x", 0.01, 0, 10)) s[k.key] = v;
	}
	if (ui::SecondaryButton ("All as automatic")) { d.extra.erase ("sound"); Edited (); }
	else if (s.empty ()) d.extra.erase ("sound");
	ui::SectionHeader ("Plumes");
	static const std::vector<std::string> types = { "hypergolic", "kerolox", "methalox", "hydrolox", "solid", "ion", "plasma", "rcs", "coldgas" };
	for (auto &t : d.thrusters) {
		if (t.thrust < 0.02 * std::max (1.0, h.fig.full * 9.81)) continue; // (the engines: attitude thrusters keep theirs)
		json &pl = Obj (t.extra, "plume");
		std::string type = pl.contains ("type") && pl["type"].is_string () ? pl["type"].get<std::string> () : "";
		if (Choose (t.id.c_str(), type, types, "Automatic (from the Isp)")) {
			if (type.empty ()) pl.erase ("type"); else pl["type"] = type;
			if (pl.empty ()) t.extra.erase ("plume");
			Edited ();
		} else if (pl.empty ()) t.extra.erase ("plume");
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void HangarDlg::InspectAnim ()
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	if (ListIntro (Kind::ANIM, ICON_LC_ROTATE_3D, "Moving parts (gear, doors): groups of the mesh turned or moved as a state goes from 0 to 1. An action's key moves them.")) return;
	InspectorHeader (ICON_LC_ROTATE_3D, "ANIMATION");
	IdRow (Kind::ANIM, false);
	vdef::Animation *a = Find (d.animations, h.sel.id);
	if (!a) return;
	ImGui::BeginChild ("##ian", ImVec2(0, 0));
	double dur = a->duration.value_or (0);
	if (Num ("Takes (0 to 1)", &dur, "%.1f s", 0.05, 0, 600)) a->duration = dur;
	{
		double st = a->start.value_or (a->initial);
		float w = Half ();
		Num ("Modelled at", &a->initial, "%.2f", 0.01, 0, 1, w);
		NextColumn ();
		if (Num ("Starts at", &st, "%.2f", 0.01, 0, 1, w)) a->start = st;
	}
	static const std::vector<std::string> sounds = { "motor", "door", "gear", "none" };
	Choose ("Sound while it moves", a->sound, sounds, "None");
	Switch ("Loops (play runs it round)", &a->loop);
	// preview on the live ship
	Vessel *ship = Ship ();
	if (ship) {
		double v = 0;
		oapiVesselChannel ((OBJHANDLE)ship, ("anim:" + a->id).c_str(), &v);
		float fv = (float)v;
		ImGui::EndDisabled ();
		FieldLabel ("Preview (moves the ship in the hangar)");
		if (ui::Slider ("##prev", &fv, 0, 1, "%.2f")) oapiSetVesselChannel ((OBJHANDLE)ship, ("anim:" + a->id).c_str(), fv);
		ImGui::BeginDisabled (h.doc.readOnly);
	}
	std::vector<std::string> groups = MeshGroups ();
	for (size_t ci = 0; ci < a->components.size(); ci++) {
		vdef::AnimComponent &c = a->components[ci];
		ImGui::PushID ((int)ci);
		ui::SectionHeader (("Moves " + std::to_string (ci + 1)).c_str());
		static const std::vector<std::string> types = { "rotate", "translate" };
		Choose ("How", c.type, types);
		// the mesh's groups: by label where they have one
		FieldLabel ("Mesh groups");
		ImGui::SetNextItemWidth (-FLT_MIN);
		std::string shown;
		for (auto &l : c.groupLabels) shown += (shown.empty () ? "" : ", ") + l;
		for (int gi : c.groups) shown += (shown.empty () ? "#" : ", #") + std::to_string (gi);
		if (ui::BeginCombo ("##grp", shown.empty () ? "None chosen" : shown.c_str())) {
			for (size_t gi = 0; gi < groups.size(); gi++) {
				bool byLabel = !groups[gi].empty ();
				bool on = byLabel ? std::find (c.groupLabels.begin(), c.groupLabels.end(), groups[gi]) != c.groupLabels.end()
					: std::find (c.groups.begin(), c.groups.end(), (int)gi) != c.groups.end();
				std::string name = byLabel ? groups[gi] : "#" + std::to_string (gi);
				if (ui::ComboItem (name.c_str(), on)) {
					if (byLabel) { if (on) c.groupLabels.erase (std::find (c.groupLabels.begin(), c.groupLabels.end(), groups[gi])); else c.groupLabels.push_back (groups[gi]); }
					else { if (on) c.groups.erase (std::find (c.groups.begin(), c.groups.end(), (int)gi)); else c.groups.push_back ((int)gi); }
					Edited ();
				}
			}
			ui::EndCombo ();
		}
		if (c.type == "translate") VecField ("Moves by [m]", c.shift);
		else {
			VecField ("About the point [m]", c.ref);
			VecField ("Axis", c.axis);
			Num ("Turns by", &c.angle, "%.1f°", 0.5);
		}
		Num2 ("From state", &c.range[0], "%.2f", 0.01, "to", &c.range[1], "%.2f", 0.01, 0, 0);
		if (ui::SecondaryButton (ICON_LC_TRASH_2 "  Remove this")) { a->components.erase (a->components.begin() + ci); Edited (); ImGui::PopID (); break; }
		ImGui::PopID ();
	}
	if (ui::SecondaryButton (ICON_LC_PLUS "  Move a part of the mesh", ImVec2(-FLT_MIN, 0))) {
		vdef::AnimComponent c;
		c.part = d.parts.empty () ? "" : d.parts[0].id;
		c.type = "rotate";
		c.axis = { 1, 0, 0 };
		c.angle = 90;
		a->components.push_back (c);
		Edited ();
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void HangarDlg::InspectAction ()
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	if (ListIntro (Kind::ACTION, ICON_LC_KEYBOARD, "What keys do: move an animation, flip a switch, fire a group. The key sheet (Alt+F1) lists them.")) return;
	InspectorHeader (ICON_LC_KEYBOARD, "ACTION");
	IdRow (Kind::ACTION, false);
	vdef::Action *a = Find (d.actions, h.sel.id);
	if (!a) return;
	ImGui::BeginChild ("##iac", ImVec2(0, 0));
	if (Text ("Label (on the key sheet)", a->label)) Edited ();
	std::string key = a->keys.empty () ? "" : a->keys[0];
	if (Text ("Key (e.g. G, Ctrl+B, Shift+Num 0)", key, true)) { if (key.empty ()) a->keys.clear (); else if (a->keys.empty ()) a->keys.push_back (key); else a->keys[0] = key; Edited (); }
	if (stages::Full () ? Text ("Works when (a condition; empty: always)", a->enabledWhen, true)
		: plainwords::Condition ("Works when", a->enabledWhen, d, "always", "hangar.action.when")) Edited (); // [guided]
	std::vector<std::string> targets;
	for (auto &an : d.animations) targets.push_back (an.id);
	for (auto &s : d.switches) targets.push_back ("switch:" + s.id);
	for (auto &s : d.states) targets.push_back ("state:" + s.id);
	for (size_t i = 0; i < a->effects.size(); i++) {
		vdef::ActionEffect &e = a->effects[i];
		ImGui::PushID ((int)i);
		ui::SectionHeader (("Does " + std::to_string (i + 1)).c_str());
		static const std::vector<std::string> ops = { "toggle", "set", "play", "stop", "thrusterGroup" };
		// [guided] the effects in plain words (Full: as written)
		auto opWords = [](const std::string &o) -> std::string {
			if (o == "toggle") return "Switch it over (open or close, next position)";
			if (o == "set") return "Set it to a value";
			if (o == "play") return "Play it (run on)";
			if (o == "stop") return "Stop it";
			if (o == "thrusterGroup") return "Set an engine group's throttle";
			return o;
		};
		auto targetWords = [&](const std::string &t) { return plainwords::Target (d, t); };
		auto groupWords = [](const std::string &g) -> std::string {
			static const std::map<std::string, std::string> w = { { "main", "Main engines" }, { "retro", "Retro engines" }, { "hover", "Hover engines" },
				{ "pitchup", "RCS: pitch up" }, { "pitchdown", "RCS: pitch down" }, { "yawleft", "RCS: yaw left" }, { "yawright", "RCS: yaw right" },
				{ "bankleft", "RCS: bank left" }, { "bankright", "RCS: bank right" }, { "right", "RCS: move right" }, { "left", "RCS: move left" },
				{ "up", "RCS: move up" }, { "down", "RCS: move down" }, { "forward", "RCS: move forward" }, { "back", "RCS: move back" } };
			auto it = w.find (g);
			return it != w.end () ? it->second : g;
		};
		bool guided = !stages::Full ();
		Choose ("What", e.op, ops, nullptr, nullptr, guided ? std::function<std::string (const std::string &)> (opWords) : nullptr);
		if (e.op == "thrusterGroup") {
			std::vector<std::string> grps = { "main", "retro", "hover" };
			for (const char *r : vdef::RCS_GROUPS) grps.push_back (r);
			for (auto &g : d.groups.user) grps.push_back (g.first);
			Choose ("Group", e.target, grps, nullptr, nullptr, guided ? std::function<std::string (const std::string &)> (groupWords) : nullptr);
			double lv = e.value.value_or (1);
			if (Num ("Level", &lv, "%.2f", 0.01, 0, 1)) e.value = lv;
		} else {
			Choose ("On", e.target, targets, "Nothing", nullptr, guided ? std::function<std::string (const std::string &)> (targetWords) : nullptr);
			if (e.op == "set") { double v = e.value.value_or (1); if (Num ("To", &v, "%.2f", 0.01)) e.value = v; }
		}
		if (a->effects.size () > 1 && ui::SecondaryButton (ICON_LC_TRASH_2 "  Remove this")) { a->effects.erase (a->effects.begin() + i); Edited (); ImGui::PopID (); break; }
		ImGui::PopID ();
	}
	if (ui::SecondaryButton (ICON_LC_PLUS "  Do something else too", ImVec2(-FLT_MIN, 0))) {
		vdef::ActionEffect e;
		e.op = "toggle";
		a->effects.push_back (e);
		a->doList = true;
		Edited ();
	}
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	ImGui::EndDisabled ();
	Vessel *ship = Ship ();
	if (ship && ui::SecondaryButton (ICON_LC_PLAY "  Try it on the ship", ImVec2(-FLT_MIN, 0))) oapiVesselAction ((OBJHANDLE)ship, a->id.c_str());
	ImGui::BeginDisabled (h.doc.readOnly);
	ImGui::EndChild ();
}

// =======================================================================
// [gizmo19] the Build part inspector's exact position and rotation (design 19, 6.3; called by BuildUI's
// DrawPart): the part's frame's origin [m] and its turn [deg] in the design frame; an edit is one move of
// the part and its symmetry (build::MovePart)

namespace build {

bool MultiPanel ()
{
	std::vector<std::string> sel = Selected ();
	if (sel.size () < 2) return false;
	ui::PushFont (ui::GetFonts().strong, ui::SIZE_LARGE);
	ImGui::Text ("%d parts selected", (int)sel.size ());
	ui::PopFont ();
	uianchor::SetItem ("build.multi");
	std::string ids;
	for (const std::string &id : sel) ids += (ids.empty () ? "" : ", ") + id;
	ImGui::PushTextWrapPos (0);
	ui::TextDim ("%s", ids.c_str ());
	ImGui::Dummy (ImVec2(0, ui::Px (6)));
	ui::TextDim ("The gizmo, the arrow keys, Delete and Ctrl+D act on all of them, each with its symmetry, as one edit. Shift-click a part to take it out; click one to select it alone.");
	ImGui::PopTextWrapPos ();
	return true;
}

bool SymmetryRow ()
{
	State &s = S();
	Hangar &h = H();
	std::vector<std::string> group = kit::SymGroup (h.doc.def, s.sel);
	if (group.size () < 2) return false;
	ui::SectionHeader ("Symmetry");
	ImGui::PushTextWrapPos (0);
	if (kit::InferredSym (h.doc.def, s.sel)) // [r19] (a set by where its copies hang)
		ui::TextDim ("It and %d alike parts hang the same way on a symmetric set: an edit reaches all %d; Delete asks whether to take them all.", (int)group.size () - 1, (int)group.size ());
	else ui::TextDim ("An edit to it reaches all %d copies.", (int)group.size ());
	ImGui::PopTextWrapPos ();
	ImGui::BeginDisabled (h.doc.readOnly);
	bool go = ui::SecondaryButton ("Make independent", ImVec2(-FLT_MIN, 0));
	ImGui::EndDisabled ();
	uianchor::SetItem ("build.part.independent");
	if (!go) return false;
	vdef::VesselDef d = h.doc.def;
	if (!kit::MakeIndependent (d, s.sel)) { h.status = "Not made independent", h.statusError = true, h.statusT = 0; return false; }
	kit::Rewire (d, kit::Installed ()); // [r19] (a twin made its own shape: the parts' aerodynamics follow it)
	ReplaceDef (h.doc.def, std::move (d));
	Edited ();
	h.status = s.sel + " is independent: an edit to it reaches only it", h.statusError = false, h.statusT = 0;
	printf ("Creator: build: %s made independent\n", s.sel.c_str ());
	return true;
}

bool PlacementFields ()
{
	State &s = S();
	Hangar &h = H();
	const vdef::Part *p = h.doc.def.FindPart (s.sel);
	if (!p) return false;
	bool twin = !p->mirrorOf.empty ();
	vdef::Placement pl = vdef::PlacementOf (h.doc.def, *p);
	const vdef::Part &src = vdef::DataOf (h.doc.def, *p);
	double pos[3] = { pl.pos[0], pl.pos[1], pl.pos[2] }, rot[3] = { src.rot[0], src.rot[1], src.rot[2] };
	// (while a field is dragged or typed in, its own value: the definition changes when it is let go)
	static double held[6];
	static ImGuiID heldId = 0;
	auto field = [&](const char *id, double *v, int k, float speed, const char *fmt) {
		ImGui::PushID (id);
		ImGuiID gid = ImGui::GetID ("##v");
		if (heldId == gid) *v = held[k];
		ImGui::DragScalar ("##v", ImGuiDataType_Double, v, speed, nullptr, nullptr, fmt);
		bool active = ImGui::IsItemActive (), done = ImGui::IsItemDeactivatedAfterEdit ();
		uianchor::SetItem ((std::string ("build.place.") + id).c_str ());
		ImGui::PopID ();
		if (active) heldId = gid, held[k] = *v;
		else if (heldId == gid) heldId = 0;
		return done;
	};
	ui::SectionHeader ("Place");
	float w = (ImGui::GetContentRegionAvail ().x - 2 * ImGui::GetStyle ().ItemSpacing.x) / 3;
	FieldLabel ("Position [m]: x, y, z");
	int edited = -1;
	static const char *PID[3] = { "x", "y", "z" }, *RID[3] = { "rx", "ry", "rz" };
	for (int i = 0; i < 3; i++) {
		if (i) ImGui::SameLine ();
		ImGui::SetNextItemWidth (w);
		if (field (PID[i], &pos[i], i, 0.01f, "%.3f")) edited = i;
	}
	FieldLabel (twin ? "Rotation [deg] (its mirror source's; turn it with the gizmo)" : "Rotation [deg]: about x, then y, then z");
	ImGui::BeginDisabled (twin);
	for (int i = 0; i < 3; i++) {
		if (i) ImGui::SameLine ();
		ImGui::SetNextItemWidth (w);
		if (field (RID[i], &rot[i], 3 + i, 0.5f, "%.1f")) edited = 3 + i;
	}
	ImGui::EndDisabled ();
	if (edited < 0) return false;
	if (h.doc.readOnly) return false;
	vdef::VesselDef d = h.doc.def;
	std::string err;
	bool ok;
	if (edited < 3) {
		Vec3 t{ pos[0] - pl.pos[0], pos[1] - pl.pos[1], pos[2] - pl.pos[2] };
		ok = MovePart (d, s.sel, vdef::Mat3{ 1, 0, 0, 0, 1, 0, 0, 0, 1 }, Vec3{ 0, 0, 0 }, t, &err);
	} else {
		vdef::Mat3 R1 = vdef::RotationDeg (Vec3{ rot[0], rot[1], rot[2] }), R0 = vdef::RotationDeg (src.rot), R{};
		for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) R[i * 3 + j] += R1[i * 3 + k] * R0[j * 3 + k]; // (R1 R0^T)
		ok = MovePart (d, s.sel, R, pl.pos, Vec3{ 0, 0, 0 }, &err);
	}
	if (!ok) { h.status = "Not moved: " + err, h.statusError = true, h.statusT = 0; return false; }
	ReplaceDef (h.doc.def, std::move (d));
	Edited ();
	return true;
}

} // namespace build

} // namespace creator
