// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Ground materials: scanned surfaces (Textures/Ground, Utils/GroundMat) laid
// over the planet's texture close to the camera, whose texels are metres
// across. The planet's texture gives the colour, the scan the variation
// about it (its colour as a ratio to its mean) and the relief.
//
// Placed on a triangular grid of the ground, each corner with the scan turned
// and shifted by its own hash, blended over the triangle: no repeat to be
// seen, and each about its corner without distortion, wherever on the sphere.
// The grid lies in the coordinate plane nearest to the ground's (the
// detail's points, DetPoint: integer and fraction, no loss of precision);
// where that plane changes the pattern breaks along a line, narrow, among
// the grid's own seams.
// Requires detailcore.glsl, atmosphere.glsl and the tile push constants.

layout(set = 4, binding = 0) uniform sampler2DArray gmColour; // rgb: ratio to the mean / 4, a: height (mean 0.5)
layout(set = 5, binding = 0) uniform sampler2DArray gmNormal; // xy, y up

const int GM_GRASS = 0, GM_DRYGRASS = 1, GM_LITTER = 2, GM_GRAVEL = 3, GM_SAND = 4, GM_DUNE = 5,
	GM_ROCK = 6, GM_STONY = 7, GM_SNOW = 8, GM_REGOLITH = 9, GM_DUST = 10, GM_MOSS = 11;
// size [m] of a scan, its height range [m] (groundmat.py), strength of its relief
const vec3 GM_LAYER[12] = vec3[12] (
	vec3 (1.6, 0.03, 0.8), vec3 (2.0, 0.02, 0.8), vec3 (3.0, 0.08, 0.7), vec3 (4.0, 0.05, 1.0), vec3 (2.5, 0.02, 1.0), vec3 (2.0, 0.026, 0.9),
	vec3 (2.5, 0.087, 1.0), vec3 (3.0, 0.12, 0.8), vec3 (3.0, 0.033, 1.0), vec3 (3.1, 0.054, 1.0), vec3 (0.4, 0.004, 1.0), vec3 (2.4, 0.03, 0.8));

struct GmSample { vec3 ratio; float height; vec3 grad; float shadow; };

// x / 2^e of an integer and a fraction: the whole part (returned) and the rest
int GmDiv (int I, float F, int e, out float f)
{
	int q; float g;
	if (e >= 0) { q = I >> e; g = (float (I - (q << e)) + F) * exp2 (float (-e)); }
	else { q = I << (-e); g = F * exp2 (float (-e)); }
	float fl = floor (g);
	f = g - fl;
	return q + int (fl);
}

// A scan at the point pt. N: the vertical (a direction that hardly changes
// about the point: the scan is placed by it), dx, dy: the ground's change
// per pixel (all in the planet frame); scale: the scan drawn larger; sun:
// its direction (zero: no shadows of the relief)
GmSample GmAt (DetPoint pt, vec3 N, vec3 dx, vec3 dy, int layer, float scale, vec3 sun)
{
	float size = GM_LAYER[layer].x * scale;
	int e = int (floor (log2 (0.75 * size)));
	float c = exp2 (float (e));
	vec3 an = abs (N);
	int k = an.x > an.y ? (an.x > an.z ? 0 : 2) : (an.y > an.z ? 1 : 2);
	// (x: along ia, y: along ib, z: along k. No components chosen by a number
	// at run time, nor lists: the ground's shader kept them in memory)
	ivec3 I = k == 0 ? pt.I.yzx : k == 1 ? pt.I.zxy : pt.I;
	vec3 F = k == 0 ? pt.F.yzx : k == 1 ? pt.F.zxy : pt.F, Nk = k == 0 ? N.yzx : k == 1 ? N.zxy : N;
	// the grid: s = (a - b/2) / c, t = b / c
	float fs, ft;
	int is = GmDiv (2 * I.x - I.y, 2.0 * F.x - F.y, e + 1, fs);
	int it = GmDiv (I.y, F.y, e, ft);
	bool up = fs + ft >= 1.0;
	vec3 w = up ? vec3 (fs + ft - 1.0, 1.0 - fs, 1.0 - ft) : vec3 (1.0 - fs - ft, fs, ft);
	ivec2 vtx[3] = ivec2[3] (up ? ivec2 (1, 1) : ivec2 (0, 0), up ? ivec2 (0, 1) : ivec2 (1, 0), up ? ivec2 (1, 0) : ivec2 (0, 1));
	w = w * w; w = w * w * w;  // (narrow seams: most of a triangle from one corner)
	w /= w.x + w.y + w.z;
	w = max (w - 0.1, 0.0); w /= w.x + w.y + w.z;
	vec3 ax = k == 0 ? vec3 (0.0, 1.0, 0.0) : k == 1 ? vec3 (0.0, 0.0, 1.0) : vec3 (1.0, 0.0, 0.0);
	vec3 E0 = normalize (ax - N * dot (ax, N)), F0 = cross (N, E0);
	GmSample r;
	r.ratio = vec3 (0.0), r.height = 0.0, r.grad = vec3 (0.0), r.shadow = 1.0;
	float wmax = max (w.x, max (w.y, w.z));
	for (int i = 0; i < 3; i++) {
		if (w[i] <= 0.0) continue;
		uint h = DetHash (ivec3 (is + vtx[i].x, it + vtx[i].y, 16 * layer + k), 9500u + uint (e + 8));
		float th = DetUnit16 (h) * 6.2831853, co = cos (th), si = sin (th);
		vec3 U = E0 * co + F0 * si, V = F0 * co - E0 * si;
		// from the corner, along the ground
		float ds = fs - float (vtx[i].x), dt = ft - float (vtx[i].y);
		vec3 v = vec3 (c * (ds + 0.5 * dt), c * dt, 0.0);
		v.z = -(v.x * Nk.x + v.y * Nk.y) / Nk.z;
		v = k == 0 ? v.zxy : k == 1 ? v.yzx : v;
		uint h2 = DetPcg (h);
		vec2 uv = vec2 (dot (v, U), dot (v, V)) / size + vec2 (float (h2 & 1023u), float ((h2 >> 10) & 1023u)) / 1024.0;
		vec2 gx = vec2 (dot (dx, U), dot (dx, V)) / size, gy = vec2 (dot (dy, U), dot (dy, V)) / size;
		vec4 t = textureGrad (gmColour, vec3 (uv, float (layer)), gx, gy);
		vec2 n = textureGrad (gmNormal, vec3 (uv, float (layer)), gx, gy).xy;
		n = n * 2.0 - 1.0 - 0.00392;
		float nz = sqrt (max (1.0 - dot (n, n), 0.04));
		r.ratio += w[i] * 4.0 * t.rgb;
		r.height += w[i] * t.a;
		r.grad += (w[i] / nz) * (V * n.y - U * n.x);
		// the relief's shadows: does it rise over the line to the sun, two steps along it (the main corner only)
		if (w[i] == wmax && dot (sun, sun) > 0.0) {
			float se = dot (sun, N);
			vec3 sh = sun - N * se;
			float sl = length (sh);
			if (se > 0.0 && sl > 0.05) {
				float H = GM_LAYER[layer].y * scale;
				float tn = se / sl; // (tan of its elevation)
				vec2 su = vec2 (dot (sh, U), dot (sh, V)) / sl;
				float reach = min (0.5 * H / tn, 0.06 * size);
				float over = 0.0;
				for (int j = 1; j <= 2; j++) {
					float q = reach * float (j) / 2.0;
					float hj = textureGrad (gmColour, vec3 (uv + su * q / size, float (layer)), gx, gy).a;
					over = max (over, (hj - t.a) * H - q * tn);
				}
				r.shadow = 1.0 - 0.85 * smoothstep (0.0, 0.12 * H, over);
			}
		}
	}
	r.grad *= GM_LAYER[layer].z;
	return r;
}

// (one more candidate for the two best)
void GmBest (int m, float s, inout int m0, inout float a, inout int m1, inout float b)
{
	if (s > a) b = a, m1 = m0, a = s, m0 = m;
	else if (s > b) b = s, m1 = m;
}

// The materials of a place by its colour, slope and the kind of world
// (tile.tracks.w): the two that share it most and the second's share
void GmChoose (int world, vec3 base, float slope, vec3 nse, float playa, float canopy, out int m0, out int m1, out float share)
{
	float a = 0.0, b = 0.0; // (the shares of the two)
	m0 = 0, m1 = 0;
	float mx = max (base.r, max (base.g, base.b)), mn = min (base.r, min (base.g, base.b));
	float lum = dot (base, vec3 (0.2126, 0.7152, 0.0722)), sat = (mx - mn) / max (mx, 1e-4);
	if (world == 1) { // the Earth
		float veg = smoothstep (-0.02, 0.06, (base.g - max (base.r, base.b)) / max (base.g + max (base.r, base.b), 1e-4));
		float snow = smoothstep (0.30, 0.45, lum) * (1.0 - smoothstep (0.10, 0.22, sat)) * (1.0 - playa);
		float cliff = smoothstep (0.22, 0.38, slope + 0.05 * nse.x);
		float open_ = (1.0 - snow) * (1.0 - cliff);
		float dark = 1.0 - smoothstep (0.018, 0.05, lum);
		float warm = smoothstep (0.0, 0.25, (base.r - base.b) / max (mx, 1e-4));
		GmBest (GM_GRASS, open_ * veg * (1.0 - 0.8 * dark) * (0.8 + 0.5 * nse.y), m0, a, m1, b);
		GmBest (GM_DRYGRASS, open_ * (0.35 * veg * (0.6 - nse.y) + 1.2 * veg * (1.0 - veg) + 0.35 * (1.0 - veg) * warm * (0.5 + nse.x) * (1.0 - smoothstep (0.15, 0.3, lum))), m0, a, m1, b);
		GmBest (GM_LITTER, open_ * max (veg * dark * 1.1, 1.6 * canopy), m0, a, m1, b);
		GmBest (GM_GRAVEL, open_ * (1.0 - veg) * (0.75 + 0.8 * nse.x) * (1.0 - 0.8 * playa), m0, a, m1, b);
		GmBest (GM_SAND, open_ * (1.0 - veg) * (0.6 - 0.6 * nse.x) * (0.4 + warm), m0, a, m1, b);
		GmBest (GM_DUNE, open_ * (1.0 - veg) * smoothstep (0.22, 0.36, lum) * warm * 1.6 * (1.0 - playa), m0, a, m1, b);
		GmBest (GM_ROCK, cliff * (1.0 - snow), m0, a, m1, b);
		GmBest (GM_STONY, open_ * (1.0 - veg) * (1.0 - warm) * 0.9 + 0.6 * cliff * (1.0 - cliff), m0, a, m1, b);
		GmBest (GM_SNOW, snow, m0, a, m1, b);
	} else if (world == 2) { // Mars, Titan
		float cliff = smoothstep (0.2, 0.4, slope + 0.05 * nse.x);
		GmBest (GM_GRAVEL, (1.0 - cliff) * (0.6 + nse.x), m0, a, m1, b), GmBest (GM_SAND, (1.0 - cliff) * (0.5 - nse.x), m0, a, m1, b), GmBest (GM_ROCK, cliff, m0, a, m1, b);
	} else if (world == 4) GmBest (GM_SNOW, 0.6 + nse.x, m0, a, m1, b), GmBest (GM_DUST, 0.4 - nse.x, m0, a, m1, b); // ice
	else if (world == 5) GmBest (GM_ROCK, 0.6 + nse.x, m0, a, m1, b), GmBest (GM_STONY, 0.4 - nse.x, m0, a, m1, b);   // Venus, lava
	else GmBest (GM_REGOLITH, 1.0, m0, a, m1, b);                                                     // airless
	a = max (a, 1e-3);
	share = b / (a + b);
}

// The satellite pictures' greens: bluish (the haze they were taken through),
// dark and flat. Plants reflect about a third as much blue as green and a
// little less red
vec3 GmGreens (vec3 c, float w)
{
	// (not snow in the shade: bluish all the way from red to blue)
	float veg = smoothstep (0.0, 0.10, (c.g - c.r) / max (c.g + c.r, 1e-4)) * smoothstep (0.02, 0.10, 1.0 - 0.5 * (c.r + c.b) / max (c.g, 1e-4));
	float L = dot (c, vec3 (0.2126, 0.7152, 0.0722));
	vec3 leaf = L * vec3 (0.86, 1.13, 0.42); // (luminance about 1)
	return mix (c, leaf, 0.75 * veg * w);
}

// The share of a place under trees, by its colour (as the core plants them,
// GroundScatter::CoverFactor FOREST, and the rain forest's rule in
// MakeObjects); rain: 1 in the rain forest
float GmCanopy (vec3 base, float sinLat, out float rain)
{
	vec3 c = pow (max (base, 0.0), vec3 (1.0 / 2.2));
	float sum = c.r + c.g + c.b + 1e-3, g = c.g / sum;
	rain = 1.0 - smoothstep (0.122, 0.208, abs (sinLat));
	float f = smoothstep (0.345, 0.385, g) * (1.0 - smoothstep (0.2, 0.36, sum / 3.0));
	return max (f, rain * smoothstep (0.345, 0.375, g) * (1.0 - smoothstep (0.42, 0.55, sum / 3.0)));
}

// Lay the materials over the ground at posView: its normal Nv, colour base,
// the sunlight's factor and the sky's. land: 0 on water; wild: 0 about bases. Returns how much
// the ground is covered by them (the older noise detail makes way)
float GroundMaterials (vec3 posView, inout vec3 Nv, inout vec3 base, float land, float playa, float wild, inout float sunShadow, inout float skyVis)
{
	int world = int (tile.tracks.w + 0.5);
	if (world == 0 || tile.refF.w <= 0.0) return 0.0; // (none, or a tile without the detail's points)
	float dist = length (posView);
	float footprint = dist * 2.0 * atm.misc.z / max (frame.jitter.w, 1.0); // (across the view)
	vec3 pdx = dFdx (posView), pdy = dFdy (posView);
	// (the greens put right from 30 m a pixel on in: no step anywhere)
	vec3 seen = base;
	if (world == 1) base = GmGreens (base, land * (1.0 - smoothstep (1.0, 30.0, footprint)));
	const float FAR = 1.2; // [m] a pixel: beyond, nothing of them is left
	float cover = land * (1.0 - smoothstep (0.5 * FAR, FAR, footprint));
	if (cover <= 0.0) return 0.0;
	mat3 v2p = mat3 (atm.viewToPlanet);
	DetPoint pt = detPixel;
	vec3 d = detPixelD;
	vec3 N = normalize (v2p * Nv);
	vec3 dx = v2p * pdx, dy = v2p * pdy;
	// (at most three samples along the longer side of a pixel's footprint: the eight of
	// the sampler, a dozen times over, took a millisecond of the ground seen flat)
	float lx = max (length (dx), 1e-9), ly = max (length (dy), 1e-9), lm = max (lx, ly) / 3.0;
	dx *= max (1.0, lm / lx), dy *= max (1.0, lm / ly);
	float slope = 1.0 - clamp (dot (N, d), 0.0, 1.0);
	// (patches: 32 and 8 m)
	ivec3 cell, p; vec3 sg;
	vec3 f = DetLattice (241, pt, 5, cell, p, sg);
	vec3 nse = vec3 (0.0);
	nse.x = DetNoise (cell, f, 9600u).w;
	f = DetLattice (242, pt, 3, cell, p, sg);
	nse.y = DetNoise (cell, f, 9601u).w;
	nse.xy = nse.xy * 0.7 + nse.yx * 0.3;
	// under trees the picture shows their crowns: close up the floor, leaf
	// litter in their shade, the sky mostly hidden
	float canopy = 0.0;
	if (world == 1 && footprint < 0.1) {
		float rain;
		canopy = GmCanopy (seen, d.y, rain) * wild * (1.0 - smoothstep (0.02, 0.1, footprint));
		base = mix (base, vec3 (0.050, 0.037, 0.021), canopy * mix (0.45, 0.85, rain));
		skyVis *= 1.0 - canopy * mix (0.4, 0.7, rain);
	}
	int m0, m1;
	float share;
	GmChoose (world, base, slope, nse, playa, canopy, m0, m1, share);
	vec3 sun = atm.sunDir.xyz;
	// near: life size; farther out the same scans eight times as large (tufts
	// become clumps, stones blocks), which hold their contrast to some 2 km
	float wn = 1.0 - smoothstep (0.02, 0.09, footprint), wf = smoothstep (0.012, 0.05, footprint);
	bool shadows = footprint < 0.02;
	vec3 ratio = vec3 (0.0), grad = vec3 (0.0);
	float sh = 1.0;
	for (int pass = 0; pass < 2; pass++) {
		float wp = pass == 0 ? wn : wf;
		if (wp <= 0.0) { if (pass == 0) continue; else break; }
		float sc = pass == 0 ? 1.0 : 8.0;
		GmSample a = GmAt (pt, d, dx, dy, m0, sc, shadows && pass == 0 ? sun : vec3 (0.0));
		if (pass == 0 && share > 0.22) {
			GmSample b = GmAt (pt, d, dx, dy, m1, sc, vec3 (0.0));
			// (the higher of the two shows, within a tenth of their heights)
			float x = clamp ((share - 0.5) * 2.0 + (b.height - a.height) * 1.2, -0.15, 0.15);
			float t = smoothstep (-0.15, 0.15, x) * smoothstep (0.22, 0.34, share);
			a.ratio = mix (a.ratio, b.ratio, t), a.grad = mix (a.grad, b.grad, t), a.shadow = mix (a.shadow, 1.0, t);
		}
		float amp = pass == 0 ? 1.0 : 0.6;
		ratio += wp * (a.ratio - 1.0) * amp, grad += wp * a.grad * amp;
		if (pass == 0) sh = mix (1.0, a.shadow, wn);
	}
	if (world >= 3 && footprint < 0.004) { // the regolith's grains, closest of all
		GmSample g = GmAt (pt, d, dx, dy, GM_DUST, 1.0, vec3 (0.0));
		float w = 1.0 - smoothstep (0.002, 0.004, footprint);
		ratio += w * (g.ratio - 1.0), grad += w * 0.8 * g.grad;
	}
	base = max (base * (1.0 + cover * ratio), 0.0);
	grad *= cover;
	grad -= N * dot (grad, N);
	N = normalize (N - grad);
	Nv = normalize (transpose (v2p) * N);
	sunShadow *= mix (1.0, sh, cover);
	skyVis *= 1.0 - 0.35 * cover * clamp (length (grad) - 0.2, 0.0, 1.0);
	return cover;
}
