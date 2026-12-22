// Systems engine: long runs at time warp, readable degradation, mass accounting.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "ShipSystems.h"
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>

using namespace osys;
using Catch::Approx;

namespace {
std::string FixtureText()
{
	std::ifstream f(std::string(SYSTEMS_FIXTURES) + "/full.json");
	std::stringstream ss; ss << f.rdbuf();
	return ss.str();
}

void Load(ShipSystems& s, const std::string& json)
{
	Description d; std::string err;
	REQUIRE(LoadDescription(json, d, err));
	REQUIRE(s.Load(d, err));
	s.SetFailuresEnabled(true);
}

// low orbit: 90 min period, 55 min in sunlight. A step's environment is the
// average over the step (what a host must pass at time warp: a sample would alias).
Environment Orbit(double t, double dt)
{
	auto sunTime = [](double a) { // seconds of sunlight in [0, a)
		double whole = std::floor(a / 5400.0);
		return whole * 3300.0 + std::min(a - whole * 5400.0, 3300.0);
	};
	double f = (sunTime(t + dt) - sunTime(t)) / dt;
	Environment e;
	e.sunFlux = 1361 * f;
	e.sunDir = {0, 1, 0};
	e.planetDir = {0, -1, 0}; e.planetIR = 230; e.albedoFlux = 300 * f;
	return e;
}

void CheckSane(const ShipSystems& s)
{
	for (auto& id : s.Therm().NodeIds()) {
		double T = s.Therm().Temp(id);
		CHECK(std::isfinite(T));
		CHECK(T >= 3);
		CHECK(T <= 5000);
	}
	for (auto& v : s.Air().VolumeIds()) {
		CHECK(std::isfinite(s.Air().Pressure(v)));
		CHECK(s.Air().PO2(v) >= 0);
		CHECK(s.Air().PCO2(v) >= 0);
	}
	for (size_t i = 0; i < s.Store().Count(); i++) CHECK(s.Store().Mass((int)i) >= 0);
	for (auto& b : s.Elec().BatteryIds()) { CHECK(s.Elec().BatterySoc(b) >= 0); CHECK(s.Elec().BatterySoc(b) <= 1); }
}
} // namespace

TEST_CASE("orbit day-night cycle at warp", "[systems][longrun]")
{
	const std::string json = FixtureText();
	ShipSystems coarse, fine;
	Load(coarse, json); Load(fine, json);
	coarse.ApplyPreset("running", 0); fine.ApplyPreset("running", 0);
	coarse.SetControl("rad_deploy", 1, 0); fine.SetControl("rad_deploy", 1, 0);

	double t = 0;
	for (; t < 86400 - 1e-6; t += 10) fine.Step(t, 10, Orbit(t, 10));
	double tc = 0;
	const double big = 1800; // 48 steps a day, so day 1 is on a step boundary
	for (; tc < 86400 - 1e-6; tc += big) coarse.Step(tc, big, Orbit(tc, big));
	CheckSane(coarse);
	CHECK(coarse.Therm().Temp("cabin") == Approx(fine.Therm().Temp("cabin")).margin(2.0));
	CHECK(coarse.Air().PCO2("cabin") == Approx(fine.Air().PCO2("cabin")).epsilon(0.05));

	for (; tc < 14 * 86400 - 1e-6; tc += big) coarse.Step(tc, big, Orbit(tc, big));
	CheckSane(coarse);
}

TEST_CASE("ship that is never managed degrades readably", "[systems][longrun]")
{
	ShipSystems s;
	Load(s, FixtureText());
	s.ApplyPreset("running", 0);
	s.SetControl("fc1", 0, 0); // batteries only, nobody watching
	s.SetControl("sa", 0, 0);
	double warnSince = -1, t = 0;
	for (; t < 3 * 86400 && s.Warn().Crew() == CrewStatus::Nominal; t += 10) {
		s.Step(t, 10, Orbit(t, 10));
		if (s.Warn().MasterWarning()) { if (warnSince < 0) warnSince = t; }
		else warnSince = -1;
	}
	REQUIRE(s.Warn().Crew() != CrewStatus::Nominal);
	REQUIRE(warnSince >= 0);
	CHECK(t - warnSince >= 60);
	CHECK_FALSE(s.Warn().CrewReason().empty());
	CheckSane(s);
}

TEST_CASE("store mass falls by what was consumed", "[systems][longrun]")
{
	std::string json = FixtureText();
	const std::string leak = R"("leaks": [ {"volume":"cabin","area":4e-9} ])";
	REQUIRE(json.find(leak) != std::string::npos);
	json.replace(json.find(leak), leak.size(), R"("leaks": [])");
	ShipSystems s;
	Load(s, json);
	s.ApplyPreset("running", 0);
	const double m0 = s.TotalStoreMass();
	double nO2, nCO2, nIn, T;
	s.Air().GetMoles("cabin", nO2, nCO2, nIn, T);
	const double cabinO2_0 = nO2 * kMolarO2;
	double fcJ = 0;
	const double dt = 60;
	for (double t = 0; t < 86400 - 1e-6; t += dt) {
		s.Step(t, dt, Orbit(t, dt));
		fcJ += s.Elec().SourceOutput("fc1") * dt;
	}
	s.Air().GetMoles("cabin", nO2, nCO2, nIn, T);
	const double crewO2 = 2 * Cabin::kO2PerPersonDay;
	const double regulated = (nO2 * kMolarO2 - cabinO2_0) + crewO2;
	const double fuelCell = fcJ * (7.9e-8 + 1.0e-8);
	CHECK(m0 - s.TotalStoreMass() == Approx(regulated + fuelCell).epsilon(1e-6));
}

TEST_CASE("the cabin thermostat holds at warp", "[systems][longrun][review]")
{
	for (double dt : {10.0, 600.0, 3600.0}) {
		for (double flux : {600.0, 700.0, 800.0}) {
			INFO("dt " << dt << " flux " << flux);
			ShipSystems s;
			Load(s, FixtureText());
			s.ApplyPreset("running", 0);
			Environment e; e.sunFlux = flux; e.sunDir = {0, 1, 0};
			double lo = 1e9, hi = -1e9;
			bool cabinAlert = false;
			for (double t = 0; t < 3 * 86400 - 1e-6; t += dt) {
				s.Step(t, dt, e);
				if (t < 86400) continue;
				lo = std::min(lo, s.Therm().Temp("cabin"));
				hi = std::max(hi, s.Therm().Temp("cabin"));
				for (auto& a : s.Warn().Active()) if (a.code == "CABIN_COLD" || a.code == "CABIN_HOT") cabinAlert = true;
			}
			CHECK(lo > 291);
			CHECK(hi < 297);
			CHECK_FALSE(cabinAlert);
		}
	}
}

// ---- the DG-V's nuclear draft (Tests/Systems/dgv_nuclear.json) ----

namespace {
std::string DgvText()
{
	std::ifstream f(std::string(SYSTEMS_FIXTURES) + "/dgv_nuclear.json");
	std::stringstream ss; ss << f.rdbuf();
	return ss.str();
}
using Rx = Electrical::RxState;
}

TEST_CASE("DG-V two weeks in orbit on reactors", "[systems][longrun][reactor]")
{
	ShipSystems s;
	Load(s, DgvText());
	REQUIRE(s.ApplyPreset("running", 0));
	s.SetControl("rad_deploy", 1, 0);
	std::set<std::string> seen;
	auto step = [&](double t, double dt) {
		s.Step(t, dt, Orbit(t, dt));
		for (auto& a : s.Warn().Active()) seen.insert(a.code);
		CHECK(s.Elec().ReactorState("rx1") == Rx::On);
		CHECK(s.Elec().ReactorState("rx2") == Rx::On);
	};
	double t = 0;
	for (; t < 86400 - 1e-6; t += 60) step(t, 60);
	for (; t < 14 * 86400 - 1e-6; t += 3600) step(t, 3600);
	CheckSane(s);
	CHECK(seen.empty());
	if (!seen.empty()) for (auto& c : seen) WARN(c);
	CHECK(s.Warn().Crew() == CrewStatus::Nominal);
	int o2 = s.Store().Find("o2");
	CHECK(s.Store().Mass(o2) > 0.2 * s.Store().Capacity(o2));
	CHECK(s.Therm().Temp("rx1_core") < 620);
	CHECK(s.Therm().Temp("cabin") == Approx(294).margin(3));
}

TEST_CASE("DG-V radiator forgotten in orbit: reactors run hot and derate, no scram", "[systems][longrun][reactor]")
{
	ShipSystems s;
	Load(s, DgvText());
	REQUIRE(s.ApplyPreset("running", 0));
	s.SetControl("bay_power", 1, 0);
	bool hot = false, scram = false, shed = false;
	for (double t = 0; t < 3 * 86400 - 1e-6; t += 600) {
		s.Step(t, 600, Orbit(t, 600));
		for (auto& a : s.Warn().Active()) {
			if (a.code.rfind("RX_HOT", 0) == 0) hot = true;
			if (a.code.rfind("RX_SCRAM", 0) == 0) scram = true;
			if (a.code.rfind("LOAD_SHED", 0) == 0) shed = true;
		}
	}
	CheckSane(s);
	CHECK(hot);
	CHECK_FALSE(scram);
	CHECK_FALSE(shed);
	CHECK(s.Elec().ReactorCapacity("rx1") < 15000);
	CHECK(s.Elec().ReactorState("rx1") == Rx::On);
	CHECK(s.Elec().ReactorState("rx2") == Rx::On);
	CHECK(s.Therm().Temp("rx1_core") < 700);
	CHECK(s.Elec().BusPowered("ess"));
}

TEST_CASE("DG-V cold and dark to running by switches", "[systems][longrun][reactor]")
{
	ShipSystems s;
	Load(s, DgvText());
	REQUIRE(s.ApplyPreset("cold", 0));
	Environment e; e.atmPressure = 101325; e.atmTemp = 290; e.atmDensity = 1.2; // on the pad
	double t = 0;
	auto run = [&](double secs) { for (double end = t + secs; t < end - 1e-9; t += 10) s.Step(t, 10, e); };
	run(60);
	CHECK_FALSE(s.Elec().BusPowered("ess"));
	for (const char* c : {"bat", "tie_a_ess", "tie_b_ess", "avionics", "rx_pump", "cab_pump", "rx1", "rx2"}) { REQUIRE(s.SetControl(c, 1, t)); run(5); }
	CHECK(s.Elec().ReactorState("rx1") == Rx::Starting);
	CHECK(s.Elec().SourceOutput("bat") > 0); // the battery carries the start
	run(240);
	CHECK(s.Elec().ReactorState("rx1") == Rx::On);
	CHECK(s.Elec().ReactorState("rx2") == Rx::On);
	for (const char* c : {"tie_ab", "o2_reg", "scrubber", "cabin_heater", "lights"}) { REQUIRE(s.SetControl(c, 1, t)); run(5); }
	run(600);
	for (const char* b : {"main_a", "main_b", "ess"}) CHECK(s.Elec().BusPowered(b));
	CHECK(s.Elec().SourceOutput("bat") <= 1e-9); // reactors carry the ship and recharge the battery
	for (auto& a : s.Warn().Active()) { INFO(a.code); CHECK(a.code.rfind("RX_", 0) != 0); }
}

// ---- the DG-V's cabin as shipped (Src/Vessel/DeltaGliderV/Config/DeltaGliderV/systems.json) ----

namespace {
std::string ShippedText()
{
	std::ifstream f(DGV_SYSTEMS);
	std::stringstream ss; ss << f.rdbuf();
	return ss.str();
}
}

TEST_CASE("DG-V as shipped: the pilot and four passengers breathe well for a week", "[systems][longrun][cabin]")
{
	ShipSystems s;
	Load(s, ShippedText());
	REQUIRE(s.ApplyPreset("running", 0));
	s.SetControl("rad_deploy", 1, 0);
	s.Air().SetCrewCount(5);
	double co2 = 0, o2lo = 1e9, tlo = 1e9, thi = 0;
	std::set<std::string> seen;
	auto step = [&](double t, double dt) {
		s.Step(t, dt, Orbit(t, dt));
		co2 = std::max(co2, s.Air().PCO2("cabin"));
		o2lo = std::min(o2lo, s.Air().PO2("cabin"));
		tlo = std::min(tlo, s.Therm().Temp("cabin")); thi = std::max(thi, s.Therm().Temp("cabin"));
		for (auto& a : s.Warn().Active()) seen.insert(a.code);
	};
	double t = 0;
	for (; t < 86400 - 1e-6; t += 60) step(t, 60);
	for (; t < 7 * 86400 - 1e-6; t += 600) step(t, 600);
	INFO("CO2 max " << co2 << " Pa, O2 min " << o2lo << " Pa, cabin " << tlo << ".." << thi << " K");
	for (auto& c : seen) UNSCOPED_INFO(c);
	CHECK(co2 < 500);      // the first alert comes at 700
	CHECK(o2lo > 20000);
	CHECK(tlo > 291);
	CHECK(thi < 300);     // five people warm it 4 K over its set point in the sun; the alert comes at 303
	CHECK(seen.empty());
	CHECK(s.Warn().Crew() == CrewStatus::Nominal);
	int o2 = s.Store().Find("o2");
	CHECK(s.Store().Mass(o2) > 0.4 * s.Store().Capacity(o2));
}

TEST_CASE("DG-V as shipped: hours of air with the scrubber off", "[systems][longrun][cabin]")
{
	// the modelled cabin holds 8.7 m3: 4 kPa of CO2 is 0.63 kg, 15 h of one person's breath
	for (auto [people, hours] : {std::pair{1, 15.0}, std::pair{5, 3.0}}) {
		ShipSystems s;
		Load(s, ShippedText());
		REQUIRE(s.ApplyPreset("running", 0));
		s.SetControl("rad_deploy", 1, 0);
		s.SetControl("scrubber", 0, 0);
		s.Air().SetCrewCount(people);
		double t = 0;
		for (; t < 4 * 86400 && s.Air().PCO2("cabin") < 4000; t += 60) s.Step(t, 60, Orbit(t, 60));
		INFO(people << " aboard");
		CHECK(t / 3600 == Approx(hours).epsilon(0.05));
	}
}
