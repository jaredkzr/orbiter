// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The terrain and its texture about a pole: elevation rows averaged across
// the tiles' edges (Orbitersdk/include/PolarElevation.h), and the
// photographs' shadows taken out of a surface texture
// (OVP/VulkanClient/PolarAlbedo.h)

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <cstdint>
#include <map>
#include "PolarElevation.h"
#include "PolarAlbedo.h"

namespace {
	const int N = 259, G = 256, LVL = 8, NLAT = 1 << (LVL - 4), NLNG = 2 * NLAT;
	const double PI = 3.14159265358979323846;

	// noise of a node of the body's grid (the same in each tile that has it)
	double Noise (int row, int col)
	{
		uint32_t x = (uint32_t)row * 73856093u ^ (uint32_t)col * 19349663u;
		x ^= x >> 13, x *= 0x5bd1e995u, x ^= x >> 15;
		return (x & 0xffff) / 65535.0 - 0.5;
	}

	// raw tile: a plane over the pole's surroundings, noise from node to node,
	// and the zeros of the Moon's data in the pole's own row
	template<typename T> void Raw (int ilat, int ilng, T *h)
	{
		for (int r = 0; r < N; r++)
			for (int k = 0; k < N; k++) {
				const int row = (NLAT - ilat - 1) * G + r - 1; // (from the south pole)
				const int col = ((ilng * G + k - 1) % (NLNG * G) + NLNG * G) % (NLNG * G);
				const double rho = std::sin (PI * std::abs (row) / (NLAT * G)), lng = 2.0 * PI * col / (NLNG * G);
				h[r * N + k] = row <= 0 ? (T)0 : (T)(1200.0 + 4000.0 * rho * std::cos (lng) + 8.0 * Noise (row, col));
			}
	}

	template<typename T> std::vector<T> Tile (int ilat, int ilng)
	{
		std::vector<T> h ((size_t)N * N);
		Raw (ilat, ilng, h.data());
		oapi::PolarElevationMean<T> (h.data(), N, LVL, ilat, ilng, [&](int k, T *t) { Raw (ilat, ((ilng + k) % NLNG + NLNG) % NLNG, t); return true; });
		return h;
	}

	std::vector<uint8_t> Dds (int w, int h, const std::function<uint16_t (int y)> &color)
	{
		std::vector<uint8_t> f (128, 0);
		memcpy (f.data(), "DDS ", 4);
		uint32_t v[2] = { (uint32_t)h, (uint32_t)w }, one = 1;
		memcpy (f.data() + 12, v, 8), memcpy (f.data() + 28, &one, 4), memcpy (f.data() + 84, "DXT1", 4);
		for (int y = 0; y < h / 4; y++)
			for (int x = 0; x < w / 4; x++) {
				uint16_t c[2] = { color (y), color (y) };
				uint8_t b[8] = { 0 };
				memcpy (b, c, 4);
				f.insert (f.end(), b, b + 8);
			}
		return f;
	}
}

TEST_CASE("Polar rows: the same heights and slopes on both sides of an edge", "[terrain]")
{
	auto a = Tile<float> (NLAT - 1, 5), b = Tile<float> (NLAT - 1, 6);
	for (int r = 0; r < N; r++)
		for (int k = 0; k < 3; k++) // (nodes -1, 0, 1 of the one are 255, 256, 257 of the other)
			REQUIRE(a[r * N + G + k] == Catch::Approx (b[r * N + k]).margin (0.01));
}

TEST_CASE("Polar rows: the noise along a row is averaged, the relief kept", "[terrain]")
{
	auto raw = std::vector<float> ((size_t)N * N);
	Raw (NLAT - 1, 5, raw.data());
	auto a = Tile<float> (NLAT - 1, 5);
	const int r = 21; // (20 rows from the pole)
	double before = 0.0, after = 0.0;
	for (int k = 1; k < N; k++) before = std::max (before, (double)std::fabs (raw[r * N + k] - raw[r * N + k - 1])), after = std::max (after, (double)std::fabs (a[r * N + k] - a[r * N + k - 1]));
	REQUIRE(before > 4.0);
	REQUIRE(after < 1.0);
	REQUIRE(a[r * N + 128] == Catch::Approx (raw[r * N + 128]).margin (12.0));
}

TEST_CASE("Polar rows: tiles at lower latitudes are left alone", "[terrain]")
{
	std::vector<float> h ((size_t)N * N), c;
	Raw (NLAT / 2, 3, h.data());
	c = h;
	oapi::PolarElevationMean<float> (h.data(), N, LVL, NLAT / 2, 3, [](int, float*) { FAIL("no neighbour is needed"); return false; });
	REQUIRE(h == c);
}

TEST_CASE("The pole: one height for all longitudes, that of the ground about it", "[terrain]")
{
	auto a = Tile<int16_t> (NLAT - 1, 0), b = Tile<int16_t> (NLAT - 1, 17);
	for (int k = 0; k < N; k++) {
		REQUIRE(a[N + k] == a[N]);
		REQUIRE(b[N + k] == a[N]);
	}
	REQUIRE(a[N] == Catch::Approx (1200.0).margin (5.0));
}

TEST_CASE("Photographs' shadows: gone about the pole that has them, the rest untouched", "[terrain]")
{
	const uint16_t GREY = 18 << 11 | 37 << 5 | 18, DARK = 3 << 11 | 7 << 5 | 3;
	// level 6: rows of tiles of 45 degrees; dark beyond 80 degrees south
	auto read = [&](int lvl, int ilat, int, std::vector<uint8_t> &d) {
		if (lvl != 6) return false;
		d = Dds (64, 64, [&](int y) { return ilat == 3 && y >= 16 * 35 / 45 ? DARK : GREY; });
		return true;
	};
	auto top = [](const std::vector<uint8_t> &d, int y) { uint16_t c; memcpy (&c, d.data() + 128 + y * 16 * 8, 2); return c; };
	PolarAlbedo p;
	std::vector<uint8_t> south, north, mid;
	read (6, 3, 0, south), read (6, 0, 0, north), read (6, 2, 0, mid);
	auto s0 = south, n0 = north, m0 = mid;
	p.Apply (south, 6, 3, read), p.Apply (north, 6, 0, read), p.Apply (mid, 6, 2, read);
	REQUIRE(north == n0);
	REQUIRE(mid == m0);
	REQUIRE(top (s0, 15) == DARK);
	REQUIRE(top (south, 15) == GREY);
	REQUIRE(top (south, 2) == GREY);
}
