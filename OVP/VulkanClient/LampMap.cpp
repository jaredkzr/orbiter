// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "LampMap.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace vklamps {

namespace {
	constexpr double SUN_LUX = 1.27e5;
	constexpr double MAP_SCALE = 1024.0;  // (lights.glsl LampLight: half floats have few steps below 6e-5, 8 lux)
	constexpr double TEXEL_MIN = 3.0;  // [m]
	constexpr uint32_t SIDE_MAX = 1024;
	constexpr double SPREAD = 1.4;     // a lamp's light falls to a third at this many times its height (a street lamp's, thrown wide)
	constexpr double WALL_REACH = 700.0; // [m]
	constexpr double REACH = 9.0;      // ... and is left out beyond this many

	uint16_t Half (float f) // (positive and negative, no NaN; the smallest to 0)
	{
		uint32_t u;
		memcpy (&u, &f, 4);
		uint32_t s = (u >> 16) & 0x8000u;
		int e = (int)((u >> 23) & 0xff) - 112;
		if (e <= 0) {
			if (e < -10) return (uint16_t)s;
			uint32_t m = (u & 0x7fffffu) | 0x800000u;
			return (uint16_t)(s | (m >> (14 - e)));
		}
		if (e >= 31) return (uint16_t)(s | 0x7bffu);
		return (uint16_t)(s | (e << 10) | ((u >> 13) & 0x3ffu));
	}
}

bool MapEnabled ()
{
	static const bool on = [] { const char *e = getenv ("ORBITER_VK_LAMP_MAP"); return !e || atoi (e) != 0; }();
	return on;
}

void MakeGroundMap (const std::vector<GroundLamp> &lamps, const std::vector<GroundArea> &areas, const std::vector<GroundWall> &walls,
	const std::function<double (double, double)> &groundY, GroundMap &map)
{
	map = GroundMap ();
	if (lamps.empty () && areas.empty () && walls.empty ()) return;
	double x0 = 1e30, x1 = -1e30, z0 = 1e30, z1 = -1e30;
	auto grow = [&](double x, double z, double r) { x0 = std::min (x0, x - r), x1 = std::max (x1, x + r), z0 = std::min (z0, z - r), z1 = std::max (z1, z + r); };
	for (const GroundLamp &l : lamps) grow (l.x, l.z, REACH * l.h);
	for (const GroundArea &a : areas) grow (a.x, a.z, std::hypot (a.halfLen, a.halfWid) + a.edge);
	for (const GroundWall &w : walls) grow (w.p.x, w.p.z, WALL_REACH);
	double size = std::max (x1 - x0, z1 - z0) + 4.0 * TEXEL_MIN;
	uint32_t n = (uint32_t)std::clamp (size / TEXEL_MIN, 16.0, (double)SIDE_MAX);
	map.n = n, map.size = size, map.x = 0.5 * (x0 + x1), map.z = 0.5 * (z0 + z1);
	const double t = size / n, ox = map.x - 0.5 * size, oz = map.z - 0.5 * size;
	std::vector<float> e ((size_t)n * n * 3, 0.0f);
	auto box = [&](double x, double z, double r, int b[4]) {
		b[0] = std::max (0, (int)floor ((x - r - ox) / t)), b[1] = std::min ((int)n - 1, (int)ceil ((x + r - ox) / t));
		b[2] = std::max (0, (int)floor ((z - r - oz) / t)), b[3] = std::min ((int)n - 1, (int)ceil ((z + r - oz) / t));
	};
	for (const GroundLamp &l : lamps) {
		int b[4];
		// (no narrower than the map can show, its light kept)
		double w = std::max (SPREAD * l.h, 1.2 * t), k = (SPREAD * l.h / w) * (SPREAD * l.h / w), r = REACH * l.h;
		box (l.x, l.z, r, b);
		for (int j = b[2]; j <= b[3]; j++)
			for (int i = b[0]; i <= b[1]; i++) {
				double dx = ox + (i + 0.5) * t - l.x, dz = oz + (j + 0.5) * t - l.z, d2 = dx * dx + dz * dz;
				double f = 1.0 - d2 / (r * r);
				if (f <= 0.0) continue;
				f = f * f * k * std::pow (1.0 + d2 / (w * w), -1.5);
				float *p = &e[((size_t)j * n + i) * 3];
				for (int c = 0; c < 3; c++) p[c] += (float)(l.lux[c] * f);
			}
	}
	for (const GroundArea &a : areas) {
		int b[4];
		box (a.x, a.z, std::hypot (a.halfLen, a.halfWid) + a.edge, b);
		double cs = cos (a.dir), sn = sin (a.dir);
		for (int j = b[2]; j <= b[3]; j++)
			for (int i = b[0]; i <= b[1]; i++) {
				double dx = ox + (i + 0.5) * t - a.x, dz = oz + (j + 0.5) * t - a.z;
				double u = std::max (std::fabs (dx * cs + dz * sn) - a.halfLen, 0.0), v = std::max (std::fabs (-dx * sn + dz * cs) - a.halfWid, 0.0);
				double f = 1.0 - std::hypot (u, v) / std::max (a.edge, t);
				if (f <= 0.0) continue;
				f = f * f * (3.0 - 2.0 * f);
				float *p = &e[((size_t)j * n + i) * 3];
				for (int c = 0; c < 3; c++) p[c] += (float)(a.lux[c] * f);
			}
	}
	const float WARM[3] = { 1.0f, 0.94f, 0.84f }; // (a xenon flood's light off white paint)
	for (const GroundWall &w : walls) {
		int b[4];
		box (w.p.x, w.p.z, WALL_REACH, b);
		for (int j = b[2]; j <= b[3]; j++)
			for (int i = b[0]; i <= b[1]; i++) {
				double dx = ox + (i + 0.5) * t - w.p.x, dz = oz + (j + 0.5) * t - w.p.z, r2 = dx * dx + dz * dz;
				double f = 1.0 - r2 / (WALL_REACH * WALL_REACH), front = dx * w.n.x + dz * w.n.z - w.h * w.n.y;
				if (f <= 0.0 || front <= 0.0) continue;
				// (Lambert's cosine at the wall and on the ground; the lit spot some 40 m wide)
				double d2 = r2 + w.h * w.h + 400.0;
				f *= f * w.flux / PI * front * w.h / (d2 * d2);
				float *p = &e[((size_t)j * n + i) * 3];
				for (int c = 0; c < 3; c++) p[c] += (float)(WARM[c] * f);
			}
	}
	// (rows, areas and walls overlap where a real yard's lamps share the work:
	// their sum tends to SUM_MAX, else the ground before a floodlit wall was as
	// bright as the wall)
	const float SUM_MAX = 18.0f;
	for (size_t i = 0; i < e.size (); i += 3) {
		float hi = std::max (e[i], std::max (e[i + 1], e[i + 2])), k = 1.0f / std::sqrt (1.0f + hi * hi / (SUM_MAX * SUM_MAX));
		for (int c = 0; c < 3; c++) e[i + c] *= k;
	}
	// (the ground's height: read on a coarse grid)
	const uint32_t G = 33;
	std::vector<float> gy (G * G);
	for (uint32_t j = 0; j < G; j++)
		for (uint32_t i = 0; i < G; i++) gy[j * G + i] = (float)groundY (ox + size * i / (G - 1), oz + size * j / (G - 1));
	map.px.resize ((size_t)n * n * 4);
	for (uint32_t j = 0; j < n; j++)
		for (uint32_t i = 0; i < n; i++) {
			double u = (i + 0.5) / n * (G - 1), v = (j + 0.5) / n * (G - 1);
			uint32_t iu = std::min ((uint32_t)u, G - 2), iv = std::min ((uint32_t)v, G - 2);
			double fu = u - iu, fv = v - iv;
			const float *g = &gy[iv * G + iu];
			double y = (g[0] * (1 - fu) + g[1] * fu) * (1 - fv) + (g[G] * (1 - fu) + g[G + 1] * fu) * fv;
			const float *p = &e[((size_t)j * n + i) * 3];
			uint16_t *q = &map.px[((size_t)j * n + i) * 4];
			bool rim = !i || !j || i == n - 1 || j == n - 1; // (dark outside)
			for (int c = 0; c < 3; c++) q[c] = rim ? 0 : Half ((float)(p[c] / SUN_LUX * MAP_SCALE));
			q[3] = Half ((float)y);
		}
}

void Groups (const std::vector<GroundLamp> &lamps, const std::vector<GroundArea> &areas, const std::vector<GroundWall> &walls,
	VECTOR3 at[4], double flux[4])
{
	struct G { VECTOR3 s; double f; };
	std::vector<G> g;
	auto add = [&](const VECTOR3 &p, double f) {
		for (G &q : g) {
			VECTOR3 c = q.s / q.f;
			if (std::hypot (c.x - p.x, c.z - p.z) < 1500.0) { q.s += p * f, q.f += f; return; }
		}
		if (f > 0.0) g.push_back ({ p * f, f });
	};
	auto lum = [](const float *c) { return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]; };
	for (const GroundWall &w : walls) add (w.p, 2.0 * w.flux);
	for (const GroundArea &a : areas) add (_V(a.x, 10, a.z), 4.0 * a.halfLen * a.halfWid * lum (a.lux));
	for (const GroundLamp &l : lamps) add (_V(l.x, l.h, l.z), 2.0 * PI * (SPREAD * l.h) * (SPREAD * l.h) * lum (l.lux));
	std::sort (g.begin (), g.end (), [](const G &a, const G &b) { return a.f > b.f; });
	for (size_t i = 0; i < 4; i++) {
		at[i] = i < g.size () ? g[i].s / g[i].f : _V(0, 0, 0);
		flux[i] = i < g.size () ? g[i].f : 0.0;
	}
}

} // namespace vklamps
