// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The cities' maps (Config/Cities/OpenStreetMap): they load, and the pavements
// beside their streets are drawn whole - no stray pieces on the ground beyond
// them, none where there is none (OVP/VulkanClient/CityKerbs.h, read here as
// tilecity.glsl CityStreets reads it).

#include <catch2/catch_test_macros.hpp>
#include "CityOsm.h"
#include "CityKerbs.h"
#include <filesystem>
#include <string>

using namespace cities;

namespace {

	const int N = 1024;          // texels of a metre
	const int SUB = 2, M = N * SUB; // samples

	double Walk (int code) { int w = (code >> 4) & 7; return w == 7 ? (code >= 128 ? 3.3 : 2.1) : w * 0.6; }

	std::vector<city::Kerb> Near (const OsmCity &C, double cx, double cy)
	{
		std::vector<city::Kerb> out;
		for (const OsmCity::Seg &g : C.segs) {
			const double ax = g.a.x - cx, ay = g.a.y - cy, bx = g.b.x - cx, by = g.b.y - cy;
			if (std::max (std::abs (ax), std::abs (ay)) > 0.5 * N + 100.0) continue;
			const OsmCity::Edge &e = C.edges[g.edge];
			const OsmCity::Way &w = C.ways[e.way];
			const double l = std::hypot (bx - ax, by - ay);
			if (w.flags & WF_WATER || C.Height (e, g.s + 0.5 * l) > 0.3) continue; // (a bridge)
			const int cls = w.cls, flags = w.flags & (WF_ONEWAY | WF_ROUND | WF_RESIDENTIAL);
			city::Kerb k{ ax, ay, bx, by, g.half, g.walk, e.ja >= 0.0f ? g.s - e.ja : 1e4, e.jb >= 0.0f ? e.len - g.s - l - e.jb : 1e4, e.s0 + g.s, cls <= W_SECONDARY, -1, -1,
				city::KerbCode (city::MarkCode (cls, flags, w.lanes, 2.0 * g.half), g.walk, false) };
			if ((k.code & 15) == 6) k.walk = 0.0;
			out.push_back (k);
		}
		// (as FineMap: a tram's rails last)
		std::stable_partition (out.begin (), out.end (), [](const city::Kerb &k) { return (k.code & 15) != 7; });
		return out;
	}

	struct Result { double streets = 0.0; int stray = 0; double strayArea = 0.0, wrong = 0.0, pave = 0.0; };

	Result Check (const std::vector<city::Kerb> &near)
	{
		std::vector<uint8_t> fine ((size_t)N * N * 4, 0), code ((size_t)N * N * 4, 0);
		city::RasterKerbs (near, N, N, fine.data (), code.data (), nullptr);
		std::vector<uint8_t> what ((size_t)M * M, 0); // 0 ground, 1 pavement, 2 street
		for (int y = 0; y < M; y++) for (int x = 0; x < M; x++) {
			const double u = (x + 0.5) / SUB - 0.5, v = (y + 0.5) / SUB - 0.5;
			const int i = (int)std::floor (u), j = (int)std::floor (v);
			if (i < 0 || j < 0 || i >= N - 1 || j >= N - 1) continue;
			const double f = u - i, g = v - j, k4[4] = { (1 - f) * (1 - g), f * (1 - g), (1 - f) * g, f * g };
			double r = 0.0, walk = 0.0, sum = 0.0;
			for (int k = 0; k < 4; k++) {
				const size_t q = ((size_t)(j + (k >> 1)) * N + i + (k & 1)) * 4;
				r += k4[k] * fine[q] / 255.0;
				if (const double w = Walk (code[q])) walk += k4[k] * w, sum += k4[k];
			}
			if (r <= 0.0) continue;
			const size_t at = ((size_t)(y / SUB) * N + x / SUB) * 4;
			const int c = code[at];
			const double d = r * 16.0 - 4.0;
			if (d > 0.0) what[(size_t)y * M + x] = 2;
			else if ((c & 15) && (c & 15) != 6 && Walk (c) > 0.0 && d + walk / sum > 0.0) what[(size_t)y * M + x] = 1;
		}
		Result R;
		std::vector<uint32_t> stack;
		std::vector<uint8_t> seen ((size_t)M * M, 0);
		for (uint32_t s = 0; s < (uint32_t)M * M; s++) {
			R.streets += what[s] == 2, R.pave += what[s] == 1;
			if (what[s] != 1 || seen[s]) continue;
			bool kerb = false;
			int n = 0;
			stack.assign (1, s), seen[s] = 1;
			while (!stack.empty ()) {
				const uint32_t p = stack.back ();
				stack.pop_back (), n++;
				const int x = p % M, y = p / M;
				if (x < 4 || y < 4 || x >= M - 4 || y >= M - 4) { kerb = true; continue; } // (goes on past the window)
				for (int k = 0; k < 8; k++) {
					static const int DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
					const uint32_t q = (uint32_t)(y + DY[k]) * M + x + DX[k];
					if (what[q] == 2) kerb = true;
					else if (what[q] == 1 && !seen[q]) seen[q] = 1, stack.push_back (q);
				}
			}
			if (!kerb) R.stray++, R.strayArea += (double)n / (SUB * SUB);
		}
		// what is drawn against the streets themselves (their pavements from kerb to edge, half a texel's play)
		std::vector<float> best ((size_t)M * M, -1e9f);
		for (const city::Kerb &e : near) if (Walk (e.code) > 0.0 && (e.code & 15) != 7) {
			const double ux = e.bx - e.ax, uy = e.by - e.ay, l2 = ux * ux + uy * uy, ext = e.hw + e.walk + 1.0;
			const int x0 = std::max (0, (int)((std::min (e.ax, e.bx) - ext + 0.5 * N) * SUB)), x1 = std::min (M - 1, (int)((std::max (e.ax, e.bx) + ext + 0.5 * N) * SUB));
			const int y0 = std::max (0, (int)((std::min (e.ay, e.by) - ext + 0.5 * N) * SUB)), y1 = std::min (M - 1, (int)((std::max (e.ay, e.by) + ext + 0.5 * N) * SUB));
			for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
				const double qx = (x + 0.5) / SUB - 0.5 * N - e.ax, qy = (y + 0.5) / SUB - 0.5 * N - e.ay, t = l2 > 0.0 ? std::clamp ((qx * ux + qy * uy) / l2, 0.0, 1.0) : 0.0;
				float &b = best[(size_t)y * M + x];
				b = std::max (b, (float)(e.hw + Walk (e.code) - std::hypot (qx - t * ux, qy - t * uy)));
			}
		}
		for (size_t s = 0; s < what.size (); s++) if (what[s] == 1 && best[s] < -0.5f) R.wrong++;
		R.streets /= SUB * SUB, R.pave /= SUB * SUB, R.wrong /= SUB * SUB;
		return R;
	}

} // namespace

TEST_CASE ("Pavements are drawn whole in every city", "[cities]")
{
	int maps = 0;
	for (auto &f : std::filesystem::directory_iterator (CITY_MAPS)) {
		if (f.path ().extension () != ".ocm") continue;
		std::string err;
		auto C = OsmCity::Load (f.path ().string (), WayRules{}, err);
		INFO (f.path ().filename ().string () << " " << err);
		REQUIRE (C);
		maps++;
		// (the kilometre squares with most streets, and a few about the middle)
		const double W = C->hlng * C->kx, H = C->hlat * C->R;
		const int nx = std::max (1, (int)(2.0 * W / N)), ny = std::max (1, (int)(2.0 * H / N));
		std::vector<std::pair<double, int>> cell (nx * ny);
		for (int i = 0; i < nx * ny; i++) cell[i] = { 0.0, i };
		for (const OsmCity::Seg &g : C->segs) {
			const int i = (int)((g.a.x + W) / N), j = (int)((g.a.y + H) / N);
			if (i >= 0 && j >= 0 && i < nx && j < ny) cell[j * nx + i].first -= std::hypot (g.b.x - g.a.x, g.b.y - g.a.y);
		}
		std::sort (cell.begin (), cell.end ());
		Result all;
		for (int k : { 0, 5, nx * ny / 8, nx * ny / 3 }) {
			const int c = cell[std::min (k, nx * ny - 1)].second;
			Result r = Check (Near (*C, -W + (c % nx + 0.5) * N, -H + (c / nx + 0.5) * N));
			all.streets += r.streets, all.pave += r.pave, all.stray += r.stray, all.strayArea += r.strayArea, all.wrong += r.wrong;
		}
		INFO ("streets " << all.streets << " m2, pavements " << all.pave << " m2, stray pieces " << all.stray << " of " << all.strayArea << " m2, beyond their edge " << all.wrong << " m2");
		if (getenv ("KERBS_PRINT")) printf ("%s: streets %.0f m2, pavements %.0f m2, %d stray pieces of %.1f m2, %.1f m2 beyond their edge\n", f.path ().stem ().c_str (), all.streets, all.pave, all.stray, all.strayArea, all.wrong);
		CHECK (all.streets > 20000.0);
		CHECK (all.pave > 10000.0);
		CHECK (all.stray <= 40); // (400 to 6000 when the map was read between texels with a street and without; those left are of single samples)
		CHECK (all.strayArea < 40.0);
		CHECK (all.wrong < 0.001 * all.pave);
	}
	CHECK (maps >= 6);
}
