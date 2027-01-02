// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The way a warp drive carries a ship between the bodies of a star system:
// how fast, on which course, where it lets go. Vector maths only (unit test
// Warp.Path); a vessel's trip: WarpFlight.h.
//
// The field moves the ship; the ship keeps its velocity, and has it again
// where the field lets go. Each moment the ship is carried at a speed in
// proportion to its distance from the bodies near it, towards the drop-out
// point, but no nearer a body than along the tangent to the clear sphere
// round it. Nothing but the position decides where it goes next: a trip
// goes on from wherever it is (a saved state), and run ahead gives its time.
// =======================================================================

#ifndef __WARPPATH_H
#define __WARPPATH_H

#include "Vecmat.h"
#include <functional>
#include <vector>

namespace warppath {

	const double RATE = 0.11;        ///< [1/s] speed over distance: the bodies recede and grow by a factor e in 9 s
	const double EASE_IN = 6.0;      ///< [s] up to that speed
	const double EASE_OUT = 3.0;     ///< [s] the last of the way falls by a factor e in
	const double CLEAR = 3.0;        ///< [radii] the clear sphere round a body (Saturn's rings reach 2.3)
	const double CLEAR_SUN = 2.25e10; ///< [m] the Sun's (0.15 AU)
	const double LARGE = 1e6;        ///< [m] the radius from which a body slows the ship and is steered round
	const double PATH_STEP = 0.5;    ///< [s] between the points of a trip's path
	const double LOWEST = 0.03;      ///< [radii] the height from which the field can carry a ship

	/// A body at the start of a stretch; it moves evenly over it
	struct Body {
		Vector pos, vel;
		double radius = 0.0;
		double clear = 0.0;          ///< radius of its clear sphere (0: CLEAR radii)
		double keep = 0.0;           ///< [m] never nearer than this on the way: its ground, air and rings (0: 1.05 radii)
		double Keep () const { return keep > 0.0 ? keep : 1.05 * radius; }
	};

	/// The ship on its way
	struct State {
		Vector pos;
		double t = 0.0;              ///< [s] since it set off (the easing in)
		bool there = false;          ///< at the drop-out point
		double speed = 0.0;          ///< [m/s] as carried, its own velocity left out
		Vector dir;                  ///< its course (unit vector)
	};

	/// The speed the field carries a ship at, at x
	double Speed (const Vector &x, const std::vector<Body> &bodies);
	/// The course from x to goal, round the bodies (unit vector)
	Vector Course (const Vector &x, const Vector &goal, const std::vector<Body> &bodies);

	/// The ship carried for dt, its own velocity vel added. The goal is a point
	/// beside a body (goalBody) that moves with it. Returns the time used: less than dt once it is there.
	double Carry (State &s, const Vector &vel, const std::vector<Body> &bodies, size_t goalBody, const Vector &goalOfs, double dt);

	/// A whole trip run ahead
	struct Trip {
		bool ok = false;
		double time = 0.0;           ///< [s]
		double length = 0.0;         ///< [m]
		double top = 0.0;            ///< [m/s] the highest speed
		std::vector<Vector> path;    ///< some points along it
	};
	Trip Ahead (const State &s, const Vector &vel, const std::vector<Body> &bodies, size_t goalBody, const Vector &goalOfs, double most = 1200.0);

	// ===================================================================
	// The arrival

	/// The height of the lowest point of a pass by a body of this radius, its air up to airTop [m]
	double PassHeight (double radius, double airTop);
	/// The speed change from a pass at speed vFar (far off) into the circular orbit at the lowest point, radius rp
	double ArrivalBurn (double vFar, double mu, double rp);

	/// Where to let go of a ship whose velocity relative to a body will be w, so that it comes by at rp, its lowest
	/// point `lead` after: the place relative to the body. Not within rMin of it. normal: the side it passes
	/// on, as the direction of (place x velocity); the nearest to it is taken. to: the time to the lowest point.
	bool DropPoint (const Vector &w, double mu, double rp, double rMin, double lead, const Vector &normal, Vector &at, double &to);

	/// Gravity of a body on its way: its place at a time
	struct Source { double mu; std::function<Vector (double t)> pos; };
	/// A coast from x, v at time t past source `by`: the lowest point (relative to it) and the speed there, its time
	struct Pass { Vector at, vel; double t = 0.0; };
	Pass Coast (Vector x, Vector v, double t, const std::vector<Source> &src, size_t by, double longest);

	/// What the ship brakes with: [m/s^2] at the start of the burn, [m/s] of the exhaust (0: its mass stays)
	struct Engine { double accel = 0.0, exhaust = 0.0; };
	double BurnTime (double dv, const Engine &e);

	/// A burn flown as the burn autopilot does it: from x, v at time t a coast, then full thrust in one direction (that of
	/// dv) till dv is reached, the burn centred on tMid. Places and velocities relative to source `by`.
	struct Burn {
		Vector at, vel;              ///< at its end
		double t = 0.0;              ///< then
		double low = 0.0;            ///< [m] the lowest radius on the way and during the burn
		double after = 0.0;          ///< [m] the lowest radius of the orbit it ends in, if it comes lower again; else that at the end
		std::vector<double> near_;   ///< [m] the least distance from each source, till the burn's end
	};
	Burn Brake (Vector x, Vector v, double t, const std::vector<Source> &src, size_t by, double tMid, const Vector &dv, const Engine &e);

	/// What brings a ship to rest beside the body, or into a circular orbit about it: aimed for the burn's own length
	struct Arrival {
		Pass pass;                   ///< the coast's lowest point
		Vector dv;                   ///< the burn there
		double mid = 0.0;            ///< the burn's middle [s]: the pass; to stop beside the body somewhat earlier (a ship grows lighter: it brakes harder towards the end)
		bool match = false;          ///< beside the body, at its velocity: the pass is beyond where an orbit about it would hold
		Burn burn;                   ///< as it is flown
	};
	/// The burn at the lowest point as an instant change: the first guess. match: see Arrival
	Vector PassBurn (const Pass &pass, double mu, double hold, bool &match);
	/// hold: [m] the radius up to which an orbit about the body holds (half its Hill sphere's; 0: any)
	Arrival Arrive (const Vector &x, const Vector &v, double t, const std::vector<Source> &src, size_t by, double hold, const Engine &e, double longest);
	/// The same, the coast's lowest point known
	Arrival Arrive (const Pass &pass, const Vector &x, const Vector &v, double t, const std::vector<Source> &src, size_t by, double hold, const Engine &e);

} // namespace warppath

#endif // !__WARPPATH_H
