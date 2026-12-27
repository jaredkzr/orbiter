// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Buildings of the procedural cities (CityKit): shapes of a few vertices,
// stretched to each building's size by the instance (vertex and instance
// layout: CityKit.h)

layout(location = 0) in vec3 inUnit;   // x, z: share of width, depth (-0.5 to 0.5); y: share of the walls' height
layout(location = 1) in vec3 inMetric; // offset [m]
layout(location = 2) in vec4 inShape;  // x: share of the roof's height, y: x offset in shares of the depth (hip ridges), z: part, w: facade's share of the side
layout(location = 3) in vec3 inNormal; // building frame (0: the surface's, from derivatives)
layout(location = 4) in vec4 inst0;    // rows of the building's frame (unscaled) and position:
layout(location = 5) in vec4 inst1;    //   building frame -> frame of the transforms
layout(location = 6) in vec4 inst2;
layout(location = 7) in vec4 instDim;  // width, depth, walls' height (from the base), roof height [m]

/// position in the building frame [m] (x along its front, y up from its base)
vec3 BuildingPos ()
{
	return vec3(inUnit.x * instDim.x + inShape.y * instDim.y,
	            inUnit.y * instDim.z + inShape.x * instDim.w,
	            inUnit.z * instDim.y) + inMetric;
}

mat4 BuildingFrame ()
{
	return transpose(mat4(inst0, inst1, inst2, vec4(0.0, 0.0, 0.0, 1.0)));
}

/// the hand-off to the night light texture by the camera's altitude above
/// the ground alt [m] (CityField FADE_LO, FADE_HI, TALL_HI; tile_main.glsl
/// CityHandOff): this building's share, 1 drawn, 0 gone (the buildings
/// under 35 m out over 3 to 6 km, the taller by 8 km, from 5)
float BuildingAltFade (float alt)
{
	float h = instDim.z + instDim.w;
	return 1.0 - (h < 35.0 ? smoothstep(3000.0, 6000.0, alt) : smoothstep(5000.0, 8000.0, alt));
}

/// how far this building is drawn [m]: houses to 2.9 to 4.8 km, one by one
/// (they thin out: no edge to the town; the roof carpet, tilecity.glsl,
/// comes in over the same distances), higher ones farther; bridges
/// and the dressing (cars, fences) carry their own (< 0 in instDim.w). Within
/// what the set holds at any time (CityField TIERS, CityKit MakeProp)
float BuildingReach (float cut)
{
	if (instDim.w < 0.0) return -instDim.w;
	float h = instDim.z + instDim.w;
	return h < 10.0 ? mix(2900.0, 4800.0, cut) : h < 35.0 ? mix(5200.0, 8200.0, cut) : mix(20000.0, 24000.0, cut);
}
#include "cityreach.glsl"

/// gone at the distance d [m] from the camera at the altitude alt [m]: whole
/// buildings, the same ones in every pass (a building's number: from its
/// direction and size). limit: with the far buildings drawn (CityFar; else 0)
/// how far this set goes; beyond, each is one of those, whatever the altitude
/// (its number then from its seed, bits: CityKit.h)
bool BuildingGone (float d, float alt, vec2 limit, uint bits)
{
	if (limit.x > 0.0 && instDim.w >= 0.0) return d > CityReach(instDim.z + instDim.w, float((bits >> 16) & 255u) / 255.0, limit);
	float cut = fract(sin(dot(vec3(inst0.x, instDim.x, instDim.y), vec3(127.1, 311.7, 74.7))) * 43758.5453);
	return d > BuildingReach(cut) || BuildingAltFade(alt) <= cut * 0.999;
}
