// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "PiecePrep.h"
#include "Mesh.h"
#include "Parallel.h"
#include <algorithm>

namespace {
	const GroupSpec *GroupOf (const PiecePrep::Source &s) { return const_cast<Mesh*>(s.meshp)->GetGroup (s.group); }
}

PiecePrep::PiecePrep (std::vector<Source> &&_src, const structure::Model &sm)
: src (std::move (_src)), triPart (sm.TrianglePart ())
{
	triNbr.resize (triPart.size());
	for (size_t t = 0; t < triPart.size(); t++) triNbr[t] = sm.TriangleNeighbours (t);
	for (const structure::Part &p : sm.Parts()) parts.push_back ({ p.mass, p.cg });
	for (const Source &s : src)
		if (!s.meshp->GetName() || !s.meshp->GetName()[0]) global = false;
}

void PiecePrep::Stop ()
{
	{
		std::lock_guard<std::mutex> lk (mtx);
		stop = true;
	}
	cv.notify_all ();
}

PiecePrep::~PiecePrep ()
{
	Stop ();
	if (worker.joinable()) worker.join ();
}

PiecePrep::Piece PiecePrep::Beyond (const structure::Model &sm, int part, const std::vector<char> &lost)
{
	const std::vector<structure::Part> &parts = sm.Parts();
	Piece piece (1, part);
	for (size_t i = 0; i < piece.size(); i++)
		for (int c : parts[piece[i]].children)
			if (c >= (int)lost.size() || !lost[c]) piece.push_back (c);
	return piece;
}

void PiecePrep::MassOf (const structure::Model &sm, const Piece &piece, double &m, Vector &cg)
{
	const std::vector<structure::Part> &parts = sm.Parts();
	m = 0.0;
	cg = Vector (0,0,0);
	for (int p : piece) m += parts[p].mass, cg += parts[p].cg * parts[p].mass;
	if (m > 0.0) cg /= m;
}

std::shared_ptr<const Debris::Geometry> PiecePrep::Make (const Piece &piece) const
{
	std::vector<int> slot (parts.size(), -1);
	uint64_t mask = 0;
	for (size_t i = 0; i < piece.size(); i++) {
		slot[piece[i]] = (int)i;
		if (piece[i] < 64) mask |= 1ull << piece[i];
	}
	double m = 0.0;
	Vector cg;
	for (int p : piece) m += parts[p].mass, cg += parts[p].cg * parts[p].mass; // (as MassOf)
	if (m > 0.0) cg /= m;

	// its triangles (in the order the structure was made from them)
	std::vector<Debris::Group> groups;
	std::vector<std::vector<Vector>> pts (piece.size());
	size_t t = 0;
	for (const Source &e : src) {
		const GroupSpec *grp = GroupOf (e);
		int gi = -1;
		for (DWORD k = 0; k + 2 < grp->nIdx; k += 3, t++) {
			if (t >= triPart.size()) break;
			int sl = slot[triPart[t]];
			if (sl < 0) continue;
			if (gi < 0) {
				gi = (int)groups.size(), groups.push_back ({ e.meshp, e.group, {}, {}, e.ofs, {} });
				groups[gi].lin = e.lin, groups[gi].xf = e.xf, groups[gi].meshIdx = (int)e.mesh; // [parts]
			}
			groups[gi].tris.push_back (k / 3);
			groups[gi].edge.push_back ((triNbr[t] & ~mask) ? 1.0f : 0.0f);
			for (int j = 0; j < 3; j++) {
				// ([parts] placed as the mesh is: a mirrored one's triangles turned over)
				NTVERTEX v = Debris::Place (grp->Vtx[grp->Idx[k + Debris::Corner (groups[gi], j)]], groups[gi]);
				groups[gi].vtx.push_back (v);
				pts[sl].push_back (Vector (v.x, v.y, v.z));
			}
		}
	}
	return std::make_shared<Debris::Geometry> (std::move (groups), pts, cg, global);
}

const std::vector<PiecePrep::Skin> &PiecePrep::Skins ()
{
	std::call_once (skinned, [this] {
		skins.reserve (triPart.size());
		for (const Source &e : src) {
			const GroupSpec *grp = GroupOf (e);
			auto P = [&e] (const Vector &p) { return e.xf ? mul (e.lin, p) + e.ofs : p + e.ofs; };
			for (DWORD k = 0; k + 2 < grp->nIdx; k += 3) {
				Vector p[3];
				for (int j = 0; j < 3; j++) {
					const NTVERTEX &v = grp->Vtx[grp->Idx[k+j]];
					p[j] = P (Vector (v.x, v.y, v.z));
				}
				double a = 0.5 * crossp (p[1]-p[0], p[2]-p[0]).length();
				Vector sum (p[0] + p[1] + p[2]), M (sum * (a / 3.0));
				Skin s{ a, M.x, M.y, M.z };
				for (int j = 0; j < 3; j++)
					s[4+j] = a / 12.0 * (p[0].data[j]*p[0].data[j] + p[1].data[j]*p[1].data[j] + p[2].data[j]*p[2].data[j] + sum.data[j]*sum.data[j]);
				skins.push_back (s);
			}
		}
	});
	return skins;
}

std::shared_ptr<PiecePrep::Entry> PiecePrep::EntryOf (const Piece &p)
{
	std::lock_guard<std::mutex> lk (mtx);
	std::shared_ptr<Entry> &e = entries[p];
	if (!e) e = std::make_shared<Entry> ();
	return e;
}

std::shared_ptr<const Debris::Geometry> PiecePrep::Get (const Piece &p)
{
	std::shared_ptr<Entry> e = EntryOf (p);
	std::call_once (e->once, [&] { e->geom = Make (p); });
	return e->geom;
}

void PiecePrep::Need (const std::vector<Piece> &ps)
{
	std::atomic<size_t> next{ 0 };
	auto work = [&] { for (size_t i; (i = next++) < ps.size (); ) Get (ps[i]); };
	const size_t nt = std::min<size_t> (ps.size (), std::max (1u, std::thread::hardware_concurrency ()));
	std::vector<std::thread> pool;
	for (size_t t = 1; t < nt; t++) pool.emplace_back (work);
	work ();
	for (auto &t : pool) t.join ();
}

void PiecePrep::Want (std::vector<Piece> &&ps, bool water)
{
	if (!global) return; // (a vessel's own mesh may go with it)
	{
		std::lock_guard<std::mutex> lk (mtx);
		queue.clear (); // (those not made yet of an earlier list: no longer the likely ones)
		for (const Piece &p : ps) queue.emplace_back (p, false);
		if (water) for (const Piece &p : ps) queue.emplace_back (p, true); // (after the geometry of all)
	}
	if (!worker.joinable()) worker = std::thread ([this] { Run (); });
	cv.notify_all ();
}

void PiecePrep::Run ()
{
	struct Ended { std::atomic<bool> &e; ~Ended () { e = true; } } ended_{ ended };
	parallel::Alone ();
	Skins ();
	for (;;) {
		std::pair<Piece, bool> job;
		{
			std::unique_lock<std::mutex> lk (mtx);
			cv.wait (lk, [this] { return stop || !queue.empty (); });
			if (stop) return;
			job = std::move (queue.front ());
			queue.pop_front ();
		}
		auto g = Get (job.first);
		if (job.second && !stop) g->Water ();
	}
}
