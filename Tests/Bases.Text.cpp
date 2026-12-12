// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [basebuilder] The base text model (Src/Orbiter/BaseText.h): a BASE-V2.0
// file's objects added, moved and removed, the rest of the text kept as it
// was.

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "BaseText.h"
#include <cmath>
#include <fstream>
#include <sstream>

using namespace basetext;
using Catch::Approx;

static std::string ReadFile (const char *fn)
{
	std::ifstream f (fn, std::ios::binary);
	std::stringstream ss;
	ss << f.rdbuf ();
	return ss.str ();
}

static std::string Line (const Object &o, const std::string &key)
{
	for (const std::string &l : o.lines) {
		std::istringstream is (l);
		std::string k;
		is >> k;
		if (k == key) return l;
	}
	return std::string ();
}

TEST_CASE ("RoundTrip", "[basetext]")
{
	// a stock base (comments, a nav beacon block, a train, kit meshes): as it was
	std::string text = ReadFile (BRIGHTON_CFG);
	REQUIRE (!text.empty ());
	Doc d;
	std::string err;
	REQUIRE (Parse (text, d, &err));
	CHECK (d.objects.size () > 50);
	CHECK (d.objects[0].keyword == "TANK");
	CHECK (Write (d) == text);
	CHECK (Header (d, "Name") == "Brighton Beach");
	CHECK (Header (d, "Location") == "-33.4375 +41.125");
}

TEST_CASE ("AddMoveRemove", "[basetext]")
{
	Doc d;
	REQUIRE (Parse (NewBase ("Outpost", -33.4, 41.1), d));
	CHECK (d.objects.empty ());
	CHECK (Header (d, "Name") == "Outpost");
	d.objects.push_back (MakeMesh ("BaseKit\\hangar_a", 10, 20, 0));
	d.objects.push_back (MakePad (PadSize::Medium, 0, 0, 0));
	double x, z, r;
	REQUIRE (Place (d.objects[1], x, z, r));
	CHECK (x == Approx (0.0));
	SetPlace (d.objects[1], 50, -20, 90);
	std::string sizeLine = Line (d.objects[1], "SCALE");
	d.objects.erase (d.objects.begin ());

	Doc e;
	REQUIRE (Parse (Write (d), e));
	REQUIRE (e.objects.size () == 1);
	CHECK (e.objects[0].keyword == "LPAD2");
	REQUIRE (Place (e.objects[0], x, z, r));
	CHECK (x == Approx (50.0));
	CHECK (z == Approx (-20.0));
	CHECK (r == Approx (90.0));
	CHECK (Line (e.objects[0], "SCALE") == sizeLine); // (untouched lines as they were)
	CHECK (Write (e) == Write (d));
}

TEST_CASE ("PadSizes", "[basetext]")
{
	auto scale = [](PadSize s) {
		std::istringstream is (Line (MakePad (s, 0, 0, 0), "SCALE"));
		std::string k;
		double v;
		is >> k >> v;
		return v;
	};
	CHECK (scale (PadSize::Small) == Approx (0.6));
	CHECK (scale (PadSize::Medium) == Approx (1.0));
	CHECK (scale (PadSize::Large) == Approx (1.6));
}

TEST_CASE ("RunwayRigid", "[basetext]")
{
	for (Object o : { MakeRunway (0, 0, 30, 2000, 50), MakeRunwayLights (0, 0, 30, 2000, 50) }) {
		double x, z, r;
		REQUIRE (Place (o, x, z, r));
		CHECK (r == Approx (30.0));
		SetPlace (o, 100, 0, 120);
		REQUIRE (Place (o, x, z, r));
		CHECK (x == Approx (100.0).margin (1e-6));
		CHECK (z == Approx (0.0).margin (1e-6));
		CHECK (r == Approx (120.0));
		std::istringstream a (Line (o, "END1")), b (Line (o, "END2"));
		std::string k;
		double x1, y1, z1, x2, y2, z2;
		a >> k >> x1 >> y1 >> z1;
		b >> k >> x2 >> y2 >> z2;
		CHECK (std::hypot (x2 - x1, z2 - z1) == Approx (2000.0));
	}
}

TEST_CASE ("Header", "[basetext]")
{
	Doc d;
	REQUIRE (Parse (NewBase ("A", 1, 2), d));
	SetHeader (d, "Name", "B");
	SetHeader (d, "Size", "300");
	Doc e;
	REQUIRE (Parse (Write (d), e));
	CHECK (Header (e, "Name") == "B");
	CHECK (Header (e, "Size") == "300");
}

TEST_CASE ("Footprint", "[basetext]")
{
	Doc d;
	REQUIRE (Parse (NewBase ("A", 1, 2), d));
	CHECK (Footprint (d) == Approx (0.0));
	d.objects.push_back (MakePad (PadSize::Large, 300, 400, 0));
	CHECK (Footprint (d) >= 500.0);
	d.objects.push_back (MakeRunway (0, 0, 0, 2000, 50));
	CHECK (Footprint (d) >= 1000.0);
}

TEST_CASE ("Broken", "[basetext]")
{
	Doc d;
	std::string err;
	CHECK_FALSE (Parse ("BASE-V2.0\nName = X\nBEGIN_OBJECTLIST\nLPAD1\n\tPOS 0 0 0\n", d, &err)); // (no END)
	CHECK_FALSE (err.empty ());
	CHECK_FALSE (Parse ("Name = X\n", d, &err)); // (not a base file)
}

// [basebuilder] M5: a base's objects alone as text (oapiBaseSetObjects)
TEST_CASE ("Objects as text round-trip", "[ObjectsText]")
{
	basetext::Doc d;
	REQUIRE (basetext::Parse (basetext::NewBase ("Obj Base", 10, 20), d));
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\office", 60, 0, 30));
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Medium, 0, 0, 0));
	std::string t = basetext::ObjectsText (d.objects);
	CHECK (t.find ("BEGIN_OBJECTLIST") == std::string::npos);
	std::vector<basetext::Object> o;
	std::string err;
	REQUIRE (basetext::ParseObjects (t, o, &err));
	REQUIRE (o.size () == 2);
	CHECK (basetext::ObjectsText (o) == t);
	CHECK (o[0].keyword == "MESH");
	CHECK (basetext::ParseObjects ("", o, &err));
	CHECK (o.empty ());
	CHECK_FALSE (basetext::ParseObjects ("MESH\n\tFILE x\n", o, &err)); // (no END)
	CHECK_FALSE (err.empty ());
}
