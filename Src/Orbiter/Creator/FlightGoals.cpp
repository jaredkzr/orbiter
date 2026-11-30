// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [flightlog] Creator mode: a test flight's goals (FlightGoals.h)

#include "FlightGoals.h"
#include "nlohmann/json.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace creator {
namespace goals {

using json = nlohmann::ordered_json;

namespace {
	std::string Fmt (const char *fmt, double v) { char b[96]; snprintf (b, sizeof(b), fmt, v); return b; }
	std::string Km (double m) { return std::fabs (m) >= 10000 ? Fmt ("%.0f km", m / 1000) : Fmt ("%.1f km", m / 1000); }
	std::string Speed (double v) { return std::fabs (v) >= 1000 ? Fmt ("%.2f km/s", v / 1000) : Fmt ("%.0f m/s", v); }
	std::string Duration (double s)
	{
		if (s < 0) s = 0;
		int m = (int)(s / 60);
		char b[32];
		snprintf (b, sizeof(b), "%d:%02d", m, (int)(s - 60 * m));
		return b;
	}
	double Num (const json &j, const char *k, double d = 0) { auto it = j.find (k); return it != j.end() && it->is_number() ? it->get<double>() : d; }
	std::string Str (const json &j, const char *k) { auto it = j.find (k); return it != j.end() && it->is_string() ? it->get<std::string>() : std::string(); }
	std::string StageName (const std::string &s) { return s.empty() || s == "ship" ? "the ship" : s == "last" ? "the last stage" : s; } // ([impl18] "last")
	std::string EventName (const std::string &e)
	{
		if (e.empty() || e == "end") return "the end";
		if (e == "orbit") return "orbit";
		if (e == "liftoff") return "lift-off";
		if (e == "cutoff") return "cut-off";
		return e;
	}
}

bool Read (const std::string &text, std::vector<Goal> &goals, std::string &err)
{
	goals.clear ();
	json j = json::parse (text, nullptr, false, true);
	if (j.is_discarded ()) { err = "goals.json is not valid JSON"; return false; }
	const json *list = &j;
	if (j.is_object ()) {
		auto it = j.find ("goals");
		if (it == j.end()) { err = "goals.json has no \"goals\" list"; return false; }
		list = &*it;
	}
	if (!list->is_array ()) { err = "\"goals\" is not a list"; return false; }
	for (const auto &x : *list) {
		if (!x.is_object ()) continue;
		Goal g;
		g.kind = Str (x, "kind");
		g.label = Str (x, "label");
		g.body = Str (x, "body");
		if (g.kind == "orbit") g.value = Num (x, "periapsis");
		else if (g.kind == "highest") g.value = Num (x, "altitude");
		else if (g.kind == "land") {
			g.lat = Num (x, "lat"), g.lng = Num (x, "lng"), g.value = Num (x, "within", 1000), g.speed = Num (x, "speed", 5);
			g.place = Str (x, "place");
		}
		else if (g.kind == "maxLoad") g.value = Num (x, "g");
		else if (g.kind == "maxQ") g.value = Num (x, "pa");
		else if (g.kind == "maxTemp") g.value = Num (x, "k");
		else if (g.kind == "stageLeft") {
			g.stage = Str (x, "stage");
			if (g.stage.empty()) g.stage = "ship";
			g.at = Str (x, "at");
			if (g.at.empty()) g.at = "end";
			if (x.contains ("fuel")) g.fuel = true, g.value = Num (x, "fuel");
			else g.value = Num (x, "dv");
		}
		else if (g.kind == "attached") g.part = Str (x, "part");
		else if (g.kind == "duration") g.value = Num (x, "seconds");
		goals.push_back (g);
	}
	return true;
}

std::string Write (const std::vector<Goal> &goals)
{
	json list = json::array ();
	for (const auto &g : goals) {
		json x;
		x["kind"] = g.kind;
		if (g.kind == "orbit") { x["periapsis"] = g.value; if (!g.body.empty()) x["body"] = g.body; }
		else if (g.kind == "highest") x["altitude"] = g.value;
		else if (g.kind == "land") {
			x["lat"] = g.lat, x["lng"] = g.lng, x["within"] = g.value, x["speed"] = g.speed;
			if (!g.body.empty()) x["body"] = g.body;
			if (!g.place.empty()) x["place"] = g.place;
		}
		else if (g.kind == "maxLoad") x["g"] = g.value;
		else if (g.kind == "maxQ") x["pa"] = g.value;
		else if (g.kind == "maxTemp") x["k"] = g.value;
		else if (g.kind == "stageLeft") { x["stage"] = g.stage; if (g.fuel) x["fuel"] = g.value; else x["dv"] = g.value; x["at"] = g.at; }
		else if (g.kind == "attached") x["part"] = g.part;
		else if (g.kind == "duration") x["seconds"] = g.value;
		if (!g.label.empty()) x["label"] = g.label;
		list.push_back (x);
	}
	json j;
	j["goals"] = list;
	return j.dump (2) + "\n";
}

std::string Describe (const Goal &g)
{
	if (!g.label.empty()) return g.label;
	if (g.kind == "orbit") return "Orbit: lowest point above " + Km (g.value) + (g.body.empty() ? "" : " round " + g.body);
	if (g.kind == "highest") return "Highest point at least " + Km (g.value);
	if (g.kind == "land") {
		std::string where = g.place.empty() ? Fmt ("%.3f", g.lat) + ", " + Fmt ("%.3f", g.lng) : g.place;
		return "Down within " + (g.value >= 1000 ? Km (g.value) : Fmt ("%.0f m", g.value)) + " of " + where + ", slower than " + Speed (g.speed);
	}
	if (g.kind == "maxLoad") return "No more than " + Fmt ("%.1f g", g.value);
	if (g.kind == "maxQ") return "Air pressure never above " + Fmt ("%.0f kPa", g.value / 1000);
	if (g.kind == "maxTemp") return "Skin never hotter than " + Fmt ("%.0f K", g.value);
	if (g.kind == "stageLeft") {
		// [impl18] what the percentage is of: the ship's, of all it had at launch (its dropped stages' too)
		std::string what = g.fuel ? Fmt ("%.0f %%", g.value * 100) + ((g.stage.empty () || g.stage == "ship") ? " of the launch fuel" : " fuel") : Speed (g.value);
		return what + " left in " + StageName (g.stage) + " at " + EventName (g.at);
	}
	if (g.kind == "attached") return g.part + " still attached at the end";
	if (g.kind == "duration") return "Flight no longer than " + Duration (g.value);
	return "Unknown goal \"" + g.kind + "\"";
}

const char *StatusName (Status s)
{
	switch (s) {
	case MET: return "met";
	case FAILED: return "failed";
	case HOLDING: return "holding";
	default: return "pending";
	}
}

double Distance (double lat1, double lng1, double lat2, double lng2, double r)
{
	const double d = M_PI / 180.0;
	double a = std::sin ((lat2 - lat1) * d * 0.5), b = std::sin ((lng2 - lng1) * d * 0.5);
	double h = a * a + std::cos (lat1 * d) * std::cos (lat2 * d) * b * b;
	return 2.0 * r * std::asin (std::sqrt (std::min (1.0, std::max (0.0, h))));
}

bool Latched (const Goal &g) { return g.kind == "orbit" || g.kind == "highest"; }

std::string Key (const Goal &g)
{
	return g.kind + "|" + Fmt ("%.6g", g.value) + "|" + g.body;
}

Result Evaluate (const Goal &g, const Facts &f)
{
	Result r;
	if (Latched (g)) { // [impl16] met once: met
		auto c = f.carried.find (Key (g)); // [impl18] met before the restart point this flight began at
		if (c != f.carried.end ()) { r.status = MET; r.value = c->second; return r; }
		auto it = f.reached.find (Key (g));
		if (it != f.reached.end ()) { r.status = MET; r.value = "reached at T+" + Fmt ("%.0f s", it->second); return r; }
	}
	// a limit never to pass: broken once passed, held so far, met at the end
	auto limit = [&](double now, double max, const std::string &shown) {
		r.value = shown;
		r.status = now > max ? FAILED : f.ended ? MET : HOLDING;
		if (r.status == HOLDING) r.value += " so far";
	};
	if (g.kind == "orbit") {
		bool body = g.body.empty() || g.body == f.body;
		if (f.orbit && body && f.periapsis >= g.value) { r.status = MET; r.value = "low " + Km (f.periapsis); }
		else { r.status = f.ended ? FAILED : PENDING; r.value = f.ended ? (f.orbit && body ? "low " + Km (f.periapsis) : "no orbit") : "not yet"; }
	} else if (g.kind == "highest") {
		r.status = f.maxAlt >= g.value ? MET : f.ended ? FAILED : PENDING;
		r.value = Km (f.maxAlt) + (r.status == PENDING ? " so far" : "");
	} else if (g.kind == "land") {
		if (f.touched && (g.body.empty() || g.body == f.touchBody)) {
			double d = Distance (f.touchLat, f.touchLng, g.lat, g.lng, f.bodyRadius);
			r.status = d <= g.value && f.touchSpeed <= g.speed ? MET : FAILED;
			r.value = (d >= 1000 ? Km (d) : Fmt ("%.0f m", d)) + " off, " + Fmt ("%.1f m/s", f.touchSpeed);
		} else { r.status = f.ended ? FAILED : PENDING; r.value = f.ended ? "never came down" : "not yet"; }
	} else if (g.kind == "maxLoad") limit (f.maxLoad, g.value, Fmt ("%.1f g", f.maxLoad));
	else if (g.kind == "maxQ") limit (f.maxQ, g.value, Fmt ("%.1f kPa", f.maxQ / 1000));
	else if (g.kind == "maxTemp") {
		if (f.maxTemp <= 0) { r.status = f.ended ? MET : HOLDING; r.value = "not measured"; } // (no heating without the damage model)
		else limit (f.maxTemp, g.value, Fmt ("%.0f K", f.maxTemp));
	} else if (g.kind == "stageLeft") {
		auto ev = f.at.find (g.at == "end" && f.ended ? "end" : g.at);
		auto show = [&](double dv, double fill) { return g.fuel ? Fmt ("%.0f %%", fill * 100) : Speed (dv); };
		if (ev != f.at.end()) {
			auto st = ev->second.find (g.stage);
			double dv = st != ev->second.end() ? st->second.first : 0, fill = st != ev->second.end() ? st->second.second : 0;
			r.status = (g.fuel ? fill : dv) >= g.value ? MET : FAILED;
			r.value = show (dv, fill);
		} else if (f.ended) { r.status = FAILED; r.value = "never reached " + EventName (g.at); }
		else {
			auto dv = f.dvLeft.find (g.stage);
			auto fl = f.fuelLeft.find (g.stage);
			r.status = PENDING;
			r.value = show (dv != f.dvLeft.end() ? dv->second : 0, fl != f.fuelLeft.end() ? fl->second : 0);
		}
	} else if (g.kind == "attached") {
		bool lost = f.partsLost.count (g.part) != 0;
		r.status = lost ? FAILED : f.ended ? MET : HOLDING;
		r.value = lost ? "lost" : "attached";
	} else if (g.kind == "duration") {
		r.status = f.t > g.value ? FAILED : f.ended ? MET : HOLDING;
		r.value = Duration (f.t) + (r.status == HOLDING ? " so far" : "");
	} else {
		r.status = f.ended ? FAILED : PENDING;
		r.value = "unknown kind";
	}
	return r;
}

void Latch (const std::vector<Goal> &goals, Facts &f)
{
	for (const Goal &g : goals) {
		if (!Latched (g) || f.reached.count (Key (g)) || f.carried.count (Key (g))) continue;
		if (Evaluate (g, f).status == MET) f.reached[Key (g)] = f.t;
	}
}

// [impl18] A goal's number in the player's units (km, %, g ...): its scale from the stored value, the
// format, the step a drag takes
Unit UnitOf (const Goal &g)
{
	Unit u;
	if (g.kind == "orbit" || g.kind == "highest") u = { 1e-3, "%.0f km", 1.0 };
	else if (g.kind == "land") u = { 1e-3, "%.1f km", 0.1 };
	else if (g.kind == "maxLoad") u = { 1.0, "%.1f g", 0.1 };
	else if (g.kind == "maxQ") u = { 1e-3, "%.0f kPa", 1.0 };
	else if (g.kind == "maxTemp") u = { 1.0, "%.0f K", 10.0 };
	else if (g.kind == "stageLeft") u = g.fuel ? Unit{ 100.0, "%.0f %%", 1.0 } : Unit{ 1.0, "%.0f m/s", 10.0 };
	else if (g.kind == "duration") u = { 1.0 / 60.0, "%.1f min", 0.5 };
	return u;
}

std::string Shown (const Goal &g)
{
	Unit u = UnitOf (g);
	char b[64];
	snprintf (b, sizeof (b), u.format, g.value * u.scale);
	return b;
}

} // namespace goals
} // namespace creator
