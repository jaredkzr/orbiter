// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Rumble.h"
#include <algorithm>
#include <cmath>

namespace {
	const double G = 9.81, PI2 = 6.283185307179586, DEG = PI2 / 360.0;

	double Smooth (double a, double b, double x) { x = std::clamp ((x - a) / (b - a), 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }

	double Hash (unsigned int x) // 0 .. 1
	{
		x ^= x >> 16, x *= 0x7feb352du, x ^= x >> 15, x *= 0x846ca68bu, x ^= x >> 16;
		return x / 4294967296.0;
	}

	// irregular motion between two frequencies [Hz]: its value, rate and
	// acceleration, for an acceleration (byAngle: a value) of rms 1
	struct Wave { double x = 0.0, v = 0.0, a = 0.0; };
	Wave Noise (unsigned int seed, unsigned int axis, double f0, double f1, double t, bool byValue = false)
	{
		const int N = 7;
		const double A = std::sqrt (2.0 / N);
		Wave w;
		for (int i = 0; i < N; i++) {
			const unsigned int h = seed * 7919u + axis * 104729u + i * 1299709u;
			const double om = PI2 * f0 * std::pow (f1 / f0, (i + 0.9 * Hash (h)) / N);
			const double x = byValue ? A : A / (om * om), ph = std::fmod (om * t, PI2) + PI2 * Hash (h + 1u);
			w.x += x * std::sin (ph), w.v += x * om * std::cos (ph), w.a -= x * om * om * std::sin (ph);
		}
		return w;
	}
}

double Rumble::Separated (double aoa, double mach, double stall, double width)
{
	const double a = std::fabs (aoa);
	return (0.2 * Smooth (stall - 5.0 * DEG, stall, a) + 0.8 * Smooth (stall, stall + 2.0 * width, a)) * (1.0 - Smooth (1.2, 3.0, mach));
}

double Rumble::Separated (double aoa, double mach, double aspect)
{
	// (slender wings keep their vortices: 25 degrees and more, a wing of aspect ratio 4 about 15)
	const double slender = std::clamp ((4.0 - aspect) / 2.0, 0.0, 1.0);
	return Separated (aoa, mach, (15.0 + 10.0 * slender) * DEG, (3.0 + 3.0 * slender) * DEG);
}

void Rumble::Step (const Air &air, bool on, double warp, double t, double dt)
{
	if (dt <= 0.0) return; // (paused: it stands still)
	double h[2] = {0.0, 0.0}, e = 0.0, r[2] = {0.0, 0.0};
	const double m = std::max (air.mass, 1.0);
	if (on && warp <= 2.0 && dt < 0.2 && air.q > 1.0) {
		fs = std::clamp (std::sqrt (10.0 / std::max (air.size, 1.0)), 0.8, 1.15);
		arm = std::max (0.6 * air.size, 2.0);
		// stall: a fifth of what the separated flow presses on the wing with, at most 0.085 g
		const double press = air.q * air.wing / m;
		for (int i = 0; i < 2; i++) {
			h[i] = std::min (0.2 * press * air.sep[i], 0.085 * G);
			r[i] = 0.2 * DEG * air.sep[i] * std::min (press / (0.5 * G), 1.0);
		}
		// re-entry: from about 50 Pa (95 km), full above 2 kPa, gone below Mach 3
		const double ent = 0.045 * G * Smooth (1.7, 3.3, std::log10 (air.q)) * Smooth (3.0, 7.0, air.mach);
		// about the speed of sound
		const double x = (air.mach - 0.98) / 0.07, son = 0.02 * G * std::exp (-x * x) * std::min (air.q / 15e3, 1.0);
		// gear, flaps, airbrakes, doors
		const double dev = std::min (0.1 * std::fabs (air.device) / m, 0.025 * G);
		e = std::sqrt (ent * ent + son * son + dev * dev);
	}
	const double k = 1.0 - std::exp (-dt / 0.3);
	for (int i = 0; i < 2; i++) heave[i] += (h[i] - heave[i]) * k, roll[i] += (r[i] - roll[i]) * k;
	entry += (e - entry) * k;
}

Matrix Rumble::Turn (const Vector &th)
{
	const double a = th.length ();
	if (a < 1e-12) return Matrix (1,0,0, 0,1,0, 0,0,1);
	const Vector u (th / a);
	const double c = std::cos (a), s = std::sin (a), t = 1.0 - c;
	return Matrix (c + t*u.x*u.x,     t*u.x*u.y - s*u.z, t*u.x*u.z + s*u.y,
	               t*u.x*u.y + s*u.z, c + t*u.y*u.y,     t*u.y*u.z - s*u.x,
	               t*u.x*u.z - s*u.y, t*u.y*u.z + s*u.x, c + t*u.z*u.z);
}

Rumble::Motion Rumble::At (double t) const
{
	Motion m;
	if (!Active ()) return m;
	const double f0 = 3.2 * fs, f1 = 11.0 * fs;
	// (in gusts, a few seconds long)
	const double gust = 0.85 + 0.15 * std::sin (0.9 * t + PI2 * Hash (seed)) + 0.12 * std::sin (2.3 * t + PI2 * Hash (seed + 1u));
	const double l = heave[0] * gust, r = heave[1] * gust, e = entry * gust, all = std::sqrt (0.5 * (l * l + r * r) + e * e);
	auto n = [&](unsigned int axis) { return Noise (seed, axis, f0, f1, t); };
	auto add = [](double k, const Wave &w, double &x, double &v, double &a) { x += k * w.x, v += k * w.v, a += k * w.a; };
	add (0.7071 * l, n (1), m.d.y, m.v.y, m.a.y);
	add (0.7071 * r, n (2), m.d.y, m.v.y, m.a.y);
	add (e, n (3), m.d.y, m.v.y, m.a.y);
	add (0.5 * all, n (4), m.d.x, m.v.x, m.a.x);
	add (0.4 * all, n (5), m.d.z, m.v.z, m.a.z);
	add (0.4 * all / arm, n (6), m.th.x, m.thv.x, m.tha.x);
	add (0.3 * all / arm, n (7), m.th.y, m.thv.y, m.tha.y);
	add (0.3 * all / std::max (0.3 * arm, 1.0), n (8), m.th.z, m.thv.z, m.tha.z);
	// the wings dropping by turns
	for (int i = 0; i < 2; i++)
		if (roll[i] > 0.0) add (0.7071 * roll[i] * gust, Noise (seed, 9 + i, 1.4 * fs, 2.6 * fs, t, true), m.th.z, m.thv.z, m.tha.z);
	return m;
}
