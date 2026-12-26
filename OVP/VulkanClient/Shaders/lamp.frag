// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A street lamp's glow (lamp.vert), added to the picture; in alpha what of
// its light is held back, for the meter (histogram.comp)

#version 450

layout(set = 0, binding = 0) uniform sampler2D tex;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;

layout(location = 0) out vec4 outColor;

void main ()
{
	vec4 t = texture (tex, vUV);
	outColor = vec4 (t.rgb * t.a * vColor.rgb, dot (t.rgb, vec3 (0.2126, 0.7152, 0.0722)) * t.a * vColor.a);
}
