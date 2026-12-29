// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [basebuilder] Ground a base's pieces clear of city buildings and ground
// scatter (docs/superpowers/specs/2026-12-08-base-builder-design.md,
// section 4: "Earth cities and scatter"): each piece's footprint
// (basekit::Footprints) and CLEAR_MARGIN about it, for every base made from
// text (a player's base, an edited stock base: live or from a save). Bases
// from Config/ keep the wide clearing circle scatter and cities give them.
// Nothing is saved: the bases carry it.
//
// Scatter and city cells are made on worker threads: they read an
// immutable snapshot, swapped whole when a base is set or removed (main
// thread).
// =======================================================================

#ifndef __GROUNDCLEARING_H
#define __GROUNDCLEARING_H

#include "BaseKit.h"
#include "Vecmat.h"
#include <memory>
#include <mutex>
#include <vector>

class Base;

const double CLEAR_MARGIN = 10.0; ///< nothing within this of a footprint [m]
const double CLEAR_GAP = 40.0;    ///< the ground between two pieces no farther apart than this is cleared too [m]
const double CLEAR_STREET = 4.0;  ///< streets end this far from a footprint (their pavement's edge) [m]
const double CLEAR_FADE = 10.0;   ///< scatter back to its full density over this beyond the margin [m]

class GroundClearing {
public:
	explicit GroundClearing (double radius): R (radius) {}
	/// a base's footprints (made from its source text; replaces its earlier entry)
	void Set (const Base *b);
	void Remove (const Base *b);
	/// distance [m] from a point of the surface (planet frame unit vector) to
	/// the nearest footprint: 0 inside, very large with none near (any thread)
	double Distance (const Vector &dir) const;
	/// as Distance, and 0 on the ground between pieces that stand close together (CLEAR_GAP):
	/// what a base built in a city clears of streets, houses and trees
	double Cleared (const Vector &dir) const;
	/// is there anything to clear?
	bool Any () const { auto s = Get (); return s && !s->empty (); }
	/// a base's footprints' extent: centre (unit vector) and radius [m]; false: none
	bool Bounds (const Base *b, Vector &dir, double &radius) const;

private:
	struct Entry {
		const Base *owner;
		Vector dir, north, east; // (its origin; its frame's axes in the planet frame)
		double radius;           // (its footprints reach [m])
		std::vector<basekit::Rect> rects;
		std::vector<std::pair<double, double>> turn; // (their cosines and sines)
	};
	typedef std::vector<Entry> Snapshot;
	std::shared_ptr<const Snapshot> Get () const { return std::atomic_load (&snap); }
	void Put (std::shared_ptr<const Snapshot> s) { std::atomic_store (&snap, s); }
	double R;
	std::shared_ptr<const Snapshot> snap;
	std::mutex wmtx; // (writers)
};

#endif // !__GROUNDCLEARING_H
