// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [relight] 2D sprites lit live (the classic panels: ART-SPEC v2). The colour
// page (base colour, alpha: coverage and the baked contact shadow) and, by the
// same coordinates, its maps: _norm (tangent-space normal stored as the parts
// kit's and the mesh clients' maps: x = +u, right; y = +v, DOWN the image; z to
// the viewer) and _rghn (R ambient occlusion, G smoothness - as the mesh shader reads
// it - B metalness, A the emission mask). The panel's frame: x right, y up, z towards the viewer, who
// looks straight on. The vertex colour carries (cos, sin) of the sprite's turn
// on the panel (clockwise on the screen) and its alpha. The reference of this
// model, line for line: Utils/PanelKit/lightmodel.py (keep the two the same).

#version 450

layout(set = 0, binding = 0) uniform sampler2D tex;
layout(set = 1, binding = 0) uniform sampler2D nrmMap;   // MAP_NORM
layout(set = 1, binding = 1) uniform sampler2D rghnMap;  // MAP_RGHN

layout(push_constant) uniform Params {
	vec2 scale;
	vec2 pad;
	vec4 ckey;
	uint mode;
	vec4 sun;      // xyz: unit direction to the sun; w: its irradiance
	vec4 sky;      // rgb: the sky's light from above; w: the cabin's light (all round)
	vec4 ground;   // rgb: the ground's light from below; w: emissive (1: masks glow)
	vec4 up;       // xyz: the local vertical
	vec4 flood;    // rgb: the panel's flood light (from above and in front)
} pc;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;

layout(location = 0) out vec4 outColor;

const float PI = 3.14159265;
const vec3 FLOOD_DIR = vec3 (0.0, 0.6, 0.8);
// the cockpit's window as metal and glass mirror it: up and over the pilot's head (towards the
// viewer), its light the sun's (with visibility) x WINDOW_W x max (0, R.w)^WINDOW_K. Face-on
// (R = V) it is faint: glass over a dial barely changes; edges turned up catch it.
const vec3 WINDOW_DIR = vec3 (0.0, 0.848, 0.530);
const float WINDOW_W = 1.5, WINDOW_K = 8.0;

float D_GGX (float nh, float a)
{
	float a2 = a * a;
	float d = nh * nh * (a2 - 1.0) + 1.0;
	return a2 / (PI * d * d);
}

float V_Smith (float nl, float nv, float a)
{
	float k = a * 0.5;
	return 0.25 / max ((nl * (1.0 - k) + k) * (nv * (1.0 - k) + k), 1e-4);
}

vec3 Fresnel (vec3 f0, float vh)
{
	return f0 + (1.0 - f0) * pow (1.0 - vh, 5.0);
}

// one light: its diffuse and specular parts (irradiance E, from L)
void Direct (vec3 n, vec3 L, vec3 E, vec3 diffuse, vec3 f0, float rough, float ao, inout vec3 d, inout vec3 s)
{
	float nl = dot (n, L);
	if (nl <= 0.0 || max (E.r, max (E.g, E.b)) <= 0.0) return;
	const vec3 V = vec3 (0.0, 0.0, 1.0);
	vec3 H = normalize (L + V);
	float nh = max (dot (n, H), 0.0), nv = max (n.z, 1e-3), vh = max (dot (V, H), 0.0);
	float a = max (rough * rough, 0.02);
	d += E * diffuse * nl * sqrt (ao);
	s += E * Fresnel (f0, vh) * D_GGX (nh, a) * V_Smith (nl, nv, a) * nl;
}

vec3 SoftClip (vec3 c)
{
	return mix (c, 0.8 + 0.2 * (1.0 - exp (-(c - 0.8) / 0.2)), step (vec3 (0.8), c));
}

void main ()
{
	vec2 halfTexel = 0.5 / vec2 (textureSize (tex, 0));
	vec2 uv = clamp (vUV, halfTexel, 1.0 - halfTexel);
	vec4 t = texture (tex, uv);                       // linear base colour, alpha
	vec2 nxy = texture (nrmMap, uv).rg * 2.0 - 1.0;
	nxy.y = -nxy.y;                                    // (stored y down the image: the panel's y is up)
	vec4 m = texture (rghnMap, uv);                    // AO, smoothness, metal, emission

	// the normal, turned with the sprite (its x and y turn clockwise on the screen: y is up)
	float c = vColor.r, sn = vColor.g;
	vec2 rxy = vec2 (nxy.x * c + nxy.y * sn, -nxy.x * sn + nxy.y * c);
	vec3 n = normalize (vec3 (rxy, sqrt (max (0.0, 1.0 - dot (nxy, nxy)))));

	float rough = clamp (1.0 - m.g, 0.04, 1.0), ao = m.r, metal = m.b;
	vec3 base = t.rgb;
	// clear glass (smooth, not metal, nearly transparent): no diffuse, only its Fresnel reflection;
	// its colour is not drawn (a tint cannot be blended), its alpha dims what lies behind
	float glass = step (0.9, m.g) * step (metal, 0.5) * (1.0 - smoothstep (0.15, 0.25, t.a));
	vec3 diffuse = base * (1.0 - metal) * (1.0 - glass);
	vec3 f0 = mix (vec3 (0.04), base, metal);

	vec3 d = vec3 (0.0), s = vec3 (0.0);
	Direct (n, normalize (pc.sun.xyz), vec3 (pc.sun.w), diffuse, f0, rough, ao, d, s);
	Direct (n, normalize (FLOOD_DIR), pc.flood.rgb, diffuse, f0, rough, ao, d, s);
	// the surround: sky above, ground below (a hemisphere each way), the cabin all round. Diffuse
	// takes it along the normal; the specular along the mirrored view (a rough metal still
	// mirrors its blurred surround: bare metal reads as metal out of the sun)
	vec3 up = normalize (pc.up.xyz);
	vec3 R = 2.0 * n.z * n - vec3 (0.0, 0.0, 1.0);
	float nu = dot (n, up), ru = dot (R, up);
	vec3 ambD = pc.sky.rgb * (0.5 + 0.5 * nu) + pc.ground.rgb * (0.5 - 0.5 * nu) + vec3 (pc.sky.w);
	vec3 ambS = pc.sky.rgb * (0.5 + 0.5 * ru) + pc.ground.rgb * (0.5 - 0.5 * ru) + vec3 (pc.sky.w)
	          + vec3 (pc.sun.w * WINDOW_W * pow (max (dot (R, WINDOW_DIR), 0.0), WINDOW_K));
	d += ao * diffuse * ambD;
	float nv = max (n.z, 0.0);   // (Fresnel of the surround: F0 face-on, stronger at grazing, damped by roughness)
	vec3 fa = f0 + (max (vec3 (1.0 - rough), f0) - f0) * pow (1.0 - nv, 5.0);
	s += ao * fa * ambS * (0.5 + 0.5 * (1.0 - rough));
	vec3 e = base * m.a * pc.ground.w * (1.0 - glass);

	// alpha: the coverage; the specular shows on clear glass too (alpha at least 0.02:
	// below it the cell is empty - a turned sprite's corners - and takes no light)
	float a = t.a * vColor.a;
	s *= smoothstep (0.01, 0.02, t.a);
	float sl = min (1.0, max (s.r, max (s.g, s.b)));
	float A = max (a, sl);
	vec3 col = A > 0.0 ? ((d + e) * a + s) / A : vec3 (0.0);
	outColor = vec4 (SoftClip (col), A);
}
