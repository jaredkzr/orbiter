// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// HDR scene + bloom -> display. The curve is the identity up to SHOULDER and
// approaches 1 smoothly above, so that normally lit scenes are unchanged
// and only highlights are compressed: slowly (highlights many times white
// keep their gradients rather than a flat white), the brightest channel
// with the others in proportion (the colour kept), whitening as it
// saturates.

#version 450
#extension GL_GOOGLE_include_directive : require

layout(set = 0, binding = 0) uniform sampler2D scene;
layout(set = 1, binding = 0) uniform sampler2D bloom;
layout(set = 2, binding = 0) readonly buffer Exposure { float logExposure; float avgLogLum; } autoExp;
layout(set = 3, binding = 0) uniform sampler2D surround; // the light about each place (PostFX::eyeLevel)

layout(push_constant) uniform Params {
	float exposure;
	float bloomStrength;
	float flareStrength;
	float aspect;     // width / height
	float autoExposure; // 1: scale by the adapted exposure
	float sunU, sunV; // the sun on the screen (lens flare; floats: a vec2 would be aligned to 8 bytes)
	float sunValid;   // 1: in front of the camera
	float pad0;
	float bloomNorm;  // the bloom chain's total gain (its levels' weights summed)
	float sunDiscR;   // the Sun's disc radius [screen heights]
	float pad;
	float veilX, veilY, veilZ; // the Sun's direction (view space) for the lens's stray light (veil.glsl)
	float veilK;               // its strength (0: none)
	float invProjX, invProjY;  // 1 / the projection's x and y factors
	float invPreExp;           // 1 / the camera's pre-exposure: the scene image holds P times the light (M3)
	float pad3;
	float eyeStrength, eyeThreshold; // the eye's local adaptation (PostFX.h)
	float eyeNorm;                   // 1 / the surround level's total weight
	float pad4;
} pc;

#include "veil.glsl"

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

const float SHOULDER = 0.6;
const float EYE_MAX_STOPS = 8.0;

vec3 Curve (vec3 c)
{
	float m = max (c.r, max (c.g, c.b));
	if (m <= SHOULDER) return c;
	float x = (m - SHOULDER) / (1.0 - SHOULDER), s = x / (1.0 + x);
	float mo = SHOULDER + (1.0 - SHOULDER) * s;
	return mix (c * (mo / m), vec3 (mo), 0.6 * s * s);
}

// Lens flare of the sun: ghost images reflected through the image centre
// at several scales, while the sun's disc is visible
// (bright in the scene image where it should be; engine flames and sunlit
// clouds make none)
vec2 SunUV () { return vec2 (pc.sunU, pc.sunV); }

float SunPeak ()
{
	// the brightest pixel around the sun's position (its disc is only a
	// few pixels across)
	vec2 px = 1.0 / vec2 (textureSize (scene, 0));
	float m = 0.0;
	for (int y = -4; y <= 4; y++)
		for (int x = -4; x <= 4; x++) {
			vec3 c = textureLod (scene, SunUV () + vec2 (x, y) * px, 0.0).rgb;
			m = max (m, max (c.r, max (c.g, c.b)));
		}
	return m;
}

vec3 Flare (vec2 uv, float vis)
{
	const vec4 G[4] = vec4[] (vec4 (-0.6, 0.9, 0.7, 1.0), vec4 (-0.25, 0.6, 1.0, 0.7),
	                          vec4 (0.45, 1.0, 0.8, 0.5), vec4 (1.4, 0.5, 0.8, 1.0)); // scale, tint
	vec2 a = vec2 (pc.aspect, 1.0);
	vec3 f = vec3 (0.0);
	for (int i = 0; i < 4; i++) {
		vec2 g = vec2 (0.5) - (SunUV () - 0.5) / G[i].x; // (where the ghost of the sun appears)
		float r = 0.03 / abs (G[i].x);
		float d = length ((uv - g) * a);
		float w = pow (max (1.0 - length ((g - 0.5) * a) / 0.9, 0.0), 2.0); // (fading towards the edges)
		// (each ghost a fraction (vis) of the Sun's light spread over its own disc)
		float a = pc.sunDiscR * pc.sunDiscR / (r * r);
		f += G[i].yzw * (smoothstep (r, 0.6 * r, d) * w * a);
	}
	return f * vis;
}

void main ()
{
	float exposure = pc.exposure * (pc.autoExposure > 0.5 ? exp2 (autoExp.logExposure) : 1.0);
	// the lens spreads a share of all light (bloomStrength) over its
	// point-spread function (the bloom chain, normalised), the rest stays in
	// place: energy kept; each flare ghost a fraction (flareStrength) of the
	// Sun's light on the screen
	vec3 c = (texture (scene, vUV).rgb * (1.0 - pc.bloomStrength) + texture (bloom, vUV).rgb * (pc.bloomStrength / pc.bloomNorm)) * pc.invPreExp;
	if (pc.flareStrength > 0.0 && pc.sunValid > 0.5) c += Flare (vUV, pc.flareStrength * SunPeak () * pc.invPreExp);
	float veil = SunVeil (vUV, vec3 (pc.veilX, pc.veilY, pc.veilZ), vec2 (pc.invProjX, pc.invProjY), pc.veilK);
	c += vec3 (veil);
	// the eye, unlike a camera, adapts to the light about each place: where
	// that would be shown brighter than the threshold, the place is shown
	// dimmer by that excess to the power eyeStrength (at most EYE_MAX_STOPS):
	// a floodlit wall at night keeps its detail, and a lamp's glare - its
	// surround - shrinks to where it is bright against what it lights
	if (pc.eyeStrength > 0.0) {
		// (the surround: the light as the lens spreads it - the glare chain,
		// normalised - smoothed by a Gaussian of 5 x 5 taps a texel apart;
		// with the Sun's veil, drawn here, as a share of it as the glare is.
		// What is shown about a bright source, its glare, is then dimmed in
		// step with it - never a dark ring and a bright one beyond, as with
		// a surround wider than the glare)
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
		float a = dot (s, vec3 (0.2126, 0.7152, 0.0722)) / pc.eyeThreshold;
		if (a > 1.0) c *= max (pow (a, -pc.eyeStrength), exp2 (-EYE_MAX_STOPS));
	}
	outColor = vec4 (Curve (max (c * exposure, vec3 (0.0))), 1.0);
}
