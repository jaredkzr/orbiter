// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Vapour about a fast ship (ShockWaves.cpp): where the air speeds up round
// the hull its pressure and temperature fall, and moist air clouds over.
// - near Mach 1: from the ship's widest part a skirt widening aft, ended as
//   if cut by the shock standing behind it (the vapour cone)
// - in a hard turn: a sheet over the wings' upper side

#version 450
#extension GL_GOOGLE_include_directive : require
#include "shock_ray.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out float outReactive;

float Noise (vec3 p) { return textureLod (detailNoise, p, 0.0).r; }

float Density (vec3 q, vec4 A)
{
	vec4 E = Env (q.xy);
	float t = pc.box.w, rho = 0.0;
	if (pc.look.x > 0.0) {
		// (the skirt's front leans back from the hull's shoulder, its end is a disc)
		float sEnd = mix (A.w, A.y, 0.75) + 0.12 * E.a, x = q.z - (A.w - 0.25 + 0.95 * E.a);
		float y = sEnd - q.z;
		float n = Noise (vec3 (q.xy * 0.55, q.z * 0.2 - 1.7 * t)) + 0.5 * Noise (vec3 (q.xy * 1.6, q.z * 0.5 - 4.1 * t)) - 0.72;
		float len = max (sEnd - A.w, 0.1);
		rho += pc.look.x * smoothstep (0.0, 0.35 * len, x + 0.5 * len * n) * smoothstep (0.0, 0.05, y + 0.06 * n) * exp (-2.6 * E.a * E.a - 0.5 * E.a) * mix (0.45, 1.0, smoothstep (0.0, 0.15, E.a)) * (0.75 + 0.9 * n);
	}
	if (pc.look.y > 0.0 && all (lessThan (abs (q.xy), vec2 (FLOW_W * 0.98)))) {
		int k = int (pc.tile.x);
		vec2 uv = (q.xy / FLOW_W * 0.5 + 0.5) * float (FLOW_TILE);
		float sB = -texelFetch (flowMap, ivec2 (k % TILES_N, k / TILES_N) * FLOW_TILE + ivec2 (uv), 0).g;
		float v = q.z - sB;
		if (sB > -500.0 && v > 0.0) {
			float h = v * max (pc.misc.y, 0.08); // (above the wing)
			float n = Noise (vec3 (q.xy * 0.9, q.z * 0.25 - 2.3 * t));
			rho += pc.look.y * exp (-h / 0.045) * smoothstep (0.30, 0.62, n + 0.12) * smoothstep (0.15, 0.6, length (q.xy - stats[k].b.xy) / max (A.z, 0.1));
		}
	}
	return max (rho, 0.0);
}

void main ()
{
	vec3 o, dq, dir;
	float t0, t1;
	if (!ShockRay (o, dq, dir, t0, t1)) discard;
	vec4 A = stats[int (pc.tile.x)].a;
	if (stats[int (pc.tile.x)].b.w < 0.5) discard;
	float size = pc.tile.z;
	int n = clamp (int (ceil ((t1 - t0) / size / 0.05)), 6, 56);
	float dt = (t1 - t0) / float (n), jit = ShockJitter ();
	vec3 sun = mat3 (pc.toFlow) * frame.sunDir.xyz * size; // (sizes)
	const float K = 4.5; // extinction [1/size] at density 1
	float T = 1.0, L = 0.0;
	for (int i = 0; i < n && T > 0.02; i++) {
		vec3 q = o + dq * (t0 + (float (i) + jit) * dt);
		float d = Density (q, A);
		if (d < 1e-3) continue;
		float od = K * (0.12 * Density (q + sun * 0.06, A) + 0.25 * Density (q + sun * 0.25, A));
		float a = 1.0 - exp (-K * d * dt / size);
		L += T * a * (0.75 * exp (-od) + 0.25 * exp (-0.25 * od));
		T *= 1.0 - a;
	}
	float cov = 1.0 - T;
	if (cov < 2e-3) discard;
	float mu = dot (dir, frame.sunDir.xyz), g = 0.6;
	float ph = 0.7 + 0.3 * min ((1.0 - g * g) / pow (1.0 + g * g - 2.0 * g * mu, 1.5), 4.0); // (droplets: bright towards the sun)
	vec3 c = frame.sunColor.rgb * (pc.look.z * 0.8 * ph * L) + frame.ambient.rgb * cov;
	outColor = vec4 (PreExp (c), cov);
	outReactive = 0.8 * cov;
}
