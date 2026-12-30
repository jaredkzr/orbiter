// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Planet surface tiles (fragment shader body: tile.frag, and tile_fp64.frag
// with the procedural terrain detail)

#define FRAME_AO
#include "frame.glsl"

#include "shadow.glsl"
#include "lights.glsl"

layout(set = 1, binding = 0) uniform sampler2D surfTex;
layout(set = 2, binding = 0) uniform sampler2D maskTex;

layout(push_constant) uniform Tile {
	mat4 modelView;
	vec4 surfUV;
	vec4 maskUV;
	vec4 params;
	vec4 detail;
	vec4 morph;
	vec4 vessel;
	ivec4 refI;    // terrain detail: the tile's reference point d0 R [m], integer part (xyz)
	vec4 refF;     // ... fraction (xyz); w: the planet's radius R [m]
	vec4 refRel;   // d0 (R + h0) relative to the camera, planet frame (xyz); w: R + h0 [m]
	vec4 tracks;   // ground tracks on the tile: first head, number of heads; w: the kind of world for the ground materials (groundmat.glsl; 0: none)
} tile;

// ground tracks (GroundTracks.h), view space; or the head of a run of them
// (a: centre and radius of what they shade, b: first entry, number)
struct TrackSeg {
	vec4 a;  // start; w: half width [m]
	vec4 b;  // end; w: depth [m]
	vec4 up; // surface normal; w: 0 track, 1 imprint
};
layout(std430, set = 0, binding = 8) readonly buffer Tracks { TrackSeg seg[]; } tracks;

layout(location = 0) in vec3 vPosView;
layout(location = 1) in vec3 vNormalView;
layout(location = 2) in vec2 vUV;
layout(location = 3) in vec3 vDetailA;
layout(location = 4) in float vMorph;

layout(location = 0) out vec4 outColor;

#define ATM_SET 3
#include "atmosphere.glsl"
#include "brdf.glsl"
#ifdef TERRAIN_DETAIL
#include "terraindetail.glsl"
#include "groundmat.glsl"
#endif

// Periodic value noise (period in cells), for patterns anchored to the
// 1 km-snapped origin (cell sizes divide 1 km)
float Hash (ivec3 c)
{
	uint h = uint(c.x) * 73856093u ^ uint(c.y) * 19349663u ^ uint(c.z) * 83492791u;
	h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
	return float(h & 0xffffu) / 65535.0;
}

float ValueNoise (vec3 p, float cell, int period)
{
	vec3 q = p / cell;
	ivec3 i = ivec3(floor(q));
	vec3 f = fract(q);
	f = f * f * (3.0 - 2.0 * f);
	float n[8];
	for (int k = 0; k < 8; k++) {
		// % is undefined for negative operands in GLSL: wrap explicitly
		ivec3 c = i + ivec3(k & 1, (k >> 1) & 1, k >> 2);
		c = c - period * ivec3(floor(vec3(c) / float(period)));
		n[k] = Hash(c);
	}
	return mix(mix(mix(n[0], n[1], f.x), mix(n[2], n[3], f.x), f.y),
	           mix(mix(n[4], n[5], f.x), mix(n[6], n[7], f.x), f.y), f.z);
}

// ValueNoise (x) and its gradient (yzw, per metre)
vec4 ValueNoiseD(vec3 p, float cell, int period)
{
	vec3 q = p / cell;
	ivec3 i = ivec3(floor(q));
	vec3 f = fract(q);
	vec3 u = f * f * (3.0 - 2.0 * f), du = 6.0 * f * (1.0 - f);
	float n[8];
	for (int k = 0; k < 8; k++) {
		ivec3 c = i + ivec3(k & 1, (k >> 1) & 1, k >> 2);
		c = c - period * ivec3(floor(vec3(c) / float(period)));
		n[k] = Hash(c);
	}
	float k1 = n[1] - n[0], k2 = n[2] - n[0], k3 = n[4] - n[0];
	float k4 = n[0] - n[1] - n[2] + n[3], k5 = n[0] - n[2] - n[4] + n[6], k6 = n[0] - n[1] - n[4] + n[5];
	float k7 = -n[0] + n[1] + n[2] - n[3] + n[4] - n[5] - n[6] + n[7];
	float v = n[0] + k1 * u.x + k2 * u.y + k3 * u.z + k4 * u.x * u.y + k5 * u.y * u.z + k6 * u.z * u.x + k7 * u.x * u.y * u.z;
	vec3 g = du * vec3(k1 + k4 * u.y + k6 * u.z + k7 * u.y * u.z,
	                   k2 + k5 * u.z + k4 * u.x + k7 * u.z * u.x,
	                   k3 + k6 * u.x + k5 * u.y + k7 * u.x * u.y);
	return vec4(v, g / cell);
}

#include "surfdetail.glsl"
#include "ocean.glsl"

#include "tilewater.glsl"
#include "skylut.glsl"
layout(set = ATM_SET, binding = 11) uniform sampler2D skyViewLut; // (its light)

// Tracks of wheels and imprints of gear: a groove with raised edges (the
// nearest segment), the tyres' tread across it, the disturbed soil a
// little darker
void TrackShading(vec3 P, inout vec3 N, inout vec3 base)
{
	int first = int(tile.tracks.x), count = int(tile.tracks.y);
	if (count <= 0) return;
	float best = 1.8;
	vec3 off = vec3(0.0), dir = vec3(0.0);
	float along = 0.0;
	TrackSeg s;
	// scorch marks overlap: blended (the darkest burn, the craters' slopes
	// added), not the nearest alone (seams where one meets the next)
	float burnMax = 0.0, haloMax = 0.0;
	vec3 scorchGrad = vec3(0.0);
	// (runs of segments, each with the sphere it shades: a tile driven about on
	// holds thousands, a pixel is near a few)
	for (int r = 0; r < count; r++) {
	vec4 run = tracks.seg[first + r].a, rng = tracks.seg[first + r].b;
	vec3 dr = P - run.xyz;
	if (dot(dr, dr) > run.w * run.w) continue;
	for (int i = int(rng.x), end = int(rng.x) + int(rng.y); i < end; i++) {
		TrackSeg c = tracks.seg[i];
		vec3 up = c.up.xyz;
		vec3 ab = c.b.xyz - c.a.xyz, ap = P - c.a.xyz;
		ab -= up * dot(ab, up), ap -= up * dot(ap, up);
		float L2 = dot(ab, ab);
		float t = L2 > 1e-8 ? clamp(dot(ap, ab) / L2, 0.0, 1.0) : 0.0;
		vec3 o = ap - ab * t;
		float x = length(o) / c.a.w;
		if (c.up.w > 2.5) {
			// blast halo (an airless body: a burst's gas swept the regolith -
			// lighter, smoother ground, brightest in a ring, in faint rays)
			if (x >= 1.15) continue;
			float hw = c.a.w;
			vec3 lat = x > 1e-4 ? o / (x * hw) : vec3(0.0);
			vec3 ref = normalize(abs(up.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0));
			float ang = atan(dot(lat, cross(up, ref)), dot(lat, ref));
			float rays = 0.75 + 0.15 * sin(ang * 11.0 + 1.3 * hw) + 0.1 * sin(ang * 23.0 + 2.1 * hw);
			float h = smoothstep(0.1, 0.45, x) * (1.0 - smoothstep(0.75, 1.1, x)) * rays + 0.35 * (1.0 - smoothstep(0.0, 0.5, x));
			haloMax = max(haloMax, h);
			continue;
		}
		if (c.up.w > 1.5) {
			if (x >= 1.8) continue;
			// scorch mark: blackened ground, most at its centre, its rim
			// irregular (a few lobes, by the direction; phases from its size)
			// and soft, a shallow crater with a low rim
			float hw = c.a.w, depth = c.b.w;
			vec3 lat = x > 1e-4 ? o / (x * hw) : vec3(0.0);
			vec3 ref = normalize(abs(up.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0));
			float ang = atan(dot(lat, cross(up, ref)), dot(lat, ref));
			float rag = 0.12 * sin(ang * 2.0 + 1.7 * hw) + 0.08 * sin(ang * 3.0 + 2.9 * hw) + 0.05 * sin(ang * 5.0 + 4.3 * hw)
				+ 0.025 * sin(ang * 9.0 + 6.1 * hw);
			burnMax = max(burnMax, 1.0 - smoothstep(0.2 + rag, 1.0 + rag, x));
			float qc = max(1.0 - x * x, 0.0);
			float ec = exp(-pow((x - 1.05) / 0.25, 2.0));
			float dh = 4.0 * x * qc * 0.5 - 0.3 * ec * 2.0 * (x - 1.05) / 0.0625;
			vec3 g = lat * (depth * dh / hw);
			scorchGrad += g - up * dot(g, up);
			continue;
		}
		if (x < best) {
			best = x, off = o, s = c;
			dir = L2 > 1e-8 ? ab / sqrt(L2) : vec3(0.0);
			along = L2 > 1e-8 ? dot(ap, dir) : 0.0;
		}
	}
	}
	if (haloMax > 0.0) base *= 1.0 + 1.6 * haloMax; // (the lit regolith compresses it: at 0.55 it could not be seen from above, 3 a white disc)
	if (burnMax > 0.0 || dot(scorchGrad, scorchGrad) > 0.0) {
		base *= mix(1.0, 0.1, burnMax * (0.7 + 0.3 * burnMax));
		vec3 g = scorchGrad - N * dot(scorchGrad, N);
		N = normalize(N - g);
	}
	if (best >= 1.8) return;
	float x = best, hw = s.a.w, depth = s.b.w;
	vec3 lat = x > 1e-4 ? off / (x * hw) : vec3(0.0);
	// profile [depths]: groove -(1 - x^2)^2, edges pushed up beside it
	float q = max(1.0 - x * x, 0.0);
	float e = exp(-pow((x - 1.2) / 0.3, 2.0));
	float dhdx = 4.0 * x * q - 0.35 * e * 2.0 * (x - 1.2) / 0.09;
	vec3 grad = lat * (depth * dhdx / hw);
	// tread across the track (faded out when finer than the pixels)
	float px = length(P) * 2.0 * atm.misc.z / max(frame.jitter.w, 1.0);
	if (s.up.w < 0.5 && x < 1.0) {
		const float PERIOD = 0.08;
		float w = (1.0 - smoothstep(0.004, 0.012, px)) * smoothstep(1.0, 0.7, x);
		grad += dir * (0.25 * depth * w * 6.2832 / PERIOD * cos(along * 6.2832 / PERIOD));
	}
	vec3 up = s.up.xyz;
	grad -= up * dot(grad, up);
	grad -= N * dot(grad, N);
	N = normalize(N - grad);
	base *= 1.0 - 0.15 * q; // (disturbed soil, darker)
}

#include "tilecity.glsl"

// Texture gradients towards the poles: the textures' texels (equal steps
// of longitude and latitude) narrow to slivers, cos(lat) as wide as they are
// long; the columns' own noise showed as streaks along the meridians. The
// footprint is widened east-west to at least one texel's length (in metres)
// north-south, which the anisotropic filter averages (at once, the mip levels
// further on). cos(lat): the ratio of the surface's change along u (longitude)
// to v (latitude), from the screen derivatives (a tile spans equal angles).
vec2 polarGx, polarGy;
bool polarDone = false;
void PolarGradients(vec2 uvT, vec2 hs)
{
	vec2 gx = dFdx(uvT), gy = dFdy(uvT);
	polarGx = gx, polarGy = gy, polarDone = true;
	vec3 px = dFdx(vPosView), py = dFdy(vPosView);
	vec2 ux = dFdx(vUV), uy = dFdy(vUV);
	float det = ux.x * uy.y - uy.x * ux.y;
	if (abs(det) < 1e-20) return;
	vec3 dPdu = (px * uy.y - py * ux.y) / det, dPdv = (py * ux.x - px * uy.x) / det;
	float lv = length(dPdv);
	if (lv <= 0.0) return;
	float c = clamp(length(dPdu) / lv, 1e-3, 1.0);
	float w = smoothstep(0.5, 0.25, c); // (from 60 degrees on: none at lower latitudes)
	if (w <= 0.0) return;
	float su = max(abs(gx.x), abs(gy.x)), sv = max(max(abs(gx.y), abs(gy.y)), 2.0 * hs.y);
	polarGx = mix(gx, vec2(max(su, sv / c), 0.0), w);
	polarGy = mix(gy, vec2(0.0, sv), w);
}
vec2 PolarGradX(vec2 uvT, vec2 hs) { if (!polarDone) PolarGradients(uvT, hs); return polarGx; }
vec2 PolarGradY(vec2 uvT, vec2 hs) { if (!polarDone) PolarGradients(uvT, hs); return polarGy; }

#include "tilecloud.glsl"

// About an airless body's poles the textures show the shadows of the days
// they were photographed on (PolarAlbedo.h): near by, where the terrain has
// relief of its own as fine, the middle latitudes' colour in their place
// (from 60 to 80 degrees); gradually with the size of a pixel on the ground,
// for from orbit the photographs' craters are finer than the tiles' relief.
vec3 PolarAlbedo(vec3 base)
{
	vec3 p = mat3(atm.viewToPlanet) * vPosView + atm.camPos.xyz;
	float r = length(p), s = p.y / r;
	int which = int(atm.polarAlb.w + 0.5);
	if (abs(s) < 0.866 || (which & (s > 0.0 ? 1 : 2)) == 0) return base;
	float f = smoothstep(60.0, 80.0, degrees(asin(min(abs(s), 1.0))));
	float fp = length(vPosView) * 2.0 * atm.misc.z / max(frame.jitter.w, 1.0) / r; // [rad]
	f *= 1.0 - smoothstep(log(4e-5), log(2.6e-4), log(max(fp, 1e-9))); // (the Moon: 70 to 450 m)
	return pow(mix(pow(max(base, 0.0), vec3(1.0 / 2.2)), pow(atm.polarAlb.rgb, vec3(1.0 / 2.2)), f), vec3(2.2));
}

void main()
{
	vec3 N = normalize(vNormalView);
	vec3 Ng = N; // (geometric: water, night side)
	vec3 L = frame.sunDir.xyz;
	// clamp to the texel centres at the tile edges (the tiles' sampler clamps
	// there too: the footprint widened towards the poles, about a hundred
	// texels east-west, wrapped round to the tile's far edge and showed as a
	// band along every tile edge)
	vec2 hs = 0.5 / vec2(textureSize(surfTex, 0));
	vec2 uvT = clamp(vUV * tile.surfUV.zw + tile.surfUV.xy, hs, 1.0 - hs);
	vec4 bt = textureGrad(surfTex, uvT, PolarGradX(uvT, hs), PolarGradY(uvT, hs));
	vec3 base = bt.rgb;
	// procedural worlds: the surface tile's alpha is the ground share of the site materials (ProcSurface.cpp)
	float siteG = (SITE_MATERIALS && atm.sitePrm.x > 0.5 && tile.params.z < 0.5) ? bt.a : 0.0;
	float cloudA = 0.0, cloudA0 = 0.0, cloudH = 0.0; // (a cloud layer: its opacity, with detail where magnified; without)
	if (tile.params.z > 0.5) {
		float w = CloudLayerMagnification(uvT);
		vec4 c = texture(surfTex, uvT);
		if (w > 0.0) {
			vec4 cs = TexBSpline(surfTex, uvT);
			c = mix(c, cs, w);
			base = mix(base, cs.rgb, w);
		}
		vec3 pc = mat3(atm.viewToPlanet) * vPosView + atm.camPos.xyz;
		cloudA0 = c.a;
		float pxC = max(length(dFdx(pc)), length(dFdy(pc)));
		cloudA = atm.misc.x > 0.5 ? CloudLayerDetail(c.a, pc, pxC, cloudH) : c.a;
	}
	if (atm.polarAlb.w > 0.5 && tile.params.z < 0.5) base = PolarAlbedo(base);
	if (tile.params.z < 0.5 && atm.surfPrm.x != 1.0) // (the textures' colour tints, per planet)
		base = max(mix(vec3(dot(base, vec3(0.2126, 0.7152, 0.0722))), base, atm.surfPrm.x), 0.0);
	// procedural detail below the textures' resolution (terrain only)
	float detailSky = 1.0; // (sky visibility of the stones)
	float detailShadow = 1.0; // (shadows of the procedural craters)
	vec3 cityLight = vec3(0.0); // (street lamps)
	float cityCover = 0.0;
	float playa = 0.0; // (dry lake factor of the terrain detail)
	float siteSmooth = 0.0; // (smooth site materials: damps the grain like a playa)
	if (tile.params.z < 0.5) {
#ifdef TERRAIN_DETAIL
		float land = 1.0; // (no stones on water: the mask's alpha)
		float citySd, cityMapW = PartOn(128) ? CityWater(vPosView, citySd) : 0.0; // (a city's map knows its water better)
		if (tile.params.x > 0.5) {
			vec2 hmL = 0.5 / vec2(textureSize(maskTex, 0));
			vec2 muvL = vUV * tile.maskUV.zw + tile.maskUV.xy;
			float sdL = MaskSd(texture(maskTex, clamp(muvL, hmL, 1.0 - hmL)).a);
			land = smoothstep(-0.2, 0.2, sdL);
			if (cityMapW > 0.0) {
				float ec = 0.3 + length(vPosView) * atm.misc.z / max(frame.jitter.w, 1.0);
				land = mix(land, smoothstep(-ec, ec, citySd), cityMapW);
			}
			// the shore (F1): wet sand where the swash runs up, the sea's shallows (procedural seas)
			// (the mask's texel [m] from derivatives: tile.params is uniform, so is this branch)
			vec2 msz = vec2(textureSize(maskTex, 0));
			vec2 ma = dFdx(muvL) * msz, mb = dFdy(muvL) * msz;
			float texML = sqrt(length(cross(dFdx(vPosView), dFdy(vPosView))) / max(abs(ma.x * mb.y - ma.y * mb.x), 1e-12));
			if (atm.coastPrm.x > 0.0 && atm.coastPrm.z > 0.0 && abs(sdL) < atm.coastPrm.z && cityMapW < 0.5) {
				float dM = sdL * texML; // [m], + land
				float fpL = length(vPosView) * 2.0 * atm.misc.z / max(frame.jitter.w, 1.0);
				waterShare = SeaShelter(vPosView); // (no swash in sheltered water)
				float Ww = mix(2.0, atm.coastPrm.x, waterShare);
				float icy = smoothstep(0.0, 0.06, (base.b - base.r) / max(max(base.r, max(base.g, base.b)), 1e-3)); // (snow, ice: not wetted)
				float wet = smoothstep(-0.05 * Ww, 0.05 * Ww, dM) * (1.0 - smoothstep(0.55 * Ww, Ww, dM)) * (1.0 - smoothstep(1.0, 3.0, fpL / Ww)) * (1.0 - icy) * ShelterSurf();
				// (not along canals, ditches and ponds: no swash there, as no surf)
				if (wet > 0.0) wet *= OpenWater(clamp(muvL, hmL, 1.0 - hmL), texML, hmL, max(ShoreBandWidth(texML), 2.0 * Ww));
				base *= mix(vec3(1.0), vec3(0.6, 0.6, 0.64), wet);
				if (atm.coastPrm.y > 0.5 && dM < 0.0) {
					// (the sediment of the surf zone seen through the water, fading within about 60 m: no
					// farther, as the field knows only the coast within its own tile: a far reach showed
					// the tiles' borders)
					float sh = 0.5 * exp(dM / 60.0);
					base = mix(base, atm.ground.rgb * vec3(0.55, 0.75, 0.72), sh);
				}
			}
		}
		// the playas' colour (the core's weight per vertex: also on the tiles without detail shading)
		if (atm.playaPrm.x > 0.5 && !(SITE_MATERIALS && atm.sitePrm.x > 0.5) && vDetailA.z > 0.0) {
			float salt = PlayaSalt(normalize(mat3(atm.viewToPlanet) * vPosView + atm.camPos.xyz));
			base = mix(base, PlayaColour(base, salt), clamp(vDetailA.z, 0.0, 1.0) * land);
		}
		if (tile.refF.w > 0.0) detPixel = DetPixelPoint(vPosView, detPixelD);
		if (PartOn(8192)) TerrainDetailShading(vPosView, N, base, vDetailA, detailShadow, land, detailSky, playa, siteG, siteSmooth);
		// the pack ice of a procedural ocean world: land in the mask, flat at the sea level (the core's
		// sea gate holds the detail's fade at 0 there)
		if (atm.coastPrm.w > 0.5) SeaIceShading(vPosView, N, base, land * (1.0 - smoothstep(0.1, 0.5, vDetailA.y)));
		// (on the ground as its texture and relief have it, under streets and tracks)
		if (PartOn(16384)) siteSmooth = max(siteSmooth, 0.95 * GroundMaterials(vPosView, N, base, land, playa, clamp(vDetailA.y, 0.0, 1.0), detailShadow, detailSky));
#endif
		if (PartOn(128)) cityLight = CityGround(vPosView, base, cityCover);
		if (PartOn(128)) { // (a city's water is level, also over the step at the height data's own shore, the bank inside its edge aside)
			float sdW, onMap = CityWater(vPosView, sdW);
			if (onMap > 0.5 && sdW < 0.0) N = Ng = normalize((mat3(atm.viewToPlanet) * vPosView + atm.camPos.xyz) * mat3(atm.viewToPlanet));
		}
		if (cityFlat > 0.0) N = normalize(mix(N, Ng, 0.85 * cityFlat)), detailShadow = mix(detailShadow, 1.0, cityFlat), detailSky = mix(detailSky, 1.0, cityFlat);
#ifdef TERRAIN_DETAIL
		// (a river in a town: its photograph is mixed with the banks', tan as the ground)
		// (with the far buildings the map's waters reach much farther: the photograph's own colour
		// there, reached before the map ends)
		if (cityHere > 0.0) {
			float own = CityFarOn() ? smoothstep(3500.0, 11000.0, length(vPosView)) : 0.0;
			base = mix(base, min(base, mix(vec3(0.050, 0.066, 0.056), vec3(0.12, 0.17, 0.17), own)), cityHere * (1.0 - land));
		}
#endif
		if (PartOn(256)) TrackShading(vPosView, N, base);
		if (PartOn(64)) SurfaceDetail(vPosView, length(vPosView), N, base, max(playa, siteSmooth));
#ifdef TERRAIN_DETAIL
		// mottling at 16-256 m (T1): weaker on Earth (its textures vary at those scales) and with the
		// site materials (their patches); not on the water
		if (tile.detail.w > 0.5 && atm.detail.x > 0.5) {
			float distT = length(vPosView);
			float fpT = distT * 2.0 * atm.misc.z / max(frame.jitter.w, 1.0) / max(abs(dot(vPosView / distT, Ng)), 0.1);
			float ampT = (atm.detail.x > 2.5 ? 0.25 : 0.9) * (atm.sitePrm.x > 0.5 ? 0.5 : 1.0) * (1.0 - 0.6 * playa);
			base *= mix(1.0, DetFarMottle(vPosView, fpT, ampT), land);
		}
#endif
	} else if (dot(vPosView, N) < 0.0) {
		// cloud tops seen from above: relief from the cloud's density
		// (thicker clouds are taller), shading their sides (surface gradient
		// bump mapping from the screen-space derivatives); the detail's
		// relief less, and no slope steeper than 45 degrees: at full
		// strength the puffs read as cobblestones
		float h = 4000.0 * mix(cloudA0, cloudA, 0.25) + 2500.0 * cloudH;
		vec3 sx = dFdx(vPosView), sy = dFdy(vPosView);
		vec3 r1 = cross(sy, N), r2 = cross(N, sx);
		float det = dot(sx, r1);
		if (abs(det) > 1e-9) {
			vec3 grad = (dFdx(h) * r1 + dFdy(h) * r2) / det;
			N = normalize(N - grad / (1.0 + length(grad)));
		}
	}
	float ndl = dot(N, L);
	bool hasAtm = atm.misc.x > 0.5;
	vec3 sunT = vec3(tile.morph.z); // (eclipses)
	vec3 pPlanet = vec3(0.0), dPlanet = vec3(0.0);
	float viewDist = length(vPosView); // (through the air)
	if (hasAtm) {
		pPlanet = mat3(atm.viewToPlanet) * vPosView + atm.camPos.xyz;
		dPlanet = normalize(mat3(atm.viewToPlanet) * vPosView);
		// (far out a tile spans up to a quarter of the globe, and between its mesh's points the flat facets
		// lie up to 500 m under the sea: the air over it, thicker there, drew them as stripes)
		float far = smoothstep(5e5, 1.5e6, viewDist);
		if (far > 0.0 && length(pPlanet) < atm.radii.x) { // (the point of the sphere on the same line of sight)
			float b = dot(atm.camPos.xyz, dPlanet);
			vec3 q = atm.camPos.xyz - dPlanet * b; // (its nearest to the centre)
			float h2 = atm.radii.x * atm.radii.x - dot(q, q);
			if (h2 > 0.0) viewDist = mix(viewDist, -b - sqrt(h2), far), pPlanet = atm.camPos.xyz + dPlanet * viewDist;
		}
		// terrain under the clouds (and, under an overcast, the haze's light from about the sun)
		sunT = tile.params.z < 0.5 ? SurfaceSunlight(pPlanet) : SunTransmittance(pPlanet);
	}
	if (tile.params.z > 0.5) {
		// (white clouds under a high sun: photographs are balanced to the
		// sunlight through the air, whose lack of green - ozone - showed as
		// pink from space; a low sun keeps its colours)
		float mu = dot(normalize(pPlanet), atm.sunDir.xyz);
		sunT = mix(sunT, vec3(dot(sunT, vec3(0.2126, 0.7152, 0.0722))), 0.8 * smoothstep(0.1, 0.45, mu));
	}
	vec3 sunAtm = sunT; // (before the shadows)
	// terrain receives shadows: ray traced, or from the shadow maps
	bool rtVis = RTLighting() && tile.params.z < 0.5;
	vec4 lv = rtVis ? RTLightVisibility() : vec4(1.0);
	if (tile.params.z < 0.5) sunT *= (rtVis ? RTVisibility().x : SunShadow(vPosView, N)) * detailShadow;
	// (no sunlight with the sun below the ground's own horizon, Ng: the
	// detail's facets - stones tilted towards a sun 40 degrees down - were lit
	// at night on airless bodies, specks some 10^4 times the earthshine)
	if (tile.params.z < 0.5) sunT *= smoothstep(-0.02, 0.01, dot(Ng, L));
	float ao = tile.params.z < 0.5 ? AmbientOcclusion() : 1.0; // clouds are not in the prepass
	if (cityWaterW > 0.5 && cityWaterSd < -12.0) ao = 1.0; // (a city's open water)
	float aoDirect = mix(1.0, ao, frame.aoParams.z); // contact darkening in direct light too
	// the night side gets no skylight: only a fraction of the ambient level
	// remains (moon and starlight)
	float ambNight = tile.params.z < 0.5 ? mix(0.15, 1.0, smoothstep(-0.25, 0.0, dot(Ng, L))) : 1.0;
	// regolith of airless bodies: no limb darkening, opposition surge
	float sunRefl = int(atm.detail.x + 0.5) == DETAIL_AIRLESS && tile.params.z < 0.5
		? RegolithReflectance(N, L, normalize(-vPosView), Ng) : max(ndl, 0.0);
	if (hasAtm) { // (clouds: at their height)
		float r = length(pPlanet);
		ambNight *= TwilightShare(dot(pPlanet, atm.sunDir.xyz) / r, tile.params.z < 0.5 ? 0.0 : sqrt(2.0 * max(r / atm.radii.x - 1.0, 0.0)));
	}
	// under an overcast: the sky-shaped ambient (C3), dimmer towards the ground below
	vec3 ambT = frame.ambient.rgb;
	vec3 upV = vec3(0.0, 1.0, 0.0);
	if (tile.params.z < 0.5) {
		upV = normalize(transpose(mat3(atm.viewToPlanet)) * normalize(mat3(atm.viewToPlanet) * vPosView + atm.camPos.xyz));
		if (hasAtm && frame.overcast.w > 0.0 && AtmOvercast())
			ambT += OvercastAmbientDelta(frame.overcast.rgb, frame.overcast.rgb, base, clamp(dot(N, upV), -1.0, 1.0));
	}
	// (nor with the sun behind the body itself: a slope steeper than the sun is
	// low faced it, and a shadow ray that met no ground - tiles out of sight
	// are not there - left it in full sunlight in the middle of the night,
	// 20 stops over the rest. The line to the sun against a sphere below the
	// lowest ground: 6 to 3 km under the Moon's mean radius, more on small bodies)
	if (tile.params.z < 0.5 && !hasAtm) {
		float rp = length(mat3(atm.viewToPlanet) * vPosView + atm.camPos.xyz), mu = dot(upV, L), Rg = atm.radii.x;
		float low = min(6e3 + max(1e6 - Rg, 0.0) * 0.03, 0.25 * Rg);
		if (mu < 0.0) sunT *= smoothstep(Rg - low, Rg - 0.5 * low, rp * sqrt(1.0 - mu * mu));
	}
	// (from the air, by dusk: DuskAir)
	float duskAir = hasAtm && tile.params.z < 0.5 ? DuskAir(length(atm.camPos.xyz) - atm.radii.x, atm.waterFx.z) : 0.0;
	if (duskAir > 0.0 && int(atm.detail.x + 0.5) == DETAIL_EARTH) ambT += TwilightSky(dot(pPlanet, atm.sunDir.xyz) / length(pPlanet), atm.waterFx.w) * (duskAir / max(ambNight, 1e-6));
	vec3 irr = ambT * ao * ambNight * detailSky + (frame.sunColor.rgb * sunT * sunRefl + (PartOn(2048) ? LocalLighting(vPosView, N, lv) : vec3(0.0))) * aoDirect;
	// (exposure plan M2: earthshine on the Moon, moonlight on the Earth)
	irr += frame.skyBodyLight.rgb * max(dot(N, frame.skyBodyDir.xyz), 0.0) * aoDirect;
	if (tile.params.z < 0.5) irr += SkyAmbient(N) * (ao * frame.skyBodyDir.w); // (starlight, as on a base)
	// (from near by; by day a part of it, in the shade of a body without air)
	if (tile.params.z < 0.5) irr += FloorLight(N, upV) * (ao * (hasAtm ? FloorInAir(dot(upV, L)) : mix(0.75, 1.0, smoothstep(0.02, -0.06, dot(upV, L)))) * smoothstep(1.35, 1.15, length(atm.camPos.xyz) / atm.radii.x));
	// (the picture style's fill light, on the day side's shadows: the light
	// that the sunlit ground about them throws back, so with the sun's height
	// over the horizon. By the slope alone, shaded hillsides that face a sun a
	// degree high were lighter than the sunlit flats. Both, multiplied: by the
	// lesser of the two the shade had hard edges where a slope turned)
	if (frame.camera.w > 0.0 && tile.params.z < 0.5) irr += frame.sunColor.rgb * (frame.camera.w * 0.7 * ao * smoothstep(0.0, 0.15, dot(Ng, L)) * smoothstep(0.0, 0.15, dot(upV, L)));
	vec3 col = base * irr;
	// street lamps, lit when the sun is down
	float farD = length(vPosView), farT = tile.params.z < 0.5 && PartOn(32768) ? FarFlat(farD, dot(-vPosView, upV) / farD) : 0.0;
	// (beyond the lamps drawn, CityField's LAMP_RANGE, a town's carpet of
	// lights goes over to the points of NightFar)
	float farTown = farT * smoothstep(5000.0, 8000.0, farD);
	vec3 farHeld = vec3(0.0); // (of towns far off, for the meter: frame.glsl FarFlat)
	{
		float dusk = smoothstep(0.05, -0.03, dot(Ng, L));
		vec3 street = base * cityLight * dusk, carpet = cityEmis * dusk;
		float ks = FarShare(6.0e-5, 0.25, farT) * (1.0 - 0.8 * farTown), kc = FarShare(2.0e-3, 2.0, farT) * (1.0 - farTown);
		col += street * ks + carpet * kc, farHeld += street * (1.0 - ks) + carpet * (1.0 - kc);
	}
	// sunlight bounced by the ground around onto faces tilted away from the
	// vertical (the shaded sides of stones and crater walls): a sunlit
	// Lambertian half-space of the local albedo gives the irradiance
	// albedo * E_sun * (1 - cos tilt) / 2
	if (tile.params.z < 0.5) {
		float sunUp = max(dot(L, upV), 0.0);
		float tiltF = 0.5 * (1.0 - clamp(dot(N, upV), -1.0, 1.0));
		col += base * base * frame.sunColor.rgb * (sunUp * tiltF * ao) * (hasAtm ? (AtmOvercast() ? sunAtm : SunTransmittance(pPlanet)) : vec3(1.0)) * tile.morph.z;
	}

	if (tile.params.z > 0.5) { // cloud layer: lit from above, also seen from below
		float a = cloudA * tile.params.y;
		// near the camera the volumetric clouds replace the layer
		if (tile.params.w > 0.0) a *= smoothstep(0.75 * tile.params.w, tile.params.w, length(vPosView));
		// from above the layer, beyond the ground's horizon, a line of sight
		// crosses it twice: only its near side (without depth the far one's
		// haze was over it, where its tiles were drawn later: Venus)
		if (hasAtm && dot(vPosView, vNormalView) > 0.0 && length(atm.camPos.xyz) > length(pPlanet)) a = 0.0;
		// seen from below: the underside, shaded by the cloud's own thickness
		if (dot(vPosView, normalize(vNormalView)) > 0.0) col *= mix(1.0, 0.35, a);
		if (hasAtm) {
			vec3 T;
			vec3 L = Inscatter(dPlanet, viewDist, T);
			col = col * T + AtmTonemap(L);
		}
		outColor = vec4(PreExp(col * (1.0 + atm.nightPrm.y)), a);
		return;
	}

	if (tile.params.x > 0.5) {
		vec2 hm = 0.5 / vec2(textureSize(maskTex, 0));
		vec4 m = texture(maskTex, clamp(vUV * tile.maskUV.zw + tile.maskUV.xy, hm, 1.0 - hm));
		float citySdW, cityMapS = PartOn(128) ? CityWater(vPosView, citySdW) : 0.0;
		if (CityFarOn()) { // (the waterline moves from the map's to the mask's as the map goes)
			vec2 wsz = vec2(textureSize(maskTex, 0)), wa = dFdx(vUV * tile.maskUV.zw) * wsz, wb = dFdy(vUV * tile.maskUV.zw) * wsz;
			vec3 wc = cross(dFdx(vPosView), dFdy(vPosView));
			if (cityMapS > 0.0) m.a = mix(MaskSd(m.a) * sqrt(length(wc) / max(abs(wa.x * wb.y - wa.y * wb.x), 1e-12)), citySdW, cityMapS) < 0.0 ? 0.0 : 1.0;
		} else if (cityMapS > 0.5) m.a = citySdW < 0.0 ? 0.0 : 1.0;
		// night lights fade in beyond the terminator
		// (from the air lit with the street lamps that they take over from, and
		// at dusk as bright to the camera as those: by night's exposure they are
		// 6 stops under the twilight's haze)
		float night = clamp(0.2 - dot(Ng, L) * 4.0, 0.0, 1.0);
		if (duskAir > 0.0) {
			float s = min(duskAir * 3.0, 1.0); // (in full by 4 km: the lamps go from 3 km on)
			night = mix(night, smoothstep(0.05, -0.03, dot(Ng, L)), s);
			if (frame.skyBodyLight.w > 0.0 && frame.camera.y != 1.0) night *= exp2(s * clamp(log2(2800.0 / frame.camera.y), 0.0, 6.0));
		}
		// the night light texture represents lights seen from altitude; close up
		// it would flood the ground, so it fades out near the camera
		// (from 6 km of altitude up, with the city's own lights gone, at full strength: CityHandOff)
		float cityT = CityHandOff();
		night *= mix(smoothstep(1000.0, 10000.0, length(vPosView)), 1.0, cityT);
		// (where the cities draw their own lights: theirs; near them, the
		// texture's brightness for views from orbit toned down to theirs)
		// (the cities' lights: of the buildings drawn, of all of them only so
		// near as the small ones, building.vert's fade at 3 km, and of the
		// roof carpet beyond; elsewhere the texture's)
		float orbitK = mix(mix(0.15, 1.0, smoothstep(8000.0, 80000.0, length(vPosView))), 1.0, cityT);
		night *= orbitK;
		float nightP = night * (1.0 - cityCarpet * (1.0 - farTown)); // (of the points far off, NightFar)
		night *= 1.0 - max(cityCover * (1.0 - smoothstep(1300.0, 2300.0, length(vPosView))), cityCarpet);
		// (the texture's lights are blurred averages of point sources: cores
		// brightened, dim spill suppressed, so that cities stand out as in
		// photographs; the finest levels' halftone of lit texels blurred
		// further: a glow, not dots)
		vec2 muv = vUV * tile.maskUV.zw + tile.maskUV.xy, mt = 2.0 * hm; // (a texel)
		vec3 ml = vec3(0.0);
		vec2 mx = dFdx(muv), my = dFdy(muv);
		if (night > 0.0) // (none by day)
			for (int i = -1; i <= 1; i++)
				for (int j = -1; j <= 1; j++)
					ml += textureGrad(maskTex, clamp(muv + vec2(i, j) * 1.5 * mt, hm, 1.0 - hm), mx, my).rgb * ((i == 0 ? 2.0 : 1.0) * (j == 0 ? 2.0 : 1.0) / 16.0);
		// the mask's texel [m] (shore foam), from derivatives: here, in uniform control flow
		float texM = 0.0;
		if (atm.shorePrm.x > 0.0 && atm.shorePrm.w > 0.0) {
			vec2 msz = vec2(textureSize(maskTex, 0));
			vec2 ma = dFdx(muv) * msz, mb = dFdy(muv) * msz;
			texM = sqrt(length(cross(dFdx(vPosView), dFdy(vPosView))) / max(abs(ma.x * mb.y - ma.y * mb.x), 1e-12));
		}
		float lm = max (ml.r, max (ml.g, ml.b));
		vec3 lights = ml * (3.0 * lm * smoothstep (0.04, 0.25, lm));
		// (closer, the finest levels' lights are blobs of lit texels, drawn
		// so in the data, 50 to 100 m wide: from 11 km a mottle of yellow
		// patches over the towns. There the texture is taken as the lights'
		// density and the lights are points (NightPoints), on a grid of
		// LIGHT_CELL m, doubled until a cell is 3 pixels the narrower way
		// (two sizes blended); beyond cells of some 450 m, the texture again)
		const float LIGHT_CELL = 28.0, LIGHT_AVG = 160.0;
		vec3 pPl = mat3(atm.viewToPlanet) * vPosView + atm.camPos.xyz;
		float rPl = length(pPl);
		vec3 nPl = pPl / rPl;
		float latP = asin(clamp(nPl.y, -1.0, 1.0));
		vec2 gm = vec2(atan(nPl.z, nPl.x) * cos(latP), latP) * rPl; // (east, north [m])
		vec2 jx = dFdx(gm), jy = dFdy(gm);
		float mpx = max(max(length(jx), length(jy)), 1e-6); // (metres a pixel, the narrower way)
		float lvP = max(log2(3.0 * mpx / LIGHT_CELL), 0.0); // (the grid's level: cells 3 pixels wide)
		float pts = 1.0 - smoothstep(2.5, 4.0, lvP);
		vec2 mszL = vec2(textureSize(maskTex, 0));
		float detM = abs(mx.x * my.y - my.x * mx.y) * mszL.x * mszL.y;
		float texL = sqrt(length(cross(dFdx(vPosView), dFdy(vPosView))) / max(detM, 1e-12)); // (a texel [m])
		if (pts > 0.0 && night > 0.0 && PartOn(512)) {
			float l0 = floor(lvP), f = lvP - l0;
			float c0 = LIGHT_CELL * exp2(l0), c1 = 2.0 * c0;
			vec3 p0 = NightPoints(gm, jx, jy, muv, mx, my, c0, log2(max(max(LIGHT_AVG, 4.0 * c0) / max(texL, 1e-3), 1.0)), hm, 21 + 8 * int(l0));
			vec3 p1 = f > 0.0 ? NightPoints(gm, jx, jy, muv, mx, my, c1, log2(max(max(LIGHT_AVG, 4.0 * c1) / max(texL, 1e-3), 1.0)), hm, 29 + 8 * int(l0)) : vec3(0.0);
			lights = mix(lights, mix(p0, p1, f), pts);
		}
		// (a town far off seen flat: its points, NightFar:
		// the texture there was long white streaks)
		float farK = tile.params.y * 1.5e-5;
		vec3 lightsM = lights * (night * farK);
		lights = lightsM * (1.0 - farT);
		vec3 dPx = dFdx(vPosView), dPy = dFdy(vPosView);
		if (nightP * farT > 0.0 && PartOn(512)) {
			vec3 east = normalize(vec3(-nPl.z, 0.0, nPl.x)), north = normalize(vec3(0.0, 1.0, 0.0) - nPl * nPl.y);
			mat3 v2p = mat3(atm.viewToPlanet);
			vec3 a = v2p * vPosView, dx = v2p * dPx, dy = v2p * dPy;
			float shear = -atan(nPl.z, nPl.x) * nPl.y; // (gm's east runs by the meridian's distance: change with the latitude)
			vec2 ag = vec2(dot(a, east), dot(a, north)), gx = vec2(dot(dx, east), dot(dx, north)), gy = vec2(dot(dy, east), dot(dy, north));
			ag.x += shear * ag.y, gx.x += shear * gx.y, gy.x += shear * gy.y;
			lights += farT * NightFar(gm, ag, gx, gy, muv, mx, my, LIGHT_CELL, LIGHT_AVG, texL, hm, nightP * farK);
		}
		// (exposure plan M2: VIIRS bright city cores about 100-300 nW/cm^2/sr,
		// 0.25-0.75 cd/m^2, the texture's brightest about 1)
		if (cityMapS > 0.0) { // (none on a city's rivers and harbours)
			float dry = 1.0 - cityMapS * smoothstep(30.0, -10.0, citySdW);
			lights *= dry, lightsM *= dry;
		}
		col += lights, farHeld += max(lightsM - lights, vec3(0.0));
		// water (mask alpha 0): reflection of the sky and the sun's glitter,
		// which spreads out when seen from afar
		if (m.a < 0.5 && PartOn(1024)) {
			float dist = length(vPosView);
			vec3 V = normalize(-vPosView);
			float fxVar, fxFoam, waveVar;
			float fl;
			waterShare = SeaShelter(vPosView);
			vec3 Nw = WaterNormal(cityMapS > 0.5 ? nPl * mat3(atm.viewToPlanet) : Ng, vPosView, // (a city's waters: level)
				 dist, fxVar, fxFoam, waveVar, fl);
			// whitecaps and shore foam join the jets' foam
			float capVar = 0.0, g3 = 0.0, fxJet = fxFoam;
			if (atm.seaPrm.w > 0.0 || atm.shorePrm.x > 0.0) {
				float fadeW = 1.0 - smoothstep(300.0, 3000.0, dist);
				vec3 pP = mat3(atm.viewToPlanet) * vPosView, pw = pP + atm.water.xyz;
				float footprint = dist * 2.0 * atm.misc.z / max(frame.jitter.w, 1.0) / max(abs(dot(normalize(vPosView), Ng)), 0.05);
				float fl2 = fl * smoothstep(0.3, 0.8, waterShare); // (sheltered: waves too short to break)
				float cap = fl2 > 0.0 ? Whitecaps(pP, pw, footprint, fadeW, capVar) * fl2 : 0.0;
				capVar *= fl2;
				// (no surf where the ground stands over the sea: the masks and the elevations
				// disagree by up to a kilometre on some coasts, and it ran uphill)
				float hSea = length(vPosView - frame.swellCentre.xyz) - frame.swellCentre.w;
				float low = frame.swellCentre.w > 0.0 ? 1.0 - smoothstep(4.0, 8.0, abs(hSea)) : 1.0;
				float shore = low > 0.0 && waterShare > 0.2 ? low * ShoreFoam(pw, ShoreDistance(clamp(muv, hm, 1.0 - hm), texM), texM, footprint) : 0.0;
				if (cityMapS > 0.5) shore = 0.0; // (quays, a river's banks)
				if (shore > 0.0) shore *= OpenWater(clamp(muv, hm, 1.0 - hm), texM, hm, ShoreBandWidth(texM));
				if (cap > 0.0 || shore > 0.0) {
					g3 = 1.0 - (1.0 - cap) * (1.0 - shore);
					fxFoam = 1.0 - (1.0 - fxJet) * (1.0 - g3);
				}
			}
			float NoV = max(dot(Nw, V), 1e-3);
			float fres = 0.02 + 0.98 * pow(1.0 - NoV, 5.0);
			float rgh = clamp(fxVar / 0.008, 0.0, 1.0); // roughened by a jet: matte, less reflective
			// (by night, the slopes the drawn waves don't resolve, as in the glitter: the
			// sea seen edge-on is no mirror (its mean reflectance: Bruneton et al. 2010),
			// and shows the sky from higher up. As a mirror it drew the airglow a
			// second time, a brown line along the edge of the globe)
			float sigN = atm.seaPrm.y > 0.0 ? sqrt(clamp(waveVar, 0.0, 0.09)) * smoothstep(0.02, -0.12, dot(Ng, L)) : 0.0;
			if (sigN > 0.0) fres = 0.02 + 0.98 * pow(1.0 - NoV, 5.0 * exp(-2.69 * sigN)) / (1.0 + 22.7 * pow(sigN, 1.5));
			fres *= mix(1.0, 0.55, rgh);
			if (hasAtm) {
				vec3 R = reflect(-V, Nw);
				// (reflections towards the water itself would see it again: kept
				// above the horizon)
				float rh = dot(R, N);
				float rh0 = 0.02 + 2.0 * sigN;
				if (rh < rh0) R = normalize(R + N * (rh0 - rh));
				vec3 T, Rp = normalize(mat3(atm.viewToPlanet) * R);
				// (the sky as it is drawn, from its table: the march, up to 16
				// steps for every pixel of the sea, where there is none)
				vec3 sky = AtmTonemap(atm.oceanVar.z > 0.5 ? textureLod(skyViewLut, SkyLutUv(Rp, float(textureSize(skyViewLut, 0).y), false), 0.0).rgb / SKYLUT_SCALE
					: Inscatter(Rp, ATM_NONE, T));
				// screen-space reflections (traced with the smooth surface),
				// displaced by the waves
				vec3 dN = Nw - N;
				vec4 s = ScreenReflection(vec2(dN.x, -dN.y) * 0.03);
				s *= 1.0 - 0.8 * rgh; // (rgb is premultiplied: rough water breaks up the vessel's image)
				if (cityMapS > 0.5 && s.a < 0.99 && dist < 2000.0) { // (where the screen has no hit: a city's bank rather than the sky)
					vec3 Rw = reflect(-V, N), wn = -normalize(Rw - N * dot(Rw, N) + 1e-5);
					vec2 bank = CityBankRay(vPosView, Rw);
					vec3 lit = 0.6 * frame.ambient.rgb * ambNight + frame.sunColor.rgb * sunT * max(dot(wn, L), 0.0);
					sky = mix(sky, vec3(0.20, 0.18, 0.16) * lit, bank.y);
					sky = mix(sky, (frame.city[0].w > 1.5 ? vec3(0.34, 0.29, 0.21) : vec3(0.20, 0.19, 0.17)) * lit, bank.x);
				}
				sky = sky * (1.0 - s.a) + s.rgb;
				if (frame.probe.w > 0.5) { // debug view
					outColor = vec4(PreExp(s.rgb + vec3(0.0, 0.0, 0.3) * (1.0 - s.a)), 1.0);
					return;
				}
				col = mix(col, sky, fres * (1.0 - fxFoam));
			}
			// the glitter is widened by the sea's slopes that the drawn waves don't
			// resolve (finer than the pixels, beyond the 3 km fade, below the
			// shortest wave), so that it has the same total at every distance
			// (Cox-Munk); bodies without a sea state keep the old ramp
			float rough = atm.seaPrm.y > 0.0 ? min(sqrt(sqrt(6.25e-6 + waveVar)), 0.6)
				: mix(0.05, 0.3, smoothstep(2e3, 3e5, dist));
			if (fxVar + capVar > 0.0) rough = min(sqrt(sqrt(rough * rough * rough * rough + 2.0 * (fxVar + capVar))), 0.6);
			float roughS = frame.overcast.w > 0.0 ? sqrt(min(rough * rough + 0.5 * frame.overcast.w, 1.0)) : rough; // (a large source, C3)
			col += frame.sunColor.rgb * sunT * SpecularBRDF(Nw, V, L, vec3(0.02), roughS) * PI * (1.0 - fxFoam);
			// the local lights' glitter (a crash fireball, a burning slick, a
			// launch's flames on the water at night: a path of light on the
			// waves towards it), each widened by its source's size as seen
			// from the water (an extended flame), shadowed as its diffuse
			// light is (the first four: ray traced)
			{
				int nl = int(frame.lightCount.x);
				uvec2 lmask = nl > 0 ? LightMask(vPosView.z) : uvec2(0u);
				for (int i = 0; i < nl; i++) {
					if ((lmask[i >> 5] & (1u << (i & 31))) == 0u) continue; // (beyond its range)
					LocalLight l = frame.lights[i];
					if (l.dir.w > 2.5 || l.spot.w < -0.5) continue; // (a star, a cabin lamp)
					vec3 Ll = l.pos.xyz - vPosView;
					float d = length(Ll);
					if (d > l.pos.w || d < 1e-3) continue;
					Ll /= d;
					if (dot(Nw, Ll) <= 0.0) continue;
					float a = min(1.0 / max(l.att.x + l.att.y * d + l.att.z * d * d, 1e-4), 1.0);
					float x = d / l.pos.w;
					x = clamp(1.0 - x * x * x * x, 0.0, 1.0);
					a *= x * x;
					if (l.dir.w > 1.5) a *= smoothstep(l.spot.x, l.att.w, dot(-Ll, l.dir.xyz));
					if (i < 4) a *= lv[i];
					if (l.spot.z < -0.5 && a > 0.0) a *= RoomVis(l, vPosView, N, 1e3); // (its image in the water: bright however little it lights)
					if (a < 1e-4) continue;
					float srcTan = l.dir.w < 1.5 ? l.att.w / d : 0.0;
					// (widened in the lobe's width - the roughness squared - by the source's size)
					float alphaL = sqrt(min(roughS * roughS * roughS * roughS + 0.5 * srcTan * srcTan, 1.0));
					float roughL = sqrt(alphaL);
					// (the lights' strengths are those of the light they throw on
					// surfaces, many times the sun's near a flame, far more than a
					// flame's own brightness as drawn: in the glitter the source
					// is seen - its radiance (the strength over the source's solid
					// angle, a source at least half a metre across) is held to a
					// few times a sunlit white, as the flames are drawn)
					float ths2 = max(srcTan * srcTan, 0.25 / (d * d));
					float lum = a * dot(l.col.rgb, vec3(0.2126, 0.7152, 0.0722));
					a *= min(1.0, 1.0 * PI * ths2 / max(lum, 1e-6));
					col += l.col.rgb * a * SpecularBRDF(Nw, V, Ll, vec3(0.02), roughL) * PI * (1.0 - fxFoam);
				}
			}
			if (fxJet > 0.0) col = mix(col, FOAM_ALBEDO * irr, fxJet);
			if (g3 > 0.0) {
				// whitecaps and shore foam are lit by the waves' normal
				vec3 irrW = frame.ambient.rgb * ao * ambNight + (frame.sunColor.rgb * sunT * max(dot(Nw, L), 0.0) + LocalLighting(vPosView, Nw, lv)) * aoDirect;
				col = mix(col, FOAM_ALBEDO * irrW, g3);
			}
		}
	}
	if (hasAtm && PartOn(4096)) { // aerial perspective
		vec3 T;
		vec3 L = Inscatter(dPlanet, viewDist, T);
		col = col * T + AtmTonemap(L);
	}
	outColor = vec4(PreExp(col * (1.0 + atm.nightPrm.y)), 1.0 + FarMeter(farHeld)); // (the camera: pre-exposed, M3)
}
