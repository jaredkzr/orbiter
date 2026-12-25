// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Elevation tiles towards the poles. The tiles' nodes are equal steps of
// longitude and latitude: towards a pole a row's nodes close up to cos(lat)
// of the rows' spacing, and the data (reprojected from polar maps) differ
// from node to node along a row by noise of their own, which became ridges
// along the meridians (slopes of tens of degrees, at the Moon's south pole).
//
// Each row is averaged along its length over about the rows' spacing (a hat
// of half width 1/cos(lat) - 1 nodes: none at 60 degrees), so that the ground
// is as fine along the rows as across them. The hat reaches into the tiles
// east and west (Neighbours): the same heights and slopes on both sides of
// an edge. (Taking single nodes instead, 1/cos(lat) apart, and straight lines
// between them kept the noise: at the Moon's south pole, steps of some metres
// from strip to strip, 25 to 50 m wide and as long as the relief, each with a
// slope of its own, which a sun a degree high showed as light and dark
// stripes, their shadows as stairs.)
//
// Without the neighbours (procedural worlds, whose heights have no such
// noise): every m-th node (m: powers of two about 0.5/cos(lat), the two
// nearest blended), linearly in between. The nodes kept are multiples of m in
// each tile, whose edges (node 0 and 256) are too: no seams between tiles.
// The border nodes beyond the edges continue the row's first and last
// segments: slopes at the edges are the tile's own.
//
// For the core (ElevationManager) and the graphics clients alike: the same
// ground for the vessels as on screen.
// =======================================================================

#ifndef __POLARELEVATION_H
#define __POLARELEVATION_H

#include <algorithm>
#include <cmath>
#include <functional>
#include <type_traits>
#include <vector>

namespace oapi {

	/// The raw tile k east (k < 0: west) of the one filtered, stride x stride
	/// nodes in the same units; false: there is none
	template<typename T> using PolarNeighbours = std::function<bool (int k, T *h)>;

	/// How many tiles east and west the rows' average reaches into (0: no row
	/// of the tile is averaged)
	inline int PolarReach (int lvl, int ilat)
	{
		const double PI = 3.14159265358979323846;
		const int nlat = 1 << (lvl - 4);
		const double c = std::min (std::cos (PI * (0.5 - (double)ilat / nlat)), std::cos (PI * (0.5 - (double)(ilat + 1) / nlat)));
		if (c >= 0.5) return 0;
		// (three at most: the last kilometre or two about a pole are averaged over less)
		return c > 1.0 / 256.0 ? 1 : 3;
	}

	/// The row of a tile that lies on the pole itself, one height for all
	/// longitudes: the mean of the row next to it, of eight tiles about the
	/// pole (the same ones for each tile). Data has none of its own there
	/// (the Moon's south pole: zeros, 1200 m below the ground about it, or
	/// heights from elsewhere: a spike on the horizon), and at some levels the
	/// row next to it is spoilt by them too: then halfway to the one after.
	template<typename T>
	void PolarElevationPole (T *h, int stride, int lvl, int ilat, int ilng, const PolarNeighbours<T> &neighbour)
	{
		const int G = stride - 3, nlat = 1 << (lvl - 4), nlng = 2 * nlat;
		std::vector<T> t ((size_t)stride * stride);
		for (int s = 0; s < 2; s++) {
			if (ilat != (s ? 0 : nlat - 1)) continue;
			auto row = [&](T *q, int i) { return q + (size_t)(s ? G + 1 - i : 1 + i) * stride; }; // (i rows from the pole)
			double m[4] = {0, 0, 0, 0};
			int cnt = 0;
			for (int g = 0; g < nlng; g += std::max (1, nlng / 8)) {
				if (!neighbour (g - ilng, t.data())) continue;
				for (int i = 1; i < 4; i++)
					for (int j = 1; j <= G; j++) m[i] += (double)row (t.data(), i)[j] / G;
				cnt++;
			}
			if (!cnt) continue;
			for (double &v : m) v /= cnt;
			const bool spoilt = std::fabs (m[1] - m[2]) > 4.0 * std::fabs (m[2] - m[3]) + 5.0;
			const double pole = spoilt ? m[2] : m[1];
			auto set = [&](T &q, double v) { if (std::is_integral<T>::value) q = (T)std::lround (v); else q = (T)v; };
			T *r0 = row (h, 0), *r1 = row (h, 1), *r2 = row (h, 2), *rb = row (h, -1);
			for (int k = 0; k < stride; k++) {
				if (spoilt) set (r1[k], 0.5 * (pole + (double)r2[k]));
				set (r0[k], pole);
				set (rb[k], 2.0 * pole - (double)r1[k]);
			}
		}
	}

	/// Average the rows of an elevation tile near the poles (above).
	/// h, stride, lvl, ilat: as PolarElevationRows below; ilng: its longitude index.
	template<typename T>
	void PolarElevationMean (T *h, int stride, int lvl, int ilat, int ilng, const PolarNeighbours<T> &neighbour)
	{
		const double PI = 3.14159265358979323846;
		const int G = stride - 3, n = PolarReach (lvl, ilat);
		if (!n) return;
		const int nlat = 1 << (lvl - 4);
		const double dlat = PI / nlat / G, latmin = PI * (0.5 - (double)ilat / nlat) - dlat * G;
		std::vector<std::vector<T>> nb (2 * n + 1);
		for (int k = -n; k <= n; k++) {
			if (!k) continue;
			nb[k + n].resize ((size_t)stride * stride);
			if (!neighbour (k, nb[k + n].data())) nb[k + n].clear ();
		}
		const int J0 = -n * G, NJ = (2 * n + 1) * G + 1; // (nodes J0 .. J0 + NJ - 1)
		std::vector<double> x (NJ), sum (NJ + 1), sum2 (NJ + 2);
		for (int r = 0; r < stride; r++) {
			const double c = std::cos (latmin + (r - 1) * dlat);
			if (c >= 0.5) continue;
			T *p = h + (size_t)r * stride;
			auto take = [&](int k, const std::vector<T> *t) {
				const T *q = t ? t->data() + (size_t)r * stride : p;
				for (int j = 0; j <= G; j++) x[(k + n) * G + j] = (double)q[j + 1];
			};
			for (int k = -n; k <= n; k++) if (k && !nb[k + n].empty ()) take (k, &nb[k + n]);
			take (0, nullptr);
			// (none there: the row turned over about its end, which keeps the slope)
			for (int s = -1; s <= 1; s += 2)
				for (int k = 1; k <= n; k++) {
					if (!nb[n + s * k].empty ()) continue;
					const int e = s < 0 ? -(k - 1) * G : k * G; // (the last node there is)
					for (int j = 1; j <= G; j++) x[e + s * j - J0] = 2.0 * x[e - J0] - x[e - s * j - J0];
				}
			const double W = std::min (1.0 / (c > 1e-9 ? c : 1e-9) - 1.0, (double)(n * G - 2));
			// the weights max (0, W - |i|) = (w - |i|) + f for |i| <= w: a box
			// of a box and a box, by the row's sums and their sums
			const int w = (int)W;
			const double f = W - w;
			const double base = x[n * G];
			sum[0] = 0.0;
			for (int i = 0; i < NJ; i++) sum[i + 1] = sum[i] + (x[i] - base);
			sum2[0] = 0.0;
			for (int i = 0; i <= NJ; i++) sum2[i + 1] = sum2[i] + sum[i];
			const double norm = 1.0 / ((double)w * w + f * (2 * w + 1));
			for (int k = 0; k < stride; k++) {
				const int i = k - 1 - J0;
				const double hat = (sum2[i + w + 1] - sum2[i + 1]) - (sum2[i + 1] - sum2[i - w + 1]);
				const double box = sum[i + w + 1] - sum[i - w];
				const double v = base + (hat + f * box) * norm;
				if (std::is_integral<T>::value) p[k] = (T)std::lround (v);
				else p[k] = (T)v;
			}
		}
		PolarElevationPole<T> (h, stride, lvl, ilat, ilng, neighbour);
	}

	/// Resample the rows of an elevation tile near the poles (above).
	/// h: the tile's nodes, stride x stride (a border of one node before and
	/// two after the 256 intervals: stride 259), rows south to north;
	/// lvl, ilat: the tile's level (4: the hemispheres) and latitude index.
	template<typename T>
	void PolarElevationRows (T *h, int stride, int lvl, int ilat)
	{
		const double PI = 3.14159265358979323846;
		const int G = stride - 3;                  // intervals (256)
		const int nlat = 1 << (lvl - 4);
		const double latmax = PI * (0.5 - (double)ilat / nlat);
		const double dlat = PI / nlat / G;
		const double latmin = latmax - dlat * G;
		std::vector<double> row (stride);
		for (int r = 0; r < stride; r++) {
			double c = std::cos (latmin + (r - 1) * dlat);
			if (c >= 0.5) continue;
			// (spacing level: 0 at 60 degrees; between powers of two the rows
			// resampled at both, blended, so that the rows change gradually)
			double L = std::log2 (1.0 / (c > 1e-6 ? c : 1e-6)) - 1.0;
			int l0 = (int)std::floor (L);
			double f = L - l0;
			int m0 = 1 << (l0 < 0 ? 0 : l0 > 8 ? 8 : l0), m1 = m0 * 2 > G ? G : m0 * 2;
			T *p = h + (size_t)r * stride;
			for (int k = 0; k < stride; k++) row[k] = (double)p[k];
			auto at = [&](int j) { // (node j: -1 to G+1)
				int k = j + 1;
				return row[k < 0 ? 0 : k >= stride ? stride - 1 : k];
			};
			auto dec = [&](int j, int m) { // (row at every m-th node, linear between)
				if (m < 2) return at (j);
				int j0 = (int)std::floor ((double)j / m) * m;
				double t = (double)(j - j0) / m;
				return at (j0) * (1.0 - t) + at (j0 + m) * t;
			};
			auto res = [&](int j) { return dec (j, m0) * (1.0 - f) + dec (j, m1) * f; };
			for (int k = 0; k < stride; k++) {
				int j = k - 1;
				double v = j < 0 ? 2.0 * res (0) - res (1) : j > G ? 2.0 * res (G) - res (G - 1) : res (j);
				if (std::is_integral<T>::value) p[k] = (T)std::lround (v);
				else p[k] = (T)v;
			}
		}
	}

} // namespace oapi

#endif // !__POLARELEVATION_H
