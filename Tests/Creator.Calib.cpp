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
// [r19] (task 6.3) CalibShuttleStack: the CalibShuttle orbiter on the ext_tank and srb templates (Tests/Kit/
// CalibShuttleStack and its ET/, SRB/ members; flown to space by Scenario.ShuttleToSpace), written the same way.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "Creator/Kit.h"
#include "Creator/PartsAero.h"
#include "Creator/Tech.h"
#include "Creator/Calc.h"
#include "Creator/Model.h" // [r19] (task 8.2: the speeds read-out in the figures)
#include "Creator/StageModel.h" // [r19] (task 6.5: the stack's preview)
#include "ConvexGeometry.h"
#include "ShapeGen.h"
#include "VesselDefStack.h"
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>

using namespace creator;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using vdef::Vec3;
using vdef::json;

// [r19] (accfix C, M2) the VR read-outs Scenario.SpaceplaneRotate flies: AccDGHome's (set by its elevators), CalibDG's and
// its elevators' half [m/s]
constexpr double ACC_VR = 126.2, CDG_VR = 86.3, CDG_VROT = 81.4;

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

	/// ssmeCant: the main engines tilted up by this [deg] at rest (their thrust down through the stack: the stack ship's)
	vdef::VesselDef CalibShuttle (double ssmeCant = 0.0)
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
			const std::vector<std::string> pods = AddPair (d, { "Shapes/nacelle", "oms_pod", "", "oms_pod" }, ap);
			// [r19] (task 5.3 fix 1) the OMS: the kit's smallest kerosene engine in each pod's open end (Real kerosene: Isp 311 s
			// calculated, Atlantis's 316 s within 10 %), its propellant in the pods; the kit has no ~25-30 kN orbital engine,
			// so its thrust is the author's: pinned at Atlantis's 26 700 N (ORBITER_OMS_THRUST), as a player would type it
			std::string err;
			REQUIRE (kit::SetShapeTank (d, Cat (), pods[0], json{ { "from", 1.0 }, { "to", 5.0 }, { "propellant", "kerosene" } }, &err));
			AddPair (d, { "Stock/engine_kero_s", "13", "", "oms_engine" }, OnNode (pods[0], "aft"));
			for (vdef::Thruster &t : d.thrusters)
				if (t.extra.value ("from", std::string ()).rfind ("oms_engine", 0) == 0) t.thrust = 26700.0;
			kit::TrackEdits (d, Cat ());
			// attitude jets in the OMS pods (Atlantis's aft RCS)
			AddPair (d, { "Stock/rcs_block", "q", "", "rcs_aft" }, OnSurface (d, pods[0], Vec3{ 2.6 + 10, 3.3, ATZ - 10.5 }, Vec3{ -1, 0, 0 }));
		}
		// attitude jets on the nose's sides (Atlantis's forward RCS)
		AddPair (d, { "Stock/rcs_block", "q", "", "rcs_fwd" }, OnSurface (d, "nose", Vec3{ 10, -0.5, ATZ + 17.5 }, Vec3{ -1, 0, 0 }));
		// the three main engines on the aft face (Atlantis's SSMEs: x +-1.55, y -0.37; x 0, y 2.7), 2 170 732 N each on Real
		const double cant = ssmeCant * 3.14159265358979323846 / 180.0;
		const Vec3 mount{ 0, std::sin (cant), -std::cos (cant) };
		AddPair (d, { "Stock/engine_h2_vac", "20", "", "ssme" }, OnSurface (d, body, Vec3{ 1.55, -0.37, -10 }, Vec3{ 0, 0, 1 }, mount));
		Add (d, { "Stock/engine_h2_vac", "20", "", "ssme_top" }, OnSurface (d, body, Vec3{ 0, 2.7, -10 }, Vec3{ 0, 0, 1 }, mount));
		// the gear: the nose wheel under the nose, the mains under the wings (Atlantis's wheels: x 0, z 17.5; x +-3.96, z -3.2)
		Add (d, { "Stock/gear_nose", "m", "", "gear_nose" }, OnSurface (d, "nose", Vec3{ 0, -10, ATZ + 17.0 }, Vec3{ 0, 1, 0 }));
		AddPair (d, { "Stock/gear_main", "m", "", "gear_main" }, OnSurface (d, wings[0], Vec3{ 3.96, -10, ATZ - 3.2 }, Vec3{ 0, 1, 0 }));
		return d;
	}

	// ---- [r19] (task 6.3) CalibShuttleStack: the CalibShuttle orbiter on a shaped external tank and two shaped solid
	// boosters (the Airframe group's ext_tank and srb templates, Real tech), at the stock Atlantis stack's places: the
	// stages are docked vessels (stack members), joined at the stock docks (Atlantis.cpp, Atlantis_Tank.cpp,
	// Atlantis_SRB.cpp). The templates' frames: z from the aft end, = the stock meshes' z + these
	constexpr double ETZ = 23.5, SRBZ = 21.18;   // (Atlantis_tank.msh z -23.57 .. 23.57; Atlantis_SRB.msh -21.18 .. 23.78)

	vdef::Dock JointDock (const std::string &id, const Vec3 &pos, const Vec3 &dir, const Vec3 &rot)
	{
		vdef::Dock k;
		k.id = id, k.pos = pos, k.dir = dir, k.rot = rot;
		k.extra["joint"] = true;
		return k;
	}
	/// the external tank (member "et"): the ext_tank template (its inside hydrogen tank), the orbiter's joint on its
	/// top (stock: (0, 5.5, -5) up) and the boosters' at its sides (stock: (-+4.25, 0, -6.4) out)
	vdef::VesselDef CalibET ()
	{
		vdef::VesselDef d;
		d.className = "CalibShuttleStack/ET";
		d.extra["meta"] = json{ { "title", "Calibration stack: the external tank (Real tech)" } };
		tech::Set (d, tech::REAL);
		Add (d, { "Shapes/et", "ext_tank", "", "tank" }, kit::Attach ());
		d.docks.push_back (JointDock ("orbiter", Vec3{ 0, 5.5, -5 + ETZ }, Vec3{ 0, 1, 0 }, Vec3{ 0, 0, 1 }));
		d.docks.push_back (JointDock ("left", Vec3{ -4.25, 0, -6.4 + ETZ }, Vec3{ -1, 0, 0 }, Vec3{ 0, 0, 1 }));
		d.docks.push_back (JointDock ("right", Vec3{ 4.25, 0, -6.4 + ETZ }, Vec3{ 1, 0, 0 }, Vec3{ 0, 0, 1 }));
		return d;
	}
	/// a solid booster (members "srb_l", "srb_r", one class): the srb template (its solid motor), joined at its side
	/// (stock: (1.95, 0, 5) out). [r19] (task 6.3 fix 1) its nozzle gimbals the template's 8 deg, the Shuttle booster's
	vdef::VesselDef CalibSRB ()
	{
		vdef::VesselDef d;
		d.className = "CalibShuttleStack/SRB";
		d.extra["meta"] = json{ { "title", "Calibration stack: a solid booster (Real tech)" } };
		tech::Set (d, tech::REAL);
		Add (d, { "Shapes/srb", "srb", "", "srb" }, kit::Attach ());
		d.docks.push_back (JointDock ("side", Vec3{ 1.95, 0, 5 + SRBZ }, Vec3{ 1, 0, 0 }, Vec3{ 0, 0, 1 }));
		return d;
	}
	/// the ship: CalibShuttle's orbiter, its joint on its belly (stock: (0, -2.48, 8.615) down), the stack (the tank on
	/// the orbiter, the boosters on the tank), the main engines burning the tank's propellant (Fill the tanks offers
	/// the docked tank's: a crossfeed), and the sequence an author writes in Stages: release from the launch stand (the
	/// editor's first step on the pad); ignite the main engines and the boosters; the boosters drop by themselves once
	/// burnt out; Space drops the tank; Space fires the OMS. The OMS engines are named by a step of their own, so they
	/// are held (out of the main group) until it runs: the ascent's main group is the three main engines only
	/// (Atlantis.cpp switches its main group from them to the OMS likewise).
	/// The main engines' thrust is off the stack's centre of gravity (the orbiter rides 8 m off the tank's axis): as on
	/// the Shuttle, they are mounted tilted up (SSME_CANT, the builder's choice: their thrust through the stack's centre of
	/// gravity in the middle of the ascent; the trim it needs runs from 9 to 19 deg) and gimbal Real's hydrogen family's 10.5
	/// deg ([r19] task 6.3 fix 1: the SSME's; the kit engine's 4 deg cannot trim the stack)
	constexpr double SSME_CANT = 15.0; // [deg]
	vdef::VesselDef CalibShuttleStack (const vdef::VesselDef &et)
	{
		vdef::VesselDef d = CalibShuttle (SSME_CANT);
		d.className = "CalibShuttleStack";
		d.extra["meta"] = json{ { "title", "Calibration: the Shuttle-like stack (Real tech)" } };
		d.docks.push_back (JointDock ("et", Vec3{ 0, -2.48, 8.615 + ATZ }, Vec3{ 0, -1, 0 }, Vec3{ 0, 0, 1 }));
		d.extra["stack"] = json{
			{ "members", json::array ({ json{ { "id", "et" }, { "class", "CalibShuttleStack/ET" } },
				json{ { "id", "srb_l" }, { "class", "CalibShuttleStack/SRB" } },
				json{ { "id", "srb_r" }, { "class", "CalibShuttleStack/SRB" }, { "mirror", true } } }) },
			{ "joints", json::array ({ json{ { "id", "etsep" }, { "a", "ship:et" }, { "b", "et:orbiter" }, { "push", 1 } },
				json{ { "id", "srbl" }, { "a", "et:left" }, { "b", "srb_l:side" }, { "push", 3 }, { "spin", 4 } },
				json{ { "id", "srbr" }, { "a", "et:right" }, { "b", "srb_r:side" }, { "push", 3 }, { "spin", 4 } } }) } };
		// [r19] (task 6.4) the sequence before Save: with it the ship is a stack launch (vdef::StackLaunch), and the
		// kit model stands its orbiter on its tail, upright on the pad (the hangar turns it when the sequence is written)
		d.extra["sequence"] = json::array ({
			json{ { "id", "release" }, { "label", "Release from the stand" }, { "do", { { "release", "stand" } } } },
			json{ { "id", "liftoff" }, { "label", "Ignite" }, { "do", { { "ignite", json::array ({ "ship", "srb_l", "srb_r" }) } } } },
			json{ { "id", "boosters" }, { "label", "Drop the boosters" }, { "auto", "stack:srb_l.tank:srb_solid <= 0" },
				{ "do", { { "separate", json::array ({ "srbl", "srbr" }) } } } },
			json{ { "id", "tank" }, { "label", "Drop the tank" }, { "do", { { "separate", "etsep" } } } },
			json{ { "id", "oms" }, { "label", "Fire the OMS" }, { "do", { { "ignite", json::array ({ "oms_engine", "oms_engine_m" }) } } } } });
		kit::Rewire (d, Cat ()); // (the stance made again with it, before Save tracks the edits)
		Save (d);
		REQUIRE (kit::FeedEngines (d, Cat (), { { "et", &et } }) == 3);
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
	constexpr double DG_RCS = 2.5e3, DG_RCS_FUEL = 600.0;                          // MAX_RCS_THRUST, RCS_FUEL_CAPACITY (at ISP)
	constexpr double AT_RCS = 7740.0, AT_RCS_ISP = 316 * 9.80665;                 // ORBITER_RCS_THRUST, ORBITER_RCS_ISP0
	constexpr double AT_OMS = 26700.0, AT_OMS_ISP = 316 * 9.80665;                // ORBITER_OMS_THRUST, ORBITER_OMS_ISP0
	// [r19] (task 6.3 fix 1) the stack's (Atlantis.h): ORBITER_MAX_PROPELLANT_MASS, TANK_EMPTY_MASS, TANK_MAX_PROPELLANT_MASS,
	// SRB_EMPTY_MASS, SRB_MAX_PROPELLANT_MASS, SRB_ISP0, SRB_ISP1
	constexpr double AT_ORBITER_FUEL = 11284.23 + 2162.622, AT_ET_DRY = 29937.0, AT_ET_PROP = 624252.0 + 104463.23;
	constexpr double AT_SRB_DRY = 87603.65, AT_SRB_PROP = 501673.161, AT_SRB_ISP = 2638.89, AT_SRB_ISP_SL = 2368.79;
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
	/// [r19] (task 6.3) the stack as the builder makes it: the ship, the external tank, a booster
	struct StackDefs { vdef::VesselDef ship, et, srb; };
	const StackDefs &StackBuilt ()
	{
		static StackDefs s;
		static bool made = false;
		if (!made) {
			s.et = CalibET ();
			Save (s.et);
			s.srb = CalibSRB ();
			Save (s.srb);
			s.ship = CalibShuttleStack (s.et);
			made = true;
		}
		return s;
	}
	double MainFuel (const vdef::VesselDef &d)
	{
		double m = 0;
		for (const vdef::Tank &t : d.tanks) if (kit::TankKind (d, Cat (), t) != "attitude") m += t.capacity;
		return m;
	}
	/// the thrusters a part (and its mirror twin) made, by their "from"
	std::vector<const vdef::Thruster *> FromParts (const vdef::VesselDef &d, const std::string &prefix)
	{
		std::vector<const vdef::Thruster *> out;
		for (const vdef::Thruster &t : d.thrusters) {
			const std::string f = t.extra.value ("from", std::string ());
			if (f.rfind (prefix, 0) == 0) out.push_back (&t);
		}
		return out;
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
	const std::vector<const vdef::Thruster *> ssme = FromParts (d, "ssme");
	REQUIRE (ssme.size () == 3);
	for (const vdef::Thruster *t : ssme) {
		INFO (t->id);
		CHECK (std::find (d.groups.main.begin (), d.groups.main.end (), t->id) != d.groups.main.end ());
		CHECK_THAT (t->thrust, WithinRel (AT_MAIN, WITHIN));
		CHECK_THAT (t->isp, WithinRel (AT_ISP_VAC, WITHIN));
		REQUIRE (t->ispRef);   // (at sea level: pRef 101.4 kPa)
		CHECK_THAT (t->pRef, WithinRel (101.4e3, 0.01));
		CHECK_THAT (*t->ispRef, WithinRel (AT_ISP_SL, WITHIN));
	}
}

// [r19] (task 5.3 fix 1) the attitude jets: the level's (tech.json "attitude"), each within 10 % of the stock ship's
TEST_CASE ("[r19] CalibDG's attitude jets are the DG's", "[r19][calib]")
{
	const vdef::VesselDef &d = Built (false);
	int jets = 0;
	for (const vdef::Thruster &t : d.thrusters) {
		if (t.tank != "rcs") continue;
		jets++;
		INFO (t.id);
		CHECK_THAT (t.thrust, WithinRel (DG_RCS, WITHIN));
		CHECK_THAT (t.isp, WithinRel (DG_ISP, WITHIN));
	}
	CHECK (jets == 16);
	REQUIRE (d.FindTank ("rcs"));
	INFO ("the attitude store " << d.FindTank ("rcs")->capacity << " kg (the DG's " << DG_RCS_FUEL << ")");
	CHECK_THAT (d.FindTank ("rcs")->capacity, WithinRel (DG_RCS_FUEL, WITHIN));
}

TEST_CASE ("[r19] CalibShuttle's attitude jets are Atlantis's", "[r19][calib]")
{
	const vdef::VesselDef &d = Built (true);
	int jets = 0;
	for (const vdef::Thruster &t : d.thrusters) {
		if (t.tank != "rcs") continue;
		jets++;
		INFO (t.id);
		CHECK_THAT (t.thrust, WithinRel (AT_RCS, WITHIN));
		CHECK_THAT (t.isp, WithinRel (AT_RCS_ISP, WITHIN));
	}
	CHECK (jets >= 16);
}

// [r19] (task 5.3 fix 1) the OMS: two kerosene engines (engine_kero_s, the kit's smallest) in the OMS pods. Their Isp is the
// Real level's kerosene, CALCULATED; their thrust is PINNED by the builder at Atlantis's 26 700 N (the kit has no ~25-30 kN
// orbital engine: the level calibrates a family, not which size is picked) - not a calibrated number
TEST_CASE ("[r19] CalibShuttle's OMS: Isp calculated, thrust pinned", "[r19][calib]")
{
	const vdef::VesselDef &d = Built (true);
	const std::vector<const vdef::Thruster *> oms = FromParts (d, "oms_engine");
	REQUIRE (oms.size () == 2);
	const std::vector<calc::Value> vals = calc::Values (d, Cat ());
	for (const vdef::Thruster *t : oms) {
		INFO (t->id);
		// the Isp: calculated from the level's kerosene family, not edited
		CHECK_THAT (t->isp, WithinRel (AT_OMS_ISP, WITHIN));
		const std::vector<std::string> ed = kit::Edited (d, "thrusters/" + t->id);
		CHECK (std::find (ed.begin (), ed.end (), std::string ("isp")) == ed.end ());
		// the thrust: Atlantis's, pinned (the author's number)
		CHECK_THAT (t->thrust, WithinRel (AT_OMS, WITHIN));
		CHECK (std::find (ed.begin (), ed.end (), std::string ("thrust")) != ed.end ());
		bool pinned = false;
		for (const calc::Value &v : vals) if (v.path == "thrusters/" + t->id && v.field == "thrust") pinned = v.pinned;
		CHECK (pinned);
	}
	// the engine's mass follows the pinned thrust: thrust / (the level's kerosene twr x g0)
	const vdef::Part *e = d.FindPart ("oms_engine");
	REQUIRE (e);
	const double twr = (*tech::Profile (tech::REAL))["families"]["kerosene"]["twr"].get<double> ();
	INFO ("the OMS engine's mass " << e->mass << " kg");
	CHECK_THAT (e->mass, WithinAbs (std::round (AT_OMS / (twr * 9.80665) * 10) / 10, 0.05));
}

TEST_CASE ("[r19] CalibShuttle is stable in pitch and yaw", "[r19][calib]")
{
	partsaero::Balance b = BalanceAt (Built (true), 0.0);
	INFO ("cg " << b.cg << ", pitch margin " << b.pitch.margin << " m, yaw margin " << b.yaw.margin << " m");
	CHECK (b.pitch.margin > 0);
	CHECK (b.yaw.margin > 0);
}

// The committed ships (flown by Scenario.CalibLift) are what the builder makes: CREATOR_CALIB=write writes them again
// [r19] (task 8.2) the speeds read-out (design 19, 8; partsaero::AirSpeeds, in the figures) against hand-computed values:
// - CalibDG: at 10 deg every lifting airfoil is below its stall (the flat plate's blend is 1 to 1e-6 there), so its cl is
//   its lift slope x 10 deg: wings 2 x 56.76 m2 x 2.133, body 62.2608 x 0.7952, nose 5.719 x 2, canopy 0.8795 x 2,
//   nacelles 2 x 1.6903 x 2: 311.606 /rad x 0.174533 = 54.3855 m2; the curves' peak 143.250 m2 at 27.9 deg (the wings'
//   stall at 27.64 deg, the blend's peak just after it; [r19] accfix C: 142.975 before the lifting body's post-stall normal
//   force, cd90 1.2, which adds its share of the blend there);
// - the stock DG's definition (Vessels/DGDef: table models): the wing's cl at 10 deg 0.494118 x 90 m2 = 44.4706 m2, its
//   peak 1.0 x 90 m2 at 20 deg;
// each speed is sqrt (2 m g0 / (1.225 x that)): landing at the empty mass, take-off and stall at the full mass.
// A ship with no lifting airfoil: none (the read-out says n/a)
TEST_CASE ("[r19] the speeds read-out: stall, take-off and landing", "[r19][calib]")
{
	auto speed = [](double m, double la) { return std::sqrt (2 * m * 9.80665 / (1.225 * la)); };
	{
		const vdef::VesselDef &d = Built (false);
		Figures fg = ComputeFigures (d);
		INFO ("CalibDG: empty " << fg.dry << " kg, full " << fg.full << " kg; stall " << fg.vStall << ", take-off " << fg.vTakeoff << ", landing " << fg.vLanding << " m/s");
		REQUIRE (fg.hasSpeeds);
		partsaero::Speeds sp = partsaero::AirSpeeds (vdef::Resolved (d), fg.full, fg.dry);
		CHECK_THAT (sp.liftArea, WithinRel (54.3855, 1e-4));
		CHECK_THAT (sp.liftAreaMax, WithinRel (143.250, 1e-4));
		CHECK_THAT (sp.aoaMax, WithinAbs (27.9, 0.051));
		CHECK_THAT (fg.vLanding, WithinRel (speed (fg.dry, 54.3855), 1e-4));
		CHECK_THAT (fg.vTakeoff, WithinRel (speed (fg.full, 54.3855), 1e-4));
		CHECK_THAT (fg.vStall, WithinRel (speed (fg.full, 143.250), 1e-4));
		CHECK_THAT (fg.vLanding, WithinAbs (58.9, 0.2)); // (11 800 kg; the sim's in Scenario.CalibLift: 58.0 m/s)
		CHECK_THAT (fg.vTakeoff, WithinAbs (86.3, 0.2)); // (25 297 kg)
	}
	{
		vdef::VesselDef g;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Vessels/DGDef/vessel.def", g, f));
		Figures fg = ComputeFigures (g);
		INFO ("DGDef: empty " << fg.dry << " kg, full " << fg.full << " kg; stall " << fg.vStall << ", take-off " << fg.vTakeoff << ", landing " << fg.vLanding << " m/s");
		REQUIRE (fg.hasSpeeds);
		CHECK_THAT (fg.vLanding, WithinRel (speed (fg.dry, 44.4706), 1e-4));
		CHECK_THAT (fg.vTakeoffLift, WithinRel (speed (fg.full, 44.4706), 1e-4));
		// [r19] (accfix C, M2) VR: its elevators' half sets it (the stock DG, full: the nose comes up at 159.5 m/s in the sim
		// with the stick fully back; the read-out's 155.5)
		CHECK_THAT (fg.vRotate, WithinAbs (155.5, 0.2));
		CHECK (fg.vTakeoff == fg.vRotate);
		CHECK_THAT (fg.vStall, WithinRel (speed (fg.full, 90.0), 1e-4));
	}
	{
		vdef::VesselDef n = Built (false);
		n.aero.airfoils.clear ();
		CHECK_FALSE (ComputeFigures (n).hasSpeeds);
	}
}

// [r19] design 19 acceptance fix group C (M2): VR waits for the elevators to raise the nose. The acceptance tester's DG
// lookalike (Tests/Kit/AccDGHome) read VR 77 m/s - the wing's lift at 10 deg - but its main wheels stand far ahead of its
// lift: with the stick fully back its nose comes up at about 134 m/s in the sim (Scenario.SpaceplaneRotate). VR now is
// the higher of the wing's speed and the elevators' (partsaero::RotateSpeed: the nose-up moment about the main wheels of
// the lift at the stand's angle of attack, the elevators fully up and the main thrust, against the weight's); the values
// below are Scenario.SpaceplaneRotate's (it flies them). No elevator: never; no nose wheel ahead: nothing to raise (0)
TEST_CASE ("[r19] accfix C: VR waits for the elevators to raise the nose", "[r19][calib]")
{
	vdef::VesselDef acc;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/AccDGHome/vessel.def", acc, f));
	struct Case { const char *name; const vdef::VesselDef *d; double vr, lift, rotate; } cases[] = {
		{ "AccDGHome", &acc, ACC_VR, 77.3, ACC_VR },
		{ "CalibDG", &Built (false), CDG_VR, 86.3, CDG_VROT },
	};
	for (const Case &c : cases) {
		Figures fg = ComputeFigures (*c.d);
		INFO (c.name << ": VR " << fg.vTakeoff << " m/s (the wing's " << fg.vTakeoffLift << ", the elevators' " << fg.vRotate << ")");
		REQUIRE (fg.hasSpeeds);
		CHECK_THAT (fg.vTakeoffLift, WithinAbs (c.lift, 0.2));
		CHECK_THAT (fg.vRotate, WithinAbs (c.rotate, 0.2));
		CHECK_THAT (fg.vTakeoff, WithinAbs (c.vr, 0.2));
		CHECK (fg.vTakeoff == std::max (fg.vTakeoffLift, fg.vRotate));
	}
	{ // no elevator: the nose never comes up
		vdef::VesselDef n = acc;
		n.aero.surfaces.erase (std::remove_if (n.aero.surfaces.begin (), n.aero.surfaces.end (), [](const vdef::Surface &s) { return s.type == "elevator"; }), n.aero.surfaces.end ());
		Figures fg = ComputeFigures (n);
		CHECK (fg.vRotate == partsaero::ROTATE_NEVER);
		CHECK (fg.vTakeoff == partsaero::ROTATE_NEVER);
	}
	{ // no gear to stand on: nothing to raise (the wing's VR)
		vdef::VesselDef n = acc;
		n.gear.sets.clear ();
		Figures fg = ComputeFigures (n);
		CHECK (fg.vRotate == 0);
		CHECK (fg.vTakeoff == fg.vTakeoffLift);
	}
}

// [r19] (task 8.2) the trim on Real and Future: a lifting panel's elevator trim is 0.6 of its elevator (partsaero::TrimShare;
// Legacy 0.3): CalibDG trims hands-off at 150 m/s at 3 km within the trim's travel (Scenario.CalibDGFlight)
TEST_CASE ("[r19] CalibDG's elevator trim is 0.6 of its elevator", "[r19][calib]")
{
	CHECK (partsaero::TrimShare (tech::LEGACY) == 0.15);
	CHECK (partsaero::TrimShare (tech::FUTURE) == 0.3);
	CHECK (partsaero::TrimShare (tech::REAL) == 0.3);
	for (bool shuttle : { false, true }) {
		const vdef::VesselDef &d = Built (shuttle);
		double elev = 0, trim = 0;
		for (const vdef::Surface &s : d.aero.surfaces) {
			if (s.type == "elevator") elev += s.area;
			if (s.type == "elevatortrim") trim += s.area;
		}
		INFO (d.className << ": elevators " << elev << " m2, trim " << trim << " m2");
		REQUIRE (elev > 0);
		CHECK_THAT (trim / elev, WithinRel (0.6, 1e-3));
	}
}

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
			std::ofstream out (file);
			REQUIRE (out);
			out << "// [r19] design 19 (task 5.3): " << (shuttle ? "CalibShuttle, the Shuttle-like orbiter on Real tech, built like Atlantis"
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

// [r19] (task 6.3; fix 1) the Shuttle-like stack's templates are sized like the Shuttle's, all calculated: the external tank's
// propellant from its inside volume (about 730 t, Atlantis's 728.7 t); the booster's from its solid region at Real's grain load
// (Atlantis's 501.7 t), its thrust the constant average that burns it in the template's 124 s at the Real solid Isp - its total
// impulse the Shuttle booster's (14.1 MN is Atlantis's peak: its thrust follows a profile; this motor burns at one thrust)
TEST_CASE ("[r19] the stack's tank and boosters are sized like the Shuttle's", "[r19][calib]")
{
	const StackDefs &s = StackBuilt ();
	REQUIRE (s.et.tanks.size () == 1);
	INFO ("the tank's propellant " << s.et.tanks[0].capacity << " kg");
	CHECK (kit::TankKind (s.et, Cat (), s.et.tanks[0]) == "hydrogen");
	CHECK_THAT (s.et.tanks[0].capacity, WithinRel (730e3, 0.02));
	REQUIRE (s.srb.thrusters.size () == 1);
	const vdef::Thruster &m = s.srb.thrusters[0];
	const double prop = s.srb.FindTank (m.tank)->capacity;
	INFO ("the booster's thrust " << m.thrust << " N (Isp " << m.isp << " m/s), propellant " << prop << " kg, burn " << prop * m.isp / m.thrust << " s");
	CHECK_THAT (prop, WithinRel (AT_SRB_PROP, 0.02));
	CHECK_THAT (prop * m.isp / m.thrust, WithinAbs (124.0, 0.5));
	CHECK_THAT (prop * m.isp, WithinRel (AT_SRB_PROP * AT_SRB_ISP, 0.10));
	CHECK (calc::IsCalculated (s.srb, Cat (), "thrusters/" + m.id, "thrust"));
	CHECK (kit::Edited (s.srb, "thrusters/" + m.id).empty ());   // (its gimbal the template's, its numbers calculated)
}

// [r19] (task 6.3 fix 1) the stack calibrated to Atlantis's (Atlantis.h, no payload) within 10 %: the lift-off mass, each stage's
// inert mass, and the ideal delta-v (the rocket equation, vacuum Isp: the boosters and the main engines together until the
// boosters burn out, their cases dropped, then the main engines on the tank's propellant left); the lift-off thrust holds the
// weight by at least 1.2 (sea-level Isp)
namespace {
	struct StackFig { double m0 = 0, dv1 = 0, dv2 = 0, twr = 0; };
	StackFig StackFigures (double orb, double etDry, double etProp, double srbDry, double srbProp, double srbIsp, double srbIspSl, double srbBurn,
		double ssmeT, double ssmeIsp, double ssmeIspSl, int nSsme = 3)
	{
		StackFig f;
		f.m0 = orb + etDry + etProp + 2 * (srbDry + srbProp);
		const double srbFlow = srbProp / srbBurn, ssmeFlow = nSsme * ssmeT / ssmeIsp;
		const double T = 2 * srbFlow * srbIsp + nSsme * ssmeT, flow = 2 * srbFlow + ssmeFlow;
		const double m1 = f.m0 - srbBurn * flow, m2 = m1 - 2 * srbDry, m3 = m2 - (etProp - srbBurn * ssmeFlow);
		f.dv1 = T / flow * std::log (f.m0 / m1);
		f.dv2 = ssmeIsp * std::log (m2 / m3);
		f.twr = (2 * srbFlow * srbIspSl + nSsme * ssmeT * ssmeIspSl / ssmeIsp) / (f.m0 * 9.80665);
		return f;
	}
}

TEST_CASE ("[r19] the calibration stack within 10 % of Atlantis's", "[r19][calib]")
{
	const StackDefs &s = StackBuilt ();
	// the stock stack (Atlantis.h; the boosters at one thrust for 124 s, as these)
	const StackFig at = StackFigures (AT_EMPTY + AT_ORBITER_FUEL, AT_ET_DRY, AT_ET_PROP, AT_SRB_DRY, AT_SRB_PROP, AT_SRB_ISP, AT_SRB_ISP_SL, 124.0,
		AT_MAIN, AT_ISP_VAC, AT_ISP_SL);
	// the built one: each piece's empty mass and propellant, its engines' numbers
	double own = 0;
	for (const vdef::Tank &t : s.ship.tanks) own += t.capacity;
	const double orb = vdef::ComputeMassProps (s.ship).mass, etDry = vdef::ComputeMassProps (s.et).mass, srbDry = vdef::ComputeMassProps (s.srb).mass;
	const vdef::Thruster &b = s.srb.thrusters[0];
	const double srbProp = s.srb.FindTank (b.tank)->capacity;
	const std::vector<const vdef::Thruster *> ssme = FromParts (s.ship, "ssme");
	REQUIRE (ssme.size () == 3);
	REQUIRE (b.ispRef);
	REQUIRE (ssme[0]->ispRef);
	const StackFig f = StackFigures (orb + own, etDry, s.et.tanks[0].capacity, srbDry, srbProp, b.isp, *b.ispRef, srbProp * b.isp / b.thrust,
		ssme[0]->thrust, ssme[0]->isp, *ssme[0]->ispRef);
	INFO ("Atlantis: lift-off " << at.m0 << " kg, delta-v " << at.dv1 << " + " << at.dv2 << " = " << at.dv1 + at.dv2 << " m/s, TWR " << at.twr);
	INFO ("built: lift-off " << f.m0 << " kg, delta-v " << f.dv1 << " + " << f.dv2 << " = " << f.dv1 + f.dv2 << " m/s, TWR " << f.twr
		<< "; inert: orbiter " << orb << ", tank " << etDry << ", booster " << srbDry << " kg");
	CHECK_THAT (at.dv1 + at.dv2, WithinAbs (10150, 10));   // (the review's figure, the same rule)
	CHECK_THAT (f.m0, WithinRel (at.m0, WITHIN));
	CHECK_THAT (orb, WithinRel (AT_EMPTY, WITHIN));
	CHECK_THAT (etDry, WithinRel (AT_ET_DRY, WITHIN));
	CHECK_THAT (srbDry, WithinRel (AT_SRB_DRY, WITHIN));
	CHECK_THAT (f.dv1 + f.dv2, WithinRel (at.dv1 + at.dv2, WITHIN));
	CHECK (f.twr >= 1.2);
}

// [r19] (task 6.3) the stack's wiring: the main engines burn the docked tank's propellant (the crossfeed Fill the tanks
// offers), the boosters drop by themselves once burnt out, and the OMS engines wait for a step of their own - so the
// ascent's main group is the three main engines, the OMS neither fed from the tank nor lit with them (Atlantis.cpp
// switches its main group from the main engines to the OMS likewise)
TEST_CASE ("[r19] the stack's main engines burn the tank, the OMS wait", "[r19][calib]")
{
	const StackDefs &s = StackBuilt ();
	const vdef::VesselDef &d = s.ship;
	const std::string tank = "et/" + s.et.tanks[0].id;
	for (const vdef::Thruster *t : FromParts (d, "ssme")) {
		INFO (t->id);
		CHECK (t->tank == tank);
		CHECK (t->extra.value ("feed", json ()) == json::array ({ tank }));
	}
	for (const vdef::Thruster *t : FromParts (d, "oms_engine")) CHECK (t->tank == "main");
	vdef::stack::Stack st;
	std::vector<vdef::stack::Step> steps;
	REQUIRE (vdef::stack::Read (d, st, steps, nullptr));
	REQUIRE (steps.size () == 5);
	auto ignites = [&](size_t i, const std::string &x) {
		for (const auto &e : steps[i].effects)
			if (e.op == "ignite" && std::find (e.targets.begin (), e.targets.end (), x) != e.targets.end ()) return true;
		return false;
	};
	CHECK ((steps[0].effects.size () == 1 && steps[0].effects[0].op == "release"));
	CHECK (ignites (1, "ship"));
	CHECK (ignites (1, "srb_l"));
	CHECK (ignites (1, "srb_r"));
	CHECK (ignites (4, "oms_engine"));                 // (held until the step: out of the main group while the tank burns)
	CHECK (ignites (4, "oms_engine_m"));
	CHECK (!ignites (1, "oms_engine"));
	CHECK (steps[2].autoWhen == "stack:srb_l.tank:" + s.srb.tanks[0].id + " <= 0");
	// the main engines mounted tilted up (the builder's), gimballing the Shuttle's 10.5 deg; the boosters' nozzles 8 deg (both the
	// level's and the template's defaults, not edits)
	for (const vdef::Thruster *t : FromParts (d, "ssme")) {
		INFO (t->id);
		const vdef::Placement P = vdef::PlacementOf (d, *d.FindPart (t->part));
		const Vec3 u = P.ApplyDir (t->dir);
		CHECK_THAT (u[1], WithinAbs (-std::sin (SSME_CANT * 3.14159265358979323846 / 180.0), 1e-3));
		CHECK (t->extra.value ("gimbal", json::object ()).value ("range", 0.0) == 10.5);
		const std::vector<std::string> ed = kit::Edited (d, "thrusters/" + t->id);
		CHECK (std::find (ed.begin (), ed.end (), std::string ("gimbal")) == ed.end ());
	}
	CHECK (s.srb.thrusters[0].extra.value ("gimbal", json::object ()).value ("range", 0.0) == 8.0);
	for (const vdef::VesselDef *v : { &s.ship, &s.et, &s.srb }) {
		INFO (v->className);
		std::vector<vdef::Finding> f;
		vdef::Validate (*v, f);
		for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	}
}

// [r19] (task 6.3) the committed stack (flown by Scenario.ShuttleToSpace) is what the builder makes: CREATOR_CALIB=write
TEST_CASE ("[r19] the calibration stack is what the builder makes", "[r19][calib]")
{
	const char *mode = getenv ("CREATOR_CALIB");
	const bool write = mode && std::string (mode) == "write";
	const StackDefs &s = StackBuilt ();
	for (const vdef::VesselDef *d : { &s.ship, &s.et, &s.srb }) {
		INFO (d->className);
		const std::string file = std::string (SOURCE_DIR) + "/Tests/Kit/" + d->className + "/vessel.def";
		if (write) {
			std::ofstream out (file);
			REQUIRE (out);
			out << "// [r19] design 19 (task 6.3): " << (d == &s.ship ? "CalibShuttleStack, the CalibShuttle orbiter on a shaped external tank and two shaped solid boosters"
				: d == &s.et ? "CalibShuttleStack/ET, the stack's external tank" : "CalibShuttleStack/SRB, the stack's solid boosters") << " (Real tech),\n"
				"// built from the Airframe templates and kit parts through the kit model (Tests/Creator.Calib.cpp); do not edit, write it again:\n"
				"// CREATOR_CALIB=write Creator.Calib \"[calib]\"\n" << vdef::Write (*d);
			continue;
		}
		vdef::VesselDef g;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (file, g, f));
		const json a = json::parse (vdef::ToJson (*d).dump ()), b = json::parse (vdef::ToJson (g).dump ());
		std::string diff = json::diff (b, a).dump ();
		if (diff.size () > 3000) diff = diff.substr (0, 3000) + " ...";
		INFO ("the builder's against the committed file (JSON patch): " << diff);
		CHECK (a == b);
	}
}

// [r19] (task 6.5) a stack a player builds from parts in the hangar draws there: a pod and a hydrogen engine as the
// ship, its engine fed from a shaped external tank docked under it (Fill the tanks offers the member's: a crossfeed),
// two shaped boosters on the tank. The hangar holds the stack's preview as the ship: Orbiter makes it (no error) and
// every part with a mesh, the ship's and each member's, has its mesh in it
TEST_CASE ("[r19] a stack built from parts in the hangar draws", "[r19][calib]")
{
	vdef::VesselDef et = CalibET (), srb = CalibSRB ();
	et.className = "Stack65/ET", srb.className = "Stack65/SRB";
	Save (et);
	Save (srb);
	vdef::VesselDef d;
	d.className = "Stack65";
	tech::Set (d, tech::REAL);
	const std::string pod = Add (d, { "Stock/pod", "20", "", "pod" }, kit::Attach ());
	Add (d, { "Stock/engine_h2_vac", "20", "", "engine" }, OnNode (pod, "aft"));
	d.docks.push_back (JointDock ("tank", Vec3{ 0, -1.2, 1.0 }, Vec3{ 0, -1, 0 }, Vec3{ 0, 0, 1 }));
	d.extra["stack"] = json{
		{ "members", json::array ({ json{ { "id", "et" }, { "class", "Stack65/ET" } },
			json{ { "id", "srb_l" }, { "class", "Stack65/SRB" } },
			json{ { "id", "srb_r" }, { "class", "Stack65/SRB" }, { "mirror", true } } }) },
		{ "joints", json::array ({ json{ { "id", "etsep" }, { "a", "ship:tank" }, { "b", "et:orbiter" }, { "push", 1 } },
			json{ { "id", "srbl" }, { "a", "et:left" }, { "b", "srb_l:side" }, { "push", 3 } },
			json{ { "id", "srbr" }, { "a", "et:right" }, { "b", "srb_r:side" }, { "push", 3 } } }) } };
	Save (d);
	REQUIRE (kit::FeedEngines (d, Cat (), { { "et", &et } }) >= 1);
	bool crossfed = false;
	for (const vdef::Thruster &t : d.thrusters) if (t.part == "engine" && t.tank == "et/" + et.tanks[0].id) crossfed = true;
	REQUIRE (crossfed);
	for (const vdef::VesselDef *v : { &d, &et, &srb }) {
		INFO (v->className);
		std::vector<vdef::Finding> f;
		vdef::Validate (*v, f);
		for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK (vdef::ToString (x));
	}
	stages::Model m = stages::Build (d, { { "et", &et }, { "srb_l", &srb }, { "srb_r", &srb } });
	for (const auto &x : m.problems) FAIL_CHECK (x);
	REQUIRE (m.pieces.size () == 4);
	for (bool pad : { false, true }) {
		INFO ((pad ? "on the pad" : "on the ground"));
		const vdef::VesselDef p = stages::Preview (m, [](const std::string &mb, const std::string &mesh) { return mb + "/" + mesh; }, pad);
		std::vector<vdef::Finding> f;
		vdef::Validate (p, f);
		for (auto &x : f) if (x.level == vdef::Finding::ERROR) FAIL_CHECK ("the preview: " << vdef::ToString (x)); // (Orbiter refuses it)
		size_t n = 0, drawn = 0;
		for (size_t i = 0; i < m.pieces.size (); i++) {
			const stages::Piece &P = m.pieces[i];
			REQUIRE (P.placed);
			for (const vdef::Part &q : vdef::Resolved (*P.def).parts) {
				if (q.mesh.empty () && q.mirrorOf.empty ()) continue;
				n++;
				const vdef::Part *x = p.FindPart (i == 0 ? q.id : P.id + "_" + q.id);
				if (x && (!x->mesh.empty () || !x->mirrorOf.empty ())) drawn++;
				else FAIL_CHECK ("not drawn: " << P.id << ": " << q.id);
			}
		}
		CHECK (n >= 5); // (the pod, the engine, the tank, two boosters)
		CHECK (drawn == n);
		// the shaped parts' meshes, as the hangar names a member's (from the ship's folder)
		CHECK (p.FindPart ("et_tank")->mesh.rfind ("et/gen/", 0) == 0);
		CHECK (p.FindPart ("srb_r_srb")->mesh.rfind ("srb_r/gen/", 0) == 0);
	}
}

// [r19] (task 5.3 fix 1) the fixture of Creator.Fittings19 (Tests/Creator/Fittings19: the Build inspector's cabin fittings
// field, calculated, typed and pinned, back to calculated): the DG body and its canopy on Future tech
TEST_CASE ("[r19] the cabin-fittings fixture is what the builder makes", "[r19][calib]")
{
	vdef::VesselDef d;
	d.className = "Fittings19";
	d.extra["meta"] = json{ { "title", "Cabin fittings: the DG body and canopy (Future tech)" } };
	tech::Set (d, tech::FUTURE);
	const std::string body = Add (d, { "Shapes/fuselage", "dg_body", "", "body" }, kit::Attach ());
	Add (d, { "Shapes/canopy", "dg_canopy", "", "canopy" }, OnSurface (d, body, Vec3{ 0, 10, DGZ + 5.83 }, Vec3{ 0, -1, 0 }, Vec3{ 0, 1, 0 }));
	Save (d);
	REQUIRE (calc::CrewCabin (d, Cat ()) == "body");
	const std::string file = std::string (SOURCE_DIR) + "/Tests/Creator/Fittings19/vessel.def";
	const char *mode = getenv ("CREATOR_CALIB");
	if (mode && std::string (mode) == "write") {
		std::ofstream out (file);
		REQUIRE (out);
		out << "// [r19] task 5.3 fix 1: Creator.Fittings19's ship, written by Tests/Creator.Calib.cpp (CREATOR_CALIB=write Creator.Calib \"[calib]\")\n" << vdef::Write (d);
		return;
	}
	vdef::VesselDef g;
	std::vector<vdef::Finding> f;
	REQUIRE (vdef::ParseFile (file, g, f));
	CHECK (json::parse (vdef::ToJson (d).dump ()) == json::parse (vdef::ToJson (g).dump ()));
}

// (hidden) the figures a tuning needs: CALIB_SHIP=shuttle for CalibShuttle
// [r19] (task 8.2 fix 1, hidden) what the speeds read-out costs an edit: ComputeFigures, partsaero::AirSpeeds alone and
// RunChecks, on CalibDG (7 lifting airfoils) and KitSixty (60 parts, 16 airfoils); mean over N calls [ms]
TEST_CASE ("[.speeds-time] the speeds read-out's cost", "[.speeds-time]")
{
	auto ms = [](auto &&f, int n) {
		auto t0 = std::chrono::steady_clock::now ();
		for (int i = 0; i < n; i++) f ();
		return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count () / n;
	};
	std::vector<std::pair<std::string, vdef::VesselDef>> ships;
	ships.push_back ({ "CalibDG", Built (false) });
	{
		vdef::VesselDef g;
		std::vector<vdef::Finding> f;
		REQUIRE (vdef::ParseFile (std::string (SOURCE_DIR) + "/Tests/Kit/KitSixty/vessel.def", g, f));
		ships.push_back ({ "KitSixty", g });
	}
	for (auto &[name, d] : ships) {
		const int N = 50;
		const vdef::VesselDef r = vdef::Resolved (d);
		double fig = ms ([&] { volatile double v = ComputeFigures (d).vTakeoff; (void)v; }, N);
		double sp = ms ([&] { volatile double v = partsaero::AirSpeeds (r, 2e4, 1e4).takeoff; (void)v; }, N);
		double chk = ms ([&] { volatile size_t v = RunChecks (d).size (); (void)v; }, N);
		WARN (name << " (" << d.parts.size () << " parts, " << d.aero.airfoils.size () << " airfoils): ComputeFigures " << fig << " ms, AirSpeeds " << sp
			<< " ms, RunChecks " << chk << " ms (mean of " << N << ")");
	}
}

TEST_CASE ("[.calib-print] the calibration ships' figures", "[.calib-print]")
{
	const char *which = getenv ("CALIB_SHIP");
	const std::string w = which ? which : "";
	vdef::VesselDef d;
	if (w == "et" || w == "srb") { d = w == "et" ? CalibET () : CalibSRB (); Save (d); }
	else if (w == "stack") { vdef::VesselDef et = CalibET (); Save (et); d = CalibShuttleStack (et); }
	else { d = w == "shuttle" ? CalibShuttle () : CalibDG (); Save (d); }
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
	for (const vdef::Thruster &t : d.thrusters) {
		Vec3 pos = t.pos, dir = t.dir;
		if (const vdef::Part *p = d.FindPart (t.part)) { vdef::Placement P = vdef::PlacementOf (d, *p); pos = P.Apply (t.pos), dir = P.ApplyDir (t.dir); }
		printf ("  thruster %s %.0f N isp %.0f at [%.2f %.2f %.2f] dir [%.3f %.3f %.3f] tank %s feed %s\n", t.id.c_str (), t.thrust, t.isp, pos[0], pos[1], pos[2],
			dir[0], dir[1], dir[2], t.tank.c_str (), t.extra.value ("feed", json ()).dump ().c_str ());
	}
	for (const vdef::Dock &k : d.docks) printf ("  dock %s [%.2f %.2f %.2f]\n", k.id.c_str (), k.pos[0], k.pos[1], k.pos[2]);
	printf ("  groups.main %s\n", json (d.groups.main).dump ().c_str ());
	for (const vdef::Airfoil &a : d.aero.airfoils) printf ("  airfoil %s %s area %.2f chord %.2f aspect %.2f ref [%.2f %.2f %.2f]\n", a.id.c_str (), a.orientation.c_str (), a.area, a.chord, a.aspect, a.ref[0], a.ref[1], a.ref[2]);
}
