// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Diffuse light from local light sources (vessel lights), and from the
// extra stars (a binary's other star, a black hole's disc: directional, type
// 3, first in the list). Requires frame.glsl.

// the transmittance of the dust and smoke towards a flaming vessel's flames
// (one grid around the brightest such vessel, towards the middle of its
// flames: frame.flameOcc), for its lights (owner: their spot.y); 1 outside
// the grid, faded to it at the grid's faces
layout(set = FRAME_SET, binding = 11) uniform sampler3D flameOccTex;
float FlameOcc (vec3 p, float owner)
{
	if (frame.flameOcc[0].w < 0.0 || abs (owner - frame.flameOcc[0].w) > 0.5) return 1.0;
	vec3 r = p - frame.flameOcc[0].xyz;
	vec3 u = vec3 (dot (r, frame.flameOcc[1].xyz), dot (r, frame.flameOcc[2].xyz), dot (r, frame.flameOcc[3].xyz));
	float e = max (abs (u.x), max (abs (u.y), abs (u.z)));
	if (e >= 0.5) return 1.0;
	return mix (texture (flameOccTex, u + 0.5).r, 1.0, smoothstep (0.42, 0.5, e));
}

// A lamp in a room, a bay or a well (RoomLight.h: spot.z -1 - its map): the
// share of its light that gets to p past the walls. The map holds how far the
// light goes, in an octahedron of directions in the global frame, with an edge
// of ROOM_EDGE texels more, folded over it. Each map is four, their texels a
// part of one apart (the edges of openings are found between the texels), and
// in the last layers a table of the nearest and the farthest that a lookup
// from each 4 x 4 texels of them can meet: most places are plainly lit or
// plainly dark by it. And how far below the lamp the highest of it lies:
// nothing above a place, seen from a lamp higher still, and it is lit. (The
// ground is nearer beside the place than there, for a lamp low over it, and
// by the distances alone nothing on it would be plainly lit.) The same for
// the lowest: all of it above a level place, and that is dark.
const vec2 ROOM_AT[4] = vec2[4] (vec2 (-0.125, -0.375), vec2 (0.375, -0.125), vec2 (-0.375, 0.125), vec2 (0.125, 0.375));
const float ROOM_SIZE = 256.0, ROOM_EDGE = 8.0; // (RoomLight::SIZE)
const int ROOM_LAMPS = 32, ROOM_CELL = 4;       // (RoomLight::LAMPS; the table: 64 x 64 a lamp, two layers each: the nearest, the farthest, the highest, the lowest; RoomLight::LAYERS)
const float ROOM_LENS = 0.05, ROOM_SOFT = 0.06;  // a lamp's radius [m]: the soft edges; the widest of them [rad]
const float ROOM_REACH = 1.1 * ROOM_SOFT;        // how far about a direction the map is read [rad]
ivec3 RoomCell (int slot) { return ivec3 ((slot & 3) * 64, (slot >> 2 & 3) * 64, ROOM_LAMPS * 4 + (slot >> 4)); }
float RoomBelow (vec3 g) { return dot (g, mat3 (frame.viewToGlobal) * frame.down.xyz) * min (frame.down.w, 1.0); } // how steeply down
vec3 RoomDir (vec2 u)
{
	if (u.x < 0.0 || u.x > 1.0) u = vec2 (u.x < 0.0 ? -u.x : 2.0 - u.x, 1.0 - u.y); // (over the edge)
	if (u.y < 0.0 || u.y > 1.0) u = vec2 (1.0 - u.x, u.y < 0.0 ? -u.y : 2.0 - u.y);
	vec2 e = u * 2.0 - 1.0;
	vec3 n = vec3 (e, 1.0 - abs (e.x) - abs (e.y));
	float t = max (-n.z, 0.0);
	n.xy += vec2 (n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
	return normalize (n);
}
vec2 RoomTexel (vec3 g) // where the map has the direction g
{
	g /= abs (g.x) + abs (g.y) + abs (g.z);
	vec2 u = g.z >= 0.0 ? g.xy : (1.0 - abs (g.yx)) * vec2 (g.x >= 0.0 ? 1.0 : -1.0, g.y >= 0.0 ? 1.0 : -1.0);
	return (u * 0.5 + 0.5) * (ROOM_SIZE - 2.0 * ROOM_EDGE) + ROOM_EDGE;
}
layout(set = FRAME_SET, binding = 15) uniform sampler2DArray roomMap;
#ifndef ROOM_MAP_WRITTEN
// N: the surface's normal (0: none); a0: how much of the lamp's light gets there if nothing is in its way
float RoomVis (LocalLight l, vec3 p, vec3 N, float a0)
{
	if (l.spot.z > -0.5) return 1.0;
	vec3 v = p - l.pos.xyz;
	v += N * (0.02 + 0.005 * length (v));
	float d = max (length (v), 1e-3), q = d * 0.99 - 0.02;
	vec3 g = mat3 (frame.viewToGlobal) * (v / d);
	int slot = int (-l.spot.z - 0.5);
	ivec3 c = RoomCell (slot) + ivec3 (RoomTexel (g) / float (ROOM_CELL), 0);
	if (q < texelFetch (roomMap, c, 0).r) return 1.0;
	float below = q * RoomBelow (g);
	if (below > 0.1 && below < texelFetch (roomMap, c + ivec3 (0, 0, 4), 0).r) return 1.0;

	// The places about it (across: S, towards the surface's normal: T) are
	// compared with where the surface goes on there, not with its distance
	// here: ground seen flat from the lamp is in the map too, and would shade
	// itself
	vec3 Ng = mat3 (frame.viewToGlobal) * N, S = cross (g, Ng);
	float ls = length (S), nd = dot (g, Ng);
	S = ls > 1e-3 ? S / ls : normalize (abs (g.x) < 0.7 ? vec3 (0.0, -g.z, g.y) : vec3 (g.z, 0.0, -g.x));
	vec3 T = cross (S, g);
	// (not for what the lamp sees all but edge on, or light would get past the
	// wall behind; the ground within its range is never so flat)
	float slope = nd < -0.02 ? dot (T, Ng) / nd : 0.0;
	slope *= clamp (2.0 + 0.2 * slope, 0.0, 1.0);
	float rim = 1.0 + 0.012 * abs (slope); // (a texel)
	if (q >= texelFetch (roomMap, c + ivec3 (0, 0, 2), 0).r * (rim + ROOM_REACH * abs (slope))) return 0.0;
	if (dot (Ng, mat3 (frame.viewToGlobal) * frame.down.xyz) < -0.98 && below * 0.97 - 0.03 > texelFetch (roomMap, c + ivec3 (0, 0, 6), 0).r) return 0.0;

	// An edge near.
	float map = float (slot * 4);
	// as wide as the lamp makes it, by how far off what shades is: the mean
	// over the places that do (between the texels: the width would jump from
	// one to the next), and a little of the widest
	vec2 sum = 0.15 * vec2 (1.0, 1.0 / (ROOM_SOFT / ROOM_LENS + 1.0 / d));
	const vec2 ABOUT[16] = vec2[16] (vec2 (0.0053), vec2 (-0.0053, 0.0053), vec2 (-0.0053), vec2 (0.0053, -0.0053), vec2 (0.0, 0.03), vec2 (-0.03, 0.0), vec2 (0.0, -0.03), vec2 (0.03, 0.0),
		vec2 (0.0508, 0.0210), vec2 (0.0210, 0.0508), vec2 (-0.0210, 0.0508), vec2 (-0.0508, 0.0210), vec2 (-0.0508, -0.0210), vec2 (-0.0210, -0.0508), vec2 (0.0210, -0.0508), vec2 (0.0508, -0.0210)); // [rad]
	float shut = 0.0; // (how many of the 64 texels shade: the rim's eight places for this only)
	for (int k = 0; k < 16; k++) {
		vec2 o = ABOUT[k], at = RoomTexel (g + S * o.x + T * o.y) - ROOM_AT[k & 3], f = fract (at - 0.5 + 1.0 / 512.0); // (as the texture unit rounds)
		vec4 t = textureGather (roomMap, vec3 (at / ROOM_SIZE, map + float (k & 3)));
		vec4 s = vec4 (lessThanEqual (t, vec4 (q / max (rim + o.y * slope, 1.0))));
		shut += dot (s, vec4 (1.0));
		vec4 w = vec4 (1.0 - f.x, f.x, f.x, 1.0 - f.x) * vec4 (f.y, f.y, 1.0 - f.y, 1.0 - f.y) * s;
		if (k < 8) sum += (k < 4 ? 1.0 : 0.5) * vec2 (dot (w, vec4 (1.0)), dot (w, t));
	}
	if (shut < 0.5) return 1.0;
	float r = clamp (ROOM_LENS * (sum.x / sum.y - 1.0 / d), 0.015, ROOM_SOFT);
	// (a disc of places, a quarter of them in each map; those at its rim count
	// next to nothing, or each would show against the dark)
	int n = r > 0.5 * ROOM_SOFT && shut < 63.5 ? 48 : 24; // (all shut: still not dark, light may come between them)
	if (a0 * max (l.col.r, max (l.col.g, l.col.b)) * frame.camera.y < 0.02) n = 16; // (a few hundredths of white at most: no step of it to be seen)
	const mat2 TURN = mat2 (-0.737369, 0.675490, -0.675490, -0.737369); // (the golden angle)
	vec2 a = vec2 (1.0, 0.0);
	float vis = 0.0;
	for (int k = 0; k < n; k++) {
		float r2 = (float (k) + 0.5) / float (n);
		vec2 o = a * (sqrt (r2) * r * 1.1);
		a = TURN * a;
		vec2 at = RoomTexel (g + S * o.x + T * o.y) - ROOM_AT[k & 3], f = fract (at - 0.5 + 1.0 / 512.0);
		vec4 lit = vec4 (greaterThan (textureGather (roomMap, vec3 (at / ROOM_SIZE, map + float (k & 3))), vec4 (q / max (rim + o.y * slope, 1.0))));
		vis += (1.0 - r2) * mix (mix (lit.w, lit.z, f.x), mix (lit.x, lit.y, f.x), f.y);
	}
	return vis * (2.0 / float (n));
}
#else
float RoomVis (LocalLight l, vec3 p, vec3 N, float a0) { return 1.0; }
#endif

// the share of a local light (not a star) reaching a point p (view space),
// without its direction: the attenuation (at most 1: Orbiter's coefficients
// make it far larger near the light), faded to nothing at the range, a
// spot's cone (the particles: lit from all sides)
// ext2: the square of an extent added to the distance's in the inverse
// square (a sprite: the mean over its puff, not the light at its centre)
float LightReach (LocalLight l, vec3 p, float ext2)
{
	float d = length (l.pos.xyz - p);
	if (d > l.pos.w || l.spot.w < -0.5) return 0.0; // (a cabin lamp: none outside)
	float a = min (1.0 / max (l.att.x + l.att.y * d + l.att.z * (d * d + ext2), 1e-4), 1.0);
	float x = clamp (1.0 - pow (d / l.pos.w, 4.0), 0.0, 1.0);
	a *= x * x;
	if (l.dir.w > 1.5) a *= smoothstep (l.spot.x, l.att.w, dot (normalize (p - l.pos.xyz), l.dir.xyz));
	else if (l.spot.w > 0.5) a *= FlameOcc (p, l.spot.y); // (a flame)
	if (a > 0.0) a *= RoomVis (l, p, vec3 (0.0), a);
	return a;
}

float LightReach (LocalLight l, vec3 p) { return LightReach (l, p, 0.0); }

// the cosine factor of a spherical source of angular radius asin(s) on a
// surface whose normal is at cosine c to its centre: the cosine while the
// whole sphere is above the surface's horizon, falling smoothly to none
// once it has set (a quadratic across the horizon, matching the cosine's
// value and slope): faces turned from an extended flame still lit by its
// near side
float SphereLightCos (float c, float s)
{
	s = clamp (s, 0.0, 1.0);
	if (c >= s) return c;
	if (c <= -s) return 0.0;
	return (c + s) * (c + s) / (4.0 * s);
}

// The light of the many lamps of the base nearby (LampMap.h): the ground's,
// read from its map; what stands on it is lit up to a lamp's height, its
// walls less than what lies flat
layout(set = FRAME_SET, binding = 14) uniform sampler2D lampMap;
vec3 LampLight (vec3 posView, vec3 N)
{
	if (frame.lampMap[0].w <= 0.0) return vec3 (0.0);
	vec3 r = posView - frame.lampMap[0].xyz, ax = frame.lampMap[1].xyz, az = frame.lampMap[2].xyz;
	vec2 u = vec2 (dot (r, ax), dot (r, az)) * frame.lampMap[0].w + 0.5;
	if (any (greaterThan (abs (u - 0.5), vec2 (0.5)))) return vec3 (0.0);
	vec3 up = cross (az, ax);
	vec4 t = textureLod (lampMap, u, 0.0);
	float h = dot (r, up) - t.a; // (above the ground)
	return t.rgb * (frame.lampMap[1].w / 1024.0 * (1.0 - smoothstep (7.0, 18.0, h)) * max (0.4 + 0.6 * dot (N, up), 0.0));
}

// vis: visibility of the first four lights (ray traced shadows)
// cabin: the surface is a cabin's inside: lit by cabin lamps (spot.w < 0) only,
// and these light nothing else (no ray from a lamp can tell: many have none)
vec3 LocalLighting (vec3 posView, vec3 N, vec4 vis, bool cabin)
{
	vec3 sum = vec3(0.0);
	int n = int(frame.lightCount.x);
#ifdef FRAME_AO
	uvec2 mask = n > 0 ? LightMask(posView.z) : uvec2(0u); // (the lights that may reach it, frame.glsl)
#else
	uvec2 mask = uvec2(0xffffffffu);
#endif
	for (int i = 0; i < n; i++) {
		if ((mask[i >> 5] & (1u << (i & 31))) == 0u) continue; // (beyond its range)
		LocalLight l = frame.lights[i];
		if (l.spot.w < -0.5 ? !cabin : cabin && l.dir.w < 2.5) continue;
		if (l.dir.w > 2.5) { // a star: from its direction, unattenuated
			sum += l.col.rgb * (i < 4 ? vis[i] : 1.0) * (l.spot.w < -0.5 ? 1.0 : max (dot (N, l.dir.xyz), 0.0));
			continue;
		}
		vec3 L = l.pos.xyz - posView;
		float d = length(L);
		if (d > l.pos.w || d < 1e-4) continue;
		L /= d;
		// distance attenuation, at most full intensity (Orbiter's coefficients
		// make it far larger near the light); clamped before the fades below,
		// which would otherwise be lost in the clamp and leave hard edges
		float a = min(1.0 / max(l.att.x + l.att.y * d + l.att.z * d * d, 1e-4), 1.0);
		// fading to nothing at the range (the attenuation alone does not)
		float x = d / l.pos.w;
		x = clamp(1.0 - x * x * x * x, 0.0, 1.0);
		a *= x * x;
		if (l.dir.w > 1.5) // spot: full intensity inside the umbra cone, none outside the penumbra
			a *= smoothstep(l.spot.x, l.att.w, dot(-L, l.dir.xyz));
		if (i < 4) a *= vis[i];
		if (l.dir.w < 1.5 && l.spot.w > 0.5) a *= FlameOcc (posView, l.spot.y); // (a flame)
		a *= SphereLightCos (dot (N, L), l.dir.w < 1.5 ? l.att.w / d : 0.0);
		if (l.spot.z < -0.5 && a > 0.0) a *= RoomVis (l, posView, N, a); // (last: not for faces turned away)
		sum += l.col.rgb * a;
	}
	if (!cabin) sum += LampLight (posView, N);
	return sum;
}

vec3 LocalLighting (vec3 posView, vec3 N, vec4 vis) { return LocalLighting(posView, N, vis, false); }
vec3 LocalLighting (vec3 posView, vec3 N) { return LocalLighting(posView, N, vec4(1.0)); }
