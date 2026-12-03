// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [r19] Creator mode: calculated numbers on Real and Future ships (design 19,
// sections 8 and 9).
//
// On a ship of tech level Real or Future (Tech.h) some numbers are worked out
// from the ship rather than copied from the kit:
// - an engine's thrust: its family's thrust in the level's profile, scaled by
//   the kit's ratio of the engine's size to the family's reference size (the
//   size whose kit thrust is nearest the profile's), so sizes keep their ratios;
//   a solid's: propellant x Isp (vacuum) / burn time;
// - an engine's mass: its thrust / (twr x g0) (the profile's twr, else kit.json's);
// - a tank's capacity: inside volume x fill (the part's, else 0.95; a shape's
//   inside tank its own, else 0.85 as at every level) x density (kit.json's
//   propellants), to the kg; a solid's: volume x 0.9 x 1750;
// - landing gear: spring = ship mass x springPerKg, damping = ship mass x
//   dampPerKg, shared by the set's points;
// - a shape's structure mass: area x tech::Areal + frames, as the generator's
//   rule (its mass scaled by the level's areal mass over Legacy's); [r19] (task 6.3
//   fix 1) a shape holding a solid motor weighs at least its case and nozzle,
//   the profile's solid.caseFraction x its propellant, and its grain fills the
//   profile's solid.loadFraction of the region (Legacy 0.9);
// - [r19] (task 5.3) the crew cabin's fittings (CrewCabin): its cabin volume x
//   the profile's cabin.fittingsPerM3, added to the part's mass at the cabin's
//   centre (kit::CabinCentroid; the part's cg moves), its kit key's "fittings"
//   (a calculated value of field "fittings": pinned when typed, PinFittings).
// A field tagged edited (kit::Edited: "pinned") is kept, and what follows from
// it follows it (a pinned thrust gives the engine's mass). The kit model runs
// Apply at the end of every Rewire, and TrackEdits compares with these values
// (not the kit's) on such a ship, so a calculated number is not an edit.
// Legacy ships are never touched.
//
// Pure: no session, no Orbiter dependency (Tests/Creator.Kit.cpp).
// =======================================================================

#ifndef __CREATOR_CALC_H
#define __CREATOR_CALC_H

#include "Tech.h"
#include <string>
#include <vector>

namespace creator {
namespace kit { class Catalogue; }
namespace calc {

	/// [r19] A solid motor's numbers (one formula for the kit model and these rules): its propellant from
	/// the volume it fills [kg], and its thrust [N] from the propellant, Isp in vacuum [m/s] and burn time [s]
	constexpr double SOLID_FILL = 0.9, SOLID_DENSITY = 1750.0;
	inline double SolidPropellant (double volume) { return volume * SOLID_FILL * SOLID_DENSITY; }
	inline double SolidThrust (double propellant, double ispVac, double burn) { return burn > 0 ? propellant * ispVac / burn : 0.0; }
	/// [r19] (task 6.3 fix 1) a shape's solid region on a Real or Future ship: its grain fills the profile's
	/// solid.loadFraction of the region (a bored grain; Legacy SOLID_FILL), and the motor's case and nozzle weigh its
	/// solid.caseFraction x the propellant (0 on Legacy: the shape's shell is its mass)
	double SolidLoad (tech::Level level);
	double SolidCaseFraction (tech::Level level);
	inline double SolidPropellant (tech::Level level, double volume) { return volume * SolidLoad (level) * SOLID_DENSITY; }

	/// A calculated value: where ("parts/<id>", "thrusters/<id>", "tanks/<id>", "gear/sets/<id>"),
	/// which field ("mass", "thrust", "capacity"; a gear set's "stiffness" and "damping" are its points')
	struct Value { std::string path, field; double value = 0; bool pinned = false; };

	/// The calculated values of a Real or Future ship, each from the ship as it is (pinned values kept as
	/// they are and followed); none on a Legacy ship
	std::vector<Value> Values (const vdef::VesselDef &def, const kit::Catalogue &cat);
	/// The calculated values put into the ship (pinned fields skipped). Returns how many fields changed
	/// (0 on a Legacy ship: it is not touched)
	int Apply (vdef::VesselDef &def, const kit::Catalogue &cat);
	/// Whether a field is calculated on this ship (Real or Future, and a rule makes it)
	bool IsCalculated (const vdef::VesselDef &def, const kit::Catalogue &cat, const std::string &path, const std::string &field);
	/// Another tech level: set, the ship's elements made again, every calculated number recalculated
	/// (pinned numbers stay); back to Legacy, the calculated part values go back to the kit's. One edit
	/// (the caller commits it as one undo step). False: the level is the ship's already
	bool SetLevel (vdef::VesselDef &def, const kit::Catalogue &cat, tech::Level level);
	/// The question to ask before SetLevel
	std::string SetLevelQuestion (tech::Level level);

	/// [r19] (task 5.3) The shape part whose cabin region is the crew's place on a Real or Future ship (its fittings
	/// mass, below): the first with a cabin, unless a kit part makes the crew's place (a pod: it has its own). "" none
	std::string CrewCabin (const vdef::VesselDef &def, const kit::Catalogue &cat);
	/// [r19] (task 5.3) The cabin's fittings typed (kg): kept (pinned) until kit::BackToKit (part, "fittings"). False:
	/// the part is not the crew cabin
	bool PinFittings (vdef::VesselDef &def, const kit::Catalogue &cat, const std::string &part, double kg);

} // namespace calc
} // namespace creator

#endif // !__CREATOR_CALC_H
