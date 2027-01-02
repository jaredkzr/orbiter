// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The bent sky about a ship's warp field: a frame's parameters
// (WarpField.cpp's Frame), the tables of rays (warp_table.comp) and how
// they are read. Directions are in view space; the tables' in the frame of
// the field (its course +z, warplens.glsl).

#ifndef WARPFRAME_GLSL
#define WARPFRAME_GLSL

#include "warplens.glsl"

const int WF_BODIES = 8, WF_FACES = 13, WF_SUNS = 4;
const int WF_T = 256, WF_PSI = 128; // the tables' size (the angle from the pole, the azimuth)

// a camera's view of the field: rows view -> field (w: the speed seen, the reach, 1: from the seat),
// its place, the table's pole and e1
struct WfView { vec4 row[3]; vec4 cam, pole, e1; };

layout(std140, set = WF_SET, binding = 0) uniform WarpFrame {
	WfView now, then;
	vec4 proj;          // 1/fx, 1/fy, 1/width, 1/height
	vec4 jitter;        // xy: of the projection (clip space); z: the depth nearer than which nothing is bent; w: 1: the last frame's view is there
	vec4 thenRow[3];    // view now -> view then; w: fx, fy then, -
	vec4 gal[3];        // view -> Galactic
	vec4 colour[3];     // the sky's bands -> scene RGB
	vec4 starColour[3]; // the stars'
	vec4 sky;           // the Milky Way's band: brighter by, 1 / the radiance of 1 S10; fade to the second cube; the zodiacal light's scale
	vec4 star;          // core sigma [px], the radiance of 1 S10 deg^2 on a pixel at the centre, sprites at most, -
	vec4 count;         // bodies, suns, a face's size [px], the scene's largest value
	vec4 body[WF_BODIES];     // the direction of its centre, sine of its angular radius (the nearest first)
	vec4 bodyThen[WF_BODIES]; // the camera's place from its centre in the last frame [radii], the height of its air [radii]
	vec4 bodyFace[WF_BODIES]; // its first face, their number
	vec4 faceRow[WF_FACES * 3]; // view now -> the face's camera; w: 1 / tan (half its width); its scale of light; its layer (the last: the picture of what the seat's view shows)
	vec4 faceCam[WF_FACES];     // where it was taken from, from the body's centre [radii]; w: 1 / tan (half its height)
	vec4 sun[WF_SUNS];       // direction, sine of the angular radius
	vec4 sunColour[WF_SUNS];
} wf;

vec3 WfRow (vec4 r[3], vec3 v) { return vec3 (dot (r[0].xyz, v), dot (r[1].xyz, v), dot (r[2].xyz, v)); }
vec3 WfBack (vec4 r[3], vec3 v) { return r[0].xyz * v.x + r[1].xyz * v.y + r[2].xyz * v.z; }

// where a direction lies in a table: x: t in 0..1 (beyond: not bent), y: psi / pi, z: +-1, the side
vec3 WfCoord (WfView w, vec3 n)
{
	vec3 p = w.pole.xyz, e1 = w.e1.xyz, e2 = cross (p, e1);
	float a = atan (length (cross (p, n)), dot (p, n)), y = dot (n, e2);
	return vec3 (pow (a / w.row[1].w, 1.0 / WL_POW), atan (abs (y), dot (n, e1)) / 3.14159265, y < 0.0 ? -1.0 : 1.0);
}

// where the light seen in direction v (view) comes from (view), L; w < -100: not bent
vec4 WfSource (sampler2D table, WfView w, vec3 v)
{
	vec3 n = WfRow (w.row, v), c = WfCoord (w, n);
	if (c.x >= 1.0) return vec4 (v, -1000.0);
	vec2 q = c.xy * vec2 (WF_T - 1, WF_PSI - 1);
	ivec2 i = min (ivec2 (q), ivec2 (WF_T - 2, WF_PSI - 2));
	q -= vec2 (i);
	vec4 d = mix (mix (texelFetch (table, i, 0), texelFetch (table, i + ivec2 (1, 0), 0), q.x),
		mix (texelFetch (table, i + ivec2 (0, 1), 0), texelFetch (table, i + ivec2 (1, 1), 0), q.x), q.y);
	vec3 p = w.pole.xyz, e1 = w.e1.xyz;
	n += e1 * d.x + cross (p, e1) * (d.y * c.z) + p * d.z;
	return vec4 (normalize (WfBack (w.row, n)), d.w);
}

// how the sky's light is shown, by L and how far it was moved (0..1): a tint and a gain, both bounded.
// surface: the light of a planet, its colours kept
vec3 WfLook (float l, float fold, bool surface)
{
	bool seat = wf.now.row[2].w > 0.5;
	float k = tanh (l * (seat ? 0.7 : 1.5)), g = exp (0.30 * k);
	if (!seat) k += 1.31 * fold, g *= 1.0 + 0.78 * fold;
	if (surface) k *= 0.26, g = 1.0 + 0.15 * (g - 1.0);
	return max (vec3 (1.0 - 0.39 * k, 1.0 + 0.045 * k, 1.0 + 0.53 * k), vec3 (0.0)) * (g * smoothstep (WL_DARK, 0.4 * WL_DARK, l));
}

// how much of what is behind it a body hides in direction s
float WfCover (int b, vec3 s)
{
	vec4 B = wf.body[b];
	float c = dot (s, B.xyz);
	if (c <= 0.0 && B.w < 0.999) return 0.0;
	float im = length (s * c - B.xyz) / B.w, air = wf.bodyThen[b].w;
	if (c <= 0.0) return 0.0;
	return 1.0 - smoothstep (1.0, 1.0 + max (0.35 * air, 1e-4), im);
}

#endif
