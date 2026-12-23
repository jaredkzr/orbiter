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
	run (true, false, 60);
	CHECK (a.Pos (Airlock::INNER) == 1);
	const double share = 8.7 / (8.7 + 3);                          // the cabin's air fills both
	CHECK (s.Air ().Pressure ("cabin") == Approx (p0 * share).epsilon (0.05));
}
