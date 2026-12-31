// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// What a star is: from its spectral type (e.g. "K5III"), its temperature
// and luminosity where the type leaves it open, or a body's mass and radius
// (white dwarfs, neutron stars).
// =======================================================================

#ifndef __STARCLASS_H
#define __STARCLASS_H

#include <cstdint>
#include <string>

namespace starclass {

	enum Kind { // (in the order of a list by type)
		BLACK_HOLE, NEUTRON_STAR, WHITE_DWARF, WOLF_RAYET, SUPERGIANT, CARBON_STAR, GIANT, SUBGIANT,
		MAIN_SEQUENCE, SUBDWARF, RED_DWARF, BROWN_DWARF, UNKNOWN
	};

	struct Class {
		Kind kind = UNKNOWN;
		std::string type;           ///< short spectral type, e.g. "K5", "DZ8" (may be empty)
		std::string Label () const; ///< e.g. "K5 giant"
	};

	const char *Name (Kind k); ///< e.g. "white dwarf"

	/// The class of a star of spectral type spect (may be empty), effective
	/// temperature teff [K], luminosity lum [L_sun]. A type's luminosity
	/// class is not believed where the star is no larger than a dwarf.
	Class Classify (const char *spect, double teff, double lum);

	/// A compact body's kind by its mass [kg] and radius [m]
	/// (UNKNOWN: not compact)
	Kind Compact (double mass, double radius);

	/// The colour a star of temperature teff [K] is shown in: r, g, b 0..255
	/// (more saturated than the eye sees it, to tell them apart)
	void Tint (double teff, int rgb[3]);
}

#endif // !__STARCLASS_H
