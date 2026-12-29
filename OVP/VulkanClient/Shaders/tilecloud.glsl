// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The cloud layer's tiles close up (a part of tile_main.glsl)

#include "texbspline.glsl"
#include "cloudshape.glsl"

// A cloud layer's texture magnified (Earth's finest clouds: 1.2 km a
// texel, compressed in blocks of 4x4; from 70 km a block filled 60 pixels,
// a mosaic of blurred squares): a cubic B-spline over the texels, and detail
// below a texel's size. How magnified (0: not, the texture as it is):
float CloudLayerMagnification(vec2 uvT)
{
	vec2 tx = uvT * vec2(textureSize(surfTex, 0));
	float texPerPx = max(length(dFdx(tx)), length(dFdy(tx)));
	return smoothstep(1.0, 0.25, texPerPx); // (fully from a texel of four pixels)
}

// the layer's opacity a (0..1) with detail; p: the point (planet frame).
// The same noise breaks the layer into clouds as the volumetric ones near
// the camera (cloudshape.glsl), so that the one goes over into the other;
// weighted by the pixel's size on the layer, not by the tile's level (that
// jumped at the tiles' edges: straight seams), each octave gone before its
// cells are as small as a few pixels. relief: the tops' height (about 0,
// -0.5..0.5)
float CloudLayerDetail(float a, vec3 p, float pxSize, out float relief)
{
	relief = 0.0;
	float w = smoothstep(1600.0, 500.0, pxSize);
	if (w <= 0.0 || a <= 0.0) return a;
	float lod = log2(pxSize / 242.0); // (the noise's mips: 128 texels to 31, 11.3 and 4.1 km)
	float n1 = smoothstep(0.30, 0.72, textureLod(atmCloudShape, CLOUD_TURN * p / 31000.0, max(lod, 0.0)).r) - 0.5;
	float w2 = smoothstep(900.0, 350.0, pxSize), w3 = smoothstep(300.0, 100.0, pxSize);
	float n2 = w2 <= 0.0 ? 0.0 : smoothstep(0.30, 0.72, textureLod(atmCloudShape, p / 11300.0, max(lod + 1.46, 0.0)).r) - 0.5;
	float n3 = w3 <= 0.0 ? 0.0 : smoothstep(0.30, 0.72, textureLod(atmCloudShape, CLOUD_TURN * p / 4100.0, max(lod + 2.92, 0.0)).r) - 0.5;
	float n = 0.5 + 0.4 * n1 + 0.4 * n2 * w2 + 0.2 * n3 * w3;
	relief = (n - 0.5) * w * smoothstep(0.2, 0.8, a);
	float c = smoothstep(-0.1, 0.5, n - 0.75 * (1.0 - a)) * smoothstep(0.0, 0.3, a);
	// (thin cloud keeps a veil of the layer's own)
	return mix(a, mix(0.45 * a, max(a, 0.85), c), 0.75 * w);
}
