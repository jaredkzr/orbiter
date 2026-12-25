// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The shapes of the volumetric clouds: shared by the weather map
// (cloudweather.comp), the march (clouds.comp) and the clouds' shadows
// (atmosphere.glsl)

// The planet's cloud tiles (1.2 km a texel at best) say how much cloud is
// where. The weather map around the camera breaks that into clouds:
//   r: cover of a column (0: none), g: height of the cloud's top, b: of its
//   base (both 0..1 of the shell)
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
	// clusters of 5 to 10 km, clouds of 1 to 3 km (each spread to 0..1)
	float n1 = smoothstep (0.30, 0.72, textureLod (shape, y / 31000.0, 0.0).r);
	float n2 = smoothstep (0.30, 0.72, textureLod (shape, x / 11300.0, 0.0).r);
	float n = 0.45 * n1 + 0.55 * n2;
	// cover: the noise over a threshold that falls with the opacity
	float c = clamp ((n - 0.88 * (1.0 - f)) / 0.3, 0.0, 1.0) * smoothstep (0.0, 0.06, a);
	// tops: low where the layer is thin, towers where it is thick
	float top = mix (0.17, 0.80, f * f) * mix (0.3, 1.25, n);
	float base = 0.05 * n1 * (1.0 - 0.5 * f);
	return vec3 (c, clamp (top + base, 0.0, 1.0), base);
}

// density (0..1) at the point x, h: height in the shell (0..1), w: the
// weather map there, lod: of the noise; detail: with the small billows
float CloudDensity (sampler3D shape, sampler3D det, vec3 x, float h, vec4 w, float lod, bool detail)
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
	if (d <= 0.0) return 0.0;
	if (detail) {
		// the small ones eat the edges: wisps at the base, knobs above
		float e = textureLod (det, x / 610.0, lod + 1.0).r;
		e = mix (e, 1.0 - e, clamp (t * 5.0, 0.0, 1.0));
		d -= 0.2 * e;
	}
	return clamp (d * 5.0, 0.0, 1.0) * mix (0.4, 1.0, t); // (thicker towards the top)
}
