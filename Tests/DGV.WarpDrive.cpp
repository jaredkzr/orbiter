// The DeltaGlider V's warp drive: what the ship lets it do (DgvWarpDrive.h), and its flywheels on the ship's own systems.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "DgvWarpDrive.h"
#include "PayloadBay.h"
#include "ShipSystems.h"
#include <cmath>
#include <fstream>
#include <sstream>

using Catch::Approx;
using State = DgvWarpDrive::State;
using Trouble = DgvWarpDrive::Trouble;
using Order = DgvWarpDrive::Order;

namespace {

DgvWarpDrive::Ship Orbit ()
{
	DgvWarpDrive::Ship s;
	s.aboard = s.power = s.space = s.reactors = true;
	s.doors = s.radiator = 1;
	return s;
}

struct Rig {
	DgvWarpDrive d;
	DgvWarpDrive::Ship s = Orbit ();
	DgvWarpDrive::Orders o;
	void Run (double t, double dt = 0.1) { for (int i = 0, n = (int)std::lround (t / dt); i < n; i++) d.Step (dt, s, o); }
	void Open () { o.unfold = true; Run (DgvWarpDrive::TRAVEL + 1); }
	void Up () { Open (); s.energy = 1; o.field = true; Run (DgvWarpDrive::RISE + 1); }
};

osys::Description Ship ()
{
	osys::Description d;
	std::string err;
	REQUIRE (osys::LoadDescriptionFile (DGV_SYSTEMS, d, err));
	return d;
}

osys::Environment Space ()
{
	osys::Environment e;
	e.sunDir = {0, 1, 0}, e.sunFlux = 1361, e.planetDir = {0, -1, 0}, e.planetIR = 237;      // (the sun on the radiator)
	return e;
}

}

TEST_CASE ("warp drive: the ring unfolds, stops, turns back and closes", "[dgv][warp]")
{
	Rig r;
	CHECK (r.d.Now () == State::Stowed);
	CHECK_FALSE (r.d.Out ());
	r.o.unfold = true;
	r.Run (30);
	CHECK (r.d.Now () == State::Deploying);
	CHECK (r.d.Way () == Approx (30 / DgvWarpDrive::TRAVEL).margin (1e-6));
	r.o.hold = true;
	const double at = r.d.Way ();
	r.Run (20);
	CHECK (r.d.Now () == State::Stopped);
	CHECK (r.d.Way () == at);
	CHECK (r.d.Out ());
	r.o.hold = false, r.o.unfold = false;
	r.Run (10);
	CHECK (r.d.Now () == State::Folding);
	CHECK (r.d.Way () == Approx (at - 10 / DgvWarpDrive::TRAVEL).margin (1e-6));
	r.o.unfold = true;
	r.Run (DgvWarpDrive::TRAVEL);
	CHECK (r.d.Now () == State::Deployed);
	CHECK (r.d.Way () == 1);
	r.o.unfold = false;
	r.Run (DgvWarpDrive::TRAVEL + 1);
	CHECK (r.d.Now () == State::Stowed);
	CHECK (r.d.Way () == 0);

	SECTION ("one long step of fast time ends at the end") {
		r.o.unfold = true;
		r.d.Step (1000, r.s, r.o);
		CHECK (r.d.Way () == 1);
		r.o.unfold = false;
		r.d.Step (1000, r.s, r.o);
		CHECK (r.d.Way () == 0);
		CHECK_FALSE (r.d.Out ());
	}
}

TEST_CASE ("warp drive: it unfolds only in space, doors open, radiator out, undocked, engines off", "[dgv][warp]")
{
	auto refused = [] (void (*change)(DgvWarpDrive::Ship&)) {
		Rig r;
		change (r.s);
		const char *why = r.d.Refusal (Order::Unfold, r.s);
		r.o.unfold = true;
		r.Run (5);
		return why && r.d.Way () == 0 && !r.o.unfold;
	};
	CHECK_FALSE (refused ([](DgvWarpDrive::Ship &) {}));
	CHECK (refused ([](DgvWarpDrive::Ship &s) { s.space = false; }));
	CHECK (refused ([](DgvWarpDrive::Ship &s) { s.doors = 0.98; }));
	CHECK (refused ([](DgvWarpDrive::Ship &s) { s.radiator = 0.5; }));
	CHECK (refused ([](DgvWarpDrive::Ship &s) { s.docked = true; }));
	CHECK (refused ([](DgvWarpDrive::Ship &s) { s.thrust = true; }));
	CHECK (refused ([](DgvWarpDrive::Ship &s) { s.damaged = true; }));
	CHECK (refused ([](DgvWarpDrive::Ship &s) { s.power = false; }));
	CHECK (refused ([](DgvWarpDrive::Ship &s) { s.aboard = false; }));
}

TEST_CASE ("warp drive: charge, ready, field up and down", "[dgv][warp]")
{
	Rig r;
	r.o.charge = true;                                      // (folded: taken back)
	r.Run (1);
	CHECK_FALSE (r.o.charge);
	CHECK (std::string (r.d.Refusal (Order::Charge, r.s)) == "unfold the ring first");
	r.Open ();
	r.o.charge = true;
	r.Run (1);
	CHECK (r.d.Feeds ());
	CHECK (r.d.Now () == State::Deployed);                  // (nothing comes in)
	r.s.feed = 20000;
	r.Run (1);
	CHECK (r.d.Now () == State::Charging);
	r.o.field = true;
	r.Run (1);
	CHECK_FALSE (r.o.field);                                // not charged yet
	CHECK (r.d.Field () == 0);
	r.s.energy = 1;
	r.Run (1);
	CHECK (r.d.Now () == State::Ready);
	CHECK_FALSE (r.o.charge);                               // full: done
	CHECK (r.d.Refusal (Order::Charge, r.s));
	r.o.field = true;
	r.Run (0.5 * DgvWarpDrive::RISE);
	CHECK (r.d.Now () == State::FieldUp);
	CHECK (r.d.Field () == Approx (0.5).margin (0.01));
	r.Run (DgvWarpDrive::RISE);
	CHECK (r.d.Field () == 1);
	r.o.field = false;
	r.Run (2);
	CHECK (r.d.Now () == State::Collapsing);
	r.Run (DgvWarpDrive::FALL);
	CHECK (r.d.Now () == State::Ready);
	CHECK (r.d.Field () == 0);

	SECTION ("folding: the field first") {
		r.o.field = true;
		r.Run (DgvWarpDrive::RISE + 1);
		r.o.unfold = false;
		r.Run (DgvWarpDrive::FALL - 1);
		CHECK (r.d.Way () == 1);
		CHECK_FALSE (r.o.field);
		CHECK_FALSE (r.d.Feeds ());
		r.Run (5);
		CHECK (r.d.Field () == 0);
		CHECK (r.d.Way () < 1);
	}
	SECTION ("no charging with the radiator in") {
		r.s.energy = 0.5, r.o.charge = true;
		r.Run (0.1);
		CHECK (r.d.Feeds ());
		r.s.radiator = 0.9;
		r.Run (0.1);
		CHECK_FALSE (r.o.charge);
		CHECK_FALSE (r.d.Feeds ());
	}
}

TEST_CASE ("warp drive: trouble brings the field down; the ring can still be folded", "[dgv][warp]")
{
	Rig r;
	r.Up ();
	REQUIRE (r.d.Field () == 1);
	auto failed = [&](Trouble t) {
		r.o.charge = true;
		r.Run (0.1);
		CHECK (r.d.Now () == State::Fault);
		CHECK (r.d.Why () == t);
		CHECK_FALSE (r.o.field);
		CHECK_FALSE (r.o.charge);
		CHECK_FALSE (r.d.Feeds ());
		r.Run (DgvWarpDrive::DROP);
		CHECK (r.d.Field () == 0);
		CHECK (r.d.Way () == 1);
	};
	SECTION ("the ship is damaged") {
		r.s.damaged = true;
		failed (Trouble::Damage);
		CHECK (r.d.Refusal (Order::Field, r.s));
		CHECK_FALSE (r.d.Refusal (Order::Fold, r.s));
		r.o.unfold = false;
		r.Run (DgvWarpDrive::TRAVEL + 1);
		CHECK (r.d.Now () == State::Stowed);
		CHECK (r.d.Why () == Trouble::None);
		CHECK (r.d.Refusal (Order::Unfold, r.s));           // (it stays there)
	}
	SECTION ("air") { r.s.air = 50; failed (Trouble::Air); }
	SECTION ("no bay power, until it is back") {
		r.s.power = false;
		failed (Trouble::Power);
		r.o.unfold = false;
		r.Run (10);
		CHECK (r.d.Way () == 1);                            // (nothing turns the hinges)
		r.s.power = true;
		r.Run (10);
		CHECK (r.d.Way () < 1);
	}
	SECTION ("on its way out it stops") {
		Rig q;
		q.o.unfold = true;
		q.Run (20);
		q.s.damaged = true;
		const double at = q.d.Way ();
		q.Run (10);
		CHECK (q.d.Way () == Approx (at).margin (0.1 / DgvWarpDrive::TRAVEL + 1e-9));
		CHECK (q.d.Now () == State::Fault);
	}
	SECTION ("the drive is gone: nothing is locked") {
		r.s.aboard = false;
		r.Run (0.1);
		CHECK (r.d.Now () == State::Stowed);
		CHECK_FALSE (r.d.Out ());
		CHECK (r.d.Field () == 0);
		CHECK_FALSE (r.o.unfold);
	}
}

TEST_CASE ("warp drive: under way, and let go", "[dgv][warp]")
{
	Rig r;
	r.Open ();
	r.s.energy = 1;
	CHECK (std::string (r.d.Refusal (Order::Go, r.s)) == "bring the field up first");
	r.o.field = true;
	r.Run (DgvWarpDrive::RISE - 1);
	CHECK (r.d.Refusal (Order::Go, r.s));                   // (not half up)
	r.Run (2);
	CHECK_FALSE (r.d.Refusal (Order::Go, r.s));
	r.o.go = r.s.moving = true;
	r.s.energy = 0.5;
	r.Run (1);
	CHECK (r.d.Now () == State::Warp);
	CHECK (r.d.Field () == 1);
	CHECK (std::string (r.d.Refusal (Order::Fold, r.s)) == "drop out first");
	CHECK (std::string (r.d.Refusal (Order::Charge, r.s)) == "drop out first");
	SECTION ("there: the field comes down by itself") {
		r.s.moving = false;
		r.Run (0.1);
		CHECK_FALSE (r.o.go);
		CHECK_FALSE (r.o.field);
		CHECK (r.d.Now () == State::Collapsing);
	}
	SECTION ("let go by the pilot: it stays up, and can go on") {
		r.o.go = r.s.moving = false;
		r.Run (1);
		CHECK (r.o.field);
		CHECK (r.d.Now () == State::FieldUp);
		CHECK_FALSE (r.d.Refusal (Order::Go, r.s));
	}
	SECTION ("the field switched off, the ring ordered in, trouble, no charge: let go") {
		SECTION ("field") { r.o.field = false; }
		SECTION ("ring") { r.o.unfold = false; }
		SECTION ("trouble") { r.s.damaged = true; }
		SECTION ("power") { r.s.power = false; }
		SECTION ("charge") { r.s.energy = 0; }
		r.Run (0.1);
		CHECK_FALSE (r.o.go);
		CHECK_FALSE (r.o.field);
		CHECK (r.d.Now () != State::Warp);
	}
}

TEST_CASE ("warp drive: kept as it was", "[dgv][warp]")
{
	Rig r;
	r.d.Restore (0.4, 0.7, Trouble::Damage);
	CHECK (r.d.Way () == 0.4);
	CHECK (r.d.Field () == 0);                              // (none without the ring closed)
	CHECK (r.d.Why () == Trouble::Damage);
	r.d.Restore (1, 0.7, Trouble::None);
	CHECK (r.d.Field () == 0.7);
	r.o.unfold = r.o.field = true, r.s.energy = 1;
	r.Run (0.1);
	CHECK (r.d.Now () == State::FieldUp);
	r.d.Restore (0, 0, Trouble::Air);
	CHECK (r.d.Why () == Trouble::None);
}

TEST_CASE ("warp drive: its flywheels take what the reactors have left, and no more", "[dgv][warp]")
{
	osys::ShipSystems s;
	std::string err;
	REQUIRE (s.Load (Ship (), err));
	REQUIRE (s.ApplyPreset ("running", 0));
	s.SetControl ("bay_power", 1, 0), s.SetControl ("rad_switch", 1, 0), s.SetControl ("rad_deployed", 1, 0);
	double t = 0;
	auto run = [&](double time, double dt) { for (double end = t + time - 1e-9; t < end; t += dt) s.Step (t, dt, Space ()); };
	run (600, 1);
	const auto &el = s.Elec ();
	REQUIRE (el.AccumulatorCapacity ("warp") == 100e6);
	CHECK (el.AccumulatorEnergy ("warp") == 0);
	const double idle = el.SourceOutput ("rx1") + el.SourceOutput ("rx2"), soc = el.BatterySoc ("bat");
	s.SetControl ("wd_feed", 1, t);

	SECTION ("an hour and a half to 100 MJ; the books balance") {
		double drawn = 0, made = 0;
		const double was = el.AccumulatorEnergy ("warp"), from = t;
		for (; el.AccumulatorEnergy ("warp") < 100e6 && t - from < 3 * 3600; t += 1) {
			s.Step (t, 1, Space ());
			drawn += el.AccumulatorFeed ("warp"), made += el.SourceOutput ("rx1") + el.SourceOutput ("rx2") - idle;
			if (std::fmod (t - from, 60) == 0) {
				CHECK (el.AccumulatorFeed ("warp") <= 20000);
				CHECK (el.ShedLoads ().empty ());
			}
		}
		CHECK (el.AccumulatorEnergy ("warp") - was == Approx (0.95 * drawn).epsilon (1e-6));
		CHECK (made == Approx (drawn).epsilon (0.02));       // (from the reactors, nothing else)
		CHECK (el.BatterySoc ("bat") >= soc - 1e-6);
		CHECK (t - from > 1.3 * 3600);
		CHECK (t - from < 1.7 * 3600);
		INFO ("cores " << s.Therm ().Temp ("rx1_core") << " " << s.Therm ().Temp ("rx2_core") << " radiator " << s.Therm ().Temp ("radiator"));
		CHECK (s.Therm ().Temp ("rx1_core") < 620);          // (their coolant and the radiator carry it: no derating)
		CHECK (s.Therm ().Temp ("radiator") > 400);
		run (10, 1);
		CHECK (el.AccumulatorFeed ("warp") == Approx (0).margin (1e-3));
		CHECK (el.AccumulatorEnergy ("warp") <= 100e6);
	}
	SECTION ("fast time gives the same") {
		run (1800, 1);
		const double fine = el.AccumulatorEnergy ("warp");
		osys::ShipSystems q;
		REQUIRE (q.Load (Ship (), err));
		REQUIRE (q.ApplyPreset ("running", 0));
		for (const char *c : {"bay_power", "rad_switch", "rad_deployed"}) q.SetControl (c, 1, 0);
		for (int i = 0; i < 600; i++) q.Step (i, 1, Space ());
		q.SetControl ("wd_feed", 1, 600);
		for (int i = 0; i < 6; i++) q.Step (600 + 300 * i, 300, Space ());
		CHECK (q.Elec ().AccumulatorEnergy ("warp") == Approx (fine).epsilon (0.03));
	}
	SECTION ("no reactors, no charge: never from the battery") {
		s.SetControl ("rx1", 0, t), s.SetControl ("rx2", 0, t);
		run (5, 1);
		const double before = el.AccumulatorEnergy ("warp");
		run (300, 1);
		CHECK (el.AccumulatorEnergy ("warp") == before);
		CHECK (el.AccumulatorFeed ("warp") == 0);
	}
	SECTION ("one reactor alone charges slower, and the loads come first") {
		s.SetControl ("rx2", 0, t);
		run (60, 1);
		CHECK (el.AccumulatorFeed ("warp") > 1000);
		CHECK (el.AccumulatorFeed ("warp") < 13000);
		CHECK (el.ShedLoads ().empty ());
	}
	SECTION ("saved and read again") {
		run (600, 1);
		osys::ShipSystems q;
		REQUIRE (q.Load (Ship (), err));
		int read = 0;
		for (auto &l : s.SaveLines ()) if (q.ParseLine (l) && l.rfind ("SYS ACC warp ", 0) == 0) read++;
		CHECK (read == 1);
		CHECK (q.Elec ().AccumulatorEnergy ("warp") == Approx (el.AccumulatorEnergy ("warp")).epsilon (1e-9));
		CHECK_FALSE (q.ParseLine ("SYS ACC warp 2e8"));      // (more than it holds)
		CHECK_FALSE (q.ParseLine ("SYS ACC nothing 1"));
	}
}

TEST_CASE ("warp drive: it fills the bay, alone, within the ship's balance", "[dgv][warp]")
{
	std::vector<std::string> errors;
	const auto types = osys::LoadPayloadFolder (DGV_PAYLOADS, errors);
	CHECK (errors.empty ());
	osys::PayloadBay bay (types, 2.9, 5, 4);
	const osys::PayloadType *t = bay.Type ("warp_drive");
	REQUIRE (t);
	CHECK (t->warp);
	CHECK (t->length == 5);
	CHECK_FALSE (t->releasable);
	CHECK (t->mass == Approx (4900).margin (100));
	std::string err;
	REQUIRE (bay.Add ("warp_drive", 0));
	for (auto &o : types) CHECK (bay.Refusal (o.id) != osys::PayloadBay::Why::Fits);
	CHECK (bay.Place ("crate_small") < 0);
	osys::PayloadBay other (types, 2.9, 5, 4);
	REQUIRE (other.Add ("crate_small", 4));
	CHECK (other.Place ("warp_drive") < 0);
	// the hydrogen tank flies in the same place, with a mass like it: the drive's middle lies as near the ship's
	const double z = bay.MomentZ () / bay.Mass ();
	CHECK (z == Approx (0.47).margin (0.1));
	const osys::PayloadBox b = osys::BodyBox (*t);
	CHECK (b.half <= 0.98);
	CHECK (b.y1 <= 1.2);
}
