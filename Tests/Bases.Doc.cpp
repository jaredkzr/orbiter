// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [basebuilder] A scenario's BEGIN_BASES section (Src/Orbiter/BaseDoc.h):
// player bases, edited and removed stock bases, read and written as text.

#include <catch2/catch_test_macros.hpp>
#include "BaseDoc.h"
#include <sstream>

using namespace basedoc;

static const char *OUTPOST =
	"BASE-V2.0\n"
	"Name = Test Outpost\n"
	"Location = -33.38 +41.125\n"
	"BEGIN_OBJECTLIST\n"
	"LPAD1\n"
	"\tPOS 0 0 0\n"
	"\tNAV 132.50\n"
	"END\n"
	"END_OBJECTLIST\n";

static std::vector<Entry> Sample ()
{
	return {
		{ Kind::New, "Moon", "Test Outpost", OUTPOST, "LIGHT 0 4 0  1 0.9 0.7  1.0\n" },
		{ Kind::Edit, "Moon", "Brighton Beach", "BASE-V2.0\nName = Brighton Beach\n", "" },
		{ Kind::Remove, "Mars", "Olympus", "", "" },
	};
}

static std::string Write (const std::vector<Entry> &e)
{
	std::ostringstream os;
	WriteSection (os, e);
	return os.str ();
}

// parse a written section (the stream after its BEGIN_BASES line)
static bool Parse (const std::string &text, std::vector<Entry> &out, std::string *err = nullptr)
{
	std::istringstream is (text);
	std::string first;
	std::getline (is, first);
	if (!first.empty () && first.back () == '\r') first.pop_back ();
	REQUIRE (first == "BEGIN_BASES");
	return ParseSection (is, out, err);
}

static void RequireSame (const Entry &a, const Entry &b)
{
	REQUIRE (a.kind == b.kind);
	REQUIRE (a.planet == b.planet);
	REQUIRE (a.name == b.name);
	REQUIRE (a.baseText == b.baseText);
	REQUIRE (a.vkLights == b.vkLights);
}

TEST_CASE ("RoundTrip", "[basedoc]")
{
	auto in = Sample ();
	std::string text = Write (in);
	std::vector<Entry> out;
	REQUIRE (Parse (text, out));
	REQUIRE (out.size () == 3);
	for (size_t i = 0; i < 3; i++) RequireSame (in[i], out[i]);
	REQUIRE (Write (out) == text);
}

TEST_CASE ("BodyMarkersSurvive", "[basedoc]")
{
	Entry e{ Kind::New, "Moon", "Odd", "BASE-V2.0\nEND\nEND_OBJECTLIST\n  END_NAVBEACON\n  BEGIN_BASES\nEND_BASES x\n\n", "END\n" };
	std::vector<Entry> out;
	REQUIRE (Parse (Write ({ e }), out));
	REQUIRE (out.size () == 1);
	RequireSame (e, out[0]);
}

TEST_CASE ("NamesWithSpaces", "[basedoc]")
{
	Entry e{ Kind::New, "Proxima b", "Brighton Beach", "BASE-V2.0\n", "" };
	std::vector<Entry> out;
	REQUIRE (Parse (Write ({ e }), out));
	REQUIRE (out.size () == 1);
	RequireSame (e, out[0]);
}

TEST_CASE ("EmptyWritesNothing", "[basedoc]")
{
	REQUIRE (Write ({}).empty ());
}

TEST_CASE ("MissingEndBasefile", "[basedoc]")
{
	std::string text =
		"BEGIN_BASES\n"
		"REMOVE\n  PLANET Mars\n  NAME Olympus\nEND\n"
		"NEW\n  PLANET Moon\n  NAME Broken\nBEGIN_BASEFILE\nBASE-V2.0\n"
		"END_BASES\n";
	std::vector<Entry> out;
	std::string err;
	REQUIRE_FALSE (Parse (text, out, &err));
	REQUIRE_FALSE (err.empty ());
	REQUIRE (out.size () == 1);
	REQUIRE (out[0].kind == Kind::Remove);
	REQUIRE (out[0].name == "Olympus");
}

TEST_CASE ("RemoveWithBody", "[basedoc]")
{
	std::string text =
		"BEGIN_BASES\n"
		"REMOVE\n  PLANET Mars\n  NAME Olympus\nBEGIN_BASEFILE\nBASE-V2.0\nEND_BASEFILE\nEND\n"
		"END_BASES\n";
	std::vector<Entry> out;
	std::string err;
	REQUIRE_FALSE (Parse (text, out, &err));
	REQUIRE_FALSE (err.empty ());
}

TEST_CASE ("NewWithoutBody", "[basedoc]")
{
	std::string text = "BEGIN_BASES\nNEW\n  PLANET Moon\n  NAME Empty\nEND\nEND_BASES\n";
	std::vector<Entry> out;
	REQUIRE_FALSE (Parse (text, out));
}

TEST_CASE ("CRLF", "[basedoc]")
{
	std::string text = Write (Sample ());
	std::string crlf;
	for (char c : text) { if (c == '\n') crlf += '\r'; crlf += c; }
	std::vector<Entry> out;
	REQUIRE (Parse (crlf, out));
	REQUIRE (out.size () == 3);
	auto in = Sample ();
	for (size_t i = 0; i < 3; i++) RequireSame (in[i], out[i]);
}

TEST_CASE ("ScenarioWithoutSection", "[basedoc]")
{
	std::istringstream is ("BEGIN_ENVIRONMENT\n  System Sol\nEND_ENVIRONMENT\nBEGIN_SHIPS\nEND_SHIPS\n");
	std::vector<Entry> out;
	REQUIRE (ReadFromScenario (is, out));
	REQUIRE (out.empty ());
}

TEST_CASE ("ScenarioWithSection", "[basedoc]")
{
	std::string scn = "BEGIN_ENVIRONMENT\n  System Sol\nEND_ENVIRONMENT\n\n" + Write (Sample ()) + "\nBEGIN_SHIPS\nEND_SHIPS\n";
	std::istringstream is (scn);
	std::vector<Entry> out;
	REQUIRE (ReadFromScenario (is, out));
	REQUIRE (out.size () == 3);
	REQUIRE (out[2].kind == Kind::Remove);
}

// [review M1 #3] a damaged section loses nothing: the text from the entry
// that cannot be read through END_BASES is kept and written back as it was
TEST_CASE ("ParseErrorKeepsTail", "[basedoc]")
{
	std::string text =
		"BEGIN_BASES\n"
		"REMOVE\n  PLANET Mars\n  NAME Olympus\nEND\n"
		"NEW\n  PLANET Moon\n  NAME Broken\n  BOGUS line\nBEGIN_BASEFILE\nBASE-V2.0\nEND_BASEFILE\nEND\n"
		"REMOVE\n  PLANET Moon\n  NAME Later\nEND\n"
		"END_BASES\n"
		"BEGIN_SHIPS\nEND_SHIPS\n";
	std::istringstream is (text);
	std::string first;
	std::getline (is, first);
	std::vector<Entry> out;
	std::string err, tail;
	REQUIRE_FALSE (ParseSection (is, out, &err, &tail));
	REQUIRE (out.size () == 1);
	REQUIRE (tail == "NEW\n  PLANET Moon\n  NAME Broken\n  BOGUS line\nBEGIN_BASEFILE\nBASE-V2.0\nEND_BASEFILE\nEND\n"
		"REMOVE\n  PLANET Moon\n  NAME Later\nEND\n");
	// (the rest of the scenario is not swallowed)
	std::string next;
	std::getline (is, next);
	REQUIRE (next == "BEGIN_SHIPS");
	std::ostringstream os;
	WriteSection (os, out, tail);
	REQUIRE (os.str () == text.substr (0, text.find ("BEGIN_SHIPS")));
}

// [review M1 #3] a body missing its end stops at END_BASES: the scenario's
// next sections are not read as base text
TEST_CASE ("UnterminatedBodyStopsAtEndBases", "[basedoc]")
{
	std::string text = "BEGIN_BASES\nNEW\n  PLANET Moon\n  NAME X\nBEGIN_BASEFILE\nBASE-V2.0\nEND_BASES\nBEGIN_SHIPS\n";
	std::istringstream is (text);
	std::string first;
	std::getline (is, first);
	std::vector<Entry> out;
	std::string tail;
	REQUIRE_FALSE (ParseSection (is, out, nullptr, &tail));
	std::string next;
	std::getline (is, next);
	REQUIRE (next == "BEGIN_SHIPS");
	REQUIRE (tail == "NEW\n  PLANET Moon\n  NAME X\nBEGIN_BASEFILE\nBASE-V2.0\n");
}
