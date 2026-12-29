// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "GroundScatter.h"
#include "Orbiter.h"
#include "Config.h"
#include "Planet.h"
#include "ProcTerrain.h"
#include "Base.h"
#include "Cities.h"
#include "Vessel.h"
#include "Psys.h"
#include "Mesh.h"
#include "elevmgr.h"
#include "TerrainDetail.h"
#include "ZTreeMgr.h"
#include "Log.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <fstream>
#include <sstream>

extern Orbiter *g_pOrbiter;
extern PlanetarySystem *g_psys;

namespace scatter {

bool GroundScatter::clientSupport = false;

namespace {

	const size_t MAX_CELLS = 40000; // cached cells (all layers; forests a few km around)
	const int COVER_LEVEL = 14;     // finest surface tile level read for the ground cover (about 40 m per texel on Earth)
	const size_t COVER_TILES = 24;  // cached tiles per layer

	// the climate gate of procedural worlds (ProcTerrain::GroundAt)
	const double PROC_COAST_RECHECK = 60.0;  // Ocean: cells with the seabed within this [m] of the datum evaluate the climate per candidate
	const double PROC_EDGE_RECHECK = 20.0;   // Ice: likewise within this many texels of the open water's edge
	const double PROC_SOLID_LO = 2.0;        // Ocean: no objects below this elevation [m] ...
	const double PROC_SOLID_HI = 10.0;       // ... full density from this (the sea, the floes, the one-texel coast blend)
	const double PROC_ICE_LO = 2.0;          // Ice: no objects within this many texels of the edge (the slush, the water) ...
	const double PROC_ICE_HI = 6.0;          // ... full density from this
	const double PROC_SNOW_CUT = 0.9;        // fraction of the objects snow takes away
	const double PROC_COAST_MIN = 0.35;      // share of the objects left on sediment coasts
	const double BUILT_REACH = 180.0;        // [m] distances to a base's pavement and buildings asked for (GroundScatter::Built)
	const double HANGAR_LAWN = 100.0;        // [m] open ground around a hangar (floodlit at night: CityKit::BaseLights)
	const double BUILT_CELL = 64.0;          // [m] ... the cells of its grid ...
	const int BUILT_OFS = 1 << 20;           // ... numbered from here
	const int PROC_STAT_CELLS = 2000;        // cells after which the cost of a procedural body is logged

	inline uint64_t Mix (uint64_t x)
	{
		x += 0x9e3779b97f4a7c15ull;
		x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
		x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
		return x ^ (x >> 31);
	}
	inline uint64_t Hash (uint64_t a, uint64_t b) { return Mix (a ^ Mix (b)); }

	/// uniform random numbers from a hash
	struct Rnd {
		uint64_t s;
		explicit Rnd (uint64_t seed): s (seed) {}
		double operator() () { s = Mix (s); return (double)(s >> 11) * (1.0 / 9007199254740992.0); }
	};

	inline double SmoothStep (double a, double b, double x)
	{
		double t = std::clamp ((x - a) / (b - a), 0.0, 1.0);
		return t * t * (3.0 - 2.0 * t);
	}

	inline Vector Dir (double lat, double lng)
	{
		return Vector (cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng));
	}

	inline uint64_t CellKey (int layer, int row, int col)
	{
		return ((uint64_t)layer << 56) | ((uint64_t)(uint32_t)row << 28) | (uint64_t)(uint32_t)col;
	}

	/// a convex polytope scaled, rotated and moved (p' = R s p + pos)
	convex::Polytope Transform (const convex::Polytope &P, const Matrix &R, double s, const Vector &pos)
	{
		convex::Polytope Q = P;
		for (Vector &v : Q.v) v = mul (R, v * s) + pos;
		for (convex::Face &f : Q.f) {
			f.n = mul (R, f.n);
			f.d = dotp (f.n, Q.v[f.idx[0]]);
		}
		Q.centre = mul (R, P.centre * s) + pos;
		Q.radius = P.radius * s;
		Q.volume = P.volume * s * s * s;
		return Q;
	}

	/// a tapered trunk: octagonal frustum from below the ground to h
	convex::Polytope Trunk (double r, double h)
	{
		std::vector<Vector> pts;
		for (int i = 0; i < 8; i++) {
			double a = i * Pi / 4.0;
			pts.push_back (Vector (r * cos (a), -0.5, r * sin (a)));
			pts.push_back (Vector (0.5 * r * cos (a), h, 0.5 * r * sin (a)));
		}
		convex::Polytope P;
		convex::Build (pts, P);
		return P;
	}

} // namespace

/// DXT1 (BC1) blocks of a DDS image -> RGBA8 (r in the low byte)
bool DecodeDXT1 (const uint8_t *data, size_t n, std::vector<uint32_t> &px, int &w, int &h)
{
	if (n < 128 || memcmp (data, "DDS ", 4) || memcmp (data + 84, "DXT1", 4)) return false;
	uint32_t hh, ww;
	memcpy (&hh, data + 12, 4);
	memcpy (&ww, data + 16, 4);
	w = (int)ww, h = (int)hh;
	if (w < 4 || h < 4 || n < 128 + (size_t)(w / 4) * (h / 4) * 8) return false;
	px.assign ((size_t)w * h, 0);
	const uint8_t *b = data + 128;
	auto rgb = [](uint16_t c) {
		uint32_t r = (c >> 11) & 31, g = (c >> 5) & 63, bl = c & 31;
		return Vector ((r << 3 | r >> 2), (g << 2 | g >> 4), (bl << 3 | bl >> 2));
	};
	auto pack = [](const Vector &c, uint32_t a) {
		return (uint32_t)c.x | (uint32_t)c.y << 8 | (uint32_t)c.z << 16 | a << 24;
	};
	for (int by = 0; by < h / 4; by++)
		for (int bx = 0; bx < w / 4; bx++, b += 8) {
			uint16_t c0 = b[0] | b[1] << 8, c1 = b[2] | b[3] << 8;
			uint32_t bits = b[4] | b[5] << 8 | b[6] << 16 | (uint32_t)b[7] << 24;
			Vector e0 = rgb (c0), e1 = rgb (c1);
			uint32_t pal[4];
			pal[0] = pack (e0, 255), pal[1] = pack (e1, 255);
			if (c0 > c1) {
				pal[2] = pack ((e0 * 2.0 + e1) / 3.0, 255);
				pal[3] = pack ((e0 + e1 * 2.0) / 3.0, 255);
			} else {
				pal[2] = pack ((e0 + e1) * 0.5, 255);
				pal[3] = 0; // (transparent)
			}
			for (int k = 0; k < 16; k++)
				px[(size_t)(by * 4 + k / 4) * w + bx * 4 + k % 4] = pal[(bits >> (2 * k)) & 3];
		}
	return true;
}

// =======================================================================
// Cover

Cover::Cover (const Planet *p): planet (p), maxLevel (COVER_LEVEL)
{
	DWORD src = g_pOrbiter->Cfg()->CfgPRenderPrm.TileLoadFlags;
	const char *name[2] = { "Surf", "Mask" };
	ZTreeMgr::Layer lay[2] = { ZTreeMgr::LAYER_SURF, ZTreeMgr::LAYER_MASK };
	char cbuf[512];
	for (int i = 0; i < 2; i++) {
		if (src & 0x0002) {
			g_pOrbiter->Cfg()->PTexPath (cbuf, planet->Name());
			tree[i] = ZTreeMgr::CreateFromFile (cbuf, lay[i]);
		}
		if (src & 0x0001) {
			std::string f = std::string (planet->Name()) + "\\" + name[i];
			g_pOrbiter->Cfg()->PTexPath (cbuf, f.c_str());
			dir[i] = cbuf;
		}
	}
}

Cover::~Cover ()
{
	for (int i = 0; i < 2; i++) delete tree[i];
}

bool Cover::Load (int layer, int lvl, int ilat, int ilng, Tile &t)
{
	t.lvl = lvl, t.ilat = ilat, t.ilng = ilng;
	if (tree[layer]) {
		BYTE *buf = nullptr;
		DWORD n = tree[layer]->ReadData (lvl, ilat, ilng, &buf);
		if (n) {
			bool ok = DecodeDXT1 (buf, n, t.px, t.w, t.h);
			tree[layer]->ReleaseData (buf);
			if (ok) return true;
		}
	}
	if (!dir[layer].empty()) {
		char fname[64];
		snprintf (fname, sizeof(fname), "\\%02d\\%06d\\%06d.dds", lvl, ilat, ilng);
		std::string path = dir[layer] + fname;
		for (char &c : path) if (c == '\\') c = '/';
		std::ifstream ifs (path, std::ios::binary);
		if (ifs.good()) {
			std::vector<uint8_t> d ((std::istreambuf_iterator<char> (ifs)), std::istreambuf_iterator<char> ());
			if (DecodeDXT1 (d.data(), d.size(), t.px, t.w, t.h)) return true;
		}
	}
	return false;
}

const Cover::Tile *Cover::Get (int layer, double lat, double lng, int level)
{
	if (!tree[layer] && dir[layer].empty()) return nullptr;
	// the finest tile up to maxLevel that has data
	for (int lvl = level ? level : maxLevel; lvl >= 4; lvl--) {
		int nlat = 1 << (lvl - 4), nlng = 2 << (lvl - 4);
		int ilat = std::clamp ((int)((Pi05 - lat) / Pi * nlat), 0, nlat - 1);
		int ilng = std::clamp ((int)((lng + Pi) / Pi2 * nlng), 0, nlng - 1);
		for (Tile &t : cache[layer])
			if (t.lvl == lvl && t.ilat == ilat && t.ilng == ilng) { t.used = ++clock; return t.w ? &t : nullptr; }
		bool exists = tree[layer] ? tree[layer]->Idx (lvl, ilat, ilng) != (DWORD)-1 : true;
		if (!exists) continue;
		Tile t;
		if (!Load (layer, lvl, ilat, ilng, t)) {
			if (tree[layer]) continue;
			t.w = 0; // (no loose file either: remembered)
		}
		t.used = ++clock;
		if (cache[layer].size() >= COVER_TILES) {
			auto lru = std::min_element (cache[layer].begin(), cache[layer].end(), [](const Tile &a, const Tile &b) { return a.used < b.used; });
			*lru = std::move (t);
			return lru->w ? &*lru : nullptr;
		}
		cache[layer].push_back (std::move (t));
		if (cache[layer].back().w) return &cache[layer].back();
	}
	return nullptr;
}

bool Cover::Sample (double lat, double lng, Vector &rgb, double &water, int level)
{
	std::lock_guard<std::mutex> lk (mtx);
	const Tile *t = Get (0, lat, lng, level);
	if (!t) return false;
	auto texel = [&](const Tile *t) {
		int nlat = 1 << (t->lvl - 4), nlng = 2 << (t->lvl - 4);
		double u = (lng + Pi) / Pi2 * nlng - t->ilng;
		double v = (Pi05 - lat) / Pi * nlat - t->ilat;
		int x = std::clamp ((int)(u * t->w), 0, t->w - 1), y = std::clamp ((int)(v * t->h), 0, t->h - 1);
		return t->px[(size_t)y * t->w + x];
	};
	uint32_t c = texel (t);
	rgb = Vector ((c & 255) / 255.0, ((c >> 8) & 255) / 255.0, ((c >> 16) & 255) / 255.0);
	water = 0.0;
	if (const Tile *m = Get (1, lat, lng))
		water = (texel (m) >> 24) < 128 ? 1.0 : 0.0; // (mask alpha 0: water)
	return true;
}

double Cover::Colour (double lat, double lng, int level, Vector &rgb)
{
	std::lock_guard<std::mutex> lk (mtx);
	const Tile *t = Get (0, lat, lng, level);
	if (!t) return 0.0;
	const int nlat = 1 << (t->lvl - 4), nlng = 2 << (t->lvl - 4);
	const int x = std::clamp ((int)(((lng + Pi) / Pi2 * nlng - t->ilng) * t->w), 0, t->w - 1), y = std::clamp ((int)(((Pi05 - lat) / Pi * nlat - t->ilat) * t->h), 0, t->h - 1);
	const uint32_t c = t->px[(size_t)y * t->w + x];
	rgb = Vector ((c & 255) / 255.0, ((c >> 8) & 255) / 255.0, ((c >> 16) & 255) / 255.0);
	return Pi / nlat / t->h;
}

bool Cover::Land (int lvl, int ilat, int ilng, int n, uint8_t *land)
{
	for (int layer = 1; layer >= 0; layer--) {
		if (!tree[layer] && dir[layer].empty()) continue;
		for (int l = lvl, d = 0; l >= 4; l--, d++) {
			Tile t;
			{
				std::lock_guard<std::mutex> lk (mtx);
				if (tree[layer] && tree[layer]->Idx (l, ilat >> d, ilng >> d) == (DWORD)-1 && dir[layer].empty()) continue;
				if (!Load (layer, l, ilat >> d, ilng >> d, t)) continue;
			}
			// (the part of the tile that is asked for)
			const double sc = 1.0 / (1 << d), u0 = (ilng & ((1 << d) - 1)) * sc, v0 = (ilat & ((1 << d) - 1)) * sc;
			for (int y = 0; y < n; y++)
				for (int x = 0; x < n; x++) {
					int px = std::min ((int)((u0 + (x + 0.5) / n * sc) * t.w), t.w - 1), py = std::min ((int)((v0 + (y + 0.5) / n * sc) * t.h), t.h - 1);
					uint32_t c = t.px[(size_t)py * t.w + px];
					bool water;
					if (layer == 1) water = (c >> 24) < 128;
					else {
						double r = (c & 255) / 255.0, g = ((c >> 8) & 255) / 255.0, b = ((c >> 16) & 255) / 255.0;
						water = b > r * 1.15 && b >= g * 0.95 && (r + g + b) / 3.0 < 0.3;
					}
					land[(size_t)y * n + x] = water ? 0 : 1;
				}
			return true;
		}
	}
	return false;
}

// =======================================================================
// GroundScatter

namespace {
	std::atomic<uint64_t> scatterSerial{ 0 };
	const size_t PREFETCH_MAX = 4096; // cells made ahead and not taken (dropped beyond)
}

GroundScatter::GroundScatter (const Planet *p, const std::vector<BaseText> &bases, uint32_t baseGeneration): planet (p), R (p->Size()), serial (++scatterSerial)
{
	etile = std::make_unique<std::vector<ElevationTile>> (16);
	seed = 0x5ca7u;
	for (const char *c = planet->Name(); *c; c++) seed = seed * 31u + (uint8_t)*c;
	Load ();
	if (!active) return;
	builtGeneration = baseGeneration;
	for (const BaseText &b : bases) built.push_back (MakeBuilt (b));
}

std::vector<GroundScatter::BaseText> GroundScatter::StockBases (const Planet *p)
{
	std::vector<BaseText> bt;
	for (DWORD i = 0; i < p->nBase (); i++) {
		const Base *b = p->GetBase (i);
		if (!b->Stock () || b->FromText () || b->Floating ()) continue; // ([basebuilder] one made from text: Planet::Clearing)
		double lng, lat;
		b->EquPos (lng, lat);
		bt.push_back ({ b, lng, lat, b->SourceText () });
	}
	return bt;
}

void GroundScatter::Note (const char *format, ...)
{
	char cbuf[512];
	va_list ap;
	va_start (ap, format);
	vsnprintf (cbuf, sizeof(cbuf), format, ap);
	va_end (ap);
	notes.push_back (cbuf);
}

void GroundScatter::LogNotes ()
{
	for (const std::string &n : notes) LOGOUT ("%s", n.c_str ());
	notes.clear ();
}

GroundScatter::~GroundScatter () {}

bool GroundScatter::LoadAssets (const std::string &file, bool included, double sizeMin, double sizeMax)
{
	std::ifstream ifs (g_pOrbiter->Cfg()->ConfigFile ("Scatter/" + file));
	if (!ifs.good()) {
		if (included) Note (">>> WARNING: Ground scatter: cannot read Config/Scatter/%s", file.c_str());
		return false; // (a planet without ground scatter)
	}
	std::string line;
	while (std::getline (ifs, line)) {
		size_t c = line.find (';');
		if (c != std::string::npos) line.erase (c);
		std::istringstream ss (line);
		std::string tok;
		if (!(ss >> tok)) continue;
		Asset a;
		if (tok == "ROCK") {
			a.kind = ROCK;
			if (!(ss >> a.name >> a.radius >> a.height)) continue;
			if (a.Size() < sizeMin || a.Size() >= sizeMax) continue; // (ASSETS size=)
			// collision hull: the convex hull of the coarsest level of detail
			std::string m = a.name + "_lod2";
			Mesh mesh;
			if (ReadMeshGeometry (m.c_str(), mesh)) {
				std::vector<Vector> pts;
				for (DWORD g = 0; g < mesh.nGroup(); g++) {
					const GroupSpec *gs = mesh.GetGroup (g);
					for (DWORD i = 0; i < gs->nVtx; i++) pts.push_back (Vector (gs->Vtx[i].x, gs->Vtx[i].y, gs->Vtx[i].z));
				}
				a.hasHull = convex::Build (pts, a.hull);
			}
		} else if (tok == "PLANT") {
			std::string kind;
			if (!(ss >> kind >> a.name >> a.height >> a.trunk)) continue;
			a.kind = kind == "TREE" ? TREE : kind == "SHRUB" ? SHRUB : GRASS;
			std::string opt;
			while (ss >> opt) {
				size_t eq = opt.find ('='), co = opt.find (':');
				std::string key = opt.substr (0, eq);
				if (eq == std::string::npos) continue;
				std::string val = opt.substr (eq + 1);
				if (key == "cover") a.cover = val;
				else if (key == "edge") a.edge = std::max (atof (val.c_str()), 0.01);
				else if (key == "share") a.share = std::max (atof (val.c_str()), 0.0);
				else if (co != std::string::npos && (key == "lat" || key == "lng" || key == "elev")) {
					double x0 = atof (opt.substr (eq + 1, co - eq - 1).c_str()), x1 = atof (opt.substr (co + 1).c_str());
					if (key == "lat") a.lat0 = x0, a.lat1 = x1; else if (key == "lng") a.lng0 = x0, a.lng1 = x1; else a.elev0 = x0, a.elev1 = x1;
				}
			}
			a.radius = a.height * (a.kind == TREE ? 0.3 : 0.5);
			if (a.kind == TREE && a.trunk > 0.0) {
				a.hull = Trunk (a.trunk, 0.55 * a.height);
				a.hasHull = true;
			}
		} else if (tok == "TINT") {
			double r, g, b;
			std::string first;
			std::streampos pos = ss.tellg();
			if ((ss >> first) && first == "auto") {
				double mix, alb, br, bg, bb;
				const ProcTerrain *pt = planet->ProcSurface ();
				if (!(ss >> mix >> alb >> br >> bg >> bb)) continue;
				if (!pt || pt->Prm().cls == ProcTerrain::GAS) {
					Note (">>> WARNING: Ground scatter of %s: TINT auto needs a procedural surface; tint 1", planet->Name());
					tint = Vector (1, 1, 1);
					continue;
				}
				const ProcTerrain::Params &pr = pt->Prm();
				double T[3], B[3] = { br, bg, bb }, t[3];
				for (int c = 0; c < 3; c++) T[c] = alb * (pr.colLow[c] + mix * (pr.colHigh[c] - pr.colLow[c]));
				auto lum = [](const double *v) { return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]; };
				double L = lum (T) / std::max (lum (B), 1e-3);
				for (int c = 0; c < 3; c++)
					t[c] = std::clamp (L * std::clamp ((T[c] / std::max (B[c], 1e-3)) / L, 0.6, 1.6), 0.1, 6.0);
				tint = Vector (t[0], t[1], t[2]);
				Note ("Ground scatter of %s: tint %.2f %.2f %.2f (target %.3f %.3f %.3f, set albedo %.3f %.3f %.3f)",
					planet->Name(), t[0], t[1], t[2], T[0], T[1], T[2], br, bg, bb);
				continue;
			}
			ss.clear();
			ss.seekg (pos);
			if (ss >> r >> g >> b) tint = Vector (r, g, b);
			continue;
		} else if (tok == "ASSETS") {
			std::string f;
			if (!(ss >> f)) continue;
			double lo = sizeMin, hi = sizeMax; // (the parent's filter, or the line's own)
			std::string opt;
			while (ss >> opt)
				if (!opt.compare (0, 5, "size=")) {
					size_t co = opt.find (':');
					if (co != std::string::npos) lo = atof (opt.c_str() + 5), hi = atof (opt.c_str() + co + 1);
				}
			LoadAssets (f, true, lo, hi);
			continue;
		} else if (tok == "LAYER") {
			Layer L;
			std::string kind, cov;
			int col;
			if (!(ss >> L.name >> kind >> L.minSize >> L.maxSize >> L.cell >> L.spacing >> L.density >> L.range >> col >> cov)) continue;
			L.kind = kind == "ROCK" ? ROCK : kind == "TREE" ? TREE : kind == "SHRUB" ? SHRUB : GRASS;
			L.collide = col != 0;
			L.cover = cov == "slope" ? Layer::SLOPE : cov == "bare" ? Layer::BARE : cov == "forest" ? Layer::FOREST :
				cov == "bush" ? Layer::BUSH : cov == "meadow" ? Layer::MEADOW : cov == "arid" ? Layer::ARID : Layer::NONE;
			L.coverName = cov;
			L.cell = std::max (L.cell, 1.0);
			L.spacing = std::clamp (L.spacing, 0.1, L.cell);
			layers.push_back (L);
			continue;
		} else continue;
		if (a.Size() < sizeMin || a.Size() >= sizeMax) continue;
		a.tint = tint;
		assets.push_back (std::move (a));
	}
	return true;
}

void GroundScatter::Load ()
{
	if (!g_pOrbiter->Cfg()->CfgVisualPrm.bGroundScatter) return;
	if (g_pOrbiter->GetGraphicsClient() && !clientSupport) return;
	if (const char *ns = getenv ("ORBITER_NO_SCATTER"))
		if (*ns && *ns != '0') return;
	bool found = LoadAssets (std::string (planet->Name()) + ".cfg");
	const ProcTerrain *pt = planet->ProcSurface ();
	if (pt && pt->Prm().cls != ProcTerrain::GAS) {
		proc = pt; // (the climate gate, with or without a body file)
		if (!found) {
			// (a procedural world without a file: the template of its class)
			defaultTemplate = std::string ("Default_") + ProcTerrain::ClassName (pt->Prm().cls) + ".cfg";
			tint = Vector (1, 1, 1);
			if (!LoadAssets (defaultTemplate, true)) defaultTemplate.clear();
		}
	}
	if (layers.empty() || assets.empty()) return;

	for (Layer &L : layers) {
		for (size_t i = 0; i < assets.size(); i++) {
			const Asset &a = assets[i];
			if (a.kind != L.kind || a.Size() < L.minSize || a.Size() >= L.maxSize) continue;
			if (!a.cover.empty() && a.cover != L.coverName) continue; // (another habitat)
			L.assets.push_back ((int)i);
			// (rocks: more small ones)
			L.weight.push_back (a.kind == ROCK ? pow (a.Size(), -1.5) : a.share);
		}
	}
	if (!proc) cover = std::make_unique<Cover> (planet); // (procedural worlds have no surface tiles)
	active = true;
	int nObst = 0;
	for (const Layer &L : layers)
		for (int i : L.assets)
			if (L.collide && assets[i].hasHull) nObst++;
	Note ("Ground scatter of %s: %d assets, %d layers, %d obstacle types%s%s%s", planet->Name(), (int)assets.size(), (int)layers.size(), nObst,
		defaultTemplate.empty() ? "" : " (default: ", defaultTemplate.c_str(), defaultTemplate.empty() ? "" : ")");
}

int GroundScatter::Rows (const Layer &L) const
{
	return std::max (1, (int)(Pi * R / L.cell));
}

int GroundScatter::Cols (const Layer &L, int row) const
{
	int nr = Rows (L);
	double lat = -Pi05 + (row + 0.5) * Pi / nr;
	return std::max (1, (int)(Pi2 * R * cos (lat) / L.cell));
}

void GroundScatter::CellsNear (int layer, const Vector &p, double radius, std::vector<std::pair<int,int>> &out) const
{
	PrepareThreads ();
	out.clear();
	if (layer < 0 || layer >= (int)layers.size()) return;
	const Layer &L = layers[layer];
	double r = p.length();
	if (r <= 0.0) return;
	double lat = asin (std::clamp (p.y / r, -1.0, 1.0)), lng = atan2 (p.z, p.x);
	double a = radius / R;
	int nr = Rows (L);
	double dth = Pi / nr;
	int r0 = std::max (0, (int)floor ((lat - a + Pi05) / dth)), r1 = std::min (nr - 1, (int)floor ((lat + a + Pi05) / dth));
	for (int row = r0; row <= r1; row++) {
		int nc = Cols (L, row);
		double la = std::max (fabs (-Pi05 + row * dth), fabs (-Pi05 + (row + 1) * dth));
		double cl = cos (std::min (la, Pi05));
		double dl = cl > 1e-6 ? a / cl : Pi;
		double w = Pi2 / nc;
		if (dl >= Pi) {
			for (int c = 0; c < nc; c++) out.push_back ({ row, c });
			continue;
		}
		int c0 = (int)floor ((lng - dl + Pi) / w), c1 = (int)floor ((lng + dl + Pi) / w);
		if (c1 - c0 + 1 >= nc) { c0 = 0, c1 = nc - 1; }
		for (int c = c0; c <= c1; c++) out.push_back ({ row, ((c % nc) + nc) % nc });
	}
}

void GroundScatter::Built::Distance (const Vector &d, double R, double out[BUILT_KINDS]) const
{
	for (int k = 0; k < BUILT_KINDS; k++) out[k] = BUILT_REACH;
	Vector q (d - dir);
	if (q.length () * R > radius) return;
	double x = -dotp (q, north) * R, z = dotp (q, east) * R; // (its frame: x south, z east)
	auto it = grid.find (CellKey (0, (int)floor (x / BUILT_CELL) + BUILT_OFS, (int)floor (z / BUILT_CELL) + BUILT_OFS));
	if (it == grid.end ()) return;
	for (int i : it->second) {
		const basekit::Rect &r = rects[i];
		double a = r.rotDeg * RAD, c = cos (a), s = sin (a), dx = x - r.x, dz = z - r.z;
		double lx = std::max (fabs (c * dx + s * dz) - r.hx, 0.0), lz = std::max (fabs (c * dz - s * dx) - r.hz, 0.0);
		out[kind[i]] = std::min (out[kind[i]], std::max (std::hypot (lx, lz) - lawn[i], 0.0));
	}
}

std::shared_ptr<const GroundScatter::Built> GroundScatter::MakeBuilt (const BaseText &b)
{
	auto B = std::make_shared<Built> ();
	B->base = b.base;
	const double lng = b.lng, lat = b.lat;
	B->dir = Dir (lat, lng);
	B->east = Vector (-sin (lng), 0, cos (lng));
	B->north = Vector (-sin (lat) * cos (lng), cos (lat), -sin (lat) * sin (lng));
	basetext::Doc d;
	if (!basetext::Parse (b.text, d)) return B;
	const basekit::Catalogue &kit = g_pOrbiter->Kit ();
	auto add = [&](const basekit::Rect &r, BuiltKind k) { B->rects.push_back (r), B->kind.push_back ((uint8_t)k), B->lawn.push_back (0.0f); };
	auto addLawn = [&](const basekit::Rect &r, double width, BuiltKind k = BUILT_LAWN) { add (r, k), B->lawn.back () = (float)width; };
	std::vector<int> owner;
	std::vector<basekit::Rect> fp = basekit::Footprints (d, kit, &owner);
	for (size_t i = 0; i < fp.size (); i++) {
		const basetext::Object &o = d.objects[owner[i]];
		std::string key = basekit::Lower (o.keyword);
		if (key.compare (0, 6, "hangar") == 0) addLawn (fp[i], HANGAR_LAWN);
		for (const std::string &l : o.lines) { // (LAWN radius, SCRUB radius [m]: about the object's place)
			std::istringstream ss (l);
			std::string w;
			double v, px, pz, prot;
			if (!(ss >> w >> v) || v <= 0.0) continue;
			w = basekit::Lower (w);
			if ((w == "lawn" || w == "scrub") && basetext::Place (o, px, pz, prot)) addLawn ({ px, pz, 0.0, 0.0, 0.0 }, v, w == "lawn" ? BUILT_LAWN : BUILT_SCRUB);
		}
		if (key == "runway") {
			for (const std::string &l : o.lines) { // (the paved overruns)
				std::istringstream ss (l);
				std::string w;
				double v;
				if ((ss >> w >> v) && basekit::Lower (w) == "overrun") fp[i].hx += v;
			}
			add (fp[i], BUILT_RUNWAY);
			continue;
		}
		if (key != "mesh") { add (fp[i], key.compare (0, 4, "lpad") == 0 ? BUILT_PAD : BUILT_OBJECT); continue; }
		// a mesh: the ground its triangles stand on or lie over (within 5 m of
		// its foot), in cells of 4 m or an 80th of its size, runs of them as one
		// rectangle. A box would clear what a road or a yard goes around
		std::string file;
		double sx = 1.0, sz = 1.0, sy = 1.0, x, z, rot;
		for (const std::string &l : o.lines) {
			std::istringstream ss (l);
			std::string w;
			if (!(ss >> w)) continue;
			w = basekit::Lower (w);
			if (w == "file") ss >> file;
			else if (w == "scale" && ss >> sx) { sy = sz = sx; if (ss >> sy) { if (!(ss >> sz)) sz = sx; } }
		}
		Mesh mesh, *m = file.empty () || !basetext::Place (o, x, z, rot) || !ReadMeshGeometry (file.c_str (), mesh) ? nullptr : &mesh;
		double x0 = 1e30, x1 = -1e30, z0 = 1e30, z1 = -1e30, y0 = 1e30;
		for (DWORD g = 0; m && g < m->nGroup (); g++) {
			const GroupSpec *gs = m->GetGroup (g);
			for (DWORD v = 0; v < gs->nVtx; v++) {
				x0 = std::min (x0, gs->Vtx[v].x * sx), x1 = std::max (x1, gs->Vtx[v].x * sx);
				z0 = std::min (z0, gs->Vtx[v].z * sz), z1 = std::max (z1, gs->Vtx[v].z * sz);
				y0 = std::min (y0, gs->Vtx[v].y * sy);
			}
		}
		if (x1 < x0 || z1 < z0) { add (fp[i], BUILT_OBJECT); continue; }
		y0 = std::max (y0, 0.0);
		double c = std::max ({ 4.0, (x1 - x0) / 80.0, (z1 - z0) / 80.0 });
		int nx = (int)((x1 - x0) / c) + 1, nz = (int)((z1 - z0) / c) + 1;
		std::vector<uint8_t> on ((size_t)nx * nz, 0);
		for (DWORD g = 0; g < m->nGroup (); g++) {
			const GroupSpec *gs = m->GetGroup (g);
			for (DWORD t = 0; t + 2 < gs->nIdx; t += 3) {
				double px[3], pz[3], lo = 1e30;
				for (int k = 0; k < 3; k++) {
					const NTVERTEX &v = gs->Vtx[gs->Idx[t + k]];
					px[k] = (v.x * sx - x0) / c, pz[k] = (v.z * sz - z0) / c, lo = std::min (lo, v.y * sy);
				}
				if (lo > y0 + 5.0) continue;
				// (the cells its outline and inside touch: points over it no farther apart than half a cell)
				double e = std::max ({ std::hypot (px[1] - px[0], pz[1] - pz[0]), std::hypot (px[2] - px[0], pz[2] - pz[0]), std::hypot (px[2] - px[1], pz[2] - pz[1]) });
				int n = std::clamp ((int)ceil (2.0 * e), 1, 200);
				for (int a = 0; a <= n; a++) for (int q = 0; a + q <= n; q++) {
					double u = (double)a / n, w = (double)q / n;
					int ix = std::clamp ((int)(px[0] + u * (px[1] - px[0]) + w * (px[2] - px[0])), 0, nx - 1);
					int iz = std::clamp ((int)(pz[0] + u * (pz[1] - pz[0]) + w * (pz[2] - pz[0])), 0, nz - 1);
					on[(size_t)iz * nx + ix] = 1;
				}
			}
		}
		double ar = rot * RAD, ca = cos (ar), sa = sin (ar);
		for (int iz = 0; iz < nz; iz++)
			for (int ix = 0; ix < nx; ix++) {
				if (!on[(size_t)iz * nx + ix]) continue;
				int e = ix, h = iz + 1;
				while (e + 1 < nx && on[(size_t)iz * nx + e + 1]) e++;
				for (; h < nz; h++) { // (the rows under it with the same run)
					bool all = true;
					for (int k = ix; k <= e && all; k++) all = on[(size_t)h * nx + k] == 1;
					if (!all) break;
				}
				for (int j = iz; j < h; j++) for (int k = ix; k <= e; k++) on[(size_t)j * nx + k] = 2;
				double cx = x0 + 0.5 * (ix + e + 1) * c, cz = z0 + 0.5 * (iz + h) * c;
				add ({ x + ca * cx - sa * cz, z + sa * cx + ca * cz, 0.5 * (e + 1 - ix) * c, 0.5 * (h - iz) * c, rot }, BUILT_OBJECT);
				ix = e;
			}
	}
	B->radius = 0.0;
	for (size_t i = 0; i < B->rects.size (); i++) {
		const basekit::Rect &r = B->rects[i];
		B->radius = std::max (B->radius, std::hypot (r.x, r.z) + std::hypot (r.hx, r.hz) + BUILT_REACH + B->lawn[i]);
		// (the grid's cells within reach: those along its length, a runway's not its whole box)
		double a = r.rotDeg * RAD, ca = cos (a), sa = sin (a), half = 0.5 * BUILT_CELL * sqrt (2.0), about = BUILT_REACH + B->lawn[i], reach = about + half;
		double ex = fabs (ca) * r.hx + fabs (sa) * r.hz + about, ez = fabs (sa) * r.hx + fabs (ca) * r.hz + about;
		for (int gx = (int)floor ((r.x - ex) / BUILT_CELL); gx <= (int)floor ((r.x + ex) / BUILT_CELL); gx++)
			for (int gz = (int)floor ((r.z - ez) / BUILT_CELL); gz <= (int)floor ((r.z + ez) / BUILT_CELL); gz++) {
				double dx = (gx + 0.5) * BUILT_CELL - r.x, dz = (gz + 0.5) * BUILT_CELL - r.z;
				double lx = std::max (fabs (ca * dx + sa * dz) - r.hx, 0.0), lz = std::max (fabs (ca * dz - sa * dx) - r.hz, 0.0);
				if (std::hypot (lx, lz) < reach) B->grid[CellKey (0, gx + BUILT_OFS, gz + BUILT_OFS)].push_back ((int)i);
			}
	}
	return B;
}

// (the clearings of the bases from Config/: made on first use and when a base changes)
void GroundScatter::InitClearings ()
{
	if (builtGeneration != planet->BaseGeneration ()) {
		std::vector<std::shared_ptr<const Built>> old;
		if (basesDone) old = std::move (built); // (made ahead for bases since edited: again, a new one may have an old one's address)
		built.clear ();
		builtGeneration = planet->BaseGeneration ();
		for (const BaseText &b : StockBases (planet)) {
			std::shared_ptr<const Built> B;
			for (auto &o : old) if (o->base == b.base) B = o;
			built.push_back (B ? B : MakeBuilt (b));
		}
	}
	if (!basesDone) { // (vessels placed on the ground: Planet::ClearScatter)
		for (auto &c : planet->ScatterClearings ()) clear.push_back ({ c.first.unit (), c.second, c.second * 1.2 });
		basesDone = true;
	}
}

double GroundScatter::Clearance (const Layer &L, const Vector &dir, double *grass) const
{
	double f = 1.0;
	if (grass) *grass = 1.0;
	if (L.kind != GRASS) // (ships stand in the grass)
		for (const Clearing &c : clear) {
			double d = (dir - c.dir).length() * R;
			if (d < c.r1) f = std::min (f, SmoothStep (c.r0, c.r1, d));
		}
	// grass grows to the edge of what is built, mown along runways and pads;
	// shrubs and trees keep the strips beside them clear, boulders all of a base's ground
	struct Keep { double r0, r1; };
	static const Keep KEEP[4][BUILT_KINDS] = { // objects, pads, runways, lawns, scrub [m]: none within r0, all from r1
		{ { 2, 8 }, { 25, 60 }, { 30, 70 }, { 0, 20 }, { -2, -1 } },       // rocks
		{ { 0.7, 1.5 }, { 0.9, 2 }, { 0.9, 2 }, { -2, -1 }, { -2, -1 } },  // grass
		{ { 3, 10 }, { 40, 90 }, { 70, 130 }, { 0, 30 }, { -2, -1 } },     // shrubs
		{ { 10, 25 }, { 60, 120 }, { 110, 180 }, { 5, 50 }, { 0, 100 } }   // trees
	};
	for (const auto &b : built) {
		double d[BUILT_KINDS];
		if ((dir - b->dir).length () * R > b->radius) continue;
		b->Distance (dir, R, d);
		if (L.kind == ROCK && L.collide && *std::min_element (d, d + BUILT_SCRUB) < BUILT_REACH) return 0.0;
		for (int k = 0; k < BUILT_KINDS; k++) f = std::min (f, SmoothStep (KEEP[L.kind][k].r0, KEEP[L.kind][k].r1, d[k]));
		if (grass) *grass = std::min (*grass, 0.4 + 0.6 * SmoothStep (60.0, 150.0, std::min ({ d[BUILT_PAD] + 40.0, d[BUILT_RUNWAY], d[BUILT_LAWN] + 50.0 })));
	}
	// [basebuilder] the ground text-made bases' pieces clear
	return f * SmoothStep (CLEAR_MARGIN, CLEAR_MARGIN + CLEAR_FADE, L.kind == GRASS ? planet->Clearing ().Distance (dir) : planet->Clearing ().Cleared (dir));
}

void GroundScatter::Invalidate (const Vector &p, double radius)
{
	if (!active) return;
	std::vector<uint64_t> keys; // (the cells within radius: an object belongs to the cell it stands in)
	std::vector<std::pair<int,int>> rc;
	for (int l = 0; l < (int)layers.size (); l++) {
		CellsNear (l, p, radius, rc);
		for (auto &c : rc) keys.push_back (CellKey (l, c.first, c.second));
	}
	std::unique_lock<std::shared_mutex> lk (makeMtx); // (cells being made ahead: done first)
	if (basesDone && builtGeneration != planet->BaseGeneration ()) InitClearings ();
	{
		std::lock_guard<std::mutex> pk (prefMtx);
		for (uint64_t k : keys) prefetched.erase (k);
	}
	for (uint64_t k : keys) cells.erase (k);
	generation++;
	history.push_back ({ generation, p, radius });
	if (history.size () > CHANGE_HISTORY) history.pop_front ();
}

bool GroundScatter::Changes (unsigned since, std::vector<Change> &out) const
{
	out.clear ();
	if (since >= generation) return true;
	if (history.empty () || history.front ().gen > since + 1) return false;
	for (const Change &c : history) if (c.gen > since) out.push_back (c);
	return true;
}

void GroundScatter::Clear (const Vector &p, double radius)
{
	if (!active) return;
	std::unique_lock<std::shared_mutex> lk (makeMtx); // (cells being made ahead: done first, then dropped)
	{
		std::lock_guard<std::mutex> pk (prefMtx);
		prefetched.clear();
	}
	if (basesDone) clear.push_back ({ p.unit(), radius, radius * 1.2 }); // (else: with the bases, from the planet's list)
	lk.unlock ();
	Invalidate (p, radius * 1.2);
}

double GroundScatter::CoverFactor (const Layer &L, const Vector &c, double water, bool have) const
{
	if (L.cover == Layer::NONE || L.cover == Layer::SLOPE) return 1.0;
	if (!have) return L.cover == Layer::BARE ? 1.0 : 0.0; // (no surface tiles: no vegetation)
	if (water > 0.5) return 0.0;
	double sum = c.x + c.y + c.z + 1e-3;
	double lum = sum / 3.0;
	double green = c.y / sum;                         // greenness (1/3: grey)
	double sat = (std::max ({ c.x, c.y, c.z }) - std::min ({ c.x, c.y, c.z })) / (std::max ({ c.x, c.y, c.z }) + 1e-3);
	double snow = SmoothStep (0.55, 0.7, lum) * SmoothStep (0.25, 0.1, sat);
	double veg = SmoothStep (0.345, 0.385, green);     // green ground
	switch (L.cover) {
	case Layer::FOREST: // dark green
		return veg * SmoothStep (0.36, 0.2, lum) * (1.0 - snow);
	case Layer::BUSH:   // green, or dry scrub (light brown)
		return std::max (veg * SmoothStep (0.5, 0.25, lum), 0.35 * SmoothStep (0.2, 0.3, lum) * SmoothStep (0.6, 0.45, lum) * SmoothStep (0.15, 0.3, sat)) * (1.0 - snow);
	case Layer::MEADOW: // green, lighter
		return veg * SmoothStep (0.55, 0.3, lum) * (1.0 - snow);
	case Layer::ARID:   // dry ground: tan to reddish, not green, not bright dunes or salt
		return (1.0 - veg) * SmoothStep (0.15, 0.25, lum) * SmoothStep (0.62, 0.48, lum) * SmoothStep (0.1, 0.2, sat)
			* (c.x > c.z ? 1.0 : 0.3) * (1.0 - snow);
	default:            // bare: not green, not snow
		return (1.0 - veg) * (1.0 - 0.8 * snow);
	}
}

void GroundScatter::PrepareThreads () const
{
	if (threadsReady) return;
	auto *self = const_cast<GroundScatter*> (this);
	std::unique_lock<std::shared_mutex> lk (makeMtx);
	// site materials (F3): rocks follow the mask on procedural worlds, up to krMax times the climate's
	// density; the bound of the early tests grows with it (the cap of the slope factor, coverMax, does not)
	if (proc && !siteChecked) {
		self->siteChecked = true;
		ElevationManager *em = planet->ElevMgr();
		const TerrainDetail *d = em ? em->Detail () : nullptr;
		if (d && d->Prm().site.on) self->site = d, self->krMax = d->SiteKrMax ();
	}
	self->InitClearings ();
	if (ElevationManager *em = planet->ElevMgr()) em->Detail (); // (made on first use)
	threadsReady = true;
}

void GroundScatter::Make (int layer, int row, int col, CellData &cd)
{
	PrepareThreads ();
	std::vector<double> occ;
	{
		std::shared_lock<std::shared_mutex> lk (makeMtx);
		MakeObjects (layer, row, col, cd.inst, occ, etile.get());
	}
	Finish (cd.inst, occ);
}

void GroundScatter::Finish (std::vector<Instance> &inst, const std::vector<double> &occ) const
{
	// (cities: none in buildings or on streets)
	if (std::none_of (occ.begin(), occ.end(), [](double o) { return o >= 0.0; })) return;
	cities::CityMap *cm = planet->Cities ();
	struct Seg { Vector a, d; double len, half; };
	std::vector<Seg> st;
	if (cm) { // (the streets that pass the objects)
		Vector mid;
		for (const Instance &in : inst) mid += in.pos;
		mid /= (double)inst.size ();
		double rad = 0.0;
		for (const Instance &in : inst) rad = std::max (rad, (in.pos - mid).length ());
		std::vector<std::pair<int,int>> cl;
		cm->CellsNear (mid, rad + 200.0, cl);
		for (auto &rc : cl)
			for (const cities::Street &s : cm->Streets (rc.first, rc.second)) {
				Seg g{ s.a, s.b - s.a, 0.0, 0.5 * s.width };
				g.len = g.d.length ();
				if (g.len <= 0.0) continue;
				g.d /= g.len;
				Vector r (mid - g.a);
				if ((r - g.d * std::clamp (dotp (r, g.d), 0.0, g.len)).length () < rad + g.half + 20.0) st.push_back (g); // (20: heights apart)
			}
	}
	auto street = [&](const Vector &p) {
		Vector U (p.unit ());
		for (const Seg &g : st) {
			Vector r (p - g.a);
			r -= g.d * std::clamp (dotp (r, g.d), 0.0, g.len);
			r -= U * dotp (r, U);
			if (r.length () < g.half + 0.4) return true;
		}
		return false;
	};
	size_t k = 0;
	for (size_t i = 0; i < inst.size(); i++) {
		if (occ[i] >= 0.0 && cm && (street (inst[i].pos) || cm->Occupied (inst[i].pos, occ[i]))) continue;
		inst[k++] = inst[i];
	}
	inst.resize (k);
}

void GroundScatter::Prefetch (int layer, int row, int col)
{
	if (!active || layer < 0 || layer >= (int)layers.size() || !threadsReady) return;
	uint64_t key = CellKey (layer, row, col);
	{
		std::lock_guard<std::mutex> pk (prefMtx);
		if (prefetched.count (key)) return;
	}
	// (the thread's elevation tiles, per planet's scatter)
	struct Tiles { uint64_t owner = 0; std::unique_ptr<std::vector<ElevationTile>> t; };
	thread_local Tiles tiles[2];
	thread_local unsigned next = 0;
	Tiles *tl = nullptr;
	for (Tiles &t : tiles) if (t.owner == serial) tl = &t;
	if (!tl) {
		tl = &tiles[next++ & 1];
		tl->owner = serial;
		tl->t = std::make_unique<std::vector<ElevationTile>> (16);
	}
	Prefetched pf;
	if (cities::CityMap *cm = planet->Cities ()) {
		const Layer &L = layers[layer];
		const double la = -Pi05 + (row + 0.5) * Pi / Rows (L), lo = -Pi + (col + 0.5) * Pi2 / Cols (L, row);
		cm->ReadFor (Dir (la, lo), 3e3);
	}
	std::shared_lock<std::shared_mutex> lk (makeMtx);
	MakeObjects (layer, row, col, pf.inst, pf.occ, tl->t.get());
	Vector mid;
	double rad = -1.0;
	if (std::any_of (pf.occ.begin(), pf.occ.end(), [](double o) { return o >= 0.0; })) {
		for (const Instance &in : pf.inst) mid += in.pos;
		mid /= (double)pf.inst.size ();
		for (const Instance &in : pf.inst) rad = std::max (rad, (in.pos - mid).length ());
	}
	{
		std::lock_guard<std::mutex> pk (prefMtx);
		if (prefetched.size() >= PREFETCH_MAX) prefetched.clear();
		prefetched[key] = std::move (pf);
	}
	lk.unlock ();
	// (the buildings and streets Finish asks for: a dense city's cell took it 60 ms)
	if (rad >= 0.0)
		if (cities::CityMap *cm = planet->Cities ()) cm->PrefetchNear (mid, rad + 200.0);
	std::lock_guard<std::mutex> pk (prefMtx);
	auto it = prefetched.find (key);
	if (it != prefetched.end ()) it->second.city = true;
}

void GroundScatter::MakeObjects (int layer, int row, int col, std::vector<Instance> &inst, std::vector<double> &occ,
	std::vector<ElevationTile> *etile)
{
	const Layer &L = layers[layer];
	inst.clear(), occ.clear();
	if (L.assets.empty()) return;
	ElevationManager *emgr = planet->ElevMgr();
	int nr = Rows (L), nc = Cols (L, row);
	double dth = Pi / nr, dph = Pi2 / nc;
	double lat0 = -Pi05 + row * dth, lng0 = -Pi + col * dph;
	double clat = cos (lat0 + 0.5 * dth);
	double wm = R * clat * dph, hm = R * dth;
	int nx = std::max (1, (int)lround (wm / L.spacing)), ny = std::max (1, (int)lround (hm / L.spacing));
	double area = wm * hm / ((double)nx * ny);
	double coverMax = L.cover == Layer::SLOPE ? 3.0 : L.cover == Layer::BARE ? 2.0 : 1.0;
	// (site materials: PrepareThreads)
	const bool siteRocks = site && L.kind == ROCK;
	const double rkMax = siteRocks ? krMax : 1.0;
	double pmax = L.density * area * coverMax * rkMax;
	uint64_t cs = Hash (Hash (seed, (uint64_t)layer), CellKey (layer, row, col));
	double wsum = 0.0;
	for (double w : L.weight) wsum += w;

	// the climate of a procedural world (ProcTerrain::GroundAt), at the cell's
	// centre, made when a candidate first needs it
	using Clock = std::chrono::steady_clock;
	Clock::time_point t0;
	if (proc) t0 = Clock::now();
	const bool tidal = planet->TidallyLocked ();
	const bool ocean = proc && proc->Prm().cls == ProcTerrain::OCEAN;
	const bool iceSea = proc && proc->Prm().cls == ProcTerrain::ICE && proc->Prm().openWater > 0.0;
	const double tx = proc ? proc->TexelAngle () : 0.0;
	ProcTerrain::Ground gc;
	bool haveGc = false, nearEdge = false;
	auto climate = [&](const Vector &d) {
		auto t1 = Clock::now();
		ProcTerrain::Ground g = proc->GroundAt (d.x, d.y, d.z, tidal);
		std::lock_guard<std::mutex> sk (statMtx);
		statClimate += std::chrono::duration<double> (Clock::now() - t1).count();
		statEvals++;
		return g;
	};
	auto procFactor = [&](const Vector &d) {
		if (!haveGc) {
			gc = climate (Dir (lat0 + 0.5 * dth, lng0 + 0.5 * dph));
			haveGc = true;
			nearEdge = (ocean && fabs (gc.seabed) < PROC_COAST_RECHECK) || (iceSea && fabs (gc.edge) < PROC_EDGE_RECHECK * tx);
		}
		const ProcTerrain::Ground g = nearEdge ? climate (d) : gc;
		double solid = ocean ? SmoothStep (PROC_SOLID_LO, PROC_SOLID_HI, g.seabed)
			: iceSea ? SmoothStep (PROC_ICE_LO * tx, PROC_ICE_HI * tx, g.edge) : 1.0;
		return solid * (1.0 - PROC_SNOW_CUT * g.snow) * (ocean ? PROC_COAST_MIN + (1.0 - PROC_COAST_MIN) * (1.0 - g.coast) : 1.0);
	};

	// (the texture read finer for what is seen from near: grass keeps off
	// roads and yards as the picture has them)
	const int coverLevel = COVER_LEVEL + (L.range <= 100.0 ? 3 : L.range <= 500.0 ? 2 : 1);
	const double rain = strcmp (planet->Name(), "Earth") ? 0.0 : SmoothStep (12.0, 7.0, fabs (lat0 + 0.5 * dth) * DEG);
	cities::CityMap *cmap = L.kind == TREE ? planet->Cities () : nullptr;
	auto place = [&](int j, int i, const cities::Prop *tree) { // (tree: one of a city's map, where it says)
			Rnd rnd (Hash (cs, (uint64_t)(j * nx + i)));
			double u = rnd ();
			if (tree) u = 0.0;
			if (u >= pmax) return;
			double lat = lat0 + (j + 0.1 + 0.8 * rnd ()) / ny * dth;
			double lng = lng0 + (i + 0.1 + 0.8 * rnd ()) / nx * dph;
			if (tree) lat = asin (std::clamp (tree->pos.y, -1.0, 1.0)), lng = atan2 (tree->pos.z, tree->pos.x);
			Vector dir (Dir (lat, lng));
			double mown = 1.0;
			double p = L.density * area * Clearance (L, dir, L.kind == GRASS ? &mown : nullptr);
			if (u >= p * coverMax * rkMax) return;

			// the climate of a procedural world: none on water, ice floes and slush, fewer on snow
			if (proc) {
				p *= procFactor (dir);
				if (siteRocks) { // (rocks: and by the site materials)
					auto t2 = Clock::now();
					double sw[3];
					site->SiteWeights (dir, sw);
					p *= site->SiteRocks (sw);
					std::lock_guard<std::mutex> sk (statMtx);
					statSite += std::chrono::duration<double> (Clock::now() - t2).count();
				}
				if (u >= p * coverMax) return;
			}

			// ground cover
			Vector rgb;
			double water = 0.0;
			bool have = false;
			if (cover && L.cover != Layer::NONE && L.cover != Layer::SLOPE)
				have = cover->Sample (lat, lng, rgb, water, coverLevel);
			double cf = tree ? 1.0 : CoverFactor (L, rgb, water, have);
			if (rain > 0.0 && L.cover == Layer::FOREST && have) { // (rain forest: green of any shade)
				double sum = rgb.x + rgb.y + rgb.z + 1e-3;
				if (water < 0.5) cf = std::max (cf, rain * SmoothStep (0.345, 0.375, rgb.y / sum) * SmoothStep (0.55, 0.42, sum / 3.0));
				if (L.kind == TREE) cf *= 1.0 - 0.5 * rain; // (their crowns twice as wide)
			}
			// (under trees: less grass, none in the rain forest, and in their shade)
			double shade = 0.0;
			if (L.kind == GRASS && have && cover) {
				double sum = rgb.x + rgb.y + rgb.z + 1e-3, g = rgb.y / sum, open = SmoothStep (0.4, 1.0, mown);
				double wood = open * SmoothStep (0.345, 0.385, g) * SmoothStep (0.36, 0.2, sum / 3.0);
				double wet = open * rain * SmoothStep (0.345, 0.375, g) * SmoothStep (0.55, 0.42, sum / 3.0);
				cf *= (1.0 - 0.5 * wood) * (1.0 - wet);
				shade = std::max (wood, wet);
			}
			p *= cf;
			if (u >= p * coverMax) return;

			// cities: fewer plants on built-up ground; none in buildings
			double urban = 0.0;
			cities::CityMap *cm = planet->Cities ();
			uint8_t land;
			const bool mapped = cm && !tree && cm->Mapped (dir, &land);
			if (mapped) { // (a city's map: its trees are placed one by one; the others on its green)
				if (L.kind == TREE) return;
				p *= land == cities::L_WOOD || land == cities::L_FARM ? 1.0 : L.kind != ROCK && (land == cities::L_PARK || land == cities::L_GRASS) ? 0.2 : 0.0; // (elsewhere mown or paved)
				urban = 1.0;
				if (u >= p * coverMax) return;
			} else if (cm && !tree && (L.kind != ROCK || L.collide)) {
				urban = cm->Urban (dir);
				if (L.kind == GRASS) p *= 1.0 - SmoothStep (0.4, 0.9, urban); // (lawns, not between towers)
				else if (L.kind != ROCK) p *= 1.0 - 0.75 * urban;
				if (u >= p * coverMax) return;
			}

			// the ground: slope
			Vector nh (0, 1, 0);
			double elev = emgr ? emgr->Elevation (lat, lng, 0, etile, &nh) : 0.0;
			double slope = 1.0 - std::clamp (nh.y, 0.0, 1.0); // (0: flat; 0.3: 45 deg)
			double alat = fabs (lat) * DEG;
			if (L.kind == TREE && cover && !proc) { // (the tree line)
				double line = std::max (4000.0 - 70.0 * std::max (alat - 20.0, 0.0), 300.0);
				p *= SmoothStep (line + 150.0, line - 150.0, elev);
				if (u >= p * coverMax) return;
			}

			// the asset (plants: by latitude, longitude and elevation)
			double pick = rnd () * wsum, wlat = 0.0;
			int asset = -1;
			std::vector<double> w (L.weight);
			for (size_t k = 0; k < w.size(); k++) {
				const Asset &a = assets[L.assets[k]];
				if (tree && a.kind == TREE && (a.name == "spruce" || a.name == "fir" || (a.name == "pine" && alat > 40.0))) w[k] *= 0.06; // (towns plant broad leaves)
				if (a.kind != ROCK) {
					w[k] *= SmoothStep (a.lat0 - a.edge, a.lat0, alat) * SmoothStep (a.lat1 + a.edge, a.lat1, alat)
						* SmoothStep (a.elev0 - 150.0, a.elev0, elev) * SmoothStep (a.elev1 + 150.0, a.elev1, elev);
					if (a.lng0 > -180.0 || a.lng1 < 180.0) { // (distance outside the longitude range [deg])
						double x = lng * DEG, out = 0.0;
						bool wraps = a.lng0 > a.lng1;
						bool in = wraps ? (x >= a.lng0 || x <= a.lng1) : (x >= a.lng0 && x <= a.lng1);
						if (!in) {
							auto dl = [](double p, double q) { double d = fabs (p - q); return std::min (d, 360.0 - d); };
							out = std::min (dl (x, a.lng0), dl (x, a.lng1));
						}
						w[k] *= SmoothStep (a.edge, 0.0, out);
					}
				}
				wlat += w[k];
			}
			if (wlat <= 0.0) return;
			if (L.kind != ROCK) p *= std::min (wlat, 1.0); // (one kind that grows there: as dense as a mixture)
			pick *= wlat / wsum;
			for (size_t k = 0; k < w.size(); k++) {
				if (pick < w[k]) { asset = L.assets[k]; break; }
				pick -= w[k];
			}
			if (asset < 0) asset = L.assets.back();
			if (u >= p * coverMax) return;

			// (slopes)
			if (L.cover == Layer::SLOPE || L.cover == Layer::BARE)
				p *= std::min (coverMax, 0.4 + 6.0 * slope);
			else
				p *= SmoothStep (0.3, 0.12, slope);  // (vegetation: none on steep slopes)
			if (u >= p) return;
			// no boulders on dry lakes and salt flats (the terrain detail's playa rule: the
			// fine sediment of a basin floor; rocks only roll onto its rim)
			if (L.kind == ROCK && emgr) {
				const TerrainDetail *det = emgr->Detail ();
				if (det && det->Prm().playa > 0.0) {
					p *= 1.0 - SmoothStep (0.1, 0.4, det->Playa (lat, lng, elev, 0.0));
					if (u >= p) return;
				}
			}

			// the object's frame: up along the vertical, rocks tilted
			// towards the terrain normal; turned about it at random
			double slng = sin (lng), clng = cos (lng), slat = sin (lat), cla = cos (lat);
			Vector E (-slng, 0, clng), U (dir), N (-slat * clng, cla, -slat * slng);
			Vector nt (E * nh.x + U * nh.y + N * nh.z);
			double ta = rnd () * Pi2, tilt = (L.kind == ROCK ? 0.15 : L.kind == GRASS ? 0.0 : 0.03) * rnd ();
			Vector up (L.kind == ROCK ? (U * 0.3 + nt * 0.7).unit() : L.kind == GRASS ? nt.unit() : U); // (grass: patches on the slope)
			up = (up + (E * cos (ta) + N * sin (ta)) * tilt).unit();
			Vector x ((E - up * dotp (E, up)).unit());
			Vector z (crossp (x, up));
			double yaw = rnd () * Pi2, cy = cos (yaw), sy = sin (yaw);
			Vector xr (x * cy + z * sy), zr (z * cy - x * sy);
			Instance in;
			in.asset = asset;
			in.rot = Matrix (xr.x, up.x, zr.x, xr.y, up.y, zr.y, xr.z, up.z, zr.z);
			in.scale = exp (log (0.75) + rnd () * (log (1.3) - log (0.75)));
			if (tree) in.scale = std::clamp (tree->h / std::max (1.0, (double)assets[asset].height), 0.35, 1.5);
			if (mown < 1.0) { // (cut short, as wide)
				in.rot.m12 *= mown, in.rot.m22 *= mown, in.rot.m32 *= mown;
			}
			if (have) for (int k = 0; k < 3; k++) in.ground[k] = (float)(rgb.data[k] * (1.0 - 0.3 * shade));
			in.pos = dir * (R + elev);
			// (in built-up ground: none in buildings, Finish)
			inst.push_back (in);
			occ.push_back (urban <= 0.0 ? -1.0 : L.kind == GRASS ? 0.4 : assets[asset].radius * in.scale + 1.0);
		};
	for (int j = 0; j < ny; j++)
		for (int i = 0; i < nx; i++) place (j, i, nullptr);
	if (L.kind == TREE && L.cover == Layer::FOREST && cmap && cmap->Mapped (Dir (lat0 + 0.5 * dth, lng0 + 0.5 * dph))) {
		std::vector<std::pair<int,int>> cl;
		cmap->CellsNear (Dir (lat0 + 0.5 * dth, lng0 + 0.5 * dph) * R, 0.71 * std::max (wm, hm), cl);
		const bool bases = planet->Clearing ().Any ();
		int n = nx * ny;
		for (auto &rc : cl) {
			auto t = cmap->Trees (rc.first, rc.second, etile);
			for (const cities::Prop &q : *t) {
				if (bases && planet->Clearing ().Cleared (q.pos) < CLEAR_MARGIN) continue; // [basebuilder]
				double la = asin (std::clamp (q.pos.y, -1.0, 1.0)), lo = atan2 (q.pos.z, q.pos.x);
				if (la < lat0 || la >= lat0 + dth) continue;
				double x = lo - lng0;
				if (x < 0.0) x += Pi2; else if (x >= Pi2) x -= Pi2;
				if (x < dph) place (0, n + (int)(q.seed % 100000), &q);
			}
		}
	}
	if (proc) {
		std::lock_guard<std::mutex> sk (statMtx);
		statTotal += std::chrono::duration<double> (Clock::now() - t0).count();
		if (++statCells == PROC_STAT_CELLS && !statLogged) {
			statLogged = true;
			LOGOUT ("Ground scatter of %s: %d cells, %.1f us per cell (climate %.1f us, %d evaluations, site %.1f us)",
				planet->Name(), statCells, statTotal / statCells * 1e6, statClimate / statCells * 1e6, statEvals, statSite / statCells * 1e6);
		}
	}
}

void GroundScatter::Trim ()
{
	if (cells.size() <= MAX_CELLS) return;
	std::vector<uint64_t> used;
	for (auto &c : cells) used.push_back (c.second.used);
	std::nth_element (used.begin(), used.begin() + used.size() / 4, used.end());
	uint64_t limit = used[used.size() / 4];
	for (auto it = cells.begin(); it != cells.end(); )
		if (it->second.used <= limit) it = cells.erase (it); else ++it;
}

const std::vector<Instance> &GroundScatter::Cell (int layer, int row, int col)
{
	static const std::vector<Instance> none;
	if (!active || layer < 0 || layer >= (int)layers.size()) return none;
	Trim ();
	uint64_t key = CellKey (layer, row, col);
	auto it = cells.find (key);
	if (it == cells.end()) {
		it = cells.emplace (key, CellData ()).first;
		// (made ahead by Prefetch: taken, the buildings checked here)
		bool ahead = false;
		Prefetched pf;
		{
			std::lock_guard<std::mutex> pk (prefMtx);
			auto pi = prefetched.find (key);
			if (pi != prefetched.end()) pf = std::move (pi->second), prefetched.erase (pi), ahead = true;
		}
		if (ahead) {
			Finish (pf.inst, pf.occ);
			it->second.inst = std::move (pf.inst);
		} else Make (layer, row, col, it->second);
	}
	it->second.used = ++clock;
	return it->second.inst;
}

void GroundScatter::Obstacles (const Vector &p, double radius, std::vector<const Obstacle*> &out, bool wait)
{
	out.clear();
	if (!active) return;
	std::vector<std::pair<int,int>> cl;
	std::vector<std::array<int,3>> missing;
	for (int l = 0; l < (int)layers.size(); l++) {
		const Layer &L = layers[l];
		if (!L.collide) continue;
		double rmax = 0.0;
		for (int a : L.assets) rmax = std::max (rmax, assets[a].Size() * 1.3);
		CellsNear (l, p, radius + rmax, cl);
		for (auto &rc : cl) {
			if (!wait && !cells.count (CellKey (l, rc.first, rc.second))) {
				std::lock_guard<std::mutex> pk (prefMtx);
				auto it = prefetched.find (CellKey (l, rc.first, rc.second));
				if (it == prefetched.end ()) missing.push_back ({ l, rc.first, rc.second });
				if (it == prefetched.end () || !it->second.city) continue;
			}
			Cell (l, rc.first, rc.second);
			CellData &cd = cells[CellKey (l, rc.first, rc.second)];
			if (!cd.obstDone) {
				cd.obstDone = true;
				for (const Instance &in : cd.inst) {
					const Asset &a = assets[in.asset];
					if (a.hasHull) cd.obst.push_back ({ Transform (a.hull, in.rot, in.scale, in.pos), in.asset });
				}
			}
			for (const Obstacle &o : cd.obst)
				if (o.hull.centre.dist (p) < radius + o.hull.radius) out.push_back (&o);
		}
	}
	if (!missing.empty () && (!aheadJob.valid () || aheadJob.wait_for (std::chrono::seconds (0)) == std::future_status::ready)) {
		PrepareThreads ();
		aheadJob = std::async (std::launch::async, [this, missing] { for (auto &m : missing) Prefetch (m[0], m[1], m[2]); });
	}
}

} // namespace scatter
