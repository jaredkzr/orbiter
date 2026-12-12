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

// [basebuilder] M7: floating bases
static std::vector<std::string> DeckLines (const Doc &d)
{
	std::vector<std::string> v;
	bool in = false;
	for (const std::string &l : d.head) {
		std::string t = l;
		t.erase (0, t.find_first_not_of (" \t"));
		t.erase (t.find_last_not_of (" \t\r") + 1);
		if (t == "BEGIN_DECKS") { in = true; continue; }
		if (t == "END_DECKS") { in = false; continue; }
		if (in && !t.empty () && t[0] != ';') v.push_back (t);
	}
	return v;
}

TEST_CASE ("A floating base's text", "[FloatingText]")
{
	Doc d;
	REQUIRE (Parse (NewFloatingBase ("Cloud Nine", 105.0, -5.0, 52000.0), d));
	double alt = 0.0;
	CHECK (Floating (d, &alt));
	CHECK (alt == Approx (52000.0));
	CHECK (Header (d, "Name") == "Cloud Nine");
	REQUIRE (d.objects.size () == 1);
	CHECK (IsAerostat (d.objects[0]));
	CHECK_FALSE (IsAerostat (MakeMesh ("BaseKit\\space_aerostat_terminal", 0, 0, 0)));
	CHECK_FALSE (IsAerostat (MakePad (PadSize::Small, 0, 0, 0)));
	CHECK (DeckLines (d) == std::vector<std::string> { "0 0 75 0" });
	REQUIRE (Decks (d).size () == 1);
	CHECK (Decks (d)[0].r == Approx (DECK_RADIUS));
	Doc g;
	REQUIRE (Parse (NewBase ("Ground", 0, 0), g));
	CHECK_FALSE (Floating (g));
	CHECK (Decks (g).empty ());
}

TEST_CASE ("Decks follow the aerostats", "[SyncDecks]")
{
	Doc d;
	REQUIRE (Parse (NewFloatingBase ("Cloud Nine", 105.0, -5.0, 52000.0), d));
	d.head.insert (d.head.begin () + 1, "; a note of mine");
	d.objects.push_back (MakeMesh ("BaseKit\\space_aerostat", 200, -12.5, 30));
	d.objects.push_back (MakePad (PadSize::Small, 200, 0, 0));
	SyncDecks (d);
	CHECK (DeckLines (d) == std::vector<std::string> { "0 0 75 0", "200 -12.5 75 0" });
	CHECK (Write (d).find ("; a note of mine") != std::string::npos);
	d.objects.erase (d.objects.begin () + 1);
	SyncDecks (d);
	CHECK (DeckLines (d) == std::vector<std::string> { "0 0 75 0" });
	Doc r;
	REQUIRE (Parse (Write (d), r)); // (written and read back: the same decks)
	CHECK (DeckLines (r) == DeckLines (d));
	// an Altitude without a decks block: one is added
	Doc a;
	REQUIRE (Parse ("BASE-V2.0\nName = Bare\nLocation = 0 0\nAltitude = 1000\nBEGIN_OBJECTLIST\nEND_OBJECTLIST\n", a));
	a.objects.push_back (MakeMesh ("BaseKit\\space_aerostat", 10, 20, 0));
	SyncDecks (a);
	CHECK (DeckLines (a) == std::vector<std::string> { "10 20 75 0" });
	// a ground base: unchanged
	Doc g;
	REQUIRE (Parse (NewBase ("Ground", 0, 0), g));
	g.objects.push_back (MakeMesh ("BaseKit\\space_aerostat", 0, 0, 0));
	std::string before = Write (g);
	SyncDecks (g);
	CHECK (Write (g) == before);
}

// [basebuilder] M8: road pieces and the ground patch header

TEST_CASE ("A road", "[RoadText]")
{
	basetext::Object o = basetext::MakeRoad (10, 20, 30, 100, 8);
	CHECK (o.keyword == "ROAD");
	double x, z, r;
	REQUIRE (basetext::Place (o, x, z, r));
	CHECK (x == Approx (10));
	CHECK (z == Approx (20));
	CHECK (r == Approx (30));
	basetext::SetPlace (o, -5, 7, 120);
	REQUIRE (basetext::Place (o, x, z, r));
	CHECK (x == Approx (-5));
	CHECK (z == Approx (7));
	CHECK (r == Approx (120));
	basetext::Doc d;
	REQUIRE (basetext::Parse (basetext::NewBase ("Road Base", 10, 20), d));
	d.objects.push_back (o);
	basetext::Doc d2;
	REQUIRE (basetext::Parse (basetext::Write (d), d2));
	REQUIRE (d2.objects.size () == 1);
	CHECK (d2.objects[0].keyword == "ROAD");
	CHECK (basetext::Write (d2) == basetext::Write (d));
	CHECK (basetext::Footprint (d2) == Approx (std::hypot (-5.0, 7.0) + 50.0)); // (its length kept: 100 m)
}

TEST_CASE ("New ground bases' patches", "[GroundPatch]")
{
	CHECK (basetext::PATCH_MARGIN == 5.0);
	basetext::Doc d;
	REQUIRE (basetext::Parse (basetext::NewBase ("Patch Base", 10, 20), d));
	CHECK (basetext::GroundPatch (d) == Approx (basetext::PATCH_MARGIN));
	basetext::Doc f;
	REQUIRE (basetext::Parse (basetext::NewFloatingBase ("Float Base", 10, 20, 50000), f));
	CHECK (basetext::GroundPatch (f) == 0.0);
	basetext::Doc s;
	REQUIRE (basetext::Parse ("BASE-V2.0\nName = Stock\nBEGIN_OBJECTLIST\nEND_OBJECTLIST\n", s));
	CHECK (basetext::GroundPatch (s) == 0.0);
}

// ---- [basebuilder] M9: aerostat walkways

// an object's line KEY's words after the key ("" none)
static std::string Val (const Object &o, const std::string &key)
{
	std::string l = Line (o, key);
	size_t a = l.find (key);
	if (a == std::string::npos) return std::string ();
	size_t b = l.find_first_not_of (" \t", a + key.size ());
	return b == std::string::npos ? std::string () : l.substr (b);
}

static Doc TwoAerostats (double z2)
{
	Doc d;
	REQUIRE (Parse (NewFloatingBase ("Walk Test", 0, 0, 52000), d));
	d.objects.push_back (MakeMesh ("BaseKit\\space_aerostat", 0, z2, 0));
	SyncDecks (d);
	return d;
}

TEST_CASE ("A walkway between two decks: ends on the rims, spans between, a strip of deck", "[Walkway]")
{
	Doc d = TwoAerostats (320);
	std::vector<Deck> decks = Decks (d);
	REQUIRE (decks.size () == 2);
	std::vector<Object> w;
	std::string err;
	REQUIRE (MakeWalkway (d, decks[0], decks[1], w, &err));
	REQUIRE (w.size () == 9); // (two ends, 7 spans of 24 m: 170 m edge to edge)
	int ends = 0, spans = 0;
	std::vector<double> endz;
	for (const Object &o : w) {
		CHECK (WalkwayTag (o) == "w1");
		CHECK (Val (o, "WALKWAY") == "w1");
		double x, z, rot;
		REQUIRE (Place (o, x, z, rot));
		CHECK (x == Approx (0).margin (1e-6));
		if (Val (o, "FILE").find ("space_walkway_end") != std::string::npos) ends++, endz.push_back (z);
		if (Val (o, "FILE").find ("space_walkway_span") != std::string::npos) {
			spans++;
			CHECK (Val (o, "SCALE") == "1 1 1");
		}
	}
	CHECK (ends == 2);
	CHECK (spans == 7);
	REQUIRE (endz.size () == 2);
	CHECK (std::min (endz[0], endz[1]) == Approx (75));
	CHECK (std::max (endz[0], endz[1]) == Approx (245));
	for (Object &o : w) d.objects.push_back (o);
	SyncDecks (d);
	std::vector<Strip> st = Strips (d);
	REQUIRE (st.size () == 1);
	CHECK (st[0].x0 == Approx (0).margin (1e-6));
	CHECK (std::min (st[0].z0, st[0].z1) == Approx (74));
	CHECK (std::max (st[0].z0, st[0].z1) == Approx (246));
	CHECK (st[0].w == Approx (6));
	CHECK (st[0].h == Approx (0));
	CHECK (Decks (d).size () == 2); // (the strip is not a round deck)
	const std::string text = Write (d);
	CHECK (text.find ("STRIP 0 74 0 246 6 0") != std::string::npos);
	// a second walkway, to a third aerostat: the next tag (the same two decks again: refused)
	std::vector<Object> w2;
	CHECK_FALSE (MakeWalkway (d, decks[0], decks[1], w2, &err));
	CHECK (err == "those decks are already joined");
	d.objects.push_back (MakeMesh ("BaseKit\\space_aerostat", 0, -320, 0));
	SyncDecks (d);
	std::vector<Deck> k3 = Decks (d);
	REQUIRE (k3.size () == 3);
	REQUIRE (MakeWalkway (d, k3[0], k3[2], w2, &err));
	CHECK (WalkwayTag (w2[0]) == "w2");
}

TEST_CASE ("A walkway's length: stretched spans, limits", "[Walkway]")
{
	Doc d = TwoAerostats (330); // (180 m: 178 / 24 -> 7 spans of 25.4 m)
	std::vector<Deck> k = Decks (d);
	std::vector<Object> w;
	std::string err;
	REQUIRE (MakeWalkway (d, k[0], k[1], w, &err));
	CHECK (w.size () == 9);
	for (const Object &o : w)
		if (Val (o, "FILE").find ("span") != std::string::npos) {
			double a = 0, b = 0, k3 = 0;
			REQUIRE (sscanf (Val (o, "SCALE").c_str (), "%lf %lf %lf", &a, &b, &k3) == 3);
			CHECK (a == 1); CHECK (b == 1);
			CHECK (k3 == Approx (178.0 / 168.0).epsilon (1e-4));
		}
	d = TwoAerostats (500); // (350 m)
	k = Decks (d);
	CHECK_FALSE (MakeWalkway (d, k[0], k[1], w, &err));
	CHECK (err.find ("too long") != std::string::npos);
	d = TwoAerostats (170); // (20 m)
	k = Decks (d);
	CHECK_FALSE (MakeWalkway (d, k[0], k[1], w, &err));
	CHECK (err.find ("too short") != std::string::npos);
}

TEST_CASE ("A walkway whose aerostat went goes too", "[Walkway]")
{
	Doc d = TwoAerostats (320);
	std::vector<Deck> k = Decks (d);
	std::vector<Object> w;
	REQUIRE (MakeWalkway (d, k[0], k[1], w));
	for (Object &o : w) d.objects.push_back (o);
	Doc kept = d;
	DropOrphanWalkways (kept);
	CHECK (kept.objects.size () == 11);
	d.objects.erase (d.objects.begin () + 1); // (the second aerostat)
	DropOrphanWalkways (d);
	CHECK (d.objects.size () == 1);
	SyncDecks (d);
	CHECK (Strips (d).empty ());
}
