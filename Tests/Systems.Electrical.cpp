// Systems engine: electrical buses, sources, loads and shedding.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Description.h"
#include "Electrical.h"
#include "Stores.h"
#include <map>

using namespace osys;
using Catch::Approx;

namespace {
struct Rig {
	Description d;
	Stores stores;
	Electrical el;
	std::map<std::string, double> ctl;
	Environment env;
	explicit Rig(const std::string& json) {
		std::string err;
		REQUIRE(LoadDescription(json, d, err));
		stores.Init(d.stores);
		el.Init(d, stores);
		for (auto& c : d.controls) ctl[c.id] = c.initial;
	}
	void Step(double dt) {
		el.Step(dt, env, [this](const std::string& id) { auto it = ctl.find(id); return it == ctl.end() ? 0.0 : it->second; });
	}
};

const char* kBatteryLoad = R"({"format":1,
 "controls":[{"id":"bat","positions":2,"initial":1},{"id":"av","positions":2,"initial":1}],
 "electrical":{"buses":[{"id":"main"}],
  "sources":[{"id":"bat","type":"battery","bus":"main","control":"bat","capacity_Wh":%CAP%,"maxRate":3000,"initial":1.0}],
  "loads":[{"id":"av","bus":"main","control":"av","power":600,"heatNode":"","priority":1}]}})";

std::string WithCap(double cap)
{
	std::string s = kBatteryLoad;
	s.replace(s.find("%CAP%"), 5, std::to_string(cap));
	// an empty heatNode is "none"
	return s;
}
} // namespace

TEST_CASE("battery alone powers a load", "[systems][electrical]")
{
	Rig r(WithCap(4000));
	r.Step(3600);
	CHECK(r.el.LoadPowered("av"));
	CHECK(r.el.BusPowered("main"));
	CHECK(r.el.BatterySoc("bat") == Approx(1.0 - 600.0 / 4000.0).margin(1e-9));
	CHECK(r.el.SourceOutput("bat") == Approx(600));
}

TEST_CASE("battery runs out mid-step", "[systems][electrical]")
{
	Rig r(WithCap(100));
	r.Step(3600);
	CHECK(r.el.BatterySoc("bat") == 0);
	CHECK_FALSE(r.el.LoadPowered("av"));
	r.Step(10);
	CHECK_FALSE(r.el.LoadPowered("av"));
	CHECK_FALSE(r.el.BusPowered("main"));
	CHECK(r.el.BatterySoc("bat") == 0);
}

TEST_CASE("switched-off load draws nothing", "[systems][electrical]")
{
	Rig r(WithCap(4000));
	r.ctl["av"] = 0;
	r.Step(3600);
	CHECK_FALSE(r.el.LoadPowered("av"));
	CHECK(r.el.BatterySoc("bat") == 1.0);
}

TEST_CASE("shedding order", "[systems][electrical]")
{
	// a 1000 W solar array, no battery: the 500 W priority-3 load sheds first
	Rig r(R"({"format":1,
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"sa","type":"solar","bus":"main","area":1,"efficiency":1,"normal":[0,1,0]}],
	  "loads":[{"id":"a","bus":"main","power":600,"priority":1},
	           {"id":"b","bus":"main","power":300,"priority":2},
	           {"id":"c","bus":"main","power":500,"priority":3}]}})");
	r.env.sunFlux = 1000; r.env.sunDir = {0, 1, 0};
	r.Step(1);
	CHECK(r.el.LoadPowered("a"));
	CHECK(r.el.LoadPowered("b"));
	CHECK_FALSE(r.el.LoadPowered("c"));
	CHECK(r.el.ShedLoads() == std::vector<std::string>{"c"});
}

TEST_CASE("equal priority sheds the later-declared load first", "[systems][electrical]")
{
	Rig r(R"({"format":1,
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"sa","type":"solar","bus":"main","area":1,"efficiency":1,"normal":[0,1,0]}],
	  "loads":[{"id":"a","bus":"main","power":600,"priority":2},
	           {"id":"b","bus":"main","power":600,"priority":2}]}})");
	r.env.sunFlux = 1000; r.env.sunDir = {0, 1, 0};
	r.Step(1);
	CHECK(r.el.LoadPowered("a"));
	CHECK_FALSE(r.el.LoadPowered("b"));
}

TEST_CASE("tie joins buses", "[systems][electrical]")
{
	Rig r(R"({"format":1,
	 "controls":[{"id":"tie","positions":2,"initial":0}],
	 "electrical":{"buses":[{"id":"main"},{"id":"ess"}],
	  "ties":[{"a":"main","b":"ess","control":"tie"}],
	  "sources":[{"id":"bat","type":"battery","bus":"main","capacity_Wh":1000,"maxRate":1000}],
	  "loads":[{"id":"av","bus":"ess","power":100}]}})");
	r.Step(1);
	CHECK_FALSE(r.el.LoadPowered("av"));
	CHECK_FALSE(r.el.BusPowered("ess"));
	r.ctl["tie"] = 1;
	r.Step(1);
	CHECK(r.el.LoadPowered("av"));
	CHECK(r.el.BusPowered("ess"));
}

TEST_CASE("solar follows the sun", "[systems][electrical]")
{
	Rig r(R"({"format":1,
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"sa","type":"solar","bus":"main","area":4,"efficiency":0.28,"normal":[0,1,0]},
	             {"id":"bat","type":"battery","bus":"main","capacity_Wh":10000,"maxRate":5000,"initial":0.1}]}})");
	r.env.sunFlux = 1361; r.env.sunDir = {0, 1, 0};
	r.Step(1);
	CHECK(r.el.SourceOutput("sa") == Approx(1524.32).margin(0.1));
	r.env.sunDir = {0, -1, 0};
	r.Step(1);
	CHECK(r.el.SourceOutput("sa") == 0);
}

TEST_CASE("surplus charges battery within maxRate", "[systems][electrical]")
{
	Rig r(R"({"format":1,
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"sa","type":"solar","bus":"main","area":1,"efficiency":1,"normal":[0,1,0]},
	             {"id":"bat","type":"battery","bus":"main","capacity_Wh":1000,"maxRate":200,"initial":0.5}],
	  "loads":[{"id":"av","bus":"main","power":300}]}})");
	r.env.sunFlux = 1000; r.env.sunDir = {0, 1, 0};
	r.Step(3600);
	CHECK(r.el.LoadPowered("av"));
	CHECK(r.el.SourceOutput("bat") == Approx(-200));
	CHECK(r.el.BatterySoc("bat") == Approx(0.7));
	r.Step(3 * 3600); // fills, never over full
	CHECK(r.el.BatterySoc("bat") == Approx(1.0));
}

TEST_CASE("fuel cell starts after startTime", "[systems][electrical]")
{
	Rig r(R"({"format":1,
	 "controls":[{"id":"fc","positions":2,"initial":0}],
	 "stores":[{"id":"o2","kind":"o2","capacity":100},{"id":"h2","kind":"h2","capacity":20}],
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"fc","type":"fuelcell","bus":"main","control":"fc","maxPower":3000,"o2PerJ":7.9e-8,"h2PerJ":1.0e-8,"startTime":60}],
	  "loads":[{"id":"av","bus":"main","power":500}]}})");
	r.Step(1);
	CHECK(r.el.FuelCellState("fc") == Electrical::FcState::Off);
	r.ctl["fc"] = 1;
	r.Step(59);
	CHECK(r.el.FuelCellState("fc") == Electrical::FcState::Starting);
	CHECK_FALSE(r.el.LoadPowered("av"));
	r.Step(1);
	CHECK(r.el.FuelCellState("fc") == Electrical::FcState::On);
	r.Step(1);
	CHECK(r.el.LoadPowered("av"));
	CHECK(r.el.SourceOutput("fc") == Approx(500));
	r.ctl["fc"] = 0;
	r.Step(1);
	CHECK(r.el.FuelCellState("fc") == Electrical::FcState::Off);
	r.ctl["fc"] = 1;
	r.el.StartSourcesNow();
	CHECK(r.el.FuelCellState("fc") == Electrical::FcState::On);
}

TEST_CASE("fuel cell consumes reactants and stops when dry", "[systems][electrical]")
{
	Rig r(R"({"format":1,
	 "stores":[{"id":"o2","kind":"o2","capacity":1,"initial":0.001},{"id":"h2","kind":"h2","capacity":20}],
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"fc","type":"fuelcell","bus":"main","maxPower":3000,"o2PerJ":7.9e-8,"h2PerJ":1.0e-8,"startTime":0},
	             {"id":"bat","type":"battery","bus":"main","capacity_Wh":10000,"maxRate":5000,"initial":0.0}]}})");
	r.el.StartSourcesNow();
	r.Step(3600);
	double joules = r.el.BatterySoc("bat") * 10000 * 3600;
	CHECK(joules == Approx(0.001 / 7.9e-8).epsilon(1e-6));
	CHECK(r.stores.Mass(r.stores.Find("o2")) == 0);
	CHECK(r.el.FuelCellState("fc") == Electrical::FcState::Off);
	r.Step(3600);
	CHECK(r.el.FuelCellState("fc") == Electrical::FcState::Off);
}

TEST_CASE("apu burns its store", "[systems][electrical]")
{
	Rig r(R"({"format":1,
	 "stores":[{"id":"apu_fuel","kind":"generic","capacity":50}],
	 "thermal":{"nodes":[{"id":"bay","capacity":1000}]},
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"apu","type":"apu","bus":"main","maxPower":5000,"store":"apu_fuel","fuelPerJ":2.5e-7,"startTime":20,"heatNode":"bay"}],
	  "loads":[{"id":"av","bus":"main","power":1000}]}})");
	r.el.StartSourcesNow();
	r.Step(100);
	CHECK(r.el.LoadPowered("av"));
	CHECK(r.stores.Mass(0) == Approx(50 - 1e5 * 2.5e-7).margin(1e-9));
	CHECK(r.el.LoadHeat("bay") == Approx(1000 * (1 / 0.3 - 1)));
}

TEST_CASE("load heat lands on its node", "[systems][electrical]")
{
	Rig r(R"({"format":1,
	 "controls":[{"id":"bat","positions":2,"initial":1}],
	 "thermal":{"nodes":[{"id":"avionics","capacity":1000}]},
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"bat","type":"battery","bus":"main","control":"bat","capacity_Wh":1000,"maxRate":1000}],
	  "loads":[{"id":"av","bus":"main","power":600,"heatNode":"avionics"}]}})");
	r.Step(1);
	CHECK(r.el.LoadHeat("avionics") == Approx(600));
	r.ctl["bat"] = 0;
	r.Step(1);
	CHECK(r.el.LoadHeat("avionics") == 0);
}

TEST_CASE("zero step changes nothing", "[systems][electrical]")
{
	Rig r(WithCap(4000));
	r.Step(0);
	CHECK(r.el.BatterySoc("bat") == 1.0);
}

TEST_CASE("a low battery at a long step sheds by priority, not everything", "[systems][electrical][review]")
{
	// 4000 Wh at 30 % = 4.32 MJ; 1690 W of loads for 3600 s does not fit, 890 W does
	Rig r(R"({"format":1,
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"bat","type":"battery","bus":"main","capacity_Wh":4000,"maxRate":3000,"initial":0.3}],
	  "loads":[{"id":"av","bus":"main","power":600,"priority":1},
	           {"id":"scrub","bus":"main","power":290,"priority":2},
	           {"id":"heat","bus":"main","power":800,"priority":3}]}})");
	r.Step(3600);
	CHECK(r.el.LoadPowered("av"));
	CHECK(r.el.LoadPowered("scrub"));
	CHECK_FALSE(r.el.LoadPowered("heat"));
	CHECK(r.el.BusPowered("main"));
	CHECK(r.el.BatterySoc("bat") == Approx((4.32e6 - 890 * 3600.0) / 14.4e6).margin(1e-9));
}

TEST_CASE("two fuel cells share their reactants", "[systems][electrical][review]")
{
	Rig r(R"({"format":1,
	 "controls":[{"id":"tie","positions":2,"initial":1}],
	 "stores":[{"id":"o2","kind":"o2","capacity":1,"initial":0.001},{"id":"h2","kind":"h2","capacity":20}],
	 "electrical":{"buses":[{"id":"a"},{"id":"b"}],
	  "ties":[{"a":"a","b":"b","control":"tie"}],
	  "sources":[{"id":"fc1","type":"fuelcell","bus":"a","maxPower":3000,"o2PerJ":7.9e-8,"h2PerJ":1.0e-8},
	             {"id":"fc2","type":"fuelcell","bus":"b","maxPower":3000,"o2PerJ":7.9e-8,"h2PerJ":1.0e-8},
	             {"id":"bat","type":"battery","bus":"a","capacity_Wh":10000,"maxRate":5000,"initial":0.0}]}})");
	r.el.StartSourcesNow();
	r.Step(3600);
	double joules = r.el.BatterySoc("bat") * 10000 * 3600;
	CHECK(joules <= 0.001 / 7.9e-8 * (1 + 1e-9));
	CHECK(joules == Approx(0.001 / 7.9e-8).epsilon(1e-6));
}

TEST_CASE("two fuel cells on separate networks share one store", "[systems][electrical][review]")
{
	Rig r(R"({"format":1,
	 "stores":[{"id":"o2","kind":"o2","capacity":1,"initial":0.001},{"id":"h2","kind":"h2","capacity":20}],
	 "electrical":{"buses":[{"id":"a"},{"id":"b"}],
	  "sources":[{"id":"fc1","type":"fuelcell","bus":"a","maxPower":3000,"o2PerJ":7.9e-8,"h2PerJ":1.0e-8},
	             {"id":"fc2","type":"fuelcell","bus":"b","maxPower":3000,"o2PerJ":7.9e-8,"h2PerJ":1.0e-8}],
	  "loads":[{"id":"la","bus":"a","power":3000},{"id":"lb","bus":"b","power":3000}]}})");
	r.el.StartSourcesNow();
	r.Step(3600);
	double joules = (r.el.SourceOutput("fc1") + r.el.SourceOutput("fc2")) * 3600;
	CHECK(joules <= 0.001 / 7.9e-8 * (1 + 1e-9));
}

TEST_CASE("a load gate scales or stops a load", "[systems][electrical][review]")
{
	Rig r(WithCap(4000));
	r.el.Step(3600, r.env, [&](const std::string& id) { return r.ctl[id]; },
		[](const std::string& load) { return load == "av" ? 0.5 : 1.0; });
	CHECK(r.el.LoadPowered("av"));
	CHECK(r.el.BatterySoc("bat") == Approx(1.0 - 300.0 / 4000.0).margin(1e-9));
	r.el.Step(10, r.env, [&](const std::string& id) { return r.ctl[id]; },
		[](const std::string&) { return 0.0; });
	CHECK_FALSE(r.el.LoadPowered("av"));
	CHECK(r.el.ShedLoads().empty()); // gated off is not shed
}

TEST_CASE("a rate-limited battery keeps its charge when a load is too big", "[systems][electrical][review]")
{
	Rig r(R"({"format":1,
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"bat","type":"battery","bus":"main","capacity_Wh":4000,"maxRate":100,"initial":1.0}],
	  "loads":[{"id":"big","bus":"main","power":600}]}})");
	r.Step(3600);
	CHECK_FALSE(r.el.LoadPowered("big"));
	CHECK(r.el.BatterySoc("bat") == 1.0);
}

TEST_CASE("a breaker cuts a load like its switch, and it is not shed", "[systems][electrical][breaker]")
{
	Rig r(R"({"format":1,
 "controls":[{"id":"bat","positions":2,"initial":1},{"id":"a","positions":2,"initial":1},{"id":"b","positions":2,"initial":1},{"id":"cb","positions":2,"initial":1}],
 "electrical":{"buses":[{"id":"main"}],
  "sources":[{"id":"bat","type":"battery","bus":"main","control":"bat","capacity_Wh":1000,"maxRate":3000,"initial":1.0}],
  "loads":[{"id":"a","bus":"main","control":"a","breaker":"cb","power":100},{"id":"b","bus":"main","control":"b","breaker":"cb","power":200},{"id":"c","bus":"main","power":50}]}})");
	r.Step(1);
	CHECK(r.el.BusDemand("main") == Approx(350));
	r.ctl["cb"] = 0;                                      // both loads behind it go, the third stays
	r.Step(1);
	CHECK_FALSE(r.el.LoadPowered("a")); CHECK_FALSE(r.el.LoadPowered("b")); CHECK(r.el.LoadPowered("c"));
	CHECK(r.el.BusDemand("main") == Approx(50));
	CHECK(r.el.ShedLoads().empty());
	r.ctl["cb"] = 1, r.ctl["a"] = 0;                      // closed again: the switches decide
	r.Step(1);
	CHECK_FALSE(r.el.LoadPowered("a")); CHECK(r.el.LoadPowered("b"));
}

TEST_CASE("an unknown breaker is an error", "[systems][description][breaker]")
{
	Description d;
	std::string err;
	CHECK_FALSE(LoadDescription(R"({"format":1,"electrical":{"buses":[{"id":"m"}],"loads":[{"id":"a","bus":"m","breaker":"nope","power":1}]}})", d, err));
	CHECK(err.find("breaker") != std::string::npos);
}

TEST_CASE("A load runs on a sound fuse only", "[electrical]")
{
	Description d; std::string err;
	REQUIRE(LoadDescription(R"({"format":1,"controls":[{"id":"fuse","positions":3,"initial":1},{"id":"sw","positions":2,"initial":1}],
	 "electrical":{"buses":[{"id":"m"}],"sources":[{"id":"plug","type":"external","bus":"m","control":"","maxPower":500}],
	 "loads":[{"id":"fan","bus":"m","control":"sw","fuse":"fuse","power":100}]}})", d, err));
	Stores st; st.Init(d.stores);
	Electrical e; e.Init(d, st);
	double fuse = 1, sw = 1;
	auto step = [&] { e.Step(1, Environment(), [&](const std::string& c) { return c == "fuse" ? fuse : c == "sw" ? sw : 0.0; }); };
	step(); CHECK((e.LoadPowered("fan") && e.BlownLoads().empty()));
	fuse = 0; step(); CHECK((!e.LoadPowered("fan") && e.BlownLoads().size() == 1 && e.ShedLoads().empty()));
	fuse = 2; step(); CHECK((!e.LoadPowered("fan") && e.BlownLoads().empty()));      // (pulled: as the crew wants it)
	fuse = 0, sw = 0; step(); CHECK(e.BlownLoads().empty());
}

TEST_CASE("an accumulator takes only what the generators have left", "[systems][electrical][accumulator]")
{
	const char* json = R"({"format":1,
	 "controls":[{"id":"fc","positions":2,"initial":1},{"id":"sun","positions":2,"initial":1},{"id":"bat","positions":2,"initial":1},{"id":"fill","positions":2,"initial":1}],
	 "stores":[{"id":"o2","kind":"o2","capacity":100},{"id":"h2","kind":"h2","capacity":100}],
	 "electrical":{"buses":[{"id":"main"}],
	  "sources":[{"id":"fc","type":"fuelcell","bus":"main","control":"fc","maxPower":5000,"o2PerJ":1e-9,"h2PerJ":1e-10,"startTime":0},
	   {"id":"plug","type":"external","bus":"main","control":"sun","maxPower":1000},
	   {"id":"bat","type":"battery","bus":"main","control":"bat","capacity_Wh":1000,"maxRate":3000,"initial":1}],
	  "accumulators":[{"id":"wheel","bus":"main","control":"fill","capacity":1e6,"maxRate":4000,"efficiency":0.9,"heatNode":"hull"}],
	  "loads":[{"id":"av","bus":"main","power":2500}]},
	 "thermal":{"nodes":[{"id":"hull","capacity":1000}]}})";
	Rig r(json);
	r.Step(1), r.Step(1);                                        // (the fuel cell starts)
	const double had = r.el.AccumulatorEnergy("wheel");
	r.Step(1);
	CHECK(r.el.AccumulatorFeed("wheel") == Approx(3500));        // 5000 less the 1500 the plug leaves of the load
	CHECK(r.el.AccumulatorEnergy("wheel") - had == Approx(0.9 * 3500));
	CHECK(r.el.LoadHeat("hull") == Approx(0.1 * 3500));
	CHECK(r.el.SourceOutput("fc") == Approx(5000));
	CHECK(r.el.BatterySoc("bat") == 1);
	r.ctl["fc"] = 0;
	r.Step(10);
	CHECK(r.el.AccumulatorFeed("wheel") == 0);                   // the plug and the battery give it nothing
	CHECK(r.el.LoadPowered("av"));
	r.ctl["fc"] = 1;
	r.Step(1);
	for (int i = 0; i < 100; i++) r.Step(60);
	CHECK(r.el.AccumulatorEnergy("wheel") == Approx(1e6));
	CHECK(r.el.AccumulatorFeed("wheel") == Approx(0).margin(1e-6));
	CHECK(r.el.SourceOutput("fc") == Approx(1500));
	r.el.SetAccumulatorEnergy("wheel", 0);
	r.ctl["fill"] = 0;
	r.Step(1);
	CHECK(r.el.AccumulatorEnergy("wheel") == 0);
}

TEST_CASE("an accumulator without a capacity is an error", "[systems][description][accumulator]")
{
	Description d;
	std::string err;
	CHECK_FALSE(LoadDescription(R"({"format":1,"electrical":{"buses":[{"id":"main"}],"accumulators":[{"id":"w","bus":"main","maxRate":10}]}})", d, err));
	CHECK(err.find("accumulators[0].capacity") != std::string::npos);
	CHECK_FALSE(LoadDescription(R"({"format":1,"electrical":{"buses":[{"id":"main"}],"accumulators":[{"id":"w","bus":"none","maxRate":10,"capacity":5}]}})", d, err));
	CHECK(err.find("accumulators[0].bus") != std::string::npos);
}
