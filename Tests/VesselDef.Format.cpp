// Vessel definitions (Src/Orbiter/VesselDef): parse, validate, write, without
// Orbiter. The schema: Doc/VesselDef.md.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "VesselDef.h"
#include "VesselDefLogic.h"
#include "VesselDefExpr.h"
#include "VesselDefCockpit.h" // [panels]
#include <cmath>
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
	// a part's own cg, not its mesh position (in the part's frame: 2 m ahead of b's origin)
	d.parts[1].cg = Vec3{0, 0, 2};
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

// ---------------------------------------------------------------------
// Stage 2: behaviour as data

static const char *BEHAVIOUR = R"({
  "format": 1, "class": "Gull",
  "parts": [ {"id": "core", "mesh": "DG/deltaglider", "mass": 1000, "inertia": [1, 1, 1]} ],
  "tanks": [ {"id": "main", "capacity": 100} ],
  "thrusters": [ {"id": "m", "pos": [0, 0, -2], "dir": [0, 0, 1], "thrust": 1000, "isp": 3000, "tank": "main"} ],
  "groups": {"main": ["m"], "user": {"ullage": ["m"]}},
  "aero": {"dragElements": [ {"id": "gear", "factor": 0.8, "ref": [0, -1, 0], "channel": "anim:gear"} ]},
  "gear": {"sets": [
    {"id": "wheels", "when": "anim:gear >= 1", "nosewheelSteering": true, "points": [
      {"pos": [0, -2, 2], "stiffness": 1e6, "damping": 1e5}, {"pos": [-1, -2, -1], "stiffness": 1e6, "damping": 1e5},
      {"pos": [1, -2, -1], "stiffness": 1e6, "damping": 1e5}]},
    {"id": "belly", "points": [
      {"pos": [0, -1, 2], "stiffness": 1e6, "damping": 1e5}, {"pos": [-1, -1, -1], "stiffness": 1e6, "damping": 1e5},
      {"pos": [1, -1, -1], "stiffness": 1e6, "damping": 1e5}]} ]},
  "docks": [ {"id": "nose", "pos": [0, 0, 3], "dir": [0, 0, 1], "rot": [0, 1, 0], "requires": "anim:cone >= 1"} ],
  "lights": [ {"id": "nav", "type": "beacon", "pos": [1, 0, 0], "on": "switch:nav"},
              {"id": "glow", "type": "point", "pos": [0, 0, -3], "intensity": "group:main"} ],
  "animations": [
    {"id": "gear", "initial": 1, "start": 1, "duration": 6, "sound": "gear", "legacyKey": "GEAR", "components": [
      {"part": "core", "groups": ["NWheelStrut1", 101], "type": "rotate", "ref": [0, -1, 8.5], "axis": [1, 0, 0], "angle": -95, "range": [0.3, 1]} ]},
    {"id": "cone", "duration": 20, "components": []},
    {"id": "radar", "duration": 4, "loop": true, "components": []} ],
  "switches": [ {"id": "nav", "label": "Navigation lights"}, {"id": "land", "positions": 3, "initial": 2} ],
  "actions": [
    {"id": "gear", "label": "Gear", "key": "G", "do": {"toggle": "gear"}, "enabledWhen": "!contact || anim:gear >= 1", "event": "GEAR"},
    {"id": "lights", "key": ["Ctrl+N", "Shift+Num 0"], "do": [ {"toggle": "switch:nav"}, {"set": "switch:land", "value": 0} ]},
    {"id": "spin", "key": "Alt+R", "do": {"play": "radar"}},
    {"id": "ullage", "do": {"thrusterGroup": "ullage", "level": 1}},
    {"id": "mode", "do": {"set": "state:mode", "value": 2}} ],
  "states": [ {"id": "mode", "type": "int", "initial": 1} ]
})";

TEST_CASE("Channel expressions parse and evaluate", "[VesselDef][Expr]")
{
	std::map<std::string, double> v{{"anim:gear", 0.5}, {"landed", 1}, {"switch:nav", 0}, {"alt", -3}};
	auto eval = [&](const std::string &t) {
		Expr e; std::string err;
		REQUIRE(e.Parse(t, err));
		return e.Eval([&](int i) { return v[e.Channels()[i]]; });
	};
	CHECK(eval("anim:gear") == 0.5);
	CHECK(eval("anim:gear >= 0.5") == 1);
	CHECK(eval("anim:gear > 0.5") == 0);
	CHECK(eval("!landed") == 0);
	CHECK(eval("!landed || anim:gear >= 1") == 0);
	CHECK(eval("landed && (switch:nav == 0)") == 1);
	CHECK(eval("alt < -2.5 && alt != -3.1") == 1);
	CHECK(eval("-alt") == 3);
	CHECK(eval("true && !false") == 1);
	Expr e; std::string err;
	CHECK(e.Parse("", err));
	CHECK(e.Empty());
	CHECK_FALSE(e.Parse("anim:gear >=", err));
	CHECK_FALSE(e.Parse("(landed", err));
	CHECK_FALSE(e.Parse("a = b", err));
	CHECK_THAT(err, ContainsSubstring("a = b"));
	REQUIRE(e.Parse("anim:gear >= 1 && anim:gear >= 0 || landed", err));
	CHECK(e.Channels().size() == 2); // (each channel once)
}

TEST_CASE("Key names", "[VesselDef][Keys]")
{
	Key k; std::string err;
	REQUIRE(ParseKey("G", k, err));
	CHECK((k.code == 0x22 && !k.ctrl && !k.alt && !k.shift));
	REQUIRE(ParseKey("Ctrl+B", k, err));
	CHECK((k.code == 0x30 && k.ctrl));
	CHECK(KeyLabel(k) == "Ctrl+B");
	REQUIRE(ParseKey("shift+num 0", k, err));
	CHECK((k.code == 0x52 && k.shift));
	CHECK(KeyLabel(k) == "Shift+Num 0");
	REQUIRE(ParseKey("Num +", k, err));
	CHECK((k.code == 0x4E && !k.shift));
	REQUIRE(ParseKey("NUMPAD7", k, err));
	CHECK(k.code == 0x47);
	REQUIRE(ParseKey("Alt+Ctrl+F12", k, err));
	CHECK((k.code == 0x58 && k.ctrl && k.alt));
	CHECK(KeyLabel(k) == "Ctrl+Alt+F12");
	// Orbiter's own keys (the default keymap)
	REQUIRE(ParseKey("T", k, err));
	CHECK(std::string(OrbiterKeyFunction(k)) == "IncSimSpeed");
	REQUIRE(ParseKey("Ctrl+Num +", k, err));
	CHECK(std::string(OrbiterKeyFunction(k)) == "IncMainThrust");
	for (const char *s : {"[", "Num *", "Ctrl+Print", "PgDn", "Ctrl+Alt+Down", "Alt+F9", "Num 5"}) {
		INFO(s);
		REQUIRE(ParseKey(s, k, err));
		CHECK(OrbiterKeyFunction(k) != nullptr);
	}
	for (const char *s : {"G", "K", "B", "Ctrl+B", "Ctrl+N", "Ctrl+Y", "Ctrl+L"}) { // (DGDef's)
		INFO(s);
		REQUIRE(ParseKey(s, k, err));
		CHECK(OrbiterKeyFunction(k) == nullptr);
	}
	CHECK_FALSE(ParseKey("Hyper+G", k, err));
	CHECK_FALSE(ParseKey("Banana", k, err));
}

TEST_CASE("Mesh group labels", "[VesselDef][Labels]")
{
	auto l = ReadMeshGroupLabels(std::string(SOURCE_DIR) + "/Src/Vessel/DeltaGlider/Meshes/deltaglider.msh");
	// (as the DG's generated meshres.h: GRP_NWheelStrut1 97, GRP_LUAileron1 30, GRP_NConeDock 51)
	CHECK(l["NWheelStrut1"] == 97);
	CHECK(l["LUAileron1"] == 30);
	CHECK(l["NConeDock"] == 51);
	// the DG's mesh without scramjets: the same groups, the same labels (metadata only)
	auto ns = ReadMeshGroupLabels(std::string(SOURCE_DIR) + "/Src/Vessel/DeltaGlider/Meshes/deltaglider_ns.msh");
	CHECK(ns == l);
	CHECK(ReadMeshGroupLabels("/no/such/file.msh").empty());
}

TEST_CASE("Behaviour parses, validates and writes back", "[VesselDef][Behaviour]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(BEHAVIOUR, d, f));
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
	REQUIRE(d.animations.size() == 3);
	CHECK(*d.animations[0].duration == 6);
	CHECK(d.animations[0].legacyKey == "GEAR");
	CHECK(d.animations[0].components[0].groupLabels == std::vector<std::string>{"NWheelStrut1"});
	CHECK(d.animations[0].components[0].groups == std::vector<int>{101});
	CHECK(d.lights[0].onWhen == "switch:nav");
	CHECK(d.lights[1].intensityChannel == "group:main");
	CHECK(d.docks[0].requires_ == "anim:cone >= 1");
	CHECK(*d.gear.sets[0].nosewheelSteering);
	REQUIRE(d.actions.size() == 5);
	CHECK(d.actions[1].keys.size() == 2);
	CHECK(d.actions[1].effects.size() == 2);
	CHECK(d.actions[3].effects[0].op == "thrusterGroup");
	CHECK(*d.actions[3].effects[0].value == 1);
	CHECK(States(d).size() == 1);
	CHECK(States(d)[0].value == 1);
	CHECK(d.states[0].type == "int");
	// written back: the same definition
	VesselDef d2;
	std::vector<Finding> f2;
	REQUIRE(Parse(Write(d), d2, f2));
	CHECK(Write(d2) == Write(d));
	CHECK_THAT(Write(d), ContainsSubstring("\"on\": \"switch:nav\""));
	CHECK_THAT(Write(d), ContainsSubstring("\"groups\": [101, \"NWheelStrut1\"]"));
	CHECK_THAT(Write(d), ContainsSubstring("\"key\": [\"Ctrl+N\", \"Shift+Num 0\"]"));
	CHECK_THAT(Write(d), ContainsSubstring("\"thrusterGroup\": \"ullage\""));
	CHECK(d2.actions[3].effects[0].value == 1.0);
}

TEST_CASE("Behaviour errors name the element", "[VesselDef][Behaviour]")
{
	std::string t = BEHAVIOUR;
	auto sub = [&](const std::string &a, const std::string &b) { size_t p = t.find(a); REQUIRE(p != std::string::npos); t.replace(p, a.size(), b); };
	sub("\"channel\": \"anim:gear\"", "\"channel\": \"anim:gears\"");
	sub("\"when\": \"anim:gear >= 1\"", "\"when\": \"anim:gear >=\"");
	sub("\"requires\": \"anim:cone >= 1\"", "\"requires\": \"bogus:x\"");
	sub("\"key\": \"Alt+R\"", "\"key\": \"Alt+Banana\"");
	sub("{\"toggle\": \"gear\"}", "{\"toggle\": \"nogear\"}");
	sub("{\"set\": \"switch:land\", \"value\": 0}", "{\"set\": \"switch:noland\", \"value\": 0}");
	sub("\"thrusterGroup\": \"ullage\"", "\"thrusterGroup\": \"nogroup\"");
	sub("\"sound\": \"gear\"", "\"sound\": \"klaxon\"");
	sub("\"positions\": 3, \"initial\": 2", "\"positions\": 3, \"initial\": 5");
	sub("\"key\": \"G\"", "\"key\": \"Ctrl+P\"");
	sub("{\"id\": \"mode\", \"type\": \"int\", \"initial\": 1}", "{\"id\": \"mode\", \"type\": \"int\", \"initial\": 1.5}");
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(t, d, f));
	Validate(d, f);
	CHECK(HasPath(f, Finding::ERROR, "aero/dragElements/gear/channel"));
	CHECK(HasPath(f, Finding::ERROR, "gear/sets/wheels/when"));
	CHECK(HasPath(f, Finding::ERROR, "docks/nose/requires"));
	CHECK(HasPath(f, Finding::ERROR, "actions/spin/key"));
	CHECK(HasPath(f, Finding::ERROR, "actions/gear/do"));
	CHECK(HasPath(f, Finding::ERROR, "actions/lights/do/#1"));
	CHECK(HasPath(f, Finding::ERROR, "actions/ullage/do/thrusterGroup"));
	CHECK(HasPath(f, Finding::ERROR, "animations/gear/sound"));
	CHECK(HasPath(f, Finding::ERROR, "switches/land/initial"));
	CHECK(HasPath(f, Finding::WARNING, "actions/gear/key")); // (Ctrl+P: Orbiter's Pause)
	CHECK(HasPath(f, Finding::ERROR, "states/mode/initial"));
	// an action without "do"
	VesselDef d2;
	std::vector<Finding> f2;
	Parse(R"({"format": 1, "class": "X", "parts": [{"id": "a", "mass": 1}], "actions": [{"id": "x", "key": "G"}]})", d2, f2);
	CHECK(HasPath(f2, Finding::ERROR, "actions/x/do"));
}

TEST_CASE("The logic block is checked", "[VesselDef][Logic]")
{
	const char *good = R"({"format": 1, "class": "X", "parts": [{"id": "a", "mass": 1, "inertia": [1, 1, 1]}],
	  "aero": {"airfoils": [ {"id": "wing", "orientation": "vertical", "ref": [0, 0, 0], "chord": 2, "area": 2, "aspect": 2.5,
	     "model": {"type": "lua", "fn": "vlift"}} ]},
	  "actions": [ {"id": "ap", "key": "Ctrl+A", "do": {"lua": "autopilot"}} ],
	  "logic": {"script": "logic.lua", "hooks": ["prestep", "drawhud", "savestate"]}})";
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
	// the block is kept as written
	CHECK_THAT(Write(d), ContainsSubstring("\"hooks\": [\"prestep\", \"drawhud\", \"savestate\"]"));

	const char *bad = R"({"format": 1, "class": "X", "parts": [{"id": "a", "mass": 1, "inertia": [1, 1, 1]}],
	  "aero": {"airfoils": [ {"id": "wing", "orientation": "vertical", "ref": [0, 0, 0], "chord": 2, "area": 2, "aspect": 2.5,
	     "model": {"type": "lua"}} ]},
	  "actions": [ {"id": "ap", "key": "Ctrl+A", "do": {"lua": "not a name"}} ],
	  "logic": {"script": "../other/logic.lua", "hooks": ["prestep", "nosuchhook"], "extra": 1,
	            "state": [ {"id": "mode", "type": "int"} ]}})";
	VesselDef b;
	f.clear();
	REQUIRE(Parse(bad, b, f));
	Validate(b, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK(HasPath(f, Finding::ERROR, "logic/script"));
	CHECK(HasPath(f, Finding::ERROR, "logic/hooks"));
	CHECK(HasPath(f, Finding::WARNING, "logic/extra"));
	CHECK(HasPath(f, Finding::WARNING, "logic/state")); // (no longer read: the top-level "states")
	CHECK(HasPath(f, Finding::ERROR, "actions/ap/do/lua"));
	CHECK(HasPath(f, Finding::ERROR, "aero/airfoils/wing/model/fn"));

	// a "lua" airfoil and a "lua" action need a script
	const char *noscript = R"({"format": 1, "class": "X", "parts": [{"id": "a", "mass": 1, "inertia": [1, 1, 1]}],
	  "aero": {"airfoils": [ {"id": "wing", "orientation": "vertical", "ref": [0, 0, 0], "chord": 2, "area": 2, "aspect": 2.5,
	     "model": {"type": "lua", "fn": "vlift"}} ]},
	  "actions": [ {"id": "ap", "key": "Ctrl+A", "do": {"lua": "autopilot"}} ],
	  "logic": {}})";
	VesselDef c;
	f.clear();
	REQUIRE(Parse(noscript, c, f));
	Validate(c, f);
	CHECK(HasPath(f, Finding::ERROR, "aero/airfoils/wing/model"));
	CHECK(HasPath(f, Finding::ERROR, "actions/ap/do"));
	CHECK_FALSE(HasPath(f, Finding::ERROR, "logic"));
	Logic lc;
	CHECK(ParseLogic(c, lc, f));
	CHECK(lc.present);
	CHECK(lc.script.empty());
}

// =======================================================================
// [m0] Design 5 groundwork: expression arithmetic and the new channels,
// elements in a part's frame, the editor's keys

namespace {
const char *PARTS_M0 = R"({
  "format": 1, "class": "M0", "size": 3,
  "parts": [
    {"id": "core", "mesh": "ShuttlePB", "mass": 500, "inertia": [1, 1, 1]},
    {"id": "pod_r", "parent": "core", "mesh": "Cyl", "pos": [3, 0, 0], "rot": [0, 0, -90], "scale": 2, "mass": 50, "inertia": [1, 1, 1]},
    {"id": "pod_l", "mirrorOf": "pod_r", "parent": "core"}
  ],
  "tanks": [ {"id": "main", "capacity": 100} ],
  "thrusters": [
    {"id": "r", "part": "pod_r", "pos": [0, 1, 0], "dir": [0, 0, 1], "thrust": 100, "isp": 3000, "tank": "main",
     "exhausts": [ {"length": 1, "width": 0.2, "pos": [0, 1, -1], "dir": [0, 0, -1]} ],
     "light": {"pos": [0, 2, 0]}},
    {"id": "l", "part": "pod_l", "pos": [0, 1, 0], "dir": [1, 0, 0], "thrust": 100, "isp": 3000, "tank": "main"},
    {"id": "plain", "pos": [0, 0, -2], "dir": [0, 0, 1], "thrust": 100, "isp": 3000, "tank": "main"}
  ],
  "docks": [ {"id": "nose", "part": "pod_r", "pos": [0, 0, 1], "dir": [0, 1, 0], "rot": [1, 0, 0]} ],
  "attachments": [ {"id": "hp", "part": "pod_l", "pos": [0, 0.5, 0], "dir": [0, 1, 0], "rot": [0, 0, 1]} ],
  "lights": [ {"id": "tip", "part": "pod_l", "type": "spot", "pos": [0, 1, 0], "dir": [0, 1, 0]} ],
  "aero": { "airfoils": [ {"id": "fin", "part": "pod_r", "orientation": "vertical", "ref": [0, 1, 0], "chord": 1, "area": 1, "aspect": 1,
                           "model": {"type": "flatplate"}} ],
            "dragElements": [ {"id": "d", "part": "pod_r", "factor": 1, "ref": [0, 1, 0]} ] },
  "cockpit": { "camera": {"part": "pod_r", "pos": [0, 0, 0.5], "dir": [0, 1, 0]} }
})";
}

TEST_CASE("Arithmetic in channel expressions", "[VesselDef][Expr][m0]")
{
	std::map<std::string, double> v{{"tank:s2", 0.25}, {"alt", 1000}, {"tank:s2-1", 7}, {"vspeed", -3}};
	auto eval = [&](const std::string &t) {
		Expr e; std::string err;
		INFO(t);
		REQUIRE(e.Parse(t, err));
		return e.Eval([&](int i) { return v[e.Channels()[i]]; });
	};
	CHECK(eval("tank:s2 * 100") == 25);
	CHECK(eval("1 + 2 * 3") == 7);           // (* before +)
	CHECK(eval("(1 + 2) * 3") == 9);
	CHECK(eval("10 - 4 - 3") == 3);          // (left to right)
	CHECK(eval("8 / 4 / 2") == 1);
	CHECK(eval("1 / 0") == 0);               // (division by 0: 0)
	CHECK(eval("-alt + 1") == -999);
	CHECK(eval("2 * -3") == -6);
	CHECK(eval("alt-100") == 900);           // (no ':': the '-' is minus)
	CHECK(eval("tank:s2-1") == 7);           // (after a ':': part of the id, as before)
	CHECK(eval("tank:s2 - 1") == -0.75);
	CHECK(eval("alt / 1000 > 0.5") == 1);    // (comparisons after arithmetic)
	CHECK(eval("tank:s2 * 100 < 30 && alt > 500") == 1);
	CHECK(eval("min(3, alt, 2)") == 2);
	CHECK(eval("max(tank:s2, 0.1)") == 0.25);
	CHECK(eval("abs(vspeed)") == 3);
	CHECK(eval("clamp(alt / 100, 0, 5)") == 5);
	CHECK(eval("clamp(-vspeed - 10, 0, 5)") == 0);
	CHECK(eval("!landed + 1") == 2);         // ('!' binds tighter)
	Expr e; std::string err;
	CHECK_FALSE(e.Parse("clamp(1, 2)", err));
	CHECK_THAT(err, ContainsSubstring("clamp"));
	CHECK_FALSE(e.Parse("abs 3", err));
	CHECK_FALSE(e.Parse("1 +", err));
	CHECK_FALSE(e.Parse("min(1, 2", err));
	REQUIRE(e.Parse("max(alt, alt * 2) + alt", err));
	CHECK(e.Channels().size() == 1);
}

TEST_CASE("The new read-only channels are known", "[VesselDef][Expr][m0]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(PARTS_M0, d, f));
	std::string why;
	for (const char *ch : {"vspeed", "pitch", "bank", "heading", "load", "loadz", "apoapsis", "periapsis", "met", "dv", "part:pod_l", "part:core"}) {
		INFO(ch);
		CHECK(CheckChannel(d, ch, why));
	}
	CHECK_FALSE(CheckChannel(d, "part:wing", why));
	CHECK_THAT(why, ContainsSubstring("no part"));
	CHECK(CheckExpr(d, "periapsis > 140000 && clamp(dv / 1000, 0, 9) > 1", why));
	CHECK_FALSE(CheckExpr(d, "alt-x > 0", why)); // (alt minus x: no channel x)
}

TEST_CASE("Elements in a part's frame", "[VesselDef][m0]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(PARTS_M0, d, f));
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
	// written as given, and read back the same
	std::string text = Write(d);
	CHECK_THAT(text, ContainsSubstring("\"part\": \"pod_r\""));
	VesselDef d2;
	std::vector<Finding> f2;
	REQUIRE(Parse(text, d2, f2));
	CHECK(Write(d2) == text);
	CHECK(d2.thrusters[0].part == "pod_r");
	CHECK(d2.cockpit.cameraPart == "pod_r");

	ElementParts owners;
	VesselDef r = d;
	ResolvePartFrames(r, &owners);
	auto near = [](const Vec3 &a, const Vec3 &b) {
		for (int i = 0; i < 3; i++) if (std::fabs(a[i] - b[i]) > 1e-9) return false;
		return true;
	};
	// pod_r: rot z -90 (its +y is the design frame's +x), scale 2, at [3,0,0]
	CHECK(near(r.thrusters[0].pos, {5, 0, 0}));
	CHECK(near(r.thrusters[0].dir, {0, 0, 1}));
	CHECK(near(*r.thrusters[0].exhausts[0].pos, {5, 0, -2}));
	CHECK(near(*r.thrusters[0].exhausts[0].dir, {0, 0, -1}));
	{
		const json &lp = r.thrusters[0].extra["light"]["pos"];
		CHECK(near({lp[0].get<double>(), lp[1].get<double>(), lp[2].get<double>()}, {7, 0, 0})); // (the engine's light, fx)
	}
	// pod_l: the mirror image: its +y is -x, its +x (turned: -y, mirrored) is -y... as a mirror image
	CHECK(near(r.thrusters[1].pos, {-5, 0, 0}));
	Placement pr = PlacementOf(d, d.parts[1]);
	Vec3 xr = pr.ApplyDir({1, 0, 0});
	CHECK(near(r.thrusters[1].dir, {-xr[0], xr[1], xr[2]})); // (the mirror of pod_r's)
	CHECK(near(r.thrusters[2].pos, {0, 0, -2}));             // (no part: as given)
	CHECK(near(r.docks[0].pos, {3, 0, 2}));
	CHECK(near(r.docks[0].dir, {1, 0, 0}));
	CHECK(near(r.docks[0].rot, pr.ApplyDir({1, 0, 0})));
	CHECK(near(r.attachments[0].pos, {-4, 0, 0}));
	CHECK(near(r.lights[0].pos, {-5, 0, 0}));
	CHECK(near(r.lights[0].dir, {-1, 0, 0}));
	CHECK(near(r.aero.airfoils[0].ref, {5, 0, 0}));
	CHECK(near(r.aero.dragElements[0].ref, {5, 0, 0}));
	CHECK(near(*r.cockpit.cameraPos, {3, 0, 1}));
	CHECK(near(*r.cockpit.cameraDir, {1, 0, 0}));
	// "part" cleared, and recorded
	CHECK(r.thrusters[0].part.empty());
	CHECK(r.cockpit.cameraPart.empty());
	CHECK(owners.thrusters.at("r") == "pod_r");
	CHECK(owners.thrusters.at("l") == "pod_l");
	CHECK(owners.thrusters.count("plain") == 0);
	CHECK(owners.docks.at("nose") == "pod_r");
	CHECK(owners.lights.at("tip") == "pod_l");
	CHECK(owners.camera == "pod_r");
	// Resolved: a copy, the definition kept
	CHECK(near(Resolved(d).thrusters[0].pos, {5, 0, 0}));
	CHECK(d.thrusters[0].part == "pod_r");
	// a part that does not exist
	json j = json::parse(PARTS_M0, nullptr, true, true);
	j["thrusters"][0]["part"] = "wing";
	j["lights"][0]["part"] = "wing";
	VesselDef b;
	f.clear();
	REQUIRE(Parse(j.dump(), b, f));
	Validate(b, f);
	auto has = [&](Finding::Level l, const std::string &p) {
		for (const auto &x : f) if (x.level == l && x.path == p) return true;
		return false;
	};
	CHECK(has(Finding::ERROR, "thrusters/r/part"));
	CHECK(has(Finding::ERROR, "lights/tip/part"));
}

TEST_CASE("The editor's keys are accepted", "[VesselDef][m0]")
{
	json j = json::parse(PARTS_M0, nullptr, true, true);
	j["meta"] = {{"title", "M0"}, {"stageColour", {{"s1", "#ff8800"}}}, {"guide", {{"step", 3}}}};
	j["parts"][1]["kit"] = {{"type", "tank"}, {"size", "2.0x4"}, {"look", "white"}, {"version", 1}, {"edited", {"mass"}}, {"sym", "radial4"}};
	j["parts"][0]["kit"] = {{"shape", "loft"}, {"params", {{"sections", 4}}}, {"edited", json::array()}};
	j["parts"][1]["attach"] = {{"to", "core"}, {"surface", {{"pos", {1, 0, 0}}, {"normal", {1, 0, 0}}}}};
	j["thrusters"][0]["from"] = "pod_r";
	j["docks"][0]["from"] = {"pod_r", "core"};
	j["tanks"][0]["from"] = "core";
	j["aero"]["airfoils"][0]["generated"] = "parts";
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(j.dump(), d, f));
	Validate(d, f);
	for (const auto &x : f) {
		INFO(ToString(x));
		CHECK(x.message.find("unknown key") == std::string::npos);
		CHECK(x.level != Finding::ERROR);
		for (const char *k : {"/kit", "/from", "/surface", "/generated", "stageColour", "guide"}) CHECK(x.path.find(k) == std::string::npos);
	}
	// kept as written
	std::string text = Write(d);
	for (const char *k : {"\"kit\"", "\"from\"", "\"surface\"", "\"generated\": \"parts\"", "\"stageColour\"", "\"guide\""})
		CHECK_THAT(text, ContainsSubstring(k));
	VesselDef d2;
	std::vector<Finding> f2;
	REQUIRE(Parse(text, d2, f2));
	CHECK(Write(d2) == text);

	// their shapes are checked
	j["parts"][1]["kit"] = "tank";
	j["parts"][1]["attach"]["surface"] = {{"pos", {1, 0, 0}}};
	j["thrusters"][0]["from"] = "nowhere";
	j["docks"][0]["from"] = 3;
	j["aero"]["airfoils"][0]["generated"] = "hand";
	VesselDef b;
	f.clear();
	REQUIRE(Parse(j.dump(), b, f));
	Validate(b, f);
	auto has = [&](Finding::Level l, const std::string &p) {
		for (const auto &x : f) if (x.level == l && x.path == p) return true;
		return false;
	};
	CHECK(has(Finding::ERROR, "parts/pod_r/kit"));
	CHECK(has(Finding::ERROR, "parts/pod_r/attach/surface"));
	CHECK(has(Finding::WARNING, "thrusters/r/from"));
	CHECK(has(Finding::ERROR, "docks/nose/from"));
	CHECK(has(Finding::WARNING, "aero/airfoils/fin/generated"));
}

// =======================================================================
// [panels] The cockpit's views and panels (design 5 M9; VesselDefCockpit.h)

static const char *COCKPIT = R"({
  "format": 1, "class": "Panelled",
  "parts": [ {"id": "core", "mesh": "ShuttlePB", "mass": 500, "inertia": [2, 2, 1]},
             {"id": "pod", "mesh": "ShuttlePB", "parent": "core", "pos": [0, 0, 2], "rot": [0, 90, 0], "mass": 100, "inertia": [1, 1, 1]} ],
  "tanks": [ {"id": "s2", "capacity": 750} ],
  "thrusters": [ {"id": "main", "pos": [0, 0, -4], "dir": [0, 0, 1], "thrust": 30000, "isp": 3000, "tank": "s2"} ],
  "groups": {"main": ["main"]},
  "animations": [ {"id": "gear", "duration": 2} ],
  "switches": [ {"id": "stage_arm"}, {"id": "panel_lights"} ],
  "actions": [ {"id": "gear", "key": "G", "do": {"toggle": "gear"}},
               {"id": "kill", "do": {"toggle": "nav:killrot"}} ],
  "cockpit": {
    "views": [ {"id": "pilot", "part": "pod", "pos": [0, 0.6, 1.0], "dir": [0, 0, 1]}, {"id": "aft", "pos": [0, 1, -2], "dir": [0, 0, -1]} ],
    "panels": [ {"id": "main", "title": "Main panel", "size": [1600, 640], "mmPerUnit": 0.5, "below": "pilot", "backlight": "switch:panel_lights",
      "widgets": [
        {"id": "mfd_l", "type": "mfd", "at": [60, 70], "size": 290, "slot": "left"},
        {"id": "ball", "type": "attitude", "at": [502, 77], "size": 276},
        {"id": "s2_prop", "type": "dial", "at": [1070, 80], "size": 100, "label": "S2 PROP", "unit": "%",
         "value": "tank:s2 * 100", "range": [0, 100], "amberBelow": 15, "redBelow": 5},
        {"id": "prop_low", "type": "lamp", "at": [176, 478], "label": "PROP LOW", "colour": "amber", "when": "tank:s2 < 0.1"},
        {"id": "gear_sw", "type": "switch", "at": [1495, 512], "label": "GEAR", "action": "gear", "invert": true},
        {"id": "nav", "type": "button", "at": [775, 520], "label": "KILL ROT", "sets": "nav:killrot", "lit": "nav:killrot", "style": "red",
         "enabledWhen": "switch:stage_arm"},
        {"id": "rcs", "type": "knob", "at": [900, 500], "sets": "rcsmode", "values": [0, 1, 2], "labels": ["OFF", "ROT", "LIN"]},
        {"id": "warn", "type": "warnings", "at": [20, 520], "cells": [{"label": "A", "when": "landed"}, {"label": "B", "when": "met > 10", "colour": "red"}]},
        {"id": "t", "type": "label", "at": [10, 10], "size": 20, "text": "MAIN"} ] },
      {"id": "over", "size": [1600, 300], "above": "pilot", "style": "dark", "widgets": []} ] }
})";

TEST_CASE("Cockpit views and panels read and check", "[VesselDef][panels]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(COCKPIT, d, f));
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
	cockpit::Cockpit c;
	REQUIRE(cockpit::Read(d, c));
	REQUIRE(c.views.size() == 2);
	REQUIRE(c.panels.size() == 2);
	const cockpit::Panel &p = c.panels[0];
	CHECK(p.w == 1600); CHECK(p.h == 640); CHECK(p.mmPerUnit == 0.5);
	CHECK(p.below == "pilot");
	CHECK(c.panels[1].style == "dark");
	const cockpit::Widget *dial = p.Find("s2_prop");
	REQUIRE(dial);
	CHECK(dial->w == 100); CHECK(dial->h == 100);
	CHECK(dial->hi == 100); CHECK(*dial->amberBelow == 15);
	const cockpit::Widget *label = p.Find("t");
	REQUIRE(label);
	CHECK(label->h == 20); CHECK(label->w > 0); // (a label's size is its text height)
	CHECK(p.Find("warn")->cells.size() == 2);
	// the default size of a type, and what a control follows
	CHECK(p.Find("gear_sw")->w == 50);
	CHECK(cockpit::Shows(d, *p.Find("gear_sw")) == "anim:gear");
	CHECK(cockpit::Shows(d, *p.Find("rcs")) == "rcsmode");
	// a view in its part's frame: the pod is turned 90 degrees about y and 2 m forward
	Vec3 pos, dir;
	cockpit::Place(d, c.views[0], pos, dir);
	CHECK_THAT(pos[2], WithinAbs(2.0, 1e-9));
	CHECK_THAT(pos[1], WithinAbs(0.6, 1e-9));
	CHECK_THAT(std::fabs(dir[0]), WithinAbs(1.0, 1e-9));
	// written back as read (the keys live in cockpit's bag)
	VesselDef d2;
	std::vector<Finding> f2;
	REQUIRE(Parse(Write(d), d2, f2));
	CHECK(Write(d2) == Write(d));
	cockpit::Cockpit c2;
	REQUIRE(cockpit::Read(d2, c2));
	CHECK(c2.panels[0].widgets.size() == p.widgets.size());
}

TEST_CASE("The format-1 camera is the first view", "[VesselDef][panels]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(MINIMAL, d, f));
	d.cockpit.cameraPos = Vec3{0, 0.8, 0};
	cockpit::Cockpit c;
	REQUIRE(cockpit::Read(d, c));
	REQUIRE(c.views.size() == 1);
	CHECK(c.views[0].id == "pilot");
	CHECK(c.views[0].pos[1] == 0.8);
	// panels may hang below it
	d.cockpit.extra["panels"] = json::parse(R"([{"id": "p", "size": [400, 200], "below": "pilot", "widgets": []}])");
	f.clear();
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
}

TEST_CASE("Cockpit errors name the widget", "[VesselDef][panels]")
{
	auto check = [](const char *widget, const std::string &path, const char *what, Finding::Level lvl = Finding::ERROR) {
		VesselDef d;
		std::vector<Finding> f;
		REQUIRE(Parse(COCKPIT, d, f));
		json &ws = d.cockpit.extra["panels"][0]["widgets"];
		ws.push_back(json::parse(widget));
		Validate(d, f);
		bool found = false;
		for (const auto &x : f) if (x.level == lvl && x.path == path && x.message.find(what) != std::string::npos) found = true;
		INFO(widget << " -> " << path << ": " << what);
		for (const auto &x : f) INFO(ToString(x));
		CHECK(found);
	};
	const std::string W = "cockpit/panels/main/widgets/";
	check(R"({"id": "x", "type": "dail", "at": [0, 0]})", W + "x/type", "unknown widget type");
	check(R"({"id": "x", "type": "dial", "at": [0, 0], "value": "tank:s3"})", W + "x/value", "no tank");
	check(R"({"id": "x", "type": "dial", "at": [0, 0]})", W + "x/value", "shows nothing yet", Finding::WARNING);
	check(R"({"id": "x", "type": "dial", "at": [1590, 0], "value": "alt"})", W + "x/at", "past the plate", Finding::WARNING);
	check(R"({"id": "x", "type": "switch", "at": [0, 0], "sets": "alt"})", W + "x/sets", "cannot be set");
	check(R"({"id": "x", "type": "switch", "at": [0, 0], "sets": "nav:warp"})", W + "x/sets", "unknown navigation mode");
	check(R"({"id": "x", "type": "switch", "at": [0, 0], "positions": 4, "sets": "switch:stage_arm"})", W + "x/positions", "2 or 3");
	check(R"({"id": "x", "type": "button", "at": [0, 0], "action": "nope"})", W + "x/action", "no action");
	check(R"({"id": "x", "type": "button", "at": [0, 0], "action": "gear", "sets": "switch:stage_arm"})", W + "x", "not both");
	check(R"({"id": "x", "type": "button", "at": [0, 0], "action": "gear", "style": "pink"})", W + "x/style", "unknown style");
	check(R"({"id": "x", "type": "lamp", "at": [0, 0], "when": "landed", "colour": "puce"})", W + "x/colour", "unknown colour");
	check(R"({"id": "x", "type": "mfd", "at": [0, 0], "slot": "left"})", W + "x/slot", "also mfd_l's");
	check(R"({"id": "x", "type": "mfd", "at": [0, 0], "slot": "user11"})", W + "x/slot", "unknown MFD slot");
	check(R"({"id": "gear_sw", "type": "lamp", "at": [0, 0], "when": "landed"})", W + "gear_sw", "a second widget");
	check(R"({"id": "x", "type": "knob", "at": [0, 0], "sets": "rcsmode", "values": [0, 1], "labels": ["A"]})", W + "x/labels", "one label per value");
	check(R"({"id": "x", "type": "lamp", "at": [0, 0], "when": "landed", "blink": 1})", W + "x/blink", "unknown key", Finding::WARNING);
	// panels and views
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(COCKPIT, d, f));
	d.cockpit.extra["panels"][1]["above"] = "nobody";
	d.cockpit.extra["views"][1]["part"] = "wing";
	Validate(d, f);
	CHECK(HasPath(f, Finding::ERROR, "cockpit/panels/over/above"));
	CHECK(HasPath(f, Finding::ERROR, "cockpit/views/aft/part"));
}

TEST_CASE("Navigation modes and the RCS mode are channels", "[VesselDef][panels]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(COCKPIT, d, f));
	std::string why;
	for (const char *ch : {"nav:killrot", "nav:hlevel", "nav:prograde", "nav:retrograde", "nav:normal", "nav:antinormal", "nav:holdalt", "rcsmode"}) {
		INFO(ch);
		CHECK(CheckChannel(d, ch, why));
		CHECK(cockpit::Settable(ch));
	}
	CHECK_FALSE(CheckChannel(d, "nav:hover", why));
	CHECK_FALSE(cockpit::Settable("alt"));
	CHECK(cockpit::NavMode("killrot") == 1);
	CHECK(cockpit::NavMode("holdalt") == 7);
	CHECK(cockpit::MfdSlot("left") == 0);
	CHECK(cockpit::MfdSlot("user10") == 11);
	CHECK(cockpit::MfdSlot("user0") == -1);
	// an action may toggle a navigation mode
	f.clear();
	Validate(d, f);
	CHECK_FALSE(HasPath(f, Finding::ERROR, "actions/kill/do"));
}
