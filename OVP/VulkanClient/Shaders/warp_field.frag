// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The field about a ship under way on its warp drive (WarpField.cpp), over a
// copy of the scene. Places in its frame: x, y across the course, z along it,
// in units of the ship's size.
// - a thin shell, an ellipsoid: what lies behind it is seen bent near its rim,
//   and the rim glows, more so ahead
// - threads of light on cylinders about the course, each a dash with a bright
//   head that runs aft

#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

layout(set = 1, binding = 0) uniform sampler2D prepass;    // view depth (w; 0: none)
layout(set = 1, binding = 1) uniform sampler2D source;     // the scene behind

layout(push_constant) uniform Draw {
	mat4 toField; // view -> field
	vec4 shape;   // the shell's half axes across and along; size [m]; the box's half width
	vec4 box;     // z: start, -, end; how far the threads have run
	vec4 look;    // the rim's displacement [pixels], its light, the threads' light, how many of them
	vec4 misc;
} pc;

layout(location = 0) in vec3 vPos;
layout(location = 0) out vec4 outColor;
layout(location = 1) out float outReactive;

const vec3 BLUE = vec3 (0.30, 0.62, 1.0), PALE = vec3 (0.80, 0.91, 1.0);

float Depth (vec2 px) { return texelFetch (prepass, clamp (ivec2 (px), ivec2 (0), textureSize (prepass, 0) - 1), 0).w; }
float Hash (vec3 p) { p = fract (p * vec3 (0.1031, 0.1030, 0.0973)); p += dot (p, p.yzx + 33.33); return fract ((p.x + p.y) * p.z); }

// the threads of a cylinder of this radius, at a place on it; px: a pixel there [sizes]
vec3 Threads (vec3 q, float r, float layer, float px)
{
	const float CELLS = floor (26.0 * r), LEN = 5.0;
	float a = atan (q.y, q.x) / 6.2831853 + 0.5, x = a * CELLS, cell = floor (x);
	vec3 sum = vec3 (0.0);
	float own = Hash (vec3 (cell, layer, 3.0));
	float z = (q.z + pc.box.w * (0.8 + 0.4 * own)) / LEN + 7.0 * own, n = floor (z), f = z - n; // (they run aft: -z)
	if (Hash (vec3 (cell, n, layer)) > pc.look.w) return sum;
	float at = 0.2 + 0.6 * Hash (vec3 (n, cell, layer + 9.0)), d = abs (x - cell - at) * 6.2831853 * r / CELLS;
	float w = 0.0028, e = max (w, 0.75 * px), line = exp (-d * d / (e * e)) * w / e;
	float len = 0.35 + 0.5 * Hash (vec3 (cell, n, layer + 5.0)), u = f / len;   // 0: the head (aft), 1: the tail's end
	if (u > 1.0) return sum;
	float dash = smoothstep (0.0, 0.04, u) * pow (1.0 - u, 1.7);
	return mix (BLUE, PALE, pow (1.0 - u, 4.0)) * (line * dash * (0.4 + 0.6 * own));
}

void main ()
{
	vec3 dir = normalize (vPos), o = (pc.toField * vec4 (0.0, 0.0, 0.0, 1.0)).xyz, dq = mat3 (pc.toField) * dir; // (t in m)
	float W = pc.shape.w, size = pc.shape.z;
	vec3 inv = 1.0 / mix (dq, vec3 (1e-12), lessThan (abs (dq), vec3 (1e-12)));
	vec3 ta = (vec3 (-W, -W, pc.box.x) - o) * inv, tb = (vec3 (W, W, pc.box.z) - o) * inv, lo = min (ta, tb), hi = max (ta, tb);
	float tIn = max (max (lo.x, lo.y), lo.z), tOut = min (min (hi.x, hi.y), hi.z);
	if (tOut <= max (tIn, 0.0) || length (vPos) < 0.5 * (tIn + tOut)) discard; // (each pixel once: the box's far side)
	float z0 = Depth (gl_FragCoord.xy), solid = z0 > 0.0 ? z0 / dir.z : 1e30;
	float pix = 2.0 / (abs (frame.proj[1][1]) * frame.jitter.w); // (a pixel's angle)

	// the shell: how near the ray passes to its middle, as a part of its radius
	vec3 ax = vec3 (pc.shape.xx, pc.shape.y), os = o / ax, ds = dq / ax;
	float a2 = dot (ds, ds), tc = -dot (os, ds) / a2;
	vec3 near_ = os + ds * tc;
	float b = length (near_), out_ = smoothstep (1.0, 1.4, length (os)); // (0: seen from within)
	vec2 px = vec2 (0.0);
	float rim = 0.0;
	if (tc > 0.0 && b < 1.3 && out_ > 0.0) {
		float back = tc + sqrt (max (1.0 - b * b, 0.0) / a2);
		if (solid > back && pc.look.x > 0.0) {
			// its normal there, across the view
			vec3 n = transpose (mat3 (pc.toField)) * (near_ / ax) * size;
			vec2 m = vec2 (n.x, -n.y);
			m /= max (length (m), 1e-6);
			px = m * (pc.look.x * out_ * smoothstep (0.62, 0.97, b) * (1.0 - smoothstep (0.97, 1.03, b)));
			float z1 = Depth (gl_FragCoord.xy + px);
			if (z1 > 0.0 && z1 / dir.z < back) px = vec2 (0.0); // (nothing of the ship drawn out over the sky)
		}
		// (the ring, the wings stand before the far side of it, behind the near one: half its light)
		float seen = solid > back ? 1.0 : solid > tc ? 0.75 : 0.5;
		float e = b < 1.0 ? exp (-(1.0 - b) / 0.017) : exp (-(b - 1.0) / max (0.006, 1.2 * pix * length (o) / pc.shape.x));
		float ahead = 0.06 + 0.94 * pow (smoothstep (-0.7, 1.0, near_.z / max (b, 1e-4)), 1.6);
		float ang = atan (near_.y, near_.x);
		float swell = 0.86 + 0.14 * sin (3.0 * ang + 5.0 * near_.z + 0.8 * pc.box.w);
		rim = pc.look.y * out_ * seen * ahead * swell * (e + 0.035 * smoothstep (0.55, 1.0, b) * step (b, 1.0));
	}
	vec3 c = textureLod (source, (gl_FragCoord.xy + px) / vec2 (textureSize (source, 0)), 0.0).rgb;
	c += rim * mix (BLUE, PALE, 0.25);

	// the threads
	vec3 th = vec3 (0.0);
	float A = dot (dq.xy, dq.xy), B = dot (o.xy, dq.xy);
	for (int i = 0; i < 4 && A > 1e-12; i++) {
		float r = 1.35 + 0.55 * float (i), C = dot (o.xy, o.xy) - r * r, D = B * B - A * C;
		if (D <= 0.0) continue;
		D = sqrt (D);
		for (int k = 0; k < 2; k++) {
			float t = (k == 0 ? -B - D : -B + D) / A;
			if (t < 0.5 || t > solid) continue;
			vec3 q = o + dq * t;
			float fade = smoothstep (pc.box.x, 0.6 * pc.box.x, q.z) * (1.0 - smoothstep (0.45 * pc.box.z, pc.box.z, q.z));
			if (fade <= 0.0) continue;
			float slant = max (abs (dot (q.xy, dq.xy)) / (r * sqrt (A)), 0.05); // (a wall seen edge on: a pixel covers more of it)
			th += Threads (q, r, float (i), pix * t / size / slant) * fade * smoothstep (1.5, 5.5, t / size) * (1.0 - 0.15 * float (i));
		}
	}
	c += th * pc.look.z * 6.0;
	outColor = vec4 (PreExpCap (c), 1.0);
	outReactive = clamp (0.06 * length (px) + 3.0 * max (th.r, max (th.g, th.b)), 0.0, 0.8);
}
