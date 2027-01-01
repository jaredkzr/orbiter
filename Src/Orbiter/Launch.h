// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [basebuilder] M6: the launch model's pure parts (docs/superpowers/specs/
// 2026-12-08-base-builder-design.md, section 5): the state of a requested
// orbit, where a runway's ship starts, whether a ship fits a pad, a new
// ship's name. No Orbiter state: LaunchSpawn.h makes the ships.
// =======================================================================

#ifndef __LAUNCH_H
#define __LAUNCH_H

#include "Vecmat.h"
#include <functional>
#include <string>

namespace launch {

/// an orbit asked for: circular at altKm, or apKm/peKm (apPe); over the
/// body's equator, inclined by incDeg, its ascending node at lanDeg
struct OrbitRequest { bool apPe = false; double altKm = 300, apKm = 0, peKm = 0, incDeg = 0, lanDeg = 0, argpDeg = 0, anomDeg = 0; };

/// A ship's state on the orbit q about a body (gravitational parameter mu
/// [m^3/s^2], radius R [m]) in the body's non-rotating equatorial frame
/// (Orbiter's: y to the north pole, the node's longitude from +x towards +z,
/// east): the periapsis argpDeg on from the ascending node, the ship anomDeg
/// on from the periapsis (its true anomaly; both 0: at the node). False (err): "periapsis under the surface", "apoapsis below periapsis".
bool OrbitState (double mu, double R, const OrbitRequest &q, Vector &pos, Vector &vel, std::string &err);

/// The orbit a state (that frame) is on, as a request with apPe. False: not a closed one
bool OrbitOf (double mu, double R, const Vector &pos, const Vector &vel, OrbitRequest &q);

/// a runway's start: inset [m] from end 1 (lng1, lat1 [rad]) towards end 2
/// on a body of radius R [m]; its heading [rad] from end 1 to end 2
void RunwayStart (double lng1, double lat1, double lng2, double lat2, double R, double inset, double &lng, double &lat, double &hdg);

const double PAD_HALF = 40.0; ///< a standard pad's half-width [m] (80 m across)

/// a ship of radius shipSize [m] fits a pad of the scale given
bool Fits (double shipSize, double padScale);

/// a new ship's name: the class's last path part, -1, -2, ... (the first not taken)
std::string UniqueName (const std::string &cls, const std::function<bool (const std::string&)> &taken);

} // namespace launch

#endif // !__LAUNCH_H
