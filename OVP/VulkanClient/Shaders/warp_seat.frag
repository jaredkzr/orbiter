// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The warp field as it is seen from within the ship (WarpField.cpp): threads
// of light come out of the course ahead and run past the windows, and a faint
// light stands round the course, dimmer at the course itself. Added to the
// scene, only where nothing of the cabin is before it. Places in the field's
// frame as in warp_field.frag.

#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

layout(set = 1, binding = 0) uniform sampler2D prepass;    // view depth (w; 0: none)

layout(push_constant) uniform Draw {
	mat4 toField; // view -> field
	vec4 shape;   // -, -; size [m]; the box's half width
	vec4 box;     // z: start, -, end; how far the threads have run
	vec4 look;    // the threads' width [of the view's height], the light round the course, the threads' light, how many of them
	vec4 misc;
} pc;

layout(location = 0) in vec3 vPos;
layout(location = 0) out vec4 outColor;
layout(location = 1) out float outReactive;

const vec3 BLUE = vec3 (0.30, 0.62, 1.0), PALE = vec3 (0.80, 0.91, 1.0);

float Hash (vec3 p) { p = fract (p * vec3 (0.1031, 0.1030, 0.0973)); p += dot (p, p.yzx + 33.33); return fract ((p.x + p.y) * p.z); }

void main ()
{
	vec3 dir = normalize (vPos), o = (pc.toField * vec4 (0.0, 0.0, 0.0, 1.0)).xyz, dq = mat3 (pc.toField) * dir;
	float size = pc.shape.z;
	vec3 to = (mix (vec3 (-pc.shape.w, -pc.shape.w, pc.box.x), vec3 (pc.shape.w, pc.shape.w, pc.box.z), greaterThan (dq, vec3 (0.0))) - o)
		/ mix (dq, vec3 (1e-12), lessThan (abs (dq), vec3 (1e-12)));
	if (length (vPos) < 0.9 * min (to.x, min (to.y, to.z))) discard; // (each pixel once)
	float z0 = texelFetch (prepass, clamp (ivec2 (gl_FragCoord.xy), ivec2 (0), textureSize (prepass, 0) - 1), 0).w;
	if (z0 > 0.0 && z0 / dir.z < 2.0 * size) discard; // (the cabin, the ship's nose)
	float solid = z0 > 0.0 ? z0 / dir.z : 1e30;

	vec3 w = dq * size; // (a unit vector, z along the course)
	float off = acos (clamp (w.z, -1.0, 1.0));
	// the light round the course
	float glow = (0.55 + 0.45 * smoothstep (0.0, 0.2, off)) * exp (-off / 0.30);
	vec3 c = BLUE * (glow * pc.look.y * (0.94 + 0.06 * sin (0.35 * pc.box.w + 3.0 * atan (w.y, w.x))));

	float pix = 2.0 / (abs (frame.proj[1][1]) * frame.jitter.w), wide = pc.look.x * 2.0 / abs (frame.proj[1][1]); // (angles)
	float A = dot (dq.xy, dq.xy), B = dot (o.xy, dq.xy), r = 1.9, most = 0.0;
	vec3 th = vec3 (0.0);
	for (int i = 0; i < 6 && A > 1e-12; i++, r *= 1.32) {
		float D = B * B - A * (dot (o.xy, o.xy) - r * r);
		if (D <= 0.0) continue;
		float t = (sqrt (D) - B) / A;
		if (t > solid) continue;
		vec3 q = o + dq * t;
		float fade = smoothstep (pc.box.x, 0.4 * pc.box.x, q.z) * (1.0 - smoothstep (0.5 * pc.box.z, pc.box.z, q.z));
		if (fade <= 0.0) continue;
		const float CELLS = 34.0, LEN = 16.0;
		float layer = float (i), x = (atan (q.y, q.x) / 6.2831853 + 0.5) * CELLS, cell = floor (x), own = Hash (vec3 (cell, layer, 3.0));
		float z = (q.z + pc.box.w * (0.75 + 0.5 * own)) / LEN + 7.0 * own, n = floor (z), f = z - n; // (they run aft: -z)
		if (Hash (vec3 (cell, n, layer)) > pc.look.w) continue;
		float at = 0.2 + 0.6 * Hash (vec3 (n, cell, layer + 9.0));
		float d = abs (x - cell - at) * 6.2831853 / CELLS * r * size / t;   // (as an angle across it)
		float wd = wide * (0.6 + 0.8 * own) * clamp (9.0 * size / t, 0.45, 1.6), e = max (wd, 0.8 * pix);
		float len = 0.35 + 0.55 * Hash (vec3 (cell, n, layer + 5.0)), u = f / len; // 0: the head, 1: the tail's end
		if (u > 1.0) continue;
		float dash = smoothstep (0.0, 0.05, u) * pow (1.0 - u, 1.4);
		th += mix (BLUE, PALE, pow (1.0 - u, 3.0)) * (exp (-d * d / (e * e)) * wd / e * dash * fade * (0.45 + 0.55 * own));
	}
	c += th * pc.look.z;
	outColor = vec4 (PreExpCap (c), 1.0);
	outReactive = clamp (2.5 * max (th.r, max (th.g, th.b)), 0.0, 0.8);
}
