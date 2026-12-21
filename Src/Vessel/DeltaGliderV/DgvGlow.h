// DeltaGlider V: the main engine bells' heat and the light it gives (no Orbiter: Tests/DGV.Glow.cpp).
#pragma once
#include <algorithm>
#include <cmath>

namespace dgvglow {

const double COLD = 290.0;                 // [K] an engine at rest
const double HOT = 1400.0;                 // [K] the bell's skin at full flow: a radiation-cooled niobium extension's
const double TAU_UP = 5.0, TAU_DOWN = 18.0;  // [s] warming under the flow, cooling after it

// The bell's temperature dt later under the given flow (0..1): exact for any step (time acceleration)
inline double Step (double T, double flow, double dt)
{
	double to = COLD + (HOT - COLD) * std::pow (std::clamp (flow, 0.0, 1.0), 0.25);
	return to + (T - to) * std::exp (-std::max (dt, 0.0) / (to > T ? TAU_UP : TAU_DOWN));
}

// Its light: a black body's radiance at the three primaries' wavelengths, in mesh emission units (1: about
// 300 cd/m2), scaled to platinum's 6e5 cd/m2 at 2045 K. Dull red from about 900 K, orange at 1400 K.
inline void Light (double T, float rgb[3])
{
	const double um[3] = {0.610, 0.550, 0.465}, ref = 14388.0 / (0.555 * 2045.0);
	for (int i = 0; i < 3; i++)
		rgb[i] = T < 700 ? 0.0f : (float)(2000.0 * std::pow (0.555 / um[i], 5) * std::exp (ref - 14388.0 / (um[i] * T)));
}

}
