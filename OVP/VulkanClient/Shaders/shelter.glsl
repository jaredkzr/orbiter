// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// How sheltered the water is: the share of the open sea's waves that reach
// a point (1: the open sea, 0: a pond), the core's (Src/Orbiter/SeaShelter.h,
// Scene::FillSwell), and what a wave has left there: its amplitude is times
// exp (-Q / k^2), the physics' formula. Requires frame.glsl.
layout(set = FRAME_SET, binding = 13) uniform sampler2D shelterMap; // r: the fine grid (150 m), g: the coarse one (1.2 km), each about the camera

// p: a point (view space)
float SeaShelter (vec3 p)
{
	if (frame.shelterPrm.w <= 0.0) return 1.0;
	// (latitude and longitude from the reference's: from differences, exact near it)
	vec3 up = normalize (frame.swellRef.xyz - frame.swellCentre.xyz);
	vec3 d = p - frame.swellRef.xyz;
	float e = dot (d, frame.swellEast.xyz), n = dot (d, frame.swellNorth.xyz), u = frame.swellCentre.w + dot (d, up);
	float sl = frame.shelterPrm.x, cl = frame.shelterPrm.y;
	float dlng = atan (e, u * cl - n * sl);
	float hp = length (vec2 (e, u * cl - n * sl)), ax = u * sl + n * cl; // (distance from the axis, along it)
	float dlat = atan (ax * cl - hp * sl, hp * cl + ax * sl);
	vec2 a = vec2 (dlng, -dlat);
	vec2 u0 = frame.shelterUV[0].xy + a * frame.shelterUV[0].zw, u1 = frame.shelterUV[1].xy + a * frame.shelterUV[1].zw;
	vec2 b0 = abs (u0 - 0.5), b1 = abs (u1 - 0.5);
	float w0 = smoothstep (0.5, 0.46, max (b0.x, b0.y)), w1 = smoothstep (0.5, 0.46, max (b1.x, b1.y));
	float s = w0 < 1.0 ? mix (1.0, textureLod (shelterMap, u1, 0.0).g, w1) : 1.0;
	return w0 > 0.0 ? mix (s, textureLod (shelterMap, u0, 0.0).r, w0) : s;
}

// Q [1/m^2] (sea::ShelterQ)
float ShelterQ (float s)
{
	s = max (s, 0.01);
	return frame.shelterPrm.z * max (1.0 / (s * s) - 1.0, 0.0);
}
