// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Surface textures of airless bodies near their poles.
// The textures are mosaics of photographs. Where the sun never stands high
// these show its light and shadows, not the ground: beyond 80 degrees half
// of the Moon's texture is black (with a green cast, the compression's), its
// edges those of the shadows of the days it was taken on, and each quarter
// of the pole has a sun of its own. Lit once more by the simulated sun, the
// shadows of the photographs were dark ground - a thirtieth of the
// sunlit ground's reflectance - with hard edges where no shadow is.
//
// Towards such a pole the texture gives way to the mean colour of the body's
// middle latitudes (45 to 60 degrees), from START to FULL degrees: the
// relief and the simulated light make the picture there. Each hemisphere by
// itself, and only where the texture shows the photographs' shadows (most of
// it near the pole far below the middle latitudes' mean).
//
// The blocks of the compressed textures (BC1 to BC3) are changed in place:
// only their two end colours.
// =======================================================================

#ifndef __VK_POLARALBEDO_H
#define __VK_POLARALBEDO_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <vector>

class PolarAlbedo {
public:
	static constexpr double START = 60.0, FULL = 80.0; // [deg]
	using Reader = std::function<bool (int lvl, int ilat, int ilng, std::vector<uint8_t> &data)>;

	/// Even out a surface tile (a DDS file, level 4 and up); read: the
	/// body's raw tiles, for the first call. Thread safe.
	void Apply (std::vector<uint8_t> &dds, int lvl, int ilat, const Reader &read)
	{
		std::call_once (once, [&] { Measure (read); });
		if (!on[0] && !on[1]) return;
		const int nlat = 1 << (lvl - 4);
		const double north = 90.0 - 180.0 * ilat / nlat, span = 180.0 / nlat;
		if (std::max (north, span - north) <= START) return;
		Dds d;
		if (!d.Parse (dds)) return;
		size_t ofs = 128;
		for (int m = 0, w = d.w, h = d.h; m < d.mips; m++, w = std::max (1, w / 2), h = std::max (1, h / 2)) {
			const int bw = (w + 3) / 4, bh = (h + 3) / 4;
			if (ofs + (size_t)bw * bh * d.block > dds.size()) return;
			for (int y = 0; y < bh; y++) {
				const double lat = north - span * std::min (1.0, (4.0 * y + 2.0) / h);
				if (!on[lat < 0.0]) continue;
				double f = std::clamp ((std::fabs (lat) - START) / (FULL - START), 0.0, 1.0);
				if (f == 0.0) continue;
				f = f * f * (3.0 - 2.0 * f);
				uint8_t *b = dds.data() + ofs + (size_t)y * bw * d.block + d.color;
				for (int x = 0; x < bw; x++, b += d.block) Blend (b, f, d.color == 0);
			}
			ofs += (size_t)bw * bh * d.block;
		}
	}

private:
	struct Dds {
		int w = 0, h = 0, mips = 1, block = 8, color = 0;
		bool Parse (const std::vector<uint8_t> &f)
		{
			if (f.size() < 128 || memcmp (f.data(), "DDS ", 4)) return false;
			uint32_t v[3];
			memcpy (v, f.data() + 12, 8), memcpy (v + 2, f.data() + 28, 4);
			h = (int)v[0], w = (int)v[1], mips = std::max (1, (int)v[2]);
			if (!memcmp (f.data() + 84, "DXT1", 4)) return w > 0 && h > 0;
			if (memcmp (f.data() + 84, "DXT3", 4) && memcmp (f.data() + 84, "DXT5", 4)) return false;
			block = 16, color = 8;
			return w > 0 && h > 0;
		}
	};

	static void Unpack (uint16_t c, double *rgb)
	{
		rgb[0] = (c >> 11) / 31.0, rgb[1] = ((c >> 5) & 63) / 63.0, rgb[2] = (c & 31) / 31.0;
	}

	void Blend (uint8_t *b, double f, bool bc1) const
	{
		uint16_t c[2], q[2];
		memcpy (c, b, 4);
		const bool four = c[0] > c[1] || !bc1; // (BC1 with c0 <= c1: three colours and black or none)
		for (int i = 0; i < 2; i++) {
			double v[3];
			Unpack (c[i], v);
			for (int k = 0; k < 3; k++) v[k] += (mean[k] - v[k]) * f;
			q[i] = (uint16_t)((int)std::lround (v[0] * 31.0) << 11 | (int)std::lround (v[1] * 63.0) << 5 | (int)std::lround (v[2] * 31.0));
		}
		if (four && bc1 && q[0] <= q[1]) { // (rounded to the same, or turned about: one colour)
			q[1] = q[0];
			memset (b + 4, 0, 4);
		} else if (!four) {
			if (q[0] > q[1]) q[0] = q[1];
			if (f > 0.3) { // (black texels: the darker of the two)
				uint32_t idx, three;
				memcpy (&idx, b + 4, 4);
				three = idx & (idx >> 1) & 0x55555555u;
				idx &= ~(three * 3u); // (index 0)
				memcpy (b + 4, &idx, 4);
			}
		}
		memcpy (b, q, 4);
	}

	// The colour of the blocks' rows from lat0 to lat1 of a tile, by their
	// end colours (weighted by the texels that take each)
	static void Rows (const std::vector<uint8_t> &f, double y0, double y1, double *sum, double &cnt, std::vector<float> *lum)
	{
		Dds d;
		if (!d.Parse (f)) return;
		const int bw = (d.w + 3) / 4, bh = (d.h + 3) / 4;
		if (128 + (size_t)bw * bh * d.block > f.size()) return;
		for (int y = (int)(y0 * bh); y < std::min (bh, (int)std::ceil (y1 * bh)); y++)
			for (int x = 0; x < bw; x++) {
				const uint8_t *b = f.data() + 128 + ((size_t)y * bw + x) * d.block + d.color;
				uint16_t c[2];
				uint32_t idx;
				memcpy (c, b, 4), memcpy (&idx, b + 4, 4);
				double v[2][3], t = 0.0;
				Unpack (c[0], v[0]), Unpack (c[1], v[1]);
				static const double W[4] = { 0.0, 1.0, 1.0 / 3.0, 2.0 / 3.0 }; // (of the second colour)
				for (int i = 0; i < 16; i++) t += W[(idx >> (2 * i)) & 3] / 16.0;
				double l = 0.0;
				for (int k = 0; k < 3; k++) {
					const double e = v[0][k] + (v[1][k] - v[0][k]) * t;
					sum[k] += e, l += e / 3.0;
				}
				cnt += 1.0;
				if (lum) lum->push_back ((float)l);
			}
	}

	void Measure (const Reader &read)
	{
		if (const char *e = getenv ("ORBITER_VK_POLAR_ALBEDO")) if (!atoi (e)) return;
		// level 6: four rows of tiles, 45 degrees each
		std::vector<uint8_t> f;
		double sum[3] = {0, 0, 0}, cnt = 0.0;
		std::vector<float> cap[2];
		for (int s = 0; s < 2; s++)
			for (int g = 0; g < 8; g++) {
				if (!read (6, s ? 3 : 0, g, f)) return;
				Rows (f, s ? 0.0 : 2.0 / 3.0, s ? 1.0 / 3.0 : 1.0, sum, cnt, nullptr);
				double u[3] = {0, 0, 0}, n = 0.0;
				Rows (f, s ? 38.0 / 45.0 : 0.0, s ? 1.0 : 7.0 / 45.0, u, n, &cap[s]); // (83 degrees and up)
			}
		if (cnt == 0.0) return;
		for (int k = 0; k < 3; k++) mean[k] = sum[k] / cnt;
		const double m = (mean[0] + mean[1] + mean[2]) / 3.0;
		for (int s = 0; s < 2; s++) {
			if (cap[s].empty ()) continue;
			size_t dark = 0;
			for (float l : cap[s]) dark += l < 0.4 * m;
			on[s] = dark > cap[s].size() / 3;
		}
	}

	std::once_flag once;
	bool on[2] = { false, false }; // north, south
	double mean[3] = { 0.5, 0.5, 0.5 };
};

#endif // !__VK_POLARALBEDO_H
