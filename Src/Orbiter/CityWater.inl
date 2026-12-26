// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The rivers and lakes of the cities' maps as water (a part of Cities.cpp;
// CityOsm.h has their outlines): how high they stand, how deep they are.
//
// A lake has one level, a little under the lowest ground on its shore. A
// river's follows the ground on its banks: at each place under the low ground
// within 400 m, smoothed along it; so it falls with its valley, without
// steps. Ground here is the smoothed one the city stands on (Ground), not
// the data's roofs and trees. No water stands lower than LOW: waters about
// the sea's level are level.
//
// Where the ground beside a water is lower than it, a low dyke holds it (Rim).
//
// From the bank's edge the ground goes down to the level within some metres
// (steep at a quay); what lies beyond them is water. TerrainDetail draws the
// ground at that level, Sea::At tells the physics, both from here.
// =======================================================================

namespace {
	const double LOW = 0.5;                 // [m] (over the sea's surface, which would show in it)
	const double QUAY_IN = 1.5, BANK_IN = 4.0, POND_IN = 2.5; // [m] from the edge to the level
	const double BANK_DEPTH = 2.5;          // [m] a natural river below its banks
	const double RIM = 0.3, RIM_WIDE = 6.0, RIM_SLOPE = 0.35; // [m] a dyke: its top over the water, its width, its slope outside
	const double DECK_OVER = 2.6;           // [m] a bridge's deck over the water, at least
	const double SHORE_STEP = 40.0, LCELL = 100.0; // [m]
}

/// a map's waters' levels (OsmCity::waters)
struct CityMap::WaterLevels {
	struct One { float level = 0.0f; int i0 = 0, j0 = 0, ni = 0, nj = 0; std::vector<float> g; }; // (g: a river's, LCELL apart from (i0, j0))
	std::vector<One> w;
	double At (uint16_t k, double x, double y) const
	{
		const One &o = w[k];
		if (o.g.empty ()) return o.level;
		const double u = std::clamp (x / LCELL - o.i0, 0.0, o.ni - 1.001), v = std::clamp (y / LCELL - o.j0, 0.0, o.nj - 1.001);
		const int i = (int)u, j = (int)v;
		const double fu = u - i, fv = v - j;
		const float *p = &o.g[(size_t)j * o.ni + i];
		return (p[0] * (1 - fu) + p[1] * fu) * (1 - fv) + (p[o.ni] * (1 - fu) + p[o.ni + 1] * fu) * fv;
	}
};

const CityMap::WaterLevels &CityMap::Levels (const OsmCity &C, bool quay) const
{
	std::call_once (C.levelsOnce, [&]() {
		auto t0 = std::chrono::steady_clock::now ();
		auto L = std::make_shared<WaterLevels> ();
		L->w.resize (C.waters.size ());
		struct S { float x, y, g; };
		std::vector<std::vector<S>> at (C.waters.size ());
		std::vector<double> left (C.waters.size (), 0.0);
		size_t n = 0;
		C.Shores ([&](PF a, PF b, uint16_t k) {
			const double l = std::hypot (b.x - a.x, b.y - a.y);
			double &s = left[k];
			for (; s < l; s += SHORE_STEP) {
				const double x = a.x + (b.x - a.x) * s / l, y = a.y + (b.y - a.y) * s / l;
				double la, lo;
				C.ToLatLng (x, y, la, lo);
				const double g = ground->Ground (la, lo);
				if (!std::isnan (g)) at[k].push_back ({ (float)x, (float)y, (float)g }), n++;
			}
			s -= l;
		});
		std::vector<float> v;
		for (size_t k = 1; k < at.size (); k++) {
			std::vector<S> &p = at[k];
			WaterLevels::One &o = L->w[k];
			if (p.empty ()) { o.level = std::numeric_limits<float>::quiet_NaN (); continue; }
			const bool river = C.waters[k].river;
			const double drop = !river ? POND_DEPTH : quay ? RIVER_DEPTH : BANK_DEPTH;
			// (under the low ground about, and under the lowest at the place itself)
			auto low = [&](double q) { std::nth_element (v.begin (), v.begin () + (size_t)(q * (v.size () - 1)), v.end ()); return (double)v[(size_t)(q * (v.size () - 1))]; };
			v.clear ();
			for (const S &s : p) v.push_back (s.g);
			o.level = (float)std::max (LOW, low (river ? 0.25 : 0.10) - drop);
			float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
			for (const S &s : p) x0 = std::min (x0, s.x), x1 = std::max (x1, s.x), y0 = std::min (y0, s.y), y1 = std::max (y1, s.y);
			if (!river || std::max (x1 - x0, y1 - y0) < 3.0 * LCELL) continue;
			o.i0 = (int)floor (x0 / LCELL) - 1, o.j0 = (int)floor (y0 / LCELL) - 1;
			o.ni = (int)floor (x1 / LCELL) + 3 - o.i0, o.nj = (int)floor (y1 / LCELL) + 3 - o.j0;
			const int N = o.ni * o.nj, H = 4; // (H cells: 400 m)
			std::vector<std::vector<uint32_t>> cell (N);
			for (uint32_t i = 0; i < p.size (); i++) cell[(int)lround (p[i].y / LCELL - o.j0) * o.ni + (int)lround (p[i].x / LCELL - o.i0)].push_back (i);
			std::vector<float> h (N, 0.0f), wt (N, 0.0f), t (N), u (N);
			for (int j = 0; j < o.nj; j++) for (int i = 0; i < o.ni; i++) {
				v.clear ();
				double here = 1e30;
				bool near = false;
				for (int b = std::max (0, j - H); b <= std::min (o.nj - 1, j + H); b++) for (int a = std::max (0, i - H); a <= std::min (o.ni - 1, i + H); a++) {
					if ((a - i) * (a - i) + (b - j) * (b - j) > H * H) continue;
					const bool by = abs (a - i) <= 1 && abs (b - j) <= 1;
					for (uint32_t q : cell[b * o.ni + a]) { v.push_back (p[q].g); if (by) here = std::min (here, (double)p[q].g); near |= by; }
				}
				if (v.empty ()) continue;
				h[j * o.ni + i] = (float)std::max (LOW, std::min (low (0.25) - drop, here - 0.8)), wt[j * o.ni + i] = near ? 1.0f : 0.1f;
			}
			// (smoothed over some 250 m, and out over the cells that have none)
			for (int i = 0; i < N; i++) h[i] *= wt[i];
			auto blur = [&](std::vector<float> &f) {
				for (int j = 0; j < o.nj; j++) for (int i = 0; i < o.ni; i++) { float s = 0; for (int a = -2; a <= 2; a++) if (i + a >= 0 && i + a < o.ni) s += f[j * o.ni + i + a] * (3 - abs (a)); t[j * o.ni + i] = s / 9.0f; }
				for (int j = 0; j < o.nj; j++) for (int i = 0; i < o.ni; i++) { float s = 0; for (int a = -2; a <= 2; a++) if (j + a >= 0 && j + a < o.nj) s += t[(j + a) * o.ni + i] * (3 - abs (a)); f[j * o.ni + i] = s / 9.0f; }
			};
			for (int r = 0; r < 3; r++) blur (h), blur (wt);
			o.g.resize (N);
			for (int i = 0; i < N; i++) o.g[i] = wt[i] > 1e-6f ? h[i] / wt[i] : o.level;
		}
		C.levels = L;
		LOGOUT ("Cities of %s: levels of %d waters from %d places on their banks, %.0f ms", planet->Name (), (int)C.waters.size () - 1, (int)n, std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count () * 1e3);
	});
	return *std::static_pointer_cast<const WaterLevels> (C.levels);
}

double CityMap::WaterLevel (double lat, double lng, double &level, double *depth, double *over, double *rim) const
{
	if (rim) *rim = -1e30;
	RealCity *f = active ? RealAt (lat, lng) : nullptr;
	const OsmCity *C = Real (f).get ();
	if (!C) return 0.0;
	double x, y;
	C->ToPlane (lat, lng, x, y);
	float sd, rd;
	uint16_t k;
	C->Land (x, y, &sd, &rd, &k);
	const bool quay = !styles[f->style].american;
	if (rim && k && sd > 0.0f && sd < OsmCity::LAND_FAR - 0.5f)
		if (const double l = Levels (*C, quay).At (k, x, y); !std::isnan (l)) *rim = l + RIM * SmoothStep (0.0, 1.0, sd) - RIM_SLOPE * std::max (0.0, sd - RIM_WIDE);
	if (sd > 0.5f) return 0.0;
	const double g = ground->Ground (lat, lng);
	double w;
	if (!k) { // (the sea, wherever the elevations put their own shore; where they have it too it is the planet's)
		if (std::isnan (g) || g <= LOW || g > 25.0) return 0.0;
		level = LOW, w = SmoothStep (0.3, g > 4.0 ? -25.0 : -9.0, sd);
	} else {
		level = Levels (*C, quay).At (k, x, y);
		if (std::isnan (level)) return 0.0;
		const bool river = C->waters[k].river;
		w = river && quay ? SmoothStep (0.3, -QUAY_IN, sd) : river ? SmoothStep (0.5, -BANK_IN, sd) : SmoothStep (0.3, -POND_IN, sd);
	}
	if (over) *over = std::isnan (g) ? 0.0 : w * (g - level);
	if (depth) { // (how deep, by the distance from the edge: 10 m in the middle of a wide river)
		const double d = std::max (0.0, -(double)sd);
		*depth = !k ? 1.0 + 9.0 * SmoothStep (0.0, 30.0, d) : C->waters[k].river ? (quay ? 3.0 : 0.6) + (quay ? 7.0 : 9.4) * SmoothStep (0.0, 30.0, d) : 0.4 + 3.6 * SmoothStep (0.0, 28.0, d);
	}
	return w;
}

double CityMap::Carve (double lat, double lng) const
{
	double level, over = 0.0;
	return WaterLevel (lat, lng, level, nullptr, &over) > 0.0 ? over : 0.0;
}

// The height a bridge's deck starts from at a point: the ground, over a water
// at least as high over it as banks are (the data's ground in the middle of a
// river is lower than its banks, and may be lower than its level).
double CityMap::DeckGround (double lat, double lng, double elev) const
{
	double level, over = 0.0;
	const double w = WaterLevel (lat, lng, level, nullptr, &over);
	if (!(w > 0.0)) return elev;
	bool quay = false;
	if (RealCity *f = RealAt (lat, lng); const OsmCity *C = Real (f).get ()) {
		double x, y;
		uint16_t k;
		C->ToPlane (lat, lng, x, y);
		C->Land (x, y, nullptr, nullptr, &k);
		quay = k && C->waters[k].river && !styles[f->style].american;
	}
	return std::max (elev + over, level + w * (quay ? RIVER_DEPTH : DECK_OVER));
}

// How much higher than the line between its ends the middle of a bridge is, to
// clear the water between low banks
double CityMap::DeckArch (const OsmCity &C, const OsmCity::Edge &e, double ea, double eb) const
{
	if (e.span || !(C.ways[e.way].flags & cities::WF_WATER)) return 0.0;
	double s = 0.5 * e.len;
	for (uint32_t i = e.p0; i + 1 < e.p0 + e.n; i++) {
		const PF a = C.pts[i], b = C.pts[i + 1];
		const double l = std::hypot (b.x - a.x, b.y - a.y);
		if (s > l && i + 2 < e.p0 + e.n) { s -= l; continue; }
		const double t = l > 0.0 ? std::min (1.0, s / l) : 0.0;
		double la, lo, level;
		C.ToLatLng (a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, la, lo);
		if (!(WaterLevel (la, lo, level) > 0.5)) return 0.0;
		return std::clamp (level + DECK_OVER - 0.5 * (ea + eb), 0.0, e.len / 48.0); // (no steeper than 1 in 12)
	}
	return 0.0;
}

bool CityMap::MapWater (double lat, double lng, double &level, double &bed) const
{
	double depth;
	if (real.empty () || !(WaterLevel (lat, lng, level, &depth) > 0.999)) return false;
	bed = level - depth;
	return true;
}
