// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Ray traced lighting visibility, common definitions (RTLighting.cpp)

layout(local_size_x = 8, local_size_y = 8) in;

layout(set = 0, binding = 0) uniform sampler2D prepass;  // view normal (xyz), view depth (w; 0: none)
layout(set = 0, binding = 1) uniform sampler2D velocity; // screen motion since the last frame [uv]
layout(set = 0, binding = 10) uniform sampler2D material; // shading normal, roughness (negative: terrain), reflectivity
layout(set = 0, binding = 2, rgba16f) uniform image2D rawA;   // sun, ambient occlusion, planet light, -
layout(set = 0, binding = 3, rgba8) uniform image2D rawL;     // local lights 0..3
layout(set = 0, binding = 4) uniform sampler2D histA;    // previous accumulation (w: view depth)
layout(set = 0, binding = 5) uniform sampler2D histL;
layout(set = 0, binding = 6, rgba16f) uniform image2D accA;   // this frame's accumulation
layout(set = 0, binding = 7, rgba8) uniform image2D accL;
layout(set = 0, binding = 8, rgba16f) uniform writeonly image2D outA; // filtered (scene shaders)
layout(set = 0, binding = 9, rgba8) uniform writeonly image2D outL;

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
	float pad_;
	vec4 moving[4];   // their centre (view space) and reach [m]
} pc;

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

vec3 ViewPos (vec2 pix, float z)
{
	vec2 ndc = pix / pc.size * 2.0 - 1.0 - pc.jitter;
	return vec3 (ndc.x * z / pc.focal.x, -ndc.y * z / pc.focal.y, z);
}
