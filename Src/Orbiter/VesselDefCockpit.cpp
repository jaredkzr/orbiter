// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [panels] The cockpit's seat views and 2D instrument panels: reading and
// checking (VesselDefCockpit.h).

#include "VesselDefCockpit.h"
#include "VesselDefExpr.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace vdef {
namespace cockpit {

const char *const TYPES[] = {
	"mfd", "attitude",                                       // screens
	"dial", "tape", "bar", "number", "lamp", "warnings",     // gauges
	"switch", "guarded", "button", "knob", "lever",          // controls
	"label", "frame",                                        // plate
	nullptr
};

const char *const NAV_MODES[] = {"killrot", "hlevel", "prograde", "retrograde", "normal", "antinormal", "holdalt", nullptr};

static const char *const COLOURS[] = {"amber", "red", "green", "white", "blue", nullptr};

bool IsType (const std::string &type)
{
	for (int i = 0; TYPES[i]; i++) if (type == TYPES[i]) return true;
	return false;
}

std::vector<std::string> Styles (const std::string &type)
{
	if (type == "button") return {"grey", "red", "green", "amber", "blue"};
	if (type == "plate") return {"grey", "dark"};
	return {};
}

void DefaultSize (const std::string &type, double &w, double &h)
{
	static const struct { const char *t; double w, h; } sz[] = {
		{"mfd", 300, 300}, {"attitude", 240, 240}, {"dial", 110, 110}, {"tape", 70, 220},
		{"bar", 40, 150}, {"number", 130, 46}, {"lamp", 96, 36}, {"warnings", 0, 0},
		{"switch", 50, 110}, {"guarded", 56, 120}, {"button", 64, 64}, {"knob", 110, 110},
		{"lever", 60, 190}, {"label", 0, 16}, {"frame", 0, 0}
	};
	w = h = 0;
	for (const auto &s : sz) if (type == s.t) { w = s.w; h = s.h; }
}

int MfdSlot (const std::string &slot)
{
	if (slot == "left") return 0;
	if (slot == "right") return 1;
	if (slot.compare(0, 4, "user") == 0 && slot.size() > 4) {
		int n = 0;
		for (size_t i = 4; i < slot.size(); i++) {
			if (slot[i] < '0' || slot[i] > '9') return -1;
			n = n * 10 + (slot[i] - '0');
		}
		return n >= 1 && n <= 10 ? n + 1 : -1;
	}
	return -1;
}

int NavMode (const std::string &name)
{
	for (int i = 0; NAV_MODES[i]; i++) if (name == NAV_MODES[i]) return i + 1;
	return 0;
}

bool Settable (const std::string &channel)
{
	if (channel == "rcsmode") return true;
	size_t c = channel.find(':');
	if (c == std::string::npos) return false;
	std::string k = channel.substr(0, c);
	return k == "anim" || k == "switch" || k == "state" || k == "thruster" || k == "group" || k == "tank" || k == "nav";
}

bool Widget::IsControl () const
{
	return type == "switch" || type == "guarded" || type == "button" || type == "knob" || type == "lever";
}

bool Widget::IsGauge () const
{
	return type == "dial" || type == "tape" || type == "bar" || type == "number" || type == "lamp" || type == "warnings";
}

const Widget *Panel::Find (const std::string &id) const
{
	for (const auto &w : widgets) if (w.id == id) return &w;
	return nullptr;
}

const View *Cockpit::FindView (const std::string &id) const
{
	for (const auto &v : views) if (v.id == id) return &v;
	return nullptr;
}

// -----------------------------------------------------------------------
// Reading

namespace {

void Add (std::vector<Finding> *f, Finding::Level l, const std::string &p, const std::string &m)
{
	if (f) f->push_back({l, p, m});
}

// Typed reads of an object's keys: a key of the wrong type is an error and
// leaves the value as it was; known keys are noted for the unknown-key note
struct Obj {
	const json &j;
	std::string path;
	std::vector<Finding> *f;
	std::set<std::string> known;

	const json *Get (const char *k) { known.insert(k); auto it = j.find(k); return it == j.end() ? nullptr : &*it; }
	void Err (const char *k, const std::string &m) { Add(f, Finding::ERROR, path + "/" + k, m); }

	bool Str (const char *k, std::string &out) {
		const json *v = Get(k);
		if (!v) return false;
		if (!v->is_string()) { Err(k, "must be a string"); return false; }
		out = v->get<std::string>();
		return true;
	}
	bool Num (const char *k, double &out) {
		const json *v = Get(k);
		if (!v) return false;
		if (!v->is_number()) { Err(k, "must be a number"); return false; }
		out = v->get<double>();
		return true;
	}
	bool Num (const char *k, std::optional<double> &out) {
		double x;
		if (!Num(k, x)) return false;
		out = x;
		return true;
	}
	bool Int (const char *k, int &out) {
		const json *v = Get(k);
		if (!v) return false;
		if (!v->is_number_integer()) { Err(k, "must be a whole number"); return false; }
		out = v->get<int>();
		return true;
	}
	bool Bool (const char *k, bool &out) {
		const json *v = Get(k);
		if (!v) return false;
		if (!v->is_boolean()) { Err(k, "must be true or false"); return false; }
		out = v->get<bool>();
		return true;
	}
	// [a, b] (two numbers)
	bool Pair (const char *k, double &a, double &b) {
		const json *v = Get(k);
		if (!v) return false;
		if (!v->is_array() || v->size() != 2 || !(*v)[0].is_number() || !(*v)[1].is_number()) { Err(k, "must be [a, b] (two numbers)"); return false; }
		a = (*v)[0].get<double>(); b = (*v)[1].get<double>();
		return true;
	}
	bool Vec (const char *k, Vec3 &out) {
		const json *v = Get(k);
		if (!v) return false;
		if (!v->is_array() || v->size() != 3 || !(*v)[0].is_number() || !(*v)[1].is_number() || !(*v)[2].is_number()) { Err(k, "must be [x, y, z]"); return false; }
		out = {(*v)[0].get<double>(), (*v)[1].get<double>(), (*v)[2].get<double>()};
		return true;
	}
	bool Nums (const char *k, std::vector<double> &out) {
		const json *v = Get(k);
		if (!v) return false;
		if (!v->is_array()) { Err(k, "must be a list of numbers"); return false; }
		out.clear();
		for (const auto &x : *v) { if (!x.is_number()) { Err(k, "must be a list of numbers"); out.clear(); return false; } out.push_back(x.get<double>()); }
		return true;
	}
	bool Strs (const char *k, std::vector<std::string> &out) {
		const json *v = Get(k);
		if (!v) return false;
		if (!v->is_array()) { Err(k, "must be a list of strings"); return false; }
		out.clear();
		for (const auto &x : *v) { if (!x.is_string()) { Err(k, "must be a list of strings"); out.clear(); return false; } out.push_back(x.get<std::string>()); }
		return true;
	}
	json Rest () const {
		json r = json::object();
		for (auto it = j.begin(); it != j.end(); ++it) if (!known.count(it.key())) r[it.key()] = it.value();
		return r;
	}
};

void ReadWidget (const json &j, const std::string &path, Widget &w, std::vector<Finding> *f)
{
	Obj o{j, path, f, {}};
	o.Str("id", w.id);
	o.Str("type", w.type);
	o.Pair("at", w.x, w.y);
	DefaultSize(w.type, w.w, w.h);
	const bool sized = j.contains("size");
	if (const json *s = o.Get("size")) {
		if (s->is_number()) {
			double x = s->get<double>();
			if (w.type == "label") w.h = x;
			else w.w = w.h = x;
		} else o.Pair("size", w.w, w.h);
	}
	o.Str("label", w.label);
	o.Str("text", w.text);
	o.Str("style", w.style);
	o.Str("value", w.value);
	if (o.Pair("range", w.lo, w.hi) && !(w.hi > w.lo)) o.Err("range", "must be [low, high] with high > low");
	o.Str("unit", w.unit);
	o.Num("amberBelow", w.amberBelow); o.Num("redBelow", w.redBelow);
	o.Num("amberAbove", w.amberAbove); o.Num("redAbove", w.redAbove);
	o.Int("ticks", w.ticks);
	o.Num("span", w.span);
	o.Int("decimals", w.decimals);
	o.Int("digits", w.digits);
	o.Str("when", w.when);
	o.Str("colour", w.colour);
	if (const json *c = o.Get("cells")) {
		if (!c->is_array()) o.Err("cells", "must be a list of {label, when, colour}");
		else for (size_t i = 0; i < c->size(); i++) {
			const json &x = (*c)[i];
			std::string cp = path + "/cells/#" + std::to_string(i);
			if (!x.is_object()) { Add(f, Finding::ERROR, cp, "must be {label, when, colour}"); continue; }
			Obj co{x, cp, f, {}};
			Cell cell;
			co.Str("label", cell.label); co.Str("when", cell.when); co.Str("colour", cell.colour);
			for (auto it = x.begin(); it != x.end(); ++it)
				if (!co.known.count(it.key())) Add(f, Finding::WARNING, cp + "/" + it.key(), "unknown key: kept, not used");
			w.cells.push_back(cell);
		}
	}
	o.Int("columns", w.columns);
	o.Str("slot", w.slot);
	o.Str("action", w.action);
	o.Str("sets", w.sets);
	o.Nums("values", w.values);
	o.Strs("labels", w.labels);
	o.Int("positions", w.positions);
	o.Str("shows", w.shows);
	o.Bool("invert", w.invert);
	o.Str("lit", w.lit);
	o.Str("enabledWhen", w.enabledWhen);
	o.Num("step", w.step);
	if (w.type == "switch" && w.positions == 3 && !sized) w.w = 84; // (room for the middle position's name)
	if (w.type == "warnings" && (w.w <= 0 || w.h <= 0)) { // (from its cells)
		int cols = w.columns > 0 ? w.columns : 4;
		int rows = ((int)w.cells.size() + cols - 1) / cols;
		w.w = cols * 100.0 + 8;
		w.h = std::max(1, rows) * 40.0 + 8;
	}
	if (w.type == "label" && w.w <= 0) { // (from its text: about 0.62 of the height per character)
		const std::string &t = w.text.empty() ? w.label : w.text;
		w.w = std::max(1.0, 0.62 * w.h * (double)t.size());
	}
	w.extra = o.Rest();
	for (auto it = w.extra.begin(); it != w.extra.end(); ++it)
		Add(f, Finding::WARNING, path + "/" + it.key(), "unknown key: kept, not used");
}

} // namespace

bool Read (const VesselDef &def, Cockpit &c, std::vector<Finding> *f)
{
	c = Cockpit();
	const json &x = def.cockpit.extra;
	if (auto it = x.find("views"); it != x.end()) {
		if (!it->is_array()) Add(f, Finding::ERROR, "cockpit/views", "must be a list of views");
		else for (size_t i = 0; i < it->size(); i++) {
			const json &vj = (*it)[i];
			View v;
			Obj o{vj, "cockpit/views/#" + std::to_string(i), f, {}};
			if (!vj.is_object()) { Add(f, Finding::ERROR, o.path, "must be an object"); continue; }
			o.Str("id", v.id);
			o.Get("from"); // (the editor's: the kit part that made it)
			if (!v.id.empty()) o.path = "cockpit/views/" + v.id;
			o.Str("name", v.name);
			o.Str("part", v.part);
			v.hasPos = o.Vec("pos", v.pos);
			v.hasDir = o.Vec("dir", v.dir);
			json rest = o.Rest();
			for (auto r = rest.begin(); r != rest.end(); ++r) Add(f, Finding::WARNING, o.path + "/" + r.key(), "unknown key: kept, not used");
			c.views.push_back(v);
		}
	}
	if (c.views.empty() && (def.cockpit.cameraPos || def.cockpit.cameraDir || !def.cockpit.cameraPart.empty())) {
		View v; // (format 1's single camera: the first view)
		v.id = "pilot";
		v.part = def.cockpit.cameraPart;
		if (def.cockpit.cameraPos) { v.pos = *def.cockpit.cameraPos; v.hasPos = true; }
		if (def.cockpit.cameraDir) { v.dir = *def.cockpit.cameraDir; v.hasDir = true; }
		c.views.push_back(v);
	}
	if (auto it = x.find("panels"); it != x.end()) {
		if (!it->is_array()) Add(f, Finding::ERROR, "cockpit/panels", "must be a list of panels");
		else for (size_t i = 0; i < it->size(); i++) {
			const json &pj = (*it)[i];
			Panel p;
			Obj o{pj, "cockpit/panels/#" + std::to_string(i), f, {}};
			if (!pj.is_object()) { Add(f, Finding::ERROR, o.path, "must be an object"); continue; }
			o.Str("id", p.id);
			o.Get("from"); // (the editor's: the kit part that made it)
			if (!p.id.empty()) o.path = "cockpit/panels/" + p.id;
			o.Str("title", p.title);
			o.Pair("size", p.w, p.h);
			o.Num("mmPerUnit", p.mmPerUnit);
			o.Str("below", p.below);
			o.Str("above", p.above);
			o.Str("backlight", p.backlight);
			o.Str("style", p.style);
			if (const json *wl = o.Get("widgets")) {
				if (!wl->is_array()) o.Err("widgets", "must be a list of widgets");
				else for (size_t k = 0; k < wl->size(); k++) {
					const json &wj = (*wl)[k];
					std::string wp = o.path + "/widgets/#" + std::to_string(k);
					if (!wj.is_object()) { Add(f, Finding::ERROR, wp, "must be an object"); continue; }
					if (wj.contains("id") && wj["id"].is_string()) wp = o.path + "/widgets/" + wj["id"].get<std::string>();
					Widget w;
					ReadWidget(wj, wp, w, f);
					p.widgets.push_back(w);
				}
			}
			json rest = o.Rest();
			for (auto r = rest.begin(); r != rest.end(); ++r) Add(f, Finding::WARNING, o.path + "/" + r.key(), "unknown key: kept, not used");
			c.panels.push_back(p);
		}
	}
	return !c.Empty();
}

// -----------------------------------------------------------------------
// Checking

void Validate (const VesselDef &def, std::vector<Finding> &findings)
{
	std::vector<Finding> *f = &findings;
	Cockpit c;
	Read(def, c, f);
	const json &x = def.cockpit.extra;
	for (auto it = x.begin(); it != x.end(); ++it)
		if (it.key() != "views" && it.key() != "panels") Add(f, Finding::WARNING, "cockpit/" + it.key(), "unknown key: kept, not used");
	if (x.contains("views") && (def.cockpit.cameraPos || def.cockpit.cameraDir || !def.cockpit.cameraPart.empty()))
		Add(f, Finding::WARNING, "cockpit/camera", "with views, the first view is the cockpit camera: camera is not used");

	std::set<std::string> ids;
	for (const auto &v : c.views) {
		std::string p = "cockpit/views/" + v.id;
		if (v.id.empty()) Add(f, Finding::ERROR, "cockpit/views", "a view needs an id");
		else if (!ids.insert(v.id).second) Add(f, Finding::ERROR, p, "a second view \"" + v.id + "\"");
		if (!v.part.empty() && !def.FindPart(v.part)) Add(f, Finding::ERROR, p + "/part", "no part \"" + v.part + "\"");
		if (v.hasDir && std::sqrt(v.dir[0]*v.dir[0] + v.dir[1]*v.dir[1] + v.dir[2]*v.dir[2]) < 1e-9) Add(f, Finding::ERROR, p + "/dir", "must not be zero");
	}

	auto expr = [&](const std::string &text, const std::string &path) {
		std::string why;
		if (!text.empty() && !CheckExpr(def, text, why)) Add(f, Finding::ERROR, path, why);
	};
	auto colour = [&](const std::string &col, const std::string &path) {
		if (col.empty()) return;
		for (int i = 0; COLOURS[i]; i++) if (col == COLOURS[i]) return;
		Add(f, Finding::ERROR, path, "unknown colour \"" + col + "\" (amber, red, green, white, blue)");
	};

	std::set<std::string> pids;
	for (const auto &p : c.panels) {
		std::string pp = "cockpit/panels/" + p.id;
		if (p.id.empty()) Add(f, Finding::ERROR, "cockpit/panels", "a panel needs an id");
		else if (!pids.insert(p.id).second) Add(f, Finding::ERROR, pp, "a second panel \"" + p.id + "\"");
		if (!(p.w > 0 && p.h > 0)) Add(f, Finding::ERROR, pp + "/size", "needs a size [w, h] > 0 (panel units)");
		else if (p.w > 8192 || p.h > 8192) Add(f, Finding::ERROR, pp + "/size", "at most 8192 panel units a side");
		if (!(p.mmPerUnit > 0)) Add(f, Finding::ERROR, pp + "/mmPerUnit", "must be > 0");
		if (!p.below.empty() && !p.above.empty()) Add(f, Finding::ERROR, pp, "below or above, not both");
		for (const std::string *vw : {&p.below, &p.above})
			if (!vw->empty() && !c.FindView(*vw))
				Add(f, Finding::ERROR, pp + (vw == &p.below ? "/below" : "/above"), "no view \"" + *vw + "\"" + (c.views.empty() ? " (the ship has no views: give cockpit.views, or a camera, which is the view \"pilot\")" : ""));
		const std::vector<std::string> plates = Styles("plate");
		if (std::find(plates.begin(), plates.end(), p.style) == plates.end())
			Add(f, Finding::ERROR, pp + "/style", "unknown plate style \"" + p.style + "\" (grey, dark)");
		expr(p.backlight, pp + "/backlight");

		std::set<std::string> wids;
		std::map<int, std::string> slots;
		for (const auto &w : p.widgets) {
			std::string wp = pp + "/widgets/" + w.id;
			if (w.id.empty()) { Add(f, Finding::ERROR, pp + "/widgets", "a widget needs an id"); continue; }
			if (!wids.insert(w.id).second) Add(f, Finding::ERROR, wp, "a second widget \"" + w.id + "\" on this panel");
			if (w.type.empty()) { Add(f, Finding::ERROR, wp, "needs a type"); continue; }
			if (!IsType(w.type)) {
				Add(f, Finding::ERROR, wp + "/type", "unknown widget type \"" + w.type + "\" (mfd, attitude, dial, tape, bar, number, lamp, warnings, switch, guarded, button, knob, lever, label, frame)");
				continue;
			}
			if (!(w.w > 0 && w.h > 0)) Add(f, Finding::ERROR, wp + "/size", "needs a size > 0");
			else if (p.w > 0 && p.h > 0 && (w.x < 0 || w.y < 0 || w.x + w.w > p.w + 1e-6 || w.y + w.h > p.h + 1e-6))
				Add(f, Finding::WARNING, wp + "/at", "reaches past the plate's edge");
			std::vector<std::string> st = Styles(w.type);
			if (!w.style.empty()) {
				if (st.empty()) Add(f, Finding::WARNING, wp + "/style", "a " + w.type + " has one look: style is not used");
				else if (std::find(st.begin(), st.end(), w.style) == st.end()) {
					std::string all;
					for (const auto &s : st) all += (all.empty() ? "" : ", ") + s;
					Add(f, Finding::ERROR, wp + "/style", "unknown style \"" + w.style + "\" (" + all + ")");
				}
			}
			colour(w.colour, wp + "/colour");
			const bool gaugeValue = w.type == "dial" || w.type == "tape" || w.type == "bar" || w.type == "number";
			if (gaugeValue) {
				if (w.value.empty()) Add(f, Finding::WARNING, wp + "/value", "shows nothing yet: give it a value (a channel expression)");
				expr(w.value, wp + "/value");
				if (w.ticks < 1 || w.ticks > 20) Add(f, Finding::ERROR, wp + "/ticks", "must be within 1..20");
				if (w.span < 0) Add(f, Finding::ERROR, wp + "/span", "must be > 0");
				if (w.decimals < 0 || w.decimals > 6) Add(f, Finding::ERROR, wp + "/decimals", "must be within 0..6");
				if (w.digits < 0 || w.digits > 12) Add(f, Finding::ERROR, wp + "/digits", "must be within 0..12");
			}
			if (w.type == "lamp") {
				if (w.when.empty()) Add(f, Finding::WARNING, wp + "/when", "lights for nothing yet: give it a when (a channel expression)");
				expr(w.when, wp + "/when");
			}
			if (w.type == "warnings") {
				if (w.cells.empty()) Add(f, Finding::WARNING, wp + "/cells", "a warning grid with no cells");
				for (size_t i = 0; i < w.cells.size(); i++) {
					std::string cp = wp + "/cells/#" + std::to_string(i);
					if (w.cells[i].when.empty()) Add(f, Finding::WARNING, cp + "/when", "lights for nothing yet");
					expr(w.cells[i].when, cp + "/when");
					colour(w.cells[i].colour, cp + "/colour");
				}
				if (w.columns < 0) Add(f, Finding::ERROR, wp + "/columns", "must be > 0");
			}
			if (w.type == "mfd") {
				int s = MfdSlot(w.slot);
				if (w.slot.empty()) Add(f, Finding::ERROR, wp + "/slot", "needs a slot (left, right, user1 .. user10)");
				else if (s < 0) Add(f, Finding::ERROR, wp + "/slot", "unknown MFD slot \"" + w.slot + "\" (left, right, user1 .. user10)");
				else if (slots.count(s)) Add(f, Finding::ERROR, wp + "/slot", "the slot is also " + slots[s] + "'s");
				else slots[s] = w.id;
			}
			if (w.IsControl()) {
				if (!w.action.empty() && !w.sets.empty()) Add(f, Finding::ERROR, wp, "action or sets, not both");
				if (w.action.empty() && w.sets.empty()) Add(f, Finding::WARNING, wp, "does nothing yet: give it an action or a channel it sets");
				if (!w.action.empty() && !def.FindAction(w.action)) Add(f, Finding::ERROR, wp + "/action", "no action \"" + w.action + "\"");
				if (!w.sets.empty()) {
					std::string why;
					if (!Settable(w.sets)) Add(f, Finding::ERROR, wp + "/sets", "\"" + w.sets + "\" cannot be set (anim:, switch:, state:, thruster:, group:, tank:, nav:<mode>, rcsmode)");
					else if (!CheckChannel(def, w.sets, why)) Add(f, Finding::ERROR, wp + "/sets", why);
				}
				expr(w.shows, wp + "/shows");
				expr(w.lit, wp + "/lit");
				expr(w.enabledWhen, wp + "/enabledWhen");
				if (w.type == "switch" && w.positions != 2 && w.positions != 3) Add(f, Finding::ERROR, wp + "/positions", "a switch has 2 or 3 positions");
				if (w.type == "guarded" && w.positions != 2) Add(f, Finding::ERROR, wp + "/positions", "a guarded switch has 2 positions");
				size_t n = w.type == "switch" || w.type == "guarded" ? (size_t)w.positions : 0;
				if (n && !w.values.empty() && w.values.size() != n) Add(f, Finding::ERROR, wp + "/values", "one value per position (" + std::to_string(n) + ")");
				if (n && !w.labels.empty() && w.labels.size() != n) Add(f, Finding::ERROR, wp + "/labels", "one label per position (" + std::to_string(n) + ")");
				if (w.type == "knob") {
					if (!w.values.empty() && !w.labels.empty() && w.labels.size() != w.values.size()) Add(f, Finding::ERROR, wp + "/labels", "one label per value");
					if (w.values.size() == 1) Add(f, Finding::ERROR, wp + "/values", "a knob needs two values or more");
					if (!w.action.empty()) Add(f, Finding::ERROR, wp + "/action", "a knob sets a channel (sets), it runs no action");
					if (w.step < 0) Add(f, Finding::ERROR, wp + "/step", "must be > 0");
					if (w.values.size() > 12) Add(f, Finding::ERROR, wp + "/values", "at most 12 positions");
				}
				if (w.type == "lever" && !w.action.empty()) Add(f, Finding::ERROR, wp + "/action", "a lever sets a channel (sets), it runs no action");
				if (w.type == "button" && w.values.size() > 1) Add(f, Finding::ERROR, wp + "/values", "a button sets one value");
				if (!w.action.empty() && w.type != "knob" && w.type != "lever" && Shows(def, w).empty() && w.type != "button")
					Add(f, Finding::WARNING, wp + "/shows", "its position follows nothing: give it shows (the action changes no channel it can follow)");
			}
			if ((w.type == "switch" || w.type == "guarded") && w.w > 0) {
				// the names must fit inside the widget (as GenericPanel lays a switch out; text
				// about 0.62 of its height a character): the panel shrinks them, this warns
				// when they would shrink to under 70 %
				auto need = [](const std::string &t, double h) { return 0.62 * h * (double)t.size(); };
				double ww = std::min(w.w, 50.0);
				double th = std::clamp(0.24 * ww, 9.0, 15.0), ph = std::clamp(0.2 * ww, 8.0, 12.0), r = 0.34 * ww;
				int n = w.type == "guarded" ? 2 : w.positions;
				auto warn = [&](const std::string &t, double h, double room, const char *what) {
					if (!t.empty() && need(t, h) * 0.7 > room)
						Add(f, Finding::WARNING, wp + "/size", std::string(what) + " \"" + t + "\" does not fit: the widget needs about "
							+ std::to_string((int)std::ceil(need(t, h) * 0.7 + (w.w - room))) + " units of width");
				};
				warn(w.label, th, w.w, "the label");
				for (size_t i = 0; i < w.labels.size(); i++) {
					if (n == 3 && i == 1) {
						double cx = std::min(0.5 * w.w, r * 1.45 + 2);
						warn(w.labels[i], ph, w.w - cx - r * 1.3, "the middle position's name");
					} else warn(w.labels[i], ph, w.w, "the position name");
				}
			}
			if (w.type == "frame" && (w.w <= 0 || w.h <= 0)) Add(f, Finding::ERROR, wp + "/size", "a frame needs a size [w, h]");
			if (w.type == "label" && w.text.empty() && w.label.empty()) Add(f, Finding::WARNING, wp, "a label with no text");
		}
	}
}

void Place (const VesselDef &def, const View &v, Vec3 &pos, Vec3 &dir)
{
	pos = v.pos; dir = v.dir;
	if (v.part.empty()) return;
	const Part *p = def.FindPart(v.part);
	if (!p) return;
	Placement pl = PlacementOf(def, *p);
	pos = pl.Apply(v.pos);
	dir = pl.ApplyDir(v.dir);
}

std::string Shows (const VesselDef &def, const Widget &w)
{
	if (!w.shows.empty()) return w.shows;
	if (!w.sets.empty()) return w.sets;
	if (w.action.empty()) return "";
	const Action *a = def.FindAction(w.action);
	if (!a) return "";
	for (const auto &e : a->effects) {
		if (e.op != "toggle" && e.op != "set" && e.op != "play") continue;
		if (e.target.empty()) continue;
		if (e.target.find(':') == std::string::npos) return "anim:" + e.target;
		return e.target;
	}
	return "";
}

} // namespace cockpit
} // namespace vdef
