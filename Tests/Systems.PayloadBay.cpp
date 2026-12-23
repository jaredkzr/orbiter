// The payload bay: payload files, placing by the rules of the DG-V's spec 7.2, sums, scenario line.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "PayloadBay.h"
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

TEST_CASE ("the shipped payloads load, fit an empty bay and stay within it", "[bay][shipped]")
{
	PayloadBay b = Shipped ();
	CHECK (b.Types ().size () == 6);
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
		if (b.Mass () > most) { most = b.Mass (); sm = b.Save (); }
		for (int s = from; s < b.Sections (); s++) for (auto &t : b.Types ()) { PayloadBay n = b; if (n.Add (t.id, s)) self (self, n, s + t.length); }
	};
	go (go, empty, 0);
	INFO (count << " loads; aft " << lo << " " << slo << "; forward " << hi << " " << shi << "; heaviest " << most << " " << sm);
	CHECK (count > 100);
	CHECK (lo > -1.26); CHECK (hi < -0.60); CHECK (most <= 4950);
}
