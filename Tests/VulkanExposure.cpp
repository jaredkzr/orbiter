// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The automatic exposure (OVP/VulkanClient/Exposure.h): what it is for a
// place's light, and how it is led there - the picture's meter only a trim by
// day, closed for a flame before the flame is seen, no overshoot, the same at
// any frame rate

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Exposure.h"

using namespace exposure;
using Catch::Approx;

static const double SUNLIT = 0.155;   // (a mean surface square to the Sun at 1 AU, scene units)

static Light At (double place, double asked, double dt = 1.0 / 60.0)
{
	Light l;
	l.place = place, l.asked = asked, l.metered = true, l.dt = dt;
	return l;
}

static void Settle (Automatic &a, const Light &l, const Style &s, double t = 20.0)
{
	for (double u = 0.0; u < t; u += l.dt) a.Step (l, s);
}

TEST_CASE ("The anchor follows the light", "[exposure]")
{
	Style s;
	CHECK (Anchor (SUNLIT, s) - Anchor (2.0 * SUNLIT, s) == Approx (1.0));
	CHECK (Anchor (0.0, s) == s.open);
	double last = -1e9;
	for (double l = 4.0; l > -40.0; l -= 0.25) {
		const double e = Anchor (std::exp2 (l), s);
		CHECK (e >= last);   // (never less open for less light)
		last = e;
	}
}

TEST_CASE ("By day the picture trims half a stop at most", "[exposure]")
{
	Style s;
	Automatic a, b;
	Settle (a, At (SUNLIT, -30.0), s), Settle (b, At (SUNLIT, 30.0), s);
	CHECK (b.Now () - a.Now () < 1.0);
	CHECK (a.Now () >= Anchor (SUNLIT, s) - 0.51);
	CHECK (b.Now () <= Anchor (SUNLIT, s) + 0.51);
	CHECK (a.Day () == Approx (1.0));
}

TEST_CASE ("Into the shadow: one way, without a jump", "[exposure]")
{
	Style s;
	Automatic a;
	const double lo = Anchor (SUNLIT, s), hi = Anchor (1e-6, s);
	Settle (a, At (SUNLIT, lo), s);
	double last = a.Now (), t = 0.0, most = 0.0;
	for (int i = 0; i < 180; i++) {
		const double e = a.Step (At (1e-6, hi), s);
		CHECK (e >= last - 1e-6);
		CHECK (e <= hi + 0.05);
		most = std::max (most, e - last);
		if (e < hi - 0.5) t += 1.0 / 60.0;
		last = e;
	}
	CHECK (t > 0.4);
	CHECK (t < 1.6);
	CHECK (most <= 45.0 / 60.0);
}

TEST_CASE ("A flame by night: closed before its light is shown", "[exposure]")
{
	Style s;
	Automatic a;
	Light l = At (0.0, s.open);
	Settle (a, l, s);
	l.flames = SUNLIT;
	double before = a.Now (), at = Anchor (SUNLIT, s);
	for (double t = l.dt; t < 0.45; t += l.dt) {
		const double e = a.Step (l, s);
		CHECK (e <= before + 1e-6);   // (nor opened again, though the meter lags)
		// (what the flame lights is never shown over a stop and a half brighter than it will be)
		CHECK (std::log2 (PlumeLit (t)) + e <= at + 1.5);
		before = e;
	}
	CHECK (a.Closed () > 0.99);
}

TEST_CASE ("The same at any frame rate", "[exposure]")
{
	Style s;
	double e[3];
	const double dt[3] = { 1.0 / 30.0, 1.0 / 60.0, 1.0 / 120.0 };
	for (int k = 0; k < 3; k++) {
		Automatic a;
		Settle (a, At (SUNLIT, 0.0, dt[k]), s);
		for (int i = 0; i < (int)std::lround (0.5 / dt[k]); i++) a.Step (At (1e-6, 0.0, dt[k]), s);
		e[k] = a.Now ();
	}
	CHECK (e[0] == Approx (e[2]).margin (0.3));
	CHECK (e[1] == Approx (e[2]).margin (0.3));
}

TEST_CASE ("A cut, a pause, a black hole", "[exposure]")
{
	Style s;
	Automatic a;
	Settle (a, At (1e-6, 0.0), s);
	Light l = At (SUNLIT, Anchor (SUNLIT, s));
	l.cut = true;
	for (int i = 0; i < 12; i++) a.Step (l, s);
	CHECK (a.Now () == Approx (Anchor (SUNLIT, s)).margin (0.05));
	l.cut = false, l.dt = 0.0;
	const double held = a.Now ();
	l.place = 1e-6;
	a.Step (l, s);
	CHECK (a.Now () == Approx (held));
	l.hole = true, l.asked = -14.0, l.dt = 1.0 / 60.0;
	Settle (a, l, s);
	CHECK (a.Now () == Approx (-14.0).margin (0.01));
}
