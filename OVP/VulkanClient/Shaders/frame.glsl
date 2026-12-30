// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Per-frame uniform block (set 0, binding 0; FRAME_SET selects another set);
// must match FrameUniforms in Scene.cpp

#include "relativity.glsl"

#ifndef FRAME_SET
#define FRAME_SET 0
#endif

const int MAX_LIGHTS = 64; // (Scene.h)
const int MAX_RUNWAYS = 32; // (Scene.h)
const int MAX_PADS = 64;    // (Scene.h)
const int MAX_MARKS = 256;  // (Scene.h)
const int SWELL_MAX = 192; // (Scene.cpp)

struct LocalLight {
	vec4 pos;    // view space position (xyz), range (w)
	vec4 dir;    // view space direction (xyz), type (w: 1 point, 2 spot, 3 a star: directional, towards it)
	vec4 col;    // colour times intensity
	vec4 att;    // attenuation coefficients (xyz), cos(umbra/2) (w; a star: its angular radius; a point light: its source's radius [m])
	vec4 spot;   // cos(penumbra/2) (x), id of the vessel carrying it (y), shadow rays start this far along dir (z; below 0: a room's lamp, -1 - its map: lights.glsl RoomVis)
};

layout(set = FRAME_SET, binding = 0) uniform Frame {
	mat4 proj;         // view -> clip (reversed z, infinite far plane)
	vec4 sunDir;       // direction towards the sun, view space
	vec4 sunColor;
	vec4 ambient;      // w: the share of it left on the night side at the camera (particles)
	mat4 shadowMat[3];    // view space -> shadow map (texture coordinates, depth), per cascade
	vec4 shadowParams[3]; // x: enabled, y: normal offset [m], z: depth bias, w: texel size
	vec4 jitter;       // xy: projection jitter (NDC), zw: render size [pixels]
	vec4 aoParams;     // 1/width, 1/height of the ambient occlusion image, z: fraction applied to direct light, w: 1 = off
	mat4 viewToGlobal; // view space -> global frame (rotation)
	vec4 probe;        // x: environment probe valid, y: highest mip level, z: screen-space reflections valid, w: their debug view
	vec4 rt;           // x: ray traced lighting valid (sun shadows, ambient occlusion, planet light, light shadows), y: shadowed local lights
	vec4 planetDir;    // light of the planet nearby: direction to its centre (view space), w: sine of its angular radius
	vec4 planetLight;  // its irradiance at normal incidence (rgb), w: 1 = present
	vec4 lightCount;   // x: number of local lights; the flames the smoke's light is occluded towards (-1: none): y, z the
	                   // brightest vessel's (a point, the farthest of its points from it), w the next vessel's
	vec4 city[4];      // the cities' road map (CityField): centre (view space), w: present; axes x, y (view space); x, y, z: 1/size of its fine and coarse level and the far map [1/m]; w of [3]: the camera's altitude above the ground [m] (CityField; 0: none)
	vec4 relBeta;      // relativistic view: the camera's velocity (view space, units of c), w: 1 = on
	vec4 relSelf;      // the camera's own vessel (moving with it: seen as it is): centre (view space), w: radius
	vec4 relSunDir;    // the sunlight on that vessel, in its frame: from this direction (view space, aberrated)
	vec4 relSunColor;  //   with this colour (Doppler shifted)
	vec4 lens;         // a black hole's lens: its centre (view space), w: its mass GM/c^2 [m] (0: none)
	vec4 overcast;     // C3, under an overcast at the camera: rgb: the overcast skylight included in ambient (its horizontal irradiance, Esky); w: tan of the light's apparent angular radius at the camera (> 0: on; 0: none)
	vec4 swellCentre;  // the sea's swell (Water W8): the planet's centre (view space), w: radius of the water's mean surface [m] (0: off)
	vec4 swellRef;     // the reference point on it under the camera (view space), w: range [m]
	vec4 swellEast;    // its east (view space), w: number of components
	vec4 swellNorth;   // its north (view space)
	vec4 swellComp[SWELL_MAX];          // a [m], k [1/m], direction of travel east, north
	vec4 swellPhase[SWELL_MAX / 4];     // phases at the reference [rad]
	vec4 shelterPrm;   // sheltered water (shelter.glsl): sin, cos of the reference's latitude; 0.625 (wp^2 / g)^2 [1/m^2]; w: 1 on
	vec4 shelterUV[2]; // the fine and the coarse grid: the reference's texture coordinates, their change per radian of longitude, latitude (southwards)
	// the dust and smoke between a flaming vessel's flames and what they
	// light (ParticleSystem: flame_trans.comp; lights.glsl FlameOcc): the
	// box of its transmittance grid - centre (view space), w: the vessel's
	// id (its lights' spot.y; -1: none); the box's axes over its size (view
	// space: dot (p - centre, axis) + 0.5 in [0, 1] inside)
	vec4 flameOcc[4];
	// the camera exposure: x: how much far towns are held back (FarFlat); y: the pre-exposure P scene light is
	// written with (1 in the env probe and with ORBITER_VK_SCENE32), z: 1/P
	vec4 camera;
	// the light of the bodies in the sky other than the one
	// nearby - earthshine on the Moon, moonlight on the Earth: direction
	// (view space); irradiance (rgb) on a plate facing it (the terrain's:
	// PlanetLight is the nearby planet's and theirs together, for vessels)
	// w: the share of the stars' light (skyAmb) shown on the ground and on a
	// base: 1 near the ground, 0 from the air, where the wide dark ground
	// would count in the camera's metering and open it by stops (the Cape at night)
	vec4 skyBodyDir;
	// w: the picture style's floor of light (FloorLight)
	vec4 skyBodyLight;
	// the night sky's light - the stars and the Milky Way (SkyAmbient.h) - per
	// colour: xyz (2/3) of its dipole (view space), w its mean radiance
	vec4 skyAmb[3];
	vec4 probePos;     // the environment probe: its place (view space), w: 1/range [1/m]
	// the ground light of the lamps of the base nearby (LampMap; lights.glsl LampLight): its map's centre
	// (view space), w: 1/size [1/m] (0: none); its axes x, z (view space), w of the first: how far the lamps are on
	vec4 lampMap[3];
	vec4 down;         // to the centre of the body nearby (view space; planetDir is its light's direction), w: 1 = there is one, 2 = one with air
	LocalLight lights[MAX_LIGHTS];
	vec4 runways[MAX_RUNWAYS * 4]; // bases' runways with markings (Scene.h RunwayGpu; runway.glsl)
	vec4 pads[MAX_PADS * 3];       // their landing pads with markings (Scene.h PadGpu; pad.glsl)
	vec4 marks[MAX_MARKS * 3];     // [basebuilder] their roads and pieces' ground patches (Scene.h MarkGpu; mark.glsl)
} frame;

// the camera's pre-exposure (M3): scene light as it is written, P times its
// value, held below the half-float range (Scene::preExp). Every pass writing
// light into the scene image or into an image composited into it applies it
// once; multiplying passes (transmittance) don't
#include "preexp.glsl"
// what shines by itself and is lit evenly (a window, a lamp's glass), at a
// radiance r at its brightest: the share of it that is drawn. What would be
// shown more than HELD_WINDOW times white counts beyond that by the power
// HELD_POWER: with the camera open for the night a lit window, 1e4 times
// white, was a white hole in a wide fog - so its room is seen. One share for all of
// it: its detail keeps its contrast. (P 1: not the camera's picture. Scene::Held is the same)
const float HELD_WINDOW = 4.0, HELD_POWER = 0.1;
float HeldShare (float r)
{
	float shown = r * frame.camera.y * 4.0; // (white is P 0.25: Scene::PRE_EXP_WHITE)
	return frame.camera.y != 1.0 && shown > HELD_WINDOW ? pow (shown / HELD_WINDOW, HELD_POWER - 1.0) : 1.0;
}
// Towns far off, seen flat from dark ground with the camera open for the
// night: all their lamps, lit walls and streets were far over white, a solid
// band on the horizon. What is far and flat (FarFlat: 1; not a town seen from
// the air or from orbit) is held to so many times white (FarShare: white is
// the level a source of radiance r is held at, one share for all of a kind).
// The meter goes on by the light as it is: what is held back goes into the
// picture's alpha (over 1), histogram.comp adds it.
// camera.x: how much of it - all near the ground, whatever the exposure (or a
// town would change as the camera opens after a fire); higher up only with the
// camera open (Scene::FarHold: a city from the air stays as it was).
float FarFlat (float dist, float steep)
{
	return frame.camera.x * smoothstep (150.0, 600.0, dist) * (1.0 - smoothstep (60e3, 120e3, dist)) * (1.0 - smoothstep (0.03, 0.10, steep));
}
float FarShare (float r, float white, float flat_)
{
	float shown = r * frame.camera.y * 4.0;
	return frame.camera.y != 1.0 && flat_ > 0.0 && shown > white ? pow (shown / white, (HELD_POWER - 1.0) * flat_) : 1.0;
}
float FarMeter (vec3 held) { return min (dot (held, vec3 (0.2126, 0.7152, 0.0722)) * frame.camera.y, 3.0e4); }
vec3 PreExp (vec3 c) { return frame.camera.y != 1.0 ? PreExpCap (c * frame.camera.y) : c; } // (P 1: the probe, ORBITER_VK_SCENE32 - as it is)
vec4 PreExp (vec4 c) { return vec4 (PreExp (c.rgb), c.a); }
// share of the environment probe in the reflections at posView: it shows the
// surroundings of the focus vessel, not those of what is far from it
float ProbeShare (vec3 posView)
{
	return frame.probe.x > 0.5 ? 1.0 - smoothstep (0.25, 1.0, length (posView - frame.probePos.xyz) * frame.probePos.w) : 0.0;
}

// Relativistic view (the camera faster than 0.001 c): what the camera sees
// of a point at rest in the Solar System's frame at p (view space, relative
// to the camera) is the light it emitted, which the camera's motion
// aberrates towards the direction of motion and places at the distance D r
// (the emission event in the camera's frame; D: the Doppler factor). The
// camera's own vessel moves with it: seen as it is.
// A point behind a black hole (farther along its direction) is seen bent
// away from it: the point lens's primary image (weak field), at angle
// theta = (beta + sqrt (beta^2 + 4 thetaE^2)) / 2 from the hole, thetaE^2 =
// 4 M D_ls / (D_l D_s), at its distance (the sky through the hole's
// spacetime is traced, BlackHoleLens; objects are bent per vertex: their
// second image, inside the ring, left out)
vec3 LensImage (vec3 p)
{
	if (frame.lens.w <= 0.0) return p;
	vec3 h = frame.lens.xyz;
	float Dl = length (h), Ds = length (p);
	vec3 nh = h / Dl, np = p / Ds;
	float Dls = dot (p, nh) - Dl;
	if (Dls <= 0.0) return p;
	vec3 cr = cross (nh, np);
	float sb = length (cr), cb = dot (nh, np);
	if (sb < 1e-9) return p;
	float beta = atan (sb, cb);
	float tE2 = 4.0 * frame.lens.w * Dls / (Dl * Ds);
	float theta = 0.5 * (beta + sqrt (beta * beta + 4.0 * tE2));
	vec3 t = (np - nh * cb) / sb;
	return Ds * (nh * cos (theta) + t * sin (theta));
}

vec3 RelApparent (vec3 p)
{
	p = LensImage (p);
	if (frame.relBeta.w < 0.5 || distance (p, frame.relSelf.xyz) < frame.relSelf.w) return p;
	return RelApparentPos (p, frame.relBeta.xyz);
}
vec4 RelApparent (vec4 p) { return vec4 (RelApparent (p.xyz), p.w); }
// the sunlight on a surface at p (view space): on the camera's own vessel
// (moving with it), as it arrives in its frame: aberrated, Doppler shifted
bool RelOnSelf (vec3 p) { return frame.relBeta.w > 0.5 && distance (p, frame.relSelf.xyz) < frame.relSelf.w; }
vec3 SunDirAt (vec3 p) { return RelOnSelf (p) ? frame.relSunDir.xyz : frame.sunDir.xyz; }
vec3 SunColorAt (vec3 p) { return RelOnSelf (p) ? frame.relSunColor.rgb : frame.sunColor.rgb; }
// the direction (Solar System's frame) of what the camera sees in view direction d
vec3 RelTrueDir (vec3 d)
{
	return frame.relBeta.w < 0.5 ? d : RelTrueDirOf (d, frame.relBeta.xyz);
}

// ambient occlusion of opaque geometry (1: unoccluded); fragment shaders only
// the cities' road map: fine and coarse level (r: asphalt, g: pavement)
layout(set = FRAME_SET, binding = 9) uniform sampler2D cityMap[5]; // fine, coarse road map; far built-up map; the ground of a city's map near and wide (CityField)
#ifdef FRAME_AO
layout(set = FRAME_SET, binding = 3) uniform sampler2D aoMap;
// ray traced lighting visibility of prepass geometry (same size): sun,
// ambient occlusion, planet light; local lights 0..3
layout(set = FRAME_SET, binding = 6) uniform sampler2D rtVisMap;
layout(set = FRAME_SET, binding = 7) uniform sampler2D rtLightMap;
float AmbientOcclusion ()
{
	if (frame.aoParams.w > 0.5) return 1.0;
	if (frame.rt.x > 0.5) return texture(rtVisMap, gl_FragCoord.xy * frame.aoParams.xy).g;
	return texture(aoMap, gl_FragCoord.xy * frame.aoParams.xy).r;
}
// screen-space reflections (same size as the occlusion image): reflected
// radiance (rgb, premultiplied with a) and its confidence (a); ofs: offset [uv]
layout(set = FRAME_SET, binding = 5) uniform sampler2D ssrMap;
// (in scene units: the reflections are kept pre-exposed with this frame's P, SSR.cpp)
vec4 ScreenReflection (vec2 ofs) { return frame.probe.z > 0.5 ? texture(ssrMap, gl_FragCoord.xy * frame.aoParams.xy + ofs) * vec4 (vec3 (frame.camera.z), 1.0) : vec4(0.0); }
bool RTLighting () { return frame.rt.x > 0.5; }
// the local lights that may reach this fragment (bits; light_tiles.comp):
// its tile's, where it lies within the tile's depth range; else all
layout(std430, set = FRAME_SET, binding = 12) readonly buffer LightTiles { uvec4 lightTiles[]; };
uvec2 LightMask (float zView)
{
	if (frame.rt.z > 0.5) {
		ivec2 t = ivec2 (gl_FragCoord.xy) >> 4;
		uvec4 e = lightTiles[t.y * int (frame.rt.w) + t.x];
		if (zView >= uintBitsToFloat (e.z) && zView <= uintBitsToFloat (e.w)) return e.xy;
	}
	return uvec2 (0xffffffffu);
}
vec4 RTVisibility () { return texture(rtVisMap, gl_FragCoord.xy * frame.aoParams.xy); }
vec4 RTLightVisibility () { return texture(rtLightMap, gl_FragCoord.xy * frame.aoParams.xy); }
// the night sky's light (the stars, the Milky Way) on a white surface with
// normal N, less the part of the sky the planet nearby hides (its disc's
// share of the hemisphere, as PlanetLight's reach)
vec3 SkyAmbient (vec3 N)
{
	vec3 a = vec3(frame.skyAmb[0].w + dot(frame.skyAmb[0].xyz, N), frame.skyAmb[1].w + dot(frame.skyAmb[1].xyz, N),
	              frame.skyAmb[2].w + dot(frame.skyAmb[2].xyz, N));
	float s = frame.planetLight.w > 0.5 ? frame.planetDir.w : 0.0;
	float c = clamp((dot(N, frame.planetDir.xyz) + s) / (1.0 + s), 0.0, 1.0);
	return max(a, vec3(0.0)) * (1.0 - s * s * c * c);
}
// share of the daylight sky's light (frame.ambient) where the sun has set (mu:
// the sine of its height; dip: how far below the horizon it is still seen
// from there). The ambient is for the camera's height: from 10 km, with the
// sun still up there, the ground 3 degrees into the dusk was lit as by day
float TwilightShare (float mu, float dip)
{
	float x = max(-mu - dip - 0.005, 0.0); // (3 stops in the first degree after sunset, then 2.6 a degree)
	return exp2(-150.0 * x - 3.0 + 3.0 * exp(-100.0 * x));
}
// Dusk seen from the air. The ambient is the sky's at the camera: none until
// the camera itself has climbed into the sun, so that the ground lay black
// under the haze. TwilightSky: the light of the twilight sky on level ground
// (a tenth every 3 degrees after sunset, 30 lx at 3), somewhat less than
// makes it as bright as the haze above it; DuskAir: from which heights of the camera (above sea level [m]) - near
// the ground and from orbit it stays as it was
vec3 TwilightSky (float mu)
{
	return vec3(0.82, 0.98, 1.36) * (exp2(-7.4 + 67.0 * min(mu, 0.0)) * smoothstep(0.03, -0.02, mu));
}
// (q: a richer evening's sky, itself warm: atm.waterFx.w; brighter as the Sun
// sets, where the ambient goes with its disc: the ground had gone from light
// to dark within half a degree)
vec3 TwilightSky (float mu, float q)
{
	return TwilightSky(mu) * (1.0 + 2.5 * min(q, 1.0) * smoothstep(-0.045, 0.0, mu)) * (vec3(1.0) + min(q, 2.0) * vec3(0.16, 0.0, -0.17));
}
float DuskAir (float alt)
{
	return smoothstep(3000.0, 6000.0, alt) * (1.0 - smoothstep(20e3, 60e3, alt));
}
// ... with the picture style's sunsets (s: atm.waterFx.z) near the ground too,
// so that ground and ships stay readable under the glow
float DuskAir (float alt, float s)
{
	return DuskAir(alt) + s * (1.0 - smoothstep(3000.0, 6000.0, alt));
}
// the picture style's floor of light, so that the night side and what is in
// the shade stay readable: from above (up: the zenith) and more from the
// side of the sun, so that slopes keep their shape
vec3 FloorLight (vec3 N, vec3 up)
{
	if (frame.skyBodyLight.w <= 0.0) return vec3(0.0);
	vec3 h = frame.sunDir.xyz - up * dot(frame.sunDir.xyz, up);
	float x = max(dot(N, normalize(up + 0.9 * h)), 0.0);
	return vec3(0.92, 0.97, 1.07) * (frame.skyBodyLight.w * (0.15 + 0.85 * x * x));
}
// ... how much of it the ground takes under a sky (mu: the sine of the sun's
// height): none by day, and at night less than at dusk, when it lies dark
// under a sky still bright
float FloorInAir (float mu)
{
	// (seen from the air by night as at dusk, so that coasts and the land show: skyBodyDir.w, 1 near the ground)
	return smoothstep(0.06, -0.03, mu) * mix(0.5, mix(0.5, 0.12, frame.skyBodyDir.w), smoothstep(-0.08, -0.25, mu));
}
// light of the planet nearby on a surface with normal N (a large source:
// it reaches around the terminator of the surface)
vec3 PlanetLight (vec3 N)
{
	if (frame.planetLight.w < 0.5) return vec3(0.0);
	float s = frame.planetDir.w;
	float c = clamp((dot(N, frame.planetDir.xyz) + s) / (1.0 + s), 0.0, 1.0);
	return frame.planetLight.rgb * c * c;
}
#endif
