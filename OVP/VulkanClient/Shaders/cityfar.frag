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
layout(location = 4) in vec3 vRel;
layout(location = 5) flat in vec2 vSize;
layout(location = 6) flat in uvec2 vBits;

layout(location = 0) out vec4 outColor;

#include "brdf.glsl"
#include "material.glsl"
#include "meshshade.glsl"
#include "citynight.glsl"

const float CROWN = 70.0; // [m] (from here on some have a floodlit crown: building.frag)

// The lit windows as the near ones' far off (building.frag): blocks of them about
// a pixel in size, each lit or not at the rate of the hour
vec3 LitWindows (vec3 N, float dark)
{
	const uint look = vBits.y & 3u; // (0: homes, 1: offices, 2: hardly any windows; of a tower CROWN: 0, 1, 3 offices, 2 homes)
	const bool office = vSize.x > CROWN ? look != 2u : look == 1u;
	vec2 g = vec2(dot(vRel, cross(N, vUpView)) / 3.2, dot(vRel, vUpView) / 3.3);
	ivec2 cell = ivec2(floor(g));
	uint seed = vBits.x, fseed = Hash(seed ^ (vBits.y >> 2));
	float occ = Occupancy(office ? 1 : 0, draw.heat.x) * (0.5 + Rnd(ivec2(0), seed, 13u));
	float L = log2(max(max(length(fwidth(g.x)), length(fwidth(g.y))), 1.0));
	int l0 = min(int(L), 8);
	float b0 = Rnd(cell >> l0, fseed, 11u + uint(l0)) < occ ? 1.0 : 0.0, b1 = Rnd(cell >> (l0 + 1), fseed, 12u + uint(l0)) < occ ? 1.0 : 0.0;
	// (glass: 0.40 of an office's walls, some of it coated, 0.17 of a home's; the rooms' mean 0.75)
	return vec3(0.95, 0.84, 0.66) * (mix(b0, b1, fract(L)) * dark * (office ? 0.30 * LUM_OFFICE : (look == 2u && vSize.x <= CROWN ? 0.03 : 0.13) * LUM_HOME) * vSize.y);
}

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
	if (debug) {
		outColor = vec4(PreExp(col), 1.0);
		return;
	}
	float dark = smoothstep(0.06, -0.06, dot(vUpView, frame.sunDir.xyz));
	vec3 held = vec3(0.0); // (for the meter, as building.frag)
	if (dark > 0.0) {
		float dist = length(vPosView), far_ = FarFlat(dist, dot(-vPosView, vUpView) / dist), y = dot(vRel, vUpView);
		vec3 street = vCol * StreetLight(mat.N, y);
		bool wall = vBits.y > 3u;
		if (wall && vSize.x > CROWN && (vBits.y & 1u) != 0u)
			street += vCol * ((vBits.y & 3u) == 1u ? vec3(1.0, 0.80, 0.55) : vec3(0.85, 0.92, 1.0)) * (1.15e-4 * smoothstep(0.86, 0.90, y / vSize.x) * mix(1.0, 0.2, smoothstep(0.89, 1.0, y / vSize.x)) * dark);
		float k = FarShare(LUM_LIT, FAR_LIT, far_);
		col += street * k, held += street * (1.0 - k);
		if (wall) {
			vec3 emis = LitWindows(mat.N, dark) * HeldShare(LUM_OFFICE);
			float ke = FarShare(LUM_OFFICE * HeldShare(LUM_OFFICE), FAR_WINDOW, far_);
			col += emis * ke, held += emis * (1.0 - ke);
		}
	}
	outColor = vec4(PreExp(AerialPerspective(col)), 1.0 + FarMeter(held));
}
