// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#version 450
#extension GL_GOOGLE_include_directive : require
#include "texbspline.glsl"

layout(set = 0, binding = 0) uniform sampler2D cloudTex;
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outCoverage;

void main()
{
	// (six texels of the map to one of the tile)
	outCoverage = vec4(TexBSpline(cloudTex, vUV).a);
}
