// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The trail of a reentry (ReentryTrail.cpp): a ribbon facing the camera, an
// instance for each stretch from one of its points to the next

#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"
#include "gashue.glsl"

layout(push_constant) uniform Trail { vec4 centre; } pc; // the planet's centre (view), the camera's way from picture to picture [m]

layout(location = 0) in vec4 aPos;   // the point (view), the trail's radius [m]
layout(location = 1) in vec4 aTan;   // along the trail (view), how far along it [m]
layout(location = 2) in vec4 aLight; // through the air (rgb), its strength
layout(location = 3) in vec4 aAge;   // [s], its life, its bright part's, 1: joined to the next
layout(location = 4) in vec4 bPos;   // (the next point)
layout(location = 5) in vec4 bTan;
layout(location = 6) in vec4 bLight;
layout(location = 7) in vec4 bAge;

layout(location = 0) out vec3 vPos;
layout(location = 1) out vec4 vLight;
layout(location = 2) out vec4 vAge;   // age, life, bright part's [s], how far along the trail [m]
layout(location = 3) out vec4 vAcross; // the ribbon's side, the line of sight: (up, across) in the air
layout(location = 4) out vec4 vSize;  // across it [radii], radius, a pixel there [m], along it a metre of the line of sight [m]

const float WRAP = 7.0 * 131072.0;
const float OUT = 2.2; // the ribbon's half width [radii]

void main ()
{
	bool next = gl_VertexIndex >= 2;
	float side = (gl_VertexIndex & 1) != 0 ? 1.0 : -1.0;
	vec4 P = next ? bPos : aPos, T = next ? bTan : aTan, A = next ? bAge : aAge;
	vLight = next ? bLight : aLight;
	if (next && bTan.w < aTan.w) T.w += WRAP;
	vec3 p = P.xyz, t = T.xyz;
	float w = P.w, d = max (length (p), 1e-3);
	vec3 e = p / d;
	vec3 s = cross (t, e);
	float sl = length (s);
	s = sl > 1e-4 ? s / sl : normalize (cross (e, abs (e.y) < 0.9 ? vec3 (0.0, 1.0, 0.0) : vec3 (1.0, 0.0, 0.0)));
	// (at least some pixels across, fainter for it: from hundreds of
	// kilometres its bright young part is a line. Not at the ship: the
	// trail would get brighter behind it)
	float px = 2.0 * d / (abs (frame.proj[1][1]) * max (frame.jitter.w, 1.0));
	float wm = max (w, 3.2 * px), k = max (sqrt (w / wm), mix (1.0, 0.7, smoothstep (0.0, 0.6, A.x / A.z)));
	// (seen along it: brighter, a longer way through the gas. But not down its
	// axis: kilometres of it fall on one spot there, a bright star behind the ship)
	k *= smoothstep (0.08, 0.55, sl) / max (sl, 0.4);
	// (held at night as the gas around the ship; faint by day)
	// (but for its first kilometres: there it goes on from that gas)
	float DAY = mix (0.09, 0.08, smoothstep (0.0, 0.2, A.x / A.z));
	vLight.a *= k * DAY * GasHold (frame.camera.y * 4.0 * DAY, 1.0);
	vec3 q = p + s * (side * OUT * wm);
	vPos = q;
	// (what is in the trail is fixed in the air: not turned with the ribbon)
	vec3 u = p - pc.centre.xyz;
	u = normalize (u - t * dot (u, t));
	vec3 a = cross (t, u);
	vec3 c = e - t * dot (e, t);
	c = sl > 1e-3 ? c / sl : u;
	vAcross = vec4 (dot (s, u), dot (s, a), dot (c, u), dot (c, a));
	vAge = vec4 (A.xyz, T.w);
	vSize = vec4 (side * OUT, wm, px, dot (e, t) / max (sl, 0.25));
	gl_Position = aAge.w > 0.5 ? frame.proj * RelApparent (vec4 (q, 1.0)) : vec4 (0.0, 0.0, -1.0, 1.0);
}
