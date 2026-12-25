// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The aurora: curtains along the auroral ovals, about 20 degrees from the
// geomagnetic poles, 95 to 300 km up (a part of atmosphere.glsl)

// 1D noise (0..1), x: turns about the pole (-0.5..0.5), n cells about it
float AuroraNoise (float x, float n, float shift)
{
	x = (x + 0.5) * n + shift;
	float i = floor (x), f = x - i;
	f = f * f * (3.0 - 2.0 * f);
	vec2 k = mod (vec2 (i, i + 1.0), n);
	k = fract (sin (k * 12.9898 + n) * 43758.547);
	return mix (k.x, k.y, f);
}

// The distance [rad] of a point (its unit vector u from the planet's centre)
// from the oval's three arcs, each folded on its own; cl: its geomagnetic
// colatitude, ml: its longitude (both hemispheres)
vec3 AuroraArcs (float cl, float ml, float t)
{
	float a = 0.018 * sin (ml * 5.0 + t * 0.011) + 0.008 * sin (ml * 17.0 - t * 0.031) + 0.0035 * sin (ml * 61.0 + 2.0 * sin (ml * 13.0) + t * 0.07);
	return cl - vec3 (0.345, 0.362, 0.385) - a - vec3 (0.004, 0.003, 0.006) * sin (ml * vec3 (37.0, 29.0, 23.0) + t * vec3 (0.05, -0.04, 0.03) + vec3 (0.0, 2.0, 4.0))
		- 0.0007 * sin (ml * vec3 (150.0, 170.0, 160.0) + 3.0 * sin (ml * 40.0) + t * vec3 (0.21, -0.17, 0.13));
}

// the light of a curtain at the height h, x turns about the pole, k: its number
vec3 AuroraCurtain (float h, float x, float k, float t)
{
	// along it: bright and dim stretches, and rays (field lines, some 3 to
	// 15 km apart) drifting along
	float str = smoothstep (0.25, 0.85, AuroraNoise (x, 40.0 + 13.0 * k, t * 0.006));
	float ray = 0.35 + 0.4 * AuroraNoise (x, 900.0, t * 0.12) + 0.5 * AtmSq (AuroraNoise (x, 4000.0, -t * 0.25));
	// up it: a sharp lower border, green fading upwards (its rays reach up
	// to different heights), red above, a trace of violet at the very bottom
	float top = 16e3 + 30e3 * AuroraNoise (x, 1500.0, t * 0.1), low = smoothstep (96e3, 106e3, h);
	return (vec3 (0.12, 1.0, 0.32) * (low * exp (-max (h - 108e3, 0.0) / top))
		+ vec3 (1.0, 0.12, 0.22) * (0.16 * smoothstep (130e3, 200e3, h) * exp (-max (h - 200e3, 0.0) / 45e3))
		+ vec3 (0.75, 0.15, 0.6) * (0.2 * smoothstep (91e3, 96e3, h) * (1.0 - low))) * (str * ray);
}

// Aurora along the ray from o (planet frame), between a0 and a1: curtains
// about the geomagnetic pole. Each is a thin folded sheet: its crossings with
// the ray are found, not sampled (a band thick enough to be sampled was a
// patch of light without a shape); seen edge-on, at the folds, it is
// brighter. t: time [s]
vec3 Aurora (vec3 o, vec3 d, float a0, float a1, vec3 pole, vec3 sunDir, float Rg, float t)
{
	const int NA = 72;
	const vec2 REACH = vec2 (0.9051, 0.9585); // (cosines of 0.439 and 0.289 rad: no arc is farther from or nearer to the pole)
	// (none on the way: both ends in daylight, and so all between, or the
	// ray's great circle nowhere near an oval)
	vec3 pa = o + d * a0, pb = o + d * a1, n = cross (o, d);
	if (min (dot (pa, sunDir) / length (pa), dot (pb, sunDir) / length (pb)) > 0.15) return vec3 (0.0);
	if (1.0 - AtmSq (dot (pole, n)) / max (dot (n, n), 1e-6) < REACH.x * REACH.x) return vec3 (0.0);
	vec3 e1 = normalize (cross (pole, abs (pole.y) < 0.9 ? vec3 (0.0, 1.0, 0.0) : vec3 (1.0, 0.0, 0.0)));
	vec3 e2 = cross (pole, e1);
	float ds = (a1 - a0) / float (NA);
	vec3 sum = vec3 (0.0), g0 = vec3 (0.0);
	bool near0 = false;
	for (int i = 0; i <= NA; i++) {
		float s = a0 + ds * float (i);
		vec3 p = o + d * s;
		float r = length (p), cp = abs (dot (p, pole)) / r, mu = dot (p, sunDir) / r;
		if (cp < REACH.x || cp > REACH.y || mu > 0.15) { near0 = false; continue; }
		float night = smoothstep (0.15, -0.1, mu);
		vec3 g = AuroraArcs (acos (cp), atan (dot (p, e2), dot (p, e1)), t);
		// a faint glow between the curtains
		sum += vec3 (0.12, 0.8, 0.25) * (exp (-AtmSq (g.y / 0.03) - AtmSq ((r - Rg - 115e3) / 18e3)) * night * ds * 6e-7);
		if (near0) for (int k = 0; k < 3; k++) {
			if ((g0[k] < 0.0) == (g[k] < 0.0)) continue;
			// the crossing between the two samples, and once closer
			float sa = s - ds, sb = s, ga = g0[k], gb = g[k], x = 0.0, h = 0.0;
			for (int j = 0; j < 2; j++) {
				float sx = mix (sa, sb, clamp (ga / (ga - gb), 0.02, 0.98));
				vec3 q = o + d * sx;
				float rq = length (q), ml = atan (dot (q, e2), dot (q, e1));
				h = rq - Rg, x = ml / (2.0 * 3.14159265);
				if (j > 0) break;
				float gx = AuroraArcs (acos (clamp (abs (dot (q, pole)) / rq, 0.0, 1.0)), ml, t)[k];
				if ((gx < 0.0) == (ga < 0.0)) sa = sx, ga = gx; else sb = sx, gb = gx;
			}
			if (h < 90e3) continue;
			// (the path in the sheet: longer the more it is seen edge-on)
			sum += AuroraCurtain (h, x, float (k), t) * (night * (k == 1 ? 1.0 : 0.6) / max (abs (gb - ga) / max (sb - sa, 1.0) * Rg, 0.15));
		}
		g0 = g, near0 = true;
	}
	return sum;
}
