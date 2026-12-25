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
#include <map>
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
	const double FAR_BUDGET = 0.0015;  // [s] building the far set per frame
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

Field::Field (Scene *s, OBJHANDLE hp): scene (s), hPlanet (hp)
{
	R = oapiGetSize (hPlanet);
	int na = oapiScatterAssetCount (hPlanet);
	if (!na) return;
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
	lib->Generate (name, style, plants, !rocks);
	// (the rocks the core lists, from any set)
	for (int i = 0; i < na; i++)
		if (ca[i].kind == SCATTER_ROCK) lib->LoadRock (ca[i].name, ca[i].radius, ca[i].height);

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
	active = drawn > 0 && nl > 0;
	oapiWriteLogV ("VulkanClient: ground scatter of %s: %d of %d assets, %d layers", name, drawn, na, nl);
}

Field::~Field ()
{
	if (jobs) { // (cells being made: dropped, those running waited for)
		std::unique_lock<std::mutex> jl (jobs->m);
		jobs->cancelled = true;
		jobs->cv.wait (jl, [this] { return jobs->running == 0 && jobs->queued == 0; });
	}
	vkc::Context *ctx = scene->Client()->Ctx();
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
	c.inst.clear();
	c.allImp = true;
	c.farBuild = c.farPending = 0;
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

void Field::Prepare ()
{
	batches.clear(); shadowBatches.clear(); rtInst.clear();
	if (!active) return;
	frame++;
	VECTOR3 cam = scene->CameraPos (), P;
	oapiGlobalToLocal (hPlanet, &cam, &P);
	double alt = length (P) - R;
	auto clear = [this] () {
		cells.clear(), pending.clear();
		for (Pending &m : inflight) m.stale = true; // (still read in turn when made, and dropped)
		inflightKeys.clear ();
		for (Listing &ls : listing) ls = Listing();
	};
	if (alt > maxRange + 10e3) { // (far above: nothing to draw; cells kept a while)
		if (!cells.empty() && alt > maxRange + 100e3) clear ();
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
			for (uint64_t k : drop) {
				auto it = cells.find (k);
				if (it == cells.end ()) continue;
				if (far.id && (it->second.farBuild == far.id || it->second.farPending == fb.id)) farStale = true; // (its objects in the far set)
				cells.erase (it);
				nd++;
			}
			for (Pending &p : inflight) // (made before the change: dropped when made, read again)
				if (!p.stale && drop.count (p.key)) p.stale = true, inflightKeys.erase (p.key);
			for (Listing &ls : listing) ls.valid = false; // (listed again: the cells to read, the live ones)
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
	listing.resize (layers.size());
	bool relisted = false;
	std::vector<int> cl;
	for (int l = 0; l < (int)layers.size(); l++) {
		Listing &ls = listing[l];
		double margin = layers[l].cell;
		if (ls.valid && length (P - ls.P) <= margin) continue;
		int n = oapiScatterCells (hPlanet, l, P, layers[l].range + margin, nullptr, 0);
		cl.resize (2 * n);
		oapiScatterCells (hPlanet, l, P, layers[l].range + margin, cl.data(), n);
		std::vector<uint64_t> keys (n);
		for (int i = 0; i < n; i++) {
			keys[i] = Key (l, cl[2*i], cl[2*i+1]);
			auto it = cells.find (keys[i]);
			if (it != cells.end()) it->second.used = frame;
		}
		for (uint64_t k : ls.keys) { // (those no longer listed)
			auto it = cells.find (k);
			if (it != cells.end() && it->second.used != frame) cells.erase (it);
		}
		ls.keys = std::move (keys);
		ls.P = P;
		ls.valid = true;
		ls.live.clear ();
		for (uint64_t k : ls.keys) {
			auto it = cells.find (k);
			if (it != cells.end() && !it->second.inst.empty()) ls.live.push_back ({ k, &it->second });
		}
		relisted = true;
	}
	if (relisted) {
		// (cells being made that left the lists: dropped when made)
		if (!inflight.empty ()) {
			std::unordered_set<uint64_t> listed;
			for (const Listing &ls : listing) listed.insert (ls.keys.begin (), ls.keys.end ());
			for (Pending &m : inflight)
				if (!m.stale && !listed.count (m.key)) m.stale = true, inflightKeys.erase (m.key);
		}
		// (the cells to read: nearest first, any layer; taken from the back)
		pending.clear();
		for (int l = 0; l < (int)layers.size(); l++)
			for (uint64_t k : listing[l].keys)
				if (!cells.count (k) && !inflightKeys.count (k)) {
					int row = (int)((k >> 28) & 0xfffffff), col = (int)(k & 0xfffffff);
					pending.push_back ({ k, l, row, col, length (CellCentre (l, row, col) - P) });
				}
		std::sort (pending.begin(), pending.end(), [](const Pending &a, const Pending &b) { return a.d > b.d; });
	}
	// the cells to read: made by the core on the prefetch threads, nearest
	// first, then read here in that order as they are done (at once: made
	// already). While none are there yet, up to 50 ms waiting for them
	auto t0 = std::chrono::steady_clock::now();
	// (while empty, and in the loading's hold: up to 50 ms, waiting for them)
	const bool first = cells.empty() || scene->warmingUp;
	double budget = first ? 0.05 : FETCH_BUDGET;
	if (!jobs) jobs = std::make_shared<PrefetchJobs> ();
	auto send = [&] () {
		while (!pending.empty() && inflight.size() < MAX_INFLIGHT) {
			Pending m = pending.back();
			pending.pop_back();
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
			c.used = frame;
			if (!c.inst.empty()) listing[m.layer].live.push_back ({ m.key, &c });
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
	std::vector<std::vector<float>> bucket (nk * SLOTS), sbucket (nk * SLOTS);
	std::map<uint32_t, std::vector<float>> grass; // (by asset, level of detail and tone)
	for (const Listing &ls : listing) for (const auto &kv : ls.live) {
		Cell &c = *kv.second;
		const SCATTERLAYER &L = layers[c.layer];
		bool inFar = far.id && c.farBuild == far.id; // (its far instances: drawn by the far set)
		if (inFar && c.allImp && length (c.centre - far.anchor) - c.radius > FAR_DIST) continue;
		VECTOR3 rc = mul (Rp, c.centre) + d0;
		double dc = length (rc);
		if (dc - c.radius > L.range) continue;
		bool inView = scene->SphereInView (rc, c.radius);
		// (trees: impostors cast into the wide maps beyond the meshes)
		bool shadow = L.kind != SCATTER_GRASS && (dc - c.radius < SHADOW_RANGE || L.kind == SCATTER_TREE);
		if (!inView && !shadow) continue;
		for (const Inst &x : c.inst) {
			const Kind &k = kinds[x.kind];
			if (inFar && k.asset->impostor && length (x.pos - far.anchor) > FAR_DIST) continue;
			VECTOR3 rel = mul (Rp, x.pos) + d0;
			double d = length (rel);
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
			float row[12];
			for (int i = 0; i < 3; i++) {
				for (int j = 0; j < 3; j++)
					row[i*4+j] = (float)((Rp.data[i*3] * x.R[j] + Rp.data[i*3+1] * x.R[3+j] + Rp.data[i*3+2] * x.R[6+j]) * (isGrass && j != 1 ? 1.0 : f)); // (grass: lower, not narrower)
				row[i*4+3] = (float)rel.data[i];
			}
			if (isGrass) {
				std::vector<float> &g = grass[(uint32_t)x.kind << 16 | (uint32_t)slot << 8 | x.tone];
				g.insert (g.end (), row, row + 12);
				continue;
			}
			if (inView) bucket[x.kind * SLOTS + slot].insert (bucket[x.kind * SLOTS + slot].end(), row, row + 12);
			if (shadow && d < (L.kind == SCATTER_ROCK ? SHADOW_RANGE : SHADOW_RANGE_PLANT)) { // (a level coarser)
				int sl = std::min (lod + 1, (int)k.asset->lods.size());
				sbucket[x.kind * SLOTS + sl].insert (sbucket[x.kind * SLOTS + sl].end(), row, row + 12);
			} else if (shadow && L.kind == SCATTER_TREE && k.asset->impostor)
				sbucket[x.kind * SLOTS + 4].insert (sbucket[x.kind * SLOTS + 4].end(), row, row + 12);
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
	for (auto &b : grass) total += b.second.size();
	if (!total) return;
	vkc::Context *ctx = scene->Client()->Ctx();
	vkc::Buffer &B = buf[ctx->FrameIndex() % vkc::FRAMES_IN_FLIGHT];
	VkDeviceSize bytes = total * sizeof(float);
	if (B.size < bytes) {
		if (B.buffer) {
			vkc::Buffer old = B;
			ctx->DeferDestroy ([ctx, old]() mutable { ctx->DestroyBuffer (old); });
		}
		B = ctx->CreateBuffer (std::max<VkDeviceSize> (bytes * 3 / 2, 1 << 20), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
	}
	float *dst = (float*)B.mapped;
	uint32_t at = 0; // (instances)
	auto emit = [&](std::vector<std::vector<float>> &bk, std::vector<Batch> &out) {
		for (size_t o = 0; o < bk.size(); o++) { // (the finest levels first, the nearest: they hide the rest)
			size_t i = o % nk * SLOTS + o / nk;
			if (bk[i].empty()) continue;
			const Kind &k = kinds[i / SLOTS];
			int slot = (int)(i % SLOTS);
			const VkMesh *m = slot == 4 ? k.asset->impostor.get() : slot ? k.asset->lods[slot - 1].get() : k.asset->mesh.get();
			uint32_t n = (uint32_t)(bk[i].size() / 12);
			memcpy (dst + (size_t)at * 12, bk[i].data(), bk[i].size() * sizeof(float));
			out.push_back ({ m, at, n, k.kind, slot == 4, 0.0f, k.tint });
			at += n;
		}
	};
	emit (bucket, batches);
	emit (sbucket, shadowBatches);
	for (auto &g : grass) {
		const Kind &k = kinds[g.first >> 16];
		int slot = (g.first >> 8) & 255, tone = g.first & 255;
		uint32_t n = (uint32_t)(g.second.size() / 12);
		memcpy (dst + (size_t)at * 12, g.second.data(), g.second.size() * sizeof(float));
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

void Field::BuildFar (const VECTOR3 &P)
{
	// start: the camera has moved from the anchor, or candidate cells have
	// come that the far set does not have
	if (!fb.active) {
		size_t fresh = 0;
		for (const Listing &ls : listing)
			for (const auto &kv : ls.live)
				if (kv.second->allImp && (!far.id || kv.second->farBuild != far.id)) fresh++;
		bool moved = !far.id || farStale || length (P - far.anchor) > FAR_MOVE; // (farStale: cells of it changed)
		if ((!fresh && !farStale) || (!moved && (fresh < FAR_NEWCELLS || frame - farFrame < FAR_MIN_FRAMES))) return;
		farFrame = frame;
		farStale = false;
		fb.active = true;
		fb.id = std::max (far.id, fb.id) + 1;
		fb.anchor = P;
		fb.keys.clear();
		for (const Listing &ls : listing)
			for (const auto &kv : ls.live)
				if (kv.second->allImp) fb.keys.push_back (kv.first);
		// (the nearest first: they hide the rest)
		std::vector<std::pair<double, uint64_t>> by;
		for (uint64_t k : fb.keys) by.push_back ({ length (cells.at (k).centre - P), k });
		std::sort (by.begin(), by.end());
		for (size_t k = 0; k < by.size(); k++) fb.keys[k] = by[k].second;
		fb.next = 0;
		fb.bucket.assign (kinds.size(), {});
		fb.range.assign (kinds.size(), 0.0f);
		fb.proxy.clear();
	}
	// continue: the far instances of some cells
	auto t0 = std::chrono::steady_clock::now();
	while (fb.next < fb.keys.size()) {
		auto it = cells.find (fb.keys[fb.next++]);
		if (it == cells.end()) continue;
		Cell &c = it->second;
		const SCATTERLAYER &L = layers[c.layer];
		c.farPending = fb.id;
		bool rt = scene->Client()->Ctx()->rayTracing;
		if (length (c.centre - fb.anchor) + c.radius < (rt ? RT_PROXY_MIN : FAR_DIST)) continue; // (nothing for the far set)
		for (size_t n = 0; n < c.inst.size(); n++) {
			const Inst &x = c.inst[n];
			VECTOR3 rel = x.pos - fb.anchor;
			double d = length (rel);
			if (rt && d > RT_PROXY_MIN && d < RT_PROXY_MAX) {
				// (a stand-in for the crown: a double cone, six-sided, 12 triangles)
				const Asset *a = kinds[x.kind].asset;
				if (fb.proxy.empty() || fb.proxy.back().vtx.size() + 8 > 65535) {
					fb.proxy.emplace_back ();
					fb.proxy.back().mat.diffuse = { 0.05f, 0.08f, 0.03f, 1.0f };
				}
				VkMesh::Part &pt = fb.proxy.back();
				uint16_t b = (uint16_t)pt.vtx.size();
				double lo = a->crownLo, hi = a->crownHi, mid = lo + 0.4 * (hi - lo), r = 0.7 * a->crownR;
				auto put = [&](double ox, double oy, double oz, double nx, double ny, double nz) {
					NTVERTEX v{};
					for (int i = 0; i < 3; i++) {
						(&v.x)[i] = (float)(x.R[i*3] * ox + x.R[i*3+1] * oy + x.R[i*3+2] * oz + rel.data[i]);
						(&v.nx)[i] = (float)(x.R[i*3] * nx + x.R[i*3+1] * ny + x.R[i*3+2] * nz);
					}
					pt.vtx.push_back (v);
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
					pt.idx.insert (pt.idx.end(), { b, r1, r0, (uint16_t)(b + 1), r0, r1 });
				}
			}
			if (d <= FAR_DIST) continue;
			// (thinned out with distance: kept by a hash of the instance)
			double keep = std::min (1.0, FAR_THIN / d);
			uint64_t h = (it->first + n * 0x9e3779b97f4a7c15ull) * 0xbf58476d1ce4e5b9ull;
			if ((double)(h >> 40) / (double)(1ull << 24) >= keep) continue;
			float wide = (float)(1.0 / std::sqrt (keep));
			float row[12];
			for (int i = 0; i < 3; i++) {
				for (int j = 0; j < 3; j++) row[i*4+j] = x.R[i*3+j] * (j == 1 ? 1.0f : wide);
				row[i*4+3] = (float)rel.data[i];
			}
			fb.bucket[x.kind].insert (fb.bucket[x.kind].end(), row, row + 12);
			fb.range[x.kind] = (float)L.range;
		}
		if (std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() > FAR_BUDGET) return;
	}
	// done: upload, and the new set replaces the old one
	vkc::Context *ctx = scene->Client()->Ctx();
	size_t total = 0;
	for (auto &b : fb.bucket) total += b.size();
	Far nf;
	nf.id = fb.id;
	nf.anchor = fb.anchor;
	if (total) {
		nf.buf = ctx->CreateBuffer (total * sizeof(float), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
		float *dst = (float*)nf.buf.mapped;
		uint32_t at = 0;
		for (size_t k = 0; k < fb.bucket.size(); k++) {
			if (fb.bucket[k].empty()) continue;
			uint32_t n = (uint32_t)(fb.bucket[k].size() / 12);
			memcpy (dst + (size_t)at * 12, fb.bucket[k].data(), fb.bucket[k].size() * sizeof(float));
			nf.batches.push_back ({ kinds[k].asset->impostor.get(), at, n, kinds[k].kind, true, fb.range[k], kinds[k].tint });
			at += n;
		}
	}
	if (far.buf.buffer) {
		vkc::Buffer old = far.buf;
		ctx->DeferDestroy ([ctx, old]() mutable { ctx->DestroyBuffer (old); });
	}
	if (!fb.proxy.empty()) nf.rtProxy = std::make_unique<VkMesh> (ctx, scene->Client()->TexMgr(), fb.proxy);
	{
		static const bool profile = getenv ("ORBITER_VK_PROFILE") && atoi (getenv ("ORBITER_VK_PROFILE"));
		size_t ntri = 0;
		for (auto &p : fb.proxy) ntri += p.idx.size() / 3;
		if (profile) oapiWriteLogV ("VulkanClient: ground scatter far set %u: %zu cells, ray tracing stand-ins %zu triangles in %zu parts", fb.id, fb.keys.size(), ntri, fb.proxy.size());
	}
	fb.proxy.clear();
	far = std::move (nf);
	for (auto &kv : cells)
		if (kv.second.farPending == far.id) kv.second.farBuild = far.id;
	fb.active = false;
	fb.bucket.clear();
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
