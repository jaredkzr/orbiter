// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The way of a warp drive (Src/Orbiter/WarpPath.h): how long trips take, that they keep clear of the bodies, that
// a trip taken up half way goes on the same, and that the ship, let go, comes by where it should.

#include "WarpPath.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <cmath>

using namespace warppath;
using Catch::Approx;

namespace {
	const double AU_ = 1.495978707e11, C = 299792458.0;
	const double R_EARTH = 6.371e6, MU_EARTH = 3.986e14, MU_SUN = 1.32712e20;

	Body At (double r, double deg, double radius, double v)
	{
		const double a = deg * 0.017453292519943295;
		Body b;
		b.pos = Vector (r * std::cos (a), 0, r * std::sin (a)), b.vel = Vector (-v * std::sin (a), 0, v * std::cos (a)), b.radius = radius;
		return b;
	}
	Body Sun () { Body b; b.radius = 6.96e8, b.clear = CLEAR_SUN; return b; }

	// low over the Earth, on any side of it
	State Low (const Body &e, double deg, double alt = 3e5)
	{
		const double a = deg * 0.017453292519943295;
		State s;
		s.pos = e.pos + Vector (std::cos (a), 0, std::sin (a)) * (e.radius + alt);
		return s;
	}
	double Nearest (const Trip &t, const Body &b, size_t from = 0)
	{
		double d = 1e300;
		for (size_t i = from; i < t.path.size (); i++) d = std::min (d, t.path[i].dist (b.pos));
		return d / b.radius;
	}
}

TEST_CASE ("Trips take one to five minutes", "[warp]")
{
	const Body earth = At (AU_, 0, R_EARTH, 29780);
	Body moon = earth;
	moon.pos += Vector (0, 0, 3.844e8), moon.vel += Vector (-1022, 0, 0), moon.radius = 1.737e6;
	const double times[2] = { 40, 330 };
	struct { const char *name; Body b; Vector ofs; } to[] = {
		{ "Moon", moon, Vector (-5e6, 0, -5e6) },
		{ "Venus", At (0.723 * AU_, 40, 6.05e6, 35000), Vector (1.5e7, 0, 0) },
		{ "Mars", At (1.52 * AU_, 60, 3.39e6, 24100), Vector (-2e7, 0, 0) },
		{ "Mars behind the Sun", At (1.52 * AU_, 180, 3.39e6, 24100), Vector (-2e7, 0, 0) },
		{ "Jupiter", At (5.2 * AU_, 200, 7.15e7, 13000), Vector (-3e8, 0, 1e7) },
		{ "Neptune", At (30.1 * AU_, 100, 2.47e7, 5400), Vector (0, 0, -1e8) },
	};
	for (auto &q : to) for (double side : { 0.0, 90.0, 180.0, 270.0 }) {
		INFO (q.name << " from side " << side);
		const std::vector<Body> b { Sun (), earth, q.b };
		const Trip t = Ahead (Low (earth, side), earth.vel + Vector (0, 0, 7700), b, 2, q.ofs);
		INFO (t.time << " s, top " << t.top / C << " c, Sun at " << Nearest (t, b[0]) * b[0].radius / AU_ << " AU");
		REQUIRE (t.ok);
		CHECK (t.time > times[0]);
		CHECK (t.time < times[1]);
		CHECK (Nearest (t, b[0]) * b[0].radius > 0.98 * CLEAR_SUN);
		CHECK (Nearest (t, b[1]) > 1.04);       // (never below where it began)
	}
}

TEST_CASE ("The way goes round what is in it", "[warp]")
{
	// a planet exactly in between, and a goal on a body's far side
	Body a = At (AU_, 0, R_EARTH, 0), m = a, z = a;
	m.pos += Vector (2e9, 0, 0), m.radius = 7e7;
	z.pos += Vector (4e9, 0, 0);
	std::vector<Body> b { Sun (), a, m, z };
	State s;
	s.pos = a.pos + Vector (1e8, 0, 0);
	Trip t = Ahead (s, Vector (), b, 3, Vector (3e7, 0, 0));
	REQUIRE (t.ok);
	CHECK (Nearest (t, m) > 0.98 * CLEAR);
	CHECK (Nearest (t, z) > 0.98 * CLEAR);
	// (a goal close in: the sphere gives way to it)
	t = Ahead (s, Vector (), b, 3, Vector (1.2e7, 0, 0));
	REQUIRE (t.ok);
	CHECK (Nearest (t, z) > 1.5);
}

TEST_CASE ("A trip taken up half way goes on the same", "[warp]")
{
	const Body earth = At (AU_, 0, R_EARTH, 29780), mars = At (1.52 * AU_, 60, 3.39e6, 24100);
	const std::vector<Body> b0 { Sun (), earth, mars };
	const Vector vel (3000, 100, 29780), ofs (-2e7, 1e6, 0);
	auto fly = [&](double dt, double until, State s, double t0) {
		for (double t = t0; t < until - 1e-6 && !s.there; t += dt) {
			std::vector<Body> b (b0);
			for (Body &q : b) q.pos += q.vel * t;
			Carry (s, vel, b, 2, ofs, dt);
		}
		return s;
	};
	const State half = fly (0.02, 80, Low (earth, 120), 0);
	REQUIRE_FALSE (half.there);
	State again;
	again.pos = half.pos, again.t = half.t;
	const State e1 = fly (0.02, 1000, half, 80), e2 = fly (0.02, 1000, again, 80);
	CHECK (e1.there);
	CHECK (e1.pos.dist (e2.pos) < 1.0);
	// and hardly depends on the step
	const Trip t = Ahead (Low (earth, 120), vel, b0, 2, ofs);
	CHECK (e1.t == Approx (t.time).margin (0.5));
	const State e3 = fly (0.2, 1000, Low (earth, 120), 0);
	CHECK (e3.t == Approx (e1.t).margin (0.5));
}

TEST_CASE ("The ship leaves and arrives gently", "[warp]")
{
	const Body earth = At (AU_, 0, R_EARTH, 29780), mars = At (1.52 * AU_, 60, 3.39e6, 24100);
	std::vector<Body> b { Sun (), earth, mars };
	State s = Low (earth, 0);
	const Vector ofs (-2e7, 0, 0);
	double last = 0, v1 = 0, jump = 0;
	while (!s.there && s.t < 600) {
		Carry (s, earth.vel, b, 2, ofs, 0.02);
		for (Body &q : b) q.pos += q.vel * 0.02;
		if (s.t > 0.1) jump = std::max (jump, std::fabs (std::log (s.speed / last)));
		last = s.speed;
		if (s.t < 0.03) v1 = s.speed;
	}
	REQUIRE (s.there);
	CHECK (v1 < 2e4);
	CHECK (last < 1e5);
	CHECK (jump < 0.2);
}

TEST_CASE ("Let go, the ship comes by where it should", "[warp]")
{
	struct { const char *name; double mu, radius; } to[] = { { "Moon", 4.9e12, 1.737e6 }, { "Mars", 4.28e13, 3.39e6 }, { "Jupiter", 1.267e17, 7.15e7 }, { "Phobos", 7.1e5, 1.1e4 } };
	for (auto &q : to) for (double w : { 300.0, 2000.0, 9000.0, 45000.0 }) for (double lead : { 600.0, 2500.0 }) {
		INFO (q.name << " at " << w << " m/s, " << lead << " s");
		const double rp = q.radius + PassHeight (q.radius, 0);
		const Vector vel = Vector (0.6, 0.3, -0.74).unit () * w, normal (0, -1, 0);
		Vector at;
		double t;
		REQUIRE (DropPoint (vel, q.mu, rp, CLEAR * q.radius, lead, normal, at, t));
		CHECK (at.length () >= 2.99 * q.radius);
		CHECK (t >= lead * 0.999);
		const Pass p = Coast (at, vel, 0, { { q.mu, [](double) { return Vector (); } } }, 0, 3 * t + 1000);
		CHECK (p.at.length () == Approx (rp).epsilon (0.002));
		CHECK (p.t == Approx (t).epsilon (0.01));
		CHECK (dotp (crossp (p.at, p.vel), normal) > 0);
		const double far2 = w * w - 2 * q.mu / at.length ();
		if (far2 > 0) CHECK (p.vel.length () - std::sqrt (q.mu / rp) == Approx (ArrivalBurn (std::sqrt (far2), q.mu, rp)).epsilon (0.002));
	}
	CHECK (PassHeight (6.371e6, 1e5) == Approx (3.1855e5));
	CHECK (PassHeight (1.1e4, 0) == 2e4);
}

namespace {
	// a body and, if of any weight, the planet it goes round on a circle
	std::vector<Source> Moon (double mu, double muP, double a)
	{
		const double w = muP > 0 ? std::sqrt (muP / (a * a * a)) : 0.0;
		auto at = [=](double t) { return Vector (a * std::cos (w * t), 0, a * std::sin (w * t)); };
		std::vector<Source> s { { mu, at } };
		if (muP > 0) s.push_back ({ muP, [](double) { return Vector (); } });
		return s;
	}
	Vector Vel (const Source &s) { return (s.pos (0.5) - s.pos (-0.5)); }
}

TEST_CASE ("A goal close to a planet does not lead through it", "[warp]")
{
	// a small moon at 2.3 radii of a planet with rings up to 2 (well within its clear sphere)
	Body p = At (5 * AU_, 30, 6e7, 0);
	p.keep = 2.0 * p.radius;
	Body sun = Sun ();
	for (double deg : { 0.0, 50.0, 120.0, 180.0, 260.0 }) {
		INFO ("moon at " << deg);
		const double a = deg * 0.017453292519943295;
		Body m = p;
		m.keep = 0, m.radius = 2e5, m.pos += Vector (std::cos (a), 0, std::sin (a)) * (2.3 * p.radius);
		State s;
		s.pos = Vector (AU_, 0, 0);
		const Trip t = Ahead (s, Vector (), { sun, p, m }, 2, Vector (0, 1e6, 0));
		REQUIRE (t.ok);
		CHECK (Nearest (t, p) > 0.99 * 2.0);
	}
}

TEST_CASE ("A long burn sinks, and its lowest point is told", "[warp]")
{
	// 12 km/s at Mars with 14 m/s^2: some 12 minutes, most of the way round that side
	const double mu = 4.28e13, rp = 3.39e6 + 3e5;
	const Engine e { 14.0, 4e4 };
	const std::vector<Source> src (Moon (mu, 0, 0));
	const Vector vel (0, 0, -14000);
	Vector at;
	double t;
	REQUIRE (DropPoint (vel, mu, rp, 1.02e7, 900, Vector (0, -1, 0), at, t));
	const Arrival a = Arrive (at, vel, 0, src, 0, 1e9, e, 3 * t);
	CHECK_FALSE (a.match);
	CHECK (a.pass.at.length () == Approx (rp).epsilon (0.003));
	CHECK (a.mid == a.pass.t);
	CHECK (a.burn.low < a.pass.at.length () + 1.0);
	CHECK (std::min (a.burn.low, a.burn.after) < rp - 1e4);
	// (flown in small steps by another rule: the same)
	Vector x (at), v (vel);
	const double T = BurnTime (a.dv.length (), e), dt = 0.02;
	double low = 1e300;
	for (double s = 0; s < a.mid + 0.5 * T; s += dt) {
		const double on = s - (a.mid - 0.5 * T);
		Vector g (x * (-mu / (x.length2 () * x.length ())));
		if (on >= 0) g += a.dv.unit () * (e.accel / (1.0 - e.accel * on / e.exhaust));
		v += g * dt, x += v * dt;
		low = std::min (low, x.length ());
	}
	CHECK (low == Approx (a.burn.low).margin (500));
	CHECK (v.dist (a.burn.vel) < 5.0);
	CHECK (x.dist (a.burn.at) < 3000);
	// (bound after it, about Mars)
	CHECK (0.5 * a.burn.vel.length2 () - mu / a.burn.at.length () < 0);
}

TEST_CASE ("Beside a small moon the ship comes to rest", "[warp]")
{
	// Phobos: no orbit about it holds 20 km up
	const std::vector<Source> src (Moon (7.1e5, 4.28e13, 9.376e6));
	const Engine e { 11.0, 4e4 };
	const Vector vel (Vel (src[0]) + Vector (9000, 2000, -12000)), w (vel - Vel (src[0]));
	const Vector side (crossp (w, Vector (0, 1, 0)).unit ());
	const Vector x (src[0].pos (0) + side * 3.1e4 - w * 1100.0);
	const Arrival a = Arrive (x, vel, 0, src, 0, 8e3, e, 3000);
	REQUIRE (a.match);
	CHECK (a.burn.vel.length () < 1.0);
	CHECK (std::fabs (dotp (a.burn.at - a.pass.at, a.pass.vel.unit ())) < 2e3); // (there, not hundreds of km past it: it brakes harder towards the end)
	CHECK (a.mid < a.pass.t);
	CHECK (a.dv.length () > 0.9 * w.length ());
}

TEST_CASE ("Let go within a giant's pull, the burn counts the whole fall", "[warp]")
{
	// Saturn, its rings: a ship let go bound, 2 km/s relative to it
	const double mu = 3.793e16, rp = 1.5e8;
	const Vector vel (0, 0, -2000);
	Vector at;
	double t;
	REQUIRE (DropPoint (vel, mu, rp, 1.81e8, 600, Vector (0, -1, 0), at, t));
	REQUIRE (vel.length2 () - 2 * mu / at.length () < 0);
	const Arrival a = Arrive (at, vel, 0, Moon (mu, 0, 0), 0, 1e10, { 12.0, 4e4 }, 3 * t);
	const double vp = std::sqrt (vel.length2 () + 2 * mu * (1 / a.pass.at.length () - 1 / at.length ()));
	CHECK (a.pass.at.length () == Approx (rp).epsilon (0.003));
	CHECK (a.pass.vel.length () == Approx (vp).epsilon (0.002));
	CHECK (a.dv.length () == Approx (std::fabs (vp - std::sqrt (mu / a.pass.at.length ()))).epsilon (0.01));
}

TEST_CASE ("A weak engine burns past a quarter of the way round, and still ends in a circle", "[warp]")
{
	// at Mars, 600 km up: more than an hour and a half, its end beyond 90 degrees from the lowest point
	const double mu = 4.28e13, rp = 3.39e6 + 6e5;
	const std::vector<Source> src { { mu, [](double) { return Vector (); } } };
	for (const auto &c : { std::pair<double, double> (4000, 0.5), std::pair<double, double> (8000, 1.0) }) {
		INFO (c.first << " m/s, " << c.second << " m/s^2");
		const Engine e { c.second, 4e4 };
		const Vector vel (0, 0, -c.first);
		Vector at;
		double t;
		REQUIRE (DropPoint (vel, mu, rp, 1.1e7, 3000, Vector (0, -1, 0), at, t));
		const Arrival a = Arrive (at, vel, 0, src, 0, 1e9, e, 3 * t);
		const double r = a.burn.at.length ();
		CHECK (dotp (a.burn.at, a.pass.at) < 0);
		CHECK (std::fabs (dotp (a.burn.at, a.burn.vel)) < 1e-3 * r * a.burn.vel.length ());
		CHECK (a.burn.vel.length () == Approx (std::sqrt (mu / r)).epsilon (0.001));
		CHECK (dotp (crossp (a.burn.at, a.burn.vel), crossp (a.pass.at, a.pass.vel)) > 0); // (round the same way)
		CHECK (a.burn.low > 3.39e6);
	}
}
