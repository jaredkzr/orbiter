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
vec3 CityGround (vec3 posView, inout vec3 base, out float cover)
{
	cover = 0.0;
	if (frame.city[0].w < 0.5) return vec3(0.0);
	float cityP = 1.0 - CityHandOff(); // (the procedural city's share)
	if (cityP <= 0.0) return vec3(0.0);
	vec3 d = posView - frame.city[0].xyz;
	vec2 p = vec2(dot(d, frame.city[1].xyz), dot(d, frame.city[2].xyz));
	// Beyond the small buildings (building.vert's fade, 1.3 to 2.3 km): a
	// carpet of roofs where the ground is built up (the far map: the streets'
	// share about), in the blocks between the streets (the road map, where
	// it reaches), so that the city drawn in three dimensions continues
	// flat; lit windows at night (cityEmis)
	vec2 ud = p * frame.city[3].z + 0.5;
	float ed = max(abs(ud.x - 0.5), abs(ud.y - 0.5));
	float wc = ed < 0.5 ? smoothstep(1800.0, 2600.0, length(posView)) * smoothstep(0.5, 0.45, ed) * cityP : 0.0;
	float built = wc > 0.0 ? smoothstep(0.10, 0.30, texture(cityMap[2], ud).r) : 0.0;
	cityCarpet = wc * built;
	vec2 uc = p * frame.city[3].y + 0.5;
	float ec = max(abs(uc.x - 0.5), abs(uc.y - 0.5));
	vec4 m = vec4(0.0);
	float fade = 0.0;
	if (ec < 0.5) {
		m = texture(cityMap[1], uc);
		vec2 uf = p * frame.city[3].x + 0.5;
		float ef = max(abs(uf.x - 0.5), abs(uf.y - 0.5));
		if (ef < 0.5) m = mix(texture(cityMap[0], uf), m, smoothstep(0.4, 0.5, ef));
		fade = smoothstep(0.5, 0.4, ec) * cityP;
		cover = fade;
	}
	float w = wc * built * (1.0 - max(m.r, m.g) * fade);
	if (w > 0.0) {
		vec2 q = p / 14.0;
		ivec2 c = ivec2(floor(q));
		vec2 f = fract(q);
		float h = Hash(ivec3(c, 7));
		vec3 roof = h < 0.35 ? vec3(0.40, 0.39, 0.38) : h < 0.55 ? vec3(0.27, 0.27, 0.29)
			: h < 0.72 ? vec3(0.50, 0.30, 0.22) : h < 0.88 ? vec3(0.36, 0.40, 0.44) : vec3(0.17, 0.25, 0.14);
		roof *= 0.85 + 0.3 * Hash(ivec3(c, 8));
		roof = mix(roof, vec3(0.37, 0.35, 0.33), 0.65 * smoothstep(1800.0, 6000.0, length(posView))); // (far: a town's mean, not a checkerboard)
		float gap = 1.0 - smoothstep(0.0, 0.12, min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y))); // (the buildings' sides, in shade)
		roof *= 1.0 - 0.45 * gap * (1.0 - smoothstep(1000.0, 4000.0, length(posView))); // (far: they average out)
		base = mix(base, roof, 0.85 * w);
		float lit = Hash(ivec3(c, 9)) < 0.35 ? 1.0 : 0.0;
		cityEmis = vec3(1.0, 0.78, 0.5) * (0.04 * lit * w * 0.019); // (exposure plan M2: lit windows averaged about 30 cd/m^2)
	}
	if (fade <= 0.0) return vec3(0.0);
	// (from afar the streets of the coarse road map, metres wider than they
	// are, drew a black grid over the town: their contrast fades with
	// distance, as the narrow streets and their trees average out)
	float far = smoothstep(600.0, 3000.0, length(posView));
	base = mix(base, vec3(0.20, 0.19, 0.18), m.g * fade * (1.0 - 0.5 * far)); // pavement
	base = mix(base, mix(vec3(0.075, 0.075, 0.08), vec3(0.17, 0.165, 0.16), far), m.r * fade * (1.0 - 0.7 * far)); // asphalt
	// (sodium lamps orange, LEDs white)
	vec3 lamp = mix(vec3(1.0, 0.55, 0.18), vec3(0.85, 0.9, 1.0), m.a);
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
