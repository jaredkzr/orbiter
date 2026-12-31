// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "StarClass.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace starclass {

	const char *Name (Kind k)
	{
		static const char *n[] = { "black hole", "neutron star", "white dwarf", "Wolf-Rayet star", "supergiant", "carbon star", "giant", "subgiant",
			"main sequence", "subdwarf", "red dwarf", "brown dwarf", "" };
		return n[std::clamp ((int)k, 0, (int)UNKNOWN)];
	}

	std::string Class::Label () const
	{
		std::string n (Name (kind));
		return type.empty () ? n : n.empty () ? type : type + ' ' + n;
	}

	static char Letter (double teff)
	{
		static const struct { double t; char c; } s[] = { { 30000, 'O' }, { 10000, 'B' }, { 7400, 'A' }, { 6000, 'F' }, { 5250, 'G' }, { 3900, 'K' }, { 2300, 'M' } };
		for (auto &e : s) if (teff >= e.t) return e.c;
		return 'L';
	}

	Class Classify (const char *spect, double teff, double lum)
	{
		Class c;
		const char *s = spect ? spect : "";
		while (*s == ' ') s++;
		// (the digits after the letter; a range's or composite's first)
		auto number = [] (const char *p) {
			const char *e = p;
			while (isdigit ((unsigned char)*e) || (*e == '.' && isdigit ((unsigned char)e[1]))) e++;
			return std::string (p, e);
		};
		if (s[0] == 'N' && s[1] == 'S') { c.kind = NEUTRON_STAR; return c; }
		if (s[0] == 'D' && s[1] && strchr ("ABCOQZGFX", s[1])) {
			c.kind = WHITE_DWARF, c.type = std::string (s, 2) + number (s + 2);
			return c;
		}
		if (s[0] == 'W' && s[1] && strchr ("NCOR", s[1])) {
			c.kind = WOLF_RAYET, c.type = std::string (s, 2) + number (s + 2);
			return c;
		}
		if (s[0] == 'C' && (isdigit ((unsigned char)s[1]) || s[1] == '-')) {
			c.kind = CARBON_STAR, c.type = "C" + number (s + 1);
			return c;
		}
		bool sd = s[0] == 's' && s[1] == 'd';
		if (sd) s += 2;
		char l = 0;
		if (*s && strchr ("OBAFGKMLTY", *s)) l = *s, c.type = l + number (s + 1), s += c.type.size ();
		else if (teff > 0.0) l = Letter (teff), c.type = l;
		else return c;
		if (l == 'L' || l == 'T' || l == 'Y') { c.kind = BROWN_DWARF; return c; }

		// its radius against a main sequence star's of the temperature
		double x = teff / 5772.0, size = 0.0;
		if (teff > 0.0 && lum > 0.0) size = std::sqrt (lum) / (x * x) / std::pow (x, x > 1.0 ? 0.9 : 1.8);
		if (size > 0.0 && size < 0.05) { c.kind = WHITE_DWARF, c.type.clear (); return c; }

		// the luminosity class: the first roman numeral
		int lc = 0;
		for (; *s && !lc && *s != '+'; s++) {
			if (*s == 'V') lc = 5;
			else if (*s == 'I') lc = s[1] == 'V' ? 4 : s[1] != 'I' ? 1 : s[2] != 'I' ? 2 : 3;
		}
		if (sd) { c.kind = SUBDWARF; return c; }
		if (lc && lc < 4 && size > 0.0 && size < 1.5 && teff < 8000.0) lc = 5;
		if (!lc && size > 0.0) lc = size < 2.8 ? 5 : size < 6.0 ? 4 : lum > 2e4 ? 1 : 3;
		if (!lc) return c;
		c.kind = lc == 1 ? SUPERGIANT : lc < 4 ? GIANT : lc == 4 ? SUBGIANT : l == 'M' ? RED_DWARF : MAIN_SEQUENCE;
		return c;
	}

	Kind Compact (double mass, double radius)
	{
		const double MSUN = 1.98847e30;
		if (mass < 0.08 * MSUN || radius <= 0.0 || radius > 4e7) return UNKNOWN;
		return radius < 1e5 ? NEUTRON_STAR : WHITE_DWARF;
	}

	void Tint (double teff, int rgb[3])
	{
		static const double t[] = { 2500, 3500, 4600, 5700, 6800, 9000, 15000, 30000 };
		static const int c[][3] = { { 255, 80, 40 }, { 255, 110, 50 }, { 255, 170, 70 }, { 255, 230, 110 }, { 255, 250, 210 }, { 225, 235, 255 }, { 150, 185, 255 }, { 105, 145, 255 } };
		const int n = 8;
		int i = 0;
		while (i < n - 2 && teff > t[i+1]) i++;
		double f = std::clamp ((teff - t[i]) / (t[i+1] - t[i]), 0.0, 1.0);
		for (int k = 0; k < 3; k++) rgb[k] = (int)std::lround (c[i][k] + f * (c[i+1][k] - c[i][k]));
	}

} // namespace starclass
