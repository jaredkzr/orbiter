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

// ---- footprints (the ground a piece clears)

TEST_CASE ("A turned, scaled piece's footprint", "[RotatedFootprint]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	const basekit::Piece *o = c.Find ("office");
	REQUIRE (o);
	REQUIRE (o->hasBox);
	basetext::Doc d;
	REQUIRE (basetext::Parse (basetext::NewBase ("Foot Base", -95.7, 29.95), d));
	basetext::Object m = basetext::MakeMesh ("BaseKit\\office", 100, 50, 30);
	m.lines.push_back ("\tSCALE 2");
	d.objects.push_back (m);
	std::vector<basekit::Rect> r = basekit::Footprints (d, c);
	REQUIRE (r.size () == 1);
	double a = 30.0 * 3.14159265358979323846 / 180.0;
	double cx = 2 * 0.5 * (o->lo[0] + o->hi[0]), cz = 2 * 0.5 * (o->lo[2] + o->hi[2]);
	CHECK (r[0].x == Approx (100 + cos (a) * cx - sin (a) * cz));
	CHECK (r[0].z == Approx (50 + sin (a) * cx + cos (a) * cz));
	CHECK (r[0].hx == Approx (o->hi[0] - o->lo[0]));
	CHECK (r[0].hz == Approx (o->hi[2] - o->lo[2]));
	CHECK (r[0].rotDeg == Approx (30));
	CHECK (basekit::Distance (r, r[0].x, r[0].z) == 0.0);
	// 10 m beyond its long side's middle (its frame's z: the side at +hz)
	double px = r[0].x - sin (a) * (r[0].hz + 10), pz = r[0].z + cos (a) * (r[0].hz + 10);
	CHECK (basekit::Distance (r, px, pz) == Approx (10).margin (0.01));
}

TEST_CASE ("Pads and runways clear their own shape", "[PadAndRunway]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	basetext::Doc d;
	REQUIRE (basetext::Parse (basetext::NewBase ("Pad Base", -95.7, 29.95), d));
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Large, 0, 0, 0));
	d.objects.push_back (basetext::MakeRunway (500, 0, 90, 2000, 60));
	d.objects.push_back (basetext::MakeRunwayLights (500, 0, 90, 2000, 60));
	d.objects.push_back (basetext::MakeMesh ("Nowhere\\thing", -300, 0, 0));
	std::vector<basekit::Rect> r = basekit::Footprints (d, c);
	REQUIRE (r.size () == 3); // (the runway's lights clear nothing of their own)
	CHECK (r[0].hx == Approx (64));
	CHECK (r[0].hz == Approx (64));
	CHECK (r[1].hx == Approx (1000));
	CHECK (r[1].hz == Approx (30));
	CHECK (r[1].x == Approx (500));
	CHECK (r[2].hx == Approx (50)); // (an unknown mesh: MESH_REACH)
	CHECK (basekit::Distance (r, 500, 1000) == Approx (0).margin (1e-9)); // (on the runway: heading 90 is along z)
	CHECK (basekit::Distance ({}, 0, 0) > 1e9);
}

// [basebuilder] M5 review C1: the old objects' SCALE is their size (blocks and
// hangars: the whole width and length; tanks: the radius), each axis its own
TEST_CASE ("Old objects clear their own size", "[OldObjects]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	basetext::Doc d;
	REQUIRE (basetext::Parse ("BASE-V2.0\nNAME = Old\nLOCATION = 0 0\nBEGIN_OBJECTLIST\n"
		"HANGAR\n\tPOS 0 0 0\n\tSCALE 12 8 244\nEND\n"
		"BLOCK\n\tPOS 100 0 0\n\tSCALE 20 5 40\nEND\n"
		"TANK\n\tPOS -100 0 0\n\tSCALE 6 10 6\nEND\n"
		"END_OBJECTLIST\n", d));
	std::vector<basekit::Rect> r = basekit::Footprints (d, c);
	REQUIRE (r.size () == 3);
	CHECK (r[0].hx == Approx (6));
	CHECK (r[0].hz == Approx (122));
	CHECK (r[1].hx == Approx (10));
	CHECK (r[1].hz == Approx (20));
	CHECK (r[2].hx == Approx (6));
	CHECK (r[2].hz == Approx (6));
}

// [basebuilder] M8: roads' footprints and the ground patches' areas

namespace {
basekit::Catalogue M8Kit ()
{
	basekit::Catalogue c;
	c.Load (KIT_CFG);
	return c;
}
basetext::Doc M8Base ()
{
	basetext::Doc d;
	basetext::Parse (basetext::NewBase ("Patch Base", 10, 20), d);
	return d;
}
} // namespace

TEST_CASE ("A road's footprint", "[RoadFootprint]")
{
	basekit::Catalogue c = M8Kit ();
	basetext::Doc d = M8Base ();
	d.objects.push_back (basetext::MakeRoad (5, -3, 90, 200, 8));
	std::vector<basekit::Rect> r = basekit::Footprints (d, c);
	REQUIRE (r.size () == 1);
	CHECK (r[0].x == Approx (5));
	CHECK (r[0].z == Approx (-3));
	CHECK (r[0].hx == Approx (100));
	CHECK (r[0].hz == Approx (4));
	CHECK (r[0].rotDeg == Approx (90));
}

TEST_CASE ("Ground patch areas", "[PatchAreas]")
{
	basekit::Catalogue c = M8Kit ();
	basetext::Doc d = M8Base ();
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\hangar", 0, 0, 30));
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Small, 0, 200, 0));
	d.objects.push_back (basetext::MakeRoad (0, -200, 0, 100, 8));
	std::vector<int> grp;
	std::vector<basekit::Rect> a = basekit::PatchAreas (d, c, 5.0, &grp);
	REQUIRE (a.size () == 1); // (the hangar's: not the pad's, not the road's)
	basekit::Rect f = basekit::Footprints (d, c)[0];
	CHECK (a[0].x == Approx (f.x));
	CHECK (a[0].z == Approx (f.z));
	CHECK (a[0].hx == Approx (24 + 5));
	CHECK (a[0].hz == Approx (26.15 + 5));
	CHECK (a[0].rotDeg == Approx (30));
	REQUIRE (grp.size () == 1);
	CHECK (grp[0] == 1);

	// (two hangars 6 m apart: one level; 30 m apart: each its own)
	basetext::Doc n = M8Base ();
	n.objects.push_back (basetext::MakeMesh ("BaseKit\\hangar", 0, 0, 0));
	n.objects.push_back (basetext::MakeMesh ("BaseKit\\hangar", 54, 0, 0));
	n.objects.push_back (basetext::MakeMesh ("BaseKit\\hangar", 54 + 78, 0, 0));
	a = basekit::PatchAreas (n, c, 5.0, &grp);
	REQUIRE (a.size () == 3);
	CHECK (grp[0] == grp[1]);
	CHECK (grp[2] != grp[0]);
	CHECK (std::min (grp[0], grp[2]) == 1);
	CHECK (std::max (grp[0], grp[2]) == 2);

	// (a floating base: none)
	basetext::Doc fl;
	basetext::Parse (basetext::NewFloatingBase ("Float Base", 10, 20, 50000), fl);
	fl.objects.push_back (basetext::MakeMesh ("BaseKit\\hangar", 20, 0, 0));
	CHECK (basekit::PatchAreas (fl, c, 5.0).empty ());
}

TEST_CASE ("Ground cut around what lies on it", "[Subtract]")
{
	auto area = [](const basekit::Poly &p) {
		double a = 0.0;
		for (size_t i = 0; i < p.size (); i++) a += p[i].x * p[(i + 1) % p.size ()].z - p[(i + 1) % p.size ()].x * p[i].z;
		return std::fabs (0.5 * a);
	};
	auto total = [&](const std::vector<basekit::Poly> &v) { double s = 0.0; for (const auto &p : v) s += area (p); return s; };
	basekit::Poly a = basekit::RectPoly ({ 0, 0, 10, 5, 0 });   // (20 x 10)
	CHECK (area (a) == Approx (200));
	std::vector<basekit::Poly> r = basekit::Subtract (a, basekit::RectPoly ({ 0, 0, 2, 2, 45 }));
	CHECK (total (r) == Approx (200 - 16));
	for (const auto &p : r) CHECK (p.size () >= 3);
	r = basekit::Subtract (a, basekit::RectPoly ({ 100, 0, 2, 2, 0 })); // (apart: a kept)
	REQUIRE (r.size () == 1);
	CHECK (area (r[0]) == Approx (200));
	CHECK (basekit::Subtract (a, basekit::RectPoly ({ 0, 0, 50, 50, 10 })).empty ()); // (covered)
	r = basekit::Subtract (a, basekit::RectPoly ({ 10, 0, 4, 20, 0 })); // (its end cut off: x 6..10)
	CHECK (total (r) == Approx (200 - 40));
	// (as a rect turns a piece: rotDeg from x towards z)
	basekit::Poly t = basekit::RectPoly ({ 0, 0, 10, 1, 90 });
	double zmax = -1e9;
	for (const basekit::Pt &p : t) zmax = std::max (zmax, p.z);
	CHECK (zmax == Approx (10));
}

// ---- [basebuilder] M9: snap ports and raised pads

TEST_CASE ("A piece's snap ports and raised pad", "[Ports]")
{
	basekit::Catalogue c;
	std::string err;
	REQUIRE (c.Parse ("PIECE m\n  NAME M\n  CATEGORY launch\n  PORT 0 1.9 12.7 0 1\n  PAD 7 6 1\nEND\n", &err));
	const basekit::Piece *p = c.Find ("m");
	REQUIRE (p);
	REQUIRE (p->ports.size () == 1);
	CHECK (p->ports[0].y == Approx (1.9));
	CHECK (p->ports[0].z == Approx (12.7));
	CHECK (p->ports[0].dz == Approx (1.0));
	CHECK (p->hasPad);
	CHECK (p->padR == Approx (7.0));
	CHECK (p->padH == Approx (6.0));
	CHECK (p->padScale == Approx (1.0));
	CHECK_FALSE (c.Parse ("PIECE m\n  PORT 0 1.9 12.7 0\nEND\n", &err));
	CHECK (err.find ("line 2") != std::string::npos);
	CHECK_FALSE (c.Parse ("PIECE m\n  PAD 7 6\nEND\n", &err));
}

TEST_CASE ("The kit's habs, dome and greenhouse have doors to snap to", "[Ports]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	auto port = [&](const char *mesh, double y, double z) {
		const basekit::Piece *p = c.Find (mesh);
		REQUIRE (p);
		REQUIRE (p->ports.size () == 1);
		CHECK (p->ports[0].x == Approx (0.0));
		CHECK (p->ports[0].y == Approx (y));
		CHECK (p->ports[0].z == Approx (z));
		CHECK (p->ports[0].dx == Approx (0.0));
		CHECK (p->ports[0].dz == Approx (1.0));
	};
	for (const char *b : { "moon", "mars", "mercury", "titan", "callisto", "ceres" })
		port ((std::string ("space_hab_") + b).c_str (), 1.9, 12.70);
	port ("space_hab_europa", 4.3, 12.70);
	port ("space_dome", 1.9, 27.25);
	port ("space_greenhouse", 1.9, 20.15);
	CHECK_FALSE (c.Find ("space_hab_moon")->hasPad);
}

TEST_CASE ("The corridor kit: seven kinds in seven bodies, ports on a 4 m grid", "[Corridors]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	const char *kinds[] = { "s4", "s8", "s16", "bend", "tee", "cross", "airlock" };
	const int nports[] = { 2, 2, 2, 2, 3, 4, 1 };
	for (const char *b : { "moon", "mars", "mercury", "titan", "europa", "callisto", "ceres" })
		for (int k = 0; k < 7; k++) {
			std::string mesh = std::string ("space_corridor_") + kinds[k] + "_" + b;
			const basekit::Piece *p = c.Find (mesh);
			INFO (mesh);
			REQUIRE (p);
			CHECK (p->group == std::string ("corridor_") + kinds[k]);
			CHECK (p->category == "offworld");
			CHECK ((int)p->ports.size () == nports[k]);
			for (const basekit::Port &q : p->ports) CHECK (q.y == Approx (std::string (b) == "europa" ? 4.3 : 1.9));
		}
	auto has = [](const basekit::Piece *p, double x, double z, double dx, double dz) {
		for (const basekit::Port &q : p->ports)
			if (std::fabs (q.x - x) < 1e-6 && std::fabs (q.z - z) < 1e-6 && std::fabs (q.dx - dx) < 1e-6 && std::fabs (q.dz - dz) < 1e-6) return true;
		return false;
	};
	const basekit::Piece *s8 = c.Find ("space_corridor_s8_moon");
	CHECK (has (s8, 0, 4, 0, 1));
	CHECK (has (s8, 0, -4, 0, -1));
	CHECK (s8->hi[2] == Approx (4 - 0.75));
	CHECK (s8->lo[2] == Approx (-(4 - 0.75)));
	const basekit::Piece *bend = c.Find ("space_corridor_bend_europa");
	CHECK (has (bend, 0, -4, 0, -1));
	CHECK (has (bend, 4, 0, 1, 0));
	const basekit::Piece *al = c.Find ("space_corridor_airlock_titan");
	CHECK (has (al, 0, -2, 0, -1));
	CHECK (al->lo[2] == Approx (-1.25));
	CHECK (c.Resolve ("corridor_tee", "Moon", "") == "space_corridor_tee_moon");
	CHECK (c.Resolve ("corridor_s16", "Europa", "") == "space_corridor_s16_europa");
}

TEST_CASE ("Launch mounts: Earth and off-world, small and medium, each a raised pad", "[Mounts]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	struct M { const char *mesh, *cat; double r, h, s; } ms[] = {
		{ "launch_mount_small", "launch", 2.5, 3.0, 0.6 }, { "launch_mount_medium", "launch", 7.0, 6.0, 1.0 },
		{ "space_mount_small", "offworld", 2.5, 3.0, 0.6 }, { "space_mount_medium", "offworld", 7.0, 6.0, 1.0 } };
	for (const M &m : ms) {
		INFO (m.mesh);
		const basekit::Piece *p = c.Find (m.mesh);
		REQUIRE (p);
		CHECK (p->category == m.cat);
		CHECK (p->hasPad);
		CHECK (p->padR == Approx (m.r));
		CHECK (p->padH == Approx (m.h));
		CHECK (p->padScale == Approx (m.s));
		CHECK (p->name.find ("Launch mount") == 0);
	}
	const basekit::Piece *p = c.Find ("launch_mount_medium");
	CHECK (p->lo[0] == Approx (-17.2)); CHECK (p->lo[2] == Approx (-21));
	CHECK (p->hi[0] == Approx (17.2)); CHECK (p->hi[1] == Approx (88.3)); CHECK (p->hi[2] == Approx (23.5));
}

TEST_CASE ("Walkway pieces: a 24 m span and an end, placed by the walkway tool only", "[WalkwayPieces]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	const basekit::Piece *s = c.Find ("space_walkway_span"), *e = c.Find ("space_walkway_end");
	REQUIRE (s);
	REQUIRE (e);
	CHECK (s->category == "hidden");
	CHECK (e->category == "hidden");
	CHECK (s->lo[2] == Approx (-12));
	CHECK (s->hi[2] == Approx (12));
	CHECK (s->hi[1] == Approx (0).margin (0.01));
	CHECK (e->hi[2] == Approx (1));
}

// ---- [basebuilder] M9: a launch mount's raised pad follows it

static int RaisedPads (const basetext::Doc &d, std::vector<int> *at = nullptr)
{
	int n = 0;
	for (size_t i = 0; i < d.objects.size (); i++) {
		const basetext::Object &o = d.objects[i];
		if (o.keyword.compare (0, 4, "LPAD") != 0) continue;
		for (const std::string &l : o.lines)
			if (l.find ("RAISED") != std::string::npos) { n++; if (at) at->push_back ((int)i); }
	}
	return n;
}

TEST_CASE ("A launch mount keeps one raised pad on it", "[SyncMounts]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	basetext::Doc d;
	REQUIRE (basetext::Parse (basetext::NewBase ("Mount Test", 0, 0), d));
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Small, 200, 0, 0)); // (an ordinary pad: never touched)
	const std::string plain = basetext::ObjectsText ({ d.objects[0] });
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\launch_mount_medium", 0, 100, 30));
	basekit::SyncMounts (d, c);
	std::vector<int> at;
	REQUIRE (RaisedPads (d, &at) == 1);
	double x, z, rot;
	REQUIRE (basetext::Place (d.objects[at[0]], x, z, rot));
	CHECK (x == Approx (0)); CHECK (z == Approx (100)); CHECK (rot == Approx (30));
	const std::string text = basetext::ObjectsText (d.objects);
	CHECK (text.find ("RAISED 6 7") != std::string::npos);
	CHECK (text.find ("SCALE 1 1 1") != std::string::npos);
	basekit::SyncMounts (d, c);
	CHECK (basetext::ObjectsText (d.objects) == text); // (in step: unchanged)
	CHECK (basetext::ObjectsText ({ d.objects[0] }) == plain);

	// moved: the same pad (the same place in the list: its number) goes with it
	const int padAt = at[0];
	basetext::SetPlace (d.objects[1], 30, 130, 90);
	basekit::SyncMounts (d, c);
	at.clear ();
	REQUIRE (RaisedPads (d, &at) == 1);
	CHECK (at[0] == padAt);
	REQUIRE (basetext::Place (d.objects[at[0]], x, z, rot));
	CHECK (x == Approx (30)); CHECK (z == Approx (130)); CHECK (rot == Approx (90));

	// two mounts, the first deleted: the second's pad stays where it was in the list
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_mount_small", -300, 0, 0));
	basekit::SyncMounts (d, c);
	at.clear ();
	REQUIRE (RaisedPads (d, &at) == 2);
	const int second = at[1];
	std::string secondText = basetext::ObjectsText ({ d.objects[second] });
	CHECK (secondText.find ("RAISED 3 2.5") != std::string::npos);
	CHECK (secondText.find ("SCALE 0.6") != std::string::npos);
	d.objects.erase (d.objects.begin () + 1); // (the medium mount)
	basekit::SyncMounts (d, c);
	at.clear ();
	REQUIRE (RaisedPads (d, &at) == 1);
	REQUIRE (basetext::Place (d.objects[at[0]], x, z, rot));
	CHECK (x == Approx (-300));
	CHECK (basetext::ObjectsText ({ d.objects[0] }) == plain);

	// deleted: no raised pad left
	for (size_t i = 0; i < d.objects.size (); i++)
		if (d.objects[i].keyword == "MESH") { d.objects.erase (d.objects.begin () + i); break; }
	basekit::SyncMounts (d, c);
	CHECK (RaisedPads (d) == 0);
	CHECK (d.objects.size () == 1);
}

TEST_CASE ("A raised pad has no footprint of its own (its mount's)", "[SyncMounts]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	basetext::Doc d;
	REQUIRE (basetext::Parse (basetext::NewBase ("Mount Test", 0, 0), d));
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\launch_mount_small", 0, 0, 0));
	basekit::SyncMounts (d, c);
	REQUIRE (d.objects.size () == 2);
	std::vector<int> owner;
	auto r = basekit::Footprints (d, c, &owner);
	CHECK (r.size () == 1);
	CHECK (owner == std::vector<int> { 0 });
}
