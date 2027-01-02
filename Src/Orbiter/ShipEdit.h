// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [edit] A ship of the world changed where it is (the map's "Change",
// Src/Platform/posix/WorldShell.h; the scenario editor's work): put at
// another place or on an orbit, turned, its tanks filled. The ship itself is
// kept - its parts lost, its load, its systems - only its state is set. Each
// change answers "" or why it is refused, and can be taken back with the
// Before made ahead of it. Between frames or while the interface is drawn:
// not during a step.
// =======================================================================

#ifndef __SHIPEDIT_H
#define __SHIPEDIT_H

#include "OrbiterAPI.h"
#include "Launch.h"
#include "Maneuver.h"
#include "Vecmat.h"
#include <string>
#include <vector>

class CelestialBody;
class Planet;
class Vessel;

namespace shipedit {

/// the axes a position and a velocity are given in, from the body's middle
enum Frame {
	ECLIPTIC, ///< Orbiter's own: not turning
	EQUATOR,  ///< the body's equator, y to its north pole: not turning
	GROUND    ///< the same, turning with the body (x: longitude 0); velocities over the ground
};

/// A ship as it was before a change
struct Before {
	enum What { MOVE, TURN, FUEL } what = MOVE;
	std::string ship;
	VESSELSTATUS2 vs {};
	double simt = 0;                     // (when: a few steps run after each change)
	bool afloat = false;
	int gear = 0;                        // (VMSG_GEAR's answer)
	std::vector<double> fuel;            // [kg]
	std::vector<maneuver::Node> nodes;
	struct Dock { int port, theirs; std::string mate; };
	std::vector<Dock> docks;
	struct Cover { std::string ship; int port, state; }; // (VMSG_DOCKCOVER's answer)
	std::vector<Cover> covers;
};
/// (mate: the ship it is to be docked to, whose ports may be opened for it)
Before Keep (const Vessel *v, Before::What what, const Vessel *mate = nullptr);
/// The ship as it was ("" done): what was changed is set back, no more
std::string Restore (const Before &b);

/// Why a ship cannot be moved at all ("" it can): another one carries it, held on a launch stand, lost
std::string Held (const Vessel *v);

// Put elsewhere: undocked, its engines and holds off, its manoeuvre nodes gone
std::string ToPad (Vessel *v, Planet *pl, const std::string &base, int pad);
std::string ToRunway (Vessel *v, Planet *pl, const std::string &base, int rwy, int end);
std::string ToGround (Vessel *v, Planet *pl, double lng, double lat, double hdg);
std::string ToOrbit (Vessel *v, Planet *pl, const launch::OrbitRequest &q);
std::string ToState (Vessel *v, Planet *pl, Frame f, const Vector &pos, const Vector &vel);

enum Side { AHEAD, BEHIND, ABOVE, BELOW, LEFT, RIGHT }; ///< ahead: on the orbit, or of its nose on the ground (there: no above, below)
/// beside another ship, clear of it (and of what is docked to it) by gap [m]: at
/// its velocity and with the nose to it, or on the ground with its heading
std::string Beside (Vessel *v, const Vessel *o, Side s, double gap);
/// docked to a ship in flight, port to port (covers opened)
std::string ToDock (Vessel *v, Vessel *o, int port, int theirs);
/// the ports of o that v could be docked to (its own, o == v: all will be free)
std::vector<int> Ports (const Vessel *o, const Vessel *v);

/// Why the world's date cannot be set ("" it can): a ship in the air, or on its way out of a body's reach
std::string DateRefusal ();
/// The world at another date: what is on an orbit goes on along it, what stands stays; burns planned for before are gone
void ToDate (double mjd);

/// where it is, as ToState takes it
void StateOf (const Vessel *v, const Planet *pl, Frame f, Vector &pos, Vector &vel);
/// the orbit it is on about the body (false: none that closes)
bool OrbitOf (const Vessel *v, const Planet *pl, launch::OrbitRequest &q);

/// its heading (from north, to the east), pitch and bank (to the right) over the body's horizon [rad]
struct Attitude { double heading = 0, pitch = 0, bank = 0; };
Attitude AttitudeOf (const Vessel *v, const CelestialBody *pl);
/// turned so (on the ground: only its heading)
std::string Turn (Vessel *v, const CelestialBody *pl, const Attitude &a);
enum Way { PROGRADE, RETROGRADE, NORMAL, ANTINORMAL, OUTWARD, INWARD };
/// turned with its nose that way on its orbit about the body
std::string Face (Vessel *v, const CelestialBody *pl, Way w);
/// its spin about its own axes: nose up, nose right, right wing down [rad/s]
std::string Spin (Vessel *v, const Vector &rate);
Vector SpinOf (const Vessel *v);

} // namespace shipedit

#endif // !__SHIPEDIT_H
