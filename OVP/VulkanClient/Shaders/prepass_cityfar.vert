// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Prepass of the buildings of the cities far off (cityfar.glsl)

#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"

layout(push_constant) uniform Prepass {
	mat4 modelView;        // tile frame -> view
	mat4 prevClipFromView; // view space now -> clip space of the previous frame
	vec4 thin, none;       // (cityfar.glsl)
} pp;

#include "cityfar.glsl"

layout(location = 0) out float vZ;
layout(location = 1) flat out vec3 vNormalView;
layout(location = 2) out vec4 vClip;
layout(location = 3) out vec4 vPrevClip;

invariant gl_Position;

void main()
{
	FarBox b = FarCorner(pp.modelView, pp.thin);
	vec4 p = pp.modelView * vec4(b.pos, 1.0);
	vZ = p.z;
	vNormalView = mat3(pp.modelView) * b.n;
	gl_Position = b.gone ? vec4(2.0, 2.0, 2.0, 1.0) : frame.proj * RelApparent (p);
	vClip = gl_Position - vec4(frame.jitter.xy * gl_Position.w, 0.0, 0.0);
	vPrevClip = pp.prevClipFromView * RelApparent (p);
}
