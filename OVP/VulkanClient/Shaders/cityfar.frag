// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The buildings of the cities far off (CityFar, cityfar.glsl): one colour a
// side, lit as the near ones (building.frag)

#version 450
#extension GL_GOOGLE_include_directive : require

#define FRAME_AO
#include "frame.glsl"

#include "shadow.glsl"
#include "lights.glsl"

#define ATM_SET 2
#include "atmosphere.glsl"

layout(set = 0, binding = 4) uniform samplerCube envProbe;

layout(push_constant) uniform Draw {
	mat4 modelView;
	vec4 diffuse;
	vec4 emissive;
	vec4 specular;
	vec4 light;
	vec4 pbr;
	vec4 heat;
	vec4 maps;
} draw;

layout(location = 0) in vec3 vPosView;
layout(location = 1) flat in vec3 vNormalView;
layout(location = 2) flat in vec3 vCol;
layout(location = 3) flat in vec3 vUpView;
layout(location = 4) in float vY;

layout(location = 0) out vec4 outColor;

#include "brdf.glsl"
#include "material.glsl"
#include "meshshade.glsl"

void main()
{
	Material mat;
	mat.N = normalize(vNormalView);
	mat.metal = 0.0;
	mat.rough = 0.85;
	mat.reflectivity = 0.0;
	mat.specTint = vec3(1.0);
	mat.reflTint = vec3(1.0);
	vec3 sun;
	bool debug;
	ambientShare = NightShare(vUpView);
	vec3 col = SurfaceLight(vCol, mat, sun, debug);
	outColor = vec4(PreExp(debug ? col : AerialPerspective(col)), 1.0);
}
