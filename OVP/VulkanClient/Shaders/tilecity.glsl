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
// The hand-off to the night light texture by the camera's altitude above
// the ground (frame.city[3].w, CityField): the procedural city (roof carpet,
// its lit windows, the streets, their lamps' light) fades out over 3 to 6
// km (CityField FADE_LO, FADE_HI; building.vert has the same numbers), the
// texture takes over (CityHandOff, 0 below 3 km, 1 from 6 km up)
float CityHandOff()
{
	return smoothstep(3000.0, 6000.0, frame.city[3].w);
}

// The map's centre moves by steps of so many metres (CityField MAP_STEP):
// patterns of this period stay where they are
const float CITY_STEP = 480.0;
float CityNoise (vec2 p, float cell, float z) { return ValueNoise(vec3(p, (z + 0.5) * cell), cell, int(CITY_STEP / cell + 0.5)); }
float CityHash (vec2 q, float cell, int z) // (q: p / cell)
{
	float n = CITY_STEP / cell;
	return Hash(ivec3(ivec2(mod(floor(q) + 0.5, n)), z));
}

// The streets near the camera (CityField's fine map: r the distance into the
// asphalt from its edge, g along the street from the nearest junction's edge,
// b half the width and whether an avenue, a along the street up and down
// with a period of 12 m), drawn over base: asphalt with its wear and
// markings, the kerb and gutter, a paved walk; px: a pixel on the ground [m]
void CityStreets (vec2 p, vec2 uf, float px, float share, inout vec3 base)
{
	vec4 f = texture(cityMap[0], uf);
	if (f.r <= 0.0) return;
	float b = texelFetch(cityMap[0], ivec2(uf * vec2(textureSize(cityMap[0], 0))), 0).b;
	bool avenue = b >= 0.5;
	float hw = fract(b * 2.0) * 16.0, walk = avenue ? 4.0 : 2.5;
	float d = f.r * 16.0 - 4.0, along = f.g * 32.0, tri = f.a * 6.0, e = 0.5 * px + 0.01;
	float road = smoothstep(-e, e, d), pave = smoothstep(-e, e, d + walk) * (1.0 - road);
	float n1 = CityNoise(p, 3.2, 1.0), n2 = CityNoise(p, 16.0, 2.0), n3 = CityNoise(p, 0.375, 3.0);
	float fine = 1.0 - smoothstep(0.02, 0.12, px), mid = 1.0 - smoothstep(0.15, 0.8, px);
	// the walk: slabs with joints, a granite kerb
	vec3 slab = vec3(0.29, 0.28, 0.265) * (0.86 + 0.2 * n1 + 0.12 * n2);
	vec2 q = vec2(tri, -d) / vec2(0.6, 0.5);
	vec2 jt = abs(fract(q) - 0.5);
	slab *= 1.0 + (0.18 * Hash(ivec3(floor(q), int(mod(floor(p.x / 12.0), 40.0)))) - 0.09) * fine;
	slab *= 1.0 - 0.45 * fine * smoothstep(0.5 - 0.02 - px, 0.5 - 0.01, max(jt.x, jt.y));
	float kerb = smoothstep(-0.30 - e, -0.30 + e, d) * mid;
	slab = mix(slab, vec3(0.38, 0.37, 0.355) * (0.9 + 0.2 * n3), kerb);
	// asphalt: coarse grain, patches, the wheels' tracks polished lighter, oil
	// between them, a dark gutter by the kerb
	float c = hw - d; // (from the middle)
	vec3 asph = vec3(0.078, 0.077, 0.076) * (0.75 + 0.35 * n2 + 0.3 * n1) * mix(1.0, 0.7 + 0.6 * n3, fine);
	float lane = avenue ? 3.3 : max(hw - 2.2, 2.6); // (parked cars' strip beside a street's lanes)
	float lc = abs(fract(c / lane) - 0.5) * lane; // (0: the middle of a lane)
	asph *= 1.0 + mid * (0.22 * exp(-(lc - 0.8) * (lc - 0.8) * 9.0) - 0.15 * exp(-lc * lc * 7.0));
	vec2 pl = abs(fract(p / 4.8) - 0.5) * 4.8 - vec2(0.5, 0.4) - 1.2 * vec2(CityHash(p / 4.8, 4.8, 21), CityHash(p / 4.8, 4.8, 22));
	if (CityHash(p / 4.8, 4.8, 23) < 0.18) asph *= 1.0 - 0.3 * mid * (1.0 - smoothstep(-e, e, max(pl.x, pl.y))); // (repairs)
	asph *= 1.0 - 0.45 * mid * exp(-max(d, 0.0) * 5.0);
	// markings (worn): crossings and stop lines at the junctions, lanes between
	float mark = 0.0;
	if (d > 0.0 && px < 0.6) {
		float zebra = smoothstep(1.0 - e, 1.0 + e, along) * smoothstep(4.0 + e, 4.0 - e, along);
		float bar = smoothstep(0.25 + e, 0.25 - e, abs(fract(c) - 0.5)) * smoothstep(0.3, 0.5, d);
		mark = zebra * mix(bar, 0.5, smoothstep(0.25, 0.6, px));
		mark = max(mark, smoothstep(0.2 + e, 0.2 - e, abs(along - 5.4)) * smoothstep(0.2, 0.3, d));
		float open = smoothstep(6.5, 7.0, along), w = 0.07;
		float dash = smoothstep(3.0 - e, 3.0 + e, tri);
		float line = avenue ? max(smoothstep(w + e, w - e, abs(c - 0.15)), smoothstep(w + e, w - e, abs(c - 3.3)) * dash)
			: smoothstep(w + e, w - e, c) * dash;
		mark = max(mark, line * open * min(1.0, w * 2.0 / px));
		mark *= (0.45 + 0.5 * n1) * mix(1.0, 0.55 + 0.6 * n3, fine);
	}
	asph = mix(asph, vec3(0.62, 0.61, 0.58), clamp(mark, 0.0, 1.0));
	base = mix(base, slab, pave * share);
	base = mix(base, asph, road * share);
}

vec3 CityGround (vec3 posView, inout vec3 base, out float cover)
{
	cover = 0.0;
	if (frame.city[0].w < 0.5) return vec3(0.0);
	float cityP = 1.0 - CityHandOff(); // (the procedural city's share)
	if (cityP <= 0.0) return vec3(0.0);
	vec3 d = posView - frame.city[0].xyz;
	vec2 p = vec2(dot(d, frame.city[1].xyz), dot(d, frame.city[2].xyz));
	float dist = length(posView), px = max(length(dFdx(p)), length(dFdy(p)));
	vec2 ud = p * frame.city[3].z + 0.5;
	float ed = max(abs(ud.x - 0.5), abs(ud.y - 0.5));
	if (ed >= 0.5) return vec3(0.0);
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
	// Beyond the small buildings (building.vert's fade, 3.8 to 4.8 km, or as
	// they go with the camera's altitude): their roofs flat on the ground
	// (the coarse map's second half), beyond that map as many of the mean
	// colour, so that the city drawn in three dimensions continues; lit
	// windows at night (cityEmis)
	float wc = max(smoothstep(3600.0, 4800.0, dist), smoothstep(2600.0, 4500.0, frame.city[3].w)) * cityP;
	cityCarpet = wc * built;
	// the ground between the houses: yards and car parks in the dense parts
	float dens = smoothstep(0.25, 0.55, far.r) * smoothstep(0.5, 0.45, ed) * cityP;
	base = mix(base, vec3(0.20, 0.19, 0.175) * (0.8 + 0.4 * CityNoise(p, 24.0, 4.0)), 0.7 * dens);
	if (wc > 0.0) {
		float block = 0.75 + 0.5 * CityNoise(p, 96.0, 5.0); // (block by block)
		vec4 r = vec4(far.gba * block, 1.0) * (0.42 * built);
		if (fade > 0.0) r = mix(r, texture(cityMap[1], vec2(uc.x, 0.5 + max(uc.y * 0.5, 0.0002))), fade);
		base = base * (1.0 - r.a * wc) * (1.0 - 0.25 * wc * built) + r.rgb * wc * 0.8; // (their sides and shadows)
		float lit = CityHash(p / 15.0, 15.0, 9) < 0.35 ? 1.0 : 0.0;
		cityEmis = vec3(1.0, 0.78, 0.5) * (1.5e-3 * mix(lit, 0.35, smoothstep(5.0, 20.0, px)) * wc * r.a);
	}
	if (fade <= 0.0) return vec3(0.0);
	// (from afar the streets of the coarse road map, metres wider than they
	// are, drew a black grid over the town: their contrast fades with
	// distance, as the narrow streets and their trees average out)
	vec2 uf = p * frame.city[3].x + 0.5;
	float ef = max(abs(uf.x - 0.5), abs(uf.y - 0.5));
	float near = ef < 0.5 ? smoothstep(0.5, 0.42, ef) : 0.0;
	float farS = smoothstep(600.0, 3000.0, dist), wide = fade * (1.0 - near);
	base = mix(base, vec3(0.20, 0.19, 0.18), m.g * wide * (1.0 - 0.5 * farS)); // pavement
	base = mix(base, mix(vec3(0.075, 0.075, 0.08), vec3(0.17, 0.165, 0.16), farS), m.r * wide * (1.0 - 0.7 * farS)); // asphalt
	if (near > 0.0) CityStreets(p, uf, px, near * cityP, base);
	// (sodium lamps orange, LEDs white)
	vec3 lamp = mix(vec3(1.0, 0.55, 0.18), vec3(1.0, 0.93, 0.82), m.a);
	return lamp * (CITY_LAMP_IRR * m.b * fade * 5.3e-4); // (exposure plan M2: street lighting about 20 lx)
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
