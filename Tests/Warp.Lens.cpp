// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The light bent by a warp field (WarpLens.h, warplens.glsl): the tracer, the table the sky is drawn from
// and the place a marker is put, against the metric's equations in double precision and fine steps.

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include "WarpLens.h"

using namespace warplens::gl;

namespace {
	const double PI_ = 3.14159265358979, DEG_ = 180.0 / PI_;

	struct V {
		double x, y, z;
		V operator+ (const V &b) const { return { x + b.x, y + b.y, z + b.z }; }
		V operator- (const V &b) const { return { x - b.x, y - b.y, z - b.z }; }
		V operator* (double a) const { return { a * x, a * y, a * z }; }
		double dot (const V &b) const { return x * b.x + y * b.y + z * b.z; }
		double len () const { return std::sqrt (dot (*this)); }
		V unit () const { return *this * (1.0 / len ()); }
	};
	struct State { V x, n; double l; };
	State Plus (const State &a, const State &b, double h) { return { a.x + b.x * h, a.n + b.n * h, a.l + b.l * h }; }

	// d/ds of a ray into the past: the metric's equations, the wall a quintic between 12 and 18
	State Rate (const State &a, double v)
	{
		const double r = a.x.len (), t = std::min (std::max ((r - 12.0) / 6.0, 0.0), 1.0);
		const double w = v * (10.0 * std::pow (t, 3) - 15.0 * std::pow (t, 4) + 6.0 * std::pow (t, 5));
		const double dw = v * (30.0 * t * t - 60.0 * std::pow (t, 3) + 30.0 * std::pow (t, 4)) / 6.0;
		const V g = a.x * (dw / std::max (r, 1e-9));
		const double h = g.dot (a.n);
		return { a.n + V{ 0, 0, w }, (a.n * h - g) * a.n.z, a.n.z * h };
	}

	// where the light seen from p in direction n comes from; L. false: nowhere
	bool Reference (V p, V n, double v, V &from, double &L)
	{
		const V u = n + V{ 0, 0, v };
		if (p.len () > 18.0) {
			const double b = p.dot (u), c = b * b - u.dot (u) * (p.dot (p) - 324.0);
			if (b >= 0.0 || c <= 0.0) { from = n, L = 0.0; return true; }
			p = p + u * ((-b - std::sqrt (c)) / u.dot (u));
		}
		State a{ p, n, 0.0 };
		for (int i = 0; i < 400000; i++) {
			const State k1 = Rate (a, v);
			if (a.x.len () >= 18.0 - 1e-9 && a.x.dot (k1.x) > 0.0) { from = a.n, L = a.l; return true; }
			const double h = 0.03 / std::max ({ 1.0, k1.x.len (), 5.0 * k1.n.len (), 4.0 * std::fabs (k1.l) });
			const State k2 = Rate (Plus (a, k1, 0.5 * h), v), k3 = Rate (Plus (a, k2, 0.5 * h), v), k4 = Rate (Plus (a, k3, h), v);
			a = Plus (Plus (Plus (Plus (a, k1, h / 6.0), k2, h / 3.0), k3, h / 3.0), k4, h / 6.0);
			a.n = a.n.unit ();
			if (a.l < -18.0) return false;
		}
		return false;
	}

	// as warpframe.glsl's WfSource reads the table
	const int NT = 256, NP = 128;
	struct Table {
		WlView w;
		std::vector<vec4> d;
		explicit Table (const WlView &view): w (view), d (NT * NP)
		{
			for (int j = 0; j < NP; j++) for (int i = 0; i < NT; i++) d[j * NT + i] = WlEntry (w, (float)i / (NT - 1), (float)PI_ * j / (NP - 1));
		}
		vec4 Source (const V &n) const
		{
			const vec3 v (n.x, n.y, n.z), e2 = cross (w.pole, w.e1), c = WlCoord (w, v);
			if (c.x >= 1.0f) return vec4 (n.x, n.y, n.z, -1000.0);
			double x = c.x * (NT - 1), p = c.y * (NP - 1);
			const int i = std::min ((int)x, NT - 2), j = std::min ((int)p, NP - 2);
			x -= i, p -= j;
			auto at = [&] (int q, int r) { return d[r * NT + q]; };
			auto mix = [&] (float vec4::*m) { return (at (i, j).*m * (1 - x) + at (i + 1, j).*m * x) * (1 - p) + (at (i, j + 1).*m * (1 - x) + at (i + 1, j + 1).*m * x) * p; };
			const vec3 s = normalize (v + w.e1 * mix (&vec4::x) + e2 * (mix (&vec4::y) * c.z) + w.pole * mix (&vec4::z));
			return vec4 (s.x, s.y, s.z, mix (&vec4::w));
		}
	};

	V Dir (int i, int n) { const double z = 1.0 - 2.0 * (i + 0.5) / n, r = std::sqrt (1.0 - z * z), p = 2.39996323 * i; return { r * std::cos (p), r * std::sin (p), z }; }

	struct Case { const char *name; vec3 cam; double v; bool seat; double tol, table; };
	// (tol: a ray's error; table: that of the table's interpolation, the median - a fold has none to speak of) [rad]
	const Case CASES[] = {
		{ "outside, at rest",      vec3 (20, 15, -57), warplens::SpeedOutside (1, 0),   false, 2e-4, 1e-3 },
		{ "outside, half up",      vec3 (20, 15, -57), warplens::SpeedOutside (.5, 0),  false, 2e-4, 1e-3 },
		{ "outside, at speed",     vec3 (-30, 8, 50),  warplens::SpeedOutside (1, 100), false, 1e-3, 1e-3 },
		{ "far away",              vec3 (500, 90, 800), 0.77,                           false, 1e-3, 1e-3 },
		{ "in the wall",           vec3 (-5, 10, 9),   0.77,                            false, 1e-3, 2e-3 },
		{ "in the flat space",     vec3 (2, 3, -8),    0.77,                            false, 1e-3, 2e-3 },
		{ "just within the wall",  vec3 (0, 0, 17.9 / (1 - 0.385)), 0.385,              false, 1e-3, 1e-3 },
		{ "the seat, half up",     vec3 (),            warplens::SpeedSeat (.5, 0),     true,  1e-3, 2e-3 },
		{ "the seat, near 1 c",    vec3 (),            1.01,                            true,  2e-3, 2e-3 },
		{ "the seat, at rest",     vec3 (),            warplens::SpeedSeat (1, 0),      true,  2e-3, 2e-3 },
		{ "the seat, 0.056 c",     vec3 (),            warplens::SpeedSeat (1, 0.056),  true,  2e-3, 3e-3 },
		{ "the seat, 10 c",        vec3 (),            warplens::SpeedSeat (1, 10),     true,  5e-3, 1e-2 },
		{ "the seat, 100 c",       vec3 (),            warplens::SpeedSeat (1, 100),    true,  1e-2, 2e-2 },
	};
}

TEST_CASE("The speeds the sky is drawn for", "[Warp]")
{
	CHECK(warplens::SpeedOutside (0, 50) == 0.0);
	CHECK(warplens::SpeedOutside (1, 0) == Catch::Approx (0.385));
	CHECK(warplens::SpeedOutside (1, 100) == Catch::Approx (0.77).margin (1e-3));
	CHECK(warplens::SpeedOutside (1, 5000) < 0.7701); // (no horizon between the ship and who looks on)
	CHECK(warplens::SpeedSeat (1, 0) == Catch::Approx (1.12));
	CHECK(warplens::SpeedSeat (1, 10) == Catch::Approx (10.0).margin (1e-3)); // (the metric's own)
	CHECK(warplens::SpeedSeat (1, 5000) == warplens::SEAT_MAX);
	double o = 0.0, s = 0.0; // (steadily up with the speed)
	for (double v = 0.0; v < 120.0; v = v * 1.1 + 0.001) {
		CHECK(warplens::SpeedOutside (1, v) >= o);
		CHECK(warplens::SpeedSeat (1, v) >= 0.8 * s);
		o = warplens::SpeedOutside (1, v), s = warplens::SpeedSeat (1, v);
	}
}

TEST_CASE("Rays and the table follow the metric", "[Warp]")
{
	for (const Case &c : CASES) {
		INFO(c.name);
		const WlView w = warplens::View (c.v, c.cam, c.seat);
		const Table tab (w);
		const V cam{ w.cam.x, w.cam.y, w.cam.z }, pole{ w.pole.x, w.pole.y, w.pole.z };
		const V a = (std::fabs (pole.x) < 0.7 ? V{ 1, 0, 0 } : V{ 0, 1, 0 }), e = (a - pole * a.dot (pole)).unit (), f = { pole.y * e.z - pole.z * e.y, pole.z * e.x - pole.x * e.z, pole.x * e.y - pole.y * e.x };
		double worst = 0.0, worstL = 0.0;
		std::vector<double> off;
		const int N = 600;
		for (int i = 0; i < N; i++) {
			// (over all that the lens reaches, and somewhat more)
			const double ang = std::min (1.05 * w.reach, PI_ - 1e-3) * std::pow ((i + 0.5) / N, 0.75), psi = 2.39996323 * i;
			const V n = pole * std::cos (ang) + e * (std::sin (ang) * std::cos (psi)) + f * (std::sin (ang) * std::sin (psi));
			V from;
			double L;
			const bool in = Reference (cam, n, c.v, from, L);
			const vec4 q = WlTrace (w.cam, vec3 (n.x, n.y, n.z), (float)c.v), t = tab.Source (n);
			if (!in) { CHECK(q.w < 0.6 * WL_DARK); continue; }
			if (L < -6.0) continue; // (the last of the light, drawn black)
			worst = std::max (worst, (V{ q.x, q.y, q.z } - from).len ()), worstL = std::max (worstL, std::fabs (q.w - L));
			if (t.w > -100.0f) off.push_back ((V{ t.x, t.y, t.z } - from).len ());
			else CHECK((from - n).len () < 1e-4); // (beyond its reach nothing is bent)
		}
		CHECK(worst < c.tol);
		CHECK(worstL < 10.0 * c.tol);
		REQUIRE(off.size () > 20);
		std::sort (off.begin (), off.end ());
		CHECK(off[off.size () / 2] < c.table);
		CHECK(off[off.size () * 9 / 10] < 10.0 * c.table);
	}
}

TEST_CASE("A marker stands where the thing is seen", "[Warp]")
{
	for (const Case &c : CASES) {
		INFO(c.name);
		const WlView w = warplens::View (c.v, c.cam, c.seat);
		const warplens::SeatSky seat (w);
		warplens::OpenSky open (w);
		const int N = 400;
		int lost = 0, hidden = 0;
		for (int i = 0; i < N; i++) {
			const V to = Dir (i, N);
			double x = to.x, y = to.y, z = to.z;
			const bool in = c.seat ? seat.Seen (x, y, z) : open.Seen (x, y, z);
			CHECK(std::hypot (x, y, z) == Catch::Approx (1.0).margin (1e-4));
			if (!in) { (c.seat ? hidden : lost)++; if (c.seat) CHECK(z < 0.95); continue; }
			V from;
			double L;
			REQUIRE(Reference ({ w.cam.x, w.cam.y, w.cam.z }, V{ x, y, z }, c.v, from, L));
			CHECK((from - to).len () * DEG_ < 1.5);
		}
		CHECK(lost < N / 50);
		if (c.seat && c.v > 5.0) CHECK(hidden > N / 20); // (the dark aft)
	}
	// (no field: nothing moved)
	double x = 0.6, y = 0.0, z = 0.8;
	CHECK(warplens::OpenSky (warplens::View (0.0, vec3 (20, 15, -57), false)).Seen (x, y, z));
	CHECK(x == 0.6);
}

TEST_CASE("The table on its axis and with nothing bent", "[Warp]")
{
	const double PI_F = 3.14159274; // (the float above pi: an angle the table is asked for)
	for (const Case &c : CASES) {
		INFO(c.name);
		const WlView w = warplens::View (c.v, c.cam, c.seat);
		const Table tab (w);
		for (const double s : { 1.0, -1.0 }) {
			const vec3 n = w.pole * s, q = WlCoord (w, n);
			CHECK(std::isfinite (q.x));
			CHECK((q.y >= 0.0f && q.y <= 1.0f));
			const vec4 t = tab.Source ({ n.x, n.y, n.z });
			CHECK(length (vec3 (t.x, t.y, t.z)) == Catch::Approx (1.0).margin (1e-5));
			if (w.reach > PI_F - 1e-3) { // (all round: no direction left out, the very last neither)
				CHECK(q.x < 1.0f);
				CHECK(t.w > -100.0f);
			} else CHECK((s > 0.0) == (q.x < 1.0f));
		}
		if (w.reach > PI_F - 1e-3) for (int i = 0; i < 2000; i++) { // (and close about it)
			const double a = PI_ - 1e-7 * i, p = 2.4 * i;
			const vec3 n = w.pole * std::cos (a) + w.e1 * (std::sin (a) * std::cos (p)) + cross (w.pole, w.e1) * (std::sin (a) * std::sin (p));
			CHECK(WlCoord (w, normalize (n)).x < 1.0f);
		}
	}
	for (bool seat : { false, true }) { // (no speed: every direction as it is)
		const WlView w = warplens::View (0.0, vec3 (3, 2, -8), seat);
		const Table tab (w);
		for (int i = 0; i < 300; i++) {
			const V n = Dir (i, 300);
			const vec4 t = tab.Source (n);
			CHECK((V{ t.x, t.y, t.z } - n).len () < 1e-5);
			CHECK(std::fabs (t.w) < 1e-5);
		}
	}
	// (markers from the seat: straight ahead, straight behind)
	for (const double v : { 0.0, 0.56, 1.0, 1.01, 1.12, 100.0 }) {
		INFO(v);
		const warplens::SeatSky seat (warplens::View (v, vec3 (), true));
		double x = 0.0, y = 0.0, z = 1.0;
		CHECK(seat.Seen (x, y, z));
		CHECK(z == Catch::Approx (1.0));
		x = y = 0.0, z = -1.0;
		const bool in = seat.Seen (x, y, z);
		CHECK(std::isfinite (x + y + z));
		if (v < 0.9) CHECK(in);
		if (v > 1.1) CHECK_FALSE(in);
	}
}
