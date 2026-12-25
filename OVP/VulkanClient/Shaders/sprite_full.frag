// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Between the batches of the half-size sprites, drawn near to far: the
// pixels that hardly anything behind shows through any more are closed
// (depth 1, the nearest: the viewport's), so that the sprites behind are
// rejected before shading (Particles.cpp DrawSprites). plume_comp.frag takes
// a transmittance of 0.003 as none: no edge where the pixels are closed,
// not even before a flame hundreds of times brighter than the dust

#version 450

layout(set = 1, binding = 0) uniform sampler2D halfColor; // transmittance (a)

void main ()
{
	if (texelFetch (halfColor, ivec2 (gl_FragCoord.xy), 0).a > 0.003) discard;
}
