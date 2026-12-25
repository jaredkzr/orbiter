// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Between the batches of the half-size sprites, drawn near to far: the
// pixels that hardly anything behind shows through any more are closed
// (depth 1, the nearest: the viewport's), so that the sprites behind are
// rejected before shading (Particles.cpp DrawSprites)

#version 450

layout(set = 1, binding = 0) uniform sampler2D halfColor; // transmittance (a)

void main ()
{
	if (texelFetch (halfColor, ivec2 (gl_FragCoord.xy), 0).a > 0.004) discard;
}
