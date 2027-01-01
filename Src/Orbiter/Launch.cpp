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
	const double RAD = 3.14159265358979323846 / 180.0;
	double O = q.lanDeg * RAD, i = q.incDeg * RAD;
	Vector node (std::cos (O), 0.0, std::sin (O));  // (the ascending node)
	Vector east (-std::sin (O), 0.0, std::cos (O)); // (prograde along the equator there)
	Vector ahead (east * std::cos (i) + Vector (0, 1, 0) * std::sin (i)); // (a quarter turn on, in the orbit's plane)
	const double w = q.argpDeg * RAD, u = w + q.anomDeg * RAD, p = a * (1.0 - e * e), k = std::sqrt (mu / p);
	pos = (node * std::cos (u) + ahead * std::sin (u)) * (p / (1.0 + e * std::cos (q.anomDeg * RAD)));
	vel = (node * -(std::sin (u) + e * std::sin (w)) + ahead * (std::cos (u) + e * std::cos (w))) * k;
	return true;
}

bool OrbitOf (double mu, double R, const Vector &pos, const Vector &vel, OrbitRequest &q)
{
	const double DEG = 180.0 / 3.14159265358979323846;
	const double r = pos.length (), v2 = vel.length2 ();
	const Vector h (crossp (vel, pos)); // (to the north for a prograde one: the frame is left-handed)
	const double E = 0.5 * v2 - mu / r, hl = h.length ();
	if (!(r > 0.0) || !(E < 0.0) || hl < 1e-6 * r * std::sqrt (v2)) return false;
	const double a = -0.5 * mu / E;
	const Vector ev (pos * (v2 / mu - 1.0 / r) - vel * (dotp (pos, vel) / mu)); // (to the periapsis, as long as the eccentricity)
	const double e = ev.length ();
	if (e >= 1.0) return false;
	const Vector n (h / hl);
	Vector node (-n.z, 0.0, n.x); // (north x normal, this frame: where it goes up)
	node = node.length () > 1e-9 ? node.unit () : Vector (1, 0, 0);
	const Vector ahead (crossp (node, n));
	auto turn = [&](const Vector &x) { const double t = std::atan2 (dotp (x, ahead), dotp (x, node)) * DEG; return t < 0.0 ? t + 360.0 : t; };
	q = OrbitRequest ();
	q.apPe = true;
	q.apKm = (a * (1.0 + e) - R) * 1e-3, q.peKm = (a * (1.0 - e) - R) * 1e-3;
	q.incDeg = std::acos (n.y > 1.0 ? 1.0 : n.y < -1.0 ? -1.0 : n.y) * DEG;
	q.lanDeg = std::atan2 (node.z, node.x) * DEG;
	if (q.lanDeg < 0.0) q.lanDeg += 360.0;
	q.argpDeg = e > 1e-7 ? turn (ev) : 0.0; // (a circle has no periapsis: from the node)
	q.anomDeg = turn (pos) - q.argpDeg;
	if (q.anomDeg < 0.0) q.anomDeg += 360.0;
	for (double *d : { &q.lanDeg, &q.argpDeg, &q.anomDeg }) if (*d > 360.0 - 1e-6) *d = 0.0; // (rounded: shown as 0, not 360)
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
