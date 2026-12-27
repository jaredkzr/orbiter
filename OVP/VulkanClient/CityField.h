// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The procedural cities of a planet drawn around the camera: the buildings
// the core places (oapiCity*: the same ones vessels collide with).
//
// Cells are read in tiers by distance: near ones with all their buildings,
// farther ones with only the taller. The buildings in reach go into a
// static instance buffer (positions relative to an anchor, planet frame),
// built over a few frames when the camera has moved from the anchor, and
// drawn without per-instance work: batches by kind and colour. The near
// ones also cast into the shadow maps and go into the ray tracing scene.
//
// The streets about the anchor are drawn into a road map (two levels: fine
// near the anchor, coarse further out) on a worker thread, which the tile
// shader lays over the terrain (Scene::SetCityMap), with the light of their
// street lamps; the lamps themselves glow at night (Scene::DrawLamps).
// Windows light up at night by the local time (building.frag).
// =======================================================================

#ifndef __CITYFIELD_H
#define __CITYFIELD_H

#include "VkContext.h"
#include "VkMesh.h"
#include "Scene.h"
#include "CityKit.h"
#include "CityFar.h"
#include <array>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <unordered_map>
#include <vector>

namespace vkcity {

	class Field {
	public:
		Field (Scene *scene, OBJHANDLE hPlanet);
		~Field ();
		/// the planet has cities
		bool Active () const { return active; }
		/// a set being built (the loading's hold: VulkanClient::WarmUp)
		bool Busy () const { return active && (build.active || !set.whole || roadJob.valid () || roadUp); }
		/// Read cells, continue the instance set (before the shadow maps)
		void Prepare ();
		void Render (RenderPass pass);
		void RenderShadow (ShadowMap &sm);

	private:
		struct Inst {
			VECTOR3 pos;   // planet frame [m]
			BInst bi;      // (its position relative to the set's anchor filled in there)
			uint8_t shape;
		};
		struct Cell {
			int tier;
			std::vector<Inst> inst;
		};
		typedef std::shared_ptr<Cell> CellPtr; // (the workers read them)
		// instances of a shape, drawn together; those of a group (a sector of
		// a ring about the anchor) have a bounding sphere (relative to the anchor)
		struct Batch { uint32_t first, count; int shape; VECTOR3 centre; double radius; };

		struct Set {
			unsigned id = 0;
			bool whole = true; // (false: the near cells only, the first set after an arrival)
			VECTOR3 anchor{};
			vkc::Buffer buf;
			std::vector<Batch> batches, shadow;
			std::vector<float> rt; // near buildings for ray tracing: boxes (rows of 3x4, scaled; relative to the anchor; a colour)
		} set;
		struct Seg { VECTOR3 a, b; float width; int kind; int8_t cls; uint8_t flags, lanes; float walk, ja, jb, s; }; // (CITYSTREET)
		typedef std::shared_ptr<const std::vector<Seg>> SegsPtr; // (a cell's)
		// a set being built: its cells made by the core on worker threads
		// (oapiCityPrefetchCell), read here nearest first, then put together
		// on a worker thread (Assemble)
		struct Work {
			struct Item { int row, col; double minHeight; bool cell, streets, near; }; // (near: its streets are in the maps)
			OBJHANDLE hPlanet;
			std::vector<Item> items;
			std::vector<uint64_t> keys;
			std::unique_ptr<std::atomic<bool>[]> done;
			std::atomic<size_t> next{ 0 };
			std::atomic<bool> cancel{ false };
			std::vector<std::future<void>> threads;
			bool Running ();
		};
		struct Build {
			bool active = false, whole = true;
			unsigned id = 0;
			VECTOR3 anchor{};
			std::vector<uint64_t> keys;
			size_t next = 0;
			std::future<std::shared_ptr<Work>> plan; // (which cells, nearest first, and what of them is still to be read: Start)
			std::shared_ptr<Work> work;
			std::unordered_map<uint64_t, CellPtr> kept;       // (those of the set: `cells` once it is done)
			std::unordered_map<uint64_t, SegsPtr> keptStreets;
			bool streets = false;                             // (any at all)
			std::vector<CellPtr> cells;
			vkc::Buffer buf;
			std::future<Set> job; // (Assemble)
			std::chrono::steady_clock::time_point start;
		} build;
		std::vector<std::shared_ptr<Work>> oldWork; // (cancelled, still running)
		void Start (const VECTOR3 &P);
		void Cancel ();
		void Continue ();
		static Set Assemble (std::vector<CellPtr> cells, VECTOR3 anchor, BInst *dst);
		void Release (); // (far above the cities: all of it freed; rebuilt on the way down)

		// the road map
		/// a map's texels, in a buffer they are uploaded from (roadStage)
		struct Plane {
			uint8_t *p = nullptr;
			size_t n = 0;
			void assign (size_t size, uint8_t v) { n = size; memset (p, v, n); }
			void clear () { n = 0; }
			bool empty () const { return !n; }
			uint8_t *data () { return p; }
			uint8_t &operator[] (size_t i) { return p[i]; }
		};
		struct RoadMap {
			VECTOR3 centre{}, X{}, Y{};
			Plane fine;                  // the streets' geometry near the camera (StartRoads)
			Plane coarse;                // asphalt, pavement, the lamps' light, its LED share; below them (2nd half): the roofs' colour and cover
			Plane far;                   // the built-up share, the glow of the towns about, the roofs' mean brightness, how large the town is
			Plane ground;                // a city's map near: the streets' kinds, water, green, paving (GroundMaps)
			Plane wide;                  // the same far: water, green, paving; whether there is a map
			std::vector<BInst> posts; // the posts of the lamps near, the cars, the fences and hedges
			bool quays = false;       // the map's rivers run between walls
			bool gardens = false;     // its style has gardens
			uint32_t nPost = 0;
			std::vector<Batch> dress; // the cars, fences and hedges among them (relative to centre)
			uint64_t nShadow = 0;     // (bits: those that cast shadows)
			std::vector<float> lamps; // street lamps: position relative to centre (planet frame), white LED (1) to sodium (0); 2: a tower's red light
		};
		std::unordered_map<uint64_t, SegsPtr> streets; // per cell (row, column)
		std::vector<SegsPtr> roadSegs;      // of the set being built
		std::future<RoadMap> roadJob;
		VkTexture *roadTex[5] = {};         // fine, coarse, far, ground, wide
		vkc::Buffer roadStage[5];           // the maps on their way: written by the job, copied from by the frames
		uint64_t roadUsed = 0;              // (the frame that last had to do with them)
		std::future<void> stageJob;         // (roadStage being made)
		void DropStage (), DropUpload (), DropRoads ();
		std::unique_ptr<RoadMap> roadUp;    // being uploaded, a texture a frame
		vkc::Buffer lampNew;                // (its lamps and posts, copied on a thread)
		std::future<void> lampCopy;
		uint32_t lampCountNew = 0;
		std::future<void> freed;            // (what a set left behind, being freed)
		uint8_t mapped_ = 0;
		float mapSd_ = 0.0f;
		std::vector<std::shared_ptr<void>> trash; // what a set leaves behind, freed by the road job
		VkTexture *roadNew[5] = {};
		vkc::Buffer lampBuf;                // the street lamps (RoadMap::lamps), then the posts and the dressing
		uint32_t lampCount = 0, postCount = 0;
		uint64_t dressShadow = 0;
		std::vector<Batch> dress;           // (RoadMap::dress)
		VECTOR3 lampCentre{}, mapCentre{};
		std::vector<CellPtr> roadCells;     // its cells (the roofs)
		void StartRoads (const VECTOR3 &anchor);
		static void FineMap (RoadMap &rm, const std::vector<Seg> &segs);
		static void GroundMaps (RoadMap &rm, const std::vector<Seg> &segs, OBJHANDLE hPlanet, const std::vector<CITYPROP> &props, std::vector<uint8_t> &core, std::vector<uint8_t> &bare); // (core: ROAD_N^2, 1 where all is paved; bare: 1 where a player's base cleared the ground; empty: nowhere)
		static void LotMap (RoadMap &rm, const std::vector<CITYPROP> &props, const std::vector<uint8_t> &core, const std::vector<uint8_t> &bare);
		void FinishRoads ();
		void Fetch (uint64_t key, Cell &c);
		VECTOR3 CellCentre (int row, int col) const;

		Scene *scene;
		OBJHANDLE hPlanet;
		double R, cellSize = 0.0;
		bool active = false;
		bool first = true;       // no set built yet (the first one in more haste)
		bool roadWaiting = false; // (the set's road map waits for the running job)
		bool roadStale = false;  // the running road job's map is not wanted (Release)
		double camAlt = 0.0;     // the camera's altitude above the ground [m] (Prepare)
		std::unique_ptr<VkMesh> box;   // (ray tracing)
		std::unique_ptr<Kit> kit;
		std::unique_ptr<FarField> far;   // (null: not asked for)
		std::unordered_map<uint64_t, CellPtr> cells;
		unsigned generation = 0;
		uint64_t frame = 0;
		std::vector<std::pair<Mat4, std::array<float, 3>>> rtThis; // this frame: boxes, their colours
		VECTOR3 origin{};
		VECTOR3 lastP{}; // (the camera, planet frame)
	};

} // namespace vkcity

#endif // !__CITYFIELD_H
