// Ship systems host helpers: step-averaged sunlight at warp, thrust demand.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "SystemsEnv.h"
#include <cmath>

using namespace sysenv;
using Catch::Approx;

namespace {
const double kMu = 3.986004418e14, kR = 6371000, kPi = 3.14159265358979323846;
struct Orbit { V3 r, v; double T; };
Orbit Circular (double alt, double incl) // in the sun's plane at incl 0 (sun along +x)
{
	double r = kR + alt, s = std::sqrt(kMu / r);
	return {{r, 0, 0}, {0, s * std::cos(incl), s * std::sin(incl)}, 2 * kPi * std::sqrt(r * r * r / kMu)};
}
}

TEST_CASE("one long step sees the orbit's shadow fraction", "[systems][host]")
{
	Orbit o = Circular(400000, 0);
	double want = 1 - std::asin(kR / (kR + 400000)) / kPi; // shadow arc 2 asin(R/r)
	auto s = StepSun(o.r, o.v, kMu, kR, {1, 0, 0}, o.T);
	CHECK(s.sunlit == Approx(want).margin(0.01));
	CHECK(s.irScale == Approx(std::pow(kR / (kR + 400000), 2)).epsilon(1e-6));
	// the same from 1 s steps through the orbit
	double lit = 0; int n = 0;
	V3 r = o.r, v = o.v;
	for (double t = 0; t < o.T; t += 1, n++) {
		double ang = 2 * kPi * t / o.T, rr = kR + 400000, sp = std::sqrt(kMu / rr);
		r = {rr * std::cos(ang), rr * std::sin(ang), 0};
		v = {-sp * std::sin(ang), sp * std::cos(ang), 0};
		lit += StepSun(r, v, kMu, kR, {1, 0, 0}, 1).sunlit;
	}
	CHECK(lit / n == Approx(want).margin(0.002));
}

TEST_CASE("an orbit facing the sun is never in shadow", "[systems][host]")
{
	// orbit plane perpendicular to the sun line (beta 90 deg)
	double r = kR + 400000, s = std::sqrt(kMu / r);
	auto res = StepSun({0, r, 0}, {0, 0, s}, kMu, kR, {1, 0, 0}, 6000);
	CHECK(res.sunlit == 1);
}

TEST_CASE("a short step is the instantaneous value", "[systems][host]")
{
	CHECK(SamplesFor(10) == 1);
	CHECK(SamplesFor(60) == 2);
	CHECK(SamplesFor(1e6) == 256);
	Orbit o = Circular(400000, 0);
	auto lit = StepSun(o.r, o.v, kMu, kR, {1, 0, 0}, 10);    // on the sun side
	auto dark = StepSun(Orbit{{-o.r.x, 0, 0}, {0, -o.v.y, 0}, 0}.r, {0, -o.v.y, 0}, kMu, kR, {1, 0, 0}, 10);
	CHECK(lit.sunlit == 1);
	CHECK(dark.sunlit == 0);
	CHECK(lit.toPlanet.x == Approx(-1));
}

TEST_CASE("an escape trajectory is propagated as a straight line", "[systems][host]")
{
	double r = kR + 400000, ve = std::sqrt(2 * kMu / r) * 1.5;
	auto res = StepSun({-r, 0, 0}, {0, ve, 0}, kMu, kR, {1, 0, 0}, 600);
	CHECK(std::isfinite(res.sunlit));
	CHECK(res.sunlit >= 0);
	CHECK(res.sunlit <= 1);
}

TEST_CASE("reactor thrust demand from the throttles", "[systems][host]")
{
	const double Fm = 160e3, Fh = 180e3, Fr = 34e3;
	CHECK(ThrustDemand(1, Fm, 0, Fh, 0, Fr, 0.5) == Approx(1));
	CHECK(ThrustDemand(0.25, Fm, 0, Fh, 0, Fr, 0.5) == Approx(0.25));
	CHECK(ThrustDemand(0, Fm, 0.5, Fh, 0, Fr, 0.5) == Approx(0.5 * 0.5 * Fh / Fm));
	CHECK(ThrustDemand(0, Fm, 0, Fh, 1, Fr, 0.5) == Approx(0.5 * Fr / Fm));
	CHECK(ThrustDemand(1, Fm, 1, Fh, 0, Fr, 0.5) == 1);
	CHECK(ThrustDemand(-1, Fm, NAN, Fh, 2, Fr, 0.5) == Approx(0.5 * Fr / Fm));
	CHECK(ThrustDemand(1, 0, 1, Fh, 1, Fr, 0.5) == 0);
}
