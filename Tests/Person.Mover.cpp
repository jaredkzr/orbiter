// Src/Person: a person among solids (no Orbiter)
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Mover.h"
#include "Things.h"
#include <cmath>
#include <random>

using namespace person;

namespace {
void Box (std::vector<float> &t, Vec a, Vec b)
{
	const double x[2] = {a.x, b.x}, y[2] = {a.y, b.y}, z[2] = {a.z, b.z};
	auto quad = [&](std::initializer_list<int> c) {        // corners as bits x, y, z
		const int q[4] = {c.begin ()[0], c.begin ()[1], c.begin ()[2], c.begin ()[3]};
		for (int i : {0, 1, 2, 0, 2, 3}) t.insert (t.end (), {(float)x[q[i] & 1], (float)y[q[i] >> 1 & 1], (float)z[q[i] >> 2 & 1]});
	};
	quad ({0, 1, 3, 2}), quad ({4, 5, 7, 6}), quad ({0, 1, 5, 4}), quad ({2, 3, 7, 6}), quad ({0, 2, 6, 4}), quad ({1, 3, 7, 5});
}
std::vector<float> Boxed (Vec a, Vec b) { std::vector<float> t; Box (t, a, b); return t; }
// a room 4 x 2.4 x 6 m, its floor at 0
struct Room {
	Solids s;
	Mover m {s};
	Room () { s.Add (Boxed ({-2, 0, 0}, {2, 2.4, 6})); }
	void Go (Vec way, double t, bool walk) { for (; t > 0; t -= 1 / 60.0) m.Step (1 / 60.0, {way, walk}); }
};
}

TEST_CASE ("A floating head comes up to the walls, slides along them and drifts to a stop")
{
	Room r;
	r.m.Put ({0, 1.2, 3});
	r.Go ({1, 0, 0}, 1, false);
	CHECK (r.m.Eye ().x > 0.4);
	r.Go ({1, 0, 0.5}, 5, false);
	CHECK (r.m.Eye ().x == Catch::Approx (2 - 0.16).margin (0.003));
	CHECK (r.m.Eye ().z > 4.5);
	r.Go ({0, 1, 0}, 4, false);
	CHECK (r.m.Eye ().y == Catch::Approx (2.4 - 0.16).margin (0.003));
	r.m.Put ({0, 1.2, 3});
	r.Go ({0, 0, 1}, 1.5, false);
	const double z = r.m.Eye ().z;
	r.Go ({}, 5, false);
	CHECK (r.m.Eye ().z > z + 0.15);
	CHECK (std::fabs (r.m.Speed ().z) < 0.01);
}

TEST_CASE ("Nothing it does takes it out of the room")
{
	Room r;
	r.s.Add (Boxed ({-0.5, 0, 2.5}, {0.5, 0.9, 3.5}));
	r.s.Add (Boxed ({-1.9, 0.3, 4.6}, {-1.2, 1.7, 5.7}));
	std::mt19937 rng (5);
	std::uniform_real_distribution<double> u (-1, 1);
	for (bool walk : {false, true}) {
		r.m.Put ({1.2, 1.4, 1});
		for (int i = 0; i < 400; i++) {
			const Vec way = {u (rng) * 1.5, walk ? 0 : u (rng), u (rng) * 1.5};
			for (int k = 0; k < 30; k++) r.m.Step (i % 7 ? 1 / 60.0 : 0.1, {way, walk});
			const Vec e = r.m.Eye ();
			REQUIRE ((std::fabs (e.x) < 2 - 0.1 && e.y > 0.1 && e.y < 2.3 && e.z > 0.1 && e.z < 5.9));
			REQUIRE (r.s.Free (e, 0.14));
		}
	}
}

TEST_CASE ("On its feet: standing height, a low step, a high one, under a beam, down again")
{
	Room r;
	r.s.Add (Boxed ({-2, 0, 2}, {2, 0.2, 3}));            // a step
	r.s.Add (Boxed ({-2, 0, 3}, {2, 0.7, 4}));            // a high one
	r.m.Put ({0, 1.3, 1});
	r.Go ({}, 1, true);
	CHECK (r.m.Eye ().y == Catch::Approx (1.62).margin (0.01));
	r.Go ({0, 0, 1}, 1.3, true);
	CHECK (r.m.Eye ().z > 2.2);
	CHECK (r.m.Eye ().y == Catch::Approx (1.82).margin (0.02));
	r.Go ({0, 0, 1}, 1.6, true);                          // (it takes a moment)
	CHECK (r.m.Eye ().z > 3.1);
	r.Go ({0, 0, 1}, 4, true);
	CHECK (r.m.Eye ().z == Catch::Approx (6 - 0.17).margin (0.02));
	CHECK (r.m.Eye ().y == Catch::Approx (1.62).margin (0.02));
	SECTION ("under a beam") {
		r.s.Add (Boxed ({-2, 1.1, 4.6}, {2, 2.4, 5.0}));
		r.Go ({0, 0, -1}, 0.5, true);
		double low = 9;
		for (int i = 0; i < 300 && r.m.Eye ().z > 4.3; i++) r.Go ({0, 0, -1}, 1 / 60.0, true), low = std::min (low, r.m.Eye ().y);
		CHECK (r.m.Eye ().z < 4.4);
		CHECK (low < 1.1 - 0.15);
	}
	SECTION ("a wall is not climbed") {
		r.s.Add (Boxed ({-2, 0, 4.6}, {2, 2.4, 4.8}));
		r.Go ({0, 0, -1}, 5, true);
		CHECK (r.m.Eye ().z > 4.95);
	}
}

TEST_CASE ("A door is in the way while it is shut, and pushes")
{
	Room r;
	std::vector<float> wall;
	Box (wall, {-2, 0, 3}, {-0.5, 2.4, 3.1}), Box (wall, {0.5, 0, 3}, {2, 2.4, 3.1});
	r.s.Add (wall);
	const int door = r.s.Add (Boxed ({-0.5, 0, 3}, {0.5, 2.4, 3.1}));
	r.m.Put ({0, 1.2, 2});
	r.Go ({0, 0, 1}, 4, false);
	CHECK (r.m.Eye ().z < 3 - 0.15);
	Pose p = Turned ({0.5, 0, 3}, {0, 1, 0}, 1.5);
	r.s.Place (door, p);
	const bool ahead = Apply (p, {-0.5, 1, 3}).z > 3;
	if (!ahead) r.s.Place (door, Turned ({0.5, 0, 3}, {0, 1, 0}, -1.5));
	r.Go ({0, 0, 1}, 3, false);
	CHECK (r.m.Eye ().z > 4);
	Solids s;                                              // a wall that comes slowly
	const int w = s.Add (Boxed ({-1, -1, 0}, {1, 1, 0.1}));
	Mover m (s);
	m.Put ({0, 0, 0.5});
	for (int i = 0; i <= 100; i++) { Pose q; q.t.z = i * 0.01; s.Place (w, q); m.Step (1 / 60.0, {}); }
	CHECK (m.Eye ().z > 1.1 + 0.15);
}

TEST_CASE ("Things are met by their surface, in reach, with their body")
{
	Room r;
	const int box = r.s.Add (Boxed ({-0.3, 0.8, 3}, {0.3, 1.4, 3.3}));
	Things t;
	t.all.push_back ({"box", "Open", box, {-0.31, 0.79, 2.99}, {0.31, 1.41, 3.31}, 1.2});
	t.all.push_back ({"knob", "Turn", box, {0.1, 1.0, 2.99}, {0.2, 1.1, 3.01}, 1.2});
	CHECK (t.Look (r.s, {0, 1.2, 2}, {0, 0, 1}).thing == 0);
	CHECK (t.Look (r.s, {0.15, 1.05, 2}, {0, 0, 1}).thing == 1);
	CHECK (t.Look (r.s, {0, 1.2, 1}, {0, 0, 1}).thing == -1);
	Pose p; p.t.x = 1;
	r.s.Place (box, p);
	CHECK (t.Look (r.s, {0, 1.2, 2}, {0, 0, 1}).thing == -1);
	CHECK (t.Look (r.s, {1.15, 1.05, 2}, {0, 0, 1}).thing == 1);
}
