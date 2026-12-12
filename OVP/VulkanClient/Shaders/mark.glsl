// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// ---------------------------------------------------------------------
// [basebuilder] M8: a base's roads and the ground patches under its pieces
// (Src/Orbiter/Baseobj.h GroundMark: their meshes cut about the pads, runways
// and - a patch's - roads on them), drawn on their groups from their
// description (frame.marks[]: Scene.h MarkGpu): on Earth concrete slabs (a
// patch, its edge weathered) or asphalt with white edge lines and a dashed
// centre line (a road); elsewhere compacted regolith: a decal (MESHGRP_UNPAVED,
// blended over the terrain drawn: Scene::DrawMesh) darkening the ground under it,
// its edge blended raggedly into the ground about it, a road's wheel tracks darker.
// Needs runway.glsl (SlabUV, RwCover, RwStripes, RW_PAINT) and GNoise.

const int GM_ROAD = 0, GM_PATCH = 1;
const int GMSURF_CONCRETE = 0, GMSURF_ASPHALT = 1, GMSURF_REGOLITH = 2;

// the mark of type at p (base frame x-z [m]) among frame.marks[first, first + count):
// its index, the place on it q (along it, across it [m] from its centre), p, and how far
// in it is from its nearest edge; of overlapping marks (a cluster's patches, roads
// crossing) the one p is deepest in - their union's edge, no seam where one ends
// inside another
struct MarkHit { int i; vec2 q, p; float edge; };
bool MarkFind (vec2 p, int first, int count, int type, out MarkHit h)
{
	h.i = -1, h.q = vec2 (0.0), h.p = p, h.edge = -1.0;
	for (int k = first; k < first + count && k < MAX_MARKS; k++) {
		vec4 a = frame.marks[3 * k], b = frame.marks[3 * k + 1];
		if (int (b.z + 0.5) != type) continue;
		vec2 d = p - a.xy;
		vec2 q = vec2 (a.z * d.x + a.w * d.y, -a.w * d.x + a.z * d.y);
		float e = min (b.x - abs (q.x), b.y - abs (q.y));
		if (e >= -0.05 && e > h.edge) h.i = k, h.q = q, h.edge = max (e, 0.0);
	}
	return h.i >= 0;
}

// regolith: drawn as a decal (the ground under it darkened: MarkDarken)
bool MarkDecal (MarkHit h) { return int (frame.marks[3 * h.i + 1].w + 0.5) == GMSURF_REGOLITH; }

// a regolith mark: how much of the ground's light it takes away (alpha over black):
// compacted, a road's wheel tracks more; its edge ragged, blended out over its outer 1.5 m
// (a patch's grain in the base frame: one across a cluster)
float MarkDarken (vec2 dpx, vec2 dpy, MarkHit h)
{
	vec4 b = frame.marks[3 * h.i + 1], c = frame.marks[3 * h.i + 2];
	bool road = int (b.z + 0.5) == GM_ROAD;
	vec2 n = road ? h.q + c.w : h.p;
	float a = (road ? 0.26 : 0.2) * (1.0 + 0.25 * GNoise (n / 9.0) + 0.12 * GNoise (n / 1.3 + 3.0));
	if (road) {
		float t = abs (h.q.y) / max (b.y, 0.1);
		a += 0.16 * exp (-pow ((t - 0.5) / 0.14, 2.0)) * (0.8 + 0.2 * GNoise (vec2 (h.q.x / 4.0, t * 9.0)));
	}
	float rag = 1.5 * (0.45 + 0.55 * clamp (0.5 + 0.5 * GNoise (vec2 (n.x + n.y, n.y - n.x) / 1.9), 0.0, 1.0));
	return clamp (a, 0.0, 0.6) * smoothstep (0.0, rag, h.edge);
}

void MarkSlabUV (MarkHit h, vec2 dpx, vec2 dpy, out vec2 uv, out vec2 dx, out vec2 dy, out mat2 rot)
{
	vec4 a = frame.marks[3 * h.i], b = frame.marks[3 * h.i + 1], c = frame.marks[3 * h.i + 2];
	if (int (b.z + 0.5) == GM_PATCH) SlabUV (h.p, vec2 (1.0, 0.0), vec2 (0.0, 1.0), dpx, dpy, 0.0, uv, dx, dy, rot); // (a cluster's one grid)
	else SlabUV (h.q, a.zw, vec2 (-a.w, a.z), dpx, dpy, c.w, uv, dx, dy, rot);
}

// a paved mark's look (concrete, asphalt) at the hit (dpx, dpy: the screen derivatives of p)
// applied to the albedo and roughness
void MarkShade (vec2 dpx, vec2 dpy, MarkHit h, inout vec3 alb, inout float rough)
{
	vec4 a = frame.marks[3 * h.i], b = frame.marks[3 * h.i + 1], c = frame.marks[3 * h.i + 2];
	vec2 ax = a.zw, az = vec2 (-a.w, a.z), q = h.q;
	int type = int (b.z + 0.5), surf = int (b.w + 0.5);
	// the pixel's half footprint along and across it [m]
	float fx = max (0.5 * (abs (dot (dpx, ax)) + abs (dot (dpy, ax))), 1e-4);
	float fy = max (0.5 * (abs (dot (dpx, az)) + abs (dot (dpy, az))), 1e-4);
	float edge = h.edge; // (in from the nearest edge of its marks' union [m])
	vec2 n = type == GM_PATCH ? h.p : q + c.w; // (a patch's grain in the base frame: one across a cluster)
	// concrete, asphalt: the pavement's variation (as the pads')
	alb *= 1.0 + 0.03 * GNoise (n / 23.0) + 0.02 * GNoise (n / 6.0 + 2.1);
	if (type == GM_PATCH) { // (a patch's edge: weathered, darker)
		alb *= 1.0 - 0.15 * (1.0 - smoothstep (0.0, 1.2, edge)) * (0.7 + 0.3 * GNoise (n / 0.9));
		return;
	}
	if (surf == GMSURF_ASPHALT) {
		// white lines: 0.2 m at each edge, 0.3 m in; a dashed centre line 0.15 m, 3 m in 9 (roads 6 m wide or more)
		float hw = b.y;
		float white = RwCover (hw - abs (q.y), fy, 0.3, 0.5);
		if (hw >= 3.0) white = max (white, RwCover (q.y, fy, -0.075, 0.075) * RwStripes (q.x + b.x, fx, 0.0, 9.0, 3.0, -1.0));
		float wear = clamp (0.93 + 0.05 * GNoise (q / 0.8 + 5.0), 0.6, 1.0);
		alb = mix (alb, RW_PAINT, white * wear);
		rough = mix (rough, RW_ROUGH_PAINT, white);
	}
}
