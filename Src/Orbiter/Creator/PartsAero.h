// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [shape-edit] Creator mode: "From the parts" aerodynamics and the balance
// check (design 5, 3.4, decision 2; milestone M4b).
//
// A ship built from parts or shapes flies with real balance, worked out
// from where its wings and fins actually are; nothing is forced stable:
// - each wing or tail shape (a panel) gives one airfoil at its own centre of
//   pressure (the quarter chord of its mean chord), its area, its aspect
//   (as a pair: the hull is a mirror plane) and its lift slope (Helmbold);
//   one lifting "vertical" (its lift normal mostly along y) or one giving
//   side force "horizontal";
// - each fuselage or body of revolution gives slender-body lift (2 x its
//   largest cross-section per radian) where its cross-section grows from
//   its nose, in pitch and in yaw;
// - a panel's control surface cuts are elevators and ailerons (lifting
//   panels) or rudders (fins), at their hinge lines.
// The airfoils carry "generated": "parts" and are made again whenever the
// kit model rewires the ship. Ships made from a mesh keep "From the shape"
// (forced stable, VESSEL::GetAutoAero): untouched here.
//
// The balance check: the margin is the distance from the centre of gravity
// back to the neutral point (the lift-slope-and-area weighted centre of
// pressure), in metres and as a share of the wings' mean chord (a finned
// rocket: of its length), in pitch and in yaw. Balanced at 5 % or more,
// marginal from 0 to 5 %, unstable ahead. Orbiter puts propellant at the
// centre of gravity, so full and empty tanks give the same margin.
//
// Balance it for me (one edit, it says what it did; never applied unasked):
// - a winged ship: the main wing slides along its hull until the margin is
//   5 %; if it cannot go far enough, the tail (the aft lifting panel, the
//   fin for yaw) grows, up to 1.6 times; then it says what is still
//   missing;
// - a finned rocket: its fins go to the aft end of their hull, then grow.
// Pure: no session (unit tested: Tests/Creator.Kit.cpp).
// =======================================================================

#ifndef __CREATOR_PARTSAERO_H
#define __CREATOR_PARTSAERO_H

#include "Kit.h"
#include "Tech.h"

namespace creator {
namespace partsaero {

	/// The ship should fly on "From the parts": it has a wing or fin shape, and its airfoils are none
	/// or all made from the parts
	/// [flights] cat: kit fins count too (their part files' airfoil and control blocks)
	bool Uses (const vdef::VesselDef &def, const kit::Catalogue *cat = nullptr);
	/// The airfoils, control surfaces and body cross sections made from the parts (the old ones made
	/// from the parts replaced). False: nothing to make them from. [flights] cat: also the kit's fins
	/// (an airfoil each from its "airfoil" block) and steerable fins (a control surface from its
	/// "control" block, driven by its "steer" animation, neutral at 0.5)
	bool Make (vdef::VesselDef &def, const kit::Catalogue *cat = nullptr);

	struct Axis {
		bool valid = false;
		double np = 0;        // the neutral point's z (design frame) [m]
		double margin = 0;    // cg z - np z [m] (> 0: behind the CG: stable)
		double ref = 1;       // the length the share is of [m]
		double share = 0;     // margin / ref
	};
	struct Balance {
		bool valid = false;
		Axis pitch, yaw;
		double cg = 0;        // the CG's z [m]
		std::string state;    // balanced | marginal | unstable
		std::string text;     // in plain words
		std::string worst;    // "pitch" | "yaw"
		double share = 0;     // the worse share
	};
	constexpr double BALANCED = 0.05;  // 5 % of the mean chord

	/// The balance of a ship flying on "From the parts" (invalid: no such airfoils)
	Balance Check (const vdef::VesselDef &def, const vdef::AutoInertia &autoInertia = nullptr);
	/// Balance it for me: one change (see above); said: what it did, or why it could not.
	/// True: balanced now
	bool BalanceForMe (vdef::VesselDef &def, const kit::Catalogue &cat, std::string &said, const vdef::AutoInertia &autoInertia = nullptr);

	/// Helmbold's lift slope of a wing of aspect A [1/rad]
	double LiftSlope (double aspect);
	/// [r19] A lifting body's lift slope (a loft flagged liftingBody on a Real or Future ship): this times Helmbold's at its
	/// planform's aspect (span^2 / area). Task 5.3 tuned it 1.0 -> 1.5, so CalibShuttle's lift at 5 degrees comes within
	/// 10 % of Atlantis's (0.891 at 1.0) and CalibDG's stays within 10 % of the DG's
	constexpr double BODY_LIFT_SLOPE_SCALE = 1.5;
	/// [r19] (task 5.3) Where along its mean chord a panel's lift acts on a Real or Future ship, as a share of the
	/// mean chord aft of its leading edge, from the pair's aspect ratio: a quarter for an ordinary wing (aspect 3 and
	/// more), half for a slender one (aspect 1 and less: slender-wing theory), a smooth blend between. Legacy ships
	/// keep a quarter
	double CpShare (double aspect);
	/// [r19] (task 8.2) A lifting panel's elevator trim, as a share of its control cut's area (the elevator is half of
	/// it): Legacy 0.15 (the trim 0.3 of the elevator), Real and Future 0.3 (0.6 of the elevator). The parts' airfoils
	/// have no pitching moment of their own, so a stable ship needs the elevator in proportion to its lift; at 0.15
	/// CalibDG trimmed at 150 m/s at 3 km only with the trim at its stop (Scenario.CalibDGFlight), and could not trim
	/// on its approach (the stick held 0.21 more at 100 m/s); at 0.3 both are within the trim's travel
	constexpr double TRIM_SHARE_LEGACY = 0.15, TRIM_SHARE = 0.3;
	inline double TrimShare (tech::Level level) { return level == tech::LEGACY ? TRIM_SHARE_LEGACY : TRIM_SHARE; }

	/// [r19] (task 8.2) The speed read-outs (design 19, 8: stall, take-off and landing speeds), from the ship's own
	/// airfoil models (the lifting - "vertical" - airfoils' flat-plate or table curves, as the runtime evaluates them;
	/// any ship, every tech level: a read-out only) at sea-level density. The gear changes no lift in these models, so
	/// "gear down" is the same lift:
	/// - landing speed: the speed at which the lift at SPEED_AOA_DEG equals the weight at the landing mass (the empty
	///   ship: there is no reserve rule) - Scenario.CalibLift's definition, measured there in the sim;
	/// - take-off (rotation) speed: the same at the take-off mass (tanks full);
	/// - stall speed: the speed at which the most lift the curves give (their peak over 0..90 degrees: the flat plate's
	///   blend has one) equals the weight at the take-off mass.
	/// Invalid (the read-out shows "n/a"): no lifting airfoil with an area, or no lift at SPEED_AOA_DEG
	constexpr double SPEED_AOA_DEG = 10.0;
	constexpr double SEA_LEVEL_DENSITY = 1.225; // [kg/m^3] (ISA)
	struct Speeds {
		bool valid = false;
		double stall = 0, takeoff = 0, landing = 0; // [m/s]
		double liftArea = 0;                        // sum of cl x area at SPEED_AOA_DEG [m^2]
		double liftAreaMax = 0, aoaMax = 0;         // the peak's [m^2] and its angle of attack [deg]
	};
	/// The lifting airfoils' sum of cl (aoa) x area [m^2] (table models: their first Mach row, linear)
	double LiftArea (const vdef::VesselDef &def, double aoaDeg);
	Speeds AirSpeeds (const vdef::VesselDef &def, double takeoffMass, double landingMass);

	/// [r19] (accfix C, M2) The speed at which the elevators, fully up (the stick fully back; the trim neutral), raise the
	/// nose about the main wheels on the runway - the other half of VR, which the wing's lift (AirSpeeds) does not see: a
	/// DG lookalike whose main wheels stood far ahead of its lift needed 120 m/s with the trim wound full, its VR read 77.
	/// The ship stands on the touchdown set the runtime picks as it starts (the first whose `when` holds with its animations
	/// at their start states, else the fallback set; seen from the side, the edge of their lower hull under the centre of
	/// gravity: its forward end the nose wheel, its aft end the main wheels; that line the ground, level), sea-level air, its main engines full (sea-level thrust); at that speed the nose-up
	/// moment about the main wheels of the lifting airfoils' lift (at the stand's angle of attack, as AirSpeeds reads their
	/// curves), of the elevators' lift and drag (as the runtime applies a control surface's) and of the main thrust equals
	/// the weight's and the main wheels' rolling friction's (the mass given, at the centre of gravity cg, design frame;
	/// their mu_lng, on the weight the air does not hold). The wheels roll: a force's upward part turns about their
	/// contact, its part along the runway about the centre of gravity's height (the whole ship speeds up: thrust through
	/// the centre of gravity raises no nose). The stand as the nose wheel lifts: its strut at its length, the main
	/// wheels' pressed by the weight the air does not hold. Within 10 % of the sim (the stick held fully back from brake
	/// release, Scenario.SpaceplaneRotate: AccDGHome 128 against 133 m/s, CalibDG 81 against 88; the stock DG, full, 155
	/// against 159.5). def: resolved (design frame).
	/// 0: nothing to raise (no nose wheel ahead of the main wheels and the centre of gravity, or it rises standing still);
	/// ROTATE_NEVER: the elevators can never raise it (none, or their moment does not grow with the speed)
	constexpr double ROTATE_NEVER = -1.0;
	double RotateSpeed (const vdef::VesselDef &def, double mass, const vdef::Vec3 &cg);

} // namespace partsaero
} // namespace creator

#endif // !__CREATOR_PARTSAERO_H
