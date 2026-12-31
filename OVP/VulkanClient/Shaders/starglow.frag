// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// What surrounds a star seen close (Scene::DrawStarGlow), by its kind:
// - like the Sun: the corona's streamers, prominences at the limb; a red
//   dwarf's more and larger
// - hot: a wide wind, streaming out
// - a giant: a deep, clumpy envelope
// - a white dwarf: a thin rim
// - a neutron star: a thin glow and two jets along the spin axis (as the
//   Crab's and Vela's), knots moving out along them; its field unseen, but a
//   magnetar's holds a few arcs of hot plasma close over the surface
// Artistic: really far fainter than the disc. The light is given as shown
// (Scene: held to the exposure), so that it is seen beside the disc

#version 450
#extension GL_GOOGLE_include_directive : require

#include "magnetar.glsl"

layout(push_constant) uniform Draw {
	vec4 ax, ay, az; // the star's axes (view space; y: the spin axis); ax.w: its radius; a neutron star's: ay.w: its wind's rings (0..1), az.w: a magnetar's 2GM/(R c^2) (0: another kind, no arcs)
	vec4 centre;     // xyz: the star (view space), w: its kind (0 like the Sun .. 4: Scene::DrawStarGlow)
	vec4 colour;     // the corona's light at the limb
	vec4 proj;       // the projection: x, y scale, x, y offset
	vec4 prm;        // x: depth, y: time [s], z: seed, w: activity (0..1)
	vec4 jet;        // rgb: the jets' light, w: their length
} draw;

layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 outColor;

float Hash (vec3 p)
{
	p = fract (p * 0.1031);
	p += dot (p, p.zyx + 31.32);
	return fract ((p.x + p.y) * p.z);
}

float Noise (vec3 p)
{
	vec3 i = floor (p), f = fract (p);
	f = f * f * (3.0 - 2.0 * f);
	return mix (mix (mix (Hash (i), Hash (i + vec3 (1, 0, 0)), f.x), mix (Hash (i + vec3 (0, 1, 0)), Hash (i + vec3 (1, 1, 0)), f.x), f.y),
	            mix (mix (Hash (i + vec3 (0, 0, 1)), Hash (i + vec3 (1, 0, 1)), f.x), mix (Hash (i + vec3 (0, 1, 1)), Hash (i + vec3 (1, 1, 1)), f.x), f.y), f.z);
}

float Fbm (vec3 p)
{
	return (Noise (p) + 0.5 * Noise (p * 2.03 + 7.1) + 0.25 * Noise (p * 4.1 + 3.7)) / 1.75;
}

// the light of the jets along the ray d (b: its distance from the star's
// centre in radii, tc: along it)
float Jets (vec3 d, float b, float tc)
{
	vec3 c = draw.centre.xyz, A = draw.ay.xyz;
	float R = draw.ax.w, L = draw.jet.w, k = dot (d, A), den = max (1.0 - k * k, 1e-4);
	// (where the ray passes nearest the axis: z along it)
	float dc = dot (d, c), z = (k * dc - dot (A, c)) / den, t = dc + k * z;
	if (b < 1.0 && t > tc && tc > 0.0) return 0.0; // (behind the star)
	float t0 = t;
	if (t < 0.0) t = 0.0, z = -dot (A, c); // (behind the camera: what is about the camera, when it is in the jet)
	float h = abs (z), rho = length (d * t - c - A * z), w = 0.3 * R + 0.035 * h;
	if (rho > 3.0 * w || h > L) return 0.0;
	float side = dot (cross (A, d), d * t - c) / (w * max (sqrt (den), 0.05)); // (across it, signed: no edge where it changes side)
	float x = rho / w, s = sign (z), lh = log2 (h / R + 1.0);
	// (alike at every scale: knots and wisps by the distance's logarithm)
	float knots = 0.5 + 1.0 * Noise (vec3 (lh * 5.0 - draw.prm.y * 0.35, s * 5.0, draw.prm.z));
	float wisp = 0.65 + 0.7 * Noise (vec3 (lh * 9.0 - draw.prm.y * 0.5, side * 2.5, s * 9.0 + draw.prm.z));
	float I = (0.55 * exp (-x * x) + 0.9 * exp (-x * x * 9.0)) * knots * wisp;
	I *= 0.5 + 0.5 * t0 / (abs (t0) + w);
	I *= smoothstep (0.5 * R, 1.6 * R, h) * (1.0 - smoothstep (0.25 * L, L, h));
	// (seen nearly along it: fading towards where it runs past the camera)
	return I * min (inversesqrt (den), 2.0) * smoothstep (0.03, 0.3, den);
}

// a young pulsar's wind (the Crab's, Vela's): in the plane of its equator an
// inner ring of knots and a broad torus of wisps moving slowly out, brighter
// where it comes towards the camera
float Wind (vec3 d, float b, float tc)
{
	vec3 c = draw.centre.xyz, A = draw.ay.xyz;
	float k = dot (d, A), R = draw.ax.w, L = draw.jet.w, ak = abs (k);
	float t = dot (c, A) / (ak < 1e-4 ? 1e-4 : k);
	vec3 p = d * t - c;
	float r = length (p), lr = log2 (max (r / R, 1e-3)), fw = fwidth (lr);
	if (t <= 0.0 || r > 0.6 * L || r < 2.0 * R || (b < 1.0 && t > tc)) return 0.0;
	vec3 u = p / r;
	float sa = dot (u, draw.ax.xyz), ca = dot (u, draw.az.xyz), T = draw.prm.y, seed = draw.prm.z;
	float x = r / (0.13 * L), ring = exp (-pow ((x - 1.0) / 0.10, 2.0)) * (0.45 + 1.1 * Noise (vec3 (sa * 7.0, ca * 7.0, seed + T * 0.05)));
	float y = (r / (0.13 * L) - 2.3) / 0.75, torus = exp (-y * y);
	// (wisps: broken arcs of all lengths moving outwards, fading where a pixel holds several)
	float ph = lr * 9.0 - T * 0.25, w = Noise (vec3 (sa * 2.2, ca * 2.2, ph + seed)) * 0.6 + Noise (vec3 (sa * 5.0, ca * 5.0, ph * 2.3 + seed)) * 0.4;
	w = mix (0.25, smoothstep (0.42, 0.85, w), 1.0 - smoothstep (0.04, 0.15, fw));
	float I = 0.8 * ring + torus * (0.14 + 0.75 * w) + 0.10 * (0.3 + w) * smoothstep (0.15, 0.9, x) * (1.0 - smoothstep (0.9, 1.1, x));
	float beam = 1.0 - 0.6 * dot (u, d); // (its near side comes towards the camera)
	return I * beam * beam * smoothstep (0.02, 0.2, ak) * (1.0 - smoothstep (0.35 * L, 0.6 * L, r));
}

// a magnetar's arcs of plasma along the ray d (b: its distance from the
// star's centre in radii, tc: along it): uneven, of strands, each slowly
// brighter and dimmer on its own (never a flash)
float Arcs (vec3 d, float b, float tc)
{
	const float REACH = 2.1;
	if (b > REACH || tc < -REACH * draw.ax.w) return 0.0;
	float R = draw.ax.w, u = draw.az.w, seed = draw.prm.z, T = draw.prm.y;
	mat3 F = mat3 (draw.ax.xyz, draw.ay.xyz, draw.az.xyz);
	vec3 o0 = -(draw.centre.xyz * F) / R, rd = d * F;
	float D = max (length (o0), 1.0001), mid = -dot (o0, rd), b2 = dot (o0, o0) - mid * mid;
	vec3 a = o0 / D;
	float hr = sqrt (max (REACH * REACH - b2, 0.0)), t = max (mid - hr, 0.0), t1 = mid + hr;
	if (b2 < 1.0 && mid > 0.0) t1 = mid - sqrt (1.0 - b2); // (the star before what is behind it)
	vec3 cen[MAGNETAR_ARCS], X[MAGNETAR_ARCS], Y[MAGNETAR_ARCS], Z[MAGNETAR_ARCS];
	vec4 par[MAGNETAR_ARCS]; // (its circle's radius, its width, its light, size)
	for (int i = 0; i < MAGNETAR_ARCS; i++) {
		vec3 f1, f2;
		float lean, lift, size;
		MagnetarArc (i, seed, f1, f2, lean, lift, size);
		vec3 m = 0.5 * (f1 + f2), up = normalize (m);
		X[i] = normalize (f1 - f2);
		Y[i] = up * cos (lean) + cross (X[i], up) * sin (lean);
		Z[i] = cross (X[i], Y[i]);
		cen[i] = m + Y[i] * lift;
		float hc = 0.5 * length (f1 - f2), ph = MagnetarHash (seed + 5.0 + 17.0 * float (i));
		par[i] = vec4 (sqrt (hc * hc + lift * lift), mix (0.028, 0.055, size), 0.70 + 0.30 * sin (6.2832 * (T / mix (30.0, 60.0, ph) + ph)), size);
	}
	float k1 = 1.0 / ((1.0 - 1.0 / D) * (1.0 - u)) - 1.0, sum = 0.0;
	for (int n = 0; n < 180 && t < t1; n++) {
		vec3 p = o0 + rd * t;
		float r = length (p);
		// (seen where the star's bent light shows its feet: star.frag's
		// NeutronStar; less higher up)
		float c = dot (p, a) / r, k = 1.0 + k1 / (r * r * r), h = 0.5 * (1.0 - c), h4 = h * h * h * h;
		float cp = 1.0 - 2.0 * clamp (h * k / (1.0 + (k - 1.0) * h4), 0.0, 1.0);
		vec3 s = p / r - a * c;
		p = r * (a * cp + s / max (length (s), 1e-6) * sqrt (max (1.0 - cp * cp, 0.0)));
		float near = 1.0, I = 0.0;
		for (int i = 0; i < MAGNETAR_ARCS; i++) {
			vec3 q = p - cen[i];
			vec3 l = vec3 (dot (q, X[i]), dot (q, Y[i]), dot (q, Z[i]));
			float lr = length (l.xy), w = par[i].y;
			vec2 e = vec2 (lr - par[i].x, l.z);
			float dist = length (e);
			near = min (near, max (dist - 3.5 * w, 0.0));
			if (dist > 4.0 * w) continue;
			// (not a perfect circle: wandering, wider at the top; strands
			// twisted about each other, knots creeping along them)
			vec2 dir = l.xy / max (lr, 1e-4);
			float fi = float (i) * 7.3 + seed, top = smoothstep (0.0, 1.0, dir.y);
			e += w * 1.6 * (vec2 (Noise (vec3 (dir * 2.2, fi)), Noise (vec3 (dir * 2.2, fi + 3.0))) - 0.5);
			w *= 0.75 + 0.6 * top;
			vec2 v = e / w;
			float tw = 1.8 * dir.x, ct = cos (tw), st = sin (tw);
			vec2 vt = vec2 (ct * v.x - st * v.y, st * v.x + ct * v.y);
			float strand = smoothstep (0.35, 0.8, Noise (vec3 (vt * 2.1, dir.x * 2.0 + fi)));
			float knot = 0.45 + 1.1 * Noise (vec3 (dir * 4.5, fi + T * 0.06));
			I += exp (-dot (v, v)) * (0.25 + 1.5 * strand) * knot * (1.25 - 0.6 * top) * par[i].z / par[i].y;
		}
		float dt = max (0.6 * near, 0.008);
		sum += I * min (dt, t1 - t);
		t += dt;
	}
	return sum;
}

void main ()
{
	vec3 d = normalize (vec3 ((vNdc - draw.proj.zw) / draw.proj.xy, 1.0)), c = draw.centre.xyz;
	float R = draw.ax.w, tc = dot (c, d), t = draw.prm.y, seed = draw.prm.z, act = draw.prm.w;
	// (the ray's nearest place to the star; the camera, with the star behind it)
	vec3 q = d * max (tc, 0.0) - c;
	float b = length (q) / R, x = b - 1.0;
	int kind = int (draw.centre.w + 0.5);
	vec3 col = vec3 (0.0);
	float wind = Wind (d, b, tc); // (its derivatives: outside any branch)
	// (just within the limb too, fading: no line between disc and corona)
	float inner = smoothstep (-0.002, 0.001, x);
	x = max (x, 0.0);
	if (inner > 0.0 && x < 6.0 && draw.colour.r + draw.colour.g + draw.colour.b > 0.0) {
		vec3 l = vec3 (dot (draw.ax.xyz, q), dot (draw.ay.xyz, q), dot (draw.az.xyz, q)) / (b * R); // (the place on the limb, the star's frame)
		float s = Fbm (l * 2.6 + seed), rays = Noise (l * 17.0 + seed) * 0.6 + Noise (l * 39.0 + seed) * 0.4;
		float I, lift = 0.0;
		if (kind == 0) { // like the Sun, red dwarfs
			float str = smoothstep (0.35, 0.75, s);
			I = 0.50 * exp (-x / 0.030) + 0.17 * exp (-x / 0.14) * (0.25 + 1.2 * str) + 0.05 * exp (-x / (0.2 + 0.55 * str)) * str * (0.2 + 1.2 * rays);
			// (prominences: arches of cool gas)
			// (threads bent over by the field: folded noise, stirred, over the
			// limb's active places, fading upwards)
			float n = Fbm (l * 4.5 + seed * 1.7 + vec3 (0.0, t * 2e-4, 0.0)), on = smoothstep (0.60 - 0.12 * act, 0.72, n), hgt = 0.03 + 0.09 * act;
			vec3 pq = l * 16.0 + seed + vec3 (x * 9.0) + 1.1 * Noise (l * 11.0 + vec3 (x * 22.0));
			float thr = 1.0 - abs (2.0 * Noise (pq) - 1.0), thr2 = 1.0 - abs (2.0 * Noise (pq * 2.3 + 4.0) - 1.0);
			lift = on * exp (-x / hgt) * (0.9 * pow (thr, 5.0) + 0.5 * pow (thr2, 6.0));
			lift += 0.5 * exp (-x / 0.006) * (0.6 + 0.8 * rays); // (the chromosphere, a thin red rim)
		} else if (kind == 1) { // hot: the wind
			float flow = Fbm (l * 9.0 + seed) * 0.6 + 0.6 * Noise (l * 24.0 + vec3 (log (b) * 9.0 - t * 0.15));
			I = 0.6 * exp (-x / 0.05) + 0.24 * exp (-x / 0.22) * (0.25 + 1.0 * flow) + 0.035 * exp (-x / 0.7) * rays * flow;
		} else if (kind == 2) { // a giant: its envelope
			float clump = Fbm (l * (5.0 + 1.4 * x) + seed + vec3 (0.0, t * 4e-3, 0.0)), lump = Fbm (l * 7.0 + seed + 11.0);
			I = 0.55 * exp (-x / (0.015 + 0.10 * lump * lump)) + 0.30 * exp (-x / 0.22) * smoothstep (0.25, 0.8, clump) + 0.03 * exp (-x / 0.6) * s;
		} else if (kind == 3) // a white dwarf
			I = 0.7 * exp (-x / 0.02) + 0.16 * exp (-x / 0.14) + 0.04 * exp (-x / 0.6);
		else // a neutron star
			I = 0.6 * exp (-x / 0.05) + 0.2 * exp (-x / 0.5);
		// (what lies before the camera, of a corona about it: no edge abeam of the star)
		float ahead = 0.5 + 0.5 * tc / (abs (tc) + 0.6 * b * R);
		I *= (1.0 - smoothstep (3.5, 6.0, x)) * inner * ahead;
		lift *= inner;
		float lum = dot (draw.colour.rgb, vec3 (0.2126, 0.7152, 0.0722));
		// (fainter: of a deeper colour, no olive or grey haze; the Sun's stays pearly)
		vec3 tint = pow (max (draw.colour.rgb / max (lum, 1e-30), vec3 (1e-3)), vec3 (1.0, draw.colour.r > draw.colour.b ? 1.25 : 1.0, 1.0) * (kind == 0 && act < 0.4 ? 0.7 : 1.0 + 0.7 * smoothstep (0.0, 0.6, x)));
		col = tint / max (dot (tint, vec3 (0.2126, 0.7152, 0.0722)), 1e-6) * lum * I;
		col += lum * vec3 (1.9, 0.38, 0.16) * lift;
	}
	if (kind == 4 && draw.az.w > 0.0 && draw.colour.b > 0.0) {
		float arcs = Arcs (d, b, tc);
		col += dot (draw.colour.rgb, vec3 (0.2126, 0.7152, 0.0722)) * vec3 (0.50, 0.72, 1.35) * 0.55 * arcs;
	}
	if (draw.jet.w > 0.0) col += draw.jet.rgb * Jets (d, b, tc);
	if (draw.ay.w > 0.0) col += draw.ay.w * wind * vec3 (0.62, 0.80, 1.15) * draw.jet.b / 1.25;
	if (col.r + col.g + col.b <= 0.0) discard;
	outColor = vec4 (col, 0.0);
}
