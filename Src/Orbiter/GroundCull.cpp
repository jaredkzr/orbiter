// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "GroundCull.h"
#include "Planet.h"
#include "Log.h"
#include "elevmgr.h"
#include "Parallel.h"
#include "Sea.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {
	const size_t CELLS_MAX = 60000;
	const double SLACK = 0.3;       // [m] what the ground may rise between the nodes, besides as much as it differs from node to node
	const double RADIUS_MIN = 1e5;  // [m] (smaller bodies, and the poles: no cells)
	const double LAT_MAX = 80.0*RAD;
	inline uint64_t Key (int32_t a, int32_t b) { return ((uint64_t)(uint32_t)a << 32) | (uint32_t)b; }
}

double GroundCeiling::LngScale (int32_t ilat) const
{
	const double R = planet->Size ();
	return R * cos (((ilat >> 12) * 4096.0 + 2048.0) / R); // (the same for 4 km of rows)
}

GroundCeiling::Cell GroundCeiling::Ground (double lat, double lng, int reslvl) const
{
	Vector nh (0, 1, 0);
	// (the ground from above: decks count)
	double e = planet->ElevMgr ()->ElevationUnder (lat, lng, 1e30, reslvl, nullptr, &nh);
	// (under water the seabed, as Look has it: at the sea's surface all of a
	// wreck in the water was near the ground)
	if (sea::Sea *sea = planet->GetSea (); sea && (fabs (e) < 1.0 || sea->Inland (lat, lng))) {
		const sea::Point w = sea->At (lat, lng);
		if (w.water) return Cell { (float)w.seabed, 1.0f };
	}
	return Cell { (float)e, (float)nh.y };
}

const GroundCeiling::Cell &GroundCeiling::Node (int32_t ilat, int32_t ilng, int reslvl)
{
	auto it = nodes.find (Key (ilat, ilng));
	if (it != nodes.end ()) return it->second;
	return nodes.emplace (Key (ilat, ilng), Ground (ilat / planet->Size (), ilng / LngScale (ilat), reslvl)).first->second;
}

const GroundCeiling::Cell &GroundCeiling::At (int32_t ilat, int32_t ilng, int reslvl)
{
	const unsigned rv = planet->ElevMgr ()->Revision ();
	if (reslvl != lvl || rv != rev || cells.size () > CELLS_MAX) Clear (), lvl = reslvl, rev = rv;
	auto it = cells.find (Key (ilat, ilng));
	if (it != cells.end ()) return it->second;
	// (its corners; in the last row of a scale's band the upper two are off by
	// metres at most: they are taken at this row's scale)
	double lo = 1e30, hi = -1e30, cn = 1.0;
	const bool band = ((ilat + 1) >> 12) != (ilat >> 12);
	for (int k = 0; k < 4; k++) {
		Cell c;
		if (band && k >= 2) c = Ground ((ilat + 1) / planet->Size (), (ilng + (k & 1)) / LngScale (ilat), reslvl);
		else c = Node (ilat + (k >> 1), ilng + (k & 1), reslvl);
		lo = std::min (lo, (double)c.top), hi = std::max (hi, (double)c.top), cn = std::min (cn, (double)c.cosn);
	}
	return cells.emplace (Key (ilat, ilng), Cell { (float)(hi + (hi - lo) + SLACK), (float)std::max (1.5 * cn - 0.5, 0.0) }).first->second;
}

GroundCull::GroundCull (const Planet *_planet, const StateVectors &_P0, const StateVectors &_s, int _reslvl, double _margin)
: planet (_planet), P0 (_P0), s (_s), margin (_margin), reslvl (_reslvl)
{
	if (!planet || !planet->ElevMgr () || planet->Size () < RADIUS_MIN) return;
	p0 = tmul (P0.R, s.pos - P0.pos);
	double rad;
	planet->LocalToEquatorial (p0, lng0, lat0, rad);
	if (fabs (lat0) > LAT_MAX) return;
	R.Set (s.R);
	R.tpremul (P0.R);
	Rp = planet->Size ();
	clat = cos (lat0);
	const double sl = sin (lat0), cg = cos (lng0), sg = sin (lng0);
	e = Vector (-sg, 0, cg);
	n = Vector (-sl*cg, clat, -sl*sg);
	gc = planet->Ceiling ();
}

bool GroundCull::Over (double alt, double x, double z, double r) const
{
	const double y0 = lat0 * Rp + z;
	for (int32_t i = (int32_t)floor (y0 - r), i1 = (int32_t)floor (y0 + r); i <= i1; i++) {
		const double k = gc->LngScale (i), x0 = (lng0 + x / (Rp * clat)) * k;
		for (int32_t j = (int32_t)floor (x0 - r), j1 = (int32_t)floor (x0 + r); j <= j1; j++) {
			const GroundCeiling::Cell &c = gc->At (i, j, reslvl);
			if ((alt - c.top) * c.cosn - collision::SKIN <= margin) return false;
		}
	}
	return true;
}

bool GroundCull::Clear (const collision::Hull &h) const
{
	if (!gc || h.radius > 4.0) return false; // (a large one: its points)
	const Vector d (mul (R, h.centre));
	return Over ((p0 + d).length () - Rp - h.radius, dotp (d, e), dotp (d, n), h.radius);
}

bool GroundCull::Clear (const Vector &v) const
{
	if (!gc) return false;
	const Vector d (mul (R, v));
	return Over ((p0 + d).length () - Rp, dotp (d, e), dotp (d, n), 0.0);
}

void GroundCull::Add (const collision::Hull &h, std::vector<Point> &pts) const
{
	const bool all = Clear (h);
	if (all && !Check ()) return;
	for (const Vector &v : h.v) {
		const bool clear = all || Clear (v);
		if (clear && !Check ()) continue;
		Point p;
		p.pg = v; // (Look)
		p.clear = clear;
		pts.push_back (p);
	}
}

void GroundCull::Look (const CelestialBody *body, double rmax, double alt0, const char *name, std::vector<Point> &pts) const
{
	const size_t GRAIN = 128;
	const double size = body->Size ();
	parallel::For (pts.size (), 4 * GRAIN, [&] (size_t i, size_t i1) {
		for (; i < i1; i++) {
			Point &p = pts[i];
			p.pg = s.pos + mul (s.R, p.pg);
			p.pl = tmul (P0.R, p.pg - P0.pos);
			body->LocalToEquatorial (p.pl, p.lng, p.lat, p.rad);
			p.elev = 0.0, p.water = false;
		}
	});
	// (the sea's own map is this thread's)
	ElevationManager *emgr = planet ? planet->ElevMgr () : nullptr;
	if (sea::Sea *sea = emgr ? planet->GetSea () : nullptr)
		for (Point &p : pts) {
			if (p.rad > rmax || sea->KnownDry (p.lat, p.lng)) continue;
			sea::Point w = sea->At (p.lat, p.lng);
			if (w.water) p.water = true, p.elev = w.seabed; // (under water: the seabed)
		}
	parallel::For (pts.size (), GRAIN, [&] (size_t i, size_t i1) {
		static thread_local std::vector<ElevationTile> tiles (4);
		static thread_local unsigned owner = 0;
		if (emgr && owner != emgr->Serial ()) { // (another planet, or another session's)
			for (ElevationTile &t : tiles) t.Clear ();
			owner = emgr->Serial ();
		}
		for (; i < i1; i++) {
			Point &p = pts[i];
			if (p.rad > rmax) { p.C = 1e30; continue; }
			Vector nh (0, 1, 0); // terrain normal (local horizon frame)
			// (not a deck over the point, nor over where the step began)
			if (emgr && !p.water) p.elev = emgr->ElevationUnder (p.lat, p.lng, std::max (p.rad - size, alt0), reslvl, &tiles, &nh);
			double slng = sin(p.lng), clng = cos(p.lng), slat = sin(p.lat), clat = cos(p.lat);
			Matrix L2H (-slng,0,clng, clat*clng,slat,clat*slng, -slat*clng,clat,-slat*slng);
			p.n = tmul (L2H, nh);
			p.C = (p.rad - size - p.elev) * dotp (p.n, p.pl/p.rad);
			if (emgr && !p.water && p.C <= margin + collision::SKIN)
				GroundFoot (body, p.pl, p.rad - size - p.elev, p.n, p.C, [&] (double lat, double lng) { return emgr->ElevationUnder (lat, lng, std::max (p.rad - size, alt0), reslvl, &tiles); });
			p.C -= collision::SKIN;
		}
	});
	if (Check ())
		for (const Point &p : pts) if (p.clear && p.C <= margin) Missed (name, p.C, margin);
	pts.erase (std::remove_if (pts.begin (), pts.end (), [this] (const Point &p) { return p.C > margin; }), pts.end ());
}

bool GroundCull::Check ()
{
	static const bool on = [] { const char *e = getenv ("ORBITER_GROUND_CHECK"); return e && atoi (e) != 0; } ();
	return on;
}

void GroundCull::Missed (const char *name, double C, double margin)
{
	LOGOUT_ERR ("GroundCull: a point of %s taken as clear of the ground is %0.3f m from it (margin %0.3f m)", name, C, margin);
}
