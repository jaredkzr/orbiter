// A person who moves: a head (and on the ground a body under it) that goes where it is asked and is held by what the Space
// round it says. The user turns keys, a stick or a script into a Wish, and puts the camera where Eye () is.
#pragma once
#include "Solids.h"

namespace person {

// what is asked of it: the way to go, by its length (0..1) of the full speed
struct Wish { Vec way; bool walk = false; };             // walk: held to the floor (else it floats); way.y down: it gets down, up: it climbs at once

struct Build {                                           // [m], [m/s]
	double head = 0.16;        // the head's radius: the eye keeps this far from everything (more than a view's near plane)
	double trunk = 0.17;       // the body's under it, on the ground
	double tall = 1.62;        // the eye over the floor, standing
	double low = 0.24;         // crawling
	double step = 0.24;        // a step up taken in walking; one up to `climb` after pushing against it for a moment, if there is room to stand on it
	double climb = 0.62;
	double walkSpeed = 1.25, floatSpeed = 0.9;
};

class Mover {
public:
	explicit Mover (const Space &around, const Build &b = Build ()) : space (&around), B (b) {}
	void Into (const Space &around) { space = &around; }   // (another ship, outside: Put it there)
	void Put (const Vec &eye);                          // at rest there
	const Vec &Eye () const { return eye; }
	const Vec &Speed () const { return speed; }
	bool Walking () const { return walking; }
	double Height () const { return high; }             // walking: the eye over the feet
	void Push (const Vec &by) { if (!walking) speed = {speed.x + by.x, speed.y + by.y, speed.z + by.z}; }   // floating: something pushed it [m/s]
	void Step (double dt, const Wish &wish);

private:
	const Space *space;
	Build B;
	bool Clear (Vec &c, double r) const;                // pushes a ball out of what it touches; false: no room
	bool Move (Vec &p, const Vec &d) const;             // the head, floating
	double Floor (const Vec &p, double above, double below) const;
	double Headroom (double x, double y, double z) const;
	double Tallest (const Vec &feet) const;             // the eye's height there is room for
	bool Stand (Vec &feet, double high, double step) const;   // the body pushed aside, level; false: no room
	void Walk (double dt, const Vec &want);
	Vec eye, speed;
	bool walking = false;
	double high = 1.62, held = 0, up = 0;               // the eye over the feet; [s] pushed against something; the step being climbed
	double wayHigh = 0, wayStep = 0, wayFor = 0, wayStuck = 0;   // how it gets over or under what is in the way: height and step; for so long yet [s]
};

} // namespace person
