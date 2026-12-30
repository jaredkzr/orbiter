// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Ray traced lighting visibility, common definitions (RTLighting.cpp)

layout(local_size_x = 8, local_size_y = 8) in;

layout(set = 0, binding = 0) uniform sampler2D prepass;  // view normal (xyz), view depth (w; 0: none)
layout(set = 0, binding = 1) uniform sampler2D velocity; // screen motion since the last frame [uv]
layout(set = 0, binding = 10) uniform sampler2D material; // shading normal, roughness (negative: terrain), reflectivity
layout(set = 0, binding = 2, rgba16f) uniform image2D rawA;   // sun, ambient occlusion, planet light, view depth
layout(set = 0, binding = 3, rgba16f) uniform image2D rawL;     // local lights 0..3
layout(set = 0, binding = 4) uniform sampler2D histA;    // previous accumulation (w: view depth)
layout(set = 0, binding = 5) uniform sampler2D histL;
layout(set = 0, binding = 6, rgba16f) uniform image2D accA;   // this frame's accumulation
layout(set = 0, binding = 7, rgba16f) uniform image2D accL;
layout(set = 0, binding = 8, rgba16f) uniform writeonly image2D outA; // filtered (scene shaders)
layout(set = 0, binding = 9, rgba16f) uniform writeonly image2D outL;

// x: the samples in each signal's accumulation (at most 15), 4 bits each: sun, ambient occlusion, planet light, local lights 0..3; y: the normal, packed (for the filter: one small fetch per neighbour)
layout(set = 0, binding = 11) uniform usampler2D histN;   // the previous accumulation's
layout(set = 0, binding = 12, rg32ui) uniform uimage2D accN;   // this frame's

layout(push_constant) uniform Params {
	vec2 focal;    // projection factors fx, fy
	vec2 size;     // image size [pixels]
	vec2 jitter;   // projection jitter (NDC)
	float frame;   // frame counter (noise)
	float reset;   // 1: no valid history
	float aoRadius;   // [m]
	float aoMaxDist;  // ambient occlusion fades out up to this view depth [m]
	float sunRadius;  // angular radius of the sun [rad]
	float nLights;    // local lights with shadows
	float shadowCut;  // a local light bringing less light than this (scene units): no shadow ray (0: always one)
	float share;      // 1: inside a cabin: a pixel has one ray per frame at most (rays shared: rtlight_trace.comp)
	float nMoving;    // (share) things moving in the cabin in this frame, below
	float glow;       // (share) the local light, 1 .. 4, that is the glow outside the windows (rtlight_trace.comp WindowGlow); 0: none
	vec4 moving[4];   // their centre (view space) and reach [m]
} pc;

layout(constant_id = 3) const bool FOLLOW = true; // (temporal: shadows that move over what they fall on; ORBITER_VK_SHADOW_FOLLOW=0: as before)
layout(constant_id = 2) const bool LAMPS = true; // (temporal, filter: false: no local light whose shadow would be seen, all lit)

// whether a point (view space) of a cabin is near a thing that moves: its
// shadow and the ambient light about it change
bool NearMoving (vec3 P)
{
	const float SHADOW = 0.3; // [m] how far beyond it its shadow is looked for
	for (int i = 0; i < int (pc.nMoving); i++)
		if (distance (P, pc.moving[i].xyz) < pc.moving[i].w + SHADOW) return true;
	return false;
}

uint PackNormal (vec3 n)
{
	n /= abs (n.x) + abs (n.y) + abs (n.z);
	vec2 e = n.z >= 0.0 ? n.xy : (1.0 - abs (n.yx)) * vec2 (n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
	return packSnorm2x16 (e);
}

vec3 UnpackNormal (uint u)
{
	vec2 e = unpackSnorm2x16 (u);
	vec3 n = vec3 (e, 1.0 - abs (e.x) - abs (e.y));
	float t = max (-n.z, 0.0);
	n.xy += vec2 (n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
	return normalize (n);
}

// a signal without a sample in this frame (rawA; rawL: visibility is 0 or 1, never between)
const float NO_SAMPLE = -1.0, NO_SAMPLE_L = 0.5;
// accumulated sun (accA.x) of a surface that has had none: it faces away.
// Inside a cabin (shared rays) of any signal, and of its samples: its light
// does not reach the surface. Not a lit sample: at an edge, which the anti-
// aliasing's jitter puts now on this face and now on the next, the one beside
// it took it over, and the sun shone on it through the hull (white dashes
// along the panels' edges)
const float NO_SUN = 2.0;

vec3 ViewPos (vec2 pix, float z)
{
	vec2 ndc = pix / pc.size * 2.0 - 1.0 - pc.jitter;
	return vec3 (ndc.x * z / pc.focal.x, -ndc.y * z / pc.focal.y, z);
}

// The pixel q in the last frame of what is at p now (depth z, normal N), false
// if that was not to be seen. Shared rays need a history of many frames: from
// the nearest pixel, it would never follow a picture that moves by less than
// half a pixel a frame, its shadows staying behind; so one of the neighbours,
// by chance, as often as it is near: on average the history moves as the
// picture does (at rest it is p). A surface that faces another way is not
// taken for it, or the dark of a seam would spread (at rest it stays where it
// is, and at edges, which the anti-aliasing's jitter moves, the test would fail
// again and again)
bool LastPixel (sampler2D velocity, sampler2D histA, usampler2D histN, ivec2 p, float z, vec3 N, out ivec2 q)
{
	vec2 motion = texelFetch (velocity, p, 0).xy * pc.size;
	vec2 at = vec2 (p) - motion;
	vec2 r = vec2 (0.5);
	bool walk = pc.share > 0.5 && dot (motion, motion) > 0.02 * 0.02; // [pixels]
	if (walk) {
		float n = fract (52.9829189 * fract (dot (vec2 (p), vec2 (0.06711056, 0.00583715))));
		r = clamp (fract (n + pc.frame * vec2 (0.75487767, 0.56984029)), 0.01, 0.99);
	}
	for (int i = walk ? 0 : 1; i < 2; i++) {
		q = ivec2 (floor (at + (i == 0 ? r : vec2 (0.5))));
		if (any (lessThan (q, ivec2 (0))) || any (greaterThanEqual (q, ivec2 (pc.size)))) continue;
		// (the history's depth is that of the previous frame: a tolerance for motion)
		if (abs (texelFetch (histA, q, 0).w - z) >= 0.04 * z + 0.05) continue;
		if (!walk || dot (UnpackNormal (texelFetch (histN, q, 0).y), N) > 0.9) return true;
	}
	return false;
}
