// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#define STRICT 1
#define OAPI_IMPLEMENTATION

#include <cstddef>
#include "Orbiter.h"
#include "Launchpad.h"
#include "Psys.h"
#include "Audio/AudioSystem.h"
#include "BlackHole.h"
#include "Debris.h"
#include "Camera.h"
#include "Pane.h"
#include "Defpanel.h"
#include "Panel2D.h"
#include "Vessel.h"
#include "Select.h"
#include "DlgMgr.h"
#include "Config.h"
#include "cmdline.h"
#include "Script.h"
#include "Util.h"
#include "Log.h"
#include "Dialogs.h"
#include "resource.h"
#include "Mesh.h"
#include "MenuInfoBar.h"
#include "Trajectory.h"
#include "MapView.h"
#include "BuilderView.h" // [basebuilder]
#include "MfdWindow.h"
#include "Relativity.h"
#include "WorldCard.h"
#include "RelTravel.h"
#include "WarpFlight.h"
#include "WarpView.h"
#include "StarTargets.h"
#include "Star.h"
#include "ProcTerrain.h"
#include "Transfer.h"
#include "Replay.h"
#include "TerrainDetail.h"
#include "GroundScatter.h"
#include "Cities.h"
#include "Sea.h"
#include "elevmgr.h"
#include <algorithm>
#include <zlib.h>
#include "DrawAPI.h"
#include "DlgLaunch.h"
#include "LaunchSpawn.h" // [basebuilder] M6
#include "CoreStats.h"
#include "Replay.h"
#include "Audio/AudioSystem.h"

#include "Orbitersdk.h"

using namespace std;

extern Orbiter *g_pOrbiter;
extern TimeData td;
extern PlanetarySystem *g_psys;
extern Camera *g_camera;
extern Pane *g_pane;
extern Vessel *g_focusobj;
extern InputBox *g_input;
extern bool g_bShowGrapple;
extern char DBG_MSG[256];

// ------------------------------------------------------------------------------
// API interface functions
// ------------------------------------------------------------------------------

DLLEXPORT void FormatValue (char *cbuf, int n, double f, int precision)
{
	char *s = FloatStr (f, precision);
	strncpy (cbuf, s, n);
}

DLLEXPORT HINSTANCE oapiGetOrbiterInstance ()
{
	return g_pOrbiter->GetInstance();
}

DLLEXPORT int oapiGetOrbiterVersion ()
{
	return g_pOrbiter->GetVersion();
}

DLLEXPORT const char *oapiGetCmdLine ()
{
	return orbiter::CommandLine::Instance().CmdLine();
}

DLLEXPORT void oapiGetViewportSize (DWORD *w, DWORD *h, DWORD *bpp)
{
	*w = g_pOrbiter->ViewW();
	*h = g_pOrbiter->ViewH();
	if (bpp)
		*bpp = g_pOrbiter->ViewBPP();
}

DLLEXPORT double oapiGetPanelScale ()
{
	return g_pOrbiter->Cfg()->CfgLogicPrm.PanelScale;
}

DLLEXPORT double oapiGetPanel2DScale ()
{
	Panel2D *p = g_pane->GetPanel2D();
	if (p) return p->GetActiveScale();
	else   return 1.0;
}

DLLEXPORT void oapiRegisterModule (oapi::Module *module)
{
	g_pOrbiter->register_module = module;
}

DLLEXPORT OBJHANDLE oapiGetObjectByName (char *name)
{
	return (OBJHANDLE)(g_psys ? g_psys->GetObj (name, true) : 0);
}

DLLEXPORT OBJHANDLE oapiGetObjectByIndex (int index)
{
	return (OBJHANDLE)(g_psys ? g_psys->GetObj (index) : 0);
}

DLLEXPORT DWORD oapiGetObjectCount ()
{
	return (g_psys ? g_psys->nObj() : 0);
}

DLLEXPORT int oapiGetObjectType (OBJHANDLE hObj)
{
	int i;

	Body *body = (Body*)hObj;

	// Try for celestial body
	CelestialBody *cbody = 0;
	try {
		cbody = dynamic_cast<CelestialBody*>(body);
	}
	catch(...) {
		cbody = 0;
	}
	if (cbody) return body->Type();

	// Try for surface base
	Base *base = 0;
	try {
		base = dynamic_cast<Base*>(body);
	}
	catch(...) {
		base = 0;
	}
	if (base) return body->Type();

	// Try for vessel. Here we go through the list of current
	// vessels, to avoid deleted vessels (which may still cast ok)
	for (i = 0; i < g_psys->nVessel(); i++) {
		if (body == g_psys->GetVessel(i))
			return body->Type();
	}
	if (g_psys->isDebris (body)) return OBJTP_DEBRIS;

	return OBJTP_INVALID;
}

DLLEXPORT DWORD oapiGetDebrisCount ()
{
	return (DWORD)g_psys->nDebris();
}

DLLEXPORT OBJHANDLE oapiGetDebrisByIndex (DWORD index)
{
	return index < g_psys->nDebris() ? (OBJHANDLE)g_psys->GetDebris (index) : NULL;
}

DLLEXPORT bool oapiGetDebrisInfo (OBJHANDLE hDebris, DEBRISINFO *info)
{
	if (!info || !g_psys->isDebris ((Body*)hDebris)) return false;
	const Debris *d = (const Debris*)hDebris;
	memset (info, 0, sizeof(DEBRISINFO));
	strncpy (info->name, d->Name(), sizeof(info->name) - 1);
	strncpy (info->source, d->Source().c_str(), sizeof(info->source) - 1);
	info->mass = d->Mass();
	info->size = d->Size();
	info->flags = (d->AtRest() ? DEBRIS_ATREST : 0) | (d->Hidden() ? DEBRIS_HIDDEN : 0) |
		(d->bare && !PlanetarySystem::InSight (d, g_camera, g_focusobj) ? DEBRIS_FAR : 0); // (asked now: the camera may have jumped)
	info->serial = d->Serial();
	info->ngroup = (DWORD)d->nGroup();
	info->created = d->CreatedT();
	info->fuel = d->Fuel();
	info->burn = d->BurnLeft();
	info->temp = d->Temp();
	info->scrape = d->Scrape();
	info->impact = d->Impact();
	info->parts = d->Parts();
	info->hit = d->Hit();
	info->hitT = d->HitT();
	info->hitpos = _V(d->HitPos().x, d->HitPos().y, d->HitPos().z);
	return true;
}

DLLEXPORT DWORD oapiGetSurfaceTouches (OBJHANDLE hObj, SURFACETOUCH *t, DWORD n)
{
	Body *b = (Body*)hObj;
	if (!b || !t || (b->Type () != OBJTP_VESSEL && b->Type () != OBJTP_DEBRIS)) return 0;
	DWORD k = 0;
	auto V = [](const Vector &v) { return _V(v.x, v.y, v.z); };
	for (const VesselBase::Touch &q : ((const VesselBase*)b)->Touches ()) {
		if (k >= n) break;
		t[k++] = { V (q.pos), V (q.n), V (q.slip), q.vn, q.J, q.Jt, q.m, q.id, q.gear };
	}
	return k;
}

DLLEXPORT int oapiGetSurfaceKind (OBJHANDLE hPlanet, double lng, double lat)
{
	Body *b = (Body*)hPlanet;
	if (!b || b->Type () != OBJTP_PLANET) return SURFACE_ROCK;
	return (int)Vessel::SurfaceAt ((const Planet*)b, lng, lat);
}

DLLEXPORT bool oapiGetDebrisWaterState (OBJHANDLE hDebris, WATERSTATE *ws, size_t size)
{
	if (!ws || !g_psys->isDebris ((Body*)hDebris)) return false;
	((const Debris*)hDebris)->GetWaterState (ws, size);
	return true;
}

static bool DebrisGroup (OBJHANDLE hDebris, DWORD i, DEBRISGROUP *grp, bool vtx)
{
	if (!grp || !g_psys->isDebris ((Body*)hDebris)) return false;
	const Debris *d = (const Debris*)hDebris;
	if (i >= d->nGroup()) return false;
	const Debris::Group &g = vtx ? d->Groups()[i] : d->Geom()->Bare()[i];
	// (the mesh only if it is a global one: its textures stay)
	grp->hMesh = (g.mesh && g.mesh->GetName() && g.mesh->GetName()[0]) ? (MESHHANDLE)g.mesh : NULL;
	grp->group = g.group;
	grp->vtx = vtx ? g.vtx.data() : nullptr;
	grp->nvtx = (DWORD)g.tris.size() * 3;
	grp->tri = g.tris.data();
	grp->edge = g.edge.size() == g.tris.size() ? g.edge.data() : nullptr;
	grp->ofs = _V(g.ofs.x, g.ofs.y, g.ofs.z);
	const double *L = g.lin.data; // [parts]
	grp->lin = _M(L[0], L[1], L[2], L[3], L[4], L[5], L[6], L[7], L[8]);
	grp->mesh = g.meshIdx;
	return true;
}

DLLEXPORT bool oapiGetDebrisGroup (OBJHANDLE hDebris, DWORD i, DEBRISGROUP *grp)
{
	return DebrisGroup (hDebris, i, grp, true);
}

DLLEXPORT bool oapiGetDebrisTriangles (OBJHANDLE hDebris, DWORD i, DEBRISGROUP *grp)
{
	return DebrisGroup (hDebris, i, grp, false) && grp->hMesh;
}

struct DebrisHoldRef { std::shared_ptr<const Debris::Geometry> geom; };

DLLEXPORT DEBRISHOLDHANDLE oapiHoldDebris (OBJHANDLE hDebris)
{
	return g_psys->isDebris ((Body*)hDebris) ? new DebrisHoldRef { ((const Debris*)hDebris)->Geom () } : nullptr;
}

DLLEXPORT void oapiReleaseDebris (DEBRISHOLDHANDLE hHold)
{
	delete hHold;
}

DLLEXPORT DWORD oapiGetVesselDamageVersion (OBJHANDLE hVessel)
{
	return ((Vessel*)hVessel)->DamageVersion();
}

DLLEXPORT bool oapiSystemsFailures ()
{
	// (ORBITER_SYSTEMS_FAILURES=1 or 0: on or off whatever the configuration says)
	const char *e = getenv ("ORBITER_SYSTEMS_FAILURES");
	if (e && *e) return atoi (e) != 0;
	return g_pOrbiter->Cfg()->CfgLogicPrm.SystemsFailures != 0;
}

DLLEXPORT DWORD oapiGetVesselHiddenTriangles (OBJHANDLE hVessel, UINT mesh, DWORD grp, BYTE *mask, DWORD ntri)
{
	return ((Vessel*)hVessel)->HiddenTriangles (mesh, grp, mask, ntri);
}

struct PartMapRef { std::shared_ptr<const structure::PartMap> map; };

DLLEXPORT DWORD oapiGetVesselStructureVersion (OBJHANDLE hVessel)
{
	if (!structure::DamageEnabled ()) return 0;
	if (!td.FixedStep () && !((Vessel*)hVessel)->StructureReady ()) return 0; // (being made on a thread: no frame waits for it)
	return ((Vessel*)hVessel)->StructureVersion ();
}

DLLEXPORT PARTMAPHANDLE oapiGetVesselPartMap (OBJHANDLE hVessel)
{
	return new PartMapRef { ((Vessel*)hVessel)->PartMap () };
}

DLLEXPORT void oapiReleasePartMap (PARTMAPHANDLE hMap)
{
	delete hMap;
}

DLLEXPORT int oapiPartMapAt (PARTMAPHANDLE hMap, const VECTOR3 *pos)
{
	return hMap->map->PartAt (Vector (pos->x, pos->y, pos->z));
}

DLLEXPORT const void *oapiGetObjectParam (OBJHANDLE hObj, DWORD paramtype)
{
	switch (((Body*)hObj)->Type()) {
	case OBJTP_VESSEL:
		return ((Vessel*)hObj)->GetParam (paramtype);
	case OBJTP_PLANET:
		return ((Planet*)hObj)->GetParam (paramtype);
	default:
		return ((Body*)hObj)->GetParam (paramtype);
	}
}

DLLEXPORT OBJHANDLE oapiGetVesselByName (char *name)
{
	return (OBJHANDLE)(g_psys ? g_psys->GetVessel (name, true) : 0);
}

DLLEXPORT OBJHANDLE oapiGetVesselByIndex (int index)
{
	if (!g_psys || index < 0 || index >= g_psys->nVessel()) return NULL;
	return (OBJHANDLE)g_psys->GetVessel (index);
}

DLLEXPORT DWORD oapiGetVesselCount ()
{
	return (g_psys ? g_psys->nVessel() : 0);
}

DLLEXPORT bool oapiIsVessel (OBJHANDLE hVessel)
{
	return (g_psys ? g_psys->isVessel ((const Vessel*)hVessel) : false);
}

DLLEXPORT OBJHANDLE oapiGetStationByName (char *name)
{
	static bool bWarning = true;
	if (bWarning) {
		LogOut_Obsolete(__FUNCTION__);
		bWarning = false;
	}
	return 0;
}

DLLEXPORT OBJHANDLE oapiGetStationByIndex (int index)
{
	static bool bWarning = true;
	if (bWarning) {
		LogOut_Obsolete(__FUNCTION__);
		bWarning = false;
	}
	return 0;
}

DLLEXPORT DWORD oapiGetStationCount ()
{
	static bool bWarning = true;
	if (bWarning) {
		LogOut_Obsolete(__FUNCTION__);
		bWarning = false;
	}
	return 0;
}

DLLEXPORT OBJHANDLE oapiGetGbodyByName (char *name)
{
	return (g_psys ? g_psys->GetGravObj (name, true) : 0);
}

DLLEXPORT OBJHANDLE oapiGetGbodyByIndex (int index)
{
	return (g_psys ? g_psys->GetGravObj (index) : 0);
}

DLLEXPORT OBJHANDLE oapiGetLightSource (const VECTOR3 &gpos, double *flux)
{
	if (flux) *flux = 0.0;
	return g_psys ? (OBJHANDLE)g_psys->BrightestStar (MakeVector (gpos), flux) : 0;
}

DLLEXPORT int oapiGetWorldCard (OBJHANDLE hBody, OBJHANDLE hVessel, char *str, int n)
{
	const CelestialBody *b = dynamic_cast<const CelestialBody*> ((const Body*)hBody);
	std::string s;
	for (const worldcard::Row &r : worldcard::Rows (b)) s += r.label + '\t' + r.value + '\t' + worldcard::Name (r.source) + '\n';
	if (const worldcard::Hover h = worldcard::HoverMargin (dynamic_cast<const Vessel*> ((const Body*)hVessel), b); h.ok) s += "Hover margin\t" + worldcard::Text (h) + "\t\n";
	if (str && n > 0) snprintf (str, n, "%s", s.c_str ());
	return (int)s.size ();
}

DLLEXPORT int oapiGetWorldBrief (OBJHANDLE hBody, char *str, int n)
{
	const std::string s (worldcard::Short (dynamic_cast<const CelestialBody*> ((const Body*)hBody)));
	if (str && n > 0) snprintf (str, n, "%s", s.c_str ());
	return (int)s.size ();
}

DLLEXPORT OBJHANDLE oapiGetGbodyParent (OBJHANDLE hBody)
{
	return (OBJHANDLE)((CelestialBody*)hBody)->Primary();
}

DLLEXPORT OBJHANDLE oapiGetGbodyChild (OBJHANDLE hBody, DWORD index)
{
	CelestialBody* cbody = (CelestialBody*)hBody;
	if (index < cbody->nSecondary())
		return (OBJHANDLE)cbody->Secondary(index);
	else
		return NULL;
}

DLLEXPORT DWORD oapiGetGbodyCount ()
{
	return (g_psys ? g_psys->nGrav() : 0);
}

DLLEXPORT OBJHANDLE oapiGetBaseByName (OBJHANDLE hPlanet, char *name)
{
	Body *body = (Body*)hPlanet;
	return (OBJHANDLE)(body->Type() == OBJTP_PLANET ? ((Planet*)hPlanet)->GetBase (name, true) : 0);
}

DLLEXPORT OBJHANDLE oapiGetBaseByIndex (OBJHANDLE hPlanet, int index)
{
	Planet *p = (Planet*)hPlanet;
	if (index < 0 || index >= p->nBase()) return 0;
	return (OBJHANDLE)p->GetBase (index);
}

DLLEXPORT DWORD oapiGetBaseCount (OBJHANDLE hPlanet)
{
	Body *body = (Body*)hPlanet;
	return (body->Type() == OBJTP_PLANET ? ((Planet*)body)->nBase() : 0);
}

DLLEXPORT OBJHANDLE oapiGetBasePlanet (OBJHANDLE hBase)
{
	return (OBJHANDLE)((Base*)hBase)->RefPlanet();
}

DLLEXPORT void oapiGetObjectName (OBJHANDLE hObj, char *name, int n)
{
	strncpy (name, ((Body*)hObj)->Name(), n);
}

DLLEXPORT const char *oapiGetObjectFileName(OBJHANDLE hObj)
{
	return ((Body*)hObj)->FileName();
}

DLLEXPORT OBJHANDLE oapiGetFocusObject ()
{
	return (OBJHANDLE)g_focusobj;
}

DLLEXPORT OBJHANDLE oapiSetFocusObject (OBJHANDLE hVessel)
{
	Body *body = (Body*)hVessel;
	if (body->Type() != OBJTP_VESSEL) return 0;
	return (OBJHANDLE)g_pOrbiter->SetFocusObject ((Vessel*)hVessel);
}

DLLEXPORT VESSEL *oapiGetVesselInterface (OBJHANDLE hVessel)
{
	if (((Body*)hVessel)->Type() != OBJTP_VESSEL) return 0;
	else return ((Vessel*)hVessel)->GetModuleInterface();
}

DLLEXPORT CELBODY *oapiGetCelbodyInterface (OBJHANDLE hBody)
{
	return ((CelestialBody*)hBody)->GetModuleInterface();
}

DLLEXPORT VESSEL *oapiGetFocusInterface ()
{
	return g_focusobj->GetModuleInterface();
}

// (no class configuration: no vessel, instead of terminating Orbiter; from a
// script's thread that also hung or crashed it)
static bool CreatableClass (const char *name, const char *classname)
{
	if (Vessel::ClassExists (classname ? classname : name)) return true;
	LOGOUT_WARN ("oapiCreateVessel: no configuration file for vessel class %s: %s not created", classname ? classname : name, name ? name : "");
	return false;
}

DLLEXPORT OBJHANDLE oapiCreateVessel (const char *name, const char *classname, const VESSELSTATUS &status)
{
	if (!CreatableClass (name, classname)) return NULL;
	Vessel *vessel = new Vessel (g_psys, name, classname, status); TRACENEW
	g_pOrbiter->InsertVessel (vessel);
	return (OBJHANDLE)vessel;
}

DLLEXPORT OBJHANDLE oapiCreateVesselEx (const char *name, const char *classname, const void *status)
{
	if (!CreatableClass (name, classname)) return NULL;
	Vessel *vessel = new Vessel (g_psys, name, classname, status); TRACENEW
	g_pOrbiter->InsertVessel (vessel);
	return (OBJHANDLE)vessel;
}

DLLEXPORT bool oapiDeleteVessel (OBJHANDLE hVessel, OBJHANDLE hAlternativeCameraTarget)
{
	Vessel *vessel = (Vessel*)hVessel;
	if (g_camera->Target() == vessel && hAlternativeCameraTarget)
		g_pOrbiter->SetView ((Body*)hAlternativeCameraTarget, 1);
	vessel->RequestDestruct();
	return true;
}

DLLEXPORT double oapiGetSize (OBJHANDLE hObj)
{
	return ((Body*)hObj)->Size();
}

DLLEXPORT double oapiGetMass (OBJHANDLE hObj)
{
	return ((Body*)hObj)->Mass();
}

DLLEXPORT double oapiGetEmptyMass (OBJHANDLE hVessel)
{
	return ((Vessel*)hVessel)->EmptyMass();
}

DLLEXPORT double oapiGetFuelMass (OBJHANDLE hVessel)
{
	return ((Vessel*)hVessel)->FuelMass();
}

DLLEXPORT double oapiGetMaxFuelMass (OBJHANDLE hVessel)
{
	return (((Vessel*)hVessel)->ntank ? ((Vessel*)hVessel)->tank[0]->maxmass : 0.0);
}

DLLEXPORT double oapiGetPropellantMaxMass (PROPELLANT_HANDLE ph)
{
	return ((TankSpec*)ph)->maxmass;
}

DLLEXPORT double oapiGetPropellantMass (PROPELLANT_HANDLE ph)
{
	return ((TankSpec*)ph)->mass;
}

DLLEXPORT PROPELLANT_HANDLE oapiGetPropellantHandle (OBJHANDLE hVessel, DWORD idx)
{
	Vessel *vessel = (Vessel*)hVessel;
	return (idx < vessel->ntank ? (PROPELLANT_HANDLE)vessel->tank[idx] : 0);
}

DLLEXPORT DOCKHANDLE oapiGetDockHandle (OBJHANDLE hVessel, UINT n)
{
	Vessel *vessel = (Vessel*)hVessel;
	if (n < vessel->nDock()) return (DOCKHANDLE)vessel->GetDockParams(n);
	else return 0;
}

DLLEXPORT OBJHANDLE oapiGetDockStatus (DOCKHANDLE dock)
{
	return (OBJHANDLE)((PortSpec*)dock)->mate;
}

DLLEXPORT int oapiGetTrajectoryEvents (OBJHANDLE hVessel, TRAJECTORYEVENT *ev, int nmax)
{
	trajectory::Predictor *pr = g_pOrbiter->Predictor();
	auto pred = pr ? pr->Latest() : nullptr;
	if (!pred || !pred->complete || (OBJHANDLE)pred->vessel != hVessel) return -1;
	std::vector<const trajectory::Event*> evs;
	for (const auto &e : pred->events) evs.push_back (&e);
	std::stable_sort (evs.begin(), evs.end(), [](const trajectory::Event *a, const trajectory::Event *b) { return a->t < b->t; });
	static const int type[] = { TRAJEVENT_PERIAPSIS, TRAJEVENT_APOAPSIS, TRAJEVENT_SOIENTER, TRAJEVENT_SOIEXIT, TRAJEVENT_IMPACT, TRAJEVENT_CLOSEST };
	for (int i = 0; i < (int)evs.size() && i < nmax && ev; i++) {
		const auto &e = *evs[i];
		ev[i].type = type[e.type];
		ev[i].mjd = td.MJD_ref + Day (e.t);
		ev[i].hRef = (OBJHANDLE)e.ref;
		ev[i].pos = _V(e.r.x, e.r.y, e.r.z);
		ev[i].value = e.value;
		ev[i].speed = e.speed;
		ev[i].node = e.node;
	}
	return (int)evs.size();
}

DLLEXPORT void oapiSetTrajectoryTarget (OBJHANDLE hTarget)
{
	g_pOrbiter->SetPredictTarget ((const Body*)hTarget);
}

DLLEXPORT bool oapiSetMapView (bool on)
{
	MapView *mv = g_pOrbiter->GetMapView();
	if (!mv) return false;
	mv->SetOn (on);
	return true;
}

DLLEXPORT bool oapiSetMapCentre (OBJHANDLE hBody)
{
	MapView *mv = g_pOrbiter->GetMapView();
	if (!mv || !mv->IsOn () || !g_focusobj) return false;
	for (const CelestialBody *c = g_focusobj->ElRef (); c; c = c->Primary ())
		if ((OBJHANDLE)c == hBody) { mv->Centre (c); return true; }
	return false;
}

DLLEXPORT bool oapiGetMapView ()
{
	MapView *mv = g_pOrbiter->GetMapView();
	return mv && mv->IsOn();
}

DLLEXPORT int oapiOpenMFDWindow (int mode)
{
	MfdWindows *mw = g_pOrbiter->GetMfdWindows();
	if (!mw) return -1;
	DlgMfdWindow *w = mw->Open (mode);
	return w ? w->Slot () : -1;
}

DLLEXPORT bool oapiCloseMFDWindow (int slot)
{
	MfdWindows *mw = g_pOrbiter->GetMfdWindows();
	DlgMfdWindow *w = mw ? mw->Window (slot) : nullptr;
	if (!w || !w->IsActive ()) return false;
	w->OnClose ();
	return true;
}

DLLEXPORT bool oapiTransferSearch (OBJHANDLE hVessel, OBJHANDLE hTarget, int objective, double capAlt, double capApo)
{
	Vessel *v = (Vessel*)hVessel;
	Body *t = (Body*)hTarget;
	if (!v || !t || !(t->Type() == OBJTP_PLANET)) return false;
	transfer::Planner *pl = g_pOrbiter->TransferPlanner (v);
	if (!pl) return false;
	pl->settings.target = (const CelestialBody*)t;
	pl->settings.objective = objective;
	pl->settings.capAlt = capAlt;
	pl->settings.capApo = capApo;
	return pl->Search ();
}

DLLEXPORT bool oapiTransferSelect (OBJHANDLE hVessel, double dep, double tof)
{
	transfer::Planner *pl = g_pOrbiter->TransferPlanner ((Vessel*)hVessel, false);
	if (!pl) return false;
	pl->Select (dep, tof);
	return pl->Selected().valid;
}

DLLEXPORT bool oapiTransferMakeNodes (OBJHANDLE hVessel, bool arm)
{
	transfer::Planner *pl = g_pOrbiter->TransferPlanner ((Vessel*)hVessel, false);
	return pl && pl->MakeNodes (arm);
}

DLLEXPORT bool oapiTransferCorrect (OBJHANDLE hVessel)
{
	transfer::Planner *pl = g_pOrbiter->TransferPlanner ((Vessel*)hVessel, false);
	return pl && pl->Correct ();
}

DLLEXPORT bool oapiSetRelDrive (OBJHANDLE hVessel, double accel, bool on)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !g_psys->isVessel (v)) return false;
	return v->SetRelDrive (accel, on);
}

// (false: it cannot go)
static bool Write (const warpflight::Plan &p, WARPPLAN *plan)
{
	memset (plan, 0, sizeof (WARPPLAN));
	if ((plan->why = p.why)) return false;
	plan->time = p.time, plan->distance = p.length, plan->speed = p.top;
	plan->height = p.height, plan->passHeight = p.passHeight, plan->match = p.match, plan->pass = p.toPass, plan->burn = p.burn, plan->bestIn = p.bestIn, plan->bestBurn = p.bestBurn;
	return true;
}

DLLEXPORT bool oapiWarpPlan (OBJHANDLE hVessel, OBJHANDLE hTarget, double prep, double accel, double exhaust, WARPPLAN *plan)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !plan || !g_psys->isVessel (v)) return false;
	return Write (v->Warp ().Ask (dynamic_cast<const CelestialBody*> ((Body*)hTarget), { prep, accel, exhaust }), plan);
}

DLLEXPORT bool oapiWarpPlanAhead (OBJHANDLE hVessel, OBJHANDLE hTarget, double prep, double accel, double exhaust, WARPPLAN *plan)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !plan || !g_psys->isVessel (v)) return false;
	warpflight::Plan p;
	if (!v->Warp ().AskAhead (dynamic_cast<const CelestialBody*> ((Body*)hTarget), { prep, accel, exhaust }, p)) return false;
	Write (p, plan);
	return true;
}

DLLEXPORT const char *oapiWarpEngage (OBJHANDLE hVessel, OBJHANDLE hTarget, double prep, double accel, double exhaust)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !g_psys->isVessel (v)) return "not a ship";
	return v->Warp ().Engage (dynamic_cast<const CelestialBody*> ((Body*)hTarget), { prep, accel, exhaust });
}

DLLEXPORT void oapiWarpDrop (OBJHANDLE hVessel)
{
	Vessel *v = (Vessel*)hVessel;
	if (v && g_psys->isVessel (v) && v->WarpIf ()) v->Warp ().Drop ();
}

DLLEXPORT bool oapiGetWarpState (OBJHANDLE hVessel, WARPSTATE *state)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !state || !g_psys->isVessel (v)) return false;
	memset (state, 0, sizeof (WARPSTATE));
	const warpflight::Drive *d = v->WarpIf ();
	if (!d) return true;
	const CelestialBody *t = d->Target ();
	state->phase = (int)d->Now (), state->target = (OBJHANDLE)t, state->arrived = d->Arrived ();
	state->distance = t ? v->GPos ().dist (t->GPos ()) - t->Size () : 0.0;
	state->timeLeft = d->TimeLeft (), state->speed = d->Speed (), state->progress = d->Progress (), state->strength = d->Strength ();
	state->course = MakeVECTOR3 (d->Carried () ? d->Course () : mul (v->GRot (), Vector (0, 0, 1)));
	return true;
}

DLLEXPORT void oapiSetWarpField (OBJHANDLE hVessel, double field, double radius)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !g_psys->isVessel (v) || (!v->WarpIf () && !(field > 0.0))) return;
	v->Warp ().SetField (std::clamp (field, 0.0, 1.0), radius);
}

DLLEXPORT bool oapiGetWarpField (OBJHANDLE hVessel, double *field, double *radius)
{
	const Vessel *v = (const Vessel*)hVessel;
	if (!v || !g_psys->isVessel (v)) return false;
	const warpflight::Drive *d = v->WarpIf ();
	*field = d ? d->Field () : 0.0, *radius = d ? d->FieldRadius () : 0.0;
	return true;
}

DLLEXPORT void oapiSetWarpLens (const WARPLENS *lens)
{
	warpview::Set (lens);
}

DLLEXPORT bool oapiWarpSeen (VECTOR3 *dir, double dist)
{
	return warpview::Seen (*dir, dist);
}

DLLEXPORT bool oapiWarpPlanBurn (OBJHANDLE hVessel)
{
	Vessel *v = (Vessel*)hVessel;
	return v && g_psys->isVessel (v) && v->Warp ().PlanBurn ();
}

DLLEXPORT bool oapiGetBlackHoleInfo (OBJHANDLE hBody, BLACKHOLEINFO *info)
{
	const Body *b = (const Body*)hBody;
	if (!b || !info || b->Type () != OBJTP_BLACKHOLE) return false;
	const BlackHole *bh = (const BlackHole*)b;
	const kerr::Hole &K = bh->Kerr ();
	info->mass = bh->Mass ();
	info->M = K.M, info->a = K.a;
	info->axis = MakeVECTOR3 (bh->SpinAxis ()), info->ex = MakeVECTOR3 (bh->KerrX ()), info->ey = MakeVECTOR3 (bh->KerrY ());
	info->horizon = K.Horizon (), info->isco = K.ISCO (true), info->photonOrbit = K.PhotonOrbit (true);
	info->strongRange = bh->StrongRange ();
	info->discRate = bh->DiscRate (), info->discOuter = bh->DiscOuter ();
	info->discTempScale = bh->DiscTempScale (), info->discTmax = bh->DiscTmax (), info->discLuminosity = bh->DiscLuminosity ();
	info->discGlow = bh->DiscGlow ();
	info->jets = bh->Jets (), info->jetLength = bh->JetLength () * K.M;
	// (the star orbiting it whose Roche lobe it fills: its disc's donor)
	info->donor = NULL;
	for (size_t k = 0; g_psys && k < g_psys->nStar (); k++) {
		const Star *s = g_psys->GetStar ((int)k);
		if (s->OrbitPrimary () != bh || bh->DiscRate () <= 0.0) continue;
		// (one near filling its lobe (Eggleton 1983): not the S-stars, far out from Sgr A*)
		double q3 = std::cbrt (s->Mass () / bh->Mass ()), lobe = 0.49 * q3 * q3 / (0.6 * q3 * q3 + std::log1p (q3)) * s->GPos ().dist (bh->GPos ());
		if (s->Size () > 0.5 * lobe) { info->donor = (OBJHANDLE)s; break; }
	}
	return true;
}

DLLEXPORT bool oapiGetRelState (OBJHANDLE hVessel, RELSTATE *state)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !state || !g_psys->isVessel (v)) return false;
	memset (state, 0, sizeof (RELSTATE));
	const Vessel::RelDrive &d = v->GetRelDrive ();
	if (d.on) state->flags |= RELSTATE_DRIVE;
	if (v->Relativistic ()) state->flags |= RELSTATE_RELATIVISTIC;
	if (const BlackHole *bh = v->StrongFieldHole ()) {
		state->flags |= RELSTATE_STRONGFIELD;
		BlackHole::Local loc;
		if (bh->LocalState (v->GPos () - bh->GPos (), v->GVel () - bh->GVel (), loc)) {
			state->hole = (OBJHANDLE)bh;
			state->holeR = loc.r;
			state->clockRate = loc.clockRate;
			state->tidal = loc.tidalMax * v->Size ();
			state->hover = loc.canHover ? loc.hover.length () : 0.0;
			state->speedStatic = loc.speedStatic;
			state->insideHorizon = loc.inside;
		}
	}
	if (v->Swallowed ()) state->flags |= RELSTATE_SWALLOWED;
	state->accel = d.accel;
	state->speed = v->GVel ().length ();
	const Vector u (v->ProperVel ());
	state->gamma = relativity::GammaOfU (u);
	if (!state->hole) state->clockRate = 1.0 + relativity::ClockRateMinus1OfU (u.length2 (), RigidBody::Potential (v->GPos ()));
	state->clockOfs = v->ClockOffset ();
	state->shipMJD = td.MJD0 + state->clockOfs / 86400.0;
	return true;
}

DLLEXPORT bool oapiSetShipClock (OBJHANDLE hVessel, double clockOfs)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !g_psys->isVessel (v)) return false;
	v->SetClockOffset (clockOfs);
	return true;
}

DLLEXPORT void oapiSetShipWarp (double warp)
{
	g_pOrbiter->SetShipWarp (warp);
}

DLLEXPORT double oapiGetShipWarp ()
{
	return g_pOrbiter->ShipWarp ();
}

DLLEXPORT int oapiNamedStarCount ()
{
	return (int)startargets::Get ().Stars ().size ();
}

DLLEXPORT bool oapiGetNamedStar (int i, NAMEDSTAR *star)
{
	const startargets::Catalogue &cat = startargets::Get ();
	if (!star || i < 0 || i >= (int)cat.Stars ().size ()) return false;
	const startargets::Star &s = cat.Stars ()[i];
	star->name = s.name.c_str ();
	star->index = (int)s.index;
	star->teff = s.teff;
	star->lum = cat.Luminosity (i);
	star->lumV = s.IsStar () ? std::pow (10.0, -0.4 * (s.mv - 4.83)) : 0.0;
	star->radius = cat.Radius (i);
	Vector x, v;
	cat.State (i, td.SimT0, x, v);
	star->pos = _V(x.x, x.y, x.z), star->vel = _V(v.x, v.y, v.z);
	star->body = NULL;
	// a star of the world (Config/Systems): as the body (its own radius,
	// temperature and luminosity, a binary's member where it is)
	for (size_t k = 0; g_psys && k < g_psys->nStar (); k++) {
		const Star *b = g_psys->GetStar ((int)k);
		if (b->CatalogueIndex () != i) continue;
		star->radius = b->Size ();
		if (b->Teff () > 0.0) star->teff = b->Teff ();
		if (b->Luminosity () > 0.0) {
			if (star->lum > 0.0) star->lumV *= b->Luminosity () / star->lum;
			star->lum = b->Luminosity ();
		}
		const Vector &gp = b->GPos (), &gv = b->GVel ();
		star->pos = _V(gp.x, gp.y, gp.z), star->vel = _V(gv.x, gv.y, gv.z);
		star->body = (OBJHANDLE)b;
		break;
	}
	return true;
}

DLLEXPORT bool oapiRelTripSet (OBJHANDLE hVessel, const RELTRIPSPEC *spec)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !spec || !g_psys->isVessel (v)) return false;
	reltravel::Controller *c = v->RelTrip ();
	reltravel::Settings &rs = c->settings;
	if (spec->arrival >= 0) rs.arrival = std::min (spec->arrival, 2);
	rs.accel = std::clamp (spec->accel, 0.0, reltravel::MAX_ACCEL); // (before the target: a black hole's default altitude by it)
	if (spec->arrival < 0) { // (the target as the pilot chooses it, with the arrival that suits it)
		const int i = spec->hTarget || !spec->star ? -1 : startargets::Get ().Find (spec->star);
		if (!spec->hTarget && i < 0) return false;
		if (spec->hTarget) c->ChooseTarget ((const Body*)spec->hTarget);
		else c->ChooseStar (i);
		rs.fastest = spec->fastest != 0;
		rs.tripTime = std::max (spec->tripTime, 1.0);
		return true;
	}
	if (spec->hTarget || !spec->star) {
		c->SetTarget ((const Body*)spec->hTarget);
		const Body *b = (const Body*)spec->hTarget;
		bool own = b && (b->Type () == OBJTP_BLACKHOLE || (b->Type () == OBJTP_STAR && ((const Star*)b)->CatalogueIndex () >= 0)); // (a default of its own)
		if (!(own && spec->altitude <= 0.0)) rs.altitude = std::max (spec->altitude, 0.0);
	} else {
		int i = startargets::Get ().Find (spec->star);
		if (i < 0) return false;
		c->SetStar (i);
		if (spec->altitude > 0.0) rs.altitude = spec->altitude;
	}
	rs.accel = std::clamp (spec->accel, 0.0, reltravel::MAX_ACCEL);
	rs.fastest = spec->fastest != 0;
	rs.tripTime = std::max (spec->tripTime, 1.0);
	return true;
}

DLLEXPORT bool oapiRelTripEngage (OBJHANDLE hVessel, bool on)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !g_psys->isVessel (v)) return false;
	return v->RelTrip()->Engage (on);
}

DLLEXPORT bool oapiRelTripStop (OBJHANDLE hVessel)
{
	Vessel *v = (Vessel*)hVessel;
	return v && g_psys->isVessel (v) && v->RelTrip()->BringToRest ();
}

DLLEXPORT bool oapiRelTripProfile (OBJHANDLE hVessel, RELTRIPPROFILE *prof)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !prof || !g_psys->isVessel (v)) return false;
	reltravel::Controller *c = v->RelTrip ();
	if (!c->Engaged ()) c->Preview ();
	reltravel::Profile p = c->GetProfile ();
	if (!p.ok) return false;
	double total;
	prof->elapsed = c->Progress (p, total);
	prof->time = p.time, prof->shipTime = p.ship, prof->vmax = p.vmax;
	prof->properDv = p.properDv, prof->usedDv = p.used;
	return true;
}

DLLEXPORT bool oapiRelTripInfo (OBJHANDLE hVessel, RELTRIPINFO *info)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v || !info || !g_psys->isVessel (v)) return false;
	memset (info, 0, sizeof (RELTRIPINFO));
	reltravel::Controller *c = v->RelTrip ();
	const reltravel::Plan &p = c->Engaged () ? c->Current () : c->Preview ();
	info->phase = c->GetPhase ();
	info->planOk = p.ok ? 1 : 0;
	double ts, tt;
	if (c->Remaining (ts, tt)) {
		info->arriveMJD = td.MJD0 + ts / 86400.0;
		info->tripTime = ts, info->shipTime = tt;
	}
	if (p.ok) info->vmax = p.trip.vmax, info->properDv = p.trip.properDv;
	info->attErr = c->AttitudeError ();
	const reltravel::Settings &rs = c->settings;
	info->hTarget = (OBJHANDLE)rs.target, info->arrival = rs.arrival;
	info->altitude = rs.altitude, info->accel = rs.accel;
	info->fastest = rs.fastest ? 1 : 0, info->setTime = rs.tripTime;
	if (rs.star >= 0) strncpy (info->star, c->TargetName ().c_str(), sizeof (info->star) - 1);
	if (c->HasTarget ()) {
		Vector x, vv;
		c->TargetState (td.SimT0, x, vv);
		info->distance = (x - v->GPos ()).length ();
		info->speed = relativity::AddVelocity (-vv, v->GVel ()).length ();
	}
	strncpy (info->message, c->Message ().c_str(), sizeof (info->message) - 1);
	return true;
}

DLLEXPORT bool oapiTransferInfo (OBJHANDLE hVessel, TRANSFERINFO *info)
{
	transfer::Planner *pl = g_pOrbiter->TransferPlanner ((Vessel*)hVessel, false);
	if (!pl || !info) return false;
	memset (info, 0, sizeof (TRANSFERINFO));
	transfer::Status st = pl->GetStatus ();
	info->job = (int)st.job;
	info->progress = st.progress;
	info->serial = st.serial;
	strncpy (info->message, st.message.c_str(), sizeof (info->message) - 1);
	transfer::Solution s = pl->Selected ();
	info->valid = s.valid ? 1 : 0;
	info->dep = s.dep, info->tof = s.tof;
	info->dvEject = s.burnValid ? s.burnDvMag : s.dvEject;
	info->dvCapture = s.dvCapture, info->dvTotal = s.dvTotal;
	info->c3 = s.c3, info->vinfArr = s.vinfArr;
	info->burnMjd = s.burnMjd;
	info->burnDv = _V(s.burnDv.x, s.burnDv.y, s.burnDv.z);
	transfer::Plan p = pl->GetPlan ();
	info->planValid = p.valid ? 1 : 0;
	info->arrMjd = p.arrMjd, info->periAlt = p.periAlt, info->periTarget = p.periTarget, info->incl = p.incl, info->inclMin = p.inclMin;
	for (const auto &n : p.nodes) if (n.role == transfer::ROLE_MCC && n.done) info->nCorrections++;
	double now = td.MJD0;
	for (const auto &n : p.nodes)
		if (n.mjd > now && (!info->nextMjd || n.mjd < info->nextMjd)) info->nextMjd = n.mjd, info->nextRole = n.role;
	transfer::Route r = pl->GetRoute ();
	if (r.valid) info->nFlyby = (int)r.flybys.size (), info->dvFlyby = r.dvFlyby, info->dvDsm = r.dvDsm;
	return true;
}

DLLEXPORT bool oapiTransferSetRoute (OBJHANDLE hVessel, const OBJHANDLE *hFlyby, int nFlyby, const double *minAlt, DWORD flags, int maxRevs, double maxTof)
{
	Vessel *v = (Vessel*)hVessel;
	if (!v) return false;
	transfer::Planner *pl = g_pOrbiter->TransferPlanner (v);
	if (!pl) return false;
	transfer::Settings &s = pl->settings;
	s.flybys.clear (), s.flybyAlt.clear ();
	for (int i = 0; i < nFlyby; i++) {
		Body *b = (Body*)hFlyby[i];
		if (!b || b->Type () != OBJTP_PLANET) return false;
		s.flybys.push_back ((const CelestialBody*)b);
		s.flybyAlt.push_back (minAlt ? minAlt[i] : 0.0);
	}
	s.assists = nFlyby > 0;
	s.dsm = (flags & TRANSFER_ROUTE_DSM) != 0;
	s.maxRevs = std::clamp (maxRevs, 0, 3);
	s.maxTof = maxTof;
	return true;
}

DLLEXPORT int oapiTransferFlyby (OBJHANDLE hVessel, int i, TRANSFERFLYBY *f)
{
	transfer::Planner *pl = g_pOrbiter->TransferPlanner ((Vessel*)hVessel, false);
	if (!pl) return 0;
	transfer::Route r = pl->GetRoute ();
	if (!r.valid) return 0;
	if (f && i >= 0 && i < (int)r.flybys.size ()) {
		const transfer::RouteFlyby &fb = r.flybys[i];
		memset (f, 0, sizeof (TRANSFERFLYBY));
		f->hBody = (OBJHANDLE)fb.body;
		f->mjd = fb.mjd, f->alt = fb.alt, f->minAlt = fb.minAlt, f->turn = fb.turn;
		f->vinfIn = fb.vinfIn, f->vinfOut = fb.vinfOut, f->dv = fb.dv + fb.dvTurn;
		transfer::Plan p = pl->GetPlan ();
		if (p.valid && i < (int)p.flybys.size ()) f->predMjd = p.flybys[i].mjd, f->predAlt = p.flybys[i].alt;
	}
	return (int)r.flybys.size ();
}

DLLEXPORT bool oapiTransferSuggest (OBJHANDLE hVessel)
{
	transfer::Planner *pl = g_pOrbiter->TransferPlanner ((Vessel*)hVessel, false);
	return pl && pl->settings.target && pl->Suggest ();
}

DLLEXPORT bool oapiTransferUseSuggestion (OBJHANDLE hVessel, int i)
{
	transfer::Planner *pl = g_pOrbiter->TransferPlanner ((Vessel*)hVessel, false);
	return pl && pl->UseSuggestion (i);
}

DLLEXPORT int oapiTransferSuggestion (OBJHANDLE hVessel, int i, TRANSFERSUGGESTION *s)
{
	transfer::Planner *pl = g_pOrbiter->TransferPlanner ((Vessel*)hVessel, false);
	if (!pl) return 0;
	std::vector<transfer::Suggestion> sg = pl->Suggestions ();
	if (s && i >= 0 && i < (int)sg.size ()) {
		memset (s, 0, sizeof (TRANSFERSUGGESTION));
		for (size_t k = 0; k < sg[i].flybys.size () && k < 6; k++) s->hFlyby[s->nFlyby++] = (OBJHANDLE)sg[i].flybys[k];
		s->dv = sg[i].dv, s->dep = sg[i].dep, s->tof = sg[i].tof;
	}
	return (int)sg.size ();
}

DLLEXPORT int oapiTransferLaunch (OBJHANDLE hVessel, int i, TRANSFERLAUNCH *l)
{
	transfer::Planner *pl = g_pOrbiter->TransferPlanner ((Vessel*)hVessel, false);
	if (!pl) return 0;
	transfer::LaunchPlan lp = pl->Launch ();
	if (l && i >= 0 && i < (int)lp.opp.size()) {
		const transfer::LaunchOpportunity &o = lp.opp[i];
		l->launchMjd = o.launchMjd, l->azimuth = o.azimuth, l->incl = o.incl, l->insMjd = o.insMjd;
		l->rIns = _V(o.rIns.x, o.rIns.y, o.rIns.z), l->vIns = _V(o.vIns.x, o.vIns.y, o.vIns.z);
		l->burnMjd = o.burnMjd, l->burnDv = _V(o.burnDv.x, o.burnDv.y, o.burnDv.z);
		l->dvEject = o.dvEject, l->dvPenalty = o.dvPenalty, l->dvTotal = o.dvTotal, l->tof = o.tof;
		l->selected = (i == lp.sel) ? 1 : 0;
	}
	return (int)lp.opp.size();
}

DLLEXPORT int oapiGetMFDWindowMode (int slot)
{
	MfdWindows *mw = g_pOrbiter->GetMfdWindows();
	DlgMfdWindow *w = mw ? mw->Window (slot) : nullptr;
	return (w && w->IsActive ()) ? w->Mode () : MFD_NONE;
}

DLLEXPORT bool oapiSetReplay (bool on)
{
	Replay *r = g_pOrbiter->GetReplay();
	if (!r) return false;
	if (on) return r->Active() || r->Enter();
	r->Exit();
	return true;
}

DLLEXPORT bool oapiGetReplay (double *mjd0, double *mjd1, double *mjd)
{
	Replay *r = g_pOrbiter->GetReplay();
	if (!r || !r->Active()) return false;
	if (mjd0) *mjd0 = td.MJD_ref + Day (r->Start());
	if (mjd1) *mjd1 = td.MJD_ref + Day (r->End());
	if (mjd) *mjd = td.MJD_ref + Day (r->Time());
	return true;
}

DLLEXPORT void oapiReplayExport (double mjd0, double mjd1, int fps)
{
	Replay *r = g_pOrbiter->GetReplay();
	if (r) r->Export ((mjd0 - td.MJD_ref) * 86400.0, (mjd1 - td.MJD_ref) * 86400.0, fps);
}

DLLEXPORT void oapiReplayCameraKey ()
{
	if (Replay *r = g_pOrbiter->GetReplay()) r->AddCameraKey ();
}

DLLEXPORT void oapiReplayCinematic (bool on)
{
	if (Replay *r = g_pOrbiter->GetReplay()) r->SetCinematic (on);
}

DLLEXPORT void oapiReplaySeek (double mjd)
{
	Replay *r = g_pOrbiter->GetReplay();
	if (!r || !r->Active()) return;
	r->SetPlaying (false);
	r->Seek ((mjd - td.MJD_ref) * 86400.0);
	r->ShowNow ();
}

DLLEXPORT bool oapiSetRecorder (bool on, const char *name)
{
	int st = g_pOrbiter->RecorderStatus ();
	if (st == 2) return false;            // (a playback runs)
	if ((st == 1) == on) return true;     // (as asked already)
	return g_pOrbiter->ToggleRecorder (true, false, name) && (g_pOrbiter->RecorderStatus () == 1) == on;
}

DLLEXPORT void oapiSetAutoCapture(DOCKHANDLE hDock, bool enable)
{
	((PortSpec*)hDock)->autodock = enable;
}

DLLEXPORT OBJHANDLE oapiGetDockOwner(DOCKHANDLE hDock)
{
	return (OBJHANDLE)((PortSpec*)hDock)->owner;
}

DLLEXPORT void oapiSetEmptyMass (OBJHANDLE hVessel, double mass)
{
	if ((Vessel*)hVessel) ((Vessel*)hVessel)->SetEmptyMass (mass);
}

DLLEXPORT void oapiGetGlobalPos (OBJHANDLE hObj, VECTOR3 *pos)
{
	if (((Body*)hObj)->s0) {
		Vector gp(((Body*)hObj)->GPos());
		pos->x = gp.x, pos->y = gp.y, pos->z = gp.z;
	}
}

DLLEXPORT void oapiGetGlobalVel (OBJHANDLE hObj, VECTOR3 *vel)
{
	if (((Body*)hObj)->s0) {
		Vector gv(((Body*)hObj)->GVel());
		vel->x = gv.x, vel->y = gv.y, vel->z = gv.z;
	}
}

extern double g_coreStepTimes[3];
DLLEXPORT void oapiGetCoreStepTimes (double *t)
{
	for (int i = 0; i < 3; i++) t[i] = g_coreStepTimes[i];
}

DLLEXPORT int oapiGetCoreStats (const char **name, double *value, int nmax)
{
	int n = 0;
	auto put = [&](const char *s, double v) { if (n < nmax) name[n] = s, value[n++] = v; };
	for (int i = 0; i < corestats::NPART; i++) put (corestats::NAME[i], corestats::total[i]);
	// (damaged vessels, near or far: their parts lost, the hulls left that are looked for in the ground)
	double damaged = 0.0, lost = 0.0, hulls = 0.0, moving = 0.0;
	if (g_psys)
		for (DWORD i = 0; i < g_psys->nVessel (); i++) {
			const Vessel *v = g_psys->GetVessel (i);
			if (v->GetStatus () != FLIGHTSTATUS_LANDED) moving++;
			const size_t k = v->PartsLost ();
			if (k) damaged++, lost += (double)k;
			if (v->Altitude () < 1e4) hulls += (double)v->GroundHulls ();
		}
	put ("#damaged", damaged), put ("#partslost", lost), put ("#groundhulls", hulls), put ("#moving", moving);
	for (int i = 0; i < corestats::NCOUNT; i++) put (corestats::COUNTNAME[i], corestats::count[i]);
	put ("#replay", g_pOrbiter && g_pOrbiter->GetReplay () ? (double)g_pOrbiter->GetReplay ()->Frames () : 0.0);
	put ("#voices", g_pOrbiter && g_pOrbiter->Audio () ? (double)g_pOrbiter->Audio ()->GetWorld ().Voices () : 0.0);
	return n;
}

DLLEXPORT void oapiGetGlobalOrigin (VECTOR3 *origin)
{
	Vector o = g_psys ? g_psys->Origin () : Vector ();
	origin->x = o.x, origin->y = o.y, origin->z = o.z;
}

DLLEXPORT double oapiGetObservedPos (OBJHANDLE hObj, const VECTOR3 &obsPos, const VECTOR3 &obsVel, VECTOR3 *pos)
{
	const Body *b = (const Body*)hObj;
	Vector p (b->GPos ()), v (b->GVel ()), o (obsPos.x, obsPos.y, obsPos.z), vo (obsVel.x, obsVel.y, obsVel.z), pe;
	*pos = _V(p.x, p.y, p.z);
	if (!b->s0) return 0.0;
	const CelestialBody *par = b->ElRef ();
	Vector pp, vp;
	if (par && par != b) pp = par->GPos (), vp = par->GVel ();
	else par = nullptr;
	double dt = relativity::EmissionPos (p, v, par ? &pp : nullptr, par ? &vp : nullptr, o, pe);
	if (vo.length () < REL_VIEW_BETA * relativity::C) {
		// (slow: the observer's frame, first order; only what moves at
		// relativistic speeds relative to it)
		double br = (v - vo).length () / relativity::C, f = std::clamp ((br - 2e-4) / 6e-4, 0.0, 1.0);
		pe = p + (pe + vo * dt - p) * (f * f * (3.0 - 2.0 * f));
	}
	*pos = _V(pe.x, pe.y, pe.z);
	return dt;
}

DLLEXPORT void oapiGetFocusGlobalPos (VECTOR3 *pos)
{
	Vector gp(g_focusobj->GPos());
	pos->x = gp.x, pos->y = gp.y, pos->z = gp.z;
}

DLLEXPORT void oapiGetFocusGlobalVel (VECTOR3 *vel)
{
	Vector gv(g_focusobj->GVel());
	vel->x = gv.x, vel->y = gv.y, vel->z = gv.z;
}

DLLEXPORT void oapiGetRelativePos (OBJHANDLE hObj, OBJHANDLE hRef, VECTOR3 *pos)
{
	if (((Body*)hObj)->s0 && ((Body*)hRef)->s0) {
		Vector dp(((Body*)hObj)->GPos()-((Body*)hRef)->GPos());
		pos->x = dp.x, pos->y = dp.y, pos->z = dp.z;
	}
}

DLLEXPORT void oapiGetRelativeVel (OBJHANDLE hObj, OBJHANDLE hRef, VECTOR3 *vel)
{
	if (((Body*)hObj)->s0 && ((Body*)hRef)->s0) {
		Vector dv(((Body*)hObj)->GVel() - ((Body*)hRef)->GVel());
		vel->x = dv.x, vel->y = dv.y, vel->z = dv.z;
	}
}

DLLEXPORT void oapiGetFocusRelativePos (OBJHANDLE hRef, VECTOR3 *pos)
{
	if (((Body*)hRef)->s0) {
		Vector dp(g_focusobj->GPos() - ((Body*)hRef)->GPos());
		pos->x = dp.x, pos->y = dp.y, pos->z = dp.z;
	}
}

DLLEXPORT void oapiGetFocusRelativeVel (OBJHANDLE hRef, VECTOR3 *vel)
{
	if (((Body*)hRef)->s0) {
		Vector dv(g_focusobj->GVel() - ((Body*)hRef)->GVel());
		vel->x = dv.x, vel->y = dv.y, vel->z = dv.z;
	}
}

DLLEXPORT void oapiGetBarycentre (OBJHANDLE hObj, VECTOR3 *bary)
{
	if (((Body*)hObj)->s0) {
		Vector b(((CelestialBody*)hObj)->Barycentre());
		bary->x = b.x, bary->y = b.y, bary->z = b.z;
	}
}

DLLEXPORT void oapiGetRotationMatrix (OBJHANDLE hObj, MATRIX3 *mat)
{
	if (((Body*)hObj)->s0) {
		const Matrix& m = ((Body*)hObj)->GRot();
		for (int i = 0; i < 9; i++) mat->data[i] = m.data[i];
	}
}

DLLEXPORT void oapiGlobalToLocal (OBJHANDLE hObj, const VECTOR3 *glob, VECTOR3 *loc)
{
	if (((Body*)hObj)->s0) {
		Vector vloc;
		((Body*)hObj)->GlobalToLocal(Vector(glob->x, glob->y, glob->z), vloc);
		loc->x = vloc.x, loc->y = vloc.y, loc->z = vloc.z;
	}
}

DLLEXPORT void oapiLocalToGlobal (OBJHANDLE hObj, const VECTOR3 *loc, VECTOR3 *glob)
{
	if (((Body*)hObj)->s0) {
		Vector vglob;
		((Body*)hObj)->LocalToGlobal(Vector(loc->x, loc->y, loc->z), vglob);
		glob->x = vglob.x, glob->y = vglob.y, glob->z = vglob.z;
	}
}

DLLEXPORT void oapiEquToLocal (OBJHANDLE hObj, double lng, double lat, double rad, VECTOR3 *loc)
{
	if (((Body*)hObj)->s0) {
		Vector vloc;
		((Body*)hObj)->EquatorialToLocal(lng, lat, rad, vloc);
		loc->x = vloc.x, loc->y = vloc.y, loc->z = vloc.z;
	}
}

DLLEXPORT void oapiLocalToEqu (OBJHANDLE hObj, const VECTOR3 &loc, double *lng, double *lat, double *rad)
{
	if (((Body*)hObj)->s0) {
		Vector vloc(loc.x, loc.y, loc.z);
		((Body*)hObj)->LocalToEquatorial(vloc, *lng, *lat, *rad);
	}
}

DLLEXPORT void oapiEquToGlobal (OBJHANDLE hObj, double lng, double lat, double rad, VECTOR3 *glob)
{
	if (((Body*)hObj)->s0) {
		Vector vglob;
		((Body*)hObj)->EquatorialToGlobal(lng, lat, rad, vglob);
		glob->x = vglob.x, glob->y = vglob.y, glob->z = vglob.z;
	}
}

DLLEXPORT void oapiGlobalToEqu (OBJHANDLE hObj, const VECTOR3 &glob, double *lng, double *lat, double *rad)
{
	if (((Body*)hObj)->s0) {
		Vector vglob(glob.x, glob.y, glob.z);
		((Body*)hObj)->GlobalToEquatorial(vglob, *lng, *lat, *rad);
	}
}

DLLEXPORT double oapiOrthodome (double lng1, double lat1, double lng2, double lat2)
{
	return Orthodome (lng1, lat1, lng2, lat2);
}

DLLEXPORT BOOL oapiGetAltitude (OBJHANDLE hVessel, double *alt)
{
	if ((Vessel*)hVessel) {
		const SurfParam *sp = ((Vessel*)hVessel)->GetSurfParam();
		if (sp) {
			*alt = sp->alt0;
			return TRUE;
		}
		else {
			return FALSE;
		}
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetAltitude (OBJHANDLE hVessel, AltitudeMode mode, double *alt)
{
	if ((Vessel*)hVessel) {
		const SurfParam* sp = ((Vessel*)hVessel)->GetSurfParam();
		if (sp) {
			*alt = (mode == ALTMODE_MEANRAD ? sp->alt0 : sp->alt);
			return TRUE;
		}
		else {
			return FALSE;
		}
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetPitch (OBJHANDLE hVessel, double *pitch)
{
	if ((Vessel*)hVessel) {
		const SurfParam *sp = ((Vessel*)hVessel)->GetSurfParam();
		if (sp) {
			*pitch = sp->pitch;
			return TRUE;
		} else {
			return FALSE;
		}
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetBank (OBJHANDLE hVessel, double *bank)
{
	if ((Vessel*)hVessel) {
		const SurfParam *sp = ((Vessel*)hVessel)->GetSurfParam();
		if (sp) {
			*bank = sp->bank;
			return TRUE;
		}
		else {
			return FALSE;
		}
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetHeading (OBJHANDLE hVessel, double *heading)
{
	if ((Vessel*)hVessel) {
		const SurfParam *sp = ((Vessel*)hVessel)->GetSurfParam();
		if (sp) {
			*heading = sp->dir;
			return TRUE;
		} else {
			return FALSE;
		}
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetEquPos (OBJHANDLE hVessel, double *longitude, double *latitude, double *radius)
{
	if ((Vessel*)hVessel) {
		const SurfParam *sp = ((Vessel*)hVessel)->GetSurfParam();
		if (sp) {
			*longitude = sp->lng;
			*latitude  = sp->lat;
			*radius    = sp->rad;
			return TRUE;
		} else {
			return FALSE;
		}
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetFocusAltitude (double *alt)
{
	const SurfParam *sp = g_focusobj->GetSurfParam();
	if (sp) {
		*alt = sp->alt;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetFocusPitch (double *pitch)
{
	const SurfParam *sp = g_focusobj->GetSurfParam();
	if (sp) {
		*pitch = sp->pitch;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetFocusBank (double *bank)
{
	const SurfParam *sp = g_focusobj->GetSurfParam();
	if (sp) {
		*bank = sp->bank;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetFocusHeading (double *heading)
{
	const SurfParam *sp = g_focusobj->GetSurfParam();
	if (sp) {
		*heading = sp->dir;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetFocusEquPos (double *longitude, double *latitude, double *radius)
{
	const SurfParam *sp = g_focusobj->GetSurfParam();
	if (sp) {
		*longitude = sp->lng;
		*latitude  = sp->lat;
		*radius    = sp->rad;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetGroundspeed (OBJHANDLE hVessel, double *groundspeed)
{
	Vessel *v = (hVessel ? (Vessel*)hVessel : g_focusobj);
	const SurfParam *sp = v->GetSurfParam();
	if (sp) {
		*groundspeed = sp->groundspd;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT bool oapiGetGroundspeedVector (OBJHANDLE hVessel, REFFRAME frame, VECTOR3 *vel)
{
	Vessel *v = (hVessel ? (Vessel*)hVessel : g_focusobj);
	const SurfParam *sp = v->GetSurfParam();
	if (sp) {
		switch (frame) {
		case FRAME_GLOBAL:
			vel->x = sp->groundvel_glob.x, vel->y = sp->groundvel_glob.y, vel->z = sp->groundvel_glob.z;
			return true;
		case FRAME_LOCAL:
			vel->x = sp->groundvel_ship.x, vel->y = sp->groundvel_ship.y, vel->z = sp->groundvel_ship.z;
			return true;
		case FRAME_REFLOCAL: {
			Vector hvel (tmul (sp->ref->GRot(), sp->groundvel_glob));
			vel->x = hvel.x, vel->y = hvel.y, vel->z = hvel.z;
			} return true;
		case FRAME_HORIZON: {
			Vector hvel (tmul (sp->ref->GRot(), sp->groundvel_glob));
			hvel.Set (mul (sp->L2H, hvel));
			vel->x = hvel.x, vel->y = hvel.y, vel->z = hvel.z;
			} return true;
		default:
			vel->x = vel->y = vel->z = 0.0;
			return false;
		}
	} else {
		vel->x = vel->y = vel->z = 0.0;
		return false;
	}
}

DLLEXPORT BOOL oapiGetAirspeed (OBJHANDLE hVessel, double *airspeed)
{
	Vessel *v = (hVessel ? (Vessel*)hVessel : g_focusobj);
	const SurfParam *sp = v->GetSurfParam();
	if (sp) {
		*airspeed = sp->airspd;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT bool oapiGetAirspeedVector (OBJHANDLE hVessel, REFFRAME frame, VECTOR3 *vel)
{
	Vessel *v = (hVessel ? (Vessel*)hVessel : g_focusobj);
	const SurfParam *sp = v->GetSurfParam();
	if (sp) {
		switch (frame) {
		case FRAME_GLOBAL:
			vel->x = sp->airvel_glob.x, vel->y = sp->airvel_glob.y, vel->z = sp->airvel_glob.z;
			return true;
		case FRAME_LOCAL:
			vel->x = sp->airvel_ship.x, vel->y = sp->airvel_ship.y, vel->z = sp->airvel_ship.z;
			return true;
		case FRAME_REFLOCAL: {
			Vector hvel (tmul (sp->ref->GRot(), sp->airvel_glob));
			vel->x = hvel.x, vel->y = hvel.y, vel->z = hvel.z;
			} return true;
		case FRAME_HORIZON: {
			Vector hvel (tmul (sp->ref->GRot(), sp->airvel_glob));
			hvel.Set (mul (sp->L2H, hvel));
			vel->x = hvel.x, vel->y = hvel.y, vel->z = hvel.z;
			} return true;
		default:
			vel->x = vel->y = vel->z = 0.0;
			return false;
		}
	} else {
		vel->x = vel->y = vel->z = 0.0;
		return false;
	}
}

DLLEXPORT BOOL oapiGetAirspeedVector (OBJHANDLE hVessel, VECTOR3 *speedvec)
{
	LOGOUT_OBSOLETE;
	const SurfParam *sp = ((Vessel*)hVessel)->GetSurfParam();
	if (sp) {
		Vector hvel (tmul (sp->ref->GRot(), sp->airvel_glob));
		hvel.Set (mul (sp->L2H, hvel));
		speedvec->x = hvel.x, speedvec->y = hvel.y, speedvec->z = hvel.z;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetShipAirspeedVector (OBJHANDLE hVessel, VECTOR3 *speedvec)
{
	LOGOUT_OBSOLETE;
	const SurfParam *sp = ((Vessel*)hVessel)->GetSurfParam();
	if (sp) {
		speedvec->x = sp->airvel_ship.x, speedvec->y = sp->airvel_ship.y, speedvec->z = sp->airvel_ship.z;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetFocusAirspeed (double *airspeed)
{
	LOGOUT_OBSOLETE;
	const SurfParam *sp = g_focusobj->GetSurfParam();
	if (sp) {
		*airspeed = sp->airspd;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetFocusAirspeedVector (VECTOR3 *speedvec)
{
	LOGOUT_OBSOLETE;
	const SurfParam *sp = g_focusobj->GetSurfParam();
	if (sp) {
		Vector hvel (tmul (sp->ref->GRot(), sp->airvel_glob));
		hvel.Set (mul (sp->L2H, hvel));
		speedvec->x = hvel.x, speedvec->y = hvel.y, speedvec->z = hvel.z;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT BOOL oapiGetFocusShipAirspeedVector (VECTOR3 *speedvec)
{
	LOGOUT_OBSOLETE;
	const SurfParam *sp = g_focusobj->GetSurfParam();
	if (sp) {
		speedvec->x = sp->airvel_ship.x, speedvec->y = sp->airvel_ship.y, speedvec->z = sp->airvel_ship.z;
		return TRUE;
	} else {
		return FALSE;
	}
}

DLLEXPORT void oapiGetAtm (OBJHANDLE hVessel, ATMPARAM *prm, OBJHANDLE *hAtmRef)
{
	Vessel *v = (hVessel ? (Vessel*)hVessel : g_focusobj);
	bool bAtm;

	if (!(bAtm = v->AtmPressureAndDensity (prm->p, prm->rho)))
		prm->p = prm->rho = 0.0;
	if (!v->AtmTemperature (prm->T))
		prm->T = 0.0;

	if (hAtmRef)
		*hAtmRef = (bAtm ? (OBJHANDLE)v->ProxyBody() : NULL);
}

DLLEXPORT void oapiGetAtmPressureDensity (OBJHANDLE hVessel, double *pressure, double *density)
{
	static bool bWarning = true;
	if (bWarning) {
		LogOut_Obsolete(__FUNCTION__);
		bWarning = false;
	}
	if (!((Vessel*)hVessel)->AtmPressureAndDensity (*pressure, *density))
		*pressure = *density = 0.0;
}

DLLEXPORT void oapiGetFocusAtmPressureDensity (double *pressure, double *density)
{
	static bool bWarning = true;
	if (bWarning) {
		LogOut_Obsolete(__FUNCTION__);
		bWarning = false;
	}
	if (!g_focusobj->AtmPressureAndDensity (*pressure, *density))
		*pressure = *density = 0.0;
}

DLLEXPORT VECTOR3 oapiGetGroundVector (OBJHANDLE hPlanet, double lng, double lat, int frame)
{
	return MakeVECTOR3 (((Planet*)hPlanet)->GroundVelocity (lng, lat, 0, frame));
}

DLLEXPORT VECTOR3 oapiGetWindVector (OBJHANDLE hPlanet, double lng, double lat, double alt, int frame, double *windspeed)
{
	return MakeVECTOR3 (((Planet*)hPlanet)->WindVelocity (lng, lat, alt, frame, 0, windspeed));
}

DLLEXPORT VECTOR3 oapiGetModelWind (OBJHANDLE hPlanet, double lng, double lat, double alt)
{
	Body *b = (Body*)hPlanet;
	if (!b || b->Type() != OBJTP_PLANET) return _V(0, 0, 0);
	Planet *p = (Planet*)b;
	if (const GasGiant *gg = p->GetGasGiant ()) return MakeVECTOR3 (gg->Wind (lng, lat, alt, (td.MJD1 - 51544.5) * 86400.0));
	return MakeVECTOR3 (p->LayeredWind (alt));
}

DLLEXPORT bool oapiPlanetHasSurface (OBJHANDLE hPlanet)
{
	Body *b = (Body*)hPlanet;
	if (b->Type() == OBJTP_BLACKHOLE) return false;
	return b->Type() != OBJTP_PLANET || ((Planet*)b)->HasSurface();
}

DLLEXPORT bool oapiGetStorm (OBJHANDLE hPlanet, double lng, double lat, double alt, double *strength, double *updraft)
{
	Body *b = (Body*)hPlanet;
	const GasGiant *gg = b->Type() == OBJTP_PLANET ? ((Planet*)b)->GetGasGiant () : nullptr;
	GasGiant::Storm st{0.0, 0.0};
	if (gg) st = gg->StormAt (lng, lat, alt, (td.MJD1 - 51544.5) * 86400.0);
	if (strength) *strength = st.strength;
	if (updraft) *updraft = st.updraft;
	return gg != nullptr;
}

DLLEXPORT int oapiGetStormCells (OBJHANDLE hPlanet, double lng, double lat, double range, STORMCELL *cells, int max)
{
	Body *b = (Body*)hPlanet;
	const GasGiant *gg = b->Type() == OBJTP_PLANET ? ((Planet*)b)->GetGasGiant () : nullptr;
	if (!gg || max <= 0) return 0;
	std::vector<GasGiant::Cell> c (max);
	int n = gg->StormCells (lng, lat, range, (td.MJD1 - 51544.5) * 86400.0, c.data(), max);
	for (int i = 0; i < n; i++)
		cells[i] = { c[i].lng, c[i].lat, c[i].radius, c[i].strength, c[i].updraft, c[i].id };
	return n;
}

DLLEXPORT double oapiGetCrushPressure (OBJHANDLE hPlanet)
{
	Body *b = (Body*)hPlanet;
	const GasGiant *gg = b->Type() == OBJTP_PLANET ? ((Planet*)b)->GetGasGiant () : nullptr;
	return gg ? gg->CrushPressure () : 0.0;
}

// ===========================================================================
// Aerodynamics helper functions

DLLEXPORT double oapiGetInducedDrag (double cl, double A, double eps)
{
	return (cl*cl)/(Pi*A*eps);
}

DLLEXPORT double oapiGetWaveDrag (double M, double M1, double M2, double M3, double cmax)
{
	if (M < M1) return 0.0;
	if (M < M2) return cmax * (M-M1)/(M2-M1);
	if (M < M3) return cmax;
	return cmax * sqrt ((M3*M3-1.0)/(M*M-1.0));
}

// ===========================================================================

DLLEXPORT void oapiGetEngineStatus (OBJHANDLE hVessel, ENGINESTATUS *es)
{
	((Vessel*)hVessel)->EngineStatus (es);
}

DLLEXPORT void oapiGetFocusEngineStatus (ENGINESTATUS *es)
{
	g_focusobj->EngineStatus (es);
}

DLLEXPORT void oapiSetEngineLevel (OBJHANDLE hVessel, ENGINETYPE engine, double level)
{
	if (((Body*)hVessel)->Type() == OBJTP_VESSEL) {
		Vessel *vessel = (Vessel*)hVessel;
		switch (engine) {
		case ENGINE_MAIN:
			//vessel->SetThrustMain (level);
			vessel->SetThrusterGroupLevel (THGROUP_MAIN, level);
			break;
		case ENGINE_RETRO:
			//vessel->SetThrustMain (-level);
			vessel->SetThrusterGroupLevel (THGROUP_RETRO, level);
			break;
		case ENGINE_HOVER:
			//vessel->SetThrustHover (level);
			vessel->SetThrusterGroupLevel (THGROUP_HOVER, level);
			break;
		}
	}
}

DLLEXPORT SURFHANDLE oapiRegisterExhaustTexture (char *name)
{
	return g_pOrbiter->RegisterExhaustTexture (name);
}

DLLEXPORT SURFHANDLE oapiRegisterReentryTexture (char *name)
{
	return g_pOrbiter->RegisterExhaustTexture (name);
}

DLLEXPORT SURFHANDLE oapiRegisterParticleTexture (char *name)
{
	return g_pOrbiter->RegisterExhaustTexture (name);
}

DLLEXPORT int oapiGetAttitudeMode (OBJHANDLE hVessel)
{
	return ((Vessel*)hVessel)->AttMode();
}

DLLEXPORT int oapiToggleAttitudeMode (OBJHANDLE hVessel)
{
	return ((Vessel*)hVessel)->ToggleAttMode();
}

DLLEXPORT bool oapiSetAttitudeMode (OBJHANDLE hVessel, int mode)
{
	return ((Vessel*)hVessel)->SetAttMode (mode);
}

DLLEXPORT int oapiGetFocusAttitudeMode ()
{
	return g_focusobj->AttMode();
}

DLLEXPORT int oapiToggleFocusAttitudeMode ()
{
	return g_focusobj->ToggleAttMode();
}

DLLEXPORT bool oapiSetFocusAttitudeMode (int mode)
{
	return g_focusobj->SetAttMode (mode);
}

DLLEXPORT void oapiSetShowGrapplePoints (bool show)
{
	g_bShowGrapple = show;
}

DLLEXPORT bool oapiGetShowGrapplePoints ()
{
	return g_bShowGrapple;
}

DLLEXPORT double oapiGetSimTime ()
{
	return td.SimT0;
}

DLLEXPORT double oapiGetSimStep ()
{
	return td.SimDT;
}

DLLEXPORT double oapiGetSysTime ()
{
	return td.SysT0;
}

DLLEXPORT double oapiGetSysStep ()
{
	return td.SysDT;
}

DLLEXPORT double oapiGetSimMJD ()
{
	return td.MJD0;
}

DLLEXPORT double oapiGetSysMJD ()
{
	return MJD (time (NULL)) + UTC_CT_diff*day;
}

DLLEXPORT bool oapiSetSimMJD (double mjd, int pmode)
{
	return g_pOrbiter->Timejump (mjd, pmode);
}

DLLEXPORT double oapiGetFrameRate ()
{
	return td.FPS();
}

DLLEXPORT double oapiTime2MJD (double t)
{
	return td.MJD_ref + Day(t);
}

DLLEXPORT double oapiGetTimeAcceleration ()
{
	return td.Warp();
}

DLLEXPORT void oapiSetTimeAcceleration (double warp)
{
	g_pOrbiter->SetWarpFactor (warp);
}

DLLEXPORT bool oapiGetPause ()
{
	return !g_pOrbiter->IsRunning();
}

DLLEXPORT void oapiSetPause (bool pause)
{
	g_pOrbiter->Pause (pause == true);
}

// Camera functions

DLLEXPORT bool oapiCameraInternal ()
{
	return g_camera->IsInternal();
}

DLLEXPORT OBJHANDLE oapiCameraTarget ()
{
	return (OBJHANDLE)g_camera->Target();
}

DLLEXPORT OBJHANDLE oapiCameraProxyGbody ()
{
	return (OBJHANDLE)g_camera->ProxyPlanet();
}

DLLEXPORT void oapiCameraGlobalPos (VECTOR3 *gpos)
{
	const Vector *gp = g_camera->GPosPtr();
	gpos->x = gp->x;
	gpos->y = gp->y;
	gpos->z = gp->z;
}

DLLEXPORT void oapiCameraGlobalDir (VECTOR3 *gdir)
{
	const Vector gd = g_camera->Direction();
	gdir->x = gd.x;
	gdir->y = gd.y;
	gdir->z = gd.z;
}

DLLEXPORT void oapiCameraRotationMatrix (MATRIX3 *rmat)
{
	const Matrix &m = g_camera->GRot();
	for (int i = 0; i < 9; i++) rmat->data[i] = m.data[i];

}

DLLEXPORT double oapiCameraTargetDist ()
{
	return g_camera->Distance ();
}

DLLEXPORT double oapiCameraAzimuth ()
{
	return g_camera->Phi();
}

DLLEXPORT double oapiCameraPolar ()
{
	return g_camera->Theta();
}

DLLEXPORT double oapiCameraAperture ()
{
	return g_camera->Aperture();
}

DLLEXPORT void oapiCameraSetAperture (double aperture)
{
	g_pOrbiter->SetFOV (min (max (aperture, RAD*0.1), RAD*80.0), false);
}

DLLEXPORT void oapiCameraScaleDist (double dscale)
{
	g_camera->ChangeDist (dscale);
}

DLLEXPORT void oapiCameraRotAzimuth (double dazimuth)
{
	g_camera->AddPhi (dazimuth);
}

DLLEXPORT void oapiCameraRotPolar (double dpolar)
{
	g_camera->AddTheta (dpolar);
}

DLLEXPORT void oapiCameraSetCockpitDir (double polar, double azimuth, bool transition)
{
	g_camera->SetCockpitDir (polar, azimuth);
	// this is always set relative to current default camera direction
}

DLLEXPORT void oapiCameraSetCockpitHome (double polar, double azimuth)
{
	g_camera->SetCockpitHome (polar, azimuth);
}

DLLEXPORT void oapiCameraAttach (OBJHANDLE hObj, int mode)
{
	g_pOrbiter->SetView ((Body*)hObj, mode);
}

DLLEXPORT bool oapiSetCameraMode (const CameraMode &mode)
{
	g_camera->SetCMode (&mode);
	return true;
}

DLLEXPORT bool oapiMoveGroundCamera (double forward, double right, double up)
{
	if (g_camera->GetMode() != CAM_GROUNDOBSERVER) return false;
	g_camera->GroundObserverShift(right,forward,up);
	return true;
}

DLLEXPORT int oapiCameraMode ()
{
	return g_camera->GetMode ();
}

DLLEXPORT int oapiCockpitMode ()
{
	return g_pane ? g_pane->GetPanelMode() : COCKPIT_GENERIC; // (headless: no panes - a vessel's poststep asking crashed it)
}

// Functions for planetary bodies

DLLEXPORT double oapiGetPlanetPeriod (OBJHANDLE hPlanet)
{
	return ((Planet*)hPlanet)->RotT();
}

DLLEXPORT double oapiGetPlanetObliquity (OBJHANDLE hPlanet)
{
	return ((Planet*)hPlanet)->Obliquity();
}

DLLEXPORT double oapiGetPlanetTheta (OBJHANDLE hPlanet)
{
	return ((Planet*)hPlanet)->EqLng();
}

DLLEXPORT void oapiGetPlanetObliquityMatrix (OBJHANDLE hPlanet, MATRIX3 *mat)
{
	const Matrix m = ((CelestialBody*)hPlanet)->RotObliq();
	for (int i = 0; i < 9; i++) mat->data[i] = m.data[i];
}

DLLEXPORT double oapiGetPlanetCurrentRotation (OBJHANDLE hPlanet)
{
	return ((CelestialBody*)hPlanet)->Rotation();
}

DLLEXPORT bool oapiPlanetHasAtmosphere (OBJHANDLE hPlanet)
{
	return ((Planet*)hPlanet)->HasAtmosphere();
}

DLLEXPORT void oapiGetPlanetAtmParams (OBJHANDLE hPlanet, double rad, ATMPARAM *prm)
{
	// This should operate directly on altitude
	Planet *planet = (Planet*)hPlanet;
	planet->GetAtmParam (rad - planet->Size(), 0, 0, prm);
}

DLLEXPORT void oapiGetPlanetAtmParams (OBJHANDLE hPlanet, double alt, double lng, double lat, ATMPARAM *prm)
{
	Planet *planet = (Planet*)hPlanet;
	planet->GetAtmParam (alt, lng, lat, prm);
}

DLLEXPORT double oapiGetSoundSpeed (OBJHANDLE hPlanet, const VECTOR3 *gpos)
{
	const Body *b = (const Body*)hPlanet;
	if (!b || !gpos || b->Type () != OBJTP_PLANET) return 0.0;
	double g[3] = { gpos->x, gpos->y, gpos->z };
	audio::Air a = audio::World::AirAt ((const Planet*)b, g);
	return a.Present () ? a.c : 0.0;
}

// ---- sound -----------------------------------------------------------------

namespace {
	audio::System *Audio () { return g_pOrbiter ? g_pOrbiter->Audio () : nullptr; }
	const Vessel *AsVessel (OBJHANDLE h)
	{
		const Body *b = (const Body*)h;
		return b && b->Type () == OBJTP_VESSEL ? (const Vessel*)b : nullptr;
	}
}

DLLEXPORT int oapiAudioPlay (OBJHANDLE hVessel, const char *file, const VECTOR3 *pos, double level, bool loop)
{
	audio::System *as = Audio ();
	if (!as || !file) return 0;
	const Vessel *v = hVessel ? AsVessel (hVessel) : nullptr;
	if (hVessel && !v) return 0;
	audio::V3 p = pos ? audio::V3 (pos->x, pos->y, pos->z) : audio::V3 ();
	return as->Play (v, file, p, level, loop);
}

DLLEXPORT int oapiAudioPlayOn (int bus, const char *file, double level, bool loop)
{
	audio::System *as = Audio ();
	if (!as || !file || bus < 0 || bus >= audio::NBUS) return 0;
	return as->PlayOn ((audio::Bus)bus, file, level, loop);
}

DLLEXPORT bool oapiAudioPause (int handle, bool pause)
{
	audio::System *as = Audio ();
	return as && as->Pause (handle, pause);
}

DLLEXPORT bool oapiAudioPaused (int handle)
{
	audio::System *as = Audio ();
	return as && as->Paused (handle);
}

DLLEXPORT bool oapiAudioSeek (int handle, double seconds)
{
	audio::System *as = Audio ();
	return as && as->Seek (handle, seconds);
}

DLLEXPORT double oapiAudioCursor (int handle)
{
	audio::System *as = Audio ();
	return as ? as->Cursor (handle) : -1.0;
}

DLLEXPORT bool oapiAudioPan (int handle, double pan)
{
	audio::System *as = Audio ();
	return as && as->SetPan (handle, (float)pan);
}

DLLEXPORT double oapiAudioGetPan (int handle)
{
	audio::System *as = Audio ();
	return as ? as->GetPan (handle) : -100.0;
}

DLLEXPORT double oapiAudioGetPitch (int handle)
{
	audio::System *as = Audio ();
	return as ? as->GetPitch (handle) : 0.0;
}

DLLEXPORT bool oapiAudioHasFile (const char *file)
{
	return file && !audio::System::FindSound (file).empty ();
}

DLLEXPORT bool oapiAudioDefaultSound (OBJHANDLE hVessel, int sound, bool on)
{
	audio::System *as = Audio ();
	const Vessel *v = AsVessel (hVessel);
	return as && v && as->DefaultSound (v, sound, on);
}

DLLEXPORT bool oapiAudioStop (int handle)
{
	audio::System *as = Audio ();
	return as && as->StopSound (handle);
}

DLLEXPORT bool oapiAudioSet (int handle, double level, double pitch)
{
	audio::System *as = Audio ();
	return as && as->SetSound (handle, level, pitch);
}

DLLEXPORT bool oapiAudioPlaying (int handle)
{
	audio::System *as = Audio ();
	return as && as->Playing (handle);
}

DLLEXPORT void oapiAudioAnimation (OBJHANDLE hVessel, UINT anim, int kind, double level)
{
	audio::System *as = Audio ();
	if (const Vessel *v = AsVessel (hVessel)) if (as) as->Animation (v, anim, kind, level);
}

DLLEXPORT bool oapiAudioTune (OBJHANDLE hVessel, const char *key, double value)
{
	audio::System *as = Audio ();
	const Vessel *v = AsVessel (hVessel);
	return as && v && key && as->Tune (v, key, value);
}

DLLEXPORT void oapiAudioLightning (OBJHANDLE hPlanet, const VECTOR3 &start, const VECTOR3 &dir, double length, double El, int strokes, double duration, unsigned seed)
{
	audio::System *as = Audio ();
	const Body *b = (const Body*)hPlanet;
	if (!as || !b || b->Type () != OBJTP_PLANET) return;
	as->GetEffects ().Lightning ((const Planet*)b, Vector (start.x, start.y, start.z), Vector (dir.x, dir.y, dir.z), length, El, strokes, duration, seed);
}

DLLEXPORT const char *oapiAudioCallout (int n)
{
	audio::System *as = Audio ();
	return as ? as->GetCallouts ().Recent (n) : nullptr;
}

DLLEXPORT bool oapiAudioEvent (OBJHANDLE hVessel, const char *event)
{
	audio::System *as = Audio ();
	const Vessel *v = AsVessel (hVessel);
	return as && v && event && as->VesselEvent (v, event);
}

DLLEXPORT void oapiAudioClick (int kind)
{
	if (audio::System *as = Audio ())
		as->Click (kind <= 0 ? audio::System::CLICK_UI : kind == 1 ? audio::System::CLICK_SWITCH : audio::System::CLICK_BUTTON);
}

DLLEXPORT const char *oapiAudioMusic ()
{
	audio::System *as = Audio ();
	return as ? audio::music::Name (as->GetMusic ().Current ()) : "silent";
}

DLLEXPORT void oapiAudioMusicHold (double seconds)
{
	if (audio::System *as = Audio ()) as->GetMusic ().Hold (seconds);
}

DLLEXPORT const ATMCONST *oapiGetPlanetAtmConstants (OBJHANDLE hPlanet)
{
	return ((Planet*)hPlanet)->AtmParams ();
}

DLLEXPORT DWORD oapiGetPlanetJCoeffCount (OBJHANDLE hPlanet)
{
	return ((CelestialBody*)hPlanet)->nJcoeff();
}

DLLEXPORT double oapiGetPlanetJCoeff (OBJHANDLE hPlanet, DWORD n)
{
	CelestialBody *cb = (CelestialBody*)hPlanet;
	return (n < cb->nJcoeff() ? cb->Jcoeff(n) : 0.0);
}

// Elevation support interface
DLLEXPORT ELEVHANDLE oapiElevationManager (OBJHANDLE hPlanet)
{
	Body *body = (Body*)hPlanet;
	if (body->Type() != OBJTP_PLANET) return 0;
	Planet *planet = (Planet*)body;
	return (ELEVHANDLE)planet->ElevMgr();
}

DLLEXPORT double oapiSurfaceElevation (OBJHANDLE hPlanet, double lng, double lat)
{
	Body *body = (Body*)hPlanet;
	if (body->Type() != OBJTP_PLANET) return 0.0;
	Planet *planet = (Planet*)body;
	ElevationManager *emgr = planet->ElevMgr();
	double e = emgr ? emgr->Elevation (lat, lng) : 0.0;
	return e <= NO_GROUND ? 0.0 : e; // [basebuilder] M7 (a gas giant off its decks: its mean radius)
}

DLLEXPORT double oapiGroundElevation (OBJHANDLE hPlanet, double lng, double lat)
{
	Body *body = (Body*)hPlanet;
	if (!body || body->Type() != OBJTP_PLANET) return 0.0;
	return ((Planet*)body)->GroundElevation (lng, lat);
}

static const TerrainDetail *PlanetDetail (OBJHANDLE hPlanet)
{
	Body *body = (Body*)hPlanet;
	if (!body || body->Type() != OBJTP_PLANET) return nullptr;
	ElevationManager *emgr = ((Planet*)body)->ElevMgr();
	return emgr ? emgr->Detail () : nullptr;
}

DLLEXPORT double oapiSurfaceDetail (OBJHANDLE hPlanet, double lng, double lat, double elev, double spacing, double relief,
	double lambdaMin, double *amplitude, double *fade)
{
	// (the first SDK's signature: modules built against it)
	return oapiSurfaceDetail (hPlanet, lng, lat, elev, spacing, relief, lambdaMin, amplitude, fade, (double*)nullptr);
}

DLLEXPORT double oapiSurfaceDetail (OBJHANDLE hPlanet, double lng, double lat, double elev, double spacing, double relief,
	double lambdaMin, double *amplitude, double *fade, double *playa)
{
	return oapiSurfaceDetail (hPlanet, lng, lat, elev, spacing, relief, lambdaMin, amplitude, fade, playa, -1.0);
}

DLLEXPORT double oapiSurfaceDetail (OBJHANDLE hPlanet, double lng, double lat, double elev, double spacing, double relief,
	double lambdaMin, double *amplitude, double *fade, double *playa, double lambdaMesh)
{
	const TerrainDetail *det = PlanetDetail (hPlanet);
	if (!det) {
		if (amplitude) *amplitude = 0.0;
		if (fade) *fade = 0.0;
		if (playa) *playa = 0.0;
		return 0.0;
	}
	return det->Height (lat, lng, elev, spacing, relief, lambdaMin, amplitude, fade, playa, lambdaMesh);
}

DLLEXPORT void oapiSurfaceDetailSupported ()
{
	TerrainDetail::clientSupport = true;
}

static scatter::GroundScatter *PlanetScatter (OBJHANDLE hPlanet)
{
	Body *body = (Body*)hPlanet;
	if (!body || body->Type() != OBJTP_PLANET) return nullptr;
	return ((Planet*)body)->Scatter ();
}

DLLEXPORT bool oapiScatterReady (OBJHANDLE hPlanet)
{
	Body *body = (Body*)hPlanet;
	return !body || body->Type() != OBJTP_PLANET || ((Planet*)body)->ScatterAhead ();
}

DLLEXPORT int oapiScatterAssetCount (OBJHANDLE hPlanet)
{
	scatter::GroundScatter *gs = PlanetScatter (hPlanet);
	return gs ? (int)gs->Assets().size() : 0;
}

DLLEXPORT bool oapiScatterAsset (OBJHANDLE hPlanet, int idx, SCATTERASSET *asset)
{
	scatter::GroundScatter *gs = PlanetScatter (hPlanet);
	if (!gs || idx < 0 || idx >= (int)gs->Assets().size()) return false;
	const scatter::Asset &a = gs->Assets()[idx];
	asset->kind = a.kind;
	asset->name = a.name.c_str();
	asset->radius = a.radius;
	asset->height = a.height;
	asset->collide = false;
	asset->tint = MakeVECTOR3 (a.tint);
	if (a.hasHull)
		for (const scatter::Layer &L : gs->Layers())
			if (L.collide && std::find (L.assets.begin(), L.assets.end(), idx) != L.assets.end()) asset->collide = true;
	return true;
}

DLLEXPORT int oapiScatterLayerCount (OBJHANDLE hPlanet)
{
	scatter::GroundScatter *gs = PlanetScatter (hPlanet);
	return gs ? (int)gs->Layers().size() : 0;
}

DLLEXPORT bool oapiScatterLayer (OBJHANDLE hPlanet, int layer, SCATTERLAYER *prm)
{
	scatter::GroundScatter *gs = PlanetScatter (hPlanet);
	if (!gs || layer < 0 || layer >= (int)gs->Layers().size()) return false;
	const scatter::Layer &L = gs->Layers()[layer];
	prm->kind = L.kind;
	prm->cell = L.cell;
	prm->range = L.range;
	prm->collide = L.collide;
	return true;
}

DLLEXPORT int oapiScatterCells (OBJHANDLE hPlanet, int layer, const VECTOR3 &pos, double radius, int *cells, int maxCells)
{
	scatter::GroundScatter *gs = PlanetScatter (hPlanet);
	if (!gs) return 0;
	std::vector<std::pair<int,int>> cl;
	gs->CellsNear (layer, MakeVector (pos), radius, cl);
	for (int i = 0; i < (int)cl.size() && i < maxCells; i++)
		cells[2*i] = cl[i].first, cells[2*i+1] = cl[i].second;
	return (int)cl.size();
}

DLLEXPORT int oapiScatterCell (OBJHANDLE hPlanet, int layer, int row, int col, SCATTERINSTANCE *inst, int maxInst)
{
	scatter::GroundScatter *gs = PlanetScatter (hPlanet);
	if (!gs) return 0;
	const std::vector<scatter::Instance> &c = gs->Cell (layer, row, col);
	if (inst)
		for (int i = 0; i < (int)c.size() && i < maxInst; i++) {
			const scatter::Instance &in = c[i];
			inst[i].asset = in.asset;
			inst[i].pos = MakeVECTOR3 (in.pos);
			const Matrix &r = in.rot;
			inst[i].rot = _M(r.m11, r.m12, r.m13, r.m21, r.m22, r.m23, r.m31, r.m32, r.m33);
			inst[i].scale = in.scale;
			for (int k = 0; k < 3; k++) inst[i].ground[k] = in.ground[k];
		}
	return (int)c.size();
}

DLLEXPORT void oapiScatterPrefetchCell (OBJHANDLE hPlanet, int layer, int row, int col)
{
	Body *body = (Body*)hPlanet;
	if (!body || body->Type() != OBJTP_PLANET) return;
	if (scatter::GroundScatter *gs = ((Planet*)body)->ScatterIfMade ()) gs->Prefetch (layer, row, col);
}

DLLEXPORT unsigned oapiScatterGeneration (OBJHANDLE hPlanet)
{
	scatter::GroundScatter *gs = PlanetScatter (hPlanet);
	return gs ? gs->Generation () : 0;
}

DLLEXPORT int oapiScatterChanges (OBJHANDLE hPlanet, unsigned since, VECTOR3 *pos, double *radius, int maxAreas)
{
	scatter::GroundScatter *gs = PlanetScatter (hPlanet);
	if (!gs) return 0;
	std::vector<scatter::GroundScatter::Change> c;
	if (!gs->Changes (since, c)) return -1;
	for (int i = 0; i < (int)c.size () && i < maxAreas; i++) {
		if (pos) pos[i] = _V(c[i].p.x, c[i].p.y, c[i].p.z);
		if (radius) radius[i] = c[i].radius;
	}
	return (int)c.size ();
}

DLLEXPORT int oapiScatterCachedCells (OBJHANDLE hPlanet)
{
	scatter::GroundScatter *gs = PlanetScatter (hPlanet);
	return gs ? gs->CachedCells () : 0;
}

DLLEXPORT void oapiScatterSupported ()
{
	scatter::GroundScatter::clientSupport = true;
}

static cities::CityMap *PlanetCities (OBJHANDLE hPlanet)
{
	Body *body = (Body*)hPlanet;
	if (!body || body->Type() != OBJTP_PLANET) return nullptr;
	return ((Planet*)body)->Cities ();
}

DLLEXPORT double oapiCityCellSize (OBJHANDLE hPlanet)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	return cm ? cm->CellSize () : 0.0;
}

DLLEXPORT const char *oapiCityStyle (OBJHANDLE hPlanet, int style)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	if (!cm || style < 0 || style >= (int)cm->Styles().size()) return nullptr;
	return cm->Styles()[style].name.c_str();
}

DLLEXPORT int oapiCityCells (OBJHANDLE hPlanet, const VECTOR3 &pos, double radius, int *cells, int maxCells)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	if (!cm) return 0;
	cm->PrepareThreads (); // (for oapiCityPrefetchCell)
	std::vector<std::pair<int,int>> cl;
	cm->CellsNear (MakeVector (pos), radius, cl);
	for (int i = 0; i < (int)cl.size() && i < maxCells; i++)
		cells[2*i] = cl[i].first, cells[2*i+1] = cl[i].second;
	return (int)cl.size();
}

static void CityBuilding (const cities::Building &x, CITYBUILDING &b)
{
	b.pos = MakeVECTOR3 (x.pos);
	const Matrix &r = x.rot;
	b.rot = _M(r.m11, r.m12, r.m13, r.m21, r.m22, r.m23, r.m31, r.m32, r.m33);
	b.width = x.w, b.depth = x.d, b.height = x.h;
	b.sunk = x.sunk, b.storeyHeight = x.storey, b.storeys = x.storeys;
	b.kind = x.kind, b.style = x.style;
	b.seed = x.seed;
}

DLLEXPORT int oapiCityCell (OBJHANDLE hPlanet, int row, int col, double minHeight, CITYBUILDING *b, int maxB)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	if (!cm) return 0;
	const std::vector<cities::Building> &c = cm->Cell (row, col, minHeight);
	if (b)
		for (int i = 0; i < (int)c.size() && i < maxB; i++) CityBuilding (c[i], b[i]);
	return (int)c.size();
}

DLLEXPORT void oapiCityMakeCells (OBJHANDLE hPlanet, const int *cells, int nCells, double minHeight, void (*put)(const CITYBUILDING &b, void *context), void *context)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	if (!cm || nCells <= 0) return;
	std::vector<cities::Building> v;
	cm->MakeCells (cells, nCells, minHeight, v);
	CITYBUILDING b;
	for (const cities::Building &x : v) CityBuilding (x, b), put (b, context);
}

DLLEXPORT int oapiCityStreets (OBJHANDLE hPlanet, int row, int col, CITYSTREET *s, int maxS)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	if (!cm) return 0;
	const std::vector<cities::Street> &c = cm->Streets (row, col);
	if (s)
		for (int i = 0; i < (int)c.size() && i < maxS; i++) {
			s[i].a = MakeVECTOR3 (c[i].a);
			s[i].b = MakeVECTOR3 (c[i].b);
			s[i].width = c[i].width;
			s[i].kind = c[i].kind;
			s[i].cls = c[i].cls == 0xff ? -1 : c[i].cls, s[i].flags = c[i].flags, s[i].lanes = c[i].lanes;
			s[i].walk = c[i].walk, s[i].ja = c[i].ja, s[i].jb = c[i].jb, s[i].s = c[i].s;
		}
	return (int)c.size();
}

DLLEXPORT int oapiCityProps (OBJHANDLE hPlanet, int row, int col, CITYPROP *p, int maxP)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	if (!cm) return 0;
	std::vector<cities::Prop> c;
	cm->Dressing (row, col, c);
	for (int i = 0; i < (int)c.size() && i < maxP; i++) {
		p[i].pos = MakeVECTOR3 (c[i].pos), p[i].fwd = MakeVECTOR3 (c[i].fwd);
		p[i].length = c[i].l, p[i].width = c[i].w, p[i].height = c[i].h;
		p[i].kind = c[i].kind, p[i].seed = c[i].seed;
	}
	return (int)c.size();
}

DLLEXPORT bool oapiCityLandMap (OBJHANDLE hPlanet, const VECTOR3 &c, const VECTOR3 &X, const VECTOR3 &Y, int n, double step, double reach, unsigned char *kind, float *sd)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	return cm && cm->LandMap (MakeVector (c), MakeVector (X), MakeVector (Y), n, step, reach, kind, sd);
}

DLLEXPORT void oapiCityPrefetchCell (OBJHANDLE hPlanet, int row, int col, double minHeight, bool streets)
{
	if (cities::CityMap *cm = PlanetCities (hPlanet)) cm->Prefetch (row, col, minHeight, streets);
}

DLLEXPORT unsigned oapiCityGeneration (OBJHANDLE hPlanet)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	return cm ? cm->Generation () : 0;
}

DLLEXPORT int oapiCityChanges (OBJHANDLE hPlanet, unsigned since, VECTOR3 *pos, double *radius, int maxAreas)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	if (!cm) return 0;
	std::vector<cities::CityMap::Change> c;
	if (!cm->Changes (since, c)) return -1;
	for (int i = 0; i < (int)c.size () && i < maxAreas; i++) {
		if (pos) pos[i] = _V(c[i].p.x, c[i].p.y, c[i].p.z);
		if (radius) radius[i] = c[i].radius;
	}
	return (int)c.size ();
}

DLLEXPORT int oapiCityCachedCells (OBJHANDLE hPlanet)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	return cm ? cm->CachedCells () : 0;
}

DLLEXPORT int oapiCityMaps (OBJHANDLE hPlanet)
{
	cities::CityMap *cm = PlanetCities (hPlanet);
	return cm ? cm->Maps () : 0;
}

DLLEXPORT bool oapiCityWater (OBJHANDLE hPlanet, double lng, double lat)
{
	double level, bed;
	cities::CityMap *cm = PlanetCities (hPlanet);
	return cm && cm->MapWater (lat, lng, level, bed);
}

DLLEXPORT bool oapiGroundReady (OBJHANDLE hPlanet, double lng, double lat)
{
	const Body *b = (const Body*)hPlanet;
	return !b || b->Type () != OBJTP_PLANET || ((const Planet*)b)->GroundAhead (lat, lng);
}

DLLEXPORT void oapiCitySupported ()
{
	cities::CityMap::clientSupport = true;
}

DLLEXPORT bool oapiSurfaceDetailParams (OBJHANDLE hPlanet, SURFDETAILPARAM *prm)
{
	// (modules built against the first SDK with this call pass the structure as it was then: up to sea;
	// only that is written. Newer code calls oapiSurfaceDetailParamsEx with its structure's size)
	SURFDETAILPARAM full;
	if (!oapiSurfaceDetailParamsEx (hPlanet, &full, sizeof (full))) return false;
	memcpy ((void*)prm, &full, offsetof (SURFDETAILPARAM, sea) + sizeof (full.sea));
	return true;
}

static sea::Sea *PlanetSea (OBJHANDLE hPlanet)
{
	Body *b = (Body*)hPlanet;
	if (!b || b->Type() != OBJTP_PLANET) return nullptr;
	return ((Planet*)b)->GetSea();
}

DLLEXPORT bool oapiGetSeaParams (OBJHANDLE hPlanet, SEAPARAM *out, size_t size)
{
	sea::Sea *s = PlanetSea (hPlanet);
	if (!s || !out) return false;
	SEAPARAM p;
	const sea::Swell &sw = s->GetSwell();
	p.density = s->Density();
	p.viscosity = s->Viscosity();
	p.wind = sw.Prm().wind;
	p.bearing = sw.Prm().bearing;
	p.hs = sw.Hs();
	p.hsFull = sw.HsFull();
	p.tp = sw.Tp();
	p.lambdaMin = sw.Prm().lambdaMin;
	p.lambdaMax = sw.LambdaMax();
	p.crestMax = sw.CrestMax();
	p.floorDepth = s->Cfg().floorDepth;
	memcpy ((void*)out, &p, std::min (size, sizeof (p)));
	return true;
}

DLLEXPORT bool oapiIsWater (OBJHANDLE hPlanet, double lng, double lat, double *datum, double *seabed)
{
	sea::Sea *s = PlanetSea (hPlanet);
	if (!s) return false;
	sea::Point pt = s->At (lat, lng, seabed != nullptr);
	if (pt.water) {
		if (datum) *datum = pt.datum;
		if (seabed) *seabed = pt.seabed;
	}
	return pt.water;
}

DLLEXPORT bool oapiSeaSurface (OBJHANDLE hPlanet, double lng, double lat, double mjd, double depth, double *h, VECTOR3 *slope, VECTOR3 *vel)
{
	sea::Sea *s = PlanetSea (hPlanet);
	if (!s) return false;
	double clat = cos (lat);
	sea::SwellSample ss;
	s->GetSwell().Sample (Vector (clat * cos (lng), sin (lat), clat * sin (lng)), sea::Sea::SwellTime (mjd), -std::max (depth, 0.0), ss, s->ShelterQAt (lat, lng));
	if (h) *h = ss.h;
	if (slope) *slope = _V(ss.sx, 1.0, ss.sz);
	if (vel) *vel = MakeVECTOR3 (ss.vel);
	return true;
}

DLLEXPORT double oapiSeaShelter (OBJHANDLE hPlanet, double lng, double lat)
{
	sea::Sea *s = PlanetSea (hPlanet);
	return s ? s->ShelterAt (lat, lng) : 1.0;
}

DLLEXPORT int oapiSeaShelterRows (OBJHANDLE hPlanet, int grid)
{
	sea::Sea *s = PlanetSea (hPlanet);
	return s && s->GetShelter() && (grid == 0 || grid == 1) ? sea::Shelter::Rows (grid) : 0;
}

DLLEXPORT bool oapiSeaShelterMap (OBJHANDLE hPlanet, int grid, int row, int col, int n, unsigned short *out, bool wait)
{
	sea::Sea *s = PlanetSea (hPlanet);
	if (!s || !s->GetShelter() || grid < 0 || grid > 1 || n <= 0 || !out) return false;
	return s->GetShelter()->Map (grid, row, col, n, out, wait);
}

DLLEXPORT int oapiSeaSwellComponents (OBJHANDLE hPlanet, double lng, double lat, double mjd, SEASWELLCOMP *comp, int maxComp)
{
	sea::Sea *s = PlanetSea (hPlanet);
	if (!s || !comp || maxComp <= 0) return 0;
	static std::vector<sea::Swell::Comp2> c;
	double clat = cos (lat);
	s->GetSwell().Components (Vector (clat * cos (lng), sin (lat), clat * sin (lng)), sea::Sea::SwellTime (mjd), c);
	// (the strongest, if there are more than asked)
	if ((int)c.size() > maxComp)
		std::partial_sort (c.begin(), c.begin() + maxComp, c.end(), [](const sea::Swell::Comp2 &a, const sea::Swell::Comp2 &b) { return a.a > b.a; });
	int n = std::min ((int)c.size(), maxComp);
	for (int i = 0; i < n; i++) comp[i] = { c[i].a, c[i].k, c[i].dx, c[i].dz, c[i].phase };
	return n;
}

DLLEXPORT bool oapiSurfaceDetailParamsEx (OBJHANDLE hPlanet, SURFDETAILPARAM *out, size_t size)
{
	const TerrainDetail *det = PlanetDetail (hPlanet);
	if (!det || !out) return false;
	SURFDETAILPARAM full;   // (filled whole, then as much copied as the caller's structure holds)
	SURFDETAILPARAM *prm = &full;
	const TerrainDetail::Params &p = det->Prm();
	prm->lambdaMin = det->LambdaMin ();
	prm->level = p.level;
	prm->hurst = p.hurst;
	prm->ridge = p.ridge;
	prm->craters = p.craters;
	prm->craterDepth = p.craterDepth;
	prm->craterFresh = p.craterFresh;
	prm->pebbles = p.pebbles;
	prm->flatSpacing = det->FlatSpacing ();
	prm->sea = p.sea;
	prm->pebbleSize = p.shape.size;
	prm->pebbleRound = p.shape.round;
	prm->pebbleElong = p.shape.elong;
	prm->pebbleHeight = p.shape.height;
	prm->pebbleBevel = p.shape.bevel;
	prm->pebbleTilt = p.shape.tilt;
	prm->pebbleCrag = p.shape.crag;
	prm->pebbleTone = p.shape.tone;
	prm->pebbleAlbedo = p.pebbleAlbedo;
	prm->micro = p.micro;
	prm->grit = p.grit;
	prm->pebbleGate = p.pebbleGate;
	prm->playa = p.playa;
	// site materials (F3)
	const TerrainDetail::Params::Site &st = p.site;
	prm->site = st.on;
	if (st.on) {
		const double *thr = det->SiteThresholds ();
		prm->siteSeed = st.seed;
		prm->siteEdge = st.edge;
		for (int i = 0; i < 3; i++) {
			const TerrainDetail::Params::Site::Mat &m = st.mat[i];
			prm->siteThresh[i] = thr[i];
			prm->siteCover[i] = st.cover[i];
			for (int c = 0; c < 3; c++) prm->siteTint[i][c] = m.tint[c], prm->siteAbs[i][c] = m.abs[c];
			prm->siteAbs[i][3] = m.amt;
			prm->sitePebbles[i] = m.kp, prm->siteGrit[i] = m.kg, prm->siteCrack[i] = m.kc;
			prm->siteSmooth[i] = m.km, prm->siteRocks[i] = m.kr;
		}
	} else {
		prm->siteSeed = 0;
		prm->siteEdge = 0.03;
		for (int i = 0; i < 3; i++) {
			prm->siteThresh[i] = i == 1 ? -1e9 : 1e9;
			prm->siteCover[i] = 0.0, prm->sitePebbles[i] = prm->siteGrit[i] = prm->siteCrack[i] = prm->siteSmooth[i] = prm->siteRocks[i] = 0.0;
			for (int c = 0; c < 3; c++) prm->siteTint[i][c] = 0.0;
			for (int c = 0; c < 4; c++) prm->siteAbs[i][c] = 0.0;
		}
	}
	memcpy ((void*)out, &full, std::min (size, sizeof (full)));
	return true;
}

DLLEXPORT bool oapiSiteMaterial (OBJHANDLE hPlanet, double lng, double lat, double w[3])
{
	const TerrainDetail *det = PlanetDetail (hPlanet);
	if (!det || !det->Prm().site.on) return false;
	det->SiteWeights (Vector (cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng)), w);
	return true;
}

DLLEXPORT double oapiSurfacePlaya (OBJHANDLE hPlanet, double lng, double lat, double elev, double relief)
{
	const TerrainDetail *det = PlanetDetail (hPlanet);
	return det ? det->Playa (lat, lng, elev, relief) : 0.0;
}

DLLEXPORT bool oapiSurfacePaved (OBJHANDLE hPlanet, double lng, double lat)
{
	Body *body = (Body*)hPlanet;
	if (!body || body->Type() != OBJTP_PLANET) return false;
	return ((const Planet*)body)->Paved (lng, lat);
}

DLLEXPORT bool oapiGetDustRing (OBJHANDLE hStar, DUSTRINGINFO *ring)
{
	Body *body = (Body*)hStar;
	if (!body || body->Type() != OBJTP_STAR) return false;
	const Star *st = (const Star*)body;
	const Star::DustRing *d = st->Dust ();
	if (!d) return false;
	const double AU = 1.495978707e11;
	ring->radius = d->radius * AU, ring->width = d->width * AU, ring->fraction = d->fraction;
	ring->luminosity = st->Luminosity () > 0.0 ? st->Luminosity () : 1.0;
	Vector a (st->DustAxis ());
	ring->axis = _V(a.x, a.y, a.z);
	return true;
}

DLLEXPORT bool oapiProcSurfaceParams (OBJHANDLE hPlanet, PROCSURFACEPARAM *prm)
{
	Body *body = (Body*)hPlanet;
	if (!body || body->Type() != OBJTP_PLANET) return false;
	const ProcTerrain *pt = ((Planet*)body)->ProcSurface ();
	if (!pt) return false;
	const ProcTerrain::Params &p = pt->Prm ();
	prm->surfClass = p.cls;
	prm->seed = p.seed;
	prm->maxLevel = p.maxLevel;
	prm->relief = p.relief, prm->mountains = p.mountains, prm->sea = p.sea, prm->craters = p.craters;
	prm->openWater = p.openWater * RAD;
	for (int i = 0; i < 3; i++) prm->colLow[i] = p.colLow[i], prm->colHigh[i] = p.colHigh[i];
	prm->tidalLock = ((Planet*)body)->TidallyLocked ();
	return true;
}

DLLEXPORT bool oapiProcElevationTile (OBJHANDLE hPlanet, int lvl, int ilat, int ilng, int trunc, double res, short *elev, bool seabed)
{
	Body *body = (Body*)hPlanet;
	if (!body || body->Type() != OBJTP_PLANET || lvl < 4 || lvl > 24) return false;
	const ProcTerrain *pt = ((Planet*)body)->ProcSurface ();
	if (!pt || pt->Prm ().cls == ProcTerrain::GAS) return false;
	pt->Tile (lvl, ilat, ilng, trunc, res, (int16_t*)elev, seabed);
	return true;
}

DLLEXPORT double oapiSurfaceElevationEx(OBJHANDLE hPlanet, double lng, double lat, int tgtlvl, std::vector<ElevationTile> *tilecache, VECTOR3 *nml, int *lvl)
{
	Body *body = (Body*)hPlanet;
	if (body->Type() != OBJTP_PLANET) return 0.0;
	Planet *planet = (Planet*)body;
	ElevationManager *emgr = planet->ElevMgr();
	Vector normal;
	if (nml)
		normal = MakeVector(*nml);
	double elev = (emgr ? emgr->Elevation(lat, lng, tgtlvl, tilecache, nml ? &normal : 0, lvl) : 0.0);
	if (elev <= NO_GROUND) elev = 0.0; // [basebuilder] M7 (a gas giant off its decks: its mean radius)
	if (nml)
		*nml = MakeVECTOR3(normal);
	return elev;
}

DLLEXPORT std::vector<ElevationTile> *InitTileCache(int size)
{
	return new std::vector<ElevationTile>(size);
}

DLLEXPORT void ReleaseTileCache(std::vector<ElevationTile> *tilecache)
{
	delete tilecache;
}

// Surface base interface

DLLEXPORT void oapiGetBaseEquPos (OBJHANDLE hBase, double *lng, double *lat, double *rad)
{
	Base *base = (Base*)hBase;
	base->EquPos (*lng, *lat);
	if (rad) *rad = base->RefPlanet()->Size(); // for now
}

DLLEXPORT DWORD oapiGetBaseRunways (OBJHANDLE hBase, RUNWAYSPEC *spec, DWORD n)
{
	return ((Base*)hBase)->GetRunways (spec, n);
}

DLLEXPORT DWORD oapiGetBaseBuildings (OBJHANDLE hBase, BASEBUILDINGSPEC *spec, DWORD n)
{
	return ((Base*)hBase)->GetBuildings (spec, n);
}

DLLEXPORT DWORD oapiGetBaseTrains (OBJHANDLE hBase, TRAINSPEC *spec, DWORD n)
{
	return ((Base*)hBase)->GetTrains (spec, n);
}

DLLEXPORT bool oapiGetBasePadSpec (OBJHANDLE hBase, DWORD pad, PADSPEC *spec)
{
	return ((Base*)hBase)->GetPadSpec (pad, spec);
}

DLLEXPORT DWORD oapiGetBaseGroundMarks (OBJHANDLE hBase, GROUNDMARKSPEC *spec, DWORD n)
{
	return ((Base*)hBase)->GetGroundMarks (spec, n);
}

DLLEXPORT const char *oapiWorldDir () // [basebuilder]
{
	return g_pOrbiter->World ().Dir ().c_str ();
}

DLLEXPORT const char *oapiWorldSave (const char *kind) // [basebuilder]
{
	static std::string path;
	if (!kind || (strcmp (kind, "quick") && strcmp (kind, "autosave"))) return NULL;
	path = g_pOrbiter->SaveWorld (kind);
	return path.empty () ? NULL : path.c_str ();
}

DLLEXPORT const char *oapiWorldSaveError () // [basebuilder]
{
	const std::string &e = g_pOrbiter->World ().SaveError ();
	return e.empty () ? NULL : e.c_str ();
}

DLLEXPORT int oapiWorldSkippedCount () // [basebuilder]
{
	return (int)g_pOrbiter->World ().Skipped ().size ();
}

DLLEXPORT const char *oapiWorldSkippedName (int i) // [basebuilder]
{
	const auto &v = g_pOrbiter->World ().Skipped ();
	return i >= 0 && i < (int)v.size () ? v[i].c_str () : NULL;
}

namespace { // [basebuilder] live base edits
	Planet *EditPlanet (OBJHANDLE h)
	{
		Body *b = (Body*)h;
		return b && b->Type () == OBJTP_PLANET ? (Planet*)b : nullptr;
	}
	bool EditResult (const baseedit::Result &r, char *err, int errlen)
	{
		if (!r.ok && err && errlen > 0) snprintf (err, errlen, "%s", r.err.c_str ());
		return r.ok;
	}
}

DLLEXPORT bool oapiBaseCreate (OBJHANDLE hPlanet, const char *name, double lng, double lat, char *err, int errlen)
{
	return EditResult (g_pOrbiter->BaseEditor ().CreateBase (EditPlanet (hPlanet), name ? name : "", lng, lat), err, errlen);
}

DLLEXPORT bool oapiBaseCreateFloating (OBJHANDLE hPlanet, const char *name, double lng, double lat, double altitude, char *err, int errlen)
{
	if (altitude < 0.0) {
		if (err && errlen > 0) snprintf (err, errlen, "a floating base's altitude is not below the mean radius");
		return false;
	}
	return EditResult (g_pOrbiter->BaseEditor ().CreateBase (EditPlanet (hPlanet), name ? name : "", lng, lat, altitude), err, errlen);
}

DLLEXPORT bool oapiBaseDelete (OBJHANDLE hPlanet, const char *name, char *err, int errlen)
{
	return EditResult (g_pOrbiter->BaseEditor ().DeleteBase (EditPlanet (hPlanet), name ? name : ""), err, errlen);
}

DLLEXPORT bool oapiBaseRename (OBJHANDLE hPlanet, const char *name, const char *newName, char *err, int errlen)
{
	return EditResult (g_pOrbiter->BaseEditor ().RenameBase (EditPlanet (hPlanet), name ? name : "", newName ? newName : ""), err, errlen);
}

DLLEXPORT int oapiBaseAddMesh (OBJHANDLE hPlanet, const char *base, const char *meshFile, double x, double z, double rot, char *err, int errlen)
{
	baseedit::Result r = g_pOrbiter->BaseEditor ().AddObject (EditPlanet (hPlanet), base ? base : "", basetext::MakeMesh (meshFile ? meshFile : "", x, z, rot * DEG));
	return EditResult (r, err, errlen) ? r.index : -1;
}

DLLEXPORT int oapiBaseAddPad (OBJHANDLE hPlanet, const char *base, int size, double x, double z, double rot, char *err, int errlen)
{
	basetext::PadSize s = size <= 0 ? basetext::PadSize::Small : size == 1 ? basetext::PadSize::Medium : basetext::PadSize::Large;
	baseedit::Result r = g_pOrbiter->BaseEditor ().AddObject (EditPlanet (hPlanet), base ? base : "", basetext::MakePad (s, x, z, rot * DEG));
	return EditResult (r, err, errlen) ? r.index : -1;
}

DLLEXPORT int oapiBaseAddRunway (OBJHANDLE hPlanet, const char *base, double x, double z, double heading, double length, double width, bool lights, char *err, int errlen)
{
	baseedit::Editor &ed = g_pOrbiter->BaseEditor ();
	Planet *pl = EditPlanet (hPlanet);
	baseedit::Result r = ed.AddObject (pl, base ? base : "", basetext::MakeRunway (x, z, heading * DEG, length, width));
	if (r.ok && lights) ed.AddObject (pl, base, basetext::MakeRunwayLights (x, z, heading * DEG, length, width));
	return EditResult (r, err, errlen) ? r.index : -1;
}

DLLEXPORT int oapiBaseAddRoad (OBJHANDLE hPlanet, const char *base, double x, double z, double heading, double length, double width, char *err, int errlen)
{
	baseedit::Result r = g_pOrbiter->BaseEditor ().AddObject (EditPlanet (hPlanet), base ? base : "", basetext::MakeRoad (x, z, heading * DEG, length, width));
	return EditResult (r, err, errlen) ? r.index : -1;
}

DLLEXPORT int oapiBaseAddWalkway (OBJHANDLE hPlanet, const char *base, int aerostat1, int aerostat2, char *err, int errlen)
{
	baseedit::Result r = g_pOrbiter->BaseEditor ().AddWalkway (EditPlanet (hPlanet), base ? base : "", aerostat1, aerostat2);
	return EditResult (r, err, errlen) ? r.index : -1;
}

DLLEXPORT bool oapiBaseMoveObject (OBJHANDLE hPlanet, const char *base, int index, double x, double z, double rot, char *err, int errlen)
{
	return EditResult (g_pOrbiter->BaseEditor ().MoveObject (EditPlanet (hPlanet), base ? base : "", index, x, z, rot * DEG), err, errlen);
}

DLLEXPORT bool oapiBaseRemoveObject (OBJHANDLE hPlanet, const char *base, int index, char *err, int errlen)
{
	return EditResult (g_pOrbiter->BaseEditor ().RemoveObject (EditPlanet (hPlanet), base ? base : "", index), err, errlen);
}

DLLEXPORT bool oapiBaseSetObjects (OBJHANDLE hPlanet, const char *base, const char *objectsText, char *err, int errlen)
{
	std::vector<basetext::Object> objs;
	std::string perr;
	if (!basetext::ParseObjects (objectsText ? objectsText : "", objs, &perr))
		return EditResult (baseedit::Result { false, perr, -1 }, err, errlen);
	return EditResult (g_pOrbiter->BaseEditor ().SetObjects (EditPlanet (hPlanet), base ? base : "", objs), err, errlen);
}

DLLEXPORT int oapiBaseObjectsText (OBJHANDLE hPlanet, const char *base, char *buf, int buflen)
{
	std::vector<basetext::Object> objs;
	if (!g_pOrbiter->BaseEditor ().Objects (EditPlanet (hPlanet), base ? base : "", objs)) return -1;
	std::string t = basetext::ObjectsText (objs);
	if (buf && buflen > 0) {
		size_t n = std::min (t.size (), (size_t)buflen - 1);
		memcpy (buf, t.data (), n);
		buf[n] = '\0';
	}
	return (int)t.size () + 1;
}

DLLEXPORT bool oapiBaseReset (OBJHANDLE hPlanet, const char *name, char *err, int errlen)
{
	return EditResult (g_pOrbiter->BaseEditor ().ResetBase (EditPlanet (hPlanet), name ? name : ""), err, errlen);
}

DLLEXPORT bool oapiBuilderState (int *step, char *body, int bodylen, char *base, int baselen, int *selected, int *undo, int *redo, int *verdict, char *why, int whylen, bool *floating)
{
	BuilderView *bv = g_pOrbiter->Builder ();
	BuilderState s;
	if (bv) s = bv->State ();
	if (step) *step = s.step;
	if (body && bodylen > 0) snprintf (body, bodylen, "%s", s.body.c_str ());
	if (base && baselen > 0) snprintf (base, baselen, "%s", s.base.c_str ());
	if (selected) *selected = s.selected;
	if (undo) *undo = s.undo;
	if (redo) *redo = s.redo;
	if (verdict) *verdict = s.verdict;
	if (why && whylen > 0) snprintf (why, whylen, "%s", s.why.c_str ());
	if (floating) *floating = s.floating;
	return s.on;
}

static OBJHANDLE LaunchResult (const launch::Result &r, char *err, int errlen)
{
	if (err && errlen > 0) snprintf (err, errlen, "%s", r.err.c_str ());
	return (OBJHANDLE)r.v;
}

DLLEXPORT OBJHANDLE oapiLaunchOnPad (OBJHANDLE hPlanet, const char *base, int pad, const char *cls, const char *name, char *err, int errlen)
{
	return LaunchResult (launch::OnPad (EditPlanet (hPlanet), base ? base : "", pad, cls ? cls : "", name ? name : ""), err, errlen);
}

DLLEXPORT OBJHANDLE oapiLaunchOnRunway (OBJHANDLE hPlanet, const char *base, int rwy, int end, const char *cls, const char *name, char *err, int errlen)
{
	return LaunchResult (launch::OnRunway (EditPlanet (hPlanet), base ? base : "", rwy, end, cls ? cls : "", name ? name : ""), err, errlen);
}

DLLEXPORT OBJHANDLE oapiLaunchToOrbit (OBJHANDLE hPlanet, double apKm, double peKm, double incDeg, double lanDeg, const char *cls, const char *name, char *err, int errlen)
{
	launch::OrbitRequest q;
	q.apPe = true, q.apKm = apKm, q.peKm = peKm;
	q.incDeg = incDeg, q.lanDeg = lanDeg;
	return LaunchResult (launch::ToOrbit (EditPlanet (hPlanet), q, cls ? cls : "", name ? name : ""), err, errlen);
}

DLLEXPORT bool oapiLaunchState (bool *requested, bool *open, int *mode, char *body, int bodylen, char *base, int baselen, char *err, int errlen)
{
	if (requested) *requested = g_pOrbiter->LaunchRequested ();
	DlgLaunch *d = g_pOrbiter->DlgMgr () ? g_pOrbiter->DlgMgr ()->EntryExists<DlgLaunch> () : nullptr;
	if (open) *open = d && d->IsActive ();
	if (mode) *mode = d ? d->Mode () : 0;
	auto put = [](char *buf, int len, const std::string &s) { if (buf && len > 0) snprintf (buf, len, "%s", s.c_str ()); };
	put (body, bodylen, d ? d->BodyName () : "");
	put (base, baselen, d ? d->BaseName () : "");
	put (err, errlen, d ? d->Error () : "");
	return g_pOrbiter->LastShipLost ();
}

DLLEXPORT int oapiBaseObjectCount (OBJHANDLE hPlanet, const char *base)
{
	std::vector<basetext::Object> objs;
	if (!g_pOrbiter->BaseEditor ().Objects (EditPlanet (hPlanet), base ? base : "", objs)) return -1;
	return (int)objs.size ();
}

DLLEXPORT bool oapiBaseObject (OBJHANDLE hPlanet, const char *base, int index, char *keyword, int keywordlen, double *x, double *z, double *rot)
{
	std::vector<basetext::Object> objs;
	if (!g_pOrbiter->BaseEditor ().Objects (EditPlanet (hPlanet), base ? base : "", objs) || index < 0 || index >= (int)objs.size ()) return false;
	const basetext::Object &o = objs[index];
	if (keyword && keywordlen > 0) snprintf (keyword, keywordlen, "%s", o.keyword.c_str ());
	double px = 0.0, pz = 0.0, pr = 0.0;
	basetext::Place (o, px, pz, pr);
	if (x) *x = px;
	if (z) *z = pz;
	if (rot) *rot = pr * RAD;
	return true;
}

DLLEXPORT int oapiBaseEditPending ()
{
	return g_pOrbiter->BaseEditor ().Pending ();
}

DLLEXPORT DWORD oapiGetBaseRevision (OBJHANDLE hBase)
{
	return hBase ? ((Base*)hBase)->Revision () : 0;
}

DLLEXPORT DWORD oapiGetBaseGeneration (OBJHANDLE hPlanet)
{
	Planet *pl = EditPlanet (hPlanet);
	return pl ? pl->BaseGeneration () : 0;
}

DLLEXPORT bool oapiBaseHullsReady (OBJHANDLE hBase, int *parts, int *decomposed)
{
	return hBase && ((Base*)hBase)->HullsReady (parts, decomposed);
}

DLLEXPORT int oapiBaseKitCount ()
{
	return (int)g_pOrbiter->Kit ().Pieces ().size ();
}

DLLEXPORT bool oapiBaseKitPiece (int i, BASEKITPIECE *p)
{
	const auto &pc = g_pOrbiter->Kit ().Pieces ();
	if (i < 0 || i >= (int)pc.size () || !p) return false;
	const basekit::Piece &k = pc[i];
	p->mesh = k.mesh.c_str (), p->name = k.name.c_str (), p->category = k.category.c_str ();
	p->group = k.group.c_str (), p->variant = k.variant.c_str ();
	p->hasBox = k.hasBox;
	for (int j = 0; j < 3; j++) p->lo[j] = k.lo[j], p->hi[j] = k.hi[j];
	p->nlights = (int)k.lights.size ();
	return true;
}

DLLEXPORT const char *oapiBaseKitResolve (OBJHANDLE hPlanet, const char *group)
{
	Planet *pl = EditPlanet (hPlanet);
	if (!pl || !group) return "";
	static const char *cls[] = { "Rock", "Ocean", "Ice", "Desert", "Lava", "Gas" };
	const ProcTerrain *pt = pl->ProcSurface ();
	int c = pt ? pt->Prm ().cls : -1;
	std::string m = g_pOrbiter->Kit ().Resolve (group, pl->Name (), c >= 0 && c < 6 ? cls[c] : "");
	const basekit::Piece *p = m.empty () ? nullptr : g_pOrbiter->Kit ().Find (m);
	return p ? p->mesh.c_str () : "";
}

DLLEXPORT DWORD oapiGetTerrainEditGeneration (OBJHANDLE hPlanet)
{
	Planet *pl = EditPlanet (hPlanet);
	return pl ? pl->TerrainEditGeneration () : 0;
}

DLLEXPORT bool oapiGetTerrainEdit (OBJHANDLE hPlanet, DWORD i, double *lng, double *lat, double *radius)
{
	Planet *pl = EditPlanet (hPlanet);
	const Planet::TerrainEdit *e = pl ? pl->GetTerrainEdit (i) : nullptr;
	if (!e) return false;
	if (lng) *lng = e->lng;
	if (lat) *lat = e->lat;
	if (radius) *radius = e->radius;
	return true;
}

DLLEXPORT bool oapiSaveFrame (const char *fname, DWORD w, DWORD h)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient ();
	return gc && fname && gc->clbkSaveFrameScaled (fname, w, h);
}

DLLEXPORT bool oapiReadBaseMeshes (OBJHANDLE hBase, double ms, bool laid)
{
	return ((Base*)hBase)->ReadMeshes (ms, laid);
}

DLLEXPORT const char *oapiGetBaseSourceText (OBJHANDLE hBase)
{
	return ((Base*)hBase)->SourceText ().c_str ();
}

DLLEXPORT const char *oapiGetBaseVkLights (OBJHANDLE hBase)
{
	const std::string &t = ((Base*)hBase)->VkLightsText ();
	return t.empty () ? NULL : t.c_str ();
}

DLLEXPORT DWORD oapiGetPlanetNavCount (OBJHANDLE hPlanet)
{
	return ((Planet*)hPlanet)->NavMgr ().nNav ();
}

DLLEXPORT DWORD oapiGetBasePadCount (OBJHANDLE hBase)
{
	return ((Base*)hBase)->nPad();
}

DLLEXPORT bool oapiGetBasePadEquPos (OBJHANDLE hBase, DWORD pad, double *lng, double *lat, double *rad)
{
	Base *base = (Base*)hBase;
	if (pad >= base->nPad()) return false;
	base->Pad_EquPos (pad, *lng, *lat);
	if (rad) *rad = base->RefPlanet()->Size(); // for now
	return true;
}

DLLEXPORT bool oapiGetBasePadStatus (OBJHANDLE hBase, DWORD pad, int *status)
{
	Base *base = (Base*)hBase;
	if (pad >= base->nPad()) return false;
	*status = base->PadStatus (pad)->status;
	return true;
}

DLLEXPORT NAVHANDLE oapiGetBasePadNav (OBJHANDLE hBase, DWORD pad)
{
	Base *base = (Base*)hBase;
	if (pad >= base->nPad()) return 0;
	return (NAVHANDLE)base->PadStatus (pad)->nav;
}

// Navigation radio transmitter functions

DLLEXPORT void oapiGetNavPos (NAVHANDLE hNav, VECTOR3 *gpos)
{
	Vector p;
	((Nav*)hNav)->GPos (p);
	gpos->x = p.x;
	gpos->y = p.y;
	gpos->z = p.z;
}

DLLEXPORT DWORD oapiGetNavChannel (NAVHANDLE hNav)
{
	return ((Nav*)hNav)->GetStep();
}

DLLEXPORT float oapiGetNavFreq (NAVHANDLE hNav)
{
	return ((Nav*)hNav)->GetFreq();
}

DLLEXPORT double oapiGetNavSignal (NAVHANDLE hNav, const VECTOR3 &gpos)
{
	return ((Nav*)hNav)->FieldStrength (MakeVector(gpos));
}

DLLEXPORT float oapiGetNavRange (NAVHANDLE hNav)
{
	return ((Nav*)hNav)->GetRange();
}

DLLEXPORT DWORD oapiGetNavType (NAVHANDLE hNav)
{
	return (DWORD)((Nav*)hNav)->Type();
}

DLLEXPORT int oapiGetNavData (NAVHANDLE hNav, NAVDATA *data)
{
	Nav *nav = (Nav*)hNav;
	nav->GetData (data);
	return 0;
}

DLLEXPORT int oapiGetNavDescr (NAVHANDLE hNav, char *descr, int maxlen)
{
	return ((Nav*)hNav)->IdString (descr, maxlen);
}

DLLEXPORT bool oapiNavInRange (NAVHANDLE hNav, const VECTOR3 &gpos)
{
	Vector p(gpos.x, gpos.y, gpos.z);
	return ((Nav*)hNav)->InRange (p);
}

DLLEXPORT INTERPRETERHANDLE oapiCreateInterpreter ()
{
	return g_pOrbiter->Script()->NewInterpreter();
}

DLLEXPORT int oapiDelInterpreter (INTERPRETERHANDLE hInterp)
{
	return g_pOrbiter->Script()->DelInterpreter (hInterp);
}

DLLEXPORT bool oapiExecScriptCmd (INTERPRETERHANDLE hInterp, const char *cmd)
{
	return g_pOrbiter->Script()->ExecScriptCmd (hInterp, cmd);
}

DLLEXPORT bool oapiAsyncScriptCmd (INTERPRETERHANDLE hInterp, const char *cmd)
{
	return g_pOrbiter->Script()->AsyncScriptCmd (hInterp, cmd);
}

DLLEXPORT lua_State *oapiGetLua (INTERPRETERHANDLE hInterp)
{
	return g_pOrbiter->Script()->GetLua (hInterp);
}

DLLEXPORT VISHANDLE *oapiObjectVisualPtr (OBJHANDLE hObject)
{
	return (VISHANDLE*)((Body*)hObject)->GetVishandlePtr();
}

DLLEXPORT MESHHANDLE oapiLoadMesh (const char *fname)
{
	ifstream ifs(g_pOrbiter->MeshPath(fname));
	Mesh *mesh = new Mesh; TRACENEW
	ifs >> *mesh;
	return (MESHHANDLE)mesh;
}

DLLEXPORT const MESHHANDLE oapiLoadMeshGlobal (const char *fname)
{
	return (const MESHHANDLE)g_pOrbiter->LoadMeshGlobal (fname);
}

DLLEXPORT const MESHHANDLE oapiLoadMeshGlobal (const char *fname, LoadMeshClbkFunc fClbk)
{
	return (const MESHHANDLE)g_pOrbiter->LoadMeshGlobal (fname, fClbk);
}

DLLEXPORT const char* oapiGetMeshFilename(MESHHANDLE hMesh)
{
	return hMesh ? ((Mesh*)hMesh)->GetName() : NULL;
}

DLLEXPORT MESHHANDLE oapiCreateMesh (DWORD ngrp, MESHGROUP *grp)
{
	Mesh *mesh = new Mesh;
	for (DWORD i = 0; i < ngrp; i++) {
		mesh->AddGroup (grp[i].Vtx, grp[i].nVtx, grp[i].Idx, grp[i].nIdx, grp[i].MtrlIdx, grp[i].TexIdx, grp[i].zBias, 0, true);
	}
	return (MESHHANDLE)mesh;
}

DLLEXPORT void oapiDeleteMesh (MESHHANDLE hMesh)
{
	Mesh *mesh = (Mesh*)hMesh;
	if (mesh) delete mesh;
}

DLLEXPORT void oapiParticleSetLevelRef (PSTREAM_HANDLE ph, double *lvl)
{
	((oapi::ParticleStream*)ph)->SetLevelPtr (lvl);
}

DLLEXPORT DWORD oapiMeshTextureCount (MESHHANDLE hMesh)
{
	return ((Mesh*)hMesh)->nTexture();
}

DLLEXPORT SURFHANDLE oapiGetTextureHandle (MESHHANDLE hMesh, DWORD texidx)
{
	Mesh *mesh = (Mesh*)hMesh;
	return (mesh ? mesh->GetTexture (texidx-1) : 0);
}

DLLEXPORT SURFHANDLE oapiLoadTexture (const char *fname, bool dynamic)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) return gc->clbkLoadTexture (fname, 8 & (dynamic ? 3:0));
	else return NULL;
}

DLLEXPORT SURFHANDLE oapiLoadSurfaceEx(const char* fname, DWORD attrib, bool bPath)
{
	oapi::GraphicsClient* gc = g_pOrbiter->GetGraphicsClient();
	if (gc) return gc->clbkLoadSurface(fname, attrib, bPath);
	else return NULL;
}

DLLEXPORT bool oapiSaveSurface(const char* fname, SURFHANDLE hSrf, oapi::ImageFileFormat fmt, float quality)
{
	oapi::GraphicsClient* gc = g_pOrbiter->GetGraphicsClient();
	if (gc) return gc->clbkSaveSurfaceToImage(hSrf, fname, fmt, quality);
	return false;
}

DLLEXPORT void oapiReleaseTexture (SURFHANDLE hTex)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) gc->clbkReleaseTexture (hTex);
}

DLLEXPORT bool oapiSetTexture (MESHHANDLE hMesh, DWORD texidx, SURFHANDLE tex)
{
	Mesh *mesh = (Mesh*)hMesh;
	return mesh->SetTexture (texidx-1, tex);
}

DLLEXPORT bool oapiSetTexture (DEVMESHHANDLE hMesh, DWORD texidx, SURFHANDLE tex)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkSetMeshTexture (hMesh, texidx, tex) : false);
}

DLLEXPORT DWORD oapiMeshGroupCount (MESHHANDLE hMesh)
{
	if (!hMesh) {
		static bool errecho = true;
		if (errecho) {
			LOGOUT_ERR("Invalid mesh handle. Returned 0. (Continuing)");
			errecho = false;
		}
		return 0;
	}
	return ((Mesh*)hMesh)->nGroup();
}

DLLEXPORT DWORD oapiGetMeshFlags (MESHHANDLE hMesh)
{
	if (!hMesh) {
		static bool errecho = true;
		if (errecho) {
			LOGOUT_ERR("Invalid mesh handle. Returned NULL. (Continuing)");
			errecho = false;
		}
		return 0;
	}
	return ((Mesh*)hMesh)->GetFlags();
}

DLLEXPORT MESHGROUP *oapiMeshGroup (MESHHANDLE hMesh, DWORD idx)
{
	if (!hMesh) {
		static bool errecho = true;
		if (errecho) {
			LOGOUT_ERR("Invalid mesh handle. Returned NULL. (Continuing)");
			errecho = false;
		}
		return 0;
	}
	return (MESHGROUP*)(((Mesh*)hMesh)->GetGroup (idx));
}

DLLEXPORT MESHGROUP *oapiMeshGroup (DEVMESHHANDLE hMesh, DWORD idx)
{
	// Device-specific meshes don't allow direct access to group data
	return NULL;
}

DLLEXPORT MESHGROUPEX *oapiMeshGroupEx (MESHHANDLE hMesh, DWORD idx)
{
	return (MESHGROUPEX*)(((Mesh*)hMesh)->GetGroup (idx));
}

DLLEXPORT DWORD oapiAddMeshGroup (MESHHANDLE hMesh, MESHGROUP *grp)
{
	return (DWORD)((Mesh*)hMesh)->AddGroup (grp->Vtx, grp->nVtx, grp->Idx, grp->nIdx,
		grp->MtrlIdx, grp->TexIdx, grp->zBias, 0, true);
}

DLLEXPORT bool oapiAddMeshGroupBlock (MESHHANDLE hMesh, DWORD grpidx,
	const NTVERTEX *vtx, DWORD nvtx, const WORD *idx, DWORD nidx)
{
	return ((Mesh*)hMesh)->AddGroupBlock (grpidx, vtx, nvtx, idx, nidx);
}

DLLEXPORT int oapiGetMeshGroup (DEVMESHHANDLE hMesh, DWORD grpidx, GROUPREQUESTSPEC *grs)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkGetMeshGroup (hMesh, grpidx, grs) : -1);
}

DLLEXPORT int oapiEditMeshGroup (MESHHANDLE hMesh, DWORD grpidx, GROUPEDITSPEC *ges)
{
	return ((Mesh*)hMesh)->EditGroup (grpidx, ges);
}

DLLEXPORT int oapiEditMeshGroup (DEVMESHHANDLE hMesh, DWORD grpidx, GROUPEDITSPEC *ges)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkEditMeshGroup (hMesh, grpidx, ges) : -1);
}

DLLEXPORT DWORD oapiMeshMaterialCount (MESHHANDLE hMesh)
{
	return ((Mesh*)hMesh)->nMaterial();
}

DLLEXPORT MATERIAL *oapiMeshMaterial (MESHHANDLE hMesh, DWORD idx)
{
	return (MATERIAL*)(((Mesh*)hMesh)->GetMaterial (idx));
}

DLLEXPORT int oapiMeshMaterial (DEVMESHHANDLE hMesh, DWORD matidx, MATERIAL *mat)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkMeshMaterial (hMesh, matidx, mat) : 1);
}

DLLEXPORT int oapiMeshMaterialEx(DEVMESHHANDLE hMesh, DWORD matidx, MatProp mat, oapi::FVECTOR4 *out)
{
	oapi::GraphicsClient* gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkMeshMaterialEx(hMesh, matidx, mat, out) : 1);
}

DLLEXPORT int oapiSetMaterialEx(DEVMESHHANDLE hMesh, DWORD matidx, MatProp mat, const oapi::FVECTOR4* in)
{
	oapi::GraphicsClient* gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkSetMeshMaterialEx(hMesh, matidx, mat, in) : 1);
}

DLLEXPORT int oapiSetMaterial (DEVMESHHANDLE hMesh, DWORD matidx, const MATERIAL *mat)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkSetMeshMaterial (hMesh, matidx, mat) : 1);
}

DLLEXPORT DWORD oapiAddMaterial (MESHHANDLE hMesh, MATERIAL *mat)
{
	D3DMATERIAL7 *m = (D3DMATERIAL7*)mat;
	return ((Mesh*)hMesh)->AddMaterial (*m);
}

DLLEXPORT bool oapiDeleteMaterial (MESHHANDLE hMesh, DWORD idx)
{
	return ((Mesh*)hMesh)->DeleteMaterial (idx);
}

DLLEXPORT bool oapiSetMeshProperty (MESHHANDLE hMesh, DWORD property, DWORD value)
{
	Mesh *mesh = (Mesh*)hMesh;
	switch (property) {
	case MESHPROPERTY_MODULATEMATALPHA:
		mesh->EnableMatAlpha (value != 0);
		return true;
	}
	return false;
}

DLLEXPORT bool oapiSetMeshProperty (DEVMESHHANDLE hMesh, DWORD property, DWORD value)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkSetMeshProperty (hMesh, property, value) : false);
}

DLLEXPORT bool oapiSetHUDMode (int mode)
{
	return (g_pane ? g_pane->SetHUDMode (mode) : false);
}

DLLEXPORT bool oapiSetHUDMode (int mode, const HUDPARAM *prm)
{
	return (g_pane ? g_pane->SetHUDMode (mode, prm) : false);
}

DLLEXPORT int oapiGetHUDMode ()
{
	return (g_pane ? g_pane->GetHUDMode () : 0);
}

DLLEXPORT int oapiGetHUDMode (HUDPARAM *prm)
{
	return (g_pane ? g_pane->GetHUDMode (prm) : 0);
}

DLLEXPORT void oapiToggleHUDColour ()
{
	if (g_pane) g_pane->ToggleHUDColour ();
}

DLLEXPORT double oapiGetHUDIntensity ()
{
	return (g_pane ? g_pane->HudIntens() : 0.0);
}

DLLEXPORT void oapiSetHUDIntensity (double val)
{
	if (g_pane) g_pane->SetHUDIntens (val);
}

DLLEXPORT void oapiIncHUDIntensity ()
{
	if (g_pane) g_pane->IncHUDIntens ();
}

DLLEXPORT void oapiDecHUDIntensity ()
{
	if (g_pane) g_pane->DecHUDIntens ();
}

DLLEXPORT void oapiRenderHUD (MESHHANDLE hMesh, SURFHANDLE *hTex)
{
	if (g_pane) g_pane->RenderCustomHUD (hMesh, hTex);
}

DLLEXPORT void oapiOpenMFD (int mode, int mfd)
{
	if (g_pane) g_pane->OpenMFD (mfd, mode);
}

DLLEXPORT void oapiToggleMFD_on (int mfd)
{
	if (g_pane) g_pane->ToggleMFD_on (mfd);
}

DLLEXPORT int oapiRegisterMFDMode (MFDMODESPEC &spec)
{
	LOGOUT_OBSOLETE;
	return Instrument::RegisterUserMode (&spec);
}

DLLEXPORT int oapiRegisterMFDMode (MFDMODESPECEX &spec)
{
	return Instrument::RegisterUserMode (&spec);
}

DLLEXPORT bool oapiUnregisterMFDMode (int mode)
{
	return Instrument::UnregisterUserMode (mode);
}

DLLEXPORT int oapiGetMFDMode (int mfd)
{
	return (g_pane && g_pane->MFD(mfd) ? g_pane->MFD(mfd)->Type() : MFD_NONE); // (no pane: headless)
}

DLLEXPORT double oapiSetMFDRefreshIntervalMultiplier (int mfd, double multiplier)
{
	return g_pane->SetMFDRefreshIntervalMultiplier (mfd, multiplier);
}

DLLEXPORT int oapiBroadcastMFDMessage (int mfdmode, int msg, void *data)
{
	return g_pane->BroadcastMFDMessage (mfdmode, msg, data);
}

DLLEXPORT int oapiSendMFDKey (int mfd, DWORD key)
{
	return g_pane->MFDConsumeKeyBuffered (mfd, key);
}

DLLEXPORT void oapiRefreshMFDButtons (int mfd, OBJHANDLE hVessel)
{
	if (!hVessel || (Vessel*)hVessel == g_focusobj)
		g_focusobj->MFDchanged (mfd, MFD_REFRESHBUTTONS);
}

DLLEXPORT bool oapiProcessMFDButton (int mfd, int bt, int event)
{
	Instrument *MFD = g_pane ? g_pane->MFD(mfd) : nullptr; // (no pane without a graphics client)
	if (MFD) {
		const bool used = MFD->ConsumeButton (bt, event);
		// (pressed: its click; MFD here may be gone - a mode changed)
		if (used && (event & (PANEL_MOUSE_LBDOWN | PANEL_MOUSE_RBDOWN)))
			if (audio::System *as = Audio ()) as->Click (audio::System::CLICK_BUTTON);
		return used;
	}
	else     return false;
}

DLLEXPORT const char *oapiMFDButtonLabel (int mfd, int bt)
{
	return (g_pane->MFD(mfd) ? g_pane->MFD(mfd)->ButtonLabel(bt) : 0);
}

DLLEXPORT void oapiRegisterMFD (int mfd, const MFDSPEC &spec)
{
	g_pane->RegisterMFD (mfd, spec);
}

DLLEXPORT void oapiRegisterMFD (int mfd, const EXTMFDSPEC *spec)
{
	g_pane->RegisterMFD (mfd, spec);
}

DLLEXPORT void oapiRegisterExternMFD (ExternMFD *emfd, const MFDSPEC &spec)
{
	if (g_pane)
		g_pane->RegisterExternMFD (emfd, spec);
}

DLLEXPORT bool oapiUnregisterExternMFD (ExternMFD *emfd)
{
	return (g_pane ? g_pane->UnregisterExternMFD (emfd) : false);
}

DLLEXPORT void oapiDisableMFDMode (int mode)
{
	Instrument::DisableMode (mode);
	if (g_pane)
		g_pane->MFDModeDisabled (mode);
}

DLLEXPORT int oapiGetMFDModeSpecEx (char *name, MFDMODESPECEX **spec)
{
	return Instrument::ModeFromName (name, spec);
}

DLLEXPORT int oapiGetMFDModeSpec (char *name, MFDMODESPEC **spec)
{
	return Instrument::ModeFromNameOld (name, spec);
}

DLLEXPORT void oapiVCRegisterMFD (int mfd, const VCMFDSPEC *spec)
{
	g_pane->RegisterVCMFD (mfd, spec);
}

DLLEXPORT bool oapiRenderView (const RENDERVIEWSPEC *spec)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (!gc || !spec || !spec->hVessel || !spec->surf || spec->fov <= 0.0 || spec->fov >= PI) return false;
	return gc->clbkRenderView (spec);
}

DLLEXPORT void oapiVCRegisterHUD (const VCHUDSPEC *spec)
{
	if (g_pane)
		g_pane->RegisterVCHUD (spec);
}

DLLEXPORT void oapiRegisterPanelBackground (HBITMAP hBmp, DWORD flag, DWORD ck)
{
	g_pane->RegisterPanelBackground (hBmp, flag, ck);
}

DLLEXPORT void oapiRegisterPanelArea (int id, const RECT &pos, int draw_event, int mouse_event, int bkmode)
{
	g_pane->RegisterPanelArea (id, pos, draw_event, mouse_event, bkmode);
}

DLLEXPORT void oapiSetPanelNeighbours (int left, int right, int top, int bottom)
{
	g_pane->SetPanelNeighbours (left, right, top, bottom);
}

DLLEXPORT void oapiVCSetNeighbours (int left, int right, int top, int bottom)
{
	g_pane->SetVCNeighbours (left, right, top, bottom);
}

DLLEXPORT void oapiTriggerRedrawArea (int panel_id, int vc_id, int area_id)
{
	static bool bwarn = true;
	if (bwarn) {
		LogOut_Obsolete (__FUNCTION__, "Replaced by VESSEL::TriggerRedrawArea");
		bwarn = false;
	}
	if (g_pane)
		g_pane->TriggerRedrawArea (panel_id, vc_id, area_id);
}

DLLEXPORT void oapiTriggerPanelRedrawArea (int panel_id, int area_id)
{
	static bool bwarn = true;
	if (bwarn) {
		LogOut_Obsolete (__FUNCTION__, "Replaced by VESSEL::TriggerPanelRedrawArea");
		bwarn = false;
	}
	if (g_pane)
		g_pane->TriggerPanelRedrawArea (panel_id, area_id);
}

DLLEXPORT bool oapiBltPanelAreaBackground (int area_id, SURFHANDLE surf)
{
	if (g_pane)
		return g_pane->BltPanelAreaBackground (area_id, surf);
	else
		return false;
}

DLLEXPORT void oapiSetDefNavDisplay (int mode)
{
	DefaultPanel *defpanel = g_pane->GetDefaultPanel();
	if (defpanel) defpanel->SetNavDisplayMode (mode);
}

DLLEXPORT void oapiSetDefRCSDisplay (int mode)
{
	DefaultPanel *defpanel = g_pane->GetDefaultPanel();
	if (defpanel) defpanel->SetRCSDisplayMode (mode);
}

DLLEXPORT int oapiSwitchPanel (int direction)
{
	return g_pane->SwitchPanel (direction);
}

DLLEXPORT int oapiSetPanel (int panel_id)
{
	return g_pane->GetPanelMode () == 3 ? g_pane->RequestVC (panel_id) : g_pane->SelectPanel (panel_id);
}

DLLEXPORT void oapiSetPanelBlink (VECTOR3 v[4])
{
	g_pane->SetPanel2DBlink (v);
}

DLLEXPORT void oapiVCTriggerRedrawArea (int vc_id, int area_id)
{
	g_pane->TriggerVCRedrawArea (vc_id, area_id);
}

DLLEXPORT void oapiVCRegisterArea (int id, const RECT &tgtrect, int draw_event, int mouse_event, int bkmode, SURFHANDLE tgt)
{
	g_pane->RegisterVCArea (id, tgtrect, draw_event, mouse_event, bkmode, tgt);
}

DLLEXPORT void oapiVCRegisterArea (int id, int draw_event, int mouse_event)
{
	g_pane->RegisterVCArea (id, _R(0,0,0,0), draw_event, mouse_event, PANEL_MAP_NONE, NULL);
}

DLLEXPORT void oapiVCSetAreaClickmode_Spherical (int id, const VECTOR3 &cnt, double rad)
{
	g_pane->SetVCAreaClickmode_Spherical (id, Vector(cnt.x, cnt.y, cnt.z), rad);
}

DLLEXPORT void oapiVCSetAreaClickmode_Quadrilateral (int id, const VECTOR3 &p1, const VECTOR3 &p2, const VECTOR3 &p3, const VECTOR3 &p4)
{
	g_pane->SetVCAreaClickmode_Quadrilateral (id, Vector(p1.x, p1.y, p1.z), Vector(p2.x,p2.y,p2.z), Vector(p3.x,p3.y,p3.z), Vector(p4.x,p4.y,p4.z));
}

DLLEXPORT oapi::Sketchpad *oapiGetSketchpad (SURFHANDLE surf)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	oapi::Sketchpad *skp = NULL;
	if (gc && surf) skp = gc->clbkGetSketchpad (surf);
	return skp;
}

DLLEXPORT void oapiReleaseSketchpad (oapi::Sketchpad *skp)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc && skp) gc->clbkReleaseSketchpad (skp);
}

DLLEXPORT oapi::Font *oapiCreateFont (int height, bool prop, char *face, FontStyle style)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	oapi::Font *font = NULL;
	if (gc) font = gc->clbkCreateFont (height, prop, face, style);
	return font;
}

DLLEXPORT oapi::Font *oapiCreateFont (int height, bool prop, const char *face, FontStyle style, int orientation)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	oapi::Font *font = NULL;
	if (gc) font = gc->clbkCreateFont (height, prop, face, style, orientation);
	return font;
}

/**
	* \brief Create a Font
	* \param height Font height
	* \param face Name of the font
	* \param width Width of the font (0 for default aspect ration)
	* \param weight Font thikness (400 for default weight)
	* \param style A combination of \see FontStyle flags (0 for default)
	* \param spacing A spacing between charters in a string (0.0f for default)
	* \return A pointer to a created or pre-existing font or NULL in a case of an error.
	*/

DLLEXPORT oapi::Font* oapiCreateFontEx(int height, char* face, int width, int weight, FontStyle style, float spacing)
{
	oapi::GraphicsClient* gc = g_pOrbiter->GetGraphicsClient();
	oapi::Font* font = NULL;
	if (gc) font = gc->clbkCreateFontEx(height, face, width, weight, style, spacing);
	return font;
}

DLLEXPORT void oapiReleaseFont (oapi::Font *font)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) gc->clbkReleaseFont (font);
}

DLLEXPORT oapi::Pen *oapiCreatePen (int style, int width, DWORD col)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) return gc->clbkCreatePen (style, width, col);
	else    return NULL;
}

DLLEXPORT void oapiReleasePen (oapi::Pen *pen)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) gc->clbkReleasePen (pen);
}

DLLEXPORT oapi::Brush *oapiCreateBrush (DWORD col)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) return gc->clbkCreateBrush (col);
	else    return NULL;
}

DLLEXPORT void oapiReleaseBrush (oapi::Brush *brush)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) gc->clbkReleaseBrush (brush);
}

DLLEXPORT HDC oapiGetDC (SURFHANDLE surf)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	HDC hDC = NULL;
	if (gc && surf)
		hDC = gc->clbkGetSurfaceDC (surf);
	return hDC;
}

DLLEXPORT void oapiReleaseDC (SURFHANDLE surf, HDC hDC)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc && surf && hDC)
		gc->clbkReleaseSurfaceDC (surf, hDC);
}

DLLEXPORT bool oapiGetSurfaceSize(SURFHANDLE hSrf, int *width, int *height)
{
	oapi::GraphicsClient* gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkGetSurfaceSize(hSrf, (DWORD*)width, (DWORD*)height) : false);
}

DLLEXPORT SURFHANDLE oapiCreateSurface (int width, int height)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkCreateSurface (width, height) : NULL);
}

DLLEXPORT SURFHANDLE oapiCreateSurfaceEx (int width, int height, DWORD attrib)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	SURFHANDLE surf = NULL;
	if (gc) {
		//DWORD attrib = OAPISURFACE_RENDERTARGET | OAPISURFACE_GDI | OAPISURFACE_SKETCHPAD;
		surf = gc->clbkCreateSurfaceEx (width, height, attrib);
	}
	return surf;
}

DLLEXPORT SURFHANDLE oapiCreateSurface (HBITMAP hBmp, bool release_bmp)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	SURFHANDLE surf = NULL;
	if (gc) surf = gc->clbkCreateSurface (hBmp);
#ifdef _WIN32
	if (release_bmp) DeleteObject ((HGDIOBJ)hBmp);
#endif
	return surf;
}

DLLEXPORT SURFHANDLE oapiCreateTextureSurface (int width, int height)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkCreateTexture (width, height) : NULL);
}

DLLEXPORT void oapiDestroySurface (SURFHANDLE surf)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) gc->clbkReleaseSurface (surf);
}

DLLEXPORT void oapiClearSurface (SURFHANDLE surf, DWORD col)
{
	if (!surf) return;
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) gc->clbkFillSurface (surf, col);
}

DLLEXPORT void oapiSetSurfaceColourKey (SURFHANDLE surf, DWORD ck)
{
	if (!surf) return;
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) gc->clbkSetSurfaceColourKey (surf, ck);
}

DLLEXPORT void oapiClearSurfaceColourKey (SURFHANDLE surf)
{
	if (!surf) return;
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	//if (gc) gc->clbClearSurfaceColourKey (surf); // TODO
#ifdef _WIN32
	((LPDIRECTDRAWSURFACE7)surf)->SetColorKey (DDCKEY_SRCBLT, 0);
#endif
}

DLLEXPORT DWORD oapiGetColour (DWORD red, DWORD green, DWORD blue)
{
	return GetSurfColour (red, green, blue);
}

DLLEXPORT void oapiBlt (SURFHANDLE tgt, SURFHANDLE src, int tgtx, int tgty, int srcx, int srcy, int w, int h, DWORD ck)
{
	if (!src || !tgt) return;

	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) {

		if (ck != SURF_NO_CK) {
			static bool bWarnCK = true;
			if (bWarnCK) {
				LogOut_Obsolete (__FUNCTION__, "Colour key argument not supported by graphics client");
				bWarnCK = false;
			}
		}

		dASSERT (gc->clbkBlt (tgt, tgtx, tgty, src, srcx, srcy, w, h), "GraphicsClient::clbkBlt failed");
	}
}

DLLEXPORT void oapiBlt (SURFHANDLE tgt, SURFHANDLE src, RECT *tgtr, RECT *srcr, DWORD ck, DWORD rotation)
{
	if (!src || !tgt) return;

	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) {

		static bool bWarnRot = true;
		if (rotation != SURF_NO_ROTATION) {
			LogOut_Obsolete (__FUNCTION__, "Rotation argument no longer supported");
			bWarnRot = false;
		}

		if (ck != SURF_NO_CK) {
			static bool bWarnCK = true;
			if (bWarnCK) {
				LogOut_Obsolete (__FUNCTION__, "Colour key argument not supported by graphics client");
				bWarnCK = false;
			}
		}
		gc->clbkScaleBlt (tgt, tgtr->left, tgtr->top, tgtr->right-tgtr->left, tgtr->bottom-tgtr->top,
			src, srcr->left, srcr->top, srcr->right-srcr->left, srcr->bottom-srcr->top);
	}
}

DLLEXPORT int oapiBeginBltGroup (SURFHANDLE tgt)
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkBeginBltGroup (tgt) : -1);
}

DLLEXPORT int oapiEndBltGroup ()
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? gc->clbkEndBltGroup () : -1);
}

DLLEXPORT void oapiColourFill (SURFHANDLE tgt, DWORD fillcolor, int tgtx, int tgty, int w, int h)
{
	if (!tgt) return;
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	if (gc) {
		if (w && h)
			gc->clbkFillSurface (tgt, tgtx, tgty, w, h, fillcolor);
		else
			gc->clbkFillSurface (tgt, fillcolor);
	}
}

DLLEXPORT bool oapiAcceptDelayedKey (char key, double interval)
{
	static char lastkey = (char)255;
	static double lastkeytime = 0.0;

	if ((key == lastkey) && td.SysT0-lastkeytime < interval && td.SysT0 > lastkeytime)
		return false;
	lastkey = key;
	lastkeytime = td.SysT0;
	return true;
}

DLLEXPORT LAUNCHPADITEM_HANDLE oapiRegisterLaunchpadItem (LaunchpadItem *item, LAUNCHPADITEM_HANDLE parent)
{
#ifdef _WIN32
	return (LAUNCHPADITEM_HANDLE)g_pOrbiter->Launchpad()->RegisterExtraParam (item, (HTREEITEM)parent);
#else
	return NULL;
#endif
}

DLLEXPORT bool oapiUnregisterLaunchpadItem (LaunchpadItem *item)
{
#ifdef _WIN32
	return g_pOrbiter->Launchpad()->UnregisterExtraParam (item);
#else
	return false;
#endif
}

DLLEXPORT LAUNCHPADITEM_HANDLE oapiFindLaunchpadItem (const char *name, LAUNCHPADITEM_HANDLE parent)
{
#ifdef _WIN32
	return g_pOrbiter->Launchpad()->FindExtraParam (name, (HTREEITEM)parent);
#else
	return NULL;
#endif
}

DLLEXPORT DWORD oapiRegisterCustomCmd (char *label, char *desc, CustomFunc func, void *context)
{
	return g_pOrbiter->RegisterCustomCmd (label, desc, func, context);
}

DLLEXPORT bool oapiUnregisterCustomCmd (int cmdId)
{
	return g_pOrbiter->UnregisterCustomCmd (cmdId);
}

DLLEXPORT int oapiRegisterCustomMenuCmd (const char *label, const char *imagepath, CustomFunc func, void *context)
{
	return g_pOrbiter->RegisterMenuCmd (label, imagepath, func, context);
}

DLLEXPORT void oapiUnregisterCustomMenuCmd (int cmdId)
{
	return g_pOrbiter->UnregisterMenuCmd (cmdId);
}

DLLEXPORT HWND oapiOpenDialog (HINSTANCE hDLLInst, int resourceId, DLGPROC msgProc, void *context)
{
	return g_pOrbiter->OpenDialog (hDLLInst, resourceId, msgProc, context);
}

DLLEXPORT HWND oapiOpenDialogEx (HINSTANCE hDLLInst, int resourceId, DLGPROC msgProc, DWORD flag, void *context)
{
	return g_pOrbiter->OpenDialogEx (hDLLInst, resourceId, msgProc, flag, context);
}

DLLEXPORT void oapiOpenDialog(ImGuiDialog *e)
{
	g_pOrbiter->DlgMgr()->AddEntry(e);
	e->Activate();
}

DLLEXPORT HWND oapiFindDialog (HINSTANCE hDLLInst, int resourceId)
{
	return g_pOrbiter->IsDialog (hDLLInst, resourceId);
}

DLLEXPORT void oapiCloseDialog (HWND hDlg)
{
	g_pOrbiter->CloseDialog (hDlg);
}

DLLEXPORT void oapiCloseDialog(ImGuiDialog *e)
{
	DialogManager *dmgr = g_pOrbiter->DlgMgr();
	if(dmgr)
		dmgr->DelEntry(e);
}

DLLEXPORT void *oapiGetDialogContext (HWND hDlg)
{
	DialogManager *dlgmgr = g_pOrbiter->DlgMgr();
	return (dlgmgr ? dlgmgr->GetDialogContext (hDlg) : NULL);
}

DLLEXPORT bool oapiRegisterWindow (HINSTANCE hDLLInst, HWND hWnd, DWORD flag)
{
	return g_pOrbiter->RegisterWindow (hDLLInst, hWnd, flag); 
}

DLLEXPORT bool oapiAddTitleButton (DWORD msgid, HBITMAP hBmp, DWORD flag)
{
	DialogManager *dlgmgr = g_pOrbiter->DlgMgr();
	return (dlgmgr ? dlgmgr->AddTitleButton (msgid, hBmp, flag) : false);
}

DLLEXPORT DWORD oapiGetTitleButtonState (HWND hDlg, DWORD msgid)
{
	DialogManager *dlgmgr = g_pOrbiter->DlgMgr();
	return (dlgmgr ? dlgmgr->GetTitleButtonState (hDlg, msgid) : 0);
}

DLLEXPORT bool oapiSetTitleButtonState (HWND hDlg, DWORD msgid, DWORD state)
{
	DialogManager *dlgmgr = g_pOrbiter->DlgMgr();
	return (dlgmgr ? dlgmgr->SetTitleButtonState (hDlg, msgid, state) : false);
}

DLLEXPORT INT_PTR oapiDefDialogProc (HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	return OrbiterDefDialogProc (hDlg, uMsg, wParam, lParam);
}

DLLEXPORT bool oapiOpenHelp (HELPCONTEXT *hcontext)
{
	g_pOrbiter->OpenHelp (hcontext);
	return true;
}

DLLEXPORT bool oapiOpenLaunchpadHelp (HELPCONTEXT *hcontext)
{
	g_pOrbiter->OpenLaunchpadHelp (hcontext);
	return true;
}

DLLEXPORT DWORD oapiGetMainMenuVisibilityMode()
{
	CFG_UIPRM &prm = g_pOrbiter->Cfg()->CfgUIPrm;
	return prm.MenuMode;
}

DLLEXPORT void oapiSetMainMenuVisibilityMode (DWORD mode)
{
	CFG_UIPRM &prm = g_pOrbiter->Cfg()->CfgUIPrm;
	prm.MenuMode = mode;
}

DLLEXPORT DWORD oapiGetMainInfoVisibilityMode()
{
	CFG_UIPRM &prm = g_pOrbiter->Cfg()->CfgUIPrm;
	return prm.InfoMode;
}

DLLEXPORT void oapiSetMainInfoVisibilityMode (DWORD mode)
{
	CFG_UIPRM &prm = g_pOrbiter->Cfg()->CfgUIPrm;
	prm.InfoMode = mode;
}

DLLEXPORT FILEHANDLE oapiOpenFile (const char *fname, FileAccessMode mode, PathRoot root)
{
	char cbuf[512];
	switch (root) {
	case CONFIG:
		strcpy (cbuf, g_pOrbiter->Cfg()->ConfigPathNoext (fname));
		break;
	case SCENARIOS:
		strcpy (cbuf, g_pOrbiter->ScnPath (fname));
		break;
	case TEXTURES:
		strcpy (cbuf, g_pOrbiter->TexPath (fname));
		break;
	case TEXTURES2:
		strcpy (cbuf, g_pOrbiter->HTexPath (fname));
		break;
	case MESHES:
		strcpy (cbuf, g_pOrbiter->MeshPath (fname));
		break;
	default:
		strcpy (cbuf, fname);
		break;
	}

	switch (mode) {
	case FILE_IN:
		return (FILEHANDLE)(new ifstream (cbuf));
	case FILE_IN_ZEROONFAIL: {
		ifstream *ifs = new ifstream (cbuf);
		if (ifs->fail()) {
			delete ifs;
			ifs = 0;
		}
		return (FILEHANDLE)ifs;
		}
	case FILE_OUT:
		TRACENEW; return (FILEHANDLE)(new ofstream (cbuf));
	case FILE_APP:
		TRACENEW; return (FILEHANDLE)(new ofstream (cbuf, ios::app));
	}
	return 0;
}

DLLEXPORT void oapiCloseFile (FILEHANDLE file, FileAccessMode mode)
{
	if (file) {
		switch (mode) {
		case FILE_IN:
		case FILE_IN_ZEROONFAIL:
			delete (ifstream*)file;
			break;
		case FILE_OUT:
		case FILE_APP:
			delete (ofstream*)file;
			break;
		}
	}
}

DLLEXPORT bool oapiSaveScenario (const char *fname, const char *desc)
{
	return g_pOrbiter->SaveScenario (fname, desc, 1);
}

DLLEXPORT void oapiWriteLine (FILEHANDLE file, char *line)
{
	ofstream &ofs = *(ofstream*)file;
	ofs << line << endl;
}

DLLEXPORT void oapiWriteLog (char *line)
{
	LOGOUT (line);
}

DLLEXPORT void oapiExitOrbiter(int code)
{
#ifdef _WIN32
	exit(code);
#else
	// May be called from a script thread. Like ExitProcess on Windows, end the
	// process without running module destructors while other threads are alive.
	fflush(nullptr);
	_exit(code);
#endif
}

DLLEXPORT void oapiWriteLogV (const char *format, ...)
{
#ifdef GENERATE_LOG
	va_list ap;
	va_start(ap, format);
	LogOutVA(format, ap);
	va_end(ap);
#endif
}

DLLEXPORT void __writeLogError(const char *func, const char *file, int line, const char *format, ...)
{
#ifdef GENERATE_LOG
	va_list ap;
	va_start(ap, format);
	LogOut_ErrorVA(func, file, line, format, ap);
	va_end(ap);
#endif
}

DLLEXPORT void oapiWriteScenario_string (FILEHANDLE file, char *item, char *string)
{
	ofstream &ofs = *(ofstream*)file;
	ofs << "  " << item << ' ' << string << endl;
}

DLLEXPORT void oapiWriteScenario_int (FILEHANDLE file, char *item, int i)
{
	ofstream &ofs = *(ofstream*)file;
	ofs << "  " << item << ' ' << i << endl;
}

DLLEXPORT void oapiWriteScenario_float (FILEHANDLE file, char *item, double d)
{
	ofstream &ofs = *(ofstream*)file;
	FltFormat f{ 6 }; // default precision: 6
	ofs << "  " << item << ' ' << f(d) << endl;
}

DLLEXPORT void oapiWriteScenario_vec (FILEHANDLE file, char *item, const VECTOR3 &vec)
{
	ofstream &ofs = *(ofstream*)file;
	FltFormat f{ 6 }; // default precision: 6
	ofs << "  " << item << ' ' << f(vec.x) << ' ' << f(vec.y) << ' ' << f(vec.z) << endl;
}

DLLEXPORT bool oapiReadScenario_nextline (FILEHANDLE file, char *&line)
{
	ifstream &ifs = *(ifstream*)file;
	char *cbuf = readline(ifs);
	if (!cbuf) return false;
	line = trim_string (cbuf);
	if (!_stricmp (line, "END")) return false;
	return true;
}

DLLEXPORT void oapiWriteItem_string (FILEHANDLE file, char *item, char *string)
{
	ofstream &ofs = *(ofstream*)file;
	ofs << item << " = " << string << endl;
}

DLLEXPORT void oapiWriteItem_float (FILEHANDLE file, char *item, double d)
{
	ofstream &ofs = *(ofstream*)file;
	ofs << item << " = " << d << endl;
}

DLLEXPORT void oapiWriteItem_int (FILEHANDLE file, char *item, int i)
{
	ofstream &ofs = *(ofstream*)file;
	ofs << item << " = " << i << endl;
}

DLLEXPORT void oapiWriteItem_bool (FILEHANDLE file, char *item, bool b)
{
	ofstream &ofs = *(ofstream*)file;
	ofs << item << " = " << (b ? "TRUE":"FALSE") << endl;
}

DLLEXPORT void oapiWriteItem_vec (FILEHANDLE file, char *item, const VECTOR3 &vec)
{
	ofstream &ofs = *(ofstream*)file;
	ofs << item << " = " << vec.x << ' ' << vec.y << ' ' << vec.z << endl;
}

DLLEXPORT bool oapiReadItem_string (FILEHANDLE f, char *item, char *string)
{
	return GetItemString (*(ifstream*)f, item, string);
}

DLLEXPORT bool oapiReadItem_float (FILEHANDLE f, char *item, double &val)
{
	return GetItemReal (*(ifstream*)f, item, val);
}

DLLEXPORT bool oapiReadItem_int (FILEHANDLE f, char *item, int &val)
{
	return GetItemInt (*(ifstream*)f, item, val);
}

DLLEXPORT bool oapiReadItem_bool (FILEHANDLE f, char *item, bool &val)
{
	return GetItemBool (*(ifstream*)f, item, val);
}

DLLEXPORT bool oapiReadItem_vec (FILEHANDLE f, char *item, VECTOR3 &val)
{
	Vector vec;
	bool res = GetItemVector (*(ifstream*)f, item, vec);
	val.x = vec.x;
	val.y = vec.y;
	val.z = vec.z;
	return res;
}

DLLEXPORT void oapiOpenInputBox (char *title, bool (*Clbk)(void*,char*,void*), char *buf, int vislen, void *usrdata)
{
	g_input->Open (title, buf, vislen, (InputBox::Callbk)Clbk, usrdata);
}

DLLEXPORT void oapiOpenInputBoxEx (const char *title, bool (*Clbk_enter)(void*,char*,void*), bool (*Clbk_cancel)(void*,char*,void*),
	char *buf, int vislen, void *usrdata, DWORD flags)
{
	g_input->OpenEx (title, buf, vislen, (InputBox::Callbk)Clbk_enter, (InputBox::Callbk)Clbk_cancel, usrdata, flags);
}

DLLEXPORT bool oapiSimulateBufferedKey (DWORD key, DWORD *mod, DWORD nmod, bool onRunningOnly)
{
	return g_pOrbiter->SendKbdBuffered (key, mod, nmod, onRunningOnly);
}

DLLEXPORT bool oapiSimulateImmediateKey (char kstate[256], bool onRunningOnly)
{
	return g_pOrbiter->SendKbdImmediate (kstate, onRunningOnly);
}

DLLEXPORT const char *oapiGetKeyState ()
{
	return g_pOrbiter->KeyState();
}

DLLEXPORT NOTEHANDLE oapiCreateAnnotation (bool exclusive, double size, const VECTOR3 &col)
{
	COLORREF c = ((int)(col.z*255.99) << 16) + ((int)(col.y*255.99) << 8) + (int)(col.x*255.99);
	return (NOTEHANDLE)g_pOrbiter->CreateAnnotation (exclusive, size, c);
}

DLLEXPORT void oapiAnnotationSetPos (NOTEHANDLE hNote, double x1, double y1, double x2, double y2)
{
	if (hNote) {
		oapi::ScreenAnnotation *sn = (oapi::ScreenAnnotation*)hNote;
		sn->SetPosition (x1, y1, x2, y2);
	}
}

DLLEXPORT void oapiAnnotationSetSize (NOTEHANDLE hNote, double size)
{
	if (hNote) {
		oapi::ScreenAnnotation *sn = (oapi::ScreenAnnotation*)hNote;
		sn->SetSize (size);
	}
}

DLLEXPORT void oapiAnnotationSetColour (NOTEHANDLE hNote, const VECTOR3 &col)
{
	if (hNote) {
		oapi::ScreenAnnotation *sn = (oapi::ScreenAnnotation*)hNote;
		sn->SetColour (col);
	}
}

DLLEXPORT void oapiAnnotationSetText (NOTEHANDLE hNote, char *note)
{
	if (hNote) {
		oapi::ScreenAnnotation *sn = (oapi::ScreenAnnotation*)hNote;
		if (note) sn->SetText (note);
		else sn->ClearText();
	}
}

DLLEXPORT bool oapiDelAnnotation (NOTEHANDLE hNote)
{
	if (hNote)
		return g_pOrbiter->DeleteAnnotation ((oapi::ScreenAnnotation*)hNote);
	else
		return false;
}

DLLEXPORT char *oapiDebugString ()
{
	return DBG_MSG;
}

DLLEXPORT void oapiDebugString(const char* str)
{
	oapi::GraphicsClient* gc = g_pOrbiter->GetGraphicsClient();
	if (gc) gc->clbkDebugString(str);
}

DLLEXPORT double oapiRand ()
{
	static double irmax = 1.0/(double)RAND_MAX;
	return (double)rand() * irmax;
}

DLLEXPORT DWORD oapiDeflate (const BYTE *inp, DWORD ninp, BYTE *outp, DWORD noutp)
{
	int ret, ndata;
	z_stream strm;
	strm.zalloc = Z_NULL;
	strm.zfree = Z_NULL;
	strm.opaque = Z_NULL;
	ret = deflateInit(&strm, Z_DEFAULT_COMPRESSION);

	strm.avail_in = ninp;
	strm.next_in = (BYTE*)inp;

	strm.avail_out = noutp;
	strm.next_out = outp;
	ret = deflate(&strm, Z_FINISH);
	ndata = (ret == Z_STREAM_END ? noutp - strm.avail_out : 0);

	deflateEnd(&strm);
	return ndata;
}

DLLEXPORT DWORD oapiInflate (const BYTE *inp, DWORD ninp, BYTE *outp, DWORD noutp)
{
	uLongf ndata = noutp;
	if (uncompress (outp, &ndata, inp, ninp) != Z_OK)
		return 0;
	return (DWORD)ndata;
}

// ------------------------------------------------------------------------------
// Undocumented interface functions
// ------------------------------------------------------------------------------

DLLEXPORT void InitLib (HINSTANCE hModule)
{
	typedef void (*OPC_DLLInit)(HINSTANCE hDLL);
	OPC_DLLInit DLLInit;
	char cbuf[256], mname[256], *mp;
	int i, len;

	if (td.SimT0 < 1) {
		// don't write during simulation, since unnecessary file access
		// can cause time waste
		GetModuleFileName (hModule, mname, 256);
		for (i = 0, mp = mname; mname[i]; i++)
			if (mname[i] == '\\') mp = mname+i+1;
		sprintf (cbuf, "Module %s ", mp);
		if ((len = strlen(cbuf)) < 30) {
			for (i = len; i < 30; i++) cbuf[i] = '.';
			cbuf[i] = '\0';
		}

		char *(*mdate)() = (char*(*)())GetProcAddress (hModule, "ModuleDate");
		if (mdate) {
			int Date2Int (char *date);
			sprintf (cbuf+strlen(cbuf), " [Build %06d", Date2Int(mdate()));
		} else {
			strcat (cbuf, " [Build ******");
		}

		int (*fversion)() = (int(*)())GetProcAddress (hModule, "GetModuleVersion");
		if (fversion) {
			sprintf (cbuf+strlen(cbuf), ", API %06d]", fversion());
		} else {
			strcat (cbuf, ", API ******]");
		}

		LOGOUT (cbuf);
	}

	DLLInit = (OPC_DLLInit)GetProcAddress (hModule, "InitModule");
	if (!DLLInit) DLLInit = (OPC_DLLInit)GetProcAddress (hModule, "opcDLLInit");
	if (DLLInit) (*DLLInit)(hModule);
}

DLLEXPORT void ExitLib (HINSTANCE hModule)
{
	typedef void (*OPC_DLLExit)(HINSTANCE hDLL);
	OPC_DLLExit DLLExit;
	DLLExit = (OPC_DLLExit)GetProcAddress (hModule, "ExitModule");
	if (!DLLExit) DLLExit = (OPC_DLLExit)GetProcAddress (hModule, "opcDLLExit");
	if (DLLExit) (*DLLExit)(hModule);
}

DLLEXPORT int Date2Int (char *date)
{
	static const char *mstr[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
	char ms[32];
	int day, month, year, v;
	sscanf (date, "%s%d%d", ms, &day, &year);
	for (month = 0; month < 12; month++)
		if (!_strnicmp (ms, mstr[month], 3)) break;
	v = (year%100)*10000 + (month+1)*100 + day;
	return v;
}

DLLEXPORT void WriteScenario_state (FILEHANDLE f, char *tag, const AnimState &s)
{
	char cbuf[256];
	sprintf (cbuf, "%d %0.4f", s.action-1, s.pos);
	oapiWriteScenario_string (f, tag, cbuf);
}

DLLEXPORT void sscan_state (char *str, AnimState &s)
{
	int a;
	double p;
	sscanf (str, "%d%lf", &a, &p);
	s.action = (AnimState::Action)(a+1);
	s.pos = p;
}
