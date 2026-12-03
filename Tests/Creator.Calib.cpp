// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [r19] design 19 (task 5.3): the calibration ships. CalibDG (Future tech) and CalibShuttle's orbiter (Real
// tech) are built here through the kit model from the Airframe templates and kit parts, as a player would
// build them in the hangar (surface drops, mirror pairs, node snaps), and saved as Save does. Their figures
// are checked against the stock vessels the tech levels are calibrated to (design 19, 9 and 12):
// - CalibDG within 10 % of the stock Delta-glider (Src/Vessel/DeltaGlider/DeltaGlider.h): 11 000 kg empty,
//   12 900 kg main fuel; stable in pitch, full and empty;
// - CalibShuttle within 10 % of Atlantis (Src/Vessel/Atlantis/Atlantis/Atlantis.h): 77 564.3 kg empty, three
//   main engines of 2 170 732 N at Isp 453 s vacuum, 363 s at sea level.
// Lift at 5 degrees and 150 m/s, and the landing speed, are measured in the sim (Scenario.CalibLift).
// The committed ships (Tests/Kit/CalibDG, Tests/Kit/CalibShuttle; flown by Scenario.CalibLift) must be what
// the builder makes: CREATOR_CALIB=write writes them again (and prints their figures).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "Creator/Kit.h"
#include "Creator/PartsAero.h"
#include "Creator/Tech.h"
#include "Creator/Calc.h"
#include "ConvexGeometry.h"
#include "ShapeGen.h"
#include <cmath>
#include <cstdlib>
#include <fstream>

using namespace creator;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using vdef::Vec3;
using vdef::json;

namespace {
	const kit::Catalogue &Cat ()
	{
		static kit::Catalogue c;
		static bool loaded = false;
		if (!loaded) {
			std::vector<std::string> problems;
			REQUIRE (c.Load (SOURCE_DIR, &problems));
			for (auto &p : problems) WARN (p);
			REQUIRE (tech::Load (SOURCE_DIR));
			kit::AddShapeTypes (c);
			loaded = true;
		}
		return c;
	}

	// a design-frame ray's first entry into a part's hulls: the point and the surface's outward normal there, in the
	// part's frame (a drop on that part's surface, as the hangar's pick gives it)
	struct Hit { Vec3 pos{}, normal{}; };
	Hit Ray (const vdef::VesselDef &d, const std::string &part, const Vec3 &o, const Vec3 &u)
	{
		const vdef::Part *p = d.FindPart (part);
		REQUIRE (p);
		vdef::Placement P = vdef::PlacementOf (d, *p);
		const Vec3 lo = P.Unapply (o), lu = P.UnapplyDir (u);
		const Vector O (lo[0], lo[1], lo[2]), U (lu[0], lu[1], lu[2]);
		double best = 1e30;
		Vector bn;
		for (const auto &h : vdef::DataOf (d, *p).hulls) {
			std::vector<Vector> pts;
			for (const Vec3 &q : h) pts.push_back (Vector (q[0], q[1], q[2]));
			convex::Polytope C;
			if (!convex::Build (pts, C)) continue;
			double t0 = -1e30, t1 = 1e30;
			Vector n0;
			bool miss = false;
			for (const convex::Face &f : C.f) {
				const double a = dotp (f.n, U), b = f.d - dotp (f.n, O);
				if (std::fabs (a) < 1e-12) { if (b < 0) miss = true; continue; }
				const double t = b / a;
				if (a < 0) { if (t > t0) t0 = t, n0 = f.n; }
				else t1 = std::min (t1, t);
			}
			if (miss || t0 > t1 || t0 < 0) continue;
			if (t0 < best) best = t0, bn = n0;
		}
		REQUIRE (best < 1e29);
		Hit h;
		h.pos = Vec3{ lo[0] + best * lu[0], lo[1] + best * lu[1], lo[2] + best * lu[2] };
		h.normal = Vec3{ bn.x, bn.y, bn.z };
		return h;
	}
	/// a drop on a host's surface where a ray meets it; normal: the surface's there (zero), else the one given (a
	/// wing set level on a rounded chine)
	kit::Attach OnSurface (const vdef::VesselDef &d, const std::string &host, const Vec3 &o, const Vec3 &u, const Vec3 &normal = Vec3{})
	{
		Hit h = Ray (d, host, o, u);
		kit::Attach a;
		a.mode = kit::Attach::SURFACE, a.parent = host, a.pos = h.pos, a.normal = h.normal;
		if (normal != Vec3{}) a.normal = normal;
		return a;
	}
	kit::Attach OnNode (const std::string &host, const std::string &node)
	{
		kit::Attach a;
		a.mode = kit::Attach::NODE, a.parent = host, a.parentNode = node;
		return a;
	}
	std::string Add (vdef::VesselDef &d, const kit::NewPart &np, const kit::Attach &at)
	{
		std::string err;
		std::string id = kit::AddPart (d, Cat (), np, at, &err);
		INFO (np.type << " " << np.size << ": " << err);
		REQUIRE (!id.empty ());
		return id;
	}
	std::vector<std::string> AddPair (vdef::VesselDef &d, const kit::NewPart &np, const kit::Attach &at)
	{
		std::string err;
		std::vector<std::string> ids = kit::AddParts (d, Cat (), np, at, 1, true, &err);
		INFO (np.type << " " << np.size << ": " << err);
		REQUIRE (ids.size () == 2);
		return ids;
	}
	/// Save's steps (the hangar's): the kit's values copied, rewired, edits tracked
	void Save (vdef::VesselDef &d)
	{
		std::vector<std::string> notes;
		kit::CopyKitValues (d, Cat (), &notes);
		for (auto &n : notes) WARN (n);
		kit::Rewire (d, Cat ());
		kit::TrackEdits (d, Cat ());
	}

	// ---- CalibDG: the stock Delta-glider's layout (DeltaGlider.cpp), its frame z = the DG's + 7 (dg_body's
	// aft end at the DG's z -7) ------------------------------------------------------------------------------
	constexpr double DGZ = 7.0;

	vdef::VesselDef CalibDG ()
	{
		vdef::VesselDef d;
		d.className = "CalibDG";
		d.extra["meta"] = json{ { "title", "Calibration: the Delta-glider lookalike (Future tech)" } };
		tech::Set (d, tech::FUTURE);
		const std::string body = Add (d, { "Shapes/fuselage", "dg_body", "", "body" }, kit::Attach ());
		Add (d, { "Shapes/nose", "dg_nose", "", "nose" }, OnNode (body, "fwd"));
		// the canopy over the cabin (the stock glazing: DG z 4.15 .. 7.52)
		Add (d, { "Shapes/canopy", "dg_canopy", "", "canopy" }, OnSurface (d, body, Vec3{ 0, 10, DGZ + 5.83 }, Vec3{ 0, -1, 0 }, Vec3{ 0, 1, 0 }));
		// the wings on the chine, half way along (the wing's root chord is the body's length)
		const std::vector<std::string> wings = AddPair (d, { "Shapes/wing", "dg_delta", "", "wing" }, OnSurface (d, body, Vec3{ 10, 0.05, DGZ }, Vec3{ -1, 0, 0 }, Vec3{ 1, 0, 0 }));
		const std::string wing = wings[0];
		// the tip fins on the wing tips (the stock rudders: x 8.45 .. 8.86, DG z -7.07 .. -6.01)
		AddPair (d, { "Shapes/tail", "dg_tipfins", "", "tipfin" }, OnSurface (d, wing, Vec3{ 8.55, 10, -5.3 + DGZ }, Vec3{ 0, -1, 0 }, Vec3{ 0, 1, 0 }));
		// the engine nacelles at the body's aft end, beside its centre line (the stock mains at x +-1, y 0): mostly inside
		// the body (dropped through it, seated by their base), their open ends where the fusion engines' thrust point
		// (1.9 m aft of the engine's mount) is the stock mains' (DG z -7.7)
		const double nacAft = -7.7 + 1.9 + DGZ;
		kit::Attach an;
		an.mode = kit::Attach::SURFACE, an.parent = body, an.pos = Vec3{ 1.0, -0.73, nacAft + 2.7 }, an.normal = Vec3{ 0, 1, 0 };
		const std::vector<std::string> nacelles = AddPair (d, { "Shapes/nacelle", "dg_nacelle", "", "nacelle" }, an);
		// the two fusion mains in the nacelles' open ends
		AddPair (d, { "Stock/engine_fusion", "09", "", "main" }, OnNode (nacelles[0], "aft"));
		// the fuel: the body's tank, aft of the cabin
		std::string err;
		REQUIRE (kit::SetShapeTank (d, Cat (), body, json{ { "from", 0.2 }, { "to", 10.6 }, { "propellant", "fusion" } }, &err));
		// hover: the stock layout (DeltaGlider.cpp th_hover): the large grille under the body at DG z 3, the small ones under
		// the wings at x +-3, DG z -4.55
		Add (d, { "Stock/hover_grille", "m", "fusion", "hover" }, OnSurface (d, body, Vec3{ 0, -10, DGZ + 3 }, Vec3{ 0, 1, 0 }));
		AddPair (d, { "Stock/hover_grille", "s", "fusion", "hover_aft" }, OnSurface (d, wing, Vec3{ 3, -10, DGZ - 4.55 }, Vec3{ 0, 1, 0 }));
		// retro: two ports on the wings' upper side at the leading edge's root (the stock retros: x +-3, DG z 5.6)
		AddPair (d, { "Stock/retro_port", "m", "fusion", "retro" }, OnSurface (d, wing, Vec3{ 3.2, 10, DGZ + 5.0 }, Vec3{ 0, -1, 0 }));
		// attitude jets: blocks on the nose's sides and on the body's top aft
		AddPair (d, { "Stock/rcs_block", "q", "", "rcs_fwd" }, OnSurface (d, "nose", Vec3{ 10, 0, DGZ + 8.6 }, Vec3{ -1, 0, 0 }));
		AddPair (d, { "Stock/rcs_block", "q", "", "rcs_aft" }, OnSurface (d, body, Vec3{ 1.4, 10, 1.5 }, Vec3{ 0, -1, 0 }));
		// the gear: the nose wheel under the nose, the mains under the wings (the stock wheels: x 0, DG z 10; x +-3.5, DG z -1)
		Add (d, { "Stock/gear_nose", "m", "", "gear_nose" }, OnSurface (d, "nose", Vec3{ 0, -10, DGZ + 9.0 }, Vec3{ 0, 1, 0 }));
		AddPair (d, { "Stock/gear_main", "m", "", "gear_main" }, OnSurface (d, wing, Vec3{ 3.5, -10, DGZ - 1.0 }, Vec3{ 0, 1, 0 }));
		return d;
	}

	// ---- CalibShuttle: the stock Atlantis orbiter's layout (Atlantis.h, Atlantis.cpp), its frame z = Atlantis's + 12
	// (orbiter_body's aft end at Atlantis z -12) ---------------------------------------------------------------------
	constexpr double ATZ = 12.0;

	vdef::VesselDef CalibShuttle ()
	{
		vdef::VesselDef d;
		d.className = "CalibShuttle";
		d.extra["meta"] = json{ { "title", "Calibration: the Shuttle-like orbiter (Real tech)" } };
		tech::Set (d, tech::REAL);
		const std::string body = Add (d, { "Shapes/fuselage", "orbiter_body", "", "body" }, kit::Attach ());
		Add (d, { "Shapes/nose", "blunt_nose", "", "nose" }, OnNode (body, "fwd"));
		// the windscreen hump over the crew cabin (Atlantis z 11.6 .. 15.8)
		Add (d, { "Shapes/canopy", "orbiter_canopy", "", "canopy" }, OnSurface (d, body, Vec3{ 0, 10, ATZ + 13.7 }, Vec3{ 0, -1, 0 }, Vec3{ 0, 1, 0 }));
		// the double delta, low on the body's sides (its root: Atlantis z 12.4 .. -11.6)
		const std::vector<std::string> wings = AddPair (d, { "Shapes/wing", "double_delta", "", "wing" }, OnSurface (d, body, Vec3{ 10, -2.0, ATZ + 0.4 }, Vec3{ -1, 0, 0 }, Vec3{ 1, 0, 0 }));
		// the fin on the top aft (its root: Atlantis z -6.7 .. -12.3)
		Add (d, { "Shapes/tail", "fin", "", "fin" }, OnSurface (d, body, Vec3{ 0, 10, ATZ - 9.5 }, Vec3{ 0, -1, 0 }, Vec3{ 0, 1, 0 }));
		// the body flap under the aft end (Atlantis z -14.38 .. -12.08: behind the body; its top at the belly's line)
		{
			Hit belly = Ray (d, body, Vec3{ 0, -10, 0.05 }, Vec3{ 0, 1, 0 });
			kit::Attach af;
			af.mode = kit::Attach::SURFACE, af.parent = body, af.pos = Vec3{ 0, belly.pos[1], -13.23 + ATZ }, af.normal = Vec3{ 0, -1, 0 };
			Add (d, { "Shapes/flap", "body_flap", "", "body_flap" }, af);
		}
		// the OMS pods on the upper aft body, either side of the fin (the OMS engines at x +-2.6, y 3.3, Atlantis z -12.8),
		// dropped into the body and seated by their base, their open ends at the OMS nozzles
		{
			kit::Attach ap;
			ap.mode = kit::Attach::SURFACE, ap.parent = body, ap.pos = Vec3{ 2.6, 3.3 - 1.13, -12.8 + ATZ + 3.0 }, ap.normal = Vec3{ 0, 1, 0 };
			AddPair (d, { "Shapes/nacelle", "oms_pod", "", "oms_pod" }, ap);
		}
		// the three main engines on the aft face (Atlantis's SSMEs: x +-1.55, y -0.37; x 0, y 2.7), 2 170 732 N each on Real
		AddPair (d, { "Stock/engine_h2_vac", "20", "", "ssme" }, OnSurface (d, body, Vec3{ 1.55, -0.37, -10 }, Vec3{ 0, 0, 1 }, Vec3{ 0, 0, -1 }));
		Add (d, { "Stock/engine_h2_vac", "20", "", "ssme_top" }, OnSurface (d, body, Vec3{ 0, 2.7, -10 }, Vec3{ 0, 0, 1 }, Vec3{ 0, 0, -1 }));
		// the gear: the nose wheel under the nose, the mains under the wings (Atlantis's wheels: x 0, z 17.5; x +-3.96, z -3.2)
		Add (d, { "Stock/gear_nose", "m", "", "gear_nose" }, OnSurface (d, "nose", Vec3{ 0, -10, ATZ + 17.0 }, Vec3{ 0, 1, 0 }));
		AddPair (d, { "Stock/gear_main", "m", "", "gear_main" }, OnSurface (d, wings[0], Vec3{ 3.96, -10, ATZ - 3.2 }, Vec3{ 0, 1, 0 }));
		return d;
	}
}

namespace {
	// the stock vessels' numbers (Src/Vessel/DeltaGlider/DeltaGlider.h, Src/Vessel/Atlantis/Atlantis/Atlantis.h)
	constexpr double DG_EMPTY = 11000.0, DG_FUEL = 10400.0 + 2500.0;            // EMPTY_MASS; TANK1 + TANK2 (no scramjet)
	constexpr double DG_MAIN = 1.6e5, DG_RETRO = 3.4e4, DG_ISP = 40000.0;         // MAX_MAIN_THRUST[1], MAX_RETRO_THRUST, ISP
	constexpr double DG_HOVER = 1.1e5 + 2 * (3.0 / 4.55 * 0.5 * 1.1e5);           // MAX_HOVER_THRUST[1]: the front one and the two aft
	constexpr double AT_EMPTY = 77564.3;                                          // ORBITER_EMPTY_MASS
	constexpr double AT_MAIN = 2170732.15, AT_ISP_VAC = 453 * 9.80665, AT_ISP_SL = 363 * 9.80665; // ORBITER_MAIN_THRUST, _ISP0, _ISP1
	constexpr double WITHIN = 0.10;

	/// the ship as the builder makes it and Save leaves it (one build per run: the tests share it)
	const vdef::VesselDef &Built (bool shuttle)
	{
		static vdef::VesselDef dg, sh;
		static bool made[2] = { false, false };
		vdef::VesselDef &d = shuttle ? sh : dg;
		if (!made[shuttle]) {
			d = shuttle ? CalibShuttle () : CalibDG ();
			Save (d);
			made[shuttle] = true;
		}
		return d;
	}
	double MainFuel (const vdef::VesselDef &d)
	{
		double m = 0;
		for (const vdef::Tank &t : d.tanks) if (kit::TankKind (d, Cat (), t) != "attitude") m += t.capacity;
		return m;
	}
	double GroupThrust (const vdef::VesselDef &d, const std::vector<std::string> &ids)
	{
		double T = 0;
		for (const std::string &id : ids) if (const vdef::Thruster *t = d.FindThruster (id)) T += t->thrust;
		return T;
	}
	/// partsaero::Check of the ship with its tanks full or empty (Orbiter puts propellant at the centre of gravity: the
	/// margin is the same; both asked, as the design asks)
	partsaero::Balance BalanceAt (const vdef::VesselDef &d, double fill)
	{
		vdef::VesselDef v = d;
		for (vdef::Tank &t : v.tanks) t.initial = fill;
		return partsaero::Check (v);
	}
}

TEST_CASE ("[r19] CalibDG within 10 % of the DG", "[r19][calib]")
{
	const vdef::VesselDef &d = Built (false);
	CHECK (tech::Of (d) == tech::FUTURE);
	const double empty = vdef::ComputeMassProps (d).mass, fuel = MainFuel (d);
	INFO ("empty " << empty << " kg (the DG's " << DG_EMPTY << "), main fuel " << fuel << " kg (" << DG_FUEL << ")");
	CHECK_THAT (empty, WithinRel (DG_EMPTY, WITHIN));
	CHECK_THAT (fuel, WithinRel (DG_FUEL, WITHIN));
}

TEST_CASE ("[r19] CalibDG's engines are the DG's", "[r19][calib]")
{
	const vdef::VesselDef &d = Built (false);
	REQUIRE (d.groups.main.size () == 2);
	for (const std::string &id : d.groups.main) {
		INFO (id);
		CHECK_THAT (d.FindThruster (id)->thrust, WithinRel (DG_MAIN, WITHIN));
		CHECK_THAT (d.FindThruster (id)->isp, WithinRel (DG_ISP, WITHIN));
	}
	CHECK (d.groups.hover.size () == 3);
	CHECK_THAT (GroupThrust (d, d.groups.hover), WithinRel (DG_HOVER, WITHIN));
	REQUIRE (d.groups.retro.size () == 2);
	for (const std::string &id : d.groups.retro) CHECK_THAT (d.FindThruster (id)->thrust, WithinRel (DG_RETRO, WITHIN));
}

TEST_CASE ("[r19] CalibDG is stable in pitch, full and empty", "[r19][calib]")
{
	const vdef::VesselDef &d = Built (false);
	REQUIRE (partsaero::Uses (d, &Cat ()));
	for (double fill : { 1.0, 0.0 }) {
		partsaero::Balance b = BalanceAt (d, fill);
		INFO ((fill > 0 ? "full" : "empty") << ": cg " << b.cg << ", neutral point " << b.pitch.np << ", margin " << b.pitch.margin << " m");
		REQUIRE (b.pitch.valid);
		CHECK (b.pitch.margin > 0);
	}
}

TEST_CASE ("[r19] CalibDG is stable in yaw", "[r19][calib]")
{
	partsaero::Balance b = BalanceAt (Built (false), 1.0);
	INFO ("yaw neutral point " << b.yaw.np << ", margin " << b.yaw.margin << " m (" << 100 * b.yaw.share << " %)");
	REQUIRE (b.yaw.valid);
	CHECK (b.yaw.margin > 0);
}

TEST_CASE ("[r19] CalibShuttle within 10 % of Atlantis", "[r19][calib]")
{
	const vdef::VesselDef &d = Built (true);
	CHECK (tech::Of (d) == tech::REAL);
	const double empty = vdef::ComputeMassProps (d).mass;
	INFO ("empty " << empty << " kg (Atlantis's " << AT_EMPTY << ")");
	CHECK_THAT (empty, WithinRel (AT_EMPTY, WITHIN));
}

TEST_CASE ("[r19] CalibShuttle's main engines are Atlantis's", "[r19][calib]")
{
	const vdef::VesselDef &d = Built (true);
	REQUIRE (d.groups.main.size () == 3);
	for (const std::string &id : d.groups.main) {
		INFO (id);
		const vdef::Thruster *t = d.FindThruster (id);
		CHECK_THAT (t->thrust, WithinRel (AT_MAIN, WITHIN));
		CHECK_THAT (t->isp, WithinRel (AT_ISP_VAC, WITHIN));
		REQUIRE (t->ispRef);   // (at sea level: pRef 101.4 kPa)
		CHECK_THAT (t->pRef, WithinRel (101.4e3, 0.01));
		CHECK_THAT (*t->ispRef, WithinRel (AT_ISP_SL, WITHIN));
	}
}

TEST_CASE ("[r19] CalibShuttle is stable in pitch and yaw", "[r19][calib]")
{
	partsaero::Balance b = BalanceAt (Built (true), 0.0);
	INFO ("cg " << b.cg << ", pitch margin " << b.pitch.margin << " m, yaw margin " << b.yaw.margin << " m");
	CHECK (b.pitch.margin > 0);
	CHECK (b.yaw.margin > 0);
}

// The committed ships (flown by Scenario.CalibLift) are what the builder makes: CREATOR_CALIB=write writes them again
TEST_CASE ("[r19] the calibration ships are what the builder makes", "[r19][calib]")
{
	const char *mode = getenv ("CREATOR_CALIB");
	const bool write = mode && std::string (mode) == "write";
	for (bool shuttle : { false, true }) {
		const vdef::VesselDef &d = Built (shuttle);
		INFO (d.className);
		std::vector<vdef::Finding> v;
		vdef::Validate (d, v);
		for (auto &x : v) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
		const std::string file = std::string (SOURCE_DIR) + "/Tests/Kit/" + d.className + "/vessel.def";
		if (write) {
			std::ofstream (file) << "// [r19] design 19 (task 5.3): " << (shuttle ? "CalibShuttle, the Shuttle-like orbiter on Real tech, built like Atlantis"
				: "CalibDG, the Delta-glider lookalike on Future tech, built like the stock DG") << " from the Airframe\n"
				"// templates and kit parts through the kit model (Tests/Creator.Calib.cpp); do not edit, write it again:\n"
				"// CREATOR_CALIB=write Creator.Calib \"[calib]\"\n" << vdef::Write (d);
			continue;
		}
		vdef::VesselDef g;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (file, g, f));
		const json a = json::parse (vdef::ToJson (d).dump ()), b = json::parse (vdef::ToJson (g).dump ());
		std::string diff = json::diff (b, a).dump ();
		if (diff.size () > 3000) diff = diff.substr (0, 3000) + " ...";
		INFO ("the builder's against the committed file (JSON patch): " << diff);
		CHECK (a == b);
	}
}

// (hidden) the figures a tuning needs: CALIB_SHIP=shuttle for CalibShuttle
TEST_CASE ("[.calib-print] the calibration ships' figures", "[.calib-print]")
{
	const char *which = getenv ("CALIB_SHIP");
	vdef::VesselDef d = which && std::string (which) == "shuttle" ? CalibShuttle () : CalibDG ();
	Save (d);
	vdef::MassProps mp = vdef::ComputeMassProps (d);
	double fuel = 0;
	for (const vdef::Tank &t : d.tanks) if (kit::TankKind (d, Cat (), t) != "attitude") fuel += t.capacity;
	printf ("fuel %.1f kg\n", fuel);
	if (partsaero::Uses (d, &Cat ())) { auto b = partsaero::Check (d); printf ("balance: cg %.2f np %.2f margin %.2f m (%.1f %%) yaw %.1f %% %s\n", b.cg, b.pitch.np, b.pitch.margin, 100 * b.pitch.share, 100 * b.yaw.share, b.state.c_str ()); }
	for (const auto &s : d.gear.sets) { printf ("gear %s:", s.id.c_str ()); for (const auto &p : s.points) printf (" [%.2f %.2f %.2f]", p.pos[0], p.pos[1], p.pos[2]); printf ("\n"); }
	if (d.cockpit.cameraPos) printf ("camera %s [%.3f %.3f %.3f]\n", d.cockpit.cameraPart.c_str (), (*d.cockpit.cameraPos)[0], (*d.cockpit.cameraPos)[1], (*d.cockpit.cameraPos)[2]);
	printf ("%s: %zu parts, empty %.1f kg, cg [%.2f %.2f %.2f]\n", d.className.c_str (), d.parts.size (), mp.mass, mp.cg[0], mp.cg[1], mp.cg[2]);
	for (const vdef::Part &p : d.parts) {
		vdef::Placement P = vdef::PlacementOf (d, p);
		printf ("  %-12s %-10s parent %-10s mass %8.1f pos [%.2f %.2f %.2f] inset %.3f\n", p.id.c_str (), p.mirrorOf.c_str (), p.parent.c_str (), vdef::DataOf (d, p).mass,
			P.pos[0], P.pos[1], P.pos[2], vdef::DataOf (d, p).extra.value ("kit", json::object ()).value ("params", json::object ()).value ("inset", -1.0));
	}
	for (const vdef::Tank &t : d.tanks) printf ("  tank %s %.1f\n", t.id.c_str (), t.capacity);
	for (const vdef::Thruster &t : d.thrusters) printf ("  thruster %s %.0f N isp %.0f\n", t.id.c_str (), t.thrust, t.isp);
	for (const vdef::Airfoil &a : d.aero.airfoils) printf ("  airfoil %s %s area %.2f chord %.2f aspect %.2f ref [%.2f %.2f %.2f]\n", a.id.c_str (), a.orientation.c_str (), a.area, a.chord, a.aspect, a.ref[0], a.ref[1], a.ref[2]);
}
