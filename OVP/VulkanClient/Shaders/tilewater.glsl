// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The terrain tiles' water: disturbances, waves, whitecaps, surf (a part of tile_main.glsl)

#include "shelter.glsl"

// Disturbances of the water (WaterFx.h; atm.waterFx, atm.waterFxSrc): where
// jets blow on it, gear stands in it, something splashed. Each source:
//  - its footprint (R0): the wind's waves pressed flat, a shallow cavity
//  - the wall jet running out from it (to Rw): chop (finer than the pixels:
//    roughness)
//  - rings of waves running out (three wavelengths, deep-water dispersion:
//    the longer ones ahead), spreading and dying out
//  - foam: a ragged patch, lacy within
const float WFX_LRATIO = 0.6;                 // each ring wave's wavelength / the previous one's (WaterFx.cpp)
const vec3 WFX_RING_W = vec3(1.0, 0.7, 0.45); // slope weights of the ring waves
const vec3 FOAM_ALBEDO = vec3(0.60, 0.62, 0.63);

struct WaterFxOut { vec3 g; float flatw; float var; float foam; float chop; };

// p: pixel relative to the camera, Np: up (planet frame); footprint: pixel size on the water [m]
WaterFxOut WaterFxEval (vec3 p, vec3 Np, float footprint)
{
	WaterFxOut o;
	o.g = vec3(0.0); o.flatw = 0.0; o.var = 0.0; o.foam = 0.0; o.chop = 0.0;
	int n = min(int(atm.waterFx.x + 0.5), WATERFX_MAX);
	for (int s = 0; s < n; s++) {
		int b = s * WATERFX_VEC4;
		vec4 v0 = atm.waterFxSrc[b], v1 = atm.waterFxSrc[b + 1], v4 = atm.waterFxSrc[b + 4];
		float R0 = v0.w, Rw = v1.w, k0 = v4.x;
		vec3 rel = p - v0.xyz;
		rel -= Np * dot(rel, Np);
		float r = length(rel);
		float lambda0 = 2.0 * PI / k0;
		if (r > max(1.15 * Rw, v4.y + lambda0)) continue; // (beyond its reach)
		vec4 v2 = atm.waterFxSrc[b + 2], v3 = atm.waterFxSrc[b + 3], v5 = atm.waterFxSrc[b + 5];
		float J = v3.x, depth = v3.y, foamLvl = v3.z, ringA = v3.w;
		vec3 rh = r > 1e-3 ? rel / r : vec3(0.0);
		// the footprint: the wind's waves pressed flat; a cavity h = -depth exp(-(r/R0)^2)
		o.flatw = max(o.flatw, J * (1.0 - smoothstep(0.8 * R0, 1.6 * R0, r)));
		float q = r / R0;
		o.g += rh * (depth * 2.0 * q / R0 * exp(-q * q));
		// rings running out: phase k (r - R0) - omega t (v5: omega t, wrapped)
		if (ringA > 0.0) {
			float Rr = lambda0 / 1.6;        // ring source radius (RING_L0 in WaterFx.cpp)
			float Lr = max(v5.w, 1e-3);      // damping length (CPU)
			float amp = ringA * sqrt(Rr / max(r, Rr)) * exp(-max(r - Rr, 0.0) / Lr);
			float k = k0, cgr = 1.0, ring = 0.0;
			for (int j = 0; j < 3; j++) {
				float lam = 2.0 * PI / k;
				float front = R0 + (v4.y - R0) * cgr; // (group speed ~ sqrt(lambda))
				float env = 1.0 - smoothstep(front - 0.5 * lam, front, r);
				float inner = R0 + v4.z * cgr;
				env *= v4.z > 0.0 ? smoothstep(inner - 0.5 * lam, inner, r) : smoothstep(0.6 * R0, R0, r);
				float aa = 1.0 - smoothstep(2.0, 6.0, footprint * k * (2.0 / PI));
				ring += WFX_RING_W[j] * env * aa * cos(k * (r - R0) - v5[j]);
				k /= WFX_LRATIO;
				cgr *= sqrt(WFX_LRATIO);
			}
			o.g += rh * (amp * ring);
		}
		// chop and foam: noise in the source's own frame (anchored where it was born)
		float Rf = R0 + 0.35 * (Rw - R0);
		float cMax = J * (1.0 - smoothstep(0.35 * Rw, 1.05 * Rw, r - 0.075 * Rw));
		bool doFoam = foamLvl > 0.003 && r < 1.2 * Rf;
		if (cMax > 0.01 || doFoam) {
			vec3 t1 = normalize(v2.xyz - Np * dot(v2.xyz, Np)), t2 = cross(Np, t1);
			vec3 a = p - v1.xyz;
			vec2 uv = vec2(dot(a, t1), dot(a, t2));
			float fch = v2.w; // foam churn, wrapped at 2048
			if (cMax > 0.01) {
				// ragged edge and patchy strength (cat's paws)
				float nR = ValueNoise(vec3(uv + 7.3, fch), 4.0, 512);
				float rr = r + 0.15 * Rw * (nR - 0.5);
				float c = J * (1.0 - smoothstep(0.35 * Rw, 1.05 * Rw, rr));
				c *= mix(0.6, 1.0, smoothstep(0.25, 0.75, ValueNoise(vec3(uv + 3.1, fch), 4.0, 512)));
				o.chop = max(o.chop, c);
				// (octaves finer than the pixels: their slopes go into the roughness)
				float aa1 = 1.0 - smoothstep(0.25, 0.5, footprint / 0.5);
				float aa2 = 1.0 - smoothstep(0.25, 0.5, footprint / 0.2);
				vec2 gr = vec2(0.0);
				if (aa1 > 0.0) gr += 0.06 * aa1 * ValueNoiseD(vec3(uv, v4.w), 0.5, 1024).yz;
				if (aa2 > 0.0) gr += 0.02 * aa2 * ValueNoiseD(vec3(uv, v4.w), 0.2, 1024).yz;
				o.g += c * (t1 * gr.x + t2 * gr.y);
				o.var += c * c * (0.0144 * (1.0 - aa1) + 0.01 * (1.0 - aa2)) + 0.004 * c;
			}
			if (doFoam) {
				// (pass 2, W1) the patch: a churned white core, then foam combed out along the wall jet in
				// radial streaks, its rim a few broad lobes with a fine ragged edge (an isotropic 2 m edge
				// noise drew curly arms: a paint splat seen from above). Thin over the water, not opaque.
				float th = r > 1e-3 ? atan(dot(rel, t2), dot(rel, t1)) * (0.5 / PI) + 0.5 : 0.0; // (0-1 round the source, in its own frame; atan (0, 0) is undefined)
				const int LOBES = 7;
				float lobe = ValueNoise(vec3(th * float(LOBES), 0.5, fch * 0.02), 1.0, LOBES) - 0.5;
				float rag = ValueNoise(vec3(uv, fch), 1.0, 1024) - 0.5;
				float rEdge = r - Rf * (0.24 * lobe + 0.08 * rag);
				float edge = 1.0 - smoothstep(0.55 * Rf, Rf, rEdge);
				float core = 1.0 - smoothstep(0.1 * Rf, 0.38 * Rf, r);
				// streaks: about 1.6 m apart at the rim (an integer count round the source: no seam), 3 m long
				int NS = max(int(2.0 * PI * Rf / 1.6), 8);
				float wS = 2.0 * PI * max(r, 0.2 * Rf) / float(NS);  // streak spacing here [m]
				float aaS = 1.0 - smoothstep(0.3, 0.6, footprint / wS);
				float streak = 0.3;                                  // (their mean when finer than the pixels)
				if (aaS > 0.0) {
					float nS = ValueNoise(vec3(th * float(NS), r / 3.0, fch * 0.02), 1.0, NS);
					streak = mix(0.3, smoothstep(0.55, 0.85, nS), aaS);
				}
				// the fine lace of bubbles on the streaks (as before: warped ridges, isotropic)
				float aaL = 1.0 - smoothstep(0.25, 0.5, footprint / 0.5);
				float l1 = 0.22;
				if (aaL > 0.0) {
					vec2 w = vec2(ValueNoise(vec3(uv, fch), 2.0, 1024), ValueNoise(vec3(uv + 11.7, fch), 2.0, 1024)) - 0.5;
					float n1 = ValueNoise(vec3(uv + w, fch), 0.5, 1024);
					l1 = mix(0.22, smoothstep(0.62, 0.92, 1.0 - abs(2.0 * n1 - 1.0)), aaL);
				}
				float lace = streak * (0.55 + 0.45 * l1) + 0.25 * l1;
				lace *= 1.0 - 0.45 * smoothstep(0.45 * Rf, Rf, r);
				float f = clamp(foamLvl * edge * max(0.9 * core, lace), 0.0, 0.8);
				o.foam = 1.0 - (1.0 - o.foam) * (1.0 - f);
			}
		}
	}
	return o;
}

// The crest envelope (Atmosphere.h WaveEnvelope: keep the same): m and dm/du of wave i at phase u
const float WAVE_ENV_D = 1.0;
const int WAVE_ENV_CELLS = 8;
float WaveEnvHash (uint a, uint c)
{
	uint h = a * 0x9E3779B1u ^ c * 0x85EBCA77u;
	h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
	return float (h & 0xffffu) / 65535.0 * 2.0 - 1.0;
}
vec2 WaveEnvelope (int i, float u)
{
	float t = u * (float (WAVE_ENV_CELLS) / (2.0 * PI));
	float fc = floor (t), f = t - fc;
	int c0 = ((int (fc) % WAVE_ENV_CELLS) + WAVE_ENV_CELLS) % WAVE_ENV_CELLS, c1 = (c0 + 1) % WAVE_ENV_CELLS;
	float v0 = WaveEnvHash (uint (i), uint (c0)), v1 = WaveEnvHash (uint (i), uint (c1));
	float sm = f * f * (3.0 - 2.0 * f), n = v0 + (v1 - v0) * sm;
	const float norm = 1.0 / sqrt (1.0 + WAVE_ENV_D * WAVE_ENV_D * 0.2287);
	return vec2 ((1.0 + WAVE_ENV_D * n) * norm, WAVE_ENV_D * (v1 - v0) * 6.0 * f * (1.0 - f) * (float (WAVE_ENV_CELLS) / (2.0 * PI)) * norm);
}

// Sheltered water (shelter.glsl): the share of the open sea's waves here,
// set for the pixel before its water is shaded. The wind's longer waves go
// as the swell does (the long layer: taken at 12 m), its ripples stay but
// on the smallest ponds, behind their trees
float waterShare = 1.0;
float ShelterLong () { return waterShare >= 1.0 ? 1.0 : exp (-ShelterQ (waterShare) / (0.5236 * 0.5236)); }
float ShelterSurf () { return smoothstep (0.2, 0.55, waterShare); } // (no breakers from waves of a hand's height)
float ShelterRipple () { return mix (0.3, 1.0, smoothstep (0.0, 0.25, waterShare)); }

// Wave normal of water surfaces (view space): a sum of WAVE_COUNT waves
// whose wave vectors and phases the CPU sets (Atmosphere.cpp: anchored to
// the planet, the body's own gravity in their dispersion), longest first.
// Their spectrum follows the wind (SeaState: the longest wavelength, the
// slope per wave, the direction downwind). waveVar out: the mean-square
// slope of the sea (seaPrm.y) that the waves drawn here do not resolve
// (finer than the pixels, beyond the fade, below the shortest wave): the
// glitter's roughness takes it
vec3 WaterNormalWaves (vec3 Nv, vec3 posView, float dist, out float waveVar)
{
	float rip = ShelterRipple (), var0 = atm.seaPrm.y * rip * rip;
	waveVar = var0;
	float slope = atm.wavePrm.x;
	if (slope <= 0.0) return Nv;
	float fade = 1.0 - smoothstep (300.0, 3000.0, dist);
	if (fade <= 0.0) return Nv;
	mat3 v2p = mat3 (atm.viewToPlanet);
	vec3 p = v2p * posView; // relative to the camera (planet frame)
	vec3 Np = v2p * Nv;
	// pixel size on the water [m] (stretched along the view at grazing angles)
	float footprint = dist * 2.0 * atm.misc.z / max (frame.jitter.w, 1.0)
		/ max (abs (dot (normalize (posView), Nv)), 0.05);
	// the sea field (W3; without it, calm water: flat, the sea state's slopes all in the roughness)
	vec3 g = vec3 (0.0);
	float dv = 0.0;
	if (atm.oceanD.w > 0.5) g = OceanSlope (p, footprint, ShelterLong (), rip, dv);
	waveVar = max (var0 - dv * fade * fade, 0.0);
	g -= Np * dot (g, Np); // slope in the tangent plane
	return transpose (v2p) * normalize (Np - g * fade);
}

// With disturbances (WaterFx): the wind's waves pressed flat under them, plus
// their cavity, rings and chop; fxVar (slope variance, into roughness) and
// fxFoam (coverage) out; fl: how much of the wind's sea is left (1: all)
vec3 WaterNormal (vec3 Nv, vec3 posView, float dist, out float fxVar, out float fxFoam, out float waveVar, out float fl)
{
	fxVar = 0.0; fxFoam = 0.0; fl = 1.0;
	if (atm.waterFx.x < 0.5 || dist > 6000.0) return WaterNormalWaves (Nv, posView, dist, waveVar);
	waveVar = atm.seaPrm.y;
	float slope = atm.wavePrm.x;
	float fade = 1.0 - smoothstep (300.0, 3000.0, dist);
	mat3 v2p = mat3 (atm.viewToPlanet);
	vec3 p = v2p * posView;
	vec3 Np = v2p * Nv;
	float footprint = dist * 2.0 * atm.misc.z / max (frame.jitter.w, 1.0)
		/ max (abs (dot (normalize (posView), Nv)), 0.05);
	WaterFxOut fx = WaterFxEval (p, Np, footprint);
	vec3 g = vec3 (0.0);
	fl = (1.0 - 0.85 * fx.flatw) * (1.0 - 0.5 * fx.chop); // the jet presses the wind's sea flat
	float drawn = 0.0; // (the drawn waves' mean-square slope)
	if (slope > 0.0 && fade > 0.0) {
		if (atm.oceanD.w > 0.5) g = OceanSlope (p, footprint, ShelterLong (), ShelterRipple (), drawn); // (the sea field, W3)
		g *= fade * fl;
	}
	waveVar = max (fl * fl * (atm.seaPrm.y * ShelterRipple () * ShelterRipple () - drawn * fade * fade), 0.0);
	g += fx.g;
	g -= Np * dot (g, Np);
	fxVar = fx.var; fxFoam = fx.foam;
	return transpose (v2p) * normalize (Np - g);
}

// Whitecaps and the shoreline foam band (G3).
// Whitecaps: where the crests of the longest CAP_WAVES waves pile up, the crest
// index S = slope sum sin(phi_i) (their downward acceleration over g, linear
// wave theory) exceeds a threshold that the CPU solves for the coverage the
// wind gives (Atmosphere::FoamState, Stramska & Petelski 2003). The active
// crest breaks on the forward face of wave 0. What it leaves behind (the
// residual foam) stays where it was made and fades: the deposit at x is the
// crest index at x when the last two crests of wave 0 passed it
// (phi_i(t - tau) = phi_i + omega_i tau), so at a fixed point it is constant
// between passages and decays exponentially, as foam does on the water.
// Noise is world-anchored (no swimming). Beyond the waves' fade the sea takes
// the CPU's mean foam. The constants are as in Atmosphere.cpp (keep in sync).
#define CAP_WAVES 6
#define CAP_EDGE 3.0
#define CAP_WIDTH 0.35
#define CAP_SPREAD 0.3
#define CAP_TF 0.4
#define CAP_LIFE 2.0
#define SIGMA_RHO 7.28e-5

// ragged edges of the foam patches: octaves 8 / 2 / 0.5 m, each fading to its
// mean by its own footprint/cell. wsum out: the analytic per-pixel change of
// the noise [noise units] (it widens the threshold's edge: anti-aliasing)
float CapEdgeNoise (vec3 pw, float fp, out float wsum)
{
	float a8 = 1.0 - smoothstep (0.25, 0.5, fp / 8.0), a2 = 1.0 - smoothstep (0.25, 0.5, fp / 2.0), a05 = 1.0 - smoothstep (0.25, 0.5, fp / 0.5);
	float n = -0.5;
	wsum = 0.45 * a8 * min (fp / 8.0, 1.0) + 0.35 * a2 * min (fp / 2.0, 1.0) + 0.2 * a05 * min (fp / 0.5, 1.0);
	n += 0.45 * (a8 > 0.0 ? mix (0.5, ValueNoise (pw + vec3 (9.7, 1.9, 4.1), 8.0, 125), a8) : 0.5);
	n += 0.35 * (a2 > 0.0 ? mix (0.5, ValueNoise (pw, 2.0, 500), a2) : 0.5);
	n += 0.2 * (a05 > 0.0 ? mix (0.5, ValueNoise (pw + vec3 (17.1, 3.7, 9.3), 0.5, 2000), a05) : 0.5);
	return n;
}

// filaments of the foam; mean: its average at full resolution. Beyond the
// filaments' resolution a 4 m mottle (mean 1) keeps the patch from being flat
float FoamLace (vec3 pw, float fp, float mean)
{
	float aL = 1.0 - smoothstep (0.25, 0.5, fp / 1.0);
	float aT = 1.0 - smoothstep (0.25, 0.5, fp / 4.0);
	float mot = mean;
	if (aT > 0.0) mot = min (mean * mix (1.0, 0.55 + 0.9 * ValueNoise (pw + vec3 (21.3, 8.1, 3.7), 4.0, 250), aT), 1.0);
	if (aL <= 0.0) return mot;
	vec3 q = pw + (vec3 (ValueNoise (pw, 2.0, 500), ValueNoise (pw + vec3 (11.7, 5.3, 2.9), 2.0, 500),
	                     ValueNoise (pw + vec3 (3.1, 7.9, 13.3), 2.0, 500)) - 0.5);
	float l1 = smoothstep (0.55, 0.9, 1.0 - abs (2.0 * ValueNoise (q, 1.0, 1000) - 1.0));
	float aM = 1.0 - smoothstep (0.25, 0.5, fp / 0.4);
	float l2 = 0.3;
	if (aM > 0.0)
		l2 = mix (0.3, smoothstep (0.55, 0.9, 1.0 - abs (2.0 * ValueNoise (q + vec3 (5.3, 9.1, 2.2), 0.4, 2500) - 1.0)), aM);
	float fil = 1.0 - (1.0 - l1) * (1.0 - 0.7 * l2);
	return mix (mot, 0.25 + 0.75 * fil, aL);
}

// foam coverage of the sea (0..1); capVar out: the breaking crests' extra
// roughness (slope variance). p: planet frame, relative to the camera; pw: world-anchored
float Whitecaps (vec3 p, vec3 pw, float footprint, float fade, out float capVar)
{
	capVar = 0.0;
	if (atm.seaPrm.w <= 0.0) return 0.0;
	float slope = atm.wavePrm.x, th = atm.foamPrm.x, sig = atm.foamPrm.y, fMean = atm.foamPrm.z;
	if (slope <= 0.0 || fade <= 0.0) return fMean;
	float g = atm.wavePrm.y;
	float phi[CAP_WAVES], om[CAP_WAVES], aa[CAP_WAVES], am[CAP_WAVES];
	float S = 0.0, sa2 = 0.0;
	for (int i = 0; i < CAP_WAVES; i++) {
		vec4 w = atm.waves[i], e = atm.waveEnv[i];
		float k = length (w.xyz);
		aa[i] = 1.0 - smoothstep (0.25, 0.5, footprint * k * (2.0 / PI));
		am[i] = aa[i] * WaveEnvelope (i, dot (p, e.xyz) + e.w).x; // (with the crest envelope: as the waves', Atmosphere.cpp FoamState)
		phi[i] = dot (p, w.xyz) + w.w;
		om[i] = sqrt (g * k + SIGMA_RHO * k * k * k);
		S += am[i] * sin (phi[i]);
		sa2 += aa[i] * aa[i];
	}
	float vis = fade * aa[2];
	if (vis <= 0.0) return fMean;
	// (the variance holds as the short waves drop out)
	float rn = slope * sqrt (float (CAP_WAVES) / max (sa2, 1.0));
	S *= rn;
	float T0 = 2.0 * PI / om[0];
	float dphi = mod (phi[0] - 0.5 * PI + PI, 2.0 * PI) - PI;
	float win = smoothstep (-0.15, 0.0, dphi) * (1.0 - smoothstep (0.45, 0.9, dphi));
	// the residual foam of the last two crests
	float tc = mod (0.5 * PI - phi[0], 2.0 * PI) / om[0];
	float E = exp (-CAP_LIFE / CAP_TF);
	float tauN[2], oN[2], SdN[2];
	float bound = win > 0.0 ? S : -1e9;
	for (int n = 0; n < 2; n++) {
		float tau = tc + float (n) * T0;
		tauN[n] = tau;
		oN[n] = max ((exp (-tau / (CAP_TF * T0)) - E) / (1.0 - E), 0.0);
		SdN[n] = 0.0;
		if (oN[n] <= 0.0) continue;
		float Sd = 0.0;
		for (int i = 0; i < CAP_WAVES; i++) Sd += am[i] * sin (phi[i] + om[i] * tau);
		SdN[n] = Sd * rn;
		bound = max (bound, SdN[n] + CAP_SPREAD * sig * tau / T0);
	}
	// nothing reaches the threshold even with the edge noise at its largest
	if (bound + 0.5 * CAP_EDGE * sig < th) return mix (fMean, 0.0, vis);
	float wsum;
	float e = CapEdgeNoise (pw, footprint, wsum) * CAP_EDGE * sig;
	float wE = CAP_WIDTH * sig + CAP_EDGE * sig * wsum;
	// the active crest: on the forward face of wave 0
	float act = 0.0;
	if (win > 0.0) {
		float LA = mix (0.875, mix (0.75, 1.0, ValueNoise (pw + vec3 (5.9, 1.3, 7.7), 1.0, 1000)), 1.0 - smoothstep (0.25, 0.5, footprint));
		float A = mix (0.85, mix (0.7, 1.0, ValueNoise (pw + vec3 (13.3, 6.1, 2.7), 2.5, 400)), 1.0 - smoothstep (0.25, 0.5, footprint / 2.5));
		act = smoothstep (th, th + wE, S + e) * win * LA * A;
	}
	float keep = 1.0 - act;
	float lace = -1.0;
	for (int n = 0; n < 2; n++) {
		if (oN[n] <= 0.0) continue;
		float thn = th - CAP_SPREAD * sig * tauN[n] / T0;
		float r = smoothstep (thn, thn + wE, SdN[n] + e) * oN[n];
		if (r <= 0.0) continue;
		if (lace < 0.0) lace = FoamLace (pw, footprint, atm.foamPrm.w);
		keep *= 1.0 - r * lace;
	}
	capVar = 0.02 * act * vis;
	return mix (fMean, 1.0 - keep, vis);
}

// signed distance from the water's edge [mask texels], positive on land, from the mask's alpha:
// the loader's distance field (ShoreField.h, coastPrm.z texels each side), or without it the alpha's
// own ramp (the land's share: 0.5 at the edge, a texel wide when filtered)
float MaskSd (float a)
{
	return atm.coastPrm.z > 0.0 ? (a - 0.5) * 2.0 * atm.coastPrm.z : a - 0.5;
}

// distance [m] from the water's drawn edge (the mask's 0.5 contour) of a water pixel (-1: unknown,
// too far). texM: the mask's texel [m]. With the distance field (F1) from the filtered alpha;
// without it from the 2 x 2 texels under the pixel (the bilinear ramp solved for the distance)
float ShoreDistance (vec2 muv, float texM)
{
	if (texM <= 0.0) return -1.0;
	if (atm.coastPrm.z > 0.0) {
		float sd = MaskSd (texture (maskTex, muv).a);
		return sd < 0.5 - atm.coastPrm.z ? -1.0 : max (-sd, 0.0) * texM;
	}
	vec2 sz = vec2 (textureSize (maskTex, 0));
	vec4 a4 = textureGather (maskTex, muv, 3); // x: (i0,j1), y: (i1,j1), z: (i1,j0), w: (i0,j0)
	if (max (max (a4.x, a4.y), max (a4.z, a4.w)) < 0.02) return -1.0;
	vec2 f = fract (muv * sz - 0.5);
	float a = mix (mix (a4.w, a4.z, f.x), mix (a4.x, a4.y, f.x), f.y);
	vec2 gr = vec2 (mix (a4.z - a4.w, a4.y - a4.x, f.y), mix (a4.x - a4.w, a4.y - a4.z, f.x));
	return max (0.5 - a, 0.0) / max (length (gr), 0.3) * texM;
}

// the surf band's width [m]: the developed sea's (shorePrm.x; in sheltered water by its lower waves,
// Atmosphere::FoamState), within the mask field's reach
float ShoreBandWidth (float texM)
{
	return min (min (atm.shorePrm.x, 6.0) + max (atm.shorePrm.x - 6.0, 0.0) * waterShare, (atm.coastPrm.z > 0.0 ? 0.9 * atm.coastPrm.z : 1.5) * texM); // (the field reaches coastPrm.z texels)
}

// open water off a shore (0-1): the water still deepening a surf band's width
// further out, away from the nearest bank. Canals, ditches and ponds narrower
// than about twice the band meet their far bank first: no surf there (the
// sea's waves do not reach them; KSC's canals had the coast's surf along both
// banks). Needs the distance field (F1); without it, 1. muv: clamped within
// the tile (hm: half a texel). Also from the land beside it (the wet sand:
// no swash runs up a canal's bank): the probe then starts at the water's
// edge. W: the band [m] the water must be open over - no less than
// SHORE_OPEN_MIN (a barge canal 55 m wide passed for open water under a low
// sea's narrow band; where the mask's texels allow: the probe is a texel at least)
const float SHORE_OPEN_MIN = 100.0;
float OpenWater (vec2 muv, float texM, vec2 hm, float W)
{
	if (atm.coastPrm.z <= 0.0 || texM <= 0.0) return 1.0;
	vec2 e = 1.0 / vec2 (textureSize (maskTex, 0));
	// (explicit levels: the caller's branch is not uniform)
	float sd0 = MaskSd (textureLod (maskTex, muv, 0.0).a);
	vec2 g = vec2 (MaskSd (textureLod (maskTex, muv + vec2 (e.x, 0.0), 0.0).a) - MaskSd (textureLod (maskTex, muv - vec2 (e.x, 0.0), 0.0).a),
	               MaskSd (textureLod (maskTex, muv + vec2 (0.0, e.y), 0.0).a) - MaskSd (textureLod (maskTex, muv - vec2 (0.0, e.y), 0.0).a));
	if (dot (g, g) < 1e-6) return 1.0;
	float want = max (W, SHORE_OPEN_MIN) / texM; // [texels]
	float P = clamp (want, 1.0, 0.8 * atm.coastPrm.z); // the probe [texels]
	float D = max (sd0, 0.0) + P; // (from the land: to the edge first)
	vec2 dir = normalize (g) * e;
	float sd1 = MaskSd (textureLod (maskTex, clamp (muv - dir * D, hm, 1.0 - hm), 0.0).a);
	// (open water: sd1 about sd0 - D; a canal: past its middle, towards the far bank)
	float open = smoothstep (0.35, 0.75, (sd0 - sd1) / D);
	// (the band beyond the field's reach - fine masks, texels of a metre or two: a second probe as
	// far again, unless the first is already as deep as the field tells; the barge canal at KSC,
	// 55 m and 45 texels wide, passed the first from either bank)
	if (open > 0.0 && want > P && sd1 > 1.0 - atm.coastPrm.z) {
		float sd2 = MaskSd (textureLod (maskTex, clamp (muv - dir * (D + P), hm, 1.0 - hm), 0.0).a);
		if (sd2 > 1.0 - atm.coastPrm.z) open *= smoothstep (0.35, 0.75, (sd1 - sd2) / P);
	}
	return open;
}

// surf: a swash line at the water's edge and bores running in, in a band
// that widens with the sea (shorePrm, from the developed sea's Hs and period)
float ShoreFoam (vec3 pw, float d, float texM, float footprint)
{
	float W = ShoreBandWidth (texM);
	if (texM <= 0.0 || d < 0.0 || W <= 0.0 || d >= W) return 0.0;
	float vis = 1.0 - smoothstep (1.0, 2.5, footprint / W);
	if (vis <= 0.0) return 0.0;
	float x = d / W;
	float ph = atm.shorePrm.z, ls = max (atm.shorePrm.y * waterShare, 3.0);
	float n1 = ValueNoise (pw, 20.0, 50), n2 = ValueNoise (pw + vec3 (7.1, 2.3, 4.9), 4.0, 250);
	float env = 1.0 - smoothstep (0.55, 1.0, x + 0.25 * (n2 - 0.5));
	float u = fract (d / ls + ph + 0.35 * (n1 - 0.5));
	float eps = clamp (footprint / ls, 0.02, 0.5);
	float bore = max (exp (-2.5 * u), smoothstep (1.0 - eps, 1.0, u));
	float reach = 0.18 * W * (0.6 + 0.4 * sin (2.0 * PI * (ph + n1)));
	float swash = 1.0 - smoothstep (0.5 * reach, reach, d);
	float f = max (0.9 * swash, 1.0 * bore * env) * mix (FoamLace (pw, footprint, atm.foamPrm.w), 1.0, 0.5);
	return clamp (f * atm.shorePrm.w * vis * ShelterSurf (), 0.0, 1.0);
}
