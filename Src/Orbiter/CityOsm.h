// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// A city's real streets, water, parks, rails and land use, from its map file
// (Config/Cities/OpenStreetMap/<name>.ocm, made by Utils/Cities/osm_build.py;
// the files are (c) OpenStreetMap contributors, ODbL 1.0: see their
// LICENCE.txt; this code is not derived from them). Cities.h fills its
// blocks with buildings (CityReal.inl).
//
// Everything here depends on the file alone: any thread, any order, the same
// result. The plane: x east, y north of the file's centre [m], by longitude
// and latitude.
//
//   Ways      streets by class and rails, as the map has them; no tunnels
//   Edges     pieces of ways between the nodes where streets meet
//   Faces     walks along the streets with the street on the right: round a
//             block, or round a group of streets
//   Heights   how high over the ground a street runs: bridges over other
//             streets, their ramps
//   Land      the kind of ground and the signed distance to the water
// =======================================================================

#ifndef __CITYOSM_H
#define __CITYOSM_H

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <functional>
#include <vector>

namespace cities {

	struct PF { float x, y; };

	/// classes of ways (the file's)
	enum WayClass : uint8_t { W_MOTORWAY = 0, W_TRUNK, W_PRIMARY, W_SECONDARY, W_TERTIARY, W_STREET, W_LIVING, W_PEDESTRIAN, W_SERVICE,
		W_RAMP, W_LINK, W_RAIL = 12, W_LIGHTRAIL, W_TRAM };
	enum WayFlag : uint8_t { WF_ONEWAY = 1, WF_BRIDGE = 2, WF_ROUND = 4, WF_RESIDENTIAL = 8, WF_PASSAGE = 16, WF_WATER = 64 /* a bridge over water */ };
	/// kinds of ground (the file's)
	enum LandKind : uint8_t { L_NONE = 0, L_WATER, L_PARK, L_WOOD, L_GRASS, L_RESIDENTIAL, L_COMMERCE, L_RETAIL, L_INDUSTRY, L_RAILWAY, L_PARKING,
		L_FARM, L_SCHOOL, L_SQUARE, L_SAND, L_WORKS, L_AIRPORT, L_PITCH, L_CEMETERY, L_SEA, L_RIVER };
	const uint8_t LAND_GARDENS = 21; ///< (LandMap only: ground of homes and building sites in a style with gardens)
	inline bool LandWet (uint8_t k) { return k == L_WATER || k == L_SEA || k == L_RIVER; }
	inline bool LandGreen (uint8_t k) { return k == L_PARK || k == L_WOOD || k == L_GRASS || k == L_PITCH || k == L_CEMETERY || k == L_FARM; }
	inline bool LandOpen (uint8_t k) { return LandGreen (k) || LandWet (k) || k == L_PARKING || k == L_SQUARE || k == L_SAND || k == L_RAILWAY || k == L_AIRPORT; } ///< (no buildings)

	/// Where a file's map reaches in its box: a regional extract ends at a border (the
	/// file's: a byte a cell from the south west, 128 and more within, in proportion between the cells' centres)
	struct Cover {
		int nx = 0, ny = 0; ///< 0: all of the box
		std::vector<uint8_t> v;
		/// u, w: 0 to 1 across the box from the west, from the south
		bool In (double u, double w) const
		{
			if (!nx) return true;
			double x = u * nx - 0.5, y = w * ny - 0.5;
			x = x < 0.0 ? 0.0 : x > nx - 1.0 ? nx - 1.0 : x, y = y < 0.0 ? 0.0 : y > ny - 1.0 ? ny - 1.0 : y;
			const int i = x < nx - 2.0 ? (int)x : nx - 2, j = y < ny - 2.0 ? (int)y : ny - 2;
			const uint8_t *p = &v[(size_t)j * nx + i];
			const double f = x - i, g = y - j;
			return (p[0] * (1.0 - f) + p[1] * f) * (1.0 - g) + (p[nx] * (1.0 - f) + p[nx + 1] * f) * g >= 127.5;
		}
		/// all of a part of the box within
		bool All (double u0, double u1, double w0, double w1) const
		{
			if (!nx) return true;
			auto at = [](double t, int n) { t = t * n - 0.5; return t < 0.0 ? 0 : t > n - 1.0 ? n - 1 : (int)t; };
			const int i0 = at (u0, nx), i1 = at (u1, nx), j0 = at (w0, ny), j1 = at (w1, ny);
			for (int j = j0; j <= (j1 < ny - 1 ? j1 + 1 : j1); j++) for (int i = i0; i <= (i1 < nx - 1 ? i1 + 1 : i1); i++) if (v[(size_t)j * nx + i] < 128) return false;
			return true;
		}
	};

	/// how wide the ways are, what crosses over what (a style's)
	struct WayRules {
		bool us = false;
		double lane = 0.0, walk = 0.0; ///< width of the side streets, of their pavements [m] (0: the usual)
		double spans = 0.0;            ///< how high big bridges rise over the water at most [m] (0: level with the banks)
		struct Hole { double lat0, lng0, lat1, lng1, r; }; ///< within r [m] of a line [rad]: a base's ground, nothing of the map there
		std::vector<Hole> holes;
	};

	class OsmCity {
	public:
		struct Way { uint8_t cls, flags; int8_t layer; uint8_t lanes; float w, walk; uint32_t p0, n; }; ///< w: its width, walk: the pavement's [m]
		struct Edge { uint32_t way, p0, n; int a, b; float len, s0; float ja, jb; float ha, hb; uint8_t raised; uint16_t span = 0; };
			///< points p0 .. p0+n-1 of Points; nodes a, b; s0: along its way [m]; ja, jb: how far past its end the crossing's asphalt reaches (< 0: nothing crosses it); ha, hb: heights over the ground
		/// a big bridge over water: its line from the first of its pieces to the last (len [m]), how high its middle is over the water, its main span
		struct Span {
			float len, high, rise, main, wide, cx, cy; ///< rise: over what length it climbs; wide: its decks' width; cx, cy: its middle
			std::vector<PF> line; std::vector<float> at;
			double High (double d) const { double x = (d < 0.5 * len ? d : len - d) / rise; x = x < 0.0 ? 0.0 : x > 1.0 ? 1.0 : x; return high * x * x * (3.0 - 2.0 * x); }
		};
		struct Seg { PF a, b; float half, walk; uint32_t edge; float s; }; ///< a straight piece (s: along its edge)
		struct Area { uint8_t kind; float x0, x1, y0, y1; uint32_t r0, nr, row0; int j0, nj; }; ///< (row0, j0, nj: its edges by the rows of tiles they pass)
		struct Ring { uint32_t p0, n; };
		struct Face { uint32_t h0, n; float x0, x1, y0, y1; double area; }; ///< half edges (edge * 2 + (backwards)) of Walk

		static std::shared_ptr<const OsmCity> Load (const std::string &path, const WayRules &rules, std::string &err);
		/// the file's centre and half extents [deg], its date
		static bool Header (const std::string &path, double &lat, double &lng, double &hlat, double &hlng, std::string &date);
		/// where its map reaches (without reading the rest); false: a broken file
		static bool ReadCover (const std::string &path, Cover &c);

		double lat0, lng0, hlat, hlng; // [rad]
		double R, kx;                  // [m]: x = (lng - lng0) kx, y = (lat - lat0) R
		Cover cover;                   // where the map reaches
		std::vector<PF> pts;           // the ways' points
		std::vector<Way> ways;
		std::vector<Edge> edges;
		std::vector<Seg> segs;
		std::vector<Span> spans;
		struct OnSpan { uint16_t span; bool back; float d0; }; ///< a piece of one: its start (back: its end) d0 along it
		std::vector<OnSpan> onSpan;    // (Edge::span - 1)
		/// a place d along a big bridge, its direction
		template <class V> V Along (const Span &s, double d, V &u) const
		{
			size_t k = 1;
			while (k + 1 < s.at.size () && s.at[k] < d) k++;
			PF a = s.line[k - 1], b = s.line[k];
			double l = s.at[k] - s.at[k - 1], t = l > 1e-3 ? (d - s.at[k - 1]) / l : 0.0;
			u = V{ (b.x - a.x) / (l > 1e-3 ? l : 1.0), (b.y - a.y) / (l > 1e-3 ? l : 1.0) };
			return V{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
		}
		/// between a big bridge's towers (no piers)
		bool MainSpan (const Edge &e, double s) const
		{
			if (!e.span) return false;
			const OnSpan &o = onSpan[e.span - 1];
			const Span &S = spans[o.span];
			double d = o.back ? o.d0 - s : o.d0 + s;
			d -= 0.5 * S.len;
			const double m = S.main < 0.0f ? -S.main : S.main;
			return m > 0.0 && (d < 0.0 ? -d : d) < 0.5 * m + 8.0;
		}
		std::vector<Area> areas;
		std::vector<Ring> rings;
		std::vector<PF> apts;          // the areas' points
		std::vector<uint8_t> inner;    // (a point: the line that ends in it: 1 lies between two waters, no shore; 2 a shore, the same as another water's; 3 that one, if one of them is the sea's)
		/// a river, a lake: areas that touch or overlap are one water; the sea is none of them (0)
		struct Water { bool river; };
		std::vector<Water> waters;     // (from 1)
		std::vector<uint16_t> waterOf; // (an area's)
		mutable std::once_flag levelsOnce; mutable std::shared_ptr<const void> levels; // (CityMap::Levels)
		std::vector<uint32_t> walk;    // the faces' half edges
		std::vector<Face> faces;
		std::vector<uint32_t> decks;   // the edges that are bridges or raised
		void FacesNear (double x0, double x1, double y0, double y1, std::vector<uint32_t> &out) const; ///< faces with streets or ground in a box
		std::vector<std::vector<uint32_t>> node; // the edges at a node (edge * 2 + (it ends there))

		/// segments within r of a point's (box) - also twice; fn returns false: enough
		template <class F> void SegsNear (double x, double y, double r, F fn) const
		{
			int i0 = CellX (x - r), i1 = CellX (x + r), j0 = CellY (y - r), j1 = CellY (y + r);
			for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
				size_t c = (size_t)j * nx + i;
				for (uint32_t k = cellStart[c]; k < cellStart[c + 1]; k++) if (!fn (segs[cellSeg[k]], cellSeg[k])) return;
			}
		}
		/// height of a way over the ground at s [m] along an edge; the ramps' slope
		double Height (const Edge &e, double s) const;
		double Slope (const Edge &e) const { return ways[e.way].cls <= W_TRUNK || ways[e.way].cls == W_RAMP ? 0.045 : 0.065; }

		/// kind of ground at a point; sd: the signed distance to the water [m], > 0 on land, within +-LAND_FAR
		uint8_t Land (double x, double y, float *sd = nullptr, float *river = nullptr, uint16_t *water = nullptr) const; ///< river: to rivers and canals only; water: which is there or nearest within LAND_FAR (0: the sea, none)
		static constexpr float LAND_FAR = 31.0f;
		/// the same distance and water for a single point, without the grid Land makes of the 256 m about it (for points far apart)
		void WaterNear (double x, double y, float &sd, uint16_t &water) const;
		/// The kind of ground and the distance to the water on n x n points step
		/// [m] apart, (0, 0) at a place given by (lng, lat) -> (column, row) at;
		/// reach: how far the distance is known [m]
		void LandMap (int n, double step, const std::function<void(double, double, double&, double&)> &at, double reach, uint8_t *kind, float *sd) const;
		/// pieces of the banks of rivers, lakes and the sea within a box: fn (a, b, area) with the land on the left
		void Banks (double x0, double x1, double y0, double y1, const std::function<void(PF, PF, uint32_t area)> &fn) const;

		/// the shores of the waters but the sea: not where two waters meet, at the map's edge or in a hole
		void Shores (const std::function<void(PF, PF, uint16_t water)> &fn) const;

		/// in one of the rules' holes, or where the map does not reach
		bool Hole (double x, double y) const
		{
			if (cover.nx && !cover.In (0.5 + 0.5 * x / (hlng * kx), 0.5 + 0.5 * y / (hlat * R))) return true;
			for (const Gap &g : gaps) {
				double dx = g.b.x - g.a.x, dy = g.b.y - g.a.y, px = x - g.a.x, py = y - g.a.y, l2 = dx * dx + dy * dy;
				double t = l2 > 1.0 ? (px * dx + py * dy) / l2 : 0.0;
				t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
				px -= t * dx, py -= t * dy;
				if (px * px + py * py < (double)g.r * g.r) return true;
			}
			return false;
		}
		/// none of these in a box (some near it: false too)
		bool Whole (double x0, double x1, double y0, double y1) const { return gaps.empty () && cover.All (0.5 + 0.5 * x0 / (hlng * kx), 0.5 + 0.5 * x1 / (hlng * kx), 0.5 + 0.5 * y0 / (hlat * R), 0.5 + 0.5 * y1 / (hlat * R)); }
		size_t Bytes () const;
		void ToLatLng (double x, double y, double &lat, double &lng) const { lat = lat0 + y / R, lng = lng0 + x / kx; }
		void ToPlane (double lat, double lng, double &x, double &y) const { x = (lng - lng0) * kx, y = (lat - lat0) * R; }

	private:
		struct Gap { PF a, b; float r; };
		std::vector<Gap> gaps;
		void Cut ();
		void Graph (const WayRules &rules);
		void Lift (const WayRules &rules);
		void Spans (const WayRules &rules, const std::vector<float> &wet, std::vector<float> &H);
		void Junctions (const WayRules &rules);
		void Walks ();
		void Grid ();
		void IndexWays ();
		void IndexLand ();
		void BridgeTiles () const;
		void Waters ();
		int CellX (double x) const { int i = (int)((x - gx0) * (1.0 / GCELL)); return i < 0 ? 0 : i >= nx ? nx - 1 : i; }
		int CellY (double y) const { int i = (int)((y - gy0) * (1.0 / GCELL)); return i < 0 ? 0 : i >= ny ? ny - 1 : i; }
		static constexpr double GCELL = 64.0, LTILE = 256.0;
		static constexpr int LN = 64; // (a tile's points: 4 m apart)
		std::vector<std::vector<uint32_t>> faceCell; int fx = 0, fy = 0; // (FCELL)
		static constexpr double FCELL = 512.0;
		double gx0, gy0; int nx, ny;
		std::vector<uint32_t> cellStart, cellSeg;
		// areas by the tiles they touch
		int lx, ly; std::vector<uint32_t> tileStart, tileArea;
		std::vector<uint32_t> rowStart; std::vector<std::pair<uint32_t, uint32_t>> rowEdge; // (points of apts)
		struct LandTile { std::vector<uint8_t> kind; std::vector<int8_t> sd, rd; std::vector<uint16_t> water; }; // (kind: 1 or LN^2; sd, rd (rivers), water: none or (LN+1)^2, 1/4 m)
		std::shared_ptr<const LandTile> Tile (int i, int j) const;
		mutable std::mutex tileMtx;
		mutable std::unordered_map<int, std::shared_ptr<const LandTile>> tiles[2]; ///< (made near, and by threads that are farAway)
	public:
		/// this thread makes things far off, over a whole city (CityMap::MakeCells): its
		/// tiles do not push out those near the camera
		static thread_local bool farAway;
	private:
		uint64_t serial = 0;
	};

} // namespace cities

#endif // !__CITYOSM_H
