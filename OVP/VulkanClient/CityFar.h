// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The buildings of a planet's cities far from the camera, where CityField
// no longer draws them in full: plain boxes of one colour a side.
//
// The ground is divided into tiles (4 x 4 of the core's cells, some 2 km),
// each made once on a worker thread (oapiCityMakeCells) into a buffer of its
// own and kept while it is near enough. In a tile the high buildings come
// first, the highest before the others; then the houses in random order.
// Near, all are drawn; farther off only the first of the houses, each as
// much wider as others are left out: the ground stays as built up and no
// more than so many are drawn for a pixel, however far the city goes.
//
// Where a building goes over from CityField's to this one is a matter of
// its own number (cityreach.glsl), the same on both sides.
//
// By night they have the near ones' lit windows as seen from afar and red
// lights; from 3 to 6 km up the night light texture takes over (cityreach.glsl).
//
// ORBITER_VK_CITY_FAR=0 turns it off.
// =======================================================================

#ifndef __CITYFAR_H
#define __CITYFAR_H

#include "VkContext.h"
#include "Scene.h"
#include "CityKit.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace vkcity {

	/// A building (cityfar.glsl FarCorner), in its tile's frame
	struct FarInst {
		uint32_t xz;    // east, north: 16 bits each over 3072 m about the middle
		uint32_t yac;   // up (16 bits, 5 cm, from -400 m), turn (8, of half a turn), number (8: cityreach.glsl)
		uint32_t size;  // width, depth (10 bits each), height (12) [0.25 m]
		uint32_t col;   // walls, roof: RGB 565, square roots
	};
	static_assert (sizeof(FarInst) == 16, "FarInst");

	class FarField {
	public:
		/// (but with ORBITER_VK_CITY_FAR=0)
		static bool Wanted ();
		FarField (Scene *scene, OBJHANDLE hPlanet, const Kit *kit);
		~FarField ();
		/// Once a frame: the camera's place (planet frame), its altitude above the ground [m], where it looks
		void Prepare (const VECTOR3 &P, double alt, const VECTOR3 &look);
		/// No new tiles for now (the first of the near set is being made: all threads for that)
		void Hold (bool h);
		/// [basebuilder] what stands near these places made again
		void Changed (const std::vector<VECTOR3> &p, const std::vector<double> &r);
		void Clear ();
		void Render (RenderPass pass, const MATRIX3 &Rp, const VECTOR3 &gp, const VECTOR3 &cam, float hour);
		/// the red lights on the towers, near ones' too (Scene::DrawLamps)
		void DrawRed (const MATRIX3 &Rp, const VECTOR3 &gp, const VECTOR3 &cam, const VECTOR3 &sun, float fadeFrom, float range, float halfSize, float bright);

	private:
		struct Tile {
			int kind = -1;                 // what is in it: 0 all, 1 the high ones, -1 not made yet
			unsigned version = 0;          // (Changed)
			bool redo = false;             // (to be made again; drawn until then)
			vkc::Buffer buf;
			uint32_t n = 0, nHigh = 0, nRed = 0; // (its red lights: after the buildings)
			VECTOR3 org{}, E{}, U{}, N{};  // its frame (planet frame)
			double radius = 0.0;
			float top = 0.0f;              // its highest [m]
		};
		struct Job { uint64_t key; int kind; unsigned version, epoch; double d; };
		struct Done { Job job; Tile tile; double ms; };
		void Work ();
		void Make (const Job &j, Tile &t) const;
		void Plan (const VECTOR3 &P);
		void Drop (Tile &t);
		int Cols (int row) const;
		int TileCols (int tr) const;
		VECTOR3 Centre (uint64_t key) const;

		Scene *scene;
		vkc::Context *ctx;
		OBJHANDLE hPlanet;
		const Kit *kit;
		double R, cell;
		int rows;
		vkc::Buffer ib;
		std::unordered_map<uint64_t, Tile> tiles;
		VECTOR3 planned{}, P{}, ahead{};   // (ahead: where the camera looked, along the ground)
		double alt = 0.0;
		bool stale = true, turned = false;
		unsigned epoch = 0;                // (Clear: what was being made then is not taken)
		std::vector<std::thread> threads;
		std::mutex mtx;
		std::condition_variable cv;
		std::vector<Job> jobs;             // farthest first
		std::vector<uint64_t> making;      // (being made)
		std::vector<Done> done;
		bool stop = false, held = false;
		std::chrono::steady_clock::time_point t0; // (since the jobs were none)
		size_t made = 0;
		double msMade = 0.0;
	};

} // namespace vkcity

#endif // !__CITYFAR_H
