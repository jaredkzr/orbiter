// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Implementation of class Planet

#define OAPI_IMPLEMENTATION

#include <algorithm>
#include <fstream>
#include <stdio.h>
#include <string.h>
#include "Orbiter.h"
#include "Config.h"
#include "State.h"
#include "Astro.h"
#include "Element.h"
#include "Planet.h"
#include "WorldBases.h"
#include <algorithm>
#include "ProcTerrain.h"
#include "elevmgr.h"
#include "Base.h"
#include "Camera.h"
#include "Log.h"
#include "Util.h"
#include "TerrainDetail.h"
#include "BaseKit.h"
#include "BaseText.h"
#include "GroundScatter.h"
#include "Cities.h"
#include "GroundCull.h"
#include "Sea.h"
#include "Psys.h"

#define UPDMODE_ANALYTIC 0
#define UPDMODE_DYNAMIC  1
#define UPDMODE_CUSTOM   2

using namespace std;

extern Orbiter *g_pOrbiter;
extern TimeData td;
extern Camera *g_camera;
extern PlanetarySystem *g_psys;
extern Vessel *g_focusobj;
extern char DBG_MSG[256];

int patchidx[9] = {0, 1, 2, 3, 5, 13, 37, 137, 501};
// index to the first texture of a given surface patch level

void InterpretEphemeris (double *data, int format, Vector *pos, Vector *vel);


const double OAPI_RAND_MAX = 65536.0;
static DWORD g_seed = 0;

static const DWORD g_rseed[100] = {
	84351070,
  2926063127,
  1629858562,
  3572536693,
  2159564893,
  3047156429,
  1842078683,
  1308321628,
   814556643,
   830780491,
  2930126434,
  1300363200,
  2326471488,
   647994498,
  2997451156,
  1625099663,
  3693721717,
  3666420868,
  2549333297,
  2132676532,
  3864479181,
  3528870375,
  2769869009,
  3513173043,
  2835655763,
  1468752622,
  1244363248,
  1465415222,
  2293851914,
  3122927487,
  1328391121,
  3601313091,
  2439852642,
  1590914112,
  3018244945,
  2347505222,
  1910745930,
  2983143583,
  2668506692,
  3413730546,
  4109611318,
  2244508459,
  3780181997,
   742840970,
  4207980880,
  1165857098,
  1083746293,
  3761282819,
  3166705108,
   586343533,
    50494588,
  3839262532,
   855291486,
  1283005568,
  2840874234,
  1221525592,
  2015302959,
   278232805,
  4244866237,
  2503071213,
  1818902573,
  2214106116,
  1434310685,
  1859319673,
   970447294,
  2490251559,
  3265742850,
  2275572959,
  2751040365,
   897946255,
  1631307479,
  3364370933,
  2924210236,
  1980388489,
  2438805750,
  3411108774,
   254187303,
  2589303007,
   215902868,
  1784021441,
  1309959343,
  3755378407,
    64465306,
  3298321810,
  4169747264,
  4252372356,
  3388135169,
  1884024057,
  2140230752,
   918965512,
  2763778332,
  1374542339,
  4123592090,
  3120859674,
  1769325557,
  3197885688,
  1150824679,
  1889460522,
  4008837039,
  2934889985
  };

inline void oapi_srand (DWORD seed) { g_seed = seed; }
inline DWORD oapi_rand()
{ g_seed = 1103515245*g_seed + 12345; return g_seed >> 16; }

bool Planet::bEnableWind = true;

Planet::Planet (double _mass, double _mean_radius)
: CelestialBody (_mass, _mean_radius)
{
	psys         = 0;
	ncloudtex    = 0;
	cloudtex     = 0;
	nringtex     = 0;
	ringtex      = 0;
	tmgr         = NULL;
	smgr2        = NULL;
	cmgr2        = NULL;
	emgr         = NULL;
	elev_res     = 1.0;
	fog.dens_0 = fog.dens_ref = fog.alt_ref = 0.0;
	nbase        = 0;
	nnav         = 0;
	nobserver    = 0;
	labellist    = 0;
	nlabellist   = 0;
	labelpath    = 0;
	vislimit     = spotlimit = 2e-5;
	horizon_excess = 0.002;
	bb_excess    = 0.0;
	max_patch_level = 1;
	min_cloud_level = 100;
	max_cloud_level = 0;
	minelev      = 0.0;
	maxelev = 0.0;
	AtmInterface = 0;
	atm_attenuationalt = 0.0;
	bHasCloudlayer = false;
	bBrightClouds  = false;
	bCloudMicrotex = false;
	bWaterMicrotex = false;
	bHasRings = false;
	labelLegend = NULL;
	nLabelLegend = 0;
	Setup ();
}

Planet::Planet (char *fname)
: CelestialBody (fname)
{
	int i, n;
	double d;
	char cbuf[256], *pc;

	psys         = 0;
	ncloudtex    = 0;
	cloudtex     = 0;
	nringtex     = 0;
	ringtex      = 0;
	nbase        = 0;
	tmgr         = NULL;
	smgr2        = NULL;
	cmgr2        = NULL;
	emgr         = NULL;
	elev_res     = 1.0;
	fog.dens_0 = fog.dens_ref = fog.alt_ref = 0.0;
	vislimit     = spotlimit = 2e-5;
	horizon_excess = 0.002;
	bb_excess    = 0.0;
	minelev      = 0.0;
	maxelev = 0.0;
	labelLegend  = NULL;
	nLabelLegend = 0;
	ifstream ifs (g_pOrbiter->ConfigPath (fname));
	if (!ifs) return;

	AtmInterface = 0;
	memset (&atm, 0, sizeof(ATMCONST));
	// Check module for atmospheric parameter interface
	if (module) {
		ATMPARAM prm;
		if (module->Version() >= 2 && !((CELBODY2*)module)->LegacyAtmosphereInterface()) {
			ATMOSPHERE *a = ((CELBODY2*)module)->GetAtmosphere();
			if (a) {
				a->clbkConstants (&atm);
				AtmInterface = 4;
			}
		} else if (module->clbkAtmParam (0, &prm)) {
			atm.p0   = prm.p;
			atm.rho0 = prm.rho;
			AtmInterface = 3;
		} else if (modIntf.oplanetAtmPrm) {
			modIntf.oplanetAtmPrm (0, &prm);
			atm.p0   = prm.p;
			atm.rho0 = prm.rho;
			AtmInterface = 2;
		}
	}
	if (!AtmInterface) {
		if (GetItemReal (ifs, "AtmPressure0", atm.p0) && GetItemReal (ifs, "AtmDensity0", atm.rho0))
			AtmInterface = 1; // atmosphere defined via config parameters
	}

	// Override parameters from configuration file
	if (AtmInterface) {
		if (!GetItemReal (ifs, "AtmAltLimit", atm.altlimit) && !atm.altlimit) {
			atm.altlimit = 200e3;
		} else {
			atm_attenuationalt = atm.altlimit;
		}
		GetItemReal (ifs, "AtmAttenuationAlt", atm_attenuationalt);
		if (!GetItemReal (ifs, "AtmHorizonAlt", atm.horizonalt) && !atm.horizonalt)
			atm.horizonalt = atm.altlimit * 0.3;
		if (!GetItemReal (ifs, "AtmGasConstant", atm.R) && !atm.R)
			atm.R = 286.91; // default to air
		if (!GetItemReal (ifs, "AtmGamma", atm.gamma) && !atm.gamma)
			atm.gamma = 1.4;  // default to air
		// partial pressure of oxygen at zero altitude [Pa]: what burns on in
		// the air (a fuel spill, burning wreckage - the Vulkan client's crash
		// fires). Absent: none (a gas constant like air's does not say there
		// is oxygen: Titan's nitrogen has it)
		if (!GetItemReal (ifs, "AtmO2pp", atm.O2pp)) atm.O2pp = 0.0;
		if (!GetItemReal (ifs, "AtmCO2pp", atm.CO2pp)) atm.CO2pp = 0.0;
		if (!GetItemReal (ifs, "AtmHazeExtent", hazerange)) hazerange = 0.1;
		hazerange = max (0.0, min (0.9, hazerange));
		if (!GetItemReal (ifs, "AtmHazeShift", hazeshift)) hazeshift = 0.0;
		if (!GetItemReal (ifs, "AtmHazeDensity", hazedens)) hazedens = 1.0;
		Vector col0;
		if (GetItemVector (ifs, "AtmColor0", col0)) {
			atm.color0.x = col0.x; atm.color0.y = col0.y; atm.color0.z = col0.z;
		}
		if (!GetItemVector (ifs, "AtmHazeColor", hazecol))
			hazecol.Set (atm.color0.x, atm.color0.y, atm.color0.z);

		if (GetItemString (ifs, "AtmFogParam", cbuf)) {
			i = sscanf (cbuf, "%lf%lf%lf", &fog.dens_0, &fog.dens_ref, &fog.alt_ref);
			if (GetItemVector (ifs, "AtmFogColor", col0)) fog.col = MakeVECTOR3 (col0);
			else fog.col = atm.color0;
		}
		if (!GetItemVector (ifs, "AtmTintColor", tintcol))
			tintcol.Set (fog.col.x*0.2, fog.col.y*0.2, fog.col.z*0.2);
	}
	{
		// a gas giant: its own atmosphere model and winds, no solid surface
		auto gg = std::make_unique<GasGiant>();
		if (gg->Load (ifs, atm.R ? atm.R : 3615.0, atm.gamma ? atm.gamma : 1.4, Ggrav * mass / (size * size))) {
			if (!AtmInterface) { // (defaults as for config parameters)
				atm.altlimit = 3000e3, atm.horizonalt = 1000e3;
				atm.R = 3615.0, atm.gamma = 1.4;
			}
			AtmInterface = 5;
			atm.p0 = gg->Pressure1 (), atm.rho0 = gg->Density1 ();
			gasgiant = std::move (gg);
		}
		ifs.clear (); ifs.seekg (0);
	}

	// how what the files say is known, and what the world card tells (WorldCard.h)
	if (GetItemString (ifs, "Estimated", cbuf)) estimated = cbuf;
	if (GetItemString (ifs, "Assumed", cbuf)) assumed = cbuf;
	if (GetItemString (ifs, "Surface", cbuf)) surfaceText = cbuf;
	GetItemReal (ifs, "SurfaceTemp", surfTemp);
	if (GetItemReal (ifs, "AtmTemperature", atmTemp)) atmTempSet = true;

	GetItemReal (ifs, "HorizonExcess", horizon_excess);
	GetItemReal (ifs, "BBExcess", bb_excess);
	if (GetItemReal (ifs, "ShadowDepth", shadowalpha)) {
		shadowalpha = max(0.0, min (1.0, shadowalpha));
	} else {
		shadowalpha = (AtmInterface ? min (0.8, exp (-0.6*atm.rho0)) : 1.0);
		shadowalpha = min (1.0, max (0.1, shadowalpha));
	}
	shadowcol = 1.0-shadowalpha;
	GetItemReal (ifs, "MinElevation", minelev);
	GetItemReal (ifs, "MaxElevation", maxelev);
	GetItemReal (ifs, "ElevationResolution", elev_res);
	{
		ProcTerrain::Params pp;
		if (ProcTerrain::Read (ifs, pp)) proc_ = std::make_unique<ProcTerrain> (pp, size);
	}
	// procedural terrain detail (TerrainDetail.h): its parameters, and
	// whether it is on (not with a graphics client that doesn't draw it)
	{
		TerrainDetail::Overrides &o = detail_cfg;
		GetItemReal (ifs, "TerrainDetail", o.gain);
		GetItemReal (ifs, "TerrainDetailHurst", o.hurst);
		GetItemReal (ifs, "TerrainDetailRidge", o.ridge);
		GetItemReal (ifs, "TerrainDetailFloor", o.floor);
		bool b;
		if (GetItemBool (ifs, "TerrainDetailSea", b)) o.sea = b ? 1.0 : 0.0;
		GetItemReal (ifs, "TerrainDetailCraters", o.craters);
		GetItemReal (ifs, "TerrainDetailCraterDepth", o.craterDepth);
		GetItemReal (ifs, "TerrainDetailCraterFresh", o.craterFresh);
		GetItemReal (ifs, "TerrainDetailPebbles", o.pebbles);
		char sbuf[512]; // (GetItemString's own limit: a long value overran a short buffer, code review m3)
		if (GetItemString (ifs, "TerrainDetailPebbleShape", sbuf)) {
			int sh = TerrainDetail::ShapeByName (sbuf);
			if (sh >= 0) o.pebbleShape = sh;
			else LOGOUT_WARN("Planet %s: unknown TerrainDetailPebbleShape %s", name, sbuf);
		}
		GetItemReal (ifs, "TerrainDetailPebbleAlbedo", o.pebbleAlbedo);
		GetItemReal (ifs, "TerrainDetailMicro", o.micro);
		GetItemReal (ifs, "TerrainDetailGrit", o.grit);
		GetItemReal (ifs, "TerrainDetailPlaya", o.playa);
		GetItemReal (ifs, "TerrainDetailSite", o.site);
		int lvl;
		if (GetItemInt (ifs, "TerrainDetailLevel", lvl)) o.level = lvl;
		detail_on = g_pOrbiter->Cfg()->CfgVisualPrm.bTerrainDetail && !(o.gain == 0.0);
		if (g_pOrbiter->GetGraphicsClient() && !TerrainDetail::clientSupport) detail_on = false;
		if (const char *nd = getenv ("ORBITER_NO_TERRAIN_DETAIL")) // (tests that need the plain elevation data)
			if (*nd && *nd != '0') detail_on = false;
	}

	bHasRings = (GetItemReal (ifs, "RingMinRadius", ringmin) &&
		         GetItemReal (ifs, "RingMaxRadius", ringmax));

	if (!GetItemInt (ifs, "TileFormat", tmgr_version) || tmgr_version < 1 || tmgr_version > 2)
		tmgr_version = 1;
	if (!GetItemInt (ifs, "CloudFormat", cmgr_version) || cmgr_version < 1 || cmgr_version > 2)
		cmgr_version = 1;
	if (!GetItemInt (ifs, "LabelFormat", label_version) || label_version < 1 || label_version > 2)
		label_version = 1;

	if (GetItemInt (ifs, "MaxPatchResolution", i))
		max_patch_level = (DWORD)i;
	else
		max_patch_level = 8;
	max_patch_level = min (max_patch_level, (DWORD)SURF_MAX_PATCHLEVEL2);
	max_patch_level = min (max_patch_level, g_pOrbiter->Cfg()->CfgVisualPrm.PlanetMaxLevel);

	bHasCloudlayer = g_pOrbiter->Cfg()->CfgVisualPrm.bClouds &&
		GetItemInt (ifs, "MinCloudResolution", min_cloud_level) && min_cloud_level >= 1;
	if (bHasCloudlayer) {
		if (!GetItemInt (ifs, "MaxCloudResolution", max_cloud_level))
			max_cloud_level = min (8, (int)max_patch_level);
		if (!GetItemBool (ifs, "BrightenClouds", bBrightClouds))
			bBrightClouds = false;
		if (GetItemString (ifs, "CloudMicrotextureAlt", cbuf) &&
			sscanf (cbuf, "%lf%lf", &cloud_micro_alt0, &cloud_micro_alt1) == 2 &&
			cloud_micro_alt0 >= 0 && cloud_micro_alt1 >= cloud_micro_alt0)
				bCloudMicrotex = true;
		if (!GetItemReal (ifs, "CloudAlt", cloudalt)) cloudalt = size * 0.001;
		if (g_pOrbiter->Cfg()->CfgVisualPrm.bCloudShadows && GetItemReal (ifs, "CloudShadowDepth", d))
			cloudshadowcol = (float)d;
		else
			cloudshadowcol = 1.0f;
		if (GetItemReal (ifs, "CloudRotPeriod", crot_t)) {
			crot_offset = fmod (td.MJD0*86400.0, crot_t) * Pi2/crot_t; // arbitrary reference mjd=0
		} else {
			crot_t = -1.0;
			cloudrot = 0.0;
		}
	} else {
		cloudalt = 0.0;
	}

	if (!GetItemBool (ifs, "SpecularRipple", bWaterMicrotex))
		bWaterMicrotex = false;

	navlist.Read (ifs, this);

	// read surface bases from list
	if (FindLine (ifs, "BEGIN_SURFBASE")) {
		char cbuf[256], *nm, *ps;
		double lng, lat;
		for (;;) {
			if (!ifs.getline (cbuf, 256) || !_strnicmp (cbuf, "END_SURFBASE", 12)) break;
			pc = trim_string (cbuf);
			if (!pc[0]) continue;
			if (!_strnicmp (pc, "DIR", 3)) { // scan folder
				ScanBases (trim_string (pc+3));
			} else {                        // read single base definition
				nm = strtok (trim_string(cbuf), ":");
				ps = strtok (NULL, ";");
				if (nm && strlen(nm) && ps && sscanf (ps, "%lf%lf", &lng, &lat) == 2) {
					Base *base = new Base (nm, this, Rad(lng), Rad(lat)); TRACENEW
					if (!AddBase (base))
						delete base;
					else stockFiles[base->Name ()] = { nm, Rad(lng), Rad(lat) }; // [basebuilder]
				} else {
					LOGOUT_WARN("Parse error in configuration file for %s:\nSyntax error in SURFBASE list. Skipping line.", fname);
				}
			}
		}
	} else { // by default, scan folder 'Config/<pname>/Base'
		sprintf (cbuf, "%s/Base", name.c_str());
		ScanBases (cbuf);
	}

	// old style surface basis list
	if (GetItemInt (ifs, "NumBases", n)) { // link bases as children of the planet
		for (i = 0; i < n; i++) {
			char bstr[10], cbuf[256], nm[128];
			double lng, lat;
			sprintf (bstr, "Base%d", i+1);
			if (GetItemString (ifs, bstr, cbuf) &&
				sscanf (cbuf, "%s%lf%lf", nm, &lng, &lat) == 3) {
				Base *base = new Base (nm, this, Rad(lng), Rad(lat)); TRACENEW
				base->Attach (this);
				base->RegisterVORs (navlist); // [basebuilder] (as Base::Load did)
			}
		}
	}
	nnav = navlist.nNav();

	nobserver = 0;
	if (FindLine (ifs, "BEGIN_OBSERVER")) { // read observer positions
		char cbuf[256], *site, *addr, *equp;
		double lng, lat, alt;
		for (;;) {
			if (!ifs.getline (cbuf, 256) || !_strnicmp (cbuf, "END_OBSERVER", 12)) break;
			site = strtok (trim_string(cbuf), ":");
			addr = strtok (NULL, ":");
			equp = strtok (NULL, ";");
			if (!site || !addr || !equp) continue;
			if (sscanf (equp, "%lf%lf%lf", &lng, &lat, &alt) != 3) continue;
			lng *= RAD, lat *= RAD;
			AddObserverSite (lng, lat, alt, site, addr);
		}
	}

	// read user label list
	labellist = 0;
	nlabellist = 0;
	labelpath = 0;
	if (GetItemString (ifs, "MarkerPath", cbuf)) {
		if (cbuf[strlen(cbuf)-1] != '\\') strcat (cbuf, "\\");
		labelpath = new char[strlen(cbuf)+1]; TRACENEW
		strcpy (labelpath, cbuf);
	}
	//if (label_version <= 1)
		ScanLabelLists (ifs);
	//else
		if (label_version > 1)
		ScanLabelLegend();

	WorldBases::ApplyToPlanet (this); // [basebuilder] the scenario's bases for it, before they are set up
	Setup();
}

Planet::~Planet ()
{
	if (scatterJob.valid ()) scatterJob.wait ();
	int i, j, k;
	DWORD d;

	if (nbase) {
		for (d = 0; d < nbase; d++)
			delete baselist[d];
		delete []baselist;
		baselist = NULL;
	}
	if (nobserver) {
		for (i = 0; i < nobserver; i++) {
			delete []observer[i]->site;
			observer[i]->site = NULL;
			delete observer[i];
		}
		delete []observer;
		observer = NULL;
	}
	if (labellist) {
		delete []labellist;
		labellist = NULL;
		nlabellist = 0;
	}
	if (labelpath) {
		delete []labelpath;
		labelpath = NULL;
	}
	if (nLabelLegend) {
		for (i = 0; i < nLabelLegend; i++) {
			delete []labelLegend[i].name;
			labelLegend[i].name = NULL;
		}
		delete []labelLegend;
		labelLegend = NULL;
	}
	g_pOrbiter->UpdateDeallocationProgress();

	delete emgr;
}

void Planet::ScanBases (char *path)
{
	char cbuf[256], spath[256], *pc, *cut = 0;

	// check for period limiter
	if ((pc = strstr (path, "PERIOD")) != NULL) {
		if (sscanf (pc+6, "%s%s", cbuf, cbuf+128) == 2) {
			double dt;
			if (sscanf (cbuf, "%lf", &dt) == 1 && dt > td.MJD_ref) return;
			if (sscanf (cbuf+128, "%lf", &dt) == 1 && dt < td.MJD_ref) return;
		}
		cut = pc;
	}
	// check for context limiter
	if ((pc = strstr (path, "CONTEXT")) != NULL) {
		if (sscanf (pc+7, "%s", cbuf) == 1) {
			const char *context = g_pOrbiter->PState()->Context();
			if (!context) return;
			if (_stricmp (cbuf, context)) return;
		}
		cut = (cut ? min (cut,pc) : pc);
	}
	if (cut) {
		*cut = '\0';
		trim_string (path);
	}

	sprintf (spath, "%s/dummy", path);
	strcpy (cbuf, g_pOrbiter->ConfigPath(spath));
	fs::path configdir = fs::path(cbuf).parent_path();
	std::error_code ec;
	for (const auto& entry : fs::directory_iterator(configdir, ec)) {
		if (entry.path().extension().string() == ".cfg") {
			ifstream ifs(entry.path());
			if (!ifs) continue;
			do {
				if (!ifs.getline(cbuf, 256)) break;
				pc = trim_string(cbuf);
			} while (!pc[0]);
			if (_strnicmp(pc, "BASE-V2.0", 9)) continue;
			sprintf(spath, "%s\\%s", path, entry.path().stem().string().c_str());
			Base* base = new Base(spath, this); TRACENEW
			if (!AddBase(base))
				delete base;
			else stockFiles[base->Name ()] = { spath, 0.0, 0.0 }; // [basebuilder]
		}
	}
}

bool Planet::AddBase (Base *base)
{
	if (GetBase (base->Name(), true))
		return false;  // a base of this name exists already

	if (scatterJob.valid ()) scatterJob.wait (); // (its thread reads the bases)
	base->Attach (this);
	if (base->FromText ()) Clearing ().Set (base); // [basebuilder] (its pieces clear the ground)

	Base **tmp = new Base*[nbase+1];
	if (nbase) {
		for (DWORD i = 0; i < nbase; i++)
			tmp[i] = baselist[i];
		delete []baselist;
	}
	baselist = tmp;
	baselist[nbase++] = base;
	base->RegisterVORs (navlist); // [basebuilder] (not at construction: a base refused here leaves none behind)
	nnav = navlist.nNav ();
	baseGeneration++;
	return true;
}

bool Planet::RemoveBase (Base *base)
{
	DWORD i;
	if (scatterJob.valid ()) scatterJob.wait (); // (its thread reads the bases)
	for (i = 0; i < nbase && baselist[i] != base; i++);
	if (i == nbase) return false;
	for (DWORD p = 0; p < base->nPad (); p++)
		if (base->PadStatus ((int)p)->status) return false;
	base->UnregisterVORs (navlist); // (the base deletes them)
	nnav = navlist.nNav ();
	for (; i + 1 < nbase; i++) baselist[i] = baselist[i + 1];
	nbase--;
	baseGeneration++;
	delete base;
	return true;
}

bool Planet::ReplaceBase (Base *old, Base *nw)
{
	DWORD i;
	if (scatterJob.valid ()) scatterJob.wait (); // (its thread reads the bases)
	for (i = 0; i < nbase && baselist[i] != old; i++);
	if (i == nbase) return false;
	old->UnregisterVORs (navlist);
	if (nw) {
		nw->Attach (this);
		baselist[i] = nw;
		nw->RegisterVORs (navlist);
	} else {
		for (; i + 1 < nbase; i++) baselist[i] = baselist[i + 1];
		nbase--;
	}
	nnav = navlist.nNav ();
	baseGeneration++;
	return true;
}

void Planet::BaseGround (const Base *old, const Base *nw)
{
	for (const Base *b : { old, nw }) {
		if (!b) continue;
		double lng, lat;
		b->EquPos (lng, lat);
		// (as far as its levelled ground reaches: TerrainDetail::MakeFlat)
		double r = 1.5 * (b->FootprintRadius () + 300.0) + 1000.0;
		if (b->BareEarthRadius () > 0.0) r = std::max (r, b->BareEarthRadius () + b->BareEarthBlend ());
		if (b == nw && old && !terrainEdits.empty () && terrainEdits.back ().lng == lng && terrainEdits.back ().lat == lat) {
			terrainEdits.back ().radius = std::max (terrainEdits.back ().radius, r); // (in the same place: one area)
			continue;
		}
		terrainEdits.push_back ({ lng, lat, r });
	}
	// scatter and buildings made again where the ground changed: where its pieces
	// cleared it and clear it now, and where it is levelled (TerrainDetail::MakeFlat):
	// all its flat's reach when that moved (made, deleted, its footprint radius or
	// bare earth changed), else as far as its pads and graded ground reach
	auto flatReach = [] (const Base *b) {
		double r = 1.5 * (b->FootprintRadius () + 300.0) + 1000.0;
		if (b->BareEarthRadius () > 0.0) r = std::max (r, b->BareEarthRadius () + b->BareEarthBlend ());
		return r;
	};
	auto levelReach = [] (const Base *b) {
		double r = 0.0;
		for (DWORD k = 0; k < b->nPad (); k++) {
			const Vector &p = b->PadStatus ((int)k)->relpos;
			r = std::max (r, std::hypot (p.x, p.z) + std::max (30.0, b->PadReach (k) + 2.0) + 50.0); // (TerrainDetail PAD_R0, PAD_BLEND)
		}
		for (const Base::Grade &g : b->Grades ())
			r = std::max (r, std::hypot (g.x, g.z) + 0.5 * (g.len + g.wid) + 50.0); // (GRADE_BLEND)
		return r;
	};
	bool sameFlat = false;
	if (old && nw) {
		double l0, b0, l1, b1;
		old->EquPos (l0, b0), nw->EquPos (l1, b1);
		sameFlat = l0 == l1 && b0 == b1 && old->FootprintRadius () == nw->FootprintRadius () &&
			old->BareEarthRadius () == nw->BareEarthRadius () && old->BareEarthBlend () == nw->BareEarthBlend () && old->Floating () == nw->Floating ();
	}
	std::vector<std::pair<Vector, double>> redo; // (centre, radius [m])
	auto add = [&redo] (const Vector &c, double r) {
		for (auto &q : redo) if ((q.first - c).length () < 1e-12) { q.second = std::max (q.second, r); return; } // (the same place: one area)
		redo.push_back ({ c, r });
	};
	Vector c;
	double r;
	// [basebuilder] acceptance: an edit that keeps the base's flat makes the ground
	// again only about what changed (footprints, pads, graded ground), not the whole
	// base's reach (kilometres at Cape Canaveral: seconds of scatter and cities)
	std::vector<std::pair<Vector, double>> local;
	bool isLocal = sameFlat && LocalGroundChanges (old, nw, Clearing ().Bounds (old, c, r), nw->FromText (), local);
	if (isLocal) for (auto &q : local) add (q.first, q.second);
	else {
		for (const Base *b : { old, nw }) {
			if (!b) continue;
			double lng, lat;
			b->EquPos (lng, lat);
			add (Vector (cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng)), sameFlat ? levelReach (b) : flatReach (b));
		}
		if (old && Clearing ().Bounds (old, c, r)) add (c, r + CLEAR_GAP);
	}
	if (old) Clearing ().Remove (old);
	if (nw && nw->FromText ()) Clearing ().Set (nw);
	if (!isLocal && nw && Clearing ().Bounds (nw, c, r)) add (c, r + CLEAR_GAP);
	for (auto &q : redo) InvalidateGround (q.first * Size (), q.second);
	if (!emgr) return;
	if (old) {
		emgr->BeginAreaEdit ();
		emgr->RemoveOwner (old);
		emgr->EndAreaEdit ();
	}
	emgr->RebuildBase (old, nw);
}

bool Planet::LocalGroundChanges (const Base *old, const Base *nw, bool oldClears, bool newClears,
	std::vector<std::pair<Vector, double>> &out) const
{
	struct Circle { double x, z, r; };
	std::vector<Circle> ch;
	auto rects = [] (const Base *b, bool clears) {
		std::vector<basekit::Rect> v;
		basetext::Doc d;
		if (clears && basetext::Parse (b->SourceText (), d)) v = basekit::Footprints (d, g_pOrbiter->Kit ());
		return v;
	};
	auto sameRect = [] (const basekit::Rect &a, const basekit::Rect &b) {
		return a.x == b.x && a.z == b.z && a.hx == b.hx && a.hz == b.hz && a.rotDeg == b.rotDeg;
	};
	std::vector<basekit::Rect> r0 = rects (old, oldClears), r1 = rects (nw, newClears);
	for (int pass = 0; pass < 2; pass++) { // (those only in one of them)
		const auto &a = pass ? r1 : r0, &b = pass ? r0 : r1;
		for (const basekit::Rect &x : a) {
			bool found = false;
			for (const basekit::Rect &y : b) if (sameRect (x, y)) { found = true; break; }
			if (found) continue;
			// (a long one - a runway - in pieces along it, each about twice as long as wide)
			basekit::Poly q = basekit::RectPoly (x);
			double cx = 0.25 * (q[0].x + q[1].x + q[2].x + q[3].x), cz = 0.25 * (q[0].z + q[1].z + q[2].z + q[3].z);
			double ax = q[1].x - q[0].x, az = q[1].z - q[0].z, bx = q[2].x - q[1].x, bz = q[2].z - q[1].z;
			if (std::hypot (bx, bz) > std::hypot (ax, az)) std::swap (ax, bx), std::swap (az, bz);
			double len = std::hypot (ax, az), wid = std::hypot (bx, bz);
			int n = std::max (1, (int)std::ceil (len / std::max (2.0 * wid, 100.0)));
			for (int i = 0; i < n; i++) {
				double t = (i + 0.5) / n - 0.5;
				ch.push_back ({ cx + ax * t, cz + az * t, std::hypot (0.5 * len / n, 0.5 * wid) + CLEAR_GAP + CLEAR_MARGIN });
			}
		}
	}
	for (int pass = 0; pass < 2; pass++) { // (pads: TerrainDetail PAD_R0, PAD_BLEND, as levelReach)
		const Base *a = pass ? nw : old, *b = pass ? old : nw;
		for (DWORD i = 0; i < a->nPad (); i++) {
			const Vector &p = a->PadStatus ((int)i)->relpos;
			bool found = false;
			for (DWORD k = 0; k < b->nPad () && !found; k++) {
				const Vector &q = b->PadStatus ((int)k)->relpos;
				found = p.x == q.x && p.z == q.z && a->PadReach (i) == b->PadReach (k);
			}
			if (!found) ch.push_back ({ p.x, p.z, std::max (30.0, a->PadReach (i) + 2.0) + 50.0 });
		}
	}
	for (int pass = 0; pass < 2; pass++) { // (graded ground: GRADE_BLEND)
		const auto &a = pass ? nw->Grades () : old->Grades (), &b = pass ? old->Grades () : nw->Grades ();
		for (const Base::Grade &g : a) {
			bool found = false;
			for (const Base::Grade &h : b)
				if (g.x == h.x && g.z == h.z && g.len == h.len && g.wid == h.wid && g.bearing == h.bearing && g.plane == h.plane &&
					g.level == h.level && g.paved == h.paved && g.layer == h.layer) { found = true; break; }
			if (!found) ch.push_back ({ g.x, g.z, 0.5 * (g.len + g.wid) + 50.0 });
		}
	}
	// (near ones as one area, up to CLUSTER_R: the changes' history keeps 64)
	const double CLUSTER_R = 500.0;
	std::vector<Circle> cl;
	for (const Circle &x : ch) {
		bool merged = false;
		for (Circle &k : cl) {
			double d = std::hypot (x.x - k.x, x.z - k.z);
			if (d + x.r <= k.r) { merged = true; break; }
			if (d + k.r <= x.r) { k = x; merged = true; break; }
			double rr = 0.5 * (k.r + d + x.r);
			if (rr > CLUSTER_R) continue;
			double t = (rr - k.r) / d;
			k.x += (x.x - k.x) * t, k.z += (x.z - k.z) * t, k.r = rr;
			merged = true;
			break;
		}
		if (!merged) cl.push_back (x);
	}
	if (cl.size () > 48) return false; // (too many: the whole base's reach)
	double lng, lat;
	nw->EquPos (lng, lat);
	Vector dir (cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng));
	Vector east (-sin (lng), 0, cos (lng));
	Vector north (-sin (lat) * cos (lng), cos (lat), -sin (lat) * sin (lng));
	double R = Size ();
	out.clear ();
	for (const Circle &k : cl) { // (base frame: x south, z east)
		Vector p = dir + (north * (-k.x) + east * k.z) / R;
		out.push_back ({ p.unit (), k.r });
	}
	return true;
}

std::vector<Planet::TerrainEdit> Planet::TerrainEditsSince (uint32_t gen) const
{
	if (gen >= terrainEdits.size ()) return {};
	return std::vector<TerrainEdit> (terrainEdits.begin () + gen, terrainEdits.end ());
}

void Planet::ScanLabelLists (ifstream &cfg)
{
	int i;
	int nlabellistbuf = 0;
	nlabellist = 0;

	oapi::GraphicsClient::LABELLIST* ll;
	bool scanheader = (labellist == 0); // only need to parse the headers for the initial scan
	ForEach(FILETYPE_MARKER, [&](const fs::directory_entry& entry) {
		char cbuf[256];
		// open marker file
		ifstream ulf(entry.path());

		// read label header
		if (scanheader) {
			if (nlabellist == nlabellistbuf) { // increase buffer
				oapi::GraphicsClient::LABELLIST* tmp = new oapi::GraphicsClient::LABELLIST[nlabellistbuf += 8];
				for (int i = 0; i < nlabellist; i++)
					tmp[i] = labellist[i];
				if (nlabellist) delete[]labellist;
				labellist = tmp;
			}
			ll = labellist + nlabellist;
			ll->name = entry.path().filename().string();
			ll->marker.clear();
			ll->colour = 1;
			ll->shape = 0;
			ll->size = 1.0f;
			ll->distfac = 1.0f;
			ll->active = false;
			ll->flag = 0;
			if (FindLine(ulf, "BEGIN_HEADER")) {
				char item[256], value[256];
				for (;;) {
					if (!ulf.getline(cbuf, 256) || !_strnicmp(cbuf, "END_HEADER", 10)) break;
					sscanf(cbuf, "%s %s", item, value);
					if (!_stricmp(item, "InitialState")) {
						if (!_stricmp(value, "on")) ll->active = true;
					}
					else if (!_stricmp(item, "ColourIdx")) {
						int col;
						sscanf(value, "%d", &col);
						ll->colour = max(0, min(5, col));
					}
					else if (!_stricmp(item, "ShapeIdx")) {
						int shape;
						sscanf(value, "%d", &shape);
						ll->shape = max(0, min(6, shape));
					}
					else if (!_stricmp(item, "Size")) {
						float size;
						sscanf(value, "%f", &size);
						ll->size = max(0.1f, min(2.0f, size));
					}
					else if (!_stricmp(item, "DistanceFactor")) {
						float distfac;
						sscanf(value, "%f", &distfac);
						ll->distfac = max(1e-5f, min(1e3f, distfac));
					}
				}
			}
		}
		else {
			ll = labellist + nlabellist;
		}

		// read label list for active labels, if not already present
		if (ll->active && !ll->marker.size()) {
			int nlistbuf = 0;
			double lng, lat;
			int nl;
			char* pc;
			Vector pos;
			FindLine(ulf, "BEGIN_DATA");
			for (nl = 0;; nl++) {
				if (!ulf.getline(cbuf, 256)) break;
				pc = strtok(cbuf, ":");
				if (!pc || sscanf(pc, "%lf%lf", &lng, &lat) != 2) continue;
				EquatorialToLocal(RAD * lng, RAD * lat, size, pos);
				oapi::GraphicsClient::LABELSPEC ls;
				ls.pos = _V(pos.x, pos.y, pos.z);
				for (i = 0; i < 2; i++) {
					if (pc = strtok(NULL, ":"))
						ls.label[i] = trim_string(pc);
				}
				ll->marker.push_back(ls);
			}
		}
		nlabellist++;

	});
}

void Planet::ScanLabelLegend()
{
	char path[256];
	if (labelpath) strncpy (path, labelpath, 256);
	else           sprintf (path, "%s%s/", g_pOrbiter->Cfg()->CfgDirPrm.ConfigDir, name.c_str());
	strcat (path, "Label.cfg");
	std::ifstream ifs(path);
	while (ifs.good()) {
		char typestr[16], activestr[16], markerstr[16], namebuf[256], *name;
		int r,g,b;
		ifs >> typestr >> activestr >> markerstr >> r >> g >> b;
		if (ifs.good()) {
			ifs.getline(namebuf, 255);
			name = trim_string(namebuf);
			oapi::GraphicsClient::LABELTYPE *tmp = new oapi::GraphicsClient::LABELTYPE[nLabelLegend+1];
			if (nLabelLegend) {
				memcpy(tmp, labelLegend, nLabelLegend*sizeof(oapi::GraphicsClient::LABELTYPE));
				delete []labelLegend;
			}
			labelLegend = tmp;
			labelLegend[nLabelLegend].active = (toupper(activestr[0]) == 'X');
			labelLegend[nLabelLegend].col = RGB(r,g,b);
			labelLegend[nLabelLegend].labelId = typestr[0];
			labelLegend[nLabelLegend].markerId = markerstr[0];
			labelLegend[nLabelLegend].name = new char[strlen(name)+1];
			strcpy(labelLegend[nLabelLegend].name, name);
			nLabelLegend++;
		}
	}
}

void Planet::ActivateLabels(bool activate)
{
}

void Planet::Setup ()
{
	CelestialBody::Setup ();

	if (AtmInterface) {
		atm.C = atm.rho0 * E_grav (mass, size*size) / atm.p0;
		atm.radlimit = atm.altlimit + size;
	}

	bEnableWind = g_pOrbiter->Cfg()->CfgPhysicsPrm.bAtmWind;
	// should be done only once rather than for every planet

	// (and planets with only legacy textures: flat, with the procedural
	// detail; not gas giants)
	if (tmgr_version == 2 || mass < 1e25)
		emgr = new ElevationManager(this);
	for (DWORD i = 0; i < nbase; i++)
		baselist[i]->Setup();
}

const void *Planet::GetParam (DWORD paramtype) const
{
	switch (paramtype) {
	case OBJPRM_PLANET_SURFACEMAXLEVEL:
		return (const void*)&max_patch_level;
	case OBJPRM_PLANET_SURFACERIPPLE:
		return (const void*)&bWaterMicrotex;
	case OBJPRM_PLANET_HAZEEXTENT:
		return (const void*)&hazerange;
	case OBJPRM_PLANET_HAZEDENSITY:
		return (const void*)&hazedens;
	case OBJPRM_PLANET_HAZESHIFT:
		return (const void*)&hazeshift;
	case OBJPRM_PLANET_HAZECOLOUR:
		return (const void*)&hazecol;
	case OBJPRM_PLANET_FOGPARAM:
		return (const void*)&fog;
	case OBJPRM_PLANET_SHADOWCOLOUR:
		return (const void*)&shadowcol;
	case OBJPRM_PLANET_HASCLOUDS:
		return (const void*)&bHasCloudlayer;
	case OBJPRM_PLANET_CLOUDALT:
		return (const void*)&cloudalt;
	case OBJPRM_PLANET_CLOUDROTATION:
		return (const void*)&cloudrot;
	case OBJPRM_PLANET_CLOUDSHADOWCOL:
		return (const void*)&cloudshadowcol;
	case OBJPRM_PLANET_CLOUDMICROTEX:
		return (const void*)&bCloudMicrotex;
	case OBJPRM_PLANET_CLOUDMICROALTMIN:
		return (const void*)&cloud_micro_alt0;
	case OBJPRM_PLANET_CLOUDMICROALTMAX:
		return (const void*)&cloud_micro_alt1;
	case OBJPRM_PLANET_HASRINGS:
		return (const void*)&bHasRings;
	case OBJPRM_PLANET_RINGMINRAD:
		return (const void*)&ringmin;
	case OBJPRM_PLANET_RINGMAXRAD:
		return (const void*)&ringmax;
	case OBJPRM_PLANET_ATTENUATIONALT:
		return (const void*)&atm_attenuationalt;
	case OBJPRM_PLANET_TILEENGINE:
		return (const void*)&tmgr_version;
	case OBJPRM_PLANET_CLOUDTILEENGINE:
		return (const void*)&cmgr_version;
	case OBJPRM_PLANET_LABELENGINE:
		return (const void*)&label_version;
	case OBJPRM_PLANET_ATMTINTCOLOUR:
		return (const void*)&tintcol;
	case OBJPRM_PLANET_CLOUDMAXLEVEL:
		return (const void*)&max_cloud_level;
	case OBJPRM_PLANET_CLOUDOVERSATURATE:
		return (const void*)&bBrightClouds;
	case OBJPRM_PLANET_HORIZONEXCESS:
		return (const void*)&horizon_excess;
	case OBJPRM_PLANET_TILEBBEXCESS:
		return (const void*)&bb_excess;
	case OBJPRM_PLANET_MINELEVATION:
		return (const void*)&minelev;
	case OBJPRM_PLANET_MAXELEVATION:
		return (const void*)&maxelev;
	case OBJPRM_PLANET_ELEVRESOLUTION:
		return (const void*)&elev_res;
	}
	return Body::GetParam (paramtype);
}

void Planet::InitDeviceObjects ()
{
}

void Planet::DestroyDeviceObjects ()
{
	for (DWORD i = 0; i < nbase; i++)
		baselist[i]->DestroyDeviceObjects ();
	CelestialBody::DestroyDeviceObjects ();
}

void Planet::ElToEcliptic (const Elements *el_equ, Elements *el_ecl) const
{
	// this should be done by direct transform rather
	// than going via pos/vel

	Vector pos, vel;
	el_equ->PosVel (pos, vel, 0.0);
	el_ecl->Calculate (mul (GRot(), pos), mul (GRot(), vel), 0.0);
}

void Planet::BeginStateUpdate ()
{
	CelestialBody::BeginStateUpdate();
	for (DWORD i = 0; i < nbase; i++)
		baselist[i]->BeginStateUpdate();
}

void Planet::EndStateUpdate ()
{
	CelestialBody::EndStateUpdate();
	for (DWORD i = 0; i < nbase; i++)
		baselist[i]->EndStateUpdate();
}

void Planet::SyncStateBuffers ()
{
	CelestialBody::SyncStateBuffers ();
	for (DWORD i = 0; i < nbase; i++)
		baselist[i]->SyncStateBuffers ();
}

void Planet::Update (bool force)
{
	if (bHasCloudlayer) {
		if (crot_t > 0)
			cloudrot = fmod (td.SimT1, crot_t) * Pi2/crot_t + crot_offset;
	}

	CelestialBody::Update (force);

	// Update bases
	for (DWORD i = 0; i < nbase; i++)
		baselist[i]->Update (force);

	if (cities::CityMap *cm = citiesMade; cm && g_camera) {
		cm->Age (tmul (GRot(), g_camera->GPos() - GPos()));
		// (a ship on its way to a city, the camera elsewhere: its ground asks for the map)
		if (int s = (int)td.SysT1; s != citiesFor) {
			citiesFor = s;
			for (DWORD i = 0; g_psys && i < g_psys->nVessel (); i++) {
				const Vessel *v = g_psys->GetVessel (i);
				const SurfParam *sp = v == g_focusobj || v->GetStatus () == FLIGHTSTATUS_FREEFLIGHT ? v->GetSurfParam () : nullptr; // (the player's: kept while they look at the map)
				if (sp && sp->ref == this && sp->alt0 < 30e3) cm->AheadNear (sp->lat, sp->lng, 25e3);
			}
		}
	}
}

void Planet::AddObserverSite (double lng, double lat, double alt, char *site, char *addr)
{
	GROUNDOBSERVERSPEC **tmp = new GROUNDOBSERVERSPEC*[nobserver+1]; TRACENEW
	if (nobserver) {
		memcpy (tmp, observer, nobserver*sizeof(GROUNDOBSERVERSPEC*));
		delete []observer;
	}
	observer = tmp;
	observer[nobserver] = new GROUNDOBSERVERSPEC; TRACENEW
	observer[nobserver]->lng = lng;
	observer[nobserver]->lat = lat;
	observer[nobserver]->alt = alt;
	observer[nobserver]->site = new char[strlen(site)+strlen(addr)+2]; TRACENEW
	strcpy (observer[nobserver]->site, site);
	observer[nobserver]->addr = observer[nobserver]->site + (strlen(site)+1);
	strcpy (observer[nobserver]->addr, addr);
	nobserver++;
}

const GROUNDOBSERVERSPEC *Planet::GetGroundObserver (char *site, char *addr) const
{
	for (int i = 0; i < nobserver; i++) {
		if (!_stricmp (site, observer[i]->site) && !_stricmp (addr, observer[i]->addr)) {
			return observer[i];
		}
	}
	return 0;
}

Base *Planet::GetBase (const char *_name, bool ignorecase)
{
	for (DWORD i = 0; i < nbase; i++)
		if (!StrComp (baselist[i]->Name(), _name, ignorecase))
			return baselist[i];
	return 0;
}

const Base *Planet::GetBase (const char *_name, bool ignorecase) const
{
	for (DWORD i = 0; i < nbase; i++)
		if (!StrComp (baselist[i]->Name(), _name, ignorecase))
			return baselist[i];
	return 0;
}

worldcard::Source Planet::SourceOf (const char *what) const
{
	auto in = [&](const std::string &list) { // (words between commas)
		for (size_t i = 0; i < list.size ();) {
			size_t e = std::min (list.find (',', i), list.size ()), a = list.find_first_not_of (" \t", i), b = e;
			while (b > i && isspace ((unsigned char)list[b - 1])) b--;
			if (a < b && !_stricmp (list.substr (a, b - a).c_str (), what)) return true;
			i = e + 1;
		}
		return false;
	};
	return in (assumed) ? worldcard::ASSUMED : in (estimated) ? worldcard::ESTIMATED : worldcard::MEASURED;
}

bool Planet::GetAtmParam (double alt, double lng, double lat, ATMPARAM *prm) const
{
	if (!AtmInterface || alt > atm.altlimit) {
		prm->T = prm->p = prm->rho = 0.0;
		return false;
	} else {
		switch (AtmInterface) {
		case 1:
			prm->T = atmTemp;
			prm->p = atm.p0 * exp (-atm.C * alt);
			prm->rho = prm->p * atm.rho0/atm.p0;
			return true;
		case 2:
			modIntf.oplanetAtmPrm (alt, prm);
			return true;
		case 3:
			module->clbkAtmParam (alt, prm);
			return true;
		case 5:
			gasgiant->AtmParam (alt, prm);
			return true;
		case 4: {
			ATMOSPHERE::PRM_IN prm_in;
			ATMOSPHERE::PRM_OUT prm_out;
			prm_in.alt = alt;
			prm_in.lng = lng;
			prm_in.lat = lat;
			prm_in.flag = ATMOSPHERE::PRM_ALT | ATMOSPHERE::PRM_LNG | ATMOSPHERE::PRM_LAT;

#ifdef UNDEF
// Timing test!!!
static bool do_test=true;
if (do_test && SimT > 10) {
tic();
for (int i = 0; i < 1000; i++) {
	prm_in.alt = 1000e3+i;
	((CELBODY2*)module)->GetAtmosphere()->clbkParams (&prm_in, &prm_out);
}
sprintf (DBG_MSG, "timing=%0.8g", toc());
do_test=false;
}
#endif

			((CELBODY2*)module)->GetAtmosphere()->clbkParams (&prm_in, &prm_out);
			prm->p = prm_out.p;
			prm->rho = prm_out.rho;
			prm->T = prm_out.T;
			} return true;
		default:
			return false;
		}
	}
}

double Planet::Elevation (double lng, double lat) const
{
	if (!emgr) return 0.0;
	double e = emgr->Elevation (lat, lng);
	return e <= NO_GROUND ? 0.0 : e; // (a gas giant off its decks: its mean radius, as without decks)
}

bool Planet::HasGround () const
{
	return !gasgiant || (emgr && emgr->DeckOnly ());
}

double Planet::ElevationUnder (double lng, double lat, double alt) const
{
	if (!emgr) return 0.0;
	double e = emgr->ElevationUnder (lat, lng, alt);
	return e <= NO_GROUND ? 0.0 : e;
}

double Planet::GroundElevation (double lng, double lat) const
{
	if (!emgr) return 0.0;
	double t = emgr->ElevationUnder (lat, lng, -1e30); // (the terrain: no deck)
	double e = emgr->ElevationUnder (lat, lng, t);
	return e <= NO_GROUND ? 0.0 : e;
}

double Planet::TerrainElevation (double lng, double lat) const
{
	if (!emgr) return 0.0;
	double t = emgr->ElevationUnder (lat, lng, -1e30); // (no deck reaches down to it)
	return t <= NO_GROUND ? 0.0 : t;
}

ElevationManager *Planet::DeckGround ()
{
	// (a gas giant's own manager, if it has one - Jupiter's tiles - is made deck-only)
	if (gasgiant && !(emgr && emgr->DeckOnly ())) {
		if (!emgr) emgr = new ElevationManager (this);
		emgr->SetDeckOnly ();
		LOGOUT ("%s: deck-only ground for its floating bases", Name ());
	}
	return emgr;
}

bool Planet::Paved (double lng, double lat) const
{
	// (a base's pads, decks and graded ground: a pad on the Moon is paved too)
	if (emgr && (emgr->DeckElevation (lat, lng) > -1e9 || emgr->DryLand (lat, lng))) return true;
	for (DWORD i = 0; i < nBase (); i++)
		if (GetBase (i)->Paved (lng, lat)) return true;
	return false;
}

Vector Planet::GroundVelocity (double lng, double lat, double alt, int frame)
{
	if (frame < 2 || frame > 3) return Vector(0,0,0); // sanity check

	double vground = Pi2 * (size+alt) * cos(lat) / RotT();
	Vector v(-vground*sin(lng), 0.0, vground*cos(lng));
	if (frame == 2) return v;
	else            return mul (s0->R, v) + s0->vel;
}

// the wind of the planet's layers at altitude alt (surface frame: x east,
// z north), the same everywhere (WindVelocity's, without the gusts; whether
// or not the wind is enabled): a prevailing wind, light at the ground,
// strongest in a jet stream near the tropopause (some 35 m/s at 11 km),
// weaker above it and rising again in the stratosphere, veering with height
// (some 30 degrees within the lowest 1.5 km, then slowly), its direction
// random for the session; and a random wind for each kilometre (+-6 m/s
// each way), interpolated cubically between them. (It was the random
// layers alone, +-25 m/s: no prevailing wind, smoke trails snaked to and
// fro.)
Vector Planet::LayeredWind (double alt) const
{
	Vector wv(0,0,0);
	if (!HasAtmosphere()) return wv;
	int k, dim;
	DWORD r, rnd;
	Vector wv0[4];

	// cubic interpolation
	double alt_km = std::max (alt, 0.0)*1e-3;
	double alt0 = floor(alt_km);
	double mk0, mk1, t, t2, t3, h00, h10, h01, h11;
	t = alt_km-alt0;
	t3 = (t2 = t*t)*t;
	h00 = 2.0*t3 - 3.0*t2 + 1.0;
	h10 = t3 - 2.0*t2 + t;
	h01 = -2.0*t3 + 3.0*t2;
	h11 = t3-t2;
	r = (DWORD)alt0;
	for (k = 0; k < 4; k++) {
		oapi_srand(g_rseed[(r+k)%100]);
		for (dim = 0; dim < 3; dim+=2) {
			rnd = oapi_rand();
			wv0[k].data[dim] = ((double)rnd/OAPI_RAND_MAX-0.5)*12;
		}
	}
	for (dim = 0; dim < 3; dim+=2) {
		mk0 = 0.5 * (wv0[2].data[dim] - wv0[0].data[dim]);
		mk1 = 0.5 * (wv0[3].data[dim] - wv0[1].data[dim]);
		wv.data[dim] = h00*wv0[1].data[dim] + h10*mk0 + h01*wv0[2].data[dim] + h11*mk1;
	}

	// the prevailing wind: speed by altitude [km] (piecewise linear), and
	// its direction (towards which it blows, from east, counterclockwise)
	static const double hk[] = { 0.0, 1.0, 5.0, 11.0, 16.0, 22.0, 35.0, 50.0, 70.0 };
	static const double uk[] = { 5.0, 9.0, 18.0, 35.0, 18.0, 8.0, 15.0, 25.0, 15.0 };
	const int nk = sizeof(hk) / sizeof(hk[0]);
	double u = uk[nk-1];
	for (int i = 0; i < nk-1; i++)
		if (alt_km < hk[i+1]) { u = uk[i] + (uk[i+1] - uk[i]) * (alt_km - hk[i]) / (hk[i+1] - hk[i]); break; }
	oapi_srand (g_rseed[17]);
	double dir0 = (double)oapi_rand() / OAPI_RAND_MAX * Pi2;
	double veer = 30.0*RAD * std::min (alt_km / 1.5, 1.0) + 1.5*RAD * std::max (alt_km - 1.5, 0.0);
	double dir = dir0 - veer; // (veering: turning clockwise with height)
	wv.data[0] += u * cos (dir);
	wv.data[2] += u * sin (dir);
	return wv;
}

Vector Planet::WindVelocity (double lng, double lat, double alt, int frame, WindPrm *prm, double *windspeed)
{
	Vector wv(0,0,0);

	if (gasgiant) {
		// the jets and storms, and gusts: a random perturbation per vessel
		// with the turbulence's rms (vertically half), in two parts with
		// their own correlation times (Ornstein-Uhlenbeck processes, exact
		// for any step: the gusts' strength independent of the frame rate):
		// gusts of some seconds, and the chop of a fraction of one
		double t = (td.MJD1 - 51544.5) * 86400.0;
		wv = gasgiant->Wind (lng, lat, alt, t);
		if (prm) {
			double amp = gasgiant->Turbulence (lng, lat, alt, t);
			const double tauSlow = 2.0, tauFast = 0.25, shareFast = 0.25; // [s], [s], variance
			double tp = td.SimT1, dt = fabs (tp - prm->pert_t);
			if (dt > 10.0) dt = 10.0;
			double aS = exp (-dt / tauSlow), aF = exp (-dt / tauFast);
			double sS = amp * sqrt ((1.0 - shareFast) * (1.0 - aS * aS)), sF = amp * sqrt (shareFast * (1.0 - aF * aF));
			auto gauss = []() {
				double u1 = ((double)rand() + 1.0) / ((double)RAND_MAX + 2.0), u2 = (double)rand() / (double)RAND_MAX;
				return sqrt (-2.0 * log (u1)) * cos (Pi2 * u2);
			};
			for (int dim = 0; dim < 3; dim++) {
				double f = dim == 1 ? 0.5 : 1.0;
				prm->pert_v.data[dim] = aS * prm->pert_v.data[dim] + f * sS * gauss ();
				prm->pert_v2.data[dim] = aF * prm->pert_v2.data[dim] + f * sF * gauss ();
				wv.data[dim] += prm->pert_v.data[dim] + prm->pert_v2.data[dim];
			}
			prm->pert_t = tp;
		}
	} else if (bEnableWind && HasAtmosphere()) {
		wv = LayeredWind (alt);

		// short-term temporal perturbations
		if (prm) {
			static const double corr_length = 1.0;   // should be planet-specific?
			static const double pert_amplitude = 10.0; // should be planet-specific, altitude-specific, etc.
			double tp = td.SimT1;
			double t_dist = fabs(tp-prm->pert_t);
			double corr = 1.0 - min (1.0, t_dist/corr_length);
			for (int dim = 0; dim < 3; dim += 2) {
				double p = ((double)rand()/(double)RAND_MAX - 0.5)*pert_amplitude; // make this a normal distribution
				if (corr)
					p = corr * prm->pert_v.data[dim] + (1.0-corr) * p;
				prm->pert_v.data[dim] = p;
				wv.data[dim] += p;
			}
			prm->pert_t = tp;
		}

#ifdef UNDEF
		double fac1 = alt*1e-3 - alt0;
		double fac0 = 1.0-fac1;
		


		rnd0 = (DWORD)alt0+12345;
		rnd1 = rnd0+1;
		rnd0 = oapi_rand(rnd0); rnd1 = oapi_rand(rnd1);
		for (i = 0; i < 2; i++) {
			rnd0 = oapi_rand(rnd0);
			wva.data[i] = ((double)rnd0/OAPI_RAND_MAX-0.5)*100;
		}
		for (i = 0; i < 2; i++) {
			rnd1 = oapi_rand(rnd1);
			wv.data[i] = wva.data[i]*fac0 + ((double)rnd1/OAPI_RAND_MAX-0.5)*100 * fac1;
		}
#endif

	}

	if (windspeed) *windspeed = wv.length();
	if (frame == 0) return wv;  // surface-local frame

	double slng = sin(lng), clng = cos(lng), slat = sin(lat), clat = cos(lat);
	Vector wv_loc (tmul (Matrix (-slng,0,clng, clat*clng,slat,clat*slng, -slat*clng,clat,-slat*slng), wv));

	switch (frame) {
	case 1: // planet-local
		return wv_loc;
	case 2: // planet-local non-rotating
		return wv_loc + GroundVelocity(lng,lat,alt,2);
	case 3:  // global
		return mul (s0->R, wv_loc + GroundVelocity (lng,lat,alt,2)) + s0->vel;
	default:
		// this should not happen
		return wv;
	}

#ifdef UNDEF
	// arbitrary
	const ns = 5;
	static double a[ns] = {0, 1e3, 2e3, 5e3, 10e3};
	static Vector v[ns] = {
		Vector ((rand1()-0.5)*100,0,(rand1()-0.5)*100),
		Vector ((rand1()-0.5)*100,0,(rand1()-0.5)*100),
		Vector ((rand1()-0.5)*200,0,(rand1()-0.5)*200),
		Vector ((rand1()-0.5)*200,0,(rand1()-0.5)*200),
		Vector ((rand1()-0.5)*200,0,(rand1()-0.5)*200)
	};
	int i;
	for (i = 1; i < ns; i++) {
		if (alt < a[i]) return (v[i-1]*(a[i]-alt) + v[i]*(alt-a[i-1]))/(a[i]-a[i-1]);
	}
	return v[ns-1];
#endif
}

#ifdef UNDEF
void Planet::RegisterModule (char *dllname)
{
	char cbuf[256], funcname[256], *funcp;
	sprintf (cbuf, "Modules\\%s.dll", dllname);
	hMod = LoadLibrary (cbuf);
	if (!hMod) return;
	strcpy (funcname, name); funcp = funcname + strlen(name);

	strcpy (funcp, "_SetPrecision");
	modIntf.oplanetSetPrecision = (OPLANET_SetPrecision)GetProcAddress (hMod, funcname);

	strcpy (funcp, "_Ephemeris");
	modIntf.oplanetEphemeris = (OPLANET_Ephemeris)GetProcAddress (hMod, funcname);

	strcpy (funcp, "_FastEphemeris");
	modIntf.oplanetFastEphemeris = (OPLANET_FastEphemeris)GetProcAddress (hMod, funcname);

	strcpy (funcp, "_AtmPrm");
	modIntf.oplanetAtmPrm = (OPLANET_AtmPrm)GetProcAddress (hMod, funcname);
}

void Planet::ClearModule ()
{
	if (hMod) {
		FreeLibrary (hMod);
		hMod = 0;
	}
	memset (&modIntf, 0, sizeof (modIntf));
}
#endif
// ==============================================================

scatter::GroundScatter *Planet::Scatter () const
{
	if (!scatterInit) {
		ScatterAhead ();
		scatterInit = true;
		auto gs = scatterJob.get ();
		gs->LogNotes ();
		if (gs->Active ()) scatter_ = std::move (gs);
		scatterReady = true;
	}
	return scatter_.get();
}

bool Planet::ScatterAhead () const
{
	if (scatterInit) return true;
	if (!scatterJob.valid ())
		scatterJob = std::async (std::launch::async, [this, bases = scatter::GroundScatter::StockBases (this), gen = BaseGeneration (), detail = emgr ? emgr->Detail () : nullptr] {
			Cities (); // (read here too: 90 ms on Earth)
			if (detail) detail->MakeFlats ();
			return std::make_unique<scatter::GroundScatter> (this, bases, gen);
		});
	return scatterJob.wait_for (std::chrono::seconds (0)) == std::future_status::ready;
}

bool Planet::GroundAhead (double lat, double lng) const
{
	const cities::CityMap *cm = citiesMade;
	if (!cm) {
		if (!ScatterAhead ()) return false; // (it makes the cities)
		cm = citiesMade;
	}
	return !cm || cm->Ahead (lat, lng);
}

scatter::Cover *Planet::GroundCover () const
{
	if (!coverInit) {
		coverInit = true;
		cover_ = std::make_unique<scatter::Cover> (this);
	}
	return cover_.get();
}

bool Planet::StockBaseFile (const std::string &name, StockFile &out) const
{
	auto it = stockFiles.find (name);
	if (it == stockFiles.end ()) return false;
	out = it->second;
	return true;
}

GroundClearing &Planet::Clearing () const
{
	std::call_once (clearingOnce, [this]() { clearing_ = std::make_unique<GroundClearing> (Size ()); });
	return *clearing_;
}

void Planet::InvalidateGround (const Vector &p, double radius)
{
	if (scatter_) scatter_->Invalidate (p, radius);
	if (scatterJob.valid ()) scatterJob.wait ();
	if (cities_) cities_->Invalidate (p, radius);
}

void Planet::ClearScatter (const Vector &p, double radius)
{
	if (scatterJob.valid ()) scatterJob.wait (); // (its thread makes the cities, which read the list)
	scatterClear.push_back ({ p, radius });
	if (scatter_) scatter_->Clear (p, radius);
	if (cities_) cities_->Clear (p, radius);
}

sea::Sea *Planet::GetSea () const
{
	std::call_once (seaOnce, [this]() {
		auto s = std::make_unique<sea::Sea> (this);
		if (s->Active ()) sea_ = std::move (s);
	});
	return sea_.get();
}

GroundCeiling *Planet::Ceiling() const
{
	if (!ceiling) ceiling = std::make_unique<GroundCeiling> (this);
	return ceiling.get();
}

double Planet::SolidElevation (double lat, double lng, int reqlvl, std::vector<ElevationTile> *tilecache, Vector *normal, double under) const
{
	if (sea::Sea *s = GetSea()) {
		sea::Point p = s->At (lat, lng);
		if (p.water) {
			if (normal) *normal = Vector (0, 1, 0);
			return p.seabed;
		}
	}
	return emgr ? emgr->ElevationUnder (lat, lng, under, reqlvl, tilecache, normal) : 0.0;
}

cities::CityMap *Planet::Cities () const
{
	std::call_once (citiesOnce, [this]() {
		auto cm = std::make_unique<cities::CityMap> (this);
		if (cm->Active ()) cities_ = std::move (cm), citiesMade = cities_.get ();
	});
	return cities_.get();
}
