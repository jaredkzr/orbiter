// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Cities with a map file (a part of Cities.cpp; CityOsm.h): our buildings
// along the real streets.
//
// A walk along the streets round a block is cut into fronts at its corners;
// a front into lots, each with a building of the district's kind: closed
// rows (Paris), houses on lawns, stores behind car parks, sheds, towers. A
// building stands only where it is clear of every way, of water, parks and
// of those before it. What the generator makes of a block depends on the
// file, the block and the style alone. The dressing (trees, parked cars,
// fences, drives) goes with the lots: not obstacles, except the trees
// (GroundScatter).
// =======================================================================

struct CityMap::RealBlock { std::vector<Building> b; std::vector<Prop> p; };

namespace {
	const double RIVER_DEPTH = 4.6, POND_DEPTH = 0.7; // [m] the water below its banks
	const double SEA_WALL = 0.7;                      // [m] a city's ground this high over the sea at its edge ends in a wall
	const double STILL_WALL = 2.2;                    // [m] a still water's bank higher than this has a wall, where rivers have quays
	const double LIT_MIN = 0.06;     // night lights (Lights::Sample) under which a road is out of the town: no lamps

	struct Obb { P2 c, u; double w, d; };
	inline bool Apart (const Obb &a, const Obb &b, double in) // (a separating axis; in: they may overlap by so much)
	{
		P2 r = b.c - a.c, av{ -a.u.y, a.u.x }, bv{ -b.u.y, b.u.x };
		for (P2 x : { a.u, av, b.u, bv }) {
			double e = 0.5 * (a.w * fabs (Dot (a.u, x)) + a.d * fabs (Dot (av, x)) + b.w * fabs (Dot (b.u, x)) + b.d * fabs (Dot (bv, x)));
			if (fabs (Dot (r, x)) > e - in) return true;
		}
		return false;
	}
	/// distance of a box from a segment
	double BoxSeg (const Obb &o, P2 a, P2 b)
	{
		P2 v{ -o.u.y, o.u.x };
		a = a - o.c, b = b - o.c;
		P2 p{ Dot (a, o.u), Dot (a, v) }, q{ Dot (b, o.u), Dot (b, v) };
		const double hw = 0.5 * o.w, hd = 0.5 * o.d;
		double t0 = 0.0, t1 = 1.0;
		P2 d = q - p;
		auto clip = [&](double x, double dx, double h) {
			if (fabs (dx) < 1e-9) return fabs (x) <= h;
			double u = (-h - x) / dx, w = (h - x) / dx;
			if (u > w) std::swap (u, w);
			t0 = std::max (t0, u), t1 = std::min (t1, w);
			return t0 <= t1;
		};
		if (clip (p.x, d.x, hw) && clip (p.y, d.y, hd)) return 0.0;
		auto pt = [&](P2 z) { return std::hypot (std::max (fabs (z.x) - hw, 0.0), std::max (fabs (z.y) - hd, 0.0)); };
		double m = std::min (pt (p), pt (q)), l2 = std::max (1e-9, Dot (d, d));
		for (int k = 0; k < 4; k++) { P2 c{ k & 1 ? hw : -hw, k & 2 ? hd : -hd }; double t = std::clamp (Dot (c - p, d) / l2, 0.0, 1.0); m = std::min (m, Len (c - p - d * t)); }
		return m;
	}
}

namespace {
	/// A car park from o along ax (l) and ay (w): rows of bays head to head, 6.6 m between them, planted islands
	/// at the rows' ends and every so often. ok (p): cars may stand there; prop (kind, p, u, l, w, h, seed)
	template <class Ok, class Put> void CarPark (P2 o, P2 ax, P2 ay, double l, double w, double fill, uint64_t s, Ok ok, Put prop)
	{
		const double BAY = CITYPARK_BAY, DEEP = 5.2, MODULE = 17.0;
		if (w < 12.0 || l < 8.0) return;
		const int nm = (int)((w + 0.3) / MODULE); // (0: one row and its aisle)
		const double v0 = nm ? 0.5 * (w - nm * MODULE) : 0.5, end = l > 34.0 ? 6.4 : 0.8;
		const int n = (int)((l - 2.0 * end) / BAY);
		if (n < 2) return;
		const double x0 = 0.5 * (l - n * BAY);
		Rnd rp (Hash (s, 0x9a7c));
		const int every = 11 + (int)rp (0.0, 5.0);
		for (int row = 0; row <= nm; row++) {
			const bool two = nm && row > 0 && row < nm;
			if (!nm && row) break;
			const double head = v0 + row * MODULE, wide = two ? 2.0 * DEEP : DEEP, vc = two ? head : row == 0 ? head + 0.5 * DEEP : head - 0.5 * DEEP;
			auto at = [&](double i, double v) { return o + ax * (x0 + i * BAY) + ay * v; };
			int from = -1;
			for (int i = 0; i <= n; i++) {
				const bool isle = i < n && n >= 9 && (i == 0 || i == n - 1 || (n - i > 5 && i % every == 0));
				bool in = i < n && !isle;
				for (double e : { -0.42, 0.42 }) in = in && ok (at (i + 0.5, vc + e * wide));
				if (in && from < 0) from = i;
				if (!in && from >= 0) { prop (PROP_BAYS, at (0.5 * (from + i), vc), ax, (i - from) * BAY, wide, 0.0, Hash (s, row * 1000 + from)); from = -1; }
				Rnd r (Hash (Hash (s, 0x15 + row), i));
				if (isle && ok (at (i + 0.5, vc - 0.42 * wide)) && ok (at (i + 0.5, vc + 0.42 * wide))) {
					prop (PROP_ISLAND, at (i + 0.5, vc), ax, BAY - 0.5, wide - 0.7, 0.0, r.s);
					const bool lamp = two && (i / every) % 2 == (row & 1);
					if (lamp) prop (PROP_LAMP, at (i + 0.5, vc), row & 2 ? ax : ax * -1.0, 0.2, 0.2, 9.5, r.s);
					for (int k = 0; k < (two ? 2 : 1); k++) if (r () < 0.75) prop (PROP_TREE, at (i + 0.5, two ? vc + (k ? 0.27 : -0.27) * wide : vc), ax, 0.0, 0.0, r (4.0, 8.0), Hash (r.s, k));
				}
				if (!in) continue;
				for (int k = 0; k < (two ? 2 : 1); k++) {
					const double near = 0.7 + 0.6 * (double)i / n; // (fuller towards one end)
					if (r () > fill * near) { r (), r (), r (), r (), r (); continue; }
					double v = two ? vc + (k ? 0.5 : -0.5) * DEEP : vc;
					P2 p = at (i + 0.5 + r (-0.05, 0.05), v + r (-0.25, 0.25));
					P2 f = r () < 0.7 ? ay : ay * -1.0;
					double cl = r (3.9, 5.2), cw = r (1.74, 1.95);
					prop (PROP_CAR, p, f, cl, cw, 1.42 + 0.35 * (cl - 3.9) / 1.3, Hash (r.s, 0xca4 + k));
				}
			}
		}
	}
}

// lat lng [deg]  radius [m]  kind  storeys <a>:<b> or *  style or *  name
void CityMap::LoadQuarters (const std::string &path)
{
	std::ifstream f (path);
	if (!f.good ()) { LOGOUT_WARN ("Cities of %s: cannot read %s", planet->Name (), path.c_str ()); return; }
	std::string line;
	while (std::getline (f, line)) {
		if (size_t c = line.find (';'); c != std::string::npos) line.erase (c);
		std::istringstream ss (line);
		Quarter q;
		std::string kind, storeys, style;
		if (!(ss >> q.lat >> q.lng >> q.r >> kind >> storeys >> style)) continue;
		q.lat *= RAD, q.lng *= RAD;
		q.kind = kind == "rows" ? Q_ROWS : kind == "terraces" ? Q_TERRACES : kind == "blocks" ? Q_BLOCKS : kind == "houses" ? Q_HOUSES : kind == "offices" ? Q_OFFICES : 0;
		q.s[0] = atof (storeys.c_str ()), q.s[1] = q.s[0];
		if (size_t c = storeys.find (':'); c != std::string::npos) q.s[1] = atof (storeys.c_str () + c + 1);
		q.style = -1;
		for (size_t i = 0; i < styles.size (); i++) if (styles[i].name == style) q.style = (int)i;
		if (!q.kind || q.r <= 0.0 || (q.style < 0 && style != "*")) { LOGOUT_WARN ("Cities of %s: %s: not understood: %s", planet->Name (), path.c_str (), line.c_str ()); continue; }
		quarters.push_back (q);
	}
}

void CityMap::LoadReal (const std::string &dir)
{
	if (const char *e = getenv ("ORBITER_NO_CITYMAPS")) if (*e && *e != '0') return; // (tests: the generator everywhere)
	std::error_code ec;
	std::vector<std::string> files;
	for (auto &f : std::filesystem::directory_iterator (dir, ec)) if (f.path ().extension () == ".ocm") files.push_back (f.path ().string ());
	std::sort (files.begin (), files.end ());
	for (auto &p : files) {
		auto f = std::make_unique<RealCity> ();
		std::string date;
		if (!OsmCity::Header (p, f->lat, f->lng, f->hlat, f->hlng, date) || !OsmCity::ReadCover (p, f->cover)) { LOGOUT_WARN ("Cities of %s: cannot read %s", planet->Name (), p.c_str ()); continue; }
		f->path = p, f->lat *= RAD, f->lng *= RAD, f->hlat *= RAD, f->hlng *= RAD;
		f->style = StyleAt (f->lat, f->lng);
		for (auto &m : mapStyles) if (m.first == std::filesystem::path (p).stem ().string ()) f->style = m.second;
		for (const Quarter &q : quarters)
			if (fabs (q.lat - f->lat) < f->hlat + q.r / 6.371e6 && fabs (std::remainder (q.lng - f->lng, Pi2)) < f->hlng + q.r / (6.371e6 * cos (q.lat))) {
				f->quarters.push_back (q);
				if (q.style < 0) f->quarters.back ().style = f->style;
			}
		f->id = (int)real.size ();
		static std::atomic<uint64_t> uids{ 1 };
		f->uid = uids++;
		if (const char *e = getenv ("ORBITER_CITYMAP_KEEP")) f->keep = (uint32_t)std::max (1, atoi (e)); // [s] (tests)
		for (DWORD i = 0; i < planet->nBase (); i++) {
			const Base *b = planet->GetBase (i);
			double lng, lat;
			b->EquPos (lng, lat);
			if (!b->Stock () || fabs (lat - f->lat) > f->hlat || fabs (std::remainder (lng - f->lng, Pi2)) > f->hlng) continue;
			f->holes.push_back ({ lat, lng, lat, lng, b->FootprintRadius (false) + 400.0 });
			for (DWORD k = 0; k < b->nRwy (); k++) { const RwySpec *q = b->RwyStatus (k); f->holes.push_back ({ q->lat1, q->lng1, q->lat2, q->lng2, 700.0 }); }
		}
		real.push_back (std::move (f));
	}
}

CityMap::RealCity *CityMap::RealAt (double lat, double lng) const
{
	for (auto &f : real) if (fabs (lat - f->lat) < f->hlat && fabs (std::remainder (lng - f->lng, Pi2)) < f->hlng) return f.get ();
	return nullptr;
}

static std::atomic<unsigned> mapsLeft{ 0 }; // (maps given up so far: the threads let go of theirs)

const std::shared_ptr<const OsmCity> &CityMap::Real (RealCity *f) const
{
	static const std::shared_ptr<const OsmCity> none;
	struct Held { uint64_t uid = 0; std::shared_ptr<const OsmCity> c; };
	thread_local Held held[4];
	thread_local unsigned at = 0;
	const unsigned now = mapsLeft.load (std::memory_order_acquire);
	if (at != now) { at = now; for (Held &h : held) h.uid = 0, h.c.reset (); }
	if (!f || f->bad) return none;
	const uint32_t t = tick.load (std::memory_order_relaxed);
	if (f->used.load (std::memory_order_relaxed) != t) f->used.store (t, std::memory_order_relaxed);
	Held &h = held[f->id & 3];
	if (h.uid == f->uid) return h.c;
	std::lock_guard<std::mutex> lk (f->mtx);
	if (!f->city && !f->bad) {
		auto t0 = std::chrono::steady_clock::now ();
		WayRules r;
		{ const Style &s = styles[f->style]; r.us = s.american, r.lane = s.lane, r.walk = s.walk, r.spans = s.spans, r.holes = f->holes; }
		if (f->left) f->keep = t - f->left < 120 ? std::min (f->keep * 4, 3600u) : 45u; // (given up too soon: something there still asks)
		std::string err;
		f->city = OsmCity::Load (f->path, r, err);
		if (!f->city) { f->bad = true; LOGOUT_WARN ("Cities of %s: %s: %s", planet->Name (), f->path.c_str (), err.c_str ()); return none; }
		LOGOUT ("Cities of %s: map %s (%s): %.0f MB, %.2f s", planet->Name (), f->path.c_str (), "(c) OpenStreetMap contributors", f->city->Bytes () * 1e-6, std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count ());
	}
	if (!f->city) return none;
	h.uid = f->uid, h.c = f->city;
	return h.c;
}

static const double NEAR_CITY = 25e3; // [m] this near a city its map is read (kept to 60 km: Age)

bool CityMap::Ahead (double lat, double lng) const
{
	RealCity *f = active ? RealAt (lat, lng) : nullptr;
	if (!f || f->bad) return true;
	f->used.store (tick.load (std::memory_order_relaxed), std::memory_order_relaxed);
	if (f->ready) return true;
	if (f->job.valid () && f->job.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return false;
	f->job = std::async (std::launch::async, [this, f] { ReadAll (f); });
	return false;
}

void CityMap::ReadAll (RealCity *f) const
{
	const std::shared_ptr<const OsmCity> C = Real (f);
	if (!C) return;
	Levels (*C, !styles[f->style].american);
	std::lock_guard<std::mutex> lk (f->mtx);
	f->ready = f->city == C; // (not given up meanwhile)
}

void CityMap::ReadFor (const Vector &dir, double margin) const
{
	if (real.empty ()) return;
	double la, lo;
	LatLng (dir, la, lo);
	for (auto &f : real)
		if (!f->ready && !f->bad && fabs (la - f->lat) < f->hlat + margin / R && fabs (std::remainder (lo - f->lng, Pi2)) < f->hlng + margin / (R * cos (f->lat))) ReadAll (f.get ());
}

Vector CityMap::CellDir (int row, int col) const
{
	return Dir (-Pi05 + (row + 0.5) * Pi / Rows (), -Pi + (col + 0.5) * Pi2 / Cols (row));
}

void CityMap::AheadNear (double lat, double lng, double margin) const
{
	for (auto &f : real)
		if (fabs (lat - f->lat) < f->hlat + margin / R && fabs (std::remainder (lng - f->lng, Pi2)) < f->hlng + margin / (R * cos (f->lat))) Ahead (f->lat, f->lng);
}

void CityMap::Age (const Vector &cam)
{
	if (real.empty ()) return;
	auto now = std::chrono::steady_clock::now ();
	if (now - tick0 < std::chrono::seconds (1)) return;
	tick0 = now;
	const uint32_t t = ++tick;
	if (away.valid ()) {
		if (away.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return;
		away.get ();
	}
	const double h = cam.length ();
	double la, lo;
	LatLng (cam.unit (), la, lo);
	if (h < R + 50e3) AheadNear (la, lo, NEAR_CITY); // (on the way to it)
	for (auto &fp : real) {
		RealCity *f = fp.get ();
		std::unique_lock<std::mutex> lk (f->mtx, std::try_to_lock); // (being read: not now)
		if (!lk || !f->city || t - f->used.load (std::memory_order_relaxed) < f->keep) continue;
		if (h < R + 60e3 && fabs (la - f->lat) < f->hlat + 60e3 / R && fabs (std::remainder (lo - f->lng, Pi2)) < f->hlng + 60e3 / (R * cos (f->lat))) continue;
		std::shared_ptr<const OsmCity> c = std::move (f->city);
		f->city.reset (), f->left = t, f->ready = false;
		lk.unlock ();
		LOGOUT ("Cities of %s: map %s given up", planet->Name (), f->path.c_str ());
		mapsLeft++;
		Real (nullptr); // (this thread's hold)
		{ // (its blocks)
			std::lock_guard<std::mutex> nk (netMtx);
			wideBlocks.clear (), wideCount = 0;
			for (auto i = realBlocks.begin (); i != realBlocks.end (); )
				if ((int)(i->first >> 40) == f->id) realCount -= i->second.first->b.size () + i->second.first->p.size () + 8, i = realBlocks.erase (i); else ++i;
		}
		// (freed on a thread, after the last of the others has let go: a second or so)
		away = std::async (std::launch::async, [c = std::move (c)]() mutable {
			for (int i = 0; i < 200 && c.use_count () > 1; i++) std::this_thread::sleep_for (std::chrono::milliseconds (50));
			c.reset ();
		});
		return;
	}
}

int CityMap::Maps () const
{
	int n = 0;
	for (auto &f : real) { std::lock_guard<std::mutex> lk (f->mtx); n += f->city != nullptr; }
	return n;
}

bool CityMap::LandMap (const Vector &c, const Vector &X, const Vector &Y, int n, double step, double reach, uint8_t *kind, float *sd) const
{
	double la, lo;
	LatLng (c.unit (), la, lo);
	const RealCity *f = active ? RealAt (la, lo) : nullptr;
	const std::shared_ptr<const OsmCity> C = Real (const_cast<RealCity*> (f));
	if (!C) return false;
	const double k = R / step;
	C->LandMap (n, step, [&](double ln, double lt, double &u, double &v) {
		Vector d (Dir (lt, ln));
		double z = dotp (d, c.unit ());
		u = dotp (d, X) / z * k + 0.5 * n, v = dotp (d, Y) / z * k + 0.5 * n;
	}, reach, kind, sd);
	if (styles[f->style].gardens) for (size_t i = 0, m = (size_t)n * n; i < m; i++) if (kind[i] == L_NONE || kind[i] == L_RESIDENTIAL || kind[i] == L_WORKS) kind[i] = LAND_GARDENS;
	// (beyond the map: 255; its plane from the corners, within some metres)
	double cx[4], cy[4];
	for (int i = 0; i < 4; i++) {
		double a, o;
		LatLng ((c + X * ((i & 1 ? 0.5 : -0.5) * n * step) + Y * ((i & 2 ? 0.5 : -0.5) * n * step)).unit (), a, o);
		C->ToPlane (a, o, cx[i], cy[i]);
	}
	const double ex = C->hlng * C->kx, ey = C->hlat * C->R;
	if (const GroundClearing &g = planet->Clearing (); g.Any ()) { // ([basebuilder] a player's base: 254, but for water. By tiles: most lie far from one)
		const int T = 32;
		const Vector o (c - (X + Y) * (0.5 * n * step));
		for (int ty = 0; ty < n; ty += T) for (int tx = 0; tx < n; tx += T) {
			const double h = 0.5 * T * step;
			if (g.Distance ((o + X * (tx * step + h) + Y * (ty * step + h)).unit ()) > 1.5 * h + CLEAR_GAP) continue;
			for (int y = ty; y < std::min (n, ty + T); y++) for (int x = tx; x < std::min (n, tx + T); x++)
				if (uint8_t &q = kind[(size_t)y * n + x]; !LandWet (q) && g.Cleared ((o + X * (x * step) + Y * (y * step)).unit ()) < CLEAR_MARGIN) q = 254;
		}
	}
	bool in = C->Whole (std::min ({ cx[0], cx[1], cx[2], cx[3] }), std::max ({ cx[0], cx[1], cx[2], cx[3] }), std::min ({ cy[0], cy[1], cy[2], cy[3] }), std::max ({ cy[0], cy[1], cy[2], cy[3] }));
	for (int i = 0; i < 4; i++) in = in && fabs (cx[i]) < ex && fabs (cy[i]) < ey;
	for (int y = 0; y < n && !in; y++)
		for (int x = 0; x < n; x++) {
			double f = (x + 0.0) / n, g = (y + 0.0) / n;
			double px = (cx[0] * (1 - f) + cx[1] * f) * (1 - g) + (cx[2] * (1 - f) + cx[3] * f) * g, py = (cy[0] * (1 - f) + cy[1] * f) * (1 - g) + (cy[2] * (1 - f) + cy[3] * f) * g;
			if (fabs (px) > ex || fabs (py) > ey || C->Hole (px, py)) kind[(size_t)y * n + x] = 255, sd[(size_t)y * n + x] = (float)reach;
		}
	return true;
}

bool CityMap::Mapped (const Vector &dir, uint8_t *kind) const
{
	if (real.empty ()) return false;
	double la, lo;
	LatLng (dir, la, lo);
	RealCity *f = RealAt (la, lo);
	if (!f || f->bad || f->Hole (la, lo)) return false;
	if (kind) {
		const OsmCity *C = Real (f).get ();
		if (!C) return false;
		double x, y;
		C->ToPlane (la, lo, x, y);
		*kind = C->Land (x, y);
	}
	return true;
}

/// what was made of mapped cities within radius [m] of p let go (Invalidate; near: the keys of its cells)
void CityMap::ForgetReal (const Vector &p, double radius, const std::set<uint64_t> &near, bool all)
{
	const uint64_t RC = (uint64_t(1) << 40) - 1;
	// (of a mapped city the houses within reach: the ground under them may have changed; all: also the
	// dressing and the trees of the cells, for ground cleared where a block is laid out)
	struct Reach { std::shared_ptr<const OsmCity> c; double x, y; };
	std::vector<Reach> rs (real.size ());
	double la, lo;
	LatLng (p.unit (), la, lo);
	for (auto &f : real) {
		std::lock_guard<std::mutex> fk (f->mtx);
		Reach &r = rs[f->id];
		if (r.c = f->city) r.c->ToPlane (la, lo, r.x, r.y);
		std::lock_guard<std::mutex> dk (f->deckMtx);
		f->decks.clear ();
	}
	std::lock_guard<std::mutex> nk (netMtx);
	wideBlocks.clear (), wideCount = 0;
	for (auto i = realBlocks.begin (); i != realBlocks.end (); ) {
		const Reach &r = rs[i->first >> 40];
		const uint32_t k = (uint32_t)(i->first >> 3);
		bool drop = !r.c || k >= r.c->faces.size ();
		if (!drop && (all || (i->first & 7) == 1)) {
			const OsmCity::Face &F = r.c->faces[k];
			drop = std::hypot (std::max ({ F.x0 - r.x, r.x - F.x1, 0.0 }), std::max ({ F.y0 - r.y, r.y - F.y1, 0.0 })) < 1.01 * radius;
		}
		if (drop) realCount -= i->second.first->b.size () + i->second.first->p.size () + 8, i = realBlocks.erase (i); else ++i;
	}
	if (all) for (auto i = realTrees.begin (); i != realTrees.end (); )
		if (near.count (i->first & RC)) realTreeCount -= i->second->size (), i = realTrees.erase (i); else ++i;
}

/// a block's buildings (what & 1) or its dressing (2: trees, 4: the rest)
void CityMap::MakeRealBlock (RealCity *f, uint32_t face, int what, RealBlock &out, std::vector<ElevationTile> *etile)
{
	const std::shared_ptr<const OsmCity> hold = Real (f);
	if (!hold) return;
	const OsmCity &C = *hold;
	const OsmCity::Face &F = C.faces[face];
	const Style &st = styles[f->style];
	const bool us = st.american;
	ElevationManager *emgr = planet->ElevMgr ();
	const uint64_t bseed = Hash (Hash (seed, 0x05e0 + face), (uint64_t)(int64_t)F.x0 * 31 + (uint64_t)(int64_t)F.y0);
	uint32_t nth = 0, alike = 0; // (alike: the houses of a row share this half of their seeds)
	int styleNow = f->style;
	bool yard = false; // (in a court: no shops)
	auto dirOf = [&](P2 p, double &la, double &lo) { C.ToLatLng (p.x, p.y, la, lo); return Dir (la, lo); };

	// the walk's pieces
	struct V { P2 p; double half, walk; uint8_t cls, flags; bool front, up; }; // (up: a bridge, or a ramp here: nothing at its kerb, the ground is lower)
	std::vector<V> v;
	double round = 0.0, about = 0.0; // [m] (of it a roundabout)
	for (uint32_t k = F.h0; k < F.h0 + F.n; k++) {
		const uint32_t h = C.walk[k];
		const OsmCity::Edge &e = C.edges[h >> 1];
		const OsmCity::Way &w = C.ways[e.way];
		const bool front = (w.cls >= W_PRIMARY && w.cls <= W_PEDESTRIAN) || (w.cls == W_LINK && !us);
		const bool high = e.raised && std::max (e.ha, e.hb) > 1.5f;
		about += e.len, round += w.flags & WF_ROUND ? e.len : 0.0;
		double along = 0.0;
		for (uint32_t i = 0; i + 1 < e.n; i++) {
			PF p = h & 1 ? C.pts[e.p0 + e.n - 1 - i] : C.pts[e.p0 + i], p1 = h & 1 ? C.pts[e.p0 + e.n - 2 - i] : C.pts[e.p0 + i + 1];
			const double l = std::hypot (p1.x - p.x, p1.y - p.y), mid = along + 0.5 * l;
			along += l;
			v.push_back ({ { p.x, p.y }, 0.5 * w.w, w.walk, w.cls, w.flags, front && !high && !(w.flags & WF_BRIDGE), (w.flags & WF_BRIDGE) || (e.raised && C.Height (e, h & 1 ? e.len - mid : mid) > 0.4) });
		}
	}
	const int n = (int)v.size ();
	std::vector<P2> poly;
	for (auto &p : v) poly.push_back (p.p);
	std::vector<Obb> used; // (ground taken by a lot's own car park)
	bool houses = false, shops = false;
	if (n < 2 || (round > 0.6 * about && F.area < 60000.0)) return; // (nothing on a roundabout's island)
	auto P = [&](int i) { return v[((i % n) + n) % n].p; };
	auto dirn = [&](int i) { return Unit (P (i + 1) - P (i)); };

	std::vector<Obb> box;
	std::unordered_map<int64_t, std::vector<int>> grid; // (40 m)
	auto cellOf = [](double x) { return (int64_t)floor (x / 40.0); };
	int touch = 0; // (... and those before this)
	auto clearOf = [&](const Obb &o, double in, int from, int to) { // (from .. to: those it may touch)
		double r = 0.5 * std::hypot (o.w, o.d) + 45.0;
		for (int64_t j = cellOf (o.c.y - r); j <= cellOf (o.c.y + r); j++) for (int64_t i = cellOf (o.c.x - r); i <= cellOf (o.c.x + r); i++) {
			auto it = grid.find (i * 1000003 + j);
			if (it == grid.end ()) continue;
			for (int k : it->second) if ((k < from || k > to) && k >= touch && !Apart (o, box[k], in)) return false;
		}
		return true;
	};
	auto put = [&](const Obb &o) { grid[cellOf (o.c.x) * 1000003 + cellOf (o.c.y)].push_back ((int)box.size ()); box.push_back (o); };
	// clear of the ways (their asphalt and most of the pavement)
	auto clearWays = [&](const Obb &o, bool service, double tol = 0.0) {
		bool ok = true;
		C.SegsNear (o.c.x, o.c.y, 0.5 * std::hypot (o.w, o.d) + 6.0, [&](const OsmCity::Seg &s, uint32_t) {
			const OsmCity::Way &w = C.ways[C.edges[s.edge].way];
			if ((w.flags & WF_PASSAGE) || (!service && w.cls == W_SERVICE)) return true;
			double need = s.half + (w.cls == W_SERVICE ? 0.2 : 0.55 * s.walk) - tol;
			double cx = 0.5 * (s.a.x + s.b.x) - o.c.x, cy = 0.5 * (s.a.y + s.b.y) - o.c.y, reach = 0.5 * (std::hypot (o.w, o.d) + std::hypot (s.b.x - s.a.x, s.b.y - s.a.y)) + need;
			if (cx * cx + cy * cy > reach * reach) return true;
			if (BoxSeg (o, { s.a.x, s.a.y }, { s.b.x, s.b.y }) < need) ok = false;
			return ok;
		});
		return ok;
	};
	auto open = [&](P2 p, double shore) { float sd; uint8_t k = C.Land (p.x, p.y, &sd); return sd < shore || LandOpen (k); };
	auto onLand = [&](const Obb &o) {
		Yield ();
		if (fabs (o.c.x) > C.hlng * C.kx || fabs (o.c.y) > C.hlat * C.R || (C.cover.nx && C.Hole (o.c.x, o.c.y))) return false;
		if (open (o.c, 2.0)) return false;
		const double bank = us ? 0.0 : 9.0; // [m] (the quays are free)
		P2 z{ -o.u.y, o.u.x };
		int k = 0;
		for (int i = 0; i < 4; i++) { P2 q = o.c + o.u * ((i & 1 ? 0.42 : -0.42) * o.w) + z * ((i & 2 ? 0.42 : -0.42) * o.d); float sd, rd; k += LandOpen (C.Land (q.x, q.y, &sd, &rd)); if (sd < 1.0f || rd < bank) return false; }
		return k < 2;
	};
	auto emit = [&](const Obb &o, double h, int k, int storeys, double sh) {
		nth++;
		if (!(what & 1) || o.w < 2.5 || o.d < 2.5) return;
		double la, lo;
		Vector up (dirOf (o.c, la, lo));
		if (Clearance (up) < 0.5) return; // (a player's base: Make, ClearProps; the block is the same with it and without)
		Vector fx (East (lo) * o.u.x + North (la, lo) * o.u.y);
		fx = (fx - up * dotp (fx, up)).unit ();
		Vector fz (crossp (fx, up)), nh (0, 1, 0);
		double elev = GroundAt (la, lo, etile, nh);
		double slope = sqrt (std::max (0.0, 1.0 - nh.y * nh.y)) / std::max (nh.y, 0.1);
		if (slope > 0.6) return;
		double sink = 0.5 * std::hypot (o.w, o.d) * std::min (slope, 0.35) + 0.3;
		Building b;
		b.pos = up * (R + elev - sink);
		b.rot = Matrix (fx.x, up.x, fz.x, fx.y, up.y, fz.y, fx.z, up.z, fz.z);
		b.w = (float)o.w, b.d = (float)o.d, b.h = (float)(h + sink);
		b.sunk = (float)sink, b.storey = (float)sh, b.storeys = (uint16_t)(std::max (1, storeys) | (yard ? 0x4000 : 0));
		b.kind = (uint8_t)k, b.style = (uint8_t)styleNow;
		b.seed = (uint32_t)Hash (bseed, nth);
		if (alike) b.seed = (alike & 0xffff0000u) | (b.seed & 0xffffu);
		out.b.push_back (b);
	};
	auto prop = [&](uint8_t kind, P2 p, P2 u, double l, double w, double h, uint64_t s) {
		if (!(what & (kind == PROP_TREE ? 2 : 4))) return;
		if (kind == PROP_TREE) { float sd; if (LandWet (C.Land (p.x, p.y, &sd)) || sd < 1.5f) return; }
		double la, lo;
		Vector up (dirOf (p, la, lo));
		Prop q;
		q.pos = up, q.fwd = (East (lo) * u.x + North (la, lo) * u.y).unit (), q.l = (float)l, q.w = (float)w, q.h = (float)h, q.kind = kind, q.seed = (uint32_t)s;
		out.p.push_back (q);
	};
	auto tree = [&](P2 p, P2 u, double l, double w, double h, uint64_t s) { if ((what & 2) && clearWays ({ p, u, 1.0, 1.0 }, true)) prop (PROP_TREE, p, u, l, w, h, s); }; // (not on a road or a track)
	// free ground from p along d: to the next way's pavement
	auto room = [&](P2 p, P2 d, double most) {
		double best = most;
		P2 m = p + d * (0.5 * most);
		C.SegsNear (m.x, m.y, 0.5 * most, [&](const OsmCity::Seg &s, uint32_t) {
			const OsmCity::Way &w = C.ways[C.edges[s.edge].way];
			if (w.flags & WF_PASSAGE) return true;
			P2 a = P2{ s.a.x, s.a.y } - p, e{ s.b.x - s.a.x, s.b.y - s.a.y };
			double det = Cross (d, e);
			if (fabs (det) < 1e-9) return true;
			double t = Cross (a, e) / det, q = Cross (a, d) / det;
			if (q < 0.0 || q > 1.0 || t < 0.5) return true;
			best = std::min (best, t - (s.half + s.walk) / std::max (0.3, fabs (det) / Len (e)));
			return true;
		});
		return best;
	};

	// the fronts: runs of pieces without a corner
	std::vector<int> start;
	auto corner = [&](int i) { P2 a = dirn (i - 1), b = dirn (i); const V &p = v[((i - 1) % n + n) % n], &q = v[i % n]; return Dot (a, b) < 0.88 || fabs (p.half - q.half) > 1.6 || p.front != q.front; };
	for (int i = 0; i < n; i++) if (corner (i)) start.push_back (i);
	if (start.empty ()) start.push_back (0);

	// the district about a place
	struct Dist { double core, hMax, dt, lit, noise, clr; };
	auto district = [&](P2 p) {
		Dist z;
		double la, lo;
		Vector d (dirOf (p, la, lo));
		z.clr = Clearance (d);
		Core (d, z.core, z.hMax, z.dt);
		z.lit = std::max (lights->Sample (la, lo), 0.7 * z.dt);
		z.noise = Noise (seed ^ 0x3d1e, p.x / 700.0, p.y / 700.0); // (-1 to 1)
		return z;
	};
	// a tower on its parcel w x d about c
	auto tower = [&](const Obb &o, const Dist &z, Rnd &r) {
		P2 c = o.c, u = o.u, t{ -u.y, u.x };
		double w = o.w, d = o.d;
		if (r () < 0.22 * (1.0 - z.core) + (z.hMax < 250.0 ? 0.12 : 0.02)) { nth += 2; return; } // (a car park, a plaza)
		double k = r (), rise = r ();
		put (o);
		if (k < 0.35 + 0.35 * z.core) {
			double h = std::max (28.0, z.hMax * (0.25 + 0.75 * z.core) * (0.3 + 0.75 * rise * rise * rise) * (r () < 0.05 ? 1.7 : 1.0));
			h = std::min (h, 6.0 * std::min (w, d)); // (no needles)
			bool podium = h > 70.0 && r () < 0.55;
			double g = podium ? r (0.55, 0.78) : r (0.82, 1.0), tw = std::min (w * g, r (38.0, 60.0)), td = std::min (d * g, r (30.0, 46.0));
			if (podium) { int m = (int)r (2.0, 6.0); emit (o, m * 4.3 + 1.0, LOWRISE, m, 4.3); }
			emit ({ c + u * (r (-0.5, 0.5) * (w - tw)) + t * (r (-0.5, 0.5) * (d - td)), u, tw, td }, h, TOWER, std::max (1, (int)((h - 2.0) / 3.9)), 3.9);
		} else {
			int m = (int)floor (r (st.midStoreys[0], st.midStoreys[1] + (z.hMax > 250.0 ? 13.0 : 3.0)));
			emit (o, m * 3.7 + 1.0, MIDRISE, m, 3.7);
		}
	};
	auto isTowers = [&](const Dist &z, P2 p) { double e = z.core * 1.0 * (1.0 + 0.35 * Noise (seed ^ 0x3d9e, p.x / 500.0, p.y / 500.0)); return e > 0.30 && z.hMax > 60.0; };

	const P2 mid{ 0.5 * (F.x0 + F.x1), 0.5 * (F.y0 + F.y1) };
	int styleMid = f->style;
	{ double la, lo; C.ToLatLng (mid.x, mid.y, la, lo); if (const Quarter *q = f->At (la, lo)) styleMid = q->style; }
	styleNow = styleMid;
	// a downtown block that is convex: parcels all over it
	if (F.area > 900.0 && F.area < 40000.0) {
		Dist z = district (mid);
		if (isTowers (z, mid) && z.clr > 0.5) {
			NetPoly q;
			for (P2 c : { P2{ F.x0, F.y0 }, P2{ F.x1, F.y0 }, P2{ F.x1, F.y1 }, P2{ F.x0, F.y1 } }) q.e.push_back ({ c, 0, 0, 0 });
			for (int i = 0; i < n && !q.e.empty (); i++) {
				if (Len (P (i + 1) - P (i)) < 4.0) continue;
				P2 u = dirn (i), nn{ -u.y, u.x }, a = P (i) + nn * (v[i].half + v[i].walk);
				q = q.Clip (nn.x, nn.y, -Dot (nn, a), 0, 0, 0);
			}
			if (!q.e.empty () && q.Area () > 0.55 * (F.area - 12.0 * sqrt (F.area) * 2.0) && q.Area () > 600.0) {
				Rnd rb (Hash (bseed, 0x70));
				std::vector<NetPoly> pc{ q }, done;
				while (!pc.empty ()) {
					NetPoly p = pc.back (); pc.pop_back ();
					P2 a, m; double l, w;
					p.Box (a, l, w, m);
					if ((l < 62.0 || l * w < 1500.0) || done.size () + pc.size () > 14) { done.push_back (p); continue; }
					P2 u{ -a.y, a.x }, c = p.Centre () + a * (rb (-0.08, 0.08) * l);
					NetPoly x = p.Cut (c, u, 0, 0), y = p.Cut (c, u * -1.0, 0, 0);
					if (x.e.size () < 3 || y.e.size () < 3) { done.push_back (p); continue; }
					pc.push_back (x), pc.push_back (y);
				}
				for (size_t i = 0; i < done.size (); i++) {
					Rnd r (Hash (bseed, 0x700 + i));
					Obb o; double l = 0.0;
					const NetPoly &p = done[i];
					for (size_t k = 0; k < p.e.size (); k++) { P2 a = p.At (k + 1) - p.At (k); if (Len (a) > l) l = Len (a), o.u = Unit (a); }
					P2 t{ -o.u.y, o.u.x }, c = p.Centre ();
					double a0 = 1e30, a1 = -1e30, b0 = 1e30, b1 = -1e30;
					for (auto &e : p.e) { double a = Dot (e.p - c, o.u), b = Dot (e.p - c, t); a0 = std::min (a0, a), a1 = std::max (a1, a), b0 = std::min (b0, b), b1 = std::max (b1, b); }
					o.c = c + o.u * (0.5 * (a0 + a1)) + t * (0.5 * (b0 + b1)), o.w = a1 - a0, o.d = b1 - b0;
					for (int k = 0; k < 24; k++) {
						double worst = 1e30;
						for (int j = 0; j < 4; j++) worst = std::min (worst, p.EdgeDist (o.c + o.u * ((j & 1 ? 0.5 : -0.5) * o.w) + t * ((j & 2 ? 0.5 : -0.5) * o.d)));
						if (worst > -0.6 || o.w < 6.0 || o.d < 6.0) break;
						double wd = o.w + o.d;
						o.w -= std::max (0.5, -0.7 * worst * o.w / wd), o.d -= std::max (0.5, -0.7 * worst * o.d / wd);
					}
					o.w *= 0.98, o.d *= 0.98;
					if (o.w < 13.0 || o.d < 13.0 || !onLand (o) || !clearWays (o, true)) continue;
					tower (o, z, r);
				}
				v.clear (); // (no rows; the kerb's dressing is left to the streets)
			}
		}
	}

	const int nc = v.empty () ? 0 : (int)start.size ();
	int firstBox = 0, frontEnd = 0; // (of this front; the end of the first one's)
	for (int c = 0; c < nc; c++) {
		const int i0 = start[c], i1 = c + 1 < nc ? start[c + 1] : start[0] + n;
		const V &q = v[i0 % n];
		const int before = firstBox;
		firstBox = (int)box.size (), touch = 0;
		if (c == 1) frontEnd = firstBox;
		std::vector<P2> pl;
		std::vector<double> sl{ 0.0 };
		for (int i = i0; i <= i1; i++) { pl.push_back (P (i)); if (pl.size () > 1) sl.push_back (sl.back () + Len (pl.back () - pl[pl.size () - 2])); }
		const double L = sl.back ();
		if (L < 6.0) continue;
		auto at = [&](double s, P2 &u) {
			size_t k = std::upper_bound (sl.begin (), sl.end (), s) - sl.begin ();
			k = std::clamp (k, (size_t)1, sl.size () - 1);
			u = Unit (pl[k] - pl[k - 1]);
			return pl[k - 1] + u * (s - sl[k - 1]);
		};
		auto up = [&](double s) { return v[(i0 + (int)std::clamp (std::upper_bound (sl.begin (), sl.end (), s) - sl.begin (), (std::ptrdiff_t)1, (std::ptrdiff_t)sl.size () - 1) - 1) % n].up; };
		P2 um, pm = at (0.5 * L, um), nm{ -um.y, um.x };
		const double kerb = q.half + q.walk;
		double pla, plo;
		C.ToLatLng (pm.x + nm.x * 20.0, pm.y + nm.y * 20.0, pla, plo);
		const Quarter *Q = f->At (pla, plo);
		styleNow = Q ? Q->style : f->style, alike = 0;
		const Style &st = styles[styleNow]; // (this front's)
		const Dist z = district (pm);
		if (z.clr <= 0.0) continue;
		const double built = std::max (SmoothStep (0.05, 0.3, z.lit), z.dt) * z.clr;
		Rnd rc (Hash (bseed, 0xf407 + c));
		const bool arterial = q.cls <= W_TERTIARY || q.cls == W_LINK;

		// the kerb: parked cars, trees along the avenues
		if ((what & 6) && built > 0.2 && q.cls >= W_PRIMARY && q.cls <= W_LIVING && L > 26.0) {
			const double pc = st.paved ? 0.05 : us ? (z.core > 0.1 ? 0.35 : arterial ? 0.0 : 0.13) : q.cls <= W_PRIMARY ? 0.35 : 0.74;
			const bool trees = !us && ((q.half >= 5.0 && q.cls <= W_TERTIARY) || (q.half + q.walk > 6.5 && rc () < 0.4)) && (z.lit > 0.3 || z.noise > 0.1);
			const double tstep = rc (8.5, 11.5), th = rc (9.0, 13.0);
			if (what & 4) for (double s = 11.0; s < L - 11.0; s += 5.8) {
				Rnd r (Hash (rc.s, (uint64_t)(s * 10.0)));
				if (r () > pc || up (s)) continue;
				P2 u, p = at (s + r (-0.3, 0.3), u);
				if (us ? q.half > 3.5 : q.half > 2.6) prop (PROP_CAR, p + P2{ -u.y, u.x } * (q.half - 1.05), (us ? r () < 0.5 : st.left) ? u : u * -1.0, r (3.9, 4.8), r (1.72, 1.86), r (1.42, 1.62), r.s);
			}
			if ((what & 2) && trees) for (double s = 9.0; s < L - 9.0; s += tstep) {
				Rnd r (Hash (rc.s, 0x7e0000 + (uint64_t)(s * 10.0)));
				if (r () < 0.06 || up (s)) continue;
				P2 u, p = at (s, u);
				p = p + P2{ -u.y, u.x } * (q.half + std::min (1.1, 0.35 * q.walk));
				if (!open (p, 1.0) || LandGreen (C.Land (p.x, p.y))) prop (PROP_TREE, p, u, 0, 0, th * r (0.85, 1.15), r.s);
			}
		}
		if (!q.front || built <= 0.02) continue;

		// what stands here
		P2 look = pm + nm * (kerb + 14.0);
		const uint8_t land = C.Land (look.x, look.y);
		enum { ROW, HOUSES, STORES, SHEDS, OFFICES, HIGH, TERRACE, BLOCKS } type;
		if (isTowers (z, pm)) type = HIGH;
		else if (Q && (land == L_SCHOOL || land == L_WORKS)) continue;
		else if (Q && land == L_INDUSTRY) type = SHEDS;
		else if (Q) type = Q->kind == Q_ROWS ? ROW : Q->kind == Q_TERRACES ? (arterial ? ROW : TERRACE) : Q->kind == Q_BLOCKS ? BLOCKS : Q->kind == Q_OFFICES ? OFFICES : arterial && z.lit > 0.45 ? ROW : HOUSES;
		else if (st.fronts != Style::MIXED && land != L_INDUSTRY && land != L_SCHOOL && land != L_WORKS) {
			// (closed fronts along the main streets, the style's kind along the others)
			if (z.dt > 0.55 || z.core > 0.25) type = us ? OFFICES : ROW;
			else if (land == L_RETAIL && z.lit < 0.6) type = STORES;
			else if (arterial) { if (z.lit < (us ? 0.45 : 0.3)) { if (us || rc () < 0.4) continue; type = HOUSES; } else type = ROW; }
			else if (z.lit + 0.15 * z.noise < 0.34) type = HOUSES;
			else type = st.fronts == Style::ROWS ? ROW : st.fronts == Style::TERRACES ? TERRACE : rc () < st.highrise ? BLOCKS : HOUSES;
		} else if (us) {
			if (z.core > 0.10 || z.dt > 0.4) type = OFFICES;
			else if (land == L_INDUSTRY) type = SHEDS;
			else if (land == L_RETAIL || land == L_COMMERCE) type = STORES;
			else if (land == L_SCHOOL || land == L_WORKS) continue;
			else if (arterial) { if (land == L_RESIDENTIAL || rc () > 0.25 + 0.75 * z.lit) continue; type = STORES; }
			else type = HOUSES;
		} else {
			const double dc = Len (pm), dense = z.lit + 0.35 * z.noise;
			if (land == L_INDUSTRY) type = SHEDS;
			else if (land == L_SCHOOL || land == L_WORKS) continue;
			else if (z.dt > 0.55 || z.core > 0.25) type = ROW;
			else if (land == L_RETAIL && dense < 0.8) type = STORES;
			else if (dense > 0.62 && dc < 14000.0) type = arterial || rc () < 0.45 ? ROW : rc () < 0.5 ? BLOCKS : TERRACE;
			else if (dense > 0.45 && (arterial || rc () < 0.3)) type = rc () < 0.5 ? BLOCKS : TERRACE;
			else type = HOUSES;
		}
		const bool old = !us && Len (pm) < st.oldTown * 1.6 && q.half < 4.5;
		if (st.even && (type == TERRACE || (type == HOUSES && !us))) alike = (uint32_t)Hash (bseed, 0xa11e + c) | 0x10000u;

		double depth, set = 0.0, fa, fb;
		switch (type) {
		case ROW: depth = rc (10.5, 13.5), fa = old ? 11.0 : 16.0, fb = old ? 22.0 : 34.0; if (st.rowLot[0] > 0.0) { const double k = arterial && !(Q && Q->kind == Q_ROWS && Q->s[1] < 5.0) ? 1.4 : 1.0; fa = st.rowLot[0] * k, fb = st.rowLot[1] * k; } break;
		case HIGH: depth = rc (30.0, 44.0), fa = 30.0, fb = 58.0; break;
		case OFFICES: depth = rc (22.0, 32.0), fa = 18.0, fb = 52.0, set = 1.0; break;
		case TERRACE: depth = rc (8.5, 11.0), set = rc () < 0.5 ? 0.5 : 3.5, fa = 6.0, fb = 13.0; if (st.terraceLot[0] > 0.0) { fa = fb = rc (st.terraceLot[0], st.terraceLot[1]); set = st.setback[0] > 0.0 ? rc (st.setback[0], st.setback[1]) : set; } break;
		case BLOCKS: depth = rc (11.0, 14.0), set = rc (4.0, 9.0), fa = 28.0, fb = 60.0; break;
		case SHEDS: depth = rc (28.0, 55.0), set = rc (8.0, 18.0), fa = 45.0, fb = 95.0; break;
		case STORES: depth = rc (16.0, 34.0), set = rc (18.0, 30.0), fa = 32.0, fb = 80.0; break;
		default: { double lot = st.houseLot * rc (0.9, 1.15); depth = us ? 17.0 : 11.0, set = st.setback[0] > 0.0 ? rc (st.setback[0], st.setback[1]) : us ? rc (6.5, 8.5) : rc (3.5, 7.0), fa = lot * 0.92, fb = lot * 1.12; }
		}
		const bool closed = type == ROW || type == TERRACE;
		houses = houses || type == HOUSES, shops = shops || type == STORES;
		// from corner to corner of the building line
		const double off = kerb + set;
		P2 u0 = dirn (i0), u1 = dirn (i1 - 1);
		const double c0 = Dot (u0, dirn (i0 - 1) * -1.0), c1 = Dot (u1 * -1.0, dirn (i1)), s0 = Cross (dirn (i0 - 1), u0), s1 = Cross (u1, dirn (i1)); // (the corners' inner angles)
		double x0, x1;
		{ const V &a = v[((i0 - 1) % n + n) % n], &b = v[i1 % n];
			auto cut = [&](double cs, double sn, const V &o) { // (sn > 0: the block's corner is inside the turn)
				double oo = o.half + o.walk + (o.front ? set : 0.0);
				if (cs > 0.94) return 0.0;
				if (fabs (sn) < 0.3) return 0.0;
				return std::clamp ((oo + off * cs) / sn, -30.0, 45.0);
			};
			x0 = cut (c0, s0, a), x1 = cut (c1, s1, b); }
		// (closed rows: the front before this one holds the corner)
		if (closed || type == HIGH || type == OFFICES) {
			if (s0 > 0.0 && c0 > -0.25 && c0 < 0.94) x0 += depth / sqrt (std::max (0.1, 1.0 - c0 * c0));
			if (s1 > 0.0 && c1 > 0.12 && c1 < 0.94) x1 += depth * c1 / sqrt (std::max (0.1, 1.0 - c1 * c1));
		} else if (type == HOUSES || type == STORES || type == SHEDS || type == BLOCKS) x0 += s0 > 0.0 && c0 > -0.5 && c0 < 0.94 ? 0.5 * depth : 0.0;
		const double Lf = L - x0 - x1;
		if (Lf < 0.7 * fa) continue;
		std::vector<double> cut{ x0 };
		while (cut.back () < L - x1 - 1.0) { double w = rc (fa, fb); cut.push_back (cut.back () + w > L - x1 - 0.6 * fa ? L - x1 : cut.back () + w); }
		const double *tall = Q && Q->s[1] > 0.0 ? Q->s : nullptr; // (its storeys: lo, hi)
		const double *high = arterial && st.avenue[0] > 0.0 && (!tall || (Q->kind == Q_ROWS && Q->s[0] >= 5.0)) ? st.avenue : tall;
		const int base = type == ROW && high ? (int)floor (rc (high[0], high[1] + 0.99)) : type == TERRACE && tall ? (int)floor (rc (tall[0], tall[1] + 0.99)) : type == ROW ? (int)floor (old ? rc (4.0, 5.99) : st.rowStoreys[0] > 0.0 ? rc (st.rowStoreys[0], st.rowStoreys[1] + 0.99) : rc (st.midStoreys[0], st.midStoreys[1] - 0.01)) : (int)floor (rc (st.lowStoreys[0], st.lowStoreys[1] + 0.3));
		const double pLot = std::max (std::min (1.0, built * 1.3), us && st.fronts != Style::MIXED && land == L_RESIDENTIAL ? 0.85 : 0.0); // (homes, as the map says)
		const size_t nl = cut.size () - 1;
		double fenceD = us ? 14.0 : 10.0;
		for (size_t k = 0; k < nl; k++) {
			Rnd r (Hash (Hash (bseed, 0xf407 + c), 0x1075 + k));
			P2 ua, ub, a = at (cut[k], ua), b = at (cut[k + 1], ub);
			a = a + P2{ -ua.y, ua.x } * off, b = b + P2{ -ub.y, ub.x } * off;
			P2 u = Unit (b - a), t{ -u.y, u.x }, m = (a + b) * 0.5;
			double w = Len (b - a);
			if (Dot (u, ua) < 0.0 || w < 4.0) { nth += 3; continue; }
			// (on the outside of a bend the chord cuts the pavement: back to its middle)
			P2 uc, pc = at (0.5 * (cut[k] + cut[k + 1]), uc);
			double sag = off - Dot (m - pc, t);
			if (sag > 0.0) m = m + t * std::min (sag, 4.0);
			const double avail = room (m, t, 110.0);
			const int from = k == 0 ? before : (int)box.size () - 1, to = INT_MAX; // (neighbours it may touch)
			touch = c == nc - 1 && k + 1 == nl && closed ? frontEnd : 0;
			auto place = [&](Obb &o, double wantD, double shrink, bool service) { // (its front at m: as deep as there is room)
				double d = std::min (wantD, std::max (0.0, 0.5 * avail - (closed ? 0.5 : 2.0)));
				for (int i = 0; i < 4 && d > (closed ? 4.5 : 6.0); i++, d *= 0.75) {
					o.d = d, o.c = m + t * (0.5 * d);
					if (onLand (o) && clearWays (o, service) && clearOf (o, closed ? 0.8 : shrink, closed ? from : INT_MAX, closed ? to : 0)) return true;
				}
				return false;
			};
			Obb o{ m, u, w, depth };
			switch (type) {
			case ROW: {
				if (r () > pLot * 1.2 + 0.2) { nth += 2; break; }
				double x = r ();
				int s = std::max (2, base + (x < (old ? 0.3 : 0.13) ? -1 : x > (old ? 0.75 : 0.93) ? 1 : 0));
				if (st.uneven > 0.0 && r () < st.uneven) { const double *q = high ? high : st.rowStoreys; s = std::max (2, (int)floor (q[0] + (q[1] - q[0] + 0.99) * pow (r (), 1.4))); }
				if (!place (o, depth, 0.8, false)) { o.w *= 0.6; if (!place (o, 0.8 * depth, 0.8, false)) { nth += 2; break; } }
				put (o);
				emit (o, s * st.storey + r (0.9, 1.7), MIDRISE, s, st.storey);
				double in = 0.5 * avail - o.d;
				if (in > 7.0 && w > 12.0 && r () < 0.62) { // (a wing into the court)
					double wl = std::min (in, 22.0) * r (0.5, 0.95);
					int g = std::max (1, s - (int)r (0.0, 3.0));
					Obb y{ m + t * (o.d + 0.5 * wl) + u * ((r () < 0.5 ? -0.5 : 0.5) * (o.w - 7.5)), t, wl, 7.5 };
					if (onLand (y) && clearWays (y, false) && clearOf (y, 1.0, (int)box.size () - 1, (int)box.size () - 1)) { put (y); yard = true, emit (y, g * st.storey + r (0.4, 0.9), LOWRISE, g, st.storey), yard = false; break; }
				}
				nth++;
				if (in > 9.0 && r () < 0.35) tree (m + t * (o.d + 0.7 * in), u, 0, 0, r (7.0, 12.0), r.s);
				break; }
			case HIGH: {
				if (!place (o, depth, 1.0, false)) { nth += 2; break; }
				o.w *= 0.97;
				tower (o, z, r);
				break; }
			case OFFICES: {
				double full = std::clamp ((us ? 0.66 : 0.45) + (us ? 0.7 : 1.1) * z.core, 0.0, 0.92);
				if (r () > full) { nth++; break; }
				double x = r ();
				int s = (int)floor (x < 0.5 ? r (1.0, 3.9) : r (st.midStoreys[0], st.midStoreys[1] + 0.99));
				o.w *= us ? r (0.88, 1.0) : r (0.8, 1.0);
				if (!place (o, depth * r (0.75, 1.0), 1.0, true)) { nth++; break; }
				put (o), emit (o, s * 3.6 + 1.0, s < 4 ? LOWRISE : MIDRISE, s, 3.6);
				break; }
			case TERRACE: {
				if (r () > pLot * 1.1) { nth++; break; }
				double x = r ();
				int s = std::max (1, st.even ? base : base + (x < 0.2 ? -1 : x > 0.85 ? 1 : 0));
				if (st.even) r.s = Hash (bseed, 0xa110 + c); // (one builder: the same depth and roof)
				if (!place (o, depth * r (0.88, 1.08), 0.8, false)) { nth++; break; }
				put (o), emit (o, s * 3.0 + r (0.8, 2.5), LOWRISE, s, 3.0);
				if (0.5 * avail - o.d > 7.0 && r () < 0.4) tree (m + t * (o.d + r (4.0, 7.0)), u, 0, 0, r (5.0, 9.0), r.s);
				break; }
			case BLOCKS: {
				if (r () > pLot) { nth++; break; }
				int s = tall ? (int)floor (r (tall[0], tall[1] + 0.99)) : (int)floor (r (3.0, 6.99));
				if (!tall && r () < st.highrise * 4.0) s += (int)r (4.0, 9.0);
				o.w = std::min (w * r (0.62, 0.85), 58.0);
				if (!place (o, depth, 0.0, true)) { nth++; break; }
				put (o), emit (o, s * st.storey + 1.5, MIDRISE, s, st.storey);
				for (int i = 0; i < 3; i++) tree (m + u * (r (-0.5, 0.5) * w) + t * (i ? o.d + r (4.0, 12.0) : -0.4 * set), u, 0, 0, r (7.0, 13.0), r.s);
				break; }
			case SHEDS: {
				if (r () > pLot) { nth++; break; }
				o.w = w * r (0.6, 0.85);
				double h = r (6.5, 12.0);
				if (!place (o, depth, 0.0, true)) { nth++; break; }
				put (o), emit (o, h, INDUSTRIAL, 1, h - 1.0);
				break; }
			case STORES: {
				if (r () > 0.85 * pLot) { nth++; break; }
				o.w = w * r (0.55, 0.9);
				if (!place (o, depth, 0.0, true)) { nth++; break; }
				put (o), emit (o, r (5.0, 7.5), us ? LOWRISE : INDUSTRIAL, 1, 4.4);
				if (us) {
					Obb lot{ m - t * (0.5 * (set - 1.0)), u, w * 0.96, set - 1.0 };
					used.push_back (lot);
					prop (PROP_ASPHALT, lot.c, u, lot.w, lot.d, 0, r.s);
					CarPark (lot.c - u * (0.5 * lot.w) - t * (0.5 * lot.d), u, t, lot.w, lot.d, 0.55, r.s, [&](P2) { return true; }, prop);
					for (int e = -1; e <= 1; e += 2) prop (PROP_DRIVE, m + u * (e * (0.5 * lot.w - 3.4)) - t * (set + 0.5 * q.walk), t, q.walk + 2.0, 6.0, 0, r.s); // (in and out)
					if (r () < 0.65) prop (PROP_SIGN, m - t * (set + 0.9) + u * (r (-0.25, 0.25) * w), t, r (2.0, 3.6), 0.35, r (4.5, 9.0), r.s);
				} else if (set > 14.0) { // (its car park: asphalt, rows of cars)
					prop (PROP_DRIVE, m - t * (0.5 * (set - 1.5)), u, w * 0.94, set - 1.5, 0, r.s);
					if (what & 4) for (int row = 0; row < 2; row++) for (double x = -0.44 * w; x < 0.44 * w; x += 2.75) {
						Rnd rr (Hash (r.s, (uint64_t)((x + 200.0) * 8.0) * 2 + row));
						P2 p = m + u * x - t * (row ? set - 4.0 : 4.5);
						if (rr () < 0.48) prop (PROP_CAR, p, rr () < 0.6 ? t : t * -1.0, rr (4.1, 5.2), rr (1.75, 1.95), rr (1.45, 1.8), rr.s);
					}
				}
				break; }
			case HOUSES: {
				if (r () >= pLot + 0.1) { nth += 2; break; }
				int s = r () < st.houseStoreys - 1.0 ? 2 : 1;
				double hw = std::min (st.houseW * r (0.8, 1.2), (st.fronts == Style::HOUSES ? 0.91 : 0.84) * w), hd = st.houseD * r (0.8, 1.2), sl_ = r (-0.5, 0.5) * (0.9 * w - hw), back = r (0.0, 2.5);
				double x = r (-0.035, 0.035);
				P2 g{ u.x - x * u.y, u.y + x * u.x }, h{ -g.y, g.x };
				o = { m + u * sl_ + t * (back + 0.5 * hd), g, hw, hd };
				if (0.5 * avail < hd + back - 1.0 || !onLand (o) || !clearWays (o, true, 0.0) || !clearOf (o, -1.2, INT_MAX, 0)) { nth += 2; break; }
				put (o);
				if (st.fronts == Style::HOUSES && r () < 0.2) { // (a small block of flats among them)
					const int fl = r () < 0.6 ? 3 : 4;
					emit (o, fl * st.storey + 0.9, LOWRISE, fl, st.storey);
				} else emit (o, s * 2.8 + r (1.8, 3.2), HOUSE, s, 2.8);
				double side = r () < 0.5 ? -1.0 : 1.0; // (the garage's)
				if (r () < st.houseWing) {
					double ww = std::min (6.4, 0.5 * hw), wd = r (5.0, 7.5), fr = r () < 0.65 ? -0.5 : 0.5;
					Obb y{ o.c + g * (side * 0.5 * (hw - ww)) + h * (fr * (hd + wd - 2.0)), h, wd + 1.0, ww };
					if (clearWays (y, true)) emit (y, 2.7 + r (1.2, 2.0), HOUSE, 1, 2.7); else nth++;
				} else nth++;
				if (!(what & 6)) break;
				// the drive, a car on it, the path to the door, fences, trees
				P2 gp = m + u * (sl_ + side * 0.5 * (hw - 5.0));
				double dl = set + q.walk + back + 0.5;
				prop (PROP_DRIVE, gp - t * (0.5 * (set + q.walk) - 0.5 * back), t, dl, us ? 4.9 : 3.0, 0, r.s);
				if (r () < 0.55) prop (PROP_CAR, gp - t * (set - 3.6) + u * r (-0.9, 0.9) * (us ? 1.0 : 0.2), r () < 0.7 ? t : t * -1.0, r (4.2, 5.3), r (1.75, 1.98), r (1.45, 1.85), r.s);
				prop (PROP_PATH, m + u * (sl_ - side * 0.15 * hw) - t * (0.5 * (set + q.walk) - 0.5 * back), t, dl, 1.2, 0, r.s);
				double lot = std::min (0.5 * avail, us ? 34.0 : 26.0), fy = back + fenceD * 0.7;
				uint8_t fk = us || r () < 0.4 ? PROP_FENCE : PROP_HEDGE;
				double fh = us ? 1.85 : r (1.1, 1.8);
				if (lot > fy + 6.0) {
					P2 e = m + u * (0.5 * w) + t * (0.5 * (fy + lot));
					if (clearWays ({ e, t, lot - fy, 0.3 }, true)) prop (fk, e, t, lot - fy, 0.08, fh, r.s);
					if (0.5 * avail < 55.0 && clearWays ({ m + t * (lot - 0.1), u, w, 0.3 }, true)) prop (fk, m + t * (lot - 0.1), u, w, 0.08, fh, r.s + 1);
				}
				if (!us) prop (r () < 0.5 ? PROP_HEDGE : PROP_FENCE, m - t * (set - 0.4) - u * (side * 2.0), u, std::max (2.0, w - 5.0), 0.08, r (0.9, 1.4), r.s + 2);
				int nt = (int)(r (0.0, us ? 3.9 : 2.9) * st.trees);
				for (int i = 0; i < nt; i++) {
					P2 p = i == 0 ? m - t * r (0.25, 0.6) * set - u * (side * r (0.1, 0.42) * w) : m + u * (r (-0.45, 0.45) * w) + t * (back + hd + r (3.0, 12.0));
					if (i && Dot (p - m, t) > lot) continue;
					if (clearWays ({ p, u, 0.6, 0.6 }, true) && clearOf ({ p, u, 1.0, 1.0 }, -1.0, INT_MAX, 0)) prop (PROP_TREE, p, u, 0, 0, us ? r (7.0, 14.0) : r (4.5, 9.0), r.s);
				}
				break; }
			}
		}
		// houses round a dead end's tip
		if (type == HOUSES && c1 > 0.94) {
			P2 tip = P (i1), e = u1;
			double rad = kerb + set + (us ? 4.0 : 0.0);
			for (int i = -1; i <= 1; i++) {
				Rnd r (Hash (Hash (bseed, 0xdead + c), i + 1));
				double an = i * 0.95, hw = st.houseW * r (0.75, 1.0), hd = st.houseD * r (0.8, 1.1);
				P2 g{ e.x * cos (an) - e.y * sin (an), e.x * sin (an) + e.y * cos (an) }; // (outwards)
				Obb o{ tip + g * (rad + 0.5 * hd), { g.y, -g.x }, hw, hd };
				if (r () > pLot || !onLand (o) || !clearWays (o, true) || !clearOf (o, -1.0, INT_MAX, 0)) { nth++; continue; }
				put (o), emit (o, 2.8 + r (1.8, 3.2), HOUSE, 1, 2.8);
				prop (PROP_DRIVE, tip + g * (0.5 * (q.half + rad)) + P2{ -g.y, g.x } * 3.0, g, rad - q.half + 0.5, us ? 4.9 : 3.0, 0, r.s);
			}
		}
	}

	touch = 0, alike = 0, styleNow = styleMid;
	auto inside = [&](P2 p) {
		bool in = false;
		for (size_t i = 0, j = poly.size () - 1; i < poly.size (); j = i++)
			if ((poly[i].y > p.y) != (poly[j].y > p.y) && p.x < poly[j].x + (poly[i].x - poly[j].x) * (p.y - poly[j].y) / (poly[i].y - poly[j].y)) in = !in;
		return in;
	};
	if (us) for (size_t ai = 0; ai < C.areas.size (); ai++) { // (what a car park leaves out in its middle is mostly a building)
		const OsmCity::Area &A = C.areas[ai];
		if (A.kind != L_PARKING || A.nr < 2 || A.x1 < F.x0 || A.x0 > F.x1 || A.y1 < F.y0 || A.y0 > F.y1) continue;
		for (uint32_t k = A.r0; k < A.r0 + A.nr; k++) {
			const OsmCity::Ring &g = C.rings[k];
			if (g.n < 3) continue;
			auto at = [&](uint32_t i) { PF p = C.apts[g.p0 + i % g.n]; return P2{ p.x, p.y }; };
			P2 e{ 1, 0 }, o0 = at (0);
			double ll = 0.0, u0 = 1e9, u1 = -1e9, v0 = 1e9, v1 = -1e9;
			for (uint32_t i = 0; i < g.n; i++) if (P2 d = at (i + 1) - at (i); Len (d) > ll) ll = Len (d), e = Unit (d);
			const P2 z{ -e.y, e.x };
			for (uint32_t i = 0; i < g.n; i++) { P2 d = at (i) - o0; double a = Dot (d, e), b = Dot (d, z); u0 = std::min (u0, a), u1 = std::max (u1, a), v0 = std::min (v0, b), v1 = std::max (v1, b); }
			Obb o{ o0 + e * (0.5 * (u0 + u1)) + z * (0.5 * (v0 + v1)), e, u1 - u0 - 5.0, v1 - v0 - 5.0 };
			if (o.w < 11.0 || o.d < 9.0 || o.w > 160.0 || o.d > 120.0 || !inside (o.c)) continue;
			const Dist zz = district (o.c);
			if (zz.clr < 0.5) continue;
			auto free = [&] { // (none of it on the car park)
				for (int i = -2; i <= 2; i++) for (int j = -2; j <= 2; j++) { P2 q = o.c + e * (0.25 * i * o.w) + z * (0.25 * j * o.d); if (C.Land (q.x, q.y) == L_PARKING) return false; }
				return onLand (o) && clearWays (o, true) && clearOf (o, -1.0, INT_MAX, 0);
			};
			bool ok = false;
			for (int t = 0; t < 4 && !(ok = free ()); t++) o.w *= 0.84, o.d *= 0.84;
			if (!ok || o.w < 8.0 || o.d < 8.0) continue;
			Rnd r (Hash (0xca46, (uint64_t)k));
			const uint8_t kd = C.Land (o.c.x, o.c.y);
			put (o);
			if (kd == L_INDUSTRY || kd == L_RETAIL || o.w * o.d > 2600.0) { double h = r (6.5, 10.0); emit (o, h, INDUSTRIAL, 1, h - 1.0); }
			else { int s = 1 + (int)(r () * (zz.dt > 0.3 ? 5.0 : 3.0)); emit (o, s * 3.8 + 0.8, s < 4 ? LOWRISE : MIDRISE, s, 3.8); }
		}
	}
	// inside large blocks: what does not front a street (schools, works, malls; the courts of Paris)
	if (F.area > 1500.0 && F.area < 3e6 && !v.empty ()) {
		P2 ax{ 1, 0 };
		double l = 0.0;
		for (int i = 0; i < n; i++) if (Len (P (i + 1) - P (i)) > l) l = Len (P (i + 1) - P (i)), ax = dirn (i);
		P2 ay{ -ax.y, ax.x };
		const double hw = 0.5 * (F.x1 - F.x0), hh = 0.5 * (F.y1 - F.y0), ext = std::hypot (hw, hh);
		const bool court = !us && F.area < 160000.0;
		yard = court;
		const Style &st = styles[styleMid];
		const bool small = court && st.fronts == Style::HOUSES && houses; // (houses behind houses, down alleys: Tokyo)
		const bool infill = court && st.fronts == Style::HOUSES && !houses; // (... among offices: smaller ones)
		const double step = small ? st.houseLot * 1.12 : infill ? 17.0 : court ? 19.0 : us ? 84.0 : 62.0, loose = us ? 0.05 : 0.25; // (US: in rows, car parks between)
		const int m = (int)(ext / step) + 1;
		if (m < 100) for (int j = -m; j <= m; j++) for (int i = -m; i <= m; i++) {
			Rnd r (Hash (Hash (bseed, 0x1157), (uint64_t)((j + 100) * 256 + i + 100)));
			P2 p = mid + ax * ((i + r (-loose, loose)) * step) + ay * ((j + r (-loose, loose)) * step);
			if (p.x < F.x0 || p.x > F.x1 || p.y < F.y0 || p.y > F.y1 || !inside (p)) continue;
			const uint8_t k = C.Land (p.x, p.y);
			Obb o{ p, r () < 0.5 || us ? ax : ay, 0, 0 };
			const Dist z = district (p);
			if (z.clr < 0.5 || r () > std::max (SmoothStep (0.05, 0.3, z.lit), z.dt)) continue;
			if (small) {
				if (r () > st.courts * 1.5) { if (r () < 0.25) tree (p, ax, 0, 0, r (4.0, 7.0), r.s); continue; }
				o.w = st.houseW * r (0.85, 1.2), o.d = st.houseD * r (0.8, 1.15);
				if (!onLand (o) || !clearWays (o, true) || !clearOf (o, -0.7, INT_MAX, 0)) { o.w *= 0.8, o.d *= 0.8; if (!onLand (o) || !clearWays (o, true) || !clearOf (o, -0.7, INT_MAX, 0)) continue; }
				const int s = r () < st.houseStoreys - 1.0 ? 2 : r () < 0.5 ? 1 : 3;
				put (o);
				if (r () < 0.22) { const int fl = r () < 0.6 ? 3 : 4; emit (o, fl * st.storey + 0.9, LOWRISE, fl, st.storey); }
				else emit (o, s * 2.8 + r (1.6, 2.8), HOUSE, s, 2.8);
			} else if (court) {
				const bool works = st.fill > 0.0 && (k == L_SCHOOL || k == L_COMMERCE || k == L_RETAIL || k == L_INDUSTRY || k == L_WORKS); // (schools, hospitals, offices)
				if (!works && z.dt < 0.4 && z.lit < 0.6) continue;
				if (r () > (works ? st.fill : infill ? 0.85 : st.courts)) { if (r () < 0.4) tree (p, ax, 0, 0, r (7.0, 13.0), r.s); continue; }
				o.w = r (12.0, 26.0), o.d = r (8.0, 11.0);
				if (infill) o.w = r (9.0, 18.0), o.d = r (8.0, 13.0);
				if (works) o.w = r (20.0, 46.0), o.d = r (11.0, 17.0);
				auto fits = [&] { return onLand (o) && clearWays (o, true) && clearOf (o, infill ? -1.0 : works ? -6.0 : -2.5, INT_MAX, 0); };
				if (!fits ()) { o.w *= 0.6; if (!fits ()) { o.u = P2{ -o.u.y, o.u.x }; if (!fits ()) continue; } }
				int s = (int)floor (infill ? r (3.0, 8.99) : r (2.0, 5.99));
				put (o), emit (o, s * st.storey + 1.0, s < 3 ? LOWRISE : MIDRISE, s, st.storey);
			} else {
				if (k != L_INDUSTRY && k != L_RETAIL && k != L_COMMERCE && k != L_SCHOOL) continue;
				const bool sh = k == L_INDUSTRY || k == L_RETAIL;
				o.w = us ? r (46.0, 76.0) : sh ? r (34.0, 56.0) : r (28.0, 55.0), o.d = sh ? r (22.0, 44.0) : r (13.0, 20.0);
				if (!onLand (o) || !clearWays (o, true) || !clearOf (o, -6.0, INT_MAX, 0)) { o.w *= 0.55, o.d *= 0.6; if (!onLand (o) || !clearWays (o, true) || !clearOf (o, -5.0, INT_MAX, 0)) continue; }
				put (o);
				if (sh) { double h = r (6.5, 12.0); emit (o, h, INDUSTRIAL, 1, h - 1.0); }
				else { int s = (int)floor (k == L_COMMERCE ? r (2.0, us ? 6.0 : 7.0) : r (1.0, 4.0)); emit (o, s * 3.6 + 1.0, s < 4 ? LOWRISE : MIDRISE, s, 3.6); }
			}
		}
	}
	// the ground left free in an American block: cut into lots, each with a use by the map's land and the
	// district (car parks, yards, lawns); strips of grass between them
	if (!us || !(what & 6) || F.area < 900.0 || F.area > 3e6 || poly.size () < 3) return;
	{
		P2 ax{ 1, 0 };
		double l = 0.0;
		for (size_t i = 0; i < poly.size (); i++) { P2 d = poly[(i + 1) % poly.size ()] - poly[i]; if (Len (d) > l) l = Len (d), ax = Unit (d); }
		const P2 ay{ -ax.y, ax.x };
		double u0 = 1e30, u1 = -1e30, v0 = 1e30, v1 = -1e30;
		for (P2 p : poly) { double u = Dot (p - mid, ax), w = Dot (p - mid, ay); u0 = std::min (u0, u), u1 = std::max (u1, u), v0 = std::min (v0, w), v1 = std::max (v1, w); }
		const double g = F.area < 2.5e5 ? 2.5 : 5.0;
		const int nx = (int)ceil ((u1 - u0) / g), ny = (int)ceil ((v1 - v0) / g);
		if (nx < 4 || ny < 4 || (double)nx * ny > 6e5) return;
		std::vector<uint8_t> free ((size_t)nx * ny, 0);
		std::vector<double> xs;
		for (int j = 0; j < ny; j++) { // (within the block)
			const double y = v0 + (j + 0.5) * g;
			xs.clear ();
			for (size_t i = 0, k = poly.size () - 1; i < poly.size (); k = i++) {
				double ya = Dot (poly[k] - mid, ay), yb = Dot (poly[i] - mid, ay);
				if ((ya > y) != (yb > y)) { double xa = Dot (poly[k] - mid, ax), xb = Dot (poly[i] - mid, ax); xs.push_back (xa + (xb - xa) * (y - ya) / (yb - ya)); }
			}
			std::sort (xs.begin (), xs.end ());
			for (size_t k = 0; k + 1 < xs.size (); k += 2)
				for (int i = std::max (0, (int)ceil ((xs[k] - u0) / g - 0.5)); i < nx && u0 + (i + 0.5) * g < xs[k+1]; i++) free[(size_t)j * nx + i] = 1;
		}
		auto place = [&](int i, int j) { return mid + ax * (u0 + (i + 0.5) * g) + ay * (v0 + (j + 0.5) * g); };
		auto take = [&](P2 a, P2 b, double r) { // (all within r of a line)
			double xa = (Dot (a - mid, ax) - u0) / g, ya = (Dot (a - mid, ay) - v0) / g, xb = (Dot (b - mid, ax) - u0) / g, yb = (Dot (b - mid, ay) - v0) / g, rr = r / g;
			int i0 = std::max (0, (int)floor (std::min (xa, xb) - rr)), i1 = std::min (nx - 1, (int)ceil (std::max (xa, xb) + rr)), j0 = std::max (0, (int)floor (std::min (ya, yb) - rr)), j1 = std::min (ny - 1, (int)ceil (std::max (ya, yb) + rr));
			double dx = xb - xa, dy = yb - ya, l2 = std::max (1e-9, dx * dx + dy * dy);
			for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
				double px = i + 0.5 - xa, py = j + 0.5 - ya, t = std::clamp ((px * dx + py * dy) / l2, 0.0, 1.0);
				px -= t * dx, py -= t * dy;
				if (px * px + py * py < rr * rr) free[(size_t)j * nx + i] = 0;
			}
		};
		std::unordered_set<uint32_t> seen;
		C.SegsNear (mid.x, mid.y, 0.5 * std::max (F.x1 - F.x0, F.y1 - F.y0) + 20.0, [&](const OsmCity::Seg &s, uint32_t id) {
			if (std::max (s.a.x, s.b.x) < F.x0 - 40.0f || std::min (s.a.x, s.b.x) > F.x1 + 40.0f || std::max (s.a.y, s.b.y) < F.y0 - 40.0f || std::min (s.a.y, s.b.y) > F.y1 + 40.0f || !seen.insert (id).second) return true;
			const uint8_t cls = C.ways[C.edges[s.edge].way].cls;
			take ({ s.a.x, s.a.y }, { s.b.x, s.b.y }, s.half + (cls == W_SERVICE ? 1.4 : s.walk + 1.6));
			return true;
		});
		auto takeBox = [&](const Obb &o, double m) { // (along its middle, as thick as it is)
			double lo = std::min (o.w, o.d), hi = std::max (o.w, o.d);
			P2 d = o.w >= o.d ? o.u : P2{ -o.u.y, o.u.x }, z{ -d.y, d.x };
			const int k = std::max (1, (int)ceil (lo / g));
			for (int i = 0; i < k; i++) { P2 c = o.c + z * (((i + 0.5) / k - 0.5) * lo); take (c - d * (0.5 * hi), c + d * (0.5 * hi), std::max (0.75 * g, 0.5 * lo / k) + m); }
		};
		for (const Obb &o : box) takeBox (o, houses ? 5.0 : 2.4);
		for (const Obb &o : used) takeBox (o, 1.6);
		std::vector<uint8_t> land ((size_t)nx * ny, 0);
		const bool dense = !houses && styles[styleMid].fronts != Style::MIXED; // (closed fronts on streets of homes too: New York)
		for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
			uint8_t &f = free[(size_t)j * nx + i];
			if (!f) continue;
			P2 p = place (i, j);
			float sd;
			const uint8_t k = land[(size_t)j * nx + i] = C.Land (p.x, p.y, &sd);
			if (sd < 5.0f || !(k == L_NONE || k == L_COMMERCE || k == L_RETAIL || k == L_INDUSTRY || k == L_WORKS || k == L_SCHOOL || (k == L_RESIDENTIAL && dense)) || (houses && k == L_NONE)) f = 0;
		}
		auto taken = [&](P2) { return true; };
		std::vector<int> high (nx), st_;
		const int capW = (int)(96.0 / g), capH = (int)(73.0 / g), least = std::max (3, (int)ceil (13.0 / g));
		for (int lot = 0; lot < 90; lot++) {
			// the largest free rectangle (no larger than a lot)
			int best = 0, bi = 0, bj = 0, bw = 0, bh = 0;
			std::fill (high.begin (), high.end (), 0);
			for (int j = 0; j < ny; j++) {
				st_.clear ();
				for (int i = 0; i <= nx; i++) {
					const int h = i < nx ? (high[i] = free[(size_t)j * nx + i] ? high[i] + 1 : 0) : 0;
					while (!st_.empty () && high[st_.back ()] >= h) {
						const int hh = high[st_.back ()];
						st_.pop_back ();
						const int left = st_.empty () ? 0 : st_.back () + 1, w = i - left;
						if (w < least || hh < least) continue;
						const int cw = std::min (w, capW), ch = std::min (hh, capH);
						if (cw * ch > best) best = cw * ch, bi = left, bj = j - hh + 1, bw = cw, bh = ch;
					}
					if (i < nx) st_.push_back (i);
				}
			}
			if (best * g * g < 330.0) break;
			for (int j = bj; j < bj + bh; j++) for (int i = std::max (0, bi - 1); i < std::min (nx, bi + bw + 1); i++) free[(size_t)j * nx + i] = 0;
			for (int j : { bj - 1, bj + bh }) if (j >= 0 && j < ny) for (int i = bi; i < bi + bw; i++) free[(size_t)j * nx + i] = 0;
			Rnd r (Hash (bseed, 0x107000 + lot));
			const uint8_t k = land[(size_t)(bj + bh / 2) * nx + bi + bw / 2];
			// (its long side along a)
			P2 a = ax, b = ay, c = mid + ax * (u0 + (bi + 0.5 * bw) * g) + ay * (v0 + (bj + 0.5 * bh) * g);
			double lw = bw * g, ld = bh * g;
			if (ld > lw) { std::swap (lw, ld); a = ay, b = ax * -1.0; }
			double la, lo;
			Vector up (dirOf (c, la, lo));
			const Dist z = district (c);
			if (z.clr < 0.5) continue;
			const bool town = z.core > 0.10 || z.dt > 0.4;
			if (k == L_RESIDENTIAL && !town) continue;
			const bool lived = z.lit > 0.12 || town;
			enum { LAWN, PARK, YARD, GRAVEL, PLAZA } use = LAWN;
			const double x = r ();
			if (!lived) use = k == L_INDUSTRY && x < 0.5 ? GRAVEL : LAWN;
			else if (k == L_RETAIL) use = x < 0.88 ? PARK : LAWN;
			else if (k == L_COMMERCE) use = x < 0.66 ? PARK : x < 0.76 && town ? PLAZA : LAWN;
			else if (k == L_INDUSTRY) use = x < 0.22 ? PARK : x < 0.68 ? YARD : x < 0.86 ? GRAVEL : LAWN;
			else if (k == L_WORKS) use = x < 0.8 ? GRAVEL : LAWN;
			else if (k == L_SCHOOL) use = x < 0.35 && lot > 0 ? PARK : LAWN;
			else if (styles[styleMid].fronts != Style::MIXED) use = town && x < 0.22 ? PARK : town && x < 0.55 ? PLAZA : LAWN; // (yards behind closed fronts)
			else if (town) use = x < 0.70 ? PARK : x < 0.80 ? PLAZA : LAWN;
			else if (shops) use = x < 0.45 ? PARK : LAWN;
			if (use == PARK && ld < 12.5) use = LAWN;
			const P2 corner = c - a * (0.5 * lw) - b * (0.5 * ld);
			if (use != LAWN) { // the way in: from the nearest street
				double least_ = 70.0;
				P2 from, d;
				for (int e = 0; e < 4; e++) {
					P2 dd = e < 2 ? b * (e ? 1.0 : -1.0) : a * (e & 1 ? 1.0 : -1.0), ff = c + dd * (0.5 * (e < 2 ? ld : lw)) + (e < 2 ? a : b) * (r (-0.3, 0.3) * (e < 2 ? lw : ld));
					double t = room (ff, dd, 70.0);
					if (t < least_ && clearOf ({ ff + dd * (0.5 * t), dd, std::max (1.0, t), 6.0 }, 0.0, INT_MAX, 0)) least_ = t, from = ff, d = dd;
				}
				if (least_ < 69.0) prop (PROP_DRIVE, from + d * (0.5 * (least_ + 3.0)), d, least_ + 5.0, 6.5, 0, r.s);
			}
			auto fence = [&](double high) { // (about the lot, a gate in the middle of each side)
				for (int e = 0; e < 4; e++) {
					const bool lng = e < 2;
					P2 s = lng ? b * (e ? 1.0 : -1.0) : a * (e & 1 ? 1.0 : -1.0), f = lng ? a : b;
					const double len = lng ? lw : ld, off = 0.5 * (lng ? ld : lw) - 0.4;
					for (int h = -1; h <= 1; h += 2) prop (PROP_FENCE, c + s * off + f * (h * (0.25 * len + 2.2)), f, 0.5 * len - 4.4, 0.06, high, Hash (r.s, e * 2 + h));
				}
			};
			switch (use) {
			case PARK:
				prop (PROP_ASPHALT, c, a, lw, ld, 0, r.s);
				CarPark (corner, a, b, lw, ld, town ? r (0.45, 0.85) : k == L_RETAIL ? r (0.3, 0.7) : r (0.2, 0.6), r.s, taken, prop);
				break;
			case YARD: case GRAVEL: {
				prop (use == YARD ? PROP_YARD : PROP_GRAVEL, c, a, lw, ld, 0, r.s);
				if (ld > 20.0 && r () < 0.8) fence (2.3);
				// lorries backed to one side, rows of containers, cars of those who work there
				const double hw = 0.5 * lw - 3.0, hd = 0.5 * ld - 3.0;
				double at = -hd;
				if (ld > 24.0 && r () < 0.8) {
					for (double s = -hw + 2.0; s < hw - 2.0; s += 4.2) { Rnd q (Hash (r.s, 0x7c + (uint64_t)((s + 200.0) * 10.0))); if (q () < 0.42) prop (PROP_TRUCK, c + a * s + b * (at + 8.6), q () < 0.8 ? b : b * -1.0, q () < 0.75 ? 16.2 : 9.5, 2.55, 4.05, q.s); }
					at += 28.0;
				}
				const double most = r (0.35, 0.85);
				for (; at + 2.6 < hd; at += r (0.0, 1.0) < 0.5 ? 2.75 : 11.5) {
					Rnd q (Hash (r.s, 0xb0c5 + (uint64_t)((at + 200.0) * 10.0)));
					for (double s = -hw + 6.5; s < hw - 6.2; s += 12.7) {
						if (q () > most) continue;
						const bool half = q () < 0.25;
						const int up_ = q () < 0.45 ? 1 : q () < 0.7 ? 2 : 3;
						prop (PROP_CONTAINER, c + a * (s + (half ? 3.0 : 0.0)) + b * (at + 1.3), a, half ? 6.06 : 12.19, 2.44, 2.59 * up_, q.s);
					}
				}
				break; }
			case PLAZA:
				prop (PROP_PLAZA, c, a, lw, ld, 0, r.s);
				for (double s = 6.0; s < lw - 5.0; s += 9.0) for (int e = -1; e <= 1; e += 2) {
					P2 p = corner + a * s + b * (0.5 * ld + e * (0.5 * ld - 4.5));
					prop (PROP_ISLAND, p, a, 2.4, 2.4, 0, r.s), prop (PROP_TREE, p, a, 0, 0, r (6.0, 10.0), Hash (r.s, (uint64_t)(s * 4.0) + e));
				}
				break;
			default: { // grass: trees along its edges and in clumps
				const double per = town ? 130.0 : 210.0;
				const int m = std::min (60, (int)(lw * ld / per));
				for (int i = 0; i < m; i++) {
					double s = r (-0.5, 0.5), t = r (-0.5, 0.5);
					if (r () < 0.6) (r () < 0.5 ? s : t) = r () < 0.5 ? r (-0.5, -0.4) : r (0.4, 0.5);
					prop (PROP_TREE, c + a * (s * lw) + b * (t * ld), a, 0, 0, r (6.0, 13.0), Hash (r.s, i));
				}
				if (dense && ld > 12.5 && Hash (r.s, 0xfe) % 5 < 3) fence (1.4); // (a garden between houses)
				if (town && ld > 18.0) prop (PROP_PATH, c, Unit (a * lw + b * (r () < 0.5 ? ld : -ld)), std::hypot (lw, ld), 2.0, 0, r.s);
				break; }
			}
		}
	}
}

std::shared_ptr<const CityMap::RealBlock> CityMap::WideBlockOf (RealCity *f, uint32_t face, std::vector<ElevationTile> *etile)
{
	const uint64_t key = ((uint64_t)f->id << 40) | ((uint64_t)face << 3) | 1u;
	{
		std::unique_lock<std::mutex> lk (netMtx);
		for (;;) {
			if (auto it = wideBlocks.find (key); it != wideBlocks.end ()) return it->second;
			if (wideMaking.insert (key).second) break;
			netDone.wait (lk);
		}
	}
	auto B = std::make_shared<RealBlock> ();
	try {
		MakeRealBlock (f, face, 1, *B, etile);
	} catch (...) { // (Yield)
		std::lock_guard<std::mutex> lk (netMtx);
		wideMaking.erase (key);
		netDone.notify_all ();
		throw;
	}
	B->b.shrink_to_fit ();
	std::lock_guard<std::mutex> lk (netMtx);
	if (wideCount > 200000) wideBlocks.clear (), wideCount = 0; // (some 20 MB)
	wideCount += B->b.size () + 8;
	wideBlocks[key] = B;
	wideMaking.erase (key);
	netDone.notify_all ();
	return B;
}

std::shared_ptr<const CityMap::RealBlock> CityMap::RealBlockOf (RealCity *f, uint32_t face, int what, std::vector<ElevationTile> *etile)
{
	const uint64_t key = ((uint64_t)f->id << 40) | ((uint64_t)face << 3) | (uint64_t)what;
	{
		// (one thread makes a block, the others that want it wait for it)
		std::unique_lock<std::mutex> lk (netMtx);
		for (;;) {
			auto it = realBlocks.find (key);
			if (it != realBlocks.end ()) { it->second.second = ++netClock; return it->second.first; }
			if (realMaking.insert (key).second) break;
			netDone.wait (lk);
		}
	}
	auto B = std::make_shared<RealBlock> ();
	MakeRealBlock (f, face, what, *B, etile);
	B->b.shrink_to_fit (), B->p.shrink_to_fit ();
	std::lock_guard<std::mutex> lk (netMtx);
	realCount += B->b.size () + B->p.size () + 8;
	if (realCount > 500000) { // (the older half out)
		std::vector<uint64_t> u;
		for (auto &d : realBlocks) u.push_back (d.second.second);
		if (u.size () > 1) {
			std::nth_element (u.begin (), u.begin () + u.size () / 2, u.end ());
			uint64_t lim = u[u.size () / 2];
			for (auto i = realBlocks.begin (); i != realBlocks.end (); )
				if (i->second.second <= lim) realCount -= i->second.first->b.size () + i->second.first->p.size () + 8, i = realBlocks.erase (i); else ++i;
		}
	}
	realMaking.erase (key);
	netDone.notify_all ();
	realBlocks[key] = { B, ++netClock };
	return B;
}

/// a cell's box in a city's plane; false: outside
bool CityMap::RealBox (const RealCity *f, int row, int col, double box[4], std::shared_ptr<const OsmCity> &C) const
{
	int nr = Rows (), nc = Cols (row);
	double la = -Pi05 + row * Pi / nr, lo = -Pi + col * Pi2 / nc;
	if (la > f->lat + f->hlat || la + Pi / nr < f->lat - f->hlat) return false;
	double d = std::remainder (lo - f->lng, Pi2);
	if (d > f->hlng || d + Pi2 / nc < -f->hlng) return false;
	C = Real (const_cast<RealCity*> (f));
	if (!C) return false;
	box[0] = d * C->kx, box[1] = (d + Pi2 / nc) * C->kx, box[2] = (la - f->lat) * C->R, box[3] = (la + Pi / nr - f->lat) * C->R;
	return true;
}

void CityMap::MakeReal (int row, int col, double minHeight, std::vector<Building> &out, std::vector<ElevationTile> *etile, OwnBlocks *own)
{
	ElevationManager *emgr = planet->ElevMgr ();
	const double clat = Pi / Rows (), clng = Pi2 / Cols (row), la0 = -Pi05 + row * clat, lo0 = -Pi + col * clng;
	const Vector cd (Dir (la0 + 0.5 * clat, lo0 + 0.5 * clng)); // (the cell's centre, and its corners' distance squared)
	const double cr2 = 1.02 * std::max ((Dir (la0, lo0) - cd).length2 (), (Dir (la0 + clat, lo0) - cd).length2 ());
	for (auto &fp : real) {
		RealCity *f = fp.get ();
		double bx[4];
		std::shared_ptr<const OsmCity> hold;
		if (!RealBox (f, row, col, bx, hold)) continue;
		const OsmCity &C = *hold;
		const P2 mid{ 0.5 * (bx[0] + bx[1]), 0.5 * (bx[2] + bx[3]) };
		double la, lo, core, hMax, dt;
		C.ToLatLng (mid.x, mid.y, la, lo);
		if (minHeight > 30.0) { // (nothing so high far from the centres, except a few blocks of flats)
			Core (Dir (la, lo), core, hMax, dt);
			if (core < 0.15 || hMax < 60.0) continue;
		}
		std::vector<uint32_t> fs;
		C.FacesNear (bx[0], bx[1], bx[2], bx[3], fs);
		for (uint32_t k : fs) {
			const OsmCity::Face &F = C.faces[k];
			if (F.x1 + 60.0f < bx[0] || F.x0 - 60.0f > bx[1] || F.y1 + 60.0f < bx[2] || F.y0 - 60.0f > bx[3]) continue;
			std::shared_ptr<const RealBlock> B;
			if (!own) B = RealBlockOf (f, k, 1, etile);
			else { // (as RealBlockOf, the cache only looked into: a far view's blocks would drive out the near ones)
				const uint64_t key = ((uint64_t)f->id << 40) | ((uint64_t)k << 3) | 1u;
				std::shared_ptr<const RealBlock> &o = (*own)[key];
				if (!o) {
					std::lock_guard<std::mutex> lk (netMtx);
					if (auto it = realBlocks.find (key); it != realBlocks.end ()) o = it->second.first;
				}
				if (!o && std::max (F.x1 - F.x0, F.y1 - F.y0) > 400.0f) o = WideBlockOf (f, k, etile);
				if (!o) {
					auto m = std::make_shared<RealBlock> ();
					MakeRealBlock (f, k, 1, *m, etile);
					o = m;
				}
				B = o;
			}
			const GroundClearing &g = planet->Clearing ();
			const bool bases = g.Any (); // [basebuilder] (none on a player's base)
			Yield ();
			for (const Building &b : B->b) {
				if (b.h - b.sunk < minHeight) continue;
				const Vector d (b.pos.unit ());
				if ((d - cd).length2 () > cr2 || !CellHas (row, col, d)) continue; // (a wide block: thousands of things in many cells)
				if (!(bases && g.Cleared (d) < CLEAR_MARGIN + 0.5 * std::hypot (b.w, b.d))) out.push_back (b);
			}
		}
		if (minHeight >= 12.0 || own) continue;

		// bridges, ramps and the quays' walls
		auto elevAt = [&](double x, double y) { double a, o; C.ToLatLng (x, y, a, o); return (emgr ? emgr->Elevation (a, o, 0, etile) : 0.0) + Carve (a, o); }; // (over water: its banks')
		auto beam = [&](P2 a, P2 b, double ha, double hb, double w, double thick, int kind, int looks, uint32_t s) { // (from a to b, tops at ha, hb over the datum)
			double la, lo, lb, lob;
			C.ToLatLng (a.x, a.y, la, lo), C.ToLatLng (b.x, b.y, lb, lob);
			Vector p (Dir (la, lo) * (R + ha)), q (Dir (lb, lob) * (R + hb)), m ((p + q) * 0.5);
			Vector fx ((q - p).unit ()), up (m.unit ());
			up = (up - fx * dotp (fx, up)).unit ();
			Vector fz (crossp (fx, up));
			Building g;
			g.pos = m - up * thick;
			g.rot = Matrix (fx.x, up.x, fz.x, fx.y, up.y, fz.y, fx.z, up.z, fz.z);
			g.w = (float)(q - p).length (), g.d = (float)w, g.h = (float)thick, g.sunk = 0.0f, g.storey = 3.0f;
			g.storeys = (uint16_t)looks, g.kind = (uint8_t)kind, g.style = (uint8_t)f->style, g.seed = s;
			out.push_back (g);
		};
		const bool bases = planet->Clearing ().Any (); // ([basebuilder] raised streets end at a player's base, as those on the ground: CutStreets)
		auto gone = [&](P2 p, double half) { if (!bases) return false; double a, o; C.ToLatLng (p.x, p.y, a, o); return planet->Clearing ().Cleared (Dir (a, o)) < CLEAR_STREET + half; };
		for (uint32_t ei : C.decks) {
			const OsmCity::Edge &e = C.edges[ei];
			const OsmCity::Way &w = C.ways[e.way];
			const bool bridge = w.flags & WF_BRIDGE, water = w.flags & WF_WATER;
			PF pa = C.pts[e.p0], pb = C.pts[e.p0 + e.n - 1];
			const double far = e.len + 30.0;
			if ((pa.x < bx[0] - far && pb.x < bx[0] - far) || (pa.x > bx[1] + far && pb.x > bx[1] + far) || (pa.y < bx[2] - far && pb.y < bx[2] - far) || (pa.y > bx[3] + far && pb.y > bx[3] + far)) continue;
			const double wd = w.w + (bridge ? 2.0 * std::max (0.8, (double)w.walk) : 1.6);
			const std::shared_ptr<const Deck> deck = bridge ? DeckFor (f, C, ei, etile) : nullptr;
			auto top = [&](double s, P2 p) {
				double h = C.Height (e, s);
				double g = bridge ? DeckAt (*deck, s) : std::max (elevAt (p.x, p.y), DeckFloor (C, p.x, p.y)); // (a bridge from bank to bank)
				double lie = !bridge ? -0.05 + 0.11 * std::min (1.0, h / 0.4) : h < 0.1 && (s < 0.1 || s > e.len - 0.1) ? 0.0 : 0.06; // (a ramp's foot runs into the ground)
				return std::pair<double, double> (g + h + lie, h);
			};
			double s = 0.0;
			int nth = 0;
			for (uint32_t i = 0; i + 1 < e.n; i++) {
				P2 a{ C.pts[e.p0 + i].x, C.pts[e.p0 + i].y }, b{ C.pts[e.p0 + i + 1].x, C.pts[e.p0 + i + 1].y };
				const double l = Len (b - a);
				// (pieces of 22 m at most, cut where the crossings at its ends begin)
				// (and where a ramp leaves the ground)
				const double sl = std::max (1e-4, C.Slope (e));
				double cut[6] = { 0.0, e.ja < 0.0f ? 0.0 : e.ja + 1.0 - s, e.jb < 0.0f ? l : e.len - e.jb - 1.0 - s, bridge ? 0.0 : e.ha / sl - s, bridge ? 0.0 : e.len - e.hb / sl - s, l };
				for (double &c : cut) c = std::clamp (c, 0.0, l);
				std::sort (cut, cut + 6);
				std::vector<double> at{ 0.0 };
				for (int g = 0; g < 5; g++) {
					const double x0 = at.back (), x1 = cut[g + 1];
					if (x1 - x0 < 0.4 && (g < 4 || at.size () > 1)) continue;
					const int m = std::max (1, (int)ceil ((x1 - x0) / 22.0));
					for (int k = 1; k <= m; k++) at.push_back (x0 + (x1 - x0) * k / m);
				}
				for (size_t k = 0; k + 1 < at.size (); k++, nth++) {
					double s0 = s + at[k], s1 = s + at[k + 1];
					P2 p = a + (b - a) * (at[k] / std::max (l, 1e-6)), q = a + (b - a) * (at[k + 1] / std::max (l, 1e-6)), c = (p + q) * 0.5;
					if (c.x < bx[0] || c.x >= bx[1] || c.y < bx[2] || c.y >= bx[3]) continue;
					if (gone (c, 0.5 * wd)) continue;
					auto [t0, h0] = top (s0, p);
					auto [t1, h1] = top (s1, q);
					if (!bridge && std::max (h0, h1) < 0.03) continue;
					const double ground = std::min (elevAt (p.x, p.y), elevAt (q.x, q.y)), hc = 0.5 * (h0 + h1);
					const bool slab = bridge && (water || hc > 2.5);
					const uint32_t sd = (uint32_t)Hash (0xdec0 + ei, nth);
					const double sm = 0.5 * (s0 + s1);
					const bool cross = (e.ja >= 0.0f && sm < e.ja + 1.0) || (e.jb >= 0.0f && sm > e.len - e.jb - 1.0); // (no parapet across the street it meets, or on a ramp's foot)
					const int looks = w.cls | (w.flags & WF_ONEWAY ? 16 : 0) | (std::clamp ((int)w.lanes, 0, 7) << 5) | (e.raised ? 256 : 0) | (cross || (!slab && hc < 0.8) ? 512 : 0);
					P2 u = Unit (q - p);
					beam (p - u * 0.15, q + u * 0.15, t0, t1, wd, slab ? 1.25 : std::max (1.0, std::max (t0, t1) - ground + 1.0), DECK, looks, sd);
					if (slab && nth % 2 == 1 && e.len > 26.0) { // (a pier: not on what passes under it)
						bool ok = !C.MainSpan (e, sm);
						Obb o{ c, { -u.y, u.x }, 0.72 * wd, water ? 3.0 : 1.6 };
						C.SegsNear (c.x, c.y, 0.5 * wd + 2.0, [&](const OsmCity::Seg &g, uint32_t) { if (C.edges[g.edge].way != e.way && !(C.ways[C.edges[g.edge].way].flags & WF_BRIDGE) && BoxSeg (o, { g.a.x, g.a.y }, { g.b.x, g.b.y }) < g.half + 0.4) ok = false; return ok; });
						if (ok) {
							double t = 0.5 * (t0 + t1) - 1.1, z = ground - (water ? RIVER_DEPTH + 11.0 : 1.0);
							beam (c - P2{ -u.y, u.x } * (0.36 * wd), c + P2{ -u.y, u.x } * (0.36 * wd), t, t, o.d, t - z, BRIDGE, 1, sd ^ 0x91e5);
						}
					}
				}
				s += l;
			}
		}
		// the big bridges' towers and cables
		for (const OsmCity::Span &S : C.spans) {
			if (S.main < 100.0f || S.cx + 1500.0f < bx[0] || S.cx - 1500.0f > bx[1] || S.cy + 1500.0f < bx[2] || S.cy - 1500.0f > bx[3]) continue;
			auto in = [&](P2 p) { return p.x >= bx[0] && p.x < bx[1] && p.y >= bx[2] && p.y < bx[3]; };
			const double half = 0.5 * S.main, sag = 0.105 * S.main, thick = std::clamp (0.0011 * S.main, 0.45, 0.95), off = 0.5 * S.wide + 0.9;
			auto deck = [&](double d) { return S.High (d); }; // (over the water)
			const double mid = 0.5 * S.len;
			for (int e = -1; e <= 1; e += 2) { // the towers
				P2 u, c = C.Along (S, mid + e * half, u), t{ -u.y, u.x };
				if (!in (c)) continue;
				const double top = deck (mid + e * half) + sag + 3.0, leg = std::clamp (0.007 * S.main, 2.6, 7.0);
				for (int k = -1; k <= 1; k += 2) { P2 q = c + t * (k * (off + 0.35 * leg)); beam (q - u * (0.5 * leg), q + u * (0.5 * leg), top, top, 0.7 * leg, top + 6.0, BRIDGE, 1, 0x70e1); }
				for (double y : { top - 1.0, deck (mid + e * half) + 0.52 * sag, deck (mid + e * half) - 3.0 }) beam (c - t * off, c + t * off, y, y, 0.6 * leg, 0.8 * leg, BRIDGE, 1, 0x70e2);
			}
			const int m = std::clamp ((int)(S.main / 32.0), 8, 40), side = m / 2;
			for (int k = -side; k < m + side; k++) { // the cables, a parabola between the towers, straight down to the deck beyond them; hangers
				auto y = [&](double x) { // (x: -1 to 1 between the towers)
					const double tp = deck (mid - half) + sag + 2.5, a = fabs (x);
					return a <= 1.0 ? deck (mid + x * half) * (1.0 - x * x) + tp * x * x + 2.2 * (1.0 - x * x) : tp + (deck (mid + (x > 0.0 ? 2.0 : -2.0) * half) + 0.5 - tp) * (a - 1.0);
				};
				const double x0 = -1.0 + 2.0 * k / m, x1 = -1.0 + 2.0 * (k + 1) / m;
				P2 u0, u1, a = C.Along (S, mid + x0 * half, u0), b = C.Along (S, mid + x1 * half, u1), c = (a + b) * 0.5;
				if (!in (c) || mid + x0 * half < 0.0 || mid + x1 * half > S.len) continue;
				P2 t{ -u0.y, u0.x }, w{ -u1.y, u1.x };
				for (int g = -1; g <= 1; g += 2) {
					beam (a + t * (g * off), b + w * (g * off), y (x0), y (x1), thick, thick, BRIDGE, 1, 0x70e3);
					const double xm = 0.5 * (x0 + x1), ym = 0.5 * (y (x0) + y (x1)), dm = deck (mid + xm * half);
					P2 v = (u0 + u1) * 0.5, h = c + t * (g * off);
					if (ym - dm > 4.0) beam (h - v * 0.11, h + v * 0.11, ym - 0.5 * thick, ym - 0.5 * thick, 0.22, ym - dm - 0.5 * thick, BRIDGE, 1, 0x70e4);
				}
			}
		}
		const bool us = styles[f->style].american; // (its rivers have banks of earth, its harbours walls)
		const double X = C.hlng * C.kx - 60.0, Y = C.hlat * C.R - 60.0;
		C.Banks (bx[0] - 200.0, bx[1] + 200.0, bx[2] - 200.0, bx[3] + 200.0, [&](PF pa, PF pb, uint32_t area) {
			P2 a{ pa.x, pa.y }, b{ pb.x, pb.y };
			const uint8_t akind = C.areas[area].kind;
			if (std::max (fabs (a.x), fabs (b.x)) > X || std::max (fabs (a.y), fabs (b.y)) > Y) return;
			const double l = Len (b - a);
			if (l < 0.5) return;
			P2 u = Unit (b - a), t{ -u.y, u.x };
			const int m = std::max (1, (int)ceil (l / 24.0));
			for (int k = 0; k < m; k++) {
				P2 p = a + (b - a) * ((double)k / m), q = a + (b - a) * ((double)(k + 1) / m), c = (p + q) * 0.5;
				if (c.x < bx[0] || c.x >= bx[1] || c.y < bx[2] || c.y >= bx[3]) continue;
				double ca, co;
				C.ToLatLng (c.x, c.y, ca, co);
				if (Built (Dir (ca, co), ca, co) < 0.6) continue; // (green banks in the country)
				float sl;
				C.Land (c.x + t.x * 3.0, c.y + t.y * 3.0, &sl);
				P2 in = sl > 0.0f ? t : t * -1.0; // (to the land)
				bool road = false;
				C.SegsNear (c.x, c.y, 0.5 * l / m + 1.0, [&](const OsmCity::Seg &g, uint32_t) { if (C.ways[C.edges[g.edge].way].cls <= W_TRAM && BoxSeg ({ c, u, l / m, 2.0 }, { g.a.x, g.a.y }, { g.b.x, g.b.y }) < g.half + 0.8) road = true; return !road; });
				P2 off = in * -1.3; // (3.4 m thick: the ground's fall to the water, between the mesh's nodes, stays inside)
				P2 la{ p.x + in.x * 2.0, p.y + in.y * 2.0 }, lb{ q.x + in.x * 2.0, q.y + in.y * 2.0 };
				double up = road ? -0.04 : 0.45;
				const double ta = elevAt (la.x, la.y) + up, tb = elevAt (lb.x, lb.y) + up;
				double wa, wo, level, deep = RIVER_DEPTH + 5.5;
				C.ToLatLng (c.x - in.x * 4.0, c.y - in.y * 4.0, wa, wo);
				const bool wet = WaterLevel (wa, wo, level) > 0.0;
				if (wet) deep = std::max (deep, std::max (ta, tb) - level + 2.0); // (down into the water)
				// (a moat's; a pond's low bank is earth, a beach is flat; at the sea's level the map's rivers and basins are a harbour's)
				const bool harbour = akind == L_SEA || (wet && level < 1.0);
				if ((us || akind != L_RIVER) && !((wet || harbour) && (harbour || !us) && std::max (ta, tb) - (wet ? level : 0.0) - up > (harbour ? SEA_WALL : STILL_WALL))) continue;
				// (at a corner that stands out into the water the next one's end is met)
				auto ext = [&](P2 e, double d) { float s; C.Land (e.x + u.x * d * 1.5, e.y + u.y * d * 1.5, &s); const double a = asin (std::clamp (-s / 1.5, 0.0, 1.0)); return 0.3 + std::min (3.2, 3.0 * tan (0.5 * a)); };
				const double ea = k ? 0.3 : ext (a, -1.0), eb = k + 1 < m ? 0.3 : ext (b, 1.0);
				beam (p + off - u * ea, q + off + u * eb, ta, tb, 3.4, deep, BRIDGE, 2, 0x90a1);
			}
		});
	}
}

void CityMap::MakeRealStreets (int row, int col, std::vector<Street> &out, std::vector<ElevationTile> *etile)
{
	ElevationManager *emgr = planet->ElevMgr ();
	for (auto &fp : real) {
		RealCity *f = fp.get ();
		double bx[4];
		std::shared_ptr<const OsmCity> hold;
		if (!RealBox (f, row, col, bx, hold)) continue;
		const OsmCity &C = *hold;
		std::vector<uint32_t> seen;
		C.SegsNear (0.5 * (bx[0] + bx[1]), 0.5 * (bx[2] + bx[3]), 0.5 * std::max (bx[1] - bx[0], bx[3] - bx[2]) + 40.0, [&](const OsmCity::Seg &, uint32_t i) { seen.push_back (i); return true; });
		std::sort (seen.begin (), seen.end ());
		seen.erase (std::unique (seen.begin (), seen.end ()), seen.end ());
		// (heights: from a grid of 60 m where the ground is even, else the place's own: they are slow)
		const int NG = 9;
		const double gx = bx[0] - 30.0, gy = bx[2] - 30.0, st = (std::max (bx[1] - bx[0], bx[3] - bx[2]) + 60.0) / (NG - 1);
		float grid[NG * NG];
		std::fill (grid, grid + NG * NG, 1e30f);
		auto exact = [&](double x, double y) { double la, lo; C.ToLatLng (x, y, la, lo); return emgr ? emgr->Elevation (la, lo, 0, etile) : 0.0; };
		auto elev = [&](double x, double y) {
			double u = (x - gx) / st, v = (y - gy) / st;
			int i = (int)floor (u), j = (int)floor (v);
			if (i < 0 || j < 0 || i >= NG - 1 || j >= NG - 1) return exact (x, y);
			double e[4], lo = 1e30, hi = -1e30;
			for (int k = 0; k < 4; k++) {
				float &g = grid[(j + (k >> 1)) * NG + i + (k & 1)];
				if (g > 1e29f) g = (float)exact (gx + (i + (k & 1)) * st, gy + (j + (k >> 1)) * st);
				e[k] = g, lo = std::min (lo, e[k]), hi = std::max (hi, e[k]);
			}
			if (hi - lo > 1.2) return exact (x, y);
			u -= i, v -= j;
			return (e[0] * (1 - u) + e[1] * u) * (1 - v) + (e[2] * (1 - u) + e[3] * u) * v;
		};
		for (uint32_t i : seen) {
			const OsmCity::Seg &s = C.segs[i];
			const OsmCity::Edge &e = C.edges[s.edge];
			const OsmCity::Way &w = C.ways[e.way];
			const double l = std::hypot (s.b.x - s.a.x, s.b.y - s.a.y);
			std::shared_ptr<const Deck> deck; // (a bridge: MakeReal's)
			const bool bridge = (w.flags & WF_WATER) || (e.raised && (w.flags & WF_BRIDGE));
			if (bridge) {
				if (std::max (s.a.x, s.b.x) < bx[0] || std::min (s.a.x, s.b.x) >= bx[1] || std::max (s.a.y, s.b.y) < bx[2] || std::min (s.a.y, s.b.y) >= bx[3]) continue;
				deck = DeckFor (f, C, s.edge, etile);
			}
			// (long pieces, raised ones: in parts, each of the cell its middle is in)
			const int m = std::max (1, (int)ceil (l / (e.raised || bridge ? 22.0 : 150.0)));
			for (int k = 0; k < m; k++) {
			double mx = s.a.x + (s.b.x - s.a.x) * (k + 0.5) / m, my = s.a.y + (s.b.y - s.a.y) * (k + 0.5) / m;
			if (mx < bx[0] || mx >= bx[1] || my < bx[2] || my >= bx[3]) continue;
			bool paved = styles[f->style].paved; // (no grass beside the walks)
			if (!paved && styles[f->style].american) { double la, lo; C.ToLatLng (mx, my, la, lo); const Quarter *Q = f->At (la, lo); paved = Q && (Q->kind == Q_ROWS || (Q->kind == Q_OFFICES && Q->s[0] >= 8.0)); }
			bool unlit;
			{ double la, lo; C.ToLatLng (mx, my, la, lo); const double v = lights->Sample (la, lo); unlit = v >= 0.0 && v < LIT_MIN; }
			{
				double t0 = (double)k / m, t1 = (double)(k + 1) / m, h = C.Height (e, s.s + l * 0.5 * (t0 + t1));
				Street q;
				auto on = [&](double t) { double la, lo, x = s.a.x + (s.b.x - s.a.x) * t, y = s.a.y + (s.b.y - s.a.y) * t; C.ToLatLng (x, y, la, lo); double d = s.s + l * t, g = C.Height (e, d); return Dir (la, lo) * (R + g + (bridge ? DeckAt (*deck, d) : e.raised ? std::max (exact (x, y) + Carve (la, lo), DeckFloor (C, x, y)) : elev (x, y))); };
				q.a = on (t0), q.b = on (t1), q.width = 2.0f * s.half, q.walk = s.walk;
				q.kind = w.cls <= W_SECONDARY ? 1 : 0, q.cls = w.cls;
				q.flags = (uint8_t)((w.flags & (WF_ONEWAY | WF_ROUND | WF_RESIDENTIAL)) | (h > 0.3 || (w.flags & WF_WATER) ? STREET_RAISED : 0) | (styles[f->style].american ? STREET_US : 0) | (paved ? STREET_PAVED : 0) | (unlit ? STREET_DARK : 0));
				q.lanes = w.lanes;
				const double s0 = s.s + l * t0, s1 = s.s + l * t1;
				q.ja = e.ja >= 0.0f ? (float)(s0 - e.ja) : 1e4f, q.jb = e.jb >= 0.0f ? (float)(e.len - s1 - e.jb) : 1e4f; // (from its ends to the crossings)
				q.s = (float)(e.s0 + s0);
				out.push_back (q);
			}
			}
		}
	}
}

/// [basebuilder] none where a player's base is built: things standing about, also at the kerb of a street that is
/// gone; paved ground when nothing of it is left (LandMap clears the rest of it by the point)
void CityMap::ClearProps (std::vector<Prop> &out) const
{
	const GroundClearing &g = planet->Clearing ();
	if (!g.Any ()) return;
	out.erase (std::remove_if (out.begin (), out.end (), [&](const Prop &p) {
		const bool flat = (p.kind >= PROP_ASPHALT && p.kind <= PROP_ISLAND) || p.kind == PROP_DRIVE || p.kind == PROP_PATH;
		const bool kerb = p.kind == PROP_CAR || p.kind == PROP_TRUCK || p.kind == PROP_POLE || p.kind == PROP_SIGN || p.kind == PROP_LAMP;
		const double r = 0.5 * std::hypot (p.l, p.w), d = g.Cleared (p.pos.unit ());
		return p.kind == PROP_TREE ? d < CLEAR_MARGIN : flat ? d < CLEAR_MARGIN - r : d < (kerb ? 2.0 * CLEAR_MARGIN : CLEAR_MARGIN + r);
	}), out.end ());
}

/// the dressing of a cell: what: 2 trees, 4 the rest
void CityMap::Props (int row, int col, int what, std::vector<Prop> &out, std::vector<ElevationTile> *etile)
{
	for (auto &fp : real) {
		RealCity *f = fp.get ();
		double bx[4];
		std::shared_ptr<const OsmCity> hold;
		if (!RealBox (f, row, col, bx, hold)) continue;
		const OsmCity &C = *hold;
		std::vector<uint32_t> fs;
		C.FacesNear (bx[0], bx[1], bx[2], bx[3], fs);
		for (uint32_t k : fs) {
			const OsmCity::Face &F = C.faces[k];
			if (F.x1 + 60.0f < bx[0] || F.x0 - 60.0f > bx[1] || F.y1 + 60.0f < bx[2] || F.y0 - 60.0f > bx[3]) continue;
			auto B = RealBlockOf (f, k, 6, etile);
			for (const Prop &p : B->p) if ((p.kind == PROP_TREE ? 2 : 4) & what && CellHas (row, col, p.pos)) out.push_back (p);
		}
		auto add = [&](uint8_t kind, P2 p, P2 u, double l, double w, double h, uint64_t s) {
			double la, lo;
			C.ToLatLng (p.x, p.y, la, lo);
			Prop q;
			q.pos = Dir (la, lo), q.fwd = (East (lo) * u.x + North (la, lo) * u.y).unit (), q.l = (float)l, q.w = (float)w, q.h = (float)h, q.kind = kind, q.seed = (uint32_t)s;
			out.push_back (q);
		};
		auto onWay = [&](P2 p, double m) { bool on = false; C.SegsNear (p.x, p.y, 12.0, [&](const OsmCity::Seg &s, uint32_t) { if (BoxSeg ({ p, { 1, 0 }, 0.1, 0.1 }, { s.a.x, s.a.y }, { s.b.x, s.b.y }) < s.half + m) on = true; return !on; }); return on; };
		// (American towns: the trees of gardens, streets and wild ground, by the photograph where it shows them: dark
		// green. Where it is too coarse for that, as many as its colour says)
		const bool green = what & 2 && styles[f->style].american;
		if (green) {
			std::unordered_map<int64_t, std::vector<Obb>> taken; // (houses, car parks, drives)
			const double cs = 32.0;
			auto cellOf = [&](double x) { return (int64_t)floor (x / cs); };
			auto take = [&](const Vector &up, const Vector &fx, double w, double d) {
				double la, lo, x, y;
				LatLng (up, la, lo);
				C.ToPlane (la, lo, x, y);
				const Obb o{ { x, y }, Unit (P2{ dotp (fx, East (lo)), dotp (fx, North (la, lo)) }), w, d };
				const double r = 0.5 * std::hypot (w, d);
				for (int64_t j = cellOf (y - r); j <= cellOf (y + r); j++) for (int64_t i = cellOf (x - r); i <= cellOf (x + r); i++) taken[i * 1000003 + j].push_back (o);
			};
			for (uint32_t k : fs) {
				const OsmCity::Face &F = C.faces[k];
				if (F.x1 + 60.0f < bx[0] || F.x0 - 60.0f > bx[1] || F.y1 + 60.0f < bx[2] || F.y0 - 60.0f > bx[3]) continue;
				auto near = [&](const Vector &up) { double la, lo, x, y; LatLng (up, la, lo); C.ToPlane (la, lo, x, y); return x > bx[0] - 90.0 && x < bx[1] + 90.0 && y > bx[2] - 90.0 && y < bx[3] + 90.0; };
				auto H = RealBlockOf (f, k, 1, etile), B = RealBlockOf (f, k, 6, etile);
				for (const Building &b : H->b) if (Vector up = b.pos.unit (); near (up)) take (up, Vector (b.rot.m11, b.rot.m21, b.rot.m31), b.w + 3.0, b.d + 3.0);
				for (const Prop &p : B->p) if ((p.kind == PROP_ASPHALT || p.kind == PROP_YARD || p.kind == PROP_GRAVEL || p.kind == PROP_PLAZA || p.kind == PROP_DRIVE) && near (p.pos)) take (p.pos, p.fwd, p.l + 1.0, p.w + 1.0);
			}
			const double g = 7.0;
			for (int64_t j = (int64_t)floor (bx[2] / g); j * g < bx[3]; j++) for (int64_t i = (int64_t)floor (bx[0] / g); i * g < bx[1]; i++) {
				Rnd r (Hash (Hash (seed ^ 0x7a31, (uint64_t)i), (uint64_t)j));
				P2 p{ (i + r ()) * g, (j + r ()) * g };
				if (p.x < bx[0] || p.x >= bx[1] || p.y < bx[2] || p.y >= bx[3]) continue;
				double la, lo;
				C.ToLatLng (p.x, p.y, la, lo);
				Vector c;
				const double tx = R * cover->Colour (la, lo, 17, c);
				if (tx <= 0.0) continue;
				const double lum = 0.30 * c.x + 0.59 * c.y + 0.11 * c.z, dark = SmoothStep (0.40, 0.30, lum) * SmoothStep (0.012, 0.035, c.y - 0.5 * (c.x + c.z));
				const bool fine = tx < 12.0;
				if (r () > (fine ? 0.8 * dark : 0.10 + 0.32 * dark)) continue;
				float sd;
				const uint8_t k = C.Land (p.x, p.y, &sd);
				if (sd < 2.5f || !(k == L_NONE || k == L_RESIDENTIAL || k == L_COMMERCE || k == L_RETAIL || k == L_INDUSTRY || k == L_WORKS || k == L_SCHOOL || (fine && (k == L_GRASS || k == L_PARK || k == L_CEMETERY || k == L_RAILWAY)))) continue;
				if (!fine) {
					if (k == L_NONE && r () > 0.5) continue;
					if (k == L_INDUSTRY || k == L_RETAIL || k == L_COMMERCE) { if (r () > 0.3) continue; }
					double core, hMax, dt;
					Core (Dir (la, lo), core, hMax, dt);
					if (r () < 2.5 * core + dt) continue;
					if (const Quarter *Q = f->At (la, lo); Q && Q->kind != Q_HOUSES && r () > 0.25) continue;
				}
				const Vector up (Dir (la, lo));
				if (onWay (p, 1.6)) continue;
				bool ok = true;
				if (auto it = taken.find (cellOf (p.x) * 1000003 + cellOf (p.y)); it != taken.end ())
					for (const Obb &o : it->second) { const P2 q = p - o.c; if (fabs (Dot (q, o.u)) < 0.5 * o.w && fabs (Cross (o.u, q)) < 0.5 * o.d) { ok = false; break; } }
				if (ok) add (PROP_TREE, p, { 1, 0 }, 0, 0, k == L_NONE ? r (7.0, 15.0) : r (6.0, 13.0), r.s);
			}
		}
		if (what & 2) { // (parks and woods: clumps, lawns between)
			const double g = 8.0;
			for (int64_t j = (int64_t)floor (bx[2] / g); j * g < bx[3]; j++) for (int64_t i = (int64_t)floor (bx[0] / g); i * g < bx[1]; i++) {
				Rnd r (Hash (Hash (seed ^ 0x7a2e, (uint64_t)i), (uint64_t)j));
				P2 p{ (i + r ()) * g, (j + r ()) * g };
				if (p.x < bx[0] || p.x >= bx[1] || p.y < bx[2] || p.y >= bx[3]) continue;
				float sd;
				uint8_t k = C.Land (p.x, p.y, &sd);
				double d = k == L_WOOD ? 0.62 : k == L_PARK ? 0.12 + 0.6 * SmoothStep (0.05, 0.45, Noise (seed ^ 0x7a2f, p.x / 60.0, p.y / 60.0)) : k == L_CEMETERY ? 0.25 : k == L_GRASS ? 0.05 : k == L_SCHOOL ? 0.03 : 0.0;
				if (d <= 0.0 || sd < 2.0f || r () > d || onWay (p, 1.5)) continue;
				if (green && k != L_WOOD) { double la, lo; Vector c; C.ToLatLng (p.x, p.y, la, lo); if (const double tx = R * cover->Colour (la, lo, 17, c); tx > 0.0 && tx < 12.0) continue; } // (the photograph's)
				add (PROP_TREE, p, { 1, 0 }, 0, 0, k == L_WOOD ? r (9.0, 17.0) : r (7.0, 14.0), r.s);
			}
		}
		if (what & 4) { // (parks and squares: lamps along their paths)
			const double g = 52.0;
			for (int64_t j = (int64_t)floor (bx[2] / g); j * g < bx[3]; j++) for (int64_t i = (int64_t)floor (bx[0] / g); i * g < bx[1]; i++) {
				Rnd r (Hash (Hash (seed ^ 0x1a39, (uint64_t)i), (uint64_t)j));
				P2 p{ (i + r (0.2, 0.8)) * g, (j + r (0.2, 0.8)) * g };
				if (p.x < bx[0] || p.x >= bx[1] || p.y < bx[2] || p.y >= bx[3]) continue;
				float sd;
				const uint8_t k = C.Land (p.x, p.y, &sd);
				if ((k != L_PARK && k != L_SQUARE) || sd < 3.0f || r () > 0.6 || onWay (p, 3.0)) continue;
				const double a = r (0.0, Pi2);
				add (PROP_LAMP, p, { cos (a), sin (a) }, 0.2, 0.2, 4.6, r.s);
			}
		}
		if (styles[f->style].american) { // (American streets: power lines' posts, trees on the medians: tilecity.glsl)
			const P2 m{ 0.5 * (bx[0] + bx[1]), 0.5 * (bx[2] + bx[3]) };
			std::unordered_set<uint32_t> seen;
			C.SegsNear (m.x, m.y, 0.5 * std::max (bx[1] - bx[0], bx[3] - bx[2]), [&](const OsmCity::Seg &s, uint32_t id) {
				const OsmCity::Edge &e = C.edges[s.edge];
				const OsmCity::Way &w = C.ways[e.way];
				if (w.cls > W_STREET || e.raised || (w.flags & (WF_BRIDGE | WF_ROUND)) || !seen.insert (id).second) return true;
				const P2 a{ s.a.x, s.a.y }, b{ s.b.x, s.b.y }, u = Unit (b - a), t{ -u.y, u.x };
				const double l = Len (b - a), s0 = e.s0 + s.s;
				auto along = [&](double step, double off, auto fn) {
					for (double k = ceil ((s0 - off) / step) * step + off; k < s0 + l; k += step) {
						P2 p = a + u * (k - s0);
						if (p.x < bx[0] || p.x >= bx[1] || p.y < bx[2] || p.y >= bx[3]) continue;
						const double z = k - e.s0, ja = e.ja >= 0.0f ? z - e.ja : 1e4, jb = e.jb >= 0.0f ? e.len - z - e.jb : 1e4;
						fn (p, std::min (ja, jb), Hash (Hash (0x9017, e.way), (uint64_t)(int64_t)llround (k * 4.0)));
					}
				};
				if (w.cls < W_PRIMARY) { // (a motorway: clumps of trees on the grass beside it)
					if (what & 2) along (9.0, 3.0, [&](P2 p, double, uint64_t h) {
						Rnd r (h);
						const double d = SmoothStep (0.35, 0.6, Noise (seed ^ 0x7a30, p.x / 90.0, p.y / 90.0));
						for (int i = -1; i <= 1; i += 2) {
							const double off = r (6.0, 24.0), h_ = r (6.0, 12.0);
							P2 q = p + t * (i * (s.half + off)) + u * r (-4.0, 4.0);
							if (r () > 0.7 * d) continue;
							const uint8_t k = C.Land (q.x, q.y);
							if ((k == L_NONE || k == L_GRASS || k == L_COMMERCE || k == L_INDUSTRY) && !onWay (q, 4.5)) add (PROP_TREE, q, u, 0, 0, h_, r.s);
						}
					});
					return true;
				}
				if (what & 2 && s.half > 9.0f && !(w.flags & WF_ONEWAY)) along (13.0, 4.0, [&](P2 p, double j, uint64_t h) {
					Rnd r (h);
					if (j > 20.0 && r () < 0.7) add (PROP_TREE, p + t * r (-0.2, 0.2), u, 0, 0, r (5.0, 9.0), r.s);
				});
				const uint64_t hw = Hash (0x90f3, e.way);
				if (what & 4 && (w.cls < W_STREET || (hw & 3) == 0)) along (44.0, 21.0, [&](P2 p, double j, uint64_t h) {
					P2 q = p + t * ((hw & 4 ? 1.0 : -1.0) * (s.half + s.walk - 0.35));
					double la, lo, core, hMax, dt;
					C.ToLatLng (q.x, q.y, la, lo);
					Core (Dir (la, lo), core, hMax, dt);
					if (j > 2.0 && core < 0.08 && dt < 0.35 && !onWay (q, 0.3)) add (PROP_POLE, q, u, 0.3, 2.4, 11.5, h);
				});
				return true;
			});
		}
		if (what & 4) for (size_t ai = 0; ai < C.areas.size (); ai++) { // (car parks)
			const OsmCity::Area &A = C.areas[ai];
			if (A.kind != L_PARKING || A.x1 < bx[0] || A.x0 > bx[1] || A.y1 < bx[2] || A.y0 > bx[3] || A.x1 - A.x0 > 900.0f) continue;
			P2 ax{ 1, 0 }, o{ C.apts[C.rings[A.r0].p0].x, C.apts[C.rings[A.r0].p0].y };
			double l = 0.0, u0 = 1e9, u1 = -1e9, v0 = 1e9, v1 = -1e9;
			auto each = [&](auto fn) { for (uint32_t k = A.r0; k < A.r0 + A.nr; k++) { const OsmCity::Ring &g = C.rings[k]; for (uint32_t i = 0; i < g.n; i++) { PF a = C.apts[g.p0 + i], b = C.apts[g.p0 + (i + 1) % g.n]; fn (P2{ a.x, a.y }, P2{ b.x, b.y }); } } };
			each ([&](P2 a, P2 b) { if (Len (b - a) > l) l = Len (b - a), ax = Unit (b - a); });
			const P2 ay{ -ax.y, ax.x };
			each ([&](P2 a, P2) { double u = Dot (a - o, ax), v = Dot (a - o, ay); u0 = std::min (u0, u), u1 = std::max (u1, u), v0 = std::min (v0, v), v1 = std::max (v1, v); });
			CarPark (o + ax * u0 + ay * v0, ax, ay, u1 - u0, v1 - v0, styles[f->style].american ? 0.55 : 0.6, Hash (0xca45, ai),
				[&](P2 p) { return C.Land (p.x, p.y) == L_PARKING && !onWay (p, 0.6); },
				[&](uint8_t kind, P2 p, P2 u, double l, double w, double h, uint64_t s) {
					if ((kind == PROP_TREE ? 2 : 4) & what && p.x >= bx[0] && p.x < bx[1] && p.y >= bx[2] && p.y < bx[3]) add (kind, p, u, l, w, h, s);
				});
		}
	}
}

void CityMap::Dressing (int row, int col, std::vector<Prop> &out)
{
	out.clear ();
	if (!active || real.empty () || !threadsReady) return;
	std::vector<ElevationTile> *tl = ThreadTiles ();
	ReadFor (CellDir (row, col), 2e3);
	while (makeWait) std::this_thread::sleep_for (std::chrono::microseconds (50));
	std::shared_lock<std::shared_mutex> lk (makeMtx);
	Props (row, col, 4, out, tl);
	ClearProps (out);
	ElevationManager *emgr = planet->ElevMgr ();
	for (Prop &p : out) {
		double la, lo;
		LatLng (p.pos, la, lo);
		p.pos *= R + (emgr ? emgr->Elevation (la, lo, 0, tl) : 0.0);
	}
}

std::shared_ptr<const std::vector<Prop>> CityMap::Trees (int row, int col, std::vector<ElevationTile> *etile)
{
	const uint64_t key = CellKey (row, col, 0.0);
	{
		std::lock_guard<std::mutex> lk (netMtx);
		auto it = realTrees.find (key);
		if (it != realTrees.end ()) return it->second;
	}
	auto t = std::make_shared<std::vector<Prop>> ();
	ReadFor (CellDir (row, col), 2e3);
	while (makeWait) std::this_thread::sleep_for (std::chrono::microseconds (50));
	std::shared_lock<std::shared_mutex> mk (makeMtx);
	Props (row, col, 2, *t, etile);
	t->shrink_to_fit ();
	std::lock_guard<std::mutex> lk (netMtx);
	if (realTrees.size () > 3000 || realTreeCount > 700000) realTrees.clear (), realTreeCount = 0;
	realTreeCount += t->size ();
	return realTrees.emplace (key, t).first->second;
}
