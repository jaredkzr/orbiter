// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Reentry plasma volume (Plasma.cpp): the ray through the pixel marched
// through the box around a heated vessel, up to the opaque scene (the
// prepass depth), in the flow's frame (x, y across, s downstream, units of
// the vessel's size), the gas's emission from the vessel's field (its
// outline seen from upstream, plasma_jfa.comp):
// - the shock layer ahead of the windward surface, wrapping round its
//   outline: a white-hot band at the hull, hottest at the nose and the
//   belly, orange about it, a faint rose haze outside, as Starship's onboard
//   views show; brighter where the flow meets the surface head-on
// - the sheets of hot gas peeling off the outline and streaming
//   downstream, white-hot at their root, bent, widening, drifting outwards, cooling to a
//   dull red, closing in to a tail that thins and fades over some vessel sizes
// - the dim lee wake behind the hull
// - soft streaks along the flow, waxing and waning (it goes at km/s)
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
	vec4 misc;    // INSIDE: the ship's up along the flow, sheet length, wake length, intensity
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

// the white-hot gas at the hull, and the gas's colour by its place in the
// layer beyond: 0 gold, orange through most of it, 1 its thin outer edge, a rose
const vec3 HOT = vec3 (1.00, 0.92, 0.76);
vec3 Ramp (float c)
{
	const vec3 A[5] = vec3[5] (vec3 (1.00, 0.70, 0.30), vec3 (1.00, 0.45, 0.13), vec3 (1.00, 0.27, 0.08),
		vec3 (0.95, 0.18, 0.09), vec3 (0.80, 0.13, 0.13));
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

// the streaks from outside (0.45 .. 1.6, mean about 1)
float Streaks (vec3 q)
{
	// (slow, some two new ones a second: faster, their contrast flickered. Soft and broad: photographs show wisps in a smooth glow; strong and fine, the gas was a flat fan of coloured rays)
	return clamp (1.0 + 1.5 * pc.box.y * (Layer (q.xy * 1.2, q.z, 1.0) - MEAN), 0.45, 1.6);
}

float gAlong = 0.0; // (how nearly the ray runs along the flow)

vec3 Emit (vec3 q)
{
	float s = q.z;
	// (behind the ship the gas closes in: its outline drawn together to a tail)
	float close = s > 1.0 ? mix (0.38, 1.0, exp (-0.22 * (s - 1.0))) : 1.0;
	vec2 at = q.xy / close;
	// (what streams off is bent, the more the farther back: wisps and folds,
	// not straight rays; they drift back slowly, as eddies behind a body do)
	if (s > 0.0)
		at += min (0.4 * s, 1.0) * (textureLod (detailNoise, vec3 (at * 0.17 + 0.21, 0.06 * s - 2.0 * pc.box.w), 0.0).r - MEAN) * vec2 (0.75, 0.55);
	vec4 F = Field (at);
	float d = (F.r + length (max (abs (at) - pc.tile.w, 0.0))) * close, sF = F.g, sB = F.b, ci = F.a;
	float glow = pc.look.x, D = pc.look.z;
	float Lc = pc.misc.y, Lw = pc.misc.z;
	float px = 2.0 * pc.tile.w / 256.0;
	float shift = 0.3 * (1.0 - glow); // (a faint glow: no white-hot core, a dull red)

	if (d > 3.4 * D + 0.23 * max (s - sF, 0.0)) return vec3 (0.0); // (beyond the layer and the sheets)
	// (the parts of the hull that meet the flow first are the hottest: the
	// nose and the belly white, the tail and what lies in the lee orange)
	float lead = mix (1.35, 0.25, smoothstep (-0.75, 0.75, sF));

	// the shock layer: ahead of the windward surface (its thickness along
	// the normal), wrapping round the outline
	const float EDGE = 0.45;
	float h = -1.0, heat = 0.0, fade = 1.0;
	float inner = smoothstep (0.0, 4.0 * px, -d);
	if (d < 0.0) {
		if (s <= sF) {
			h = (sF - s) * mix (EDGE, max (ci, 0.4), inner);
			heat = mix (0.6, sqrt (ci), inner);
		} else { // (behind a thin edge the layer closes over it: ended at the outline it left terraces there)
			h = 0.0, heat = 0.6;
			fade = 0.6 * (1.0 - smoothstep (0.0, 3.0 * D, s - sF)) * smoothstep (-1.5 * D, 0.0, d);
		}
	} else {
		h = length (vec2 (d, max (sF - s, 0.0) * EDGE));
		heat = 0.6;
		fade = 1.0 - 0.4 * smoothstep (-D, D, s - sF) - 0.6 * smoothstep (0.0, 3.0 * D, s - sF); // (into the sheets streaming off)
	}
	// (a white-hot band against the hull, the orange about it, and a faint
	// rose haze several times as thick that ends nowhere)
	float eH = 0.0, eS = 0.0, eO = 0.0, xS = 0.0;
	if (h >= 0.0) {
		xS = h / D;
		float k = heat * fade / D;
		eH = 2.6 * exp (-2.2 * xS * xS) * k * lead * glow * glow;
		eS = 0.8 * exp (-1.7 * xS) * k;
		eO = 0.085 * exp (-1.0 * xS) * (1.0 - smoothstep (0.8, 3.4, xS)) * k;
	}
	// the sheets peeling off the outline: centred a little out from it,
	// widening and drifting outwards downstream (their light spread over
	// their width): white-hot where they leave the hull, most of their light
	// gone within the ship's length, the rest fading slowly
	float u = s - sF, uu = max (u, 0.0);
	float eC = 0.0, eR = 0.0, yC = 0.0;
	if (u > -D) {
		float dc = 0.4 * D + 0.05 * uu, w = 1.1 * D + 0.07 * uu; // (no thinner: finer than the march's steps it was a stipple)
		yC = (d - dc) / w;
		eC = exp (-yC * yC) * smoothstep (-D, 3.0 * D, u) / w;
		eR = eC * exp (-uu / 0.20) * lead * glow * glow;
		eC *= 0.20 * exp (-uu / (0.24 * Lc)) + 0.030 * exp (-uu / Lc);
	}
	// the lee wake: behind the leeward surface, inside the outline, a faint
	// swirl nearest the outline (the gas drawn in from the sheets)
	float eW = 0.0;
	if (d < 0.0 && s > sB) {
		float v = s - sB;
		eW = exp (-v / Lw) * smoothstep (0.0, 0.5, v) * smoothstep (0.0, 0.1, -d) * exp (d / 0.4);
	}
	// (faded out before the box's end and sides: no edge where it is cut)
	float rim = (1.0 - smoothstep (0.3 * pc.box.z, pc.box.z, s)) * (1.0 - smoothstep (0.8 * pc.tile.w, pc.tile.w, max (abs (q.x), abs (q.y))));
	// (looked at down its length, its far end lay on one spot, a red outline)
	rim *= exp (-2.2 * gAlong * max (s - 0.6, 0.0));
	eH *= rim, eS *= rim, eO *= rim, eC *= rim, eR *= rim, eW *= rim;
	if (eS + eO + eC + eW < 1e-3) return vec3 (0.0);
	float N = eC + eW > 0.02 ? Streaks (vec3 (at, s)) : 1.0;
	// (yellow-white and orange over the layer's inner half and where the
	// sheets leave the hull)
	float root = 0.20 * smoothstep (0.0, 0.2, uu / Lc);
	return HOT * (N * (eH + 0.17 * eR))
		+ Ramp (0.55 * xS + shift) * eS + Ramp (0.95) * eO
		+ Ramp (root + 0.22 * yC + min (0.5 * sqrt (uu / Lc) + shift, 0.6)) * (N * N * eC)
		+ vec3 (1.00, 0.27, 0.12) * (0.026 * N * N * eW);
}

// The gas past the windows of the ship the camera is in: a soft glow without
// a pattern, orange low, at the belly and where the flow meets the hull, a
// thin dull red above, waxing and waning a little here and there: the horizon
// and the head-up display readable through it
vec3 PastWindows (vec3 nd)
{
	// (by the ship's own up - the flow's frame has it in its y, z plane, y towards the
	// belly - so that it fades up the windscreen however the ship meets the flow;
	// brighter towards where it is going)
	vec3 up = vec3 (0.0, -sqrt (max (1.0 - pc.misc.x * pc.misc.x, 0.0)), pc.misc.x);
	float low = exp (-7.0 * dot (nd, up));
	low = low / (1.0 + 0.25 * low) * (0.9 - 0.5 * nd.z);
	float wane = 1.0 + 1.6 * (textureLod (detailNoise, nd * 0.11 + vec3 (0.0, 0.0, 2.0 * pc.box.w), 0.0).r - MEAN);
	float B = 0.85 * (0.015 + 0.13 * low * wane) * (0.3 + 0.7 * smoothstep (0.0, 0.7, pc.look.x)); // (it creeps in)
	low = min (0.3 * low, 1.0);
	return Ramp (0.62 - 0.45 * low * (0.4 + 0.6 * pc.look.x)) * B;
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
	// each pixel once: from the far side of the box
	if (length (vPos) < 0.5 * (tIn + tOut)) discard;
	float t0 = max (tIn, 0.0), t1 = INSIDE ? min (tOut, 3.5 * pc.look.w) : tOut;
	ivec2 f = min (ivec2 (gl_FragCoord.xy), textureSize (prepass, 0) - 1);
	float z = texelFetch (prepass, f, 0).w;
	if (z > 0.0) t1 = min (t1, z / dir.z);
	// (the gas in front of the hull capped lower, at 0.7 of the intensity rather
	// than four times it: seen through it, the hull still reads - the sheet
	// had covered the ship completely; exposure plan G4)
	const float HULL_CAP = INSIDE || z > 0.0 && z / dir.z < tOut ? 0.7 : 4.0;
	if (INSIDE && t1 <= t0) discard; // (outside: no light, but its neighbours average with it)
	if (INSIDE && z > 0.0 && t1 == z / dir.z) {
		// (no gas before the cabin's walls, nor before the hull outside: nothing of the ship itself is seen
		// through it. By the distance from the ship's middle, not by its outline seen along the flow: nose
		// on, much of a cabin lies beside that, and the streaks ran over the window frames and the panel)
		if (length (o + dq * t1) < 1.6) discard;
	}

	if (INSIDE) {
		// (not marched: the gas lies all round, and how much of it lies one way had the hull's outline in it,
		// in steps across the windscreen)
		vec3 G = PastWindows (normalize (dq)) * pc.misc.w * GasHold (frame.camera.y * 4.0, pc.look.x);
		G = GasHue (G, frame.camera.y * 4.0);
		float lumG = dot (G, vec3 (0.2126, 0.7152, 0.0722)) * max (frame.camera.y * 4.0, 1.0);
		outColor = vec4 (PreExp (G), 0.0);
		outReactive = clamp (lumG / (1.0 + lumG), 0.0, 0.9);
		return;
	}

	// the near part (s below the split: the vessel, its shock layer and
	// sheets) and the far part (the wake)
	float sN = 4.0;
	float ts = abs (dq.z) > 1e-12 ? (sN - o.z) / dq.z : (o.z < sN ? 1e30 : -1e30);
	float a0, a1, b0, b1;
	if (dq.z >= 0.0) a0 = t0, a1 = min (t1, ts), b0 = max (t0, ts), b1 = t1;
	else a0 = max (t0, ts), a1 = t1, b0 = t0, b1 = min (t1, ts);
	// (four places in the step, one for each of 2 x 2 pixels, whose mean is taken below:
	// an uneven one for each pixel left a grid of dots, a weave where the gas is bright)
	ivec2 od = ivec2 (gl_FragCoord.xy) & 1;
	float jit = 0.125 + 0.25 * float (od.x * 2 + (od.x ^ od.y));
	gAlong = smoothstep (0.7, 0.97, abs (normalize (dq).z));
	const float STEP = 0.061; // [sizes]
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
	} else if (t1 > t0 && a1 > a0) {
		// (steps of one length, the last a part of one: with their number new
		// from pixel to pixel the gas had contours)
		float dt = max (STEP * size, (a1 - a0) / 52.0);
		vec3 acc = vec3 (0.0);
		for (float t = a0; t < a1; t += dt) {
			float w = min (dt, a1 - t);
			acc += Emit (o + dq * (t + jit * w)) * w;
		}
		L += acc / size;
	}
	if (t1 > t0 && b1 > b0) {
		int n = clamp (int (ceil ((b1 - b0) / size / 0.36)), 2, 14);
		float dt = (b1 - b0) / float (n);
		vec3 acc = vec3 (0.0);
		for (int i = 0; i < n; i++) acc += Emit (o + dq * (b0 + (float (i) + jit) * dt));
		L += acc * (dt / size);
	}
	// (the mean of the 2 x 2 pixels, where they end at the same surface)
	vec2 sg = 1.0 - 2.0 * vec2 (od);
	float te = min (t1, 40.0 * size) / size;
	if (max (abs (dFdxFine (te)), abs (dFdyFine (te))) < 0.15) {
		L += 0.5 * sg.x * dFdxFine (L);
		L += 0.5 * sg.y * dFdyFine (L);
	}
	// (seen along the flow, into its tail: more see-through, or the rays that run
	// down its sheets draw their outline as a hard bright edge)
	if (!INSIDE) L *= mix (1.0, 0.25, smoothstep (0.7, 0.99, abs (normalize (dq).z)));
	L *= pc.misc.w;
	// (a soft cap: seen edge-on along its sheets, or along its wake, the
	// optically thin gas would add up to tens of times its face-on light -
	// the exposure taken down to it, all else black)
	float lumL = dot (L, vec3 (0.2126, 0.7152, 0.0722)), cap = HULL_CAP * max (pc.misc.w, 1e-5); // (by its own strength: a faint gas's had been capped far above it, and shown as bright as a strong one's)
	L *= 1.0 / (1.0 + lumL / cap);
	L *= GasHold (frame.camera.y * 4.0, pc.look.x);
	L = GasHue (L, frame.camera.y * 4.0); // (the pre-exposure is a quarter of the display's, Scene.h)
	float lum = dot (L, vec3 (0.2126, 0.7152, 0.0722)) * max (frame.camera.y * 4.0, 1.0); // (as shown: held at night, its own light is tiny)
	// (over a bright day's Earth or cloud it takes some of what is behind it away: added to white it was a pale
	// pink. Not over its own hull, nor at night, over the stars)
	float shown = max (L.r, max (L.g, L.b)) * frame.camera.y * 4.0;
	float cover = INSIDE || z > 0.0 && z / dir.z < tOut ? 0.0 : 0.8 * shown / (0.35 + shown) * (1.0 - smoothstep (3.0, 7.0, log2 (max (frame.camera.y * 4.0, 1.0))));
	outColor = vec4 (PreExp (L), cover); // (the camera: pre-exposed, M3)
	outReactive = clamp (lum / (1.0 + lum), 0.0, 0.9);
}
