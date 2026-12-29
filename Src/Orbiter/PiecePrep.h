// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The pieces a vessel can break into, made ahead of time: what follows
// from a piece's triangles alone (Debris::Geometry: its hulls, panels,
// moments; tens of ms each for a detailed ship, thirty of them in a
// crash's step) is made on a thread once the vessel's structure is known,
// and after each break for what can break off next. The same function of
// the same triangles whenever it is called: a piece not yet made when it
// breaks off is made then, with the same result.
// =======================================================================

#ifndef __PIECEPREP_H
#define __PIECEPREP_H

#include "Debris.h"
#include "Structure.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

class PiecePrep {
public:
	/// A group of an external mesh, as the structure's triangles were listed
	struct Source {
		UINT mesh;
		const Mesh *meshp;
		DWORD group;
		Vector ofs;
		Matrix lin;
		bool xf;
	};
	/// A piece: its parts, the one it broke off by first
	typedef std::vector<int> Piece;
	/// The area of a triangle, its first and its second moments about the
	/// vessel's origin (a thin shell)
	typedef std::array<double, 7> Skin;

	/// sm: the vessel's structure, just made from the triangles of src
	PiecePrep (std::vector<Source> &&src, const structure::Model &sm);
	~PiecePrep ();

	/// A part and those beyond it, without those lost
	static Piece Beyond (const structure::Model &sm, int part, const std::vector<char> &lost);
	/// The mass and the centre of gravity of a piece's structure
	static void MassOf (const structure::Model &sm, const Piece &p, double &m, Vector &cg);

	/// The geometry of a piece: made here if it is not yet, waited for if it
	/// is being made
	std::shared_ptr<const Debris::Geometry> Get (const Piece &p);
	/// Pieces likely to be needed: made on the thread, in this order (water:
	/// their water models too)
	void Want (std::vector<Piece> &&ps, bool water);
	/// Pieces needed now: made on several threads, all ready on return
	void Need (const std::vector<Piece> &ps);
	/// Its thread told to stop, not waited for; whether it has
	void Stop ();
	bool Stopped () const { return !worker.joinable() || ended; }
	/// Each triangle's (in the structure's order)
	const std::vector<Skin> &Skins ();
	/// Whether its vertices can be read later and on threads: all the meshes
	/// are global ones (they stay loaded)
	bool Global () const { return global; }

private:
	struct Entry { std::once_flag once; std::shared_ptr<const Debris::Geometry> geom; };
	std::shared_ptr<const Debris::Geometry> Make (const Piece &p) const;
	std::shared_ptr<Entry> EntryOf (const Piece &p);
	void Run ();
	std::vector<Source> src;
	std::vector<int> triPart;        // (copies: read by the thread while the vessel's may be made again)
	std::vector<uint64_t> triNbr;
	struct Part { double mass; Vector cg; };
	std::vector<Part> parts;
	std::vector<Skin> skins;
	std::once_flag skinned;
	bool global = true;
	std::mutex mtx;                  // (entries, queue)
	std::map<Piece, std::shared_ptr<Entry>> entries;
	std::deque<std::pair<Piece, bool>> queue;
	std::condition_variable cv;
	std::atomic<bool> stop{ false }, ended{ false };
	std::thread worker;
};

#endif // !__PIECEPREP_H
