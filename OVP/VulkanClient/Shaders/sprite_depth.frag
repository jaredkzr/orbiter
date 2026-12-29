// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The half-size sprites' depth buffer, before the first sprite: the nearest
// surface of each 2 x 2 pixels, as gpuparticle.frag takes it for the soft
// particles (nothing of a sprite shows behind it: the hardware rejects it
// before shading; Particles.cpp DrawSprites)

#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"

layout(set = 1, binding = 2) uniform sampler2D prepass; // view depth (w; 0: none)

void main ()
{
	ivec2 f = ivec2 (gl_FragCoord.xy) * 2, fmax = textureSize (prepass, 0) - 1;
	float zs = 0.0;
	for (int k = 0; k < 4; k++) {
		float z = texelFetch (prepass, min (f + ivec2 (k & 1, k >> 1), fmax), 0).w;
		if (z > 0.0 && (zs <= 0.0 || z < zs)) zs = z;
	}
	// (depth = near / z, as the scene's projection; places seen from a ship
	// near the speed of light are drawn elsewhere: left open)
	gl_FragDepth = zs > 0.0 && dot (frame.relBeta.xyz, frame.relBeta.xyz) == 0.0 ? clamp (frame.proj[3][2] / zs * 0.9999, 0.0, 1.0) : 0.0;
}
