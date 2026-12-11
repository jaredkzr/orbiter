// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [flights] The Flights workbench's model (FlightsModel.h).

#include "FlightsModel.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace creator {
namespace flights {

namespace fs = std::filesystem;
const char *const AXIS_NAMES[5] = { "Event to event", "Over altitude", "Over time", "Downrange", "Speed" };

namespace {
	std::string ReadText (const fs::path &p)
	{
		std::ifstream f (p, std::ios::binary);
		std::stringstream s;
		s << f.rdbuf ();
		return s.str ();
	}
	double Num (const json &j, const char *k, double d = NAN) { return j.is_object () && j.contains (k) && j[k].is_number () ? j[k].get<double> () : d; }
	std::string Str (const json &j, const char *k) { return j.is_object () && j.contains (k) && j[k].is_string () ? j[k].get<std::string> () : std::string (); }
	std::string Fmt (const char *f, double x) { char b[64]; snprintf (b, sizeof (b), f, x); return b; }
	std::string Short (const json &v)
	{
		if (v.is_number ()) { double x = v.get<double> (); return std::fabs (x - std::round (x)) < 1e-9 && std::fabs (x) < 1e9 ? Fmt ("%.0f", x) : Fmt ("%.4g", x); }
		if (v.is_string ()) return v.get<std::string> ();
		if (v.is_boolean ()) return v.get<bool> () ? "yes" : "no";
		if (v.is_null ()) return "none";
		std::string s = v.dump ();
		return s.size () > 40 ? s.substr (0, 37) + "..." : s;
	}
}

const flightfolder::Table *Flight::Ship () const
{
	for (const auto &t : tables) if (t.member == "ship") return &t;
	return tables.empty () ? nullptr : &tables[0];
}
double Flight::End () const
{
	const flightfolder::Table *s = Ship ();
	double e = s && !s->t.empty () ? s->t.back () : 0;
	return std::max (e, Num (head.value ("summary", json::object ()), "duration", 0));
}
std::string Flight::Title () const { return "Flight " + std::to_string (n); }

std::vector<Ev> Events (const json &head)
{
	std::vector<Ev> out;
	std::set<std::string> seen;
	if (!head.contains ("events")) return out;
	std::string ship = head.value ("ship", std::string ());
	for (const json &e : head["events"]) {
		std::string type = Str (e, "type"), v = Str (e, "vessel");
		std::string key, label;
		if (type == "liftoff") key = "liftoff", label = "Lift-off";
		else if (type == "step") key = "step:" + Str (e, "id"), label = Str (e, "label").empty () ? Str (e, "id") : Str (e, "label");
		else if (type == "separate" || type == "jettison") {
			// (a step's own effect comes with it: only one not run by a step is an event of its own)
			double t = Num (e, "t", 0);
			bool byStep = false;
			for (const Ev &x : out) if (x.key.rfind ("step:", 0) == 0 && std::fabs (x.t - t) < 1.0) byStep = true;
			if (byStep) continue;
			key = type + ":" + Str (e, "id"), label = (type == "separate" ? "Separate " : "Jettison ") + Str (e, "id");
		}
		else if (type == "cutoff" || type == "max q" || type == "apoapsis" || type == "orbit" || type == "touchdown" || type == "splashdown") {
			if (!v.empty () && !ship.empty () && v != ship && type != "max q") continue;   // (the ship's own, not a stage's)
			key = type, label = type == "cutoff" ? "Cut-off" : type == "max q" ? "Max q" : type == "apoapsis" ? "Apoapsis" : type == "orbit" ? "Orbit" : "Touchdown";
		} else continue;
		if (!seen.insert (key).second) continue;
		out.push_back (Ev{ key, label, Num (e, "t", 0) });
	}
	std::stable_sort (out.begin (), out.end (), [](const Ev &a, const Ev &b) { return a.t < b.t; });
	return out;
}

bool Load (const std::string &dir, int n, Flight &f, bool data, std::string *err)
{
	f = Flight ();
	f.n = n;
	f.dir = (fs::path (dir) / std::to_string (n)).string ();
	std::string text = ReadText (fs::path (f.dir) / "flight.json");
	f.head = json::parse (text, nullptr, false);
	if (f.head.is_discarded () || !f.head.is_object ()) { if (err) *err = "flight " + std::to_string (n) + ": no flight.json"; return false; }
	f.events = Events (f.head);
	f.def = ReadText (fs::path (f.dir) / "def" / "vessel.def");
	if (data) {
		std::string e;
		if (!flightfolder::ReadFlight (f.dir, f.tables, e)) { if (err) *err = e; return false; }
	}
	return true;
}

std::vector<Row> List (const std::string &dir)
{
	std::vector<Row> out;
	for (int n : flightfolder::Numbers (dir)) {
		Flight f;
		if (!Load (dir, n, f, false)) continue;
		Row r;
		r.n = n, r.title = f.Title ();
		r.outcome = Str (f.head, "outcome");
		r.when = Str (f.head, "when");
		r.hash = Str (f.head, "hash");
		r.duration = Num (f.head.value ("summary", json::object ()), "duration", 0);
		r.starred = f.head.value ("starred", false);
		r.fromRestart = f.head.value ("fromRestart", false);
		if (f.head.contains ("goals")) for (const json &g : f.head["goals"]) { r.goals++; if (Str (g, "status") == "met" || Str (g, "status") == "holding") r.goalsMet++; }
		r.bars = f.head.value ("stages", json::array ());
		out.push_back (r);
	}
	std::reverse (out.begin (), out.end ());
	return out;
}

bool SetStarred (const std::string &dir, int n, bool st)
{
	fs::path p = fs::path (dir) / std::to_string (n) / "flight.json";
	json j = json::parse (ReadText (p), nullptr, false);
	if (j.is_discarded ()) return false;
	j["starred"] = st;
	std::ofstream o (p, std::ios::binary | std::ios::trunc);
	o << j.dump (1) << "\n";
	return o.good ();
}

// ---- the axes -------------------------------------------------------------------------

Align Shared (const Flight &a, const Flight *b)
{
	Align al;
	for (const Ev &e : a.events) {
		if (b) {
			auto it = std::find_if (b->events.begin (), b->events.end (), [&](const Ev &x) { return x.key == e.key; });
			if (it == b->events.end ()) continue;
			// (in order in both)
			if (!al.tb.empty () && it->t <= al.tb.back ()) continue;
			al.tb.push_back (it->t);
		}
		al.keys.push_back (e.key), al.labels.push_back (e.label), al.ta.push_back (e.t);
	}
	return al;
}

double AcrossT (const Flight &f, int which, const Align &al, Axis ax, double t)
{
	const std::vector<double> &T = which ? al.tb : al.ta;
	if (T.empty ()) return t;
	if (ax == TIME) return t - T.front ();
	if (ax != EVENTS) return t;
	if (t <= T.front ()) return T.front () > 0 ? (t - T.front ()) / T.front () : t - T.front ();
	for (size_t k = 0; k + 1 < T.size (); k++)
		if (t <= T[k + 1]) return k + (t - T[k]) / std::max (1e-9, T[k + 1] - T[k]);
	double end = f.End ();
	return (T.size () - 1) + (end > T.back () ? (t - T.back ()) / (end - T.back ()) : 0.0);
}

std::vector<double> Across (const Flight &f, int which, const Align &al, Axis ax)
{
	std::vector<double> x;
	const flightfolder::Table *s = f.Ship ();
	if (!s) return x;
	int ia = s->Col ("alt"), id = s->Col ("downrange"), iv = s->Col ("airspeed");
	double hmax = -1e30;
	size_t apex = 0;
	if (ia >= 0) for (size_t r = 0; r < s->rows.size (); r++) if (s->rows[r][ia] > hmax) hmax = s->rows[r][ia], apex = r;
	for (size_t r = 0; r < s->t.size (); r++) {
		switch (ax) {
		case ALTITUDE: x.push_back (ia < 0 ? 0 : r <= apex ? s->rows[r][ia] : 2 * hmax - s->rows[r][ia]); break;
		case DOWNRANGE: x.push_back (id < 0 ? 0 : s->rows[r][id]); break;
		case SPEED: x.push_back (iv < 0 ? 0 : s->rows[r][iv]); break;
		default: x.push_back (AcrossT (f, which, al, ax, s->t[r]));
		}
	}
	return x;
}

std::vector<double> Channel (const Flight &f, const std::string &ch)
{
	std::vector<double> v;
	const flightfolder::Table *s = f.Ship ();
	if (!s) return v;
	if (ch == "fuel") {
		std::vector<int> cols;
		for (size_t i = 0; i < s->cols.size (); i++) if (s->cols[i].rfind ("tank:", 0) == 0) cols.push_back ((int)i);
		for (const auto &r : s->rows) { double x = 0; for (int c : cols) x += r[c]; v.push_back (x); }
		return v;
	}
	int c = s->Col (ch);
	if (c < 0) return v;
	for (const auto &r : s->rows) v.push_back (r[c]);
	return v;
}

double At (const Flight &f, const std::string &ch, double t)
{
	const flightfolder::Table *s = f.Ship ();
	if (!s || s->t.empty ()) return NAN;
	std::vector<double> v = Channel (f, ch);
	if (v.empty ()) return NAN;
	size_t k = std::upper_bound (s->t.begin (), s->t.end (), t) - s->t.begin ();
	if (k == 0) return v.front ();
	if (k >= s->t.size ()) return v.back ();
	double u = (t - s->t[k - 1]) / std::max (1e-9, s->t[k] - s->t[k - 1]);
	return v[k - 1] + (v[k] - v[k - 1]) * u;
}

// ---- comparing ------------------------------------------------------------------------

std::vector<Figure> Summary (const Flight &a, const Flight *b)
{
	static const char *K[][3] = { { "highest", "Highest", "m" }, { "topLoad", "Top load", "g" }, { "topQ", "Top air pressure", "Pa" },
		{ "hottest", "Hottest skin", "K" }, { "dvUsed", "Delta-v used", "m/s" }, { "duration", "Duration", "s" } };
	std::vector<Figure> out;
	for (auto &k : K) {
		Figure f{ k[0], k[1], k[2] };
		f.a = Num (a.head.value ("summary", json::object ()), k[0]);
		if (b) f.b = Num (b->head.value ("summary", json::object ()), k[0]);
		out.push_back (f);
	}
	auto fuel = [](const Flight &f) {   // (the ship's own stage: its fill, in per cent)
		json fl = f.head.value ("summary", json::object ()).value ("fuelLeft", json::object ());
		return fl.contains ("ship") && fl["ship"].is_number () ? 100 * fl["ship"].get<double> () : NAN;
	};
	Figure ff{ "fuelLeft", "Fuel left", "%" };
	ff.a = fuel (a);
	if (b) ff.b = fuel (*b);
	out.push_back (ff);
	return out;
}

std::string AtShared (const Flight &a, const Flight &b, const Align &al, size_t k)
{
	if (k >= al.keys.size () || al.tb.size () != al.keys.size ()) return std::string ();
	double va = At (a, "airspeed", al.ta[k]), vb = At (b, "airspeed", al.tb[k]);
	double ha = At (a, "alt", al.ta[k]), hb = At (b, "alt", al.tb[k]);
	char buf[160];
	snprintf (buf, sizeof (buf), "at %s: %+.0f m/s, %+.1f km", al.labels[k].c_str (), va - vb, (ha - hb) / 1000);
	return buf;
}

std::vector<std::string> DefDiff (const std::string &before, const std::string &after)
{
	std::vector<std::string> out;
	json A = json::parse (before, nullptr, false, true), B = json::parse (after, nullptr, false, true); // (comments allowed, as the reader allows them)
	if (A.is_discarded () || B.is_discarded ()) { if (before != after) out.push_back ("the definition changed (one of them cannot be read)"); return out; }
	static const char *LISTS[] = { "parts", "tanks", "thrusters", "sequence", "actions", "docks", "animations", "lights" };
	std::set<std::string> listed;
	for (const char *L : LISTS) {
		listed.insert (L);
		std::map<std::string, json> a, b;
		std::vector<std::string> order;
		if (A.contains (L) && A[L].is_array ()) for (const json &x : A[L]) { a[Str (x, "id")] = x; order.push_back (Str (x, "id")); }
		if (B.contains (L) && B[L].is_array ()) for (const json &x : B[L]) { if (!a.count (Str (x, "id"))) order.push_back (Str (x, "id")); b[Str (x, "id")] = x; }
		for (const std::string &id : order) {
			std::string who = std::string (L) + "/" + id;
			if (!b.count (id)) { out.push_back (who + ": removed"); continue; }
			if (!a.count (id)) { out.push_back (who + ": added"); continue; }
			const json &x = a[id], &y = b[id];
			if (x == y) continue;
			// (a kit part's size and look in its words first)
			if (x.contains ("kit") && y.contains ("kit") && x["kit"].is_object () && y["kit"].is_object ()) {
				for (const char *k : { "size", "look", "propellant" })
					if (Str (x["kit"], k) != Str (y["kit"], k)) out.push_back (who + ": " + k + " " + Str (x["kit"], k) + " > " + Str (y["kit"], k));
				if (x["kit"].value ("params", json ()) != y["kit"].value ("params", json ())) out.push_back (who + ": its shape changed");
			}
			for (auto it = y.begin (); it != y.end (); ++it) {
				const std::string &k = it.key ();
				if (k == "kit" || k == "collision" || k == "nodes" || k == "id") continue;
				if (!x.contains (k)) out.push_back (who + ": " + k + " " + Short (it.value ()) + " (new)");
				else if (x[k] != it.value ()) out.push_back (who + ": " + k + " " + Short (x[k]) + " > " + Short (it.value ()));
			}
			for (auto it = x.begin (); it != x.end (); ++it)
				if (!y.contains (it.key ()) && it.key () != "kit") out.push_back (who + ": " + it.key () + " removed");
		}
	}
	// the rest: whole keys
	for (auto it = B.begin (); it != B.end (); ++it) {
		if (listed.count (it.key ()) || it.key () == "meta") continue;
		if (!A.contains (it.key ())) out.push_back (it.key () + ": added");
		else if (A[it.key ()] != it.value ()) out.push_back (it.key () + ": changed");
	}
	for (auto it = A.begin (); it != A.end (); ++it) if (!listed.count (it.key ()) && !B.contains (it.key ())) out.push_back (it.key () + ": removed");
	return out;
}

namespace {
	// the height at which the pitch first left the vertical by 3 degrees and stayed away (after lift-off)
	double TurnStart (const Flight &f, double from)
	{
		const flightfolder::Table *s = f.Ship ();
		if (!s) return NAN;
		int ip = s->Col ("pitch"), ia = s->Col ("alt");
		if (ip < 0 || ia < 0) return NAN;
		double t0 = 0;
		for (const Ev &e : f.events) if (e.key == "liftoff") t0 = e.t;
		t0 = std::max (t0, from);
		double h = NAN;
		bool first = true;
		for (size_t r = 0; r < s->rows.size (); r++) {
			if (s->t[r] < t0) continue;
			bool off = s->rows[r][ip] < 87.0;
			if (first && off && from > 0) return NAN;   // (it turned before the point the comparison starts at)
			if (first && off && f.head.value ("fromRestart", false)) return NAN;
			first = false;
			if (off && std::isnan (h)) h = s->rows[r][ia];
			if (!off) h = NAN;
		}
		return h;
	}
	// the pitch when the climb first passes a height
	double PitchAt (const Flight &f, double h, double from)
	{
		const flightfolder::Table *s = f.Ship ();
		if (!s) return NAN;
		int ip = s->Col ("pitch"), ia = s->Col ("alt");
		if (ip < 0 || ia < 0) return NAN;
		for (size_t r = 1; r < s->rows.size (); r++)
			if (s->t[r - 1] >= from && s->rows[r - 1][ia] < h && s->rows[r][ia] >= h) return s->rows[r][ip];
		return NAN;
	}
	// seconds the main throttle was set below full while the main engines could burn (lift-off to cut-off)
	double BelowFull (const Flight &f, double from)
	{
		const flightfolder::Table *s = f.Ship ();
		if (!s) return NAN;
		int ic = s->Col ("in_main");
		if (ic < 0) return NAN;
		double t0 = 0, t1 = f.End ();
		for (const Ev &e : f.events) { if (e.key == "liftoff") t0 = e.t; if (e.key == "cutoff") t1 = e.t; }
		t0 = std::max (t0, from);
		double sec = 0;
		bool used = false; // [impl18] (no throttle opened and no main engine lit in the stretch - a capsule: nothing to compare)
		int im = s->Col ("main");
		for (size_t r = 1; r < s->rows.size (); r++) {
			if (s->t[r] <= t0 || s->t[r] > t1) continue;
			if (s->rows[r][ic] > 0.01 || (im >= 0 && s->rows[r][im] > 0.01)) used = true;
			if (s->rows[r][ic] < 0.99) sec += s->t[r] - s->t[r - 1];
		}
		return used ? sec : NAN;
	}
	// how long the ship coasted between an engine running dry and the next step
	double Coast (const Flight &f, double from)
	{
		double sum = 0, dry = -1;
		std::string ship = f.head.value ("ship", std::string ());
		for (const json &e : f.head.value ("events", json::array ())) {
			std::string type = Str (e, "type");
			if (Num (e, "t", 0) < from) continue;
			if (type == "engine out" && Str (e, "detail") == "out of propellant" && Str (e, "vessel") == ship) dry = Num (e, "t", 0);
			if (type == "step" && dry >= 0) { sum += Num (e, "t", 0) - dry; dry = -1; }
		}
		return sum;
	}
	// where flight f's comparison with another starts: 0, or (the other began at a restart point of f's,
	// or of a flight f shares it with) that point's time in f
	double From (const Flight &f, const Flight &other)
	{
		if (f.head.value ("fromRestart", false) || !other.head.value ("fromRestart", false)) return 0;
		json fr = other.head.value ("from", json::object ());
		std::string name = Str (fr, "restart");
		for (const json &r : f.head.value ("restarts", json::array ())) if (Str (r, "name") == name) return Num (r, "t", 0);
		return 0;
	}
	double Cut (const Flight &f, const char *ch)
	{
		for (const Ev &e : f.events) if (e.key == "cutoff") return At (f, ch, e.t);
		return NAN;
	}
	// time with a navigation mode on, and the highest time acceleration
	void NavWarp (const Flight &f, double &navSec, double &warp)
	{
		navSec = 0, warp = 1;
		std::map<std::string, double> on;
		for (const json &e : f.head.value ("events", json::array ())) {
			if (Str (e, "type") != "input") continue;
			if (Str (e, "what") == "nav") {
				std::string m = Str (e, "mode");
				if (e.value ("on", false)) on[m] = Num (e, "t", 0);
				else if (on.count (m)) { navSec += Num (e, "t", 0) - on[m]; on.erase (m); }
			}
			if (Str (e, "what") == "warp") warp = std::max (warp, Num (e, "value", 1));
		}
		for (auto &kv : on) navSec += f.End () - kv.second;
		std::vector<double> w = Channel (f, "in_warp");
		for (double x : w) warp = std::max (warp, x);
	}
}

Flown FlownDifferently (const Flight &a, const Flight &b)
{
	Flown fl;
	auto add = [&](const std::string &name, double x, double y, double band, const char *fmt) {
		if (std::isnan (x) && std::isnan (y)) return;
		if ((std::isnan (x) || std::isnan (y)) && (a.head.value ("fromRestart", false) || b.head.value ("fromRestart", false))) return; // (before the point)
		Measure m;
		m.name = name;
		m.a = std::isnan (x) ? "-" : Fmt (fmt, x), m.b = std::isnan (y) ? "-" : Fmt (fmt, y);
		m.band = band;
		if (std::isnan (x) != std::isnan (y)) m.diff = 2 * band, m.differs = true;
		else m.diff = std::fabs (x - y), m.differs = m.diff > band;
		fl.measures.push_back (m);
	};
	// (a flight from a restart point is compared from that point on only: each flight's measures are taken
	// from there, and one whose stretch lies before it is left out)
	double fa = From (a, b), fb = From (b, a);
	add ("Where the turn began", TurnStart (a, fa) / 1000, TurnStart (b, fb) / 1000, 0.5, "%.1f km");
	for (double h : { 5.0, 10.0, 20.0, 40.0 }) add ("Pitch at " + Fmt ("%.0f", h) + " km", PitchAt (a, h * 1000, fa), PitchAt (b, h * 1000, fb), 3.0, "%.0f deg");
	add ("Throttle below full", BelowFull (a, fa), BelowFull (b, fb), 2.0, "%.0f s");
	add ("Coasting before a stage", Coast (a, fa), Coast (b, fb), 1.0, "%.1f s");
	add ("Height at cut-off", Cut (a, "alt") / 1000, Cut (b, "alt") / 1000, 2.0, "%.1f km");
	add ("Speed at cut-off", Cut (a, "airspeed"), Cut (b, "airspeed"), 50.0, "%.0f m/s");
	double na, wa, nb, wb;
	NavWarp (a, na, wa), NavWarp (b, nb, wb);
	add ("Navigation modes on", na, nb, 5.0, "%.0f s");
	add ("Time acceleration up to", wa, wb, 0.5, "%.0fx");
	const Measure *worst = nullptr;
	for (const Measure &m : fl.measures) if (m.differs && (!worst || m.diff / m.band > worst->diff / worst->band)) worst = &m;
	fl.alike = worst == nullptr;
	fl.verdict = fl.alike ? "Flown alike" : "Flown differently: most of all " + worst->name + " (" + worst->a + " against " + worst->b + ")";
	return fl;
}

std::vector<std::string> ShipAndFlying (const Flight &a, const Flight *b)
{
	std::vector<std::string> out;
	json da = a.head.value ("dv", json::object ()), db = b ? b->head.value ("dv", json::object ()) : json::object ();
	auto line = [&](const char *key, const char *what, const char *whose) {
		double x = Num (da, key);
		if (std::isnan (x)) return;
		std::string s = std::string (what) + " " + Fmt ("%.0f m/s", x);
		double y = Num (db, key);
		if (b && !std::isnan (y)) s += Fmt (" (%+.0f)", x - y);
		out.push_back (s + whose);
	};
	line ("delivered", "The engines delivered", ": the ship's");
	line ("gained", "Speed gained", "");
	line ("gravity", "Lost to gravity", ": the ship and the flying");
	line ("drag", "Lost to drag", ": the ship and the flying");
	line ("steering", "Lost to steering", ": the flying");
	return out;
}

Spread SpreadOf (const std::string &dir, const std::string &hash, const std::string &key)
{
	Spread s;
	for (int n : flightfolder::Numbers (dir)) {
		Flight f;
		if (!Load (dir, n, f, false) || Str (f.head, "hash") != hash || f.head.value ("fromRestart", false) || Str (f.head, "outcome") == "started over") continue;
		double x = Num (f.head.value ("summary", json::object ()), key.c_str ());
		if (std::isnan (x)) continue;
		if (!s.flights) s.lo = s.hi = x;
		s.lo = std::min (s.lo, x), s.hi = std::max (s.hi, x);
		s.flights++;
	}
	return s;
}

std::vector<std::string> Findings (const Flight &a, bool flying)
{
	std::vector<std::string> out;
	const std::string caveat = flying ? "; this may be the flying" : "";
	std::string outcome = Str (a.head, "outcome"), ship = a.head.value ("ship", std::string ());
	json sum = a.head.value ("summary", json::object ());
	// ran dry before orbit (the flying could explain it)
	bool dry = false;
	for (const json &e : a.head.value ("events", json::array ()))
		if (Str (e, "type") == "engine out" && Str (e, "detail") == "out of propellant" && Str (e, "vessel") == ship) dry = true;
	if (dry && outcome != "in orbit" && Num (sum, "highest", 0) > 20000)
		out.push_back ("Ran dry before orbit, " + Fmt ("%.0f m/s", Num (sum, "speedGround", 0)) + " over the ground at the end: more propellant in the last stage, or less mass on it" + caveat + ".");
	// lift-off thrust to weight (the ship's own): at the most thrust of the first 20 s off the
	// ground, not at lift-off itself - a ship lifts off as soon as its thrust passes its weight,
	// with the throttle still opening; and "more thrust" only when it was open all the way
	for (const Ev &e : a.events)
		if (e.key == "liftoff") {
			const flightfolder::Table *s = a.Ship ();
			std::vector<double> th = Channel (a, "thrust"), m = Channel (a, "mass"), lv = Channel (a, "main");
			if (!s || th.size () != s->t.size () || m.size () != s->t.size ()) continue;
			int best = -1;
			for (size_t k = 0; k < s->t.size (); k++)
				if (s->t[k] >= e.t && s->t[k] <= e.t + 20.0 && (best < 0 || th[k] > th[best])) best = (int)k;
			if (best < 0 || th[best] <= 0 || m[best] <= 0) continue;
			double twr = th[best] / (m[best] * 9.80665);
			double level = lv.size () == s->t.size () ? lv[best] : 1.0;
			if (twr >= 1.3) continue;
			std::string lost = "gravity took " + Fmt ("%.0f m/s", Num (a.head.value ("dv", json::object ()), "gravity", 0));
			if (level >= 0.98) out.push_back ("Lift-off thrust to weight " + Fmt ("%.2f", twr) + " at full throttle: " + lost + "; more thrust on the first stage.");
			else out.push_back ("Lift-off thrust to weight " + Fmt ("%.2f", twr) + " at the throttle you used (" + Fmt ("%.0f", 100 * level) + " per cent): " + lost + "; open the throttle all the way for the climb.");
		}
	// a part lost near max q (the ship's)
	double tq = NAN;
	for (const Ev &e : a.events) if (e.key == "max q") tq = e.t;
	for (const json &e : a.head.value ("events", json::array ()))
		if (Str (e, "type") == "part lost" && !std::isnan (tq) && std::fabs (Num (e, "t", 0) - tq) < 8)
			out.push_back ("Lost " + Str (e, "part") + " near max q (" + Fmt ("%.0f kPa", Num (sum, "topQ", 0) / 1000) + "): a stronger joint, or a gentler climb through the thick air.");
	// orbit with fuel to spare (the ship's)
	if (outcome == "in orbit") {
		json fl = sum.value ("fuelLeft", json::object ());
		double left = fl.contains ("ship") && fl["ship"].is_number () ? fl["ship"].get<double> () : 0;
		if (left > 0.1) out.push_back ("Reached orbit with " + Fmt ("%.0f", 100 * left) + " per cent of the last stage's propellant to spare: it could be smaller.");
	}
	// a hard touchdown (the flying could explain it)
	for (const json &e : a.head.value ("events", json::array ()))
		if ((Str (e, "type") == "touchdown" || Str (e, "type") == "splashdown") && Str (e, "vessel") == ship && Num (e, "speed", 0) > 8)
			out.push_back ("Came down at " + Fmt ("%.0f m/s", Num (e, "speed", 0)) + ": legs or a parachute for the landing" + caveat + ".");
	if (out.size () > 3) out.resize (3);
	return out;
}

std::vector<Restart> Restarts (const Flight &f)
{
	std::vector<Restart> out;
	for (const json &r : f.head.value ("restarts", json::array ()))
		out.push_back (Restart{ Str (r, "name"), Str (r, "event"), Str (r, "file"), Num (r, "t", 0) });
	return out;
}

} // namespace flights
} // namespace creator
