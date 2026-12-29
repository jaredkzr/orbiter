// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// GPU particles: a camera-facing quad per particle (4 vertices, triangle
// strip), turned by a random angle, all of them drawn far to near in one
// indirect draw (the sorted list of particle_sortkeys.comp); how each
// ring's particles are drawn (texture, emissive) as registered for the
// frame (ringInfo; not registered: not drawn). The light reaching it is
// passed on (sun with its shadows and forward scattering, ambient and
// local lights) for the fragment shader to shade lit puffs

#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"
#include "lights.glsl"
#define PARTICLE_NO_POOL
#define PARTICLE_WIND_SET 1 // (streaks relative to the air)
#define PARTICLE_WIND_QUAL readonly
#include "particles.glsl"
layout(set = 1, binding = 0, std430) readonly buffer ParticlePoolR { Particle particles[]; };
layout(set = 1, binding = 8, std430) readonly buffer SortedR { uint sorted[]; }; // pool slots, far to near
// how each ring is drawn this frame (at its first block): bits 0-7 texture
// slot, 8: emissive, 9: lit puffs (the smoke texture), 31: registered
layout(set = 1, binding = 22, std430) readonly buffer RingInfo { uint ringInfo[]; };

layout(push_constant) uniform Draw {
	uint count;   // the sorted list's size (entries beyond: not sorted, not drawn)
	uint flags;   // 8: volumetric particles drawn otherwise (smoke volume, screen-space smoke), 16: only volumetric particles,
	              // unregistered rings too (screen-space smoke), 32: sprites fogged by the smoke volume, 256: the camera is in a cockpit
	float alpha;  // opacity factor
	float pad;
	vec4 bodyPos; // the planet nearby (camera-relative), w: present
	vec4 bodyVel; // its velocity (global frame)
	vec4 omega;   // its angular velocity (global frame)
	vec4 camVel;  // the camera's velocity (global frame): sparks' streaks (motion blur)
	vec4 extent[4]; // by quadrant of the smoke texture: the part of the square a puff takes, eroded to a thickness of 0, 0.12, 0.24, 0.36
} pc;

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vColor;   // emissive/unlit colour, or albedo (rgb); opacity (a)
layout(location = 2) out vec3 vPosView;
layout(location = 3) out float vSize;
layout(location = 4) out vec3 vSun;     // sunlight on the particle (with forward scattering)
layout(location = 5) out vec3 vAmb;     // ambient and local light
layout(location = 6) out vec4 vMisc;    // sprite rotation (cos, sin), seed, age fraction
layout(location = 7) flat out uint vInfo; // the ring's (ringInfo)
layout(location = 8) flat out uint vFlags; // the particle's (PF_*, class)
layout(location = 9) out vec3 vLoc;     // the local lights' light from one direction (lit puffs: shaded by it)
layout(location = 10) out vec3 vLocDir; //   that direction (view space)

uint Hash (uint x)
{
	x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
	return x;
}

void main ()
{
	if (uint (gl_InstanceIndex) >= pc.count) { gl_Position = vec4 (0.0, 0.0, -2.0, 1.0); return; }
	uint slot = sorted[gl_InstanceIndex];
	Particle pt = particles[slot];
	uint info = ringInfo[pt.ring];
	if ((info & 0x80000000u) == 0u && (pc.flags & 16u) == 0u) { gl_Position = vec4 (0.0, 0.0, -2.0, 1.0); return; } // (not drawn this frame)
	vInfo = info;
	vFlags = pt.flags;
	vec4 posAge = pt.posAge, velLife = pt.velLife, shape = pt.shape;
	// (the camera in a cockpit: no chip or spark in there with it)
	if ((pc.flags & 256u) != 0u && (ParticleClass (pt.flags) == PC_FRAGMENT || ParticleClass (pt.flags) == PC_SPARK) && dot (posAge.xyz, posAge.xyz) < 2.5 * 2.5) { gl_Position = vec4 (0.0, 0.0, -2.0, 1.0); return; }
	float age = posAge.w, life = velLife.w;
	float tl = life > 0.0 ? age / life : 1.0;
	float a = life > 0.0 ? pc.alpha * min (ParticleAlpha (pt), 1.0) : 0.0; // (a narrow jet's smoke: over 1)
	bool trail = (pt.flags & PF_TRAIL) != 0u;
	if (a <= 0.002) { gl_Position = vec4 (0.0, 0.0, -2.0, 1.0); return; } // (outside the clip volume)
	uint flags = pt.flags;
	// (volumetric particles in the smoke volume or the screen-space smoke:
	// not drawn as sprites; the screen-space pass draws only them)
	bool vol = (flags & PF_VOLUMETRIC) != 0u;
	vec3 vp = transpose (mat3 (frame.viewToGlobal)) * posAge.xyz;
	// (the smoke volume reaches 20 km (smokevol.glsl): beyond, its
	// particles are sprites, blended over the last 4 km (smoke_splat.comp);
	// a launch's smoke seen from afar. By distance, not depth: the same as
	// the view turns, and the client leaves the volume out while all are
	// beyond)
	if (vol && (pc.flags & 8u) != 0u) {
		vec2 ho = VolHandoff (flags);
		float far = smoothstep (ho.x, ho.y, length (vp));
		if (far <= 0.0) { gl_Position = vec4 (0.0, 0.0, -2.0, 1.0); return; }
		a *= far;
	}
	if (!vol && (pc.flags & 16u) != 0u) { gl_Position = vec4 (0.0, 0.0, -2.0, 1.0); return; }
	float h = 0.5 * (shape.x + shape.y * age);
	// (the camera inside or at the edge of a puff: faded, not a screen-filling
	// blob — a sprite has no inside)
	a *= smoothstep (0.4 * h, 1.5 * h, length (posAge.xyz));
	// (engine smoke beyond the volume: as wide as the volume draws it. The
	// sprite's eroded puff covers about the middle half of its square, the
	// volume's overlapping puffs their whole extent: the column from the
	// ground 25 km off was some 60 percent of its width in the volume,
	// narrower than the flame's end)
	if (vol && ParticleClass (flags) == PC_ENGINE_SMOKE) h *= 1.8;
	if (a <= 0.002) { gl_Position = vec4 (0.0, 0.0, -2.0, 1.0); return; }
	if ((flags & PF_SPECK) != 0u) {
		// specks: at least about a pixel across (fainter for it: a bright
		// spark stays bright, a tiny fragment shows mostly as it glints)
		float px = 2.0 * length (posAge.xyz) / (frame.proj[1][1] * max (frame.jitter.w, 1.0));
		float hmin = 1.0 * px;
		// (a fragment far off fades out as it shrinks below a quarter of a
		// pixel: in vacuum they coast on for half a minute - VACUUM_PLAN V3;
		// held at 0.6 they hung as a cloud of pebbles)
		if (h < hmin) a *= clamp (4.0 * (h / hmin) * (h / hmin), (flags & PF_EMISSIVE) != 0u ? 0.3 : 0.0, 1.0) * ((flags & PF_EMISSIVE) != 0u ? 1.0 : smoothstep (0.05, 0.25, h / hmin)), h = hmin;
	}

	// corner, turned by an angle of this particle (slowly turning)
	uint hs = Hash (slot * 2654435761u);
	float ang = float (hs & 0xffffu) / 65536.0 * 6.2831853 + age * (float ((hs >> 16) & 0xffu) / 255.0 - 0.5) * (trail ? 0.02 : 0.6);
	vec2 c = vec2 (float (gl_VertexIndex & 1), float (gl_VertexIndex >> 1)) * 2.0 - 1.0;
	// (lit puffs: only as much of the square as the eroded puff takes, not
	// to shade its empty rim: a half to a quarter of it)
	if ((info & 0x200u) != 0u && ParticleClass (flags) != PC_SPRAY) { // (spray: a shape of its own, gpuparticle.frag)
		uint pc_ = ParticleClass (flags);
		bool band = pc_ == PC_TRAIL || pc_ == PC_WRECK_SMOKE || pc_ == PC_CONTRAIL;
		float thr = -0.06 + 0.5 * (band ? min (tl, 0.2) : pc_ == PC_DUST ? min (tl, 0.45) : tl);
		c *= pc.extent[flags & 3u][clamp (int (floor (thr / 0.12)), 0, 3)];
	}
	vec2 cs = vec2 (cos (ang), sin (ang));
	vec2 r = vec2 (cs.x * c.x - cs.y * c.y, cs.y * c.x + cs.x * c.y) * h;
	vMisc = vec4 (cs, float (hs >> 24) / 255.0, tl);
	vec2 q = vec2 (float (flags & 1u), float ((flags >> 1) & 1u)) * 0.5;
	vUV = q + (c * 0.5 + 0.5) * 0.5;
	vSize = h;
	vec3 pos = vp + vec3 (r, 0.0);
	// streaks: thrown dust along its motion over the ground (as seen in a
	// frame's time); sparks, plasma wakes (by class or the emission) along
	// their motion through the air
	float streak = ParticleStreak (flags);
	bool past = false; // (a spark torn past at km/s)
	bool ballistic = (flags & PF_BALLISTIC) != 0u;
	if ((ballistic || streak > 0.0) && pc.bodyPos.w > 0.5) {
		// (sparks: blurred by their motion relative to the camera - a camera
		// flying with reentering debris at 7 km/s saw their streaks as the
		// motion through the air, 200 m long, their light spread over that and
		// gone; flames and plasma: their shapes streaming in the air)
		bool blur = ParticleClass (flags) == PC_SPARK && !ballistic;
		vec3 vrel = ballistic ? velLife.xyz - pc.bodyVel.xyz - cross (posAge.xyz - pc.bodyPos.xyz, pc.omega.xyz)
			: blur ? velLife.xyz - pc.camVel.xyz
			: velLife.xyz - AirVelocity (posAge.xyz, pc.bodyPos, pc.bodyVel.xyz, pc.omega.xyz);
		vec3 vv = transpose (mat3 (frame.viewToGlobal)) * vrel;
		vec3 n = normalize (vp);
		vec3 sv = vv - n * dot (vv, n);
		float len = length (sv);
		if (len > 1e-3) {
			vec3 ax = sv / len, ay = normalize (cross (n, ax));
			// (dust thrown in vacuum, no drag: grains racing out, longer streaks.
			// l: half the streak's length. Its opacity from the whole path's
			// (the same material (or light) spread along it); drawn at most
			// 2 m longer than the particle and an eighth of the view's height:
			// near the camera a streak became a slab)
			float dist = length (vp);
			float lPath = h + (ballistic ? (shape.w > 0.0 ? 0.05 : 0.07) : streak) * len;
			// (flames: tongues of up to about three and a half times their
			// size, streaming off a burning piece, and not dimmed below half
			// for their length - phase 5)
			bool flame = ParticleClass (flags) == PC_FIRE;
			float lMax = flame ? h + max (1.0, 2.5 * h) : h + 1.0;
			// (a spark blurred by its motion: a thin line up to an eighth of the
			// view, its light spread over the length drawn - capped at a metre
			// with its light over the whole path, a reentry spark falling back
			// at hundreds of m/s was a thousandth as bright: gone)
			if (blur) lMax = lPath;
			float view = dist / abs (frame.proj[1][1]), cap = max (h, 0.125 * view);
			float l = min (min (lPath, lMax), cap);
			float lit = h / l;
			// (torn past at km/s, at reentry: a line across a window, as
			// bright as one of the length above)
			if (blur && len > 300.0) past = true, l = min (lPath, max (h, mix (0.125, 0.6, smoothstep (300.0, 700.0, len)) * view));
			a *= smoothstep (1.0, 3.0, dist); // (and gone within a few metres of the camera)
			a *= flame ? max (h / lPath, 0.5) : blur ? lit : h / lPath;
			pos = vp + ax * (c.x * l) + ay * (c.y * h);
			vMisc.xy = vec2 (1.0, 0.0);
		}
		// (grains thrown in vacuum: a grain metres from a low camera filled
		// an eighth of the view, a grey slab (f5 moonlow): faded by the size
		// on screen, gone above a twentieth of the view's height)
		if (ballistic && shape.w <= 0.0)
			a *= 1.0 - smoothstep (0.02, 0.05, h * abs (frame.proj[1][1]) / max (length (vp), 1e-3));
	}
	gl_Position = frame.proj * vec4 (RelApparent (pos), 1.0);
	// (seen from a cockpit: behind all of the ship, only through its windows)
	if (past && (pc.flags & 256u) != 0u) gl_Position.z *= 0.02;
	vPosView = pos;

	vec3 albedo = ParticleAlbedo (pt);
	if ((info & 0x100u) != 0u) {
		// emissive: its tint (albedo when tinted), a flame's colour cooling
		// over its life (PF_RAMP)
		vColor = vec4 ((flags & PF_RAMP) != 0u ? ParticleRamp (tl, ParticleClass (flags), albedo) : albedo, a);
		vSun = vAmb = vLoc = vec3 (0.0);
		vLocDir = vec3 (0.0, 0.0, -1.0);
		return;
	}
	// forward scattering of sunlight (stronger through thin smoke)
	float g = 0.35, cosT = dot (normalize (vp), frame.sunDir.xyz);
	float phase = (1.0 - g * g) / pow (1.0 + g * g - 2.0 * g * cosT, 1.5); // (times 4 pi)
	vec3 light = UnpackRGB9E5 (pt.light);
	vSun = light * (0.75 + 0.5 * phase) * 0.9;
	float ambScale = 1.0;
	// (a sheet of grains thrown with no air: never brighter than the sunlit
	// ground they are from)
	if ((flags & (PF_SOFT | PF_BALLISTIC)) == (PF_SOFT | PF_BALLISTIC)) {
		vec3 upV = transpose (mat3 (frame.viewToGlobal)) * normalize (posAge.xyz - pc.bodyPos.xyz);
		vSun = light * (0.85 * clamp (dot (frame.sunDir.xyz, upV), 0.04, 1.0));
	}
	if ((flags & (PF_SPECK | PF_EMISSIVE)) == PF_SPECK) {
		// a tumbling fragment: its lit face and its dark side turning
		// towards the camera in turn (seen against any background), and
		// sunlight glinting off it now and then
		uint gh = Hash (slot * 747796405u + 1u);
		float w = 3.0 + 12.0 * float (gh & 0xffu) / 255.0, ph0 = float ((gh >> 8) & 0xffffu) / 65536.0 * 6.2831853;
		float s = abs (sin (age * w + ph0)), face = 0.5 + 0.5 * sin (age * w * 0.5 + 1.7 * ph0);
		vSun = light * (0.05 + 1.1 * face * face + 6.0 * pow (s, 40.0));
		ambScale = 0.3 + face;
	}
	vec3 amb = frame.ambient.rgb * frame.ambient.w; // (the night side: a fraction)
	// local lights (engine plumes, floodlights): unshadowed; from their
	// direction as far as they share one (the puffs' billows facing the
	// flames lit, at night the cloud's side towards them), the rest from all
	// about. At the sprite's corner (the light falling off across a puff by
	// a flame, which was lit evenly to its rim: a bright disc), the inverse
	// square's mean over a ball of its radius (d^2 + h^2/3): a puff beside a
	// flame lit as a whole, not as at the flame's surface
	vec3 loc = vec3 (0.0), ldir = vec3 (0.0);
	float lsum = 0.0;
	int nl = int (frame.lightCount.x);
	float ext2 = h * h / 3.0;
	for (int k = 0; k < nl; k++) {
		LocalLight l = frame.lights[k];
		if (l.dir.w > 2.5 && l.spot.w < -0.5) continue; // (outside a cabin's windows)
		if (l.dir.w > 2.5) { amb += l.col.rgb * 0.8; continue; } // (a star: from afar)
		float la = LightReach (l, pos, ext2);
		if (la <= 0.0) continue;
		vec3 e = l.col.rgb * (0.8 * la * l.col.w);
		float el = dot (e, vec3 (0.2126, 0.7152, 0.0722));
		loc += e, lsum += el;
		ldir += normalize (l.pos.xyz - pos) * el;
	}
	float dl = length (ldir), frac = lsum > 0.0 ? dl / lsum : 0.0;
	vAmb = (amb + loc * (1.0 - frac)) * ambScale;
	vLoc = loc * frac * ambScale;
	vLocDir = dl > 0.0 ? ldir / dl : vec3 (0.0, 0.0, -1.0);
	vColor = vec4 (albedo, a);
}
