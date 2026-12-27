// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Surface material of mesh groups from the material parameters and the
// additional texture maps (set 3), shared by the scene and prepass shaders

// additional texture maps (MapSlot order); missing ones are not sampled
layout(set = 3, binding = 0) uniform sampler2D normMap;   // tangent-space normals (x: +u, y: +v)
layout(set = 3, binding = 1) uniform sampler2D rghnMap;   // smoothness (green)
layout(set = 3, binding = 2) uniform sampler2D metalMap;  // metalness (green)
layout(set = 3, binding = 3) uniform sampler2D emisMap;   // emission, added
layout(set = 3, binding = 4) uniform sampler2D specMap;   // specular colour, smoothness in alpha
layout(set = 3, binding = 5) uniform sampler2D reflMap;   // reflection colour and mask
layout(set = 3, binding = 6) uniform sampler2D translMap; // translucence (lit from behind)
layout(set = 3, binding = 7) uniform sampler2D transmMap; // transmittance (sun shining through)
layout(set = 3, binding = 8) uniform sampler2D detailMap; // tiling detail over the base texture (albedo x (0.5 + rgb))
layout(set = 3, binding = 9) uniform sampler2D detNormMap; // its relief: tangent-space normals, tiled the same way
const float CABIN_OPEN = 0.12, CABIN_MIRROR = 0.03, CABIN_WALL = 0.35; // a cabin (MAP_CABIN): the windows' share of the light about it, of
                                   // what its parts mirror (they face away from the windscreen), its walls' reflectance
const uint MAP_NORM = 1u, MAP_RGHN = 2u, MAP_METAL = 4u, MAP_EMIS = 8u,
           MAP_SPEC = 16u, MAP_REFL = 32u, MAP_TRANSL = 64u, MAP_TRANSM = 128u,
           MAP_DETAIL = 256u, MAP_DETNORM = 512u,
           MAP_OLDCABIN = 262144u, // (a draw's flag: an older ship's cockpit: marked for the meter, its panes hardly lit by its lamp)
           MAP_CABIN = 131072u, // (a draw's flag: a cabin's inside, lit by cabin lamps only)
           MAP_NIGHT = 65536u; // (a flag: the emission map lit at night only, VkTexture.h MAP_NIGHT_BIT)

// The detail map's texture coordinates for the base texture's uv: DETAIL_RATIO of its
// texels to one of the base's (VkTexture.h MAP_DETAIL), by the two textures' sizes
const float DETAIL_RATIO = 8.0;
#define DETAIL_UV_OF(det, baseTex, uv) ((uv) * (vec2 (textureSize (baseTex, 0)) / vec2 (textureSize (det, 0)) * DETAIL_RATIO))
#define DETAIL_UV(baseTex, uv) DETAIL_UV_OF (detailMap, baseTex, uv)

// Tangent frame from screen-space derivatives of position and texture
// coordinates (no per-vertex tangents needed): T along +u, B along +v
mat3 CotangentFrame (vec3 N, vec3 p, vec2 uv)
{
	vec3 dp1 = dFdx (p), dp2 = dFdy (p);
	vec2 duv1 = dFdx (uv), duv2 = dFdy (uv);
	vec3 dp2perp = cross (dp2, N), dp1perp = cross (N, dp1);
	vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
	vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
	float det = dot (dp1, dp2perp); // orientation of the solution
	float invmax = inversesqrt (max (max (dot (T, T), dot (B, B)), 1e-30));
	float sgn = det < 0.0 ? -1.0 : 1.0;
	return mat3 (T * (invmax * sgn), B * (invmax * sgn), N);
}

struct Material {
	vec3 N;             // shading normal (view space, towards the camera)
	float metal, rough;
	float reflectivity; // strength of environment reflections
	vec3 specTint;      // dielectric specular colour
	vec3 reflTint;      // colour of environment reflections
};

// pbr: metalness, roughness, reflectivity (material parameters). The maps
// sampled at uv; grad: at suv with gradients sdx, sdy instead, their normals
// turned by rot into uv's frame (a runway's slabs: runway.glsl)
#define MAT_SAMPLE(map) (grad ? textureGrad (map, suv, sdx, sdy) : texture (map, uv))
Material SurfaceMaterialS (vec3 normalView, vec3 posView, vec2 uv, uint maps, vec4 pbr,
	bool grad, vec2 suv, vec2 sdx, vec2 sdy, mat2 rot)
{
	Material m;
	vec3 N = normalize (normalView);
	if (dot (N, posView) > 0.0) N = -N; // double-sided surfaces
	if ((maps & MAP_NORM) != 0u) {
		// (z from x and y: two-channel maps such as BC5 have none)
		vec3 n;
		n.xy = MAT_SAMPLE (normMap).xy * 2.0 - 1.0;
		if (grad) n.xy = rot * n.xy;
		n.z = sqrt (max (0.0, 1.0 - dot (n.xy, n.xy)));
		vec3 Np = normalize (CotangentFrame (N, posView, uv) * n);
		if (all (equal (Np, Np))) N = Np; // degenerate texture coordinates: keep N
	}
	m.N = N;
	m.metal = pbr.x;
	m.rough = pbr.y;
	m.reflectivity = pbr.z;
	m.specTint = vec3 (1.0);
	if ((maps & MAP_SPEC) != 0u) {
		vec4 sp = MAT_SAMPLE (specMap);
		m.specTint = sp.rgb;
		m.rough = 1.0 - sp.a;
	}
	if ((maps & MAP_RGHN) != 0u) m.rough = 1.0 - MAT_SAMPLE (rghnMap).g;
	if ((maps & MAP_METAL) != 0u) m.metal = MAT_SAMPLE (metalMap).g;
	m.rough = clamp (m.rough, 0.04, 1.0);
	m.reflTint = vec3 (1.0);
	if ((maps & MAP_REFL) != 0u) {
		m.reflTint = MAT_SAMPLE (reflMap).rgb;
		m.reflectivity = 1.0; // the map masks the reflections per pixel
	} else if ((maps & (MAP_RGHN | MAP_METAL)) != 0u) {
		m.reflectivity = max (m.reflectivity, 1.0 - m.rough);
	}
	return m;
}

#undef MAT_SAMPLE

Material SurfaceMaterial (vec3 normalView, vec3 posView, vec2 uv, uint maps, vec4 pbr)
{
	return SurfaceMaterialS (normalView, posView, uv, maps, pbr, false, uv, vec2 (0.0), vec2 (0.0), mat2 (1.0));
}

// Specular antialiasing: normals that turn within a pixel (small parts, sharp edges, relief far away) make
// highlights that flicker as the view moves. The pixel's highlight is as wide as its normals' spread, so the
// spread is added to the roughness (the roughness squared is the GGX slope; Tokuyoshi and Kaplanyan 2019)
float RoughnessAA (vec3 N, float rough)
{
	vec3 dx = dFdx (N), dy = dFdy (N);
	float spread = min (0.318 * (dot (dx, dx) + dot (dy, dy)), 0.18);
	float a = rough * rough;
	return sqrt (sqrt (min (a * a + spread, 1.0)));
}

// Octahedral encoding of unit vectors
vec2 OctEncode (vec3 n)
{
	n /= abs (n.x) + abs (n.y) + abs (n.z);
	vec2 e = n.xy;
	if (n.z < 0.0) e = (1.0 - abs (n.yx)) * vec2 (n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
	return e;
}
