// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The fire and smoke column of a crash (crashcolumn.glsl) marched through its
// grid up to the opaque scene, as the fireball is (fireball.frag), into the
// same images: its flames by their temperature, its smoke lit by the sun,
// the sky and the flames below it. The billows' small detail from noise
// carried up with the smoke.
// Out: light and opacity, the reactive mask, where it begins and turns opaque

#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"
#include "relativity.glsl"
#define CC_SET 1
#define CC_BINDING 0
#include "crashcolumn.glsl"
#include "fireglow.glsl"
#include "firehue.glsl"
layout(set = 1, binding = 1) uniform sampler3D gridA;
layout(set = 1, binding = 2) uniform sampler3D gridB;
layout(set = 1, binding = 4) uniform sampler3D shapeNoise;
layout(set = 1, binding = 5) uniform sampler3D detailNoise;
layout(set = 1, binding = 6) uniform sampler2D prepass;     // view depth (w; 0: none)
#define ATM_SET 2
#include "atmosphere.glsl"

layout(push_constant) uniform Draw {
	uint index;
	uint frame;  // (the jitter's sequence)
	uint scale;  // 2: at half resolution, 1: full
} pc;

layout(location = 0) in vec3 vPos;
layout(location = 0) out vec4 outColor;
layout(location = 1) out float outReactive;
layout(location = 2) out vec4 outOcc;

float Hash (uvec3 v)
{
	uint h = v.x * 0x8da6b343u ^ v.y * 0xd8163841u ^ v.z * 0xcb1ab31fu;
	h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
	return float (h) / 4294967296.0;
}
float Sh (vec3 x) { return (textureLod (shapeNoise, x, 0.0).r - 0.67) * 6.8; }
float Dt (vec3 x) { return (textureLod (detailNoise, x, 0.0).r - 0.475) * 4.2; }

void main ()
{
	ColumnParams P = columns[pc.index];
	vec3 d = normalize (vPos);
	vec3 o = (P.toCol * vec4 (0.0, 0.0, 0.0, 1.0)).xyz;
	vec3 db = mat3 (P.toCol) * d;
	vec3 inv = 1.0 / mix (db, vec3 (1e-8), lessThan (abs (db), vec3 (1e-8)));
	vec3 ta = (P.boxMin.xyz - o) * inv, tb = (P.boxMax.xyz - o) * inv;
	vec3 tlo = min (ta, tb), thi = max (ta, tb);
	float tIn = max (max (tlo.x, tlo.y), tlo.z), t1 = min (min (thi.x, thi.y), thi.z);
	if (t1 <= max (tIn, 0.0)) discard;
	if (length (vPos) < 0.5 * (tIn + t1)) discard; // (each pixel once: from the far side)
	float t0 = max (tIn, 0.0);
	int sc = int (pc.scale);
	ivec2 f = ivec2 (gl_FragCoord.xy) * sc, fmax = textureSize (prepass, 0) - 1;
	float zs = 0.0;
	for (int k = 0; k < sc * sc; k++) {
		float z = texelFetch (prepass, min (f + ivec2 (k % sc, k / sc), fmax), 0).w;
		if (z > 0.0 && (zs <= 0.0 || z < zs)) zs = z;
	}
	float tSurf = zs > 0.0 ? zs / d.z : 1e30;
	t1 = min (t1, tSurf);
	if (t1 <= t0) discard;

	float slab = P.boxMin.w, tNow = P.centre.w;
	float jit = Hash (uvec3 (uvec2 (gl_FragCoord.xy), pc.frame));
	vec3 sun = frame.sunColor.rgb;
	if (atm.misc.x > 0.5) sun *= SurfaceSunlight (mat3 (atm.viewToPlanet) * P.centre.xyz + atm.camPos.xyz);
	float g = 0.35, cosT = dot (d, frame.sunDir.xyz);
	float phase = 0.6 * (1.0 - g * g) / pow (1.0 + g * g - 2.0 * g * cosT, 1.5) + 0.4;
	vec3 sunL = sun * (0.3 * phase + 0.7);
	vec3 amb = frame.ambient.rgb * frame.ambient.w;
	float display = frame.camera.y * 4.0, dark = clamp (log2 (max (display, 1.0)) / 6.0, 0.0, 1.0);
	amb += FbNightSky (display, dark);
	vec3 sunB = normalize (mat3 (P.toCol) * frame.sunDir.xyz);
	float fineW = P.light2.y;
	float upx = length (db.xy); // (how much of a step is across the column)

	vec3 L = vec3 (0.0), LE = vec3 (0.0), LF = vec3 (0.0); // (the sun's and the sky's on its smoke; its flames'; theirs on its smoke)
	float T = 1.0, tW = 0.0, wSum = 0.0, zIn = 0.0, zOp = 0.0, tLast = t0, t = t0;
	bool first = true;
	for (int i = 0; i < 150; i++) {
		if (t >= t1) break;
		vec3 p = o + db * t;
		ColSlice s = ColAt (P, p.z);
		vec2 q = ColSection (s, p.xy);
		float b = min (s.r.x, s.r.y), rq = length (q);
		float dt = 0.06 * b * P.boxMax.w;
		if (first) { first = false; t += jit * dt; continue; } // (each ray's steps begin elsewhere)
		if (rq > 1.7) { t += max ((rq - 1.65) * b * 0.55, dt); continue; } // (outside it: on to where it could begin)
		vec4 A = textureLod (gridA, ColCoord (q, ColW (P, p.z), slab, float (CC_GZ)), 0.0);
		float ts = t;
		t += A.x < 0.002 ? 1.5 * dt : dt;
		if (A.x < 0.002) continue;
		float te = tNow - s.age;
		ColNoise n = ColNoiseAt (P, s, q, te);
		// detail: small billows eating into its thin parts
		float dn = 0.0;
		if (n.wa > 0.05) dn += n.wa * (0.6 * Sh (n.a * 2.1) + 0.4 * Dt (n.a * 2.9 + 0.31));
		if (n.wb > 0.05) dn += n.wb * (0.6 * Sh (n.b * 2.1) + 0.4 * Dt (n.b * 2.9 + 0.31));
		float df = 0.0;
		if (fineW > 0.0) df = fineW * Sh ((n.wa > n.wb ? n.a : n.b) * 5.7 + 0.43);
		dn += 0.35 * df;
		float old = clamp (s.age / 30.0, 0.0, 1.0);
		float ero = clamp ((0.32 + 0.3 * dn) * (1.0 + 0.6 * old), 0.0, 0.95);
		float rho = smoothstep (0.0, 0.5 + 0.3 * old, clamp ((A.x - ero) / (1.0 - ero), 0.0, 1.0));
		rho *= clamp ((tSurf - ts) / (0.1 * P.size.y), 0.0, 1.0);
		if (rho <= 0.0) continue;
		float sig = rho * A.w * P.size.w, soot = A.z;
		float Tk = A.y * 1000.0 * (1.0 + 0.085 * dn + 0.045 * df);
		float a = 1.0 - exp (-sig * dt), w = T * a;
		// the light on its smoke: the first steps towards the sun by the grid
		// (each billow's lit side and its far side), the rest by the depths
		float tauS = 0.0;
		{
			for (int k = 0; k < 2; k++) {
				vec3 ps = p + sunB * ((k == 0 ? 0.07 : 0.2) * b);
				ColSlice ss = ColAt (P, ps.z);
				vec4 As = textureLod (gridA, ColCoord (ColSection (ss, ps.xy), ColW (P, ps.z), slab, float (CC_GZ)), 0.0);
				tauS += As.x * As.w * (k == 0 ? 0.13 : 0.15) * b;
			}
			vec3 ps = p + sunB * (0.28 * b);
			ColSlice ss = ColAt (P, ps.z);
			tauS += textureLod (gridB, ColCoord (ColSection (ss, ps.xy), ColW (P, ps.z), slab, float (CC_GZ / 2)), 0.0).x;
		}
		vec3 tau = textureLod (gridB, ColCoord (q, ColW (P, p.z), slab, float (CC_GZ / 2)), 0.0).xyz;
		// (fresh soot near black, greyer as it mixes with air)
		float alb = mix (0.05, mix (0.15, 0.3, smoothstep (0.05, 0.8, old)), soot);
		float crev = mix (0.6, 1.1, clamp (0.5 + 0.5 * dn, 0.0, 1.0)); // (the creases between its billows darker)
		float sunF = 0.05 + 0.95 * (0.85 * exp (-tauS) + 0.15 * exp (-0.2 * tauS));
		L += w * alb * crev * (sunL * sunF + amb * (0.2 + 0.8 * exp (-0.4 * tau.y)));
		if (P.light.w > 0.0) {
			vec3 lf = P.light.xyz - p;
			float R2 = P.light2.x * P.light2.x, I = P.light.w * R2 / (R2 + mix (1.2, 0.5, dark) * dot (lf, lf));
			LF += w * (1.6 * alb * crev * I * (0.7 * exp (-0.5 * tau.z) + 0.3 * exp (-0.12 * tau.z))) * mix (vec3 (1.0, 0.36, 0.07), vec3 (0.8, 0.36, 0.045), dark);
		}
		if (Tk > 900.0) LE += w * (1.0 - alb) * FbPlanck (Tk);
		tW += w * ts, wSum += w;
		T *= 1.0 - a;
		tLast = ts;
		if (zIn <= 0.0 && T < 0.95) zIn = ts * d.z;
		if (zOp <= 0.0 && T < 0.4) zOp = ts * d.z;
		if (T < 0.006) break;
	}
	T = max (T - 0.012, 0.0) / 0.988; // (opaque where it is thick: a town's lamps at night are a thousand times brighter)
	float alpha = 1.0 - T;
	if (alpha < 1e-4) discard;
	{	// its flames as the fireball's (fireball.frag), its smoke's light by them held down as they are
		float night = FbNightGain (display);
		vec3 cE = LE / alpha, cF = LF / alpha;
		float m = max (max (cE.r, max (cE.g, cE.b)), 1e-5);
		float peak = min (1.9 * pow (log2 (1.0 + 2.0 * m) / 7.0, 3.3), 2.4);
		vec3 hue = FireHue (cE * (peak * night / m), display);
		float ms = max (cF.r, max (cF.g, cF.b));
		cF *= ms > 0.35 ? (0.35 + 0.5 * (1.0 - exp (-(ms - 0.35) / 0.5))) / ms : 1.0;
		vec3 c = hue + cF * night;
		float own = max (hue.r, hue.g), all = own + min (ms, 0.85) * night;
		c = mix (c, FireHue (c, display), smoothstep (0.3, 0.7, own / max (all, 1e-6)));
		// (its thin and dark flames orange, only the bright ones gold)
		c.g *= mix (0.66, 1.0, smoothstep (-0.8, 1.8, log2 (max (max (c.r, c.g) * display, 1e-6))));
		L += c * alpha;
	}
	if (atm.misc.x > 0.5 && wSum > 0.0) { // (the air in front)
		vec3 Ta;
		vec3 Lin = AtmTonemap (Inscatter (normalize (mat3 (atm.viewToPlanet) * d), tW / wSum, Ta));
		L = L * Ta + alpha * Lin;
	}
	outColor = vec4 (PreExp (L), alpha);
	float lum = dot (L, vec3 (0.2126, 0.7152, 0.0722));
	outReactive = clamp (max (alpha, lum / (1.0 + lum)), 0.0, 0.9);
	if (zIn <= 0.0) zIn = tLast * d.z;
	if (zOp <= 0.0) zOp = tLast * d.z;
	outOcc = vec4 (1.0 / max (zIn, 1e-3), 1.0 / max (zOp, 1e-3), 0.0, T);
}
