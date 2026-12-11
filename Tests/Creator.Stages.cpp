// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [stages] Creator mode's Stages workbench model (Src/Orbiter/Creator/StageModel.h),
// without a session: the pieces placed by the joints' docks, the stage groups,
// the staged burn on paper against hand sums (two boosters beside a core, a
// core stage, the ship), the preview definition, the sequence written from
// the stack, and the tree's description after writing and reading back.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "Creator/StageModel.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

using namespace creator::stages;
using Catch::Matchers::WithinRel;
using Catch::Matchers::WithinAbs;

namespace {
	// the ship (an upper stage), a first stage, two boosters of one class
	const char *SHIP = R"({ "format": 1, "class": "T", "size": 4,
	  "parts": [ { "id": "core", "mass": 1000, "inertia": [1, 1, 1] },
	             { "id": "fairing", "parent": "core", "mass": 300, "cg": [0, 0, 3], "inertia": [1, 1, 1] } ],
	  "tanks": [ { "id": "t", "capacity": 4000 } ],
	  "thrusters": [ { "id": "main", "pos": [0, 0, -2], "dir": [0, 0, 1], "thrust": 100000, "isp": 3000, "tank": "t" } ],
	  "groups": { "main": ["main"] },
	  "gear": { "sets": [ { "id": "base", "points": [ { "pos": [0, 1, -2], "stiffness": 1e6, "damping": 1e5 }, { "pos": [0.866, -0.5, -2], "stiffness": 1e6, "damping": 1e5 }, { "pos": [-0.866, -0.5, -2], "stiffness": 1e6, "damping": 1e5 } ] } ] },
	  "docks": [ { "id": "aft", "pos": [0, 0, -2], "dir": [0, 0, -1], "rot": [0, 1, 0], "joint": true } ],
	  "stack": { "members": [ { "id": "s1", "class": "T/S1" }, { "id": "bl", "class": "T/B" }, { "id": "br", "class": "T/B", "mirror": true } ],
	             "joints": [ { "id": "sep1", "a": "ship:aft", "b": "s1:top", "push": 1.5 },
	                         { "id": "sepbl", "a": "s1:left", "b": "bl:side", "push": 2, "spin": 8 },
	                         { "id": "sepbr", "a": "s1:right", "b": "br:side", "push": 2, "spin": 8 } ] },
	  "sequence": [
	    { "id": "liftoff", "label": "Ignite", "do": { "ignite": ["s1", "bl", "br"] } },
	    { "id": "boosters", "label": "Drop the boosters", "auto": "stack:bl.tank:fuel <= 0", "do": { "separate": ["sepbl", "sepbr"] } },
	    { "id": "stage1", "label": "Separate stage 1", "do": [ { "separate": "sep1" }, { "wait": 2 }, { "ignite": "ship" } ] },
	    { "id": "fairing", "label": "Drop the fairing", "auto": "alt > 110000", "do": { "jettison": "fairing" } } ] })";
	const char *S1 = R"({ "format": 1, "class": "T/S1", "size": 6,
	  "parts": [ { "id": "core", "mass": 5000, "inertia": [1, 1, 1] } ],
	  "tanks": [ { "id": "main", "capacity": 20000 } ],
	  "thrusters": [ { "id": "e", "pos": [0, 0, -5], "dir": [0, 0, 1], "thrust": 400000, "isp": 2800, "ispRef": 2500, "tank": "main" } ],
	  "groups": { "main": ["e"] },
	  "gear": { "sets": [ { "id": "base", "points": [ { "pos": [0, 1, -5], "stiffness": 1e6, "damping": 1e5 }, { "pos": [0.866, -0.5, -5], "stiffness": 1e6, "damping": 1e5 }, { "pos": [-0.866, -0.5, -5], "stiffness": 1e6, "damping": 1e5 } ] } ] },
	  "docks": [ { "id": "top", "pos": [0, 0, 5], "dir": [0, 0, 1], "rot": [0, 1, 0], "joint": true },
	             { "id": "left", "pos": [-2, 0, 0], "dir": [-1, 0, 0], "rot": [0, 0, 1], "joint": true },
	             { "id": "right", "pos": [2, 0, 0], "dir": [1, 0, 0], "rot": [0, 0, 1], "joint": true } ] })";
	const char *B = R"({ "format": 1, "class": "T/B", "size": 4,
	  "parts": [ { "id": "core", "mass": 1000, "inertia": [1, 1, 1] } ],
	  "tanks": [ { "id": "fuel", "capacity": 6000 } ],
	  "thrusters": [ { "id": "e", "pos": [0, 0, -4], "dir": [0, 0, 1], "thrust": 300000, "isp": 2500, "ispRef": 2300, "tank": "fuel" } ],
	  "groups": { "main": ["e"] },
	  "gear": { "sets": [ { "id": "base", "points": [ { "pos": [0, 1, -4.5], "stiffness": 1e6, "damping": 1e5 }, { "pos": [0.866, -0.5, -4.5], "stiffness": 1e6, "damping": 1e5 }, { "pos": [-0.866, -0.5, -4.5], "stiffness": 1e6, "damping": 1e5 } ] } ] },
	  "docks": [ { "id": "side", "pos": [1, 0, 0], "dir": [1, 0, 0], "rot": [0, 0, 1], "joint": true } ] })";

	vdef::VesselDef Parse (const char *text)
	{
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		bool ok = vdef::Parse (text, d, f);
		for (const auto &x : f) if (x.level == vdef::Finding::ERROR) UNSCOPED_INFO (vdef::ToString (x));
		REQUIRE (ok);
		return d;
	}
	struct Fixture {
		vdef::VesselDef ship = Parse (SHIP), s1 = Parse (S1), b = Parse (B);
		std::map<std::string, const vdef::VesselDef*> members{ { "s1", &s1 }, { "bl", &b }, { "br", &b } };
	};
	constexpr double G0 = 9.80665;
}

TEST_CASE ("Pieces are placed as Orbiter docks them, and grouped by stage", "[stages]")
{
	Fixture f;
	Model m = Build (f.ship, f.members);
	REQUIRE (m.problems.empty ());
	REQUIRE (m.pieces.size () == 4);
	const Piece &s1 = m.pieces[m.PieceOf ("s1")], &bl = m.pieces[m.PieceOf ("bl")], &br = m.pieces[m.PieceOf ("br")];
	CHECK (s1.placed);
	CHECK_THAT (s1.T.t[2], WithinAbs (-7.0, 1e-9));   // the ship's aft dock (z -2) on the stage's top (z 5)
	CHECK_THAT (s1.T.R[0], WithinAbs (1.0, 1e-9));
	CHECK (s1.axial);
	CHECK_THAT (bl.T.t[0], WithinAbs (-3.0, 1e-9));   // the left dock (x -2) on the booster's side (x 1)
	CHECK_THAT (bl.T.t[2], WithinAbs (-7.0, 1e-9));
	CHECK_THAT (br.T.t[0], WithinAbs (3.0, 1e-9));
	CHECK_THAT (br.T.R[0], WithinAbs (-1.0, 1e-9));   // turned half round to face the right dock
	CHECK_THAT (br.T.R[4], WithinAbs (-1.0, 1e-9));
	CHECK (!bl.axial);
	CHECK (bl.parent == m.PieceOf ("s1"));
	CHECK (bl.joint == "sepbl");
	// the cards: the ship, stage 1, the boosters together
	REQUIRE (m.groups.size () == 3);
	CHECK (m.groups[0].title == "The ship");
	CHECK (m.groups[1].title == "Stage 1");
	CHECK (m.groups[2].title == "Boosters");
	CHECK (m.groups[2].pieces.size () == 2);
}

TEST_CASE ("Staged delta-v against hand sums, boosters beside the core", "[stages]")
{
	Fixture f;
	Model m = Build (f.ship, f.members);
	const Burn &b = m.burn;
	// by hand: (1) stage 1 and both boosters burn until the boosters are dry,
	// 6000 kg at 120 kg/s each: 50 s
	double mdS1 = 400000.0 / 2800, mdB = 300000.0 / 2500;
	double m0 = 1000 + 300 + 4000 + 5000 + 20000 + 2 * (1000 + 6000);  // 44300 on the pad
	double tB = 6000 / mdB;
	double m1 = m0 - tB * (mdS1 + 2 * mdB);
	double F1 = 400000 + 2 * 300000, md1 = mdS1 + 2 * mdB;
	double dv1 = F1 / md1 * std::log (m0 / m1);
	double F1sl = mdS1 * 2500 + 2 * mdB * 2300;
	double dv1sl = F1sl / md1 * std::log (m0 / m1);
	// (2) the boosters go (their dry 2 x 1000 kg); stage 1 burns the rest of its tank
	double m2 = m1 - 2000, s1left = 20000 - tB * mdS1, m3 = m2 - s1left;
	double dv2 = 2800 * std::log (m2 / m3), dv2sl = 2500 * std::log (m2 / m3);
	// (3) stage 1 goes at burnout (the Stage key); the ship burns its 4000 kg,
	// the fairing still on (its step waits for an altitude: not known on paper)
	double m4 = m3 - 5000, m5 = m4 - 4000;
	double dv3 = 3000 * std::log (m4 / m5);

	CHECK_THAT (b.padMass, WithinRel (m0, 1e-9));
	REQUIRE (b.phases.size () == 3);
	CHECK_THAT (b.phases[0].t1, WithinRel (tB, 1e-6));
	CHECK_THAT (b.phases[0].dvVac, WithinRel (dv1, 1e-6));
	CHECK_THAT (b.phases[1].dvVac, WithinRel (dv2, 1e-6));
	CHECK_THAT (b.phases[2].dvVac, WithinRel (dv3, 1e-6));
	CHECK_THAT (b.dvVac, WithinRel (dv1 + dv2 + dv3, 1e-6));
	CHECK_THAT (b.dvSl, WithinRel (dv1sl + dv2sl + dv3, 1e-6)); // (the ship is not a lift-off stage: vacuum)
	CHECK_THAT (b.twrLiftoff, WithinRel (F1sl / (m0 * G0), 1e-9));
	// the cards: the boosters are credited with the phase they burn in (beside stage 1)
	const Group &gs = m.groups[0], &g1 = m.groups[1], &gb = m.groups[2];
	CHECK_THAT (gb.dvVac, WithinRel (dv1, 1e-6));
	CHECK_THAT (gb.dvSl, WithinRel (dv1sl, 1e-6));
	REQUIRE (gb.with.size () == 1);
	CHECK (gb.with[0] == 1);
	CHECK_THAT (g1.dvVac, WithinRel (dv2, 1e-6));
	CHECK_THAT (g1.dvSl, WithinRel (dv2sl, 1e-6));
	CHECK_THAT (gs.dvVac, WithinRel (dv3, 1e-6));
	CHECK (g1.seaLevel);
	CHECK (gb.seaLevel);
	CHECK (!gs.seaLevel);
	CHECK_THAT (g1.burnTime, WithinRel (tB + s1left / mdS1, 1e-6));
	CHECK_THAT (gs.twr, WithinRel (100000 / (m4 * G0), 1e-9));
	CHECK (gb.leaves == 1);
	CHECK (g1.leaves == 2);
	// when the steps run; the fairing's (an altitude) only once nothing burns
	REQUIRE (b.stepT.size () == 4);
	CHECK_THAT (b.stepT[1], WithinRel (tB, 1e-6));
	CHECK_THAT (b.stepT[3], WithinRel (b.phases[2].t1, 1e-9));
}

TEST_CASE ("Boosters dropped at a fill fraction: the step runs when it holds", "[stages]")
{
	Fixture f;
	auto &seq = f.ship.extra["sequence"];
	seq[1]["auto"] = "stack:br.tank:fuel <= 0.25";
	Model m = Build (f.ship, f.members);
	double mdB = 300000.0 / 2500;
	CHECK_THAT (m.burn.stepT[1], WithinRel (0.75 * 6000 / mdB, 1e-6));
	// the boosters leave with a quarter of their fuel: it is not counted
	double mdS1 = 400000.0 / 2800, t = 0.75 * 6000 / mdB;
	double m0 = 44300, m1 = m0 - t * (mdS1 + 2 * mdB);
	CHECK_THAT (m.burn.phases[1].m0, WithinRel (m1 - 2 * (1000 + 1500), 1e-6));
}

TEST_CASE ("A sequence written from the stack burns as the hand-written one", "[stages]")
{
	Fixture f;
	Model m = Build (f.ship, f.members);
	vdef::json seq = WriteSequence (m);
	REQUIRE (seq.size () == 3);
	CHECK (seq[0]["do"][0]["ignite"] == vdef::json::array ({ "s1", "bl", "br" }));
	CHECK (seq[1]["auto"] == "stack:bl.tank:fuel <= 0");
	CHECK (seq[1]["do"][0]["separate"] == vdef::json::array ({ "sepbl", "sepbr" }));
	CHECK (seq[2]["label"] == "Separate stage 1");
	CHECK (seq[2]["do"][1]["separate"] == "sep1");
	CHECK (seq[2]["do"][3]["ignite"] == "ship");
	vdef::VesselDef w = f.ship;
	w.extra["sequence"] = seq;
	w.parts.pop_back (); // (no fairing: compare with the same mass)
	vdef::VesselDef h = f.ship;
	h.parts.pop_back ();
	h.extra["sequence"].erase (3);
	Model mw = Build (w, f.members), mh = Build (h, f.members);
	CHECK_THAT (mw.burn.dvVac, WithinRel (mh.burn.dvVac, 1e-9));
	std::vector<vdef::Finding> fd;
	vdef::Validate (w, fd);
	for (const auto &x : fd) CHECK (x.level != vdef::Finding::ERROR);
}

TEST_CASE ("The preview merges the pieces into the ship's frame", "[stages]")
{
	Fixture f;
	Model m = Build (f.ship, f.members);
	vdef::VesselDef p = Preview (m, [](const std::string &mb, const std::string &mesh) { return mb + "/" + mesh; }, true);
	CHECK (p.extra.count ("stack") == 0);
	CHECK (p.extra.count ("sequence") == 0);
	CHECK (p.parts.size () == 2 + 3);
	CHECK (p.FindPart ("br_core") != nullptr);
	CHECK (p.FindPart ("br_core")->parent == "core");
	CHECK_THAT (p.FindPart ("br_core")->pos[0], WithinAbs (3.0, 1e-9));
	CHECK_THAT (std::fabs (p.FindPart ("br_core")->rot[2]), WithinAbs (180.0, 1e-6));
	CHECK (p.tanks.size () == 4);
	// the engines lit at lift-off: stage 1 and the boosters (the ship waits for its step)
	CHECK (p.groups.main == std::vector<std::string> ({ "s1_e", "bl_e", "br_e" }));
	const vdef::Thruster *e = p.FindThruster ("br_e");
	REQUIRE (e);
	CHECK_THAT (e->pos[2], WithinAbs (-11.0, 1e-9));
	CHECK (e->tank == "br_fuel");
	// it stands on stage 1's points (the lowest: z -12; the boosters' -11.5), held there by the stand
	REQUIRE (p.gear.sets.size () == 1);
	CHECK_THAT (p.gear.sets[0].points[0].pos[2], WithinAbs (-12.0, 1e-9));
	REQUIRE (!p.attachments.empty ());
	CHECK (p.attachments.back ().id == "stand");
	CHECK (p.attachments.back ().toParent);
	CHECK_THAT (p.attachments.back ().dir[2], WithinAbs (-1.0, 1e-9));
	std::vector<vdef::Finding> fd;
	vdef::Validate (p, fd);
	for (const auto &x : fd) { INFO (vdef::ToString (x)); CHECK (x.level != vdef::Finding::ERROR); }
	CHECK_THAT (vdef::ComputeMassProps (p).mass, WithinRel (1300 + 5000 + 2000, 1e-9));
}

TEST_CASE ("The tree is the same after writing and reading back", "[stages]")
{
	Fixture f;
	Model m = Build (f.ship, f.members);
	std::string before = Describe (m);
	vdef::VesselDef again;
	std::vector<vdef::Finding> fd;
	REQUIRE (vdef::Parse (vdef::Write (f.ship), again, fd));
	vdef::VesselDef s1, b;
	REQUIRE (vdef::Parse (vdef::Write (f.s1), s1, fd));
	REQUIRE (vdef::Parse (vdef::Write (f.b), b, fd));
	Model m2 = Build (again, { { "s1", &s1 }, { "bl", &b }, { "br", &b } });
	CHECK (Describe (m2) == before);
	CHECK (before.find ("group Boosters: bl(T/B) br(T/B)") != std::string::npos);
	// a step's JSON as the editor writes it reads back the same
	vdef::stack::Stack st;
	std::vector<vdef::stack::Step> steps;
	REQUIRE (vdef::stack::Read (again, st, steps));
	vdef::json seq = vdef::json::array ();
	for (const auto &s : steps) seq.push_back (StepJson (s));
	again.extra["sequence"] = seq;
	Model m3 = Build (again, { { "s1", &s1 }, { "bl", &b }, { "br", &b } });
	CHECK (Describe (m3) == before);
}

TEST_CASE ("Checks: a stage that cannot lift, a stage never separated", "[stages]")
{
	Fixture f;
	f.ship.extra["sequence"].erase (2); // (stage 1 never separates; the ship never lights)
	f.s1.thrusters[0].thrust = 40000;
	f.b.thrusters[0].thrust = 30000;
	Model m = Build (f.ship, f.members);
	auto c = Checks (m);
	bool lift = false, never = false;
	for (const auto &x : c) {
		if (x.text.find ("cannot leave the pad") != std::string::npos) lift = true;
		if (x.text.find ("Stage 1 is never separated") != std::string::npos) never = true;
	}
	CHECK (lift);
	CHECK (never);
}

// [impl13] The jettison picker and the steps' names (the acceptance playtest: parts listed by
// their ids - tank, tank2, decoupler, solid4 - four boosters ticked one by one, every step
// "New step"): the playtest's rocket (Tests/Kit/KitBoosters, one ship: a pod on three tanks and
// an engine, four boosters on side decouplers round the middle tank)
TEST_CASE ("Parts by kind and position, a decoupler's drop in one pick, steps named by what they do", "[stages]")
{
	vdef::VesselDef d;
	std::vector<vdef::Finding> fd;
	REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/KitBoosters/vessel.def", d, fd));
	CHECK (PartName (d, "engine") == "Engine");
	CHECK (PartName (d, "tank") == "Tank 1 of 3");    // (top to bottom)
	CHECK (PartName (d, "tank3") == "Tank 3 of 3");
	std::set<std::string> boosters;
	for (const char *b : { "solid", "solid2", "solid3", "solid4" }) {
		std::string n = PartName (d, b);
		CHECK (n.rfind ("Booster ", 0) == 0);
		CHECK (n.find (" of 4") != std::string::npos);
		boosters.insert (n);
	}
	CHECK (boosters.size () == 4);                    // (each its own number)
	CHECK (PartName (d, "decoupler2").rfind ("Side decoupler ", 0) == 0);
	// the side decouplers' pick: all four and their boosters
	auto picks = DropPicks (d);
	REQUIRE (picks.size () == 1);
	CHECK (picks[0].first == "The 4 side decouplers and their boosters (8 parts)");
	std::set<std::string> got (picks[0].second.begin (), picks[0].second.end ());
	CHECK (got == std::set<std::string>{ "decoupler", "decoupler2", "decoupler3", "decoupler4", "solid", "solid2", "solid3", "solid4" });
	// what leaves with the middle tank: the tank below it, the engine, the decouplers and boosters
	auto below = PartsBelow (d, "tank2");
	CHECK (below.size () == 11);
	// the steps' names
	Model m = Build (d, {});
	REQUIRE (m.steps.size () == 2);
	CHECK (StepName (m, m.steps[0]) == "Drop the boosters");
	CHECK (StepName (m, m.steps[1]) == "Drop the tanks and engine");
	vdef::stack::Step none;
	none.effects.push_back ({});
	none.effects[0].op = "jettison";
	CHECK (StepName (m, none) == "New step");         // (nothing ticked yet)
}

// [impl13] One store per tank: the paper burn of the playtest's rocket (Tests/Kit/KitBoosters:
// four solids and a core engine fed from three tanks in turn) against a hand calculation. The
// boosters burn with the core until they are spent; the Stage key then drops them (their engines
// spent: as a pilot does) and the core burns on alone until its three tanks are dry; then the core
// is dropped. The delta-v of each stretch between the steps, and the propellant left at the end:
// the pod's own RCS store only (the dropped tanks took theirs)
TEST_CASE ("Delta-v per stage of a ship of one vessel, one store per tank", "[stages][impl13]")
{
	vdef::VesselDef d;
	std::vector<vdef::Finding> fd;
	REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/KitBoosters/vessel.def", d, fd));
	vdef::VesselDef r = vdef::Resolved (d);
	const vdef::Thruster *sol = r.FindThruster ("solid2_main"), *core = r.FindThruster ("engine_main");
	REQUIRE (sol);
	REQUIRE (core);
	double ms = sol->thrust / sol->isp, mc = core->thrust / core->isp;
	double fuel = 0, solidCap = r.FindTank ("solid2_solid")->capacity, coreCap = 0;
	for (const auto &t : r.tanks) fuel += t.capacity * t.initial;
	for (const char *t : { "main", "tank2", "tank3" }) coreCap += r.FindTank (t)->capacity;
	double M0 = vdef::ComputeMassProps (r).mass + fuel;
	// stretch 1: four solids and the core, until the solids are spent
	double t1 = solidCap / ms;
	double M1 = M0 - (4 * ms + mc) * t1;
	double dv1 = (4 * sol->thrust + core->thrust) / (4 * ms + mc) * std::log (M0 / M1);
	// the boosters and their decouplers dropped (dry)
	double drop = 0;
	for (const char *p : { "solid", "solid2", "solid3", "solid4", "decoupler", "decoupler2", "decoupler3", "decoupler4" }) drop += vdef::DataOf (r, *r.FindPart (p)).mass;
	double M2 = M1 - drop;
	// stretch 2: the core alone, its three tanks in turn, dry
	double left = coreCap - mc * t1;
	REQUIRE (left > 0);
	double dv2 = core->isp * std::log (M2 / (M2 - left));
	Model m = Build (d, {});
	REQUIRE (m.burn.dvBySegment.size () == 3);
	CHECK_THAT (m.burn.dvBySegment[0], WithinRel (dv1, 1e-6));
	CHECK_THAT (m.burn.dvBySegment[1], WithinRel (dv2, 1e-6));
	CHECK_THAT (m.burn.dvBySegment[2], WithinAbs (0.0, 1e-9));
	CHECK_THAT (m.burn.dvVac, WithinRel (dv1 + dv2, 1e-6));
	CHECK (m.burn.stepT[0] > 0);
	CHECK_THAT (m.burn.stepT[0], WithinRel (t1, 1e-6));
}

// [r19] design 19 (task 6.1): a shape holding a solid motor is a booster to the stages, as the kit's solid
TEST_CASE ("[r19] the stages see it as a solid", "[stages][r19]")
{
	// a core and a shaped booster (a revolution with a "solid" region; its store and motor as the kit model
	// makes them), fixed straight to the core, then on a side decoupler
	const char *SHIP = R"({ "format": 1, "class": "T", "size": 4,
	  "parts": [ { "id": "core", "mass": 1000, "inertia": [1, 1, 1] },
	             { "id": "srb", "parent": "core", "mass": 800, "inertia": [1, 1, 1],
	               "kit": { "shape": "revolution", "params": { "profile": "cone", "diameter": 1.3, "top": 1.3, "length": 10, "solid": { "from": 0.5, "to": 9.5, "burn": 60 } } } } ],
	  "tanks": [ { "id": "t", "capacity": 4000 }, { "id": "srb_solid", "capacity": 18000, "from": ["srb"] } ],
	  "thrusters": [ { "id": "main", "pos": [0, 0, -2], "dir": [0, 0, 1], "thrust": 100000, "isp": 3000, "tank": "t" },
	                 { "id": "srb_main", "part": "srb", "pos": [0, 0, 0], "dir": [0, 0, 1], "thrust": 700000, "isp": 2600, "tank": "srb_solid", "plume": { "type": "solid" }, "from": "srb" } ],
	  "groups": { "main": ["main", "srb_main"] } })";
	vdef::VesselDef d;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::Parse (SHIP, d, f));
	CHECK (PartKind (d, "srb") == "Booster");
	CHECK (TankName (d, "srb_solid").find ("(solid)") != std::string::npos);
	// a booster fixed straight to the core never leaves: said, as for the kit's solid
	bool stuck = false;
	for (const Split &s : DecouplerProblems (d)) if (s.part == "srb" && s.text.find ("not to a side decoupler") != std::string::npos) stuck = true;
	CHECK (stuck);
	// without the solid region it is a plain shape, not a booster
	vdef::VesselDef plain = d;
	for (vdef::Part &p : plain.parts) if (p.id == "srb") p.extra["kit"]["params"].erase ("solid");
	CHECK (PartKind (plain, "srb") != "Booster");
}

// [r19] design 19 (task 6.2): an engine burning a docked member's tank ("et/lh2") on paper: the member's tank
// while it is docked, then its own ("feed")
TEST_CASE ("[r19] a crossfed engine burns the member's tank on paper", "[stages][r19]")
{
	const char *SHIP = R"({ "format": 1, "class": "X", "size": 4,
	  "parts": [ { "id": "core", "mass": 2000, "inertia": [1, 1, 1] } ],
	  "tanks": [ { "id": "own", "capacity": 600 } ],
	  "thrusters": [ { "id": "main", "pos": [0, 0, -2], "dir": [0, 0, 1], "thrust": 180000, "isp": 4400, "tank": "et/lh2", "feed": ["et/lh2", "own"] } ],
	  "groups": { "main": ["main"] },
	  "docks": [ { "id": "aft", "pos": [0, 0, -3], "dir": [0, 0, -1], "rot": [0, 1, 0], "joint": true } ],
	  "stack": { "members": [ { "id": "et", "class": "X/ET" } ], "joints": [ { "id": "sep", "a": "ship:aft", "b": "et:top" } ] },
	  "sequence": [ { "id": "go", "label": "Ignite", "do": { "ignite": "ship" } },
	                { "id": "sep", "label": "Drop the tank", "auto": "stack:et.tank:lh2 <= 0", "do": { "separate": "sep" } } ] })";
	const char *ET = R"({ "format": 1, "class": "X/ET", "size": 6,
	  "parts": [ { "id": "core", "mass": 3000, "inertia": [1, 1, 1] } ],
	  "tanks": [ { "id": "lh2", "capacity": 20000 } ],
	  "docks": [ { "id": "top", "pos": [0, 0, 10], "dir": [0, 0, 1], "rot": [0, 1, 0], "joint": true } ] })";
	vdef::VesselDef ship, et;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::Parse (SHIP, ship, f));
	REQUIRE (vdef::Parse (ET, et, f));
	Model m = Build (ship, { { "et", &et } });
	const double mdot = 180000.0 / 4400.0;
	// the tank's member empties first (the step that drops it runs then), then the ship burns its own
	REQUIRE (m.burn.stepT.size () == 2);
	CHECK_THAT (m.burn.stepT[1], WithinRel (20000.0 / mdot, 1e-4));
	const double M0 = 2000 + 600 + 3000 + 20000, M1 = M0 - 20000, M2 = M1 - 3000;
	CHECK_THAT (m.burn.dvVac, WithinRel (4400.0 * std::log (M0 / M1) + 4400.0 * std::log (M2 / (M2 - 600)), 1e-6));
}

// [r19] (task 6.4) a stack launch stands upright on the pad: the Shuttle-like stack (Tests/Kit/CalibShuttleStack: a winged
// orbiter with wheels on a tank and two boosters, its sequence releasing the stand) stands on its boosters' skirts, at the
// stack's tail (-z), not on whatever is lowest under the orbiter's belly; the stand's attachment points down the axis
TEST_CASE ("[r19] a stack launch stands on its tail in the preview", "[stages][r19]")
{
	auto load = [](const std::string &cls) {
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/" + cls + "/vessel.def", d, f));
		return d;
	};
	const vdef::VesselDef ship = load ("CalibShuttleStack"), et = load ("CalibShuttleStack/ET"), srb = load ("CalibShuttleStack/SRB");
	REQUIRE (vdef::StackLaunch (ship));
	Model m = Build (ship, { { "et", &et }, { "srb_l", &srb }, { "srb_r", &srb } });
	vdef::TouchdownSet low;
	int piece = -1;
	REQUIRE (LowestGear (m, low, piece));
	REQUIRE (piece > 0);
	INFO ("the lowest set: " << m.pieces[piece].id);
	CHECK (m.pieces[piece].id.rfind ("srb_", 0) == 0);
	// its points the stack's lowest along -z: at or below every piece's own points
	double zlo = 1e30;
	for (const auto &q : low.points) zlo = std::min (zlo, m.pieces[piece].T.Apply (q.pos)[2]);
	for (const Piece &P : m.pieces) {
		if (!P.def || !P.placed) continue;
		const vdef::VesselDef r = vdef::Resolved (*P.def); // (the wheels' points in the design frame)
		for (const auto &s : r.gear.sets) for (const auto &q : s.points) CHECK (P.T.Apply (q.pos)[2] >= zlo - 1e-6);
	}
	vdef::VesselDef p = Preview (m, [](const std::string &mb, const std::string &mesh) { return mb + "/" + mesh; }, true);
	const vdef::Attachment *a = nullptr;
	for (const auto &x : p.attachments) if (x.id == "stand") a = &x;
	REQUIRE (a);
	CHECK_THAT (a->dir[2], WithinAbs (-1.0, 1e-6));
	// its "down" is the stack's tail, not its root's gear plane: the orbiter's wheels let down far below the stack (along
	// its -y) leave it standing on the boosters' skirts
	{
		vdef::VesselDef low2 = ship;
		for (auto &s : low2.gear.sets) if (s.id == "gear") for (auto &q : s.points) q.pos[1] -= 30.0;
		Model m2 = Build (low2, { { "et", &et }, { "srb_l", &srb }, { "srb_r", &srb } });
		vdef::TouchdownSet l2;
		int p2 = -1;
		REQUIRE (LowestGear (m2, l2, p2));
		REQUIRE (p2 >= 0);
		CHECK (m2.pieces[p2].id.rfind ("srb_", 0) == 0);
		// a Legacy ship as before: its own first set's plane is down - a Legacy ship's kit lists its wheels first (the wheels
		// let down lowest: it stands on them)
		low2.extra["creator"].erase ("tech");
		std::stable_partition (low2.gear.sets.begin (), low2.gear.sets.end (), [](const vdef::TouchdownSet &t) { return t.id == "gear"; });
		Model m3 = Build (low2, { { "et", &et }, { "srb_l", &srb }, { "srb_r", &srb } });
		int p3 = -1;
		REQUIRE (LowestGear (m3, l2, p3));
		CHECK (p3 == 0);
	}
	// a ship of members without a lift-off (no sequence) is no stack launch: as before, its own first set's plane is down
	// (a Real ship that is no stack launch lists its wheels first; let down lowest, it stands on them)
	vdef::VesselDef parked = ship;
	parked.extra.erase ("sequence");
	CHECK_FALSE (vdef::StackLaunch (parked));
	std::stable_partition (parked.gear.sets.begin (), parked.gear.sets.end (), [](const vdef::TouchdownSet &t) { return t.id == "gear"; });
	for (auto &s : parked.gear.sets) if (s.id == "gear") for (auto &q : s.points) q.pos[1] -= 30.0;
	Model m4 = Build (parked, { { "et", &et }, { "srb_l", &srb }, { "srb_r", &srb } });
	vdef::TouchdownSet l4;
	int p4 = -1;
	REQUIRE (LowestGear (m4, l4, p4));
	CHECK (p4 == 0);
}

// [r19] (task 6.5) the hangar draws a stack's parts. It holds the stack's preview (one definition: every piece's parts
// in the ship's frame) as the ship, so Orbiter must be able to make it: CalibShuttleStack's main engines burn the
// tank member's propellant ("et/main", a crossfeed), and the preview, with no members, named a tank it does not have -
// the definition was refused and the hangar drew no part at all (its node markers only). Every part with a mesh, the
// root's and each member's, is in the preview with its mesh, and the preview has no error; the ship alone (the
// preview's fallback) is made too
namespace {
	/// the parts of the stack's pieces that have a mesh (or mirror one) and are not drawn by the preview, as
	/// "<piece>: <part>"; n: how many there are
	std::vector<std::string> Undrawn (const Model &m, const vdef::VesselDef &p, size_t &n)
	{
		std::vector<std::string> out;
		n = 0;
		for (size_t i = 0; i < m.pieces.size (); i++) {
			const Piece &P = m.pieces[i];
			if (!P.def) { out.push_back (P.id + ": no definition"); continue; }
			if (!P.placed) { out.push_back (P.id + ": not placed"); continue; }
			for (const vdef::Part &q : vdef::Resolved (*P.def).parts) {
				if (q.mesh.empty () && q.mirrorOf.empty ()) continue;
				n++;
				const vdef::Part *x = p.FindPart (i == 0 ? q.id : P.id + "_" + q.id);
				if (!x || (x->mesh.empty () && x->mirrorOf.empty ())) out.push_back (P.id + ": " + q.id);
			}
		}
		return out;
	}
	std::vector<std::string> Errors (const vdef::VesselDef &d)
	{
		std::vector<vdef::Finding> f;
		vdef::Validate (d, f);
		std::vector<std::string> out;
		for (const auto &x : f) if (x.level == vdef::Finding::ERROR) out.push_back (vdef::ToString (x));
		return out;
	}
}

TEST_CASE ("[r19] the hangar draws every part of CalibShuttleStack", "[stages][r19]")
{
	auto load = [](const std::string &cls) {
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/" + cls + "/vessel.def", d, f));
		return d;
	};
	const vdef::VesselDef ship = load ("CalibShuttleStack"), et = load ("CalibShuttleStack/ET"), srb = load ("CalibShuttleStack/SRB");
	Model m = Build (ship, { { "et", &et }, { "srb_l", &srb }, { "srb_r", &srb } });
	for (const auto &x : m.problems) FAIL_CHECK (x);
	REQUIRE (m.pieces.size () == 4);
	const auto named = [](const std::string &mb, const std::string &mesh) { return mb + "/" + mesh; };
	for (bool pad : { false, true }) {
		INFO ((pad ? "on the pad" : "on the ground"));
		const vdef::VesselDef p = Preview (m, named, pad);
		for (const std::string &e : Errors (p)) FAIL_CHECK ("the preview: " + e); // (Orbiter refuses a definition with errors)
		size_t n = 0;
		for (const std::string &u : Undrawn (m, p, n)) FAIL_CHECK ("not drawn: " + u);
		size_t drawn = 0;
		for (const vdef::Part &q : p.parts) if (!q.mesh.empty () || !q.mirrorOf.empty ()) drawn++;
		CHECK (n == 21 + 1 + 2); // (the orbiter's 21 meshes, the tank's, a booster's each)
		CHECK (drawn == n);
		// the main engines burn the tank's propellant in the preview too (the tank member's, as placed)
		for (const vdef::Thruster &t : p.thrusters) {
			if (t.part.rfind ("ssme", 0) != 0) continue;
			INFO (t.id);
			CHECK (t.tank == "et_main");
			CHECK (t.extra.value ("feed", vdef::json ()) == vdef::json::array ({ "et_main" }));
		}
		REQUIRE (p.FindTank ("et_main"));
	}
	// the ship alone (the preview's fallback): made, its own parts drawn; the main engines' crossfeed let go (no member is made)
	const vdef::VesselDef a = ShipAlone (ship);
	for (const std::string &e : Errors (a)) FAIL_CHECK ("the ship alone: " + e);
	CHECK (a.parts.size () == ship.parts.size ());
	for (const vdef::Thruster &t : a.thrusters) {
		std::string mem, tid;
		INFO (t.id);
		CHECK_FALSE (vdef::SplitMemberTank (t.tank, mem, tid));
	}
}


// [r19] (task 6.6) a stack launch stands upright in the hangar wherever it is shown. On the pad the launch stand holds
// it; on the Ground apron the preview stood on its lowest set alone - one booster's skirt, 6 m to the side of the
// stack's CG - and fell over onto the orbiter (79 deg, the orbiter under the apron with its node markers). The preview
// without a stand stands on the stack's footprint: every piece's base, at the stack's tail (the lowest plane), its CG
// well inside, its springs stiff enough for the whole stack's weight
namespace {
	// the distance of q inside the convex hull of pts (x, y); negative: outside
	double InsideHull (std::vector<std::pair<double, double>> pts, double qx, double qy)
	{
		std::sort (pts.begin (), pts.end ());
		pts.erase (std::unique (pts.begin (), pts.end (), [](const auto &a, const auto &b) {
			return std::fabs (a.first - b.first) < 1e-9 && std::fabs (a.second - b.second) < 1e-9; }), pts.end ());
		if (pts.size () < 3) return -1e30;
		auto cross = [](const std::pair<double, double> &o, const std::pair<double, double> &a, const std::pair<double, double> &b) {
			return (a.first - o.first) * (b.second - o.second) - (a.second - o.second) * (b.first - o.first); };
		std::vector<std::pair<double, double>> h (2 * pts.size ());
		size_t k = 0;
		for (size_t i = 0; i < pts.size (); i++) { while (k >= 2 && cross (h[k - 2], h[k - 1], pts[i]) <= 0) k--; h[k++] = pts[i]; }
		for (size_t i = pts.size () - 1, t = k + 1; i > 0; i--) { while (k >= t && cross (h[k - 2], h[k - 1], pts[i - 1]) <= 0) k--; h[k++] = pts[i - 1]; }
		h.resize (k - 1); // (counter-clockwise)
		double d = 1e30;
		for (size_t i = 0; i < h.size (); i++) {
			const auto &a = h[i], &b = h[(i + 1) % h.size ()];
			double ex = b.first - a.first, ey = b.second - a.second, L = std::sqrt (ex * ex + ey * ey);
			d = std::min (d, (ex * (qy - a.second) - ey * (qx - a.first)) / L);
		}
		return d;
	}
}

TEST_CASE ("[r19] a stack launch's preview stands by itself on the ground", "[stages][r19]")
{
	auto load = [](const std::string &cls) {
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/" + cls + "/vessel.def", d, f));
		return d;
	};
	const vdef::VesselDef ship = load ("CalibShuttleStack"), et = load ("CalibShuttleStack/ET"), srb = load ("CalibShuttleStack/SRB");
	const auto named = [](const std::string &mb, const std::string &mesh) { return mb + "/" + mesh; };
	Model m = Build (ship, { { "et", &et }, { "srb_l", &srb }, { "srb_r", &srb } });
	REQUIRE (m.pieces.size () == 4);
	double full = 0; // (the whole stack on the pad, full)
	for (const Piece &P : m.pieces) full += P.dry + P.fuel;
	REQUIRE (full > 1.9e6);
	for (bool pad : { false, true }) {
		INFO ((pad ? "on the pad" : "on the ground"));
		const vdef::VesselDef p = Preview (m, named, pad);
		REQUIRE_FALSE (p.gear.sets.empty ());
		const vdef::TouchdownSet &s = p.gear.sets[0];
		REQUIRE (s.points.size () >= 3);
		// at the stack's tail: every point on its lowest plane (z), across the long axis
		double zlo = 1e30;
		for (const Piece &P : m.pieces) {
			if (!P.def || !P.placed) continue;
			const vdef::VesselDef r = vdef::Resolved (*P.def);
			if (!r.gear.sets.empty ()) for (const auto &q : r.gear.sets[0].points) zlo = std::min (zlo, P.T.Apply (q.pos)[2]);
		}
		for (const auto &q : s.points) CHECK_THAT (q.pos[2], WithinAbs (zlo, 1e-6));
		// its CG (Orbiter's: the empty ship's, the propellant at it) well inside the footprint: it does not tip
		const Vec3 cg = vdef::ComputeMassProps (p).cg;
		std::vector<std::pair<double, double>> xy;
		for (const auto &q : s.points) xy.push_back ({ q.pos[0], q.pos[1] });
		const double in = InsideHull (xy, cg[0], cg[1]);
		INFO ("the CG (" << cg[0] << ", " << cg[1] << ") inside the footprint by " << in << " m");
		CHECK (in > 1.0);
		// Orbiter lands a ship on its first three points (the plane, and the springs' balance: with the CG outside
		// them it stood 8.7 deg over): the CG inside them too, and they carry the whole stack, full, with under 2 cm
		// of sag (it does not sink into the apron)
		const double in3 = InsideHull ({ xy[0], xy[1], xy[2] }, cg[0], cg[1]);
		INFO ("inside the first three points by " << in3 << " m");
		CHECK (in3 > 1.0);
		const double k = s.points[0].stiffness + s.points[1].stiffness + s.points[2].stiffness;
		INFO ("the first three springs: " << k << " N/m for " << full << " kg");
		CHECK (full * G0 / k < 0.02);
		// the stand on the pad: where it was (the lowest set's middle: a booster's skirt), down -z
		if (pad) {
			const vdef::Attachment *a = nullptr;
			for (const auto &x : p.attachments) if (x.id == "stand") a = &x;
			REQUIRE (a);
			CHECK_THAT (a->dir[2], WithinAbs (-1.0, 1e-6));
			vdef::TouchdownSet low;
			int lp = -1;
			REQUIRE (LowestGear (m, low, lp));
			Vec3 c{ 0, 0, 0 };
			for (const auto &q : low.points) for (int i = 0; i < 3; i++) c[i] += q.pos[i] / low.points.size (); // (LowestGear's points: in the ship's frame)
			for (int i = 0; i < 3; i++) CHECK_THAT (a->pos[i], WithinAbs (c[i], 1e-6));
		}
	}
	// a Legacy copy (and so a ship that is no stack launch) keeps its preview's stance: the lowest set alone, as made
	vdef::VesselDef legacy = ship;
	legacy.extra["creator"].erase ("tech");
	std::stable_partition (legacy.gear.sets.begin (), legacy.gear.sets.end (), [](const vdef::TouchdownSet &t) { return t.id == "gear"; });
	Model ml = Build (legacy, { { "et", &et }, { "srb_l", &srb }, { "srb_r", &srb } });
	vdef::TouchdownSet low;
	int lp = -1;
	REQUIRE (LowestGear (ml, low, lp));
	const vdef::VesselDef pl = Preview (ml, named, false);
	REQUIRE_FALSE (pl.gear.sets.empty ());
	if (lp > 0) {
		REQUIRE (pl.gear.sets.size () == 1);
		REQUIRE (pl.gear.sets[0].points.size () == low.points.size ());
		for (size_t i = 0; i < low.points.size (); i++) {
			CHECK (pl.gear.sets[0].points[i].stiffness == low.points[i].stiffness);
			for (int c = 0; c < 3; c++) CHECK_THAT (pl.gear.sets[0].points[i].pos[c], WithinAbs (low.points[i].pos[c], 1e-6));
		}
	} else CHECK (pl.gear.sets[0].points.size () == vdef::Resolved (legacy).gear.sets[0].points.size ());
}
