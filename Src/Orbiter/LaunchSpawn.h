// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [basebuilder] M6: ships made at run time (docs/superpowers/specs/
// 2026-12-08-base-builder-design.md, section 5): on a free pad, at a
// runway's start, on an orbit - as scenarios make them (VESSELSTATUS2),
// then in focus. Refused with the reason (Result::err).
// =======================================================================

#ifndef __LAUNCHSPAWN_H
#define __LAUNCHSPAWN_H

#include "Launch.h"
#include <string>

class Planet;
class Vessel;

namespace launch {

struct Result { Vessel *v = nullptr; std::string err; };

/// whether a ship made gets the focus at once (the world map gives it a frame later)
extern bool focusNow;

/// a ship of class cls on pad (0-based) of the base; an empty name: UniqueName
Result OnPad (Planet *pl, const std::string &base, int pad, const std::string &cls, const std::string &name);
/// a ship at the start of a runway (0-based) from its end (0: END1 towards END2, 1: back)
Result OnRunway (Planet *pl, const std::string &base, int rwy, int end, const std::string &cls, const std::string &name);
/// a ship on an orbit about the body, now
Result ToOrbit (Planet *pl, const OrbitRequest &q, const std::string &cls, const std::string &name);

/// [start] a ship standing on the ground at a place [rad], heading hdg [rad]
Result OnGround (Planet *pl, double lng, double lat, double hdg, const std::string &cls, const std::string &name);
/// a place's state (as PadRefusal): water, another ship there. self: a ship that would move there, not in its own way
std::string GroundRefusal (Planet *pl, double lng, double lat, const std::string &cls, const Vessel *self = nullptr);

/// a pad's state for a class (cls empty: occupancy only): "" free, else the reason it is refused
std::string PadRefusal (Planet *pl, const std::string &base, int pad, const std::string &cls, const Vessel *self = nullptr);
/// a runway start's state (as PadRefusal)
std::string RunwayRefusal (Planet *pl, const std::string &base, int rwy, int end, const std::string &cls, const Vessel *self = nullptr);
/// where a ship of a size [m] stands at the start of a runway [rad] (that is there: RunwayRefusal)
void RunwayPlace (const Planet *pl, const std::string &base, int rwy, int end, double size, double &lng, double &lat, double &hdg);

/// a class's size [m]: a ship of the class made and not put in the world (cached for the session)
double ClassSize (const std::string &cls);
/// the session's cache dropped (its end)
void Forget ();

} // namespace launch

#endif // !__LAUNCHSPAWN_H
