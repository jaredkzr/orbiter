// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Which points of a body are well clear of the ground, without looking up
// the terrain under each: an exact lookup (Planet::SolidElevation, with the
// procedural detail, the bases' levels and the sea) costs a microsecond,
// and a wreck of hundreds of hulls has ten thousand points, tested several
// times a step. A map of the ground's highest places in cells of a metre is
// filled as bodies come over them and kept (the ground does not move);
// points clear of it by more than the margin can't be in contact, and are
// skipped. The others are looked up as ever: the contacts are the same.
// =======================================================================

#ifndef __GROUNDCULL_H
#define __GROUNDCULL_H

#include "Celbody.h"
#include "CollisionHull.h"
#include "Vecmat.h"
#include <cstdint>
#include <unordered_map>
#include <vector>

class CelestialBody;
class Planet;

/// A point over ground whose tangent plane is steep there (a ledge, the edge of levelled ground): the plane reaches as
/// high as one likes, the ground does not. n: the ground's normal under the point pl (planet frame), C > 0 its distance
/// from that plane, h its height over the ground straight below; elev (lat, lng): the ground's height. Where the foot
/// of the point on the plane hangs in the air, the ground straight below is taken instead (n up, C = h)
template <class Elev> void GroundFoot (const CelestialBody *body, const Vector &pl, double h, Vector &n, double &C, Elev elev)
{
	const Vector up (pl.unit ());
	if (C <= 0.0 || C >= h || dotp (n, up) > 0.7) return;
	double lng, lat, rad;
	body->LocalToEquatorial (pl - n * C, lng, lat, rad);
	if (rad - body->Size () > elev (lat, lng) + 0.5) n = up, C = h;
}

/// A planet's ground from above, in cells of about a metre (main thread)
class GroundCeiling {
public:
	explicit GroundCeiling (const Planet *_planet): planet (_planet) {}
	struct Cell { float top, cosn; }; ///< not higher than top [m]; its normal's least vertical component
	const Cell &At (int32_t ilat, int32_t ilng, int reslvl);
	/// the metres of longitude per radian in the row of cells ilat
	double LngScale (int32_t ilat) const;
	/// what is known is thrown away (a base was edited)
	void Clear () { cells.clear (), nodes.clear (); }
private:
	Cell Ground (double lat, double lng, int reslvl) const;
	const Cell &Node (int32_t ilat, int32_t ilng, int reslvl);
	const Planet *planet;
	std::unordered_map<uint64_t, Cell> cells, nodes;
	int lvl = -1;
	unsigned rev = 0;
};

/// The points of a body (its state s) for a step: those further than margin
/// from the ground
class GroundCull {
public:
	/// planet: may be null (nothing is skipped); P0: its state
	GroundCull (const Planet *planet, const StateVectors &P0, const StateVectors &s, int reslvl, double margin);
	/// all of a hull / a point (body frame) clear of the ground, skin included
	bool Clear (const collision::Hull &h) const;
	bool Clear (const Vector &v) const;

	/// A point near the ground, looked up
	struct Point {
		Vector pg, pl;    ///< global; in the planet's frame
		Vector n;         ///< the ground's normal there (planet frame)
		double C;         ///< its distance from the ground, less the skin [m]
		double lng, lat, rad, elev;
		bool water, clear;
	};
	/// The points of a hull that are not clear of the ground are added to pts
	void Add (const collision::Hull &h, std::vector<Point> &pts) const;
	/// The ground under them (on several threads if there are many): those
	/// beyond margin are taken out. body: the planet or moon itself (planet
	/// may be null), rmax: points farther from its centre are not looked up
	void Look (const CelestialBody *body, double rmax, double alt0, const char *name, std::vector<Point> &pts) const;
private:
	const Planet *planet;
	const StateVectors &P0, &s;
public:
	/// ORBITER_GROUND_CHECK=1: nothing is skipped, and a point found clear
	/// that is in contact after all is logged (for tests)
	static bool Check ();
	static void Missed (const char *name, double C, double margin);
private:
	bool Over (double alt, double x, double z, double r) const;
	GroundCeiling *gc = nullptr;
	Matrix R;          // body -> planet frame
	Vector p0, e, n;   // its origin, east and north there
	double Rp = 0.0, lat0 = 0.0, lng0 = 0.0, clat = 1.0, margin;
	int reslvl;
};

#endif // !__GROUNDCULL_H
