// Src/Person: loose things among solids (no Orbiter)
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Loose.h"
#include "Vec.h"
#include <cmath>
#include <random>

using namespace person;
using Catch::Approx;

namespace {
std::vector<float> Boxed (Vec a, Vec b)
{
	std::vector<float> t;
	const double x[2] = {a.x, b.x}, y[2] = {a.y, b.y}, z[2] = {a.z, b.z};
	const int q[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};   // corners as bits x, y, z
	for (auto &c : q) for (int i : {0, 1, 2, 0, 2, 3}) t.insert (t.end (), {(float)x[c[i] & 1], (float)y[c[i] >> 1 & 1], (float)z[c[i] >> 2 & 1]});
	return t;
}
Loose Pen ()
{
	Loose q;
	for (int i = -3; i <= 3; i++) q.shape.push_back ({{0, 0, 0.022 * i}, 0.008});
	q.gyr = 0.042, q.out = true, q.pose.t = {0, 1.2, 3};
	return q;
}
struct Room {
	Solids s;
	Field f;
	Room () { s.Add (Boxed ({-2, 0, 0}, {2, 2.4, 6})); }
	void Go (Loose &q, double t, double dt = 1 / 60.0) { for (; t > 1e-9; t -= dt) StepLoose (q, s, f, dt); }
	bool In (const Loose &q) const { for (auto &b : q.shape) { const Vec p = Apply (q.pose, b.at); if (std::fabs (p.x) > 2 || p.y < 0 || p.y > 2.4 || p.z < 0 || p.z > 6) return false; } return true; }
};
const Vec DOWN = {0, -9.81, 0};
}

TEST_CASE ("Without weight a thing let go drifts, tumbles and bounces off a wall")
{
	Room r;
	r.f.air = 0;
	Loose q = Pen ();
	q.speed = {0.5, 0, 0}, q.spin = {0, 1, 0};
	r.Go (q, 1);
	CHECK (q.pose.t.x == Approx (0.5).margin (1e-6));
	CHECK (q.spin.y == Approx (1));
	r.Go (q, 5);
	CHECK (q.speed.x < 0);
	CHECK (r.In (q));
}

TEST_CASE ("A thing rolling on the floor slows down and lies still")
{
	Room r;
	r.f.weight = DOWN;
	for (int k = 0; k < 8; k++) {
		Loose q = Pen ();
		q.pose.t.y = 0.3, q.speed = {0.15 * k, 0, 0.1}, q.spin = {0.5 * k, 1, 3};
		r.Go (q, 6, 1 / 30.0);
		INFO (k);
		CHECK (q.rests);
		CHECK (r.In (q));
	}
}

TEST_CASE ("Under weight it falls, comes to rest on the floor, and floats off when the weight goes")
{
	Room r;
	r.f.weight = DOWN;
	Loose q = Pen ();
	q.spin = {2, 0, 1};
	r.Go (q, 0.3);
	CHECK (q.pose.t.y == Approx (1.2 - 0.5 * 9.81 * 0.09).margin (0.05));
	r.Go (q, 8);
	CHECK (q.rests);
	CHECK (q.pose.t.y == Approx (0.008).margin (0.004));
	const Vec at = q.pose.t;
	r.Go (q, 5);
	CHECK (Len (q.pose.t - at) == 0);
	r.f.weight = {0, 0, -3};                               // the engines light: aft it goes
	r.Go (q, 6);
	CHECK (q.pose.t.z < 0.1);
	CHECK (r.In (q));
}

TEST_CASE ("What it lies on goes away: it falls on")
{
	Room r;
	const int shelf = r.s.Add (Boxed ({-0.5, 0.9, 2.5}, {0.5, 1.0, 3.5}));
	r.f.weight = DOWN;
	Loose q = Pen ();
	r.Go (q, 5);
	REQUIRE (q.rests);
	CHECK (q.pose.t.y == Approx (1.008).margin (0.004));
	r.s.Solid (shelf, false);
	r.Go (q, 5);
	CHECK (q.pose.t.y < 0.02);
}

TEST_CASE ("On a cord it hangs along the weight, and nothing makes the cord longer")
{
	Room r;
	Loose q;
	q.shape = {{{0, 0, 0}, 0.05}}, q.gyr = 0.035, q.out = q.corded = true;
	q.eye = {0, 0.06, 0}, q.hook = {0, 2.3, 3}, q.cord = 0.1, q.pose.t = {0, 2.14, 3};
	auto length = [&] { return Len (Apply (q.pose, q.eye) - q.hook); };
	const double s = std::sqrt (0.5);
	r.f.weight = {0, -9.81 * s, -9.81 * s};                // as much aft as down
	double most = 0;
	for (int i = 0; i < 1800; i++) StepLoose (q, r.s, r.f, 1 / 60.0), most = std::max (most, length ());
	CHECK (most < 0.103);
	const Vec d = q.pose.t - q.hook;
	CHECK (d.z / d.y == Approx (1).margin (0.05));
	CHECK (std::fabs (d.x) < 0.005);
	r.f.weight = {};                                       // free fall: it stays about, slack
	r.Go (q, 20);
	CHECK (length () < 0.103);
	CHECK (r.In (q));
}

TEST_CASE ("On a cord in orbit: it goes by the least push of the ship, at any frame rate")
{
	// (the mascot of the DeltaGlider V: its hook 6 m ahead of the centre of mass)
	auto toy = [] {
		Loose q;
		q.shape = {{{0, 0, 0}, 0.05}}, q.gyr = 0.035, q.out = q.corded = true, q.drag = 0.35;
		q.eye = {0, 0.065, 0}, q.hook = {0.4, 1.6, 3}, q.cord = 0.1, q.pose.t = {0.4, 1.435, 3};
		return q;
	};
	Room r;
	for (double dt : {1 / 30.0, 1 / 60.0, 1 / 120.0}) for (double a : {0.05, 0.3}) for (int k = 0; k < 6; k++) {
		const double s = k % 2 ? -1 : 1;
		const Vec way = k < 2 ? Vec {s, 0, 0} : k < 4 ? Vec {0, s, 0} : Vec {0, 0, s};
		Loose q = toy ();
		const Vec from = q.pose.t;
		r.f = Field ();
		r.f.weight = way * -a + Vec {way.y, 0, way.x + way.y} * (0.02 * a); // the ship pushed along `way`, not quite straight (it would balance on its cord)
		r.Go (q, 0.5, dt);
		CHECK (Dot (q.pose.t - from, way) == Approx (-0.5 * a * 0.25).epsilon (0.12).margin (k == 2 ? a * 0.13 : 1e-4)); // (up: taut at once)
		r.Go (q, 40, dt);                                      // drawn along: it hangs against the push
		CHECK (Dot (q.pose.t - q.hook, way) < -0.14);
		r.f.weight = {};                                       // cut off: not held where it was
		r.Go (q, 20, dt);
		CHECK (!q.rests);
		CHECK (Len (q.pose.t - q.hook) < 0.175);
	}
	// the main engines, 18 m/s2, and cut off: it comes off its cord's end
	for (double dt : {1 / 30.0, 1 / 60.0, 1 / 120.0}) {
		Loose q = toy ();
		r.f = Field (), r.f.weight = {0, 0, -18};
		r.Go (q, 20, dt);
		CHECK (q.pose.t.z < q.hook.z - 0.16);
		r.f.weight = {};
		r.Go (q, 0.5, dt);
		CHECK (q.speed.z == Approx (0.06).epsilon (0.25));
	}
	// a pulse of a fifth of a second at 0.05 m/s2: 1 cm/s, kept
	Loose q = toy ();
	r.f = Field (), r.f.weight = {0, 0, -0.05};
	r.Go (q, 0.2);
	CHECK (q.speed.z == Approx (-0.01).epsilon (0.1));
	r.f.weight = {};
	const double z = q.pose.t.z;
	r.Go (q, 2);
	CHECK (q.pose.t.z < z - 0.01);
	// the nose starts to the right (its hook goes that way): it stays behind; in the steady turn it leans out, ahead
	q = toy ();
	r.f = Field (), r.f.pivot = {0, 1.6, -3}, r.f.turnRate = {0, 0.1, 0};
	r.Go (q, 1);
	CHECK (q.pose.t.x < 0.4 - 0.15);
	r.f.turnRate = {}, r.f.turn = {0, 0.3, 0};
	r.Go (q, 40);
	CHECK (q.pose.t.z > 3.12);
}

TEST_CASE ("A turning ship: seen from outside, a free thing goes straight on")
{
	Room r;
	r.f.air = 0, r.f.turn = {0, 0.2, 0}, r.f.pivot = {0, 1.2, 3};
	Loose q = Pen ();
	q.pose.t = {1, 1.2, 3};                                // at rest outside: it circles the pivot backwards
	q.speed = Cross (r.f.turn, q.pose.t - r.f.pivot) * -1;
	r.Go (q, 5, 1 / 240.0);
	const Vec p = Apply (Turned (r.f.pivot, {0, 1, 0}, -1.0), {1, 1.2, 3});
	CHECK (Len (q.pose.t - p) < 0.01);
}

TEST_CASE ("In the hand it follows, but not through a wall; let go it keeps the hand's speed")
{
	Room r;
	Loose q = Pen ();
	q.held = true, q.hand = {0.5, 1.5, 3.5};
	r.Go (q, 1.5);
	CHECK (Len (q.pose.t - q.hand) < 0.01);
	q.hand = {3, 1.5, 3.5};
	r.Go (q, 3);
	CHECK (r.In (q));
	q.hand = {0, 1.5, 3.5};
	r.Go (q, 0.2);
	q.held = false;
	CHECK (q.speed.x < -0.5);
}

TEST_CASE ("Thrown hard and shaken, at any frame rate, nothing leaves the room")
{
	Room r;
	r.s.Add (Boxed ({-0.5, 0, 2.5}, {0.5, 0.9, 3.5}));
	std::mt19937 rng (3);
	std::uniform_real_distribution<double> u (-1, 1);
	int out = 0, bad = 0;
	for (double dt : {1 / 144.0, 1 / 60.0, 1 / 12.0}) for (int k = 0; k < 40; k++) {
		Loose q = Pen ();
		q.speed = {u (rng) * 15, u (rng) * 15, u (rng) * 15}, q.spin = {u (rng) * 40, u (rng) * 40, u (rng) * 40};
		for (int i = 0; i < 240; i++) {
			if (i % 40 == 0) r.f.weight = {u (rng) * 40, u (rng) * 40, u (rng) * 40}, r.f.turn = {u (rng), u (rng), u (rng)};
			StepLoose (q, r.s, r.f, dt);
			if (!r.In (q)) out++;
			if (!std::isfinite (q.pose.t.x + q.speed.x + q.spin.x + q.pose.R[0])) bad++;
		}
	}
	CHECK (out == 0);
	CHECK (bad == 0);
}
