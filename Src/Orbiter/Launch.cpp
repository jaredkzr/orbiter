// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// [basebuilder] M6: the launch model (Launch.h)

#include "Launch.h"
#include <cmath>

namespace launch {

bool OrbitState (double mu, double R, const OrbitRequest &q, Vector &pos, Vector &vel, std::string &err)
{
	double ra = R + 1e3 * (q.apPe ? q.apKm : q.altKm), rp = R + 1e3 * (q.apPe ? q.peKm : q.altKm);
	if (rp <= R) { err = "periapsis under the surface"; return false; }
	if (ra < rp) { err = "apoapsis below periapsis"; return false; }
	double a = 0.5 * (ra + rp), e = (ra - rp) / (ra + rp);
	double v = std::sqrt (mu * (1.0 + e) / (a * (1.0 - e))); // (at periapsis)
	const double RAD = 3.14159265358979323846 / 180.0;
	double O = q.lanDeg * RAD, i = q.incDeg * RAD;
	Vector node (std::cos (O), 0.0, std::sin (O));  // (the ascending node: the periapsis)
	Vector east (-std::sin (O), 0.0, std::cos (O)); // (prograde along the equator there)
	pos = node * rp;
	vel = (east * std::cos (i) + Vector (0, 1, 0) * std::sin (i)) * v;
	return true;
}

void RunwayStart (double lng1, double lat1, double lng2, double lat2, double R, double inset, double &lng, double &lat, double &hdg)
{
	hdg = std::atan2 ((lng2 - lng1) * std::cos (lat1), lat2 - lat1); // (from north, towards east)
	lat = lat1 + inset * std::cos (hdg) / R;
	lng = lng1 + inset * std::sin (hdg) / (R * std::cos (lat1));
}

bool Fits (double shipSize, double padScale)
{
	return shipSize <= PAD_HALF * padScale;
}

std::string UniqueName (const std::string &cls, const std::function<bool (const std::string&)> &taken)
{
	size_t sl = cls.find_last_of ("\\/");
	std::string stem = sl == std::string::npos ? cls : cls.substr (sl + 1);
	for (int n = 1; ; n++) {
		std::string name = stem + "-" + std::to_string (n);
		if (!taken (name)) return name;
	}
}

} // namespace launch
