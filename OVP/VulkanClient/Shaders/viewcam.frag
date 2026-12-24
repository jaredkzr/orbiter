// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The picture of a vessel's outside camera: exposed, with a film's shoulder;
// edges smoothed by the mean of five places, each toned by itself

#version 450
#extension GL_GOOGLE_include_directive : require

#include "viewcam.glsl"

layout(set = 0, binding = 1) readonly buffer Exposure { float logExposure; };
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

vec3 Tone (vec2 uv)
{
	vec3 c = max (textureLod (scene, uv, 0.0).rgb, vec3 (0.0)) * exp2 (logExposure);
	c = min (c, vec3 (64.0));
	float m = max (c.r, max (c.g, c.b));
	if (m <= 0.6) return c;
	float x = (m - 0.6) / 0.4, s = x / (1.0 + x), mo = 0.6 + 0.4 * s;
	return mix (c * (mo / m), vec3 (mo), 0.6 * s * s);
}

void main ()
{
	vec2 px = 1.0 / vec2 (textureSize (scene, 0));
	vec3 c = Tone (vUV) * 0.4
		+ 0.15 * (Tone (vUV + px * vec2 (0.35, 0.65)) + Tone (vUV + px * vec2 (-0.65, 0.35))
			+ Tone (vUV + px * vec2 (-0.35, -0.65)) + Tone (vUV + px * vec2 (0.65, -0.35)));
	outColor = vec4 (c, 1.0);
}
