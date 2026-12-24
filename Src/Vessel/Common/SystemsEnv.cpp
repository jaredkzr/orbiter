// Ship systems host helpers (no Orbiter): step-averaged sunlight, thrust demand.
#include "SystemsEnv.h"
#include <algorithm>
#include <cmath>

namespace sysenv {
namespace {
V3 Add (V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 Mul (V3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double Dot (V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Cross (V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double Len (V3 a) { return std::sqrt(Dot(a, a)); }
V3 Unit (V3 a) { double l = Len(a); return l > 0 ? Mul(a, 1 / l) : V3{}; }
const double kPi = 3.14159265358979323846;
}

int SamplesFor (double dt)
{
	if (!(dt > 0) || !std::isfinite(dt)) return 1;
	return (int)std::clamp(std::ceil(dt / 30.0), 1.0, 256.0);
}

StepSunResult StepSun (const V3 &r, const V3 &v, double mu, double R, const V3 &sunDir, double dt)
{
	const int n = SamplesFor(dt);
	const V3 s = Unit(sunDir);
	const double rl = Len(r);
	// osculating ellipse (bound orbits with e < 0.99); otherwise a straight line
	const V3 h = Cross(r, v);
	const double hl = Len(h);
	const double a = (rl > 0 && mu > 0) ? 1 / (2 / rl - Dot(v, v) / mu) : -1;
	V3 ev = (mu > 0 && rl > 0) ? Add(Mul(Cross(v, h), 1 / mu), Mul(r, -1 / rl)) : V3{};
	const double e = Len(ev);
	const bool kepler = a > 0 && e < 0.99 && hl > 0 && std::isfinite(a);
	V3 P{}, Q{};
	double M0 = 0, nmot = 0, b = 0;
	if (kepler) {
		P = e > 1e-9 ? Mul(ev, 1 / e) : Unit(r);
		Q = Unit(Cross(h, P));
		double nu = std::atan2(Dot(Q, r), Dot(P, r));
		double E0 = 2 * std::atan(std::sqrt((1 - e) / (1 + e)) * std::tan(nu / 2));
		M0 = E0 - e * std::sin(E0);
		nmot = std::sqrt(mu / (a * a * a));
		b = a * std::sqrt(1 - e * e);
	}
	auto at = [&](double t) {
		if (!kepler) return Add(r, Mul(v, t));
		double M = M0 + nmot * t, E = M;
		for (int i = 0; i < 30; i++) {
			double d = (E - e * std::sin(E) - M) / (1 - e * std::cos(E));
			E -= d;
			if (std::fabs(d) < 1e-13) break;
		}
		return Add(Mul(P, a * (std::cos(E) - e)), Mul(Q, b * std::sin(E)));
	};

	StepSunResult out;
	double lit = 0, ir = 0;
	V3 dir{};
	for (int i = 0; i < n; i++) {
		double t = n == 1 ? 0.0 : dt * (i + 0.5) / n; // one sample: the step's start (instantaneous)
		V3 p = at(t);
		double pl = Len(p);
		double along = Dot(p, s);
		double across = Len(Add(p, Mul(s, -along)));
		lit += (along < 0 && across < R) ? 0.0 : 1.0;
		dir = Add(dir, Mul(Unit(p), -1));
		ir += pl > 0 ? std::min(1.0, (R / pl) * (R / pl)) : 1.0;
	}
	out.sunlit = lit / n;
	out.toPlanet = Unit(dir);
	out.irScale = ir / n;
	(void)kPi;
	return out;
}

double ThrustDemand (double mainLevel, double mainThrust, double hoverLevel, double hoverThrust,
	double retroLevel, double retroThrust, double share)
{
	if (!(mainThrust > 0)) return 0;
	auto lv = [](double l) { return std::isfinite(l) ? std::clamp(l, 0.0, 1.0) : 0.0; };
	double flow = lv(mainLevel) * mainThrust + share * (lv(hoverLevel) * hoverThrust + lv(retroLevel) * retroThrust);
	return std::clamp(flow / mainThrust, 0.0, 1.0);
}

} // namespace sysenv
