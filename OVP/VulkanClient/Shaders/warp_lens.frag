// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The sky seen through a warp field: each pixel's ray looked up in the
// table, then what is there: the Milky Way, the Sun, planets and moons from
// the pictures taken of them for it (Scene::RenderFar), moved to where the
// camera is now. The stars are drawn after it (warp_stars.comp). Also the
// motion of what is seen since the last frame, for the upscaler.

#version 450
#extension GL_GOOGLE_include_directive : require
#define WF_SET 1
#include "warpframe.glsl"

layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outVelocity; // [uv], now - then

layout(set = 0, binding = 0) uniform samplerCube skyA;
layout(set = 0, binding = 1) uniform samplerCube skyB;
layout(set = 0, binding = 2) uniform samplerCube zodiacal;
layout(set = 1, binding = 1) uniform sampler2D tableNow;
layout(set = 1, binding = 2) uniform sampler2D tableThen;
layout(set = 1, binding = 3) uniform sampler2DArray faces;
layout(set = 1, binding = 9) uniform sampler2DArray sharp;

vec3 Ray (vec2 ndc) { return normalize (vec3 (ndc.x * wf.proj.x, -ndc.y * wf.proj.y, 1.0)); }

vec3 MilkyWay (vec3 s, float fold)
{
	vec3 d = WfRow (wf.gal, s);
	vec4 b = textureLod (skyA, d, 0.0);
	if (wf.sky.z > 0.0) b = mix (b, textureLod (skyB, d, 0.0), wf.sky.z);
	b *= 4096.0 * mix (1.0, wf.now.row[2].w > 0.5 ? 1.6 : 2.4, fold); // (GalaxySky::BAKE_SCALE; somewhat brighter within the field: readable beside a sunlit ship)
	// (the zodiacal light within the field: less, and held to some hundred S10 - by the Sun it would be a white glow, drawn out)
	vec4 z = wf.sky.w * textureLod (zodiacal, d, 0.0);
	b += z * mix (1.0, 0.3 / (1.0 + 0.3 * max (max (z.x, z.y), max (z.z, z.w)) / 400.0), fold);
	vec3 c = max (vec3 (dot (wf.colour[0], b), dot (wf.colour[1], b), dot (wf.colour[2], b)), vec3 (0.0));
	if (wf.sky.x > 0.0) c *= 1.0 + wf.sky.x * smoothstep (130.0, 450.0, dot (c, vec3 (0.2126, 0.7152, 0.0722)) * wf.sky.y); // (milkyway.frag)
	return c;
}

// the point of a body a ray meets or passes nearest, from its centre [radii]
vec3 BodyPoint (int b, vec3 s)
{
	vec4 B = wf.body[b];
	float c = dot (s, B.xyz);
	vec3 p = (s * c - B.xyz) / B.w;
	return p - s * sqrt (max (1.0 - dot (p, p), 0.0));
}

// where the picture taken from C shows what a ray with point P (impact im) shows: the ground there; a ray
// through the air, or along the horizon, the one that passes as high - C is another's height, some frames ago;
// one that leads up and out from within the light about the body: the same way
vec3 Shown (vec3 s, bool out_, vec3 P, float im, vec3 C)
{
	vec3 q = P - C;
	float w = smoothstep (0.92, 1.0, im), d = length (C);
	if (out_ || (w > 0.0 && im >= d)) return s;
	if (w <= 0.0) return q;
	vec3 a = C / -d, e = P - a * dot (P, a);
	float l = length (e), k = im / d;
	if (l < 1e-4) return q;
	return mix (normalize (q), a * sqrt (1.0 - k * k) + e * (k / l), w);
}

float Impact (int b, vec3 s) { return length (s * dot (s, wf.body[b].xyz) - wf.body[b].xyz) / wf.body[b].w; }

// a body's light in direction s (dx, dy: how that changes over a pixel)
vec3 BodyLight (int b, vec3 s, vec3 dx, vec3 dy)
{
	vec3 sx = normalize (s + dx), sy = normalize (s + dy);
	vec3 P = BodyPoint (b, s), Px = BodyPoint (b, sx), Py = BodyPoint (b, sy);
	float im = Impact (b, s);
	bool up = dot (s, wf.body[b].xyz) <= 0.0;
	int f0 = int (wf.bodyFace[b].x), n = int (wf.bodyFace[b].y), best = -1;
	float edge = 1.0;
	vec3 at = vec3 (0.0);
	for (int f = f0; f < f0 + n; f++) { // (the face it is most in the middle of)
		vec3 q = Shown (s, up || wf.faceCam[f].w < 0.0, P, im, wf.faceCam[f].xyz);
		vec3 c = vec3 (dot (wf.faceRow[3 * f].xyz, q), dot (wf.faceRow[3 * f + 1].xyz, q), dot (wf.faceRow[3 * f + 2].xyz, q));
		if (c.z <= 0.0) continue;
		float m = max (abs (c.x) * wf.faceRow[3 * f].w, abs (c.y) * abs (wf.faceCam[f].w)) / c.z;
		if (m < edge) edge = m, best = f, at = c;
		if (wf.faceRow[3 * f + 2].w > WF_FACES - 1.5 && m < 0.99) break; // (the first of them, and the finest)
	}
	if (best < 0) return vec3 (0.0);
	vec2 uv = at.xy / at.z;
	up = up || wf.faceCam[best].w < 0.0;
	vec3 q = Shown (sx, up, Px, Impact (b, sx), wf.faceCam[best].xyz);
	vec2 ux = vec2 (dot (wf.faceRow[3 * best].xyz, q), dot (wf.faceRow[3 * best + 1].xyz, q)) / max (dot (wf.faceRow[3 * best + 2].xyz, q), 1e-3 * at.z) - uv;
	q = Shown (sy, up, Py, Impact (b, sy), wf.faceCam[best].xyz);
	vec2 uy = vec2 (dot (wf.faceRow[3 * best].xyz, q), dot (wf.faceRow[3 * best + 1].xyz, q)) / max (dot (wf.faceRow[3 * best + 2].xyz, q), 1e-3 * at.z) - uv;
	vec2 k = vec2 (0.5, -0.5) * vec2 (wf.faceRow[3 * best].w, abs (wf.faceCam[best].w));
	float layer = wf.faceRow[3 * best + 2].w;
	vec3 c = layer > WF_FACES - 1.5 ? textureGrad (sharp, vec3 (uv * k + 0.5, 0.0), ux * k, uy * k).rgb : textureGrad (faces, vec3 (uv * k + 0.5, layer), ux * k, uy * k).rgb;
	return c * wf.faceRow[3 * best + 1].w;
}

vec2 Motion (vec2 ndc, vec3 s, int body)
{
	// the pixel of the last frame that showed the same: a step of Newton's
	// from this one, through the last frame's table
	vec3 t = s;
	if (body >= 0) t = normalize (BodyPoint (body, s) - wf.bodyThen[body].xyz);
	t = WfRow (wf.thenRow, t);
	vec2 inv = vec2 (1.0 / wf.thenRow[0].w, 1.0 / wf.thenRow[1].w);
	const float H = 3.0;
	vec2 h = 2.0 * H * wf.proj.zw;
	vec2 q = ndc;
	for (int i = 0; i < 2; i++) {
		vec3 f = WfSource (tableThen, wf.then, normalize (vec3 (q.x * inv.x, -q.y * inv.y, 1.0))).xyz;
		vec3 fx = WfSource (tableThen, wf.then, normalize (vec3 ((q.x + h.x) * inv.x, -q.y * inv.y, 1.0))).xyz - f;
		vec3 fy = WfSource (tableThen, wf.then, normalize (vec3 (q.x * inv.x, -(q.y + h.y) * inv.y, 1.0))).xyz - f;
		vec3 e = t - f;
		float a = dot (fx, fx), b = dot (fx, fy), c = dot (fy, fy), D = a * c - b * b;
		if (D <= 0.02 * a * c) break; // (folded there: none)
		vec2 r = vec2 (dot (e, fx), dot (e, fy));
		vec2 stp = H * vec2 (c * r.x - b * r.y, a * r.y - b * r.x) / D; // [px]
		float l = length (stp);
		if (l > 64.0) { stp *= 64.0 / l; i = 2; }
		q += stp * 2.0 * wf.proj.zw;
	}
	return (ndc - q) * 0.5;
}

void main ()
{
	vec2 ndc = vNdc - wf.jitter.xy;
	vec3 v = Ray (ndc);
	vec4 q = WfSource (tableNow, wf.now, v);
	if (q.w < -100.0) discard;
	vec3 s = q.xyz;
	// (how the source moves over a pixel: by differences through the table, not the quad's neighbours - a fold between them)
	vec3 dx = WfSource (tableNow, wf.now, Ray (ndc + vec2 (2.0 * wf.proj.z, 0.0))).xyz - s;
	vec3 dy = WfSource (tableNow, wf.now, Ray (ndc + vec2 (0.0, 2.0 * wf.proj.w))).xyz - s;
	float fold = clamp (1.85 * length (s - v), 0.0, 1.0);
	vec3 look = WfLook (q.w, fold, false);

	vec3 c = MilkyWay (s, fold) * look;
	float fp = max (length (dx), length (dy));
	for (int i = 0; i < int (wf.count.y); i++) {
		vec4 S = wf.sun[i];
		if (dot (s, S.xyz) <= 0.0) continue;
		// (smaller than a pixel: as wide as one, its light spread over it)
		float rs = max (S.w, 0.75 * fp), r = length (cross (s, S.xyz)) / rs;
		float in_ = clamp ((1.0 - r) * rs / max (fp, 1e-7) + 0.5, 0.0, 1.0);
		if (in_ <= 0.0) continue;
		float mu = sqrt (max (1.0 - r * r, 0.0));
		c += wf.sunColour[i].rgb * (in_ * (1.0 - 0.6 * (1.0 - mu)) * (S.w / rs) * (S.w / rs)) * WfLook (q.w, 0.0, true);
	}
	int seen = -1;
	vec3 tone = WfLook (q.w, fold, true);
	for (int b = int (wf.count.x) - 1; b >= 0; b--) { // (the farthest first)
		vec4 B = wf.body[b];
		float d = dot (s, B.xyz);
		if (d <= 0.0 && B.w * wf.bodyFace[b].z < 1.0) continue; // (from within its light: all round)
		float im = length (s * d - B.xyz) / B.w;
		if (im > wf.bodyFace[b].z) continue;
		c = c * (1.0 - WfCover (b, s)) + BodyLight (b, s, dx, dy) * tone;
		if (im < 1.0 && d > 0.0) seen = b;
	}
	outColor = vec4 (min (c, vec3 (wf.count.w)), 1.0);
	vec2 m = wf.jitter.w > 0.5 ? Motion (ndc, s, seen) : vec2 (0.0);
	outVelocity = abs (m.x) < 1e-6 ? vec2 (1e-6, m.y) : m; // (0: taa.glsl takes the sky's turning)
}
