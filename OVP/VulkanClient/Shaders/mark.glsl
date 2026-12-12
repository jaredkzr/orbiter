// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// ---------------------------------------------------------------------
// [basebuilder] M8: a base's roads and the ground patches under its pieces
// (Src/Orbiter/Baseobj.h GroundMark: their meshes cut about the pads, runways
// and - a patch's - roads on them), drawn on their groups from their
// description (frame.marks[]: Scene.h MarkGpu): on Earth concrete slabs (a
// patch, its edge weathered) or asphalt with white edge lines and a dashed
// centre line (a road); elsewhere compacted regolith, the local ground's
// colour a little darker and smoother, its edge blended raggedly into the
// ground about it, a road's wheel tracks darker.
// Needs runway.glsl (SlabUV, RwCover, RwStripes, RW_PAINT) and GNoise.

const int GM_ROAD = 0, GM_PATCH = 1;
const int GMSURF_CONCRETE = 0, GMSURF_ASPHALT = 1, GMSURF_REGOLITH = 2;
const float GM_PAVER_MEAN = 0.331; // (PadPavers' mean colour: the tint is the ground's colour over it; VObjects.cpp)

// the mark of type at p (base frame x-z [m]) among frame.marks[first, first + count):
// its index, the place on it q (along it, across it [m] from its centre)
struct MarkHit { int i; vec2 q; };
bool MarkFind (vec2 p, int first, int count, int type, out MarkHit h)
{
	h.i = -1, h.q = vec2 (0.0);
	for (int k = first; k < first + count && k < MAX_MARKS; k++) {
		vec4 a = frame.marks[3 * k], b = frame.marks[3 * k + 1];
		if (int (b.z + 0.5) != type) continue;
		vec2 d = p - a.xy;
		vec2 q = vec2 (a.z * d.x + a.w * d.y, -a.w * d.x + a.z * d.y);
		if (abs (q.x) <= b.x + 0.05 && abs (q.y) <= b.y + 0.05) { h.i = k, h.q = q; return true; }
	}
	return false;
}

void MarkSlabUV (MarkHit h, vec2 dpx, vec2 dpy, out vec2 uv, out vec2 dx, out vec2 dy, out mat2 rot)
{
	vec4 a = frame.marks[3 * h.i], c = frame.marks[3 * h.i + 2];
	SlabUV (h.q, a.zw, vec2 (-a.w, a.z), dpx, dpy, c.w, uv, dx, dy, rot);
}

// its look at the hit (dpx, dpy: the screen derivatives of p) applied to the albedo and roughness
void MarkShade (vec2 dpx, vec2 dpy, MarkHit h, inout vec3 alb, inout float rough)
{
	vec4 a = frame.marks[3 * h.i], b = frame.marks[3 * h.i + 1], c = frame.marks[3 * h.i + 2];
	vec2 ax = a.zw, az = vec2 (-a.w, a.z), q = h.q;
	int type = int (b.z + 0.5), surf = int (b.w + 0.5);
	// the pixel's half footprint along and across it [m]
	float fx = max (0.5 * (abs (dot (dpx, ax)) + abs (dot (dpy, ax))), 1e-4);
	float fy = max (0.5 * (abs (dot (dpx, az)) + abs (dot (dpy, az))), 1e-4);
	float edge = min (b.x - abs (q.x), b.y - abs (q.y)); // (in from its nearest edge [m])
	if (surf == GMSURF_REGOLITH) {
		// compacted regolith: the ground's colour, darker and smoother; blended into the
		// ground about it over its outer 1.5 m (raggedly); a road's wheel tracks darker
		vec3 ground = c.rgb * GM_PAVER_MEAN;
		vec3 packed = ground * 0.78 * (1.0 + 0.06 * GNoise (q / 9.0 + c.w) + 0.035 * GNoise (q / 1.3 + 3.0 + c.w));
		if (type == GM_ROAD) {
			float t = abs (q.y) / max (b.y, 0.1);
			packed *= 1.0 - 0.12 * exp (-pow ((t - 0.5) / 0.14, 2.0)) * (0.8 + 0.2 * GNoise (vec2 (q.x / 4.0, t * 9.0)));
		}
		float rag = 1.5 * (0.45 + 0.55 * clamp (0.5 + 0.5 * GNoise (vec2 (q.x + q.y, q.y - q.x) / 1.9 + c.w), 0.0, 1.0));
		float w = smoothstep (0.0, rag, edge);
		alb = mix (ground * (1.0 + 0.08 * GNoise (q / 2.3 + 7.0)), packed, w);
		rough = mix (0.95, 0.9, w);
		return;
	}
	// concrete, asphalt: the pavement's variation (as the pads')
	alb *= 1.0 + 0.03 * GNoise (q / 23.0 + c.w) + 0.02 * GNoise (q / 6.0 + 2.1);
	if (type == GM_PATCH) { // (a patch's edge: weathered, darker)
		alb *= 1.0 - 0.15 * (1.0 - smoothstep (0.0, 1.2, edge)) * (0.7 + 0.3 * GNoise (q / 0.9));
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
