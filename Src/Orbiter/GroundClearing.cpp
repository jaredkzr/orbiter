// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "GroundClearing.h"
#include "Base.h"
#include "Orbiter.h"
#include <algorithm>
#include <cmath>

extern Orbiter *g_pOrbiter;

void GroundClearing::Set (const Base *b)
{
	if (!b) return;
	basetext::Doc d;
	Entry e;
	e.owner = b;
	if (basetext::Parse (b->SourceText (), d)) e.rects = basekit::Footprints (d, g_pOrbiter->Kit ());
	double lng, lat;
	b->EquPos (lng, lat);
	e.dir = Vector (cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng));
	e.east = Vector (-sin (lng), 0, cos (lng));
	e.north = Vector (-sin (lat) * cos (lng), cos (lat), -sin (lat) * sin (lng));
	e.radius = 0.0;
	for (const basekit::Rect &r : e.rects) e.turn.push_back ({ cos (r.rotDeg * RAD), sin (r.rotDeg * RAD) });
	for (const basekit::Rect &r : e.rects) e.radius = std::max (e.radius, std::hypot (r.x, r.z) + std::hypot (r.hx, r.hz));
	std::lock_guard<std::mutex> lk (wmtx);
	auto s = std::make_shared<Snapshot> ();
	if (auto old = Get ()) for (const Entry &o : *old) if (o.owner != b) s->push_back (o);
	if (!e.rects.empty ()) s->push_back (e);
	Put (s);
}

void GroundClearing::Remove (const Base *b)
{
	std::lock_guard<std::mutex> lk (wmtx);
	auto old = Get ();
	if (!old) return;
	auto s = std::make_shared<Snapshot> ();
	for (const Entry &o : *old) if (o.owner != b) s->push_back (o);
	Put (s);
}

double GroundClearing::Distance (const Vector &dir) const
{
	double best = 1e30;
	auto s = Get ();
	if (!s) return best;
	for (const Entry &e : *s) {
		Vector d (dir - e.dir);
		if (d.length () * R - e.radius >= best) continue; // (all of it farther than the nearest so far)
		double x = -dotp (d, e.north) * R, z = dotp (d, e.east) * R; // (its frame: x south, z east)
		best = std::min (best, basekit::Distance (e.rects, x, z));
	}
	return best;
}

double GroundClearing::Cleared (const Vector &dir) const
{
	double best = 1e30;
	auto s = Get ();
	if (!s) return best;
	for (const Entry &e : *s) {
		Vector d (dir - e.dir);
		if (d.length () * R - e.radius >= best) continue;
		const double x = -dotp (d, e.north) * R, z = dotp (d, e.east) * R;
		struct Near { double x, z, d; } near[24]; // (towards the pieces about)
		int n = 0;
		for (size_t i = 0; i < e.rects.size (); i++) {
			const basekit::Rect &q = e.rects[i];
			const double c = e.turn[i].first, t = e.turn[i].second, dx = x - q.x, dz = z - q.z;
			double lx = c * dx + t * dz, lz = -t * dx + c * dz;
			lx -= std::clamp (lx, -q.hx, q.hx), lz -= std::clamp (lz, -q.hz, q.hz);
			const double l = std::hypot (lx, lz);
			best = std::min (best, l);
			if (l <= 0.0) return 0.0;
			if (l < CLEAR_GAP && n < 24) near[n++] = { (c * lx - t * lz) / l, (t * lx + c * lz) / l, l };
		}
		// (between two of them: one on either side)
		for (int i = 0; i < n; i++) for (int k = 0; k < i; k++)
			if (near[i].d + near[k].d < CLEAR_GAP && near[i].x * near[k].x + near[i].z * near[k].z < -0.5) return 0.0;
	}
	return best;
}

bool GroundClearing::Bounds (const Base *b, Vector &dir, double &radius) const
{
	auto s = Get ();
	if (s) for (const Entry &e : *s)
		if (e.owner == b) { dir = e.dir, radius = e.radius; return true; }
	return false;
}
