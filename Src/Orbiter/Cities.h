// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Procedural cities: buildings on a planet's built-up ground, placed
// deterministically, so that physics and graphics clients (oapiCity*) see
// the same ones. Buildings are obstacles vessels collide with.
//
// Where: the planet's night lights (the RGB of its Mask tiles; alpha:
// water). They are a halftone: built-up ground is speckled with lit texels
// about as densely in a city's core as in its suburbs, so the local share
// of lit texels says whether the ground is built up, not how densely. How
// tall: by the city's size and the distance to its centre, from a
// catalogue of city centres made from the same lights (Utils/Cities/
// hotspots.py): each with the lit area about it ("metro") and whether it is
// its metro's main centre.
//
// Config/Cities/<planet>.cfg:
//   CENTRES <file>      the catalogue (Config/Cities/<file>): lines
//                       lat lng [deg] share [km2] peak metro [km2] main (0/1)
//   DOWNTOWNS <file>    known city centres (Config/Cities/<file>): lines
//                       lat lng [deg] height [m] radius [m] grid [name]
//                       (height: of its typical tall buildings, 60 m or
//                       less: a dense mid-rise centre; radius of its core;
//                       grid: bearing of its streets [deg east of north],
//                       * for its style's). They replace the catalogue's
//                       centres near them, and are built up whether the
//                       lights show it or not (e.g. poleward of 56 deg,
//                       where Earth's night lights end).
//   STYLE <name> <key>=<value> ...
//                       a building style (keys: Style below)
//   REGION <style> <lat0> <lat1> <lng0> <lng1>
//                       where a style is used [deg]; the first region that
//                       contains a point (none: the first style)
//
// Layout: around each centre a street grid (its own orientation; organic
// styles warped), streets about a block apart, every fifth one an avenue. A point belongs to the grid
// of the centre that is nearest relative to its reach. Blocks are zoned by
// the lit share and the nearness to centres (towers, mid-rise, low-rise,
// houses, industrial, parks) and cut into lots that get buildings.
//
// Cells: rows of latitude CELL m high, each split in longitude into cells
// about CELL m wide (as GroundScatter). A cell has the blocks whose centres
// lie in it. No buildings near surface bases, on water, on steep ground,
// or around vessels that start landed.
//
// On only with Orbiter.cfg Cities (default on) and a graphics client that
// draws them (oapiCitySupported), or without a graphics client;
// ORBITER_NO_CITIES=1 turns them off (tests).
// =======================================================================

#ifndef __CITIES_H
#define __CITIES_H

#include "Vecmat.h"
#include "ConvexGeometry.h"
#include "CityOsm.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <future>
#include <array>
#include <map>
#include <set>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <atomic>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <deque>
#include <vector>

class Planet;
class ZTreeMgr;
class ElevationManager;
struct ElevationTile;
class GroundFilter;
namespace scatter { class Cover; }

namespace cities {
	/// [any thread] no cells far off are made for so long (CityMap::MakeCells): the main
	/// thread has much to do, and they would slow it down
	void RestFar (double seconds);

	struct Grid; struct Zone; struct NetSite; struct District; // (Cities.cpp, CityNet.inl)

	enum Kind { HOUSE = 0, LOWRISE = 1, MIDRISE = 2, TOWER = 3, INDUSTRIAL = 4, BRIDGE = 5, DECK = 6 }; // (BRIDGE: stone; storeys 1 a pier, 2 a quay's wall. DECK: a road on its top; storeys: its class, one-way, lanes)

	/// A building: a box (later: the client's model of its kind and style)
	struct Building {
		Vector pos;     ///< centre of its footprint on the ground (planet frame) [m]
		Matrix rot;     ///< building frame (x along its front, y up, z back) -> planet frame
		float w, d, h;  ///< width (x), depth (z), height [m]
		float sunk;     ///< part of the height below the ground at pos [m]
		float storey;   ///< storey height [m]
		uint16_t storeys; ///< storeys above the ground (the rest of the height above them: roof, parapet)
		uint8_t kind, style;
		uint32_t seed;  ///< for its looks
	};

	/// A street: a straight piece of its centre line (planet frame, its ends
	/// on the ground), its width
	struct Street {
		Vector a, b;    ///< [m]
		float width;    ///< [m]
		uint8_t kind;   ///< 0 street, 1 avenue
		// (cities with a map file:)
		uint8_t cls = 0xff;     ///< WayClass (0xff: made up, with neither of the following)
		uint8_t flags = 0;      ///< WayFlag, STREET_RAISED
		uint8_t lanes = 0;
		float walk = 0.0f;      ///< the pavement's width [m]
		float ja = 0.0f, jb = 0.0f; ///< from its ends on to the edge of the asphalt it meets [m] (< 0: within it)
		float s = 0.0f;         ///< along its way at a [m]
	};
	const float STREET_CUT = 2e4f;     ///< ja, jb: a street that ends at a player's base
	const uint8_t STREET_RAISED = 128; ///< on a bridge or its ramp (a DECK), not on the ground
	const uint8_t STREET_DARK = 16;    ///< no lamps: out of the town, dark on the night lights
	const uint8_t STREET_US = 32;      ///< American rules: yellow lines
	const uint8_t STREET_PAVED = 64;   ///< little green about the houses

	/// The dressing of a city with a map file: small things about the lots, no obstacles
	enum PropKind : uint8_t { PROP_CAR = 0, PROP_FENCE = 1, PROP_HEDGE = 2, PROP_DRIVE = 3, PROP_PATH = 4, PROP_TREE = 5,
		PROP_ASPHALT = 6, PROP_YARD = 7, PROP_GRAVEL = 8, PROP_PLAZA = 9, PROP_BAYS = 10, PROP_ISLAND = 11, PROP_CONTAINER = 12, PROP_TRUCK = 13, PROP_SIGN = 14, PROP_POLE = 15, PROP_LAMP = 16 }; // (CITYPROPKIND)
	struct Prop {
		Vector pos;     ///< its middle on the ground (planet frame [m]; PROP_TREE: the direction)
		Vector fwd;     ///< its length's direction
		float l, w, h;  ///< length, width, height [m]
		uint8_t kind;
		uint32_t seed;
	};

	struct Style {
		std::string name;
		double blockS = 160.0, blockT = 100.0; ///< street spacing along the grid's two axes [m]
		double jitter = 0.15;   ///< street positions moved by up to this share of a block
		double street = 14.0;   ///< street width [m]
		double warp = 0.0;      ///< warp of the street grid [m] (organic layouts) ...
		double warpScale = 600.0; ///< ... over this distance [m]
		double spread = -1.0;   ///< grid orientations within this of north [deg] (-1: any)
		double houseW = 12.0, houseD = 10.0, houseLot = 20.0; ///< detached houses: footprint, lot width [m]
		double houseStoreys = 1.5; ///< mean storeys of houses
		double storey = 3.2;    ///< storey height [m]
		double lowStoreys[2] = { 2, 4 }, midStoreys[2] = { 4, 8 }; ///< storeys of low- and mid-rise
		double perimeter = 0.0; ///< share of mid-rise blocks built round their edges (courtyards)
		double highrise = 0.0;  ///< share of dense non-core blocks with apartment towers
		double industrial = 0.08; ///< share of blocks on the urban fringe that are industrial
		double park = 0.06;     ///< share of blocks without buildings
		double towerScale = 1.0; ///< factor on tower heights
		// the street network (net=radial:<m> or grid:<m>; none: the plain grid of blocks)
		enum Net { NONE, RADIAL, GRID } net = NONE;
		double netSize = 900.0; ///< size of its districts, the mesh of its avenues [m]
		double oldTown = 0.0;   ///< radius of the old town: small blocks, narrow streets [m]
		double places = 0.0;    ///< share of the avenues' crossings that are places
		double boulevard = 1.7; ///< width of the widest avenues (streets)
		double houseWing = 0.0; ///< share of houses with a wing
		// with a map (CityReal.inl)
		bool american = false;  ///< wide streets with verges and yellow lines, towers and shops on lots of their own, car parks
		double rowStoreys[2] = { 0, 0 }; ///< storeys of the closed fronts (0: as mid-rise)
		double courts = 0.4;    ///< share of the blocks' courts with buildings in them
		enum Fronts { MIXED, ROWS, TERRACES, HOUSES } fronts = MIXED; ///< what the side streets of dense places are lined with
		double avenue[2] = { 0, 0 };  ///< storeys of the closed fronts along main streets (0: as the others)
		double rowLot[2] = { 0, 0 }, terraceLot[2] = { 0, 0 }; ///< widths of the houses in a row [m] (0: the usual)
		double setback[2] = { 0, 0 }; ///< the front gardens of houses [m] (0: the usual)
		bool even = false;      ///< the houses of a row alike
		double uneven = 0.0;    ///< share of a closed row's houses with storeys of their own
		double trees = 1.0;     ///< how many trees about the houses
		bool paved = false;     ///< little green about the houses
		bool gardens = false;   ///< grass behind the houses (LandMap: LAND_GARDENS), yards in the dense parts
		double fill = 0.0;      ///< share of the free ground of schools, hospitals, offices and works that is built on
		bool left = false;      ///< traffic on the left
		double lane = 0.0, walk = 0.0; ///< width of side streets, of their pavements [m] (0: the usual)
		double spans = 0.0;     ///< how high big bridges rise over the water [m] (0: level with the banks)
	};

	/// A city centre (catalogue)
	struct Centre {
		double lat, lng;     // [rad]
		Vector dir;          // unit vector (planet frame)
		double share, metro; // [km2]
		bool main;
		bool downtown = false; // from the downtown list
		double reach;        // [m] its street grid's reach (ownership: distance / reach)
		double rCore;        // [m] its high-rise core radius
		double hMax;         // [m] its tallest towers (typical)
		int style;
		Vector X, Y;         // its street grid's axes (planet frame)
		uint64_t seed;
	};

	/// The lit share of the ground about a point, from the night lights
	class Lights {
	public:
		Lights (const Planet *planet);
		~Lights ();
		/// lit share (0-1) about a point, smoothed over about a km; -1 if there
		/// are no tiles (any thread)
		double Sample (double lat, double lng);
	private:
		struct Tile { int lvl, ilat, ilng; std::vector<float> lit; int n = 0; std::atomic<uint64_t> used{0}; };
		/// the finest tile with data at a point (null: none); load: read
		/// tiles not cached yet (else: false if one would be needed)
		std::shared_ptr<const Tile> Get (double lat, double lng, bool load, bool &miss);
		const Planet *planet;
		::ZTreeMgr *tree = nullptr;
		std::string dir;
		std::unordered_map<uint64_t, std::shared_ptr<Tile>> cache; // (also tiles without data: n 0; shared: the threads' last ones kept)
		std::atomic<uint64_t> clock{0};
		std::shared_mutex mtx; // (reads shared, loads exclusive)
		const uint64_t serial; // (this one, for the threads' caches: not its address, reused)
	};

	const size_t CHANGE_HISTORY = 64; ///< [basebuilder] changed areas kept (Changes)

	class CityMap {
	public:
		CityMap (const Planet *planet);
		~CityMap ();

		/// On for this planet: configuration found, enabled, supported
		bool Active () const { return active; }
		/// the graphics client draws the cities (oapiCitySupported)
		static bool clientSupport;

		double CellSize () const;
		const std::vector<Style> &Styles () const { return styles; }
		/// Cells within radius [m] of a point (planet frame)
		void CellsNear (const Vector &p, double radius, std::vector<std::pair<int,int>> &cells) const;
		/// The buildings of a cell at least minHeight [m] tall (cached)
		const std::vector<Building> &Cell (int row, int col, double minHeight = 0.0);
		/// The streets of a cell (cached): about its built-up blocks
		const std::vector<Street> &Streets (int row, int col);
		/// Make a cell's buildings (streets: its streets) ahead, on any thread,
		/// for Cell and Streets (on the main thread) to take: the same ones.
		/// PrepareThreads first (on the main thread: what they set up on first use)
		void Prefetch (int row, int col, double minHeight, bool streets);
		/// the buildings and streets about a point made ahead (any thread)
		void PrefetchNear (const Vector &p, double radius);
		void PrepareThreads () const;
		/// The buildings of some cells (pairs row, column), made here and not
		/// kept (any thread, after PrepareThreads); without bridges and quays
		void MakeCells (const int *cells, int n, double minHeight, std::vector<Building> &out);
		/// The obstacles within radius [m] of a point (planet frame)
		void Obstacles (const Vector &p, double radius, std::vector<const convex::Polytope*> &out);
		/// Built-up share of the ground at a point (0-1; for the vegetation)
		double Urban (const Vector &dir);
		/// Built-up share of the ground at a point (0-1, as the blocks are
		/// zoned, bases not cleared; any thread: TerrainDetail)
		double Built (const Vector &dir);
		double Built (const Vector &dir, double lat, double lng); ///< (its latitude and longitude known)
		/// The ground under the buildings and trees at a point [m] (any
		/// thread): the elevation data are surface models (in cities their
		/// buildings, towers up to some 80 m in downtown Houston); the lowest
		/// eighth of the data (sea level left out) within about 180 m, at
		/// nodes 0.0025 deg apart, interpolated; NaN where there are none
		double Ground (double lat, double lng);
		/// How much lower the ground is at a point than the banks about it [m]:
		/// in the rivers and ponds of a city's map (any thread)
		double Carve (double lat, double lng) const;
		/// how far the ground at a point [rad] is lowered to the level of a map's water (0 its banks: 1 the water itself);
		/// level: its height over the datum [m]; depth: of the water there; over: how far that is below Ground;
		/// rim: the ground beside it is no lower than this [m]
		double WaterLevel (double lat, double lng, double &level, double *depth = nullptr, double *over = nullptr, double *rim = nullptr, bool sparse = false) const; ///< sparse: one of points far apart (some 20 m)
		/// where a bridge's deck over water starts from at a point [rad] (elev: the ground's height there)
		double DeckGround (double lat, double lng, double elev) const;
		struct Deck { double ea, eb, arch, len, step; std::vector<float> floor; }; // (floor: the lowest it may be, every step [m]; -1e30: any)
		/// ground(x, y): the ground's height in the map's plane
		template <class G> Deck DeckOf (const OsmCity &C, const OsmCity::Edge &e, double ea, double eb, G ground) const;
		static double DeckAt (const Deck &d, double s); ///< its height s along it
		double DeckFloor (const OsmCity &C, double x, double y) const;
		/// the water of a city's map at a point [rad]: its level, its bed's height (Sea::At); false: none
		bool MapWater (double lat, double lng, double &level, double &bed) const;
		/// within a city's map? (quick; also in the holes for its bases)
		bool OverMap (double lat, double lng) const { return !real.empty () && RealAt (lat, lng); }
		/// The map's ground on n x n points step [m] apart about c (planet
		/// frame), columns along X, rows along Y (unit vectors): its kind
		/// (LandKind), the signed distance to the water (known within reach
		/// [m]; > 0: land); false: no map there (any thread)
		bool LandMap (const Vector &c, const Vector &X, const Vector &Y, int n, double step, double reach, uint8_t *kind, float *sd) const;
		/// whether a city's map covers a point; the kind of its ground there (any thread)
		bool Mapped (const Vector &dir, uint8_t *kind = nullptr) const;
		/// The dressing of a cell without its trees (any thread, after PrepareThreads); its trees
		void Dressing (int row, int col, std::vector<Prop> &out);
		std::shared_ptr<const std::vector<Prop>> Trees (int row, int col, std::vector<ElevationTile> *etile);
		/// whether a point (planet frame) is within margin [m] of a building's footprint
		bool Occupied (const Vector &p, double margin);

		/// Clear the ground of buildings within radius [m] of a point (planet
		/// frame); cells already made are made again
		void Clear (const Vector &p, double radius);
		/// incremented when cells change (Clear, Invalidate)
		unsigned Generation () const { return generation; }
		/// [basebuilder] an area whose buildings changed: the generation it made, centre (planet frame), radius [m]
		struct Change { unsigned gen; Vector p; double radius; };
		/// the areas changed after generation `since` (oldest first); false: the
		/// history (CHANGE_HISTORY) no longer reaches back to it
		bool Changes (unsigned since, std::vector<Change> &out) const;
		/// Once a frame (main thread) with the camera's place (planet frame): the
		/// maps of cities left behind are given up, read again when needed
		void Age (const Vector &cam);
		/// The map of the city at a place [rad] is there to be asked, its waters' levels too (true also where
		/// there is none). If not, a thread reads it: ask again. (main thread; who asks the map itself waits for it)
		bool Ahead (double lat, double lng) const;
		/// Ahead for the cities within margin [m] of a place
		void AheadNear (double lat, double lng, double margin) const;
		/// [any thread] The maps of the cities within margin [m] of a direction, read here if they are not there
		/// yet. For who makes cells ahead, before it holds makeMtx (GroundScatter's too): whoever changes
		/// the ground, a ship put down, waits for that, and would wait for the map
		void ReadFor (const Vector &dir, double margin) const;
		/// (test hook) maps held now
		int Maps () const;
		/// (test hook) cells made and kept
		int CachedCells () const { return (int)cells.size (); }

	private:
		struct CellData {
			std::vector<Building> b;
			std::vector<convex::Polytope> obst; // (made on demand)
			bool obstDone = false;
			uint64_t used = 0;
		};
		void Load ();
		/// In MakeCells: gives up (an exception it catches) when someone waits to
		/// change the ground. A cell far off can take tens of ms, and the frame
		/// that puts a ship down waited for it
		void Yield () const;
		static bool Resting (); // (RestFar)
		/// the ground under a building [m] and its normal (as Elevation; in MakeCells: roughly)
		double GroundAt (double lat, double lng, std::vector<ElevationTile> *etile, Vector &nml) const;
		/// (both: any thread, with PrepareThreads done; etile: the thread's elevation tiles)
		void Make (int row, int col, double minHeight, std::vector<Building> &b, std::vector<ElevationTile> *etile, void *own = nullptr); // (own: OwnBlocks)
		void MakeStreets (int row, int col, std::vector<Street> &s, std::vector<ElevationTile> *etile);
		/// the street grid a point belongs to (index of its centre; -1: none near)
		int Owner (const Vector &dir) const;
		/// ... its id (none near: the grid of its degree square, < 0), the grid
		int64_t OwnerId (const Vector &dir) const;
		Grid GridOf (int64_t id) const;
		/// the blocks of a cell: fn (grid, block indices, direction of its centre)
		void Blocks (int row, int col, const std::function<void(const Grid&, int64_t, int64_t, const Vector&)> &fn);
		/// a block's zoning inputs; false if it is not built up
		bool Zoned (const Grid &g, int64_t bi, int64_t bj, const Vector &bdir, Zone &z);
		/// nearness to high-rise cores (0-1) and their tower height [m]; the
		/// built-up share about downtowns (0-1, regardless of the lights)
		void Core (const Vector &dir, double &core, double &hMax, double &built) const;
		int StyleAt (double lat, double lng) const;
		// street networks (CityNet.inl)
		bool LoadGround (const char *path);
		bool GroundAt (double lat, double lng, double &water, double &park, double &tone) const; // (any thread; false: outside its areas)
		std::shared_ptr<const std::vector<NetSite>> Sites (int row, int col);
		void SitesNear (const Vector &dir, double radius, std::vector<NetSite> &out);
		double NetMaxHeight (const NetSite &s) const;
		bool NetEstate (const NetSite &s, const Style &st) const;
		std::shared_ptr<const District> NetDistrict (const NetSite &s);
		void NetDistricts (int row, int col, double minHeight, std::vector<std::pair<NetSite, std::shared_ptr<const District>>> &out);
		bool CellHas (int row, int col, const Vector &d) const;
		void MakeNet (int row, int col, double minHeight, std::vector<Building> &b, std::vector<ElevationTile> *etile);
		void MakeNetStreets (int row, int col, std::vector<Street> &s, std::vector<ElevationTile> *etile);
		// cities with a map file (CityReal.inl)
		struct RealBlock;
		struct Quarter { double lat, lng, r; int kind; double s[2]; int style; }; ///< a part of a city by hand: about (lat, lng) [rad], radius [m], storeys (0: the style's)
		enum QuarterKind { Q_ROWS = 1, Q_TERRACES, Q_BLOCKS, Q_HOUSES, Q_OFFICES };
		std::vector<Quarter> quarters;
		std::vector<std::pair<std::string, int>> mapStyles; ///< map (its file's stem), style
		struct RealCity {
			std::vector<Quarter> quarters;
			const Quarter *At (double la, double lo) const ///< (the nearest by its radius; null: none)
			{
				const Quarter *q = nullptr;
				double best = 1.0;
				for (const Quarter &x : quarters) {
					double d = std::hypot ((la - x.lat) * 6.371e6, std::remainder (lo - x.lng, 6.283185307179586) * 6.371e6 * cos (x.lat)) / x.r;
					if (d < best) best = d, q = &x;
				}
				return q;
			}
			std::string path;
			double lat, lng, hlat, hlng; // [rad]
			int id = 0, style = 0;
			std::mutex mtx;
			uint64_t uid = 0;                    // (for the threads' holds)
			std::vector<WayRules::Hole> holes;   // the bases in it
			Cover cover;                         // where its map reaches
			std::shared_ptr<const OsmCity> city; // (null: not read yet, or left behind)
			std::atomic<uint32_t> used{ 0 };     // the clock when last asked for (Age)
			uint32_t left = 0, keep = 45;        // when given up; for how long kept unused [s]
			std::atomic<bool> bad{ false };
			std::atomic<bool> ready{ false };    // (the map and its waters' levels: Ahead)
			std::future<void> job;               // (reads them)
			std::mutex deckMtx;
			const OsmCity *deckCity = nullptr;   // (whose the decks are)
			std::unordered_map<uint32_t, std::shared_ptr<const Deck>> decks; // by edge (DeckFor; ForgetReal: made again)
			bool Hole (double la, double lo) const // (a base's ground; beyond the map)
			{
				if (cover.nx && !cover.In (0.5 + 0.5 * std::remainder (lo - lng, 6.283185307179586) / hlng, 0.5 + 0.5 * (la - lat) / hlat)) return true;
				for (const WayRules::Hole &h : holes) {
					const double kx = 6.371e6 * cos (lat), ky = 6.371e6;
					double dx = (h.lng1 - h.lng0) * kx, dy = (h.lat1 - h.lat0) * ky, px = std::remainder (lo - h.lng0, 6.283185307179586) * kx, py = (la - h.lat0) * ky, l2 = dx * dx + dy * dy;
					double t = l2 > 1.0 ? std::clamp ((px * dx + py * dy) / l2, 0.0, 1.0) : 0.0;
					if (std::hypot (px - t * dx, py - t * dy) < h.r) return true;
				}
				return false;
			}
		};
		struct WaterLevels;
		const WaterLevels &Levels (const OsmCity &C, bool quay) const;
		void ReadAll (RealCity *f) const; // (the map and its waters' levels: ready)
		Vector CellDir (int row, int col) const; // (its centre)
		void LoadReal (const std::string &dir);
		void LoadQuarters (const std::string &path);
		RealCity *RealAt (double lat, double lng) const;
		/// The map, read on first use. The thread holds it until it asks for the
		/// next one: who keeps it longer copies the pointer
		const std::shared_ptr<const OsmCity> &Real (RealCity *f) const;
		bool RealBox (const RealCity *f, int row, int col, double box[4], std::shared_ptr<const OsmCity> &C) const;
		void MakeRealBlock (RealCity *f, uint32_t face, int what, RealBlock &out, std::vector<ElevationTile> *etile);
		std::shared_ptr<const RealBlock> RealBlockOf (RealCity *f, uint32_t face, int what, std::vector<ElevationTile> *etile);
		typedef std::unordered_map<uint64_t, std::shared_ptr<const RealBlock>> OwnBlocks; ///< (MakeCells: those not in the cache)
		void MakeReal (int row, int col, double minHeight, std::vector<Building> &b, std::vector<ElevationTile> *etile, OwnBlocks *own = nullptr);
		void MakeRealStreets (int row, int col, std::vector<Street> &s, std::vector<ElevationTile> *etile);
		void Props (int row, int col, int what, std::vector<Prop> &out, std::vector<ElevationTile> *etile);
		std::vector<std::unique_ptr<RealCity>> real;
		std::unordered_map<uint64_t, std::pair<std::shared_ptr<const RealBlock>, uint64_t>> realBlocks; // last use
		std::set<uint64_t> realMaking;
		size_t realCount = 0, realTreeCount = 0;
		/// Blocks more than 400 m wide made for MakeCells, kept for its next calls:
		/// open country's are kilometres across, and each call that touched one made
		/// it anew (the ground's tiles were made 18 times over for a city's surroundings)
		std::shared_ptr<const RealBlock> WideBlockOf (RealCity *f, uint32_t face, std::vector<ElevationTile> *etile);
		std::unordered_map<uint64_t, std::shared_ptr<const RealBlock>> wideBlocks;
		std::unordered_set<uint64_t> wideMaking;
		size_t wideCount = 0;
		std::future<void> gone; // (what the caches dropped, being freed)
		std::future<void> away; // (a map given up)
		std::atomic<uint32_t> tick{ 1 }; // [s] (Age)
		std::chrono::steady_clock::time_point tick0;
		std::unordered_map<uint64_t, std::shared_ptr<const std::vector<Prop>>> realTrees; // by cell
		std::vector<ElevationTile> *ThreadTiles () const;
		bool Water (double lat, double lng);
		void Near (const Vector &dir, double radius, std::vector<int> &out) const; // centres within radius [m]
		void NearScan (const Vector &dir, double radius, std::vector<int> &out) const; // (Near: the bins' search)
		void ForgetReal (const Vector &p, double radius, const std::set<uint64_t> &near, bool all);
		void CutStreets (std::vector<Street> &s) const;  // [basebuilder] (ended at what a player's base clears)
		void ClearProps (std::vector<Prop> &p) const;
		/// the deck of a bridge of a map, made once
		std::shared_ptr<const Deck> DeckFor (RealCity *f, const OsmCity &C, uint32_t edge, std::vector<ElevationTile> *etile) const;
		double Clearance (const Vector &dir) const; // 0 at bases and cleared ground, 1 away from them
	public:
		/// [basebuilder] the buildings within radius [m] of a point (planet
		/// frame) made again (the clearings changed: GroundClearing): the cells
		/// within it and a block's reach; recorded as a change (that far)
		void Invalidate (const Vector &p, double radius, bool layout = false); ///< layout: also what a block is laid out by (Clear)
	private:
		std::deque<Change> history;
		void Trim ();
		int Rows () const;
		int Cols (int row) const;

		const Planet *planet;
		double R;
		bool active = false;
		uint32_t seed;
		std::vector<Style> styles;
		struct Region { int style; double lat0, lat1, lng0, lng1; };
		std::vector<Region> regions;
		std::vector<Centre> centres;
		int nDowntown = 0;
		struct GroundArea { double top, left, dlat, dlng; int w, h; std::vector<uint8_t> px; };
		std::vector<GroundArea> areas; // (what the ground shows: GROUND)
		double netReach = 0.0; // [m] the largest districts' reach (0: no style has a network)
		std::mutex netMtx;
		std::unordered_map<uint64_t, std::shared_ptr<const std::vector<NetSite>>> netSites; // by cell
		std::unordered_map<uint64_t, std::pair<std::shared_ptr<const District>, uint64_t>> netDistricts; // by site; last use
		std::set<uint64_t> netMaking;         // (districts being made)
		std::condition_variable netDone;
		uint64_t netClock = 0;
		std::map<int, std::vector<int>> bins; // centres by 1 deg bins (key: lat bin * 1000 + lng bin)
		std::unique_ptr<Lights> lights;
		std::unique_ptr<scatter::Cover> cover; // water
		std::map<uint64_t, CellData> cells;
		struct StreetCell { std::vector<Street> s; uint64_t used = 0; };
		std::map<uint64_t, StreetCell> streetCells;
		uint64_t clock = 0;
		template<class T> struct Ageing { ///< (DropOld)
			size_t things = 0, sum = 0, nth = 0, step = 1;
			int pass = 0; // 1: looked at, 2: dropped
			uint64_t at = 0, limit = 0;
			std::vector<std::pair<uint64_t, size_t>> seen; // (last use, things)
			std::vector<T> old;
		};
		Ageing<CellData> cellAge;
		Ageing<StreetCell> streetAge;
		std::unique_ptr<std::vector<ElevationTile>> etile;
		struct Clearing { Vector dir; double r0, r1; };
		std::vector<Clearing> clear;
		bool basesDone = false;
		unsigned generation = 0;
		std::unique_ptr<GroundFilter> ground; // (Ground)
		// (Prefetch: made ahead, taken by Cell and Streets; Invalidate waits
		// for those being made and drops them)
		std::map<uint64_t, std::vector<Building>> prefCells;
		std::map<uint64_t, std::vector<Street>> prefStreets;
		std::unordered_set<uint64_t> wanted[2]; // (of them those asked for ahead: not dropped before the next pass; else the frame that reads one makes it anew, 34 ms)
		std::unordered_set<uint64_t> had[2];  // (keys in cells, streetCells: not made ahead again)
		std::set<uint64_t> prefMaking[2];     // (being made ahead: others that want them wait)
		std::condition_variable prefDone;
		std::mutex prefMtx;
		mutable std::shared_mutex makeMtx;
		mutable std::atomic<int> makeWait{ 0 }; // (writers waiting: the threads let them go first, the mutex alone would not)
		mutable std::atomic<bool> threadsReady{ false };
		const uint64_t serial;     // (this map, for the threads' caches of its cells: not its address, reused)
	};

} // namespace cities

#endif // !__CITIES_H
