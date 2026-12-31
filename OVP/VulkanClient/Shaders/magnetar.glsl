// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A magnetar's arcs: hot plasma held by its field close over the surface,
// each between two feet where the surface glows (star.frag: the hot spots;
// starglow.frag: the arcs). Alike in both by the star's seed.

const int MAGNETAR_ARCS = 6;

float MagnetarHash (float n) { return fract (sin (n * 12.9898 + 4.1) * 43758.5453); }

// the star's magnetic axis, inclined to the spin axis y
vec3 MagneticAxis (float seed)
{
	float inc = 0.5 + 0.7 * fract (seed * 0.137);
	return vec3 (sin (inc), cos (inc), 0.0);
}

// arc i: its feet (unit vectors); lean: how far its plane leans over [rad],
// lift: its circle's centre over the feet's chord, size: 0..1
void MagnetarArc (int i, float seed, out vec3 f1, out vec3 f2, out float lean, out float lift, out float size)
{
	float n = seed + 17.0 * float (i);
	float h1 = MagnetarHash (n), h2 = MagnetarHash (n + 1.0), h3 = MagnetarHash (n + 2.0), h4 = MagnetarHash (n + 3.0), h5 = MagnetarHash (n + 4.0);
	vec3 m = MagneticAxis (seed), e1 = vec3 (m.y, -m.x, 0.0), e2 = vec3 (0.0, 0.0, 1.0);
	// (roughly from north to south, as the field; all about the star, unevenly)
	size = h5;
	float lon = 6.2832 * (float (i) + 0.7 * h1) / float (MAGNETAR_ARCS), mid = (h2 - 0.5) * 1.1, half1 = mix (0.20, 0.52, size), twist = (h3 - 0.5) * 0.9;
	float la = mid + half1, lb = mid - half1, oa = lon + twist * half1, ob = lon - twist * half1;
	f1 = m * sin (la) + (e1 * cos (oa) + e2 * sin (oa)) * cos (la);
	f2 = m * sin (lb) + (e1 * cos (ob) + e2 * sin (ob)) * cos (lb);
	lean = (h4 - 0.5) * 1.1;
	lift = mix (0.02, 0.22, h3);
}
