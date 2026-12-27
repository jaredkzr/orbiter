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
// - streaks along the flow, rushing downstream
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
	vec4 box;     // s: start, near/far split, end; the streaks' phase (noise periods, mod 16)
	vec4 look;    // glow, the streaks' phase's step per picture, shock layer thickness, size [m]
	vec4 misc;    // jitter frame, sheet length, wake length, intensity
} pc;

layout(location = 0) in vec3 vPos;
layout(location = 0) out vec4 outColor;
layout(location = 1) out float outReactive;

float Hash (uvec3 v)
{
	uint h = v.x * 0x8da6b343u ^ v.y * 0xd8163841u ^ v.z * 0xcb1ab31fu;
	h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
	return float (h) / 4294967296.0;
}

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

// the detail noise's mean, and how much of a layer moving by c of its cycles
// from one picture to the next is left (from half a cycle on it would seem to
// stand still or to run backwards)
const float MEAN = 0.475;
float Followed (float c) { return clamp (1.5 - 2.0 * c, 0.0, 1.0); }

// streaks along the flow, rushing downstream with the gas (Plasma.cpp: the
// phase, its step per picture): long ones, and short surges racing along them
// (0.2 .. 3, mean about 1). Four of the noise's cycles in its period
float Streaks (vec3 q)
{
	float P = pc.box.w, dP = pc.look.y;
	float n = textureLod (detailNoise, vec3 (q.xy * 1.6, q.z * 0.04 - P), 0.0).r - MEAN;
	// (less themselves a streak to the side: over the gas as a whole it
	// cancels, its light stays calm)
	vec3 r = vec3 (q.xy * 2.3 + 0.37 + 0.3 * n, q.z * 0.16 - 3.0 * P);
	float m = 0.8 * (textureLod (detailNoise, r, 0.0).r - textureLod (detailNoise, r + vec3 (0.21, 0.13, 0.0), 0.0).r);
	return clamp (1.0 + 1.6 * n, 0.45, 1.7) * clamp (1.0 + 3.5 * Followed (12.0 * dP) * m, 0.45, 1.8);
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
// At Mach 20 no part of it can be followed by eye: short surges (b) race along
// the streaks (a), past a window in two or three pictures, blurred along the flow
// by their way during a picture, the streaks' edges fluttering (w); only where
// the gas is bright (e) changes slowly. (Drifting bands were a gentle breeze.)
vec3 PastWindows (vec3 nd, float s0, float gas)
{
	float r = max (length (nd.xy), 0.05);
	vec2 u = nd.xy / r;
	float x = s0 + nd.z / r, P = pc.box.w, dP = pc.look.y; // (x: along the flow, at a distance of 1 from its axis)
	float e = textureLod (detailNoise, vec3 (u * 1.3, x * 0.04 - 0.125 * P), 0.0).r - MEAN;
	float w = (textureLod (detailNoise, vec3 (u * 1.1 + 0.61, x * 0.15 - 1.5 * P), 0.0).r - MEAN) * 0.08 * (0.4 + 0.6 * pc.look.x);
	// (a and b less themselves a streak or so to the side: single streaks
	// flutter, but over the window it cancels - its light as a whole stays calm)
	vec2 v = u + vec2 (-u.y, u.x) * w, va = u + vec2 (-u.y, u.x) * (w + 0.10), vb = u + vec2 (-u.y, u.x) * (w + 0.07);
	float a = textureLod (detailNoise, vec3 (v * 5.0 + 0.37, x * 0.12 - 2.0 * P), 0.0).r - textureLod (detailNoise, vec3 (va * 5.0 + 0.37, x * 0.12 - 2.0 * P), 0.0).r;
	float b = 0.0;
	for (int i = 0; i < 2; i++) { // (over its way during the picture)
		float y = x * 0.19 - 3.0 * (P - 0.5 * dP * float (i));
		b += textureLod (detailNoise, vec3 (v * 7.0 + 0.13, y), 0.0).r - textureLod (detailNoise, vec3 (vb * 7.0 + 0.13, y), 0.0).r;
	}
	b *= 0.5 * Followed (12.0 * dP);
	float wisp = smoothstep (0.36, 0.74, MEAN + 0.30 * e + 0.50 * a + 0.25 * b) * clamp (0.9 + 4.5 * b, 0.15, 1.4);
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
		// (no gas before the cabin's walls: what is seen lies within the hull, or on it: a corner of
		// the cabin may stick out of it a little)
		vec3 e = o + dq * t1;
		vec4 F = Field (e.xy);
		if (F.r < 0.1 && e.z > F.g - 0.1 && e.z < F.b + 0.1) discard;
	}

	// the near part (s below the split: the vessel, its shock layer and
	// sheets) and the far part (the wake)
	float sN = pc.box.y;
	float ts = abs (dq.z) > 1e-12 ? (sN - o.z) / dq.z : (o.z < sN ? 1e30 : -1e30);
	float a0, a1, b0, b1;
	if (dq.z >= 0.0) a0 = t0, a1 = min (t1, ts), b0 = max (t0, ts), b1 = t1;
	else a0 = max (t0, ts), a1 = t1, b0 = t0, b1 = min (t1, ts);
	float jit = Hash (uvec3 (uvec2 (gl_FragCoord.xy), uint (pc.misc.x)));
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
		int n = clamp (int (ceil ((a1 - a0) / size / 0.045)), 4, 48);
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
