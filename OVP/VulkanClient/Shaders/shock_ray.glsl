// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Shock waves (ShockWaves.cpp): the ray through a pixel in a ship's flow
// frame, for the passes over the box around it (plasma_vol.vert)

#include "frame.glsl"
#include "shock.glsl"

layout(set = 1, binding = 0) uniform sampler2D envMap;
layout(set = 1, binding = 1) uniform sampler2D flowMap;
layout(set = 1, binding = 2) uniform sampler2D prepass;    // view depth (w; 0: none)
layout(set = 1, binding = 3) uniform sampler2D source;     // the scene behind
layout(set = 1, binding = 4) uniform sampler3D detailNoise;
layout(set = 1, binding = 5, std430) readonly buffer Points { ShockStats stats[TILES]; };

layout(push_constant) uniform Draw {
	mat4 toFlow;  // view -> flow frame
	vec4 tile;    // tile, beta, size [m], the box's half width
	vec4 box;     // s: start, -, end; time [s]
	vec4 look;    // refraction: displacement [pixels], shading, a front's least width [1/m of distance], -
	              // vapour: the cone's density, the wings', sunlight, -
	vec4 misc;    // jitter frame, the flow's incidence on the wing (sine), -, -
} pc;

layout(location = 0) in vec3 vPos;

vec4 Env (vec2 xy)
{
	const float H = 0.5 / float (ENV_TILE);
	vec2 uv = clamp (EnvWarp (xy) * 0.5 + 0.5, H, 1.0 - H);
	int t = int (pc.tile.x);
	return textureLod (envMap, (vec2 (t % TILES_N, t / TILES_N) + uv) / float (TILES_N), 0.0);
}

// false: nothing of the box on this pixel's ray; o + dq t (t in m), from t0 to t1
float boxEnd;   // where the ray leaves the box [m], whatever is in it
float Depth (vec2 px) { return texelFetch (prepass, clamp (ivec2 (px), ivec2 (0), textureSize (prepass, 0) - 1), 0).w; }

bool ShockRay (out vec3 o, out vec3 dq, out vec3 dir, out float t0, out float t1)
{
	dir = normalize (vPos);
	o = (pc.toFlow * vec4 (0.0, 0.0, 0.0, 1.0)).xyz;
	dq = mat3 (pc.toFlow) * dir;
	float W = pc.tile.w;
	vec3 inv = 1.0 / mix (dq, vec3 (1e-12), lessThan (abs (dq), vec3 (1e-12)));
	vec3 ta = (vec3 (-W, -W, pc.box.x) - o) * inv, tb = (vec3 (W, W, pc.box.z) - o) * inv;
	vec3 lo = min (ta, tb), hi = max (ta, tb);
	float tIn = max (max (lo.x, lo.y), lo.z), tOut = min (min (hi.x, hi.y), hi.z);
	t0 = max (tIn, 0.0), t1 = boxEnd = tOut;
	if (tOut <= t0 || length (vPos) < 0.5 * (tIn + tOut)) return false; // (each pixel once: the box's far side)
	float z = Depth (gl_FragCoord.xy);
	if (z > 0.0) t1 = min (t1, z / dir.z);
	return t1 > t0;
}

float ShockJitter () { return fract (52.9829189 * fract (dot (gl_FragCoord.xy + pc.misc.x * 5.588238, vec2 (0.06711056, 0.00583715)))); }
