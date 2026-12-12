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

bool GroundClearing::Bounds (const Base *b, Vector &dir, double &radius) const
{
	auto s = Get ();
	if (s) for (const Entry &e : *s)
		if (e.owner == b) { dir = e.dir, radius = e.radius; return true; }
	return false;
}
