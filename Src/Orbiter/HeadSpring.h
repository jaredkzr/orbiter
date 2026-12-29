// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The pilot's head in a 3D cockpit: a mass on damped springs in the ship's
// frame, moved by what the seat presses on him with. Sinks and nods under
// high g, comes forward into the straps under braking, trembles with the
// hull. The seat's 1 g and weightlessness are both its rest.
//
// No dependencies on the rest of the core but Vecmat (Tests/Head.Spring.cpp).
// =======================================================================

#ifndef __HEADSPRING_H
#define __HEADSPRING_H

#include "Vecmat.h"
#include <functional>

class HeadSpring {
public:
	/// the hull's tremble at a time within the step (s from its end, <= 0): the seat's acceleration and the angular one [ship's axes]
	typedef std::function<void(double s, Vector &a, Vector &al)> Tremble;

	void Reset () { *this = HeadSpring (); }
	/// dt seconds under the specific force f at the head and the angular acceleration al (about the ship's axes, a point
	/// p moving with cross (al, p)): means over the step
	void Step (double dt, const Vector &f, const Vector &al, const Tremble &tremble = nullptr);
	/// back to the rest within some tenths of a second (time acceleration)
	void Relax (double dt);

	Vector Pos () const;   ///< the head from its rest [m], ship's axes
	Vector Turn () const;  ///< the view turned about the ship's axes (as al) [rad]

	static const Vector LIMIT; ///< Pos stays within

private:
	Vector x, v;           // the springs, as if they had no end
	Vector slow0, slow;    // the push but for its quick part
	Vector th, w;          // the neck
	double nod = 0.0;      // the chin down
	double rest = 0.0;     // the seat's push that is no strain: 0 .. 1 g
	bool started = false;
};

#endif // !__HEADSPRING_H
