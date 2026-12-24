// The satellite of the DG-V's bay as shipped (Config/DeltaGliderV/Systems/satellite.json): the engine's second user,
// nobody aboard; sun-tracking wings, the ship's power in the bay, walls round it.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "ShipSystems.h"
#include <cmath>
#include <set>

using namespace osys;
using Catch::Approx;

namespace {
void Load (ShipSystems &s, const char *preset)
{
	Description d; std::string err;
	const bool ok = LoadDescriptionFile (DGV_SATELLITE, d, err);
	INFO (err);
	REQUIRE (ok);
	REQUIRE (s.Load (d, err));
	REQUIRE (s.ApplyPreset (preset, 0));
}
// low orbit, 55 of 90 min in the sun; the mean of the step
Environment Orbit (double t, double dt, Vec3 sun)
{
	auto lit = [](double a) { const double n = std::floor (a / 5400); return n * 3300 + std::min (a - n * 5400, 3300.0); };
	Environment e;
	const double f = (lit (t + dt) - lit (t)) / dt;
	e.sunDir = sun.normalized (); e.sunFlux = 1361 * f;
	e.planetDir = {0, -1, 0}; e.planetIR = 230; e.albedoFlux = 300 * f;
	return e;
}
struct Range { double soc = 1, lo = 1e9, hi = 0; std::set<std::string> alerts; bool shed = false; };
Range Fly (ShipSystems &s, double from, double to, double dt, Vec3 sun)
{
	Range r;
	for (double t = from; t < to - 1e-6; t += dt) {
		s.Step (t, dt, Orbit (t, dt, sun));
		r.soc = std::min (r.soc, s.Elec ().BatterySoc ("bat"));
		for (const char *n : {"body", "battery"}) r.lo = std::min (r.lo, s.Therm ().Temp (n)), r.hi = std::max (r.hi, s.Therm ().Temp (n));
		for (auto &a : s.Warn ().Active ()) r.alerts.insert (a.code);
		r.shed |= !s.Elec ().ShedLoads ().empty ();
	}
	return r;
}
}

TEST_CASE ("a panel that turns about an axis follows the sun", "[systems][satellite]")
{
	ShipSystems s; Load (s, "running");
	s.SetControl ("wings_out", 1, 0); s.SetControl ("bat", 0, 0);
	auto power = [&](Vec3 sun) { // (what the wings could give: more loads than that are shed)
		Environment e; e.sunDir = sun.normalized (); e.sunFlux = 1361;
		s.Step (0, 1, e);
		return s.Elec ().SourceCapacity ("wing_r", e);
	};
	const double full = 2.85 * 0.28 * 1361;
	CHECK (power ({0, 1, 0}) == Approx (full));
	CHECK (power ({0, -1, 0}) == Approx (full));
	CHECK (power ({0, 1, 1}) == Approx (full));
	CHECK (power ({1, 1, 0}) == Approx (full * std::sqrt (0.5)));
	CHECK (power ({1, 0, 0}) == Approx (0).margin (1e-6));
}

TEST_CASE ("the satellite free, its wings out: two weeks in orbit", "[systems][satellite][longrun]")
{
	for (Vec3 sun : {Vec3{0, 1, 0}, Vec3{0, 0.2, 1}, Vec3{0.8, 0.6, 0}}) {
		ShipSystems s; Load (s, "running");
		s.SetControl ("wings_out", 1, 0);
		Range a = Fly (s, 0, 2 * 86400, 60, sun), b = Fly (s, 2 * 86400, 14 * 86400, 1800, sun);
		INFO ("sun " << sun.x << " " << sun.y << " " << sun.z << ": battery " << a.soc << " / " << b.soc << ", " << a.lo << ".." << a.hi << " K, warp " << b.lo << ".." << b.hi);
		for (auto &c : a.alerts) UNSCOPED_INFO (c);
		CHECK (a.soc > 0.6); CHECK (b.soc > 0.6);
		CHECK (a.lo > 270); CHECK (a.hi < 313); CHECK (b.lo > 270); CHECK (b.hi < 313);
		CHECK (a.alerts.empty ()); CHECK (b.alerts.empty ());
		CHECK_FALSE (a.shed); CHECK_FALSE (b.shed);
	}
}

TEST_CASE ("the satellite with its wings folded: hours, then dead; the wings bring it back", "[systems][satellite]")
{
	ShipSystems s; Load (s, "stowed");
	double t = 0;
	do s.Step (t, 60, Orbit (t, 60, {0, 1, 0})), t += 60; while (t < 5 * 86400 && s.Elec ().BusPowered ("main"));
	INFO (t / 3600 << " h");
	CHECK (t > 5 * 3600); CHECK (t < 24 * 3600);
	s.Step (t, 60, Orbit (t, 60, {0, 1, 0}));
	CHECK_FALSE (s.Elec ().LoadPowered ("computer"));
	s.SetControl ("wings_out", 1, t);
	Range r = Fly (s, 86400 * 5, 86400 * 5 + 6 * 5400, 60, {0, 1, 0});
	CHECK (s.Elec ().LoadPowered ("computer"));
	CHECK (s.Elec ().BatterySoc ("bat") > 0.5);
}

TEST_CASE ("the satellite in the bay: the ship keeps it charged and warm", "[systems][satellite]")
{
	ShipSystems s; Load (s, "stowed");
	s.Elec ().SetBatterySoc ("bat", 0.5);
	s.SetControl ("ext_power", 1, 0);
	Environment e; e.wallTemp = 285;                        // (doors shut: no sun, walls round it)
	for (double t = 0; t < 86400; t += 60) s.Step (t, 60, e);
	CHECK (s.Elec ().BatterySoc ("bat") == Approx (1).margin (1e-3));
	CHECK (s.Therm ().Temp ("body") > 283); CHECK (s.Therm ().Temp ("body") < 308);
	CHECK (s.Elec ().SourceOutput ("ship") >= 60);
	CHECK (s.Warn ().Active ().empty ());
	// its state goes through a save
	ShipSystems q; Load (q, "stowed");
	for (auto &l : s.SaveLines ()) { INFO (l); CHECK (q.ParseLine (l)); }
	CHECK (q.Therm ().Temp ("battery") == Approx (s.Therm ().Temp ("battery")));
	CHECK (q.Control ("ext_power") == 1);
}
