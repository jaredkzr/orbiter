// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Ground scatter: rocks, boulders, trees, shrubs and grass on a planet's
// surface, placed deterministically, so that physics and graphics clients
// (oapiScatter*) see the same objects. Large boulders and tree trunks are
// obstacles vessels collide with; small rocks, shrubs and grass are only
// drawn.
//
// The assets and layers of a body are in Config/Scatter/<body>.cfg:
//   ASSETS <file>                         asset list made by the tools
//                                         (Utils/ScatterAssets: ROCK lines;
//                                         sets shared between bodies)
//   ASSETS <file> size=<min>:<max>        only the assets of that size range
//                                         [m] (largest of width and height)
//   TINT <r> <g> <b>                      colour factor of the assets
//                                         listed after it (a shared set on
//                                         another body)
//   TINT auto <mix> <albedo> <r> <g> <b>  procedural worlds (SurfaceClass):
//                                         the tint that brings a set (base
//                                         albedo r g b, linear) to the
//                                         albedo times the world's lowland
//                                         to highland colour at <mix> (0-1),
//                                         hue shifts limited to +-60%
//   ROCK <mesh stem> <radius> <height> .. a rock (meshes <stem>_lod0..2;
//                                         its collision hull: the convex
//                                         hull of the coarsest level)
//   PLANT <TREE|SHRUB|GRASS> <name> <height> <trunk radius> [options]
//                                         a plant made by the graphics
//                                         client (by name). Options:
//                                         lat=<a>:<b> latitudes [deg, absolute]
//                                         it grows between, fading 5 deg beyond;
//                                         lng=<a>:<b> longitudes [deg, -180 to
//                                         180; a > b: across 180], fading 5 deg
//                                         beyond; cover=<name> its habitat:
//                                         only in layers of that cover
//   LAYER <name> <kind> <min size> <max size> <cell> <spacing> <density>
//         <range> <collide> <cover>
//                                         objects of a kind and size range
//                                         [m] (size: largest of width and
//                                         height); cells of <cell> m with a
//                                         candidate every <spacing> m (a
//                                         jittered grid), <density> per m²
//                                         on open ground; drawn within
//                                         <range> m; <collide> 1: obstacles;
//                                         <cover>: none, slope (more on
//                                         slopes), bare (rocky ground, from
//                                         the surface texture), forest,
//                                         bush, meadow (vegetation, from the
//                                         surface texture; no water), arid
//                                         (dry ground: tan to reddish, not
//                                         dunes); plants with a habitat
//                                         (cover=) only in layers of it
//
// Procedural worlds (SurfaceClass, not Gas) without a <body>.cfg use the
// default template Config/Scatter/Default_<Class>.cfg (Rock, Ocean, Ice,
// Desert, Lava). Their scatter is gated by the ground's climate as the
// graphics client draws it (ProcTerrain::GroundAt): none on water, sea ice or
// slush, fewer on snow and on sediment coasts. This gate also applies to a
// procedural world's own cfg. It does not change the random sequence: bodies
// with their own cfg are placed exactly as before.
//
// Cells: rows of latitude <cell> m high, each split in longitude into
// cells about <cell> m wide. Each cell's objects come from a hash of the
// body, the layer and the cell. No objects near surface bases or around
// vessels that start landed. Ground cover is read from the planet's
// surface texture (Surf) and water mask (Mask) tiles.
//
// On only with Orbiter.cfg GroundScatter (default on) and a graphics client
// that draws it (oapiScatterSupported), or without a graphics client;
// ORBITER_NO_SCATTER=1 turns it off (tests).
// =======================================================================

#ifndef __GROUNDSCATTER_H
#define __GROUNDSCATTER_H

#include "Vecmat.h"
#include "ConvexGeometry.h"
#include "BaseKit.h"
#include <array>
#include <future>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <deque>
#include <unordered_map>
#include <vector>

class Planet;
class Base;
class ZTreeMgr;
class ProcTerrain;
class TerrainDetail;
struct ElevationTile;

namespace scatter {

	enum Kind { ROCK = 0, GRASS = 1, SHRUB = 2, TREE = 3 };

	struct Asset {
		Kind kind;
		std::string name;      ///< mesh stem (rocks) or plant name
		double radius, height; ///< horizontal extent, height [m]
		double trunk = 0.0;    ///< trunk radius at the base [m] (trees)
		double lat0 = 0.0, lat1 = 90.0; ///< latitude range [deg] (plants)
		double lng0 = -180.0, lng1 = 180.0; ///< longitude range [deg] (plants)
		double edge = 5.0;              ///< ... their borders' width [deg]
		double elev0 = -1e4, elev1 = 1e4; ///< elevations it grows at [m] (plants)
		double share = 1.0;             ///< its frequency among the plants of a place
		std::string cover;     ///< habitat (layer cover; empty: any)
		Vector tint = Vector (1, 1, 1); ///< colour factor
		double Size () const { return std::max (2.0 * radius, height); }
		convex::Polytope hull; ///< collision shape (object frame, unit scale)
		bool hasHull = false;
	};

	struct Layer {
		std::string name;
		Kind kind;
		double minSize, maxSize, cell, spacing, density, range;
		bool collide;
		enum Cover { NONE, SLOPE, BARE, FOREST, BUSH, MEADOW, ARID } cover;
		std::string coverName;
		std::vector<int> assets; ///< assets of the layer
		std::vector<double> weight; ///< their relative frequencies
	};

	/// An object: in the planet frame (rotating with it)
	struct Instance {
		int asset;
		Vector pos;  ///< position of the object's origin [m]
		Matrix rot;  ///< object frame (x east, y up, z north) -> planet frame
		double scale;
		float ground[3] = { -1.0f, -1.0f, -1.0f }; ///< the ground's colour there (its texture's, sRGB 0-1; < 0: not known)
	};

	/// An obstacle: an instance's collision hull in the planet frame
	struct Obstacle {
		convex::Polytope hull;
		int asset;
	};

	/// DXT1 (BC1) blocks of a DDS image -> RGBA8 (r in the low byte; alpha 0:
	/// the transparent texels of 3-colour blocks)
	bool DecodeDXT1 (const uint8_t *data, size_t n, std::vector<uint32_t> &px, int &w, int &h);

	/// Ground cover from the surface texture and water mask tiles
	class Cover {
	public:
		Cover (const Planet *planet);
		~Cover ();
		/// colour (0-1, as the texture has it) and water (0 or 1) at a point;
		/// false if there are no tiles. level: the finest tiles read (0: some
		/// 40 m a texel on Earth; each more: half that)
		bool Sample (double lat, double lng, Vector &rgb, double &water, int level = 0); ///< (any thread)
		/// the ground's colour from tiles of a level at most; the texel's size there [rad] (0: no tiles)
		double Colour (double lat, double lng, int level, Vector &rgb); ///< (any thread)
		/// whether there is a water mask tile at a point
		bool HasMask (double lat, double lng) { std::lock_guard<std::mutex> lk (mtx); return Get (1, lat, lng) != nullptr; } ///< (any thread)
		/// a mask tile's place on an n x n grid: 1 land, 0 water (from a coarser tile where there is none at the
		/// level; without masks dark blue ground is water, as sea::Sea); false if there are no tiles (any thread)
		bool Land (int lvl, int ilat, int ilng, int n, uint8_t *land);
	private:
		struct Tile { int lvl, ilat, ilng; std::vector<uint32_t> px; int w = 0, h = 0; uint64_t used = 0; };
		const Tile *Get (int layer, double lat, double lng, int level = 0);
		bool Load (int layer, int lvl, int ilat, int ilng, Tile &t);
		const Planet *planet;
		::ZTreeMgr *tree[2] = { nullptr, nullptr }; // Surf, Mask
		std::string dir[2];  // loose tiles
		std::vector<Tile> cache[2];
		uint64_t clock = 0;
		int maxLevel;
		std::mutex mtx; // (Sample: the tile cache, from any thread)
	};

	const size_t CHANGE_HISTORY = 64; ///< [basebuilder] changed areas kept (Changes)

	class GroundScatter {
	public:
		/// A stock base's text and place, copied for the thread that reads them
		struct BaseText { const Base *base; double lng, lat; std::string text; };
		static std::vector<BaseText> StockBases (const Planet *planet); // (main thread)
		/// Any thread (Planet::ScatterAhead): reads the planet's assets and
		/// works out what the bases have built (their generation then)
		GroundScatter (const Planet *planet, const std::vector<BaseText> &bases, uint32_t baseGeneration);
		/// writes to the log what was noted meanwhile (main thread)
		void LogNotes ();
		~GroundScatter ();

		/// On for this planet: configuration found, enabled, supported
		bool Active () const { return active; }
		/// the graphics client draws the scatter (oapiScatterSupported)
		static bool clientSupport;

		const std::vector<Asset> &Assets () const { return assets; }
		const std::vector<Layer> &Layers () const { return layers; }

		/// Cells of a layer within radius [m] of a point (planet frame)
		void CellsNear (int layer, const Vector &p, double radius, std::vector<std::pair<int,int>> &cells) const;
		/// The objects of a cell (cached)
		const std::vector<Instance> &Cell (int layer, int row, int col);
		/// Make a cell's objects ahead, on any thread, for Cell (on the main
		/// thread) to take: the same objects. CellsNear first (on the main
		/// thread: what it needs set up). Nothing if the cell is made already
		void Prefetch (int layer, int row, int col);
		/// The obstacles of colliding layers within radius [m] of a point
		/// (planet frame). wait false: only of cells that are made; the others
		/// are begun on a thread, for a later call
		void Obstacles (const Vector &p, double radius, std::vector<const Obstacle*> &out, bool wait = true);

		/// Clear the ground of objects within radius [m] of a point (planet
		/// frame), e.g. under a vessel placed there; cells already made are
		/// made again
		void Clear (const Vector &p, double radius);
		/// incremented when cells change (Clear, Invalidate)
		unsigned Generation () const { return generation; }
		/// [basebuilder] an area whose cells changed: the generation it made, centre (planet frame), radius [m]
		struct Change { unsigned gen; Vector p; double radius; };
		/// the areas changed after generation `since` (oldest first); false: the
		/// history (CHANGE_HISTORY) no longer reaches back to it
		bool Changes (unsigned since, std::vector<Change> &out) const;
		/// (test hook) cells made and kept
		int CachedCells () const { return (int)cells.size (); }

	private:
		std::deque<Change> history;
		struct CellData {
			std::vector<Instance> inst;
			std::vector<Obstacle> obst; // (colliding layers, made on demand)
			bool obstDone = false;
			uint64_t used = 0;
		};
		std::vector<std::string> notes;
		void Note (const char *format, ...);
		void Load ();
		/// (included: listed by ASSETS; only assets of sizes sizeMin to sizeMax); false: cannot read
		bool LoadAssets (const std::string &file, bool included = false, double sizeMin = 0.0, double sizeMax = 1e30);
		Vector tint = Vector (1, 1, 1); // (TINT: of the assets that follow)
		void Make (int layer, int row, int col, CellData &cd);
		/// Make's objects of a cell, any thread (with PrepareThreads done):
		/// those in built-up ground with the margin to check for buildings
		/// (occ: < 0 none), which Finish does (on the main thread: the city
		/// map's cells), etile the thread's elevation tiles
		void MakeObjects (int layer, int row, int col, std::vector<Instance> &inst, std::vector<double> &occ, std::vector<ElevationTile> *etile);
		void Finish (std::vector<Instance> &inst, const std::vector<double> &occ) const;
	public:
		/// [basebuilder] the cells within radius [m] of a point (planet frame)
		/// made again (the clearings changed: GroundClearing); recorded as a change
		void Invalidate (const Vector &p, double radius);
	private:
		/// what Make sets up on first use, before Prefetch's threads (main thread)
		void PrepareThreads () const;
		double CoverFactor (const Layer &L, const Vector &rgb, double water, bool haveCover) const;
		/// 0 at bases and cleared ground, 1 away from them. grass: the height factor of
		/// grass there (mown along runways and pads)
		double Clearance (const Layer &L, const Vector &dir, double *grass = nullptr) const;
		void InitClearings ();                      // (the bases', main thread)
		void Trim ();
		int Rows (const Layer &L) const;
		int Cols (const Layer &L, int row) const;

		const Planet *planet;
		double R;
		bool active = false;
		uint32_t seed;
		std::vector<Asset> assets;
		std::vector<Layer> layers;
		std::unique_ptr<Cover> cover;
		std::map<uint64_t, CellData> cells;
		uint64_t clock = 0;
		std::unique_ptr<std::vector<ElevationTile>> etile;
		struct Clearing { Vector dir; double r0, r1; }; // nothing within r0, fewer to r1 [m]
		std::vector<Clearing> clear;
		bool basesDone = false;
		// What a base from Config/ has built (its objects' footprints, the
		// meshes' by their triangles, its pavement): the plants keep off
		// that, not off its whole circle (some 10 km at Cape Canaveral, which
		// stood on bare ground). Rectangles in the base's frame, found by a
		// grid of cells, each with those within BUILT_REACH of it.
		// BUILT_LAWN: open mown ground around hangars and launch pads (their
		// floodlights' reach): no trees, but grass. BUILT_SCRUB: the same with
		// shrubs, no trees (the coast about the launch pads)
		enum BuiltKind { BUILT_OBJECT, BUILT_PAD, BUILT_RUNWAY, BUILT_LAWN, BUILT_SCRUB, BUILT_KINDS };
		struct Built {
			const Base *base;
			Vector dir, north, east;
			double radius;                          // [m] (with BUILT_REACH)
			std::vector<basekit::Rect> rects;
			std::vector<uint8_t> kind;
			std::vector<float> lawn;                // [m] a lawn's or scrub's width around its rectangle (0: none)
			std::unordered_map<uint64_t, std::vector<int>> grid;
			/// distances [m] to the nearest of each kind (at most BUILT_REACH)
			void Distance (const Vector &d, double R, double out[BUILT_KINDS]) const;
		};
		std::vector<std::shared_ptr<const Built>> built;
		uint32_t builtGeneration = 0;               // (Planet::BaseGeneration they were made for)
		static std::shared_ptr<const Built> MakeBuilt (const BaseText &b);
		unsigned generation = 0;
		const ProcTerrain *proc = nullptr; // (procedural world: the climate gate)
		std::string defaultTemplate;       // (Default_<Class>.cfg, if used)
		const TerrainDetail *site = nullptr; // (procedural world with site materials: the rocks follow the mask; fetched in Make)
		bool siteChecked = false;
		double krMax = 1.0;                  // (largest rock factor of the site materials)
		double statSite = 0.0;               // [s]
		// cost statistics of a procedural world (logged after PROC_STAT_CELLS cells)
		double statTotal = 0.0, statClimate = 0.0; // [s]
		int statCells = 0, statEvals = 0;
		bool statLogged = false;
		std::mutex statMtx;
		// (Prefetch: cells made ahead, taken by Cell; Clear waits for those
		// being made and drops them)
		struct Prefetched { std::vector<Instance> inst; std::vector<double> occ; bool city = false; }; // (city: the buildings Finish asks for are made too)
		std::map<uint64_t, Prefetched> prefetched;
		std::mutex prefMtx;
		mutable std::shared_mutex makeMtx;
		mutable std::atomic<bool> threadsReady{ false };
		const uint64_t serial;            // (the threads' elevation tiles: whose)
		std::future<void> aheadJob;       // (Obstacles: last, it uses the others)
	};

} // namespace scatter

#endif // !__GROUNDSCATTER_H
