// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The buildings of the cities far off (CityFar): plain boxes, three sides of
// each - its roof and the two walls towards the camera - from the index
// (CityFar.cpp: seven corners; the first of each triangle carries its side)

layout(location = 0) in uvec4 inst; // (CityFar.h FarInst)

#include "cityreach.glsl"

struct FarBox {
	vec3 pos;   // the corner (tile frame: east, up, north [m])
	vec3 n;     // the side's normal
	int side;   // 0: roof, 1 to 4: a wall
	bool gone;
	float cut;
	vec3 rel;   // from its place on the ground
	vec2 size;  // its height, how many times wider it is drawn
};

// mv: tile frame -> view; thin: x how many of the houses are drawn, y how many
// of these, the last ones, shrink away, z how many times wider each is, w the
// tile's high buildings (first in it, all drawn)
FarBox FarCorner (mat4 mv, vec4 thin)
{
	FarBox b;
	vec3 at = vec3(float(inst.x & 0xffffu), float(inst.y & 0xffffu), float(inst.x >> 16)) * vec3(3072.0 / 65535.0, 0.05, 3072.0 / 65535.0) - vec3(1536.0, 400.0, 1536.0);
	float a = float((inst.y >> 16) & 0xffu) * (3.14159265 / 256.0);
	b.cut = float(inst.y >> 24) / 255.0;
	vec3 size = vec3(float(inst.z & 0x3ffu), float(inst.z >> 20), float((inst.z >> 10) & 0x3ffu)) * 0.25;
	vec3 cam = -(transpose(mat3(mv)) * mv[3].xyz) - at; // (from its place)
	b.gone = length(cam) <= CityReach(size.y, b.cut, vec2(frame.city[1].w, frame.city[2].w));
	float nth = float(gl_InstanceIndex) - thin.w, wide = 1.0;
	if (nth >= 0.0) { // (the last ones drawn shrink away: none appears or goes at once)
		wide = thin.z * clamp((thin.x - nth) / thin.y, 0.0, 1.0);
		if (wide <= 0.0) b.gone = true;
	}
	float dark = CITY_DARK;
	if (dark > 0.0 && mix(1.0, CityAltFade(size.y, frame.city[3].w), dark) <= b.cut * 0.996) b.gone = true; // (as the near ones: building.glsl)
	size.xz *= wide;
	b.size = vec2(size.y, wide);
	vec3 X = vec3(cos(a), 0.0, sin(a)), Z = vec3(-X.z, 0.0, X.x);
	float sx = dot(cam, X) < 0.0 ? -1.0 : 1.0, sz = dot(cam, Z) < 0.0 ? -1.0 : 1.0;
	int v = gl_VertexIndex;
	vec3 c = v == 0 ? vec3(sx, 1.0, sz) : v == 1 ? vec3(-sx, 1.0, -sz) : v == 2 ? vec3(sx, 0.0, -sz) : v == 3 ? vec3(-sx, 0.0, sz) :
		v == 4 ? vec3(sx, 1.0, -sz) : v == 5 ? vec3(-sx, 1.0, sz) : vec3(sx, 0.0, sz);
	b.rel = X * (0.5 * c.x * size.x) + Z * (0.5 * c.z * size.z) + vec3(0.0, c.y * size.y, 0.0);
	b.pos = at + b.rel;
	b.n = v == 2 ? X * sx : v == 3 ? Z * sz : vec3(0.0, 1.0, 0.0);
	b.side = v == 2 ? (sx > 0.0 ? 1 : 2) : v == 3 ? (sz > 0.0 ? 3 : 4) : 0;
	return b;
}
