// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Shock waves (ShockWaves.cpp): air is denser behind a shock and bends the
// light of what lies behind it. The density's change across the flow is
// summed along the pixel's ray over the three shocks' surfaces (shock_env.comp):
// at each it jumps, then falls off behind it (the expansion round the hull),
// so a ray along a surface is bent the most - the waves are seen as lines
// where they are met edge-on. A front is thinner than the steps: over a step
// the sum is taken in closed form. The background is drawn from a copy of
// the scene; where the light is gathered or spread the line is a little
// brighter or darker (a shadowgraph's), which shows it on an even sky

#version 450
#extension GL_GOOGLE_include_directive : require
#include "shock_ray.glsl"

layout(location = 0) out vec4 outColor;
layout(location = 1) out float outReactive;

// the density behind a front, x behind it (width w)
vec3 Rho (vec3 x, float w)
{
	const float L = 0.45; // [sizes]
	return smoothstep (vec3 (-w), vec3 (w), x) * exp (-max (x, vec3 (0.0)) / L);
}

void main ()
{
	vec3 o, dq, dir;
	float t0, t1;
	if (!ShockRay (o, dq, dir, t0, t1)) discard;
	float size = pc.tile.z;
	// steps finest where the ray passes the ship
	float a2 = dot (dq.xy, dq.xy), tc = a2 > 1e-12 ? clamp (-dot (o.xy, dq.xy) / a2, t0, t1) : t0;
	const int N = 44;
	float k = 0.35 * size, u0 = -asinh ((tc - t0) / k), u1 = asinh ((t1 - tc) / k), du = (u1 - u0) / float (N);
	float w = max (0.02, pc.look.z * tc / size);
	const vec3 AMP = vec3 (1.0, 0.6, 0.55);
	vec3 G = vec3 (0.0);
	float tp = t0;
	vec3 q = o + dq * tp;
	vec4 E = Env (q.xy);
	vec3 F = q.zzz - E.rgb, R = Rho (F, w);
	vec2 qp = q.xy;
	for (int i = 1; i <= N; i++) {
		float t = i == N ? t1 : tc + k * sinh (u0 + du * float (i)), len = (t - tp) / size;
		vec3 qe = o + dq * t;
		vec4 Ee = Env (qe.xy);
		// near a front: smaller steps (one touched between two steps was missed: stripes)
		vec3 near = min (abs (F), abs (qe.zzz - Ee.rgb));
		bool fine = any (lessThan (near, vec3 (0.6 * (1.0 + pc.tile.y) * len + w)));
		int M = fine ? clamp (int (ceil (len / w * 1.5)), 2, 10) : 1;
		float ta = tp;
		for (int j = 1; j <= M; j++) {
			float tj = mix (ta, t, float (j) / float (M));
			vec3 qn = j == M ? qe : o + dq * tj;
			vec4 En = j == M ? Ee : Env (qn.xy);
			vec3 Fn = qn.zzz - En.rgb, Rn = Rho (Fn, w), dR = Rn - R;
			if (any (greaterThan (abs (dR), vec3 (1e-3)))) {
				vec3 dF = Fn - F;
				// (a ray along the front: the slope there instead of the difference)
				vec3 g = dR / (sign (dF) * max (abs (dF), vec3 (0.05 * w)) + vec3 (equal (dF, vec3 (0.0))) * w) * ((tj - tp) / size);
				// fades outwards (a wave weakens as it spreads) and before the box's end
				vec2 m = 0.5 * (qp + qn.xy);
				float d = 0.5 * (E.a + En.a), sm = 0.5 * (q.z + qn.z);
				g *= AMP * pow (1.0 + d / 0.5, -0.75) * (1.0 - smoothstep (0.45, 0.95, length (m) / pc.tile.w)) * (1.0 - smoothstep (0.7 * pc.box.z, pc.box.z, sm));
				// the surfaces' normals: (-grad S, 1)
				const float H = 0.04;
				vec3 gx = (Env (m + vec2 (H, 0.0)).rgb - Env (m - vec2 (H, 0.0)).rgb) / (2.0 * H);
				vec3 gy = (Env (m + vec2 (0.0, H)).rgb - Env (m - vec2 (0.0, H)).rgb) / (2.0 * H);
				G += vec3 (-dot (g, gx), -dot (g, gy), g.x + g.y + g.z);
			}
			tp = tj, q = qn, E = En, F = Fn, R = Rn, qp = qn.xy;
		}
	}
	// to the view (toFlow: a rotation, scaled by 1/size), across the ray
	vec3 V = transpose (mat3 (pc.toFlow)) * size * G;
	V -= dir * dot (V, dir);
	vec2 off = vec2 (V.x, -V.y);
	float l = length (off);
	if (l < 2e-3) discard;
	off *= 1.0 / (1.0 + 0.25 * l); // (grazing rays: held)
	vec2 px = off * pc.look.x;
	// the ship itself hardly bent, nor drawn out over the sky beside it: its
	// edges stay straight (its own waves lie close about it)
	float end = boxEnd * dir.z, z0 = Depth (gl_FragCoord.xy), z1 = Depth (gl_FragCoord.xy + px);
	bool own = z0 > 0.0 && z0 < end;
	if (own) px *= 0.12;
	else if (z1 > 0.0 && z1 < end) px = vec2 (0.0);
	vec2 sz = vec2 (textureSize (source, 0));
	vec3 c = textureLod (source, clamp ((gl_FragCoord.xy + px) / sz, vec2 (0.0), vec2 (1.0)), 0.0).rgb;
	// light gathered and spread: the displacement's divergence
	float dv = dFdx (off.x) + dFdy (off.y);
	c *= 1.0 + pc.look.y * clamp (-4.0 * dv, -1.0, 1.0);
	outColor = vec4 (c, 1.0);
	outReactive = clamp (0.25 * length (px), 0.0, 0.6);
}
