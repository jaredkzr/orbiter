// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [basebuilder] The base-kit piece catalogue (Src/Orbiter/BaseKit.h): the
// pieces, their body variants, their lights placed in a base and their
// footprints.

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "BaseKit.h"
#include "BaseText.h"
#include <cmath>
#include <fstream>
#include <sstream>

using Catch::Approx;

TEST_CASE ("Catalogue lists the kit", "[LoadsKit]")
{
	basekit::Catalogue c;
	std::string err;
	REQUIRE (c.Load (KIT_CFG, &err));
	const basekit::Piece *o = c.Find ("OFFICE");
	REQUIRE (o);
	CHECK (o->mesh == "office");
	CHECK (o->category == "earth");
	CHECK (o->hasBox);
	CHECK (o->name == "Office");
	REQUIRE (c.Find ("space_hab_moon"));
	CHECK (c.Find ("space_hab_moon")->group == "hab");
	CHECK (c.Find ("space_hab_moon")->variant == "moon");
	REQUIRE (c.Find ("MLP"));
	CHECK (c.Find ("MLP")->category == "hidden");
	CHECK (c.Find ("Brighton_ground") == nullptr);
	CHECK (c.Pieces ().size () >= 55);
}

TEST_CASE ("Variants by body, then surface class, then moon", "[Variants]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	CHECK (c.Resolve ("hab", "Mars", "") == "space_hab_mars");
	CHECK (c.Resolve ("hab", "Mars", "Ice") == "space_hab_mars"); // (the name wins)
	CHECK (c.Resolve ("isru", "Ganymede", "") == "space_isru_callisto");
	CHECK (c.Resolve ("padberm", "TRAPPIST-1f", "Ice") == "space_padberm_europa");
	CHECK (c.Resolve ("hab", "Nowhere", "Desert") == "space_hab_mars");
	CHECK (c.Resolve ("hab", "Nowhere", "") == "space_hab_moon");
	CHECK (c.Resolve ("nosuch", "Mars", "") == "");
}

TEST_CASE ("A malformed catalogue is refused with its line", "[MalformedRefused]")
{
	basekit::Catalogue c;
	std::string err;
	CHECK_FALSE (c.Parse ("PIECE office\n  BOX 1 2\nEND\n", &err));
	CHECK (err.find ("line 2") != std::string::npos);
	CHECK (c.Pieces ().empty ());
	CHECK_FALSE (c.Parse ("PIECE office\n  NAME Office\n", &err)); // (no END)
	CHECK_FALSE (c.Parse ("PIECE office\n  COLOUR red\nEND\n", &err)); // (unknown keyword)
	CHECK (c.Pieces ().empty ());
}

// ---- kit lights placed in a base (as Utils/BaseKit/kitlights.py writes them)

#include <filesystem>
namespace fs = std::filesystem;

static std::string ReadText (const fs::path &p)
{
	std::ifstream f (p, std::ios::binary);
	std::stringstream ss;
	ss << f.rdbuf ();
	return ss.str ();
}

static int CountLines (const std::string &t, const std::string &start)
{
	int n = 0;
	std::istringstream in (t);
	std::string l;
	while (std::getline (in, l)) if (l.compare (0, start.size (), start) == 0) n++;
	return n;
}

TEST_CASE ("Stock bases' kit lights are made again unchanged", "[StockLightsIdentical]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	int checked = 0;
	for (auto &e : fs::recursive_directory_iterator (fs::path (SRC_ROOT) / "Src" / "Celbody")) {
		fs::path p = e.path ();
		if (p.extension () != ".cfg" || p.parent_path ().filename () != "Base") continue;
		if (p.string ().find ("/SPICE/") != std::string::npos) continue;
		basetext::Doc d;
		if (!basetext::Parse (ReadText (p), d)) continue;
		std::string name = basetext::Header (d, "Name");
		if (name.empty ()) continue;
		for (auto &ch : name) if (ch == ' ') ch = '_';
		fs::path vkp = fs::path (SRC_ROOT) / "Config" / "VK" / "Bases" / (name + ".cfg");
		if (!fs::exists (vkp)) continue;
		std::string vk = ReadText (vkp);
		if (vk.find ("; BEGIN kitlights") == std::string::npos) continue;
		INFO (p.string ());
		CHECK (basekit::SetKitLights (vk, d, c) == vk);
		checked++;
	}
	CHECK (checked >= 10);
}

TEST_CASE ("A turned, scaled piece's lights turn and scale", "[RotatedScaledLights]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	const basekit::Piece *o = c.Find ("office");
	REQUIRE (o);
	REQUIRE (!o->lights.empty ());
	basetext::Doc d;
	REQUIRE (basetext::Parse (basetext::NewBase ("Kit Base", -33.0, 41.0), d));
	basetext::Object m = basetext::MakeMesh ("BaseKit\\office", 100, 50, 30);
	m.lines.push_back ("\tSCALE 2");
	d.objects.push_back (m);
	std::string vk = basekit::SetKitLights ("", d, c);
	CHECK (vk.compare (0, 22, "; Lights of Kit Base f") == 0);
	REQUIRE (CountLines (vk, "LIGHT ") == (int)o->lights.size ());
	const basekit::Light &l = o->lights[0];
	double a = 30.0 * 3.14159265358979323846 / 180.0;
	double x = 2 * l.x, y = 2 * l.y, z = 2 * l.z;
	char want[128];
	snprintf (want, sizeof (want), "LIGHT %.2f %.2f %.2f  %.2f %.2f %.2f  %.2f\n", 100 + cos (a) * x - sin (a) * z, y, 50 + sin (a) * x + cos (a) * z, l.r, l.g, l.b, l.size);
	CHECK (vk.find (want) != std::string::npos);
}

TEST_CASE ("A floating base writes LIGHTABS; a removed piece's lights go", "[FloatingAndRemoved]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	basetext::Doc d;
	REQUIRE (basetext::Parse (basetext::NewBase ("Sky Base", 10.0, 5.0), d));
	basetext::SetHeader (d, "Altitude", "5000");
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_aerostat", 0, 0, 0));
	std::string vk = basekit::SetKitLights ("", d, c);
	int n = (int)c.Find ("space_aerostat")->lights.size ();
	REQUIRE (n > 0);
	CHECK (CountLines (vk, "LIGHTABS ") == n);
	CHECK (CountLines (vk, "LIGHT ") == 0);
	d.objects.clear ();
	std::string vk2 = basekit::SetKitLights (vk, d, c);
	CHECK (vk2.find ("; BEGIN kitlights") != std::string::npos);
	CHECK (CountLines (vk2, "LIGHTABS ") + CountLines (vk2, "LIGHT ") == 0);
	CHECK (basekit::SetKitLights ("", d, c) == "");
}
