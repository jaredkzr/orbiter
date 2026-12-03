// Vessel definitions: a staged ship's stack and sequence, the staging
// effects and the stack's channels (Src/Orbiter/VesselDefStack), parsed,
// validated and written without Orbiter. Doc/VesselDef.md "Stacks and
// staging". The test rocket is Tests/Stacks/StackRocket.

#include <catch2/catch_test_macros.hpp>
#include "VesselDef.h"
#include "VesselDefExpr.h"
#include "VesselDefStack.h"

using namespace vdef;

static const char *DEF = R"({
  "format": 1, "class": "Kestrel",
  "parts": [ {"id": "core", "mesh": "core", "mass": 500, "inertia": [2, 2, 1]},
             {"id": "petal", "parent": "core", "mesh": "petal", "mass": 50, "inertia": [1, 1, 1]},
             {"id": "bare", "parent": "core", "mass": 5} ],
  "tanks": [ {"id": "main", "capacity": 750} ],
  "thrusters": [ {"id": "main", "pos": [0, 0, -4], "dir": [0, 0, 1], "thrust": 3e5, "isp": 3300, "tank": "main"} ],
  "groups": {"main": ["main"], "user": {"vernier": ["main"]}},
  "docks": [ {"id": "aft", "pos": [0, 0, -5], "dir": [0, 0, -1], "joint": true}, {"id": "nose", "pos": [0, 0, 5]} ],
  "attachments": [ {"id": "stand", "toParent": true, "pos": [0, 0, -5]} ],
  "stack": {
    "members": [ {"id": "s1", "class": "Kestrel/S1"}, {"id": "bl", "class": "Kestrel/B"}, {"id": "br", "class": "Kestrel/B", "mirror": true} ],
    "joints": [ {"id": "sep1", "a": "ship:aft", "b": "s1:top", "push": 1.5},
                {"id": "sepbl", "a": "s1:left", "b": "bl:side", "push": 2, "spin": 8},
                {"id": "sepbr", "a": "s1:right", "b": "br:side", "push": 2, "spin": 8} ] },
  "sequence": [
    {"id": "go", "label": "Ignite", "do": [ {"ignite": ["s1", "bl", "br"]}, {"release": "stand"} ]},
    {"id": "drop", "auto": "stack:bl.tank:fuel <= 0", "do": {"separate": ["sepbl", "sepbr"]}},
    {"id": "sep1", "enabledWhen": "stage:step >= 2", "do": [ {"shutdown": "s1"}, {"separate": "sep1"}, {"wait": 2}, {"ignite": "ship"} ]},
    {"id": "fairing", "auto": "alt > 110000", "do": {"jettison": "petal", "push": 3}}
  ],
  "actions": [ {"id": "stage", "label": "Next stage", "key": "Space", "do": {"stage": "next"}},
               {"id": "drop", "do": [ {"jettison": ["petal"], "push": 2}, {"set": "switch:x", "value": 1} ]} ],
  "switches": [ {"id": "x"} ]
})";

static bool Has (const std::vector<Finding> &f, Finding::Level lvl, const std::string &path)
{
	for (const auto &x : f) if (x.level == lvl && x.path == path) return true;
	return false;
}

static std::vector<Finding> Check (const std::string &text)
{
	VesselDef d;
	std::vector<Finding> f;
	if (Parse(text, d, f)) Validate(d, f);
	return f;
}

// the definition with one replacement made (the text must occur)
static std::string With (const std::string &from, const std::string &to)
{
	std::string s = DEF;
	size_t i = s.find(from);
	REQUIRE(i != std::string::npos);
	return s.replace(i, from.size(), to);
}

TEST_CASE("A stack and a sequence are read", "[VesselDefStack]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(DEF, d, f));
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
	CHECK_FALSE(Has(f, Finding::WARNING, "stack"));
	CHECK_FALSE(Has(f, Finding::WARNING, "sequence"));

	stack::Stack st;
	std::vector<stack::Step> steps;
	REQUIRE(stack::Read(d, st, steps));
	REQUIRE(st.members.size() == 3);
	CHECK(st.members[2].id == "br");
	CHECK(st.members[2].cls == "Kestrel/B");
	CHECK(st.members[2].mirror);
	REQUIRE(st.joints.size() == 3);
	CHECK(st.joints[0].a.member == "ship");
	CHECK(st.joints[0].a.dock == "aft");
	CHECK(st.joints[0].b.member == "s1");
	CHECK(st.joints[0].push == 1.5);
	CHECK(st.joints[1].spin == 8);
	CHECK(st.joints[0].spin == 0);
	REQUIRE(steps.size() == 4);
	CHECK(steps[0].effects.size() == 2);
	CHECK(steps[0].effects[0].op == "ignite");
	CHECK(steps[0].effects[0].targets == std::vector<std::string>{"s1", "bl", "br"});
	CHECK(steps[1].autoWhen == "stack:bl.tank:fuel <= 0");
	CHECK(steps[2].effects[2].op == "wait");
	CHECK(steps[2].effects[2].seconds == 2);
	CHECK(steps[3].effects[0].targets == std::vector<std::string>{"petal"});
	CHECK(steps[3].effects[0].push == 3);

	// actions: the staging effects keep their values as written
	const Action *a = d.FindAction("drop");
	REQUIRE(a);
	REQUIRE(a->effects.size() == 2);
	CHECK(a->effects[0].op == "jettison");
	stack::Effect e;
	std::string err;
	REQUIRE(stack::FromAction(a->effects[0], e, err));
	CHECK(e.targets == std::vector<std::string>{"petal"});
	CHECK(e.push == 2);
	CHECK(d.FindAction("stage")->effects[0].op == "stage");
	CHECK(a->effects[1].op == "set");
}

TEST_CASE("A stack is written back as it was read", "[VesselDefStack]")
{
	VesselDef d, d2;
	std::vector<Finding> f;
	REQUIRE(Parse(DEF, d, f));
	std::string w = Write(d);
	REQUIRE(Parse(w, d2, f));
	CHECK(Write(d2) == w);
	json j = json::parse(w);
	CHECK(j["stack"]["members"].size() == 3);
	CHECK(j["sequence"][2]["do"][2]["wait"] == 2);
	CHECK(j["actions"][1]["do"][0]["jettison"] == json::array({"petal"}));
	CHECK(j["actions"][1]["do"][0]["push"] == 2);
	CHECK(j["actions"][0]["do"]["stage"] == "next");
	CHECK(j["docks"][0]["joint"] == true);
	CHECK(Hash(d) == Hash(d2));
}

TEST_CASE("Stack and sequence errors are found", "[VesselDefStack]")
{
	CHECK(Has(Check(With("\"b\": \"s1:top\"", "\"b\": \"s9:top\"")), Finding::ERROR, "stack/joints/sep1/b"));
	CHECK(Has(Check(With("\"a\": \"ship:aft\"", "\"a\": \"ship:tail\"")), Finding::ERROR, "stack/joints/sep1/a"));
	CHECK(Has(Check(With("\"a\": \"ship:aft\"", "\"a\": \"ship:nose\"")), Finding::WARNING, "stack/joints/sep1/a")); // (not a joint dock)
	CHECK(Has(Check(With("\"a\": \"ship:aft\"", "\"a\": \"aft\"")), Finding::ERROR, "stack/joints/sep1/a"));
	CHECK(Has(Check(With("\"a\": \"s1:left\"", "\"a\": \"s1:top\"")), Finding::ERROR, "stack/joints/sepbl/a")); // (a dock in two joints)
	CHECK(Has(Check(With("{\"id\": \"bl\", \"class\": \"Kestrel/B\"}", "{\"id\": \"main\", \"class\": \"Kestrel/B\"}")), Finding::ERROR, "stack/members/main/id"));
	CHECK(Has(Check(With("{\"id\": \"s1\", \"class\": \"Kestrel/S1\"}", "{\"id\": \"s1\", \"class\": \"Kestrel\"}")), Finding::ERROR, "stack/members/s1/class"));
	CHECK(Has(Check(With("\"stack:bl.tank:fuel <= 0\"", "\"stack:bz.tank:fuel <= 0\"")), Finding::ERROR, "sequence/drop/auto"));
	CHECK(Has(Check(With("{\"jettison\": \"petal\", \"push\": 3}", "{\"jettison\": \"core\"}")), Finding::ERROR, "sequence/fairing/do/#0"));
	CHECK(Has(Check(With("{\"jettison\": \"petal\", \"push\": 3}", "{\"jettison\": \"bare\"}")), Finding::ERROR, "sequence/fairing/do/#0"));
	CHECK(Has(Check(With("{\"jettison\": \"petal\", \"push\": 3}", "{\"jettison\": \"nope\"}")), Finding::ERROR, "sequence/fairing/do/#0"));
	CHECK(Has(Check(With("{\"jettison\": \"petal\", \"push\": 3}", "{\"stage\": \"next\"}")), Finding::ERROR, "sequence/fairing/do/#0"));
	CHECK(Has(Check(With("{\"wait\": 2}", "{\"wait\": -2}")), Finding::ERROR, "sequence/sep1/do/#2"));
	CHECK(Has(Check(With("{\"shutdown\": \"s1\"}", "{\"shutdown\": \"s7\"}")), Finding::ERROR, "sequence/sep1/do/#0"));
	CHECK_FALSE(HasErrors(Check(With("{\"shutdown\": \"s1\"}", "{\"shutdown\": \"vernier\"}")))); // (a user group of the ship)
	CHECK(Has(Check(With("{\"separate\": \"sep1\"}", "{\"separate\": \"sep7\"}")), Finding::ERROR, "sequence/sep1/do/#1"));
	CHECK_FALSE(HasErrors(Check(With("{\"separate\": \"sep1\"}", "{\"separate\": \"nose\"}")))); // (a dock of the ship)
	CHECK(Has(Check(With("{\"release\": \"stand\"}", "{\"release\": \"crane\"}")), Finding::ERROR, "sequence/go/do/#1"));
	CHECK(Has(Check(With("{\"id\": \"drop\", \"auto\"", "{\"id\": \"go\", \"auto\"")), Finding::ERROR, "sequence/go"));
	CHECK(Has(Check(With("{\"stage\": \"next\"}", "{\"stage\": \"last\"}")), Finding::ERROR, "actions/stage/do"));
	CHECK(Has(Check(With("{\"jettison\": [\"petal\"], \"push\": 2}", "{\"jettison\": [\"petal\"], \"spin\": 2}")), Finding::ERROR, "actions/drop/do/#0"));
	// a staging effect in an action with an unknown target
	CHECK(Has(Check(With("{\"jettison\": [\"petal\"], \"push\": 2}", "{\"ignite\": \"zz\"}")), Finding::ERROR, "actions/drop/do/#0"));
}

TEST_CASE("The stack's channels", "[VesselDefStack]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(DEF, d, f));
	std::string why;
	CHECK(CheckChannel(d, "stack:s1.tank:main", why));
	CHECK(CheckChannel(d, "stage:step", why));
	CHECK_FALSE(CheckChannel(d, "stack:s9.tank:main", why));
	CHECK_FALSE(CheckChannel(d, "stack:s1", why));
	CHECK(CheckExpr(d, "stack:bl.tank:fuel <= 0 && stage:step == 1", why));
	// without a sequence there is no step
	VesselDef plain;
	REQUIRE(Parse(R"({"format": 1, "class": "P", "parts": [{"id": "core", "mass": 1}]})", plain, f));
	CHECK_FALSE(CheckChannel(plain, "stage:step", why));
	CHECK_FALSE(CheckChannel(plain, "stack:s1.tank:main", why));
}

TEST_CASE("The test rocket's definitions are valid", "[VesselDefStack]")
{
	for (const char *p : {"/Tests/Stacks/StackRocket/vessel.def", "/Tests/Stacks/StackRocket/S1/vessel.def", "/Tests/Stacks/StackRocket/B/vessel.def"}) {
		VesselDef d;
		std::vector<Finding> f;
		INFO(p);
		REQUIRE(ParseFile(std::string(SOURCE_DIR) + p, d, f));
		Validate(d, f);
		for (const auto &x : f) INFO(ToString(x));
		CHECK_FALSE(HasErrors(f));
	}
}

// [r19] design 19 (task 6.2): a thruster may burn a docked member's tank ("tank": "<member>/<tank>")
TEST_CASE("[r19] member/tank parses and round-trips", "[VesselDefStack][r19]")
{
	const std::string text = With(R"("tank": "main"} ],)", R"("tank": "s1/lox", "feed": ["s1/lox", "main"]} ],)");
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(text, d, f));
	REQUIRE(d.thrusters.size() == 1);
	CHECK(d.thrusters[0].tank == "s1/lox");
	Validate(d, f);
	CHECK_FALSE(Has(f, Finding::ERROR, "thrusters/main/tank"));
	// written back as read, and read again the same
	const std::string w = Write(d);
	CHECK(w.find("\"tank\": \"s1/lox\"") != std::string::npos);
	VesselDef e;
	std::vector<Finding> g;
	REQUIRE(Parse(w, e, g));
	CHECK(Write(e) == w);
	CHECK(e.thrusters[0].tank == "s1/lox");
	// a member the stack does not have: an error
	CHECK(Has(Check(With(R"("tank": "main"} ],)", R"("tank": "et/lox"} ],)")), Finding::ERROR, "thrusters/main/tank"));
	// a split name helper
	std::string m, t;
	CHECK(SplitMemberTank("s1/lox", m, t));
	CHECK(m == "s1");
	CHECK(t == "lox");
	CHECK_FALSE(SplitMemberTank("main", m, t));
	CHECK_FALSE(SplitMemberTank("/lox", m, t));
	CHECK_FALSE(SplitMemberTank("s1/", m, t));
}
