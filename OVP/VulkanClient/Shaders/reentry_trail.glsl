// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The trail of a reentry (ReentryTrail.cpp): glowing air at rest behind the
// ship, cooling from white-orange through red to a dull rose, its core
// breaking up into billows as it widens. All its detail is noise fixed in
// the air, about as large as the trail is wide there and some times smaller

// (UNDER: without the reactive mask, under the clouds)

#include "frame.glsl"
#include "gashue.glsl"

layout(set = 1, binding = 0) uniform sampler3D detailNoise;
layout(push_constant) uniform Trail { vec4 centre; } pc; // .w: the camera's way through the air from picture to picture [m]

layout(location = 0) in vec3 vPos;
layout(location = 1) in vec4 vLight;
layout(location = 2) in vec4 vAge;    // age, life, bright part's [s], how far along the trail [m]
layout(location = 3) in vec4 vAcross; // the ribbon's side, the line of sight: (up, across) in the air
layout(location = 4) in vec4 vSize;   // across it [radii], radius, a pixel there [m], along it a metre of the line of sight [m]

layout(location = 0) out vec4 outColor;
#ifndef UNDER
layout(location = 1) out float outReactive;
#endif

const float MEAN = 0.475; // (the detail noise's)

// noise about 0 of period P [m] (a power of two) at a place: (across, along)
// [m], drawn out along the trail some times (stretch, a power of two); its
// lumps are some P / 5 wide. Fades out where they are smaller than some
// pixels, and where they pass the camera too fast to be seen
float N (vec3 q, float P, float drift, float stretch)
{
	// (askew, in sevenths: it repeats along the trail after 7 P only)
	const mat3 M = mat3 (6.0, 2.0, -3.0, 3.0, -6.0, 2.0, 2.0, 3.0, 6.0) / 7.0;
	float lump = 0.2 * P;
	float seen = smoothstep (1.5, 5.0, lump / vSize.z) * (1.0 - smoothstep (0.35, 1.2, pc.centre.w / (lump * stretch)));
	if (seen <= 0.0) return 0.0;
	q.z /= stretch;
	return seen * (textureLod (detailNoise, M * (q / P) + vec3 (0.31, 0.17, 0.53) * drift, 0.0).r - MEAN);
}

// ... with lumps of about size [m], whatever it is: the two next powers of two
float Lumps (vec3 q, float size, float drift, float stretch)
{
	float l = clamp (log2 (5.0 * size), 5.0, stretch > 1.0 ? 12.0 : 16.0), i = floor (l), f = l - i, P = exp2 (i);
	return (N (q, P, drift, stretch) * (1.0 - f) + N (q + 0.37 * P, 2.0 * P, drift, stretch) * f) / sqrt (f * f + (1.0 - f) * (1.0 - f));
}

// the gas's colour as it cools: x in lives of its bright part
vec3 Cooling (float x)
{
	const vec3 C[6] = vec3[6] (vec3 (1.00, 0.56, 0.20), vec3 (1.00, 0.34, 0.08), vec3 (1.00, 0.22, 0.05),
		vec3 (1.00, 0.17, 0.07), vec3 (0.88, 0.18, 0.12), vec3 (0.75, 0.20, 0.18));
	float t = clamp (1.45 * log2 (1.0 + 1.2 * x), 0.0, 4.999);
	int i = int (t);
	return mix (C[i], C[i + 1], t - float (i));
}

void main ()
{
	float age = vAge.x, s = vAge.w, u = vSize.x, w = vSize.y;
	float x = age / vAge.z;                   // (lives of its bright part)
	float old = smoothstep (0.7, 9.0, x);     // (broken up)
	float calm = mix (0.5, 1.0, smoothstep (0.0, 0.5, x)); // (even at first: no knot brighter than the ship)
	float drift = 0.16 * log2 (1.0 + 0.4 * age); // (the lumps change, slower and slower)
	vec2 S = vAcross.xy, E = vAcross.zw;

	// its middle wanders by some of its width
	vec3 mid = vec3 (0.0, 0.0, s);
	float mx = Lumps (mid, 3.0 * w, drift, 1.0), my = Lumps (mid + vec3 (0.0, 0.0, 3.1e4), 3.0 * w, drift, 1.0);
	vec2 off = vec2 (mx, my) * mix (0.6, 2.2, old);

	// bright for some seconds, then an afterglow that fades slowly
	float left = clamp (1.0 - age / vAge.y, 0.0, 1.0);
	// (from the ship back it only gets fainter: orange looks brighter than
	// the pink it comes from, so that its light falls fast at first)
	float I = 0.3 * exp (-5.0 * x) + 0.22 * exp (-0.7 * x) + 0.45 * exp (-0.3 * x) + 0.36 * pow (left, 1.3);
	// (most of it lost over the first kilometre or two: seen whole from some kilometres off it was an evenly bright bar)
	I *= 0.25 + 0.75 * exp (-45.0 * x);

	vec3 c = vec3 (0.0);
	const float Z[3] = float[3] (-0.75, 0.0, 0.75);
	for (int i = 0; i < 3; i++) {
		vec2 r = S * u + E * Z[i];            // [radii]
		vec3 q = vec3 (r * w, 0.5 * (s + Z[i] * w * clamp (vSize.w, -3.0, 3.0))); // (drawn out along it)
		r -= off;
		float body = exp (-1.5 * dot (r, r));
		float big = Lumps (q, 0.8 * w, drift, 1.0), small = Lumps (q + 911.0, 0.22 * w, drift * 1.7, 1.0);
		float streak = Lumps (vec3 (r * w, s) + 377.0, 0.45 * w, drift, 16.0);
		// young: a streaked core; old: billows with gaps between them
		float a = body * clamp (1.0 + calm * (7.0 * streak + 2.5 * big + 2.0 * small), 0.1, 2.2);
		float b = smoothstep (0.0, 0.85, body * 1.15 + (1.7 * big + 0.9 * small + 0.5 * streak) - 0.22) * sqrt (body);
		float d = mix (a, b, old);
		// (hottest in its middle, its edges cooled first)
		c += d * Cooling (max (x, 0.5) * mix (1.0, 1.5 - 0.7 * min (d, 1.4), 0.8) + 0.5 * (1.0 - min (d, 1.0)));
	}
	c *= (1.0 - smoothstep (1.6, 2.2, abs (u))) / 3.0;

	// where the heating flared and where it paused: over some 1.5, 6 and 25 km
	float flare = 0.7 * N (vec3 (13.0, 411.0, s), 8192.0, 0.0, 1.0) + N (vec3 (77.0, 0.0, s), 32768.0, 0.0, 1.0) + N (vec3 (0.0, 991.0, s), 131072.0, 0.0, 1.0);
	c *= exp2 (mix (mix (0.4, 2.5, smoothstep (0.1, 1.5, x)), 6.0, old) * flare) * vLight.rgb * (I * vLight.a * smoothstep (0.0, 0.15, left));
	// (it leaves the ship as red as the gas there (plasma_vol.frag), and turns
	// to orange over the first 10 - 15 km)
	c = mix (1.45 * dot (c, vec3 (0.5, 0.3, 0.2)) * vec3 (1.0, 0.23, 0.09), c, smoothstep (0.0, 0.55, x));
	// (the camera in it: faded, not a band across the screen)
	c *= smoothstep (0.6 * w, 2.5 * w, length (vPos));
	c = PreExp (c);
	if (max (c.r, max (c.g, c.b)) <= 1e-5) discard;
	c = GasHue (c, 4.0); // (pre-exposed: a quarter of the display's)
	outColor = vec4 (c, 0.0);
#ifndef UNDER
	float lum = dot (c, vec3 (0.2126, 0.7152, 0.0722));
	outReactive = clamp (lum / (1.0 + lum), 0.0, 0.9);
#endif
}
