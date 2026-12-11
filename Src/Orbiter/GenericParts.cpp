// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [parts] A definition vessel built from parts: see GenericParts.h.

#include "GenericParts.h"
#include "CollisionHull.h"
#include "Orbiter.h"
#include "Mesh.h"
#include "Log.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <set>

extern Orbiter *g_pOrbiter;

using namespace vdef;

namespace generic_parts {

bool SolidInertia (const std::vector<convex::Polytope> &solids, Vec3 &centroid, Mat3 &inertia, double *volume)
{
	// tetrahedra from a point inside each solid to its faces' fans: their
	// volumes, first moments and second moments (covariance) about the origin
	double V = 0.0, S[3] = {0, 0, 0}, C[9] = {0};
	for (const convex::Polytope &P : solids) {
		if (P.v.size() < 4) continue;
		Vector o;
		for (const Vector &v : P.v) o += v;
		o /= (double)P.v.size();
		for (const convex::Face &f : P.f)
			for (size_t k = 1; k + 1 < f.idx.size(); k++) {
				const Vector *t[4] = { &o, &P.v[f.idx[0]], &P.v[f.idx[k]], &P.v[f.idx[k + 1]] };
				double vol = std::fabs (dotp (*t[1] - o, crossp (*t[2] - o, *t[3] - o))) / 6.0;
				if (vol <= 0.0) continue;
				Vector s = *t[0] + *t[1] + *t[2] + *t[3];
				V += vol;
				for (int a = 0; a < 3; a++) S[a] += vol * s.data[a] / 4.0;
				for (int a = 0; a < 3; a++)
					for (int b = 0; b < 3; b++) {
						double q = s.data[a] * s.data[b];
						for (int i = 0; i < 4; i++) q += t[i]->data[a] * t[i]->data[b];
						C[a*3 + b] += vol / 20.0 * q;
					}
			}
	}
	if (volume) *volume = V;
	if (V <= 0.0) return false;
	for (int a = 0; a < 3; a++) centroid[a] = S[a] / V;
	// (per unit volume: about the origin, then about the centroid)
	double tr = (C[0] + C[4] + C[8]) / V;
	const Vec3 &c = centroid;
	double c2 = c[0]*c[0] + c[1]*c[1] + c[2]*c[2];
	for (int a = 0; a < 3; a++)
		for (int b = 0; b < 3; b++)
			inertia[a*3 + b] = (a == b ? tr : 0.0) - C[a*3 + b] / V - ((a == b ? c2 : 0.0) - c[a]*c[b]);
	return true;
}

bool PartInertia (const Part &part, const std::string &meshName, Vec3 &centroid, Mat3 &inertia)
{
	std::vector<convex::Polytope> solids;
	if (part.collision == "hulls") {
		for (const auto &h : part.hulls) {
			std::vector<Vector> pts;
			for (const Vec3 &p : h) pts.push_back (Vector (p[0], p[1], p[2]));
			convex::Polytope P;
			if (convex::Build (pts, P)) solids.push_back (std::move (P));
		}
	} else if (!meshName.empty()) {
		// (the hulls Vessel::Hulls makes of the mesh, in its own frame: the same cache)
		if (const Mesh *mesh = g_pOrbiter->LoadMeshGlobal (meshName.c_str()))
			solids = collision::MeshHulls (meshName, *mesh);
	}
	return SolidInertia (solids, centroid, inertia);
}

namespace {
	// the convex outline of points in the plane (monotone chain, counter-clockwise)
	std::vector<std::pair<double, double>> Outline (std::vector<std::pair<double, double>> p)
	{
		std::sort (p.begin(), p.end());
		p.erase (std::unique (p.begin(), p.end()), p.end());
		if (p.size() < 3) return p;
		auto cross = [](const std::pair<double, double> &o, const std::pair<double, double> &a, const std::pair<double, double> &b) {
			return (a.first - o.first) * (b.second - o.second) - (a.second - o.second) * (b.first - o.first);
		};
		std::vector<std::pair<double, double>> h (2 * p.size());
		size_t k = 0;
		for (size_t i = 0; i < p.size(); i++) { while (k >= 2 && cross (h[k - 2], h[k - 1], p[i]) <= 0) k--; h[k++] = p[i]; }
		for (size_t i = p.size() - 1, t = k + 1; i > 0; i--) { while (k >= t && cross (h[k - 2], h[k - 1], p[i - 1]) <= 0) k--; h[k++] = p[i - 1]; }
		h.resize (k - 1);
		return h;
	}
}

std::vector<double> Exposure (const std::vector<Silhouette> &s, int cells)
{
	struct Out { size_t sil; double front; std::vector<std::pair<double, double>> poly; double x0, y0, x1, y1; };
	std::vector<Out> outs;
	double X0 = 1e30, Y0 = 1e30, X1 = -1e30, Y1 = -1e30;
	for (size_t i = 0; i < s.size(); i++)
		for (const auto &h : s[i].hulls) {
			if (h.empty()) continue;
			Out o{ i, -1e30, {}, 1e30, 1e30, -1e30, -1e30 };
			std::vector<std::pair<double, double>> pts;
			for (const Vec3 &q : h) {
				pts.push_back ({ q[0], q[1] });
				o.front = std::max (o.front, q[2]);
				o.x0 = std::min (o.x0, q[0]), o.y0 = std::min (o.y0, q[1]), o.x1 = std::max (o.x1, q[0]), o.y1 = std::max (o.y1, q[1]);
			}
			o.poly = Outline (pts);
			if (o.poly.size() < 3) continue;
			X0 = std::min (X0, o.x0), Y0 = std::min (Y0, o.y0), X1 = std::max (X1, o.x1), Y1 = std::max (Y1, o.y1);
			outs.push_back (std::move (o));
		}
	std::vector<double> frac (s.size(), 1.0);
	if (outs.empty()) return frac;
	double c = std::max (X1 - X0, Y1 - Y0) / std::max (cells, 8);
	if (c <= 0) return frac;
	int nx = (int)std::ceil ((X1 - X0) / c) + 1, ny = (int)std::ceil ((Y1 - Y0) / c) + 1;
	std::vector<double> zf ((size_t)nx * ny, -1e30);   // the front-most hull's front in each cell
	std::vector<int> who ((size_t)nx * ny, -1);        // and its silhouette
	std::vector<int> stamp ((size_t)nx * ny, -1);      // (a silhouette's cells: counted once)
	std::vector<double> area (s.size(), 0.0), seen (s.size(), 0.0);
	auto inside = [](const std::vector<std::pair<double, double>> &p, double x, double y) {
		for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
			if ((p[i].first - p[j].first) * (y - p[j].second) - (p[i].second - p[j].second) * (x - p[j].first) < 0) return false;
		return true;
	};
	auto cellsOf = [&](const Out &o, const std::function<void (size_t)> &f) {
		int i0 = std::max (0, (int)std::floor ((o.x0 - X0) / c)), i1 = std::min (nx - 1, (int)std::ceil ((o.x1 - X0) / c));
		int j0 = std::max (0, (int)std::floor ((o.y0 - Y0) / c)), j1 = std::min (ny - 1, (int)std::ceil ((o.y1 - Y0) / c));
		for (int j = j0; j <= j1; j++)
			for (int i = i0; i <= i1; i++)
				if (inside (o.poly, X0 + (i + 0.5) * c, Y0 + (j + 0.5) * c)) f ((size_t)j * nx + i);
	};
	for (const Out &o : outs)
		cellsOf (o, [&](size_t k) {
			if (stamp[k] != (int)o.sil) stamp[k] = (int)o.sil, area[o.sil] += 1;
			if (o.front > zf[k]) zf[k] = o.front, who[k] = (int)o.sil;
		});
	for (int w : who) if (w >= 0) seen[w] += 1;
	for (size_t i = 0; i < s.size(); i++) if (area[i] > 0) frac[i] = seen[i] / area[i];
	return frac;
}

bool MakeStructure (const VesselDef &def, const MassProps &mp, const std::map<std::string, unsigned> &meshIdx, structure::Explicit &ex)
{
	ex.parts.clear();
	size_t n = def.parts.size();
	if (!n || mp.partCg.size() != n) return false;
	auto index = [&](const std::string &id) -> int {
		for (size_t i = 0; i < n; i++) if (def.parts[i].id == id) return (int)i;
		return -1;
	};
	// structural: mass and an external mesh (the root always)
	std::vector<char> structural (n, 0);
	int root = -1;
	for (size_t i = 0; i < n; i++) {
		const Part &p = def.parts[i];
		const Part &d = DataOf (def, p);
		bool external = d.visibility.find ("external") != std::string::npos || d.visibility.find ("always") != std::string::npos;
		if (p.parent.empty()) root = (int)i;
		structural[i] = d.mass > 0.0 && external && meshIdx.count (p.id);
	}
	if (root < 0) return false;
	structural[root] = 1;
	int ns = 0;
	for (char s : structural) ns += s;
	if (ns < 2) return false;

	// each part's structural owner (itself, or the nearest one above)
	std::vector<int> owner (n, -1);
	std::function<int(int)> ownerOf = [&](int i) -> int {
		if (owner[i] >= 0) return owner[i];
		int o = root;
		std::set<int> seen;
		for (int q = i; q >= 0 && seen.insert (q).second; q = index (def.parts[q].parent))
			if (structural[q]) { o = q; break; }
		return owner[i] = o;
	};
	// the structural tree, breadth first from the root (children in file order)
	std::vector<int> order (1, root), slot (n, -1);
	slot[root] = 0;
	for (size_t k = 0; k < order.size(); k++)
		for (size_t i = 0; i < n; i++) {
			if (!structural[i] || slot[i] >= 0) continue;
			int par = index (def.parts[i].parent);
			if (par >= 0 && ownerOf (par) == order[k]) { slot[i] = (int)order.size(); order.push_back ((int)i); }
		}
	ex.parts.resize (order.size());
	for (size_t k = 0; k < order.size(); k++) {
		const Part &p = def.parts[order[k]];
		const Part &d = DataOf (def, p);
		structure::ExplicitPart &e = ex.parts[k];
		e.name = p.id;
		e.parent = k == 0 ? -1 : slot[ownerOf (index (p.parent))];
		e.loadFactor = d.structure.loadFactor.value_or (0.0);
		e.strength = d.structure.strength.value_or (0.0);
		e.maxTemp = d.structure.maxTemp.value_or (0.0);
		e.leaf = d.structure.leaf;
	}
	// masses and meshes, the parts that are not structural with their owners
	std::vector<double> m (order.size(), 0.0);
	std::vector<Vector> mc (order.size());
	for (size_t i = 0; i < n; i++) {
		int o = slot[ownerOf ((int)i)];
		if (o < 0) o = 0; // (unreachable: with the root)
		structure::ExplicitPart &e = ex.parts[o];
		auto mi = meshIdx.find (def.parts[i].id);
		if (mi != meshIdx.end()) e.meshes.push_back ((int)mi->second);
		double pm = DataOf (def, def.parts[i]).mass;
		const Vec3 &c = mp.partCg[i];
		m[o] += pm;
		mc[o] += Vector (c[0] - mp.cg[0], c[1] - mp.cg[1], c[2] - mp.cg[2]) * pm;
	}
	for (size_t k = 0; k < order.size(); k++) {
		ex.parts[k].mass = m[k];
		if (m[k] > 0.0) ex.parts[k].cg = mc[k] / m[k];
		else {
			const Vec3 &c = mp.partCg[order[k]];
			ex.parts[k].cg = Vector (c[0] - mp.cg[0], c[1] - mp.cg[1], c[2] - mp.cg[2]);
		}
	}
	return true;
}

} // namespace generic_parts
