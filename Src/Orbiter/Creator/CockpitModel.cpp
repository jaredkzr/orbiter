// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [cockpit] The Cockpit workbench's model (CockpitModel.h).

#include "CockpitModel.h"
#include "VesselDefExpr.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace creator {
namespace cockpit {

using vdef::VesselDef;

namespace {
	json &Bag (VesselDef &def) { return def.cockpit.extra; }
	std::string Str (const json &j, const char *k) { auto it = j.find (k); return it != j.end () && it->is_string () ? it->get<std::string> () : std::string (); }

	// a widget's place and size as the reader takes them (its type's defaults)
	void Box (const json &w, double &x, double &y, double &ww, double &hh)
	{
		vdef::cockpit::Widget r;
		std::string type = Str (w, "type");
		vdef::cockpit::DefaultSize (type, ww, hh);
		x = y = 0;
		if (w.contains ("at") && w["at"].is_array () && w["at"].size () == 2) { x = w["at"][0].get<double> (); y = w["at"][1].get<double> (); }
		if (w.contains ("size")) {
			const json &s = w["size"];
			if (s.is_number ()) { if (type == "label") hh = s.get<double> (); else ww = hh = s.get<double> (); }
			else if (s.is_array () && s.size () == 2) { ww = s[0].get<double> (); hh = s[1].get<double> (); }
		}
		if (type == "label" && ww <= 0) {
			std::string t = Str (w, "text").empty () ? Str (w, "label") : Str (w, "text");
			ww = std::max (1.0, 0.62 * hh * (double)t.size ());
		}
		if (type == "switch" && w.value ("positions", 2) == 3 && !w.contains ("size")) ww = 84;
		if (type == "warnings" && (ww <= 0 || hh <= 0)) {
			int cols = w.value ("columns", 4);
			if (cols <= 0) cols = 4;
			int n = w.contains ("cells") && w["cells"].is_array () ? (int)w["cells"].size () : 0;
			ww = cols * 100.0 + 8;
			hh = std::max (1, (n + cols - 1) / cols) * 40.0 + 8;
		}
	}
	void SetBox (json &w, double x, double y, double ww, double hh)
	{
		std::string type = Str (w, "type");
		w["at"] = json::array ({ std::round (x), std::round (y) });
		if (type == "label") return; // (its size is its text's height)
		bool square = type == "dial" || type == "attitude" || type == "knob" || type == "mfd";
		if (square) w["size"] = std::round (std::max (ww, hh));
		else w["size"] = json::array ({ std::round (ww), std::round (hh) });
	}
	double Rn (double x) { return std::round (x * 1e4) / 1e4; }
}

json &PanelsJson (VesselDef &def)
{
	json &b = Bag (def);
	if (!b.contains ("panels") || !b["panels"].is_array ()) b["panels"] = json::array ();
	return b["panels"];
}

json *PanelJson (VesselDef &def, int panel)
{
	json &b = Bag (def);
	if (!b.contains ("panels") || !b["panels"].is_array () || panel < 0 || panel >= (int)b["panels"].size ()) return nullptr;
	return &b["panels"][panel];
}

json *WidgetJson (VesselDef &def, int panel, const std::string &id)
{
	json *p = PanelJson (def, panel);
	if (!p || !p->contains ("widgets") || !(*p)["widgets"].is_array ()) return nullptr;
	for (json &w : (*p)["widgets"]) if (Str (w, "id") == id) return &w;
	return nullptr;
}

int AddPanel (VesselDef &def, const std::string &title)
{
	json &ps = PanelsJson (def);
	std::set<std::string> ids;
	for (const json &p : ps) ids.insert (Str (p, "id"));
	std::string id = ps.empty () ? "main" : "panel";
	for (int n = 2; ids.count (id); n++) id = "panel" + std::to_string (n);
	json p = { { "id", id }, { "title", title }, { "size", json::array ({ 1600, 640 }) }, { "mmPerUnit", 0.5 } };
	vdef::cockpit::Cockpit ck;
	vdef::cockpit::Read (def, ck);
	if (!ck.views.empty ()) p["below"] = ck.views[0].id;
	if (def.FindSwitch ("panel_lights")) p["backlight"] = "switch:panel_lights";
	p["widgets"] = json::array ();
	ps.push_back (p);
	return (int)ps.size () - 1;
}

void RemovePanel (VesselDef &def, int panel)
{
	json &ps = PanelsJson (def);
	if (panel < 0 || panel >= (int)ps.size ()) return;
	ps.erase (ps.begin () + panel);
	if (ps.empty ()) Bag (def).erase ("panels");
}

std::string AddWidget (VesselDef &def, int panel, const std::string &type, double x, double y)
{
	if (!vdef::cockpit::IsType (type)) return "";
	json *p = PanelJson (def, panel);
	if (!p) return "";
	if (!p->contains ("widgets") || !(*p)["widgets"].is_array ()) (*p)["widgets"] = json::array ();
	json &ws = (*p)["widgets"];
	std::set<std::string> ids;
	for (const json &w : ws) ids.insert (Str (w, "id"));
	std::string id = type;
	for (int n = 2; ids.count (id); n++) id = type + std::to_string (n);
	json w = { { "id", id }, { "type", type } };
	std::string up = type;
	std::transform (up.begin (), up.end (), up.begin (), ::toupper);
	if (type == "mfd") {
		std::set<std::string> used;
		for (const json &o : ws) if (Str (o, "type") == "mfd") used.insert (Str (o, "slot"));
		static const char *slots[] = { "left", "right", "user1", "user2", "user3", "user4", "user5", "user6", "user7", "user8", "user9", "user10" };
		for (const char *s : slots) if (!used.count (s)) { w["slot"] = s; break; }
	} else if (type == "dial" || type == "tape" || type == "bar" || type == "number") {
		w["label"] = up;
		w["value"] = "";
	} else if (type == "lamp") {
		w["label"] = up; w["colour"] = "amber"; w["when"] = "";
	} else if (type == "warnings") {
		w["columns"] = 4;
		json cells = json::array ();
		for (int i = 1; i <= 4; i++) cells.push_back ({ { "label", "CELL " + std::to_string (i) }, { "when", "" } });
		w["cells"] = cells;
	} else if (type == "label") {
		w["text"] = "LABEL"; w["size"] = 16;
	} else if (type == "frame") {
		w["label"] = "GROUP"; w["size"] = json::array ({ 300, 200 });
	} else if (type != "attitude") {
		w["label"] = type == "guarded" ? std::string ("GUARD") : up;
		if (type == "button") w["style"] = "grey";
	}
	// (empty bindings are dropped: an unbound widget simply has none)
	for (const char *k : { "value", "when" }) if (w.contains (k) && w[k] == "") w.erase (k);
	double ww, hh, dx, dy;
	Box (w, dx, dy, ww, hh);
	double pw = p->contains ("size") && (*p)["size"].is_array () ? (*p)["size"][0].get<double> () : 1600;
	double ph = p->contains ("size") && (*p)["size"].is_array () ? (*p)["size"][1].get<double> () : 640;
	x = std::clamp (x, 0.0, std::max (0.0, pw - ww));
	y = std::clamp (y, 0.0, std::max (0.0, ph - hh));
	w["at"] = json::array ({ std::round (x), std::round (y) });
	ws.push_back (w);
	return id;
}

void Place (VesselDef &def, int panel, const std::string &id, double x, double y, double w, double h)
{
	json *p = PanelJson (def, panel);
	json *wj = WidgetJson (def, panel, id);
	if (!p || !wj) return;
	double pw = (*p)["size"][0].get<double> (), ph = (*p)["size"][1].get<double> ();
	w = std::max (10.0, w); h = std::max (10.0, h);
	if (Str (*wj, "type") == "label") { (*wj)["size"] = std::round (std::max (8.0, h)); double a, b, c, d; Box (*wj, a, b, c, d); w = c; h = d; }
	x = std::clamp (x, 0.0, std::max (0.0, pw - w));
	y = std::clamp (y, 0.0, std::max (0.0, ph - h));
	SetBox (*wj, x, y, w, h);
}

void RemoveWidgets (VesselDef &def, int panel, const std::vector<std::string> &ids)
{
	json *p = PanelJson (def, panel);
	if (!p || !p->contains ("widgets")) return;
	json &ws = (*p)["widgets"];
	json keep = json::array ();
	for (const json &w : ws) if (std::find (ids.begin (), ids.end (), Str (w, "id")) == ids.end ()) keep.push_back (w);
	ws = keep;
}

std::vector<std::string> Duplicate (VesselDef &def, int panel, const std::vector<std::string> &ids)
{
	std::vector<std::string> made;
	json *p = PanelJson (def, panel);
	if (!p) return made;
	for (const std::string &id : ids) {
		json *wj = WidgetJson (def, panel, id);
		if (!wj) continue;
		json c = *wj;
		double x, y, w, h;
		Box (c, x, y, w, h);
		std::string nid = AddWidget (def, panel, Str (c, "type"), x + 20, y + 20);
		if (nid.empty ()) continue;
		json *nw = WidgetJson (def, panel, nid);
		json at = (*nw)["at"];
		std::string slot = nw->contains ("slot") ? (*nw)["slot"].get<std::string> () : "";
		*nw = c;
		(*nw)["id"] = nid;
		(*nw)["at"] = at;
		if (!slot.empty ()) (*nw)["slot"] = slot;
		made.push_back (nid);
	}
	return made;
}

void Align (VesselDef &def, int panel, const std::vector<std::string> &ids, const std::string &how)
{
	if (ids.size () < 2) return;
	json *first = WidgetJson (def, panel, ids[0]);
	if (!first) return;
	double fx, fy, fw, fh;
	Box (*first, fx, fy, fw, fh);
	for (size_t i = 1; i < ids.size (); i++) {
		json *wj = WidgetJson (def, panel, ids[i]);
		if (!wj) continue;
		double x, y, w, h;
		Box (*wj, x, y, w, h);
		if (how == "left") x = fx;
		else if (how == "right") x = fx + fw - w;
		else if (how == "top") y = fy;
		else if (how == "bottom") y = fy + fh - h;
		else if (how == "hcentre") x = fx + fw / 2 - w / 2;
		else if (how == "vcentre") y = fy + fh / 2 - h / 2;
		Place (def, panel, ids[i], x, y, w, h);
	}
}

void Space (VesselDef &def, int panel, const std::vector<std::string> &ids, bool horizontal)
{
	if (ids.size () < 3) return;
	struct B { std::string id; double x, y, w, h; };
	std::vector<B> bs;
	for (const std::string &id : ids) {
		json *wj = WidgetJson (def, panel, id);
		if (!wj) continue;
		B b{ id, 0, 0, 0, 0 };
		Box (*wj, b.x, b.y, b.w, b.h);
		bs.push_back (b);
	}
	if (bs.size () < 3) return;
	std::sort (bs.begin (), bs.end (), [&](const B &a, const B &b) { return horizontal ? a.x < b.x : a.y < b.y; });
	double lo = horizontal ? bs.front ().x : bs.front ().y;
	double hi = horizontal ? bs.back ().x + bs.back ().w : bs.back ().y + bs.back ().h;
	double total = 0;
	for (const B &b : bs) total += horizontal ? b.w : b.h;
	double gap = (hi - lo - total) / (bs.size () - 1);
	double at = lo;
	for (B &b : bs) {
		if (horizontal) b.x = at; else b.y = at;
		at += (horizontal ? b.w : b.h) + gap;
		Place (def, panel, b.id, b.x, b.y, b.w, b.h);
	}
}

double Snap (double x, double grid) { return grid > 0 ? std::round (x / grid) * grid : x; }

void Own (VesselDef &def, int panel)
{
	json *p = PanelJson (def, panel);
	if (p && p->contains ("from")) p->erase ("from");
}

// ---- bindings ------------------------------------------------------------------

std::vector<Choice> GaugeChoices (const VesselDef &def)
{
	std::vector<Choice> c;
	for (const auto &t : def.tanks) c.push_back ({ "tank:" + t.id + " * 100", "Propellant in " + t.id, "%", 0, 100, "Propellant" });
	auto grp = [&](const char *g, const char *words) {
		bool has = std::string (g) == "main" ? !def.groups.main.empty () : std::string (g) == "hover" ? !def.groups.hover.empty () : !def.groups.retro.empty ();
		if (has) c.push_back ({ std::string ("group:") + g + " * 100", words, "%", 0, 100, "Engines" });
	};
	grp ("main", "Main engines' throttle");
	grp ("hover", "Hover engines' throttle");
	grp ("retro", "Retro engines' throttle");
	c.push_back ({ "dv", "Delta-v left", "m/s", 0, 10000, "Engines" });
	c.push_back ({ "alt / 1000", "Altitude", "km", 0, 400, "Flight" });
	c.push_back ({ "vspeed", "Vertical speed", "m/s", -500, 500, "Flight" });
	c.push_back ({ "airspeed", "Airspeed", "m/s", 0, 8000, "Flight" });
	c.push_back ({ "groundspeed", "Ground speed", "m/s", 0, 8000, "Flight" });
	c.push_back ({ "mach", "Mach number", "", 0, 25, "Flight" });
	c.push_back ({ "dynp / 1000", "Dynamic pressure", "kPa", 0, 50, "Flight" });
	c.push_back ({ "load", "Load factor", "g", -2, 10, "Flight" });
	c.push_back ({ "loadz", "Axial load", "g", -2, 10, "Flight" });
	c.push_back ({ "aoa", "Angle of attack", "deg", -30, 30, "Flight" });
	c.push_back ({ "pitch", "Pitch", "deg", -90, 90, "Flight" });
	c.push_back ({ "bank", "Bank", "deg", -180, 180, "Flight" });
	c.push_back ({ "heading", "Heading", "deg", 0, 360, "Flight" });
	c.push_back ({ "met", "Time since lift-off", "s", 0, 99999, "Flight" });
	c.push_back ({ "apoapsis / 1000", "Apoapsis", "km", 0, 1000, "Orbit" });
	c.push_back ({ "periapsis / 1000", "Periapsis", "km", 0, 1000, "Orbit" });
	for (const auto &a : def.animations) c.push_back ({ "anim:" + a.id + " * 100", a.id + " position", "%", 0, 100, "Moving parts" });
	for (const auto &s : def.switches) c.push_back ({ "switch:" + s.id, (s.label.empty () ? s.id : s.label) + " switch", "", 0, (double)std::max (1, s.positions - 1), "Switches" });
	for (const auto &st : def.states) c.push_back ({ "state:" + st.id, (st.label.empty () ? st.id : st.label), "", 0, 1, "Ship state" });
	if (def.extra.contains ("sequence")) c.push_back ({ "stage:step", "Staging step", "", 0, 10, "Engines" });
	return c;
}

std::vector<Choice> LampChoices (const VesselDef &def)
{
	std::vector<Choice> c;
	for (const auto &t : def.tanks) {
		c.push_back ({ "tank:" + t.id + " < 0.1", t.id + " below 10 %", "", 0, 1, "Propellant" });
		c.push_back ({ "tank:" + t.id + " < 0.25", t.id + " below 25 %", "", 0, 1, "Propellant" });
	}
	c.push_back ({ "landed", "Landed", "", 0, 1, "Flight" });
	c.push_back ({ "!landed", "Not landed", "", 0, 1, "Flight" }); // [guided]
	c.push_back ({ "contact", "Touching the ground", "", 0, 1, "Flight" });
	c.push_back ({ "!contact", "In the air (not touching the ground)", "", 0, 1, "Flight" }); // [guided]
	c.push_back ({ "vspeed < -10", "Sinking faster than 10 m/s", "", 0, 1, "Flight" });
	c.push_back ({ "load > 4", "Load above 4 g", "", 0, 1, "Flight" });
	c.push_back ({ "dynp > 30000", "Dynamic pressure above 30 kPa", "", 0, 1, "Flight" });
	c.push_back ({ "group:main > 0", "Main engines burning", "", 0, 1, "Engines" });
	for (const auto &a : def.animations) {
		c.push_back ({ "anim:" + a.id + " >= 1", a.id + " fully out", "", 0, 1, "Moving parts" });
		c.push_back ({ "anim:" + a.id + " > 0 && anim:" + a.id + " < 1", a.id + " moving", "", 0, 1, "Moving parts" });
	}
	for (const auto &s : def.switches) c.push_back ({ "switch:" + s.id, (s.label.empty () ? s.id : s.label) + " on", "", 0, 1, "Switches" });
	static const char *nav[][2] = { { "killrot", "Kill rotation" }, { "prograde", "Prograde" }, { "retrograde", "Retrograde" },
		{ "normal", "Orbit normal" }, { "antinormal", "Orbit anti-normal" }, { "hlevel", "Level with the horizon" }, { "holdalt", "Hold altitude" } };
	for (auto &n : nav) c.push_back ({ std::string ("nav:") + n[0], std::string (n[1]) + " on", "", 0, 1, "Navigation" });
	return c;
}

std::vector<Doing> ControlChoices (const VesselDef &def)
{
	std::vector<Doing> c;
	for (const auto &a : def.actions) c.push_back ({ a.id, "", a.label.empty () ? a.id : a.label, {}, {} });
	for (const auto &s : def.switches) {
		Doing d{ "", "switch:" + s.id, "Set " + (s.label.empty () ? s.id : s.label), {}, {} };
		c.push_back (d);
	}
	for (const auto &st : def.states) c.push_back ({ "", "state:" + st.id, "Set " + (st.label.empty () ? st.id : st.label), {}, {} });
	for (const auto &a : def.animations) c.push_back ({ "", "anim:" + a.id, "Move " + a.id, {}, {} });
	static const char *nav[][2] = { { "killrot", "Kill rotation" }, { "prograde", "Prograde" }, { "retrograde", "Retrograde" },
		{ "normal", "Orbit normal" }, { "antinormal", "Orbit anti-normal" }, { "hlevel", "Level with the horizon" }, { "holdalt", "Hold altitude" } };
	for (auto &n : nav) c.push_back ({ "", std::string ("nav:") + n[0], std::string ("Autopilot: ") + n[1], {}, {} });
	c.push_back ({ "", "rcsmode", "RCS mode", { 0, 1, 2 }, { "OFF", "ROT", "LIN" } });
	if (!def.groups.main.empty ()) c.push_back ({ "", "group:main", "Main engines' throttle", {}, {} });
	if (!def.groups.hover.empty ()) c.push_back ({ "", "group:hover", "Hover engines' throttle", {}, {} });
	return c;
}

namespace {
	std::string Trim (const std::string &s)
	{
		size_t a = s.find_first_not_of (" \t"), b = s.find_last_not_of (" \t");
		return a == std::string::npos ? std::string () : s.substr (a, b - a + 1);
	}
	// [guided] an expression the lists do not have, in words where its parts are known: not, and, or
	std::string Humanize (const VesselDef &def, const std::string &e0, int depth)
	{
		std::string e = Trim (e0);
		if (e.empty () || depth > 4) return e0;
		for (const Choice &c : LampChoices (def)) if (c.expr == e) return c.words;
		for (const Choice &c : GaugeChoices (def)) if (c.expr == e) return c.words;
		if (e.find ('(') != std::string::npos) return e;
		for (const char *op : { "||", "&&" }) {
			size_t at = e.find (op);
			if (at != std::string::npos)
				return Humanize (def, e.substr (0, at), depth + 1) + (op[0] == '|' ? " or " : " and ") + Humanize (def, e.substr (at + 2), depth + 1);
		}
		if (e[0] == '!') {
			std::string r = Humanize (def, e.substr (1), depth + 1);
			return r == Trim (e.substr (1)) ? e : "not " + r;
		}
		if (e.compare (0, 7, "switch:") == 0 && e.find (' ') == std::string::npos) {
			const vdef::Switch *sw = def.FindSwitch (e.substr (7));
			return (sw && !sw->label.empty () ? sw->label : e.substr (7)) + " on";
		}
		return e;
	}
}

std::string Words (const VesselDef &def, const std::string &expr)
{
	if (expr.empty ()) return "nothing yet";
	for (const Choice &c : GaugeChoices (def)) if (c.expr == expr) return c.words;
	for (const Choice &c : LampChoices (def)) if (c.expr == expr) return c.words;
	for (const Doing &d : ControlChoices (def)) {
		if (!d.action.empty () && d.action == expr) return d.words;
		if (!d.sets.empty () && d.sets == expr) return d.words;
	}
	return Humanize (def, expr, 0); // [guided]
}

std::vector<Binding> Bindings (const VesselDef &def)
{
	std::vector<Binding> r;
	vdef::cockpit::Cockpit ck;
	vdef::cockpit::Read (def, ck);
	for (size_t p = 0; p < ck.panels.size (); p++)
		for (const auto &w : ck.panels[p].widgets) {
			if (w.type == "label" || w.type == "frame") continue;
			Binding b;
			b.panel = (int)p; b.id = w.id; b.type = w.type; b.label = w.label;
			if (w.type == "mfd") b.what = "MFD " + w.slot;
			else if (w.type == "attitude") b.what = "the ship's attitude";
			else if (w.type == "lamp") { b.what = w.when; b.bound = !w.when.empty (); }
			else if (w.type == "warnings") {
				int n = 0;
				for (const auto &c : w.cells) if (!c.when.empty ()) n++;
				b.what = std::to_string (n) + " of " + std::to_string (w.cells.size ()) + " lamps tied";
				b.bound = n == (int)w.cells.size () && n > 0;
			}
			else if (w.IsControl ()) { b.what = !w.action.empty () ? "action: " + w.action : w.sets; b.bound = !w.action.empty () || !w.sets.empty (); }
			else { b.what = w.value; b.bound = !w.value.empty (); }
			r.push_back (b);
		}
	return r;
}

// ---- views -----------------------------------------------------------------

json &ViewsJson (VesselDef &def)
{
	json &b = Bag (def);
	if (b.contains ("views") && b["views"].is_array ()) return b["views"];
	json v = json::array ();
	if (def.cockpit.cameraPos || def.cockpit.cameraDir || !def.cockpit.cameraPart.empty ()) {
		json first = { { "id", "pilot" }, { "name", "Pilot" } };
		if (!def.cockpit.cameraPart.empty ()) first["part"] = def.cockpit.cameraPart;
		if (def.cockpit.cameraPos) first["pos"] = json::array ({ Rn ((*def.cockpit.cameraPos)[0]), Rn ((*def.cockpit.cameraPos)[1]), Rn ((*def.cockpit.cameraPos)[2]) });
		if (def.cockpit.cameraDir) first["dir"] = json::array ({ Rn ((*def.cockpit.cameraDir)[0]), Rn ((*def.cockpit.cameraDir)[1]), Rn ((*def.cockpit.cameraDir)[2]) });
		if (def.cockpit.cameraExtra.contains ("from")) first["from"] = def.cockpit.cameraExtra["from"];
		v.push_back (first);
		def.cockpit.cameraPos.reset ();
		def.cockpit.cameraDir.reset ();
		def.cockpit.cameraPart.clear ();
		def.cockpit.cameraExtra = json::object ();
	} else v.push_back ({ { "id", "pilot" }, { "name", "Pilot" }, { "pos", json::array ({ 0, 0, 0 }) }, { "dir", json::array ({ 0, 0, 1 }) } });
	b["views"] = v;
	return b["views"];
}

int AddView (VesselDef &def, const std::string &name)
{
	json &vs = ViewsJson (def);
	std::set<std::string> ids;
	for (const json &v : vs) ids.insert (Str (v, "id"));
	std::string id = "view";
	for (int n = 2; ids.count (id); n++) id = "view" + std::to_string (n);
	json v = { { "id", id }, { "name", name } };
	if (!vs.empty ()) {
		const json &f = vs[0];
		if (f.contains ("part")) v["part"] = f["part"];
		v["pos"] = f.value ("pos", json::array ({ 0, 0, 0 }));
		json d = f.value ("dir", json::array ({ 0, 0, 1 }));
		if (d.is_array () && d.size () == 3) d = json::array ({ -d[0].get<double> (), d[1].get<double> (), -d[2].get<double> () }); // (looking the other way)
		v["dir"] = d;
	}
	vs.push_back (v);
	return (int)vs.size () - 1;
}

void RemoveView (VesselDef &def, int view)
{
	json &vs = ViewsJson (def);
	if (view <= 0 || view >= (int)vs.size ()) return; // (the first stays: the cockpit camera)
	std::string id = Str (vs[view], "id");
	vs.erase (vs.begin () + view);
	json &ps = PanelsJson (def);
	for (json &p : ps)
		for (const char *k : { "below", "above" })
			if (Str (p, k) == id) p.erase (k);
	if (ps.empty ()) Bag (def).erase ("panels");
}

// ---- the kit's default panels -------------------------------------------------

json DefaultPanel (const json &layout, const std::string &id, double mountW, const std::string &fromPart)
{
	json p = layout.is_object () ? layout : json::object ();
	p["id"] = id;
	if (!p.contains ("size") || !p["size"].is_array () || p["size"].size () != 2) p["size"] = json::array ({ 1600, 640 });
	double w = p["size"][0].get<double> ();
	if (mountW > 0 && w > 0) p["mmPerUnit"] = Rn (mountW * 1000.0 / w);
	p["below"] = "pilot";
	if (!fromPart.empty ()) p["from"] = fromPart;
	return p;
}

} // namespace cockpit
} // namespace creator
