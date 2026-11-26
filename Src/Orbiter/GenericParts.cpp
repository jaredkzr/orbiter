// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [parts] A definition vessel built from parts: see GenericParts.h.

#include "GenericParts.h"
#include "CollisionHull.h"
#include "Orbiter.h"
#include "Mesh.h"
#include "Log.h"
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
