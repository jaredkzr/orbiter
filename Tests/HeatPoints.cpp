// The temperatures of a hull's skin (Src/Orbiter/HeatPoints.h)
#include <catch2/catch_test_macros.hpp>
#include "HeatPoints.h"
#include <set>
using namespace heatpoints;

namespace {
Point Make (const char *name, Vector n, double r, double Tmax, std::vector<std::string> on, std::vector<std::string> behind = {})
{
	Point p; p.name = name; p.normal = n; p.radius = r; p.maxTemp = Tmax; p.on = on; p.behind = behind; return p;
}
Flow Entry (double rho, double v) { Flow f; f.rho = rho; f.speed = v; f.atmTemp = 220; f.dir = Vector (0, 0, 1); return f; }
struct Ship {
	Points hp; std::set<std::string> lost;
	int Fly (double t, const Flow &f, bool burns = true, double dt = 0.1) {
		for (double s = 0; s < t; s += dt) { int i = hp.Step (dt, f, [&](const std::string &n) { return lost.count (n) > 0; }, burns); if (i >= 0) return i; }
		return -1;
	}
};
Ship Nose ()
{
	Ship s;
	s.hp.Set ({Make ("cap", Vector (0, 0, 1), 0.4, 2900, {"petal"}), Make ("belly", Vector (0, -1, 0), 2, 2100, {"body"}),
		Make ("port", Vector (0, 0, 1), 0.6, 1400, {}, {"petal"}), Make ("bulkhead", Vector (0, 0, 1), 0.8, 1150, {"body"}, {"port"})});
	return s;
}
}

TEST_CASE("the side facing the flow is the hottest, a sharp edge hotter than a blunt one")
{
	CHECK(Share (1, 1) > Share (0.5, 1)); CHECK(Share (0.5, 1) > Share (0, 1)); CHECK(Share (0, 1) > Share (-1, 1));
	CHECK(Share (1, 0.3) > 1.5 * Share (1, 1)); CHECK(std::fabs (Share (1e-9, 1) - Share (-1e-9, 1)) < 1e-6);
}

TEST_CASE("a whole hull stands an entry, what is behind the skin stays cool")
{
	Ship s = Nose ();
	CHECK(s.Fly (1, Entry (0, 7600)) < 0);
	CHECK(s.Fly (400, Entry (5e-5, 7600)) < 0);
	CHECK(s.hp.Now (0).temp > 1500); CHECK(s.hp.Now (0).temp > s.hp.Now (1).temp + 300);
	CHECK(s.hp.Now (2).temp < 300); CHECK_FALSE(s.hp.Now (2).exposed);
}

TEST_CASE("a lost piece of the heat shield: it burns through from there inwards")
{
	Ship s = Nose (); const Flow f = Entry (5e-5, 7600);
	s.Fly (1, Entry (0, 7600)); s.lost.insert ("petal");
	CHECK(s.Fly (600, f) == 2); CHECK(s.hp.Now (2).burnt);
	CHECK(s.Fly (600, f) == 3);
	Ship c = Nose (); c.Fly (1, Entry (0, 7600)); c.lost.insert ("petal");   // (slow and low it holds)
	CHECK(c.Fly (600, Entry (0.02, 700)) < 0);
	Ship o = Nose (); o.Fly (1, Entry (0, 7600)); o.lost.insert ("petal");   // (nothing burns with the damage model off)
	CHECK(o.Fly (600, f, false) < 0); CHECK(o.hp.Now (2).temp > 1400);
}

TEST_CASE("a cover opened by the ship, long steps, and a scenario's temperatures")
{
	Ship s = Nose (); s.Fly (1, Entry (0, 7600)); s.hp.Now (2).open = true;
	s.Fly (60, Entry (5e-5, 7600), false); CHECK(s.hp.Now (2).temp > 600);
	Ship a = Nose (), b = Nose (); const Flow f = Entry (2e-5, 7600);
	a.Fly (1, Entry (0, 1)); b.Fly (1, Entry (0, 1));
	a.Fly (2000, f, false, 0.1); b.Fly (2000, f, false, 100);
	CHECK(std::fabs (a.hp.Now (0).temp - b.hp.Now (0).temp) < 10);
	s.hp.Now (3).burnt = true;
	Points r; r.Read (s.hp.Text ()); r.Set ({s.hp.At (0), s.hp.At (1), s.hp.At (2), s.hp.At (3)});   // (read before the points are known)
	CHECK(std::fabs (r.Now (2).temp - s.hp.Now (2).temp) < 1); CHECK(r.Now (3).burnt);
	const double T = r.Now (0).temp; r.Read ("3 1 2 3"); CHECK(r.Now (0).temp == T);
}
