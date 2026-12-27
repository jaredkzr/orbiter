// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The cities by night, for the buildings near (building.frag) and far off
// (cityfar.frag): lit windows and the street lamps' light on the walls
// (needs vPosView, vUpView and frame.glsl)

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
