// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The camera's pre-exposure (exposure plan M3, Scene::preExp): scene light
// is written P times its value, held below 3.2e4 so that a 16-bit image keeps
// it (two such layers added stay finite). Held by scaling the colour, not each
// channel: the tone curve keeps a colour's hue however far above white it is -
// a sunlit ocean 1e5 times white still reads blue against white clouds

#ifndef PREEXP_GLSL
#define PREEXP_GLSL

vec3 PreExpCap (vec3 c)
{
	float m = max (c.r, max (c.g, c.b));
	return m > 3.2e4 ? c * (3.2e4 / m) : c;
}

#endif
