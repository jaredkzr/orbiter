// [basebuilder] M6: the launch model's pure parts (Src/Orbiter/Launch.h): the
// state of a requested orbit, a runway's start, a ship's fit on a pad, names.

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Launch.h"
#include <algorithm>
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

TEST_CASE ("A place on an orbit, and the orbit of a state", "[OrbitRoundTrip]")
{
	for (double inc : { 0.0, 28.5, 90.0, 120.0 }) for (double ap : { 200.0, 900.0 }) for (double lan : { 0.0, 40.0, 310.0 }) for (double w : { 0.0, 75.0, 260.0 }) for (double ta : { 0.0, 100.0, 330.0 }) {
		launch::OrbitRequest q, b;
		q.apPe = true, q.apKm = ap, q.peKm = 200, q.incDeg = inc, q.lanDeg = lan, q.argpDeg = w, q.anomDeg = ta;
		Vector p, v, p2, v2;
		std::string err;
		REQUIRE (launch::OrbitState (MU, R, q, p, v, err));
		REQUIRE (launch::OrbitOf (MU, R, p, v, b));
		CHECK (b.apKm == Approx (ap).margin (1e-5));
		CHECK (b.peKm == Approx (200).margin (1e-5));
		CHECK (b.incDeg == Approx (inc).margin (1e-5));
		// (the angles are not each defined on a circle or over the equator: the state they give is)
		REQUIRE (launch::OrbitState (MU, R, b, p2, v2, err));
		CHECK ((p2 - p).length () < 0.1);
		CHECK ((v2 - v).length () < 1e-4);
		if (inc > 0 && ap > 200) {
			CHECK (std::remainder (b.lanDeg - lan, 360.0) == Approx (0).margin (1e-5));
			CHECK (std::remainder (b.argpDeg - w, 360.0) == Approx (0).margin (1e-4));
			CHECK (std::max ({ b.lanDeg, b.argpDeg, b.anomDeg }) < 359.9999999);
			CHECK (std::remainder (b.anomDeg - ta, 360.0) == Approx (0).margin (1e-4));
		}
	}
}

TEST_CASE ("States that are on no closed orbit", "[OrbitOpen]")
{
	launch::OrbitRequest q;
	const double r = R + 100e3, esc = std::sqrt (2 * MU / r);
	CHECK_FALSE (launch::OrbitOf (MU, R, Vector (r, 0, 0), Vector (0, 0, 1.01 * esc), q));
	CHECK_FALSE (launch::OrbitOf (MU, R, Vector (r, 0, 0), Vector (10, 0, 0), q)); // (straight up)
}
