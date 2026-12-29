// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Street networks (a part of Cities.cpp): for styles with net=...
//
// Districts: the cells of a Voronoi diagram of sites laid out about each
// centre (rings about it: net=radial; squares along its grid: net=grid).
// Their edges are the avenues. The same on both sides of an edge, whoever
// makes it: a bisector of two directions is a straight line on any tangent
// plane, so districts of different centres meet without a seam.
// A district is cut into blocks: along the grid, or by halving (organic),
// along rivers and shores first (their quays); the cuts are the streets.
// The blocks' edges get the buildings.
//
// Everything of a district depends only on its site, its neighbours and the
// ground: any thread makes the same one.
// =======================================================================

struct P2 { double x, y; };
inline P2 operator+ (P2 a, P2 b) { return { a.x + b.x, a.y + b.y }; }
inline P2 operator- (P2 a, P2 b) { return { a.x - b.x, a.y - b.y }; }
inline P2 operator* (P2 a, double f) { return { a.x * f, a.y * f }; }
inline double Dot (P2 a, P2 b) { return a.x * b.x + a.y * b.y; }
inline double Cross (P2 a, P2 b) { return a.x * b.y - a.y * b.x; }
inline double Len (P2 a) { return std::hypot (a.x, a.y); }
inline P2 Unit (P2 a) { double l = Len (a); return l > 0.0 ? a * (1.0 / l) : P2{ 1.0, 0.0 }; }

/// A convex polygon, counterclockwise; edge i from p[i] to p[i+1]: the width
/// of the street along it, whether an avenue, the neighbour across it
struct NetPoly {
	struct E { P2 p; float w; uint8_t avenue; uint64_t nb; };
	std::vector<E> e;
	P2 At (size_t i) const { return e[i % e.size()].p; }
	double Area () const { double a = 0.0; for (size_t i = 0; i < e.size(); i++) a += Cross (At (i), At (i + 1)); return 0.5 * a; }
	P2 Centre () const
	{
		double a = 0.0; P2 c{ 0, 0 }, o = e[0].p;
		for (size_t i = 0; i < e.size(); i++) { P2 p = At (i) - o, q = At (i + 1) - o; double k = Cross (p, q); a += k, c = c + (p + q) * (k / 3.0); }
		return a > 1e-9 ? o + c * (1.0 / a) : o;
	}
	double Radius (P2 c) const { double r = 0.0; for (auto &v : e) r = std::max (r, Len (v.p - c)); return r; }
	bool Inside (P2 q, double margin = 0.0) const
	{
		for (size_t i = 0; i < e.size(); i++) if (Cross (Unit (At (i + 1) - At (i)), q - At (i)) < margin) return false;
		return true;
	}
	double EdgeDist (P2 q) const
	{
		double d = 1e30;
		for (size_t i = 0; i < e.size(); i++) d = std::min (d, Cross (Unit (At (i + 1) - At (i)), q - At (i)));
		return d;
	}
	/// the part where a x + b y + c >= 0; the new edge gets w, avenue, nb
	NetPoly Clip (double a, double b, double c, float w, uint8_t avenue, uint64_t nb) const
	{
		NetPoly o;
		size_t n = e.size();
		for (size_t i = 0; i < n; i++) {
			const E &p = e[i], &q = e[(i + 1) % n];
			double f = a * p.p.x + b * p.p.y + c, g = a * q.p.x + b * q.p.y + c;
			if (f >= 0.0) {
				o.e.push_back (p);
				if (g < 0.0) o.e.push_back ({ p.p + (q.p - p.p) * (f / (f - g)), w, avenue, nb });
			} else if (g >= 0.0) o.e.push_back ({ p.p + (q.p - p.p) * (f / (f - g)), p.w, p.avenue, p.nb });
		}
		// (points on top of each other out)
		for (size_t i = 0; i < o.e.size() && o.e.size() > 2; )
			if (Len (o.At (i + 1) - o.e[i].p) < 0.05) o.e.erase (o.e.begin() + i); else i++;
		if (o.e.size() < 3) o.e.clear();
		return o;
	}
	NetPoly Cut (P2 at, P2 dir, float w, uint8_t avenue) const // (the left side of a line)
	{
		return Clip (-dir.y, dir.x, dir.y * at.x - dir.x * at.y, w, avenue, 0);
	}
	/// its smallest rectangle: long axis, extents along and across it, centre
	void Box (P2 &ax, double &L, double &W, P2 &mid) const
	{
		double best = 1e30;
		for (size_t i = 0; i < e.size(); i++) {
			P2 u = Unit (At (i + 1) - At (i)), v{ -u.y, u.x };
			double a0 = 1e30, a1 = -1e30, b0 = 1e30, b1 = -1e30;
			for (auto &q : e) { double a = Dot (q.p, u), b = Dot (q.p, v); a0 = std::min (a0, a), a1 = std::max (a1, a), b0 = std::min (b0, b), b1 = std::max (b1, b); }
			double A = (a1 - a0) * (b1 - b0);
			if (A >= best) continue;
			best = A, mid = u * (0.5 * (a0 + a1)) + v * (0.5 * (b0 + b1));
			if (a1 - a0 >= b1 - b0) ax = u, L = a1 - a0, W = b1 - b0; else ax = v, L = b1 - b0, W = a1 - a0;
		}
	}
};

/// A district's site
struct NetSite { uint64_t id; int64_t owner; Vector dir; double S; uint64_t seed; double maxH; }; // (maxH: no building of it is higher)
struct NetBlock { NetPoly p; P2 c; Vector dir; uint64_t seed; bool avenue; };
struct NetStreet { P2 a, b; float w; uint8_t kind; Vector mid; }; // (kind 2: a bridge)

/// A district: its blocks (inside their streets) and streets
struct District {
	Grid g;
	NetPoly outer;
	double bend = 0.0, bendScale = 260.0;
	uint64_t seed = 0;
	std::vector<NetBlock> blocks;
	std::vector<NetStreet> streets;
	/// a point of the network where it is on the ground (streets inside a
	/// district may bend; its edges do not)
	P2 Bend (P2 p) const
	{
		if (bend <= 0.0) return p;
		double k = 1.0 / bendScale, a = bend * SmoothStep (0.0, 170.0, outer.EdgeDist (p));
		return { p.x + a * Noise (seed ^ 0x51, p.x * k, p.y * k), p.y + a * Noise (seed ^ 0x52, p.x * k, p.y * k) };
	}
};

// ----------------------------------------------------------------------
// what the ground shows (Utils/Cities/ground.py)

bool CityMap::LoadGround (const char *path)
{
	std::ifstream f (path, std::ios::binary);
	std::vector<uint8_t> d ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char> ());
	if (d.size() < 8 || memcmp (d.data(), "OCG1", 4)) return false;
	int n; memcpy (&n, &d[4], 4);
	size_t at = 8;
	for (int i = 0; i < n && at + 44 <= d.size(); i++) {
		GroundArea a; int sz;
		memcpy (&a.top, &d[at], 32); memcpy (&a.w, &d[at + 32], 8); memcpy (&sz, &d[at + 40], 4);
		at += 44;
		if (at + sz > d.size() || a.w <= 0 || a.h <= 0 || a.w > 20000 || a.h > 20000) return false;
		a.px.resize ((size_t)a.w * a.h);
		uLongf nz = (uLongf)a.px.size();
		if (uncompress (a.px.data(), &nz, &d[at], sz) != Z_OK || nz != a.px.size()) return false;
		at += sz;
		areas.push_back (std::move (a));
	}
	return true;
}

bool CityMap::GroundAt (double lat, double lng, double &water, double &park, double &tone) const
{
	double la = lat * DEG, lo = lng * DEG;
	for (const GroundArea &a : areas) {
		double v = (a.top - la) / a.dlat - 0.5, u = (lo - a.left) / a.dlng - 0.5;
		if (u < 0.0 || v < 0.0 || u >= a.w - 1 || v >= a.h - 1) continue;
		int x = (int)u, y = (int)v;
		double fu = u - x, fv = v - y, wt[4] = { (1 - fu) * (1 - fv), fu * (1 - fv), (1 - fu) * fv, fu * fv };
		water = park = tone = 0.0;
		for (int k = 0; k < 4; k++) {
			uint8_t c = a.px[(size_t)(y + (k >> 1)) * a.w + x + (k & 1)];
			water += wt[k] * (c & 1), park += wt[k] * (c >> 1 & 1), tone += wt[k] * (c >> 4);
		}
		return true;
	}
	return false;
}

// ----------------------------------------------------------------------
// sites

std::shared_ptr<const std::vector<NetSite>> CityMap::Sites (int row, int col)
{
	uint64_t key = CellKey (row, col, 0.0);
	{
		std::lock_guard<std::mutex> lk (netMtx);
		auto it = netSites.find (key);
		if (it != netSites.end()) return it->second;
	}
	auto out = std::make_shared<std::vector<NetSite>> ();
	int nr = Rows (), nc = Cols (row);
	double dth = Pi / nr, dph = Pi2 / nc;
	double lat0 = -Pi05 + row * dth, lng0 = -Pi + col * dph;
	std::set<int64_t> owners;
	Vector pt[9];
	for (int j = 0; j <= 2; j++)
		for (int i = 0; i <= 2; i++) owners.insert (OwnerId (pt[j*3+i] = Dir (lat0 + dth * j * 0.5, lng0 + dph * i * 0.5)));
	for (int64_t id : owners) {
		Grid g = GridOf (id);
		const Style &st = *g.st;
		if (st.net == Style::NONE) continue;
		double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
		for (auto &d : pt) { double x, y; g.ToPlane (d, x, y); x0 = std::min (x0, x), x1 = std::max (x1, x), y0 = std::min (y0, y), y1 = std::max (y1, y); }
		auto add = [&](double x, double y, uint64_t h) {
			Vector d (g.ToDir (x, y));
			double la, lo;
			LatLng (d, la, lo);
			if (la < lat0 || la >= lat0 + dth) return;
			double q = lo - lng0;
			if (q < 0.0) q += Pi2; else if (q >= Pi2) q -= Pi2;
			if (q >= dph || OwnerId (d) != id) return;
			out->push_back ({ h, id, d, st.netSize, h, 0.0 });
			out->back().maxH = NetMaxHeight (out->back());
		};
		if (st.net == Style::RADIAL && id >= 0) {
			double S = st.netSize, cx = 0.5 * (x0 + x1), cy = 0.5 * (y0 + y1), h = 0.5 * std::hypot (x1 - x0, y1 - y0) + 0.3 * S, rc = std::hypot (cx, cy);
			for (int k = std::max (0, (int)floor ((rc - h) / S)); k <= (int)ceil ((rc + h) / S); k++) {
				int n = 1;
				while (n < 512 && k && n * 6 < 4 * k) n *= 2; // (spokes go on outwards, twice as many each time)
				n = k ? 6 * n : 1;
				double loose = std::min (0.3, 0.1 + 0.03 * k); // (the farther out, the less regular)
				for (int m = 0; m < n; m++) {
					double a = Pi2 * (m + 0.5) / n;
					if (k * S > h) { // (only those near)
						double da = a - atan2 (cy, cx); da -= Pi2 * floor (da / Pi2 + 0.5);
						if (fabs (da) * k * S > h + S) continue;
					}
					Rnd r (Hash (Hash (g.seed ^ 0x517e, (uint64_t)k), (uint64_t)m));
					double rad = S * (k + r (-1.0, 1.0) * loose);
					a += r (-1.0, 1.0) * loose * 0.8 * Pi2 / n + 0.35 * Noise (g.seed ^ 0x518e, a * 1.3, 0.5);
					if (!k) rad *= 0.3;
					add (rad * cos (a), rad * sin (a), Hash (r.s, 0x517f));
				}
			}
		} else {
			double Sx = std::max (1.0, floor (st.netSize / st.blockS + 0.5)) * st.blockS, Sy = std::max (1.0, floor (st.netSize / st.blockT + 0.5)) * st.blockT;
			double loose = st.net == Style::RADIAL ? 0.22 : 0.0;
			for (int64_t j = (int64_t)floor (y0 / Sy) - 1; j <= (int64_t)floor (y1 / Sy) + 1; j++)
				for (int64_t i = (int64_t)floor (x0 / Sx) - 1; i <= (int64_t)floor (x1 / Sx) + 1; i++) {
					Rnd r (Hash (Hash (g.seed ^ 0x517e, (uint64_t)i), (uint64_t)j));
					double x = (i + 0.5 + loose * r (-1.0, 1.0)) * Sx, y = (j + 0.5 + loose * r (-1.0, 1.0)) * Sy;
					add (x, y, Hash (r.s, 0x517f));
				}
		}
	}
	std::lock_guard<std::mutex> lk (netMtx);
	if (netSites.size() > 60000) netSites.clear();
	return netSites[key] = out;
}

/// the sites within radius [m] of a direction
void CityMap::SitesNear (const Vector &dir, double radius, std::vector<NetSite> &out)
{
	std::vector<std::pair<int,int>> rc;
	CellsNear (dir * R, radius, rc);
	out.clear();
	for (auto &c : rc) { Yield (); auto s = Sites (c.first, c.second); for (const NetSite &x : *s) if ((x.dir - dir).length() * R < radius) out.push_back (x); }
}

/// an upper bound of the heights in a district (before it is made)
double CityMap::NetMaxHeight (const NetSite &s) const
{
	const Style &st = *GridOf (s.owner).st;
	std::vector<int> near;
	Near (s.dir, CORE_RANGE, near);
	double h = st.midStoreys[1] * st.storey + 6.0;
	for (int i : near) {
		const Centre &c = centres[i];
		double d = std::max (0.0, (c.dir - s.dir).length() * R - 1.3 * s.S), f = exp (-(d / c.rCore) * (d / c.rCore));
		if (f > 0.05 && c.hMax > 60.0) h = std::max (h, 2.6 * c.hMax + 20.0);
	}
	if (NetEstate (s, st)) h = std::max (h, 24.0 * st.storey);
	return h;
}

/// whether a district is an estate of apartment towers and slabs
bool CityMap::NetEstate (const NetSite &s, const Style &st) const { return Rnd (Hash (s.seed, 0xe57a)) () < st.highrise * 1.5; }

// ----------------------------------------------------------------------
// a district

std::shared_ptr<const District> CityMap::NetDistrict (const NetSite &s)
{
	{
		// (one thread makes a district, the others that want it wait for it)
		std::unique_lock<std::mutex> lk (netMtx);
		for (;;) {
			auto it = netDistricts.find (s.id);
			if (it != netDistricts.end()) { it->second.second = ++netClock; return it->second.first; }
			if (netMaking.insert (s.id).second) break;
			netDone.wait (lk);
		}
	}
	struct Making { // (given up on the way, Yield: another may make it)
		CityMap *m; uint64_t id; bool done = false;
		~Making () { if (!done) { std::lock_guard<std::mutex> lk (m->netMtx); m->netMaking.erase (id); m->netDone.notify_all (); } }
	} making{ this, s.id };
	auto D = std::make_shared<District> ();
	D->g = GridOf (s.owner), D->seed = s.seed;
	const Grid &g = D->g;
	const Style &st = *g.st;
	P2 at;
	g.ToPlane (s.dir, at.x, at.y);
	const bool grid = st.net == Style::GRID;
	double core, hMax, dt;
	Core (s.dir, core, hMax, dt);
	Rnd rd (Hash (s.seed, 0xd157));
	// (regular where the city is old enough for it: the downtown and some of the districts about it)
	const bool regular = grid && (core > 0.004 || rd () < 0.2);
	const bool loops = grid && !regular;
	D->bend = regular ? 0.0 : loops ? 62.0 : 12.0;
	if (loops) D->bendScale = 400.0;

	// its outline
	std::vector<NetSite> nb;
	SitesNear (s.dir, 3.4 * s.S, nb);
	std::sort (nb.begin(), nb.end(), [&](const NetSite &a, const NetSite &b) { double x = (a.dir - s.dir).length2(), y = (b.dir - s.dir).length2(); return x < y || (x == y && a.id < b.id); });
	NetPoly P;
	double q = 1.7 * s.S;
	for (P2 c : { P2{ -q, -q }, P2{ q, -q }, P2{ q, q }, P2{ -q, q } }) P.e.push_back ({ at + c, (float)st.street, 0, 0 });
	for (const NetSite &n : nb) {
		if (n.id == s.id) continue;
		if ((n.dir - s.dir).length() * R > 2.0 * P.Radius (at)) break;
		Vector m (s.dir - n.dir);
		double k = Rnd (Hash (s.id ^ n.id, 0xa7e)) (); // (the same from both sides)
		float w = (float)(st.street * (k < 0.35 ? st.boulevard : 1.7));
		P = P.Clip (dotp (g.X, m), dotp (g.Y, m), R * dotp (g.C, m), w, 1, n.id);
		if (P.e.empty()) break;
	}
	if (P.e.size() >= 3) {
		D->outer = P;
		auto ground = [&](P2 p, double &water, double &park, double &tone) {
			Yield ();
			double la, lo;
			LatLng (g.ToDir (p.x, p.y), la, lo);
			if (GroundAt (la, lo, water, park, tone)) return;
			water = Water (la, lo) ? 1.0 : 0.0, park = 0.0, tone = 6.0;
		};
		struct Seg { P2 a, b; float w; uint8_t avenue; };
		std::vector<Seg> segs;
		// (an avenue belongs to the district of the lower id)
		for (size_t i = 0; i < P.e.size(); i++)
			if (P.e[i].nb == 0 || s.id < P.e[i].nb) segs.push_back ({ P.At (i), P.At (i + 1), P.e[i].w, P.e[i].avenue });
		// places where avenues meet: the corner cut off (the same in the three districts)
		if (st.places > 0.0) {
			NetPoly o;
			for (size_t i = 0; i < P.e.size(); i++) {
				const auto &e1 = P.e[(i + P.e.size() - 1) % P.e.size()], &e2 = P.e[i];
				uint64_t h = Hash (Mix (s.id) ^ Mix (e1.nb) ^ Mix (e2.nb), 0x91ace);
				Rnd r (h);
				double l1 = Len (e2.p - e1.p), l2 = Len (P.At (i + 1) - e2.p);
				double c = r () < st.places && e1.nb && e2.nb ? r (32.0, 62.0) : 0.0;
				if (c <= 0.0 || c > 0.3 * std::min (l1, l2)) { o.e.push_back (e2); continue; }
				o.e.push_back ({ e2.p + Unit (e1.p - e2.p) * c, (float)st.street, 0, 1 });
				o.e.push_back ({ e2.p + Unit (P.At (i + 1) - e2.p) * c, e2.w, e2.avenue, e2.nb });
				segs.push_back ({ o.e[o.e.size() - 2].p, o.e.back().p, (float)st.street, 0 });
			}
			P = o;
		}
		// old towns: small blocks, narrow streets
		double dc = 1e30;
		if (s.owner >= 0) dc = (centres[s.owner].dir - s.dir).length() * R;
		const bool old = st.oldTown > 0.0 && s.owner >= 0 && dc < (centres[s.owner].downtown ? st.oldTown : std::min (st.oldTown, 0.6 * centres[s.owner].rCore));
		double tl = st.blockS, ts = st.blockT;
		if (old) { double f = SmoothStep (0.4 * st.oldTown, st.oldTown, dc); tl = 88.0 + f * (tl - 88.0) * 0.6, ts = 58.0 + f * (ts - 58.0) * 0.6; }
		else if (loops) tl = rd (170.0, 280.0), ts = rd (74.0, 92.0);
		else if (!grid) { double f = rd (0.85, 1.35); tl *= f, ts *= f; }
		std::vector<NetPoly> leaf;
		struct Item { NetPoly p; int depth; bool dry; };
		std::vector<Item> todo{ { P, 0, false } };
		uint64_t nth = 0;
		while (!todo.empty()) {
			Item it = std::move (todo.back());
			todo.pop_back();
			if (it.p.e.size() < 3) continue;
			Rnd r (Hash (s.seed, 0x5b11 + nth++));
			P2 ax, mid;
			double L, W;
			it.p.Box (ax, L, W, mid);
			if (W < 18.0 || nth > 1500) continue; // (a sliver)
			// water: small enough pieces are cut along its shores
			if (!it.dry && L < 520.0) {
				std::vector<P2> wet, land;
				double u, v, w, step = std::max (22.0, W / 9.0);
				P2 ay{ -ax.y, ax.x };
				for (double a = -0.5 * L + 0.5 * step; a < 0.5 * L; a += step)
					for (double b = -0.5 * W + 0.5 * step; b < 0.5 * W; b += step) {
						P2 p = mid + ax * a + ay * b;
						if (!it.p.Inside (p)) continue;
						ground (p, u, v, w);
						(u > 0.42 ? wet : land).push_back (p);
					}
				if (!wet.empty() && land.empty()) continue;
				if (wet.size() >= 2) {
					if (L > 260.0 && wet.size() < 0.8 * (wet.size() + land.size())) goto halve; // (follow its bends)
					// a river: the strip along the wet points' axis; or a shore: the half beyond a line
					P2 c{ 0, 0 };
					for (P2 p : wet) c = c + p;
					c = c * (1.0 / wet.size());
					double xx = 0, xy = 0, yy = 0;
					for (P2 p : wet) { P2 d = p - c; xx += d.x * d.x, xy += d.x * d.y, yy += d.y * d.y; }
					double th = 0.5 * atan2 (2.0 * xy, xx - yy);
					P2 rv{ cos (th), sin (th) }, nv{ -rv.y, rv.x };
					double hw = 0.0;
					for (P2 p : wet) hw = std::max (hw, fabs (Dot (p - c, nv)));
					hw += 0.4 * step;
					double bad = 0; // (land in the strip)
					for (P2 p : land) if (fabs (Dot (p - c, nv)) < hw) bad++;
					float qw = (float)(1.3 * st.street);
					P2 m{ 0, 0 };
					for (P2 p : land) m = m + p;
					m = m * (1.0 / land.size());
					P2 sh = Unit (m - c);
					double best = 1e30, off = 0.0;
					for (P2 p : wet) { double o = Dot (p, sh), e = 0; for (P2 z : wet) if (Dot (z, sh) > o) e++; for (P2 z : land) if (Dot (z, sh) <= o) e++; if (e < best) best = e, off = o; }
					auto quay = [&](NetPoly half) {
						if (half.e.size() < 3) return;
						for (size_t i = 0; i < half.e.size(); i++) if (half.e[i].nb == 2) segs.push_back ({ half.At (i), half.At (i + 1), qw, 1 });
						todo.push_back ({ std::move (half), it.depth + 1, true });
					};
					double off2 = off + 0.5 * step + 0.5 * qw + 5.0;
					if (best < bad) quay (it.p.Clip (sh.x, sh.y, -off2, qw, 1, 2));
					else {
						double o = hw + 0.5 * qw + 3.0;
						quay (it.p.Clip (nv.x, nv.y, -Dot (c, nv) - o, qw, 1, 2));
						quay (it.p.Clip (-nv.x, -nv.y, Dot (c, nv) - o, qw, 1, 2));
					}
					continue;
				}
				it.dry = true;
			}
			if (regular) {
				// the grid's next line that crosses it, the middle one
				double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
				for (auto &e : it.p.e) x0 = std::min (x0, e.p.x), x1 = std::max (x1, e.p.x), y0 = std::min (y0, e.p.y), y1 = std::max (y1, e.p.y);
				double nx = (x1 - x0) / st.blockS, ny = (y1 - y0) / st.blockT;
				bool cutx = nx * st.blockS / st.blockT > ny || ny < 1.3;
				if (nx < 1.3) cutx = false;
				if (nx < 1.3 && ny < 1.3) { leaf.push_back (std::move (it.p)); continue; }
				if (it.depth >= 5 && nx < 1.3 && ny < 2.3 && r () < 0.05) { leaf.push_back (std::move (it.p)); continue; } // (two blocks in one)
				double b = cutx ? st.blockS : st.blockT, m = cutx ? 0.5 * (x0 + x1) : 0.5 * (y0 + y1);
				double l = floor (m / b + 0.5) * b, lo = (cutx ? x0 : y0) + 0.35 * b, hi = (cutx ? x1 : y1) - 0.35 * b;
				if (l < lo) l += b; if (l > hi) l -= b;
				if (l < lo) { leaf.push_back (std::move (it.p)); continue; }
				P2 q = cutx ? P2{ l, 0 } : P2{ 0, l }, d = cutx ? P2{ 0, 1 } : P2{ 1, 0 };
				NetPoly A = it.p.Cut (q, d, (float)st.street, 0), B = it.p.Cut (q, d * -1.0, (float)st.street, 0);
				for (size_t i = 0; i < A.e.size(); i++) if (A.e[i].nb == 0 && A.e[i].avenue == 0 && fabs (Cross (d, A.e[i].p - q)) < 0.01 && fabs (Cross (d, A.At (i + 1) - q)) < 0.01) { segs.push_back ({ A.At (i), A.At (i + 1), (float)st.street, 0 }); break; }
				todo.push_back ({ std::move (A), it.depth + 1, it.dry });
				todo.push_back ({ std::move (B), it.depth + 1, it.dry });
				continue;
			}
		halve: {
				double rL = L / tl, rW = W / ts, stop = r (1.22, 1.5);
				if (it.dry && ((rL < stop && rW < stop) || (L * W < 0.8 * tl * ts)) && it.p.Radius (it.p.Centre ()) < 145.0) { leaf.push_back (std::move (it.p)); continue; }
				bool across = rL >= rW || W < 1.3 * ts;
				P2 u = across ? P2{ -ax.y, ax.x } : ax; // (the cut's direction)
				double turn = (loops ? 0.16 : old ? 0.22 : 0.12) * r (-1.0, 1.0), cs = cos (turn), sn = sin (turn);
				u = { u.x * cs - u.y * sn, u.x * sn + u.y * cs };
				double sp = across ? L : W, un = across ? tl : ts;
				int n = std::max (2, (int)(sp / un + 0.5));
				double o = ((double)(n / 2) / n - 0.5 + r (-0.06, 0.06)) * sp;
				if (r () < 0.5) o = -o;
				P2 q = it.p.Centre () + (across ? ax : P2{ -ax.y, ax.x }) * o;
				float w = (float)(st.street * (old ? r (0.5, 0.75) : it.depth < 2 ? 1.25 : r (0.8, 1.05)));
				NetPoly A = it.p.Cut (q, u, w, 0), B = it.p.Cut (q, u * -1.0, w, 0);
				if (A.e.size() < 3 || B.e.size() < 3) { if (it.dry) leaf.push_back (std::move (it.p)); continue; }
				for (size_t i = 0; i < A.e.size(); i++) if (fabs (Cross (u, A.e[i].p - q)) < 0.01 && fabs (Cross (u, A.At (i + 1) - q)) < 0.01) { segs.push_back ({ A.At (i), A.At (i + 1), w, 0 }); break; }
				todo.push_back ({ std::move (A), it.depth + 1, it.dry });
				todo.push_back ({ std::move (B), it.depth + 1, it.dry });
			}
		}
		// the blocks inside their streets and pavements
		for (NetPoly &p : leaf) {
			NetPoly o = p;
			bool av = false;
			for (size_t i = 0; i < p.e.size() && !o.e.empty(); i++) {
				P2 u = Unit (p.At (i + 1) - p.At (i)), n{ -u.y, u.x };
				double in = 0.5 * p.e[i].w + (p.e[i].avenue ? 4.0 : old ? 1.2 : 2.5);
				av |= p.e[i].avenue != 0;
				o = o.Clip (n.x, n.y, -Dot (n, p.e[i].p + n * in), p.e[i].w, p.e[i].avenue, p.e[i].nb);
			}
			if (o.e.size() < 3) continue;
			// (clipped edges take the new edge's data: as their street's)
			NetBlock b;
			b.c = o.Centre ();
			P2 q = D->Bend (b.c);
			b.dir = g.ToDir (q.x, q.y), b.avenue = av, b.seed = Hash (s.seed, 0xb10c + D->blocks.size());
			b.p = std::move (o);
			double u, park, w;
			int np = 0;
			ground (q, u, park, w);
			np += park > 0.5;
			for (auto &e : b.p.e) { P2 z = D->Bend (b.c + (e.p - b.c) * 0.6); ground (z, u, park, w); np += park > 0.5; }
			if (np * 2 > (int)b.p.e.size() + 1) b.seed = 0; // (a park: no buildings)
			D->blocks.push_back (std::move (b));
		}
		// the streets: where a side is built up, not through parks, not over water (avenues: bridges)
		for (const Seg &x : segs) {
			double len = Len (x.b - x.a);
			if (len < 8.0) continue;
			int n = std::max (1, (int)ceil (len / (D->bend > 0.0 && !x.avenue ? 26.0 : 42.0)));
			P2 u = Unit (x.b - x.a), nn{ -u.y, u.x };
			std::vector<P2> pt (n + 1);
			std::vector<uint8_t> ok (n), wet (n);
			for (int i = 0; i <= n; i++) pt[i] = D->Bend (x.a + (x.b - x.a) * ((double)i / n));
			for (int i = 0; i < n; i++) {
				P2 m = (pt[i] + pt[i + 1]) * 0.5;
				double w0, p0, w1, p1, p2, t;
				ground (m, w0, p0, t);
				ground (m + nn * (0.5 * x.w + 22.0), w1, p1, t), ground (m - nn * (0.5 * x.w + 22.0), w1, p2, t);
				wet[i] = w0 > 0.42;
				if (!x.avenue && !wet[i]) { double wa, wb, q; ground (pt[i], wa, q, t), ground (pt[i + 1], wb, q, t); if (std::max (wa, wb) > 0.42) p1 = p2 = 1.0; } // (no stubs out into the water)
				double la, lo;
				Vector d (g.ToDir (m.x, m.y));
				LatLng (d, la, lo);
				ok[i] = !wet[i] && (p1 < 0.5 || p2 < 0.5) && Built (d, la, lo) > 0.2 && Clearance (d) > 0.5;
			}
			bool straight = D->bend <= 0.0 || x.avenue;
			for (int i = 0; i < n; ) {
				int j = i + 1;
				if (ok[i]) {
					if (straight) while (j < n && ok[j] && j - i < 3) j++;
					P2 m = (pt[i] + pt[j]) * 0.5;
					D->streets.push_back ({ pt[i], pt[j], x.w, x.avenue, g.ToDir (m.x, m.y) });
				} else if (wet[i] && x.avenue && i > 0 && ok[i - 1]) { // a bridge: to the next street over the water
					while (j < n && wet[j]) j++;
					if (j < n && ok[j] && (j - i) * len / n < 330.0) {
						P2 a = pt[i] - u * 6.0, b = pt[j] + u * 6.0, m = (a + b) * 0.5;
						D->streets.push_back ({ a, b, x.w + 7.0f, 2, g.ToDir (m.x, m.y) });
					}
				}
				i = j;
			}
		}
	}
	std::lock_guard<std::mutex> lk (netMtx);
	if (netDistricts.size() > 3000) { // (the older half out)
		std::vector<uint64_t> u;
		for (auto &d : netDistricts) u.push_back (d.second.second);
		std::nth_element (u.begin(), u.begin() + u.size() / 2, u.end());
		uint64_t lim = u[u.size() / 2];
		for (auto i = netDistricts.begin(); i != netDistricts.end(); ) if (i->second.second <= lim) i = netDistricts.erase (i); else ++i;
	}
	netMaking.erase (s.id), making.done = true;
	netDone.notify_all ();
	auto &slot = netDistricts[s.id];
	if (!slot.first) slot.first = D;
	slot.second = ++netClock;
	return slot.first;
}

void CityMap::NetDistricts (int row, int col, double minHeight, std::vector<std::pair<NetSite, std::shared_ptr<const District>>> &out)
{
	out.clear();
	if (netReach <= 0.0) return;
	int nr = Rows (), nc = Cols (row);
	Vector c (Dir (-Pi05 + (row + 0.5) * Pi / nr, -Pi + (col + 0.5) * Pi2 / nc));
	int in = 0; // (a cell within a city's map: none of it is drawn)
	for (int k = 0; k < 4; k++) in += Mapped (Dir (-Pi05 + (row + (k & 1)) * Pi / nr, -Pi + (col + (k >> 1)) * Pi2 / nc));
	if (in == 4) return;
	std::vector<NetSite> s;
	SitesNear (c, 1.1 * netReach, s);
	double near = 1e30;
	for (const NetSite &x : s) near = std::min (near, (x.dir - c).length() * R);
	// (a point p of the cell is in the district of its nearest site: no farther from the cell's centre than the centre's nearest by 2 |p - c|; bends: 30 m)
	for (const NetSite &x : s)
		if ((x.dir - c).length() * R <= near + 2.0 * (0.71 * CELL + 30.0) && (minHeight <= 0.0 || x.maxH >= minHeight)) out.push_back ({ x, NetDistrict (x) });
}

bool CityMap::CellHas (int row, int col, const Vector &d) const
{
	int nr = Rows (), nc = Cols (row);
	double la, lo;
	LatLng (d, la, lo);
	return std::clamp ((int)floor ((la + Pi05) / Pi * nr), 0, nr - 1) == row && ((int)floor ((lo + Pi) / Pi2 * nc) % nc + nc) % nc == col;
}

// ----------------------------------------------------------------------
// the buildings of a district's blocks in a cell

void CityMap::MakeNet (int row, int col, double minHeight, std::vector<Building> &out, std::vector<ElevationTile> *etile)
{
	std::vector<std::pair<NetSite, std::shared_ptr<const District>>> ds;
	NetDistricts (row, col, minHeight, ds);
	ElevationManager *emgr = planet->ElevMgr ();
	for (auto &sd : ds) {
		Yield ();
		const NetSite &site = sd.first;
		const District &D = *sd.second;
		const Grid &g = D.g;
		const Style &st = *g.st;
		const bool grid = st.net == Style::GRID, estate = NetEstate (site, st);
		const double uD = Rnd (Hash (site.seed, 0x4d)) ();

		uint64_t bseed = 0;
		uint32_t nth = 0;
		// a building at p, its front along f (its back to the left of f), w x d
		auto emit = [&](P2 p0, P2 f, double w, double d, double h, int k, int storeys, double sh) {
			nth++;
			if (h < minHeight || w < 3.0 || d < 3.0) return;
			P2 p = D.Bend (p0);
			if (D.bend > 0.0) { P2 a = D.Bend (p0 - f * 4.0), b = D.Bend (p0 + f * 4.0); f = Unit (b - a); }
			Vector up (g.ToDir (p.x, p.y));
			double la, lo;
			LatLng (up, la, lo);
			if (k != BRIDGE) {
				if (Clearance (up) < 0.5) return;
				double wa, pa, to;
				if (GroundAt (la, lo, wa, pa, to) ? wa > 0.5 || pa > 0.6 : Water (la, lo)) return;
			}
			if (planet->Clearing ().Cleared (up) < CLEAR_MARGIN + 0.5 * std::hypot (w, d)) return;
			Vector fx (g.X * f.x + g.Y * f.y);
			fx = (fx - up * dotp (fx, up)).unit();
			Vector fz (crossp (fx, up));
			Vector nh (0, 1, 0);
			double elev = emgr ? emgr->Elevation (la, lo, 0, etile, &nh) : 0.0;
			double slope = sqrt (std::max (0.0, 1.0 - nh.y * nh.y)) / std::max (nh.y, 0.1);
			if (k != BRIDGE && slope > (k == HOUSE ? 0.35 : 0.2)) return;
			double sink = 0.5 * sqrt (w * w + d * d) * std::min (slope, 0.35) + 0.3;
			if (k == BRIDGE) { // (the deck level with the higher bank)
				double e = -1e30;
				for (int i = -1; i <= 1; i += 2) { P2 z = p + f * (0.5 * w * i); double a, o; LatLng (g.ToDir (z.x, z.y), a, o); e = std::max (e, emgr ? emgr->Elevation (a, o, 0, etile) : 0.0); }
				sink = 1.0, h = std::max (1.5, e - elev + 0.6);
			}
			Building b;
			b.pos = up * (R + elev - sink);
			b.rot = Matrix (fx.x, up.x, fz.x, fx.y, up.y, fz.y, fx.z, up.z, fz.z);
			b.w = (float)w, b.d = (float)d, b.h = (float)(h + sink);
			b.sunk = (float)sink, b.storey = (float)sh, b.storeys = (uint16_t)std::max (1, storeys);
			b.kind = (uint8_t)k, b.style = (uint8_t)g.style;
			b.seed = (uint32_t)Hash (bseed, nth);
			out.push_back (b);
		};
		// the largest box in a convex piece along its longest edge
		auto fit = [&](const NetPoly &q, double f, P2 &c, P2 &u, double &w, double &d) {
			double l = 0.0;
			for (size_t i = 0; i < q.e.size(); i++) { P2 a = q.At (i + 1) - q.At (i); if (Len (a) > l) l = Len (a), u = Unit (a); }
			P2 v{ -u.y, u.x };
			c = q.Centre ();
			double a0 = 1e30, a1 = -1e30, b0 = 1e30, b1 = -1e30;
			for (auto &e : q.e) { double a = Dot (e.p - c, u), b = Dot (e.p - c, v); a0 = std::min (a0, a), a1 = std::max (a1, a), b0 = std::min (b0, b), b1 = std::max (b1, b); }
			c = c + u * (0.5 * (a0 + a1)) + v * (0.5 * (b0 + b1));
			w = a1 - a0, d = b1 - b0;
			for (int i = 0; i < 24; i++) {
				double worst = 1e30;
				for (int k = 0; k < 4; k++) worst = std::min (worst, q.EdgeDist (c + u * ((k & 1 ? 0.5 : -0.5) * w) + v * ((k & 2 ? 0.5 : -0.5) * d)));
				if (worst > -0.6) break;
				w -= std::max (0.5, -0.7 * worst * w / (w + d)), d -= std::max (0.5, -0.7 * worst * d / (w + d));
				if (w < 6.0 || d < 6.0) break;
			}
			w *= f, d *= f;
		};
		// along a block's edges: rows depth deep, fronts of a to b [m]; fn (edge, place of the front's middle, direction, width, its random numbers)
		auto rows = [&](const NetPoly &q, double depth, double setback, double fa, double fb, const std::function<void(size_t, P2, P2, double, Rnd&)> &fn) {
			size_t n = q.e.size();
			for (size_t i = 0; i < n; i++) {
				P2 a = q.At (i), b = q.At (i + 1), u = Unit (b - a), v{ -u.y, u.x };
				double L = Len (b - a), D2 = depth + setback;
				P2 pu = Unit (a - q.At (i + n - 1)), nu = Unit (q.At (i + 2) - b);
				double s0 = Dot (u, pu * -1.0), s1 = Dot (u * -1.0, nu); // (cosines of the inner angles)
				auto off = [&](double c, bool second) { // (from a corner: an acute one is left open, one of the two rows ends at the other)
					double s = sqrt (std::max (1e-4, 1.0 - c * c));
					if (c > 0.12) return second ? D2 / s : D2 * c / s;
					return second && c > -0.35 ? D2 : setback;
				};
				double x0 = off (s0, true), x1 = L - off (s1, false);
				if (x1 - x0 < 0.7 * fa) continue;
				Rnd r (Hash (bseed, 0xed6e + i));
				std::vector<double> cut{ x0 };
				while (cut.back() < x1 - 1.0) { double w = r (fa, fb); cut.push_back (cut.back() + w > x1 - 0.6 * fa ? x1 : cut.back() + w); }
				for (size_t k = 0; k + 1 < cut.size(); k++) {
					Rnd rl (Hash (r.s, k));
					fn (i, a + u * (0.5 * (cut[k] + cut[k + 1])) + v * setback, u, cut[k + 1] - cut[k], rl);
				}
			}
		};

		for (const NetBlock &B : D.blocks) {
			if (!B.seed || !CellHas (row, col, B.dir) || Mapped (B.dir)) continue;
			// (a district reaches into ground of a style without a network: its own blocks)
			if (styles[GridOf (OwnerId (B.dir)).style].net == Style::NONE) continue;
			Zone z;
			z.rb = Rnd (B.seed);
			z.clr = Clearance (B.dir);
			if (z.clr <= 0.0) continue;
			double la, lo, wa, park, tone = 6.0;
			LatLng (B.dir, la, lo);
			Core (B.dir, z.core, z.hMax, z.dtBuilt);
			z.lit = std::max (lights->Sample (la, lo), 0.7 * z.dtBuilt);
			z.built = std::max (SmoothStep (0.05, 0.3, z.lit), z.dtBuilt) * z.clr;
			Rnd &rb = z.rb;
			if (z.built <= 0.0 || rb () >= std::min (1.0, z.built * 1.6)) continue;
			bool seen = GroundAt (la, lo, wa, park, tone);
			bseed = B.seed, nth = 0;
			const double core = z.core, hMax = z.hMax, pLot = std::min (1.0, z.built * 1.4);
			const NetPoly &q = B.p;
			P2 ax, mid;
			double L, W;
			q.Box (ax, L, W, mid);
			if (W < 9.0) continue;
			if (rb () < st.park * 0.5 * (1.0 - 0.6 * core)) continue; // (a square)
			double A = q.Area ();
			// (the edge of the towers ragged, not a circle)
			double edge = core * (0.6 + 0.5 * rb ()) * (1.0 + 0.35 * Noise (site.seed ^ 0x3d9e, B.c.x / 500.0, B.c.y / 500.0));
			bool towers = edge > 0.32 && hMax > 60.0, mids = core > 0.12 || z.dtBuilt > 0.4;
			double dc = site.owner >= 0 ? (centres[site.owner].dir - B.dir).length() * R : 1e30;
			bool old = !grid && st.oldTown > 0.0 && site.owner >= 0 && dc < (centres[site.owner].downtown ? st.oldTown : std::min (st.oldTown, 0.7 * centres[site.owner].rCore));

			if (minHeight > 30.0 && !towers && !estate) continue; // (nothing so high here)

			if (towers) {
				// parcels: towers among older blocks that fill theirs
				std::vector<NetPoly> pc{ q }, done;
				while (!pc.empty()) {
					NetPoly p = pc.back(); pc.pop_back();
					P2 a, m; double l, w;
					p.Box (a, l, w, m);
					if ((l < 62.0 || l * w < 1500.0) || done.size() + pc.size() > 10) { done.push_back (p); continue; }
					P2 u{ -a.y, a.x }, c = p.Centre () + a * (rb (-0.08, 0.08) * l);
					NetPoly x = p.Cut (c, u, 0, 0), y = p.Cut (c, u * -1.0, 0, 0);
					if (x.e.size() < 3 || y.e.size() < 3) { done.push_back (p); continue; }
					pc.push_back (x), pc.push_back (y);
				}
				for (size_t i = 0; i < done.size(); i++) {
					Rnd rl (Hash (B.seed, 0x70 + i));
					P2 c, u; double w, d;
					fit (done[i], 0.97, c, u, w, d);
					if (rl () < 0.22 * (1.0 - core) + (hMax < 250.0 ? 0.12 : 0.02)) { nth += 2; continue; } // (a car park, a plaza)
					double k = rl (), rise = rl ();
					if (k < 0.35 + 0.35 * core) {
						double h = std::max (28.0, hMax * (0.25 + 0.75 * core) * (0.3 + 0.75 * rise * rise * rise) * (rl () < 0.05 ? 1.7 : 1.0));
						bool podium = h > 70.0 && rl () < 0.55;
						double f = podium ? rl (0.55, 0.78) : rl (0.82, 1.0), tw = std::min (w * f, rl (38.0, 60.0)), td = std::min (d * f, rl (30.0, 46.0));
						P2 v{ -u.y, u.x };
						if (podium) { int n = (int)rl (2.0, 6.0); emit (c, u, w, d, n * 4.3 + 1.0, LOWRISE, n, 4.3); }
						emit (c + u * (rl (-0.5, 0.5) * (w - tw)) + v * (rl (-0.5, 0.5) * (d - td)), u, tw, td, h, TOWER, std::max (1, (int)((h - 2.0) / 3.9)), 3.9);
					} else {
						int n = (int)floor (rl (st.midStoreys[0], st.midStoreys[1] + (hMax > 250.0 ? 13.0 : 3.0)));
						emit (c, u, w, d, n * 3.7 + 1.0, MIDRISE, n, 3.7);
					}
				}
			} else if (mids && !grid) {
				// round the block: one cornice along the streets, wings in the court
				double depth = std::min (rb (10.5, 13.5), 0.42 * W);
				int base = (int)floor (old ? rb (4.0, 5.99) : rb (st.midStoreys[0] + 1.0, st.midStoreys[1] - 0.01));
				bool solid = A < 700.0;
				if (solid) { P2 c, u; double w, d; fit (q, 1.0, c, u, w, d); emit (c, u, w, d, base * st.storey + 1.5, MIDRISE, base, st.storey); continue; }
				double fa = old ? 13.0 : 20.0, fb = old ? 26.0 : 42.0;
				double in = 0.5 * W - depth;
				rows (q, depth, 0.0, fa, fb, [&](size_t, P2 p, P2 u, double w, Rnd &r) {
					P2 v{ -u.y, u.x };
					double t = r ();
					int n = std::max (2, base + (t < (old ? 0.3 : 0.13) ? -1 : t > (old ? 0.75 : 0.93) ? 1 : 0));
					if (r () > pLot * 1.2) { nth += 2; return; }
					emit (p + v * (0.5 * depth), u, w, depth, n * st.storey + r (0.9, 1.7), MIDRISE, n, st.storey);
					double wl = in * r (0.5, 0.95); // (a wing into the court)
					if (in > 7.0 && w > 13.0 && r () < 0.4) {
						int m = std::max (1, n - (int)r (0.0, 3.0));
						P2 c = p + v * (depth + 0.5 * wl) + u * ((r () < 0.5 ? -0.5 : 0.5) * (w - 7.0));
						if (q.EdgeDist (c) > 0.5 * wl) emit (c, v, wl, 7.0, m * st.storey + r (0.4, 0.9), LOWRISE, m, st.storey);
					} else nth++;
				});
			} else if (mids) {
				// midtown blocks: buildings to the street, car parks between them
				double depth = std::min (rb (22.0, 32.0), 0.47 * W);
				double full = std::clamp (0.45 + 1.1 * core, 0.0, 0.92);
				rows (q, depth, 1.0, 18.0, 52.0, [&](size_t, P2 p, P2 u, double w, Rnd &r) {
					if (r () > full) { nth++; return; }
					double t = r ();
					int n = (int)floor (t < 0.5 ? r (1.0, 3.9) : r (st.midStoreys[0], st.midStoreys[1] + 0.99));
					double d = depth * r (0.75, 1.0);
					emit (p + P2{ -u.y, u.x } * (0.5 * d), u, w * r (0.8, 1.0), d, n * 3.6 + 1.0, n < 4 ? LOWRISE : MIDRISE, n, 3.6);
				});
			} else if (estate && z.lit > 0.25) {
				// slabs and point towers in open ground, all one way
				P2 v{ -ax.y, ax.x };
				bool slabs = uD * 100.0 - floor (uD * 100.0) < 0.6;
				double px = slabs ? 88.0 : 58.0, pz = slabs ? 46.0 : 58.0;
				int nx = std::max (1, (int)(L / px)), nz = std::max (1, (int)(W / pz)), n = (int)floor (slabs ? rb (5.0, 11.99) : rb (9.0, 20.0));
				for (int i = 0; i < nx; i++)
					for (int j = 0; j < nz; j++) {
						Rnd r (Hash (B.seed, 0xe5 + i * 64 + j));
						P2 p = mid + ax * (((i + 0.5) / nx - 0.5) * L) + v * (((j + 0.5) / nz - 0.5) * W);
						double w = slabs ? r (48.0, 68.0) : r (18.0, 25.0), d = slabs ? 12.5 : r (16.0, 22.0);
						bool in = true;
						for (int k = 0; k < 4; k++) in &= q.Inside (p + ax * ((k & 1 ? 0.5 : -0.5) * w) + v * ((k & 2 ? 0.5 : -0.5) * d));
						if (!in || r () > pLot) { nth++; continue; }
						emit (p, ax, w, d, n * st.storey + 1.5, MIDRISE, n, st.storey);
					}
			} else if ((seen && tone + 1.5 * rb () > (grid ? 12.7 : 11.0) && A > 2500.0) || (!seen && uD < st.industrial * 0.7 && !old)) {
				// works, warehouses, stores: large sheds, yards about them
				std::vector<NetPoly> pc{ q }, done;
				while (!pc.empty()) {
					NetPoly p = pc.back(); pc.pop_back();
					P2 a, m; double l, w;
					p.Box (a, l, w, m);
					if (l < 125.0 + 90.0 * uD || pc.size() + done.size() > 5) { done.push_back (p); continue; }
					P2 u{ -a.y, a.x }, c = p.Centre () + a * (rb (-0.12, 0.12) * l);
					pc.push_back (p.Cut (c, u, 0, 0)), pc.push_back (p.Cut (c, u * -1.0, 0, 0));
					if (pc.back().e.size() < 3 || pc[pc.size() - 2].e.size() < 3) { pc.pop_back(), pc.pop_back(); done.push_back (p); }
				}
				for (size_t i = 0; i < done.size(); i++) {
					Rnd r (Hash (B.seed, 0x1d + i));
					P2 c, u; double w, d;
					fit (done[i], 0.9, c, u, w, d);
					if (r () > pLot) { nth += 2; continue; }
					double big = r (); double w1 = w * (big < 0.4 ? r (0.25, 0.5) : r (0.55, 0.95)), d1 = d * (big < 0.4 ? r (0.3, 0.55) : r (0.45, 0.85)), h = r (6.5, 12.0);
					P2 v{ -u.y, u.x };
					P2 p = c + u * (r (-0.5, 0.5) * (w - w1)) + v * (0.5 * (d - d1));
					emit (p, u, w1, d1, h, INDUSTRIAL, 1, h - 1.0);
					if (r () < 0.5) emit (p - v * (0.5 * d1 + 5.0) + u * (r (-0.35, 0.35) * w1), u, std::min (w1 * 0.4, 26.0), 10.0, 7.2, LOWRISE, 2, 3.3); else nth++; // (its offices in front)
				}
			} else if (!grid && (old || (z.lit > 0.35 && uD > 0.45))) {
				// terraces: narrow houses wall to wall along the streets, gardens behind
				double depth = std::min (rb (8.5, 11.0), 0.42 * W);
				int base = old ? (rb () < 0.5 ? 3 : 2) : (int)floor (rb (st.lowStoreys[0], st.lowStoreys[1] + 0.3));
				rows (q, depth, old ? 0.0 : uD > 0.7 ? 3.5 : 0.5, old ? 6.0 : 6.5, old ? 12.0 : 14.0, [&](size_t, P2 p, P2 u, double w, Rnd &r) {
					if (r () > pLot * (old ? 1.2 : 0.95)) { nth += 2; return; }
					double t = r ();
					int n = std::max (1, base + (t < 0.2 ? -1 : t > 0.85 ? 1 : 0));
					double d = depth * r (0.88, 1.08);
					P2 v{ -u.y, u.x };
					emit (p + v * (0.5 * d), u, w, d, n * 3.0 + r (0.8, 2.5), LOWRISE, n, 3.0);
					if (W > 38.0 && r () < 0.3) emit (p + v * (d + 2.5) + u * (0.2 * w), v, 5.5, std::min (4.5, 0.5 * w), 3.6 + r (0.0, 2.0), HOUSE, 1, 2.7); else nth++;
				});
			} else {
				// detached houses along the streets; stores along the avenues of grid cities
				bool shops = grid && B.avenue && rb () < (seen ? SmoothStep (5.0, 9.0, tone) : 0.35);
				double lot = st.houseLot * rb (0.9, 1.2);
				double set0 = grid ? rb (6.5, 9.5) : rb (3.5, 7.0);
				rows (q, grid ? 17.0 : 13.0, set0, lot * 0.9, lot * 1.2, [&](size_t i, P2 p, P2 u, double w, Rnd &r) {
					P2 v{ -u.y, u.x };
					if (shops && q.e[i].avenue) {
						if (r () > 0.45) { nth += 2; return; } // (parking)
						double d = r (12.0, 24.0);
						emit (p + v * (10.0 + 0.5 * d), u, w * 0.98, d, r (5.0, 7.0), LOWRISE, 1, 4.2);
						nth++;
						return;
					}
					if (r () >= pLot) { nth += 2; return; }
					int n = r () < st.houseStoreys - 1.0 ? 2 : 1;
					double hw = std::min (st.houseW * r (0.8, 1.2), 0.86 * w), hd = st.houseD * r (0.8, 1.2);
					double t = r (-0.035, 0.035), sl = r (-0.5, 0.5) * (0.9 * w - hw), back = r (0.0, 2.5);
					P2 f{ u.x - t * u.y, u.y + t * u.x }, fv{ -f.y, f.x }, c = p + u * sl + v * (back + 0.5 * hd);
					emit (c, f, hw, hd, n * 2.8 + r (1.8, 3.2), HOUSE, n, 2.8);
					if (r () < st.houseWing) { // (a wing or garage: an L)
						double ww = std::min (6.4, 0.5 * hw), wd = r (5.0, 7.5);
						emit (c + f * ((r () < 0.5 ? -0.5 : 0.5) * (hw - ww)) + fv * ((r () < 0.65 ? -0.5 : 0.5) * (hd + wd - 2.0)), fv, wd + 1.0, ww, 2.7 + r (1.2, 2.0), HOUSE, 1, 2.7);
					} else nth++;
				});
			}
		}
		// the bridges
		for (size_t i = 0; i < D.streets.size(); i++) {
			const NetStreet &x = D.streets[i];
			if (x.kind != 2 || !CellHas (row, col, x.mid) || Mapped (x.mid)) continue;
			bseed = Hash (site.seed, 0xb71d6e + i), nth = 0;
			double h = 8.0;
			if (minHeight < 12.0) { double m = minHeight; minHeight = 0.0; emit ((x.a + x.b) * 0.5, Unit (x.b - x.a), Len (x.b - x.a), x.w, h, BRIDGE, 1, 3.0); minHeight = m; }
		}
	}
}

void CityMap::MakeNetStreets (int row, int col, std::vector<Street> &out, std::vector<ElevationTile> *etile)
{
	std::vector<std::pair<NetSite, std::shared_ptr<const District>>> ds;
	NetDistricts (row, col, 0.0, ds);
	ElevationManager *emgr = planet->ElevMgr ();
	for (auto &sd : ds)
		for (const NetStreet &x : sd.second->streets) {
			if (x.kind == 2 || !CellHas (row, col, x.mid) || Mapped (x.mid)) continue;
			auto on = [&](P2 p) { Vector d (sd.second->g.ToDir (p.x, p.y)); double la, lo; LatLng (d, la, lo); return d * (R + (emgr ? emgr->Elevation (la, lo, 0, etile) : 0.0)); };
			Street q;
			q.a = on (x.a), q.b = on (x.b), q.width = x.w, q.kind = x.kind;
			out.push_back (q);
		}
}
