// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "HeatPoints.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace heatpoints {

namespace {
	const double KSG = 1.7415e-4;     // [kg^0.5 m^-1] Sutton-Graves (air)
	const double EPS = 0.85 * 5.670374e-8;
	const double SPACE = 250.0;       // [K] what the skin radiates to in space: the sun, a planet, the dark, together
	const double STILL = 8.0;         // [W/(m^2 K)] still air at sea level
	const double CP2 = 2010.0;        // [J/(kg K)] twice the air's heat capacity
}

double Share (double c, double radius)
{
	// (facing it: Newtonian; along it: a boundary layer's; behind it: the wake's)
	const double f = c > 0.0 ? 0.10 + 0.90 * std::pow (c, 1.3) : 0.02 + 0.08 * (1.0 + c) * (1.0 + c);
	return f / std::sqrt (std::max (radius, 0.05));
}

void Points::Set (const std::vector<Point> &p)
{
	pt = p;
	st.assign (pt.size (), State ());
	for (Point &q : pt) if (q.normal.length () > 0.0) q.normal = q.normal / q.normal.length ();
	if (!saved.empty ()) { const std::string s = saved; saved.clear (); Read (s); }
}

int Points::Step (double dt, const Flow &f, const std::function<bool (const std::string&)> &lost, bool burns)
{
	const bool air = f.rho > 0.0 && f.speed > 1.0;
	const double q = air ? KSG * std::sqrt (f.rho) * f.speed * f.speed * f.speed : 0.0;
	const double Tair = f.atmTemp + 0.85 * f.speed * f.speed / CP2; // (brought to rest at the skin: it heats nothing hotter)
	const double thick = std::min (f.rho / 1.2, 1.0), Taround = f.atmTemp > 0.0 ? SPACE + (f.atmTemp - SPACE) * std::min (f.rho * 1e3, 1.0) : SPACE;
	int worst = -1;
	for (size_t i = 0; i < pt.size (); i++) {
		const Point &p = pt[i];
		State &s = st[i];
		s.lost = std::any_of (p.on.begin (), p.on.end (), lost);
		s.exposed = p.behind.empty () || s.open || std::any_of (p.behind.begin (), p.behind.end (), [&](const std::string &n) {
			for (size_t k = 0; k < pt.size (); k++) if (pt[k].name == n) return st[k].burnt || st[k].lost;
			return lost (n);
		});
		if (s.lost) continue;
		const double share = s.exposed && air ? Share (dotp (p.normal, f.dir), p.radius) : 0.0;
		const double k = air ? share * q / std::max (Tair, 1.0) : 0.0, still = s.exposed ? STILL * thick : 0.0;
		auto step = [&](double h) {
			const double T = s.temp, out = EPS * T * T * T;
			const double in = k * (Tair - T) + still * (f.atmTemp - T) + EPS * std::pow (Taround, 4.0) - out * T;
			s.temp = std::max (T + h * in / p.skin / (1.0 + h * (k + still + 4.0 * out) / p.skin), 3.0);
		};
		if (s.temp <= 0.0) {          // (the first step: as if it had flown so for some time, but not so that it burns at once)
			s.temp = Taround;
			for (int n = 0; n < 60; n++) step (30.0);
			s.temp = std::min (s.temp, 0.9 * p.maxTemp);
		} else if (dt > 0.0) step (dt);
		if (burns && !s.burnt && s.temp > p.maxTemp && (worst < 0 || s.temp / p.maxTemp > st[worst].temp / pt[worst].maxTemp)) worst = (int)i;
	}
	if (worst >= 0) st[worst].burnt = true;
	return worst;
}

double Points::Fraction () const
{
	double w = 0.0;
	for (size_t i = 0; i < pt.size (); i++) if (!st[i].lost && !st[i].burnt) w = std::max (w, st[i].temp / pt[i].maxTemp);
	return w;
}

std::string Points::Text () const
{
	std::ostringstream os;
	os << pt.size ();
	for (const State &s : st) os << ' ' << (s.burnt ? "-" : "") << (int)(s.temp + 0.5);
	return os.str ();
}

void Points::Read (const std::string &text)
{
	if (pt.empty ()) { saved = text; return; }
	std::istringstream is (text);
	size_t n = 0;
	if (!(is >> n) || n != pt.size ()) return; // (another set of points: they start anew)
	double T;
	for (size_t i = 0; i < n && is >> T; i++) st[i].temp = std::fabs (T), st[i].burnt = T < 0.0;
}

}
