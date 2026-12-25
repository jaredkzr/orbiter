// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// How sheltered a planet's water is: the share (0..1) of the open sea's
// waves that reach a point, from the coastlines about it.
//
// The waves of a wind grow with the open water it has blown over (the
// fetch: JONSWAP, the energy proportional to it) until the sea is fully
// developed. Lagoons, canals, harbours and ponds have next to none. Here
// the open water in DIRS directions about a point is measured over the
// land/water masks, up to FETCH_MAX, and averaged: a straight open coast
// (half of the directions) has the open sea's waves (swell turns towards
// the shore: the wind's direction is left out), a lagoon a small part.
//
//   share s of the open sea's significant height:
//      s = min (1, GAIN mean (F / FETCH_MAX)) ^ POWER
//   a wave of wavenumber k then has its amplitude times exp (-Q / k^2),
//      Q = 0.625 wp^4 (1/s^2 - 1) / g^2
//   (the Pierson-Moskowitz spectrum with its peak moved to the higher
//   frequency at which its height is s times the open sea's: the long waves
//   go first). The physics (SeaSwell.h) and the client's shaders
//   (swell.glsl, tilewater.glsl) use the same s and the same formula.
//
// Two grids in latitude and longitude, those of the mask tiles' texels: a
// fine one (about 150 m on Earth) and a coarse one (1.2 km), whose fetches
// are the fine one's beyond its margins. Made in blocks (a tile each), on
// demand, kept. Deterministic: a function of the masks alone.
// =======================================================================

#ifndef __SEASHELTER_H
#define __SEASHELTER_H

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace sea {

	/// Q [1/m^2] for the share s: a wave's amplitude is times exp (-Q / k^2); wp: the open sea's peak [rad/s]
	double ShelterQ (double s, double wp, double g);

	class Shelter {
	public:
		static constexpr int N = 512;             ///< cells of a block's side (a mask tile's texels)
		static constexpr int LEVEL[2] = { 12, 9 }; ///< the mask tiles' levels: the fine grid's, the coarse grid's
		static constexpr int DIRS = 32;
		static constexpr double FETCH_MAX = 120e3; ///< [m]
		static constexpr double GAIN = 2.5, POWER = 0.75;

		/// a mask tile's N x N land flags (1: land, 0: water), row 0 the northernmost; false: no data (taken as open water)
		typedef std::function<bool (int lvl, int ilat, int ilng, uint8_t *land)> LandFn;

		Shelter (double radius, LandFn land);
		~Shelter ();

		/// share of the open sea's wave height at a point [rad] (computed now if it is not yet). Any thread
		double At (double lat, double lng);
		/// have the point's surroundings made in the background
		void Prefetch (double lat, double lng);

		/// A piece of a grid: n x n cells, share x 65535, row 0 the northernmost, its first cell at
		/// (row, col) of the grid (rows from the north pole, columns from longitude -180 deg, wrapped);
		/// wait: false: false returned (out untouched) if some of it is still to be made, which is then begun
		bool Map (int grid, int row, int col, int n, uint16_t *out, bool wait);
		/// cells from pole to pole of a grid (twice as many around)
		static int Rows (int grid) { return N << (LEVEL[grid] - 4); }

	private:
		struct Block {
			bool ready = false;
			std::vector<uint16_t> s;     // N x N
			std::vector<uint8_t> dirs;   // (coarse grid) fetches per direction, (N/2)^2 each, of FETCH_MAX
			uint64_t used = 0;
		};
		typedef std::shared_ptr<Block> BlockRef;
		BlockRef Get (int grid, int ilat, int ilng, bool wait);
		void Make (int grid, int ilat, int ilng, Block &b);
		void Sweep (int grid, int ilat, int ilng, Block &b);
		void Loop ();

		double R;
		LandFn land;
		std::mutex mtx;
		std::condition_variable cv, cvDone;
		std::map<uint64_t, BlockRef> blocks[2];
		std::vector<uint64_t> queue; // (grid << 60 | key)
		std::thread worker;
		bool quit = false;
		uint64_t clock = 0;
	};

} // namespace sea

#endif // !__SEASHELTER_H
