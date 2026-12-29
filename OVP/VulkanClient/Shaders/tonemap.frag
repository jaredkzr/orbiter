// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// HDR scene + bloom -> display. The curve is the identity up to SHOULDER and
// approaches 1 smoothly above, so that normally lit scenes are unchanged
// and only highlights are compressed: slowly (highlights many times white
// keep their gradients rather than a flat white), the brightest channel
// with the others in proportion (the colour kept), whitening as it
// saturates. The Cinematic picture style (PostFX::Look) prints it first:
// contrast and saturation about mid-grey, a glow on what is above white,
// and a shoulder that reaches white (whiteX).

#version 450
#extension GL_GOOGLE_include_directive : require

layout(set = 0, binding = 0) uniform sampler2D scene;
layout(set = 1, binding = 0) uniform sampler2D bloom;
layout(set = 2, binding = 0) readonly buffer Exposure { float logExposure, avgLogLum, sunSeen, sunPeak, slow, since, count, opening, darkLift; } autoExp; // (adapt.comp)
layout(set = 3, binding = 0) uniform sampler2D surround; // the light about each place (PostFX::eyeLevel)
layout(set = 4, binding = 0) uniform sampler3D localGrid; // the light of each place (localgrid.comp)

layout(push_constant) uniform Params {
	float exposure;
	float bloomStrength;
	float flareStrength;
	float aspect;     // width / height
	float autoExposure; // 1: scale by the adapted exposure
	float sunU, sunV; // the sun on the screen (lens flare; floats: a vec2 would be aligned to 8 bytes)
	float sunValid;   // 1: in front of the camera
	float contrast;   // the picture style's print: contrast about mid-grey (1: none, the camera)
	float bloomNorm;  // the bloom chain's total gain (its levels' weights summed)
	float sunDiscR;   // the Sun's disc radius [screen heights]
	float saturation; // (the print's; 1: none)
	float veilX, veilY, veilZ; // the Sun's direction (view space) for the lens's stray light (veil.glsl)
	float veilK;               // its strength (0: none)
	float invProjX, invProjY;  // 1 / the projection's x and y factors
	float invPreExp;           // 1 / the camera's pre-exposure: the scene image holds P times the light (M3)
	float glow;                // the highlights' glow: a share of the light above white, spread a few pixels (0: none)
	float eyeStrength, eyeThreshold; // the eye's local adaptation (PostFX.h)
	float eyeNorm;                   // 1 / the surround level's total weight
	float whiteX;                    // the print's shoulder reaches white at this many times its span (0: never, the camera)
	float floorLogExp;               // log2 of the exposure at the camera's EV floor (the print's contrast fades out near it)
	float sunHold;                   // the share of the Sun's stray light and ghosts shown (PostFX::sunHold)
	float loSlope, hiSlope;          // the local exposure: how much of the contrast between the picture's dark and bright places is kept (1: all)
	float loMost, hiPivot;           // a dark place is shown at most so many stops lighter; bright: from so many stops over mid-grey on
	float balance;                   // how far the local exposure holds (0: the eye's adaptation in its place: a launcher's flames)
} pc;

#include "veil.glsl"

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

const float SHOULDER = 0.6;
const float EYE_MAX_STOPS = 8.0;
const float LIFT_STOPS = 2.0; // (the dark beside a lit surface: at most so much lighter)

vec3 Curve (vec3 c)
{
	float m = max (c.r, max (c.g, c.b));
	if (m <= SHOULDER) return c;
	float x = (m - SHOULDER) / (1.0 - SHOULDER), s = x / (1.0 + x);
	// (a print: the shoulder reaches white at whiteX times its span, as an
	// extended Reinhard curve - what is brighter clips, with its glow)
	if (pc.whiteX > 0.0) s = min (x * (1.0 + x / (pc.whiteX * pc.whiteX)) / (1.0 + x), 1.0);
	float mo = SHOULDER + (1.0 - SHOULDER) * s;
	return mix (c * (mo / m), vec3 (mo), 0.6 * s * s);
}

// Lens flare of the sun: ghost images reflected through the image centre
// at several scales, while the sun's disc is seen (adapt.comp's peak: the
// scene image is bright where it should be; engine flames and sunlit
// clouds make none). Out of focus as a coated lens's are: wide, their edge
// soft, faint, its red and blue a little apart - not discs
vec2 SunUV () { return vec2 (pc.sunU, pc.sunV); }

vec3 Flare (vec2 uv, float vis, float exposure)
{
	const vec4 G[4] = vec4[] (vec4 (-0.6, 0.75, 0.6, 1.0), vec4 (-0.25, 0.55, 1.0, 0.75),
	                          vec4 (0.45, 1.0, 0.75, 0.5), vec4 (1.4, 0.5, 0.75, 1.0)); // scale, tint
	vec2 a = vec2 (pc.aspect, 1.0);
	vec3 f = vec3 (0.0);
	for (int i = 0; i < 4; i++) {
		vec2 g = vec2 (0.5) - (SunUV () - 0.5) / G[i].x; // (where the ghost of the sun appears)
		float r = 0.06 / sqrt (abs (G[i].x));
		float d = length ((uv - g) * a) / r;
		if (d > 1.3) continue;
		float w = pow (max (1.0 - length ((g - 0.5) * a) / 0.9, 0.0), 2.0); // (fading towards the edges)
		// (each ghost a fraction (vis) of the Sun's light spread over its own disc, the rim a little brighter)
		float share = pc.sunDiscR * pc.sunDiscR / (r * r);
		vec3 e = vec3 (0.96, 1.0, 1.05) * d;
		f += G[i].yzw * (vec3 (1.0) - smoothstep (vec3 (0.45), vec3 (1.2), e)) * ((0.75 + 0.25 * d * d) * w * share);
	}
	f *= vis;
	// (never more than a tenth of white: seen beside the Sun, not over the picture)
	float m = max (f.r, max (f.g, f.b)) * exposure;
	return f / (1.0 + m * 10.0);
}

// 24 taps about the pixel, on a spiral out to 14 pixels of a 1080-line
// picture (three rings of eight had drawn echoes of thin bright lines -
// lit cables - beside them), serve two things:
// - the highlights' glow (the Cinematic picture style): what is shown
//   brighter than white spreads a few pixels about it - sunlit white and
//   lamps bloom, as in a film, where the lens's glare (energy kept, wide)
//   does not; the excess over white compressed (at most 4 x white counted),
//   so that the Sun and lamps at night glow no wider than sunlit paint
// - the light of the place itself (log2, local): the mean of the taps
//   about as bright as the pixel (a bilateral filter in stops), so that
//   nothing across an edge - the Sun's disc, a flame - counts to it
const vec3 LUM = vec3 (0.2126, 0.7152, 0.0722);

vec3 Neighbourhood (vec3 c0, float exposure, out float local)
{
	vec2 ts = vec2 (textureSize (scene, 0));
	vec2 px = (ts.y / 1080.0) / ts;
	float l0 = log2 (max (dot (c0, LUM) * exposure, 1e-20));
	vec3 g = vec3 (0.0);
	float sl = l0, sw = 1.0;
	const int N = 24;
	const mat2 TURN = mat2 (-0.737369, 0.675490, -0.675490, -0.737369); // (the golden angle)
	vec2 d = vec2 (1.0, 0.0);
	float wg = 0.0, wh = 0.0;
	for (int i = 0; i < N; i++) {
		float r = sqrt ((float (i) + 0.7) / float (N));
		vec3 c = textureLod (scene, vUV + d * (14.0 * r) * px, 0.0).rgb * (pc.invPreExp * exposure);
		d = TURN * d;
		float wr = exp (-3.5 * r * r);
		float m = max (c.r, max (c.g, c.b)), e = max (m - 1.0, 0.0);
		g += c * (e / (max (m, 1e-6) * (1.0 + e * 0.25)) * wr); // (the colour kept: red and green each at its limit had turned orange fire lemon)
		wg += wr;
		wh += wr * min (e * 4.0, 1.0);
		float l = log2 (max (dot (c, LUM), 1e-20)), w = exp (-0.5 * (l - l0) * (l - l0));
		sl += l * w;
		sw += w;
	}
	local = sl / sw;
	// (a lamp a pixel or two wide meets one tap here and there and had a
	// halo of dots: only what several of them meet glows)
	return g * (pc.glow / wg * smoothstep (0.1, 0.35, wh / wg));
}

// The eye's adaptation to a light L (log2, 0: shown white): how much
// dimmer the place is shown, with a soft knee half a stop either side of
// the threshold (a kink there had drawn the coarse glare levels' rounded
// squares as an outline about a bright light)
float EyeGain (float L)
{
	const float KNEE = 0.5;
	L -= log2 (pc.eyeThreshold);
	float d = L > KNEE ? L : L > -KNEE ? (L + KNEE) * (L + KNEE) / (4.0 * KNEE) : 0.0;
	return exp2 (-min (pc.eyeStrength * d, EYE_MAX_STOPS));
}

// The local exposure: the stops between the places of the picture drawn
// together, by the light of each place (its mean, bilateral grid) against
// mid-grey, the contrast within a place kept. A bright place - a planet over
// a dark ground, a lit wall - is brought to at most BRIGHT_MOST over the
// pivot, short of white; what is only a point or two - lamps, the Sun's
// disc - stays as bright as it is. A dark place is lifted, but black stays
// black (a film of grey over the night sky, over glass)
float LocalGain (vec3 c, float exposure)
{
	const float ZMIN = -16.0, GZ = 40.0, LOPIVOT = -1.5; // (localgrid.comp)
	const float BRIGHT_MOST = 0.9;
	float l = log2 (max (dot (c, LUM) * exposure, 1e-20)), top = l;
	if (l - log2 (0.18) > pc.hiPivot) {
		// (the edge of a bright place, mixed with the dark beside it, takes
		// the place's own gain: by its own light it had stayed as bright as
		// the place itself, the Moon's rim in teeth)
		vec2 px = 1.5 / vec2 (textureSize (scene, 0));
		float m = 0.0, n = 1e30;
		for (int i = 0; i < 4; i++) {
			vec2 o = i < 2 ? vec2 (i == 0 ? px.x : -px.x, 0.0) : vec2 (0.0, i == 2 ? px.y : -px.y);
			float s = dot (textureLod (scene, vUV + o, 0.0).rgb, LUM);
			m = max (m, s), n = min (n, s);
		}
		// (an edge only where the other side is dark: in the soft light about
		// a lamp, bright to its rim, it drew rings)
		float e = smoothstep (2.0, 5.0, l - log2 (max (n * pc.invPreExp * exposure, 1e-20)));
		top += e * max (log2 (max (m * pc.invPreExp * exposure, 1e-20)) - l, 0.0);
	}
	vec3 g = textureLod (localGrid, vec3 (vUV, (top - ZMIN) / GZ), 0.0).rgb; // (g: its share of the picture about it, b: and of what is brighter)
	float d = (g.y > 1e-5 ? g.x / g.y + ZMIN : top) - log2 (0.18);
	if (d > pc.hiPivot) {
		float x = d - pc.hiPivot, shown = x * BRIGHT_MOST / (BRIGHT_MOST / pc.hiSlope + x);
		return exp2 ((shown - x) * smoothstep (0.003, 0.03, g.z));
	}
	float x = (LOPIVOT - d) * (1.0 - pc.loSlope) / max (pc.loMost, 1e-3);
	return x > 0.0 ? exp2 (pc.loMost * x / (1.0 + x) * smoothstep (-10.0, -5.0, d)) : 1.0;
}

void main ()
{
	float exposure = pc.exposure * (pc.autoExposure > 0.5 ? exp2 (autoExp.logExposure) : 1.0);
	// the lens spreads a share of all light (bloomStrength) over its
	// point-spread function (the bloom chain, normalised), the rest stays in
	// place (c): energy kept; each flare ghost a fraction (flareStrength) of
	// the Sun's light on the screen; and the Sun's stray light
	vec3 c = texture (scene, vUV).rgb * ((1.0 - pc.bloomStrength) * pc.invPreExp);
	vec3 glare = texture (bloom, vUV).rgb * (pc.bloomStrength / pc.bloomNorm * pc.invPreExp);
	float seen = (pc.autoExposure > 0.5 ? autoExp.sunSeen : 1.0) * pc.sunHold;
	if (pc.flareStrength > 0.0 && pc.sunValid > 0.5 && autoExp.sunPeak > 8.0)
		glare += Flare (vUV, pc.flareStrength * autoExp.sunPeak * seen, exposure);
	float veil = seen * SunVeil (vUV, vec3 (pc.veilX, pc.veilY, pc.veilZ), vec2 (pc.invProjX, pc.invProjY), pc.veilK);
	glare += vec3 (veil);
	vec3 glow = vec3 (0.0);
	float local = 0.0, base = 0.0;
	if (pc.glow > 0.0 || pc.eyeStrength > 0.0) glow = Neighbourhood (c, exposure, local);
	// the eye, unlike a camera, adapts to the light about each place: where
	// that would be shown brighter than the threshold, the place is shown
	// dimmer by that excess to the power eyeStrength (at most EYE_MAX_STOPS):
	// a floodlit wall at night keeps its detail, and a lamp's glare shrinks
	// to where it is bright against what it lights
	if (pc.eyeStrength > 0.0) {
		// (the surround: the light as the lens spreads it - the glare chain,
		// normalised - smoothed by a Gaussian of 5 x 5 taps a texel apart;
		// with the Sun's veil, drawn here, as a share of it as the glare is)
		vec2 ts = 1.0 / vec2 (textureSize (surround, 0));
		vec3 s = vec3 (0.0);
		float ws = 0.0;
		for (int y = -2; y <= 2; y++)
			for (int x = -2; x <= 2; x++) {
				float w = exp (-0.5 * float (x * x + y * y));
				s += texture (surround, vUV + vec2 (x, y) * ts).rgb * w;
				ws += w;
			}
		s = (s * (pc.eyeNorm * pc.invPreExp / ws) + vec3 (veil / max (pc.bloomStrength, 1e-3))) * exposure;
		float L = log2 (max (dot (s, LUM), 1e-20));
		// (the glare is dimmed by its surround, what stands there by that or
		// by its own light, the lesser: the surround of the Sun or a flame is
		// hundreds of times the sky beside it, and dimming that sky with it
		// had drawn a dark ring about the light)
		glare *= EyeGain (L);
		float k = EyeGain (min (L, local));
		if (pc.balance > 0.0) k = exp2 (mix (log2 (k), log2 (LocalGain (c, exposure)), pc.balance));
		base = exp2 (local) * k + dot (glare, LUM) * exposure;
		c *= k;
		glow *= min (k, 1.0); // (what the eye has adapted to does not glow over itself: floodlit walls had burnt out flat)
	}
	c = max ((c + glare) * exposure, vec3 (0.0)) + glow;
	// the picture style's print (Cinematic): contrast about mid-grey - the
	// gain held above 4 x grey, so that highlights keep their gradients for
	// the shoulder - fading out within two stops of the camera's EV floor
	// (the Milky Way, starlit hulls: no toe crushing what is barely shown),
	// and saturation
	if (pc.contrast != 1.0 || pc.saturation != 1.0) {
		float floorFade = smoothstep (0.0, 2.0, pc.floorLogExp - (pc.autoExposure > 0.5 ? autoExp.logExposure : pc.floorLogExp - 2.0));
		float k = mix (1.0, pc.contrast, floorFade);
		float l = dot (c, vec3 (0.2126, 0.7152, 0.0722));
		// (a lit surface in a dark picture, adapt.comp darkLift: no extra
		// contrast below mid-grey, and what is more than 1.5 stops below it
		// up to LIFT_STOPS lighter - by the light of the place, the mean of
		// what is about as bright round the pixel: its detail is kept, and
		// nothing bleeds over an edge)
		float lift = pc.autoExposure > 0.5 && pc.eyeStrength > 0.0 && pc.balance <= 0.0 ? autoExp.darkLift : 0.0;
		if (l < 0.18) k = mix (k, 1.0, lift);
		float g = pow (clamp (l / 0.18, 1e-4, 4.0), k - 1.0);
		if (lift > 0.0) g *= exp2 (LIFT_STOPS * lift * smoothstep (1.5, 7.0, -log2 (max (base, 1e-9) / 0.18)));
		c = max (mix (vec3 (l), c, pc.saturation) * g, vec3 (0.0));
	}
	outColor = vec4 (Curve (c), 1.0);
}
