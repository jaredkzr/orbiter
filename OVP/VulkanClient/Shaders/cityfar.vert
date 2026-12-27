// Copyright (c) Martin Schweiger
// Licensed under the MIT License
#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"

layout(push_constant) uniform Draw {
	mat4 modelView;  // tile frame -> view
	vec4 diffuse;    // (thin: cityfar.glsl)
	vec4 emissive;
	vec4 specular;
	vec4 light;
	vec4 pbr;
	vec4 heat;
	vec4 maps;
} draw;

#include "cityfar.glsl"

layout(location = 0) out vec3 vPosView;
layout(location = 1) flat out vec3 vNormalView;
layout(location = 2) flat out vec3 vCol;
layout(location = 3) flat out vec3 vUpView;
layout(location = 4) out vec3 vRel;        // (from its place on the ground, axes of the view)
layout(location = 5) flat out vec2 vSize;  // (its height, how many times wider it is drawn)
layout(location = 6) flat out uvec2 vBits; // (its seed; its lights: CityFar.cpp)

invariant gl_Position; // (at the prepass's depths)

vec3 Unpack (uint t)
{
	vec3 c = vec3(float((t >> 11) & 31u) / 31.0, float((t >> 5) & 63u) / 63.0, float(t & 31u) / 31.0);
	return c * c;
}

void main()
{
	FarBox b = FarCorner(draw.modelView, draw.diffuse);
	vec4 p = draw.modelView * vec4(b.pos, 1.0);
	vPosView = p.xyz;
	vNormalView = mat3(draw.modelView) * b.n;
	vUpView = draw.modelView[1].xyz;
	vCol = Unpack(b.side == 0 ? inst.w >> 16 : inst.w & 0xffffu);
	vRel = mat3(draw.modelView) * b.rel;
	vSize = b.size;
	vBits = uvec2(inst.x ^ (inst.y << 7), ((inst.w >> 5) & 1u) | ((inst.w >> 20) & 2u) | (uint(b.side) << 2));
	gl_Position = b.gone ? vec4(2.0, 2.0, 2.0, 1.0) : frame.proj * RelApparent (p);
}
