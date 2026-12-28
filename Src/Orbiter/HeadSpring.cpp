// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "HeadSpring.h"
#include <algorithm>
#include <cmath>

namespace {
	const double G = 9.81, PI2 = 6.283185307179586, RAD = PI2 / 360.0;
	const double OM[3] = {PI2 * 4.0, PI2 * 3.0, PI2 * 4.0}; // sideways, up and down, fore and aft
	const double OMN = PI2 * 4.5, ZETA = 0.5;
	const double TURN = 0.3;                                 // (the eyes hold most of a turn themselves)
	const double TURN_MAX = 1.0 * RAD;
	const double NOD = 14.0 * RAD;                           // [rad/m] sunk or forward: the chin down (slowly: the eyes stay on the panel)
	// of a quick push the straps and the seat let through, and how slowly [s] a lasting one takes hold; up and down
	// (a touchdown) less and slower than the thrust and the brakes
	const double BLOW[3] = {0.15 * G, 0.07 * G, 0.15 * G}, HOLD[3] = {0.2, 0.4, 0.2};
	double Soft (double x, double lim) { return lim * std::tanh (x / lim); }
}

const Vector HeadSpring::LIMIT (0.03, 0.05, 0.035);

void HeadSpring::Step (double dt, const Vector &f, const Vector &al, const Tremble &tremble)
{
	if (dt <= 0.0) return;
	if (!started) rest = std::clamp (f.y, 0.0, G), started = true;
	const int n = std::max (1, (int)std::ceil (dt * 480.0 - 1e-6));
	const double h = dt / n;
	for (int i = 0; i < n; i++) {
		rest += (std::clamp (f.y, 0.0, G) - rest) * (1.0 - std::exp (-h / 1.5));
		Vector a (f.x, f.y - rest, f.z), t (al);
		for (int k = 0; k < 3; k++) {
			const double ks = 1.0 - std::exp (-h / HOLD[k]);
			slow0.data[k] += (a.data[k] - slow0.data[k]) * ks, slow.data[k] += (slow0.data[k] - slow.data[k]) * ks;
			a.data[k] = slow.data[k] + Soft (a.data[k] - slow.data[k], BLOW[k]);
		}
		if (tremble) {
			Vector ra, rt;
			tremble ((i + 0.5) * h - dt, ra, rt);
			a += ra, t += rt;
		}
		for (int k = 0; k < 3; k++) {
			v.data[k] += h * (-a.data[k] - 2.0 * ZETA * OM[k] * v.data[k] - OM[k] * OM[k] * x.data[k]);
			x.data[k] += h * v.data[k];
			w.data[k] += h * (-t.data[k] - 2.0 * ZETA * OMN * w.data[k] - OMN * OMN * th.data[k]);
			th.data[k] += h * w.data[k];
		}
		const Vector p (Pos ());
		nod += (NOD * (p.z - p.y) - nod) * (1.0 - std::exp (-h / 0.25));
	}
}

void HeadSpring::Relax (double dt)
{
	const double k = std::exp (-std::max (dt, 0.0) / 0.1);
	x *= k, v *= k, th *= k, w *= k, slow0 *= k, slow *= k, nod *= k;
	started = false;
}

Vector HeadSpring::Pos () const
{
	return Vector (Soft (x.x, LIMIT.x), Soft (x.y, LIMIT.y), Soft (x.z, LIMIT.z));
}

Vector HeadSpring::Turn () const
{
	return Vector (Soft (TURN * th.x, TURN_MAX) + nod, Soft (TURN * th.y, TURN_MAX), Soft (TURN * th.z, TURN_MAX));
}
