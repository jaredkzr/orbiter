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
