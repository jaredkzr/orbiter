// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [catalogue] Creator mode's kit catalogue and kit model (Src/Orbiter/Creator/Kit.h,
// design 5 M2b), on the stock kit's five pilot parts (Parts/Stock):
// - the catalogue reads every type with its sizes and looks;
// - the pilot ship assembled through the model equals the golden definition
//   Tests/Kit/KitPilot/vessel.def (written by Utils/PartKit/pilotdef.py, which
//   follows the same rules);
// - a size change moves what hangs from the part and rebuilds the elements, and
//   changing back gives the golden again;
// - removing a part takes what hangs from it and its elements;
// - edited fields are tagged, kept through a rebuild, and go back to the kit's;
// - Save's copy fills in a ship whose parts name only their kit type and size;
// - a newer kit is offered, and taken only when asked, edits kept.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "Creator/Kit.h"
#include "Creator/Model.h"
#include "Creator/PartsAero.h" // [shape-edit]
#include "Creator/CockpitModel.h" // [cockpit]
#include "Creator/GuideModel.h" // [guided]
#include "Creator/StageModel.h" // [impl16]
#include "Creator/Tech.h" // [r19]
#include "Creator/Calc.h" // [r19]
#include "VesselDefCockpit.h" // [cockpit]
#include "ConvexGeometry.h" // [r19] (task 5.2: a root inside its host's hulls)
#include "ShapeGen.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace creator;
using Catch::Matchers::WithinAbs;
using vdef::Vec3;

namespace {
	const kit::Catalogue &Cat ()
	{
		static kit::Catalogue c;
		static bool loaded = false;
		if (!loaded) {
			std::vector<std::string> problems;
			REQUIRE (c.Load (SOURCE_DIR, &problems));
			for (auto &p : problems) WARN (p);
			loaded = true;
		}
		return c;
	}
	vdef::VesselDef Golden ()
	{
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/KitPilot/vessel.def", d, f));
		return d;
	}
	// a definition as plain JSON (key order not counted; 1 == 1.0)
	nlohmann::json Plain (const vdef::VesselDef &d) { return nlohmann::json::parse (vdef::ToJson (d).dump ()); }
	void RequireEqual (const vdef::VesselDef &a, const vdef::VesselDef &b)
	{
		nlohmann::json ja = Plain (a), jb = Plain (b);
		nlohmann::json diff = nlohmann::json::diff (jb, ja);
		std::string s = diff.dump ();
		if (s.size () > 4000) s = s.substr (0, 4000) + " ...";
		INFO ("the model's against the golden (JSON patch): " + s);
		REQUIRE (ja == jb);
	}
	const double LEG_Z = 0.75, LEG_AZ[4] = { 112.5, 22.5, 292.5, 202.5 }; // (as pilotdef.py)

	// the pilot ship, assembled as the Build workbench would: tank, engine under it, decoupler and pod
	// on top, four legs on the tank's aft skirt
	vdef::VesselDef Pilot ()
	{
		const kit::Catalogue &c = Cat ();
		vdef::VesselDef d;
		d.className = "KitPilot";
		d.meta.title = "Kit pilot ship";
		d.meta.description = "The five pilot parts of the stock kit: crew pod, stack decoupler, 3.0 m tank, large kerosene engine, four landing legs";
		d.meta.author = "Utils/PartKit/pilotdef.py";
		std::string err;
		kit::Attach a;
		REQUIRE (kit::AddPart (d, c, { "Stock/tank", "30x06", "painted", "tank" }, a, &err) == "tank");
		a.mode = kit::Attach::NODE;
		a.parent = "tank"; a.parentNode = "aft";
		REQUIRE (kit::AddPart (d, c, { "Stock/engine_kero_l", "30", "", "engine" }, a, &err) == "engine");
		a.parentNode = "fwd";
		REQUIRE (kit::AddPart (d, c, { "Stock/decoupler", "20", "", "decoupler" }, a, &err) == "decoupler");
		a.parent = "decoupler";
		REQUIRE (kit::AddPart (d, c, { "Stock/pod", "20", "", "pod" }, a, &err) == "pod");
		kit::Attach s;
		s.mode = kit::Attach::SURFACE;
		s.parent = "tank";
		for (int i = 0; i < 4; i++) {
			double az = LEG_AZ[i] * 3.14159265358979323846 / 180.0;
			s.pos = Vec3{ 1.5 * std::cos (az), 1.5 * std::sin (az), LEG_Z };
			s.normal = Vec3{ std::cos (az), std::sin (az), 0 };
			std::string id = "leg" + std::to_string (i + 1);
			INFO (err);
			REQUIRE (kit::AddPart (d, c, { "Stock/leg", "l", "", id, "legs" }, s, &err) == id);
		}
		return d;
	}
	const vdef::Part &P (const vdef::VesselDef &d, const char *id) { const vdef::Part *p = d.FindPart (id); REQUIRE (p); return *p; }
	const vdef::Tank &T (const vdef::VesselDef &d, const char *id) { const vdef::Tank *t = d.FindTank (id); REQUIRE (t); return *t; }
}

TEST_CASE ("The catalogue reads the kit's types, sizes and looks", "[catalogue]")
{
	const kit::Catalogue &c = Cat ();
	for (const char *t : { "Stock/pod", "Stock/decoupler", "Stock/tank", "Stock/engine_kero_l", "Stock/leg" }) {
		INFO (t);
		REQUIRE (c.Find (t));
	}
	const kit::Type &tank = *c.Find ("Stock/tank");
	CHECK (tank.category == "Tanks");
	CHECK (tank.version >= 1);
	CHECK (tank.sizes.size () >= 3);
	CHECK (tank.FindSize ("30x12"));
	CHECK (tank.DefaultLook () == "painted");
	CHECK (tank.HasLook ("insulated"));
	// a look's values chosen (perLook)
	auto e = c.Entry (tank, "30x06", "insulated");
	CHECK (e["mesh"] == "Kit/Stock/tank_30x06_i");
	CHECK (e["mass"].get<double> () > c.Entry (tank, "30x06", "painted")["mass"].get<double> ());
	CHECK (c.Entry (tank, "nosuch").is_null ());
	CHECK (c.Density ("Stock", "kerosene") > 900);
	CHECK (c.Family (*c.Find ("Stock/engine_kero_l"), c.Entry (*c.Find ("Stock/engine_kero_l"), "30"))["ispVac"] == 340);
	CHECK (c.Find ("Stock/leg")->DefaultLook ().empty ());
	// (a type added to the catalogue: anything the format describes)
	kit::Catalogue x;
	std::string err;
	CHECK_FALSE (x.AddType ("Mine", nlohmann::ordered_json::parse ("{\"type\": \"t\"}"), &err));
	CHECK (x.AddType ("Mine", nlohmann::ordered_json::parse ("{\"type\": \"t\", \"version\": 3, \"sizes\": [{\"id\": \"a\"}]}"), &err));
	CHECK (x.Find ("Mine/t")->version == 3);
}

TEST_CASE ("The pilot ship assembled through the model equals the golden definition", "[catalogue]")
{
	vdef::VesselDef d = Pilot ();
	if (const char *w = getenv ("CREATOR_KIT_WRITE")) vdef::WriteFile (w, d); // (to compare by eye)
	RequireEqual (d, Golden ());
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL (vdef::ToString (x));
	// every element carries the part it came from
	for (auto &t : d.thrusters) CHECK (t.extra.contains ("from"));
	for (auto &t : d.tanks) CHECK (t.extra.contains ("from"));
	for (auto &a : d.animations) CHECK (a.extra.contains ("from"));
	CHECK (d.cockpit.cameraExtra.contains ("from"));
}

TEST_CASE ("A size change moves what hangs from the part and rebuilds the elements", "[catalogue]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = Pilot ();
	const double cap0 = T (d, "main").capacity;
	const Vec3 leg0 = P (d, "leg3").pos, legRot0 = P (d, "leg3").rot;
	std::string err;
	REQUIRE (kit::SetSize (d, c, "tank", "30x12", &err));
	CHECK (P (d, "tank").mesh == "Kit/Stock/tank_30x12_p");
	CHECK_THAT (P (d, "tank").mass, WithinAbs (c.Entry (*c.Find ("Stock/tank"), "30x12", "painted")["mass"].get<double> (), 1e-9));
	// above the tank: moved up by 6 m; below it and on it: where they were
	CHECK_THAT (P (d, "decoupler").pos[2], WithinAbs (12.0, 1e-9));
	CHECK_THAT (P (d, "pod").pos[2], WithinAbs (12.26, 1e-9));
	CHECK (P (d, "engine").pos == Vec3{ 0, 0, 0 });
	CHECK (P (d, "leg3").pos == leg0);
	CHECK (P (d, "leg3").rot == legRot0);
	// the elements made again: the store holds the longer tank's propellant, ids kept, the attitude
	// groups worked out about the new centre of gravity, the pod's jets placed with it
	CHECK (T (d, "main").capacity > 2 * cap0);
	CHECK (d.FindThruster ("main"));
	CHECK (d.FindThruster ("main")->tank == "main");
	CHECK (d.groups.main == std::vector<std::string>{ "main" });
	CHECK (d.groups.rcs.at ("pitchup").size () == 4);
	vdef::VesselDef r = vdef::Resolved (d);
	CHECK_THAT (r.FindThruster ("r1a")->pos[2], WithinAbs (12.26 + 0.4501, 1e-6));
	CHECK (*d.size > *Golden ().size);
	// ] and [ step through the sizes; back to the medium tank: the golden ship again
	REQUIRE (kit::StepSize (d, c, "tank", -1, &err));
	CHECK (kit::KitType (d, "tank") == "Stock/tank");
	RequireEqual (d, Golden ());
	// a look: the insulated tank (hydrogen: a store of its own, the kerosene engine without one)
	REQUIRE (kit::SetLook (d, c, "tank", "insulated", &err));
	CHECK (P (d, "tank").mesh == "Kit/Stock/tank_30x06_i");
	CHECK (d.FindTank ("main"));
	CHECK (d.FindThruster ("main")->tank.empty ());
	CHECK_FALSE (kit::SetSize (d, c, "tank", "99x99", &err));
	CHECK (kit::SetSize (d, c, "leg1", "s", &err)); // (a small leg: its foot nearer)
	CHECK (P (d, "leg1").mesh == "Kit/Stock/leg_s");
}

TEST_CASE ("Removing a part takes what hangs from it and its elements", "[catalogue]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = Pilot ();
	auto gone = kit::RemovePart (d, c, "decoupler");
	CHECK (gone == std::vector<std::string>{ "decoupler", "pod" });
	CHECK (d.parts.size () == 6);
	CHECK_FALSE (d.FindTank ("rcs"));
	CHECK (d.thrusters.size () == 1);
	CHECK (d.groups.rcs.empty ());
	CHECK (d.cockpit.cameraPart.empty ());
	CHECK (d.lights.empty ());
	CHECK (d.FindAnimation ("deploy"));
	// the legs: their touchdown points, animation and action go with the last of them
	for (const char *l : { "leg1", "leg2", "leg3" }) kit::RemovePart (d, c, l);
	CHECK (d.gear.sets.size () == 2);
	kit::RemovePart (d, c, "leg4");
	CHECK_FALSE (d.FindAnimation ("deploy"));
	CHECK_FALSE (d.FindAction ("gear"));
	REQUIRE (d.gear.sets.size () == 1);
	CHECK (d.gear.sets[0].id == "base");
	// a user's own element stays
	vdef::Thruster mine;
	mine.id = "mine"; mine.thrust = 10; mine.isp = 3000;
	d.thrusters.push_back (mine);
	d.groups.main.push_back ("mine");
	kit::RemovePart (d, c, "engine");
	CHECK (d.thrusters.size () == 1);
	CHECK (d.groups.main == std::vector<std::string>{ "mine" });
}

TEST_CASE ("Edited fields are tagged, kept through rebuilds, and go back to the kit's", "[catalogue]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = Pilot ();
	CHECK (kit::TrackEdits (d, c) == 0); // (as made: nothing edited)
	// the author edits the tank's mass and the engine's thrust (as the inspector does)
	const_cast<vdef::Part *> (d.FindPart ("tank"))->mass = 1500;
	for (auto &t : d.thrusters) if (t.id == "main") t.thrust = 900000;
	for (auto &t : d.tanks) if (t.id == "rcs") t.initial = 0.5; // (not a kit value: kept, no tag)
	CHECK (kit::TrackEdits (d, c) == 2);
	CHECK (kit::Edited (d, "parts/tank") == std::vector<std::string>{ "mass" });
	CHECK (kit::Edited (d, "thrusters/main") == std::vector<std::string>{ "thrust" });
	// kept through a size change (and the rebuild)
	std::string err;
	REQUIRE (kit::SetSize (d, c, "tank", "30x03", &err));
	CHECK (P (d, "tank").mass == 1500);
	CHECK (d.FindThruster ("main")->thrust == 900000);
	CHECK (T (d, "rcs").initial == 0.5);
	REQUIRE (kit::SetSize (d, c, "tank", "30x06", &err));
	// back to the kit's values
	REQUIRE (kit::BackToKit (d, c, "parts/tank", "mass"));
	CHECK (P (d, "tank").mass == 1140);
	CHECK (kit::Edited (d, "parts/tank").empty ());
	REQUIRE (kit::BackToKit (d, c, "thrusters/main"));
	CHECK (d.FindThruster ("main")->thrust == 1100000);
	for (auto &t : d.tanks) if (t.id == "rcs") t.initial = 1.0;
	RequireEqual (d, Golden ());
}

TEST_CASE ("Tagging edits leaves the parts and elements where they are", "[catalogue]")
{
	// [impl15] Edited () tags a kit ship's edits (TrackEdits) before each commit, while the hangar's
	// panels still hold pointers into the definition: the tags go in place, nothing is made anew
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = Pilot ();
	const vdef::Part *tank = d.FindPart ("tank");
	vdef::Thruster *main = nullptr;
	for (auto &t : d.thrusters) if (t.id == "main") main = &t;
	REQUIRE (tank);
	REQUIRE (main);
	const vdef::Part *parts0 = d.parts.data ();
	const vdef::Thruster *thr0 = d.thrusters.data ();
	const_cast<vdef::Part *> (tank)->mass = 1500;
	main->thrust = 900000;
	vdef::VesselDef copy = d;
	CHECK (kit::TrackEdits (d, c) == 2);
	CHECK (d.parts.data () == parts0);
	CHECK (d.thrusters.data () == thr0);
	CHECK (d.FindPart ("tank") == tank);
	CHECK (kit::Edited (d, "parts/tank") == std::vector<std::string>{ "mass" });
	CHECK (kit::Edited (d, "thrusters/main") == std::vector<std::string>{ "thrust" });
	CHECK (main->thrust == 900000);
	// the same definition as made anew
	CHECK (kit::TrackEdits (copy, c) == 2);
	CHECK (vdef::Write (d) == vdef::Write (copy));
	// and back: the tags go, in place too
	const_cast<vdef::Part *> (tank)->mass = 1140;
	CHECK (kit::TrackEdits (d, c) == 1);
	CHECK (d.parts.data () == parts0);
	CHECK (kit::Edited (d, "parts/tank").empty ());
}

TEST_CASE ("Save copies the kit's values into a ship that names only its parts", "[catalogue]")
{
	const kit::Catalogue &c = Cat ();
	// the pilot ship written by hand, tersely: each part its kit type, size and place
	std::string text = R"({ "format": 1, "class": "KitPilot",
		"meta": { "title": "Kit pilot ship", "description": "The five pilot parts of the stock kit: crew pod, stack decoupler, 3.0 m tank, large kerosene engine, four landing legs", "author": "Utils/PartKit/pilotdef.py" },
		"parts": [
			{ "id": "tank", "kit": { "type": "Stock/tank", "size": "30x06", "look": "painted" } },
			{ "id": "engine", "attach": { "to": "tank", "node": "aft", "at": "fwd" }, "kit": { "type": "Stock/engine_kero_l", "size": "30" } },
			{ "id": "decoupler", "attach": { "to": "tank", "node": "fwd", "at": "aft" }, "kit": { "type": "Stock/decoupler", "size": "20" } },
			{ "id": "pod", "attach": { "to": "decoupler", "node": "fwd", "at": "aft" }, "kit": { "type": "Stock/pod" } })";
	for (int i = 0; i < 4; i++) {
		double az = LEG_AZ[i] * 3.14159265358979323846 / 180.0;
		char buf[512];
		snprintf (buf, sizeof (buf), R"(, { "id": "leg%d", "attach": { "to": "tank", "surface": { "pos": [%.5f, %.5f, 0.75], "normal": [%.6f, %.6f, 0] } }, "kit": { "type": "Stock/leg", "size": "l", "sym": "legs" } })",
			i + 1, 1.5 * std::cos (az), 1.5 * std::sin (az), std::cos (az), std::sin (az));
		text += buf;
	}
	text += "] }";
	vdef::VesselDef d;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::Parse (text, d, f));
	std::vector<std::string> notes;
	CHECK (kit::CopyKitValues (d, c, &notes) == 8);
	CHECK (notes.empty ());
	RequireEqual (d, Golden ());
	// a type that is not installed: noted, the part left as the ship has it
	d.parts[0].extra["kit"]["type"] = "Gone/tank";
	CHECK (kit::CopyKitValues (d, c, &notes) == 0);
	CHECK (notes.size () == 1);
	CHECK (d.FindTank ("main")); // (its elements kept: nothing can make them again)
}

TEST_CASE ("A newer kit is offered and taken only when asked", "[catalogue]")
{
	kit::Catalogue c = Cat ();
	vdef::VesselDef d = Pilot ();
	CHECK (kit::NewerKit (d, c).empty ());
	// the kit's tank revised: version 2, the medium tank heavier
	nlohmann::ordered_json tf = c.Find ("Stock/tank")->data;
	tf["version"] = 2;
	for (auto &s : tf["sizes"]) if (s["id"] == "30x06") s["mass"]["painted"] = 1200;
	REQUIRE (c.AddType ("Stock", tf));
	// unchanged until asked
	kit::Rewire (d, c);
	CHECK (P (d, "tank").mass == 1140);
	CHECK (kit::TrackEdits (d, c) == 0); // (an older part's values are not edits)
	auto nw = kit::NewerKit (d, c);
	REQUIRE (nw.size () == 1);
	CHECK (nw[0].part == "tank");
	CHECK (nw[0].has == 1);
	CHECK (nw[0].installed == 2);
	CHECK (nw[0].fields == std::vector<std::string>{ "mass" });
	// taken: the newer values, the version; an edited field kept
	vdef::VesselDef e = d;
	REQUIRE (kit::TakeNewer (d, c) == 1);
	CHECK (P (d, "tank").mass == 1200);
	CHECK (P (d, "tank").extra["kit"]["version"] == 2);
	CHECK (kit::NewerKit (d, c).empty ());
	const_cast<vdef::Part *> (e.FindPart ("tank"))->mass = 1000;
	e.parts[0].extra["kit"]["edited"] = { "mass" };
	REQUIRE (kit::NewerKit (e, c).at (0).fields.empty ());
	REQUIRE (kit::TakeNewer (e, c) == 1);
	CHECK (P (e, "tank").mass == 1000);
}

// [shapes] generated hull shapes in the kit model (Kit.h, "generated hull shapes"; design 5, 3, M4a)
TEST_CASE ("Shapes are offered, placed, changed, removed and baked like parts", "[shapes]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	const kit::Type *loft = c.Find ("Shapes/loft");
	REQUIRE (loft);
	CHECK (kit::IsShapeType (*loft));
	CHECK (loft->category == "Shapes");
	CHECK (loft->surface == "host");
	REQUIRE (c.Find ("Shapes/panel"));
	CHECK (c.Find ("Shapes/panel")->surface == "attach");
	CHECK (c.Find ("Stock/tank"));
	CHECK_FALSE (kit::IsShapeType (*c.Find ("Stock/tank")));

	vdef::VesselDef d;
	d.className = "ShapeShip";
	std::string err;
	// a fuselage (the 3.0 m tube starter) as the root, a kit tank under it, the engine under that
	kit::Attach root;
	REQUIRE (kit::AddPart (d, c, { "Shapes/loft", "tube", "", "fuselage" }, root, &err) == "fuselage");
	CHECK (kit::IsShapePart (d, "fuselage"));
	const vdef::Part *f = d.FindPart ("fuselage");
	REQUIRE (f);
	CHECK (f->mesh.rfind ("gen/loft-", 0) == 0);
	CHECK (f->mass > 0);
	CHECK (f->collision == "hulls");
	REQUIRE (f->nodes.size () == 2);
	nlohmann::json k = f->extra["kit"];
	CHECK (k["shape"] == "loft");
	CHECK (k["params"]["aft"]["fit"] == 3.0);
	CHECK_FALSE (k.contains ("type"));
	kit::Attach a;
	REQUIRE (kit::Suggest (d, c, { "Stock/tank", "30x06", "painted" }, a));
	CHECK (a.parent == "fuselage");
	CHECK (a.parentNode == "aft");
	REQUIRE (kit::AddPart (d, c, { "Stock/tank", "30x06", "painted", "tank" }, a, &err) == "tank");
	// the tank's forward ring meets the fuselage's aft ring: its forward node at the fuselage's origin
	const vdef::Part *t = d.FindPart ("tank");
	REQUIRE (t);
	CHECK_THAT (t->pos[2], WithinAbs (-6.0, 1e-6));
	REQUIRE (kit::Suggest (d, c, { "Stock/engine_kero_l", "", "" }, a));
	REQUIRE (!kit::AddPart (d, c, { "Stock/engine_kero_l", "", "", "engine" }, a, &err).empty ());
	CHECK (!d.thrusters.empty ());

	// a wing on the fuselage's side, mirrored
	kit::Attach w;
	w.mode = kit::Attach::SURFACE;
	w.parent = "fuselage";
	w.pos = Vec3{ 1.5, 0, 3.0 };
	w.normal = Vec3{ 1, 0, 0 };
	std::vector<std::string> wings = kit::AddParts (d, c, { "Shapes/panel", "wing", "", "wing" }, w, 1, true, &err);
	REQUIRE (wings.size () == 2);
	const vdef::Part *wp = d.FindPart ("wing");
	REQUIRE (wp);
	// the wing's root at the surface point, its span out along +x, its chord along z
	CHECK_THAT (wp->pos[0], WithinAbs (1.5, 1e-6));
	vdef::Placement wpl = vdef::PlacementOf (d, *wp);
	Vec3 tip = wpl.Apply (Vec3{ 4.5, 0, 0 });
	CHECK (tip[0] > 5.9);
	CHECK (d.FindPart (wings[1])->mirrorOf == "wing");

	// a fairing on the fuselage's forward ring: its petals made with it, one symmetry tag
	kit::Attach fa;
	fa.mode = kit::Attach::NODE;
	fa.parent = "fuselage", fa.parentNode = "fwd";
	REQUIRE (kit::AddPart (d, c, { "Shapes/fairing", "f30", "", "fairing" }, fa, &err) == "fairing");
	std::vector<std::string> pet = kit::SymGroup (d, "fairing");
	REQUIRE (pet.size () == 2);
	const vdef::Part *p2 = d.FindPart (pet[1]);
	REQUIRE (p2);
	CHECK (p2->mesh == d.FindPart ("fairing")->mesh);
	CHECK (p2->parent == "fuselage");
	CHECK (p2->nodes.empty ());
	CHECK (p2->extra["kit"]["petal"] == 1);
	// (the second petal is the first turned half round the fuselage's axis)
	vdef::Placement pp1 = vdef::PlacementOf (d, *d.FindPart ("fairing")), pp2 = vdef::PlacementOf (d, *p2);
	Vec3 x1 = pp1.Apply (Vec3{ 1.5, 0, 1 }), x2 = pp2.Apply (Vec3{ 1.5, 0, 1 });
	CHECK_THAT (x2[0], WithinAbs (-x1[0], 1e-4));
	CHECK_THAT (x2[2], WithinAbs (x1[2], 1e-4));

	// Save's copy leaves the shapes as they are, says nothing about them
	vdef::VesselDef before = d;
	std::vector<std::string> notes;
	kit::CopyKitValues (d, c, &notes);
	for (const std::string &n : notes) CHECK (n.find ("fuselage") == std::string::npos);
	CHECK (d.FindPart ("fuselage")->mesh == before.FindPart ("fuselage")->mesh);

	// a longer fuselage: a new mesh, what hangs from its forward node moves up, the tank stays
	nlohmann::json p = d.FindPart ("fuselage")->extra["kit"]["params"];
	p["sections"][1]["at"] = 8.0;
	std::string oldMesh = d.FindPart ("fuselage")->mesh;
	REQUIRE (kit::SetShape (d, c, "fuselage", p, &err));
	CHECK (d.FindPart ("fuselage")->mesh != oldMesh);
	CHECK_THAT (d.FindPart ("fairing")->pos[2], WithinAbs (8.0, 1e-6));
	CHECK_THAT (d.FindPart ("tank")->pos[2], WithinAbs (-6.0, 1e-6));
	REQUIRE (kit::SymGroup (d, "fairing").size () == 2);
	CHECK_THAT (d.FindPart (kit::SymGroup (d, "fairing")[1])->pos[2], WithinAbs (8.0, 1e-6));
	// a fairing of three petals
	nlohmann::json fp = d.FindPart ("fairing")->extra["kit"]["params"];
	fp["petals"] = 3;
	REQUIRE (kit::SetShape (d, c, "fairing", fp, &err));
	CHECK (kit::SymGroup (d, "fairing").size () == 3);
	// bad parameters are refused, the ship unchanged
	vdef::VesselDef keep = d;
	nlohmann::json bad = p;
	bad["aft"]["fit"] = 2.5;
	CHECK_FALSE (kit::SetShape (d, c, "fuselage", bad, &err));
	CHECK (err.find ("ladder") != std::string::npos);
	CHECK (Plain (d) == Plain (keep));

	// baked into the ship's folder; stale meshes pruned
	namespace fs = std::filesystem;
	fs::path dir = fs::temp_directory_path () / "creator_kit_shapes";
	fs::remove_all (dir);
	int n = kit::BakeShapes (d, dir.string ());
	CHECK (n == 3);   // the fuselage, a petal (shared), the wing (its twin shares it)
	CHECK (fs::exists (dir / (d.FindPart ("fuselage")->mesh + ".msh")));
	CHECK (kit::BakeShapes (d, dir.string ()) == 0);
	{ std::ofstream o (dir / "gen" / (oldMesh.substr (4) + ".msh")); o << "x"; }
	{ std::ofstream o (dir / "gen" / "notours.msh"); o << "x"; }
	CHECK (kit::PruneShapes (d, dir.string ()) == 1);
	CHECK (fs::exists (dir / "gen" / "notours.msh"));
	CHECK (fs::exists (dir / (d.FindPart ("fuselage")->mesh + ".msh")));

	// removing the fairing takes its petals; removing the fuselage takes everything
	std::vector<std::string> gone = kit::RemovePart (d, c, "fairing");
	CHECK (gone.size () == 3);
	gone = kit::RemovePart (d, c, "fuselage");
	CHECK (d.parts.empty ());
	fs::remove_all (dir);
}

// [shapes] a ship made long by a shape stands on its tail: the fallback base counts the shapes' hulls
TEST_CASE ("The fallback base counts shapes", "[shapes]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	vdef::VesselDef d;
	d.className = "ShortStack";
	std::string err;
	kit::Attach root;
	REQUIRE (kit::AddPart (d, c, { "Stock/tank", "30x03", "painted", "tank" }, root, &err) == "tank");
	kit::Attach up;
	up.mode = kit::Attach::NODE, up.parent = "tank", up.parentNode = "fwd";
	REQUIRE (kit::AddPart (d, c, { "Shapes/fairing", "f30", "", "fairing" }, up, &err) == "fairing");
	bool base = false;
	for (const auto &s : d.gear.sets) if (s.id == "base") base = true;
	CHECK (base);
}

// [shape-edit] shape editing in the kit model and real balance (design 5, 3.3, 3.4; M4b)
namespace {
	// a spaceplane: a flat-bottomed fuselage between the kit's 3.0 m ring (the engine) and 2.0 m ring
	// (the crew pod as its nose), a wing (mirrored) at station wz on its side, a fin on top aft
	nlohmann::ordered_json PlaneBody ()
	{
		auto sec = [](double at, double w, double up, double lo, double ex) {
			return nlohmann::ordered_json{ { "at", at }, { "width", w }, { "upper", up }, { "lower", lo }, { "exponent", ex }, { "flatBottom", true } };
		};
		return nlohmann::ordered_json{ { "sections", { sec (0, 3, 1.5, 1.5, 2), sec (1.5, 3.4, 1.4, 1.4, 3), sec (8, 3.4, 1.3, 1.3, 3), sec (11, 2.6, 1.15, 1.15, 2.5), sec (12.5, 2, 1, 1, 2) } },
			{ "aft", { { "end", "ring" }, { "fit", 3.0 } } }, { "fwd", { { "end", "ring" }, { "fit", 2.0 } } } };
	}
	vdef::VesselDef Plane (const kit::Catalogue &c, double wz, double wingScale = 1.0)
	{
		vdef::VesselDef d;
		d.className = "BalancePlane";
		std::string err;
		kit::Attach root;
		kit::NewPart nb{ "Shapes/loft", "", "", "fuselage" };
		nb.params = PlaneBody ();
		REQUIRE (kit::AddPart (d, c, nb, root, &err) == "fuselage");
		kit::Attach a;
		a.mode = kit::Attach::NODE, a.parent = "fuselage", a.parentNode = "aft";
		REQUIRE (!kit::AddPart (d, c, { "Stock/engine_kero_l", "", "", "engine" }, a, &err).empty ());
		kit::Attach n;
		n.mode = kit::Attach::NODE, n.parent = "fuselage", n.parentNode = "fwd";
		REQUIRE (!kit::AddPart (d, c, { "Stock/pod", "", "", "pod" }, n, &err).empty ());
		kit::Attach w;
		w.mode = kit::Attach::SURFACE, w.parent = "fuselage", w.pos = Vec3{ 1.7, -0.6, wz }, w.normal = Vec3{ 1, 0, 0 };
		kit::NewPart np{ "Shapes/panel", "", "", "wing" };
		np.params = shapegen::Starter ("panel", "delta");
		np.params["rootChord"] = 9.0 * wingScale;
		for (auto &q : np.params["panels"]) { q["span"] = q["span"].get<double> () * wingScale; q["tipChord"] = q["tipChord"].get<double> () * wingScale; }
		REQUIRE (kit::AddParts (d, c, np, w, 1, true, &err).size () == 2);
		kit::Attach f;
		f.mode = kit::Attach::SURFACE, f.parent = "fuselage", f.pos = Vec3{ 0, 1.4, 1.6 }, f.normal = Vec3{ 0, 1, 0 };
		REQUIRE (!kit::AddPart (d, c, { "Shapes/panel", "tail", "", "fin" }, f, &err).empty ());
		return d;
	}
}

TEST_CASE ("From the parts: airfoils where the wings are, the balance check, Balance it for me", "[shape-edit]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	vdef::VesselDef aft = Plane (c, 4.5), fwd = Plane (c, 10.5);
	// a ship with wing shapes flies on "From the parts" from the start
	CHECK (partsaero::Uses (aft));
	int wings = 0, fins = 0, bodies = 0, elev = 0, ail = 0, rud = 0;
	for (const auto &a : aft.aero.airfoils) {
		CHECK (a.extra.value ("generated", std::string ()) == "parts");
		if (a.id == "wing" || a.id == "wing_m") { wings++; CHECK (a.orientation == "vertical"); }
		if (a.id == "fin") { fins++; CHECK (a.orientation == "horizontal"); }
		if (a.id.find ("_body") != std::string::npos) bodies++;
	}
	for (const auto &s : aft.aero.surfaces) { elev += s.type == "elevator"; ail += s.type == "aileron"; rud += s.type == "rudder"; }
	CHECK (wings == 2);
	CHECK (fins == 1);
	CHECK (bodies == 2);   // (the fuselage: pitch and yaw)
	CHECK (elev == 2);
	CHECK (ail == 2);
	CHECK (rud == 1);
	// the ailerons' senses by side
	for (const auto &s : aft.aero.surfaces) if (s.type == "aileron") CHECK ((s.part == "wing" ? s.axis == "+x" : s.axis == "-x"));
	partsaero::Balance ba = partsaero::Check (aft), bf = partsaero::Check (fwd);
	INFO ("aft wing: " << ba.text << " (pitch " << ba.pitch.share << ", yaw " << ba.yaw.share << "); forward wing: " << bf.text << " (pitch " << bf.pitch.share << ", yaw " << bf.yaw.share << ")");
	REQUIRE (ba.valid);
	CHECK (ba.state == "balanced");
	CHECK (bf.state == "unstable");
	CHECK (bf.text.find ("ahead of the centre of gravity") != std::string::npos);
	// the checks strip says so
	bool warned = false;
	for (const Check &x : RunChecks (fwd)) if (x.path == "aero/balance" && x.level == Check::WARNING) warned = true;
	CHECK (warned);
	// the overlay's figures are the check's
	Figures fg = ComputeFigures (fwd);
	CHECK_THAT (fg.colMargin, WithinAbs (bf.pitch.margin, 1e-9));
	// Balance it for me: the wing slides aft to a 5 % margin, and says so
	std::string said;
	double z0 = fwd.FindPart ("wing")->attachExtra["surface"]["pos"][2].get<double> ();
	REQUIRE (partsaero::BalanceForMe (fwd, c, said));
	INFO (said);
	partsaero::Balance b2 = partsaero::Check (fwd);
	CHECK (b2.pitch.share >= partsaero::BALANCED - 1e-6);
	CHECK (b2.pitch.share < partsaero::BALANCED + 0.03);   // (just enough: no further than needed)
	CHECK (said.find ("Moved the wing") != std::string::npos);
	CHECK (fwd.FindPart ("wing")->attachExtra["surface"]["pos"][2].get<double> () < z0);
	// the mirror twin went with it
	vdef::Placement pw = vdef::PlacementOf (fwd, *fwd.FindPart ("wing")), pm = vdef::PlacementOf (fwd, *fwd.FindPart ("wing_m"));
	CHECK_THAT (pw.pos[2], WithinAbs (pm.pos[2], 1e-6));
	// already balanced: nothing changes
	vdef::VesselDef keep = aft;
	REQUIRE (partsaero::BalanceForMe (aft, c, said));
	CHECK (said.find ("Already balanced") == 0);
	CHECK (Plain (aft) == Plain (keep));
	// a wing too small to balance it anywhere: it says what is missing
	vdef::VesselDef tiny = Plane (c, 10.5, 0.12);
	CHECK_FALSE (partsaero::BalanceForMe (tiny, c, said));
	INFO (said);
	CHECK (said.find ("short of a 5 % margin") != std::string::npos);
}

TEST_CASE ("Shape editing in the kit model: wings by side, inside tanks, nodes on the surface", "[shape-edit]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	vdef::VesselDef d;
	d.className = "ShapeEdit";
	std::string err;
	kit::Attach root;
	REQUIRE (kit::AddPart (d, c, { "Shapes/loft", "tube", "", "tube" }, root, &err) == "tube");
	// a wing placed on the left side by itself: a left wing, right side up
	kit::Attach l;
	l.mode = kit::Attach::SURFACE, l.parent = "tube", l.pos = Vec3{ -1.5, 0, 3 }, l.normal = Vec3{ -1, 0, 0 };
	REQUIRE (kit::AddPart (d, c, { "Shapes/panel", "wing", "", "left" }, l, &err) == "left");
	kit::Attach r = l;
	r.pos = Vec3{ 1.5, 0, 3 }, r.normal = Vec3{ 1, 0, 0 };
	REQUIRE (kit::AddPart (d, c, { "Shapes/panel", "wing", "", "right" }, r, &err) == "right");
	const vdef::Part *lp = d.FindPart ("left"), *rp = d.FindPart ("right");
	CHECK (lp->extra["kit"]["params"].value ("hand", std::string ()) == "left");
	CHECK_FALSE (rp->extra["kit"]["params"].contains ("hand"));
	shapegen::Result lw, rw;
	REQUIRE (shapegen::Generate ("panel", lp->extra["kit"]["params"], lw));
	REQUIRE (shapegen::Generate ("panel", rp->extra["kit"]["params"], rw));
	vdef::Placement pl = vdef::PlacementOf (d, *lp), pr = vdef::PlacementOf (d, *rp);
	Vec3 nl = pl.ApplyDir (lw.planform->normal), nr = pr.ApplyDir (rw.planform->normal);
	CHECK (nl[1] > 0.99);   // (its lift up, as the right one's)
	CHECK (nr[1] > 0.99);
	Vec3 tl = pl.Apply (lw.planform->cp), tr = pr.Apply (rw.planform->cp);
	CHECK_THAT (tl[0], WithinAbs (-tr[0], 1e-3));   // (mirror images)
	CHECK_THAT (tl[1], WithinAbs (tr[1], 1e-3));
	CHECK_THAT (tl[2], WithinAbs (tr[2], 1e-3));
	// an inside tank: the hull's volume between two stations, in the ship's kerosene store
	REQUIRE (kit::SetShapeTank (d, c, "tube", nlohmann::ordered_json{ { "from", 1.0 }, { "to", 5.0 }, { "propellant", "kerosene" }, { "fill", 0.9 } }, &err));
	REQUIRE (!d.tanks.empty ());
	double vol = kit::ShapeVolumeBetween ("loft", d.FindPart ("tube")->extra["kit"]["params"], 1.0, 5.0);
	CHECK_THAT (vol, WithinAbs (3.14159265 * 1.5 * 1.5 * 4.0, 0.05));
	CHECK_THAT (d.tanks[0].capacity, WithinAbs (std::round (vol * 0.9 * c.Density ("Stock", "kerosene")), 1.0));
	CHECK (d.tanks[0].id == "main");
	// a kit engine fed from it
	kit::Attach a;
	a.mode = kit::Attach::NODE, a.parent = "tube", a.parentNode = "aft";
	REQUIRE (!kit::AddPart (d, c, { "Stock/engine_kero_l", "", "", "engine" }, a, &err).empty ());
	REQUIRE (!d.thrusters.empty ());
	CHECK (d.thrusters[0].tank == "main");
	// a node placed on the surface: kit parts snap to it, as a mount node
	std::string nid = kit::AddShapeNode (d, c, "tube", Vec3{ 0, -1.5, 4.0 }, Vec3{ 0, -1, 0 }, &err);
	REQUIRE (nid == "mount");
	bool found = false;
	for (const kit::FreeNode &f : kit::FreeNodes (d, c)) if (f.part == "tube" && f.node == "mount") { found = true; CHECK (f.kind == "mount"); CHECK (f.dir[1] < -0.99); }
	CHECK (found);
	// it stays through a change of the shape's parameters
	nlohmann::ordered_json p = d.FindPart ("tube")->extra["kit"]["params"];
	p["sections"][1]["at"] = 7.0;
	REQUIRE (kit::SetShape (d, c, "tube", p, &err));
	bool still = false;
	for (const vdef::Node &n : d.FindPart ("tube")->nodes) still |= n.id == "mount";
	CHECK (still);
	REQUIRE (kit::RemoveShapeNode (d, c, "tube", "mount", &err));
	for (const vdef::Node &n : d.FindPart ("tube")->nodes) CHECK (n.id != "mount");
	// removing the tank
	REQUIRE (kit::SetShapeTank (d, c, "tube", nullptr, &err));
	CHECK (d.tanks.empty ());
}

// [flights] resting before gear: winged ships on their belly, rockets on their tail; click placement
// by ring size and the way a part is made to stand
TEST_CASE ("The fallback rest: a winged ship on its belly, a rocket on its tail", "[flights]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	vdef::VesselDef plane = Plane (c, 6.0);
	const vdef::TouchdownSet *base = nullptr;
	for (const auto &s : plane.gear.sets) if (s.id == "base") base = &s;
	REQUIRE (base);
	REQUIRE (base->points.size () == 3);
	// level: the three points at one height, the lowest of the hulls; the nose first, then left, right
	double y0 = base->points[0].pos[1];
	for (const auto &p : base->points) CHECK_THAT (p.pos[1], WithinAbs (y0, 1e-6));
	CHECK (base->points[0].pos[2] > base->points[1].pos[2] + 5);
	CHECK (base->points[1].pos[0] < 0);
	CHECK (base->points[2].pos[0] > 0);
	// a rocket of shapes: a tube with four fins round it stands on its tail
	vdef::VesselDef r;
	r.className = "FinRocket";
	std::string err;
	kit::Attach root;
	kit::NewPart nb{ "Shapes/loft", "tube", "", "body" };
	nb.params = shapegen::Starter ("loft", "tube");
	nb.params["sections"][1]["at"] = 14.0;   // (a rocket: longer than its fins are wide)
	REQUIRE (kit::AddPart (r, c, nb, root, &err) == "body");
	kit::Attach f;
	f.mode = kit::Attach::SURFACE, f.parent = "body", f.pos = Vec3{ 1.5, 0, 1.5 }, f.normal = Vec3{ 1, 0, 0 };
	REQUIRE (kit::AddParts (r, c, { "Shapes/panel", "tail", "", "fin" }, f, 4, false, &err).size () == 4);
	const vdef::TouchdownSet *tb = nullptr;
	for (const auto &s : r.gear.sets) if (s.id == "base") tb = &s;
	REQUIRE (tb);
	for (const auto &p : tb->points) CHECK_THAT (p.pos[2], WithinAbs (tb->points[0].pos[2], 1e-6));   // (a ring at its tail)
	CHECK (std::fabs (tb->points[0].pos[2] - tb->points[0].pos[1]) > 0);
	double zmin = 1e30;
	for (const auto &p : tb->points) zmin = std::min (zmin, p.pos[2]);
	CHECK (zmin < 0.01);
}

TEST_CASE ("Click placement: matching rings, the way a part stands", "[flights]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d;
	d.className = "Clicks";
	std::string err;
	kit::Attach root;
	REQUIRE (kit::AddPart (d, c, { "Stock/pod", "", "", "pod" }, root, &err) == "pod");
	// a 3.0 m tank fits neither of the pod's nodes (2.0 m aft, 0.9 m forward): held in hand
	kit::Attach a;
	CHECK_FALSE (kit::Suggest (d, c, { "Stock/tank", "30x06", "painted" }, a));
	// a 2.0 m decoupler goes under the pod, on the 2.0 m node, its forward node up
	REQUIRE (kit::Suggest (d, c, { "Stock/decoupler", "20", "" }, a));
	CHECK (a.parent == "pod");
	CHECK (a.parentNode == "aft");
	REQUIRE (!kit::AddPart (d, c, { "Stock/decoupler", "20", "", "dec" }, a, &err).empty ());
	const vdef::Part *dec = d.FindPart ("dec");
	CHECK_THAT (dec->rot[0], WithinAbs (0, 1e-6));   // (not turned over)
	CHECK_THAT (dec->rot[1], WithinAbs (0, 1e-6));
	// a part whose only node points down (it stands on it, as a docking port does) goes on a node that
	// points up, the right way up: here the decoupler (a 2.0 m part) on the pod's ... aft node is taken,
	// so a 2.0 m tank-top fitting goes on the decoupler's free aft node only if it fits upright
	kit::Catalogue c2 = c;
	nlohmann::ordered_json port = nlohmann::ordered_json::parse (R"({"type": "port", "title": "Port", "category": "Utility", "version": 1,
		"sizes": [{"id": "09", "mesh": "Kit/Stock/pod_20", "mass": 50, "nodes": [{"id": "base", "kind": "stack", "pos": [0, 0, 0], "dir": [0, 0, -1], "size": 0.9}]}]})");
	REQUIRE (c2.AddType ("Stock", port));
	REQUIRE (kit::Suggest (d, c2, { "Stock/port", "09", "" }, a));
	CHECK (a.parent == "pod");
	CHECK (a.parentNode == "fwd");   // (up, not under anything)
	REQUIRE (!kit::AddPart (d, c2, { "Stock/port", "09", "", "port" }, a, &err).empty ());
	const vdef::Part *pp = d.FindPart ("port");
	CHECK (std::fabs (pp->rot[0]) < 1e-6);   // (the right way up)
	CHECK (std::fabs (pp->rot[1]) < 1e-6);
}

// [flights] an interstage adapter (hollow) shares its node with the engine inside it
TEST_CASE ("Hollow node sharing: the adapter round the engine on one node", "[flights]")
{
	kit::Catalogue c = Cat ();
	REQUIRE (c.Find ("Stock/adapter"));
	REQUIRE (kit::IsHollow (*c.Find ("Stock/adapter")));
	// a small engine with a 2.0 m ring (one that fits the adapter), and one too wide for it
	for (auto [id, r] : { std::pair<const char *, double>{ "eng_in", 0.6 }, { "eng_wide", 1.3 } }) {
		nlohmann::ordered_json eng = nlohmann::ordered_json::parse (R"({"title": "Engine", "category": "Engines", "version": 1,
			"sizes": [{"id": "20", "mesh": "Kit/Stock/pod_20", "mass": 400, "nodes": [{"id": "fwd", "kind": "stack", "pos": [0, 0, 0], "dir": [0, 0, 1], "size": 2.0}]}]})");
		eng["type"] = id;
		eng["sizes"][0]["hulls"] = nlohmann::ordered_json::array ({ nlohmann::ordered_json::array ({ { r, 0, 0 }, { -r, 0, 0 }, { 0, r, 0 }, { 0, -r, 0 }, { 0, 0, -1.8 } }) });
		REQUIRE (c.AddType ("Stock", eng));
	}
	vdef::VesselDef d;
	d.className = "Interstage";
	std::string err;
	kit::Attach root;
	REQUIRE (kit::AddPart (d, c, { "Stock/pod", "", "", "pod" }, root, &err) == "pod");
	// a click puts the adapter under the pod (its 2.0 m ring on the pod's), the right way up
	kit::Attach a;
	REQUIRE (kit::Suggest (d, c, { "Stock/adapter", "", "" }, a));
	CHECK (a.parentNode == "aft");
	REQUIRE (kit::AddPart (d, c, { "Stock/adapter", "", "", "adapter" }, a, &err) == "adapter");
	CHECK (d.FindPart ("adapter")->extra["kit"].value ("hollow", false));
	// the engine goes on the same node, inside it
	REQUIRE (kit::Suggest (d, c, { "Stock/eng_in", "20", "" }, a));
	CHECK (a.parent == "pod");
	CHECK (a.parentNode == "aft");
	REQUIRE (kit::AddPart (d, c, { "Stock/eng_in", "20", "", "engine" }, a, &err) == "engine");
	bool shared = false;
	for (const kit::FreeNode &f : kit::FreeNodes (d, c, true)) if (f.part == "pod" && f.node == "aft") shared = true;
	CHECK_FALSE (shared);   // (now full)
	for (const Check &x : RunChecks (d)) CHECK (x.text.find ("node") == std::string::npos);
	// a third part is refused there
	kit::Attach n3;
	n3.mode = kit::Attach::NODE, n3.parent = "pod", n3.parentNode = "aft";
	CHECK (kit::AddPart (d, c, { "Stock/decoupler", "20", "", "dec" }, n3, &err).empty ());
	CHECK (err.find ("taken") != std::string::npos);
	// two solid parts may not share; a part too wide for the adapter is flagged
	vdef::VesselDef w = d;
	kit::RemovePart (w, c, "engine");
	REQUIRE (kit::AddPart (w, c, { "Stock/eng_wide", "20", "", "engine" }, n3, &err) == "engine");
	bool wide = false;
	for (const Check &x : RunChecks (w)) if (x.text.find ("does not fit inside") != std::string::npos) wide = true;
	CHECK (wide);
	vdef::VesselDef s;
	s.className = "Solid";
	REQUIRE (kit::AddPart (s, c, { "Stock/pod", "", "", "pod" }, root, &err) == "pod");
	REQUIRE (kit::AddPart (s, c, { "Stock/eng_in", "20", "", "engine" }, n3, &err) == "engine");
	CHECK (kit::AddPart (s, c, { "Stock/decoupler", "20", "", "dec" }, n3, &err).empty ());
}

// [flights] the elements the structure parts' files give: fins' airfoils, steerable fins' control
// surfaces, the parachute's drag, the wheel gear's brakes and steering
TEST_CASE ("Kit parts' aero and ground elements", "[flights]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d;
	d.className = "Finned";
	std::string err;
	kit::Attach root;
	REQUIRE (kit::AddPart (d, c, { "Stock/tank", "30x12", "painted", "tank" }, root, &err) == "tank");
	kit::Attach f;
	f.mode = kit::Attach::SURFACE, f.parent = "tank", f.pos = Vec3{ 1.5, 0, 0.8 }, f.normal = Vec3{ 1, 0, 0 };
	REQUIRE (kit::AddParts (d, c, { "Stock/fin_steer", "", "", "fin" }, f, 4, false, &err).size () == 4);
	kit::Attach p;
	p.mode = kit::Attach::NODE, p.parent = "tank", p.parentNode = "fwd";
	REQUIRE (partsaero::Uses (d, &c));
	int vert = 0, hor = 0;
	for (const auto &a : d.aero.airfoils) if (a.extra.value ("generated", std::string ()) == "parts" && a.part.rfind ("fin", 0) == 0) (a.orientation == "vertical" ? vert : hor)++;
	CHECK (vert == 2);
	CHECK (hor == 2);
	int el = 0, ru = 0;
	for (const auto &s : d.aero.surfaces) {
		if (s.part.rfind ("fin", 0) != 0) continue;
		el += s.type == "elevator", ru += s.type == "rudder";
		CHECK (!s.anim.empty ());
		const vdef::Animation *an = nullptr;
		for (const auto &x : d.animations) if (x.id == s.anim) an = &x;
		REQUIRE (an);
		CHECK (an->initial == 0.5);   // (modelled neutral)
		CHECK (s.dcl > 0.5);
	}
	CHECK (el == 2);
	CHECK (ru == 2);
	// the parachute on a 0.9 m node: its drag element, driven by its deploy animation
	vdef::VesselDef q;
	q.className = "Chute";
	REQUIRE (kit::AddPart (q, c, { "Stock/pod", "", "", "pod" }, root, &err) == "pod");
	REQUIRE (kit::Suggest (q, c, { "Stock/parachute", "", "" }, p));
	REQUIRE (!kit::AddPart (q, c, { "Stock/parachute", "", "", "chute" }, p, &err).empty ());
	REQUIRE (q.aero.dragElements.size () == 1);
	const auto &de = q.aero.dragElements[0];
	CHECK (de.part == "chute");
	CHECK_THAT (de.factor, WithinAbs (471.2, 0.1));
	CHECK (de.channel.find ("anim:") != std::string::npos); // ([impl16] reefed: an expression of the deploy)
	bool anim = false;
	for (const auto &x : q.animations) if (de.channel.find ("anim:" + x.id + ",") != std::string::npos) anim = true;
	CHECK (anim);
	// wheel gear: the mains' brakes summed, the nose gear's steering
	vdef::VesselDef g;
	g.className = "Wheels";
	REQUIRE (kit::AddPart (g, c, { "Stock/tank", "30x12", "painted", "tank" }, root, &err) == "tank");
	kit::Attach m;
	m.mode = kit::Attach::SURFACE, m.parent = "tank", m.pos = Vec3{ 1.0, -1.1, 3 }, m.normal = Vec3{ 0.6, -0.8, 0 };
	REQUIRE (kit::AddParts (g, c, { "Stock/gear_main", "", "", "main" }, m, 1, true, &err).size () == 2);
	kit::Attach nn;
	nn.mode = kit::Attach::SURFACE, nn.parent = "tank", nn.pos = Vec3{ 0, -1.5, 10 }, nn.normal = Vec3{ 0, -1, 0 };
	REQUIRE (!kit::AddPart (g, c, { "Stock/gear_nose", "", "", "nose" }, nn, &err).empty ());
	REQUIRE (g.gear.wheelBrake);
	CHECK_THAT (*g.gear.wheelBrake, WithinAbs (80000, 1));
	REQUIRE (g.gear.nosewheelSteering);
	CHECK (*g.gear.nosewheelSteering);
	// gone with the gear
	kit::RemovePart (g, c, "nose");
	CHECK_FALSE (g.gear.nosewheelSteering);
}

// =======================================================================
// [cockpit] The Cockpit workbench's model (Src/Orbiter/Creator/CockpitModel.h, design 5 M10)

TEST_CASE ("A kit pod brings its default panel; an edited one is the ship's own", "[cockpit]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = Pilot ();
	vdef::cockpit::Cockpit ck;
	REQUIRE (vdef::cockpit::Read (d, ck));
	REQUIRE (ck.panels.size () == 1);
	const vdef::cockpit::Panel &p = ck.panels[0];
	CHECK (p.id == "main");
	CHECK (p.below == "pilot");
	CHECK_THAT (p.mmPerUnit, Catch::Matchers::WithinAbs (0.8 * 1000 / 1600, 1e-4)); // (the pod's 0.8 m mount rectangle)
	CHECK (p.Find ("dv"));
	CHECK (p.Find ("ball"));
	CHECK (d.cockpit.extra["panels"][0]["from"] == "pod");
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.path.compare (0, 7, "cockpit") == 0) WARN (vdef::ToString (x));
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL (vdef::ToString (x));
	// rewired: the same panel
	kit::Rewire (d, c);
	REQUIRE (d.cockpit.extra["panels"].size () == 1);
	// the pod removed: the kit's panel goes with it
	vdef::VesselDef gone = d;
	kit::RemovePart (gone, c, "pod");
	CHECK_FALSE (gone.cockpit.extra.contains ("panels"));
	// edited in the workbench: the author's, kept without the pod, and no second panel made
	cockpit::Place (d, 0, "dv", 300, 300, 188, 52);
	cockpit::Own (d, 0);
	CHECK_FALSE (d.cockpit.extra["panels"][0].contains ("from"));
	kit::Rewire (d, c);
	REQUIRE (d.cockpit.extra["panels"].size () == 1);
	CHECK (d.cockpit.extra["panels"][0]["widgets"].size () > 10);
	kit::RemovePart (d, c, "pod");
	CHECK (d.cockpit.extra["panels"].size () == 1);
	// with views, the kit no longer writes the camera (the first view is the camera)
	vdef::VesselDef v = Pilot ();
	cockpit::ViewsJson (v);
	CHECK_FALSE (v.cockpit.cameraPos);
	kit::Rewire (v, c);
	CHECK_FALSE (v.cockpit.cameraPos);
	REQUIRE (v.cockpit.extra["views"].size () == 1);
	CHECK (v.cockpit.extra["views"][0]["part"] == "pod");
}

TEST_CASE ("The Cockpit workbench's edits", "[cockpit]")
{
	vdef::VesselDef d;
	d.className = "Bench";
	vdef::Part core; core.id = "core"; core.mass = 500; d.parts.push_back (core);
	vdef::Tank t; t.id = "main"; t.capacity = 100; d.tanks.push_back (t);
	vdef::Action a; a.id = "gear"; a.label = "Landing gear"; d.actions.push_back (a);
	d.cockpit.cameraPos = Vec3{ 0, 1, 2 };
	// a panel under the camera's view, "pilot"
	int p = cockpit::AddPanel (d, "Main panel");
	CHECK (p == 0);
	CHECK (d.cockpit.extra["panels"][0]["below"] == "pilot");
	// widgets: unique ids, MFD slots in turn, kept on the plate
	std::string d1 = cockpit::AddWidget (d, p, "dial", 100, 100), d2 = cockpit::AddWidget (d, p, "dial", 300, 100);
	CHECK (d1 == "dial"); CHECK (d2 == "dial2");
	CHECK (cockpit::AddWidget (d, p, "mfd", 0, 0) == "mfd");
	CHECK (cockpit::AddWidget (d, p, "mfd", 400, 0) == "mfd2");
	CHECK (d.cockpit.extra["panels"][0]["widgets"][3]["slot"] == "right");
	CHECK (cockpit::AddWidget (d, p, "nosuch", 0, 0).empty ());
	std::string sw = cockpit::AddWidget (d, p, "switch", 5000, 5000); // (off the plate: put on its edge)
	vdef::cockpit::Cockpit ck;
	vdef::cockpit::Read (d, ck);
	const vdef::cockpit::Widget *w = ck.panels[0].Find (sw);
	REQUIRE (w);
	CHECK (w->x + w->w <= 1600); CHECK (w->y + w->h <= 640);
	// align, space, place, duplicate, remove
	cockpit::Place (d, p, d2, 300, 180, 110, 110);
	cockpit::Align (d, p, { d1, d2 }, "top");
	vdef::cockpit::Read (d, ck);
	CHECK (ck.panels[0].Find (d2)->y == ck.panels[0].Find (d1)->y);
	std::string d3 = cockpit::AddWidget (d, p, "dial", 900, 100);
	cockpit::Space (d, p, { d1, d2, d3 }, true);
	vdef::cockpit::Read (d, ck);
	double g1 = ck.panels[0].Find (d2)->x - (ck.panels[0].Find (d1)->x + 110), g2 = ck.panels[0].Find (d3)->x - (ck.panels[0].Find (d2)->x + 110);
	CHECK (std::fabs (g1 - g2) <= 1);
	std::vector<std::string> dup = cockpit::Duplicate (d, p, { d1 });
	REQUIRE (dup.size () == 1);
	cockpit::RemoveWidgets (d, p, { dup[0], d3 });
	vdef::cockpit::Read (d, ck);
	CHECK (ck.panels[0].widgets.size () == 5);
	// bindings: the dials tied to nothing yet; the choices in plain words
	std::vector<cockpit::Binding> b = cockpit::Bindings (d);
	int unbound = 0;
	for (auto &x : b) if (!x.bound) unbound++;
	CHECK (unbound == 3); // (two dials and the switch)
	auto gc = cockpit::GaugeChoices (d);
	auto it = std::find_if (gc.begin (), gc.end (), [](const cockpit::Choice &c) { return c.expr == "tank:main * 100"; });
	REQUIRE (it != gc.end ());
	CHECK (it->unit == "%");
	CHECK (cockpit::Words (d, "tank:main * 100") == "Propellant in main");
	CHECK (cockpit::Words (d, "gear") == "Landing gear");
	(*cockpit::WidgetJson (d, p, d1))["value"] = it->expr;
	(*cockpit::WidgetJson (d, p, sw))["action"] = "gear";
	b = cockpit::Bindings (d);
	unbound = 0;
	for (auto &x : b) if (!x.bound) unbound++;
	CHECK (unbound == 1);
	// it validates (a warning for the unbound dial only)
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL (vdef::ToString (x));
	// views: the camera becomes the first view; a second looks the other way; removing it unhooks panels
	vdef::json &vs = cockpit::ViewsJson (d);
	REQUIRE (vs.size () == 1);
	CHECK_FALSE (d.cockpit.cameraPos);
	CHECK (vs[0]["pos"][2] == 2);
	int v2 = cockpit::AddView (d, "Aft");
	CHECK (d.cockpit.extra["views"][v2]["dir"][2] == -1);
	d.cockpit.extra["panels"][0]["below"] = d.cockpit.extra["views"][v2]["id"];
	cockpit::RemoveView (d, v2);
	CHECK_FALSE (d.cockpit.extra["panels"][0].contains ("below"));
	f.clear ();
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL (vdef::ToString (x));
}

// =======================================================================
// [guided] The guide's steps and conditions (Src/Orbiter/Creator/GuideModel.h, design 5 M11)

namespace {
	std::vector<std::string> Ids (const std::vector<guide::Step> &st) { std::vector<std::string> r; for (auto &x : st) r.push_back (x.id); return r; }
	const guide::Step &StepOf (const std::vector<guide::Step> &st, const char *id) { for (auto &x : st) if (x.id == id) return x; FAIL (id); return st[0]; }
}

TEST_CASE ("The guide's steps follow the ship", "[guided]")
{
	const kit::Catalogue &c = Cat ();
	// an empty ship: a place for the crew first
	vdef::VesselDef e;
	e.className = "Empty";
	guide::Facts f;
	auto st = guide::Steps (e, &c, f);
	CHECK (guide::Title (e, &c) == "Building from parts");
	REQUIRE (guide::Current (st) == 0);
	CHECK (st[0].id == "crew");
	CHECK (st[0].where == guide::BUILD);
	// the pilot ship: crew, tanks and engines, steering (its pod's jets) done; flying next (its decoupler
	// makes no stack: no stages step)
	vdef::VesselDef d = Pilot ();
	f.twr = 2.0;
	st = guide::Steps (d, &c, f);
	CHECK (StepOf (st, "crew").done);
	CHECK (StepOf (st, "propulsion").done);
	CHECK (StepOf (st, "steer").done);
	auto ids = Ids (st);
	CHECK (std::find (ids.begin (), ids.end (), "stand") == ids.end ()); // (it has legs)
	CHECK (std::find (ids.begin (), ids.end (), "push") == ids.end ());  // (thrust twice its weight)
	CHECK (std::find (ids.begin (), ids.end (), "stages") == ids.end ());
	// [impl16] a rocket: the stand holds it on the pad until a step releases it (Fix it adds one)
	REQUIRE (guide::Current (st) >= 0);
	CHECK (st[guide::Current (st)].id == "release");
	CHECK (st[guide::Current (st)].where == guide::STAGES);
	d.extra["sequence"] = vdef::json::array ({ vdef::json{ { "id", "release" }, { "label", "Release from the stand" }, { "do", { { "release", "stand" } } } } });
	st = guide::Steps (d, &c, f);
	CHECK (StepOf (st, "release").done);
	CHECK (StepOf (st, "stages").done); // (a sequence: its stages step, done)
	REQUIRE (guide::Current (st) >= 0);
	CHECK (st[guide::Current (st)].id == "fly");
	CHECK (st[guide::Current (st)].where == guide::NONE);
	// a stack: the stages step, in Stages, until it has a sequence
	{
		guide::Facts fs = f;
		fs.staged = true;
		vdef::VesselDef ns = d;
		ns.extra.erase ("sequence");
		auto ss = guide::Steps (ns, &c, fs);
		CHECK (ss[guide::Current (ss)].id == "stages");
		CHECK (ss[guide::Current (ss)].where == guide::STAGES);
		vdef::VesselDef q = ns;
		q.extra["sequence"] = vdef::json::array ({ vdef::json::object ({ { "id", "s1" } }) });
		ss = guide::Steps (q, &c, fs);
		CHECK (ss[guide::Current (ss)].id == "release"); // [impl16] (no step releases the stand yet)
	}
	// too little push: the optional step comes first, with the number
	f.twr = 1.12;
	st = guide::Steps (d, &c, f);
	CHECK (st[guide::Current (st)].id == "push");
	CHECK (st[guide::Current (st)].text.find ("1.12") != std::string::npos);
	CHECK (st[guide::Current (st)].optional);
	// skipped: kept with the ship (meta.guide), the next step is current
	guide::Skip (d, "push");
	guide::Skip (d, "stages");
	st = guide::Steps (d, &c, f);
	CHECK (st[guide::Current (st)].id == "fly");
	guide::Skip (d, "fly");
	st = guide::Steps (d, &c, f);
	CHECK (st[guide::Current (st)].id == "again");
	guide::Skip (d, "fly", false);
	CHECK (d.meta.extra["guide"]["skipped"].size () == 2);
	// flown twice: fly and again done; the cockpit (its pod's panel) done too: all done
	f.flights = 2;
	st = guide::Steps (d, &c, f);
	CHECK (guide::Current (st) == -1);
	guide::Skip (d, "push", false);
	guide::Skip (d, "stages", false);
	CHECK_FALSE (d.meta.extra.contains ("guide"));
	// hidden and shown again
	guide::Hide (d, true);
	CHECK (guide::Hidden (d));
	guide::Hide (d, false);
	CHECK_FALSE (guide::Hidden (d));
	// it writes and reads back (the editor's key in meta)
	guide::Skip (d, "stages");
	vdef::VesselDef r;
	std::vector<vdef::Finding> fi;
	REQUIRE (vdef::Parse (vdef::Write (d), r, fi));
	CHECK (guide::Skipped (r).count ("stages"));
	// a ship from a mesh: Systems' steps
	vdef::VesselDef m;
	m.className = "Mesh";
	vdef::Part core; core.id = "core"; core.mesh = "ShuttlePB"; core.mass = 500; m.parts.push_back (core);
	guide::Facts g;
	st = guide::Steps (m, &c, g);
	CHECK (guide::Title (m, &c) == "A ship from a mesh");
	CHECK (st[0].id == "engines");
	CHECK (st[0].where == guide::SYSTEMS);
	CHECK (st[guide::Current (st)].id == "engines");
}

// [r19] design 19, 7.6 (task 8.1): a spaceplane's guide. "New ship" asks Spaceplane or Rocket; a spaceplane
// (the editor's key creator.kind) has its own steps, each done when the ship shows it; a rocket's are unchanged
TEST_CASE ("[r19] a spaceplane's guide steps", "[guided][r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c); // (the Airframe types: a panel's starter says wing or tail, as the hangar's catalogue has them)
	REQUIRE (tech::Load (SOURCE_DIR));
	// a new spaceplane: no parts yet, the fuselage first (in Build)
	vdef::VesselDef e;
	e.className = "Plane";
	tech::Set (e, tech::FUTURE);
	CHECK_FALSE (guide::Spaceplane (e));
	guide::SetSpaceplane (e);
	CHECK (guide::Spaceplane (e));
	CHECK (tech::Of (e) == tech::FUTURE); // (one editor's bag: the tech level kept beside it)
	guide::Facts f;
	auto st = guide::Steps (e, &c, f);
	CHECK (Ids (st) == std::vector<std::string>{ "plane.fuselage", "plane.wings", "plane.tail", "plane.engines", "plane.gear",
		"plane.balance", "plane.fly", "plane.again" });
	CHECK (StepOf (st, "plane.fuselage").title == "A fuselage (with a cabin)");
	CHECK (StepOf (st, "plane.wings").title == "Wings");
	CHECK (StepOf (st, "plane.tail").title == "A tail");
	CHECK (StepOf (st, "plane.engines").title == "Engines (in nacelles or on the fuselage)");
	CHECK (StepOf (st, "plane.gear").title == "Gear");
	CHECK (StepOf (st, "plane.balance").title == "Balance");
	CHECK (StepOf (st, "plane.fly").title == "Fly from the runway");
	CHECK (StepOf (st, "plane.again").title == "Change one thing and fly again");
	CHECK (guide::Title (e, &c) == "Building a spaceplane");
	REQUIRE (guide::Current (st) == 0);
	CHECK (st[0].where == guide::BUILD);
	for (const auto &x : st) { INFO (x.id); CHECK_FALSE (x.done); CHECK_FALSE (x.optional); }
	// it writes and reads back
	{
		vdef::VesselDef r;
		std::vector<vdef::Finding> fi;
		REQUIRE (vdef::Parse (vdef::Write (e), r, fi));
		CHECK (guide::Spaceplane (r));
	}
	// a rocket again: the key goes, the tech level stays; the rocket's steps
	{
		vdef::VesselDef r = e;
		guide::SetSpaceplane (r, false);
		CHECK_FALSE (guide::Spaceplane (r));
		CHECK (tech::Of (r) == tech::FUTURE);
		CHECK (guide::Steps (r, &c, f)[0].id == "crew");
		vdef::VesselDef l = r;
		tech::Set (l, tech::LEGACY);
		CHECK_FALSE (l.extra.contains ("creator")); // (an empty bag goes)
	}

	// CalibDG (Tests/Kit/CalibDG): the DG's body with its cabin, the delta wing pair, the tip fins, two fusion
	// mains on a tank, nose and main gear - every building step done
	vdef::VesselDef d;
	{
		std::vector<vdef::Finding> fi;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/CalibDG/vessel.def", d, fi));
	}
	guide::SetSpaceplane (d);
	f.balanced = 1;
	st = guide::Steps (d, &c, f);
	for (const char *id : { "plane.fuselage", "plane.wings", "plane.tail", "plane.engines", "plane.gear", "plane.balance" }) {
		INFO (id);
		CHECK (StepOf (st, id).done);
	}
	REQUIRE (guide::Current (st) >= 0);
	CHECK (st[guide::Current (st)].id == "plane.fly");
	CHECK (st[guide::Current (st)].where == guide::NONE);
	// the balance: as the Checks list has it (Facts), else partsaero::Check's margin worked out here
	f.balanced = 0;
	CHECK_FALSE (StepOf (guide::Steps (d, &c, f), "plane.balance").done);
	f.balanced = -1;
	{
		partsaero::Balance b = partsaero::Check (d);
		CHECK (StepOf (guide::Steps (d, &c, f), "plane.balance").done == (b.valid && b.share >= partsaero::BALANCED));
	}
	f.balanced = 1;
	// flown: once; twice as it was (the same definition: not "again"); then a second definition flown
	f.flights = 1, f.versions = 1;
	st = guide::Steps (d, &c, f);
	CHECK (StepOf (st, "plane.fly").done);
	CHECK (st[guide::Current (st)].id == "plane.again");
	CHECK (st[guide::Current (st)].where == guide::FLIGHTS);
	f.flights = 2;
	CHECK_FALSE (StepOf (guide::Steps (d, &c, f), "plane.again").done);
	f.versions = 2;
	st = guide::Steps (d, &c, f);
	CHECK (StepOf (st, "plane.again").done);
	CHECK (guide::Current (st) == -1);
	f = guide::Facts ();
	f.balanced = 1;
	auto without = [&](std::initializer_list<const char *> ids) {
		vdef::VesselDef x = d;
		for (const char *id : ids)
			x.parts.erase (std::remove_if (x.parts.begin (), x.parts.end (), [&](const vdef::Part &p) { return p.id == id; }), x.parts.end ());
		return x;
	};
	// a wing without its twin is not a pair
	CHECK_FALSE (StepOf (guide::Steps (without ({ "wing_m" }), &c, f), "plane.wings").done);
	// no tail without the fins; the fins begun as the plain Shapes panel's "tail" are one; as its "canard", neither a
	// tail nor wings
	CHECK_FALSE (StepOf (guide::Steps (without ({ "tipfin", "tipfin_m" }), &c, f), "plane.tail").done);
	{
		vdef::VesselDef x = d;
		for (vdef::Part &p : x.parts) if (p.id == "tipfin") p.extra["kit"]["starter"] = "tail";
		CHECK (StepOf (guide::Steps (x, &c, f), "plane.tail").done);
		x = without ({ "wing", "wing_m" });
		CHECK_FALSE (StepOf (guide::Steps (x, &c, f), "plane.wings").done); // (the tip fins are no wings)
		for (vdef::Part &p : x.parts) if (p.id == "tipfin") p.extra["kit"]["starter"] = "canard";
		auto cs = guide::Steps (x, &c, f);
		CHECK_FALSE (StepOf (cs, "plane.tail").done);
		CHECK_FALSE (StepOf (cs, "plane.wings").done);
	}
	// a body without its cabin is not the fuselage step's
	{
		vdef::VesselDef x = d;
		for (vdef::Part &p : x.parts) if (p.id == "body") p.extra["kit"]["params"].erase ("cabin");
		CHECK_FALSE (StepOf (guide::Steps (x, &c, f), "plane.fuselage").done);
	}
	// gear: the main pair alone is two points
	CHECK_FALSE (StepOf (guide::Steps (without ({ "gear_nose" }), &c, f), "plane.gear").done);
	// engines: none in the main group, or a main engine with no tank, is not fed; a crossfeed (a docked member's tank:
	// the member in the stack, as Tests/Stacks/Crossfeed's external tank) is; a member's tank of a member not in the
	// stack (removed, misspelt) is not - the validator's error
	{
		vdef::VesselDef x = d;
		x.groups.main.clear ();
		CHECK_FALSE (StepOf (guide::Steps (x, &c, f), "plane.engines").done);
		x = d;
		for (vdef::Thruster &t : x.thrusters) t.tank.clear ();
		CHECK_FALSE (StepOf (guide::Steps (x, &c, f), "plane.engines").done);
		x.extra["stack"] = vdef::json{ { "members", vdef::json::array ({ vdef::json{ { "id", "et" }, { "class", "Crossfeed/ET" } } }) },
			{ "joints", vdef::json::array ({ vdef::json{ { "id", "sep" }, { "a", "ship:aft" }, { "b", "et:top" }, { "push", 1 } } }) } };
		for (vdef::Thruster &t : x.thrusters) t.tank = "et/lh2";
		CHECK (StepOf (guide::Steps (x, &c, f), "plane.engines").done);
		for (vdef::Thruster &t : x.thrusters) t.tank = "gone/lh2";
		CHECK_FALSE (StepOf (guide::Steps (x, &c, f), "plane.engines").done);
		x.extra.erase ("stack");
		for (vdef::Thruster &t : x.thrusters) t.tank = "et/lh2";
		CHECK_FALSE (StepOf (guide::Steps (x, &c, f), "plane.engines").done);
	}
	// skipped steps are kept as a rocket's are
	guide::Skip (d, "plane.gear");
	CHECK (StepOf (guide::Steps (d, &c, f), "plane.gear").skipped);
}

// [r19] task 8.1 fix 1: a spaceplane (creator.kind) rests level on its belly from its first part - a lone fuselage
// does not stand on its tail as a rocket's does (a ship without the key: as before)
TEST_CASE ("[r19] a spaceplane's lone fuselage rests on its belly", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	auto base = [](const vdef::VesselDef &d) -> const vdef::TouchdownSet * {
		for (const auto &s : d.gear.sets) if (s.id == "base") return &s;
		return nullptr;
	};
	for (bool plane : { true, false }) {
		INFO ((plane ? "a spaceplane" : "no kind"));
		vdef::VesselDef d;
		d.className = "LoneBody";
		if (plane) guide::SetSpaceplane (d);
		std::string err;
		kit::Attach root;
		REQUIRE (kit::AddPart (d, c, { "Shapes/fuselage", "dg_body", "", "fuselage" }, root, &err) == "fuselage");
		const vdef::TouchdownSet *b = base (d);
		REQUIRE (b);
		REQUIRE (b->points.size () == 3);
		if (plane) {
			// level: the three points at one height, the nose first, then left and right aft
			for (const auto &p : b->points) CHECK_THAT (p.pos[1], WithinAbs (b->points[0].pos[1], 1e-6));
			CHECK (b->points[0].pos[2] > b->points[1].pos[2] + 5);
			CHECK (b->points[1].pos[0] < 0);
			CHECK (b->points[2].pos[0] > 0);
		} else {
			for (const auto &p : b->points) CHECK_THAT (p.pos[2], WithinAbs (b->points[0].pos[2], 1e-6)); // (a ring at its tail)
		}
	}
}

// [r19] task 6.4: a stack launch (vdef::StackLaunch: stack members, and a sequence that releases the launch stand or
// lights engines before anything drops) stands upright on its tail, whatever its root's wings and wheels: the
// Shuttle-like stack's orbiter (Tests/Kit/CalibShuttleStack). The belly rule stays for spaceplanes and single-body planes:
// CalibDG and the lone CalibShuttle orbiter rest level on their bellies. The sequence written (or taken out) in the
// hangar turns the stance with it: the old base is the kit's, not the author's edit
TEST_CASE ("[r19] a stack launch stands on its tail, a plane on its belly", "[r19]")
{
	kit::Catalogue c = Cat ();
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::AddShapeTypes (c);
	auto load = [](const char *cls) {
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/" + cls + "/vessel.def", d, f));
		return d;
	};
	// Save's steps (the hangar's BeforeSave): the kit's values, edits tracked, rewired
	auto save = [&](vdef::VesselDef d) {
		std::vector<std::string> notes;
		kit::CopyKitValues (d, c, &notes);
		kit::Rewire (d, c);
		kit::TrackEdits (d, c);
		return d;
	};
	// an edit committed in the hangar (Build's BeforeCommit: edits tracked against the ship as last committed), then saved
	auto commit = [&](const vdef::VesselDef &was, vdef::VesselDef now) {
		kit::TrackEdits (now, c, &was);
		return save (now);
	};
	auto base = [](const vdef::VesselDef &d) -> const vdef::TouchdownSet * {
		for (const auto &s : d.gear.sets) if (s.id == "base") return &s;
		return nullptr;
	};
	// upright: a ring at the tail (one z, across the axis)
	auto upright = [&](const vdef::VesselDef &d) {
		const vdef::TouchdownSet *b = base (d);
		REQUIRE (b);
		REQUIRE (b->points.size () == 3);
		bool ring = true;
		for (const auto &p : b->points) ring = ring && std::fabs (p.pos[2] - b->points[0].pos[2]) < 1e-6;
		return ring;
	};
	// level: the three at one height, the nose first
	auto level = [&](const vdef::VesselDef &d) {
		const vdef::TouchdownSet *b = base (d);
		REQUIRE (b);
		REQUIRE (b->points.size () == 3);
		bool flat = true;
		for (const auto &p : b->points) flat = flat && std::fabs (p.pos[1] - b->points[0].pos[1]) < 1e-6;
		return flat && b->points[0].pos[2] > b->points[1].pos[2] + 5;
	};
	const vdef::VesselDef stack = load ("CalibShuttleStack"), dg = load ("CalibDG"), orbiter = load ("CalibShuttle");
	CHECK (vdef::StackLaunch (stack));
	CHECK_FALSE (vdef::StackLaunch (dg));
	CHECK_FALSE (vdef::StackLaunch (orbiter));
	{
		INFO ("the rule's edges (fix 1): read from the steps as the stack runs them");
		using vdef::json;
		auto with = [&](const vdef::VesselDef &base, json seq) { vdef::VesselDef d = base; d.extra["sequence"] = seq; return d; };
		// no members, a sequence releasing the stand (a single-body rocket or plane): no stack launch
		vdef::VesselDef single = with (orbiter, json::array ({ json{ { "id", "release" }, { "do", { { "release", "stand" } } } } }));
		CHECK_FALSE (vdef::StackLaunch (single));
		vdef::VesselDef emptyStack = single;
		emptyStack.extra["stack"] = json{ { "members", json::array () } };
		CHECK_FALSE (vdef::StackLaunch (emptyStack));
		// release in its array form
		CHECK (vdef::StackLaunch (with (stack, json::array ({ json{ { "id", "r" }, { "do", { { "release", json::array ({ "stand" }) } } } } }))));
		// a jettison first drops something: launched from a carrier
		CHECK_FALSE (vdef::StackLaunch (with (stack, json::array ({ json{ { "id", "j" }, { "do", json::array ({ json{ { "jettison", "body_flap" } }, json{ { "ignite", "ship" } } }) } } }))));
		// a release of anything but the stand lets something go first (an attachment): no stack launch
		CHECK_FALSE (vdef::StackLaunch (with (stack, json::array ({ json{ { "id", "h" }, { "do", { { "release", "hook" } } } },
			json{ { "id", "go" }, { "do", { { "ignite", "ship" } } } } }))));
		// a step lighting the engines then dropping: lit first, a lift-off
		CHECK (vdef::StackLaunch (with (stack, json::array ({ json{ { "id", "g" }, { "do", json::array ({ json{ { "ignite", "ship" } }, json{ { "separate", "etsep" } } }) } } }))));
	}
	{
		INFO ("the stack as committed, saved: its orbiter upright, on its tail");
		const vdef::VesselDef s = save (stack);
		CHECK (upright (s));
		CHECK_FALSE (level (s));
		// the tail: the orbiter's aft end (its frame's z from there), not its nose
		const vdef::TouchdownSet *b = base (s);
		REQUIRE (b);
		CHECK (b->points[0].pos[2] < 2.0);
		// the wheels still there for a landing (their own set, by the gear's animation)
		bool gear = false;
		for (const auto &g : s.gear.sets) if (g.id == "gear") gear = true;
		CHECK (gear);
		// made standing on it (Orbiter lands a ship as made on its first set), its gear in (the wheels' set waits for it)
		CHECK (s.gear.sets[0].id == "base");
		for (const auto &a : s.animations) if (a.id == "deploy" || a.id == "gear_main_deploy") { INFO (a.id); CHECK ((a.start && *a.start == 0.0)); }
		// [accfixA] fix 1 (the coordinator's ruling): made a spaceplane, it launches level from the runway, on its belly -
		// unless the player chooses "upright"
		vdef::VesselDef sp = stack;
		tech::SetSpaceplane (sp, true);
		CHECK_FALSE (tech::StackLaunch (sp));
		CHECK (level (commit (stack, sp)));
		tech::SetLaunchChoice (sp, "upright");
		CHECK (tech::StackLaunch (sp));
		CHECK (upright (commit (stack, sp)));
	}
	{
		INFO ("a Legacy stack launch keeps its stance: on its belly");
		vdef::VesselDef legacy = stack;
		tech::Set (legacy, tech::LEGACY);
		CHECK (vdef::StackLaunch (legacy));
		CHECK_FALSE (tech::StackLaunch (legacy));
		CHECK (tech::StackLaunch (stack));
		CHECK (level (commit (stack, legacy)));
	}
	{
		INFO ("CalibDG: level on its belly");
		CHECK (level (save (dg)));
	}
	{
		INFO ("the orbiter alone: level on its belly");
		const vdef::VesselDef o = save (orbiter);
		CHECK (level (o));
		// on its wheels as made, as before
		CHECK (o.gear.sets[0].id == "gear");
		for (const auto &a : o.animations) if (a.id == "deploy") CHECK (a.start.value_or (a.initial) == 1.0);
	}
	vdef::VesselDef parked = stack;
	parked.extra.erase ("sequence");
	CHECK_FALSE (vdef::StackLaunch (parked));
	const vdef::VesselDef parkedSaved = commit (stack, parked);
	{
		INFO ("the sequence taken out in the hangar: no stack launch, on its belly");
		CHECK (level (parkedSaved));
	}
	{
		INFO ("the sequence written again in the hangar: upright");
		CHECK (upright (commit (parkedSaved, stack)));
	}
	{
		INFO ("a carrier: its first step drops the member, then lights it: on its belly");
		vdef::VesselDef carrier = parkedSaved;
		carrier.extra["sequence"] = vdef::json::array ({
			vdef::json{ { "id", "drop" }, { "do", { { "separate", "etsep" } } } },
			vdef::json{ { "id", "go" }, { "do", { { "ignite", "ship" } } } } });
		CHECK_FALSE (vdef::StackLaunch (carrier));
		CHECK (level (commit (parkedSaved, carrier)));
	}
	{
		INFO ("lit at lift-off with no stand step: a stack launch, upright");
		vdef::VesselDef lit = parkedSaved;
		lit.extra["sequence"] = vdef::json::array ({ vdef::json{ { "id", "liftoff" }, { "do", { { "ignite", vdef::json::array ({ "ship", "srb_l" }) } } } } });
		CHECK (vdef::StackLaunch (lit));
		CHECK (upright (commit (parkedSaved, lit)));
	}
}

// [m2a] The kit's first ships written by hand (design 5, M2a: a rocket, a lander and a spaceplane's
// fittings): Tests/Kit/<ship>/hand.def names each part's kit type and size (or a shape's
// parameters) and where it hangs, nothing else of it; Save's copy of the kit's values fills them in.
// The result must equal the committed vessel.def the scenario tests fly (CREATOR_KIT_SHIPS=write
// writes them again, and prints each ship's figures).
TEST_CASE ("The hand-written kit ships are what Save makes of them", "[m2a]")
{
	const kit::Catalogue &c = Cat ();
	const char *mode = getenv ("CREATOR_KIT_SHIPS");
	bool write = mode && std::string (mode) == "write";
	for (const char *ship : { "KitRocket", "KitRocket/S1", "KitRocket/S2", "KitLander", "KitPlane", "KitSixty", "KitBoosters", "KitStand", "KitStandRel", "KitHall", "KitHallFuture" }) {
		INFO (ship);
		std::string dir = std::string (SOURCE_DIR) + "/Tests/Kit/" + ship;
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (dir + "/hand.def", d, f));
		std::vector<std::string> notes;
		CHECK (kit::CopyKitValues (d, c, &notes) > 0);
		for (auto &n : notes) WARN (n);
		CHECK (notes.empty ());
		// a ship Orbiter takes: no errors
		std::vector<vdef::Finding> v;
		vdef::Validate (d, v);
		for (auto &x : v) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
		if (write) {
			// (the header: hand.def's comment, then where the file comes from)
			std::ifstream in (dir + "/hand.def");
			std::string head, line;
			while (std::getline (in, line) && line.rfind ("//", 0) == 0) head += line + "\n";
			head += "// (vessel.def: hand.def with the kit's values copied in by Save; do not edit, write it again:\n"
				"// CREATOR_KIT_SHIPS=write Creator.Kit \"[m2a]\")\n";
			std::ofstream (dir + "/vessel.def") << head << vdef::Write (d);
			vdef::MassProps mp = vdef::ComputeMassProps (d);
			double fuel = 0, thrust = 0;
			for (const vdef::Tank &t : d.tanks) fuel += t.capacity * t.initial;
			for (const vdef::Thruster &t : d.thrusters) if (t.dir[2] > 0.9) thrust += t.thrust;
			printf ("%s: %zu parts, dry %.0f kg, propellant %.0f kg, main thrust %.0f kN, TWR full %.2f, cg [%.2f %.2f %.2f], size %.1f\n",
				ship, d.parts.size (), mp.mass, fuel, thrust / 1e3, thrust / ((mp.mass + fuel) * 9.80665), mp.cg[0], mp.cg[1], mp.cg[2], d.size.value_or (0));
			for (const auto &s : d.gear.sets) {
				printf ("   gear set %s:", s.id.c_str ());
				for (const auto &p : s.points) printf (" [%.2f %.2f %.2f]", p.pos[0], p.pos[1], p.pos[2]);
				printf ("\n");
			}
			if (partsaero::Uses (d, &c)) {
				auto b = partsaero::Check (d);
				printf ("   balance: cg %.2f, pitch np %.2f margin %.2f m (%.1f %%), yaw %.1f %%: %s\n", b.cg, b.pitch.np, b.pitch.margin, 100 * b.pitch.share, 100 * b.yaw.share, b.state.c_str ());
			}
		} else {
			vdef::VesselDef g;
			std::vector<vdef::Finding> gf;
			REQUIRE (vdef::ParseFile (dir + "/vessel.def", g, gf));
			RequireEqual (d, g);
		}
	}
}

// [m2a] The side decoupler takes a solid booster on its side node (design 5, M2a with the propulsion
// parts): on a core tank's skin, its outer "side" node is free; the solid's own "side" node (a
// different size: a side node is no ring) meets it, by itself (Suggest, as Build places a part in
// hand) and by a click on the node (the node left to the model, as Build's snap does). The booster
// stands beside the core, its axis along the core's, the two side nodes together.
TEST_CASE ("A solid booster goes on a side decoupler's side node", "[m2a]")
{
	const kit::Catalogue &c = Cat ();
	REQUIRE (c.Find ("Stock/solid"));
	REQUIRE (c.Find ("Stock/decoupler_side"));
	for (int byClick = 0; byClick < 2; byClick++) {
		INFO ((byClick ? "by a click on the node" : "by itself"));
		vdef::VesselDef d;
		d.className = "SideBooster";
		std::string err;
		REQUIRE (kit::AddPart (d, c, { "Stock/tank", "30x06", "", "core" }, kit::Attach (), &err) == "core");
		kit::Attach a;
		a.mode = kit::Attach::SURFACE, a.parent = "core", a.pos = Vec3{ 1.517, 0, 3 }, a.normal = Vec3{ 1, 0, 0 };
		REQUIRE (kit::AddPart (d, c, { "Stock/decoupler_side", "", "", "sep" }, a, &err) == "sep");
		bool free = false;
		for (const kit::FreeNode &f : kit::FreeNodes (d, c)) if (f.part == "sep" && f.node == "side") free = f.kind == "side";
		CHECK (free);
		kit::NewPart np{ "Stock/solid", "13x05", "", "booster" };
		kit::Attach at;
		if (byClick) at.mode = kit::Attach::NODE, at.parent = "sep", at.parentNode = "side";
		else {
			REQUIRE (kit::Suggest (d, c, np, at));
			CHECK (at.parent == "sep");
			CHECK (at.parentNode == "side");
			CHECK (at.node == "side");
		}
		REQUIRE (kit::AddPart (d, c, np, at, &err) == "booster");
		const vdef::Part *b = d.FindPart ("booster");
		REQUIRE (b);
		CHECK (b->attachAt == "side");
		vdef::Placement pl = vdef::PlacementOf (d, *b);
		Vec3 axis = pl.ApplyDir (Vec3{ 0, 0, 1 });
		CHECK_THAT (axis[2], WithinAbs (1.0, 1e-6));   // along the core
		Vec3 mid = pl.Apply (Vec3{ 0, 0, 2.6 });       // its side node's height, on its axis
		CHECK_THAT (mid[2], WithinAbs (3.0, 1e-3));
		CHECK_THAT (mid[0], WithinAbs (1.517 + 0.226 + 0.65, 1e-3));
		// Save's copy of it: the same ship
		vdef::VesselDef r;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::Parse (vdef::Write (d), r, f));
		kit::CopyKitValues (r, c);
		RequireEqual (r, d);
	}
}

// =======================================================================
// [impl16] The second acceptance playtest (out/vessel-format/impl13-acceptance2): decouplers placed
// in the editor make no stages; engines with nothing they can burn; a tank picked by hand lost

using vdef::json;

namespace {
	vdef::VesselDef ReadDef (const std::string &rel)
	{
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/" + rel, d, f));
		return d;
	}
	// a Build edit as the hangar commits it: the steps written from the decouplers again
	template <typename F> void Edit (vdef::VesselDef &d, F f)
	{
		vdef::VesselDef before = d;
		f ();
		stages::UpdateDecouplerSequence (before, d);
	}
	std::vector<std::string> StepIds (const vdef::VesselDef &d)
	{
		std::vector<std::string> out;
		if (d.extra.contains ("sequence")) for (const auto &s : d.extra["sequence"]) out.push_back (s.value ("id", std::string ()));
		return out;
	}
	stages::Model Staged (const vdef::VesselDef &d) { return stages::Build (d, {}); }
}

// The tester's first ship (flight 1: H2 core, 4 side decouplers holding 4 solid boosters, no
// sequence): the Stages page said "one vessel" and Space dropped nothing. Its decouplers now say
// why (no step drops them), and Fix it writes the steps: release the stand, drop the boosters
TEST_CASE ("The tester's staged rocket: its decouplers leave in no step, Fix it writes them", "[impl16]")
{
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept2/flight1.def");
	auto probs = stages::DecouplerProblems (d);
	REQUIRE (probs.size () == 1);
	CHECK (probs[0].fix == "write-steps");
	CHECK (probs[0].text.find ("The 4 side decouplers leave in no step") == 0);
	CHECK (stages::AddMissingDropSteps (d) == 2);
	CHECK (StepIds (d) == std::vector<std::string>{ "release", "drop1" });
	CHECK (d.extra["sequence"][1]["do"]["jettison"].size () == 8);
	CHECK (d.extra["sequence"][1]["label"] == "Drop the boosters");
	CHECK (stages::DecouplerProblems (d).empty ());
	stages::Model m = Staged (d);
	REQUIRE (m.drops.size () == 1);
	CHECK (m.drops[0].what == "4 boosters and 4 side decouplers");
	CHECK (m.drops[0].fuel > 0);
	// (on paper the release step is the first press, before anything burns: no delta-v "until" it)
	REQUIRE (m.burn.dvBySegment.size () == 3);
	CHECK (m.burn.dvBySegment[0] < 1.0);
	CHECK (m.burn.dvBySegment[1] > 100.0);
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	CHECK (PadReleaseStep (d) == 0);
}

// Built in the editor, part by part: the side decouplers hold nothing yet (a Check says so, no
// step); the boosters on their outer nodes make the step at once; a stack decoupler with a stage
// under it adds "everything below the decoupler", after the boosters. The author's own sequence
// is never written over
TEST_CASE ("Decouplers placed in the editor make their steps at once", "[impl16]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d;
	d.className = "Staged";
	std::string err;
	Edit (d, [&] { REQUIRE (kit::AddPart (d, c, { "Stock/pod", "20", "", "pod" }, kit::Attach (), &err) == "pod"); });
	kit::Attach a;
	REQUIRE (kit::Suggest (d, c, { "Stock/tank", "20x08" }, a));
	Edit (d, [&] { REQUIRE (kit::AddPart (d, c, { "Stock/tank", "20x08", "", "tank" }, a, &err) == "tank"); });
	REQUIRE (kit::Suggest (d, c, { "Stock/decoupler", "20" }, a));
	Edit (d, [&] { REQUIRE (kit::AddPart (d, c, { "Stock/decoupler", "20", "", "dec" }, a, &err) == "dec"); });
	CHECK (StepIds (d).empty ()); // (nothing under the decoupler yet: it splits nothing)
	REQUIRE (!stages::DecouplerProblems (d).empty ());
	CHECK (stages::DecouplerProblems (d)[0].text.find ("holds nothing") != std::string::npos);
	REQUIRE (kit::Suggest (d, c, { "Stock/tank", "20x08" }, a));
	Edit (d, [&] { REQUIRE (kit::AddPart (d, c, { "Stock/tank", "20x08", "", "tank2" }, a, &err) == "tank2"); });
	REQUIRE (kit::Suggest (d, c, { "Stock/engine_h2_vac", "20" }, a));
	Edit (d, [&] { REQUIRE (kit::AddPart (d, c, { "Stock/engine_h2_vac", "20", "", "engine" }, a, &err) == "engine"); });
	CHECK (StepIds (d) == std::vector<std::string>{ "release", "drop1" });
	CHECK (d.extra["sequence"][1]["do"]["jettison"] == json ({ "dec", "tank2", "engine" }));
	// four side decouplers on the upper tank, then a booster on each one's outer node
	kit::Attach s;
	s.mode = kit::Attach::SURFACE, s.parent = "tank", s.pos = Vec3{ 1.0, 0, 2.0 }, s.normal = Vec3{ 1, 0, 0 };
	std::vector<std::string> decs;
	Edit (d, [&] { decs = kit::AddParts (d, c, { "Stock/decoupler_side", "m" }, s, 4, false, &err); });
	REQUIRE (decs.size () == 4);
	CHECK (StepIds (d) == std::vector<std::string>{ "release", "drop1" }); // (they hold nothing yet)
	{ // ([impl16] B: one click on one decoupler's node: a booster on each of the four)
		kit::Attach n;
		n.mode = kit::Attach::NODE, n.parent = decs[1], n.parentNode = "side";
		std::vector<std::string> b;
		Edit (d, [&] { b = kit::AddParts (d, c, { "Stock/solid", "13x10" }, n, 1, false, &err); });
		REQUIRE (b.size () == 4);
		for (const auto &x : b) CHECK (kit::SymGroup (d, x).size () == 4);
	}
	REQUIRE (StepIds (d) == std::vector<std::string>{ "release", "drop1", "drop2" });
	CHECK (d.extra["sequence"][1]["label"] == "Drop the boosters");
	CHECK (d.extra["sequence"][1]["do"]["jettison"].size () == 8);
	CHECK (d.extra["sequence"][2]["do"]["jettison"][0] == "dec");
	CHECK (stages::DecouplerProblems (d).empty ());
	CHECK (Staged (d).drops.size () == 2);
	// the author's own sequence stays
	d.extra["sequence"][1]["label"] = "Boosters away";
	Edit (d, [&] { kit::RemovePart (d, c, "engine"); });
	CHECK (d.extra["sequence"][1]["label"] == "Boosters away");
}

// Built from the bottom up (the engine the first part): the pod is on the side that would leave.
// The Check says so; Fix it (Reroot) makes the pod the first part, the steps follow
TEST_CASE ("A rocket built from the engine up: the pod becomes the first part", "[impl16]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d;
	d.className = "Upside";
	std::string err;
	REQUIRE (kit::AddPart (d, c, { "Stock/engine_h2_vac", "20", "", "engine" }, kit::Attach (), &err) == "engine");
	auto up = [&](const std::string &type, const std::string &size, const std::string &id) {
		kit::Attach a;
		for (const kit::FreeNode &f : kit::FreeNodes (d, c)) if (f.dir[2] > 0.5 && f.kind == "stack") { a.mode = kit::Attach::NODE, a.parent = f.part, a.parentNode = f.node; }
		REQUIRE (kit::AddPart (d, c, { type, size, "", id }, a, &err) == id);
	};
	up ("Stock/tank", "20x08", "tank");
	up ("Stock/decoupler", "20", "dec");
	up ("Stock/tank", "20x08", "tank2");
	up ("Stock/pod", "20", "pod");
	auto probs = stages::DecouplerProblems (d);
	REQUIRE (probs.size () == 1);
	CHECK (probs[0].fix == "reroot");
	CHECK (probs[0].text.find ("the pod is on the side that would leave") != std::string::npos);
	CHECK (stages::DropOrder (d).empty ());
	vdef::Placement before = vdef::PlacementOf (d, *d.FindPart ("engine"));
	vdef::VesselDef was = d;
	REQUIRE (kit::Reroot (d, c, "pod", &err));
	stages::UpdateDecouplerSequence (was, d);
	CHECK (d.parts[0].id == "pod");
	CHECK (d.FindPart ("pod")->parent.empty ());
	CHECK (d.FindPart ("tank2")->parent == "pod");
	CHECK (d.FindPart ("engine")->parent == "tank");
	vdef::Placement after = vdef::PlacementOf (d, *d.FindPart ("engine"));
	for (int i = 0; i < 3; i++) CHECK_THAT (after.pos[i], WithinAbs (before.pos[i], 1e-9));
	CHECK (stages::DecouplerProblems (d).empty ());
	REQUIRE (StepIds (d) == std::vector<std::string>{ "release", "drop1" });
	CHECK (d.extra["sequence"][1]["do"]["jettison"] == json ({ "dec", "tank", "engine" }));
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	// Save's copy of it: the same ship
	vdef::VesselDef r;
	std::vector<vdef::Finding> rf;
	REQUIRE (vdef::Parse (vdef::Write (d), r, rf));
	kit::CopyKitValues (r, c);
	RequireEqual (r, d);
}

// A jettison nothing is picked for yet is a valid step (it drops nothing, a warning): the step and
// its picker stay (it was an error: "Not respawned", the effect lost)
TEST_CASE ("A new jettison with nothing picked is kept", "[impl16]")
{
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept2/flight1.def");
	d.extra["sequence"] = json::parse (R"([ { "id": "s1", "label": "New step", "do": [ { "jettison": [] } ] } ])");
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	bool warned = false;
	for (auto &x : f) { if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x)); if (x.message.find ("no part picked yet") != std::string::npos) warned = true; }
	CHECK (warned);
	stages::Model m = Staged (d);
	REQUIRE (m.steps.size () == 1);
	REQUIRE (m.steps[0].effects.size () == 1);
	CHECK (m.steps[0].effects[0].op == "jettison");
	bool said = false;
	for (const auto &ck : stages::Checks (m)) if (ck.text.find ("drops nothing yet") != std::string::npos) said = true;
	CHECK (said);
}

// The tester's second ship (flight 2): three fusion engines on an engine plate under an interstage
// adapter, hydrogen tanks: no thrust on the pad, while the hangar said TWR 3.18. Each engine is
// said to have nothing it can burn; Fix it fills the tanks with fusion fuel, and the feeds then
// reach the engines through the adapter and the plate (structure, not decouplers)
TEST_CASE ("Engines that burn what no tank holds are found; feeds reach through an adapter and a plate", "[impl16]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept2/flight2.def");
	auto un = kit::UnfedEngines (d, c);
	REQUIRE (un.size () == 3);
	for (const auto &u : un) {
		CHECK (u.needs == "fusion");
		CHECK (u.tank.empty ());
		CHECK (u.has == std::vector<std::string>{ "hydrogen" });
	}
	CHECK (kit::FeedEngines (d, c) == 2);
	CHECK (kit::UnfedEngines (d, c).empty ());
	for (const auto &t : d.thrusters)
		if (t.id == "main" || t.id == "engine3_main" || t.id == "engine4_main") {
			INFO (t.id);
			CHECK (!t.tank.empty ());
			CHECK (t.extra.contains ("feed")); // (both tanks, through the adapter and the plate)
		}
	Figures fg = ComputeFigures (d);
	CHECK (fg.hasMain);
	CHECK (fg.dv > 1000);
}

// The tester picked a tank for each engine in Systems (Guided), but Save lost it: a key the kit
// makes but did not make for this element (no tank of the engine's kind) was not tagged as the
// author's. Now it is kept through Save; a tank of the wrong kind is still an unfed engine
TEST_CASE ("A tank picked by hand for a kit engine is kept by Save", "[impl16]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept2/flight2.def");
	for (auto &t : d.thrusters) if (t.id == "main") t.tank = "main";
	kit::TrackEdits (d, c);
	vdef::VesselDef r;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::Parse (vdef::Write (d), r, f));
	kit::CopyKitValues (r, c);
	kit::Rewire (r, c);
	const vdef::Thruster *t = r.FindThruster ("main");
	REQUIRE (t);
	CHECK (t->tank == "main");
	auto un = kit::UnfedEngines (r, c);
	bool mismatch = false;
	for (const auto &u : un) if (u.thruster == "main") mismatch = u.tank == "main" && u.tankHolds == "hydrogen";
	CHECK (mismatch);
}

// [impl16] B (6): removing the root takes the whole ship; re-rooted on the next part, the pod goes with
// only what is fixed to it
TEST_CASE ("The root removed alone, the next part the first", "[impl16]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept2/flight1.def");
	size_t n = d.parts.size ();
	vdef::VesselDef all = d;
	kit::RemovePart (all, c, "pod");
	CHECK (all.parts.empty ());
	std::string err;
	REQUIRE (kit::Reroot (d, c, "tank", &err));
	kit::RemovePart (d, c, "pod");
	CHECK (d.parts.size () == n - 1); // (nothing else hangs from this pod)
	CHECK (d.parts[0].id == "tank");
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
}

// [impl16] B (9): the tester's RCS blocks broke off as the chute opened (8.6 g): the canopy took its
// drag area linearly from 180 m/s. Reefed, the opening is about 4.7 g on paper, and the RCS blocks
// (rated 12 g) are not flagged; opened linearly they would be
TEST_CASE ("The parachute opens reefed; parts rated below its load are named", "[impl16]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Kit/KitBoosters/hand.def");
	kit::CopyKitValues (d, c);
	stages::Chute ch = stages::ChuteOpening (d);
	REQUIRE (ch.has);
	CHECK (ch.speed == 180);
	CHECK (ch.peakG > 3.5);
	CHECK (ch.peakG < 5.5);
	CHECK (ch.weak.empty ());
	for (auto &e : d.aero.dragElements) if (e.id == "parachute_chute") e.channel = "anim:" + e.channel.substr (e.channel.find ("anim:") + 5, e.channel.find (',') - e.channel.find ("anim:") - 5);
	stages::Chute lin = stages::ChuteOpening (d);
	CHECK (lin.peakG > 7.0);
	CHECK (lin.weak.size () >= 4);
	INFO (lin.text);
	CHECK (lin.text.find ("4 RCS blocks") != std::string::npos);
}

// =======================================================================
// [impl18] The third acceptance playtest (out/vessel-format/impl17-acceptance3): the tester's Kestrel
// (Tests/Creator/Accept3: flight 1's definition, and flight 4's with four RCS bottles on the upper
// stage): a pod, a hydrogen upper stage with its vacuum engine inside an interstage adapter, a
// kerosene core, two solid boosters on side decouplers

namespace {
	// the steps' decouplers, in order (the first decoupler each step drops; "" none)
	std::vector<std::string> DropDecs (const vdef::VesselDef &d)
	{
		std::vector<std::string> out;
		for (const auto &st : d.extra["sequence"]) {
			json dd = st["do"];
			if (dd.is_object ()) dd = json::array ({ dd });
			std::string dec;
			for (const auto &e : dd)
				if (e.contains ("jettison") && dec.empty ()) for (const auto &t : e["jettison"]) if (dec.empty () && stages::PartKind (d, t) .find ("ecoupler") != std::string::npos) dec = t;
			out.push_back (dec);
		}
		return out;
	}
	bool Fires (const json &st, const std::string &engine)
	{
		json dd = st["do"];
		if (dd.is_object ()) dd = json::array ({ dd });
		for (const auto &e : dd)
			if (e.contains ("ignite")) for (const auto &t : (e["ignite"].is_array () ? e["ignite"] : json::array ({ e["ignite"] }))) if (t == engine) return true;
		return false;
	}
}

// (8) The steps the editor writes drop bottom up, the side boosters first, the pod's decoupler last;
// a stack decoupler's step also fires the engine of the stage above it (4)
TEST_CASE ("Kestrel: the steps drop bottom up, the boosters first, the upper engine fired by its step", "[impl18]")
{
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel1.def");
	{ // (no sequence at all: the checks have nothing out of order to say, and do not throw)
		vdef::VesselDef n = d;
		n.extra.erase ("sequence");
		CHECK (stages::DropStepsOutOfOrder (n).empty ());
		CHECK_NOTHROW (stages::Checks (Staged (n)));
	}
	json q = stages::DecouplerSequence (d);
	REQUIRE (q.size () == 4);
	d.extra["sequence"] = q;
	CHECK (DropDecs (d) == std::vector<std::string>{ "", "decoupler3", "decoupler2", "decoupler" });
	CHECK (q[1]["label"] == "Drop the boosters");
	CHECK (Fires (q[2], "engine"));
	CHECK (!Fires (q[1], "engine"));
	CHECK (!Fires (q[3], "engine"));
	CHECK (stages::CoveredEngines (d).empty ());
	CHECK (stages::DropStepsOutOfOrder (d).empty ());
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	// on paper the upper engine waits for its step: at lift-off only the core and the boosters burn
	stages::Model m = Staged (d);
	REQUIRE (!m.burn.phases.empty ());
	CHECK_THAT (m.burn.phases[0].F, WithinAbs (2 * 850000.0 + 1100000.0, 1.0));
	bool upper = false;
	for (const auto &ph : m.burn.phases) if (std::fabs (ph.F - 180000.0) < 1.0) upper = true;
	CHECK (upper);
}

// (4) The tester's own sequence: nothing fires the upper engine, so it burns from lift-off inside the
// adapter. A Check says so; Fix it fires it in the step that drops the core
TEST_CASE ("Kestrel: the upper engine fires from lift-off inside the adapter; Fix it lights it at staging", "[impl18]")
{
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel1.def");
	auto up = stages::UpperEngines (d);
	REQUIRE (up.size () == 1);
	CHECK (up[0].engine == "engine");
	CHECK (up[0].decoupler == "decoupler2");
	CHECK (up[0].cover == "adapter");
	CHECK (up[0].inAdapter);
	auto cov = stages::CoveredEngines (d);
	REQUIRE (cov.size () == 1);
	INFO (cov[0].text);
	CHECK (cov[0].fires < 0);
	CHECK (cov[0].text.find ("fires from lift-off inside the adapter") != std::string::npos);
	bool listed = false;
	for (const auto &c : stages::Checks (Staged (d))) if (c.fix == "fire-engines") listed = true;
	CHECK (listed);
	CHECK (stages::FireUpperEngines (d) == 1);
	CHECK (stages::CoveredEngines (d).empty ());
	CHECK (stages::StepFiring (d, "engine") == stages::StepDropping (d, "decoupler2"));
	CHECK (Fires (d.extra["sequence"][2], "engine"));
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	// a fire before the core leaves is no better: still covered, and Fix it moves it
	d.extra["sequence"][2]["do"] = json::array ({ json{ { "jettison", json::array ({ "decoupler2", "tank2", "engine2" }) } } });
	d.extra["sequence"][1]["do"].push_back (json{ { "ignite", json::array ({ "engine" }) } });
	REQUIRE (stages::CoveredEngines (d).size () == 1);
	CHECK (stages::FireUpperEngines (d) == 1);
	CHECK (!Fires (d.extra["sequence"][1], "engine"));
	CHECK (Fires (d.extra["sequence"][2], "engine"));
}

// (8) The default the tester got: the pod's separation before the core's. A Check names it; Fix it
// orders the drop steps. And the editor's own sequence, once the Stages page wrote its steps in list
// form, is still the editor's: the boosters added later are written into it, in their place
TEST_CASE ("Kestrel: drops out of order are found and put right; boosters added later get their step first", "[impl18]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel1.def");
	json &q = d.extra["sequence"];
	std::swap (q[2], q[3]); // (release, boosters, the pod's, the core's: as written by default then)
	std::string why = stages::DropStepsOutOfOrder (d);
	INFO (why);
	CHECK (!why.empty ());
	REQUIRE (stages::OrderDropSteps (d));
	CHECK (DropDecs (d) == std::vector<std::string>{ "", "decoupler3", "decoupler2", "decoupler" });
	CHECK (stages::DropStepsOutOfOrder (d).empty ());

	// the boosters off: the editor writes its steps; the Stages page rewrites them in list form
	vdef::VesselDef e = ReadDef ("Tests/Creator/Accept3/kestrel1.def");
	kit::RemovePart (e, c, "solid");
	kit::RemovePart (e, c, "solid2");
	json w = stages::DecouplerSequence (e);
	REQUIRE (w.size () == 3);
	for (auto &st : w) {
		json dd = st["do"];
		if (dd.is_object ()) dd = json::array ({ dd });
		for (auto &x : dd) if (x.contains ("release")) x["release"] = "stand";
		st["do"] = dd;
	}
	e.extra["sequence"] = w;
	Edit (e, [&] {
		kit::Attach a;
		a.mode = kit::Attach::NODE, a.parent = "decoupler3", a.parentNode = "side";
		std::string err;
		REQUIRE (kit::AddParts (e, c, { "Stock/solid", "13x10" }, a, 1, false, &err).size () == 2);
	});
	CHECK (DropDecs (e) == std::vector<std::string>{ "", "decoupler3", "decoupler2", "decoupler" });
	// an author's own sequence (a step renamed) is not written again, but new boosters get their step,
	// before the stages
	vdef::VesselDef g = e;
	kit::RemovePart (g, c, "solid");
	kit::RemovePart (g, c, "solid2");
	g.extra["sequence"] = json::array ({ g.extra["sequence"][0], g.extra["sequence"][2], g.extra["sequence"][3] });
	g.extra["sequence"][1]["label"] = "Core away";
	Edit (g, [&] {
		kit::Attach a;
		a.mode = kit::Attach::NODE, a.parent = "decoupler3", a.parentNode = "side";
		std::string err;
		REQUIRE (kit::AddParts (g, c, { "Stock/solid", "13x10" }, a, 1, false, &err).size () == 2);
	});
	CHECK (DropDecs (g) == std::vector<std::string>{ "", "decoupler3", "decoupler2", "decoupler" });
	CHECK (g.extra["sequence"][2]["label"] == "Core away");
	// the Fix it for decouplers in no step puts them in their place too
	vdef::VesselDef h = ReadDef ("Tests/Creator/Accept3/kestrel1.def");
	h.extra["sequence"] = json::array ({ h.extra["sequence"][0], h.extra["sequence"][3] }); // (release, the pod's)
	CHECK (stages::AddMissingDropSteps (h) == 2);
	CHECK (DropDecs (h) == std::vector<std::string>{ "", "decoupler3", "decoupler2", "decoupler" });
}

// (5) Flight 2's RCS: all of it in the pod (120 kg), the upper stage with none of its own. Flight 4
// added four bottles on the upper stage: the pod's jets draw on them first, the pod's own last
TEST_CASE ("Kestrel: the RCS's endurance; bottles on the upper stage feed the pod's jets first", "[impl18]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel1.def");
	stages::Rcs r = stages::RcsEndurance (d);
	INFO (r.text);
	REQUIRE (r.has);
	CHECK_THAT (r.kg, WithinAbs (120, 1));
	CHECK (r.seconds > 60);
	CHECK (r.seconds < 400);
	CHECK (r.upperNone);
	CHECK (r.text.find ("RCS propellant 120 kg, lasts about") == 0);
	CHECK (r.text.find ("the upper stage has none after separation") != std::string::npos);
	CHECK (r.text.find ("Drop the tank and engine") != std::string::npos); // (after the core leaves: the upper stage alone)

	vdef::VesselDef b = ReadDef ("Tests/Creator/Accept3/kestrel4.def");
	for (auto &t : b.thrusters) { t.extra.erase ("edited"); } // (the tester's hand-picked tank: the kit's own again)
	kit::Rewire (b, c);
	const vdef::Thruster *j = b.FindThruster ("r1a");
	REQUIRE (j);
	CHECK (j->tank == "attitude");
	REQUIRE (j->extra.contains ("feed"));
	CHECK (j->extra["feed"] == json ({ "attitude", "rcs" }));
	stages::Rcs r4 = stages::RcsEndurance (b);
	INFO (r4.text);
	CHECK_THAT (r4.kg, WithinAbs (120 + 399, 2));
	CHECK (!r4.upperNone);
	// the tester's own pick (all on the bottles) kept, with the kit's feed after it
	vdef::VesselDef t4 = ReadDef ("Tests/Creator/Accept3/kestrel4.def");
	kit::TrackEdits (t4, c);
	kit::Rewire (t4, c);
	CHECK (t4.FindThruster ("r1a")->tank == "attitude");
	// both engines in the main group (a rocket: no hover)
	for (const char *e : { "main", "engine2_main" }) CHECK (std::find (b.groups.main.begin (), b.groups.main.end (), std::string (e)) != b.groups.main.end ());
	CHECK (b.groups.hover.empty ());
}

// (16) Stores in the player's words
TEST_CASE ("Kestrel: tanks named by their parts and what they hold", "[impl18]")
{
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel4.def");
	CHECK (stages::TankName (d, "main") == "Upper tank (hydrogen)");
	CHECK (stages::TankName (d, "tank2") == "Lower tank (kerosene)");
	CHECK (stages::TankName (d, "solid_solid").find ("Booster ") == 0);
	CHECK (stages::TankName (d, "solid_solid").find (" of 2 (solid)") != std::string::npos);
	CHECK (stages::TankName (d, "rcs") == "Pod (RCS)");
	CHECK (stages::TankName (d, "attitude") == "4 bottles (RCS)");
	CHECK (stages::TankName (d, "nope") == "nope");
}

// [impl18] (14) Deleting a mid-stack tank took everything below it ("Remove all 10"). "Only this part": the
// stack under it joins the part above where the nodes fit; what is fixed to it goes with it
TEST_CASE ("Kestrel: a tank in the middle of the stack removed alone, the stack joined up", "[impl18]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel4.def");
	size_t n0 = d.parts.size ();
	auto zOf = [&](const vdef::VesselDef &x, const std::string &id) { const vdef::Part *p = x.FindPart (id); return vdef::PlacementOf (x, *p).pos[2]; };
	double decZ = zOf (d, "decoupler"), adZ = zOf (d, "adapter");
	std::string err;
	// the upper tank: its engine and its four bottles go with it; the adapter (and all below) joins the pod's decoupler
	std::vector<std::string> gone = kit::RemoveOnly (d, c, "tank", &err);
	INFO (err);
	REQUIRE (!gone.empty ());
	CHECK (std::find (gone.begin (), gone.end (), "engine") != gone.end ());
	CHECK (std::find (gone.begin (), gone.end (), "bottle3") != gone.end ());
	CHECK (d.parts.size () == n0 - gone.size ());
	CHECK (d.parts.size () == n0 - 6);
	REQUIRE (d.FindPart ("adapter"));
	CHECK (d.FindPart ("adapter")->parent == "decoupler");
	CHECK (d.FindPart ("solid") != nullptr);
	CHECK (zOf (d, "adapter") > adZ + 10.0); // (moved up by the tank's 12 m)
	CHECK (zOf (d, "adapter") < decZ);
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	// the first part, or one with nothing under it by a node: not offered
	vdef::VesselDef e = ReadDef ("Tests/Creator/Accept3/kestrel4.def");
	CHECK (kit::RemoveOnly (e, c, "pod", &err).empty ());
	CHECK (kit::RemoveOnly (e, c, "bottle", &err).empty ());
}

// [impl18] (14) A plain click puts the part under the part selected (or placed last) when that one is on the axis
TEST_CASE ("A part clicked in the bin goes under the selected stack part", "[impl18]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d;
	d.className = "Click";
	std::string err;
	REQUIRE (kit::AddPart (d, c, { "Stock/pod", "20", "", "pod" }, kit::Attach (), &err) == "pod");
	kit::Attach a;
	REQUIRE (kit::Suggest (d, c, { "Stock/tank", "20x08" }, a));
	REQUIRE (kit::AddPart (d, c, { "Stock/tank", "20x08", "", "tank" }, a, &err) == "tank");
	// side decouplers on the tank, boosters on them: free nodes pointing down at the side too
	kit::Attach s;
	s.mode = kit::Attach::SURFACE, s.parent = "tank", s.pos = Vec3{ 1.0, 0, 2.0 }, s.normal = Vec3{ 1, 0, 0 };
	auto decs = kit::AddParts (d, c, { "Stock/decoupler_side", "m" }, s, 2, false, &err);
	REQUIRE (decs.size () == 2);
	kit::Attach n;
	n.mode = kit::Attach::NODE, n.parent = decs[0], n.parentNode = "side";
	auto b = kit::AddParts (d, c, { "Stock/solid", "13x10" }, n, 1, false, &err);
	REQUIRE (b.size () == 2);
	kit::Attach x;
	REQUIRE (kit::Suggest (d, c, { "Stock/decoupler", "20" }, x, "tank"));
	CHECK (x.parent == "tank");
	CHECK (x.parentNode == "aft");
	// a booster selected is at the side: not taken as "under it"
	kit::Attach y;
	REQUIRE (kit::Suggest (d, c, { "Stock/decoupler", "20" }, y, b[0]));
	CHECK (y.parent == "tank");
	// the pod selected: its free node points up, so the stack still grows down
	kit::Attach z;
	REQUIRE (kit::Suggest (d, c, { "Stock/decoupler", "20" }, z, "pod"));
	CHECK (z.parent == "tank");
}

// [impl18] (18) The guide card stayed on "Step 4 of 9: Something to stand on (optional)" through all five
// flights. An optional step is passed once the ship meets a step after it
TEST_CASE ("Kestrel: the guide moves past an optional step the ship went beyond", "[impl18][guided]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel1.def");
	guide::Facts f;
	f.twr = 1.9, f.flights = 5, f.staged = true;
	auto st = guide::Steps (d, &c, f);
	auto ids = Ids (st);
	REQUIRE (std::find (ids.begin (), ids.end (), "stand") != ids.end ());
	CHECK (!StepOf (st, "stand").done);
	CHECK (StepOf (st, "fly").done);
	int cur = guide::Current (st);
	if (cur >= 0) {
		INFO (st[cur].id);
		CHECK (st[cur].id != "stand");
	}
	// on a new ship with nothing after it met yet, the optional step still comes in its turn
	guide::Facts g;
	g.twr = 1.1;
	vdef::VesselDef p = Pilot ();
	auto sp = guide::Steps (p, &c, g);
	CHECK (sp[guide::Current (sp)].id == "push");
}

// [r19] Design 19, 6.4: a xN placement must find N places, and say which are missing when it can't
// (impl13 item 7: x4 solids placed one at a time, "No free node it fits"). The playtest's rocket with
// two of its four side decouplers (and no solids): x4 solids on a decoupler's side node have 2 places
TEST_CASE ("[r19] radial shortfall names what is missing", "[r19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Kit/KitBoosters/hand.def");
	kit::CopyKitValues (d, c);
	for (const char *id : { "solid", "solid2", "solid3", "solid4", "decoupler2", "decoupler4" }) kit::RemovePart (d, c, id);
	REQUIRE (d.FindPart ("decoupler"));
	REQUIRE (d.FindPart ("decoupler3"));
	REQUIRE (!d.FindPart ("decoupler2"));
	kit::NewPart np;
	np.type = "Stock/solid";
	std::string s = kit::RadialShortfall (d, c, np, 4, "decoupler");
	INFO (s);
	CHECK (s.find ("needs 4") != std::string::npos);
	CHECK (s.find ("has 2") != std::string::npos);
	CHECK (kit::RadialShortfall (d, c, np, 2, "decoupler").empty ()); // (x2: both free side nodes)
	CHECK (kit::RadialShortfall (d, c, np, 1, "decoupler").empty ());
	// one of the two taken: x2 has 1, and the taken one is named
	kit::Attach at;
	at.mode = kit::Attach::NODE, at.parent = "decoupler3", at.parentNode = "side";
	REQUIRE (!kit::AddPart (d, c, np, at).empty ());
	std::string s2 = kit::RadialShortfall (d, c, np, 2, "decoupler");
	INFO (s2);
	CHECK (s2.find ("needs 2") != std::string::npos);
	CHECK (s2.find ("has 1") != std::string::npos);
	CHECK (s2.find ("decoupler3") != std::string::npos);
}

// [gizmo19] a part moved off its node by hand (the gizmo, design 19 6.3) keeps that offset when its parent
// changes size (kit::PlaceChildren); one on its node is seated as before
TEST_CASE ("a part moved off its node keeps its offset through its parent's resize", "[gizmo19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel4.def");
	vdef::VesselDef e = d;
	for (vdef::Part &p : d.parts) if (p.id == "engine2") p.pos[0] += 0.5;
	std::string err;
	REQUIRE (kit::StepSize (d, c, "tank2", 1, &err));
	REQUIRE (kit::StepSize (e, c, "tank2", 1, &err));
	const vdef::Part *a = d.FindPart ("engine2"), *b = e.FindPart ("engine2");
	REQUIRE (a);
	REQUIRE (b);
	CHECK_THAT (a->pos[0] - b->pos[0], Catch::Matchers::WithinAbs (0.5, 1e-4));
	CHECK_THAT (a->pos[2] - b->pos[2], Catch::Matchers::WithinAbs (0.0, 1e-4));
}

// [gizmo19] fix round 1: moves of a symmetric set (kit::MovePart, kit::SlideOnSurface; design 19, 6.3, 6.4)
namespace {
	vdef::Vec3 PosOf (const vdef::VesselDef &d, const std::string &id) { return vdef::PlacementOf (d, *d.FindPart (id)).pos; }
	vdef::Vec3 SurfOf (const vdef::VesselDef &d, const std::string &id)
	{
		const vdef::json &s = d.FindPart (id)->attachExtra["surface"]["pos"];
		return vdef::Vec3{ s[0].get<double> (), s[1].get<double> (), s[2].get<double> () };
	}
	const vdef::Mat3 I3{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
}

TEST_CASE ("an x4 radial set nudged: each copy moved by its turned image", "[gizmo19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel4.def");
	vdef::VesselDef d0 = d;
	std::string err;
	// (the bottles: x4 on the tank, turned 90 degrees apart; bottle2 is +90 from bottle, bottle3 +180)
	REQUIRE (kit::MovePart (d, c, "bottle", I3, vdef::Vec3{ 0, 0, 0 }, vdef::Vec3{ 0.1, 0, 0.05 }, &err));
	auto delta = [&](const std::string &id) { vdef::Vec3 a = PosOf (d0, id), b = PosOf (d, id); return vdef::Vec3{ b[0] - a[0], b[1] - a[1], b[2] - a[2] }; };
	vdef::Vec3 d1 = delta ("bottle"), d2 = delta ("bottle2"), d3 = delta ("bottle3"), d4 = delta ("bottle4");
	CHECK_THAT (d1[0], Catch::Matchers::WithinAbs (0.1, 1e-4));
	CHECK_THAT (d1[1], Catch::Matchers::WithinAbs (0.0, 1e-4));
	CHECK_THAT (d2[0], Catch::Matchers::WithinAbs (0.0, 1e-4));
	CHECK_THAT (d2[1], Catch::Matchers::WithinAbs (0.1, 1e-4));
	CHECK_THAT (d3[0], Catch::Matchers::WithinAbs (-0.1, 1e-4));
	CHECK_THAT (d4[1], Catch::Matchers::WithinAbs (-0.1, 1e-4));
	for (const vdef::Vec3 &x : { d1, d2, d3, d4 }) CHECK_THAT (x[2], Catch::Matchers::WithinAbs (0.05, 1e-4));
	// (their places on the tank's skin follow: a resize or a slide keeps the move)
	for (const char *id : { "bottle", "bottle2", "bottle3", "bottle4" }) CHECK_THAT (SurfOf (d, id)[2] - SurfOf (d0, id)[2], Catch::Matchers::WithinAbs (0.05, 1e-4));
	// (nothing else moved)
	CHECK (PosOf (d, "tank") == PosOf (d0, "tank"));
	CHECK (PosOf (d, "solid") == PosOf (d0, "solid"));
}

TEST_CASE ("a mirror pair moved by its twin: the source mirrored", "[gizmo19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel4.def");
	// a fin with its mirror twin on the upper tank's +x side
	const vdef::Part &tank = *d.FindPart ("tank");
	vdef::Vec3 best{ 0, 0, 0 };
	for (const auto &h : vdef::DataOf (d, tank).hulls) for (const vdef::Vec3 &q : h) if (q[0] > best[0]) best = q;
	kit::NewPart np;
	np.type = "Stock/fin";
	kit::Attach at;
	at.mode = kit::Attach::SURFACE, at.parent = "tank", at.pos = best, at.normal = vdef::Vec3{ 1, 0, 0 };
	std::string err;
	std::vector<std::string> ids = kit::AddParts (d, c, np, at, 1, true, &err);
	INFO (err);
	REQUIRE (ids.size () == 2);
	std::string src = ids[0], twin = ids[1];
	REQUIRE (!d.FindPart (twin)->mirrorOf.empty ());
	vdef::VesselDef d0 = d;
	REQUIRE (kit::MovePart (d, c, twin, I3, vdef::Vec3{ 0, 0, 0 }, vdef::Vec3{ 0.2, 0, 0.1 }, &err));
	vdef::Vec3 a = PosOf (d0, twin), b = PosOf (d, twin), s0 = PosOf (d0, src), s1 = PosOf (d, src);
	CHECK_THAT (b[0] - a[0], Catch::Matchers::WithinAbs (0.2, 1e-4));
	CHECK_THAT (b[2] - a[2], Catch::Matchers::WithinAbs (0.1, 1e-4));
	CHECK_THAT (s1[0] - s0[0], Catch::Matchers::WithinAbs (-0.2, 1e-4));
	CHECK_THAT (s1[2] - s0[2], Catch::Matchers::WithinAbs (0.1, 1e-4));
	CHECK_THAT (s1[1] - s0[1], Catch::Matchers::WithinAbs (0.0, 1e-4));
	// a quarter turn of the twin about z: the source turned the other way
	vdef::VesselDef e = d0;
	const vdef::Mat3 Rz{ 0, -1, 0, 1, 0, 0, 0, 0, 1 };
	REQUIRE (kit::MovePart (e, c, twin, Rz, PosOf (d0, twin), vdef::Vec3{ 0, 0, 0 }, &err));
	CHECK_THAT (e.FindPart (src)->rot[2] - d0.FindPart (src)->rot[2], Catch::Matchers::WithinAbs (-90.0, 1e-3));
}

TEST_CASE ("an x4 radial set slid over its host's skin together", "[gizmo19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel4.def");
	vdef::VesselDef d0 = d;
	vdef::Placement Pt = vdef::PlacementOf (d, *d.FindPart ("tank"));
	vdef::Vec3 m0 = Pt.Apply (SurfOf (d, "bottle"));
	std::string err;
	REQUIRE (kit::SlideOnSurface (d, c, "bottle", vdef::Vec3{ m0[0], m0[1], m0[2] + 0.5 }, &err));
	for (const char *id : { "bottle", "bottle2", "bottle3", "bottle4" }) {
		INFO (id);
		vdef::Vec3 a = SurfOf (d0, id), b = SurfOf (d, id);
		CHECK_THAT (b[2] - a[2], Catch::Matchers::WithinAbs (0.5, 1e-4));
		CHECK_THAT (b[0] - a[0], Catch::Matchers::WithinAbs (0.0, 1e-4));
		CHECK_THAT (b[1] - a[1], Catch::Matchers::WithinAbs (0.0, 1e-4));
		CHECK_THAT (PosOf (d, id)[2] - PosOf (d0, id)[2], Catch::Matchers::WithinAbs (0.5, 1e-4));
	}
}

// [gizmo19] fix round 2: the tail's base set - round the axis a lower level still counts (engines on a plate's
// outer mounts only: the ship rests on their nozzle exits); a lone fin's tip below the tank does not
namespace {
	double BaseZ (const vdef::VesselDef &d)
	{
		for (const auto &s : d.gear.sets) if (s.id == "base" && !s.points.empty ()) return s.points[0].pos[2];
		return 1e30;
	}
	double LowestZ (const vdef::VesselDef &d, const std::string &id)
	{
		const vdef::Part *p = d.FindPart (id);
		vdef::Placement pl = vdef::PlacementOf (d, *p);
		double z = 1e30;
		for (const auto &h : vdef::DataOf (d, *p).hulls) for (const vdef::Vec3 &q : h) z = std::min (z, pl.Apply (q)[2]);
		return z;
	}
}

TEST_CASE ("the base under engines on a plate's outer mounts only is at their nozzle exits", "[gizmo19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/KitRocket/S1/hand.def", d, f));
	kit::CopyKitValues (d, c);
	kit::RemovePart (d, c, "engine"); // (the centre engine: the outer four left)
	kit::Rewire (d, c);
	REQUIRE (!d.FindPart ("engine"));
	REQUIRE (d.FindPart ("engine1"));
	double exitZ = LowestZ (d, "engine1");
	REQUIRE (exitZ < LowestZ (d, "plate") - 0.5); // (the nozzles reach well below the plate)
	CHECK_THAT (BaseZ (d), Catch::Matchers::WithinAbs (exitZ, 1e-3));
}

TEST_CASE ("the base under a stack with a lone fin reaching below it is at the stack's bottom", "[gizmo19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d;
	std::string err;
	kit::NewPart pod, tank, fin;
	pod.type = "Stock/pod", tank.type = "Stock/tank", fin.type = "Stock/fin";
	REQUIRE (!kit::AddPart (d, c, pod, kit::Attach (), &err).empty ());
	kit::Attach at;
	at.mode = kit::Attach::NODE, at.parent = "pod", at.parentNode = "aft";
	REQUIRE (!kit::AddPart (d, c, tank, at, &err).empty ());
	// the fin on the tank's skin near its bottom (as Build's "low" point): its tip reaches below the tank
	vdef::Vec3 lo{ 1e30, 1e30, 1e30 }, hi{ -1e30, -1e30, -1e30 };
	for (const auto &h : vdef::DataOf (d, *d.FindPart ("tank")).hulls) for (const vdef::Vec3 &q : h) for (int i = 0; i < 3; i++) lo[i] = std::min (lo[i], q[i]), hi[i] = std::max (hi[i], q[i]);
	kit::Attach fa;
	fa.mode = kit::Attach::SURFACE, fa.parent = "tank", fa.pos = vdef::Vec3{ hi[0], 0, lo[2] + 0.125 * (hi[2] - lo[2]) }, fa.normal = vdef::Vec3{ 1, 0, 0 };
	INFO (err);
	REQUIRE (!kit::AddPart (d, c, fin, fa, &err).empty ());
	double tankZ = LowestZ (d, "tank"), finZ = LowestZ (d, "fin");
	REQUIRE (finZ < tankZ - 0.01);
	CHECK_THAT (BaseZ (d), Catch::Matchers::WithinAbs (tankZ, 1e-3));
}

// [B1] the last fin removed: the airfoil the parts made for it goes too (it was left naming a part that is
// gone - the saved ship then had an error and was made without its definition: no mesh when opened again)
TEST_CASE ("removing a ship's last fin removes the airfoil made for it", "[b1]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d;
	d.className = "B1Test";
	std::string err;
	kit::NewPart pod, tank, fin;
	pod.type = "Stock/pod", tank.type = "Stock/tank", fin.type = "Stock/fin";
	REQUIRE (!kit::AddPart (d, c, pod, kit::Attach (), &err).empty ());
	kit::Attach at;
	at.mode = kit::Attach::NODE, at.parent = "pod", at.parentNode = "aft";
	REQUIRE (!kit::AddPart (d, c, tank, at, &err).empty ());
	vdef::Vec3 hi{ -1e30, -1e30, -1e30 };
	for (const auto &h : vdef::DataOf (d, *d.FindPart ("tank")).hulls) for (const vdef::Vec3 &q : h) for (int i = 0; i < 3; i++) hi[i] = std::max (hi[i], q[i]);
	kit::Attach fa;
	fa.mode = kit::Attach::SURFACE, fa.parent = "tank", fa.pos = vdef::Vec3{ hi[0], 0, 0.5 * hi[2] }, fa.normal = vdef::Vec3{ 1, 0, 0 };
	REQUIRE (!kit::AddPart (d, c, fin, fa, &err).empty ());
	bool made = false;
	for (const auto &a : d.aero.airfoils) if (a.part == "fin") made = true;
	REQUIRE (made); // (the fin's airfoil, made from the parts)
	kit::RemovePart (d, c, "fin");
	for (const auto &a : d.aero.airfoils) CHECK (d.FindPart (a.part) != nullptr);
	for (const auto &s : d.aero.surfaces) CHECK ((s.part.empty () || d.FindPart (s.part) != nullptr));
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
}

// [r19] symmetry (design 19, 6.4; task 1.5): an edit to one copy reaches every copy; "Make independent" breaks
// the link; wing and tail shapes default to Mirror off the centre plane
namespace {
	vdef::VesselDef Boosters ()
	{
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/KitBoosters/hand.def", d, f));
		kit::CopyKitValues (d, Cat ());
		return d;
	}
	std::string SizeOf (const vdef::VesselDef &d, const std::string &id) { std::string s; kit::KitType (d, id, &s); return s; }
}

TEST_CASE ("[r19] an edit to one copy reaches all", "[r19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = Boosters ();
	// (the four boosters: one on each of the four side decouplers, a symmetric set - copies by where they hang)
	CHECK (kit::SymGroup (d, "solid").size () == 4);
	std::string err;
	REQUIRE (kit::ForSymmetry (d, "solid", [&](const std::string &id, std::string &e) { return kit::SetSize (d, c, id, "13x05", &e); }, &err));
	for (const char *id : { "solid", "solid2", "solid3", "solid4" }) { INFO (id); CHECK (SizeOf (d, id) == "13x05"); }
	CHECK (SizeOf (d, "tank") == "20x08"); // (nothing else)
}

TEST_CASE ("[r19] make independent", "[r19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = Boosters ();
	REQUIRE (kit::MakeIndependent (d, "solid2"));
	CHECK (kit::SymGroup (d, "solid2").size () == 1);
	CHECK (kit::SymGroup (d, "solid").size () == 3); // (the others still copies of each other)
	std::string err;
	REQUIRE (kit::ForSymmetry (d, "solid2", [&](const std::string &id, std::string &e) { return kit::SetSize (d, c, id, "13x05", &e); }, &err));
	CHECK (SizeOf (d, "solid2") == "13x05");
	CHECK (SizeOf (d, "solid3") == "13x10");
	// the saved definition: no sym on solid2
	nlohmann::json j = vdef::ToJson (d);
	for (const auto &p : j["parts"])
		if (p["id"] == "solid2") CHECK_FALSE ((p.contains ("kit") && p["kit"].contains ("sym")));
	// an edit to the others still reaches all three
	REQUIRE (kit::ForSymmetry (d, "solid3", [&](const std::string &id, std::string &e) { return kit::SetSize (d, c, id, "13x05", &e); }, &err));
	CHECK (SizeOf (d, "solid") == "13x05");
	CHECK (SizeOf (d, "solid4") == "13x05");
}

TEST_CASE ("[r19] a mirror twin made independent is a plain copy where it was", "[r19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = ReadDef ("Tests/Creator/Accept3/kestrel4.def");
	const vdef::Part &tank = *d.FindPart ("tank");
	vdef::Vec3 best{ 0, 0, 0 };
	for (const auto &h : vdef::DataOf (d, tank).hulls) for (const vdef::Vec3 &q : h) if (q[0] > best[0]) best = q;
	kit::NewPart np;
	np.type = "Stock/fin";
	kit::Attach at;
	at.mode = kit::Attach::SURFACE, at.parent = "tank", at.pos = best, at.normal = vdef::Vec3{ 1, 0, 0 };
	std::string err;
	std::vector<std::string> ids = kit::AddParts (d, c, np, at, 1, true, &err);
	REQUIRE (ids.size () == 2);
	vdef::Vec3 where = vdef::PlacementOf (d, *d.FindPart (ids[1])).pos;
	REQUIRE (kit::MakeIndependent (d, ids[1]));
	const vdef::Part *t = d.FindPart (ids[1]);
	REQUIRE (t);
	CHECK (t->mirrorOf.empty ());
	CHECK (kit::SymGroup (d, ids[1]).size () == 1);
	CHECK (kit::SymGroup (d, ids[0]).size () == 1);
	vdef::Vec3 now = vdef::PlacementOf (d, *t).pos;
	for (int i = 0; i < 3; i++) CHECK_THAT (now[i], Catch::Matchers::WithinAbs (where[i], 1e-4));
	CHECK (kit::KitType (d, ids[1]) == "Stock/fin");
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
}

TEST_CASE ("[r19] wing and tail shapes default to Mirror off the centre plane", "[r19]")
{
	const kit::Catalogue &c = Cat ();
	kit::Catalogue sc = c;
	kit::AddShapeTypes (sc);
	const kit::Type *panel = sc.Find (std::string (kit::SHAPES_KIT) + "/panel");
	const kit::Type *fin = sc.Find ("Stock/fin");
	REQUIRE (panel);
	REQUIRE (fin);
	CHECK (kit::MirrorType (*panel));
	CHECK (kit::MirrorsByDefault (*panel, 1.2));
	CHECK (kit::MirrorsByDefault (*panel, -0.06));
	CHECK_FALSE (kit::MirrorsByDefault (*panel, 0.04)); // (on the centre plane: a fin on top)
	CHECK_FALSE (kit::MirrorsByDefault (*fin, 1.2));    // (kit types keep today's default)
}

// [r19] fix round 1: a wing twin made independent is its source's true mirror image (its own left-hand shape);
// an untagged set is inferred only from identical copies
TEST_CASE ("[r19] a wing twin made independent is the mirror image of its source", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	vdef::VesselDef d;
	d.className = "WingTest";
	std::string err;
	kit::NewPart pod, tank, wing;
	pod.type = "Stock/pod", tank.type = "Stock/tank", wing.type = std::string (kit::SHAPES_KIT) + "/panel", wing.size = "wing";
	REQUIRE (!kit::AddPart (d, c, pod, kit::Attach (), &err).empty ());
	kit::Attach at;
	at.mode = kit::Attach::NODE, at.parent = "pod", at.parentNode = "aft";
	REQUIRE (!kit::AddPart (d, c, tank, at, &err).empty ());
	vdef::Vec3 hi{ -1e30, -1e30, -1e30 };
	for (const auto &h : vdef::DataOf (d, *d.FindPart ("tank")).hulls) for (const vdef::Vec3 &q : h) for (int i = 0; i < 3; i++) hi[i] = std::max (hi[i], q[i]);
	kit::Attach wa;
	wa.mode = kit::Attach::SURFACE, wa.parent = "tank", wa.pos = vdef::Vec3{ hi[0], 0, 0.5 * hi[2] }, wa.normal = vdef::Vec3{ 1, 0, 0 };
	std::vector<std::string> ids = kit::AddParts (d, c, wing, wa, 1, true, &err);
	INFO (err);
	REQUIRE (ids.size () == 2);
	const std::string src = ids[0], twin = ids[1];
	// (swept, with dihedral and a control surface: not its own mirror image)
	auto world = [&](const vdef::VesselDef &x, const std::string &id) {
		std::vector<vdef::Vec3> out;
		const vdef::Part *p = x.FindPart (id);
		vdef::Placement pl = vdef::PlacementOf (x, *p);
		for (const auto &h : vdef::DataOf (x, *p).hulls) for (const vdef::Vec3 &q : h) out.push_back (pl.Apply (q));
		return out;
	};
	std::vector<vdef::Vec3> mirrored = world (d, src);
	for (auto &q : mirrored) q[0] = -q[0];
	REQUIRE (!mirrored.empty ());
	REQUIRE (kit::MakeIndependent (d, twin));
	kit::Rewire (d, c);
	const vdef::Part *t = d.FindPart (twin);
	REQUIRE (t);
	CHECK (t->mirrorOf.empty ());
	std::vector<vdef::Vec3> got = world (d, twin);
	REQUIRE (got.size () == mirrored.size ());
	double worst = 0;
	for (const auto &g : got) {
		double best = 1e30;
		for (const auto &m : mirrored) best = std::min (best, std::hypot (g[0] - m[0], g[1] - m[1], g[2] - m[2]));
		worst = std::max (worst, best);
	}
	CHECK (worst < 1e-3); // (every point of the twin on the source's mirror image, within 1 mm)
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
}

TEST_CASE ("[r19] boosters of different sizes are not one set", "[r19]")
{
	const kit::Catalogue &c = Cat ();
	vdef::VesselDef d = Boosters ();
	std::string err;
	REQUIRE (kit::SetSize (d, c, "solid2", "13x05", &err)); // (one booster made smaller by hand: not a copy)
	CHECK (kit::SymGroup (d, "solid2").size () == 1);
	CHECK (kit::SymGroup (d, "solid").size () == 3);
	CHECK_FALSE (kit::InferredSym (d, "solid2"));
	CHECK (kit::InferredSym (d, "solid"));
	CHECK_FALSE (kit::InferredSym (d, "decoupler")); // (a tagged set: not inferred)
}

// =======================================================================
// [r19] design 19 (task 3.1): tech levels (Real, Future; Legacy = today's rules)

namespace {
	/// the catalogue as the hangar has it (the stock kit and the shapes)
	const kit::Catalogue &Installed19 ()
	{
		static kit::Catalogue c;
		static bool loaded = false;
		if (!loaded) {
			std::vector<std::string> problems;
			REQUIRE (c.Load (SOURCE_DIR, &problems));
			kit::AddShapeTypes (c);
			loaded = true;
		}
		return c;
	}
	/// an old ship opened and saved: loaded; a kit ship's values copied, rewired and its edits tracked, as
	/// Save does; written
	std::string OpenedAndSaved (const std::string &file, bool kitShip, vdef::VesselDef &d)
	{
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/" + file, d, f));
		if (kitShip) {
			const kit::Catalogue &c = Installed19 ();
			kit::CopyKitValues (d, c);
			kit::Rewire (d, c);
			kit::TrackEdits (d, c);
		}
		return vdef::Write (d);
	}
	/// the old ships and their goldens (Tests/Kit/Golden19/<name>.def: written at cf1e59a1, before tech
	/// levels, by CREATOR_R19_GOLDEN=write Creator.Kit "[r19]")
	struct OldShip { const char *name, *file; bool kit; };
	const OldShip OLD_SHIPS[] = {
		{ "KitRocket", "Tests/Kit/KitRocket/vessel.def", true },
		{ "KitLander", "Tests/Kit/KitLander/vessel.def", true },
		{ "KitPlane", "Tests/Kit/KitPlane/vessel.def", true },
		{ "KitBoosters", "Tests/Kit/KitBoosters/vessel.def", true },
		{ "KitKestrel", "Tests/Kit/KitKestrel/vessel.def", true },
		{ "DGDef", "Vessels/DGDef/vessel.def", false },   // (not a kit ship: read and written only)
	};
}

TEST_CASE ("[r19] an old ship opened and saved is unchanged", "[r19]")
{
	const char *mode = getenv ("CREATOR_R19_GOLDEN");
	const bool write = mode && std::string (mode) == "write";
	const std::string dir = std::string (SOURCE_DIR) + "/Tests/Kit/Golden19/";
	for (const OldShip &s : OLD_SHIPS) {
		INFO (s.name);
		vdef::VesselDef d;
		std::string text = OpenedAndSaved (s.file, s.kit, d);
		if (write) {
			std::filesystem::create_directories (dir);
			std::ofstream (dir + s.name + ".def", std::ios::binary) << text;
			continue;
		}
		std::ifstream in (dir + s.name + ".def", std::ios::binary);
		REQUIRE (in.good ());
		std::stringstream ss;
		ss << in.rdbuf ();
		CHECK (text == ss.str ());
		CHECK (text.find ("\"creator\"") == std::string::npos);
	}
}

TEST_CASE ("[r19] a ship with no tech key is Legacy", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	// every old ship: no creator.tech, Legacy
	for (const OldShip &s : OLD_SHIPS) {
		INFO (s.name);
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/" + s.file, d, f));
		CHECK_FALSE (d.extra.contains ("creator"));
		CHECK (tech::Of (d) == tech::LEGACY);
	}
	// set, read back, written and read again; Legacy erases the key (and an empty creator bag)
	vdef::VesselDef d = Pilot ();
	tech::Set (d, tech::FUTURE);
	CHECK (tech::Of (d) == tech::FUTURE);
	CHECK (d.extra["creator"]["tech"] == "future");
	vdef::VesselDef back;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::Parse (vdef::Write (d), back, f));
	CHECK (tech::Of (back) == tech::FUTURE);
	tech::Set (d, tech::REAL);
	CHECK (tech::Of (d) == tech::REAL);
	d.extra["creator"]["other"] = 1;          // (another editor key in the bag stays)
	tech::Set (d, tech::LEGACY);
	CHECK (tech::Of (d) == tech::LEGACY);
	CHECK_FALSE (d.extra["creator"].contains ("tech"));
	CHECK (d.extra["creator"]["other"] == 1);
	d.extra["creator"].erase ("other");
	tech::Set (d, tech::FUTURE);
	tech::Set (d, tech::LEGACY);
	CHECK_FALSE (d.extra.contains ("creator"));
	CHECK (vdef::Write (d) == vdef::Write (Pilot ()));
	d.extra["creator"] = json{ { "tech", "steampunk" } };   // (a word it does not know: Legacy)
	CHECK (tech::Of (d) == tech::LEGACY);
	// the profiles: none for Legacy (today's code paths); Real and Future from Parts/Stock/tech.json
	CHECK (tech::Profile (tech::LEGACY) == nullptr);
	const json *r = tech::Profile (tech::REAL), *fu = tech::Profile (tech::FUTURE);
	REQUIRE (r);
	REQUIRE (fu);
	for (const json *p : { r, fu })
		for (const char *k : { "areal", "families", "first", "maxTemp", "gear" }) { INFO (k); CHECK (p->contains (k)); }
	CHECK ((*r)["first"] == json ({ "hydrogen", "kerosene", "solid" }));
	CHECK ((*fu)["first"] == json ({ "fusion" }));
	// the calibration ships' engines (the plan's Global Constraints): Atlantis's SSME (Real), the DG's main (Future)
	CHECK ((*r)["families"]["hydrogen"]["thrust"].get<double> () == 2170732);
	CHECK ((*r)["families"]["hydrogen"]["ispVac"].get<double> () == 453);
	CHECK ((*r)["families"]["hydrogen"]["ispSl"].get<double> () == 363);
	CHECK ((*fu)["families"]["fusion"]["thrust"].get<double> () == 160000);
	CHECK_THAT ((*fu)["families"]["fusion"]["ispVac"].get<double> () * 9.80665, WithinAbs (40000, 10));
	// the electric (Hall) family: Real a 1 N flight thruster at 1800 s; Future a 200 N one at 3000 s
	CHECK ((*r)["families"]["electric"]["thrust"].get<double> () == 1);
	CHECK ((*r)["families"]["electric"]["ispVac"].get<double> () == 1800);
	CHECK ((*fu)["families"]["electric"]["thrust"].get<double> () == 200);
	CHECK ((*fu)["families"]["electric"]["ispVac"].get<double> () == 3000);
	CHECK ((*fu)["families"]["electric"]["twr"].get<double> () == 0.2);
	// areal masses: Legacy the generator's builds (today's); Real and Future the profile's
	for (const shapegen::Build &b : shapegen::BUILDS) {
		CHECK (tech::Areal (tech::LEGACY, b.name) == b.areal);
		CHECK (tech::Areal (tech::REAL, b.name) == (*r)["areal"][b.name].get<double> ());
		CHECK (tech::Areal (tech::FUTURE, b.name) == (*fu)["areal"][b.name].get<double> ());
	}
	// an engine family: the kit's on a Legacy ship, the profile's numbers over it on Real and Future
	const kit::Catalogue &c = Installed19 ();
	const kit::Type *eng = nullptr;
	for (const kit::Type &t : c.Types ()) if (t.family == "hydrogen") { eng = &t; break; }
	REQUIRE (eng);
	json e0 = eng->sizes.empty () ? json::object () : c.Entry (*eng, eng->sizes.front ().id, "");
	CHECK (tech::Family (tech::LEGACY, c, *eng, e0) == c.Family (*eng, e0));
	json fr = tech::Family (tech::REAL, c, *eng, e0);
	CHECK (fr["ispVac"].get<double> () == 453);
	CHECK (fr["propellant"] == "hydrogen");   // (the kit's other values kept)
	CHECK (tech::Density (tech::REAL, c, "Stock", "hydrogen") == c.Density ("Stock", "hydrogen"));
	CHECK (tech::MaxTemp (tech::LEGACY, "tiles") == 0);
	CHECK (tech::MaxTemp (tech::REAL, "tiles") > 1000);
}

namespace {
	/// a ship of one engine (and its main thruster's isp and ispRef after Rewire) at a tech level
	const vdef::Thruster *EngineShip (vdef::VesselDef &d, const char *type, tech::Level level)
	{
		const kit::Catalogue &c = Installed19 ();
		d = vdef::VesselDef ();
		d.className = "TechTest";
		kit::Attach a;
		std::string err;
		INFO (type << ": " << err);
		REQUIRE (kit::AddPart (d, c, { type, "", "", "engine" }, a, &err) == "engine");
		tech::Set (d, level);
		kit::Rewire (d, c);
		for (const vdef::Thruster &t : d.thrusters)
			if (t.extra.value ("from", json ()) == "engine" && t.dir[2] > 0.9) return &t;
		return nullptr;
	}
}

TEST_CASE ("[r19] the kit's electric family burns krypton through an ion plume", "[r19]")
{
	const json &kj = Installed19 ().FindKit ("Stock")->data;
	const json &e = kj["families"]["electric"];
	CHECK (e["plume"] == "ion");
	CHECK (e["propellant"] == "krypton");
	CHECK (e["ispVac"].get<double> () == 1800);
	CHECK (e["throttle"] == json ({ 0.02, 1.0 }));
	// supercritical krypton at 150 bar, 300 K (NIST WebBook: 674.70 kg/m3)
	CHECK_THAT (kj["propellants"]["krypton"].get<double> (), Catch::Matchers::WithinAbs (675, 1));
}

TEST_CASE ("[r19] a Real or Future ship's engines take the profile's Isp", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const double g0 = 9.80665;
	const json &kf = Installed19 ().FindKit ("Stock")->data["families"];
	vdef::VesselDef d;
	// Future: the fusion engine at the DG's 40 km/s (4079 s); Legacy: the kit's
	const vdef::Thruster *t = EngineShip (d, "Stock/engine_fusion", tech::FUTURE);
	REQUIRE (t);
	CHECK (tech::Of (d) == tech::FUTURE);
	CHECK_THAT (t->isp, Catch::Matchers::WithinRel (4079 * g0, 0.001));
	t = EngineShip (d, "Stock/engine_fusion", tech::LEGACY);
	REQUIRE (t);
	CHECK_THAT (t->isp, Catch::Matchers::WithinRel (kf["fusion"]["ispVac"].get<double> () * g0, 0.001));
	// Real: the hydrogen vacuum engine at the SSME's 453 s vacuum and 363 s at sea level
	t = EngineShip (d, "Stock/engine_h2_vac", tech::REAL);
	REQUIRE (t);
	CHECK_THAT (t->isp, Catch::Matchers::WithinRel (453 * g0, 0.001));
	REQUIRE (t->ispRef);
	CHECK_THAT (*t->ispRef, Catch::Matchers::WithinRel (363 * g0, 0.001));
	t = EngineShip (d, "Stock/engine_h2_vac", tech::LEGACY);
	REQUIRE (t);
	CHECK_THAT (t->isp, Catch::Matchers::WithinRel (kf["hydrogen"]["ispVac"].get<double> () * g0, 0.001));
	REQUIRE (t->ispRef);
	CHECK_THAT (*t->ispRef, Catch::Matchers::WithinRel (kf["hydrogen"]["ispSl"].get<double> () * g0, 0.001));
}

TEST_CASE ("[r19] a missing tech.json is reported and read again", "[r19]")
{
	namespace fs = std::filesystem;
	fs::path empty = fs::temp_directory_path () / "r19_no_tech";
	fs::create_directories (empty);
	std::string err;
	CHECK_FALSE (tech::Load (empty.string (), &err));
	CHECK (err.find ("tech.json") != std::string::npos);
	CHECK (tech::LastError () == err);
	CHECK (tech::Profile (tech::REAL) == nullptr);      // (tried again from there: still none)
	CHECK (tech::Profile (tech::FUTURE) == nullptr);
	// the right root later: read
	err.clear ();
	CHECK (tech::Load (SOURCE_DIR, &err));
	CHECK (err.empty ());
	CHECK (tech::LastError ().empty ());
	CHECK (tech::Profile (tech::REAL) != nullptr);
	CHECK (tech::Profile (tech::FUTURE) != nullptr);
	// a failure is not kept as done: the file put there, the next Profile finds it
	CHECK_FALSE (tech::Load (empty.string ()));
	fs::create_directories (empty / "Parts" / "Stock");
	fs::copy_file (fs::path (SOURCE_DIR) / "Parts/Stock/tech.json", empty / "Parts/Stock/tech.json", fs::copy_options::overwrite_existing);
	CHECK (tech::Profile (tech::REAL) != nullptr);
	CHECK (tech::LastError ().empty ());
	fs::remove_all (empty);
	REQUIRE (tech::Load (SOURCE_DIR));
}

// =======================================================================
// [r19] design 19 (task 3.2): calculated numbers with pins on Real and Future ships

namespace {
	/// a tank (20x04, painted) with an engine under it, at a tech level (made, then the level set and rewired)
	vdef::VesselDef TankShip (const char *engine, tech::Level level)
	{
		const kit::Catalogue &c = Installed19 ();
		vdef::VesselDef d;
		d.className = "CalcTest";
		kit::Attach a;
		std::string err;
		REQUIRE (kit::AddPart (d, c, { "Stock/tank", "20x04", "painted", "tank" }, a, &err) == "tank");
		a.mode = kit::Attach::NODE;
		a.parent = "tank", a.parentNode = "aft";
		INFO (err);
		REQUIRE (kit::AddPart (d, c, { engine, "", "", "engine" }, a, &err) == "engine");
		tech::Set (d, level);
		kit::Rewire (d, c);
		return d;
	}
	const vdef::Tank *TankFrom (const vdef::VesselDef &d, const std::string &part)
	{
		for (const vdef::Tank &t : d.tanks) {
			const json &f = t.extra.value ("from", json ());
			if (f == part || (f.is_array () && std::find (f.begin (), f.end (), json (part)) != f.end ())) return &t;
		}
		return nullptr;
	}
	vdef::Tank &MTank (vdef::VesselDef &d, const std::string &id) { for (vdef::Tank &t : d.tanks) if (t.id == id) return t; FAIL ("no tank " << id); return d.tanks.front (); }
	vdef::Thruster &MThr (vdef::VesselDef &d, const std::string &id) { for (vdef::Thruster &t : d.thrusters) if (t.id == id) return t; FAIL ("no thruster " << id); return d.thrusters.front (); }
	vdef::Part &MPart (vdef::VesselDef &d, const std::string &id) { for (vdef::Part &p : d.parts) if (p.id == id) return p; FAIL ("no part " << id); return d.parts.front (); }
	vdef::Thruster *MainOf (vdef::VesselDef &d, const std::string &part)
	{
		for (vdef::Thruster &t : d.thrusters) if (t.extra.value ("from", json ()) == part && t.dir[2] > 0.9) return &t;
		return nullptr;
	}
}

TEST_CASE ("Hall thruster: 1 N Real and 200 N Future through an ion plume on krypton from a bottle", "[r19][hall]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const double g0 = 9.80665;
	const json &pr = (*tech::Profile (tech::REAL))["families"]["electric"], &pf = (*tech::Profile (tech::FUTURE))["families"]["electric"];
	vdef::VesselDef d;
	const vdef::Thruster *t = EngineShip (d, "Stock/engine_hall", tech::REAL);
	REQUIRE (t);
	CHECK_THAT (t->thrust, Catch::Matchers::WithinRel (1.0, 0.01));
	CHECK_THAT (t->isp, Catch::Matchers::WithinRel (1800 * g0, 0.001));
	CHECK (t->extra["plume"]["type"] == "ion");
	CHECK_THAT (d.FindPart ("engine")->mass, Catch::Matchers::WithinAbs (t->thrust / (pr["twr"].get<double> () * g0), 1));
	t = EngineShip (d, "Stock/engine_hall", tech::FUTURE);
	REQUIRE (t);
	CHECK_THAT (t->thrust, Catch::Matchers::WithinRel (200.0, 0.01));
	CHECK_THAT (t->isp, Catch::Matchers::WithinRel (3000 * g0, 0.001));
	CHECK (t->extra["plume"]["type"] == "ion");
	CHECK_THAT (d.FindPart ("engine")->mass, Catch::Matchers::WithinAbs (t->thrust / (pf["twr"].get<double> () * g0), 1));
	// a krypton bottle on the thruster feeds it
	const kit::Catalogue &c = Installed19 ();
	EngineShip (d, "Stock/engine_hall", tech::REAL);
	kit::Attach a;
	std::string err;
	a.mode = kit::Attach::SURFACE;      // (on the drum, at its side)
	a.parent = "engine";
	a.pos = { 0.415, 0.0, -0.45 };
	a.normal = { 1.0, 0.0, 0.0 };
	INFO (err);
	REQUIRE (kit::AddPart (d, c, { "Stock/bottle", "", "", "bottle" }, a, &err) == "bottle");
	MPart (d, "bottle").extra["kit"]["propellant"] = "krypton";
	kit::Rewire (d, c);                 // (not FeedEngines: it would set the bottle's propellant itself)
	const vdef::Thruster *m = MainOf (d, "engine");
	REQUIRE (m);
	const vdef::Tank *tk = d.FindTank (m->tank);
	REQUIRE (tk);
	CHECK (tk->extra.value ("from", json::array ()) == json::array ({ "bottle" }));
	CHECK_THAT (tk->capacity, Catch::Matchers::WithinAbs (0.104 * 0.96 * 675, 1));     // (the bottle's volume, fill, krypton)
	CHECK (kit::UnfedEngines (d, c).empty ());
}

TEST_CASE ("Feed engines leaves the attitude bottles alone", "[r19][hall]")
{
	// [thruster] the final review: bottles can hold krypton now; a Hall thruster with only an attitude bottle
	// beside it is unfed, and Feed engines must not turn the attitude jets' bottle into the thruster's krypton
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d;
	REQUIRE (EngineShip (d, "Stock/engine_hall", tech::REAL));
	kit::Attach a;
	std::string err;
	a.mode = kit::Attach::SURFACE;
	a.parent = "engine";
	a.pos = { 0.415, 0.0, -0.45 };
	a.normal = { 1.0, 0.0, 0.0 };
	INFO (err);
	REQUIRE (kit::AddPart (d, c, { "Stock/bottle", "", "", "bottle" }, a, &err) == "bottle");
	MPart (d, "bottle").extra["kit"]["propellant"] = "attitude";
	kit::Rewire (d, c);
	REQUIRE (kit::UnfedEngines (d, c).size () == 1);
	CHECK (kit::FeedEngines (d, c) == 0);
	CHECK (MPart (d, "bottle").extra["kit"]["propellant"] == "attitude");
}

TEST_CASE ("The thrust field shows a thruster of a few newtons in N", "[r19][hall]")
{
	// [thruster] the final review: the inspector's thrust field was kN at two decimals: 1 N read "0.00 kN"
	// and one drag step moved it to 0 or 10 N
	char b[64];
	kit::ThrustField f = kit::ThrustFieldFor (1.0);
	snprintf (b, sizeof (b), f.fmt, 1.0 / f.per);
	CHECK (std::string (b) == "1.000 N");
	CHECK (f.step * f.per <= 0.01);                                          // (a step is under 1 % of it)
	f = kit::ThrustFieldFor (200.0);
	snprintf (b, sizeof (b), f.fmt, 200.0 / f.per);
	CHECK (std::string (b) == "200.000 N");
	f = kit::ThrustFieldFor (2.17e6);                                        // (big engines as before: kN)
	CHECK (f.per == 1000);
	snprintf (b, sizeof (b), f.fmt, 2.17e6 / f.per);
	CHECK (std::string (b) == "2170.00 kN");
}

TEST_CASE ("[r19] engine mass from thrust", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	const double g0 = 9.80665;
	const json &pf = (*tech::Profile (tech::FUTURE))["families"], &pr = (*tech::Profile (tech::REAL))["families"];
	// a fusion engine on Future: the profile's 160 kN (its only size is the reference), mass from it
	vdef::VesselDef d;
	vdef::Thruster *t = const_cast<vdef::Thruster *> (EngineShip (d, "Stock/engine_fusion", tech::FUTURE));
	REQUIRE (t);
	CHECK_THAT (t->thrust, WithinAbs (160000, 1));
	const double twr = pf["fusion"]["twr"].get<double> ();
	CHECK_THAT (d.FindPart ("engine")->mass, WithinAbs (160000 / (twr * g0), 1));
	CHECK (calc::Apply (d, c) == 0);                     // (done already: Rewire applies)
	CHECK (kit::TrackEdits (d, c) == 0);                 // (a calculated number is not an edit)
	// the same engine on Legacy: the kit's thrust and mass
	EngineShip (d, "Stock/engine_fusion", tech::LEGACY);
	const kit::Type *ft = c.Find ("Stock/engine_fusion");
	REQUIRE (ft);
	json fe = c.Entry (*ft, ft->sizes.front ().id);
	CHECK (MainOf (d, "engine")->thrust == fe["thrust"].get<double> ());
	CHECK (d.FindPart ("engine")->mass == fe["mass"].get<double> ());
	// sizes keep the kit's ratios: on Real the hydrogen family's reference is the vacuum engine (180 kN, nearest
	// the profile's 2.17 MN), so it gets the profile's thrust and the 60 kN landing engine a third of it
	const double Tp = pr["hydrogen"]["thrust"].get<double> ();
	t = const_cast<vdef::Thruster *> (EngineShip (d, "Stock/engine_h2_vac", tech::REAL));
	REQUIRE (t);
	CHECK_THAT (t->thrust, WithinAbs (Tp, 1));
	CHECK_THAT (d.FindPart ("engine")->mass, WithinAbs (Tp / (pr["hydrogen"]["twr"].get<double> () * g0), 1));
	t = const_cast<vdef::Thruster *> (EngineShip (d, "Stock/engine_h2_land", tech::REAL));
	REQUIRE (t);
	CHECK_THAT (t->thrust, WithinAbs (Tp * 60000.0 / 180000.0, 1));
	// the values say what is calculated
	CHECK (calc::IsCalculated (d, c, "parts/engine", "mass"));
	CHECK_FALSE (calc::IsCalculated (d, c, "parts/engine", "cg"));
}

TEST_CASE ("[r19] a pinned field survives Apply", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	const double g0 = 9.80665;
	vdef::VesselDef d = TankShip ("Stock/engine_h2_vac", tech::REAL);
	CHECK (kit::TrackEdits (d, c) == 0);
	const vdef::Tank *tk = TankFrom (d, "tank");
	REQUIRE (tk);
	const std::string tid = tk->id;
	const double calculated = tk->capacity;
	CHECK (calculated > 0);
	// a tank's capacity pinned: Apply keeps it; back to calculated: worked out again
	MTank (d, tid).capacity = 1234;
	CHECK (kit::TrackEdits (d, c) > 0);
	CHECK (kit::Edited (d, "tanks/" + tid) == std::vector<std::string>{ "capacity" });
	CHECK (calc::Apply (d, c) == 0);
	kit::Rewire (d, c);
	CHECK (d.FindTank (tid)->capacity == 1234);
	REQUIRE (kit::BackToKit (d, c, "tanks/" + tid, "capacity"));
	CHECK (d.FindTank (tid)->capacity == calculated);
	CHECK (kit::Edited (d, "tanks/" + tid).empty ());
	// an engine's thrust pinned: kept, and its mass follows it
	vdef::Thruster *th = MainOf (d, "engine");
	REQUIRE (th);
	const std::string hid = th->id;
	th->thrust = 99999;
	CHECK (kit::TrackEdits (d, c) > 0);
	calc::Apply (d, c);
	kit::Rewire (d, c);
	CHECK (d.FindThruster (hid)->thrust == 99999);
	const double twr = (*tech::Profile (tech::REAL))["families"]["hydrogen"]["twr"].get<double> ();
	CHECK_THAT (d.FindPart ("engine")->mass, WithinAbs (99999 / (twr * g0), 0.1));
	CHECK (kit::TrackEdits (d, c) == 0);
	// a part's mass pinned: kept; back to calculated
	REQUIRE (kit::BackToKit (d, c, "thrusters/" + hid, "thrust"));
	const double m0 = d.FindPart ("engine")->mass;
	MPart (d, "engine").mass = 500;
	CHECK (kit::TrackEdits (d, c) > 0);
	CHECK (kit::Edited (d, "parts/engine") == std::vector<std::string>{ "mass" });
	kit::Rewire (d, c);
	CHECK (d.FindPart ("engine")->mass == 500);
	REQUIRE (kit::BackToKit (d, c, "parts/engine", "mass"));
	CHECK (d.FindPart ("engine")->mass == m0);
}

TEST_CASE ("[r19] Legacy ships are not touched by Apply", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	for (const OldShip &s : OLD_SHIPS) {
		INFO (s.name);
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/" + s.file, d, f));
		const std::string before = vdef::Write (d);
		CHECK (calc::Apply (d, c) == 0);
		CHECK (vdef::Write (d) == before);
		CHECK (calc::Values (d, c).empty ());
	}
}

TEST_CASE ("[r19] switching the tech level recalculates; pinned numbers stay; one undo step", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	creator::Document doc;
	std::string err;
	REQUIRE (doc.Load (std::string (SOURCE_DIR) + "/Tests/Kit/KitLander/vessel.def", err));
	vdef::VesselDef &d = doc.def;
	kit::CopyKitValues (d, c);    // (as the hangar has it open)
	kit::TrackEdits (d, c);
	doc.Commit ();
	const std::string legacy = doc.Text ();
	CHECK (calc::SetLevelQuestion (tech::FUTURE) == "Recalculate every calculated number for Future tech? Pinned numbers stay.");
	// to Real: every calculated number worked out
	REQUIRE (calc::SetLevel (d, c, tech::REAL));
	CHECK_FALSE (calc::SetLevel (d, c, tech::REAL));
	CHECK (tech::Of (d) == tech::REAL);
	CHECK (doc.Commit ());
	CHECK (kit::TrackEdits (d, c) == 0);
	const json &gear = (*tech::Profile (tech::REAL))["gear"];
	double full = vdef::ComputeMassProps (d).mass;
	for (const vdef::Tank &t : d.tanks) full += t.capacity * t.initial;
	const vdef::TouchdownSet *legs = nullptr;
	for (const vdef::TouchdownSet &s : d.gear.sets) if (s.id == "gear") legs = &s;
	REQUIRE (legs);
	REQUIRE (legs->points.size () == 4);
	CHECK_THAT (legs->points[0].stiffness, WithinAbs (full * gear["springPerKg"].get<double> () / 4, 1));
	CHECK_THAT (legs->points[0].damping, WithinAbs (full * gear["dampPerKg"].get<double> () / 4, 1));
	for (const calc::Value &v : calc::Values (d, c)) CHECK_FALSE (v.pinned);
	// one undo step back to the Legacy ship
	doc.Undo ();
	CHECK (doc.Text () == legacy);
	CHECK (tech::Of (doc.def) == tech::LEGACY);
	doc.Redo ();
	CHECK (tech::Of (doc.def) == tech::REAL);
	// a pinned number stays through a switch; back to Legacy the rest are the kit's again
	vdef::VesselDef &e = doc.def;
	vdef::Thruster *th = MainOf (e, "engine");
	REQUIRE (th);
	th->thrust = 77777;
	kit::TrackEdits (e, c);
	REQUIRE (calc::SetLevel (e, c, tech::FUTURE));
	CHECK (MainOf (e, "engine")->thrust == 77777);
	REQUIRE (calc::SetLevel (e, c, tech::LEGACY));
	CHECK (MainOf (e, "engine")->thrust == 77777);
	REQUIRE (kit::BackToKit (e, c, "thrusters/" + MainOf (e, "engine")->id, "thrust"));
	CHECK (vdef::Write (e) + "" == legacy);
}

TEST_CASE ("[r19] a shape's inside tank holds the same at every level", "[r19]")
{
	// (a shape tank's own fill, 0.85 by default, at every level: only a part type that gives none takes 0.95)
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d;
	d.className = "ShapeTank";
	std::string err;
	kit::Attach a;
	REQUIRE (kit::AddPart (d, c, { "Shapes/loft", "tube", "", "hull" }, a, &err) == "hull");
	REQUIRE (kit::SetShapeTank (d, c, "hull", json{ { "from", 0.5 }, { "to", 5.0 } }, &err));
	const vdef::Tank *t0 = TankFrom (d, "hull");
	REQUIRE (t0);
	const std::string id = t0->id;
	const double legacy = t0->capacity;
	CHECK (legacy > 0);
	CHECK_THAT (legacy, WithinAbs (kit::ShapeTankMass (d, c, "hull"), 0.5));
	for (tech::Level l : { tech::REAL, tech::FUTURE, tech::LEGACY }) {
		INFO (tech::Name (l));
		calc::SetLevel (d, c, l);
		CHECK (d.FindTank (id)->capacity == legacy);
		CHECK (kit::TrackEdits (d, c) == 0);
	}
	// a tank written without its fill (a ship written by hand): the shape tank's own default, 0.85, at every level
	vdef::Part &hp = MPart (d, "hull");
	hp.extra["kit"]["inside"]["tank"].erase ("fill");
	kit::Rewire (d, c);
	const double plain = d.FindTank (id)->capacity;
	CHECK (plain == legacy);
	for (tech::Level l : { tech::FUTURE, tech::REAL, tech::LEGACY }) {
		INFO (tech::Name (l) << " (no fill given)");
		calc::SetLevel (d, c, l);
		CHECK (d.FindTank (id)->capacity == plain);
		CHECK (kit::TrackEdits (d, c) == 0);
	}
}

// =======================================================================
// [r19] design 19 (task 3.3): a lifting body's lift; Future tech on a Real ship

namespace {
	/// a ship of one shape loft: a 10 m x 4 m flat box (0.5 m thick), a lifting body or not, at a level
	vdef::VesselDef BoxShip (bool liftingBody, tech::Level level)
	{
		const kit::Catalogue &c = Installed19 ();
		vdef::VesselDef d;
		d.className = "BoxBody";
		kit::Attach a;
		std::string err;
		kit::NewPart np{ "Shapes/loft", "", "", "hull" };
		np.params = json{ { "sections", json::array ({ json{ { "at", 0 }, { "width", 4 }, { "height", 0.5 }, { "exponent", 8 } }, json{ { "at", 10 }, { "width", 4 }, { "height", 0.5 }, { "exponent", 8 } } }) },
			{ "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } };
		if (liftingBody) np.params["liftingBody"] = true;
		INFO (err);
		REQUIRE (kit::AddPart (d, c, np, a, &err) == "hull");
		tech::Set (d, level);
		kit::Rewire (d, c);
		return d;
	}
	const vdef::Airfoil *AirfoilOf (const vdef::VesselDef &d, const std::string &id)
	{
		for (const vdef::Airfoil &a : d.aero.airfoils) if (a.id == id) return &a;
		return nullptr;
	}
}

TEST_CASE ("[r19] a lifting body adds lift", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef plain = BoxShip (false, tech::FUTURE), body = BoxShip (true, tech::FUTURE);
	CHECK_FALSE (partsaero::Make (plain, &c));   // (a box of one section along: no wing, no area grown from a nose: nothing to make)
	REQUIRE (partsaero::Make (body, &c));
	CHECK (body.aero.airfoils.size () == plain.aero.airfoils.size () + 1);
	const vdef::Airfoil *a = AirfoilOf (body, "hull_lift");
	REQUIRE (a);
	CHECK (a->part == "hull");
	CHECK (a->orientation == "vertical");
	CHECK_THAT (a->area, WithinAbs (40.0, 0.4));
	CHECK_THAT (a->chord, WithinAbs (10.0, 0.1));
	CHECK_THAT (a->ref[2], WithinAbs (10.0 - 2.5, 0.05));     // (the quarter chord, in the part's frame)
	CHECK_THAT (a->model["liftSlope"].get<double> (), WithinAbs (partsaero::BODY_LIFT_SLOPE_SCALE * partsaero::LiftSlope (a->aspect), 1e-3)); // [r19] (task 5.3: tuned)
	CHECK (a->extra.value ("generated", std::string ()) == "parts");
	// the ship flies on "From the parts" for it (made by Rewire too), on Real as on Future
	CHECK (partsaero::Uses (body, &c));
	CHECK (AirfoilOf (BoxShip (true, tech::REAL), "hull_lift"));
	// a Legacy ship: none (today's rules)
	vdef::VesselDef old = BoxShip (true, tech::LEGACY);
	partsaero::Make (old, &c);
	CHECK_FALSE (AirfoilOf (old, "hull_lift"));
	CHECK_FALSE (partsaero::Uses (old, &c));
}

TEST_CASE ("[r19] Legacy aero unchanged", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/KitPlane/vessel.def", d, f));
	REQUIRE (tech::Of (d) == tech::LEGACY);
	const json before = vdef::ToJson (d)["aero"];
	REQUIRE (before.contains ("airfoils"));
	REQUIRE (partsaero::Make (d, &c));
	CHECK (vdef::ToJson (d)["aero"] == before);
	// its fuselage flagged a lifting body: still today's airfoils on a Legacy ship
	for (vdef::Part &p : d.parts)
		if (p.extra.contains ("kit") && p.extra["kit"].value ("shape", std::string ()) == "loft") p.extra["kit"]["params"]["liftingBody"] = true;
	REQUIRE (partsaero::Make (d, &c));
	CHECK (vdef::ToJson (d)["aero"] == before);
}

TEST_CASE ("[r19] a fusion engine on a Real ship is a tip", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d;
	EngineShip (d, "Stock/engine_fusion", tech::REAL);
	std::vector<tech::Tip> tips = tech::FutureOnReal (d, c);
	REQUIRE (tips.size () == 1);
	CHECK (tips[0].part == "engine");
	CHECK (tips[0].text == "engine is Future tech on a Real ship");
	EngineShip (d, "Stock/engine_fusion", tech::FUTURE);
	CHECK (tech::FutureOnReal (d, c).empty ());
	EngineShip (d, "Stock/engine_fusion", tech::LEGACY);
	CHECK (tech::FutureOnReal (d, c).empty ());
	EngineShip (d, "Stock/engine_h2_vac", tech::REAL);
	CHECK (tech::FutureOnReal (d, c).empty ());
}

TEST_CASE ("[r19] a lifting body lifts along its own normal, in place of the slender body's pitch lift", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	// a flat body with a tapered nose (its area grows aft from the nose: a slender body's lift too)
	auto ship = [&](bool liftingBody, tech::Level level, double roll) {
		vdef::VesselDef d;
		d.className = "NoseBody";
		kit::Attach a;
		std::string err;
		kit::NewPart np{ "Shapes/loft", "", "", "hull" };
		np.params = json{ { "sections", json::array ({ json{ { "at", 0 }, { "width", 4 }, { "height", 0.5 }, { "exponent", 8 } }, json{ { "at", 8 }, { "width", 4 }, { "height", 0.5 }, { "exponent", 8 } },
			json{ { "at", 10 }, { "width", 1 }, { "height", 0.3 }, { "exponent", 8 } } }) }, { "aft", { { "end", "flat" } } }, { "fwd", { { "end", "flat" } } } };
		if (liftingBody) np.params["liftingBody"] = true;
		REQUIRE (kit::AddPart (d, c, np, a, &err) == "hull");
		MPart (d, "hull").rot = Vec3{ 0, 0, roll };
		tech::Set (d, level);
		partsaero::Make (d, &c);
		return d;
	};
	// level: its body lift in pitch, the slender body's yaw term, no slender pitch term
	vdef::VesselDef f = ship (true, tech::FUTURE, 0);
	REQUIRE (AirfoilOf (f, "hull_lift"));
	CHECK (AirfoilOf (f, "hull_lift")->orientation == "vertical");
	CHECK (AirfoilOf (f, "hull_bodyy"));
	CHECK_FALSE (AirfoilOf (f, "hull_body"));
	// rolled 90 degrees: it lifts sideways, in place of the yaw term
	vdef::VesselDef r = ship (true, tech::FUTURE, 90);
	REQUIRE (AirfoilOf (r, "hull_lift"));
	CHECK (AirfoilOf (r, "hull_lift")->orientation == "horizontal");
	CHECK (AirfoilOf (r, "hull_body"));
	CHECK_FALSE (AirfoilOf (r, "hull_bodyy"));
	// not flagged, or Legacy: both slender terms, no body lift
	for (vdef::VesselDef d : { ship (false, tech::FUTURE, 0), ship (true, tech::LEGACY, 0) }) {
		CHECK (AirfoilOf (d, "hull_body"));
		CHECK (AirfoilOf (d, "hull_bodyy"));
		CHECK_FALSE (AirfoilOf (d, "hull_lift"));
	}
}

TEST_CASE ("[r19] a type whose family is fictional is Future tech too", "[r19]")
{
	// (a kit of the stock's families with a copy of the fusion engine that does not say "fictional" itself)
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::Catalogue c;
	std::ifstream kf (std::string (SOURCE_DIR) + "/Parts/Stock/kit.json"), pf (std::string (SOURCE_DIR) + "/Parts/Stock/engine_fusion.part");
	json kj = json::parse (kf), part = json::parse (pf);
	kj["kit"] = "Test";
	REQUIRE (kj["families"]["fusion"].value ("fictional", false));
	part.erase ("fictional");
	c.AddKit ("Test", kj);
	std::string err;
	REQUIRE (c.AddType ("Test", part, &err));
	const kit::Type *t = c.Find ("Test/engine_fusion");
	REQUIRE (t);
	CHECK (t->fictional);
	vdef::VesselDef d;
	d.className = "FamilyFusion";
	kit::Attach a;
	REQUIRE (kit::AddPart (d, c, { "Test/engine_fusion", "", "", "engine" }, a, &err) == "engine");
	tech::Set (d, tech::REAL);
	std::vector<tech::Tip> tips = tech::FutureOnReal (d, c);
	REQUIRE (tips.size () == 1);
	CHECK (tips[0].text == "engine is Future tech on a Real ship");
}

// =======================================================================
// [r19] design 19 (task 6.1): a solid motor from a shaped region

TEST_CASE ("[r19] an srb template makes a solid tank and thruster", "[r19]")
{
	// [r19] (task 5.3) the Airframe group's solid booster template (revolution/srb: task 5.1), as the bin makes it
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	const double g0 = 9.80665;
	const json params = shapegen::Starter ("revolution", "srb");
	REQUIRE (params.contains ("solid"));
	const double burn = params["solid"]["burn"].get<double> ();
	shapegen::Result r;
	REQUIRE (shapegen::Generate ("revolution", params, r));
	REQUIRE (r.solid);
	const json &kf = c.FindKit ("Stock")->data["families"]["solid"];
	for (tech::Level lvl : { tech::LEGACY, tech::FUTURE }) {
		const double prop = calc::SolidPropellant (lvl, r.solid->volume);   // (Legacy x 0.9 x 1750; [r19] task 6.3 fix 1: Future's grain load)
		INFO (tech::Name (lvl));
		vdef::VesselDef d;
		d.className = "SrbTest";
		kit::Attach a;
		std::string err;
		REQUIRE (kit::AddPart (d, c, { "Shapes/srb", "srb", "", "srb" }, a, &err) == "srb");
		CHECK (MPart (d, "srb").extra["kit"].value ("starter", std::string ()) == "srb");
		tech::Set (d, lvl);
		kit::Rewire (d, c);
		// its solid store: volume x 0.9 x 1750
		const vdef::Tank *t = TankFrom (d, "srb");
		REQUIRE (t);
		CHECK (kit::TankKind (d, c, *t) == "solid");
		CHECK_THAT (t->capacity, Catch::Matchers::WithinRel (prop, 0.01));
		// its motor at the aft end, fed from it: thrust = propellant x Isp (vacuum, the level's) / burn
		const vdef::Thruster *m = nullptr;
		for (const vdef::Thruster &x : d.thrusters) if (x.extra.value ("from", json ()) == "srb") m = &x;
		REQUIRE (m);
		const double isp = lvl == tech::LEGACY ? kf["ispVac"].get<double> () : (*tech::Profile (lvl))["families"]["solid"]["ispVac"].get<double> ();
		CHECK_THAT (m->isp, WithinAbs (isp * g0, 1));
		CHECK_THAT (m->thrust, Catch::Matchers::WithinRel (t->capacity * isp * g0 / burn, 0.01));
		CHECK (m->tank == t->id);
		CHECK (m->dir == Vec3{ 0, 0, 1 });
		CHECK (m->extra["plume"]["type"] == "solid");
		CHECK (std::find (d.groups.main.begin (), d.groups.main.end (), m->id) != d.groups.main.end ());
		// the stages see a booster; Real and Future: calculated numbers, not edits
		CHECK (stages::PartKind (d, "srb") == "Booster");
		CHECK (kit::TrackEdits (d, c) == 0);
		if (lvl != tech::LEGACY) CHECK (calc::IsCalculated (d, c, "thrusters/" + m->id, "thrust"));
	}
}

// [r19] (task 6.3 fix 1) a shaped solid motor on Real and Future, calibrated to the Shuttle's booster (Atlantis.h): its grain
// fills the profile's solid.loadFraction of the region (a bored grain: 501.7 t in the srb template's case), its case and nozzle
// weigh the profile's solid.caseFraction x the propellant (87.6 t inert) when that is more than the shell, its nozzle gimbals
// the template's 8 deg. Legacy keeps the 0.9 fill and the shell's mass (the template's gimbal at every level: the shape's)
TEST_CASE ("[r19] a Real or Future solid motor: its grain's load, its case's mass, its nozzle's gimbal", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	const json params = shapegen::Starter ("revolution", "srb");
	REQUIRE (params.contains ("solid"));
	CHECK (params["solid"].value ("gimbal", 0.0) == 8.0);
	shapegen::Result r;
	REQUIRE (shapegen::Generate ("revolution", params, r));
	REQUIRE (r.solid);
	for (tech::Level lvl : { tech::LEGACY, tech::REAL, tech::FUTURE }) {
		INFO (tech::Name (lvl));
		vdef::VesselDef d;
		d.className = "SrbLoad";
		tech::Set (d, lvl);
		kit::Attach a;
		std::string err;
		REQUIRE (kit::AddPart (d, c, { "Shapes/srb", "srb", "", "srb" }, a, &err) == "srb");
		kit::Rewire (d, c);
		const double shellLegacy = kit::ShapeEntryOf (MPart (d, "srb").extra["kit"])["mass"].get<double> ();   // (the generator's)
		const vdef::Tank *t = TankFrom (d, "srb");
		REQUIRE (t);
		double load = 0.9, cas = 0;
		if (lvl != tech::LEGACY) {
			const json *pr = tech::Profile (lvl);
			REQUIRE (pr);
			REQUIRE (pr->contains ("solid"));
			load = (*pr)["solid"]["loadFraction"].get<double> ();
			cas = (*pr)["solid"]["caseFraction"].get<double> ();
		}
		CHECK_THAT (t->capacity, WithinAbs (std::round (r.solid->volume * load * 1750), 1));
		const vdef::Part *p = d.FindPart ("srb");
		REQUIRE (p);
		if (lvl == tech::LEGACY) CHECK_THAT (p->mass, WithinAbs (shellLegacy, 0.5));
		else {
			const double shell = shellLegacy * tech::Areal (lvl, "heavy") / tech::Areal (tech::LEGACY, "heavy");
			CHECK_THAT (p->mass, WithinAbs (std::max (shell, cas * t->capacity), 0.5));
			CHECK (calc::IsCalculated (d, c, "parts/srb", "mass"));
		}
		REQUIRE (d.thrusters.size () == 1);
		CHECK (d.thrusters[0].extra.value ("gimbal", json::object ()).value ("range", 0.0) == 8.0);
		CHECK (kit::TrackEdits (d, c) == 0);
	}
	// the Shuttle booster's numbers at Real (Atlantis.h SRB_MAX_PROPELLANT_MASS, SRB_EMPTY_MASS): within 10 %
	vdef::VesselDef d;
	d.className = "SrbReal";
	tech::Set (d, tech::REAL);
	kit::Attach a;
	std::string err;
	REQUIRE (kit::AddPart (d, c, { "Shapes/srb", "srb", "", "srb" }, a, &err) == "srb");
	kit::Rewire (d, c);
	CHECK_THAT (TankFrom (d, "srb")->capacity, Catch::Matchers::WithinRel (501673.161, 0.10));
	CHECK_THAT (d.FindPart ("srb")->mass, Catch::Matchers::WithinRel (87603.65, 0.10));
}

// [r19] (task 6.3 fix 1) Real's hydrogen engines gimbal the Shuttle main engine's 10.5 deg (the profile's family gimbal);
// Legacy and Future keep the kit's
TEST_CASE ("[r19] Real's hydrogen engines gimbal the SSME's 10.5 deg", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	const json kitG = c.Entry (*c.Find ("Stock/engine_h2_vac"), "20", "").value ("gimbal", json ());
	REQUIRE (kitG.is_object ());
	for (tech::Level lvl : { tech::LEGACY, tech::REAL, tech::FUTURE }) {
		INFO (tech::Name (lvl));
		vdef::VesselDef d;
		d.className = "H2Gimbal";
		tech::Set (d, lvl);
		kit::Attach a;
		std::string err;
		REQUIRE (kit::AddPart (d, c, { "Stock/engine_h2_vac", "20", "", "engine" }, a, &err) == "engine");
		kit::Rewire (d, c);
		const vdef::Thruster *m = MainOf (d, "engine");
		REQUIRE (m);
		const json g = m->extra.value ("gimbal", json::object ());
		CHECK (g.value ("range", 0.0) == (lvl == tech::REAL ? 10.5 : kitG["range"].get<double> ()));
		CHECK (g.value ("rate", 0.0) == kitG["rate"].get<double> ());
		CHECK (kit::TrackEdits (d, c) == 0);
	}
}

// [r19] (task 6.3) the elements a shape part makes are the kit's like any part's: an author's edit of one (a gimbal on a
// shaped booster's motor, other than its template's) is tagged and kept through the rebuilds - it was
// dropped: a shape part counted as a stale kit part, its elements never compared
TEST_CASE ("[r19] an author's edit of a shaped motor is kept", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d;
	d.className = "SrbEdit";
	tech::Set (d, tech::REAL);
	kit::Attach a;
	std::string err;
	REQUIRE (kit::AddPart (d, c, { "Shapes/srb", "srb", "", "srb" }, a, &err) == "srb");
	kit::Rewire (d, c);
	REQUIRE (d.thrusters.size () == 1);
	const std::string id = d.thrusters[0].id;
	CHECK (kit::TrackEdits (d, c) == 0);
	d.thrusters[0].extra["gimbal"] = json{ { "range", 6.0 }, { "rate", 5.0 } };   // (not the template's 8 deg)
	CHECK (kit::TrackEdits (d, c) == 1);
	CHECK (kit::Edited (d, "thrusters/" + id) == std::vector<std::string>{ "gimbal" });
	kit::Rewire (d, c);
	REQUIRE (d.FindThruster (id));
	CHECK (d.FindThruster (id)->extra.value ("gimbal", json ()) == json{ { "range", 6.0 }, { "rate", 5.0 } });
	CHECK (kit::TrackEdits (d, c) == 0);
}

TEST_CASE ("[r19] a shape holds a solid motor or a tank, not both", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	const double g0 = 9.80665;
	const json srbParams{ { "profile", "cone" }, { "diameter", 1.3 }, { "top", 1.3 }, { "length", 10 }, { "solid", { { "from", 0.5 }, { "to", 9.5 }, { "burn", 60 } } } };
	// a tube with an inside kerosene tank, and on its side a shaped booster: the same stage
	vdef::VesselDef d;
	d.className = "SolidAndTank";
	std::string err;
	kit::Attach a;
	REQUIRE (kit::AddPart (d, c, { "Shapes/loft", "tube", "", "hull" }, a, &err) == "hull");
	REQUIRE (kit::SetShapeTank (d, c, "hull", json{ { "from", 0.5 }, { "to", 5.0 } }, &err));
	kit::Attach s;
	s.mode = kit::Attach::NODE, s.parent = "hull", s.parentNode = "fwd";
	kit::NewPart np{ "Shapes/revolution", "", "", "srb" };
	np.params = srbParams;
	INFO (err);
	REQUIRE (kit::AddPart (d, c, np, s, &err) == "srb");
	// refused both ways, with a reason; the ship as it was
	const std::string before = vdef::Write (d);
	err.clear ();
	CHECK_FALSE (kit::SetShapeTank (d, c, "srb", json{ { "from", 1.0 }, { "to", 3.0 } }, &err));
	CHECK (err.find ("solid motor") != std::string::npos);
	json withSolid = MPart (d, "hull").extra["kit"]["params"];
	withSolid["solid"] = json{ { "from", 1.0 }, { "to", 4.0 } };
	err.clear ();
	CHECK_FALSE (kit::SetShape (d, c, "hull", withSolid, &err));
	CHECK (err.find ("solid motor") != std::string::npos);
	CHECK (vdef::Write (d) == before);
	// each its own numbers, at Future
	REQUIRE (calc::SetLevel (d, c, tech::FUTURE));
	const vdef::Tank *ht = TankFrom (d, "hull"), *st = TankFrom (d, "srb");
	REQUIRE (ht);
	REQUIRE (st);
	CHECK (ht->id != st->id);
	CHECK_THAT (ht->capacity, WithinAbs (kit::ShapeTankMass (d, c, "hull"), 0.5));
	shapegen::Result r;
	REQUIRE (shapegen::Generate ("revolution", srbParams, r));
	CHECK_THAT (st->capacity, Catch::Matchers::WithinRel (calc::SolidPropellant (tech::FUTURE, r.solid->volume), 0.01));   // [r19] (task 6.3 fix 1: Future's grain load)
	const vdef::Thruster *m = nullptr;
	for (const vdef::Thruster &x : d.thrusters) if (x.extra.value ("from", json ()) == "srb") m = &x;
	REQUIRE (m);
	const double isp = (*tech::Profile (tech::FUTURE))["families"]["solid"]["ispVac"].get<double> ();
	CHECK_THAT (m->thrust, Catch::Matchers::WithinRel (calc::SolidThrust (st->capacity, isp * g0, 60), 0.01));
	CHECK (kit::TrackEdits (d, c) == 0);
	// a file that has both anyway (written by hand): two stores kept apart, the motor fed from the region's
	vdef::VesselDef both = d;
	MPart (both, "srb").extra["kit"]["inside"] = json{ { "tank", { { "from", 1.0 }, { "to", 3.0 }, { "propellant", "kerosene" }, { "fill", 0.85 } } } };
	kit::Rewire (both, c);
	int fromSrb = 0;
	for (const vdef::Tank &t : both.tanks) for (const json &f : t.extra.value ("from", json::array ())) if (f == "srb") fromSrb++;
	CHECK (fromSrb == 2);
	const vdef::Thruster *bm = nullptr;
	for (const vdef::Thruster &x : both.thrusters) if (x.extra.value ("from", json ()) == "srb") bm = &x;
	REQUIRE (bm);
	CHECK_THAT (bm->thrust, Catch::Matchers::WithinRel (m->thrust, 0.01));
	CHECK_THAT (both.FindTank (bm->tank)->capacity, Catch::Matchers::WithinRel (st->capacity, 0.01));
}

// =======================================================================
// [r19] design 19 (task 6.2): an engine with nothing to burn on its stage is offered a docked member's tank

TEST_CASE ("[r19] Fill the tanks offers a docked member's tank (crossfeed)", "[r19]")
{
	const kit::Catalogue &c = Installed19 ();
	std::string err;
	// the member: a hydrogen tank (its own definition)
	vdef::VesselDef et;
	et.className = "Xf/ET";
	kit::Attach a;
	REQUIRE (kit::AddPart (et, c, { "Stock/tank", "30x12", "painted", "tank" }, a, &err) == "tank");
	MPart (et, "tank").extra["kit"]["propellant"] = "hydrogen";
	kit::Rewire (et, c);
	REQUIRE (!et.tanks.empty ());
	const std::string tid = et.tanks.front ().id;
	// the ship: a hydrogen engine and no tank, the member joined to it
	vdef::VesselDef d;
	d.className = "Xf";
	REQUIRE (kit::AddPart (d, c, { "Stock/engine_h2_vac", "", "", "engine" }, a, &err) == "engine");
	d.extra["stack"] = json{ { "members", json::array ({ json{ { "id", "et" }, { "class", "Xf/ET" } } }) },
		{ "joints", json::array ({ json{ { "id", "sep" }, { "a", "ship:aft" }, { "b", "et:top" } } }) } };
	kit::Rewire (d, c);
	REQUIRE (kit::UnfedEngines (d, c).size () == 1);
	CHECK (kit::FeedEngines (d, c) == 0);                          // (nothing on its own stage)
	CHECK (kit::FeedEngines (d, c, { { "et", &et } }) == 1);
	const vdef::Thruster *m = MainOf (d, "engine");
	REQUIRE (m);
	CHECK (m->tank == "et/" + tid);
	CHECK (m->extra["feed"] == json::array ({ "et/" + tid }));
	CHECK (kit::Edited (d, "thrusters/" + m->id) == std::vector<std::string>{ "tank", "feed" });
	CHECK (kit::UnfedEngines (d, c).empty ());
	// kept through the kit's rebuilds; the thruster valid (the test ship has no joint dock of its own)
	kit::Rewire (d, c);
	CHECK (MainOf (d, "engine")->tank == "et/" + tid);
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (const auto &x : f) if (x.level == vdef::Finding::ERROR && x.path.rfind ("thrusters/", 0) == 0) FAIL_CHECK (vdef::ToString (x));
	// no member with a tank of its kind: nothing offered
	vdef::VesselDef d2 = d;
	MThr (d2, MainOf (d2, "engine")->id).tank = "";
	MThr (d2, MainOf (d2, "engine")->id).extra.erase ("feed");
	MThr (d2, MainOf (d2, "engine")->id).extra.erase ("edited");
	vdef::VesselDef kero = et;
	MPart (kero, "tank").extra["kit"]["propellant"] = "kerosene";
	kit::Rewire (kero, c);
	CHECK (kit::FeedEngines (d2, c, { { "et", &kero } }) == 0);
}

TEST_CASE ("[r19] removing only another part keeps a crossfeed", "[r19]")
{
	const kit::Catalogue &c = Installed19 ();
	std::string err;
	// a stack of three tanks with a hydrogen engine under them, its tank a docked member's (pinned)
	vdef::VesselDef d;
	d.className = "XfRemove";
	kit::Attach a;
	REQUIRE (kit::AddPart (d, c, { "Stock/tank", "20x04", "painted", "t1" }, a, &err) == "t1");
	a.mode = kit::Attach::NODE;
	a.parent = "t1", a.parentNode = "aft";
	REQUIRE (kit::AddPart (d, c, { "Stock/tank", "20x04", "painted", "t2" }, a, &err) == "t2");
	a.parent = "t2";
	REQUIRE (kit::AddPart (d, c, { "Stock/engine_h2_vac", "", "", "engine" }, a, &err) == "engine");
	d.extra["stack"] = json{ { "members", json::array ({ json{ { "id", "et" }, { "class", "Xf/ET" } } }) },
		{ "joints", json::array ({ json{ { "id", "sep" }, { "a", "ship:aft" }, { "b", "et:top" } } }) } };
	vdef::Thruster &th = MThr (d, MainOf (d, "engine")->id);
	th.tank = "et/lh2";
	th.extra["feed"] = json::array ({ "et/lh2" });
	th.extra["edited"] = json::array ({ "tank", "feed" });
	kit::Rewire (d, c);
	REQUIRE (MainOf (d, "engine")->tank == "et/lh2");
	// the middle tank removed alone: the engine moves up, its crossfeed and its tags kept
	INFO (err);
	REQUIRE (!kit::RemoveOnly (d, c, "t2", &err).empty ());
	const vdef::Thruster *m = MainOf (d, "engine");
	REQUIRE (m);
	CHECK (m->tank == "et/lh2");
	CHECK (m->extra.value ("feed", json ()) == json::array ({ "et/lh2" }));
	CHECK (kit::Edited (d, "thrusters/" + m->id) == std::vector<std::string>{ "tank", "feed" });
}

// [r19] (hidden: timing) Rewire on a ship of 10 shape tubes, 5 with inside tanks, at Legacy and Future
#include <chrono>
TEST_CASE ("[r19] Rewire time with shapes", "[.r19-timing]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d;
	d.className = "ShapeTiming";
	std::string err, prev;
	for (int i = 0; i < 10; i++) {
		kit::Attach a;
		if (!prev.empty ()) { a.mode = kit::Attach::NODE; a.parent = prev; a.parentNode = "fwd"; }
		kit::NewPart np{ "Shapes/loft", "tube", "", "tube" + std::to_string (i) };
		INFO (err);
		REQUIRE (kit::AddPart (d, c, np, a, &err) == np.id);
		if (i % 2 == 0) REQUIRE (kit::SetShapeTank (d, c, np.id, json{ { "from", 0.5 }, { "to", 5.0 } }, &err));
		prev = np.id;
	}
	for (tech::Level lvl : { tech::LEGACY, tech::FUTURE }) {
		tech::Set (d, lvl);
		kit::Rewire (d, c);
		const int N = 20;
		auto t0 = std::chrono::steady_clock::now ();
		for (int i = 0; i < N; i++) kit::Rewire (d, c);
		auto t1 = std::chrono::steady_clock::now ();
		for (int i = 0; i < N; i++) kit::TrackEdits (d, c);
		auto t2 = std::chrono::steady_clock::now ();
		printf ("r19-timing %s: Rewire %.2f ms, TrackEdits %.2f ms (mean of %d; %zu parts, %zu tanks)\n", tech::Name (lvl),
			std::chrono::duration<double, std::milli> (t1 - t0).count () / N, std::chrono::duration<double, std::milli> (t2 - t1).count () / N, N, d.parts.size (), d.tanks.size ());
	}
}

// =======================================================================
// [r19] design 19 (task 7.1): the flush hover grille and the retro port (Parts/Stock, Utils/PartKit)

TEST_CASE ("[r19] an engine whose looks are families: each look's own family counts", "[r19]")
{
	// (the flush parts give the family per look: a kit of the stock's families, a copy of the landing engine with
	// no family of its own and looks fusion and hydrogen; the fusion and vacuum engines as the families' references)
	REQUIRE (tech::Load (SOURCE_DIR));
	const double g0 = 9.80665;
	kit::Catalogue c;
	auto read = [](const char *f) { std::ifstream s (std::string (SOURCE_DIR) + "/Parts/Stock/" + f); return json::parse (s); };
	json kj = read ("kit.json");
	kj["kit"] = "Test";
	c.AddKit ("Test", kj);
	std::string err;
	REQUIRE (c.AddType ("Test", read ("engine_fusion.part"), &err));
	REQUIRE (c.AddType ("Test", read ("engine_h2_vac.part"), &err));
	json part = read ("engine_h2_land.part");
	part["type"] = "lookfam";
	part.erase ("family");
	part["looks"] = json{ { "fusion", "Fusion" }, { "hydrogen", "Hydrogen" } };
	for (json &s : part["sizes"]) { s["family"] = json{ { "fusion", "fusion" }, { "hydrogen", "hydrogen" } }; s["perLook"] = json::array ({ "family" }); }
	REQUIRE (c.AddType ("Test", part, &err));
	const kit::Type *t = c.Find ("Test/lookfam");
	REQUIRE (t);
	const double kitT = c.Entry (*t, "13", "fusion")["thrust"].get<double> ();
	auto ship = [&](const char *look, tech::Level lvl, vdef::VesselDef &d) -> const vdef::Thruster * {
		d = vdef::VesselDef ();
		d.className = "LookFamily";
		kit::Attach a;
		INFO (err);
		REQUIRE (kit::AddPart (d, c, { "Test/lookfam", "13", look, "engine" }, a, &err) == "engine");
		tech::Set (d, lvl);
		kit::Rewire (d, c);
		for (const vdef::Thruster &th : d.thrusters) if (th.extra.value ("from", json ()) == "engine") return &th;
		return nullptr;
	};
	const json &pf = (*tech::Profile (tech::FUTURE))["families"], &pr = (*tech::Profile (tech::REAL))["families"];
	vdef::VesselDef d;
	// Future, look fusion: the fusion family's Isp, thrust (scaled to the fusion engine's 200 kN) and mass
	const vdef::Thruster *th = ship ("fusion", tech::FUTURE, d);
	REQUIRE (th);
	CHECK_THAT (th->isp, Catch::Matchers::WithinRel (4079 * g0, 0.001));
	CHECK_THAT (th->thrust, WithinAbs (kitT * pf["fusion"]["thrust"].get<double> () / 200000, 1));
	CHECK_THAT (d.FindPart ("engine")->mass, WithinAbs (th->thrust / (pf["fusion"]["twr"].get<double> () * g0), 1));
	// Real, look hydrogen: the hydrogen family's (scaled to the vacuum engine's 180 kN); not Future tech
	th = ship ("hydrogen", tech::REAL, d);
	REQUIRE (th);
	CHECK_THAT (th->isp, Catch::Matchers::WithinRel (453 * g0, 0.001));
	CHECK_THAT (th->thrust, WithinAbs (kitT * pr["hydrogen"]["thrust"].get<double> () / 180000, 1));
	CHECK_THAT (d.FindPart ("engine")->mass, WithinAbs (th->thrust / (pr["hydrogen"]["twr"].get<double> () * g0), 1));
	CHECK (tech::FutureOnReal (d, c).empty ());
	// Real, look fusion: Future tech on a Real ship
	ship ("fusion", tech::REAL, d);
	CHECK (tech::FutureOnReal (d, c).size () == 1);
}

TEST_CASE ("[r19] a hover or retro engine is not its family's reference size", "[r19]")
{
	// (task 7.1 step 5: the DG's hover engine (kit 137.5 kN, nearer the fusion profile's 160 kN than the fusion engine's
	// 200 kN) must scale by the main engine's ratio: 160 x 137.5 / 200 = 110 kN on Future; the main engine keeps 160 kN)
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::Catalogue c;
	auto read = [](const char *f) { std::ifstream s (std::string (SOURCE_DIR) + "/Parts/Stock/" + f); return json::parse (s); };
	json kj = read ("kit.json");
	kj["kit"] = "Test";
	c.AddKit ("Test", kj);
	std::string err;
	REQUIRE (c.AddType ("Test", read ("engine_fusion.part"), &err));
	json hov = read ("engine_fusion.part");
	hov["type"] = "hoverfam";
	hov["makes"]["thruster"]["group"] = "hover";
	for (json &s : hov["sizes"]) s["thrust"] = 137500;
	REQUIRE (c.AddType ("Test", hov, &err));
	auto thrust = [&](const char *type) {
		vdef::VesselDef d;
		d.className = "RefTest";
		kit::Attach a;
		INFO (err);
		REQUIRE (kit::AddPart (d, c, { type, "", "", "engine" }, a, &err) == "engine");
		tech::Set (d, tech::FUTURE);
		kit::Rewire (d, c);
		for (const vdef::Thruster &th : d.thrusters) if (th.extra.value ("from", json ()) == "engine") return th.thrust;
		return 0.0;
	};
	CHECK_THAT (thrust ("Test/hoverfam"), WithinAbs (110000, 1));
	CHECK_THAT (thrust ("Test/engine_fusion"), WithinAbs (160000, 1));
}

TEST_CASE ("[r19] the flush hover grille and retro port are kit engines", "[r19]")
{
	const kit::Catalogue &c = Cat ();
	auto thrustersOf = [](const json &e, const char *group, Vec3 dir) {
		REQUIRE (e.contains ("thrusters"));
		REQUIRE (!e["thrusters"].empty ());
		for (const json &t : e["thrusters"]) {
			CHECK (t.value ("group", std::string ()) == group);
			for (int i = 0; i < 3; i++) CHECK_THAT (t["dir"][i].get<double> (), WithinAbs (dir[i], 1e-6));
		}
	};
	// the hover grille: surface mounted, thrust into the host (exhaust along +y, away from it), sizes m (a DG's) and s,
	// one look per family: fusion (Future) and hydrogen (Real)
	const kit::Type *h = c.Find ("Stock/hover_grille");
	REQUIRE (h);
	CHECK (h->category == "Engines");
	CHECK (h->surface == "attach");
	CHECK (h->data["makes"]["thruster"].value ("group", std::string ()) == "hover");
	std::vector<std::string> sz;
	for (const kit::Size &s : h->sizes) sz.push_back (s.id);
	CHECK (sz == std::vector<std::string>{ "m", "s" });
	REQUIRE (h->looks.size () == 2);
	CHECK (h->looks[0].first == "fusion");
	CHECK (h->looks[1].first == "hydrogen");
	for (const std::string &s : sz)
		for (const char *look : { "fusion", "hydrogen" }) {
			INFO (s << " " << look);
			json e = c.Entry (*h, s, look);
			CHECK (e.value ("family", std::string ()) == look);
			CHECK (c.Family (*h, e).value ("propellant", std::string ()) == look);
			CHECK (e.value ("thrust", 0.0) > 0);
			thrustersOf (e, "hover", Vec3{ 0, -1, 0 });
		}
	CHECK (c.Entry (*h, "m", "fusion")["thrust"].get<double> () > c.Entry (*h, "s", "fusion")["thrust"].get<double> ());

	// the retro port: surface mounted on a side, thrust aft (exhaust forward); doors that open, on a key
	const kit::Type *r = c.Find ("Stock/retro_port");
	REQUIRE (r);
	CHECK (r->category == "Engines");
	CHECK (r->surface == "attach");
	const json &mk = r->data["makes"];
	CHECK (mk["thruster"].value ("group", std::string ()) == "retro");
	CHECK (mk["animation"].value ("id", std::string ()) == "doors");
	CHECK (mk["action"].value ("label", std::string ()) == "Retro doors");
	CHECK (!mk["action"].value ("key", std::string ()).empty ());
	CHECK (mk["action"]["do"].value ("toggle", std::string ()) == "doors");
	REQUIRE (r->looks.size () == 2);
	// (rework 1, U14: a small size at about a third of the standard's thrust)
	std::vector<std::string> rz;
	for (const kit::Size &s : r->sizes) rz.push_back (s.id);
	CHECK (rz == std::vector<std::string>{ "m", "s" });
	if (rz.size () == 2) CHECK_THAT (c.Entry (*r, "s", "fusion")["thrust"].get<double> () / c.Entry (*r, "m", "fusion")["thrust"].get<double> (), WithinAbs (1.0 / 3, 0.05));
	for (const kit::Size &s : r->sizes)
		for (const char *look : { "fusion", "hydrogen" }) {
			INFO (s.id << " " << look);
			json e = c.Entry (*r, s.id, look);
			CHECK (e.value ("family", std::string ()) == look);
			thrustersOf (e, "retro", Vec3{ 0, 0, -1 });
			REQUIRE (e.contains ("animations"));
			CHECK (e["animations"][0].value ("id", std::string ()) == "doors");
		}
	// task 7.1 step 5: on a Future ship (calc::Apply through Rewire) the DG's numbers, within 1 %: the m grille 110 kN,
	// the s grille 36 kN, the m retro port 34 kN
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &ci = Installed19 ();
	auto future = [&](const char *type, const char *size) {
		vdef::VesselDef d;
		d.className = "FlushFuture";
		kit::Attach a;
		std::string err;
		INFO (type << " " << size << ": " << err);
		REQUIRE (kit::AddPart (d, ci, { type, size, "fusion", "engine" }, a, &err) == "engine");
		tech::Set (d, tech::FUTURE);
		kit::Rewire (d, ci);
		calc::Apply (d, ci);
		for (const vdef::Thruster &th : d.thrusters) if (th.extra.value ("from", json ()) == "engine") return th.thrust;
		return 0.0;
	};
	CHECK_THAT (future ("Stock/hover_grille", "m"), Catch::Matchers::WithinRel (110000.0, 0.01));
	CHECK_THAT (future ("Stock/hover_grille", "s"), Catch::Matchers::WithinRel (36000.0, 0.01));
	CHECK_THAT (future ("Stock/retro_port", "m"), Catch::Matchers::WithinRel (34000.0, 0.01));
}

TEST_CASE ("[r19] hover and retro engines are calibrated per group and level", "[r19]")
{
	// (task 7.1 fix round 1: tech.json's groups: Future hover 110 kN, retro 34 kN (the DG); Real retro and hover
	// 26.7 kN (the Atlantis OMS; hover a placeholder). Thrust = kit thrust x group / the type's size m; Isp and twr
	// from the look's family; Legacy the kit's)
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &ci = Installed19 ();
	const double g0 = 9.80665;
	struct R { double thrust, mass; };
	auto ship = [&](const char *type, const char *size, const char *look, tech::Level lvl) {
		vdef::VesselDef d;
		d.className = "GroupCalib";
		kit::Attach a;
		std::string err;
		INFO (type << " " << size << " " << look << ": " << err);
		REQUIRE (kit::AddPart (d, ci, { type, size, look, "engine" }, a, &err) == "engine");
		tech::Set (d, lvl);
		kit::Rewire (d, ci);
		R r{ 0, d.FindPart ("engine")->mass };
		for (const vdef::Thruster &th : d.thrusters) if (th.extra.value ("from", json ()) == "engine") r.thrust = th.thrust;
		return r;
	};
	const kit::Type *ht = ci.Find ("Stock/hover_grille");
	REQUIRE (ht);
	const double km = ci.Entry (*ht, "m", "hydrogen")["thrust"].get<double> (), ks = ci.Entry (*ht, "s", "hydrogen")["thrust"].get<double> ();
	const double twrH = (*tech::Profile (tech::REAL))["families"]["hydrogen"]["twr"].get<double> ();
	const double twrF = (*tech::Profile (tech::FUTURE))["families"]["fusion"]["twr"].get<double> ();
	using Catch::Matchers::WithinRel;
	// Real, hydrogen hover: m 26.7 kN, s by the kit's ratio; masses from the thrust
	R r = ship ("Stock/hover_grille", "m", "hydrogen", tech::REAL);
	CHECK_THAT (r.thrust, WithinRel (26700.0, 0.01));
	CHECK_THAT (r.mass, WithinRel (r.thrust / (twrH * g0), 0.01));
	r = ship ("Stock/hover_grille", "s", "hydrogen", tech::REAL);
	CHECK_THAT (r.thrust, WithinRel (26700.0 * ks / km, 0.01));
	// Future, fusion hover m: 110 kN
	r = ship ("Stock/hover_grille", "m", "fusion", tech::FUTURE);
	CHECK_THAT (r.thrust, WithinRel (110000.0, 0.01));
	CHECK_THAT (r.mass, WithinRel (r.thrust / (twrF * g0), 0.01));
	// retro m: 34 kN on Future, 26.7 kN on Real (either look)
	CHECK_THAT (ship ("Stock/retro_port", "m", "fusion", tech::FUTURE).thrust, WithinRel (34000.0, 0.01));
	CHECK_THAT (ship ("Stock/retro_port", "m", "hydrogen", tech::REAL).thrust, WithinRel (26700.0, 0.01));
	CHECK_THAT (ship ("Stock/retro_port", "m", "fusion", tech::REAL).thrust, WithinRel (26700.0, 0.01));
	// Legacy: the kit's thrust and mass
	r = ship ("Stock/hover_grille", "m", "hydrogen", tech::LEGACY);
	CHECK (r.thrust == km);
	CHECK (r.mass == ci.Entry (*ht, "m", "hydrogen")["mass"].get<double> ());
}

// [merge] fix round 1: a part's mass typed in the hangar (Build's Full card, Systems' Mass and balance) - the commit's
// TrackEdits with the ship as last committed: on a Real ship a typed engine mass (a calculated number) is pinned and
// kept; a tank's or pod's mass (not calculated) leaves the gear set untagged, its springs following the new mass;
// on Legacy both as before (the old way: the edit rewired, then tracked)
namespace {
	vdef::VesselDef Lander19 (tech::Level lvl)
	{
		const kit::Catalogue &c = Installed19 ();
		vdef::VesselDef d;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/KitLander/vessel.def", d, f));
		kit::CopyKitValues (d, c);
		tech::Set (d, lvl);
		kit::Rewire (d, c);
		kit::TrackEdits (d, c);
		return d;
	}
	std::string GearTags (const vdef::VesselDef &d)
	{
		std::string s;
		for (auto &g : d.gear.sets) if (g.extra.contains ("edited")) s += g.id + ":" + g.extra["edited"].dump () + " ";
		return s;
	}
	double Stiffness (const vdef::VesselDef &d) { for (auto &g : d.gear.sets) if (!g.points.empty ()) return g.points[0].stiffness; return -1; }
	// as the hangar commits a typed mass: the field set, then BeforeCommit's TrackEdits with the ship as it was
	void TypeMass (vdef::VesselDef &d, const std::string &id, double m)
	{
		vdef::VesselDef last = d;
		for (vdef::Part &p : d.parts) if (p.id == id) p.mass = m;
		kit::TrackEdits (d, Installed19 (), &last);
	}
}

TEST_CASE ("[merge] an engine mass typed on a Real ship is kept, pinned", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	vdef::VesselDef d = Lander19 (tech::REAL);
	REQUIRE (d.FindPart ("engine"));
	double m = d.FindPart ("engine")->mass + 777;
	TypeMass (d, "engine", m);
	CHECK_THAT (d.FindPart ("engine")->mass, Catch::Matchers::WithinAbs (m, 0.05));
	std::vector<std::string> ed = kit::Edited (d, "parts/engine");
	CHECK (std::find (ed.begin (), ed.end (), "mass") != ed.end ());
	CHECK (GearTags (d).empty ());
	// (a rewire later keeps it)
	kit::Rewire (d, Installed19 ());
	CHECK_THAT (d.FindPart ("engine")->mass, Catch::Matchers::WithinAbs (m, 0.05));
}

TEST_CASE ("[merge] a tank or pod mass typed on a Real ship leaves the gear untagged, its springs following", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	for (const char *id : { "tank", "pod" }) {
		INFO (id);
		vdef::VesselDef d = Lander19 (tech::REAL);
		REQUIRE (d.FindPart (id));
		std::string g0 = GearTags (d);
		double s0 = Stiffness (d);
		TypeMass (d, id, d.FindPart (id)->mass + 777);
		CHECK (GearTags (d) == g0);
		vdef::VesselDef fresh = d;
		kit::Rewire (fresh, Installed19 ());
		CHECK (Stiffness (d) == Stiffness (fresh)); // (what the ship's mass now gives)
		CHECK (Stiffness (d) > s0);
	}
}

TEST_CASE ("[merge] on Legacy a typed mass behaves as before", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	for (const char *id : { "engine", "tank", "pod" }) {
		INFO (id);
		vdef::VesselDef a = Lander19 (tech::LEGACY), b = a;
		double m = a.FindPart (id)->mass + 777;
		TypeMass (a, id, m);
		for (vdef::Part &p : b.parts) if (p.id == id) p.mass = m; // (the old way: rewired, then tracked)
		kit::Rewire (b, Installed19 ());
		kit::TrackEdits (b, Installed19 ());
		CHECK (vdef::ToJson (a).dump () == vdef::ToJson (b).dump ());
	}
}

// [4.4] two fairings in one symmetry (as a radial placement makes them): an edit to one keeps the other
TEST_CASE ("[r19] a fairing edited keeps the other fairing of its symmetry", "[shapes][r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	vdef::VesselDef d;
	d.className = "TwoFairings";
	std::string err;
	kit::Attach root;
	REQUIRE (kit::AddPart (d, c, { "Stock/tank", "30x03", "painted", "tank" }, root, &err) == "tank");
	kit::Attach up;
	up.mode = kit::Attach::NODE, up.parent = "tank", up.parentNode = "fwd";
	REQUIRE (kit::AddPart (d, c, { "Shapes/fairing", "f30", "", "fairing" }, up, &err) == "fairing");
	// a second fairing beside it, as a radial copy is made (its own petals, each copy's own group: the petals' first),
	// and one symmetry tag over both and their petals
	std::vector<vdef::Part> copies;
	for (const vdef::Part &p : d.parts) {
		if (!p.extra.contains ("kit") || !p.extra["kit"].contains ("petal")) continue;
		vdef::Part q = p;
		q.id = p.id + "_b";
		q.pos[0] += 4.0;
		if (q.extra["kit"].contains ("petalOf")) q.extra["kit"]["petalOf"] = "fairing_b";
		copies.push_back (q);
	}
	REQUIRE (copies.size () == 2);
	for (vdef::Part &q : copies) d.parts.push_back (q);
	for (vdef::Part &p : d.parts) if (p.extra.contains ("kit") && p.extra["kit"].contains ("petal")) p.extra["kit"]["sym"] = "radial2";
	REQUIRE (d.FindPart ("fairing_b"));
	size_t n0 = d.parts.size ();
	REQUIRE (n0 == 5);
	nlohmann::json fp = d.FindPart ("fairing")->extra["kit"]["params"];
	fp["nose"] = 5.0;
	REQUIRE (kit::SetShape (d, c, "fairing", fp, &err));
	CHECK (d.parts.size () == n0);
	CHECK (d.FindPart ("fairing_b"));
	int b = 0;
	for (const vdef::Part &p : d.parts) if (p.id.rfind ("_b") == p.id.size () - 2) b++;
	CHECK (b == 2); // (the other fairing's two petals kept)
	// removing one fairing takes its own petals only
	std::vector<std::string> gone = kit::RemovePart (d, c, "fairing");
	CHECK (gone.size () == 2);
	CHECK (d.FindPart ("fairing_b"));
	// an old ship's petals (no group of their own) still go with their fairing's edit
	vdef::VesselDef old;
	old.className = "OldFairing";
	REQUIRE (kit::AddPart (old, c, { "Stock/tank", "30x03", "painted", "tank" }, root, &err) == "tank");
	REQUIRE (kit::AddPart (old, c, { "Shapes/fairing", "f30", "", "fairing" }, up, &err) == "fairing");
	for (vdef::Part &p : old.parts) if (p.extra.contains ("kit")) p.extra["kit"].erase ("petalOf");
	nlohmann::json op = old.FindPart ("fairing")->extra["kit"]["params"];
	op["petals"] = 3;
	REQUIRE (kit::SetShape (old, c, "fairing", op, &err));
	CHECK (old.parts.size () == 4); // (the tank and three petals: the old second petal replaced)
}

// [4.4 fix1] fairings as a radial placement makes them (on two side boosters): an older ship's pair (no petal group)
// edited keeps both; a fairing duplicated (as Ctrl+D makes it: a new part with its parameters) and edited keeps the
// original as it was
namespace {
	// a pod, a tank, two side boosters (2 m tanks on side decouplers): their tops are free 2 m nodes
	vdef::VesselDef BoosterTops (const kit::Catalogue &c, std::vector<std::string> &tops)
	{
		vdef::VesselDef d;
		d.className = "FairingPair";
		std::string err;
		REQUIRE (kit::AddPart (d, c, { "Stock/pod", "20", "", "pod" }, kit::Attach (), &err) == "pod");
		kit::Attach a;
		REQUIRE (kit::Suggest (d, c, { "Stock/tank", "20x08" }, a));
		REQUIRE (kit::AddPart (d, c, { "Stock/tank", "20x08", "", "tank" }, a, &err) == "tank");
		kit::Attach s;
		s.mode = kit::Attach::SURFACE, s.parent = "tank", s.pos = Vec3{ 1.0, 0, 2.0 }, s.normal = Vec3{ 1, 0, 0 };
		auto decs = kit::AddParts (d, c, { "Stock/decoupler_side", "m" }, s, 2, false, &err);
		REQUIRE (decs.size () == 2);
		kit::Attach n;
		n.mode = kit::Attach::NODE, n.parent = decs[0], n.parentNode = "side";
		tops = kit::AddParts (d, c, { "Stock/tank", "20x08" }, n, 1, false, &err);
		REQUIRE (tops.size () == 2);
		return d;
	}
	int PetalsAt (const vdef::VesselDef &d, const std::string &first)
	{
		const vdef::Part *f = d.FindPart (first);
		if (!f) return 0;
		int n = 0;
		for (const vdef::Part &p : d.parts)
			if (p.extra.contains ("kit") && p.extra["kit"].contains ("petal") && std::fabs (p.pos[0] - f->pos[0]) + std::fabs (p.pos[1] - f->pos[1]) + std::fabs (p.pos[2] - f->pos[2]) < 1e-4) n++;
		return n;
	}
}

TEST_CASE ("[r19] an older ship's fairing pair: an edit to one keeps both", "[shapes][r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	std::vector<std::string> tops;
	vdef::VesselDef d = BoosterTops (c, tops);
	std::string err;
	kit::Attach f;
	f.mode = kit::Attach::NODE, f.parent = tops[0], f.parentNode = "fwd";
	auto fa = kit::AddParts (d, c, { "Shapes/fairing", "f20" }, f, 1, false, &err);
	REQUIRE (fa.size () == 2); // (one on each booster: one symmetry tag)
	REQUIRE (PetalsAt (d, fa[0]) == 2);
	REQUIRE (PetalsAt (d, fa[1]) == 2);
	// as saved before the petals had a group of their own
	for (vdef::Part &p : d.parts) if (p.extra.contains ("kit")) p.extra["kit"].erase ("petalOf");
	size_t n0 = d.parts.size ();
	nlohmann::json fp = d.FindPart (fa[0])->extra["kit"]["params"];
	fp["nose"] = 3.5;
	REQUIRE (kit::SetShape (d, c, fa[0], fp, &err));
	CHECK (d.parts.size () == n0);
	CHECK (PetalsAt (d, fa[0]) == 2);
	CHECK (PetalsAt (d, fa[1]) == 2); // (the other fairing, both its petals)
	// each petal's first its own fairing's (the one Shape mode opens for it)
	for (const vdef::Part &p : d.parts)
		if (p.extra.contains ("kit") && p.extra["kit"].contains ("petal")) {
			const vdef::Part *f = d.FindPart (kit::FirstPetal (d, p.id));
			REQUIRE (f);
			CHECK (std::fabs (f->pos[0] - p.pos[0]) + std::fabs (f->pos[1] - p.pos[1]) + std::fabs (f->pos[2] - p.pos[2]) < 1e-4);
		}
	// and removing one takes its own petals only
	auto gone = kit::RemovePart (d, c, fa[1]);
	CHECK (gone.size () == 2);
	CHECK (PetalsAt (d, fa[0]) == 2);
}

TEST_CASE ("[r19] a fairing duplicated and edited keeps the original", "[shapes][r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	std::vector<std::string> tops;
	vdef::VesselDef d = BoosterTops (c, tops);
	std::string err;
	kit::Attach f;
	f.mode = kit::Attach::NODE, f.parent = tops[0], f.parentNode = "fwd";
	auto fa = kit::AddParts (d, c, { "Shapes/fairing", "f20" }, f, 1, false, &err);
	REQUIRE (!fa.empty ());
	// (keep only the first: a lone fairing, then its copy on the other booster as Ctrl+D makes it)
	if (fa.size () > 1) kit::RemovePart (d, c, fa[1]);
	REQUIRE (PetalsAt (d, fa[0]) == 2);
	kit::NewPart np{ "Shapes/fairing", "", "", "" };
	np.params = d.FindPart (fa[0])->extra["kit"]["params"];
	kit::Attach g;
	g.mode = kit::Attach::NODE, g.parent = tops[1], g.parentNode = "fwd";
	auto cp = kit::AddParts (d, c, np, g, 1, false, &err);
	REQUIRE (!cp.empty ());
	CHECK (d.FindPart (cp[0])->extra["kit"].value ("petalOf", std::string ()) == cp[0]);
	nlohmann::json before = nlohmann::json::parse (vdef::ToJson (d).dump ());
	nlohmann::json orig;
	for (const auto &p : before["parts"]) if (p.value ("id", std::string ()) == fa[0]) orig = p;
	nlohmann::json fp = d.FindPart (cp[0])->extra["kit"]["params"];
	fp["nose"] = 3.0;
	REQUIRE (kit::SetShape (d, c, cp[0], fp, &err));
	REQUIRE (d.FindPart (fa[0]));
	CHECK (PetalsAt (d, fa[0]) == 2);
	CHECK (PetalsAt (d, cp[0]) == 2);
	nlohmann::json after = nlohmann::json::parse (vdef::ToJson (d).dump ());
	nlohmann::json orig2;
	for (const auto &p : after["parts"]) if (p.value ("id", std::string ()) == fa[0]) orig2 = p;
	CHECK (orig2 == orig); // (the original unchanged)
	// a copy that carries the original's group (cloned data): its edit takes none of the original's petals
	vdef::VesselDef e = d;
	for (vdef::Part &p : e.parts) if (p.id == cp[0]) p.extra["kit"]["petalOf"] = fa[0];
	REQUIRE (kit::SetShape (e, c, cp[0], fp, &err));
	CHECK (PetalsAt (e, fa[0]) == 2);
}

// [r19] (design 19, task 5.1) the airframe templates in the bin's "Airframe" group: a part type per part kind,
// the templates its sizes, tagged with their kind and (canopy, nacelle, wing, tail, canard, flap) "surface"
TEST_CASE ("[r19] the Airframe group offers the templates by part", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	struct G { const char *type, *shape, *title; std::vector<std::string> sizes; bool surface; };
	const G groups[] = {
		{ "fuselage", "loft", "Fuselage", { "dg_body", "orbiter_body", "slim_tube", "cargo_body" }, false },
		{ "nose", "loft", "Nose", { "dg_nose", "blunt_nose", "pointed_nose" }, false },
		{ "canopy", "loft", "Canopy", { "dg_canopy", "orbiter_canopy" }, true },
		{ "nacelle", "loft", "Nacelle", { "dg_nacelle", "oms_pod", "slim_pod" }, true },
		{ "wing", "panel", "Wing", { "dg_delta", "double_delta", "straight", "swept" }, true },
		{ "tail", "panel", "Tail", { "fin", "dg_tipfins", "vtail" }, true },
		{ "canard", "panel", "Canard", { "canard_delta", "canard_straight" }, true },
		{ "flap", "plate", "Flap", { "body_flap" }, true },
		{ "et", "revolution", "External tank", { "ext_tank" }, false },
		{ "srb", "revolution", "Solid booster", { "srb" }, false },
	};
	for (const G &g : groups) {
		INFO (g.type);
		const kit::Type *t = c.Find (std::string (kit::SHAPES_KIT) + "/" + g.type);
		REQUIRE (t);
		CHECK (kit::IsShapeType (*t));
		CHECK (kit::ShapeKind (*t) == g.shape);
		CHECK (t->category == "Airframe");
		CHECK (t->title == g.title);
		REQUIRE (t->sizes.size () == g.sizes.size ());
		for (size_t i = 0; i < g.sizes.size (); i++) {
			INFO (g.sizes[i]);
			CHECK (t->sizes[i].id == g.sizes[i]);
			std::string title;
			for (const auto &s : shapegen::Starters (g.shape)) if (s.first == g.sizes[i]) title = s.second;
			CHECK (!title.empty ());
			CHECK ((t->sizes[i].title == title || std::string (g.title) + ": " + t->sizes[i].title == title)); // (under its part: "DG lifting body")
			CHECK (t->sizes[i].title.find (':') == std::string::npos);
			nlohmann::ordered_json e = c.Entry (*t, g.sizes[i]);
			CHECK (e.value ("shape", std::string ()) == g.shape);
			CHECK (e.value ("part", std::string ()) == g.title);
			CHECK (e.value ("surface", false) == g.surface);
			CHECK (e.value ("picture", std::string ()) == std::string (g.shape) + "_" + g.sizes[i] + ".jpg");
		}
	}
	// the 17 starters stay under Shapes, one type per primitive
	size_t n = 0;
	for (const kit::Type &t : c.Types ()) if (t.category == "Shapes") { CHECK (kit::ShapeKind (t) == t.id); n += t.sizes.size (); }
	CHECK (n == 17);
	REQUIRE (c.Find ("Shapes/loft"));
	CHECK (c.Find ("Shapes/loft")->sizes.size () == 4);
	// a template placed: a shape part that remembers it
	vdef::VesselDef d;
	d.className = "AirframeTest";
	std::string err;
	kit::Attach root;
	REQUIRE (kit::AddPart (d, c, { "Shapes/fuselage", "dg_body", "", "" }, root, &err) == "fuselage");
	const vdef::Part *f = d.FindPart ("fuselage");
	REQUIRE (f);
	CHECK (kit::IsShapePart (d, "fuselage"));
	CHECK (f->extra["kit"]["shape"] == "loft");
	CHECK (f->extra["kit"]["starter"] == "dg_body");
	CHECK (f->extra["kit"]["params"].value ("liftingBody", false));
	CHECK (f->mesh.rfind ("gen/loft-", 0) == 0);
	// "Start again from" offers its part's templates (a plain starter: its primitive's)
	REQUIRE (kit::StarterType (c, "loft", "dg_body"));
	CHECK (kit::StarterType (c, "loft", "dg_body")->Key () == "Shapes/fuselage");
	CHECK (kit::StarterType (c, "loft", "tube")->Key () == "Shapes/loft");
	CHECK (kit::StarterType (c, "loft", "")->Key () == "Shapes/loft");
	CHECK (kit::StarterType (c, "panel", "fin")->Key () == "Shapes/tail");
	// the external tank comes with its tank inside (hydrogen), the solid booster with its motor
	vdef::VesselDef s;
	s.className = "AirframeStack";
	REQUIRE (kit::AddPart (s, c, { "Shapes/et", "ext_tank", "", "" }, root, &err) == "et");
	bool lh2 = false;
	for (const vdef::Tank &tk : s.tanks) if (tk.capacity > 1e5 && kit::TankKind (s, c, tk) == "hydrogen") lh2 = true; // (TankKind: a shape's inside tank holds its propellant)
	CHECK (lh2);
	vdef::VesselDef b;
	b.className = "AirframeBooster";
	REQUIRE (kit::AddPart (b, c, { "Shapes/srb", "srb", "", "" }, root, &err) == "srb");
	CHECK (!b.thrusters.empty ());
	std::vector<vdef::Finding> fd;
	for (vdef::VesselDef *x : { &d, &s, &b }) {
		fd.clear ();
		vdef::Validate (*x, fd);
		for (auto &q : fd) if (q.level == vdef::Finding::ERROR) FAIL_CHECK (x->className << ": " << vdef::ToString (q));
	}
}

// [r19] (task 5.1) Mirror by default: the wing and tail shapes, and the surface-tagged lofts (canopies, nacelles)
TEST_CASE ("[r19] canopies and nacelles default to Mirror off the centre plane", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	for (const char *ty : { "canopy", "nacelle", "wing", "tail", "canard", "panel" }) {
		INFO (ty);
		const kit::Type *t = c.Find (std::string (kit::SHAPES_KIT) + "/" + ty);
		REQUIRE (t);
		CHECK (kit::MirrorType (*t));
		CHECK (kit::MirrorsByDefault (*t, 1.5));
		CHECK_FALSE (kit::MirrorsByDefault (*t, 0.0));
	}
	for (const char *ty : { "fuselage", "nose", "flap", "et", "srb", "loft", "plate", "revolution" }) {
		INFO (ty);
		const kit::Type *t = c.Find (std::string (kit::SHAPES_KIT) + "/" + ty);
		REQUIRE (t);
		CHECK_FALSE (kit::MirrorType (*t));
		CHECK_FALSE (kit::MirrorsByDefault (*t, 1.5));
	}
}

// [r19] (task 5.1) a loft's mirror twin is its source's true mirror image: placed with Mirror (the twin a
// reflection), and made independent (a plain copy: an outline that is not its own mirror image made anew
// mirrored, its nodes too)
TEST_CASE ("[r19] a loft twin is the mirror image of its source, placed and made independent", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	auto world = [&](const vdef::VesselDef &x, const std::string &id) {
		std::vector<vdef::Vec3> out;
		const vdef::Part *p = x.FindPart (id);
		vdef::Placement pl = vdef::PlacementOf (x, *p);
		for (const auto &h : vdef::DataOf (x, *p).hulls) for (const vdef::Vec3 &q : h) out.push_back (pl.Apply (q));
		for (const vdef::Node &nd : vdef::DataOf (x, *p).nodes) out.push_back (pl.Apply (nd.pos));
		return out;
	};
	auto worst = [](const std::vector<vdef::Vec3> &got, const std::vector<vdef::Vec3> &want) {
		double w = 0;
		for (const auto &g : got) {
			double best = 1e30;
			for (const auto &m : want) best = std::min (best, std::hypot (g[0] - m[0], g[1] - m[1], g[2] - m[2]));
			w = std::max (w, best);
		}
		return w;
	};
	for (const char *starter : { "oms_pod", "dg_canopy" }) {
		INFO (starter);
		vdef::VesselDef d;
		d.className = "LoftTwin";
		std::string err;
		kit::Attach root;
		REQUIRE (kit::AddPart (d, c, { "Shapes/fuselage", "orbiter_body", "", "body" }, root, &err) == "body");
		// the nacelle off the centre plane, turned a little (yawed and rolled), Mirror
		kit::Attach at;
		at.mode = kit::Attach::FREE, at.parent = "body", at.pos = vdef::Vec3{ 2.4, 2.6, 1.0 }, at.rot = vdef::Vec3{ 4, 7, 12 };
		kit::NewPart np;
		np.type = std::string (kit::SHAPES_KIT) + "/" + (std::string (starter) == "oms_pod" ? "nacelle" : "canopy"), np.size = starter;
		std::vector<std::string> ids = kit::AddParts (d, c, np, at, 1, true, &err);
		INFO (err);
		REQUIRE (ids.size () == 2);
		const std::string src = ids[0], twin = ids[1];
		// a node of its own on its surface, off its centre plane (it must follow the mirror image too)
		REQUIRE (!kit::AddShapeNode (d, c, src, vdef::Vec3{ 0.6, 0.3, 2.0 }, vdef::Vec3{ 1, 0.2, 0 }, &err).empty ());
		std::vector<vdef::Vec3> mirrored = world (d, src);
		for (auto &q : mirrored) q[0] = -q[0];
		REQUIRE (!mirrored.empty ());
		// placed: the twin is the reflection
		CHECK (worst (world (d, twin), mirrored) < 1e-3);
		// made independent: a plain copy, every point still on the source's mirror image (within 1 mm)
		REQUIRE (kit::MakeIndependent (d, twin));
		kit::Rewire (d, c);
		const vdef::Part *t = d.FindPart (twin);
		REQUIRE (t);
		CHECK (t->mirrorOf.empty ());
		CHECK (kit::IsShapePart (d, twin));
		std::vector<vdef::Vec3> got = world (d, twin);
		REQUIRE (got.size () == mirrored.size ());
		CHECK (worst (got, mirrored) < 1e-3);
		CHECK (worst (mirrored, got) < 1e-3);
		std::vector<vdef::Finding> f;
		vdef::Validate (d, f);
		for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	}
}

// =======================================================================
// [r19] design 19, 6.3 and 11 (task 5.2): surface attach for shaped parts - a wing's root buried in its host
// (kit::RootExtension, as the panel's inset), a nacelle or canopy stuck where it is dropped, the cabin's camera,
// panel and crew

namespace {
	// a point's furthest excess over the planes of the nearest of convex hulls (<= 0: inside one of them)
	double OutsideHulls (const std::vector<convex::Polytope> &hulls, const Vec3 &q)
	{
		double best = 1e30;
		for (const convex::Polytope &P : hulls) {
			double o = -1e30;
			for (const convex::Face &f : P.f) o = std::max (o, dotp (f.n, Vector (q[0], q[1], q[2])) - f.d);
			best = std::min (best, o);
		}
		return best;
	}
	std::vector<convex::Polytope> HullsOf (const vdef::Part &p)
	{
		std::vector<convex::Polytope> out;
		for (const auto &h : p.hulls) {
			std::vector<Vector> pts;
			for (const Vec3 &q : h) pts.push_back (Vector (q[0], q[1], q[2]));
			convex::Polytope P;
			if (convex::Build (pts, P)) out.push_back (P);
		}
		return out;
	}
	// the DG body (dg_body) as the root, "body"; its chine half way along (where the DG's wing meets it)
	vdef::VesselDef DgBody (const kit::Catalogue &c, Vec3 &chine)
	{
		vdef::VesselDef d;
		d.className = "DgBody";
		std::string err;
		kit::Attach root;
		REQUIRE (kit::AddPart (d, c, { "Shapes/fuselage", "dg_body", "", "body" }, root, &err) == "body");
		chine = Vec3{ -1, 0, 7.0 };
		for (const auto &h : d.FindPart ("body")->hulls)
			for (const Vec3 &q : h) if (std::fabs (q[2] - 7.0) < 0.6 && q[0] > chine[0]) chine = Vec3{ q[0], q[1], 7.0 };
		return d;
	}
}

namespace {
	// [fix1] a surface panel's root points (its hull points at x = -inset) in its host's frame, and how far the worst
	// of them lies outside the host's hulls; the points no depth up to 2 m puts inside the host (looked for every
	// centimetre: off its ends, or where it is too thin) left out, as the design leaves them
	double RootExcess (const vdef::VesselDef &d, const std::string &id, int *count = nullptr)
	{
		const vdef::Part *w = d.FindPart (id);
		const vdef::Part &wd = vdef::DataOf (d, *w);
		const vdef::Part *host = d.FindPart (w->parent);
		std::vector<convex::Polytope> hulls = HullsOf (vdef::DataOf (d, *host));
		const double inset = wd.extra["kit"]["params"].value ("inset", 0.0);
		vdef::Placement Pw = vdef::PlacementOf (d, *w), Ph = vdef::PlacementOf (d, *host);
		double worst = -1e30;
		int n = 0;
		for (const auto &h : wd.hulls)
			for (const Vec3 &q : h)
				if (std::fabs (q[0] + inset) < 1e-6) {
					bool can = false;
					for (int k = 0; k <= 200 && !can; k++) can = OutsideHulls (hulls, Ph.Unapply (Pw.Apply (Vec3{ -0.01 * k, q[1], q[2] }))) <= 1e-3;
					if (!can) continue;
					n++;
					worst = std::max (worst, OutsideHulls (hulls, Ph.Unapply (Pw.Apply (q))));
				}
		if (count) *count = n;
		return worst;
	}
	double InsetOf (const vdef::VesselDef &d, const std::string &id) { return vdef::DataOf (d, *d.FindPart (id)).extra["kit"]["params"].value ("inset", -1.0); }
}

TEST_CASE ("[r19] a wing dropped on the DG body has its root inside the hull", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	Vec3 chine;
	vdef::VesselDef d = DgBody (c, chine);
	std::string err;
	kit::Attach at;
	at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = chine, at.normal = Vec3{ 1, 0, 0 };
	std::vector<std::string> ids = kit::AddParts (d, c, { "Shapes/wing", "dg_delta", "", "" }, at, 1, true, &err);
	INFO (err);
	REQUIRE (ids.size () == 2);
	const vdef::Part *body = d.FindPart ("body");
	std::vector<convex::Polytope> host = HullsOf (*body);
	REQUIRE (host.size () == body->hulls.size ());
	vdef::Placement Ph = vdef::PlacementOf (d, *body);
	const double ext = kit::RootExtension (d, ids[0]);
	CHECK (ext > 0);
	CHECK (ext <= 2.0);
	for (const std::string &id : ids) {
		INFO (id);
		const vdef::Part *w = d.FindPart (id);
		REQUIRE (w);
		const vdef::Part &wd = vdef::DataOf (d, *w);
		// the extension is the panel's inset (the source's: a mirror twin is its image)
		double inset = wd.extra["kit"]["params"].value ("inset", -1.0);
		CHECK_THAT (inset, WithinAbs (ext, 1e-4));
		CHECK_THAT (kit::RootExtension (d, id), WithinAbs (ext, 2e-3));
		// every point of the root chord (the wing's hull points at the root's end, x = -inset) inside a host hull
		vdef::Placement Pw = vdef::PlacementOf (d, *w);
		int n = 0;
		double worst = -1e30;
		for (const auto &h : wd.hulls)
			for (const Vec3 &q : h)
				if (std::fabs (q[0] + inset) < 1e-6) { n++; worst = std::max (worst, OutsideHulls (host, Ph.Unapply (Pw.Apply (q)))); }
		CHECK (n >= 8);
		CHECK (worst <= 1e-3);
	}
	// the default inset (0.15 m) would leave the root out of the hull: the extension is needed
	CHECK (ext > 0.15);
	// [fix1] still its template (Start again from offers the Airframe wing's templates)
	CHECK (vdef::DataOf (d, *d.FindPart (ids[0])).extra["kit"].value ("starter", std::string ()) == "dg_delta");
	REQUIRE (kit::StarterType (c, "panel", "dg_delta"));
	CHECK (kit::StarterType (c, "panel", vdef::DataOf (d, *d.FindPart (ids[0])).extra["kit"].value ("starter", std::string ()))->Key () == "Shapes/wing");
	// with its wings the ship rests level on its belly (a fuselage alone stands on its tail, as a rocket)
	const vdef::TouchdownSet *base = nullptr;
	for (const auto &s : d.gear.sets) if (s.id == "base") base = &s;
	REQUIRE (base);
	REQUIRE (base->points.size () == 3);
	for (const auto &p : base->points) CHECK_THAT (p.pos[1], WithinAbs (base->points[0].pos[1], 1e-6));
	CHECK (base->points[0].pos[2] > base->points[1].pos[2] + 5);
	CHECK (base->points[1].pos[0] < 0);
	CHECK (base->points[2].pos[0] > 0);
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
}

TEST_CASE ("[r19] a nacelle or canopy dropped on a hull sticks there, along the host's axis", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	struct K { const char *type, *size; Vec3 pos, normal; };
	Vec3 chine;
	vdef::VesselDef base = DgBody (c, chine);
	const K cases[] = {
		{ "Shapes/nacelle", "dg_nacelle", Vec3{ chine[0], chine[1], 3.0 }, Vec3{ 1, 0, 0 } },  // (on the side)
		{ "Shapes/canopy", "dg_canopy", Vec3{ 0, 1.8, 11.0 }, Vec3{ 0, 1, 0 } },              // (on top)
	};
	for (const K &k : cases) {
		INFO (k.size);
		vdef::VesselDef d = base;
		std::string err;
		kit::Attach at;
		at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = k.pos, at.normal = k.normal;
		std::string id = kit::AddPart (d, c, { k.type, k.size, "", "" }, at, &err);
		INFO (err);
		REQUIRE (!id.empty ());
		const vdef::Part *p = d.FindPart (id);
		REQUIRE (p->attachExtra.contains ("surface"));
		vdef::Placement P = vdef::PlacementOf (d, *p);
		// along the host's axis (its +z the ship's +z), its base (the skin's lowest point half way along) on the
		// spot it was dropped, its underside facing the hull
		Vec3 z = P.ApplyDir (Vec3{ 0, 0, 1 }), down = P.ApplyDir (Vec3{ 0, -1, 0 });
		CHECK_THAT (z[2], WithinAbs (1.0, 1e-6));
		CHECK_THAT (down[0] * k.normal[0] + down[1] * k.normal[1] + down[2] * k.normal[2], WithinAbs (-1.0, 1e-6));
		double ylo = 1e30, zlo = 1e30, zhi = -1e30;
		for (const auto &h : p->hulls) for (const Vec3 &q : h) ylo = std::min (ylo, q[1]), zlo = std::min (zlo, q[2]), zhi = std::max (zhi, q[2]);
		Vec3 b = P.Apply (Vec3{ 0, ylo, 0.5 * (zlo + zhi) });
		CHECK (std::hypot (b[0] - k.pos[0], b[1] - k.pos[1], b[2] - k.pos[2]) < 1e-3);
		// moved again (a rewire, a resize): it stays there
		kit::Rewire (d, c);
		vdef::Placement P2 = vdef::PlacementOf (d, *d.FindPart (id));
		Vec3 b2 = P2.Apply (Vec3{ 0, ylo, 0.5 * (zlo + zhi) });
		CHECK (std::hypot (b2[0] - k.pos[0], b2[1] - k.pos[1], b2[2] - k.pos[2]) < 1e-3);
		// its own nodes are not mounts for others: a nacelle's open end is for an engine
		for (const kit::FreeNode &fn : kit::FreeNodes (d, c)) if (fn.part == id) CHECK (fn.kind != "mount");
	}
}

TEST_CASE ("[r19] a cabin makes a camera and a default panel", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	Vec3 chine;
	vdef::VesselDef d = DgBody (c, chine);
	const vdef::Part *b = d.FindPart ("body");
	const json pr = b->extra["kit"]["params"];
	REQUIRE (pr.contains ("cabin"));
	const double z0 = pr["cabin"]["from"].get<double> (), z1 = pr["cabin"]["to"].get<double> ();
	// the camera: at the cabin's forward third (the middle of it), on the centre line, at 60 % of the body's
	// height there, looking forward
	REQUIRE (d.cockpit.cameraPos);
	CHECK (d.cockpit.cameraPart == "body");
	const Vec3 cp = *d.cockpit.cameraPos;
	const double zc = z1 - (z1 - z0) / 6;
	CHECK_THAT (cp[0], WithinAbs (0, 1e-6));
	CHECK_THAT (cp[2], WithinAbs (zc, 1e-3));
	json sec;
	REQUIRE (shapegen::LoftSectionAt (pr, zc, sec));
	json pts = sec;
	if (!sec.contains ("points")) REQUIRE (shapegen::SectionToPoints (sec, 16, pts));
	double ylo = 1e30, yhi = -1e30;
	for (const auto &q : shapegen::Outline (pts, pr.value ("mirror", true), 256)) ylo = std::min (ylo, q[1]), yhi = std::max (yhi, q[1]);
	REQUIRE (yhi > ylo);
	CHECK_THAT (cp[1], WithinAbs (ylo + 0.6 * (yhi - ylo), 0.02));
	REQUIRE (d.cockpit.cameraDir);
	CHECK_THAT ((*d.cockpit.cameraDir)[2], WithinAbs (1.0, 1e-9));
	// the default panel, as a pod makes it: the stock kit's layout, under the pilot's view
	REQUIRE (d.cockpit.extra.contains ("panels"));
	REQUIRE (d.cockpit.extra["panels"].size () == 1);
	CHECK (d.cockpit.extra["panels"][0]["from"] == "body");
	CHECK (d.cockpit.extra["panels"][0]["below"] == "pilot");
	CHECK (d.cockpit.extra["panels"][0]["widgets"].size () > 10);
	// the crew: a cabin is the crew's place (the guide's first step done)
	std::string err;
	kit::Attach fr;
	fr.mode = kit::Attach::FREE, fr.parent = "body", fr.pos = Vec3{ 0, 0, -3 };
	REQUIRE (kit::AddPart (d, c, { "Stock/tank", "", "", "" }, fr, &err) == "tank");
	guide::Facts gf;
	CHECK (StepOf (guide::Steps (d, &c, gf), "crew").done);
	std::vector<vdef::Finding> f;
	vdef::Validate (d, f);
	for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	// a fuselage with no cabin: neither
	vdef::VesselDef t;
	t.className = "Tube";
	kit::Attach root;
	REQUIRE (kit::AddPart (t, c, { "Shapes/fuselage", "slim_tube", "", "tube" }, root, &err) == "tube");
	CHECK_FALSE (t.cockpit.cameraPos);
	CHECK_FALSE (t.cockpit.extra.contains ("panels"));
}

// [r19] (task 5.2, review of 5.1) the bin shows a body of revolution's widest diameter (the external tank's 8.4 m,
// not its aft dome's flat)
TEST_CASE ("[r19] a body of revolution's tile shows its widest diameter", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	REQUIRE (c.Find ("Shapes/et"));
	CHECK_THAT (c.Find ("Shapes/et")->sizes.front ().diameter, WithinAbs (8.4, 0.01));
	REQUIRE (c.Find ("Shapes/srb"));
	CHECK_THAT (c.Find ("Shapes/srb")->sizes.front ().diameter, WithinAbs (5.1, 0.01));
}

// [r19] (task 5.2, review of 5.1) a twin whose source's shape cannot be made again is not made independent
// (no wrong-handed copy left in its place)
TEST_CASE ("[r19] a twin whose mirror image cannot be made stays a twin", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	for (const char *ty : { "wing", "nacelle" }) {
		INFO (ty);
		vdef::VesselDef d;
		d.className = "BadTwin";
		std::string err;
		kit::Attach root;
		REQUIRE (kit::AddPart (d, c, { "Shapes/fuselage", "orbiter_body", "", "body" }, root, &err) == "body");
		kit::Attach at;
		at.mode = kit::Attach::FREE, at.parent = "body", at.pos = Vec3{ 2.4, 0.5, 6.0 };
		kit::NewPart np{ std::string ("Shapes/") + ty, std::string (ty) == "wing" ? "dg_delta" : "oms_pod", "", "" };
		std::vector<std::string> ids = kit::AddParts (d, c, np, at, 1, true, &err);
		REQUIRE (ids.size () == 2);
		// the source's parameters spoiled by hand (a thickness, a span the generators refuse)
		for (vdef::Part &p : d.parts)
			if (p.id == ids[0]) {
				json &pp = p.extra["kit"]["params"];
				if (std::string (ty) == "wing") pp["thickness"] = 5.0; else pp["sections"][0]["at"] = 1e6;
			}
		const std::string before = vdef::ToJson (d).dump ();
		CHECK_FALSE (kit::MakeIndependent (d, ids[1]));
		CHECK (vdef::ToJson (d).dump () == before);
		CHECK (d.FindPart (ids[1])->mirrorOf == ids[0]);
	}
}

// [r19] (task 5.2 fix round 1) the root stays buried: after a slide over the host's skin, a reshape of the wing or of
// its host; an inset typed by hand is kept; a host thinner than the inset's reach (a wing on a slim tube, a fin on a wing)
TEST_CASE ("[r19] a wing's root stays buried when it slides or is reshaped", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	Vec3 chine;
	vdef::VesselDef d = DgBody (c, chine);
	std::string err;
	kit::Attach at;
	at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = chine, at.normal = Vec3{ 1, 0, 0 };
	std::vector<std::string> ids = kit::AddParts (d, c, { "Shapes/wing", "dg_delta", "", "" }, at, 1, true, &err);
	INFO (err);
	REQUIRE (ids.size () == 2);
	const std::string w = ids[0];
	const double i0 = InsetOf (d, w);
	int n = 0;
	CHECK (RootExcess (d, w, &n) <= 1e-3);
	CHECK (n >= 8);
	// slid 3 m forward over the skin (the body narrows towards the nose): buried again, the starter kept
	Vec3 sp = chine;
	sp[2] += 3.0;
	REQUIRE (kit::MoveOnSurface (d, c, w, sp, &err));
	CHECK (std::fabs (InsetOf (d, w) - i0) > 1e-3);
	CHECK_THAT (InsetOf (d, w), WithinAbs (kit::RootExtension (d, w), 2e-3));
	CHECK (RootExcess (d, w, &n) <= 1e-3);
	CHECK (n >= 8);
	CHECK (vdef::DataOf (d, *d.FindPart (w)).extra["kit"].value ("starter", std::string ()) == "dg_delta");
	for (const std::string &id : ids) CHECK (RootExcess (d, id) <= 1e-3);
	// the wing reshaped (a thicker root, the inset as it was): buried again
	json pp = vdef::DataOf (d, *d.FindPart (w)).extra["kit"]["params"];
	const double i1 = InsetOf (d, w);
	pp["thickness"] = 0.09;
	REQUIRE (kit::SetShape (d, c, w, pp, &err));
	CHECK (std::fabs (InsetOf (d, w) - i1) > 1e-3);
	CHECK_THAT (InsetOf (d, w), WithinAbs (kit::RootExtension (d, w), 2e-3));
	CHECK (RootExcess (d, w) <= 1e-3);
	// its host reshaped (the body 10 % slimmer): the wing's root buried in it again
	json bp = vdef::DataOf (d, *d.FindPart ("body")).extra["kit"]["params"];
	for (json &sec : bp["sections"]) for (json &q : sec["points"]) q["x"] = q["x"].get<double> () * 0.9;
	const double i2 = InsetOf (d, w);
	REQUIRE (kit::SetShape (d, c, "body", bp, &err));
	CHECK (std::fabs (InsetOf (d, w) - i2) > 1e-3);
	CHECK (RootExcess (d, w) <= 1e-3);
	// moved 2 m forward by the gizmo's arrow (a rigid move: kit::MovePart): buried again
	const double i3 = InsetOf (d, w);
	REQUIRE (kit::MovePart (d, c, w, vdef::Mat3{ 1, 0, 0, 0, 1, 0, 0, 0, 1 }, Vec3{ 0, 0, 0 }, Vec3{ 0, 0, -2.0 }, &err));
	CHECK (std::fabs (InsetOf (d, w) - i3) > 1e-3);
	CHECK_THAT (InsetOf (d, w), WithinAbs (kit::RootExtension (d, w), 2e-3));
	CHECK (RootExcess (d, w) <= 1e-3);
	// an inset typed by hand ("Sunk into the hull": kit::SetInsetByHand) is the author's: kept through a slide
	pp = vdef::DataOf (d, *d.FindPart (w)).extra["kit"]["params"];
	pp["inset"] = 0.3;
	REQUIRE (kit::SetInsetByHand (d, w, true));
	REQUIRE (kit::SetShape (d, c, w, pp, &err));
	CHECK_THAT (InsetOf (d, w), WithinAbs (0.3, 1e-6));
	sp[2] -= 1.0;
	REQUIRE (kit::MoveOnSurface (d, c, w, sp, &err));
	CHECK_THAT (InsetOf (d, w), WithinAbs (0.3, 1e-6));
	// the flag taken off (Start again from): the kit's root again
	REQUIRE (kit::SetInsetByHand (d, w, false));
	REQUIRE (kit::SetShape (d, c, w, shapegen::Starter ("panel", "dg_delta"), &err));
	CHECK_THAT (InsetOf (d, w), WithinAbs (kit::RootExtension (d, w), 2e-3));
	CHECK (RootExcess (d, w) <= 1e-3);
}

// [r19] (task 5.2 fix round 2) an inset is the author's only when typed: an edit sent to every copy of a radial set (the
// first copy's parameters) or a loop over parameters read once (Balance it for me) buries each root again, flags none;
// a fin pair dropped on the wing's mirror twin is buried again when the wing is reshaped
TEST_CASE ("[r19] a root stays buried through set edits, stale parameters and a twin host", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	auto flagged = [](const vdef::VesselDef &x, const std::string &id) { return vdef::DataOf (x, *x.FindPart (id)).extra["kit"].value ("insetByHand", false); };
	Vec3 chine;
	std::string err;
	{
		// three V tails round the DG body (x3), one edit with the first copy's parameters (Shape mode's Apply)
		vdef::VesselDef d = DgBody (c, chine);
		double ytop = -1e30;
		for (const auto &h : d.FindPart ("body")->hulls) for (const Vec3 &q : h) if (std::fabs (q[2] - 2.0) < 0.6) ytop = std::max (ytop, q[1]);
		REQUIRE (ytop > -1e29);
		kit::Attach at;
		at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = Vec3{ 0, ytop, 2.0 }, at.normal = Vec3{ 0, 1, 0 };
		std::vector<std::string> ids = kit::AddParts (d, c, { "Shapes/tail", "vtail", "", "" }, at, 3, false, &err);
		INFO (err);
		REQUIRE (ids.size () == 3);
		json p0 = vdef::DataOf (d, *d.FindPart (ids[0])).extra["kit"]["params"];
		p0["thickness"] = p0.value ("thickness", 0.1) * 1.3;
		REQUIRE (kit::ForSymmetry (d, ids[0], [&](const std::string &id, std::string &e) { return kit::SetShape (d, c, id, p0, &e); }, &err));
		for (const std::string &id : ids) {
			INFO (id);
			CHECK_FALSE (flagged (d, id));
			CHECK_THAT (InsetOf (d, id), WithinAbs (kit::RootExtension (d, id), 2e-3));
		}
	}
	{
		// parameters read once and scaled in a loop (Balance it for me's bigger tail)
		vdef::VesselDef d = DgBody (c, chine);
		kit::Attach at;
		at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = chine, at.normal = Vec3{ 1, 0, 0 };
		std::string w = kit::AddPart (d, c, { "Shapes/wing", "dg_delta", "", "" }, at, &err);
		REQUIRE (!w.empty ());
		const json k = vdef::DataOf (d, *d.FindPart (w)).extra["kit"];
		for (double s : { 1.1, 1.2 }) {
			INFO (s);
			json p = k["params"];
			p["rootChord"] = p["rootChord"].get<double> () * s;
			for (json &q : p["panels"]) { q["span"] = q["span"].get<double> () * s; q["tipChord"] = q["tipChord"].get<double> () * s; }
			REQUIRE (kit::SetShape (d, c, w, p, &err));
			CHECK_FALSE (flagged (d, w));
			CHECK_THAT (InsetOf (d, w), WithinAbs (kit::RootExtension (d, w), 2e-3));
		}
	}
	{
		// a tip-fin pair dropped with Mirror on the wing's mirror twin; the wing then made thinner
		vdef::VesselDef d = DgBody (c, chine);
		kit::Attach at;
		at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = chine, at.normal = Vec3{ 1, 0, 0 };
		std::vector<std::string> wings = kit::AddParts (d, c, { "Shapes/wing", "dg_delta", "", "" }, at, 1, true, &err);
		REQUIRE (wings.size () == 2);
		const std::string twin = wings[1];
		REQUIRE (d.FindPart (twin)->mirrorOf == wings[0]);
		shapegen::Result wr;
		REQUIRE (shapegen::Generate ("panel", vdef::DataOf (d, *d.FindPart (twin)).extra["kit"]["params"], wr));
		double xs = 1e30;
		for (const auto &gr : wr.mesh.groups) for (const auto &v : gr.vtx) if (std::fabs (v.p[0] - 3.0) < std::fabs (xs - 3.0)) xs = v.p[0];
		double ytop = -1e30, zlo = 1e30, zhi = -1e30;
		for (const auto &gr : wr.mesh.groups) for (const auto &v : gr.vtx) if (std::fabs (v.p[0] - xs) < 1e-6) ytop = std::max (ytop, v.p[1]), zlo = std::min (zlo, v.p[2]), zhi = std::max (zhi, v.p[2]);
		kit::Attach af;
		af.mode = kit::Attach::SURFACE, af.parent = twin, af.pos = Vec3{ xs, ytop, 0.5 * (zlo + zhi) }, af.normal = Vec3{ 0, 1, 0 };
		std::vector<std::string> fins = kit::AddParts (d, c, { "Shapes/tail", "dg_tipfins", "", "" }, af, 1, true, &err);
		INFO (err);
		REQUIRE (fins.size () == 2);
		CHECK (d.FindPart (fins[0])->parent == twin);
		const double f0 = InsetOf (d, fins[0]);
		json wp = vdef::DataOf (d, *d.FindPart (wings[0])).extra["kit"]["params"];
		wp["thickness"] = 0.04;
		REQUIRE (kit::SetShape (d, c, wings[0], wp, &err));
		CHECK (std::fabs (InsetOf (d, fins[0]) - f0) > 1e-3);
		CHECK_THAT (InsetOf (d, fins[0]), WithinAbs (kit::RootExtension (d, fins[0]), 2e-3));
	}
}

TEST_CASE ("[r19] a root is buried in a host thinner than the inset's reach", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	std::string err;
	// a wing on a slim tube (2.0 m across: 2 m inward the root comes out the far side)
	vdef::VesselDef d;
	d.className = "ThinHost";
	kit::Attach root;
	REQUIRE (kit::AddPart (d, c, { "Shapes/fuselage", "slim_tube", "", "tube" }, root, &err) == "tube");
	double xr = 0;
	for (const auto &h : d.FindPart ("tube")->hulls) for (const Vec3 &q : h) if (std::fabs (q[2] - 4.0) < 0.6) xr = std::max (xr, q[0]);
	kit::Attach at;
	at.mode = kit::Attach::SURFACE, at.parent = "tube", at.pos = Vec3{ xr, 0, 4.0 }, at.normal = Vec3{ 1, 0, 0 };
	std::string wid = kit::AddPart (d, c, { "Shapes/wing", "straight", "", "" }, at, &err);
	INFO (err);
	REQUIRE (!wid.empty ());
	CHECK (kit::RootExtension (d, wid) >= 0);
	CHECK_THAT (InsetOf (d, wid), WithinAbs (kit::RootExtension (d, wid), 2e-3));
	int n = 0;
	CHECK (RootExcess (d, wid, &n) <= 1e-3);
	CHECK (n >= 8);
	// the DG's tip fin on the DG wing (about 0.3 m deep there): a root extension found
	Vec3 chine;
	vdef::VesselDef g = DgBody (c, chine);
	kit::Attach aw;
	aw.mode = kit::Attach::SURFACE, aw.parent = "body", aw.pos = chine, aw.normal = Vec3{ 1, 0, 0 };
	std::string wing = kit::AddPart (g, c, { "Shapes/wing", "dg_delta", "", "" }, aw, &err);
	REQUIRE (!wing.empty ());
	const vdef::Part &wd = vdef::DataOf (g, *g.FindPart (wing));
	shapegen::Result wr;
	REQUIRE (shapegen::Generate ("panel", wd.extra["kit"]["params"], wr));
	double xs = 1e30; // (the span station nearest 3 m: the wing's section there)
	for (const auto &gr : wr.mesh.groups) for (const auto &v : gr.vtx) if (std::fabs (v.p[0] - 3.0) < std::fabs (xs - 3.0)) xs = v.p[0];
	double ytop = -1e30, zlo = 1e30, zhi = -1e30;
	for (const auto &gr : wr.mesh.groups) for (const auto &v : gr.vtx) if (std::fabs (v.p[0] - xs) < 1e-6) ytop = std::max (ytop, v.p[1]), zlo = std::min (zlo, v.p[2]), zhi = std::max (zhi, v.p[2]);
	REQUIRE (ytop > -1e29);
	kit::Attach af;
	af.mode = kit::Attach::SURFACE, af.parent = wing, af.pos = Vec3{ xs, ytop, 0.5 * (zlo + zhi) }, af.normal = Vec3{ 0, 1, 0 };
	std::string fin = kit::AddPart (g, c, { "Shapes/tail", "dg_tipfins", "", "" }, af, &err);
	INFO (err);
	REQUIRE (!fin.empty ());
	const double fe = kit::RootExtension (g, fin);
	CHECK (fe >= 0);
	CHECK (fe < 0.5);
	CHECK_THAT (InsetOf (g, fin), WithinAbs (fe, 2e-3));
}

// [r19] (task 5.3, carried from 5.2's reviews) a pair dropped with Mirror on a part that has a mirror twin (the DG's tip
// fins on a wing of a mirrored pair): the twin hangs on the host's twin, where it is, and its root is buried there
TEST_CASE ("[r19] a mirrored pair on a mirrored host hangs its twin on the host's twin", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	for (int onTwin = 0; onTwin < 2; onTwin++) {
		INFO ((onTwin ? "dropped on the wing's twin" : "dropped on the wing"));
		Vec3 chine;
		vdef::VesselDef d = DgBody (c, chine);
		std::string err;
		kit::Attach at;
		at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = chine, at.normal = Vec3{ 1, 0, 0 };
		std::vector<std::string> wings = kit::AddParts (d, c, { "Shapes/wing", "dg_delta", "", "" }, at, 1, true, &err);
		REQUIRE (wings.size () == 2);
		const std::string host = wings[onTwin], other = wings[1 - onTwin];
		// the wing's top near its tip (its frame; the twin's frame is the source's, mirrored)
		shapegen::Result wr;
		REQUIRE (shapegen::Generate ("panel", vdef::DataOf (d, *d.FindPart (host)).extra["kit"]["params"], wr));
		double xs = 1e30;
		for (const auto &gr : wr.mesh.groups) for (const auto &v : gr.vtx) if (std::fabs (v.p[0] - 6.3) < std::fabs (xs - 6.3)) xs = v.p[0];
		double ytop = -1e30, zlo = 1e30, zhi = -1e30;
		for (const auto &gr : wr.mesh.groups) for (const auto &v : gr.vtx) if (std::fabs (v.p[0] - xs) < 1e-6) ytop = std::max (ytop, v.p[1]), zlo = std::min (zlo, v.p[2]), zhi = std::max (zhi, v.p[2]);
		kit::Attach af;
		af.mode = kit::Attach::SURFACE, af.parent = host, af.pos = Vec3{ xs, ytop, 0.5 * (zlo + zhi) }, af.normal = Vec3{ 0, 1, 0 };
		std::vector<std::string> fins = kit::AddParts (d, c, { "Shapes/tail", "dg_tipfins", "", "" }, af, 1, true, &err);
		INFO (err);
		REQUIRE (fins.size () == 2);
		CHECK (d.FindPart (fins[0])->parent == host);
		CHECK (d.FindPart (fins[1])->parent == other);
		// each root buried in its own wing (the twin's extension its source's, mirrored)
		const double e0 = kit::RootExtension (d, fins[0]), e1 = kit::RootExtension (d, fins[1]);
		CHECK (e0 >= 0);
		CHECK_THAT (e1, WithinAbs (e0, 2e-3));
		CHECK (RootExcess (d, fins[1]) <= 1e-3);
		// the twin is the source's mirror image, across the centre plane
		vdef::Placement P0 = vdef::PlacementOf (d, *d.FindPart (fins[0])), P1 = vdef::PlacementOf (d, *d.FindPart (fins[1]));
		CHECK_THAT (P1.pos[0], WithinAbs (-P0.pos[0], 1e-6));
		// removing the wing takes its own fin; the other wing keeps its own
		std::vector<std::string> gone = kit::RemovePart (d, c, other);
		CHECK (std::find (gone.begin (), gone.end (), fins[1]) != gone.end ());
	}
}

// [r19] (task 5.3) a tech level's propellant densities (design 19, 9: "it sets defaults only: ... propellant densities"):
// tech.json "densities" on Real and Future, the kit's where a level gives none; Legacy always the kit's
TEST_CASE ("[r19] a level's densities: tech.json's on Future, the kit's on Legacy", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	const json *fut = tech::Profile (tech::FUTURE);
	REQUIRE (fut);
	REQUIRE (fut->contains ("densities"));
	const double kitFusion = c.Density ("Stock", "fusion"), futFusion = (*fut)["densities"]["fusion"].get<double> ();
	CHECK (futFusion != kitFusion);
	CHECK (tech::Density (tech::FUTURE, c, "Stock", "fusion") == futFusion);
	CHECK (tech::Density (tech::LEGACY, c, "Stock", "fusion") == kitFusion);
	// a propellant the level does not name: the kit's (Real's are the kit's physical ones)
	for (const char *p : { "hydrogen", "kerosene", "attitude" }) {
		INFO (p);
		if (!(*fut)["densities"].contains (p)) CHECK (tech::Density (tech::FUTURE, c, "Stock", p) == c.Density ("Stock", p));
		CHECK (tech::Density (tech::REAL, c, "Stock", p) == c.Density ("Stock", p));
		CHECK (tech::Density (tech::LEGACY, c, "Stock", p) == c.Density ("Stock", p));
	}
	// a shape's fusion tank: Legacy holds volume x fill x the kit's density (as before), Future the level's
	auto ship = [&](tech::Level lvl) {
		vdef::VesselDef d;
		d.className = "DensityTest";
		std::string err;
		kit::Attach a;
		REQUIRE (kit::AddPart (d, c, { "Shapes/loft", "tube", "", "hull" }, a, &err) == "hull");
		REQUIRE (kit::SetShapeTank (d, c, "hull", json{ { "from", 0.5 }, { "to", 5.0 }, { "propellant", "fusion" } }, &err));
		tech::Set (d, lvl);
		kit::Rewire (d, c);
		return d;
	};
	const vdef::VesselDef leg = ship (tech::LEGACY), fu = ship (tech::FUTURE);
	const json k = leg.FindPart ("hull")->extra["kit"];
	const double vol = kit::ShapeVolumeBetween ("loft", k["params"], 0.5, 5.0);
	REQUIRE (vol > 0);
	const vdef::Tank *lt = TankFrom (leg, "hull"), *ft = TankFrom (fu, "hull");
	REQUIRE (lt);
	REQUIRE (ft);
	CHECK_THAT (lt->capacity, WithinAbs (std::round (vol * 0.85 * kitFusion), 1.0));
	CHECK_THAT (kit::ShapeTankMass (leg, c, "hull"), WithinAbs (std::round (vol * 0.85 * kitFusion), 1.0));
	CHECK_THAT (ft->capacity, WithinAbs (std::round (vol * 0.85 * futFusion), 1.0));
}

// [r19] (task 5.3, ruling A) a low-aspect panel's lift acts further aft on Real and Future: from a quarter of its
// mean chord (an ordinary wing) toward half of it (a slender delta), smoothly in the pair's aspect ratio
TEST_CASE ("[r19] a low-aspect wing's lift acts further aft on Real and Future", "[r19]")
{
	// the blend's ends, and between them a smooth fall
	CHECK (partsaero::CpShare (0.5) == 0.5);
	CHECK (partsaero::CpShare (1.0) == 0.5);
	CHECK (partsaero::CpShare (3.0) == 0.25);
	CHECK (partsaero::CpShare (8.0) == 0.25);
	CHECK_THAT (partsaero::CpShare (2.0), WithinAbs (0.375, 1e-12));
	double last = 1;
	for (double A = 0.5; A <= 4.0; A += 0.05) { CHECK (partsaero::CpShare (A) <= last + 1e-12); last = partsaero::CpShare (A); }
	// (no step at the ends)
	CHECK_THAT (partsaero::CpShare (1.001), WithinAbs (0.5, 1e-5));
	CHECK_THAT (partsaero::CpShare (2.999), WithinAbs (0.25, 1e-5));
	// the DG wing pair (aspect 1.5): on Future its airfoil at that share of its mean chord; on Legacy at a quarter
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	REQUIRE (tech::Load (SOURCE_DIR));
	for (tech::Level lvl : { tech::LEGACY, tech::FUTURE, tech::REAL }) {
		INFO (tech::Name (lvl));
		Vec3 chine;
		vdef::VesselDef d = DgBody (c, chine);
		tech::Set (d, lvl);
		std::string err;
		kit::Attach at;
		at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = chine, at.normal = Vec3{ 1, 0, 0 };
		std::vector<std::string> wings = kit::AddParts (d, c, { "Shapes/wing", "dg_delta", "", "" }, at, 1, true, &err);
		REQUIRE (wings.size () == 2);
		shapegen::Result r;
		REQUIRE (shapegen::Generate ("panel", vdef::DataOf (d, *d.FindPart (wings[0])).extra["kit"]["params"], r));
		const double A = 2 * r.planform->aspect;
		CHECK (A < 2);
		const double share = lvl == tech::LEGACY ? 0.25 : partsaero::CpShare (A);
		for (const vdef::Airfoil &a : d.aero.airfoils) {
			if (a.id != wings[0]) continue;
			CHECK_THAT (a.ref[2], WithinAbs (r.planform->cp[2] - (share - 0.25) * r.planform->mac, 1e-3));
			CHECK_THAT (a.ref[0], WithinAbs (r.planform->cp[0], 1e-3));
		}
	}
}

// [r19] (task 5.3, ruling B) a cabin carries its fittings (crew, avionics, life support) on Real and Future: its volume x
// the level's kg per cubic metre, at the cabin; a calculated number, pinned when typed; none when a kit part (a pod) is
// the crew's place, and none on Legacy
TEST_CASE ("[r19] a cabin carries its fittings on Real and Future", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	REQUIRE (tech::Load (SOURCE_DIR));
	Vec3 chine;
	const vdef::VesselDef leg = DgBody (c, chine);
	const json k = leg.FindPart ("body")->extra["kit"];
	const json &cab = k["params"]["cabin"];
	const double vol = kit::ShapeVolumeBetween ("loft", k["params"], cab["from"].get<double> (), cab["to"].get<double> ());
	REQUIRE (vol > 0);
	const double gen = kit::ShapeEntryOf (k)["mass"].get<double> ();
	// Legacy: the generator's mass, no fittings
	CHECK (leg.FindPart ("body")->mass == gen);
	CHECK (calc::CrewCabin (leg, c).empty ());
	CHECK_FALSE (leg.FindPart ("body")->extra["kit"].contains ("fittings"));
	for (tech::Level lvl : { tech::FUTURE, tech::REAL }) {
		INFO (tech::Name (lvl));
		vdef::VesselDef d = leg;
		REQUIRE (calc::SetLevel (d, c, lvl));
		const json *pr = tech::Profile (lvl);
		REQUIRE (pr->contains ("cabin"));
		const double perM3 = (*pr)["cabin"]["fittingsPerM3"].get<double> ();
		const double F = std::round (vol * perM3 * 10) / 10;
		CHECK (calc::CrewCabin (d, c) == "body");
		const vdef::Part &b = *d.FindPart ("body");
		const double structure = std::round (gen * tech::Areal (lvl, "light") / tech::Areal (tech::LEGACY, "light") * 10) / 10;
		CHECK_THAT (b.extra["kit"]["fittings"].get<double> (), WithinAbs (F, 0.05));
		CHECK_THAT (b.mass, WithinAbs (structure + F, 0.15));
		bool listed = false;
		for (const calc::Value &v : calc::Values (d, c)) if (v.path == "parts/body" && v.field == "fittings") { listed = true; CHECK_THAT (v.value, WithinAbs (F, 0.05)); CHECK_FALSE (v.pinned); }
		CHECK (listed);
		CHECK (calc::IsCalculated (d, c, "parts/body", "fittings"));
		// at the cabin: the part's centre of gravity moves forward, toward the cabin
		const double cg0 = kit::ShapeEntryOf (k)["cg"][2].get<double> ();
		const double zc = b.cg.value ()[2];
		CHECK (zc > cg0);
		CHECK (zc < cab["to"].get<double> ());
		CHECK (kit::TrackEdits (d, c) == 0);
		// typed: pinned, kept through a rewire; back to calculated
		REQUIRE (calc::PinFittings (d, c, "body", 250));
		CHECK (kit::Edited (d, "parts/body") == std::vector<std::string>{ "fittings" });
		kit::Rewire (d, c);
		CHECK (d.FindPart ("body")->extra["kit"]["fittings"].get<double> () == 250);
		CHECK_THAT (d.FindPart ("body")->mass, WithinAbs (structure + 250, 0.15));
		for (const calc::Value &v : calc::Values (d, c)) if (v.field == "fittings") CHECK (v.pinned);
		REQUIRE (kit::BackToKit (d, c, "parts/body", "fittings"));
		CHECK (kit::Edited (d, "parts/body").empty ());
		CHECK_THAT (d.FindPart ("body")->extra["kit"]["fittings"].get<double> (), WithinAbs (F, 0.05));
		// a pod aboard is the crew's place: the cabin adds nothing
		vdef::VesselDef p = d;
		std::string err;
		kit::Attach on;
		on.mode = kit::Attach::NODE, on.parent = "body", on.parentNode = "fwd";
		REQUIRE (!kit::AddPart (p, c, { "Stock/pod", "", "", "pod" }, on, &err).empty ());
		CHECK (calc::CrewCabin (p, c).empty ());
		CHECK_THAT (p.FindPart ("body")->mass, WithinAbs (structure, 0.15));
		for (const calc::Value &v : calc::Values (p, c)) CHECK (v.field != "fittings");
		CHECK_FALSE (p.FindPart ("body")->extra["kit"].contains ("fittings"));
		CHECK_THAT (p.FindPart ("body")->cg.value ()[2], WithinAbs (cg0, 1e-3));
		// back to Legacy: the generator's mass, no fittings
		REQUIRE (calc::SetLevel (d, c, tech::LEGACY));
		CHECK (d.FindPart ("body")->mass == gen);
		CHECK_FALSE (d.FindPart ("body")->extra["kit"].contains ("fittings"));
	}
}

// [r19] (task 5.3, ruling 4) a canopy on the cabin raises the pilot's eye: three quarters of the way from the skin's bottom
// up to the canopy's top on the centre line at the camera's station (without one: 60 % of the cabin's own skin height)
TEST_CASE ("[r19] a canopy on the cabin raises the pilot's eye", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	Vec3 chine;
	vdef::VesselDef d = DgBody (c, chine);
	REQUIRE (d.cockpit.cameraPos);
	const Vec3 bare = *d.cockpit.cameraPos;
	std::string err;
	kit::Attach at;
	at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = Vec3{ 0, 1.84, 12.83 }, at.normal = Vec3{ 0, 1, 0 };
	REQUIRE (kit::AddPart (d, c, { "Shapes/canopy", "dg_canopy", "", "canopy" }, at, &err) == "canopy");
	REQUIRE (d.cockpit.cameraPos);
	const Vec3 eye = *d.cockpit.cameraPos;
	// the same station, raised: within 0.3 m of the stock Delta-glider's pilot (DeltaGlider.cpp: y 1.467; the body's
	// frame is the DG's, its aft end at the DG's z -7)
	CHECK_THAT (eye[0], WithinAbs (bare[0], 1e-6));
	CHECK_THAT (eye[2], WithinAbs (bare[2], 1e-6));
	CHECK (eye[1] > bare[1] + 0.5);
	CHECK_THAT (eye[1], WithinAbs (1.467, 0.3));
	// the canopy taken away again: the cabin's own height
	REQUIRE (!kit::RemovePart (d, c, "canopy").empty ());
	REQUIRE (d.cockpit.cameraPos);
	CHECK_THAT ((*d.cockpit.cameraPos)[1], WithinAbs (bare[1], 1e-6));
}

// [r19] (task 5.3 fix 1) attitude jets on Real and Future: tech.json "attitude" {thrust [N], isp [s], perJet [kg of the
// attitude store a jet brings]} over the kit's (kit.json "attitude": 400 N, 220 s; 10 kg a jet); Legacy the kit's
TEST_CASE ("[r19] attitude jets take the level's thrust, Isp and store", "[r19]")
{
	REQUIRE (tech::Load (SOURCE_DIR));
	const kit::Catalogue &c = Installed19 ();
	const double g0 = 9.80665;
	auto ship = [&](tech::Level lvl) {
		vdef::VesselDef d;
		d.className = "JetsTest";
		std::string err;
		kit::Attach a;
		REQUIRE (kit::AddPart (d, c, { "Stock/tank", "30x06", "", "core" }, a, &err) == "core");
		kit::Attach s;
		s.mode = kit::Attach::SURFACE, s.parent = "core", s.pos = Vec3{ 1.517, 0, 3 }, s.normal = Vec3{ 1, 0, 0 };
		REQUIRE (kit::AddParts (d, c, { "Stock/rcs_block", "q", "", "rcs" }, s, 4, false, &err).size () == 4);
		tech::Set (d, lvl);
		kit::Rewire (d, c);
		return d;
	};
	for (tech::Level lvl : { tech::LEGACY, tech::FUTURE, tech::REAL }) {
		INFO (tech::Name (lvl));
		const vdef::VesselDef d = ship (lvl);
		const json *pr = tech::Profile (lvl);
		double T = kit::RCS_THRUST, isp = kit::RCS_ISP, per = kit::RCS_PER_JET;
		if (lvl != tech::LEGACY) {
			REQUIRE (pr->contains ("attitude"));
			const json &at = (*pr)["attitude"];
			T = at["thrust"].get<double> (), isp = at["isp"].get<double> ();
			per = at.value ("perJet", kit::RCS_PER_JET);
		}
		int jets = 0;
		for (const vdef::Thruster &t : d.thrusters) {
			if (t.tank != "rcs") continue;
			jets++;
			CHECK_THAT (t.thrust, WithinAbs (T, 0.5));
			CHECK_THAT (t.isp, WithinAbs (isp * g0, 0.1));
		}
		CHECK (jets == 16);
		REQUIRE (d.FindTank ("rcs"));
		CHECK_THAT (d.FindTank ("rcs")->capacity, WithinAbs (per * jets, 0.5));
		vdef::VesselDef copy = d;
		CHECK (kit::TrackEdits (copy, c) == 0);
	}
	// the calibration: the Future level's the stock DG's (2.5 kN at 40 km/s), the Real level's Atlantis's (7 740 N at 316 s)
	CHECK ((*tech::Profile (tech::FUTURE))["attitude"]["thrust"].get<double> () == 2500);
	CHECK ((*tech::Profile (tech::REAL))["attitude"]["thrust"].get<double> () == 7740);
	CHECK ((*tech::Profile (tech::REAL))["attitude"]["isp"].get<double> () == 316);
}

// [r19] (task 5.3 fix 1) where the cabin's forward third falls under a canopy's sloping front (its top there more than
// CANOPY_SLOPE below its crown: the Shuttle's windscreen hump), the pilot sits under the crown, CANOPY_HEAD below it
TEST_CASE ("[r19] a pilot sits under the canopy's crown, not its sloping front", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	REQUIRE (tech::Load (SOURCE_DIR));
	vdef::VesselDef d;
	d.className = "OrbiterCab";
	std::string err;
	kit::Attach root;
	REQUIRE (kit::AddPart (d, c, { "Shapes/fuselage", "orbiter_body", "", "body" }, root, &err) == "body");
	REQUIRE (d.cockpit.cameraPos);
	const Vec3 bare = *d.cockpit.cameraPos;
	// the windscreen hump over the cabin (Atlantis z 11.6 .. 15.8; the body's frame is Atlantis's + 12)
	double ytop = -1e30;
	for (const auto &h : d.FindPart ("body")->hulls) for (const Vec3 &q : h) if (std::fabs (q[2] - 25.7) < 0.3 && std::fabs (q[0]) < 0.3) ytop = std::max (ytop, q[1]);
	kit::Attach at;
	at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = Vec3{ 0, ytop, 25.7 }, at.normal = Vec3{ 0, 1, 0 };
	REQUIRE (kit::AddPart (d, c, { "Shapes/canopy", "orbiter_canopy", "", "canopy" }, at, &err) == "canopy");
	REQUIRE (d.cockpit.cameraPos);
	const Vec3 eye = *d.cockpit.cameraPos;
	// within 0.1 m of Atlantis's pilot's height (Atlantis.cpp SetCameraOffset: y 2.55, z 14.4), aft of the bare station
	CHECK_THAT (eye[1], WithinAbs (2.55, 0.1));
	CHECK (eye[2] < bare[2] - 0.5);
	CHECK_THAT (eye[2], WithinAbs (12.0 + 14.4, 1.5));
}

// [r19] (task 5.3 fix 1) a twin made independent keeps its own host: the tip fin on the left wing stays on the left wing
// (its place there the source's mirrored, in that wing's frame), its root buried there
TEST_CASE ("[r19] an independent twin keeps hanging from its own host", "[r19]")
{
	kit::Catalogue c = Cat ();
	kit::AddShapeTypes (c);
	for (int which = 0; which < 2; which++) {
		INFO ((which ? "the source made independent" : "the twin made independent"));
		Vec3 chine;
		vdef::VesselDef d = DgBody (c, chine);
		std::string err;
		kit::Attach at;
		at.mode = kit::Attach::SURFACE, at.parent = "body", at.pos = chine, at.normal = Vec3{ 1, 0, 0 };
		std::vector<std::string> wings = kit::AddParts (d, c, { "Shapes/wing", "dg_delta", "", "" }, at, 1, true, &err);
		REQUIRE (wings.size () == 2);
		kit::Attach af;
		af.mode = kit::Attach::SURFACE, af.parent = wings[0], af.pos = Vec3{ 6.3, 0.2, -4.0 }, af.normal = Vec3{ 0, 1, 0 };
		std::vector<std::string> fins = kit::AddParts (d, c, { "Shapes/tail", "dg_tipfins", "", "" }, af, 1, true, &err);
		REQUIRE (fins.size () == 2);
		const vdef::Placement P0 = vdef::PlacementOf (d, *d.FindPart (fins[1]));
		const double e0 = kit::RootExtension (d, fins[0]);
		REQUIRE (kit::MakeIndependent (d, fins[which]));
		const vdef::Part *t = d.FindPart (fins[1]);
		REQUIRE (t);
		CHECK (t->mirrorOf.empty ());
		CHECK (t->parent == wings[1]);
		// where it was
		const vdef::Placement P1 = vdef::PlacementOf (d, *t);
		for (int i = 0; i < 3; i++) CHECK_THAT (P1.pos[i], WithinAbs (P0.pos[i], 1e-3));
		// buried in its own wing, as before
		CHECK_THAT (kit::RootExtension (d, fins[1]), WithinAbs (e0, 2e-3));
		CHECK (RootExcess (d, fins[1]) <= 1e-3);
		// moved again (a rewire): it stays there
		kit::Rewire (d, c);
		const vdef::Placement P2 = vdef::PlacementOf (d, *d.FindPart (fins[1]));
		for (int i = 0; i < 3; i++) CHECK_THAT (P2.pos[i], WithinAbs (P0.pos[i], 1e-3));
	}
}

// =======================================================================
// [accfixA] Design 19 acceptance, group A (out/vessel-format/impl19-accept/REPORT.md: B1, M7 and the minors): the
// tester's Shuttle-like stack, built in the hangar as a player builds one (Tests/Creator/AccStack19: their AccShuttle
// with the hand rotation of its root taken out) - an orbiter with wings and a fin, its external tank on a side
// decoupler, two boosters on mirrored side decouplers on the tank. One ship: its stages drop through decouplers (no
// stack members, the calibration file's form). It lay on its belly on the launch stand: the stack launch rule (task
// 6.4) knew only stack members, and the belly rule took the orbiter's wings

namespace {
	// the parts a step jettisons (its first jettison effect), sorted
	std::vector<std::string> Jettisoned (const vdef::json &st)
	{
		vdef::json dd = st.value ("do", vdef::json ());
		if (dd.is_object ()) dd = vdef::json::array ({ dd });
		std::vector<std::string> out;
		for (const auto &e : dd) {
			if (!e.is_object () || !e.contains ("jettison")) continue;
			const vdef::json &j = e["jettison"];
			if (j.is_string ()) out.push_back (j.get<std::string> ());
			else for (const auto &t : j) out.push_back (t.get<std::string> ());
			break;
		}
		std::sort (out.begin (), out.end ());
		return out;
	}
}

TEST_CASE ("[accfixA] a stack whose stages drop through decouplers launches upright, nose up", "[r19][accfixA]")
{
	kit::Catalogue c = Cat ();
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::AddShapeTypes (c);
	auto save = [&](vdef::VesselDef d) {
		std::vector<std::string> notes;
		kit::CopyKitValues (d, c, &notes);
		kit::Rewire (d, c);
		kit::TrackEdits (d, c);
		return d;
	};
	auto base = [](const vdef::VesselDef &d) -> const vdef::TouchdownSet * {
		for (const auto &s : d.gear.sets) if (s.id == "base") return &s;
		return nullptr;
	};
	// upright: the first set its base, a ring at the tail (one z, across the axis)
	auto upright = [&](const vdef::VesselDef &d) {
		const vdef::TouchdownSet *b = base (d);
		if (!b || b->points.size () != 3 || d.gear.sets[0].id != "base") return false;
		for (const auto &p : b->points) if (std::fabs (p.pos[2] - b->points[0].pos[2]) > 1e-6) return false;
		return true;
	};
	// level on its belly: the three at one height, the nose first
	auto level = [&](const vdef::VesselDef &d) {
		const vdef::TouchdownSet *b = base (d);
		if (!b || b->points.size () != 3) return false;
		for (const auto &p : b->points) if (std::fabs (p.pos[1] - b->points[0].pos[1]) > 1e-6) return false;
		return b->points[0].pos[2] > b->points[1].pos[2] + 5;
	};
	const vdef::VesselDef acc = ReadDef ("Tests/Creator/AccStack19/vessel.def");
	REQUIRE (tech::Of (acc) == tech::REAL);
	REQUIRE (stages::ReleaseStep (acc) == 0);
	// (no stack members: the format's own rule, vdef::StackLaunch, is the members' one; the decouplers' is the creator's)
	CHECK_FALSE (vdef::StackLaunch (acc));
	CHECK (tech::DecouplerStages (acc));
	CHECK (tech::StackLaunch (acc));
	// the file as the tester saved it (before the rule took it): on its belly. Opened in the hangar its base is made again
	// by the rule (kit::Restance, as the hangar opens it): not the author's edit
	CHECK_FALSE (upright (acc));
	CHECK (level (acc));
	vdef::VesselDef opened = acc;
	CHECK (kit::Restance (opened, c));
	CHECK (upright (opened));
	CHECK_FALSE (kit::Restance (opened, c)); // (as the rule has it now: left alone)
	{
		INFO ("an author's own base (tagged) is kept; a ship that is no stack launch keeps its belly");
		vdef::VesselDef own = acc;
		for (auto &st : own.gear.sets) if (st.id == "base") st.extra["edited"] = vdef::json::array ({ "points" });
		CHECK_FALSE (kit::Restance (own, c));
		vdef::VesselDef parked = acc;
		parked.extra.erase ("sequence");
		CHECK_FALSE (kit::Restance (parked, c));
		vdef::VesselDef dg = ReadDef ("Tests/Kit/CalibDG/vessel.def");
		CHECK_FALSE (kit::Restance (dg, c));
	}
	{
		INFO ("saved: upright on its tail, its nose up, the main engines pushing up");
		const vdef::VesselDef s = save (opened);
		CHECK (upright (s));
		CHECK_FALSE (level (s));
		const vdef::TouchdownSet *b = base (s);
		REQUIRE (b);
		// the tail: the base under every part's hull (the boosters' skirts the lowest)
		const vdef::VesselDef r = vdef::Resolved (s);
		double zlo = 1e30;
		for (const auto &p : r.parts) for (const auto &h : p.hulls) for (const auto &q : h) zlo = std::min (zlo, vdef::PlacementOf (r, p).Apply (q)[2]);
		CHECK_THAT (b->points[0].pos[2], WithinAbs (zlo, 0.05));
		// it stands: the centre of gravity (empty, and as the ship is made) well inside the base's three points (the ring under
		// the orbiter's engine alone, 0.2 m wide, had it fall over on the stand)
		auto room = [&](const Vec3 &cg) {
			double d = 1e30;
			const auto &p = b->points;
			const double turn = (p[1].pos[0] - p[0].pos[0]) * (p[2].pos[1] - p[0].pos[1]) - (p[1].pos[1] - p[0].pos[1]) * (p[2].pos[0] - p[0].pos[0]);
			for (int i = 0; i < 3; i++) {
				const Vec3 &a = p[i].pos, &c = p[(i + 1) % 3].pos;
				const double ex = c[0] - a[0], ey = c[1] - a[1];
				d = std::min (d, (turn > 0 ? 1 : -1) * (ex * (cg[1] - a[1]) - ey * (cg[0] - a[0])) / std::sqrt (ex * ex + ey * ey));
			}
			return d;
		};
		{
			double M = 0;
			Vec3 cg{ 0, 0, 0 };
			for (const auto &p : r.parts) { const double m = vdef::DataOf (r, p).mass; const Vec3 c = vdef::PlacementOf (r, p).Apply (vdef::DataOf (r, p).cg.value_or (Vec3{ 0, 0, 0 })); for (int i = 0; i < 3; i++) cg[i] += m * c[i]; M += m; }
			for (double &x : cg) x /= M;
			INFO ("empty CG " << cg[0] << " " << cg[1] << ", base room " << room (cg));
			CHECK (room (cg) > 2.0);
			const Vec3 full = vdef::ComputeMassProps (r).cg;
			INFO ("CG as made " << full[0] << " " << full[1] << ", base room " << room (full));
			CHECK (room (full) > 2.0);
		}
		// the nose up: the orbiter's cabin (its loft's stations 24 to 28 m) far above the base
		const vdef::Part *fus = s.FindPart ("fuselage");
		REQUIRE (fus);
		CHECK (vdef::PlacementOf (s, *fus).Apply (Vec3{ 0, 0, 26 })[2] > b->points[0].pos[2] + 20);
		// "upright": the axis the main engines push along points up (+z, away from the base)
		Vec3 F{ 0, 0, 0 };
		for (const auto &id : r.groups.main) {
			const vdef::Thruster *t = r.FindThruster (id);
			REQUIRE (t);
			for (int i = 0; i < 3; i++) F[i] += t->thrust * t->dir[i];
		}
		const double Fl = std::sqrt (F[0] * F[0] + F[1] * F[1] + F[2] * F[2]);
		REQUIRE (Fl > 0);
		INFO ("main thrust direction " << F[0] / Fl << " " << F[1] / Fl << " " << F[2] / Fl);
		CHECK (F[2] / Fl > std::cos (5.0 * 3.14159265358979 / 180));
		// a rocket on the pad: no stall, rotation or landing speed (the orbiter alone after separation is a later stage's)
		CHECK_FALSE (ComputeFigures (s).hasSpeeds);
	}
	{
		INFO ("the rule's edges: the sequence lifts it off (a stand release or engines lit before anything drops)");
		auto with = [&](vdef::json seq) { vdef::VesselDef d = acc; d.extra["sequence"] = seq; return d; };
		using vdef::json;
		CHECK (tech::StackLaunch (with (json::array ({ json{ { "id", "go" }, { "do", { { "ignite", "ship" } } } },
			json{ { "id", "drop" }, { "do", { { "jettison", json::array ({ "decoupler2", "srb" }) } } } } }))));
		CHECK_FALSE (tech::StackLaunch (with (json::array ({ json{ { "id", "drop" }, { "do", { { "jettison", json::array ({ "decoupler2", "srb" }) } } } },
			json{ { "id", "go" }, { "do", { { "ignite", "ship" } } } } }))));
		vdef::VesselDef parked = acc;
		parked.extra.erase ("sequence");
		CHECK_FALSE (tech::StackLaunch (parked));
		INFO ("no sequence: on its belly, as a plane; its speeds read");
		const vdef::VesselDef ps = save (parked);
		CHECK (level (ps));
		CHECK (ComputeFigures (ps).hasSpeeds);
		// a decoupler with nothing on it drops no stage
		vdef::VesselDef bare = acc;
		const std::vector<std::string> below = stages::PartsBelow (acc, "decoupler");
		bare.parts.erase (std::remove_if (bare.parts.begin (), bare.parts.end (), [&](const vdef::Part &p) {
			return p.id != "decoupler" && std::find (below.begin (), below.end (), p.id) != below.end (); }), bare.parts.end ());
		CHECK_FALSE (tech::DecouplerStages (bare));
		CHECK_FALSE (tech::StackLaunch (bare));
		// a Legacy ship keeps its stance
		vdef::VesselDef legacy = acc;
		tech::Set (legacy, tech::LEGACY);
		CHECK_FALSE (tech::StackLaunch (legacy));
	}
	{
		INFO ("built in the hangar: the steps it writes from the decouplers turn the stance with them (Build's commit)");
		vdef::VesselDef parked = acc;
		parked.extra.erase ("sequence");
		const vdef::VesselDef last = save (parked); // (no steps yet: on its belly)
		REQUIRE (level (last));
		vdef::VesselDef now = last;
		now.parts[0].mass += 1.0; // (an edit of the parts)
		kit::TrackEdits (now, c, &last);
		const vdef::VesselDef pre = now;
		REQUIRE (stages::UpdateDecouplerSequence (last, now));
		REQUIRE (tech::StackLaunch (now));
		CHECK (kit::StanceAfterSteps (now, c, pre));
		CHECK (upright (now));
		const vdef::VesselDef s = save (now);
		CHECK (upright (s));
		const vdef::TouchdownSet *b = base (s);
		REQUIRE (b);
		CHECK_FALSE (b->extra.contains ("edited")); // (the kit's, not the author's)
		CHECK_FALSE (kit::StanceAfterSteps (now, c, now)); // (no turn: nothing done)
	}
	{
		INFO ("a spaceplane with no stages to drop, released from the stand: on its belly (the lone orbiter, CalibShuttle)");
		vdef::VesselDef orbiter = ReadDef ("Tests/Kit/CalibShuttle/vessel.def");
		orbiter.extra["sequence"] = vdef::json::array ({ vdef::json{ { "id", "release" }, { "do", { { "release", "stand" } } } } });
		CHECK_FALSE (tech::DecouplerStages (orbiter));
		CHECK_FALSE (tech::StackLaunch (orbiter));
		tech::SetSpaceplane (orbiter, true);
		CHECK (level (save (orbiter)));
	}
}

// M7: the hangar wrote "Drop the et, decoupler2_m and boosters" as step 2 (the tank with both boosters and their
// decouplers) and step 3 one booster: the side sets were ordered by height alone - the tank's decoupler, lower on the
// orbiter, first, taking the boosters hanging on the tank with it - and the mirror twin of a decoupler was no decoupler
// (its kind read from its own kit tag, which a mirror image has not: its source's)
TEST_CASE ("[accfixA] the hangar's sequence drops the boosters before the tank they hang on", "[r19][accfixA]")
{
	vdef::VesselDef d = ReadDef ("Tests/Creator/AccStack19/vessel.def");
	d.extra.erase ("sequence");
	CHECK (stages::PartKind (d, "decoupler2_m") == "Side decoupler");
	CHECK (stages::PartKind (d, "srb_m") == "Booster");
	const std::vector<std::string> boosters{ "decoupler2", "decoupler2_m", "srb", "srb_m" };
	vdef::json q = stages::DecouplerSequence (d);
	REQUIRE (q.size () == 3);
	CHECK (stages::ReleaseStep ([&] { vdef::VesselDef x = d; x.extra["sequence"] = q; return x; } ()) == 0);
	CHECK (Jettisoned (q[1]) == boosters);
	CHECK (q[1]["label"] == "Drop the boosters");
	std::vector<std::string> tank = Jettisoned (q[2]);
	CHECK (std::find (tank.begin (), tank.end (), "decoupler") != tank.end ());
	CHECK (std::find (tank.begin (), tank.end (), "et") != tank.end ());
	{
		INFO ("the player's way: the boosters put on the tank of a ship whose sequence the hangar wrote");
		vdef::VesselDef before = d;
		before.parts.erase (std::remove_if (before.parts.begin (), before.parts.end (), [&](const vdef::Part &p) {
			return std::find (boosters.begin (), boosters.end (), p.id) != boosters.end (); }), before.parts.end ());
		before.extra["sequence"] = stages::DecouplerSequence (before);
		REQUIRE (before.extra["sequence"].size () == 2);
		vdef::VesselDef after = d;
		after.extra["sequence"] = before.extra["sequence"];
		CHECK (stages::UpdateDecouplerSequence (before, after));
		REQUIRE (after.extra["sequence"].size () == 3);
		CHECK (Jettisoned (after.extra["sequence"][1]) == boosters);
		CHECK (stages::DropStepsOutOfOrder (after).empty ());
	}
	{
		INFO ("the order the tester got (the tank with both boosters first, then a booster) is out of order");
		vdef::VesselDef wrong = d;
		vdef::json all = vdef::json::array ();
		for (const auto &p : stages::PartsBelow (d, "decoupler")) all.push_back (p);
		wrong.extra["sequence"] = vdef::json::array ({ q[0],
			vdef::json{ { "id", "drop1" }, { "do", vdef::json::array ({ vdef::json{ { "jettison", all } } }) } },
			vdef::json{ { "id", "drop2" }, { "do", vdef::json::array ({ vdef::json{ { "jettison", vdef::json::array ({ "decoupler2", "srb" }) } } }) } } });
		CHECK_FALSE (stages::DropStepsOutOfOrder (wrong).empty ());
		CHECK (stages::OrderDropSteps (wrong));
		CHECK (Jettisoned (wrong.extra["sequence"][1]) == std::vector<std::string>{ "decoupler2", "srb" });
	}
}

// [accfixA] fix 1, the coordinator's ruling on who launches upright: a Real or Future ship that is no spaceplane, with
// stages to drop (members or decoupler stages), whose sequence lifts it off - unless the player chose (creator.launch
// "upright" | "level", the Fly card's control). A Real spaceplane with a drop tank on a decoupler (AccStack19 made a
// spaceplane, its boosters taken off: the orbiter and its tank) launches level from the runway: on its belly, the hangar's
// sequence without "Release from the stand", the runway first on the Fly card. Set to "upright" it stands up, and the
// choice is kept by Save and by the file
TEST_CASE ("[accfixA] a spaceplane with a drop tank launches level; chosen upright it stands", "[r19][accfixA]")
{
	kit::Catalogue c = Cat ();
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::AddShapeTypes (c);
	auto save = [&](vdef::VesselDef d) {
		std::vector<std::string> notes;
		kit::CopyKitValues (d, c, &notes);
		kit::Rewire (d, c);
		kit::TrackEdits (d, c);
		return d;
	};
	auto baseOf = [](const vdef::VesselDef &d) -> const vdef::TouchdownSet * {
		for (const auto &s : d.gear.sets) if (s.id == "base") return &s;
		return nullptr;
	};
	auto upright = [&](const vdef::VesselDef &d) {
		const vdef::TouchdownSet *b = baseOf (d);
		if (!b || b->points.size () != 3 || d.gear.sets[0].id != "base") return false;
		for (const auto &p : b->points) if (std::fabs (p.pos[2] - b->points[0].pos[2]) > 1e-6) return false;
		return true;
	};
	auto level = [&](const vdef::VesselDef &d) {
		const vdef::TouchdownSet *b = baseOf (d);
		if (!b || b->points.size () != 3) return false;
		for (const auto &p : b->points) if (std::fabs (p.pos[1] - b->points[0].pos[1]) > 1e-6) return false;
		return b->points[0].pos[2] > b->points[1].pos[2] + 5;
	};
	// the spaceplane with its drop tank, as the hangar commits an edit and writes the steps (Build's BeforeCommit)
	vdef::VesselDef plane = ReadDef ("Tests/Creator/AccStack19/vessel.def");
	REQUIRE_FALSE (kit::RemovePart (plane, c, "decoupler2").empty ());
	REQUIRE_FALSE (plane.FindPart ("srb"));
	REQUIRE_FALSE (plane.FindPart ("srb_m"));
	{ // (made a spaceplane, its steps taken out: one commit, as Build's - the stance turned against the ship before)
		const vdef::VesselDef prev = plane;
		plane.extra.erase ("sequence");
		tech::SetSpaceplane (plane, true);
		kit::TrackEdits (plane, c, &prev);
	}
	plane = save (plane);
	REQUIRE (tech::DecouplerStages (plane));
	REQUIRE (stages::DropOrder (plane).size () == 1);
	{
		INFO ("level: the hangar's steps drop the tank, no stand to let go of");
		CHECK (tech::LevelLaunch (plane));
		vdef::json q = stages::DecouplerSequence (plane);
		REQUIRE (q.size () == 1);
		vdef::VesselDef w = plane;
		w.extra["sequence"] = q;
		CHECK (stages::ReleaseStep (w) < 0);
		const std::vector<std::string> drops = Jettisoned (q[0]);
		CHECK (std::find (drops.begin (), drops.end (), "et") != drops.end ());
		CHECK_FALSE (tech::StackLaunch (w));
		CHECK (tech::FlyStartDefault (w) == 1);
		const vdef::VesselDef s = save (w);
		CHECK (level (s));
		CHECK (ComputeFigures (s).hasSpeeds);
		// (Fix it adds no stand step either, and Checks asks for none)
		vdef::VesselDef f = s;
		f.extra.erase ("sequence");
		stages::AddMissingDropSteps (f);
		CHECK (stages::ReleaseStep (f) < 0);
		for (const Check &k : RunChecks (s)) CHECK (k.text.find ("From a launch pad") == std::string::npos);
		plane = s;
	}
	{
		INFO ("chosen upright on the Fly card: it stands up, the hangar's steps release the stand first, the pad first");
		const vdef::VesselDef last = plane;
		vdef::VesselDef now = last;
		tech::SetLaunchChoice (now, "upright");
		kit::TrackEdits (now, c, &last); // (Build's BeforeCommit: the stance turned against the ship as last committed)
		const vdef::VesselDef pre = now;
		CHECK (stages::UpdateDecouplerSequence (last, now));
		kit::StanceAfterSteps (now, c, pre);
		CHECK (stages::ReleaseStep (now) == 0);
		CHECK (tech::StackLaunch (now));
		CHECK (tech::FlyStartDefault (now) == 2);
		CHECK (upright (now));
		const vdef::VesselDef s = save (now);
		CHECK (upright (s));
		INFO ("the choice survives Save and the file");
		CHECK (tech::LaunchChoice (s) == "upright");
		vdef::VesselDef back;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::Parse (vdef::Write (s), back, f));
		CHECK (tech::LaunchChoice (back) == "upright");
		CHECK (upright (back));
		// and back to level: on its belly again, the stand step gone
		vdef::VesselDef lv = s;
		tech::SetLaunchChoice (lv, "level");
		kit::TrackEdits (lv, c, &s);
		const vdef::VesselDef pre2 = lv;
		CHECK (stages::UpdateDecouplerSequence (s, lv));
		kit::StanceAfterSteps (lv, c, pre2);
		CHECK (stages::ReleaseStep (lv) < 0);
		CHECK (level (save (lv)));
		CHECK (tech::LaunchChoice (save (lv)) == "level");
	}
	{
		INFO ("the stack chosen level stays on its belly; a Legacy copy keeps its belly after a save");
		vdef::VesselDef acc = ReadDef ("Tests/Creator/AccStack19/vessel.def");
		tech::SetLaunchChoice (acc, "level");
		CHECK_FALSE (tech::StackLaunch (acc));
		CHECK_FALSE (kit::Restance (acc, c));
		CHECK (level (save (acc)));
		vdef::VesselDef legacy = ReadDef ("Tests/Creator/AccStack19/vessel.def");
		tech::Set (legacy, tech::LEGACY);
		CHECK_FALSE (tech::LaunchChoosable (legacy));
		CHECK (level (save (legacy)));
	}
}

// [accfixA] fix 1: the tester's AccShuttle as saved (Tests/Creator/AccShuttleSaved.def: its root turned by hand, rot
// -90 about x, so its main engines push along design +y). The tail rule would lay it on its back: its stance is left as
// it is (no Restance, no ring on -z) and Checks says why, with a tip
TEST_CASE ("[accfixA] a root turned by hand is not turned onto its back; Checks says so", "[r19][accfixA]")
{
	kit::Catalogue c = Cat ();
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::AddShapeTypes (c);
	const vdef::VesselDef saved = ReadDef ("Tests/Creator/AccShuttleSaved.def");
	REQUIRE (saved.FindPart ("fuselage"));
	REQUIRE (saved.FindPart ("fuselage")->rot[0] == -90.0);
	CHECK (tech::UprightLaunch (saved));
	CHECK (tech::ThrustOffAxis (saved));
	CHECK_FALSE (tech::StackLaunch (saved));
	vdef::VesselDef opened = saved;
	CHECK_FALSE (kit::Restance (opened, c));
	std::vector<std::string> notes;
	vdef::VesselDef s = saved;
	kit::CopyKitValues (s, c, &notes);
	kit::Rewire (s, c);
	kit::TrackEdits (s, c);
	// not on its back: no tail ring on -z (one z), the base as it was saved
	const vdef::TouchdownSet *b = nullptr, *b0 = nullptr;
	for (const auto &x : s.gear.sets) if (x.id == "base") b = &x;
	for (const auto &x : saved.gear.sets) if (x.id == "base") b0 = &x;
	REQUIRE (b);
	REQUIRE (b0);
	REQUIRE (b->points.size () == b0->points.size ());
	bool ring = true;
	for (const auto &q : b->points) ring = ring && std::fabs (q.pos[2] - b->points[0].pos[2]) < 1e-6;
	CHECK_FALSE (ring);
	for (size_t i = 0; i < b->points.size (); i++)
		for (int k = 0; k < 3; k++) CHECK_THAT (b->points[i].pos[k], WithinAbs (b0->points[i].pos[k], 1e-3));
	bool tip = false;
	for (const Check &k : RunChecks (s))
		if (k.level == Check::TIP && k.text.find ("The main engines don't push along the ship's axis: turn the root in Build") == 0) tip = true;
	CHECK (tip);
	// the un-turned copy (AccStack19) has no such tip
	for (const Check &k : RunChecks (ReadDef ("Tests/Creator/AccStack19/vessel.def"))) CHECK (k.text.find ("don't push along") == std::string::npos);
}

// [accfixA] fix 2: the guard reads every engine that burns at lift-off (main, hover and the solid motors; not the RCS or
// the retros). The tester's AccShuttle as saved without its boosters (decoupler2 removed: the orbiter and its tank): the
// kit puts the turned SSME - pushing along design +y - in Hover, so the main group is empty; it is still not laid on its
// back, the tip shows, and the Fly card says level, from the runway. A wingless rocket set level is not asked for a stand
TEST_CASE ("[accfixA] the guard reads every lift-off engine; a level rocket needs no stand", "[r19][accfixA]")
{
	kit::Catalogue c = Cat ();
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::AddShapeTypes (c);
	vdef::VesselDef s = ReadDef ("Tests/Creator/AccShuttleSaved.def");
	REQUIRE_FALSE (kit::RemovePart (s, c, "decoupler2").empty ());
	REQUIRE_FALSE (s.FindPart ("srb"));
	std::vector<std::string> notes;
	kit::CopyKitValues (s, c, &notes);
	kit::Rewire (s, c);
	kit::TrackEdits (s, c);
	INFO ("main " << s.groups.main.size () << ", hover " << s.groups.hover.size ());
	// ([accfixB] the kit now groups by the root's axes: the turned SSME is main. The guard still reads hover - the case the
	// main group alone missed - shown with the SSME put in Hover by hand)
	CHECK_FALSE (s.groups.main.empty ());
	{
		vdef::VesselDef h = s;
		h.groups.hover = h.groups.main, h.groups.main.clear ();
		CHECK (tech::LiftAxis (h) < 0);
	}
	CHECK (tech::UprightLaunch (s));
	CHECK (tech::LiftAxis (s) < 0);
	CHECK_FALSE (tech::StackLaunch (s));
	CHECK (tech::FlyStartDefault (s) == 1);
	vdef::VesselDef opened = s;
	CHECK_FALSE (kit::Restance (opened, c));
	const vdef::TouchdownSet *b = nullptr;
	for (const auto &x : s.gear.sets) if (x.id == "base") b = &x;
	REQUIRE (b);
	bool ring = true;
	for (const auto &q : b->points) ring = ring && std::fabs (q.pos[2] - b->points[0].pos[2]) < 1e-6;
	CHECK_FALSE (ring); // (not on design -z: its back)
	bool tip = false;
	for (const Check &k : RunChecks (s)) if (k.level == Check::TIP && k.text.find ("The main engines don't push along the ship's axis") == 0) tip = true;
	CHECK (tip);
	{
		INFO ("no engine that lifts it off: not stood up either");
		vdef::VesselDef none = ReadDef ("Tests/Creator/AccStack19/vessel.def");
		none.groups.main.clear (), none.groups.hover.clear ();
		for (auto &t : none.thrusters) t.extra.erase ("plume");
		CHECK (tech::LiftAxis (none) == 0);
		CHECK_FALSE (tech::StackLaunch (none));
		CHECK (tech::LiftAxis (ReadDef ("Tests/Creator/AccStack19/vessel.def")) == 1);
		CHECK (tech::StackLaunch (ReadDef ("Tests/Kit/CalibShuttleStack/vessel.def")));
	}
	{
		INFO ("a wingless rocket set level: no stand-release warning (KitKestrel made Real, its steps taken out)");
		vdef::VesselDef r = ReadDef ("Tests/Kit/KitKestrel/vessel.def");
		r.extra.erase ("sequence");
		tech::Set (r, tech::REAL);
		auto asks = [](const vdef::VesselDef &d) { for (const Check &k : RunChecks (d)) if (k.text.find ("From a launch pad") == 0) return true; return false; };
		CHECK (asks (r)); // (as before: the stand holds it until a step releases it)
		tech::SetLaunchChoice (r, "level");
		CHECK_FALSE (asks (r));
	}
}

// =======================================================================
// [accfixD] Design 19 acceptance, group D (M4, M5, M6): placing a part puts it where a player expects. The tester's
// ships (out/vessel-format/impl19-accept): a nose gear off the centre line and turned nearly over, the external tank on its
// side decoupler standing out across the orbiter (89.8 / 43.3 deg), the boosters' decouplers tilted; "Not placed:
// 'decoupler2_m' has no node 'side'" with Mirror on the mirrored decoupler; the tank's typed length moved it instead of
// resizing it, and its "Start again from" became the nose cones'

namespace {
	double Dot3 (const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
	Vec3 Unit3 (Vec3 a) { double l = std::sqrt (Dot3 (a, a)); for (double &x : a) x /= l; return a; }
	/// where a part's own direction a points in the ship (design frame)
	Vec3 AxisOf (const vdef::VesselDef &d, const std::string &id, const Vec3 &a) { return Unit3 (vdef::PlacementOf (d, *d.FindPart (id)).ApplyDir (a)); }
	/// a part's node in the ship (design frame; a mirror twin: its source's node, mirrored)
	Vec3 NodeAt (const vdef::VesselDef &d, const std::string &id, const std::string &node)
	{
		const vdef::Part *p = d.FindPart (id);
		REQUIRE (p);
		for (const vdef::Node &n : vdef::DataOf (d, *p).nodes) if (n.id == node) return vdef::PlacementOf (d, *p).Apply (n.pos);
		FAIL ("no node " << node << " on " << id);
		return Vec3{};
	}
	vdef::VesselDef Reread (const vdef::VesselDef &d)
	{
		vdef::VesselDef r;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::Parse (vdef::Write (d), r, f));
		return r;
	}
	double Dist3 (const Vec3 &a, const Vec3 &b) { return std::sqrt ((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
	/// the validator's findings about a part's attachment
	int AttachFindings (const vdef::VesselDef &d, const std::string &id)
	{
		std::vector<vdef::Finding> f;
		vdef::Validate (d, f);
		int n = 0;
		for (const auto &x : f) if (x.path.find ("parts/" + id + "/attach") != std::string::npos) { WARN (vdef::ToString (x)); n++; }
		return n;
	}
	/// a core tank with a side decoupler on a curved place (its surface leaning 26 deg along the axis, as on a nose's ogive or
	/// an orbiter's tapering belly), placed as the hangar places it (kit::Natural on the point under the mouse)
	vdef::VesselDef SideCore (const kit::Catalogue &c)
	{
		vdef::VesselDef d;
		d.className = "SideStage";
		std::string err;
		REQUIRE (kit::AddPart (d, c, { "Stock/tank", "30x12", "", "core" }, kit::Attach (), &err) == "core");
		kit::Attach a;
		a.mode = kit::Attach::SURFACE, a.parent = "core", a.pos = Vec3{ 0.5, -1.4, 4 }, a.normal = Unit3 (Vec3{ 0.3, -0.85, 0.43 });
		kit::NewPart dec{ "Stock/decoupler_side", "m", "", "dec" };
		CHECK (kit::Natural (d, c, dec, a));
		REQUIRE (kit::AddPart (d, c, dec, a, &err) == "dec");
		return d;
	}
}

TEST_CASE ("[accfixD] wheel gear hangs plumb with its wheels on the ground side; a fin stands along the surface", "[r19][accfixD]")
{
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d;
	d.className = "GearPlumb";
	std::string err;
	REQUIRE (kit::AddPart (d, c, { "Stock/tank", "30x12", "", "body" }, kit::Attach (), &err) == "body");
	// the tester's nose gear: a click on the belly's curve off the centre line (its normal 37 deg off the vertical)
	kit::Attach a;
	a.mode = kit::Attach::SURFACE, a.parent = "body", a.pos = Vec3{ 0.9, -1.2, 10 }, a.normal = Unit3 (Vec3{ 0.6, -0.8, 0.05 });
	kit::NewPart ng{ "Stock/gear_nose", "", "", "nose" };
	CHECK (kit::Natural (d, c, ng, a));
	REQUIRE (kit::AddPart (d, c, ng, a, &err) == "nose");
	CHECK (Dot3 (AxisOf (d, "nose", Vec3{ 0, 1, 0 }), Vec3{ 0, -1, 0 }) > 0.9999); // (its strut, its own +y, straight down)
	CHECK (Dot3 (AxisOf (d, "nose", Vec3{ 0, 0, 1 }), Vec3{ 0, 0, 1 }) > 0.9999); // (its wheels roll along the ship)
	// the mount it hangs by is not a free node (a main gear clicked beside it went onto it, upside down)
	for (const kit::FreeNode &fn : kit::FreeNodes (d, c, true)) { INFO (fn.part << ": " << fn.node); CHECK (fn.part != "nose"); }
	// a main pair with Mirror on the curve: both plumb
	kit::Attach m;
	m.mode = kit::Attach::SURFACE, m.parent = "body", m.pos = Vec3{ 1.0, -1.1, 3 }, m.normal = Unit3 (Vec3{ 0.6, -0.8, 0 });
	kit::NewPart mg{ "Stock/gear_main", "", "", "main" };
	CHECK (kit::Natural (d, c, mg, m));
	const auto ids = kit::AddParts (d, c, mg, m, 1, true, &err);
	REQUIRE (ids.size () == 2);
	for (const std::string &id : ids) { INFO (id); CHECK (Dot3 (AxisOf (d, id, Vec3{ 0, 1, 0 }), Vec3{ 0, -1, 0 }) > 0.9999); }
	// gear on a side or on top (no ground side there) keeps the surface's normal
	kit::Attach sd;
	sd.mode = kit::Attach::SURFACE, sd.parent = "body", sd.pos = Vec3{ 1.5, 0, 6 }, sd.normal = Vec3{ 1, 0, 0 };
	CHECK_FALSE (kit::Natural (d, c, mg, sd));
	CHECK (sd.normal == Vec3{ 1, 0, 0 });
	// a fin stands along the surface's normal (up on top, out at the side, as on a shoulder): unchanged
	kit::Attach f;
	f.mode = kit::Attach::SURFACE, f.parent = "body", f.pos = Vec3{ 0.75, 1.3, 1 }, f.normal = Unit3 (Vec3{ 0.5, 0.866, 0 });
	const Vec3 n0 = f.normal;
	CHECK_FALSE (kit::Natural (d, c, { "Stock/fin", "", "", "fin" }, f));
	CHECK (f.normal == n0);
}

TEST_CASE ("[accfixD] a side decoupler stands square to its host's axis; the stage on it hangs by its side, parallel", "[r19][accfixD]")
{
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d = SideCore (c);
	// the decoupler: its own +z along the core's axis, its side node square to it
	CHECK (Dot3 (AxisOf (d, "dec", Vec3{ 0, 0, 1 }), Vec3{ 0, 0, 1 }) > 0.9999);
	CHECK (std::fabs (AxisOf (d, "dec", Vec3{ 0, 1, 0 })[2]) < 1e-4);
	// the external tank template on its side node: by its side (a node made on it), parallel to the core
	std::string err;
	kit::Attach on;
	on.mode = kit::Attach::NODE, on.parent = "dec", on.parentNode = "side";
	REQUIRE (kit::AddPart (d, c, { "Shapes/et", "ext_tank", "", "et" }, on, &err) == "et");
	CHECK (d.FindPart ("et")->attachAt == "side");
	CHECK (std::fabs (Dot3 (AxisOf (d, "et", Vec3{ 0, 0, 1 }), Vec3{ 0, 0, 1 })) > 0.9999);
	CHECK (Dist3 (NodeAt (d, "et", "side"), NodeAt (d, "dec", "side")) < 1e-3);
	CHECK (AttachFindings (d, "et") == 0);
	// its side at its middle, on its skin (the 8.4 m tank: 4.2 m out)
	for (const vdef::Node &n : d.FindPart ("et")->nodes) if (n.id == "side") { CHECK_THAT (n.pos[1], WithinAbs (-4.2, 0.05)); CHECK_THAT (n.pos[2], WithinAbs (46.95 / 2, 0.05)); }
	// the solid booster template likewise, on a side decoupler on the tank (x2 radial: both parallel)
	kit::Attach bd;
	bd.mode = kit::Attach::SURFACE, bd.parent = "et", bd.pos = Vec3{ 4.2, 0, 40.6 }, bd.normal = Unit3 (Vec3{ 0.9, 0, 0.42 }); // (the tank's ogive)
	kit::NewPart dec2{ "Stock/decoupler_side", "m" };
	CHECK (kit::Natural (d, c, dec2, bd));
	const auto decs = kit::AddParts (d, c, dec2, bd, 2, false, &err);
	REQUIRE (decs.size () == 2);
	for (const std::string &id : decs) { INFO (id); CHECK (std::fabs (Dot3 (AxisOf (d, id, Vec3{ 0, 0, 1 }), Vec3{ 0, 0, 1 })) > 0.9999); }
	kit::Attach bo;
	bo.mode = kit::Attach::NODE, bo.parent = decs[0], bo.parentNode = "side";
	const auto srbs = kit::AddParts (d, c, { "Shapes/srb", "srb", "", "srb" }, bo, 1, false, &err);
	REQUIRE (srbs.size () == 2); // (on the side node of each decoupler of the pair)
	for (const std::string &id : srbs) { INFO (id); CHECK (std::fabs (Dot3 (AxisOf (d, id, Vec3{ 0, 0, 1 }), Vec3{ 0, 0, 1 })) > 0.9999); CHECK (AttachFindings (d, id) == 0); }
	// saved and read back: the made side node is the shape's (its kit key says so), the same
	const vdef::VesselDef again = Reread (d);
	REQUIRE (again.FindPart ("et"));
	CHECK (kit::ShapeEntryOf (again.FindPart ("et")->extra["kit"]).dump ().find ("\"side\"") != std::string::npos);
}

TEST_CASE ("[accfixD] Mirror on a mirrored decoupler finds its node", "[r19][accfixD]")
{
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d = SideCore (c);
	std::string err;
	kit::Attach on;
	on.mode = kit::Attach::NODE, on.parent = "dec", on.parentNode = "side";
	REQUIRE (kit::AddPart (d, c, { "Shapes/et", "ext_tank", "", "et" }, on, &err) == "et");
	// a decoupler with its mirror twin on the tank's side (the tester's decoupler2, decoupler2_m)
	kit::Attach sd;
	sd.mode = kit::Attach::SURFACE, sd.parent = "et", sd.pos = Vec3{ 4.2, 0, 20 }, sd.normal = Vec3{ 1, 0, 0 };
	const auto decs = kit::AddParts (d, c, { "Stock/decoupler_side", "m" }, sd, 1, true, &err);
	REQUIRE (decs.size () == 2);
	REQUIRE (!d.FindPart (decs[1])->mirrorOf.empty ());
	// the booster with Mirror, on the mirrored decoupler's side node
	kit::Attach bo;
	bo.mode = kit::Attach::NODE, bo.parent = decs[1], bo.parentNode = "side";
	const auto srbs = kit::AddParts (d, c, { "Shapes/srb", "srb", "", "srb" }, bo, 1, true, &err);
	INFO (err);
	REQUIRE (srbs.size () == 2);
	CHECK (d.FindPart (srbs[0])->parent == decs[1]);
	CHECK (d.FindPart (srbs[1])->parent == decs[0]); // (its twin on the other decoupler)
	CHECK (Dist3 (NodeAt (d, srbs[0], "side"), NodeAt (d, decs[1], "side")) < 1e-3);
	CHECK (Dist3 (NodeAt (d, srbs[1], "side"), NodeAt (d, decs[0], "side")) < 1e-3);
	CHECK (AttachFindings (d, srbs[0]) == 0);
	// Single on the mirrored decoupler's node likewise
	vdef::VesselDef one = d;
	kit::RemovePart (one, c, srbs[0]);
	REQUIRE (!kit::AddPart (one, c, { "Shapes/srb", "srb", "", "solo" }, bo, &err).empty ());
}

TEST_CASE ("[accfixD] a tank's typed length resizes it about its attach node, its mass and fuel following", "[r19][accfixD]")
{
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d = SideCore (c);
	std::string err;
	kit::Attach on;
	on.mode = kit::Attach::NODE, on.parent = "dec", on.parentNode = "side";
	REQUIRE (kit::AddPart (d, c, { "Shapes/et", "ext_tank", "", "et" }, on, &err) == "et");
	kit::Rewire (d, c);
	const double m0 = d.FindPart ("et")->mass;
	REQUIRE (TankFrom (d, "et"));
	const double fuel0 = TankFrom (d, "et")->capacity;
	// the Shape panel's Length field (the template's drawn profile: its points carry the length)
	json p = MPart (d, "et").extra["kit"]["params"];
	REQUIRE (p.value ("profile", std::string ()) == "curve");
	p["length"] = 38.0;
	REQUIRE (kit::SetShape (d, c, "et", p, &err));
	const json &k = d.FindPart ("et")->extra["kit"];
	CHECK_THAT (k["params"]["length"].get<double> (), WithinAbs (38.0, 1e-3));
	CHECK_THAT (k["params"]["points"].back ()[1].get<double> (), WithinAbs (38.0, 1e-3));
	CHECK_THAT (k["params"]["diameter"].get<double> (), WithinAbs (3.2, 1e-3)); // (its width kept)
	CHECK (d.FindPart ("et")->mass < 0.9 * m0);
	REQUIRE (TankFrom (d, "et"));
	CHECK (TankFrom (d, "et")->capacity < 0.9 * fuel0);
	CHECK_THAT (k["inside"]["tank"]["to"].get<double> (), WithinAbs (44.0 * 38.0 / 46.95, 0.01)); // (the tank's stations with it)
	// about its attach node: its side still on the decoupler's
	CHECK (Dist3 (NodeAt (d, "et", "side"), NodeAt (d, "dec", "side")) < 1e-3);
	// its "Start again from": the external tank's set still
	const kit::Type *st = kit::StarterType (c, "revolution", kit::BeganAs (k));
	REQUIRE (st);
	CHECK (st->id == "et");
	// its diameter typed: the drawn profile's radii scaled
	json q = k["params"];
	q["diameter"] = 6.4;
	REQUIRE (kit::SetShape (d, c, "et", q, &err));
	CHECK_THAT (d.FindPart ("et")->extra["kit"]["params"]["diameter"].get<double> (), WithinAbs (6.4, 1e-3));
	CHECK_THAT (d.FindPart ("et")->extra["kit"]["params"]["length"].get<double> (), WithinAbs (38.0, 1e-3));

	// the tester's own ship: the tank hung by its aft node, then moved by hand; the length typed keeps it where it was
	vdef::VesselDef h = SideCore (c);
	kit::Attach aft = on;
	aft.node = "aft";
	REQUIRE (kit::AddPart (h, c, { "Shapes/et", "ext_tank", "", "et" }, aft, &err) == "et");
	REQUIRE (kit::MovePart (h, c, "et", vdef::Mat3{ 1, 0, 0, 0, 1, 0, 0, 0, 1 }, Vec3{ 0, 0, 0 }, Vec3{ 0.5, -0.3, 1.2 }, &err));
	const Vec3 pos0 = h.FindPart ("et")->pos;
	json r = MPart (h, "et").extra["kit"]["params"];
	r["length"] = 38.0;
	REQUIRE (kit::SetShape (h, c, "et", r, &err));
	CHECK (Dist3 (h.FindPart ("et")->pos, pos0) < 1e-4);
}

// [accfixD] fix round 1 (review Important 2, Minor 4): a kit stock stage on a side decoupler hangs by its side too - a side node
// made on it (kit.side), kept through a size change, Save's copy and the edit tracking; a panel on a side node gets none
TEST_CASE ("[accfixD] a kit tank on a side decoupler hangs by its side, parallel, through a size change and Save", "[r19][accfixD]")
{
	const kit::Catalogue &c = Installed19 ();
	vdef::VesselDef d = SideCore (c);
	std::string err;
	kit::Attach on;
	on.mode = kit::Attach::NODE, on.parent = "dec", on.parentNode = "side";
	REQUIRE (kit::AddPart (d, c, { "Stock/tank", "20x04", "", "booster" }, on, &err) == "booster");
	CHECK (d.FindPart ("booster")->attachAt == "side");
	CHECK (std::fabs (Dot3 (AxisOf (d, "booster", Vec3{ 0, 0, 1 }), Vec3{ 0, 0, 1 })) > 0.9999);
	CHECK (Dist3 (NodeAt (d, "booster", "side"), NodeAt (d, "dec", "side")) < 1e-3);
	CHECK (AttachFindings (d, "booster") == 0);
	kit::TrackEdits (d, c);
	CHECK (kit::Edited (d, "parts/booster").empty ()); // (its made node is the kit's, not the author's)
	// another size: its side node made again for it, still on the decoupler's
	REQUIRE (kit::SetSize (d, c, "booster", "20x08", &err));
	CHECK (d.FindPart ("booster")->attachAt == "side");
	CHECK (std::fabs (Dot3 (AxisOf (d, "booster", Vec3{ 0, 0, 1 }), Vec3{ 0, 0, 1 })) > 0.9999);
	CHECK (Dist3 (NodeAt (d, "booster", "side"), NodeAt (d, "dec", "side")) < 1e-3);
	// saved and opened again: the same, no edit tagged
	vdef::VesselDef s = Reread (d);
	kit::CopyKitValues (s, c);
	kit::Rewire (s, c);
	kit::TrackEdits (s, c);
	CHECK (kit::Edited (s, "parts/booster").empty ());
	CHECK (Dist3 (NodeAt (s, "booster", "side"), NodeAt (s, "dec", "side")) < 1e-3);
	CHECK (AttachFindings (s, "booster") == 0);
	// a panel on a side node: no side node made (it hangs by its own node, as before)
	vdef::VesselDef p = SideCore (c);
	const std::string pid = kit::AddPart (p, c, { "Shapes/tail", "fin", "", "fin" }, on, &err);
	if (!pid.empty ()) CHECK (p.FindPart (pid)->attachAt != "side");
}

// [accfixD] fix round 1 (review Minor 1): only a typed length stretches an inside tank's stations - a drawn profile's point
// dragged or added changes the length without stretching them
TEST_CASE ("[accfixD] a typed length stretches the tank's stations; a profile point edited does not", "[r19][accfixD]")
{
	const json old = shapegen::Starter ("revolution", "ext_tank");
	REQUIRE (old.value ("profile", std::string ()) == "curve");
	json oldC;
	REQUIRE (shapegen::Canonical ("revolution", old, oldC));
	double r = 0;
	json typed = oldC;
	typed["length"] = 38.0;
	kit::TypedSize ("revolution", oldC, typed, &r);
	CHECK_THAT (r, WithinAbs (38.0 / 46.95, 1e-6));
	json pointAdded = oldC;
	pointAdded["points"].push_back (json::array ({ 0.0, 48.0 }));
	pointAdded["points"][pointAdded["points"].size () - 2][0] = 0.1;
	r = 0;
	kit::TypedSize ("revolution", oldC, pointAdded, &r);
	CHECK (r == 1.0);
	// a plain profile's length typed
	json cone = shapegen::Starter ("revolution", "cone"), coneC;
	REQUIRE (shapegen::Canonical ("revolution", cone, coneC));
	json c2 = coneC;
	c2["length"] = coneC["length"].get<double> () * 2;
	kit::TypedSize ("revolution", coneC, c2, &r);
	CHECK_THAT (r, WithinAbs (2.0, 1e-9));
}

// =======================================================================
// [accfixB] Design 19 acceptance, group B (out/vessel-format/impl19-accept/REPORT.md: B2 and the minor about Shape -> Nodes):
// an orbiter can carry Shuttle-style main engines. The "Shuttle orbiter" template brings three 2.0 m engine nodes on its aft
// bulkhead (where CalibShuttle's SSMEs are); Shape -> Nodes places a mount or an engine node; the engine groups follow the
// thrust in the ship's own axes (its root's), and an author's group choice survives Save; a stack launch whose lift-off
// thrust misses the CG gets a tip with a fix-it that cants the main engines through it

namespace {
	vdef::Part *PartMut (vdef::VesselDef &d, const std::string &id)
	{
		for (vdef::Part &p : d.parts) if (p.id == id) return &p;
		return nullptr;
	}
	bool InGroup (const std::vector<std::string> &l, const std::string &id) { return std::find (l.begin (), l.end (), id) != l.end (); }
	std::string ThrusterOf (const vdef::VesselDef &d, const std::string &part)
	{
		for (const auto &t : d.thrusters) if (t.part == part) return t.id;
		return std::string ();
	}
	vdef::VesselDef SaveB (vdef::VesselDef d, const kit::Catalogue &c)
	{
		std::vector<std::string> notes;
		kit::CopyKitValues (d, c, &notes);
		kit::Rewire (d, c);
		kit::TrackEdits (d, c);
		return d;
	}
	kit::Attach OnNodeB (const std::string &host, const std::string &node)
	{
		kit::Attach a;
		a.mode = kit::Attach::NODE, a.parent = host, a.parentNode = node;
		return a;
	}
	/// the tester's stack (AccStack19: AccShuttle without its root's hand rotation) built the Shuttle way: the engine plate,
	/// its adapter and the one SSME taken off, the fuselage given the "Shuttle orbiter" template's engine nodes (as the
	/// template makes the part now), a 2.0 m hydrogen engine on each (the two low ones a mirrored pair, as a player places them)
	vdef::VesselDef AccStackB (const kit::Catalogue &c)
	{
		vdef::VesselDef d = ReadDef ("Tests/Creator/AccStack19/vessel.def");
		d.className = "AccStackB19";
		d.meta.title = "AccStackB19";
		REQUIRE_FALSE (kit::RemovePart (d, c, "engine").empty ());
		REQUIRE_FALSE (d.FindPart ("engine2"));
		const kit::Type *ft = c.Find ("Shapes/fuselage");
		REQUIRE (ft);
		const json e = c.Entry (*ft, "orbiter_body");
		REQUIRE (e.contains ("kitNodes"));
		vdef::Part *fp = PartMut (d, "fuselage");
		REQUIRE (fp);
		json k = fp->extra["kit"];
		k["nodes"] = e["kitNodes"];
		fp->extra["kit"] = k;
		std::string err;
		REQUIRE (kit::SetShape (d, c, "fuselage", k["params"], &err));
		std::vector<std::string> pair = kit::AddParts (d, c, { "Stock/engine_h2_vac", "20", "", "ssme" }, OnNodeB ("fuselage", "engine_r"), 1, true, &err);
		INFO (err);
		REQUIRE (pair.size () == 2);
		REQUIRE_FALSE (kit::AddPart (d, c, { "Stock/engine_h2_vac", "20", "", "ssme_top" }, OnNodeB ("fuselage", "engine_top"), &err).empty ());
		return SaveB (d, c);
	}
}

TEST_CASE ("[accfixB] the Shuttle orbiter template carries three 2.0 m engine nodes; three hydrogen engines fit", "[r19][accfixB]")
{
	kit::Catalogue c = Cat ();
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::AddShapeTypes (c);
	vdef::VesselDef d;
	d.className = "B2Orbiter";
	tech::Set (d, tech::REAL);
	std::string err;
	const std::string body = kit::AddPart (d, c, { "Shapes/fuselage", "orbiter_body", "", "body" }, kit::Attach (), &err);
	INFO (err);
	REQUIRE (body == "body");
	// the engine nodes: stack nodes of 2.0 m on the aft bulkhead (z 0, facing aft), where CalibShuttle's SSMEs are
	struct Want { const char *id; double x, y; };
	const Want want[3] = { { "engine_r", 1.55, -0.37 }, { "engine_l", -1.55, -0.37 }, { "engine_top", 0, 2.7 } };
	auto freeOf = [&](const vdef::VesselDef &x) { return kit::FreeNodes (x, c); };
	for (const Want &w : want) {
		INFO (w.id);
		const kit::FreeNode *f = nullptr;
		std::vector<kit::FreeNode> fr = freeOf (d);
		for (const auto &x : fr) if (x.part == body && x.node == w.id) f = &x;
		REQUIRE (f);
		CHECK (f->kind == "stack");
		CHECK_THAT (f->size, WithinAbs (2.0, 1e-9));
		CHECK_THAT (f->pos[0], WithinAbs (w.x, 1e-6));
		CHECK_THAT (f->pos[1], WithinAbs (w.y, 1e-6));
		CHECK_THAT (f->pos[2], WithinAbs (0, 1e-6));
		CHECK_THAT (f->dir[2], WithinAbs (-1, 1e-9));
		CHECK (kit::NodesFit ("stack", f->kind)); // (the engine's own node: a stack node)
	}
	// the aft end's own node stays a mount node (the engine plate's way, as before)
	for (const auto &x : freeOf (d)) if (x.node == "aft") CHECK (x.kind == "mount");
	// the two low engines a mirrored pair (the twin over engine_l), the top one alone: three SSMEs in the main group
	std::vector<std::string> pair = kit::AddParts (d, c, { "Stock/engine_h2_vac", "20", "", "ssme" }, OnNodeB (body, "engine_r"), 1, true, &err);
	REQUIRE (pair.size () == 2);
	REQUIRE_FALSE (kit::AddPart (d, c, { "Stock/engine_h2_vac", "20", "", "ssme_top" }, OnNodeB (body, "engine_top"), &err).empty ());
	for (const auto &x : freeOf (d)) CHECK (x.node.rfind ("engine_", 0) != 0); // (all three taken: the twin's too)
	int n = 0;
	for (const auto &t : d.thrusters) {
		if (t.part.rfind ("ssme", 0) != 0) continue;
		n++;
		INFO (t.id);
		CHECK (InGroup (d.groups.main, t.id));
		const vdef::Placement pl = vdef::PlacementOf (d, *d.FindPart (t.part));
		const Vec3 u = pl.ApplyDir (t.dir), top = pl.Apply (Vec3{ 0, 0, 0 });
		CHECK_THAT (u[2], WithinAbs (1, 1e-6));
		CHECK (std::fabs (top[2]) < 1e-6);
		CHECK (((std::fabs (std::fabs (top[0]) - 1.55) < 1e-6 && std::fabs (top[1] + 0.37) < 1e-6) || (std::fabs (top[0]) < 1e-6 && std::fabs (top[1] - 2.7) < 1e-6)));
	}
	CHECK (n == 3);
	std::vector<vdef::Finding> v;
	vdef::Validate (d, v);
	for (auto &x : v) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	{
		INFO ("Shape -> Nodes: an engine node of a size, or a mount node (the default, as before)");
		vdef::VesselDef t = d;
		const std::string en = kit::AddShapeNode (t, c, body, Vec3{ 0, -1.5, 0 }, Vec3{ 0, 0, -1 }, "engine", 1.3, &err);
		CHECK (en == "engine");
		const std::string mn = kit::AddShapeNode (t, c, body, Vec3{ 0, -2.5, 10 }, Vec3{ 0, -1, 0 }, &err);
		CHECK (mn == "mount");
		bool eFound = false, mFound = false;
		for (const auto &x : freeOf (t)) {
			if (x.node == en) { eFound = true; CHECK (x.kind == "stack"); CHECK_THAT (x.size, WithinAbs (1.3, 1e-9)); }
			if (x.node == mn) { mFound = true; CHECK (x.kind == "mount"); }
		}
		CHECK (eFound);
		CHECK (mFound);
		CHECK_FALSE (kit::AddPart (t, c, { "Stock/engine_h2_land", "13", "", "lander" }, OnNodeB (body, en), &err).empty ());
		CHECK (kit::AddShapeNode (t, c, body, Vec3{ 0, 0, 0 }, Vec3{ 0, 0, -1 }, "hatch", 0, &err).empty ());
	}
}

TEST_CASE ("[accfixB] an author's engine group survives Save and reopening; the kit's back on request", "[r19][accfixB]")
{
	kit::Catalogue c = Cat ();
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::AddShapeTypes (c);
	vdef::VesselDef d = AccStackB (c);
	const std::string top = ThrusterOf (d, "ssme_top");
	REQUIRE_FALSE (top.empty ());
	REQUIRE (InGroup (d.groups.main, top));
	// Systems' Groups chips: Main off, Hover on (a commit: TrackEdits against the last one)
	const vdef::VesselDef last = d;
	d.groups.main.erase (std::find (d.groups.main.begin (), d.groups.main.end (), top));
	d.groups.hover.push_back (top);
	kit::TrackEdits (d, c, &last);
	CHECK (kit::Edited (d, "thrusters/" + top) == std::vector<std::string>{ "group" });
	vdef::VesselDef s = SaveB (d, c);
	CHECK (InGroup (s.groups.hover, top));
	CHECK_FALSE (InGroup (s.groups.main, top));
	{
		INFO ("the file read again and rewired (opened, edited)");
		vdef::VesselDef r;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::Parse (vdef::Write (s), r, f));
		kit::Rewire (r, c);
		CHECK (InGroup (r.groups.hover, top));
		CHECK_FALSE (InGroup (r.groups.main, top));
		// the other engines still the kit's
		for (const auto &t : r.thrusters) if (t.part.rfind ("ssme", 0) == 0 && t.id != top) CHECK (InGroup (r.groups.main, t.id));
		// back to the kit's
		REQUIRE (kit::BackToKit (r, c, "thrusters/" + top, "group"));
		CHECK (InGroup (r.groups.main, top));
		CHECK_FALSE (InGroup (r.groups.hover, top));
		CHECK (kit::Edited (r, "thrusters/" + top).empty ());
	}
	{
		INFO ("the tester's way: an engine the kit puts in Hover set to Main by the author (CalibDG's belly grille)");
		vdef::VesselDef g = ReadDef ("Tests/Kit/CalibDG/vessel.def");
		const std::string h = ThrusterOf (g, "hover");
		REQUIRE (InGroup (g.groups.hover, h));
		const vdef::VesselDef was = g;
		g.groups.hover.erase (std::find (g.groups.hover.begin (), g.groups.hover.end (), h));
		g.groups.main.push_back (h);
		kit::TrackEdits (g, c, &was);
		const vdef::VesselDef gs = SaveB (g, c);
		CHECK (InGroup (gs.groups.main, h));
		CHECK_FALSE (InGroup (gs.groups.hover, h));
	}
	{
		INFO ("a ship saved with the groups an older rule gave (AccStack19: its SSME in Hover) is not read as the author's: rewired, it is main");
		vdef::VesselDef o = ReadDef ("Tests/Creator/AccStack19/vessel.def");
		REQUIRE (InGroup (o.groups.hover, "main"));
		kit::TrackEdits (o, c);
		CHECK (kit::Edited (o, "thrusters/main").empty ());
		kit::Rewire (o, c);
		CHECK (InGroup (o.groups.main, "main"));
		CHECK (o.groups.hover.empty ());
	}
}

TEST_CASE ("[accfixB] standing a stack upright does not turn its main engines into hover", "[r19][accfixB]")
{
	kit::Catalogue c = Cat ();
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::AddShapeTypes (c);
	{
		INFO ("the tester's way: the root turned by hand (AccShuttle as saved, rot -90 about x: its SSME pushing along design +y)");
		vdef::VesselDef s = ReadDef ("Tests/Creator/AccShuttleSaved.def");
		REQUIRE (InGroup (s.groups.hover, "main"));
		s = SaveB (s, c);
		CHECK (InGroup (s.groups.main, "main"));
		CHECK_FALSE (InGroup (s.groups.hover, "main"));
		CHECK (tech::LiftAxis (s) < 0); // (still not stood on its tail: Checks says to turn the root back)
	}
	{
		INFO ("[accfixB] fix 1: a Legacy ship keeps today's rule (the design frame): the turned SSME stays Hover");
		vdef::VesselDef l = ReadDef ("Tests/Creator/AccShuttleSaved.def");
		tech::Set (l, tech::LEGACY);
		l = SaveB (l, c);
		CHECK (InGroup (l.groups.hover, "main"));
		CHECK_FALSE (InGroup (l.groups.main, "main"));
	}
	{
		INFO ("the hangar's way: the stance rule stands it on its tail (AccStack19 opened: Restance)");
		vdef::VesselDef o = ReadDef ("Tests/Creator/AccStack19/vessel.def");
		REQUIRE (kit::Restance (o, c));
		o = SaveB (o, c);
		CHECK (tech::StackLaunch (o));
		CHECK (InGroup (o.groups.main, "main"));
		CHECK (o.groups.hover.empty ());
	}
	{
		INFO ("the Shuttle way: three SSMEs and the boosters main, nothing hover");
		const vdef::VesselDef b = AccStackB (c);
		CHECK (tech::StackLaunch (b));
		CHECK (b.groups.main.size () == 5);
		CHECK (b.groups.hover.empty ());
		// it stands on its lowest points (the fin's tip; the SSMEs off the axis no longer leave the fuselage's end as the
		// level: the tank, the boosters and the engines 2.4 m through the stand), a ring round its CG, the kit's (not tagged:
		// a second rewire makes the same ring)
		const vdef::TouchdownSet *base = nullptr;
		for (const auto &st : b.gear.sets) if (st.id == "base") base = &st;
		REQUIRE (base);
		CHECK (base->extra.value ("edited", json ()).is_null ());
		double zlo = 1e30;
		for (const auto &p : b.parts) {
			const vdef::Placement pl = vdef::PlacementOf (b, p);
			for (const auto &h : vdef::DataOf (b, p).hulls) for (const Vec3 &q : h) zlo = std::min (zlo, pl.Apply (q)[2]);
		}
		for (const auto &q : base->points) CHECK_THAT (q.pos[2], WithinAbs (zlo, 1e-3));
		vdef::VesselDef again = b;
		kit::Rewire (again, c);
		CHECK (vdef::Write (again) == vdef::Write (b));
	}
}

TEST_CASE ("[accfixB] a stack whose thrust misses its CG: the tip's fix-it points the main engines through it", "[r19][accfixB]")
{
	kit::Catalogue c = Cat ();
	REQUIRE (tech::Load (SOURCE_DIR));
	kit::AddShapeTypes (c);
	vdef::VesselDef d = AccStackB (c);
	Vec3 miss, dir;
	REQUIRE (tech::LiftThrustMiss (d, miss, dir));
	const double m0 = std::sqrt (miss[0] * miss[0] + miss[1] * miss[1] + miss[2] * miss[2]);
	INFO ("before: the thrust " << m0 << " m from the CG");
	CHECK (m0 > tech::THRUST_MISS_TIP);
	CHECK (tech::AimableEngines (d).size () == 2); // (ssme with its twin, ssme_top; the boosters' motors are not turned)
	auto tip = [](const vdef::VesselDef &x) {
		for (const Check &k : RunChecks (x)) if (k.level == Check::TIP && k.fix == "aim-engines") return true;
		return false;
	};
	const std::string text = vdef::Write (d);
	CHECK (tip (d));
	CHECK (vdef::Write (d) == text); // (offered: the checks change nothing)
	std::map<std::string, Vec3> dirs;
	auto dirOf = [](const vdef::VesselDef &x, const vdef::Thruster &t) { return vdef::PlacementOf (x, *x.FindPart (t.part)).ApplyDir (t.dir); };
	for (const auto &t : d.thrusters) dirs[t.id] = dirOf (d, t);
	std::string said;
	REQUIRE (kit::AimEngines (d, c, &said));
	INFO (said);
	REQUIRE (tech::LiftThrustMiss (d, miss, dir));
	const double m1 = std::sqrt (miss[0] * miss[0] + miss[1] * miss[1] + miss[2] * miss[2]);
	INFO ("after: " << m1 << " m");
	CHECK (m1 < 0.1);
	CHECK (m1 < 0.01);
	CHECK_FALSE (tip (d));
	double most = 0;
	for (const auto &t : d.thrusters) {
		const Vec3 u = dirOf (d, t), u0 = dirs[t.id];
		const double turn = std::acos (std::min (1.0, u[0] * u0[0] + u[1] * u0[1] + u[2] * u0[2])) * 180 / 3.14159265358979323846;
		INFO (t.id << " turned " << turn << " deg");
		if (t.part.rfind ("ssme", 0) == 0) CHECK (turn > 0.1);
		else CHECK (turn < 1e-6);
		most = std::max (most, turn);
	}
	{ // ([accfixB] fix 1) the angle said is the most an engine's thrust turned
		char want[32];
		snprintf (want, sizeof (want), "canted %.1f deg", most);
		CHECK (said.find (want) != std::string::npos);
	}
	// the cant is the ship's: Save keeps it, the stack still stands on its tail, the main engines still main
	const vdef::VesselDef s = SaveB (d, c);
	REQUIRE (tech::LiftThrustMiss (s, miss, dir));
	CHECK (std::sqrt (miss[0] * miss[0] + miss[1] * miss[1] + miss[2] * miss[2]) < 0.1);
	CHECK (tech::StackLaunch (s));
	CHECK (s.groups.main.size () == 5);
	std::vector<vdef::Finding> v;
	vdef::Validate (s, v);
	for (auto &x : v) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	// asked again: nothing to do
	vdef::VesselDef again = s;
	CHECK_FALSE (kit::AimEngines (again, c, &said));
	// not a stack launch (the orbiter alone, CalibShuttle): no tip
	CHECK_FALSE (tip (ReadDef ("Tests/Kit/CalibShuttle/vessel.def")));
	{
		INFO ("[accfixB] fix 1: a stack of docked members (CalibShuttleStack: its SSMEs canted 15 deg through the whole stack's CG) - no tip, and the fix-it leaves it");
		vdef::VesselDef cs = ReadDef ("Tests/Kit/CalibShuttleStack/vessel.def");
		REQUIRE (tech::StackLaunch (cs));
		CHECK_FALSE (tech::ThrustLineChecked (cs));
		CHECK_FALSE (tip (cs));
		const std::string before = vdef::Write (cs);
		std::string why;
		CHECK_FALSE (kit::AimEngines (cs, c, &why));
		CHECK (vdef::Write (cs) == before);
	}
	// [accfixB] the input test's fixture (Tests/Creator/AccStackB19): this ship, before the fix-it (CREATOR_ACCB=write writes it)
	const vdef::VesselDef b = AccStackB (c);
	const std::string file = std::string (SOURCE_DIR) + "/Tests/Creator/AccStackB19/vessel.def";
	const char *mode = getenv ("CREATOR_ACCB");
	if (mode && std::string (mode) == "write") {
		std::ofstream out (file);
		REQUIRE (out);
		out << "// [accfixB] design 19 acceptance, group B: the tester's AccShuttle stack (Tests/Creator/AccStack19) built the Shuttle way - three\n"
			"// 2.0 m hydrogen engines on the \"Shuttle orbiter\" template's engine nodes in place of the plate, adapter and one SSME. Written by\n"
			"// Tests/Creator.Kit.cpp (CREATOR_ACCB=write Creator.Kit \"[accfixB]\"); do not edit\n" << vdef::Write (b);
	} else {
		vdef::VesselDef g;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (file, g, f));
		CHECK (vdef::Write (g) == vdef::Write (b));
	}
}
