// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Buildings of the procedural cities (building.glsl)

#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"

layout(push_constant) uniform Draw {
	mat4 modelView;  // frame of the transforms -> view
	vec4 diffuse;
	vec4 emissive;
	vec4 specular;
	vec4 light;
	vec4 pbr;
	vec4 heat;
	vec4 maps;
} draw;

#include "building.glsl"
layout(location = 8) in vec2 instPrm;  // storey height [m], part below the ground [m]
layout(location = 9) in uvec2 instBits; // looks (CityKit.h)

layout(location = 0) out vec3 vPosView;
layout(location = 1) out vec3 vNormalView;
layout(location = 2) out vec3 vObj;      // building frame [m]
layout(location = 3) out vec3 vObjN;     // normal in the building frame (0: from derivatives)
layout(location = 4) flat out vec2 vShape;  // part, facade's share of the side
layout(location = 5) flat out vec4 vDim;
layout(location = 6) flat out vec2 vPrm;
layout(location = 7) flat out uvec2 vBits;
layout(location = 8) flat out vec3 vUpView;   // the building's up (view)
layout(location = 9) flat out float vFade;    // 1: drawn, 0: gone (dithered between)
layout(location = 10) flat out vec3 vEye;     // the camera in the building frame [m] (the rooms behind the windows)

invariant gl_Position; // (the scene's depth starts as the prepass's: the same surfaces at the same depths, Scene::RenderPrepass)

void main()
{
	mat4 M = BuildingFrame();
	vec3 pos = BuildingPos();
	vec4 p = draw.modelView * (M * vec4(pos, 1.0));
	vPosView = p.xyz;
	vNormalView = mat3(draw.modelView) * (mat3(M) * inNormal);
	vObj = pos;
	mat3 toView = mat3(draw.modelView) * mat3(M);
	vEye = -(transpose(toView) * (draw.modelView * vec4(M[3].xyz, 1.0)).xyz);
	vObjN = inNormal;
	vShape = inShape.zw;
	vDim = instDim;
	vPrm = instPrm;
	vBits = instBits;
	vUpView = normalize(mat3(draw.modelView) * mat3(M)[1]);
	// (gone beyond its reach and by the hand-off to the night light texture: one by one, as in the prepass)
	vFade = 1.0;
	bool gone = draw.specular.x < 0.5 && BuildingGone(length((draw.modelView * vec4(M[3].xyz, 1.0)).xyz), frame.city[3].w, vec3(frame.city[1].w, frame.city[2].w, CITY_DARK), instBits.y); // (a base's buildings: drawn with it)
	gl_Position = gone ? vec4(2.0, 2.0, 2.0, 1.0) : frame.proj * RelApparent (p); // (relativistic view: as seen)
}
