// The payload bay: payload files, placing by the rules of the DG-V's spec 7.2, sums, scenario line.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "PayloadBay.h"
#include <fstream>
#include <cmath>
#include <set>
#include "ShipSystems.h"
#include <algorithm>

using namespace osys;
using Catch::Approx;
using Why = PayloadBay::Why;

namespace {
PayloadBay Shipped ()
{
	std::vector<std::string> errors;
	auto t = LoadPayloadFolder (DGV_PAYLOADS, errors);
	for (auto &e : errors) FAIL_CHECK (e);
	return PayloadBay (t, 2.9);
}
const char *DRAW = R"("top":[["rect","body",0,-1,1,1]],"side":[["circle","body",0.5,0,0.3]])";
std::string File (const std::string &rest) { return "{" + rest + (rest.empty () ? "" : ",") + DRAW + "}"; }
std::string Refused (const std::string &text) { PayloadType p; std::string e; CHECK_FALSE (LoadPayload (text, p, e)); return e; }
}

TEST_CASE ("payload file: values and defaults", "[bay]")
{
	PayloadType p; std::string e;
	REQUIRE (LoadPayload (File (R"("id":"box_1","name":"Box","length":2,"mass":500)"), p, e));
	CHECK (p.cg == 1.0); CHECK_FALSE (p.releasable); CHECK_FALSE (p.atAirlock); CHECK (p.beds == 0);
	REQUIRE (p.top.size () == 1); CHECK (p.top[0].u1 == 1); CHECK (p.top[0].r == 0);
	REQUIRE (p.side.size () == 1); CHECK (p.side[0].kind == PayloadShape::Kind::Circle); CHECK (p.side[0].r == 0.3);
	const PayloadBox b = BodyBox (p);
	CHECK (b.half == 1); CHECK (b.u0 == 0); CHECK (b.u1 == 1); CHECK (b.y0 == -0.3); CHECK (b.y1 == 0.3);
}

TEST_CASE ("payload file: a bad one is refused with its reason", "[bay]")
{
	CHECK (Refused ("{").rfind ("JSON", 0) == 0);
	CHECK (Refused ("[1]") == "must be an object");
	CHECK (Refused (File (R"("name":"B","length":1,"mass":5)")) == "id: missing");
	CHECK (Refused (File (R"("id":"a b","name":"B","length":1,"mass":5)")).rfind ("id:", 0) == 0);
	CHECK (Refused (File (R"("id":"b","name":"B","length":1.5,"mass":5)")).rfind ("length:", 0) == 0);
	CHECK (Refused (File (R"("id":"b","name":"B","length":0,"mass":5)")).rfind ("length:", 0) == 0);
	CHECK (Refused (File (R"("id":"b","name":"B","length":1,"mass":-5)")).rfind ("mass:", 0) == 0);
	CHECK (Refused (File (R"("id":"b","name":"B","length":1,"mass":"5")")).rfind ("mass:", 0) == 0);
	CHECK (Refused (File (R"("id":"b","name":"B","length":1,"mass":5,"cg":2)")).rfind ("cg:", 0) == 0);
	CHECK (Refused (File (R"("id":"b","name":"B","length":1,"mass":5,"o2":3,"hydrogen":3)")).rfind ("mass:", 0) == 0);
	CHECK (Refused (R"({"id":"b","name":"B","length":1,"mass":5})").rfind ("top:", 0) == 0);
	CHECK (Refused (R"({"id":"b","name":"B","length":1,"mass":5,"top":[["blob","body",0,0,1,1]]})").rfind ("top[0]:", 0) == 0);
	CHECK (Refused (R"({"id":"b","name":"B","length":1,"mass":5,"top":[["rect","line",0,0,1,1]],"side":[["rect","body",0,0,1,1]]})").rfind ("top, side:", 0) == 0);
}

TEST_CASE ("payload file: what it shows and does on the cockpit's payload section", "[bay][panel]")
{
	auto with = [](const std::string &panel) { return File (R"("id":"b","name":"B","length":1,"mass":5,"panel":)" + panel); };
	PayloadType p; std::string e;
	REQUIRE (LoadPayload (File (R"("id":"b","name":"B","length":1,"mass":5)"), p, e));
	CHECK (p.lines.empty ()); CHECK (p.keys.empty ());
	REQUIRE (LoadPayload (with (R"({"status":[{"label":"TEMP","channel":"t","offset":-273.15,"digits":1,"unit":"C"},{"label":"DOOR","channel":"ship:d","names":["SHUT","OPEN"]}],
		"keys":[{"label":["OPEN","SHUT"],"by":"d","action":"toggle:d","lit":"d","ready":"r"},{"label":"PING","action":"ping"}]})"), p, e));
	REQUIRE (p.lines.size () == 2); CHECK (p.lines[0].scale == 1); CHECK (p.lines[0].offset == -273.15); CHECK (p.lines[0].full == 0); CHECK (p.lines[1].names.size () == 2);
	REQUIRE (p.keys.size () == 2); CHECK (p.keys[0].label[1] == "SHUT"); CHECK (p.keys[0].by == "d"); CHECK (p.keys[1].label.size () == 1); CHECK (p.keys[1].ready.empty ());
	const std::string key = R"({"label":"A","action":"a"})";
	CHECK (Refused (with ("[]")).rfind ("panel:", 0) == 0);
	CHECK (Refused (with (R"({"keys":{}})")).rfind ("panel.keys:", 0) == 0);
	CHECK (Refused (with (R"({"keys":[)" + key + "," + key + "," + key + "," + key + "," + key + "," + key + "]}")).rfind ("panel.keys:", 0) == 0);
	CHECK (Refused (with (R"({"keys":[)" + key + R"(,{"label":"B"}]})")) == "panel.keys[1]: action: missing");
	CHECK (Refused (with (R"({"keys":[{"label":["A","B"],"action":"a"}]})")).rfind ("panel.keys[0]: by:", 0) == 0);
	CHECK (Refused (with (R"({"keys":[{"label":"FAR TOO LONG A LABEL","action":"a"}]})")).rfind ("panel.keys[0]: label:", 0) == 0);
	CHECK (Refused (with (R"({"status":[{"label":"A"}]})")) == "panel.status[0]: channel: missing");
	CHECK (Refused (with (R"({"status":[7]})")) == "panel.status[0]: must be an object");
}

TEST_CASE ("the shipped payloads load, fit an empty bay and stay within it", "[bay][shipped]")
{
	PayloadBay b = Shipped ();
	CHECK (b.Types ().size () == 7);
	for (auto &t : b.Types ()) {
		INFO (t.id);
		CHECK (b.Place (t.id) == 0);
		CHECK (t.releasable == (t.id == "satellite" || t.id.rfind ("crate_", 0) == 0));
		CHECK_FALSE (t.top.empty ()); CHECK_FALSE (t.side.empty ());
		auto within = [&](const std::vector<PayloadShape> &d, double lo, double hi) {
			for (auto &s : d) {
				const bool c = s.kind == PayloadShape::Kind::Circle;
				CHECK ((c ? s.u0 - s.r : std::min (s.u0, s.u1)) >= 0); CHECK ((c ? s.u0 + s.r : std::max (s.u0, s.u1)) <= t.length);
				CHECK ((c ? s.q0 - s.r : std::min (s.q0, s.q1)) >= lo); CHECK ((c ? s.q0 + s.r : std::max (s.q0, s.q1)) <= hi);
			}
		};
		within (t.top, -0.98, 0.98);   // between the bay's frames
		within (t.side, -0.6, 1.2);    // floor to the doors' mechanism
	}
}

TEST_CASE ("placing", "[bay]")
{
	PayloadBay b = Shipped ();
	SECTION ("the living module stands at the airlock, once") {
		CHECK_FALSE (b.Fits ("living_module", 1));
		REQUIRE (b.Add ("living_module", 0));
		CHECK (b.Refusal ("living_module") == Why::Aboard);
		CHECK (b.Place ("satellite") == 3);
		CHECK (b.Step (0, 1) == -1);
	}
	SECTION ("no overlap, nothing past the end") {
		REQUIRE (b.Add ("crate_medium", 1));
		CHECK_FALSE (b.Add ("crate_small", 1)); CHECK_FALSE (b.Add ("crate_small", 2)); CHECK_FALSE (b.Fits ("satellite", 0));
		CHECK_FALSE (b.Fits ("satellite", 4)); CHECK_FALSE (b.Fits ("crate_small", 5)); CHECK_FALSE (b.Fits ("crate_small", -1));
		CHECK (b.Refusal ("living_module") == Why::FrontTaken);
		REQUIRE (b.Add ("satellite", 3));
		CHECK (b.Refusal ("hydrogen_tank") == Why::NoRoom);
		CHECK (b.Refusal ("crate_small") == Why::Fits);
		CHECK (b.Refusal ("nothing") == Why::Unknown);
	}
	SECTION ("four at most: one release key each") {
		for (int i = 0; i < 4; i++) REQUIRE (b.Add ("crate_small", i));
		CHECK (b.Refusal ("crate_small") == Why::Full);
		CHECK_FALSE (b.Add ("crate_small", 4));
		CHECK (b.Move (3, 4));                      // a full bay's payloads still move
		CHECK (b.Items ()[3].at == 4);
	}
	SECTION ("moving: over a neighbour to the next free place, in order from the front") {
		REQUIRE (b.Add ("crate_small", 0)); REQUIRE (b.Add ("supply_pack", 1));
		CHECK (b.Step (0, 1) == 2);
		CHECK_FALSE (b.Move (0, 1));
		REQUIRE (b.Move (0, 2));
		CHECK (b.Items ()[0].type == "supply_pack"); CHECK (b.Items ()[1].type == "crate_small");
		CHECK (b.Remove (0)); CHECK_FALSE (b.Remove (1)); CHECK (b.Items ().size () == 1);
	}
}

TEST_CASE ("sums", "[bay]")
{
	PayloadBay b = Shipped ();
	CHECK (b.Mass () == 0); CHECK (b.MomentZ () == 0);
	CHECK (b.SupplyDays (4, 4, 60) == Approx (1));                 // the ship's own food
	CHECK (b.SupplyDays (0, 4, 60) == 0);
	REQUIRE (b.Add ("living_module", 0)); REQUIRE (b.Add ("supply_pack", 3));
	CHECK (b.Mass () == Approx (1700));
	CHECK (b.MomentZ () == Approx (1400 * (2.9 - 1.5) + 300 * (2.9 - 3.5)));
	CHECK (b.Beds () == 4);
	CHECK (b.SupplyDays (4, 4, 60) == Approx ((4 + 28 + 14) / 4.0));
	CHECK (b.SupplyDays (4, 1000, 0) == Approx (20 / 0.84 / 4));   // oxygen short
	b.Clear (); REQUIRE (b.Add ("hydrogen_tank", 0)); CHECK (b.Hydrogen () == 2100);
}

TEST_CASE ("the scenario line", "[bay]")
{
	PayloadBay b = Shipped (); std::string e;
	CHECK (b.Save () == "EMPTY");
	REQUIRE (b.Load ("living_module 0 crate_small 4", e));
	CHECK (b.Save () == "living_module 0 crate_small 4");
	for (const char *bad : {"", "crate_small", "crate_small x", "ghost 1", "satellite 4", "satellite 0 crate_small 1", "EMPTY crate_small 1"}) {
		INFO (bad);
		CHECK_FALSE (b.Load (bad, e)); CHECK_FALSE (e.empty ());
		CHECK (b.Save () == "living_module 0 crate_small 4");      // as it was
	}
	REQUIRE (b.Load ("EMPTY", e)); CHECK (b.Items ().empty ());
}

// Every load the window allows: the ship's centre of mass (DgvHull.h MASS_*) stays between the two that
// Scenario.DGVPayloadFlightTest flies, and none is heavier than its heaviest. A new payload that goes past them
// needs a new flight test.
TEST_CASE ("every possible load is within what was flown", "[bay][shipped]")
{
	const PayloadBay empty = Shipped ();
	auto cg = [](const PayloadBay &b, double prop) {
		const double ship = 8580 * -1.745 + (11000 - 8580) * 0.544;
		return (ship + prop * -0.838 + b.MomentZ ()) / (11000 + prop + b.Mass ());
	};
	double lo = 1e9, hi = -1e9, most = 0; std::string slo, shi, sm; int count = 0;
	auto go = [&](auto &self, const PayloadBay &b, int from) -> void {
		count++;
		const double z = cg (b, 0), f = cg (b, 13500);
		if (std::min (z, f) < lo) { lo = std::min (z, f); slo = b.Save (); }
		if (std::max (z, f) > hi) { hi = std::max (z, f); shi = b.Save (); }
		for (int k = 0; k < 1 << b.Items ().size (); k++) {             // each payload full or used up, in every combination
			PayloadBay u = b;
			for (size_t i = 0; i < b.Items ().size (); i++) if (k >> i & 1) u.SetContents (b.Items ()[i].at, {b.Items ()[i].type});
			for (double c : {cg (u, 0), cg (u, 13500)}) { CHECK (c > -1.26); CHECK (c < -0.60); }
		}
		if (b.Mass () > most) { most = b.Mass (); sm = b.Save (); }
		for (int s = from; s < b.Sections (); s++) for (auto &t : b.Types ()) { PayloadBay n = b; if (n.Add (t.id, s)) self (self, n, s + t.length); }
	};
	go (go, empty, 0);
	INFO (count << " loads; aft " << lo << " " << slo << "; forward " << hi << " " << shi << "; heaviest " << most << " " << sm);
	CHECK (count > 100);
	CHECK (lo > -1.26); CHECK (hi < -0.60); CHECK (most <= 4950);
}

TEST_CASE ("payloads give what they hold to the ship", "[bay][contents]")
{
	PayloadBay b = Shipped (); std::string e;
	REQUIRE (b.Load ("hydrogen_tank 0 supply_pack 2 supply_pack 3", e));
	const double m0 = b.Mass (), z0 = b.MomentZ ();
	CHECK (b.SaveContents ().empty ());

	Stores ship; ship.Init ({{"o2", "o2", 60, 0.5}, {"food", "food", 4, 0.25}});
	b.Feed (ship);
	CHECK (ship.Mass (0) == Approx (60)); CHECK (ship.Mass (1) == Approx (4));
	CHECK (b.O2 () == Approx (10)); CHECK (b.Food () == Approx (25));
	CHECK (b.Mass () == Approx (m0 - 30));                          // the oxygen went; food eaten stays aboard as waste
	CHECK (ship.TotalMass () == Approx (60));
	CHECK (b.TakeHydrogen (100) == Approx (100));
	CHECK (b.TakeHydrogen (5000) == Approx (2000)); CHECK (b.TakeHydrogen (1) == 0);
	CHECK (b.Mass () == Approx (m0 - 30 - 2100));
	// 2100 kg from the tank, 20 kg from the first pack and 10 from the second, each at its place
	CHECK (b.MomentZ () == Approx (z0 - 2100 * (2.9 - 1) - 20 * (2.9 - 2.5) - 10 * (2.9 - 3.5)));

	PayloadBay c = Shipped (); REQUIRE (c.Load (b.Save (), e));
	CHECK (c.Mass () == Approx (m0));
	for (auto &l : b.SaveContents ()) CHECK (c.LoadContents (l));
	CHECK (c.Mass () == b.Mass ()); CHECK (c.O2 () == b.O2 ()); CHECK (c.Food () == b.Food ()); CHECK (c.Hydrogen () == 0);
	for (const char *bad : {"", "0", "1 0 0 0", "0 x 0 0", "0 0 nan 0"}) { INFO (bad); CHECK_FALSE (c.LoadContents (bad)); }
	// the release keys keep their numbers when one has gone, also when saved
	PayloadBay k = Shipped (); REQUIRE (k.Load ("crate_small 0 satellite 1 crate_medium 3", e));
	CHECK (k.SaveContents ().empty ()); CHECK (k.ByKey (3) == 2); CHECK (k.ByKey (4) == -1); CHECK (k.ByKey (0) == -1);
	REQUIRE (k.Remove (k.ByKey (2)));
	CHECK (k.ByKey (2) == -1); CHECK (k.ByKey (3) == 1);
	PayloadBay l = Shipped (); REQUIRE (l.Load (k.Save (), e)); CHECK (l.ByKey (3) == -1);
	for (auto &line : k.SaveContents ()) CHECK (l.LoadContents (line));
	CHECK (l.ByKey (1) == 0); CHECK (l.ByKey (3) == 1); CHECK (l.Items ()[l.ByKey (3)].type == "crate_medium");
	REQUIRE (l.Add ("supply_pack", 1)); CHECK (l.ByKey (3) == 2);            // loaded again: numbered again
	CHECK (c.LoadContents ("2 1e9 -5 7")); CHECK (c.Items ()[1].food == 14); CHECK (c.Items ()[1].o2 == 0); CHECK (c.Items ()[1].hydrogen == 0);
}

TEST_CASE ("four people live a week on the module and a supply pack", "[bay][longrun][shipped]")
{
	struct Run { double co2 = 0, moduleCo2 = 0, o2lo = 1e9, hot = 0, food = 0, o2 = 0; std::set<std::string> alerts; };
	auto week = [](bool module) {
		Description d; std::string e;
		REQUIRE (LoadDescriptionFile (DGV_SYSTEMS, d, e));
		ShipSystems s; REQUIRE (s.Load (d, e));
		s.SetFailuresEnabled (true);
		REQUIRE (s.ApplyPreset ("running", 0));
		s.SetControl ("rad_deployed", 1, 0); for (const char *c : {"module", "open_in", "open_mod", "open_through"}) s.SetControl (c, module, 0);
		s.Air ().SetCrewCount (4);
		PayloadBay b = Shipped ();
		REQUIRE (b.Load (module ? "living_module 0 supply_pack 3" : "EMPTY", e));
		Run r;
		for (double t = 0; t < 7 * 86400 - 1e-6; t += 60) {
			Environment env;                                        // low orbit: 55 of 90 minutes in the sun
			const bool sun = std::fmod (t, 5400) < 3300;
			env.sunDir = {0, 1, 0}; env.sunFlux = sun ? 1361 : 0; env.planetDir = {0, -1, 0}; env.planetIR = 230; env.albedoFlux = sun ? 300 : 0;
			s.Step (t, 60, env);
			b.Feed (s.Store ());
			r.co2 = std::max (r.co2, s.Air ().PCO2 ("cabin")); r.moduleCo2 = std::max (r.moduleCo2, s.Air ().PCO2 ("module"));
			r.o2lo = std::min (r.o2lo, s.Air ().PO2 ("cabin")); r.hot = std::max (r.hot, s.Therm ().Temp ("cabin"));
			for (auto &a : s.Warn ().Active ()) r.alerts.insert (a.code);
		}
		r.food = b.Food () + s.Store ().Mass (s.Store ().Find ("food")); r.o2 = b.O2 () + s.Store ().Mass (s.Store ().Find ("o2"));
		return r;
	};
	const Run with = week (true), bare = week (false);
	INFO ("CO2 " << with.co2 << " Pa, in the module " << with.moduleCo2 << "; O2 min " << with.o2lo << "; hottest " << with.hot << " K; left: food " << with.food << ", O2 " << with.o2);
	for (auto &a : with.alerts) UNSCOPED_INFO (a);
	CHECK (with.food == Approx (4 + 28 + 14 - 28).margin (0.01));
	CHECK (with.o2 == Approx (80 - 28 * 0.84).margin (2));
	CHECK (with.co2 < 500); CHECK (with.moduleCo2 < 500); CHECK (with.o2lo > 20000); CHECK (with.hot < 300);
	CHECK (with.alerts.empty ());
	CHECK (bare.food == 0);                                         // the ship's own lasts four people a day
	CHECK (bare.moduleCo2 < 45);                                    // no module aboard: its air is out of it
}

TEST_CASE ("the living module's fan mixes its air with the cabin's", "[bay][shipped]")
{
	// scrubber off, four aboard: hours until the cabin's CO2 reaches 4 kPa
	auto run = [](bool module, bool breaker, double &moduleCo2) {
		Description d; std::string e;
		REQUIRE (LoadDescriptionFile (DGV_SYSTEMS, d, e));
		ShipSystems s; REQUIRE (s.Load (d, e));
		REQUIRE (s.ApplyPreset ("running", 0));
		s.SetControl ("scrubber", 0, 0); for (const char *c : {"module", "open_in", "open_mod", "open_through"}) s.SetControl (c, module, 0); s.SetControl ("cb_bay", breaker, 0);
		s.Air ().SetCrewCount (4);
		Environment env; env.atmPressure = 101325; env.atmTemp = 290; env.atmDensity = 1.2;
		double t = 0;
		for (; t < 86400 && s.Air ().PCO2 ("cabin") < 4000; t += 10) s.Step (t, 10, env);
		moduleCo2 = s.Air ().PCO2 ("module");
		return t / 3600;
	};
	double none, fan, still;
	const double hNone = run (false, true, none), hFan = run (true, true, fan), hStill = run (true, false, still);
	INFO ("hours: no module " << hNone << ", with " << hFan << ", fan without power " << hStill << "; the module's CO2 " << none << ", " << fan << ", " << still);
	CHECK (hFan == Approx (hNone * (8.7 + 8.4) / 8.7).epsilon (0.05));      // twice the air, twice the time
	CHECK (fan > 3800); CHECK (none == Approx (40).margin (2));
	CHECK (hStill < 1.2 * hNone); CHECK (still < 1000);
}

TEST_CASE ("changing a load: which payload is which", "[bay][change]")
{
	std::string e;
	PayloadBay bay = Shipped ();
	REQUIRE (bay.Load ("supply_pack 0 supply_pack 1 crate_small 4", e));
	bay.SetContents (1, {"supply_pack", 1, 3, 2, 0});
	PayloadBay next = bay;
	next.Begin ();
	CHECK_FALSE (next.Changed (bay));

	SECTION ("moved and back again is no change; a moved one keeps its contents") {
		REQUIRE (next.Move (1, 3));
		CHECK (next.Changed (bay));
		CHECK (next.SaveChange () == "supply_pack 0 0 supply_pack 3 1 crate_small 4 4");
		CHECK (next.Items ()[1].food == 3);
		REQUIRE (next.Move (1, 1));
		CHECK_FALSE (next.Changed (bay));
	}
	SECTION ("a used one taken off and a new one put there is a change, and full") {
		REQUIRE (next.Remove (1)); REQUIRE (next.Add ("supply_pack", 1));
		CHECK (next.Changed (bay));
		CHECK (next.Items ()[1].food == bay.Type ("supply_pack")->food);
		CHECK (next.Follow (bay));
		CHECK (next.Items ()[1].food == bay.Type ("supply_pack")->food);
	}
	SECTION ("a line keeps what is aboard: in its place first, then of its kind") {
		REQUIRE (next.Load ("supply_pack 1 supply_pack 2 supply_pack 3", e));
		next.Keep (bay);
		CHECK (next.SaveChange () == "supply_pack 1 1 supply_pack 2 0 supply_pack 3 -1");
		CHECK (next.Items ()[0].food == 3);
	}
	SECTION ("a payload gone from the bay is noticed; contents follow") {
		bay.SetContents (0, {"supply_pack", 0, 1, 1, 0});
		CHECK (next.Follow (bay)); CHECK (next.Items ()[0].food == 1);
		REQUIRE (bay.Remove (0));
		CHECK_FALSE (next.Follow (bay));
	}
	SECTION ("the recorded line comes back; a bad one changes nothing") {
		REQUIRE (next.Move (1, 3)); REQUIRE (next.Remove (0));
		PayloadBay b = bay;
		REQUIRE (b.LoadChange (next.SaveChange (), e));
		CHECK (b.SaveChange () == next.SaveChange ());
		CHECK_FALSE (b.LoadChange ("satellite 0", e)); CHECK (b.SaveChange () == next.SaveChange ());
		REQUIRE (b.LoadChange ("EMPTY", e)); CHECK (b.Items ().empty ());
	}
}
