// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// What a world is like, in a few lines: for the map's card, Object
// information and the trip's target list. A value is measured unless its
// planet's configuration says otherwise (Estimated, Assumed: lists of mass,
// size, temperature, air, surface, rotation; Utils/ExoKit writes them).
// =======================================================================

#ifndef __WORLDCARD_H
#define __WORLDCARD_H

#include "StarClass.h"
#include <string>
#include <vector>

class CelestialBody;
class Planet;
class Star;
class Vessel;

namespace worldcard {

	enum Source { MEASURED, ESTIMATED, ASSUMED };

	struct Row {
		std::string label, value;
		Source source = MEASURED;
	};
	const char *Name (Source s); ///< "", "Estimated", "Assumed"

	/// Star, size, gravity, temperature, air, surface, rotation (a star's or
	/// a black hole's: what it is)
	std::vector<Row> Rows (const CelestialBody *b);

	/// "1.09 g, 238 K" (~ before what was not measured); empty for a star
	std::string Short (const CelestialBody *b);
	/// "Nitrogen, 101 kPa (assumed)"
	std::string Air (const Planet *p);

	starclass::Class ClassOf (const Star *b);

	/// What a ship's hover engines lift at the world's surface, in its air,
	/// against what the ship weighs there now
	struct Hover {
		bool ok = false;     ///< it has hover engines, the world a surface
		double margin = 0.0; ///< thrust over weight, less 1
		double over = 0.0;   ///< mass too much to hover [kg] (0: none)
	};
	Hover HoverMargin (const Vessel *v, const CelestialBody *b);
	std::string Text (const Hover &h); ///< "+31%", "-18%, 2.7 t too heavy"
}

#endif // !__WORLDCARD_H
