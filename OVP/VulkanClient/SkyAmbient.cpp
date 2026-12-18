// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "SkyAmbient.h"
#include "GalaxySky.h"
#include "StarCatalogue.h"
#include <cmath>
#include <map>

namespace skyambient {

static const double PI_ = 3.14159265358979323846;

// S10 per band -> scene radiance (RGB), added to the moments with a weight
// (the solid angle it covers [sr]) in Galactic direction w
static void Accumulate (Moments &M, const GalaxySky &sky, const float band[GalaxySky::NBAND], double sr,
	const double w[3], double s10Radiance)
{
	const float (*colour)[GalaxySky::NBAND] = sky.BandColour ();
	for (int k = 0; k < 3; k++) {
		double L = 0.0;
		for (int b = 0; b < GalaxySky::NBAND; b++) L += colour[k][b] * band[b];
		L *= s10Radiance * sr;
		M.m[k][0] += L / (4.0 * PI_);
		for (int j = 0; j < 3; j++) M.m[k][1 + j] += 3.0 * L * w[j] / (4.0 * PI_);
	}
}

Moments Stars (const galactic::StarCatalogue &cat, const GalaxySky &sky, const galactic::Observer &obs,
	float limit, double s10Radiance)
{
	Moments M;
	// (the extinction from the Sun applies only near it; elsewhere none - the
	// brightest stars, the ones that matter, are mostly near)
	const double *o = obs.pos;
	bool nearSun = o[0] * o[0] + o[1] * o[1] + o[2] * o[2] < 1.0;
	const double DEG2 = (PI_ / 180.0) * (PI_ / 180.0); // [sr per square degree]
	std::map<int, std::array<float, GalaxySky::NBAND>> colours; // (by log T in steps of 0.005)
	for (size_t i = 0; i < cat.Count (); i++) {
		if (cat.Flags (i) & galactic::StarCatalogue::SUN) continue;
		double p[3];
		cat.Position (i, p);
		double d[3] = { p[0] - o[0], p[1] - o[1], p[2] - o[2] };
		double r = std::sqrt (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		if (r < 1e-9) continue;
		double m = cat.AbsMag (i) + 5.0 * std::log10 (r) - 5.0 + (nearSun ? cat.ExtinctionFromSun (i) : 0.0);
		if (m >= limit) continue;
		double T = cat.Teff (i);
		int key = (int)std::lround (std::log10 (T) / 0.005);
		auto it = colours.find (key);
		if (it == colours.end ()) {
			std::array<float, GalaxySky::NBAND> c;
			sky.BandLight (std::pow (10.0, key * 0.005), c.data ());
			it = colours.emplace (key, c).first;
		}
		// (a star of magnitude m: 10^(-0.4 (m - 10)) S10 over a square degree)
		float band[GalaxySky::NBAND];
		double s10 = std::pow (10.0, -0.4 * (m - 10.0));
		for (int b = 0; b < GalaxySky::NBAND; b++) band[b] = (float)(s10 * it->second[b]);
		double w[3] = { d[0] / r, d[1] / r, d[2] / r };
		Accumulate (M, sky, band, DEG2, w, s10Radiance);
	}
	return M;
}

bool Diffuse (GalaxySky &sky, double s10Radiance, Moments &out)
{
	// (a Fibonacci sphere of directions, each 4 pi / N of the sky)
	const int N = 32768;
	std::vector<std::array<double, 2>> lb (N);
	std::vector<std::array<double, 3>> dir (N);
	const double ga = PI_ * (3.0 - std::sqrt (5.0));
	for (int i = 0; i < N; i++) {
		double z = 1.0 - (2.0 * i + 1.0) / N, s = std::sqrt (1.0 - z * z), l = ga * i;
		dir[i] = { s * std::cos (l), s * std::sin (l), z };
		lb[i] = { std::atan2 (dir[i][1], dir[i][0]) * 180.0 / PI_, std::asin (z) * 180.0 / PI_ };
	}
	std::vector<std::array<float, GalaxySky::NBAND>> v;
	if (!sky.Probe (lb, v) || v.size () != (size_t)N) return false;
	out = Moments ();
	for (int i = 0; i < N; i++) Accumulate (out, sky, v[i].data (), 4.0 * PI_ / N, dir[i].data (), s10Radiance);
	return true;
}

} // namespace skyambient
