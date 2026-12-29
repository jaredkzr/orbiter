// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "CityField.h"
#include "CityKerbs.h"
#include <unordered_set>
#include "Shadows.h"
#include "VulkanClient.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace vkcity {

namespace {

	// tiers: cells this near are read with the buildings this tall (from the
	// second: simpler shapes)
	struct Tier { double minHeight, range; };
	const Tier TIERS[] = { { 0.0, 2500.0 }, { 0.0, 5500.0 }, { 10.0, 9000.0 }, { 35.0, 25000.0 } };
	const int NTIER = 4;
	const double NEAR_RANGE = 3500.0;   // [m] the first set after an arrival: only so far, the whole one follows
	const unsigned WORKERS = std::clamp (std::thread::hardware_concurrency () / 3, 4u, 8u); // threads making cells in the core
	const double MOVE = 300.0;          // [m] new set when the camera has moved this far from the anchor
	const double SHADOW_RANGE = 1500.0; // [m] buildings casting into the shadow maps
	const double RT_RANGE = 800.0;      // [m] buildings in the ray tracing scene
	const size_t RT_MAX = 3000;
	// [s] reading cells per frame: while a set is drawn, none is, in the
	// loading (the field's first set, or after all changed)
	const double BUDGET = 0.0007, BUDGET_NONE = 0.008, BUDGET_FIRST = 0.1;
	// the set's groups, drawn if in view: rings about the anchor [m], each of so many sectors
	const double RING[] = { 700.0, 2500.0, 5500.0, 9000.0, 1e30 };
	const int SECTORS[] = { 1, 8, 12, 12, 12 };
	// the hand-off to the night light texture by the camera's altitude above
	// the ground [m] (CityGround in tile_main.glsl and building.vert have the
	// same numbers: keep them in sync): the procedural city (roof carpet,
	// streets, lamps and their light, the buildings under 35 m) fades out
	// over FADE_LO to FADE_HI, the tall ones (the 25 km tier) by TALL_HI; no
	// new set is started above BUILD_MAX_ALT and everything is released
	// above RELEASE_ALT (rebuilt on the way down)
	const double FADE_LO = 3000.0, FADE_HI = 6000.0, TALL_HI = 8000.0;
	const double BUILD_MAX_ALT = 8500.0, RELEASE_ALT = 10000.0;
	const double FAR_BUILD = 16000.0, FAR_RELEASE = 18000.0; // (with the far buildings, CityFar)
	// the road map: two levels of ROAD_N x ROAD_N texels, ROAD_FINE and
	// ROAD_COARSE m wide. The fine one, the streets' geometry (tilecity.glsl
	// CityStreets has the same numbers): r the distance into the asphalt from
	// its edge, -4 to 12 m; g the distance along the street from the edge of
	// the nearest junction, 0 to 32 m; b half the street's width (0 to 16 m
	// in the lower half of the range, avenues in the upper); a the distance
	// along the street, up and down with a period of 12 m
	const int ROAD_N = 2048;
	const double ROAD_FINE = 2048.0, ROAD_COARSE = 12288.0;
	// and the far map: FAR_N x FAR_N texels, ROAD_FAR m wide, the share of
	// the ground built up (from the streets' density): the roof carpet beyond
	// the small buildings (tile_main.glsl CityGround)
	const int FAR_N = 1024;
	const double MAP_STEP = 480.0; // [m] the maps' centre moves by (whole texels; tilecity.glsl CITY_STEP)
	const double ROAD_FAR = 24576.0;
	const double ROAD_RANGE = 0.71 * ROAD_FAR + 600.0; // [m] cells whose streets go into the maps
	// ... with the far buildings (CityFar): beyond these ranges each is one of those
	const double NO_BUILDINGS = 1e9; // (only the streets, for the maps)
	const Tier FAR_TIERS[] = { { 0.0, 2500.0 }, { 0.0, 3700.0 }, { 10.0, 6400.0 }, { NO_BUILDINGS, ROAD_RANGE } };
	const float FAR_LOW = 2900.0f, FAR_HIGH = 5700.0f; // [m] (the farthest drawn in full: cityreach.glsl)
	const double LAMP_SEG_RANGE = 0.71 * ROAD_COARSE + 600.0; // [m] streets with lamps (to the coarse level's edge)
	// street lamps: spacing along avenues (both sides) and streets
	// (alternate sides) [m], the radius of their pool of light [m], the range
	// they are drawn to (fading out from LAMP_FADE) [m], their glows' size
	// [m] and brightness
	const double LAMP_AVENUE = 30.0, LAMP_STREET = 36.0, LAMP_POOL = 32.0;
	// a mapped city outside America: a lamp's light against the full one's
	// (LAMP_LUX, tilecity.glsl) on main and side streets and car parks, the
	// limit of their sum [lx], and how far a side street's reaches [m] (its
	// houses stand in the way: the courts behind are not lit by it)
	const double LAMP_LUX = 28.6, LAMP_MAIN = 0.40, LAMP_SIDE = 0.26, LAMP_LOT = 0.16, LAMP_SUM = 6.0, LAMP_POOL_SIDE = 28.0; // (some 4 lx on the mean of a main street, 2 of a side street; at 11 its pavement and the fronts were near white)
	const float LED_MAIN = 0.35f, LED_SIDE = 0.10f; // (its streets all warm, the main ones less orange: one colour along a street)
	const double POST_RANGE = 700.0; // [m] lamps with posts
	const double PROP_SHADOW = 260.0, PROP_CELLS = 1700.0; // [m] the dressing (cars, fences) casting shadows; the cells it is read from
	const double WALK_AVENUE = 4.0, WALK_STREET = 2.5; // [m] the pavements (tilecity.glsl too)
	const float LAMP_FADE = 5000.0f, LAMP_RANGE = 8000.0f, LAMP_SIZE = 0.45f, LAMP_GLOW = 8.0f;

	inline double Smooth (double a, double b, double x)
	{
		double t = std::clamp ((x - a) / (b - a), 0.0, 1.0);
		return t * t * (3.0 - 2.0 * t);
	}
	inline uint32_t Mix32 (uint32_t h) { h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; h *= 0x85ebca6bu; return h ^ (h >> 13); }
	/// smooth value noise, 0 to 1 (lattice spacing 1)
	double Noise (const VECTOR3 &p)
	{
		int c[3];
		double f[3], v = 0.0;
		for (int i = 0; i < 3; i++) {
			double fl = floor (p.data[i]);
			c[i] = (int)fl, f[i] = p.data[i] - fl, f[i] = f[i] * f[i] * (3.0 - 2.0 * f[i]);
		}
		for (int k = 0; k < 8; k++) {
			double w = 1.0;
			for (int i = 0; i < 3; i++) w *= (k >> i) & 1 ? f[i] : 1.0 - f[i];
			uint32_t h = (uint32_t)(c[0] + (k & 1)) * 73856093u ^ (uint32_t)(c[1] + ((k >> 1) & 1)) * 19349663u ^ (uint32_t)(c[2] + ((k >> 2) & 1)) * 83492791u;
			v += w * (Mix32 (h) & 0xffffu) / 65535.0;
		}
		return v;
	}

	inline uint64_t Key (int tier, int row, int col)
	{
		return ((uint64_t)tier << 56) | ((uint64_t)(uint32_t)row << 28) | (uint64_t)(uint32_t)col;
	}

	/// a box: x and z -0.5 to 0.5, y 0 to 1 (outward winding)
	std::unique_ptr<VkMesh> MakeBox (vkc::Context *ctx, TextureManager *tm)
	{
		VkMesh::Part p;
		p.mat.diffuse = { 1.0f, 1.0f, 1.0f, 1.0f };
		p.mat.specular = { 0.05f, 0.05f, 0.05f, 1.0f };
		p.pbr.roughness = 0.85f;
		const float n[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
		for (int f = 0; f < 6; f++) {
			// two axes across the face, a x b along its normal
			float a[3] = { 0, 0, 0 }, b[3] = { 0, 0, 0 };
			int ax = n[f][0] != 0.0f ? 0 : n[f][1] != 0.0f ? 1 : 2;
			int ia = (ax + 1) % 3, ib = (ax + 2) % 3;
			float s = n[f][ax];
			a[ia] = 1.0f, b[ib] = 1.0f;
			if (s < 0.0f) std::swap (a, b);
			uint16_t base = (uint16_t)p.vtx.size();
			for (int k = 0; k < 4; k++) {
				float u = (k == 1 || k == 2) ? 0.5f : -0.5f, v = (k >= 2) ? 0.5f : -0.5f;
				float c[3];
				for (int i = 0; i < 3; i++) c[i] = n[f][i] * 0.5f + a[i] * u + b[i] * v;
				NTVERTEX vt{};
				vt.x = c[0], vt.y = c[1] + 0.5f, vt.z = c[2];
				vt.nx = n[f][0], vt.ny = n[f][1], vt.nz = n[f][2];
				vt.tu = u + 0.5f, vt.tv = v + 0.5f;
				p.vtx.push_back (vt);
			}
			// (a x b along n: (0,1,2), (0,2,3) have normal a x b)
			p.idx.insert (p.idx.end(), { base, (uint16_t)(base + 1), (uint16_t)(base + 2), base, (uint16_t)(base + 2), (uint16_t)(base + 3) });
		}
		return std::make_unique<VkMesh> (ctx, tm, std::vector<VkMesh::Part>{ p });
	}

	/// (with ORBITER_VK_PROFILE: the steps of a frame that took over 2 ms)
	struct Step {
		const char *name;
		std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now ();
		explicit Step (const char *n): name (n) {}
		~Step ()
		{
			static const bool on = getenv ("ORBITER_VK_PROFILE") && atoi (getenv ("ORBITER_VK_PROFILE"));
			const double ms = 1e3 * std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count ();
			if (on && ms > 0.5) oapiWriteLogV ("VulkanClient: city step %s: %.1f ms", name, ms);
		}
	};

} // namespace

Field::Field (Scene *s, OBJHANDLE hp): scene (s), hPlanet (hp)
{
	R = oapiGetSize (hPlanet);
	cellSize = oapiCityCellSize (hPlanet);
	if (cellSize <= 0.0) return;
	box = MakeBox (scene->Client()->Ctx(), scene->Client()->TexMgr());
	auto t0 = std::chrono::steady_clock::now();
	kit = std::make_unique<Kit> (*scene->BaseKit ());
	kit->SetStyles (hPlanet);
	if (FarField::Wanted ()) far = std::make_unique<FarField> (scene, hPlanet, kit.get ());
	active = true;
	char name[64];
	oapiGetObjectName (hPlanet, name, 64);
	oapiWriteLogV ("VulkanClient: cities of %s (kit made in %.0f ms)", name,
		std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() * 1e3);
}

Field::~Field ()
{
	far.reset ();
	scene->SetCityAltitude (0.0f), scene->SetCityNear (0.0f, 0.0f);
	vkc::Context *ctx = scene->Client()->Ctx();
	Cancel ();
	for (auto &w : oldWork) for (auto &t : w->threads) t.wait ();
	if (roadJob.valid()) roadJob.wait ();
	DropUpload ();
	DropStage ();
	VkTexture *const none[5] = {};
	scene->SetCityMap (none, nullptr, _V(0, 0, 0), _V(1, 0, 0), _V(0, 1, 0), 1.0, 1.0, 1.0);
	TextureManager *tm = scene->Client()->TexMgr();
	for (auto *tt : { roadTex, roadNew })
		for (int i = 0; i < 5; i++)
			if (VkTexture *t = tt[i]) ctx->DeferDestroy ([tm, t]() { tm->Release (t); });
	if (set.buf.buffer) {
		vkc::Buffer bb = set.buf;
		ctx->DeferDestroy ([ctx, bb]() mutable { ctx->DestroyBuffer (bb); });
	}
	if (lampBuf.buffer) {
		vkc::Buffer lb = lampBuf;
		ctx->DeferDestroy ([ctx, lb]() mutable { ctx->DestroyBuffer (lb); });
	}
}

VECTOR3 Field::CellCentre (int row, int col) const
{
	// (the core's grid, Cities.h)
	int nr = std::max (1, (int)(PI * R / cellSize));
	double lat = -PI05 + (row + 0.5) * PI / nr;
	int nc = std::max (1, (int)(PI2 * R * cos (lat) / cellSize));
	double lng = -PI + (col + 0.5) * PI2 / nc;
	return _V(cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng)) * R;
}

void Field::Fetch (uint64_t key, Cell &c)
{
	int tier = (int)(key >> 56), row = (int)((key >> 28) & 0xfffffff), col = (int)(key & 0xfffffff);
	c.tier = tier;
	double minH = (far ? FAR_TIERS : TIERS)[tier].minHeight;
	c.inst.clear();
	if (minH >= NO_BUILDINGS) return;
	int n = oapiCityCell (hPlanet, row, col, minH, nullptr, 0);
	std::vector<CITYBUILDING> in (n);
	if (n) oapiCityCell (hPlanet, row, col, minH, in.data(), n);
	c.inst.clear();
	c.inst.reserve (n);
	for (const CITYBUILDING &b : in) {
		Inst x;
		x.pos = b.pos;
		x.shape = (uint8_t)kit->Make (b, x.bi, tier > 0);
		c.inst.push_back (x);
	}
}

void Field::Prepare ()
{
	rtThis.clear();
	if (!active) return;
	frame++;
	VECTOR3 cam = scene->CameraPos (), P;
	oapiGlobalToLocal (hPlanet, &cam, &P);
	origin = cam;
	const bool jumped = length (P - lastP) > 20e3; // (as the scatter: not in the frame that makes a ship)
	lastP = P;
	if (jumped && scene->madeOne && !scene->MakeNow ()) return;
	// (ORBITER_VK_CITY_HANDOFF=0: A/B against the pre-hand-off cities)
	static const bool handoff = !getenv ("ORBITER_VK_CITY_HANDOFF") || atoi (getenv ("ORBITER_VK_CITY_HANDOFF"));
	double rP = length (P);
	double alt = rP - R;
	if (alt < RELEASE_ALT + 12e3) alt -= oapiSurfaceElevation (hPlanet, atan2 (P.z, P.x), asin (std::clamp (P.y / std::max (rP, 1.0), -1.0, 1.0))); // (not from space: it would wait for a city's map)
	if (!handoff) {
		scene->SetCityAltitude (0.0f);
		camAlt = 0.0;
		alt = rP - R;
		if (alt > TIERS[NTIER - 1].range) return; // (far above: the set kept a while)
	} else {
		scene->SetCityAltitude ((float)alt); // (the shaders' hand-off to the night light texture)
		camAlt = alt;
		if (far) {
			// how far the set goes about the camera now: beyond, the far ones
			VECTOR3 look;
			MATRIX3 Rp;
			oapiCameraGlobalDir (&look);
			oapiGetRotationMatrix (hPlanet, &Rp);
			far->Hold (alt <= FAR_BUILD && (!set.id || length (P - set.anchor) > NEAR_RANGE || (build.active && !build.whole))); // (after a jump: the near ones first)
			far->Prepare (P, alt, tmul (Rp, look));
			static const double k = getenv ("ORBITER_VK_CITY_NEAR") ? atof (getenv ("ORBITER_VK_CITY_NEAR")) : 1.0;
			const double off = set.id ? length (P - set.anchor) + 0.75 * cellSize : 1e30, end = set.whole ? 0.0 : NEAR_RANGE;
			scene->SetCityNear ((float)std::clamp ((end > 0.0 ? end : FAR_TIERS[1].range) - off, 1.0, FAR_LOW * k), (float)std::clamp ((end > 0.0 ? end : FAR_TIERS[2].range) - off, 1.0, FAR_HIGH * k));
		}
		if (alt > (far ? FAR_RELEASE : RELEASE_ALT)) {
			Release ();
			return;
		}
		if (alt > (far ? FAR_BUILD : BUILD_MAX_ALT)) { // (what exists is kept, a running road job finishes; no new set)
			FinishRoads ();
			return;
		}
	}
	unsigned gen = oapiCityGeneration (hPlanet);
	bool changed = false;
	if (gen != generation) {
		// [basebuilder] only the cells within the changed areas read again, the set
		// made again from the others while the old one is drawn (all: the history lost)
		int na = cells.empty () ? -1 : oapiCityChanges (hPlanet, generation, nullptr, nullptr, 0);
		if (na < 0) {
			if (far) far->Clear ();
			Cancel ();
			cells.clear();
			set.id = 0; // (rebuilt at once)
			first = true;
		} else {
			Cancel ();
			std::vector<VECTOR3> ap (na);
			std::vector<double> ar (na);
			if (na) oapiCityChanges (hPlanet, generation, ap.data (), ar.data (), na);
			if (far) far->Changed (ap, ar);
			std::unordered_set<uint64_t> drop; // (row, column)
			std::vector<int> cl;
			for (int a = 0; a < na; a++) {
				int n = oapiCityCells (hPlanet, ap[a], ar[a], nullptr, 0);
				cl.resize (2 * n);
				oapiCityCells (hPlanet, ap[a], ar[a], cl.data (), n);
				for (int i = 0; i < n; i++) drop.insert (((uint64_t)(uint32_t)cl[2*i] << 28) | (uint64_t)(uint32_t)cl[2*i+1]);
			}
			const uint64_t RC = (uint64_t(1) << 56) - 1; // (a key's row and column: any tier)
			size_t m = cells.size (), nd = 0;
			for (auto it = cells.begin (); it != cells.end (); )
				if (drop.count (it->first & RC)) it = cells.erase (it), nd++; else ++it;
			for (uint64_t rk : drop) streets.erase (rk);
			changed = true;
			oapiWriteLogV ("VulkanClient: city refreshed %zu of %zu cells", nd, m);
		}
		generation = gen;
	}

	// a new set: the camera has moved from the anchor (or cells changed)
	if (!build.active && (!set.id || changed || !set.whole || length (P - set.anchor) > MOVE)) Start (P);
	if (build.active) Continue ();
	FinishRoads ();

	// ray tracing: the near buildings of the set
	if (set.id && camAlt < TALL_HI && scene->Client()->Ctx()->rayTracing && !set.rt.empty()) {
		MATRIX3 Rp;
		oapiGetRotationMatrix (hPlanet, &Rp);
		VECTOR3 gp;
		oapiGetGlobalPos (hPlanet, &gp);
		Mat4 toCam = Mat4::FromRotTrans (Rp, gp + mul (Rp, set.anchor) - cam);
		for (size_t i = 0; i + 15 <= set.rt.size() && rtThis.size() < RT_MAX; i += 15) {
			const float *row = &set.rt[i];
			Mat4 L;
			for (int a = 0; a < 3; a++) {
				for (int b = 0; b < 3; b++) L.m[b*4+a] = row[a*4+b];
				L.m[12+a] = row[a*4+3];
			}
			L.m[3] = L.m[7] = L.m[11] = 0.0, L.m[15] = 1.0;
			rtThis.push_back ({ toCam * L, { row[12], row[13], row[14] } });
		}
	}
}

void Field::DropUpload ()
{
	if (lampCopy.valid ()) lampCopy.get ();
	if (lampNew.buffer) scene->Client()->Ctx()->DestroyBuffer (lampNew); // (not drawn yet)
	roadUp.reset ();
}

void Field::Release ()
{
	if (roadStale && roadJob.valid () && roadJob.wait_for (std::chrono::seconds (0)) == std::future_status::ready) roadJob.get (), roadStale = false, DropStage ();
	if (!set.id && !build.active && !roadTex[0] && !lampBuf.buffer && cells.empty() && !roadJob.valid() && !roadUp) return; // (done)
	vkc::Context *ctx = scene->Client()->Ctx();
	TextureManager *tm = scene->Client()->TexMgr();
	if (set.buf.buffer) {
		vkc::Buffer bb = set.buf;
		ctx->DeferDestroy ([ctx, bb]() mutable { ctx->DestroyBuffer (bb); });
	}
	set = Set{};
	Cancel ();
	roadSegs.clear(), roadCells.clear(), cells.clear(), streets.clear();
	DropRoads ();
	rtThis.clear();
}

/// the maps, the lamps and the dressing freed (nothing about, or far above)
void Field::DropRoads ()
{
	roadSegs.clear (), roadWaiting = false;
	if (roadJob.valid ()) roadStale = true; // (finishes on its own; FinishRoads discards it)
	if (!roadTex[0] && !roadNew[0] && !roadUp && !lampBuf.buffer && !stageJob.valid () && !roadStage[0].buffer) return; // (none)
	vkc::Context *ctx = scene->Client()->Ctx();
	TextureManager *tm = scene->Client()->TexMgr();
	VkTexture *const none[5] = {};
	scene->SetCityMap (none, nullptr, _V(0, 0, 0), _V(1, 0, 0), _V(0, 1, 0), 1.0, 1.0, 1.0);
	for (auto *m : { roadTex, roadNew })
		for (int i = 0; i < 5; i++) {
			if (VkTexture *t = m[i]) ctx->DeferDestroy ([tm, t]() { tm->Release (t); });
			m[i] = nullptr;
		}
	DropUpload ();
	trash.clear ();
	if (!roadJob.valid ()) DropStage ();
	if (lampBuf.buffer) {
		vkc::Buffer lb = lampBuf;
		ctx->DeferDestroy ([ctx, lb]() mutable { ctx->DestroyBuffer (lb); });
		lampBuf = {};
	}
	lampCount = postCount = 0, dress.clear ();
}

bool Field::Work::Running ()
{
	for (auto &t : threads) if (t.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return true;
	return false;
}

void Field::Cancel ()
{
	if (build.plan.valid ()) build.work = build.plan.get (); // (it reads `cells`)
	if (build.work) {
		build.work->cancel = true;
		oldWork.push_back (build.work);
	}
	if (build.job.valid ()) build.job.wait ();
	if (build.buf.buffer) scene->Client()->Ctx()->DestroyBuffer (build.buf); // (not drawn yet)
	unsigned id = build.id;
	build = Build{};
	build.id = id;
	roadSegs.clear (), roadWaiting = false;
}

void Field::Start (const VECTOR3 &P)
{
	Step step ("start");
	build.active = true;
	const Tier *tiers = far ? FAR_TIERS : TIERS;
	build.whole = set.id != 0 && length (P - set.anchor) < tiers[NTIER - 1].range; // (none about: the near cells first)
	build.id = std::max (set.id, build.id) + 1;
	build.anchor = P;
	build.keys.clear(), build.cells.clear(), build.kept.clear(), build.keptStreets.clear(), build.streets = false;
	build.next = 0;
	build.start = std::chrono::steady_clock::now();
	roadSegs.clear(), roadWaiting = false;
	const double range = build.whole ? tiers[NTIER - 1].range : NEAR_RANGE;
	oapiCityCells (hPlanet, P, 0.0, nullptr, 0); // (the core made ready for threads)
	// (some 10000 cells, whether anything stands in them or not: listed beside the
	// frame. It reads `cells` and `streets`: they are left alone until it is done)
	build.plan = std::async (std::launch::async, [this, P, range, tiers]() {
		const int n = oapiCityCells (hPlanet, P, range, nullptr, 0);
		std::vector<int> cl (2 * n);
		oapiCityCells (hPlanet, P, range, cl.data(), n);
		std::vector<std::pair<double, uint64_t>> order;
		order.reserve (n);
		for (int i = 0; i < n; i++) {
			double d = length (CellCentre (cl[2*i], cl[2*i+1]) - P);
			int t = 0;
			while (t < NTIER && d > tiers[t].range) t++;
			if (t < NTIER) order.push_back ({ d, Key (t, cl[2*i], cl[2*i+1]) });
		}
		std::sort (order.begin(), order.end());
		// the cells not read yet: made by the core on worker threads
		auto w = std::make_shared<Work> ();
		w->hPlanet = hPlanet;
		size_t nNew = 0;
		w->keys.reserve (order.size ()), w->items.reserve (order.size ());
		for (auto &o : order) {
			int t = (int)(o.second >> 56), row = (int)((o.second >> 28) & 0xfffffff), col = (int)(o.second & 0xfffffff);
			bool cell = !cells.count (o.second) && tiers[t].minHeight < NO_BUILDINGS, near = o.first < ROAD_RANGE;
			bool str = near && !streets.count (((uint64_t)(uint32_t)row << 28) | (uint64_t)(uint32_t)col);
			w->keys.push_back (o.second);
			w->items.push_back ({ row, col, tiers[t].minHeight, cell, str, near });
			if (cell || str) nNew++;
		}
		w->done.reset (new std::atomic<bool>[w->items.size()]);
		for (size_t i = 0; i < w->items.size(); i++) w->done[i] = !w->items[i].cell && !w->items[i].streets;
		for (unsigned k = 0; nNew && k < WORKERS; k++)
			w->threads.push_back (std::async (std::launch::async, [wp = w.get()]() {
#ifdef __linux__
				setpriority (PRIO_PROCESS, (id_t)syscall (SYS_gettid), 5); // (as the scatter's workers: behind the frame's threads)
#endif
				for (size_t i; !wp->cancel && (i = wp->next++) < wp->items.size(); ) {
					const Work::Item &it = wp->items[i];
					if (it.cell) oapiCityPrefetchCell (wp->hPlanet, it.row, it.col, it.minHeight, false);
					if (it.streets) oapiCityPrefetchCell (wp->hPlanet, it.row, it.col, 0.0, true);
					wp->done[i] = true;
				}
			}));
		return w;
	});
}

void Field::Continue ()
{
	auto t0 = std::chrono::steady_clock::now();
	oldWork.erase (std::remove_if (oldWork.begin(), oldWork.end(), [](std::shared_ptr<Work> &w) { return !w->Running (); }), oldWork.end());
	const bool hold = scene->warmingUp || (!set.id && first && scene->MakeNow ()); // (else beside the frames)
	double budget = hold ? BUDGET_FIRST : set.id ? BUDGET : BUDGET_NONE;
	auto spent = [&] { return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); };
	if (build.plan.valid ()) {
		if (build.plan.wait_for (std::chrono::duration<double> (hold ? budget : 0.0)) != std::future_status::ready) return;
		{ Step step ("plan taken"); build.work = build.plan.get (); }
		Step step ("plan's keys");
		build.keys = std::move (build.work->keys);
		build.kept.reserve (build.keys.size ());
	}
	auto loop = std::make_unique<Step> ("cells");
	while (build.next < build.keys.size()) {
		if (!build.work->done[build.next]) { // (not made yet: the next frame, in the loading at once)
			if (!hold || spent () > budget) return;
			std::this_thread::sleep_for (std::chrono::microseconds (200));
			continue;
		}
		uint64_t key = build.keys[build.next++];
		CellPtr &c = cells[key];
		if (!c) {
			Step step ("cell");
			c = std::make_shared<Cell> ();
			Fetch (key, *c);
		}
		if (!c->inst.empty()) build.cells.push_back (c);
		build.kept.emplace (key, c);
		// its streets (near enough for the road map)
		if (const Work::Item &it = build.work->items[build.next - 1]; it.near) {
			const int row = it.row, col = it.col;
			uint64_t rk = ((uint64_t)(uint32_t)row << 28) | (uint64_t)(uint32_t)col;
			auto sit = streets.find (rk);
			if (sit == streets.end()) {
				Step step ("streets");
				auto sp = std::make_shared<std::vector<Seg>> ();
				std::vector<Seg> &v = *sp;
				int n = oapiCityStreets (hPlanet, row, col, nullptr, 0);
				std::vector<CITYSTREET> in (n);
				if (n) oapiCityStreets (hPlanet, row, col, in.data(), n);
				for (const CITYSTREET &x : in) v.push_back ({ x.a, x.b, (float)x.width, x.kind, (int8_t)x.cls, (uint8_t)x.flags, (uint8_t)x.lanes, (float)x.walk, (float)x.ja, (float)x.jb, (float)x.s });
				sit = streets.emplace (rk, sp).first;
			}
			if (!sit->second->empty ()) roadSegs.push_back (sit->second), build.streets = true;
			build.keptStreets.emplace (rk, sit->second);
		}
		if (spent () > budget) return;
	}

	loop.reset ();
	if (!hold && spent () > 0.0002) return; // (the rest in the next frame)
	// all read: put together on a worker thread, into its buffer
	Step step ("set");
	vkc::Context *ctx = scene->Client()->Ctx();
	if (!build.job.valid ()) {
		size_t total = 0;
		for (const CellPtr &c : build.cells) total += c->inst.size() * (c->tier == 0 ? 2 : 1); // (at most: the near ones cast shadows)
		if (total) build.buf = ctx->CreateBuffer (total * sizeof(BInst), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
		build.job = std::async (std::launch::async, Assemble, build.cells, build.anchor, (BInst*)build.buf.mapped);
	}
	if (build.job.wait_for (std::chrono::duration<double> (hold ? budget : 0.0)) != std::future_status::ready) return;

	// done: the new set replaces the old one
	Set ns = build.job.get ();
	ns.id = build.id;
	ns.whole = build.whole;
	ns.anchor = build.anchor;
	ns.buf = build.buf;
	if (set.buf.buffer) {
		vkc::Buffer old = set.buf;
		ctx->DeferDestroy ([ctx, old]() mutable { ctx->DestroyBuffer (old); });
	}
	trash.push_back (std::make_shared<Set> (std::move (set)));
	set = std::move (ns);
	first = false;
	roadCells = std::move (build.cells);
	double ms = std::chrono::duration<double> (std::chrono::steady_clock::now() - build.start).count() * 1e3;
	size_t nk = build.keys.size();
	unsigned id = build.id;
	// (what is left behind goes as a whole, freed on a thread)
	cells.swap (build.kept), streets.swap (build.keptStreets);
	const bool any = build.streets || !roadCells.empty () || oapiCityLandMap (hPlanet, set.anchor, _V(1, 0, 0), _V(0, 0, 1), 1, 1.0, 1.0, &mapped_, &mapSd_);
	auto left = std::make_shared<Build> (std::move (build));
	build = Build{};
	build.id = id;
	freed = std::async (std::launch::async, [l = std::move (left)]() mutable { l.reset (); });
	if (any) StartRoads (set.anchor);
	else DropRoads (); // (open country: no maps)

	static const bool profile = getenv ("ORBITER_VK_PROFILE") && atoi (getenv ("ORBITER_VK_PROFILE"));
	if (profile) {
		size_t n = 0, ns_ = 0;
		for (const Batch &b : set.batches) n += b.count;
		for (const Batch &b : set.shadow) ns_ += b.count;
		oapiWriteLogV ("VulkanClient: city set %u%s: %zu cells, %zu buildings in %zu batches, %zu casting shadows, %.1f ms after its start", set.id,
			set.whole ? "" : " (near)", nk, n, set.batches.size(), ns_, ms);
	}
}

Field::Set Field::Assemble (std::vector<CellPtr> cells, VECTOR3 anchor, BInst *dst)
{
	const int NRING = (int)(sizeof(RING) / sizeof(RING[0]));
	int base[NRING + 1] = { 0 };
	for (int i = 0; i < NRING; i++) base[i+1] = base[i] + SECTORS[i];
	VECTOR3 up = unit (anchor), X = unit (crossp (up, fabs (up.y) < 0.9 ? _V(0, 1, 0) : _V(1, 0, 0))), Y = crossp (up, X);
	Set s;
	std::vector<std::vector<BInst>> bucket (base[NRING] * NSHAPE), shadow (NSHAPE);
	for (const CellPtr &c : cells)
		for (const Inst &x : c->inst) {
			VECTOR3 rel = x.pos - anchor;
			BInst bi = x.bi;
			for (int i = 0; i < 3; i++) bi.row[i*4+3] = (float)rel.data[i];
			double d = length (rel);
			int r = 0;
			while (d > RING[r]) r++;
			int sec = std::min (SECTORS[r] - 1, (int)((atan2 (dotp (rel, Y), dotp (rel, X)) / PI2 + 0.5) * SECTORS[r]));
			bucket[(base[r] + sec) * NSHAPE + x.shape].push_back (bi);
			if (c->tier == 0 && d < SHADOW_RANGE) shadow[x.shape].push_back (bi);
			if (c->tier == 0 && d < RT_RANGE) Kit::RTBoxes (x.shape, bi, s.rt);
		}
	uint32_t at = 0;
	auto emit = [&](const std::vector<BInst> &b, int shape, std::vector<Batch> &out) {
		if (b.empty()) return;
		// (the middle of the instances' extent; a building's reach about its place)
		VECTOR3 lo = _V(1e30, 1e30, 1e30), hi = lo * -1.0;
		for (const BInst &i : b)
			for (int a = 0; a < 3; a++) {
				double v = i.row[a*4+3], h = i.dim[0] + i.dim[1] + i.dim[2] + i.dim[3];
				lo.data[a] = std::min (lo.data[a], v - h), hi.data[a] = std::max (hi.data[a], v + h);
			}
		memcpy ((void*)(dst + at), b.data(), b.size() * sizeof(BInst));
		out.push_back ({ at, (uint32_t)b.size(), shape, (lo + hi) * 0.5, 0.5 * length (hi - lo) });
		at += (uint32_t)b.size();
	};
	for (size_t k = 0; k < bucket.size(); k++) emit (bucket[k], (int)(k % NSHAPE), s.batches);
	for (int k = 0; k < NSHAPE; k++) emit (shadow[k], k, s.shadow);
	return s;
}

/// The fine level of the road map: the streets' geometry (ROAD_FINE's
/// comment), and their kinds in the ground map's first channel: bits 0-3
/// MarkCode, 4-6 the pavement's width [0.6 m; 7: up to the houses], 7 American rules
void Field::FineMap (RoadMap &rm, const std::vector<Seg> &segs)
{
	// (the ends of the generator's streets near: nodes, shared by those that meet there)
	struct Node { double x, y; int n = 0; double hw = 0.0, d = 1e9; bool junction = false; };
	typedef city::Kerb Near;
	std::vector<Node> node;
	std::vector<Near> near;
	std::unordered_map<uint64_t, std::vector<int>> grid; // (cells of 2 m)
	auto nodeAt = [&](double x, double y) {
		int gx = (int)floor (x * 0.5), gy = (int)floor (y * 0.5);
		for (int j = -1; j <= 1; j++)
			for (int i = -1; i <= 1; i++) {
				auto it = grid.find (((uint64_t)(uint32_t)(gx + i) << 32) | (uint32_t)(gy + j));
				if (it != grid.end())
					for (int k : it->second) if (std::hypot (node[k].x - x, node[k].y - y) < 1.0) return k;
			}
		node.push_back ({ x, y });
		grid[((uint64_t)(uint32_t)gx << 32) | (uint32_t)gy].push_back ((int)node.size() - 1);
		return (int)node.size() - 1;
	};
	const double REACH = 0.71 * ROAD_FINE + 300.0;
	for (const Seg &s : segs) {
		if (s.flags & 128) continue; // (a bridge: CITY_DECK)
		VECTOR3 da = s.a - rm.centre, db = s.b - rm.centre;
		Near e = { dotp (da, rm.X), dotp (da, rm.Y), dotp (db, rm.X), dotp (db, rm.Y), 0.5 * s.width, s.walk, s.ja, s.jb, s.s, s.kind, -1, -1, city::MarkCode (s.cls, s.flags, s.lanes, s.width) };
		if (std::hypot (e.ax, e.ay) > REACH) continue;
		if (s.cls < 0) {
			e.walk = s.kind ? WALK_AVENUE : WALK_STREET;
			e.na = nodeAt (e.ax, e.ay), e.nb = nodeAt (e.bx, e.by);
			for (int k : { e.na, e.nb }) node[k].n++, node[k].hw = std::max (node[k].hw, e.hw);
		} else {
			e.code = city::KerbCode (e.code, s.walk, s.flags & 32);
			if (e.code & 15 && (e.code & 15) == 6) e.walk = 0.0;
		}
		near.push_back (e);
	}
	for (Node &n : node) if (n.n > 2) n.junction = true, n.d = -n.hw; // (from the crossing street's edge)
	for (int pass = 0; pass < 8; pass++)
		for (const Near &e : near) if (e.na >= 0) {
			double l = std::hypot (e.bx - e.ax, e.by - e.ay);
			node[e.nb].d = std::min (node[e.nb].d, node[e.na].d + l);
			node[e.na].d = std::min (node[e.na].d, node[e.nb].d + l);
		}
	for (Near &e : near) if (e.na >= 0) e.ja = e.ja > city::KERB_CUT ? e.ja : node[e.na].d, e.jb = e.jb > city::KERB_CUT ? e.jb : node[e.nb].d;
	// (a tram's rails last: over the street they run in)
	std::stable_partition (near.begin (), near.end (), [](const Near &e) { return (e.code & 15) != 7; });
	rm.fine.assign ((size_t)ROAD_N * ROAD_N * 4, 0);
	city::RasterKerbs (near, ROAD_N, ROAD_FINE, rm.fine.data (), rm.ground.data ());
}

/// The ground of a city's map (OpenStreetMap), near (GROUND: 1 m texels, as
/// the fine road map) and wide (12 m, as the far one):
///   near  r the streets' kinds (FineMap), g the distance from the water
///         (-16 to 16 m, > 0: land), b green (lawns), a paved (car parks,
///         yards, drives)
///   wide  r the distance from the water (-128 to 128 m), g green, b paved,
///         a 1 where there is a map
void Field::GroundMaps (RoadMap &rm, const std::vector<Seg> &segs, OBJHANDLE hPlanet, const std::vector<CITYPROP> &props, std::vector<uint8_t> &core, std::vector<uint8_t> &bare)
{
	const int N = ROAD_N;
	const size_t NN = (size_t)N * N;
	rm.ground.assign (NN * 4, 0);
	for (size_t i = 0; i < NN; i++) rm.ground[i*4+1] = 255;
	rm.wide.clear ();
	std::vector<uint8_t> kind (NN);
	std::vector<float> sd (NN);
	const double pw = ROAD_FAR / N;
	const VECTOR3 up = unit (rm.centre);
	if (!oapiCityLandMap (hPlanet, rm.centre + (rm.X + rm.Y) * (0.5 * pw), rm.X, rm.Y, N, pw, 128.0, kind.data (), sd.data ())) { FineMap (rm, segs); return; }
	// where people live: the share of the streets about that are residential (cells of 96 m, 3 x 3)
	const int M = 256;
	const double pm = ROAD_FAR / M;
	std::vector<float> all (M * M, 0.0f), res (M * M, 0.0f), town (M * M, 0.0f), paved (M * M, 0.0f), rails (M * M, 0.0f); // (town: streets without the residential ones and the motorways)
	bool us = false;
	for (const Seg &s : segs) {
		const bool rail = s.cls == 12 && !(s.flags & 128);
		if (s.cls < 0 || (s.cls > 6 && !rail)) continue;
		us = us || (s.flags & 32);
		VECTOR3 d = (s.a + s.b) * 0.5 - rm.centre;
		int x = (int)floor (dotp (d, rm.X) / pm + 0.5 * M), y = (int)floor (dotp (d, rm.Y) / pm + 0.5 * M);
		if (x < 0 || y < 0 || x >= M || y >= M) continue;
		float l = (float)length (s.b - s.a);
		for (int j = std::max (0, y - 1); j <= std::min (M - 1, y + 1); j++)
			for (int i = std::max (0, x - 1); i <= std::min (M - 1, x + 1); i++) if (rail) rails[j*M+i] += l; else all[j*M+i] += l, res[j*M+i] += s.flags & 8 ? l : 0.0f, town[j*M+i] += s.flags & 8 || s.cls < 2 ? 0.0f : l, paved[j*M+i] += s.flags & 64 ? l : 0.0f;
	}
	rm.quays = !us, rm.gardens = std::find (kind.begin (), kind.end (), 21) != kind.end ();
	auto lives = [&](double x, double y, double *streets_ = nullptr) { // (x, y: from the centre [m]; interpolated)
		double u = std::clamp (x / pm + 0.5 * M - 0.5, 0.0, M - 1.001), v = std::clamp (y / pm + 0.5 * M - 0.5, 0.0, M - 1.001);
		int i = (int)u, j = (int)v;
		double f = u - i, g = v - j, s = 0.0, t = 0.0;
		for (int k = 0; k < 4; k++) {
			size_t q = (size_t)(j + (k >> 1)) * M + i + (k & 1);
			s += (k & 1 ? f : 1.0 - f) * (k & 2 ? g : 1.0 - g) * (all[q] > 0.0f ? res[q] / all[q] : 0.5);
			t += (k & 1 ? f : 1.0 - f) * (k & 2 ? g : 1.0 - g) * town[q];
		}
		if (streets_) *streets_ = t;
		return s;
	};
	// the core of a city: paved from the kerb to the houses, and between them
	std::vector<float> cored (M * M, 0.0f);
	bool any = false;
	for (int i = 0; i < M * M; i++) if (all[i] > 0.0f) {
		cored[i] = us ? paved[i] > 0.5f * all[i] ? 1.0f : (float)Smooth (900.0, 1700.0, town[i]) : paved[i] > 300.0f ? (float)Smooth (600.0, 1800.0, town[i]) : 0.0f;
		any = any || cored[i] > 0.4f;
	}
	if (us && any) { // (a gap within it - a square, wide streets - belongs to it)
		std::vector<float> s (cored);
		for (int y = 2; y < M - 2; y++) for (int x = 2; x < M - 2; x++) {
			float t = 0.0f;
			for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) t += s[(size_t)(y + j) * M + x + i];
			cored[(size_t)y * M + x] = std::max (s[(size_t)y * M + x], std::min (1.0f, t * (1.5f / 25.0f)));
		}
	}
	auto coreAt = [&](double x, double y) {
		double u = std::clamp (x / pm + 0.5 * M - 0.5, 0.0, M - 1.001), v = std::clamp (y / pm + 0.5 * M - 0.5, 0.0, M - 1.001);
		int i = (int)u, j = (int)v;
		double f = u - i, g = v - j;
		const float *q = &cored[(size_t)j * M + i];
		return (q[0] * (1.0 - f) + q[1] * f) * (1.0 - g) + (q[M] * (1.0 - f) + q[M+1] * f) * g > 0.4;
	};
	auto coreKind = [](int k) { return k == 0 || (k >= 5 && k <= 8) || k == 13; };
	auto inCore = [&](int k, double x, double y) { return any && coreKind (k) && coreAt (x, y); };
	auto share = [&](int k, double x, double y, float &green, float &hard, bool near) {
		static const float G[21] = { 0, 0, 0.95f, 0.8f, 0.9f, 0, 0, 0, 0, 0.1f, 0, 0.5f, 0.4f, 0, 0, 0, 0.6f, 1.0f, 0.7f, 0, 0 };
		static const float H[21] = { 0, 0, 0, 0, 0, 0, 0.75f, 0.85f, 0.75f, 0.45f, 1.0f, 0, 0.35f, 0.95f, 0, 0.3f, 0.3f, 0, 0.1f, 0, 0 };
		const size_t cell = (size_t)std::clamp ((int)(y / pm + 0.5 * M), 0, M - 1) * M + std::clamp ((int)(x / pm + 0.5 * M), 0, M - 1);
		if ((k == 0 || k == 5 || k == 21) && rails[cell] > 2500.0f) { green = 0.05f, hard = 0.8f; return; } // (a station's tracks)
		if (k == 21 || (k == 0 && rm.gardens && all[cell] > 0.0f)) { // (grass behind the houses, yards of stone and tarmac in the dense parts; open country as elsewhere)
			double t;
			lives (x, y, &t);
			hard = (float)(0.85 * Smooth (500.0, 1500.0, t)), green = 0.85f - hard;
		} else if (!near && inCore (k, x, y)) green = 0.0f, hard = 0.85f; // (slabs; near: block by block, below)
		else if (us && (k == 0 || k == 5)) { // (grass, where the map has nothing on it; paved about downtown's towers)
			double t;
			lives (x, y, &t);
			hard = k ? 0.0f : (float)(0.36 * Smooth (900.0, 1700.0, t)); // (worn ground; more would be a car park, LotMap)
			green = 0.9f - 2.2f * hard;
		} else if (us && (k == 6 || k == 7 || k == 8 || k == 11)) { // (near: the grass between the lots, LotMap; far: both)
			hard = near ? k == 8 ? 0.2f : 0.0f : k == 7 ? 0.55f : k == 11 ? 0.2f : 0.45f;
			green = near ? k == 8 ? 0.55f : 0.85f : k == 11 ? 0.6f : 0.38f;
		} else if (k == 0 || k == 5) {
			const float pv = paved[cell]; // (Tokyo: concrete and gravel between the houses)
			if (pv > 300.0f) { green = 0.08f, hard = (float)(0.36 * Smooth (300.0, 900.0, pv)); return; }
			green = (float)(k == 5 ? 0.35 * Smooth (0.3, 0.8, lives (x, y)) : 0.15), hard = 0.0f;
		} else green = G[std::min (k, 20)], hard = H[std::min (k, 20)];
	};
	auto b8 = [](double v) { return (uint8_t)std::clamp ((int)lround (v * 255.0), 0, 255); };
	rm.wide.assign (NN * 4, 0);
	std::vector<uint32_t> wideBare;
	for (int y = 0; y < N; y++)
		for (int x = 0; x < N; x++) {
			size_t i = (size_t)y * N + x;
			if (kind[i] == 255) continue; // (beyond the map)
			float g = 0.0f, h = 0.0f;
			if (kind[i] == 254) wideBare.push_back ((uint32_t)i);
			else share (kind[i], (x + 0.5) * pw - 0.5 * ROAD_FAR, (y + 0.5) * pw - 0.5 * ROAD_FAR, g, h, false);
			uint8_t *p = &rm.wide[i*4];
			p[0] = b8 (0.5 + sd[i] / 256.0), p[1] = b8 (g), p[2] = b8 (h), p[3] = 255;
		}
	const double pn = ROAD_FINE / N, H = 0.5 * ROAD_FINE;
	if (any) core.assign (NN, 0);
	FineMap (rm, segs);
	if (!oapiCityLandMap (hPlanet, rm.centre + (rm.X + rm.Y) * (0.5 * pn), rm.X, rm.Y, N, pn, 16.0, kind.data (), sd.data ())) return;
	for (int y = 0; y < N; y++)
		for (int x = 0; x < N; x++) {
			size_t i = (size_t)y * N + x;
			if (kind[i] == 255) continue;
			float g = 0.0f, h = 0.0f; // (254: cleared for a player's base: the plain ground)
			if (kind[i] == 254) { if (bare.empty ()) bare.assign (NN, 0); bare[i] = 1; }
			else share (kind[i], (x + 0.5) * pn - H, (y + 0.5) * pn - H, g, h, true);
			if (any && coreKind (kind[i])) core[i] = coreAt ((x + 0.5) * pn - H, (y + 0.5) * pn - H) ? 3 : 1; // (1: may be paved, 2: by the streets about)
			uint8_t *p = &rm.ground[i*4];
			p[1] = b8 (0.5 + sd[i] / 32.0), p[2] = b8 (g), p[3] = b8 (h);
		}
	if (any) { // (block by block, all of one or nothing of it: its edge is always a street)
		std::vector<uint32_t> at, block;
		auto in = [&](size_t i) { return core[i] && core[i] < 4 && rm.fine[i*4] < 66; }; // (66: the kerb)
		for (size_t i0 = 0; i0 < NN; i0++) {
			if (!in (i0)) continue;
			size_t n = 0;
			at.assign (1, (uint32_t)i0), block.clear ();
			auto take = [&](size_t i) { n += core[i] >> 1, core[i] = 4, block.push_back ((uint32_t)i), at.push_back ((uint32_t)i); };
			at.clear (), take (i0);
			while (!at.empty ()) {
				const size_t i = at.back ();
				at.pop_back ();
				const int x = (int)(i % N), y = (int)(i / N);
				if (x > 0 && in (i - 1)) take (i - 1);
				if (x < N - 1 && in (i + 1)) take (i + 1);
				if (y > 0 && in (i - N)) take (i - N);
				if (y < N - 1 && in (i + N)) take (i + N);
			}
			if (2 * n > block.size ()) for (uint32_t i : block) core[i] = 5;
		}
		for (size_t i = 0; i < NN; i++) {
			core[i] = core[i] == 5;
			if (!core[i]) continue;
			uint8_t *p = &rm.ground[i*4];
			p[2] = 0, p[3] = 255;
			if (rm.fine[i*4] && p[0] & 15 && p[0] & 0x70) p[0] |= 0x70; // (the pavement: on to the houses)
		}
	}
	{ // (the areas' edges, a texel's steps: smooth)
		std::vector<uint8_t> t (NN * 2);
		for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
			const uint8_t *a = &rm.ground[((size_t)y * N + std::max (0, x - 1)) * 4], *b = &rm.ground[((size_t)y * N + x) * 4], *c = &rm.ground[((size_t)y * N + std::min (N - 1, x + 1)) * 4];
			for (int k = 0; k < 2; k++) t[((size_t)y * N + x) * 2 + k] = (uint8_t)((a[2+k] + 2 * b[2+k] + c[2+k] + 2) >> 2);
		}
		for (int y = 0; y < N; y++) {
			const uint8_t *a = &t[(size_t)std::max (0, y - 1) * N * 2], *b = &t[(size_t)y * N * 2], *c = &t[(size_t)std::min (N - 1, y + 1) * N * 2];
			uint8_t *p = &rm.ground[(size_t)y * N * 4];
			for (int x = 0; x < N; x++) for (int k = 0; k < 2; k++) p[x*4+2+k] = (uint8_t)((a[x*2+k] + 2 * b[x*2+k] + c[x*2+k] + 2) >> 2);
		}
	}
	// the lots' ground, drives and paths, then the islands on them (green)
	for (int pass = 0; pass < 2; pass++) for (const CITYPROP &q : props) {
		const bool lot = q.kind >= CITYPROP_ASPHALT && q.kind <= CITYPROP_PLAZA, isle = q.kind == CITYPROP_ISLAND;
		if (pass ? !isle : !lot && q.kind != CITYPROP_DRIVE && q.kind != CITYPROP_PATH) continue;
		VECTOR3 d = q.pos - rm.centre, f = unit (q.fwd - up * dotp (q.fwd, up));
		double cx = dotp (d, rm.X) + H, cy = dotp (d, rm.Y) + H, fx = dotp (f, rm.X), fy = dotp (f, rm.Y), hl = 0.5 * q.length, hw = 0.5 * q.width, r = hl + hw + 1.0;
		int x0 = std::max (0, (int)floor ((cx - r) / pn)), x1 = std::min (N - 1, (int)floor ((cx + r) / pn)), y0 = std::max (0, (int)floor ((cy - r) / pn)), y1 = std::min (N - 1, (int)floor ((cy + r) / pn));
		for (int y = y0; y <= y1; y++)
			for (int x = x0; x <= x1; x++) {
				double qx = (x + 0.5) * pn - cx, qy = (y + 0.5) * pn - cy;
				double c = std::min (hl - fabs (qx * fx + qy * fy), hw - fabs (qy * fx - qx * fy));
				double t = std::clamp (c / pn + 0.5, 0.0, 1.0);
				if (t <= 0.0) continue;
				uint8_t *p = &rm.ground[((size_t)y * N + x) * 4];
				if (isle) p[2] = std::max (p[2], b8 (0.9 * t)), p[3] = (uint8_t)(p[3] * (1.0 - t));
				else p[2] = (uint8_t)(p[2] * (1.0 - t)), p[3] = std::max (p[3], b8 (t));
			}
		if (!lot) continue;
		// (and on the wide map: the share of its texels)
		cx = dotp (d, rm.X) + 0.5 * ROAD_FAR, cy = dotp (d, rm.Y) + 0.5 * ROAD_FAR;
		x0 = std::max (0, (int)floor ((cx - r) / pw)), x1 = std::min (N - 1, (int)floor ((cx + r) / pw)), y0 = std::max (0, (int)floor ((cy - r) / pw)), y1 = std::min (N - 1, (int)floor ((cy + r) / pw));
		for (int y = y0; y <= y1; y++)
			for (int x = x0; x <= x1; x++) {
				int n = 0;
				for (int k = 0; k < 16; k++) {
					double qx = (x + ((k & 3) + 0.5) * 0.25) * pw - cx, qy = (y + ((k >> 2) + 0.5) * 0.25) * pw - cy;
					n += fabs (qx * fx + qy * fy) < hl && fabs (qy * fx - qx * fy) < hw;
				}
				uint8_t *p = &rm.wide[((size_t)y * N + x) * 4];
				p[1] = (uint8_t)(p[1] * (1.0 - n / 16.0)), p[2] = (uint8_t)std::min (255.0, p[2] * (1.0 - n / 16.0) + 235.0 * n / 16.0);
			}
	}
	for (uint32_t i : wideBare) rm.wide[(size_t)i*4+1] = rm.wide[(size_t)i*4+2] = 0;
	if (!bare.empty ()) for (size_t i = 0; i < NN; i++) if (bare[i]) rm.ground[i*4+2] = rm.ground[i*4+3] = 0;
}

/// What the lots' ground is, where no street is (fine r 0): in the ground map's first channel 10 asphalt,
/// 11 a yard's slabs, 12 gravel, 13 a plaza, 14 two rows of bays head to head, 15 one; in the fine map's
/// others (all linear in the place, but for folds away from the lines):
///   10-13  b, a: across and along the lot, up and down with a period of 12 m
///          (+16: on a core's slabs, g its cover of them)
///   14, 15 g the row's cover, b 0.5 + the distance from its middle / 16 m, a along it, up and down with
///          a period of four bays, a bay's middle at the ends of the range
void Field::LotMap (RoadMap &rm, const std::vector<CITYPROP> &props, const std::vector<uint8_t> &core, const std::vector<uint8_t> &bare)
{
	const int N = ROAD_N;
	const double pn = ROAD_FINE / N, H = 0.5 * ROAD_FINE;
	const VECTOR3 up = unit (rm.centre);
	auto b8 = [](double v) { return (uint8_t)std::clamp ((int)lround (v * 255.0), 0, 255); };
	auto fold = [](double x, double period) { x = x / period - floor (x / period); return x < 0.5 ? 2.0 * x : 2.0 - 2.0 * x; };
	// (the core's ground: slabs. Of a yard behind the houses, of a walk's size near a street)
	if (!core.empty ()) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
		const size_t i = (size_t)y * N + x;
		if (!core[i] || rm.fine[i*4] || rm.ground[i*4]) continue;
		rm.ground[i*4] = 13, rm.fine[i*4+1] = 0, rm.fine[i*4+2] = b8 (fold (x * pn, 12.0)), rm.fine[i*4+3] = b8 (fold (y * pn, 12.0));
	}
	{ // (car parks of the map, drives: plain asphalt; two texels past their edges, which the cover draws)
		auto plain = [&](int x, int y) { const size_t i = (size_t)y * N + x; const uint8_t *p = &rm.ground[i * 4]; return (core.empty () || !core[i]) && p[3] > 100 && p[2] < 40 && p[1] > 128; };
		std::vector<uint8_t> row (N), wide ((size_t)N * N);
		for (int y = 0; y < N; y++) {
			for (int x = 0; x < N; x++) row[x] = plain (x, y);
			for (int x = 2; x < N - 2; x++) wide[(size_t)y * N + x] = row[x-2] | row[x-1] | row[x] | row[x+1] | row[x+2];
		}
		for (int y = 2; y < N - 2; y++) for (int x = 0; x < N; x++) {
			const size_t i = (size_t)y * N + x;
			if (rm.fine[i*4] || (rm.ground[i*4] && rm.ground[i*4] != 13) || !(wide[i-2*N] | wide[i-N] | wide[i] | wide[i+N] | wide[i+2*N])) continue;
			const bool on = !core.empty () && core[i];
			if (rm.ground[i*4] && !on) continue;
			int n = 0;
			for (int k = 0; k < 9; k++) n += plain (std::clamp (x + k % 3 - 1, 0, N - 1), y + k / 3 - 1);
			rm.ground[i*4] = on ? 26 : 10, rm.fine[i*4+1] = (uint8_t)(n * 255 / 9);
		}
	}
	for (int pass = 0; pass < 2; pass++) for (const CITYPROP &q : props) {
		const bool bays = q.kind == CITYPROP_BAYS;
		if (pass ? !bays : q.kind < CITYPROP_ASPHALT || q.kind > CITYPROP_PLAZA) continue;
		const int code = bays ? q.width > 8.0 ? 14 : 15 : 10 + q.kind - CITYPROP_ASPHALT;
		VECTOR3 d = q.pos - rm.centre, f = unit (q.fwd - up * dotp (q.fwd, up));
		const double cx = dotp (d, rm.X) + H, cy = dotp (d, rm.Y) + H, fx = dotp (f, rm.X), fy = dotp (f, rm.Y), hl = 0.5 * q.length, hw = 0.5 * q.width, r = hl + hw + 2.0, more = 1.3;
		const int x0 = std::max (0, (int)floor ((cx - r) / pn)), x1 = std::min (N - 1, (int)floor ((cx + r) / pn)), y0 = std::max (0, (int)floor ((cy - r) / pn)), y1 = std::min (N - 1, (int)floor ((cy + r) / pn));
		for (int y = y0; y <= y1; y++)
			for (int x = x0; x <= x1; x++) {
				const double qx = (x + 0.5) * pn - cx, qy = (y + 0.5) * pn - cy, u = qx * fx + qy * fy, v = qy * fx - qx * fy;
				if (fabs (u) > hl + more || fabs (v) > hw + more) continue;
				const size_t i = ((size_t)y * N + x) * 4;
				if (rm.fine[i]) continue;
				if (bays && (rm.ground[i] == 14 || rm.ground[i] == 15) && (fabs (u) > hl || fabs (v) > hw)) continue; // (another row's)
				const bool on = !bays && !core.empty () && core[i / 4]; // (on a core's slabs: its cover of them)
				const uint8_t had = on && rm.ground[i] >= 26 && rm.ground[i] < 32 ? rm.fine[i+1] : 0;
				rm.ground[i] = (uint8_t)(on ? code + 16 : code);
				// (the row's cover: none where two rows meet)
				if (bays) rm.fine[i+1] = b8 (std::clamp (std::min (hl - fabs (u), hw - fabs (v)) / pn + 0.25, 0.0, 1.0)), rm.fine[i+2] = b8 (0.5 + v / 16.0), rm.fine[i+3] = b8 (fold (u + hl - 0.5 * CITYPARK_BAY, 4.0 * CITYPARK_BAY));
				else rm.fine[i+1] = on ? std::max (had, b8 (std::clamp (std::min (hl - fabs (u), hw - fabs (v)) / pn + 0.5, 0.0, 1.0))) : 0, rm.fine[i+2] = b8 (fold (v, 12.0)), rm.fine[i+3] = b8 (fold (u, 12.0));
			}
	}
	if (!bare.empty ()) for (size_t i = 0; i < bare.size (); i++)
		if (bare[i] && !rm.fine[i*4]) rm.ground[i*4] = 0, rm.fine[i*4+1] = rm.fine[i*4+2] = rm.fine[i*4+3] = 0;
}

void Field::StartRoads (const VECTOR3 &anchor)
{
	if (stageJob.valid ()) {
		if (stageJob.wait_for (std::chrono::seconds (0)) != std::future_status::ready) { roadWaiting = true; return; }
		stageJob.get ();
	}
	roadWaiting = roadJob.valid() || roadUp || (roadStage[0].buffer && frame < roadUsed + 4);
	if (roadWaiting) return; // (one at a time, and the maps before it copied: FinishRoads starts it)
	if (!roadStage[0].buffer) { // (84 MB: made beside the frame)
		if (!stageJob.valid ()) stageJob = std::async (std::launch::async, [this, ctx = scene->Client()->Ctx()]() {
			const size_t RN = (size_t)ROAD_N * ROAD_N * 4, BYTES[5] = { RN, 2 * RN, (size_t)FAR_N * FAR_N * 4, RN, RN };
			for (int i = 4; i >= 0; i--) roadStage[i] = ctx->CreateStagingBuffer (BYTES[i]);
		});
		roadWaiting = true;
		return;
	}
	Step step ("road job's start");
	RoadMap rm;
	Plane *const plane[5] = { &rm.fine, &rm.coarse, &rm.far, &rm.ground, &rm.wide };
	for (int i = 0; i < 5; i++) plane[i]->p = (uint8_t*)roadStage[i].mapped;
	roadUsed = frame;
	// (the centre: in steps of MAP_STEP from the last one's, so that the maps'
	// texels and the shader's noise, of that period, stay where they were)
	VECTOR3 c = unit (anchor) * R;
	if (length (c - mapCentre) < 50e3) {
		double lng = atan2 (mapCentre.z, mapCentre.x), lat = asin (mapCentre.y / R);
		VECTOR3 X = _V(-sin (lng), 0, cos (lng)), Y = _V(-sin (lat) * cos (lng), cos (lat), -sin (lat) * sin (lng)), d = c - mapCentre;
		c = unit (mapCentre + X * (MAP_STEP * floor (dotp (d, X) / MAP_STEP + 0.5)) + Y * (MAP_STEP * floor (dotp (d, Y) / MAP_STEP + 0.5))) * R;
	}
	rm.centre = mapCentre = c;
	double lng = atan2 (c.z, c.x), lat = asin (c.y / R);
	rm.X = _V(-sin (lng), 0, cos (lng));
	rm.Y = _V(-sin (lat) * cos (lng), cos (lat), -sin (lat) * sin (lng));
	std::vector<SegsPtr> sv;
	sv.swap (roadSegs);
	std::vector<std::shared_ptr<void>> old;
	old.swap (trash);
	std::vector<CellPtr> cl;
	cl.swap (roadCells);
	// (the cells whose dressing is drawn or paved)
	int np = oapiCityCells (hPlanet, anchor, PROP_CELLS, nullptr, 0);
	std::vector<int> pc (2 * np);
	if (np) oapiCityCells (hPlanet, anchor, PROP_CELLS, pc.data (), np);
	roadJob = std::async (std::launch::async, [rm, reds = !far, about = set.whole ? 10.0 : std::floor (NEAR_RANGE / 512.0) - 1.0, sv = std::move (sv), cl_ = std::move (cl), old = std::move (old), pc, anchor, hp = hPlanet, kt = kit.get ()]() mutable {
		auto tj = std::chrono::steady_clock::now ();
		{ auto o = std::move (old); } // (freed here, not in a frame)
		const std::vector<CellPtr> cl = std::move (cl_);
		std::vector<Seg> segs;
		{
			std::vector<SegsPtr> in = std::move (sv);
			size_t n = 0;
			for (auto &s : in) n += s->size ();
			segs.reserve (n);
			for (auto &s : in) segs.insert (segs.end (), s->begin (), s->end ());
		}
		std::vector<CITYPROP> props;
		for (size_t i = 0; i + 1 < pc.size (); i += 2) {
			std::vector<CITYPROP> v (4096);
			int n = oapiCityProps (hp, pc[i], pc[i+1], v.data (), (int)v.size ());
			if (n > (int)v.size ()) v.resize (n), n = oapiCityProps (hp, pc[i], pc[i+1], v.data (), n);
			props.insert (props.end (), v.begin (), v.begin () + n);
		}
		// street lamps: along avenues on both sides, along streets on
		// alternate sides; their light on the ground about the foot of the
		// pole, towards the road
		std::vector<uint8_t> core, bare;
		GroundMaps (rm, segs, hp, props, core, bare);
		if (!rm.wide.empty ()) LotMap (rm, props, core, bare);
		core = std::vector<uint8_t> (), bare = std::vector<uint8_t> ();
		auto onStreet = [&](const VECTOR3 &p) { // (a street of a city's map near)
			VECTOR3 d = p - rm.centre;
			int x = (int)floor ((dotp (d, rm.X) / ROAD_FINE + 0.5) * ROAD_N), y = (int)floor ((dotp (d, rm.Y) / ROAD_FINE + 0.5) * ROAD_N);
			return x >= 0 && y >= 0 && x < ROAD_N && y < ROAD_N && rm.fine[((size_t)y * ROAD_N + x) * 4] > 66;
		};
		std::vector<const Seg*> high; // (raised streets near: no lamp of another street stands in one)
		for (const Seg &s : segs) if (s.cls >= 0 && (s.flags & 128) && length (s.a - rm.centre) < POST_RANGE + 1000.0) high.push_back (&s);
		auto inRaised = [&](const VECTOR3 &p) {
			for (const Seg *s : high) {
				VECTOR3 ab = s->b - s->a, d = p - s->a;
				double l2 = dotp (ab, ab), t = l2 > 0.0 ? std::clamp (dotp (d, ab) / l2, 0.0, 1.0) : 0.0;
				d -= ab * t;
				VECTOR3 u = unit (s->a);
				d -= u * dotp (d, u);
				double r = 0.5 * s->width + 1.2;
				if (dotp (d, d) < r * r) return true;
			}
			return false;
		};
		struct Pool { VECTOR3 p; float led, k = 1.0f, rad = (float)LAMP_POOL; };
		bool warm = false, us = false; // (a mapped city's own lamps)
		for (const Seg &s : segs) if (s.cls >= 0) (s.flags & 32 ? us : warm) = true;
		if (us) warm = false;
		// (how large the town about a place is: the streets with lamps within 5 km of it (2.5 before the whole set is there), cells of 512 m, summed up
		// from the corner. Small towns have few lamps, and weak ones)
		const int TN = (int)(ROAD_FAR / 512.0);
		std::vector<double> town ((size_t)(TN + 1) * (TN + 1), 0.0);
		auto cell = [&](const VECTOR3 &p, const VECTOR3 &ax) { return std::clamp ((int)floor (dotp (p - rm.centre, ax) / 512.0 + 0.5 * TN), 0, TN - 1); };
		for (const Seg &s : segs) if (s.cls < 0 || ((s.cls <= 6 || s.cls == 9 || s.cls == 10) && !(s.flags & 16))) {
			const VECTOR3 m = (s.a + s.b) * 0.5;
			town[(size_t)(cell (m, rm.Y) + 1) * (TN + 1) + cell (m, rm.X) + 1] += length (s.b - s.a);
		}
		for (int y = 1; y <= TN; y++) for (int x = 1; x <= TN; x++) town[(size_t)y * (TN + 1) + x] += town[(size_t)y * (TN + 1) + x - 1] + town[(size_t)(y - 1) * (TN + 1) + x] - town[(size_t)(y - 1) * (TN + 1) + x - 1];
		auto townSize = [&](const VECTOR3 &p) { // (0: a small town, up to 1)
			const double x = dotp (p - rm.centre, rm.X) / 512.0 + 0.5 * TN, y = dotp (p - rm.centre, rm.Y) / 512.0 + 0.5 * TN;
			const double x0 = std::clamp (x - about, 0.0, TN - 1.0), x1 = std::clamp (x + about, 1.0, (double)TN), y0 = std::clamp (y - about, 0.0, TN - 1.0), y1 = std::clamp (y + about, 1.0, (double)TN);
			auto at = [&](double u, double v) {
				const int i = std::min ((int)u, TN - 1), j = std::min ((int)v, TN - 1);
				const double f = u - i, g = v - j, *q = &town[(size_t)j * (TN + 1) + i];
				return (q[0] * (1.0 - f) + q[1] * f) * (1.0 - g) + (q[TN + 1] * (1.0 - f) + q[TN + 2] * f) * g;
			};
			return Smooth (6.0, 8.0, (at (x1, y1) - at (x0, y1) - at (x1, y0) + at (x0, y0)) / ((x1 - x0) * (y1 - y0) * 0.512 * 512.0)); // [km of streets / km^2] (Titusville, Cocoa 4 to 5.7; Orlando's outskirts 8, Manhattan 13)
		};
		std::vector<Pool> pools;
		for (const Seg &s : segs) {
			VECTOR3 ab = s.b - s.a;
			double len = length (ab);
			if (len < (s.cls < 0 ? 1.0 : 0.05) || length (s.a - rm.centre) > LAMP_SEG_RANGE) continue;
			if (s.cls == 8 || s.cls >= 12) continue; // (service roads, rails)
			if (s.cls >= 0 && (s.flags & 16)) continue; // (out of the town)
			double sp = s.kind ? LAMP_AVENUE : LAMP_STREET;
			int n = std::max (1, (int)(len / sp)), k0 = 0;
			if (s.cls >= 0) k0 = (int)ceil (s.s / sp), n = (int)ceil ((s.s + len) / sp); // (a city's map: every so far along the way, over all its pieces)
			if (n <= k0) continue;
			VECTOR3 up = unit (s.a + s.b), side = unit (crossp (up, ab));
			// (sodium or LED street by street, a district mostly one or the
			// other; some lamps already replaced)
			double share = Smooth (0.38, 0.62, Noise (s.a * (1.0 / 1700.0)));
			uint32_t hs = Mix32 ((uint32_t)(int)floor (s.a.x / 90.0) * 73856093u ^ (uint32_t)(int)floor (s.a.y / 90.0) * 19349663u ^ (uint32_t)(int)floor (s.a.z / 90.0) * 83492791u);
			const double size = s.cls >= 0 && us ? townSize (s.a) : 1.0;
			double led0 = Smooth (-0.15, 0.15, share - 0.1 - 0.8 * (hs & 0xffffu) / 65535.0);
			if (s.cls >= 0) hs = Mix32 ((uint32_t)k0 * 7919u + (uint32_t)(int)floor (s.a.y / 250.0));
			for (int k = k0; k < n; k++) {
				const double tk = s.cls < 0 ? (k + 0.5) / n : (k * sp - s.s) / len;
				if (s.cls >= 0 && std::min (s.ja + tk * len, s.jb + (1.0 - tk) * len) < 1.0) continue; // (within a junction)
				VECTOR3 p = s.a + ab * tk;
				hs = Mix32 (hs + (uint32_t)k + 1u);
				float led = (float)((hs & 0xffu) < 16u ? 1.0 - led0 : led0);
				if (warm) led = s.kind ? LED_MAIN : LED_SIDE;
				for (int sd = -1; sd <= 1; sd += 2) {
					if (!s.kind && ((k & 1) ? sd < 0 : sd > 0)) continue;
					if (size < 0.5 && (s.kind ? (k & 1) ? sd < 0 : sd > 0 : (k & 2) != 0)) continue; // (a small town: half as many)
					VECTOR3 foot = p + side * (sd * (0.5 * s.width + 1.0));
					if (s.cls >= 0 && !(s.flags & 128) && (onStreet (foot) || (length (foot - rm.centre) < POST_RANGE + 300.0 && inRaised (foot)))) continue;
					VECTOR3 lamp = foot + up * (s.kind ? 11.0 : 8.5) - side * (sd * 1.5); // (on its arm over the road)
					VECTOR3 r = lamp - rm.centre;
					rm.lamps.insert (rm.lamps.end(), { (float)r.x, (float)r.y, (float)r.z, led });
					if (length (r) < POST_RANGE) {
						BInst b{};
						VECTOR3 z = side * (double)sd, x = crossp (up, z), q = foot - rm.centre;
						for (int i = 0; i < 3; i++) b.row[i*4] = (float)x.data[i], b.row[i*4+1] = (float)up.data[i], b.row[i*4+2] = (float)z.data[i], b.row[i*4+3] = (float)q.data[i];
						b.dim[0] = b.dim[1] = 0.2f, b.dim[2] = s.kind ? 11.0f : 8.5f;
						b.prm[0] = 3.0f;
						b.bits[0] = 1u, b.bits[1] = (uint32_t)(led * 255.0f);
						rm.posts.push_back (b);
					}
					Pool pl{ foot - side * (sd * 2.5), led };
					if (warm) pl.k = (float)(s.kind ? LAMP_MAIN : LAMP_SIDE), pl.rad = (float)(s.kind ? LAMP_POOL : LAMP_POOL_SIDE);
					else if (s.cls >= 0) pl.k = (float)((s.cls < 2 ? 0.45 : s.kind ? 0.32 : 0.22) * (size + (1.0 - size) * (s.kind ? 0.7 : 0.5))); // (America: some 10 lx under a main street's lamps, 6 on a side street; in a small town 7 and 3.5)
					pools.push_back (pl);
				}
			}
		}
		for (const CITYPROP &q : props) { // the car parks' lamps
			if (q.kind != CITYPROP_LAMP) continue;
			VECTOR3 up = unit (q.pos), z = unit (q.fwd - up * dotp (q.fwd, up)), x = crossp (up, z), f = q.pos - rm.centre, r = f + up * q.height - z * 1.5;
			rm.lamps.insert (rm.lamps.end (), { (float)r.x, (float)r.y, (float)r.z, warm ? LED_MAIN : 1.0f });
			pools.push_back ({ q.pos - z * 1.5, warm ? LED_MAIN : 1.0f, warm ? (float)LAMP_LOT : (float)(us ? 0.25 + 0.15 * townSize (q.pos) : 0.6) });
			if (length (f) > POST_RANGE) continue;
			BInst b{};
			for (int i = 0; i < 3; i++) b.row[i*4] = (float)x.data[i], b.row[i*4+1] = (float)up.data[i], b.row[i*4+2] = (float)z.data[i], b.row[i*4+3] = (float)f.data[i];
			b.dim[0] = b.dim[1] = 0.2f, b.dim[2] = (float)q.height, b.prm[0] = 3.0f, b.bits[0] = 1u, b.bits[1] = warm ? (uint32_t)(LED_MAIN * 255.0f) : 255u;
			rm.posts.push_back (b);
		}
		// the towers' red lights (with the far buildings: CityFar has them all)
		if (reds) {
			std::vector<Kit::Tower> tw;
			std::vector<Kit::RedLamp> red;
			for (const CellPtr &c : cl)
				for (const Inst &x : c->inst)
					if (length (x.pos - rm.centre) <= 20e3) Kit::RedTower (x.shape, x.bi, x.pos - rm.centre, tw);
			Kit::RedLights (tw, red);
			for (const Kit::RedLamp &r : red) rm.lamps.insert (rm.lamps.end (), { (float)r.pos.x, (float)r.pos.y, (float)r.pos.z, r.look });
		}
		// the coarse level: asphalt (r) and the pavement beside it (g),
		// antialiased; the lamps' light (b) and its share of LED light (a)
		const size_t NN = (size_t)ROAD_N * ROAD_N;
		{
			Plane &out = rm.coarse;
			out.assign (NN * 4 * 2, 0);
			double px = ROAD_COARSE / ROAD_N;
			for (const Seg &s : segs) {
				VECTOR3 da = s.a - rm.centre, db = s.b - rm.centre;
				double ax = dotp (da, rm.X) / px + 0.5 * ROAD_N, ay = dotp (da, rm.Y) / px + 0.5 * ROAD_N;
				double bx = dotp (db, rm.X) / px + 0.5 * ROAD_N, by = dotp (db, rm.Y) / px + 0.5 * ROAD_N;
				// (bridges too: from high up their decks are gone)
				const bool rail = s.cls >= 12;
				if (s.cls == 14) continue;
				double hw = 0.5 * s.width / px, walk = (s.cls >= 0 ? s.walk : s.kind ? WALK_AVENUE : WALK_STREET) / px;
				double ext = hw + walk + 1.0;
				int x0 = std::max (0, (int)floor (std::min (ax, bx) - ext)), x1 = std::min (ROAD_N - 1, (int)ceil (std::max (ax, bx) + ext));
				int y0 = std::max (0, (int)floor (std::min (ay, by) - ext)), y1 = std::min (ROAD_N - 1, (int)ceil (std::max (ay, by) + ext));
				if (x0 > x1 || y0 > y1) continue;
				double ux = bx - ax, uy = by - ay, l2 = ux * ux + uy * uy;
				for (int y = y0; y <= y1; y++)
					for (int x = x0; x <= x1; x++) {
						double qx = x + 0.5 - ax, qy = y + 0.5 - ay;
						const double t_ = l2 > 0.0 ? (qx * ux + qy * uy) / l2 : 0.0, t = std::clamp (t_, 0.0, 1.0);
						if ((t_ < 0.0 && s.ja > city::KERB_CUT) || (t_ > 1.0 && s.jb > city::KERB_CUT)) continue; // (cut off at a player's base)
						double dx = qx - t * ux, dy = qy - t * uy, d = sqrt (dx * dx + dy * dy);
						uint8_t *p = &out[((size_t)y * ROAD_N + x) * 4];
						double r = std::clamp (hw - d + 0.5, 0.0, 1.0), g = std::clamp (hw + walk - d + 0.5, 0.0, 1.0);
						if (rail) g = 0.7 * r, r = 0.0;
						p[0] = std::max (p[0], (uint8_t)(r * 255.0 + 0.5));
						p[1] = std::max (p[1], (uint8_t)(g * 255.0 + 0.5));
					}
			}
			// pools of light
			std::vector<float> light (NN * 2, 0.0f);
			for (const Pool &pl : pools) {
				const double rad = pl.rad / px;
				VECTOR3 d = pl.p - rm.centre;
				double cx = dotp (d, rm.X) / px + 0.5 * ROAD_N, cy = dotp (d, rm.Y) / px + 0.5 * ROAD_N;
				int x0 = std::max (0, (int)floor (cx - rad)), x1 = std::min (ROAD_N - 1, (int)ceil (cx + rad));
				int y0 = std::max (0, (int)floor (cy - rad)), y1 = std::min (ROAD_N - 1, (int)ceil (cy + rad));
				for (int y = y0; y <= y1; y++)
					for (int x = x0; x <= x1; x++) {
						double qx = (x + 0.5 - cx) / rad, qy = (y + 0.5 - cy) / rad, q2 = qx * qx + qy * qy;
						if (q2 >= 1.0) continue;
						double b = 1.0 + q2 * 6.0; // (12 m: a quarter)
						float f = pl.k * (float)((1.0 - q2) / (b * b)), *l = &light[((size_t)y * ROAD_N + x) * 2];
						if (warm) f *= f; // (their squares: a boulevard's carriageways and a quay's roads side by side, each with its lamps, are little brighter than one street)
						l[0] += f, l[1] += f * pl.led;
					}
			}
			float most = 0.7f; // (the limit of their sum: 20 lx, of a small town 10)
			for (size_t i = 0; i < NN; i++) {
				if (us && i % 64 == 0) {
					const double k = townSize (rm.centre + rm.X * (((double)(i % ROAD_N) + 32.0 - 0.5 * ROAD_N) * px) + rm.Y * (((double)(i / ROAD_N) - 0.5 * ROAD_N) * px));
					most = (float)(0.35 + 0.35 * k);
				}
				float l = light[i*2];
				if (l <= 0.0f) continue;
				const float led = light[i*2+1] / l;
				if (warm) l = sqrtf (l);
				const float sum = warm ? l / sqrtf (1.0f + l * l * (float)(LAMP_LUX * LAMP_LUX / (LAMP_SUM * LAMP_SUM))) : std::min (1.0f, l / sqrtf (1.0f + l * l / (most * most)));
				out[i*4+2] = (uint8_t)(sum * 255.0f + 0.5f);
				out[i*4+3] = (uint8_t)(led * 255.0f + 0.5f);
			}
			// the roofs (colour times cover, cover): each texel by 3 x 3 points
			uint8_t *roof = out.data() + NN * 4;
			for (const CellPtr &c : cl)
				for (const Inst &x : c->inst) {
					VECTOR3 d = x.pos - rm.centre;
					double cx = dotp (d, rm.X) / px + 0.5 * ROAD_N, cy = dotp (d, rm.Y) / px + 0.5 * ROAD_N;
					const float *w = x.bi.row;
					VECTOR3 ex = _V(w[0], w[4], w[8]), ez = _V(w[2], w[6], w[10]);
					double exx = dotp (ex, rm.X), exy = dotp (ex, rm.Y), ezx = dotp (ez, rm.X), ezy = dotp (ez, rm.Y);
					double hw = 0.5 * x.bi.dim[0] / px, hd = 0.5 * x.bi.dim[1] / px;
					double rx = fabs (exx) * hw + fabs (ezx) * hd, ry = fabs (exy) * hw + fabs (ezy) * hd;
					int x0 = std::max (0, (int)floor (cx - rx)), x1 = std::min (ROAD_N - 1, (int)floor (cx + rx));
					int y0 = std::max (0, (int)floor (cy - ry)), y1 = std::min (ROAD_N - 1, (int)floor (cy + ry));
					if (x0 > x1 || y0 > y1) continue;
					float col[4];
					kt->RoofColour (x.shape, x.bi, col);
					col[3] = 1.0f;
					for (int yy = y0; yy <= y1; yy++)
						for (int xx = x0; xx <= x1; xx++) {
							int n = 0;
							for (int k = 0; k < 9; k++) {
								double qx = xx + (k % 3 + 0.5) / 3.0 - cx, qy = yy + (k / 3 + 0.5) / 3.0 - cy;
								if (fabs (qx * exx + qy * exy) <= hw && fabs (qx * ezx + qy * ezy) <= hd) n++;
							}
							if (!n) continue;
							uint8_t *p = &roof[((size_t)yy * ROAD_N + xx) * 4];
							for (int i = 0; i < 4; i++) p[i] = (uint8_t)std::min (255.0f, p[i] + col[i] * n * (255.0f / 9.0f) + 0.5f);
						}
				}
		}
		// the far map: the streets a texel wide at least, then averaged over
		// 5 x 5 texels (120 m): the share of streets about, built-up ground
		{
			const int N = FAR_N;
			double px = ROAD_FAR / N;
			std::vector<float> cov ((size_t)N * N, 0.0f);
			for (const Seg &s : segs) {
				if (s.cls >= 7 || (s.cls >= 0 && (s.flags & 16))) continue; // (not service roads, rails, roads out of the town)
				VECTOR3 da = s.a - rm.centre, db = s.b - rm.centre;
				double ax = dotp (da, rm.X) / px + 0.5 * N, ay = dotp (da, rm.Y) / px + 0.5 * N;
				double bx = dotp (db, rm.X) / px + 0.5 * N, by = dotp (db, rm.Y) / px + 0.5 * N;
				double l = std::hypot (bx - ax, by - ay);
				int n = std::max (1, (int)ceil (l * 2.0));
				for (int k = 0; k <= n; k++) {
					int x = (int)(ax + (bx - ax) * k / n), y = (int)(ay + (by - ay) * k / n);
					if (x >= 0 && x < N && y >= 0 && y < N) cov[(size_t)y * N + x] = 1.0f;
				}
			}
			// (the roofs' mean colour, over all of it)
			double sum[4] = { 0.0, 0.0, 0.0, 0.0 };
			for (size_t i = NN; i < 2 * NN; i++) for (int k = 0; k < 4; k++) sum[k] += rm.coarse[i*4+k];
			uint8_t mean[3];
			for (int k = 0; k < 3; k++) mean[k] = (uint8_t)std::min (255.0, sum[3] > 0.0 ? sum[k] / sum[3] * 255.0 + 0.5 : 60.0);
			rm.far.assign ((size_t)N * N * 4, 0);
			const int B = 2;
			std::vector<float> rows ((size_t)N * N, 0.0f);
			for (int y = 0; y < N; y++) // (box filter: rows, then columns)
				for (int x = 0; x < N; x++) {
					float s = 0.0f;
					for (int k = -B; k <= B; k++) { int xx = x + k; if (xx >= 0 && xx < N) s += cov[(size_t)y * N + xx]; }
					rows[(size_t)y * N + x] = s;
				}
			for (int y = 0; y < N; y++)
				for (int x = 0; x < N; x++) {
					float s = 0.0f;
					for (int k = -B; k <= B; k++) { int yy = y + k; if (yy >= 0 && yy < N) s += rows[(size_t)yy * N + x]; }
					uint8_t *p = &rm.far[((size_t)y * N + x) * 4];
					p[0] = (uint8_t)std::min (255.0f, s / ((2 * B + 1) * (2 * B + 1)) * 255.0f + 0.5f);
					p[2] = mean[1], p[3] = us ? (uint8_t)(255.0 * townSize (rm.centre + rm.X * ((x + 0.5 - 0.5 * N) * px) + rm.Y * ((y + 0.5 - 0.5 * N) * px)) + 0.5) : 255; // (a: how large the town is)
				}
			// (g: the town's glow, its streets within some 500 m: soft, over parks and wild ground too)
			std::vector<float> a ((size_t)N * N), b ((size_t)N * N);
			for (size_t i = 0; i < a.size (); i++) a[i] = rm.far[i*4];
			const int W = 9;
			for (int pass = 0; pass < 6; pass++) { // (each turns it)
				for (int y = 0; y < N; y++) {
					const float *r = &a[(size_t)y * N];
					float s = 0.0f;
					for (int x = 0; x < W; x++) s += r[x];
					for (int x = 0; x < N; x++) {
						if (x + W < N) s += r[x + W];
						if (x - W - 1 >= 0) s -= r[x - W - 1];
						b[(size_t)x * N + y] = s / (2 * W + 1);
					}
				}
				a.swap (b);
			}
			for (size_t i = 0; i < a.size (); i++) rm.far[i*4+1] = (uint8_t)std::clamp (a[i] * 2.0f + 0.5f, 0.0f, 255.0f);
		}
		rm.nPost = (uint32_t)rm.posts.size ();
		// the dressing: in batches, the near ones first (they cast shadows), farther ones by sectors
		const int NS = 8;
		const int KIND[] = { S_CAR, S_PLAIN, S_TRUCK, S_SIGN, S_POLE }, NK = 5;
		std::vector<BInst> part[(NS + 1) * NK];
		uint32_t nProp = 0;
		for (const CITYPROP &q : props) {
			if (q.kind > CITYPROP_HEDGE && (q.kind < CITYPROP_CONTAINER || q.kind > CITYPROP_POLE)) continue; // (flat ones)
			const double d = length (q.pos - anchor);
			BInst b{};
			float reach;
			const int kd = (int)(std::find (KIND, KIND + NK, kt->MakeProp (q, b, reach)) - KIND);
			if (d > reach + MOVE) continue;
			const VECTOR3 r = q.pos - rm.centre, ra = q.pos - anchor;
			for (int i = 0; i < 3; i++) b.row[i*4+3] = (float)r.data[i] - b.row[i*4+1] * b.prm[1];
			const int k = d < PROP_SHADOW ? 0 : 1 + std::min (NS - 1, (int)((atan2 (dotp (ra, rm.Y), dotp (ra, rm.X)) / PI2 + 0.5) * NS));
			part[kd * (NS + 1) + k].push_back (b);
			nProp++;
		}
		for (int k = 0; k < NK * (NS + 1); k++) {
			if (part[k].empty ()) continue;
			VECTOR3 lo = _V(1e30, 1e30, 1e30), hi = lo * -1.0;
			for (const BInst &b : part[k]) for (int i = 0; i < 3; i++) lo.data[i] = std::min (lo.data[i], (double)b.row[i*4+3]), hi.data[i] = std::max (hi.data[i], (double)b.row[i*4+3]);
			rm.dress.push_back ({ (uint32_t)rm.posts.size (), (uint32_t)part[k].size (), KIND[k / (NS + 1)], (lo + hi) * 0.5, 0.5 * length (hi - lo) + 20.0 });
			if (k % (NS + 1) == 0) rm.nShadow |= (uint64_t)1 << (rm.dress.size () - 1);
			rm.posts.insert (rm.posts.end (), part[k].begin (), part[k].end ());
		}
		static const bool profile = getenv ("ORBITER_VK_PROFILE") && atoi (getenv ("ORBITER_VK_PROFILE"));
		if (profile) oapiWriteLogV ("VulkanClient: city maps: %zu streets, %zu lamps, %u posts, %u of %zu props, size %.2f, %.0f ms", segs.size (), rm.lamps.size () / 4, rm.nPost, nProp, props.size (), townSize (rm.centre),
			std::chrono::duration<double> (std::chrono::steady_clock::now () - tj).count () * 1e3);
		return rm;
	});
}

void Field::DropStage ()
{
	if (stageJob.valid ()) stageJob.get ();
	vkc::Context *ctx = scene->Client()->Ctx();
	for (vkc::Buffer &b : roadStage) if (b.buffer) {
		vkc::Buffer o = b;
		ctx->DeferDestroy ([ctx, o]() mutable { ctx->DestroyBuffer (o); });
		b = {};
	}
}

void Field::FinishRoads ()
{
	if (!roadUp) {
		if (!roadJob.valid()) {
			if (roadWaiting && frame >= roadUsed + 4) StartRoads (set.anchor);
			else if (roadStage[0].buffer && !build.active && frame > roadUsed + 600) DropStage (); // (the camera stays)
			return;
		}
		if (roadJob.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return;
		RoadMap m = roadJob.get ();
		roadUsed = frame;
		if (roadStale) { // (the field was released while it ran: not uploaded; the set, if there is one by now, gets its own)
			roadStale = false;
			return;
		}
		roadUp = std::make_unique<RoadMap> (std::move (m));
	}
	Step step (!lampNew.buffer ? "lamps' buffer" : !roadNew[2] ? "map upload" : "map taken");
	TextureManager *tm = scene->Client()->TexMgr();
	vkc::Context *ctx = scene->Client()->Ctx();
	// a texture a frame, the lamps' buffer meanwhile on a thread, then all taken together
	RoadMap &rm = *roadUp;
	roadUsed = frame;
	const size_t nl = rm.lamps.size() * sizeof(float), np = rm.posts.size() * sizeof(BInst);
	if (nl + np && !lampNew.buffer) {
		lampNew = ctx->CreateBuffer (nl + np, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
		lampCopy = std::async (std::launch::async, [to = (char*)lampNew.mapped, r = roadUp.get (), nl, np]() {
			if (nl) memcpy (to, r->lamps.data(), nl);
			if (np) memcpy (to + nl, r->posts.data(), np);
			std::vector<float> ().swap (r->lamps);
			std::vector<BInst> ().swap (r->posts);
		});
		lampCountNew = (uint32_t)(nl / (4 * sizeof(float)));
		return;
	}
	static const int ORDER[5] = { 0, 1, 3, 4, 2 };
	for (int i : ORDER) {
		if (roadNew[i] || (i == 4 && rm.wide.empty ())) continue;
		roadNew[i] = i == 2 ? tm->CreateRGBAStaged (FAR_N, FAR_N, roadStage[i]) : tm->CreateRGBAStaged (ROAD_N, i == 1 ? 2 * ROAD_N : ROAD_N, roadStage[i]);
		return;
	}
	if (lampCopy.valid () && lampCopy.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return;
	if (lampCopy.valid ()) lampCopy.get ();
	for (int i = 0; i < 5; i++) {
		if (VkTexture *t = roadTex[i]) ctx->DeferDestroy ([tm, t]() { tm->Release (t); });
		roadTex[i] = roadNew[i], roadNew[i] = nullptr;
	}
	scene->SetCityMap (roadTex, hPlanet, rm.centre, rm.X, rm.Y, ROAD_FINE, ROAD_COARSE, ROAD_FAR, rm.gardens ? 3 : rm.quays ? 2 : 1);
	// the lamps
	if (lampBuf.buffer) {
		vkc::Buffer old = lampBuf;
		ctx->DeferDestroy ([ctx, old]() mutable { ctx->DestroyBuffer (old); });
	}
	lampBuf = lampNew, lampNew = {};
	lampCount = lampBuf.buffer ? lampCountNew : 0, postCount = rm.nPost;
	dress = rm.dress, dressShadow = rm.nShadow;
	lampCentre = rm.centre;
	roadUp.reset ();
}

void Field::Render (RenderPass pass)
{
	if (!active || scene->InProbe ()) return;
	MATRIX3 Rp;
	oapiGetRotationMatrix (hPlanet, &Rp);
	VECTOR3 gp, sp = _V(1, 0, 0), cam = scene->CameraPos ();
	oapiGetGlobalPos (hPlanet, &gp);
	if (scene->Sun ()) oapiGetGlobalPos (scene->Sun (), &sp);
	VECTOR3 sun = unit (tmul (Rp, sp - gp)); // (planet frame)
	if (pass == RenderPass::Transparent) {
		// (the street lamps fade out with the procedural city: the night light texture takes over)
		double x = std::clamp ((camAlt - FADE_LO) / (FADE_HI - FADE_LO), 0.0, 1.0);
		float p = (float)(1.0 - x * x * (3.0 - 2.0 * x));
		if (lampCount && p > 0.0f) {
			Mat4 fv = scene->View () * Mat4::FromRotTrans (Rp, gp + mul (Rp, lampCentre) - cam);
			scene->DrawLamps (lampBuf.buffer, lampCount, fv, lampCentre, sun, LAMP_FADE, LAMP_RANGE, LAMP_SIZE, LAMP_GLOW * p);
		}
		if (far && p > 0.0f) far->DrawRed (Rp, gp, cam, sun, LAMP_FADE, LAMP_RANGE, LAMP_SIZE, LAMP_GLOW * p);
		return;
	}
	if (far) {
		const VECTOR3 P = tmul (Rp, cam - gp);
		const double dl = atan2 (P.z, P.x) - atan2 (sun.z, sun.x), was = scene->ObjectLight ();
		scene->Sunlight (gp + mul (Rp, unit (P) * (length (P) - camAlt + 30.0)));
		far->Render (pass, Rp, gp, cam, (float)fmod (12.0 + dl * 12.0 / PI + 48.0, 24.0));
		scene->SetObjectLight (was);
	}
	if (!set.id || set.batches.empty() || camAlt >= TALL_HI + (far ? 200.0 : 0.0)) return; // (the buildings' own fade, building.vert, has them gone by then; with the far ones the bridges' reach)
	// the local (solar) time at the anchor [h]: east of the subsolar point, later
	double dl = atan2 (set.anchor.z, set.anchor.x) - atan2 (sun.z, sun.x);
	double hour = fmod (12.0 + dl * 12.0 / PI + 48.0, 24.0);
	// (the sunlight here: without this it was that of the object drawn before, a ship in the
	// Earth's shadow, say, and the city stood in skylight alone at noon)
	const double before = scene->ObjectLight ();
	scene->Sunlight (gp + mul (Rp, set.anchor + unit (set.anchor) * 30.0));
	Mat4 fv = scene->View () * Mat4::FromRotTrans (Rp, gp + mul (Rp, set.anchor) - cam);
	for (const Batch &b : set.batches) {
		if (!scene->SphereInView (gp + mul (Rp, set.anchor + b.centre) - cam, b.radius)) continue;
		const Kit::Range &r = kit->Indices (b.shape);
		scene->DrawBuildings (kit->VertexBuffer(), kit->IndexBuffer(), r.first, r.count, set.buf.buffer,
			(VkDeviceSize)b.first * Scene::BUILDING_INSTANCE, b.count, pass, fv, kit->Set(), (float)hour);
	}
	// the lamps' posts, the cars, the fences and hedges
	const VkDeviceSize ofs = (VkDeviceSize)lampCount * 4 * sizeof(float);
	Mat4 lv = scene->View () * Mat4::FromRotTrans (Rp, gp + mul (Rp, lampCentre) - cam);
	if (postCount) {
		const Kit::Range &r = kit->Indices (S_LAMP);
		scene->DrawBuildings (kit->VertexBuffer(), kit->IndexBuffer(), r.first, r.count, lampBuf.buffer, ofs, postCount, pass, lv, kit->Set(), (float)hour);
	}
	if (camAlt < 1500.0) for (const Batch &b : dress) {
		if (!scene->SphereInView (gp + mul (Rp, lampCentre + b.centre) - cam, b.radius)) continue;
		const Kit::Range &r = kit->Indices (b.shape);
		scene->DrawBuildings (kit->VertexBuffer(), kit->IndexBuffer(), r.first, r.count, lampBuf.buffer, ofs + (VkDeviceSize)b.first * sizeof(BInst), b.count, pass, lv, kit->Set(), (float)hour);
	}
	scene->SetObjectLight (before);
	if (pass == RenderPass::Depth)
		for (auto &r : rtThis) scene->AddMeshRT (box.get (), scene->View () * r.first, false, r.second.data ());
}

void Field::RenderShadow (ShadowMap &sm)
{
	if (!active || !set.id || set.shadow.empty() || camAlt >= TALL_HI) return;
	MATRIX3 Rp;
	oapiGetRotationMatrix (hPlanet, &Rp);
	VECTOR3 gp;
	oapiGetGlobalPos (hPlanet, &gp);
	for (const Batch &b : set.shadow) {
		const Kit::Range &r = kit->Indices (b.shape);
		sm.DrawBuildings (kit->VertexBuffer(), kit->IndexBuffer(), r.first, r.count, set.buf.buffer,
			(VkDeviceSize)b.first * Scene::BUILDING_INSTANCE, b.count, Rp, gp + mul (Rp, set.anchor), (float)camAlt);
	}
	// (the dressing near)
	for (size_t k = 0; k < dress.size (); k++) if (dressShadow >> k & 1) {
		const Kit::Range &r = kit->Indices (dress[k].shape);
		sm.DrawBuildings (kit->VertexBuffer(), kit->IndexBuffer(), r.first, r.count, lampBuf.buffer, (VkDeviceSize)lampCount * 4 * sizeof(float) + (VkDeviceSize)dress[k].first * sizeof(BInst), dress[k].count, Rp, gp + mul (Rp, lampCentre), (float)camAlt);
	}
}

} // namespace vkcity
