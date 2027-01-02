// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Full-screen pass for the sky bent by a warp field, at the depth nearer
// than which nothing is bent

#version 450
#extension GL_GOOGLE_include_directive : require
#define WF_SET 1
#include "warpframe.glsl"

layout(location = 0) out vec2 vNdc;

void main ()
{
	vNdc = vec2 ((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2.0 - 1.0;
	gl_Position = vec4 (vNdc, wf.jitter.z, 1.0);
}
