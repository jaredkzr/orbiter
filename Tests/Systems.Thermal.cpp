// Systems engine: thermal node network (implicit, warp-stable).
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Description.h"
#include "Thermal.h"
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

using namespace osys;
using Catch::Approx;

namespace {
struct Rig {
	Description d;
	Thermal th;
	std::map<std::string, double> ctl, heat;
	std::map<std::string, bool> powered;
	Environment env;
	explicit Rig(const std::string& json) {
		std::string err;
		REQUIRE(LoadDescription(json, d, err));
		th.Init(d);
		for (auto& c : d.controls) ctl[c.id] = c.initial;
	}
	void Step(double dt) {
		th.Step(dt, env,
			[this](const std::string& n) { auto it = heat.find(n); return it == heat.end() ? 0.0 : it->second; },
			[this](const std::string& c) { auto it = ctl.find(c); return it == ctl.end() ? 0.0 : it->second; },
			[this](const std::string& l) { auto it = powered.find(l); return it != powered.end() && it->second; });
	}
	void Run(double total, double dt) { for (double t = 0; t < total - 1e-9; t += dt) Step(dt); }
};

std::string Fixture() { return std::string(SYSTEMS_FIXTURES) + "/full.json"; }
} // namespace

TEST_CASE("isolated node holds temperature", "[systems][thermal]")
{
	Rig r(R"({"format":1,"thermal":{"nodes":[{"id":"a","capacity":1000,"initial":300}]}})");
	r.Run(36000, 3600);
	CHECK(r.th.Temp("a") == Approx(300));
}

TEST_CASE("conduction equalises", "[systems][thermal]")
{
	Rig r(R"({"format":1,"thermal":{"nodes":[{"id":"a","capacity":1000,"initial":300},{"id":"b","capacity":1000,"initial":280}],
	 "conductors":[{"a":"a","b":"b","G":10}]}})");
	r.Step(1);
	CHECK(r.th.Temp("a") + r.th.Temp("b") == Approx(580).epsilon(1e-9));
	r.Run(5000, 10);
	CHECK(r.th.Temp("a") == Approx(290).margin(0.01));
	CHECK(r.th.Temp("b") == Approx(290).margin(0.01));
	CHECK(r.th.Temp("a") + r.th.Temp("b") == Approx(580).epsilon(1e-6));
}

TEST_CASE("sunlit plate equilibrium", "[systems][thermal]")
{
	Rig r(R"({"format":1,"thermal":{"nodes":[{"id":"p","capacity":100,"initial":300,
	 "surfaces":[{"area":1,"absorptivity":1,"emissivity":1,"normal":[0,1,0]}]}]}})");
	r.env.sunFlux = 1361; r.env.sunDir = {0, 1, 0};
	r.Run(20000, 10);
	CHECK(r.th.Temp("p") == Approx(std::pow(1361 / kSigma, 0.25)).margin(0.5));
}

TEST_CASE("planet IR and albedo heat the facing side", "[systems][thermal]")
{
	Rig r(R"({"format":1,"thermal":{"nodes":[{"id":"p","capacity":100,"initial":200,
	 "surfaces":[{"area":1,"absorptivity":0.5,"emissivity":1,"normal":[0,-1,0]}]}]}})");
	r.env.planetDir = {0, -1, 0}; r.env.planetIR = 240; r.env.albedoFlux = 400;
	r.Run(20000, 10);
	CHECK(r.th.Temp("p") == Approx(std::pow((240 + 0.5 * 400) / kSigma, 0.25)).margin(0.5));
}

TEST_CASE("radiator deployed dumps more", "[systems][thermal]")
{
	const char* j = R"({"format":1,"controls":[{"id":"dep","positions":2,"initial":0}],
	 "thermal":{"nodes":[{"id":"r","capacity":1000,"initial":300}],
	  "radiators":[{"id":"rad","node":"r","area":12,"emissivity":0.9,"normal":[0,1,0],"control":"dep","stowedFactor":0.1}]}})";
	Rig stowed(j), deployed(j);
	stowed.heat["r"] = deployed.heat["r"] = 2000;
	deployed.ctl["dep"] = 1;
	stowed.Run(50000, 10); deployed.Run(50000, 10);
	CHECK(stowed.th.Temp("r") - deployed.th.Temp("r") > 60);
	CHECK(deployed.th.Temp("r") == Approx(std::pow(2000 / (12 * 0.9 * kSigma), 0.25)).margin(0.5));
}

TEST_CASE("coolant loop needs its pump", "[systems][thermal]")
{
	const char* j = R"({"format":1,
	 "electrical":{"buses":[{"id":"m"}],"loads":[{"id":"pump","bus":"m","power":10}]},
	 "thermal":{"nodes":[{"id":"a","capacity":1000,"initial":300},{"id":"b","capacity":1000,"initial":280}],
	  "loops":[{"id":"l","nodes":["a","b"],"G":100,"pumpLoad":"pump"}]}})";
	Rig off(j), on(j);
	on.powered["pump"] = true;
	off.Run(100, 1); on.Run(100, 1);
	CHECK(off.th.Temp("a") == Approx(300));
	CHECK(on.th.Temp("a") == Approx(290).margin(0.01));
}

TEST_CASE("heater thermostat hysteresis", "[systems][thermal]")
{
	Rig r(R"({"format":1,"controls":[{"id":"set","min":285,"max":300,"initial":294}],
	 "electrical":{"buses":[{"id":"m"}],"loads":[{"id":"h","bus":"m","power":100}]},
	 "thermal":{"nodes":[{"id":"c","capacity":1e9,"initial":292.9}],
	  "heaters":[{"node":"c","load":"h","setControl":"set","band":1.0}]}})");
	auto at = [&](double T) {
		r.th.SetTemp("c", T);
		r.th.PlanHeaters(1, r.env, [](const std::string&) { return 0.0; },
			[&](const std::string& c) { return r.ctl[c]; }, [](const std::string&) { return false; },
			[](const std::string&) { return true; });
		return r.th.HeaterWants("h");
	};
	CHECK(at(292.9));
	CHECK(at(294.5));
	CHECK_FALSE(at(295.1));
	CHECK_FALSE(at(293.5));
	CHECK(at(292.9));
}

TEST_CASE("aero heating at reentry speed", "[systems][thermal]")
{
	Rig r(R"({"format":1,"thermal":{"noseRadius":1.0,"nodes":[{"id":"belly","capacity":1e6,"initial":280,"aeroShare":1}]}})");
	r.env.atmDensity = 1e-4; r.env.airspeed = 7500; r.env.atmPressure = 5; r.env.atmTemp = 220;
	CHECK(r.th.AeroFlux(r.env) == Approx(1.7415e-4 * 0.01 * 4.21875e11).epsilon(1e-3));
	r.Step(10);
	CHECK(r.th.Temp("belly") > 280 + 7.0);
}

TEST_CASE("convection pulls toward the air", "[systems][thermal]")
{
	Rig r(R"({"format":1,"thermal":{"nodes":[{"id":"h","capacity":1e4,"initial":330,"convectionArea":10}]}})");
	r.env.atmPressure = 101325; r.env.atmTemp = 288; r.env.atmDensity = 1.225; r.env.airspeed = 0;
	r.Run(20000, 10);
	CHECK(r.th.Temp("h") == Approx(288).margin(0.05));
	Rig vac(R"({"format":1,"thermal":{"nodes":[{"id":"h","capacity":1e4,"initial":330,"convectionArea":10}]}})");
	vac.Run(20000, 10);
	CHECK(vac.th.Temp("h") == Approx(330));
}

TEST_CASE("huge step is stable", "[systems][thermal]")
{
	Description d; std::string err;
	REQUIRE(LoadDescriptionFile(Fixture(), d, err));
	auto setup = [&](Rig& r) {
		r.env.sunFlux = 1361; r.env.sunDir = {0, 1, 0};
		r.heat["avionics"] = 600; r.heat["cabin"] = 300;
		r.powered["coolant_pump"] = true; r.ctl["rad_deploy"] = 1;
	};
	std::string json;
	{ std::ifstream f(Fixture()); std::stringstream ss; ss << f.rdbuf(); json = ss.str(); }
	Rig coarse(json), fine(json);
	setup(coarse); setup(fine);
	coarse.Run(3600 * 100, 3600);
	fine.Run(3600 * 100, 10);
	for (auto& n : d.nodes) {
		double T = coarse.th.Temp(n.id);
		CHECK(std::isfinite(T));
		CHECK(T >= 3);
		CHECK(T <= 5000);
	}
	CHECK(coarse.th.Temp("cabin") == Approx(fine.th.Temp("cabin")).margin(2.0));
}

TEST_CASE("dt zero is a no-op", "[systems][thermal]")
{
	Rig r(R"({"format":1,"thermal":{"nodes":[{"id":"a","capacity":1000,"initial":300}]}})");
	r.heat["a"] = 1e6;
	r.Step(0);
	CHECK(r.th.Temp("a") == 300);
}

TEST_CASE("at a long step the heater runs the duty that ends at the set point", "[systems][thermal][review]")
{
	Rig r(R"({"format":1,"controls":[{"id":"set","min":285,"max":300,"initial":294}],
	 "electrical":{"buses":[{"id":"m"}],"loads":[{"id":"h","bus":"m","power":800}]},
	 "thermal":{"nodes":[{"id":"c","capacity":2e5,"initial":294},{"id":"cold","capacity":1e9,"initial":250}],
	  "conductors":[{"a":"c","b":"cold","G":10}],
	  "heaters":[{"node":"c","load":"h","setControl":"set","band":1.0}]}})");
	auto none = [](const std::string&) { return 0.0; };
	auto ctl = [&](const std::string& c) { return r.ctl[c]; };
	auto nopump = [](const std::string&) { return false; };
	for (int i = 0; i < 24; i++) {
		r.th.PlanHeaters(3600, r.env, none, ctl, nopump, [](const std::string&) { return true; });
		double duty = r.th.HeaterDuty("h");
		CHECK(duty > 0);
		CHECK(duty < 1);
		r.heat["c"] = 800 * duty;
		r.Step(3600);
		CHECK(r.th.Temp("c") == Approx(294).margin(0.5));
	}
	// an unavailable heater (switched off) plans no duty
	r.th.PlanHeaters(3600, r.env, none, ctl, nopump, [](const std::string&) { return false; });
	CHECK(r.th.HeaterDuty("h") == 0);
	CHECK_FALSE(r.th.HeaterWants("h"));
}
