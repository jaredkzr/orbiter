// Vessel definitions (Src/Orbiter/VesselDef): parse, validate, write, without
// Orbiter. The schema: Doc/VesselDef.md.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "VesselDef.h"
#include "VesselDefLogic.h"
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace vdef;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::ContainsSubstring;

static const char *MINIMAL = R"({
  // a comment: allowed on read, dropped on write
  "format": 1,
  "class": "Kestrel",
  "meta": {"title": "Kestrel", "tags": ["test"], "colourScheme": "red"},
  "size": 3.5,
  "parts": [ {"id": "core", "mesh": "ShuttlePB", "pos": [0, 0, 0], "mass": 500, "inertia": [2.28, 2.31, 0.79]} ],
  "tanks": [ {"id": "main", "capacity": 750} ],
  "thrusters": [
    {"id": "main", "pos": [0, 0, -4.35], "dir": [0, 0, 1], "thrust": 30000, "isp": 50000, "tank": "main",
     "exhausts": [ {"length": 8, "width": 1, "pos": [0, 0.3, -4.35], "dir": [0, 0, -1]} ],
     "plume": {"type": "methalox"}},
    {"id": "hover", "pos": [0, -1.5, 0], "dir": [0, 1, 0], "thrust": 15000, "isp": 50000, "tank": "main"}
  ],
  "groups": {"main": ["main"], "hover": ["hover"]},
  "gear": {"sets": [ {"id": "skids", "points": [
    {"pos": [0, -1.5, 2], "stiffness": 2e4, "damping": 1e3, "mu": 1.6, "muLng": 1},
    {"pos": [-1, -1.5, -1.5], "stiffness": 2e4, "damping": 1e3, "mu": 3, "muLng": 1},
    {"pos": [1, -1.5, -1.5], "stiffness": 2e4, "damping": 1e3, "mu": 3, "muLng": 1} ]} ]},
  "docks": [ {"id": "top", "pos": [0, 1.3, -1], "dir": [0, 1, 0], "rot": [0, 0, -1]} ],
  "futureSection": {"anything": [1, 2, 3]}
})";

static bool HasPath (const std::vector<Finding> &f, Finding::Level lvl, const std::string &path)
{
	for (const auto &x : f) if (x.level == lvl && x.path == path) return true;
	return false;
}

TEST_CASE("A definition parses and validates", "[VesselDef]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(MINIMAL, d, f));
	CHECK(d.className == "Kestrel");
	CHECK(d.parts.size() == 1);
	CHECK(d.thrusters.size() == 2);
	CHECK(d.thrusters[0].exhausts.size() == 1);
	CHECK(d.groups.main == std::vector<std::string>{"main"});
	CHECK(d.gear.sets[0].points.size() == 3);
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
	CHECK(HasPath(f, Finding::WARNING, "futureSection")); // unknown: kept, flagged
}

TEST_CASE("Writing is canonical and keeps unknown keys", "[VesselDef]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(MINIMAL, d, f));
	std::string a = Write(d);
	CHECK_THAT(a, ContainsSubstring("\"colourScheme\": \"red\""));   // in meta
	CHECK_THAT(a, ContainsSubstring("\"plume\": {"));                 // in a thruster
	CHECK_THAT(a, ContainsSubstring("\"futureSection\": {"));         // top level
	CHECK_THAT(a, ContainsSubstring("\"pos\": [0.0, 0.0, -4.35]"));   // short arrays on one line
	CHECK(a.find("//") == std::string::npos);                         // comments dropped

	// write(parse(write(x))) == write(x)
	VesselDef d2;
	REQUIRE(Parse(a, d2, f));
	CHECK(Write(d2) == a);
	CHECK(Hash(d2) == Hash(d));

	// schema order: format, class, meta, size, parts, tanks, thrusters, ...
	CHECK(a.find("\"format\"") < a.find("\"class\""));
	CHECK(a.find("\"parts\"") < a.find("\"tanks\""));
	CHECK(a.find("\"tanks\"") < a.find("\"thrusters\""));
	CHECK(a.find("\"docks\"") < a.find("\"futureSection\""));

	// a change changes the hash
	d2.tanks[0].capacity = 751;
	CHECK(Hash(d2) != Hash(d));
}

TEST_CASE("Findings name the element", "[VesselDef]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(MINIMAL, d, f));
	d.thrusters[1].tank = "nosuch";
	d.thrusters.push_back(d.thrusters[0]);          // duplicate id "main"
	d.groups.rcs["pitchup"] = {"ghost"};
	d.docks[0].rot = {0, 1, 0};                     // parallel to dir
	d.gear.sets[0].points.resize(2);
	f.clear();
	Validate(d, f);
	CHECK(HasPath(f, Finding::ERROR, "thrusters/hover/tank"));
	CHECK(HasPath(f, Finding::ERROR, "thrusters/main"));
	CHECK(HasPath(f, Finding::ERROR, "groups/rcs/pitchup"));
	CHECK(HasPath(f, Finding::ERROR, "docks/top"));
	CHECK(HasPath(f, Finding::ERROR, "gear/sets/skids/points"));
}

TEST_CASE("Bad files fail with a reason", "[VesselDef]")
{
	VesselDef d;
	std::vector<Finding> f;
	CHECK_FALSE(Parse("{ \"format\": 1, \"class\": ", d, f));
	REQUIRE(!f.empty());
	CHECK_THAT(f.back().message, ContainsSubstring("JSON syntax"));

	f.clear();
	CHECK_FALSE(Parse(R"({"format": 2, "class": "X"})", d, f));
	CHECK(HasPath(f, Finding::ERROR, "format"));

	f.clear();
	CHECK_FALSE(Parse(R"({"format": 1, "class": "X", "parts": [{"id": "a", "mass": "heavy"}]})", d, f));
	CHECK(HasPath(f, Finding::ERROR, "parts/a/mass"));

	f.clear();
	CHECK_FALSE(Parse(R"({"format": 1, "class": "X", "thrusters": [{"id": "t", "pos": [0, 0], "dir": [0, 0, 1], "thrust": 1, "isp": 1}]})", d, f));
	CHECK(HasPath(f, Finding::ERROR, "thrusters/t/pos"));

	// a part tree needs one root
	f.clear();
	REQUIRE(Parse(R"({"format": 1, "class": "X", "parts": [{"id": "a", "parent": "b", "mass": 1}, {"id": "b", "parent": "a", "mass": 1}]})", d, f));
	Validate(d, f);
	CHECK(HasPath(f, Finding::ERROR, "parts"));
}

TEST_CASE("Mass properties come from the parts", "[VesselDef]")
{
	VesselDef d;
	Part a; a.id = "a"; a.mass = 1000; a.pos = {0, 0, 2}; a.inertia = Vec3{1, 2, 3};
	Part b; b.id = "b"; b.parent = "a"; b.mass = 3000; b.pos = {0, 0, -2}; b.inertia = Vec3{4, 5, 6};
	d.parts = {a, b};
	MassProps m = ComputeMassProps(d);
	CHECK_THAT(m.mass, WithinAbs(4000, 1e-9));
	CHECK_THAT(m.cg[2], WithinAbs(-1.0, 1e-12));      // (1000*2 - 3000*2) / 4000
	// about the CG: a is 3 m off, b 1 m off, along z
	CHECK_THAT(m.pmi[0], WithinAbs((1000*(1+9.0) + 3000*(4+1.0)) / 4000, 1e-12));
	CHECK_THAT(m.pmi[1], WithinAbs((1000*(2+9.0) + 3000*(5+1.0)) / 4000, 1e-12));
	CHECK_THAT(m.pmi[2], WithinAbs((1000*3.0 + 3000*6.0) / 4000, 1e-12));
	// a part's own cg, not its mesh position
	d.parts[1].cg = Vec3{0, 0, 0};
	m = ComputeMassProps(d);
	CHECK_THAT(m.cg[2], WithinAbs(0.5, 1e-12));
}

TEST_CASE("The shipped definitions are valid and canonical", "[VesselDef]")
{
	namespace fs = std::filesystem;
	fs::path dir = fs::path(SOURCE_DIR) / "Vessels";
	int n = 0;
	if (fs::exists(dir)) for (const auto &e : fs::directory_iterator(dir)) {
		fs::path p = e.path() / "vessel.def";
		if (!fs::exists(p)) continue;
		n++;
		INFO(p.string());
		VesselDef d;
		std::vector<Finding> f;
		REQUIRE(ParseFile(p.string(), d, f));
		Validate(d, f);
		for (const auto &x : f) INFO(ToString(x));
		CHECK_FALSE(HasErrors(f));
		CHECK(d.className == e.path().filename().string());
		// as the writer writes it
		std::ifstream in(p, std::ios::binary);
		std::stringstream ss; ss << in.rdbuf();
		CHECK(Write(d) == ss.str());
	}
	INFO(n << " definitions");
	SUCCEED();
}

TEST_CASE("Airfoil models are checked", "[VesselDef]")
{
	const char *base = R"({"format": 1, "class": "X", "parts": [{"id": "a", "mass": 1, "inertia": [1, 1, 1]}],
	  "aero": {"airfoils": [
	    {"id": "wing", "orientation": "vertical", "ref": [0, 0, 0], "chord": 2, "area": 2, "aspect": 2.5,
	     "model": {"type": "table", "aoaDeg": [-180, 0, 180], "cl": [0, 0.1, 0], "cm": [0, 0, 0], "cd": [0.03, 0.03, 0.03]}},
	    {"id": "machw", "orientation": "vertical", "ref": [0, 0, 0], "chord": 2, "area": 2, "aspect": 2.5,
	     "model": {"type": "table", "aoaDeg": [-180, 180], "mach": [0.5, 2], "cl": [[0, 0], [0, 0]], "cm": [[0, 0], [0, 0]], "cd": [[0, 0], [0, 1]]}},
	    {"id": "fin", "orientation": "horizontal", "ref": [0, 0, -4], "chord": 5, "area": 15, "aspect": 1.5,
	     "model": {"type": "flatplate", "stallDeg": 12, "wave": false}},
	    {"id": "bad", "orientation": "vertical", "ref": [0, 0, 0], "chord": 2, "area": 2, "aspect": 2.5,
	     "model": {"type": "table", "aoaDeg": [0, 0], "cl": [0], "cm": [0, 0], "cd": [0, 0]}},
	    {"id": "old", "orientation": "vertical", "ref": [0, 0, 0], "chord": 2, "area": 2, "aspect": 2.5,
	     "model": {"type": "callback", "captured": false}} ]}})";
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(base, d, f));
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasPath(f, Finding::ERROR, "aero/airfoils/wing/model/cl"));
	CHECK_FALSE(HasPath(f, Finding::ERROR, "aero/airfoils/machw/model/cd"));
	CHECK(HasPath(f, Finding::ERROR, "aero/airfoils/bad/model/aoaDeg"));
	CHECK(HasPath(f, Finding::ERROR, "aero/airfoils/bad/model/cl"));
	CHECK(HasPath(f, Finding::WARNING, "aero/airfoils/old/model"));
	// the model is kept as written
	CHECK_THAT(Write(d), ContainsSubstring("\"stallDeg\": 12"));
}

TEST_CASE("The logic block is checked", "[VesselDef][Logic]")
{
	const char *good = R"({"format": 1, "class": "X", "parts": [{"id": "a", "mass": 1, "inertia": [1, 1, 1]}],
	  "aero": {"airfoils": [ {"id": "wing", "orientation": "vertical", "ref": [0, 0, 0], "chord": 2, "area": 2, "aspect": 2.5,
	     "model": {"type": "lua", "fn": "vlift"}} ]},
	  "logic": {"script": "logic.lua", "hooks": ["prestep", "drawhud", "savestate"],
	            "state": [ {"id": "mode", "type": "int", "default": 2}, {"id": "on", "type": "bool", "default": true},
	                       {"id": "label", "type": "string", "default": "x y"}, {"id": "t", "saved": false} ]}})";
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(good, d, f));
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
	Logic lg;
	REQUIRE(ParseLogic(d, lg, f));
	CHECK(lg.present);
	CHECK(lg.script == "logic.lua");
	CHECK(lg.hooks[HOOK_PRESTEP]);
	CHECK(lg.hooks[HOOK_DRAWHUD]);
	CHECK_FALSE(lg.hooks[HOOK_POSTSTEP]);
	REQUIRE(lg.state.size() == 4);
	CHECK(lg.state[0].type == LogicState::INT);
	CHECK(lg.state[0].num == 2);
	CHECK(lg.state[1].num == 1);
	CHECK(lg.state[2].str == "x y");
	CHECK(lg.state[3].type == LogicState::NUMBER);
	CHECK_FALSE(lg.state[3].saved);
	// STATE line values
	CHECK(LogicStateValueText(lg.state[0], 2, "") == "2");
	CHECK(LogicStateValueText(lg.state[1], 0, "") == "0");
	CHECK(LogicStateValueText(lg.state[2], 0, "a b") == "a b");
	CHECK(LogicStateValueText(lg.state[3], 0.1, "") == "0.10000000000000001");
	// the block is kept as written
	CHECK_THAT(Write(d), ContainsSubstring("\"hooks\": [\"prestep\", \"drawhud\", \"savestate\"]"));

	const char *bad = R"({"format": 1, "class": "X", "parts": [{"id": "a", "mass": 1, "inertia": [1, 1, 1]}],
	  "aero": {"airfoils": [ {"id": "wing", "orientation": "vertical", "ref": [0, 0, 0], "chord": 2, "area": 2, "aspect": 2.5,
	     "model": {"type": "lua"}} ]},
	  "logic": {"script": "../other/logic.lua", "hooks": ["prestep", "nosuchhook"], "extra": 1,
	            "state": [ {"id": "mode", "type": "int", "default": 2.5}, {"id": "mode"}, {"id": "2x"},
	                       {"id": "s", "type": "string", "default": "a\nb"}, {"id": "q", "type": "quaternion"} ]}})";
	VesselDef b;
	f.clear();
	REQUIRE(Parse(bad, b, f));
	Validate(b, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK(HasPath(f, Finding::ERROR, "logic/script"));
	CHECK(HasPath(f, Finding::ERROR, "logic/hooks"));
	CHECK(HasPath(f, Finding::WARNING, "logic/extra"));
	CHECK(HasPath(f, Finding::ERROR, "logic/state/mode/default"));
	CHECK(HasPath(f, Finding::ERROR, "logic/state/mode"));      // duplicate
	CHECK(HasPath(f, Finding::ERROR, "logic/state/2x/id"));
	CHECK(HasPath(f, Finding::ERROR, "logic/state/s/default"));
	CHECK(HasPath(f, Finding::ERROR, "logic/state/q/type"));
	CHECK(HasPath(f, Finding::ERROR, "aero/airfoils/wing/model/fn"));

	// a "lua" airfoil needs a script; a block without one is state only
	const char *noscript = R"({"format": 1, "class": "X", "parts": [{"id": "a", "mass": 1, "inertia": [1, 1, 1]}],
	  "aero": {"airfoils": [ {"id": "wing", "orientation": "vertical", "ref": [0, 0, 0], "chord": 2, "area": 2, "aspect": 2.5,
	     "model": {"type": "lua", "fn": "vlift"}} ]},
	  "logic": {"state": [ {"id": "mode", "type": "int"} ]}})";
	VesselDef c;
	f.clear();
	REQUIRE(Parse(noscript, c, f));
	Validate(c, f);
	CHECK(HasPath(f, Finding::ERROR, "aero/airfoils/wing/model"));
	CHECK_FALSE(HasPath(f, Finding::ERROR, "logic"));
	Logic lc;
	CHECK(ParseLogic(c, lc, f));
	CHECK(lc.script.empty());
	CHECK(lc.state.size() == 1);
}
