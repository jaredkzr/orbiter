// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "CityFar.h"
#include "VulkanClient.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace vkcity {

namespace {

	const int SIDE = 4;                  // cells along a tile's side
	const double HIGH = 35.0;            // [m] the high ones: all drawn, however far
	double ALL_RANGE = 21000.0;          // [m] tiles with all their buildings
	double HIGH_RANGE = 40000.0;         // [m] ... with the high ones
	const double KEEP = 1.3;             // (kept so many times as far)
	const double REPLAN = 400.0;         // [m]
	const double GONE_LO = 13000.0, GONE_HI = 17000.0; // [m] altitude: thinning out to none
	double PIXELS = 3.2;                 // a house of 12 m drawn no smaller than so many pixels: fewer, wider ones beyond

	double Env (const char *name, double v) { const char *e = getenv (name); return e && *e ? atof (e) : v; }
	inline uint64_t Key (int tr, int tc) { return ((uint64_t)(uint32_t)tr << 32) | (uint32_t)tc; }
	inline uint32_t Mix (uint32_t h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; return h ^ (h >> 16); }
	inline double Smooth (double a, double b, double x) { double t = std::clamp ((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }
	uint32_t Pack (const float c[3])
	{
		auto q = [](float x, int m) { return (uint32_t)std::clamp ((int)std::lround (sqrtf (std::clamp (x, 0.0f, 1.0f)) * m), 0, m); };
		return (q (c[0], 31) << 11) | (q (c[1], 63) << 5) | q (c[2], 31);
	}
	/// what a box shows by night (cityfar.frag), in the last bits of its colours' green
	uint32_t Lights (const BInst &bi, float h)
	{
		const uint32_t win = (bi.bits[0] >> 16) & 15u;
		const bool office = (win >= 5 && win <= 7) || win == 15; // (building.frag WS_)
		uint32_t look = office ? 1u : win == 8 || win == 12 || win == 14 ? 2u : 0u;
		if (h > 70.0f) { // (a tower's floodlit crown, as building.frag has it: its Rnd (ivec2(1), seed, 81u))
			auto hash = [](uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); };
			const float r = (float)hash (1u ^ hash (1u ^ hash ((bi.bits[1] >> 16) ^ 81u))) * (1.0f / 4294967296.0f);
			look = r < 0.18f ? 1u : r < 0.27f ? 3u : office ? 0u : 2u;
		}
		return ((look & 1u) << 5) | ((look >> 1) << 21);
	}

} // namespace

bool FarField::Wanted ()
{
	static const bool on = !getenv ("ORBITER_VK_CITY_FAR") || atoi (getenv ("ORBITER_VK_CITY_FAR"));
	return on;
}

FarField::FarField (Scene *s, OBJHANDLE hp, const Kit *k): scene (s), ctx (s->Client()->Ctx()), hPlanet (hp), kit (k)
{
	R = oapiGetSize (hPlanet);
	cell = oapiCityCellSize (hPlanet);
	rows = std::max (1, (int)(PI * R / cell));
	oapiCityCells (hPlanet, _V(R,0,0), 0.0, nullptr, 0); // (the core made ready for threads: before that they get nothing)
	ALL_RANGE = Env ("ORBITER_VK_CITY_FAR_ALL", ALL_RANGE), HIGH_RANGE = Env ("ORBITER_VK_CITY_FAR_HIGH", HIGH_RANGE), PIXELS = Env ("ORBITER_VK_CITY_FAR_PX", PIXELS);
	// (three sides, each with a first corner of its own: cityfar.glsl)
	const uint16_t idx[18] = { 1, 0, 4, 1, 5, 0, 2, 4, 0, 2, 0, 6, 3, 6, 0, 3, 0, 5 };
	ib = ctx->CreateDeviceBuffer (idx, sizeof(idx), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
	const int n = (int)Env ("ORBITER_VK_CITY_FAR_THREADS", std::clamp (std::thread::hardware_concurrency () / 3, 3u, 6u));
	for (int i = 0; i < n; i++) threads.emplace_back ([this] { Work (); });
}

FarField::~FarField ()
{
	{ std::lock_guard<std::mutex> lk (mtx); stop = true, jobs.clear (); }
	cv.notify_all ();
	for (auto &t : threads) t.join ();
	Clear ();
	vkc::Context *c = ctx;
	vkc::Buffer b = ib;
	ctx->DeferDestroy ([c, b]() mutable { c->DestroyBuffer (b); });
}

int FarField::Cols (int row) const { return std::max (1, (int)(PI2 * R * cos (-PI05 + (row + 0.5) * PI / rows) / cell)); } // (the core's grid, Cities.h)
int FarField::TileCols (int tr) const { return std::max (1, Cols (std::min (rows - 1, tr * SIDE + SIDE / 2)) / SIDE); }

VECTOR3 FarField::Centre (uint64_t key) const
{
	const int tr = (int)(key >> 32), tc = (int)(uint32_t)key;
	const double lat = -PI05 + (tr + 0.5) * SIDE * PI / rows, lng = -PI + (tc + 0.5) * PI2 / TileCols (tr);
	return _V(cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng)) * R;
}

void FarField::Drop (Tile &t)
{
	if (t.buf.buffer) {
		vkc::Context *c = ctx;
		vkc::Buffer b = t.buf;
		ctx->DeferDestroy ([c, b]() mutable { c->DestroyBuffer (b); });
	}
	t.buf = {}, t.n = t.nHigh = t.nRed = 0, t.kind = -1;
}

void FarField::Clear ()
{
	{
		std::lock_guard<std::mutex> lk (mtx);
		jobs.clear ();
		for (Done &d : done) Drop (d.tile);
		done.clear ();
	}
	for (auto &t : tiles) Drop (t.second);
	tiles.clear ();
	stale = true, epoch++;
}

void FarField::Hold (bool h)
{
	if (h == held) return; // (written here only)
	{ std::lock_guard<std::mutex> lk (mtx); held = h; }
	if (!h) cv.notify_all ();
}

void FarField::Changed (const std::vector<VECTOR3> &p, const std::vector<double> &r)
{
	{ // (those not in yet too: they may be of the ground as it was)
		std::lock_guard<std::mutex> lk (mtx);
		for (uint64_t k : making) tiles.try_emplace (k);
		for (const Done &d : done) tiles.try_emplace (d.job.key);
	}
	for (auto &t : tiles)
		for (size_t i = 0; i < p.size (); i++)
			if (length (Centre (t.first) - p[i]) < r[i] + 0.8 * SIDE * cell) { t.second.version++, t.second.redo = true, stale = true; break; }
}

/// (a worker) the nearest tile wanted, one after another
void FarField::Work ()
{
#ifdef __linux__
	setpriority (PRIO_PROCESS, (id_t)syscall (SYS_gettid), 8); // (behind the frame's threads and those of the near cells)
#endif
	std::unique_lock<std::mutex> lk (mtx);
	for (;;) {
		cv.wait (lk, [this] { return stop || (!held && !jobs.empty ()); });
		if (stop) return;
		Done d;
		d.job = jobs.back ();
		jobs.pop_back ();
		making.push_back (d.job.key);
		lk.unlock ();
		auto t0 = std::chrono::steady_clock::now ();
		Make (d.job, d.tile);
		d.ms = 1e3 * std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count ();
		lk.lock ();
		making.erase (std::find (making.begin (), making.end (), d.job.key));
		done.push_back (std::move (d));
	}
}

void FarField::Make (const Job &j, Tile &t) const
{
	const int tr = (int)(j.key >> 32), tc = (int)(uint32_t)j.key, ntc = TileCols (tr);
	std::vector<int> cl;
	for (int row = tr * SIDE; row < std::min (rows, (tr + 1) * SIDE); row++) { // (the cells whose middle is in it)
		const int nc = Cols (row);
		for (int c = (int)ceil ((double)tc / ntc * nc - 0.5), e = (int)ceil ((double)(tc + 1) / ntc * nc - 0.5); c < e; c++) cl.push_back (row), cl.push_back (((c % nc) + nc) % nc);
	}
	struct B { FarInst f; float h; uint32_t rnd; VECTOR3 p; };
	const VECTOR3 c = Centre (j.key);
	struct Ctx { const Kit *kit; std::vector<B> b; VECTOR3 E, U, N, c; std::vector<Kit::Tower> towers; } x;
	x.kit = kit, x.c = c;
	const VECTOR3 u = unit (c);
	const double cl_ = std::hypot (u.x, u.z);
	t.U = u, t.E = _V(-u.z / cl_, 0, u.x / cl_), t.N = _V(-u.y * u.x / cl_, cl_, -u.y * u.z / cl_);
	x.E = t.E, x.U = t.U, x.N = t.N;
	oapiCityMakeCells (hPlanet, cl.data (), (int)cl.size () / 2, j.kind ? HIGH : 0.0, [](const CITYBUILDING &b, void *cx) {
		if (b.kind == CITY_BRIDGE || b.kind == CITY_DECK) return;
		Ctx &x = *(Ctx*)cx;
		BInst bi;
		const int shape = x.kit->Make (b, bi, true);
		float wall[3], roof[3];
		x.kit->WallColour (bi, wall), x.kit->RoofColour (shape, bi, roof);
		B o;
		o.p = b.pos, o.h = bi.dim[2] + bi.dim[3];
		const bool pitched = shape == S_GABLE || shape == S_HIP || shape == S_SHED || shape == S_TERRACE || shape == S_PYRAMID;
		uint32_t qh = (uint32_t)std::clamp ((bi.dim[2] + (pitched ? 0.5f : 1.0f) * bi.dim[3]) * 4.0f + 0.5f, 1.0f, 4095.0f);
		if (o.h >= 10.0f && qh < 40u) qh = 40u; else if (o.h < 10.0f && qh >= 40u) qh = 39u; // (on its side of cityreach.glsl's limit)
		const VECTOR3 fx = _V(bi.row[0], bi.row[4], bi.row[8]);
		const double a = atan2 (dotp (fx, x.N), dotp (fx, x.E));
		const uint32_t qa = (uint32_t)((int)floor (a / PI * 256.0 + 0.5) & 255), cut = (bi.bits[1] >> 16) & 255u;
		auto len = [](float v) { return (uint32_t)std::clamp (v * 4.0f + 0.5f, 4.0f, 1023.0f); };
		o.f = { 0u, (qa << 16) | (cut << 24), len (bi.dim[0]) | (len (bi.dim[1]) << 10) | (qh << 20),
			((Pack (wall) | (Pack (roof) << 16)) & ~0x200020u) | Lights (bi, 0.25f * qh) };
		o.rnd = Mix (b.seed * 2654435761u + 77u);
		x.b.push_back (o);
		Kit::RedTower (shape, bi, b.pos - x.c, x.towers);
	}, &x);
	t.kind = j.kind;
	t.org = c;
	if (x.b.empty ()) return;
	double up = 0.0;
	for (const B &b : x.b) up += dotp (b.p - c, t.U);
	t.org = c + t.U * (up / x.b.size ());
	std::sort (x.b.begin (), x.b.end (), [](const B &a, const B &b) {
		const bool ha = a.h >= HIGH, hb = b.h >= HIGH;
		return ha != hb ? ha : ha ? a.h > b.h : a.rnd < b.rnd;
	});
	std::vector<Kit::RedLamp> red;
	Kit::RedLights (x.towers, red);
	t.n = (uint32_t)x.b.size ();
	t.buf = ctx->CreateBuffer (t.n * sizeof(FarInst) + red.size () * 4 * sizeof(float), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true, false, vkc::Context::CITYFAR);
	std::vector<FarInst> f;
	f.reserve (t.n);
	for (B &b : x.b) {
		const VECTOR3 r = b.p - t.org;
		auto q = [](double v) { return (uint32_t)std::clamp ((v + 1536.0) * (65535.0 / 3072.0) + 0.5, 0.0, 65535.0); };
		const double y = dotp (r, t.U);
		b.f.xz = q (dotp (r, t.E)) | (q (dotp (r, t.N)) << 16);
		b.f.yac |= (uint32_t)std::clamp ((y + 400.0) * 20.0 + 0.5, 0.0, 65535.0);
		if (b.h >= HIGH) t.nHigh++;
		t.radius = std::max (t.radius, length (r) + b.h + 60.0), t.top = std::max (t.top, b.h);
		f.push_back (b.f);
	}
	memcpy (t.buf.mapped, f.data (), f.size () * sizeof(FarInst));
	t.nRed = (uint32_t)red.size ();
	float *o = (float*)((FarInst*)t.buf.mapped + t.n);
	for (const Kit::RedLamp &r : red) { const VECTOR3 q = r.pos + c - t.org; *o++ = (float)q.x, *o++ = (float)q.y, *o++ = (float)q.z, *o++ = r.look; }
}

/// which tiles are to be made, the nearest first; those left behind go
void FarField::Plan (const VECTOR3 &P)
{
	planned = P, stale = turned = false;
	const VECTOR3 g = unit (P) * R;
	for (auto i = tiles.begin (); i != tiles.end (); )
		if (length (Centre (i->first) - g) > HIGH_RANGE * KEEP) Drop (i->second), i = tiles.erase (i); else ++i;
	const double lat = asin (std::clamp (g.y / R, -1.0, 1.0)), lng = atan2 (g.z, g.x), dt = SIDE * PI / rows;
	const int tr0 = (int)floor ((lat + PI05) / dt), m = (int)ceil (HIGH_RANGE / (SIDE * cell)) + 1;
	std::vector<Job> j;
	for (int tr = std::max (0, tr0 - m); tr <= std::min ((rows - 1) / SIDE, tr0 + m); tr++) {
		const int n = TileCols (tr), tc0 = (int)floor ((lng + PI) / PI2 * n), w = std::min (m, (n - 1) / 2);
		for (int k = -w; k <= w; k++) {
			const uint64_t key = Key (tr, ((tc0 + k) % n + n) % n);
			const VECTOR3 to = Centre (key) - g;
			const double d = length (to);
			if (d > HIGH_RANGE) continue;
			const int kind = d < ALL_RANGE ? 0 : 1;
			auto it = tiles.find (key);
			const unsigned v = it == tiles.end () ? 0 : it->second.version;
			if (it != tiles.end () && it->second.kind >= 0 && it->second.kind <= kind && !it->second.redo) continue;
			j.push_back ({ key, kind, v, epoch, d < 3000.0 || dotp (to, ahead) > 0.7 * d ? d : 3.0 * d }); // (what is in view first)
		}
	}
	std::sort (j.begin (), j.end (), [](const Job &a, const Job &b) { return a.d > b.d; });
	std::lock_guard<std::mutex> lk (mtx);
	for (uint64_t k : making) j.erase (std::remove_if (j.begin (), j.end (), [k](const Job &x) { return x.key == k; }), j.end ()); // (planned again when it is done, if it is not what is wanted)
	if (jobs.empty () && making.empty ()) t0 = std::chrono::steady_clock::now (), made = 0, msMade = 0.0;
	jobs.swap (j);
	if (!jobs.empty ()) cv.notify_all ();
}

void FarField::Prepare (const VECTOR3 &P_, double alt_, const VECTOR3 &look)
{
	P = P_, alt = alt_;
	VECTOR3 a = look - unit (P) * dotp (look, unit (P)); // (along the ground)
	a = length (a) > 0.05 ? unit (a) : _V(0, 0, 0);
	if (dotp (a, ahead) < 0.8 * length (ahead) || (length (a) > 0.0 && length (ahead) == 0.0)) ahead = a, turned = true;
	if (alt > GONE_HI + 3000.0) {
		bool any = !tiles.empty ();
		{ std::lock_guard<std::mutex> lk (mtx); any = any || !jobs.empty () || !done.empty (); } // (left again before the first were in: hundreds would be made for nothing)
		if (any) Clear ();
		return;
	}
	std::vector<Done> d;
	bool idle;
	{
		std::lock_guard<std::mutex> lk (mtx);
		d.swap (done);
		idle = jobs.empty () && making.empty ();
	}
	for (Done &x : d) {
		if (x.job.epoch != epoch) { Drop (x.tile), stale = true; continue; }
		Tile &t = tiles[x.job.key];
		const unsigned v = t.version;
		Drop (t);
		t = x.tile;
		t.version = v, t.redo = v != x.job.version; // (changed meanwhile)
		if (t.redo || t.kind) stale = true;
		made++, msMade += x.ms;
	}
	if (!d.empty () && idle) {
		static const bool profile = getenv ("ORBITER_VK_PROFILE") && atoi (getenv ("ORBITER_VK_PROFILE"));
		size_t n = 0, nh = 0;
		for (auto &t : tiles) n += t.second.n, nh += t.second.nHigh;
		if (profile) oapiWriteLogV ("VulkanClient: far city: %zu tiles, %zu buildings (%zu high), %.1f MB; %zu made in %.0f ms, %.0f ms of the threads", tiles.size (), n, nh, n * sizeof(FarInst) / 1048576.0,
			made, 1e3 * std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count (), msMade);
	}
	{ std::lock_guard<std::mutex> lk (mtx); if (turned && jobs.empty ()) turned = false; }
	if (stale || turned || length (unit (P) * R - unit (planned) * R) > REPLAN) Plan (P);
}

void FarField::DrawRed (const MATRIX3 &Rp, const VECTOR3 &gp, const VECTOR3 &cam, const VECTOR3 &sun, float fadeFrom, float range, float halfSize, float bright)
{
	for (auto &it : tiles) {
		const Tile &t = it.second;
		if (!t.nRed) continue;
		const VECTOR3 rel = gp + mul (Rp, t.org) - cam;
		if (length (rel) - t.radius > range / 0.6 || !scene->SphereInView (rel, t.radius)) continue; // (0.6: lamp.vert)
		scene->DrawLamps (t.buf.buffer, t.nRed, scene->View () * Mat4::FromRotTrans (Rp, rel), t.org, sun, fadeFrom, range, halfSize, bright, t.n * sizeof(FarInst));
	}
}

void FarField::Render (RenderPass pass, const MATRIX3 &Rp, const VECTOR3 &gp, const VECTOR3 &cam, float hour)
{
	const double stay = 1.0 - Smooth (GONE_LO, GONE_HI, alt), full = scene->PixPerRad () * 12.0 / PIXELS; // [m] (to there all are drawn)
	if (stay <= 0.0) return;
	size_t drawn = 0;
	for (auto &it : tiles) {
		const Tile &t = it.second;
		if (!t.n) continue;
		const VECTOR3 rel = gp + mul (Rp, t.org) - cam;
		if (!scene->SphereInView (rel, t.radius)) continue;
		const double d = std::max (length (rel) - 0.5 * SIDE * cell, 100.0), f = std::min (1.0, full * full / (d * d)), low = t.n - t.nHigh;
		const double end = stay * (1.0 - Smooth (0.6 * ALL_RANGE, 0.93 * ALL_RANGE, length (unit (P) * R - unit (t.org) * R))), most = f * end * low; // (fewer and fewer towards the end)
		const double ramp = 0.15 * std::min (1.0, (1.0 - f * end) / 0.15); // (the share of the last ones that shrink away)
		const uint32_t m = std::min (t.n - t.nHigh, (uint32_t)ceil (most)), high = (uint32_t)ceil (stay * t.nHigh);
		const float thin[4] = { (float)(f * end < 1.0 ? most : low + 1.0), (float)std::max (ramp * most, 1.0), (float)(1.0 / sqrt (f * (1.0 - 0.667 * ramp))), (float)t.nHigh };
		MATRIX3 F = { t.E.x, t.U.x, t.N.x, t.E.y, t.U.y, t.N.y, t.E.z, t.U.z, t.N.z };
		scene->DrawFarBuildings (ib.buffer, t.buf.buffer, stay < 1.0 && !m ? high : t.nHigh + m, pass, scene->View () * Mat4::FromRotTrans (mul (Rp, F), rel), thin, hour);
		drawn += t.nHigh + m;
	}
	static const bool profile = getenv ("ORBITER_VK_PROFILE") && atoi (getenv ("ORBITER_VK_PROFILE"));
	static int nth = 0;
	if (profile && pass == RenderPass::Opaque && nth++ % 300 == 0) oapiWriteLogV ("VulkanClient: far city: %zu drawn", drawn);
}

} // namespace vkcity
