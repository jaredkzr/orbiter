// [basebuilder] M5: the builder's pure parts (Src/Orbiter/Builder.h): footprint
// overlap, the placement rules, the undo stack, picking the ground under the mouse.

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Builder.h"
#include <cmath>
#include <fstream>
#include <sstream>

using Catch::Approx;

namespace {
struct Flat: builder::Ground {
	double slope = 0.0;
	bool water = false;
	bool Water (double, double) const override { return water; }
	double SlopeDeg (const basekit::Rect &) const override { return slope; }
};
basetext::Doc Base0 ()
{
	basetext::Doc d;
	basetext::Parse (basetext::NewBase ("Rule Base", -33.35, 41.2), d);
	return d;
}
basekit::Catalogue Kit ()
{
	basekit::Catalogue c;
	c.Load (KIT_CFG);
	return c;
}
} // namespace

TEST_CASE ("Footprints overlap", "[Overlap]")
{
	basekit::Rect a { 0, 0, 5, 5, 0 };
	CHECK (builder::Overlap (a, { 9, 0, 5, 5, 0 }));
	CHECK_FALSE (builder::Overlap (a, { 11, 0, 5, 5, 0 }));
	CHECK (builder::Overlap (a, { 11.5, 0, 5, 5, 45 }));   // (its corner reaches 12.07)
	CHECK_FALSE (builder::Overlap (a, { 12.5, 0, 5, 5, 45 }));
	CHECK_FALSE (builder::Overlap (a, { 10, 0, 5, 5, 0 })); // (touching edges)
	CHECK (builder::Overlap ({ 0, 0, 50, 2, 30 }, { 0, 0, 2, 50, 0 })); // (a cross)
}

TEST_CASE ("Rules: another piece", "[RulesOverlap]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Base0 ();
	Flat g;
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\office", 0, 0, 0));
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\office", 3, 2, 10));
	builder::Check k = builder::Rules (d, 1, c, g, {});
	CHECK (k.v == builder::BAD);
	CHECK (k.why.find ("office") != std::string::npos);
	basetext::SetPlace (d.objects[1], 40, 40, 0);
	CHECK (builder::Rules (d, 1, c, g, {}).v == builder::OK);
}

TEST_CASE ("Rules: a ship", "[RulesShip]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Base0 ();
	Flat g;
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\office", 0, 0, 0));
	const basekit::Piece *p = c.Find ("office");
	REQUIRE (p);
	double reach = 0.5 * std::hypot (p->hi[0] - p->lo[0], p->hi[2] - p->lo[2]) + std::hypot (0.5 * (p->hi[0] + p->lo[0]), 0.5 * (p->hi[2] + p->lo[2]));
	builder::Ship s { { reach + 5 + 8, 0, 8, 8, 0 }, "GL-01" }; // (5 m from its footprint at most)
	builder::Check k = builder::Rules (d, 0, c, g, { s });
	CHECK (k.v == builder::BAD);
	CHECK (k.why.find ("GL-01") != std::string::npos);
	s.rect.x = reach + builder::SHIP_MARGIN + 8 + 5;
	CHECK (builder::Rules (d, 0, c, g, { s }).v == builder::OK);
}

TEST_CASE ("Rules: water and slopes", "[RulesWater][RulesSlope]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Base0 ();
	Flat g;
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Medium, 0, 0, 0));
	g.water = true;
	builder::Check k = builder::Rules (d, 0, c, g, {});
	CHECK (k.v == builder::BAD);
	CHECK (k.why == "open sea");
	g.water = false;
	g.slope = 20;
	k = builder::Rules (d, 0, c, g, {});
	CHECK (k.v == builder::WARN);
	CHECK (k.why.find ("steep") != std::string::npos);
	g.slope = 10;
	CHECK (builder::Rules (d, 0, c, g, {}).v == builder::OK);
}

TEST_CASE ("Rules: a runway and its lights", "[RulesPadAndLights]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Base0 ();
	Flat g;
	d.objects.push_back (basetext::MakeRunway (0, 0, 90, 2000, 60));
	d.objects.push_back (basetext::MakeRunwayLights (0, 0, 90, 2000, 60));
	CHECK (builder::Rules (d, 0, c, g, {}).v == builder::OK);
	CHECK (builder::Rules (d, 1, c, g, {}).v == builder::OK);
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Small, 0, 300, 0)); // (on the runway: heading 90 runs along z)
	CHECK (builder::Rules (d, 2, c, g, {}).v == builder::BAD);
}

TEST_CASE ("Undo and redo", "[UndoRedo][UndoAfterRefusal][UndoMax]")
{
	builder::Stack s;
	CHECK_FALSE (s.CanUndo ());
	s.Push ("A"); s.Push ("B"); s.Push ("C");
	CHECK (s.CanUndo ());
	CHECK (s.Undo ("C") == "B");
	CHECK (s.Undo ("B") == "A");
	CHECK_FALSE (s.CanUndo ());
	CHECK (s.CanRedo ());
	CHECK (s.Redo ("A") == "B");
	s.Push ("D");
	CHECK_FALSE (s.CanRedo ());
	CHECK (s.Undo ("D") == "B");

	builder::Stack r; // (a refused edit pushes nothing)
	r.Push ("A"); r.Push ("B");
	CHECK (r.Undo ("B") == "A");

	builder::Stack m;
	for (int i = 0; i <= builder::UNDO_MAX; i++) m.Push (std::to_string (i));
	int n = 0;
	std::string cur = std::to_string (builder::UNDO_MAX);
	while (m.CanUndo ()) cur = m.Undo (cur), n++;
	CHECK (n == builder::UNDO_MAX - 1); // (UNDO_MAX states kept: UNDO_MAX - 1 steps back)
	CHECK (cur == "1");
}

TEST_CASE ("Picking the ground", "[PickFlat][PickMiss][PickHill]")
{
	Vector hit;
	auto plane = [](const Vector &p) { return p.y; };
	REQUIRE (builder::PickGround (Vector (0, 100, 0), Vector (1, -1, 0).unit (), plane, 5000, hit));
	CHECK (hit.x == Approx (100).margin (0.05));
	CHECK (hit.y == Approx (0).margin (0.05));
	CHECK_FALSE (builder::PickGround (Vector (0, 100, 0), Vector (1, 1, 0).unit (), plane, 5000, hit));
	auto hill = [](const Vector &p) { return p.y - (p.x > 40 && p.x < 60 ? 60.0 : 0.0); };
	REQUIRE (builder::PickGround (Vector (0, 100, 0), Vector (1, -1, 0).unit (), hill, 5000, hit));
	CHECK (hit.x == Approx (40).margin (0.06));
	CHECK_FALSE (builder::PickGround (Vector (0, 100, 0), Vector (1, -1, 0).unit (), plane, 50, hit)); // (beyond maxDist)
}

TEST_CASE ("A runway's lights", "[RunwayLights]")
{
	basetext::Doc d = Base0 ();
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\office", 300, 0, 0));
	d.objects.push_back (basetext::MakeRunway (0, 0, 90, 2000, 60));
	d.objects.push_back (basetext::MakeRunway (0, 500, 90, 2000, 60));
	d.objects.push_back (basetext::MakeRunwayLights (0, 0, 90, 2000, 60));
	CHECK (builder::RunwayLights (d, 1) == 3);
	CHECK (builder::RunwayLights (d, 2) == -1); // (no lights of its own)
	CHECK (builder::RunwayLights (d, 0) == -1); // (not a runway)
	CHECK (builder::RunwayLights (d, 9) == -1);
}

// [basebuilder] M5 review C1: stock bases stack old objects on each other; a
// piece already overlapping another may still be moved, as long as it overlaps
// nothing new
TEST_CASE ("Rules: overlaps already there", "[RulesBefore]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Base0 ();
	Flat g;
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\office", 0, 0, 0));
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\office", 3, 2, 10)); // (on the first, as stock bases are)
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\office", 200, 0, 0));
	basetext::Doc before (d);
	basetext::SetPlace (d.objects[1], 4, 2, 10);
	CHECK (builder::Rules (d, 1, c, g, {}).v == builder::BAD); // (without the list before: as for a new piece)
	CHECK (builder::Rules (d, 1, c, g, {}, &before).v == builder::OK);
	basetext::SetPlace (d.objects[1], 198, 0, 0); // (onto the third: new)
	builder::Check k = builder::Rules (d, 1, c, g, {}, &before);
	CHECK (k.v == builder::BAD);
	CHECK (k.why.find ("office") != std::string::npos);
}

// [basebuilder] M5 review I1: turning, deleting and undoing are checked
// against parked ships too: any piece added, changed or removed next to one
TEST_CASE ("Ships: a changed list", "[ShipCheck]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Base0 ();
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\office", 0, 0, 0));
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\office", 300, 0, 0));
	std::vector<builder::Ship> ships { { { 0, 20, 8, 8, 0 }, "GL-01" } }; // (the office reaches z 8; the ship and its margin from 2)
	basetext::Doc removed (d);
	removed.objects.erase (removed.objects.begin ());
	builder::Check k = builder::ShipCheck (d, removed, c, ships);
	CHECK (k.v == builder::BAD);
	CHECK (k.why == "a ship is there: GL-01");
	CHECK (builder::ShipCheck (removed, d, c, ships).v == builder::BAD); // (put back: an undo of the delete)
	basetext::Doc far (d);
	far.objects.erase (far.objects.begin () + 1); // (the one far from the ship)
	CHECK (builder::ShipCheck (d, far, c, ships).v == builder::OK);
	CHECK (builder::ShipCheck (d, d, c, ships).v == builder::OK);
}

// [basebuilder] M5 review I2, M5: big stock bases spread their pieces km from
// their origin: ships are looked for out to their farthest piece and 1 km more,
// and a base is framed at its pieces' middle
TEST_CASE ("A base's reach and middle", "[ShipRange][Middle]")
{
	std::vector<basekit::Rect> r { { 7400, 0, 50, 50, 0 }, { 7600, 200, 100, 30, 0 } };
	CHECK (builder::ShipRange (r) == Approx (std::hypot (7600.0, 200.0) + std::hypot (100.0, 30.0) + 1000)); // (the farthest corner's reach)
	CHECK (builder::ShipRange ({}) == Approx (1000));
	double x, z;
	builder::Middle (r, x, z);
	CHECK (x == Approx (7500));
	CHECK (z == Approx (100));
	builder::Middle ({}, x, z);
	CHECK (x == 0);
	CHECK (z == 0);
}

// [basebuilder] M7: floating bases
namespace {
basetext::Doc Float0 ()
{
	basetext::Doc d;
	basetext::Parse (basetext::NewFloatingBase ("Sky", 105.0, -5.0, 55000.0), d);
	return d;
}
}

TEST_CASE ("Rules: a floating base", "[FloatingRules]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Float0 ();
	Flat g;
	g.water = true, g.slope = 40.0; // (the ground far below: neither counts)
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Small, 40, 0, 0)); // (corners at 68 m)
	builder::Check k = builder::Rules (d, 1, c, g, {});
	CHECK (k.v == builder::OK);
	CHECK (k.why == "");
	basetext::SetPlace (d.objects[1], 60, 0, 0); // (centre on, corners at 87 m: over the rim)
	k = builder::Rules (d, 1, c, g, {});
	CHECK (k.v == builder::BAD);
	CHECK (k.why == "off the deck");
	basetext::SetPlace (d.objects[1], 100, 0, 0);
	CHECK (builder::Rules (d, 1, c, g, {}).why == "off the deck");
	basetext::SetPlace (d.objects[1], 40, 0, 0);
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_aerostat", 100, 0, 0));
	k = builder::Rules (d, 2, c, g, {});
	CHECK (k.v == builder::BAD);
	CHECK (k.why == "overlaps space_aerostat");
	basetext::SetPlace (d.objects[2], 400, 0, 0);
	CHECK (builder::Rules (d, 2, c, g, {}).v == builder::OK);
	// a pad on the second deck
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Small, 400, 30, 0));
	CHECK (builder::Rules (d, 3, c, g, {}).v == builder::OK);
	// an aerostat with a ship on its deck: not moved
	builder::Ship s { { 0, 0, 10, 10, 0 }, "F1" };
	CHECK (builder::Rules (d, 0, c, g, { s }).why == "a ship is there: F1");
}

TEST_CASE ("Whole-list changes keep the decks", "[DeckCheck]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Float0 ();
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Small, 30, 0, 0));
	CHECK (builder::DeckCheck (d, c).v == builder::OK);
	basetext::Doc none = d;
	none.objects.erase (none.objects.begin ());
	none.objects.clear ();
	builder::Check k = builder::DeckCheck (none, c);
	CHECK (k.v == builder::BAD);
	CHECK (k.why == "a floating base keeps one aerostat");
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_aerostat", 400, 0, 0));
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Small, 400, 0, 0));
	CHECK (builder::DeckCheck (d, c).v == builder::OK);
	basetext::Doc gone = d;
	gone.objects.erase (gone.objects.begin () + 2); // (the second aerostat, its pad left)
	k = builder::DeckCheck (gone, c);
	CHECK (k.v == builder::BAD);
	CHECK (k.why == "pieces would be off a deck");
	basetext::Doc ground = Base0 ();
	CHECK (builder::DeckCheck (ground, c).v == builder::OK);
}

TEST_CASE ("Stock Aphrodite is on its deck", "[FloatingStock]")
{
	basekit::Catalogue c = Kit ();
	std::ifstream f (APHRODITE_CFG);
	REQUIRE (f.good ());
	std::stringstream ss;
	ss << f.rdbuf ();
	basetext::Doc d;
	REQUIRE (basetext::Parse (ss.str (), d));
	CHECK (basetext::Floating (d));
	CHECK (builder::DeckCheck (d, c).v == builder::OK);
	Flat g;
	for (int i = 0; i < (int)d.objects.size (); i++)
		CHECK (builder::Rules (d, i, c, g, {}, &d).why != "off the deck");
	std::string before = basetext::Write (d);
	basetext::SyncDecks (d);
	CHECK (basetext::Write (d) == before);
}

TEST_CASE ("A floating base's default altitude: the 1-bar level", "[OneBar]")
{
	// (Venus-like: 92 bar at the mean radius, 15.9 km scale height)
	auto venus = [](double alt) { return 9.2e6 * std::exp (-alt / 15900.0); };
	CHECK (builder::OneBarAltitude (venus, 200e3) == Approx (15900.0 * std::log (9.2e6 / 101325.0)).margin (10.0));
	// (a gas giant: its mean radius at 1 bar)
	auto jupiter = [](double alt) { return 101325.0 * std::exp (-alt / 27000.0); };
	CHECK (builder::OneBarAltitude (jupiter, 1000e3) == Approx (0.0).margin (10.0));
	// (thin air, none: no 1-bar level)
	auto mars = [](double alt) { return 600.0 * std::exp (-alt / 11000.0); };
	CHECK (builder::OneBarAltitude (mars, 200e3) < 0.0);
	CHECK (builder::OneBarAltitude ([](double) { return 0.0; }, 200e3) < 0.0);
}

TEST_CASE ("Rules: roads", "[RulesRoad]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Base0 ();
	Flat g;
	d.objects.push_back (basetext::MakePad (basetext::PadSize::Small, 0, 0, 0));
	d.objects.push_back (basetext::MakeRoad (0, 0, 0, 200, 8)); // (along x, through the pad)
	CHECK (builder::Rules (d, 1, c, g, {}).v == builder::OK);
	CHECK (builder::Rules (d, 0, c, g, {}).v == builder::OK);  // (a pad on a road)
	d.objects.push_back (basetext::MakeRoad (50, 0, 90, 100, 8)); // (across the first)
	CHECK (builder::Rules (d, 2, c, g, {}).v == builder::OK);
	d.objects.push_back (basetext::MakeRunway (0, 0, 90, 2000, 60)); // (across both)
	CHECK (builder::Rules (d, 1, c, g, {}).v == builder::OK);
	CHECK (builder::Rules (d, 3, c, g, {}).v == builder::BAD);   // (the runway on the pad, as before)
	d.objects.erase (d.objects.begin () + 3);
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\hangar", 80, 30, 0)); // (on the first road)
	builder::Check k = builder::Rules (d, 3, c, g, {});
	CHECK (k.v == builder::BAD);
	CHECK (k.why.find ("ROAD") != std::string::npos);
	CHECK (builder::Rules (d, 1, c, g, {}).v == builder::BAD); // (a road on a piece)
}

TEST_CASE ("Rules: a walkway between two aerostats", "[WalkwayRules]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Float0 ();
	Flat g;
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_aerostat", 0, 320, 0));
	basetext::SyncDecks (d);
	std::vector<basetext::Deck> k = basetext::Decks (d);
	std::vector<basetext::Object> w;
	REQUIRE (basetext::MakeWalkway (d, k[0], k[1], w));
	for (basetext::Object &o : w) d.objects.push_back (o);
	for (int i = 2; i < (int)d.objects.size (); i++) {
		INFO (i);
		CHECK (builder::Rules (d, i, c, g, {}).v == builder::OK); // (off the decks, over the rims: a walkway's place)
	}
	CHECK (builder::DeckCheck (d, c).v == builder::OK);
	// an aerostat moved or turned under its walkway: refused
	basetext::Doc before = d;
	basetext::SetPlace (d.objects[0], 10, 0, 0);
	builder::Check m = builder::Rules (d, 0, c, g, {}, &before);
	CHECK (m.v == builder::BAD);
	CHECK (m.why == "a walkway is attached");
	d = before;
	basetext::SetPlace (d.objects[1], 0, 320, 20);
	CHECK (builder::Rules (d, 1, c, g, {}, &before).why == "a walkway is attached");
	// an aerostat with no walkway moves freely
	d = before;
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_aerostat", 700, 0, 0));
	basetext::Doc b2 = d;
	basetext::SetPlace (d.objects.back (), 720, 0, 0);
	CHECK (builder::Rules (d, (int)d.objects.size () - 1, c, g, {}, &b2).v == builder::OK);
	// an aerostat deleted: its walkway goes, the rest stays on the decks
	d = before;
	d.objects.erase (d.objects.begin () + 1);
	basetext::DropOrphanWalkways (d);
	CHECK (d.objects.size () == 1);
	CHECK (builder::DeckCheck (d, c).v == builder::OK);
}

namespace {
// a piece's port k in the base frame (as basekit::Footprints turns it)
void PortAt (const basetext::Object &o, const basekit::Catalogue &c, int k, double &x, double &z, double &dx, double &dz)
{
	const basekit::Piece *p = basekit::PieceOf (o, c);
	REQUIRE (p);
	REQUIRE (k < (int)p->ports.size ());
	double ox, oz, rot;
	REQUIRE (basetext::Place (o, ox, oz, rot));
	const double a = rot * 3.14159265358979323846 / 180.0, ca = std::cos (a), sa = std::sin (a);
	const basekit::Port &q = p->ports[k];
	x = ox + ca * q.x - sa * q.z, z = oz + sa * q.x + ca * q.z;
	dx = ca * q.dx - sa * q.dz, dz = sa * q.dx + ca * q.dz;
}
} // namespace

TEST_CASE ("Corridors snap to doors and to each other", "[Snap]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Base0 ();
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_hab_moon", 0, 0, 0));
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_corridor_s8_moon", 0, 17.6, 3));
	const int hab = (int)d.objects.size () - 2, cor = hab + 1;
	double x = 0, z = 17.6, rot = 3;
	REQUIRE (builder::Snap (d, cor, c, x, z, rot));
	CHECK (x == Approx (0).margin (1e-6));
	CHECK (z == Approx (16.7));
	CHECK (std::fmod (rot + 360.0, 360.0) == Approx (0).margin (1e-6));
	basetext::SetPlace (d.objects[cor], x, z, rot);
	double hx, hz, hdx, hdz, px, pz, pdx, pdz;
	PortAt (d.objects[hab], c, 0, hx, hz, hdx, hdz);
	PortAt (d.objects[cor], c, 0, px, pz, pdx, pdz);
	CHECK (std::hypot (px - hx, pz - hz) < 0.001);
	CHECK (pdx * hdx + pdz * hdz == Approx (-1));
	// 5 m off: left where it is
	x = 5, z = 20, rot = 0;
	CHECK_FALSE (builder::Snap (d, cor, c, x, z, rot));
	CHECK (x == 5);
	// another height (a Europa hab's door at 4.3 m): no snap
	basetext::Doc e = Base0 ();
	e.objects.push_back (basetext::MakeMesh ("BaseKit\\space_hab_europa", 0, 0, 0));
	e.objects.push_back (basetext::MakeMesh ("BaseKit\\space_corridor_s8_moon", 0, 17.6, 3));
	x = 0, z = 17.6, rot = 3;
	CHECK_FALSE (builder::Snap (e, (int)e.objects.size () - 1, c, x, z, rot));
	// a chain: the corridor, a bend on its free end, a second straight on the bend
	basetext::SetPlace (d.objects[cor], 0, 16.7, 0);
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_corridor_bend_moon", 0.5, 25.5, 10));
	const int bend = cor + 1;
	x = 0.5, z = 25.5, rot = 10;
	REQUIRE (builder::Snap (d, bend, c, x, z, rot));
	CHECK (x == Approx (0).margin (1e-6));
	CHECK (z == Approx (24.7));
	basetext::SetPlace (d.objects[bend], x, z, rot);
	PortAt (d.objects[bend], c, 1, px, pz, pdx, pdz);
	CHECK (px == Approx (4));
	CHECK (pz == Approx (24.7));
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_corridor_s8_moon", 8.5, 25, 268));
	const int s2 = bend + 1;
	x = 8.5, z = 25, rot = 268;
	REQUIRE (builder::Snap (d, s2, c, x, z, rot));
	CHECK (x == Approx (8));
	CHECK (z == Approx (24.7));
	basetext::SetPlace (d.objects[s2], x, z, rot);
	Flat g;
	for (int i : { hab, cor, bend, s2 }) {
		INFO (i);
		CHECK (builder::Rules (d, i, c, g, {}).v == builder::OK);
	}
	// the hab's door, taken by the first corridor: not offered to another
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_corridor_s8_moon", 0.5, 17, 0));
	x = 0.5, z = 17, rot = 0;
	if (builder::Snap (d, (int)d.objects.size () - 1, c, x, z, rot)) { // (it may snap elsewhere; never onto the taken door)
		basetext::SetPlace (d.objects.back (), x, z, rot);
		double ax, az, adx, adz, bx2, bz2, bdx, bdz;
		PortAt (d.objects.back (), c, 0, ax, az, adx, adz);
		PortAt (d.objects.back (), c, 1, bx2, bz2, bdx, bdz);
		CHECK (std::hypot (ax - hx, az - hz) > 0.01);
		CHECK (std::hypot (bx2 - hx, bz2 - hz) > 0.01);
	}
}

TEST_CASE ("A launch mount needs the ground", "[MountFloating]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Float0 ();
	Flat g;
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_mount_small", 20, 0, 0));
	builder::Check k = builder::Rules (d, 1, c, g, {});
	CHECK (k.v == builder::BAD);
	CHECK (k.why == "a launch mount needs the ground");
	k = builder::DeckCheck (d, c);
	CHECK (k.v == builder::BAD);
	CHECK (k.why == "a launch mount needs the ground");
	basetext::Doc e = Base0 ();
	e.objects.push_back (basetext::MakeMesh ("BaseKit\\space_mount_small", 20, 0, 0));
	CHECK (builder::Rules (e, 0, c, g, {}).v == builder::OK);
}

TEST_CASE ("A new walkway keeps the rules", "[WalkwayNew]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Float0 ();
	Flat g;
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_aerostat", 0, 320, 0));
	basetext::SyncDecks (d);
	std::vector<basetext::Deck> k = basetext::Decks (d);
	std::vector<basetext::Object> w;
	REQUIRE (basetext::MakeWalkway (d, k[0], k[1], w));
	basetext::Doc t (d);
	const int first = (int)t.objects.size ();
	t.objects.insert (t.objects.end (), w.begin (), w.end ());
	CHECK (builder::RulesFrom (t, first, c, g, {}).v == builder::OK);
	// a pad on the first deck's rim, where the walkway lands: refused
	basetext::Doc p (d);
	p.objects.push_back (basetext::MakePad (basetext::PadSize::Small, 0, 55, 0));
	basetext::Doc tp (p);
	const int fp = (int)tp.objects.size ();
	tp.objects.insert (tp.objects.end (), w.begin (), w.end ());
	builder::Check r = builder::RulesFrom (tp, fp, c, g, {});
	CHECK (r.v == builder::BAD);
	CHECK (r.why.find ("overlaps") == 0);
	// a ship on its line: refused
	builder::Ship s { { 0, 160, 8, 8, 0 }, "W1" };
	CHECK (builder::RulesFrom (t, first, c, g, { s }).why == "a ship is there: W1");
	// the same decks joined twice: refused
	std::vector<basetext::Object> w2;
	std::string err;
	CHECK_FALSE (basetext::MakeWalkway (t, k[0], k[1], w2, &err));
	CHECK (err == "those decks are already joined");
	CHECK_FALSE (basetext::MakeWalkway (t, k[1], k[0], w2, &err));
}

TEST_CASE ("A piece being placed snaps at any turn; a dragged one within 45 deg", "[SnapTurn]")
{
	basekit::Catalogue c = Kit ();
	basetext::Doc d = Base0 ();
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_hab_moon", 0, 0, 0));
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_corridor_s8_moon", 0, 16.7, 0)); // (free end at 0, 20.7, facing +z)
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_corridor_tee_moon", 0.4, 25.2, 0)); // (armed at 0 deg: its doors face x and +z)
	const int tee = 2;
	double x = 0.4, z = 25.2, rot = 0;
	CHECK_FALSE (builder::Snap (d, tee, c, x, z, rot)); // (dragged: 90 deg away)
	x = 0.4, z = 25.2, rot = 0;
	REQUIRE (builder::Snap (d, tee, c, x, z, rot, 180.0));
	CHECK (x == Approx (0).margin (1e-6));
	CHECK (z == Approx (24.7));
	CHECK (std::fabs (std::remainder (rot, 360.0)) == Approx (90)); // (a side door on the corridor; least turn)
	basetext::SetPlace (d.objects[tee], x, z, rot);
	Flat g;
	CHECK (builder::Rules (d, tee, c, g, {}).v == builder::OK);
	// a hab at the chain's end, armed at 0 deg: turned to face it
	d.objects.push_back (basetext::MakeMesh ("BaseKit\\space_hab_moon", 0, 41, 0));
	const int hab = 3;
	double hx = 0, hz = 41, hr = 0;
	REQUIRE (builder::Snap (d, hab, c, hx, hz, hr, 180.0));
	basetext::SetPlace (d.objects[hab], hx, hz, hr);
	CHECK (builder::Rules (d, hab, c, g, {}).v == builder::OK);
}
