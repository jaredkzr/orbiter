// [basebuilder] M6: the launch model's pure parts (Src/Orbiter/Launch.h): the
// state of a requested orbit, a runway's start, a ship's fit on a pad, names.

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Launch.h"
#include <cmath>
#include <set>

using Catch::Approx;

namespace {
const double MU = 4.9048695e12, R = 1737.4e3, DEG = 180.0 / 3.14159265358979323846;
// (Orbiter's frames are left-handed: crossp (vel, pos) points to the north pole for a prograde orbit)
Vector H (const Vector &p, const Vector &v) { return crossp (v, p).unit (); }
} // namespace

TEST_CASE ("A circular orbit", "[OrbitCircular]")
{
	launch::OrbitRequest q;
	q.altKm = 100;
	Vector p, v;
	std::string err;
	REQUIRE (launch::OrbitState (MU, R, q, p, v, err));
	CHECK (p.length () == Approx (R + 100e3));
	CHECK (v.length () == Approx (std::sqrt (MU / (R + 100e3))).epsilon (1e-6));
	CHECK (p.y == Approx (0).margin (1e-6));
	CHECK (v.y == Approx (0).margin (1e-9));
	CHECK (H (p, v).y == Approx (1)); // (prograde: east)
}

TEST_CASE ("An orbit by apoapsis and periapsis", "[OrbitApPe]")
{
	launch::OrbitRequest q;
	q.apPe = true, q.apKm = 500, q.peKm = 100;
	Vector p, v;
	std::string err;
	REQUIRE (launch::OrbitState (MU, R, q, p, v, err));
	double a = R + 300e3, r = R + 100e3;
	CHECK (p.length () == Approx (r));
	CHECK (v.length () == Approx (std::sqrt (MU * (2 / r - 1 / a))).epsilon (1e-9));
}

TEST_CASE ("An inclined orbit", "[OrbitInclined]")
{
	launch::OrbitRequest q;
	q.altKm = 200, q.incDeg = 51.6, q.lanDeg = 40;
	Vector p, v;
	std::string err;
	REQUIRE (launch::OrbitState (MU, R, q, p, v, err));
	CHECK (std::acos (H (p, v).y) * DEG == Approx (51.6));
	CHECK (std::atan2 (p.z, p.x) * DEG == Approx (40)); // (it starts at its ascending node)
	CHECK (p.y == Approx (0).margin (1e-6));
	CHECK (v.y > 0); // (going north)
}

TEST_CASE ("A retrograde orbit", "[OrbitRetrograde]")
{
	launch::OrbitRequest q;
	q.altKm = 200, q.incDeg = 120;
	Vector p, v;
	std::string err;
	REQUIRE (launch::OrbitState (MU, R, q, p, v, err));
	CHECK (std::acos (H (p, v).y) * DEG == Approx (120));
}

TEST_CASE ("Orbits that cannot fly", "[OrbitRefused]")
{
	launch::OrbitRequest q;
	Vector p, v;
	std::string err;
	q.apPe = true, q.apKm = 100, q.peKm = -10;
	CHECK_FALSE (launch::OrbitState (MU, R, q, p, v, err));
	CHECK (err == "periapsis under the surface");
	q.apKm = 100, q.peKm = 200;
	CHECK_FALSE (launch::OrbitState (MU, R, q, p, v, err));
	CHECK (err == "apoapsis below periapsis");
	q.apPe = false, q.altKm = 0;
	CHECK_FALSE (launch::OrbitState (MU, R, q, p, v, err));
	CHECK (err == "periapsis under the surface");
}

TEST_CASE ("A runway's start", "[RunwayStart]")
{
	double lng, lat, hdg;
	launch::RunwayStart (0, 0, 0.001, 0, 1e6, 100, lng, lat, hdg);
	CHECK (lat == Approx (0).margin (1e-12));
	CHECK (lng == Approx (100 / 1e6));
	CHECK (hdg == Approx (3.14159265358979323846 / 2));
	launch::RunwayStart (0, 0.001, 0, 0, 1e6, 100, lng, lat, hdg); // (south)
	CHECK (lat == Approx (0.001 - 100 / 1e6));
	CHECK (std::fabs (hdg) == Approx (3.14159265358979323846));
}

TEST_CASE ("A ship on a pad", "[Fits]")
{
	CHECK (launch::Fits (17.5, 1.0));
	CHECK_FALSE (launch::Fits (17.5, 0.4));
	CHECK (launch::Fits (40.0, 1.0));
}

TEST_CASE ("Ship names", "[UniqueName]")
{
	std::set<std::string> taken { "DeltaGlider-1" };
	auto t = [&](const std::string &n) { return taken.count (n) > 0; };
	CHECK (launch::UniqueName ("Vessels/DeltaGlider", t) == "DeltaGlider-2");
	CHECK (launch::UniqueName ("Meridian", t) == "Meridian-1");
	CHECK (launch::UniqueName ("Meridian/S1", t) == "S1-1");
}
