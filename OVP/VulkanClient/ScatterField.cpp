// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "ScatterField.h"
#include "Scene.h"
#include "Shadows.h"
#include "VulkanClient.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace vkscatter {

// A field's cells being made on the prefetch threads
struct PrefetchJobs {
	std::mutex m;
	std::condition_variable cv;
	std::unordered_map<uint64_t, int> done; // (made, not yet read: a cell may be sent again after a clear)
	int queued = 0, running = 0;
	bool cancelled = false;
};

namespace {

	const double SHADOW_RANGE = 300.0; // [m] rocks casting into the shadow maps
	const double SHADOW_RANGE_PLANT = 150.0; // [m] plants (many, alpha-tested)
	const double RT_RANGE = 150.0;     // [m] rocks in the ray tracing scene
	const double RT_RANGE_PLANT = 160.0; // [m] plants (beyond: the far set's stand-ins)
	const double RT_NEAR = 80.0;       // [m] ... also those out of view
	const size_t RT_MAX = 2500;        // (the nearest)
	// levels of detail: by size on screen [pixels]
	const int SLOTS = 5; // per asset: levels of detail 0 to 3, impostor
	const double FAR_DIST = 500.0;     // [m] far set: instances beyond this distance of its anchor
	const double FAR_MOVE = 150.0;     // [m] new far set when the camera has moved this far from the anchor
	const size_t FAR_NEWCELLS = 64;    // ... or this many candidate cells have come since,
	const uint64_t FAR_MIN_FRAMES = 180; // ... and this many frames have passed since the last one
	// (fixed steps, for comparisons: the far sets in the frame they are due, not when a thread is done)
	const bool fixedFrames = getenv ("ORBITER_VK_FRAMETIME") != nullptr;
	const double RT_PROXY_MIN = 100.0;  // [m] plants with impostors from this distance of the far set's anchor ...
	const double RT_PROXY_MAX = 1500.0; // ... to this: stand-ins in the ray tracing scene (the near ones are meshes)
	const double FAR_THIN = 700.0;    // [m] beyond: a share FAR_THIN/d of the far plants, wider (canopy kept, less overdraw)
	inline int Lod (double px, size_t nLods)
	{
		int l = px > 400.0 ? 0 : px > 120.0 ? 1 : px > 30.0 ? 2 : 3;
		return std::min (l, (int)nLods);
	}
	// (trees with impostors: those from this size down, a tenth of the triangles' time)
	const double IMPOSTOR_PX = 80.0;
	// (grass: patches of many blades, a level by the width of a blade)
	inline int GrassLod (double px, size_t nLods)
	{
		int l = px > 450.0 ? 0 : px > 200.0 ? 1 : px > 90.0 ? 2 : 3;
		return std::min (l, (int)nLods);
	}

	// Grass has the colour of the ground it stands on: a step of luminance
	// and one from green to dry (TONE_L x TONE_D, tone 1 on; between two
	// steps either by chance), a batch each
	const int TONE_L = 14, TONE_D = 4;
	const double TONE_L0 = 0.012, TONE_LSTEP = 1.28;
	void ToneColour (int tone, float c[3])
	{
		double L = TONE_L0 * std::pow (TONE_LSTEP, (tone - 1) / TONE_D), d = (double)((tone - 1) % TONE_D) / (TONE_D - 1);
		// (of luminance 1: green as groundmat.glsl's GmGreens has it, dry grass)
		static const double GREEN[3] = { 0.86, 1.13, 0.42 }, DRY[3] = { 1.27, 1.0, 0.52 };
		for (int k = 0; k < 3; k++) c[k] = (float)(1.15 * L * (GREEN[k] + d * (DRY[k] - GREEN[k])) / GRASS_MEAN[k]);
	}
	uint8_t GrassTone (const float g[3], uint32_t h)
	{
		if (g[0] < 0.0f) return 0;
		double c[3];
		for (int k = 0; k < 3; k++) c[k] = g[k] <= 0.04045f ? g[k] / 12.92 : std::pow ((g[k] + 0.055) / 1.055, 2.4);
		double L = std::max (0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2], 1e-4);
		double dry = std::clamp (1.0 - (c[1] - c[0]) / std::max (c[1] + c[0], 1e-4) / 0.12, 0.0, 1.0);
		double u = (h & 0xffff) / 65536.0, v = (h >> 16) / 65536.0;
		int i = std::clamp ((int)std::floor (std::log (L / TONE_L0) / std::log (TONE_LSTEP) + u), 0, TONE_L - 1);
		int j = std::clamp ((int)std::floor (dry * (TONE_D - 1) + v), 0, TONE_D - 1);
		return (uint8_t)(1 + i * TONE_D + j);
	}

	const double FIRST_BUDGET = 0.008; // [s] (the frame the camera comes to a new place: the nearest)
	const double FETCH_BUDGET = 0.003; // [s] reading cells per frame (more while nothing is there yet)

	inline uint64_t Key (int layer, int row, int col)
	{
		return ((uint64_t)layer << 56) | ((uint64_t)(uint32_t)row << 28) | (uint64_t)(uint32_t)col;
	}

	const size_t MAX_INFLIGHT = 96;   // cells sent to the prefetch threads, not yet read
	const unsigned PREFETCH_THREADS = 3;
	const int PRIO_NICE = 5;          // (Linux: the prefetch threads' nice value)

	// Threads making cells in the core (oapiScatterPrefetchCell): the cells
	// were made on the main thread, 3 ms of most frames over a city
	class Prefetcher {
	public:
		static Prefetcher &Get () { static Prefetcher p; return p; }
		void Push (const std::shared_ptr<PrefetchJobs> &j, OBJHANDLE hp, uint64_t key, int layer, int row, int col)
		{
			{
				std::lock_guard<std::mutex> jl (j->m);
				j->queued++;
			}
			std::lock_guard<std::mutex> lk (m);
			queue.push_back ({ j, hp, key, layer, row, col });
			cv.notify_one ();
		}
		~Prefetcher ()
		{
			{ std::lock_guard<std::mutex> lk (m); quit = true; }
			cv.notify_all ();
			for (auto &t : threads) t.join ();
		}
	private:
		struct Job { std::shared_ptr<PrefetchJobs> j; OBJHANDLE hp; uint64_t key; int layer, row, col; };
		Prefetcher ()
		{
			for (unsigned i = 0; i < PREFETCH_THREADS; i++) threads.emplace_back ([this] { Loop (); });
		}
		void Loop ()
		{
#ifdef __linux__
			// (background work: below the frame's threads, the terrain's
			// workers and the sea field's, which the frame waits for)
			setpriority (PRIO_PROCESS, (id_t)syscall (SYS_gettid), PRIO_NICE);
#endif
			for (;;) {
				Job job;
				{
					std::unique_lock<std::mutex> lk (m);
					cv.wait (lk, [this] { return quit || !queue.empty (); });
					if (quit) return;
					job = std::move (queue.front ());
					queue.pop_front ();
				}
				{
					std::lock_guard<std::mutex> jl (job.j->m);
					job.j->queued--;
					if (job.j->cancelled) { job.j->cv.notify_all (); continue; }
					job.j->running++;
				}
				oapiScatterPrefetchCell (job.hp, job.layer, job.row, job.col);
				std::lock_guard<std::mutex> jl (job.j->m);
				job.j->running--;
				job.j->done[job.key]++;
				job.j->cv.notify_all ();
			}
		}
		std::vector<std::thread> threads;
		std::mutex m;
		std::condition_variable cv;
		std::deque<Job> queue;
		bool quit = false;
	};

} // namespace

// A far set being built: what it is made from, what is made
struct Field::FarJob {
	struct Src { uint64_t key; const Inst *inst; uint32_t n; VECTOR3 centre; double radius, d; int layer; }; // (the instances: the field's, kept while this runs, Field::gone)
	std::vector<Src> cells;
	std::vector<Kind> kinds;
	std::vector<SCATTERLAYER> layers;
	VECTOR3 anchor{};
	bool rt = false, made = false;       // (made: done but for the copies into the buffers)
	std::vector<std::vector<Row>> bucket; // per kind
	std::vector<float> range;             // per kind: of its layer
	std::vector<NTVERTEX> vtx;            // the stand-ins, in parts of up to 65535 vertices
	std::vector<uint16_t> idx;
	std::vector<VkMesh::Range> parts;
	vkc::Buffer buf, vtxUp, idxUp;
};

Field::Field (Scene *s, OBJHANDLE hp): scene (s), hPlanet (hp)
{
	R = oapiGetSize (hPlanet);
	int na = oapiScatterAssetCount (hPlanet);
	if (!na) { made = true; return; }
	char name[64];
	oapiGetObjectName (hPlanet, name, 64);

	bool plants = false, rocks = false;
	std::vector<SCATTERASSET> ca (na);
	for (int i = 0; i < na; i++) {
		oapiScatterAsset (hPlanet, i, &ca[i]);
		if (ca[i].kind != SCATTER_ROCK) plants = true; else rocks = true;
	}
	RockStyle style = !strcmp (name, "Mars") ? RockStyle::MARS : !strcmp (name, "Earth") ? RockStyle::GRANITE : RockStyle::REGOLITH;
	lib = std::make_unique<Library> (scene->Client()->Ctx(), scene->Client()->TexMgr());
	lib->Generate (name, style, plants, !rocks, true);
	// (the rocks the core lists, from any set)
	for (const SCATTERASSET &a : ca)
		if (a.kind == SCATTER_ROCK) lib->Later ([this, a] { lib->LoadRock (a.name, a.radius, a.height); });
	active = true; // (as far as is known: Make)
}

bool Field::Make (bool all)
{
	if (made) return true;
	if (!lib->Continue (all)) return false;
	made = true;
	char name[64];
	oapiGetObjectName (hPlanet, name, 64);
	const int na = oapiScatterAssetCount (hPlanet);
	std::vector<SCATTERASSET> ca (na);
	for (int i = 0; i < na; i++) oapiScatterAsset (hPlanet, i, &ca[i]);

	// the core's assets: meshes by name (rocks: mesh stems; plants: names)
	kinds.resize (na);
	int drawn = 0;
	for (int i = 0; i < na; i++) {
		Kind &k = kinds[i];
		k.kind = ca[i].kind;
		for (int c = 0; c < 3; c++) k.tint[c] = (float)ca[i].tint.data[c];
		k.size = std::max (2.0 * ca[i].radius, ca[i].height);
		for (const Asset &a : lib->Assets())
			if (a.name == ca[i].name) { k.asset = &a; break; }
		if (!k.asset) {
			oapiWriteLogV ("VulkanClient: ground scatter of %s: no mesh for %s", name, ca[i].name);
			continue;
		}
		// (plants: the height the core gives them, which their trunks have)
		if (k.kind != SCATTER_ROCK && k.asset->height > 0.0) k.scale = ca[i].height / k.asset->height;
		k.size = std::max (2.0 * k.asset->radius, k.asset->height) * k.scale; // (as drawn: crowns may be wider)
		drawn++;
	}
	int nl = oapiScatterLayerCount (hPlanet);
	layers.resize (nl);
	for (int l = 0; l < nl; l++) {
		oapiScatterLayer (hPlanet, l, &layers[l]);
		maxRange = std::max (maxRange, layers[l].range);
	}
	for (int l = 0; l < nl; l++) listOrder.push_back (l);
	std::stable_sort (listOrder.begin (), listOrder.end (), [this] (int a, int b) { return layers[a].range / layers[a].cell < layers[b].range / layers[b].cell; });
	active = drawn > 0 && nl > 0;
	oapiWriteLogV ("VulkanClient: ground scatter of %s: %d of %d assets, %d layers", name, drawn, na, nl);
	return true;
}

Field::~Field ()
{
	if (jobs) { // (cells being made: dropped, those running waited for)
		std::unique_lock<std::mutex> jl (jobs->m);
		jobs->cancelled = true;
		jobs->cv.wait (jl, [this] { return jobs->running == 0 && jobs->queued == 0; });
	}
	vkc::Context *ctx = scene->Client()->Ctx();
	if (fb.done.valid ()) fb.done.wait ();
	if (fb.job)
		for (vkc::Buffer *b : { &fb.job->buf, &fb.job->vtxUp, &fb.job->idxUp })
			if (b->buffer) ctx->DestroyBuffer (*b); // (not used by the GPU yet)
	if (far.buf.buffer) {
		vkc::Buffer bb = far.buf;
		ctx->DeferDestroy ([ctx, bb]() mutable { ctx->DestroyBuffer (bb); });
	}
	for (auto &b : buf)
		if (b.buffer) {
			vkc::Buffer bb = b;
			ctx->DeferDestroy ([ctx, bb]() mutable { ctx->DestroyBuffer (bb); });
		}
}

VECTOR3 Field::CellCentre (int layer, int row, int col) const
{
	// (the core's grid, GroundScatter.h)
	double cell = layers[layer].cell;
	int nr = std::max (1, (int)(PI * R / cell));
	double lat = -PI05 + (row + 0.5) * PI / nr;
	int nc = std::max (1, (int)(PI2 * R * cos (lat) / cell));
	double lng = -PI + (col + 0.5) * PI2 / nc;
	return _V(cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng)) * R;
}

void Field::Fetch (int layer, int row, int col, Cell &c)
{
	c.layer = layer;
	int n = oapiScatterCell (hPlanet, layer, row, col, nullptr, 0);
	std::vector<SCATTERINSTANCE> in (n);
	if (n) oapiScatterCell (hPlanet, layer, row, col, in.data(), n);
	c.inst.clear ();
	c.inst.reserve (n);
	c.allImp = true;
	VECTOR3 lo = _V(1e30, 1e30, 1e30), hi = _V(-1e30, -1e30, -1e30);
	for (const SCATTERINSTANCE &s : in) {
		if (s.asset < 0 || s.asset >= (int)kinds.size() || !kinds[s.asset].asset) continue;
		const Kind &k = kinds[s.asset];
		Inst x;
		x.pos = s.pos;
		double f = s.scale * k.scale;
		const double *m = s.rot.data;
		for (int i = 0; i < 9; i++) x.R[i] = (float)(m[i] * f);
		x.size = (float)(k.size * s.scale);
		x.kind = (uint16_t)s.asset;
		if (k.kind == SCATTER_GRASS) {
			uint64_t h = (uint64_t)(int64_t)(s.pos.x * 64.0) * 0x9e3779b97f4a7c15ull ^ (uint64_t)(int64_t)(s.pos.z * 64.0) * 0xbf58476d1ce4e5b9ull;
			h = (h ^ (h >> 31)) * 0x94d049bb133111ebull;
			x.tone = GrassTone (s.ground, (uint32_t)(h >> 32));
		}
		if (!k.asset->impostor) c.allImp = false;
		for (int i = 0; i < 3; i++) lo.data[i] = std::min (lo.data[i], s.pos.data[i]), hi.data[i] = std::max (hi.data[i], s.pos.data[i]);
		c.inst.push_back (x);
	}
	if (c.inst.empty()) {
		c.centre = CellCentre (layer, row, col);
		c.radius = 0.0;
		return;
	}
	c.centre = (lo + hi) * 0.5;
	c.radius = 0.0;
	for (const Inst &x : c.inst) c.radius = std::max (c.radius, length (x.pos - c.centre) + x.size);
}

void Field::Drop (uint64_t key)
{
	auto it = cells.find (key);
	if (it == cells.end()) return;
	if (fb.job && !it->second.inst.empty()) gone.push_back (std::move (it->second.inst));
	cells.erase (it);
}

void Field::Prepare ()
{
	batches.clear(); shadowBatches.clear(); rtInst.clear();
	if (!active || !made) return;
	frame++;
	VECTOR3 cam = scene->CameraPos (), P;
	oapiGlobalToLocal (hPlanet, &cam, &P);
	double alt = length (P) - R;
	const bool jumped = length (P - lastP) > maxRange;
	lastP = P;
	auto clear = [this] () {
		if (fb.job) for (auto &kv : cells) if (!kv.second.inst.empty()) gone.push_back (std::move (kv.second.inst));
		cells.clear();
		for (Pending &m : inflight) m.stale = true; // (still read in turn when made, and dropped)
		inflightKeys.clear ();
		for (Listing &ls : listing) ls = Listing();
	};
	// (cells of a place far from here: begun anew, as on a first visit, the
	// nearest waited for; not from above, where the world map is looked at)
	if (!cells.empty () && alt <= maxRange + 10e3 && !listing.empty () && listing[0].valid && length (P - listing[0].P) > 2.0 * maxRange) clear ();
	// (in the frame that makes the ship there: from the next one on)
	if (jumped && scene->madeOne && !scene->MakeNow ()) return;
	if (alt > maxRange + 10e3) { // (far above: nothing to draw; cells kept a while)
		// (and those about the ship flown, while its pilot looks at the world
		// map: there at once on stepping back in)
		auto atShip = [&] {
			OBJHANDLE hv = oapiGetFocusObject ();
			if (!hv || listing.empty () || !listing[0].valid) return false;
			VECTOR3 g, p;
			oapiGetGlobalPos (hv, &g);
			oapiGlobalToLocal (hPlanet, &g, &p);
			return length (p - listing[0].P) < maxRange;
		};
		if (!cells.empty() && alt > maxRange + 100e3 && !atShip ()) clear ();
		return;
	}
	unsigned gen = oapiScatterGeneration (hPlanet);
	if (gen != generation) {
		// [basebuilder] only the cells within the changed areas read again (all: the history lost)
		int na = cells.empty () ? -1 : oapiScatterChanges (hPlanet, generation, nullptr, nullptr, 0);
		if (na < 0) clear ();
		else {
			std::vector<VECTOR3> ap (na);
			std::vector<double> ar (na);
			if (na) oapiScatterChanges (hPlanet, generation, ap.data (), ar.data (), na);
			std::unordered_set<uint64_t> drop;
			std::vector<int> cl;
			for (int a = 0; a < na; a++)
				for (int l = 0; l < (int)layers.size (); l++) {
					int n = oapiScatterCells (hPlanet, l, ap[a], ar[a], nullptr, 0);
					cl.resize (2 * n);
					oapiScatterCells (hPlanet, l, ap[a], ar[a], cl.data (), n);
					for (int i = 0; i < n; i++) drop.insert (Key (l, cl[2*i], cl[2*i+1]));
				}
			size_t m = cells.size (), nd = 0;
			for (uint64_t k : drop)
				if (cells.count (k)) Drop (k), nd++;
			for (Pending &p : inflight) // (made before the change: dropped when made, read again)
				if (!p.stale && drop.count (p.key)) p.stale = true, inflightKeys.erase (p.key);
			for (Listing &ls : listing) { // (listed again: the cells to read, the live ones)
				ls.valid = false;
				for (Listed &e : ls.cells) if (drop.count (e.key)) e.state = Listed::MISSING;
				ls.live.erase (std::remove_if (ls.live.begin(), ls.live.end(), [&](const Live &e) {
					if (!drop.count (e.key)) return false;
					if (far.id && (e.farIn == far.id || (fb.job && e.farPending == fb.id))) farStale = true; // (its objects in the far set)
					return true;
				}), ls.live.end());
			}
			oapiWriteLogV ("VulkanClient: scatter refreshed %zu of %zu cells", nd, m);
		}
		generation = gen;
	}

	// The cells of a layer within its range, listed again when the camera
	// has moved a cell from where they were listed (within the range and a
	// cell: none missed in between). Tens of thousands of them, most of
	// them empty (trees to 4 km in a desert): listed, looked up and walked
	// every frame, they took 3 ms. Cells that left the list are dropped;
	// missing ones are read nearest first, some each frame.
	// A new list is merged with the old one (both sorted): only the cells
	// that came or went are looked up, and only this layer's to read are
	// found again (low and fast over the ground, the 8 m cells of the grass
	// had all layers' looked up and sorted every few frames)
	listing.resize (layers.size());
	std::vector<uint64_t> left;
	const auto tl = std::chrono::steady_clock::now ();
	for (int l : listOrder) {
		Listing &ls = listing[l];
		double margin = layers[l].cell;
		if (ls.valid && length (P - ls.P) <= margin) continue;
		// (a new place: the layers of the fewest cells first, those with
		// thousands in the next frames - all at once took 11 ms)
		if ((!ls.valid || length (P - ls.P) > layers[l].range) && !scene->MakeNow () && std::chrono::duration<double> (std::chrono::steady_clock::now () - tl).count () > 0.0015) {
			ls.valid = false;
			ls.pending.clear ();
			continue;
		}
		int n = oapiScatterCells (hPlanet, l, P, layers[l].range + margin, listCells.data(), (int)listCells.size() / 2);
		if (2 * (size_t)n > listCells.size()) {
			listCells.resize (2 * (size_t)n + 1024);
			n = oapiScatterCells (hPlanet, l, P, layers[l].range + margin, listCells.data(), (int)listCells.size() / 2);
		}
		listKeys.resize (n);
		for (int i = 0; i < n; i++) listKeys[i] = Key (l, listCells[2*i], listCells[2*i+1]);
		if (!std::is_sorted (listKeys.begin(), listKeys.end())) std::sort (listKeys.begin(), listKeys.end()); // (rows across the +-180 deg meridian)
		listKeys.erase (std::unique (listKeys.begin(), listKeys.end()), listKeys.end());
		std::vector<Listed> &was = ls.cells, &now = listNew;
		now.clear ();
		now.reserve (listKeys.size());
		ls.pending.clear ();
		size_t o = 0;
		left.clear ();
		auto leave = [&] (const Listed &e) { // (no longer listed; being made: dropped when made)
			if (e.state == Listed::READ) left.push_back (e.key);
			if (e.state != Listed::MISSING) Drop (e.key);
			else if (inflightKeys.erase (e.key))
				for (Pending &m : inflight) if (m.key == e.key) m.stale = true;
		};
		for (uint64_t k : listKeys) {
			while (o < was.size() && was[o].key < k) leave (was[o++]);
			Listed e = { k, Listed::MISSING };
			if (o < was.size() && was[o].key == k) e = was[o++];
			else {
				auto it = cells.find (k);
				if (it != cells.end()) {
					e.state = it->second.inst.empty() ? Listed::EMPTY : Listed::READ;
					if (e.state == Listed::READ) ls.live.push_back (MakeLive (k, it->second));
				}
			}
			if (e.state == Listed::MISSING && !inflightKeys.count (k)) {
				int row = (int)((k >> 28) & 0xfffffff), col = (int)(k & 0xfffffff);
				ls.pending.push_back ({ k, l, row, col, length (CellCentre (l, row, col) - P) });
			}
			now.push_back (e);
		}
		while (o < was.size()) leave (was[o++]);
		std::swap (was, now);
		if (!left.empty ()) // (sorted, as the lists are)
			ls.live.erase (std::remove_if (ls.live.begin(), ls.live.end(), [&](const Live &e) { return std::binary_search (left.begin(), left.end(), e.key); }), ls.live.end());
		std::sort (ls.pending.begin(), ls.pending.end(), [](const Pending &a, const Pending &b) { return a.d > b.d; });
		ls.P = P;
		ls.valid = true;
	}
	// the cells to read: made by the core on the prefetch threads, nearest
	// first, then read here in that order as they are done (at once: made
	// already)
	auto t0 = std::chrono::steady_clock::now();
	// (while empty up to 8 ms, waiting for them; in the loading's hold, and at a fixed frame time, 50)
	const bool first = cells.empty() || scene->warmingUp;
	double budget = !first ? FETCH_BUDGET : scene->warmingUp || fixedFrames ? 0.05 : std::clamp (0.016 - scene->Elapsed (), 0.001, FIRST_BUDGET); // (less in a frame long already: 0.024 gave frames of 36 ms)
	if (!jobs) jobs = std::make_shared<PrefetchJobs> ();
	auto send = [&] () {
		while (inflight.size() < MAX_INFLIGHT) {
			// (the nearest, any layer; taken from the backs)
			std::vector<Pending> *near = nullptr;
			for (Listing &ls : listing)
				if (!ls.pending.empty() && (!near || ls.pending.back().d < near->back().d)) near = &ls.pending;
			if (!near) break;
			Pending m = near->back();
			near->pop_back();
			inflight.push_back (m);
			inflightKeys.insert (m.key);
			Prefetcher::Get ().Push (jobs, hPlanet, m.key, m.layer, m.row, m.col);
		}
	};
	send ();
	while (!inflight.empty()) {
		Pending m = inflight.front();
		{
			std::unique_lock<std::mutex> jl (jobs->m);
			auto done = [&] { auto it = jobs->done.find (m.key); return it != jobs->done.end() && it->second > 0; };
			if (!done ()) {
				if (!first) break;
				double left = budget - std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
				if (left <= 0.0 || !jobs->cv.wait_for (jl, std::chrono::duration<double> (left), done))
					break;
			}
			if (--jobs->done[m.key] == 0) jobs->done.erase (m.key);
		}
		inflight.pop_front();
		if (!m.stale) {
			inflightKeys.erase (m.key);
			Cell &c = cells[m.key];
			Fetch (m.layer, m.row, m.col, c); // (made: taken from the core at once)
			Listing &ls = listing[m.layer];
			auto e = std::lower_bound (ls.cells.begin(), ls.cells.end(), m.key, [](const Listed &a, uint64_t k) { return a.key < k; });
			if (e != ls.cells.end() && e->key == m.key) e->state = c.inst.empty() ? Listed::EMPTY : Listed::READ;
			if (!c.inst.empty()) ls.live.push_back (MakeLive (m.key, c));
		}
		send ();
		if (std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() > budget) break;
	}

	// the far set: started, continued
	BuildFar (P);

	// the instances: in view (drawn), near (shadows), nearer (ray tracing)
	MATRIX3 Rp;
	oapiGetRotationMatrix (hPlanet, &Rp);
	VECTOR3 gp;
	oapiGetGlobalPos (hPlanet, &gp);
	origin = cam;
	VECTOR3 d0 = gp - cam;
	size_t nk = kinds.size();
	if (tones.empty ()) {
		tones.resize (1 + TONE_L * TONE_D);
		for (int t = 1; t < (int)tones.size (); t++) ToneColour (t, tones[t].data ());
	}
	const size_t NT = tones.size ();
	bucket.resize (nk * SLOTS), sbucket.resize (nk * SLOTS), grass.resize (nk * SLOTS * NT); // (grass: by asset, level of detail and tone)
	for (auto &b : bucket) b.clear ();
	for (auto &b : sbucket) b.clear ();
	for (uint32_t g : grassUsed) grass[g].clear ();
	grassUsed.clear ();
	const VECTOR3 C = tmul (Rp, -d0); // (the camera, planet frame)
	for (const Listing &ls : listing) for (const Live &e : ls.live) {
		if (e.farOnly) continue; // (its far instances: drawn by the far set)
		const SCATTERLAYER &L = layers[&ls - listing.data ()];
		VECTOR3 pc = e.centre - C;
		double dc = length (pc);
		if (dc - e.radius > L.range) continue;
		bool inView = scene->SphereInView (mul (Rp, pc), e.radius);
		// (trees: impostors cast into the wide maps beyond the meshes)
		bool shadow = L.kind != SCATTER_GRASS && (dc - e.radius < SHADOW_RANGE || L.kind == SCATTER_TREE);
		if (!inView && !shadow) continue;
		const bool inFar = far.id && e.farIn == far.id;
		for (uint32_t ii = 0; ii < e.n; ii++) {
			const Inst &x = e.inst[ii];
			const Kind &k = kinds[x.kind];
			if (inFar && k.asset->impostor && length (x.pos - far.anchor) > FAR_DIST) continue;
			VECTOR3 px3 = x.pos - C;
			double d = length (px3);
			if (d > L.range) continue;
			// (shrunk away over the last 15% of the range)
			double f = std::min (1.0, (L.range - d) / (0.15 * L.range));
			double px = scene->PixelSize (x.size * f, d);
			if (px < 1.0) continue;
			const bool isGrass = k.kind == SCATTER_GRASS;
			int lod = isGrass ? GrassLod (px / f, k.asset->lods.size()) : Lod (px, k.asset->lods.size());
			if (k.asset->impostor && px < IMPOSTOR_PX) lod = 3;
			int slot = (lod == 3 && k.asset->impostor && px < IMPOSTOR_PX) ? 4 : lod;
			// object -> global frame relative to the camera (rows)
			VECTOR3 rel = mul (Rp, px3);
			Row r;
			float *row = r.v;
			for (int i = 0; i < 3; i++) {
				for (int j = 0; j < 3; j++)
					row[i*4+j] = (float)((Rp.data[i*3] * x.R[j] + Rp.data[i*3+1] * x.R[3+j] + Rp.data[i*3+2] * x.R[6+j]) * (isGrass && j != 1 ? 1.0 : f)); // (grass: lower, not narrower)
				row[i*4+3] = (float)rel.data[i];
			}
			if (isGrass) {
				const uint32_t gi = (uint32_t)((x.kind * SLOTS + slot) * NT + x.tone);
				if (grass[gi].empty ()) grassUsed.push_back (gi);
				grass[gi].push_back (r);
				continue;
			}
			if (inView) bucket[x.kind * SLOTS + slot].push_back (r);
			if (shadow && d < (L.kind == SCATTER_ROCK ? SHADOW_RANGE : SHADOW_RANGE_PLANT)) { // (a level coarser)
				int sl = std::min (lod + 1, (int)k.asset->lods.size());
				sbucket[x.kind * SLOTS + sl].push_back (r);
			} else if (shadow && L.kind == SCATTER_TREE && k.asset->impostor)
				sbucket[x.kind * SLOTS + 4].push_back (r);
			// (and those beside and behind the camera near it: their shade is in view)
			if ((inView || d < RT_NEAR) && d < (L.kind == SCATTER_ROCK ? RT_RANGE : RT_RANGE_PLANT) && L.kind != SCATTER_GRASS) {
				// (rocks: the mesh drawn, rays start on its surface; plants: their solid
				// one: asking a texture at each leaf card on the way took most of a forest's frame)
				const VkMesh *m = k.asset->solid ? k.asset->solid.get() : lod ? k.asset->lods[lod - 1].get() : k.asset->mesh.get();
				Mat4 M;
				for (int i = 0; i < 3; i++) {
					for (int j = 0; j < 3; j++) M.m[j*4+i] = row[i*4+j];
					M.m[12+i] = row[i*4+3];
				}
				M.m[3] = M.m[7] = M.m[11] = 0.0, M.m[15] = 1.0;
				rtInst.push_back ({ m, M, d });
			}
		}
	}

	if (rtInst.size () > RT_MAX) {
		std::nth_element (rtInst.begin (), rtInst.begin () + RT_MAX, rtInst.end (), [](const RTInst &a, const RTInst &b) { return a.dist < b.dist; });
		rtInst.resize (RT_MAX);
	}

	// upload: the batches of this frame
	size_t total = 0;
	for (auto &b : bucket) total += b.size();
	for (auto &b : sbucket) total += b.size();
	std::sort (grassUsed.begin (), grassUsed.end ());
	for (uint32_t g : grassUsed) total += grass[g].size();
	if (!total) return;
	vkc::Context *ctx = scene->Client()->Ctx();
	vkc::Buffer &B = buf[ctx->FrameIndex() % vkc::FRAMES_IN_FLIGHT];
	VkDeviceSize bytes = total * sizeof(Row);
	if (B.size < bytes) {
		if (B.buffer) {
			vkc::Buffer old = B;
			ctx->DeferDestroy ([ctx, old]() mutable { ctx->DestroyBuffer (old); });
		}
		B = ctx->CreateBuffer (std::max<VkDeviceSize> (bytes * 3 / 2, 1 << 20), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
	}
	Row *dst = (Row*)B.mapped;
	uint32_t at = 0; // (instances)
	auto emit = [&](std::vector<std::vector<Row>> &bk, std::vector<Batch> &out) {
		for (size_t o = 0; o < bk.size(); o++) { // (the finest levels first, the nearest: they hide the rest)
			size_t i = o % nk * SLOTS + o / nk;
			if (bk[i].empty()) continue;
			const Kind &k = kinds[i / SLOTS];
			int slot = (int)(i % SLOTS);
			const VkMesh *m = slot == 4 ? k.asset->impostor.get() : slot ? k.asset->lods[slot - 1].get() : k.asset->mesh.get();
			uint32_t n = (uint32_t)bk[i].size();
			memcpy (dst + at, bk[i].data(), n * sizeof(Row));
			out.push_back ({ m, at, n, k.kind, slot == 4, 0.0f, k.tint });
			at += n;
		}
	};
	emit (bucket, batches);
	emit (sbucket, shadowBatches);
	for (uint32_t g : grassUsed) {
		const uint32_t ks = g / (uint32_t)NT, tone = g % (uint32_t)NT;
		const Kind &k = kinds[ks / SLOTS];
		const int slot = (int)(ks % SLOTS);
		uint32_t n = (uint32_t)grass[g].size();
		memcpy (dst + at, grass[g].data(), n * sizeof(Row));
		batches.push_back ({ slot ? k.asset->lods[slot - 1].get() : k.asset->mesh.get(), at, n, k.kind, false, 0.0f, tone ? tones[tone].data () : k.tint });
		at += n;
	}

	// (ORBITER_VK_PROFILE: instances and triangles drawn)
	static const bool profile = getenv ("ORBITER_VK_PROFILE") && atoi (getenv ("ORBITER_VK_PROFILE"));
	if (profile && frame % 240 == 0) {
		uint64_t tri[4] = {}, ninst[4] = {}, stri = 0, nfar = 0;
		for (const Batch &b : batches) {
			uint64_t t = 0;
			for (uint32_t g = 0; g < b.mesh->nGroup(); g++) t += b.mesh->GetGroup (g).nIndex / 3;
			tri[b.kind] += t * b.count, ninst[b.kind] += b.count;
		}
		for (const Batch &b : far.batches) nfar += b.count;
		for (const Batch &b : shadowBatches)
			for (uint32_t g = 0; g < b.mesh->nGroup(); g++) stri += (uint64_t)b.mesh->GetGroup (g).nIndex / 3 * b.count;
		oapiWriteLogV ("VulkanClient: ground scatter: %zu cells; drawn rocks %llu (%.2fM triangles), grass %llu (%.2fM), shrubs %llu (%.2fM), trees %llu (%.2fM); shadows %.2fM; ray traced %zu; far set %llu",
			cells.size(), (unsigned long long)ninst[0], tri[0] * 1e-6, (unsigned long long)ninst[1], tri[1] * 1e-6,
			(unsigned long long)ninst[2], tri[2] * 1e-6, (unsigned long long)ninst[3], tri[3] * 1e-6, stri * 1e-6, rtInst.size(),
			(unsigned long long)nfar);
	}
}

void Field::Render (RenderPass pass)
{
	if (!active || pass == RenderPass::Transparent || scene->InProbe ()) return;
	vkc::Context *ctx = scene->Client()->Ctx();
	const vkc::Buffer &B = buf[ctx->FrameIndex() % vkc::FRAMES_IN_FLIGHT];
	for (const Batch &b : batches)
		scene->DrawMeshInstanced (b.mesh, B.buffer, (VkDeviceSize)b.first * Scene::INSTANCE_STRIDE, b.count, pass, nullptr, b.impostor, 0.0f, b.tint);
	// the far set: transforms in the planet frame relative to its anchor
	if (far.id && !far.batches.empty()) {
		MATRIX3 Rp;
		oapiGetRotationMatrix (hPlanet, &Rp);
		VECTOR3 gp;
		oapiGetGlobalPos (hPlanet, &gp);
		Mat4 fv = scene->View () * Mat4::FromRotTrans (Rp, gp + mul (Rp, far.anchor) - scene->CameraPos ());
		for (const Batch &b : far.batches)
			scene->DrawMeshInstanced (b.mesh, far.buf.buffer, (VkDeviceSize)b.first * Scene::INSTANCE_STRIDE, b.count, pass, &fv, true, b.range, b.tint);
		if (pass == RenderPass::Depth && far.rtProxy) scene->AddMeshRT (far.rtProxy.get(), fv, true);
	}
	if (pass == RenderPass::Depth)
		for (const RTInst &r : rtInst) scene->AddMeshRT (r.mesh, scene->View () * r.M); // (the view of this pass)
}

void Field::MakeFar (FarJob &job)
{
	// (the nearest first: they hide the rest)
	for (FarJob::Src &c : job.cells) c.d = length (c.centre - job.anchor);
	std::sort (job.cells.begin(), job.cells.end(), [](const FarJob::Src &a, const FarJob::Src &b) { return a.d != b.d ? a.d < b.d : a.key < b.key; });
	const std::vector<Kind> &kinds = job.kinds;
	job.bucket.assign (kinds.size(), {});
	job.range.assign (kinds.size(), 0.0f);
	for (const FarJob::Src &c : job.cells) {
		const SCATTERLAYER &L = job.layers[c.layer];
		if (c.d + c.radius < (job.rt ? RT_PROXY_MIN : FAR_DIST)) continue; // (nothing for the far set)
		for (size_t n = 0; n < c.n; n++) {
			const Inst &x = c.inst[n];
			VECTOR3 rel = x.pos - job.anchor;
			double d = length (rel);
			if (job.rt && d > RT_PROXY_MIN && d < RT_PROXY_MAX) {
				// (a stand-in for the crown: a double cone, six-sided, 12 triangles)
				const Asset *a = kinds[x.kind].asset;
				if (job.parts.empty() || job.vtx.size() - job.parts.back().vertexOffset + 8 > 65535)
					job.parts.push_back ({ (uint32_t)job.idx.size(), 0, (int32_t)job.vtx.size() });
				VkMesh::Range &pt = job.parts.back();
				uint16_t b = (uint16_t)(job.vtx.size() - pt.vertexOffset);
				double lo = a->crownLo, hi = a->crownHi, mid = lo + 0.4 * (hi - lo), r = 0.7 * a->crownR;
				auto put = [&](double ox, double oy, double oz, double nx, double ny, double nz) {
					NTVERTEX v{};
					for (int i = 0; i < 3; i++) {
						(&v.x)[i] = (float)(x.R[i*3] * ox + x.R[i*3+1] * oy + x.R[i*3+2] * oz + rel.data[i]);
						(&v.nx)[i] = (float)(x.R[i*3] * nx + x.R[i*3+1] * ny + x.R[i*3+2] * nz);
					}
					job.vtx.push_back (v);
				};
				put (0, hi, 0, 0, 1, 0);
				put (0, lo, 0, 0, -1, 0);
				for (int k = 0; k < 6; k++) {
					double ang = k * PI2 / 6.0;
					put (r * cos (ang), mid, r * sin (ang), cos (ang), 0, sin (ang));
				}
				for (int k = 0; k < 6; k++) {
					uint16_t r0 = b + 2 + k, r1 = b + 2 + (k + 1) % 6;
					// (front faces outward as ray tracing sees them: shadow rays cull back faces)
					job.idx.insert (job.idx.end(), { b, r1, r0, (uint16_t)(b + 1), r0, r1 });
				}
				pt.nIndex = (uint32_t)job.idx.size() - pt.firstIndex;
			}
			if (d <= FAR_DIST) continue;
			// (thinned out with distance: kept by a hash of the instance)
			double keep = std::min (1.0, FAR_THIN / d);
			uint64_t h = (c.key + n * 0x9e3779b97f4a7c15ull) * 0xbf58476d1ce4e5b9ull;
			if ((double)(h >> 40) / (double)(1ull << 24) >= keep) continue;
			float wide = (float)(1.0 / std::sqrt (keep));
			Row r;
			for (int i = 0; i < 3; i++) {
				for (int j = 0; j < 3; j++) r.v[i*4+j] = x.R[i*3+j] * (j == 1 ? 1.0f : wide);
				r.v[i*4+3] = (float)rel.data[i];
			}
			job.bucket[x.kind].push_back (r);
			job.range[x.kind] = (float)L.range;
		}
	}
	if (job.idx.size() & 1) job.idx.push_back (0); // (whole 32-bit words: the shaders read pairs of indices)
}

void Field::CopyFar (FarJob &job)
{
	Row *dst = (Row*)job.buf.mapped;
	for (auto &b : job.bucket) {
		if (b.empty()) continue;
		memcpy (dst, b.data(), b.size() * sizeof(Row));
		dst += b.size();
	}
	if (job.vtxUp.mapped) memcpy (job.vtxUp.mapped, job.vtx.data(), job.vtx.size() * sizeof(NTVERTEX));
	if (job.idxUp.mapped) memcpy (job.idxUp.mapped, job.idx.data(), job.idx.size() * sizeof(uint16_t));
}

void Field::BuildFar (const VECTOR3 &P)
{
	vkc::Context *ctx = scene->Client()->Ctx();
	auto run = [this] (void (*fn) (FarJob &)) {
		fb.done = std::async (std::launch::async, [fn, job = fb.job] {
#ifdef __linux__
			setpriority (PRIO_PROCESS, (id_t)syscall (SYS_gettid), PRIO_NICE);
#endif
			fn (*job);
		});
	};
	// start: the camera has moved from the anchor, or candidate cells have
	// come that the far set does not have
	if (!fb.job) {
		size_t fresh = 0;
		for (const Listing &ls : listing)
			for (const Live &e : ls.live)
				if (e.allImp && (!far.id || e.farIn != far.id)) fresh++;
		bool moved = !far.id || farStale || length (P - far.anchor) > FAR_MOVE; // (farStale: cells of it changed)
		if ((!fresh && !farStale) || (!moved && (fresh < FAR_NEWCELLS || frame - farFrame < FAR_MIN_FRAMES))) return;
		farFrame = frame;
		farStale = false;
		fb.id = std::max (far.id, fb.id) + 1;
		fb.job = std::make_shared<FarJob> ();
		fb.job->anchor = P;
		fb.job->rt = ctx->rayTracing;
		fb.job->kinds = kinds, fb.job->layers = layers;
		for (size_t l = 0; l < listing.size(); l++)
			for (Live &e : listing[l].live)
				if (e.allImp) {
					e.farPending = fb.id;
					fb.job->cells.push_back ({ e.key, e.inst, e.n, e.centre, e.radius, 0.0, (int)l });
				}
		run (MakeFar);
		// (in lockstep - fixed steps, for comparisons - and in the loading's hold: at once)
		if (!scene->warmingUp && !fixedFrames) return;
	}
	const bool wait = scene->warmingUp || fixedFrames;
	if (!wait && fb.done.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return;
	fb.done.get ();
	FarJob &job = *fb.job;
	if (!job.made) {
		// the buffers, filled on the thread
		job.made = true;
		size_t total = 0;
		for (auto &b : job.bucket) total += b.size();
		if (total) job.buf = ctx->CreateBuffer (total * sizeof(Row), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
		if (!job.vtx.empty()) {
			job.vtxUp = ctx->CreateBuffer (job.vtx.size() * sizeof(NTVERTEX), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
			job.idxUp = ctx->CreateBuffer (job.idx.size() * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
		}
		run (CopyFar);
		if (!wait) return;
		fb.done.get ();
	}
	// done: the new set replaces the old one
	Far nf;
	nf.id = fb.id;
	nf.anchor = job.anchor;
	nf.buf = job.buf;
	uint32_t at = 0;
	for (size_t k = 0; k < job.bucket.size(); k++) {
		uint32_t n = (uint32_t)job.bucket[k].size();
		if (!n) continue;
		nf.batches.push_back ({ kinds[k].asset->impostor.get(), at, n, kinds[k].kind, true, job.range[k], kinds[k].tint });
		at += n;
	}
	if (far.buf.buffer) {
		vkc::Buffer old = far.buf;
		ctx->DeferDestroy ([ctx, old]() mutable { ctx->DestroyBuffer (old); });
	}
	{
		static const bool profile = getenv ("ORBITER_VK_PROFILE") && atoi (getenv ("ORBITER_VK_PROFILE"));
		if (profile) oapiWriteLogV ("VulkanClient: ground scatter far set %u: %u instances, ray tracing stand-ins %zu triangles in %zu parts", fb.id, at, job.idx.size() / 3, job.parts.size());
	}
	if (!job.vtx.empty()) {
		MATERIAL m{ {1, 1, 1, 1}, {1, 1, 1, 1}, {0, 0, 0, 1}, {0, 0, 0, 1}, 0.0f };
		m.diffuse = { 0.05f, 0.08f, 0.03f, 1.0f };
		nf.rtProxy = std::make_unique<VkMesh> (ctx, scene->Client()->TexMgr(), std::move (job.vtx), std::move (job.idx), job.parts, m, job.vtxUp, job.idxUp);
	}
	far = std::move (nf);
	for (Listing &ls : listing)
		for (Live &e : ls.live) {
			if (e.farPending == far.id) e.farIn = far.id;
			e.farOnly = e.allImp && e.farIn == far.id && length (e.centre - far.anchor) - e.radius > FAR_DIST;
		}
	fb.job.reset ();
	gone.clear ();
}

void Field::RenderShadow (ShadowMap &sm)
{
	if (!active || length (sm.Centre() - origin) > sm.Radius() + maxRange) return;
	vkc::Context *ctx = scene->Client()->Ctx();
	const vkc::Buffer &B = buf[ctx->FrameIndex() % vkc::FRAMES_IN_FLIGHT];
	const MATRIX3 I = _M(1,0,0, 0,1,0, 0,0,1);
	for (const Batch &b : shadowBatches)
		sm.DrawMeshInstanced (b.mesh, B.buffer, (VkDeviceSize)b.first * Scene::INSTANCE_STRIDE, b.count, I, origin, b.impostor);
	// the far set: into the wide maps only (it begins FAR_DIST away)
	if (far.id && sm.Radius() > FAR_DIST) {
		MATRIX3 Rp;
		oapiGetRotationMatrix (hPlanet, &Rp);
		VECTOR3 gp;
		oapiGetGlobalPos (hPlanet, &gp);
		for (const Batch &b : far.batches)
			sm.DrawMeshInstanced (b.mesh, far.buf.buffer, (VkDeviceSize)b.first * Scene::INSTANCE_STRIDE, b.count, Rp, gp + mul (Rp, far.anchor), true);
	}
}

} // namespace vkscatter
