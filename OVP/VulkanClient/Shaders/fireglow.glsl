// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The light of burning gas (fireball.glsl, crashcolumn.frag)

// a fire's light at a display exposure (frame.camera.y * 4) far above the
// day's: held down, so that at night too its hot and dark parts and its
// colours are told apart (a camera set for the fire, not for the night; the
// meter takes a second or two to follow, longer than the fire lasts).
// Must match FireballRenderer::NightGain and particles.glsl FireNightGain
float FbNightGain (float display) { return display > 0.65 ? 0.65 * (1.0 + 0.03 * log (display / 0.65)) / display : 1.0; } // (0.5-0.75: the day's exposure during a crash)

// the night sky's light on smoke (its irradiance / pi), seen at a display
// exposure for the dark: airglow, stars, the glow of towns, as bright as the
// sky behind it is shown. dark: 0 by day .. 1
vec3 FbNightSky (float display, float dark) { return vec3 (1.0, 0.98, 0.95) * (0.28 * dark / max (display, 0.65)); }

// radiance of a blackbody at temperature T [K], scene-linear (1 ~ a sunlit
// white surface), as a camera balanced for daylight sees it: its
// brightness as steep as a real one's: 21 at 2100 K (yellow-orange),
// 0.3 of that at 1850 K (a dark orange), 0.1 at 1700 K; cooled soot black. Its colour from
// Planck's law at three wavelengths (red, green, blue) at a lower colour
// temperature (0.82 T: photographs' fire orange is about (1, 0.35, 0.01)
// linear - at its own temperature it displayed a pale tan), rising to
// 1.1 T for the hottest (the flash's white-yellow)
vec3 FbPlanck (float T)
{
	const vec3 lam = vec3 (0.61, 0.55, 0.465); // [um]
	T = max (T, 500.0);
	float Tc = T * mix (0.82, 1.1, smoothstep (2200.0, 2500.0, T));
	vec3 b = 1.0 / (lam * lam * lam * lam * lam * (exp (14388.0 / (lam * Tc)) - 1.0));
	float y = dot (b, vec3 (0.2126, 0.7152, 0.0722));
	float L = exp (-20000.0 * (1.0 / T - 1.0 / 2100.0));
	// (at its real radiance - a 2100 K blackbody about 8e5 cd/m^2, 21 -
	// steep above as below, no hold: exposure plan M2)
	return b / max (y, 1e-30) * (21.0 * L);
}
