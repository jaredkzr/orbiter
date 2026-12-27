// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "TerrainDetail.h"
#include "Planet.h"
#include "Base.h"
#include "Cities.h"
#include "ProcTerrain.h"
#include "elevmgr.h"
#include "PlayaMap.h"
#include "GroundFilter.h"
#include "Log.h"
#include <chrono>
#include <memory>
#include <map>
#include <functional>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <atomic>
#include <cassert>
#include <cctype>
#include <cstdio>

namespace {

	const double PLAYA_FLAT = 0.95; // amplitude reduction on full playa
	const double PLAYA_FADE = 0.8;  // fade (pebbles, craters, micro relief) reduction on full playa

	// The noise is defined so that a GPU can evaluate the same function
	// (32-bit integer hash, exact octave rotations): the Vulkan client's
	// tile shader continues it below the resolution of its meshes.

	inline uint32_t Pcg (uint32_t v)
	{
		uint32_t state = v * 747796405u + 2891336453u;
		uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
		return (word >> 22u) ^ word;
	}

	inline uint32_t Hash (int32_t x, int32_t y, int32_t z, uint32_t seed)
	{
		return Pcg ((uint32_t)x + Pcg ((uint32_t)y + Pcg ((uint32_t)z + Pcg (seed))));
	}

	inline double Grad (uint32_t h, double x, double y, double z)
	{
		switch (h % 12u) {
		case 0:  return  x + y;
		case 1:  return -x + y;
		case 2:  return  x - y;
		case 3:  return -x - y;
		case 4:  return  x + z;
		case 5:  return -x + z;
		case 6:  return  x - z;
		case 7:  return -x - z;
		case 8:  return  y + z;
		case 9:  return -y + z;
		case 10: return  y - z;
		default: return -y - z;
		}
	}

	inline double Smoother (double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); }
	inline double Lerp (double a, double b, double t) { return a + (b - a) * t; }

	// gradient noise, about -1 to 1
	double Noise (double x, double y, double z, uint32_t seed)
	{
		double fx = std::floor (x), fy = std::floor (y), fz = std::floor (z);
		int32_t ix = (int32_t)fx, iy = (int32_t)fy, iz = (int32_t)fz;
		x -= fx, y -= fy, z -= fz;
		double u = Smoother (x), v = Smoother (y), w = Smoother (z);
		auto g = [&](int dx, int dy, int dz) { return Grad (Hash (ix + dx, iy + dy, iz + dz, seed), x - dx, y - dy, z - dz); };
		return Lerp (Lerp (Lerp (g (0,0,0), g (1,0,0), u), Lerp (g (0,1,0), g (1,1,0), u), v),
		             Lerp (Lerp (g (0,0,1), g (1,0,1), u), Lerp (g (0,1,1), g (1,1,1), u), v), w);
	}

	inline double SmoothStep (double a, double b, double x)
	{
		double t = std::clamp ((x - a) / (b - a), 0.0, 1.0);
		return t * t * (3.0 - 2.0 * t);
	}

	// octaves: wavelengths 2^j m; crater layers: cells of 2^k m. Each
	// lattice m has its own orientation (one of the 24 rotations of the
	// cube: exact) and offset, so that the lattices don't line up
	constexpr int JMIN = -4, JMAX = 20;   // noise octaves (lattice m = j - JMIN)
	constexpr int KMIN = -2, KMAX = 16;   // crater layers (lattice m = k - JMIN + 32)
	Vector LatticePoint (int m, const Vector &d, double scale)
	{
		static const int P[6][3] = { {0,1,2}, {1,2,0}, {2,0,1}, {0,2,1}, {1,0,2}, {2,1,0} };
		static const double S[4][3] = { {1,1,1}, {1,-1,-1}, {-1,1,-1}, {-1,-1,1} };
		int k = m % 24;
		const int *p = P[k % 6];
		double sg = (k % 6) < 3 ? 1.0 : -1.0; // (odd permutations: all signs flipped)
		const double *s = S[k / 6];
		return Vector (sg * s[0] * d.data[p[0]] * scale + ((m * 37) & 63) / 64.0,
		               sg * s[1] * d.data[p[1]] * scale + ((m * 23) & 63) / 64.0,
		               sg * s[2] * d.data[p[2]] * scale + ((m * 53) & 63) / 64.0);
	}

	// the octaves' shape: gradient noise, with a ridged part (sharp crests,
	// rounded hollows, as in eroded rock) in octaves of 8 m and more
	inline double Shape (double n, int j, double ridge)
	{
		double r = ridge * std::clamp ((j - 3) / 3.0, 0.0, 1.0);
		return (1.0 - 0.4 * r) * n + 0.8 * r * (0.35 - std::fabs (n));
	}

	constexpr double CRATER_D = 0.22; // typical crater diameter / cell size (weight against the data's resolution)
	constexpr double CRATER_G = 0.1;  // resolution a crater needs / cell size (sharp rims: the smallest
	                                  // ones span six node spacings of a mesh whose lmin is four)

	inline double Unit16 (uint32_t h) { return (h & 0xffffu) / 65535.0; }
	constexpr double PEBBLE_G = 0.15; // resolution a pebble needs / cell size (six to twelve mesh nodes across: fewer alias)
	constexpr double PEBBLE_SOFT = 0.08; // rounding of the pebbles' corners (outline units)

	// One layer of craters (cells of size s = 2^k m): at most one crater per
	// cell, inside it with its rim (radius 0.08 to 0.22 cell sizes, the
	// centre anywhere it fits, so that the cells don't show as rows): a bowl
	// a fifth of the diameter deep with a raised rim, shallower when older.
	// Height [m].
	// A crater's shape (shared with the Vulkan client's terraindetail.glsl:
	// keep them identical). After LROC and Apollo images of small craters
	// (and depth/diameter measurements: fresh about 0.13 to 0.17, degraded
	// below 0.08): most are degraded, subdued and wider, a few fresh with
	// steep walls and a sharp rim; outlines not quite round (ellipticity
	// and lobes), rims of uneven height. The profile is smooth across the
	// rim (no crease).
	struct CraterShape {
		double rL;          // radius [cells]
		double depth, rim;  // floor below and crest above the surroundings [radii]
		double k;           // wall shape: (1 - x^2)^k (small: steep walls near the rim)
		double wr;          // rim's outer width [radii]
		double ecc, lobe;   // outline: ellipticity and three lobes
		Vector a1, a2, a3;  // their axes, and of the rim's height variation (unit, lattice frame)
		double age;         // degradation (0 fresh, 1 old)
	};

	Vector UnitFromHash (uint32_t h)
	{
		uint32_t h2 = Pcg (h), h3 = Pcg (h2);
		Vector v (Unit16 (h) * 2.0 - 1.0, Unit16 (h2) * 2.0 - 1.0, Unit16 (h3) * 2.0 - 1.0);
		double l = v.length();
		return l > 1e-6 ? v / l : Vector (1, 0, 0);
	}

	// the crater of a cell (h4: its 4th hash), depth scale of the body
	CraterShape MakeCrater (uint32_t h4, double depthScale)
	{
		CraterShape c;
		c.rL = 0.06 + 0.10 * Unit16 (h4);
		double u = Unit16 (h4 >> 16);
		c.age = u;
		c.depth = 0.32 * depthScale * (1.0 - 0.7 * c.age);        // (depth/diameter 0.16 to 0.05)
		c.rim = 0.08 * depthScale * (1.0 - 0.85 * c.age);
		c.k = 1.6 + 2.0 * c.age;
		c.wr = 0.6 + 0.2 * c.age;
		c.rL *= 1.0 + 0.12 * c.age;                               // (degradation widens)
		uint32_t h5 = Pcg (h4 ^ 0x9e3779b9u), h6 = Pcg (h5), h7 = Pcg (h6);
		c.ecc = 0.12 * Unit16 (h5);
		c.lobe = 0.06 * Unit16 (h5 >> 16);
		c.a1 = UnitFromHash (h5), c.a2 = UnitFromHash (h6), c.a3 = UnitFromHash (h7);
		return c;
	}

	// height [radii] at offset v from the crater's centre [cells]
	double CraterHeight (const CraterShape &c, const Vector &v)
	{
		double dist = v.length();
		if (dist < 1e-9) return -c.depth;
		Vector u = v / dist;
		double c1 = dotp (u, c.a1), c2 = dotp (u, c.a2), c3 = dotp (u, c.a3);
		double rr = c.rL * (1.0 + c.ecc * (2.0 * c1 * c1 - 1.0) + c.lobe * (4.0 * c2 * c2 * c2 - 3.0 * c2));
		double x = dist / rr;
		double rim = c.rim * (1.0 + 0.4 * c3);
		if (x < 1.0) return rim - (rim + c.depth) * std::pow (1.0 - x * x, c.k);
		double t = (x - 1.0) / c.wr;
		if (t >= 1.0) return 0.0;
		return rim * (1.0 - t * t) * (1.0 - t * t);
	}

	// One layer of pebbles and clods (cells of size s = 2^k m): at most one
	// per cell, an angular stone: its outline a polygon (five edges at
	// random), a bevelled flat top, tilted (radius 0.12 to 0.24 cell sizes,
	// height 0.25 to 0.55 times it). Fewer of the larger ones. Height [m].
	// soft (site materials): the density threshold is smoothed (SITE_SOFT) and the stone's height scaled
	// by it, so that no stone is cut where the mask crosses it
	constexpr double SITE_SOFT = 0.01;
	double PebbleLayer (const Vector &d, int k, int layer, double R, double density, const TerrainDetail::PebbleShape &S, bool soft = false)
	{
		int m = k - JMIN + 64 + 29 * layer;
		double s = std::ldexp (1.0, k);
		Vector q = LatticePoint (m, d, R / s);
		double fx = std::floor (q.x), fy = std::floor (q.y), fz = std::floor (q.z);
		uint32_t h0 = Hash ((int32_t)fx, (int32_t)fy, (int32_t)fz, 3000u + (uint32_t)m);
		double sc = 1.0;
		if (soft) {
			double t = density * (k == -1 ? 0.4 : k == -2 ? 0.7 : 1.0), u = Unit16 (h0);
			if (u >= t + SITE_SOFT) return 0.0;
			sc = 1.0 - SmoothStep (t - SITE_SOFT, t + SITE_SOFT, u);
		} else if (Unit16 (h0) >= density * (k == -1 ? 0.4 : k == -2 ? 0.7 : 1.0)) return 0.0;
		uint32_t h1 = Pcg (h0), h2 = Pcg (h1), h3 = Pcg (h2), h4 = Pcg (h3);
		double r = S.size * (0.12 + 0.12 * Unit16 (h4)), hgt = S.height * (0.25 + 0.3 * Unit16 (h4 >> 16));
		double ext = 1.05 * r / (1.0 - S.elong);
		Vector c (ext + (1.0 - 2.0 * ext) * Unit16 (h1), ext + (1.0 - 2.0 * ext) * Unit16 (h2), ext + (1.0 - 2.0 * ext) * Unit16 (h3));
		Vector v (q.x - fx - c.x, q.y - fy - c.y, q.z - fz - c.z);
		if (v.length() >= ext) return 0.0;
		// the outline: a smooth maximum of five edge distances (a polygon
		// with rounded corners: sharp ones alias on the meshes' grid)
		Vector vp = v;
		if (S.elong > 0.0) { Vector a = UnitFromHash (Pcg (h2 ^ 0x7f4a7c15u)); vp = v - a * (S.elong * dotp (v, a)); }
		double x = 0.0;
		uint32_t he = h4;
		for (int e = 0; e < 5; e++) {
			he = Pcg (he ^ 0x51ed27u);
			x += std::exp (dotp (vp, UnitFromHash (he)) / (r * (0.75 + 0.25 * Unit16 (he >> 16))) / PEBBLE_SOFT);
		}
		x = PEBBLE_SOFT * std::log (x);
		if (S.round > 0.0) x += (vp.length() / r - x) * S.round;
		if (x >= 1.0) return 0.0;
		// a bevelled top (sides over the outer 60%, rounded at both ends), tilted
		double top = SmoothStep (0.0, S.bevel, 1.0 - x);
		double tilt = 1.0 + S.tilt * dotp (v, UnitFromHash (Pcg (h3 ^ 0x2545f491u))) / r;
		double hs = hgt * r * s * top * std::max (tilt, 0.3);
		return soft ? hs * sc : hs;
	}

	double CraterLayer (const Vector &d, int k, int layer, double R, double density, double depth)
	{
		int m = k - JMIN + 32 + 29 * layer;
		double s = std::ldexp (1.0, k);
		Vector q = LatticePoint (m, d, R / s);
		double fx = std::floor (q.x), fy = std::floor (q.y), fz = std::floor (q.z);
		uint32_t h0 = Hash ((int32_t)fx, (int32_t)fy, (int32_t)fz, 1000u + (uint32_t)m);
		if (Unit16 (h0) >= density) return 0.0;
		uint32_t h1 = Pcg (h0), h2 = Pcg (h1), h3 = Pcg (h2), h4 = Pcg (h3);
		CraterShape cs = MakeCrater (h4, depth);
		// (the whole crater within its cell: its outline and rim, anywhere
		// in the cell otherwise; where the surface slices its sphere)
		double ext = cs.rL * (1.0 + cs.ecc + cs.lobe) * (1.0 + cs.wr);
		Vector c (ext + (1.0 - 2.0 * ext) * Unit16 (h1), ext + (1.0 - 2.0 * ext) * Unit16 (h2), ext + (1.0 - 2.0 * ext) * Unit16 (h3));
		Vector v (q.x - fx - c.x, q.y - fy - c.y, q.z - fz - c.z);
		if (v.length() >= ext) return 0.0;
		return CraterHeight (cs, v) * cs.rL * s;
	}

	// site materials: two fBm fields on unused lattices (the GLSL copy in detailcore.glsl: keep them identical)
	constexpr int SITE_MA = 220, SITE_MB = 230;
	const double SITE_AMP[5] = { 0.43373, 0.26024, 0.15614, 0.09369, 0.05621 };

} // namespace

// built-up ground levelled where the data's nodes are closer than this [m]
// (fully below half of it; coarser data, far away, hardly show the
// buildings)
static const double LEVEL_SPACING = 200.0;
// ... and its noise subdued (fully below half of it)
static const double BUILT_SPACING = 400.0;
// the rivers of the cities' maps: none in meshes of this shortest wavelength [m], whole in meshes of
// this one (oapiSurfaceDetail's lambdaMesh; the client's RIVER_MESH)
static const double RIVER_MESH_NONE = 400.0, RIVER_MESH_FULL = 200.0;
// ... of nodes this far apart (four of them) the water is asked for point by point: a grid of the map's
// ground for every node or two took more time than all the rest of a city's far tiles
static const double SPARSE_MESH = 72.0;

bool TerrainDetail::clientSupport = false;

const TerrainDetail::PebbleShape &TerrainDetail::PebblePreset (int id)
{
	static const PebbleShape presets[PEBBLE_SHAPES] = {
		//            size  round elong height bevel tilt  crag  tone
		/* Angular */ { 1.0, 0.0, 0.0,  1.0,   0.6,  0.5,  1.0,  0.0 },
		/* Rounded */ { 1.0, 1.0, 0.3,  1.4,   1.0,  0.15, 0.15, 0.25 },
		/* Platy   */ { 1.45, 0.0, 0.2, 0.3,   0.15, 0.3,  0.6,  0.15 },
	};
	// the stones must fit their cells (PebbleLayer: ext < 0.49 at the largest radius)
	static const bool checked = [] {
		for (int i = 0; i < PEBBLE_SHAPES; i++) {
			double ext = 1.05 * presets[i].size * 0.24 / (1.0 - presets[i].elong);
			if (!(ext < 0.49)) fprintf (stderr, "TerrainDetail: pebble preset %d does not fit its cell (ext %g)\n", i, ext);
			assert (ext < 0.49);
		}
		return true;
	}();
	(void)checked;
	return presets[id >= 0 && id < PEBBLE_SHAPES ? id : PEBBLE_ANGULAR];
}

int TerrainDetail::ShapeByName (const char *name)
{
	static const char *names[PEBBLE_SHAPES] = { "Angular", "Rounded", "Platy" };
	if (!name) return -1;
	for (int i = 0; i < PEBBLE_SHAPES; i++) {
		const char *a = name, *b = names[i];
		while (*a && *b && std::tolower ((unsigned char)*a) == std::tolower ((unsigned char)*b)) a++, b++;
		if (!*a && !*b) return i;
	}
	return -1;
}

TerrainDetail::Overrides::Overrides ()
{
	gain = hurst = ridge = floor = sea = craters = craterDepth = craterFresh = pebbles = level = pebbleShape = pebbleAlbedo = micro = grit = playa = site = std::nan ("");
}

void TerrainDetail::Overrides::Apply (Params &p) const
{
	if (!std::isnan (gain)) p.gain = std::max (0.0, gain);
	if (!std::isnan (hurst)) p.hurst = std::clamp (hurst, 0.3, 1.5);
	if (!std::isnan (ridge)) p.ridge = std::clamp (ridge, 0.0, 1.0);
	if (!std::isnan (floor)) p.floor = std::max (0.0, floor);
	if (!std::isnan (sea)) p.sea = sea != 0.0;
	if (!std::isnan (craters)) p.craters = std::clamp (craters, 0.0, 4.0);
	if (!std::isnan (craterDepth)) p.craterDepth = std::max (0.0, craterDepth);
	if (!std::isnan (craterFresh)) p.craterFresh = std::clamp (craterFresh, 0.0, 1.0);
	if (!std::isnan (pebbles)) p.pebbles = std::clamp (pebbles, 0.0, 4.0);
	if (!std::isnan (pebbleShape) && pebbleShape >= 0.0 && pebbleShape < PEBBLE_SHAPES) p.shape = PebblePreset ((int)pebbleShape);
	if (!std::isnan (pebbleAlbedo)) p.pebbleAlbedo = std::clamp (pebbleAlbedo, 0.3, 2.0);
	if (!std::isnan (micro)) p.micro = std::clamp (micro, 0.0, 0.05);
	if (!std::isnan (grit)) p.grit = std::clamp (grit, 0.0, 1.0);
	if (!std::isnan (playa)) p.playa = std::clamp (playa, 0.0, 1.0);
	if (!std::isnan (level)) p.level = (int)level;
	if (!std::isnan (site) && site == 0.0) p.site.on = false; // (1 keeps the preset: never turned on elsewhere)
}

TerrainDetail::Params::Site TerrainDetail::SitePreset (int cls)
{
	typedef Params::Site::Mat M;
	// tint rgb, abs rgb, amt, kp, kg, kc, km, kr
	auto mat = [](double tr, double tg, double tb, double ar, double ag, double ab, double amt,
		double kp, double kg, double kc, double km, double kr) {
		M m;
		m.tint[0] = tr, m.tint[1] = tg, m.tint[2] = tb;
		m.abs[0] = ar, m.abs[1] = ag, m.abs[2] = ab, m.amt = amt;
		m.kp = kp, m.kg = kg, m.kc = kc, m.km = km, m.kr = kr;
		return m;
	};
	Params::Site st;
	auto set = [&](double cc, double cf, double cs, const M &c, const M &f, const M &s) {
		st.on = true;
		st.cover[0] = cc, st.cover[1] = cf, st.cover[2] = cs;
		st.mat[0] = c, st.mat[1] = f, st.mat[2] = s;
	};
	switch (cls) {
	case ProcTerrain::ROCK:
		set (0.18, 0.30, 0.0,
			mat (1.16, 1.14, 1.12, 0, 0, 0, 0.0, 1.8, 0.7, 0.0, 0.0, 3.0),
			mat (0.86, 0.85, 0.84, 0, 0, 0, 0.0, 0.35, 1.3, 0.0, 0.35, 0.3),
			mat (1, 1, 1, 0, 0, 0, 0.0, 1, 1, 0, 0, 1));
		break;
	case ProcTerrain::OCEAN:
		set (0.22, 0.30, 0.04,
			mat (0.74, 0.72, 0.70, 0, 0, 0, 0.0, 2.2, 0.8, 0.0, 0.0, 2.5),
			mat (1.20, 1.14, 1.00, 0, 0, 0, 0.0, 0.15, 1.4, 0.0, 0.5, 0.15),
			mat (1, 1, 1, 0.60, 0.58, 0.54, 0.8, 0.0, 0.2, 0.8, 0.85, 0.0));
		break;
	case ProcTerrain::DESERT:
		set (0.30, 0.30, 0.06,
			mat (0.62, 0.57, 0.53, 0, 0, 0, 0.0, 2.5, 0.5, 0.0, 0.0, 2.0),
			mat (1.25, 1.17, 1.02, 0, 0, 0, 0.0, 0.1, 1.5, 0.0, 0.6, 0.1),
			mat (1, 1, 1, 0.70, 0.67, 0.60, 0.85, 0.0, 0.1, 1.0, 0.85, 0.0));
		break;
	case ProcTerrain::ICE:
		set (0.12, 0.30, 0.10,
			mat (0.80, 0.76, 0.72, 0, 0, 0, 0.0, 1.0, 1.3, 0.0, 0.0, 2.0),
			mat (1.06, 1.06, 1.07, 0, 0, 0, 0.0, 1.0, 0.5, 0.0, 0.6, 0.3),
			mat (1, 1, 1, 0.50, 0.62, 0.74, 0.55, 1.0, 0.1, 0.0, 0.8, 0.2));
		break;
	case ProcTerrain::LAVA:
		set (0.30, 0.25, 0.08,
			mat (0.68, 0.66, 0.66, 0, 0, 0, 0.0, 2.0, 0.6, 0.0, 0.0, 2.5),
			mat (1.25, 1.10, 0.98, 0, 0, 0, 0.0, 0.2, 1.5, 0.0, 0.5, 0.2),
			mat (0.85, 0.85, 0.90, 0, 0, 0, 0.0, 0.3, 0.2, 0.5, 0.7, 0.3));
		break;
	default: break; // (gas giants: off)
	}
	return st;
}

TerrainDetail::Params TerrainDetail::Defaults (const Planet *planet)
{
	Params p;
	const char *name = planet->Name();
	if (!strcmp (name, "Earth")) {
		// eroded relief; plains gently rolling, the sea flat
		// (no ridged part: its crests lay on hillsides as regular ripples and
		// in low sun as bright worms; finer octaves fall off fast, soil rounds
		// what is under some 50 m)
		p.gain = 0.3, p.ridge = 0.0, p.floor = 0.03, p.sea = true, p.hurst = 1.4;
		// gravel and grit in arid ground (shading mostly; not on vegetation, snow, bright flats)
		p.pebbles = 0.6, p.shape = PebblePreset (PEBBLE_ANGULAR), p.pebbleAlbedo = 0.85, p.grit = 0.6, p.micro = 0.02, p.pebbleGate = true;
		// dry lakes and salt flats: flat (and cracked by the client)
		p.playa = 1.0;
	} else if (!strcmp (name, "Mars")) {
		// wind-worn relief, old and shallow craters
		p.gain = 0.4, p.ridge = 0.7, p.floor = 0.04;
		p.craters = 0.8, p.craterDepth = 0.5, p.craterFresh = 0.03;
		p.pebbles = 2.0; // (the rover images: pebbles and float everywhere)
	} else if (!strcmp (name, "Venus")) {
		// volcanic plains; its atmosphere stops small impactors: no small craters
		p.gain = 0.4, p.ridge = 0.6, p.floor = 0.03;
		// Venera 13/14: plates over most of the ground, fine dark soil between
		p.pebbles = 1.0, p.shape = PebblePreset (PEBBLE_PLATY), p.pebbleAlbedo = 1.05, p.grit = 0.4, p.micro = 0.015;
	} else if (!strcmp (name, "Titan")) {
		// plains of sediment and dunes, hardly any craters
		p.gain = 0.3, p.ridge = 0.3, p.floor = 0.02;
		p.craters = 0.02, p.craterDepth = 0.4, p.craterFresh = 0.0;
		// Huygens: rounded water-ice cobbles, brighter than the organic sand
		p.pebbles = 1.0, p.shape = PebblePreset (PEBBLE_ROUNDED), p.pebbleAlbedo = 1.3, p.grit = 0.6, p.micro = 0.015;
	} else if (!strcmp (name, "Io")) {
		// lava plains resurfaced faster than impacts crater them: no craters
		p.gain = 0.35, p.ridge = 0.3, p.floor = 0.04;
	} else if (!strcmp (name, "Europa")) {
		// young ice: double ridges, few craters
		p.gain = 0.4, p.ridge = 1.0, p.floor = 0.03;
		p.craters = 0.05, p.craterDepth = 0.5, p.craterFresh = 0.3;
	} else if (!strcmp (name, "Ganymede")) {
		// grooved terrain over old cratered ice
		p.gain = 0.35, p.ridge = 0.8, p.floor = 0.03;
		p.craters = 1.0, p.craterDepth = 0.8, p.craterFresh = 0.3;
	} else if (!strcmp (name, "Enceladus")) {
		// ridged plains, craters on the old terrain only
		p.gain = 0.35, p.ridge = 0.9, p.floor = 0.03;
		p.craters = 0.6, p.craterDepth = 0.8, p.craterFresh = 0.3;
	} else if (!strcmp (name, "Miranda")) {
		// coronae: ridges and grooves among old craters
		p.gain = 0.4, p.ridge = 1.0, p.floor = 0.04;
		p.craters = 1.2, p.craterDepth = 0.9, p.craterFresh = 0.2;
	} else if (!strcmp (name, "Triton")) {
		// young icy plains, "cantaloupe" terrain, few craters
		p.gain = 0.35, p.ridge = 0.7, p.floor = 0.03;
		p.craters = 0.15, p.craterDepth = 0.6, p.craterFresh = 0.3;
	} else if (!planet->HasAtmosphere()) {
		// airless: rounded by impacts, craters of all sizes (in equilibrium:
		// overlapping, mostly degraded)
		// (the roughness at metre scales from the craters, as on the Moon,
		// not continuous noise, which looks like ripples there: the noise
		// falls off fast at small scales, H 1.2; the measured RMS slopes of
		// the lunar maria, about 3 degrees at 25 m and 6 at 1 m, LOLA,
		// Rosenburg 2011, met with the craters)
		p.gain = 0.3, p.ridge = 0.3, p.floor = 0.05, p.hurst = 1.2;
		p.craters = 4.0, p.craterDepth = 1.0, p.craterFresh = 0.25;
		p.pebbles = 1.2, p.pebbleAlbedo = 1.3; // (clods and fragments in the regolith, brighter than it)
	} else if (const ProcTerrain *pt = planet->ProcSurface ()) {
		// atmosphere with a procedural surface (exoplanets): by surface class
		p.gain = 0.35, p.ridge = 1.0, p.floor = 0.02;
		switch (pt->Prm().cls) {
		case ProcTerrain::ROCK:
			p.pebbles = 1.2, p.shape = PebblePreset (PEBBLE_ANGULAR), p.pebbleAlbedo = 0.9, p.grit = 0.5, p.micro = 0.02; break;
		case ProcTerrain::DESERT:
			p.pebbles = 1.0, p.shape = PebblePreset (PEBBLE_ANGULAR), p.pebbleAlbedo = 0.7, p.grit = 0.9, p.micro = 0.02; break;
		case ProcTerrain::OCEAN:
			p.pebbles = 0.6, p.shape = PebblePreset (PEBBLE_ROUNDED), p.pebbleAlbedo = 0.95, p.grit = 0.7, p.micro = 0.015; break;
		case ProcTerrain::ICE:
			p.pebbles = 0.0, p.pebbleAlbedo = 0.9, p.grit = 0.4, p.micro = 0.0; break;
		case ProcTerrain::LAVA:
			p.pebbles = 1.2, p.shape = PebblePreset (PEBBLE_PLATY), p.pebbleAlbedo = 0.85, p.grit = 0.3, p.micro = 0.02; break;
		default: break;
		}
	} else {
		p.gain = 0.35, p.ridge = 1.0, p.floor = 0.02;
	}
	// site materials on procedural worlds (the airless rock worlds took the airless branch above)
	if (const ProcTerrain *pt = planet->ProcSurface ())
		if (pt->Prm().cls != ProcTerrain::GAS) {
			p.site = SitePreset (pt->Prm().cls);
			p.site.seed = pt->Prm().seed & 0xffffu;
		}
	return p;
}

namespace {
	std::atomic<uint64_t> detailSerial{ 1 };
}

TerrainDetail::TerrainDetail (const Planet *pl, const Params &p): planet (pl), prm (p), serial (detailSerial++)
{
	radius = pl->Size();
	// finest mesh: tiles of level L span pi/2^(L-4) in latitude, with 32
	// quads per edge; by default nodes about 1.2 m apart, at least the
	// planet's own resolution limit
	if (prm.level <= 0)
		prm.level = (int)std::lround (4.0 + std::log2 (radius * Pi / (32.0 * 0.02)));
	prm.level = std::clamp (prm.level, (int)pl->MaxPatchLevel(), 28);
	double s = radius * Pi / std::ldexp (1.0, prm.level - 4) / 32.0;
	// (planets without elevation data: the spacing of the coarsest tile
	// level with nodes 2 km apart at most)
	flatSpacing = radius * Pi / 256.0;
	playaSpacing = radius * Pi / 64.0 / 256.0; // level-10 data spacing
	while (flatSpacing > 2000.0) flatSpacing *= 0.5;
	lambdaMin = 4.0 * s;
	if (prm.site.on) InitSite ();
}

double TerrainDetail::SiteField (const Vector &dir, bool b) const
{
	const int m0 = b ? SITE_MB : SITE_MA, e0 = b ? 10 : 9;
	double f = 0.0;
	for (int i = 0; i < 5; i++) {
		int m = m0 + i, e = e0 - i;
		Vector p = LatticePoint (m, dir, radius / std::ldexp (1.0, e));
		f += SITE_AMP[i] * Noise (p.x, p.y, p.z, 7000u + (uint32_t)m + 977u * prm.site.seed);
	}
	return f;
}

void TerrainDetail::SiteWeights (const Vector &dir, double w[3]) const
{
	const Params::Site &st = prm.site;
	double eps = st.edge;
	double fA = SiteField (dir, false);
	double wc = SmoothStep (siteThr[0] - eps, siteThr[0] + eps, fA);
	double wf0 = 1.0 - SmoothStep (siteThr[1] - eps, siteThr[1] + eps, fA);
	double ws = 0.0;
	if (st.cover[2] > 0.0) ws = SmoothStep (siteThr[2] - eps, siteThr[2] + eps, SiteField (dir, true)) * (1.0 - wc);
	w[0] = wc, w[1] = wf0 * (1.0 - ws), w[2] = ws;
}

double TerrainDetail::SiteDensity (const double w[3]) const
{
	double d = 1.0;
	for (int i = 0; i < 3; i++) d += w[i] * (prm.site.mat[i].kp - 1.0);
	return std::max (0.0, d);
}

double TerrainDetail::SiteRocks (const double w[3]) const
{
	double d = 1.0;
	for (int i = 0; i < 3; i++) d += w[i] * (prm.site.mat[i].kr - 1.0);
	return std::max (0.0, d);
}

void TerrainDetail::InitSite ()
{
	auto t0 = std::chrono::steady_clock::now();
	const Params::Site &st = prm.site;
	siteKpMax = siteKrMax = 1.0;
	for (int i = 0; i < 3; i++)
		siteKpMax = std::max (siteKpMax, st.mat[i].kp), siteKrMax = std::max (siteKrMax, st.mat[i].kr);
	const int N = 16384;
	const bool hasB = st.cover[2] > 0.0;
	std::vector<Vector> dirs (N);
	std::vector<double> fa (N), fb;
	if (hasB) fb.resize (N);
	for (int i = 0; i < N; i++) {
		double y = 1.0 - 2.0 * (i + 0.5) / N, r = std::sqrt (std::max (0.0, 1.0 - y * y)), phi = i * 2.399963229728653;
		dirs[i] = Vector (r * std::cos (phi), y, r * std::sin (phi));
		fa[i] = SiteField (dirs[i], false);
		if (hasB) fb[i] = SiteField (dirs[i], true);
	}
	auto quantile = [N](std::vector<double> v, double q) {
		std::sort (v.begin(), v.end());
		int idx = std::clamp ((int)std::floor (q * N), 0, N - 1);
		return v[idx];
	};
	double cc = st.cover[0], cf = st.cover[1], cs = st.cover[2];
	siteThr[0] = cc > 0.0 ? quantile (fa, 1.0 - cc) : 1e9;
	siteThr[1] = cf > 0.0 ? quantile (fa, cf) : -1e9;
	siteThr[2] = hasB ? quantile (fb, 1.0 - cs / (1.0 - cc)) : 1e9;
	for (double &t : siteThr) t = (double)(float)t;
	// measured shares, and the mean colour factor over a grey base
	double meas[3] = { 0, 0, 0 }, lum = 0.0;
	for (int i = 0; i < N; i++) {
		double w[3];
		SiteWeights (dirs[i], w);
		double base = 0.3, acc[3] = { base, base, base };
		double rest = 1.0 - (w[0] + w[1] + w[2]);
		for (int c = 0; c < 3; c++) acc[c] *= rest;
		for (int k = 0; k < 3; k++) {
			meas[k] += w[k];
			for (int c = 0; c < 3; c++) {
				double col = std::min (base * st.mat[k].tint[c], 0.92);
				col += (st.mat[k].abs[c] - col) * st.mat[k].amt;
				acc[c] += w[k] * col;
			}
		}
		lum += (0.2126 * acc[0] + 0.7152 * acc[1] + 0.0722 * acc[2]) / base;
	}
	double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
	LOGOUT ("TerrainDetail %s: site materials (%s): shares %.2f %.2f %.2f, thresholds %.5f %.5f %.5f, measured %.3f %.3f %.3f, mean colour factor %.3f, %d samples in %.1f ms",
		planet->Name(), ProcTerrain::ClassName (planet->ProcSurface() ? planet->ProcSurface()->Prm().cls : 0),
		cc, cf, cs, siteThr[0], siteThr[1], siteThr[2], meas[0] / N, meas[1] / N, meas[2] / N, lum / N, N, ms);
}

namespace {
	constexpr double PAD_R0 = 30.0; // landing pads: level within [m] at least (the pad's mesh, and 2 m)
	constexpr double PAD_BLEND = 50.0; // and blended back to the data's ground over [m]
	constexpr double GRADE_BLEND = 50.0; // graded ground: blended back over [m]
	// bare earth about bases (BareEarth): the ground filter's nodes 0.002 deg
	// (about 220 m) apart, from 9 x 9 samples 150 m apart (+-600 m: wider
	// than most woods), their lowest tenth; never below BARE_MIN on land (the
	// data's overlays hold lines at the datum: not the sea). Tuned at Cape
	// Canaveral (Scenarios/Tests/CapeGroundTest): the SLF flush with the
	// ground beside it (its concrete, clear of canopy in the data, at the
	// real field's 3 m), its approaches within 1-1.6 m over 500 m
	// On slopes of more than 1.5 % (in full from 3 %) the lowest tenth over
	// the samples' plane (GroundFilter.h: the lowest tenth of a hillside is
	// its foot - Svobodniy's hills and Alcantara's plateau came out 10-14 m
	// lower); a wood's edge on flat ground tilts the plane by 1 % at most
	// (ORBITER_BARE_SLOPES=0: never, for tests)
	GroundFilter::Params BarePrm ()
	{
		GroundFilter::Params p{ 0.002 * RAD, 150.0, 9, 0.10, 10 };
		const char *e = getenv ("ORBITER_BARE_SLOPES");
		if (!(e && *e && !atoi (e))) p.slope0 = 0.015, p.slope1 = 0.03;
		// (steps: from a scatter of ORBITER_BARE_STEP metres [4], in full at twice that; 0: never)
		const char *st = getenv ("ORBITER_BARE_STEP");
		p.step0 = st && *st ? atof (st) : 4.0, p.step1 = 2.0 * p.step0;
		if (p.slope1 <= 0.0) p.step0 = p.step1 = 0.0;
		return p;
	}
	constexpr double BARE_MIN = 1.0; // [m]
}

double TerrainDetail::BareWeight (const Flat &fl, const Vector &dir, double lat, double lng, double elev, double &g) const
{
	if (fl.bare0 <= 0.0 || !bare) return 0.0;
	double d = (dir - fl.dir).length() * radius;
	if (d >= fl.bare1) return 0.0;
	double w = SmoothStep (fl.bare1, fl.bare0, d);
	for (const auto &k : fl.bareKeep) {
		double dk = (dir - k.dir).length() * radius;
		if (dk < k.r + k.blend) w *= SmoothStep (k.r, k.r + k.blend, dk);
	}
	if (w <= 0.0) return 0.0;
	double land;
	g = bare->Ground (lat, std::remainder (lng, Pi2), &land);
	if (std::isnan (g)) return 0.0;
	if (prm.sea) {
		// not the sea, lagoons and rivers (data at the datum; their shores
		// blended): but ditches and the overlays' lines at the datum within
		// the land (nearly all the samples about them land) are filled
		w *= std::max (SmoothStep (0.25, 1.0, fabs (elev)), SmoothStep (0.85, 0.97, land));
		g = std::max (g, BARE_MIN);
	}
	return w;
}

double TerrainDetail::BareEarth (const Vector &dir, double lat, double lng, double elev, double &g) const
{
	double w = 0.0;
	const FlatSet &fs = Flats (); // (InitBases first: bare)
	for (int i : FlatsNear (fs, dir)) {
		double gi, wi = BareWeight (fs.flats[i], dir, lat, lng, elev, gi);
		if (wi > w) w = wi, g = gi;
	}
	return w;
}

void TerrainDetail::InitBases () const
{
	cities = planet->Cities ();
	// (the pads' levels: the data at their centres, from a manager of its
	// own without the detail; this is called from within the planet's)
	std::unique_ptr<ElevationManager> raw;
	for (DWORD i = 0; i < planet->nBase(); i++)
		if (planet->GetBase (i)->BareEarthRadius () > 0.0 && !planet->GetBase (i)->Floating ()) {
			bare = std::make_unique<GroundFilter> (planet, BarePrm ());
			break;
		}
	auto fs = std::make_unique<FlatSet> ();
	fs->serial = detailSerial++;
	for (DWORD i = 0; i < planet->nBase(); i++) {
		fs->flats.push_back (MakeFlat (planet->GetBase (i), raw));
		fs->owner.push_back (planet->GetBase (i));
	}
	std::lock_guard<std::mutex> lk (flatEdit);
	flatSet.store (fs.get (), std::memory_order_release);
	flatSets.push_back (std::move (fs));
}

TerrainDetail::Flat TerrainDetail::MakeFlat (const Base *b, std::unique_ptr<ElevationManager> &raw) const
{
	double lng, lat;
	b->EquPos (lng, lat);
	double r = b->FootprintRadius () + 300.0;
	Flat fl{ Vector (cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng)), r, r * 1.5 + 1000.0, {}, {}, r * 1.5 + 1000.0 };
	if (bare && !b->Floating () && b->BareEarthRadius () > 0.0) {
		fl.bare0 = b->BareEarthRadius ();
		fl.bare1 = fl.bare0 + b->BareEarthBlend ();
		fl.reach = std::max (fl.reach, fl.bare1);
		for (const Base::BareKeep &k : b->BareEarthKeep ()) {
			double klng, klat;
			b->Rel_EquPos (Vector (k.x, 0.0, k.z), klng, klat);
			fl.bareKeep.push_back ({ Vector (cos (klat) * cos (klng), sin (klat), cos (klat) * sin (klng)), k.r, k.blend });
		}
	}
	// (the pads' and grades' levels: the data's, or the bare earth's about the base)
	auto groundAt = [&](double la, double ln) {
		double e = raw->Elevation (la, ln), g;
		double w = BareWeight (fl, Vector (cos (la) * cos (ln), sin (la), cos (la) * sin (ln)), la, ln, e, g);
		return w > 0.0 ? e + w * (g - e) : e;
	};
	if (!b->Floating ()) { // (a floating base's pads: on its decks)
		for (DWORD k = 0; k < b->nPad (); k++) {
			double plng, plat;
			b->Pad_EquPos (k, plng, plat);
			if (!raw) raw = std::make_unique<ElevationManager> (planet), raw->SetNoDetail ();
			// (the level: the data's mean over the pad, not a point of it, which
			// a surface model's bumps would set off from the ground about it)
			// (level over all of it: a square pad's corners reach 57 m)
			double r0 = std::max (PAD_R0, b->PadReach (k) + 2.0);
			double g = 0.0;
			int n = 0;
			for (double rr : { 0.0, 0.5 * r0, r0 })
				for (int a = 0; a < (rr > 0.0 ? 8 : 1); a++, n++) {
					double ang = Pi2 * a / 8.0;
					g += groundAt (plat + rr * cos (ang) / radius, plng + rr * sin (ang) / (radius * std::max (cos (plat), 1e-6)));
				}
			fl.pads.push_back ({ Vector (cos (plat) * cos (plng), sin (plat), cos (plat) * sin (plng)), g / n, r0, r0 + PAD_BLEND });
		}
	}
	std::map<int, std::pair<double, int>> groupSum; // (graded areas of a group: their samples' sum, count)
	std::vector<int> groupOf;
	if (!b->Floating ()) { // graded ground: the data's mean, or a plane fitted to them
		for (const Base::Grade &gr : b->Grades ()) {
			double glng, glat;
			b->Rel_EquPos (Vector (gr.x, 0.0, gr.z), glng, glat);
			Vector c (cos (glat) * cos (glng), sin (glat), cos (glat) * sin (glng));
			Vector east (-sin (glng), 0.0, cos (glng));
			Vector north (-sin (glat) * cos (glng), cos (glat), -sin (glat) * sin (glng));
			double br = gr.bearing * RAD;
			Grade g;
			g.dir = c;
			g.along = north * cos (br) + east * sin (br);
			g.across = north * (-sin (br)) + east * cos (br);
			g.hl = 0.5 * gr.len, g.hw = 0.5 * gr.wid;
			if (!raw) raw = std::make_unique<ElevationManager> (planet), raw->SetNoDetail ();
			const int NS = 9, NT = 5;
			double se = 0.0, sse = 0.0, tse = 0.0, ss = 0.0, tt = 0.0;
			for (int i = 0; i < NS; i++)
				for (int k = 0; k < NT; k++) {
					double s = g.hl * (2.0 * i / (NS - 1) - 1.0), tq = g.hw * (2.0 * k / (NT - 1) - 1.0);
					Vector p = (c * radius + g.along * s + g.across * tq).unit();
					double e = groundAt (asin (p.y), atan2 (p.z, p.x));
					se += e, sse += s * e, tse += tq * e, ss += s * s, tt += tq * tq;
				}
			g.g0 = se / (NS * NT);
			g.gl = gr.plane && ss > 0.0 ? sse / ss : 0.0;
			g.gw = gr.plane && !gr.level && tt > 0.0 ? tse / tt : 0.0;
			if (gr.group > 0) groupSum[gr.group].first += se, groupSum[gr.group].second += NS * NT, g.gl = g.gw = 0.0;
			g.layer = gr.layer;
			groupOf.push_back (gr.group);
			fl.grades.push_back (g);
			fl.reach = std::max (fl.reach, (c - fl.dir).length () * radius + g.hl + g.hw + GRADE_BLEND); // (graded ground far out)
		}
	}
	for (size_t k = 0; k < fl.grades.size(); k++) // (a group: one level)
		if (groupOf[k] > 0) fl.grades[k].g0 = groupSum[groupOf[k]].first / groupSum[groupOf[k]].second;
	{	// (pads side by side, an apron of them: one level, their mean - each its
		// own, the step between them broke through the coarser terrain's
		// triangles over the lower one)
		// ([basebuilder] M8: and the ground patches of pieces within a pad's level
		// circle - a hangar beside it: one level with the pad, their samples' mean)
		const int PAD_SAMPLES = 17; // (a pad's level: the mean of 17 samples, above)
		size_t n = fl.pads.size ();
		std::map<int, size_t> gnode; // (a patch cluster's node: after the pads')
		for (size_t k = 0; k < fl.grades.size (); k++)
			if (fl.grades[k].layer == 2 && !gnode.count (groupOf[k])) { size_t id = n + gnode.size (); gnode[groupOf[k]] = id; }
		std::vector<size_t> grp (n + gnode.size ());
		for (size_t i = 0; i < grp.size (); i++) grp[i] = i;
		std::function<size_t (size_t)> root = [&](size_t i) { return grp[i] == i ? i : grp[i] = root (grp[i]); };
		for (size_t i = 0; i < n; i++)
			for (size_t j = i + 1; j < n; j++)
				if ((fl.pads[i].dir - fl.pads[j].dir).length () * radius < fl.pads[i].r0 + fl.pads[j].r0)
					grp[root (i)] = root (j);
		for (size_t i = 0; i < n; i++)
			for (size_t k = 0; k < fl.grades.size (); k++) {
				const Grade &gr = fl.grades[k];
				if (gr.layer != 2) continue;
				Vector off = (fl.pads[i].dir - gr.dir) * radius;
				double ds = std::max (0.0, fabs (dotp (off, gr.along)) - gr.hl), dt = std::max (0.0, fabs (dotp (off, gr.across)) - gr.hw);
				if (ds * ds + dt * dt < fl.pads[i].r0 * fl.pads[i].r0) grp[root (i)] = root (gnode[groupOf[k]]);
			}
		std::map<size_t, std::pair<double, int>> sum;
		for (size_t i = 0; i < n; i++) sum[root (i)].first += PAD_SAMPLES * fl.pads[i].g, sum[root (i)].second += PAD_SAMPLES;
		for (const auto &gn : gnode) sum[root (gn.second)].first += groupSum[gn.first].first, sum[root (gn.second)].second += groupSum[gn.first].second;
		for (size_t i = 0; i < n; i++) fl.pads[i].g = sum[root (i)].first / sum[root (i)].second;
		for (size_t k = 0; k < fl.grades.size (); k++)
			if (fl.grades[k].layer == 2) { size_t r = root (gnode[groupOf[k]]); fl.grades[k].g0 = sum[r].first / sum[r].second; }
	}
	for (Pad &p : fl.pads) // (pads in a level area: its level)
		for (const Grade &gr : fl.grades) {
			if (gr.gl != 0.0 || gr.gw != 0.0) continue;
			Vector off = (p.dir - gr.dir) * radius;
			if (fabs (dotp (off, gr.along)) <= gr.hl && fabs (dotp (off, gr.across)) <= gr.hw) { p.g = gr.g0; break; }
		}
	return fl;
}

const TerrainDetail::FlatSet &TerrainDetail::Flats () const
{
	std::call_once (basesOnce, [this]() { InitBases (); });
	return *flatSet.load (std::memory_order_acquire);
}

void TerrainDetail::RebuildBase (const Base *old, const Base *nw)
{
	bool ran = false;
	std::call_once (basesOnce, [&]() { InitBases (); ran = true; });
	if (ran) return; // (made from the planet's bases as they are now)
	std::unique_ptr<FlatSet> fs;
	{
		std::lock_guard<std::mutex> lk (flatEdit);
		fs = std::make_unique<FlatSet> (*flatSet.load (std::memory_order_acquire));
	}
	fs->serial = detailSerial++;
	for (size_t i = fs->owner.size (); i-- > 0; )
		if (fs->owner[i] == old) fs->owner.erase (fs->owner.begin () + i), fs->flats.erase (fs->flats.begin () + i);
	if (nw) fs->flats.push_back (MakeFlat (nw, editRaw)), fs->owner.push_back (nw);
	std::lock_guard<std::mutex> lk (flatEdit);
	flatSet.store (fs.get (), std::memory_order_release);
	flatSets.push_back (std::move (fs));
}

const std::vector<int> &TerrainDetail::FlatsNear (const FlatSet &fs, const Vector &dir) const
{
	// (every point of every mesh tested every base's flat, pads and grades:
	// most of the meshes' time about a base.) The flats that may reach
	// points within FLAT_CELL of a point, kept for the next points within it
	// (the thread's last four)
	const double FLAT_CELL = 0.05 * RAD; // [rad]
	struct Cell { uint64_t owner = 0; Vector dir; std::vector<int> flats; };
	thread_local Cell cache[4];
	thread_local unsigned next = 0;
	for (const Cell &c : cache)
		if (c.owner == fs.serial && (c.dir - dir).length2() < FLAT_CELL * FLAT_CELL) return c.flats;
	Cell &c = cache[next++ & 3];
	c.owner = fs.serial, c.dir = dir, c.flats.clear ();
	const std::vector<Flat> &flats = fs.flats;
	for (size_t i = 0; i < flats.size(); i++)
		if ((dir - flats[i].dir).length() < std::max (flats[i].reach, flats[i].r1) / radius + FLAT_CELL)
			c.flats.push_back ((int)i);
	return c.flats;
}

double TerrainDetail::PadLevel (const Vector &dir, double &g) const
{
	double w = 0.0;
	g = 0.0; // (it goes into the sum below with no weight where only a road reaches: what the caller's variable held could be NaN)
	double wm = 0.0, gm = 0.0; // ([basebuilder] M8: the roads' and patches' ground)
	const FlatSet &fs = Flats ();
	for (int i : FlatsNear (fs, dir)) {
		const Flat &fl = fs.flats[i];
		if ((dir - fl.dir).length() * radius > fl.reach) continue;
		for (const Pad &p : fl.pads) {
			double d = (dir - p.dir).length() * radius;
			if (d >= p.r1) continue;
			double wp = SmoothStep (p.r1, p.r0, d);
			if (wp > w) w = wp, g = p.g;
		}
		for (const Grade &gr : fl.grades) {
			Vector off = (dir - gr.dir) * radius;
			double s = dotp (off, gr.along), tq = dotp (off, gr.across);
			double ds = std::max (0.0, fabs (s) - gr.hl), dt = std::max (0.0, fabs (tq) - gr.hw);
			double d = sqrt (ds * ds + dt * dt);
			if (d >= GRADE_BLEND) continue;
			double wg = SmoothStep (GRADE_BLEND, 0.0, d);
			double gg = gr.g0 + gr.gl * std::clamp (s, -gr.hl, gr.hl) + gr.gw * std::clamp (tq, -gr.hw, gr.hw);
			if (gr.layer) { // ([basebuilder] M8: roads, then patches, each laid over those before)
				double wo = wg + wm * (1.0 - wg);
				gm = (wg * gg + wm * (1.0 - wg) * gm) / wo, wm = wo;
			} else if (wg > w) w = wg, g = gg;
		}
	}
	if (wm > 0.0) { // (the pads and other grades over them: the roads and patches ramp to them over their blends, no step)
		double wo = w + wm * (1.0 - w);
		g = (w * g + wm * (1.0 - w) * gm) / wo, w = wo;
	}
	return w;
}

double TerrainDetail::Fade (const Vector &dir, double *bases, double *built, double wb, const double *latlng) const
{
	double f = 1.0;
	const FlatSet &fs = Flats ();
	for (int i : FlatsNear (fs, dir)) {
		const Flat &fl = fs.flats[i];
		double d = (dir - fl.dir).length() * radius;
		if (d < fl.r1) f = std::min (f, SmoothStep (fl.r0, fl.r1, d));
	}
	if (bases) *bases = f;
	// built-up ground is graded: most of the relief gone (not asked: none)
	double b = built && cities && f > 0.0 ? wb * (latlng ? cities->Built (dir, latlng[0], latlng[1]) : cities->Built (dir)) : 0.0;
	if (built) *built = b;
	return f * (1.0 - 0.85 * b);
}

double TerrainDetail::Levelled (double lat, double lng, double spacing, double elev, double relief) const
{
	Vector dir (cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng));
	double g, lp = PadLevel (dir, g); // (landing pads)
	double r = lp;
	{	// bare earth about bases
		double gb, wbe = BareEarth (dir, lat, lng, elev, gb);
		if (wbe > 0.0) r = 1.0 - (1.0 - r) * (1.0 - wbe);
	}
	if (cities) {
		double wl = SmoothStep (LEVEL_SPACING, 0.5 * LEVEL_SPACING, spacing);
		if (wl > 0.0) {
			double fb, b;
			const double ll[2] = { lat, std::remainder (lng, Pi2) };
			Fade (dir, &fb, &b, SmoothStep (BUILT_SPACING, 0.5 * BUILT_SPACING, spacing), ll);
			r = std::max (r, fb * b * wl);
		}
	}
	// dry lakes: levelled to the smoothed ground (Height)
	if (prm.playa > 0.0) {
		double pl = Playa (lat, lng, elev, relief, spacing), gr;
		double gl = SmoothStep (2.0 * playaSpacing, playaSpacing, spacing); // (coarser data do not resolve hummocks)
		double wl = pl > 0.0 && gl > 0.0 ? PlayaLevel (lat, lng, elev, pl * (1.0 - lp) * gl, gr) : 0.0;
		if (wl > 0.0) r = 1.0 - (1.0 - r) * (1.0 - wl);
	}
	return r;
}

double TerrainDetail::PlayaLevel (double lat, double lng, double elev, double w, double &g) const
{
	std::call_once (playaOnce, [this]() { playaMap = std::make_unique<PlayaMap> (planet); });
	g = playaMap->Ground (lat, lng);
	if (std::isnan (g)) return 0.0;
	return prm.sea ? w * SmoothStep (1.0, 3.0, std::min (elev, g)) : w; // (never level salt flats into the sea)
}

TerrainDetail::~TerrainDetail () {}

double TerrainDetail::Playa (double lat, double lng, double elev, double relief, double spacing) const
{
	if (prm.playa <= 0.0) return 0.0;
	// climate: below the snow line
	double latDeg = fabs (lat) * DEG;
	double snow = std::max (5000.0 - 170.0 * std::max (latDeg - 30.0, 0.0), 0.0);
	double K = 1.0 - SmoothStep (snow - 1000.0, snow - 200.0, elev);
	if (K <= 0.0) return 0.0;
	// gentle data
	double F = 1.0 - SmoothStep (15.0, 40.0, relief);
	if (F <= 0.0) return 0.0;
	std::call_once (playaOnce, [this]() { playaMap = std::make_unique<PlayaMap> (planet); });
	double C = playaMap->Colour (lat, std::remainder (lng, Pi2), spacing);
	return prm.playa * C * K * F;
}

double TerrainDetail::Height (double lat, double lng, double elev, double spacing, double relief, double lmin,
	double *amplitude, double *fade, double *playa, double lmesh) const
{
	if (amplitude) *amplitude = 0.0;
	if (fade) *fade = 0.0;
	if (playa) *playa = 0.0;
	if (spacing <= 0.0) return 0.0;
	Vector dir (cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng));
	// (built-up ground: where the data resolve it; further out, coarser
	// data, the difference does not show)
	double wb = SmoothStep (BUILT_SPACING, 0.5 * BUILT_SPACING, spacing);
	double fb, built = 0.0;
	const double ll[2] = { lat, std::remainder (lng, Pi2) }; // (as from dir: the longitude within +-pi)
	double f = Fade (dir, &fb, wb > 0.0 ? &built : nullptr, wb, ll);
	// bare earth about bases that ask for it (the data's canopy and
	// buildings levelled to the ground under them)
	double lev = 0.0, gb;
	double wbe = BareEarth (dir, ll[0], ll[1], elev, gb);
	if (wbe > 0.0) lev = wbe * (gb - elev);
	// built-up ground levelled to the ground the data's buildings and trees
	// stand on (surface models)
	double wl = fb * built * SmoothStep (LEVEL_SPACING, 0.5 * LEVEL_SPACING, spacing);
	if (wl > 0.0 && (!prm.sea || fabs (elev) > 0.25 || cities->Mapped (dir))) { // (not the sea; holes in the data are. Under a city's map no cliffs about its rivers)
		double g = cities->Ground (lat, lng);
		if (!std::isnan (g)) lev = lev * (1.0 - wl) + wl * (g - elev);
	}
	// the rivers and ponds of a city's map lie lower than their banks (where the mesh can show them)
	if (cities && spacing < LEVEL_SPACING) {
		double wc = SmoothStep (RIVER_MESH_NONE, RIVER_MESH_FULL, lmesh >= 0.0 ? lmesh : lmin);
		if (wc > 0.0) {
			double level, rim;
			const double w = wc * cities->WaterLevel (ll[0], ll[1], level, nullptr, nullptr, &rim, (lmesh >= 0.0 ? lmesh : lmin) > SPARSE_MESH);
			if (elev + lev < rim) lev += wc * (rim - elev - lev);
			if (w > 0.0) lev = lev * (1.0 - w) + w * (level - elev), f *= 1.0 - w;
		}
	}
	// landing pads: level
	double gp, wp = PadLevel (dir, gp);
	if (wp > 0.0) lev = lev * (1.0 - wp) + wp * (gp - elev);
	// dry lakes and salt flats (the data's relief, before the floor). Their ground is levelled to
	// the smoothed ground everywhere the colour and climate say playa, also near bases (f: the
	// noise's fade; the pads' own levels stay). The client's weight (cracks) is the factor off the
	// pads, without f; the noise amplitude and fade below carry f.
	double pl = prm.playa > 0.0 ? Playa (lat, lng, elev, relief, spacing) : 0.0;
	if (pl > 0.0) {
		// (levelling only where the data resolve the hummocks: coarser meshes skip the ground)
		double gl = SmoothStep (2.0 * playaSpacing, playaSpacing, spacing);
		if (gl > 0.0) {
			double g, wl = PlayaLevel (lat, lng, elev, pl * (1.0 - wp) * gl, g);
			if (wl > 0.0) lev = lev * (1.0 - wl) + wl * (g - elev);
		}
		if (playa) *playa = pl * (1.0 - wp);
	}
	if (f <= 0.0) return lev;
	// (bare earth: the noise scaled to the ground's relief, not the canopy's)
	if (wbe > 0.0) relief *= 1.0 - wbe;
	// plains get the floor's relief (not the sea)
	if (prm.floor > 0.0 && (!prm.sea || elev > 1.0)) relief = std::max (relief, prm.floor * spacing);
	double A = prm.gain * std::max (relief, 0.0) * f; // amplitude at the data's node spacing
	if (pl > 0.0) A *= 1.0 - PLAYA_FLAT * pl;
	if (amplitude) *amplitude = A;
	// sea gate: no craters, pebbles or micro relief on the flat sea (at and below the
	// data's sea level where the data have no relief). fd = 0 implies A = 0.
	double sg = prm.sea ? std::max (SmoothStep (0.25, 1.0, elev), SmoothStep (0.0, 0.5, A)) : 1.0;
	double fd = f * sg;
	if (pl > 0.0) fd *= 1.0 - PLAYA_FADE * pl;
	if (fade) *fade = fd;
	lmin = std::max (lmin, lambdaMin);
	if (lmin >= spacing) return lev;

	// Fractal noise continuing the spectrum of the data below its node
	// spacing: amplitude relief*(lambda/spacing)^H, phased in over an octave
	// below the spacing and out over an octave above lmin
	double h = 0.0;
	if (A > 0.0) {
		int j1 = std::min (JMAX, (int)std::floor (std::log2 (spacing)));
		for (int j = j1; j >= JMIN; j--) {
			double lambda = std::ldexp (1.0, j);
			if (lambda < 0.5 * lmin) break;
			double u = std::log2 (spacing / lambda); // octaves below the data
			double w = SmoothStep (0.5, 1.5, u) * SmoothStep (0.5 * lmin, lmin, lambda);
			if (w <= 0.0) continue;
			double a = A * std::pow (lambda / spacing, prm.hurst);
			if (prm.micro > 0.0 && j <= 1) a = std::max (a, prm.micro * lambda * fd);
			Vector p = LatticePoint (j - JMIN, dir, radius / lambda);
			h += a * w * Shape (Noise (p.x, p.y, p.z, (uint32_t)(j - JMIN)), j, prm.ridge);
		}
	}
	// craters below the data's resolution (their typical diameter, a third
	// of the cell size), in the meshes when they are fine enough for the
	// rims (CRATER_G)
	if (prm.craters > 0.0) {
		int k1 = std::min (KMAX, (int)std::floor (std::log2 (spacing / CRATER_D)));
		for (int k = k1; k >= KMIN; k--) {
			double s = std::ldexp (1.0, k), lambda = CRATER_D * s, lg = CRATER_G * s;
			if (lg < 0.5 * lmin) break;
			double w = SmoothStep (0.5, 1.5, std::log2 (spacing / lambda)) * SmoothStep (0.5 * lmin, lmin, lg);
			if (w <= 0.0) continue;
			// (densities above 1: several lattices)
			int nl = (int)std::ceil (prm.craters);
			for (int l = 0; l < nl; l++)
				h += w * fd * CraterLayer (dir, k, l, radius, prm.craters / nl, prm.craterDepth);
		}
	}
	// pebbles and clods (only where the mesh resolves them: PEBBLE_G)
	if (prm.pebbles > 0.0 && prm.site.on) {
		// site materials: the density follows the mask; the lattices are filled in sequence
		// (lattice l gets the part of the total above l), with soft thresholds
		int nl = (int)std::ceil (prm.pebbles * siteKpMax);
		double P = -1.0;
		for (int k = -1; k >= -4; k--) {
			double s = std::ldexp (1.0, k), lg = PEBBLE_G * s;
			if (lg < 0.5 * lmin) break;
			double w = SmoothStep (0.5 * lmin, lmin, lg) * SmoothStep (0.5, 1.5, std::log2 (spacing / s));
			if (w <= 0.0) continue;
			if (P < 0.0) {
				double sw[3];
				SiteWeights (dir, sw);
				P = prm.pebbles * SiteDensity (sw);
			}
			for (int l = 0; l < nl; l++) {
				double dl = std::clamp (P - l, 0.0, 1.0);
				if (dl <= 0.0) break;
				h += w * fd * PebbleLayer (dir, k, l, radius, dl, prm.shape, true);
			}
		}
	} else if (prm.pebbles > 0.0) {
		int nl = (int)std::ceil (prm.pebbles);
		for (int k = -1; k >= -4; k--) {
			double s = std::ldexp (1.0, k), lg = PEBBLE_G * s;
			if (lg < 0.5 * lmin) break;
			double w = SmoothStep (0.5 * lmin, lmin, lg) * SmoothStep (0.5, 1.5, std::log2 (spacing / s));
			if (w <= 0.0) continue;
			for (int l = 0; l < nl; l++)
				h += w * fd * PebbleLayer (dir, k, l, radius, prm.pebbles / nl, prm.shape);
		}
	}
	return h + lev;
}
