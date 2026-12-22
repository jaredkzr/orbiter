// Systems engine: the bimodal reactor source (power mode, heat derate, scram, decay heat, thrust).
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Description.h"
#include "Electrical.h"
#include "ShipSystems.h"
#include "Stores.h"
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

using namespace osys;
using Catch::Approx;
using Rx = Electrical::RxState;

namespace {
std::string Fixture(const char* name)
{
	std::ifstream f(std::string(SYSTEMS_FIXTURES) + "/" + name);
	std::stringstream ss; ss << f.rdbuf();
	return ss.str();
}

// the electrical subsystem alone, node temperatures set by the test
struct Rig {
	Description d;
	Stores stores;
	Electrical el;
	std::map<std::string, double> ctl, temp;
	Environment env;
	explicit Rig(const std::string& json = Fixture("reactor.json")) {
		std::string err;
		REQUIRE(LoadDescription(json, d, err));
		stores.Init(d.stores);
		el.Init(d, stores);
		for (auto& c : d.controls) ctl[c.id] = c.initial;
		temp["core"] = 500;
	}
	void Step(double dt) {
		el.Step(dt, env,
			[this](const std::string& id) { auto it = ctl.find(id); return it == ctl.end() ? 0.0 : it->second; },
			[](const std::string&) { return 1.0; },
			[this](const std::string& n) { auto it = temp.find(n); return it == temp.end() ? 0.0 : it->second; });
	}
	void Online() { ctl["rx"] = 1; el.StartSourcesNow(); }
};

double Decay(double f, double p0, double top, double t1, double t2)
{
	return f * p0 * ((std::pow(t2, 0.8) - std::pow(t1, 0.8)) - (std::pow(t2 + top, 0.8) - std::pow(t1 + top, 0.8))) / 0.8;
}

std::string Replace(std::string s, const std::string& a, const std::string& b)
{
	auto i = s.find(a);
	REQUIRE(i != std::string::npos);
	return s.replace(i, a.size(), b);
}
} // namespace

// ---- description ----

TEST_CASE("reactor parses with defaults", "[systems][reactor]")
{
	Description d; std::string err;
	REQUIRE(LoadDescription(R"({"format":1,"electrical":{"buses":[{"id":"m"}],
		"sources":[{"id":"r","type":"reactor","bus":"m","heatNode":"c","maxPower":1000,"limitTemp":600,"scramTemp":700}]},
		"thermal":{"nodes":[{"id":"c","capacity":1000}]}})", d, err));
	REQUIRE(d.sources.size() == 1);
	const auto& s = d.sources[0];
	CHECK(s.type == SourceType::Reactor);
	CHECK(s.efficiency == Approx(0.25));
	CHECK(s.startTime == Approx(240));
	CHECK(s.rampTime == Approx(5));
	CHECK(s.thrustLeak == 0);
	CHECK(s.decayFraction == Approx(0.0622));
	CHECK(s.limitTemp == 600);
	CHECK(s.scramTemp == 700);
}

TEST_CASE("reactor description errors name the key", "[systems][reactor]")
{
	const std::string base = R"({"format":1,"electrical":{"buses":[{"id":"m"}],
		"sources":[{"id":"r","type":"reactor","bus":"m",%HEAT%"maxPower":1000,"limitTemp":600,"scramTemp":%SCRAM%%EXTRA%}]},
		"thermal":{"nodes":[{"id":"c","capacity":1000}]}})";
	auto make = [&](const std::string& heat, const std::string& scram, const std::string& extra) {
		return Replace(Replace(Replace(base, "%HEAT%", heat), "%SCRAM%", scram), "%EXTRA%", extra);
	};
	Description d; std::string err;
	CHECK_FALSE(LoadDescription(make("", "700", ""), d, err));
	CHECK(err.find("sources[0].heatNode") != std::string::npos);
	CHECK_FALSE(LoadDescription(make(R"("heatNode":"c",)", "600", ""), d, err));
	CHECK(err.find("sources[0].scramTemp") != std::string::npos);
	CHECK_FALSE(LoadDescription(make(R"("heatNode":"c",)", "700", R"(,"efficiency":1.0)"), d, err));
	CHECK(err.find("sources[0].efficiency") != std::string::npos);
	CHECK_FALSE(LoadDescription(make(R"("heatNode":"c",)", "700", R"(,"startTime":-1)"), d, err));
	CHECK(err.find("sources[0].startTime") != std::string::npos);
	CHECK_FALSE(LoadDescription(make(R"("heatNode":"c",)", "700", R"(,"rampTime":-2)"), d, err));
	CHECK(err.find("sources[0].rampTime") != std::string::npos);
}

// ---- start-up and power mode ----

TEST_CASE("reactor starts on battery power", "[systems][reactor]")
{
	Rig r;
	r.ctl["rx"] = 1;
	r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Starting);
	r.Step(238);
	CHECK(r.el.ReactorState("rx") == Rx::Starting);
	CHECK(r.el.ReactorElapsed("rx") == Approx(239));
	CHECK(r.el.SourceOutput("rx") == 0);
	r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::On);

	Rig q;
	q.Online();
	CHECK(q.el.ReactorState("rx") == Rx::On);
}

TEST_CASE("reactor start clock needs bus power", "[systems][reactor]")
{
	Rig r;
	r.ctl["bat"] = 0; r.ctl["load"] = 0; r.ctl["rx"] = 1;
	r.Step(600);
	CHECK(r.el.ReactorState("rx") == Rx::Starting);
	CHECK(r.el.ReactorElapsed("rx") == 0);
	r.ctl["bat"] = 1;
	r.Step(240);
	CHECK(r.el.ReactorState("rx") == Rx::On);
}

TEST_CASE("reactor follows the load", "[systems][reactor]")
{
	Rig r;
	r.Online();
	r.Step(1);
	CHECK(r.el.SourceOutput("rx") == Approx(6000));
	CHECK(r.el.LoadHeat("core") == Approx(18000)); // 6 kW at 25 %: 24 kW thermal, 18 kW waste
	CHECK(r.el.SourceOutput("bat") == Approx(0).margin(1e-9));
	CHECK(r.el.BatterySoc("bat") == Approx(1));
	CHECK(r.el.ReactorCapacity("rx") == Approx(15000));
}

TEST_CASE("reactor surplus charges the battery", "[systems][reactor]")
{
	Rig r;
	r.el.SetBatterySoc("bat", 0.5);
	r.Online();
	r.Step(1);
	CHECK(r.el.SourceOutput("bat") == Approx(-8000));
	CHECK(r.el.SourceOutput("rx") == Approx(14000));
}

TEST_CASE("reactor derates with core temperature", "[systems][reactor]")
{
	Rig r;
	r.ctl["bat"] = 0; r.ctl["load2"] = 1;
	r.temp["core"] = 660;
	r.Online();
	r.Step(1);
	CHECK(r.el.ReactorCapacity("rx") == Approx(7500));
	CHECK(r.el.LoadPowered("load"));
	CHECK_FALSE(r.el.LoadPowered("load2"));
	CHECK(r.el.SourceOutput("rx") == Approx(6000));
	r.temp["core"] = 600;
	r.Step(1);
	CHECK(r.el.ReactorCapacity("rx") == Approx(15000));
	CHECK(r.el.LoadPowered("load2"));
}

TEST_CASE("reactor switched off stops at once", "[systems][reactor]")
{
	Rig r;
	r.Online();
	r.Step(1);
	r.ctl["rx"] = 0;
	r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Off);
	CHECK(r.el.SourceOutput("rx") == 0);
	CHECK(r.el.SourceOutput("bat") == Approx(6000));
}

// ---- scram and decay heat ----

TEST_CASE("reactor scrams at scramTemp", "[systems][reactor]")
{
	Rig r;
	r.Online();
	r.Step(1);
	r.temp["core"] = 700;
	r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);
	CHECK(r.el.SourceOutput("rx") == 0);
	CHECK(r.el.SourceOutput("bat") == Approx(6000));
	CHECK(r.el.LoadPowered("load"));
}

TEST_CASE("a lost reactor scrams and stays scrammed", "[systems][reactor][lost]")
{
	// (its "lost" control: the vessel set it when the part holding the reactor broke off)
	std::string j = Replace(Fixture("reactor.json"), R"({"id":"rx","positions":2,"initial":0},)",
		R"({"id":"rx","positions":2,"initial":0}, {"id":"rx_lost","min":0,"max":1,"initial":0},)");
	j = Replace(j, R"("heatNode":"core",)", R"("heatNode":"core", "lost":"rx_lost",)");
	Rig r(j);
	r.Online();
	r.Step(1);
	REQUIRE(r.el.ReactorState("rx") == Rx::On);
	r.ctl["rx_lost"] = 1;
	r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);
	CHECK(r.el.SourceOutput("rx") == 0);
	// cool and switched off and on again, or a quick start: it stays scrammed
	r.temp["core"] = 300;
	r.ctl["rx"] = 0; r.Step(1);
	r.ctl["rx"] = 1; r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);
	r.el.StartSourcesNow(); r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);
	r.env.thrustDemand["rx"] = 1; r.Step(10);
	CHECK(!r.el.ReactorThrusting("rx"));
}

TEST_CASE("reactor scram latches until switched off cool", "[systems][reactor]")
{
	Rig r;
	r.Online();
	r.temp["core"] = 710;
	r.Step(1);
	REQUIRE(r.el.ReactorState("rx") == Rx::Scrammed);
	r.temp["core"] = 650;
	r.ctl["rx"] = 0; r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);
	r.ctl["rx"] = 1; r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);
	r.temp["core"] = 600; r.Step(100);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed); // cool, but never switched off since
	r.ctl["rx"] = 0; r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Off);
	r.ctl["rx"] = 1; r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Starting);
	CHECK(r.el.ReactorElapsed("rx") == Approx(1));
}

TEST_CASE("reactor decay heat follows Way-Wigner", "[systems][reactor]")
{
	Rig r;
	Electrical::RxSave s{(int)Rx::Off, 0, 60000, 3600, 0, 0};
	REQUIRE(r.el.SetReactor("rx", s));
	r.Step(10);
	CHECK(r.el.LoadHeat("core") == Approx(Decay(0.0622, 60000, 3600, 0, 10) / 10).epsilon(1e-9));
	double last = r.el.LoadHeat("core");
	for (int i = 0; i < 24 * 60; i++) {
		r.Step(60);
		double h = r.el.LoadHeat("core");
		CHECK(h < last);
		last = h;
	}
	CHECK(last < 0.01 * 60000);
	CHECK(last > 0);
}

TEST_CASE("reactor decay heat is exact at warp", "[systems][reactor]")
{
	Electrical::RxSave s{(int)Rx::Scrammed, 0, 60000, 7200, 30, 0};
	Rig a, b;
	a.temp["core"] = b.temp["core"] = 750; // stays scrammed
	REQUIRE(a.el.SetReactor("rx", s));
	REQUIRE(b.el.SetReactor("rx", s));
	a.Step(3600);
	double ea = a.el.LoadHeat("core") * 3600, eb = 0;
	for (int i = 0; i < 3600; i++) { b.Step(1); eb += b.el.LoadHeat("core"); }
	CHECK(ea == Approx(eb).epsilon(1e-3));
	CHECK(ea == Approx(Decay(0.0622, 60000, 7200, 30, 3630)).epsilon(1e-9));
}

TEST_CASE("reactor remembers its recent power for decay heat", "[systems][reactor]")
{
	Rig r;
	r.ctl["big"] = 1; r.ctl["load"] = 0;
	r.Online();
	for (int i = 0; i < 360; i++) r.Step(10);
	Electrical::RxSave s;
	REQUIRE(r.el.GetReactor("rx", s));
	CHECK(s.p0 == Approx(60000).epsilon(0.01));
	CHECK(s.opTime == Approx(3600));
}

// ---- thrust ----

TEST_CASE("reactor gives no thrust unless online", "[systems][reactor]")
{
	Rig r;
	r.env.thrustDemand["rx"] = 1;
	r.Step(1);
	CHECK(r.el.ThrustAvailable("rx") == 0);
	r.ctl["rx"] = 1;
	r.Step(10);
	REQUIRE(r.el.ReactorState("rx") == Rx::Starting);
	CHECK(r.el.ThrustAvailable("rx") == 0);
	r.el.StartSourcesNow();
	r.temp["core"] = 800;
	r.Step(1);
	REQUIRE(r.el.ReactorState("rx") == Rx::Scrammed);
	CHECK(r.el.ThrustAvailable("rx") == 0);
}

TEST_CASE("reactor thrust ramps up and drops at once", "[systems][reactor]")
{
	Rig r;
	r.Online();
	r.env.thrustDemand["rx"] = 1;
	r.Step(1);
	CHECK(r.el.ThrustAvailable("rx") == Approx(0.2));
	r.Step(4);
	CHECK(r.el.ThrustAvailable("rx") == Approx(1));
	r.env.thrustDemand["rx"] = 0.3;
	r.Step(0.1);
	CHECK(r.el.ThrustAvailable("rx") == Approx(0.3));
	r.env.thrustDemand["rx"] = 0;
	r.Step(1);
	r.env.thrustDemand["rx"] = 1;
	r.Step(60);
	CHECK(r.el.ThrustAvailable("rx") == Approx(1));
}

TEST_CASE("reactor propellant carries the heat while thrusting", "[systems][reactor]")
{
	Rig r;
	r.Online();
	r.env.thrustDemand["rx"] = 1;
	r.Step(10);
	r.temp["core"] = 680; // above limitTemp: no derate while thrusting
	r.Step(1);
	CHECK(r.el.ReactorCapacity("rx") == Approx(15000));
	CHECK(r.el.SourceOutput("rx") == Approx(6000));
	CHECK(r.el.LoadHeat("core") == Approx(0.001 * 15000 / 0.25)); // leak only
}

// ---- in the ship: warp-stable derate ----

namespace {
// a reactor feeding a large half-empty battery (a continuous sink) with the radiator stowed
const std::string kSink = R"({"format":1,
 "controls":[{"id":"rx","positions":2,"initial":1},{"id":"bat","positions":2,"initial":1},{"id":"pump","positions":2,"initial":1},
             {"id":"rad","positions":2,"initial":0}],
 "electrical":{"buses":[{"id":"main"}],
  "sources":[{"id":"bat","type":"battery","bus":"main","control":"bat","capacity_Wh":1e6,"maxRate":20000,"initial":0.2},
             {"id":"rx","type":"reactor","bus":"main","control":"rx","heatNode":"core","maxPower":15000,"efficiency":0.25,
              "limitTemp":620,"scramTemp":700}],
  "loads":[{"id":"pump","bus":"main","control":"pump","power":100}]},
 "thermal":{"nodes":[{"id":"core","capacity":2e5,"initial":400},{"id":"radiator","capacity":4e4,"initial":300}],
  "radiators":[{"id":"rad","node":"radiator","area":30,"emissivity":0.9,"normal":[0,1,0],"control":"rad","stowedFactor":0.1}],
  "loops":[{"id":"c","nodes":["core","radiator"],"G":2000,"pumpLoad":"pump"}]},
 "presets":{"running":{"rx":1,"bat":1,"pump":1}}})";

// (ShipSystems holds pointers into itself: never copy one)
void Ship(ShipSystems& s, const std::string& json)
{
	Description d; std::string err;
	REQUIRE(LoadDescription(json, d, err));
	REQUIRE(s.Load(d, err));
	REQUIRE(s.ApplyPreset("running", 0));
}

// settled reactor output: average over the last 24 h of a 48 h run at step dt
double Settled(double dt, std::vector<double>* outputs = nullptr)
{
	ShipSystems s;
	Ship(s, kSink);
	Environment env;
	double t = 0, sum = 0, n = 0;
	for (; t < 48 * 3600; t += dt) {
		s.Step(t, dt, env);
		CHECK(s.Elec().ReactorState("rx") == Rx::On);
		if (t >= 24 * 3600) { sum += s.Elec().SourceOutput("rx"); n++; if (outputs) outputs->push_back(s.Elec().SourceOutput("rx")); }
	}
	CHECK(s.Therm().Temp("core") < 700);
	return sum / n;
}
} // namespace

TEST_CASE("stowed radiator derates the reactor without oscillation at warp", "[systems][reactor]")
{
	std::vector<double> out;
	double warp = Settled(3600, &out);
	CHECK(warp > 100);
	CHECK(warp < 15000);
	for (size_t i = 1; i < out.size(); i++) CHECK(out[i] == Approx(out[i - 1]).epsilon(0.01));
	double fine = Settled(10);
	CHECK(warp == Approx(fine).epsilon(0.01));
}

TEST_CASE("deployed radiator gives the reactor full power", "[systems][reactor]")
{
	ShipSystems s;
	Ship(s, Replace(kSink, R"({"id":"rad","positions":2,"initial":0})", R"({"id":"rad","positions":2,"initial":1})"));
	Environment env;
	for (double t = 0; t < 24 * 3600; t += 3600) s.Step(t, 3600, env);
	CHECK(s.Elec().SourceOutput("rx") == Approx(15000).epsilon(0.01));
	CHECK(s.Therm().Temp("core") < 620);
}

// ---- save lines, quick start, alerts ----

TEST_CASE("reactor save lines round-trip", "[systems][reactor]")
{
	auto run = [](ShipSystems& s, double t0, double secs) { Environment e; for (double t = 0; t < secs; t += 10) s.Step(t0 + t, 10, e); };
	auto lines = [](const ShipSystems& s) { return s.SaveLines(); };
	const std::string json = Fixture("reactor.json");
	for (int phase = 0; phase < 3; phase++) {
		ShipSystems a; Description d; std::string err;
		REQUIRE(LoadDescription(json, d, err));
		REQUIRE(a.Load(d, err));
		a.SetControl("pump", 1, 0);
		if (phase == 0) { a.SetControl("rx", 1, 0); run(a, 0, 100); }               // mid-start
		if (phase == 1) { a.ApplyPreset("running", 0); run(a, 0, 600); }             // online
		if (phase == 2) { a.ApplyPreset("running", 0); run(a, 0, 600); a.Therm().SetTemp("core", 720); run(a, 600, 20); } // scrammed, decaying
		ShipSystems b;
		REQUIRE(b.Load(d, err));
		for (auto& l : lines(a)) CHECK(b.ParseLine(l));
		run(a, 1000, 600); run(b, 1000, 600);
		CHECK(lines(a) == lines(b));
	}
	ShipSystems c; Description d; std::string err;
	REQUIRE(LoadDescription(json, d, err));
	REQUIRE(c.Load(d, err));
	auto before = c.SaveLines();
	CHECK_FALSE(c.ParseLine("SYS RX nope 2 0 0 0 0 0"));
	CHECK_FALSE(c.ParseLine("SYS RX rx 4 0 0 0 0 0"));
	CHECK_FALSE(c.ParseLine("SYS RX rx 2 0 0 0 0 1.5"));
	CHECK_FALSE(c.ParseLine("SYS RX rx 2 0 x 0 0 0"));
	CHECK_FALSE(c.ParseLine("SYS RX rx 2 0 0 0 0"));
	CHECK(c.SaveLines() == before);
}

TEST_CASE("quick start brings the reactor online", "[systems][reactor]")
{
	ShipSystems s; Description d; std::string err;
	REQUIRE(LoadDescription(Fixture("reactor.json"), d, err));
	REQUIRE(s.Load(d, err));
	REQUIRE(s.ApplyPreset("cold", 0));
	Environment e;
	s.Step(0, 1, e);
	double core = s.Therm().Temp("core");
	REQUIRE(s.ApplyPreset("running", 1));
	CHECK(s.Elec().ReactorState("rx") == Rx::On);
	CHECK(s.Therm().Temp("core") == core);
}

namespace {
bool Has(const ShipSystems& s, const std::string& code, AlertLevel lv)
{
	for (auto& a : s.Warn().Active()) if (a.code == code && a.level == lv) return true;
	return false;
}
}

TEST_CASE("reactor alerts", "[systems][reactor]")
{
	ShipSystems s; Description d; std::string err;
	REQUIRE(LoadDescription(Fixture("reactor.json"), d, err));
	REQUIRE(s.Load(d, err));
	Environment e;
	s.Step(0, 1, e); // off, the battery carries the load
	CHECK(Has(s, "RX_OFF:rx", AlertLevel::Caution));
	s.SetControl("rx", 1, 1);
	s.Step(1, 1, e);
	CHECK(Has(s, "RX_START:rx", AlertLevel::Caution));
	CHECK_FALSE(Has(s, "RX_OFF:rx", AlertLevel::Caution));
	s.Step(2, 300, e);
	REQUIRE(s.Elec().ReactorState("rx") == Rx::On);
	CHECK_FALSE(Has(s, "RX_START:rx", AlertLevel::Caution));
	s.Therm().SetTemp("core", 650);
	s.Step(302, 1, e);
	CHECK(Has(s, "RX_HOT:rx", AlertLevel::Caution));
	s.Therm().SetTemp("core", 705);
	s.Step(303, 1, e);
	CHECK(Has(s, "RX_SCRAM:rx", AlertLevel::Warning));
	CHECK(s.Warn().MasterWarning());
	CHECK_FALSE(Has(s, "RX_HOT:rx", AlertLevel::Caution));
}

// ---- the pilot's reactor controls (all optional) ----

namespace {
std::string Controls()
{
	std::string j = Replace(Fixture("reactor.json"), "\"thrustLeak\":0.001}", "\"thrustLeak\":0.001,\"modeControl\":\"mode\",\"scramControl\":\"scram\","
		"\"manualControl\":\"man\",\"drumControl\":\"drums\",\"manualStartControl\":\"mstart\",\"scramInhibitControl\":\"inhibit\",\"coolControl\":\"cool\","
		"\"readyRamp\":1,\"readyHeat\":30000,\"damageTemp\":750,\"coolFlow\":1}");
	return Replace(j, "{\"id\":\"rad\",\"positions\":2,\"initial\":1}", "{\"id\":\"rad\",\"positions\":2,\"initial\":1},"
		"{\"id\":\"mode\",\"positions\":4,\"initial\":1},{\"id\":\"scram\",\"positions\":2,\"initial\":0},{\"id\":\"man\",\"positions\":2,\"initial\":0},"
		"{\"id\":\"drums\",\"min\":0,\"max\":1,\"initial\":0},{\"id\":\"mstart\",\"positions\":2,\"initial\":0},"
		"{\"id\":\"inhibit\",\"positions\":2,\"initial\":0},{\"id\":\"cool\",\"positions\":2,\"initial\":0}");
}
double Ramp(Rig& r) { double t = 0; r.env.thrustDemand["rx"] = 1; while (r.el.ThrustAvailable("rx") < 0.999 && t < 20) { r.Step(0.1); t += 0.1; } return t; }
}

TEST_CASE("reactor controls at rest change nothing", "[systems][reactor][controls]")
{
	Rig a, b(Controls());
	for (Rig* r : {&a, &b}) { r->Online(); r->ctl["big"] = 1; }
	for (int i = 0; i < 400; i++) {
		a.temp["core"] = b.temp["core"] = 500 + i * 0.6;
		const double want = i % 100 < 30 ? 1 : 0;
		a.env.thrustDemand["rx"] = b.env.thrustDemand["rx"] = want;
		a.Step(0.5); b.Step(0.5);
		REQUIRE(a.el.SourceOutput("rx") == b.el.SourceOutput("rx"));
		REQUIRE(a.el.LoadHeat("core") == b.el.LoadHeat("core"));
		REQUIRE(a.el.ThrustAvailable("rx") == b.el.ThrustAvailable("rx"));
		REQUIRE(a.el.ReactorState("rx") == b.el.ReactorState("rx"));
	}
}

TEST_CASE("reactor modes", "[systems][reactor][controls]")
{
	Rig r(Controls()); r.Online();
	CHECK(Ramp(r) == Approx(5).margin(0.2));
	r.env.thrustDemand["rx"] = 0; r.Step(0.1);
	r.ctl["mode"] = 3; r.Step(0.1);
	const double hot = r.el.LoadHeat("core");
	r.ctl["mode"] = 1; r.Step(0.1);
	CHECK(hot - r.el.LoadHeat("core") == Approx(30000));
	r.ctl["mode"] = 3;
	CHECK(Ramp(r) == Approx(1).margin(0.2));
	for (int mode : {0, 2}) { r.ctl["mode"] = mode; r.Step(0.1); CHECK(r.el.ThrustAvailable("rx") == 0); }
	CHECK(r.el.ReactorCapacity("rx") == Approx(15000));
	r.ctl["mode"] = 0; r.Step(0.1);
	CHECK(r.el.ReactorCapacity("rx") == Approx(1500));
}

TEST_CASE("scram button", "[systems][reactor][controls]")
{
	Rig r(Controls()); r.Online(); r.Step(1);
	r.ctl["inhibit"] = 1; r.ctl["scram"] = 1; r.Step(0.1); // (works under scram inhibit too)
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);
	r.ctl["scram"] = 0; r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);
	r.ctl["rx"] = 0; r.Step(1); CHECK(r.el.ReactorState("rx") == Rx::Off);
	r.ctl["rx"] = 1; r.Step(1); CHECK(r.el.ReactorState("rx") == Rx::Starting);
}

TEST_CASE("manual drums heat the core, wanted or not", "[systems][reactor][controls]")
{
	Rig r(Controls()); r.Online(); r.ctl["man"] = 1; r.ctl["drums"] = 1;
	for (int i = 0; i < 400; i++) r.Step(0.1);
	CHECK(r.el.SourceOutput("rx") == Approx(6000).epsilon(0.5));
	CHECK(r.el.LoadHeat("core") + r.el.SourceOutput("rx") == Approx(60000).epsilon(0.01));
	r.env.thrustDemand["rx"] = 1; r.ctl["drums"] = 0.4;
	for (int i = 0; i < 400; i++) r.Step(0.1);
	CHECK(r.el.ThrustAvailable("rx") == Approx(0.4).epsilon(0.01));
	r.temp["core"] = 660; r.env.thrustDemand["rx"] = 0; r.ctl["drums"] = 1;
	for (int i = 0; i < 400; i++) r.Step(0.1);
	CHECK(r.el.ReactorCapacity("rx") == Approx(15000).epsilon(0.01)); // no derating
	r.temp["core"] = 701; r.Step(0.1);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);                    // but it still scrams
}

TEST_CASE("manual start", "[systems][reactor][controls]")
{
	auto fly = [](double lead, double& t) {
		Rig r(Controls()); r.ctl["rx"] = 1; r.ctl["mstart"] = 1;
		for (t = 0; t < 400; t += 0.1) {
			const double done = r.el.ReactorElapsed("rx") / 240;
			r.ctl["drums"] = lead < 0 ? 0.5 : std::min(1.0, 0.35 + 0.3 * done + lead);
			r.Step(0.1);
			if (r.el.ReactorState("rx") == Rx::On || r.el.ReactorState("rx") == Rx::Scrammed) break;
		}
		return r.el.ReactorState("rx");
	};
	double t;
	CHECK(fly(0.35, t) == Rx::On); CHECK(t > 60); CHECK(t < 90);
	CHECK(fly(0.6, t) == Rx::Scrammed); CHECK(t < 5);
	CHECK(fly(-1, t) == Rx::Starting); // the drums left where they are: it stops climbing
	Rig r(Controls()); r.ctl["rx"] = 1; r.Step(1);
	const double n0 = r.el.NeutronPower("rx");
	for (int i = 0; i < 238; i++) r.Step(1);
	CHECK(n0 < 2e-6); CHECK(r.el.NeutronPower("rx") > 0.02);
}

TEST_CASE("scram inhibit wears the core out", "[systems][reactor][controls]")
{
	Rig r(Controls()); r.Online(); r.ctl["inhibit"] = 1; r.temp["core"] = 740;
	for (int i = 0; i < 1000; i++) r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::On);
	CHECK(r.el.CoreCondition("rx") == 1);
	CHECK(r.el.ReactorCapacity("rx") == Approx(15000));
	r.temp["core"] = 850;
	for (int i = 0; i < 300; i++) r.Step(1);
	CHECK(r.el.CoreCondition("rx") == Approx(0.5).margin(0.01));
	Electrical::RxSave s; REQUIRE(r.el.GetReactor("rx", s)); CHECK(s.core == r.el.CoreCondition("rx"));
	for (int i = 0; i < 310; i++) r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);
	r.temp["core"] = 300; r.ctl["rx"] = 0; r.Step(1); r.ctl["rx"] = 1; r.Step(1); r.el.StartSourcesNow(); r.Step(1);
	CHECK(r.el.ReactorState("rx") == Rx::Scrammed);                    // for good
}

TEST_CASE("emergency cooling, time to limit and saves", "[systems][reactor][controls]")
{
	Description d; std::string err;
	REQUIRE(LoadDescription(Controls(), d, err));
	ShipSystems s; REQUIRE(s.Load(d, err));
	Environment env;
	s.ApplyPreset("running", 0); s.SetControl("pump", 0, 0); s.SetControl("man", 1, 0); s.SetControl("drums", 1, 0);
	for (int i = 0; i < 200; i++) s.Step(i, 1, env);
	const double left = s.TimeToLimit("rx"); REQUIRE(left > 0);
	double t = 0; while (s.Therm().Temp("core") < 620 && t < 5000) { s.Step(t, 1, env); t++; }
	CHECK(t == Approx(left).epsilon(0.1));
	ShipSystems b; REQUIRE(b.Load(d, err));
	for (auto& l : s.SaveLines()) REQUIRE(b.ParseLine(l));
	CHECK(b.SaveLines() == s.SaveLines());
	CHECK(b.ParseLine("SYS RX rx 2 240 1000 50 0 0"));                  // an older save
	CHECK_FALSE(b.ParseLine("SYS RX rx 2 240 1000 50 0 0 0.5"));
	CHECK_FALSE(b.ParseLine("SYS RX rx 2 240 1000 50 0 0 0.5 1.5"));
	s.SetControl("scram", 1, 0); s.SetControl("cool", 1, 0);
	double kg = 0; t = 0;
	while (s.Therm().Temp("core") > 402 && t < 300) { s.Step(t, 0.5, env); kg += 0.5 * s.Elec().CoolFlow("rx"); t += 0.5; }
	CHECK(t < 60); CHECK(kg > 3); CHECK(kg < 60);
	for (double dt : {60.0, 3600.0}) { s.Step(t, dt, env); CHECK(s.Therm().Temp("core") > 250); CHECK(std::isfinite(s.Therm().Temp("core"))); }
}

TEST_CASE("reactor controls stay finite at any time step", "[systems][reactor][controls]")
{
	Description d; std::string err;
	REQUIRE(LoadDescription(Controls(), d, err));
	ShipSystems s; REQUIRE(s.Load(d, err));
	Environment env; s.ApplyPreset("running", 0);
	for (const char* c : {"man", "inhibit", "cool"}) s.SetControl(c, 1, 0);
	s.SetControl("drums", 1, 0); s.SetControl("mode", 3, 0);
	for (int i = 0; i < 300; i++) {
		s.Step(i, i % 3 == 0 ? 3600 : i % 3 == 1 ? 60 : 0.02, env);
		REQUIRE(std::isfinite(s.Therm().Temp("core"))); REQUIRE(s.Therm().Temp("core") > 50); REQUIRE(s.Therm().Temp("core") < 2000);
	}
}
