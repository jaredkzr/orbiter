// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "BaseLamps.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace vklamps {

namespace {

const char *KIND_NAME[NKIND] = { "runway", "beacon", "pad", "light", "flood", "building", "bldflood", "train" };

constexpr double RUNWAY_H = 0.40;  // [m] a runway edge light over the ground
constexpr double INSET_H = 0.12;  // a pad's, let into the pavement (and a runway's on a road or a pavement)
constexpr double MAX_MAST = 60.0;  // higher over everything: no mast made (lampcheck.py lists it)

VECTOR3 Nearest (const VECTOR3 &p, const VECTOR3 &a, const VECTOR3 &b, const VECTOR3 &c)
{
	// (the point of a triangle nearest to p: Ericson, Real-Time Collision Detection 5.1.5)
	VECTOR3 ab = b - a, ac = c - a, ap = p - a;
	double d1 = dotp (ab, ap), d2 = dotp (ac, ap);
	if (d1 <= 0.0 && d2 <= 0.0) return a;
	VECTOR3 bp = p - b;
	double d3 = dotp (ab, bp), d4 = dotp (ac, bp);
	if (d3 >= 0.0 && d4 <= d3) return b;
	double vc = d1 * d4 - d3 * d2;
	if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) return a + ab * (d1 / std::max (d1 - d3, 1e-30));
	VECTOR3 cp = p - c;
	double d5 = dotp (ab, cp), d6 = dotp (ac, cp);
	if (d6 >= 0.0 && d5 <= d6) return c;
	double vb = d5 * d2 - d1 * d6;
	if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) return a + ac * (d2 / std::max (d2 - d6, 1e-30));
	double va = d3 * d6 - d5 * d4;
	if (va <= 0.0 && d4 - d3 >= 0.0 && d5 - d6 >= 0.0) return b + (c - b) * ((d4 - d3) / std::max (d4 - d3 + d5 - d6, 1e-30));
	double s = va + vb + vc;
	if (fabs (s) < 1e-30) return a;
	return a + ab * (vb / s) + ac * (vc / s);
}

} // namespace

bool Enabled ()
{
	static const bool on = !getenv ("ORBITER_VK_BASE_LAMPS") || atoi (getenv ("ORBITER_VK_BASE_LAMPS"));
	return on;
}

void Survey (std::vector<Lamp> &lamps, const std::vector<Solid> &solids, const std::function<double (double, double)> &groundY)
{
	if (lamps.empty ()) return;
	const bool on = Enabled ();
	auto low = [&](const Lamp &l) { return on && (l.kind == RUNWAY || l.kind == BEACON); };
	for (Lamp &l : lamps) {
		l.ground = l.top = groundY (l.pos.x, l.pos.z);
		if (low (l)) l.pos.y = l.ground + 6.0; // (looked for from above)
	}
	// one pass over the triangles, against the lamps by cells of the ground
	// (no hierarchy of the base's meshes: only what stands about its lamps counts)
	constexpr double CELL = 4.0;
	auto cell = [](double v) { return (int)(v * (1.0 / CELL) + 1048576.0) - 1048576; }; // (floor)
	auto key = [](int i, int j) { return ((int64_t)i << 32) ^ (uint32_t)j; };
	std::unordered_map<int64_t, std::vector<uint32_t>> grid;
	// (bits of the cells with lamps, hashed: most triangles of a base have none
	// near them, and a base is surveyed again at each edit)
	std::vector<uint64_t> some (1024, 0);
	auto bit = [](int i, int j) { return ((uint32_t)i * 73856093u ^ (uint32_t)j * 19349663u) >> 7 & 0xffff; };
	for (uint32_t k = 0; k < lamps.size (); k++) {
		const VECTOR3 &p = lamps[k].pos;
		for (int i = cell (p.x - REACH); i <= cell (p.x + REACH); i++)
			for (int j = cell (p.z - REACH); j <= cell (p.z + REACH); j++)
				grid[key (i, j)].push_back (k), some[bit (i, j) >> 6] |= 1ull << (bit (i, j) & 63);
	}
	std::vector<uint32_t> stamp (lamps.size (), 0), over (lamps.size (), 0);
	uint32_t tri = 0;
	auto test = [&](uint32_t k, const VECTOR3 &a, const VECTOR3 &b, const VECTOR3 &c, bool glows) {
		if (stamp[k] == tri) return;
		stamp[k] = tri;
		Lamp &l = lamps[k];
		const VECTOR3 &p = l.pos;
		if (std::max ({ a.x, b.x, c.x }) < p.x - REACH || std::min ({ a.x, b.x, c.x }) > p.x + REACH ||
			std::max ({ a.z, b.z, c.z }) < p.z - REACH || std::min ({ a.z, b.z, c.z }) > p.z + REACH) return;
		if (std::max ({ a.y, b.y, c.y }) >= p.y - REACH && std::min ({ a.y, b.y, c.y }) <= p.y + REACH) {
			VECTOR3 q = Nearest (p, a, b, c);
			double d = length (q - p);
			if (d < l.near && d <= REACH) l.near = d, l.at = q;
			if (glows && d < 0.6) l.lit = true;
		}
		// the vertical through it
		double det = (b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z);
		if (fabs (det) < 1e-9) return;
		double u = ((p.x - a.x) * (c.z - a.z) - (c.x - a.x) * (p.z - a.z)) / det;
		double v = ((b.x - a.x) * (p.z - a.z) - (p.x - a.x) * (b.z - a.z)) / det;
		if (u < 0.0 || v < 0.0 || u + v >= 1.0) return;
		double y = a.y + (b.y - a.y) * u + (c.y - a.y) * v;
		if (y > p.y) over[k]++;
		else if (y > l.top) l.top = y, l.onMesh = true;
	};
	for (const Solid &s : solids) {
		const std::vector<NTVERTEX> &vtx = s.mesh->Vertices ();
		const std::vector<uint16_t> &idx = s.mesh->Indices ();
		for (uint32_t g = 0; g < s.mesh->nGroup (); g++) {
			const VkMesh::Group &gr = s.mesh->GetGroup (g);
			if (gr.usrFlag & (VkMesh::GRP_HIDDEN | VkMesh::GRP_COLLISION)) continue;
			const COLOUR4 &em = s.mesh->Material (gr.material).emissive;
			const bool glows = em.r + em.g + em.b > 0.2f;
			for (uint32_t t = 0; t + 2 < gr.nIndex; t += 3) {
				VECTOR3 p[3];
				for (int j = 0; j < 3; j++) {
					const NTVERTEX &v = vtx[gr.vertexOffset + idx[gr.firstIndex + t + j]];
					p[j] = _V(v.x, v.y, v.z);
					if (s.model) p[j] = s.model->TransformPoint (p[j]);
				}
				tri++;
				int i0 = cell (std::min ({ p[0].x, p[1].x, p[2].x })), i1 = cell (std::max ({ p[0].x, p[1].x, p[2].x }));
				int j0 = cell (std::min ({ p[0].z, p[1].z, p[2].z })), j1 = cell (std::max ({ p[0].z, p[1].z, p[2].z }));
				if ((double)(i1 - i0 + 1) * (j1 - j0 + 1) > (double)lamps.size ()) {
					for (uint32_t k = 0; k < lamps.size (); k++) test (k, p[0], p[1], p[2], glows);
					continue;
				}
				for (int i = i0; i <= i1; i++)
					for (int j = j0; j <= j1; j++) {
						if (!(some[bit (i, j) >> 6] >> (bit (i, j) & 63) & 1)) continue;
						auto it = grid.find (key (i, j));
						if (it != grid.end ()) for (uint32_t k : it->second) test (k, p[0], p[1], p[2], glows);
					}
			}
		}
	}
	// within a closed mesh? (an odd number of surfaces over it: or it is under a
	// canopy, a single sheet - then the four horizontals decide)
	std::vector<uint32_t> odd;
	for (uint32_t k = 0; k < lamps.size (); k++) if ((over[k] & 1) && !low (lamps[k])) odd.push_back (k);
	std::vector<uint32_t> cross (lamps.size () * 4, 0);
	if (!odd.empty ())
		for (const Solid &s : solids) for (uint32_t g = 0; g < s.mesh->nGroup (); g++) {
			const VkMesh::Group &gr = s.mesh->GetGroup (g);
			if (gr.usrFlag & (VkMesh::GRP_HIDDEN | VkMesh::GRP_COLLISION)) continue;
			for (uint32_t t = 0; t + 2 < gr.nIndex; t += 3) {
				VECTOR3 p[3];
				for (int j = 0; j < 3; j++) {
					const NTVERTEX &v = s.mesh->Vertices ()[gr.vertexOffset + s.mesh->Indices ()[gr.firstIndex + t + j]];
					p[j] = _V(v.x, v.y, v.z);
					if (s.model) p[j] = s.model->TransformPoint (p[j]);
				}
				for (uint32_t k : odd) {
					const VECTOR3 &o = lamps[k].pos;
					if ((p[0].y > o.y && p[1].y > o.y && p[2].y > o.y) || (p[0].y < o.y && p[1].y < o.y && p[2].y < o.y)) continue;
					// (a: the axis of the ray, b: the other horizontal)
					for (int ax = 0; ax < 2; ax++) {
						auto A = [&](const VECTOR3 &v) { return ax ? v.z - o.z : v.x - o.x; };
						auto B = [&](const VECTOR3 &v) { return ax ? v.x - o.x : v.z - o.z; };
						double b0 = B (p[0]), b1 = B (p[1]), b2 = B (p[2]), y0 = p[0].y - o.y, y1 = p[1].y - o.y, y2 = p[2].y - o.y;
						double det = (b1 - b0) * (y2 - y0) - (b2 - b0) * (y1 - y0);
						if (fabs (det) < 1e-9) continue;
						double u = (-b0 * (y2 - y0) + (b2 - b0) * y0) / det, v = (-(b1 - b0) * y0 + b0 * (y1 - y0)) / det;
						if (u < 0.0 || v < 0.0 || u + v >= 1.0) continue;
						double a = A (p[0]) + (A (p[1]) - A (p[0])) * u + (A (p[2]) - A (p[0])) * v;
						cross[k * 4 + ax * 2 + (a > 0.0 ? 1 : 0)]++;
					}
				}
			}
		}
	for (uint32_t k : odd) {
		int n = 0;
		for (int i = 0; i < 4; i++) n += cross[k * 4 + i] & 1;
		lamps[k].inside = n >= 3;
	}
	for (Lamp &l : lamps) {
		if (low (l)) l.pos.y = l.top + (l.onMesh ? INSET_H : RUNWAY_H), l.near = 1e30;
		else if (on && l.kind == PAD) l.pos.y = l.top + INSET_H;
		else if (on && l.inside && l.near > HELD && l.near <= REACH) { // (out through the surface next to it)
			VECTOR3 n = unit (l.at - l.pos);
			l.pos = l.at + n * 0.15, l.near = 0.15, l.inside = false;
		}
		l.drop = on && l.inside && (l.kind == PAD || l.near > HELD);
	}
}

// ----------------------------------------------------------------------
// the models

namespace {

enum { STEEL, YELLOW, CONCRETE, NMAT };

class Maker {
public:
	std::vector<VkMesh::Part> parts;
	std::vector<int64_t> square; // (of each part)
	int64_t cur = 0;             // the square of the lamp being made (0: a tall one's)
	std::vector<bool> ofField;   // (of each part: a runway's, taxiway's or pad's lamps, apart from the others)
	bool field = false;

	/// the part of a material (STEEL ...)
	VkMesh::Part &Mat (int m)
	{
		static const float col[NMAT][3] = { { 0.40f, 0.41f, 0.42f }, { 0.72f, 0.50f, 0.06f }, { 0.48f, 0.47f, 0.45f } };
		static const float rough[NMAT] = { 0.55f, 0.6f, 0.9f };
		return Get (col[m], nullptr, rough[m]);
	}
	/// the part of a glass, lit in its colour
	VkMesh::Part &Glass (const float *c)
	{
		float m = std::max ({ c[0], c[1], c[2], 1e-3f }), e[3], d[3];
		for (int k = 0; k < 3; k++) e[k] = std::round (c[k] / m * 10.0f) / 10.0f, d[k] = 0.25f + 0.5f * e[k];
		return Get (d, e, 0.15f);
	}
	void Tri (VkMesh::Part &p, const VECTOR3 *v, const VECTOR3 *n)
	{
		uint16_t b = (uint16_t)p.vtx.size ();
		for (int i = 0; i < 3; i++) {
			NTVERTEX o{};
			o.x = (float)v[i].x, o.y = (float)v[i].y, o.z = (float)v[i].z;
			o.nx = (float)n[i].x, o.ny = (float)n[i].y, o.nz = (float)n[i].z;
			p.vtx.push_back (o);
		}
		// (its front out)
		bool out = dotp (crossp (v[1] - v[0], v[2] - v[0]), n[0] + n[1] + n[2]) >= 0.0;
		p.idx.push_back (b), p.idx.push_back (b + (out ? 1 : 2)), p.idx.push_back (b + (out ? 2 : 1));
	}
	void Quad (VkMesh::Part &p, const VECTOR3 &a, const VECTOR3 &b, const VECTOR3 &c, const VECTOR3 &d, const VECTOR3 *n)
	{
		VECTOR3 v1[3] = { a, b, c }, n1[3] = { n[0], n[1], n[2] }, v2[3] = { a, c, d }, n2[3] = { n[0], n[2], n[3] };
		Tri (p, v1, n1), Tri (p, v2, n2);
	}
	/// a box about c, half its sizes along the axes
	void Box (VkMesh::Part &p, const VECTOR3 &c, const VECTOR3 &x, const VECTOR3 &y, const VECTOR3 &z, double hx, double hy, double hz)
	{
		const VECTOR3 ax[3] = { x * hx, y * hy, z * hz }, un[3] = { x, y, z };
		for (int k = 0; k < 3; k++) for (int s = -1; s <= 1; s += 2) {
			VECTOR3 o = c + ax[k] * s, u = ax[(k + 1) % 3], w = ax[(k + 2) % 3], nn = un[k] * s, n[4] = { nn, nn, nn, nn };
			Quad (p, o - u - w, o + u - w, o + u + w, o - u + w, n);
		}
	}
	/// a tube from a to b, its radii there, n sides, its ends closed if cap
	void Tube (VkMesh::Part &p, const VECTOR3 &a, const VECTOR3 &b, double ra, double rb, int n, bool cap = true)
	{
		VECTOR3 d = b - a;
		double L = length (d);
		if (L < 1e-6) return;
		d = d / L;
		VECTOR3 x = unit (crossp (fabs (d.y) < 0.9 ? _V(0, 1, 0) : _V(1, 0, 0), d)), y = crossp (d, x);
		for (int i = 0; i < n; i++) {
			double f0 = PI2 * i / n, f1 = PI2 * (i + 1) / n;
			VECTOR3 e0 = x * cos (f0) + y * sin (f0), e1 = x * cos (f1) + y * sin (f1);
			VECTOR3 nn[4] = { e0, e1, e1, e0 };
			Quad (p, a + e0 * ra, a + e1 * ra, b + e1 * rb, b + e0 * rb, nn);
			if (!cap) continue;
			VECTOR3 v0[3] = { a, a + e0 * ra, a + e1 * ra }, n0[3] = { -d, -d, -d }, v1[3] = { b, b + e0 * rb, b + e1 * rb }, n1[3] = { d, d, d };
			Tri (p, v0, n0), Tri (p, v1, n1);
		}
	}
	void Bar (VkMesh::Part &p, const VECTOR3 &a, const VECTOR3 &b, double r) { Tube (p, a, b, r, r, 4, false); }

private:
	VkMesh::Part &Get (const float *d, const float *e, float rough)
	{
		for (size_t i = parts.size (); i-- > 0; ) {
			if (square[i] != cur || ofField[i] != field) continue;
			VkMesh::Part &p = parts[i];
			const COLOUR4 &q = p.mat.diffuse, &s = p.mat.emissive;
			if (fabs (q.r - d[0]) + fabs (q.g - d[1]) + fabs (q.b - d[2]) > 1e-3f) continue;
			if (fabs (s.r - (e ? e[0] : 0)) + fabs (s.g - (e ? e[1] : 0)) + fabs (s.b - (e ? e[2] : 0)) > 1e-3f) continue;
			if (p.vtx.size () < 60000) return p; // (16-bit indices)
		}
		parts.emplace_back (), square.push_back (cur), ofField.push_back (field);
		VkMesh::Part &p = parts.back ();
		p.mat.diffuse = p.mat.ambient = { d[0], d[1], d[2], 1.0f };
		p.mat.specular = { 0.1f, 0.1f, 0.1f, 1.0f };
		if (e) p.mat.emissive = { e[0], e[1], e[2], 1.0f };
		p.pbr.roughness = rough;
		return p;
	}
};

const VECTOR3 X = { 1, 0, 0 }, Y = { 0, 1, 0 }, Z = { 0, 0, 1 };

/// a floodlight's housing: its glass at p, facing d; nx by ny lamps in a frame. Returns the middle of its back
VECTOR3 Flood (Maker &m, const VECTOR3 &p, const VECTOR3 &d, const float *col, int nx, int ny, double w, double h)
{
	VECTOR3 r = fabs (d.y) < 0.97 ? unit (crossp (Y, d)) : X, u = crossp (d, r);
	const double dep = 0.22, px = w + 0.10, py = h + 0.10;
	for (int i = 0; i < nx; i++) for (int j = 0; j < ny; j++) {
		VECTOR3 c = p + r * ((i - 0.5 * (nx - 1)) * px) + u * ((j - 0.5 * (ny - 1)) * py) - d * 0.06;
		m.Box (m.Mat (STEEL), c - d * (0.5 * dep), r, u, d, 0.5 * w, 0.5 * h, 0.5 * dep);
		m.Box (m.Glass (col), c + d * 0.01, r, u, d, 0.5 * w - 0.03, 0.5 * h - 0.03, 0.01);
	}
	VECTOR3 back = p - d * (0.06 + dep);
	if (nx * ny > 1) {
		for (int j = 0; j < ny; j++) {
			VECTOR3 c = back + u * ((j - 0.5 * (ny - 1)) * py) - d * 0.05;
			m.Box (m.Mat (STEEL), c, r, u, d, 0.5 * nx * px, 0.05, 0.05);
		}
		m.Box (m.Mat (STEEL), back - d * 0.12, r, u, d, 0.06, 0.5 * ny * py, 0.05);
		back = back - d * 0.17;
	}
	return back;
}

/// a mast's or a pole's shaft from the surface at y0 (sunk a little) to the top
void Shaft (Maker &m, const VECTOR3 &top, double y0, bool roof)
{
	const double H = top.y - y0;
	VECTOR3 foot = _V(top.x, y0, top.z);
	if (H >= 20.0) {
		// a lattice: four legs, closing upwards, braced by bays
		const int n = (int)std::ceil (H / 2.5);
		auto leg = [&](int k, double f) {
			double w = 0.9 + (0.35 - 0.9) * f;
			return foot + _V((k == 0 || k == 3) ? -w : w, H * f, k < 2 ? -w : w);
		};
		VkMesh::Part *s = &m.Mat (STEEL);
		for (int k = 0; k < 4; k++) {
			s = &m.Mat (STEEL);
			m.Tube (*s, leg (k, 0.0) - Y * 0.5, leg (k, 1.0), 0.07, 0.05, 5, false);
			for (int i = 0; i < n; i++) {
				double f0 = (double)i / n, f1 = (double)(i + 1) / n;
				m.Bar (m.Mat (STEEL), leg (k, f1), leg ((k + 1) % 4, f1), 0.03);
				m.Bar (m.Mat (STEEL), leg (k, i & 1 ? f1 : f0), leg ((k + 1) % 4, i & 1 ? f0 : f1), 0.03);
			}
			if (!roof) m.Box (m.Mat (CONCRETE), leg (k, 0.0), X, Y, Z, 0.35, 0.25, 0.35);
		}
		// (a platform under the lamps)
		m.Box (m.Mat (STEEL), top, X, Y, Z, 0.75, 0.04, 0.75);
		return;
	}
	const double r1 = H < 3.0 ? 0.03 : 0.045 + 0.0035 * H, r0 = H < 3.0 ? 0.03 : r1 + 0.005 * H;
	m.Tube (m.Mat (STEEL), foot - Y * (roof ? 0.0 : 0.5), top, r0, r1, H < 3.0 ? 6 : 10, false);
	if (H >= 3.0) m.Tube (m.Mat (STEEL), foot, foot + Y * 0.06, r0 * 2.4, r0 * 2.4, 10);
	if (H >= 10.0 && !roof) m.Box (m.Mat (CONCRETE), foot, X, Y, Z, 0.5, 0.2, 0.5);
}

/// a small round lamp: its glass about p, caps under and over it
void Lantern (Maker &m, const VECTOR3 &p, const float *col, double r)
{
	m.Tube (m.Glass (col), p - Y * r, p + Y * r, 0.8 * r, 0.8 * r, 8, false);
	m.Tube (m.Mat (STEEL), p - Y * (1.5 * r), p - Y * r, r, r, 8);
	m.Tube (m.Mat (STEEL), p + Y * r, p + Y * (1.4 * r), r, 0.4 * r, 8);
}

} // namespace

std::vector<VkMesh::Part> Build (std::vector<Lamp> &lamps, std::vector<Extent> &seen)
{
	constexpr double SQUARE = 200.0;  // [m] the small lamps' squares
	constexpr double SMALL_RANGE = 500.0; // [m] ... drawn this near (a stake is there under a pixel wide)
	Maker m;
	if (!Enabled ()) return m.parts;
	for (Lamp &l : lamps) {
		const VECTOR3 p = l.pos;
		const double H = p.y - l.top;
		if (l.drop) { l.held = "dropped"; continue; }
		l.pull = 0.12;
		// (as below: what is no post, mast or tower, nor a floodlight)
		const bool small = l.kind == PAD || l.kind == RUNWAY || l.kind == BEACON || (!l.flood && (l.near <= REACH || H < 1.5));
		m.cur = small ? ((int64_t)std::floor (p.x / SQUARE) << 32 ^ (uint32_t)(int)std::floor (p.z / SQUARE)) | (int64_t)1 << 62 : 0;
		m.field = l.kind == PAD || l.kind == RUNWAY || l.kind == BEACON;
		if (l.kind == PAD || ((l.kind == RUNWAY || l.kind == BEACON) && l.onMesh)) { // (let into the pavement: a low dome)
			VECTOR3 f = _V(p.x, l.top, p.z);
			m.Tube (m.Mat (STEEL), f, f + Y * 0.04, 0.20, 0.17, 10);
			m.Tube (m.Glass (l.col), f + Y * 0.04, f + Y * 0.09, 0.11, 0.07, 8);
			l.held = "inset";
			continue;
		}
		if (l.kind == RUNWAY || l.kind == BEACON) {
			VECTOR3 f = _V(p.x, l.top, p.z);
			m.Tube (m.Mat (YELLOW), f - Y * 0.1, f + Y * 0.03, 0.17, 0.15, 8);
			m.Tube (m.Mat (YELLOW), f + Y * 0.03, p - Y * 0.10, 0.035, 0.035, 6, false);
			m.Tube (m.Mat (YELLOW), p - Y * 0.12, p - Y * 0.05, 0.05, 0.09, 8);
			m.Tube (m.Glass (l.col), p - Y * 0.05, p + Y * 0.08, 0.08, 0.05, 8);
			l.held = "stake";
			continue;
		}
		if (l.flood) {
			const VECTOR3 d = l.dir;
			const bool down = d.y < -0.9;
			// (on a wall or a roof's edge: a bracket to it)
			if (l.near <= REACH) {
				VECTOR3 back = Flood (m, p, d, l.col, 1, 1, 0.6, 0.45);
				if (length (l.at - back) > 0.1) m.Tube (m.Mat (STEEL), l.at, back, 0.045, 0.045, 6, false);
				l.held = "bracket";
				continue;
			}
			if (H > MAX_MAST) continue;
			// (else a mast, behind it: out of its beam)
			VECTOR3 hd = _V(d.x, 0, d.z);
			hd = !down && length (hd) > 1e-3 ? unit (hd) : X;
			VECTOR3 back = down ? Flood (m, p, d, l.col, 1, 1, 0.8, 0.8) : H >= 20.0 ? Flood (m, p, d, l.col, 3, 2, 0.6, 0.5) : Flood (m, p, d, l.col, 2, 1, 0.6, 0.45);
			const double off = H >= 20.0 ? 0.55 : down ? 1.0 : 0.25;
			VECTOR3 top = _V(back.x, 0, back.z) - hd * off + Y * (H >= 20.0 ? p.y - 0.75 : back.y + (down ? 0.12 : 0.1));
			Shaft (m, top, l.top, l.onMesh && l.top > l.ground + 2.0);
			if (H >= 20.0) { // (on posts on its platform)
				VECTOR3 r = unit (crossp (Y, hd));
				for (int s = -1; s <= 1; s += 2) m.Bar (m.Mat (STEEL), top + r * (0.6 * s) + hd * 0.4, back + r * (0.6 * s), 0.05);
			} else m.Tube (m.Mat (STEEL), top - Y * 0.1, back, 0.05, 0.05, 6, false);
			l.held = H >= 20.0 ? "tower" : "mast";
			continue;
		}
		if (l.lit) { l.held = "own", l.pull = 0.3; continue; } // (in its glass)
		if (l.near <= HELD && l.near > 1e-3) { // (at a surface: a bulkhead lamp on it)
			VECTOR3 n = unit (p - l.at);
			m.Tube (m.Mat (STEEL), l.at - n * 0.03, l.at + n * 0.03, 0.13, 0.13, 10);
			m.Tube (m.Glass (l.col), l.at + n * 0.03, l.at + n * 0.10, 0.10, 0.06, 10);
			l.held = "bulkhead";
			continue;
		}
		if (H < 1.5 && p.y - l.at.y < 0.8 * l.near) { // (low over the ground, no wall at hand)
			Lantern (m, p, l.col, 0.06);
			Shaft (m, p - Y * 0.09, l.top, true);
			l.held = "stake";
			continue;
		}
		if (l.near <= REACH) {
			const double r = 0.09;
			Lantern (m, p, l.col, r);
			VECTOR3 q = l.at, e = p - Y * (1.4 * r);
			if (q.y < p.y - 0.6 * l.near) m.Tube (m.Mat (STEEL), q, e, 0.03, 0.03, 6, false); // (from below: a stem)
			else { // (from a wall: a plate, an arm)
				VECTOR3 n = _V(p.x - q.x, 0, p.z - q.z);
				n = length (n) > 1e-3 ? unit (n) : X;
				VECTOR3 w = _V(q.x, e.y, q.z);
				m.Box (m.Mat (STEEL), w, n, Y, crossp (n, Y), 0.02, 0.10, 0.08);
				m.Tube (m.Mat (STEEL), w, e, 0.025, 0.025, 6, false);
			}
			l.held = "bracket";
			continue;
		}
		if (H > MAX_MAST) continue;
		// a lamp post: its lamp a round head, the glass under it
		const double r = H > 12.0 ? 0.42 : 0.28;
		m.Tube (m.Mat (STEEL), p + Y * 0.02, p + Y * 0.12, r, 0.5 * r, 12);
		m.Tube (m.Glass (l.col), p - Y * 0.05, p + Y * 0.02, 0.75 * r, 0.85 * r, 12);
		Shaft (m, p, l.top, l.onMesh && l.top > l.ground + 2.0);
		l.held = "post", l.pull = 0.3;
	}
	seen.assign (m.parts.size (), Extent ());
	for (size_t i = 0; i < m.parts.size (); i++) {
		seen[i].field = m.ofField[i];
		if (!m.square[i]) continue;
		VECTOR3 a = { 1e30, 1e30, 1e30 }, b = { -1e30, -1e30, -1e30 };
		for (const NTVERTEX &v : m.parts[i].vtx)
			a = _V(std::min (a.x, (double)v.x), std::min (a.y, (double)v.y), std::min (a.z, (double)v.z)),
			b = _V(std::max (b.x, (double)v.x), std::max (b.y, (double)v.y), std::max (b.z, (double)v.z));
		seen[i].c = (a + b) * 0.5, seen[i].r = 0.5 * length (b - a) + SMALL_RANGE;
	}
	return m.parts;
}

void Log (const std::string &base, const std::vector<Lamp> &lamps)
{
	const char *f = getenv ("ORBITER_VK_LAMP_LOG");
	if (!f || !*f) return;
	FILE *o = fopen (f, "a");
	if (!o) return;
	for (const Lamp &l : lamps)
		fprintf (o, "%s\t%s\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%d\t%.2f\t%d\t%s\t%.2f %.2f %.2f\n", base.c_str (), KIND_NAME[l.kind], l.pos.x, l.pos.y, l.pos.z,
			l.pos.y - l.ground, l.pos.y - l.top, l.onMesh ? 1 : 0, l.near < 1e29 ? l.near : -1.0, l.inside ? 1 : 0, l.held, l.col[0], l.col[1], l.col[2]);
	fclose (o);
}

} // namespace vklamps
