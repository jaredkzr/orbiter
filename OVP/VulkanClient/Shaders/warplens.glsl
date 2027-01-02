// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The light bent by a warp drive's field (the Alcubierre metric): rays traced
// back from a camera through the bubble about the ship, and the table of them
// that the sky is drawn with. Also compiled as C++ (Src/Orbiter/WarpLens.h:
// the markers, the unit test), so: no swizzles, no out parameters.
//
// Lengths in units in which the flat space about the ship reaches to WL_IN and
// its wall to WL_OUT. The course is +z. In the ship's coordinates space
// outside runs aft at the speed v (units of c):
//   ds^2 = -dt^2 + |dx + w e dt|^2,  w = v WlWall (r)
// A ray into the past along n (the direction it is seen in), x its place:
//   dx/ds = n + w e,  dn/ds = (n e) (n (n grad w) - grad w),  dL/ds = (n e) (n grad w)
// L: log of the frequency seen over that at the far end.

#ifndef WARPLENS_GLSL
#define WARPLENS_GLSL

const float WL_IN = 12.0, WL_OUT = 18.0;
const float WL_DARK = -18.0;  // (no light from there: the horizon aft above light speed)
const float WL_STEP = 0.40;   // of the wall's crossing
const int WL_STEPS = 400;     // at most

struct WlRay {
	vec3 x, n; // the place, the direction
	float l;   // L
};

WlRay WlMove (WlRay a, WlRay k, float h)
{
	WlRay r;
	r.x = a.x + k.x * h;
	r.n = a.n + k.n * h;
	r.l = a.l + k.l * h;
	return r;
}

WlRay WlDiff (WlRay a, float v)
{
	float r = length (a.x), t = clamp ((r - WL_IN) / (WL_OUT - WL_IN), 0.0, 1.0);
	float w = v * t * t * t * (10.0 + t * (6.0 * t - 15.0));
	vec3 grad = a.x * (v * 30.0 * t * t * (1.0 - t) * (1.0 - t) / ((WL_OUT - WL_IN) * max (r, 1e-6)));
	float k = a.n.z, h = dot (grad, a.n);
	WlRay d;
	d.x = a.n + vec3 (0.0, 0.0, w);
	d.n = (a.n * h - grad) * k;
	d.l = k * h;
	return d;
}

// where the light seen from x in direction n comes from (xyz), L (w)
vec4 WlTrace (vec3 x, vec3 n, float v)
{
	WlRay a;
	a.x = x, a.n = n, a.l = 0.0;
	float r2 = dot (x, x);
	if (r2 > WL_OUT * WL_OUT) { // (from outside: straight to the wall, or past it)
		vec3 u = n + vec3 (0.0, 0.0, v);
		float b = dot (x, u), q = dot (u, u), c = b * b - q * (r2 - WL_OUT * WL_OUT);
		if (b >= 0.0 || c <= 0.0) return vec4 (n.x, n.y, n.z, 0.0);
		a.x = x + u * ((-b - sqrt (c)) / q);
	} else if (r2 < WL_IN * WL_IN) { // (within: straight out to the wall)
		float b = dot (x, n);
		a.x = x + n * (sqrt (b * b + WL_IN * WL_IN - r2) - b);
	}
	for (int i = 0; i < WL_STEPS; i++) {
		WlRay k1 = WlDiff (a, v);
		float rr = dot (a.x, a.x), going = dot (a.x, k1.x);
		if (rr >= (WL_OUT - 1e-4) * (WL_OUT - 1e-4) && going > 0.0) return vec4 (a.n.x, a.n.y, a.n.z, a.l);
		if (rr < (WL_IN - 1e-3) * (WL_IN - 1e-3)) { // (across the flat space at once)
			float b = dot (a.x, a.n);
			a.x = a.x + a.n * (sqrt (b * b + WL_IN * WL_IN - rr) - b + 1e-3);
			continue;
		}
		float h = WL_STEP / max (1.0, max (length (k1.x), max (4.0 * length (k1.n), 4.0 * abs (k1.l))));
		WlRay k2 = WlDiff (WlMove (a, k1, 0.5 * h), v);
		WlRay k3 = WlDiff (WlMove (a, k2, 0.5 * h), v);
		WlRay k4 = WlDiff (WlMove (a, k3, h), v);
		WlRay s;
		s.x = k1.x + (k2.x + k3.x) * 2.0 + k4.x;
		s.n = k1.n + (k2.n + k3.n) * 2.0 + k4.n;
		s.l = k1.l + (k2.l + k3.l) * 2.0 + k4.l;
		a = WlMove (a, s, h / 6.0);
		a.n = normalize (a.n);
		if (a.l < WL_DARK) break;
	}
	return vec4 (a.n.x, a.n.y, a.n.z, -20.0);
}

// The table: directions about the pole p (from outside: towards the bubble's
// middle; from within: the course), at the angle reach t^WL_POW (t in 0..1)
// and the azimuth psi (0..pi, from the plane of the pole and the course, the
// other half its mirror image). Each: the change of the direction, in the
// pole's frame (e1 in that plane, e2 across it, the pole), and L.
const float WL_POW = 1.5;

struct WlView {
	vec3 cam;   // the camera (the wall's units; the course +z)
	vec3 pole;
	vec3 e1;    // across the pole, in the plane of the pole and the course
	float v;    // the speed seen
	float reach; // the largest angle from the pole [rad] bent
};

vec3 WlTableDir (WlView w, float t, float psi)
{
	float a = w.reach * pow (t, WL_POW), sa = sin (a);
	return normalize (w.pole * cos (a) + w.e1 * (sa * cos (psi)) + cross (w.pole, w.e1) * (sa * sin (psi)));
}

// where a direction lies in the table: x: t (from 1 on: not bent), y: psi / pi, z: +-1, the side. All
// directions are in a table that reaches all round, the last as well; on the pole any azimuth will do
vec3 WlCoord (WlView w, vec3 n)
{
	vec3 c = cross (w.pole, n);
	float a = atan (length (c), dot (w.pole, n)), y = dot (n, cross (w.pole, w.e1)), x = dot (n, w.e1);
	float t = pow (a / w.reach, 1.0 / WL_POW), psi = abs (x) + abs (y) > 1e-12 ? atan (abs (y), x) : 0.0;
	if (w.reach > 3.1415) t = min (t, 0.999999);
	return vec3 (t, clamp (psi / 3.14159265, 0.0, 1.0), y < 0.0 ? -1.0 : 1.0);
}

vec4 WlEntry (WlView w, float t, float psi)
{
	vec3 n = WlTableDir (w, t, psi);
	vec4 q = WlTrace (w.cam, n, w.v);
	vec3 d = vec3 (q.x, q.y, q.z) - n;
	return vec4 (dot (d, w.e1), dot (d, cross (w.pole, w.e1)), dot (d, w.pole), q.w);
}

#endif
