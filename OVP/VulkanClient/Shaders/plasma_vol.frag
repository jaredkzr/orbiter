// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Reentry plasma volume (Plasma.cpp): the ray through the pixel marched
// through the box around a heated vessel, up to the opaque scene (the
// prepass depth), in the flow's frame (x, y across, s downstream, units of
// the vessel's size), the gas's emission from the vessel's field (its
// outline seen from upstream, plasma_jfa.comp):
// - the shock layer ahead of the windward surface, wrapping round its
//   outline: white-yellow at the hull, orange, red-pink, a little violet at
//   its outer edge; brighter where the flow meets the surface head-on
// - the sheets of hot gas peeling off the outline and streaming
//   downstream, widening, drifting outwards, cooling to a red-pink and
//   magenta and fading over some vessel sizes
// - the dim lee wake behind the hull
// - streaks along the flow, new every few pictures (it goes at km/s)
// The near part (the vessel and its sheets) marched finely, the far part
// (the wake) coarsely. Additive, with the reactive mask.

#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"
#include "gashue.glsl"

layout(constant_id = 0) const bool INSIDE = false; // the camera within the vessel: the gas past its windows

layout(set = 1, binding = 0) uniform sampler2D fieldTex;   // r: distance to the outline, g, b: windward, leeward s, a: incidence
layout(set = 1, binding = 1) uniform sampler2D prepass;    // view depth (w; 0: none)
layout(set = 1, binding = 2) uniform sampler3D detailNoise;

layout(push_constant) uniform Draw {
	mat4 toFlow;  // view -> flow frame
	vec4 tile;    // atlas offset (uv), tile scale (uv), the box's half width
	vec4 box;     // s: start, the streaks' contrast (0 .. 1), end; their phase (mod 1)
	vec4 look;    // glow, the streaks' phase along the flow [1/size], shock layer thickness, size [m]
	vec4 misc;    // jitter frame (mod 64), sheet length, wake length, intensity
} pc;

layout(location = 0) in vec3 vPos;
layout(location = 0) out vec4 outColor;
layout(location = 1) out float outReactive;

vec4 Field (vec2 xy)
{
	const float H = 0.5 / 256.0;
	vec2 uv = clamp (xy / pc.tile.w * 0.5 + 0.5, H, 1.0 - H);
	return textureLod (fieldTex, pc.tile.xy + uv * pc.tile.z, 0.0);
}

// the gas's colour by its place in the layer: 0 at the hull (white-yellow),
// orange, red-pink through most of it, 1 at its outer edge (magenta-violet:
// thin and faint) - as Starship's onboard views show it
vec3 Ramp (float c)
{
	const vec3 A[5] = vec3[5] (vec3 (1.00, 0.62, 0.22), vec3 (1.00, 0.20, 0.07), vec3 (1.00, 0.10, 0.14),
		vec3 (0.95, 0.07, 0.26), vec3 (0.45, 0.08, 0.50));
	c = clamp (c, 0.0, 1.0) * 4.0;
	int i = min (int (c), 3);
	return mix (A[i], A[i + 1], c - float (i));
}

const float MEAN = 0.475; // (the detail noise's)

// a layer of streaks of the gas rushing past: p across the flow, x along it
// [sizes], n the layer's rate: 2.6 n new streaks a second at Mach 20. The gas
// goes some 120 m between two pictures, so its streaks are hundreds of metres
// long: whole over the view, nothing in them to follow, only their brightness
// and width new every few hundredths of a second.
// (Cut askew through the noise, across (2, 3, 6): it repeats only after 28 of
// its cycles, and does not slide sideways)
float Layer (vec2 p, float x, float n)
{
	const mat3 M = mat3 (6.0, 2.0, -3.0, 3.0, -6.0, 2.0, 2.0, 3.0, 6.0) / 7.0;
	return textureLod (detailNoise, M * vec3 (p, 7.0 * n * (x * pc.look.y - pc.box.w)), 0.0).r;
}

// the streaks from outside (0.2 .. 3, mean about 1)
float Streaks (vec3 q)
{
	// (the broad ones less themselves to the side: over the gas as a whole it
	// cancels, its light stays calm)
	float n = Layer (q.xy, q.z, 3.0) - Layer (q.xy + vec2 (0.45, 0.27), q.z, 3.0);
	float m = Layer (q.xy * 2.0 + 0.37, q.z, 7.0) - MEAN;
	return clamp (1.0 + 0.8 * pc.box.y * n, 0.45, 1.7) * clamp (1.0 + 3.5 * pc.box.y * m, 0.4, 2.0);
}

vec3 Emit (vec3 q)
{
	vec4 F = Field (q.xy);
	float d = F.r, sF = F.g, sB = F.b, ci = F.a;
	float s = q.z;
	float glow = pc.look.x, D = pc.look.z;
	float Lc = pc.misc.y, Lw = pc.misc.z;
	float px = 2.0 * pc.tile.w / 256.0;
	float shift = 0.3 * (1.0 - glow); // (a faint glow: no white-hot core, pink and magenta)

	// the shock layer: ahead of the windward surface (its thickness along
	// the normal), wrapping round the outline
	const float EDGE = 0.35;
	float h = -1.0, heat = 0.0, fade = 1.0;
	float inner = smoothstep (0.0, 4.0 * px, -d);
	if (d < 0.0) {
		if (s <= sF) {
			h = (sF - s) * mix (EDGE, max (ci, 0.12), inner);
			heat = mix (0.6, sqrt (ci), inner);
		}
	} else {
		h = length (vec2 (d, max (sF - s, 0.0) * EDGE));
		heat = 0.6;
		fade = 1.0 - smoothstep (0.0, 4.0 * D, s - sF); // (into the sheets streaming off)
	}
	float eS = 0.0, xS = 0.0;
	if (h >= 0.0) {
		xS = h / D;
		eS = exp (-1.8 * xS) * (1.0 - smoothstep (0.8, 1.3, xS)) * heat * fade / D;
	}
	// the sheets peeling off the outline: centred a little out from it,
	// widening and drifting outwards downstream (their light spread over
	// their width), fading
	float u = s - sF, uu = max (u, 0.0);
	float eC = 0.0, yC = 0.0;
	if (u > -D) {
		float dc = 0.4 * D + 0.05 * uu, w = 0.6 * D + 0.045 * uu;
		yC = (d - dc) / w;
		eC = exp (-yC * yC) * exp (-uu / Lc) * smoothstep (-D, 3.0 * D, u) / w;
	}
	// the lee wake: behind the leeward surface, inside the outline, a faint
	// swirl nearest the outline (the gas drawn in from the sheets)
	float eW = 0.0;
	if (d < 0.0 && s > sB) {
		float v = s - sB;
		eW = exp (-v / Lw) * smoothstep (0.0, 0.5, v) * smoothstep (0.0, 0.1, -d) * exp (d / 0.4);
	}
	// (faded out before the box's end and sides: no edge where it is cut)
	float rim = (1.0 - smoothstep (0.7 * pc.box.z, pc.box.z, s)) * (1.0 - smoothstep (0.8 * pc.tile.w, pc.tile.w, max (abs (q.x), abs (q.y))));
	eS *= rim, eC *= rim, eW *= rim;
	if (eS + eC + eW < 1e-3) return vec3 (0.0);
	float N = INSIDE ? 1.0 : Streaks (q); // (inside: PastWindows')
	// (yellow-white and orange over the layer's inner half and where the
	// sheets leave the hull)
	float root = 0.20 * smoothstep (0.0, 0.2, uu / Lc);
	// (at the hull itself nearly white)
	vec3 cS = mix (Ramp (0.9 * xS * xS + shift), vec3 (1.00, 0.86, 0.56), exp (-10.0 * xS * xS) * glow * glow);
	return cS * (eS * (0.8 + 0.2 * N))
		+ Ramp (root + 0.22 * yC + min (0.55 * sqrt (uu / Lc) + shift, 0.55)) * (0.3 * N * N * eC)
		+ vec3 (1.00, 0.18, 0.28) * (0.055 * N * eW);
}

// The gas past the windows of the ship the camera is in. Marched as from
// outside it is there in every direction, one even veil over the view: of the
// march only how much gas lies that way is taken (gas), and its light drawn as
// it streams past - wisps rising from where the flow meets the hull, below and
// ahead, parting round the ship, with clear gaps between them; brightest
// low, where they come from, thin above, the horizon and the head-up display
// readable through it. Red-pink, the thick of it orange to yellow.
// At Mach 20 no part of it can be followed by eye (Layer): broad bands (e),
// streaks (a) and fine ones (b), each whole from the hull to the window's edge
// and gone after a few pictures, and bursts of brighter gas through all the
// window for one or two of them.
vec3 PastWindows (vec3 nd, float s0, float gas)
{
	float r = max (length (nd.xy), 0.05);
	vec2 u = nd.xy / r, t = vec2 (-u.y, u.x);
	float x = s0 + nd.z / r; // (along the flow, at a distance of 1 from its axis)
	// (all but the fine ones less themselves a streak or so to the side: single
	// streaks flicker, but over the window it cancels)
	float e = Layer (u * 1.4, x, 3.0) - Layer ((u + t * 0.25) * 1.4, x, 3.0);
	float a = Layer (u * 5.0 + 0.37, x, 7.0) - Layer ((u + t * 0.10) * 5.0 + 0.37, x, 7.0);
	float b = Layer (u * 9.0 + 0.13, x, 11.0) - MEAN;
	// (where the gas comes from straight ahead, the nose into the flow, they all meet: finer than a pixel, a grainy spot)
	float meet = smoothstep (0.05, 0.22, length (nd.xy));
	e *= meet, a *= meet, b *= meet;
	float g = smoothstep (0.58, 0.76, Layer (u * 3.0 + 0.71, x, 5.0)) * pc.look.x * 0.6 * meet;
	float wisp = smoothstep (0.36, 0.74, MEAN + 0.25 * e + 0.45 * a + 0.30 * b + 0.12 * g) * clamp (0.9 + 3.0 * b, 0.3, 1.4) * (1.0 + g);
	float low = 0.18 + min (exp ((0.35 - acos (clamp (-nd.z, -1.0, 1.0))) / 0.31), 1.0);
	float B = gas * low * (0.25 + wisp) * (0.3 + 0.7 * smoothstep (0.0, 0.7, pc.look.x)); // (it creeps in)
	return Ramp (min (0.65 - 0.6 * min (wisp, 0.85) * min (low, 1.0) + 0.3 * (1.0 - pc.look.x), 0.7)) * (1.3 * B);
}

void main ()
{
	vec3 dir = normalize (vPos);
	vec3 o = (pc.toFlow * vec4 (0.0, 0.0, 0.0, 1.0)).xyz;
	vec3 dq = mat3 (pc.toFlow) * dir;
	float W = pc.tile.w;
	vec3 bmin = vec3 (-W, -W, pc.box.x), bmax = vec3 (W, W, pc.box.z);
	vec3 inv = 1.0 / mix (dq, vec3 (1e-12), lessThan (abs (dq), vec3 (1e-12)));
	vec3 ta = (bmin - o) * inv, tb = (bmax - o) * inv;
	vec3 tlo = min (ta, tb), thi = max (ta, tb);
	float tIn = max (max (tlo.x, tlo.y), tlo.z), tOut = min (min (thi.x, thi.y), thi.z);
	if (tOut <= max (tIn, 0.0)) discard;
	// each pixel once: from the far side of the box
	if (length (vPos) < 0.5 * (tIn + tOut)) discard;
	float t0 = max (tIn, 0.0), t1 = INSIDE ? min (tOut, 3.5 * pc.look.w) : tOut;
	ivec2 f = min (ivec2 (gl_FragCoord.xy), textureSize (prepass, 0) - 1);
	float z = texelFetch (prepass, f, 0).w;
	if (z > 0.0) t1 = min (t1, z / dir.z);
	// (the gas in front of the hull capped lower, at the intensity rather
	// than five times it: seen through it, the hull still reads - the sheet
	// had covered the ship completely; exposure plan G4)
	const float HULL_CAP = INSIDE || z > 0.0 && z / dir.z < tOut ? 1.0 : 5.0;
	if (t1 <= t0) discard;
	if (INSIDE && z > 0.0 && t1 == z / dir.z) {
		// (no gas before the cabin's walls, nor before the hull outside: nothing of the ship itself is seen
		// through it. By the distance from the ship's middle, not by its outline seen along the flow: nose
		// on, much of a cabin lies beside that, and the streaks ran over the window frames and the panel)
		if (length (o + dq * t1) < 1.6) discard;
	}

	// the near part (s below the split: the vessel, its shock layer and
	// sheets) and the far part (the wake)
	float sN = 4.0;
	float ts = abs (dq.z) > 1e-12 ? (sN - o.z) / dq.z : (o.z < sN ? 1e30 : -1e30);
	float a0, a1, b0, b1;
	if (dq.z >= 0.0) a0 = t0, a1 = min (t1, ts), b0 = max (t0, ts), b1 = t1;
	else a0 = max (t0, ts), a1 = t1, b0 = t0, b1 = min (t1, ts);
	// (evenly spread between neighbours: at this speed there is no history to average a random one over)
	float jit = fract (52.9829189 * fract (dot (gl_FragCoord.xy + pc.misc.x * 5.588238, vec2 (0.06711056, 0.00583715))));
	float size = pc.look.w;
	vec3 L = vec3 (0.0);
	if (INSIDE) {
		// (small steps near the windows, ever larger ones beyond)
		const int n = 8;
		float x0 = 0.0;
		for (int i = 0; i < n && t0 < t1; i++) {
			float x1 = float (i + 1) / float (n), xm = (float (i) + 0.5) / float (n); // (no jitter: there is nothing fine in it, only grain)
			L += Emit (o + dq * mix (t0, t1, xm * xm)) * ((x1 * x1 - x0 * x0) * (t1 - t0) / size);
			x0 = x1;
		}
		b1 = b0;
	} else if (a1 > a0) {
		int n = clamp (int (ceil ((a1 - a0) / size / 0.048)), 4, 48);
		float dt = (a1 - a0) / float (n);
		vec3 acc = vec3 (0.0);
		for (int i = 0; i < n; i++) acc += Emit (o + dq * (a0 + (float (i) + jit) * dt));
		L += acc * (dt / size);
	}
	if (b1 > b0) {
		int n = clamp (int (ceil ((b1 - b0) / size / 0.3)), 2, 16);
		float dt = (b1 - b0) / float (n);
		vec3 acc = vec3 (0.0);
		for (int i = 0; i < n; i++) acc += Emit (o + dq * (b0 + (float (i) + jit) * dt));
		L += acc * (dt / size);
	}
	L *= pc.misc.w;
	// (a soft cap: seen edge-on along its sheets, or along its wake, the
	// optically thin gas would add up to tens of times its face-on light -
	// the exposure taken down to it, all else black)
	float lumL = dot (L, vec3 (0.2126, 0.7152, 0.0722)), cap = HULL_CAP * max (pc.misc.w, 0.05);
	if (INSIDE) L = PastWindows (normalize (dq), o.z, lumL / (lumL + 0.15 * pc.misc.w)) * pc.misc.w;
	else L *= 1.0 / (1.0 + lumL / cap);
	L *= GasHold (frame.camera.y * 4.0, pc.look.x);
	L = GasHue (L, frame.camera.y * 4.0); // (the pre-exposure is a quarter of the display's, Scene.h)
	float lum = dot (L, vec3 (0.2126, 0.7152, 0.0722)) * max (frame.camera.y * 4.0, 1.0); // (as shown: held at night, its own light is tiny)
	// (over a bright day's Earth or cloud it takes some of what is behind it away: added to white it was a pale
	// pink. Not over its own hull, nor at night, over the stars)
	float shown = max (L.r, max (L.g, L.b)) * frame.camera.y * 4.0;
	float cover = z > 0.0 && z / dir.z < tOut ? 0.0 : 0.8 * shown / (0.35 + shown) * (1.0 - smoothstep (3.0, 7.0, log2 (max (frame.camera.y * 4.0, 1.0))));
	outColor = vec4 (PreExp (L), cover); // (the camera: pre-exposed, M3)
	if (INSIDE) lum *= 2.5; // (no trace of the last pictures: it smeared the streaks to a haze)
	outReactive = clamp (lum / (1.0 + lum), 0.0, 0.9);
}
