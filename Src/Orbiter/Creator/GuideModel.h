// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [guided] Creator mode: the guide of the Guided level (design 5, 1 and
// 1.1; M11). Pure: the steps a newcomer takes, each with its condition
// worked out from the ship (and a few facts the hangar knows: thrust to
// weight, flights flown), the workbench it is done in, a plain sentence
// of what to do. Skipped steps and a hidden guide are kept with the ship
// (meta.guide, an editor's key). The guide card: GuideUI.cpp.
// =======================================================================

#ifndef __CREATOR_GUIDEMODEL_H
#define __CREATOR_GUIDEMODEL_H

#include "VesselDef.h"
#include <set>
#include <string>
#include <vector>

namespace creator {
namespace kit { class Catalogue; }
namespace guide {

	/// The workbenches, as stages::Bench (the rail's order); NONE: wherever the pilot is
	enum Where { BUILD = 0, SYSTEMS, STAGES, COCKPIT, FLIGHTS, NONE = -1 };

	/// What the hangar knows besides the definition
	struct Facts {
		double twr = 0;          // the main engines' thrust to weight at lift-off (0: not known)
		int flights = 0;         // test flights flown
		bool staged = false;     // a stack or a sequence (or a decoupler)
		int versions = 0;        // [r19] the definitions flown: the flights' distinct hashes (a spaceplane's "again": a second, edited)
		int balanced = -1;       // [r19] partsaero::Check's margin at 5 % or more, as the Checks list has it (with the parts' solids):
		                         //   1 yes, 0 no; -1 not known (worked out here from the definition alone)
	};

	struct Step {
		std::string id, title, text;
		int where = NONE;
		bool optional = false;
		bool done = false;
		bool skipped = false;
	};

	/// The steps for this ship, in order (a ship built from kit parts, or one
	/// made from a mesh); the optional ones appear when the ship calls for them
	std::vector<Step> Steps (const vdef::VesselDef &def, const kit::Catalogue *cat, const Facts &f);
	/// The step to do now (-1: all done or skipped): [impl18] an optional step is passed once the ship has
	/// flown (the "fly" step after it met)
	int Current (const std::vector<Step> &steps);
	/// The guide's name for this ship ("Building from parts", "A ship from a mesh", "Building a spaceplane")
	std::string Title (const vdef::VesselDef &def, const kit::Catalogue *cat);

	// ---- [r19] a spaceplane (design 19, 7.6) ------------------------------------
	// "New ship" asks Spaceplane or Rocket; a spaceplane is kept with the ship as the editor's key
	// creator.kind "spaceplane" (a rocket has none: every ship made before it is one). Its steps, in order:
	// plane.fuselage (a loft with a cabin), plane.wings (a wing panel and its mirror twin), plane.tail (a
	// tail panel), plane.engines (a main engine with a tank, or a member's: a crossfeed), plane.gear (three
	// touchdown points from gear parts), plane.balance (Facts::balanced), plane.fly (a flight), plane.again
	// (a second definition flown: Facts::versions)

	bool Spaceplane (const vdef::VesselDef &def);
	void SetSpaceplane (vdef::VesselDef &def, bool plane = true);

	// ---- kept with the ship (meta.guide: {"skipped": [ids], "hidden": true}) --

	std::set<std::string> Skipped (const vdef::VesselDef &def);
	bool Hidden (const vdef::VesselDef &def);
	void Skip (vdef::VesselDef &def, const std::string &id, bool skip = true);
	void Hide (vdef::VesselDef &def, bool hide);

} // namespace guide
} // namespace creator

#endif // !__CREATOR_GUIDEMODEL_H
