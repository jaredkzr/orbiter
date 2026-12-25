// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Flying by keys: from the functions that are held to levels for the ship, and
// an attitude hold that keeps holding. Pure C++; vectors and rotation matrices
// have Orbiter's (left-handed) conventions: +x pitch up, +y yaw left, +z roll right.

#ifndef __CONTROLS_FLIGHT_H
#define __CONTROLS_FLIGHT_H

#include "Table.h"

namespace controls {

struct Vec { double x = 0, y = 0, z = 0; };
struct Mat { double m[3][3] = {{1,0,0},{0,1,0},{0,0,1}}; };   // ship to global, as VESSEL::GetRotationMatrix

/// Hold attitude. Damps the rotation, takes the attitude it comes to rest in and
/// goes back to it whenever something turns the ship. The pilot's keys go first:
/// after them it takes the new attitude.
class AttitudeHold {
public:
	bool On () const { return on; }
	void Set (bool active) { on = active, has = false; }
	bool Holding () const { return on && has; }       // has an attitude (not still damping)

	/// rot: ship to global; omega: angular velocity [rad/s]; accel: what full level gives
	/// around each axis [rad/s2], 0: no thrusters there; pilot: the pilot's turn levels (-1..1).
	/// Returns the levels to apply (the pilot's, where they turn).
	Vec Step (const Mat &rot, const Vec &omega, const Vec &accel, const Vec &pilot, double dt);

private:
	bool on = false, has = false;
	Mat ref;
};

/// What the pilot's keys ask for in this step
struct Command {
	Vec turn, move;                               // -1..1, fine control counted in; move: +x right, +y up, +z ahead
	double main = 0, retro = 0, hover = 0;        // the new levels, 0..1
	double trim = 0;                              // the new level, -1..1
	bool mainFull = false, retroFull = false;     // while held: full, and back to the level afterwards
	double brake[2] = {0, 0};                     // left, right
};

/// The levels as they are now
struct Levels { double main = 0, retro = 0, hover = 0, trim = 0; };

const double FINE = 0.1;                          // fine control: this part of full level
const double THROTTLE_RATE = 0.2, TRIM_RATE = 0.25;   // [1/s]

/// One step of the held functions. lever: main and retro engines on one lever (no keys for the retros alone)
Command Fly (const std::vector<const Function*> &held, bool lever, const Levels &now, bool fine, double dt);
/// ... of those whose keys are held
Command Fly (const Table &t, const char *kstate, const Table::Context &c, const Levels &now, bool fine, double dt);

/// A pressed function which is one of flying: throttle_full, throttle_cut, trim_zero. False: not one of these.
bool Press (const std::string &id, Levels &now);

} // namespace controls

#endif // !__CONTROLS_FLIGHT_H
