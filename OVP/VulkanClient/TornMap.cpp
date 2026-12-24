// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "TornMap.h"
#include <algorithm>
#include <cmath>

namespace {
	const float WELD = 2e-3f; // [m] (the boxes grown by it: triangles that touch are in a cell together)
}

TornMap::TornMap (OBJHANDLE hVessel, std::vector<Mesh> &&meshes, double size, uint32_t seed)
	: version (oapiGetVesselStructureVersion (hVessel)), field (hVessel, size, seed)
{
	cell = std::max (fracture::WallReach (size) / 48.0, 4e-3);
	for (Mesh &m : meshes) {
		Rec r;
		r.m = m;
		DWORD ng = m.hm ? oapiMeshGroupCount (m.hm) : 0;
		r.grp.resize (ng);
		for (DWORD g = 0; g < ng; g++) {
			Grp &gr = r.grp[g];
			gr.first = ntri;
			MESHGROUP *mg = oapiMeshGroup (m.hm, g);
			gr.ntri = mg ? mg->nIdx / 3 : 0;
			gr.cut = mg && !m.mirrored && fracture::Cuttable (m.hm, g);
			ntri += gr.ntri;
		}
		recs.push_back (std::move (r));
	}
	worker = std::thread ([this] { Run (); });
}

TornMap::~TornMap ()
{
	stop = true;
	Wait ();
}

void TornMap::Wait () const
{
	std::call_once (joined, [this] { worker.join (); });
}

const std::vector<uint64_t> *TornMap::Parts (size_t mesh, uint32_t grp) const
{
	if (mesh >= recs.size () || grp >= recs[mesh].grp.size () || !recs[mesh].grp[grp].cut) return nullptr;
	return &recs[mesh].grp[grp].parts;
}

const fracture::Memo *TornMap::Memo (size_t mesh, uint32_t grp, uint32_t tri) const
{
	const Grp &g = recs[mesh].grp[grp];
	auto it = g.memo.find (tri);
	return it == g.memo.end () ? nullptr : &it->second;
}

void TornMap::Run ()
{
	fracture::Timing tim ("map of the skin");
	pos.assign (ntri * 9, 0.0f);
	triParts.assign (ntri, 0);
	struct Job { size_t m; uint32_t g; };
	std::vector<Job> jobs;
	for (size_t m = 0; m < recs.size (); m++)
		for (uint32_t g = 0; g < recs[m].grp.size (); g++)
			if (recs[m].grp[g].ntri) jobs.push_back ({ m, g });
	auto one = [this] (const Job &jb) {
		const Rec &r = recs[jb.m];
		Grp &gr = recs[jb.m].grp[jb.g];
		const MESHGROUP *mg = oapiMeshGroup (r.m.hm, jb.g);
		if (gr.cut) gr.parts.assign (gr.ntri, 0);
		for (uint32_t k = 0; k < gr.ntri && !stop; k++) {
			NTVERTEX v[3];
			bool ok = true;
			for (int j = 0; j < 3 && ok; j++) {
				WORD i = mg->Idx[k * 3 + j];
				if (i >= mg->nVtx) ok = false;
				else v[j] = mg->Vtx[i];
			}
			if (!ok) continue;
			float *q = &pos[(gr.first + k) * 9];
			VECTOR3 c{};
			for (int j = 0; j < 3; j++) {
				VECTOR3 p = r.m.xf.TransformPoint (_V(v[j].x, v[j].y, v[j].z));
				q[j * 3] = (float)p.x, q[j * 3 + 1] = (float)p.y, q[j * 3 + 2] = (float)p.z;
				c += p / 3.0;
			}
			uint64_t set = 0;
			auto add = [&] (int part) { set |= part < 0 || part > 62 ? ACROSS : 1ull << part; };
			if (gr.cut) {
				fracture::Samples (v, field.Resolution (), [&] (const VECTOR3 &p) {
					if (set != ACROSS) add (field.PartAt (r.m.xf.TransformPoint (p)));
				});
				gr.parts[k] = set;
				if (set & (set - 1)) // (more than one part)
					fracture::Remember (v, [&] (const VECTOR3 &p) { return field.PartAt (r.m.xf.TransformPoint (p)); }, field.Resolution (), gr.memo[k]);
			} else add (field.PartAt (c));
			triParts[gr.first + k] = set;
		}
	};
	// (a few threads: the game goes on meanwhile)
	std::atomic<size_t> next{ 0 };
	auto work = [&] { for (size_t i; !stop && (i = next++) < jobs.size (); ) one (jobs[i]); };
	const unsigned nt = std::clamp (std::thread::hardware_concurrency () / 4, 1u, 4u);
	std::vector<std::thread> pool;
	for (unsigned t = 1; t < nt; t++) pool.emplace_back (work);
	work ();
	for (auto &t : pool) t.join ();
	tim.Mark (("parts(" + std::to_string (ntri) + ")").c_str ());
	if (!stop) MakeGrid ();
	tim.Mark (("grid(" + std::to_string (items.size ()) + ")").c_str ());
}

void TornMap::MakeGrid ()
{
	if (!ntri) return;
	float hi[3] = { -1e30f, -1e30f, -1e30f };
	lo[0] = lo[1] = lo[2] = 1e30f;
	for (size_t i = 0; i < pos.size (); i++) lo[i % 3] = std::min (lo[i % 3], pos[i]), hi[i % 3] = std::max (hi[i % 3], pos[i]);
	for (int k = 0; k < 3; k++) lo[k] -= 2 * WELD, hi[k] += 2 * WELD;
	for (;;) {
		double cells = 1.0;
		for (int k = 0; k < 3; k++) n[k] = (int)std::floor ((hi[k] - lo[k]) / cell) + 1, cells *= n[k];
		if (cells <= 6e6) break;
		cell *= 1.3;
	}
	const float f = (float)(1.0 / cell);
	auto each = [&] (auto fn) {
		for (size_t t = 0; t < ntri; t++) {
			const float *q = &pos[t * 9];
			int a[3], b[3];
			for (int k = 0; k < 3; k++) {
				a[k] = std::clamp ((int)((std::min ({ q[k], q[k + 3], q[k + 6] }) - WELD - lo[k]) * f), 0, n[k] - 1);
				b[k] = std::clamp ((int)((std::max ({ q[k], q[k + 3], q[k + 6] }) + WELD - lo[k]) * f), 0, n[k] - 1);
			}
			for (int x = a[0]; x <= b[0]; x++)
				for (int y = a[1]; y <= b[1]; y++)
					for (int z = a[2]; z <= b[2]; z++) fn (t, ((size_t)x * n[1] + y) * n[2] + z);
		}
	};
	start.assign ((size_t)n[0] * n[1] * n[2] + 1, 0);
	each ([&] (size_t, size_t c) { start[c + 1]++; });
	for (size_t c = 1; c < start.size (); c++) start[c] += start[c - 1];
	items.resize (start.back ());
	std::vector<uint32_t> at (start.begin (), start.end () - 1);
	each ([&] (size_t t, size_t c) { items[at[c]++] = (uint32_t)t; });
}

double TornMap::RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double eps, uint64_t parts) const
{
	Wait ();
	double best = maxDist;
	if (start.empty ()) return best;
	// (from cell to cell along the ray)
	const double O[3] = { o.x, o.y, o.z }, D[3] = { d.x, d.y, d.z };
	double t0 = 0.0, t1 = maxDist;
	for (int k = 0; k < 3; k++) {
		const double a = lo[k], b = lo[k] + n[k] * cell;
		if (std::fabs (D[k]) < 1e-12) { if (O[k] < a || O[k] > b) return best; continue; }
		double u = (a - O[k]) / D[k], v = (b - O[k]) / D[k];
		if (u > v) std::swap (u, v);
		t0 = std::max (t0, u), t1 = std::min (t1, v);
	}
	if (t0 > t1) return best;
	int c[3], s[3];
	double tn[3], dt[3];
	for (int k = 0; k < 3; k++) {
		c[k] = std::clamp ((int)std::floor ((O[k] + D[k] * t0 - lo[k]) / cell), 0, n[k] - 1);
		s[k] = D[k] > 0.0 ? 1 : -1;
		if (std::fabs (D[k]) < 1e-12) tn[k] = dt[k] = 1e30;
		else tn[k] = (lo[k] + (c[k] + (s[k] > 0 ? 1 : 0)) * cell - O[k]) / D[k], dt[k] = cell / std::fabs (D[k]);
	}
	for (double t = t0; t <= best && t <= t1; ) {
		const size_t i = ((size_t)c[0] * n[1] + c[1]) * n[2] + c[2];
		for (uint32_t j = start[i]; j < start[i + 1]; j++) {
			const uint32_t tri = items[j];
			if (!(triParts[tri] & parts)) continue;
			const float *q = &pos[tri * 9];
			const VECTOR3 p[3] = { _V(q[0], q[1], q[2]), _V(q[3], q[4], q[5]), _V(q[6], q[7], q[8]) };
			fracture::RayTriangle (p, o, d, eps, best);
		}
		const int k = tn[0] < tn[1] ? (tn[0] < tn[2] ? 0 : 2) : (tn[1] < tn[2] ? 1 : 2);
		t = tn[k], tn[k] += dt[k], c[k] += s[k];
		if (c[k] < 0 || c[k] >= n[k]) break;
	}
	return best;
}

void TornMap::NearCut (const std::vector<uint8_t> &kind, std::vector<uint8_t> &near, unsigned threads) const
{
	Wait ();
	near.assign (ntri, 0);
	if (start.empty ()) return;
	const size_t cells = start.size () - 1, runs = threads > 1 ? threads * 4 : 1;
	std::vector<std::vector<uint32_t>> found (runs); // (the cells with both)
	auto run = [&] (size_t r) {
		for (size_t c = cells * r / runs, c1 = cells * (r + 1) / runs; c < c1; c++) {
			uint8_t k = 0;
			for (uint32_t j = start[c]; j < start[c + 1] && k != 3; j++) k |= kind[items[j]];
			if (k == 3) found[r].push_back ((uint32_t)c);
		}
	};
	if (runs > 1) fracture::Share (runs, run, threads);
	else run (0);
	for (const auto &f : found)
		for (uint32_t c : f)
			for (uint32_t j = start[c]; j < start[c + 1]; j++) near[items[j]] = 1;
}
