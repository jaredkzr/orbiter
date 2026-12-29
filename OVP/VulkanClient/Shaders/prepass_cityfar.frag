// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Prepass of the buildings of the cities far off: as prepass.frag, a dull surface

#version 450
#extension GL_GOOGLE_include_directive : require

#include "material.glsl"

layout(location = 0) in float vZ;
layout(location = 1) flat in vec3 vNormalView;
layout(location = 2) in vec4 vClip;
layout(location = 3) in vec4 vPrevClip;

layout(location = 0) out vec4 outData;
layout(location = 1) out vec2 outVelocity;
layout(location = 2) out vec4 outMaterial;

void main()
{
	vec3 n = normalize(vNormalView);
	outData = vec4(n, vZ);
	outVelocity = (vClip.xy / vClip.w - vPrevClip.xy / max(vPrevClip.w, 1e-6)) * 0.5;
	outMaterial = vec4(OctEncode(n), 0.85, 0.0);
}
