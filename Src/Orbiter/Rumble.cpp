// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Rumble.h"
#include <algorithm>
#include <cmath>

namespace {
	// Strengths, by what is seen of them on the panel (HeadSpring.h: the head
	// all but keeps its place in motion this quick): the hull's displacement [m]
	const double STALL = 0.0009;   // rms in a full stall
	const double NIBBLE = 0.068;    // [deg] rms, the wings dropping by turns in it
	const double ENTRY = 0.00098;  // rms at a re-entry's peak
	const double JOLT = 0.0056;    // the largest in one of its jolts
	const double SONIC = 0.00022, DEVICE = 0.0003; // rms, at most
	const double G = 9.81, PI2 = 6.283185307179586, DEG = PI2 / 360.0;

	double Smooth (double a, double b, double x) { x = std::clamp ((x - a) / (b - a), 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }

	double Hash (unsigned int x) // 0 .. 1
	{
		x ^= x >> 16, x *= 0x7feb352du, x ^= x >> 15, x *= 0x846ca68bu, x ^= x >> 16;
		return x / 4294967296.0;
	}

	// irregular motion between two frequencies [Hz], about their middle: its
	// value (rms 1), rate and acceleration. What a picture every dt seconds
	// cannot show (from a third of its rate) is left to the slower part
	struct Wave { double x = 0.0, v = 0.0, a = 0.0; };
	Wave Noise (unsigned int seed, unsigned int axis, double f0, double f1, double t, double dt)
	{
		const int N = 7;
		const double mid = std::sqrt (f0 * f1);
		Wave w;
		double sum = 0.0;
		for (int i = 0; i < N; i++) {
			const unsigned int h = seed * 7919u + axis * 104729u + i * 1299709u;
			const double f = f0 * std::pow (f1 / f0, (i + 0.9 * Hash (h)) / N), om = PI2 * f, l = std::log (f / mid) / 0.35;
			const double x = std::exp (-0.5 * l * l) * (1.0 - Smooth (0.32, 0.42, f * dt)) + 1e-6, ph = std::fmod (om * t, PI2) + PI2 * Hash (h + 1u);
			sum += 0.5 * x * x;
			w.x += x * std::sin (ph), w.v += x * om * std::cos (ph), w.a -= x * om * om * std::sin (ph);
		}
		const double k = 1.0 / std::sqrt (sum);
		w.x *= k, w.v *= k, w.a *= k;
		return w;
	}

	// An entry's single jolts: one in every 3.5 s, 2 to 5 s apart, there within
	// a twentieth of a second and gone in a quarter: x its displacement (1: the
	// largest), up, sideways or in roll. k: which one is on at time t
	Wave Jolt (unsigned int seed, double t, unsigned int &kind)
	{
		Wave w;
		const double SLOT = 3.5, n = std::floor (t / SLOT);
		const unsigned int h = seed * 7919u + (unsigned int)(long long)n * 1299709u + 15485863u;
		const double s = t - n * SLOT - 0.75 - 1.5 * Hash (h);
		kind = (unsigned int)(Hash (h + 1u) * 5.0); // 0, 1: up and down, 2, 3: sideways, 4: roll
		if (s <= 0.0 || s >= 0.8) return w;
		// s^2 exp (-b s), at its largest at 2/b, times a sine
		const double b = 2.0 / 0.04, om = PI2 * 7.0, A = 0.25 * b * b * std::exp (2.0 - b * s) * (0.85 + 0.25 * Hash (h + 2u)) * (Hash (h + 3u) < 0.5 ? -1.0 : 1.0);
		const double e = A * s * s, e1 = A * (2.0 * s - b * s * s), e2 = A * (2.0 - 4.0 * b * s + b * b * s * s);
		const double c = std::cos (om * s), q = std::sin (om * s);
		w.x = e * q, w.v = e1 * q + e * om * c, w.a = e2 * q + 2.0 * e1 * om * c - e * om * om * q;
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
	double h[2] = {0.0, 0.0}, ent = 0.0, e = 0.0, r[2] = {0.0, 0.0};
	const double m = std::max (air.mass, 1.0);
	if (on && warp <= 2.0 && dt < 0.2 && air.q > 1.0) {
		fs = std::clamp (std::sqrt (10.0 / std::max (air.size, 1.0)), 0.8, 1.1);
		arm = std::max (0.6 * air.size, 2.0);
		// stall: with what the separated flow presses on the wing with, full from 0.4 g
		const double press = air.q * air.wing / m;
		for (int i = 0; i < 2; i++) {
			h[i] = STALL * std::max (std::min (press * air.sep[i] / (0.4 * G), 1.0), std::clamp (air.limit, 0.0, 1.0));
			r[i] = NIBBLE * DEG * air.sep[i] * std::min (press / (0.5 * G), 1.0);
		}
		// re-entry: from about 20 Pa (98 km), full above 1 kPa (75 km), dying out from Mach 12 to 5 (50 to 40 km)
		ent = Smooth (1.3, 3.0, std::log10 (air.q)) * Smooth (5.0, 12.0, air.mach);
		// about the speed of sound
		const double x = (air.mach - 0.98) / 0.07, son = SONIC * std::exp (-x * x) * std::min (air.q / 15e3, 1.0);
		// gear, flaps, airbrakes, doors
		const double dev = DEVICE * std::min (std::fabs (air.device) / (0.25 * G * m), 1.0);
		e = std::sqrt (son * son + dev * dev);
	}
	const double k = 1.0 - std::exp (-dt / 0.3);
	frame += (dt - frame) * k;
	for (int i = 0; i < 2; i++) heave[i] += (h[i] - heave[i]) * k, roll[i] += (r[i] - roll[i]) * k;
	rest += (e - rest) * k, entry += (ent - entry) * k;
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
	const double f0 = 6.0 * fs, f1 = 18.0 * fs;
	// (in gusts, a few seconds long)
	const double gust = 0.85 + 0.15 * std::sin (0.9 * t + PI2 * Hash (seed)) + 0.12 * std::sin (2.3 * t + PI2 * Hash (seed + 1u));
	// (an entry's: from 0.4 to 1.5)
	const double surge = 0.95 + 0.55 * std::sin (1.1 * t + 1.6 * std::sin (0.71 * t + PI2 * Hash (seed + 2u)) + 1.1 * std::sin (1.93 * t + PI2 * Hash (seed + 3u)));
	const double ent = ENTRY * entry * surge, rst = rest * gust;
	const double l = heave[0] * gust, r = heave[1] * gust, e = std::sqrt (rst * rst + ent * ent), all = std::sqrt (0.5 * (l * l + r * r) + e * e);
	auto n = [&](unsigned int axis) { return Noise (seed, axis, f0, f1, t, frame); };
	auto add = [](double k, const Wave &w, double &x, double &v, double &a) { x += k * w.x, v += k * w.v, a += k * w.a; };
	add (0.7071 * l, n (1), m.d.y, m.v.y, m.a.y);
	add (0.7071 * r, n (2), m.d.y, m.v.y, m.a.y);
	add (e, n (3), m.d.y, m.v.y, m.a.y);
	add (0.5 * all, n (4), m.d.x, m.v.x, m.a.x);
	add (0.4 * all, n (5), m.d.z, m.v.z, m.a.z);
	add (0.4 * all / arm, n (6), m.th.x, m.thv.x, m.tha.x);
	add (0.3 * all / arm, n (7), m.th.y, m.thv.y, m.tha.y);
	add (0.3 * all / std::max (0.3 * arm, 1.0), n (8), m.th.z, m.thv.z, m.tha.z);
	if (entry > 0.0) {
		unsigned int kind;
		const Wave j = Jolt (seed, t, kind);
		const double J = JOLT * entry * (1.25 - 0.25 * surge); // (less on top of a strong gust)
		if (kind < 2) add (J, j, m.d.y, m.v.y, m.a.y), add (0.3 * J, j, m.d.x, m.v.x, m.a.x);
		else if (kind < 4) add (0.8 * J, j, m.d.x, m.v.x, m.a.x), add (0.3 * J, j, m.d.y, m.v.y, m.a.y);
		else add (0.5 * J, j, m.th.z, m.thv.z, m.tha.z), add (-0.4 * J, j, m.d.x, m.v.x, m.a.x);
	}
	// the wings dropping by turns
	for (int i = 0; i < 2; i++)
		if (roll[i] > 0.0) add (0.7071 * roll[i] * gust, Noise (seed, 9 + i, 2.0 * fs, 3.5 * fs, t, 0.0), m.th.z, m.thv.z, m.tha.z);
	return m;
}
