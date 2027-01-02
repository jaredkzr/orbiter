// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A star seen through a warp field (warp_stars.comp), spread over a few
// pixels as the others (starfield.vert)

#version 450
#extension GL_GOOGLE_include_directive : require
#define WF_SET 1
#include "warpframe.glsl"

struct Sprite { vec2 at; uvec2 light; };
layout(std430, set = 1, binding = 7) readonly buffer Sprites { Sprite sprites[]; };
layout(location = 0) out vec3 vRadiance;
layout(location = 1) out vec2 vOfs; // [px]

void main ()
{
	gl_Position = vec4 (2.0, 2.0, 2.0, 1.0);
	vRadiance = vec3 (0.0), vOfs = vec2 (0.0);
	if (gl_InstanceIndex >= int (wf.star.z)) return;
	Sprite s = sprites[gl_InstanceIndex];
	vRadiance = vec3 (unpackHalf2x16 (s.light.x), unpackHalf2x16 (s.light.y).x) * 256.0;
	vOfs = (vec2 (float (gl_VertexIndex & 1), float (gl_VertexIndex >> 1)) * 2.0 - 1.0) * (3.0 * wf.star.x);
	gl_Position = vec4 (s.at + 2.0 * vOfs * wf.proj.zw, wf.jitter.z * 1.0001, 1.0); // (just before the sky drawn there)
}
