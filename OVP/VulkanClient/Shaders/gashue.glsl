// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The share of a reentry's gas light that is shown (display: the display's
// exposure, glow: the gas's, 0 to 1; its light goes with the square): with the camera
// open for the night the gas is held at its brightness by day, as a fire is
// (fireglow.glsl FbNightGain) - its colours and streaks were lost in one
// flat pale sheet; a faint one, high up or slow, stays fainter (but seen against the night sky). Must match SheathState::Hold
float GasHold (float display, float glow)
{
	float v = display * max (glow * glow, 1e-6), rise = smoothstep (0.0, 0.8, glow);
	float most = 0.65 * (0.02 + 0.98 * rise + 0.32 * (1.0 - rise) * glow / (glow + 0.08));
	return v > most ? most * (1.0 + 0.03 * log (v / most)) / v : 1.0;
}

// The light c (scene-linear) of the gas so that it keeps its colour on the
// display. The display's curve (tonemap.frag Curve) mixes white into what is
// brighter than its shoulder: a saturated red-pink some times white was
// shown as a pastel. So beyond the shoulder the gas gets brighter by the log
// only, its hottest part turns yellow-white, and the white the curve will
// mix in is taken out beforehand (fire goes to gold instead, firehue.glsl)
vec3 GasHue (vec3 c, float display)
{
	float m = max (c.r, max (c.g, c.b)), v = m * display;
	if (v <= 0.6) return c;
	float t = log2 (1.0 + (v - 0.6) * 10.0), hot = max (t - 3.0, 0.0);
	c = mix (c / m, vec3 (1.0, 0.84, 0.58), 0.9 * smoothstep (2.5, 6.0, t));
	c = mix (c, vec3 (1.0, 0.95, 0.86), smoothstep (4.5, 7.0, t));
	float o = 0.6 + 0.07 * t + 0.20 * hot * sqrt (hot); // (some times white and more: white-hot, not one flat orange)
	float x = 2.5 * (o - 0.6), s = x / (1.0 + x), w = 0.4 * s * s * (1.0 - smoothstep (4.0, 6.0, t)); // (Curve's, of o; not all of it: the hottest gas is nearly white in photographs)
	return max ((c - w) / (1.0 - w), vec3 (0.0)) * (o / display);
}
