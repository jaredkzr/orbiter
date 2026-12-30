// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include <thread>
#include "Orbiter.h"
#include "Base.h"
#include "Baseobj.h"
#include "Vessel.h"
#include "Planet.h"
#include "elevmgr.h"
#include "Psys.h"
#include "Astro.h"
#include "Mesh.h"
#include "Log.h"
#include "Util.h"
#include <algorithm>
#include <cmath>
#include "GraphicsAPI.h"
#include <fstream>
#include <sstream>
#include <chrono>
#include "BaseKit.h"
#include "BaseText.h"

namespace {
	const double ROAD_SHOULDER = 2.0; // [basebuilder] M8: a road's grade beyond its edges [m]
	const int PATCH_GROUP0 = 1000;    // [basebuilder] M8: ground patches' grade groups from here (a cluster's level)
}

using namespace std;

extern Orbiter *g_pOrbiter;
extern TimeData td;
extern char DBG_MSG[256];

static int refcount = 0;

// ==========================================================
// static resources

Mesh       *Base::generic_obj_mesh = 0;
char      **Base::generic_mesh_name = 0;
int         Base::ngenericmesh = 0;
SURFHANDLE *Base::generic_dtex = 0;
SURFHANDLE *Base::generic_ntex = 0;
char      **Base::generic_tex_name = 0;
LONGLONG   *Base::generic_tex_id = 0;
int         Base::ngenerictex = 0;

// ==========================================================
// class Base

Base::Base (char *fname, Planet *_planet, double _lng, double _lat)
: Body (fname), lng (_lng), lat (_lat)
{
	ifstream f (g_pOrbiter->ConfigPath(fname));
	if (f) { std::ostringstream ss; ss << f.rdbuf (); srcText = ss.str (); }
	std::istringstream is (srcText);
	Load (is, _planet, (bool)f);
}

Base::Base (const char *_name, Planet *_planet, std::istream &text, const std::string &vkLights, bool _stock)
: Body (), lng (0.0), lat (0.0), vkLightsText (vkLights)
{
	stock = _stock;
	fromText = true;
	std::ostringstream ss;
	ss << text.rdbuf ();
	srcText = ss.str ();
	{ std::istringstream is (srcText); ReadBodyItems (is); }
	std::string n (_name);
	SetName (n.data ());
	std::istringstream is (srcText);
	Load (is, _planet, true);
}

void Base::Load (std::istream &is, Planet *_planet, bool ok)
{
	static uint32_t nextRevision = 0;
	revision = ++nextRevision;
	char cbuf[256];
	int texid = 0, bias = 0;
	//visual = 0;
	sundir.Set(0,-1,0);
	sundir_updt = 0.0;

	InitDeviceObjects ();


	// read location information from file, if available
	if (is && GetItemString (is, "LOCATION", cbuf)) {
		sscanf (cbuf, "%lf%lf", &lng, &lat);
		lng *= RAD; lat *= RAD;
	}

	Attach (_planet);

	// read list of objects
	nobj = npad = nrwy = nnav = nvor = 0;
	if (!ok) return;

	// default base object size scale
	if (!GetItemReal (is, "OBJECTSIZE", objscale)) objscale = 100.0;

	// map base objects onto sphere (take into account planet curvature)?
	if (!GetItemBool (is, "MAPOBJECTSTOSPHERE", bObjmapsphere)) bObjmapsphere = false;

	// a floating base: its altitude, its decks
	if (GetItemReal (is, "ALTITUDE", elev)) floating = true;
	// [basebuilder] M8: its pieces' ground patches (a ground base's)
	if (!GetItemReal (is, "GROUNDPATCH", patchMargin) || floating || patchMargin < 0.0) patchMargin = 0.0;
	// bare earth about the base (TerrainDetail): radius [blend] [m]
	if (GetItemString (is, "BAREEARTH", cbuf)) {
		double r = 0.0, b = bareBlend;
		if (sscanf (cbuf, "%lf%lf", &r, &b) >= 1 && r > 0.0) bareR = r, bareBlend = std::max (b, 1.0);
	}
	is.clear (); // (an item not found leaves the stream failed: FindLine would not rewind it)
	if (floating && FindLine (is, "BEGIN_DECKS")) {
		for (;;) {
			if (!is.getline (cbuf, 256) || !_strnicmp (trim_string (cbuf), "END_DECKS", 9)) break;
			Deck d;
			Strip st;
			if (sscanf (cbuf, "%lf%lf%lf%lf", &d.x, &d.z, &d.r, &d.h) == 4) decks.push_back (d);
			else if (sscanf (trim_string (cbuf), "STRIP%lf%lf%lf%lf%lf%lf", &st.x0, &st.z0, &st.x1, &st.z1, &st.w, &st.h) == 6) strips.push_back (st); // [basebuilder] M9
		}
	}

	// areas the bare earth leaves alone
	if (bareR > 0.0 && FindLine (is, "BEGIN_BAREEARTH_KEEP")) {
		for (;;) {
			if (!is.getline (cbuf, 256) || !_strnicmp (trim_string (cbuf), "END_BAREEARTH_KEEP", 18)) break;
			BareKeep k{ 0.0, 0.0, 0.0, 200.0 };
			if (sscanf (cbuf, "%lf%lf%lf%lf", &k.x, &k.z, &k.r, &k.blend) >= 3) bareKeep.push_back (k);
		}
	}
	is.clear ();

	// graded ground
	if (FindLine (is, "BEGIN_GRADE")) {
		for (;;) {
			if (!is.getline (cbuf, 256) || !_strnicmp (trim_string (cbuf), "END_GRADE", 9)) break;
			Grade g;
			int plane = 0, group = 0;
			if (sscanf (cbuf, "%lf%lf%lf%lf%lf%d%d", &g.x, &g.z, &g.len, &g.wid, &g.bearing, &plane, &group) >= 5) {
				g.plane = plane != 0;
				g.group = group;
				grades.push_back (g);
			}
		}
	}

	// read list of VOR transmitters (into the planet's list: RegisterVORs)
	if (FindLine (is, "BEGIN_NAVBEACON")) {
		char cbuf[256];
		for (;;) {
			if (!is.getline (cbuf, 256) || !_strnicmp (cbuf, "END_NAVBEACON", 13)) break;
			Nav *nv = ParseNav (cbuf, _planet);
			if (nv) {
				Nav **tmp = new Nav*[nvor+1]; TRACENEW
				if (nvor) {
					memcpy (tmp, vor, nvor*sizeof(Nav*));
					delete []vor;
					vor = NULL;
				}
				vor = tmp;
				vor[nvor++] = nv;
			}
		}
	}

	genmsh_os = genmsh_us = 0;
	objmsh_os = objmsh_us = 0;
	objmsh_sh = 0; sh_elev = 0;
	nobjmsh_os = nobjmsh_us = nobjmsh_sh = 0;
	objmsh_valid = false;

	if (FindLine (is, "BEGIN_OBJECTLIST")) {
		BaseObject *bo;
		while (bo = BaseObject::Create (this, is)) {
			BaseObject **tmp = new BaseObject*[nobj+1]; TRACENEW
			memcpy (tmp, obj, nobj*sizeof(BaseObject*));
			if (nobj) delete []obj;
			obj = tmp;
			obj[nobj++] = bo;
			// register landing pads
			if (bo->GetSpecs() & OBJSPEC_LPAD) {
				((Lpad*)bo)->SetPadno (npad);
				LpadSpec *tmp = new LpadSpec[npad+1]; TRACENEW
				if (npad) memcpy (tmp, lspec, npad*sizeof(LpadSpec)), delete []lspec;
				lspec = tmp;
				const Vector &pos = ((Lpad*)bo)->GetPos();
				lspec[npad].relpos.Set (pos.x, pos.y, pos.z);
				lspec[npad].status = 0;
				lspec[npad].vessel = 0;
				if (float freq = ((Lpad*)bo)->GetILSfreq()) {
					double plng, plat;
					Rel_EquPos (lspec[npad].relpos, plng, plat);
					navlist.AddNav (lspec[npad].nav = new Nav_VTOL (this, npad, plng, plat, freq)); TRACENEW
				} else lspec[npad].nav = 0;
				npad++;
			} else if (Road *rd = dynamic_cast<Road*> (bo)) { // [basebuilder] M8: graded along it, level across (as a runway, 2 m shoulders)
				const GroundArea &a = rd->Areas ()[0];
				Grade g;
				g.x = a.x, g.z = a.z;
				g.len = 2.0 * a.hl, g.wid = 2.0 * a.hw + 2.0 * ROAD_SHOULDER;
				g.bearing = atan2 (sin (a.dir), -cos (a.dir)) * DEG; // (base frame: north -x, east z)
				g.plane = true, g.group = 0, g.level = true, g.layer = 1;
				g.paved = rd->Surface () != GMSURF_REGOLITH;
				if (!floating) grades.push_back (g);
			} else if (bo->GetSpecs() & OBJSPEC_RWY) {
				Runway *prwy = (Runway*)bo;
				RwySpec *tmp = new RwySpec[nrwy+1]; TRACENEW
				if (nrwy) memcpy (tmp, rwy, nrwy*sizeof(RwySpec)), delete []rwy;
				rwy = tmp;
				Vector p1 (Vector (prwy->end1.x, prwy->end1.y, prwy->end1.z));
				Vector p2 (Vector (prwy->end2.x, prwy->end2.y, prwy->end2.z));
				Rel_EquPos (p1, rwy[nrwy].lng1, rwy[nrwy].lat1);
				Rel_EquPos (p2, rwy[nrwy].lng2, rwy[nrwy].lat2);
				Orthodome (rwy[nrwy].lng1, rwy[nrwy].lat1, rwy[nrwy].lng2, rwy[nrwy].lat2, rwy[nrwy].length, rwy[nrwy].appr1);
				rwy[nrwy].appr1 = posangle (rwy[nrwy].appr1);
				rwy[nrwy].length *= cbody->Size();
				{	// (the ground along it graded, overruns and shoulders too: no
					// procedural relief on a runway, the data levelled to a plane
					// along it - a runway kilometres from the base's centre lay
					// on the detail's bumps, and broke up gliders taking off)
					const double OVERRUN = 150.0, SHOULDER = 30.0, MINWIDTH = 45.0;
					Vector mid ((p1 + p2) * 0.5);
					Grade g;
					g.x = mid.x, g.z = mid.z;
					g.len = rwy[nrwy].length + 2.0 * OVERRUN;
					g.wid = std::max (2.0 * prwy->width, MINWIDTH) + 2.0 * SHOULDER;
					g.bearing = rwy[nrwy].appr1 * DEG;
					g.plane = true, g.group = 0, g.level = true; // (sloping along it as the ground does, level across)
					g.paved = !prwy->Unpaved (); // (marked out on a dry lake: bare ground - tracks, its sound)
					// (a strip listed for the same runway, within this one and at a level of its own, left walls
					// of some metres beyond the runway's ends and along its sides: BaseKit's bases)
					const double br = g.bearing * RAD;
					grades.erase (std::remove_if (grades.begin (), grades.end (), [&g, br] (const Grade &h) {
						const double dx = h.x - g.x, dz = h.z - g.z;
						return h.plane && !h.level && fabs (sin ((h.bearing - g.bearing) * RAD)) < 0.02
							&& fabs (-dx * cos (br) + dz * sin (br)) + 0.5 * h.len <= 0.5 * g.len
							&& fabs (dx * sin (br) + dz * cos (br)) + 0.5 * h.wid <= 0.5 * g.wid;
					}), grades.end ());
					grades.push_back (g);
				}
				if (float freq = prwy->GetILSfreq(0)) {
					navlist.AddNav (rwy[nrwy].ils1 = new Nav_ILS (this, rwy[nrwy].appr1, rwy[nrwy].lng1, rwy[nrwy].lat1, freq)); TRACENEW
				}
				else rwy[nrwy].ils1 = 0;
				if (float freq = prwy->GetILSfreq(1)) {
					navlist.AddNav (rwy[nrwy].ils2 = new Nav_ILS (this, posangle (rwy[nrwy].appr1+Pi), rwy[nrwy].lng2, rwy[nrwy].lat2, freq)); TRACENEW
				}
				else rwy[nrwy].ils2 = 0;
				nrwy++;
			}
		}
	}
	nnav = navlist.nNav();
	padfree = npad;

	// [basebuilder] M8: its pieces' ground patches: levelled (a cluster of them one
	// level), drawn by a PatchSet after its own objects
	if (patchMargin > 0.0) {
		basetext::Doc d;
		std::vector<int> grp;
		std::vector<basekit::Rect> pa;
		if (basetext::Parse (srcText, d)) pa = basekit::PatchAreas (d, g_pOrbiter->Kit (), patchMargin, &grp);
		std::vector<GroundArea> areas;
		const bool earth = !_stricmp (RefPlanet()->Name(), "Earth");
		for (size_t i = 0; i < pa.size (); i++) {
			const basekit::Rect &r = pa[i];
			Grade g;
			g.x = r.x, g.z = r.z;
			g.len = 2.0 * r.hx, g.wid = 2.0 * r.hz;
			g.bearing = 180.0 - r.rotDeg; // (its x axis: base frame x south, z east)
			g.plane = false, g.group = PATCH_GROUP0 + grp[i], g.layer = 2;
			g.paved = earth;
			grades.push_back (g);
			areas.push_back ({ r.x, r.z, r.hx, r.hz, r.rotDeg * RAD });
		}
		if (!areas.empty ()) {
			BaseObject **tmp = new BaseObject*[nobj+1]; TRACENEW
			if (nobj) memcpy (tmp, obj, nobj*sizeof(BaseObject*)), delete []obj;
			obj = tmp;
			obj[nobj++] = new PatchSet (this, areas); TRACENEW
		}
	}
	{	// [basebuilder] M8: ground marks cut about what lies on them: pads, runways (a patch: roads too)
		typedef std::vector<std::pair<double, double>> Outline;
		auto outline = [](const basekit::Rect &r) {
			Outline o;
			for (const basekit::Pt &p : basekit::RectPoly (r)) o.push_back ({ p.x, p.z });
			return o;
		};
		std::vector<Outline> under, roads;
		bool any = false;
		for (DWORD i = 0; i < nobj; i++) {
			if (dynamic_cast<GroundMark*> (obj[i])) any = true;
			if (Road *rd = dynamic_cast<Road*> (obj[i])) {
				const GroundArea &a = rd->Areas ()[0];
				roads.push_back (outline ({ a.x, a.z, a.hl, a.hw, a.dir * DEG }));
			} else if ((obj[i]->GetSpecs () & OBJSPEC_LPAD) && !((Lpad*)obj[i])->Raised ()) { // (a launch mount's: no hole, M9)
				PADSPEC ps;
				((Lpad*)obj[i])->GetSpec (&ps);
				double sc = fabs (ps.scale), c = cos (ps.rot), s = sin (ps.rot);
				Outline o;
				if (ps.shape == PADSHAPE_OCTAGON) // (its rim's reach: 45.3 m across the flats from the centre, pad.glsl)
					for (int k = 0; k < 8; k++) {
						double a = PI * (0.125 + 0.25 * k), r = 45.3 * sc / cos (PI * 0.125), lx = r * cos (a), lz = r * sin (a);
						o.push_back ({ ps.pos.x + c * lx - s * lz, ps.pos.z + s * lx + c * lz });
					}
				else o = outline ({ ps.pos.x, ps.pos.z, 40.0 * sc, 40.0 * sc, ps.rot * DEG });
				under.push_back (o);
			} else if (obj[i]->GetSpecs () & OBJSPEC_RWY) {
				RUNWAYSPEC rs;
				((Runway*)obj[i])->GetSpec (&rs);
				double dx = rs.end2.x - rs.end1.x, dz = rs.end2.z - rs.end1.z;
				under.push_back (outline ({ 0.5 * (rs.end1.x + rs.end2.x), 0.5 * (rs.end1.z + rs.end2.z), 0.5 * std::hypot (dx, dz) + 0.5,
					0.5 * rs.width + 0.5, atan2 (dz, dx) * DEG }));
			}
		}
		if (any) { // (a road also about the roads before it: overlaps drawn once - a regolith road a decal)
			std::vector<Outline> both (under);
			both.insert (both.end (), roads.begin (), roads.end ());
			size_t nr = 0;
			for (DWORD i = 0; i < nobj; i++)
				if (GroundMark *gm = dynamic_cast<GroundMark*> (obj[i])) {
					if (gm->MarkType () == GROUNDMARK_PATCH) { gm->SetHoles (both); continue; }
					std::vector<Outline> h (under);
					h.insert (h.end (), roads.begin (), roads.begin () + std::min (nr, roads.size ()));
					gm->SetHoles (h);
					nr++;
				}
		}
	}

	// read list of surface tiles
	ntile = ntilebuf = 0;
	if (FindLine (is, "BEGIN_SURFTILELIST")) {
		char cbuf[256];
		int res, texflag, ilng, ilat;
		for (;;) {
			if (!is.getline(cbuf,256) || !_strnicmp (cbuf, "END_SURFTILELIST", 16)) break;
			sscanf (cbuf, "%d%d%d%d", &res, &ilng, &ilat, &texflag);
			if (ntile == ntilebuf) {
				SurftileSpec *tmp = new SurftileSpec[ntilebuf+32]; TRACENEW
				if (ntile) {
					memcpy (tmp, tile, ntile*sizeof(SurftileSpec));
					delete []tile;
				}
				tile = tmp;
				ntilebuf += 32;
			}
			tile[ntile].res     = res;
			tile[ntile].texflag = texflag;
			tile[ntile].ilng    = ilng;
			tile[ntile].ilat    = ilat;
			tile[ntile].mesh    = NULL;
			tile[ntile].tex     = NULL;
			ntile++;
		}
	}
}

Base::~Base ()
{
	if (colState == 1 && colFuture.valid ()) // [basebuilder] (hulls being made: not waited for)
		std::thread ([f = std::move (colFuture)]() mutable { f.wait (); }).detach ();
	if (npad) {	delete []lspec; lspec = NULL; }
	if (nrwy) { delete []rwy; rwy = NULL; }
	if (nobj) { 
		for (int i = 0; i < nobj; i++) {
			delete obj[i];
		}
		delete []obj;
		obj = NULL;
	}
	if (nvor) {
		if (!vorRegistered) for (DWORD i = 0; i < nvor; i++) delete vor[i]; // [basebuilder] (never in, or taken out of, the planet's list)
		delete []vor; vor = NULL;
	}
	//if (genmsh_os) delete genmsh_os;
	//if (genmsh_us) delete genmsh_us;
	// Need to think about this! Destructor tries to release mesh textures,
	// but in this case they are not managed by the mesh.

	if (objmsh_os) { delete []objmsh_os; objmsh_os = NULL; }
	if (objmsh_us) { delete []objmsh_us; objmsh_us = NULL; }
	if (objmsh_sh) { delete []objmsh_sh; objmsh_sh = NULL; }
	if (sh_elev) { delete []sh_elev; sh_elev = NULL; }
}

void Base::CreateStaticDeviceObjects ()
{
	ngenericmesh = 0;
	ngenerictex  = 0;
	ifstream ifs (g_pOrbiter->ConfigPath ("Base"));
	if (ifs) {
		char cbuf[256], **tmp_list;
		LONGLONG *tmp_id;
		// load list of generic texture names
		if (FindLine (ifs, "begin_textures")) {
			for (;;) {
				if (!ifs.getline (cbuf, 256) || !_strnicmp (cbuf, "end_textures", 12)) break;
				char *str = trim_string (cbuf);
				if (*str) {
					tmp_list = new char*[ngenerictex+1]; TRACENEW
					tmp_id   = new LONGLONG[ngenerictex+1]; TRACENEW
					if (ngenerictex) {
						memcpy (tmp_list, generic_tex_name, ngenerictex*sizeof(char*));
						delete []generic_tex_name;
						generic_tex_name = NULL;
						memcpy (tmp_id, generic_tex_id, ngenerictex*sizeof(LONGLONG));
						delete []generic_tex_id;
						generic_tex_id = NULL;
					}
					generic_tex_name = tmp_list;
					generic_tex_id = tmp_id;
					int len = strlen(str);
					generic_tex_name[ngenerictex] = new char[len+1]; TRACENEW
					strcpy (generic_tex_name[ngenerictex], str);
					generic_tex_id[ngenerictex] = NameToId (str);
				    ngenerictex++;
				}
			}
		}
		// load generic textures
		if (ngenerictex) {
			generic_dtex = new SURFHANDLE[ngenerictex]; TRACENEW
			generic_ntex = new SURFHANDLE[ngenerictex]; TRACENEW
			// the actual load is performed by InitStaticDeviceObjects
		}
	}

	oapi::GraphicsClient *gclient = g_pOrbiter->GetGraphicsClient();
	char fname[256];

	for (int i = 0; i < ngenerictex; i++) {
		if (gclient) {
			sprintf (fname, "%s.dds", generic_tex_name[i]);
			generic_dtex[i] = gclient->clbkLoadTexture (fname);
			sprintf (fname, "%s_n.dds", generic_tex_name[i]);
			generic_ntex[i] = gclient->clbkLoadTexture (fname, 0x10); // (optional: few textures have a night map)
		} else {
			generic_dtex[i] = NULL;
			generic_ntex[i] = NULL;
		}
	}
}
	
void Base::DestroyStaticDeviceObjects ()
{
	// destroy common static resources
	oapi::GraphicsClient *gclient = g_pOrbiter->GetGraphicsClient();

	// destroy textures
	if (gclient && ngenerictex) {
		for (int i = 0; i < ngenerictex; i++) {
			if (generic_dtex[i]) gclient->clbkReleaseTexture (generic_dtex[i]);
			if (generic_ntex[i]) gclient->clbkReleaseTexture (generic_ntex[i]);
			delete []generic_tex_name[i];
			generic_tex_name[i] = NULL;
		}
		delete []generic_tex_name;
		generic_tex_name = NULL;
		delete []generic_dtex;
		generic_dtex = NULL;
		delete []generic_ntex;
		generic_ntex = NULL;
	}
}

void Base::InitDeviceObjects ()
{
	Body::InitDeviceObjects();
}

void Base::DestroyDeviceObjects ()
{
	DestroySurfaceTiles ();
	Body::DestroyDeviceObjects ();
}

namespace {
	/// A landing pad keeps at least this much ground about its centre dry [m] (a vessel on it:
	/// some pads are markers, drawn at no size)
	constexpr double DRY_PAD_MIN = 50.0;
}

void Base::Setup ()
{
	if (!floating) elev = RefPlanet()->TerrainElevation (lng, lat); // [basebuilder] M7 (not a floating base's deck over it), M9 (nor a launch mount's)
	if (elev) {
		rad += elev;
		cbody->EquatorialToLocal (lng, lat, rad, rpos);
	}

	if (ElevationManager *emgr = floating ? ((Planet*)cbody)->DeckGround () : ((Planet*)cbody)->ElevMgr()) {
		for (const Deck &d : decks) {
			double dlng, dlat;
			Rel_EquPos (Vector (d.x, 0, d.z), dlng, dlat);
			emgr->AddDeck (dlat, dlng, d.r, elev + d.h, this);
		}
		for (const Strip &st : strips) { // [basebuilder] M9 (a walkway)
			double lng0, lat0, lng1, lat1;
			Rel_EquPos (Vector (st.x0, 0, st.z0), lng0, lat0);
			Rel_EquPos (Vector (st.x1, 0, st.z1), lng1, lat1);
			emgr->AddStrip (lat0, lng0, lat1, lng1, st.w, elev + st.h, this);
		}
		// (a land base's pads are ground, not sea: a coast's data at the datum and its water mask
		// would have the swell over a pad)
		if (!floating)
			for (DWORD i = 0; i < nobj; i++)
				if (obj[i]->GetSpecs() & OBJSPEC_LPAD) {
					const Lpad *pad = (const Lpad*)obj[i];
					double plng, plat;
					Rel_EquPos (pad->GetPos (), plng, plat);
					// (at least the ground a vessel on it stands on: some pads are markers, drawn at no size)
					emgr->AddDryLand (plat, plng, std::max (pad->Reach (), DRY_PAD_MIN), this);
				}
	}

	for (DWORD i = 0; i < nobj; i++)
		obj[i]->Setup();

	// [basebuilder] M9: a launch mount's table: a deck over its pad's ground
	if (!floating)
		if (ElevationManager *emgr = ((Planet*)cbody)->ElevMgr ())
			for (DWORD i = 0; i < nobj; i++)
				if ((obj[i]->GetSpecs() & OBJSPEC_LPAD) && ((Lpad*)obj[i])->Raised ()) {
					const Lpad *pad = (const Lpad*)obj[i];
					double plng, plat;
					Rel_EquPos (pad->GetPos (), plng, plat);
					emgr->AddDeck (plat, plng, pad->RaisedR (), pad->GroundElev () + pad->RaisedH (), this);
				}
}

bool Base::InitSurfaceTiles () const
{
	if (!ntile) return false;

	static DWORD nlat[10] = {128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 65536};
	DWORD i;
	float r = (float)rad;
	float cphi = (float)cos (lng), sphi = (float)sin (lng);
	float ctht = (float)cos (lat), stht = (float)sin (lat);

	D3DMATRIX R = {(float)rrot.m11, (float)rrot.m12, (float)rrot.m13, 0,
		           (float)rrot.m21, (float)rrot.m22, (float)rrot.m23, 0,
				   (float)rrot.m31, (float)rrot.m32, (float)rrot.m33, 0,
				   0,               0,               0,               1};

	for (i = 0; i < ntile; i++) {

		// 1. Create the tile meshes
		if (!tile[i].mesh) {
			Mesh *mesh = new Mesh; TRACENEW
			tile[i].mesh = (MESHHANDLE)mesh;
			int n = nlat[tile[i].res], n4 = n*4;
			int alat = tile[i].ilat;
			bool south = (alat < 0);
			if (south) alat = -alat - 1;
			CreateSpherePatch (*mesh, n4, n, alat, 4, 4, false, true);
			mesh->Scale (r, r, r);
			if (south) mesh->Rotate (Mesh::ROTATE_X, (float)Pi);
			mesh->Rotate (Mesh::ROTATE_Y, (float)(Pi05*(tile[i].ilng + (south ? 1:0)))/(float)n);
			mesh->Translate (-r*ctht*cphi, -r*stht, -r*ctht*sphi);
			mesh->Transform (R);
		}

		// 2. Load the textures
		if (!tile[i].tex && (tile[i].texflag & 1)) {
			char cbuf[256];
			sprintf (cbuf, "%s_%d_%c%04d_%c%04d.dds", cbody->Name(), tile[i].res,
				tile[i].ilng >= 0 ? 'e':'w', abs(tile[i].ilng),
				tile[i].ilat >= 0 ? 'n':'s', abs(tile[i].ilat));
			tile[i].tex = g_pOrbiter->LoadTexture (cbuf);			
		}
	}

	return true;
}

void Base::DestroySurfaceTiles ()
{
	if (ntilebuf) {
		for (DWORD i = 0; i < ntile; i++) {
			if (tile[i].mesh) {
				delete (Mesh*)tile[i].mesh;
				tile[i].mesh = NULL;
			}
			if (tile[i].tex) {
				g_pOrbiter->ReleaseSurface (tile[i].tex);
				tile[i].tex = NULL;
			}
		}
		delete []tile;
		tile = NULL;
		ntile = ntilebuf = 0;
	}
}

void Base::RegisterVORs (NavManager &nm)
{
	if (vorRegistered) return;
	for (DWORD i = 0; i < nvor; i++) nm.AddNav (vor[i]);
	vorRegistered = true;
}

void Base::UnregisterVORs (NavManager &nm)
{
	if (!vorRegistered) return;
	for (DWORD i = 0; i < nvor; i++) nm.DelNav (vor[i]);
	vorRegistered = false;
}

void Base::SetPadStatus (int pad, int status, VesselBase *vessel)
{
	if (pad < 0 || pad >= (int)npad) return;
	if (!lspec[pad].status && status) padfree--;
	else if (lspec[pad].status && !status) padfree++;
	lspec[pad].status = status;
	lspec[pad].vessel = status ? vessel : 0;
}

void Base::Attach (Planet *_parent)
{
	cbody = _parent;

	// Set local parameters
	double slng = sin(lng), clng = cos(lng);
	double slat = sin(lat), clat = cos(lat);
	rad = cbody->Size(); // dist from planet centre
	if (!floating) elev = 0.0;
	cbody->EquatorialToLocal (slng, clng, slat, clat, rad, rpos);
	s0->vel.Set (0,0,0);                         // base is fixed to ground
	rrot.Set ( clng*slat, clng*clat, -slng,   // rotate from local
		      -clat,      slat,       0,      // base to local
			   slng*slat, slng*clat,  clng);  // planet coords

	double v = Pi2*rad*clat / cbody->RotT(); // surface velocity
	rotvel.Set (-v*slng, 0.0, v*clng);        // velocity vector in non-rotating planet coords
}

DWORD Base::GetTileList (const SurftileSpec **_tile) const
{
	if (ntile && !tile[0].mesh)
		InitSurfaceTiles();
	*_tile = tile; return ntile;
}

bool Base::ReadMeshes (double ms, bool laid) const
{
	const auto t0 = std::chrono::steady_clock::now ();
	for (; !objmsh_valid && objRead < (laid ? 2 * nobj : nobj); objRead++) { // (the meshes, then the others)
		if (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count () > ms) return false;
		BaseObject *bo = obj[objRead % nobj];
		const bool file = dynamic_cast<MeshObject*> (bo) != nullptr;
		// (a beacon array makes its vertices anew each time it is asked)
		if (file == (objRead < nobj) && !dynamic_cast<BeaconArray*> (bo)) bo->Activate ();
	}
	return laid;
}

void Base::ExportBaseStructures (Mesh ***mesh_us, DWORD *nmesh_us, Mesh ***mesh_os, DWORD *nmesh_os) const
{
	ScanObjectMeshes();
	*mesh_os = objmsh_os;  *nmesh_os = nobjmsh_os;
	*mesh_us = objmsh_us;  *nmesh_us = nobjmsh_us;
}

void Base::ExportShadowGeometry (Mesh ***mesh_shadow, double **elev, DWORD *nmesh_shadow) const
{
	ScanObjectMeshes();
	*mesh_shadow = objmsh_sh;
	*elev = sh_elev;
	*nmesh_shadow = nobjmsh_sh;
}

// the merged meshes' group flags: bit 0 no ground shadow; MESHGRP_RUNWAY a
// runway with markings (its texture coordinates its slabs: the client draws
// the markings; with MESHGRP_UNPAVED one marked out on bare ground: its
// lines only)
static DWORD GroupFlag (BaseObject *bo, bool groundsh)
{
	DWORD f = groundsh ? 0 : 1;
	if ((bo->GetSpecs() & OBJSPEC_RWY) && ((Runway*)bo)->Marked ()) f |= MESHGRP_RUNWAY;
	if ((bo->GetSpecs() & OBJSPEC_RWY) && ((Runway*)bo)->Unpaved ()) f |= MESHGRP_UNPAVED;
	if ((bo->GetSpecs() & OBJSPEC_LPAD) && ((Lpad*)bo)->Marked ()) f |= MESHGRP_PAD;
	if (bo->GetBuildingSpec (nullptr)) f |= MESHGRP_BUILDING;
	if (bo->GetTrainSpec (nullptr)) f |= MESHGRP_TRAIN | MESHGRP_NOCOLLIDE; // (trains: no collision shapes, as before)
	if (const GroundMark *gm = dynamic_cast<const GroundMark*> (bo)) { // [basebuilder] M8 (regolith: the ground darkened, a decal over it)
		f |= gm->MarkFlag () | MESHGRP_NOCOLLIDE;
		if (gm->Surface () == GMSURF_REGOLITH) f |= MESHGRP_UNPAVED;
	}
	return f;
}

double Base::PadReach (DWORD pad) const
{
	for (DWORD i = 0; i < nobj; i++)
		if ((obj[i]->GetSpecs() & OBJSPEC_LPAD) && ((Lpad*)obj[i])->GetPadno () == pad) return ((Lpad*)obj[i])->Reach ();
	return 0.0;
}

double Base::PadTouchRadius (DWORD pad) const
{
	for (DWORD i = 0; i < nobj; i++)
		if ((obj[i]->GetSpecs() & OBJSPEC_LPAD) && ((Lpad*)obj[i])->GetPadno () == pad) return 30.0 * std::max (1.0, ((Lpad*)obj[i])->Scale ());
	return 30.0;
}

bool Base::GetPadSpec (DWORD pad, PADSPEC *spec) const
{
	for (DWORD i = 0; i < nobj; i++)
		if ((obj[i]->GetSpecs() & OBJSPEC_LPAD) && ((Lpad*)obj[i])->GetPadno () == pad) {
			((Lpad*)obj[i])->GetSpec (spec);
			return true;
		}
	return false;
}

DWORD Base::GetGroundMarks (GROUNDMARKSPEC *spec, DWORD n) const
{
	DWORD k = 0;
	for (int pass = 0; pass < 2; pass++) // (roads, then patches)
		for (DWORD i = 0; i < nobj; i++) {
			const GroundMark *gm = dynamic_cast<const GroundMark*> (obj[i]);
			if (!gm || (gm->MarkType () == GROUNDMARK_ROAD) != (pass == 0)) continue;
			for (size_t a = 0; a < gm->Areas ().size (); a++, k++)
				if (spec && k < n) gm->GetSpec ((int)a, spec + k);
		}
	return k;
}

DWORD Base::GetBuildings (BASEBUILDINGSPEC *spec, DWORD n) const
{
	DWORD k = 0;
	for (DWORD i = 0; i < nobj; i++)
		if (obj[i]->GetBuildingSpec (nullptr)) {
			if (spec && k < n) obj[i]->GetBuildingSpec (spec + k), spec[k].index = k;
			k++;
		}
	return k;
}

DWORD Base::GetTrains (TRAINSPEC *spec, DWORD n) const
{
	DWORD k = 0;
	for (DWORD i = 0; i < nobj; i++)
		if (obj[i]->GetTrainSpec (nullptr)) {
			if (spec && k < n) obj[i]->GetTrainSpec (spec + k);
			k++;
		}
	return k;
}

const char *Base::GenericTextureName (LONGLONG id)
{
	for (int i = 0; i < ngenerictex; i++)
		if (generic_tex_id[i] == id) return generic_tex_name[i];
	return nullptr;
}

DWORD Base::GetRunways (RUNWAYSPEC *spec, DWORD n) const
{
	DWORD k = 0;
	for (DWORD i = 0; i < nobj; i++)
		if (obj[i]->GetSpecs() & OBJSPEC_RWY) {
			if (spec && k < n) ((Runway*)obj[i])->GetSpec (spec + k);
			k++;
		}
	return k;
}

void Base::ScanObjectMeshes () const
{
	if (objmsh_valid) return; // done already

	DWORD i, j, k, ng, spec, nvtx, nidx;
	LONGLONG texid;
	bool undersh, groundsh;
	GroupSpec *grp_os = 0, *grp_us = 0; // mesh groups for the meshes compiled from generic primitives (over and under shadows)
	DWORD ngrp_os = 0, ngrp_us = 0;
	nobjmsh_os = nobjmsh_us = nobjmsh_sh = 0;
	bool bshadow = g_pOrbiter->Cfg()->CfgVisualPrm.bShadows;

	for (i = 0; i < nobj; i++) {
		BaseObject *bo = obj[i];
		bo->Activate();
		spec = bo->GetSpecs();
		if (spec & OBJSPEC_EXPORTVERTEX) {
			ng = bo->nGroup();
			for (j = 0; j < ng; j++) {
				if (bo->GetGroupSpec (j, nvtx, nidx, texid, undersh, groundsh)) {
					DWORD &ngrp     = (undersh ? ngrp_us : ngrp_os);
					GroupSpec *&grp = (undersh ? grp_us : grp_os);
					DWORD texidx = GetGenericTextureIdx (texid);
					DWORD flag = GroupFlag (bo, groundsh);
					for (k = 0; k < ngrp; k++) {
						if (grp[k].TexIdx == texidx && grp[k].UsrFlag == flag) {
							grp[k].nVtx += nvtx;
							grp[k].nIdx += nidx;
							break;
						}
					}
					if (k == ngrp) { // a new vertex group
						GroupSpec *tmp = new GroupSpec[ngrp+1]; TRACENEW
						if (ngrp) {
							memcpy (tmp, grp, ngrp*sizeof(GroupSpec));
							delete []grp;
						}
						grp = tmp;
						grp[ngrp].nVtx = nvtx;
						grp[ngrp].nIdx = nidx;
						grp[ngrp].TexIdx = texidx;
						grp[ngrp].UsrFlag = flag;
						ngrp++;
					}
				}
			}
		}
		if (spec & OBJSPEC_EXPORTMESH) {
			if (spec & OBJSPEC_UNDERSHADOW) nobjmsh_us++;
			else                            nobjmsh_os++;
		}
		if (bshadow && (spec & OBJSPEC_EXPORTSHADOWMESH)) nobjmsh_sh++;
	}
	for (i = 0; i < 2; i++) {
		DWORD &ngrp = (i==0 ? ngrp_us : ngrp_os);
		GroupSpec *&grp = (i==0 ? grp_us : grp_os);
		for (j = 0; j < ngrp; j++) {
			grp[j].Vtx = new NTVERTEX[grp[j].nVtx]; TRACENEW
			grp[j].Idx = new WORD[grp[j].nIdx]; TRACENEW
			grp[j].nVtx = 0;
			grp[j].nIdx = 0;
		}
	}
	if (ngrp_os) nobjmsh_os++;
	if (ngrp_us) nobjmsh_us++;
	if (nobjmsh_os) { objmsh_os = new Mesh*[nobjmsh_os]; nobjmsh_os = 0; TRACENEW }
	if (nobjmsh_us) { objmsh_us = new Mesh*[nobjmsh_us]; nobjmsh_us = 0; TRACENEW }
	if (nobjmsh_sh) { objmsh_sh = new Mesh*[nobjmsh_sh]; sh_elev = new double[nobjmsh_sh]; nobjmsh_sh = 0; TRACENEW }

	for (i = 0; i < nobj; i++) {
		BaseObject *bo = obj[i];
		spec = bo->GetSpecs();
		if (spec & OBJSPEC_EXPORTVERTEX) {
			ng = bo->nGroup();
			for (j = 0; j < ng; j++) {
				if (!bo->GetGroupSpec (j, nvtx, nidx, texid, undersh, groundsh)) continue; // [basebuilder] M9 (as the count above: a raised pad has none)
				DWORD &ngrp     = (undersh ? ngrp_us : ngrp_os);
				GroupSpec *&grp = (undersh ? grp_us : grp_os);
				DWORD texidx = GetGenericTextureIdx (texid);
				DWORD flag = GroupFlag (bo, groundsh);
				for (k = 0; k < ngrp; k++) {
					if (grp[k].TexIdx == texidx && grp[k].UsrFlag == flag) break;
				}
				bo->ExportGroup (j, grp[k].Vtx+grp[k].nVtx, grp[k].Idx+grp[k].nIdx, grp[k].nVtx);
				grp[k].nVtx += nvtx;
				grp[k].nIdx += nidx;
			}
		}
		if (spec & OBJSPEC_EXPORTMESH) {
			if (spec & OBJSPEC_UNDERSHADOW) objmsh_us[nobjmsh_us++] = bo->ExportMesh();
			else                            objmsh_os[nobjmsh_os++] = bo->ExportMesh();
		}
		if (bshadow && (spec & OBJSPEC_EXPORTSHADOWMESH)) {
			Mesh *shmsh = bo->ExportShadowMesh (sh_elev[nobjmsh_sh]);
			if (shmsh) objmsh_sh[nobjmsh_sh++] = shmsh;
		}
	}

	for (i = 0; i < 2; i++) {
		DWORD &ngrp = (i==0 ? ngrp_us : ngrp_os);
		if (ngrp) {
			GroupSpec *&grp = (i==0 ? grp_us : grp_os);
			Mesh *mesh = new Mesh; TRACENEW
			if (i==0) genmsh_us = mesh;
			else      genmsh_os = mesh;
			for (j = 0; j < ngrp; j++) {
				DWORD texidx = grp[j].TexIdx;
				int tidx = (texidx != (DWORD)-1 ? mesh->AddTexture (generic_dtex[texidx]) : SPEC_DEFAULT);
				// note: shallow copy - don't delete vertex and index arrays!
				int gidx = mesh->AddGroup (grp[j].Vtx, grp[j].nVtx, grp[j].Idx, grp[j].nIdx, SPEC_DEFAULT, tidx);
				mesh->GetGroup(gidx)->UsrFlag = grp[j].UsrFlag;
				// add night texture
				if (texidx != (DWORD)-1 && generic_ntex[texidx]) {
					tidx = mesh->AddTexture (generic_ntex[texidx]);
					mesh->GetGroup(gidx)->TexIdxEx[0] = tidx;
				}
			}
			delete []grp;
			grp = NULL;
			if (i==0) objmsh_us[nobjmsh_us++] = mesh;
			else      objmsh_os[nobjmsh_os++] = mesh;
		}
	}
	objmsh_valid = true;
}

const std::vector<collision::Hull> &Base::CollisionHulls () const
{
	if (colState == 2) return colHulls;
	if (colState == 1) {
		if (colFuture.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return colHulls;
		ColResult r = colFuture.get();
		colHulls = std::move (r.hulls);
		colParts = r.parts, colMade = r.made;
		colRadius = 0.0;
		for (const collision::Hull &h : colHulls)
			colRadius = std::max (colRadius, h.centre.length() + h.radius);
		LOGOUT ("Collision hulls of base %s: %d from %d parts (%d decomposed)", Name(), (int)colHulls.size(), colParts, colMade);
		colState = 2;
		return colHulls;
	}
	colState = 1;
	const double MIN_HEIGHT = 1.0; // [m] objects lower than this are flat (driven over)
	std::vector<std::vector<convex::Triangle>> parts;
	std::vector<double> partY; // [basebuilder] M8 (each part from its lowest point: see below)
	std::vector<NTVERTEX> vtx;
	std::vector<WORD> idx;
	for (DWORD i = 0; i < nobj; i++) {
		BaseObject *bo = obj[i];
		DWORD spec = bo->GetSpecs();
		if (spec & (OBJSPEC_LPAD | OBJSPEC_RWY | OBJSPEC_UPDATEVERTEX | OBJSPEC_UNDERSHADOW)) continue;
		bo->Activate();
		std::vector<convex::Triangle> tris;
		auto addTris = [&](const NTVERTEX *v, const WORD *ix, DWORD nidx) {
			for (DWORD k = 0; k + 2 < nidx; k += 3)
				tris.push_back ({Vector (v[ix[k]].x, v[ix[k]].y, v[ix[k]].z), Vector (v[ix[k+1]].x, v[ix[k+1]].y, v[ix[k+1]].z),
				                 Vector (v[ix[k+2]].x, v[ix[k+2]].y, v[ix[k+2]].z)});
		};
		if (spec & OBJSPEC_EXPORTVERTEX) {
			for (int j = 0; j < bo->nGroup(); j++) {
				DWORD nvtx, nidx;
				LONGLONG texid;
				bool undersh, groundsh;
				if (!bo->GetGroupSpec (j, nvtx, nidx, texid, undersh, groundsh) || undersh || !nvtx || !nidx) continue;
				vtx.assign (nvtx, NTVERTEX{});
				idx.assign (nidx, 0);
				DWORD ofs = 0;
				bo->ExportGroup (j, vtx.data(), idx.data(), ofs);
				addTris (vtx.data(), idx.data(), nidx);
			}
		}
		if (spec & OBJSPEC_EXPORTMESH) {
			if (Mesh *m = bo->ExportMesh()) {
				bool proxy = collision::HasProxy (*m);
				for (DWORD g = 0; g < m->nGroup(); g++) {
					const GroupSpec *grp = m->GetGroup (g);
					if (!grp || grp->nIdx < 3 || !collision::Collides (grp->UsrFlag, proxy)) continue;
					addTris (grp->Vtx, grp->Idx, grp->nIdx);
				}
			}
		}
		if (tris.empty()) continue;
		double ylo = 1e30, yhi = -1e30;
		for (const convex::Triangle &t : tris)
			for (const Vector *p : {&t.a, &t.b, &t.c}) ylo = std::min (ylo, p->y), yhi = std::max (yhi, p->y);
		if (yhi - ylo < MIN_HEIGHT) continue;
		// [basebuilder] M8: the part cached by its shape from its lowest point (to 0.1 mm),
		// not by its height in the base: levelled ground under another piece moves the
		// base's origin, and with it every part's height, by the change of its ground
		auto q = [](double v) { return std::round (v * 1e4) * 1e-4; };
		for (convex::Triangle &t : tris)
			for (Vector *p : {&t.a, &t.b, &t.c}) p->Set (q (p->x), q (p->y - ylo), q (p->z));
		parts.push_back (std::move (tris));
		partY.push_back (ylo);
	}
	// (the objects' triangles are gathered here: base objects are not
	// thread-safe; their decomposition goes to a worker, or is waited for
	// with a fixed time step: repeatable runs)
	// ([basebuilder] each object's hulls cached by its own triangles: an
	// edited base decomposes only the objects that changed)
	colFuture = std::async (std::launch::async, [parts = std::move (parts), partY = std::move (partY)]() {
		ColResult r;
		r.parts = (int)parts.size ();
		for (size_t i = 0; i < parts.size (); i++) {
			bool cached = false;
			std::vector<collision::Hull> h = collision::TriangleHulls ("base part", { parts[i] }, false, &cached);
			if (!cached) r.made++;
			for (collision::Hull &x : h) x.Translate (Vector (0.0, partY[i], 0.0)), r.hulls.push_back (std::move (x));
		}
		return r;
	});
	if (td.FixedStep() > 0.0) colFuture.wait ();
	return CollisionHulls ();
}

void Base::ReleaseContents ()
{
	DestroyDeviceObjects ();
	if (nobj) {
		for (DWORD i = 0; i < nobj; i++) delete obj[i];
		delete []obj;
		obj = NULL;
		nobj = 0;
	}
	if (objmsh_os) { delete []objmsh_os; objmsh_os = NULL; }
	if (objmsh_us) { delete []objmsh_us; objmsh_us = NULL; }
	if (objmsh_sh) { delete []objmsh_sh; objmsh_sh = NULL; }
	if (sh_elev) { delete []sh_elev; sh_elev = NULL; }
	nobjmsh_os = nobjmsh_us = nobjmsh_sh = 0;
	if (colState == 2) std::vector<collision::Hull> ().swap (colHulls);
}

void Base::AdoptInterimHulls (const Base &old)
{
	if (old.colState != 2 || colState != 0) return;
	colHulls = old.colHulls;
	colRadius = old.colRadius;
}

bool Base::HullsReady (int *parts, int *made) const
{
	CollisionHulls ();
	if (parts) *parts = colParts;
	if (made) *made = colMade;
	return colState == 2;
}

void Base::Update (bool force)
{
	s1->R.Set (rrot);
	s1->R.premul (cbody->s1->R);
	s1->Q.Set (s1->R);
	// WARNING: this should work the other way round: combine the
	// two quaternions and extract grot

	s1->pos.Set (mul (cbody->s1->R, rpos) + cbody->s1->pos);
	s1->vel.Set (mul (cbody->s1->R, rotvel) + cbody->s1->vel);

	// periodically update some secondary parameters
	if (td.SimT1 > sundir_updt || force) {
		sundir = SunDirection();
		double csun = sundir.y;
		sundir_updt = td.SimT1 + (csun < -0.1 ? 50.0 : csun > 0.1 ? 10.0 : 2.0);
	}
}

void Base::Rel_EquPos (const Vector &relpos, double &_lng, double &_lat) const
{
	// (the point of the base's tangent plane, where its objects are drawn,
	// projected to the sphere: exact also near the poles)
	double R = cbody->Size();
	double slng = sin(lng), clng = cos(lng), slat = sin(lat), clat = cos(lat);
	double px = R*clat*clng + relpos.x*slat*clng - relpos.z*slng;
	double py = R*slat      - relpos.x*clat;
	double pz = R*clat*slng + relpos.x*slat*slng + relpos.z*clng;
	_lng = atan2 (pz, px);
	_lat = atan2 (py, hypot (px, pz));
}

bool Base::Paved (double _lng, double _lat) const
{
	if (grades.empty ()) return false;
	// (in its tangent plane: x south, z east; the inverse of Rel_EquPos)
	double R = cbody->Size ();
	double slng = sin (lng), clng = cos (lng), slat = sin (lat), clat = cos (lat);
	Vector p (cos (_lat) * cos (_lng), sin (_lat), cos (_lat) * sin (_lng));
	Vector c (clat * clng, slat, clat * slng);
	if (dotp (p, c) < 0.99) return false; // (some 900 km away at least on Earth)
	double x = R * dotp (p, Vector (slat * clng, -clat, slat * slng));
	double z = R * dotp (p, Vector (-slng, 0.0, clng));
	for (const Grade &g : grades) {
		if (!g.paved) continue;
		double br = g.bearing * RAD;
		double dx = x - g.x, dz = z - g.z;
		double along = -dx * cos (br) + dz * sin (br), across = dx * sin (br) + dz * cos (br);
		if (fabs (along) <= 0.5 * g.len && fabs (across) <= 0.5 * g.wid) return true;
	}
	return false;
}

void Base::Pad_EquPos (DWORD padno, double &_lng, double &_lat) const
{
	_lng = lng;
	_lat = lat;
	if (padno < npad)
		Rel_EquPos (lspec[padno].relpos, _lng, _lat);
}

bool Base::GetGenericTexture (LONGLONG id, SURFHANDLE &daytex, SURFHANDLE &nighttex) const
{
	for (int i = 0; i < ngenerictex; i++)
		if (id == generic_tex_id[i]) {
			daytex   = generic_dtex[i];
			nighttex = generic_ntex[i];
			return true;
		}
	daytex = nighttex = 0;
	return false;
}

DWORD Base::GetGenericTextureIdx (LONGLONG id) const
{
	for (DWORD i = 0; i < ngenerictex; i++)
		if (id == generic_tex_id[i])
			return i;
	return (DWORD)-1;
}

int Base::OccupyPad (Vessel *vessel, int pad, bool forcepad)
{
	int pd;
	DWORD i;

	if (forcepad) {
		if (pad < 0 || pad >= (int)npad) return -1; // ([basebuilder] a pad an edit took away)
		if (lspec[pad].status == 0) padfree--;
		lspec[pad].status = 1;
		lspec[pad].vessel = vessel;
		return pad;
	}
	if (!padfree) return -1;
	if (pad >= 0 && lspec[pad].status == 0) {
		lspec[pad].status = 1;
		lspec[pad].vessel = vessel;
		padfree--;
		return pad;
	}
	// pick random free pad
	pd = (rand()*padfree)/(RAND_MAX+1);
	for (i = 0; i < npad; i++) {
		if (lspec[i].status == 0) {
			if (!pd--) {
				lspec[i].status = 1;
				lspec[i].vessel = vessel;
				padfree--;
				return (int)i;
			}
		}
	}
	// should not get here
	return -1;
}

int Base::OccupyPad (Vessel *vessel, double _lng, double _lat)
{
	const double padrad = 20.0; // landing pad size
	double plng, plat, dist, bdir;
	for (DWORD i = 0; i < npad; i++) {
		Pad_EquPos (i, plng, plat);
		Orthodome (_lng, _lat, plng, plat, dist, bdir);
		dist *= cbody->Size();
		if (dist < padrad) {
			if (lspec[i].status == 0) {
				lspec[i].status = 1;
				lspec[i].vessel = vessel;
				padfree--;
				return (int)i;
			}
		}
	}
	return -1; // failure: pad not free
}

void Base::ClearPad (Vessel *vessel)
{
	for (DWORD i = 0; i < npad; i++)
		if (lspec[i].status && lspec[i].vessel == vessel) {
			lspec[i].status = 0;
			lspec[i].vessel = 0;
			padfree++;
		}
}

int Base::LandedAtPad (const Vessel *vessel) const
{
	for (DWORD i = 0; i < npad; i++)
		if (lspec[i].status == 1 && lspec[i].vessel == vessel)
			return (int)i;
	return -1;
}

int Base::RequestLanding (Vessel *vessel, DWORD &padno)
{
	if (rand() < RAND_MAX/2) return 2; // keep pending
	if (!padfree) return 1;     // deny
	int pd = (rand()*padfree)/(RAND_MAX+1);
	for (DWORD i = 0; i < npad; i++) {
		if (lspec[i].status == 0) {
			if (!pd--) {
				lspec[i].status = 2;
				lspec[i].vessel = vessel;
				padfree--;
				padno = i;
				return 4; // grant clearance
			}
		}
	}
	// should not get here
	return 2;
}

int Base::RequestTakeoff ()
{
	if (rand() < RAND_MAX/2) return 3; // keep pending
	return 5;                   // grant clearance
}

void Base::ReportTakeoff (Vessel *vessel)
{
	for (DWORD i = 0; i < npad; i++) {
		if (lspec[i].status == 1 && lspec[i].vessel == vessel) {
			lspec[i].status = 0;
			lspec[i].vessel = 0;
			padfree++;
		}
	}
}

int Base::ReportTouchdown (VesselBase *vessel, double vlng, double vlat)
{
	double plng, plat, dist, bdir;
	DWORD i, padno = (DWORD)-1;
	// ([basebuilder] the nearest pad within its touch radius: 30 m, further on a pad larger than stock)
	double best = 1e30;
	for (i = 0; i < npad; i++) {
		Pad_EquPos (i, plng, plat);
		Orthodome (vlng, vlat, plng, plat, dist, bdir);
		dist *= cbody->Size();
		if (dist < PadTouchRadius (i) && dist < best) best = dist, padno = i;
	}
	if (padno != (DWORD)-1) {
		if (lspec[padno].status == 0) padfree--;
		// else lspec[padno].vessel->CancelClearance();
		lspec[padno].status = 1;
		lspec[padno].vessel = vessel;
	}
	if (padno != (DWORD)-1 && g_pOrbiter->Cfg()->CfgLogicPrm.bPadRefuel)
		vessel->Refuel();
	// cancel all other requests for this vessel ([basebuilder] also when it
	// is set down off the pads: a pad it held is free)
	for (i = 0; i < npad; i++) {
		if (i == padno) continue;
		if (lspec[i].status && lspec[i].vessel == vessel) {
			lspec[i].status = 0;
			lspec[i].vessel = 0;
			padfree++;
		}
	}
	return (int)padno;
}

double Base::CosSunAlt () const
{
	return (s0->R.m12*s0->pos.x + s0->R.m22*s0->pos.y + s0->R.m32*s0->pos.z) / (-s0->pos.length());
}

double Base::FootprintRadius (bool runways) const
{
	double r = 0.0;
	for (DWORD i = 0; i < nobj; i++) {
		const Vector &p = obj[i]->RelPos();
		r = std::max (r, std::hypot (p.x, p.z));
	}
	for (DWORD i = 0; i < npad; i++)
		r = std::max (r, std::hypot (lspec[i].relpos.x, lspec[i].relpos.z));
	double R = RefPlanet()->Size();
	for (DWORD i = 0; i < nrwy && runways; i++) {
		for (int k = 0; k < 2; k++) {
			double rlng = k ? rwy[i].lng2 : rwy[i].lng1, rlat = k ? rwy[i].lat2 : rwy[i].lat1;
			double c = sin (lat) * sin (rlat) + cos (lat) * cos (rlat) * cos (rlng - lng);
			r = std::max (r, R * acos (std::min (1.0, std::max (-1.0, c))));
		}
	}
	return r;
}
