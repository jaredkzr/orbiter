// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "elevmgr.h"
#include "ProcTerrain.h"
#include "PolarElevation.h"
#include <algorithm>
#include <cmath>
#include "Celbody.h"
#include "Planet.h"
#include "Orbiter.h"
#include "TerrainDetail.h"
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <tuple>
#include <vector>

using std::min;
using std::max;

static int elev_grid = 256;
static int elev_stride = elev_grid+3;
static int MAXLVL_LIMIT = SURF_MAX_PATCHLEVEL2 - 7;

extern Orbiter *g_pOrbiter;
extern TimeData td;
extern char DBG_MSG[256];

namespace {
	// Tiles as loaded (with their modifications; before the graphics
	// client's filter), shared by the managers of a body. Each manager has a
	// tile cache of its own: those made per thread (cities' ground, a
	// client's mesh workers) each read and inflated the same tiles, a cold
	// one 30 ms a block of ground. (Those not there too: the levels tried
	// below the data.)
	struct SharedTile { std::shared_ptr<const std::vector<INT16>> data; uint64_t used = 0; };
	typedef std::tuple<const CelestialBody*, int, int, int> SharedKey;
	struct SharedTiles {
		std::mutex m;
		std::map<SharedKey, SharedTile> tiles;
		uint64_t clock = 0;
	};
	SharedTiles &Shared () { static SharedTiles *s = new SharedTiles; return *s; } // (not destroyed: managers may outlive statics)
	const size_t SHARED_MAX = 256; // (34 MB)
}

#pragma pack(push,1)

struct ELEVFILEHEADER { // file header for patch elevation data file
	char id[4];            // ID string + version ('E','L','E',1)
	int hdrsize;           // header size (100 expected)
	int dtype;             // data format (0=flat, no data block; 8=uint8; -8=int8; 16=uint16; -16=int16)
	int xgrd,ygrd;         // data grid size (259 x 259 expected)
	int xpad,ypad;         // horizontal, vertical padding width (1, 1 expected)
	double scale;          // data scaling factor (1.0 expected)
	double offset;         // data offset (elevation = raw value * scale + offset)
	double latmin, latmax; // latitude range [rad]
	double lngmin, lngmax; // longitude range [rad]
	double emin, emax, emean; // min, max, mean elevation [m]
};

#pragma pack(pop)

namespace {
	// The surface vessels touch: the terrain detail down to wavelengths of
	// about wheel and footpad size (the meshes show the pebbles and smallest
	// craters below it; a wheel rolls over them, a single contact point per
	// wheel would feel each one as a step)
	constexpr double PHYSICS_LMIN = 0.3;

	// Elevation tiles may mark nodes without data with -32768 (Vesta: its
	// unmapped north): filled from their neighbours, pass by pass (the
	// average of the known ones, rounded), the same in graphics clients
	// (PlanetSurface: DecodeElv)
	void FillElevationGaps (INT16 *e, int n)
	{
		const INT16 NODATA = -32768;
		bool any = false;
		for (int i = 0; i < n * n && !any; i++) any = e[i] == NODATA;
		if (!any) return;
		std::vector<INT16> next (e, e + n * n);
		for (int pass = 0; pass < 2 * n; pass++) {
			bool left = false, changed = false;
			for (int y = 0; y < n; y++)
				for (int x = 0; x < n; x++) {
					int i = y * n + x;
					if (e[i] != NODATA) continue;
					long sum = 0;
					int cnt = 0;
					if (x > 0 && e[i - 1] != NODATA) sum += e[i - 1], cnt++;
					if (x < n - 1 && e[i + 1] != NODATA) sum += e[i + 1], cnt++;
					if (y > 0 && e[i - n] != NODATA) sum += e[i - n], cnt++;
					if (y < n - 1 && e[i + n] != NODATA) sum += e[i + n], cnt++;
					if (cnt) next[i] = (INT16)std::floor ((double)sum / cnt + 0.5), changed = true;
					else left = true;
				}
			std::copy (next.begin(), next.end(), e);
			if (!left || !changed) break;
		}
		for (int i = 0; i < n * n; i++) if (e[i] == NODATA) e[i] = 0;
	}
}

ElevationManager::ElevationManager (const CelestialBody *_cbody)
: cbody(_cbody)
{
	areaSets.push_back (std::make_unique<Areas> ()); // [basebuilder] (decks and dry land: none yet)
	areas.store (areaSets.back ().get ());
	mode = g_pOrbiter->Cfg()->CfgVisualPrm.ElevMode;
	tilesource = g_pOrbiter->Cfg()->CfgPRenderPrm.TileLoadFlags;
	maxlvl = MAXLVL_LIMIT;
	elev_res = 1.0;
	if (cbody->Type() == OBJTP_PLANET) {
		maxlvl = min ((DWORD)maxlvl, ((Planet*)cbody)->MaxPatchLevel()-7);
		// -7: -4 for level offset of quadtree root, -3 for great-grandfather elevation access mode
		elev_res = ((Planet*)cbody)->ElevationResolution();
	}
	if (tilesource & 0x0002) {
		char cbuf[256];
		g_pOrbiter->Cfg()->PTexPath (cbuf, cbody->Name());
		treeMgr[0] = ZTreeMgr::CreateFromFile(cbuf, ZTreeMgr::LAYER_ELEV);
		treeMgr[1] = ZTreeMgr::CreateFromFile(cbuf, ZTreeMgr::LAYER_ELEVMOD);
	} else {
		for (int i = 0; i < 2; i++)
			treeMgr[i] = 0;
	}

	// Check if Elev dir exists
	char path[MAX_PATH]; char fname[MAX_PATH];
	sprintf(fname, "%s\\Elev", cbody->Name());
	g_pOrbiter->Cfg()->PTexPath(path, fname);
	auto x = std::filesystem::status(path);
	bDirExists = std::filesystem::is_directory(x);

	hasData = treeMgr[0] || bDirExists;
	// (no data: the procedural relief, if any)
	if (!hasData && cbody->Type() == OBJTP_PLANET) {
		proc = ((const Planet*)cbody)->ProcSurface ();
		if (proc && proc->Prm ().cls == ProcTerrain::GAS) proc = nullptr;
		hasData = proc != nullptr;
	}

	sprintf(fname, "%s\\Elev_mod", cbody->Name());
	g_pOrbiter->Cfg()->PTexPath(path, fname);
	auto y = std::filesystem::status(path);
	bModExists = std::filesystem::is_directory(y);
}

ElevationManager::~ElevationManager ()
{
	{ // (the body's shared tiles: its pointer may be another body's next)
		SharedTiles &sh = Shared ();
		std::lock_guard<std::mutex> lock (sh.m);
		for (auto it = sh.tiles.begin(); it != sh.tiles.end(); )
			if (std::get<0> (it->first) == cbody) it = sh.tiles.erase (it); else ++it;
	}
	if (local_cache) delete local_cache;
	for (int i = 0; i < 2; i++)
		if (treeMgr[i])
			delete treeMgr[i];
}


int ElevationManager::Quadrant(double lat, double lng, int lvl) const
{
	// 0 = North-West, 1 = North-East, 2 = South-West, 3 = South-East corner
	int nlat = 1 << (lvl + 1);
	int nlng = 2 << (lvl + 1);
	int ilat = (int)((Pi05 - lat) / Pi * nlat);
	int ilng = (int)((lng + Pi) / Pi2 * nlng);
	int q = 0;
	if (ilng & 1) q += 1;
	if (ilat & 1) q += 2;
	return q;
}

bool ElevationManager::TileIdx (double lat, double lng, int lvl, int *ilat, int *ilng) const
{
	int nlat = 1 << lvl;
	int nlng = 2 << lvl;

	*ilat = std::clamp ((int)((Pi05-lat)/Pi * nlat), 0, nlat-1); // (the poles and the date line: the last tile)
	*ilng = std::clamp ((int)((lng+Pi)/Pi2 * nlng), 0, nlng-1);
	return true;
}

bool ElevationManager::HasElevationTile(int lvl, int ilat, int ilng) const
{
	if (mode && proc) return lvl >= 4 && lvl <= proc->Prm ().maxLevel;
	if (mode) {
		if (tilesource & 0x0001 && bDirExists) {
			char fname[256], path[256];
			sprintf(fname, "%s\\Elev\\%02d\\%06d\\%06d.elv", cbody->Name(), lvl, ilat, ilng);
			g_pOrbiter->Cfg()->PTexPath(path, fname);
			if (std::filesystem::exists(path)) return true;
		}
		if (treeMgr[0]) {
			if (treeMgr[0]->Idx(lvl, ilat, ilng) != DWORD(-1)) return true;
		}
	}
	return false;
}

INT16 *ElevationManager::LoadSharedTile (int lvl, int ilat, int ilng) const
{
	const size_t ndat = (size_t)elev_stride * elev_stride;
	SharedKey key (cbody, lvl, ilat, ilng);
	SharedTiles &sh = Shared ();
	{
		std::lock_guard<std::mutex> lock (sh.m);
		auto it = sh.tiles.find (key);
		if (it != sh.tiles.end()) {
			it->second.used = ++sh.clock;
			if (!it->second.data) return nullptr;
			INT16 *elev = new INT16[ndat];
			memcpy (elev, it->second.data->data(), ndat * sizeof(INT16));
			return elev;
		}
	}
	// (read outside the lock: two threads at once at worst)
	INT16 *elev = LoadElevationTile (lvl, ilat, ilng, elev_res);
	if (elev) LoadElevationTile_mod (lvl, ilat, ilng, elev_res, elev); // load modifications
	std::shared_ptr<const std::vector<INT16>> data;
	if (elev) data = std::make_shared<const std::vector<INT16>> (elev, elev + ndat);
	std::lock_guard<std::mutex> lock (sh.m);
	if (sh.tiles.size() >= SHARED_MAX) { // (the least recently used)
		auto old = sh.tiles.begin();
		for (auto it = sh.tiles.begin(); it != sh.tiles.end(); ++it)
			if (it->second.used < old->second.used) old = it;
		sh.tiles.erase (old);
	}
	SharedTile &st = sh.tiles[key];
	st.data = std::move (data);
	st.used = ++sh.clock;
	return elev;
}

INT16 *ElevationManager::LoadElevationTile (int lvl, int ilat, int ilng, double tgt_res) const
{
	if (mode && proc) {
		INT16 *elev;
		if (lvl < 4 || lvl > proc->Prm ().maxLevel) return nullptr;
		elev = new INT16[elev_stride*elev_stride];
		proc->Tile (lvl, ilat, ilng, 0, tgt_res, elev);
		oapi::PolarElevationRows (elev, elev_stride, lvl, ilat);
		return elev;
	}
	INT16 *elev = LoadRawElevationTile (lvl, ilat, ilng, tgt_res);
	if (elev) // (towards the poles: the rows averaged, with the tiles east and west)
		oapi::PolarElevationMean<INT16> (elev, elev_stride, lvl, ilat, ilng, [&](int k, INT16 *h) {
			const int nlng = 2 << (lvl - 4);
			INT16 *t = LoadRawElevationTile (lvl, ilat, ((ilng + k) % nlng + nlng) % nlng, tgt_res);
			if (t) memcpy (h, t, (size_t)elev_stride * elev_stride * sizeof(INT16));
			delete []t;
			return t != nullptr;
		});
	return elev;
}

INT16 *ElevationManager::LoadRawElevationTile (int lvl, int ilat, int ilng, double tgt_res) const
{
	INT16 *elev = 0;
	INT16 ofs;

	if (mode) {
		int i;
		const int ndat = elev_stride*elev_stride;
		double scale, offset;
		if (tilesource & 0x0001 && bDirExists) {
			FILE *f;
			char fname[256], path[256];
			sprintf (fname, "%s\\Elev\\%02d\\%06d\\%06d.elv", cbody->Name(), lvl, ilat, ilng);
			g_pOrbiter->Cfg()->PTexPath(path, fname);
			if (f = fopen(path, "rb")) {
				elev = new INT16[ndat];
				ELEVFILEHEADER hdr;
				fread (&hdr, sizeof(ELEVFILEHEADER), 1, f);
				if (hdr.hdrsize != sizeof(ELEVFILEHEADER)) {
					fseek (f, hdr.hdrsize, SEEK_SET);
				}
				scale  = hdr.scale;
				offset = hdr.offset;
				switch (hdr.dtype) {
				case 0: // flat tile, defined by offset
					for (i = 0; i < ndat; i++) elev[i] = 0;
					break;
				case 8: {
					UINT8 *tmp = new UINT8[ndat];
					fread (tmp, sizeof(UINT8), ndat, f);
					for (i = 0; i < ndat; i++)
						elev[i] = (INT16)tmp[i];
					delete []tmp;
					tmp = NULL;
					}
					break;
				case -16:
					fread (elev, sizeof(INT16), ndat, f);
					break;
				}
				fclose(f);
			}
		}
		if (!elev && treeMgr[0]) {
			BYTE *buf;
			DWORD ndata = treeMgr[0]->ReadData(lvl, ilat, ilng, &buf);
			if (ndata) {
				BYTE *p = buf;
				elev = new INT16[ndat];
				ELEVFILEHEADER *phdr = (ELEVFILEHEADER*)p;
				p += phdr->hdrsize;
				scale  = phdr->scale;
				offset = phdr->offset;
				switch (phdr->dtype) {
				case 0: // flat tile, defined by offset
					for (i = 0; i < ndat; i++) elev[i] = 0;
					break;
				case 8:
					for (i = 0; i < ndat; i++)
						elev[i] = (INT16)(*p++);
					break;
				case -16:
					memcpy(elev, p, ndat*sizeof(INT16));
					p += ndat*sizeof(INT16);
					break;
				}
				treeMgr[0]->ReleaseData(buf);
			}
		}
		if (elev) {
			FillElevationGaps (elev, elev_stride);
			if (scale != tgt_res) { // rescale the data
				double rescale = scale/tgt_res;
				for (i = 0; i < ndat; i++)
					elev[i] = (INT16)(elev[i]*rescale);
			}
			if (offset) {
				INT16 sofs = (INT16)(offset/tgt_res);
				for (i = 0; i < ndat; i++)
					elev[i] += sofs;
			}
		}
	}
	return elev;
}

bool ElevationManager::LoadElevationTile_mod (int lvl, int ilat, int ilng, double tgt_res, INT16 *elev) const
{
	if (mode) {
		int i;
		const int ndat = elev_stride*elev_stride;
		double rescale;
		INT16 offset;
		bool do_shift, do_rescale;
		if (tilesource & 0x0001 && bModExists) {
			FILE *f;
			char fname[256], path[256];
			sprintf (fname, "%s\\Elev_mod\\%02d\\%06d\\%06d.elv", cbody->Name(), lvl, ilat, ilng);
			g_pOrbiter->Cfg()->PTexPath(path, fname);
			if (f = fopen(path, "rb")) {
				ELEVFILEHEADER hdr;
				fread (&hdr, sizeof(ELEVFILEHEADER), 1, f);
				if (hdr.hdrsize != sizeof(ELEVFILEHEADER)) {
					fseek (f, hdr.hdrsize, SEEK_SET);
				}
				rescale = (do_rescale = (hdr.scale != tgt_res)) ? hdr.scale/tgt_res : 1.0;
				offset  = (do_shift   = (hdr.offset != 0.0)) ? (INT16)(hdr.offset/tgt_res) : 0;
				switch (hdr.dtype) {
				case 0: // overwrite the entire tile with a flat offset
					for (i = 0; i < ndat; i++) elev[i] = offset;
					break;
				case 8: {
					const UINT8 mask = UCHAR_MAX;
					UINT8 *tmp = new UINT8[ndat];
					fread (tmp, sizeof(UINT8), ndat, f);
					for (i = 0; i < ndat; i++) {
						if (tmp[i] != mask) {
							elev[i] = (INT16)(do_rescale ? (INT16)(tmp[i]*rescale) : (INT16)tmp[i]);
							if (do_shift) elev[i] += offset;
						}
					}
					delete []tmp;
					tmp = NULL;
					}
					break;
				case -16: {
					const INT16 mask = SHRT_MAX;
					INT16 *tmp = new INT16[ndat];
					INT16 ofs = (INT16)hdr.offset;
					fread (tmp, sizeof(INT16), ndat, f);
					for (i = 0; i < ndat; i++) {
						if (tmp[i] != mask) {
							elev[i] = (do_rescale ? (INT16)(tmp[i]*rescale) : tmp[i]);
							if (do_shift) elev[i] += offset;
						}
					}
					delete []tmp;
					tmp = NULL;
					}
					break;
				}
				fclose(f);
				return true;
			}
		}
		if (treeMgr[1]) {
			BYTE *buf;
			DWORD ndata = treeMgr[1]->ReadData(lvl, ilat, ilng, &buf);
			if (ndata) {
				BYTE *p = buf;
				ELEVFILEHEADER *phdr = (ELEVFILEHEADER*)p;
				p += phdr->hdrsize;
				INT16 ofs = (INT16)phdr->offset;
				rescale = (do_rescale = (phdr->scale != tgt_res)) ? phdr->scale/tgt_res : 1.0;
				offset  = (do_shift   = (phdr->offset != 0.0)) ? (INT16)(phdr->offset/tgt_res) : 0;
				switch (phdr->dtype) {
				case 0:
					for (i = 0; i < ndat; i++) elev[i] = offset;
					break;
				case 8: {
					const UINT8 mask = UCHAR_MAX;
					for (i = 0; i < ndat; i++) {
						if (p[i] != mask) {
							elev[i] = (INT16)(do_rescale ? p[i]*rescale : p[i]);
							if (do_shift) elev[i] += offset;
						}
					}
					} break;
				case -16: {
					const INT16 mask = SHRT_MAX;
					INT16 *buf16 = (INT16*)p;
					for (i = 0; i < ndat; i++) {
						if (buf16[i] != mask) {
							elev[i] = (do_rescale ? (INT16)(buf16[i]*rescale) : buf16[i]);
							if (do_shift) elev[i] += offset;
						}
					}
					} break;
				}
				treeMgr[1]->ReleaseData(buf);
				return true;
			}
		}
	}
	return false;
}

// Tile quadrants and mask bits
// +--------+--------+
// |        |        |
// |   NW   |   NE   |
// |  bit 0 |  bit 1 |
// +--------+--------+
// |        |        |
// |   SW   |   SE   |
// |  bit 2 |  bit 3 |
// +--------+--------+
// tile index (ilat=0 and ilng=0) lies in a NW corner
// lat(PI) = North pole, lat(-PI) = South Pole
// lng(-PI) = 180deg West, lng(PI) = 180deg East

double ElevationManager::Elevation (double lat, double lng, int reqlvl, std::vector<ElevationTile> *tilecache, Vector *normal, int *reslvl) const
{
	// (the callers of old: a gas giant off its decks is at its mean radius;
	// NO_GROUND only from ElevationUnder, for the physics)
	double e = ElevationUnder (lat, lng, 1e30, reqlvl, tilecache, normal, reslvl);
	return e <= NO_GROUND ? 0.0 : e;
}

double ElevationManager::ElevationUnder (double lat, double lng, double alt, int reqlvl, std::vector<ElevationTile> *tilecache, Vector *normal, int *reslvl) const
{
	double e = Terrain (lat, lng, reqlvl, tilecache, normal, reslvl);
	const Areas *ar = areas.load (std::memory_order_acquire);
	if (!ar->decks.empty() && !dataOnly) {
		double R = cbody->Size();
		double slat = sin (lat), clat = cos (lat);
		for (const Deck &d : ar->decks) {
			if (d.elev <= e || d.elev > alt + DECK_REACH || fabs (slat - d.slat) > d.r) continue; // (lower than the ground, or over the thing asking, or away from it in latitude alone)
			// (great-circle distance to the deck's centre)
			double c = slat * d.slat + clat * d.clat * cos (lng - d.lng);
			if (c < d.cosr) continue;
			e = d.elev;
			if (normal) *normal = Vector (0, 1, 0);
		}
	}
	if (!ar->strips.empty() && !dataOnly) { // [basebuilder] M9
		const Vector u (cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng));
		for (const Strip &st : ar->strips) {
			if (st.elev <= e || st.elev > alt + DECK_REACH) continue;
			if (!OnStrip (st, u)) continue;
			e = st.elev;
			if (normal) *normal = Vector (0, 1, 0);
		}
	}
	return e;
}

ElevationManager::Areas *ElevationManager::Editable ()
{
	revision++;
	return staging ? staging.get () : const_cast<Areas*> (areas.load (std::memory_order_relaxed));
}

void ElevationManager::AddDeck (double lat, double lng, double radius, double elev, const void *owner)
{
	Deck d;
	d.lng = lng, d.slat = sin (lat), d.clat = cos (lat);
	d.cosr = cos (radius / cbody->Size()), d.r = radius / cbody->Size() + 1e-9;
	d.elev = elev;
	d.owner = owner;
	Editable ()->decks.push_back (d);
}

void ElevationManager::AddStrip (double lat0, double lng0, double lat1, double lng1, double width, double elev, const void *owner)
{
	Strip st;
	st.p0 = Vector (cos (lat0) * cos (lng0), sin (lat0), cos (lat0) * sin (lng0));
	st.p1 = Vector (cos (lat1) * cos (lng1), sin (lat1), cos (lat1) * sin (lng1));
	st.halfw = 0.5 * width / cbody->Size ();
	st.elev = elev;
	st.owner = owner;
	Editable ()->strips.push_back (st);
}

bool ElevationManager::OnStrip (const Strip &st, const Vector &u) const
{
	// (on the unit sphere: within halfw of the chord p0-p1, between its ends - metres apart, the chord is the arc)
	const Vector d = st.p1 - st.p0;
	const double L2 = dotp (d, d);
	if (L2 <= 0.0) return false;
	const double t = dotp (u - st.p0, d) / L2;
	if (t < 0.0 || t > 1.0) return false;
	const Vector q = st.p0 + d * t;
	return (u - q).length () <= st.halfw;
}

void ElevationManager::AddDryLand (double lat, double lng, double radius, const void *owner)
{
	Deck d;
	d.lng = lng, d.slat = sin (lat), d.clat = cos (lat);
	d.cosr = cos (radius / cbody->Size()), d.r = radius / cbody->Size() + 1e-9;
	d.elev = 0.0;
	d.owner = owner;
	Editable ()->dry.push_back (d);
}

void ElevationManager::RemoveOwner (const void *owner)
{
	Areas *a = Editable ();
	auto gone = [owner](const Deck &d) { return d.owner == owner; };
	a->decks.erase (std::remove_if (a->decks.begin (), a->decks.end (), gone), a->decks.end ());
	a->strips.erase (std::remove_if (a->strips.begin (), a->strips.end (), [owner](const Strip &st) { return st.owner == owner; }), a->strips.end ());
	a->dry.erase (std::remove_if (a->dry.begin (), a->dry.end (), gone), a->dry.end ());
}

void ElevationManager::RebuildBase (const Base *old, const Base *nw)
{
	if (detailInit && detail) detail->RebuildBase (old, nw);
	revision++;
}

void ElevationManager::BeginAreaEdit ()
{
	if (!staging) staging = std::make_unique<Areas> (*areas.load (std::memory_order_relaxed));
}

void ElevationManager::EndAreaEdit ()
{
	if (!staging) return;
	areas.store (staging.get (), std::memory_order_release);
	revision++;
	areaSets.push_back (std::move (staging));
}

bool ElevationManager::DryLand (double lat, double lng) const
{
	const Areas *ar = areas.load (std::memory_order_acquire);
	if (ar->dry.empty()) return false;
	const double slat = sin (lat), clat = cos (lat);
	for (const Deck &d : ar->dry)
		if (fabs (slat - d.slat) <= d.r && slat * d.slat + clat * d.clat * cos (lng - d.lng) >= d.cosr) return true;   // (within its great-circle radius)
	return false;
}

double ElevationManager::DeckElevation (double lat, double lng) const
{
	double e = -1e10;
	const Areas *ar = areas.load (std::memory_order_acquire);
	if (ar->decks.empty() || dataOnly) return e;
	double slat = sin (lat), clat = cos (lat);
	for (const Deck &d : ar->decks) {
		if (fabs (slat - d.slat) > d.r) continue;
		double c = slat * d.slat + clat * d.clat * cos (lng - d.lng);
		if (c >= d.cosr) e = std::max (e, d.elev);
	}
	if (!ar->strips.empty ()) { // [basebuilder] M9
		const Vector u (clat * cos (lng), slat, clat * sin (lng));
		for (const Strip &st : ar->strips) if (OnStrip (st, u)) e = std::max (e, st.elev);
	}
	return e;
}

double ElevationManager::Terrain (double lat, double lng, int reqlvl, std::vector<ElevationTile> *tilecache, Vector *normal, int *reslvl) const
{
	double e = 0.0, dh = 0.0;
	if (reslvl) *reslvl = 0;
	if (deckOnly) { // [basebuilder] M7 (a gas giant: ground only on its decks)
		if (normal) *normal = Vector (0, 1, 0);
		return NO_GROUND;
	}
	reqlvl = (reqlvl ? min (max(0,reqlvl-7), maxlvl) : maxlvl);
	// (any longitude, wrapped; latitudes beyond the poles held there: the
	// tile and its samples must contain the point; callers sampling about a
	// point, e.g. across the date line, pass these)
	if (!std::isfinite (lat) || !std::isfinite (lng)) return 0.0;
	if (lng < -Pi || lng >= Pi) lng -= Pi2 * floor ((lng + Pi) / Pi2);
	lat = std::clamp (lat, -Pi05, Pi05);

	if (!hasData) { // (no elevation data: flat, with the procedural detail)
		if (normal) *normal = Vector (0, 1, 0);
		const TerrainDetail *det = Detail ();
		if (!det) return 0.0;
		double sp = det->FlatSpacing ();
		dh = det->Height (lat, lng, 0.0, sp, 0.0, PHYSICS_LMIN);
		if (normal && dh != 0.0) {
			double d = 0.25 * det->LambdaMin(), R = cbody->Size();
			double dlat = d / R, dlng = d / (R * max (cos (lat), 1e-6));
			double sx = (det->Height (lat, lng + dlng, 0.0, sp, 0.0, PHYSICS_LMIN) - det->Height (lat, lng - dlng, 0.0, sp, 0.0, PHYSICS_LMIN)) / (2.0 * d);
			double sz = (det->Height (lat + dlat, lng, 0.0, sp, 0.0, PHYSICS_LMIN) - det->Height (lat - dlat, lng, 0.0, sp, 0.0, PHYSICS_LMIN)) / (2.0 * d);
			*normal = Vector (-sx, 1.0, -sz).unit();
		}
		return dh;
	}

	if (mode) {
		ElevationTile *tile;
		int ntile = 0;
		if (tilecache) {
			tile = tilecache->data();
			ntile = tilecache->size();
		}

		if (!ntile) {
			if (!local_cache) local_cache = new std::vector<ElevationTile>(8);
			tile = local_cache->data();
			ntile = local_cache->size();
		}

		int i, lvl, ilat, ilng;
		ElevationTile *t = 0;
		// (least recently used by a count of the cache's own uses: the UI
		// frame's time, as it was, is one value for all of a frame's lookups -
		// and frozen in the client's loading hold - so a full cache replaced
		// the same slot each time: worker threads making terrain copied a
		// 134 KB tile from the shared store every few samples)
		double newest = 0.0;
		for (i = 0; i < ntile; i++) newest = std::max (newest, tile[i].last_access);

		for (i = 0; i < ntile; i++) {
			if (tile[i].data &&
				reqlvl == tile[i].tgtlvl && tile[i].mgr == this &&
				lat >= tile[i].latmin && lat <= tile[i].latmax &&
				lng >= tile[i].lngmin && lng <= tile[i].lngmax) {
				int q = -1;
				if (tile[i].quadrants != 0) { // Tile contain higher lvl data for some of it's quadtants
					q = 0;
					// Calculate quadrant being accessed
					if (lng > (tile[i].lngmin + tile[i].lngmax) * 0.5) q += 1;
					if (lat < (tile[i].latmin + tile[i].latmax) * 0.5) q += 2;
					if (tile[i].quadrants & (1 << q)) continue; // Tile not usable, continue search
				}
				//oapiWriteLogV("CacheHit idx=%d, lvl=%d, f=0x%X, q=%d, ilat=%d, ilng=%d", i, tile[i].lvl, tile[i].quadrants, q, tile[i].ilat, tile[i].ilng);
				t = tile + i;
				break;
			}
		}
		if (!t) { // correct tile not in list - need to load from file
			t = tile;  // find oldest tile
			for (i = 1; i < ntile; i++) 
				if (tile[i].last_access < t->last_access)
					t = tile+i;

			if (t->data) t->Clear();

			for (lvl = reqlvl; lvl >= 0; lvl--) {
				TileIdx (lat, lng, lvl, &ilat, &ilng);
				t->data = LoadSharedTile (lvl+4, ilat, ilng); // (with the modifications)
				if (t->data) {
					int nlat = 1 << lvl;
					int nlng = 2 << lvl;
					t->mgr = this;
					t->lvl = lvl;
					t->ilat = ilat;
					t->ilng = ilng;
					t->tgtlvl = reqlvl;
					t->latmin = (0.5-(double)(ilat+1)/double(nlat))*Pi;
					t->latmax = (0.5-(double)ilat/double(nlat))*Pi;
					t->lngmin = (double)ilng/(double)nlng*Pi2 - Pi;
					t->lngmax = (double)(ilng+1)/(double)nlng*Pi2 - Pi;
					t->quadrants = 0;

					if (reqlvl > lvl) 
					{
						// Check if higher lvl data exists for any of the quadrants, 
						// set flag bit to mark it dirty (un-usable)
						int qlat = ilat * 2, qlng = ilng * 2, qlvl = lvl + 1;
						t->quadrants |= DWORD(HasElevationTile(qlvl + 4, qlat + 0, qlng + 0)) << 0; // NW
						t->quadrants |= DWORD(HasElevationTile(qlvl + 4, qlat + 0, qlng + 1)) << 1;	// NE
						t->quadrants |= DWORD(HasElevationTile(qlvl + 4, qlat + 1, qlng + 0)) << 2; // SW
						t->quadrants |= DWORD(HasElevationTile(qlvl + 4, qlat + 1, qlng + 1)) << 3;	// SE
					}

					//int q = Quadrant(lat, lng, lvl);
					//oapiWriteLogV("LoadTile[0x%X]: lvl=%d, flags=0x%X, q=%d, i(%d, %d)", t, lvl, t->quadrants, q, ilng, ilat);

					// still need to store emin and emax
					auto gc = dataOnly ? nullptr : g_pOrbiter->GetGraphicsClient(); // (data only: any thread)
					if (gc) gc->clbkFilterElevation((OBJHANDLE)cbody, ilat, ilng, lvl, elev_res, t->data);
					break;
				}
			}
			t->lat0 = t->lng0 = t->nmlidx = -1;
		}

		if (t->data) {
			INT16 *elev_base = t->data+elev_stride+1; // strip padding
			double latidx = std::clamp ((lat-t->latmin) * elev_grid/(t->latmax-t->latmin), 0.0, elev_grid - 1e-9);
			double lngidx = std::clamp ((lng-t->lngmin) * elev_grid/(t->lngmax-t->lngmin), 0.0, elev_grid - 1e-9);
			int lat0 = (int)latidx;
			int lng0 = (int)lngidx;
			INT16 *eptr = elev_base + lat0*elev_stride + lng0;
			if (mode == 1) { // linear interpolation
				bool tri;
				double w_lat = latidx-lat0;
				double w_lng = lngidx-lng0;

				double e01 = eptr[0]*(1.0-w_lng) + eptr[1]*w_lng;
				double e02 = eptr[elev_stride]*(1.0-w_lng) + eptr[elev_stride+1]*w_lng;
				e = e01*(1.0-w_lat) + e02*w_lat;

				if (normal) {
					double dlat = (t->latmax-t->latmin)/elev_grid;
					double dlng = (t->lngmax-t->lngmin)/elev_grid;
					double dz = dlat * cbody->Size();
					double dx = dlng * cbody->Size() * cos(lat);
					double nx01 = eptr[1]-eptr[0];
					double nx02 = eptr[elev_stride+1]-eptr[elev_stride];
					double nx = (w_lat*nx02 + (1.0-w_lat)*nx01) * elev_res; // (elevation differences in metres)
					Vector vnx(dx,nx,0);
					double nz01 = eptr[elev_stride]-eptr[0];
					double nz02 = eptr[elev_stride+1]-eptr[1];
					double nz = (w_lng*nz02 + (1.0-w_lng)*nz01) * elev_res;
					Vector vnz(0,nz,dz);
					*normal = crossp(vnz,vnx).unit();
				}
			} else { // cubic spline interpolation
				double a_m1, a_0, a_p1, a_p2, b_m1, b_0, b_p1, b_p2;
				double tlat = latidx-lat0;
				double tlng = lngidx-lng0;
				a_m1 = eptr[-elev_stride-1];
				a_0  = eptr[-elev_stride];
				a_p1 = eptr[-elev_stride+1];
				a_p2 = eptr[-elev_stride+2];
				b_m1 = 0.5 * (2.0*a_0 + tlng*(-a_m1+a_p1) +
					tlng*tlng*(2.0*a_m1-5.0*a_0+4.0*a_p1-a_p2) +
					tlng*tlng*tlng*(-a_m1+3.0*a_0-3.0*a_p1+a_p2));
				a_m1 = eptr[-1];
				a_0  = eptr[0];
				a_p1 = eptr[1];
				a_p2 = eptr[2];
				b_0 = 0.5 * (2.0*a_0 + tlng*(-a_m1+a_p1) +
					tlng*tlng*(2.0*a_m1-5.0*a_0+4.0*a_p1-a_p2) +
					tlng*tlng*tlng*(-a_m1+3.0*a_0-3.0*a_p1+a_p2));
				a_m1 = eptr[elev_stride-1];
				a_0  = eptr[elev_stride];
				a_p1 = eptr[elev_stride+1];
				a_p2 = eptr[elev_stride+2];
				b_p1 = 0.5 * (2.0*a_0 + tlng*(-a_m1+a_p1) +
					tlng*tlng*(2.0*a_m1-5.0*a_0+4.0*a_p1-a_p2) +
					tlng*tlng*tlng*(-a_m1+3.0*a_0-3.0*a_p1+a_p2));
				a_m1 = eptr[2*elev_stride-1];
				a_0  = eptr[2*elev_stride];
				a_p1 = eptr[2*elev_stride+1];
				a_p2 = eptr[2*elev_stride+2];
				b_p2 = 0.5 * (2.0*a_0 + tlng*(-a_m1+a_p1) +
					tlng*tlng*(2.0*a_m1-5.0*a_0+4.0*a_p1-a_p2) +
					tlng*tlng*tlng*(-a_m1+3.0*a_0-3.0*a_p1+a_p2));
				e =	0.5 * (2.0*b_0 + tlat*(-b_m1+b_p1) +
					tlat*tlat*(2.0*b_m1-5.0*b_0+4.0*b_p1-b_p2) +
					tlat*tlat*tlat*(-b_m1+3.0*b_0-3.0*b_p1+b_p2));
				if (normal) {
					double dlat = (t->latmax-t->latmin)/elev_grid;
					double dlng = (t->lngmax-t->lngmin)/elev_grid;
					double dz = dlat * cbody->Size();
					double dx = dlng * cbody->Size() * cos(lat);
					double dex00 = 0.5*(eptr[1]-eptr[-1]);
					double dex01 = 0.5*(eptr[2]-eptr[0]);
					double dex10 = 0.5*(eptr[elev_stride+1]-eptr[elev_stride-1]);
					double dex11 = 0.5*(eptr[elev_stride+2]-eptr[elev_stride]);
					double dez00 = 0.5*(eptr[elev_stride]-eptr[-elev_stride]);
					double dez01 = 0.5*(eptr[elev_stride*2]-eptr[0]);
					double dez10 = 0.5*(eptr[elev_stride+1]-eptr[-elev_stride+1]);
					double dez11 = 0.5*(eptr[elev_stride*2+1]-eptr[1]);
					double w1_lat = latidx - lat0;
					double w0_lat = 1.0-w1_lat;
					double w1_lng = lngidx - lng0;
					double w0_lng = 1.0-w1_lng;
					double dex = (dex00+dex10)*0.5*w0_lng + (dex01+dex11)*0.5*w1_lng;
					double dez = (dez00+dez10)*0.5*w0_lat + (dez01+dez11)*0.5*w1_lat;
					// (slopes: elevation differences in metres over the grid spacing)
					normal->x = -dex * elev_res / dx;
					normal->z = -dez * elev_res / dz;
					normal->y = 1.0;
					normal->unify();
				}
			}
			// procedural detail finer than the data
			if (const TerrainDetail *det = Detail ()) {
				int la = min (lat0, elev_grid - 1), ln = min (lng0, elev_grid - 1);
				double spacing = cbody->Size() * (t->latmax - t->latmin) / elev_grid;
				double relief = TerrainDetail::Relief (elev_base + la*elev_stride + ln, elev_stride, elev_res, latidx - la, lngidx - ln);
				double e0 = e * elev_res;
				dh = det->Height (lat, lng, e0, spacing, relief, PHYSICS_LMIN);
				if (normal && dh != 0.0) {
					// (levelled ground: the data's slopes replaced by the ground's,
					// which the differences below give)
					double lv = det->Levelled (lat, lng, spacing, e0, relief);
					if (lv > 0.0) *normal = Vector (normal->x * (1.0 - lv), normal->y, normal->z * (1.0 - lv)).unit();
					// slopes of the detail by central differences
					double d = 0.25 * det->LambdaMin(), R = cbody->Size();
					double dlat = d / R, dlng = d / (R * max (cos (lat), 1e-6));
					double sx = (det->Height (lat, lng + dlng, e0, spacing, relief, PHYSICS_LMIN) - det->Height (lat, lng - dlng, e0, spacing, relief, PHYSICS_LMIN)) / (2.0 * d);
					double sz = (det->Height (lat + dlat, lng, e0, spacing, relief, PHYSICS_LMIN) - det->Height (lat - dlat, lng, e0, spacing, relief, PHYSICS_LMIN)) / (2.0 * d);
					// (normal: x east, y up, z north; its x and z are minus the slopes times y)
					*normal = Vector (normal->x / normal->y - sx, 1.0, normal->z / normal->y - sz).unit();
				}
			}
			t->last_access = newest + 1.0;
			t->lat0 = lat0;
			t->lng0 = lng0;
			if (reslvl) *reslvl = t->lvl+7;
		}
	}
	return e*elev_res + dh;
}

int ElevationManager::RefStride ()
{
	return elev_stride;
}

bool ElevationManager::RefTile (int lvl, int ilat, int ilng, std::vector<float> &out) const
{
	if (!mode || !hasData || lvl < 5) return false;
	const size_t ndat = (size_t)elev_stride * elev_stride;
	if (INT16 *d = LoadSharedTile (lvl, ilat, ilng)) {
		out.resize (ndat);
		for (size_t i = 0; i < ndat; i++) out[i] = (float)(d[i] * elev_res);
		delete []d;
		return true;
	}
	for (int plvl = lvl - 1; plvl >= 4; plvl--) {
		int sh = lvl - plvl;
		INT16 *p = LoadSharedTile (plvl, ilat >> sh, ilng >> sh);
		if (!p) continue;
		out.resize (ndat);
		ElevationGrid (ilat, ilng, lvl - 4, ilat >> sh, ilng >> sh, plvl - 4, p, out.data());
		delete []p;
		for (size_t i = 0; i < ndat; i++) out[i] = (float)(out[i] * elev_res);
		return true;
	}
	return false;
}

void ElevationManager::SetNoDetail ()
{
	detailInit = true;
	detail.reset ();
	dataOnly = true;
}

const TerrainDetail *ElevationManager::Detail () const
{
	if (!detailInit) {
		detailInit = true;
		if (cbody->Type() == OBJTP_PLANET && ((Planet*)cbody)->TerrainDetailOn()) {
			const Planet *p = (const Planet*)cbody;
			TerrainDetail::Params prm = TerrainDetail::Defaults (p);
			p->TerrainDetailCfg().Apply (prm);
			detail = std::make_unique<TerrainDetail> (p, prm);
		}
	}
	return detail.get();
}

void ElevationManager::ElevationGrid (int ilat, int ilng, int lvl, int pilat, int pilng, int plvl, INT16 *pelev, float *elev, double *emean) const
{
	int i, j, nmean;
	int nlng = 2 << lvl;
	int nlat = 1 << lvl;
	double lng, lat, e;
	double latmin = Pi05 * (double)(nlat-2*ilat-2)/(double)nlat;
	double latmax = Pi05 * (double)(nlat-2*ilat)/(double)nlat;
	double lngmin = Pi * (double)(2*ilng-nlng)/(double)nlng;
	double lngmax = Pi * (double)(2*ilng-nlng+2)/(double)nlng;
	double dlat = (latmax-latmin)/elev_grid;
	double dlng = (lngmax-lngmin)/elev_grid;

	int pnlng = 2 << plvl;
	int pnlat = 1 << plvl;
	double platmin = Pi05 * (double)(pnlat-2*pilat-2)/(double)pnlat;
	double platmax = Pi05 * (double)(pnlat-2*pilat)/(double)pnlat;
	double plngmin = Pi * (double)(2*pilng-pnlng)/(double)pnlng;
	double plngmax = Pi * (double)(2*pilng-pnlng+2)/(double)pnlng;
	int plat0 = -1000, plng0 = -1000;
	bool pcelldiag = false;

	float *elev_base = elev + elev_stride+1;
	INT16 *pelev_base = pelev + elev_stride+1;
	if (emean) {
		*emean = 0.0;
		nmean = 0;
	}
	for (i = -1; i <= elev_grid+1; i++) {
		lat = latmin + i*dlat;
		double latidx = (lat-platmin) * elev_grid/(platmax-platmin);
		int lat0 = (int)floor(latidx);
		for (j = -1; j <= elev_grid+1; j++) {
			lng = lngmin + j*dlng;
			double lngidx = (lng-plngmin) * elev_grid/(plngmax-plngmin);
			int lng0 = (int)floor(lngidx);

			INT16 *eptr = pelev_base + lat0*elev_stride + lng0;
			if (mode == 1) { // linear interpolation

				double w_lat = latidx-lat0;
				double w_lng = lngidx-lng0;
				e = (1.0-w_lat)*(eptr[0]*(1.0-w_lng) + eptr[1]*w_lng) + w_lat*(eptr[elev_stride]*(1.0-w_lng) + eptr[elev_stride+1]*w_lng);

			} else { // cubic spline interpolation

				// take care of boundaries
				int latstencil[4] = {-elev_stride,0,elev_stride,2*elev_stride};
				int lngstencil[4] = {-1,0,1,2};
				if (lat0 < 0) latstencil[0] = 0;
				else if (lat0 >= elev_grid) latstencil[3] = elev_stride;
				if (lng0 < 0) lngstencil[0] = 0;
				else if (lng0 >= elev_grid) lngstencil[3] = 1;

				double a_m1, a_0, a_p1, a_p2, b_m1, b_0, b_p1, b_p2;
				double tlat = latidx-lat0;
				double tlng = lngidx-lng0;
				a_m1 = eptr[latstencil[0]+lngstencil[0]];
				a_0  = eptr[latstencil[0]+lngstencil[1]];
				a_p1 = eptr[latstencil[0]+lngstencil[2]];
				a_p2 = eptr[latstencil[0]+lngstencil[3]];
				b_m1 = 0.5 * (2.0*a_0 + tlng*(-a_m1+a_p1) +
					tlng*tlng*(2.0*a_m1-5.0*a_0+4.0*a_p1-a_p2) +
					tlng*tlng*tlng*(-a_m1+3.0*a_0-3.0*a_p1+a_p2));
				a_m1 = eptr[latstencil[1]+lngstencil[0]];
				a_0  = eptr[latstencil[1]+lngstencil[1]];
				a_p1 = eptr[latstencil[1]+lngstencil[2]];
				a_p2 = eptr[latstencil[1]+lngstencil[3]];
				b_0 = 0.5 * (2.0*a_0 + tlng*(-a_m1+a_p1) +
					tlng*tlng*(2.0*a_m1-5.0*a_0+4.0*a_p1-a_p2) +
					tlng*tlng*tlng*(-a_m1+3.0*a_0-3.0*a_p1+a_p2));
				a_m1 = eptr[latstencil[2]+lngstencil[0]];
				a_0  = eptr[latstencil[2]+lngstencil[1]];
				a_p1 = eptr[latstencil[2]+lngstencil[2]];
				a_p2 = eptr[latstencil[2]+lngstencil[3]];
				b_p1 = 0.5 * (2.0*a_0 + tlng*(-a_m1+a_p1) +
					tlng*tlng*(2.0*a_m1-5.0*a_0+4.0*a_p1-a_p2) +
					tlng*tlng*tlng*(-a_m1+3.0*a_0-3.0*a_p1+a_p2));
				a_m1 = eptr[latstencil[3]+lngstencil[0]];
				a_0  = eptr[latstencil[3]+lngstencil[1]];
				a_p1 = eptr[latstencil[3]+lngstencil[2]];
				a_p2 = eptr[latstencil[3]+lngstencil[3]];
				b_p2 = 0.5 * (2.0*a_0 + tlng*(-a_m1+a_p1) +
					tlng*tlng*(2.0*a_m1-5.0*a_0+4.0*a_p1-a_p2) +
					tlng*tlng*tlng*(-a_m1+3.0*a_0-3.0*a_p1+a_p2));
				e =	0.5 * (2.0*b_0 + tlat*(-b_m1+b_p1) +
					tlat*tlat*(2.0*b_m1-5.0*b_0+4.0*b_p1-b_p2) +
					tlat*tlat*tlat*(-b_m1+3.0*b_0-3.0*b_p1+b_p2));
				e = max(-32767.0, min (32766.0, e));
			}
			plat0 = lat0;
			plng0 = lng0;
			elev_base[i*elev_stride+j] = (float)e;
			if (emean && i >= 0 && j >= 0 && i <= elev_grid && j <= elev_grid) {
				*emean += e;
				nmean++;
			}
		}
	}
	if (emean && nmean)
		*emean /= nmean;
}



void ElevationManager::ElevationGrid(int ilat, int ilng, int lvl, int pilat, int pilng, int plvl, INT16* pelev, INT16* elev, double* emean) const
{
	int i, j, nmean;
	int nlng = 2 << lvl;
	int nlat = 1 << lvl;
	double lng, lat, e;
	double latmin = Pi05 * (double)(nlat - 2 * ilat - 2) / (double)nlat;
	double latmax = Pi05 * (double)(nlat - 2 * ilat) / (double)nlat;
	double lngmin = Pi * (double)(2 * ilng - nlng) / (double)nlng;
	double lngmax = Pi * (double)(2 * ilng - nlng + 2) / (double)nlng;
	double dlat = (latmax - latmin) / elev_grid;
	double dlng = (lngmax - lngmin) / elev_grid;

	int pnlng = 2 << plvl;
	int pnlat = 1 << plvl;
	double platmin = Pi05 * (double)(pnlat - 2 * pilat - 2) / (double)pnlat;
	double platmax = Pi05 * (double)(pnlat - 2 * pilat) / (double)pnlat;
	double plngmin = Pi * (double)(2 * pilng - pnlng) / (double)pnlng;
	double plngmax = Pi * (double)(2 * pilng - pnlng + 2) / (double)pnlng;
	int plat0 = -1000, plng0 = -1000;
	bool pcelldiag = false;

	INT16* elev_base = elev + elev_stride + 1;
	INT16* pelev_base = pelev + elev_stride + 1;
	if (emean) {
		*emean = 0.0;
		nmean = 0;
	}
	for (i = -1; i <= elev_grid + 1; i++) {
		lat = latmin + i * dlat;
		double latidx = (lat - platmin) * elev_grid / (platmax - platmin);
		int lat0 = (int)floor(latidx);
		for (j = -1; j <= elev_grid + 1; j++) {
			lng = lngmin + j * dlng;
			double lngidx = (lng - plngmin) * elev_grid / (plngmax - plngmin);
			int lng0 = (int)floor(lngidx);

			INT16* eptr = pelev_base + lat0 * elev_stride + lng0;
			if (mode == 1) { // linear interpolation

				double w_lat = latidx - lat0;
				double w_lng = lngidx - lng0;
				e = (1.0 - w_lat) * (eptr[0] * (1.0 - w_lng) + eptr[1] * w_lng) + w_lat * (eptr[elev_stride] * (1.0 - w_lng) + eptr[elev_stride + 1] * w_lng);

			}
			else { // cubic spline interpolation

			 // take care of boundaries
				int latstencil[4] = { -elev_stride,0,elev_stride,2 * elev_stride };
				int lngstencil[4] = { -1,0,1,2 };
				if (lat0 < 0) latstencil[0] = 0;
				else if (lat0 >= elev_grid) latstencil[3] = elev_stride;
				if (lng0 < 0) lngstencil[0] = 0;
				else if (lng0 >= elev_grid) lngstencil[3] = 1;

				double a_m1, a_0, a_p1, a_p2, b_m1, b_0, b_p1, b_p2;
				double tlat = latidx - lat0;
				double tlng = lngidx - lng0;
				a_m1 = eptr[latstencil[0] + lngstencil[0]];
				a_0 = eptr[latstencil[0] + lngstencil[1]];
				a_p1 = eptr[latstencil[0] + lngstencil[2]];
				a_p2 = eptr[latstencil[0] + lngstencil[3]];
				b_m1 = 0.5 * (2.0 * a_0 + tlng * (-a_m1 + a_p1) +
					tlng * tlng * (2.0 * a_m1 - 5.0 * a_0 + 4.0 * a_p1 - a_p2) +
					tlng * tlng * tlng * (-a_m1 + 3.0 * a_0 - 3.0 * a_p1 + a_p2));
				a_m1 = eptr[latstencil[1] + lngstencil[0]];
				a_0 = eptr[latstencil[1] + lngstencil[1]];
				a_p1 = eptr[latstencil[1] + lngstencil[2]];
				a_p2 = eptr[latstencil[1] + lngstencil[3]];
				b_0 = 0.5 * (2.0 * a_0 + tlng * (-a_m1 + a_p1) +
					tlng * tlng * (2.0 * a_m1 - 5.0 * a_0 + 4.0 * a_p1 - a_p2) +
					tlng * tlng * tlng * (-a_m1 + 3.0 * a_0 - 3.0 * a_p1 + a_p2));
				a_m1 = eptr[latstencil[2] + lngstencil[0]];
				a_0 = eptr[latstencil[2] + lngstencil[1]];
				a_p1 = eptr[latstencil[2] + lngstencil[2]];
				a_p2 = eptr[latstencil[2] + lngstencil[3]];
				b_p1 = 0.5 * (2.0 * a_0 + tlng * (-a_m1 + a_p1) +
					tlng * tlng * (2.0 * a_m1 - 5.0 * a_0 + 4.0 * a_p1 - a_p2) +
					tlng * tlng * tlng * (-a_m1 + 3.0 * a_0 - 3.0 * a_p1 + a_p2));
				a_m1 = eptr[latstencil[3] + lngstencil[0]];
				a_0 = eptr[latstencil[3] + lngstencil[1]];
				a_p1 = eptr[latstencil[3] + lngstencil[2]];
				a_p2 = eptr[latstencil[3] + lngstencil[3]];
				b_p2 = 0.5 * (2.0 * a_0 + tlng * (-a_m1 + a_p1) +
					tlng * tlng * (2.0 * a_m1 - 5.0 * a_0 + 4.0 * a_p1 - a_p2) +
					tlng * tlng * tlng * (-a_m1 + 3.0 * a_0 - 3.0 * a_p1 + a_p2));
				e = 0.5 * (2.0 * b_0 + tlat * (-b_m1 + b_p1) +
					tlat * tlat * (2.0 * b_m1 - 5.0 * b_0 + 4.0 * b_p1 - b_p2) +
					tlat * tlat * tlat * (-b_m1 + 3.0 * b_0 - 3.0 * b_p1 + b_p2));
				e = max(-32767.0, min(32766.0, e));
			}
			plat0 = lat0;
			plng0 = lng0;
			elev_base[i * elev_stride + j] = (INT16)e;
			if (emean && i >= 0 && j >= 0 && i <= elev_grid && j <= elev_grid) {
				*emean += e;
				nmean++;
			}
		}
	}
	if (emean && nmean)
		*emean /= nmean;
}