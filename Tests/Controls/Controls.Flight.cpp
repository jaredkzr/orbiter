// Attitude hold on a simulated ship, and the levels that held keys give

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Flight.h"
#include <cmath>
#include <cstring>

using namespace controls;
using Catch::Approx;

namespace {

const double DEG = 3.14159265358979 / 180;

/// A rigid ship: rotation matrix ship to global, angular velocity in its axes, Orbiter's signs
struct Sim {
	Mat rot;
	Vec w, acc {0.2, 0.1, 0.3};
	AttitudeHold hold;
	double burn = 0;                       // sum of levels times time

	void Turn (double dt)                  // rot = rot * R(w dt): a point r of the ship moves by r x w
	{
		const double a = std::sqrt (w.x*w.x + w.y*w.y + w.z*w.z) * dt;
		if (a < 1e-12) return;
		const double n[3] = {w.x * dt / a, w.y * dt / a, w.z * dt / a}, c = std::cos (a), s = -std::sin (a);   // (left-handed)
		const double R[3][3] = {
			{c + n[0]*n[0]*(1-c), n[0]*n[1]*(1-c) - n[2]*s, n[0]*n[2]*(1-c) + n[1]*s},
			{n[1]*n[0]*(1-c) + n[2]*s, c + n[1]*n[1]*(1-c), n[1]*n[2]*(1-c) - n[0]*s},
			{n[2]*n[0]*(1-c) - n[1]*s, n[2]*n[1]*(1-c) + n[0]*s, c + n[2]*n[2]*(1-c)}};
		Mat r;
		for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
			r.m[i][j] = 0;
			for (int k = 0; k < 3; k++) r.m[i][j] += rot.m[i][k] * R[k][j];
		}
		rot = r;
	}
	Vec Step (double dt, Vec pilot = Vec ())
	{
		const Vec l = hold.Step (rot, w, acc, pilot, dt);
		CHECK (std::fabs (l.x) <= 1); CHECK (std::fabs (l.y) <= 1); CHECK (std::fabs (l.z) <= 1);
		w.x += l.x * acc.x * dt, w.y += l.y * acc.y * dt, w.z += l.z * acc.z * dt;
		burn += (std::fabs (l.x) + std::fabs (l.y) + std::fabs (l.z)) * dt;
		Turn (dt);
		return l;
	}
	void Run (double t, double dt, Vec pilot = Vec ()) { for (int i = 0; i < (int)std::lround (t / dt); i++) Step (dt, pilot); }
	double Rate () const { return std::sqrt (w.x*w.x + w.y*w.y + w.z*w.z); }
	/// angle between two attitudes
	static double Between (const Mat &a, const Mat &b)
	{
		double tr = 0;
		for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) tr += a.m[i][j] * b.m[i][j];
		return std::acos (std::fmin (1, std::fmax (-1, 0.5 * (tr - 1))));
	}
};

struct Down {
	char k[256];
	Down (std::initializer_list<const char*> keys)
	{
		std::memset (k, 0, sizeof k);
		for (const char *x : keys) { Combo c; REQUIRE (Combo::Parse (x, c)); k[c.key] = (char)0x80; }
	}
};

Table Built (Layout l)
{
	Table t;
	Findings f;
	REQUIRE (t.Parse (Table::BuiltIn (), f));
	REQUIRE (f.empty ());
	t.Use (l);
	return t;
}

Command Go (const Table &t, std::initializer_list<const char*> keys, Levels now = Levels (), bool fine = false, double dt = 0.1, bool moving = false)
{
	Table::Context c;
	c.moving = moving;
	return Fly (t, Down (keys).k, c, now, fine, dt);
}

} // namespace

TEST_CASE ("Off, it does nothing", "[hold]")
{
	Sim s;
	s.w = Vec {0.1, 0, 0};
	const Vec l = s.Step (0.02, Vec {0, 0.5, 0});
	CHECK (l.x == 0); CHECK (l.y == 0.5); CHECK (l.z == 0);
}

TEST_CASE ("Stops the rotation and stays there", "[hold]")
{
	for (double dt : {0.005, 0.02, 0.1, 0.5}) {
		INFO ("step " << dt);
		Sim s;
		s.w = Vec {0.2, -0.1, 0.3};
		s.hold.Set (true);
		s.Run (20, dt);
		CHECK (s.Rate () < 0.05 * DEG);
		REQUIRE (s.hold.Holding ());
		const Mat at = s.rot;
		s.Run (600, dt);
		CHECK (Sim::Between (at, s.rot) < 0.1 * DEG);
		CHECK (s.Rate () < 0.02 * DEG);
	}
}

TEST_CASE ("Comes back after a push", "[hold]")
{
	for (double dt : {0.005, 0.02, 0.1, 0.5}) {
		INFO ("step " << dt);
		Sim s;
		s.hold.Set (true);
		s.Run (2, dt);
		REQUIRE (s.hold.Holding ());
		const Mat at = s.rot;
		s.w = Vec {0.15, 0.1, -0.2};
		double worst = 0, late = 0;
		for (int i = 0; i < (int)(60 / dt); i++) {
			s.Step (dt);
			const double e = Sim::Between (at, s.rot);
			worst = std::fmax (worst, e);
			if (i * dt > 40) late = std::fmax (late, e);
		}
		CHECK (worst > 2 * DEG);
		CHECK (late < 0.1 * DEG);
	}
}

TEST_CASE ("Holds against a steady pull", "[hold]")
{
	Sim s;
	s.hold.Set (true);
	s.Run (2, 0.02);
	const Mat at = s.rot;
	for (int i = 0; i < 5000; i++) { s.w.x += 0.02 * 0.02; s.Step (0.02); }     // (a tenth of what its thrusters give)
	CHECK (Sim::Between (at, s.rot) < 1.5 * DEG);
}

TEST_CASE ("The pilot turns it, and it holds the new attitude", "[hold]")
{
	Sim s;
	s.hold.Set (true);
	s.Run (2, 0.02);
	const Mat before = s.rot;
	s.Run (2, 0.02, Vec {1, 0, 0});
	CHECK (!s.hold.Holding ());
	CHECK (s.w.x > 0.3);
	s.Run (20, 0.02);
	REQUIRE (s.hold.Holding ());
	CHECK (Sim::Between (before, s.rot) > 10 * DEG);
	const Mat at = s.rot;
	s.Run (100, 0.02);
	CHECK (Sim::Between (at, s.rot) < 0.1 * DEG);
}

TEST_CASE ("A half turn is found back too", "[hold]")
{
	Sim s;
	s.hold.Set (true);
	s.Run (1, 0.02);
	const Mat at = s.rot;
	for (double a : {90.0, 150.0, 179.9, 180.0}) {
		INFO (a);
		s.w = Vec {0, a * DEG, 0};
		s.Turn (1);
		s.w = Vec ();
		CHECK (Sim::Between (at, s.rot) > (a - 1) * DEG);
		s.Run (200, 0.02);
		CHECK (Sim::Between (at, s.rot) < 0.1 * DEG);
	}
}

TEST_CASE ("An axis without thrusters is left alone", "[hold]")
{
	Sim s;
	s.acc = Vec {0.2, 0, 0.3};
	s.w = Vec {0.1, 0.05, 0.1};
	s.hold.Set (true);
	for (int i = 0; i < 3000; i++) CHECK (s.Step (0.02).y == 0);
	CHECK (std::fabs (s.w.x) < 6 * DEG);
	CHECK (s.w.y == 0.05);
}

TEST_CASE ("At rest it burns next to nothing", "[hold]")
{
	Sim s;
	s.w = Vec {0.1, 0.1, 0.1};
	s.hold.Set (true);
	s.Run (60, 0.02);
	s.burn = 0;
	s.Run (600, 0.02);
	CHECK (s.burn < 0.6);
}

TEST_CASE ("Held keys turn and move", "[fly]")
{
	const Table k = Built (KERBAL), o = Built (ORBITER);
	Command c = Go (k, {"W", "A", "E", "H", "I", "L"});
	CHECK (c.turn.x == -1); CHECK (c.turn.y == -1); CHECK (c.turn.z == -1);
	CHECK (c.move.z == 1); CHECK (c.move.y == -1); CHECK (c.move.x == 1);
	c = Go (k, {"W", "S"});
	CHECK (c.turn.x == 0);
	c = Go (k, {"W", "N"}, Levels (), true);
	CHECK (c.turn.x == Approx (-0.1)); CHECK (c.move.z == Approx (-0.1));
	c = Go (o, {"Num 8"});
	CHECK (c.turn.x == -1); CHECK (c.move.y == 0);
	c = Go (o, {"Num 8"}, Levels (), false, 0.1, true);
	CHECK (c.turn.x == 0); CHECK (c.move.y == -1);
	c = Go (o, {"Num 8", "LCtrl"});
	CHECK (c.turn.x == Approx (-0.1));
}

TEST_CASE ("Throttle and retro", "[fly]")
{
	const Table k = Built (KERBAL), o = Built (ORBITER);
	Levels l;
	l.main = 0.5, l.hover = 0.5;
	CHECK (Go (k, {"LShift"}, l).main == Approx (0.52));
	CHECK (Go (k, {"LCtrl"}, l).main == Approx (0.48));
	CHECK (Go (k, {"PgUp"}, l).hover == Approx (0.52));
	CHECK (Go (k, {"PgDn", "LShift"}, l).hover == Approx (0.48));
	l.main = 0.01;
	Command c = Go (k, {"LCtrl"}, l);
	CHECK (c.main == 0); CHECK (c.retro == 0);
	l.main = 0;
	CHECK (Go (k, {"LCtrl"}, l).retro == 0);                 // (it stops at zero: the retros have their own keys)
	CHECK (Go (k, {"Home"}, l).retro == Approx (0.02));
	l.retro = 0.5;
	CHECK (Go (k, {"End"}, l).retro == Approx (0.48));
	CHECK (Go (k, {"LShift"}, l).retro == 0.5);

	l.retro = 0;                                               // Orbiter: one lever, as it was
	CHECK (Go (o, {"LCtrl", "Num -"}, l).retro == Approx (0.02));
	l.retro = 0.5;
	c = Go (o, {"LCtrl", "Num +"}, l);
	CHECK (c.retro == Approx (0.48)); CHECK (c.main == 0);
	c = Go (o, {"Num +"}, l);
	CHECK (c.mainFull); CHECK (c.retro == 0.5);
	CHECK (!Go (k, {"Num +"}, l).mainFull);
	l.main = 1;
	CHECK (Go (k, {"LShift"}, l, false, 10).main == 1);
}

TEST_CASE ("Trim and brakes", "[fly]")
{
	const Table k = Built (KERBAL), o = Built (ORBITER);
	Levels l;
	l.trim = 0.5;
	CHECK (Go (k, {"LAlt", "S"}, l).trim == Approx (0.525));
	CHECK (Go (k, {"LAlt", "W"}, l).trim == Approx (0.475));
	CHECK (Go (k, {"LAlt", "W"}, l).turn.x == 0);
	Command c = Go (k, {"B"});
	CHECK (c.brake[0] == 1); CHECK (c.brake[1] == 1);
	c = Go (k, {"LAlt", ","});
	CHECK (c.brake[0] == 1); CHECK (c.brake[1] == 0);
	c = Go (o, {"."});
	CHECK (c.brake[0] == 0); CHECK (c.brake[1] == 1);
	CHECK (Press ("trim_zero", l)); CHECK (l.trim == 0);
	CHECK (Press ("throttle_full", l)); CHECK (l.main == 1);
	l.hover = 0.3, l.retro = 0.2;
	CHECK (Press ("throttle_cut", l)); CHECK (l.main == 0); CHECK (l.retro == 0); CHECK (l.hover == 0.3);
	CHECK (!Press ("gear", l));
}
