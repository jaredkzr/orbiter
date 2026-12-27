// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The ground scatter of a planet drawn around the camera: rocks, boulders,
// trees, shrubs and grass where the core places them (oapiScatter*: the
// same objects vessels collide with). Cells of each layer within its range
// are read from the core (a time budget per frame, nearest first) and
// kept; each frame the instances in view are sorted into batches per mesh
// and level of detail, faded out towards the end of the range, and drawn
// instanced (depth prepass, opaque pass, shadow maps). Instances near the
// camera also go into the ray tracing scene.
//
// Far plants (beyond FAR_DIST of an anchor) are impostors in a static
// buffer (positions relative to the anchor, planet frame), built over a few
// frames when the camera has moved from the anchor or new cells have come,
// and drawn without per-instance work; the impostor shader picks their
// views. Cells in a far set are drawn there beyond FAR_DIST of its anchor,
// by the per-frame path within it.
// =======================================================================

#ifndef __SCATTERFIELD_H
#define __SCATTERFIELD_H

#include "ScatterAssets.h"
#include "VkContext.h"
#include <deque>
#include <future>
#include <array>
#include <memory>
#include <unordered_map>
#include <unordered_set>

namespace vkscatter {

	class Field {
	public:
		Field (Scene *scene, OBJHANDLE hPlanet);
		~Field ();
		/// the planet has ground scatter
		bool Active () const { return active; }
		/// Its assets made, a few ms a frame (all: now); true: all are there
		bool Make (bool all);
		/// cells still to read (the loading's hold: VulkanClient::WarmUp)
		bool Busy () const { return !made || active && (Pendings () || !inflightKeys.empty ()); }
		/// Read cells, sort the instances, upload them (before the shadow maps)
		void Prepare ();
		void Render (RenderPass pass);
		void RenderShadow (ShadowMap &sm);

	private:
		struct Kind {          // a core asset
			const Asset *asset = nullptr; // its meshes (null: not drawn)
			double size = 0.0;   // largest extent at scale 1 [m]
			double scale = 1.0;  // mesh -> core size (plants)
			int kind = 0;        // SCATTERKIND
			float tint[3] = { 1, 1, 1 }; // colour factor
		};
		struct Inst {
			VECTOR3 pos;         // planet frame [m]
			float R[9];          // object -> planet frame, scaled (row-major)
			float size;          // largest extent [m]
			uint16_t kind;
			uint8_t tone = 0;    // grass: its colour (GrassTone; 0: the asset's)
		};
		struct Cell {
			int layer;
			std::vector<Inst> inst;
			VECTOR3 centre{};    // planet frame
			double radius = 0.0;
			bool allImp = false; // all its instances have impostors (far-set candidates)
		};
		bool made = false;       // (Make)
		VECTOR3 lastP = _V(0, 0, 0); // (the camera, planet frame)
		std::vector<std::array<float, 3>> tones; // grass colours (GrassTone), made at the start
		struct Batch { const VkMesh *mesh; uint32_t first, count; int kind; bool impostor = false; float range = 0.0f; const float *tint = nullptr; };

		// far set (active), and the one being built
		struct Far {
			unsigned id = 0;
			VECTOR3 anchor{};      // planet frame
			vkc::Buffer buf;
			std::vector<Batch> batches;
			std::unique_ptr<VkMesh> rtProxy; // ray tracing: stand-ins of the plants (crowns) that block the sun
		} far;
		// (built on a thread: its instances and stand-ins, then their copies into the
		// buffers made here for them)
		struct FarJob;
		struct FarBuild {
			unsigned id = 0;
			std::shared_ptr<FarJob> job;
			std::future<void> done;
		} fb;
		static void MakeFar (FarJob &job);
		static void CopyFar (FarJob &job);
		void BuildFar (const VECTOR3 &P);
		uint64_t farFrame = 0; // when the last far set was started
		bool farStale = false; // [basebuilder] cells of the far set were dropped (a change): built again

		void Fetch (int layer, int row, int col, Cell &c);
		VECTOR3 CellCentre (int layer, int row, int col) const;

		Scene *scene;
		OBJHANDLE hPlanet;
		double R;
		bool active = false;
		std::unique_ptr<Library> lib;
		std::vector<Kind> kinds;
		std::vector<SCATTERLAYER> layers;
		double maxRange = 0.0;
		std::unordered_map<uint64_t, Cell> cells; // (read; empty ones too)
		std::vector<std::vector<Inst>> gone; // (instances of cells dropped while a far set is made from them)
		void Drop (uint64_t key);
		struct Pending { uint64_t key; int layer, row, col; double d; bool stale = false; };
		struct Listed {        // a cell within a layer's range: its state here
			uint64_t key;
			enum State : uint8_t { MISSING, EMPTY, READ } state;
		};
		struct Live {          // a cell with instances (what each frame asks of it)
			uint64_t key;
			VECTOR3 centre;
			double radius;
			const Inst *inst;
			uint32_t n;
			unsigned farIn, farPending; // the far set that has its far instances; the one being built
			bool allImp;
			bool farOnly;        // all its instances are the far set's
		};
		static Live MakeLive (uint64_t key, const Cell &c) { return { key, c.centre, c.radius, c.inst.data (), (uint32_t)c.inst.size (), 0, 0, c.allImp, false }; }
		struct Listing {       // the cells of a layer near the camera
			bool valid = false;
			VECTOR3 P{};         // camera position listed from (planet frame)
			std::vector<Listed> cells; // (sorted by key)
			std::vector<Live> live;    // those read, not empty
			std::vector<Pending> pending; // those to read, farthest first
		};
		std::vector<Listing> listing; // per layer
		bool Pendings () const { for (const Listing &ls : listing) if (!ls.pending.empty ()) return true; return false; }
		std::vector<int> listOrder;   // (the layers, the fewest cells first)
		std::vector<int> listCells;   // (a list being made: kept for its memory)
		std::vector<uint64_t> listKeys;
		std::vector<Listed> listNew;
		// (cells made by the core on worker threads, oapiScatterPrefetchCell;
		// read in the order they were sent, nearest first, when made)
		std::deque<Pending> inflight;
		std::unordered_set<uint64_t> inflightKeys;
		std::shared_ptr<struct PrefetchJobs> jobs;
		unsigned generation = 0;
		uint64_t frame = 0;

		// this frame (the sorted instances: kept for their memory)
		struct Row { float v[12]; };
		std::vector<std::vector<Row>> bucket, sbucket, grass;
		std::vector<uint32_t> grassUsed;
		std::vector<Batch> batches, shadowBatches;
		struct RTInst { const VkMesh *mesh; Mat4 M; double dist; }; // M: object -> global frame relative to the camera
		std::vector<RTInst> rtInst;
		VECTOR3 origin{};      // camera position the instances are relative to
		vkc::Buffer buf[vkc::FRAMES_IN_FLIGHT];
	};

} // namespace vkscatter

#endif // !__SCATTERFIELD_H
