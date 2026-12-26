// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Buildings of the procedural cities (CityKit): walls, roofs and windows.
// The materials are layers of the kit's texture array, in metres of the
// building's own frame; windows are drawn here, a grid of bays and storeys
// fitted to each side (whole bays), so that they stay sharp close up and
// average out where they are finer than the pixels. Lit as mesh surfaces
// (meshshade.glsl).

#version 450
#extension GL_GOOGLE_include_directive : require

#define FRAME_AO
#include "frame.glsl"

#include "shadow.glsl"
#include "lights.glsl"

#define ATM_SET 2
#include "atmosphere.glsl"

layout(set = 1, binding = 0) uniform sampler2DArray kit; // per material: albedo (2i; a: cavity), normal and roughness (2i+1)
layout(set = 0, binding = 4) uniform samplerCube envProbe;

layout(push_constant) uniform Draw {
	mat4 modelView;
	vec4 diffuse;
	vec4 emissive;
	vec4 specular;
	vec4 light;     // rgb: sunlight reaching the object (eclipse)
	vec4 pbr;       // metalness, roughness, reflectivity, dielectric F0 scale
	vec4 heat;      // x: local (solar) time [h]
	vec4 maps;
} draw;

layout(location = 0) in vec3 vPosView;
layout(location = 1) in vec3 vNormalView;
layout(location = 2) in vec3 vObj;
layout(location = 3) in vec3 vObjN;
layout(location = 4) flat in vec2 vShape;
layout(location = 5) flat in vec4 vDim;
layout(location = 6) flat in vec2 vPrm;
layout(location = 7) flat in uvec2 vBits;
layout(location = 8) flat in vec3 vUpView;
layout(location = 9) flat in float vFade;
layout(location = 10) flat in vec3 vEye;

layout(location = 0) out vec4 outColor;

#include "brdf.glsl"
#include "material.glsl"
#include "meshshade.glsl"

// parts (CityKit.h)
const int P_FACADE = 0, P_WALL = 1, P_ROOF_FLAT = 2, P_ROOF = 3, P_TRIM = 4, P_SOFFIT = 5, P_CURVED = 6, P_POST = 7, P_ROAD = 8, P_PAINT = 9, P_GLASS = 10;
// materials (CityKit.cpp): the size of their tiles [m]
const int M_ROOF_FLAT = 10, M_PANEL = 12, M_REGOLITH = 13;
const float TILE[14] = float[](4.0, 3.6, 3.6, 4.0, 4.0, 4.0, 4.0, 3.0, 3.0, 3.0, 4.0, 4.0, 4.0, 4.0);
// roof colours (factors on the material's own; CityKit.cpp RoofColour has the same)
const vec3 ROOF_TINT[16] = vec3[](
	vec3(1.0), vec3(0.75, 0.42, 0.32), vec3(0.42, 0.43, 0.46), vec3(0.45, 0.68, 0.58),
	vec3(0.82, 0.84, 0.86), vec3(0.85, 0.55, 0.40), vec3(0.25, 0.25, 0.27), vec3(0.80, 0.80, 0.80),
	vec3(0.90, 0.82, 0.66), vec3(0.55, 0.25, 0.22), vec3(0.35, 0.55, 0.60), vec3(0.55, 0.45, 0.35),
	vec3(0.65, 0.65, 0.62), vec3(0.30, 0.38, 0.30), vec3(0.95, 0.95, 0.92), vec3(0.62, 0.52, 0.48));
// window styles (CityKit.h): bay width [m], window width and height (shares
// of the bay and storey), sill height (share of the storey), frame colour
// (the last four: bases' - hangars: a big door on the front, high windows about;
// portholes: pressurised modules; none; strips: ribbon windows)
const float WS_BAY[16]  = float[](3.4, 3.0, 3.0, 3.3, 3.0, 1.6, 1.5, 2.0, 6.0, 3.4, 2.8, 3.2, 6.0, 3.0, 3.0, 2.0);
const float WS_W[16]    = float[](0.34, 0.32, 0.45, 0.40, 0.50, 0.92, 0.94, 0.60, 0.80, 0.30, 0.55, 0.42, 0.80, 0.20, 0.0, 0.96);
const float WS_H[16]    = float[](0.45, 0.50, 0.46, 0.62, 0.42, 0.50, 0.80, 0.55, 0.18, 0.40, 0.50, 0.50, 0.12, 0.20, 0.0, 0.30);
const float WS_SILL[16] = float[](0.30, 0.28, 0.30, 0.12, 0.32, 0.30, 0.08, 0.25, 0.72, 0.36, 0.26, 0.28, 0.80, 0.45, 0.0, 0.42);
const vec3 WS_FRAME[16] = vec3[](
	vec3(0.85), vec3(0.85), vec3(0.6), vec3(0.35, 0.33, 0.30), vec3(0.7), vec3(0.25),
	vec3(0.22, 0.23, 0.25), vec3(0.5), vec3(0.4), vec3(0.6, 0.55, 0.45), vec3(0.65), vec3(0.3),
	vec3(0.4), vec3(0.55), vec3(0.5), vec3(0.3));
const int WS_BANDS = 5, WS_CURTAIN = 6, WS_GRID = 7, WS_INDUSTRIAL = 8, WS_HANGAR = 12, WS_PORTHOLE = 13, WS_NONE = 14;
// lit rooms, as luminances seen from outside (the sun's illuminance on white: 1,
// some 40,000 cd/m^2): offices some 16 cd/m^2, homes 8, shop windows 24
// (their walls and ceilings, not their lamps)
const float LUM_LIT = 2.4e-5, FAR_LIT = 0.25, FAR_WINDOW = 3.0; // (a wall in the street lamps' light; what it and the windows are held at in a town far off [white])
const float LUM_OFFICE = 4.0e-4, LUM_HOME = 2.0e-4, LUM_SHOP = 6.0e-4;

uint Hash (uint x)
{
	x ^= x >> 16; x *= 0x7feb352du;
	x ^= x >> 15; x *= 0x846ca68bu;
	x ^= x >> 16;
	return x;
}
float Rnd (ivec2 c, uint seed, uint salt)
{
	return float(Hash(uint(c.x) ^ Hash(uint(c.y) ^ Hash(seed ^ salt)))) * (1.0 / 4294967296.0);
}

// share of lit windows by the local time t [h]: homes (evenings, mornings),
// offices (working hours, some late; the cleaners), shops (opening hours,
// a few displays after), sheds
float Occupancy (int use, float t)
{
	float tt = t < 12.0 ? t + 24.0 : t;
	if (use == 1) return 0.07 + 0.55 * smoothstep(6.5, 8.5, t) * (1.0 - smoothstep(17.0, 19.0, t)) + 0.13 * smoothstep(16.0, 17.0, t) * (1.0 - smoothstep(20.0, 23.0, t));
	if (use == 2) return mix(0.2, 0.62, smoothstep(6.5, 8.0, t) * (1.0 - smoothstep(19.0, 22.0, t)));
	if (use == 3) return 0.2;
	return 0.05 + 0.38 * smoothstep(16.5, 19.0, tt) * (1.0 - smoothstep(22.0, 25.5, tt))
		+ 0.2 * smoothstep(5.0, 6.5, t) * (1.0 - smoothstep(8.0, 9.0, t));
}

// A room behind a window: where the ray from o (x across it, y over its
// floor, z in from the glass [m]) towards d meets its walls (size: its
// width, height, depth): their albedo; h: the hit (z: how deep), lamp: its
// light on them (about 1; the ceiling lights themselves more)
vec3 Room (vec3 o, vec3 d, vec3 size, ivec2 id, uint seed, bool office, out vec3 h, out float lamp)
{
	vec3 t = vec3((d.x > 0.0 ? size.x - o.x : -o.x) / (abs(d.x) < 1e-4 ? (d.x < 0.0 ? -1e-4 : 1e-4) : d.x),
	              (d.y > 0.0 ? size.y - o.y : -o.y) / (abs(d.y) < 1e-4 ? (d.y < 0.0 ? -1e-4 : 1e-4) : d.y),
	              size.z / max(d.z, 1e-4));
	float tm = min(t.x, min(t.y, t.z));
	h = o + d * tm;
	vec3 l = vec3(0.5 * size.x, size.y - 0.3, 0.5 * size.z) - h;
	lamp = 0.35 + 1.1 / (1.0 + 0.35 * dot(l, l));
	float r = Rnd(id, seed, 31u), r2 = Rnd(id, seed, 32u);
	vec3 wall = office ? mix(vec3(0.62, 0.62, 0.60), vec3(0.50, 0.55, 0.60), r) : mix(vec3(0.66, 0.60, 0.50), mix(vec3(0.55, 0.62, 0.60), vec3(0.62, 0.45, 0.36), r2), r);
	if (tm == t.y) {
		if (d.y < 0.0) return office ? vec3(0.16, 0.17, 0.19) : mix(vec3(0.26, 0.17, 0.10), vec3(0.35, 0.32, 0.28), r2); // (carpet, boards)
		// the ceiling: an office's panels of light in rows, a home's one lamp
		vec2 q = office ? abs(fract(vec2(h.x / 1.8, h.z / 2.4)) - 0.5) : abs(h.xz - 0.5 * size.xz) / 2.0;
		if (office ? (q.x < 0.17 && q.y < 0.28) : (max(q.x, q.y) < 0.09)) lamp = 5.0;
		return vec3(0.75);
	}
	// furniture along the walls, a door in the back one
	float u = tm == t.z ? h.x : h.z, f = floor(u / 1.1);
	float top = 0.7 + 1.2 * Rnd(ivec2(int(f), id.x), seed ^ uint(id.y), tm == t.z ? 33u : 34u);
	if (h.y < top && Rnd(ivec2(int(f), id.x), seed ^ uint(id.y), 35u) < 0.6) return wall * mix(vec3(0.30, 0.22, 0.16), vec3(0.55), Rnd(ivec2(int(f), id.y), seed, 36u));
	return wall;
}

struct Surf {
	vec3 base;
	float rough, metal, refl;
	vec3 N;
	vec3 emis;
};

// What a masonry front has besides its windows, by the building's seed: the ground floor in blocks with
// deep joints, or in another tone; a ledge over it, one under the top storey; a cornice with its shadow.
// y above the ground, H the walls' height, sh a storey's [m]
void Front (inout Surf sf, float s, float y, float H, float sh, int storeys, uint seed, float px)
{
	float fine = 1.0 - smoothstep(0.12, 0.45, px), k = Rnd(ivec2(1, 0), seed, 101u), e = 0.5 * px;
	if (fine <= 0.0 || storeys < 2) return;
	float light = 0.0, shade = 0.0, y1 = sh - 0.10;
	if (y < y1) { // the ground floor
		if (k < 0.45) { // (courses of 0.55 m, blocks of 1.1 m)
			float c = y / 0.55, jy = (0.5 - abs(fract(c) - 0.5)) * 0.55, jx = (0.5 - abs(fract(s / 1.1 + 0.5 * mod(floor(c), 2.0)) - 0.5)) * 1.1;
			float j = 1.0 - smoothstep(0.018, 0.018 + px, k < 0.2 ? jy : min(jx, jy));
			sf.base *= (0.94 + 0.12 * Rnd(ivec2(floor(s / 1.1 + 0.5 * mod(floor(c), 2.0)), int(c)), seed, 102u) * (1.0 - smoothstep(0.05, 0.2, px))) * (1.0 - 0.45 * j * min(1.0, 0.036 / max(px, 1e-3) + 0.3) * fine);
		} else if (k < 0.75) sf.base *= mix(vec3(1.0), k < 0.55 ? vec3(0.62, 0.60, 0.58) : k < 0.65 ? vec3(0.80, 0.74, 0.66) : vec3(1.18), fine); // (painted, other stone)
	}
	float h[3] = float[](k < 0.85 ? y1 : -9.0, storeys > 3 && Rnd(ivec2(2, 0), seed, 103u) < 0.55 ? float(storeys - 1) * sh - 0.10 : -9.0, H - 0.42);
	for (int i = 0; i < 3; i++) {
		float t = i == 2 ? 0.42 : 0.20, u = y - h[i];
		light = max(light, smoothstep(-e, e, u) * smoothstep(t + e, t - e, u));
		shade = max(shade, smoothstep(-(i == 2 ? 0.40 : 0.16) - e, -0.02, u) * smoothstep(e, -e, u));
	}
	if (H - y < 0.62 && H - y > 0.44 && k > 0.35) shade = max(shade, 0.8 * step(0.5, fract(s / 0.36)) * (1.0 - smoothstep(0.05, 0.2, px))); // (brackets under the cornice)
	sf.base *= (1.0 + 0.22 * light * fine) * (1.0 - 0.38 * shade * fine);
}

// Windows (and doors) on a facade: s along the side from its centre, y
// above the ground [m]; curved: a cylinder's wall (s about it)
void Facade (inout Surf sf, vec3 Ng, vec3 nO, float s, float y, uint bits, uint seed, bool curved)
{
	int storeys = int(bits & 255u), ws = int((bits >> 16) & 15u);
	float sh = vPrm.x;
	bool sideX = abs(nO.x) > abs(nO.z);
	float faceW = curved ? 1.5707963 * (vDim.x + vDim.y) : (sideX ? vDim.y : vDim.x) * vShape.y;
	if (ws == WS_NONE) return;
	float px0 = max(length(fwidth(vObj)), 1e-4);
	if (ws == WS_HANGAR) { // (a base's hangar: one big door on its front, high windows about)
		int fc = sideX ? (nO.x > 0.0 ? 0 : 1) : (nO.z > 0.0 ? 2 : 3);
		bool fr = (bits & (1u << 27)) != 0u ? fc == 1 : fc == 3;
		if (fr && !curved) {
			float H = vDim.z > 0.0 ? vDim.z : vDim.w; // (walls, or an arch's height)
			float hh = min(0.86 * (vDim.z > 0.0 ? vDim.z : 0.62 * vDim.w), 16.0);
			float hw = vDim.z > 0.0 ? 0.42 * faceW : 0.5 * faceW * sqrt(max(1.0 - hh / max(H, 1.0), 0.0)) - 0.6;
			float dd = max(abs(s) - hw, y - hh);
			float inDoor = 1.0 - smoothstep(-0.5 * px0, 0.5 * px0, dd);
			float frameD = 1.0 - smoothstep(-0.5 * px0, 0.5 * px0, dd - 0.35);
			if (frameD > 0.0) {
				float groove = 1.0 - smoothstep(0.02, 0.02 + px0, abs(fract(y / 0.6) - 0.5) * 0.6);
				float seamV = 1.0 - smoothstep(0.02, 0.02 + px0, abs(fract((s + hw) / max(2.0 * hw / 4.0, 1.0)) - 0.5) * 2.0 * hw / 4.0);
				vec3 dc = vec3(0.42, 0.44, 0.46) * (1.0 - 0.3 * max(groove, seamV) * (1.0 - smoothstep(0.03, 0.1, px0)));
				sf.base = mix(sf.base, vec3(0.30, 0.30, 0.32), frameD - inDoor);
				sf.base = mix(sf.base, dc, inDoor);
				sf.rough = mix(sf.rough, 0.5, frameD);
				sf.metal = mix(sf.metal, 0.6, inDoor);
				// (at night: light under it, the gap at its foot)
				float dark = smoothstep(0.06, -0.06, dot(vUpView, frame.sunDir.xyz));
				sf.emis += vec3(1.0, 0.85, 0.6) * 0.6 * 4e-3 * dark * inDoor * (1.0 - smoothstep(0.0, 0.25, y)); // (exposure plan M2: about 100 cd/m^2)
				sf.N = normalize(mix(sf.N, Ng, frameD));
			}
			if (inDoor > 0.99) return;
		}
		ws = WS_INDUSTRIAL;
	}
	bool base = draw.specular.x > 0.5; // (a base's building)
	// masonry: each house its own bays, sizes of windows and trim
	bool stone = !base && !curved && (ws <= 4 || ws == WS_GRID || (ws >= 9 && ws <= 11));
	float hv = stone ? Rnd(ivec2(3, 0), seed, 104u) : 0.5, hw_ = stone ? Rnd(ivec2(4, 0), seed, 105u) : 0.5;
	float nb = max(1.0, floor(faceW / (WS_BAY[ws] * (stone && faceW > 8.0 ? 0.86 + 0.36 * hv : 1.0)) + 0.5));
	float bay = faceW / nb;
	vec2 g = vec2((s / faceW + 0.5) * nb, y / sh);
	ivec2 cell = ivec2(floor(g));
	vec2 f = g - vec2(cell);
	float px = max(length(fwidth(vObj)), 1e-4);
	// precast panels: joints between storeys and every second bay
	if ((bits >> 28) == 1u && y > 0.0) {
		float jx = min(fract(0.5 * g.x), 1.0 - fract(0.5 * g.x)) * 2.0 * bay, jy = min(f.y, 1.0 - f.y) * sh;
		float joint = 1.0 - smoothstep(0.015, 0.015 + px, min(jx, jy));
		sf.base *= 1.0 - 0.45 * joint * (1.0 - smoothstep(0.02, 0.06, px));
	}
	if (stone && y > 0.0 && storeys > 1 && (bits & (1u << 25)) == 0u) Front(sf, s, y, max(vDim.z - vPrm.y, float(storeys) * sh), sh, storeys, seed, px);
	if (y <= 0.0 || y >= float(storeys) * sh) return;
	int face = curved ? 0 : sideX ? (nO.x > 0.0 ? 0 : 1) : (nO.z > 0.0 ? 2 : 3);
	uint fseed = seed * 4u + uint(face);

	float ww = WS_W[ws], wh = WS_H[ws], sill = WS_SILL[ws];
	vec3 frameCol = WS_FRAME[ws];
	bool door = false;
	if (stone) {
		ww *= 0.86 + 0.30 * hw_;
		if (storeys > 2) { // (tall windows on the first floor, low ones under the roof; in pairs)
			if (hv > 0.35) { if (cell.y == 1) wh = min(wh * 1.16, 0.95 - sill); else if (cell.y == storeys - 1) wh *= 0.80; }
			if (hw_ > 0.62 && (int(nb) & 1) == 0 && cell.y > 0) f.x += ((cell.x & 1) == 0 ? -1.0 : 1.0) * min(0.13, 0.42 * (1.0 - ww));
		}
	}
	bool shop = (bits & (1u << 24)) != 0u && cell.y == 0 && (base || curved || face != ((bits & (1u << 27)) != 0u ? 0 : 2)); // (none towards the court)
	ivec2 sid = ivec2(int(floor(float(cell.x) / 3.0)), 0); // (a few bays to a shop)
	if (shop) ww = 0.90, wh = 0.70, sill = 0.04, frameCol = vec3(0.2);
	// a house's door: on its front, in the bay nearest the middle
	bool front = curved ? true : (bits & (1u << 27)) != 0u ? face == 1 : face == 3;
	if ((bits & (1u << 25)) != 0u && front && cell.y == 0 && cell.x == (curved ? 0 : int(floor(0.5 * nb)))) {
		door = true;
		if (ws == WS_PORTHOLE) ww = min(2.0 / bay, 0.9), wh = min(2.3 / sh, 0.9), sill = 0.0; // (an airlock)
		else ww = min(1.0 / bay, 0.8), wh = min(2.1 / sh, 0.85), sill = 0.0;
	}
	// everywhere else the ways in: glazed doors every few bays of the ground floor
	bool entry = false;
	if (!base && !door && cell.y == 0 && !curved && (bits & (1u << 25)) == 0u && ws != WS_INDUSTRIAL
		&& (int(nb) < 6 ? cell.x == int(nb) / 2 : cell.x % 6 == 2 + int(Rnd(ivec2(cell.x / 6, 0), fseed, 8u) * 3.0))) {
		entry = true;
		ww = min(1.9 / bay, 0.9), wh = min(2.5 / sh, 0.85), sill = 0.0, frameCol = vec3(0.3, 0.3, 0.32);
	}
	// sheds: roller doors on the ground
	if (ws == WS_INDUSTRIAL && cell.y == 0 && Rnd(cell, fseed, 7u) < 0.35) {
		door = true;
		ww = 0.7, wh = min(4.5 / sh, 0.8), sill = 0.0;
	}

	// distance to the window's edge [m] (negative inside), the pixel's size
	float dx = (abs(f.x - 0.5) - 0.5 * ww) * bay;
	float dy = max(sill - f.y, f.y - (sill + wh)) * sh;
	float d = max(dx, dy);
	if (ws == WS_PORTHOLE && !door) d = length(vec2((f.x - 0.5) * bay, (f.y - 0.55) * sh)) - 0.45; // (round)
	float fw = door ? 0.05 : (ws == WS_CURTAIN ? 0.05 : 0.08); // frame width [m]
	float opening = 1.0 - smoothstep(-0.5 * px, 0.5 * px, d);
	float glass = 1.0 - smoothstep(-fw - 0.5 * px, -fw + 0.5 * px, d);
	// where the grid is finer than the pixels: its average
	float far = smoothstep(0.25, 0.7, max(length(fwidth(g.x)), length(fwidth(g.y))));
	if (far > 0.0) {
		float ga = max(ww * bay - 2.0 * fw, 0.0) / bay * max(wh * sh - 2.0 * fw, 0.0) / sh;
		float oa = ww * wh;
		opening = mix(opening, oa, far);
		glass = mix(glass, ga, far);
	}
	float frm = max(opening - glass, 0.0);

	if (door) {
		vec3 dc = ws == WS_INDUSTRIAL ? vec3(0.45, 0.46, 0.47)
			: mix(vec3(0.25, 0.12, 0.06), vec3(0.6, 0.6, 0.58), Rnd(cell, fseed, 3u));
		sf.base = mix(sf.base, dc, opening);
		sf.rough = mix(sf.rough, 0.6, opening);
		sf.N = normalize(mix(sf.N, Ng, opening));
		return;
	}
	bool office = ws == WS_BANDS || ws == WS_CURTAIN || ws == WS_GRID || ws == 15;
	int use = shop ? 2 : ws == WS_INDUSTRIAL ? 3 : office ? 1 : 0;
	float near = 1.0 - smoothstep(0.03, 0.10, px); // (the rooms, blinds and mullions drawn)
	bool rail = false;

	// a masonry wall's relief: the sill's ledge and its shadow, the foot of the wall dirtier
	if (!base && near > 0.0 && ws != WS_CURTAIN && ws != WS_BANDS && !shop && !entry) {
		float led = (abs(f.x - 0.5) - 0.5 * ww) * bay - 0.08, ly = (sill - f.y) * sh; // (ly: below the sill)
		float in_ = 1.0 - smoothstep(-0.5 * px, 0.5 * px, led);
		float ledge = in_ * (smoothstep(-0.5 * px, 0.5 * px, ly) - smoothstep(0.07 - 0.5 * px, 0.07 + 0.5 * px, ly));
		float under = in_ * smoothstep(0.07, 0.08, ly) * (1.0 - smoothstep(0.08, 0.22, ly));
		sf.base *= mix(1.0, 1.25, ledge * near) * (1.0 - 0.35 * under * near);
		if (stone) { // (surrounds, a lintel, shutters or an iron rail: a house has one of them)
			float kind = Rnd(ivec2(5, 0), seed, 106u), up = (f.y - sill - wh) * sh;
			if (kind < 0.30) sf.base *= 1.0 + 0.22 * near * (1.0 - smoothstep(0.14 - 0.5 * px, 0.14 + 0.5 * px, d)) * (1.0 - opening);
			else if (kind < 0.55) sf.base *= 1.0 + 0.28 * near * smoothstep(0.18, 0.10, led) * smoothstep(-0.5 * px, 0.5 * px, up) * smoothstep(0.26 + 0.5 * px, 0.26 - 0.5 * px, up);
			else if (kind < 0.70 && ws <= 4 && ww < 0.42) {
				float sx = (abs(f.x - 0.5) - 0.5 * ww) * bay, sw = 0.5 * ww * bay;
				float leaf = smoothstep(-0.5 * px, 0.5 * px, sx - 0.03) * smoothstep(sw + 0.5 * px, sw - 0.5 * px, sx) * (1.0 - smoothstep(-0.5 * px, 0.5 * px, dy));
				vec3 sc = kind < 0.60 ? vec3(0.10, 0.16, 0.12) : kind < 0.65 ? vec3(0.42, 0.42, 0.40) : vec3(0.20, 0.10, 0.07);
				sf.base = mix(sf.base, sc * (1.0 - 0.3 * step(0.6, fract(f.y * sh / 0.07)) * (1.0 - smoothstep(0.01, 0.04, px))), leaf * near);
			} else if (kind > 0.80 && cell.y > 0 && storeys > 2) rail = true;
		}
	}
	if (!base) sf.base *= mix(0.72, 1.0, smoothstep(0.0, 1.2, y + 0.4 * Rnd(ivec2(int(floor(s * 1.5)), 0), fseed, 4u)));

	// a shop's sign over its window: a few bays to a shop, each its own colour
	float dark = smoothstep(0.06, -0.06, dot(vUpView, frame.sunDir.xyz));
	float t = draw.heat.x;
	if (shop && !base) {
		float yb = f.y * sh, y0 = 0.76 * sh, y1 = min(y0 + 0.75, 0.97 * sh);
		float band = smoothstep(y0 - 0.5 * px, y0 + 0.5 * px, yb) * (1.0 - smoothstep(y1 - 0.5 * px, y1 + 0.5 * px, yb));
		float sr = Rnd(sid, fseed, 41u), sg = Rnd(sid, fseed, 42u);
		vec3 sc = sr < 0.22 ? vec3(0.45, 0.05, 0.04) : sr < 0.40 ? vec3(0.03, 0.12, 0.30) : sr < 0.55 ? vec3(0.03, 0.18, 0.09) : sr < 0.72 ? vec3(0.03) : sr < 0.88 ? vec3(0.62) : vec3(0.60, 0.32, 0.04);
		// (its lettering: a row of strokes, no writing)
		float lx = (fract(g.x / 3.0) - 0.5) * 3.0 * bay, lw = (0.18 + 0.2 * sg) * 3.0 * bay;
		float let = step(abs(lx), lw) * step(0.35, Rnd(ivec2(int(floor(lx / 0.16)), sid.x), fseed, 43u)) * step(abs(yb - 0.5 * (y0 + y1)), 0.17) * near;
		vec3 lc = dot(sc, vec3(0.333)) > 0.4 ? vec3(0.08) : vec3(0.75);
		sf.base = mix(sf.base, mix(sc, lc, let), band);
		sf.rough = mix(sf.rough, 0.4, band);
		sf.N = normalize(mix(sf.N, Ng, band));
		if (dark > 0.0 && sg < (Rnd(sid, fseed, 11u) < Occupancy(2, t) ? 0.7 : 0.12)) sf.emis += mix(sc, lc, let) * (band * dark * LUM_SHOP * (0.4 + sr)); // (lit from within or by lamps)
	}

	// behind the glass: a room, its blinds or curtains
	float r = Rnd(cell, fseed, 1u);
	ivec2 rid = office ? ivec2(cell.x >> 2, cell.y) : cell; // (offices: rooms four bays wide)
	vec3 roomCol = vec3(0.055, 0.052, 0.048) * (0.7 + 0.6 * Rnd(rid, fseed, 2u)); // (the mean of what follows, by day)
	float lampAt = 0.5; // (the light on what is seen, its colour)
	if (near > 0.0 && glass > 0.0 && ws != WS_PORTHOLE && !curved) {
		float cx = office ? float(cell.x - (rid.x << 2)) : 0.0, W = office ? 4.0 * bay : bay;
		vec3 ray = vObj - vEye;
		vec3 S = sideX ? vec3(0.0, 0.0, sign(nO.x)) : vec3(-sign(nO.z), 0.0, 0.0);
		vec3 d3 = vec3(dot(ray, S), ray.y, max(-dot(ray, nO), 1e-3)), h;
		float lamp;
		vec3 a = Room(vec3((cx + f.x) * bay, f.y * sh, 0.0), normalize(d3), vec3(W, sh - 0.3, shop ? 7.0 : office ? 8.0 : 4.5), rid, fseed, office || shop, h, lamp);
		roomCol = mix(roomCol, a * 0.42 * exp(-h.z / 2.5), near); // (daylight, falling off from the window)
		lampAt = mix(lampAt, dot(a, vec3(0.333)) * lamp, near);
	}
	// blinds let down some way, or curtains drawn to the sides or closed
	float cover = 0.0;
	vec3 coverCol = vec3(0.45, 0.44, 0.42);
	if (!shop && !entry && ws != WS_PORTHOLE) {
		float hy = clamp((f.y - sill) / wh, 0.0, 1.0), hx = abs(f.x - 0.5) / (0.5 * ww);
		if (office ? r < 0.35 : r < 0.2) { // (offices: mostly alike along a room)
			float dn = office ? mix(Rnd(rid, fseed, 5u), Rnd(cell, fseed, 6u), 0.25) : Rnd(cell, fseed, 6u);
			cover = smoothstep(1.0 - dn - 0.02, 1.0 - dn, hy);
			coverCol *= 1.0 - 0.25 * near * (1.0 - smoothstep(0.008, 0.03, px)) * step(0.7, fract(f.y * sh / 0.05)); // (slats)
		} else if (!office && r < 0.62) {
			float c = r < 0.30 ? 1.0 : 0.25 + 0.5 * Rnd(cell, fseed, 7u);
			cover = smoothstep(1.0 - c - 0.03, 1.0 - c, hx);
			coverCol = mix(vec3(0.50, 0.46, 0.38), mix(vec3(0.42, 0.20, 0.16), vec3(0.25, 0.32, 0.42), Rnd(cell, fseed, 9u)), step(0.6, Rnd(cell, fseed, 10u)));
			coverCol *= 1.0 - 0.3 * near * (0.5 + 0.5 * sin(f.x * bay * 55.0 + 3.0 * sin(f.x * bay * 9.0)));
		}
		cover *= 1.0 - 0.7 * far; // (their mean, a pale haze otherwise)
	}
	vec3 glassBase = mix(roomCol, coverCol * 0.55, cover);
	float glassMetal = 0.0;
	if (ws == WS_CURTAIN || (bits & (1u << 26)) != 0u) { // coated glass: tinted mirror
		vec3 tint = (bits & (1u << 26)) != 0u ? vec3(0.30, 0.42, 0.45) : vec3(0.32, 0.34, 0.36);
		glassBase = mix(tint, glassBase, 0.3);
		glassMetal = 0.6;
	}
	// mullions of large panes; the leaves of a glazed door
	if (near > 0.0 && (shop || entry)) {
		float mx = min(abs(f.x - 0.5) * bay, shop ? 1e3 : abs(f.y * sh - 1.05));
		float mu = (1.0 - smoothstep(0.02, 0.02 + px, mx)) * glass * near;
		frm += mu, glass -= mu;
	}
	if (rail) { // (an iron rail before the window's foot: bars, painted black)
		float ry = (f.y - sill) * sh, bar = min(abs(fract(f.x * bay / 0.13) - 0.5) * 0.13, min(abs(ry - 0.85), abs(ry - 0.12)));
		float r_ = (1.0 - smoothstep(0.009, 0.009 + px, bar)) * smoothstep(0.90 + px, 0.90, ry) * glass * near * min(1.0, 0.018 / px + 0.25);
		frm += r_, glass -= r_, frameCol = mix(frameCol, vec3(0.15), r_);
	}
	// the reveal's shadow: glass and frame lie 0.15 m in from the wall
	{
		float ln = dot(Ng, frame.sunDir.xyz), lu = dot(vUpView, frame.sunDir.xyz), ls = dot(cross(Ng, vUpView), frame.sunDir.xyz);
		if (ln > 0.02 && lu > 0.0 && near > 0.0) {
			float k = 0.15 / ln, yT = (sill + wh - f.y) * sh, xS = (0.5 * ww + (ls > 0.0 ? 0.5 - f.x : f.x - 0.5)) * bay;
			float sh_ = max(1.0 - smoothstep(k * lu - px, k * lu + px, yT), 1.0 - smoothstep(k * abs(ls) - px, k * abs(ls) + px, xS));
			glassBase *= 1.0 - 0.6 * sh_ * near, frameCol *= 1.0 - 0.35 * sh_ * near;
		}
	}

	// at night: rooms lit by the local time and the building's own habits
	if (dark > 0.0) {
		float occ = clamp(Occupancy(use, t) * (0.5 + 1.0 * Rnd(ivec2(0), seed, 13u)), 0.0, 1.0);
		if (ws == WS_PORTHOLE) occ = 0.7; // (a base's habitats: crews about the clock)
		if (entry) occ = 1.0;
		// (offices: whole storeys lit or dark - open plan, a tenant or the
		// cleaners about -, elsewhere single rooms)
		float fl = Rnd(ivec2(cell.y, 0), seed, 15u), occR = occ;
		if (office && !shop) occR = fl < 0.45 * occ ? 0.88 : 0.62 * occ;
		// (far: not the occupancy as an even glow, which looked like a grey
		// haze over the skylines, but blocks of windows about a pixel in size,
		// each lit or not at that rate: the lights' sparkle; the blocks' sizes
		// blended between powers of two, anchored to the building)
		float litFar = 0.0;
		if (far > 0.0) {
			float L = log2(max(max(length(fwidth(g.x)), length(fwidth(g.y))), 1.0));
			int l0 = min(int(L), 8);
			float b0 = Rnd(cell >> l0, fseed, 11u + uint(l0)) < occ ? 1.0 : 0.0;
			float b1 = Rnd(cell >> (l0 + 1), fseed, 12u + uint(l0)) < occ ? 1.0 : 0.0;
			litFar = mix(b0, b1, fract(L));
		}
		float lit = mix(Rnd(office && !shop ? rid : cell, fseed, 11u) < occR ? 1.0 : 0.0, litFar, far);
		if (shop && !base) lit = mix(Rnd(sid, fseed, 11u) < Occupancy(2, t) ? 1.0 : 0.05, litFar, far); // (a shop as a whole; the closed ones a night light at the back)
		float c = Rnd(rid, fseed, 12u);
		vec3 lc = use == 1 ? (c < 0.55 ? vec3(1.0, 0.95, 0.82) : c < 0.8 ? vec3(0.80, 0.90, 1.0) : vec3(1.0, 0.78, 0.50))
			: use == 2 ? vec3(1.0, 0.88, 0.7)
			: c < 0.62 ? vec3(1.0, 0.62, 0.30) : c < 0.90 ? vec3(1.0, 0.84, 0.64) : c < 0.97 ? vec3(0.86, 0.92, 1.0) : vec3(0.45, 0.58, 1.0);
		float b = Rnd(shop && !base ? sid : rid, fseed, 14u);
		float lum = (use == 1 ? LUM_OFFICE : use == 2 ? LUM_SHOP : LUM_HOME) * (use == 2 ? (base ? 0.6 + 0.8 * b : 0.15 + 1.25 * b * b) : base ? 0.25 + 2.2 * b * b : 0.18 * exp(2.4 * b)); // (some rooms bright, most dim: over a factor of 11)
		if (ws == WS_PORTHOLE) lum = 2.0 * LUM_OFFICE;
		if (glassMetal > 0.0) lum *= 0.6; // (the coating)
		lc = mix(lc, vec3(0.95, 0.84, 0.66), far); // (the average)
		float hy = clamp((f.y - sill) / wh, 0.0, 1.0);
		float seen = mix(lampAt * 2.0, base ? 0.55 : 0.30 + 0.45 * hy * hy + 0.25 * exp(-6.0 * (f.x - 0.3 - 0.4 * r) * (f.x - 0.3 - 0.4 * r)), cover); // (blinds and curtains glow, most by the lamp behind them)
		sf.emis += lc * mix(vec3(1.0), coverCol * 1.6, cover * near) * (lum * lit * glass * dark * mix(1.0, seen, near));
	}
	// panes not quite in line: the skyline in them breaks up
	if (near > 0.0 || far < 1.0) {
		vec3 Sv = cross(Ng, vUpView);
		vec2 tl = vec2(Rnd(cell, fseed, 51u), Rnd(cell, fseed, 52u)) - 0.5;
		Ng = normalize(Ng + (Sv * tl.x + vUpView * tl.y) * (glass * (1.0 - far) * (office ? 0.02 : 0.035)));
	}
	sf.base = mix(sf.base, frameCol * frameCol, frm);
	sf.base = mix(sf.base, glassBase, glass);
	sf.rough = mix(mix(sf.rough, 0.45, frm), 0.04, glass);
	sf.metal = mix(sf.metal, glassMetal, glass);
	sf.refl = mix(sf.refl, 1.0, glass);
	sf.N = normalize(mix(sf.N, Ng, opening));
}

// What a pane mirrors in direction R (view): the sky, the houses across the
// street before it, the ground. (Not the environment probe: it is taken at
// the ship the camera follows, not at the street - by day from a daylit
// ship far off, every window of a city at night shone blue-white - and has
// no cities in it.) y: over the ground [m]
vec3 CityMirror (vec3 R, float y, uint seed)
{
	vec3 up = vUpView;
	float el = dot(R, up);
	vec3 col = Environment(normalize(mat3(atm.viewToPlanet) * R));
	// the houses across: 25 m off, by the direction
	vec3 a = R - up * el;
	float az = atan(dot(a, cross(up, vec3(0.0, 0.0, 1.0)) + vec3(1e-5, 0.0, 0.0)), dot(a, vec3(0.0, 0.0, 1.0))) * 5.0;
	float tanE = el / max(length(a), 1e-3), k = floor(az);
	float top = 9.0 + 16.0 * Rnd(ivec2(int(k), 0), seed, 61u) * Rnd(ivec2(int(k), 1), seed, 62u);
	float w = max(fwidth(tanE), 0.01);
	float across = smoothstep(-w, w, (top - y) / 25.0 - tanE);
	vec3 sunL = frame.sunColor.rgb * max(dot(up, frame.sunDir.xyz), 0.0);
	vec3 wall = vec3(0.30, 0.28, 0.26) * (0.6 + 0.6 * Rnd(ivec2(int(k), 2), seed, 63u)) * (frame.ambient.rgb * ambientShare + 0.25 * sunL);
	return mix(col, wall, across);
}

// The street lamps' light on the walls (the road map's pools: CityField),
// and the city's glow from below; y: over the ground [m]
vec3 StreetLight (vec3 N, float y)
{
	float dark = smoothstep(0.05, -0.03, dot(vUpView, frame.sunDir.xyz));
	if (dark <= 0.0 || frame.city[0].w < 0.5) return vec3(0.0);
	vec3 d = vPosView + N * 4.0 - frame.city[0].xyz;
	vec2 p = vec2(dot(d, frame.city[1].xyz), dot(d, frame.city[2].xyz));
	vec2 uc = p * frame.city[3].y + 0.5;
	vec4 m = vec4(0.0);
	float ec = max(abs(uc.x - 0.5), abs(uc.y - 0.5));
	if (ec < 0.499) m = textureLod(cityMap[1], vec2(uc.x, uc.y * 0.5), 0.0) * vec4(vec3(smoothstep(0.5, 0.45, ec)), 1.0);
	vec3 c = mix(vec3(1.0, 0.55, 0.18), vec3(1.0, 0.93, 0.82), m.a);
	float side = 0.4 + 0.6 * clamp(1.0 - dot(N, vUpView), 0.0, 1.0);
	vec2 ud = p * frame.city[3].z + 0.5;
	float town = max(abs(ud.x - 0.5), abs(ud.y - 0.5)) < 0.49 ? textureLod(cityMap[2], ud, 0.0).a : 1.0; // (how large)
	return dark * side * (c * (1.6e-4 * m.b * exp(-max(y - 6.0, 0.0) / 4.0)) + vec3(1.0, 0.80, 0.58) * 0.9e-5 * mix(0.62, 1.0, town) * exp(-y / 90.0)); // (some 16 lx at the foot, 1.1 lx of glow)
}

// A bridge's road (CITY_DECK: along x): asphalt between pavements, the lines
// of its lanes (the street's as in tilecity.glsl CityStreets)
void Deck (inout Surf sf, vec3 Ng, uint bits, uint seed)
{
	float px = max(length(fwidth(vObj.xz)), 1e-3), e = 0.5 * px + 0.01, w = 0.07;
	float hw = vPrm.x, c = abs(vObj.z), d = hw - c;
	int cls = int(bits & 15u);
	bool oneway = (bits & 16u) != 0u, us = int((bits >> 8) & 15u) == 3; // (a concrete deck: CityKit)
	vec3 slab = sf.base * 1.1;
	vec3 asph = vec3(0.078, 0.077, 0.076) * (0.8 + 0.6 * dot(sf.base, vec3(0.7)));
	sf.N = Ng, sf.rough = 0.85;
	if (cls >= 12) { // (rails on ballast)
		asph = vec3(0.14, 0.13, 0.115) * (0.7 + dot(sf.base, vec3(0.8)));
		asph = mix(asph, vec3(0.34, 0.33, 0.32), smoothstep(0.035 + e, 0.035 - e, abs(c - 0.75)) * min(1.0, 0.07 / px));
	} else if (cls == 7) asph = slab;
	else {
		if (us) asph *= cls == 0 || cls == 9 ? 1.8 : 1.3;
		float len = vDim.x, dash = step(0.5, fract(vObj.x / len * max(round(len / 12.0), 1.0)));
		bool lanes = oneway || cls == 0 || cls == 9;
		float m = max(lanes ? floor(2.0 * hw / 3.4) : floor(hw / 3.2), 1.0), lane = lanes ? 2.0 * hw / m : hw / m;
		float ph = c / lane + (lanes && mod(m, 2.0) > 0.5 ? 0.5 : 0.0), lb = (0.5 - abs(fract(ph) - 0.5)) * lane, line = 0.0;
		if (lanes) line = c < (0.5 * m - 0.5) * lane ? smoothstep(w + e, w - e, lb) * dash : 0.0;
		else if (cls <= 5) line = c < 0.5 * lane ? (m > 1.5 || us ? smoothstep(w + e, w - e, abs(c - 0.15)) : smoothstep(w + e, w - e, c) * dash) : d > 0.5 * lane ? smoothstep(w + e, w - e, lb) * dash : 0.0;
		if (cls == 0 || cls == 9) line = max(line, smoothstep(w + e, w - e, abs(d - 0.45)));
		// (worn as the street's: tilecity.glsl; the slabs' joints)
		float mid_ = 1.0 - smoothstep(0.15, 0.8, px), lc = abs(fract(ph) - 0.5) * lane;
		asph *= 1.0 + mid_ * (0.20 * exp(-(lc - 0.8) * (lc - 0.8) * 9.0) - 0.22 * exp(-lc * lc * 5.0));
		asph *= 0.88 + 0.24 * Rnd(ivec2(floor(vObj.x / 4.6), floor(vObj.z / lane)), seed, 97u);
		asph *= 1.0 - 0.5 * mid_ * smoothstep(0.03 + e, 0.03 - e, abs(fract(vObj.x / 4.6) - 0.5) * 4.6) * (us ? 1.0 : 0.0);
		asph *= 1.0 - 0.4 * exp(-max(d, 0.0) * 1.6);
		asph = mix(asph, us && !lanes && c < 0.5 ? vec3(0.58, 0.40, 0.07) : vec3(0.62, 0.61, 0.58), 0.75 * line * min(1.0, 2.0 * w / px));
	}
	slab = mix(slab, vec3(0.38, 0.37, 0.355), smoothstep(-0.30 - e, -0.30 + e, d));
	sf.base = mix(slab, asph, smoothstep(-e, e, d));
}

// The dressing in plain colours (CityKit MakeProp): kind 0 a car's paint,
// 1 a fence of boards, 2 a hedge
void Paint (inout Surf sf, vec3 Ng, vec3 col, int kind, float s, float y, uint seed)
{
	float px = max(length(fwidth(vObj)), 1e-3);
	sf.base = col, sf.N = Ng;
	if (kind == 0) {
		sf.rough = 0.25, sf.refl = 0.25;
		sf.base *= mix(0.25, 1.0, smoothstep(0.24, 0.30, y / max(vDim.z, 0.1))); // (sills)
		float end = 0.5 * vDim.x - abs(vObj.x);
		if (end < 0.12 && abs(abs(vObj.z) - 0.62) < 0.2 && abs(y - 0.68) < 0.09) sf.base = vObj.x > 0.0 ? vec3(0.65) : vec3(0.25, 0.01, 0.01); // (lamps)
	} else if (kind == 1) {
		sf.rough = 0.9;
		float b = floor(s / 0.14), fine = 1.0 - smoothstep(0.03, 0.12, px);
		sf.base *= 1.0 + fine * (0.35 * Rnd(ivec2(int(b), 0), seed, 91u) - 0.17 - 0.6 * smoothstep(0.42, 0.48, abs(fract(s / 0.14) - 0.5)));
	} else if (kind == 12) { // containers, one on another
		float lv = floor(y / 2.59), in_ = y - lv * 2.59, h = Rnd(ivec2(int(lv), 3), seed, 93u);
		sf.base = h < 0.22 ? vec3(0.30, 0.055, 0.03) : h < 0.42 ? vec3(0.03, 0.09, 0.22) : h < 0.56 ? vec3(0.33, 0.32, 0.30) : h < 0.70 ? vec3(0.42, 0.13, 0.02) : h < 0.82 ? vec3(0.04, 0.15, 0.08) : vec3(0.13, 0.12, 0.115);
		sf.rough = 0.6;
		bool end = 0.5 * vDim.x - abs(vObj.x) < 0.02, top = y > vDim.z - 0.01;
		float fine = 1.0 - smoothstep(0.04, 0.16, px);
		if (end) { // (its doors: bars, the gap between)
			float b = min(min(abs(abs(vObj.z) - 0.35), abs(abs(vObj.z) - 0.85)), abs(vObj.z));
			sf.base *= 1.0 - 0.45 * fine * smoothstep(0.05, 0.02, b);
		} else sf.base *= 1.0 - fine * 0.35 * smoothstep(0.35, 0.65, abs(fract(vObj.x / 0.28) - 0.5) * 2.0);
		if (!top) sf.base *= 1.0 - 0.55 * smoothstep(0.07 + px, 0.05, min(in_, 2.59 - in_));
		sf.base *= 0.8 + 0.35 * Rnd(ivec2(floor(vObj.xz * 0.8)), seed, 94u);
	} else if (kind == 13) { // a lorry: the box in its paint, the cab in another
		sf.rough = 0.4;
		if (vObj.x > 0.29 * vDim.x) {
			float h = Rnd(ivec2(0, 5), seed, 95u);
			sf.base = h < 0.3 ? vec3(0.5) : h < 0.5 ? vec3(0.32, 0.03, 0.025) : h < 0.7 ? vec3(0.03, 0.07, 0.22) : h < 0.85 ? vec3(0.05) : vec3(0.36, 0.22, 0.03);
			sf.refl = 0.2;
			if (0.472 * vDim.x - vObj.x < 0.04 && y < 0.36 * vDim.z) sf.base = vec3(0.10);
		} else {
			float fine = 1.0 - smoothstep(0.03, 0.12, px);
			sf.base *= 1.0 - 0.25 * fine * smoothstep(0.46, 0.49, abs(fract(vObj.x / 1.2) - 0.5));
			if (y < 0.33 * vDim.z) sf.base *= 0.4;
		}
	} else if (kind == 14) { // a sign: its frame, bars that stand for a name
		sf.rough = 0.4;
		float t = (y - 0.66 * vDim.z) / max(0.34 * vDim.z, 0.1), x = vObj.x / max(vDim.x, 0.1) + 0.5;
		if (abs(vObj.z) > 0.5 * vDim.y - 0.01) {
			vec3 ink = dot(col, vec3(0.33)) > 0.4 ? vec3(0.35, 0.03, 0.03) : vec3(0.62);
			float w = floor(x * 9.0), row = t > 0.45 ? step(abs(t - 0.66), 0.13) : step(abs(t - 0.27), 0.05);
			if (x > 0.12 && x < 0.88 && Rnd(ivec2(int(w), t > 0.45 ? 1 : 2), seed, 96u) < 0.8) sf.base = mix(col, ink, row * step(0.12, fract(x * 9.0)));
			if (min(min(x, 1.0 - x) * vDim.x, min(t, 1.0 - t) * 0.34 * vDim.z) < 0.07) sf.base = vec3(0.4);
		}
	} else if (kind == 15) sf.rough = 0.95; // (a wooden post)
	else {
		sf.rough = 0.95;
		vec3 q = floor(vObj / 0.11);
		float fine = 1.0 - smoothstep(0.04, 0.2, px);
		sf.base *= 1.0 + fine * (1.1 * Rnd(ivec2(int(q.x) * 31 + int(q.z), int(q.y)), seed, 92u) - 0.55);
	}
}

void main()
{
	// fading out at the end of its range: dithered (interleaved gradient noise)
	if (vFade < 1.0 && fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) >= vFade) discard;
	uint bits = vBits.x;
	uint seed = vBits.y >> 16;
	uint t = vBits.y & 0xffffu;
	vec3 wallTint = vec3(float((t >> 11) & 31u) / 31.0, float((t >> 5) & 63u) / 63.0, float(t & 31u) / 31.0);
	int part = int(vShape.x + 0.5);
	int wallM = int((bits >> 8) & 15u), roofM = int((bits >> 12) & 15u);
	vec3 roofTint = ROOF_TINT[(bits >> 20) & 15u];
	float sunk = vPrm.y;

	// the geometric normal: given (walls, flat parts) or the surface's
	vec3 nO = vObjN;
	vec3 Ng = vNormalView;
	if (dot(nO, nO) < 0.25) {
		nO = normalize(cross(dFdx(vObj), dFdy(vObj)));
		if (nO.y < 0.0) nO = -nO;
		Ng = cross(dFdx(vPosView), dFdy(vPosView));
	}
	Ng = normalize(Ng);
	if (dot(Ng, vPosView) > 0.0) Ng = -Ng;

	// the material, in metres of the building frame
	vec2 uv;
	int m;
	vec3 tint;
	float s = 0.0;
	if (part == P_ROOF_FLAT) {
		uv = vObj.xz, m = M_ROOF_FLAT, tint = vec3(1.0);
		if (draw.specular.x < 0.5) { // (a city's: gravel, membranes light and dark)
			float rt = Rnd(ivec2(0), seed, 71u);
			tint = rt < 0.35 ? vec3(0.42, 0.42, 0.43) : rt < 0.75 ? vec3(0.72, 0.70, 0.66) : vec3(1.05);
		}
	} else if (part == P_ROAD) {
		uv = vObj.xz, m = 3, tint = vec3(1.0); // (concrete)
	} else if (part == P_ROOF) { // along the eaves and down the slope
		vec2 dn = nO.xz;
		float l = length(dn);
		if (l < 0.05) uv = vObj.xz;
		else {
			dn /= l;
			uv = vec2(dot(vObj.xz, vec2(-dn.y, dn.x)), dot(vObj.xz, dn) / max(nO.y, 0.15));
		}
		m = roofM, tint = roofTint;
	} else if (part == P_CURVED) { // a cylinder's wall: about it, up from the ground
		s = atan(vObj.z, vObj.x) * 0.25 * (vDim.x + vDim.y);
		uv = vec2(s, vObj.y - sunk), m = wallM, tint = wallTint;
	} else { // walls: along the side, up from the ground
		s = abs(nO.x) > abs(nO.z) ? vObj.z * sign(nO.x) : -vObj.x * sign(nO.z);
		uv = vec2(s, vObj.y - sunk), m = wallM, tint = wallTint;
	}
	// (a base's regolith cover, deco 2: the roof the soil's colour (the wall tint), the walls' panels white)
	if ((bits >> 28) == 2u) {
		if (part == P_ROOF) tint = wallTint;
		else if (m == M_PANEL) tint = vec3(0.9);
	}
	vec2 tuv = uv / TILE[m];
	vec4 alb = texture(kit, vec3(tuv, float(2 * m)));
	vec4 nr = texture(kit, vec3(tuv, float(2 * m + 1)));
	Surf sf;
	sf.base = pow(alb.rgb, vec3(2.2)) * tint;
	sf.rough = nr.b;
	sf.metal = 0.0;
	sf.refl = 0.0;
	sf.emis = vec3(0.0);
	vec3 nt;
	nt.xy = nr.xy * 2.0 - 1.0;
	nt.z = sqrt(max(0.0, 1.0 - dot(nt.xy, nt.xy)));
	sf.N = normalize(CotangentFrame(Ng, vPosView, tuv) * nt);
	if (!all(equal(sf.N, sf.N))) sf.N = Ng;

	// a flat roof's plant: air handlers and hatches standing on it, with the
	// shade beside them, streaks where water stood
	if (part == P_ROOF_FLAT && draw.specular.x < 0.5) {
		float px = max(length(fwidth(vObj.xz)), 1e-3), near = 1.0 - smoothstep(0.4, 1.6, px);
		vec2 half_ = 0.5 * vDim.xy;
		if (near > 0.0) {
			vec2 q = vObj.xz / 5.5;
			ivec2 c = ivec2(floor(q));
			vec2 lo = (fract(q) - 0.5) * 5.5, hs = vec2(0.6) + vec2(1.3, 0.9) * vec2(Rnd(c, seed, 73u), Rnd(c, seed, 74u));
			vec2 at = (vec2(c) + 0.5) * 5.5;
			if (Rnd(c, seed, 72u) < 0.22 && all(lessThan(abs(at) + hs + 1.2, half_))) {
				vec2 e = abs(lo) - hs, es = abs(lo - vec2(0.8, 0.5)) - hs;
				float box = 1.0 - smoothstep(-0.5 * px, 0.5 * px, max(e.x, e.y));
				float shade = (1.0 - smoothstep(-0.5 * px - 0.2, 0.5 * px + 0.2, max(es.x, es.y))) * (1.0 - box);
				float fan = smoothstep(0.42, 0.42 + px, length(vec2(abs(lo.x) - 0.45 * hs.x, lo.y)));
				sf.base = mix(sf.base * (1.0 - 0.6 * shade * near), vec3(0.42, 0.43, 0.43) * mix(0.35, 1.0, fan), box * near);
			}
		}
		vec2 ed = half_ - abs(vObj.xz);
		sf.base *= 1.0 - 0.3 * (1.0 - smoothstep(0.2, 1.6, min(ed.x, ed.y)));
	}

	if (part == P_TRIM) sf.base = mix(sf.base, vec3(0.55, 0.54, 0.52), 0.7);
	else if (part == P_POST) sf.base = (bits >> 28) == 6u ? vec3(0.025) : vec3(0.12, 0.125, 0.125), sf.rough = (bits >> 28) == 6u ? 0.95 : 0.5; // (a car's wheel, a street lamp's post)
	else if (part == P_ROAD) Deck(sf, Ng, bits, seed);
	else if (part == P_PAINT) Paint(sf, Ng, wallTint, int((bits >> 16) & 15u), s, vObj.y - sunk, seed);
	else if (part == P_GLASS) sf.base = vec3(0.02, 0.022, 0.024), sf.N = Ng, sf.rough = 0.08, sf.refl = 0.6;
	else if (part == P_SOFFIT) sf.base *= 0.45;
	else if (part == P_FACADE) Facade(sf, Ng, nO, s, vObj.y - sunk, bits, seed, false);
	else if (part == P_CURVED) Facade(sf, Ng, nO, s, vObj.y - sunk, bits, seed, true);

	Material mat;
	mat.N = sf.N;
	mat.metal = sf.metal;
	mat.rough = clamp(sf.rough, 0.04, 1.0);
	bool own = draw.specular.x > 0.5; // (a base's: near the ship, the probe's surroundings are its own)
	mat.reflectivity = own ? sf.refl : 0.0;
	mat.specTint = vec3(1.0);
	mat.reflTint = vec3(1.0);
	vec3 sun;
	bool debug;
	// (on the night side, as the terrain: no skylight, only moon and stars)
	ambientShare = NightShare(vUpView);
	onGround = own;
	vec3 col = SurfaceLight(sf.base, mat, sun, debug);
	if (debug) {
		outColor = vec4(PreExp(col), 1.0);
		return;
	}
	float dist = length(vPosView), far_ = own ? 0.0 : FarFlat(dist, dot(-vPosView, vUpView) / dist);
	vec3 held = vec3(0.0); // (of a town far off, for the meter: frame.glsl FarFlat)
	if (!own) {
		float y = part == P_ROAD ? 0.0 : vObj.y - sunk;
		if (sf.refl > 0.0 && dot(vUpView, frame.sunDir.xyz) > -0.2) { // (later at night nothing to mirror)
			vec3 V = normalize(-vPosView);
			vec3 F0 = mix(vec3(0.04), sf.base, sf.metal);
			col += CityMirror(reflect(-V, sf.N), y, seed) * EnvBRDF(F0, mat.rough, max(dot(sf.N, V), 1e-4)) * (sf.refl * AmbientOcclusion());
		}
		vec3 street = sf.base * StreetLight(Ng, y);
		// a tall tower's crown washed by floodlights, one in three
		float H = vDim.z - sunk, rc = Rnd(ivec2(1), seed, 81u);
		if (H > 70.0 && rc < 0.33 && part != P_ROOF_FLAT) {
			vec3 cc = rc < 0.18 ? vec3(1.0, 0.80, 0.55) : rc < 0.27 ? vec3(0.85, 0.92, 1.0) : rc < 0.30 ? vec3(0.25, 0.45, 1.0) : vec3(1.0, 0.25, 0.15);
			// (some 6 to 14 lx at its foot: under white where the picture is a night's)
			street += sf.base * cc * (mix(0.7e-4, 1.6e-4, Rnd(ivec2(2), seed, 81u)) * smoothstep(0.86, 0.90, y / H) * mix(1.0, 0.2, smoothstep(0.89, 1.0, y / H)) * smoothstep(0.05, -0.03, dot(vUpView, frame.sunDir.xyz)));
		}
		float k = FarShare(LUM_LIT, FAR_LIT, far_);
		col += street * k, held += street * (1.0 - k);
	}
	vec3 emis = sf.emis * HeldShare(LUM_OFFICE);
	float ke = FarShare(LUM_OFFICE * HeldShare(LUM_OFFICE), FAR_WINDOW, far_);
	col += emis * ke, held += emis * (1.0 - ke);
	outColor = vec4(PreExp(AerialPerspective(col)), 1.0 + FarMeter(held)); // (the camera: pre-exposed, M3)
}
