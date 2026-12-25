// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "GroundTracks.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
	constexpr double STEP = 0.25;       // a new segment after this distance [m]
	constexpr double JUMP = 20.0;       // farther in one frame: no segment (moved, not rolled)
	constexpr double RANGE = 3000.0;    // drawn within this distance of the camera [m]
}

bool GroundTracks::Init (vkc::Context *c)
{
	ctx = c;
	for (auto &b : buf) {
		b = ctx->CreateBuffer (BUFFER_SIZE, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
		memset (b.mapped, 0, BUFFER_SIZE);
	}
	return true;
}

void GroundTracks::Shutdown ()
{
	if (!ctx) return;
	for (auto &b : buf) ctx->DestroyBuffer (b);
	ctx = nullptr;
}

void GroundTracks::Add (const Seg &s)
{
	if (segs.size() >= MAX_SEGS) segs.pop_front ();
	segs.push_back (s);
	candBody = nullptr; // (indices changed)
}

void GroundTracks::Contact (OBJHANDLE vessel, int idx, OBJHANDLE body, const VECTOR3 &gpos, const VECTOR3 &gnormal, double halfWidth, double depth)
{
	VECTOR3 bp;
	MATRIX3 R;
	oapiGetGlobalPos (body, &bp);
	oapiGetRotationMatrix (body, &R);
	VECTOR3 lp = tmul (R, gpos - bp), ln = unit (tmul (R, gnormal));
	Point &p = points[{ vessel, idx }];
	if (!p.contact || p.body != body) {
		// touchdown: the imprint of the gear (wider and a little deeper)
		Add ({ body, lp, lp, ln, 1.6 * halfWidth, 1.3 * depth, 1 });
		p.body = body, p.last = lp, p.contact = true;
		return;
	}
	double d = length (lp - p.last);
	if (d < STEP) return;
	if (d < JUMP) Add ({ body, p.last, lp, ln, halfWidth, depth, 0 });
	p.last = lp;
}

void GroundTracks::Skid (OBJHANDLE vessel, int idx, OBJHANDLE body, const VECTOR3 &gpos, const VECTOR3 &gnormal, double halfWidth, double dark)
{
	VECTOR3 bp;
	MATRIX3 R;
	oapiGetGlobalPos (body, &bp);
	oapiGetRotationMatrix (body, &R);
	VECTOR3 lp = tmul (R, gpos - bp), ln = unit (tmul (R, gnormal));
	Point &p = points[{ vessel, idx }];
	if (!p.contact || p.body != body) { p.body = body, p.last = lp, p.contact = true; return; }
	double d = length (lp - p.last);
	if (d < 1.2) return;
	if (d < JUMP) Add ({ body, p.last, lp, ln, halfWidth, dark, 4 });
	p.last = lp;
}

void GroundTracks::ForPaved ()
{
	const uint32_t MAX_SEGS = 384, RUN = 24, MAX_HEADS = MAX_SEGS / RUN;
	GpuSeg *g = (GpuSeg*)buf[frame].mapped;
	if (!g) return;
	g[0] = GpuSeg {};
	used = 1;
	if (segs.empty ()) return;
	OBJHANDLE body = nullptr;
	VECTOR3 pp{};
	MATRIX3 pr{};
	uint32_t n = 0, heads = 0;
	VECTOR3 lo{}, hi{};
	double hw = 0.0;
	const uint32_t first = 1 + MAX_HEADS;
	uint32_t runStart = 0;
	auto close = [&]() {
		if (n == runStart) return;
		GpuSeg &h = g[1 + heads++];
		VECTOR3 c = (lo + hi) * 0.5;
		h = GpuSeg {};
		h.a[0] = (float)c.x, h.a[1] = (float)c.y, h.a[2] = (float)c.z, h.a[3] = (float)(length (hi - c) + 2.0 * hw + 1.0);
		h.b[0] = (float)(first + runStart), h.b[1] = (float)(n - runStart);
		runStart = n;
	};
	for (size_t i = segs.size (); i-- > 0 && n < MAX_SEGS; ) { // (the latest first)
		const Seg &s = segs[i];
		if (s.kind != 4 && s.kind != 2) continue;
		if (s.body != body) {
			if (body) break; // (one body's)
			body = s.body;
			oapiGetGlobalPos (body, &pp);
			oapiGetRotationMatrix (body, &pr);
		}
		VECTOR3 a = tmul (camRot, pp + mul (pr, s.a) - camPos), b = tmul (camRot, pp + mul (pr, s.b) - camPos), u = tmul (camRot, mul (pr, s.n));
		if (length (a) > 1500.0) continue;
		if (n - runStart >= RUN) close ();
		if (heads >= MAX_HEADS) break;
		if (n == runStart) lo = _V(1e30, 1e30, 1e30), hi = _V(-1e30, -1e30, -1e30), hw = 0.0;
		GpuSeg &e = g[first + n++];
		e.a[0] = (float)a.x, e.a[1] = (float)a.y, e.a[2] = (float)a.z, e.a[3] = (float)s.hw;
		e.b[0] = (float)b.x, e.b[1] = (float)b.y, e.b[2] = (float)b.z, e.b[3] = (float)s.depth;
		e.up[0] = (float)u.x, e.up[1] = (float)u.y, e.up[2] = (float)u.z, e.up[3] = (float)s.kind;
		for (int m = 0; m < 3; m++)
			lo.data[m] = std::min (lo.data[m], std::min (a.data[m], b.data[m])), hi.data[m] = std::max (hi.data[m], std::max (a.data[m], b.data[m]));
		hw = std::max (hw, s.hw);
	}
	if (heads < MAX_HEADS) close ();
	if (!n) return;
	g[0].b[0] = 1.0f, g[0].b[1] = (float)heads;
	used = first + n;
}

void GroundTracks::Scorch (OBJHANDLE body, const VECTOR3 &gpos, const VECTOR3 &gnormal, double radius, double depth)
{
	VECTOR3 bp;
	MATRIX3 R;
	oapiGetGlobalPos (body, &bp);
	oapiGetRotationMatrix (body, &R);
	VECTOR3 lp = tmul (R, gpos - bp), ln = unit (tmul (R, gnormal));
	Add ({ body, lp, lp, ln, radius, depth, 2 });
}

void GroundTracks::BlastHalo (OBJHANDLE body, const VECTOR3 &gpos, const VECTOR3 &gnormal, double radius)
{
	VECTOR3 bp;
	MATRIX3 R;
	oapiGetGlobalPos (body, &bp);
	oapiGetRotationMatrix (body, &R);
	VECTOR3 lp = tmul (R, gpos - bp), ln = unit (tmul (R, gnormal));
	Add ({ body, lp, lp, ln, radius, 0.0, 3 });
}

void GroundTracks::NoContact (OBJHANDLE vessel, int idx)
{
	auto it = points.find ({ vessel, idx });
	if (it != points.end()) it->second.contact = false;
}

void GroundTracks::BeginFrame (uint32_t f, const VECTOR3 &cp, const MATRIX3 &cr)
{
	frame = f, used = 0;
	camPos = cp, camRot = cr;
	candBody = nullptr;
	tiles.clear ();
	ForPaved ();
}

void GroundTracks::ForTile (OBJHANDLE body, const VECTOR3 &ppos, const MATRIX3 &prot, const VECTOR3 &centreDir, double angRadius, float out[2])
{
	out[0] = (float)used, out[1] = 0.0f;
	if (segs.empty() || !buf[frame].mapped) return;
	if (candBody != body) {
		// this body's segments near the camera (scorch marks first: kept if
		// the entries run out)
		candBody = body;
		cand.clear ();
		tiles.clear ();
		groups.clear ();
		VECTOR3 cl = tmul (prot, camPos - ppos);
		double R = oapiGetSize (body);
		for (uint32_t i = 0; i < segs.size(); i++) {
			const Seg &s = segs[i];
			if (s.kind != 4 && s.body == body && length (s.a - cl) < RANGE) {
				// (as wide as the shading reaches: scorch marks are wide)
				double e = std::min ((2.0 + 1.8 * s.hw) / R, PI);
				cand.push_back ({ i, unit (s.a), unit (s.b), e, cos (e), sin (e) });
			}
		}
		std::stable_partition (cand.begin(), cand.end(), [this](const Cand &c) { return segs[c.i].kind >= 2; }); // (scorch marks, blast halos)
		// caps: the mean direction, and the largest angle to an end plus its
		// width (angles by atan2: acos loses metres near 1)
		auto angle = [](const VECTOR3 &u, const VECTOR3 &v) { return atan2 (length (crossp (u, v)), dotp (u, v)); };
		auto cap = [&](uint32_t b, uint32_t e) {
			VECTOR3 c{};
			for (uint32_t k = b; k < e; k++) c += cand[k].ua + cand[k].ub;
			c = unit (c);
			double r = 0.0;
			for (uint32_t k = b; k < e; k++)
				r = std::max (r, std::max (angle (c, cand[k].ua), angle (c, cand[k].ub)) + cand[k].e);
			r = std::min (r * 1.0001 + 1e-12, PI);
			return Cap { c, r, cos (r), sin (r), b, e };
		};
		for (uint32_t b = 0; b < cand.size(); b += GROUP) groups.push_back (cap (b, std::min<uint32_t> (b + GROUP, (uint32_t)cand.size())));
		if (!cand.empty()) all = cap (0, (uint32_t)cand.size());
	}
	if (cand.empty()) return;
	// a cap of angular radius r reaches the tile (radius A, with the margin)
	// if the angle between their centres is at most A + r: cos (A + r) by
	// the sum formula (no trigonometry per test)
	double A = std::min (angRadius * 1.2, PI), cA = cos (A), sA = sin (A);
	auto reaches = [&](const Cap &c) {
		return A + c.r >= PI || dotp (c.c, centreDir) >= c.ce * cA - c.se * sA;
	};
	if (!reaches (all)) return;
	// (a tile drawn again in the frame: depth prepass, shadows, main pass)
	auto key = std::make_tuple (centreDir.x, centreDir.y, centreDir.z, angRadius);
	auto it = tiles.find (key);
	if (it != tiles.end()) { out[0] = (float)it->second.first, out[1] = (float)it->second.second; return; }
	// the entries: a head for each run that reaches the tile (the sphere its
	// segments' shading lies in, their first entry and number: a pixel
	// outside passes over the run), then the segments
	GpuSeg *g = (GpuSeg*)buf[frame].mapped;
	uint32_t nh = 0, heads = 0;
	for (const Cap &gr : groups) if (reaches (gr)) nh++;
	if (used + nh >= MAX_GPU) { tiles[key] = { used, 0 }; return; }
	uint32_t n = nh;
	bool full = false;
	for (const Cap &gr : groups) {
		if (full) break;
		if (!reaches (gr)) continue;
		const uint32_t first = used + n;
		VECTOR3 lo = _V(1e30, 1e30, 1e30), hi = _V(-1e30, -1e30, -1e30);
		double hw = 0.0;
		for (uint32_t k = gr.begin; k < gr.end; k++) {
			const Cand &cd = cand[k];
			const Seg &s = segs[cd.i];
			// (both ends tested: segments are short against tiles; their width
			// too: within A + e, cos (A + e) by the sum formula as above)
			double cosLim = A + cd.e >= PI ? -1.0 : cd.ce * cA - cd.se * sA;
			if (dotp (cd.ua, centreDir) < cosLim && dotp (cd.ub, centreDir) < cosLim) continue;
			if (used + n >= MAX_GPU) { full = true; break; }
			VECTOR3 a = tmul (camRot, ppos + mul (prot, s.a) - camPos);
			VECTOR3 b = tmul (camRot, ppos + mul (prot, s.b) - camPos);
			VECTOR3 u = tmul (camRot, mul (prot, s.n));
			GpuSeg &e = g[used + n++];
			e.a[0] = (float)a.x, e.a[1] = (float)a.y, e.a[2] = (float)a.z, e.a[3] = (float)s.hw;
			e.b[0] = (float)b.x, e.b[1] = (float)b.y, e.b[2] = (float)b.z, e.b[3] = (float)s.depth;
			e.up[0] = (float)u.x, e.up[1] = (float)u.y, e.up[2] = (float)u.z, e.up[3] = (float)s.kind;
			for (int m = 0; m < 3; m++)
				lo.data[m] = std::min (lo.data[m], std::min (a.data[m], b.data[m])), hi.data[m] = std::max (hi.data[m], std::max (a.data[m], b.data[m]));
			hw = std::max (hw, s.hw);
		}
		if (used + n == first) continue;
		// (the shading reaches 1.8 half widths to the side, whatever the
		// height over the segment: twice that, for ground that falls away)
		GpuSeg &h = g[used + heads++];
		VECTOR3 c = (lo + hi) * 0.5;
		h = GpuSeg {};
		h.a[0] = (float)c.x, h.a[1] = (float)c.y, h.a[2] = (float)c.z, h.a[3] = (float)(length (hi - c) + 3.6 * hw + 1.0);
		h.b[0] = (float)first, h.b[1] = (float)(used + n - first);
	}
	out[1] = (float)heads;
	tiles[key] = { used, heads };
	used += n;
}
