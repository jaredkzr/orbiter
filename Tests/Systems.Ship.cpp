// Systems engine: ShipSystems controls, presets, replay events and save lines.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "ShipSystems.h"

using namespace osys;
using Catch::Approx;

namespace {
std::string Fixture() { return std::string(SYSTEMS_FIXTURES) + "/full.json"; }

void Load(ShipSystems& s)
{
	Description d; std::string err;
	REQUIRE(LoadDescriptionFile(Fixture(), d, err));
	REQUIRE(s.Load(d, err));
}

Environment Sunlit()
{
	Environment e;
	e.sunFlux = 1361; e.sunDir = {0, 1, 0};
	e.planetDir = {0, -1, 0}; e.planetIR = 230; e.albedoFlux = 300;
	return e;
}

// the part of the state that save lines carry, for comparisons
std::vector<std::string> State(const ShipSystems& s) { return s.SaveLines(); }
} // namespace

TEST_CASE("unknown control refused, nothing logged", "[systems][ship]")
{
	ShipSystems s; Load(s);
	CHECK_FALSE(s.SetControl("nope", 1, 0));
	CHECK(s.TakeEvents().empty());
}

TEST_CASE("out of range clamps", "[systems][ship]")
{
	ShipSystems s; Load(s);
	CHECK(s.SetControl("bat_a", 5, 0));
	CHECK(s.Control("bat_a") == 1);
	CHECK(s.SetControl("bat_a", 0.4, 0));
	CHECK(s.Control("bat_a") == 0); // positions round
	CHECK(s.SetControl("cabin_temp_set", 400, 0));
	CHECK(s.Control("cabin_temp_set") == 300);
	CHECK(s.SetControl("cabin_temp_set", -1, 0));
	CHECK(s.Control("cabin_temp_set") == 285);
}

TEST_CASE("same value logs nothing", "[systems][ship]")
{
	ShipSystems s; Load(s);
	CHECK(s.SetControl("bat_a", 0, 0)); // already 0
	CHECK(s.TakeEvents().empty());
}

TEST_CASE("cold preset leaves ship dark; running preset powers it", "[systems][ship]")
{
	ShipSystems s; Load(s);
	REQUIRE(s.ApplyPreset("cold", 0));
	s.Step(0, 1, Sunlit());
	CHECK_FALSE(s.Elec().LoadPowered("avionics"));
	REQUIRE(s.ApplyPreset("running", 1));
	CHECK(s.Elec().FuelCellState("fc1") == Electrical::FcState::On);
	s.Step(1, 1, Sunlit());
	CHECK(s.Elec().LoadPowered("avionics"));
	CHECK(s.Elec().LoadPowered("scrubber"));
	CHECK_FALSE(s.ApplyPreset("nope", 2));
}

TEST_CASE("quick start never touches stores, temps, gas, crew", "[systems][ship]")
{
	ShipSystems s; Load(s);
	s.SetFailuresEnabled(true);
	s.Step(0, 600, Sunlit()); // cold ship, some state
	double mass = s.TotalStoreMass();
	double cabinT = s.Therm().Temp("cabin");
	double co2 = s.Air().PCO2("cabin");
	CrewStatus crew = s.Warn().Crew();
	REQUIRE(s.ApplyPreset("running", 600));
	CHECK(s.TotalStoreMass() == mass);
	CHECK(s.Therm().Temp("cabin") == cabinT);
	CHECK(s.Air().PCO2("cabin") == co2);
	CHECK(s.Warn().Crew() == crew);
}

TEST_CASE("preset and controls refused when incapacitated", "[systems][ship]")
{
	ShipSystems s; Load(s);
	s.SetFailuresEnabled(true);
	s.Warn().SetCrew(CrewStatus::Incapacitated, 0, 0, 0, "test");
	CHECK_FALSE(s.ApplyPreset("running", 0));
	CHECK_FALSE(s.SetControl("bat_a", 1, 0));
	CHECK(s.TakeEvents().empty());
}

TEST_CASE("events drain in order", "[systems][ship]")
{
	ShipSystems s; Load(s);
	s.SetControl("bat_a", 1, 10);
	s.SetControl("avionics", 1, 11);
	s.SetControl("cabin_temp_set", 290, 12.5);
	auto ev = s.TakeEvents();
	REQUIRE(ev.size() == 3);
	CHECK(ev[0].id == "bat_a"); CHECK(ev[0].simt == 10); CHECK(ev[0].value == 1);
	CHECK(ev[2].id == "cabin_temp_set"); CHECK(ev[2].value == 290);
	CHECK(s.TakeEvents().empty());
}

TEST_CASE("a preset is one replayable event", "[systems][ship]")
{
	ShipSystems s; Load(s);
	s.ApplyPreset("running", 5);
	auto ev = s.TakeEvents();
	REQUIRE(ev.size() == 1);
	CHECK(ev[0].id == "@preset:running");
}

TEST_CASE("save and load round trip", "[systems][ship]")
{
	ShipSystems a; Load(a);
	a.SetFailuresEnabled(true);
	a.ApplyPreset("running", 0);
	double t = 0;
	for (int i = 0; i < 120; i++, t += 60) {
		if (i == 30) a.SetControl("rad_deploy", 1, t);
		if (i == 60) a.SetControl("scrubber", 0, t);
		a.Step(t, 60, Sunlit());
	}
	auto lines = a.SaveLines();
	ShipSystems b; Load(b);
	b.SetFailuresEnabled(true);
	for (auto& l : lines) CHECK(b.ParseLine(l));
	CHECK(b.SaveLines() == lines);
	for (int i = 0; i < 60; i++, t += 60) { a.Step(t, 60, Sunlit()); b.Step(t, 60, Sunlit()); }
	CHECK(b.SaveLines() == a.SaveLines());
}

TEST_CASE("foreign save lines are ignored", "[systems][ship]")
{
	ShipSystems s; Load(s);
	auto before = s.SaveLines();
	CHECK_FALSE(s.ParseLine("SYS STORE nope 5"));
	CHECK_FALSE(s.ParseLine("SYS NODE cabin abc"));
	CHECK_FALSE(s.ParseLine("SYS NODE cabin nan"));
	CHECK_FALSE(s.ParseLine("SYS WHAT 1"));
	CHECK_FALSE(s.ParseLine("SYS CTRL bat_a"));
	CHECK_FALSE(s.ParseLine(""));
	CHECK_FALSE(s.ParseLine("THRUSTER 1 2"));
	CHECK(s.SaveLines() == before);
}

TEST_CASE("replay by events reproduces state", "[systems][ship]")
{
	auto script = [](ShipSystems& s, double t) {
		if (t == 0) s.ApplyPreset("running", t);
		if (t == 600) s.SetControl("rad_deploy", 1, t);
		if (t == 1800) s.SetControl("cabin_temp_set", 290, t);
		if (t == 3000) s.SetControl("o2_reg", 0, t);
	};
	ShipSystems a; Load(a);
	std::vector<ControlEvent> log;
	for (double t = 0; t < 7200; t += 60) {
		script(a, t);
		for (auto& e : a.TakeEvents()) log.push_back(e);
		a.Step(t, 60, Sunlit());
	}
	ShipSystems b; Load(b);
	size_t k = 0;
	for (double t = 0; t < 7200; t += 60) {
		while (k < log.size() && log[k].simt <= t) b.ApplyEvent(log[k++]);
		b.Step(t, 60, Sunlit());
	}
	CHECK(b.SaveLines() == a.SaveLines());
}

TEST_CASE("total store mass reports the engine's stores", "[systems][ship]")
{
	ShipSystems s; Load(s);
	CHECK(s.TotalStoreMass() == Approx(120 + 15 + 50));
}

namespace {
// two cabins, each with its heater; one master switch, or none at all
std::string Heaters(const char* control)
{
	std::string c = control;
	std::string ctl = c.empty() ? "" : R"(,"control":")" + c + R"(")";
	return R"({"format":1,
	 "controls":[{"id":"heat","positions":2,"initial":1},{"id":"set","min":285,"max":300,"initial":294}],
	 "electrical":{"buses":[{"id":"m"}],
	  "sources":[{"id":"bat","type":"battery","bus":"m","capacity_Wh":100000,"maxRate":10000}],
	  "loads":[{"id":"h1","bus":"m","power":1000,"heatNode":"warm")" + ctl + R"(},
	           {"id":"h2","bus":"m","power":1000,"heatNode":"cool")" + ctl + R"(}]},
	 "thermal":{"nodes":[{"id":"warm","capacity":2e4,"initial":300},{"id":"cool","capacity":2e4,"initial":250}],
	  "heaters":[{"node":"warm","load":"h1","setControl":"set","band":1},{"node":"cool","load":"h2","setControl":"set","band":1}]}})";
}
}

TEST_CASE("a heater without a switch still obeys its thermostat", "[systems][ship][review]")
{
	ShipSystems s; Description d; std::string err;
	REQUIRE(LoadDescription(Heaters(""), d, err)); REQUIRE(s.Load(d, err));
	for (double t = 0; t < 3600; t += 10) { s.Step(t, 10, Environment{}); CHECK_FALSE(s.Elec().LoadPowered("h1")); }
	CHECK(s.Therm().Temp("warm") <= 300 + 1e-9); // its heater never ran
	CHECK(s.Therm().Temp("cool") > 292);
	CHECK(s.Therm().Temp("cool") < 296);         // and this one stopped at the set point
}

TEST_CASE("heaters on one master switch each follow their own thermostat", "[systems][ship][review]")
{
	ShipSystems s; Description d; std::string err;
	REQUIRE(LoadDescription(Heaters("heat"), d, err)); REQUIRE(s.Load(d, err));
	for (double t = 0; t < 3600; t += 10) s.Step(t, 10, Environment{});
	CHECK(s.Therm().Temp("cool") > 292);
	CHECK(s.Therm().Temp("warm") <= 300 + 1e-9);
	s.SetControl("heat", 0, 3600);
	double cool = s.Therm().Temp("cool");
	s.Step(3600, 10, Environment{});
	CHECK_FALSE(s.Elec().LoadPowered("h2"));
	CHECK(s.Therm().Temp("cool") <= cool);
}

TEST_CASE("a load shed for lack of power raises a caution", "[systems][ship][review]")
{
	ShipSystems s; Description d; std::string err;
	REQUIRE(LoadDescription(R"({"format":1,
	 "electrical":{"buses":[{"id":"m"}],
	  "sources":[{"id":"sa","type":"solar","bus":"m","area":1,"efficiency":1,"normal":[0,1,0]}],
	  "loads":[{"id":"av","bus":"m","power":600,"priority":1},{"id":"pump","bus":"m","power":500,"priority":2}]}})", d, err));
	REQUIRE(s.Load(d, err));
	Environment e; e.sunFlux = 1000; e.sunDir = {0, 1, 0};
	s.Step(0, 1, e);
	bool found = false;
	for (auto& a : s.Warn().Active())
		if (a.code == "LOAD_SHED:pump") { found = true; CHECK(a.level == AlertLevel::Caution); CHECK(a.text == "PUMP NO POWER"); }
	CHECK(found);
	CHECK(s.Warn().MasterCaution());
}
