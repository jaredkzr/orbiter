// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Street lamps of the cities (CityField): glows facing the camera, a quad
// per instance (six vertices), for particle.frag. Lit when the sun is down
// where they stand; at least a few pixels across (dimmer then), fading out
// with the distance.

#version 450
#extension GL_GOOGLE_include_directive : require
#include "relativity.glsl"
#include "preexp.glsl"

layout(location = 0) in vec4 inLamp; // position (frame of the transforms), white LED (1) to sodium (0); 2: a tower's red obstruction light, 3 to 4: one that blinks, its phase

layout(push_constant) uniform Lamps {
	mat4 frameToView;
	mat4 proj;
	vec4 centre;  // xyz: origin of the frame of the transforms (planet frame), w: smallest half size per view depth
	vec4 sun;     // xyz: direction to the sun (planet frame), w: brightness
	vec4 range;   // x: fading out from, y: to [m], z: half size [m], w: how bright (1: white) what is written as 1 is shown (0: not the camera's picture)
	vec4 relBeta; // relativistic view: the camera's velocity (view space, units of c; 0: at rest); w: how much far towns are held back (Scene::FarHold)
	vec4 time;    // x: [s] (< 0: nothing blinks)
} pc;          // (sun.w: the brightness pre-exposed, M3)

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vColor; // (a: what is held back, for the meter)

const float FAR_LAMP = 2.0, FAR_COVER = 0.3; // (a far town's lamps held at, all of them on a pixel together at [white])
float FarHeld(float shown, float at) { return shown > at ? at * pow(shown / at, 0.1) : shown; }

const vec2 C[6] = vec2[](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));

void main()
{
	vec3 up = normalize(pc.centre.xyz + inLamp.xyz);
	float on = smoothstep(0.04, -0.02, dot(up, pc.sun.xyz));
	vec4 v = pc.frameToView * vec4(inLamp.xyz, 1.0);
	bool red = inLamp.w > 1.5;
	float dist = length(v.xyz), steep = -dot(transpose(mat3(pc.frameToView)) * v.xyz, up) / max(dist, 1.0);
	float fade = on * (1.0 - smoothstep(pc.range.x, pc.range.y, length(v.xyz) * (red ? 0.6 : 1.0)));
	// (beyond the houses drawn, building.glsl BuildingReach, nothing would hide a
	// lamp any more, and those far off, seen flat over the roofs, added up to a
	// white band: as many of them hidden as among the houses, all but the
	// lowest lines of sight along the streets)
	if (!red) {
		float d = dist, cut = fract(sin(dot(inLamp.xyz, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
		float seen = 0.22 + 0.78 * smoothstep(0.12, 0.75, steep);
		fade *= mix(1.0, smoothstep(0.0, 0.15, seen - cut * 0.85), smoothstep(2600.0, 4500.0, d));
	}
	if (fade <= 0.0 || v.z <= 1.0) { // (none: degenerate)
		gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
		vUV = vec2(0.0), vColor = vec4(0.0);
		return;
	}
	float h = max(pc.range.z, v.z * pc.centre.w);
	float e = pc.range.z / h; // (spread over a larger glow: dimmer, not all of it)
	vec2 c = C[gl_VertexIndex % 6];
	vec3 col = red ? vec3(0.4, 0.024, 0.012) : mix(vec3(1.0, 0.58, 0.2), vec3(0.95, 0.95, 0.95), inLamp.w);
	float lum = mix(mix(e, 1.0, 0.4), red ? 0.4 : 1.5 * e * e, smoothstep(700.0, 3500.0, length(v.xyz))); // (thousands on one line of sight far off: a carpet, not a white band)
	if (red) { // (most steady and dim, the few that blink bright for a third of 2 s)
		float t = fract(pc.time.x * 0.5 + inLamp.w);
		col *= inLamp.w > 2.5 && pc.time.x >= 0.0 ? mix(0.05, 1.0, smoothstep(0.0, 0.08, t) * smoothstep(0.42, 0.30, t)) : 0.3;
	}
	col *= pc.sun.w * fade * lum;
	float shown = max(col.r, max(col.g, col.b)) * pc.range.w; // (its glare kept short: Scene::Held)
	// (near by only: of a whole city from the air the camera makes its picture, as it was)
	if (shown > 100.0) col *= mix(pow(shown / 100.0, -0.9), 1.0, smoothstep(150.0, 400.0, length(v.xyz)));
	// (a town far off, flat: frame.glsl FarFlat. Each lamp a few times white at
	// most, some dimmer, and no more of them than leave dark between: where
	// many stand on one pixel, a share of them for all. All of it grows with
	// the exposure, if slowly: the town does not dim as the camera opens)
	float flat_ = pc.range.w > 0.0 ? pc.relBeta.w * smoothstep(150.0, 600.0, dist) * (1.0 - smoothstep(0.03, 0.10, steep)) : 0.0;
	float full = dot(PreExpCap(col), vec3(0.2126, 0.7152, 0.0722)), held = 0.0;
	shown = max(col.r, max(col.g, col.b)) * pc.range.w;
	if (flat_ > 0.0 && shown > 0.0) {
		vec2 r = fract(sin(vec2(dot(inLamp.xyz, vec3(39.346, 11.135, 83.155)), dot(inLamp.xyz, vec3(73.156, 52.235, 9.151)))) * 43758.5453);
		float many = 5.0e-4 * 4.0 * h * h / max(steep, 8.0 / dist); // (lamps over a pixel: 1 on 2000 m2, seen flat)
		float level = FAR_LAMP * clamp(0.2 / many, 1.0, 15.0); // (those that stand apart, a string of lamps, brighter)
		float some = red ? 1.0 : min(FarHeld(many * shown, FAR_COVER) / (many * FarHeld(shown, 0.65 * level)), 1.0);
		col *= pow(FarHeld(shown, level * (0.35 + 0.9 * r.y * r.y)) / shown, flat_) * mix(1.0, smoothstep(0.0, 0.1 * some, some * 1.05 - r.x), flat_);
		held = max(full - dot(PreExpCap(col), vec3(0.2126, 0.7152, 0.0722)), 0.0);
	}
	vColor = vec4(PreExpCap(col), held);
	vUV = c * 0.5 + 0.5;
	vec3 a = RelApparentPos (v.xyz, pc.relBeta.xyz); // (relativistic view: where the lamp is seen)
	gl_Position = pc.proj * vec4(a.xy + c * h * (a.z / v.z), a.z, 1.0);
}
