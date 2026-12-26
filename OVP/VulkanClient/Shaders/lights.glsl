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
// light goes, in an octahedron of directions in the global frame. N: the
// surface's normal (0: none): it is looked up a little off the surface, by
// about a texel there, or the surface would shade itself.
// Each map is four, their texels a part of one apart: the edges of openings
// are found between the texels (one map's were saw-toothed on the ground).
const vec2 ROOM_AT[4] = vec2[4] (vec2 (-0.125, -0.375), vec2 (0.375, -0.125), vec2 (-0.375, 0.125), vec2 (0.125, 0.375));
vec3 RoomDir (vec2 u)
{
	vec2 e = u * 2.0 - 1.0;
	vec3 n = vec3 (e, 1.0 - abs (e.x) - abs (e.y));
	float t = max (-n.z, 0.0);
	n.xy += vec2 (n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
	return normalize (n);
}
#ifndef ROOM_MAP_WRITTEN
layout(set = FRAME_SET, binding = 15) uniform sampler2DArray roomMap;
float RoomVis (LocalLight l, vec3 p, vec3 N)
{
	if (l.spot.z > -0.5) return 1.0;
	vec3 v = p - l.pos.xyz;
	v += N * (0.02 + 0.025 * length (v));
	float d = length (v);
	vec3 g = mat3 (frame.viewToGlobal) * v;
	g /= max (abs (g.x) + abs (g.y) + abs (g.z), 1e-6);
	vec2 u = (g.z >= 0.0 ? g.xy : (1.0 - abs (g.yx)) * vec2 (g.x >= 0.0 ? 1.0 : -1.0, g.y >= 0.0 ? 1.0 : -1.0)) * 0.5 + 0.5;
	float size = float (textureSize (roomMap, 0).x);
	float vis = 0.0;
	for (int k = 0; k < 8; k++) { // (eight places about it, near and far: the soft edge of a lamp's width)
		float t = float (k) * 2.3562; // (135 degrees on: each map one near and one opposite, far)
		vec2 at = u + (vec2 (cos (t), sin (t)) * (k < 4 ? 0.9 : 2.2) - ROOM_AT[k & 3]) / size;
		vec4 lit = vec4 (greaterThan (textureGather (roomMap, vec3 (at, (-l.spot.z - 1.0) * 4.0 + float (k & 3))), vec4 (d * 0.99 - 0.02)));
		vec2 f = fract (at * size - 0.5);
		vis += 0.125 * mix (mix (lit.w, lit.z, f.x), mix (lit.x, lit.y, f.x), f.y);
	}
	return vis;
}
#else
float RoomVis (LocalLight l, vec3 p, vec3 N) { return 1.0; }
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
	if (a > 0.0) a *= RoomVis (l, p, vec3 (0.0));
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
		if (l.dir.w < 2.5 && (l.spot.w < -0.5) != cabin) continue;
		if (l.dir.w > 2.5) { // a star: from its direction, unattenuated
			sum += l.col.rgb * (i < 4 ? vis[i] : 1.0) * max (dot (N, l.dir.xyz), 0.0);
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
		if (l.spot.z < -0.5 && a > 0.0) a *= RoomVis (l, posView, N);
		sum += l.col.rgb * a * SphereLightCos (dot (N, L), l.dir.w < 1.5 ? l.att.w / d : 0.0);
	}
	if (!cabin) sum += LampLight (posView, N);
	return sum;
}

vec3 LocalLighting (vec3 posView, vec3 N, vec4 vis) { return LocalLighting(posView, N, vis, false); }
vec3 LocalLighting (vec3 posView, vec3 N) { return LocalLighting(posView, N, vec4(1.0)); }
