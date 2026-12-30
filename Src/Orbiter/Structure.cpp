// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Structure.h"
#include "Orbiter.h"
#include "Config.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <tuple>

extern Orbiter *g_pOrbiter;

namespace structure {

	double SignedDistance (const convex::Polytope &h, const Vector &p)
	{
		double d = -1e30;
		for (const convex::Face &f : h.f) d = std::max (d, dotp (f.n, p) - f.d);
		if (h.f.empty()) d = (p - h.centre).length() - h.radius;
		return d;
	}

	// =======================================================================

	bool DamageEnabled ()
	{
		// (ORBITER_DAMAGE=1 or 0: on or off whatever the configuration says)
		static int env = -2;
		if (env == -2) {
			const char *e = getenv ("ORBITER_DAMAGE");
			env = (e && *e) ? (atoi (e) != 0 ? 1 : 0) : -1;
		}
		if (env >= 0) return env == 1;
		return g_pOrbiter->Cfg()->CfgLogicPrm.DamageSetting != 0;
	}

	ClassConfig ReadClassConfig (const char *classname)
	{
		ClassConfig cfg;
		std::string name = std::string ("Damage/") + classname + ".cfg";
		std::ifstream ifs (g_pOrbiter->Cfg()->ConfigPathNoext (name.c_str()));
		if (!ifs.good()) return cfg;
		cfg.found = true;
		std::string line;
		while (std::getline (ifs, line)) {
			size_t c = line.find (';');
			if (c != std::string::npos) line.erase (c);
			std::istringstream ss (line);
			std::string tok;
			if (!(ss >> tok)) continue;
			if (tok == "LOADFACTOR") ss >> cfg.loadFactor;
			else if (tok == "SAFETY") ss >> cfg.safety;
			else if (tok == "LANDINGLOAD") ss >> cfg.landingLoad;
			else if (tok == "STRENGTH") ss >> cfg.strength;
			else if (tok == "PARTS") ss >> cfg.nparts;
			else if (tok == "INDESTRUCTIBLE") cfg.indestructible = true;
			else if (tok == "CRUSHPRESSURE") ss >> cfg.crushPressure;
			else if (tok == "MAXTEMP") ss >> cfg.maxTemp;
			else if (tok == "HEATPOINT") {
				// HEATPOINT <name> POS x y z NORMAL x y z [RADIUS m] [MAXTEMP K] [SKIN J/(m2 K)] [ON part ...] [BEHIND part|point ...]
				auto word = [](std::string s) { std::replace (s.begin(), s.end(), '_', ' '); return s; };
				heatpoints::Point hp;
				ss >> hp.name;
				hp.name = word (hp.name);
				std::string kw;
				std::vector<std::string> *list = nullptr;
				while (ss >> kw) {
					if (kw == "POS") ss >> hp.pos.x >> hp.pos.y >> hp.pos.z, list = nullptr;
					else if (kw == "NORMAL") ss >> hp.normal.x >> hp.normal.y >> hp.normal.z, list = nullptr;
					else if (kw == "RADIUS") ss >> hp.radius, list = nullptr;
					else if (kw == "MAXTEMP") ss >> hp.maxTemp, list = nullptr;
					else if (kw == "SKIN") ss >> hp.skin, list = nullptr;
					else if (kw == "ON") list = &hp.on;
					else if (kw == "BEHIND") list = &hp.behind;
					else if (list) list->push_back (word (kw));
				}
				if (!hp.name.empty() && hp.normal.length() > 0.0 && hp.maxTemp > 0.0 && hp.skin > 0.0) cfg.heat.push_back (hp);
			}
			else if (tok == "PART") {
				// PART <name> BOX x0 y0 z0 x1 y1 z1 [LOADFACTOR g] [STRENGTH N] [MASS kg] [LEAF]
				// PART <name> GROUPS m:g m:g ... [LOADFACTOR g] [STRENGTH N] [MASS kg] [LEAF]
				ClassConfig::Named np;
				ss >> np.name;
				std::replace (np.name.begin(), np.name.end(), '_', ' '); // (names are one word: _ for spaces)
				std::string kw;
				while (ss >> kw) {
					if (kw == "BOX") {
						Vector a, b;
						ss >> a.x >> a.y >> a.z >> b.x >> b.y >> b.z;
						np.box = true;
						for (int i = 0; i < 3; i++)
							np.lo.data[i] = std::min (a.data[i], b.data[i]), np.hi.data[i] = std::max (a.data[i], b.data[i]);
					} else if (kw == "GROUPS") {
						std::string g;
						while (ss >> g) {
							int m, k;
							if (sscanf (g.c_str(), "%d:%d", &m, &k) == 2) np.groups.push_back ({m, k});
							else { kw = g; break; }
						}
						if (kw == "LOADFACTOR") ss >> np.loadFactor;
						else if (kw == "STRENGTH") ss >> np.strength;
						else if (kw == "MASS") ss >> np.mass;
						else if (kw == "LEAF") np.leaf = true;
					} else if (kw == "LEAF") np.leaf = true;
					else if (kw == "LOADFACTOR") ss >> np.loadFactor;
					else if (kw == "STRENGTH") ss >> np.strength;
					else if (kw == "MASS") ss >> np.mass;
				}
				if (!np.name.empty() && (np.box || !np.groups.empty())) cfg.parts.push_back (np);
			}
		}
		return cfg;
	}

	// =======================================================================

	namespace {

		uint64_t Mix (uint64_t x)
		{
			// (splitmix64)
			x += 0x9e3779b97f4a7c15ull;
			x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
			x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
			return x ^ (x >> 31);
		}

		double Uniform (uint64_t seed, uint64_t i)
		{
			return (Mix (seed ^ Mix (i)) >> 11) * (1.0 / 9007199254740992.0);
		}

		// a name from where the part lies in the vessel's bounding box
		std::string Locate (const Vector &p, const Vector &lo, const Vector &hi)
		{
			auto side = [&](int i, const char *neg, const char *pos) -> std::string {
				double c = 0.5 * (lo.data[i] + hi.data[i]), e = 0.5 * (hi.data[i] - lo.data[i]);
				if (e <= 0.0) return "";
				double u = (p.data[i] - c) / e;
				return u < -0.33 ? neg : u > 0.33 ? pos : "";
			};
			std::string s;
			for (const std::string &w : { side (2, "aft", "forward"), side (0, "left", "right"), side (1, "lower", "upper") })
				if (!w.empty()) s += (s.empty() ? "" : " ") + w;
			return s.empty() ? "centre section" : s + " section";
		}
	}

	namespace {
		typedef std::tuple<int,int,int> Cell;
		uint64_t CellKey (int x, int y, int z)
		{
			return (uint64_t)(uint32_t)(x + 0x100000) << 42 | (uint64_t)(uint32_t)(y + 0x100000) << 21 | (uint32_t)(z + 0x100000);
		}
		const int NEAR_SHELLS = 6; // (PartAt: the cells searched about a point; beyond, all)
	}

	void Model::Build (const std::vector<convex::Polytope> &hulls, const std::vector<Triangle> &tris,
		double emass, double size, const ClassConfig &cfg, uint64_t seed)
	{
		parts.clear();
		explicit_ = false;
		triCell.clear();
		cellNbr.clear();
		crushPressure = cfg.crushPressure;
		loadFactor = cfg.loadFactor, safety = cfg.safety, landingLoad = cfg.landingLoad;
		maxTemp = cfg.maxTemp;
		hullPart.assign (hulls.size(), 0);
		triPart.assign (tris.size(), 0);
		cells.clear();
		cellPart.clear();
		cellIndex.clear();
		indestructible = cfg.indestructible;
		const int nh = (int)hulls.size();

		// The surface is sampled into cells of a grid (symmetric about x = 0):
		// the cells are the elements clustered into parts. Each triangle
		// belongs to the cell of its centre; its area is shared by the cells
		// it covers, and cells next to each other are connected.
		cellSize = std::clamp (size / 25.0, 0.05, 2.0);
		const double cs = cellSize;
		auto cellOf = [cs](const Vector &x) {
			return Cell ((int)std::floor (x.x / cs), (int)std::floor (x.y / cs), (int)std::floor (x.z / cs));
		};
		std::map<Cell,int> cellIdx;
		std::vector<double> w;                  // area in each cell
		std::vector<Vector> wp;                 // area-weighted sum of positions
		std::vector<std::map<std::pair<int,int>,double>> grpArea; // area by mesh group
		// (one sample and the next mostly fall into the same cell and group: not
		// searched for again - 300000 triangles took 0.15 s)
		Cell last;
		int lastIdx = -1;
		auto cellAt = [&](const Cell &c) {
			if (lastIdx >= 0 && c == last) return lastIdx;
			last = c;
			auto it = cellIdx.find (c);
			if (it != cellIdx.end()) return lastIdx = it->second;
			int i = (int)cells.size();
			cellIdx[c] = i;
			cells.push_back (Vector ((std::get<0>(c) + 0.5) * cs, (std::get<1>(c) + 0.5) * cs, (std::get<2>(c) + 0.5) * cs));
			w.push_back (0.0), wp.push_back (Vector(0,0,0)), grpArea.emplace_back();
			return lastIdx = i;
		};
		std::vector<int> triCell (tris.size());
		double atot = 0.0;
		for (size_t t = 0; t < tris.size(); t++) {
			const Triangle &tr = tris[t];
			Vector c ((tr.a + tr.b + tr.c) / 3.0);
			double a = 0.5 * crossp (tr.b - tr.a, tr.c - tr.a).length();
			atot += a;
			triCell[t] = cellAt (cellOf (c));
			double emax = std::max ({(tr.b - tr.a).length(), (tr.c - tr.b).length(), (tr.a - tr.c).length()});
			int n = std::clamp ((int)std::ceil (emax / cs), 1, 64);
			int ns = (n + 1) * (n + 2) / 2;
			int gi = -1;
			double *ga = nullptr; // (the group's area in cell gi)
			for (int i = 0; i <= n; i++)
				for (int j = 0; i + j <= n; j++) {
					double u = (double)i / n, v = (double)j / n;
					Vector x (tr.a + (tr.b - tr.a) * u + (tr.c - tr.a) * v);
					int ci = cellAt (cellOf (x));
					w[ci] += a / ns, wp[ci] += x * (a / ns);
					if (ci != gi) gi = ci, ga = &grpArea[ci][{tr.mesh, tr.group}];
					*ga += a / ns;
				}
		}
		const int ne = (int)cells.size();
		for (int e = 0; e < ne; e++)
			cellIndex[CellKey ((int)std::floor (cells[e].x / cs), (int)std::floor (cells[e].y / cs), (int)std::floor (cells[e].z / cs))] = e;
		if (!ne) { // (no triangles: a single part)
			Part core;
			core.name = "core";
			core.mass = core.subtreeMass = emass;
			core.loadFactor = cfg.loadFactor;
			core.maxTemp = cfg.maxTemp;
			core.radius = size;
			for (int h = 0; h < nh; h++) core.hulls.push_back (h);
			parts.push_back (core);
			return;
		}
		std::vector<Vector> p (ne);
		std::vector<double> wc (ne);
		double wtot = 0.0;
		for (int e = 0; e < ne; e++) {
			p[e] = w[e] > 0.0 ? wp[e] / w[e] : cells[e];
			wc[e] = std::max (w[e], 1e-9 * (atot + 1.0));
			wtot += wc[e];
		}
		std::vector<std::vector<int>> adj (ne);
		for (const auto &ci : cellIdx) {
			const Cell &c = ci.first;
			for (int dx = -1; dx <= 1; dx++)
				for (int dy = -1; dy <= 1; dy++)
					for (int dz = -1; dz <= 1; dz++) {
						if (!dx && !dy && !dz) continue;
						auto it = cellIdx.find (Cell (std::get<0>(c) + dx, std::get<1>(c) + dy, std::get<2>(c) + dz));
						if (it != cellIdx.end()) adj[ci.second].push_back (it->second);
					}
		}

		// named parts first
		std::vector<int> label (ne, -1);
		std::vector<bool> named;
		int nlabel = 0;
		for (const ClassConfig::Named &np : cfg.parts) {
			for (int e = 0; e < ne; e++) {
				if (label[e] >= 0) continue;
				bool in = false;
				if (np.box) {
					in = true;
					for (int i = 0; i < 3; i++)
						if (p[e].data[i] < np.lo.data[i] || p[e].data[i] > np.hi.data[i]) in = false;
				} else {
					double ain = 0.0, aall = 0.0;
					for (const auto &ga : grpArea[e]) {
						aall += ga.second;
						if (std::find (np.groups.begin(), np.groups.end(), ga.first) != np.groups.end()) ain += ga.second;
					}
					in = aall > 0.0 && ain > 0.5 * aall;
				}
				if (in) label[e] = nlabel;
			}
			named.push_back (true);
			nlabel++;
		}

		// mirror symmetry about the x = 0 plane (most vessels): mirrored cells
		// found among them, by area
		bool sym = false;
		{
			double am = 0.0;
			for (const auto &ci : cellIdx) {
				const Cell &c = ci.first;
				if (cellIdx.count (Cell (-std::get<0>(c) - 1, std::get<1>(c), std::get<2>(c)))) am += wc[ci.second];
			}
			sym = am > 0.8 * wtot;
		}

		// the others clustered (k-means, weighted by area; started from the
		// heaviest cell and then from those furthest from the centres so far).
		// Symmetric: clustered folded onto one side, then clusters away from
		// the plane split into a left and a right part.
		std::vector<int> rest;
		for (int e = 0; e < ne; e++) if (label[e] < 0) rest.push_back (e);
		int k = cfg.nparts > 0 ? cfg.nparts : std::clamp ((int)std::lround (size), 4, 32);
		if (sym) k = (k * 2 + 2) / 3; // (most clusters give two parts)
		k = std::min (k, (int)rest.size());
		std::vector<Vector> q (p);
		if (sym) for (Vector &x : q) x.x = std::abs (x.x);
		if (k > 0) {
			std::vector<Vector> c;
			int e0 = rest[0];
			for (int e : rest) if (wc[e] > wc[e0]) e0 = e;
			c.push_back (q[e0]);
			while ((int)c.size() < k) {
				int be = -1;
				double bd = -1.0;
				for (int e : rest) {
					double d = 1e30;
					for (const Vector &x : c) d = std::min (d, (q[e] - x).length2());
					d *= wc[e]; // (no tiny seeds far out)
					if (d > bd) bd = d, be = e;
				}
				if (be < 0 || bd <= 0.0) break;
				c.push_back (q[be]);
			}
			k = (int)c.size();
			std::vector<int> lab (ne, -1);
			for (int it = 0; it < 100; it++) {
				bool changed = false;
				for (int e : rest) {
					int best = 0;
					for (int j = 1; j < k; j++)
						if ((q[e] - c[j]).length2() < (q[e] - c[best]).length2()) best = j;
					if (lab[e] != best) lab[e] = best, changed = true;
				}
				if (!changed) break;
				std::vector<Vector> s (k);
				std::vector<double> sw (k, 0.0);
				for (int e : rest) s[lab[e]] += q[e] * wc[e], sw[lab[e]] += wc[e];
				for (int j = 0; j < k; j++) if (sw[j] > 0.0) c[j] = s[j] / sw[j];
			}
			// (split: the clusters which do not reach across the plane)
			std::vector<double> sw (k, 0.0), swp (k, 0.0);
			for (int e : rest) {
				sw[lab[e]] += wc[e];
				if (std::abs (cells[e].x) < cs) swp[lab[e]] += wc[e];
			}
			for (int j = 0; j < k; j++) {
				bool split = sym && swp[j] < 0.02 * sw[j];
				int l0 = nlabel;
				named.push_back (false), nlabel++;
				int l1 = l0;
				if (split) l1 = nlabel++, named.push_back (false);
				for (int e : rest)
					if (lab[e] == j) label[e] = (split && cells[e].x < 0.0) ? l1 : l0;
			}
		}

		// automatic parts made connected: pieces of a cluster apart from its
		// largest go to the part they touch most (or become parts of their own)
		for (int pass = 0; pass < 5; pass++) {
			bool changed = false;
			std::vector<int> comp (ne, -1);
			std::vector<std::vector<int>> comps;
			for (int e = 0; e < ne; e++) {
				if (comp[e] >= 0 || named[label[e]]) continue;
				std::vector<int> qq (1, e);
				comp[e] = (int)comps.size();
				for (size_t i = 0; i < qq.size(); i++)
					for (int j : adj[qq[i]])
						if (comp[j] < 0 && label[j] == label[e]) comp[j] = comp[e], qq.push_back (j);
				comps.push_back (qq);
			}
			std::vector<int> largest (nlabel, -1);
			std::vector<double> lw (nlabel, -1.0);
			for (size_t ci = 0; ci < comps.size(); ci++) {
				double sw = 0.0;
				for (int e : comps[ci]) sw += wc[e];
				int l = label[comps[ci][0]];
				if (sw > lw[l]) lw[l] = sw, largest[l] = (int)ci;
			}
			for (size_t ci = 0; ci < comps.size(); ci++) {
				int l = label[comps[ci][0]];
				if (largest[l] == (int)ci) continue;
				std::map<int,int> touch;
				for (int e : comps[ci]) for (int j : adj[e]) if (label[j] != l) touch[label[j]]++;
				int nl = -1, nt = 0;
				for (const auto &t : touch) if (t.second > nt) nt = t.second, nl = t.first;
				if (nl < 0) { nl = nlabel++; named.push_back (false); }
				for (int e : comps[ci]) label[e] = nl;
				changed = true;
			}
			if (!changed) break;
		}

		// small automatic parts merged into the part they touch most (or the nearest)
		{
			std::vector<double> la (nlabel, 0.0);
			std::vector<Vector> lp (nlabel);
			for (int e = 0; e < ne; e++) la[label[e]] += wc[e], lp[label[e]] += p[e] * wc[e];
			for (int l = 0; l < nlabel; l++) if (la[l] > 0.0) lp[l] /= la[l];
			for (int l = 0; l < nlabel; l++) {
				if (named[l] || la[l] <= 0.0 || la[l] >= 0.01 * wtot) continue;
				std::map<int,int> touch;
				for (int e = 0; e < ne; e++)
					if (label[e] == l) for (int j : adj[e]) if (label[j] != l) touch[label[j]]++;
				int nl = -1, nt = 0;
				for (const auto &t : touch) if (t.second > nt) nt = t.second, nl = t.first;
				if (nl < 0) {
					double bd = 1e30;
					for (int m = 0; m < nlabel; m++)
						if (m != l && la[m] > 0.0 && (lp[m] - lp[l]).length() < bd) bd = (lp[m] - lp[l]).length(), nl = m;
				}
				if (nl < 0) continue;
				for (int e = 0; e < ne; e++) if (label[e] == l) label[e] = nl;
				lp[nl] = (lp[nl] * la[nl] + lp[l] * la[l]) / (la[nl] + la[l]);
				la[nl] += la[l], la[l] = 0.0;
			}
		}

		// labels in use, numbered
		std::vector<int> idx (nlabel, -1);
		std::vector<int> labOf;
		for (int e = 0; e < ne; e++)
			if (idx[label[e]] < 0) idx[label[e]] = (int)labOf.size(), labOf.push_back (label[e]);
		const int np = (int)labOf.size();
		for (int e = 0; e < ne; e++) label[e] = idx[label[e]];

		// connections between the parts (number of neighbouring cells)
		std::vector<std::map<int,int>> link (np);
		for (int e = 0; e < ne; e++)
			for (int j : adj[e])
				if (label[j] != label[e]) link[label[e]][label[j]]++;

		// part areas and centres
		std::vector<double> la (np, 0.0);
		std::vector<Vector> lp (np);
		for (int e = 0; e < ne; e++) la[label[e]] += wc[e], lp[label[e]] += p[e] * wc[e];
		for (int l = 0; l < np; l++) if (la[l] > 0.0) lp[l] /= la[l];

		// the core part: at the vessel's origin (the cell nearest to it)
		int core = 0;
		{
			double bd = 1e30;
			for (int e = 0; e < ne; e++)
				if (p[e].length() < bd) bd = p[e].length(), core = label[e];
		}

		// tree: each part hangs from a part it touches that is one step
		// nearer the core (the one it touches most); parts touching none of
		// those hang from the nearest part (by centre) already in the tree.
		// Nothing hangs from a leaf (a solar array between two modules: the
		// outer module hangs from the inner one, not from the array).
		auto leaf = [&](int l) { return labOf[l] < (int)cfg.parts.size() && cfg.parts[labOf[l]].leaf; };
		std::vector<int> par (np, -1);
		std::vector<bool> in (np, false);
		in[core] = true;
		std::vector<int> front (1, core);
		int nin = 1;
		while (nin < np) {
			std::vector<int> next;
			std::map<int,std::pair<int,int>> best; // part -> (links, parent)
			for (int a : front)
				for (const auto &l : link[a]) {
					if (leaf (a)) break;
					if (in[l.first]) continue;
					auto it = best.find (l.first);
					if (it == best.end() || l.second > it->second.first) best[l.first] = {l.second, a};
				}
			for (const auto &b : best) {
				par[b.first] = b.second.second, in[b.first] = true, nin++;
				next.push_back (b.first);
			}
			if (next.empty()) {
				int ba = -1, bb = -1;
				double bd = 1e30;
				for (int a = 0; a < np; a++) {
					if (!in[a] || (leaf (a) && a != core)) continue;
					for (int b = 0; b < np; b++)
						if (!in[b] && (lp[a] - lp[b]).length() < bd) bd = (lp[a] - lp[b]).length(), ba = a, bb = b;
				}
				par[bb] = ba, in[bb] = true, nin++;
				next.push_back (bb);
			}
			front = next;
		}

		// numbered from the core outwards (parents before children)
		std::vector<std::vector<int>> ch (np);
		for (int l = 0; l < np; l++) if (par[l] >= 0) ch[par[l]].push_back (l);
		std::vector<int> order (1, core);
		for (size_t i = 0; i < order.size(); i++)
			for (int c : ch[order[i]]) order.push_back (c);
		std::vector<int> num (np);
		for (int i = 0; i < np; i++) num[order[i]] = i;

		cellPart.resize (ne);
		for (int e = 0; e < ne; e++) cellPart[e] = num[label[e]];
		for (size_t t = 0; t < tris.size(); t++) triPart[t] = cellPart[triCell[t]];
		// small groups of the meshes (doors, struts, antennas: pieces of their
		// own) are not cut: all to the part with most of their area
		{
			std::map<std::pair<int,int>, std::vector<size_t>> grp;
			for (size_t t = 0; t < tris.size(); t++) grp[{ tris[t].mesh, tris[t].group }].push_back (t);
			for (auto &g : grp) {
				Vector glo (1e30, 1e30, 1e30), ghi (-1e30, -1e30, -1e30);
				std::map<int, double> area;
				for (size_t t : g.second) {
					const Triangle &tr = tris[t];
					for (const Vector *v : { &tr.a, &tr.b, &tr.c })
						for (int i = 0; i < 3; i++) glo.data[i] = std::min (glo.data[i], v->data[i]), ghi.data[i] = std::max (ghi.data[i], v->data[i]);
					area[triPart[t]] += crossp (tr.b - tr.a, tr.c - tr.a).length();
				}
				if (area.size() < 2 || (ghi - glo).length() > SMALL_GROUP * size) continue;
				int best = std::max_element (area.begin(), area.end(),
					[] (const std::pair<const int,double> &a, const std::pair<const int,double> &b) { return a.second < b.second; })->first;
				for (size_t t : g.second) triPart[t] = best;
			}
		}
		this->triCell = triCell;
		cellNbr.assign (ne, 0);
		for (int e = 0; e < ne; e++) {
			if (cellPart[e] < 64) cellNbr[e] |= 1ull << cellPart[e];
			for (int j : adj[e])
				if (cellPart[j] < 64) cellNbr[e] |= 1ull << cellPart[j];
		}

		// bounding box of the vessel (names)
		Vector lo (1e30, 1e30, 1e30), hi (-1e30, -1e30, -1e30);
		for (int e = 0; e < ne; e++)
			for (int i = 0; i < 3; i++) lo.data[i] = std::min (lo.data[i], p[e].data[i]), hi.data[i] = std::max (hi.data[i], p[e].data[i]);

		parts.resize (np);
		for (int i = 0; i < np; i++) {
			Part &pt = parts[i];
			int l = order[i];
			pt.parent = par[l] >= 0 ? num[par[l]] : -1;
			pt.area = la[l];
			pt.cg = lp[l];
			pt.mass = emass * la[l] / wtot;
			pt.loadFactor = cfg.loadFactor;
			pt.maxTemp = cfg.maxTemp;
		}
		for (int e = 0; e < ne; e++) {
			Part &pt = parts[cellPart[e]];
			pt.radius = std::max (pt.radius, (cells[e] - pt.cg).length() + 0.87 * cs);
		}

		// projected areas (of a closed surface: half the sum of |n_j| over its area)
		for (size_t t = 0; t < tris.size(); t++) {
			const Triangle &tr = tris[t];
			Vector n (crossp (tr.b - tr.a, tr.c - tr.a));
			double a2 = n.length();
			if (a2 <= 0.0) continue;
			Vector c ((tr.a + tr.b + tr.c) / 3.0);
			Part &pt = parts[triPart[t]];
			for (int j = 0; j < 3; j++) {
				double w = 0.25 * std::abs (n.data[j]); // (0.5 |n_j|/|n| * area, area = |n|/2)
				pt.proj.data[j] += w;
				pt.projc[j] += c * w;
			}
		}
		for (Part &pt : parts)
			for (int j = 0; j < 3; j++)
				pt.projc[j] = pt.proj.data[j] > 0.0 ? pt.projc[j] / pt.proj.data[j] : pt.cg;

		// the vessel's hulls: each to the part of the cell nearest its centre
		for (int h = 0; h < nh; h++) {
			hullPart[h] = PartAt (hulls[h].centre);
			parts[hullPart[h]].hulls.push_back (h);
		}

		// names and settings of the named parts
		std::vector<int> namedOf (np, -1);
		for (int l = 0; l < np; l++)
			if (labOf[l] < (int)cfg.parts.size()) namedOf[num[l]] = labOf[l];
		std::map<std::string,int> used;
		for (int i = 0; i < np; i++) {
			Part &pt = parts[i];
			if (namedOf[i] >= 0) {
				const ClassConfig::Named &nc = cfg.parts[namedOf[i]];
				pt.name = nc.name;
				if (nc.loadFactor > 0.0) pt.loadFactor = nc.loadFactor;
			} else {
				pt.name = i == 0 ? std::string ("core") : Locate (pt.cg, lo, hi);
			}
			int n = ++used[pt.name];
			if (n > 1) pt.name += " " + std::to_string (n);
		}

		// named parts with a mass of their own (light solar arrays on a
		// heavy station): the rest of the empty mass shared by area as before
		{
			double fixedMass = 0.0, freeMass = 0.0;
			for (int i = 0; i < np; i++) {
				if (namedOf[i] >= 0 && cfg.parts[namedOf[i]].mass > 0.0) fixedMass += cfg.parts[namedOf[i]].mass;
				else freeMass += parts[i].mass;
			}
			if (fixedMass > 0.0 && fixedMass < emass && freeMass > 0.0) {
				double scale = (emass - fixedMass) / freeMass;
				for (int i = 0; i < np; i++) {
					if (namedOf[i] >= 0 && cfg.parts[namedOf[i]].mass > 0.0) parts[i].mass = cfg.parts[namedOf[i]].mass;
					else parts[i].mass *= scale;
				}
			}
		}

		// joints
		for (int i = np - 1; i >= 0; i--) {
			parts[i].subtreeMass += parts[i].mass;
			if (parts[i].parent >= 0) {
				parts[parts[i].parent].subtreeMass += parts[i].subtreeMass;
				parts[parts[i].parent].children.insert (parts[parts[i].parent].children.begin(), i);
			}
		}
		for (int i = 0; i < np; i++) {
			Part &pt = parts[i];
			if (pt.parent < 0) { pt.strength = 0.0; continue; }
			pt.spread = 1.0 + STRENGTH_SPREAD * (2.0 * Uniform (seed, i) - 1.0);
			pt.strength = pt.loadFactor * cfg.safety * G0 * pt.subtreeMass * pt.spread;
			if (namedOf[i] >= 0 && cfg.parts[namedOf[i]].strength > 0.0)
				pt.strength = cfg.parts[namedOf[i]].strength, pt.fixed = true;
			else if (cfg.strength > 0.0) // (the class's: at least this, still varied a little - inner joints carry more)
				pt.strength = std::max (pt.strength, cfg.strength * pt.spread);
		}
	}

	// =======================================================================
	// [parts] A structure given as parts and joints

	void Model::BuildExplicit (const std::vector<convex::Polytope> &hulls, const std::vector<int> &hullMesh,
		const std::vector<Triangle> &tris, double emass, double size, const ClassConfig &cfg, uint64_t seed,
		const Explicit &ex)
	{
		parts.clear();
		triCell.clear();
		cellNbr.clear();
		cells.clear();
		cellPart.clear();
		cellIndex.clear();
		explicit_ = true;
		crushPressure = cfg.crushPressure;
		loadFactor = cfg.loadFactor, safety = cfg.safety, landingLoad = cfg.landingLoad;
		maxTemp = cfg.maxTemp;
		indestructible = cfg.indestructible;
		const int np = (int)ex.parts.size();
		hullPart.assign (hulls.size(), 0);
		triPart.assign (tris.size(), 0);
		if (!np) return;

		// each mesh's part
		std::map<int,int> meshPart;
		for (int i = 0; i < np; i++)
			for (int m : ex.parts[i].meshes) meshPart[m] = i;
		auto partOfMesh = [&](int m) { auto it = meshPart.find (m); return it == meshPart.end() ? 0 : it->second; };

		// the parts, as given (their masses shared out as the empty mass)
		parts.resize (np);
		double msum = 0.0;
		for (const ExplicitPart &e : ex.parts) msum += std::max (e.mass, 0.0);
		double mscale = msum > 0.0 ? emass / msum : 0.0;
		for (int i = 0; i < np; i++) {
			const ExplicitPart &e = ex.parts[i];
			Part &pt = parts[i];
			pt.name = e.name;
			pt.parent = i == 0 ? -1 : (e.parent >= 0 && e.parent < i ? e.parent : 0);
			pt.mass = msum > 0.0 ? std::max (e.mass, 0.0) * mscale : emass / np;
			pt.cg = e.cg;
			pt.loadFactor = e.loadFactor > 0.0 ? e.loadFactor : cfg.loadFactor;
			pt.maxTemp = e.maxTemp > 0.0 ? e.maxTemp : cfg.maxTemp;
		}

		// the surface in cells (PartAt, and the triangles at a joint): each
		// cell the part with most of the area in it; each triangle its mesh's part
		cellSize = std::clamp (size / 25.0, 0.05, 2.0);
		const double cs = cellSize;
		std::map<Cell,int> cellIdx;
		std::vector<std::map<int,double>> cellArea;
		auto cellAt = [&](const Vector &x) {
			Cell c ((int)std::floor (x.x / cs), (int)std::floor (x.y / cs), (int)std::floor (x.z / cs));
			auto it = cellIdx.find (c);
			if (it != cellIdx.end()) return it->second;
			int i = (int)cells.size();
			cellIdx[c] = i;
			cells.push_back (Vector ((std::get<0>(c) + 0.5) * cs, (std::get<1>(c) + 0.5) * cs, (std::get<2>(c) + 0.5) * cs));
			cellArea.emplace_back ();
			return i;
		};
		triCell.resize (tris.size());
		for (size_t t = 0; t < tris.size(); t++) {
			const Triangle &tr = tris[t];
			int part = partOfMesh (tr.mesh);
			triPart[t] = part;
			double a = 0.5 * crossp (tr.b - tr.a, tr.c - tr.a).length();
			parts[part].area += a;
			triCell[t] = cellAt ((tr.a + tr.b + tr.c) / 3.0);
			double emax = std::max ({(tr.b - tr.a).length(), (tr.c - tr.b).length(), (tr.a - tr.c).length()});
			int n = std::clamp ((int)std::ceil (emax / cs), 1, 64);
			int ns = (n + 1) * (n + 2) / 2;
			for (int i = 0; i <= n; i++)
				for (int j = 0; i + j <= n; j++) {
					double u = (double)i / n, v = (double)j / n;
					cellArea[cellAt (tr.a + (tr.b - tr.a) * u + (tr.c - tr.a) * v)][part] += a / ns;
				}
		}
		const int ne = (int)cells.size();
		cellPart.assign (ne, 0);
		for (int e = 0; e < ne; e++) {
			double best = -1.0;
			for (const auto &pa : cellArea[e]) if (pa.second > best) best = pa.second, cellPart[e] = pa.first;
			cellIndex[CellKey ((int)std::floor (cells[e].x / cs), (int)std::floor (cells[e].y / cs), (int)std::floor (cells[e].z / cs))] = e;
		}
		cellNbr.assign (ne, 0);
		for (const auto &ci : cellIdx) {
			const Cell &c = ci.first;
			int e = ci.second;
			for (const auto &pa : cellArea[e]) if (pa.first < 64) cellNbr[e] |= 1ull << pa.first;
			for (int dx = -1; dx <= 1; dx++)
				for (int dy = -1; dy <= 1; dy++)
					for (int dz = -1; dz <= 1; dz++) {
						auto it = cellIdx.find (Cell (std::get<0>(c) + dx, std::get<1>(c) + dy, std::get<2>(c) + dz));
						if (it != cellIdx.end() && cellPart[it->second] < 64) cellNbr[e] |= 1ull << cellPart[it->second];
					}
		}
		for (int e = 0; e < ne; e++) {
			Part &pt = parts[cellPart[e]];
			pt.radius = std::max (pt.radius, (cells[e] - pt.cg).length() + 0.87 * cs);
		}

		// projected areas (as Build)
		for (size_t t = 0; t < tris.size(); t++) {
			const Triangle &tr = tris[t];
			Vector n (crossp (tr.b - tr.a, tr.c - tr.a));
			if (n.length() <= 0.0) continue;
			Vector c ((tr.a + tr.b + tr.c) / 3.0);
			Part &pt = parts[triPart[t]];
			for (int j = 0; j < 3; j++) {
				double w = 0.25 * std::abs (n.data[j]);
				pt.proj.data[j] += w;
				pt.projc[j] += c * w;
			}
		}
		for (Part &pt : parts)
			for (int j = 0; j < 3; j++)
				pt.projc[j] = pt.proj.data[j] > 0.0 ? pt.projc[j] / pt.proj.data[j] : pt.cg;

		// the hulls: each the part of its mesh (else the part nearest its centre)
		for (size_t h = 0; h < hulls.size(); h++) {
			int m = h < hullMesh.size() ? hullMesh[h] : -1;
			int part = m >= 0 && meshPart.count (m) ? meshPart[m] : PartAt (hulls[h].centre);
			if (part < 0) part = 0;
			hullPart[h] = part;
			parts[part].hulls.push_back ((int)h);
			parts[part].radius = std::max (parts[part].radius, (hulls[h].centre - parts[part].cg).length() + hulls[h].radius);
		}

		// joints (as Build): the given strengths are fixed
		for (int i = np - 1; i >= 0; i--) {
			parts[i].subtreeMass += parts[i].mass;
			if (parts[i].parent >= 0) {
				parts[parts[i].parent].subtreeMass += parts[i].subtreeMass;
				parts[parts[i].parent].children.insert (parts[parts[i].parent].children.begin(), i);
			}
		}
		for (int i = 0; i < np; i++) {
			Part &pt = parts[i];
			if (pt.parent < 0) { pt.strength = 0.0; continue; }
			pt.spread = 1.0 + STRENGTH_SPREAD * (2.0 * Uniform (seed, i) - 1.0);
			pt.strength = pt.loadFactor * cfg.safety * G0 * pt.subtreeMass * pt.spread;
			// (a strength given is the joint's own, a weak link: what the core
			// side takes before the vessel breaks up is the design's)
			if (ex.parts[i].strength > 0.0) pt.coreRef = pt.strength, pt.strength = ex.parts[i].strength, pt.fixed = true;
			else if (cfg.strength > 0.0) pt.strength = std::max (pt.strength, cfg.strength * pt.spread);
		}
	}

	int Model::PartNamed (const std::string &name) const
	{
		for (size_t i = 0; i < parts.size(); i++) if (parts[i].name == name) return (int)i;
		return -1;
	}

	void Model::DesignCase (const std::vector<Vector> &F, const Vector &a, double extra)
	{
		if (F.size() != parts.size()) return;
		std::vector<Vector> L (parts.size());
		for (size_t j = parts.size(); j-- > 0; ) {
			const Part &p = parts[j];
			L[j] += a * (p.mass + (j == 0 ? extra : 0.0)) - F[j];
			if (p.parent >= 0) L[p.parent] += L[j];
		}
		for (size_t j = 1; j < parts.size(); j++) {
			Part &p = parts[j];
			if (!p.fixed) p.strength = std::max (p.strength, safety * L[j].length() * p.spread);
		}
	}

	void Model::AirLoads (const Vector &F, const Vector &M, const std::vector<char> &lost, std::vector<Vector> &on) const
	{
		const size_t np = parts.size();
		if (on.size() != np) on.resize (np);
		std::vector<Vector> f (np);
		auto Gone = [&](size_t j) { return j < lost.size() && lost[j]; };
		Vector A;
		for (size_t j = 0; j < np; j++) if (!Gone (j)) A += parts[j].proj;
		// a moment's share of the pressure along axis k: changing evenly with the places u (and v) of the parts, no force in
		// all, sum (g u) = mu, sum (g v) = mv. By their areas; a small part - a leg far ahead, a bell - takes no more than
		// swings its own mass, or its joint would bear the ship's turning
		std::vector<double> ga (np), gm (np);
		auto Gradient = [&](int k, int u, int v, double mu, double mv) {
			for (std::vector<double> *g : {&ga, &gm}) {
				auto W = [&](size_t j) { return Gone (j) ? 0.0 : g == &ga ? parts[j].proj.data[k] : parts[j].mass; };
				auto At = [&](size_t j, int q) { return q < 0 ? 0.0 : g == &ga ? parts[j].projc[k].data[q] : parts[j].cg.data[q]; };
				double s0 = 0.0, um = 0.0, vm = 0.0, uu = 0.0, uv = 0.0, vv = 0.0, ku = 0.0, kv = 0.0;
				for (size_t j = 0; j < np; j++) { const double a = W (j); s0 += a, um += a * At (j, u), vm += a * At (j, v); }
				if (s0 > 0.0) um /= s0, vm /= s0;
				for (size_t j = 0; j < np; j++) { const double a = W (j), x = At (j, u) - um, z = At (j, v) - vm; uu += a*x*x, uv += a*x*z, vv += a*z*z; }
				const double eps = 1e-3 * s0, det = uu*vv - uv*uv;
				if (uu > eps && vv > eps && det > 1e-4 * uu*vv) ku = (mu*vv - mv*uv) / det, kv = (mv*uu - mu*uv) / det;
				else if (uu >= vv && uu > eps) ku = mu / uu; // (parts in a line; one part: even)
				else if (vv > eps) kv = mv / vv;
				for (size_t j = 0; j < np; j++) (*g)[j] = W (j) * (ku * (At (j, u) - um) + kv * (At (j, v) - vm));
			}
			for (size_t j = 0; j < np; j++)
				if (parts[j].proj.data[k] < 0.03 * A.data[k]) ga[j] = std::clamp (ga[j], -std::fabs (gm[j]), std::fabs (gm[j]));
		};

		// along z: an even pressure
		Vector m (M); // (the moment left for the next axes: M = F x r)
		for (size_t j = 0; j < np && A.z > 0.0; j++) {
			if (Gone (j)) continue;
			const Vector &c = parts[j].projc[2];
			f[j].z = F.z * parts[j].proj.z / A.z;
			m.x += f[j].z * c.y, m.y -= f[j].z * c.x;
		}
		// along x: even, and changing along z (the moment about y)
		if (A.x > 0.0) {
			for (size_t j = 0; j < np; j++) if (!Gone (j)) f[j].x = F.x * parts[j].proj.x / A.x, m.y += f[j].x * parts[j].projc[0].z;
			Gradient (0, 2, -1, -m.y, 0.0);
			for (size_t j = 0; j < np; j++) if (!Gone (j)) f[j].x += ga[j], m.z -= f[j].x * parts[j].projc[0].y;
		}
		// along y: even, and changing along x and z (the moments about z and x)
		if (A.y > 0.0) {
			for (size_t j = 0; j < np; j++) if (!Gone (j)) f[j].y = F.y * parts[j].proj.y / A.y, m.z += f[j].y * parts[j].projc[1].x, m.x -= f[j].y * parts[j].projc[1].z;
			Gradient (1, 0, 2, -m.z, m.x);
			for (size_t j = 0; j < np; j++) if (!Gone (j)) f[j].y += ga[j];
		}
		for (size_t j = 0; j < np; j++) on[j] += f[j];
	}

	int Model::PartAt (const Vector &x) const
	{
		// (the part of the nearest cell; of equally near ones the first)
		int best = -1;
		double bd = 1e30;
		auto Try = [&](int e) {
			double d = (cells[e] - x).length2();
			if (d < bd || (d == bd && e < best)) bd = d, best = e;
		};
		const double cs = cellSize;
		if (cellIndex.size() == cells.size() && cs > 0.0 && std::fabs (x.x / cs) < 1e5 && std::fabs (x.y / cs) < 1e5 && std::fabs (x.z / cs) < 1e5) {
			// (in shells about its own place in the grid: done when the next
			// shell is farther than the nearest cell found)
			int cx = (int)std::floor (x.x / cs), cy = (int)std::floor (x.y / cs), cz = (int)std::floor (x.z / cs);
			for (int r = 0; r <= NEAR_SHELLS; r++) {
				for (int i = -r; i <= r; i++)
					for (int j = -r; j <= r; j++)
						for (int k = -r; k <= r; k++) {
							if (std::max ({std::abs (i), std::abs (j), std::abs (k)}) != r) continue;
							auto it = cellIndex.find (CellKey (cx + i, cy + j, cz + k));
							if (it != cellIndex.end()) Try (it->second);
						}
				if (best >= 0 && std::sqrt (bd) <= (r + 0.5) * cs) return cellPart[best];
			}
		}
		best = -1, bd = 1e30;
		for (size_t e = 0; e < cells.size(); e++) Try ((int)e);
		if (best < 0) return parts.empty() ? -1 : 0;
		return cellPart[best];
	}

	std::shared_ptr<const PartMap> Model::Map () const
	{
		return std::make_shared<const PartMap> (cells, cellPart, cellSize, cellIndex.size() == cells.size() && cellSize > 0.0, parts.empty());
	}

	PartMap::PartMap (const std::vector<Vector> &_cells, const std::vector<int> &_cellPart, double cs, bool gridded, bool _noParts)
	: cells (_cells), cellPart (_cellPart), cellSize (cs), noParts (_noParts)
	{
		if (!gridded || cells.empty()) return;
		int hi[3];
		std::vector<std::array<int,3>> c (cells.size());
		for (size_t e = 0; e < cells.size(); e++)
			for (int k = 0; k < 3; k++) {
				double q = std::floor (cells[e].data[k] / cs);
				if (std::fabs (q) > 1e5) return;
				c[e][k] = (int)q;
				if (!e || c[e][k] < lo[k]) lo[k] = c[e][k];
				if (!e || c[e][k] > hi[k]) hi[k] = c[e][k];
			}
		for (int k = 0; k < 3; k++) n[k] = hi[k] - lo[k] + 1;
		if ((double)n[0] * n[1] * n[2] > 2e7) return;
		at.assign ((size_t)n[0] * n[1] * n[2], -1);
		for (size_t e = 0; e < cells.size(); e++)
			at[((size_t)(c[e][0] - lo[0]) * n[1] + (c[e][1] - lo[1])) * n[2] + (c[e][2] - lo[2])] = (int)e;
	}

	int PartMap::PartAt (const Vector &x) const
	{
		// (the search of Model::PartAt, its shells clipped to the grid)
		int best = -1;
		double bd = 1e30;
		auto Try = [&](int e) {
			double d = (cells[e] - x).length2();
			if (d < bd || (d == bd && e < best)) bd = d, best = e;
		};
		const double cs = cellSize;
		if (!at.empty() && std::fabs (x.x / cs) < 1e5 && std::fabs (x.y / cs) < 1e5 && std::fabs (x.z / cs) < 1e5) {
			const int c[3] = { (int)std::floor (x.x / cs) - lo[0], (int)std::floor (x.y / cs) - lo[1], (int)std::floor (x.z / cs) - lo[2] };
			for (int r = 0; r <= NEAR_SHELLS; r++) {
				for (int i = std::max (c[0] - r, 0); i <= std::min (c[0] + r, n[0] - 1); i++)
					for (int j = std::max (c[1] - r, 0); j <= std::min (c[1] + r, n[1] - 1); j++) {
						const int *row = &at[((size_t)i * n[1] + j) * n[2]];
						if (std::abs (i - c[0]) == r || std::abs (j - c[1]) == r) {
							for (int k = std::max (c[2] - r, 0); k <= std::min (c[2] + r, n[2] - 1); k++)
								if (row[k] >= 0) Try (row[k]);
						} else
							for (int k : { c[2] - r, c[2] + r })
								if (k >= 0 && k < n[2] && row[k] >= 0) Try (row[k]);
					}
				if (best >= 0 && std::sqrt (bd) <= (r + 0.5) * cs) return cellPart[best];
			}
		}
		best = -1, bd = 1e30;
		for (size_t e = 0; e < cells.size(); e++) Try ((int)e);
		if (best < 0) return noParts ? -1 : 0;
		return cellPart[best];
	}

} // namespace structure
