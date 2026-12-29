// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The diffuse light of the Milky Way: the baked cube (Galactic frame, S10
// per spectral band) in the view direction, as scene radiance. While a new
// bake replaces the old one, the two are cross-faded. With it, the
// zodiacal light (its own cube, alike). In the
// relativistic view the light comes from its direction at rest, Doppler
// shifted in its bands (relsky.glsl).

#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform samplerCube skyA;
layout(set = 0, binding = 1) uniform samplerCube skyB;
layout(set = 0, binding = 2) uniform samplerCube zodiacal;

#include "relativity.glsl"
#include "relsky.glsl"

layout(push_constant) uniform Params {
	vec4 galFromView[3]; // rows of the rotation view -> Galactic (xyz); w: the camera's velocity (view, units of c)
	vec4 proj;           // 1/fx, 1/fy, fade to skyB, zodiacal light: S10 per unit of its cube (0: none)
	vec4 colour[3];      // bands (S10) -> scene RGB (incl. the eye's adaptation)
	vec4 band;           // x: what is bright in it so many times brighter still (0: as it is), y: 1 / the radiance of 1 S10
} pc;

void main ()
{
	// inverse of the projection (x' = fx x / z, y' = -fy y / z)
	vec3 v = normalize (vec3 (vNdc.x * pc.proj.x, -vNdc.y * pc.proj.y, 1.0));
	// (relativistic view: the camera's velocity in the rows' w, view space: the direction at rest)
	vec3 beta = vec3 (pc.galFromView[0].w, pc.galFromView[1].w, pc.galFromView[2].w);
	float D = RelDopplerSeen (v, beta);
	v = RelTrueDirOf (v, beta);
	vec3 d = vec3 (dot (pc.galFromView[0].xyz, v), dot (pc.galFromView[1].xyz, v), dot (pc.galFromView[2].xyz, v));
	vec4 b = texture (skyA, d);
	if (pc.proj.z > 0.0) b = mix (b, texture (skyB, d), pc.proj.z);
	b *= 4096.0; // (the bake's S10 per stored unit: GalaxySky::BAKE_SCALE)
	b += pc.proj.w * texture (zodiacal, d);
	b = RelShiftBands (b, D);
	vec3 c = max (vec3 (dot (pc.colour[0], b), dot (pc.colour[1], b), dot (pc.colour[2], b)), vec3 (0.0));
	// (the balanced picture, exposed less than the night alone would be: the
	// band brighter of its own, the sky between the stars as dark as it is)
	if (pc.band.x > 0.0) c *= 1.0 + pc.band.x * smoothstep (130.0, 450.0, dot (c, vec3 (0.2126, 0.7152, 0.0722)) * pc.band.y);
	outColor = vec4 (c, 1.0);
}
