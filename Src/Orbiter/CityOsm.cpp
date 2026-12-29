// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "CityOsm.h"
#include "zlib.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <fstream>
#include <future>
#include <queue>
#include <thread>

namespace cities {

namespace {
	constexpr double PI_ = 3.14159265358979323846, DEG_ = PI_ / 180.0, UNIT = 2e-6 * DEG_, EARTH = 6.37101e6;
	const double RAISE = 5.6; // [m] a bridge over another way
	std::atomic<uint64_t> osmSerial{ 1 };

	struct Reader {
		const uint8_t *p, *e;
		uint8_t U8 () { return p < e ? *p++ : 0; }
		int64_t V ()
		{
			uint64_t v = 0;
			for (int s = 0; s < 64 && p < e; s += 7) { uint8_t c = *p++; v |= (uint64_t)(c & 127) << s; if (!(c & 128)) break; }
			return (int64_t)(v >> 1) ^ -(int64_t)(v & 1);
		}
	};
	inline double Dist (PF a, PF b) { return std::hypot (a.x - b.x, a.y - b.y); }

	bool Raw (std::ifstream &f, std::vector<uint8_t> &out)
	{
		int32_t n[2];
		if (!f.read ((char*)n, 8) || n[0] < 0 || n[1] < 0 || n[0] > 200000000 || n[1] > 200000000) return false;
		std::vector<uint8_t> z (n[1]);
		out.assign (n[0], 0);
		if (n[1] && !f.read ((char*)z.data (), n[1])) return false;
		if (!n[0]) return true;
		uLongf nz = n[0];
		return uncompress (out.data (), &nz, z.data (), n[1]) == Z_OK && nz == (uLongf)n[0];
	}
}

bool OsmCity::Header (const std::string &path, double &lat, double &lng, double &hla, double &hln, std::string &date)
{
	std::ifstream f (path, std::ios::binary);
	char m[4], d[13] = {};
	double v[4];
	if (!f.read (m, 4) || memcmp (m, "OCM1", 4) || !f.read ((char*)v, 32) || !f.read (d, 12)) return false;
	lat = v[0], lng = v[1], hla = v[2], hln = v[3], date = d;
	return fabs (lat) < 85.0 && fabs (lng) <= 180.0 && hla > 0.0 && hla < 1.0 && hln > 0.0 && hln < 5.0;
}

bool OsmCity::ReadCover (const std::string &path, Cover &c)
{
	c = Cover ();
	std::ifstream f (path, std::ios::binary);
	f.seekg (56);
	int32_t n[2];
	for (int i = 0; i < 4; i++) if (!f.read ((char*)n, 8) || n[1] < 0 || !f.seekg (n[1], std::ios::cur)) return false;
	std::vector<uint8_t> s;
	if (!Raw (f, s)) return false;
	if (s.empty ()) return true;
	if (s.size () < 4) return false;
	const int x = s[0] | s[1] << 8, y = s[2] | s[3] << 8;
	if (x < 2 || y < 2 || s.size () != 4 + (size_t)x * y) return false;
	c.nx = x, c.ny = y, c.v.assign (s.begin () + 4, s.end ());
	return true;
}

std::shared_ptr<const OsmCity> OsmCity::Load (const std::string &path, const WayRules &rules, std::string &err)
{
	auto C = std::make_shared<OsmCity> ();
	std::string date;
	err = "cannot read it";
	if (!Header (path, C->lat0, C->lng0, C->hlat, C->hlng, date)) return nullptr;
	std::ifstream f (path, std::ios::binary);
	f.seekg (48);
	int32_t cnt[2];
	std::vector<uint8_t> s[4];
	if (!f.read ((char*)cnt, 8) || cnt[0] < 0 || cnt[1] < 0) return nullptr;
	for (auto &x : s) if (!Raw (f, x)) return nullptr;
	if (!ReadCover (path, C->cover)) return nullptr;
	C->lat0 *= DEG_, C->lng0 *= DEG_, C->hlat *= DEG_, C->hlng *= DEG_;
	C->R = EARTH, C->kx = EARTH * cos (C->lat0), C->serial = osmSerial++;
	const double ux = UNIT * C->kx, uy = UNIT * EARTH;
	Reader h{ s[0].data (), s[0].data () + s[0].size () }, p{ s[1].data (), s[1].data () + s[1].size () };
	int64_t la = 0, ln = 0;
	for (int i = 0; i < cnt[0]; i++) {
		Way w;
		w.cls = h.U8 (), w.flags = h.U8 (), w.layer = (int8_t)h.U8 (), w.lanes = h.U8 (), w.w = 0.1f * h.U8 (), w.walk = 0.0f;
		int64_t n = h.V ();
		if (n < 2 || n > p.e - p.p) return nullptr;
		w.p0 = (uint32_t)C->pts.size (), w.n = (uint32_t)n;
		for (int64_t k = 0; k < n; k++) { la += p.V (), ln += p.V (); C->pts.push_back ({ (float)(ln * ux), (float)(la * uy) }); }
		C->ways.push_back (w);
	}
	Reader ah{ s[2].data (), s[2].data () + s[2].size () }, ap{ s[3].data (), s[3].data () + s[3].size () };
	la = ln = 0;
	for (int i = 0; i < cnt[1]; i++) {
		Area a;
		a.kind = ah.U8 (), a.r0 = (uint32_t)C->rings.size ();
		int64_t nr = ah.V ();
		if (nr < 1 || nr > 1000000) return nullptr;
		a.nr = (uint32_t)nr, a.x0 = a.y0 = 1e9f, a.x1 = a.y1 = -1e9f;
		for (int64_t r = 0; r < nr; r++) {
			int64_t n = ah.V ();
			if (n < 3 || n > ap.e - ap.p) return nullptr;
			C->rings.push_back ({ (uint32_t)C->apts.size (), (uint32_t)n });
			for (int64_t k = 0; k < n; k++) {
				la += ap.V (), ln += ap.V ();
				PF q{ (float)(ln * ux), (float)(la * uy) };
				a.x0 = std::min (a.x0, q.x), a.x1 = std::max (a.x1, q.x), a.y0 = std::min (a.y0, q.y), a.y1 = std::max (a.y1, q.y);
				C->apts.push_back (q);
			}
		}
		C->areas.push_back (a);
	}
	for (const WayRules::Hole &g : rules.holes) {
		Gap q;
		double x, y;
		C->ToPlane (g.lat0, g.lng0, x, y), q.a = { (float)x, (float)y };
		C->ToPlane (g.lat1, g.lng1, x, y), q.b = { (float)x, (float)y };
		q.r = (float)g.r;
		C->gaps.push_back (q);
	}
	if (!C->gaps.empty () || C->cover.nx) C->Cut ();
	// (a frame may wait for this - a ship put down there with no notice: what does not hang together side by side)
	C->Grid ();
	auto land = std::async (std::launch::async, [&] { C->IndexLand (); C->Waters (); });
	C->Graph (rules);
	C->IndexWays ();
	land.get ();
	C->BridgeTiles ();
	C->Lift (rules);
	auto ends = std::async (std::launch::async, [&] { C->Junctions (rules); });
	C->Walks ();
	ends.get ();
	err.clear ();
	return C;
}

// the ways end at the holes, and where the map does
void OsmCity::Cut ()
{
	std::vector<Way> to;
	std::vector<PF> out;
	for (const Way &w : ways) {
		Way v = w;
		v.p0 = (uint32_t)out.size ();
		if (gaps.empty ()) { // (most lie well within)
			float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
			for (uint32_t k = w.p0; k < w.p0 + w.n; k++) x0 = std::min (x0, pts[k].x), x1 = std::max (x1, pts[k].x), y0 = std::min (y0, pts[k].y), y1 = std::max (y1, pts[k].y);
			if (Whole (x0, x1, y0, y1)) { out.insert (out.end (), pts.begin () + w.p0, pts.begin () + w.p0 + w.n), to.push_back (v); continue; }
		}
		auto end = [&]() {
			v.n = (uint32_t)out.size () - v.p0;
			if (v.n < 2) out.resize (v.p0); else to.push_back (v);
			v.p0 = (uint32_t)out.size ();
		};
		for (uint32_t k = 0; k < w.n; k++) {
			PF b = pts[w.p0 + k];
			const bool in = Hole (b.x, b.y);
			if (k) {
				PF a = pts[w.p0 + k - 1];
				auto at = [&](double t) { return PF{ (float)(a.x + (b.x - a.x) * t), (float)(a.y + (b.y - a.y) * t) }; };
				const int m = std::max (1, (int)ceil (Dist (a, b) / 50.0));
				bool was = Hole (a.x, a.y);
				for (int i = 1; i <= m; i++) {
					PF q = at ((double)i / m);
					const bool now = i == m ? in : Hole (q.x, q.y);
					if (now != was) {
						double lo = (double)(i - 1) / m, hi = (double)i / m;
						for (int n = 0; n < 12; n++) { double t = 0.5 * (lo + hi); PF c = at (t); (Hole (c.x, c.y) == was ? lo : hi) = t; }
						if (now) { out.push_back (at (lo)); end (); } else v.p0 = (uint32_t)out.size (), out.push_back (at (hi));
					}
					was = now;
				}
			}
			if (!in) out.push_back (b);
		}
		end ();
	}
	ways.swap (to), pts.swap (out);
}

// widths; the ways cut where they meet
void OsmCity::Graph (const WayRules &rules)
{
	for (Way &w : ways) {
		int l = w.lanes;
		const bool one = w.flags & WF_ONEWAY, us = rules.us;
		double x = 6.0, walk = us ? 3.0 : 2.4;
		switch (w.cls) {
		case W_MOTORWAY: x = us ? (l ? l : 4) * 3.7 + 5.0 : (l ? l : 3) * 3.5 + 4.0, walk = 0.6; break;
		case W_TRUNK: x = (l ? l : 2) * 3.5 + 2.0, walk = 1.0; break;
		case W_RAMP: x = (l ? l : 1) * 3.7 + 2.2, walk = 0.6; break;
		case W_PRIMARY: x = us ? (l ? l : one ? 3 : 5) * 3.5 + 1.0 : (l ? l : one ? 2 : 3) * 3.3 + 2.5, walk = us ? 3.6 : 4.5; break; // (US: a verge between the kerb and the pavement)
		case W_SECONDARY: x = us ? (l ? l : one ? 2 : 4) * 3.4 + 1.0 : (l ? l : one ? 2 : 2) * 3.2 + 2.8, walk = us ? 3.6 : 4.0; break;
		case W_TERTIARY: x = us ? std::max ((l ? l : one ? 2 : 3) * 3.4, 8.5) : (l ? l : one ? 1 : 2) * 3.1 + 3.0, walk = us ? 3.0 : 3.2; break;
		case W_LINK: x = (l ? l : 1) * 3.5 + 1.5, walk = 1.5; break;
		case W_STREET: x = rules.lane > 0.0 ? (one && !us ? 0.85 : 1.0) * rules.lane : us ? (w.flags & WF_RESIDENTIAL ? 8.4 : 8.0) : (one ? 6.0 : l >= 2 ? 7.6 : 6.6); break;
		case W_LIVING: x = 5.0, walk = 1.4; break;
		case W_PEDESTRIAN: x = 6.0, walk = 0.8; break;
		case W_SERVICE: x = us ? 5.4 : 3.8, walk = 0.5; break;
		case W_RAIL: x = 4.4, walk = 1.2; break;
		case W_LIGHTRAIL: case W_TRAM: x = 3.4, walk = 0.4; break;
		}
		if (rules.walk > 0.0 && w.cls >= W_SECONDARY && w.cls <= W_STREET) walk = rules.walk;
		if (w.w > 0.0f && w.cls < W_RAIL) x = w.w;
		w.w = (float)std::clamp (x, 2.5, 31.0), w.walk = (float)walk;
	}
	// the points where ways of a kind meet (they share the point exactly)
	auto key = [&](uint32_t p, bool rail) { uint32_t a, b; memcpy (&a, &pts[p].x, 4), memcpy (&b, &pts[p].y, 4); uint64_t k = ((uint64_t)a << 32 | b) * 0x9e3779b97f4a7c15ull; return (k ^ (k >> 29)) * 2 + rail; };
	std::unordered_map<uint64_t, int> use;
	use.reserve (pts.size () * 2);
	for (const Way &w : ways)
		for (uint32_t k = 0; k < w.n; k++) use[key (w.p0 + k, w.cls >= W_RAIL)] += k == 0 || k == w.n - 1 ? 2 : 1; // (a way's ends always)
	std::unordered_map<uint64_t, int> id;
	auto at = [&](uint32_t p, bool rail) { auto r = id.emplace (key (p, rail), (int)node.size ()); if (r.second) node.emplace_back (); return r.first->second; };
	for (uint32_t i = 0; i < ways.size (); i++) {
		const Way &w = ways[i];
		const bool rail = w.cls >= W_RAIL;
		uint32_t from = 0;
		double len = 0.0, s0 = 0.0;
		for (uint32_t k = 1; k < w.n; k++) {
			len += Dist (pts[w.p0 + k - 1], pts[w.p0 + k]);
			if (k < w.n - 1 && use[key (w.p0 + k, rail)] < 2) continue;
			if (len > 0.05) {
				Edge e{ i, w.p0 + from, k - from + 1, at (w.p0 + from, rail), at (w.p0 + k, rail), (float)len, (float)s0, -1.0f, -1.0f, 0.0f, 0.0f, 0 };
				node[e.a].push_back ((uint32_t)edges.size () * 2), node[e.b].push_back ((uint32_t)edges.size () * 2 + 1);
				edges.push_back (e);
			}
			s0 += len, len = 0.0, from = k;
		}
	}
	for (uint32_t i = 0; i < edges.size (); i++) {
		const Edge &e = edges[i];
		double s = 0.0;
		for (uint32_t k = 0; k + 1 < e.n; k++) {
			PF a = pts[e.p0 + k], b = pts[e.p0 + k + 1];
			segs.push_back ({ a, b, 0.5f * ways[e.way].w, ways[e.way].walk, i, (float)s });
			s += Dist (a, b);
		}
	}
}

void OsmCity::Grid ()
{
	const double X = hlng * kx + 40.0, Y = hlat * R + 40.0;
	gx0 = -X, gy0 = -Y, nx = (int)(2.0 * X / GCELL) + 1, ny = (int)(2.0 * Y / GCELL) + 1;
	lx = (int)(2.0 * X / LTILE) + 1, ly = (int)(2.0 * Y / LTILE) + 1;
}

void OsmCity::IndexWays ()
{
	auto each = [&](auto fn) {
		for (uint32_t i = 0; i < segs.size (); i++) {
			const Seg &s = segs[i];
			const double m = s.half + s.walk;
			int i0 = CellX (std::min (s.a.x, s.b.x) - m), i1 = CellX (std::max (s.a.x, s.b.x) + m), j0 = CellY (std::min (s.a.y, s.b.y) - m), j1 = CellY (std::max (s.a.y, s.b.y) + m);
			const double dx = s.b.x - s.a.x, dy = s.b.y - s.a.y, l = std::max (1e-6, std::hypot (dx, dy)), reach = m + 0.7072 * GCELL;
			for (int j = j0; j <= j1; j++) for (int k = i0; k <= i1; k++) {
				double cx = gx0 + (k + 0.5) * GCELL - s.a.x, cy = gy0 + (j + 0.5) * GCELL - s.a.y;
				if (fabs (cx * dy - cy * dx) / l <= reach) fn ((size_t)j * nx + k, i);
			}
		}
	};
	cellStart.assign ((size_t)nx * ny + 1, 0);
	each ([&](size_t c, uint32_t) { cellStart[c + 1]++; });
	for (size_t c = 0; c < (size_t)nx * ny; c++) cellStart[c + 1] += cellStart[c];
	cellSeg.resize (cellStart.back ());
	std::vector<uint32_t> at (cellStart.begin (), cellStart.end () - 1);
	each ([&](size_t c, uint32_t i) { cellSeg[at[c]++] = i; });
}

void OsmCity::IndexLand ()
{
	// lines two waters have in common: a river's mouth in the sea, or one shore drawn by both (below)
	inner.assign (apts.size (), 0);
	std::vector<std::pair<uint32_t, uint32_t>> twice;
	{
		std::unordered_map<uint64_t, uint32_t> line; // (a line's ends: the point it ends in)
		auto bits = [](PF p) { uint32_t u[2]; memcpy (u, &p, 8); return ((uint64_t)u[0] << 32 | u[1]) * 0x9e3779b97f4a7c15ull; };
		for (const Area &a : areas) if (LandWet (a.kind)) for (uint32_t r = a.r0; r < a.r0 + a.nr; r++) {
			uint32_t p = rings[r].p0 + rings[r].n - 1;
			for (uint32_t i = rings[r].p0; i < rings[r].p0 + rings[r].n; p = i++) {
				uint64_t u = bits (apts[p]), v = bits (apts[i]);
				u ^= u >> 29, v ^= v >> 29;
				auto [it, fresh] = line.try_emplace ((u + v) ^ (u ^ v) * 0xbf58476d1ce4e5b9ull, i);
				if (!fresh) twice.push_back ({ it->second, i });
			}
		}
	}

	// the areas' edges by rows of tiles
	std::vector<std::vector<std::pair<uint32_t, uint32_t>>> rows;
	for (Area &a : areas) {
		a.j0 = (int)floor ((a.y0 - gy0) / LTILE), a.nj = (int)floor ((a.y1 - gy0) / LTILE) - a.j0 + 1, a.row0 = (uint32_t)rowStart.size ();
		if ((int)rows.size () < a.nj) rows.resize (a.nj);
		for (int j = 0; j < a.nj; j++) rows[j].clear ();
		for (uint32_t r = a.r0; r < a.r0 + a.nr; r++) {
			uint32_t p = rings[r].p0 + rings[r].n - 1;
			for (uint32_t i = rings[r].p0; i < rings[r].p0 + rings[r].n; p = i++) {
				auto [lo, hi] = std::minmax (apts[p].y, apts[i].y);
				for (int j = (int)floor ((lo - gy0) / LTILE) - a.j0; j <= (int)floor ((hi - gy0) / LTILE) - a.j0; j++) rows[j].push_back ({ p, i });
			}
		}
		for (int j = 0; j < a.nj; j++) rowStart.push_back ((uint32_t)rowEdge.size ()), rowEdge.insert (rowEdge.end (), rows[j].begin (), rows[j].end ());
		rowStart.push_back ((uint32_t)rowEdge.size ());
	}

	auto tl = [&](double v, double o, int n) { return std::clamp ((int)floor ((v - o) / LTILE), 0, n - 1); };
	auto each2 = [&](auto fn) {
		for (uint32_t i = 0; i < areas.size (); i++) {
			const Area &a = areas[i];
			double m = LandWet (a.kind) ? LAND_FAR : 0.0;
			for (int j = tl (a.y0 - m, gy0, ly); j <= tl (a.y1 + m, gy0, ly); j++) for (int k = tl (a.x0 - m, gx0, lx); k <= tl (a.x1 + m, gx0, lx); k++) fn ((size_t)j * lx + k, i);
		}
	};
	tileStart.assign ((size_t)lx * ly + 1, 0);
	each2 ([&](size_t c, uint32_t) { tileStart[c + 1]++; });
	for (size_t c = 0; c < (size_t)lx * ly; c++) tileStart[c + 1] += tileStart[c];
	tileArea.resize (tileStart.back ());
	std::vector<uint32_t> at2 (tileStart.begin (), tileStart.end () - 1);
	each2 ([&](size_t c, uint32_t i) { tileArea[at2[c]++] = i; });

	// lines with water on both sides are no shore: a river's mouth, a water that ends within another, drawn a
	// little apart (the ground rose to a ridge along them, across a harbour)
	auto within = [&](const Area &a, float x, float y) {
		const int row = (int)floor ((y - gy0) / LTILE) - a.j0;
		if (x < a.x0 || x > a.x1 || y < a.y0 || y > a.y1 || row < 0 || row >= a.nj) return false;
		bool in = false;
		for (uint32_t i = rowStart[a.row0 + row]; i < rowStart[a.row0 + row + 1]; i++) {
			const PF p = apts[rowEdge[i].first], q = apts[rowEdge[i].second];
			if ((p.y > y) != (q.y > y) && p.x + (q.x - p.x) * (y - p.y) / (q.y - p.y) < x) in = !in;
		}
		return in;
	};
	for (uint32_t k = 0; k < areas.size (); k++) if (LandWet (areas[k].kind)) for (uint32_t r = areas[k].r0; r < areas[k].r0 + areas[k].nr; r++) {
		uint32_t p = rings[r].p0 + rings[r].n - 1;
		for (uint32_t i = rings[r].p0; i < rings[r].p0 + rings[r].n; p = i++) {
			const PF s = apts[p], e = apts[i];
			const float l = std::hypot (e.x - s.x, e.y - s.y);
			if (l < 0.01f) continue;
			int both = 0;
			for (int h = 1; h < 4 && both + 3 >= h; h++) { // (at least two of its quarters)
				const float t = 0.25f * h, nx_ = -(e.y - s.y) / l, ny_ = (e.x - s.x) / l;
				PF at[2];
				bool wet[2] = {}; // (in another water, on either side)
				for (int g = 0; g < 2; g++) {
					at[g] = { s.x + (e.x - s.x) * t + (2 * g - 1) * nx_, s.y + (e.y - s.y) * t + (2 * g - 1) * ny_ };
					const int ti = (int)floor ((at[g].x - gx0) / LTILE), tj = (int)floor ((at[g].y - gy0) / LTILE);
					if (ti < 0 || tj < 0 || ti >= lx || tj >= ly) continue;
					for (uint32_t c = tileStart[(size_t)tj * lx + ti]; c < tileStart[(size_t)tj * lx + ti + 1] && !wet[g]; c++)
						if (tileArea[c] != k && LandWet (areas[tileArea[c]].kind)) wet[g] = within (areas[tileArea[c]], at[g].x, at[g].y);
				}
				if (wet[0] || wet[1]) both += (wet[0] || within (areas[k], at[0].x, at[0].y)) && (wet[1] || within (areas[k], at[1].x, at[1].y));
			}
			if (both >= 2) inner[i] = 1;
		}
	}
	auto ofSea = [&](uint32_t i) { // (the area a point belongs to)
		size_t r = std::upper_bound (rings.begin (), rings.end (), i, [](uint32_t v, const Ring &g) { return v < g.p0; }) - rings.begin () - 1;
		return areas[std::upper_bound (areas.begin (), areas.end (), (uint32_t)r, [](uint32_t v, const Area &a) { return v < a.r0; }) - areas.begin () - 1].kind == L_SEA;
	};
	for (auto [a, b] : twice) if (inner[a] != 1 && inner[b] != 1) inner[b] = 2, inner[a] = ofSea (a) || ofSea (b) ? 3 : inner[a]; // (a river in the sea's own area: one shore)
}

double OsmCity::Height (const Edge &e, double s) const
{
	if (e.ha <= 0.0f && e.hb <= 0.0f && !e.span) return 0.0;
	const double k = Slope (e), L = std::max (0.1f, e.len);
	double hs = 0.0;
	if (e.span) { const OnSpan &o = onSpan[e.span - 1]; hs = spans[o.span].High (o.back ? o.d0 - s : o.d0 + s); }
	double h = std::max ({ e.ha - k * s, e.hb - k * (L - s), hs });
	if (ways[e.way].flags & WF_BRIDGE) h = std::max (h, e.ha + (e.hb - e.ha) * s / L);
	return h;
}

// The land's tiles under the bridges, which Lift asks for one after another: made by several threads
void OsmCity::BridgeTiles () const
{
	std::vector<int> keys;
	for (const Edge &e : edges) if (ways[e.way].flags & WF_BRIDGE) for (uint32_t k = 0; k + 1 < e.n; k++) {
		const PF a = pts[e.p0 + k], b = pts[e.p0 + k + 1];
		const int m = 1 + (int)(Dist (a, b) / 50.0);
		for (int i = 0; i <= m; i++) {
			const int ti = (int)floor ((a.x + (b.x - a.x) * i / m - gx0) / LTILE), tj = (int)floor ((a.y + (b.y - a.y) * i / m - gy0) / LTILE);
			if (ti >= 0 && tj >= 0 && ti < lx && tj < ly) keys.push_back (tj * lx + ti);
		}
	}
	std::sort (keys.begin (), keys.end ()), keys.erase (std::unique (keys.begin (), keys.end ()), keys.end ());
	if (keys.size () > 2900) keys.resize (2900); // (as many as are kept: Tile)
	std::atomic<size_t> next{ 0 };
	auto work = [&] { for (size_t i; (i = next++) < keys.size (); ) Tile (keys[i] % lx, keys[i] / lx); };
	std::vector<std::future<void>> t;
	for (unsigned i = 1; i < std::clamp (std::thread::hardware_concurrency () / 2, 1u, 8u); i++) t.push_back (std::async (std::launch::async, work));
	work ();
	for (auto &x : t) x.get ();
}

// The big bridges: runs of bridge pieces with water under them. They climb to
// the middle, as high as they are long (rules.spans at most); the longest have
// a main span between two towers. H: the nodes' heights
static PF Along (const std::vector<PF> &line, const std::vector<float> &at, double d)
{
	size_t k = std::clamp<size_t> (std::upper_bound (at.begin (), at.end (), (float)d) - at.begin (), 1, at.size () - 1);
	const double t = std::clamp ((d - at[k-1]) / std::max (1e-3f, at[k] - at[k-1]), 0.0, 1.0);
	return { (float)(line[k-1].x + (line[k].x - line[k-1].x) * t), (float)(line[k-1].y + (line[k].y - line[k-1].y) * t) };
}

void OsmCity::Spans (const WayRules &rules, const std::vector<float> &wet, std::vector<float> &H)
{
	std::vector<uint8_t> used (edges.size (), 0);
	auto dir = [&](const Edge &e, bool end) { // (at an end, away from it)
		PF a = end ? pts[e.p0 + e.n - 1] : pts[e.p0], b = end ? pts[e.p0 + e.n - 2] : pts[e.p0 + 1];
		return atan2 (b.y - a.y, b.x - a.x);
	};
	for (int pass = 0; pass < 2; pass++) for (uint32_t i0 = 0; i0 < edges.size (); i0++) { // (roads, then rails)
		if (used[i0] || wet[i0] < 20.0f || ways[edges[i0].way].cls > W_TRAM || ways[edges[i0].way].cls == W_SERVICE) continue;
		const bool rail = ways[edges[i0].way].cls >= W_RAIL;
		if (rail != (pass == 1)) continue;
		std::vector<std::pair<uint32_t, bool>> run{ { i0, false } }; // (edge, walked backwards)
		used[i0] = 1;
		for (int side = 0; side < 2; side++) {
			for (int n = 0; n < 200; n++) {
				auto [k, back] = side ? run.front () : run.back ();
				const Edge &e = edges[k];
				const bool atEnd = side ? back : !back; // (which end of the piece the run goes on from)
				const int nd = atEnd ? e.b : e.a;
				const double a = dir (e, atEnd);
				double best = 0.5; int64_t next = -1;
				for (uint32_t h : node[nd]) {
					const Edge &f = edges[h >> 1];
					const Way &w = ways[f.way];
					if (used[h >> 1] || !(w.flags & WF_BRIDGE) || (w.cls >= W_RAIL) != rail || w.cls == W_SERVICE) continue;
					double t = PI_ - fabs (std::remainder (dir (f, h & 1) - a, 2.0 * PI_)) + (ways[e.way].cls == w.cls ? 0.0 : 0.15);
					if (t < best) best = t, next = h;
				}
				if (next < 0) break;
				used[next >> 1] = 1;
				if (side) run.insert (run.begin (), { (uint32_t)(next >> 1), !(next & 1) }); else run.push_back ({ (uint32_t)(next >> 1), (bool)(next & 1) });
			}
		}
		// the whole run's line, where there is water under it
		std::vector<PF> line;
		std::vector<float> at;
		for (auto [k, back] : run) {
			const Edge &e = edges[k];
			for (uint32_t i = 0; i < e.n; i++) {
				PF p = pts[back ? e.p0 + e.n - 1 - i : e.p0 + i];
				if (!line.empty ()) { if (!i) continue; at.push_back (at.back () + (float)Dist (line.back (), p)); } else at.push_back (0.0f);
				line.push_back (p);
			}
		}
		const double L = at.back ();
		struct Wet { double from, to, wide; bool river; }; // (less than 70 m apart: one; wide: how much of it is far from a shore)
		std::vector<Wet> water;
		double s = 5.0;
		for (size_t k = 1; k < line.size (); k++)
			for (; s < at[k]; s += 10.0) {
				const double t = (s - at[k-1]) / std::max (1e-3f, at[k] - at[k-1]);
				float sd;
				const uint8_t kind = Land (line[k-1].x + (line[k].x - line[k-1].x) * t, line[k-1].y + (line[k].y - line[k-1].y) * t, &sd);
				if (sd >= -1.0f) continue;
				if (water.empty () || s - water.back ().to > 70.0) water.push_back ({ s - 5.0, s + 5.0, 80.0, kind != L_SEA }); else water.back ().to = s + 5.0;
				if (sd < -29.0f) water.back ().wide += 10.0;
			}
		std::sort (water.begin (), water.end (), [](auto &x, auto &y) { const double a = std::min (x.wide, x.to - x.from), b = std::min (y.wide, y.to - y.from); return a > b || (a == b && x.from < y.from); });
		for (auto [wa, wb, wide, river] : water) {
			const double W = std::min (wb - wa, wide); // (one that runs along a canal does not cross much)
			if (W < 40.0 || spans.size () > 60000 || onSpan.size () + run.size () > 65000) break;
			Span S;
			double high = std::min (rules.spans, std::max (3.0, 0.062 * W - 4.0));
			if (W > 3500.0) high = std::min (high, 20.0); // (a causeway)
			if (river && !rules.us) high = std::min (high, 9.0);
			// (it climbs on the bridge's pieces over land too; as steep as 1 in 24)
			const double mid = 0.5 * (wa + wb), half = std::min ({ 0.5 * (wb - wa) + high / 0.028, mid, L - mid });
			if (rail) { // (as high as the road beside it; low by itself)
				const PF c = cities::Along (line, at, mid);
				double by = 9.0;
				for (const Span &o : spans) if (std::hypot (o.cx - c.x, o.cy - c.y) < 60.0) by = std::max<double> (by, o.high);
				high = std::min (high, by);
			}
			S.high = (float)std::min (high, 0.028 * half), S.len = (float)(2.0 * half);
			S.rise = (float)std::min (half, std::max (30.0, S.high / 0.028));
			const Way &w0 = ways[edges[i0].way];
			S.wide = w0.w + 2.0f * std::max (0.8f, w0.walk);
			S.main = !rail && w0.cls <= W_PRIMARY && S.high >= 22.0f && W > 330.0 && W <= 3500.0 ? (float)std::min ({ 0.62 * W, 1300.0, 0.9 * half }) : 0.0f;
			const double from = mid - half, to = mid + half;
			double d = 0.0;
			int mine = 0;
			for (auto [k, back] : run) {
				Edge &e = edges[k];
				if (d < to && d + e.len > from && !e.span) {
					onSpan.push_back ({ (uint16_t)spans.size (), back, (float)((back ? d + e.len : d) - from) });
					e.span = (uint16_t)onSpan.size (), mine++;
					for (int q = 0; q < 2; q++) { int n = (q != (int)back) ? e.b : e.a; H[n] = std::max (H[n], (float)S.High ((q ? d + e.len : d) - from)); }
				}
				d += e.len;
			}
			if (!mine) continue;
			for (size_t k = 0; k < line.size (); k++) if (S.main > 0.0f || k + 1 == line.size () || !k) S.line.push_back (line[k]), S.at.push_back ((float)(at[k] - from));
			struct V { double x, y; } u, m = Along (S, half, u);
			S.cx = (float)m.x, S.cy = (float)m.y;
			if (S.main > 0.0f) for (Span &o : spans) if (o.main > 0.0f && std::hypot (o.cx - S.cx, o.cy - S.cy) < 70.0) { // (the other carriageway: one pair of towers about both)
				V v, c = Along (o, 0.5 * o.len, v);
				const double q = fabs ((m.x - c.x) * v.y - (m.y - c.y) * v.x);
				if (fabs (u.x * v.y - u.y * v.x) > 0.15) continue;
				const double lo = std::min (-0.5 * o.wide, q - 0.5 * S.wide), hi = std::max (0.5 * o.wide, q + 0.5 * S.wide), mv = 0.5 * (lo + hi);
				const double sg = ((m.x - c.x) * -v.y + (m.y - c.y) * v.x) < 0.0 ? -1.0 : 1.0;
				for (size_t i = 0; i < o.line.size (); i++) o.line[i].x += (float)(-v.y * sg * mv), o.line[i].y += (float)(v.x * sg * mv);
				o.wide = (float)(hi - lo);
				S.main = -std::max (o.main, S.main); // (no piers there, no towers of its own)
				break;
			}
			spans.push_back (std::move (S));
		}
	}
}

// Which bridges are raised, and the ramps to them. A bridge over water lies
// level with its banks (the water lies lower). Over another way: a motorway, a
// railway or, by the rules, any street rises over it; else the lower one is
// taken to run in a cutting, and the street stays on the ground.
void OsmCity::Lift (const WayRules &rules)
{
	std::vector<float> H (node.size (), 0.0f);
	std::vector<uint8_t> up (edges.size (), 0);
	std::vector<float> wet (rules.spans > 0.0 ? edges.size () : 0, 0.0f); // [m] over water
	for (uint32_t i = 0; i < edges.size (); i++) {
		const Edge &e = edges[i];
		Way &w = ways[e.way];
		if (!(w.flags & WF_BRIDGE)) continue;
		const bool high = w.cls == W_MOTORWAY || w.cls == W_RAMP || w.cls == W_RAIL || (w.cls == W_TRUNK && rules.us) || (rules.us && w.cls != W_SERVICE && w.cls != W_PEDESTRIAN);
		const double lift = RAISE * std::max (1, (int)w.layer);
		double s = 0.0;
		for (uint32_t k = 0; k + 1 < e.n; k++) {
			PF a = pts[e.p0 + k], b = pts[e.p0 + k + 1];
			double dx = b.x - a.x, dy = b.y - a.y, l = std::hypot (dx, dy);
			for (double t = 0.0; t < l && (!(w.flags & WF_WATER) || !wet.empty ()); t += 5.0) {
				float sd;
				Land (a.x + dx * t / l, a.y + dy * t / l, &sd);
				if (sd < -1.0f) w.flags |= WF_WATER;
				if (sd < -1.0f && !wet.empty ()) wet[i] += 5.0f;
			}
			if (high) SegsNear (0.5 * (a.x + b.x), 0.5 * (a.y + b.y), 0.5 * l, [&](const Seg &o, uint32_t) {
				const Edge &f = edges[o.edge];
				const Way &v = ways[f.way];
				if (f.way == e.way || v.layer >= w.layer + (w.layer ? 0 : 1) || v.cls == W_PEDESTRIAN || f.a == e.a || f.b == e.a || f.a == e.b || f.b == e.b) return true;
				double ox = o.b.x - o.a.x, oy = o.b.y - o.a.y, det = dx * oy - dy * ox;
				if (fabs (det) < 1e-6) return true;
				double rx = o.a.x - a.x, ry = o.a.y - a.y, u = (rx * oy - ry * ox) / det, q = (rx * dy - ry * dx) / det;
				if (u < 0.0 || u > 1.0 || q < 0.0 || q > 1.0) return true;
				double at = s + u * l;
				up[i] = 1;
				H[e.a] = std::max (H[e.a], (float)(lift - 0.03 * at)), H[e.b] = std::max (H[e.b], (float)(lift - 0.03 * (e.len - at)));
				return true;
			});
			s += l;
		}
	}
	if (!wet.empty ()) Spans (rules, wet, H);
	// (a viaduct between its raised pieces stays up)
	for (int pass = 0; pass < 6; pass++)
		for (uint32_t i = 0; i < edges.size (); i++) {
			const Edge &e = edges[i];
			const Way &w = ways[e.way];
			if (!(w.flags & WF_BRIDGE) || (!up[i] && H[e.a] <= 0.0f && H[e.b] <= 0.0f) || (w.flags & WF_WATER && !up[i])) continue;
			for (int n : { e.a, e.b }) {
				bool all = node[n].size () > 1;
				for (uint32_t h : node[n]) all &= (ways[edges[h >> 1].way].flags & WF_BRIDGE) != 0;
				if (all) H[n] = std::max (H[n], (float)(RAISE * std::max (1, (int)w.layer)));
			}
		}
	// the ramps
	typedef std::pair<float, int> Q;
	std::priority_queue<Q> q;
	for (int n = 0; n < (int)H.size (); n++) if (H[n] > 0.0f) q.push ({ H[n], n });
	while (!q.empty ()) {
		auto [h, n] = q.top (); q.pop ();
		if (h < H[n]) continue;
		for (uint32_t k : node[n]) {
			const Edge &e = edges[k >> 1];
			int m = k & 1 ? e.a : e.b;
			float v = (float)(h - Slope (e) * e.len);
			if (v > 0.3f && v > H[m]) H[m] = v, q.push ({ v, m });
		}
	}
	for (Edge &e : edges) e.ha = H[e.a] > 0.3f ? H[e.a] : 0.0f, e.hb = H[e.b] > 0.3f ? H[e.b] : 0.0f, e.raised = e.ha > 0.0f || e.hb > 0.0f || e.span;
}

// Where a street's markings end at a crossing: a street that runs on across a
// lesser one keeps its own (a T, a side street); the others stop at the edge
// of the asphalt they meet.
void OsmCity::Junctions (const WayRules &rules)
{
	auto dir = [&](uint32_t h) { // (out of the node)
		const Edge &e = edges[h >> 1];
		PF a = h & 1 ? pts[e.p0 + e.n - 1] : pts[e.p0], b = h & 1 ? pts[e.p0 + e.n - 2] : pts[e.p0 + 1];
		return atan2 (b.y - a.y, b.x - a.x);
	};
	auto rank = [&](uint32_t h) { uint8_t c = ways[edges[h >> 1].way].cls; return c == W_LINK ? 4 : c == W_RAMP ? 1 : c == W_LIVING || c == W_PEDESTRIAN ? 6 : (int)c; };
	for (auto &N : node) {
		if (N.size () < 3) continue;
		std::vector<double> a;
		for (uint32_t h : N) a.push_back (dir (h));
		std::vector<int> mate (N.size (), -1);
		auto turn = [&](size_t i, size_t j) { return PI_ - fabs (std::remainder (a[i] - a[j], 2.0 * PI_)); }; // (0: straight on)
		for (size_t i = 0; i < N.size (); i++) {
			double best = 0.62;
			for (size_t j = 0; j < N.size (); j++) if (j != i && turn (i, j) + 0.1 * abs (rank (N[i]) - rank (N[j])) < best) best = turn (i, j) + 0.1 * abs (rank (N[i]) - rank (N[j])), mate[i] = (int)j;
		}
		for (size_t i = 0; i < N.size (); i++) {
			const bool pair = mate[i] >= 0 && mate[mate[i]] == (int)i;
			double back = -1.0;
			bool stop = false;
			for (size_t j = 0; j < N.size (); j++) {
				if (j == i || (pair && (int)j == mate[i])) continue;
				bool minor = rank (N[j]) == W_SERVICE ? rank (N[i]) != W_SERVICE : pair && (N.size () == 3 || rank (N[j]) > rank (N[i]) || rank (N[i]) <= W_TRUNK);
				if (minor) continue;
				stop = true;
				double sn = fabs (sin (a[i] - a[j]));
				back = std::max (back, 0.5 * ways[edges[N[j] >> 1].way].w / std::max (sn, 0.45));
			}
			if (stop) { Edge &e = edges[N[i] >> 1]; (N[i] & 1 ? e.jb : e.ja) = (float)std::min (back, 18.0); }
		}
	}
	(void)rules;
}

// the walks: at each node on into the next street on the left (block on the left)
void OsmCity::Walks ()
{
	auto in = [&](const Edge &e) { const Way &w = ways[e.way]; return w.cls <= W_PEDESTRIAN || w.cls == W_LINK || w.cls == W_RAMP; };
	std::vector<uint32_t> next (edges.size () * 2, ~0u);
	for (auto &N : node) {
		std::vector<std::pair<double, uint32_t>> o; // (angle, half edge out of the node)
		for (uint32_t h : N) {
			const Edge &e = edges[h >> 1];
			if (!in (e)) continue;
			PF a = h & 1 ? pts[e.p0 + e.n - 1] : pts[e.p0], b = h & 1 ? pts[e.p0 + e.n - 2] : pts[e.p0 + 1];
			o.push_back ({ atan2 (b.y - a.y, b.x - a.x), h });
		}
		std::sort (o.begin (), o.end ());
		// (arriving by the twin of o[i], the next is the one clockwise of o[i])
		for (size_t i = 0; i < o.size (); i++) next[o[i].second ^ 1] = o[(i + o.size () - 1) % o.size ()].second;
	}
	std::vector<uint8_t> done (next.size (), 0);
	for (uint32_t h = 0; h < next.size (); h++) {
		if (done[h] || next[h] == ~0u) continue;
		Face F{ (uint32_t)walk.size (), 0, 1e9f, -1e9f, 1e9f, -1e9f, 0.0 };
		for (uint32_t k = h; k != ~0u && !done[k]; k = next[k]) {
			done[k] = 1, walk.push_back (k), F.n++;
			const Edge &e = edges[k >> 1];
			double sg = k & 1 ? -1.0 : 1.0;
			for (uint32_t i = 0; i < e.n; i++) {
				PF p = pts[e.p0 + i];
				F.x0 = std::min (F.x0, p.x), F.x1 = std::max (F.x1, p.x), F.y0 = std::min (F.y0, p.y), F.y1 = std::max (F.y1, p.y);
				if (i) { PF q = pts[e.p0 + i - 1]; F.area += 0.5 * sg * ((double)q.x * p.y - (double)q.y * p.x); }
			}
		}
		faces.push_back (F);
	}
	// where they are: small ones all over their box, the others along their streets
	fx = (int)(-2.0 * gx0 / FCELL) + 1, fy = (int)(-2.0 * gy0 / FCELL) + 1;
	faceCell.resize ((size_t)fx * fy);
	auto add = [&](uint32_t f, double x0, double x1, double y0, double y1) {
		for (int j = std::max (0, (int)((y0 - gy0) / FCELL)); j <= std::min (fy - 1, (int)((y1 - gy0) / FCELL)); j++)
			for (int i = std::max (0, (int)((x0 - gx0) / FCELL)); i <= std::min (fx - 1, (int)((x1 - gx0) / FCELL)); i++) {
				auto &c = faceCell[(size_t)j * fx + i];
				if (c.empty () || c.back () != f) c.push_back (f);
			}
	};
	for (uint32_t f = 0; f < faces.size (); f++) {
		const Face &F = faces[f];
		if ((double)(F.x1 - F.x0) * (F.y1 - F.y0) < 4e6) { add (f, F.x0, F.x1, F.y0, F.y1); continue; }
		for (uint32_t k = F.h0; k < F.h0 + F.n; k++) {
			const Edge &e = edges[walk[k] >> 1];
			for (uint32_t i = 0; i + 1 < e.n; i++) { PF a = pts[e.p0 + i], b = pts[e.p0 + i + 1]; add (f, std::min (a.x, b.x) - 60, std::max (a.x, b.x) + 60, std::min (a.y, b.y) - 60, std::max (a.y, b.y) + 60); }
		}
	}
	for (uint32_t i = 0; i < edges.size (); i++) if (edges[i].raised || (ways[edges[i].way].flags & WF_WATER)) decks.push_back (i);
}

void OsmCity::FacesNear (double x0, double x1, double y0, double y1, std::vector<uint32_t> &out) const
{
	out.clear ();
	for (int j = std::max (0, (int)((y0 - gy0) / FCELL)); j <= std::min (fy - 1, (int)((y1 - gy0) / FCELL)); j++)
		for (int i = std::max (0, (int)((x0 - gx0) / FCELL)); i <= std::min (fx - 1, (int)((x1 - gx0) / FCELL)); i++) {
			auto &c = faceCell[(size_t)j * fx + i];
			out.insert (out.end (), c.begin (), c.end ());
		}
	std::sort (out.begin (), out.end ());
	out.erase (std::unique (out.begin (), out.end ()), out.end ());
}

// ----------------------------------------------------------------------
// the ground

thread_local bool OsmCity::farAway = false;

std::shared_ptr<const OsmCity::LandTile> OsmCity::Tile (int ti, int tj) const
{
	const int key = tj * lx + ti;
	{
		std::lock_guard<std::mutex> lk (tileMtx);
		for (const auto &m : tiles) { auto it = m.find (key); if (it != m.end ()) return it->second; }
	}
	auto T = std::make_shared<LandTile> ();
	const double ox = gx0 + ti * LTILE, oy = gy0 + tj * LTILE, st = LTILE / LN;
	const uint32_t c0 = tileStart[key], c1 = tileStart[key + 1];
	const bool whole = Whole (ox, ox + LTILE, oy, oy + LTILE);
	std::vector<uint8_t> k (LN * LN, 0);
	bool wet = false, river = false;
	// (kept by the thread: the ground's threads make many of these at a time, each waiting for the
	// allocator's lock, and the main thread with them)
	thread_local std::vector<float> xs, d;
	thread_local std::vector<uint8_t> in;
	auto paint = [&](const Area &a, double off, int n, double step, auto put) { // (the points of an n x n grid from (ox, oy) + off inside)
		int j0 = std::max (0, (int)ceil ((a.y0 - oy - off) / step)), j1 = std::min (n - 1, (int)floor ((a.y1 - oy - off) / step));
		for (int j = j0; j <= j1; j++) {
			const float y = (float)(oy + off + j * step);
			xs.clear ();
			const int row = (int)floor ((y - gy0) / LTILE) - a.j0;
			if (row < 0 || row >= a.nj) continue;
			for (uint32_t i = rowStart[a.row0 + row]; i < rowStart[a.row0 + row + 1]; i++) {
				PF p = apts[rowEdge[i].first], q = apts[rowEdge[i].second];
				if ((p.y > y) != (q.y > y)) xs.push_back (p.x + (q.x - p.x) * (y - p.y) / (q.y - p.y));
			}
			std::sort (xs.begin (), xs.end ());
			for (size_t i = 0; i + 1 < xs.size (); i += 2)
				for (int x = std::max (0, (int)ceil ((xs[i] - ox - off) / step)); x < n && ox + off + x * step < xs[i + 1]; x++) put (j * n + x);
		}
	};
	for (int pass = 0; pass < 2; pass++) // (the water over all)
		for (uint32_t c = c0; c < c1; c++) {
			const Area &a = areas[tileArea[c]];
			const bool w = LandWet (a.kind);
			if (w != (pass == 1)) continue;
			wet |= w, river |= a.kind == L_RIVER;
			paint (a, 0.5 * st, LN, st, [&](int i) { k[i] = a.kind; });
		}
	if (!whole) for (int j = 0; j < LN; j++) for (int i = 0; i < LN; i++) if (Hole (ox + (i + 0.5) * st, oy + (j + 0.5) * st)) k[j * LN + i] = L_NONE;
	if (std::all_of (k.begin (), k.end (), [&](uint8_t v) { return v == k[0]; })) k.resize (1);
	T->kind = std::move (k);
	for (int rv = 0; rv < 2; rv++) {
		if (rv ? !river : !wet) continue;
		const int M = LN + 1;
		d.assign (M * M, LAND_FAR * LAND_FAR); // (squares, until all edges are through)
		in.assign (M * M, 0);
		std::vector<uint16_t> dw (rv ? 0 : M * M, 0), iw (dw); // (the water of the nearest edge, of the area)
		for (uint32_t c = c0; c < c1; c++) {
			const Area &a = areas[tileArea[c]];
			const uint16_t wk = waterOf[tileArea[c]];
			if (!LandWet (a.kind) || (rv && a.kind != L_RIVER)) continue;
			paint (a, 0.0, M, st, [&](int i) { in[i] |= a.kind == L_SEA ? 3 : 1; if (!rv) iw[i] = in[i] & 2 ? 0 : wk; }); // (a river in the sea's own area is the sea)
			for (int row = std::max (0, tj - 1 - a.j0); row <= std::min (a.nj - 1, tj + 1 - a.j0); row++) {
				for (uint32_t i = rowStart[a.row0 + row]; i < rowStart[a.row0 + row + 1]; i++) {
					if (inner[rowEdge[i].second] == 1) continue;
					const PF s = apts[rowEdge[i].first], q = apts[rowEdge[i].second];
					const double rx0 = std::min (s.x, q.x) - LAND_FAR - ox, rx1 = std::max (s.x, q.x) + LAND_FAR - ox;
					if (rx1 < 0.0 || rx0 > LTILE) continue;
					const double ry0 = std::min (s.y, q.y) - LAND_FAR - oy, ry1 = std::max (s.y, q.y) + LAND_FAR - oy;
					if (ry1 < 0.0 || ry0 > LTILE) continue;
					double dx = q.x - s.x, dy = q.y - s.y, l2 = std::max (1e-9, dx * dx + dy * dy);
					const int x0 = std::max (0, (int)ceil (rx0 / st)), x1 = std::min (LN, (int)floor (rx1 / st));
					const double tx = dx / l2, ty = dy / l2, len = std::sqrt (l2), far = (LAND_FAR + 0.01) * len;
					for (int y = std::max (0, (int)ceil (ry0 / st)), y1 = std::min (LN, (int)floor (ry1 / st)); y <= y1; y++) {
						const double ey = oy + y * st - s.y;
						// (of a slanting edge only the points of the row that are near its line)
						int xa = x0, xb = x1;
						if (fabs (dy) > 1e-3 * len) {
							const double m = (s.x - ox + ey * dx / dy) / st, w = fabs (far / dy) / st;
							xa = std::max (xa, (int)ceil (std::max (m - w, -1.0))), xb = std::min (xb, (int)floor (std::min (m + w, LN + 1.0)));
						}
						float *o = &d[y * M];
						for (int x = xa; x <= xb; x++) {
							const double ex = ox + x * st - s.x, t = std::clamp (ex * tx + ey * ty, 0.0, 1.0);
							const double px = ex - t * dx, py = ey - t * dy;
							const float v = (float)(px * px + py * py);
							if (v < o[x] || (v == o[x] && !wk)) { o[x] = v; if (!rv) dw[y * M + x] = wk; }
						}
					}
				}
			}
		}
		if (!rv) { for (int i = 0; i < M * M; i++) if (in[i]) dw[i] = iw[i]; T->water = std::move (dw); }
		std::vector<int8_t> &o = rv ? T->rd : T->sd;
		o.resize (M * M);
		for (float &v : d) v = std::sqrt (v);
		if (!whole) for (int i = 0; i < M * M; i++) if (Hole (ox + (i % M) * st, oy + (i / M) * st)) in[i] = 0, d[i] = LAND_FAR;
		for (int i = 0; i < M * M; i++) o[i] = (int8_t)lround (std::min (d[i], LAND_FAR) * (in[i] ? -4.0f : 4.0f));
	}
	std::unordered_map<int, std::shared_ptr<const LandTile>> old; // (let go after the lock)
	std::lock_guard<std::mutex> lk (tileMtx);
	auto &mine = tiles[farAway ? 1 : 0];
	if (mine.size () > 3000) old.swap (mine); // (some 40 MB)
	return mine.emplace (key, T).first->second;
}

void OsmCity::WaterNear (double x, double y, float &sd, uint16_t &water) const
{
	sd = LAND_FAR, water = 0;
	const int ti = (int)floor ((x - gx0) / LTILE), tj = (int)floor ((y - gy0) / LTILE);
	if (ti < 0 || tj < 0 || ti >= lx || tj >= ly) return;
	const float px = (float)x, py = (float)y;
	float best = LAND_FAR * LAND_FAR;
	uint16_t near = 0, inside = 0;
	bool in = false;
	for (uint32_t c = tileStart[tj * lx + ti]; c < tileStart[tj * lx + ti + 1]; c++) {
		const Area &a = areas[tileArea[c]];
		if (!LandWet (a.kind)) continue;
		if (x < a.x0 - LAND_FAR || x > a.x1 + LAND_FAR || y < a.y0 - LAND_FAR || y > a.y1 + LAND_FAR) continue;
		const uint16_t wk = waterOf[tileArea[c]];
		bool odd = false;
		for (int row = std::max (0, tj - 1 - a.j0); row <= std::min (a.nj - 1, tj + 1 - a.j0); row++)
			for (uint32_t i = rowStart[a.row0 + row]; i < rowStart[a.row0 + row + 1]; i++) {
				const PF s = apts[rowEdge[i].first], q = apts[rowEdge[i].second];
				if (row == tj - a.j0 && (s.y > py) != (q.y > py) && s.x + (q.x - s.x) * (py - s.y) / (q.y - s.y) < px) odd = !odd;
				if (std::min (s.x, q.x) > px + LAND_FAR || std::max (s.x, q.x) < px - LAND_FAR || std::min (s.y, q.y) > py + LAND_FAR || std::max (s.y, q.y) < py - LAND_FAR || inner[rowEdge[i].second] == 1) continue;
				const float dx = q.x - s.x, dy = q.y - s.y, t = std::clamp (((px - s.x) * dx + (py - s.y) * dy) / std::max (1e-9f, dx * dx + dy * dy), 0.0f, 1.0f);
				const float ex = px - s.x - t * dx, ey = py - s.y - t * dy, d = ex * ex + ey * ey;
				if (d < best || (d == best && !wk)) best = d, near = wk;
			}
		if (odd) inside = in ? std::min (inside, wk) : wk, in = true; // (0: the sea)
	}
	if ((!gaps.empty () || cover.nx) && Hole (x, y)) return;
	sd = in ? -sqrtf (best) : sqrtf (best);
	water = in ? inside : near;
}

uint8_t OsmCity::Land (double x, double y, float *sd, float *river, uint16_t *water) const
{
	double u = (x - gx0) / LTILE, v = (y - gy0) / LTILE;
	int i = (int)floor (u), j = (int)floor (v);
	if (sd) *sd = LAND_FAR;
	if (river) *river = LAND_FAR;
	if (water) *water = 0;
	if (i < 0 || j < 0 || i >= lx || j >= ly) return L_NONE;
	// (the thread's last tiles: most calls find them)
	struct Last { uint64_t owner = 0; int key = -1; std::shared_ptr<const LandTile> t; };
	thread_local Last last[4];
	thread_local unsigned nth = 0;
	const int key = j * lx + i;
	const LandTile *t = nullptr;
	for (Last &l : last) if (l.owner == serial && l.key == key) t = l.t.get ();
	if (!t) {
		Last &l = last[nth++ & 3];
		l.t = Tile (i, j), l.owner = serial, l.key = key;
		t = l.t.get ();
	}
	u = (u - i) * LN, v = (v - j) * LN;
	int a = std::min ((int)u, LN - 1), b = std::min ((int)v, LN - 1);
	auto at = [&](const std::vector<int8_t> &d, float *o) {
		if (!o || d.empty ()) return;
		const int M = LN + 1;
		double fu = u - a, fv = v - b;
		const int8_t *p = &d[b * M + a];
		*o = (float)(0.25 * ((p[0] * (1 - fu) + p[1] * fu) * (1 - fv) + (p[M] * (1 - fu) + p[M + 1] * fu) * fv));
	};
	at (t->sd, sd), at (t->rd, river);
	if (water && !t->water.empty ()) { // (of its four points the one farthest in the water)
		const int M = LN + 1, q[4] = { b * M + a, b * M + a + 1, (b + 1) * M + a, (b + 1) * M + a + 1 };
		int n = 0;
		for (int k = 1; k < 4; k++) if (t->sd[q[k]] < t->sd[q[n]]) n = k;
		*water = t->water[q[n]];
	}
	return t->kind.size () == 1 ? t->kind[0] : t->kind[b * LN + a];
}

void OsmCity::LandMap (int n, double step, const std::function<void(double, double, double&, double&)> &at, double reach, uint8_t *kind, float *sd) const
{
	std::fill (kind, kind + (size_t)n * n, 0);
	std::fill (sd, sd + (size_t)n * n, (float)reach);
	std::vector<uint8_t> in ((size_t)n * n, 0);
	std::vector<PF> q;
	std::vector<uint32_t> start;
	std::vector<float> xs;
	// (which areas may touch it: by the map's corners and a margin)
	double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
	double c0, r0, cx, rx, cy, ry; // (the map from the plane: nearly linear, inverted at the centre)
	auto map = [&](double x, double y, double &c, double &r) { double la, ln; ToLatLng (x, y, la, ln); at (ln, la, c, r); };
	map (0, 0, c0, r0), map (1000, 0, cx, rx), map (0, 1000, cy, ry);
	double a = (cx - c0) / 1000, b = (cy - c0) / 1000, c = (rx - r0) / 1000, d = (ry - r0) / 1000, det = a * d - b * c;
	for (int k = 0; k < 4; k++) { double u = (k & 1 ? n : 0) - c0, v = (k & 2 ? n : 0) - r0, x = (d * u - b * v) / det, y = (a * v - c * u) / det; x0 = std::min (x0, x), x1 = std::max (x1, x), y0 = std::min (y0, y), y1 = std::max (y1, y); }
	const double m = reach + 0.01 * (x1 - x0) + 5.0, small = 6.0 * step;
	x0 -= m, y0 -= m, x1 += m, y1 += m;
	for (int pass = 0; pass < 2; pass++)
		for (const Area &A : areas) {
			const bool wet = LandWet (A.kind);
			if (wet != (pass == 1) || A.x1 < x0 || A.x0 > x1 || A.y1 < y0 || A.y0 > y1) continue;
			if (A.x1 - A.x0 < small * 0.25 && A.y1 - A.y0 < small * 0.25) continue;
			q.clear (), start.clear ();
			const uint32_t p0 = rings[A.r0].p0; // (an area's rings follow each other)
			double lo = 1e30, hi = -1e30;
			for (uint32_t r = A.r0; r < A.r0 + A.nr; r++) {
				start.push_back ((uint32_t)q.size ());
				for (uint32_t i = 0; i < rings[r].n; i++) {
					PF p = apts[rings[r].p0 + i];
					double u, v;
					map (p.x, p.y, u, v);
					q.push_back ({ (float)u, (float)v });
					lo = std::min (lo, v), hi = std::max (hi, v);
				}
			}
			start.push_back ((uint32_t)q.size ());
			for (int y = std::max (0, (int)ceil (lo - 0.5)); y <= std::min (n - 1, (int)floor (hi - 0.5)); y++) {
				const float Y = y + 0.5f;
				xs.clear ();
				for (size_t r = 0; r + 1 < start.size (); r++) {
					PF p = q[start[r + 1] - 1];
					for (uint32_t i = start[r]; i < start[r + 1]; i++) { PF s = q[i]; if ((p.y > Y) != (s.y > Y)) xs.push_back (p.x + (s.x - p.x) * (Y - p.y) / (s.y - p.y)); p = s; }
				}
				std::sort (xs.begin (), xs.end ());
				for (size_t i = 0; i + 1 < xs.size (); i += 2)
					for (int x = std::max (0, (int)ceil (xs[i] - 0.5f)); x < n && x + 0.5f < xs[i + 1]; x++) { kind[(size_t)y * n + x] = A.kind; if (wet) in[(size_t)y * n + x] = 1; }
			}
			if (!wet) continue;
			const float rp = (float)(reach / step), fs = (float)step;
			for (size_t r = 0; r + 1 < start.size (); r++) {
				PF p = q[start[r + 1] - 1];
				for (uint32_t i = start[r]; i < start[r + 1]; i++) {
					PF s = p, e = q[i];
					p = e;
					if (inner[p0 + i] == 1) continue;
					float dx = e.x - s.x, dy = e.y - s.y, l2 = std::max (1e-9f, dx * dx + dy * dy);
					int ya = std::max (0, (int)(std::min (s.y, e.y) - rp)), yb = std::min (n - 1, (int)(std::max (s.y, e.y) + rp)), xa = std::max (0, (int)(std::min (s.x, e.x) - rp)), xb = std::min (n - 1, (int)(std::max (s.x, e.x) + rp));
					for (int y = ya; y <= yb; y++)
						for (int x = xa; x <= xb; x++) {
							float ex = x + 0.5f - s.x, ey = y + 0.5f - s.y, t = std::clamp ((ex * dx + ey * dy) / l2, 0.0f, 1.0f);
							ex -= t * dx, ey -= t * dy;
							float v = sqrtf (ex * ex + ey * ey) * fs, &o = sd[(size_t)y * n + x];
							if (v < o) o = v;
						}
				}
			}
		}
	for (size_t i = 0; i < in.size (); i++) if (in[i]) sd[i] = -sd[i];
}

void OsmCity::Banks (double x0, double x1, double y0, double y1, const std::function<void(PF, PF, uint32_t)> &fn) const
{
	for (uint32_t k = 0; k < areas.size (); k++) {
		const Area &A = areas[k];
		if ((A.kind != L_RIVER && A.kind != L_WATER && A.kind != L_SEA) || A.x1 < x0 || A.x0 > x1 || A.y1 < y0 || A.y0 > y1) continue;
		for (uint32_t r = A.r0; r < A.r0 + A.nr; r++) {
			const Ring &g = rings[r];
			PF p = apts[g.p0 + g.n - 1];
			for (uint32_t i = 0; i < g.n; i++) {
				PF s = p, e = apts[g.p0 + i];
				p = e;
				double mx = 0.5 * (s.x + e.x), my = 0.5 * (s.y + e.y);
				if (mx < x0 || mx >= x1 || my < y0 || my >= y1 || inner[g.p0 + i] == 1 || inner[g.p0 + i] == 2 || Hole (mx, my)) continue;
				fn (s, e, k);
			}
		}
	}
}

void OsmCity::Shores (const std::function<void(PF, PF, uint16_t)> &fn) const
{
	const double X = hlng * kx - 3.0, Y = hlat * R - 3.0;
	for (uint32_t k = 0; k < areas.size (); k++) {
		if (!waterOf[k]) continue;
		for (uint32_t r = areas[k].r0; r < areas[k].r0 + areas[k].nr; r++) {
			const Ring &g = rings[r];
			PF p = apts[g.p0 + g.n - 1];
			for (uint32_t i = 0; i < g.n; i++) {
				PF s = p, e = apts[g.p0 + i];
				p = e;
				if (inner[g.p0 + i] || Hole (0.5 * (s.x + e.x), 0.5 * (s.y + e.y))) continue;
				if ((fabs (s.x) > X && fabs (e.x) > X) || (fabs (s.y) > Y && fabs (e.y) > Y)) continue; // (cut there)
				if (s.x != e.x || s.y != e.y) fn (s, e, waterOf[k]);
			}
		}
	}
}

/// which areas are one water: those that share a point, or a place of a 8 m grid
void OsmCity::Waters ()
{
	std::vector<uint32_t> up (areas.size ());
	for (uint32_t i = 0; i < up.size (); i++) up[i] = i;
	auto root = [&](uint32_t i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
	auto join = [&](uint32_t a, uint32_t b) { a = root (a), b = root (b); if (a != b) up[std::max (a, b)] = std::min (a, b); };
	const double G = 8.0;
	const int nu = (int)(2.0 * (hlng * kx + 40.0) / G) + 1, nv = (int)(2.0 * (hlat * R + 40.0) / G) + 1;
	std::vector<uint32_t> cell ((size_t)nu * nv, 0); // (area + 1)
	std::unordered_map<uint64_t, uint32_t> at;
	std::vector<float> xs;
	auto one = [&](uint32_t k) { return LandWet (areas[k].kind) && areas[k].kind != L_SEA; };
	for (uint32_t k = 0; k < areas.size (); k++) {
		const Area &a = areas[k];
		if (!one (k)) continue;
		for (uint32_t r = a.r0; r < a.r0 + a.nr; r++) for (uint32_t i = 0; i < rings[r].n; i++) {
			uint64_t b;
			memcpy (&b, &apts[rings[r].p0 + i], 8);
			auto [it, fresh] = at.try_emplace (b, k);
			if (!fresh) join (it->second, k);
		}
		for (int j = std::max (0, (int)ceil ((a.y0 - gy0) / G)); j <= std::min (nv - 1, (int)floor ((a.y1 - gy0) / G)); j++) {
			const float y = (float)(gy0 + j * G);
			const int row = (int)floor ((y - gy0) / LTILE) - a.j0;
			if (row < 0 || row >= a.nj) continue;
			xs.clear ();
			for (uint32_t i = rowStart[a.row0 + row]; i < rowStart[a.row0 + row + 1]; i++) {
				PF p = apts[rowEdge[i].first], q = apts[rowEdge[i].second];
				if ((p.y > y) != (q.y > y)) xs.push_back (p.x + (q.x - p.x) * (y - p.y) / (q.y - p.y));
			}
			std::sort (xs.begin (), xs.end ());
			for (size_t i = 0; i + 1 < xs.size (); i += 2)
				for (int x = std::max (0, (int)ceil ((xs[i] - gx0) / G)); x < nu && gx0 + x * G < xs[i + 1]; x++) {
					uint32_t &c = cell[(size_t)j * nu + x];
					if (c) join (c - 1, k); else c = k + 1;
				}
		}
	}
	waterOf.assign (areas.size (), 0);
	waters.assign (1, { false });
	for (uint32_t k = 0; k < areas.size (); k++) if (one (k)) {
		const uint32_t r = root (k); // (the first of them: numbered already)
		if (r == k) { if (waters.size () < 65535) waters.push_back ({ false }); waterOf[k] = (uint16_t)(waters.size () - 1); }
		else waterOf[k] = waterOf[r];
		waters[waterOf[k]].river |= areas[k].kind == L_RIVER;
	}
}

size_t OsmCity::Bytes () const
{
	size_t n = cover.v.size () + pts.size () * 8 + ways.size () * sizeof (Way) + edges.size () * sizeof (Edge) + segs.size () * sizeof (Seg) + areas.size () * sizeof (Area) + rings.size () * 8 + apts.size () * 8
		+ walk.size () * 4 + faces.size () * sizeof (Face) + (cellStart.size () + cellSeg.size () + tileStart.size () + tileArea.size () + rowStart.size () + 2 * rowEdge.size ()) * 4;
	for (auto &v : node) n += sizeof (v) + v.capacity () * 4;
	return n;
}

} // namespace cities
