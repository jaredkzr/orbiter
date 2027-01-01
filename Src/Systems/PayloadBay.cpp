// A ship's payload bay: payload files, placing, sums.
#include "PayloadBay.h"
#include "Cabin.h"
#include "Stores.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using json = nlohmann::json;

namespace osys {
namespace {

struct Bad { std::string msg; };

double Num (const json &j, const char *key, double def, double min, double max, bool required = false)
{
	auto it = j.find (key);
	if (it == j.end ()) { if (required) throw Bad{std::string (key) + ": missing"}; return def; }
	const double v = it->is_number () ? it->get<double> () : NAN;
	if (!(v >= min && v <= max)) throw Bad{std::string (key) + ": must be a number from " + json (min).dump () + " to " + json (max).dump ()};
	return v;
}

int Whole (const json &j, const char *key, int def, int min, int max, bool required = false)
{
	const double v = Num (j, key, def, min, max, required);
	if (v != std::floor (v)) throw Bad{std::string (key) + ": must be a whole number"};
	return (int)v;
}

std::string Str (const json &j, const char *key, bool required)
{
	auto it = j.find (key);
	if (it == j.end ()) { if (required) throw Bad{std::string (key) + ": missing"}; return {}; }
	if (!it->is_string ()) throw Bad{std::string (key) + ": must be text"};
	return it->get<std::string> ();
}

bool Flag (const json &j, const char *key)
{
	auto it = j.find (key);
	if (it == j.end ()) return false;
	if (!it->is_boolean ()) throw Bad{std::string (key) + ": must be true or false"};
	return it->get<bool> ();
}

// ["rect", style, u0, q0, u1, q1, radius (optional)] or ["circle", style, u, q, r]
std::vector<PayloadShape> Drawing (const json &j, const char *key)
{
	std::vector<PayloadShape> out;
	auto it = j.find (key);
	if (it == j.end () || !it->is_array () || it->empty ()) throw Bad{std::string (key) + ": a drawing is needed"};
	for (size_t n = 0; n < it->size (); n++) {
		const json &s = (*it)[n];
		auto bad = [&](const char *what) { return Bad{std::string (key) + "[" + std::to_string (n) + "]: " + what}; };
		if (!s.is_array () || s.size () < 5 || !s[0].is_string () || !s[1].is_string ()) throw bad ("must be [shape, style, numbers...]");
		PayloadShape p;
		const std::string kind = s[0], style = s[1];
		if (kind == "rect") p.kind = PayloadShape::Kind::Rect; else if (kind == "circle") p.kind = PayloadShape::Kind::Circle; else throw bad ("unknown shape");
		if (style == "body") p.style = PayloadShape::Style::Body; else if (style == "fill") p.style = PayloadShape::Style::Fill;
		else if (style == "line") p.style = PayloadShape::Style::Line; else throw bad ("unknown style");
		double v[5] = {0, 0, 0, 0, 0};
		const size_t have = s.size () - 2;
		const bool rect = p.kind == PayloadShape::Kind::Rect;
		if (rect ? have != 4 && have != 5 : have != 3) throw bad ("wrong count of numbers");
		for (size_t k = 0; k < have; k++) { if (!s[k + 2].is_number ()) throw bad ("must be numbers"); v[k] = s[k + 2].get<double> (); }
		p.u0 = v[0]; p.q0 = v[1];
		if (rect) { p.u1 = v[2]; p.q1 = v[3]; p.r = v[4]; } else p.r = v[2];
		out.push_back (p);
	}
	return out;
}

// text that fits the panel; one, or (many) also a list
std::vector<std::string> Words (const json &j, const char *key, size_t most)
{
	std::vector<std::string> out;
	auto it = j.find (key);
	if (it == j.end ()) return out;
	for (const json &s : it->is_array () ? *it : json::array ({*it})) {
		if (!s.is_string ()) throw Bad{std::string (key) + ": must be text"};
		out.push_back (s.get<std::string> ());
		if (out.back ().empty () || out.back ().size () > most) throw Bad{std::string (key) + ": 1 to " + std::to_string (most) + " letters"};
	}
	return out;
}

void Panel (const json &j, PayloadType &p)
{
	auto it = j.find ("panel");
	if (it == j.end ()) return;
	if (!it->is_object ()) throw Bad{"panel: must be an object"};
	auto each = [&](const char *key, int most, auto read) {
		auto list = it->find (key);
		if (list == it->end ()) return;
		if (!list->is_array () || (int)list->size () > most) throw Bad{std::string ("panel.") + key + ": a list of up to " + std::to_string (most)};
		for (size_t n = 0; n < list->size (); n++) {
			try { if (!(*list)[n].is_object ()) throw Bad{"must be an object"}; read ((*list)[n]); }
			catch (const Bad &e) { throw Bad{std::string ("panel.") + key + "[" + std::to_string (n) + "]: " + e.msg}; }
		}
	};
	each ("status", PayloadType::LINES, [&](const json &s) {
		PayloadLine l;
		const auto label = Words (s, "label", 9);
		if (label.size () != 1) throw Bad{"label: one is needed"};
		l.label = label[0];
		l.text = Str (s, "text", false), l.when = Str (s, "when", false), l.caution = Str (s, "caution", false);
		l.channel = Str (s, "channel", l.text.empty ());
		l.unit = Str (s, "unit", false);
		l.scale = Num (s, "scale", 1, -1e12, 1e12), l.offset = Num (s, "offset", 0, -1e12, 1e12);
		l.digits = Whole (s, "digits", 0, 0, 3);
		l.full = Num (s, "full", 0, 0, 1e12);
		l.names = Words (s, "names", 18);
		p.lines.push_back (l);
	});
	each ("keys", PayloadType::KEYS, [&](const json &s) {
		PayloadKey k;
		k.label = Words (s, "label", 12);
		k.by = Str (s, "by", false);
		if (k.label.empty ()) throw Bad{"label: missing"};
		if ((k.label.size () > 1) == k.by.empty ()) throw Bad{"by: the channel that picks one of several labels"};
		k.action = Str (s, "action", true);
		k.lit = Str (s, "lit", false), k.ready = Str (s, "ready", false);
		p.keys.push_back (k);
	});
}

} // namespace

PayloadBox BodyBox (const PayloadType &t)
{
	PayloadBox b;
	b.u0 = b.y0 = 1e9; b.u1 = b.y1 = -1e9;
	auto along = [&](double u) { b.u0 = std::min (b.u0, u); b.u1 = std::max (b.u1, u); };
	for (auto &s : t.top) if (s.style == PayloadShape::Style::Body) {
		const double r = s.kind == PayloadShape::Kind::Circle ? s.r : 0;
		if (r > 0) { along (s.u0 - r); along (s.u0 + r); b.half = std::max (b.half, std::fabs (s.q0) + r); }
		else { along (s.u0); along (s.u1); b.half = std::max ({b.half, std::fabs (s.q0), std::fabs (s.q1)}); }
	}
	for (auto &s : t.side) if (s.style == PayloadShape::Style::Body) {
		const bool c = s.kind == PayloadShape::Kind::Circle;
		b.y0 = std::min ({b.y0, c ? s.q0 - s.r : s.q0, c ? s.q0 + s.r : s.q1});
		b.y1 = std::max ({b.y1, c ? s.q0 - s.r : s.q0, c ? s.q0 + s.r : s.q1});
	}
	return b;
}

bool LoadPayload (const std::string &text, PayloadType &out, std::string &error)
{
	try {
		const json j = json::parse (text);
		if (!j.is_object ()) throw Bad{"must be an object"};
		PayloadType p;
		p.id = Str (j, "id", true);
		if (p.id.empty () || p.id.find_first_not_of ("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos)
			throw Bad{"id: small letters, digits and _ only"};           // (it stands in scenario lines)
		p.name = Str (j, "name", true);
		if (p.name.empty ()) throw Bad{"name: missing"};
		p.note = Str (j, "note", false);
		p.mesh = Str (j, "mesh", false);
		p.systems = Str (j, "systems", false);
		p.length = Whole (j, "length", 1, 1, 20, true);
		p.mass = Num (j, "mass", 0, 1, 1e5, true);
		p.cg = Num (j, "cg", 0.5 * p.length, 0, p.length);
		p.releasable = Flag (j, "releasable");
		p.atAirlock = Flag (j, "atAirlock");
		p.warp = Flag (j, "warp");
		p.beds = Whole (j, "beds", 0, 0, 100);
		p.food = Num (j, "food", 0, 0, 1e5);
		p.o2 = Num (j, "o2", 0, 0, p.mass);
		p.hydrogen = Num (j, "hydrogen", 0, 0, p.mass);
		if (p.o2 + p.hydrogen > p.mass) throw Bad{"mass: less than what it holds"};
		p.top = Drawing (j, "top");
		p.side = Drawing (j, "side");
		Panel (j, p);
		const PayloadBox b = BodyBox (p);
		if (!(b.half > 0 && b.u1 > b.u0 && b.y1 > b.y0)) throw Bad{"top, side: each needs a body"};
		out = std::move (p);
		error.clear ();
		return true;
	} catch (const Bad &e) { error = e.msg; }
	catch (const std::exception &e) { error = std::string ("JSON: ") + e.what (); }
	return false;
}

std::vector<PayloadType> LoadPayloadFolder (const std::string &path, std::vector<std::string> &errors)
{
	std::vector<PayloadType> out;
	std::vector<std::filesystem::path> files;
	std::error_code ec;
	for (std::filesystem::directory_iterator it (path, ec), end; !ec && it != end; it.increment (ec))
		if (it->path ().extension () == ".json") files.push_back (it->path ());
	if (ec) errors.push_back (path + ": " + ec.message ());
	std::sort (files.begin (), files.end ());
	for (auto &file : files) {
		std::ifstream f (file);
		std::stringstream ss; ss << f.rdbuf ();
		PayloadType p; std::string err;
		if (!LoadPayload (ss.str (), p, err)) errors.push_back (file.filename ().string () + ": " + err);
		else if (std::any_of (out.begin (), out.end (), [&](const PayloadType &q) { return q.id == p.id; })) errors.push_back (file.filename ().string () + ": id " + p.id + " is taken");
		else out.push_back (std::move (p));
	}
	return out;
}

PayloadBay::PayloadBay (std::vector<PayloadType> t, double z, int n, int most) : types (std::move (t)), frontZ (z), sections (n), maxItems (most) {}

const PayloadType *PayloadBay::Type (const std::string &id) const
{
	for (auto &t : types) if (t.id == id) return &t;
	return nullptr;
}

bool PayloadBay::Fits (const std::string &type, int at, int skip) const
{
	const PayloadType *t = Type (type);
	if (!t || at < 0 || at + t->length > sections || (t->atAirlock && at != 0)) return false;
	int others = 0;
	for (int i = 0; i < (int)items.size (); i++) {
		if (i == skip) continue;
		others++;
		if (at < items[i].at + Type (items[i].type)->length && items[i].at < at + t->length) return false;
	}
	return others < maxItems;
}

int PayloadBay::Place (const std::string &type) const
{
	for (int s = 0; s < sections; s++) if (Fits (type, s)) return s;
	return -1;
}

PayloadBay::Why PayloadBay::Refusal (const std::string &type) const
{
	const PayloadType *t = Type (type);
	if (!t) return Why::Unknown;
	if (Place (type) >= 0) return Why::Fits;
	if (t->atAirlock) for (auto &i : items) if (i.type == type) return Why::Aboard;
	if ((int)items.size () >= maxItems) return Why::Full;
	return t->atAirlock ? Why::FrontTaken : Why::NoRoom;
}

void PayloadBay::Sort ()
{
	std::sort (items.begin (), items.end (), [](const BayItem &a, const BayItem &b) { return a.at < b.at; });
	for (int i = 0; i < (int)items.size (); i++) items[i].key = i + 1;
}

int PayloadBay::ByKey (int key) const
{
	for (int i = 0; i < (int)items.size (); i++) if (items[i].key == key) return i;
	return -1;
}

bool PayloadBay::Add (const std::string &type, int at)
{
	if (!Fits (type, at)) return false;
	const PayloadType *t = Type (type);
	items.push_back ({type, at, t->food, t->o2, t->hydrogen});
	Sort ();
	return true;
}

bool PayloadBay::Move (int item, int at)
{
	if (item < 0 || item >= (int)items.size () || !Fits (items[item].type, at, item)) return false;
	items[item].at = at;
	Sort ();
	return true;
}

int PayloadBay::Step (int item, int dir) const
{
	if (item < 0 || item >= (int)items.size () || !dir) return -1;
	dir = dir > 0 ? 1 : -1;
	for (int s = items[item].at + dir; s >= 0 && s < sections; s += dir) if (Fits (items[item].type, s, item)) return s;
	return -1;
}

bool PayloadBay::Remove (int item)
{
	if (item < 0 || item >= (int)items.size ()) return false;
	items.erase (items.begin () + item);
	return true;
}

double PayloadBay::ItemMass (const BayItem &i) const
{
	const PayloadType *t = Type (i.type);
	return t->mass - (t->o2 - i.o2) - (t->hydrogen - i.hydrogen);     // (eaten food stays aboard as waste)
}

double PayloadBay::Mass () const { return Sum ([&](const BayItem &i) { return ItemMass (i); }); }
int PayloadBay::Beds () const { return (int)Sum ([&](const BayItem &i) { return (double)Type (i.type)->beds; }); }
double PayloadBay::Food () const { return Sum ([](const BayItem &i) { return i.food; }); }
double PayloadBay::O2 () const { return Sum ([](const BayItem &i) { return i.o2; }); }
double PayloadBay::Hydrogen () const { return Sum ([](const BayItem &i) { return i.hydrogen; }); }

double PayloadBay::Take (double BayItem::*what, double amount)
{
	double got = 0;
	for (auto &i : items) {
		const double d = std::min (i.*what, amount - got);
		if (d > 0) { i.*what -= d; got += d; }
	}
	return got;
}

double PayloadBay::TakeHydrogen (double kg) { return Take (&BayItem::hydrogen, kg); }

void PayloadBay::Feed (Stores &ship)
{
	for (auto [kind, what] : {std::pair{"o2", &BayItem::o2}, std::pair{"food", &BayItem::food}}) {
		const int s = ship.FindKind (kind);
		if (s >= 0) ship.Add (s, Take (what, ship.Capacity (s) - ship.Mass (s)));
	}
}

void PayloadBay::SetContents (int at, const BayItem &from)
{
	for (auto &i : items) if (i.at == at && i.type == from.type) {
		const PayloadType *t = Type (i.type);
		i.food = std::clamp (from.food, 0.0, t->food); i.o2 = std::clamp (from.o2, 0.0, t->o2); i.hydrogen = std::clamp (from.hydrogen, 0.0, t->hydrogen);
	}
}

std::vector<std::string> PayloadBay::SaveContents () const
{
	std::vector<std::string> lines;
	int n = 0;
	for (auto &i : items) {
		const PayloadType *t = Type (i.type);
		if (i.key == ++n && i.food == t->food && i.o2 == t->o2 && i.hydrogen == t->hydrogen) continue;
		char b[128];
		std::snprintf (b, sizeof b, "%d %.17g %.17g %.17g %d", i.at, i.food, i.o2, i.hydrogen, i.key);
		lines.push_back (b);
	}
	return lines;
}

bool PayloadBay::LoadContents (const std::string &line)
{
	std::istringstream in (line);
	BayItem c;
	if (!(in >> c.at >> c.food >> c.o2 >> c.hydrogen) || !std::isfinite (c.food + c.o2 + c.hydrogen)) return false;
	for (auto &i : items) if (i.at == c.at) { c.type = i.type; SetContents (c.at, c); if (in >> c.key && c.key >= 1 && c.key <= maxItems) i.key = c.key; return true; }
	return false;
}

double PayloadBay::MomentZ () const
{
	double s = 0;
	for (auto &i : items) { const PayloadType *t = Type (i.type); s += ItemMass (i) * (frontZ - i.at - t->cg); }
	return s;
}

double PayloadBay::MomentY () const
{
	return Sum ([&](const BayItem &i) { const PayloadBox b = BodyBox (*Type (i.type)); return ItemMass (i) * 0.5 * (b.y0 + b.y1); });
}

double PayloadBay::SupplyDays (int people, double shipFood, double shipO2) const
{
	if (people <= 0) return 0;
	return std::min (shipFood + Food (), (shipO2 + O2 ()) / Cabin::kO2PerPersonDay) / people;
}

std::string PayloadBay::Save () const
{
	if (items.empty ()) return "EMPTY";
	std::string s;
	for (auto &i : items) s += (s.empty () ? "" : " ") + i.type + " " + std::to_string (i.at);
	return s;
}

void PayloadBay::Keep (const PayloadBay &bay)
{
	auto used = [&](int at) { return std::any_of (items.begin (), items.end (), [&](const BayItem &i) { return i.from == at; }); };
	for (bool same : {true, false})                                   // (those that stay where they are first)
		for (auto &i : items) {
			if (i.from >= 0) continue;
			for (auto &o : bay.items) if (o.type == i.type && (!same || o.at == i.at) && !used (o.at)) { i.from = o.at; break; }
		}
	Follow (bay);
}

bool PayloadBay::Follow (const PayloadBay &bay)
{
	bool all = true;
	for (auto &i : items) {
		if (i.from < 0) continue;
		auto o = std::find_if (bay.items.begin (), bay.items.end (), [&](const BayItem &b) { return b.at == i.from && b.type == i.type; });
		if (o == bay.items.end ()) { all = false; continue; }
		i.food = o->food; i.o2 = o->o2; i.hydrogen = o->hydrogen;
	}
	return all;
}

bool PayloadBay::Changed (const PayloadBay &bay) const
{
	return items.size () != bay.items.size () || std::any_of (items.begin (), items.end (), [](const BayItem &i) { return i.from != i.at; });
}

std::string PayloadBay::SaveChange () const
{
	if (items.empty ()) return "EMPTY";
	std::string s;
	for (auto &i : items) s += (s.empty () ? "" : " ") + i.type + " " + std::to_string (i.at) + " " + std::to_string (i.from);
	return s;
}

bool PayloadBay::Load (const std::string &line, std::string &error) { return Read (line, false, error); }
bool PayloadBay::LoadChange (const std::string &line, std::string &error) { return Read (line, true, error); }

bool PayloadBay::Read (const std::string &line, bool withFrom, std::string &error)
{
	PayloadBay b (types, frontZ, sections, maxItems);
	std::istringstream in (line);
	std::string id;
	bool any = false;
	while (in >> id) {
		if (id == "EMPTY" && !any) { if (in >> id) { error = "EMPTY with payloads"; return false; } any = true; break; }
		any = true;
		int at, from = -1;
		if (!(in >> at) || (withFrom && !(in >> from))) { error = id + ": its place is missing"; return false; }
		if (!b.Type (id)) { error = id + ": unknown payload"; return false; }
		if (!b.Add (id, at)) { error = id + " " + std::to_string (at) + ": does not fit"; return false; }
		for (auto &i : b.items) if (i.at == at) i.from = from;
	}
	if (!any) { error = "empty line"; return false; }
	items = b.items;
	error.clear ();
	return true;
}

} // namespace osys
