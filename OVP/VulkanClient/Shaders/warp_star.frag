// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#version 450
#extension GL_GOOGLE_include_directive : require
#define WF_SET 1
#include "warpframe.glsl"

layout(location = 0) in vec3 vRadiance;
layout(location = 1) in vec2 vOfs;
layout(location = 0) out vec4 outColor;

void main ()
{
	float s2 = wf.star.x * wf.star.x;
	outColor = vec4 (min (vRadiance * exp (-dot (vOfs, vOfs) / (2.0 * s2)) / (6.2831853 * s2), vec3 (wf.count.w)), 0.0);
}
