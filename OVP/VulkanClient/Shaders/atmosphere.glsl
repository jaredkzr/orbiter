// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Atmosphere (Rayleigh, Mie, ozone): single scattering ray-marched along
// the view, with sunlight transmittance and all higher scattering orders
// from precomputed tables (atmlut.glsl). All positions are in the planet
// frame, in metres. The including shader defines ATM_SET, the descriptor
// set of the atmosphere uniform block.

#define WAVE_COUNT 14 // as WAVE_COUNT in Atmosphere.h (keep in sync)
#define WATERFX_MAX 8  // as WaterFx::MAX_GPU in WaterFx.h (keep in sync)
#define WATERFX_VEC4 6 // as WaterFx::VEC4 in WaterFx.h (keep in sync)

layout(set = ATM_SET, binding = 0) uniform Atmosphere {
	mat4 viewToPlanet;  // view space -> planet frame (rotation)
	vec4 camPos;        // camera position, planet frame [m]
	vec4 sunDir;        // unit vector towards the sun, planet frame
	vec4 betaR;         // Rayleigh scattering coefficients [1/m] (rgb), scale height [m] (w)
	vec4 betaM;         // Mie scattering coefficients [1/m] (rgb), scale height [m] (w)
	vec4 radii;         // planet radius, atmosphere radius, Mie asymmetry g, sun intensity
	vec4 camC;          // |camPos|^2 - r^2 for the planet (x) and atmosphere (y) radius
	vec4 misc;          // x: atmosphere present, y: 1/fx, z: 1/fy, w: airglow strength
	vec4 ground;        // planet colour (rgb), w: surface textures present
	vec4 cloud;         // cloud layer radius, rotation angle, shadow depth, w: present
	vec4 water;         // camera relative to the 1 km-snapped origin of surface patterns, w: time [s] (< 0: no waves on this body; the aurora's clock)
	vec4 ozone;         // absorption [1/m] (rgb): ozone layer, or (w = 1) aerosols (dust)
	vec4 detail;        // procedural surface detail: type (0 none, 1 airless, 2 Mars, 3 Earth), strength, range [m]
	vec4 aurora;        // geomagnetic north pole (unit, planet frame), w: aurora strength (0: none)
	vec4 mieLobe;       // aerosols' forward lobe: asymmetry g per colour (rgb), its share (w; 0: none)
	vec4 cloudMap;      // volumetric clouds near the camera: their maps' centre (planet frame), half size (w; 0: none)
	vec4 cloudNoise;    //   shape noise offset (xyz)
	vec4 cloudShell;    //   shell base and top radius, extinction [1/m], the 2D layer's radius as drawn
	vec4 detailPrm;     // terrain detail: ridged share, crater cells, crater depth, fresh craters
	vec4 surfPrm;       // x: colour saturation of the surface textures; yzw: diffuse radiance of overcast atmospheres (per unit sun intensity)
	vec4 relBeta;       // relativistic view: the camera's velocity (view space, units of c; 0: at rest)
	vec4 sunTint;       // the light's colour (luminance 1)
	vec4 wavePrm;       // x: slope amplitude per wave (0: no waves), y: g [m/s^2], z: longest wavelength / 60 m, w: reserved
	vec4 waves[WAVE_COUNT]; // planet-frame wave vector k*dir [rad/m] (xyz), phase [rad] (w); longest first
	vec4 waterFx;       // x: water disturbances packed (0..WATERFX_MAX; 0: none, the plain waves); y: the airglow's line from orbit so many times brighter still; z: the picture style's sunrises and sunsets (CineAir; 0: none); w: ... richer (1), blazing (2)
	vec4 waterFxSrc[WATERFX_MAX * WATERFX_VEC4]; // per source (WaterFx.h, DESIGN 2.4): b+0 centre-cam (xyz) R0 (w); b+1 anchor-cam, Rw; b+2 tangent at the anchor, foam churn; b+3 J, cavity depth, foam, ring slope; b+4 k0, ring front, ring inner edge, chop churn; b+5 ring phases (xyz), ring damping length Lr [m] (w)
	vec4 seaPrm;        // x: mean-square slope below the shortest wave, y: total mean-square slope (0: no sea state), z: U10 [m/s], w: whitecap coverage (G3; 0: none)
	vec4 foamPrm;       // whitecaps (G3): x: crest threshold (slope units), y: sigma of the crest index, z: far-field mean foam, w: mean of the foam lace
	vec4 shorePrm;      // shore foam (G3): x: band width [m] (0: none), y: bore spacing [m], z: bore phase [cycles], w: strength
	vec4 pebShape;      // terrain detail pebbles (B1): size, round, elong, height
	vec4 pebShape2;     //   bevel, tilt, crag, tone
	vec4 pebPrm;        //   albedo factor, grit density, micro floor (a/lambda), Earth gate (0/1)
	vec4 playaPrm;      // playa (B2): x on/off (1: cracks; the weight comes per vertex); y: salt flats listed (saltFlat); zw reserved
	vec4 sitePrm;       // site materials (F3): on (0/1), seed, edge, kpMax
	vec4 siteThr;       //   thresholds: coarse, fine, flat
	vec4 siteCover;     //   shares: coarse, fine, flat
	vec4 siteMat[9];    //   per material (coarse, fine, flat): [3i] tint rgb, amount; [3i+1] abs rgb, grit factor; [3i+2] pebbles, cracks, smoothing, rocks
	vec4 overcastSun;   // C3, under an overcast near the ground: the light from about the sun at normal incidence with the sun at the zenith, per unit sunlight (rgb: s0 * OVERCAST.sky; all 0: none, the beam and the cloud shadow as elsewhere)
	vec4 overcastPrm;   //   x: falloff k towards the horizon, y: the cloud deck's altitude [m] (the blend to the beam), z: tan of the apparent source's angular radius at the ground, w: 0
	vec4 coastPrm;      // shore (F1): x wet sand width [m] (0: none), y shallows tint (1: procedural seas), z mask field range [texels] (0: plain masks: alpha the land share), w sea ice (1: procedural ocean worlds, I1)
	vec4 waveEnv[WAVE_COUNT]; // the waves' crest envelopes (W2, Atmosphere.h WAVE_ENV_*): planet-frame wave vector kp (xyz), phase (w)
	vec4 oceanT1;       // the sea field (W3, OceanFft): t1 (xyz), long patch [m] (w)
	vec4 oceanT2;       //   t2 (xyz), ripple patch [m] (w)
	vec4 oceanD;        //   the camera from the anchor (xyz, planet frame), on (w: 1)
	vec4 oceanVar;      //   mean-square slope of the layers (x, y); z: the sky-view table holds this view's sky (skylut.glsl)
	vec4 oceanMipVar[2]; //   the long layer's levels 0..5 (as drawn)
	vec4 nearHaze;      // C4 (T4): haze near the ground: scattering at the surface [1/m] (rgb; extinction: about the largest, grey), scale height [m] (w; 0: none)
	vec4 saltFlat[24];  // playa salt flats (pass 2, P1): planet-frame centre direction (xyz), angular radius [rad]; playaPrm.y of them (Config/VK/Playa.cfg)
	vec4 polarAlb;      // the ground's colour in place of the photographs' shadows about an airless body's poles (rgb), w: 1 the north, 2 the south, 3 both (0: none)
	vec4 nightPrm;      // the balanced picture by night: x: the air's own dark blue, as a radiance through its depth [scene units] (0: none); y: the share this body's disc in the sky is held back by, negative (0: none; Scene::DiscHeld)
	vec4 lampGlow[4];   // the light a lit base's lamps throw into the air (LampMap.h): each group's place from the camera (planet frame) [m], w: strength [scene units x m] (0: none)
} atm;

// planet surface (western and eastern hemisphere), for reflections
layout(set = ATM_SET, binding = 1) uniform sampler2D atmGround0;
layout(set = ATM_SET, binding = 2) uniform sampler2D atmGround1;
// cloud layer (western and eastern hemisphere), for cloud shadows
layout(set = ATM_SET, binding = 3) uniform sampler2D atmCloud0;
layout(set = ATM_SET, binding = 4) uniform sampler2D atmCloud1;
// precomputed tables
layout(set = ATM_SET, binding = 5) uniform sampler2D atmTransmittance;
layout(set = ATM_SET, binding = 6) uniform sampler2D atmMultiscat;
// the volumetric clouds' shadow map and shape noise (Clouds.cpp)
layout(set = ATM_SET, binding = 7) uniform sampler2D atmCloudMap;
layout(set = ATM_SET, binding = 8) uniform sampler3D atmCloudShape;

#include "atmlut.glsl"


const float ATM_PI = 3.14159265;
const float ATM_NONE = 1e30;

// Intersections of the ray o + t d (|d| = 1) with a sphere around the origin,
// given c = |o|^2 - r^2 (computed accurately by the caller)
// Mie phase function (Cornette-Shanks) at the cosine mu of the scattering
// angle: asymmetry g (atm.radii.z), and for aerosols with a diffraction
// peak a narrower forward lobe per colour (atm.mieLobe)
float AtmCS (float g, float mu)
{
	return 3.0 / (8.0 * ATM_PI) * ((1.0 - g * g) * (1.0 + mu * mu)) /
		((2.0 + g * g) * pow (max (1.0 + g * g - 2.0 * g * mu, 1e-4), 1.5));
}
vec3 AtmMiePhase (float mu)
{
	float p = AtmCS (atm.radii.z, mu);
	if (atm.mieLobe.w <= 0.0) return vec3 (p);
	vec3 lobe = vec3 (AtmCS (atm.mieLobe.r, mu), AtmCS (atm.mieLobe.g, mu), AtmCS (atm.mieLobe.b, mu));
	return mix (vec3 (p), lobe, atm.mieLobe.w);
}

vec2 RaySphereC (vec3 o, vec3 d, float c)
{
	float b = dot (o, d);
	float disc = b * b - c;
	if (disc < 0.0) return vec2 (ATM_NONE, -ATM_NONE);
	float s = sqrt (disc);
	return vec2 (-b - s, -b + s);
}

vec2 RaySphere (vec3 o, vec3 d, float r)
{
	float lo = length (o);
	return RaySphereC (o, d, (lo - r) * (lo + r));
}

// Transmittance of sunlight arriving at p (radius r, sun zenith cosine muS).
// Near the planet's shadow the sun sets gradually (its disc and refraction
// spread the transition over about a degree), so that the shadow cast into
// the air has no hard edge.
vec3 AtmSunTransmittance (vec3 p, float r, float muS)
{
	float Rg = atm.radii.x;
	float rr = max (r, Rg);
	float muH = -sqrt (max (1.0 - (Rg / rr) * (Rg / rr), 0.0)); // horizon
	float vis = smoothstep (-0.01, 0.01, muS - muH);
	if (vis <= 0.0) return vec3 (0.0);
	muS = max (muS, muH + 1e-4);
	if (rr > atm.radii.y) {
		// (above the air: where the light came into it, if it did. With the angle from up here, a ship in orbit went
		// orange and dark with the sun still well above the limb)
		float p2 = rr * rr * (1.0 - muS * muS), Rt = atm.radii.y;
		if (muS >= 0.0 || p2 >= Rt * Rt) return vec3 (vis);
		rr = Rt, muS = -sqrt (max (1.0 - p2 / (Rt * Rt), 0.0));
		muS = max (muS, -sqrt (max (1.0 - (Rg / Rt) * (Rg / Rt), 0.0)) + 1e-4);
	}
	vec2 uv = AtmTransmittanceUv (rr, muS, Rg, atm.radii.y);
	return textureLod (atmTransmittance, uv, 0.0).rgb * vis;
}

// Sunrise and sunset of the Cinematic picture style: a little more than what
// is there, by atm.waterFx.z (Atmosphere::Update: Earth only, with the sun low;
// 0: as it is). The low sun's light on ground, ships and clouds (T: its
// transmittance): warmer, and less lost on its long way. q: a richer evening,
// its last light red, not orange, and still less lost in its haze
vec3 CineSun (vec3 T)
{
	float s = atm.waterFx.z, q = atm.waterFx.w;
	if (s <= 0.0) return T;
	float l = max (dot (T, vec3 (0.2126, 0.7152, 0.0722)), q > 0.0 ? 0.004 : 0.02);
	T.g += min (0.5 * s, 1.0) * max ((q > 0.0 ? mix (0.5, 0.36, min (q, 1.0) * smoothstep (0.25, 0.02, l)) : 0.5) * T.r - T.g, 0.0); // (its last deep red to orange: with the sky's blue it made pink clouds)
	return T * (vec3 (1.0) + s * vec3 (0.05, -0.01, -0.16)) * pow (l, -0.18 * s - 0.06 * min (q, 1.5));
}
// ... and the air's light, its luminance kept. Violet - the last orange
// sunlight mixed with the blue of what is scattered many times, over all the
// land seen from high up - has the missing green filled in; olive and teal
// between the warm band and the blue above it some green taken out; then what
// is warm goes a little warmer, what is cool a little bluer (pale colours
// more than full ones: no neon). q: the pale sky above the band goes warm
// too, dark yellow (olive, brown) away from the Sun goes orange and rose, and
// the blue is muted. mu: the cosine of the angle from the Sun (about it gold
// is left, which the picture's bright end would show salmon)
vec3 CineAir (vec3 L, float mu)
{
	float s = atm.waterFx.z, q = atm.waterFx.w;
	if (s <= 0.0) return L;
	const vec3 LUM = vec3 (0.2126, 0.7152, 0.0722);
	float y = dot (L, LUM), k = min (0.7 * s, 1.0);
	float x = L.r / max (L.b, 1e-20);
	if (q > 0.0) {
		float m = q * smoothstep (0.5, 0.95, x + 0.2 * smoothstep (0.0, -0.7, mu)); // (the rose belt opposite the Sun)
		L.r *= 1.0 + 0.24 * m, L.b *= 1.0 - 0.22 * min (m, 1.5);
		x = L.r / max (L.b, 1e-20);
	}
	if (q > 0.0) L.g = mix (L.g, min (L.g, L.r * mix (mix (1.06, 0.72, smoothstep (0.85, 1.4, x)), 0.38, smoothstep (1.4, 4.0, x)) * (1.0 + 0.55 * smoothstep (0.8, 0.99, mu))), min (0.85 * q, 1.0));
	L.g += k * (mix (1.0, 0.55, smoothstep (0.8, 1.3, x)) * max (min (L.r, L.b) - L.g, 0.0) - max (L.g - 0.5 * (L.r + L.b), 0.0)); // (rose keeps some of it)
	if (x > 1.0) L.b *= 1.0 - min (0.35 * s, 0.8) * (1.0 - 1.0 / x);
	else {
		float f = max (min (0.8 * s, 1.0) - 0.3 * q, 0.0) * x * (1.0 - x);
		L.r *= 1.0 - f, L.g *= 1.0 - 0.45 * f;
		float c = 1.0 - smoothstep (0.8, 1.0, x);
		L.g = max (L.g, mix (L.g, 0.455 * (L.r + L.b), min (q, 1.0) * c));
		L = mix (L, dot (L, LUM) * vec3 (0.97, 0.992, 1.13), min (0.4 * q, 0.6) * c);
	}
	return L * (y / max (dot (L, LUM), 1e-20));
}

vec3 SunTransmittance (vec3 p)
{
	float r = length (p);
	return CineSun (AtmSunTransmittance (p, r, dot (p, atm.sunDir.xyz) / r));
}

float AtmSq (float x) { return x * x; }

// the length of the ray o + d t, t in [0, tMax], inside the sphere of
// radius r (b2: the squared distance of the ray's line from the centre, tc:
// the t of its closest point)
float AtmChord (float b2, float tc, float tMax, float r)
{
	if (b2 >= r * r) return 0.0;
	float h = sqrt (r * r - b2);
	return max (0.0, min (tc + h, tMax) - max (tc - h, 0.0));
}

// an airglow layer, its emission Gaussian in height (centre h0, width sg,
// km; a unit column): the path through it, in metres, by its density (per
// km of the column), over slabs
// of width dh from h0 - 3.5 sg to h0 + 3.5 sg (the chord through each slab,
// the difference of the chords of its two spheres)
float AtmGlowLayer (float b2, float tc, float tMax, float Rg, float h0, float sg, const int n)
{
	float lo = h0 - 3.5 * sg, dh = 7.0 * sg / float (n);
	float c0 = AtmChord (b2, tc, tMax, Rg + lo * 1e3), sum = 0.0, norm = 0.0;
	for (int i = 0; i < n; i++) {
		float c1 = AtmChord (b2, tc, tMax, Rg + (lo + dh * float (i + 1)) * 1e3);
		float x = (lo + dh * (float (i) + 0.5) - h0) / sg;
		float w = exp (-0.5 * x * x);
		sum += w * (c1 - c0);
		norm += w * dh;
		c0 = c1;
	}
	return sum / norm;
}

// The mean transmittance across a step of optical depth x (per colour),
// (1 - e^-x) / x, given e = e^-x: a step's light reaching the start of
// the step, exact for coefficients constant over the step (it tends to 1
// on thin steps and to 1/x on thick ones); the series below 1e-3, free
// of cancellation
vec3 AtmStepShare (vec3 x, vec3 e)
{
	return mix ((1.0 - e) / max (x, vec3 (1e-6)), 1.0 - x * (0.5 - x / 6.0), lessThan (x, vec3 (1e-3)));
}

#include "aurora.glsl"

// Light scattered towards the camera along the view ray d up to distance
// tMax, and the transmittance T of that path
vec3 Inscatter (vec3 d, float tMax, out vec3 T)
{
	T = vec3 (1.0);
	vec3 o = atm.camPos.xyz;
	vec2 ta = RaySphereC (o, d, atm.camC.y);
	if (ta.x > ta.y || ta.y <= 0.0) return vec3 (0.0);
	float t0 = max (ta.x, 0.0), t1 = min (ta.y, tMax);
	if (t1 <= t0) return vec3 (0.0);

	// steps: as many as the path needs, at most 16: each spans at most
	// half the smaller scale height of altitude, and an optical depth of
	// at most 1 at the path's lowest point (each step's contribution is
	// integrated exactly across the step, AtmStepShare, so thick steps
	// saturate instead of going dark; for paths climbing out of the air
	// from the camera the steps are laid out quadratically, below); paths
	// across the air's height (from orbit, the sky) take all 16, paths
	// through the air near the ground (aerial
	// perspective seen from low down, half the terrain's time) a few
	float Rg = atm.radii.x, Rt = atm.radii.y;
	float h0 = length (o + d * t0) - Rg, h1 = length (o + d * t1) - Rg;
	float hLow = min (min (h0, h1), length (o + d * clamp (-dot (o, d), t0, t1)) - Rg);
	vec3 dLow = AtmDensities (hLow, atm.betaR.w, atm.betaM.w);
	vec3 eLow = atm.betaR.rgb * dLow.x + atm.betaM.rgb * (1.1 * dLow.y) + atm.ozone.rgb * (atm.ozone.w > 0.5 ? dLow.y : dLow.z);
	bool haze = atm.nearHaze.w > 0.0;
	if (haze) eLow += vec3 (max (atm.nearHaze.r, max (atm.nearHaze.g, atm.nearHaze.b))) * exp (-max (hLow, 0.0) / atm.nearHaze.w);
	float steps = max ((max (h0, h1) - hLow) / (0.5 * min (atm.betaR.w, atm.betaM.w)), max (eLow.r, max (eLow.g, eLow.b)) * (t1 - t0));
	int N = int (clamp (ceil (steps), 2.0, 16.0));
	// step layout: from inside the air, on paths whose lowest (densest)
	// point is at the camera (the sky above the horizontal), the steps grow
	// as the square of their index, so that the first optical depths along
	// the path, where the light seen comes from, are resolved (the first of
	// 16 steps spans 1/256 of the path); uniform where the lowest point lies
	// ahead (the ground, paths past a tangent point, all paths from outside
	// the air), blended over the first fifth so the sky has no seam
	float len = t1 - t0;
	float fLow = (clamp (-dot (o, d), t0, t1) - t0) / len;
	float pexp = ta.x <= 0.0 ? mix (2.0, 1.0, smoothstep (0.0, 0.2, fLow)) : 1.0;
	float invN = 1.0 / float (N);
	vec3 Tc = vec3 (1.0); // transmittance from the camera to the start of the step
	vec3 sumR = vec3 (0.0), sumM = vec3 (0.0), sumMS = vec3 (0.0), sumH = vec3 (0.0);
	float sa = t0, nMs = float (textureSize (atmMultiscat, 0).x);
	for (int i = 0; i < N; i++) {
		float sb = t0 + len * pow (float (i + 1) * invN, pexp); // (exactly t1 at the last step)
		float ds = sb - sa;
		vec3 p = o + d * (0.5 * (sa + sb));
		sa = sb;
		float r = length (p);
		vec3 dens = AtmDensities (r - Rg, atm.betaR.w, atm.betaM.w) * ds;
		vec3 scat = atm.betaR.rgb * dens.x + atm.betaM.rgb * dens.y;
		vec3 ext = scat + atm.betaM.rgb * 0.1 * dens.y + atm.ozone.rgb * (atm.ozone.w > 0.5 ? dens.y : dens.z);
		// the haze near the ground (C4): scattering, a little absorption
		float dH = haze ? exp (-max (r - Rg, 0.0) / atm.nearHaze.w) * ds : 0.0;
		scat += atm.nearHaze.rgb * dH;
		ext += vec3 (max (atm.nearHaze.r, max (atm.nearHaze.g, atm.nearHaze.b)) * 1.02 * dH); // (grey extinction: scattering + the blue's absorption)
		// the step's light reaching the camera: its source (at the midpoint)
		// times the transmittance integrated across the step, which saturates
		// at the source on optically thick steps (the midpoint rule's
		// e^(-ext/2) ext went to zero there: the dark band above Venus' horizon)
		vec3 Te = exp (-ext);
		vec3 Tv = Tc * AtmStepShare (ext, Te);
		Tc *= Te;
		float muS = dot (p, atm.sunDir.xyz) / r;
		vec3 Ts = AtmSunTransmittance (p, r, muS);
		sumR += Tv * Ts * dens.x;
		sumM += Tv * Ts * dens.y;
		sumH += Tv * Ts * dH;
		// all higher orders, isotropic; under an overcast (Venus, Titan) the
		// diffuse field the table cannot carry through the thick haze
		// (where the sun is up)
		vec3 psi = textureLod (atmMultiscat, AtmMultiscatUv (clamp (r, Rg, Rt), muS, Rg, Rt, nMs), 0.0).rgb;
		psi += atm.surfPrm.yzw * smoothstep (-0.1, 0.15, muS);
		sumMS += Tv * scat * psi;
	}
	T = Tc;

	// airglow (night side only, lost in the sunlit sky): thin emitting
	// layers seen along the limb (AtmGlowLayer, Gaussian in height):
	//   oxygen's green line (557.7 nm), about 95 km, FWHM about 9 km;
	//   below it sodium (589 nm) and OH (its visible red bands), about 88
	//   km: the yellow under the green in photographs;
	//   oxygen's red line (630 nm), about 250 km and over a hundred km
	//   deep, faint (about 60 R against the green's 250 R): a red haze above.
	// Colours as a camera records the lines (its red and blue filters pass
	// some of the green line: photographs show it yellow-green, not the
	// spectral green); the green line's luminance as before (the strength is
	// its column)
	vec3 glow = vec3 (0.0);
	// (the balanced picture's night: the air under the airglow lit by nothing
	// was a hard black band over the horizon, the airglow gone behind it, the
	// ground below as black. By the light of the moon, the stars and the glow
	// itself, scattered in it, it is a dark blue: as the exposure asks, as the
	// floor of light)
	if (atm.nightPrm.x > 0.0) {
		vec3 pn = o + d * clamp (-dot (o, d), t0, t1);
		glow = vec3 (0.55, 0.98, 2.1) * (atm.nightPrm.x * smoothstep (0.02, -0.2, dot (normalize (pn), atm.sunDir.xyz))) * (1.0 - dot (T, vec3 (0.3, 0.4, 0.3)));
	}
	if (atm.misc.w > 0.0) {
		float tc = -dot (o, d);
		vec3 pc = o + d * clamp (tc, 0.0, tMax);
		float night = smoothstep (0.1, -0.15, dot (normalize (pc), atm.sunDir.xyz));
		if (night > 0.0) {
			float b2 = dot (o, o) - AtmSq (dot (o, d)); // squared distance of the ray's line from the centre
			float green = AtmGlowLayer (b2, tc, tMax, Rg, 95.0, 4.0, 14);
			float yellow = AtmGlowLayer (b2, tc, tMax, Rg, 88.0, 3.5, 12);
			float red = AtmGlowLayer (b2, tc, tMax, Rg, 250.0, 45.0, 12);
			const vec3 G = vec3 (0.45, 1.0, 0.3) / 0.8325; // luminance 1
			const vec3 Y = vec3 (1.0, 0.7, 0.2) / 0.7276;
			const vec3 R = vec3 (1.0, 0.12, 0.08) / 0.3042;
			// (the continuum's colour: from orbit, edge-on, yellow-green, as
			// photographs show the band - a camera's green channel takes the
			// green line strongly - not its own warm cream: exposure plan G4,
			// a look chosen over physics; through its depth, from the ground
			// or straight down from orbit, so that the whole with its lines,
			// seen through the air, is near neutral overhead, a little blue:
			// that yellow-green over the whole picture had made the night
			// Earth moss green, the night sky olive)
			const vec3 C1 = vec3 (0.62, 1.0, 0.42) / 0.8773;
			const vec3 C0 = vec3 (0.905, 1.0, 1.46) / 1.0130;
			float above = smoothstep (6e4, 1e5, atm.camPos.w - Rg);
			vec3 C = mix (C0, C1, smoothstep (mix (4e4, 8e3, above), mix (1.2e5, 4e4, above), yellow));
			// (columns against the green's, by luminance: sodium and OH's
			// visible part about 0.2; the red line 60 R at 630 nm's luminous
			// efficiency 0.27, about 0.065; the pseudo-continuum (NO2, O2
			// bands, from about 90 km: the yellow layer's), broad and warm,
			// 2.7: the whole zenith V = 22 mag per square arcsecond seen from
			// the ground (1.7e-4 cd/m^2, Wikipedia "Airglow"), against the
			// green line's 250 R alone 4.9e-5)
			vec3 col = (G * green + Y * yellow * 0.2 + C * yellow * 2.7 + R * red * 0.065) * 0.794;
			// (the old single 10 km shell: 6e-9 per metre of path, its
			// density 0.1 per km)
			vec3 air = glow;
			glow = col * (6e-8 * atm.misc.w * night);
			// (from above a quarter of it: at the night exposure, EV100 -8, three
			// stops more than photographs from orbit are given, the band
			// had burnt out into a thick lime stripe and its haze had
			// covered the dark Earth)
			glow *= mix (1.0, 0.25, above);
			// (the balanced picture, exposed less: the line along the limb, not the haze over the dark Earth)
			glow *= 1.0 + atm.waterFx.y * above * smoothstep (8e3, 4e4, yellow);
			// seen from below the layers through the air (its transmittance
			// along the path: from the ground the glow is brightest about 10
			// degrees above the horizon, not on it); from above, in front of it
			if (dot (o, o) < AtmSq (Rg + 85e3)) glow *= T;
			// (a dark blue night from within the air, not grey-green)
			if (atm.nightPrm.x > 0.0) glow = mix (glow, vec3 (0.62, 0.92, 1.75) * dot (glow, vec3 (0.2126, 0.7152, 0.0722)), 0.75 * (1.0 - smoothstep (Rg + 60e3, Rg + 100e3, length (o))));
			glow += air;
		}
	}

	// aurora: curtains along the auroral ovals, on the night side
	if (atm.aurora.w > 0.0) {
		vec2 so = RaySphere (o, d, Rg + 320e3);
		float a0 = max (so.x, 0.0), a1 = min (so.y, tMax);
		if (dot (o, o) < AtmSq (Rg + 90e3)) a0 = max (a0, RaySphere (o, d, Rg + 90e3).y); // (from below: beyond the air)
		if (a1 > a0) glow += Aurora (o, d, a0, a1, atm.aurora.xyz, atm.sunDir.xyz, Rg, max (atm.water.w, 0.0)) * (4e-3 * atm.aurora.w);
	}

	float mu = dot (d, atm.sunDir.xyz);
	float pR = 3.0 / (16.0 * ATM_PI) * (1.0 + mu * mu);
	vec3 pM = AtmMiePhase (mu) * (1.0 + 0.2 * atm.waterFx.z * AtmSq (smoothstep (0.9, 1.0, mu))) * (1.0 - (0.5 * min (atm.waterFx.w, 1.0) + 0.18 * max (atm.waterFx.w - 1.0, 0.0)) * smoothstep (0.7, 1.0, mu)); // (the glow about a low sun)
	vec3 hz = haze ? sumH * atm.nearHaze.rgb * AtmCS (0.6, mu) : vec3 (0.0);
	return CineAir (atm.radii.w * atm.sunTint.rgb * (sumR * atm.betaR.rgb * pR + sumM * atm.betaM.rgb * pM + hz + sumMS), mu) + glow;
}

// Sunlit planet surface seen from afar, at the unit normal n (planet
// frame): the level-4 surface map (or the planet colour), lit by the sun
vec3 AtmGround (vec3 n)
{
	vec3 alb = atm.ground.rgb;
	if (atm.ground.w > 0.5) {
		float lat = asin (clamp (n.y, -1.0, 1.0)), lng = atan (n.z, n.x);
		float v = (0.5 * ATM_PI - lat) / ATM_PI;
		alb = lng < 0.0 ? texture (atmGround0, vec2 ((lng + ATM_PI) / ATM_PI, v)).rgb
		                : texture (atmGround1, vec2 (lng / ATM_PI, v)).rgb;
	}
	vec3 sunT = atm.misc.x > 0.5 ? SunTransmittance (n * atm.radii.x) : vec3 (1.0);
	return alb * sunT * max (dot (n, atm.sunDir.xyz), 0.0);
}

// Map scattered radiance into displayable range: 1 - e^-L, by its series
// where L is small (in 32 bits 1 - e^-L moves in steps of 6e-8: the night
// sky's light, about 1e-7 scene units under the camera's exposure, came out
// in one or two steps per channel - the airglow a hard-edged neon line)
vec3 AtmTonemap (vec3 L)
{
	return mix (1.0 - exp (-L), L * (1.0 - L * (0.5 - L / 6.0)), lessThan (L, vec3 (1e-2)));
}

// Fraction of sunlight passing the cloud layer above p (planet frame)
float CloudShadow (vec3 p)
{
	if (atm.cloud.w < 0.5) return 1.0;
	vec3 s = atm.sunDir.xyz;
	vec2 tc = RaySphere (p, s, atm.cloudMap.w > 0.0 ? atm.cloudShell.w : atm.cloud.x);
	if (atm.cloudMap.w <= 0.0 && (tc.y <= 0.0 || tc.x > tc.y)) return 1.0; // above the clouds
	vec3 q = normalize (p + s * max (tc.y, 0.0));
	const float PI_ = 3.14159265;
	float lat = asin (clamp (q.y, -1.0, 1.0));
	float lng = atan (q.z, q.x) - atm.cloud.y; // into the rotating cloud frame
	lng = mod (lng + PI_, 2.0 * PI_) - PI_;
	float v = (0.5 * PI_ - lat) / PI_;
	float a = lng < 0.0 ? texture (atmCloud0, vec2 ((lng + PI_) / PI_, v)).a
	                    : texture (atmCloud1, vec2 (lng / PI_, v)).a;
	if (atm.cloudMap.w <= 0.0) return 1.0 - atm.cloud.z * a;

	// near the camera, the volumetric clouds' shadow map (cloudweather.comp):
	// the light passing towards the sun from the shell's base, and the
	// highest cloud on the way
	float base = atm.cloudShell.x, top = atm.cloudShell.y, r = length (p);
	if (r >= top) return 1.0;
	vec2 tb = RaySphere (p, s, base);
	float muP = max (dot (p, s) / r, 0.02);
	vec3 x = p + s * (r < base ? max (tb.y, 0.0) : -(r - base) / muP);
	vec3 C = atm.cloudMap.xyz, up = normalize (C);
	vec3 east = normalize (cross (abs (up.y) < 0.999 ? vec3 (0.0, 1.0, 0.0) : vec3 (1.0, 0.0, 0.0), up));
	vec3 north = cross (up, east);
	vec2 mc = vec2 (dot (x - C, east), dot (x - C, north)) / atm.cloudMap.w;
	float edge = max (abs (mc.x), abs (mc.y));
	vec2 sh = textureLod (atmCloudMap, mc * 0.5 + 0.5, 0.0).rg;
	float vol = 1.0 - sh.r;
	// (within the shell: what is above p of it)
	if (r > base) vol = 1.0 - pow (max (sh.r, 1e-3), clamp (1.0 - (r - base) / (top - base) / max (sh.g, 0.02), 0.0, 1.0));
	// (the 2D layer towards the map's edge, with its own depth; under the
	// volumetric clouds a quarter of the sunlight is left, for the light they
	// diffuse down)
	return 1.0 - mix (max (atm.cloud.z, 0.75) * vol, atm.cloud.z * a, smoothstep (0.8, 1.0, edge));
}

// True on a planet with an overcast sun (C3: a hazy atmosphere whose ground
// light comes from about the sun's direction instead of a clean beam)
bool AtmOvercast ()
{
	return atm.overcastSun.r + atm.overcastSun.g + atm.overcastSun.b > 0.0;
}

// Sunlight reaching a surface or particle at p (planet frame), per unit sun
// colour. Normally the beam through the atmosphere and the cloud layer's
// shadow. Under an overcast (C3), near the ground: the light the haze passes
// on from about the sun's direction, s0 S exp (-k (1/mu - 1)) exp (-h/2H)
// (mu: the sun's elevation sine, h: the altitude, 2H following the ambient's
// density falloff), fading into the beam above the cloud deck
vec3 SurfaceSunlight (vec3 p)
{
	if (!AtmOvercast ()) return SunTransmittance (p) * CloudShadow (p);
	float r = length (p), mu = dot (p, atm.sunDir.xyz) / r;
	float h = max (r - atm.radii.x, 0.0);
	float m = max (mu, 1e-3);
	vec3 ov = atm.overcastSun.rgb * (exp (-atm.overcastPrm.x * (1.0 / m - 1.0) - h / (2.0 * atm.betaM.w)) * smoothstep (0.0, 0.02, mu));
	float c = smoothstep (0.0, atm.overcastPrm.y, h);
	if (c < 1e-3) return ov;
	return mix (ov, SunTransmittance (p) * CloudShadow (p), c);
}

// Mean albedo of the ground about the unit normal n (planet frame): the
// surface map's coarse mip, as AtmGround's lookup
vec3 AtmGroundAlbedo (vec3 n)
{
	vec3 alb = atm.ground.rgb;
	if (atm.ground.w > 0.5) {
		float lat = asin (clamp (n.y, -1.0, 1.0)), lng = atan (n.z, n.x);
		float v = (0.5 * ATM_PI - lat) / ATM_PI;
		alb = lng < 0.0 ? textureLod (atmGround0, vec2 ((lng + ATM_PI) / ATM_PI, v), 2.0).rgb
		                : textureLod (atmGround1, vec2 (lng / ATM_PI, v), 2.0).rgb;
	}
	return alb;
}

// Change to the isotropic ambient for a surface tilted nUp (cosine to the
// local vertical): the sky dome is uniform, Esky (1 + nUp)/2; the ground's
// light from below is rho Eg (1 - nUp)/2; so the result, replacing the
// isotropic Esky, is 0.5 (1 - nUp) (rho Eg - Esky), and 0 for nUp = 1
vec3 OvercastAmbientDelta (vec3 Esky, vec3 Eg, vec3 rho, float nUp)
{
	return 0.5 * (1.0 - nUp) * (rho * Eg - Esky);
}
