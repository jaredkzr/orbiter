// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Kinds of stars from their spectral types, temperatures, luminosities (StarClass.h)

#include <catch2/catch_test_macros.hpp>
#include "StarClass.h"

using namespace starclass;

static std::string L (const char *s, double t, double lum) { return Classify (s, t, lum).Label (); }

TEST_CASE ("Spectral types")
{
	CHECK (L ("G2V", 5772, 1.0) == "G2 main sequence");
	CHECK (L ("A0m...", 9598, 23.0) == "A0 main sequence");  // Sirius (no luminosity class)
	CHECK (L ("M5Ve", 2904, 1.6e-3) == "M5 red dwarf");      // Proxima Centauri
	CHECK (L ("M2Ib", 4036, 6e4) == "M2 supergiant");        // Betelgeuse
	CHECK (L ("K1.5III", 4392, 180) == "K1.5 giant");
	CHECK (L ("K0II-IIIvar", 4600, 700) == "K0 giant");
	CHECK (L ("F5IV-V", 6583, 7) == "F5 subgiant");          // Procyon
	CHECK (L ("O9.5Ib SB", 29000, 2e5) == "O9.5 supergiant");
	CHECK (L ("B1.5IV+...", 25000, 3e4) == "B1.5 subgiant");
	CHECK (L ("DZ8", 6511, 2e-4) == "DZ8 white dwarf");      // van Maanen's Star
	CHECK (L ("WN...", 50000, 1e5) == "WN Wolf-Rayet star");
	CHECK (L ("C7Iab", 3350, 2000) == "C7 carbon star");
	CHECK (L ("sdM1", 3570, 0.012) == "M1 subdwarf");        // Kapteyn's Star
	CHECK (L ("M8V", 2566, 5.5e-4) == "M8 red dwarf");       // TRAPPIST-1
	CHECK (L ("T6", 0, 0) == "T6 brown dwarf");
}

TEST_CASE ("Kinds a spectral type leaves open")
{
	CHECK (L ("K0", 5200, 0.5) == "K0 main sequence");
	CHECK (L ("G5", 5100, 14) == "G5 subgiant");
	CHECK (L ("K0", 5000, 80) == "K0 giant");
	CHECK (L ("K0III", 5100, 0.5) == "K0 main sequence");    // (a giant no larger than a dwarf: not believed)
	CHECK (L ("", 3800, 1e5) == "M supergiant");
	CHECK (L ("", 28500, 3e4) == "B main sequence");         // S2
	CHECK (L ("", 6500, 2e-4) == "white dwarf");
	CHECK (L ("NS", 1e6, 0.1) == "neutron star");
	CHECK (L ("", 0, 0) == "");
}

TEST_CASE ("Compact bodies by mass and radius")
{
	CHECK (Compact (2.8e30, 1.2e4) == NEUTRON_STAR);
	CHECK (Compact (2.0e30, 5.8e6) == WHITE_DWARF);
	CHECK (Compact (1.99e30, 6.96e8) == UNKNOWN);
	CHECK (Compact (1.79e29, 8.3e7) == UNKNOWN);             // TRAPPIST-1
	CHECK (Compact (5.97e24, 6.37e6) == UNKNOWN);            // a planet
}

TEST_CASE ("Colours: red to blue")
{
	int m[3], g[3], b[3];
	Tint (2000, m), Tint (5772, g), Tint (40000, b);
	CHECK (m[0] > 2 * m[2]);
	CHECK (g[0] > g[2]);
	CHECK (b[2] > 2 * b[0]);
}
