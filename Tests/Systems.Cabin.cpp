// Systems engine: cabin gas, crew, regulator, scrubber, leaks and valves.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Cabin.h"
#include "Description.h"
#include "Stores.h"
#include <map>

using namespace osys;
using Catch::Approx;

namespace {
// one cabin (24 m³) and an airlock (3 m³) at 294 K; 2 crew; no leaks unless asked
std::string Ship(const std::string& extraCabin = "", int crew = 2, double o2kg = 120)
{
	return R"({"format":1,
	 "controls":[{"id":"inner","positions":2,"initial":0},{"id":"outer","positions":2,"initial":0},{"id":"hatch","positions":2,"initial":0}],
	 "stores":[{"id":"o2","kind":"o2","capacity":120,"initial":)" + std::to_string(o2kg / 120) + R"(}],
	 "electrical":{"buses":[{"id":"m"}],"loads":[{"id":"reg","bus":"m","power":20},{"id":"scrub","bus":"m","power":100}]},
	 "thermal":{"nodes":[{"id":"cab","capacity":1e5,"initial":294}]},
	 "cabin":{"volumes":[{"id":"cabin","volume":24,"node":"cab","pO2":21000,"pCO2":40,"pInert":80000},
	                     {"id":"airlock","volume":3,"node":"cab","pO2":21000,"pCO2":40,"pInert":80000}],
	  "crew":{"volume":"cabin","count":)" + std::to_string(crew) + R"(},
	  "regulators":[{"volume":"cabin","store":"o2","setpoint":21000,"maxFlow":1e-4,"load":"reg"}],
	  "scrubbers":[{"volume":"cabin","rate":3e-5,"load":"scrub"}],
	  "links":[{"a":"cabin","b":"airlock","area":5e-3,"control":"inner"},
	           {"a":"airlock","b":"outside","area":5e-3,"control":"outer"},
	           {"a":"cabin","b":"outside","area":0.5,"control":"hatch"}])" + extraCabin + R"(}})";
}

struct Rig {
	Description d; Stores stores; Cabin cab; Environment env;
	std::map<std::string, double> ctl; std::map<std::string, bool> powered;
	explicit Rig(const std::string& json) {
		std::string err;
		REQUIRE(LoadDescription(json, d, err));
		stores.Init(d.stores);
		cab.Init(d, stores);
		for (auto& c : d.controls) ctl[c.id] = c.initial;
	}
	void Step(double dt) {
		cab.Step(dt, env,
			[](const std::string&) { return 294.0; },
			[this](const std::string& c) { auto it = ctl.find(c); return it == ctl.end() ? 0.0 : it->second; },
			[this](const std::string& l) { auto it = powered.find(l); return it != powered.end() && it->second; });
	}
	void Run(double total, double dt) { for (double t = 0; t < total - 1e-9; t += dt) Step(dt); }
};
} // namespace

TEST_CASE("CO2 builds with scrubber off", "[systems][cabin]")
{
	Rig r(Ship());
	double p0 = r.cab.PCO2("cabin");
	r.Run(3600, 60);
	double expected = (2 * 1.0 / 86400 * 3600 / kMolarCO2) * kR * 294 / 24;
	CHECK(r.cab.PCO2("cabin") - p0 == Approx(expected).epsilon(0.01));
}

TEST_CASE("scrubber holds CO2", "[systems][cabin]")
{
	Rig r(Ship());
	r.powered["scrub"] = true;
	r.Run(86400, 60);
	CHECK(r.cab.PCO2("cabin") < 100);
	CHECK(r.cab.PCO2("cabin") >= 0);
}

TEST_CASE("regulator holds O2 and draws the store", "[systems][cabin]")
{
	Rig r(Ship());
	r.powered["reg"] = true;
	double m0 = r.stores.Mass(0);
	r.Run(86400, 60);
	CHECK(r.cab.PO2("cabin") == Approx(21000).margin(500));
	CHECK(m0 - r.stores.Mass(0) == Approx(1.68).epsilon(0.02));
}

TEST_CASE("regulator unpowered lets O2 fall", "[systems][cabin]")
{
	Rig r(Ship());
	r.Run(86400, 60);
	CHECK(r.cab.PO2("cabin") < 21000 - 1000);
	CHECK(r.stores.Mass(0) == Approx(120));
}

TEST_CASE("store runs dry", "[systems][cabin]")
{
	Rig r(Ship("", 2, 0.01));
	r.powered["reg"] = true;
	r.Run(86400, 60);
	CHECK(r.stores.Mass(0) == 0);
	CHECK(r.cab.PO2("cabin") < 21000 - 1000);
	CHECK(r.cab.PO2("cabin") >= 0);
}

TEST_CASE("crew heat and count", "[systems][cabin]")
{
	Rig r(Ship());
	CHECK(r.cab.CrewCount() == 2);
	CHECK(r.cab.CrewHeat() == Approx(200));
	r.cab.SetCrewCount(0);
	CHECK(r.cab.CrewHeat() == 0);
}

TEST_CASE("airlock vents to vacuum", "[systems][cabin]")
{
	Rig r(Ship());
	double cabin0 = r.cab.Pressure("cabin");
	r.ctl["outer"] = 1;
	r.Run(600, 1);
	CHECK(r.cab.Pressure("airlock") < 1);
	CHECK(r.cab.Pressure("airlock") >= 0);
	CHECK(r.cab.Pressure("cabin") == Approx(cabin0).epsilon(0.01)); // crew only
}

TEST_CASE("valve equalises without overshoot", "[systems][cabin]")
{
	Rig r(Ship("", 0));
	r.cab.SetGas("airlock", 0, 0, 0);
	double start = r.cab.Pressure("cabin");
	r.ctl["inner"] = 1;
	r.Step(3600);
	double pc = r.cab.Pressure("cabin"), pa = r.cab.Pressure("airlock");
	CHECK(pc == Approx(pa).epsilon(0.01));
	CHECK(pa >= 0);
	CHECK(pc <= start);
	CHECK(pc == Approx(start * 24 / 27).epsilon(0.01)); // moles are conserved
}

TEST_CASE("hatch to atmosphere", "[systems][cabin]")
{
	Rig r(Ship("", 0));
	r.cab.SetGas("cabin", 10000, 0, 40000);
	r.env.atmPressure = 101325; r.env.atmTemp = 288;
	r.ctl["hatch"] = 1;
	r.Run(60, 1);
	CHECK(r.cab.Pressure("cabin") == Approx(101325).epsilon(0.01));
	CHECK(r.cab.PO2("cabin") == Approx(0.21 * 101325).epsilon(0.03));
}

TEST_CASE("hatch to another world's air", "[systems][cabin]")
{
	Rig r(Ship("", 0));
	r.cab.SetGas("cabin", 0, 0, 0);
	r.env.atmPressure = 50000; r.env.atmTemp = 250; r.env.atmO2 = 0; r.env.atmCO2 = 0.95;
	r.ctl["hatch"] = 1;
	r.Run(600, 1);
	CHECK(r.cab.Pressure("cabin") == Approx(50000).epsilon(0.02));
	CHECK(r.cab.PO2("cabin") == Approx(0).margin(1));
	CHECK(r.cab.PCO2("cabin") == Approx(0.95 * 50000).epsilon(0.03));
}

TEST_CASE("a slow leak loses air", "[systems][cabin]")
{
	Rig r(Ship(R"(,"leaks":[{"volume":"cabin","area":4e-9}])", 0));
	double p0 = r.cab.Pressure("cabin");
	r.Run(86400, 600);
	double lost = p0 - r.cab.Pressure("cabin");
	CHECK(lost > 0);
	CHECK(lost < 0.05 * p0); // a real cabin leaks ~0.1 kg/day: a few percent of 24 m³ of air
}

TEST_CASE("dt zero is a no-op", "[systems][cabin]")
{
	Rig r(Ship());
	double p = r.cab.PCO2("cabin");
	r.ctl["outer"] = 1;
	r.Step(0);
	CHECK(r.cab.PCO2("cabin") == p);
	CHECK(r.cab.Pressure("airlock") > 100000);
}

TEST_CASE("a meal by hand is food eaten ahead", "[systems][cabin]")
{
	std::string js = Ship();
	const std::string at = "\"stores\":[";
	js.insert(js.find(at) + at.size(), R"({"id":"food","kind":"food","capacity":10,"initial":1},)");
	Rig a(js), b(js);
	auto food = [](Rig& r) { return r.stores.Mass(r.stores.Find("food")); };
	CHECK(b.cab.Eat(1.0 / 3) == Approx(1.0 / 3));
	CHECK(food(b) == Approx(food(a) - 1.0 / 3));
	CHECK(b.cab.Fed() == Approx(1.0 / 3));
	a.Run(4 * 3600, 60); b.Run(4 * 3600, 60);              // 2 crew, 4 h: a third of a person day
	CHECK(food(b) == Approx(food(a)));                     // nobody eats twice
	CHECK(b.cab.Fed() == Approx(0).margin(1e-9));
	a.Run(3600, 60); b.Run(3600, 60);
	CHECK(food(b) == Approx(food(a)));
	CHECK(b.cab.Eat(100) < 10);                            // no more than there is
	CHECK(food(b) == Approx(0).margin(1e-9));
	b.cab.SetFed(-1);
	CHECK(b.cab.Fed() == 0);
}

TEST_CASE("Smoke fills a cabin, its filter clears it, and masks keep the crew from it", "[cabin]")
{
	std::string j = Ship(R"(,"fires":[{"volume":"cabin","control":"hatch","smoke":0.03,"o2":3e-5}])");
	j.replace(j.find("\"rate\":3e-5"), 11, "\"rate\":3e-5,\"filter\":0.12");
	j.replace(j.find(R"("control":"hatch"}],"fires")"), 17, R"("control":"outer")");
	Rig r(j);
	r.powered["reg"] = r.powered["scrub"] = false;
	r.ctl["hatch"] = 1;
	auto run = [&](double s) { for (double t = 0; t < s; t += 0.5) r.cab.Step(0.5, r.env, [](const std::string&) { return 294.0; }, [&](const std::string& c) { return r.ctl[c]; }, [&](const std::string& l) { return r.powered[l]; }); };
	run(240);
	CHECK(r.cab.Smoke("cabin") == Approx(0.03 * 240 / 24).epsilon(0.05));
	CHECK(r.cab.Smoke("airlock") == 0);
	r.ctl["hatch"] = 0, r.ctl["inner"] = 0;
	r.powered["scrub"] = true;
	const double was = r.cab.Smoke("cabin");
	run(200);                                              // (one time constant: 24 / 0.12)
	CHECK(r.cab.Smoke("cabin") == Approx(was * std::exp(-1)).epsilon(0.02));
	r.ctl["hatch"] = 1, r.cab.SetGas("cabin", 9000, 40, 80000);   // too little oxygen: it goes out
	const double thin = r.cab.Smoke("cabin");
	run(50);
	CHECK(r.cab.Smoke("cabin") < thin);
	r.cab.SetGas("cabin", 21000, 40, 80000), r.cab.SetSmoke("cabin", 0), r.powered["scrub"] = false;
	r.ctl["hatch"] = 0.01;                                 // (hardly begun, in short steps: it adds up all the same)
	for (int i = 0; i < 1000; i++) r.cab.Step(0.001, r.env, [](const std::string&) { return 294.0; }, [&](const std::string& c) { return r.ctl[c]; }, [&](const std::string& l) { return r.powered[l]; });
	CHECK(r.cab.Smoke("cabin") == Approx(0.01 * 0.03 / 24).epsilon(0.05));
	CHECK_FALSE(r.cab.SetSmoke("nowhere", 1));
	CHECK_FALSE(r.cab.SetSmoke("cabin", -1));
}
