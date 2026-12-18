// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The light of the night sky on what it surrounds (exposure plan G3b): the
// stars' and the Milky Way's radiance about the observer reduced to its
// first two spherical-harmonic moments per colour - the mean radiance a and
// b = 3 <L w> over the sphere (Galactic frame) - so that a Lambertian white
// surface facing n shows a + (2/3) b.n (its irradiance over pi).
// Scene radiance units (1: the luminance of a white surface in sunlight at 1 AU).

#ifndef __SKYAMBIENT_H
#define __SKYAMBIENT_H

#include "GalacticFrame.h"

class GalaxySky;
namespace galactic { class StarCatalogue; }

namespace skyambient {

	/// moments per colour (RGB): a, b (Galactic x, y, z)
	struct Moments {
		double m[3][4] = {};
		void Add (const Moments &o) { for (int k = 0; k < 3; k++) for (int j = 0; j < 4; j++) m[k][j] += o.m[k][j]; }
	};

	/// the stars drawn as points (brighter than limit, seen from the observer;
	/// the baked Milky Way leaves them out); s10Radiance: the scene radiance of 1 S10
	Moments Stars (const galactic::StarCatalogue &cat, const GalaxySky &sky, const galactic::Observer &obs,
		float limit, double s10Radiance);

	/// the baked diffuse light (the Milky Way, nebulae, galaxies and the
	/// stars fainter than the limit) of the cube in front (a CPU readback)
	bool Diffuse (GalaxySky &sky, double s10Radiance, Moments &out);

} // namespace skyambient

#endif // !__SKYAMBIENT_H
