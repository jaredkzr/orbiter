// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The camera (exposure plan M2, from gate G1): the lens's stray light from
// the Sun - a share of the light reaching the front element scattered over
// the image by the glass, coatings and barrel, with a power-law tail
// k (theta) = theta0 / 2 pi (theta^2 + theta0^2)^-3/2 [1/sr] (normalised
// over the sphere's small angles), whether or not the Sun is in the frame:
// next to the frame it veils the dark sky as a real lens does. (The
// lens's Gaussian glare, the bloom chain, spreads what is in the image;
// this tail reaches far beyond it.) K: the Sun's irradiance at the lens
// (scene units sr: pi at 1 AU) times the share scattered.

const float VEIL_THETA0 = 0.0175; // [rad], about a degree

// uv: texture coordinates; sunDir: the Sun's direction (view space, z
// forward); invProj: 1 / the projection's x and y factors
float SunVeil (vec2 uv, vec3 sunDir, vec2 invProj, float K)
{
	if (K <= 0.0) return 0.0;
	vec3 d = normalize (vec3 ((2.0 * uv.x - 1.0) * invProj.x, (2.0 * uv.y - 1.0) * invProj.y, 1.0));
	float th = acos (clamp (dot (d, sunDir), -1.0, 1.0));
	// (coming in from 90 to 70 degrees off the axis: in a dark view, the exposure open, it began with a jump)
	return K * max (sunDir.z, 0.0) * smoothstep (0.0, 0.34, sunDir.z) * (VEIL_THETA0 / 6.2831853) * pow (th * th + VEIL_THETA0 * VEIL_THETA0, -1.5);
}
