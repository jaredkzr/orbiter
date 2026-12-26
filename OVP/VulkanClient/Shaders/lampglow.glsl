// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The air over a lit base, seen against the sky or the clouds: the light of
// a group of lamps scattered towards the eye along the line of sight d,
// I / r^2 summed over it (the group 150 m wide). g: where the group is, from
// the camera [m] (in d's frame), w: its strength [scene units x m]. Haze
// scatters forwards: none is drawn away from the lamps, nor from 5 km on,
// and the night sky there stays as it is
vec3 LampGlow (vec3 d, vec4 g)
{
	if (g.w <= 0.0) return vec3 (0.0);
	float r = length (g.xyz), t = dot (g.xyz, d), h = sqrt (max (r * r - t * t, 0.0) + 150.0 * 150.0);
	return vec3 (1.0, 0.86, 0.66) * (g.w * (1.5707963 + atan (t, h)) / h * smoothstep (0.3, 1.0, t / max (r, 1.0)) * (1.0 - smoothstep (2.5e3, 5e3, r)));
}
