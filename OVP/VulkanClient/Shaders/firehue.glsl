// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The hue of a fire's light c (scene-linear) as film takes it, by its
// brightness on the display (display: the display's exposure): red clips
// first and green follows, so that it goes from orange through gold to a
// yellow-white. The display's curve whitens all channels alike, and a
// clipped orange (1, 0.45, 0.1) came out pink
vec3 FireHue (vec3 c, float display)
{
	float m = max (c.r, max (c.g, c.b));
	if (m <= 0.0) return c;
	float L = log2 (max (m * display, 1e-6));
	float s = smoothstep (-2.6, 2.2, L);
	vec3 h = c / m;
	h.g = mix (h.g, max (h.g, 0.85), s);
	h.b = mix (h.b, 0.005 + 0.13 * smoothstep (0.5, 2.0, L) + 0.45 * smoothstep (1.2, 3.5, L), min (2.2 * s, 1.0)); // (far over white: a warm white, not lemon)
	// (in the dark, the camera wide open, the picture is brighter and its glare adds white: yellower for it, or the core came out salmon)
	float dark = clamp (log2 (max (display, 1.0)) / 14.0, 0.0, 1.0);
	h.g = mix (h.g, max (h.g, 0.93), dark * s), h.b *= 1.0 - 0.45 * dark;
	return h * m;
}
