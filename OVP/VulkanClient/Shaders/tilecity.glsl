// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The cities on the ground: streets, lamps, night lights (a part of tile_main.glsl)

// Streets of the cities around the camera (CityField): the road map over
// the tangent plane at its centre, a fine level within a coarse one
// irradiance under a street lamp (the sun's: 1)
const float CITY_LAMP_IRR = 0.3;

// The cities' streets on the ground (CityField's road map: r asphalt, g
// pavement, b light of the street lamps, a its share of white LED light);
// returns the lamps' light (irradiance, for the night); cover: where the
// map lies (1; fading out at its edges), where the cities' own lights
// replace the night light texture
vec3 cityEmis = vec3(0.0); // (CityGround: the roof carpet's lit windows)
float cityCarpet = 0.0;     // (CityGround: the roof carpet's share)
float cityFlat = 0.0;       // (CityGround: paved: without the terrain detail's ripples)
float cityBank = 0.0; // (CityWater: the steep bank inside a water's edge: earth, no water)
float cityWaterSd = 128.0, cityWaterW = -1.0; // (CityWater's distance and share, read once; -1: not yet)
float cityHere = 0.0;       // (CityGround: 1 where the city is drawn, 0 beyond its maps)
// The hand-off to the night light texture by the camera's altitude above
// the ground (frame.city[3].w, CityField): the procedural city (roof carpet,
// its lit windows, the streets, their lamps' light) fades out over 3 to 6
// km (CityField FADE_LO, FADE_HI; building.vert has the same numbers), the
// texture takes over (CityHandOff, 0 below 3 km, 1 from 6 km up)
// With the far buildings drawn (CityFar) all of this goes with them, higher up, by
// day; by night as without them
#include "cityreach.glsl"
bool CityFarOn() { return frame.city[1].w > 0.0; }
float CityHandOff()
{
	float t = smoothstep(3000.0, 6000.0, frame.city[3].w);
	return CityFarOn() ? mix(smoothstep(12000.0, 16000.0, frame.city[3].w), t, CITY_DARK) : t;
}
// Under a city's map its waters, and by day its streets and roofs, stay longer
float CityMapStay()
{
	float t = 1.0 - smoothstep(5500.0, 8400.0, frame.city[3].w);
	return CityFarOn() ? mix(1.0 - smoothstep(13000.0, 17000.0, frame.city[3].w), t, CITY_DARK) : t;
}

// ... its waters as long at dusk too: the masks have only pieces of a river
float CityWaterStay()
{
	float up = dot(cross(frame.city[2].xyz, frame.city[1].xyz), frame.sunDir.xyz), t = CityMapStay();
	return CityFarOn() ? mix(t, 1.0 - smoothstep(13000.0, 17000.0, frame.city[3].w), smoothstep(-0.20, -0.11, up)) : t;
}

// The map's centre moves by steps of so many metres (CityField MAP_STEP):
// patterns of this period stay where they are
const float CITY_STEP = 480.0;
float CityNoise (vec2 p, float cell, float z) { return ValueNoise(vec3(p, (z + 0.5) * cell), cell, int(CITY_STEP / cell + 0.5)); }
// ... its mean where the cells are smaller than the pixels (px: a pixel on the ground [m])
float CityNoiseAt (vec2 p, float cell, float z, float px) { return px < 0.8 * cell ? mix(CityNoise(p, cell, z), 0.5, smoothstep(0.5 * cell, 0.8 * cell, px)) : 0.5; }
float CityHash (vec2 q, float cell, int z) // (q: p / cell)
{
	float n = CITY_STEP / cell;
	return Hash(ivec3(ivec2(mod(floor(q) + 0.5, n)), z));
}

// The water of a city's map (OpenStreetMap; CityField GroundMaps): sd the
// distance from it [m] (> 0: land); returns the map's share at this point
// (0: none, or the camera so high that the masks take over)
float CityWater (vec3 posView, out float sd)
{
	sd = cityWaterSd;
	if (cityWaterW >= 0.0) return cityWaterW;
	cityWaterW = 0.0;
	if (frame.city[0].w < 0.5) return 0.0;
	float cityP = CityWaterStay();
	if (cityP <= 0.0) return 0.0;
	vec3 d = posView - frame.city[0].xyz;
	vec2 p = vec2(dot(d, frame.city[1].xyz), dot(d, frame.city[2].xyz)), ud = p * frame.city[3].z + 0.5;
	float ed = max(abs(ud.x - 0.5), abs(ud.y - 0.5));
	if (ed >= 0.5) return 0.0;
	vec4 w = textureLod(cityMap[4], ud, 0.0);
	if (w.a <= 0.0) return 0.0;
	sd = (w.r - 0.5) * 256.0;
	vec2 uf = p * frame.city[3].x + 0.5;
	float ef = max(abs(uf.x - 0.5), abs(uf.y - 0.5));
	if (ef < 0.5) {
		float n = (textureLod(cityMap[3], uf, 0.0).g - 0.5) * 32.0;
		if (abs(n) > 15.0) n = sign(n) * max(abs(sd), 15.0);
		sd = mix(sd, n, smoothstep(0.5, 0.47, ef));
	}
	// (the ground falls to the water just inside its edge: water is level)
	if (sd < 0.0 && sd > -12.0) { // (4 m at most; a gentle slope farther out is a coarse mesh's, water)
		float c = abs(dot(normalize(vNormalView), normalize(cross(frame.city[1].xyz, frame.city[2].xyz))));
		cityBank = max(smoothstep(-5.0, -4.0, sd) * (1.0 - smoothstep(0.93, 0.98, c)), smoothstep(-12.0, -10.0, sd) * (1.0 - smoothstep(0.84, 0.92, c)));
		sd = mix(sd, 1.0, cityBank);
	}
	cityWaterSd = sd;
	cityWaterW = w.a * smoothstep(0.5, 0.47, ed) * cityP;
	return cityWaterW;
}

// How much of a ray from a city's water its bank stops (1: all), by the map: for what the
// screen has not (a wall beyond the picture's edge, or behind another). R: up from the water
vec2 CityBankRay (vec3 posView, vec3 R) // (y: the houses behind it, as a mean)
{
	vec3 d = posView - frame.city[0].xyz;
	vec2 p = vec2(dot(d, frame.city[1].xyz), dot(d, frame.city[2].xyz)), r = vec2(dot(R, frame.city[1].xyz), dot(R, frame.city[2].xyz));
	float h = length(r);
	if (h < 1e-3) return vec2(0.0);
	r /= h;
	float rise = abs(dot(R, normalize(cross(frame.city[1].xyz, frame.city[2].xyz)))) / h, H = frame.city[0].w > 1.5 ? 4.6 : 3.0, t = 0.5; // (quays; banks)
	for (int i = 0; i < 12 && t * rise < 26.0; i++) {
		vec2 q = p + r * t, uf = q * frame.city[3].x + 0.5, ud = q * frame.city[3].z + 0.5;
		if (max(abs(ud.x - 0.5), abs(ud.y - 0.5)) > 0.485) return vec2(0.0);
		float s = max(abs(uf.x - 0.5), abs(uf.y - 0.5)) < 0.49 ? (textureLod(cityMap[3], uf, 0.0).g - 0.5) * 32.0 : 99.0;
		if (abs(s) > 15.0) s = (textureLod(cityMap[4], ud, 0.0).r - 0.5) * 256.0;
		if (s > -0.5) {
			float town = smoothstep(0.15, 0.45, textureLod(cityMap[2], ud + r * (40.0 * frame.city[3].z), 0.0).r);
			return vec2(smoothstep(H, 0.85 * H, t * rise), town * smoothstep(26.0, 12.0, (t + 25.0) * rise));
		}
		t += max(-s, 0.6);
	}
	return vec2(0.0);
}

// The streets near the camera (CityField's fine map: r the distance into the
// asphalt from its edge, g along the street from the nearest junction's edge,
// b half the width and whether an avenue, a along the street up and down
// with a period of 12 m; the ground map's r: how it is marked, its
// pavement's width, CityField FineMap), drawn over base: asphalt with its
// wear and markings, the kerb and gutter, a paved walk; px: a pixel on the
// ground [m]
// The ground of a lot (CityField LotMap: f the fine map, code its kind; hard: the paving's cover)
void CityLot (vec2 p, vec4 f, int code, float hard, float px, float share, inout vec3 base)
{
	float w = clamp(0.5 * px, 0.06, 0.5), on = smoothstep(0.5 - w, 0.5 + w, hard) * share, e = 0.5 * px + 0.01;
	float n1 = CityNoiseAt(p, 3.2, 1.0, px), n2 = CityNoiseAt(p, 16.0, 2.0, px), n3 = CityNoiseAt(p, 0.375, 3.0, px);
	float fine = 1.0 - smoothstep(0.02, 0.12, px), mid = 1.0 - smoothstep(0.15, 0.8, px);
	vec3 c;
	if (code == 12) { // gravel, tracks in it, weeds
		c = vec3(0.205, 0.188, 0.162) * (0.68 + 0.30 * n2 + 0.22 * n1 + 0.22 * n3 * fine);
		c = mix(c, vec3(0.075, 0.085, 0.035), 0.55 * smoothstep(0.62, 0.85, CityNoise(p, 9.6, 71.0) * 0.6 + 0.4 * n1));
	} else if (code == 11 || code == 13) { // slabs: a yard's of 6 m, a plaza's of 1.2 m
		float cell = code == 11 ? 6.0 : 1.2;
		vec2 q = f.ba * 6.0 / cell, j = abs(fract(q + (code == 11 ? 0.0 : 0.5)) - 0.5) * cell;
		float tone = CityHash(p / 6.0, 6.0, 72);
		c = (code == 11 ? vec3(0.170, 0.164, 0.154) : vec3(0.178, 0.170, 0.158)) * (0.72 + 0.22 * n2 + 0.16 * n1 + 0.10 * n3 * fine + 0.10 * tone);
		float jw = code == 11 ? 0.03 : 0.012;
		c *= 1.0 - 0.45 * smoothstep(jw + e, jw - e, min(j.x, j.y)) * min(1.0, 2.0 * jw / px) * (code == 11 ? 1.0 : fine);
		if (code == 11) c *= 1.0 - 0.45 * mid * smoothstep(0.66, 0.9, CityNoise(p, 4.8, 73.0)); // (oil, rust)
	} else { // asphalt: greyer than a street's, patches, sealed cracks; the bays' lines, oil within them
		c = vec3(0.092, 0.091, 0.089) * (0.74 + 0.30 * n2 + 0.16 * n1 + 0.10 * n3 * fine);
		vec2 pl = abs(fract(p / 9.6) - 0.5) * 9.6 - vec2(1.2, 0.9) - 2.4 * vec2(CityHash(p / 9.6, 9.6, 74), CityHash(p / 9.6, 9.6, 75));
		if (CityHash(p / 9.6, 9.6, 76) < 0.22) c *= 1.0 - 0.28 * mid * (1.0 - smoothstep(-e, e, max(pl.x, pl.y)));
		float cr = abs(CityNoise(p, 4.8, 77.0) - 0.5);
		c *= 1.0 - 0.40 * fine * smoothstep(0.012, 0.004, cr);
		if (code >= 14) {
			float half_ = code == 14 ? 5.2 : 2.6, v = (f.b - 0.5) * 16.0, u = abs(abs(f.a - 0.5) - 0.25) * 5.3; // [m] (from a line; two bays = the range)
			float in_ = smoothstep(0.4, 0.6, f.g) * smoothstep(half_ + e, half_ - e, abs(v)), l = 0.055;
			float line = smoothstep(l + e, l - e, u);
			if (code == 14) line = max(line, smoothstep(l + e, l - e, abs(v)));
			float wear = 0.45 + 0.45 * n1;
			float bay = code == 14 ? abs(abs(v) - 2.6) : abs(v);
			c *= 1.0 - 0.30 * mid * in_ * exp(-bay * bay * 0.8) * smoothstep(0.35, 1.2, u); // (oil)
			c = mix(c, vec3(0.60, 0.59, 0.56), line * in_ * wear * min(1.0, 2.0 * l / px));
		}
	}
	base = mix(base, c, 0.96 * on);
	// (kerbs round the islands)
	if (code == 10 || code >= 13) base = mix(base, vec3(0.27, 0.262, 0.25), 0.8 * share * mid * smoothstep(0.16, 0.24, hard) * smoothstep(0.52, 0.44, hard));
}

vec4 cityNear = vec4(0.0); // (CityGround: the ground map here)

// How far the middle of the street is: the map's distances have a crease there that a texel's
// four corners cut off; their signs are found again (a plane of slope 1 through them).
// same: 0 where the corners belong to streets of other kinds or widths
float CityMiddle (vec2 uf, float hw, float c0, out float same)
{
	ivec2 sz = textureSize(cityMap[0], 0);
	vec2 t = uf * vec2(sz) - 0.5, q = fract(t);
	ivec2 i = ivec2(floor(t));
	vec4 a = texelFetch(cityMap[0], i, 0), b = texelFetch(cityMap[0], i + ivec2(1, 0), 0), c = texelFetch(cityMap[0], i + ivec2(0, 1), 0), d = texelFetch(cityMap[0], i + 1, 0);
	same = max(max(abs(a.b - b.b), abs(a.b - c.b)), abs(a.b - d.b)) < 0.002 ? 1.0 : 0.0;
	if (same < 0.5) return c0;
	vec4 v = hw - (vec4(a.r, b.r, c.r, d.r) * 16.0 - 4.0);
	vec2 v2 = hw - (vec2(texelFetch(cityMap[0], i + ivec2(2, 0), 0).r, texelFetch(cityMap[0], i + ivec2(0, 2), 0).r) * 16.0 - 4.0); // (the next ones: which way it runs)
	float best = 0.7, m = c0;
	for (int k = 0; k < 8; k++) {
		vec4 w = v * vec4(1.0, (k & 1) != 0 ? -1.0 : 1.0, (k & 2) != 0 ? -1.0 : 1.0, (k & 4) != 0 ? -1.0 : 1.0);
		vec2 g = 0.5 * vec2(w.y - w.x + w.w - w.z, w.z - w.x + w.w - w.y);
		float r = abs(w.x + w.w - w.y - w.z) + abs(length(g) - 1.0) + 0.5 * (abs(abs(2.0 * w.y - w.x) - v2.x) + abs(abs(2.0 * w.z - w.x) - v2.y));
		if (r < best) best = r, m = abs(mix(mix(w.x, w.y, q.x), mix(w.z, w.w, q.x), q.y));
	}
	return m;
}

// a street's pavement's width [m] by its code (0: none; the lots' codes have none)
float CityWalk (int code)
{
	if ((code & 15) >= 10) return 0.0;
	int w = (code >> 4) & 7;
	return w == 7 ? (code >= 128 ? 3.3 : 2.1) : float(w) * 0.6; // (7: paved on to the houses)
}

void CityStreets (vec2 p, vec2 uf, float px, float share, inout vec3 base)
{
	vec4 f = texture(cityMap[0], uf);
	if (f.r <= 0.0) {
		int c = int(texelFetch(cityMap[3], ivec2(uf * vec2(textureSize(cityMap[3], 0))), 0).r * 255.0 + 0.5);
		if (px < 2.0) { // (where two kinds of ground meet: by what most of the texels about are, their steps cut off)
			vec2 sz = vec2(textureSize(cityMap[3], 0)), q = fract(uf * sz - 0.5);
			ivec4 g = ivec4(textureGather(cityMap[3], (floor(uf * sz - 0.5) + 1.0) / sz, 0) * 255.0 + 0.5); // (01, 11, 10, 00)
			if (g.x != g.y || g.y != g.z || g.z != g.w) {
				vec4 k4 = vec4((1.0 - q.x) * q.y, q.x * q.y, q.x * (1.0 - q.y), (1.0 - q.x) * (1.0 - q.y));
				float best = 0.0;
				for (int i = 0; i < 4; i++) {
					float w = dot(k4, vec4(equal(g, ivec4(g[i]))));
					if (w > best && (g[i] == 0 || (g[i] & 15) >= 10)) best = w, c = g[i];
				}
			}
		}
		if (c >= 26) { // (on a city's core: its slabs, the lot over them)
			vec2 q = mod(p + 0.5 / frame.city[3].x, 12.0) / 6.0;
			CityLot(p, vec4(0.0, 0.0, min(q, 2.0 - q)), 13, 1.0, px, share, base);
			CityLot(p, f, c & 15, f.g, px, share, base);
		} else if (c >= 10 && c < 16) CityLot(p, f, c, cityNear.a, px, share, base);
		return;
	}
	cityFlat = max(cityFlat, share * smoothstep(0.0, 0.15, f.r));
	ivec2 it = ivec2(uf * vec2(textureSize(cityMap[0], 0)));
	float b = texelFetch(cityMap[0], it, 0).b;
	int code = int(texelFetch(cityMap[3], it, 0).r * 255.0 + 0.5), kind = code & 15;
	bool avenue = b >= 0.5, us = code >= 128;
	int under = kind >= 10 ? code : 0;
	if (f.r < 0.25 && px < 2.0) { // (beside a lot: it lies under the pavement's edge, which is the street's, not the texels')
		vec2 sz = vec2(textureSize(cityMap[3], 0));
		ivec4 g = ivec4(textureGather(cityMap[3], (floor(uf * sz - 0.5) + 1.0) / sz, 0) * 255.0 + 0.5);
		int st = 0;
		for (int i = 0; i < 4; i++) if ((g[i] & 15) >= 10) under = under == 0 ? g[i] : under; else if (g[i] != 0) st = g[i];
		if (kind >= 10 && st != 0) code = st, kind = st & 15, us = st >= 128;
	}
	float hw = fract(b * 2.0) * 16.0, walk = kind == 0 ? (b == 0.0 ? 0.0 : avenue ? 4.0 : 2.5) : CityWalk(code);
	bool lot = kind >= 10;
	if (under != 0 || (((code >> 4) & 7) == 7 && f.r < 0.25)) { // (a lot's texel beside a street's, or a city's core: slabs on from the pavement's edge)
		vec2 q = mod(p + 0.5 / frame.city[3].x, 12.0) / 6.0; // (its pattern: the maps between the texels are a street's half way)
		// (a car park ends where its cover does, not at the texels)
		CityLot(p, vec4(0.0, 0.0, min(q, 2.0 - q)), under == 0 || under >= 16 ? 13 : under >= 14 ? 10 : under, under == 0 || under >= 16 ? 1.0 : cityNear.a, px, share, base);
		if (lot) return;
	} else if (!lot && f.r < 0.25 && cityNear.a > 0.42 && cityNear.b < 0.16) { // (... and goes on under the pavement's edge)
		vec2 q = mod(p + 0.5 / frame.city[3].x, 12.0) / 6.0;
		CityLot(p, vec4(0.0, 0.0, min(q, 2.0 - q)), 10, cityNear.a, px, share, base);
	}
	float d = f.r * 16.0 - 4.0, along = f.g * 32.0, tri = f.a * 6.0, e = 0.5 * px + 0.01;
	float fine = 1.0 - smoothstep(0.02, 0.12, px), mid = 1.0 - smoothstep(0.15, 0.8, px);
	float n1 = CityNoiseAt(p, 3.2, 1.0, px), n2 = CityNoiseAt(p, 16.0, 2.0, px), n3 = CityNoiseAt(p, 0.375, 3.0, px);
	float road = smoothstep(-e, e, d);
	if (kind == 6) { // rails: ballast, sleepers
		float c = max(hw - d, 0.0), slp = abs(fract(tri / 0.6) - 0.5) * 0.6;
		vec3 bal = vec3(0.150, 0.135, 0.120) * (0.7 + 0.35 * n1 + 0.25 * n3);
		bal = mix(bal, vec3(0.20, 0.19, 0.175), 0.8 * mid * smoothstep(1.30 + e, 1.30 - e, c) * smoothstep(0.13 + e, 0.13 - e, slp));
		float w = 0.035, r = smoothstep(w + e, w - e, abs(c - 0.75)) * min(1.0, 2.0 * w / px);
		base = mix(base, mix(bal, vec3(0.34, 0.33, 0.32), r), road * share);
		return;
	}
	float tram = 0.0;
	if (kind == 7) { // (a tram's rails in the street: r counted from their middle)
		float c = 12.0 - d, w = 0.03;
		tram = (smoothstep(w + e, w - e, abs(c - 0.72)) + 0.6 * smoothstep(w + e, w - e, abs(c - 0.66))) * min(1.0, 2.0 * w / px);
		d = 4.0, road = 1.0;
	}
	if (d < 0.0 && walk > 0.0 && kind != 0 && px < 1.0) { // (between streets with walks of different widths: from one to the other, not texel by texel)
		vec2 sz = vec2(textureSize(cityMap[3], 0)), q = fract(uf * sz - 0.5);
		vec4 g = textureGather(cityMap[3], (floor(uf * sz - 0.5) + 1.0) / sz, 0) * 255.0 + 0.5; // (01, 11, 10, 00)
		ivec4 cs = ivec4(g);
		vec4 w4 = vec4(CityWalk(cs.x), CityWalk(cs.y), CityWalk(cs.z), CityWalk(cs.w)), has = vec4(notEqual(w4, vec4(0.0)));
		vec4 k4 = vec4((1.0 - q.x) * q.y, q.x * q.y, q.x * (1.0 - q.y), (1.0 - q.x) * (1.0 - q.y)) * has;
		walk = dot(k4, w4) / max(dot(k4, vec4(1.0)), 1e-3);
	}
	float pave = smoothstep(-e, e, d + walk) * (1.0 - road) * (walk > 0.0 ? 1.0 : 0.0);
	vec3 turf = mix(vec3(0.060, 0.078, 0.028), vec3(0.092, 0.094, 0.040), n2) * (0.7 + 0.35 * n1 + 0.25 * n3 * fine);
	if (pave > 0.0 || kind == 8) {
		// the walk: slabs with joints, a granite kerb
		vec3 slab = vec3(0.205, 0.198, 0.187) * (0.86 + 0.2 * n1 + 0.12 * n2);
		vec2 q = vec2(tri, -d) / vec2(us ? 1.5 : 0.6, us ? 1.6 : 0.5);
		vec2 jt = abs(fract(q) - 0.5);
		slab *= 1.0 + (0.18 * Hash(ivec3(floor(q), int(mod(floor(p.x / 12.0), 40.0)))) - 0.09) * fine;
		slab *= 1.0 - 0.45 * fine * smoothstep(0.5 - 0.02 - px, 0.5 - 0.01, max(jt.x, jt.y));
		if (kind == 8) base = mix(base, slab, max(road, pave) * share); // (paved from side to side)
		else {
			// (an American street's verge: grass between the kerb and the walk, but for the drives)
			float verge = 0.0;
			if (us && kind >= 1 && kind <= 4 && walk > 2.9) {
				verge = smoothstep(1.5 - walk - e, 1.5 - walk + e, d) * smoothstep(-0.30 + e, -0.30 - e, d) * smoothstep(0.35, 0.6, cityNear.b) * smoothstep(2.0, 2.0 + e, along);
			}
			slab = mix(slab, turf, verge);
			float kerb = smoothstep(-0.30 - e, -0.30 + e, d) * mid;
			slab = mix(slab, vec3(0.275, 0.268, 0.257) * (0.9 + 0.2 * n3), kerb);
			base = mix(base, slab, pave * share);
		}
	}
	if (kind == 8 || road <= 0.0) return;
	// asphalt: coarse grain, patches, the wheels' tracks polished lighter, oil
	// between them, a dark gutter by the kerb
	float c = hw - d, same = 1.0; // (from the middle)
	if (px < 0.6 && road > 0.0 && kind != 7) c = CityMiddle(uf, hw, c, same);
	vec3 asph = vec3(0.078, 0.077, 0.076) * (0.90 + 0.10 * n2 + 0.10 * n1) * (0.97 + 0.06 * n3);
	float gr = 1.0 - smoothstep(0.004, 0.03, px);
	if (gr > 0.0) asph *= 1.0 + gr * 0.5 * (CityNoise(p, 0.025, 34.0) - 0.5); // (its stones)
	if (us) asph *= mix(vec3(1.0), vec3(2.0, 1.95, 1.85), kind == 5 || kind == 1 ? 0.8 : 0.35); // (concrete: motorways, suburbs)
	// the lanes: their number, the lines between them (from the middle [m])
	float m = kind == 3 || kind == 5 ? max(floor(2.0 * hw / 3.4), 1.0) : max(floor(hw / 3.2), 1.0);
	float lane = kind == 0 ? (avenue ? 3.3 : max(hw - 2.2, 2.6)) : kind == 3 || kind == 5 ? 2.0 * hw / m : kind == 4 ? hw / m : max(hw - 2.0, 2.6); // (parked cars' strip beside a street's lanes)
	float ph = c / lane + ((kind == 3 || kind == 5) && mod(m, 2.0) > 0.5 ? 0.5 : 0.0);
	float lc = abs(fract(ph) - 0.5) * lane; // (0: the middle of a lane)
	asph *= 1.0 + mid * (0.22 * exp(-(lc - 0.8) * (lc - 0.8) * 9.0) - 0.15 * exp(-lc * lc * 7.0));
	vec2 pl = abs(fract(p / 4.8) - 0.5) * 4.8 - vec2(0.5, 0.4) - 1.2 * vec2(CityHash(p / 4.8, 4.8, 21), CityHash(p / 4.8, 4.8, 22));
	if (CityHash(p / 4.8, 4.8, 23) < 0.18) asph *= 1.0 - (us ? 0.13 : 0.3) * mid * (1.0 - smoothstep(-e, e, max(pl.x, pl.y))); // (repairs)
	asph *= 1.0 - 0.45 * mid * exp(-max(d, 0.0) * 5.0);
	// markings (worn): crossings and stop lines at the junctions, lanes between
	float mark = 0.0, yellow = 0.0;
	bool lines = kind != 9 && kind != 7 && !(kind == 1 && us);
	if (lines && d > 0.0 && px < 0.6) {
		if (kind != 5) {
			float zebra = smoothstep(1.0 - e, 1.0 + e, along) * smoothstep(4.0 + e, 4.0 - e, along);
			float bar = smoothstep(0.25 + e, 0.25 - e, abs(fract(c) - 0.5)) * smoothstep(0.3, 0.5, d);
			mark = zebra * mix(bar, 0.5, smoothstep(0.25, 0.6, px));
			mark = max(mark, smoothstep(0.2 + e, 0.2 - e, abs(along - 5.4)) * smoothstep(0.2, 0.3, d));
		}
		float open = kind == 5 ? 1.0 : smoothstep(6.5, 7.0, along), w = 0.07;
		float dash = smoothstep(3.0 - e, 3.0 + e, tri), line = 0.0;
		float lb = (0.5 - abs(fract(ph) - 0.5)) * lane; // (from the nearest line between lanes)
		if (kind == 0) line = avenue ? max(smoothstep(w + e, w - e, abs(c - 0.15)), smoothstep(w + e, w - e, abs(c - 3.3)) * dash) : smoothstep(w + e, w - e, c) * dash;
		else if (kind == 2) line = us ? smoothstep(w + e, w - e, abs(c - 0.13)) : smoothstep(w + e, w - e, c) * dash;
		else if (kind == 3 || kind == 5) line = c < (0.5 * m - 0.5) * lane ? smoothstep(w + e, w - e, lb) * dash : 0.0;
		else if (kind == 4) line = c < 0.5 * lane ? smoothstep(w + e, w - e, abs(c - 0.15)) : d > 0.5 * lane ? smoothstep(w + e, w - e, lb) * dash : 0.0;
		if (kind == 5) line = max(line, smoothstep(w + e, w - e, abs(d - 0.45)));
		line *= open * min(1.0, w * 2.0 / px);
		if (us && (kind == 2 || kind == 4) && c < 0.5) yellow = step(mark, line);
		mark = max(mark, line);
		mark *= same * (0.45 + 0.5 * n1) * mix(1.0, 0.55 + 0.6 * n3, fine);
	}
	asph = mix(asph, mix(vec3(0.62, 0.61, 0.58), vec3(0.58, 0.40, 0.07), yellow), clamp(mark, 0.0, 1.0));
	asph = mix(asph, vec3(0.36, 0.35, 0.34), clamp(tram, 0.0, 1.0));
	if (us && kind == 4 && hw > 9.0) { // (a median: grass within a kerb, up to the turning lanes)
		float end = smoothstep(16.0, 16.0 + e, along + (c - 0.9) * 1.2);
		asph = mix(asph, vec3(0.38, 0.37, 0.355), end * smoothstep(1.70 + e, 1.70 - e, c));
		asph = mix(asph, turf, end * smoothstep(1.50 + e, 1.50 - e, c));
	}
	base = mix(base, asph, road * share);
}

vec3 CityGround (vec3 posView, inout vec3 base, out float cover)
{
	cover = 0.0;
	if (frame.city[0].w < 0.5) return vec3(0.0);
	float cityP = 1.0 - CityHandOff(), stay = CityMapStay(); // (the procedural city's share)
	if (stay <= 0.0) return vec3(0.0);
	vec3 d = posView - frame.city[0].xyz;
	vec2 p = vec2(dot(d, frame.city[1].xyz), dot(d, frame.city[2].xyz));
	float sunUp = dot(cross(frame.city[2].xyz, frame.city[1].xyz), frame.sunDir.xyz);
	bool dark = sunUp < 0.1; // (north x east: up; tile_main shows cityEmis below 0.05)
	float dist = length(posView), px = max(length(dFdx(p)), length(dFdy(p)));
	vec2 ud = p * frame.city[3].z + 0.5;
	float ed = max(abs(ud.x - 0.5), abs(ud.y - 0.5));
	if (ed >= 0.5) return vec3(0.0);
	vec4 gw = texture(cityMap[4], ud);
	cityP = mix(cityP, max(cityP, stay), gw.a * smoothstep(0.1, 0.2, sunUp));
	if (cityP <= 0.0) return vec3(0.0);
	vec4 far = texture(cityMap[2], ud);
	float built = smoothstep(0.10, 0.30, far.r) * smoothstep(0.5, 0.45, ed) * cityP;
	vec2 uc = p * frame.city[3].y + 0.5;
	float ec = max(abs(uc.x - 0.5), abs(uc.y - 0.5));
	vec4 m = vec4(0.0);
	float fade = 0.0;
	if (ec < 0.5) {
		m = texture(cityMap[1], vec2(uc.x, min(uc.y * 0.5, 0.4998)));
		fade = smoothstep(0.5, 0.4, ec) * cityP;
		cover = fade;
	}
	// Beyond the small buildings (building.glsl BuildingReach, 2.9 to 4.8 km, or as
	// they go with the camera's altitude): their roofs flat on the ground
	// (the coarse map's second half), beyond that map as many of the mean
	// colour, so that the city drawn in three dimensions continues; lit
	// windows at night (cityEmis)
	// (with the far buildings: beyond them, or by night as they go with the altitude; wl: where the
	// lights are the ground's own)
	float wl = max(smoothstep(2900.0, 4800.0, dist), smoothstep(2600.0, 4500.0, frame.city[3].w)) * cityP, wc = wl;
	if (CityFarOn()) wc = max(smoothstep(11500.0, 19000.0, dist), CITY_DARK * smoothstep(2600.0, 4500.0, frame.city[3].w)) * cityP;
	// (the lamps drawn, CityField LAMP_FADE to LAMP_RANGE; beyond them the
	// carpet's own points: the night light texture is all but dark this near)
	float lamps = 1.0 - smoothstep(5000.0, 8000.0, dist);
	cityHere = smoothstep(0.5, 0.45, ed) * cityP;
	// (a town's own lights thin out about the camera, the farther where it is built the denser, and hand
	// over to the ground picture's before the map ends: its edge was a straight line of lamps)
	vec2 eye = -vec2(dot(frame.city[0].xyz, frame.city[1].xyz), dot(frame.city[0].xyz, frame.city[2].xyz));
	float rim = 1.0 - smoothstep(6600.0, 11000.0, length(p - eye) + 1600.0 * (0.5 - far.r));
	cityCarpet = wl * built * rim;
	// the ground between the houses: yards and car parks in the dense parts
	float dens = smoothstep(0.25, 0.55, far.r) * smoothstep(0.5, 0.45, ed) * cityP, lit0 = 1.8 * dens; // (courts: their windows' light too)
	// (with a map of the ground: its lawns and paving; nothing on its water)
	vec2 uf = p * frame.city[3].x + 0.5;
	float ef = max(abs(uf.x - 0.5), abs(uf.y - 0.5));
	float near = ef < 0.5 ? smoothstep(0.5, 0.42, ef) : 0.0;
	float mapped = gw.a * smoothstep(0.5, 0.47, ed) * cityP, green = 0.0, hard = 0.0, dry = 1.0;
	if (mapped > 0.0) {
		green = gw.g, hard = gw.b;
		if (near > 0.0) {
			vec4 g1 = texture(cityMap[3], uf);
			cityNear = g1;
			green = mix(green, g1.b, near), hard = mix(hard, g1.a, near);
		}
		dry = mix(1.0, smoothstep(-0.5 - px, 0.5 + px, cityWaterSd), mapped);
		dens *= mix(1.0, max(1.0 - green - hard, 0.0), mapped) * dry;
		lit0 = max(lit0, mapped * max(hard, smoothstep(0.05, 0.25, far.r))) * dry * (1.0 - 0.7 * green * mapped); // (courts are lit as the yards)
		lit0 = max(lit0, 0.3 * mapped * dry * smoothstep(0.02, 0.30, far.g)); // (parks, wild ground: some of the glow of a town about them; g: twice the mean)
	}
	// (from afar the photograph's own town), near by its paving: slabs with
	// joints, stains, courses of setts between
	float away = smoothstep(3500.0, 8000.0, dist);
	vec3 yard = vec3(0.172, 0.164, 0.152);
	if (dens > 0.0) yard *= 0.8 + 0.4 * CityNoiseAt(p, 24.0, 4.0, px);
	float town = smoothstep(0.80, 0.88, dens); // (not on a suburb's lawns)
	if (px < 0.4 && town > 0.0) {
		float fine = 1.0 - smoothstep(0.03, 0.18, px), mid = 1.0 - smoothstep(0.1, 0.4, px);
		vec2 bay = abs(fract(p / 6.0) - 0.5) * 6.0; // (3: a course's middle)
		float course = smoothstep(2.8 - px, 2.8 + px, max(bay.x, bay.y));
		float cell = course > 0.5 ? 0.12 : 0.6;
		vec2 q = p / cell, j = (0.5 - abs(fract(q) - 0.5)) * cell; // (from the joints [m])
		float tone = CityHash(q, cell, 31), jw = course > 0.5 ? 0.012 : 0.006;
		float joint = 1.0 - smoothstep(jw, jw + 0.004 + px, min(j.x, j.y));
		vec3 pv = yard * mix(1.15, 0.72, course) * (1.0 + 0.22 * (tone - 0.5) * fine);
		pv *= 0.80 + 0.25 * CityNoise(p, 1.6, 32.0) + 0.15 * CityNoise(p, 0.3, 33.0) * fine; // (stains, grit)
		pv *= 1.0 - 0.45 * joint * fine * min(1.0, 2.0 * jw / max(px, 1e-4));
		yard = mix(yard, pv, mid * town);
	}
	base = mix(base, yard, mix(0.7, 0.92, town * (1.0 - smoothstep(0.1, 0.5, px))) * dens * (1.0 - 0.85 * away));
	if (mapped > 0.0) {
		float close = 1.0 - smoothstep(1800.0, 5000.0, dist), k = mapped * dry * close;
		// lawns, a mown tint over the photograph, near with blades and clover
		float fn = 1.0 - smoothstep(0.05, 0.4, px), g2 = fn > 0.0 && k > 0.0 ? CityNoise(p, 0.6, 52.0) : 0.5;
		float bare = 0.0;
		if (frame.city[0].w > 2.5) { // (gardens: a site that was cleared for building when the photograph was taken is near white in it)
			float l = dot(base, vec3(0.3, 0.59, 0.11));
			bare = smoothstep(0.12, 0.28, l);
			base *= mix(1.0, 0.18 / max(l, 0.18), 0.85 * k);
		}
		if (green * k > 0.01) {
			vec3 lawn = mix(vec3(0.060, 0.078, 0.028), vec3(0.092, 0.094, 0.040), px < 8.0 ? CityNoise(p, 8.0, 51.0) : 0.5) * mix(1.0, 0.65 + 0.7 * g2, fn);
			base = mix(base, lawn, mix(0.72, 0.96, bare) * green * k);
		}
		// paving: worn asphalt and concrete, stains
		if (hard * k > 0.01) {
			vec3 pv = mix(vec3(0.115, 0.113, 0.110), vec3(0.22, 0.215, 0.205), CityNoise(p, 48.0, 53.0)) * (0.8 + 0.25 * (px < 6.0 ? CityNoise(p, 6.0, 54.0) : 0.5) + 0.15 * g2 * fn);
			base = mix(base, pv, 0.9 * hard * k);
		}
		if (cityBank > 0.0) base = mix(base, vec3(0.075, 0.074, 0.042) * (0.8 + 0.4 * (px < 3.0 ? CityNoise(p, 3.0, 55.0) : 0.5)), 0.85 * cityBank * k);
		cityFlat = max(cityFlat, hard * k);
	}
	if (wc > 0.0) {
		float block = 0.75 + 0.5 * CityNoise(p, 96.0, 5.0); // (block by block)
		vec4 r = vec4(vec3(1.08, 1.0, 0.92) * (far.b * block), 1.0) * (0.42 * built);
		if (fade > 0.0) r = mix(r, texture(cityMap[1], vec2(uc.x, 0.5 + max(uc.y * 0.5, 0.0002))), fade);
		// (roofs and the walls among them: less colour than the roofs alone;
		// farther out more and more of the photograph)
		r.rgb = mix(r.rgb, dot(r.rgb, vec3(0.3, 0.59, 0.11)) * vec3(1.10, 1.0, 0.88), 0.55);
		if (mapped > 0.0) { // (roof by roof, street by street, where a pixel still shows them)
			float sp = mapped * (1.0 - smoothstep(9.0, 26.0, px)) * (1.0 - fade * m.g);
			if (sp > 0.01) {
				float t1 = CityHash(p / 16.0, 16.0, 61), t2 = CityHash(p / 24.0 + 0.4, 24.0, 62);
				r.rgb *= 1.0 + sp * (1.1 * (t1 * t2 * 2.0) - 0.5);
				r.a = min(1.0, r.a * (1.0 + 0.35 * sp)); // (nothing where nothing is built)
			}
		}
		float far_ = wc * mix(1.0, mix(0.25, 0.6, mapped), smoothstep(mix(5000.0, 9000.0, mapped), mix(11000.0, 18000.0, mapped), dist));
		base = base * (1.0 - r.a * far_) * (1.0 - 0.15 * far_ * built) + r.rgb * far_;
		// (the mean of a town's walls with some of their windows lit and of its
		// lamps, seen from the side: some 1 cd/m^2; near, as single lights)
		if (dark) {
			float lit = CityHash(p / 15.0, 15.0, 9) < 0.10 ? 10.0 : 0.0;
			cityEmis = vec3(1.0, 0.74, 0.44) * (3.0e-5 * mix(lit, 1.0, smoothstep(6.0, 18.0, px)) * (0.4 + 1.2 * CityNoise(p, 160.0, 8.0)) * wc * r.a * rim * mix(0.3, 1.0, lamps));
		}
	}
	if (dark && wl * rim > 0.0) {
		// (beyond the lamps drawn: lights as points 60 m apart, gone where a
		// pixel holds several)
		float pts = (1.0 - lamps) * (1.0 - smoothstep(25.0, 80.0, px));
		if (pts > 0.0) {
			vec2 g = p / 60.0, o = vec2(0.3) + 0.4 * vec2(CityHash(g, 60.0, 41), CityHash(g, 60.0, 42));
			float rad = max(7.0, 0.6 * px), dl = length(fract(g) - o) * 60.0;
			float pt = exp(-dl * dl / (rad * rad)) * 49.0 / (rad * rad) * (0.4 + 1.2 * CityHash(g, 60.0, 43));
			vec3 tint = CityNoise(p, 240.0, 44.0) < 0.5 ? vec3(1.0, 0.62, 0.28) : vec3(1.0, 0.93, 0.82);
			cityEmis += tint * (2.0e-3 * pt * pts * wl * built * smoothstep(0.0, 0.15, rim * 1.15 - CityHash(g, 60.0, 45)));
		}
	}
	cityEmis *= dry; // (no windows on the rivers)
	vec3 glow = vec3(1.0, 0.80, 0.58) * (0.9e-5 * lit0 * mix(0.62, 1.0, far.a) * rim); // (the town's glow, 1.1 lx, a small one's 0.7; at 2 lx pale paving counted as lit by lamps, and the camera opened by a stop: building.frag's)
	if (fade <= 0.0) return glow;
	// (from afar the streets of the coarse road map, metres wider than they
	// are, drew a black grid over the town: their contrast fades with
	// distance, as the narrow streets and their trees average out)
	near *= 1.0 - smoothstep(1600.0, 3200.0, dist);
	float farS = smoothstep(600.0, 3000.0, dist), wide = fade * (1.0 - near);
	base = mix(base, vec3(0.18, 0.172, 0.163), m.g * wide * (1.0 - 0.5 * farS)); // pavement
	base = mix(base, mix(vec3(0.075, 0.075, 0.08), vec3(0.17, 0.165, 0.16), farS), m.r * wide * (1.0 - 0.7 * farS)); // asphalt
	if (near > 0.0) CityStreets(p, uf, px, near * cityP, base);
	// (sodium lamps orange, LEDs white)
	vec3 lamp = mix(vec3(1.0, 0.55, 0.18), vec3(1.0, 0.93, 0.82), m.a);
	return lamp * (CITY_LAMP_IRR * m.b * fade * 7.5e-4) + glow; // (exposure plan M2: street lighting about 20 lx)
}

// The night light texture's lights as points (tile main: magnified, its
// lit texels are blobs): on a grid of cells cell m wide on the ground (gm:
// east, north [m]; jx, jy: their change a pixel), one point in each, lit or
// not by the texture's density there (averaged at mip level lod); muv, mx,
// my: the mask's coordinates and their change a pixel; seed: the grid's own
vec3 NightPoints(vec2 gm, vec2 jx, vec2 jy, vec2 muv, vec2 mx, vec2 my, float cell, float lod, vec2 hm, int seed)
{
	gm /= cell, jx /= cell, jy /= cell;
	float detJ = jx.x * jy.y - jy.x * jx.y;
	if (abs(detJ) < 1e-12) return vec3(0.0);
	// (cell offsets to pixels: the inverse of the screen derivatives, so
	// that the points stay round at a grazing view; the density at the
	// point, so that it is lit or not as a whole)
	mat2 toPx = inverse(mat2(jx, jy)), pxToM = mat2(mx, my);
	float cpx = 1.0 / max(max(length(jx), length(jy)), 1e-6);
	float area = min(cpx * cpx / 2.2, 12.0); // (a cell's pixels over a point's: its light gathered into the point; capped)
	ivec2 c0 = ivec2(floor(gm));
	vec3 pl = vec3(0.0);
	for (int i = -1; i <= 1; i++)
		for (int j = -1; j <= 1; j++) {
			ivec2 c = c0 + ivec2(i, j);
			vec2 o = vec2(c) + 0.15 + 0.7 * vec2(Hash(ivec3(c, seed)), Hash(ivec3(c, seed + 1)));
			vec2 dp = toPx * (o - gm);
			float d2 = dot(dp, dp);
			if (d2 > 30.0) continue;
			vec3 dn = textureLod(maskTex, clamp(muv + pxToM * dp, hm, 1.0 - hm), lod).rgb;
			float dl = max(dn.r, max(dn.g, dn.b));
			float prob = smoothstep(0.02, 0.5, dl);
			if (Hash(ivec3(c, seed + 2)) >= prob) continue;
			// (sodium orange, warm white, white LEDs; some dimmer)
			float k = Hash(ivec3(c, seed + 3));
			vec3 tint = k < 0.45 ? vec3(1.0, 0.62, 0.3) : k < 0.75 ? vec3(1.0, 0.86, 0.66) : vec3(0.86, 0.9, 1.0);
			float L = 3.0 * dl * dl * smoothstep(0.04, 0.25, dl) / max(prob, 0.1);
			pl += tint * (L * area * (0.45 + 0.55 * Hash(ivec3(c, seed + 4)))) * (exp(-d2 * 1.4) + 0.05 * exp(-d2 * 0.15));
		}
	return pl;
}

// The same for a town far off seen flat from the ground, where a pixel covers
// tens of metres across the line of sight and kilometres along it (the grid
// above has cells as wide as they are long: next to no points). Here the
// points stand in rows on the ground, each row searched where the pixel's line
// of sight crosses it. The points have fixed places, one in each cell of a
// fine grid; farther off fewer are drawn, one of each two, four .. cells - of
// those drawn nearer, so that none moves - and each fades in at a distance of
// its own (new ones at every step had the whole town flash as one flew to it).
int FarChild(int n, int l, int row, int seed) { return Hash(ivec3(n, 8 * l + seed, row)) < 0.5 ? 0 : 1; }
int FarCell(int n, int level, int row, int seed) // the fine cell that stands for cell n of a level
{
	for (int l = level; l > 0; l--) n = 2 * n + FarChild(n, l, row, seed);
	return n;
}
float FarFade(float f, float u) { return smoothstep(0.0, 0.25, (1.0 - f) * 1.25 - u); }

// along: the line of sight in gm's coordinates; jx, jy: the ground a pixel;
// share: the light of the texture at 1
vec3 FarRows(vec2 gm, vec2 along, vec2 jx, vec2 jy, vec2 muv, vec2 mx, vec2 my, float cell, float lod, vec2 hm, int seed, float share)
{
	float detJ = jx.x * jy.y - jy.x * jx.y;
	if (abs(detJ) < 1e-6) return vec3(0.0);
	mat2 toPx = inverse(mat2(jx, jy)), pxToM = mat2(mx, my);
	float s = along.x / along.y;
	// (cells 3 to 6 pixels wide, rows 2 to 4 apart)
	vec2 lv = clamp(log2(vec2(6.0 * length(vec2(jx.x - s * jx.y, jy.x - s * jy.y)), 4.0 * length(vec2(jx.y, jy.y))) / cell), 0.0, 14.0);
	ivec2 L = ivec2(floor(lv));
	vec2 f = lv - vec2(L), cs = cell * exp2(vec2(L));
	float room = clamp(cell * cell / abs(detJ), 24.0, 60.0) / 2.24; // (the pixels a point stands for, over its own)
	int r0 = int(floor(gm.y / cs.y));
	vec3 pl = vec3(0.0);
	for (int j = -1; j <= 1; j++) {
		int r = r0 + j, iy = FarCell(r, L.y, 0, seed);
		bool stayY = FarChild(r >> 1, L.y + 1, 0, seed) == (r & 1); // (drawn from the next level on too)
		float y = (float(iy) + 0.15 + 0.7 * Hash(ivec3(iy, 7, seed + 2))) * cell;
		int i0 = int(floor((gm.x + s * (y - gm.y)) / cs.x));
		for (int i = -1; i <= 1; i++) {
			int c = i0 + i, ix = FarCell(c, L.x, iy, seed + 1);
			vec2 o = vec2((float(ix) + 0.15 + 0.7 * Hash(ivec3(ix, iy, seed + 3))) * cell, y);
			vec2 dp = toPx * (o - gm);
			float d2 = dot(dp, dp);
			if (d2 > 5.0) continue;
			float w = stayY ? 1.0 : FarFade(f.y, Hash(ivec3(ix, iy, seed + 4)));
			if (FarChild(c >> 1, L.x + 1, iy, seed + 1) != (c & 1)) w *= FarFade(f.x, Hash(ivec3(ix, iy, seed + 5)));
			if (w <= 0.0) continue;
			vec3 dn = textureLod(maskTex, clamp(muv + pxToM * dp, hm, 1.0 - hm), lod).rgb;
			float dl = max(dn.r, max(dn.g, dn.b));
			float prob = 0.85 * smoothstep(0.02, 0.45, dl);
			w *= clamp((prob - Hash(ivec3(ix, iy, seed + 6))) * 8.0, 0.0, 1.0); // (dark between, at the centre too)
			float k = Hash(ivec3(ix, iy, seed + 7)), b = Hash(ivec3(ix, iy, seed + 8));
			vec3 tint = k < 0.5 ? vec3(1.0, 0.62, 0.3) : k < 0.8 ? vec3(1.0, 0.86, 0.66) : vec3(0.86, 0.9, 1.0);
			float L = share * 3.0 * dl * dl * smoothstep(0.04, 0.25, dl) * room / max(prob, 0.1); // (as the texture, tile_main.glsl)
			b = 0.35 + 0.9 * b * b; // (0.65 on the mean)
			pl += tint * (w * L * b / 0.65 * FarShare(L * b / 0.65, 2.5 * b, 1.0) * exp(-d2 * 1.4));
		}
	}
	return pl;
}

vec3 NightFar(vec2 gm, vec2 along, vec2 jx, vec2 jy, vec2 muv, vec2 mx, vec2 my, float cell, float avg, float texL, vec2 hm, float share)
{
	// (rows across the longer way; where both are as long, some of both)
	float lod = log2(max(avg / max(texL, 1e-3), 1.0)), ax = abs(along.x), ay = abs(along.y), k = smoothstep(-0.1, 0.1, (ax - ay) / max(ax + ay, 1e-6));
	vec3 c = vec3(0.0);
	if (k < 1.0) c += (1.0 - k) * FarRows(gm, along, jx, jy, muv, mx, my, cell, lod, hm, 200, share);
	if (k > 0.0) c += k * FarRows(gm.yx, along.yx, jx.yx, jy.yx, muv, mx, my, cell, lod, hm, 600, share);
	return c;
}
