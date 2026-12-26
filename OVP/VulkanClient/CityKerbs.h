// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The fine map of a city's streets near the camera: their geometry and marks
// on a grid of texels (CityField FineMap; tilecity.glsl CityStreets reads it).
// Without the client, for the check of the maps (Tests/Cities.Kerbs.cpp).

#ifndef __CITYKERBS_H
#define __CITYKERBS_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace city {

/// how a street of a city's map is marked (tilecity.glsl CityStreets): 1 plain, 2 a middle line, 3 one-way
/// lanes, 4 two-way lanes, 5 motorway, 6 rails, 7 a tram's rails in a street, 8 paved, 9 service; 0: made up
inline int MarkCode (int cls, int flags, int lanes, double width)
{
	const bool oneway = flags & 1, us = flags & 32;
	switch (cls) {
	case -1: return 0;
	case 0: case 9: return 5;
	case 1: case 2: case 3: case 4: case 10:
		if (oneway) return width >= 6.4 ? 3 : 1;
		return width >= 12.0 || lanes >= 4 ? 4 : 2;
	case 5: return us && !(flags & 8) && !oneway ? 2 : oneway && lanes >= 2 ? 3 : 1;
	case 6: return 1;
	case 7: return 8;
	case 8: return 9;
	case 12: case 13: return 6;
	default: return 7;
	}
}

/// A piece of a street on the map [m]: half its width, its pavement, from its ends to the edge of the
/// asphalt it meets, along its way; its code: bits 0-3 MarkCode, 4-6 the pavement's width [0.6 m; 7:
/// paved on up to the houses], 7 American rules
struct Kerb { double ax, ay, bx, by, hw, walk, ja, jb, s; int kind, na, nb, code; };

inline int KerbCode (int mark, double walk, bool us)
{
	return mark | std::clamp ((int)std::lround (walk / 0.6), 0, 6) << 4 /* (the map knows the distance from the kerb up to 4 m) */ | (us ? 128 : 0);
}

const double KERB_CUT = 1.5e4; ///< ja, jb from this on: cut off there (at a player's base), straight across
const double KERB_PAST = 1.5; ///< [m] a pavement's distances go on this far past it, where no other street's are

/// The streets on N x N texels, size [m] wide, (0, 0) in the middle: fine (4 bytes a texel, cleared): r the
/// distance into the asphalt from its edge (-4 to 12 m; 0: no street), g along the street from the next
/// junction (0 to 32 m), b half the width (0 to 16 m in the lower half, avenues in the upper), a along the
/// street, up and down with a period of 12 m; code: every fourth byte the street's code
inline void RasterKerbs (const std::vector<Kerb> &near, int N, double size, uint8_t *fine, uint8_t *code)
{
	const size_t NN = (size_t)N * N;
	const double px = size / N, H = 0.5 * size;
	std::vector<float> in (NN, -4.0f);
	std::vector<uint8_t> own (NN, 0);
	auto b8 = [](double v) { return (uint8_t)std::clamp ((int)std::lround (v * 255.0), 0, 255); };
	// (a street's distances as far as its own pavement: beside a wide one a narrow one's. Then on past it where
	// there is nothing: the map read between a texel with a street and one without gave little triangles of
	// pavement, and a steep, ragged edge)
	// (passes: 0 the streets, 1 those for walking, up to the others' pavements and not into their asphalt, 2 on past them)
	for (int pass = 0; pass < 3; pass++) for (const Kerb &e : near) {
		double ux = e.bx - e.ax, uy = e.by - e.ay, l2 = ux * ux + uy * uy, len = std::sqrt (l2);
		const bool tram = (e.code & 15) == 7;
		if (pass && tram) continue;
		if (pass < 2 && pass != ((e.code & 15) == 8)) continue;
		const double walk = e.code & 15 ? std::min (4.0, e.walk + 0.7 + (pass == 2 ? KERB_PAST : 0.0)) : 4.0;
		double ext = e.hw + walk + px;
		int x0 = std::max (0, (int)std::floor ((std::min (e.ax, e.bx) - ext + H) / px)), x1 = std::min (N - 1, (int)std::ceil ((std::max (e.ax, e.bx) + ext + H) / px));
		int y0 = std::max (0, (int)std::floor ((std::min (e.ay, e.by) - ext + H) / px)), y1 = std::min (N - 1, (int)std::ceil ((std::max (e.ay, e.by) + ext + H) / px));
		for (int y = y0; y <= y1; y++)
			for (int x = x0; x <= x1; x++) {
				double qx = (x + 0.5) * px - H - e.ax, qy = (y + 0.5) * px - H - e.ay;
				const double t_ = l2 > 0.0 ? (qx * ux + qy * uy) / l2 : 0.0, t = std::clamp (t_, 0.0, 1.0);
				if ((t_ < 0.0 && e.ja > KERB_CUT) || (t_ > 1.0 && e.jb > KERB_CUT)) continue;
				double c = std::hypot (qx - t * ux, qy - t * uy), d = e.hw - c;
				size_t i = (size_t)y * N + x;
				uint8_t *p = fine + i * 4, &k = code[i * 4];
				if (tram && c < 1.5 && in[i] > 0.0f) { // (r: 12 m less the distance from the rails' middle)
					p[0] = b8 ((16.0 - c) / 16.0);
					k = (uint8_t)((k & 0xf0) | 7);
					continue;
				}
				if (d <= in[i] || d < -walk || (pass == 1 && own[i] == 1) || (pass == 2 && own[i])) continue;
				in[i] = (float)d;
				if (pass < 2) own[i] = (uint8_t)(pass + 1);
				double al = std::clamp (std::min (e.ja + t * len, e.jb + (1.0 - t) * len), 0.0, 32.0);
				double w = e.s + t * len;
				if (!(e.code & 15)) w = std::min (e.ja + t * len, e.jb + (1.0 - t) * len);
				w -= 12.0 * std::floor (w / 12.0);
				p[0] = b8 ((d + 4.0) / 16.0);
				p[1] = b8 (al / 32.0);
				p[2] = b8 ((e.kind ? 0.5 : 0.0) + std::min (e.hw, 15.9) / 32.0);
				p[3] = b8 (w < 6.0 ? w / 6.0 : 2.0 - w / 6.0);
				k = (uint8_t)(tram ? (e.code & 0xf0) | 6 : e.code);
			}
	}
}

} // namespace city

#endif // !__CITYKERBS_H
