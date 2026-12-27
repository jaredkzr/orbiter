// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Prepass of the buildings of the procedural cities (building.glsl), for
// prepass.frag (normals of sloped parts from derivatives there)

#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"

layout(push_constant) uniform Prepass {
	mat4 modelView;        // frame of the transforms -> view
	mat4 prevClipFromView; // view space now -> clip space of the previous frame
	vec4 pbr;
	vec4 maps;             // w: a base's buildings (no fade)
} pp;

#include "building.glsl"
layout(location = 9) in uvec2 instBits; // looks (CityKit.h)

layout(location = 0) out vec3 vPosView;
layout(location = 1) out vec3 vNormalView;
layout(location = 2) out vec4 vClip;
layout(location = 3) out vec4 vPrevClip;
layout(location = 4) out vec2 vUV;

invariant gl_Position; // (the scene's depth starts as the prepass's: the same surfaces at the same depths, Scene::RenderPrepass)

void main()
{
	// (gone beyond its reach, by the hand-off to the night light texture: as in
	// the colour pass, building.vert)
	mat4 M = BuildingFrame();
	if (pp.maps.w < 0.5 && BuildingGone(length((pp.modelView * vec4(M[3].xyz, 1.0)).xyz), frame.city[3].w, vec3(frame.city[1].w, frame.city[2].w, CITY_DARK), instBits.y)) {
		gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // (outside: none)
		vPosView = vNormalView = vec3(0.0), vClip = vPrevClip = vec4(0.0), vUV = vec2(0.0);
		return;
	}
	vec4 p = pp.modelView * (M * vec4(BuildingPos(), 1.0));
	vPosView = p.xyz;
	vNormalView = mat3(pp.modelView) * (mat3(M) * inNormal);
	gl_Position = frame.proj * RelApparent (p); // (relativistic view: as seen)
	vClip = gl_Position - vec4(frame.jitter.xy * gl_Position.w, 0.0, 0.0);
	vPrevClip = pp.prevClipFromView * RelApparent (p);
	vUV = vec2(0.0);
}
