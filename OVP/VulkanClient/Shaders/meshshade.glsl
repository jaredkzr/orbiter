// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Lighting of opaque mesh surfaces (mesh.frag, building.frag): include
// after the Draw push constants, vPosView, envProbe, brdf.glsl and
// material.glsl

// Analytic approximation of the pre-integrated environment BRDF (Karis)
vec3 EnvBRDF (vec3 F0, float rough, float NoV)
{
	const vec4 c0 = vec4 (-1.0, -0.0275, -0.572, 0.022);
	const vec4 c1 = vec4 (1.0, 0.0425, 1.04, -0.04);
	vec4 r = rough * c0 + c1;
	float a004 = min (r.x * r.x, exp2 (-9.28 * NoV)) * r.x + r.y;
	vec2 AB = vec2 (-1.04, 1.04) * a004 + r.zw;
	return F0 * AB.x + AB.y;
}

// Light arriving from direction d (planet frame): the sky of the planet near
// the camera, or its sunlit surface
vec3 Environment (vec3 d)
{
	if (atm.radii.x <= 0.0) return vec3 (0.0);
	vec3 o = atm.camPos.xyz;
	vec2 tg = RaySphereC (o, d, atm.camC.x);
	float tMax = ATM_NONE;
	vec3 col = vec3 (0.0);
	if (tg.x > 0.0 && tg.x <= tg.y) {
		tMax = tg.x;
		col = AtmGround (normalize (o + d * tg.x)) * frame.sunColor.rgb;
	}
	if (atm.misc.x > 0.5) {
		vec3 T;
		vec3 L = Inscatter (d, tMax, T);
		col = col * T + AtmTonemap (L);
	}
	return col;
}

// A cabin's inside in the light of its lamps, all in one pass over them.
struct CabinLight {
	vec3 direct; // on the surface (N; vis: the first four lamps' shadows)
	vec3 bounce; // thrown about by the walls: from all sides, into the shadows too (no cosine, no rays, no cone; as at CLOSE from a lamp that is nearer)
	vec3 facing; // on a surface facing R, without shadows: the walls a reflection meets
	vec3 shine;  // the lamps' highlights (V: towards the eye; F0, rough: the surface's): a lamp is a panel or a strip,
	             // not a point, so its highlight is as wide as it looks from there
};

CabinLight CabinLighting (vec3 posView, vec3 N, vec3 V, vec3 R, vec3 F0, float rough, vec4 vis)
{
	const float SIZE = 0.12; // [m] a lamp's half width
	const float CLOSE = 0.8, SHARE = 0.27; // [m], of the lamps' light
	CabinLight c = CabinLight (vec3 (0.0), vec3 (0.0), vec3 (0.0), vec3 (0.0));
	int n = int (frame.lightCount.x);
	uvec2 mask = n > 0 ? LightMask (posView.z) : uvec2 (0u);
	for (int i = 0; i < n; i++) {
		if ((mask[i >> 5] & (1u << (i & 31))) == 0u) continue;
		LocalLight l = frame.lights[i];
		float v = i < 4 ? vis[i] : 1.0;
		if (l.dir.w > 2.5) { // a star (LocalLighting's)
			if (l.spot.w < -0.5) { // (the glow outside the windows: its cosine is in the rays. A pane, or the ice on it, has no rays of its own and sees all of it: without what makes up for the windows, VObjects.cpp CABIN_GAS_LIGHT)
				c.direct += l.col.rgb * (draw.maps.y > 0.5 ? 1.0 / 25.0 : v);
				continue;
			}
			c.direct += l.col.rgb * v * max (dot (N, l.dir.xyz), 0.0);
			c.facing += l.col.rgb * max (dot (R, l.dir.xyz), 0.0);
			continue;
		}
		if (l.spot.w > -0.5) continue;
		vec3 L = l.pos.xyz - posView;
		float d = length (L);
		if (d > l.pos.w || d < 1e-4) continue;
		L /= d;
		float x = d / l.pos.w;
		x = clamp (1.0 - x * x * x * x, 0.0, 1.0);
		float a = min (1.0 / max (l.att.x + l.att.y * d + l.att.z * d * d, 1e-4), 1.0) * x * x;
		if (d >= CLOSE) c.bounce += l.col.rgb * a;
		else {
			float xc = CLOSE / l.pos.w;
			xc = clamp (1.0 - xc * xc * xc * xc, 0.0, 1.0);
			c.bounce += l.col.rgb * (min (1.0 / max (l.att.x + l.att.y * CLOSE + l.att.z * CLOSE * CLOSE, 1e-4), 1.0) * xc * xc);
		}
		if (l.dir.w > 1.5) a *= smoothstep (l.spot.x, l.att.w, dot (-L, l.dir.xyz));
		if (a <= 0.0) continue;
		float s = l.dir.w < 1.5 ? l.att.w / d : 0.0;
		c.facing += l.col.rgb * a * SphereLightCos (dot (R, L), s);
		a *= v;
		if (a <= 0.0) continue;
		c.direct += l.col.rgb * a * SphereLightCos (dot (N, L), s);
		if (dot (N, L) > 0.0) c.shine += l.col.rgb * a * SpecularBRDF (N, V, L, F0, sqrt (min (rough * rough + 0.5 * SIZE / max (d, SIZE), 1.0)));
	}
	c.bounce *= SHARE;
	c.shine *= PI;
	return c;
}

// share of the skylight (what stands on the ground, on the night side: the terrain's)
float ambientShare = 1.0;
vec3 duskSky = vec3(0.0); // (... and the light of dusk that it has seen from the air: frame.glsl TwilightSky)
float NightShare (vec3 up)
{
	float mu = dot(up, frame.sunDir.xyz);
	if (int(atm.detail.x + 0.5) == 3 && atm.radii.x > 0.0) duskSky = TwilightSky(mu, atm.waterFx.w) * DuskAir(length(atm.camPos.xyz) - atm.radii.x, atm.waterFx.z); // (DETAIL_EARTH)
	return mix(0.15, 1.0, smoothstep(-0.25, 0.0, mu)) * TwilightShare(mu, 0.0);
} // (tile_main.glsl ambNight)
bool onGround = false; // a base's: starlight and moonlight as the terrain takes them

float floorShare = 1.0; // (of the floor of light: none on clear glass, a grey film over the night)

// Light reflected by a surface of albedo base at vPosView: sun (shadows,
// eclipses, extinction), local lights, ambient, planet light, environment
// reflections. sun receives the sunlight reaching it; debug is set (and the
// debug view returned) when the reflections' debug view is on.
vec3 SurfaceLight (vec3 base, Material mat, out vec3 sun, out bool debug)
{
	debug = false;
	vec3 N = mat.N;
	vec3 V = normalize(-vPosView);
	vec3 L = SunDirAt(vPosView); // (relativistic view: the own vessel's sunlight in its frame)
	float NoL = max(dot(N, L), 0.0);
	float NoV = max(dot(N, V), 1e-4);
	float metal = mat.metal, rough = mat.rough, reflectivity = mat.reflectivity;
	vec3 F0 = mix(vec3(0.04 * draw.pbr.w) * mat.specTint, base, metal);
	vec3 reflTint = mat.reflTint;

	// sunlight: eclipses, shadows, and extinction in the atmosphere of the
	// planet near the camera
	bool hasAtm = atm.misc.x > 0.5;
	// ray traced visibility for prepass geometry, else the shadow maps
	bool cabin = (uint(draw.maps.x + 0.5) & MAP_CABIN) != 0u; // (a cabin's inside)
	const float outside = cabin ? CABIN_OPEN : 1.0; // (the share of the surroundings seen)
	// (a cabin's glass, not in the prepass: that of the display close behind it;
	// the shadow maps have no cabin, and the sun shone through its walls)
	bool rtVis = RTLighting() && (draw.maps.y < 0.5 || cabin);
	vec4 rv = rtVis ? RTVisibility() : vec4(1.0);
	vec4 lv = rtVis ? RTLightVisibility() : vec4(1.0);
	sun = SunColorAt(vPosView) * draw.light.rgb * (rtVis ? rv.x : SunShadow(vPosView, N));
	vec3 pPlanet = vec3(0.0), sunAtm = vec3(1.0);
	if (hasAtm) {
		pPlanet = mat3(atm.viewToPlanet) * vPosView + atm.camPos.xyz;
		sunAtm = SurfaceSunlight(pPlanet);
		sun *= sunAtm;
	}

	// diffuse (Orbiter's convention: albedo times N.L) and specular reflection
	// of the sun, local lights, ambient, and reflections of the environment
	vec3 diffuse = base * (1.0 - metal);
	float ao = draw.maps.y > 0.5 ? 1.0 : AmbientOcclusion();
	float aoDirect = mix(1.0, ao, frame.aoParams.z); // contact darkening in direct light too
	// under an overcast: the sky-shaped ambient (C3), dimmer towards the ground below
	vec3 amb = frame.ambient.rgb;
	if (hasAtm && frame.overcast.w > 0.0 && AtmOvercast()) {
		vec3 nP = normalize(pPlanet);
		vec3 upV = normalize(transpose(mat3(atm.viewToPlanet)) * nP);
		float nUp = clamp(dot(N, upV), -1.0, 1.0);
		vec3 rho = clamp(AtmGroundAlbedo(nP), 0.02, 0.6);
		vec3 Eg = frame.overcast.rgb + SunColorAt(vPosView) * draw.light.rgb * sunAtm * max(dot(nP, atm.sunDir.xyz), 0.0);
		// the same deck blend as SurfaceSunlight: above the cloud deck the vessel
		// gets exactly the unshaped ambient (PlanetLight covers the planet's bounce)
		float deckBlend = 1.0 - smoothstep(0.0, atm.overcastPrm.y, max(length(pPlanet) - atm.radii.x, 0.0));
		amb += OvercastAmbientDelta(frame.overcast.rgb, Eg, rho, nUp) * deckBlend;
	}
	// the sun's specular: a large source, GGX alpha widened by about half its tangent
	float roughS = frame.overcast.w > 0.0 ? sqrt(min(rough * rough + 0.5 * frame.overcast.w, 1.0)) : rough;
	// (the stars' and the Milky Way's light: deep space, night)
	amb = (onGround ? amb * ambientShare + SkyAmbient(N) * frame.skyBodyDir.w : (amb + SkyAmbient(N)) * ambientShare) * outside;
	amb += duskSky * outside;
	amb += FloorLight(N, frame.down.w > 0.5 ? -frame.down.xyz : V) * (outside * floorShare * (onGround && frame.down.w > 1.5 ? 2.0 * FloorInAir(dot(-frame.down.xyz, frame.sunDir.xyz)) : 1.0));
	// (a ship by night, where no sunlight gets to it: its dark side was a black hole in the stars)
	if (!onGround && !cabin) {
		// (or with the exposure open for the night: the last red sunlight through the air, seconds into the
		// Earth's shadow, had held it back, and the ship got brighter once more; 0.06: PostFX::Look floorLight)
		float night = smoothstep(11.5, 15.5, log2(0.06 / max(frame.skyBodyLight.w, 1e-9)));
		amb += vec3(3.2, 3.8, 4.7) * (frame.skyBodyLight.w * floorShare * max(night, 1.0 - smoothstep(0.0, 1e-4, dot(SunColorAt(vPosView) * sunAtm, vec3(1.0)))));
	}
	vec3 R = reflect(-V, N);
	R = normalize(mix(R, N, rough * rough)); // rough surfaces: towards the normal
	// (an old cockpit's panes: lit by its lamp they were a white film over the night)
	float lampShare = (uint(draw.maps.x + 0.5) & MAP_OLDCABIN) != 0u && draw.maps.y > 0.5 ? 0.1 : 1.0;
	CabinLight cl;
	if (cabin) cl = CabinLighting(vPosView, N, V, R, F0, rough, lv);
	vec3 col = diffuse * (amb * ao + (sun * NoL + (cabin ? cl.direct : LocalLighting(vPosView, N, lv, false) * lampShare)) * aoDirect);
	if (cabin) col += diffuse * cl.bounce * ao + cl.shine * reflTint * aoDirect;
	vec3 pl = PlanetLight(N); // sunlight reflected by the planet nearby
	if (onGround) { // (the moon's apart: it does not reach round, or a runway under a low moon was brighter than the grass)
		float all = dot(frame.planetLight.rgb, vec3(1.0)), moon = dot(frame.skyBodyLight.rgb, vec3(1.0));
		pl = pl * clamp(1.0 - moon / max(all, 1e-20), 0.0, 1.0) + frame.skyBodyLight.rgb * max(dot(N, frame.skyBodyDir.xyz), 0.0);
	}
	col += diffuse * pl * (rv.z * outside);
	// the picture style's fill light (Cinematic): a share of the sunlight
	// reaching the vessel (none in a planet's shadow), from the camera's
	// side - standing in for the light its sunlit parts throw on the rest,
	// which is not traced; what is in its own shadow keeps its shape. (Under
	// a sun at the horizon less of it: Scene::SetObjectFill)
	if (frame.camera.w > 0.0)
		col += diffuse * SunColorAt(vPosView) * draw.light.rgb * sunAtm * (outside * frame.camera.w * (1.0 + min(draw.emissive.a, 0.0)) * ao * mix(0.35, 1.0, NoV));
	if (sun.r + sun.g + sun.b > 0.0) col += sun * SpecularBRDF(N, V, L, F0, roughS) * PI;
	if (reflectivity > 0.0) {
		float ps = ProbeShare(vPosView);
		vec3 env = ps < 1.0 ? Environment(normalize(mat3(atm.viewToPlanet) * R)) * (1.0 - ps) : vec3(0.0);
		if (ps > 0.0) env += textureLod(envProbe, mat3(frame.viewToGlobal) * R, (cabin ? max (rough, 0.6) : rough) * frame.probe.y).rgb * ps; // (a cabin: blurred, or lamps outside showed in its glass through the walls)
		env *= ao;
		// a cabin mirrors little of the outside, but its own walls: grey, lit
		// by its lamps as a surface facing the reflection's way; the rougher the
		// surface, the more of its wide reflection is walls, not windows
		if (cabin) env = env * (CABIN_MIRROR * (1.0 - rough) * (1.0 - rough)) + CABIN_WALL * (cl.facing + cl.bounce); // (away from the lamps: walls lit by walls)
		// screen-space reflections where they found the reflected surface
		// (prepass geometry only)
		if (draw.maps.y < 0.5 && !cabin) {
			vec4 s = ScreenReflection(vec2(0.0));
			env = env * (1.0 - s.a) + s.rgb;
			if (frame.probe.w > 0.5) { // debug view: reflections, blue where none
				debug = true;
				return s.rgb + vec3(0.0, 0.0, 0.3) * (1.0 - s.a);
			}
		}
		col += env * EnvBRDF(F0, rough, NoV) * reflectivity * reflTint;
	}
	return col;
}

// Aerial perspective of the atmosphere of the planet near the camera
vec3 AerialPerspective (vec3 col)
{
	if (atm.misc.x <= 0.5) return col;
	vec3 T;
	vec3 Lin = Inscatter(normalize(mat3(atm.viewToPlanet) * vPosView), length(vPosView), T);
	return col * T + AtmTonemap(Lin);
}
