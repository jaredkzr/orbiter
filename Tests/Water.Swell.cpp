// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The sea's swell (Src/Orbiter/SeaSwell.cpp): the Pierson-Moskowitz sea of
// the wind (significant height and peak period), the discretised variance
// as measured over the surface, determinism, continuity across the anchor
// cells' borders, slopes and the water's velocity consistent with the
// height (finite differences in space and time).

#include "SeaSwell.h"
#include "SeaShelter.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

using namespace sea;
using Catch::Matchers::WithinRel;
using Catch::Matchers::WithinAbs;

namespace {
	const double PI = 3.14159265358979323846;
	const double R = 6.371e6;
	Vector Unit (double latDeg, double lngDeg)
	{
		double la = latDeg * PI / 180.0, lo = lngDeg * PI / 180.0;
		return Vector (cos (la) * cos (lo), sin (la), cos (la) * sin (lo));
	}
	// a point d metres east and n metres north of (lat, lng)
	Vector Offset (double latDeg, double lngDeg, double e, double n)
	{
		return Unit (latDeg + n / R * 180.0 / PI, lngDeg + e / (R * cos (latDeg * PI / 180.0)) * 180.0 / PI);
	}
	Swell Make (double wind, uint32_t seed = 7)
	{
		SwellParams p;
		p.wind = wind, p.bearing = 0.6, p.g = 9.81, p.radius = R, p.seed = seed, p.lambdaMin = 4.0;
		Swell s;
		s.Setup (p);
		return s;
	}
}

TEST_CASE ("The swell's sea follows Pierson-Moskowitz", "[Water.Swell]")
{
	for (double U : { 5.0, 7.0, 12.0, 20.0 }) {
		Swell s = Make (U);
		REQUIRE_FALSE (s.Calm ());
		double U195 = 1.06 * U;
		CHECK_THAT (s.HsFull (), WithinRel (0.209 * U195 * U195 / 9.81, 0.02));
		CHECK_THAT (s.Tp (), WithinRel (2.0 * PI * U195 / (0.877 * 9.81), 0.01));
		// (the band down to 4 m holds nearly all of it)
		CHECK (s.Hs () <= s.HsFull ());
		CHECK (s.Hs () > 0.93 * s.HsFull ());
		CHECK (s.CrestMax () > s.Hs ());
	}
	CHECK (Make (0.5).Calm ());   // (glassy)
	CHECK (Make (1.5).Hs () < 0.02); // (nearly all waves shorter than 4 m)
}

TEST_CASE ("The surface's variance is the spectrum's", "[Water.Swell]")
{
	Swell s = Make (8.0);
	// many points over a few cells and times
	double sum = 0.0, sum2 = 0.0;
	int n = 0;
	for (int i = 0; i < 400; i++)
		for (int j = 0; j < 10; j++) {
			Vector u = Offset (20.0 + 0.013 * j, -40.0 + 0.0137 * i, 0.0, 0.0);
			double h = s.Height (u, 1000.0 + 37.0 * j);
			sum += h, sum2 += h * h, n++;
		}
	double mean = sum / n, sd = sqrt (sum2 / n - mean * mean);
	CHECK (fabs (mean) < 0.05 * s.Hs ());
	CHECK_THAT (4.0 * sd, WithinRel (s.Hs (), 0.08));
}

TEST_CASE ("The swell is deterministic and seeded", "[Water.Swell]")
{
	Swell a = Make (7.0, 11), b = Make (7.0, 11), c = Make (7.0, 12);
	Vector u = Unit (28.0, -70.0);
	SwellSample sa, sb, sc;
	a.Sample (u, 7.25e8, -1.0, sa);
	b.Sample (u, 7.25e8, -1.0, sb);
	c.Sample (u, 7.25e8, -1.0, sc);
	CHECK (sa.h == sb.h);
	CHECK (sa.vel.x == sb.vel.x);
	CHECK (sa.h != sc.h);
}

TEST_CASE ("No seam at the anchor cells' borders", "[Water.Swell]")
{
	Swell s = Make (10.0);
	// along a line of latitude through several cells' borders (and a row border), small steps:
	// the height changes no more than its slope allows
	double t = 5.0e7;
	for (double lat : { 0.0, 27.5, 28.0, 63.0 }) {
		double prev, maxJump = 0.0;
		const double step = 0.5; // [m]
		// fine steps across a border: lng -71.0 is a column border of the 1 deg rows at low latitude
		for (double lng0 : { -71.0 }) {
			prev = s.Height (Offset (lat, lng0, -600.0, 0.0), t);
			for (int i = 1; i <= 2400; i++) {
				double h = s.Height (Offset (lat, lng0, -600.0 + i * step, 0.0), t);
				maxJump = std::max (maxJump, fabs (h - prev));
				prev = h;
			}
		}
		// (slopes stay below ~0.5: 0.25 m per 0.5 m step is a jump)
		CHECK (maxJump < 0.25);
	}
}

TEST_CASE ("Slopes and velocities agree with the height", "[Water.Swell]")
{
	Swell s = Make (9.0);
	const double t = 3.3e6, d = 0.01, dt = 1e-3;
	for (int k = 0; k < 20; k++) {
		double lat = 10.0 + 3.1 * k, lng = -50.0 + 2.7 * k;
		SwellSample c;
		s.Sample (Offset (lat, lng, 0.0, 0.0), t, 0.0, c);
		double he = s.Height (Offset (lat, lng, d, 0.0), t) - s.Height (Offset (lat, lng, -d, 0.0), t);
		double hn = s.Height (Offset (lat, lng, 0.0, d), t) - s.Height (Offset (lat, lng, 0.0, -d), t);
		CHECK_THAT (c.sx, WithinAbs (he / (2.0 * d), 2e-3));
		CHECK_THAT (c.sz, WithinAbs (hn / (2.0 * d), 2e-3));
		// (the surface rises with the water's vertical velocity there)
		double ht = (s.Height (Offset (lat, lng, 0.0, 0.0), t + dt) - s.Height (Offset (lat, lng, 0.0, 0.0), t - dt)) / (2.0 * dt);
		CHECK_THAT (c.vel.y, WithinAbs (ht, 2e-3));
		// (deeper: slower)
		SwellSample deep;
		s.Sample (Offset (lat, lng, 0.0, 0.0), t, -30.0, deep);
		CHECK (deep.vel.length () < c.vel.length () + 1e-9);
	}
}

TEST_CASE ("The components about a point give the surface near it", "[Water.Swell]")
{
	Swell s = Make (9.0);
	const double t = 7.3e8;
	for (double lat : { 12.3, 41.7 }) {
		Vector u = Unit (lat, -63.2);
		std::vector<Swell::Comp2> c;
		s.Components (u, t, c);
		REQUIRE (!c.empty ());
		for (double e : { 0.0, 37.0, -820.0 })
			for (double n : { 0.0, 410.0, -1530.0 }) {
				double h = 0.0;
				for (const Swell::Comp2 &k : c) h += k.a * cos (k.k * (k.dx * e + k.dz * n) + k.phase);
				// (the tangent plane over a km or two: within a centimetre or so)
				CHECK_THAT (h, WithinAbs (s.Height (Offset (lat, -63.2, e, n), t), 0.03));
			}
	}
}

TEST_CASE ("A grid of samples as plane waves is the samples'", "[Water.Swell]")
{
	// (SampleGrid, the physics' grid about a body in the water: on cell
	// borders, where two to four cells blend, and inside a cell; grids of a
	// few metres to a kilometre)
	for (double U : { 7.0, 15.0 }) {
		Swell s = Make (U);
		const double t = 4.1e8 + 12.7 * U;
		struct Place { double lat, lng, ds; int n; } places[] = {
			{ 28.0, -70.0, 0.5, 17 },  // (a corner of four cells)
			{ 28.03, -70.4, 2.1, 17 },  // (a row border)
			{ 12.55, -63.2, 0.9, 9 },  // (inside a cell)
			{ 41.7, 151.0, 3.7, 17 },
			{ -33.0, 18.0, 60.0, 17 },  // (a kilometre wide)
		};
		for (const Place &pl : places) {
			double la = pl.lat * PI / 180.0, lo = pl.lng * PI / 180.0;
			Vector up (cos (la) * cos (lo), sin (la), cos (la) * sin (lo));
			Vector e (-sin (lo), 0.0, cos (lo)), nn (-sin (la) * cos (lo), cos (la), -sin (la) * sin (lo));
			Vector O (up * (R + 0.3));
			const int n = pl.n;
			double x0 = -0.5 * pl.ds * (n - 1) + 1.3, z0 = -0.5 * pl.ds * (n - 1) - 0.7;
			std::vector<double> h ((size_t)n * n);
			std::vector<Vector> vel ((size_t)n * n);
			s.SampleGrid (O, e, nn, x0, z0, pl.ds, n, t, h.data (), vel.data ());
			double dh = 0.0, dv = 0.0;
			for (int j = 0; j < n; j++)
				for (int i = 0; i < n; i++) {
					SwellSample ss;
					s.Sample ((O + e * (x0 + i * pl.ds) + nn * (z0 + j * pl.ds)).unit (), t, 0.0, ss);
					dh = std::max (dh, fabs (ss.h - h[(size_t)j * n + i]));
					dv = std::max (dv, (ss.vel - vel[(size_t)j * n + i]).length ());
				}
			INFO ("U " << U << " lat " << pl.lat << " lng " << pl.lng << ": dh " << dh << " dv " << dv);
			// (to rounding: 1e-6 m and m/s; a kilometre wide, the curvature's
			// second order: 1e-5)
			const double tol = pl.ds * (n - 1) > 200.0 ? 1e-5 : 1e-6;
			CHECK (dh < tol);
			CHECK (dv < tol);
		}
	}
}

// ---- sheltered water (SeaShelter.h) ------------------------------------

namespace {
	// a coast along longitude 0 (land to the west) with a lagoon behind a
	// barrier 1 km wide, 5 km wide itself, from 20 S to 20 N, and a pond of 300 m
	// (2 cells); x: metres east of the shore, y: north of the equator
	bool Land (double x, double y)
	{
		if (hypot (x + 20e3, y - 3e3) < 200.0) return false; // (the pond)
		if (x > -6e3 && x < -1e3 && fabs (y) < 2.0e6) return false; // (the lagoon)
		return x < 0.0;
	}
	Shelter MakeShelter (int *loads = nullptr)
	{
		return Shelter (R, [loads](int lvl, int ilat, int ilng, uint8_t *land) {
			if (loads) ++*loads;
			double nr = (double)(Shelter::N << (lvl - 4));
			for (int j = 0; j < Shelter::N; j++)
				for (int i = 0; i < Shelter::N; i++) {
					double lat = PI / 2.0 - ((double)ilat * Shelter::N + j + 0.5) / nr * PI, lng = -PI + ((double)ilng * Shelter::N + i + 0.5) / nr * PI;
					land[j * Shelter::N + i] = Land (lng * R * cos (lat), lat * R);
				}
			return true;
		});
	}
}

TEST_CASE ("The open sea is open, lagoons and ponds are sheltered", "[Water.Swell]")
{
	Shelter s = MakeShelter ();
	auto at = [&](double x, double y) { return s.At (y / R, x / R); };
	CHECK (at (30e3, 0.0) == 1.0);
	CHECK (at (400.0, 0.0) > 0.95);     // (off a straight beach)
	CHECK (at (400.0, 9e3) > 0.95);
	CHECK (at (-3.5e3, 0.0) < 0.3);     // (the lagoon)
	CHECK (at (-3.5e3, 0.0) > 0.03);
	CHECK (at (-20e3, 3e3) < 0.05);     // (the pond)
	CHECK (at (-100e3, 0.0) == 0.0);    // (far inland)
	// no step where two blocks meet (a tile's border at longitude 0 and on the equator)
	for (double y : { -300.0, -100.0, 100.0, 300.0 }) CHECK_THAT (at (20e3, y), WithinAbs (at (20e3, y + 150.0), 0.02));
	for (double y : { -400.0, -150.0, 0.0, 150.0 }) CHECK_THAT (at (-3.5e3, y), WithinAbs (at (-3.5e3, y + 150.0), 0.03));
}

TEST_CASE ("The shelter's map is the shelter at the points", "[Water.Swell]")
{
	int loads = 0;
	Shelter s = MakeShelter (&loads);
	const int nr = Shelter::Rows (0), n = 64;
	std::vector<uint16_t> m ((size_t)n * n);
	REQUIRE (s.Map (0, nr / 2 - 32, nr - 40, n, m.data (), true)); // (across four blocks)
	int l0 = loads;
	for (int j : { 0, 31, 32, 63 })
		for (int i : { 0, 39, 40, 63 }) {
			double lat = PI / 2.0 - (nr / 2 - 32 + j + 0.5) / nr * PI, lng = -PI + (nr - 40 + i + 0.5) / nr * PI;
			CHECK_THAT (s.At (lat, lng), WithinAbs (m[(size_t)j * n + i] / 65535.0, 1e-4));
		}
	CHECK (loads == l0); // (kept)
	// in the background: not there at first, the same later
	Shelter b = MakeShelter ();
	std::vector<uint16_t> mb ((size_t)n * n, 7);
	bool ready = b.Map (0, nr / 2 - 32, nr - 40, n, mb.data (), false);
	CHECK_FALSE (ready);
	CHECK (mb[0] == 7);
	REQUIRE (b.Map (0, nr / 2 - 32, nr - 40, n, mb.data (), true));
	CHECK (m == mb);
}

TEST_CASE ("The swell of a share s is s high, its long waves gone first", "[Water.Swell]")
{
	Swell w = Make (8.0);
	const double wp = 2.0 * PI / w.Tp ();
	CHECK (ShelterQ (1.0, wp, 9.81) == 0.0);
	double open = 0.0;
	for (double s : { 1.0, 0.6, 0.35 }) {
		const double Q = ShelterQ (s, wp, 9.81);
		double sum2 = 0.0;
		int n = 0;
		for (int i = 0; i < 300; i++)
			for (int j = 0; j < 8; j++) {
				double h = w.Height (Offset (20.0 + 0.013 * j, -40.0 + 0.0137 * i, 0.0, 0.0), 1000.0 + 37.0 * j, Q);
				sum2 += h * h, n++;
			}
		double sd = sqrt (sum2 / n);
		if (s == 1.0) open = sd;
		// (a little less: the waves below 4 m are not the swell's)
		else CHECK_THAT (sd / open, WithinRel (s, 0.2));
	}
	// a pond: still
	double top = 0.0;
	for (int i = 0; i < 200; i++) top = std::max (top, fabs (w.Height (Offset (20.0, -40.0, 3.0 * i, 0.0), 500.0, ShelterQ (0.03, wp, 9.81))));
	CHECK (top < 0.01);
	// the grid's as the samples', and the components with the formula the client has
	const double Q = ShelterQ (0.5, wp, 9.81), t = 7.3e8;
	Vector O (Unit (12.3, -63.2) * R);
	double slat = sin (12.3 * PI / 180.0), clat = cos (12.3 * PI / 180.0), slng = sin (-63.2 * PI / 180.0), clng = cos (-63.2 * PI / 180.0);
	Vector e (-slng, 0.0, clng), nn (-slat * clng, clat, -slat * slng);
	std::vector<double> h (25);
	std::vector<Vector> v (25);
	w.SampleGrid (O, e, nn, -10.0, -10.0, 5.0, 5, t, h.data (), v.data (), Q);
	std::vector<Swell::Comp2> c;
	w.Components (Unit (12.3, -63.2), t, c);
	for (int j = 0; j < 5; j++)
		for (int i = 0; i < 5; i++) {
			double x = -10.0 + 5.0 * i, z = -10.0 + 5.0 * j, hc = 0.0;
			CHECK_THAT (h[j * 5 + i], WithinAbs (w.Height ((O + e * x + nn * z).unit (), t, Q), 1e-6));
			for (const Swell::Comp2 &k : c) hc += k.a * exp (-Q / (k.k * k.k)) * cos (k.k * (k.dx * x + k.dz * z) + k.phase);
			CHECK_THAT (hc, WithinAbs (h[j * 5 + i], 0.01));
		}
}
