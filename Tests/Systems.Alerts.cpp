// Systems engine: alerts and crew status with the failures gate.
#include <catch2/catch_test_macros.hpp>
#include "Alerts.h"
#include "Description.h"
#include <algorithm>

using namespace osys;

namespace {
AlertInputs Nominal()
{
	AlertInputs in;
	in.hasCrewVolume = true;
	in.pO2 = 21000; in.pCO2 = 300; in.pressure = 101000; in.cabinTemp = 294;
	return in;
}

Alerts Make(const std::string& overrides = "{}")
{
	Description d; std::string err;
	REQUIRE(LoadDescription(R"({"format":1,"alerts":)" + overrides + "}", d, err));
	Alerts a; a.Init(d);
	return a;
}

const Alert* Find(const Alerts& a, const std::string& code)
{
	for (auto& x : a.Active()) if (x.code == code) return &x;
	return nullptr;
}
} // namespace

TEST_CASE("nominal cabin raises nothing", "[systems][alerts]")
{
	Alerts a = Make();
	a.Step(1, Nominal(), true);
	CHECK(a.Active().empty());
	CHECK_FALSE(a.MasterCaution());
	CHECK_FALSE(a.MasterWarning());
	CHECK(a.Crew() == CrewStatus::Nominal);
}

TEST_CASE("thresholds raise caution then warning", "[systems][alerts]")
{
	Alerts a = Make();
	AlertInputs in = Nominal();
	in.pCO2 = 800;
	a.Step(1, in, true);
	REQUIRE(Find(a, "CO2_HIGH"));
	CHECK(Find(a, "CO2_HIGH")->level == AlertLevel::Caution);
	CHECK(Find(a, "CO2_HIGH")->text == "CABIN CO2 HIGH");
	CHECK(a.MasterCaution());
	CHECK_FALSE(a.MasterWarning());
	in.pCO2 = 1100;
	a.Step(1, in, true);
	CHECK(Find(a, "CO2_HIGH")->level == AlertLevel::Warning);
	CHECK(a.MasterWarning());
}

TEST_CASE("low limits work downward", "[systems][alerts]")
{
	Alerts a = Make();
	AlertInputs in = Nominal();
	in.pO2 = 18000; in.pressure = 60000; in.cabinTemp = 285;
	a.Step(1, in, true);
	CHECK(Find(a, "O2_LOW")->level == AlertLevel::Caution);
	CHECK(Find(a, "PRESS_LOW")->level == AlertLevel::Caution);
	CHECK(Find(a, "CABIN_COLD")->level == AlertLevel::Caution);
	in.cabinTemp = 309;
	a.Step(1, in, true);
	CHECK(Find(a, "CABIN_HOT")->level == AlertLevel::Warning);
	CHECK_FALSE(Find(a, "CABIN_COLD"));
}

TEST_CASE("failures off never harms crew", "[systems][alerts]")
{
	Alerts a = Make();
	AlertInputs in = Nominal();
	in.pCO2 = 5000;
	a.Step(3600, in, false);
	CHECK(a.Crew() == CrewStatus::Nominal);
	CHECK(Find(a, "CO2_HIGH")->level == AlertLevel::Warning);
}

TEST_CASE("impaired after 60 s, recovers after 30 s clear", "[systems][alerts]")
{
	Alerts a = Make();
	AlertInputs bad = Nominal(); bad.pCO2 = 2500;
	for (int i = 0; i < 59; i++) a.Step(1, bad, true);
	CHECK(a.Crew() == CrewStatus::Nominal);
	a.Step(1, bad, true);
	CHECK(a.Crew() == CrewStatus::Impaired);
	for (int i = 0; i < 29; i++) a.Step(1, Nominal(), true);
	CHECK(a.Crew() == CrewStatus::Impaired);
	a.Step(1, Nominal(), true);
	CHECK(a.Crew() == CrewStatus::Nominal);
}

TEST_CASE("incapacitated after 120 s and stays", "[systems][alerts]")
{
	Alerts a = Make();
	AlertInputs bad = Nominal(); bad.pCO2 = 4100;
	for (int i = 0; i < 119; i++) a.Step(1, bad, true);
	CHECK(a.Crew() == CrewStatus::Impaired);
	a.Step(1, bad, true);
	CHECK(a.Crew() == CrewStatus::Incapacitated);
	CHECK(a.CrewReason().find("CO2") != std::string::npos);
	for (int i = 0; i < 600; i++) a.Step(1, Nominal(), true);
	CHECK(a.Crew() == CrewStatus::Incapacitated);
}

TEST_CASE("big step escalates", "[systems][alerts]")
{
	Alerts a = Make();
	AlertInputs bad = Nominal(); bad.pO2 = 9000;
	a.Step(3600, bad, true);
	CHECK(a.Crew() == CrewStatus::Incapacitated);
	CHECK(a.CrewReason().find("O2") != std::string::npos);
}

TEST_CASE("override from description", "[systems][alerts]")
{
	Alerts a = Make(R"({"CO2_HIGH":{"caution":500}})");
	AlertInputs in = Nominal(); in.pCO2 = 600;
	a.Step(1, in, true);
	REQUIRE(Find(a, "CO2_HIGH"));
	CHECK(Find(a, "CO2_HIGH")->level == AlertLevel::Caution);
}

TEST_CASE("bus dead alert names the bus", "[systems][alerts]")
{
	Alerts a = Make();
	AlertInputs in = Nominal();
	in.buses = {{"main_a", false, true}, {"ess", false, false}};
	a.Step(1, in, true);
	REQUIRE(Find(a, "BUS_DEAD:main_a"));
	CHECK(Find(a, "BUS_DEAD:main_a")->text == "BUS MAIN_A DEAD");
	CHECK(Find(a, "BUS_DEAD:main_a")->level == AlertLevel::Warning);
	CHECK_FALSE(Find(a, "BUS_DEAD:ess")); // nothing switched on there: a cold ship is quiet
}

TEST_CASE("battery and supply levels", "[systems][alerts]")
{
	Alerts a = Make();
	AlertInputs in = Nominal();
	in.batteries = {{"bat_a", 0.2}};
	in.o2Fraction = 0.04; in.h2Fraction = 0.5;
	a.Step(1, in, true);
	CHECK(Find(a, "BAT_LOW:bat_a")->level == AlertLevel::Caution);
	CHECK(Find(a, "BAT_LOW:bat_a")->text == "BATTERY BAT_A LOW");
	CHECK(Find(a, "O2_STORE_LOW")->level == AlertLevel::Warning);
	CHECK(Find(a, "O2_STORE_LOW")->text == "O2 SUPPLY LOW");
	CHECK_FALSE(Find(a, "H2_STORE_LOW"));
}

TEST_CASE("node hot uses its maxTemp", "[systems][alerts]")
{
	Alerts a = Make();
	AlertInputs in = Nominal();
	in.nodes = {{"avionics", 321, 330}, {"hull", 900, 0}};
	a.Step(1, in, true);
	REQUIRE(Find(a, "NODE_HOT:avionics"));
	CHECK(Find(a, "NODE_HOT:avionics")->level == AlertLevel::Caution);
	CHECK(Find(a, "NODE_HOT:avionics")->text == "AVIONICS HOT");
	CHECK_FALSE(Find(a, "NODE_HOT:hull"));
	in.nodes[0].temp = 331;
	a.Step(1, in, true);
	CHECK(Find(a, "NODE_HOT:avionics")->level == AlertLevel::Warning);
}

TEST_CASE("no crew volume means no cabin alerts", "[systems][alerts]")
{
	Alerts a = Make();
	AlertInputs in; // an uncrewed satellite
	a.Step(3600, in, true);
	CHECK(a.Active().empty());
	CHECK(a.Crew() == CrewStatus::Nominal);
}

TEST_CASE("Smoke harms those without a mask; a blown fuse and the ship's own alarms are alerts", "[alerts]")
{
	Description d;
	Alerts a;
	a.Init(d);
	AlertInputs in;
	in.hasCrewVolume = true; in.pO2 = 21000; in.pCO2 = 40; in.pressure = 101000; in.cabinTemp = 294;
	in.smoke = 1; in.blownLoads = {"fan"}; in.alarms = {{"CABIN_LEAK", AlertLevel::Caution, "CABIN LEAK"}};
	auto has = [&](const std::string& c) { for (auto& x : a.Active()) if (x.code == c) return true; return false; };
	a.Step(1, in, true);
	CHECK((has("SMOKE") && has("FUSE:fan") && has("CABIN_LEAK") && a.MasterWarning()));
	in.masked = true;
	for (int i = 0; i < 200; i++) a.Step(1, in, true);
	CHECK(a.Crew() == CrewStatus::Nominal);
	CHECK(has("SMOKE"));                                   // (it is still there to be seen)
	in.masked = false;
	for (int i = 0; i < 70; i++) a.Step(1, in, true);
	CHECK(a.Crew() == CrewStatus::Impaired);
	in.smoke = 0; in.masked = true; in.pressure = 20000;    // a mask is no suit
	Alerts b; b.Init(d);
	for (int i = 0; i < 130; i++) b.Step(1, in, true);
	CHECK(b.Crew() == CrewStatus::Incapacitated);
}
