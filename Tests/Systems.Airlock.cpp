// The airlock's doors: when they open, what is refused, and the air through them in the DG-V's own systems.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Airlock.h"
#include "ShipSystems.h"

using namespace osys;
using Catch::Approx;

TEST_CASE ("an airlock door waits for equal pressure", "[airlock]")
{
	Airlock a;
	const bool in[2] = {true, false}, none[2] = {false, false};
	a.Step (10, in, {101e3, 0, 0});
	CHECK_FALSE (a.Open (Airlock::INNER));
	a.Step (1.5, in, {60e3, 59.5e3, 0});
	CHECK (a.Pos (Airlock::INNER) == Approx (0.5));
	CHECK_FALSE (a.Open (Airlock::OUTER));
	a.Step (10, in, {60e3, 59.5e3, 0});
	CHECK (a.Pos (Airlock::INNER) == 1);
	a.Step (1.5, none, {60e3, 60e3, 0});
	CHECK (a.Pos (Airlock::INNER) == Approx (0.5));
}

TEST_CASE ("never both doors open to a lower pressure", "[airlock]")
{
	Airlock a;
	const Airlock::Air space {101e3, 101e3, 0}, pad {101e3, 101e3, 101.3e3}, module {101e3, 101e3, 101e3};
	const bool none[2] = {false, false}, in[2] = {true, false}, out[2] = {false, true};
	CHECK (a.Refusal (Airlock::INNER, none, space).empty ());
	CHECK (a.Refusal (Airlock::OUTER, none, space).empty ());
	CHECK (a.Refusal (Airlock::OUTER, in, space) == "shut the inner door first");
	CHECK (a.Refusal (Airlock::INNER, out, space) == "shut the outer door first");
	CHECK (a.Refusal (Airlock::OUTER, in, pad).empty ());
	CHECK (a.Refusal (Airlock::INNER, out, module).empty ());
	a.Put (Airlock::INNER, true);                                  // switched off, not shut yet
	CHECK_FALSE (a.Refusal (Airlock::OUTER, none, space).empty ());
}

// the DG-V's file, its doors worked as the ship works them (DeltaGliderV::AirlockDoors)
TEST_CASE ("out into space and back: only the airlock's air is lost", "[airlock][shipped]")
{
	Description d; std::string e;
	REQUIRE (LoadDescriptionFile (DGV_SYSTEMS, d, e));
	ShipSystems s;
	REQUIRE (s.Load (d, e));
	REQUIRE (s.ApplyPreset ("running", 0));
	Environment env;
	env.atmPressure = 0;
	Airlock a;
	double t = 0;
	auto run = [&](bool in, bool out, double secs) {
		const bool on[2] = {in, out};
		s.SetControl ("inner_valve", in, t); s.SetControl ("outer_valve", out, t);
		for (double k = 0; k < secs; k += 0.1, t += 0.1) {
			a.Step (0.1, on, {s.Air ().Pressure ("cabin"), s.Air ().Pressure ("airlock"), 0});
			s.SetControl ("lock_vent", out, t); s.SetControl ("open_in", a.Open (Airlock::INNER), t); s.SetControl ("open_out", a.Open (Airlock::OUTER), t);
			s.Step (t, 0.1, env);
		}
	};
	const double p0 = s.Air ().Pressure ("cabin");
	run (true, false, 10);
	CHECK (a.Pos (Airlock::INNER) == 1);
	CHECK (s.Air ().Pressure ("airlock") == Approx (p0).epsilon (0.02));
	run (false, false, 5);
	run (false, true, 60);
	CHECK (a.Pos (Airlock::OUTER) == 1);
	CHECK (s.Air ().Pressure ("airlock") < 100);
	CHECK (s.Air ().Pressure ("cabin") == Approx (p0).epsilon (0.03));
	run (false, false, 5);
	run (true, false, 10);
	const double share = 8.7 / (8.7 + 3);                          // the cabin's air fills both
	CHECK (s.Air ().Pressure ("cabin") < p0 * (share + 0.1));
	run (true, false, 400);                                        // and the stores make it good
	CHECK (a.Pos (Airlock::INNER) == 1);
	CHECK (s.Air ().Pressure ("cabin") == Approx (p0).epsilon (0.03));
}

// the nose airlock and the cabin's vent, their controls set as the ship sets them (DeltaGliderV::NoseHatches, CabinVent)
struct Shipped {
	ShipSystems s; Environment env; double t = 0;
	Shipped () { Description d; std::string e; REQUIRE (LoadDescriptionFile (DGV_SYSTEMS, d, e)); REQUIRE (s.Load (d, e)); REQUIRE (s.ApplyPreset ("running", 0)); env.atmPressure = 0; }
	void Run (double secs) { for (double k = 0; k < secs; k += 0.1, t += 0.1) s.Step (t, 0.1, env); }
	double P (const char *v) const { return s.Air ().Pressure (v); }
	double Has (const char *id) { return s.Store ().Mass (s.Store ().Find (id)); }
};

TEST_CASE ("out through the nose: the chamber's air is lost and the cabin filled up again", "[airlock][shipped]")
{
	Shipped x; Airlock a;
	auto run = [&](bool in, bool out, double secs) {
		const bool on[2] = {in, out};
		x.s.SetControl ("nose_in", in, x.t); x.s.SetControl ("nose_vent", out, x.t);
		for (double k = 0; k < secs; k += 0.1) {
			a.Step (0.1, on, {x.P ("cabin"), x.P ("nose"), 0});
			x.s.SetControl ("nose_in_open", a.Open (Airlock::INNER), x.t); x.s.SetControl ("nose_out_open", a.Open (Airlock::OUTER), x.t);
			x.Run (0.1);
		}
	};
	const double p0 = x.P ("cabin"), n0 = x.Has ("n2");
	run (false, true, 60);
	CHECK (a.Pos (Airlock::OUTER) == 1);
	CHECK (x.P ("nose") < 100);
	CHECK (x.P ("cabin") == Approx (p0).epsilon (0.03));
	run (false, false, 5); run (true, false, 400);
	CHECK (a.Pos (Airlock::INNER) == 1);
	CHECK (x.P ("cabin") == Approx (p0).epsilon (0.03));
	CHECK (n0 - x.Has ("n2") == Approx (2.4).margin (0.4));          // [kg] the chamber's nitrogen
}

TEST_CASE ("the cabin vented for an EVA: suits on, nobody harmed; filled again from the stores", "[airlock][shipped]")
{
	Shipped x;
	x.s.SetFailuresEnabled (true);
	const double p0 = x.P ("cabin");
	x.s.SetControl ("suited", 1, x.t); x.s.SetControl ("cab_vent", 1, x.t);
	x.Run (400);
	CHECK (x.P ("cabin") < 1000);
	CHECK (x.Has ("n2") == Approx (32).margin (0.01));                // the regulators stay shut
	CHECK (x.s.Warn ().Crew () == CrewStatus::Nominal);
	for (auto &q : x.s.Warn ().Active ()) CHECK (q.code != "PRESS_LOW");
	x.s.SetControl ("cab_vent", 0, x.t);
	x.Run (900);
	CHECK (x.P ("cabin") == Approx (p0).epsilon (0.04));
	CHECK (x.s.Air ().PO2 ("cabin") > 19000);
	CHECK (x.Has ("n2") > 3 * 8.0 - 1);                               // enough for three more
	x.s.SetControl ("suited", 0, x.t); x.Run (90);
	CHECK (x.s.Warn ().Crew () == CrewStatus::Nominal);
}

TEST_CASE ("without suits an empty cabin harms the crew", "[airlock][shipped]")
{
	Shipped x;
	x.s.SetFailuresEnabled (true); x.s.SetControl ("cab_vent", 1, x.t);
	x.Run (400);
	CHECK (x.s.Warn ().Crew () == CrewStatus::Incapacitated);
}
