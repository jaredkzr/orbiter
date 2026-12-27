// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// GPU particles: textured, fading out where they meet opaque surfaces
// (soft particles); premultiplied (diffuse) or additive (emissive: alpha
// 0, one pipeline for both), each ring's texture from the frame's table;
// fogged by the smoke volume in front of them (its light and transmittance
// integrated up to each depth: smoke_resolve.comp).
// Lit puffs (the smoke texture: normal, thickness, coverage) are shaded by
// their billows' normals (sunlit sides, shaded crevices, light shining
// through thin edges) and eroded by drifting noise as they age, so that
// their outlines are ragged and churn instead of round

#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_nonuniform_qualifier : require

#include "frame.glsl"
#include "smokevol.glsl"
#define PARTICLE_NO_POOL
#include "particles.glsl"
#include "firehue.glsl"
#include "gashue.glsl"
layout(set = 1, binding = 3) uniform sampler3D detailNoise;
layout(set = 1, binding = 4) uniform sampler2D prepass; // view depth (w; 0: none)
layout(set = 1, binding = 23) uniform sampler3D volInteg; // smoke in front: light (rgb), transmittance (a)
layout(set = 1, binding = 48) uniform sampler2D fbOcc;    // crash fireballs (fireball.frag): 1/depth where they begin (r), turn opaque (g), transmittance (a)
layout(set = 1, binding = 53) uniform sampler2D plumeLight; // the plumes at half size (plume.frag): light (rgb), transmittance (a)
layout(set = 1, binding = 54) uniform sampler2D plumeDist;  // where they are: sum of w t [km] (r), sum of w (g)
layout(set = 2, binding = 0) uniform sampler2D ptex[32];  // the rings' textures (ringInfo bits 0-7)

layout(push_constant) uniform Draw {
	uint count;
	uint flags;   // 32: fogged by the smoke volume (gpuparticle.vert), 64: hidden behind crash fireballs, 128: the plumes' layer (behind them: under them)
	float alpha;
	float pad;
	vec4 bodyPos, bodyVel, omega; // (vertex shader)
} pc;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 2) in vec3 vPosView;
layout(location = 3) in float vSize;
layout(location = 4) in vec3 vSun;
layout(location = 5) in vec3 vAmb;
layout(location = 6) in vec4 vMisc;
layout(location = 7) flat in uint vInfo;
layout(location = 8) flat in uint vFlags;
layout(location = 9) in vec3 vLoc;
layout(location = 10) in vec3 vLocDir;

layout(location = 0) out vec4 outColor;
layout(location = 1) out float outReactive;

// 1: drawn at half resolution into images of their own (Particles.cpp,
// ORBITER_VK_SPRITES_HALF; composited by plume_comp.frag): the full-size
// pixel coordinates of this one's 2 x 2, the nearest surface of the four
layout(constant_id = 0) const int HALF = 0;
vec2 FullCoord () { return HALF != 0 ? gl_FragCoord.xy * 2.0 : gl_FragCoord.xy; }

void main ()
{
	vec4 t = texture (ptex[nonuniformEXT (vInfo & 0xffu)], vUV);
	// (most of the pixels of a cloud of puffs show nothing of this one: the
	// corners of its square, behind the ground: out at once, before the
	// noise and the light. All that follows only takes from its opacity; the
	// noise has one level, no derivatives needed after a neighbour has left)
	// (spray: a veil of droplets with a shape of its own, not the texture's puff)
	// (grains thrown with no air to roll them: a thin sheet, no billows)
	const bool grains = (vFlags & (PF_SOFT | PF_BALLISTIC)) == (PF_SOFT | PF_BALLISTIC);
	if (grains) {
		vec2 q = fract (vUV * 2.0) * 2.0 - 1.0;
		float rr = dot (q, q);
		t = vec4 (0.5, 0.5, 0.8, exp (-3.5 * rr) * (1.0 - smoothstep (0.4, 1.0, rr)));
	}
	bool spray = (vInfo & 0x200u) != 0u && ParticleClass (vFlags) == PC_SPRAY;
	if (spray) {
		vec2 q = fract (vUV * 2.0) * 2.0 - 1.0;
		float env = max (1.0 - dot (q, q), 0.0);
		t = vec4 (0.5, 0.5, 0.5, env * env);
	}
	if (t.a * vColor.a <= 0.001) discard;
	float zs;
	if (HALF != 0) {
		ivec2 f = ivec2 (gl_FragCoord.xy) * 2, fmax = textureSize (prepass, 0) - 1;
		zs = 0.0;
		for (int k = 0; k < 4; k++) {
			float z = texelFetch (prepass, min (f + ivec2 (k & 1, k >> 1), fmax), 0).w;
			if (z > 0.0 && (zs <= 0.0 || z < zs)) zs = z;
		}
	} else zs = texelFetch (prepass, ivec2 (gl_FragCoord.xy), 0).w;
	float soft = zs > 0.0 ? clamp ((zs - vPosView.z) / max (0.6 * vSize, 0.05), 0.0, 1.0) : 1.0;
	if (t.a * vColor.a * soft <= 0.001) discard;
	bool emissive = (vInfo & 0x100u) != 0u;
	float a;
	vec3 c;
	// (erosion noise, drifting with age: within the quadrant)
	vec2 lq = fract (vUV * 2.0);
	if (spray) {
		// droplets torn off the water: clots and fine threads thinning into
		// mist, no billows and no outline (the smoke puffs, small and
		// eroded, read as cotton balls). Lit evenly - each droplet scatters
		// for itself -, brighter against the sun
		float n = textureLod (detailNoise, vec3 (lq * 1.7 + vMisc.z * 7.3, vMisc.w * 0.6 + vMisc.z), 0.0).r * 0.5
			+ textureLod (detailNoise, vec3 (lq * 5.0 - vMisc.z * 3.1, vMisc.w * 0.9 + 0.37), 0.0).r * 0.5;
		// (small ones, a splash's: torn drops with gaps between them; thousands of
		// them filled to their rims made a flat white slab)
		float small = 1.0 - smoothstep (0.5, 2.5, vSize);
		float clot = smoothstep (0.40 + 0.08 * small, 0.68 + 0.04 * small, n + 0.12 * t.a - (0.10 + 0.22 * small) * vMisc.w);
		clot = mix (clot, smoothstep (0.25, 0.85, n), smoothstep (2.0, 7.0, vSize)); // (a wide veil: soft)
		a = t.a * vColor.a * (0.12 * (1.0 - small) + (0.88 + 0.12 * small) * clot);
		float fwd = max (dot (normalize (vPosView), frame.sunDir.xyz), 0.0);
		c = vColor.rgb * (vAmb + vSun * (0.35 + 0.25 * clot + 0.6 * fwd * fwd * fwd) + vLoc * 0.7);
	} else if ((vInfo & 0x200u) != 0u) {
		// erosion: the thinner parts go first as the puff ages; a trail's
		// smoke and a wreck's column keep their coverage late in life and
		// thin out by opacity instead (a widening band, not separate wisps)
		float n = textureLod (detailNoise, vec3 (lq * 1.6 + vMisc.z * 7.3, vMisc.w * 0.5 + vMisc.z), 0.0).r * 0.6
			+ textureLod (detailNoise, vec3 (lq * 4.0 - vMisc.z * 3.1, vMisc.w * 0.8 + 0.37), 0.0).r * 0.4;
		float thick = t.b;
		uint cls = ParticleClass (vFlags);
		bool band = cls == PC_TRAIL || cls == PC_WRECK_SMOKE || cls == PC_CONTRAIL;
		bool dust = cls == PC_DUST; // (thinning into haze: eroded to its thickest middle it ended as small white balls)
		float e = 0.22 + 0.5 * (band ? min (vMisc.w, 0.2) : dust ? min (vMisc.w, 0.45) : vMisc.w);
		float cov = smoothstep (e, e + 0.18, thick + 0.7 * (n - 0.5));
		if ((vFlags & PF_SOFT) != 0u) {
			float rr = length (lq * 2.0 - 1.0);
			cov = grains ? 1.0
				: smoothstep (e - 0.12, e + 0.6, thick + 0.9 * (n - 0.5)) * (1.0 - smoothstep (0.25, 0.95, rr)) * 1.3;
		}
		a = t.a * min (cov, 1.0) * vColor.a;
		if (band) a *= mix (1.0, 0.5, smoothstep (0.3, 1.0, vMisc.w));
		if (dust) a *= mix (1.0, 0.25, smoothstep (0.3, 0.9, vMisc.w));
		// the billow's normal (sprite axes -> view: turned, facing the camera)
		vec2 nn = t.rg * 2.0 - 1.0;
		// (a puff without an edge: shaded as a ball where the texture's billows
		// end - their outline was drawn in light and shade)
		if ((vFlags & PF_SOFT) != 0u) {
			float k = (vFlags & PF_BALLISTIC) != 0u ? 0.0 : 0.6 * smoothstep (0.2, 0.9, t.a);
			nn = mix ((lq * 2.0 - 1.0) * 0.6, nn, k), thick = max (thick, 0.7);
		}
		vec2 nr = vec2 (vMisc.x * nn.x - vMisc.y * nn.y, vMisc.y * nn.x + vMisc.x * nn.y);
		vec3 N = normalize (vec3 (nr, -sqrt (max (1.0 - dot (nn, nn), 0.0))));
		vec3 L = frame.sunDir.xyz;
		float wrap = clamp ((dot (N, L) + 0.35) / 1.35, 0.0, 1.0);
		float through = (1.0 - thick) * 0.6; // (light passing through thin edges)
		// (T3: light scattered many times inside a bright puff - dust, spray, steam - reaches its side
		// away from the light and its crevices; a dark one's stays dark: their floors rise with the
		// single-scattering albedo, about as w^2)
		float w2 = clamp (dot (vColor.rgb, vec3 (0.2126, 0.7152, 0.0722)), 0.0, 1.0);
		w2 *= w2;
		float floorL = 0.15 + 0.6 * w2;
		float occl = mix (0.55 + 0.35 * w2, 1.0, thick); // (crevices between billows are darker)
		// (the local lights likewise from their direction: the flames)
		float wrapL = clamp ((dot (N, normalize (vLocDir)) + 0.35) / 1.35, 0.0, 1.0);
		c = vColor.rgb * (vAmb * occl + vSun * (floorL + (1.0 - floorL) * wrap + through) + vLoc * (floorL + (1.0 - floorL) * wrapL + through));
		if (grains) c = vColor.rgb * (vAmb + vSun + 0.7 * vLoc);
	} else {
		a = t.a * vColor.a;
		// (a plain texture lit by the local lights' direction: shaded as a
		// ball of smoke, its side away from the flames in its own shadow;
		// lit evenly to its rim it read as a disc by a flame at night)
		vec3 loc = vLoc;
		if (!emissive) {
			vec2 nn = lq * 2.0 - 1.0;
			vec2 nr = vec2 (vMisc.x * nn.x - vMisc.y * nn.y, vMisc.y * nn.x + vMisc.x * nn.y);
			vec3 N = normalize (vec3 (nr, -sqrt (max (1.0 - dot (nn, nn), 0.0))));
			float wrapL = clamp ((dot (N, normalize (vLocDir)) + 0.35) / 1.35, 0.0, 1.0);
			loc *= 0.15 + 0.85 * wrapL + 0.6 * (1.0 - t.a) * wrapL;
		}
		// (a contrail: a rounded band, its side away from the sun in its own
		// shade; lit evenly it was a flat white strip)
		vec3 sunC = vSun;
		if (!emissive && ParticleClass (vFlags) == PC_CONTRAIL) {
			vec2 nn = lq * 2.0 - 1.0;
			vec2 nr = vec2 (vMisc.x * nn.x - vMisc.y * nn.y, vMisc.y * nn.x + vMisc.x * nn.y);
			vec3 N = normalize (vec3 (nr, -sqrt (max (1.0 - dot (nn, nn), 0.05))));
			sunC *= 0.3 + 0.55 * clamp ((dot (N, frame.sunDir.xyz) + 0.5) / 1.5, 0.0, 1.0);
			// (torn a little by the wake's turbulence, more as it ages)
			float n = textureLod (detailNoise, vec3 (lq * 1.3 + vMisc.z * 5.1, vMisc.z + vMisc.w), 0.0).r;
			a *= mix (1.0, smoothstep (0.25, 0.65, n), 0.35 + 0.45 * vMisc.w);
		}
		c = t.rgb * vColor.rgb * (sunC + vAmb + loc + (emissive ? vec3 (1.0) : vec3 (0.0)));
		if ((vFlags & PF_ERODE) != 0u) {
			// a flame breaking up as it cools: its thinner parts (the
			// texture's coverage) burn away first, the threshold rising with
			// its age
			float n = textureLod (detailNoise, vec3 (lq * 1.4 + vMisc.z * 5.1, vMisc.w * 0.7 + vMisc.z), 0.0).r * 0.6
				+ textureLod (detailNoise, vec3 (lq * 3.6 - vMisc.z * 2.3, vMisc.w * 1.1 + 0.61), 0.0).r * 0.4;
			// (a soft edge: a hard one cut each flame out as a disc)
			float e = 0.06 + 0.6 * vMisc.w;
			a *= smoothstep (e, e + 0.35, t.a + 0.8 * (n - 0.5));
		}
	}
	a *= soft;
	if (a <= 0.001) discard;
	// the smoke in front of it (the volume was drawn first, over all of the
	// scene behind: this sprite's light dimmed by the smoke in front, and
	// that smoke's light in place of what the sprite hides of it)
	vec4 fog = vec4 (0.0, 0.0, 0.0, 1.0);
	if ((pc.flags & 32u) != 0u)
		fog = textureLod (volInteg, vec3 (FullCoord () / frame.jitter.zw, VolSlice (vPosView.z)), 0.0);
	// behind a crash fireball (drawn before the sprites, over the scene):
	// hidden by its opacity at this depth, from where it begins to where
	// it turns opaque
	float hide = 1.0;
	if ((pc.flags & 64u) != 0u) {
		vec4 o = textureLod (fbOcc, FullCoord () / frame.jitter.zw, 0.0);
		if (o.r > 0.0) {
			float zi = 1.0 / o.r, zo = max (1.0 / max (o.g, 1e-6), zi + 0.01);
			hide = mix (1.0, o.a, smoothstep (zi, zo, vPosView.z));
		}
	}
	if (emissive) {
		// additive; fire: brighter, and partly opaque (it hides the sky). A
		// flame young is brightest; as it cools its light dims faster than
		// its cover, which thickens: it turns to soot - dark rims round the
		// ball, not see-through ones (the sky through them read as a pale
		// lavender halo of puffs)
		float age = vMisc.w;
		float glow = mix (4.5, 3.0, smoothstep (0.0, 0.5, age)) * 4.0; // (exposure plan M2: a hydrocarbon fire's soot at 1500-2000 K, about 5-20)
		float cover = a * (1.6 - 0.6 * smoothstep (0.0, 0.3, age)) * (1.0 + 0.6 * smoothstep (0.3, 0.75, age)) * (1.0 - smoothstep (0.88, 1.0, age));
		outColor = (ParticleClass (vFlags) == PC_FIRE ? vec4 (glow * c * a * fog.a, min (cover, 0.92)) : vec4 (c * a * fog.a, 0.0)) * hide;
		float lum = dot (c * a, vec3 (0.2126, 0.7152, 0.0722));
		outReactive = clamp (lum / (1.0 + lum), 0.0, 0.9);
	} else {
		outColor = vec4 (a * (c * fog.a + fog.rgb), a) * hide;
		outReactive = clamp (a, 0.0, 0.9);
	}
	if (emissive && (ParticleClass (vFlags) == PC_FIRE || (vFlags & PF_BRIGHT) != 0u)) {
		float disp = frame.camera.y * 4.0;
		if ((vFlags & PF_BRIGHT) != 0u) outColor.rgb *= 26.0 * mix (1.0, 7.0, smoothstep (1.5, 20.0, disp)); // (sparks in the dark: brighter than what is about them)
		outColor.rgb *= FireNightGain (disp);
		if ((vFlags & PF_RAMP) != 0u) outColor.rgb = FireHue (outColor.rgb, disp); // (not a flash's white glow; at night the camera is not open for it: fireball.glsl)
		// (a flame's hot middle held below a flat white)
		if (ParticleClass (vFlags) == PC_FIRE) {
			float m = max (outColor.r, outColor.g) * disp;
			if (m > 0.5) outColor.rgb *= (0.5 + 0.28 * log (m / 0.5)) / m;
		}
		// (what it hides of the smoke in front of it, that smoke's light:
		// a flame inside smoke was a black hole in it)
		outColor.rgb += fog.rgb * outColor.a;
	}
	else if (emissive && (vFlags & (PF_RAMP | PF_FLOATS)) == (PF_RAMP | PF_FLOATS)) {
		// embers over a fire: held as its light is, their hue the fire's (with
		// the camera open for the night each was a pink dot in a red glow)
		float disp = frame.camera.y * 4.0;
		outColor.rgb = FireHue (outColor.rgb * (FireNightGain (disp) * mix (1.0, 14.0, smoothstep (1.5, 20.0, disp))), disp);
	}
	else if (emissive && ParticleClass (vFlags) == PC_PLASMA_WAKE) {
		// (a reentering piece's: held at night as its sheath, plasma_vol.frag)
		float disp = frame.camera.y * 4.0;
		outColor.rgb = GasHue (outColor.rgb * GasHold (disp, 1.0), disp);
	}
	outColor = PreExp (outColor); // (the camera: pre-exposed, M3; the plumes' layer below is)
	// behind a flame (the plumes are drawn first, over the scene): as under
	// it - its light dimmed by the flame's transmittance and the flame's
	// light in place of what it hides (with this blending, dst (1 - a) +
	// rgb, the same as drawing the flame after it). Drawn over the flame, a
	// launch's old trail kilometres behind it was a black column across the
	// glowing exhaust
	if ((pc.flags & 128u) != 0u) {
		vec2 uv = FullCoord () / frame.jitter.zw;
		vec2 pz = textureLod (plumeDist, uv, 0.0).rg;
		if (pz.g > 1e-4) {
			vec4 pl = textureLod (plumeLight, uv, 0.0);
			float zp = 1e3 * pz.r / pz.g, z = length (vPosView);
			float under = smoothstep (0.97 * zp, 1.03 * zp, z);
			outColor.rgb = outColor.rgb * mix (1.0, pl.a, under) + outColor.a * under * pl.rgb;
		}
	}
}
