// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// Creator mode's model (Src/Orbiter/Creator/Model.h), without a session:
// automatic RCS groups against the stock ships' hand-made ones, the
// figures, the checks, a new ship from a mesh's box, the document's undo,
// redo and saving, and finding paths to selections; [impl17] its autosaved
// draft, and a definition replaced in a frame of panels kept to its end.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "Creator/Model.h"
#include "Creator/ShapeOps.h" // [shapeops19]
#include "ShapeGen.h" // [shapeops19]
#include "Creator/RefImages.h" // [refimg19]
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <set>
#include <algorithm>
#include <cmath>

using namespace creator;
using Catch::Matchers::WithinRel;
using Catch::Matchers::WithinAbs;

namespace {
	vdef::VesselDef Load (const char *cls)
	{
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		std::string p = std::string (SOURCE_DIR) + "/Vessels/" + cls + "/vessel.def";
		REQUIRE (vdef::ParseFile (p, d, f));
		return d;
	}
	std::set<std::string> Set (const std::vector<std::string> &v) { return std::set<std::string> (v.begin(), v.end()); }
}

TEST_CASE ("Auto RCS gives the stock ships' own groups", "[creator]")
{
	for (const char *cls : { "ShuttlePBDef", "DGDef" }) {
		INFO (cls);
		vdef::VesselDef d = Load (cls);
		auto stock = d.groups.rcs;
		int n = AutoRcs (d);
		CHECK (n > 0);
		for (const char *g : vdef::RCS_GROUPS) {
			INFO (g);
			std::set<std::string> want = stock.count (g) ? Set (stock.at (g)) : std::set<std::string> ();
			std::set<std::string> got = d.groups.rcs.count (g) ? Set (d.groups.rcs.at (g)) : std::set<std::string> ();
			// (rotation exactly; translation may use more: the DG leaves its
			// wingtip thrusters out of up and down, though they push that way)
			bool translation = std::string (g) == "up" || std::string (g) == "down" || std::string (g) == "left" ||
				std::string (g) == "right" || std::string (g) == "forward" || std::string (g) == "back";
			if (std::string (cls) == "DGDef" && translation)
				CHECK (std::includes (got.begin(), got.end(), want.begin(), want.end()));
			else CHECK (got == want);
		}
	}
}

TEST_CASE ("Figures", "[creator]")
{
	vdef::VesselDef d = Load ("DGDef");
	Figures f = ComputeFigures (d);
	vdef::MassProps mp = vdef::ComputeMassProps (d);
	CHECK_THAT (f.dry, WithinRel (mp.mass, 1e-12));
	double fuel = 0;
	for (auto &t : d.tanks) fuel += t.capacity;
	CHECK_THAT (f.full, WithinRel (mp.mass + fuel, 1e-12));
	REQUIRE (f.hasMain);
	CHECK (f.hasHover);
	CHECK (f.dv > 1000);
	CHECK (f.twrMain > 0.5);
	REQUIRE (f.hasCot);
	CHECK (f.cotOffset < 0.2);      // the DG's main engines push through the CG
	CHECK (f.cotDir[2] > 0.99);
	REQUIRE (f.hasCol);
	CHECK (f.colChord > 0);

	// delta-v by hand for a simple case
	vdef::VesselDef s;
	s.className = "T";
	vdef::Part p; p.id = "core"; p.mass = 1000; p.inertia = Vec3{ 1, 1, 1 };
	s.parts.push_back (p);
	vdef::Tank t; t.id = "main"; t.capacity = 1000;
	s.tanks.push_back (t);
	vdef::Thruster th; th.id = "e"; th.pos = { 0, 0, -1 }; th.dir = { 0, 0, 1 }; th.thrust = 2e4; th.isp = 3000; th.tank = "main";
	s.thrusters.push_back (th);
	s.groups.main = { "e" };
	Figures g = ComputeFigures (s);
	CHECK_THAT (g.dv, WithinRel (3000 * std::log (2.0), 1e-12));
	CHECK_THAT (g.twrMain, WithinRel (2e4 / (2000 * 9.80665), 1e-12));
}

TEST_CASE ("A new ship from a mesh's box", "[creator]")
{
	MeshInfo m;
	m.lo = { -4, -1.5, -8 };
	m.hi = { 4, 2, 9 };
	m.volume = 120;
	double mass = EstimateMass (m);
	CHECK_THAT (mass, WithinRel (9000.0, 1e-12)); // (75 kg per m^3 of hull)
	vdef::VesselDef d = Starter ("Kestrel", "Kestrel", "kestrel", m, mass);
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	CHECK_FALSE (vdef::HasErrors (f));
	REQUIRE (d.gear.sets.size () == 1);
	CHECK (d.gear.sets[0].points.size () == 3);
	CHECK (d.gear.sets[0].points[0].pos[1] == -1.5);
	// it stands: no check says it tips
	for (const Check &c : RunChecks (d)) {
		INFO (c.text);
		CHECK (c.level != Check::ERROR);
		CHECK (c.text.find ("tips over") == std::string::npos);
	}
	// round trip through the canonical text
	vdef::VesselDef r;
	REQUIRE (vdef::Parse (vdef::Write (d), r, f));
	CHECK (vdef::Write (r) == vdef::Write (d));
	CHECK (ValidClassName ("Kestrel_2-b"));
	CHECK_FALSE (ValidClassName ("a/b"));
	CHECK_FALSE (ValidClassName (""));
}

TEST_CASE ("Checks", "[creator]")
{
	MeshInfo m; m.lo = { -1, -1, -1 }; m.hi = { 1, 1, 1 }; m.volume = 8;
	vdef::VesselDef d = Starter ("C", "C", "c", m, 800);
	auto has = [&](const char *text) {
		for (const Check &c : RunChecks (d)) if (c.text.find (text) != std::string::npos) return true;
		return false;
	};
	CHECK (has ("No engines yet"));
	// no aerodynamics: a tip, not a warning
	CHECK (d.aero.airfoils.empty ());
	bool aeroTip = false;
	for (const Check &c : RunChecks (d)) if (c.path == "aero" && c.text.find ("No aerodynamics") != std::string::npos) aeroTip = c.level == Check::TIP;
	CHECK (aeroTip);
	// a thruster with no tank: the validator's warning; and no tanks at all: an error
	vdef::Thruster th; th.id = "h"; th.pos = { 0, -1, 0 }; th.dir = { 0, 1, 0 }; th.thrust = 1000; th.isp = 3000;
	d.thrusters.push_back (th);
	d.groups.hover = { "h" };
	std::vector<Check> cs = RunChecks (d);
	bool tankWarn = false, noTanks = false;
	for (auto &c : cs) {
		if (c.path == "thrusters/h/tank" && c.level == Check::WARNING) tankWarn = true;
		if (c.path == "tanks" && c.level == Check::ERROR) noTanks = true;
	}
	CHECK (tankWarn);
	CHECK (noTanks);
	CHECK (cs.front ().level == Check::ERROR); // (errors first)
	// the CG moved outside the footprint
	d.parts[0].cg = Vec3{ 0, 0, 5 };
	CHECK (has ("tips over"));
}

TEST_CASE ("Ids and selections", "[creator]")
{
	vdef::VesselDef d = Load ("DGDef");
	CHECK (NewId (d, Kind::THRUSTER, "main") == "main");
	CHECK (NewId (d, Kind::THRUSTER, "main1") == "main11");
	CHECK (NewId (d, Kind::THRUSTER, "booster") == "booster");
	CHECK (NewId (d, Kind::DOCK, "nose") == "nose1");
	CHECK (TwinId (d, Kind::LIGHT, "nav_l") == "nav_r1"); // (nav_r is taken)
	CHECK (TwinId (d, Kind::THRUSTER, "main1") == "main3");

	Selection s = SelectionOf ("thrusters/main1/tank");
	CHECK (s.kind == Kind::THRUSTER);
	CHECK (s.id == "main1");
	s = SelectionOf ("gear/sets/wheels/points/#2");
	CHECK (s.kind == Kind::GEAR);
	CHECK (s.id == "wheels");
	CHECK (s.point == 2);
	CHECK (Exists (d, s));
	CHECK (SelectionOf ("groups/rcs/pitchup").kind == Kind::GROUPS);
	CHECK (SelectionOf ("meta/thumbnail").kind == Kind::GENERAL);
	CHECK (SelectionOf ("cockpit").kind == Kind::CAMERA);
	CHECK_FALSE (Exists (d, SelectionOf ("thrusters/nothere")));
}

TEST_CASE ("The document: undo, redo, saving", "[creator]")
{
	std::string path = "Creator.Model.test.def";
	{
		std::ofstream o (path);
		o << vdef::Write (Load ("ShuttlePBDef"));
	}
	Document doc;
	std::string err;
	REQUIRE (doc.Load (path, err));
	CHECK_FALSE (doc.Dirty ());
	CHECK_FALSE (doc.CanUndo ());
	double m0 = doc.def.parts[0].mass;
	doc.def.parts[0].mass = m0 + 100;
	CHECK (doc.Commit ());
	CHECK_FALSE (doc.Commit ()); // (nothing new)
	CHECK (doc.Dirty ());
	doc.def.parts[0].mass = m0 + 200;
	doc.Revert ();
	CHECK (doc.def.parts[0].mass == m0 + 100);
	doc.Undo ();
	CHECK (doc.def.parts[0].mass == m0);
	CHECK_FALSE (doc.Dirty ());
	doc.Redo ();
	CHECK (doc.def.parts[0].mass == m0 + 100);
	REQUIRE (doc.Save (err));
	CHECK_FALSE (doc.Dirty ());
	Document again;
	REQUIRE (again.Load (path, err));
	CHECK (again.def.parts[0].mass == m0 + 100);
	again.readOnly = true;
	CHECK_FALSE (again.Save (err));
	std::remove (path.c_str ());
}

TEST_CASE ("Figures count auto-inertia solids and part frames", "[Creator][m0]")
{
	// [m0] a heavy "inertia": "auto" part whose solid is 10 m ahead of its
	// origin: the CG the editor shows must be the runtime's (the solid's), and
	// a thruster given in a part's frame is placed before it counts
	vdef::VesselDef d;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::Parse (R"({"format": 1, "class": "Auto", "size": 10,
	  "parts": [ {"id": "core", "mesh": "ShuttlePB", "mass": 1000, "inertia": [1, 1, 1]},
	             {"id": "tank", "parent": "core", "mesh": "Cyl", "pos": [0, 0, 2], "mass": 3000, "inertia": "auto"} ],
	  "tanks": [ {"id": "main", "capacity": 1000} ],
	  "thrusters": [ {"id": "main", "part": "tank", "pos": [0, 0, -2], "dir": [0, 0, 1], "thrust": 1e5, "isp": 3000, "tank": "main"} ],
	  "groups": {"main": ["main"]} })", d, f));
	auto solid = [](const vdef::Part &p, Vec3 &c, vdef::Mat3 &I) {
		if (p.id != "tank") return false;
		c = { 0, 0, 10 };
		I = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
		return true;
	};
	Figures plain = ComputeFigures (d), real = ComputeFigures (d, solid);
	CHECK_THAT (plain.cg[2], WithinAbs (1.5, 1e-9));           // (tank at its origin, z 2)
	CHECK_THAT (real.cg[2], WithinAbs (0.75 * 12, 1e-9));      // (its solid at z 12)
	CHECK_THAT (real.cot[2], WithinAbs (0.0, 1e-9));           // (the thruster: tank's frame, z 2 - 2)
	CHECK_THAT (real.cotOffset, WithinAbs (0.0, 1e-9));        // (on the axis)
}

// [impl13] The acceptance playtest's checks: a rocket standing on its base was said to tip over;
// developer notes shown at the Guided level; a first step that drops boosters on the pad
TEST_CASE ("Checks for a rocket: its base, the Guided words, the first step on the pad", "[creator][impl13]")
{
	vdef::VesselDef d;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/KitBoosters/vessel.def", d, f));
	std::vector<Check> c = RunChecks (d);
	auto has = [&](const std::string &s) { for (const auto &x : c) if (x.text.find (s) != std::string::npos) return &x; return (const Check *)nullptr; };
	CHECK (!has ("tips over"));           // (it stands on three points across its axis: the CG over them)
	// the root part's note: the Full level's only
	const Check *root = has ("root part has no joint");
	if (root) CHECK (root->dev);
	for (const auto &x : c) if (!x.dev) CHECK (!x.guided.empty ());
	// how fast it turns, in words
	const Check *turn = has ("quarter turn");
	REQUIRE (turn);
	CHECK (turn->guided.find ("roll") != std::string::npos);
	Authority a = ComputeAuthority (d);
	CHECK (a.rcs[0] > 0);
	CHECK (a.rcs[2] > 0);
	CHECK (a.gimbal[0] > 0);
	// its first step drops the boosters: on a pad Space would drop them there
	std::string first;
	CHECK (!PadFirstStepOk (d, &first));
	CHECK (first == "Drop the boosters");
	const Check *pad = has ("launch pad");
	REQUIRE (pad);
	CHECK (pad->fix == "release-step");
	// a first step that releases the stand: no check
	d.extra["sequence"].insert (d.extra["sequence"].begin (), vdef::json{ { "id", "release" }, { "label", "Release from the stand" }, { "do", { { "release", "stand" } } } });
	CHECK (PadFirstStepOk (d));
	std::vector<vdef::Finding> v;
	vdef::Validate (d, v);
	for (const auto &x : v) CHECK (x.level != vdef::Finding::ERROR);
	c = RunChecks (d);
	CHECK (!has ("launch pad"));
}

// [impl16] The user's rule (2026-11-30, reaffirmed): on a launch pad the stand holds a rocket until a
// step releases it. A rocket with no sequence (the tester's: the stand let go by itself once the
// thrust passed the weight) is told to add "Release from the stand" (Fix it); with it, nothing
TEST_CASE ("A rocket with no step releasing the stand is told so", "[creator][impl16]")
{
	vdef::VesselDef d;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/KitBoosters/vessel.def", d, f));
	d.extra.erase ("sequence");
	CHECK (PadReleaseStep (d) < 0);
	std::vector<Check> c = RunChecks (d);
	const Check *pad = nullptr;
	for (const auto &x : c) if (x.fix == "release-step") pad = &x;
	REQUIRE (pad);
	CHECK (pad->level == Check::WARNING);
	CHECK (pad->guided.find ("Release from the stand") != std::string::npos);
	d.extra["sequence"] = vdef::json::array ({ vdef::json{ { "id", "release" }, { "label", "Release from the stand" }, { "do", { { "release", "stand" } } } } });
	CHECK (PadReleaseStep (d) == 0);
	c = RunChecks (d);
	for (const auto &x : c) CHECK (x.fix != "release-step");
}

// [impl16] C (11): the tester's flight-3 ship has its tank and an interstage adapter both on the probe's
// aft node ("tank does not fit inside adapter ... the adapter clears 2.86 m and 2.60 m", read as
// nonsense). The Guided words say what the adapter expects: an engine inside it
TEST_CASE ("The adapter's warning says what it expects", "[creator][impl16]")
{
	vdef::VesselDef d;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Creator/Accept2/flight3.def", d, f));
	const Check *a = nullptr;
	std::vector<Check> c = RunChecks (d);
	for (const auto &x : c) if (x.text.find ("does not fit inside") != std::string::npos) a = &x;
	REQUIRE (a);
	INFO (a->guided);
	CHECK (a->guided.find ("\"tank\" is on node \"aft\" of \"probe\", inside the interstage adapter") != std::string::npos); // ([impl18] which node instead)
	CHECK (a->guided.find ("only an engine") != std::string::npos);
	CHECK (a->guided.find ("Put \"tank\" on the adapter's node \"") != std::string::npos);
}

// [impl18] (7) The tester's Kestrel: its vacuum engine hangs in the interstage adapter, its mount flush
// with the adapter's top ring. It fits (the warning said so in its own numbers and stayed for every
// flight); an engine too wide for it still does not, and is told to take a larger adapter
TEST_CASE ("Kestrel: the engine in its adapter fits; one too wide is named", "[creator][impl18]")
{
	vdef::VesselDef d;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Creator/Accept3/kestrel1.def", d, f));
	for (const auto &x : RunChecks (d)) {
		INFO (x.text);
		CHECK (x.text.find ("does not fit inside") == std::string::npos);
	}
	for (auto &p : d.parts) if (p.id == "engine") for (auto &h : p.hulls) for (auto &q : h) q[0] *= 1.6, q[1] *= 1.6;
	const Check *a = nullptr;
	std::vector<Check> c = RunChecks (d);
	for (const auto &x : c) if (x.text.find ("does not fit inside") != std::string::npos) a = &x;
	REQUIRE (a);
	INFO (a->guided);
	CHECK (a->guided.find ("The engine \"engine\" is too wide for the interstage adapter \"adapter\"") == 0);
	CHECK (a->guided.find ("larger adapter") != std::string::npos);
}

namespace {
	std::string Slurp (const std::string &p)
	{
		std::ifstream in (p, std::ios::binary);
		std::stringstream ss;
		ss << in.rdbuf ();
		return ss.str ();
	}
}

TEST_CASE ("Autosave: a draft beside the ship on each change, the file only by Save", "[creator][impl17]")
{
	namespace fs = std::filesystem;
	std::string dir = "Creator.Model.autosave/Ship", path = dir + "/vessel.def", draft = dir + "/draft.def";
	fs::remove_all ("Creator.Model.autosave");
	fs::create_directories (dir);
	{
		std::ofstream o (path);
		o << vdef::Write (Load ("ShuttlePBDef"));
	}
	const std::string file0 = Slurp (path);
	Document doc;
	std::string err;
	REQUIRE (doc.Load (path, err));
	CHECK (doc.DraftPath () == draft);
	double m0 = doc.def.parts[0].mass;
	// off until turned on (the hangar does, once any draft found was answered)
	doc.def.parts[0].mass = m0 + 1;
	CHECK (doc.Commit ());
	CHECK_FALSE (fs::exists (draft));
	doc.autosave = true;
	doc.def.parts[0].mass = m0 + 100;
	CHECK (doc.Commit ());
	REQUIRE (fs::exists (draft));
	CHECK (Slurp (draft) == doc.Text ());
	CHECK (Slurp (path) == file0); // (never the file)
	CHECK_FALSE (fs::exists (draft + ".tmp"));
	// back at the saved text: no draft; forward again: the draft
	doc.Undo ();
	doc.Undo ();
	CHECK_FALSE (doc.Dirty ());
	CHECK_FALSE (fs::exists (draft));
	doc.Redo ();
	doc.Redo ();
	CHECK (Slurp (draft) == doc.Text ());

	// the game stopped here: opened again, the draft is found and restored as one edit
	{
		Document again;
		REQUIRE (again.Load (path, err));
		CHECK (again.def.parts[0].mass == m0);
		std::string text;
		std::time_t when = 0;
		REQUIRE (again.FindDraft (text, when));
		CHECK (text == doc.Text ());
		CHECK (std::abs ((double)(std::time (nullptr) - when)) < 600);
		again.autosave = true;
		REQUIRE (again.Restore (text, err));
		CHECK (again.def.parts[0].mass == m0 + 100);
		CHECK (again.Dirty ());
		CHECK (again.CanUndo ());
		CHECK (Slurp (path) == file0);
		again.Undo (); // (back to the file's: the draft goes)
		CHECK (again.def.parts[0].mass == m0);
		CHECK_FALSE (fs::exists (draft));
		again.Redo ();
		REQUIRE (fs::exists (draft));
		// Save: the file written, the draft removed
		REQUIRE (again.Save (err));
		CHECK_FALSE (fs::exists (draft));
		CHECK (Slurp (path) == again.Text ());
	}
	// a draft no newer than the file, or the same as it, is not offered
	{
		Document d2;
		REQUIRE (d2.Load (path, err));
		d2.autosave = true;
		d2.def.parts[0].mass = m0 + 300;
		d2.Commit ();
		REQUIRE (fs::exists (draft));
		fs::last_write_time (draft, fs::last_write_time (path) - std::chrono::seconds (60));
		Document d3;
		REQUIRE (d3.Load (path, err));
		std::string text;
		std::time_t when;
		CHECK_FALSE (d3.FindDraft (text, when));
		d3.RemoveDraft ();
		CHECK_FALSE (fs::exists (draft));
		{ std::ofstream o (draft); o << Slurp (path); }
		CHECK_FALSE (d3.FindDraft (text, when)); // (the same as the file)
		CHECK_FALSE (d3.Restore ("{ not a definition", err));
		CHECK_FALSE (err.empty ());
	}
	// an example ship: never a draft
	{
		Document ro;
		REQUIRE (ro.Load (path, err));
		ro.RemoveDraft ();
		ro.readOnly = true;
		ro.autosave = true;
		ro.def.parts[0].mass = m0 + 7;
		ro.Commit ();
		CHECK_FALSE (fs::exists (draft));
	}
	fs::remove_all ("Creator.Model.autosave");
}

TEST_CASE ("A definition replaced in a frame of panels stays readable to its end", "[creator][impl17]")
{
	// (run with MALLOC_PERTURB_: memory freed is overwritten, a read of it would fail)
	vdef::VesselDef d = Load ("ShuttlePBDef");
	const vdef::VesselDef other = Load ("DGDef");
	REQUIRE_FALSE (d.parts.empty ());
	REQUIRE_FALSE (d.thrusters.empty ());
	const std::string pid = d.parts[0].id, tid = d.thrusters[0].id;
	const double thrust = d.thrusters[0].thrust;
	CHECK_FALSE (InFrame ());
	BeginFrame ();
	CHECK (InFrame ());
	const vdef::Part *p = &d.parts[0];          // (what a panel holds while it draws)
	const vdef::Thruster *t = &d.thrusters[0];
	ReplaceDef (d, vdef::VesselDef (other));    // (an edit read back from its document)
	CHECK (d.className == other.className);
	CHECK (p->id == pid);                       // (the old content: still there)
	CHECK (t->id == tid);
	CHECK (t->thrust == thrust);
	ReplaceDef (d, vdef::VesselDef (other));    // (twice in a frame)
	CHECK (p->id == pid);
	EndFrame ();
	CHECK_FALSE (InFrame ());
	// out of a frame: replaced at once
	ReplaceDef (d, Load ("ShuttlePBDef"));
	CHECK (d.parts[0].id == pid);

	// the document's undo in a frame: the same
	std::string path = "Creator.Model.frame.def";
	{
		std::ofstream o (path);
		o << vdef::Write (Load ("ShuttlePBDef"));
	}
	Document doc;
	std::string err;
	REQUIRE (doc.Load (path, err));
	doc.def.parts[0].mass += 50;
	REQUIRE (doc.Commit ());
	BeginFrame ();
	const vdef::Part *q = &doc.def.parts[0];
	double mq = q->mass;
	doc.Undo ();
	CHECK (q->mass == mq);
	CHECK (doc.def.parts[0].mass == mq - 50);
	CHECK (EndFrame ());
	std::remove (path.c_str ());

	// strict: a write through what a panel held, after the edit that replaced it, is caught
	// at the frame's end (the edit would be lost)
	SetStrict (2); // (reported, not aborted)
	BeginFrame ();
	const vdef::Part *r = &d.parts[0];
	ReplaceDef (d, vdef::VesselDef (other));
	CHECK (r->id == pid);
	CHECK (EndFrame ());  // (only read: fine)
	BeginFrame ();
	vdef::Part *w = &d.parts[0];
	ReplaceDef (d, Load ("ShuttlePBDef"));
	w->mass += 1;         // (lost)
	CHECK_FALSE (EndFrame ());
	SetStrict (0);
}

// [B1] Save refuses a definition with an error (the hangar's respawn already did): the file is left as it was,
// the work kept as the draft (Restore offers it), the reason given; put right, it saves
TEST_CASE ("Save refuses a definition with an error, keeping the work as the draft", "[b1]")
{
	namespace fs = std::filesystem;
	std::string dir = "Creator.Model.b1/Ship", path = dir + "/vessel.def", draft = dir + "/draft.def";
	fs::remove_all ("Creator.Model.b1");
	fs::create_directories (dir);
	{
		std::ofstream o (path);
		o << vdef::Write (Load ("ShuttlePBDef"));
	}
	const std::string file0 = Slurp (path);
	Document doc;
	std::string err;
	REQUIRE (doc.Load (path, err));
	CHECK (FirstError (doc.def).empty ());
	// an airfoil naming a part the ship does not have (as the last fin's was, left behind)
	vdef::Airfoil a = doc.def.aero.airfoils.empty () ? vdef::Airfoil () : doc.def.aero.airfoils[0];
	a.id = "ghost", a.part = "ghost";
	doc.def.aero.airfoils.push_back (a);
	REQUIRE (doc.Commit ());
	CHECK_FALSE (FirstError (doc.def).empty ());
	CHECK_FALSE (doc.SaveChecked (err));
	CHECK (err.rfind ("Not saved: ", 0) == 0);
	CHECK (err.find ("ghost") != std::string::npos);
	CHECK (Slurp (path) == file0);                // (the file as it was)
	REQUIRE (fs::exists (draft));                 // (the work kept, autosave off or not)
	CHECK (Slurp (draft) == doc.Text ());
	CHECK (doc.Dirty ());
	// put right: it saves, the draft goes
	doc.def.aero.airfoils.pop_back ();
	REQUIRE (doc.Commit ());
	CHECK (doc.SaveChecked (err));
	CHECK (Slurp (path) == doc.Text ());
	CHECK_FALSE (fs::exists (draft));
	CHECK_FALSE (doc.Dirty ());
	// a valid ship saves as Save does, byte for byte
	Document a1, a2;
	REQUIRE (a1.Load (path, err));
	a1.def.parts[0].mass += 5;
	a1.Commit ();
	REQUIRE (a1.SaveChecked (err));
	std::string viaChecked = Slurp (path);
	REQUIRE (a2.Load (path, err));
	CHECK (viaChecked == a1.Text ());
	CHECK (vdef::Write (a2.def) == viaChecked);
	fs::remove_all ("Creator.Model.b1");
}

// [B1] fix round 2: a staged ship's definitions saved as one - an error in any member: none written (the stack on
// disk stays as it was), every changed one's work in its draft, the member named; put right, all saved
TEST_CASE ("a stack's definitions are saved together or not at all", "[b1]")
{
	namespace fs = std::filesystem;
	std::string root = "Creator.Model.b1stack", pa = root + "/Ship/vessel.def", pb = root + "/Ship/S1/vessel.def";
	fs::remove_all (root);
	fs::create_directories (root + "/Ship/S1");
	{ std::ofstream o (pa); o << vdef::Write (Load ("ShuttlePBDef")); }
	{ std::ofstream o (pb); o << vdef::Write (Load ("ShuttlePBDef")); }
	const std::string a0 = Slurp (pa), b0 = Slurp (pb);
	Document A, B;
	std::string err;
	REQUIRE (A.Load (pa, err));
	REQUIRE (B.Load (pb, err));
	A.def.parts[0].mass += 10; REQUIRE (A.Commit ());
	B.def.parts[0].mass += 20; REQUIRE (B.Commit ());
	vdef::Airfoil g = B.def.aero.airfoils.empty () ? vdef::Airfoil () : B.def.aero.airfoils[0];
	g.id = "ghost", g.part = "ghost";
	B.def.aero.airfoils.push_back (g);
	REQUIRE (B.Commit ());
	std::vector<std::pair<std::string, Document *>> docs{ { "Ship", &A }, { "Ship/S1", &B } };
	CHECK_FALSE (SaveAll (docs, err));
	CHECK (err.rfind ("Not saved: Ship/S1: ", 0) == 0);
	CHECK (Slurp (pa) == a0); // (neither written)
	CHECK (Slurp (pb) == b0);
	REQUIRE (fs::exists (root + "/Ship/draft.def"));
	REQUIRE (fs::exists (root + "/Ship/S1/draft.def"));
	CHECK (Slurp (root + "/Ship/draft.def") == A.Text ());
	CHECK (Slurp (root + "/Ship/S1/draft.def") == B.Text ());
	// put right: both saved, the drafts gone
	B.def.aero.airfoils.pop_back ();
	REQUIRE (B.Commit ());
	CHECK (SaveAll (docs, err));
	CHECK (Slurp (pa) == A.Text ());
	CHECK (Slurp (pb) == B.Text ());
	CHECK (Slurp (pa) != a0);
	CHECK (Slurp (pb) != b0);
	CHECK_FALSE (fs::exists (root + "/Ship/draft.def"));
	CHECK_FALSE (fs::exists (root + "/Ship/S1/draft.def"));
	fs::remove_all (root);
}

// =======================================================================
// [shapeops19] Shape mode's edits of a freeform loft (Src/Orbiter/Creator/ShapeOps.h, design 19, 7.2; task 4.2)

namespace {
	using sjson = shapeedit::json;
	// a points loft: superellipse sections (half-widths a, half-heights b) at zs turned into points, flat ends
	sjson PtsLoft (const std::vector<double> &zs, const std::vector<double> &a, const std::vector<double> &b, int perHalf = 8)
	{
		sjson L = sjson::object (), secs = sjson::array ();
		for (size_t k = 0; k < zs.size (); k++) {
			sjson s{ { "at", zs[k] }, { "width", 2 * a[k] }, { "upper", b[k] }, { "lower", b[k] }, { "exponent", 2.5 } }, o;
			REQUIRE (shapegen::SectionToPoints (s, perHalf, o));
			secs.push_back (o);
		}
		L["sections"] = secs;
		L["aft"] = sjson{ { "end", "flat" } };
		L["fwd"] = sjson{ { "end", "flat" } };
		return L;
	}
	double PX (const sjson &L, int sec, int k) { return L["sections"][sec]["points"][k]["x"].get<double> (); }
	double PY (const sjson &L, int sec, int k) { return L["sections"][sec]["points"][k]["y"].get<double> (); }
	int NP (const sjson &L, int sec) { return (int)L["sections"][sec]["points"].size (); }
	// the skins of two points lofts compared at the same stations (0 .. 9 m): the farthest apart two outline samples are [m]
	double Apart (const sjson &A, const sjson &B)
	{
		sjson c0, c1;
		REQUIRE (shapegen::Canonical ("loft", A, c0));
		REQUIRE (shapegen::Canonical ("loft", B, c1));
		double worst = 0;
		for (int i = 0; i <= 90; i++) {
			sjson a, b;
			REQUIRE (shapegen::LoftSectionAt (c0, 0.1 * i, a));
			REQUIRE (shapegen::LoftSectionAt (c1, 0.1 * i, b));
			auto oa = shapegen::Outline (a, true, 256), ob = shapegen::Outline (b, true, 256);
			REQUIRE (oa.size () == ob.size ());
			for (size_t k = 0; k < oa.size (); k++) worst = std::max (worst, std::hypot (oa[k][0] - ob[k][0], oa[k][1] - ob[k][1]));
		}
		return worst;
	}
}

TEST_CASE ("[r19] soft select moves neighbours by the cosine falloff", "[shapeops19]")
{
	sjson L = PtsLoft ({ 0, 1, 2, 3.5 }, { 1, 1, 1, 1 }, { 1, 1, 1, 1 });
	const int k = 3;
	double x0[4], y0[4];
	for (int i = 0; i < 4; i++) x0[i] = PX (L, i, k), y0[i] = PY (L, i, k);
	const double dx = 0.2, dy = 0.1;
	REQUIRE (shapeedit::MovePoint (L, 1, k, x0[1] + dx, y0[1] + dy, 2.0));
	CHECK_THAT (PX (L, 1, k), WithinAbs (x0[1] + dx, 1e-4));
	CHECK_THAT (PY (L, 1, k), WithinAbs (y0[1] + dy, 1e-4));
	for (int i : { 0, 2 }) { // (1 m away with a 2 m radius: half the drag, within 1 %)
		INFO ("section " << i);
		CHECK_THAT (PX (L, i, k) - x0[i], WithinAbs (0.5 * dx, 0.01 * 0.5 * dx));
		CHECK_THAT (PY (L, i, k) - y0[i], WithinAbs (0.5 * dy, 0.01 * 0.5 * dy));
	}
	CHECK (PX (L, 3, k) == x0[3]); // (2.5 m away: outside the radius)
	CHECK (PY (L, 3, k) == y0[3]);
	// no soft select: only that section
	sjson M = PtsLoft ({ 0, 1, 2, 3.5 }, { 1, 1, 1, 1 }, { 1, 1, 1, 1 });
	REQUIRE (shapeedit::MovePoint (M, 1, k, x0[1] + dx, y0[1] + dy, 0.0));
	CHECK (PX (M, 0, k) == x0[0]);
}

TEST_CASE ("[r19] a silhouette drag in Side stretches the upper half", "[shapeops19]")
{
	sjson L = PtsLoft ({ 0, 2, 4 }, { 1.2, 1.2, 1.2 }, { 1, 1, 1 }, 9);
	const int n = NP (L, 1);
	// the top 1.0 above the centre to 1.5: every point above the centre stretched by 1.5, those below kept
	std::vector<double> x0, y0;
	for (int k = 0; k < n; k++) x0.push_back (PX (L, 1, k)), y0.push_back (PY (L, 1, k));
	int mid = -1; // (a point about half way up)
	for (int k = 0; k < n; k++) if (y0[k] > 0.3 && y0[k] < 0.8) mid = k;
	REQUIRE (mid >= 0);
	REQUIRE (shapeedit::MoveSilhouette (L, shapeedit::SIL_SIDE, 1, 1.5));
	CHECK_THAT (PY (L, 1, 0), WithinAbs (1.5, 1e-4));
	CHECK_THAT (PY (L, 1, mid), WithinAbs (y0[mid] * 1.5, 1e-4));
	for (int k = 0; k < n; k++) {
		INFO ("point " << k);
		CHECK_THAT (PX (L, 1, k), WithinAbs (x0[k], 1e-9));
		if (y0[k] <= 0) CHECK_THAT (PY (L, 1, k), WithinAbs (y0[k], 1e-9));
	}
	CHECK_THAT (PY (L, 0, 0), WithinAbs (1.0, 1e-9)); // (no soft select: the other sections kept)
	// below the centre: the bottom to -1.4, the lower half stretched
	REQUIRE (shapeedit::MoveSilhouette (L, shapeedit::SIL_SIDE, 1, -1.4));
	CHECK_THAT (PY (L, 1, n - 1), WithinAbs (-1.4, 1e-4));
	CHECK_THAT (PY (L, 1, 0), WithinAbs (1.5, 1e-4));
	// Top: the widest point to 1.8, the half-widths scaled by 1.5
	double w0 = 0;
	for (int k = 0; k < n; k++) w0 = std::max (w0, PX (L, 1, k));
	std::vector<double> xs;
	for (int k = 0; k < n; k++) xs.push_back (PX (L, 1, k));
	REQUIRE (shapeedit::MoveSilhouette (L, shapeedit::SIL_TOP, 1, 1.8));
	for (int k = 0; k < n; k++) CHECK_THAT (PX (L, 1, k), WithinAbs (xs[k] * 1.8 / w0, 1e-4));
}

TEST_CASE ("[r19] a station cannot pass its neighbour", "[shapeops19]")
{
	sjson L = PtsLoft ({ 0, 2, 4 }, { 1, 1, 1 }, { 1, 1, 1 });
	REQUIRE (shapeedit::MoveStation (L, 1, 5.0));
	double z = L["sections"][1]["at"].get<double> ();
	CHECK (z < 4.0 - 0.001);
	CHECK (z > 2.0);
	REQUIRE (shapeedit::MoveStation (L, 1, -3.0));
	z = L["sections"][1]["at"].get<double> ();
	CHECK (z > 0.0 + 0.001);
	CHECK (z < 2.0);
	sjson c;
	CHECK (shapegen::Canonical ("loft", L, c)); // (still a loft the generator makes)
	REQUIRE (shapeedit::MoveStation (L, 1, 2.5));
	CHECK_THAT (L["sections"][1]["at"].get<double> (), WithinAbs (2.5, 1e-9));
}

TEST_CASE ("[r19] insert/delete point acts on every section", "[shapeops19]")
{
	sjson L = PtsLoft ({ 0, 2, 4 }, { 1, 1.3, 0.8 }, { 1, 1.1, 0.7 });
	const int n = NP (L, 0);
	REQUIRE (shapeedit::InsertPoint (L, 2, 0.5));
	for (int s = 0; s < 3; s++) CHECK (NP (L, s) == n + 1);
	REQUIRE (shapeedit::DeletePoint (L, 3));
	for (int s = 0; s < 3; s++) CHECK (NP (L, s) == n);
	CHECK_FALSE (shapeedit::DeletePoint (L, 0)); // (a mirrored half's centre point stays)
	sjson v1{ { "sections", sjson::array ({ { { "at", 0 }, { "width", 2 } }, { { "at", 2 }, { "width", 2 } } }) } };
	CHECK_FALSE (shapeedit::InsertPoint (v1, 0, 0.5)); // (a superellipse loft has no points)
}

TEST_CASE ("[r19] blend evens sections 2..5 linearly", "[shapeops19]")
{
	sjson L = PtsLoft ({ 0, 1, 2, 4, 5, 7 }, { 1, 1.0, 2.5, 0.3, 1.5, 1 }, { 1, 0.8, 0.2, 2.0, 1.2, 1 });
	L["sections"][1]["raise"] = 0.2;
	L["sections"][4]["raise"] = -0.4;
	REQUIRE (shapeedit::BlendSections (L, 1, 4));
	const int n = NP (L, 1);
	for (int s : { 2, 3 }) {
		double t = (L["sections"][s]["at"].get<double> () - 1.0) / (5.0 - 1.0);
		INFO ("section " << s << " t " << t);
		for (int k = 0; k < n; k++) {
			CHECK_THAT (PX (L, s, k), WithinAbs (PX (L, 1, k) + (PX (L, 4, k) - PX (L, 1, k)) * t, 1e-4));
			CHECK_THAT (PY (L, s, k), WithinAbs (PY (L, 1, k) + (PY (L, 4, k) - PY (L, 1, k)) * t, 1e-4));
		}
		CHECK_THAT (L["sections"][s]["raise"].get<double> (), WithinAbs (0.2 + (-0.4 - 0.2) * t, 1e-4));
	}
	CHECK_THAT (PX (L, 5, 3), WithinAbs (PtsLoft ({ 0, 1, 2, 4, 5, 7 }, { 1, 1.0, 2.5, 0.3, 1.5, 1 }, { 1, 0.8, 0.2, 2.0, 1.2, 1 })["sections"][5]["points"][3]["x"].get<double> (), 1e-12));
}

TEST_CASE ("[r19] a drag across the centre line is clamped; a crossing drag keeps the last good shape", "[shapeops19]")
{
	sjson L = PtsLoft ({ 0, 2, 4 }, { 1, 1, 1 }, { 1, 1, 1 });
	const int n = NP (L, 1);
	// across the centre line: x clamped to 0
	REQUIRE (shapeedit::MovePoint (L, 1, 3, -0.5, PY (L, 1, 3), 0));
	CHECK (PX (L, 1, 3) == 0.0);
	// the centre points stay on it
	REQUIRE (shapeedit::MovePoint (L, 1, 0, 0.4, 1.2, 0));
	CHECK (PX (L, 1, 0) == 0.0);
	CHECK_THAT (PY (L, 1, 0), WithinAbs (1.2, 1e-9));
	// a point dragged over its neighbours to the bottom: the outline would cross itself - refused, unchanged
	sjson before = L;
	CHECK_FALSE (shapeedit::MovePoint (L, 1, 2, 0.3, PY (L, 1, n - 1) - 0.2, 0));
	CHECK (L == before);
	CHECK_FALSE (shapeedit::MovePoint (L, 1, 99, 0, 0, 0)); // (no such point)
	CHECK (L == before);
	sjson c;
	CHECK (shapegen::Canonical ("loft", L, c));
}

TEST_CASE ("[r19] a split between sections of mixed sharpness keeps the shape within 1 mm", "[shapeops19]")
{
	// the skins of two lofts compared at the same stations: the farthest apart two outline samples are [m]
	auto apart = [](const sjson &A, const sjson &B) {
		sjson c0, c1;
		REQUIRE (shapegen::Canonical ("loft", A, c0));
		REQUIRE (shapegen::Canonical ("loft", B, c1));
		double worst = 0;
		for (int i = 0; i <= 90; i++) {
			sjson a, b;
			REQUIRE (shapegen::LoftSectionAt (c0, 0.1 * i, a));
			REQUIRE (shapegen::LoftSectionAt (c1, 0.1 * i, b));
			auto oa = shapegen::Outline (a, true, 256), ob = shapegen::Outline (b, true, 256);
			REQUIRE (oa.size () == ob.size ());
			for (size_t k = 0; k < oa.size (); k++) worst = std::max (worst, std::hypot (oa[k][0] - ob[k][0], oa[k][1] - ob[k][1]));
		}
		return worst;
	};
	// points 3 and 4 chines on section 2, smooth on section 3 (point 5 the other way): part-way sharp between them
	auto loft = [](bool sharp) {
		sjson L = PtsLoft ({ 0, 3, 6, 9 }, { 1.5, 1.55, 1.5, 1.4 }, { 1.2, 1.25, 1.2, 1.1 });
		if (sharp) {
			L["sections"][1]["points"][3]["sharp"] = true;
			L["sections"][1]["points"][4]["sharp"] = true;
			L["sections"][2]["points"][5]["sharp"] = true;
		}
		return L;
	};
	sjson L = loft (true);
	sjson S = L;
	REQUIRE (shapeedit::AddSection (S, 1, true));
	REQUIRE (S["sections"].size () == 5);
	CHECK_THAT (S["sections"][2]["at"].get<double> (), WithinAbs (4.5, 1e-9));
	CHECK (S["sections"][2].value ("onSkin", false)); // (on the skin: not a knot until edited)
	double worst = apart (L, S);
	INFO ("worst " << worst << " m");
	CHECK (worst < 0.001);
	// the part-way sharpness adds nothing to what a split of the smooth loft moves (the spline's new knot)
	sjson P = loft (false), Q = P;
	REQUIRE (shapeedit::AddSection (Q, 1, true));
	double smooth = apart (P, Q);
	INFO ("smooth " << smooth << " m");
	CHECK (worst < smooth + 1e-4);
	// the new section edited: it shapes the skin from then on
	sjson E = S;
	REQUIRE (shapeedit::MovePoint (E, 2, 4, PX (E, 2, 4) + 0.1, PY (E, 2, 4), 0));
	CHECK_FALSE (E["sections"][2].contains ("onSkin"));
	CHECK (apart (S, E) > 0.05);
	// and the generator's hull: its volume within a part in a thousand
	shapegen::Result r0, r1;
	REQUIRE (shapegen::Generate ("loft", L, r0));
	REQUIRE (shapegen::Generate ("loft", S, r1));
	CHECK_THAT (r1.volume, WithinRel (r0.volume, 1e-3));
}

TEST_CASE ("[r19] a split section follows its neighbours' edits; its own first edit moves the skin only by that edit", "[shapeops19]")
{
	sjson S = PtsLoft ({ 0, 3, 6, 9 }, { 1.5, 1.55, 1.5, 1.4 }, { 1.2, 1.25, 1.2, 1.1 });
	S["sections"][1]["points"][3]["sharp"] = true;
	REQUIRE (shapeedit::AddSection (S, 1, true)); // (section 3 at 4.5 m, on the skin)
	REQUIRE (S["sections"][2].value ("onSkin", false));
	// the split section against the skin there [m]: its points against the loft's at its station
	auto off = [](const sjson &L) {
		sjson c, ref;
		REQUIRE (shapegen::Canonical ("loft", L, c));
		REQUIRE (shapegen::LoftSectionAt (c, L["sections"][2]["at"].get<double> (), ref));
		double worst = std::fabs (ref["raise"].get<double> () - L["sections"][2]["raise"].get<double> ());
		for (int k = 0; k < NP (L, 2); k++)
			worst = std::max (worst, std::hypot (ref["points"][k]["x"].get<double> () - PX (L, 2, k), ref["points"][k]["y"].get<double> () - PY (L, 2, k)));
		return worst;
	};
	// a neighbour's station moved, then a neighbour's point dragged (soft select off): still on the skin, within 1 mm
	REQUIRE (shapeedit::MoveStation (S, 3, 6.5));
	CHECK (S["sections"][2].value ("onSkin", false));
	CHECK (off (S) < 0.001);
	REQUIRE (shapeedit::MovePoint (S, 1, 5, PX (S, 1, 5) + 0.15, PY (S, 1, 5) + 0.1, 0));
	CHECK (S["sections"][2].value ("onSkin", false));
	CHECK (off (S) < 0.001);
	// and a neighbour removed (the loft made again from what is left)
	sjson D = S;
	REQUIRE (shapeedit::DeleteSection (D, 3));
	shapeedit::Touched (S, D);
	CHECK (off (D) < 0.001);
	// its own first edit, 1 cm: the skin moves by no more than that, plus what making it a knot of the splines moves
	// (pchip's new knot: millimetres, more where the tracks bend; the stale-points jump this fixed was 12 cm here)
	sjson K = S;
	K["sections"][2].erase ("onSkin");
	double knot = Apart (S, K);
	INFO ("a knot made of it moves the skin " << knot << " m");
	CHECK (knot < 0.01);
	sjson E = S;
	REQUIRE (shapeedit::MovePoint (E, 2, 4, PX (E, 2, 4) + 0.01, PY (E, 2, 4), 0));
	CHECK_FALSE (E["sections"][2].contains ("onSkin"));
	double moved = Apart (S, E);
	INFO ("moved " << moved << " m");
	CHECK (moved <= 0.01 + knot + 1e-4);
	CHECK (moved > 0.005);
}

TEST_CASE ("[r19] a superellipse loft turns into points, 16 a half", "[shapeops19]")
{
	sjson L{ { "sections", sjson::array ({ { { "at", 0 }, { "width", 3 }, { "height", 3 } }, { { "at", 6 }, { "width", 3.4 }, { "upper", 1.2 }, { "lower", 1.4 }, { "exponent", 3 } } }) },
		{ "aft", { { "end", "ring" }, { "fit", 3.0 } } }, { "fwd", { { "end", "flat" } } }, { "skin", { { "tint", "white" } } } };
	REQUIRE (shapeedit::ToPoints (L));
	CHECK (shapeedit::IsPoints (L));
	CHECK (NP (L, 0) == 16);
	CHECK (NP (L, 1) == 16);
	CHECK_THAT (PY (L, 1, 0), WithinAbs (1.2, 1e-9));
	CHECK_THAT (PY (L, 1, 15), WithinAbs (-1.4, 1e-9));
	CHECK (L["skin"]["tint"] == "white"); // (the rest kept)
	CHECK (L["aft"]["end"] == "ring");
	CHECK (shapeedit::FittedSection (L, 0));
	CHECK_FALSE (shapeedit::FittedSection (L, 1));
	CHECK_FALSE (shapeedit::ToPoints (L)); // (already points)
}

TEST_CASE ("[r19] copy and paste, scale, sharp, mirror, match a neighbour", "[shapeops19]")
{
	sjson L = PtsLoft ({ 0, 2, 4 }, { 1, 1.4, 0.8 }, { 1, 1.2, 0.6 });
	const int n = NP (L, 0);
	// copy section 2 onto section 3: its points, its station kept
	sjson clip;
	REQUIRE (shapeedit::CopyOutline (L, 1, clip));
	REQUIRE (shapeedit::PasteOutline (L, 2, clip));
	for (int k = 0; k < n; k++) CHECK (PX (L, 2, k) == PX (L, 1, k));
	CHECK (L["sections"][2]["at"].get<double> () == 4.0);
	sjson other = PtsLoft ({ 0, 2 }, { 1, 1 }, { 1, 1 }, 5);
	CHECK_FALSE (shapeedit::PasteOutline (other, 0, clip)); // (another number of points)
	// scale points 2..4 of section 1 by 2 across about their box's centre
	double c = 0.5 * (std::min ({ PX (L, 0, 2), PX (L, 0, 3), PX (L, 0, 4) }) + std::max ({ PX (L, 0, 2), PX (L, 0, 3), PX (L, 0, 4) }));
	double x3 = PX (L, 0, 3);
	REQUIRE (shapeedit::ScalePoints (L, 0, { 2, 3, 4 }, 1.1, 1.0));
	CHECK_THAT (PX (L, 0, 3), WithinAbs (c + (x3 - c) * 1.1, 1e-4));
	// sharp on every section, and back
	REQUIRE (shapeedit::ToggleSharp (L, 4));
	for (int s = 0; s < 3; s++) CHECK (L["sections"][s]["points"][4].value ("sharp", false));
	REQUIRE (shapeedit::ToggleSharp (L, 4));
	for (int s = 0; s < 3; s++) CHECK_FALSE (L["sections"][s]["points"][4].contains ("sharp"));
	// mirror off: the whole outline (the left half made); on again: the right half back
	sjson M = PtsLoft ({ 0, 2 }, { 1, 1 }, { 1, 1 }, 6);
	sjson M0 = M;
	REQUIRE (shapeedit::SetMirror (M, false));
	CHECK (M["mirror"] == false);
	CHECK (NP (M, 0) == 2 * 6 - 2);
	REQUIRE (shapeedit::SetMirror (M, true));
	CHECK (NP (M, 0) == 6);
	for (int k = 0; k < 6; k++) CHECK_THAT (PX (M, 0, k), WithinAbs (PX (M0, 0, k), 1e-9));
	// the aft end takes a circle of radius 1.3 about (0, 0.1): every point on it
	std::vector<std::array<double, 2>> circle;
	for (int i = 0; i < 360; i++) circle.push_back ({ 1.3 * std::cos (i * 3.14159265358979 / 180), 0.1 + 1.3 * std::sin (i * 3.14159265358979 / 180) });
	REQUIRE (shapeedit::MatchNeighbour (L, 0, circle));
	double ra = L["sections"][0].value ("raise", 0.0);
	for (int k = 0; k < n; k++) {
		INFO ("point " << k);
		CHECK_THAT (std::hypot (PX (L, 0, k), PY (L, 0, k) + ra - 0.1), WithinAbs (1.3, 0.005));
	}
	CHECK_FALSE (shapeedit::MatchNeighbour (L, 1, circle)); // (not an end)
}

// [shapeops19] Task 4.3: a wing's dihedral and control surfaces, a revolution's profile, a fairing, a plate; and a split
// section kept on the skin through Apply's route

namespace {
	sjson Wing () { return sjson{ { "rootChord", 5.0 }, { "panels", sjson::array ({ { { "span", 4.5 }, { "tipChord", 1.6 }, { "sweep", 35 }, { "dihedral", 0 } } }) },
		{ "thickness", 0.10 }, { "controls", sjson::array ({ { { "from", 0.2 }, { "to", 0.85 }, { "chord", 0.25 } } }) } }; }
}

TEST_CASE ("[r19] a front-pane drag sets dihedral", "[shapeops19]")
{
	sjson W = Wing ();
	const double rise = 4.5 * std::tan (5 * 3.14159265358979 / 180);
	double deg = shapeedit::DihedralFromTip (W, 0, rise);
	CHECK_THAT (deg, WithinAbs (5.0, 0.1));
	REQUIRE (shapeedit::SetDihedral (W, 0, deg));
	CHECK_THAT (W["panels"][0]["dihedral"].get<double> (), WithinAbs (5.0, 0.1));
	// the tip's y as the generator lays it out follows
	auto st = shapeedit::PanelStations (W);
	REQUIRE (st.size () == 2);
	CHECK_THAT (st[1].y, WithinAbs (rise, 0.01));
	// within the generator's range; no such panel
	REQUIRE (shapeedit::SetDihedral (W, 0, 80));
	CHECK (W["panels"][0]["dihedral"].get<double> () == 30.0);
	CHECK_FALSE (shapeedit::SetDihedral (W, 3, 5));
}

TEST_CASE ("[r19] a control surface dragged to 30 % chord", "[shapeops19]")
{
	sjson W = Wing ();
	REQUIRE (shapeedit::DragControl (W, 0, 0.3, 0.9, 0.30));
	CHECK_THAT (W["controls"][0]["chord"].get<double> (), WithinAbs (0.30, 1e-9));
	CHECK_THAT (W["controls"][0]["from"].get<double> (), WithinAbs (0.3, 1e-9));
	CHECK_THAT (W["controls"][0]["to"].get<double> (), WithinAbs (0.9, 1e-9));
	// its ends the other way round, past the tip, and too deep: in order, on the wing, at the generator's 60 %
	REQUIRE (shapeedit::DragControl (W, 0, 1.2, 0.5, 0.9));
	CHECK (W["controls"][0]["from"].get<double> () == 0.5);
	CHECK (W["controls"][0]["to"].get<double> () == 1.0);
	CHECK (W["controls"][0]["chord"].get<double> () == 0.6);
	// a second surface may not run into the first
	W["controls"].push_back (sjson{ { "from", 0.05 }, { "to", 0.3 }, { "chord", 0.2 } });
	sjson before = W;
	CHECK_FALSE (shapeedit::DragControl (W, 1, 0.05, 0.7, 0.2));
	CHECK (W == before);
	// where it is drawn: the trailing edge at 70 % of the span
	double x, zle, c, y;
	REQUIRE (shapeedit::SpanStation (W, 0.7, x, zle, c, y));
	CHECK_THAT (x, WithinAbs (0.7 * 4.5, 1e-9));
	CHECK_THAT (c, WithinAbs (5.0 + (1.6 - 5.0) * 0.7, 1e-9));
}

TEST_CASE ("[r19] a revolution profile point moves", "[shapeops19]")
{
	// a drawn curve: a point to (z 1.2, r 0.8); its z kept between its neighbours; the first stays at z = 0
	sjson R{ { "profile", "curve" }, { "points", sjson::array ({ sjson::array ({ 1.0, 0.0 }), sjson::array ({ 0.9, 1.0 }), sjson::array ({ 0.5, 2.0 }) }) } };
	REQUIRE (shapeedit::ProfilePoints (R).size () == 3);
	REQUIRE (shapeedit::MoveProfilePoint (R, 1, 1.2, 0.8));
	CHECK_THAT (R["points"][1][0].get<double> (), WithinAbs (0.8, 1e-9));
	CHECK_THAT (R["points"][1][1].get<double> (), WithinAbs (1.2, 1e-9));
	REQUIRE (shapeedit::MoveProfilePoint (R, 1, 5.0, 0.8));
	CHECK (R["points"][1][1].get<double> () < 2.0);
	REQUIRE (shapeedit::MoveProfilePoint (R, 0, 0.7, 1.1));
	CHECK (R["points"][0][1].get<double> () == 0.0);
	CHECK_THAT (R["points"][0][0].get<double> (), WithinAbs (1.1, 1e-9));
	// a cone: its top to (3.5, 0.4) - length 3.5, top diameter 0.8; its base's radius 1.2 - diameter 2.4
	sjson C{ { "profile", "cone" }, { "diameter", 2.0 }, { "top", 0.6 }, { "length", 3.0 } };
	auto pp = shapeedit::ProfilePoints (C);
	REQUIRE (pp.size () == 2);
	CHECK_THAT (pp[1][0], WithinAbs (3.0, 1e-9));
	CHECK_THAT (pp[1][1], WithinAbs (0.3, 1e-9));
	REQUIRE (shapeedit::MoveProfilePoint (C, 1, 3.5, 0.4));
	CHECK_THAT (C["length"].get<double> (), WithinAbs (3.5, 1e-9));
	CHECK_THAT (C["top"].get<double> (), WithinAbs (0.8, 1e-9));
	REQUIRE (shapeedit::MoveProfilePoint (C, 0, 9.0, 1.2));
	CHECK_THAT (C["diameter"].get<double> (), WithinAbs (2.4, 1e-9));
	// a two-cone's break
	sjson T{ { "profile", "twocone" }, { "diameter", 2.0 }, { "top", 0.0 }, { "length", 4.0 }, { "break", sjson::array ({ 0.6, 0.4 }) } };
	REQUIRE (shapeedit::ProfilePoints (T).size () == 3);
	REQUIRE (shapeedit::MoveProfilePoint (T, 2, 2.0, 0.8));
	CHECK_THAT (T["break"][1].get<double> (), WithinAbs (0.5, 1e-4));
	CHECK_THAT (T["break"][0].get<double> (), WithinAbs (0.8, 1e-4));
	sjson c;
	CHECK (shapegen::Canonical ("revolution", T, c));
}

TEST_CASE ("[r19] a fairing's and a plate's sizes, a wing's airfoil", "[shapeops19]")
{
	sjson F{ { "diameter", 3.0 }, { "cylinder", 4.0 }, { "nose", 4.0 } };
	REQUIRE (shapeedit::SetFairing (F, 5.5, 3.0));
	CHECK (F["cylinder"].get<double> () == 5.5);
	CHECK (F["nose"].get<double> () == 3.0);
	REQUIRE (shapeedit::SetFairing (F, 0.0, 0.0)); // (the generator's least: 10 cm, 20 cm)
	CHECK (F["cylinder"].get<double> () >= 0.1);
	CHECK (F["nose"].get<double> () >= 0.2);
	sjson P{ { "size", sjson::array ({ 1.0, 0.05, 2.0 }) } };
	REQUIRE (shapeedit::SetPlateSize (P, 1.5, 0.1, 3.0));
	CHECK (P["size"][0].get<double> () == 1.5);
	CHECK (P["size"][1].get<double> () == 0.1);
	CHECK (P["size"][2].get<double> () == 3.0);
	// a symmetric 10 % airfoil on a 2 m chord: 20 cm thick, its leading edge at 0, its trailing edge at 2 m
	sjson W = Wing ();
	auto a = shapeedit::Airfoil (W, 2.0);
	REQUIRE (a.size () > 20);
	double y0 = 1e9, y1 = -1e9, x0 = 1e9, x1 = -1e9;
	for (const auto &q : a) y0 = std::min (y0, q[1]), y1 = std::max (y1, q[1]), x0 = std::min (x0, q[0]), x1 = std::max (x1, q[0]);
	CHECK_THAT (y1 - y0, WithinAbs (0.2, 0.01));
	CHECK_THAT (x0, WithinAbs (0.0, 1e-9));
	CHECK_THAT (x1, WithinAbs (2.0, 1e-9));
	REQUIRE (shapeedit::SetThickness (W, 0.15));
	CHECK (W["thickness"].get<double> () == 0.15);
}

TEST_CASE ("[r19] a neighbour's edit through Apply's route keeps a split section on the skin", "[shapeops19]")
{
	sjson S = PtsLoft ({ 0, 3, 6, 9 }, { 1.5, 1.55, 1.5, 1.4 }, { 1.2, 1.25, 1.2, 1.1 });
	REQUIRE (shapeedit::AddSection (S, 1, true));
	const sjson committed = S; // (the parameters as applied)
	// a neighbour's station moved by an op (its own Touched), then Apply's Touched against the committed parameters
	sjson Q = S;
	REQUIRE (shapeedit::MoveStation (Q, 3, 6.5));
	shapeedit::Touched (committed, Q);
	CHECK (Q["sections"][2].value ("onSkin", false));
	// a neighbour's point dragged
	sjson Q2 = S;
	REQUIRE (shapeedit::MovePoint (Q2, 1, 5, PX (Q2, 1, 5) + 0.15, PY (Q2, 1, 5) + 0.1, 0));
	shapeedit::Touched (committed, Q2);
	CHECK (Q2["sections"][2].value ("onSkin", false));
	// and still on the skin there
	sjson c, ref;
	REQUIRE (shapegen::Canonical ("loft", Q2, c));
	REQUIRE (shapegen::LoftSectionAt (c, 4.5, ref));
	for (int k = 0; k < NP (Q2, 2); k++) CHECK_THAT (PY (Q2, 2, k), WithinAbs (ref["points"][k]["y"].get<double> (), 0.001));
	// its own edit through the same route: a knot
	sjson Q3 = S;
	REQUIRE (shapeedit::MovePoint (Q3, 2, 4, PX (Q3, 2, 4) + 0.05, PY (Q3, 2, 4), 0));
	shapeedit::Touched (committed, Q3);
	CHECK_FALSE (Q3["sections"][2].contains ("onSkin"));
}

// [4.3 fix1] grips snap in their own units; a control surface dragged out of the trailing edge

TEST_CASE ("[r19] the other kinds' grips snap in their own units", "[shapeops19]")
{
	using shapeedit::GripMove;
	// a stock wing (tip chord 1.6 m, 10 %): its thickness grip up by 23 % - 12 % of the chord (the metre grid made it 22.5 %)
	sjson W = sjson{ { "rootChord", 5.0 }, { "panels", sjson::array ({ { { "span", 4.5 }, { "tipChord", 1.6 }, { "sweep", 35 }, { "dihedral", 3 } } }) }, { "thickness", 0.10 },
		{ "controls", sjson::array ({ { { "from", 0.2 }, { "to", 0.85 }, { "chord", 0.25 } } }) } };
	double yt = 0, xt = 0;
	for (const auto &v : shapeedit::Airfoil (W, 1.6)) if (v[1] > yt) yt = v[1], xt = v[0];
	GripMove m;
	m.grip = shapeedit::KG_THICK, m.sec = 0, m.g0 = { xt, yt, 0 }, m.g1 = { xt, yt * 1.23, 0 };
	sjson T = W;
	REQUIRE (shapeedit::DragGrip (T, "panel", m));
	CHECK_THAT (T["thickness"].get<double> (), WithinAbs (0.12, 1e-9));
	m.snap = false;
	T = W;
	REQUIRE (shapeedit::DragGrip (T, "panel", m));
	CHECK_THAT (T["thickness"].get<double> (), WithinAbs (0.123, 1e-3));
	// dihedral by 0.5 deg: a tip raised for 5.3 deg - 5.5
	auto st = shapeedit::PanelStations (W);
	GripMove d;
	d.grip = shapeedit::KG_DIHEDRAL, d.idx = 0, d.g0 = { st[1].x, st[1].y, st[1].zle };
	d.g1 = { st[1].x, 4.5 * std::tan (5.3 * 3.14159265358979 / 180), st[1].zle };
	T = W;
	REQUIRE (shapeedit::DragGrip (T, "panel", d));
	CHECK_THAT (T["panels"][0]["dihedral"].get<double> (), WithinAbs (5.5, 1e-9));
	// a control surface's depth by 1 %: dragged to 30.4 % - 30 %
	double x, zle, c, y;
	REQUIRE (shapeedit::SpanStation (W, 0.525, x, zle, c, y));
	GripMove cd;
	cd.grip = shapeedit::KG_CTRL_DEPTH, cd.idx = 0, cd.g0 = { x, y, zle - c * 0.75 }, cd.g1 = { x, y, zle - c * (1 - 0.304) };
	T = W;
	REQUIRE (shapeedit::DragGrip (T, "panel", cd));
	CHECK_THAT (T["controls"][0]["chord"].get<double> (), WithinAbs (0.30, 1e-9));
	// a 0.1 m deck plate: its corner in Side up to 0.123 m - 0.12 m (the metre grid made it 0.2 m); its length by 0.1 m
	// ([4.4] the length snapped, not the corner: 2.08 m - 2.1 m)
	sjson P{ { "size", sjson::array ({ 1.0, 0.1, 2.0 }) } };
	GripMove pm;
	pm.grip = shapeedit::KG_PLATE, pm.idx = 0, pm.g0 = { 0, 0.1, 1.0 }, pm.g1 = { 0, 0.123, 1.04 };
	REQUIRE (shapeedit::DragGrip (P, "plate", pm));
	CHECK_THAT (P["size"][1].get<double> (), WithinAbs (0.12, 1e-9));
	CHECK_THAT (P["size"][2].get<double> (), WithinAbs (2.1, 1e-9));
	// a revolution's top by the metre grid: moved 0.26 m - 0.3 m
	sjson C{ { "profile", "cone" }, { "diameter", 2.0 }, { "top", 0.6 }, { "length", 3.0 } };
	GripMove rm;
	rm.grip = shapeedit::KG_PROFILE, rm.idx = 1, rm.g0 = { 0, 0.3, 3.0 }, rm.g1 = { 0, 0.3, 3.26 };
	REQUIRE (shapeedit::DragGrip (C, "revolution", rm));
	CHECK_THAT (C["length"].get<double> (), WithinAbs (3.3, 1e-9));
}

TEST_CASE ("[r19] a control surface dragged out of the trailing edge", "[shapeops19]")
{
	sjson W = sjson{ { "rootChord", 5.0 }, { "panels", sjson::array ({ { { "span", 4.5 }, { "tipChord", 1.6 }, { "sweep", 35 } } }) }, { "thickness", 0.10 },
		{ "controls", sjson::array ({ { { "from", 0.2 }, { "to", 0.85 }, { "chord", 0.25 } } }) } };
	// the op: a second surface inboard of the first; one that would meet it is refused
	sjson A = W;
	REQUIRE (shapeedit::AddControl (A, 0.15, 0.02, 0.3));
	REQUIRE (A["controls"].size () == 2);
	CHECK (A["controls"][1]["from"].get<double> () == 0.02);
	CHECK (A["controls"][1]["to"].get<double> () == 0.15);
	CHECK (A["controls"][1]["chord"].get<double> () == 0.3);
	sjson B = W;
	CHECK_FALSE (shapeedit::AddControl (B, 0.1, 0.5, 0.3));
	CHECK (B == W);
	// the grip: pressed on the trailing edge at 2 % of the span, dragged out along it to 16 % and 30 % of the chord in
	double x0, z0, c0, y0, x1, z1, c1, y1;
	REQUIRE (shapeedit::SpanStation (W, 0.02, x0, z0, c0, y0));
	REQUIRE (shapeedit::SpanStation (W, 0.16, x1, z1, c1, y1));
	shapeedit::GripMove m;
	m.grip = shapeedit::KG_CTRL_NEW, m.g0 = { x0, y0, z0 - c0 }, m.g1 = { x1, y1, z1 - c1 + 0.303 * c1 };
	sjson G = W;
	REQUIRE (shapeedit::DragGrip (G, "panel", m));
	REQUIRE (G["controls"].size () == 2);
	CHECK_THAT (G["controls"][1]["from"].get<double> (), WithinAbs (0.02, 0.011));
	CHECK_THAT (G["controls"][1]["to"].get<double> (), WithinAbs (0.16, 0.011));
	CHECK_THAT (G["controls"][1]["chord"].get<double> (), WithinAbs (0.30, 0.011));
}

// [4.4] a plate's size snaps by 0.1 m (its corner moved half that); reference images

TEST_CASE ("[r19] a plate's width and length snap to 0.1 m, not their corner", "[shapeops19]")
{
	sjson P{ { "size", sjson::array ({ 1.0, 0.1, 2.0 }) } };
	shapeedit::GripMove m;
	m.grip = shapeedit::KG_PLATE, m.idx = 1, m.g0 = { 0.5, 0.1, 1.0 }, m.g1 = { 0.55, 0.1, 1.04 }; // (Top: its corner)
	REQUIRE (shapeedit::DragGrip (P, "plate", m));
	CHECK_THAT (P["size"][0].get<double> (), WithinAbs (1.1, 1e-9)); // (the corner's 5 cm: 10 cm of width)
	CHECK_THAT (P["size"][2].get<double> (), WithinAbs (2.1, 1e-9));
}

namespace {
	namespace fs = std::filesystem;
	// a PNG's signature and header (and its end): enough for a header's check
	void WritePngHeader (const fs::path &p, uint32_t w, uint32_t h)
	{
		std::ofstream o (p, std::ios::binary);
		const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
		o.write ((const char *)sig, 8);
		auto u32 = [&](uint32_t v) { unsigned char b[4] = { (unsigned char)(v >> 24), (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v }; o.write ((const char *)b, 4); };
		u32 (13); o.write ("IHDR", 4); u32 (w); u32 (h);
		const unsigned char rest[5] = { 8, 2, 0, 0, 0 };
		o.write ((const char *)rest, 5);
		u32 (0); // (its CRC: not checked by the header's reader)
		u32 (0); o.write ("IEND", 4); u32 (0xAE426082);
	}
}

TEST_CASE ("[r19] bad reference images are refused with a note", "[refimg19]")
{
	fs::path dir = fs::temp_directory_path () / "creator_refimg19";
	fs::remove_all (dir);
	fs::create_directories (dir);
	std::string note;
	// a missing file
	CHECK_FALSE (refimg::Load ((dir / "nothere.png").string (), note));
	CHECK_FALSE (note.empty ());
	// a text file named .png
	{ std::ofstream o (dir / "text.png"); o << "not an image at all\n"; }
	note.clear ();
	CHECK_FALSE (refimg::Load ((dir / "text.png").string (), note));
	CHECK_FALSE (note.empty ());
	// a 20000 x 20000 PNG
	WritePngHeader (dir / "huge.png", 20000, 20000);
	note.clear ();
	CHECK_FALSE (refimg::Load ((dir / "huge.png").string (), note));
	CHECK (note.find ("8192") != std::string::npos);
	// a path with a space and an e-acute: loads
	fs::path odd = dir / "my drawings \xc3\xa9t\xc3\xa9";
	fs::create_directories (odd);
	WritePngHeader (odd / "side view.png", 1200, 400);
	note.clear ();
	CHECK (refimg::Load ((odd / "side view.png").string (), note));
	std::string kind;
	int w = 0, h = 0;
	REQUIRE (refimg::Header ((odd / "side view.png").string (), kind, w, h, note));
	CHECK (kind == "png");
	CHECK (w == 1200);
	CHECK (h == 400);
	// the test drawing (Tests/Creator/ref_dg_side.png) reads as a PNG
	REQUIRE (refimg::Header (std::string (SOURCE_DIR) + "/Tests/Creator/ref_dg_side.png", kind, w, h, note));
	CHECK (w > 100);
	fs::remove_all (dir);
}

TEST_CASE ("[r19] calibrate: two points 100 px apart, 10 m -> 0.1 m per px", "[refimg19]")
{
	refimg::json e = refimg::json::object ();
	REQUIRE (refimg::Calibrate (e, ImVec2 (40, 50), ImVec2 (100, 130), 10.0)); // (60, 80: 100 px)
	CHECK_THAT (refimg::MetresPerPixel (e), WithinAbs (0.1, 1e-9));
	CHECK_FALSE (refimg::Calibrate (e, ImVec2 (1, 1), ImVec2 (1, 1), 10.0));
	CHECK_FALSE (refimg::Calibrate (e, ImVec2 (0, 0), ImVec2 (100, 0), 0.0));
	CHECK_THAT (refimg::MetresPerPixel (e), WithinAbs (0.1, 1e-9)); // (as it was)
}

TEST_CASE ("[r19] reference images copied into the ship's folder, their paths made its own", "[refimg19]")
{
	fs::path dir = fs::temp_directory_path () / "creator_refimg19_ship";
	fs::remove_all (dir);
	fs::create_directories (dir / "src");
	WritePngHeader (dir / "src" / "drawing.PNG", 800, 300);
	refimg::json extra = refimg::json::object ();
	std::string note;
	// no reference images: nothing done, the key not made
	CHECK (refimg::CopyIntoShip (extra, (dir / "Ship").string (), note));
	CHECK (extra.empty ());
	extra["creator"]["refImages"]["side"] = refimg::json{ { "file", (dir / "src" / "drawing.PNG").string () }, { "opacity", 0.5 } };
	REQUIRE (refimg::CopyIntoShip (extra, (dir / "Ship").string (), note));
	CHECK (extra["creator"]["refImages"]["side"]["file"] == "ref/side.png");
	CHECK (fs::exists (dir / "Ship" / "ref" / "side.png"));
	CHECK (refimg::Resolve ("ref/side.png", (dir / "Ship").string ()) == (dir / "Ship" / "ref" / "side.png").string ());
	// again: already there, unchanged
	refimg::json again = extra;
	REQUIRE (refimg::CopyIntoShip (again, (dir / "Ship").string (), note));
	CHECK (again == extra);
	// a missing one: a note, its entry kept
	extra["creator"]["refImages"]["top"] = refimg::json{ { "file", (dir / "src" / "gone.png").string () } };
	note.clear ();
	CHECK_FALSE (refimg::CopyIntoShip (extra, (dir / "Ship").string (), note));
	CHECK (note.find ("gone.png") != std::string::npos);
	CHECK (extra["creator"]["refImages"].contains ("top"));
	fs::remove_all (dir);
}
