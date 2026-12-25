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
	vec4 cloudMap;      // volumetric clouds near the camera: coverage map centre (planet frame), half size (w; 0: none)
	vec4 cloudNoise;    //   shape noise offset (xyz), scale (w)
	vec4 cloudShell;    //   shell base and top radius, extinction [1/m], coverage scale
	vec4 detailPrm;     // terrain detail: ridged share, crater cells, crater depth, fresh craters
	vec4 surfPrm;       // x: colour saturation of the surface textures; yzw: diffuse radiance of overcast atmospheres (per unit sun intensity)
	vec4 relBeta;       // relativistic view: the camera's velocity (view space, units of c; 0: at rest)
	vec4 sunTint;       // the light's colour (luminance 1)
	vec4 wavePrm;       // x: slope amplitude per wave (0: no waves), y: g [m/s^2], z: longest wavelength / 60 m, w: reserved
	vec4 waves[WAVE_COUNT]; // planet-frame wave vector k*dir [rad/m] (xyz), phase [rad] (w); longest first
	vec4 waterFx;       // x: water disturbances packed (0..WATERFX_MAX; 0: none, the plain waves); yzw: reserved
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
	vec4 oceanVar;      //   mean-square slope of the layers (x, y)
	vec4 oceanMipVar[2]; //   the long layer's levels 0..5 (as drawn)
	vec4 nearHaze;      // C4 (T4): haze near the ground: scattering at the surface [1/m] (rgb; extinction: about the largest, grey), scale height [m] (w; 0: none)
	vec4 saltFlat[24];  // playa salt flats (pass 2, P1): planet-frame centre direction (xyz), angular radius [rad]; playaPrm.y of them (Config/VK/Playa.cfg)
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
// the volumetric clouds' coverage map and shape noise (Clouds.cpp)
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
	rr = min (rr, atm.radii.y);
	vec2 uv = AtmTransmittanceUv (rr, max (muS, muH + 1e-4), Rg, atm.radii.y);
	return textureLod (atmTransmittance, uv, 0.0).rgb * vis;
}

vec3 SunTransmittance (vec3 p)
{
	float r = length (p);
	return AtmSunTransmittance (p, r, dot (p, atm.sunDir.xyz) / r);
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
	float sa = t0;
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
		vec3 psi = textureLod (atmMultiscat, AtmMultiscatUv (clamp (r, Rg, Rt), muS, Rg, Rt), 0.0).rgb;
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
			glow = col * (6e-8 * atm.misc.w * night);
			// (from above a quarter of it: at the night exposure, EV100 -8, three
			// stops more than photographs from orbit are given, the band
			// had burnt out into a thick lime stripe and its haze had
			// covered the dark Earth)
			glow *= mix (1.0, 0.25, above);
			// seen from below the layers through the air (its transmittance
			// along the path: from the ground the glow is brightest about 10
			// degrees above the horizon, not on it); from above, in front of it
			if (dot (o, o) < AtmSq (Rg + 85e3)) glow *= T;
		}
	}

	// aurora: curtains along the auroral ovals (about 20 degrees from the
	// geomagnetic poles), 100-250 km up, green below and red above, folded
	// and drifting; marched through the shell on the night side
	if (atm.aurora.w > 0.0) {
		float ri = Rg + 100e3, ro = Rg + 250e3;
		vec2 so = RaySphere (o, d, ro);
		float a0 = max (so.x, 0.0), a1 = min (so.y, tMax);
		if (a1 > a0) {
			const int NA = 24;
			float ds = (a1 - a0) / float (NA);
			vec3 sum = vec3 (0.0);
			vec3 pole = atm.aurora.xyz;
			vec3 e1 = normalize (cross (pole, abs (pole.y) < 0.9 ? vec3 (0.0, 1.0, 0.0) : vec3 (1.0, 0.0, 0.0)));
			vec3 e2 = cross (pole, e1);
			float time = atm.water.w > 0.0 ? atm.water.w : 0.0;
			for (int i = 0; i < NA; i++) {
				vec3 p = o + d * (a0 + ds * (float (i) + 0.5));
				float r = length (p);
				if (r < ri) continue;
				vec3 u = p / r;
				float h = r - Rg;
				float night = smoothstep (0.15, -0.1, dot (u, atm.sunDir.xyz));
				if (night <= 0.0) continue;
				// geomagnetic colatitude and longitude (both hemispheres)
				float cl = acos (clamp (abs (dot (u, pole)), 0.0, 1.0));
				float ml = atan (dot (u, e2), dot (u, e1));
				// the oval, its edge folded by slow waves
				float fold = 0.02 * sin (ml * 7.0 + time * 0.05) + 0.012 * sin (ml * 23.0 - time * 0.13);
				float band = exp (-AtmSq ((cl - 0.36 - fold) / 0.012));
				// rays along the curtain
				float rays = 0.4 + 0.6 * pow (0.5 + 0.5 * sin (ml * 180.0 + 3.0 * sin (ml * 11.0 + time * 0.3)), 3.0);
				float green = exp (-AtmSq ((h - 115e3) / 15e3)) + 0.3 * smoothstep (130e3, 110e3, h) * step (110e3, h);
				float red = 0.35 * exp (-AtmSq ((h - 210e3) / 40e3));
				sum += (vec3 (0.15, 1.0, 0.3) * green + vec3 (1.0, 0.15, 0.3) * red) * band * rays * night;
			}
			glow += sum * ds * 3e-7 * atm.aurora.w;
		}
	}

	float mu = dot (d, atm.sunDir.xyz);
	float pR = 3.0 / (16.0 * ATM_PI) * (1.0 + mu * mu);
	vec3 pM = AtmMiePhase (mu);
	vec3 hz = haze ? sumH * atm.nearHaze.rgb * AtmCS (0.6, mu) : vec3 (0.0);
	return atm.radii.w * atm.sunTint.rgb * (sumR * atm.betaR.rgb * pR + sumM * atm.betaM.rgb * pM + hz + sumMS) + glow;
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
	vec2 tc = RaySphere (p, s, atm.cloud.x);
	if (tc.y <= 0.0 || tc.x > tc.y) return 1.0; // above the clouds
	vec3 q = normalize (p + s * tc.y);
	const float PI_ = 3.14159265;
	float lat = asin (clamp (q.y, -1.0, 1.0));
	float lng = atan (q.z, q.x) - atm.cloud.y; // into the rotating cloud frame
	lng = mod (lng + PI_, 2.0 * PI_) - PI_;
	float v = (0.5 * PI_ - lat) / PI_;
	float a = lng < 0.0 ? texture (atmCloud0, vec2 ((lng + PI_) / PI_, v)).a
	                    : texture (atmCloud1, vec2 (lng / PI_, v)).a;
	if (atm.cloudMap.w <= 0.0) return 1.0 - atm.cloud.z * a;

	// near the camera, the volumetric clouds: their density along the sun
	// ray through the shell (as clouds.comp's, without the detail noise)
	float base = atm.cloudShell.x, top = atm.cloudShell.y;
	vec2 tt = RaySphere (p, s, top), tb = RaySphere (p, s, base);
	float t0 = length (p) < base ? max (tb.y, 0.0) : 0.0, t1 = tt.y;
	if (t1 <= t0) return 1.0;
	vec3 C = atm.cloudMap.xyz, up = normalize (C);
	vec3 east = normalize (cross (abs (up.y) < 0.999 ? vec3 (0.0, 1.0, 0.0) : vec3 (1.0, 0.0, 0.0), up));
	vec3 north = cross (up, east);
	const int N = 6;
	float dt = (t1 - t0) / float (N), od = 0.0, edge = 0.0;
	for (int i = 0; i < N; i++) {
		vec3 x = p + s * (t0 + (float (i) + 0.5) * dt);
		vec3 q = x - C;
		vec2 mc = vec2 (dot (q, east), dot (q, north)) / atm.cloudMap.w;
		edge = max (edge, max (abs (mc.x), abs (mc.y)));
		if (edge >= 1.0) break;
		float hf = (length (x) - base) / (top - base);
		float profile = smoothstep (0.0, 0.07, hf) * smoothstep (1.0, 0.3, hf);
		float cov = smoothstep (0.15, 0.85, textureLod (atmCloudMap, mc * 0.5 + 0.5, 0.0).r * atm.cloudShell.w);
		if (cov <= 0.01) continue;
		float shape = textureLod (atmCloudShape, (x + atm.cloudNoise.xyz) * atm.cloudNoise.w, 0.0).r;
		od += clamp ((shape * profile - (1.0 - cov)) / cov, 0.0, 1.0) * dt;
	}
	float vol = 1.0 - exp (-atm.cloudShell.z * od);
	// (the 2D layer towards the map's edge)
	return 1.0 - atm.cloud.z * mix (vol, a, smoothstep (0.8, 1.0, edge));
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
