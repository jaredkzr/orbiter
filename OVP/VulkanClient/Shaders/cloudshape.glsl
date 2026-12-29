// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The shapes of the volumetric clouds: shared by the weather map
// (cloudweather.comp), the march (clouds.comp) and the clouds' shadows
// (atmosphere.glsl)

// The planet's cloud tiles (1.2 km a texel at best) say how much cloud is
// where. The weather map around the camera breaks that into clouds:
//   r: cover of a column (0: none), g: height of the cloud's top, b: of its
//   base (both 0..1 of the shell), a: near high ground reaching into the
//   layer the depth of the wisps over the base, of WISPS (0: none, as over
//   all other land: CloudRelief)
// and the skip map says which blocks of 8x8 of its texels hold any (a linear
// sample of 0: none within half a block)

// the noise's volumes repeat every 6 km; the large slices are turned
// against each other so that no period shows from above
const mat3 CLOUD_TURN = mat3 (0.36, 0.48, -0.8, -0.8, 0.6, 0.0, 0.48, 0.64, 0.6);

// opacity a (0..1) of the planet's layer at the point x (planet frame [m],
// with the wind's drift): the weather map's column (rgb)
vec3 CloudColumn (sampler3D shape, float a, vec3 x)
{
	if (a <= 0.0) return vec3 (0.0);
	float f = smoothstep (0.0, 0.7, a);
	vec3 y = CLOUD_TURN * x;
	// clusters of 5 to 10 km, clouds of 1 to 3 km, single ones of 500 m
	// (each spread to 0..1)
	float n1 = smoothstep (0.30, 0.72, textureLod (shape, y / 31000.0, 0.0).r);
	float n2 = smoothstep (0.30, 0.72, textureLod (shape, x / 11300.0, 0.0).r);
	float n3 = smoothstep (0.30, 0.72, textureLod (shape, y / 4100.0, 0.0).r);
	float n = 0.4 * n1 + 0.4 * n2 + 0.2 * n3;
	// cover: the noise over a threshold that falls with the opacity
	float c = clamp ((n - 0.86 * (1.0 - f)) / 0.36, 0.0, 1.0) * smoothstep (0.0, 0.06, a);
	// tops: low where the layer is thin, towers where it is thick
	float top = mix (0.17, 0.80, f * f) * mix (0.25, 1.25, n);
	// bases: flat under single clouds, hanging in rolls under a closed layer
	float base = 0.05 * n1 * (1.0 - 0.5 * f) + 0.06 * f * n3;
	return vec3 (c, clamp (top + base, 0.0, 1.0), base);
}

const float WISPS = 0.25;

// The column w (CloudColumn) at x near high ground whose envelope reaches e
// (0..1 of the shell) over the shell's base; lee: how far on its lee side
// (0..1), a: the planet's layer there. A flat, closed base cut the summits
// off like a saw: about them it is higher and torn, with gaps, on the lee
// side lower again (a banner); mountains far over the base stand out of the
// layer, its tops below their summits.
vec4 CloudRelief (sampler3D shape, vec3 w, float a, vec3 x, float e, float lee)
{
	if (e <= 0.0) return vec4 (w, 0.0);
	float k = smoothstep (0.0, 0.04, e);
	float n = smoothstep (0.30, 0.70, textureLod (shape, x.zxy / 5300.0, 0.0).r);
	float n2 = smoothstep (0.30, 0.70, textureLod (shape, CLOUD_TURN * x.yzx / 2300.0, 0.0).r);
	n = 0.6 * n + 0.4 * n2;
	w.r = max (w.r, 0.6 * k * lee * smoothstep (0.05, 0.4, a));
	float rise = min (e, 0.16) * mix (0.5, 1.6, n) * (1.0 - 0.6 * lee);
	float high = smoothstep (0.12, 0.30, e);
	w.b += 0.45 * rise;
	float wisps = 0.55 * rise + 0.03 * k;
	w.g = mix (max (w.g, w.b + wisps + 0.08), min (w.g, mix (0.45, 0.8, n) * e), high);
	w.r *= 1.0 - 0.35 * k * n * (1.0 - lee);
	if (w.g <= w.b + 0.01) w.r = 0.0;
	return vec4 (clamp (w, 0.0, 1.0), clamp (wisps / WISPS, 0.0, 1.0));
}

// density (0..1) at the point x, h: height in the shell (0..1), w: the
// weather map there, lod: of the noise; detail: 0: none, 1: with the small
// billows, up to 2: the smallest too (near the camera)
float CloudDensity (sampler3D shape, sampler3D det, vec3 x, float h, vec4 w, float lod, float detail)
{
	float t = (h - w.b) / max (w.g - w.b, 0.02);
	if (w.r <= 0.0 || t <= 0.0 || t >= 1.0) return 0.0;
	float s = smoothstep (0.25, 0.75, textureLod (shape, x / 6000.0, lod).r);
	// a flat base (hanging a little lower here and there), a rounded top
	float prof = smoothstep (0.0, 0.05, t - 0.07 * (1.0 - s)) * (1.0 - t * t);
	float c = w.r * prof;
	// billows of 100 to 500 m
	float b = textureLod (det, x / 2100.0, lod - 0.5).r;
	b = smoothstep (0.25, 0.95, b);
	float d = 0.6 * s + 0.4 * b - (1.0 - c);
	float thin = 1.0, cut = 0.0;
	if (w.a > 0.0) {
		// (about a summit: torn wisps first, closing upwards)
		float y = clamp ((h - w.b) / (WISPS * w.a), 0.0, 1.0);
		d -= 0.3 * (1.0 - y);
		thin = 0.12 + 0.88 * y * y;
		cut = 0.02 * (1.0 - y); // (nothing for the faintest: a march through it for no picture)
	}
	if (d <= 0.0) return 0.0;
	if (detail > 0.0) {
		// the small ones eat the edges: wisps at the base, knobs above
		float up = clamp (t * 5.0, 0.0, 1.0);
		float e = textureLod (det, x / 530.0, lod + 0.5).r;
		d -= 0.28 * mix (e, 1.0 - e, up);
		if (detail > 1.0 && d > 0.0) {
			e = textureLod (det, x.zxy / 140.0, lod).r;
			d -= 0.14 * (detail - 1.0) * mix (e, 1.0 - e, up);
		}
	}
	return max (thin * clamp (d * 5.0, 0.0, 1.0) * mix (0.4, 1.0, t) - cut, 0.0); // (thicker towards the top)
}
