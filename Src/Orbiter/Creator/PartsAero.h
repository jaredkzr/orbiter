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

} // namespace partsaero
} // namespace creator

#endif // !__CREATOR_PARTSAERO_H
