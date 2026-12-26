// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The fire of a crash after its fireball, and the column of smoke over it, as
// one volume (Fireball.cpp, CrashFires): burning fuel on the ground, its
// smoke rising from it, drawn along by the wind. Each parcel of smoke is
// told by the time it left the fire (te): how strong the fire was then,
// how high and how far downwind it is now, how wide it has spread. The
// billows are noise of that time, so that they rise with the smoke and grow
// as it spreads; the same at any frame rate, and frozen while paused.
// Column space: the fire's centre on the ground, x along the spill's long
// axis, y across it, z up [m]. Its grid follows the column: a cell is a
// share of the column's width where it is. The including shader defines
// CC_SET and CC_BINDING (the buffer)

struct ColumnParams { // must match FireballRenderer::ColParams
	mat4 toCol;    // view -> column space [m]
	vec4 centre;   // the fire's centre (view space), w: the fire's age t [s]
	vec4 boxMin;   // column space [m], w: its slab
	vec4 boxMax;   //   w: the march's steps, a factor
	vec4 size;     // the spill's half axes [m], the column's top [m], its opacity (0..1)
	vec4 rise;     // z = A ((1 + a / tau)^p - 1) at the age a: A [m], tau [s], p; how much it widens per metre risen
	vec4 wind;     // the wind (column space x, y) [m/s], how soon the smoke takes it on [s], the seed
	vec4 burn;     // when it began, until when the whole spill burns, until when its last pool does [s], how long its smoke lasts [s]
	vec4 light;    // the light of its flames on the smoke: where [m], how bright
	vec4 light2;   // the size of that [m], the finest octave's weight, the flames' height over the spill's half width, -
	vec4 pool[4];  // its last pools: where (the spill's half axes), radius (its half width), until when [s]
};

const uint CC_MAX = 2u;                       // columns per frame slot (FireballRenderer::MAX_COLUMNS)
const int CC_GX = 64, CC_GY = 64, CC_GZ = 128; // FireballRenderer::CX, CY, CZ
const float CC_REACH = 1.75;                   // the grid's half width, in the column's
const float CC_ZPOW = 1.7;                     // (its cells finer near the ground)

layout(set = CC_SET, binding = CC_BINDING, std430) readonly buffer ColumnBuffer {
	ColumnParams columns[];   // frame slot * CC_MAX + index
};

// the column at the height z: a parcel's age there, its speed, the column's
// centre and half axes
struct ColSlice {
	float age;     // [s]
	float w;       // [m/s] its rise
	float path;    // [m/s] its speed along its path
	vec2 c;        // [m]
	vec2 r;        // [m]
	vec2 wd;       // the direction the wind draws it out along (in the half axes' units)
	float stretch; // its horizontal section along that, over a round one's
};
ColSlice ColAt (ColumnParams P, float z)
{
	ColSlice s;
	z = max (z, 0.0);
	float q = 1.0 + z / P.rise.x;
	s.age = P.rise.y * (pow (q, 1.0 / P.rise.z) - 1.0);
	s.w = P.rise.x * P.rise.z / P.rise.y * pow (1.0 + s.age / P.rise.y, P.rise.z - 1.0);
	float e = exp (-s.age / P.wind.z);
	s.c = P.wind.xy * (s.age - P.wind.z * (1.0 - e));
	vec2 u = P.wind.xy * (1.0 - e);
	float ul = length (u);
	s.path = sqrt (s.w * s.w + ul * ul);
	// (drawn in over the flames by the air they pull in, then widening)
	float neck = 1.0 - 0.42 * smoothstep (0.0, 1.1, z / P.size.y) * exp (-0.3 * z / P.size.y);
	s.r = P.size.xy * neck + P.rise.w * z;
	s.wd = ul > 0.01 ? normalize (u / s.r) : vec2 (1.0, 0.0);
	s.stretch = min (s.path / s.w, 2.5);
	return s;
}
// a point's place in the column's section (1: its edge)
vec2 ColSection (ColSlice s, vec2 xy)
{
	vec2 q = (xy - s.c) / s.r;
	return q - s.wd * (dot (q, s.wd) * (1.0 - 1.0 / s.stretch));
}
vec2 ColUnsection (ColSlice s, vec2 q)
{
	q += s.wd * (dot (q, s.wd) * (s.stretch - 1.0));
	return s.c + q * s.r;
}
float ColZ (ColumnParams P, float w) { return P.size.z * pow (w, CC_ZPOW); }
float ColW (ColumnParams P, float z) { return pow (clamp (z / P.size.z, 0.0, 1.0), 1.0 / CC_ZPOW); }
// texture coordinates in slab k of a stacked grid of nz cells a slab
vec3 ColCoord (vec2 q, float w, float k, float nz)
{
	return vec3 (clamp (q / CC_REACH * 0.5 + 0.5, 0.0, 1.0), (k * nz + clamp (w * nz, 0.5, nz - 0.5)) / (nz * float (CC_MAX)));
}

// the strength of the whole spill's fire for the parcel that left it at te:
// 1 while it burns, down to its last pools
float ColMain (ColumnParams P, float te) { return 1.0 - smoothstep (P.burn.y, 2.2 * P.burn.y, te); }
float ColPool (ColumnParams P, int i, float te) { return 1.0 - smoothstep (0.45, 1.0, te / P.pool[i].w); }

// the noise's coordinates: along the column the time a parcel left, at the
// scale of the column's width there; as it widens, one level of the
// billows' size gives way to the next, twice as large
struct ColNoise { vec3 a, b; float wa, wb; };
ColNoise ColNoiseAt (ColumnParams P, ColSlice s, vec2 q, float te)
{
	float b = min (s.r.x, s.r.y) / s.path; // [s] the column's half width, in time
	// (its middle rises faster than its edge: the billows arched)
	te += 0.45 * b * (1.0 - min (dot (q, q), 1.6));
	float L = log2 (b), i = floor (L), f = L - i;
	vec2 qr = q * (s.r / min (s.r.x, s.r.y)); // (a long spill: more billows along it, not longer ones)
	ColNoise n;
	n.a = vec3 (qr, te * exp2 (-i)) + fract (vec3 (0.317, 0.571, 0.823) * (i + 9.0) * 1.7 + P.wind.w);
	n.b = vec3 (qr, te * exp2 (-i - 1.0)) + fract (vec3 (0.317, 0.571, 0.823) * (i + 10.0) * 1.7 + P.wind.w);
	// (at one point both: about the same size, their features joined over a third of the way)
	float m = smoothstep (0.3, 0.7, f);
	n.wa = 1.0 - m, n.wb = m;
	float k = inversesqrt (n.wa * n.wa + n.wb * n.wb);
	n.wa *= k, n.wb *= k;
	return n;
}
