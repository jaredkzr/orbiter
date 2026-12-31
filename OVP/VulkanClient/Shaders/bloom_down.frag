// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Bloom: downsample (13 bilinear taps); the first pass keeps only
// the light above the threshold

#version 450

layout(set = 0, binding = 0) uniform sampler2D src;

layout(push_constant) uniform Params {
	vec2 texel;      // source texel size
	float threshold; // > 0: extract light above this level
	float knee;      // soft transition width
} pc;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

vec3 Src (vec2 uv) { return texture (src, uv).rgb; }

void main ()
{
	// (13 taps: a 2 x 2 box at the centre and four overlapping ones about
	// it, weights summing to 1 - the light kept. A 4 x 4 box alone, level
	// after level, had drawn a bright light's glare as a rounded square,
	// seen at night: exposure plan G4)
	vec2 t = pc.texel;
	vec3 e = Src (vUV);
	vec3 a = Src (vUV + vec2 (-2.0, -2.0) * t), a2 = Src (vUV + vec2 (2.0, -2.0) * t);
	vec3 g = Src (vUV + vec2 (-2.0, 2.0) * t), i = Src (vUV + vec2 (2.0, 2.0) * t);
	vec3 b = Src (vUV + vec2 (0.0, -2.0) * t), h = Src (vUV + vec2 (0.0, 2.0) * t);
	vec3 d = Src (vUV + vec2 (-2.0, 0.0) * t), f = Src (vUV + vec2 (2.0, 0.0) * t);
	vec3 j = Src (vUV + vec2 (-1.0, -1.0) * t), k = Src (vUV + vec2 (1.0, -1.0) * t);
	vec3 l = Src (vUV + vec2 (-1.0, 1.0) * t), m = Src (vUV + vec2 (1.0, 1.0) * t);
	vec3 c = e * 0.125 + (a + a2 + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
	if (pc.threshold > 0.0) {
		float br = max (c.r, max (c.g, c.b));
		float soft = clamp (br - pc.threshold + pc.knee, 0.0, 2.0 * pc.knee);
		soft = soft * soft / (4.0 * pc.knee + 1e-4);
		float w = max (soft, br - pc.threshold) / max (br, 1e-4);
		c *= w;
	}
	outColor = vec4 (c, 1.0);
}
