// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// ==============================================================
//              This file is part of ORBITER
//          Copyright 2000-2026 Martin Schweiger
//
// Vessel.cpp
// Implementation of class Vessel
//
// Description:
//     The Vessel class is used to define all manmade spaceborne
//     objects (spacecraft, stations etc.) which are exposed to
//     the ambient gravitational field (but do not themselves
//     contribute to the field) and are optionally self-propelled.
//
// Inheritance:
//     Body --> RigidBody --> Vessel
// ==============================================================

#define OAPI_IMPLEMENTATION

#include <algorithm>
#include "Orbiter.h"
#include "Vessel.h"
#include "Parallel.h"
#include "Audio/AudioSystem.h"
#include "Sea.h"
#include "Relativity.h"
#include "RelTravel.h"
#include "WarpFlight.h"
#include "SuperVessel.h"
#include "Config.h"
#include "Camera.h"
#include "Pane.h"
#include "Panel2D.h"
#include "Element.h"
#include "Psys.h"
#include "BlackHole.h"
#include "Base.h"
#include "Mfd.h"
#include "Keymap.h"
#include "Log.h"
#include "Dialogs.h"
#include "State.h"
#include "Util.h"
#include "elevmgr.h"
#include "GroundScatter.h"
#include "ProcTerrain.h"
#include "Cities.h"
#include "Debris.h"
#include "PiecePrep.h"
#include "GroundCull.h"
#include "Replay.h"
#include "GenericVessel.h"
#include "VesselFx.h" // (fx lane)
#include "StackBreak.h"
#include "VesselStack.h" // [stacks]
#include <fstream>
#include <sstream>
#include <functional>
#include <random>
#include <iomanip>
#include "MenuInfoBar.h"
#include <stdio.h>
#include <stdlib.h>
#include <string>

using namespace std;

extern Orbiter *g_pOrbiter;
extern Vessel *g_focusobj;
extern Camera *g_camera;
extern Pane *g_pane;
extern Select *g_select;
extern InputBox *g_input;
extern TimeData td;
extern PlanetarySystem *g_psys;
extern bool g_bStateUpdate;

extern char DBG_MSG[256];

const double KEYDELAY = 0.5;
const double MIN_DOCK_DIST = 0.5;
const double DOCK_REFUSE_DIST = 2.0;   // docking ports closing within this distance ...
const double DOCK_REFUSE_OFFSET = 1.0; // ... and this offset from each other's axis are docking (or refused)

const char noclass[] = "unknown";
const double holdaltDT = 0.1; // update interval for "hold altitude" mode

static VECTOR3 DefExhaustDir[4] = {{0,0,-1}, {0,0,1}, {0,-1,0}, {0,0,-1}};
static Vector DefAttExhaustDir[12] = {
	Vector(0,-1,0), Vector(0,1,0), Vector(0,1,0), Vector(0,-1,0),
	Vector(-1,0,0), Vector(1,0,0), Vector(1,0,0), Vector(-1,0,0),
	Vector(0,-1,0), Vector(0,1,0), Vector(0,1,0), Vector(0,-1,0)
};

// ==============================================================
// class Vessel
// ==============================================================

Vessel::Vessel (const PlanetarySystem *psys, const char *_name, const char *_classname, const VESSELSTATUS &status)
: VesselBase()
{
	name = _name;

	if (!_classname) _classname = _name;
	classname = new char[strlen(_classname)+1]; TRACENEW
	strcpy (classname, _classname);

	ifstream classf;
	if (!OpenClassConfig (classf))
		g_pOrbiter->TerminateOnError(); // PANIC!

	// Set defaults
	DefaultGenericCaps ();
	SetDefaultState ();

	// Load class DLL module if available
	LoadModule (classf);

	// Set class capabilities
	SetClassCaps (classf);

	el = new Elements; TRACENEW

	// Set status from parameters
	SetState (status);
	Setup ();
	PostCreation ();
	InitSupervessel (false); // bind vessel into superstructure if applicable
}

// ==============================================================

Vessel::Vessel (const PlanetarySystem *psys, const char *_name, const char *_classname, const void *status)
: VesselBase()
{
	name = _name;

	if (!_classname) _classname = _name;
	classname = new char[strlen(_classname)+1]; TRACENEW
	strcpy (classname, _classname);

	ifstream classf;
	if (!OpenClassConfig (classf))
		g_pOrbiter->TerminateOnError(); // PANIC!

	// Set defaults
	DefaultGenericCaps ();
	SetDefaultState ();

	// Load class DLL module if available
	LoadModule (classf);

	// Set class capabilities
	SetClassCaps (classf);

	el = new Elements; TRACENEW

	// Set status from parameters
	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkSetStateEx (status);
	else
		SetStateEx (status);
	Setup ();
	PostCreation ();
	InitSupervessel (false); // bind vessel into superstructure if applicable
}

// ==============================================================

Vessel::Vessel (const PlanetarySystem *psys, const char *_name, const char *_classname, ifstream &ifs)
: VesselBase()
{
	char cbuf[256];

	sprintf (cbuf, "%s (%s)", _classname ? _classname : _name, _name);
	g_pOrbiter->OutputLoadStatus (cbuf, 0);

	name = _name;

	if (!_classname) _classname = _name;
	classname = new char[strlen(_classname)+1]; TRACENEW
	strcpy (classname, _classname);

	ifstream classf;
	if (!OpenClassConfig (classf))
		g_pOrbiter->TerminateOnError(); // PANIC!

	// Set defaults
	DefaultGenericCaps ();
	SetDefaultState ();

	// Load class DLL module if available
	LoadModule (classf);

	// Set class capabilities
	SetClassCaps (classf);

	el = new Elements; TRACENEW

	// Read status from scenario file
	Read (ifs);
	Setup ();

	// note that PostCreation is not called at this point, because vessels
	// created from the scenario stream get post-created by psys
	// once all are created.
}

// ==============================================================

Vessel::~Vessel ()
{
	FRecorder_Clear();
	ClearDockDefinitions ();
	if (modIntf.ovcExit) modIntf.ovcExit(modIntf.v);
	if (modIntf.coreCreated) {
		if (modIntf.defCreated) generic_vessel::Destroy (modIntf.v);
		else delete modIntf.v;
	}
	if (classname) {
		delete []classname;
		classname = NULL;
	}
	ClearMeshes();
	vfx::Destroy (m_fx); // (fx lane: its thruster lights go with the light emitters below)
	ClearThrusterDefinitions();
	ClearPropellantResources();
	ClearAirfoilDefinitions();
	ClearControlSurfaceDefinitions();
	ClearVariableDragElements();
	ClearBeacons();
	ClearAttachments();
	ClearAnimSeqs(); // obsolete
	ClearAnimations (false);
	ClearTouchdownPoints();
	ClearReentryStreams();
	ClearLightEmitters();
	UnregisterMFDModes();

	if (xpdr) {
		g_psys->BroadcastVessel (MSG_KILLNAVSENDER, xpdr);
		delete xpdr;
	}
	if (nnav) {
		delete []nav;
		nav = NULL;
	}
	if (onlinehelp) {
		delete []onlinehelp;
		onlinehelp = NULL;
	}

	delete[]forcevec;
	delete[]forcepos;

	ClearModule();
	g_pOrbiter->UpdateDeallocationProgress();
}

// ==============================================================

// Further folders of vessel class cfgs (<dir>/Vessels/<class>.cfg), after
// Config/: ORBITER_CONFIG_PATH (':' or ';' between them; the tests' own
// classes, TestConfig, kept out of Config/Vessels so that the scenario
// builder lists only real ones)
static bool OpenExtraClassConfig (ifstream &f, const char *classname)
{
	static const std::vector<std::string> dirs = [] {
		std::vector<std::string> d;
		const char *e = getenv ("ORBITER_CONFIG_PATH");
		std::string s = e ? e : "", x;
		std::stringstream ss (s);
		while (std::getline (ss, x, s.find (';') != std::string::npos ? ';' : ':')) {
			while (!x.empty() && (x.back() == '/' || x.back() == '\\')) x.pop_back();
			if (!x.empty()) d.push_back (x);
		}
		return d;
	}();
	for (const std::string &d : dirs) {
		std::string path = d + "/Vessels/" + classname + ".cfg";
		f.clear ();
		f.open (path);
		if (f.good()) return true;
	}
	f.clear ();
	return false;
}

bool Vessel::ClassExists (const char *classname)
{
	if (!classname || !*classname) return false;
	if (!generic_vessel::DefPath (classname).empty()) return true;
	char cbuf[256];
	snprintf (cbuf, sizeof (cbuf), "Vessels\\%s", classname);
	ifstream f (g_pOrbiter->ConfigPath (cbuf));
	if (f.good()) return true;
	ifstream g (g_pOrbiter->ConfigPath (cbuf + 8));
	if (g.good()) return true;
	ifstream h;
	return OpenExtraClassConfig (h, classname);
}

bool Vessel::OpenConfigFile (ifstream &cfgfile) const
{
	char cbuf[256];
	strcpy (cbuf, "Vessels\\");
	strcat (cbuf, classname ? classname : name.c_str());
	// first search in $CONFIGDIR\Vessels
	cfgfile.open (g_pOrbiter->ConfigPath (cbuf));
	if (cfgfile.good()) return true;
	else cfgfile.clear();
	// next search in $CONFIGDIR
	cfgfile.open (g_pOrbiter->ConfigPath (cbuf+8));
	if (cfgfile.good()) return true;
	cfgfile.clear();
	// then in ORBITER_CONFIG_PATH's folders
	if (OpenExtraClassConfig (cfgfile, classname ? classname : name.c_str())) return true;
	else {
		cfgfile.clear();
		LOGOUT_ERR_FILENOTFOUND_MSG(g_pOrbiter->ConfigPath(cbuf + 8), "No vessel class configuration file found for: %s", classname ? classname : name.c_str());
		//LogOut (">>> ERROR: No vessel class configuration file found for:");
		//LOGOUT_ERR(classname ? classname : name);
		return false;
	}
}

bool Vessel::OpenClassConfig (ifstream &cfgfile)
{
	// a vessel definition wins; a cfg beside it is optional (and not fatal
	// when missing)
	defPath = generic_vessel::DefPath (classname ? classname : name.c_str());
	if (defPath.empty()) {
		// (no definition and no cfg: not fatal; a plain vessel with the
		// default caps, and an error in the log)
		if (OpenConfigFile (cfgfile)) return true;
		LOGOUT_ERR ("Vessel %s: no class configuration for class %s: the vessel is created as a plain vessel with default parameters",
			name.c_str(), classname ? classname : name.c_str());
		return true;
	}
	char cbuf[256];
	snprintf (cbuf, sizeof (cbuf), "Vessels\\%s", classname ? classname : name.c_str());
	cfgfile.open (g_pOrbiter->ConfigPath (cbuf));
	if (!cfgfile.good()) {
		cfgfile.clear();
		cfgfile.open (g_pOrbiter->ConfigPath (cbuf + 8));
		if (!cfgfile.good()) cfgfile.clear(), OpenExtraClassConfig (cfgfile, classname ? classname : name.c_str());
	}
	return true;
}

// ==============================================================

void Vessel::SetClassCaps (ifstream &classf)
{
	// Query module for caps
	if (modIntf.v->Version() >= 1)      // VESSEL2 interface
		((VESSEL2*)modIntf.v)->clbkSetClassCaps ((FILEHANDLE)&classf);

	// Read specs from class or vessel cfg file (not for a definition's
	// vessel: the definition wins over a cfg beside it)
	if (modIntf.defCreated) {
		if (classf.is_open())
			LOGOUT_WARN ("Vessel class %s: Vessels/%s/vessel.def is used; the class cfg's vessel parameters are ignored", classname, classname);
	} else
		ReadGenericCaps (classf);
}

// ==============================================================

void Vessel::SetDefaultState ()
{
	int i;

	VesselBase::SetDefaultState ();

	Flin.Set (0,0,0);  // sum of linear forces
	Amom.Set (0,0,0);  // torque (sum of angular moments)
	Flin_add.Set (0,0,0);
	Amom_add.Set (0,0,0);
	Thrust.Set (0,0,0);
	Weight.Set (0,0,0);
	weight_valid        = false;
	torque_valid        = false;
	fmass = pfmass      = 0.0;
	cbody               = 0;
	landtgt             = 0;
	nport               = (DWORD)-1;
	lstatus             = 0;
	navmode             = 0;
	surfprm_valid       = false;
	pyp_valid           = false;
	closedock.dist      = 1e50;
	closedock.vessel    = 0;
	closedock.dock      = 0;
	undock_t            = -1000;
	proxyvessel         = 0;
	supervessel         = 0;
	attmode             = 1;
	ctrlsurfmode        = 0;
	for (i = 0; i < 6; i++)
		ctrlsurf_level[i].ttgt = ctrlsurf_level[i].ptgt = ctrlsurf_level[i].curr = 0.0;
	CtrlSurfSyncMode    = 0;
	for (i = 0; i < 2; i++)
		wbrake[i] = wbrake_permanent[i] = wbrake_override[i] = 0.0;
	nosesteering        = false;
	nosewheeldir        = 0.0;
	nosewheelkey        = 0.0;
	bGroundProximity    = false;
	sp.is_in_atm        = false;
	m_bThrustEngaged    = false;
	bForceActive        = false;
	rpressure           = g_pOrbiter->Cfg()->CfgPhysicsPrm.bRadiationPressure;
	Lift = Drag = SideForce = 0.0;
	attach_status.pname = 0;
	hudskp              = NULL;
	next_hullvtx        = 0;

	lightfac            = 1.0;
	lightfac_T0 = lightfac_T1 = -1.0;

	nforcevec = 0;
	forcevecbuf = 10;
	forcevec = new Vector[forcevecbuf];
	forcepos = new Vector[forcevecbuf];

	proxyT    = -(double)rand()*100.0/(double)RAND_MAX - 1.0;
	commsT    = -(double)rand()*5.0/(double)RAND_MAX - 1.0;
	// distribute update times
	FRecorder_Reset();
}

// ==============================================================

void Vessel::DefaultGenericCaps ()
{
	int i;

	meshlist           = 0;
	nmesh              = 0;
	mesh_crc           = 0;
	nanim              = 0;
	size               = 10.0;
	clipradius         = 0.0; // flag for clipradius=size
	vislimit           = spotlimit = 1e-3;
	emass              = 1e3;
	m_defaultIsp       = 5e4;
	cog_elev           = 5.0;
	CWz[0]             = 0.1;
	CWz[1]             = 0.3;
	CWx                = 0.3;
	CWy                = 0.3;
	bCWexplicit        = false;
	wingaspect         = 1.0;
	wingeff            = 2.8;
	trim_scale         = 0.0;
	for (i = 0; i < 6; i++)
		ctrlsurf_level[i].delay = 1.0;
	bElevTrim          = false;
	pitch_moment_scale = 0.0;
	bank_moment_scale  = 0.0;
	cs.Set             (20,20,20);
	rdrag.Set          (0.01,0.01,0.01);
	campos.Set         (0,0,0);
	camdir0.Set        (0,0,1);    // "forward"
	camtilt0           = 0.0;
	camcatchangle      = RAD*5.0;
	camdp_left = camdp_right = 0.8*Pi;
	camdt_up   = camdt_down  = 0.8*Pi05;

	// Default (arbitrary) touchdown points
	// This is only a security measure if SetTouchdownPoints is not called
	mu                 = 0.5;  // default isotropic/lateral friction coefficient
	mu_lng             = 0.1;  // default longitudinal friction coefficient
	TOUCHDOWNVTX tdvtx[3];
	tdvtx[0].pos = _V( 0,-2,10);
	tdvtx[1].pos = _V(-3,-2,-5);
	tdvtx[2].pos = _V( 3,-2,-5);
	for (i = 0; i < 3; i++) {
		tdvtx[i].stiffness = 1e6;
		tdvtx[i].damping   = 1e5;
		tdvtx[i].mu        = mu;
		tdvtx[i].mu_lng    = mu_lng;
	}
	ntouchdown_vtx = 0;
	SetTouchdownPoints (tdvtx, 3);
	max_wbrake_F       = 1e5;

	ndock              = 0;
	dockmode           = 1;
	npattach=ncattach  = 0;
	attach             = 0;
	enablefocus        = true;
	extpassmesh        = false;
	nexhaust           = 0;
	noexhaust          = 0;
	ncontrail          = 0;
	nreentrystream     = 0;
	nemitter           = 0;
	ntank              = 0;
	def_tank           = 0;
	for (i = 0; i < 6; i++)
		max_angular_moment[i] = 0.0;

	nairfoil           = 0;
	nctrlsurf          = 0;
	ndragel            = 0;
	nnav               = 0;
	nbeacon            = 0;
	exhaust_id         = 0;
	animcount          = 0;
	nanimseq           = 0; // obsolete
	LiftCoeff          = 0;
	burnfuel           = g_pOrbiter->Cfg()->CfgLogicPrm.bLimitedFuel;
	xpdr               = 0;

	nmfdmode           = 0;

	reentry.do_render  = true;
	reentry.lscale     = 9.0f;
	reentry.wscale     = 2.0f;
	reentry.plimit     = 6e7f;
	reentry.tex        = 0;
	onlinehelp         = 0;
}

// ==============================================================

void Vessel::ReadGenericCaps (ifstream &ifs)
{
	char item[256], cbuf[256];
	UINT i;
	VECTOR3 tmp;
	double d;
	bool b;

	// recursively read base class specs
	if (GetItemString (ifs, "BaseClass", cbuf)) {
		ifstream basef (g_pOrbiter->ConfigPath (cbuf));
		if (basef) ReadGenericCaps (basef);
	}

	// read base class parameters
	RigidBody::ReadGenericCaps (ifs);

	if (GetItemString(ifs, "MeshName", cbuf)) {
		// preload mesh template (globally, so that the graphics client learns its file name)
		MESHHANDLE mesh = (MESHHANDLE)g_pOrbiter->LoadMeshGlobal(cbuf);
		if (mesh)
			AddMesh(mesh);
		else // (not fatal: the vessel flies without its mesh; fork change, plan item C1)
			LOGOUT_ERR ("Vessel class %s: mesh %s not found; the vessel has no mesh", classname, cbuf);
	}

	if (GetItemString (ifs, "CollisionHull", cbuf))
		TouchdownPointsFromFile (cbuf);

	if (onlinehelp) {
		delete []onlinehelp;
		onlinehelp = NULL;
	}
	if (GetItemString (ifs, "Help", cbuf)) {
		onlinehelp = new char[strlen(cbuf)+1]; TRACENEW
		strcpy (onlinehelp, cbuf);
	}
		
	GetItemBool   (ifs, "EnableFocus", enablefocus);
	GetItemReal   (ifs, "Size", size);
	GetItemReal   (ifs, "ClipRadius", clipradius);
	GetItemReal   (ifs, "Mass", emass);
	GetItemVector (ifs, "AlbedoRGB", albedo);

	// init transponder
	if (GetItemBool (ifs, "EnableXPDR", b) && b) {
		if (!xpdr) { xpdr = new Nav_XPDR (this, NAV_RADIO_FREQ_MIN); TRACENEW }
		int step;
		if (GetItemInt (ifs, "XPDR", step)) xpdr->SetStep (step);
	}

	// fuel resources
	for (i = 0;; i++) {
		double maxmass, efficiency = 1.0;
		sprintf (item, "PropellantResource%d", i+1);
		if (!GetItemString (ifs, item, cbuf)) break;
		if (sscanf (cbuf, "%lf%lf", &maxmass, &efficiency))
			CreatePropellantResource (maxmass, -1, efficiency);
	}

	if (!ntank && GetItemReal (ifs, "MaxFuel", d)) { // obsolete
		if (ntank) SetPropellantMaxMass (tank[0], d);
		else       CreatePropellantResource (d);
	}

	GetItemReal   (ifs, "Isp", m_defaultIsp);

	if (GetItemReal (ifs, "MaxMainThrust", d))
		SetMaxThrust_old (ENGINE_MAIN, d);
	if (GetItemReal (ifs, "MaxRetroThrust", d))
		SetMaxThrust_old (ENGINE_RETRO, d);
	if (GetItemReal (ifs, "MaxHoverThrust", d))
		SetMaxThrust_old (ENGINE_HOVER, d);
	if (GetItemReal (ifs, "MaxAttitudeThrust", d))
		CreateDefaultAttitudeSet (d);

	if (GetItemString (ifs, "TouchdownPoints", cbuf)) {
		TOUCHDOWNVTX tdvtx[3];
		for (i = 0; i < 3; i++) {
			tdvtx[i].stiffness = 1e6;
			tdvtx[i].damping   = 1e5;
			tdvtx[i].mu        = mu;
			tdvtx[i].mu_lng    = mu_lng;
		}
		if (sscanf (cbuf, "%lf%lf%lf%lf%lf%lf%lf%lf%lf",
			&tdvtx[0].pos.x, &tdvtx[0].pos.y, &tdvtx[0].pos.z,
			&tdvtx[1].pos.x, &tdvtx[1].pos.y, &tdvtx[1].pos.z,
			&tdvtx[2].pos.x, &tdvtx[2].pos.y, &tdvtx[2].pos.z) == 9)
			SetTouchdownPoints (tdvtx, 3);
	} else 
		GetItemReal (ifs, "COG_OverGround", cog_elev);  // obsolete

	if (GetItemString (ifs, "CW", cbuf)) {
		sscanf (cbuf, "%lf%lf%lf%lf", CWz, CWz+1, &CWx, &CWy);
		bCWexplicit = true;
	}
	GetItemReal   (ifs, "WingAspect", wingaspect);
	GetItemReal   (ifs, "WingEffectiveness", wingeff);
	GetItemVector (ifs, "CrossSections", cs);
	GetItemVector (ifs, "RotResistance", rdrag);
	GetItemVector (ifs, "CameraOffset", campos);

	Vector ref, dir, rot;
	if (GetItemVector (ifs, "DockRef", ref) &&
		GetItemVector (ifs, "DockDir", dir) &&
		GetItemVector (ifs, "DockRot", rot)) {
		if (ndock) SetDockParams (dock[0], ref, dir, rot);
		else       CreateDock (ref, dir, rot);
	}


	// main engine exhaust refs
	if (m_thrusterGroupDef[0].ts.size()) {
		for (i = 0;; i++) {
			sprintf (cbuf, "MEngineRef%d", i+1);
			if (!GetItemVECTOR (ifs, cbuf, tmp)) break;
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[0].ts[0], NULL, &tmp, NULL, 16.0, 1.0, 0.0, 0.0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	// retro engine exhaust refs
	if (m_thrusterGroupDef[1].ts.size()) {
		for (i = 0;; i++) {
			sprintf (cbuf, "REngineRef%d", i+1);
			if (!GetItemVECTOR (ifs, cbuf, tmp)) break;
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[1].ts[0], NULL, &tmp, NULL, 8.0, 0.5, 0.0, 0.0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	// hover engine exhaust refs
	if (m_thrusterGroupDef[2].ts.size()) {
		for (i = 0;; i++) {
			sprintf (cbuf, "HEngineRef%d", i+1);
			if (!GetItemVECTOR (ifs, cbuf, tmp)) break;
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[2].ts[0], NULL, &tmp, NULL, 12.0, 1.0, 0.0, 0.0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	// attitude thruster exhaust refs
	if (GetItemVECTOR (ifs, "AttRefX00", tmp)) {
		if (m_thrusterGroupDef[THGROUP_ATT_PITCHUP].ts.size() >= 1) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_PITCHUP].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
		if (m_thrusterGroupDef[THGROUP_ATT_UP].ts.size()) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_UP].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	if (GetItemVECTOR (ifs, "AttRefX01", tmp)) {
		if (m_thrusterGroupDef[THGROUP_ATT_PITCHUP].ts.size() >= 2) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_PITCHUP].ts[1], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
		if (m_thrusterGroupDef[THGROUP_ATT_DOWN].ts.size()) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_DOWN].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	if (GetItemVECTOR (ifs, "AttRefX10", tmp)) {
		if (m_thrusterGroupDef[THGROUP_ATT_PITCHDOWN].ts.size() >= 1) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_PITCHDOWN].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
		if (m_thrusterGroupDef[THGROUP_ATT_DOWN].ts.size()) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_DOWN].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	if (GetItemVECTOR (ifs, "AttRefX11", tmp)) {
		if (m_thrusterGroupDef[THGROUP_ATT_PITCHDOWN].ts.size() >= 2) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_PITCHDOWN].ts[1], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
		if (m_thrusterGroupDef[THGROUP_ATT_UP].ts.size()) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_UP].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	if (GetItemVECTOR (ifs, "AttRefY01", tmp)) {
		if (m_thrusterGroupDef[THGROUP_ATT_YAWLEFT].ts.size() >= 1) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_YAWLEFT].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
		if (m_thrusterGroupDef[THGROUP_ATT_LEFT].ts.size()) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_LEFT].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	if (GetItemVECTOR (ifs, "AttRefY00", tmp)) {
		if (m_thrusterGroupDef[THGROUP_ATT_YAWLEFT].ts.size() >= 2) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_YAWLEFT].ts[1], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
		if (m_thrusterGroupDef[THGROUP_ATT_RIGHT].ts.size()) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_RIGHT].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	if (GetItemVECTOR (ifs, "AttRefY11", tmp)) {
		if (m_thrusterGroupDef[THGROUP_ATT_YAWRIGHT].ts.size() >= 1) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_YAWRIGHT].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
		if (m_thrusterGroupDef[THGROUP_ATT_RIGHT].ts.size()) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_RIGHT].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	if (GetItemVECTOR (ifs, "AttRefY10", tmp)) {
		if (m_thrusterGroupDef[THGROUP_ATT_YAWRIGHT].ts.size() >= 2) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_YAWRIGHT].ts[1], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
		if (m_thrusterGroupDef[THGROUP_ATT_LEFT].ts.size()) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_LEFT].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	if (GetItemVECTOR (ifs, "AttRefZ00", tmp))
		if (m_thrusterGroupDef[THGROUP_ATT_BANKRIGHT].ts.size() >= 1) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_BANKRIGHT].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	if (GetItemVECTOR (ifs, "AttRefZ01", tmp))
		if (m_thrusterGroupDef[THGROUP_ATT_BANKRIGHT].ts.size() >= 2) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_BANKRIGHT].ts[1], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	if (GetItemVECTOR (ifs, "AttRefZ11", tmp))
		if (m_thrusterGroupDef[THGROUP_ATT_BANKLEFT].ts.size() >= 1) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_BANKLEFT].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	if (GetItemVECTOR (ifs, "AttRefZ10", tmp))
		if (m_thrusterGroupDef[THGROUP_ATT_BANKLEFT].ts.size() >= 2) {
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_BANKLEFT].ts[1], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	if (m_thrusterGroupDef[THGROUP_ATT_BACK].ts.size()) {
		for (i = 0;; i++) {
			sprintf (cbuf, "LongAttRef0%d", i);
			if (!GetItemVECTOR (ifs, cbuf, tmp)) break;
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_BACK].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}
	if (m_thrusterGroupDef[THGROUP_ATT_FORWARD].ts.size()) {
		for (i = 0;; i++) {
			sprintf (cbuf, "LongAttRef1%d", i);
			if (!GetItemVECTOR (ifs, cbuf, tmp)) break;
			EXHAUSTSPEC es = {(THRUSTER_HANDLE)m_thrusterGroupDef[THGROUP_ATT_FORWARD].ts[0], NULL, &tmp, NULL, 3, 0.39, 0, 0, NULL, EXHAUST_CONSTANTPOS};
			AddExhaust (&es);
		}
	}

	if (FindLine (ifs, "BEGIN_DOCKLIST")) {
		for (;;) {
			Vector pos, dir, rot;
			int n, ids_step;
			if (!ifs.getline (cbuf, 256) || !_strnicmp (cbuf, "END_DOCKLIST", 12)) break;
			n = sscanf (cbuf, "%lf%lf%lf%lf%lf%lf%lf%lf%lf%d",
				&pos.x, &pos.y, &pos.z,
				&dir.x, &dir.y, &dir.z,
				&rot.x, &rot.y, &rot.z,
				&ids_step);
			PortSpec *ps = CreateDock (pos, dir, rot);
			if (n >= 10)
				SetDockIDS (ps, (float)(ids_step*0.05 + NAV_RADIO_FREQ_MIN));
		}
	}

	if (FindLine (ifs, "BEGIN_ATTACHMENT")) {
		Vector pos, dir, rot;
		char type;
		int n;
		bool toparent;
		for (;;) {
			if (!ifs.getline (cbuf, 256) || !_strnicmp (cbuf, "END_ATTACHMENT", 14)) break;
			n = sscanf (trim_string (cbuf), "%c%lf%lf%lf%lf%lf%lf%lf%lf%lf%s",
				&type,
				&pos.x, &pos.y, &pos.z,
				&dir.x, &dir.y, &dir.z,
				&rot.x, &rot.y, &rot.z,
				item);
			toparent = toupper(type) == 'P';
			if (n < 11) item[0] = '\0';
			CreateAttachment (toparent, pos, dir, rot, item);
		}
	}

	if (enablefocus && !nnav) InitNavRadios (2);
	// by default, active vessels support 2 NAV radios
}

// ==============================================================

void Vessel::Setup ()
{
	vd_forw = cs.z * 0.5*CWz[0];
	vd_back = cs.z * 0.5*CWz[1];
	vd_vert = cs.y * 0.5*CWy;
	vd_side = cs.x * 0.5*CWx;
	wingfactor = wingaspect * wingeff;
	if (pmi.x < 0.0) pmi.x = 2*size;
	if (pmi.y < 0.0) pmi.y = 2*size;
	if (pmi.z < 0.0) pmi.z = size;
	UpdateMass ();
	orthoaxis = 0;
	kill_pending = false;
	if (bFRplayback = bRequestPlayback) {
		const char *playbackdir = g_pOrbiter->PState()->PlaybackDir();
		//if (!playbackdir) playbackdir = ScenarioName;
		FRecorder_Read (playbackdir);
	}
}

// ==============================================================

void Vessel::PostCreation ()
{
	DWORD i, j, k;

	// define docking status
	for (i = 0; i < ndock; i++) {
		if (dock[i]->mate && !g_psys->isVessel(dock[i]->mate)) {
			// decode vessel name
			bool found = false;
			void *tmp;
			BYTE *bt = (BYTE*)&tmp;
			for (j = 0; j < g_psys->nVessel(); j++) {
				Vessel *v = g_psys->GetVessel(j);
				const char *name = v->Name();
				tmp = 0;
				for (k = 0; name[k]; k++) bt[k%4] += name[k];
				if (tmp == dock[i]->mate) {
					dock[i]->mate = v;
					found = true;
					break;
				}
			}
			if (!found) {
				dock[i]->mate = 0;
				dock[i]->matedock = 0;
			}
		}
	}
	// if not customised at this point:
	SetDefaultReentryStream ();
	if (warpdrive) warpdrive->Loaded ();
}

void Vessel::ModulePostCreation ()
{
	// now let the module do its post-creation stuff
	unsigned gen = td_gen;
	bool landed = (fstatus == FLIGHTSTATUS_LANDED && proxyplanet && !attach && !supervessel && !water.afloat);
	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkPostCreation ();
	// (set down with the touchdown points of its class; the module changed
	// them for the state it was loaded in - a glider's gear up: set down
	// again on those, rather than dropped onto them)
	if (landed && td_gen != gen && !supervessel && !standHold) // ([stacks] docked by its module meanwhile: the stack stands as it was set; [stages] or set on a launch stand)
		InitLanded (proxyplanet, sp.lng, sp.lat, sp.dir);
	ApplySavedDamage ();
}

// ==============================================================

void Vessel::ProcessMessage (DWORD msg, void *ptr)
{
	DWORD i;

	switch (msg) {
	case MSG_KILLVESSEL:
		Destroying ((Vessel*)ptr);
		break;
	case MSG_KILLNAVSENDER:
		for (i = 0; i < nnav; i++)
			if (nav[i].sender == (const Nav*)ptr)
				nav[i].sender = 0;
		break;
	}
}

// ==============================================================

void Vessel::OptionChanged(DWORD cat, DWORD item)
{
	if (cat == OPTCAT_VESSEL) {
		switch (item) {
		case OPTITEM_VESSEL_LIMITEDFUEL:
			burnfuel = g_pOrbiter->Cfg()->CfgLogicPrm.bLimitedFuel;
			break;
		}
	}
}

// ==============================================================

void Vessel::Destroying (const Vessel *vessel)
{
	if (vessel == this) { // it's us!
		Undock (ALLDOCKS, 0, 0.0); // undock all docked vessels
		DetachFromParent();
		for (DWORD i = 0; i < ncattach; i++)
			DetachChild (cattach[i]);
		if (fstatus == FLIGHTSTATUS_LANDED && proxybase)
			proxybase->ReportTakeoff (this);
	} else {
		if (vessel == proxyvessel)
			proxyT = td.SimT0-1; // force proxy update
		if (vessel == closedock.vessel)
			closedock.vessel = 0;
	}
}

// ==============================================================

const VesselBase *Vessel::GetSuperStructure () const
{
	return supervessel;

}

// ==============================================================

void Vessel::RPlace (const Vector &rpos, const Vector &rvel)
{
	if (supervessel) supervessel->RPlace (rpos, rvel, this);
	else             RPlace_individual (rpos, rvel);
}

// ==============================================================

void Vessel::RPlace_individual (const Vector &rpos, const Vector &rvel)
{
	// this version enforces the repositioning of the vessel without reporting
	// to the supervessel

	if (bFRplayback) return; // ignore explicit state vector setting during playback
	fstatus = FLIGHTSTATUS_FREEFLIGHT;
	bSurfaceContact = false;
	if (warpdrive && warpdrive->Target ()) warpdrive->Drop (); // (placed anew; not while it is being loaded)
	swallowed = insideHorizon = false; // (placed anew: out of any black hole it was lost in)
	RigidBody::RPlace (rpos, rvel);
	// (the new state: s1, the step's end during the state update, else s0)
	cpos = s1->pos - cbody->s1->pos;
	cvel = s1->vel - cbody->s1->vel;

	g_psys->ScanGFieldSources (&s1->pos, this, &gfielddata);
	acc = g_psys->Gacc (s1->pos, this, &gfielddata); // init acceleration due to G-field
	el_valid = bOrbitStabilised = false; // force update of osculating elements

	// Now update all passively attached child vessels
	UpdateAttachments();
	UpdateProxies();
	// (during the state update the proxies looked at the old state, s0: the
	// reference body by the new one, the proxies again after the step)
	if (s1 != s0) {
		double gfrac;
		if (CelestialBody *ref = g_psys->GetDominantGravitySource (s1->pos, gfrac)) {
			SetOrbitReference (ref);
			cpos = s1->pos - cbody->s1->pos;
			cvel = s1->vel - cbody->s1->vel;
		}
		proxyT = -1e100;
	}
	UpdateSurfParams();
}

// ==============================================================

void Vessel::SetGlobalOrientation (const Vector &arot)
{
	if (supervessel) {
		supervessel->SetGlobalOrientation (arot, this);
	} else {
		double sinx = sin(arot.x), cosx = cos(arot.x);
		double siny = sin(arot.y), cosy = cos(arot.y);
		double sinz = sin(arot.z), cosz = cos(arot.z);
		s0->R.Set (cosy*cosz,                cosy*sinz,               -siny,
		           sinx*siny*cosz-cosx*sinz, sinx*siny*sinz+cosx*cosz, sinx*cosy,
				   cosx*siny*cosz+sinx*sinz, cosx*siny*sinz-sinx*cosz, cosx*cosy);
		s0->Q.Set (s0->R);
		if (g_bStateUpdate && s1 && s1 != s0) { // (during the state update, e.g. a post-step script: the new state too)
			s1->R.Set (s0->R);
			s1->Q.Set (s0->Q);
		}
		UpdateAttachments();
	}
}

// ==============================================================

void Vessel::SetRotationMatrix (const Matrix &R)
{
	if (supervessel) {
		supervessel->SetRotationMatrix (R, this);
	} else {
		s0->R.Set (R);
		s0->Q.Set (R);
		if (g_bStateUpdate && s1 && s1 != s0) { // (during the state update, e.g. a post-step script: the new state too)
			s1->R.Set (R);
			s1->Q.Set (R);
		}
		UpdateAttachments();
	}
}

// ==============================================================

void Vessel::GetIntermediateMoments (Vector &acc, Vector &tau, const StateVectors &state, double tfrac, double dt)
{
	// TODO: Move this up to VesselBase
	Vector F(Flin_add); // linear forces excluding gravitational forces (ground contact: ResolveContacts)
	Vector M(Amom_add); // angular momentum excluding gravity gradient torque
	// note: we may want to remove aerodynamic forces from Flin_add/Amom_add and calculate
	// intermediate states here instead
	RigidBody::GetIntermediateMoments (acc, tau, state, tfrac, dt);  // get gravitational component
	acc += mul (state.Q, F/mass);
	tau += M/mass;
}

// ==============================================================

void Vessel::GetIntermediateMoments_pert (Vector &acc, Vector &tau,
	const StateVectors &state_rel, double tfrac, double dt, const CelestialBody *cbody)
{
	StateVectors state(state_rel);
	state.pos += cbody->InterpolatePosition (tfrac);

	Vector F(Flin_add); // linear forces excluding gravitational forces (ground contact: ResolveContacts)
	Vector M(Amom_add); // angular momentum excluding gravity gradient torque
	// note: we may want to remove aerodynamic forces from Flin_add/Amom_add and calculate
	// intermediate states here instead
	RigidBody::GetIntermediateMoments_pert (acc, tau, state_rel, tfrac, dt, cbody);  // get gravitational component
	acc += mul (state.Q, F/mass);
	tau += M/mass;
}

// ==============================================================

Vector Vessel::GetTorque () const
{
	Vector M(Amom + contact_moment);
	return RigidBody::GetTorque() + M/mass;
}

// ==============================================================

Vector Vessel::GetMomentumFlux () const
{
	// map momentum flux into vessel frame
	return tmul (s0->R, g_psys->GetMomentumFlux (s0->pos));
}

// ==============================================================

void Vessel::SetAngVel (const Vector &omega)
{
	if (supervessel)
		supervessel->SetAngVel (omega, this);
	else
		SetAngVel_individual (omega);
}

// ==============================================================

void Vessel::SetAngVel_individual (const Vector &omega)
{
	RigidBody::SetAngVel (omega);
}

// ==============================================================

void Vessel::FocusChanged (bool getfocus, Vessel *newvessel, Vessel *oldvessel)
{
	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkFocusChanged (getfocus, (OBJHANDLE)newvessel, (OBJHANDLE)oldvessel);
}

// ==============================================================

void Vessel::InitSupervessel (bool isprimary)
{
	DWORD i;

	// Initialise vessel-vessel docking
	for (i = 0; i < ndock; i++)
		if (dock[i]->mate && (!supervessel || !supervessel->isComponent (dock[i]->mate))) {
			if (isprimary) g_psys->DockVessels (this, dock[i]->mate, i, dock[i]->matedock, false);
			else           g_psys->DockVessels (dock[i]->mate, this, dock[i]->matedock, i, false);
			RegisterDocking (i, dock[i]->mate, dock[i]->matedock);
			dock[i]->mate->RegisterDocking (dock[i]->matedock, this, i);
		}

	// Initialise child-parent attachment
	if (attach_status.pname) {
		Vessel *prnt = g_psys->GetVessel (attach_status.pname, true);
		if (prnt)
			prnt->AttachChild (this, prnt->GetAttachmentFromIndex (false, attach_status.pi), GetAttachmentFromIndex (true, attach_status.ci), false, true);
		delete []attach_status.pname;
		attach_status.pname = 0;
	}
}

// ==============================================================

void Vessel::InitNavRadios (DWORD n)
{
	if (n == nnav) return; // nothing to do

	NavRadioSpec *tmp;
	DWORD i;

	if (n) {
		tmp = new NavRadioSpec[n]; TRACENEW
		if (nnav) memcpy (tmp, nav, min (n, nnav) * sizeof(NavRadioSpec));
		for (i = nnav; i < n; i++) {
			tmp[i].freq   = NAV_RADIO_FREQ_MIN;
			tmp[i].step   = 0;
			tmp[i].dbidx  = -1; // undefined
			tmp[i].sender = NULL;
		}
	} else
		tmp = 0;
	if (nnav) delete []nav;
	nav = tmp;
	nnav = n;
}

// ==============================================================

bool Vessel::SetNavChannel (DWORD n, DWORD ch)
{
	if (n < nnav && ch < NAV_RADIO_NSTEP) {
		nav[n].step  = ch;
		nav[n].dbidx = -1;
		nav[n].freq  = (float)(ch*0.05 + NAV_RADIO_FREQ_MIN);
		UpdateReceiverStatus (n);
		return true;
	} else return false;
}

// ==============================================================

bool Vessel::IncNavChannel (DWORD n, int dch)
{
	if (n < nnav) {
		nav[n].step = IncRadioChannel (nav[n].step, dch);
		nav[n].dbidx = -1;
		nav[n].freq  = (float)(nav[n].step*0.05 + NAV_RADIO_FREQ_MIN);
		UpdateReceiverStatus (n);
		return true;
	} else return false;
}

// ==============================================================

bool Vessel::SetIDSChannel (PortSpec *ps, DWORD ch)
{
	if (ps->ids && ch < NAV_RADIO_NSTEP) {
		ps->ids->SetStep (ch);
		return true;
	} else return false;
}

// ==============================================================

bool Vessel::SetXpdrChannel (DWORD ch)
{
	if (xpdr && ch < NAV_RADIO_NSTEP) {
		xpdr->SetStep (ch);
		return true;
	} else return false;
}

// ==============================================================

bool Vessel::IncXpdrChannel (int dch)
{
	if (xpdr) {
		xpdr->SetStep (IncRadioChannel (xpdr->GetStep(), dch));
		return true;
	} else return false;
}

// ==============================================================

DWORD Vessel::IncRadioChannel (DWORD ch, int step) const
{
	int nch = (int)ch + step;
	while (nch < 0) nch += NAV_RADIO_NSTEP;
	return (DWORD)(nch % NAV_RADIO_NSTEP);
}

// ==============================================================

DWORD Vessel::GetNavChannel (DWORD n) const
{ return (n < nnav ? nav[n].step : 0); }

// ==============================================================

float Vessel::GetNavFreq (DWORD n) const
{ return (n < nnav ? nav[n].freq : 0.0f); }

// ==============================================================

DWORD Vessel::GetXpdrChannel () const
{
	return (xpdr ? xpdr->GetStep() : 0);
}

// ==============================================================

bool Vessel::GetXpdrFreq (float &freq) const
{
	if (xpdr) {
		freq = xpdr->GetFreq();
		return true;
	} else return false;
}

// ==============================================================

bool Vessel::isOrbitStabilised () const
{
	return supervessel ? supervessel->isOrbitStabilised() : bOrbitStabilised;
}

// ==============================================================

bool Vessel::SetTouchdownPoints (const TOUCHDOWNVTX *tdvtx, DWORD ntp)
{
	dCHECK(ntp >= 3, "Vessel::SetTouchdownPoints: at least 3 points must be provided");

	static const double eps = 1e-12;
	DWORD i;
	double a, b, c, d, e, f;

	if (ntp != ntouchdown_vtx) {
		if (ntouchdown_vtx) delete []touchdown_vtx;
		touchdown_vtx = new TOUCHDOWN_VTX[ntouchdown_vtx = ntp];
	}
	td_hull_n = (DWORD)-1;
	td_gen++;
	for (i = 0; i < ntp; i++) {
		touchdown_vtx[i].pos.Set (MakeVector(tdvtx[i].pos));
		touchdown_vtx[i].stiffness = tdvtx[i].stiffness;
		touchdown_vtx[i].damping   = tdvtx[i].damping;
		touchdown_vtx[i].mu        = tdvtx[i].mu;
		touchdown_vtx[i].mu_lng    = tdvtx[i].mu_lng;
	}

	// The rest of this function refers to the first 3 (primary) touchdown points
	// upward normal of touchdown plane
	Vector tp[3];
	for (i = 0; i < 3; i++)
		tp[i].Set (touchdown_vtx[i].pos);

	touchdown_nm = crossp (tp[0] - (tp[1] + tp[2])*0.5, tp[2] - tp[1]);
	double len = touchdown_nm.length();
	if (len > eps) touchdown_nm /= len; // normalise
	else           return false;

	// equation of plane: E: ax+by+cz+d = 0
	a = tp[0].y*(tp[1].z-tp[2].z) - tp[1].y*(tp[0].z-tp[2].z) + tp[2].y*(tp[0].z-tp[1].z);
	b = tp[0].x*(tp[1].z-tp[2].z) - tp[1].x*(tp[0].z-tp[2].z) + tp[2].x*(tp[0].z-tp[1].z);
	c = tp[0].x*(tp[1].y-tp[2].y) - tp[1].x*(tp[0].y-tp[2].y) + tp[2].x*(tp[0].y-tp[1].y);
	c = -c; // account for left-handed coord system
	d = -tp[0].x*a - tp[0].y*b - tp[0].z*c;
	double scl = sqrt (a*a + b*b + c*c);

	// elevation of CoM over ground when landed
	cog_elev = fabs(d/scl);
	touchdown_cg.Set (-a*cog_elev/scl, -b*cog_elev/scl, -c*cog_elev/scl);

	// precompute equilibrium suspension compression parameters
	// 1. Compute rotation matrix that rotates touchdown points into y=const plane
	Vector ex((touchdown_vtx[2].pos-touchdown_vtx[1].pos).unit());
	Vector ez(crossp(ex,touchdown_nm));
	Matrix R(ex.x,ex.y,ex.z,  touchdown_nm.x,touchdown_nm.y, touchdown_nm.z, ez.x,ez.y,ez.z);
	// 2. Compute the compression factors (actual compression length is given by factor*mg)
	// See "Dynamic vessel-surface interaction" in "Orbiter Technical Reference" for details
	Vector tr[3];
	a = b = c = d = e = f = 0.0;
	for (i = 0; i < 3; i++) {
		tr[i] = mul (R, touchdown_vtx[i].pos);
		a += touchdown_vtx[i].stiffness;
		b += touchdown_vtx[i].stiffness * tr[i].x;
		c += touchdown_vtx[i].stiffness * tr[i].z;
		d += touchdown_vtx[i].stiffness * tr[i].x*tr[i].x;
		e += touchdown_vtx[i].stiffness * tr[i].x*tr[i].z;
		f += touchdown_vtx[i].stiffness * tr[i].z*tr[i].z;
	}
	double den = c*c*d - 2.0*b*c*e + b*b*f + a*(e*e-d*f);
	double dycg = (e*e-d*f)/den;
	double sinth = (b*f-c*e)/den;
	double sinph = (c*d-b*e)/den;
	for (i = 0; i < 3; i++)
		touchdown_vtx[i].compression = dycg + sinth*tr[i].x + sinph*tr[i].z;

	if (!water.afloat) bForceActive = true; // notification flag (afloat: its touchdown points touch nothing)
	return true;
}

// ==============================================================

void Vessel::ClearTouchdownPoints ()
{
	if (ntouchdown_vtx) {
		delete []touchdown_vtx;
		ntouchdown_vtx = 0;
	}
}

// ==============================================================

void Vessel::SetSurfaceFrictionCoeff (double mlng, double mlat)
{
	mu     = mlat;
	mu_lng = mlng;
	for (int i = 0; i < ntouchdown_vtx; i++) {
		touchdown_vtx[i].mu     = mlat;
		touchdown_vtx[i].mu_lng = mlng;
	}
}

// ==============================================================

double Vessel::TouchdownCompression (DWORD i) const
{
	if (i >= ntouchdown_vtx || attach || water.afloat) return 0.0;
	if (fstatus == FLIGHTSTATUS_LANDED) { // (at rest: as InitLanded sets it down)
		if (i >= 3 || !proxybody) return 0.0;
		return std::max (touchdown_vtx[i].compression * Ggrav * proxybody->Mass() * mass / (proxybody->Size()*proxybody->Size()), 0.0);
	}
	return i < touch_in.size() ? touch_in[i] : 0.0;
}

// ==============================================================

bool Vessel::GetWeightVector (Vector &G) const
{
	if (!weight_valid) {
		if (Carried ()) Weight.Set (0,0,0); // (a warp drive's field: no gravity acts in it)
		else Weight.Set (tmul (s0->R, g_psys->Gacc (s0->pos, this, &gfielddata)) * mass);
		weight_valid = true;
	}
	G.Set (Weight);
	return true;
}

// ==============================================================

bool Vessel::GetThrustVector (Vector &T) const
{
	if (m_bThrustEngaged) T.Set (Thrust);
	else                  T.Set (0,0,0);
	return m_bThrustEngaged;
}

// ==============================================================

bool Vessel::GetLiftVector (Vector &L) const
{
	if (!Lift) {
		L.Set (0, 0, 0);
		return false;
	} else {
		double v0 = std::hypot (sp.airvel_ship.y, sp.airvel_ship.z);
		double scale = (v0 ? Lift/v0 : 0.0);
		L.Set (0, sp.airvel_ship.z*scale, -sp.airvel_ship.y*scale);
		return true;
	}
}

// ==============================================================

bool Vessel::GetDragVector (Vector &D) const
{
	if (!Drag) {
		D.Set (0, 0, 0);
		return false;
	} else {
		double v0 = -sp.airvel_ship.length();
		D.Set (sp.airvel_ship * (v0 ? Drag/v0 : 0.0));
		return true;
	}
}

// ==============================================================

bool Vessel::GetSideForceVector (Vector &SF) const
{
	if (!SideForce) {
		SF.Set (0, 0, 0);
		return false;
	} else {
		double v0 = std::hypot(sp.airvel_ship.x, sp.airvel_ship.z);
		double scale = (v0 ? SideForce / v0 : 0.0);
		SF.Set(sp.airvel_ship.z * scale, 0, - sp.airvel_ship.x * scale);
		return true;
	}
}

// ==============================================================

bool Vessel::GetForceVector (Vector &F) const
{
	// Obtain total force vector from acceleration vector
	// (gravity, thrust, the air, the water; without the ground's and other
	// vessels' push, which ResolveContacts gives to the velocity: FeltAcceleration)

	F.Set (tmul (s0->R, acc) * mass);
	return true;
}

// ==============================================================

void Vessel::FeltAcceleration (Vector &a, Vector &aa) const
{
	Vector W;
	GetWeightVector (W);
	aa.Set (0,0,0);
	if (fstatus == FLIGHTSTATUS_LANDED)
		a.Set (-W / mass);
	else if (Carried ())
		a.Set (0,0,0);
	else if (feltDt > 0.0 && (feltDt <= 0.1 || bSurfaceContact))
		a.Set (tmul (s0->R, feltDv) / feltDt - W / mass), aa.Set (feltDw / feltDt);
	else // (a long step at time acceleration: the orbit's bend within it is not felt)
		a.Set (tmul (s0->R, acc) - W / mass), aa.Set (arot);
}

// ==============================================================

bool Vessel::GetTorqueVector (Vector &M) const
{
	if (!torque_valid) {
		Torque.Set (GetTorque());
		torque_valid = true;
	}
	M.Set (Torque);
	return true;
}

// ==============================================================

ThrustSpec *Vessel::CreateThruster (const Vector &pos, const Vector &dir, double maxth0,
	TankSpec *ts, double isp0, double isp_ref, double p_ref)
{
	ThrustSpec* thruster = new ThrustSpec;
	thruster->ref = MakeVECTOR3(pos);
	thruster->dir = MakeVECTOR3(dir.unit());
	thruster->maxth0 = thruster->rated = maxth0;
	thruster->tank = ts;
	thruster->isp0 = (isp0 > 0.0 ? isp0 : m_defaultIsp);
	thruster->pfac = (isp_ref > 0.0 ? (isp0 - isp_ref) / (p_ref * isp0) : 0.0);
	thruster->level = 0.0;
	thruster->level_permanent = 0.0;
	thruster->level_override = 0.0;

	m_thruster.push_back(thruster);

	return thruster;
}

// ==============================================================

bool Vessel::DelThruster (ThrustSpec *ts)
{
	DWORD i, j, k, m;
	ThrustSpec **tmp;
	ThrustGroupSpec *tgs;

	if (m_fx) m_fx->OnDelThruster (this, ts); // (fx lane: its light, plume, sound, gimbal)
	// remove all exhaust specs which link to this thruster
	for (i = nexhaust-1; (int)i >= 0; i--) {
		if (exhaust[i]->level == &ts->level)
			DelExhaust (exhaust[i]->id);
	}
	// same for particle streams
	for (i = ncontrail-1; (int)i >= 0; i--) {
		if (contrail[i]->Level() == &ts->level)
			DelExhaustStream (contrail[i]);
	}

	// remove from default thruster group lists
	for (auto it = m_thrusterGroupDef.begin(); it != m_thrusterGroupDef.end(); it++) {
		ThrustGroupSpec* tgs = &(*it);
		for (auto its = tgs->ts.begin(); its != tgs->ts.end(); its++) {
			if (*its == ts)
				tgs->ts.erase(its);
		}
	}
	// remove from user thruster group lists
	for (auto it = m_thrusterGroupUsr.begin(); it != m_thrusterGroupUsr.end(); it++) {
		ThrustGroupSpec* tgs = *it;
		for (auto its = tgs->ts.begin(); its != tgs->ts.end(); its++) {
			if (*its == ts)
				tgs->ts.erase(its);
		}
	}
	// remove from full thruster list
	auto it = std::find(m_thruster.begin(), m_thruster.end(), ts);
	if (it != m_thruster.end()) {
		delete *it;
		m_thruster.erase(it);
		return true;
	}
	return false;
}

// ==============================================================

void Vessel::ShiftThrusters (const Vector &shift)
{
	for (auto it = m_thruster.begin(); it != m_thruster.end(); it++)
		(*it)->ref += MakeVECTOR3(shift);
}

// ==============================================================

Vector Vessel::GetThrusterForce (const ThrustSpec *ts) const
{
	if (!ts->tank || !ts->tank->mass) {
		return Vector(0,0,0);
	} else {
		double th = ts->maxth0 * ts->level;
		th *= ThrusterAtmScale (ts, sp.atmp);
		return MakeVector(ts->dir *th);
	}
}

// ==============================================================

void Vessel::GetThrusterMoment (const ThrustSpec *ts, Vector &F, Vector &T) const
{
	if (!ts->tank || !ts->tank->mass) {
		F.Set(0,0,0);
		T.Set(0,0,0);
	} else {
		double th = ts->maxth0 * ts->level;
		th *= ThrusterAtmScale (ts, sp.atmp);
		F = MakeVector(ts->dir * th);
		T = crossp (F, MakeVector(ts->ref));
	}
}

// ==============================================================

void Vessel::ClearThrusterDefinitions ()
{
	// delete all thrusters, thruster groups and exhaust render definitions
	if (m_fx) m_fx->OnClearThrusters (this); // (fx lane)
	
	DWORD grp;
	ThrustGroupSpec *tgs;

	ClearExhaustDefinitions();
	ClearExhaustStreamDefinitions();

	// delete the default group definitions
	for (auto it = m_thrusterGroupDef.begin(); it != m_thrusterGroupDef.end(); it++) {
		ThrustGroupSpec* tgs = &(*it);
		tgs->ts.clear();
		tgs->maxth_sum = 0.0;
	}
	// delete the user group definitions
	for (auto it = m_thrusterGroupUsr.begin(); it != m_thrusterGroupUsr.end(); it++) {
		ThrustGroupSpec* tgs = *it;
		delete tgs;
	}
	m_thrusterGroupUsr.clear();

	// delete thrusters
	for (auto it = m_thruster.begin(); it != m_thruster.end(); it++)
		delete *it;
	m_thruster.clear();

	ResetMass(); // bring fuel mass up to date
}

// ==============================================================

void Vessel::ClearExhaustDefinitions ()
{
	DWORD i;

	if (m_fx) m_fx->OnClearExhausts (); // (fx lane)

	// delete exhaust definitions
	if (nexhaust) {
		for (i = 0; i < nexhaust; i++)
			delete exhaust[i];
		delete []exhaust;
		exhaust = NULL;
		nexhaust = 0;
	}
	// delete old-style exhaust definitions
	if (noexhaust) {
		for (i = 0; i < noexhaust; i++)
			delete oexhaust[i];
		delete []oexhaust;
		oexhaust = NULL;
		noexhaust = 0;
	}
}

// ==============================================================

void Vessel::ClearExhaustStreamDefinitions ()
{
	if (ncontrail) {
		for (DWORD i = 0; i < ncontrail; i++) contrail[i]->Detach();
		delete []contrail;
		contrail = NULL;
		ncontrail = 0;
	}
}

// ==============================================================

void Vessel::SetThrusterMax0 (ThrustSpec *ts, double maxth0)
{
	dCHECK(ts, "Zero ThrustSpec pointer not permitted.")
	dCHECK(maxth0 >= 0.0, "Max thrust must be >= 0")

	if (ts->maxth0 != maxth0) {
		double dth = maxth0 - ts->maxth0;
		ts->maxth0 = maxth0;
		ts->rated = std::max (ts->rated, maxth0);

		// re-calculate max group thrusts
		for (auto it = m_thrusterGroupDef.begin(); it != m_thrusterGroupDef.end(); it++) {
			ThrustGroupSpec& tgs = *it;
			if (IsGroupThruster(&tgs, ts))
				tgs.maxth_sum += dth;
		}
		for (auto it = m_thrusterGroupUsr.begin(); it != m_thrusterGroupUsr.end(); it++) {
			ThrustGroupSpec* tgs = *it;
			if (IsGroupThruster (tgs, ts))
				tgs->maxth_sum += dth;
		}
	}
}

// ==============================================================

ThrustGroupSpec *Vessel::CreateThrusterGroup (ThrustSpec **ts, DWORD nts, THGROUP_TYPE thgt)
{
	DWORD i;
	ThrustGroupSpec* tgs = GetThrusterGroup(thgt);
	if (!tgs && thgt >= THGROUP_USER) { // new user-defined group requested
		i = thgt - THGROUP_USER;
		if (i >= m_thrusterGroupUsr.size())
			m_thrusterGroupUsr.resize(i + 1);
		tgs = m_thrusterGroupUsr[i] = new ThrustGroupSpec;
	}
	dCHECK(tgs, "Invalid THGROUP_TYPE")

	tgs->ts.resize(nts);
	tgs->maxth_sum = 0.0;
	for (i = 0; i < nts; i++) {
		tgs->ts[i] = ts[i];
		tgs->maxth_sum += ts[i]->maxth0;
	}
	// rotational attitude mode: calculate max. angular momentum
	if (thgt >= THGROUP_ATT_PITCHUP && thgt <= THGROUP_ATT_BANKRIGHT) {
		Vector M;
		for (i = 0; i < nts; i++)
			M += MakeVector(crossp (ts[i]->dir * ts[i]->maxth0, ts[i]->ref));
		max_angular_moment[thgt-THGROUP_ATT_PITCHUP] = M.length();
	}

	return tgs;
}

// ==============================================================

bool Vessel::DeleteThrusterGroup (ThrustGroupSpec *tgs, bool delth)
{
	DWORD i, j, k;

	// sanity check
	if (!tgs) return false;

	// Check if default group type
	for (i = 0; i < m_thrusterGroupDef.size(); i++)
		if (tgs == &m_thrusterGroupDef[i])
			return DeleteThrusterGroup((THGROUP_TYPE)i, delth);

	// Check if user-defined group
	for (i = 0; i < m_thrusterGroupUsr.size(); i++)
		if (tgs == m_thrusterGroupUsr[i])
			return DeleteThrusterGroup((THGROUP_TYPE)(THGROUP_USER + i), delth);

	return false;
}

// ==============================================================

bool Vessel::DeleteThrusterGroup (THGROUP_TYPE thgt, bool delth)
{
	ThrustGroupSpec* tgs = GetThrusterGroup(thgt);
	if (!tgs) return false;

	bool success = (tgs->ts.size() > 0);

	if (delth) { // delete the thrusters
		while (tgs->ts.size()) DelThruster(tgs->ts[0]);
		// this also takes care of removing the thruster from the group
	}
	else // delete the list but not the thrusters
		tgs->ts.clear();

	if (thgt >= THGROUP_USER) {
		delete tgs;
		m_thrusterGroupUsr[thgt - THGROUP_USER] = nullptr;
	}

	// If the group was user-defined, the user-defined list is not shrunk here even if the
	// group was at the end of the list

	return success;
}

// ==============================================================

ThrustGroupSpec* Vessel::GetThrusterGroup(THGROUP_TYPE thgt)
{
	ThrustGroupSpec* tgs = nullptr;
	if (thgt < THGROUP_USER)
		tgs = &m_thrusterGroupDef[thgt];
	else if (thgt - THGROUP_USER < m_thrusterGroupUsr.size())
		tgs = m_thrusterGroupUsr[thgt - THGROUP_USER];
	return tgs;
}

// ==============================================================

const ThrustGroupSpec* Vessel::GetThrusterGroup(THGROUP_TYPE thgt) const
{
	const ThrustGroupSpec* tgs = nullptr;
	if (thgt < THGROUP_USER)
		tgs = &m_thrusterGroupDef[thgt];
	else if (thgt - THGROUP_USER < m_thrusterGroupUsr.size())
		tgs = m_thrusterGroupUsr[thgt - THGROUP_USER];
	return tgs;
}

// ==============================================================

DWORD Vessel::NumThrusters(THGROUP_TYPE thgt) const
{
	const ThrustGroupSpec* tgs = GetThrusterGroup(thgt);
	return (tgs ? tgs->ts.size() : 0);
}

// ==============================================================

bool Vessel::IsGroupThruster(ThrustGroupSpec* tgs, ThrustSpec* ts) const
{
	dCHECK(tgs, "Zero ThrustGroupSpec pointer not permitted.")

	for (auto it = tgs->ts.begin(); it != tgs->ts.end(); it++)
		if (ts == *it) return true;
	return false;
}

// ==============================================================

void Vessel::SetThrusterGroupLevel(THGROUP_TYPE thgt, double level)
{
	if (m_fx) m_fx->GroupCommand (this, thgt, level, false, false); // (gimbals answer a rotation group without thrusters)
	ThrustGroupSpec* tgs = GetThrusterGroup(thgt);
	if (tgs)
		SetThrusterGroupLevel(tgs, level);
}

// ==============================================================

void Vessel::SetThrusterGroupOverride(THGROUP_TYPE thgt, double level)
{
	if (m_fx) m_fx->GroupCommand (this, thgt, level, true, false); // (gimbals answer a rotation group without thrusters)
	ThrustGroupSpec* tgs = GetThrusterGroup(thgt);
	if (tgs)
		SetThrusterGroupOverride(tgs, level);
}

// ==============================================================

void Vessel::IncThrusterGroupLevel(ThrustGroupSpec *tgs, double dlevel)
{
	if (bFRplayback) return;

	dCHECK(tgs, "Zero ThrustGroupSpec pointer not permitted.")

	for (auto it = tgs->ts.begin(); it != tgs->ts.end(); it++)
		IncThrusterLevel (*it, dlevel);
}

// ==============================================================

void Vessel::IncThrusterGroupLevel(THGROUP_TYPE thgt, double dlevel)
{
	if (m_fx) m_fx->GroupCommand (this, thgt, dlevel, false, true); // (gimbals answer a rotation group without thrusters)
	ThrustGroupSpec* tgs = GetThrusterGroup(thgt);
	if (tgs)
		IncThrusterGroupLevel(tgs, dlevel);
}

// ==============================================================

void Vessel::IncThrusterGroupOverride(THGROUP_TYPE thgt, double dlevel)
{
	if (m_fx) m_fx->GroupCommand (this, thgt, dlevel, true, true); // (gimbals answer a rotation group without thrusters)
	ThrustGroupSpec* tgs = GetThrusterGroup(thgt);
	if (tgs)
		IncThrusterGroupOverride(tgs, dlevel);
}

// ==============================================================

double Vessel::GetThrusterGroupLevel(const ThrustGroupSpec *tgs) const
{
	dCHECK(tgs, "Zero ThrustGroupSpec pointer not permitted.")

	// (thrusters on parts broken off or jettisoned do not count: they stay in
	// their groups at level 0, and the throttle keys - which add to the
	// group's level - could never bring the rest back up; and the group's
	// level reads what the engines left are doing)
	double level = 0.0;
	int nt = 0;
	for (auto it = tgs->ts.begin(); it != tgs->ts.end(); it++) {
		if (!part_lost.empty() && ElementLost (*it, MakeVector ((*it)->ref))) continue;
		level += (*it)->level, nt++;
	}
	return (nt ? level / nt : 0.0);
}

// ==============================================================

double Vessel::GetThrusterGroupLevel(THGROUP_TYPE thgt) const
{
	const ThrustGroupSpec* tgs = GetThrusterGroup(thgt);
	return (tgs ? GetThrusterGroupLevel(tgs) : 0.0);
}

// ==============================================================

double Vessel::GetThrusterGroupMaxth(THGROUP_TYPE thgt) const
{
	const ThrustGroupSpec* tgs = GetThrusterGroup(thgt);
	return (tgs ? GetThrusterGroupMaxth(tgs) : 0.0);
}

// ==============================================================

double Vessel::RatedHoverThrust (double p) const
{
	const ThrustGroupSpec *tgs = GetThrusterGroup (THGROUP_HOVER);
	double th = 0.0;
	if (tgs) for (const ThrustSpec *ts : tgs->ts) {
		if (!part_lost.empty () && ElementLost (ts, MakeVector (ts->ref))) continue;
		th += std::max (ts->rated, ts->maxth0) * ThrusterAtmScale (ts, p) * std::max (0.0, ts->dir.y);
	}
	return th;
}

// ==============================================================

Vector Vessel::GetThrusterGroupForce (THGROUP_TYPE thgt) const
{
	const ThrustGroupSpec* tgs = GetThrusterGroup(thgt);
	return (tgs ? GetThrusterGroupForce(tgs) : Vector(0, 0, 0));
}

// ==============================================================

Vector Vessel::GetThrusterGroupForce (const ThrustGroupSpec *tgs) const
{
	dCHECK(tgs, "Zero ThrustGroupSpec pointer not permitted.")

	Vector F;
	for (auto it = tgs->ts.begin(); it != tgs->ts.end(); it++)
		F += GetThrusterForce (*it);
	return F;
}

// ==============================================================

AirfoilSpec *Vessel::CreateAirfoil (AIRFOIL_ORIENTATION align, const Vector &ref, AirfoilCoeffFunc cf, double c, double S, double A)
{
	AirfoilSpec *af, **tmp = new AirfoilSpec*[nairfoil+1]; TRACENEW
	if (nairfoil) {
		memcpy (tmp, airfoil, nairfoil*sizeof(AirfoilSpec*));
		delete []airfoil;
	}
	airfoil = tmp;

	af = airfoil[nairfoil++] = new AirfoilSpec; TRACENEW
	af->version = 0;
	af->align   = align;
	af->ref.Set (ref);
	af->cf      = cf;
	af->context = 0;
	af->c       = c;
	af->S       = S;
	af->A       = A;
	return af;
}

// ==============================================================

AirfoilSpec *Vessel::CreateAirfoil (AIRFOIL_ORIENTATION align, const Vector &ref, AirfoilCoeffFuncEx cf, void *context, double c, double S, double A)
{
	AirfoilSpec *af, **tmp = new AirfoilSpec*[nairfoil+1]; TRACENEW
	if (nairfoil) {
		memcpy (tmp, airfoil, nairfoil*sizeof(AirfoilSpec*));
		delete []airfoil;
	}
	airfoil = tmp;

	af = airfoil[nairfoil++] = new AirfoilSpec; TRACENEW
	af->version = 1;
	af->align   = align;
	af->ref.Set (ref);
	af->cf      = (AirfoilCoeffFunc)cf;
	af->context = context;
	af->c       = c;
	af->S       = S;
	af->A       = A;
	return af;
}

// ==============================================================

AirfoilSpec* Vessel::CreateAirfoil(AIRFOIL_ORIENTATION align, const Vector& ref, AirfoilCoeffFuncEx2 cf, void* context, double c, double S, double A)
{
	AirfoilSpec* af, ** tmp = new AirfoilSpec * [nairfoil + 1]; TRACENEW
		if (nairfoil) {
			memcpy(tmp, airfoil, nairfoil * sizeof(AirfoilSpec*));
			delete[]airfoil;
		}
	airfoil = tmp;

	af = airfoil[nairfoil++] = new AirfoilSpec; TRACENEW
		af->version = 2;
	af->align = align;
	af->ref.Set(ref);
	af->cf = (AirfoilCoeffFunc)cf;
	af->context = context;
	af->c = c;
	af->S = S;
	af->A = A;
	return af;
}

// ==============================================================

bool Vessel::GetAirfoilParam (AirfoilSpec *af, VECTOR3 *ref, AirfoilCoeffFunc *cf, void **context, double *c, double *S, double *A)
{
	for (DWORD i = 0; i < nairfoil; i++) {
		if (af == airfoil[i]) {
			if (ref)     *ref     = MakeVECTOR3(af->ref);
			if (cf)      *cf      = af->model ? 0 : af->cf;      // (a data airfoil: no callback of the caller's)
			if (context) *context = af->model ? 0 : af->context;
			if (c)       *c       = af->c;
			if (S)       *S       = af->S;
			if (A)       *A       = af->A;
			return true;
		}
	}
	return false;
}

// ==============================================================

void Vessel::EditAirfoil (AirfoilSpec *af, DWORD flag, const Vector &ref, AirfoilCoeffFunc cf, double c, double S, double A)
{
	if (flag & 0x01) af->ref.Set (ref);
	if (flag & 0x02) af->cf = cf;
	if (flag & 0x04) af->c  = c;
	if (flag & 0x08) af->S  = S;
	if (flag & 0x10) af->A  = A;
	AirfoilEdited (af, flag);
}

// ==============================================================

bool Vessel::DelAirfoil (AirfoilSpec *af)
{
	for (DWORD i = 0; i < nairfoil; i++)
		if (af == airfoil[i])
			return DelAirfoil (i);
	return false;
}

// ==============================================================

bool Vessel::DelAirfoil (DWORD i)
{
	if (i >= nairfoil) return false;
	ForgetElement (airfoil[i]);
	delete airfoil[i];
	AirfoilSpec **tmp;
	if (nairfoil > 1) {
		DWORD j, k;
		tmp = new AirfoilSpec*[nairfoil-1]; TRACENEW
		for (j = k = 0; j < nairfoil; j++)
			if (j != i) tmp[k++] = airfoil[j];
	} else tmp = 0;
	delete []airfoil;
	airfoil = tmp;
	nairfoil--;
	return true;
}

// ==============================================================

void Vessel::ClearAirfoilDefinitions ()
{
	if (nairfoil) {
		for (DWORD i = 0; i < nairfoil; i++) ForgetElement (airfoil[i]), delete airfoil[i];
		delete []airfoil;
		airfoil = NULL;
		nairfoil = 0;
	}
}

// ==============================================================

CtrlsurfSpec *Vessel::CreateControlSurface (AIRCTRL_TYPE ctrl, double area, double dCl, const Vector &ref, int axis, double delay, UINT anim)
{
	CtrlsurfSpec *css = new CtrlsurfSpec; TRACENEW
	css->ctrl = ctrl;
	css->ref.Set (ref);
	css->area = area;
	css->dCl = dCl;
	css->anim = anim;
	if (axis == AIRCTRL_AXIS_AUTO) {
		switch (ctrl) {
		case AIRCTRL_ELEVATOR:
		case AIRCTRL_ELEVATORTRIM:
			axis = AIRCTRL_AXIS_XPOS;
			break;
		case AIRCTRL_RUDDER:
		case AIRCTRL_RUDDERTRIM:
			axis = AIRCTRL_AXIS_YPOS;
			break;
		case AIRCTRL_AILERON:
			axis = (ref.x > 0 ? AIRCTRL_AXIS_XPOS : AIRCTRL_AXIS_XNEG);
			break;
		case AIRCTRL_FLAP:
			axis = AIRCTRL_AXIS_XPOS;
			break;
		}
	}
	css->axis = axis;
	if (ctrl == AIRCTRL_ELEVATORTRIM) bElevTrim = true;
	ctrlsurf_level[ctrl].delay = delay;

	CtrlsurfSpec **tmp = new CtrlsurfSpec*[nctrlsurf+1]; TRACENEW
	if (nctrlsurf) {
		memcpy (tmp, ctrlsurf, nctrlsurf*sizeof(CtrlsurfSpec*));
		delete []ctrlsurf;
	}
	ctrlsurf = tmp;
	return (ctrlsurf[nctrlsurf++] = css);
}

// ==============================================================

bool Vessel::DelControlSurface (CtrlsurfSpec *cs)
{
	for (DWORD i = 0; i < nctrlsurf; i++)
		if (cs == ctrlsurf[i])
			return DelControlSurface (i);
	return false;
}

// ==============================================================

bool Vessel::DelControlSurface (DWORD i)
{
	if (i >= nctrlsurf) return false;
	delete ctrlsurf[i];
	CtrlsurfSpec **tmp;
	if (nctrlsurf > 1) {
		DWORD j, k;
		tmp = new CtrlsurfSpec*[nctrlsurf-1]; TRACENEW
		for (j = k = 0; j < nctrlsurf; j++)
			if (j != i) tmp[k++] = ctrlsurf[j];
	} else tmp = 0;
	delete []ctrlsurf;
	ctrlsurf = tmp;
	nctrlsurf--;
	return true;
}

// ==============================================================

void Vessel::ClearControlSurfaceDefinitions ()
{
	if (nctrlsurf) {
		for (DWORD i = 0; i < nctrlsurf; i++) delete ctrlsurf[i];
		delete []ctrlsurf;
		ctrlsurf = NULL;
		nctrlsurf = 0;
	}
}

// ==============================================================

void Vessel::SetControlSurfaceLevel (AIRCTRL_TYPE ctrl, double level, bool transient, bool direct)
{
	if (transient) ctrlsurf_level[ctrl].ttgt = level;
	else           ctrlsurf_level[ctrl].ptgt = level;
	CtrlSurfSyncMode = (direct ? 2:1);
}

// ==============================================================

void Vessel::ApplyControlSurfaceLevels ()
{
	bool bDirect = (CtrlSurfSyncMode == 2);
	bool bChange = false;
	CtrlSurfSyncMode = 0;
	static bool bChangeCtrl[6];
	int i;
	double tgtlvl;

	for (i = 0; i < 6; i++) {
		tgtlvl = max (-1.0, min (1.0, ctrlsurf_level[i].ptgt + ctrlsurf_level[i].ttgt));
		if (tgtlvl != ctrlsurf_level[i].curr) {
			double level = tgtlvl;
			if (!bDirect && ctrlsurf_level[i].delay && td.SimT1) {
				double dlevel = tgtlvl-ctrlsurf_level[i].curr;
				double dmax = td.SimDT/ctrlsurf_level[i].delay;
				if      (dlevel >  dmax) level = ctrlsurf_level[i].curr+dmax, CtrlSurfSyncMode = 1;
				else if (dlevel < -dmax) level = ctrlsurf_level[i].curr-dmax, CtrlSurfSyncMode = 1;
			}
			ctrlsurf_level[i].curr = level;

			if (!bChange)
				for (int j = 0; j < 6; j++) bChangeCtrl[j] = false;
			bChange = bChangeCtrl[i] = true;
		}
	}
	if (bChange) { // apply animations
		for (i = 0; i < nctrlsurf; i++) {
			AIRCTRL_TYPE ctrl = ctrlsurf[i]->ctrl;
			if (ctrlsurf[i]->anim != (UINT)-1 && bChangeCtrl[ctrl])
				SetAnimation (ctrlsurf[i]->anim, (ctrlsurf_level[ctrl].curr+1.0)*0.5);
		}
	}
}

// ==============================================================

const void *Vessel::CreateVariableDragElement (const double *drag, double factor, const Vector &ref)
{
	DragElementSpec *des = new DragElementSpec; TRACENEW
	des->ref.Set (ref);
	des->drag = drag;
	des->factor = factor;

	DragElementSpec **tmp = new DragElementSpec*[ndragel+1]; TRACENEW
	if (ndragel) {
		memcpy (tmp, dragel, ndragel*sizeof(DragElementSpec*));
		delete []dragel;
	}
	dragel = tmp;
	dragel[ndragel++] = des;
	return des;
}

// ==============================================================

void Vessel::ClearVariableDragElements ()
{
	if (ndragel) {
		for (DWORD i = 0; i < ndragel; i++) ForgetElement (dragel[i]), delete dragel[i];
		delete []dragel;
		dragel = NULL;
		ndragel = 0;
	}
}

// ==============================================================

void Vessel::ApplyUserAttitudeControls (DWORD *ctrl, bool both)
{
	if (bFRplayback) return;
	// ignore user controls during playback 

	if (attmode) { // RCS thrusters
		if (attmode == 1 || both) { // rotational mode
			IncThrusterGroupOverride (THGROUP_ATT_PITCHUP,   0.001*ctrl[THGROUP_ATT_PITCHUP]);
			IncThrusterGroupOverride (THGROUP_ATT_PITCHDOWN, 0.001*ctrl[THGROUP_ATT_PITCHDOWN]);
			IncThrusterGroupOverride (THGROUP_ATT_YAWLEFT,   0.001*ctrl[THGROUP_ATT_YAWLEFT]);
			IncThrusterGroupOverride (THGROUP_ATT_YAWRIGHT,  0.001*ctrl[THGROUP_ATT_YAWRIGHT]);
			IncThrusterGroupOverride (THGROUP_ATT_BANKLEFT,  0.001*ctrl[THGROUP_ATT_BANKLEFT]);
			IncThrusterGroupOverride (THGROUP_ATT_BANKRIGHT, 0.001*ctrl[THGROUP_ATT_BANKRIGHT]);
		}
		if (attmode != 1 || both) { // translational mode
			IncThrusterGroupOverride (THGROUP_ATT_RIGHT,     0.001*ctrl[THGROUP_ATT_RIGHT]);
			IncThrusterGroupOverride (THGROUP_ATT_LEFT,      0.001*ctrl[THGROUP_ATT_LEFT]);
			IncThrusterGroupOverride (THGROUP_ATT_UP,        0.001*ctrl[THGROUP_ATT_UP]);
			IncThrusterGroupOverride (THGROUP_ATT_DOWN,      0.001*ctrl[THGROUP_ATT_DOWN]);
			IncThrusterGroupOverride (THGROUP_ATT_FORWARD,   0.001*ctrl[THGROUP_ATT_FORWARD]);
			IncThrusterGroupOverride (THGROUP_ATT_BACK,      0.001*ctrl[THGROUP_ATT_BACK]);
		}
	}

	if (ctrlsurfmode) { // airfoil control surfaces
		if (ctrlsurfmode & 1) SetControlSurfaceLevel (AIRCTRL_ELEVATOR, 0.001*ctrl[THGROUP_ATT_PITCHUP]-0.001*ctrl[THGROUP_ATT_PITCHDOWN],true);
		if (ctrlsurfmode & 2) SetControlSurfaceLevel (AIRCTRL_RUDDER,   0.001*ctrl[THGROUP_ATT_YAWRIGHT]-0.001*ctrl[THGROUP_ATT_YAWLEFT],true);
		if (ctrlsurfmode & 4) SetControlSurfaceLevel (AIRCTRL_AILERON,  0.001*ctrl[THGROUP_ATT_BANKRIGHT]-0.001*ctrl[THGROUP_ATT_BANKLEFT],true);
	}
	// the nose wheel goes with the rudder: with the rudder switched off, by the same keys
	if (!(ctrlsurfmode & 2)) nosewheelkey = 0.001*ctrl[THGROUP_ATT_YAWRIGHT]-0.001*ctrl[THGROUP_ATT_YAWLEFT];
}

// ==============================================================

void Vessel::IncMainRetroLevel (double dlevel)
{
	double th_main = GetThrusterGroupLevel (THGROUP_MAIN);
	double th_retro = GetThrusterGroupLevel (THGROUP_RETRO);

	if (dlevel > 0) {
		if (th_retro) {
			SetThrusterGroupLevel (THGROUP_RETRO, max (th_retro-dlevel, 0.0));
			SetThrusterGroupLevel (THGROUP_MAIN, 0.0);
		} else {
			SetThrusterGroupLevel (THGROUP_MAIN, min (th_main+dlevel, 1.0));
		}
	} else {
		if (th_main) {
			SetThrusterGroupLevel (THGROUP_MAIN, max (th_main+dlevel, 0.0));
			SetThrusterGroupLevel (THGROUP_RETRO, 0.0);
		} else {
			SetThrusterGroupLevel (THGROUP_RETRO, min (th_retro-dlevel, 1.0));
		}
	}
}

// ==============================================================

bool Vessel::SetMaxThrust_old (ENGINETYPE eng, double maxth)
{
	ThrustSpec *ts;
	TankSpec *tnk = (ntank ? tank[0] : 0);

	switch (eng) {
	case ENGINE_MAIN:
		if (!m_thrusterGroupDef[THGROUP_MAIN].ts.size()) {
			ts = CreateThruster (Vector(0,0,0), Vector(0,0,1), maxth, tnk, m_defaultIsp);
			CreateThrusterGroup (&ts, 1, THGROUP_MAIN);
			return true;
		} else if (m_thrusterGroupDef[THGROUP_MAIN].ts.size() == 1) {
			m_thrusterGroupDef[THGROUP_MAIN].ts[0]->maxth0 = 
			m_thrusterGroupDef[THGROUP_MAIN].maxth_sum = maxth;
			return true;
		} else return false;
	case ENGINE_RETRO:
		if (!m_thrusterGroupDef[THGROUP_RETRO].ts.size()) {
			ts = CreateThruster (Vector(0,0,0), Vector(0,0,-1), maxth, tnk, m_defaultIsp);
			CreateThrusterGroup (&ts, 1, THGROUP_RETRO);
			return true;
		} else if (m_thrusterGroupDef[THGROUP_RETRO].ts.size() == 1) {
			m_thrusterGroupDef[THGROUP_RETRO].ts[0]->maxth0 = 
			m_thrusterGroupDef[THGROUP_RETRO].maxth_sum = maxth;
			return true;
		} else return false;
	case ENGINE_HOVER:
		if (!m_thrusterGroupDef[THGROUP_HOVER].ts.size()) {
			ts = CreateThruster (Vector(0,0,0), Vector(0,1,0), maxth, tnk, m_defaultIsp);
			CreateThrusterGroup (&ts, 1, THGROUP_HOVER);
			return true;
		} else if (m_thrusterGroupDef[THGROUP_HOVER].ts.size() == 1) {
			m_thrusterGroupDef[THGROUP_HOVER].ts[0]->maxth0 = 
			m_thrusterGroupDef[THGROUP_HOVER].maxth_sum = maxth;
			return true;
		} else return false;
	}
	return false;
}

// ==============================================================

void Vessel::CreateDefaultAttitudeSet (double maxth)
{
	ThrustSpec *ts_lin, *ts_rot[2];
	TankSpec *tnk = (ntank ? tank[0] : 0);

	// linear groups
	ts_lin = CreateThruster (Vector (0,0,0), Vector (0, 1,0), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (&ts_lin, 1, THGROUP_ATT_UP);
	ts_lin = CreateThruster (Vector (0,0,0), Vector (0,-1,0), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (&ts_lin, 1, THGROUP_ATT_DOWN);
	ts_lin = CreateThruster (Vector (0,0,0), Vector (-1,0,0), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (&ts_lin, 1, THGROUP_ATT_LEFT);
	ts_lin = CreateThruster (Vector (0,0,0), Vector ( 1,0,0), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (&ts_lin, 1, THGROUP_ATT_RIGHT);
	ts_lin = CreateThruster (Vector (0,0,0), Vector (0,0, 1), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (&ts_lin, 1, THGROUP_ATT_FORWARD);
	ts_lin = CreateThruster (Vector (0,0,0), Vector (0,0,-1), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (&ts_lin, 1, THGROUP_ATT_BACK);

	// rotational groups
	maxth *= 0.5; // since each group has 2 thrusters
	ts_rot[0] = CreateThruster (Vector(0,0, size), Vector(0, 1,0), maxth, tnk, m_defaultIsp);
	ts_rot[1] = CreateThruster (Vector(0,0,-size), Vector(0,-1,0), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (ts_rot, 2, THGROUP_ATT_PITCHUP);
	ts_rot[0] = CreateThruster (Vector(0,0, size), Vector(0,-1,0), maxth, tnk, m_defaultIsp);
	ts_rot[1] = CreateThruster (Vector(0,0,-size), Vector(0, 1,0), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (ts_rot, 2, THGROUP_ATT_PITCHDOWN);
	ts_rot[0] = CreateThruster (Vector(0,0, size), Vector(-1,0,0), maxth, tnk, m_defaultIsp);
	ts_rot[1] = CreateThruster (Vector(0,0,-size), Vector( 1,0,0), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (ts_rot, 2, THGROUP_ATT_YAWLEFT);
	ts_rot[0] = CreateThruster (Vector(0,0, size), Vector( 1,0,0), maxth, tnk, m_defaultIsp);
	ts_rot[1] = CreateThruster (Vector(0,0,-size), Vector(-1,0,0), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (ts_rot, 2, THGROUP_ATT_YAWRIGHT);
	ts_rot[0] = CreateThruster (Vector( size,0,0), Vector(0, 1,0), maxth, tnk, m_defaultIsp);
	ts_rot[1] = CreateThruster (Vector(-size,0,0), Vector(0,-1,0), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (ts_rot, 2, THGROUP_ATT_BANKLEFT);
	ts_rot[0] = CreateThruster (Vector(-size,0,0), Vector(0, 1,0), maxth, tnk, m_defaultIsp);
	ts_rot[1] = CreateThruster (Vector( size,0,0), Vector(0,-1,0), maxth, tnk, m_defaultIsp);
	CreateThrusterGroup (ts_rot, 2, THGROUP_ATT_BANKRIGHT);
}

// ==============================================================

UINT Vessel::AddExhaust (EXHAUSTSPEC *spec)
{
	EXHAUSTSPEC **tmp = new EXHAUSTSPEC*[nexhaust+1];
	EXHAUSTSPEC *es;
	if (nexhaust) {
		memcpy (tmp, exhaust, nexhaust*sizeof(EXHAUSTSPEC*));
		delete []exhaust;
	}
	exhaust = tmp;
	es = new EXHAUSTSPEC;
	memcpy (es, spec, sizeof(EXHAUSTSPEC));

	if (es->th && !es->level) {
		es->level = &((ThrustSpec*)es->th)->level;
		es->flags &= ~EXHAUST_CONSTANTLEVEL;
	} else if (!es->level || (es->flags & EXHAUST_CONSTANTLEVEL)) {
		es->level = new double;
		*es->level = (spec->level ? *spec->level : 1.0);
		es->flags |= EXHAUST_CONSTANTLEVEL;
	}

	if (es->th && !es->lpos) {
		es->lpos = &((ThrustSpec*)es->th)->ref;
		es->flags &= ~EXHAUST_CONSTANTPOS;
	} else if (!es->lpos || (es->flags & EXHAUST_CONSTANTPOS)) {
		es->lpos = new VECTOR3;
		*es->lpos = (spec->lpos ? *spec->lpos : _V(0,0,0));
		es->flags |= EXHAUST_CONSTANTPOS;
	}

	if (es->th && !es->ldir) {
		es->ldir = &((ThrustSpec*)es->th)->dir;
		es->flags &= ~EXHAUST_CONSTANTDIR;
	} else if (!es->ldir || (es->flags & EXHAUST_CONSTANTDIR)) {
		es->ldir = new VECTOR3;
		*es->ldir = (spec->ldir ? *spec->ldir : _V(0,0,1));
		es->flags |= EXHAUST_CONSTANTDIR;
	}

	es->id = (nexhaust ? exhaust[nexhaust-1]->id+1 : 0);

	exhaust[nexhaust++] = es;
	return es->id;
}

// ==============================================================

bool Vessel::DelExhaust (UINT idx)
{
	DWORD i, j, k;
	EXHAUSTSPEC **tmp;

	for (i = 0; i < nexhaust; i++)
		if (idx == exhaust[i]->id) break;
	if (i == nexhaust) return false; // not found
	if (m_fx) m_fx->OnDelExhaust (exhaust[i]); // (fx lane)
	if (exhaust[i]->level && (exhaust[i]->flags & EXHAUST_CONSTANTLEVEL))
		delete exhaust[i]->level;
	if (exhaust[i]->lpos && (exhaust[i]->flags & EXHAUST_CONSTANTPOS))
		delete exhaust[i]->lpos;
	if (exhaust[i]->ldir && (exhaust[i]->flags & EXHAUST_CONSTANTDIR))
		delete exhaust[i]->ldir;
	delete exhaust[i];

	if (nexhaust > 1) {
		tmp = new EXHAUSTSPEC*[nexhaust-1];
		for (j = k = 0; j < nexhaust; j++)
			if (j != i) tmp[k++] = exhaust[j];
	} else tmp = 0;
	delete []exhaust;
	exhaust = tmp;
	nexhaust--;
	return true;
}

// ==============================================================

oapi::ParticleStream *Vessel::AddParticleStream (PARTICLESTREAMSPEC *pss, const Vector &pos, const Vector &dir, double *lvl)
{
	if (!g_pOrbiter->Cfg()->CfgVisualPrm.bParticleStreams) { PsRecordAdd (1, 0, pss, &pos, &dir, lvl, 0); return 0; }
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient ();
	if (!gc) { PsRecordAdd (1, 0, pss, &pos, &dir, lvl, 0); return 0; }
	oapi::ParticleStream *ps = gc->clbkCreateExhaustStream (pss, (OBJHANDLE)this, lvl, MakeVECTOR3(pos), MakeVECTOR3(-dir));
	PsRecordAdd (1, 0, pss, &pos, &dir, lvl, ps);
	if (!ps) return 0; // not supported by the graphics client

	oapi::ParticleStream **tmp = new oapi::ParticleStream*[ncontrail+1]; TRACENEW
	if (ncontrail) {
		memcpy (tmp, contrail, ncontrail*sizeof(oapi::ParticleStream*));
		delete []contrail;
	}
	contrail = tmp;
	contrail[ncontrail] = ps;
	return contrail[ncontrail++];	
}

// ==============================================================

oapi::ParticleStream *Vessel::AddExhaustStream (ThrustSpec *ts, PARTICLESTREAMSPEC *pss, const Vector *pos, const Vector *dir)
{
	if (!g_pOrbiter->Cfg()->CfgVisualPrm.bParticleStreams) { PsRecordAdd (0, ts, pss, pos, dir, 0, 0); return 0; }
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient ();
	if (!gc) { PsRecordAdd (0, ts, pss, pos, dir, 0, 0); return 0; }
	oapi::ParticleStream *ps = gc->clbkCreateExhaustStream (pss, (OBJHANDLE)this, &ts->level, &ts->ref, &ts->dir);
	PsRecordAdd (0, ts, pss, pos, dir, 0, ps);
	if (!ps) return 0; // not supported by the graphics client

	oapi::ParticleStream **tmp = new oapi::ParticleStream*[ncontrail+1]; TRACENEW
	if (ncontrail) {
		memcpy (tmp, contrail, ncontrail*sizeof(oapi::ParticleStream*));
		delete []contrail;
	}
	contrail = tmp;
	contrail[ncontrail] = ps;
	if (pos) // local position reference
		contrail[ncontrail]->SetFixedPos (MakeVECTOR3(*pos));
	if (dir) // local direction reference
		contrail[ncontrail]->SetFixedDir (MakeVECTOR3(*dir));
	return contrail[ncontrail++];
}

// ==============================================================

bool Vessel::DelParticleStream (oapi::ParticleStream *ps)
{
	return DelExhaustStream (ps) || DelReentryStream (ps);
}

// ==============================================================

bool Vessel::DelExhaustStream (oapi::ParticleStream *ep)
{
	if (!ncontrail) return false;

	DWORD i, j, k;
	for (i = 0; i < ncontrail; i++)
		if (contrail[i] == ep) break;
	if (i == ncontrail) return false;

	PsRecordDel (ep);
	ep->Detach();
	// we detach the contrail from its source, but leave it
	// to the scene to delete it once all particles have expired

	oapi::ParticleStream **tmp;
	if (ncontrail > 1) {
		tmp = new oapi::ParticleStream*[ncontrail-1]; TRACENEW
		for (j = k = 0; j < ncontrail; j++)
			if (j != i) tmp[k++] = contrail[j];
	} else tmp = 0;
	delete []contrail;
	contrail = tmp;
	ncontrail--;
	return true;
}

// ==============================================================

oapi::ParticleStream *Vessel::AddReentryStream (PARTICLESTREAMSPEC *pss)
{
	int kind = psDefaultReentry ? 3 : 2;
	if (!g_pOrbiter->Cfg()->CfgVisualPrm.bParticleStreams) { PsRecordAdd (kind, 0, pss, 0, 0, 0, 0); return 0; }
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient ();
	if (!gc) { PsRecordAdd (kind, 0, pss, 0, 0, 0, 0); return 0; }
	oapi::ParticleStream *ps = gc->clbkCreateReentryStream (pss, (OBJHANDLE)this);
	PsRecordAdd (kind, 0, pss, 0, 0, 0, ps);
	if (!ps) return 0; // not supported by the graphics client

	oapi::ParticleStream **tmp = new oapi::ParticleStream*[nreentrystream+1]; TRACENEW
	if (nreentrystream) {
		memcpy (tmp, reentrystream, nreentrystream*sizeof(oapi::ParticleStream*));
		delete []reentrystream;
	}
	reentrystream = tmp;
	reentrystream[nreentrystream] = ps;
	return reentrystream[nreentrystream++];
}

// ==============================================================

void Vessel::SetDefaultReentryStream ()
{
	PARTICLESTREAMSPEC plasmastream = {
		0, size*1.5, 15, 0, 0.01, 0.5, 3, 3, PARTICLESTREAMSPEC::EMISSIVE,
		PARTICLESTREAMSPEC::LVL_FLAT, 1, 1,
		//PARTICLESTREAMSPEC::ATM_PLIN, reentry.plimit, 2*reentry.plimit
		PARTICLESTREAMSPEC::ATM_PLOG, 2e8, 1e11
	};
	psDefaultReentry = true;
	AddReentryStream (&plasmastream);
	psDefaultReentry = false;
}

// ==============================================================
// particle streams as defined (fork addition: GetParticleStreamInfo)

void Vessel::PsRecordAdd (int kind, ThrustSpec *ts, const PARTICLESTREAMSPEC *pss, const Vector *pos, const Vector *dir, const double *lvl, oapi::ParticleStream *ps)
{
	PsRecord r;
	memset (&r.info, 0, sizeof (r.info));
	r.info.kind = kind;
	r.info.th = (THRUSTER_HANDLE)ts;
	if (pss) r.info.spec = *pss;
	r.info.fixedPos = (pos != 0);
	r.info.fixedDir = (dir != 0);
	if (pos) r.info.pos = MakeVECTOR3 (*pos);
	else if (ts) r.info.pos = ts->ref;
	if (dir) r.info.dir = MakeVECTOR3 (*dir);
	else if (ts) r.info.dir = ts->dir;
	r.info.level = (kind == 0 && ts ? &ts->level : lvl);
	r.info.created = (ps != 0);
	r.ps = ps;
	psrec.push_back (r);
}

void Vessel::PsRecordDel (oapi::ParticleStream *ps)
{
	if (!ps) return;
	for (size_t i = 0; i < psrec.size(); i++)
		if (psrec[i].ps == ps) { psrec.erase (psrec.begin() + i); return; }
}

// ==============================================================

bool Vessel::DelReentryStream (oapi::ParticleStream *ep)
{
	if (!nreentrystream) return false;

	DWORD i, j, k;

	for (i = 0; i < nreentrystream; i++)
		if (reentrystream[i] == ep) break;
	if (i == nreentrystream) return false;

	PsRecordDel (ep);
	ep->Detach();
	// we detach the contrail from its source, but leave it
	// to the scene to delete it once all particles have expired

	oapi::ParticleStream **tmp;
	if (nreentrystream > 1) {
		tmp = new oapi::ParticleStream*[nreentrystream-1]; TRACENEW
		for (j = k = 0; j < nreentrystream; j++)
			if (j != i) tmp[k++] = reentrystream[j];
	} else tmp = 0;
	delete []reentrystream;
	reentrystream = tmp;
	nreentrystream--;
	return true;
}

// ==============================================================

void Vessel::ClearReentryStreams ()
{
	if (nreentrystream) {
		for (DWORD i = 0; i < nreentrystream; i++)
			reentrystream[i]->Detach();
		delete []reentrystream;
		reentrystream = NULL;
		nreentrystream = 0;
	}
}

// ==============================================================

LightEmitter *Vessel::AddPointLight (const VECTOR3 &pos, double range, double att0, double att1, double att2, COLOUR4 col_diff, COLOUR4 col_spec, COLOUR4 col_ambi)
{
	LightEmitter **tmp = new LightEmitter*[nemitter+1];
	if (nemitter) {
		memcpy (tmp, emitter, nemitter*sizeof(LightEmitter*));
		delete []emitter;
	}
	emitter = tmp;
	LightEmitter *pl = new PointLight ((OBJHANDLE)this, pos, range, att0, att1, att2, col_diff, col_spec, col_ambi);
	emitter[nemitter++] = pl;
	return pl;
}

// ==============================================================

LightEmitter *Vessel::AddSpotLight (const VECTOR3 &pos, const VECTOR3 &dir, double range, double att0, double att1, double att2, double umbra, double penumbra, COLOUR4 col_diff, COLOUR4 col_spec, COLOUR4 col_ambi)
{
	LightEmitter **tmp = new LightEmitter*[nemitter+1];
	if (nemitter) {
		memcpy (tmp, emitter, nemitter*sizeof(LightEmitter*));
		delete []emitter;
	}
	emitter = tmp;
	LightEmitter *pl = new SpotLight ((OBJHANDLE)this, pos, dir, range, att0, att1, att2, umbra, penumbra, col_diff, col_spec, col_ambi);
	emitter[nemitter++] = pl;
	return pl;
}

// ==============================================================

void Vessel::ClearLightEmitters ()
{
	if (!nemitter) return; // nothing to do
	for (DWORD i = 0; i < nemitter; i++) {
		if (emitter[i]) delete emitter[i];
	}
	delete []emitter;
	nemitter = 0;
}

// ==============================================================

bool Vessel::DelLightEmitter (LightEmitter *le)
{
	DWORD i, j, k;
	for (i = 0; i < nemitter; i++) {
		if (emitter[i] == le) {
			LightEmitter **tmp;
			if (nemitter > 1) {
				tmp = new LightEmitter*[nemitter-1];
				for (j = k = 0; j < nemitter; j++)
					if (j != i) tmp[k++] = emitter[j];
			} else tmp = NULL;
			delete []emitter;
			emitter = tmp;
			delete le;
			nemitter--;
			return true;
		}
	}
	return false;
}

// ==============================================================

void Vessel::LightEmitterState (LightEmitter *le, int param, void *value)
{
	DWORD idx;
	char cbuf[256];
	for (idx = 0; idx < nemitter; idx++)
		if (emitter[idx] == le) break;
	if (idx == nemitter) return;
	switch (param) {
	case 0: { // activation state
		bool active = *(bool*)value;
		sprintf (cbuf, "%d ACTIVATE %d", idx, active);
		FRecorder_SaveEvent ("LIGHTSOURCE", cbuf);
	} break;
	}
}

// ==============================================================

void Vessel::ShiftLightEmitters (const VECTOR3 &ofs)
{
	DWORD i;
	for (i = 0; i < nemitter; i++) {
		emitter[i]->ShiftExplicitPosition (ofs);
	}
}

// ==============================================================

TankSpec *Vessel::CreatePropellantResource (double maxmass, double mass, double efficiency)
{
	TankSpec *ts = new TankSpec; TRACENEW
	ts->maxmass = maxmass;
	ts->mass = ts->pmass = (mass >= 0.0 ? mass : maxmass);
	ts->efficiency = efficiency;
	TankSpec **pts = new TankSpec*[ntank+1]; TRACENEW
	if (ntank) {
		memcpy (pts, tank, ntank * sizeof(TankSpec*));
		delete []tank;
	}
	tank = pts;
	if (!ntank) def_tank = ts;
	return tank[ntank++] = ts;
}

// ==============================================================

void Vessel::DelPropellantResource (TankSpec *ts)
{
	DWORD i, j, k;

	// unlink thrusters which refer to ts
	for (auto it = m_thruster.begin(); it != m_thruster.end(); it++)
		if ((*it)->tank == ts) (*it)->tank = nullptr;

	// if we delete the default tank, reset
	if (def_tank == ts) def_tank = 0;

	// remove resource
	for (i = ntank-1; (int)i >= 0; i--) {
		if (tank && tank[i] == ts) {
			TankSpec **tmp;
			if (ntank > 1) {
				tmp = new TankSpec*[ntank-1]; TRACENEW
				for (j = k = 0; j < ntank; j++)
					if (j != i) tmp[k++] = tank[j];
			} else tmp = 0;
			delete []tank;
			tank = tmp;
			ntank--;
		}
	}
}

// ==============================================================

void Vessel::ClearPropellantResources ()
{
	// unlink all thrusters from their fuel resources
	for (auto it = m_thruster.begin(); it != m_thruster.end(); it++)
		(*it)->tank = nullptr;

	// remove all fuel resources
	if (ntank) {
		for (DWORD i = 0; i < ntank; i++)
			delete tank[i];
		delete []tank;
		tank = NULL;
		ntank = 0;
	}

	// reset default tank
	def_tank = 0;
}

// ==============================================================

double Vessel::GetPropellantFlowrate (const TankSpec *ts) const
{
	return (ts->pmass - ts->mass) * td.iSimDT;
}

// ==============================================================

PortSpec *Vessel::CreateDock (const Vector &pos, const Vector &dir, const Vector &rot)
{
	PortSpec **tmp = new PortSpec*[ndock+1]; TRACENEW
	if (ndock) {
		memcpy (tmp, dock, ndock*sizeof (PortSpec*));
		delete []dock;
	}
	dock = tmp;
	dock[ndock] = new PortSpec; TRACENEW
	dock[ndock]->ref.Set (pos);
	dock[ndock]->dir.Set (dir);
	dock[ndock]->rot.Set (rot);
	dock[ndock]->mate = 0;
	dock[ndock]->ids  = 0;
	dock[ndock]->pending = 0;
	dock[ndock]->refused = 0;
	dock[ndock]->status = 0;
	dock[ndock]->owner = this;
	dock[ndock]->autodock = true;
	return dock[ndock++];
}

// ==============================================================

void Vessel::SetDockParams (PortSpec *dock, const Vector &pos, const Vector &dir, const Vector &rot)
{
	dock->ref.Set (pos);
	dock->dir.Set (dir);
	dock->rot.Set (rot);
}

// ==============================================================

void Vessel::ShiftDocks (const Vector &ofs)
{
	for (DWORD i = 0; i < ndock; i++)
		SetDockParams (dock[i], dock[i]->ref+ofs, dock[i]->dir, dock[i]->rot);
}

// ==============================================================

void Vessel::SetDockIDS (PortSpec *dock, float freq, float range)
{
	if (dock->ids) {
		dock->ids->SetFreq (freq);
		dock->ids->SetRange (range);
	} else {
		dock->ids = new Nav_IDS (this, dock, freq, range); TRACENEW
	}
}

// ==============================================================

bool Vessel::DelDock (PortSpec *dk)
{
	for (DWORD i = 0; i < ndock; i++)
		if (dock[i] == dk) return DelDock (i);
	return false;
}

// ==============================================================

bool Vessel::DelDock (DWORD i)
{
	if (i >= ndock) return false;
	if (dock[i]->mate) Undock (i, 0, 0.0); // undock docked vessel before deleting the dock
	if (dock[i]->ids) {
		g_psys->BroadcastVessel (MSG_KILLNAVSENDER, dock[i]->ids);
		delete dock[i]->ids;
	}
	delete dock[i];
	PortSpec **tmp;
	if (ndock > 1) {
		DWORD j, k;
		tmp = new PortSpec*[ndock-1]; TRACENEW
		for (j = k = 0; j < ndock; j++)
			if (j != i) tmp[k++] = dock[j];
	} else tmp = 0;
	delete []dock;
	dock = tmp;
	ndock--;
	return true;
}

// ==============================================================

void Vessel::ClearDockDefinitions ()
{
	if (ndock) {
		for (DWORD i = 0; i < ndock; i++) {
			if (dock[i]->mate) Undock (i, 0, 0.0);
			if (dock[i]->ids) {
				g_psys->BroadcastVessel (MSG_KILLNAVSENDER, dock[i]->ids);
				delete dock[i]->ids;
			}
			delete dock[i];
		}
		delete []dock;
		dock = NULL;
		ndock = 0;
	}
}

// ==============================================================

void Vessel::RegisterDocking (DWORD did, Vessel *mate, DWORD matedid)
{
	if (mate) {
		dock[did]->mate = mate;
		dock[did]->matedock = matedid;
		dock[did]->pending = 0;
		dock[did]->status = 0;
		if (modIntf.v->Version() >= 1)
			((VESSEL2*)modIntf.v)->clbkDockEvent (did, (OBJHANDLE)mate);
	}
}

// ==============================================================

void Vessel::UnregisterDocking (DWORD did)
{
	if (dock[did]->mate) {
		dock[did]->mate = 0;
		if (modIntf.v->Version() >= 1)
			((VESSEL2*)modIntf.v)->clbkDockEvent (did, 0);
		undock_t = td.SimT0;
	}
}

// ==============================================================

void Vessel::MoveDock(PortSpec* pD, const Vector& pos, const Vector& dir, const Vector& rot)
{
	pD->ref = pos;
	pD->dir = dir;
	pD->rot = rot;
	if (pD->mate) if (supervessel) supervessel->SoftDockUpdate(this, pD);
}

// ==============================================================

PortSpec* Vessel::GetProxyDock(PortSpec *pD)
{
	double maxd = 1e30;
	PortSpec* pTgt = nullptr;
	if (ndock == 0) return nullptr;
	if (pD->mate) return nullptr;

	assert(pD->owner == this);

	Vector dofs = mul(s0->R, pD->ref);

	for (auto v : g_psys->GetVessels())
	{
		if (v == this) continue;
		if (v->proxybody != proxybody) continue;
		if (v->ndock == 0) continue;
		
		double dst = s0->pos.dist(v->GPos());
		if ((dst < 1.5 * (size + v->Size()) || (dst < size + v->Size() + 1e3))) { // valid candidate		
			for (int k = 0; k < v->ndock; k++) { // loop over vessel's docks
				if (v->dock[k]->mate) continue; // dock already busy
				Vector dref = tmul(v->GRot(), dofs + s0->pos - v->GPos());
				dref = dref - v->dock[k]->ref;
				double d = dref.length();
				if (d < maxd) {
					maxd = d;
					pTgt = v->dock[k];
				}
			}	
		}
	}
	return pTgt;
}

// ==============================================================

bool Vessel::GetTargetDockAlignment(PortSpec* pD, PortSpec* pT, Vector* ref, Vector* dir, Vector* rot, Vector* vel)
{
	Vessel* pVT = pT->owner;
	if (pVT->proxybody != proxybody) return false;
	if (ref) *ref = tmul(GRot(), mul(pVT->GRot(), pT->ref) + pVT->GPos() - GPos()) - pD->ref;
	if (dir) *dir = tmul(GRot(), mul(pVT->GRot(), pT->dir));
	if (rot) *rot = tmul(GRot(), mul(pVT->GRot(), pT->rot));
	if (vel) *vel = mul(GRot(), crossp(pD->ref, s0->omega)) + s0->vel - pVT->s0->vel; // relvel ECL 
	return true;
}

// ==============================================================

int Vessel::Dock (Vessel *target, DWORD mydid, DWORD tgtdid, DWORD mode)
{
	if (dock[mydid]->mate) return 1;          // error: my dock already in use
	if (target->dock[tgtdid]->mate) return 2; // error: target dock already in use
	if (supervessel)
		if (supervessel->isComponent (target)) return 3;
		// error: we are already docked to the target (directly or indirectly)
	for (Vessel *v : { this, target }) if (v->warpdrive) v->warpdrive->Drop ();

	// (how they met, for the sound: the ports' closing speed, the stacks' reduced mass)
	double dockSpeed, dockMass;
	{
		collision::Port pa (PortState (*s0, mydid)), pb (target->PortState (*target->s0, tgtdid));
		dockSpeed = (pa.vel - pb.vel).length ();
		double ma = supervessel ? supervessel->Mass () : Mass ();
		double mb = target->supervessel ? target->supervessel->Mass () : target->Mass ();
		dockMass = ma + mb > 0.0 ? ma * mb / (ma + mb) : 0.0;
	}

	if (mode) {
		Vector P;
		Matrix R;
		if (mode == 3) { // Soft-dock, continue with mode 0
			Vector rf, dr, rt;
			if (GetTargetDockAlignment(dock[mydid], target->dock[tgtdid], &rf, &dr, &rt)) {
				dock[mydid]->ref = rf + dock[mydid]->ref;
				dock[mydid]->dir = -dr;
				dock[mydid]->rot = rt;
			}
			mode = 0;
		}

		if (mode == 1) { // drag target to our current position
			RelDockingPos (target, mydid, tgtdid, P, R);
			target->RPlace (s0->pos + mul(s0->R, P), s0->vel);
			R.premul (s0->R);
			target->fstatus = fstatus;
			target->SetRotationMatrix (R);
			target->UpdateProxies();
			target->UpdateSurfParams();
			target->bSurfaceContact = target->CheckSurfaceContact();
		} else { // drag vessel to target position
			target->RelDockingPos (this, tgtdid, mydid, P, R);
			RPlace (target->GPos() + mul(target->GRot(), P), target->GVel());
			R.premul (target->GRot());
			SetRotationMatrix (R);
			UpdateProxies();
			UpdateSurfParams();
			fstatus = target->fstatus;
			bSurfaceContact = CheckSurfaceContact();
		}
	}
	g_psys->DockVessels (this, target, mydid, tgtdid);
	RegisterDocking (mydid, target, tgtdid);
	target->RegisterDocking (tgtdid, this, mydid);
	if (audio::System *as = g_pOrbiter->Audio ()) // (the clunk and the latches)
		as->Docked (this, audio::V3 (dock[mydid]->ref.x, dock[mydid]->ref.y, dock[mydid]->ref.z), true, dockSpeed, dockMass);
	if (this == g_focusobj || target == g_focusobj) { // (the player hears of it)
		char detail[256];
		// (the player's vessel first)
		if (target == g_focusobj) snprintf (detail, sizeof (detail), "%s to %s, port %d", target->Name(), name.c_str(), (int)mydid + 1);
		else snprintf (detail, sizeof (detail), "%s to %s, port %d", name.c_str(), target->Name(), (int)tgtdid + 1);
		flightevent::Post (flightevent::SUCCESS, "Docked", detail);
	}
	return 0;
}

// ==============================================================

bool Vessel::Undock (UINT did, const Vessel *exclude, double vsep)
{
	bool undocked = false;
	DWORD n, n0, n1;

	if (did == ALLDOCKS) n0 = 0, n1 = ndock;
	else                 n1 = (n0 = did) + 1;

	for (n = n0; n < n1; n++) {
		if (n < ndock && dock[n]->mate && dock[n]->mate != exclude) {
			if (this == g_focusobj || dock[n]->mate == g_focusobj) {
				char detail[256];
				snprintf (detail, sizeof (detail), "%s from %s", name.c_str(), dock[n]->mate->Name());
				flightevent::Post (flightevent::INFO, "Undocked", detail);
			}
			if (audio::System *as = g_pOrbiter->Audio ()) { // (the latches and the push-off: on both)
				as->Docked (this, audio::V3 (dock[n]->ref.x, dock[n]->ref.y, dock[n]->ref.z), false, vsep);
				const PortSpec *mp = dock[n]->mate->dock[dock[n]->matedock];
				as->Docked (dock[n]->mate, audio::V3 (mp->ref.x, mp->ref.y, mp->ref.z), false, vsep);
			}
			g_psys->UndockVessel (supervessel, this, n, vsep);
			dock[n]->mate->UnregisterDocking (dock[n]->matedock);
			UnregisterDocking (n);
			undocked = true;
		}
	}
	if (bFRrecord && undocked) { // record undock event
		std::string buf;
		for (n = n0; n < n1; ++n) buf += ' ' + std::to_string(n);
		FRecorder_SaveEvent("UNDOCK", buf.substr(1).data());
	}
	return undocked;
}

// ==============================================================

struct UndockSpec {
	Vessel *vessel;
	const Vessel *exclude;
	double vsep;
} undockspec;

bool Vessel::ClbkSelect_Undock (Select *menu, int item, char *str, void *data)
{
	UndockSpec *us = (UndockSpec*)data;
	DWORD i;
	char cbuf[16] = "Dock ";
	for (i = 0; i < us->vessel->ndock; i++) {
		sprintf(cbuf + 5, "%d", i + 1);
		menu->Append (cbuf, us->vessel->dock[i]->mate ? 0 : ITEM_NOHILIGHT);
	}
	return true;
}

bool Vessel::ClbkEnter_Undock (Select *menu, int item, char *str, void *data)
{
	return ClbkName_Undock (0, str+5, data);
}

bool Vessel::ClbkName_Undock (InputBox*, char *str, void *data)
{
	UINT did;
	UndockSpec *us = (UndockSpec*)data;
	if (sscanf (str, "%d", &did) && did >= 1 && did <= us->vessel->ndock)
		return us->vessel->Undock (did-1, us->exclude, us->vsep);
	else
		return false;	
}

void Vessel::UndockInteractive (const Vessel *exclude, double vsep)
{
	UINT did = 0;
	undockspec.vessel = this;
	undockspec.exclude = exclude;
	undockspec.vsep = vsep;
	if (ndock == 1) {
		Undock (0, exclude, vsep);
	} else if (ndock) {
		if (ndock <= 20) {
			g_select->Open ("Select docking port to undock", ClbkSelect_Undock, ClbkEnter_Undock, (void*)&undockspec);
		} else {
			char cbuf[128] = "Select docking port to undock ";
			sprintf (cbuf+strlen(cbuf), "(1-%d)", ndock);
			g_input->Open (cbuf, 0, 20, ClbkName_Undock, (void*)&undockspec);
		}
	}
}

// ==============================================================

void Vessel::RelDockingPos (const Vessel *target, UINT mydid, UINT tgtdid, Vector &P, Matrix &R)
{
	// Calculate the relative position 'P' and orientation 'R' of 'target'
	// in my reference frame, if we are docked between 'mydid' and 'tgtdid'

	// relative orientation
	Vector as(target->dock[tgtdid]->dir);
	Vector bs(target->dock[tgtdid]->rot);
	Vector cs(crossp(as,bs));
	Vector at(-dock[mydid]->dir);
	Vector bt( dock[mydid]->rot);
	Vector ct(crossp(at,bt));
	double den = cs.x * (as.y*bs.z - as.z*bs.y) +
		         cs.y * (as.z*bs.x - as.x*bs.z) +
				 cs.z * (as.x*bs.y - as.y*bs.x);
	R.m11 = (ct.x * (as.y*bs.z - as.z*bs.y) +
		     bt.x * (as.z*cs.y - as.y*cs.z) +
			 at.x * (bs.y*cs.z - bs.z*cs.y)) / den;
	R.m12 = (ct.x * (as.z*bs.x - as.x*bs.z) +
			 bt.x * (as.x*cs.z - as.z*cs.x) +
		     at.x * (bs.z*cs.x - bs.x*cs.z)) / den;
	R.m13 = (ct.x * (as.x*bs.y - as.y*bs.x) +
		     bt.x * (as.y*cs.x - as.x*cs.y) +
			 at.x * (bs.x*cs.y - bs.y*cs.x)) / den;
	R.m21 = (ct.y * (as.y*bs.z - as.z*bs.y) +
		     bt.y * (as.z*cs.y - as.y*cs.z) +
			 at.y * (bs.y*cs.z - bs.z*cs.y)) / den;
	R.m22 = (ct.y * (as.z*bs.x - as.x*bs.z) +
		     bt.y * (as.x*cs.z - as.z*cs.x) +
			 at.y * (bs.z*cs.x - bs.x*cs.z)) / den;
	R.m23 = (ct.y * (as.x*bs.y - as.y*bs.x) +
		     bt.y * (as.y*cs.x - as.x*cs.y) +
			 at.y * (bs.x*cs.y - bs.y*cs.x)) / den;
	R.m31 = (ct.z * (as.y*bs.z - as.z*bs.y) +
		     bt.z * (as.z*cs.y - as.y*cs.z) +
			 at.z * (bs.y*cs.z - bs.z*cs.y)) / den;
	R.m32 = (ct.z * (as.z*bs.x - as.x*bs.z) +
		     bt.z * (as.x*cs.z - as.z*cs.x) +
			 at.z * (bs.z*cs.x - bs.x*cs.z)) / den;
	R.m33 = (ct.z * (as.x*bs.y - as.y*bs.x) +
		     bt.z * (as.y*cs.x - as.x*cs.y) +
			 at.z * (bs.x*cs.y - bs.y*cs.x)) / den;

	// relative position
	P.Set (dock[mydid]->ref - mul (R, target->dock[tgtdid]->ref));
}


AttachmentSpec *Vessel::CreateAttachment (bool toparent, const Vector &pos, const Vector &dir, const Vector &rot, const char *id, bool loose)
{
	AttachmentSpec *as;
	if (toparent) { // create attachment to parent vessel
		AttachmentSpec **tmp = new AttachmentSpec*[npattach+1]; TRACENEW
		if (npattach) {
			memcpy (tmp, pattach, npattach*sizeof (AttachmentSpec*));
			delete []pattach;
		}
		pattach = tmp;
		as = pattach[npattach++] = new AttachmentSpec; TRACENEW
	} else {        // create attachment for child vessel
		AttachmentSpec **tmp = new AttachmentSpec*[ncattach+1]; TRACENEW
		if (ncattach) {
			memcpy (tmp, cattach, ncattach*sizeof (AttachmentSpec*));
			delete []cattach;
		}
		cattach = tmp;
		as = cattach[ncattach++] = new AttachmentSpec; TRACENEW
	}
	as->ref.Set (pos);
	as->dir.Set (dir);
	as->rot.Set (rot);
	as->toparent = toparent;
	as->loose = loose;
	as->mate = 0;
	strncpy (as->id, id, 8);
	return as;
}

bool Vessel::DelAttachment (AttachmentSpec *as)
{
	int i, j, k;

	// first check the "to parent" attachment list
	for (i = 0; i < npattach; i++) {
		if (as == pattach[i]) {
			// detach from parent if required
			if (as == attach) DetachFromParent();
			// remove attachment spec from list
			AttachmentSpec **tmp = NULL;
			if (npattach > 1) {
				tmp = new AttachmentSpec*[npattach-1];
				for (j = k = 0; j < npattach; j++)
					if (j != i) tmp[k++] = pattach[j];
			}
			delete []pattach;
			pattach = tmp;
			npattach--;
			return true;
		}
	}

	// now check the "to child" attachment list
	for (i = 0; i < ncattach; i++) {
		if (as == cattach[i]) {
			// detach from child if required
			if (as->mate) DetachChild (as);
			// remove attachment spec from list
			AttachmentSpec **tmp = NULL;
			if (ncattach > 1) {
				tmp = new AttachmentSpec*[ncattach-1];
				for (j = k = 0; j < ncattach; j++)
					if (j != i) tmp[k++] = cattach[j];
			}
			delete []cattach;
			cattach = tmp;
			ncattach--;
			return true;
		}
	}

	// attachment point not found
	return false;
}

void Vessel::ClearAttachments ()
{
	if (attach) DetachFromParent();
	if (npattach) {
		for (DWORD i = 0; i < npattach; i++)
			delete pattach[i];
		delete []pattach;
		pattach = NULL;
		npattach = 0;
	}
	if (ncattach) {
		for (DWORD i = 0; i < ncattach; i++) {
			if (cattach[i]->mate) DetachChild (cattach[i]);
			delete cattach[i];
		}
		delete []cattach;
		cattach = NULL;
		ncattach = 0;
	}
}

void Vessel::SetAttachmentParams (AttachmentSpec *as, const Vector &pos, const Vector &dir, const Vector &rot)
{
	Vector at(-as->dir);
	Vector bt( as->rot);
	Vector ct(crossp(at,bt));

	as->ref.Set (pos);
	as->dir.Set (dir);
	as->rot.Set (rot);

	if (as->mate) {
		if (as->toparent) {
			// this doesn't currently allow for loose attachment updates
			InitAttachmentToParent (as);
			UpdatePassive ();
		} else {
			Matrix R1(at.x, at.y, at.z,  bt.x, bt.y, bt.z,  ct.x, ct.y, ct.z);
			at.Set (-as->dir), bt.Set (as->rot), ct.Set (crossp(at,bt));
			Matrix R2(at.x, bt.x, ct.x,  at.y, bt.y, ct.y,  at.z, bt.z, ct.z);
			as->mate->attach_rrot.premul (R1);
			as->mate->attach_rrot.premul (R2);
			as->mate->attach_rrot.orthogonalise (++orthoaxis % 3);
			as->mate->attach_rpos.Set (as->ref - mul (as->mate->attach_rrot, as->mate_attach->ref));
			as->mate->UpdatePassive ();
		}
	}
}

bool Vessel::AttachChild (Vessel *child, AttachmentSpec *as, AttachmentSpec *asc, bool allow_loose, bool joined)
{
	// (payloads in the vessel's dynamics: the joint velocity conserves momentum.
	// Not for a scenario's: the saved velocity is the joint one, and while the
	// ships are made their global velocities are not all known yet)
	Vector vc (child->GVel()), vp (GVel());
	if (!child->AttachToParent (this, as, asc, allow_loose)) return false;
	if (attached_mass) {
		UpdateMass();
		double mc = 0.0, I[3][3] = {{0,0,0},{0,0,0},{0,0,0}};
		child->AccumulatePayload (Vector(0,0,0), Matrix(1,0,0, 0,1,0, 0,0,1), mc, I);
		if (mass > 0.0 && !joined) AddVelocity ((vc - vp) * (mc / mass));
	}
	as->mate = child;
	as->mate_attach = asc;
	if (bFRrecord) {
		DWORD pidx = GetAttachmentIndex (as);
		DWORD cidx = child->GetAttachmentIndex (asc);
		char cbuf[256];
		sprintf (cbuf, "%s %d %d", child->Name(), pidx, cidx);
		if (allow_loose) strcat (cbuf, " LOOSE");
		FRecorder_SaveEvent ("ATTACH", cbuf);
	}
	return true;
}

bool Vessel::AttachToParent (Vessel *parent, AttachmentSpec *asp, AttachmentSpec *as, bool allow_loose)
{
	if (attach) DetachFromParent(); // already attached to a parent
	if (!as) return false;
	if (warpdrive) warpdrive->Drop ();
	as->mate = parent;
	as->mate_attach = asp;
	InitAttachmentToParent (as, allow_loose);
	return true;
}

bool Vessel::DetachChild (AttachmentSpec *asp, double v)
{
	if (!asp->mate) return false; // nothing attached
	// (payloads in the vessel's dynamics: the recoil of the ejection)
	Vessel *child = asp->mate;
	Vector eject (0,0,0);
	double mc = 0.0;
	if (attached_mass && v && child->attach) {
		const StateVectors *cs = (g_bStateUpdate && child->s1 && child->s1 != child->s0) ? child->s1 : child->s0;
		eject = mul (cs->R, tmul (child->attach_rrot, child->attach->mate_attach->dir)) * v;
		double I[3][3] = {{0,0,0},{0,0,0},{0,0,0}};
		child->AccumulatePayload (Vector(0,0,0), Matrix(1,0,0, 0,1,0, 0,0,1), mc, I);
	}
	if (!asp->mate->DetachFromParent (v)) return false;
	asp->mate = 0;
	if (attached_mass) {
		UpdateMass();
		if (mc > 0.0 && mass > 0.0) AddVelocity (-eject * (mc / mass));
	}
	if (bFRrecord) {
		DWORD pidx = GetAttachmentIndex (asp);
		char cbuf[256];
		sprintf (cbuf, "%d, %0.3f", pidx, v);
		FRecorder_SaveEvent ("DETACH", cbuf);
	}
	return true;
}

bool Vessel::DetachFromParent (double v)
{
	if (!attach || !proxybody) return false; // we are not attached to any parent
	Vessel *prnt = attach->mate;

	// (during the state update, e.g. from a post-step callback, the new
	// states are those of the end of the step)
	bool upd = g_bStateUpdate && s1 && s1 != s0 && prnt->s1 && prnt->s1 != prnt->s0;
	const StateVectors *st = upd ? s1 : s0, *ps = upd ? prnt->s1 : prnt->s0;
	Vector vel(st->vel);
	cbody = prnt->cbody;
	vel += mul (ps->R, crossp (attach_rpos, ps->omega));
	if (v) { // ejection velocity
		vel += mul (st->R, tmul (attach_rrot, attach->mate_attach->dir)) * v;
	}
	//fstatus = FLIGHTSTATUS_FREEFLIGHT;
	RPlace (st->pos, vel);
	UpdateProxies ();
	sp.alt = s0->pos.dist (proxybody->GPos()) - proxybody->Size();
	UpdateSurfParams ();
	bSurfaceContact = CheckSurfaceContact();
	attach->mate = 0;
	attach->mate_attach->mate = 0;
	attach = 0;

	// (the body the payload was part of: the root of the attachments, or its composite)
	Vessel *root = prnt;
	while (root->attach) root = root->attach->mate;
	g_psys->Collider().Released (root->supervessel ? (VesselBase*)root->supervessel : (VesselBase*)root, this);

	if (bFRplayback) FRecorder_CheckEnd();
	//bFRplayback = false;

	return true;
}

// ==============================================================

void Vessel::InitAttachmentToParent (AttachmentSpec *asc, bool allow_loose)
{
	// define rotation matrix from child to parent
	AttachmentSpec *asp = asc->mate_attach; // parent attachment

	if (allow_loose && asp->loose) { // freeze current relative child orientation

		attach_rrot.Set (GRot());
		attach_rrot.tpremul (asc->mate->GRot());

	} else {

		Vector as(asc->dir);
		Vector bs(asc->rot);
		Vector cs(crossp(as,bs));
		Vector at(-asp->dir);
		Vector bt( asp->rot);
		Vector ct(crossp(at,bt));
		double den = cs.x * (as.y*bs.z - as.z*bs.y) +
			     cs.y * (as.z*bs.x - as.x*bs.z) +
				 cs.z * (as.x*bs.y - as.y*bs.x);
		attach_rrot.m11 = (ct.x * (as.y*bs.z - as.z*bs.y) +
			               bt.x * (as.z*cs.y - as.y*cs.z) +
				           at.x * (bs.y*cs.z - bs.z*cs.y)) / den;
		attach_rrot.m12 = (ct.x * (as.z*bs.x - as.x*bs.z) +
				           bt.x * (as.x*cs.z - as.z*cs.x) +
				           at.x * (bs.z*cs.x - bs.x*cs.z)) / den;
		attach_rrot.m13 = (ct.x * (as.x*bs.y - as.y*bs.x) +
			               bt.x * (as.y*cs.x - as.x*cs.y) +
				           at.x * (bs.x*cs.y - bs.y*cs.x)) / den;
		attach_rrot.m21 = (ct.y * (as.y*bs.z - as.z*bs.y) +
			               bt.y * (as.z*cs.y - as.y*cs.z) +
				           at.y * (bs.y*cs.z - bs.z*cs.y)) / den;
		attach_rrot.m22 = (ct.y * (as.z*bs.x - as.x*bs.z) +
			               bt.y * (as.x*cs.z - as.z*cs.x) +
				           at.y * (bs.z*cs.x - bs.x*cs.z)) / den;
		attach_rrot.m23 = (ct.y * (as.x*bs.y - as.y*bs.x) +
			               bt.y * (as.y*cs.x - as.x*cs.y) +
				           at.y * (bs.x*cs.y - bs.y*cs.x)) / den;
		attach_rrot.m31 = (ct.z * (as.y*bs.z - as.z*bs.y) +
			               bt.z * (as.z*cs.y - as.y*cs.z) +
				           at.z * (bs.y*cs.z - bs.z*cs.y)) / den;
		attach_rrot.m32 = (ct.z * (as.z*bs.x - as.x*bs.z) +
			               bt.z * (as.x*cs.z - as.z*cs.x) +
				           at.z * (bs.z*cs.x - bs.x*cs.z)) / den;
		attach_rrot.m33 = (ct.z * (as.x*bs.y - as.y*bs.x) +
			               bt.z * (as.y*cs.x - as.x*cs.y) +
				           at.z * (bs.x*cs.y - bs.y*cs.x)) / den;
	}

	// child position relative to parent
	attach_rpos.Set (asp->ref - mul (attach_rrot, asc->ref));
	attach = asc;
}

// ==============================================================

AttachmentSpec *Vessel::GetAttachmentFromIndex (bool toparent, DWORD i)
{
	if (toparent) return (i < npattach ? pattach[i] : 0);
	else          return (i < ncattach ? cattach[i] : 0);
}

// ==============================================================

DWORD Vessel::GetAttachmentIndex (AttachmentSpec *as) const
{
	if (as->toparent) {
		for (DWORD i = 0; i < npattach; i++)
			if (as == pattach[i]) return i;
	} else {
		for (DWORD i = 0; i < ncattach; i++)
			if (as == cattach[i]) return i;
	}
	return (DWORD)-1;
}

// ==============================================================

void Vessel::ShiftAttachments (const Vector &ofs)
{
	DWORD i;
	for (i = 0; i < npattach; i++)
		SetAttachmentParams (pattach[i], pattach[i]->ref+ofs, pattach[i]->dir, pattach[i]->rot);
	for (i = 0; i < ncattach; i++)
		SetAttachmentParams (cattach[i], cattach[i]->ref+ofs, cattach[i]->dir, cattach[i]->rot);
}

// ==============================================================

void Vessel::AddBeacon (BEACONLIGHTSPEC *bs)
{
	BEACONLIGHTSPEC **tmp = new BEACONLIGHTSPEC*[nbeacon+1]; TRACENEW
	if (nbeacon) {
		memcpy (tmp, beacon, nbeacon*sizeof(BEACONLIGHTSPEC*));
		delete []beacon;
	}
	beacon = tmp;
	beacon[nbeacon++] = bs;
}

bool Vessel::DelBeacon (BEACONLIGHTSPEC *bs)
{
	DWORD i, j, k;
	for (i = 0; i < nbeacon; i++) {
		if (beacon[i] == bs) {
			BEACONLIGHTSPEC **tmp = 0;
			if (nbeacon > 1) {
				tmp = new BEACONLIGHTSPEC*[nbeacon-1]; TRACENEW
				for (j = k = 0; j < nbeacon; j++) {
					if (j != i) tmp[k++] = beacon[j];
				}
			}
			delete []beacon;
			beacon = tmp;
			nbeacon--;
			return true;
		}
	}
	return false;
}

void Vessel::ClearBeacons ()
{
	if (nbeacon) {
		delete []beacon;
		beacon = NULL;
		nbeacon = 0;
	}
}

const BEACONLIGHTSPEC *Vessel::GetBeacon (DWORD idx) const
{
	return (idx < nbeacon ? beacon[idx] : NULL);
}

UINT Vessel::MakeFreeMeshEntry (UINT idx)
{
	if (idx == UINT(-1)) // search for an unused entry in the existing list
		for (idx = 0; idx < nmesh; idx++)
			if (!meshlist[idx]) break;

	if (idx >= nmesh) { // insert beyond end of current list
		MeshList **tmp = new MeshList*[idx+1]; TRACENEW
		if (nmesh) {
			memcpy (tmp, meshlist, nmesh*sizeof(MeshList*));
			delete []meshlist;
		}
		meshlist = tmp;
		for (UINT i = nmesh; i <= idx; i++) meshlist[i] = 0;
		nmesh = idx+1;
	}

	if (!meshlist[idx]) meshlist[idx] = new MeshList; TRACENEW
	return idx;
}

void Vessel::ScanMeshCaps ()
{
	extpassmesh = false;

	for (UINT i = 0; i < nmesh; i++) {
		if (!meshlist[i]) continue;
		if (meshlist[i]->vismode & MESHVIS_EXTPASS) {
			extpassmesh = true;
			break;
		}
	}
}

UINT Vessel::AddMesh (const char *mname, const VECTOR3 *ofs)
{
	return InsertMesh (mname, (UINT)-1, ofs);
}

UINT Vessel::InsertMesh (const char *mname, UINT idx, const VECTOR3 *ofs)
{
	UINT i;
	idx = MakeFreeMeshEntry (idx);

	strncpy (meshlist[idx]->meshname, mname, sizeof (meshlist[idx]->meshname) - 1); // [shape-edit] (bounded)
	meshlist[idx]->meshname[sizeof (meshlist[idx]->meshname) - 1] = '\0';
	if (ofs) memcpy (&meshlist[idx]->meshofs, ofs, sizeof(VECTOR3));
	else     memset (&meshlist[idx]->meshofs, 0, sizeof(VECTOR3));

	meshlist[idx]->hMesh = 0; // no preloaded mesh
	meshlist[idx]->vismode = MESHVIS_EXTERNAL; // external view only by default
	meshlist[idx]->meshlin = Matrix (1,0,0, 0,1,0, 0,0,1), meshlist[idx]->meshxf = false; // [parts]
	meshlist[idx]->collide = 0, meshlist[idx]->hullPts.clear();
	meshlist[idx]->crc = 0;
	for (i = 0; i < strlen(mname); i++)
		*((BYTE*)&meshlist[idx]->crc + (i%4)) += (BYTE)mname[i];
	mesh_crc += meshlist[idx]->crc; // encode mesh name
	for (i = 0; i < sizeof(ofs); i++)
		*((BYTE*)&mesh_crc + (i%4)) += *((BYTE*)&ofs+i); // encode offset
	ScanMeshCaps();
	BroadcastVisMsg (EVENT_VESSEL_INSMESH, idx); // notify visuals

	return idx;
}

UINT Vessel::AddMesh (MESHHANDLE hMesh, const VECTOR3 *ofs)
{
	return InsertMesh (hMesh, (UINT)-1, ofs);
}

UINT Vessel::InsertMesh (MESHHANDLE hMesh, UINT idx, const VECTOR3 *ofs)
{
	UINT i;
	idx = MakeFreeMeshEntry (idx);

	meshlist[idx]->meshname[0] = '\0';
	if (ofs) memcpy (&meshlist[idx]->meshofs, ofs, sizeof(VECTOR3));
	else     memset (&meshlist[idx]->meshofs, 0, sizeof(VECTOR3));

	meshlist[idx]->hMesh = hMesh; // pointer to preloaded mesh
	meshlist[idx]->vismode = MESHVIS_EXTERNAL; // external view only by default
	meshlist[idx]->meshlin = Matrix (1,0,0, 0,1,0, 0,0,1), meshlist[idx]->meshxf = false; // [parts]
	meshlist[idx]->collide = 0, meshlist[idx]->hullPts.clear();
	meshlist[idx]->crc = (DWORD_PTR)hMesh;
	mesh_crc += meshlist[idx]->crc; // encode mesh pointer
	for (i = 0; i < sizeof(ofs); i++)
		*((BYTE*)&mesh_crc + (i%4)) += *((BYTE*)&ofs+i); // encode offset
	ScanMeshCaps();
	BroadcastVisMsg (EVENT_VESSEL_INSMESH, idx); // notify visuals

	return idx;
}

bool Vessel::DelMesh (UINT idx, bool retain_anim)
{
	if (idx >= nmesh) return false; // mesh index out of range
	if (!meshlist[idx]) return false; // mesh already deleted
	
	BroadcastVisMsg (EVENT_VESSEL_DELMESH, idx); // notify visuals
	//g_pOrbiter->VesselEvent (this, EVENT_VESSEL_DELMESH, (void*)idx);
	delete meshlist[idx];
	meshlist[idx] = 0;
	ScanMeshCaps();

	// remove associated animation components
	if (!retain_anim) {
		UINT i, j;
		for (i = 0; i < nanim; i++) {
			ANIMATION &A = anim[i];
			for (j = A.ncomp-1; j != (UINT)-1; j--) {
				ANIMATIONCOMP *AC = A.comp[j];
				if (AC->trans->mesh == idx)
					DelAnimationComponent (i, AC);
			}
			if (!A.ncomp) // no components left
				DelAnimation (i);
		}
	}

	return true;
}

void Vessel::ClearMeshes (bool retain_anim)
{
	if (!nmesh) return;

	if (!retain_anim) ClearAnimations (true);

	for (UINT i = 0; i < nmesh; i++)
		if (meshlist[i]) delete meshlist[i];
	delete []meshlist;
	meshlist = NULL;
	nmesh = 0;
	mesh_crc = 0;
	ScanMeshCaps();
	BroadcastVisMsg (EVENT_VESSEL_DELMESH, (DWORD_PTR)((UINT)-1)); // notify visual
}

bool Vessel::ShiftMesh (UINT idx, const VECTOR3 &ofs)
{
	if (idx >= nmesh || !meshlist[idx]) return false;
	meshlist[idx]->meshofs += ofs;
	BroadcastVisMsg (EVENT_VESSEL_MESHOFS, idx);
	return true;
}

const MESHHANDLE Vessel::GetMeshTemplate (UINT idx) const
{
	if (idx < nmesh && meshlist[idx]) return meshlist[idx]->hMesh;
	else return NULL;
}

Vector Vessel::GetMeshOffset (UINT idx) const
{
	if (idx < nmesh && meshlist[idx]) return MakeVector (meshlist[idx]->meshofs);
	return Vector ();
}

const char *Vessel::GetMeshName (UINT idx) const
{
	if (idx < nmesh && meshlist[idx]->meshname[0]) return meshlist[idx]->meshname;
	else return NULL;
}

Mesh *Vessel::CopyMeshFromTemplate (UINT idx)
{
	if (idx >= nmesh) return 0; // out of range check
	Mesh *mesh = new Mesh; TRACENEW
	MeshList *meshrec = meshlist[idx];
	if (meshrec) {
		if (meshrec->hMesh) { // copy from preloaded mesh
			mesh->Set (*(Mesh*)meshrec->hMesh);
		} else {                    // load from file
			if (!LoadMesh (meshrec->meshname, *mesh)) {
				delete mesh; mesh = 0;
			}
		}
	} else mesh = 0;
	return mesh;
}

void Vessel::SetMeshVisibilityMode (UINT meshidx, WORD mode)
{
	if (meshidx < nmesh) {
		meshlist[meshidx]->vismode = mode;
		if (mode & MESHVIS_EXTPASS) extpassmesh = true;
		BroadcastVisMsg (EVENT_VESSEL_MESHVISMODE, meshidx);
	}
}

int Vessel::MeshModified (MESHHANDLE hMesh, UINT grp, DWORD modflag)
{
	struct {
		MESHHANDLE hMesh;
		UINT grp;
		DWORD modflag;
	} moddata = { hMesh, grp, modflag };

	BroadcastVisMsg (EVENT_VESSEL_MODMESHGROUP, (DWORD_PTR)&grp); // notify visual
	return 0;
}

void Vessel::InitLanded (Planet *planet, double lng, double lat, double dir, const Matrix *hrot, double cgelev, bool asComponent)
{
	dCHECK(!g_bStateUpdate, "Vessel::InitLanded must not be called during state update") // not valid during update phase

	// (set down on open water: afloat, at the draft its weight sets)
	water.afloat = false;
	if (!hrot && !asComponent && !supervessel && !attach && planet && planet->GetSea() && planet->GetSea()->Water (lat, lng))
		if (InitAfloat (planet, lng, lat, dir)) return;

	Vector nml;
	int i;

	if (!hrot) {
		// Calculate compressed touchdown points at equilibrium
		double prad = planet->Size();
		double mg = Ggrav * planet->Mass() * mass / (prad*prad); // approximate vessel weight
		Vector tp_comp[3];
		for (i = 0; i < 3; i++)
			tp_comp[i] = touchdown_vtx[i].pos + touchdown_nm*(touchdown_vtx[i].compression*mg);

		// equilibrium touchdown plane normal
		nml = crossp (tp_comp[0]-(tp_comp[1]+tp_comp[2])*0.5, tp_comp[2]-tp_comp[1]).unit();

		// Distance of origin from compressed touchdown plane
		cgelev = dotp (nml, -tp_comp[0]);
	} else {
		double slng = sin(lng), clng = cos(lng);
		double slat = sin(lat), clat = cos(lat);
		Matrix L2H (-slng,0,clng, clat*clng,slat,clat*slng, -slat*clng,clat,-slat*slng);
		nml = tmul (*hrot, tmul (L2H, Vector(0,1,0)));
	}

	// the terrain's slope at the site (the vessel is set down along it)
	Vector tnml (0,1,0); // terrain normal (local horizon frame)
	if (!hrot && planet->ElevMgr()) {
		planet->ElevMgr()->Elevation (lat, lng, 0, nullptr, &tnml);
		if (tnml.y > 0.2) cgelev /= tnml.y; // (the height of the centre above the terrain, vertically)
		else tnml.Set (0,1,0);
	}

	proxybody = proxyplanet = planet;
	// [basebuilder] M7: set down on the level it is at (a deck made over a
	// landed ship is not its ground); no place yet (being made): the top one
	// (its height from its surface parameters when it has them: the states'
	// frames - planet->GPos () - can be a step apart, 90 m on Venus)
	// Set down at a base by a status: that base's level; elsewhere: the top one there
	double under = 1e30;
	// (a status keeps the base a ship last stood at: its level only at that base)
	auto atBase = [&](const Base *b) {
		if (!b || b->RefPlanet () != planet) return false;
		double blng, blat;
		b->EquPos (blng, blat);
		return planet->Size () * acos (std::clamp (sin (lat) * sin (blat) + cos (lat) * cos (blat) * cos (lng - blng), -1.0, 1.0)) < 5e3;
	};
	if (atBase (landAt))
		under = landAt->Floating () ? landAt->Elevation () : planet->GroundElevation (lng, lat);
	else if (sp.ref == planet) {
		double d = planet->Size () * acos (std::clamp (sin (lat) * sp.slat + cos (lat) * sp.clat * cos (lng - sp.lng), -1.0, 1.0));
		if (d < std::max (100.0, 10.0 * size)) under = sp.alt0;
	}
	sp.SetLanded (lng, lat, cgelev, dir, nml, planet, under);

	if (hrot) {
		land_rot.Set (*hrot);
	} else {
		double sdir = sin(dir), cdir = cos(dir);
		planet->EquatorialToLocal (sp.slng, sp.clng, sp.slat, sp.clat, sp.rad, sp.ploc);
		// rotation ship local -> planet local
		land_rot.Set ( sp.clng*sp.slat*sdir-sp.slng*cdir, sp.clng*sp.clat, -sp.clng*sp.slat*cdir-sp.slng*sdir,
			          -sp.clat*sdir,                      sp.slat,          sp.clat*cdir,
				       sp.slng*sp.slat*sdir+sp.clng*cdir, sp.clat*sp.slng, -sp.slng*sp.slat*cdir+sp.clng*sdir);

		// rotate ship to its proper touchdown tilt
		double tilt = acos (nml.y);
		if (tilt > 1e-8) {
			double phi = atan2 (nml.x, -nml.z);
			double sinp = sin(phi),   cosp = cos(phi);
			Matrix R (cosp, 0, sinp,   0, 1, 0,   -sinp, 0, cosp);
			double sina = sin(tilt), cosa = cos(tilt);
			R.premul (Matrix (1, 0, 0,   0, cosa, -sina,   0, sina, cosa));
			R.premul (Matrix (cosp, 0, -sinp,   0, 1, 0,   sinp, 0, cosp));
			land_rot.postmul (R);
		}

		// tilt with the terrain: the local vertical turned onto the terrain normal
		if (tnml.y < 1.0 - 1e-10) {
			Vector up (sp.clat*sp.clng, sp.slat, sp.clat*sp.slng);
			Vector nt (tmul (sp.L2H, tnml));
			Vector k (crossp (up, nt));
			double s = k.length(), c = dotp (up, nt), c1 = 1.0-c;
			k /= s;
			land_rot.premul (Matrix (
				c + c1*k.x*k.x,       -s*k.z + c1*k.x*k.y,  s*k.y + c1*k.x*k.z,
				s*k.z + c1*k.x*k.y,   c + c1*k.y*k.y,      -s*k.x + c1*k.y*k.z,
				-s*k.y + c1*k.x*k.z,  s*k.x + c1*k.y*k.z,   c + c1*k.z*k.z));
		}
	}

	if (supervessel && !asComponent) {
		// note: need to transform the parameters
		supervessel->InitLanded (planet, lng, lat, dir, &land_rot, cgelev);
	}

	double vground = Pi2 * sp.rad * sp.clat / planet->RotT();
	s0->vel.Set (-vground*sp.slng, 0.0, vground*sp.clng);
	s0->pos.Set (mul (planet->GRot(), sp.ploc) + planet->GPos());
	s0->vel.Set (mul (planet->GRot(), s0->vel) + planet->GVel());
	rvel_base.Set (s0->vel);
	rvel_add.Set (0,0,0);
	Amom.Set (0,0,0); // this is not quite true since the planet rotates ...
	s0->Q.Set (land_rot);
	s0->Q.premul (planet->GQ());
	s0->R.Set (s0->Q);
	if (s1) { // should we allow this?
		s1->Set(*s0);
	}

	//RPlace (s0->pos, s0->vel);
	// Needs thought! Calling RPlace causes problems with orientation of Atlantis on pad
	// Leaving it out causes problems elsewhere (?)
	cpos = s0->pos - cbody->GPos();
 	cvel = s0->vel - cbody->GVel();
	UpdateSurfParams();
	g_psys->ScanGFieldSources(&s0->pos, this, &gfielddata);

	fstatus = FLIGHTSTATUS_LANDED;
	sp.SetLanded (lng, lat, cgelev, dir, nml, planet, under);
	bGroundProximity = true;
	bSurfaceContact = true;
	bForceActive = false;
	el_valid = false;
	FRecorder_SaveEvent ("LANDED", proxybody->Name());
}

void Vessel::InitDocked (const Vessel *vessel, int port)
{
	if (!ndock) return; // problems!
	Vector as(dock[0]->dir);
	Vector bs(dock[0]->rot);
	Vector cs(crossp(as,bs));
	Vector at(vessel->dock[0]->dir);
	Vector bt(vessel->dock[0]->rot);
	Vector ct(crossp(at,bt));
	double den = cs.x * (as.y*bs.z - as.z*bs.y) +
		         cs.y * (as.z*bs.x - as.x*bs.z) +
				 cs.z * (as.x*bs.y - as.y*bs.x);
	land_rot.m11 = (ct.x * (as.y*bs.z - as.z*bs.y) +
		            bt.x * (as.z*cs.y - as.y*cs.z) +
					at.x * (bs.y*cs.z - bs.z*cs.y)) / den;
	land_rot.m12 = (ct.x * (as.z*bs.x - as.x*bs.z) +
					bt.x * (as.x*cs.z - as.z*cs.x) +
		            at.x * (bs.z*cs.x - bs.x*cs.z)) / den;
	land_rot.m13 = (ct.x * (as.x*bs.y - as.y*bs.x) +
		            bt.x * (as.y*cs.x - as.x*cs.y) +
					at.x * (bs.x*cs.y - bs.y*cs.x)) / den;
	land_rot.m21 = (ct.y * (as.y*bs.z - as.z*bs.y) +
		            bt.y * (as.z*cs.y - as.y*cs.z) +
					at.y * (bs.y*cs.z - bs.z*cs.y)) / den;
	land_rot.m22 = (ct.y * (as.z*bs.x - as.x*bs.z) +
		            bt.y * (as.x*cs.z - as.z*cs.x) +
					at.y * (bs.z*cs.x - bs.x*cs.z)) / den;
	land_rot.m23 = (ct.y * (as.x*bs.y - as.y*bs.x) +
		            bt.y * (as.y*cs.x - as.x*cs.y) +
					at.y * (bs.x*cs.y - bs.y*cs.x)) / den;
	land_rot.m31 = (ct.z * (as.y*bs.z - as.z*bs.y) +
		            bt.z * (as.z*cs.y - as.y*cs.z) +
					at.z * (bs.y*cs.z - bs.z*cs.y)) / den;
	land_rot.m32 = (ct.z * (as.z*bs.x - as.x*bs.z) +
		            bt.z * (as.x*cs.z - as.z*cs.x) +
					at.z * (bs.z*cs.x - bs.x*cs.z)) / den;
	land_rot.m33 = (ct.z * (as.x*bs.y - as.y*bs.x) +
		            bt.z * (as.y*cs.x - as.x*cs.y) +
					at.z * (bs.x*cs.y - bs.y*cs.x)) / den;
	// can land_rot be expressed directly in quaternion representation?

	Vector dockpos;
	vessel->LocalToGlobal (vessel->dock[0]->ref, dockpos);
	s0->Q.Set (land_rot);
	s0->Q.premul (vessel->GQ());
	s0->R.Set (s0->Q);
	RPlace (dockpos - mul (s0->R, dock[0]->ref), vessel->GVel());
	fstatus = FLIGHTSTATUS_FREEFLIGHT;
}

void Vessel::InitOrbiting (const Vector &relr, const Vector &relv, const Vector &rot, const Vector *_vrot)
{
	cpos = relr, cvel = relv;

	 // sanity check: position vector must have nonzero length
	if (!cpos.x && !cpos.y && !cpos.z) cpos.z = 1.0;

	// sanity check: make sure we are above ground
	double rad, elev = 0.0;
	ElevationManager *emgr = (cbody->Type() == OBJTP_PLANET ? ((Planet*)cbody)->ElevMgr() : 0);
	if (emgr) {
		double lng, lat, alt0;
		cbody->LocalToEquatorial (tmul(cbody->GRot(), cpos), lng, lat, rad);
		alt0 = rad-cbody->Size();
		int reslvl = (int)(32.0-log(max(alt0,100.0))*LOG2);
		elev = emgr->ElevationUnder (lat, lng, alt0, reslvl, &etile); // (NO_GROUND: none to lift it onto)
	} else {
		rad = cpos.length();
	}
	bool surface = cbody->Type() == OBJTP_PLANET ? ((Planet*)cbody)->HasGround() : cbody->Type() != OBJTP_BLACKHOLE; // (gas giants without decks, black holes: none)
	if (surface && rad < cbody->Size() + elev) {
		double scale = (cbody->Size() + elev) / rad;
		cpos *= scale;
	}

	// set rotation matrix from axis rotation vector
	s0->R.Set (rot);
	s0->Q.Set (s0->R);

	if (_vrot) s0->omega.Set (*_vrot);

	if (g_bStateUpdate && s1 != s0) {
		// during the state update (e.g. from a post-step callback): the state
		// is given at the start of the step (relative to the reference body's
		// current state), but the new state is that of the end of the step:
		// moved over the step (in the reference body's central field)
		double r = cpos.length(), h = td.SimDT;
		if (cbody->Type() == OBJTP_BLACKHOLE && r < ((BlackHole*)cbody)->StrongRange()) {
			((BlackHole*)cbody)->Drift (cpos, cvel, h, ProperAccel (*s0, td.SimT0)); // (in its spacetime, with the drive)
		} else {
			Vector a (cpos * (-Ggrav * cbody->Mass() / (r*r*r)));
			cpos += cvel*h + a*(0.5*h*h);
			cvel += a*h;
		}
		el->Calculate (cpos, cvel, td.SimT1);
		s1->R.Set (s0->R);
		s1->Q.Set (s0->Q);
		s1->omega.Set (s0->omega);
		RPlace (cpos + cbody->s1->pos, cvel + cbody->s1->vel);
	} else {
		el->Calculate (cpos, cvel, td.SimT0);
		RPlace (cpos + cbody->GPos(), cvel + cbody->GVel());
	}
}

void Vessel::BaseReplaced (const Base *old, Base *nw)
{
	if (old) { // (a base made: nothing pointed at it)
		if (proxybase == old) proxybase = nw;
		if (landtgt == old) landtgt = nw;
	}
	for (DWORD i = 0; i < nnav; i++) nav[i].dbidx = -1;
}

void Vessel::GroundEdited (const Planet *pl, double lng, double lat, double radius)
{
	if (fstatus != FLIGHTSTATUS_LANDED || proxyplanet != pl || attach || supervessel || water.afloat || standHold) return;
	double d = pl->Size () * acos (std::clamp (sin (lat) * sin (sp.lat) + cos (lat) * cos (sp.lat) * cos (sp.lng - lng), -1.0, 1.0));
	if (d > radius) return;
	InitLanded (proxyplanet, sp.lng, sp.lat, sp.dir);
}

void Vessel::BaseAdded (const Planet *pl)
{
	if (fstatus == FLIGHTSTATUS_FREEFLIGHT && proxyplanet == pl && !attach) UpdateProxies ();
}

void Vessel::SetProxyplanet (Planet *pp)
{
	VesselBase::SetProxyplanet (pp);
	landtgt = 0;
	for (DWORD i = 0; i < nnav; i++) nav[i].dbidx = -1;
}

void Vessel::UpdateMass ()
{
	pfmass = fmass, fmass = 0.0;
	for (DWORD i = 0; i < ntank; i++) fmass += tank[i]->mass;
	mass = StructMass() + fmass;

	// attached payloads (if included): their mass, and their inertia about
	// the vessel's origin (the vessel's centre of mass is not moved)
	payload_mass = 0.0;
	if (attached_mass) {
		double m = 0.0, I[3][3] = {{0,0,0},{0,0,0},{0,0,0}};
		Matrix E (1,0,0, 0,1,0, 0,0,1);
		for (DWORD j = 0; j < ncattach; j++)
			if (cattach[j]->mate) cattach[j]->mate->AccumulatePayload (cattach[j]->mate->attach_rpos, cattach[j]->mate->attach_rrot, m, I);
		Vector po (OwnPMI());
		if (m > 0.0) {
			double M = mass + m;
			pmi.Set ((mass*po.x + I[0][0]) / M, (mass*po.y + I[1][1]) / M, (mass*po.z + I[2][2]) / M);
			payload_mass = m;
			mass = M;
		} else {
			pmi.Set (po);
		}
	}
}

void Vessel::AccumulatePayload (const Vector &ofs, const Matrix &rot, double &m, double I[3][3]) const
{
	double mc = OwnMass();
	Vector p (OwnPMI());
	// (its own inertia, turned into the root's frame, and about the root's origin)
	double D[3] = { mc*p.x, mc*p.y, mc*p.z };
	const double R[3][3] = { {rot.m11, rot.m12, rot.m13}, {rot.m21, rot.m22, rot.m23}, {rot.m31, rot.m32, rot.m33} };
	const double d[3] = { ofs.x, ofs.y, ofs.z };
	double d2 = ofs.x*ofs.x + ofs.y*ofs.y + ofs.z*ofs.z;
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) {
			double v = 0.0;
			for (int k = 0; k < 3; k++) v += R[i][k] * D[k] * R[j][k];
			I[i][j] += v + mc * ((i == j ? d2 : 0.0) - d[i]*d[j]);
		}
	m += mc;
	for (DWORD j = 0; j < ncattach; j++) {
		const Vessel *c = cattach[j]->mate;
		if (!c) continue;
		Matrix r (rot);
		r.postmul (c->attach_rrot);
		c->AccumulatePayload (ofs + mul (rot, c->attach_rpos), r, m, I);
	}
}

void Vessel::IncludeAttachedMass (bool include)
{
	if (!pmi_own_set) pmi_own = pmi, pmi_own_set = true;
	attached_mass = include;
	if (!include) pmi = pmi_own;
	UpdateMass();
}

void Vessel::SetOwnPMI (const Vector &p)
{
	pmi_own = p, pmi_own_set = true;
	pmi = p;
	if (attached_mass) UpdateMass();
}

void Vessel::AddVelocity (const Vector &dv)
{
	if (supervessel || attach || fstatus != FLIGHTSTATUS_FREEFLIGHT) return; // (moved by its composite, parent, or at rest)
	if (g_bStateUpdate && s1 != s0) {
		rvel_base += dv;
		s1->vel = rvel_base + rvel_add;
	} else {
		s0->vel += dv;
		rvel_base += dv;
	}
}

bool Vessel::SetNavMode (int mode, bool fromstream)
{
	if (bFRplayback && !fromstream) return false;
	// ignore manual SetNavMode during playback

	DWORD bitflag = 1 << (mode-1);
	int i;
	switch (mode) {
	case 0: // clear all modes
		for (i = 0; i < NAVMODE_HOLDATT; i++)
			if (navmode & (1 << i)) ClrNavMode (i+1);
		return true;
	case NAVMODE_KILLROT:   // the "exclusive" nav-modes
		killrot_delay = 0;
	case NAVMODE_HLEVEL:
	case NAVMODE_PROGRADE:
	case NAVMODE_RETROGRADE:
	case NAVMODE_NORMAL:
	case NAVMODE_ANTINORMAL:
	case NAVMODE_HOLDATT:
		if (!(navmode & bitflag)) {
			navmode |= bitflag;
			FRecorder_SaveEventInt ("NAVMODE", mode);
			attHold.Set (mode == NAVMODE_HOLDATT);
			for (i = NAVMODE_KILLROT; i <= NAVMODE_HOLDATT; i++) {
				if (i == NAVMODE_HOLDALT) continue;
				if (mode == NAVMODE_KILLROT && i == NAVMODE_HLEVEL) continue;
				// "special rule": let killrot coexist with hlevel
				if (i != mode) ClrNavMode (i, false, fromstream);
			}
			ModuleSignalNavmode (mode, true);
			return true;
		}
		break;
	case NAVMODE_HOLDALT:
		SetHoverHoldAltitude (sp.alt0, false);
		return true;
	}
	return false;
}

bool Vessel::ClrNavMode (int mode, bool record, bool fromstream)
{
	if (bFRplayback && !fromstream) return false;
	// ignore manual ClrNavMode during playback

	DWORD bitflag = 1 << (mode-1);
	if (navmode & bitflag) {
		navmode ^= bitflag;
		if (record) FRecorder_SaveEventInt ("NAVMODECLR", mode);
		ModuleSignalNavmode (mode, false);
		return true;
	}
	return false;
}

bool Vessel::TglNavMode (int mode)
{
	if (NavModeActive (mode)) return ClrNavMode (mode);
	else                      return SetNavMode (mode);
}

bool Vessel::NavModeActive (int mode)
{
	DWORD bitflag = 1 << (mode-1);
	return (navmode & bitflag) != 0;
}

void Vessel::SetHoverHoldAltitude (double alt, bool terrainalt)
{
	DWORD bitflag = 1 << (NAVMODE_HOLDALT-1);
	if (!(navmode & bitflag)) {
		navmode |= bitflag;
		ModuleSignalNavmode (NAVMODE_HOLDALT, true);
	}
	hoverhold.alt = hoverhold.palt = alt;
	hoverhold.terrain = terrainalt;
	hoverhold.valt = sp.vspd; // 0.0;
	hoverhold.T = td.SimT1; // td.SimT0 + holdaltDT;
	FRecorder_SaveEventInt ("NAVMODE", NAVMODE_HOLDALT);
}

#ifdef UNDEF
double Vessel::GetSpec (VesselSpec which)
{
	switch (which) {
	case SPEC_THRUSTMAIN: return max_main_thrust;
	case SPEC_TRUSTRETRO: return max_retro_thrust;
	case SPEC_THRUSTHOVER: return max_hover_thrust;
	default: return 0.0; // just in case
	}
}
#endif

int Vessel::ConsumeDirectKey (char *buffer)
{
	if (destroyed) return 0; // (nothing left to control)
	if (modIntf.v->Version() >= 1) {
		return ((VESSEL2*)modIntf.v)->clbkConsumeDirectKey (buffer);
	} else {
		return 0;
	}
}

int Vessel::ConsumeBufferedKey (DWORD key, bool down, char *kstate)
{
	// (only the module: what the keys do otherwise is in ControlsHost.cpp)
	if (destroyed) return 0;
	return modIntf.v->Version() >= 1 ? ((VESSEL2*)modIntf.v)->clbkConsumeBufferedKey (key, down, kstate) : 0;
}

bool Vessel::ModuleEvent (const char *type, const char *event)
{
	return modIntf.v->Version() >= 1 && ((VESSEL2*)modIntf.v)->clbkPlaybackEvent (td.SimT1, td.SimT1, type, event);
}

// =======================================================================
// If vessel is part of a superstructure: set 'cg' to coordinates of
// superstructure CG in vessel coordinates and return true.
// Otherwise: set 'cg' to (0,0,0) and return false

bool Vessel::GetSuperStructCG (Vector &cg) const
{
	if (!supervessel) {
		cg.Set(0,0,0);
		return false;
	} else {
		supervessel->GetCG (this, cg);
		return true;
	}
}

// =======================================================================

double Vessel::MaxAngularMoment (int axis) const
{
	dCHECK(axis >= 0 && axis < 6, "Invalid axis index.")

	if (stack_rt && stack_rt->Forwarding()) return stack_rt->AngularMoment (axis); // [stacks] the ignited stages' authority too
	if (!supervessel) return max_angular_moment[axis];
	Vector vcg;
	VECTOR3 M = {0,0,0};
	supervessel->GetCG (this, vcg);
	const ThrustGroupSpec *tgs = &m_thrusterGroupDef[THGROUP_ATT_PITCHUP+axis];
	for (auto it = tgs->ts.begin(); it != tgs->ts.end(); it++)
		M += crossp ((*it)->dir * (*it)->maxth0, (*it)->ref-MakeVECTOR3(vcg));
	return length (M);
}

// =======================================================================

// should be moved to RigidBody
bool Vessel::SetGravityGradientDamping (double damp)
{
	if (bDistmass) {
		tidaldamp = damp;
		return true;
	} else return false;
}

// should be moved to RigidBody
double Vessel::GetGravityGradientDamping () const
{
	return (bDistmass ? tidaldamp : 0.0);
}

// =======================================================================
// calculate body forces and moments (Flin and Amom) except gravitational
// force and surface impact force (which is done separately by integration along the trajectory)

void Vessel::UpdateBodyForces ()
{
	Lift = Drag = SideForce = 0.0;

	// (damage model: the forces on each part in the step, for the loads of
	// the joints)
	loads_on = !destroyed && !supervessel && !attach && fstatus == FLIGHTSTATUS_FREEFLIGHT && structure::DamageEnabled();
	step_groundspd = sp.groundspd; // [impl13] (before the step: what an impact in it is named by)
	if (reldrive.on && reldrive.accel != 0.0) bForceActive = true; // (the ideal drive: a landed vessel takes off)
	if (loads_on) {
		size_t np = Structure().Parts().size();
		part_F.assign (np, Vector (0,0,0));
		part_Fc.assign (np, Vector (0,0,0));
		part_Frec.Set (0,0,0), part_Mrec.Set (0,0,0);
		contact_tau.Set (0,0,0);
		part_tc.assign (np, Vector (0,0,0));
		contact_sr = 1.0;
		for (DWORD j = 0; j < ncattach; j++) if (cattach[j]->mate) cattach[j]->mate->attach_Fc.Set (0,0,0), cattach[j]->mate->attach_tc.Set (0,0,0);
		part_vx.assign (np, Vector (0,0,0));
		part_jx.assign (np, 0.0);
		part_hit.assign (np, 0.0);
		part_hitpos.assign (np, Vector (0,0,0));
		vel_pre = s0->vel;
	}

	if (m_thruster.size()) UpdateThrustForces ();
	if (CtrlSurfSyncMode) ApplyControlSurfaceLevels ();
	if (nosewheelkey != nosewheeldir) { // (full over in half a second; let go, or another ship flown: straight again)
		const double d = 2.0*td.SimDT;
		nosewheeldir = max (nosewheeldir-d, min (nosewheeldir+d, nosewheelkey));
	}
	nosewheelkey = 0.0;
	if (fstatus != FLIGHTSTATUS_LANDED) {
		if (sp.is_in_atm) UpdateAerodynamicForces ();
		if (rpressure) UpdateRadiationForces ();
	}
	if (loads_on) {
		// the other forces (aerodynamic, the module's own) shared by the parts
		// by their area projected along each axis (structure::Model::AirLoads)
		// - and their moment with it, so that a wing which damps or drives a roll
		// carries that itself (its joint would be charged with swinging it)
		structure_.AirLoads (Flin_add - part_Frec, Amom_add - part_Mrec, part_lost, part_F);
	}
	// (parts lost: the moments about the centre of gravity of what is left)
	if (dmg.cg.x || dmg.cg.y || dmg.cg.z) Amom_add -= crossp (Flin_add, dmg.cg);
	bForceActive |= (Flin_add.x || Flin_add.y || Flin_add.z || Amom_add.x || Amom_add.y || Amom_add.z);
}

// =======================================================================
// Attitude hold (controls::AttitudeHold)

void Vessel::HoldAttitude (const Vector &fullpmi)
{
	const double M = supervessel ? supervessel->Mass () : mass;
	auto accel = [&](int a, double I) { return I > 0 && M > 0 ? std::min (MaxAngularMoment (a), MaxAngularMoment (a+1)) / (I * M) : 0.0; };
	controls::Vec pilot;
	if (this == g_focusobj && (attmode == 1 || (attmode && g_pOrbiter->TurnAndMove ()))) {
		auto lvl = [](THGROUP_TYPE plus, THGROUP_TYPE minus) { return g_pOrbiter->ManCtrlLevel (plus, MANCTRL_ANYDEVICE) - g_pOrbiter->ManCtrlLevel (minus, MANCTRL_ANYDEVICE); };
		pilot = { lvl (THGROUP_ATT_PITCHUP, THGROUP_ATT_PITCHDOWN), lvl (THGROUP_ATT_YAWLEFT, THGROUP_ATT_YAWRIGHT), lvl (THGROUP_ATT_BANKRIGHT, THGROUP_ATT_BANKLEFT) };
	}
	const Matrix &R = s0->R;
	const controls::Mat rot = {{{R.m11,R.m12,R.m13},{R.m21,R.m22,R.m23},{R.m31,R.m32,R.m33}}};
	const controls::Vec l = attHold.Step (rot, { s0->omega.x, s0->omega.y, s0->omega.z }, { accel (0, fullpmi.x), accel (2, fullpmi.y), accel (4, fullpmi.z) }, pilot, td.SimDT);
	auto fire = [&](double level, double own, THGROUP_TYPE plus, THGROUP_TYPE minus) { // (the pilot's levels are applied already)
		if (level && !own) IncThrusterGroupOverride (level > 0 ? plus : minus, std::fabs (level));
	};
	fire (l.x, pilot.x, THGROUP_ATT_PITCHUP, THGROUP_ATT_PITCHDOWN);
	fire (l.y, pilot.y, THGROUP_ATT_YAWLEFT, THGROUP_ATT_YAWRIGHT);
	fire (l.z, pilot.z, THGROUP_ATT_BANKRIGHT, THGROUP_ATT_BANKLEFT);
}

// =======================================================================
// Update thrust levels and resulting body forces

void Vessel::UpdateThrustForces ()
{
	UINT j;
	Vector F;

	// Navigation computer sequences
	if (navmode) {

		int navmode_core = (modIntf.v->Version() >= 3 ? ((VESSEL4*)modIntf.v)->clbkNavProcess(navmode) : navmode);
		// allow module to process the navigation modes itself
			
		Vector fpmi, *fullpmi;
		if (supervessel) {
			fullpmi = &fpmi;
			supervessel->GetPMI (this, fpmi);
		} else {
			fullpmi = &pmi;
		}
		//const Vector *fullpmi = (supervessel ? supervessel->GetPMI() : &pmi);
		double mam[6];
		for (int i = 0; i < 6; i++) mam[i] = MaxAngularMoment(i) * 10.0;

		// "kill rotation" navcomp mode
		if (navmode_core & NAVBIT_KILLROT) {

			double arot_tot, level;
			bool finished = true;
			// rotation around x-axis
			arot_tot = (-s0->omega.x*fullpmi->x*td.iSimDT + (fullpmi->z-fullpmi->y)*s0->omega.y*s0->omega.z)*mass;
			if (arot_tot <= 0.0) {
				if ((level = arot_tot/mam[1]) < -1.0) level = -1.0, finished = false;
				IncThrusterGroupOverride (THGROUP_ATT_PITCHDOWN, -level);
			} else {
				if ((level = arot_tot/mam[0]) >  1.0) level =  1.0, finished = false;
				IncThrusterGroupOverride (THGROUP_ATT_PITCHUP, level);
			}

			// rotation around y-axis
			arot_tot = (-s0->omega.y*fullpmi->y*td.iSimDT + (fullpmi->x-fullpmi->z)*s0->omega.z*s0->omega.x)*mass;
			if (arot_tot <= 0.0) {
				if ((level = arot_tot/mam[3]) < -1.0) level = -1.0, finished = false;
				IncThrusterGroupOverride (THGROUP_ATT_YAWRIGHT, -level);
			} else {
				if ((level = arot_tot/mam[2]) >  1.0) level =  1.0, finished = false;
				IncThrusterGroupOverride (THGROUP_ATT_YAWLEFT, level);
			}

			// rotation around z-axis
			arot_tot = (-s0->omega.z*fullpmi->z*td.iSimDT + (fullpmi->y-fullpmi->x)*s0->omega.x*s0->omega.y)*mass;
			if (arot_tot <= 0.0) {
				if ((level = arot_tot/mam[5]) < -1.0) level = -1.0, finished = false;
				IncThrusterGroupOverride (THGROUP_ATT_BANKLEFT, -level);
			} else {
				if ((level = arot_tot/mam[4]) >  1.0) level =  1.0, finished = false;
				IncThrusterGroupOverride (THGROUP_ATT_BANKRIGHT, level);
			}

			//if (finished && ++killrot_delay > 8) // add a delay to improve performance at high time acceleration
			// (done when still about the axes it can turn: a vessel without a
			// moment about an axis - a gimballed engine's roll - cannot stop
			// a drift about it, and the mode would never end)
			Vector w (s0->omega);
			if (mam[0] <= 0.0 && mam[1] <= 0.0) w.x = 0.0;
			if (mam[2] <= 0.0 && mam[3] <= 0.0) w.y = 0.0;
			if (mam[4] <= 0.0 && mam[5] <= 0.0) w.z = 0.0;
			if (w.length() < 1e-5)
				ClrNavMode (NAVMODE_KILLROT);

			//sprintf (DBG_MSG, "vrot: x=%e, y=%e, z=%e", vrot.x, vrot.y, vrot.z);
		}

		// "hold attitude": the pilot's keys go first, then it keeps what they left
		if (navmode & NAVBIT_HOLDATT) HoldAttitude (*fullpmi);

		// "level horizon" navcomp mode
		if (navmode_core & NAVBIT_HLEVEL) {
			double r, v0, v1, amax, dth;

			// neutralise pitch
			r    = sp.pitch;
			amax = max_angular_moment[r >= 0.0 ? 1:0]/(pmi.x*mass); // max angular acceleration
			v0   = s0->omega.x;             // current velocity
			if (r >= 0.0) v1 = -sqrt ( 0.04*r*amax);
			else          v1 =  sqrt (-0.04*r*amax);
			dth  = (v1-v0)*td.iSimDT/amax * 0.2;
			if (dth >= 0.0) IncThrusterGroupOverride (THGROUP_ATT_PITCHUP,   min ( dth, 0.8));
			else            IncThrusterGroupOverride (THGROUP_ATT_PITCHDOWN, min (-dth, 0.8));

			// neutralise bank
			r = sp.bank;
			amax = max_angular_moment[r >= 0.0 ? 5:4]/(pmi.z*mass); // max angular acceleration
			v0 = s0->omega.z;
			if (r >= 0.0) v1 =  sqrt ( 0.04*r*amax);
			else          v1 = -sqrt (-0.04*r*amax);
			dth  = (v1-v0)*td.iSimDT/amax * 0.2;
			if (dth >= 0.0) IncThrusterGroupOverride (THGROUP_ATT_BANKRIGHT, min ( dth, 0.8));
			else            IncThrusterGroupOverride (THGROUP_ATT_BANKLEFT,  min (-dth, 0.8));
		}

		// "turn prograde/retrograde/normal/antinormal" navcomp mode
		if (navmode_core & (NAVBIT_PROGRADE|NAVBIT_RETROGRADE|NAVBIT_NORMAL|NAVBIT_ANTINORMAL)) {
			double v1, dth;
			Vector tgtdir;
			if (navmode_core & (NAVBIT_PROGRADE|NAVBIT_RETROGRADE)) {
				tgtdir.Set (tmul (GRot(), GVel() - cbody->GVel()));  // prograde direction in ship coordinates
				if (navmode_core & NAVBIT_RETROGRADE) tgtdir = -tgtdir;
			} else {
				tgtdir.Set (tmul (GRot(), crossp (GVel()-cbody->GVel(), GPos()-cbody->GPos()))); // remember left-handed system
				if (navmode_core & NAVBIT_ANTINORMAL) tgtdir = -tgtdir;
			}
			tgtdir.unify();

			const double dvmax = 5.0*RAD; // max change in angular velocity [rad/s]
			const double alpha0 = 20.0*RAD; // angular distance from target at which thrust is being reduced
			const double f0 = dvmax/alpha0;
			// [impl13] the turn rate asked for is no more than the thrusters can stop in the angle
			// left (a quarter of their 40 % at most, as below: a margin; a slower turn is a cheaper one): a long, heavy ship with weak
			// attitude thrusters was asked for 5 deg/s, overshot by tens of degrees each way and
			// swung +-60 deg for minutes, its RCS propellant spent (the acceptance playtest's rocket:
			// 380 kg in 3 minutes). The ship's whole inertia (its stack's, docked)
			double M = supervessel ? supervessel->Mass () : mass;
			auto cap = [&](double v, double angle, double I, double mom0, double mom1) {
				double m = std::min (mom0, mom1);
				if (m <= 0.0 || I <= 0.0) return v;
				double amax = 0.4 * m / (I * M);                     // [rad/s^2] at the 40 % used
				double vb = std::sqrt (0.5 * amax * std::fabs (angle)); // (stopped in the angle with a quarter of it)
				return std::copysign (std::min (std::fabs (v), vb), v);
			};
			// (small corrections are not fired: a still ship holding within a fraction of a
			// degree would buzz its jets every step)
			auto fire = [&](double dth, THGROUP_TYPE up, THGROUP_TYPE down) {
				if (std::fabs (dth) < 0.01) return;
				if (dth >= 0.0) SetThrusterGroupOverride (up, std::min (dth, 0.4));
				else SetThrusterGroupOverride (down, std::min (-dth, 0.4));
			};

			double ang = asin(tgtdir.y);
			v1 = cap (f0 * ang, ang, fullpmi->x, max_angular_moment[0], max_angular_moment[1]);
			if (v1 >= 0.0) dth = (min(v1, dvmax)-s0->omega.x)/max_angular_moment[1];
			else           dth = (max(v1,-dvmax)-s0->omega.x)/max_angular_moment[0];
			fire (dth * td.iSimDT*fullpmi->x*M, THGROUP_ATT_PITCHUP, THGROUP_ATT_PITCHDOWN);

			ang = -atan2 (tgtdir.x, tgtdir.z);
			v1 = cap (f0 * ang, ang, fullpmi->y, max_angular_moment[2], max_angular_moment[3]);
			if (v1 >= 0.0) dth = (min (v1, dvmax)-s0->omega.y)/max_angular_moment[3];
			else           dth = (max (v1,-dvmax)-s0->omega.y)/max_angular_moment[2];
			fire (dth * td.iSimDT*fullpmi->y*M, THGROUP_ATT_YAWLEFT, THGROUP_ATT_YAWRIGHT);

			tgtdir.Set (tmul (GRot(), GPos()- cbody->GPos()));
			tgtdir.unify();
			ang = asin(tgtdir.y) * ((navmode_core & (NAVBIT_PROGRADE|NAVBIT_NORMAL)) ? -1.0 : 1.0);
			v1 = cap (f0 * ang, ang, fullpmi->z, max_angular_moment[4], max_angular_moment[5]);
			if (v1 >= 0.0) dth = (min (v1, dvmax)-s0->omega.z)/max_angular_moment[5];
			else           dth = (max (v1,-dvmax)-s0->omega.z)/max_angular_moment[4];
			fire (dth * td.iSimDT*fullpmi->z*M, THGROUP_ATT_BANKRIGHT, THGROUP_ATT_BANKLEFT);
		}

		// "hold altitude" navcomp mode
		if ((navmode_core & NAVBIT_HOLDALT) && (td.SimT1 > hoverhold.T)) {
			HoverHoldAltitude();
		}

	} // end navmode

	// burn autopilot for manoeuvre nodes
	if (!mnodes.empty()) UpdateBurn ();

	// the trip autopilot of the ideal drive (relativistic travel)
	if (reltrip) reltrip->Update ();

	double th;
	TankSpec *ts;

	// record previous fuel mass
	for (j = 0; j < ntank; j++) tank[j]->pmass = tank[j]->mass;

	// (fx lane) gimballed thrusters turn to the attitude commands
	if (m_fx) m_fx->StepGimbals (this, td.SimDT);

	// update thruster-induced forces
	m_bThrustEngaged = false;
	Thrust.Set (0,0,0);
	for (auto it = m_thruster.begin(); it != m_thruster.end(); it++) {
		ThrustSpec* thruster = *it;
		if (!part_lost.empty() && ElementLost (thruster, MakeVector (thruster->ref))) { // (broken off)
			thruster->level = thruster->level_permanent = thruster->level_override = 0.0;
			continue;
		}
		if (thruster->level = max (0.0, min (1.0, thruster->level_permanent + thruster->level_override))) {
			if ((ts = thruster->tank) && ts->mass) {     // fuel available?
				// (an engine more than a metre under water: drowned, no thrust)
				if (water.near && WaterDepth (MakeVector (thruster->ref)) > 1.0) { thruster->level_override = 0.0; continue; }
				th = thruster->maxth0 * thruster->level; // vacuum thrust
				if (burnfuel) {                          // consume fuel
					ts->mass -= th/(ts->efficiency * thruster->isp0) * td.SimDT;
					if (ts->mass < 0.0) ts->mass = 0.0;
				}
				th *= ThrusterAtmScale (thruster, sp.atmp);  // atmospheric thrust scaling
				F = MakeVector(thruster->dir * th);
				Thrust += F;
				Amom_add += crossp (F, MakeVector(thruster->ref));
				if (loads_on) RecordForce (F, thruster, MakeVector (thruster->ref));
				m_bThrustEngaged = true;
			} else thruster->level = thruster->level_permanent = 0.0; // no fuel
		}
		thruster->level_override = 0.0; // reset temporary thruster level
		//thruster->level = thruster->level_permanent;
	}
	if (m_bThrustEngaged) Flin_add += Thrust;
}

// =======================================================================
// "Hover hold altitude" program

void Vessel::HoverHoldAltitude ()
{
	const double vh_max = 2e1;  // max vertical velocity

	double dt = td.SimT1 - hoverhold.T;
	if (!dt) return;
	hoverhold.T = td.SimT1;

	double alt = (hoverhold.terrain ? sp.alt : sp.alt0);
	double dh = alt - hoverhold.alt;
	double sgn = (dh >= 0.0 ? 1.0 : -1.0);
	double vh = sp.vspd;
	double ah = (vh-hoverhold.valt)/dt;
	hoverhold.valt = vh;

	double vh_tgt = -dh*0.1;
	if (fabs (vh_tgt) > vh_max) vh_tgt = -vh_max*sgn;
	double dvh = vh_tgt-vh;
	double a_tgt = dvh;     // this is the acceleration we need to reach target velocity in 1s
	double da = a_tgt - ah; // this is the required change in acceleration
	double a_max = GetThrusterGroupMaxth (THGROUP_HOVER)/mass;
	double dlvl = da/a_max;
	double dlvl_max = dt;
	if (fabs(dlvl) > dlvl_max)
		dlvl = (dlvl > 0.0 ? dlvl_max : -dlvl_max);

	IncThrusterGroupLevel (THGROUP_HOVER, dlvl);
}

// =======================================================================
// Update perturbation forces due to radiation pressure

void Vessel::UpdateRadiationForces ()
{
	double illum = IlluminationFactor();
	if (!illum) return; // we are in shadow

	Vector mflux = GetMomentumFlux() * illum;
	Vector F, r;

	if (modIntf.v->Version() >= 2) {
		// retrieve customised force calculation
		VECTOR3 Mflux, p, pos;
		Mflux.x = mflux.x, Mflux.y = mflux.y, Mflux.z = mflux.z;
		((VESSEL3*)modIntf.v)->clbkGetRadiationForce (Mflux, p, pos);
		F.x = p.x, F.y = p.y, F.z = p.z;
		r.x = pos.x, r.y = pos.y, r.z = pos.z;
	} else {
		// simplistic implementation
		double cs = size*size;
		double albedo = 1.5;
		F = mflux * (cs*albedo);
	}
	Flin_add += F;
	if (r.x || r.y || r.z)
		Amom_add += crossp (F, r);
}

// =======================================================================
// This function encodes the atmospheric flight model
// NEEDS EXTENSIVE OVERHAUL!

// [impl18] The drag elements' drag no more than the air can do in a step: at most half the
// airspeed taken away (a canopy's drag reverses the flow within one long step at a high time
// acceleration - the explicit step then swings the speed up, and the chute broke off "under 43 g"
// at 100x). 1: as it is
double Vessel::DragElementBound () const
{
	double h = td.SimDT;
	if (h <= 0.0 || sp.airspd < 1e-6 || mass <= 0.0) return 1.0;
	double D = 0.0;
	for (DWORD i = 0; i < ndragel; i++) {
		double lvl = *dragel[i]->drag;
		if (lvl && !part_lost.empty() && ElementLost (dragel[i], dragel[i]->ref)) lvl = 0.0;
		D += lvl*dragel[i]->factor*sp.dynp*AirShare (dragel[i]->ref);
	}
	double Dmax = 0.5 * mass * sp.airspd / h;
	return D > Dmax ? Dmax / D : 1.0;
}

void Vessel::UpdateAerodynamicForces ()
{
	if (!nairfoil) {
		// use old atmospheric flight model;
		UpdateAerodynamicForces_OLD ();
		// [m2a] user-defined drag elements act without airfoils too (a definition's parachute and its
		// parts' own drag: a capsule or a rocket of kit parts has no airfoil)
		if (ndragel && sp.airspd > 1e-8) {
			Vector ddir (-sp.airvel_ship.unit());
			double bound = DragElementBound (); // [impl18]
			for (DWORD i = 0; i < ndragel; i++) {
				double lvl = *dragel[i]->drag;
				if (lvl && !part_lost.empty() && ElementLost (dragel[i], dragel[i]->ref)) lvl = 0.0; // (broken off)
				if (!lvl) continue;
				double drag = bound*lvl*dragel[i]->factor*sp.dynp*AirShare (dragel[i]->ref);
				AddForce (ddir*drag, dragel[i]->ref);
				if (loads_on) RecordForce (ddir*drag, dragel[i], dragel[i]->ref);
				Drag += drag;
			}
		}
		return;
	}

	DWORD i;

	if (!sp.airvel_ship.z) return;
	// in the pathological case where there is no longitudinal airflow we stop

	double aoa  = atan2 (-sp.airvel_ship.y,sp.airvel_ship.z); // angle of attack
	double beta = atan2 (-sp.airvel_ship.x,sp.airvel_ship.z); // lateral angle of attack (slip)
	double gamma = (!sp.airvel_ship.y) ? atan2(-sp.airvel_ship.x, -sp.airvel_ship.y) : 0;

	const double mu = 1.7894e-5; // viscosity coefficient dummy - MAKE VARIABLE!
	double Re0 = sp.atmrho * sp.airspd / mu; // template for Reynolds coefficient (to be multiplied by chord length)

	// (parts lost: smaller cross sections and wings)
	const Vector cs (this->cs.x*dmg.cs.x, this->cs.y*dmg.cs.y, this->cs.z*dmg.cs.z);

	// damping of angular velocity
	double dynpm = 0.5*sp.atmrho * (sp.airspd+30)*(sp.airspd+30); // modified dynamic pressure
	double fac = dynpm * cs.y;
#define OLD_AERODAMPING
#ifdef OLD_AERODAMPING
	if (s0->omega.x) Amom_add.x -= min (fac*rdrag.x, pmi.x*mass*td.iSimDT) * s0->omega.x;
	if (s0->omega.y) Amom_add.y -= min (fac*rdrag.y, pmi.y*mass*td.iSimDT) * s0->omega.y;
	if (s0->omega.z) Amom_add.z -= min (fac*rdrag.z, pmi.z*mass*td.iSimDT) * s0->omega.z;
#else
	if (vrot.x || vrot.y || vrot.z) {
		double adrag, maxdrag;
		adrag   = fac*rdrag.x*vrot.x;
		maxdrag = (vrot.x*pmi.x*iSimDT - (pmi.y-pmi.z)*vrot.y*vrot.z)*mass;
		Amom_add.x -= (fabs(adrag) < fabs(maxdrag) ? adrag:maxdrag);
		adrag   = fac*rdrag.y*vrot.y;
		maxdrag = (vrot.y*pmi.y*iSimDT - (pmi.z-pmi.x)*vrot.z*vrot.x)*mass;
		Amom_add.y -= (fabs(adrag) < fabs(maxdrag) ? adrag:maxdrag);
		adrag   = fac*rdrag.z*vrot.z;
		maxdrag = (vrot.z*pmi.z*iSimDT - (pmi.x-pmi.y)*vrot.x*vrot.y)*mass;
		Amom_add.z -= (fabs(adrag) < fabs(maxdrag) ? adrag:maxdrag);
	}

#endif

	Vector ddir (-sp.airvel_ship.unit());           // freestream airflow direction (= drag direction)
	Vector ldir (0, sp.airvel_ship.z, -sp.airvel_ship.y);  ldir.unify(); // lift direction (vertical on drag and transversal ship axis)
	Vector sdir (sp.airvel_ship.z, 0, -sp.airvel_ship.x);  sdir.unify(); // sidelift direction (vertical on drag and vertical ship axis)
	double lift, drag, side, S;
	double CL, CD;   // lift, drag coeffs (used by AirfoilCoeffFunc and AirfoilCoeffFuncEx)
	double CA, CN, CY; //force coefficients along Orbiter Z, Y, X axes (AirfoilCoeffFuncEx2)
	double Cl, Cm, Cn; //moment coefficients about Orbiter Z, X, Y axes (AirfoilCoeffFuncEx2 uses Cl and Cn)

	// airfoil lift+drag components
	for (i = 0; i < nairfoil; i++) {
		AirfoilSpec *af = airfoil[i];
		double qa = sp.dynp * AirShare (af->ref); // (none under water)
		if (af->align == LIFT_VERTICAL) {
			if (af->version == 0)
				af->cf (aoa, sp.atmM, Re0*af->c, &CL, &Cm, &CD);
			else
				((AirfoilCoeffFuncEx)af->cf)((VESSEL*)modIntf.v, aoa, sp.atmM, Re0*af->c, af->context, &CL, &Cm, &CD);
			if (af->S) S = af->S * dmg.liftV;
			else       S = fabs(ddir.z)*cs.z + fabs(ddir.y)*cs.y; // use projected vessel CS as reference area
			AddForce (ldir*(lift=(CL*qa*S)) + ddir*(drag=(CD*qa*S)), af->ref + dmg.refV);
			if (Cm) Amom_add.x += Cm*qa*af->S*dmg.liftV*af->c;
			Lift += lift, Drag += drag;
		} else if (af->align == LIFT_HORIZONTAL) { // horizontal lift component
			if (af->version == 0)
				af->cf (beta, sp.atmM, Re0*af->c, &CL, &Cm, &CD);
			else
				((AirfoilCoeffFuncEx)af->cf)((VESSEL*)modIntf.v, beta, sp.atmM, Re0*af->c, af->context, &CL, &Cm, &CD);
			if (af->S) S = af->S * dmg.liftH;
			else       S = fabs(ddir.z)*cs.z + fabs(ddir.x)*cs.z; // use projected vessel CS as reference area
			AddForce (sdir*(side = (CL*qa*S)) + ddir*(drag=(CD*qa*S)), af->ref + dmg.refH);
			if (Cm) Amom_add.y += Cm*qa*af->S*dmg.liftH*af->c;
			Drag += drag;
			SideForce += side;
		} else if (af->align == FORCE_AND_MOMENT) {
			((AirfoilCoeffFuncEx2)af->cf)((VESSEL*)modIntf.v, -_V(sp.airvel_ship.unit().x, sp.airvel_ship.unit().y, sp.airvel_ship.unit().z), aoa, beta, gamma, sp.atmM, Re0 * af->c, af->context, &CA, &CN, &CY, &Cl, &Cm, &Cn);
			if (af->S) S = af->S * dmg.liftV;
			else       S = fabs(ddir.z) * cs.z + fabs(ddir.x) * cs.z; // use projected vessel CS as reference area

			Vector AeroForce((CY * S) * qa, (CN * S) * qa, -(CA * S) * qa);

			AddForce(AeroForce, af->ref + dmg.refV);
			Lift = dotp(AeroForce, ldir);
			Drag = dotp(AeroForce, ddir);
			SideForce = dotp(AeroForce, sdir);
			
			Amom_add.x += Cm * qa * af->S * dmg.liftV * af->c;
			Amom_add.y -= Cn * qa * af->S * dmg.liftV * af->c;
			Amom_add.z -= Cl * qa * af->S * dmg.liftV * af->c;

		}
	}

	// airfoil control surfaces
	for (i = 0; i < nctrlsurf; i++) {
		double lvl = ctrlsurf_level[ctrlsurf[i]->ctrl].curr;
		if (lvl && !part_lost.empty() && ElementLost (ctrlsurf[i], ctrlsurf[i]->ref)) lvl = 0.0; // (broken off)
		if (lvl) {
			double fac = ctrlsurf[i]->area * sp.dynp * AirShare (ctrlsurf[i]->ref);
			double cdrag = fabs (lvl) * fac;
			double clift = -lvl * fac * ctrlsurf[i]->dCl;
			// for now, we assume a fixed set of control axes. Should be freely definable
			Vector Fc;
			switch (ctrlsurf[i]->axis) {
			case AIRCTRL_AXIS_XPOS: // horizontal control axis (+X), e.g. elevator, right aileron
				Fc = ldir*clift + ddir*cdrag;
				break;
			case AIRCTRL_AXIS_XNEG: // horizontal control axis (-X), e.g. canards, left aileron
				Fc = ldir*(-clift) + ddir*cdrag;
				break;
			case AIRCTRL_AXIS_YPOS: // vertical control axis (+Y), e.g. rudder
				Fc = sdir*clift + ddir*cdrag;
				break;
			case AIRCTRL_AXIS_YNEG: // vertical control axis (-Y)
				Fc = sdir*(-clift) + ddir*cdrag;
				break;
			}
			AddForce (Fc, ctrlsurf[i]->ref);
			if (loads_on) RecordForce (Fc, ctrlsurf[i], ctrlsurf[i]->ref);
		}
	}

	// user-defined drag elements
	double bound = ndragel ? DragElementBound () : 1.0; // [impl18]
	for (i = 0; i < ndragel; i++) {
		double lvl = *dragel[i]->drag;
		if (lvl && !part_lost.empty() && ElementLost (dragel[i], dragel[i]->ref)) lvl = 0.0; // (broken off)
		if (lvl) {
			CD = bound*lvl*dragel[i]->factor;
			drag = CD*sp.dynp*AirShare (dragel[i]->ref);
			AddForce (ddir*drag, dragel[i]->ref);
			if (loads_on) RecordForce (ddir*drag, dragel[i], dragel[i]->ref);
			Drag += drag;
		}
	}
}

// =======================================================================
// Old-style atmospheric flight model - OBSOLETE !!!

void Vessel::UpdateAerodynamicForces_OLD ()
{
	if (!bCWexplicit) return; // no explicit drag definition = no legacy drag (issue #573)

	const double eps = 1e-8;

	if (sp.airspd < eps) return; // nothing to do

	double aoa  = atan2 (-sp.airvel_ship.y,sp.airvel_ship.z); // angle of attack
	double beta = atan2 ( sp.airvel_ship.x,sp.airvel_ship.z); // lateral angle of attack (slip)

	// note: this section may cause catastrophic instabilities at high time acceleration!

	// apply force which will try to rotate longitudinal axis into flight path
	double daoa = aoa-trim_scale*ctrlsurf_level[AIRCTRL_ELEVATORTRIM].curr;
	double fac  = size * mass * sp.atmrho;
	Amom_add.x -= fac * sp.airspd * cs.y * sin(daoa) * pitch_moment_scale;
	Amom_add.y -= fac * sp.airspd * cs.x * sin(beta) * bank_moment_scale;
	// atmospheric friction (rotation deceleration)
	// linear in vrot - is this correct?
	if (s0->omega.x) Amom_add.x -= fac * s0->omega.x * rdrag.x;
	if (s0->omega.y) Amom_add.y -= fac * s0->omega.y * rdrag.y;
	if (s0->omega.z) Amom_add.z -= fac * s0->omega.z * rdrag.z;

	// lift and drag. Note: this only generates a linear force. Angular momentum is
	// generated by the hack above.

	Vector vnorm (sp.airvel_ship/sp.airspd);
	double Cl;   // lift coeff

	// === wing lift ===
	if (LiftCoeff && (Cl = LiftCoeff (aoa))) {
		Lift = Cl * sp.dynp * cs.y;    // lift magnitude
		Vector L (0, sp.airvel_ship.z, -sp.airvel_ship.y); // lift direction
		double lnorm = std::hypot (sp.airvel_ship.z, sp.airvel_ship.y);
		if (lnorm) {
			L *= Lift / lnorm;
			Flin_add += L;
		}

		// === induced drag ===
		Drag = Lift * Cl / wingfactor;     // induced drag magnitude

	} else Lift = Drag = 0.0;

	// === parasite drag ===
	// 1. vessel cross section projected into airspeed direction (incorporating also Cw)
	double cw_cs = vd_side*fabs(vnorm.x) + vd_vert*fabs(vnorm.y) + vd_forw*fabs(vnorm.z);
	Drag += cw_cs * sp.dynp;      // parasite drag magnitude
	Flin_add -= vnorm * Drag;     // drag is opposite flight path
}

// =======================================================================
// Touchdown points in contact with the ground (or about to be within the
// step h), for the contact solver: each against the terrain under it, along
// the terrain's normal there

void Vessel::CollectGroundContacts (const StateVectors &s, const StateVectors &sb, int body, double h,
	std::vector<contact::Point> &pts) const
{
	nforcevec = 0;
	if (!proxybody || !ntouchdown_vtx) return;
	if (proxybody->Type() == OBJTP_PLANET && !((const Planet*)proxybody)->HasGround()) return; // (gas giants: their decks only)
	if (proxybody->Type() == OBJTP_BLACKHOLE) return; // (no surface: its horizon is none)
	if (contact_warm.size() != 3*ntouchdown_vtx) contact_warm.assign (3*ntouchdown_vtx, 0.0);
	touch_in.assign (ntouchdown_vtx, 0.0);

	const StateVectors &P0 = *proxybody->s0, &P1 = *proxybody->s1; // the planet at the start and end of the step
	double alt = s.pos.dist (P0.pos) - proxybody->Size();
	// (how close the points may come within the step)
	// (a star has no terrain to run into: its own speed counts, not the
	// turning surface's, which far from a pulsar is many times c: contacts
	// were found millions of km out, and flung the vessel round with it)
	double vnear = proxybody->Type() == OBJTP_STAR ? (s.vel - P0.vel).length() : sp.groundspd;
	double margin = (vnear + s.omega.length()*size)*h + 0.05;
	if (alt - sp.elev > 2.0*size + margin + 1e3) { // no danger of surface contact
		std::fill (contact_warm.begin(), contact_warm.end(), 0.0);
		return;
	}

	ElevationManager *emgr = (proxybody->Type() == OBJTP_PLANET ? ((Planet*)proxybody)->ElevMgr() : 0);
	int reslvl = 1;
	if (emgr) reslvl = (int)(32.0-log(max(alt,100.0))*LOG2);
	double wrot = Pi2 / proxybody->RotT();

	// rolling direction of the gear (vessel frame)
	Vector d1 (touchdown_vtx[0].pos - (touchdown_vtx[1].pos+touchdown_vtx[2].pos)*0.5);
	// [m2a] nose-wheel steering: the first point (the nose wheel) rolls turned by the rudder's level
	// (positive: the nose to the right, +x), up to 20 deg at taxi speeds, less as the speed grows, and no further
	// than turns the ship with 0.25 g: a key held down is full rudder, and that broke the airframe from 15 m/s on
	Vector dnose (d1);
	if (nosesteering) {
		double nwd = max (-1.0, min (1.0, ctrlsurf_level[AIRCTRL_RUDDER].curr + nosewheeldir)) * 20.0*RAD * min (1.0, 15.0 / max (sp.groundspd, 15.0));
		double nwmax = atan (2.5 * d1.length() / max (sp.groundspd*sp.groundspd, 1.0));
		nwd = max (-nwmax, min (nwmax, nwd));
		if (nwd) {
			double c = cos (nwd), sn = sin (nwd);
			dnose = Vector (d1.x*c + d1.z*sn, d1.y, d1.z*c - d1.x*sn);
		}
	}

	for (DWORD i = 0; i < ntouchdown_vtx; i++) {
		const TOUCHDOWN_VTX &tv = touchdown_vtx[i];
		double *warm = &contact_warm[3*i];
		if (!part_lost.empty() && ElementLost (&tv, tv.pos)) { // (broken off)
			warm[0] = warm[1] = warm[2] = 0.0;
			continue;
		}
		Vector pg (s.pos + mul (s.R, tv.pos));    // global position
		Vector pl (tmul (P0.R, pg - P0.pos));      // planet-local position
		double lng, lat, rad, elev = 0.0;
		proxybody->LocalToEquatorial (pl, lng, lat, rad);
		Vector nh (0,1,0);                         // terrain normal (local horizon frame)
		if (emgr) elev = ((const Planet*)proxybody)->SolidElevation (lat, lng, reslvl, &etile, &nh, std::max (rad - proxybody->Size(), sp.alt0)); // (under water: the seabed; not a deck over the point, nor over where the step began)
		double slng = sin(lng), clng = cos(lng), slat = sin(lat), clat = cos(lat);
		Matrix L2H (-slng,0,clng, clat*clng,slat,clat*slng, -slat*clng,clat,-slat*slng);
		Vector nl (tmul (L2H, nh));                // terrain normal (planet frame)
		double C = (rad - proxybody->Size() - elev) * dotp (nl, pl/rad); // distance above the terrain
		if (emgr && C <= margin) // (not from the plane of a ledge, high over it)
			GroundFoot (proxybody, pl, rad - proxybody->Size() - elev, nl, C, [&] (double la, double lo) { return ((const Planet*)proxybody)->SolidElevation (la, lo, reslvl, &etile, nullptr, std::max (rad - proxybody->Size(), sp.alt0)); });
		if (C > margin) {
			warm[0] = warm[1] = warm[2] = 0.0;
			continue;
		}

		touch_in[i] = std::max (-C, 0.0);
		contact::Point p;
		p.a = body, p.b = -1;
		p.ra = pg - sb.pos;
		p.n = mul (P0.R, nl);
		contact::Tangents (p.n, mul (s.R, i == 0 ? dnose : d1), p.t1, p.t2); // [m2a] (the nose wheel steered)
		// velocity of the ground at the point
		p.vs = P1.vel + mul (P1.R, Vector (-pl.z*wrot, 0, pl.x*wrot));
		p.C = C;
		p.k = tv.stiffness;
		p.c = tv.damping;
		if (i < 3) { // gear: rolling friction, wheel brakes on the main gear
			p.mu1 = tv.mu_lng;
			if (i && wbrake[i-1])
				p.mu1 += (tv.mu - tv.mu_lng) * wbrake[i-1];
		} else {
			p.mu1 = tv.mu;
		}
		p.mu2 = tv.mu;
		p.warm = warm;
		p.id = (int)i;
		pts.push_back (p);

		// (force vectors for display: friction of the last step)
		if (nforcevec < forcevecbuf && h > 0.0 && C <= 0.0) {
			forcevec[nforcevec] = tmul (s.R, (p.t1*warm[1] + p.t2*warm[2]) / h);
			forcepos[nforcevec] = tv.pos;
			nforcevec++;
		}
	}

	// damaged: the vertices of the hulls left are in contact with the ground
	// too (the touchdown points on the parts lost are gone; the vessel
	// rests on what is left), rigid contacts
	if (!part_lost.empty()) {
		const std::vector<collision::Hull> &hulls = Hulls();
		double rmax = proxybody->Size() + sp.elev + margin + 200.0; // (no terrain lookups for points well above the ground)
		const GroundCull cull (emgr ? (const Planet*)proxybody : nullptr, P0, s, reslvl, margin);
		static std::vector<GroundCull::Point> near;
		near.clear ();
		for (size_t i = 0; i < hulls.size(); i++)
			if (!PartLost (structure_.PartOfHull ((int)i))) cull.Add (hulls[i], near);
		cull.Look (proxybody, rmax, sp.alt0, Name (), near);
		for (const GroundCull::Point &q : near) {
			contact::Point p;
			p.a = body, p.b = -1;
			p.ra = q.pg - sb.pos;
			p.n = mul (P0.R, q.n);
			contact::Tangents (p.n, Vector (1,0,0), p.t1, p.t2);
			p.vs = P1.vel + mul (P1.R, Vector (-q.pl.z*wrot, 0, q.pl.x*wrot));
			p.C = q.C;
			p.k = p.c = 0.0;
			p.mu1 = p.mu2 = 0.6;
			p.warm = nullptr;
			pts.push_back (p);
		}
	}

	// obstacles on the ground (boulders, trees: GroundScatter.h; buildings:
	// Cities.h): the vessel's collision hulls (or the hull of its touchdown
	// points) against theirs, rigid contacts
	if (proxybody->Type() == OBJTP_PLANET) {
		scatter::GroundScatter *gs = ((Planet*)proxybody)->Scatter();
		cities::CityMap *cm = ((Planet*)proxybody)->Cities();
		if (gs || cm) {
			std::vector<collision::HullRef> hl;
			CollectHulls (s, hl);
			if (hl.empty()) {
				if (td_hull_n != ntouchdown_vtx) {
					std::vector<Vector> tp;
					for (DWORD i = 0; i < ntouchdown_vtx; i++) tp.push_back (touchdown_vtx[i].pos);
					td_hull = collision::MakeHull (tp);
					td_hull_n = ntouchdown_vtx;
				}
				hl.push_back ({&td_hull, s.R, s.pos});
			}
			double bound = 0.0;
			for (const collision::HullRef &x : hl)
				bound = std::max (bound, (x.pos + mul (x.R, x.hull->centre)).dist (s.pos) + x.hull->radius + collision::SKIN);
			Vector pc (tmul (P0.R, s.pos - P0.pos)); // (planet frame)
			static std::vector<const scatter::Obstacle*> obst;
			static std::vector<const convex::Polytope*> hulls, bld;
			hulls.clear();
			// (a step reaching this far, as under high time acceleration or a fall
			// at kilometres a second, can't resolve rocks, trees or buildings; and
			// a query this wide lists them by the thousand: the terrain alone)
			bool small = bound + margin < VesselBase::OBSTACLE_REACH;
			if (gs && small) {
				gs->Obstacles (pc, bound + margin, obst);
				for (const scatter::Obstacle *o : obst) hulls.push_back (&o->hull);
			}
			if (cm && small) {
				cm->Obstacles (pc, bound + margin, bld);
				hulls.insert (hulls.end(), bld.begin(), bld.end());
			}
			const Vector &O = s.pos; // (origin of the tests, for precision)
			convex::Manifold mf;
			for (const convex::Polytope *oh : hulls) {
				const convex::Polytope &oHull = *oh;
				convex::Placed po{&oHull, P0.R, P0.pos - O, 0.0};
				for (const collision::HullRef &x : hl) {
					convex::Placed px{x.hull, x.R, x.pos - O, collision::SKIN};
					if ((px.pos + mul (x.R, x.hull->centre)).dist (po.pos + mul (P0.R, oHull.centre)) > x.hull->radius + oHull.radius + collision::SKIN + margin)
						continue;
					if (!convex::Collide (px, po, margin, mf)) continue;
					for (int k = 0; k < mf.npt; k++) {
						Vector g (mf.pt[k] + O);
						Vector pl (tmul (P0.R, g - P0.pos));
						contact::Point p;
						p.a = body, p.b = -1;
						p.ra = g - sb.pos;
						p.n = mf.n; // (out of the obstacle)
						contact::Tangents (p.n, Vector (1,0,0), p.t1, p.t2);
						p.vs = P1.vel + mul (P1.R, Vector (-pl.z*wrot, 0, pl.x*wrot));
						p.C = mf.sep[k];
						p.k = p.c = 0.0;
						p.mu1 = p.mu2 = 0.6;
						p.warm = nullptr;
						p.what = contact::OBSTACLE;
						pts.push_back (p);
					}
				}
			}
		}
	}
}

// =======================================================================
// Collision with other vessels

const std::vector<collision::Hull> &Vessel::Hulls () const
{
	// (made again when the meshes change)
	bool valid = hulls_valid && hull_crc == mesh_crc && hull_meshofs.size() == nmesh && hull_meshlin.size() == nmesh;
	for (UINT i = 0; valid && i < nmesh; i++) {
		if (meshlist[i] && (!(meshlist[i]->vismode & MESHVIS_EXTERNAL) || meshlist[i]->collide == 1)) continue; // (not in the hulls: a thing adrift in the cabin)
		if (!meshlist[i] || hull_meshofs[i].dist2 (MakeVector (meshlist[i]->meshofs)) > 0.0) valid = false;
		else for (int k = 0; k < 9; k++) if (hull_meshlin[i].data[k] != meshlist[i]->meshlin.data[k]) { valid = false; break; } // [parts]
	}
	if (valid) return hulls;

	hulls.clear();
	hull_mesh.clear();
	hull_meshofs.assign (nmesh, Vector(0,0,0));
	hull_meshlin.assign (nmesh, Matrix (1,0,0, 0,1,0, 0,0,1));
	for (UINT i = 0; i < nmesh; i++)
		if (meshlist[i]) hull_meshofs[i] = MakeVector (meshlist[i]->meshofs), hull_meshlin[i] = meshlist[i]->meshlin;
	hull_crc = mesh_crc;
	hulls_valid = true;
	hull_gen++;
	hull_bound = 0.0;
	// (a class file takes precedence, then hulls defined by the vessel)
	bool found = collision::ClassHulls (classname, hulls);
	if (!found && hulls_custom) hulls = custom_hulls, found = true;
	if (found) {
		hull_mesh.assign (hulls.size(), -1);
		for (const collision::Hull &h : hulls) hull_bound = std::max (hull_bound, h.centre.length() + h.radius + collision::SKIN);
		return hulls;
	}

	for (UINT i = 0; i < nmesh; i++) {
		MeshList *ml = meshlist[i];
		if (!ml || !(ml->vismode & MESHVIS_EXTERNAL) || ml->collide == 1) continue;
		if (ml->collide == 2) { // [parts] given hulls (mesh frame)
			for (const std::vector<Vector> &pts : ml->hullPts) {
				std::vector<Vector> q;
				for (const Vector &p : pts) q.push_back (MeshToVessel (i, p));
				if (q.empty()) continue;
				hulls.push_back (collision::MakeHull (q));
				hull_mesh.push_back ((int)i);
			}
			continue;
		}
		// (the mesh template, or the globally loaded mesh of that name: read
		// only, and not copied, which would release its textures when deleted)
		const Mesh *mesh = ml->hMesh ? (const Mesh*)ml->hMesh :
			ml->meshname[0] ? g_pOrbiter->LoadMeshGlobal (ml->meshname) : nullptr;
		if (!mesh) continue;
		std::string key (ml->meshname[0] ? ml->meshname : "");
		if (key.empty()) { // (a mesh made by the vessel: by its address and size)
			DWORD nv = 0;
			for (DWORD g = 0; g < mesh->nGroup(); g++) nv += const_cast<Mesh*>(mesh)->GetGroup (g)->nVtx;
			char cbuf[96];
			sprintf (cbuf, "@%p/%u/%u", (void*)ml->hMesh, (unsigned)mesh->nGroup(), (unsigned)nv);
			key = cbuf;
		}
		// (made in the mesh's own frame - cached by the mesh, whatever its
		// transform - then placed)
		const std::vector<collision::Hull> &mh = collision::MeshHulls (key, *mesh);
		hulls.reserve (hulls.size () + mh.size ());
		for (const collision::Hull &h : mh) {
			hulls.push_back (ml->meshxf ? collision::Transform (h, hull_meshlin[i], hull_meshofs[i]) : collision::Offset (h, hull_meshofs[i]));
			hull_mesh.push_back ((int)i);
		}
	}
	hull_bound = 0.0;
	for (const collision::Hull &h : hulls) hull_bound = std::max (hull_bound, h.centre.length() + h.radius + collision::SKIN);
	return hulls;
}

void Vessel::ExternalGroups (std::vector<ExtGroup> &eg) const
{
	eg.clear();
	for (UINT i = 0; i < nmesh; i++) {
		MeshList *ml = meshlist[i];
		if (!ml || !(ml->vismode & MESHVIS_EXTERNAL)) continue;
		const Mesh *mesh = ml->hMesh ? (const Mesh*)ml->hMesh :
			ml->meshname[0] ? g_pOrbiter->LoadMeshGlobal (ml->meshname) : nullptr;
		if (!mesh) continue;
		for (DWORD g = 0; g < mesh->nGroup(); g++) {
			const GroupSpec *grp = const_cast<Mesh*>(mesh)->GetGroup (g);
			if (grp) eg.push_back ({ i, mesh, g, grp, MakeVector (ml->meshofs), ml->meshlin, ml->meshxf });
		}
	}
}

/// What the structure is made from, as it was when it was asked for
struct Vessel::StructureJob {
	unsigned gen;                          // (hull_gen)
	std::vector<collision::Hull> hulls;
	std::vector<ExtGroup> eg;
	structure::ClassConfig cfg;            // (read before the thread starts: the configuration's path buffer is shared)
	double emass, M, size;
	uint64_t seed;
	std::vector<ThrustSpec> thruster;      // (all, and those of the main, retro and hover groups)
	std::vector<ThrustSpec> group[3];
	std::vector<Vector> gear;              // (the first three touchdown points; none: fewer)
	std::future<structure::Model> model;   // (made on a thread; not valid: to be made at once)

	std::vector<structure::Triangle> Triangles () const;
	structure::Model Make () const;
};

std::vector<structure::Triangle> Vessel::StructureJob::Triangles () const
{
	// the triangles of the external meshes (vessel frame)
	std::vector<structure::Triangle> tris;
	size_t n = 0;
	for (const ExtGroup &e : eg) n += ((const GroupSpec*)e.grp)->nIdx / 3;
	tris.reserve (n);
	for (const ExtGroup &e : eg) {
		const GroupSpec *grp = (const GroupSpec*)e.grp;
		for (DWORD k = 0; k + 2 < grp->nIdx; k += 3) {
			const NTVERTEX *v[3] = { grp->Vtx + grp->Idx[k], grp->Vtx + grp->Idx[k+1], grp->Vtx + grp->Idx[k+2] };
			tris.push_back ({ e.P (Vector (v[0]->x, v[0]->y, v[0]->z)), e.P (Vector (v[1]->x, v[1]->y, v[1]->z)),
				e.P (Vector (v[2]->x, v[2]->y, v[2]->z)), (int)e.mesh, (int)e.group });
		}
	}
	return tris;
}

structure::Model Vessel::StructureJob::Make () const
{
	structure::Model m;
	m.Build (hulls, Triangles (), emass, size, cfg, seed);
	return m;
}

void Vessel::DesignEngineLoads (bool always) const
{
	bool risen = always || structure_thrust.size() != m_thruster.size() || module_force_risen;
	if (!risen)
		for (size_t i = 0; i < m_thruster.size(); i++)
			if (m_thruster[i]->maxth0 > structure_thrust[i] * 1.001 + 1.0) { risen = true; break; }
	if (!risen || structure_.Parts().size() <= 1) return;
	std::vector<ThrustSpec> ts;
	for (const ThrustSpec *t : m_thruster) ts.push_back (*t);
	DesignEngineLoads (ts, std::max (mass, emass), emass);
}

void Vessel::DesignEngineLoads (const std::vector<ThrustSpec> &thruster, double M, double Me) const
{
	const std::vector<structure::Part> &parts = structure_.Parts();
	size_t np = parts.size();
	if (np <= 1) return;
	const_cast<Vessel*>(this)->module_force_risen = false;
	structure_thrust.resize (thruster.size());
	for (size_t i = 0; i < thruster.size(); i++)
		structure_thrust[i] = std::max (structure_thrust[i], thruster[i].maxth0);
	// (each way along the vessel's axes: every thruster pushing within 45 deg
	// of it, at the most thrust it has had)
	double extra = M - Me;
	for (int k = 0; k < 6; k++) {
		Vector ax;
		ax.data[k/2] = k % 2 ? -1.0 : 1.0;
		std::vector<Vector> F (np);
		Vector Ft;
		int n = 0;
		for (size_t i = 0; i < thruster.size(); i++) {
			const ThrustSpec *ts = &thruster[i];
			Vector d (MakeVector (ts->dir));
			if (dotp (d, ax) < 0.7071 || structure_thrust[i] <= 0.0) continue;
			int part = structure_.PartAt (MakeVector (ts->ref));
			if (part < 0) continue;
			Vector f (d * structure_thrust[i]);
			F[part] += f, Ft += f, n++;
		}
		if (module_force.size() == np) // (forces modules apply: rotors)
			for (size_t j = 1; j < np; j++)
				if (module_force[j][k] > 0.0) F[j] += ax * module_force[j][k], Ft += ax * module_force[j][k], n++;
		if (n > 0 && Ft.length2() > 0.0) structure_.DesignCase (F, Ft / M, extra);
	}
}

bool Vessel::StructureCurrent (double Me, unsigned gen) const
{
	// (made again when the hulls change, the empty mass grows by more than 1 % or falls by more than 20 %, unless
	// damaged: a ship whose stores are used up changes its empty mass a little every step, and a tank that ran empty
	// was made again some 200 times on the way. It is no weaker for being emptier)
	return gen == hull_gen && emass <= 1.01 * Me && emass >= 0.8 * Me;
}

std::unique_ptr<Vessel::StructureJob> Vessel::NewStructureJob () const
{
	auto j = std::make_unique<StructureJob> ();
	j->hulls = Hulls ();
	j->gen = hull_gen;
	ExternalGroups (j->eg);
	j->cfg = structure::ReadClassConfig (classname);
	j->emass = emass, j->M = std::max (mass, emass), j->size = size;
	j->seed = 1469598103934665603ull; // (FNV-1a of the name: the same parts each time)
	for (char c : name) j->seed = (j->seed ^ (unsigned char)c) * 1099511628211ull;
	for (const ThrustSpec *t : m_thruster) j->thruster.push_back (*t);
	const THGROUP_TYPE type[3] = { THGROUP_MAIN, THGROUP_RETRO, THGROUP_HOVER };
	for (int g = 0; g < 3; g++)
		for (const ThrustSpec *t : m_thrusterGroupDef[type[g]].ts) j->group[g].push_back (*t);
	if (ntouchdown_vtx >= 3)
		for (int i = 0; i < 3; i++) j->gear.push_back (touchdown_vtx[i].pos);
	return j;
}

bool Vessel::PrepareStructure () const
{
	if (!part_lost.empty () || structure_explicit) return false;
	Hulls ();
	if (StructureCurrent (structure_emass, structure_gen)) return true;
	if (structure_job && StructureCurrent (structure_job->emass, structure_job->gen)) return true;
	auto j = NewStructureJob ();
	for (const ExtGroup &e : j->eg) // (a vessel's own mesh may go, or change, while it is read)
		if (!e.meshp->GetName () || !e.meshp->GetName ()[0]) return false;
	structure_job = std::move (j);
	structure_job->model = std::async (std::launch::async, [p = structure_job.get ()] { return p->Make (); });
	return true;
}

bool Vessel::StructureReady () const
{
	return !structure_job || structure_job->model.wait_for (std::chrono::seconds (0)) == std::future_status::ready;
}

const structure::Model &Vessel::Structure () const
{
	const std::vector<collision::Hull> &h = Hulls();
	if (!part_lost.empty()) return structure_;
	if (structure_job) FinishStructure (std::move (structure_job)); // (made ahead: waited for)
	if (StructureCurrent (structure_emass, structure_gen)) return structure_;
	FinishStructure (NewStructureJob ());
	return structure_;
}

void Vessel::FinishStructure (std::unique_ptr<StructureJob> job) const
{
	const StructureJob &q = *job;
	structure_gen = q.gen;
	structure_serial++;
	structure_emass = q.emass;
	group_tri.clear();
	size_t nt = 0;
	for (const ExtGroup &e : q.eg) {
		group_tri[{e.mesh, e.group}] = nt;
		nt += ((const GroupSpec*)e.grp)->nIdx / 3;
	}
	if (job->model.valid ()) structure_ = job->model.get ();
	else if (structure_explicit) // [parts] the definition's parts and joints
		structure_.BuildExplicit (q.hulls, hull_mesh, q.Triangles (), q.emass, q.size, q.cfg, q.seed, *structure_explicit);
	else structure_ = q.Make ();

	// design load cases of the vessel's own forces: the joints carry them
	// at the design load factor (aerodynamic forces along each axis, shared
	// by the parts' projected areas), each group of engines at full thrust,
	// and landing on the gear at the class's landing load (none for a station)
	const std::vector<structure::Part> &parts = structure_.Parts();
	size_t np = parts.size();
	if (np > 1) {
		const double LANDING_LF = structure_.LandingLoad();
		double M = q.M, extra = M - q.emass;
		double n = structure_.LoadFactor() * structure::G0;
		Vector A;
		for (const structure::Part &p : parts) A += p.proj;
		for (int k = 0; k < 3; k++) {
			if (A.data[k] <= 0.0) continue;
			std::vector<Vector> F (np);
			Vector a;
			a.data[k] = n;
			for (size_t j = 0; j < np; j++) F[j].data[k] = M * n * parts[j].proj.data[k] / A.data[k];
			structure_.DesignCase (F, a, extra);
			// (and in balance, as in steady flight: no moment about the centre of gravity)
			F.assign (np, Vector (0,0,0));
			structure_.AirLoads (a * M, Vector (0,0,0), std::vector<char> (), F);
			structure_.DesignCase (F, a, extra);
		}
		structure_thrust.clear ();
		DesignEngineLoads (q.thruster, M, q.emass);
		for (const std::vector<ThrustSpec> &g : q.group) {
			std::vector<Vector> F (np);
			Vector Ft;
			for (const ThrustSpec &ts : g) {
				Vector f (MakeVector (ts.dir) * ts.maxth0);
				int part = structure_.PartAt (MakeVector (ts.ref));
				if (part < 0) continue;
				F[part] += f, Ft += f;
			}
			if (Ft.length2() > 0.0) structure_.DesignCase (F, Ft / M, extra);
		}
		if (q.gear.size () == 3 && LANDING_LF > 0.0) {
			// static reactions of the gear (three points, centre of gravity at the origin)
			const Vector *t[3] = { &q.gear[0], &q.gear[1], &q.gear[2] };
			double det = t[0]->x*(t[1]->z - t[2]->z) - t[1]->x*(t[0]->z - t[2]->z) + t[2]->x*(t[0]->z - t[1]->z);
			double f[3] = { 1.0/3.0, 1.0/3.0, 1.0/3.0 };
			if (fabs (det) > 1e-6) { // (shares: sum 1, no moment about the origin)
				f[0] = (t[1]->x*t[2]->z - t[2]->x*t[1]->z) / det;
				f[1] = (t[2]->x*t[0]->z - t[0]->x*t[2]->z) / det;
				f[2] = (t[0]->x*t[1]->z - t[1]->x*t[0]->z) / det;
			}
			std::vector<Vector> F (np);
			double W = M * LANDING_LF * structure::G0;
			for (int i = 0; i < 3; i++) {
				int part = structure_.PartAt (*t[i]);
				if (part >= 0) F[part].y += W * std::max (0.0, f[i]);
			}
			structure_.DesignCase (F, Vector (0, LANDING_LF * structure::G0, 0), extra);
		}
	}
	LOGOUT ("Structure of %s: %d parts from %d hulls", name.c_str(), (int)structure_.Parts().size(), (int)q.hulls.size());

	// the pieces it can break into
	if (piece_prep) piece_prep->Stop (), piece_prep_old.push_back (std::move (piece_prep));
	piece_prep_old.erase (std::remove_if (piece_prep_old.begin(), piece_prep_old.end(),
		[] (const std::unique_ptr<PiecePrep> &p) { return p->Stopped (); }), piece_prep_old.end());
	std::vector<PiecePrep::Source> src;
	for (const ExtGroup &e : q.eg) src.push_back ({ e.mesh, e.meshp, e.group, e.ofs, e.lin, e.xf });
	piece_prep = std::make_unique<PiecePrep> (std::move (src), structure_);
	if (np > 1 && structure::DamageEnabled ()) PreparePieces ();
}

std::vector<std::vector<int>> Vessel::WreckPieces () const
{
	std::vector<std::vector<int>> ps;
	std::vector<char> lost (part_lost);
	lost.resize (structure_.Parts().size(), 0);
	for (size_t j = lost.size(); j-- > 0; ) {
		if (lost[j]) continue;
		ps.push_back (PiecePrep::Beyond (structure_, (int)j, lost));
		for (int p : ps.back()) lost[p] = 1;
	}
	return ps;
}

void Vessel::PreparePieces () const
{
	std::vector<std::vector<int>> ps, w (WreckPieces ());
	for (size_t j = 1; j < structure_.Parts().size(); j++)
		if (!PartLost ((int)j)) ps.push_back (PiecePrep::Beyond (structure_, (int)j, part_lost));
	ps.insert (ps.end(), w.begin(), w.end());
	// (and those with one of their parts broken off before them, as in the
	// steps of a crash)
	for (size_t j = 1; j < structure_.Parts().size(); j++) {
		if (PartLost ((int)j)) continue;
		std::vector<char> lost (part_lost);
		lost.resize (structure_.Parts().size(), 0);
		const std::vector<int> all (PiecePrep::Beyond (structure_, (int)j, lost));
		for (size_t i = 1; i < all.size(); i++) {
			lost[all[i]] = 1;
			ps.push_back (PiecePrep::Beyond (structure_, (int)j, lost));
			lost[all[i]] = 0;
		}
	}
	// (low over a sea: what they show the water too)
	const bool sea = proxyplanet && proxyplanet->GetSea () && sp.alt < 2e4;
	piece_prep->Want (std::move (ps), sea);
}

Vessel::SkinLeft Vessel::SkinWithout (const std::vector<char> &gone) const
{
	SkinLeft l;
	const std::vector<int> &tp = structure_.TrianglePart();
	const std::vector<PiecePrep::Skin> &skins = piece_prep->Skins ();
	for (size_t t = 0; t < tp.size() && t < skins.size(); t++) {
		if (tp[t] < 0 || tp[t] >= (int)gone.size() || gone[tp[t]]) continue;
		const PiecePrep::Skin &k = skins[t];
		l.A += k[0], l.M += Vector (k[1], k[2], k[3]);
		for (int j = 0; j < 3; j++) l.S[j] += k[4+j];
	}
	return l;
}

void Vessel::BreaksAhead (const std::vector<int> &order)
{
	// (each sum goes over all the triangles: half a millisecond for a detailed
	// ship, for each of the fifteen parts it breaks into at once)
	const structure::Model &sm = Structure();
	std::vector<char> lost (part_lost);
	lost.resize (sm.Parts().size(), 0);
	std::vector<std::vector<char>> sets;
	for (int j : order) {
		if (j < 0 || j >= (int)lost.size() || lost[j]) continue;
		for (int p : PiecePrep::Beyond (sm, j, lost)) lost[p] = 1;
		sets.push_back (lost);
	}
	skin_left.clear ();
	if (sets.size() < 2 || !piece_prep) return;
	piece_prep->Skins ();
	std::vector<SkinLeft> left (sets.size());
	parallel::For (sets.size(), 1, [&] (size_t i, size_t i1) { for (; i < i1; i++) left[i] = SkinWithout (sets[i]); });
	for (size_t i = 0; i < sets.size(); i++) skin_left[sets[i]] = left[i];
}

int Vessel::BreakPart (int part, double vsep)
{
	const structure::Model &sm = Structure();
	const std::vector<structure::Part> &parts = sm.Parts();
	if (part < 0 || (part == 0 && !breaking_up) || part >= (int)parts.size() || (supervessel && !jettison_break) || attach) return 0; // [stacks] (a jettison: docked too)
	if (part_lost.size() != parts.size()) part_lost.assign (parts.size(), 0);
	if (part_lost[part]) return 0;

	// the piece: the part and the parts beyond it still attached
	const std::vector<int> piece (PiecePrep::Beyond (sm, part, part_lost));
	uint64_t pieceMask = 0;
	for (int p : piece) if (p < 64) pieceMask |= 1ull << p;
	double m;
	Vector cg;
	PiecePrep::MassOf (sm, piece, m, cg);
	if (m <= 0.0) return 0;
	if (!silent_break && !breaking_up) // (the sound of it tearing off: a crash is its own)
		if (audio::System *as = g_pOrbiter->Audio ()) {
			double hit = 0.0;
			for (int p : piece) if (p < (int)part_hit.size ()) hit = std::max (hit, part_hit[p]);
			if (td.SimT1 - touched_t < CRASH_CONTACT_T) hit = std::max (hit, sp.groundspd); // (the ground's blows aren't in part_hit)
			as->PartBroke (this, audio::V3 (cg.x, cg.y, cg.z), m, hit);
		}

	// its triangles and what follows from them (made ahead, or now)
	std::shared_ptr<const Debris::Geometry> geom = piece_prep->Get (piece);
	// (and the skin left: its area, first and second moments about the
	// origin, for a floor under the moments of inertia of what is left)
	std::vector<char> gone (part_lost);
	for (int p : piece) gone[p] = 1;
	auto ahead = skin_left.find (gone);
	const SkinLeft left (ahead != skin_left.end () ? ahead->second : SkinWithout (gone));
	const double keepA = left.A, *keepS = left.S;
	const Vector &keepM = left.M;

	// its moments of inertia about the vessel's origin (a thin shell, as
	// the structure's mass is shared out by area)
	const double *S = geom->S0, area = geom->area0;
	Vector Ip;
	if (area > 0.0) Ip.Set (m*(S[1]+S[2])/area, m*(S[0]+S[2])/area, m*(S[0]+S[1])/area);

	// the piece, moving with the vessel's point where it is (the vessel
	// turning about its centre of gravity)
	const StateVectors &s = (g_bStateUpdate && s1 && s1 != s0) ? *s1 : *s0;
	StateVectors sc (s);
	sc.vel = s.vel - mul (s.R, crossp (dmg.cg, s.omega)); // (the velocity of the origin's point)
	std::string dname = name + " " + parts[part].name;
	Debris *d = nullptr;
	if (!silent_break) {
		d = new Debris (dname, name, m, cg, sc, geom);
		d->SetParts (pieceMask);
		// (struck: where, how hard)
		int hp = -1;
		for (int p : piece)
			if (p < (int)part_hit.size() && part_hit[p] > 0.0 && (hp < 0 || part_hit[p] > part_hit[hp])) hp = p;
		if (hp >= 0) d->SetHit (part_hit[hp], part_hitpos[hp] - cg); // (from the piece's centre of gravity)
		g_psys->AddDebris (d, this);
	}
	last_debris = d;

	// what is left: its centre of gravity moves (the origin stays where it
	// is), its velocity is that of the new centre of gravity (momentum
	// conserved), and it loses the piece's inertia
	double M = OwnMass();
	if (M - m < 1e-3 * M) { // (nothing left: the vessel is gone)
		for (int p : piece) part_lost[p] = 1, lost_log.push_back ({ td.SimT1, p });
		lost_mass += m;
		UpdateMass ();
		return (int)piece.size();
	}
	Vector cg0 (dmg.cg), cg1 ((dmg.cg * M - cg * m) / (M - m));
	if (!silent_break) AddVelocity (mul (s.R, crossp (cg1 - cg0, s.omega)));
	Vector I0 (OwnPMI() * M);
	auto Shift = [](const Vector &c, double mm) { return Vector (mm*(c.y*c.y + c.z*c.z), mm*(c.x*c.x + c.z*c.z), mm*(c.x*c.x + c.y*c.y)); };
	Vector Ic (I0 + Shift (cg0, M) - Ip);               // (about the origin, without the piece)
	Ic -= Shift (cg1, M - m);                            // (about the new centre of gravity)
	Vector pmi1 (Ic / (M - m));
	Vector pmi0 (OwnPMI());
	// (and not below a share of the intact vessel's: break after break, a
	// tenth of the last's each time came down to nothing about an axis, and
	// the angular acceleration of any torque grew without bound)
	if (!pmi_intact_set) pmi_intact = pmi0, pmi_intact_set = true;
	for (int j = 0; j < 3; j++) pmi1.data[j] = std::max ({ pmi1.data[j], 0.1 * pmi0.data[j], 0.05 * pmi_intact.data[j] });
	// (nor below half those of the skin left, as a thin shell about the new
	// centre of gravity - as a piece's own are found: a slender vessel's
	// small moment about its length, a twentieth of the intact one's, let
	// the torques of the water and the air spin a booster's remains up
	// without bound at long steps, to a state that diverged)
	if (keepA > 0.0) {
		double Sc[3];
		for (int j = 0; j < 3; j++) Sc[j] = keepS[j] - 2.0 * cg1.data[j] * keepM.data[j] + cg1.data[j] * cg1.data[j] * keepA;
		Vector shell ((Sc[1] + Sc[2]) / keepA, (Sc[0] + Sc[2]) / keepA, (Sc[0] + Sc[1]) / keepA);
		for (int j = 0; j < 3; j++) pmi1.data[j] = std::max (pmi1.data[j], 0.5 * shell.data[j]);
	}
	dmg.cg = cg1;

	// pushed apart (momentum conserved)
	Vector r (mul (s.R, cg - cg1));
	Vector dir (r.length() > 1e-6 ? r.unit() : mul (s.R, Vector (0,1,0)));
	if (d && vsep > 0.0 && M > m) {
		d->AddVelocity (dir * (vsep * (M - m) / M));
		AddVelocity (dir * (-vsep * m / M));
	}
	// torn off, it turns: about an axis at random, faster when pushed off
	// harder and the smaller it is (its own frame)
	const double BREAK_SPIN = 1.5; // [rad/s per m/s, m]
	if (d) {
		uint64_t hs = std::hash<std::string>() (dname) ^ (uint64_t)(td.SimT1 * 1e3);
		std::mt19937_64 rng (hs);
		std::normal_distribution<double> nd;
		Vector ax (nd (rng), nd (rng), nd (rng));
		if (ax.length() > 1e-9) {
			double w = BREAK_SPIN * (0.5 + vsep) / std::max (d->Size(), 1.0);
			d->SetAngVel (d->AngularVelocity() + ax.unit() * w);
		}
	}

	for (int p : piece) part_lost[p] = 1, lost_log.push_back ({ td.SimT1, p });
	lost_mass += m;
	UpdateMass ();
	SetOwnPMI (pmi1);
	UpdateDamageEffects ();
	if (!breaking_up && !silent_break) PreparePieces ();

	if (silent_break) return (int)piece.size();

	// (at rest on the ground: moving again, without the parts it stood on)
	if (fstatus == FLIGHTSTATUS_LANDED) bForceActive = true;

	// payloads attached to the piece are released
	for (DWORD j = 0; j < ncattach; j++)
		if (cattach[j]->mate && ElementLost (cattach[j], cattach[j]->ref)) DetachChild (cattach[j], 0.0);

	LOGOUT ("%s: %s broke off (%d parts, %0.0f kg)", name.c_str(), parts[part].name.c_str(), (int)piece.size(), m);
	if (modIntf.v->Version() >= 2) {
		PARTLOSTINFO info = { (DWORD)part, (DWORD)piece.size(), m, (OBJHANDLE)d };
		((VESSEL3*)modIntf.v)->clbkGeneric (VMSG_PARTLOST, part, &info);
	}
	return (int)piece.size();
}

DWORD Vessel::DamageVersion () const
{
	if (part_lost.empty()) return 0;
	DWORD n = 0;
	for (size_t j = 0; j < part_lost.size(); j++)
		if (!PartShown ((int)j)) n++;
	return n;
}

DWORD Vessel::HiddenTriangles (UINT mesh, DWORD grp, BYTE *mask, DWORD ntri) const
{
	if (!mask) return 0;
	memset (mask, 0, ntri);
	if (part_lost.empty()) return 0;
	auto it = group_tri.find ({mesh, grp});
	if (it == group_tri.end()) return 0;
	const std::vector<int> &tp = structure_.TrianglePart();
	uint64_t hidden = 0;
	for (size_t j = 0; j < part_lost.size() && j < 64; j++)
		if (!PartShown ((int)j)) hidden |= 1ull << j;
	DWORD n = 0;
	for (DWORD k = 0; k < ntri; k++) {
		size_t t = it->second + k;
		if (t >= tp.size()) break;
		if (!PartShown (tp[t])) mask[k] = 1, n++;
		else if (structure_.TriangleNeighbours (t) & hidden) mask[k] = 2;
	}
	return n;
}

bool Vessel::PartShown (int part) const
{
	Replay *rp = g_pOrbiter->GetReplay();
	if (rp && rp->Active()) {
		for (const auto &e : lost_log)
			if (e.second == part) return e.first > rp->Now();
		return true;
	}
	return !PartLost (part);
}

int Vessel::ElementPart (const void *e, const Vector &ref) const
{
	if (!element_pin.empty ()) { // [m0] pinned to its part
		auto pin = element_pin.find (e);
		if (pin != element_pin.end ()) {
			if (pin->second.second == -2) {
				pin->second.second = -1;
				for (const std::string &n : pin->second.first) {
					int j = Structure ().PartNamed (n);
					if (j >= 0) { pin->second.second = j; break; }
				}
			}
			if (pin->second.second >= 0) return pin->second.second;
		}
	}
	auto it = element_part.find (e);
	if (it != element_part.end() && it->second.first.dist2 (ref) == 0.0) return it->second.second;
	int part = Structure().PartAt (ref);
	element_part[e] = { ref, part };
	return part;
}

void Vessel::PinElementPart (const void *e, const std::vector<std::string> &parts) // [m0]
{
	if (parts.empty ()) element_pin.erase (e);
	else element_pin[e] = { parts, -2 };
}

void Vessel::RecordForce (const Vector &F, const void *e, const Vector &ref)
{
	int part = ElementPart (e, ref);
	if (part < 0 || part >= (int)part_F.size()) return;
	part_F[part] += F;
	part_Frec += F, part_Mrec += crossp (F, ref);
}

// =======================================================================
// What the contacts of a step sound like (Audio/Contacts.h): a sample of
// each point - which, what kind, its force, slip, closing speed - and the
// surface under the vessel

void Vessel::SoundContacts (const std::vector<contact::Point> &pts, int index, double h, const std::vector<contact::Body> *pre) const
{
	audio::System *as = g_pOrbiter ? g_pOrbiter->Audio () : nullptr;
	if (!as || !as->GetEngine ().Active ()) return;
	static std::vector<audio::ContactSample> samples;
	samples.clear ();
	const contact::Body me = (pre && index >= 0 && index < (int)pre->size ()) ? (*pre)[index] : ContactBody ();
	// (the step's gravity: what a resting contact closes by)
	double g = proxybody ? Ggrav * proxybody->Mass () / std::max (s0->pos.dist2 (proxybody->GPos ()), 1.0) : 0.0;
	const Matrix &R = StartState ().R;
	for (const contact::Point &p : pts) {
		if (p.a != index && p.b != index) continue;
		if (p.ln <= 0.0 && p.l1 == 0.0 && p.l2 == 0.0) continue;
		bool isA = p.a == index;
		const Vector &r = isA ? p.ra : p.rb;
		Vector n = isA ? p.n : -p.n;               // (towards this vessel)
		int o = isA ? p.b : p.a;
		Vector vme = me.v + crossp (r, me.w);
		Vector vo;
		if (o < 0) vo = p.vs;
		else if (pre && o < (int)pre->size ()) vo = (*pre)[o].v + crossp (isA ? p.rb : p.ra, (*pre)[o].w);
		Vector vrel = vme - vo;
		audio::ContactSample cs;
		// what touched: a touchdown point - the gear (the first three, sprung:
		// a wheel if it rolls, by its own friction - braked, it is still one -
		// else a leg, a skid), or the hull's (the rest; and the first three
		// when stiff as a hull is: a third of the vessel on one bouncing above
		// SPRUNG_HZ - the delta-glider's gear up, its belly); the hull
		// touching the ground, an obstacle, another vessel
		const double SPRUNG_HZ = 5.0;
		if (p.what == contact::VESSEL || o >= 0) cs.kind = audio::ContactKind::VESSEL;
		else if (p.what == contact::OBSTACLE || p.what == contact::STRUCTURE) cs.kind = audio::ContactKind::OBSTACLE;
		else if (isA && p.id >= 0 && p.id < (int)ntouchdown_vtx) {
			const TOUCHDOWN_VTX &tv = touchdown_vtx[p.id];
			cs.id = p.id;
			const double fn = std::sqrt (tv.stiffness / std::max (mass / 3.0, 1.0)) / Pi2;
			if (p.id < 3 && tv.stiffness > 0.0 && fn < SPRUNG_HZ) {
				cs.kind = tv.mu_lng < 0.3 ? audio::ContactKind::WHEEL : audio::ContactKind::LEG;
				if (p.id && wbrake[p.id - 1]) cs.brake = wbrake[p.id - 1];
			} else cs.kind = audio::ContactKind::HULL;
		} else cs.kind = audio::ContactKind::HULL;
		Vector t1 = isA ? p.t1 : -p.t1, t2 = isA ? p.t2 : -p.t2;
		cs.Fn = p.ln / h;
		cs.Flong = p.l1 / h, cs.Flat = p.l2 / h;
		cs.slipLong = dotp (vrel, t1), cs.slipLat = dotp (vrel, t2);
		cs.vn = -dotp (vrel, n) - g * h;           // (closing, beyond the step's fall)
		cs.meff = p.Kn > 0.0 ? 1.0 / p.Kn : me.mass;
		cs.mu = p.mu1;
		Vector loc (tmul (R, r));
		cs.pos = audio::V3 (loc.x, loc.y, loc.z);
		samples.push_back (cs);
	}
	if (samples.empty ()) return;
	as->Contacts (this, samples, ContactSurface (), td.SimT1, h);
}

bool Vessel::GearPoint (int id) const
{
	// (as SoundContacts: one of the first three points, sprung)
	if (id < 0 || id >= 3 || id >= (int)ntouchdown_vtx) return false;
	const TOUCHDOWN_VTX &tv = touchdown_vtx[id];
	return tv.stiffness > 0.0 && std::sqrt (tv.stiffness / std::max (mass / 3.0, 1.0)) / Pi2 < 5.0;
}

audio::SurfaceKind Vessel::ContactSurface () const
{
	const Planet *pl = proxyplanet;
	if (!pl) return audio::SurfaceKind::ROCK;
	double lng, lat, rad;
	pl->GlobalToEquatorial (s0->pos, lng, lat, rad);
	// (the same as a step or two ago, unless it moved a few metres)
	if (pl == surf_pl) {
		double dlng = lng - surf_lng;
		if (dlng > Pi) dlng -= Pi2; else if (dlng < -Pi) dlng += Pi2;
		if (pl->Size () * std::hypot (lat - surf_lat, dlng * cos (lat)) < SURFACE_MOVE) return surf_kind;
	}
	surf_pl = pl, surf_lng = lng, surf_lat = lat;
	return surf_kind = SurfaceAt (pl, lng, lat);
}

audio::SurfaceKind Vessel::SurfaceAt (const Planet *pl, double lng, double lat)
{
	// (a base's pads, decks and graded ground first: a pad on the Moon is
	// paved too; then the bare ground - an airless body's is regolith)
	if (pl->Paved (lng, lat)) return audio::SurfaceKind::PAVED;
	const ATMCONST *atm = pl->AtmParams ();
	if (!atm || atm->p0 <= 0.0) return audio::SurfaceKind::REGOLITH;
	// the surface texture (and the water mask), as the ground scatter reads it
	if (scatter::Cover *c = pl->GroundCover ()) {
		Vector rgb;
		double water = 0.0;
		if (c->Sample (lat, lng, rgb, water)) {
			// (the mask's water under a contact: wet ground - marsh, a ditch, a
			// shore; its texels are tens of metres, and a splashdown is
			// VesselWater's, not the contacts')
			audio::SurfaceKind k = audio::SurfaceFromCover (rgb.x, rgb.y, rgb.z, water);
			if (k == audio::SurfaceKind::WATER) k = audio::SurfaceKind::SOIL;
			if (k == audio::SurfaceKind::SNOW && !audio::SnowLikely (lat * DEG, pl->Elevation (lng, lat))) k = audio::SurfaceKind::ROCK;
			return k;
		}
	}
	// no tiles there: a procedural world's climate, as the client draws it -
	// its seas, its snow (not over real textures: its climate isn't theirs)
	if (const ProcTerrain *pt = pl->ProcSurface ()) {
		const ProcTerrain::Ground g = pt->GroundAt (cos (lat) * cos (lng), sin (lat), cos (lat) * sin (lng), pl->TidallyLocked ());
		if (g.sea > 0.5) return audio::SurfaceKind::WATER;
		if (g.snow > 0.5) return audio::SurfaceKind::SNOW;
	}
	return audio::SurfaceKind::SOIL;
}

void Vessel::ContactsResolved (const std::vector<contact::Point> &pts, int index, double h, const std::vector<contact::Body> *pre)
{
	for (const contact::Point &p : pts)
		if ((p.a == index || p.b == index) && (p.ln > 0.0 || p.l1 != 0.0 || p.l2 != 0.0)) { touched_t = td.SimT1; break; }
	if (h > 0.0) SoundContacts (pts, index, h, pre);
	if (!loads_on || h <= 0.0 || part_Fc.empty()) return;
	// Impacts are taken to decelerate the structure over a crush stroke
	// (or the gear's stroke) rather than within the step (the contacts stop
	// it within a step or two, whatever its length); the part of their
	// impulse that supports the vessel's weight on the ground is kept. (Only
	// there: in free fall - another vessel touched in orbit - no weight is
	// supported, and a bump is all crush stroke.) The stroke is shared by
	// the two bodies: what decelerates over it is their relative motion, of
	// their reduced mass (a glider striking a station's array feels the
	// same force as the array, not one scaled down by the whole station's
	// mass); against the ground, the vessel's own mass. Against another
	// vessel the blow is the closing speed at the point of contact brought
	// to rest over the stroke, F = m v^2 / 2s, even where the solver takes
	// the step's share of it over several steps (a thin array plate): not
	// only the change of velocity within the step.
	Vector Jr;
	bool grounded = false;
	double wsum = 0.0, wim = 0.0, Fblow = 0.0;
	for (const contact::Point &p : pts) {
		if (p.a != index && p.b != index) continue;
		Vector J (p.n*p.ln + p.t1*p.l1 + p.t2*p.l2);
		Jr += (p.a == index ? J : -J);
		int o = p.a == index ? p.b : p.a;
		if (o < 0 && (p.ln || p.l1 || p.l2)) grounded = true;
		double w = J.length(), im = 1.0 / mass;
		if (o >= 0 && pre && o < (int)pre->size() && (*pre)[o].mass > 0.0) {
			im += 1.0 / (*pre)[o].mass;
			if (p.a >= 0 && p.b >= 0 && p.a < (int)pre->size() && p.b < (int)pre->size() && w > 0.0) {
				const contact::Body &A = (*pre)[p.a], &B = (*pre)[p.b];
				double vn = -dotp (A.v + crossp (p.ra, A.w) - B.v - crossp (p.rb, B.w), p.n); // (closing: > 0)
				if (vn > 0.0) Fblow = std::max (Fblow, vn * vn / (2.0 * structure::CRUSH_STROKE * im));
			}
		}
		wsum += w, wim += w * im;
	}
	double J = Jr.length(), sr = 1.0;
	if (J > 0.0) {
		double g = grounded && proxybody ? Ggrav * proxybody->Mass() / std::max (s0->pos.dist2 (proxybody->GPos()), 1.0) : 0.0;
		double dv = J * (wsum > 0.0 ? wim / wsum : 1.0 / mass);
		sr = std::min (1.0, std::max ({h * dv / (2.0 * structure::CRUSH_STROKE), mass * g * h / J, Fblow * h / J}));
	}
	contact_sr = std::min (contact_sr, sr);
	const structure::Model &sm = structure_;
	for (const contact::Point &p : pts) {
		if (p.a != index && p.b != index) continue;
		Vector Jp (p.n*p.ln + p.t1*p.l1 + p.t2*p.l2);
		if (!Jp.length2()) continue;
		Vector r (p.a == index ? p.ra : p.rb);
		if (p.a != index) Jp = -Jp;
		Vector F (tmul (s0->R, Jp) * (sr/h));
		Vector rv (tmul (s0->R, r));
		// (on a payload aboard: its attachment, on the core, carries the blow, not the
		// part of the vessel nearest to it - a ring about the ship tore its fins off)
		const Vessel *aboard = (const Vessel*)(p.a == index ? p.onA : p.onB);
		if (aboard) for (DWORD j = 0; j < ncattach; j++) if (cattach[j]->mate == aboard) cattach[j]->mate->attach_Fc += F, cattach[j]->mate->attach_tc += crossp (F, rv - dmg.cg);
		int part = aboard ? 0 : sm.PartAt (rv);
		if (part < 0 || part >= (int)part_Fc.size()) continue;
		// [impl13] (a point where a part has gone - the cells of a jettisoned tank under the pod -
		// is on the part it hung from: the forces on lost parts were left out of the loads)
		while (!part_lost.empty () && PartLost (part) && sm.Parts()[part].parent >= 0) part = sm.Parts()[part].parent;
		part_Fc[part] += F;
		contact_tau += crossp (F, rv - dmg.cg);
		if (part < (int)part_tc.size()) part_tc[part] += crossp (F, rv - dmg.cg);
		// (what it touched: its velocity there before the step)
		if (part < (int)part_vx.size()) {
			int o = p.a == index ? p.b : p.a;
			Vector vo;
			if (o < 0) vo = p.vs;
			else if (pre && o < (int)pre->size()) vo = (*pre)[o].v + crossp (p.a == index ? p.rb : p.ra, (*pre)[o].w);
			else continue;
			double w = Jp.length();
			part_vx[part] += vo * w, part_jx[part] += w;
			if (pre && index < (int)pre->size() && part < (int)part_hit.size()) {
				const contact::Body &me = (*pre)[index];
				double v = fabs (dotp (me.v + crossp (r, me.w) - vo, p.n));
				if (v > part_hit[part]) part_hit[part] = v, part_hitpos[part] = rv;
			}
		}
	}
	if (pre && index >= 0 && index < (int)pre->size()) vel_pre = (*pre)[index].v;
}

namespace { const double HIT_REPORT_SPEED = 0.5; } // [m/s] a blow named as such in break-up messages

std::string Vessel::ImpactWords (double g, bool contact, double hit, const char *part, double over) const
{
	// [impl13] a break-up in words: the ground hit (most of the force the contacts', none of them
	// another vessel's: those name their closing speed), a blow, or the load
	char cbuf[192];
	if (contact && hit <= HIT_REPORT_SPEED) {
		snprintf (cbuf, sizeof (cbuf), "hit the ground at %0.0f m/s (%0.0f g)", std::max (step_groundspd, sp.groundspd), g);
	} else if (!contact && water.wet && g >= 10.0) {
		snprintf (cbuf, sizeof (cbuf), "hit the water at %0.0f m/s (%0.0f g)", water.entrySpeed > 0.0 ? water.entrySpeed : std::max (step_groundspd, sp.groundspd), g);
	} else if (hit > HIT_REPORT_SPEED && g < 10.0) {
		if (part) snprintf (cbuf, sizeof (cbuf), "broke up in an impact at %0.1f m/s (%s overloaded %0.1f\xC3\x97)", hit, part, over);
		else snprintf (cbuf, sizeof (cbuf), "broke up in an impact at %0.1f m/s", hit);
	} else {
		if (part) snprintf (cbuf, sizeof (cbuf), "broke up at %0.0f g (%s overloaded %0.1f\xC3\x97)", g, part, over);
		else snprintf (cbuf, sizeof (cbuf), "broke up at %0.0f g", g);
	}
	return cbuf;
}

void Vessel::UpdateStructuralLoads ()
{
	if (!loads_on || destroyed) return;
	loads_on = false;
	const structure::Model &sm = Structure();
	const std::vector<structure::Part> &parts = sm.Parts();
	size_t np = parts.size();
	if (part_F.size() != np || part_Fc.size() != np || sm.Indestructible()) return;
	if (part_lost.empty ()) DesignEngineLoads (false); // (engines whose thrust is set in flight)

	// crushed by the pressure of a gas giant's deep atmosphere
	if (proxyplanet && sp.is_in_atm) {
		double pc = sm.CrushPressure();
		if (pc <= 0.0 && proxyplanet->GetGasGiant()) pc = proxyplanet->GetGasGiant()->CrushPressure();
		if (pc > 0.0 && sp.atmp > pc) {
			char cbuf[128];
			sprintf (cbuf, "crushed at %0.1f bar", sp.atmp * 1e-5);
			Destroy (cbuf);
			return;
		}
	}
	// a black hole's or neutron star's tides: each part pulled relative to the centre of
	// gravity (the ideal drive and gravity themselves load nothing)
	tidal_load = 0.0f;
	{
		BlackHole::Local loc;
		bool pulled = false;
		if (const BlackHole *bh = StrongFieldHole ())
			pulled = !swallowed && bh->LocalState (s0->pos - bh->GPos(), s0->vel - bh->GVel(), loc);
		else if (const Star *ns = NeutronStarNear ()) {
			// (Newton's: G M / r^3 (3 n n - 1))
			Vector n (s0->pos - ns->GPos());
			double r = std::max (n.length(), ns->Size()), k = Ggrav * ns->Mass() / (r * r * r);
			n.unify();
			for (int a = 0; a < 3; a++)
				for (int b = 0; b < 3; b++) loc.tidal[a][b] = k * (3.0 * n.data[a] * n.data[b] - (a == b ? 1.0 : 0.0));
			loc.tidalMax = 2.0 * k;
			pulled = true;
		}
		if (pulled) {
			auto tide = [&] (const Vector &r) { // (vessel frame)
				Vector g (mul (s0->R, r)), t;
				t.x = loc.tidal[0][0]*g.x + loc.tidal[0][1]*g.y + loc.tidal[0][2]*g.z;
				t.y = loc.tidal[1][0]*g.x + loc.tidal[1][1]*g.y + loc.tidal[1][2]*g.z;
				t.z = loc.tidal[2][0]*g.x + loc.tidal[2][1]*g.y + loc.tidal[2][2]*g.z;
				return tmul (s0->R, t);
			};
			// (the core itself, or a vessel of one piece: torn apart when the
			// tides pulling its halves apart, at their centres half its
			// radius out, exceed what breaks the core's joints)
			double lim = structure::LOADFACTOR * structure::SAFETY * structure::CORE_FACTOR * structure::G0;
			double arm = 0.5 * (np < 2 ? size : parts[0].radius);
			tidal_load = (float)(loc.tidalMax * arm / lim);   // (the hull hears it coming: Audio/Effects' creaks)
			if (loc.tidalMax * arm > lim) { Destroy ("torn apart by tides"); return; }
			for (size_t j = 0; j < np && np > 1; j++)
				if (!PartLost ((int)j)) part_F[j] += tide (parts[j].cg - dmg.cg) * parts[j].mass;
		}
	}
	// spun up: the core's halves pulled apart by its own turning, as by the
	// tides above (its parts' joints, overloaded, give one by one below; the
	// core itself then fails at this)
	{
		double lim = structure::LOADFACTOR * structure::SAFETY * structure::CORE_FACTOR * structure::G0;
		double arm = 0.5 * (np < 2 ? size : parts[0].radius);
		if (s0->omega.length2() * arm > lim) {
			char cbuf[96];
			snprintf (cbuf, sizeof (cbuf), "torn apart spinning at %0.1f rad/s", s0->omega.length());
			Destroy (cbuf);
			return;
		}
	}
	// [impl13] the core alone - a vessel of one piece, or one whose other parts have all gone (a
	// pod after its stages were dropped): no joint at the core to break, so nothing ever broke it
	// (the acceptance playtest's pod hit the ground at 5.5 km/s and bounced on). It breaks up when
	// its own acceleration passes what its joints would have withstood (as the tides' limit above)
	{
		bool joint = false;
		for (size_t j = 1; j < np; j++) if (!PartLost ((int)j) && parts[j].parent == 0 && parts[j].strength > 0.0) { joint = true; break; }
		if (!joint) {
			Vector Fa, Fc;
			for (size_t j = 0; j < np; j++) Fa += part_F[j] + part_Fc[j], Fc += part_Fc[j]; // (all: as the step's motion below)
			double acc = Fa.length() / mass;
			double lim = structure::LOADFACTOR * structure::SAFETY * structure::CORE_FACTOR * structure::G0;
			if (acc > lim) {
				Destroy (ImpactWords (acc / structure::G0, Fc.length() > 0.5 * Fa.length(), 0.0, nullptr, 0.0).c_str());
				return;
			}
			if (np < 2) return;
		}
	}
	if (np < 2) return;

	// the motion of the step (without gravity), from the forces on the parts
	Vector F;
	for (size_t j = 0; j < np; j++) F += part_F[j] + part_Fc[j];
	Vector a (F / mass);
	Vector I (pmi * mass);
	Vector tau (Amom + contact_tau);
	Vector alpha (tau.x / I.x, tau.y / I.y, tau.z / I.z);
	const Vector &w = s0->omega;
	if (StackBreak::AttachmentLoads (this, a, alpha, w)) { // (its payloads: torn loose when overloaded - and what struck one no longer moves the vessel)
		F.Set (0,0,0);
		for (size_t j = 0; j < np; j++) F += part_F[j] + part_Fc[j];
		a = F / mass, tau = Amom + contact_tau;
		alpha.Set (tau.x / (pmi.x * mass), tau.y / (pmi.y * mass), tau.z / (pmi.z * mass));
	}
	double mextra = mass - StructMass(); // (propellant and payloads: at the core)

	// the load of each joint: what accelerates the parts beyond it beyond
	// the forces acting on them
	std::vector<Vector> L (np);
	for (size_t j = np; j-- > 0; ) {
		if (PartLost ((int)j)) continue;
		const structure::Part &p = parts[j];
		Vector r (p.cg - dmg.cg);
		double m = p.mass + (j == 0 ? mextra : 0.0);
		Vector aj (a + crossp (r, alpha) + crossp (crossp (r, w), w));
		L[j] += aj * m - part_F[j] - part_Fc[j];
		if (p.parent >= 0) L[p.parent] += L[j];
	}
	// A joint passes on at most its strength: what it could not pass on
	// stays with the parts beyond it (the struck part takes the blow; one
	// torn off by an impact flies off with it). Over the whole impulse of
	// the contacts, not the share of it taken as force in the step.
	double hJ = td.SimDT / std::max (contact_sr, 1e-6);
	part_load.assign (np, 0.0f);
	for (size_t j = 1; j < np; j++)
		if (!PartLost ((int)j) && parts[j].strength > 0.0) part_load[j] = (float)(L[j].length() / parts[j].strength);

	// Which joints give. Overloaded joints break, the core's own as any
	// other, the most overloaded first (with those beyond it that are
	// overloaded themselves, the outermost first: pieces of their own).
	// What is left moves then by the forces that still reach it - its own
	// parts' and, from each joint that gave, its strength - and the joints
	// left are loaded anew by that motion: a blow that tears a gear leg off
	// does not decelerate the rest of the vessel as if the leg had held
	// (nor load its wings by that deceleration).
	std::vector<char> cut (np, 0);   // (in a subtree breaking off in this step)
	std::vector<int> brk;            // (the joints breaking, in order)
	std::vector<Vector> brkL (np);   // (the load of each when it gave)
	std::vector<Vector> brkJ (np);   // (the impulse its piece keeps, vessel frame)
	Vector Jstay;                    // (what the joints that gave could not pass on, and their pieces could not take: the rest of the vessel took it)
	double coreLoad = 0.0, coreDesign = 0.0;
	{
		std::vector<Vector> Fp (np), rp (np);
		for (size_t j = 0; j < np; j++) Fp[j] = part_F[j] + part_Fc[j], rp[j] = parts[j].cg - dmg.cg;
		Vector ar (a), alr (alpha);
		std::vector<Vector> Lr (L);
		for (size_t round = 0; round < np; round++) {
			// (the overloaded joints, the outermost first: those further in
			// no longer carry them; and the forces on the parts beyond each)
			std::vector<Vector> Lo (Lr), Fs (np);
			for (size_t j = np; j-- > 0; ) {
				if (PartLost ((int)j) || cut[j]) continue;
				Fs[j] += Fp[j];
				if (parts[j].parent >= 0) Fs[parts[j].parent] += Fs[j];
			}
			std::vector<char> over (np, 0), take (np, 0);
			int pick = -1;
			double most = 1.0;
			bool struck = false;
			for (size_t j = np; j-- > 1; ) {
				if (PartLost ((int)j) || cut[j] || parts[j].strength <= 0.0) continue;
				double r = Lo[j].length() / parts[j].strength;
				if (r <= 1.0) continue;
				over[j] = 1;
				for (int k = parts[j].parent; k >= 0; k = parts[k].parent) Lo[k] -= Lo[j], Fs[k] -= Fs[j];
				if (r > most) most = r, pick = (int)j;
				// (struck: the forces on its parts alone are more than the
				// joint can pass on - it gives whatever the others do)
				if (Fs[j].length() > parts[j].strength) take[j] = 1, struck = true;
			}
			if (pick < 0) break;
			// (the joints struck give together; else the most overloaded
			// alone - loaded by the motion of the whole, which changes as
			// parts go; and with each, the overloaded ones beyond it)
			if (!struck) take[pick] = 1;
			for (size_t j = 1; j < np; j++)
				if (!PartLost ((int)j) && !cut[j] && parts[j].parent >= 0 && take[parts[j].parent] > 0) take[j] = 2;
			for (size_t j = np; j-- > 1; ) {
				if (!take[j]) continue;
				cut[j] = 1;
				if (!over[j]) continue;
				brk.push_back ((int)j);
				brkL[j] = Lo[j];
				part_load[j] = (float)(Lo[j].length() / parts[j].strength);
				// (the impulse the joint did not pass on stays with its piece -
				// bounded by what the parts beyond it touched: the piece is
				// stopped by it at most; the rest of it stays with the vessel)
				Vector Jx (-Lo[j] * ((1.0 - parts[j].strength / Lo[j].length()) * hJ));
				std::vector<int> sub (1, (int)j);
				for (size_t i = 0; i < sub.size(); i++)
					for (int c : parts[sub[i]].children)
						if (!PartLost (c) && std::find (brk.begin(), brk.end(), c) == brk.end()) sub.push_back (c);
				double m = 0.0;
				for (int k : sub) m += parts[k].mass;
				const StateVectors &s = (g_bStateUpdate && s1 && s1 != s0) ? *s1 : *s0;
				brkJ[j] = tmul (s.R, BoundKept (sub, mul (s.R, Jx) / m)) * m;
				Jstay += Jx - brkJ[j];
			}
			// (what is left: the forces that reach it, its mass, its inertia;
			// the parts' moments of inertia as point masses and spheres, the
			// vessel's scaled by the share of it left)
			Vector Fr, taur (Amom + contact_tau), Ia, Ik;
			double Mr = mass;
			for (size_t j = 0; j < np; j++) {
				if (PartLost ((int)j)) continue;
				const Vector &r = rp[j];
				double m = parts[j].mass + (j == 0 ? mextra : 0.0), s2 = 0.4 * parts[j].radius * parts[j].radius;
				Vector Ij (m * (r.y*r.y + r.z*r.z + s2), m * (r.x*r.x + r.z*r.z + s2), m * (r.x*r.x + r.y*r.y + s2));
				Ia += Ij;
				if (!cut[j]) { Fr += Fp[j], Ik += Ij; continue; }
				Mr -= m;
				taur -= crossp (part_F[j], r) + (j < part_tc.size() ? part_tc[j] : Vector (0,0,0));
				int pj = parts[j].parent;
				if (pj >= 0 && !cut[pj] && brkL[j].length() > 0.0) { // (a joint that gave: its strength, on the part it hung from, between the two)
					Vector T (-brkL[j] * std::min (1.0, parts[j].strength / brkL[j].length()));
					Fr += T, taur += crossp (T, (r + rp[pj]) * 0.5);
				}
			}
			Mr = std::max (Mr, 1e-3 * mass);
			Vector Ir (I.x * Ik.x / std::max (Ia.x, 1e-9), I.y * Ik.y / std::max (Ia.y, 1e-9), I.z * Ik.z / std::max (Ia.z, 1e-9));
			Ir.x = std::max (Ir.x, 1e-3 * I.x), Ir.y = std::max (Ir.y, 1e-3 * I.y), Ir.z = std::max (Ir.z, 1e-3 * I.z);
			ar = Fr / Mr;
			alr = Vector (taur.x / Ir.x, taur.y / Ir.y, taur.z / Ir.z);
			// (the joints left, loaded by that motion)
			for (size_t j = 0; j < np; j++) Lr[j] = Vector (0,0,0);
			for (size_t j = np; j-- > 0; ) {
				if (PartLost ((int)j) || cut[j]) continue;
				const structure::Part &p = parts[j];
				double m = p.mass + (j == 0 ? mextra : 0.0);
				Vector aj (ar + crossp (rp[j], alr) + crossp (crossp (rp[j], w), w));
				Lr[j] += aj * m - Fp[j];
				if (p.parent >= 0) Lr[p.parent] += Lr[j];
			}
			for (size_t j = 1; j < np; j++)
				if (!PartLost ((int)j) && !cut[j] && parts[j].strength > 0.0) part_load[j] = (float)(Lr[j].length() / parts[j].strength);
		}

		// The core itself fails when the forces put into it - those on the
		// core part (contacts where it touches, thrust, air), each joint's
		// (one that gave, at its strength) and its own inertia (its
		// structure, the propellant and payload it holds), in balance -
		// exceed CORE_FACTOR times what it is built to carry: its share of
		// the design load factor and the strengths of the joints it holds.
		// (Half the sum of the forces' magnitudes: two equal forces pulling
		// it apart load it with one of them. A joint passes on at most its
		// strength: what reaches the core through its joints is bounded; a
		// blow on the core itself - its belly on the ground, a ship
		// striking it - is not, nor is one the pieces broken off could not
		// carry off: a ship's nose crushed against another's at speed, the
		// rest of it stopped all the same, over the time of the contacts.)
		Vector F0 (Fp[0] + Jstay / hJ), T;
		double Tabs = 0.0;
		coreDesign = sm.LoadFactor() * sm.Safety() * structure::G0 * (parts[0].mass + mextra);
		for (size_t j = 1; j < np; j++) {
			if (PartLost ((int)j) || parts[j].parent != 0) continue;
			Vector Tj (cut[j] ? brkL[j] : Lr[j]);
			double l = Tj.length();
			if (parts[j].strength > 0.0) {
				if (l > parts[j].strength) Tj *= parts[j].strength / l;
				// ([parts] a given weak link: the core's side of it is built for
				// the load it was designed for)
				coreDesign += std::max (parts[j].strength, parts[j].coreRef);
			} else coreDesign += sm.LoadFactor() * sm.Safety() * structure::G0 * parts[j].subtreeMass;
			T -= Tj, Tabs += Tj.length();
		}
		coreLoad = 0.5 * (F0.length() + Tabs + (F0 + T).length());
		part_load[0] = (float)(coreLoad / (structure::CORE_FACTOR * coreDesign));
	}
	double g = a.length() / structure::G0;
	if (part_load[0] > 1.0f) {
		// (all apart: each part keeps the forces on itself alone)
		break_J.assign (np, Vector (0,0,0));
		for (size_t j = 0; j < np; j++) {
			if (PartLost ((int)j)) continue;
			const structure::Part &p = parts[j];
			Vector r (p.cg - dmg.cg);
			double m = p.mass + (j == 0 ? mextra : 0.0);
			Vector aj (a + crossp (r, alpha) + crossp (crossp (r, w), w));
			break_J[j] = (part_F[j] + part_Fc[j] - aj * m) * hJ;
		}
		// (bounded: none pushed beyond what it hit, or back beyond where it
		// was; what is taken off one way is taken off the other way too)
		const StateVectors &s = (g_bStateUpdate && s1 && s1 != s0) ? *s1 : *s0;
		std::vector<Vector> dv (np);
		Vector S;
		for (size_t j = 0; j < np; j++) {
			if (PartLost ((int)j)) continue;
			double m = parts[j].mass + (j == 0 ? mextra : 0.0);
			dv[j] = BoundKept (std::vector<int> (1, (int)j), mul (s.R, break_J[j]) / m);
			S += dv[j] * m;
		}
		if (S.length() > 0.0) {
			Vector u (S.unit());
			double pos = 0.0, neg = 0.0;
			for (size_t j = 0; j < np; j++) {
				if (PartLost ((int)j)) continue;
				double m = parts[j].mass + (j == 0 ? mextra : 0.0), x = dotp (dv[j], u) * m;
				if (x > 0.0) pos += x; else neg -= x;
			}
			double f = pos > 0.0 ? std::min (1.0, neg / pos) : 1.0;
			for (size_t j = 0; j < np; j++)
				if (dotp (dv[j], u) > 0.0) dv[j] *= f;
			// (what is left over, across that direction, shared by all by
			// mass: the core, the last piece, would take it otherwise)
			Vector R;
			double Mt = 0.0;
			for (size_t j = 0; j < np; j++) {
				if (PartLost ((int)j)) continue;
				double m = parts[j].mass + (j == 0 ? mextra : 0.0);
				R += dv[j] * m, Mt += m;
			}
			if (Mt > 0.0)
				for (size_t j = 0; j < np; j++)
					if (!PartLost ((int)j)) dv[j] -= R / Mt;
		}
		for (size_t j = 0; j < np; j++)
			if (!PartLost ((int)j)) break_J[j] = tmul (s.R, dv[j]) * (parts[j].mass + (j == 0 ? mextra : 0.0));
		// (a blow - another vessel, a building - named by its closing speed: the
		// vessel as a whole hardly accelerates when a small part of it is hit)
		double hit = 0.0;
		for (double v : part_hit) hit = std::max (hit, v);
		// [impl13] (by what did it: the ground - most of the force the contacts' - not the joint that
		// gave: "broke up at 3165 g (parachute overloaded 3.6x)" was a pod hitting the ground)
		Vector Fa, Fc;
		for (size_t j = 0; j < np; j++) Fa += part_F[j] + part_Fc[j], Fc += part_Fc[j];
		Destroy (ImpactWords (g, Fc.length() > 0.5 * Fa.length(), hit, parts[0].name.c_str(), coreLoad / coreDesign).c_str());
		break_J.clear ();
		return;
	}
	// the joints that gave break: their parts fly off, pieces of their own
	const double ms0 = StructMass(), prop = std::max (mass - ms0 - payload_mass, 0.0);
	std::vector<Debris*> off;
	BreaksAhead (std::vector<int> (brk.begin(), brk.end()));
	for (int jb : brk) {
		size_t j = (size_t)jb;
		if (PartLost (jb)) continue;
		char cbuf[256], title[128];
		double hit = j < part_hit.size() ? part_hit[j] : 0.0;
		bool blow = hit > HIT_REPORT_SPEED && g < 10.0;
		if (blow) sprintf (cbuf, "%s: %s broke off in an impact at %0.1f m/s", name.c_str(), parts[j].name.c_str(), hit);
		else sprintf (cbuf, "%s: %s broke off at %0.1f g", name.c_str(), parts[j].name.c_str(), g);
		if (this == g_focusobj) {
			snprintf (title, sizeof (title), "%s broke off", parts[j].name.c_str());
			title[0] = (char)toupper ((unsigned char)title[0]);
			if (blow) snprintf (cbuf, sizeof (cbuf), "%s, in an impact at %0.1f m/s", name.c_str(), hit);
			else snprintf (cbuf, sizeof (cbuf), "%s, under %0.1f g", name.c_str(), g);
			flightevent::Post (flightevent::WARNING, title, cbuf);
			if (audio::System *as = g_pOrbiter->Audio ()) as->Event (this, audio::Callouts::EV_PART_LOST);
		} else LOGOUT ("%s", cbuf);
		const Vector &Jx = brkJ[j]; // (the impulse the joint did not pass on, as its piece can take it)
		last_debris = nullptr;
		BreakPart ((int)j, 0.5);
		if (last_debris) {
			if (j < part_temp.size()) last_debris->SetTemp (part_temp[j]);
			KeepImpulse (last_debris, Jx);
			off.push_back (last_debris);
		}
	}
	// a blow that tears off a large part of it at once opens its tanks: some of
	// its propellant burns with those pieces (seen and heard only: its own mass
	// stays; what burned so is left out when it is destroyed. A ship breaking
	// up on the sea lost its parts blow by blow, whole to the last of them, and
	// never burned)
	double moff = 0.0;
	for (Debris *d : off) moff += d->Mass();
	if (g > 15.0 && moff > 0.25 * ms0 && prop_spilt < 0.5) {
		double f = 0.6 * prop * (1.0 - prop_spilt);
		prop_spilt = 1.0 - (1.0 - prop_spilt) * 0.4;
		for (Debris *d : off) {
			double fd = f * d->Mass() / moff;
			if (fd > 1.0) d->Ignite (fd, std::clamp (4.0 + 0.02 * fd, 4.0, 60.0));
		}
		if (audio::System *as = g_pOrbiter->Audio ()) as->Explosion (this, f);
	}
	skin_left.clear ();
}

Vector Vessel::BoundKept (const std::vector<int> &ps, const Vector &dv) const
{
	// velocity change dv (global) of parts ps breaking loose, on top of the
	// vessel's after the step: not beyond its velocity before the step, or
	// that of what they touched (they are stopped by it at most, and push
	// it at most up to their own speed)
	double d = dv.length();
	if (d <= 0.0) return dv;
	Vector u (dv / d);
	const StateVectors &s = (g_bStateUpdate && s1 && s1 != s0) ? *s1 : *s0;
	double v = dotp (s.vel, u), lim = std::max (dotp (vel_pre, u), v);
	for (int k : ps)
		if (k < (int)part_jx.size() && part_jx[k] > 0.0)
			lim = std::max (lim, dotp (part_vx[k] / part_jx[k], u));
	return u * std::min (d, std::max (lim - v, 0.0));
}

void Vessel::KeepImpulse (Debris *d, const Vector &J)
{
	// a piece just broken off keeps impulse J (vessel frame) it was given
	// as part of the vessel: taken back from what is left (momentum
	// conserved)
	if (!d || (destroyed && !breaking_up)) return;
	const StateVectors &s = (g_bStateUpdate && s1 && s1 != s0) ? *s1 : *s0;
	Vector Jg (mul (s.R, J));
	d->AddVelocity (Jg / d->Mass());
	double M = OwnMass();
	if (M > 1e-3) AddVelocity (-Jg / M);
}

double Vessel::LoadFraction () const
{
	double L = 0.0;
	for (size_t j = 0; j < part_load.size(); j++)
		if (!PartLost ((int)j)) L = std::max (L, (double)part_load[j]);
	return L;
}

double Vessel::HeatFraction () const
{
	const structure::Model &sm = Structure();
	if (sm.Indestructible() || sm.MaxTemp() <= 0.0) return 0.0;
	double hot = 0.0;
	for (size_t j = 0; j < part_temp.size() && j < sm.Parts().size(); j++)
		if (!PartLost ((int)j) && sm.MaxTemp ((int)j) > 0.0) hot = std::max (hot, part_temp[j] / sm.MaxTemp ((int)j)); // ([parts] each its own)
	return std::max (hot, HeatPoints().Fraction ());
}

void Vessel::UpdateHeating ()
{
	// A lumped temperature of each part's skin: heated by the
	// stagnation-point flux (Sutton-Graves, 1 m nose radius) over its area
	// facing the flow (a fraction HEAT_SHARE of it on average), cooled by
	// radiation from all its area; semi-implicit (stable at any time step).
	const double KSG = 1.7415e-4;  // [kg^0.5 m^-1] Sutton-Graves constant (air)
	const double HEAT_SHARE = 0.3; // mean flux / stagnation-point flux
	const double SKIN_HEAT = 7.5e3; // [J/(m^2 K)] heat capacity of the skin per area (3 mm of aluminium)
	const double EPS = 0.8;        // emissivity
	const double SIGMA = 5.670374e-8;
	const structure::Model &sm = Structure();
	const std::vector<structure::Part> &parts = sm.Parts();
	size_t np = parts.size();
	double h = td.SimDT;
	if (h <= 0.0 || sm.Indestructible()) return;
	double Ta = (sp.is_in_atm && sp.atmT > 0.0) ? sp.atmT : 4.0; // (the sink)
	if (part_temp.size() != np) part_temp.assign (np, std::max (Ta, 250.0));
	double q = 0.0;
	Vector d;
	if (sp.is_in_atm && sp.atmrho > 0.0 && sp.airspd > 1.0) {
		q = KSG * sqrt (sp.atmrho) * pow (sp.airspd, 3.0);
		d = sp.airvel_ship / sp.airspd;
	}
	heatpoints::Points &hp = HeatPoints ();
	auto followed = [&](size_t j) { // (a part with points on it is as hot as they are, and fails by them: UpdateHeatPoints)
		double T = 0.0;
		for (size_t i = 0; i < hp.Count(); i++)
			for (const std::string &n : hp.At (i).on) if (n == parts[j].name) T = std::max (T, hp.Now (i).temp);
		return T;
	};
	int hottest = -1;
	for (size_t j = 0; j < np; j++) {
		if (PartLost ((int)j)) continue;
		if (!hp.Empty ()) {
			double Tp = followed (j);
			if (Tp > 0.0) { part_temp[j] = Tp; continue; }
		}
		const structure::Part &p = parts[j];
		double A = std::max (p.area, 1e-3);
		double C = A * SKIN_HEAT;
		double Ain = fabs (d.x)*p.proj.x + fabs (d.y)*p.proj.y + fabs (d.z)*p.proj.z;
		double T = part_temp[j];
		double k = EPS * SIGMA * A;
		double dT = h * (HEAT_SHARE*q*Ain - k*(T*T*T*T - Ta*Ta*Ta*Ta)) / C / (1.0 + h*4.0*k*T*T*T / C);
		part_temp[j] = std::max (T + dT, std::min (Ta, T));
		if (part_temp[j] > sm.MaxTemp ((int)j) && (hottest < 0 || part_temp[j] > part_temp[hottest])) hottest = (int)j;
	}
	if (hottest >= 0) BurnOff (hottest, part_temp[hottest], nullptr);
}

void Vessel::BurnOff (int part, double temp, const char *where)
{
	// a part fails by heat (where: at this point of its skin)
	const std::vector<structure::Part> &parts = Structure().Parts();
	char cbuf[256], title[128];
	if (part == 0) {
		if (where) snprintf (cbuf, sizeof (cbuf), "burned up (%s, %0.0f K)", where, temp);
		else snprintf (cbuf, sizeof (cbuf), "burned up (%0.0f K)", temp);
		Destroy (cbuf);
		return;
	}
	if (this == g_focusobj) {
		snprintf (title, sizeof (title), "%s burned off", parts[part].name.c_str());
		title[0] = (char)toupper ((unsigned char)title[0]);
		snprintf (cbuf, sizeof (cbuf), "%s, at %0.0f K", name.c_str(), temp);
		flightevent::Post (flightevent::WARNING, title, cbuf);
		if (audio::System *as = g_pOrbiter->Audio ()) as->Event (this, audio::Callouts::EV_HEAT_DAMAGE);
	} else LOGOUT ("%s: %s burned off (%0.0f K)", name.c_str(), parts[part].name.c_str(), temp);
	last_debris = nullptr;
	BreakPart (part, 0.5);
	if (last_debris) {
		last_debris->SetTemp (temp);
		last_debris->Ignite (0.0, 3.0);
	}
}

heatpoints::Points &Vessel::HeatPoints () const
{
	if (!heat_read) {
		heat_read = true;
		heat_points.Set (structure::ReadClassConfig (classname).heat);
	}
	return heat_points;
}

void Vessel::UpdateHeatPoints ()
{
	heatpoints::Points &hp = HeatPoints ();
	if (hp.Empty () || td.SimDT <= 0.0) return;
	heatpoints::Flow f;
	if (sp.is_in_atm) {
		f.rho = std::max (sp.atmrho, 0.0), f.atmTemp = std::max (sp.atmT, 0.0), f.speed = sp.airspd;
		if (sp.airspd > 1.0) f.dir = sp.airvel_ship / sp.airspd;
	}
	bool any = false;
	for (char l : part_lost) any = any || l;
	const bool burns = structure::DamageEnabled () && !supervessel && !attach;
	auto part = [&](const std::string &n) {
		const std::vector<structure::Part> &parts = Structure().Parts();
		for (size_t j = 0; j < parts.size(); j++) if (parts[j].name == n) return (int)j;
		return -1;
	};
	int i = hp.Step (td.SimDT, f, [&](const std::string &n) { return any && PartLost (part (n)); }, burns);
	if (i < 0) return;
	const heatpoints::Point p = hp.At (i);
	const double T = hp.Now (i).temp;
	LOGOUT ("%s: %s burnt through (%0.0f K)", name.c_str(), p.name.c_str(), T);
	if (p.on.empty ()) {
		if (this == g_focusobj) {
			char title[128], cbuf[256];
			snprintf (title, sizeof (title), "%s burnt through", p.name.c_str());
			title[0] = (char)toupper ((unsigned char)title[0]);
			snprintf (cbuf, sizeof (cbuf), "%s, at %0.0f K", name.c_str(), T);
			flightevent::Post (flightevent::WARNING, title, cbuf);
			if (audio::System *as = g_pOrbiter->Audio ()) as->Event (this, audio::Callouts::EV_HEAT_DAMAGE);
		}
		return;
	}
	for (const std::string &n : p.on) {
		int j = part (n);
		if (j < 0 || destroyed || PartLost (j)) continue;
		BurnOff (j, T, p.name.c_str());
	}
}

void Vessel::ApplySavedDamage ()
{
	if (saved_lost.empty() && saved_lost_names.empty() && !saved_destroyed) return;
	const std::vector<structure::Part> &parts = Structure().Parts();
	if (!saved_lost_names.empty()) { // [parts] PART_LOST <id>: by name, whatever the number of parts
		for (const std::string &n : saved_lost_names) {
			int j = structure_.PartNamed (n);
			if (j > 0) saved_lost.push_back (j);
			else LOGOUT_WARN ("%s: PART_LOST %s: %s", name.c_str(), n.c_str(), j == 0 ? "the root part is not lost alone (DESTROYED): ignored" : "no such part: ignored");
		}
		saved_lost_names.clear();
		saved_nparts = parts.size();
	}
	if (saved_nparts != parts.size()) {
		LOGOUT_WARN ("%s: the damage in the scenario is for %d parts, the vessel has %d: ignored", name.c_str(), (int)saved_nparts, (int)parts.size());
	} else {
		silent_break = true;
		std::sort (saved_lost.rbegin(), saved_lost.rend()); // (the outermost first: one part each)
		for (int j : saved_lost)
			if (j > 0 && j < (int)parts.size()) BreakPart (j, 0.0);
		if (saved_destroyed) {
			breaking_up = true;
			BreakPart (0, 0.0);
			breaking_up = false;
			destroyed = true;
			water = WaterState (); // (its pieces are in the water now, not it)
			enablefocus = false;
			destroyed_t = -1e10; // (not in the replay)
		}
		silent_break = false;
	}
	saved_lost.clear();
	saved_destroyed = false;
}

void Vessel::Destroy (const char *reason)
{
	if (destroyed || supervessel || attach) return;
	if (warpdrive) warpdrive->Drop ();
	StackBreak::ParentDestroyed (this, reason); // (its payloads let go: StackBreak.h)
	const std::vector<structure::Part> &parts = Structure().Parts();
	if (part_lost.size() != parts.size()) part_lost.assign (parts.size(), 0);
	destroyed = true;
	// (its pieces are in the water now, not it: the state it had when it
	// broke up would stay - wet, at a place it no longer is)
	water = WaterState ();
	destroy_reason = reason ? reason : "";
	char cbuf[256];
	sprintf (cbuf, "%s was destroyed: %s.", name.c_str(), reason);
	LOGOUT ("%s", cbuf);
	// every part a piece of its own, flying apart; then the core. The
	// propellant left burns in them (shared out by mass: the fireball)
	double fuel = (mass - StructMass() - payload_mass) * (1.0 - prop_spilt), mleft = std::max (StructMass(), 1.0);
	if (audio::System *as = g_pOrbiter->Audio ()) {
		// (a crash: struck - the ground, a vessel, a building - within the
		// last moments; its speed then, against what it hit)
		if (td.SimT1 - touched_t < CRASH_CONTACT_T) {
			double hit = 0.0;
			for (double v : part_hit) hit = std::max (hit, v);
			double speed = std::max (hit, sp.groundspd);
			as->Crash (this, speed, mass, 0.5 * mass * speed * speed);
		}
		as->Explosion (this, std::max (fuel, 0.0)); // (the blast)
	}
	const double mass0 = mass;   // (its mass whole: the pieces take it)
	piece_prep->Need (WreckPieces ());
	{
		std::vector<int> all;
		for (size_t j = parts.size(); j-- > 0; ) all.push_back ((int)j);
		BreaksAhead (all);
	}
	breaking_up = true;
	double mmax = 0.0;
	const Vector vstart (((g_bStateUpdate && s1 && s1 != s0) ? s1 : s0)->vel);
	for (size_t j = parts.size(); j-- > 0; ) {
		if (part_lost[j]) continue;
		last_debris = nullptr;
		// (the pieces' velocities from the vessel's before it broke up: what is
		// left of it has moved on as the pieces took their impulses)
		const StateVectors &sv = (g_bStateUpdate && s1 && s1 != s0) ? *s1 : *s0;
		Vector drift (sv.vel - vstart);
		BreakPart ((int)j, j ? 2.0 : 0.0);
		if (!last_debris) continue;
		if (j < break_J.size() && j > 0) KeepImpulse (last_debris, break_J[j] - tmul (sv.R, drift) * last_debris->Mass());
		if (last_debris->Mass() > mmax) mmax = last_debris->Mass(), wreck = last_debris;
		double f = std::max (fuel, 0.0) * last_debris->Mass() / mleft;
		if (f > 1.0) last_debris->Ignite (f, std::clamp (4.0 + 0.02 * f, 4.0, 60.0));
		if ((int)j < (int)part_temp.size()) last_debris->SetTemp (part_temp[j]);
	}
	breaking_up = false;
	skin_left.clear ();
	destroyed_t = td.SimT0;
	// (broken up in flight - torn apart by tides, overloaded - with nothing
	// struck: its structure failing at once, heard as a crash of BREAKUP_V
	// (its parts' own tears were silent while it broke up); out in space its
	// sound goes with the wreck)
	if (td.SimT1 - touched_t >= CRASH_CONTACT_T)
		if (audio::System *as = g_pOrbiter->Audio ()) {
			const double BREAKUP_V = 20.0;
			as->Crash (this, BREAKUP_V, mass0, 0.5 * mass0 * BREAKUP_V * BREAKUP_V, wreck);
		}

	// (a ghost now; the camera follows the wreck)
	if (this == g_focusobj && wreck) {
		// (a ground observer stays where it stands, watching the wreck; any
		// other view - the cockpit, a chase - backs off to frame it)
		const bool ground = g_camera->IsExternal () && g_camera->GetExtMode () == CAMERA_GROUNDOBSERVER;
		g_pOrbiter->SetView (wreck, 1);
		if (!ground) {
			g_camera->SetTrackMode (CAMERA_FREE); // (horizon level, not tumbling with the piece)
			g_camera->FrameWreck (Size ()); // (back from the fireball, looking down on the debris)
		}
		char title[160], detail[256];
		snprintf (title, sizeof (title), "%s destroyed", name.c_str());
		snprintf (detail, sizeof (detail), "%s", reason);
		detail[0] = (char)toupper ((unsigned char)detail[0]);
		bool other = false; // (a vessel to switch to: the banner offers it)
		for (DWORD i = 0; i < g_psys->nVessel() && !other; i++) {
			const Vessel *v = g_psys->GetVessel (i);
			if (v != this && !v->Destroyed () && v->GetEnableFocus ()) other = true;
		}
		std::string key = g_pOrbiter->Controls ().Key ("ships");
		if (other) flightevent::Post (flightevent::DANGER, title, detail, key.c_str(), "Switch ship");
		else flightevent::Post (flightevent::DANGER, title, detail, "Esc", "Restart or load save"); // (the flight menu, as "flight over")
	}
}

void Vessel::FollowWreck ()
{
	// (the ghost of a destroyed vessel moves with the largest piece of its
	// wreck: what the focus vessel's instruments show)
	if (wreck && (!g_psys->isDebris (wreck) || wreck->Diverged ())) wreck = nullptr;
	if (!wreck) { // (e.g. read from a scenario: the largest piece of it)
		for (size_t i = 0; i < g_psys->nDebris(); i++) {
			Debris *d = g_psys->GetDebris (i);
			if (d->Source() == name && !d->Diverged () && (!wreck || d->Mass() > wreck->Mass())) wreck = d;
		}
	}
	s1->Set (*s0);
	if (wreck) { // (the wreck's state at the start of the step, moved over it: its new state is not known yet)
		s1->vel.Set (wreck->GVel());
		s1->pos.Set (wreck->GPos() + s1->vel * td.SimDT);
	}
	rpos_base = s1->pos, rpos_add.Set (0,0,0);
	rvel_base = s1->vel, rvel_add.Set (0,0,0);
	s1->omega.Set (0,0,0);
	if (cbody) {
		cpos = s1->pos - cbody->s1->pos;
		cvel = s1->vel - cbody->s1->vel;
	}
	el_valid = false;
}

void Vessel::UpdateDamageEffects ()
{
	// the planform (projections along x, y, z) left, and the shift of its centre
	const std::vector<structure::Part> &parts = structure_.Parts();
	Vector tot, left, ct[3], cl[3];
	for (size_t i = 0; i < parts.size(); i++) {
		const structure::Part &p = parts[i];
		for (int j = 0; j < 3; j++) {
			tot.data[j] += p.proj.data[j], ct[j] += p.projc[j] * p.proj.data[j];
			if (!PartLost ((int)i)) left.data[j] += p.proj.data[j], cl[j] += p.projc[j] * p.proj.data[j];
		}
	}
	Vector shift[3];
	for (int j = 0; j < 3; j++) {
		dmg.cs.data[j] = tot.data[j] > 0.0 ? left.data[j] / tot.data[j] : 1.0;
		if (tot.data[j] > 0.0 && left.data[j] > 0.0) {
			shift[j] = cl[j] / left.data[j] - ct[j] / tot.data[j];
			shift[j].data[j] = 0.0; // (in the plane)
		}
	}
	dmg.liftV = dmg.cs.y, dmg.refV = shift[1]; // (lift along y: the planform in the xz plane)
	dmg.liftH = dmg.cs.x, dmg.refH = shift[0]; // (side force along x: the yz plane)
}

void Vessel::RecordModuleForce (const Vector &F, const Vector &r)
{
	if (part_F.empty () || !part_lost.empty ()) return; // (damage model off, or the structure frozen)
	const structure::Model &sm = Structure ();
	int part = sm.PartAt (r);
	if (part <= 0) return; // (at the core: no joint carries it)
	if (module_force.size () != sm.Parts ().size ()) module_force.assign (sm.Parts ().size (), {0,0,0,0,0,0});
	for (int k = 0; k < 6; k++) {
		double f = (k % 2 ? -1.0 : 1.0) * F.data[k/2];
		if (f > module_force[part][k] * 1.01 + 0.1) module_force[part][k] = f, module_force_risen = true;
	}
}

bool Vessel::ForceOnLostPart (const Vector &r) const
{
	if (part_lost.empty ()) return false;
	int part = structure_.PartAt (r);
	return part > 0 && PartLost (part);
}

bool Vessel::PartLost (int part) const
{
	return part >= 0 && part < (int)part_lost.size() && part_lost[part];
}

DWORD Vessel::AddCollisionHull (const VECTOR3 *pt, DWORD npt)
{
	if (!hulls_custom) custom_hulls.clear();
	hulls_custom = true;
	hulls_valid = false;
	std::vector<Vector> p;
	for (DWORD i = 0; i < npt; i++) p.push_back (MakeVector (pt[i]));
	if (p.empty()) p.push_back (Vector(0,0,0));
	custom_hulls.push_back (collision::MakeHull (p));
	return (DWORD)custom_hulls.size() - 1;
}

void Vessel::SetCustomHulls (bool custom)
{
	hulls_custom = custom;
	custom_hulls.clear();
	hulls_valid = false;
}

double Vessel::CollisionRadius () const
{
	if (destroyed) return -1.0;
	double r = Hulls().empty() ? -1.0 : hull_bound;
	for (DWORD j = 0; j < ncattach; j++) { // (attached payloads)
		const Vessel *c = cattach[j]->mate;
		if (!c) continue;
		double rc = c->CollisionRadius();
		if (rc >= 0.0) r = std::max (r, c->attach_rpos.length() + rc);
	}
	return r;
}

void Vessel::CollectHulls (const StateVectors &s, std::vector<collision::HullRef> &hl) const
{
	const std::vector<collision::Hull> &hulls = Hulls();
	for (size_t i = 0; i < hulls.size(); i++) {
		if (!part_lost.empty() && PartLost (structure_.PartOfHull ((int)i))) continue; // (broken off)
		hl.push_back ({&hulls[i], s.R, s.pos});
	}
	// attached payloads: part of this body
	for (DWORD j = 0; j < ncattach; j++) {
		const Vessel *c = cattach[j]->mate;
		if (!c) continue;
		StateVectors sc;
		sc.pos = s.pos + mul (s.R, c->attach_rpos);
		sc.R.Set (s.R);
		sc.R.postmul (c->attach_rrot);
		const size_t own = hl.size ();
		c->CollectHulls (sc, hl);
		for (size_t k = own; k < hl.size (); k++) hl[k].aboard = c;
	}
}

void Vessel::CollectFreePorts (const StateVectors &s, std::vector<collision::Port> &ports) const
{
	// (a port that does not capture - auto capture off, e.g. a definition's
	// closed nose cone - is solid: no docking clearance about it)
	for (DWORD i = 0; i < ndock; i++)
		if (!dock[i]->mate && !PortLost (i) && dock[i]->autodock) ports.push_back (PortState (s, i));
}

void Vessel::DockRefused (DWORD port, Vessel *mate, DWORD mateport, int reason, double value, double limit)
{
	// notify the vessel module
	if (modIntf.v->Version() >= 2) {
		DOCKREFUSEDINFO info = { (OBJHANDLE)mate, mateport, reason, value, limit };
		((VESSEL3*)modIntf.v)->clbkGeneric (VMSG_DOCKREFUSED, (int)port, &info);
	}
	// tell the user
	char cbuf[256];
	switch (reason) {
	case DOCKREFUSED_SPEED:
		sprintf (cbuf, "closing at %0.2f m/s (limit %0.2f)", value, limit);
		break;
	case DOCKREFUSED_APPROACH:
		sprintf (cbuf, "misaligned by %0.1f\xC2\xB0 (limit %0.1f\xC2\xB0)", value*DEG, limit*DEG);
		break;
	case DOCKREFUSED_ROLL:
		sprintf (cbuf, "rolled by %0.1f\xC2\xB0 (limit %0.1f\xC2\xB0)", value*DEG, limit*DEG);
		break;
	default:
		sprintf (cbuf, "%0.2f m off axis", value);
		break;
	}
	LOGOUT ("%s: docking with %s refused: %s", name.c_str(), mate->Name(), cbuf); // (Tests/DockingTest counts these)
	if (this == g_focusobj) {
		char detail[384];
		snprintf (detail, sizeof (detail), "%s to %s: %s", name.c_str(), mate->Name(), cbuf);
		flightevent::Post (flightevent::WARNING, "Docking refused", detail);
		if (audio::System *as = g_pOrbiter->Audio ()) as->Event (this, audio::Callouts::EV_DOCK_REFUSED);
	}
}

collision::Port Vessel::PortState (const StateVectors &s, DWORD i) const
{
	return { s.pos + mul (s.R, dock[i]->ref), mul (s.R, dock[i]->dir), mul (s.R, dock[i]->rot),
		s.vel + mul (s.R, crossp (dock[i]->ref, s.omega)) };
}

void Vessel::ContactStateChanged ()
{
	if (proxybody) UpdateSurfParams();
	if (cbody) {
		cpos = s1->pos - cbody->s1->pos;
		cvel = s1->vel - cbody->s1->vel;
	}
	el_valid = false;
	UpdateAttachments();
}

void Vessel::WakeFromContact ()
{
	bForceActive = true; // (switches to free flight in the next update)
}

// =======================================================================
// vessel state update

void Vessel::Update (bool force)
{
	// if the vessel is part of a composite structure or passively attached
	// to a parent vessel, its state is updated by the composite or parent
	if (attach)
		return;

	if (destroyed) { FollowWreck (); return; }

	int i;
	relStep = false;

	if (fstatus == FLIGHTSTATUS_FREEFLIGHT) {

		if (!supervessel) {
			if (bFRplayback) {
				FRecorder_Play();          // update from playback stream
				if (warpdrive) warpdrive->Played (s1->pos - s0->pos - s1->vel * td.SimDT, td.SimDT);
			} else if (Carried ()) {
				s1->Set (*s0);
				warpdrive->Carry (*s1);
				rpos_base = s1->pos, rpos_add.Set (0,0,0);
				rvel_base = s1->vel, rvel_add.Set (0,0,0);
				acc.Set (0,0,0), arot.Set (0,0,0);
				el_valid = bOrbitStabilised = false;
				Body::Update (force);
			} else {
				RigidBody::Update (force); // standard dynamic update
				if (warpdrive && warpdrive->Now () == warpflight::TURN) warpdrive->Turn (*s1), arot.Set (0,0,0);
			}
		}

	} else if (fstatus == FLIGHTSTATUS_LANDED) {

		// simplified state update for idle vessels
		proxyplanet->LocalToGlobal_t1 (sp.ploc, s1->pos);
		double vground = Pi2 * proxyplanet->Size() * sp.clat / proxyplanet->RotT();
		s1->vel.Set (-vground*sp.slng, 0.0, vground*sp.clng);
		s1->vel.Set (mul (proxyplanet->s1->R, s1->vel) + proxyplanet->s1->vel);
		s1->R.Set (land_rot);
		s1->R.premul (proxyplanet->s1->R);
		s1->Q.Set (s1->R);
		acc = proxyplanet->Acceleration() + (proxyplanet->s1->pos-s1->pos) * (vground * Pi2/(proxyplanet->Size()*proxyplanet->RotT()));
		el_valid = false;
		FollowSwell ();

		if (bForceActive && !standHold) { // [stages] (held on a launch stand: it stays)
			water.afloat = false;
			// switch to freeflight whenever the user engages engines
			fstatus = FLIGHTSTATUS_FREEFLIGHT;
			LandingTest.testing = false;

			// this needs thinking
			if (proxybase) proxybase->ReportTakeoff (this);
			if (lstatus == 3 || lstatus == 5) lstatus = 1;

			// need to synchronise state vectors - DO WE NEED THIS?
			rpos_base = s1->pos; rpos_add.Set (0,0,0);
			s1->vel += rvel_add; // MS-071005: rvel_add included to fix "stuck at latitude 90" bug
			rvel_base = s1->vel; rvel_add.Set (0,0,0);
			s1->omega.Set (0,0,0);
		}

		//if (bFRplayback)
		//	FRecorder_Play();

	} else { // should not get here
	}

	// the drive cut off within the step
	if (reldrive.until > 0.0 && td.SimT1 >= reldrive.until) reldrive.on = false, reldrive.until = 0.0;

	// the clock carried along (a relativistic step has run it)
	if (!relStep)
		clockOfs1 = clockOfs + relativity::ClockRateMinus1 (s1->vel.length2(), Potential (s1->pos)) * td.SimDT;

	// update surface parameters
	if (proxybody && fstatus != FLIGHTSTATUS_LANDED)
		UpdateSurfParams();

	if (td.SimT1 > commsT) {

		// update NAV receivers
		if (nnav) UpdateReceiverStatus ();

		// update landing target comms setup
		if (landtgt && proxyplanet) {
			double blng, blat, adist, bdir, dist;
			landtgt->EquPos (blng, blat);
			Orthodome (sp.lng, sp.lat, blng, blat, adist, bdir);
			dist = adist * landtgt->RefPlanet()->Size();
			if (dist > 1e5) lstatus = 0;
			else if (lstatus == 0) {
				lstatus = 1;
			} else if (lstatus == 2) {
				lstatus = landtgt->RequestLanding (this, nport);
			} else if (lstatus == 3) {
				lstatus = landtgt->RequestTakeoff ();
			}
		} else {
			lstatus = 0;
		}
#ifdef UNDEF
		// update docking target comms setup
		if (docktgt) {
			double dist2;
			dist2 = gpos->dist2 (docktgt->GPos());
			if (dist2 > 1e10) dstatus = 0;
			else if (dstatus == 0) {
				dstatus = 1;
			} else if (dstatus == 2) {
				dstatus = docktgt->RequestDocking (this, nport);
			} else if (dstatus == 3) {
				dstatus = docktgt->RequestUndock ();
			}
		} else {
			dstatus = 0;
		}
#endif
		commsT = td.SimT1 + 2.0 + rand1()*4;
	}

	// state vectors w.r.t. reference body
	cpos = s1->pos - cbody->s1->pos;
 	cvel = s1->vel - cbody->s1->vel;

	// module interface calls
	if (hVis && animcount) {
		if (modIntf.v->Version() >= 1)
			((VESSEL2*)modIntf.v)->clbkAnimate (td.SimT1);
	}

	StepRumble ();

	Flin.Set (Flin_add);    // store current linear force
	Amom.Set (Amom_add);    // store current torque
	Flin_add.Set (0,0,0);   // reset linear force
	Amom_add.Set (0,0,0);   // reset angular moments
	//for (i = 0; i < 2; i++) wbrake_override[i] = 0;
	weight_valid = torque_valid = false;
	bForceActive = false;
	UpdateMass(); // register fuel consumption

	// Now update all passively attached child vessels
	UpdateAttachments();
}

void Vessel::UpdatePassive ()
{
	StateVectors *s = (s1 ? s1:s0); // hack - this should really only be called during update phase

	if (!attach) return; // should not happen
	Vessel *prnt = attach->mate;
	AttachmentSpec *pa = attach->mate_attach;
	StateVectors *ps = (s1 ? prnt->s1 : prnt->s0);

	s->pos.Set (mul (ps->R, attach_rpos) + ps->pos);
	rpos_base = s->pos;
	rpos_add.Set (0,0,0);
	s->vel.Set (ps->vel);
	rvel_base = s->vel;
	rvel_add.Set (0,0,0);
	s->R.Set (ps->R);
	s->R.postmul (attach_rrot);
	s->Q.Set (s->R);
	s->omega.Set (tmul (attach_rrot, ps->omega));
	acc.Set (prnt->acc);
	clockOfs1 = prnt->clockOfs1; // (carried along)

	Flin.Set (Flin_add);    // store current linear force
	Amom.Set (Amom_add);    // store current torque
	Flin_add.Set (0,0,0);   // reset linear force
	Amom_add.Set (0,0,0);   // reset angular moments

	proxybody = prnt->proxybody;
	proxyplanet = prnt->proxyplanet;
	fstatus = prnt->fstatus;

	if (proxybody) UpdateSurfParams();
	if (fstatus != FLIGHTSTATUS_LANDED) {
		bSurfaceContact = false;
	}
	UpdateMass(); // register fuel consumption

	// Now recursively update all passively attached child vessels
	UpdateAttachments();
}

void Vessel::UpdateAttachments ()
{
	for (DWORD j = 0; j < ncattach; j++)
		if (cattach[j]->mate) cattach[j]->mate->UpdatePassive ();
}

void Vessel::PostUpdate ()
{
	// Called after all vessels have been updated, but before
	// module clbkPostStep is called for the vessel

	if (destroyed) {
		// (the ghost goes when it is neither the focus vessel nor shown by
		// the instant replay any more)
		Replay *rp = g_pOrbiter->GetReplay();
		if (this != g_focusobj) {
			enablefocus = false; // (not offered as a focus vessel)
			if (!KillPending() && (!rp || rp->Start() > destroyed_t)) RequestDestruct ();
		}
		// (nobody left in its cockpit: no wreck found as it broke up, or read from a scenario so)
		else if (g_camera->IsInternal () && g_camera->Target () == this && !(rp && rp->Active ())) g_pOrbiter->SetView (this, 0);
		return;
	}

	VesselBase::PostUpdate ();
	ReportSplashdown ();

	if (loads_on) {
		UpdateStructuralLoads ();
		if (!destroyed) UpdateHeating ();
	}
	if (!destroyed) UpdateHeatPoints (); // (its skin's temperatures are there to read with the damage model off too)
	if (destroyed) return;
	// (parts broke off in the water: what is left needs its water model in the
	// next step, made while this one's frame is drawn)
	if (water.near && water_model && water_model_gen == hull_gen && water_model_dmg != DamageVersion () && water_ahead_dmg != DamageVersion ()) {
		int moved;
		water_ahead_dmg = DamageVersion ();
		StartWaterAhead (WaterHulls (moved));
	}

	DWORD j, k;

	if (bFRplayback)
		FRecorder_PlayEvent();

	if (fstatus == FLIGHTSTATUS_FREEFLIGHT && td.SimT1 > undock_t+1.0) {

		// check for vessel-vessel docking: all vessels close enough for their
		// docking ports to meet

		if (ndock && !Carried ()) {
			for (DWORD iv = 0; iv < g_psys->nVessel(); iv++) {
				Vessel *v = g_psys->GetVessel(iv);
				if (v == this || !v->ndock || v->proxybody != proxybody || v->Carried ()) continue;
				double dst = s0->pos.dist (v->GPos());
				if (dst > size + v->Size() + 1e3) continue; // not a candidate

				Vector dref;
				for (j = 0; j < ndock; j++) { // loop over my own docks
					if (dock[j]->mate || PortLost (j)) continue; // dock already busy (or broken off)
					collision::Port pj (PortState (*s0, j));
					for (k = 0; k < v->ndock; k++) { // loop over other vessel's docks
						if (v->dock[k]->mate || v->PortLost (k)) continue; // dock already busy
						collision::Port pk (v->PortState (*v->s0, k));
						double d = pj.pos.dist (pk.pos);
						bool closing = dotp (pj.vel - pk.vel, pk.pos - pj.pos) > 0.0;
						if (d < DOCK_REFUSE_DIST && closing && dock[j]->refused != v && dock[j]->autodock && v->dock[k]->autodock) {
							// an approach that cannot capture (too fast or askew: the
							// vessels collide instead): reported once
							double value, limit;
							int refusal = collision::DockCapture (pj, pk, DOCK_REFUSE_OFFSET, &value, &limit);
							if (refusal && refusal != DOCKREFUSED_OFFSET) {
								dock[j]->refused = v;
								dock[j]->refusedPort = (int)k;
								DockRefused (j, v, k, refusal, value, limit);
							}
						} else if (dock[j]->refused == v && dock[j]->refusedPort == (int)k && d > 2.0*DOCK_REFUSE_DIST) {
							dock[j]->refused = 0; // (a new approach: away from the port that refused - not
							dock[j]->refusedPort = -1; // another of a station's ports, far: reported every frame)
						}
						if (d >= MIN_DOCK_DIST) continue;
						// capture only within the speed and alignment limits
						bool capture = !collision::DockCapture (pj, pk, MIN_DOCK_DIST);
						if (dockmode == 0) { // legacy docking mode
							if (dotp (s0->vel - v->GVel(), pj.dir) < -0.01) continue; // moving away from dock
							if (capture && dock[j]->autodock && v->dock[k]->autodock)
								Dock (v, j, k);
						} else { // new docking mode
							if (dotp (pj.vel - pk.vel, pk.pos - pj.pos) >= 0) { // on approach
								dock[j]->pending = (capture ? v : nullptr);
							} else if (dock[j]->pending == v) {
								if (dock[j]->autodock && v->dock[k]->autodock)
									Dock (v, j, k);
							}
						}
					}
				}
				// update information about closest dock in range of our dock 0
				if (closedock.vessel && closedock.vessel->ndock && closedock.dock < closedock.vessel->ndock) {
					dref.Set (tmul (closedock.vessel->GRot(), mul (s0->R, dock[0]->ref) + s0->pos - closedock.vessel->GPos()));
					closedock.dist = dref.dist (closedock.vessel->dock[closedock.dock]->ref);
				} else {
					closedock.dist = 1e50;
				}
				for (k = 0; k < v->ndock; k++) {
					if (v->dock[k]->mate) continue;
					dref.Set (tmul (v->GRot(), mul (s0->R, dock[0]->ref) + s0->pos - v->GPos()));
					double d = dref.dist (v->dock[k]->ref);
					if (d < closedock.dist) {
						closedock.dist = d;
						closedock.vessel = v;
						closedock.dock = k;
					}
				}
			}
		}
	}

	// flight recorder
	if (bFRrecord) FRecorder_Save();
	//else if (bFRplayback) FRecorder_Play();
}

bool Vessel::CheckSurfaceContact () const
{
	if (!proxybody) return false; // sanity check
	if (proxybody->Type() == OBJTP_PLANET && !((const Planet*)proxybody)->HasGround()) return false;
	if (proxybody->Type() == OBJTP_BLACKHOLE) return false; // (no surface)
	if (sp.noGround) return false; // [basebuilder] M7 (a gas giant off its decks)
	double alt = Altitude();
	if (alt > 2.0*size) return false;
	Matrix T (sp.L2H);
	T.tpostmul (proxybody->s0->R);
	T.postmul (s0->R);
	for (DWORD i = 0; i < ntouchdown_vtx; i++) {
		Vector p (mul (T, touchdown_vtx[i].pos));
		if (p.y + alt < 0.0) return true;
	}
	return false;
}

void Vessel::Timejump (double dt, int mode)
{
	if (supervessel && supervessel->GetVessel(0) != this) return;
	// let the supervessel deal with the jump

	if (fstatus == FLIGHTSTATUS_FREEFLIGHT) {

		el->Calculate (cpos, cvel, td.SimT0);
		if (el->PeDist() > cbody->Size()) // orbital
			mode = mode & PROP_ORBITAL;
		else                              // suborbital
			mode = mode & PROP_SORBITAL;
		// (on the ground but not landed - resting after losing a part, rolling,
		// afloat: carried with the surface, not along an orbit into the ground)
		if (bSurfaceContact && proxyplanet && cbody == proxyplanet)
			mode = PROP_ORBITAL_FIXEDSURF;

		switch (mode) {
		case PROP_ORBITAL_ELEMENTS:
			el->PosVel (cpos, cvel, td.SimT0+g_pOrbiter->tjump.dt);
			// fall through
		case PROP_ORBITAL_FIXEDSTATE:
		case PROP_SORBITAL_FIXEDSTATE:
			RPlace (cpos + cbody->GPos(), cvel + cbody->GVel());
			break;
		case PROP_ORBITAL_FIXEDSURF:
		case PROP_SORBITAL_FIXEDSURF: {
			double dphi = Pi2*dt/proxyplanet->RotT(), cphi = cos(dphi), sphi = sin(dphi);
			Matrix Rb (cphi,0,-sphi,  0,1,0,  sphi,0,cphi);
			Vector cp = mul (proxyplanet->GRot(), mul (Rb, tmul (proxyplanet->GRot(), cpos)));
			Vector cv = mul (proxyplanet->GRot(), mul (Rb, tmul (proxyplanet->GRot(), cvel)));
			s0->R.tpremul (proxyplanet->GRot());
			s0->R.premul (Rb);
			s0->R.premul (proxyplanet->GRot());
			s0->Q.Set (s0->R);
			RPlace (cp + cbody->GPos(), cv + cbody->GVel());
			if (supervessel) supervessel->SetRotationMatrix (s0->R, this);
			} break;
		case PROP_SORBITAL_DESTROY:
			RequestDestruct();
			if (supervessel)
				for (int i = 1; i < supervessel->nVessel(); i++)
					supervessel->GetVessel(i)->RequestDestruct();
			break;
		}

	} else if (fstatus == FLIGHTSTATUS_LANDED) {

		proxyplanet->LocalToGlobal (sp.ploc, s0->pos);
		double vground = Pi2 * proxyplanet->Size() * sp.clat / proxyplanet->RotT();
		s0->vel.Set (-vground*sp.slng, 0.0, vground*sp.clng);
		s0->vel.Set (mul (proxyplanet->GRot(), s0->vel) + proxyplanet->GVel());
		s0->R.Set (land_rot);
		s0->R.premul (proxyplanet->GRot());
		s0->Q.Set (s0->R);

	}
	undock_t = td.SimT0-1000;
}

void Vessel::ModulePreStep (double t, double dt, double mjd)
{
	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkPreStep (t, dt, mjd);
}

void Vessel::ModulePostStep (double t, double dt, double mjd)
{
	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkPostStep (t, dt, mjd);
}

void Vessel::ModuleSignalRCSmode (int mode)
{
	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkRCSMode (mode);
}

void Vessel::ModuleSignalADCtrlmode (DWORD mode)
{
	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkADCtrlMode (mode);
}

void Vessel::ModuleSignalNavmode (int mode, bool active)
{
	if (mode == NAVMODE_HOLDATT) return; // (newer than the modules: they index their buttons by the mode)
	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkNavMode (mode, active);
}

void Vessel::DrawHUD (HUD *hud, oapi::Sketchpad *skp)
{
	if (modIntf.v->Version() >= 1) {
		bool drawn = false;
		if (modIntf.v->Version() >= 2) {
			drawn = ((VESSEL3*)modIntf.v)->clbkDrawHUD (hud->Mode(), hud->PaintSpec(), skp);
		}
	} else
		hud->DrawDefault (skp);
}

void Vessel::RenderHUD (HUD *hud, int mode, HUDPAINTSPEC *spec, SURFHANDLE hTex)
{
	if (modIntf.v->Version() >= 2)
		((VESSEL3*)modIntf.v)->clbkRenderHUD (mode, spec, hTex);
	else
		hud->RenderDefault ();
}

void Vessel::HUDchanged (int mode)
{
	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkHUDMode (mode);
}

void Vessel::MFDchanged (int mfd, int mode) const
{
	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkMFDMode (mfd, mode);
}

void Vessel::UpdateProxies ()
{
	VesselBase::UpdateProxies ();

	int i;
	double dist2, proxydist2;

	// check for closest vessel
	proxyvessel = 0;
	for (i = g_psys->nVessel()-1, proxydist2 = 1e100; i >= 0; i--) {
		Vessel *vessel = g_psys->GetVessel(i);
		if (vessel == this) continue;
		if ((dist2 = s0->pos.dist2 (vessel->GPos())) < proxydist2) {
			proxydist2 = dist2;
			proxyvessel = vessel;
		}
	}
}

void Vessel::UpdateReceiverStatus (DWORD idx)
{
	if (!proxyplanet) return;

	int i, j;
	DWORD m, n, n0, n1, nn, r0, r1, rm, step;
	double dist2, sig;

	static DWORD nscan = 1;
	static double *navsig = new double[nscan];
	if (nnav > nscan) {
		delete []navsig;
		navsig = new double[nscan = nnav]; TRACENEW
	}
	if (idx < nnav) n0 = idx, n1 = idx + 1;
	else            n0 = 0, n1 = nnav;

	for (n = n0; n < n1; n++) {
		navsig[n] = 0.0;
		nav[n].sender = NULL;
	}

	// scan for NAV radio signals
	if (nn = proxyplanet->nNav()) { // surface-based transmitters
		Nav **nlist = proxyplanet->NavMgr().GetNavlist();
		for (n = n0; n < n1; n++) {
			step = nav[n].step;
			if (nav[n].dbidx < 0) { // search data base for current frequency
				r0 = -1; r1 = nn; // list is sorted, so do a binary search
				while (r1-r0 > 1) {
					rm = (r0+r1)/2;
					if (nlist[rm]->GetStep() < step) r0 = rm;
					else r1 = rm;
				}
				nav[n].dbidx = ++r0;
			} else r0 = nav[n].dbidx;
			for (; r0 < nn && nlist[r0]->GetStep() == step; r0++) {
				sig = nlist[r0]->FieldStrength (s0->pos);
				if (sig > 0.9 && sig > navsig[n]) {
					navsig[n] = sig;
					nav[n].sender = nlist[r0]; break;
				}
			}
		}
	}

	// scan surface-base related signal transmitters
	for (i = 0; i < proxyplanet->nBase(); i++) {
		Base *base = proxyplanet->GetBase(i);
		if ((s0->pos.dist2 (base->GPos()) < 1e12) && (nn = base->nNav())) {
			for (n = 0; n < nn; n++) {
				const Nav *navsend = base->NavMgr().GetNav (n);
				for (m = n0; m < n1; m++) {
					if (navsend->GetStep() == nav[m].step) { // && navsend->InRange (*gpos))
						sig = navsend->FieldStrength (s0->pos);
						if (sig > 0.9 && sig > navsig[m]) {
							navsig[m] = sig;
							nav[m].sender = navsend;
						}
					}
				}
			}
		}
	}

	// scan for vessel-mounted XPDR and IDS transmitters
	for (i = g_psys->nVessel()-1; i >= 0; i--) {
		Vessel *vessel = g_psys->GetVessel(i);
		if (vessel == this) continue;
		if ((dist2 = s0->pos.dist2 (vessel->GPos())) < 1e12) { // max XPDR range 1000 km

			for (n = n0; n < n1; n++) {
				if (vessel->xpdr && vessel->xpdr->GetStep() == nav[n].step) {
					sig = vessel->xpdr->FieldStrength (s0->pos);
					if (sig > 0.9 && sig > navsig[n]) {
						navsig[n] =  sig;
						nav[n].sender = vessel->xpdr;
					}
				}
			}

			if (dist2 < 1e10) { // max IDS range 100 km
				for (j = (int)vessel->nDock()-1; j >= 0; j--) {
					const PortSpec *ps = vessel->GetDockParams (j);
					if (ps->ids) {
						for (n = n0; n < n1; n++)
							if (ps->ids->GetStep() == nav[n].step) {
								sig = ps->ids->FieldStrength (s0->pos);
								if (sig > 0.9 && sig > navsig[n]) {
									navsig[n] = sig;
									nav[n].sender = ps->ids;
								}
							}
					}
				}
			}
		}
	}

	// if the signal strength is right at the edge, drop it intermittently
	for (n = n0; n < n1; n++) {
		if (navsig[n] < 1.1) {
			double p = (navsig[n] - 0.9) / 0.2; // signal probability: linear from strength 0.9 to 1.1
			if (rand1() > p)
				nav[n].sender = NULL; // drop signal
		}
	}
}

double Vessel::IlluminationFactor () const
{
	if (td.SimT1 >= lightfac_T0 && td.SimT1 <= lightfac_T1)
		return lightfac;             // current estimate still valid

	double updt = 10.0;              // default update interval
	lightfac_T0 = td.SimT1;
	lightfac = 1.0;

	const CelestialBody *cb = proxyplanet;
	Star *sun = g_psys->BrightestStar (s0->pos); // (the star whose light matters here)
	if (!cb || !sun) {                // sanity check
		lightfac_T1 = lightfac_T0+updt;
		return lightfac;
	}
	Vector S(sun->GPos() - s0->pos);
	double s = S.length();
	double as = asin (sun->Size()/s);
	int i;

	for (i = 0;; i++) {
		Vector P(cb->GPos() - s0->pos);
		double p = P.length();
		if (p < s) {   // shadow only if planet closer than sun
			double phi = acos (dotp(S,P)/(s*p));
			double ap  = asin (cb->Size()/p);

			// for now disregard atmospheric effects
			if (ap/as > 0.1) {                 // significant planet size
				if (phi < as+ap) {             // overlap
					double lfrac;
					if (as < ap) {                 // planet disc larger than sun disc
						if (phi <= ap-as)          // totality
							lfrac = 0.0;
						else {                     // partial cover
							lfrac = (phi+as-ap)/(2.0*as);
						}
					} else {                       // sun disc larger than planet disc
						double maxcover = ap*ap / (as*as);
						if (phi < as-ap) {         // annularity
							lfrac = 1.0-maxcover;
						} else {
							lfrac = 1.0 - 0.5*maxcover * (1.0 + (as-phi)/ap);
						}
					}
					lightfac = min (lightfac, lfrac);
				}

				// check edge proximity, increase update frequency
				if (as < ap) {
					if (phi < ap+2.0*as && phi > ap-2.0*as) updt = 1.0;
				} else {
					if (phi < as+2.0*ap && phi > as-2.0*ap) updt = 1.0;
				}
			}
		}
		if (cb->isMoon()) cb = cb->ElRef();
		else break;
	}
	lightfac_T1 = lightfac_T0 + updt;
	return lightfac;
}

bool Vessel::AtmPressureAndDensity (double &p, double &rho) const
{
	p = sp.atmp, rho = sp.atmrho;
	return sp.is_in_atm;
}

void Vessel::IssueClearanceRequest () {
	if (!lstatus || !landtgt) return;
	if (lstatus != 1) {
		if (lstatus == 2 || lstatus == 4) landtgt->ClearPad (this);
		lstatus = 1; // cancel request
	} else {
		lstatus = (fstatus == FLIGHTSTATUS_LANDED ? 3:2);
	}
}

void Vessel::Refuel ()
{
	for (DWORD i = 0; i < ntank; i++)
		tank[i]->mass = tank[i]->maxmass;
	UpdateMass();
}

void Vessel::EngineStatus (ENGINESTATUS *es)
{
	es->main = GetThrusterGroupLevel (THGROUP_MAIN);
	if (!es->main) es->main = -GetThrusterGroupLevel (THGROUP_RETRO);
	es->hover = GetThrusterGroupLevel (THGROUP_HOVER);
	es->attmode = attmode;
}

void Vessel::IncTrim (AIRCTRL_TYPE ctrl)
{
	SetControlSurfaceLevel (ctrl, min (1.0, ctrlsurf_level[ctrl].ptgt + td.SimDT * 0.25),false);
}

void Vessel::DecTrim (AIRCTRL_TYPE ctrl)
{
	SetControlSurfaceLevel (ctrl, max (-1.0, ctrlsurf_level[ctrl].ptgt - td.SimDT * 0.25),false);
}

int Vessel::RegisterMFDMode (const MFDMODESPECEX *spec)
{
	// note: should check for mode already present
	MFDMODE *tmp = new MFDMODE[nmfdmode+1];
	if (nmfdmode) {
		memcpy (tmp, mfdmode, nmfdmode*sizeof(MFDMODE));
		delete []mfdmode;
	}
	mfdmode = tmp;
	mfdmode[nmfdmode].spec = new MFDMODESPECEX;
	mfdmode[nmfdmode].oldspec = new MFDMODESPEC;
	memcpy (mfdmode[nmfdmode].spec, spec, sizeof(MFDMODESPECEX));
	mfdmode[nmfdmode].spec->name = new char[strlen(spec->name)+1];
	strcpy (mfdmode[nmfdmode].spec->name, spec->name);
	mfdmode[nmfdmode].id = nmfdmode+1000;

	// check for duplicate key codes and disable if required
	if (spec->key) {
		DWORD i, k;
		for (i = 0; i < nmfdmode; i++)
			if (mfdmode[i].spec->key == spec->key) break;
		if (i < nmfdmode) { // key already assigned
			mfdmode[nmfdmode].spec->key = 0;
			for (k = OAPI_KEY_1; k <= OAPI_KEY_0; k++) {
				for (i = 0; i < nmfdmode; i++)
					if (mfdmode[i].spec->key == k) break;
				if (i == nmfdmode) { // found un-assigned key
					mfdmode[nmfdmode].spec->key = k;
					break;
				}
			}
		}
	}

	mfdmode[nmfdmode].oldspec->key = mfdmode[nmfdmode].spec->key;
	mfdmode[nmfdmode].oldspec->name = mfdmode[nmfdmode].spec->name;
	mfdmode[nmfdmode].oldspec->msgproc = mfdmode[nmfdmode].spec->msgproc;

	return mfdmode[nmfdmode++].id;
}

bool Vessel::UnregisterMFDMode (int id)
{
	DWORD i, j, k;
	for (i = 0; i < nmfdmode; i++)
		if (mfdmode[i].id == id) break;
	if (i == nmfdmode) return false;

	delete []mfdmode[i].spec->name;
	mfdmode[i].spec->name = NULL;
	delete mfdmode[i].spec;
	delete mfdmode[i].oldspec;
	MFDMODE *tmp = NULL;
	if (nmfdmode > 1) {
		tmp = new MFDMODE[nmfdmode-1];
		for (j = k = 0; j < nmfdmode; j++)
			if (j != i) {
				tmp[k].spec = mfdmode[j].spec;
				tmp[k].oldspec = mfdmode[j].oldspec;
				tmp[k].id = mfdmode[j].id;
				k++;
			}
	}
	delete []mfdmode;
	mfdmode = tmp;
	nmfdmode--;
	return true;
}

void Vessel::UnregisterMFDModes ()
{
	while (nmfdmode)
		UnregisterMFDMode (mfdmode[0].id);
}

void Vessel::SetWBrakeLevel (double level, int which, bool permanent)
{
	if (!which) which = 3;
	if (permanent) {
		if (which & 1) wbrake_permanent[0] = level;
		if (which & 2) wbrake_permanent[1] = level;
	} else {
		if (which & 1) wbrake_override[0] = level;
		if (which & 2) wbrake_override[1] = level;
	}
}

bool Vessel::SetAttMode (int mode, bool fromstream)
{
	if (bFRplayback && !fromstream) return false;
	// ignore manual SetAttMode during playback

	if (mode != attmode) {
		attmode = mode;
		ModuleSignalRCSmode (attmode);
		FRecorder_SaveEventInt ("RCSMODE", attmode);
		return true;
	}
	return false;
}

int Vessel::ToggleAttMode (void)
{
	if (bFRplayback) return attmode;
	// ignore manual SetAttMode during playback

	if (attmode >= 1) {
		attmode ^= 3;
		ModuleSignalRCSmode (attmode);
		FRecorder_SaveEventInt ("RCSMODE", attmode);
	}
	return attmode;
}

DWORD Vessel::ToggleADCtrlMode ()
{
	if (!bFRplayback) {
		ctrlsurfmode = (ctrlsurfmode ? 0 : 7);
		ModuleSignalADCtrlmode (ctrlsurfmode);
	}
	return ctrlsurfmode;
}

void Vessel::SetADCtrlMode (DWORD mode, bool fromstream)
{
	if (bFRplayback && !fromstream) return;
	// ignore manual SetAttMode during playback

	if (mode != ctrlsurfmode) {
		ctrlsurfmode = mode;
		ModuleSignalADCtrlmode (ctrlsurfmode);
		FRecorder_SaveEventInt ("ADCMODE", ctrlsurfmode);
	}
}

void Vessel::SetCameraShiftRange (const VECTOR3 &fwd, const VECTOR3 &left, const VECTOR3 &right)
{
	SetCameraMovement (fwd, 0, 0, left, 60.0*RAD, 0, right, -60.0*RAD, 0);
}

void Vessel::SetCameraMovement (const VECTOR3 &fwdpos, double fwdphi, double fwdtht,
	const VECTOR3 &lpos, double lphi, double ltht,
	const VECTOR3 &rpos, double rphi, double rtht)
{
	camfwd.pos.Set (fwdpos.x, fwdpos.y, fwdpos.z);   camfwd.phi   = fwdphi; camfwd.tht = fwdtht;
	camleft.pos.Set (lpos.x, lpos.y, lpos.z);  camleft.phi  = lphi; camleft.tht = ltht;
	camright.pos.Set (rpos.x, rpos.y, rpos.z); camright.phi = rphi; camright.tht = rtht;
}

void Vessel::UnsetCameraMovement ()
{
	camfwd.pos.Set (0,0,0);   camfwd.phi = camfwd.tht = 0;
	camleft.pos.Set (0,0,0);  camleft.phi = camleft.tht = 0;
	camright.pos.Set (0,0,0); camright.phi = camright.tht = 0;
}

void Vessel::RegisterVisual (VISHANDLE vis)
{
	if (!vis) return; // sanity check

	RigidBody::RegisterVisual (vis);

	if (modIntf.v && modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkVisualCreated (vis, 1);
	g_pane->RedrawCockpitAreas (PANEL_REDRAW_INIT);
}

void Vessel::UnregisterVisual ()
{
	if (!hVis) return; // nothing to do

	if (modIntf.v && modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkVisualDestroyed (hVis, 1);

	RigidBody::UnregisterVisual();
}

bool Vessel::SetGenericCockpit () const
{
	if (modIntf.v && modIntf.v->Version() >= 1)
		return ((VESSEL2*)modIntf.v)->clbkLoadGenericCockpit();
	else
		return true;
}

bool Vessel::LoadPanel (int which) const
{
	if (modIntf.v && modIntf.v->Version() >= 1)
		return ((VESSEL2*)modIntf.v)->clbkLoadPanel (which);
	else
		return false;
}

bool Vessel::LoadPanel2D (int which, Panel2D *panel) const
{
	if (modIntf.v && modIntf.v->Version() >= 2) {
		oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
		if (gc) {
			DWORD viewW, viewH;
			gc->clbkGetViewportSize (&viewW, &viewH);
			return ((VESSEL3*)modIntf.v)->clbkLoadPanel2D (which, (PANELHANDLE)panel, viewW, viewH);
		}
	}
	return false;
}

bool Vessel::PanelRedrawEvent (int id, int event, SURFHANDLE surf, void *context) const
{
	if (modIntf.v && modIntf.v->Version() >= 2 && ((VESSEL3*)modIntf.v)->clbkPanelRedrawEvent (id, event, surf, context))
		return true;
	else if (modIntf.v && modIntf.v->Version() >= 1)
		return ((VESSEL2*)modIntf.v)->clbkPanelRedrawEvent (id, event, surf);
	else
		return false;
}

bool Vessel::PanelMouseEvent (int id, int event, int mx, int my, void *context) const
{
	if (modIntf.v && modIntf.v->Version() >= 2 && ((VESSEL3*)modIntf.v)->clbkPanelMouseEvent (id, event, mx, my, context))
		return true;
	else if (modIntf.v && modIntf.v->Version() >= 1)
		return ((VESSEL2*)modIntf.v)->clbkPanelMouseEvent (id, event, mx, my);
	else
		return false;
}

bool Vessel::LoadVC (int id) const
{
	if (modIntf.v && modIntf.v->Version() >= 1)
		return ((VESSEL2*)modIntf.v)->clbkLoadVC (id);
	else
		return false;
}

bool Vessel::PanelKey (int dir) const
{
	return modIntf.v && modIntf.v->Version() >= 2 && ((VESSEL3*)modIntf.v)->clbkGeneric (VMSG_PANELKEY, dir, 0) == 1;
}

bool Vessel::VCRedrawEvent (int id, int event, SURFHANDLE surf) const
{
	if (modIntf.v && modIntf.v->Version() >= 1)
		return ((VESSEL2*)modIntf.v)->clbkVCRedrawEvent (id, event, surf);
	else
		return false;
}

bool Vessel::VCMouseEvent (int id, int event, Vector &p) const
{
	if (modIntf.v && modIntf.v->Version() >= 1) {
		VECTOR3 v = _V(p.x,p.y,p.z);
		return ((VESSEL2*)modIntf.v)->clbkVCMouseEvent (id, event, v);
	}
	else
		return false;
}

void Vessel::LeanCamera (int dir, bool smooth)
{
	switch (dir) {
	case 0: // default position
		if (smooth) g_camera->MoveTo (Vector(0,0,0));
		else        g_camera->MoveToDirect (Vector(0,0,0));
		g_camera->ResetCockpitDir (smooth);
		break;
	case 1: // forward
		if (smooth) g_camera->MoveTo (camfwd.pos);
		else        g_camera->MoveToDirect (camfwd.pos);
		g_camera->ResetCockpitDir(camfwd.phi, camfwd.tht, smooth);
		break;
	case 2: // left
		if (smooth) g_camera->MoveTo (camleft.pos);
		else        g_camera->MoveToDirect (camleft.pos);
		g_camera->ResetCockpitDir(camleft.phi, camleft.tht, smooth);
		//g_camera->ResetCockpitDir(60*RAD, 0/*g_camera->ctheta0*/);
		break;
	case 3: // right
		if (smooth) g_camera->MoveTo (camright.pos);
		else        g_camera->MoveToDirect (camright.pos);
		g_camera->ResetCockpitDir(camright.phi, camright.tht, smooth);
		//g_camera->ResetCockpitDir(-60*RAD, 0/*g_camera->ctheta0*/);
		break;
	}
}

UINT Vessel::AddAnimSeq (double defmeshstate)
{
	ANIMSEQ *tmp = new ANIMSEQ[nanimseq+1]; TRACENEW
	if (nanimseq) {
		memcpy (tmp, animseq, nanimseq*sizeof(ANIMSEQ));
		delete []animseq;
	}
	animseq = tmp;
	animseq[nanimseq].defstate = defmeshstate;
	animseq[nanimseq].state    = defmeshstate;
	animseq[nanimseq].ncomp    = 0;
	return nanimseq++;
}

bool Vessel::AddAnimSeqComp (UINT seq, ANIMCOMP *comp)
{
	if (seq >= nanimseq) return false;
	ANIMSEQ *s = animseq+seq;
	UINT ncomp = s->ncomp;
	ANIMCOMP **tmp = new ANIMCOMP*[ncomp+1]; TRACENEW
	if (ncomp) {
		memcpy (tmp, s->comp, ncomp*sizeof(ANIMCOMP*));
		delete []s->comp;
	}
	s->comp = tmp;
	s->comp[ncomp] = comp;
	s->ncomp++;
	return true;
}

bool Vessel::SetAnimState (UINT seq, double state)
{
	if (seq >= nanimseq) return false;
	animseq[seq].state = state;
	return true;
}

void Vessel::ClearAnimSeqs (void)
{
	UINT i;
	for (i = 0; i < nanimseq; i++)
		if (animseq[i].ncomp) {
			delete []animseq[i].comp;
			animseq[i].comp = NULL;
		}
	if (nanimseq) {
		delete []animseq;
		animseq = NULL;
	}
	nanimseq = 0;
}

UINT Vessel::CreateAnimation (double initial_state)
{
	ANIMATION *tmp = new ANIMATION[nanim+1]; TRACENEW
	if (nanim) {
		memcpy (tmp, anim, nanim*sizeof(ANIMATION));
		delete []anim;
	}
	anim = tmp;
	anim[nanim].defstate = initial_state;
	anim[nanim].state    = initial_state;
	anim[nanim].ncomp    = 0;
	BroadcastVisMsg (EVENT_VESSEL_NEWANIM, nanim);
	return nanim++;
}

ANIMATIONCOMP *Vessel::AddAnimationComponent (UINT an, double state0, double state1,
	MGROUP_TRANSFORM *trans, ANIMATIONCOMP *parent)
{
	if (an >= nanim) return 0;
	ANIMATION *A = anim+an;
	UINT ncomp = A->ncomp;
	ANIMATIONCOMP **tmp = new ANIMATIONCOMP*[ncomp+1]; TRACENEW
	if (ncomp) {
		memcpy (tmp, A->comp, ncomp*sizeof(ANIMATIONCOMP*));
		delete A->comp;
	}
	A->comp = tmp;
	ANIMATIONCOMP *ac = new ANIMATIONCOMP; TRACENEW
	ac->state0     = state0;
	ac->state1     = state1;
	ac->trans      = trans;
	ac->parent     = parent;
	ac->children   = 0;
	ac->nchildren  = 0;
	A->comp[ncomp] = ac;

	if (parent) {
		ANIMATIONCOMP **ch = new ANIMATIONCOMP*[parent->nchildren+1]; TRACENEW
		if (parent->nchildren) {
			memcpy (ch, parent->children, parent->nchildren*sizeof(ANIMATIONCOMP*));
			delete []parent->children;
		}
		parent->children = ch;
		parent->children[parent->nchildren++] = ac;
	}
	A->ncomp++;
	return ac;
}

bool Vessel::DelAnimationComponent (UINT an, ANIMATIONCOMP *comp)
{
	if (an >= nanim) return false;
	ANIMATION *A = anim+an;
	UINT i, j, k, ncomp = A->ncomp;

	for (i = 0; i < ncomp; i++)
		if (A->comp[i] == comp) break;
	if (i == ncomp) return false; // not found

	// delete all children of comp
	while (comp->nchildren) {
		if (comp->children && DelAnimationComponent (an, comp->children[0])) continue;
		// If the animation component could not be found in animation an, search the complete list of animations
		// Note: it would be better if each animation component had a reference to its animation object
		for (i = 0; i < nanim; i++)
			if (comp->children && DelAnimationComponent (i, comp->children[0])) break;
		if (i == nanim) {
			// Problem: component not found in any animation object - THIS SHOULD NOT HAPPEN!
			// We just remove the child reference from the list
			ANIMATIONCOMP **ch = 0;
			if (comp->nchildren > 1) {
				ch = new ANIMATIONCOMP*[comp->nchildren-1]; TRACENEW
				for (j = 1; j < comp->nchildren; j++)
					if (comp->children) ch[j-1] = comp->children[j];
			}
			delete []comp->children;
			comp->children = ch;
			comp->nchildren--;
		}
	}

	// remove from parent's child list
	if (comp->parent) {
		ANIMATIONCOMP **ch = 0;
		if (comp->parent->nchildren > 1) {
			ch = new ANIMATIONCOMP*[comp->parent->nchildren-1]; TRACENEW
			for (j = k = 0; j < comp->parent->nchildren; j++)
				if (comp->parent->children[j] != comp) ch[k++] = comp->parent->children[j];
		}
		delete []comp->parent->children;
		comp->parent->children = ch;
		comp->parent->nchildren--;
	}

	// remove from animation list
	ANIMATIONCOMP **tmp = 0;
	if (ncomp > 1) {
		tmp = new ANIMATIONCOMP*[ncomp-1]; TRACENEW
		for (j = k = 0; j < ncomp; j++)
			if (j != i) tmp[k++] = A->comp[j];
	}
	delete []A->comp;
	A->comp = tmp;
	A->ncomp--;

	// delete component itself
	delete comp;

	return true;
}

bool Vessel::SetAnimation (UINT an, double state)
{
	if (an >= nanim) return false;
	anim[an].state = state;
	return true;
}

double Vessel::GetAnimation (UINT an)
{
	return (an < nanim ? anim[an].state : -1.0);
}

bool Vessel::DelAnimation (UINT an)
{
	// This clears the animation, but doesn't actually deallocate it
	// to avoid corrupting other animation ids.
	if (an >= nanim) return false;
	ANIMATION &A = anim[an];
	while (A.ncomp)
		DelAnimationComponent (an, A.comp[0]);
#ifdef UNDEF
	if (A.ncomp) {
		BroadcastVisMsg (EVENT_VESSEL_DELANIM, an); // reset animation on visuals
		for (UINT j = 0; j < A.ncomp; j++) {
			if (A.comp[j]->nchildren) {
				for (UINT k = 0; k < A.comp[j]->nchildren; k++)
					delete A.comp[j]->children[k];
				delete []A.comp[j]->children;
				A.comp[j]->children = NULL;
			}
			delete A.comp[j];
		}
		delete []A.comp;
		A.comp = NULL;
		A.ncomp = 0;
	}
#endif
	A.state = A.defstate = 0;
	return true;
}

void Vessel::ClearAnimations (bool reset)
{
	BroadcastVisMsg (EVENT_VESSEL_CLEARANIM, (UINT)reset); // clear animations on visuals

	for (UINT i = 0; i < nanim; i++) {
		if (anim[i].ncomp && anim[i].comp != NULL) {
			for (UINT j = 0; j < anim[i].ncomp; j++) {
				if (anim[i].comp[j]->nchildren) {
					//for (UINT k = 0; k < anim[i].comp[j]->nchildren; k++)
					//	delete anim[i].comp[j]->children[k];
					delete []anim[i].comp[j]->children;
					anim[i].comp[j]->children = NULL;
				}
				delete anim[i].comp[j];
			}
			delete []anim[i].comp;
			anim[i].comp = NULL;
		}
	}
	if (nanim) {
		delete []anim;
		anim = NULL;
	}
	nanim = 0;
}

bool Vessel::LoadModule (ifstream &classf)
{
	char cbuf[256];
	bool found;
	hMod = 0;
	ClearModule();
	modIntf.v = 0;
	modIntf.coreCreated = false;
	modIntf.defCreated = false;
	flightmodel = g_pOrbiter->Cfg()->CfgLogicPrm.FlightModelLevel;
	if (!defPath.empty()) { // a vessel definition: built by the core, no module
		if ((modIntf.v = generic_vessel::Create ((OBJHANDLE)this, flightmodel, defPath))) {
			modIntf.coreCreated = modIntf.defCreated = true;
			return true;
		}
		defPath.clear(); // (invalid: logged; a plain vessel, or the cfg's module)
	}
	if (found = GetItemString (classf, "Module", cbuf)) {
		found = RegisterModule (cbuf);
		if (!found) {
			DWORD code = GetLastError();
			char errbuf[256];
			sprintf(errbuf, "Could not load vessel module: %s (code %d)", cbuf, code);
			LOGOUT_ERR (errbuf);
		}
		if (modIntf.ovcInit)
			modIntf.v = modIntf.ovcInit ((OBJHANDLE)this, flightmodel);
	}
	if (!modIntf.v) { // Problem: module didn't create a VESSEL instance!
		modIntf.v = new VESSEL ((OBJHANDLE)this, flightmodel); TRACENEW
		modIntf.coreCreated = true;
	}
	return found;
}

bool Vessel::RegisterModule (const char *dllname)
{
	char cbuf[256];
	sprintf (cbuf, "Modules\\%s.dll", dllname);
	hMod = LoadLibrary (cbuf);
	if (!hMod)
		return false;

	// retrieve module version
	int (*fversion)() = (int(*)())GetProcAddress (hMod, "GetModuleVersion");
	modIntf.version = (fversion ? fversion() : 0);

	modIntf.ovcInit = (VESSEL_Init)GetProcAddress (hMod, "ovcInit");
	modIntf.ovcExit = (VESSEL_Exit)GetProcAddress (hMod, "ovcExit");
	return true;
}

void Vessel::ClearModule ()
{
	if (hMod) {
		FreeLibrary (hMod);
		hMod = 0;
	}
	memset (&modIntf, 0, sizeof (modIntf));
}

bool Vessel::SetStateEx (const void *status)
{
	switch (*(DWORD*)status) { // check interface version
	case 2:  // VESSELSTATUS2 (interface version 2)
		SetState2 (status);
		return true;
	default: // unknown interface
		return false;
	}
}

bool Vessel::GetStateEx (void *status)
{
	switch (*(DWORD*)status) { // check interface version
	case 2:  // VESSELSTATUS2 (interface version 2)
		GetState2 (status);
		return true;
	default:  // unknown interface
		return false;
	}
}

void Vessel::EndStateUpdate ()
{
	if (td.SimDT > 0.0 && s1) feltDv.Set (s1->vel - s0->vel), feltDw.Set (s1->omega - s0->omega), feltDt = td.SimDT;
	RigidBody::EndStateUpdate(); // (the state, the clock)
	for (int i = 0; i < 2; i++) {
		wbrake[i] = (wbrake_override[i] ? wbrake_override[i] : wbrake_permanent[i]);;
		wbrake_override[i] = 0.0;
	}
}

bool Vessel::Read (ifstream &scn)
{
	bool res;
	attmode = 1;
	attach_status.pname = 0;

	VESSELSTATUS2 vs;
	memset (&vs, 0, sizeof(VESSELSTATUS2));
	vs.version = 2;
	vs.flag = VS_FUELRESET | VS_FUELLIST | VS_THRUSTRESET | VS_THRUSTLIST | VS_DOCKINFOLIST;
	//vs.rbody   = NULL;
	//vs.base    = NULL;
	vs.port    = -1;
	//vs.xpdr    = 0;
	//vs.nfuel = vs.nthruster = vs.ndockinfo = 0;
	//vs.surf_lng = vs.surf_lat = vs.surf_hdg = 0.0;
	//veccpy (vs.vrot, _V(0,0,0));
	//veccpy (vs.arot, _V(0,0,0));

	void *vsptr = (void*)&vs;
	if (modIntf.v->Version() >= 1) {
		((VESSEL2*)modIntf.v)->clbkLoadStateEx ((FILEHANDLE)&scn, vsptr);
		res = true;
	} else {
		res = ParseScenarioEx (scn, vsptr);
	}
	SetStateEx (vsptr);
	if (vs.nfuel) {
		delete []vs.fuel;
		vs.fuel = NULL;
	}
	if (vs.nthruster) {
		delete []vs.thruster;
		vs.thruster = NULL;
	}
	return res;
}

bool Vessel::EditorModule (char *cbuf) const
{
	ifstream classf;
	if (!OpenConfigFile (classf)) return false;
	return GetItemString (classf, "EditorModule", cbuf);
}

// ==============================================================
// Parse scenario line into VESSELSTATUSx (interface version >= 2)

bool Vessel::ParseScenarioLineEx (char *line, void *status)
{
	switch (*(DWORD*)status) { // check interface version
	case 2:  // VESSELSTATUS2 (interface version 2)
		ParseScenarioLine2 (line, status);
		return true;
	default: // unknown interface
		return false;
	}
}

bool Vessel::ParseScenario (ifstream &scn, VESSELSTATUS &vs)
{
	char cbuf[256], *pc;
	
	for (;;) {
		if (!scn.getline (cbuf, 256)) break;
		pc = trim_string (cbuf);
		if (!_stricmp (pc, "END")) break;
		ParseScenarioLine (pc, vs);
	}
	return true;
}

bool Vessel::ParseScenarioEx (ifstream &scn, void *status)
{
	char cbuf[256], *pc;
	
	for (;;) {
		if (!scn.getline (cbuf, 256)) break;
		pc = trim_string (cbuf);
		if (!_stricmp (pc, "END")) break;
		ParseScenarioLineEx (pc, status);
	}
	return true;
}

void Vessel::Write (ostream &scn) const
{
	scn << name;
	if (classname) scn << ':' << classname;
	scn << endl;

	if (modIntf.v->Version() >= 1)
		((VESSEL2*)modIntf.v)->clbkSaveState ((FILEHANDLE)&scn);
	else
		WriteDefault (scn);

	scn << "END" << endl;
}

void Vessel::WriteDefault (ostream &ofs) const
{
	DWORD i;
	int pad;
	bool needlabel;

	switch (fstatus) {
	case FLIGHTSTATUS_LANDED:
		ofs << "  STATUS Landed " << proxyplanet->Name() << endl;
		if (proxybase && (pad = proxybase->LandedAtPad (this)) >= 0) 
			ofs << "  BASE " << proxybase->Name() << ':' << pad+1 << endl;
		ofs << "  POS " << setprecision(7) << sp.lng*DEG << ' ' << sp.lat*DEG << endl;
		ofs << "  HEADING " << setprecision(2) << sp.dir*DEG << endl;
		ofs << "  ALT " << setprecision(3) << sp.alt << endl;
		// new: save Euler angles of horizon-local rotation matrix
		ofs << "  AROT " << setprecision(3) <<  DEG*atan2 (land_rot.m23, land_rot.m33) << ' '
											<< -DEG*asin  (land_rot.m13) << ' '
							                <<  DEG*atan2 (land_rot.m12, land_rot.m11) << endl;
		break;
	case FLIGHTSTATUS_FREEFLIGHT:
		if (cbody) {
			ofs << "  STATUS Orbiting " << cbody->Name() << endl;
			ofs << "  RPOS " << setprecision(3) << GPos()-cbody->GPos() << endl;
			ofs << "  RVEL " << setprecision(4) << GVel()-cbody->GVel() << endl;
			ofs << "  AROT " << setprecision(3) <<  DEG*atan2 (s0->R.m23, s0->R.m33) << ' '
												<< -DEG*asin  (s0->R.m13) << ' '
							                    <<  DEG*atan2 (s0->R.m12, s0->R.m11) << endl;
			if (s0->omega.length2() > 1e-8)
				ofs << "  VROT " << setprecision(4) << DEG*s0->omega.x << ' ' << DEG*s0->omega.y << ' ' << DEG*s0->omega.z << endl;
		}
		break;
	}
	if (attach)   // vessel is passive child of another vessel
		ofs << "  ATTACHED " << GetAttachmentIndex (attach) << ':'
			<< attach->mate->GetAttachmentIndex (attach->mate_attach) << ','
			<< attach->mate->Name() << endl;

	if (attmode != 1)
		ofs << "  RCSMODE " << attmode << endl;

	if (ctrlsurfmode)
		ofs << "  AFCMODE " << ctrlsurfmode << endl;

	for (const auto &n : mnodes) {
		std::string ref (n.ref ? n.ref->Name () : "");
		std::replace (ref.begin (), ref.end (), ' ', '_');
		ofs << "  MNODE " << setprecision(10) << n.mjd << ' ' << setprecision(4)
			<< n.dv.x << ' ' << n.dv.y << ' ' << n.dv.z << (n.autoburn ? " AUTO" : "") << (n.ref ? " REF " + ref : "") << endl;
	}

	// relativistic travel: the ideal drive, the clock carried along (less
	// the simulation time; written from a second: every clock drifts by
	// milliseconds a day in the Sun's potential)
	if (reldrive.on || reldrive.accel != 0.0)
		ofs << "  RELDRIVE " << setprecision(10) << reldrive.accel << (reldrive.on ? " ON" : "") << endl;
	if (fabs (clockOfs) >= 1.0)
		ofs << "  CLOCK " << setprecision(15) << clockOfs << endl;
	// (near c: the velocity saved rounds to c, the proper velocity not)
	if (Vector u (ProperVel ()); u.length2 () > 1e4 * relativity::C * relativity::C)
		ofs << "  PROPERVEL " << setprecision(17) << u.x << ' ' << u.y << ' ' << u.z << endl;
	if (reltrip && reltrip->HasTarget ()) {
		const reltravel::Settings &rs = reltrip->settings;
		// (a star: "star:" and its name, '_' for ' ')
		std::string tn = rs.star >= 0 ? "star:" + reltrip->TargetName () : reltrip->TargetName ();
		std::replace (tn.begin(), tn.end(), ' ', '_');
		ofs << "  RELTRIP " << tn << ' ' << rs.arrival << ' ' << setprecision(10) << rs.altitude << ' ' << rs.accel
			<< ' ' << (rs.fastest ? 1 : 0) << ' ' << rs.tripTime << ' ' << (reltrip->Resting () ? (int)reltravel::PH_IDLE : reltrip->GetPhase())
			<< ' ' << setprecision(15) << (reltrip->ArriveT() > 0.0 ? td.MJD_ref + reltrip->ArriveT() / 86400.0 : 0.0) << endl;
	}

	if (warpdrive) warpdrive->Write (ofs);

	// (the trip under way, as planned at its start: how long ago that was on
	// both clocks, its length, the first burn's end, the braking's start, top
	// speed, Lorentz factor, velocity change planned and so far; or braking to
	// rest, relative to what)
	if (reltrip && reltrip->Engaged () && !reltrip->Resting () && reltrip->Flown ().ok) {
		const reltravel::Profile &f = reltrip->Flown ();
		ofs << "  RELFLOWN " << setprecision(15) << td.SimT0 - f.t0 << ' ' << td.SimT0 + ClockOffset () - f.tau0 << ' ' << f.time << ' ' << f.ship
			<< ' ' << f.burnEnd << ' ' << f.brake << ' ' << f.vmax << ' ' << f.gammaMax << ' ' << f.properDv << ' ' << f.used << endl;
	}
	if (reltrip && reltrip->Resting ())
		ofs << "  RELSTOP " << reltrip->settings.accel << ' ' << (reltrip->RestBody () ? reltrip->RestBody ()->Name () : "*") << endl;

	// parts lost (the number of parts first: they must match when read)
	if (!part_lost.empty() && structure_.IsExplicit()) { // [parts] given parts: by their ids
		const std::vector<structure::Part> &sp = structure_.Parts();
		for (size_t j = 0; j < part_lost.size() && j < sp.size(); j++)
			if (part_lost[j]) ofs << "  PART_LOST " << sp[j].name << endl;
	} else if (!part_lost.empty()) {
		ofs << "  DAMAGE " << part_lost.size();
		for (size_t j = 0; j < part_lost.size(); j++)
			if (part_lost[j]) ofs << ' ' << j;
		ofs << endl;
	}
	if (!destroyed && !heat_points.Empty () && heat_points.Now (0).temp > 0.0) ofs << "  SKINTEMP " << heat_points.Text () << endl;
	if (destroyed) ofs << "  DESTROYED" << endl;

	// (a definition's vessel writes these by id: GenericVessel)
	needlabel = true;
	if (!modIntf.defCreated) for (i =  0; i < ntank; i++) {
		double lvl;
		if (lvl = GetPropellantLevel (tank[i])) {
			if (needlabel) { ofs << "  PRPLEVEL"; needlabel = false; }
			ofs << ' ' << i << ':' << setprecision(6) << lvl;
		}
	}
	if (!needlabel) ofs << endl;

	needlabel = true;
	if (!modIntf.defCreated) for (i = 0; i < m_thruster.size(); i++)
		if (m_thruster[i]->level_permanent) {
			if (needlabel) { ofs << "  THLEVEL"; needlabel = false; }
			ofs << ' ' << i << ':' << m_thruster[i]->level_permanent;
		}
	if (!needlabel) ofs << endl;

	for (i = 0, needlabel = true; i < ndock; i++)
		if (dock[i]->mate) {
			if (needlabel) { ofs << "  DOCKINFO"; needlabel = false; }
			ofs << ' ' << i << ':' << dock[i]->matedock << ',' << dock[i]->mate->Name();
		}
	if (!needlabel) ofs << endl;

	for (i = 0, needlabel = true; i < ndock; i++)
		if (dock[i]->ids) {
			if (needlabel) { ofs << "  IDS"; needlabel = false; }
			ofs << ' ' << i << ':' << dock[i]->ids->GetStep() << ' ' << (int)(dock[i]->ids->GetRange()*0.001f);
		}
	if (!needlabel) ofs << endl;

	if (nnav) {
		ofs << "  NAVFREQ";
		for (i = 0; i < nnav; i++) ofs << ' ' << nav[i].step;
		ofs << endl;
	}
	if (xpdr)
		ofs << "  XPDR " << xpdr->GetStep() << endl;
	if (bFRrecord)
		ofs << "  FLIGHTDATA" << endl;
}

TOUCHDOWN_VTX *Vessel::HullvtxFirst ()
{
	next_hullvtx = 0;
	return (ntouchdown_vtx ? touchdown_vtx + next_hullvtx++ : NULL);
}

TOUCHDOWN_VTX *Vessel::HullvtxNext ()
{
	return (next_hullvtx < ntouchdown_vtx ? touchdown_vtx + next_hullvtx++ : NULL);
}

Vessel::LeanCam Vessel::camfwd;
Vessel::LeanCam Vessel::camleft;
Vessel::LeanCam Vessel::camright;

bool Vessel::rpressure = false;

// =======================================================================
// =======================================================================
// class VESSEL: module interface to vessel class

VESSEL::VESSEL (OBJHANDLE hvessel, int fmodel)
{
	vessel = (Vessel*)hvessel;
	flightmodel = (short)fmodel;
	version = 0;
}

OBJHANDLE VESSEL::Create (const char *name, const char *classname, const VESSELSTATUS &status)
{
	Vessel *vessel = new Vessel (g_psys, name, classname, status); TRACENEW
	g_pOrbiter->InsertVessel (vessel);
	return (OBJHANDLE)vessel;
}

const OBJHANDLE VESSEL::GetHandle () const
{
	return (OBJHANDLE)vessel;
}

char *VESSEL::GetName () const
{
	return (char*)vessel->Name();
}

char *VESSEL::GetClassName () const
{
	return vessel->classname;
}

int VESSEL::GetFlightModel () const
{
	return vessel->flightmodel;
}

int VESSEL::GetDamageModel () const
{
	// the configuration's DamageModel, unless ORBITER_DAMAGE=0 or 1 says otherwise (tests run with the damage
	// model as they say, whatever the build's Orbiter.cfg has)
	return structure::DamageEnabled() ? 1 : 0;
}

bool VESSEL::GetEnableFocus () const
{
	return vessel->GetEnableFocus ();
}

double VESSEL::GetSize () const
{
	return vessel->Size();
}

double VESSEL::GetClipRadius () const
{
	return vessel->ClipRadius();
}

void VESSEL::SetClipRadius (double rad) const
{
	vessel->SetClipRadius (rad);
}

double VESSEL::GetMass () const
{
	return vessel->Mass();
}

double VESSEL::GetEmptyMass () const
{
	return vessel->EmptyMass();
}

double VESSEL::GetMaxFuelMass () const
{
	TankSpec *ts = vessel->DefaultPropellantHandle();
	return (ts ? ts->maxmass : 0.0);
}

double VESSEL::GetFuelMass () const
{
	TankSpec *ts = vessel->DefaultPropellantHandle();
	return (ts ? ts->mass : 0.0);
}

double VESSEL::GetFuelRate () const
{
	TankSpec *ts = vessel->DefaultPropellantHandle();
	return (ts ? vessel->GetPropellantFlowrate (ts) : 0.0);
}

double VESSEL::GetISP () const
{
	return vessel->m_defaultIsp;
}

double VESSEL::GetMaxThrust (ENGINETYPE eng) const
{
	switch (eng) {
	case ENGINE_MAIN:     return vessel->GetThrusterGroupMaxth (THGROUP_MAIN);
	case ENGINE_RETRO:    return vessel->GetThrusterGroupMaxth (THGROUP_RETRO);
	case ENGINE_HOVER:    return vessel->GetThrusterGroupMaxth (THGROUP_HOVER);
	case ENGINE_ATTITUDE: return vessel->GetThrusterGroupMaxth (THGROUP_ATT_PITCHUP);
		// assuming all attitude thruster groups are defined with the same maxth
	default:              return 0.0;
	}
}

double VESSEL::GetEngineLevel (ENGINETYPE eng) const
{
	switch (eng) {
	case ENGINE_MAIN:	  return vessel->GetThrusterGroupLevel (THGROUP_MAIN);
	case ENGINE_RETRO:	  return vessel->GetThrusterGroupLevel (THGROUP_RETRO);
	case ENGINE_HOVER:	  return vessel->GetThrusterGroupLevel (THGROUP_HOVER);
	default:              return 0.0;
	}
}

double *VESSEL::GetMainThrustModPtr (void) const
{
	static double dummy = 0.0;
	return &dummy;
}

int VESSEL::GetAttitudeMode () const
{
	return vessel->AttMode();
}

bool VESSEL::SetAttitudeMode (int mode) const
{
	return vessel->SetAttMode (mode);
}

DWORD VESSEL::GetADCtrlMode () const
{
	return vessel->ctrlsurfmode;
}

void VESSEL::SetADCtrlMode (DWORD mode) const
{
	vessel->SetADCtrlMode (mode);
}

void VESSEL::GetAttitudeRotLevel (VECTOR3 &th) const
{
	th.x = GetThrusterGroupLevel (THGROUP_ATT_PITCHUP) - GetThrusterGroupLevel (THGROUP_ATT_PITCHDOWN);
	th.y = GetThrusterGroupLevel (THGROUP_ATT_YAWLEFT) - GetThrusterGroupLevel (THGROUP_ATT_YAWRIGHT);
	th.z = GetThrusterGroupLevel (THGROUP_ATT_BANKRIGHT) - GetThrusterGroupLevel (THGROUP_ATT_BANKLEFT);
}

void VESSEL::GetAttitudeLinLevel (VECTOR3 &th) const
{
	th.x = GetThrusterGroupLevel (THGROUP_ATT_RIGHT) - GetThrusterGroupLevel (THGROUP_ATT_LEFT);
	th.y = GetThrusterGroupLevel (THGROUP_ATT_UP) - GetThrusterGroupLevel (THGROUP_ATT_DOWN);
	th.z = GetThrusterGroupLevel (THGROUP_ATT_FORWARD) - GetThrusterGroupLevel (THGROUP_ATT_BACK);
}

int VESSEL::ToggleAttitudeMode () const
{
	return vessel->ToggleAttMode();
}

double VESSEL::GetManualControlLevel (THGROUP_TYPE thgt, DWORD mode, DWORD device) const
{
	static int revmode[3] = {0,2,1};

	double lvl = g_pOrbiter->ManCtrlLevel (thgt, device);
	int md;
	switch (mode) {
	case MANCTRL_ATTMODE: md = vessel->attmode && g_pOrbiter->TurnAndMove () ? 3 : vessel->attmode; break;
	case MANCTRL_REVMODE: md = revmode[vessel->attmode]; break;
	case MANCTRL_ROTMODE: md = 1; break;
	case MANCTRL_LINMODE: md = 2; break;
	case MANCTRL_ANYMODE: md = 3; break;
	}
	if (thgt >= THGROUP_ATT_PITCHUP && thgt <= THGROUP_ATT_BANKRIGHT)
		return ((md & 1) ? lvl : 0);
	if (thgt >= THGROUP_ATT_RIGHT && thgt <= THGROUP_ATT_BACK)
		return ((md & 2) ? lvl : 0);
	return 0;
}


double VESSEL::GetCOG_elev () const
{
	return vessel->cog_elev;
}

void VESSEL::GetCrossSections (VECTOR3 &cs) const
{
	cs.x = vessel->cs.x;
	cs.y = vessel->cs.y;
	cs.z = vessel->cs.z;
}

void VESSEL::GetCW (double &cw_z_pos, double &cw_z_neg, double &cw_x, double &cw_y) const
{
	cw_z_pos = vessel->CWz[0];
	cw_z_neg = vessel->CWz[1];
	cw_x     = vessel->CWx;
	cw_y     = vessel->CWy;
}

double VESSEL::GetWingAspect () const
{
	return vessel->wingaspect;
}

double VESSEL::GetWingEffectiveness () const
{
	return vessel->wingeff;
}

void VESSEL::GetRotDrag (VECTOR3 &rd) const
{
	rd.x = vessel->rdrag.x;
	rd.y = vessel->rdrag.y;
	rd.z = vessel->rdrag.z;
}

void VESSEL::GetPMI (VECTOR3 &pmi) const
{
	Vector p (vessel->OwnPMI());
	pmi.x = p.x;
	pmi.y = p.y;
	pmi.z = p.z;
}

void VESSEL::GetCameraOffset (VECTOR3 &co) const
{
	co.x = vessel->campos.x;
	co.y = vessel->campos.y;
	co.z = vessel->campos.z;
}

void VESSEL::GetCameraDefaultDirection (VECTOR3 &cd) const
{
	cd.x = vessel->camdir0.x;
	cd.y = vessel->camdir0.y;
	cd.z = vessel->camdir0.z;
}

double VESSEL::GetAtmTemperature () const
{
	return (vessel->sp.is_in_atm ? vessel->sp.atmT : 0.0);
}

double VESSEL::GetAtmDensity () const
{
	return (vessel->sp.is_in_atm ? vessel->sp.atmrho : 0.0);
}

double VESSEL::GetAtmPressure () const
{
	return (vessel->sp.is_in_atm ? vessel->sp.atmp : 0.0);
}

double VESSEL::GetDynPressure () const
{
	return (vessel->sp.is_in_atm ? vessel->sp.dynp : 0.0);
}

double VESSEL::GetMachNumber () const
{
	return (vessel->sp.is_in_atm ? vessel->sp.atmM : 0.0);
}

void VESSEL::GetStatus (VESSELSTATUS &status) const
{
	vessel->GetState (status);
}

void VESSEL::GetStatusEx (void *status) const
{
	vessel->GetStateEx (status);
}

DWORD VESSEL::GetFlightStatus () const
{
	DWORD status = (vessel->fstatus == FLIGHTSTATUS_LANDED ? 0x1:0x0);
	if (vessel->supervessel) status |= 0x2;
	return status;
}

const OBJHANDLE VESSEL::GetGravityRef () const
{
	return (OBJHANDLE)vessel->cbody;
}

const OBJHANDLE VESSEL::GetSurfaceRef () const
{
	const SurfParam *sp = vessel->GetSurfParam();
	if (sp)	return (OBJHANDLE)sp->ref;
	else return NULL;
}

const OBJHANDLE VESSEL::GetAtmRef () const
{
	return (vessel->sp.is_in_atm ? (OBJHANDLE)vessel->GetSurfParam()->ref : 0);
}

void VESSEL::GetGlobalPos (VECTOR3 &pos) const
{
	pos.x = vessel->s0->pos.x;
	pos.y = vessel->s0->pos.y;
	pos.z = vessel->s0->pos.z;
}

void VESSEL::GetGlobalVel (VECTOR3 &vel) const
{
	vel.x = vessel->s0->vel.x;
	vel.y = vessel->s0->vel.y;
	vel.z = vessel->s0->vel.z;
}

void VESSEL::GetRelativePos (OBJHANDLE hRef, VECTOR3 &pos) const
{
	Vector dp (vessel->GPos() - ((Body*)hRef)->GPos());
	pos.x = dp.x;
	pos.y = dp.y;
	pos.z = dp.z;
}

void VESSEL::GetRelativeVel (OBJHANDLE hRef, VECTOR3 &vel) const
{
	Vector dv (vessel->GVel() - ((Body*)hRef)->GVel());
	vel.x = dv.x;
	vel.y = dv.y;
	vel.z = dv.z;
}

void VESSEL::GetLinearMoment (VECTOR3 &F) const
{
	F.x = vessel->Flin.x;
	F.y = vessel->Flin.y;
	F.z = vessel->Flin.z;
}

void VESSEL::GetAngularVel (VECTOR3 &avel) const
{
	avel.x = vessel->s0->omega.x;
	avel.y = vessel->s0->omega.y;
	avel.z = vessel->s0->omega.z;
}

void VESSEL::SetAngularVel (const VECTOR3 &avel) const
{
	vessel->SetAngVel (MakeVector (avel));
}

void VESSEL::GetAngularAcc (VECTOR3 &aacc) const
{
	aacc.x = vessel->arot.x;
	aacc.y = vessel->arot.y;
	aacc.z = vessel->arot.z;
}

void VESSEL::GetAngularMoment (VECTOR3 &amom) const
{
	amom.x = vessel->Amom.x;
	amom.y = vessel->Amom.y;
	amom.z = vessel->Amom.z;
}

void VESSEL::GetGlobalOrientation (VECTOR3 &arot) const
{
	EulerAngles (vessel->s0->R, arot);
}

void VESSEL::SetGlobalOrientation (const VECTOR3 &arot) const
{
	vessel->SetGlobalOrientation (MakeVector (arot));
}

OBJHANDLE VESSEL::GetEquPos (double &longitude, double &latitude, double &radius) const
{
	const SurfParam *sp = vessel->GetSurfParam();
	if (sp) {
		longitude = sp->lng;
		latitude  = sp->lat;
		radius    = sp->rad;
		return (OBJHANDLE)sp->ref;
	} else {
		return NULL;
	}
}

double VESSEL::GetAltitude (void) const
{
	const SurfParam *sp = vessel->GetSurfParam();
	if (sp) return sp->alt0;
	else    return 0.0;
}

double VESSEL::GetAltitude (AltitudeMode mode, int *reslvl)
{
	const SurfParam *sp = vessel->GetSurfParam();
	if (sp) {
		if (mode == ALTMODE_MEANRAD) {
			if (reslvl) *reslvl = 0;
			return sp->alt0;
		} else {
			if (reslvl) *reslvl = sp->elev_lvl;
			return sp->alt;
		}
	} else {
		if (reslvl) *reslvl = 0;
		return 0.0;
	}
}

double VESSEL::GetGroundspeed () const
{
	const SurfParam *sp = vessel->GetSurfParam();
	if (sp) return sp->groundspd;
	else    return 0.0;
}

bool VESSEL::GetGroundspeedVector (REFFRAME frame, VECTOR3 &v) const
{
	const SurfParam *sp = vessel->GetSurfParam();
	if (sp) {
		switch (frame) {
		case FRAME_GLOBAL:
			v.x = sp->groundvel_glob.x, v.y = sp->groundvel_glob.y, v.z = sp->groundvel_glob.z;
			return true;
		case FRAME_LOCAL:
			v.x = sp->groundvel_ship.x, v.y = sp->groundvel_ship.y, v.z = sp->groundvel_ship.z;
			return true;
		case FRAME_REFLOCAL: {
			Vector hvel (tmul (sp->ref->GRot(), sp->groundvel_glob));
			v.x = hvel.x, v.y = hvel.y, v.z = hvel.z;
			} return true;
		case FRAME_HORIZON: {
			Vector hvel (tmul (sp->ref->GRot(), sp->groundvel_glob));
			hvel.Set (mul (sp->L2H, hvel));
			v.x = hvel.x, v.y = hvel.y, v.z = hvel.z;
			} return true;
		default:
			v.x = v.y = v.z = 0.0;
			return false;
		}
	} else {
		v.x = v.y = v.z = 0.0;
		return false;
	}
}

double VESSEL::GetAirspeed (void) const
{
	const SurfParam *sp = vessel->GetSurfParam();
	if (sp) return sp->airspd;
	else    return 0.0;
}

bool VESSEL::GetAirspeedVector (REFFRAME frame, VECTOR3 &v) const
{
	const SurfParam *sp = vessel->GetSurfParam();
	if (sp) {
		switch (frame) {
		case FRAME_GLOBAL:
			v.x = sp->airvel_glob.x, v.y = sp->airvel_glob.y, v.z = sp->airvel_glob.z;
			return true;
		case FRAME_LOCAL:
			v.x = sp->airvel_ship.x, v.y = sp->airvel_ship.y, v.z = sp->airvel_ship.z;
			return true;
		case FRAME_REFLOCAL: {
			Vector hvel (tmul (sp->ref->GRot(), sp->airvel_glob));
			v.x = hvel.x, v.y = hvel.y, v.z = hvel.z;
			} return true;
		case FRAME_HORIZON: {
			Vector hvel (tmul (sp->ref->GRot(), sp->airvel_glob));
			hvel.Set (mul (sp->L2H, hvel));
			v.x = hvel.x, v.y = hvel.y, v.z = hvel.z;
			} return true;
		default:
			v.x = v.y = v.z = 0.0;
			return false;
		}
	} else {
		v.x = v.y = v.z = 0.0;
		return false;
	}
}

bool VESSEL::GetShipAirspeedVector (VECTOR3 &v) const
{
	LOGOUT_OBSOLETE;
	const SurfParam *sp = vessel->GetSurfParam();
	if (sp) {
		v.x = sp->airvel_ship.x, v.y = sp->airvel_ship.y, v.z = sp->airvel_ship.z;
		return true;
	} else {
		v.x = v.y = v.z = 0.0;
		return false;
	}
}

bool VESSEL::GetHorizonAirspeedVector (VECTOR3 &v) const
{
	LOGOUT_OBSOLETE;
	const SurfParam *sp = vessel->GetSurfParam();
	if (sp) {
		Vector hvel (tmul (sp->ref->GRot(), sp->airvel_glob));
		hvel.Set (mul (sp->L2H, hvel));
		v.x = hvel.x, v.y = hvel.y, v.z = hvel.z;
		return true;
	} else {
		v.x = v.y = v.z = 0.0;
		return false;
	}
}

double VESSEL::GetAOA () const
{
	const SurfParam *sp = vessel->GetSurfParam();
	return sp ? -atan2 (sp->airvel_ship.y, sp->airvel_ship.z): 0.0;
}

double VESSEL::GetSlipAngle () const
{
	const SurfParam *sp = vessel->GetSurfParam();
	return sp ? -atan2 (sp->airvel_ship.x, sp->airvel_ship.z): 0.0;
}

double VESSEL::GetPitch () const
{
	const SurfParam *sp = vessel->GetSurfParam();
	return sp ? sp->pitch: 0.0;
}

double VESSEL::GetBank () const
{
	const SurfParam *sp = vessel->GetSurfParam();
	return sp ? sp->bank: 0.0;
}

double VESSEL::GetYaw () const
{
	const SurfParam *sp = vessel->GetSurfParam();
	return sp ? sp->dir: 0.0;
}

double VESSEL::GetSurfaceElevation () const
{
	const SurfParam *sp = vessel->GetSurfParam();
	return sp ? sp->elev: 0.0;
}

VECTOR3 VESSEL::GetSurfaceNormal () const
{
	const SurfParam *sp = vessel->GetSurfParam();
	return sp ? _V(sp->surfnml.x, sp->surfnml.y, sp->surfnml.z): _V(0,0,0);
}

double VESSEL::GetLift (void) const
{
	return vessel->Lift;
}

double VESSEL::GetDrag (void) const
{
	return vessel->Drag;
}

double VESSEL::GetSideForce() const
{
	return vessel->SideForce;
}

bool VESSEL::GetWeightVector (VECTOR3 &G) const
{
	static Vector F;
	bool bWeight = vessel->GetWeightVector (F);
	CopyVector (F, G);
	return bWeight;
}

bool VESSEL::GetThrustVector (VECTOR3 &T) const
{
	static Vector F;
	bool bThrust = vessel->GetThrustVector (F);
	CopyVector (F, T);
	return bThrust;
}

bool VESSEL::GetLiftVector (VECTOR3 &L) const
{
	static Vector F;
	bool bLift = vessel->GetLiftVector (F);
	CopyVector (F, L);
	return bLift;
}

bool VESSEL::GetDragVector (VECTOR3 &D) const
{
	static Vector F;
	bool bDrag = vessel->GetDragVector (F);
	CopyVector (F, D);
	return bDrag;
}

bool VESSEL::GetSideForceVector(VECTOR3 &SF) const
{
	static Vector F;
	bool bSideForce = vessel->GetSideForceVector(F);
	CopyVector(F, SF);
	return bSideForce;
}

bool VESSEL::GetForceVector (VECTOR3 &F) const
{
	static Vector FF;
	bool bForce = vessel->GetForceVector (FF);
	CopyVector (FF, F);
	return bForce;
}

void VESSEL::GetFeltAcceleration (VECTOR3 &a, VECTOR3 *aa) const
{
	Vector l, r;
	vessel->FeltAcceleration (l, r);
	CopyVector (l, a);
	if (aa) CopyVector (r, *aa);
}

bool VESSEL::GetTorqueVector (VECTOR3 &M) const
{
	static Vector F;
	bool bTorque = vessel->GetTorqueVector (F);
	CopyVector (F, M);
	return bTorque;
}

OBJHANDLE VESSEL::GetElements (ELEMENTS &el, double &mjd_ref) const
{
	const Elements *els = vessel->Els();
	if (els) {
		el.a      = els->a;
		el.e      = els->e;
		el.i      = els->i;
		el.theta  = els->theta;
		el.omegab = els->omegab;
		el.L      = els->L;
		mjd_ref   = els->MJDepoch();
		return (OBJHANDLE)vessel->cbody;
	} else {
		return NULL;
	}
}

bool VESSEL::GetElements (OBJHANDLE hRef, ELEMENTS &el, ORBITPARAM *prm, double mjd_ref, int frame) const
{
	const CelestialBody *ref = (hRef ? (CelestialBody*)hRef : vessel->cbody);
	Elements els (1, 0, 0, 0, 0, 0, mjd_ref ? mjd_ref : td.MJD0);
	els.SetMasses (0, ref->Mass());
	Vector p (vessel->GPos()-ref->GPos());
	Vector v (vessel->GVel()-ref->GVel());

	// rotate ecliptic -> equatorial frame
	if (frame == FRAME_EQU) {
		p = tmul (ref->RotObliq(), p);
		v = tmul (ref->RotObliq(), v);
	}
	// calculate primary elements
	els.Calculate (p, v, td.SimT0);
	el.a      = els.a;
	el.e      = els.e;
	el.i      = els.i;
	el.theta  = els.theta;
	el.omegab = els.omegab;
	el.L      = els.L;

	// retrieve additional parameters, if requested
	if (prm) {
		prm->SMi = els.SMi();
		prm->PeD = els.PeDist();
		prm->ApD = (els.e < 1.0 ? els.ApDist() : 0.0);
		prm->MnA = els.MeanAnm();
		prm->TrA = els.TrueAnm();
		prm->MnL = els.MeanLng();
		prm->TrL = els.TrueLng();
		prm->EcA = els.EccAnm();
		prm->Lec = els.LinEcc();
		prm->T = (els.e < 1.0 ? els.OrbitT() : 0.0);
		prm->PeT = els.PeT();
		prm->ApT = (els.e < 1.0 ? els.ApT() : 0.0);
	}
	return true;
}

bool VESSEL::SetElements (OBJHANDLE hRef, const ELEMENTS &el, ORBITPARAM *prm, double mjd_ref, int frame) const
{
	const CelestialBody *ref = (hRef ? (CelestialBody*)hRef : vessel->cbody);
	Elements els;
	if (!mjd_ref) mjd_ref = td.MJD0;
	els.Set (el.a, el.e, el.i, el.theta, el.omegab, el.L, mjd_ref);
	els.Setup (0, ref->Mass(), mjd_ref);
	Vector p, v;
	if (prm) {
		els.Update (p, v);
		prm->SMi = els.SMi();
		prm->PeD = els.PeDist();
		prm->ApD = (els.e < 1.0 ? els.ApDist() : 0.0);
		prm->MnA = els.MeanAnm();
		prm->TrA = els.TrueAnm();
		prm->MnL = els.MeanLng();
		prm->TrL = els.TrueLng();
		prm->EcA = els.EccAnm();
		prm->Lec = els.LinEcc();
		prm->T = (els.e < 1.0 ? els.OrbitT() : 0.0);
		prm->PeT = els.PeT();
		prm->ApT = (els.e < 1.0 ? els.ApT() : 0.0);
	} else {
		els.PosVel (p, v, td.SimT0);
	}
	if (frame == FRAME_EQU) { // rotate equatorial -> ecliptic frame
		p = mul (ref->RotObliq(), p);
		v = mul (ref->RotObliq(), v);
	}
	if (p.length() < ref->Size())
		return false; // don't allow vessel below planet surface

	vessel->RPlace (p + ref->GPos(), v + ref->GVel());

	return true;
}

OBJHANDLE VESSEL::GetArgPer (double &arg) const
{
	const Elements *els = vessel->Els();
	if (els) {
		arg = els->ArgPer();
		return (OBJHANDLE)vessel->cbody;
	} else return NULL;
}

OBJHANDLE VESSEL::GetSMi (double &smi) const
{
	const Elements *els = vessel->Els();
	if (els) {
		smi = els->SMi();
		return (OBJHANDLE)vessel->cbody;
	} else return NULL;
}

OBJHANDLE VESSEL::GetApDist (double &apdist) const
{
	const Elements *els = vessel->Els();
	if (els) {
		apdist = els->ApDist();
		return (OBJHANDLE)vessel->cbody;
	} else return NULL;
}

OBJHANDLE VESSEL::GetPeDist (double &pedist) const
{
	const Elements *els = vessel->Els();
	if (els) {
		pedist = els->PeDist();
		return (OBJHANDLE)vessel->cbody;
	} else return NULL;
}

void VESSEL::SetEnableFocus (bool enable) const
{
	vessel->SetEnableFocus (enable);
}

void VESSEL::SetSize (double size) const
{
	vessel->SetSize (size);
}

void VESSEL::SetVisibilityLimit (double vislimit, double spotlimit) const
{
	vessel->vislimit = vislimit;
	vessel->spotlimit = (spotlimit >= 0 ? spotlimit : vislimit);
}

void VESSEL::SetEmptyMass (double m) const
{
	vessel->SetEmptyMass (m);
}

void VESSEL::SetMaxFuelMass (double mass) const
{
	TankSpec *ts = vessel->DefaultPropellantHandle();
	if (ts) vessel->SetPropellantMaxMass (ts, mass);
	else    vessel->CreatePropellantResource (mass);
}

void VESSEL::SetFuelMass (double mass) const
{
	TankSpec *ts = vessel->DefaultPropellantHandle();
	if (ts) vessel->SetPropellantMass (ts, mass);
}

bool VESSEL::SetGravityGradientDamping (double damp) const
{
	return vessel->SetGravityGradientDamping (damp);
}

double VESSEL::GetGravityGradientDamping () const
{
	return vessel->GetGravityGradientDamping ();
}

void VESSEL::SetISP (double isp) const
{
	vessel->m_defaultIsp = isp;
}

void VESSEL::SetMaxThrust (ENGINETYPE eng, double th) const
{
	// obsolete; we are translating this into the new thruster interface
	// for backward compatibility

	switch (eng) {
	case ENGINE_MAIN:
	case ENGINE_RETRO:
	case ENGINE_HOVER:
		vessel->SetMaxThrust_old (eng, th);
		break;
	case ENGINE_ATTITUDE:
		vessel->CreateDefaultAttitudeSet (th);
		break;
	}
}

void VESSEL::SetEngineLevel (ENGINETYPE eng, double level) const
{
	// OBSOLETE: replaced by SetThrusterGroupLevel

	switch (eng) {
	case ENGINE_RETRO:
		level = -level; // fall through
	case ENGINE_MAIN:
		if (level >= 0) { 
			vessel->SetThrusterGroupLevel (THGROUP_MAIN, level);
			vessel->SetThrusterGroupLevel (THGROUP_RETRO, 0.0);
		} else {
			vessel->SetThrusterGroupLevel (THGROUP_MAIN, 0.0);
			vessel->SetThrusterGroupLevel (THGROUP_RETRO, -level);
		}
		break;
	case ENGINE_HOVER:
		vessel->SetThrusterGroupLevel (THGROUP_HOVER, level);
		break;
	}
}

void VESSEL::IncEngineLevel (ENGINETYPE eng, double dlevel) const
{
	// OBSOLETE: replaced by IncThrusterGroupLevel

	if (eng <= ENGINE_HOVER)
		vessel->IncThrusterGroupLevel ((THGROUP_TYPE)eng, dlevel);
	// relying on the fact that for main, retro and hover engines
	// ENGINETYPE and THGROUP_TYPE enums are equivalent
}

void VESSEL::SetAttitudeRotLevel (const VECTOR3 &th) const
{
	// First, zero all attitude thruster levels
	for (THGROUP_TYPE thg = THGROUP_ATT_PITCHUP; thg <= THGROUP_ATT_BANKRIGHT; thg = (THGROUP_TYPE)(thg+1))
		SetThrusterGroupLevel (thg, 0.0);
	
	// Then add the commanded levels
	if (th.x >= 0.0) IncThrusterGroupLevel (THGROUP_ATT_PITCHUP,    th.x);
	else             IncThrusterGroupLevel (THGROUP_ATT_PITCHDOWN, -th.x);
	if (th.y >= 0.0) IncThrusterGroupLevel (THGROUP_ATT_YAWLEFT,    th.y);
	else             IncThrusterGroupLevel (THGROUP_ATT_YAWRIGHT,  -th.y);
	if (th.z >= 0.0) IncThrusterGroupLevel (THGROUP_ATT_BANKRIGHT,  th.z);
	else             IncThrusterGroupLevel (THGROUP_ATT_BANKLEFT,  -th.z);
}

void VESSEL::SetAttitudeRotLevel (int axis, double th) const
{
	switch (axis) {
	case 0: vessel->SetAttitudeRotX (th); break;
	case 1: vessel->SetAttitudeRotY (th); break;
	case 2: vessel->SetAttitudeRotZ (th); break;
	}
}

void VESSEL::SetAttitudeLinLevel (int axis, double th) const
{
	switch (axis) {
	case 0: vessel->SetAttitudeLinX (th); break;
	case 1: vessel->SetAttitudeLinY (th); break;
	case 2: vessel->SetAttitudeLinZ (th); break;
	}
}

void VESSEL::SetAttitudeLinLevel (const VECTOR3 &th) const
{
	vessel->SetAttitudeLinX (th.x);
	vessel->SetAttitudeLinY (th.y);
	vessel->SetAttitudeLinZ (th.z);
}

bool VESSEL::ActivateNavmode (int mode)
{
	return vessel->SetNavMode (mode);
}

bool VESSEL::DeactivateNavmode (int mode)
{
	return vessel->ClrNavMode (mode);
}

bool VESSEL::ToggleNavmode (int mode)
{
	return vessel->TglNavMode (mode);
}

bool VESSEL::GetNavmodeState (int mode)
{
	return vessel->NavModeActive (mode);
}

bool VESSEL::GetHoverHoldAltitude (double &alt, bool &terrainalt)
{
	bool active = vessel->NavModeActive (NAVMODE_HOLDALT);
	if (active) {
		alt = vessel->hoverhold.alt;
		terrainalt = vessel->hoverhold.terrain;
	}
	return active;
}

void VESSEL::SetHoverHoldAltitude (double alt, bool terrainalt)
{
	vessel->SetHoverHoldAltitude (alt, terrainalt);
}

void VESSEL::SetCOG_elev (double cog) const
{
	vessel->cog_elev = cog;
}

void VESSEL::SetCrossSections (const VECTOR3 &cs) const
{
	vessel->cs.Set (cs.x, cs.y, cs.z);
	vessel->vd_forw = cs.z * 0.5*vessel->CWz[0];
	vessel->vd_back = cs.z * 0.5*vessel->CWz[1];
	vessel->vd_vert = cs.y * 0.5*vessel->CWy;
	vessel->vd_side = cs.x * 0.5*vessel->CWx;
}

void VESSEL::SetCW (double cw_z_pos, double cw_z_neg, double cw_x, double cw_y) const
{
	vessel->CWz[0] = cw_z_pos;
	vessel->CWz[1] = cw_z_neg;
	vessel->CWx    = cw_x;
	vessel->CWy    = cw_y;
	vessel->bCWexplicit = true;

	vessel->vd_forw = vessel->cs.z * 0.5*vessel->CWz[0];
	vessel->vd_back = vessel->cs.z * 0.5*vessel->CWz[1];
	vessel->vd_vert = vessel->cs.y * 0.5*vessel->CWy;
	vessel->vd_side = vessel->cs.x * 0.5*vessel->CWx;
}

void VESSEL::SetWingAspect (double aspect) const
{
	vessel->wingaspect = aspect;
	vessel->wingfactor = aspect * vessel->wingeff;
}

void VESSEL::SetWingEffectiveness (double eff) const
{
	vessel->wingeff = eff;
	vessel->wingfactor = vessel->wingaspect * eff;
}

void VESSEL::SetRotDrag (const VECTOR3 &rd) const
{
	vessel->rdrag.Set (rd.x, rd.y, rd.z);
}

double VESSEL::GetPitchMomentScale () const
{
	return vessel->pitch_moment_scale;
}

void VESSEL::SetPitchMomentScale (double scale) const
{
	vessel->pitch_moment_scale = scale;
}

double VESSEL::GetYawMomentScale () const
{
	return vessel->bank_moment_scale;
}

void VESSEL::SetYawMomentScale (double scale) const
{
	vessel->bank_moment_scale = scale;
}

double VESSEL::GetBankMomentScale () const
{
	LOGOUT_OBSOLETE;
	return vessel->bank_moment_scale;
}

void VESSEL::SetBankMomentScale (double scale) const
{
	LOGOUT_OBSOLETE;
	vessel->bank_moment_scale = scale;
}

void VESSEL::SetPMI (const VECTOR3 &pmi) const
{
	vessel->SetOwnPMI (Vector (pmi.x, pmi.y, pmi.z));
}

void VESSEL::IncludeAttachedMass (bool include) const
{
	vessel->IncludeAttachedMass (include);
}

bool VESSEL::AttachedMassIncluded () const
{
	return vessel->AttachedMassIncluded ();
}

void VESSEL::SetAlbedoRGB (const VECTOR3 &albedo) const
{
	vessel->albedo.Set(albedo.x, albedo.y, albedo.z);
}

double VESSEL::GetTrimScale () const
{
	return vessel->trim_scale;
}

void VESSEL::SetTrimScale (double scale) const
{
	vessel->trim_scale = scale;
	vessel->bElevTrim = (scale > 0);
}

void VESSEL::SetCameraOffset (const VECTOR3 &co) const
{
	vessel->campos.Set (co.x, co.y, co.z);
}

void VESSEL::SetCameraDefaultDirection (const VECTOR3 &cd) const
{
	vessel->camdir0.Set (cd.x, cd.y, cd.z);
	vessel->camtilt0 = 0;
	if (vessel == g_focusobj) g_camera->SetDefaultCockpitDir (vessel->camdir0);
}

void VESSEL::SetCameraDefaultDirection (const VECTOR3 &cd, double tilt) const
{
	vessel->camdir0.Set (cd.x, cd.y, cd.z);
	vessel->camtilt0 = tilt;
	if (vessel == g_focusobj) g_camera->SetDefaultCockpitDir (vessel->camdir0, tilt);
}

void VESSEL::SetCameraRotationRange (double left, double right, double up, double down) const
{
	vessel->camdp_left = left;
	vessel->camdp_right = right;
	vessel->camdt_up = up;
	vessel->camdt_down = down;
}

void VESSEL::SetCameraCatchAngle (double cangle) const
{
	vessel->camcatchangle = cangle;
	if (vessel == g_focusobj) g_camera->SetCatchAngle (cangle);
}

void VESSEL::SetCameraStrapped (bool strapped) const
{
	vessel->camstrapped = strapped;
}

void VESSEL::SetCameraShiftRange (const VECTOR3 &forward, const VECTOR3 &left, const VECTOR3 &right) const
{
	vessel->SetCameraShiftRange (forward, left, right);
}

void VESSEL::SetCameraMovement (const VECTOR3 &fwdpos, double fwdphi, double fwdtht,
	const VECTOR3 &lpos, double lphi, double ltht,
	const VECTOR3 &rpos, double rphi, double rtht) const
{
	vessel->SetCameraMovement (fwdpos, fwdphi, fwdtht, lpos, lphi, ltht, rpos, rphi, rtht);
}

void VESSEL::TriggerPanelRedrawArea (int panel_id, int area_id)
{
	if (g_pane && vessel == g_focusobj)
		g_pane->TriggerPanelRedrawArea (panel_id, area_id);
}

void VESSEL::TriggerRedrawArea (int panel_id, int vc_id, int area_id)
{
	if (g_pane && vessel == g_focusobj)
		g_pane->TriggerRedrawArea (panel_id, vc_id, area_id);
}

void VESSEL::SetLiftCoeffFunc (LiftCoeffFunc lcf) const
{
	vessel->LiftCoeff = lcf;
}

DOCKHANDLE VESSEL::CreateDock (const VECTOR3 &pos, const VECTOR3 &dir, const VECTOR3 &rot) const
{
	return (DOCKHANDLE)vessel->CreateDock (MakeVector (pos), MakeVector (dir), MakeVector (rot));
}

bool VESSEL::DelDock (DOCKHANDLE hDock) const
{
	return vessel->DelDock ((PortSpec*)hDock);
}

void VESSEL::ClearDockDefinitions () const
{
	vessel->ClearDockDefinitions();
}

void VESSEL::SetDockParams (const VECTOR3 &pos, const VECTOR3 &dir, const VECTOR3 &rot) const
{
	if (!vessel->ndock)
		vessel->CreateDock (MakeVector (pos), MakeVector (dir), MakeVector (rot));
	else
		vessel->SetDockParams (vessel->dock[0], MakeVector (pos), MakeVector (dir), MakeVector (rot));
}

void VESSEL::SetDockParams (DOCKHANDLE dock, const VECTOR3 &pos, const VECTOR3 &dir, const VECTOR3 &rot) const
{
	vessel->SetDockParams ((PortSpec*)dock, MakeVector (pos), MakeVector (dir), MakeVector (rot));
}

void VESSEL::GetDockParams (DOCKHANDLE dock, VECTOR3 &pos, VECTOR3 &dir, VECTOR3 &rot) const
{
	PortSpec *ps = (PortSpec*)dock;
	pos.x = ps->ref.x, pos.y = ps->ref.y, pos.z = ps->ref.z;
	dir.x = ps->dir.x, dir.y = ps->dir.y, dir.z = ps->dir.z;
	rot.x = ps->rot.x, rot.y = ps->rot.y, rot.z = ps->rot.z;
}

UINT VESSEL::DockCount () const
{
	return vessel->ndock;
}

DOCKHANDLE VESSEL::GetDockHandle (UINT n) const
{
	return (DOCKHANDLE)(n < vessel->ndock ? vessel->GetDockParams(n) : 0);
}

OBJHANDLE VESSEL::GetDockStatus (DOCKHANDLE dock) const
{
	return (OBJHANDLE)((PortSpec*)dock)->mate;
}

UINT VESSEL::DockingStatus (UINT port) const
{
	if (port >= vessel->ndock) return 0;
	return (vessel->GetDockParams(port)->mate ? 1 : 0);
}

void VESSEL::MoveDock(DOCKHANDLE hDock, const VECTOR3& pos, const VECTOR3& dir, const VECTOR3& rot)
{
	vessel->MoveDock((PortSpec*)hDock, MakeVector(pos), MakeVector(dir), MakeVector(rot));
}

DOCKHANDLE VESSEL::GetProxyDock(DOCKHANDLE hDock) const
{
	return (DOCKHANDLE)vessel->GetProxyDock((PortSpec*)hDock);
}

int VESSEL::GetDockIndex(DOCKHANDLE hDock) const
{
	for (int i = 0; i < vessel->ndock; i++) if (vessel->dock[i] == hDock) return i;
	return -1;
}

bool VESSEL::GetTargetDockAlignment(DOCKHANDLE pD, DOCKHANDLE pT, VECTOR3* ofs, VECTOR3* dir, VECTOR3* rot, VECTOR3* vel) const
{
	Vector o, d, r, v;
	Vector* op = ofs ? &o : nullptr; Vector* dp = dir ? &d : nullptr;
	Vector* rp = rot ? &r : nullptr; Vector* vp = vel ? &v : nullptr;
	if (vessel->GetTargetDockAlignment((PortSpec*)pD, (PortSpec*)pT, op, dp, rp, vp)) {
		if (ofs) { ofs->x = o.x; ofs->y = o.y; ofs->z = o.z; }
		if (dir) { dir->x = d.x; dir->y = d.y; dir->z = d.z; }
		if (rot) { rot->x = r.x; rot->y = r.y; rot->z = r.z; }
		if (vel) { vel->x = v.x; vel->y = v.y; vel->z = v.z; }
		return true;
	}
	return false;
}

int VESSEL::Dock (OBJHANDLE target, UINT n, UINT tgtn, UINT mode) const
{
	return vessel->Dock ((Vessel*)target, n, tgtn, mode);
}

int VESSEL::Dock(DOCKHANDLE hSrc, DOCKHANDLE hTgt, DWORD mode) const
{
	Vessel* pS = ((PortSpec*)hSrc)->owner;
	Vessel* pT = ((PortSpec*)hTgt)->owner;
	int n = -1, t = -1;
	for (int i = 0; i < pS->ndock; i++) if (pS->dock[i] == ((PortSpec*)hSrc)) { n = i; break; }
	for (int i = 0; i < pT->ndock; i++) if (pT->dock[i] == ((PortSpec*)hTgt)) { t = i; break; }
	if (n >= 0 && t >= 0) return vessel->Dock(pT, n, t, mode);
	return -4;
}

bool VESSEL::Undock (UINT n, const OBJHANDLE exclude) const
{
	return vessel->Undock (n, (Vessel*)exclude);
}

void VESSEL::SetDockMode (int mode) const
{
	vessel->SetDockMode (mode);
}

ATTACHMENTHANDLE VESSEL::CreateAttachment (bool toparent, const VECTOR3 &pos, const VECTOR3 &dir, const VECTOR3 &rot, const char *id, bool loose) const
{
	return (ATTACHMENTHANDLE)vessel->CreateAttachment (toparent, MakeVector (pos), MakeVector (dir), MakeVector (rot), id, loose);
}

bool VESSEL::DelAttachment (ATTACHMENTHANDLE attachment) const
{
	return vessel->DelAttachment ((AttachmentSpec*)attachment);
}

void VESSEL::ClearAttachments () const
{
	vessel->ClearAttachments();
}

void VESSEL::SetAttachmentParams (ATTACHMENTHANDLE attachment, const VECTOR3 &pos, const VECTOR3 &dir, const VECTOR3 &rot) const
{
	vessel->SetAttachmentParams ((AttachmentSpec*)attachment, MakeVector (pos), MakeVector (dir), MakeVector (rot));
}

void VESSEL::GetAttachmentParams (ATTACHMENTHANDLE attachment, VECTOR3 &pos, VECTOR3 &dir, VECTOR3 &rot) const
{
	AttachmentSpec *as = (AttachmentSpec*)attachment;
	pos.x = as->ref.x, pos.y = as->ref.y, pos.z = as->ref.z;
	dir.x = as->dir.x, dir.y = as->dir.y, dir.z = as->dir.z;
	rot.x = as->rot.x, rot.y = as->rot.y, rot.z = as->rot.z;
}

const char *VESSEL::GetAttachmentId (ATTACHMENTHANDLE attachment) const
{
	return ((AttachmentSpec*)attachment)->id;
}

OBJHANDLE VESSEL::GetAttachmentStatus (ATTACHMENTHANDLE attachment) const
{
	return (OBJHANDLE)((AttachmentSpec*)attachment)->mate;
}

bool VESSEL::AttachChild (OBJHANDLE child, ATTACHMENTHANDLE attachment, ATTACHMENTHANDLE child_attachment) const
{
	return vessel->AttachChild ((Vessel*)child, (AttachmentSpec*)attachment, (AttachmentSpec*)child_attachment);
}

bool VESSEL::DetachChild (ATTACHMENTHANDLE attachment, double vel) const
{
	return vessel->DetachChild ((AttachmentSpec*)attachment, vel);
}

DWORD VESSEL::AttachmentCount (bool toparent) const
{
	return (toparent ? vessel->npattach : vessel->ncattach);
}

DWORD VESSEL::GetAttachmentIndex (ATTACHMENTHANDLE attachment) const
{
	return vessel->GetAttachmentIndex ((AttachmentSpec*)attachment);
}

ATTACHMENTHANDLE VESSEL::GetAttachmentHandle (bool toparent, DWORD i) const
{
	if (toparent) {
		return (i < vessel->npattach ? (ATTACHMENTHANDLE)vessel->pattach[i] : 0);
	} else {
		return (i < vessel->ncattach ? (ATTACHMENTHANDLE)vessel->cattach[i] : 0);
	}
}

void VESSEL::AddBeacon (BEACONLIGHTSPEC *bs)
{
	vessel->AddBeacon (bs);
}

bool VESSEL::DelBeacon (BEACONLIGHTSPEC *bs)
{
	return vessel->DelBeacon (bs);
}

void VESSEL::ClearBeacons ()
{
	vessel->ClearBeacons ();
}

const BEACONLIGHTSPEC *VESSEL::GetBeacon (DWORD idx) const
{
	return vessel->GetBeacon (idx);
}

LightEmitter *VESSEL::AddPointLight (const VECTOR3 &pos, double range, double att0, double att1, double att2, COLOUR4 diffuse, COLOUR4 specular, COLOUR4 ambient) const
{
	return vessel->AddPointLight (pos, range, att0, att1, att2, diffuse, specular, ambient);
}

LightEmitter *VESSEL::AddSpotLight (const VECTOR3 &pos, const VECTOR3 &dir, double range, double att0, double att1, double att2, double umbra, double penumbra, COLOUR4 diffuse, COLOUR4 specular, COLOUR4 ambient) const
{
	return vessel->AddSpotLight (pos, dir, range, att0, att1, att2, umbra, penumbra, diffuse, specular, ambient);
}

DWORD VESSEL::LightEmitterCount () const
{
	return vessel->LightEmitterCount();
}

const LightEmitter *VESSEL::GetLightEmitter (DWORD i) const
{
	return (i < vessel->LightEmitterCount() ? vessel->GetLightEmitter(i) : NULL);
}

bool VESSEL::DelLightEmitter (LightEmitter *le) const
{
	return vessel->DelLightEmitter (le);
}

void VESSEL::ClearLightEmitters () const
{
	vessel->ClearLightEmitters();
}

bool VESSEL::GetSuperstructureCG (VECTOR3 &cg) const
{
	Vector vcg;
	bool ok = vessel->GetSuperStructCG (vcg);
	cg.x = vcg.x;
	cg.y = vcg.y;
	cg.z = vcg.z;
	return ok;
}

void VESSEL::SetTouchdownPoints (const VECTOR3 &pt1, const VECTOR3 &pt2, const VECTOR3 &pt3) const
{
	TOUCHDOWNVTX tdvtx[3];
	tdvtx[0].pos = pt1;
	tdvtx[1].pos = pt2;
	tdvtx[2].pos = pt3;
	for (DWORD i = 0; i < 3; i++) {
		tdvtx[i].stiffness = (vessel->emass == 1e3 ? 1e6 : vessel->emass*20.0);
		tdvtx[i].damping   = tdvtx[i].stiffness*0.1;
		tdvtx[i].mu        = vessel->mu;
		tdvtx[i].mu_lng    = vessel->mu_lng;
	}
	vessel->SetTouchdownPoints (tdvtx, 3);
}

void VESSEL::SetTouchdownPoints (const TOUCHDOWNVTX *tdvtx, DWORD ntdvtx) const
{
	dCHECK(ntdvtx >= 3, "VESSEL::SetTouchdownPoints: at least 3 points must be provided")
	vessel->SetTouchdownPoints (tdvtx, ntdvtx);
}

DWORD VESSEL::AddCollisionHull (const VECTOR3 *pt, DWORD npt) const
{
	return vessel->AddCollisionHull (pt, npt);
}

void VESSEL::ClearCollisionHulls () const
{
	vessel->SetCustomHulls (true);
}

void VESSEL::ResetCollisionHulls () const
{
	vessel->SetCustomHulls (false);
}

DWORD VESSEL::GetCollisionHullCount () const
{
	return (DWORD)vessel->Hulls().size();
}

bool VESSEL::PrepareParts () const
{
	return vessel->PrepareStructure ();
}

DWORD VESSEL::GetPartCount () const
{
	return (DWORD)vessel->Structure().Parts().size();
}

void VesselBase::GetWaterState (WATERSTATE *out, size_t size) const
{
	WATERSTATE w;
	const WaterState &s = water;
	w.nearWater = s.near, w.wet = s.wet;
	w.submerged = s.submerged, w.volume = s.volume, w.wetted = s.wetted, w.waterline = s.waterline;
	w.entrySpeed = s.entrySpeed, w.slamMax = s.slamMax, w.accMax = s.accMax, w.tWet = s.tWet;
	w.force = MakeVECTOR3 (s.F);
	w.substeps = s.substeps;
	w.afloat = s.afloat && fstatus == FLIGHTSTATUS_LANDED, w.flooded = s.flooded;
	w.contact = MakeVECTOR3 (s.contact), w.speed = s.speed;
	memcpy ((void*)out, &w, std::min (size, sizeof (w)));
}

bool VESSEL::GetWaterState (WATERSTATE *out, size_t size) const
{
	if (!out) return false;
	vessel->GetWaterState (out, size);
	return true;
}

bool VESSEL::GetPartInfo (DWORD idx, PARTINFO *info) const
{
	const std::vector<structure::Part> &parts = vessel->Structure().Parts();
	if (idx >= parts.size() || !info) return false;
	const structure::Part &p = parts[idx];
	memset (info, 0, sizeof(PARTINFO));
	strncpy (info->name, p.name.c_str(), sizeof(info->name) - 1);
	info->mass = p.mass;
	info->cg = _V(p.cg.x, p.cg.y, p.cg.z);
	info->radius = p.radius;
	info->parent = p.parent;
	info->loadfactor = p.loadFactor;
	info->strength = p.strength;
	info->nhull = (DWORD)p.hulls.size();
	info->projarea = _V(p.proj.x, p.proj.y, p.proj.z);
	info->flags = (vessel->PartLost ((int)idx) ? PART_LOST : 0) | (vessel->PartShown ((int)idx) ? 0 : PART_HIDDEN);
	info->load = vessel->PartLoad ((int)idx);
	info->temp = vessel->PartTemp ((int)idx);
	return true;
}

DWORD VESSEL::GetHeatPointCount () const
{
	return (DWORD)vessel->HeatPoints().Count ();
}

bool VESSEL::GetHeatPoint (DWORD idx, HEATPOINTINFO *info) const
{
	const heatpoints::Points &hp = vessel->HeatPoints ();
	if (idx >= hp.Count () || !info) return false;
	const heatpoints::Point &p = hp.At (idx);
	const heatpoints::State &s = hp.Now (idx);
	memset (info, 0, sizeof (HEATPOINTINFO));
	strncpy (info->name, p.name.c_str(), sizeof (info->name) - 1);
	info->pos = _V(p.pos.x, p.pos.y, p.pos.z);
	info->normal = _V(p.normal.x, p.normal.y, p.normal.z);
	info->temp = s.temp, info->maxtemp = p.maxTemp;
	info->flags = (s.exposed ? HEATPOINT_EXPOSED : 0) | (s.burnt ? HEATPOINT_BURNT : 0) | (s.lost ? HEATPOINT_LOST : 0) | (p.behind.empty () ? 0 : HEATPOINT_COVERED);
	return true;
}

bool VESSEL::OpenHeatPoint (const char *name, bool open) const
{
	heatpoints::Points &hp = vessel->HeatPoints ();
	for (size_t i = 0; i < hp.Count (); i++) if (name && hp.At (i).name == name) { hp.Now (i).open = open; return true; }
	return false;
}

int VESSEL::GetPartAt (const VECTOR3 &pos) const
{
	return vessel->Structure().PartAt (MakeVector (pos));
}

double VESSEL::GetTouchdownCompression (DWORD idx) const
{
	return vessel->TouchdownCompression (idx);
}

DWORD VESSEL::BreakPart (DWORD idx, double vsep) const
{
	return (DWORD)vessel->BreakPart ((int)idx, vsep);
}

static maneuver::Node MakeNode (const MANEUVERNODE &n)
{
	maneuver::Node node;
	node.mjd = n.mjd;
	node.dv = MakeVector (n.dv);
	node.autoburn = n.autoburn;
	return node;
}

DWORD VESSEL::AddManeuverNode (const MANEUVERNODE &node) const
{
	return vessel->AddManeuverNode (MakeNode (node));
}

DWORD VESSEL::GetManeuverNodeCount () const
{
	return (DWORD)vessel->ManeuverNodes().size();
}

bool VESSEL::GetManeuverNode (DWORD idx, MANEUVERNODE &node) const
{
	const auto &nodes = vessel->ManeuverNodes();
	if (idx >= nodes.size()) return false;
	node.mjd = nodes[idx].mjd;
	node.dv = _V(nodes[idx].dv.x, nodes[idx].dv.y, nodes[idx].dv.z);
	node.autoburn = nodes[idx].autoburn;
	return true;
}

bool VESSEL::SetManeuverNode (DWORD idx, const MANEUVERNODE &node) const
{
	maneuver::Node n (MakeNode (node));
	if (idx < vessel->ManeuverNodes().size()) n.ref = vessel->ManeuverNodes()[idx].ref;
	return vessel->SetManeuverNode (idx, n);
}

bool VESSEL::DelManeuverNode (DWORD idx) const
{
	return vessel->DelManeuverNode (idx);
}

void VESSEL::ClearManeuverNodes () const
{
	vessel->ClearManeuverNodes ();
}

void VESSEL::GetTouchdownPoints (VECTOR3 &pt1, VECTOR3 &pt2, VECTOR3 &pt3) const
{
	CopyVector (vessel->touchdown_vtx[0].pos, pt1);
	CopyVector (vessel->touchdown_vtx[1].pos, pt2);
	CopyVector (vessel->touchdown_vtx[2].pos, pt3);
}

bool VESSEL::GetTouchdownPoint (TOUCHDOWNVTX &tdvtx, DWORD idx) const
{
	if (idx < vessel->ntouchdown_vtx) {
		// (field by field: the internal TOUCHDOWN_VTX has a compression
		// factor between damping and mu; a memcpy gave mu = compression and
		// mu_lng = mu)
		const TOUCHDOWN_VTX &t = vessel->touchdown_vtx[idx];
		tdvtx.pos = MakeVECTOR3 (t.pos);
		tdvtx.stiffness = t.stiffness;
		tdvtx.damping = t.damping;
		tdvtx.mu = t.mu;
		tdvtx.mu_lng = t.mu_lng;
		return true;
	} else return false;
}

DWORD VESSEL::GetTouchdownPointCount () const
{
	return vessel->ntouchdown_vtx;
}

void VESSEL::DefSetState (const VESSELSTATUS *status) const
{
	vessel->SetState (*status);
}

void VESSEL::DefSetStateEx (const void *status) const
{
	vessel->SetStateEx (status);
}

void VESSEL::ParseScenarioLine (char *line, VESSELSTATUS *status) const
{
	vessel->ParseScenarioLine (line, *status);
}

void VESSEL::ParseScenarioLineEx (char *line, void *status) const
{
	vessel->ParseScenarioLineEx (line, status);
}

void VESSEL::ClearMeshes () const
{
	vessel->ClearMeshes (true);
}

void VESSEL::ClearMeshes (bool retain_anim) const
{
	vessel->ClearMeshes (retain_anim);
}

UINT VESSEL::AddMesh (const char *meshname, const VECTOR3 *ofs) const
{
	if (ofs) {
		return vessel->AddMesh (meshname, ofs);
	} else
		return vessel->AddMesh (meshname);
}

UINT VESSEL::AddMesh (MESHHANDLE hMesh, const VECTOR3 *ofs) const
{
	if (ofs) {
		return vessel->AddMesh (hMesh, ofs);
	} else
		return vessel->AddMesh (hMesh);
}

UINT VESSEL::InsertMesh (const char *meshname, UINT idx, const VECTOR3 *ofs) const
{
	if (ofs) {
		return vessel->InsertMesh (meshname, idx, ofs);
	} else
		return vessel->InsertMesh (meshname, idx);
}

UINT VESSEL::InsertMesh (MESHHANDLE hMesh, UINT idx, const VECTOR3 *ofs) const
{
	if (ofs) {
		return vessel->InsertMesh (hMesh, idx, ofs);
	} else
		return vessel->InsertMesh (hMesh, idx);
}

bool VESSEL::DelMesh (UINT idx, bool retain_anim) const
{
	return vessel->DelMesh (idx, retain_anim);
}

bool VESSEL::ShiftMesh (UINT idx, const VECTOR3 &ofs) const
{
	return vessel->ShiftMesh (idx, ofs);
}

void VESSEL::ShiftMeshes (const VECTOR3 &ofs) const
{
	for (UINT i = 0; i < vessel->nmesh; i++)
		vessel->ShiftMesh (i, ofs);
}

bool VESSEL::GetMeshOffset (UINT idx, VECTOR3 &ofs) const
{
	if (idx >= vessel->nmesh) return false;
	memcpy (&ofs, &vessel->meshlist[idx]->meshofs, sizeof(VECTOR3));
	return true;
}

UINT VESSEL::GetMeshCount () const
{
	return vessel->nmesh;
}

MESHHANDLE VESSEL::GetMesh (VISHANDLE vis, UINT idx) const
{
	return NULL;
}

DEVMESHHANDLE VESSEL::GetDevMesh (VISHANDLE vis, UINT idx) const
{
	oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient();
	return (gc ? (DEVMESHHANDLE)gc->clbkGetMesh (vis, idx) : NULL);
}

const MESHHANDLE VESSEL::GetMeshTemplate (UINT idx) const
{
	return vessel->GetMeshTemplate (idx);
}

const char *VESSEL::GetMeshName (UINT idx) const
{
	return vessel->GetMeshName (idx);
}

MESHHANDLE VESSEL::CopyMeshFromTemplate (UINT idx) const
{
	return (MESHHANDLE)vessel->CopyMeshFromTemplate (idx);
}

WORD VESSEL::GetMeshVisibilityMode (UINT idx) const
{
	return (idx < vessel->nmesh ? vessel->meshlist[idx]->vismode : 0);
}

void VESSEL::SetMeshVisibilityMode (UINT idx, WORD mode) const
{
	vessel->SetMeshVisibilityMode (idx, mode);
}

void VESSEL::SetMeshVisibleInternal (UINT idx, bool visible) const
{
	vessel->SetMeshVisibilityMode (idx, visible ? MESHVIS_ALWAYS : MESHVIS_EXTERNAL);
}

int VESSEL::MeshModified (MESHHANDLE hMesh, UINT grp, DWORD modflag)
{
	return vessel->MeshModified (hMesh, grp, modflag);
}

UINT VESSEL::AddExhaustRef (EXHAUSTTYPE exh, VECTOR3 &pos, double lscale, double wscale, VECTOR3 *dir) const
{
	ThrustSpec *th;
	UINT iexh = (UINT)exh;

	switch (exh) {
	case EXHAUST_MAIN:
		if (!vessel->m_thrusterGroupDef[THGROUP_MAIN].ts.size()) return 0; // not defined
		th = vessel->m_thrusterGroupDef[THGROUP_MAIN].ts[0];
		break;
	case EXHAUST_RETRO:
		if (!vessel->m_thrusterGroupDef[THGROUP_RETRO].ts.size()) return 0; // not defined
		th = vessel->m_thrusterGroupDef[THGROUP_RETRO].ts[0];
		break;
	case EXHAUST_HOVER:
		if (!vessel->m_thrusterGroupDef[THGROUP_HOVER].ts.size()) return 0; // not defined
		th = vessel->m_thrusterGroupDef[THGROUP_HOVER].ts[0];
		break;
	default: return 0;
	}
	//VECTOR3 p = {pos.x, pos.y, pos.z};
	//Vector d = -(dir ? Vector(dir->x, dir->y, dir->z) : DefExhaustDir[iexh]);

	EXHAUSTSPEC es = {(THRUSTER_HANDLE)th, NULL, &pos, dir ? dir : DefExhaustDir+iexh, lscale, wscale, 0, 0, NULL, EXHAUST_CONSTANTPOS|EXHAUST_CONSTANTDIR};
	return vessel->AddExhaust (&es);
	//return vessel->AddExhaust (th, lscale, wscale, 0, &p, &d);
}

void VESSEL::DelExhaustRef (EXHAUSTTYPE exh, WORD id) const
{
#ifdef UNDEF
	UINT i, j, iexh = (UINT)exh;
	UINT &neng = vessel->neng[iexh];
	ExhaustSpec *spec = vessel->eng_spec[iexh];
	for (i = 0; i < neng; i++) {
		if (spec[i].id == id) {
			for (j = i+1; j < neng; j++)
				spec[j-1] = spec[j];
			neng--;
			return;
		}
	}
	MessageBeep (-1); // should not get here!
#endif
}

void VESSEL::ClearExhaustRefs (void) const
{
	vessel->ClearExhaustDefinitions();
}

void VESSEL::SetExhaustScales (EXHAUSTTYPE exh, WORD id, double lscale, double wscale) const
{
#ifdef UNDEF
	int i, iexh = (int)exh;
	int neng = vessel->neng[iexh];
	ExhaustSpec *spec = vessel->eng_spec[iexh];
	for (i = 0; i < neng; i++) {
		if (spec[i].id == id) {
			spec[i].lscale = lscale;
			spec[i].wscale = wscale;
			return;
		}
	}
#endif
}

void VESSEL::SetReentryTexture (SURFHANDLE tex, double plimit, double lscale, double wscale) const
{
	vessel->reentry.plimit = (float)plimit;
	vessel->reentry.lscale = (float)lscale;
	vessel->reentry.wscale = (float)wscale;
	vessel->reentry.tex = tex;
	vessel->reentry.do_render = (tex != NULL);
}

UINT VESSEL::AddAttExhaustRef (const VECTOR3 &pos, const VECTOR3 &dir, double wscale, double lscale) const
{
	DWORD n = vessel->noexhaust;
	OldExhaustSpec **tmp = new OldExhaustSpec*[n+1]; TRACENEW
	if (n) {
		memcpy (tmp, vessel->oexhaust, n*sizeof(OldExhaustSpec*));
		delete []vessel->oexhaust;
		vessel->oexhaust = NULL;
	}
	tmp[n] = new OldExhaustSpec; TRACENEW
	tmp[n]->ref = MakeVector(pos);
	tmp[n]->dir = -MakeVector(dir);
	tmp[n]->lscale = 3.0*lscale;
	tmp[n]->wscale = 0.387*wscale;
	vessel->oexhaust = tmp;
	return vessel->noexhaust++;
}

void VESSEL::AddAttExhaustMode (UINT idx, ATTITUDEMODE mode, int axis, int dir) const
{
	ThrustGroupSpec *tgs;
	switch (mode) {
	case ATTMODE_ROT:
		switch (axis) {
		case 0:
			tgs = &vessel->m_thrusterGroupDef[dir ? THGROUP_ATT_PITCHDOWN : THGROUP_ATT_PITCHUP];
			break;
		case 1:
			tgs = &vessel->m_thrusterGroupDef[dir ? THGROUP_ATT_YAWRIGHT : THGROUP_ATT_YAWLEFT];
			break;
		case 2:
			tgs = &vessel->m_thrusterGroupDef[dir ? THGROUP_ATT_BANKLEFT : THGROUP_ATT_BANKRIGHT];
			break;
		}
		break;
	case ATTMODE_LIN:
		switch (axis) {
		case 0:
			tgs = &vessel->m_thrusterGroupDef[dir ? THGROUP_ATT_LEFT : THGROUP_ATT_RIGHT];
			break;
		case 1:
			tgs = &vessel->m_thrusterGroupDef[dir ? THGROUP_ATT_DOWN : THGROUP_ATT_UP];
			break;
		case 2:
			tgs = &vessel->m_thrusterGroupDef[dir ? THGROUP_ATT_BACK : THGROUP_ATT_FORWARD];
			break;
		}
		break;
	}
	if (idx >= vessel->noexhaust) return;
	OldExhaustSpec *oes = vessel->oexhaust[idx];
	if (tgs->ts.size()) {
		VECTOR3 ref = {oes->ref.x, oes->ref.y, oes->ref.z};
		VECTOR3 dir = {oes->dir.x, oes->dir.y, oes->dir.z};
		EXHAUSTSPEC es = {(THRUSTER_HANDLE)tgs->ts[0], NULL, &ref, &dir, oes->lscale, oes->wscale, 0, 0, NULL, EXHAUST_CONSTANTPOS|EXHAUST_CONSTANTDIR};
		vessel->AddExhaust (&es);
		//vessel->AddExhaust (tgs->ts[0], oes->lscale, oes->wscale, 0, &oes->ref, &oes->dir, 0);
	}
}

void VESSEL::ClearAttExhaustRefs (void) const
{
#ifdef UNDEF
	vessel->ClearAttExhaustRefs();
#endif
}

void VESSEL::ShiftCentreOfMass (const VECTOR3 &shift)
{
	if (vessel->bFRrecord) vessel->FRecorder_Save (true);
	Vector dr (shift.x, shift.y, shift.z);
	Vector gdr (mul (vessel->GRot(), dr));
	vessel->FlushRPos ();
	if (!vessel->bFRplayback) {  // ignore during playback
		vessel->AddRPos (gdr);
		if (vessel->supervessel) vessel->supervessel->NotifyShiftVesselOrigin (vessel, dr);
	}
	g_pOrbiter->NotifyObjectJump (vessel, gdr);
	if (vessel->bFRrecord) vessel->FRecorder_Save (true);
}

void VESSEL::ShiftCG (const VECTOR3 &shift)
{
	VECTOR3 nshift = -shift;
	Vector vs = MakeVector (nshift);
	ShiftMeshes (nshift);
	vessel->ShiftThrusters (vs);
	vessel->ShiftAttachments (vs);
	vessel->ShiftDocks (vs);
	vessel->ShiftLightEmitters (nshift);
	vessel->campos.Set (vessel->campos+vs);
	// only shift the vc of this vessel
	if ((g_pane) && (g_focusobj == vessel)) g_pane->ShiftVC (vs);
	ShiftCentreOfMass (shift);
}

void VESSEL::GetRotationMatrix (MATRIX3 &R) const
{
	memcpy (R.data, vessel->s0->R.data, 9*sizeof(double));
}

void VESSEL::SetRotationMatrix (const MATRIX3 &R) const
{
	Matrix r;
	memcpy (r.data, R.data, 9*sizeof(double));
	vessel->SetRotationMatrix (r);
}

void VESSEL::GlobalRot (const VECTOR3 &rloc, VECTOR3 &rglob) const
{
	Vector loc(rloc.x, rloc.y, rloc.z);
	Vector glob (mul (vessel->GRot(), loc));
	rglob.x = glob.x;
	rglob.y = glob.y;
	rglob.z = glob.z;
}

void VESSEL::HorizonRot (const VECTOR3 &rloc, VECTOR3 &rhorizon) const
{
	if (!vessel->proxyplanet) return;
	Vector h (mul (vessel->sp.L2H, tmul (vessel->proxyplanet->GRot(), mul (vessel->GRot(), MakeVector(rloc)))));
	rhorizon = _V(h.x, h.y, h.z);
}

void VESSEL::HorizonInvRot (const VECTOR3 &rhorizon, VECTOR3 &rloc) const
{
	if (!vessel->proxyplanet) return;
	Vector r (tmul (vessel->GRot(), mul (vessel->proxyplanet->GRot(), tmul (vessel->sp.L2H, MakeVector (rhorizon)))));
	rloc = _V(r.x, r.y, r.z);
}

void VESSEL::Local2Global (const VECTOR3 &local, VECTOR3 &global) const
{
	Vector loc(local.x, local.y, local.z);
	Vector glob (mul (vessel->GRot(), loc) + vessel->GPos());
	global.x = glob.x;
	global.y = glob.y;
	global.z = glob.z;
}

void VESSEL::Global2Local (const VECTOR3 &global, VECTOR3 &local) const
{
	Vector glob(global.x, global.y, global.z);
	Vector loc (tmul (vessel->GRot(), glob - vessel->GPos()));
	local.x = loc.x;
	local.y = loc.y;
	local.z = loc.z;
}

void VESSEL::Local2Rel (const VECTOR3 &local, VECTOR3 &rel) const
{
	Vector loc(local.x, local.y, local.z);
	Vector r (mul (vessel->GRot(), loc) + vessel->GPos() - vessel->cbody->GPos());
	rel.x = r.x;
	rel.y = r.y;
	rel.z = r.z;
}

void VESSEL::RegisterAnimation (void) const
{
	vessel->animcount++;
}

void VESSEL::UnregisterAnimation (void) const
{
	if (vessel->animcount > 0)
		vessel->animcount--;
}

UINT VESSEL::RegisterAnimSequence (double defmeshstate) const
{
	return vessel->AddAnimSeq (defmeshstate);
}

bool VESSEL::AddAnimComp (UINT seq, ANIMCOMP *comp)
{
	return vessel->AddAnimSeqComp (seq, comp);
}

bool VESSEL::SetAnimState (UINT seq, double state)
{
	return vessel->SetAnimState (seq, state);
}

UINT VESSEL::CreateAnimation (double initial_state) const
{
	return vessel->CreateAnimation (initial_state);
}

bool VESSEL::DelAnimation (UINT anim) const
{
	return vessel->DelAnimation (anim);
}

ANIMATIONCOMPONENT_HANDLE VESSEL::AddAnimationComponent (UINT anim, double state0, double state1, MGROUP_TRANSFORM *trans, ANIMATIONCOMPONENT_HANDLE parent) const
{
	return (ANIMATIONCOMPONENT_HANDLE)vessel->AddAnimationComponent (anim, state0, state1, trans, (ANIMATIONCOMP*)parent);
}

bool VESSEL::DelAnimationComponent (UINT anim, ANIMATIONCOMPONENT_HANDLE hAC)
{
	return vessel->DelAnimationComponent (anim, (ANIMATIONCOMP*)hAC);
}

bool VESSEL::SetAnimation (UINT anim, double state) const
{
	return vessel->SetAnimation (anim, state);
}

double VESSEL::GetAnimation (UINT anim) const
{
	return vessel->GetAnimation (anim);
}

UINT VESSEL::GetAnimPtr (ANIMATION **anim) const
{
	*anim = vessel->anim;
	return vessel->nanim;
}

SUPERVESSELHANDLE VESSEL::GetSupervessel () const
{
	return (SUPERVESSELHANDLE)vessel->supervessel;
}

VECTOR3 VESSEL::GetSupervesselCG () const
{
	VECTOR3 cg = _V(0,0,0);
	if (vessel->supervessel) {
		Vector vcg;
		if (vessel->supervessel->GetCG (vessel, vcg))
			cg = MakeVECTOR3 (vcg);
	}
	return cg;
}

bool VESSEL::Recording (void) const
{
	return vessel->bFRrecord;
}

bool VESSEL::Playback (void) const
{
	return vessel->bFRplayback;
}

void VESSEL::RecordEvent (const char *event_type, const char *event) const
{
	if (vessel->bFRrecord) vessel->FRecorder_SaveEvent (event_type, event);
}

void VESSEL::SaveDefaultState (FILEHANDLE scn) const
{
	vessel->WriteDefault (*(ostream*)scn);
}

void VESSEL::AddForce (const VECTOR3 &F, const VECTOR3 &r) const
{
	// (a force the module applies at a point of a part broken off - a rotor
	// on a lost arm - acts on the piece, not on what is left: dropped. The
	// quadcopter's controller drove its armless body to divergence)
	if (vessel->ForceOnLostPart (MakeVector (r))) return;
	vessel->RecordModuleForce (MakeVector (F), MakeVector (r));
	vessel->AddForce (MakeVector(F), MakeVector(r));
}

PROPELLANT_HANDLE VESSEL::CreatePropellantResource (double maxmass, double mass, double efficiency) const
{
	return (PROPELLANT_HANDLE)vessel->CreatePropellantResource (maxmass, mass, efficiency);
}

void VESSEL::DelPropellantResource (PROPELLANT_HANDLE &ph) const
{
	vessel->DelPropellantResource ((TankSpec*)ph);
	ph = NULL;
}

void VESSEL::ClearPropellantResources () const
{
	vessel->ClearPropellantResources();
}

PROPELLANT_HANDLE VESSEL::GetPropellantHandleByIndex (DWORD idx) const
{
	if (idx >= vessel->ntank) return 0;
	return (PROPELLANT_HANDLE) vessel->tank[idx];
}

DWORD VESSEL::GetPropellantCount () const
{
	return vessel->ntank;
}

void VESSEL::SetDefaultPropellantResource (PROPELLANT_HANDLE ph) const
{
	vessel->SetDefaultPropellant ((TankSpec*)ph);
}

PROPELLANT_HANDLE VESSEL::GetDefaultPropellantResource () const
{
	return (PROPELLANT_HANDLE)vessel->DefaultPropellantHandle();
}

void VESSEL::SetPropellantMaxMass (PROPELLANT_HANDLE ph, double maxmass) const
{
	vessel->SetPropellantMaxMass ((TankSpec*)ph, maxmass);
}

void VESSEL::SetPropellantEfficiency (PROPELLANT_HANDLE ph, double efficiency) const
{
	((TankSpec*)ph)->efficiency = efficiency;
}

void VESSEL::SetPropellantMass (PROPELLANT_HANDLE ph, double mass) const
{
	((TankSpec*)ph)->mass = mass;
	vessel->UpdateMass ();
}

double VESSEL::GetPropellantMaxMass (PROPELLANT_HANDLE ph) const
{
	return ((TankSpec*)ph)->maxmass;
}

double VESSEL::GetPropellantEfficiency (PROPELLANT_HANDLE ph) const
{
	return ((TankSpec*)ph)->efficiency;
}

double VESSEL::GetPropellantMass (PROPELLANT_HANDLE ph) const
{
	return ((TankSpec*)ph)->mass;
}

double VESSEL::GetPropellantFlowrate (PROPELLANT_HANDLE ph) const
{
	return vessel->GetPropellantFlowrate ((TankSpec*)ph);
}

double VESSEL::GetTotalPropellantMass () const
{
	return vessel->fmass;
}

double VESSEL::GetTotalPropellantFlowrate () const
{
	return (vessel->pfmass-vessel->fmass)*td.iSimDT0;
}

THRUSTER_HANDLE VESSEL::CreateThruster (const VECTOR3 &pos, const VECTOR3 &dir, double maxth0,
	PROPELLANT_HANDLE hp, double isp0, double isp_ref, double p_ref) const
{
	return (THRUSTER_HANDLE)vessel->CreateThruster (MakeVector(pos), MakeVector(dir),
		maxth0, (TankSpec*)hp, isp0, isp_ref, p_ref);
}

bool VESSEL::DelThruster (THRUSTER_HANDLE &th) const
{
	bool ok = vessel->DelThruster ((ThrustSpec*)th);
	th = NULL;
	return ok;
}

void VESSEL::ClearThrusterDefinitions () const
{
	vessel->ClearThrusterDefinitions ();
}

THRUSTER_HANDLE VESSEL::GetThrusterHandleByIndex (DWORD idx) const
{
	return (THRUSTER_HANDLE)(idx < vessel->m_thruster.size() ? vessel->m_thruster[idx] : nullptr);
}

DWORD VESSEL::GetThrusterCount (void) const
{
	return (DWORD)vessel->m_thruster.size();
}

void VESSEL::SetThrusterRef (THRUSTER_HANDLE th, const VECTOR3 &pos) const
{
	((ThrustSpec*)th)->ref = pos;
}

void VESSEL::GetThrusterRef (THRUSTER_HANDLE th, VECTOR3 &pos) const
{
	pos.x = ((ThrustSpec*)th)->ref.x;
	pos.y = ((ThrustSpec*)th)->ref.y;
	pos.z = ((ThrustSpec*)th)->ref.z;
}

void VESSEL::SetThrusterDir (THRUSTER_HANDLE th, const VECTOR3 &dir) const
{
	((ThrustSpec*)th)->dir = dir;
}

void VESSEL::GetThrusterDir (THRUSTER_HANDLE th, VECTOR3 &dir) const
{
	dir.x = ((ThrustSpec*)th)->dir.x;
	dir.y = ((ThrustSpec*)th)->dir.y;
	dir.z = ((ThrustSpec*)th)->dir.z;
}

void VESSEL::SetThrusterMax0 (THRUSTER_HANDLE th, double maxth0) const
{
	vessel->SetThrusterMax0 ((ThrustSpec*)th, maxth0);
	//((ThrustSpec*)th)->maxth0 = maxth0;
}

double VESSEL::GetThrusterMax0 (THRUSTER_HANDLE th) const
{
	return ((ThrustSpec*)th)->maxth0;
}

double VESSEL::GetThrusterMax (THRUSTER_HANDLE th) const
{
	ThrustSpec *ts = (ThrustSpec*)th;
	return ts->maxth0 * vessel->ThrusterAtmScale (ts, vessel->sp.atmp);
}

double VESSEL::GetThrusterMax (THRUSTER_HANDLE th, double p_ref) const
{
	ThrustSpec *ts = (ThrustSpec*)th;
	return ts->maxth0 * vessel->ThrusterAtmScale (ts, p_ref);
}

void VESSEL::SetThrusterIsp (THRUSTER_HANDLE th, double isp) const
{
	ThrustSpec *ts = (ThrustSpec*)th;
	ts->isp0 = isp;
	ts->pfac = 0.0;  // no pressure dependence
}

void VESSEL::SetThrusterIsp (THRUSTER_HANDLE th, double isp0, double isp_ref, double p_ref) const
{
	ThrustSpec *ts = (ThrustSpec*)th;
	ts->isp0 = isp0;
	ts->pfac = (isp0-isp_ref)/(p_ref*isp0);
}

double VESSEL::GetThrusterIsp (THRUSTER_HANDLE th) const
{
	ThrustSpec *ts = (ThrustSpec*)th;
	return ts->isp0 * vessel->ThrusterAtmScale (ts, vessel->sp.atmp);
}

double VESSEL::GetThrusterIsp (THRUSTER_HANDLE th, double p_ref) const
{
	ThrustSpec *ts = (ThrustSpec*)th;
	return ts->isp0 * vessel->ThrusterAtmScale (ts, p_ref);
}

double VESSEL::GetThrusterIsp0 (THRUSTER_HANDLE th) const
{
	return ((ThrustSpec*)th)->isp0;
}

void VESSEL::SetThrusterResource (THRUSTER_HANDLE th, PROPELLANT_HANDLE ph) const
{
	((ThrustSpec*)th)->tank = (TankSpec*)ph;
	if (!ph) SetThrusterLevel (th, 0);
}

PROPELLANT_HANDLE VESSEL::GetThrusterResource (THRUSTER_HANDLE th) const
{
	return (PROPELLANT_HANDLE)((ThrustSpec*)th)->tank;
}

void VESSEL::SetThrusterLevel (THRUSTER_HANDLE th, double level) const
{
	if (vessel->bFRplayback) return;
	ThrustSpec *ts = (ThrustSpec*)th;
	ts->level_permanent = level;
	if (ts->tank && ts->tank->mass)
		ts->level = min (1.0, ts->level_permanent + ts->level_override);
}

void VESSEL::IncThrusterLevel (THRUSTER_HANDLE th, double dlevel) const
{
	if (vessel->bFRplayback) return;
	ThrustSpec *ts = (ThrustSpec*)th;
	ts->level_permanent += dlevel;
	ts->level_permanent = max (0.0, min (1.0, ts->level_permanent));
	if (ts->tank && ts->tank->mass)
		ts->level = max (0.0, min (1.0, ts->level_permanent + ts->level_override));
}

void VESSEL::SetThrusterLevel_SingleStep (THRUSTER_HANDLE th, double level) const
{
	if (vessel->bFRplayback) return;
	ThrustSpec *ts = (ThrustSpec*)th;
	ts->level_override = ts->level = max (0.0, min (1.0, level));
}

void VESSEL::IncThrusterLevel_SingleStep (THRUSTER_HANDLE th, double dlevel) const
{
	if (vessel->bFRplayback) return;
	ThrustSpec *ts = (ThrustSpec*)th;
	ts->level_override += dlevel;
	if (ts->tank && ts->tank->mass)
		ts->level = min (1.0, ts->level_permanent + ts->level_override);
}

double VESSEL::GetThrusterLevel (THRUSTER_HANDLE th) const
{
	return ((ThrustSpec*)th)->level;
}

void VESSEL::GetThrusterMoment (THRUSTER_HANDLE th, VECTOR3 &F, VECTOR3 &T) const
{
	Vector f, t;
	vessel->GetThrusterMoment ((ThrustSpec*)th, f, t);
	F.x = f.x;
	F.y = f.y;
	F.z = f.z;
	T.x = t.x;
	T.y = t.y;
	T.z = t.z;
}

THGROUP_HANDLE VESSEL::CreateThrusterGroup (THRUSTER_HANDLE *th, int nth, THGROUP_TYPE thgt) const
{
	return (THGROUP_HANDLE)vessel->CreateThrusterGroup ((ThrustSpec**)th, nth, thgt);
}

// OBSOLETE
bool VESSEL::DelThrusterGroup (THGROUP_HANDLE &thg, THGROUP_TYPE thgt, bool delth) const
{
	if (thg != (THGROUP_HANDLE)vessel->GetThrusterGroup(thgt)) return false;
	return DelThrusterGroup(thg);
}

bool VESSEL::DelThrusterGroup (THGROUP_HANDLE thg, bool delth) const
{
	return vessel->DeleteThrusterGroup ((ThrustGroupSpec*)thg, delth);
}

bool VESSEL::DelThrusterGroup (THGROUP_TYPE thgt, bool delth) const
{
	return vessel->DeleteThrusterGroup (thgt, delth);
}

THGROUP_HANDLE VESSEL::GetThrusterGroupHandle (THGROUP_TYPE thgt) const
{
	ThrustGroupSpec* tgs = vessel->GetThrusterGroup(thgt);
	return (THGROUP_HANDLE)tgs;
}

THGROUP_HANDLE VESSEL::GetUserThrusterGroupHandleByIndex (DWORD idx) const
{
	if (idx >= vessel->m_thrusterGroupUsr.size()) return 0;
	return (THGROUP_HANDLE)vessel->m_thrusterGroupUsr[idx];
}

DWORD VESSEL::GetGroupThrusterCount (THGROUP_HANDLE thg) const
{
	return ((ThrustGroupSpec*)thg)->ts.size();
}

DWORD VESSEL::GetGroupThrusterCount (THGROUP_TYPE thgt) const
{
	const ThrustGroupSpec* tgs = vessel->GetThrusterGroup(thgt);
	return (tgs ? tgs->ts.size() : 0);
}

THRUSTER_HANDLE VESSEL::GetGroupThruster (THGROUP_HANDLE thg, DWORD idx) const
{
	const ThrustGroupSpec *tgs = (const ThrustGroupSpec*)thg;
	dCHECK(tgs, "Invalid thruster group handle.")
	return (THRUSTER_HANDLE)(idx < tgs->ts.size() ? tgs->ts[idx] : nullptr);
}

THRUSTER_HANDLE VESSEL::GetGroupThruster (THGROUP_TYPE thgt, DWORD idx) const
{
	const ThrustGroupSpec* tgs = vessel->GetThrusterGroup(thgt);
	return (THRUSTER_HANDLE)(tgs && idx < tgs->ts.size() ? tgs->ts[idx] : nullptr);
}

DWORD VESSEL::GetUserThrusterGroupCount () const
{
	return vessel->m_thrusterGroupUsr.size();
}

bool VESSEL::ThrusterGroupDefined (THGROUP_TYPE thgt) const
{
	const ThrustGroupSpec* tgs = vessel->GetThrusterGroup(thgt);
	return (tgs && tgs->ts.size());
}

void VESSEL::SetThrusterGroupLevel (THGROUP_HANDLE thg, double level) const
{
	if      (level < 0.0) level = 0.0;
	else if (level > 1.0) level = 1.0;
	vessel->SetThrusterGroupLevel ((ThrustGroupSpec*)thg, level);
}

void VESSEL::SetThrusterGroupLevel (THGROUP_TYPE thgt, double level) const
{
	if      (level < 0.0) level = 0.0;
	else if (level > 1.0) level = 1.0;
	vessel->SetThrusterGroupLevel (thgt, level);
}

void VESSEL::IncThrusterGroupLevel (THGROUP_HANDLE thg, double dlevel) const
{
	vessel->IncThrusterGroupLevel ((ThrustGroupSpec*)thg, dlevel);
}

void VESSEL::IncThrusterGroupLevel (THGROUP_TYPE thgt, double dlevel) const
{
	vessel->IncThrusterGroupLevel (thgt, dlevel);
}

void VESSEL::IncThrusterGroupLevel_SingleStep (THGROUP_HANDLE thg, double dlevel) const
{
	vessel->IncThrusterGroupOverride ((ThrustGroupSpec*)thg, dlevel);
}

void VESSEL::IncThrusterGroupLevel_SingleStep (THGROUP_TYPE thgt, double dlevel) const
{
	vessel->IncThrusterGroupOverride (thgt, dlevel);
}

double VESSEL::GetThrusterGroupLevel (THGROUP_HANDLE thg) const
{
	return vessel->GetThrusterGroupLevel ((ThrustGroupSpec*)thg);
}

double VESSEL::GetThrusterGroupLevel (THGROUP_TYPE thgt) const
{
	return vessel->GetThrusterGroupLevel (thgt);
}

UINT VESSEL::AddExhaust (THRUSTER_HANDLE th, double lscale, double wscale, SURFHANDLE tex) const
{
	EXHAUSTSPEC es = {th, NULL, NULL, NULL, lscale, wscale, 0, 0, tex, 0};
	return vessel->AddExhaust (&es);
}

UINT VESSEL::AddExhaust (THRUSTER_HANDLE th, double lscale, double wscale, double lofs, SURFHANDLE tex) const
{
	EXHAUSTSPEC es = {th, NULL, NULL, NULL, lscale, wscale, lofs, 0, tex, 0};
	return vessel->AddExhaust (&es);
}

UINT VESSEL::AddExhaust (THRUSTER_HANDLE th, double lscale, double wscale, const VECTOR3 &pos, const VECTOR3 &dir, SURFHANDLE tex) const
{
	VECTOR3 p = {pos.x, pos.y, pos.z};
	VECTOR3 d = {-dir.x, -dir.y, -dir.z};
	EXHAUSTSPEC es = {th, NULL, &p, &d, lscale, wscale, 0, 0, tex, EXHAUST_CONSTANTPOS|EXHAUST_CONSTANTDIR};
	return vessel->AddExhaust (&es);
}

UINT VESSEL::AddExhaust (EXHAUSTSPEC *spec)
{
	return vessel->AddExhaust (spec);
}

bool VESSEL::DelExhaust (UINT idx) const
{
	return vessel->DelExhaust (idx);
}

DWORD VESSEL::GetExhaustCount () const
{
	return vessel->nexhaust;
}

bool VESSEL::GetExhaustSpec (UINT idx, double *lscale, double *wscale, VECTOR3 *pos, VECTOR3 *dir, SURFHANDLE *tex) const
{
	if (idx < 0 || idx >= vessel->nexhaust) return false;
	EXHAUSTSPEC *es = vessel->exhaust[idx];
	*lscale = es->lsize;
	*wscale = es->wsize;
	*pos = *es->lpos;
	*dir = *es->ldir;
	if (es->lofs) {
		pos->x -= dir->x*es->lofs;
		pos->y -= dir->y*es->lofs;
		pos->z -= dir->z*es->lofs;
	}
	*tex = es->tex;
	return true;
}

bool VESSEL::GetExhaustSpec (UINT idx, EXHAUSTSPEC *spec)
{
	if (idx < 0 || idx >= vessel->nexhaust) return false;
	memcpy (spec, vessel->exhaust[idx], sizeof(EXHAUSTSPEC));
	return true;
}

double VESSEL::GetExhaustLevel (UINT idx) const
{
	if (idx < 0 || idx >= vessel->nexhaust) return 0.0;
	return *vessel->exhaust[idx]->level;
}

PSTREAM_HANDLE VESSEL::AddParticleStream (PARTICLESTREAMSPEC *pss, const VECTOR3 &pos, const VECTOR3 &dir, double *lvl) const
{
	Vector p (pos.x, pos.y, pos.z);
	Vector d (dir.x, dir.y, dir.z);
	return (PSTREAM_HANDLE)vessel->AddParticleStream (pss, p, d, lvl);
}

PSTREAM_HANDLE VESSEL::AddExhaustStream (THRUSTER_HANDLE th, PARTICLESTREAMSPEC *pss) const
{
	return (PSTREAM_HANDLE)vessel->AddExhaustStream ((ThrustSpec*)th, pss);
}

PSTREAM_HANDLE VESSEL::AddExhaustStream (THRUSTER_HANDLE th, const VECTOR3 &pos, PARTICLESTREAMSPEC *pss) const
{
	Vector p (pos.x, pos.y, pos.z);
	return (PSTREAM_HANDLE)vessel->AddExhaustStream ((ThrustSpec*)th, pss, &p);
}

bool VESSEL::DelExhaustStream (PSTREAM_HANDLE ch) const
{
	return vessel->DelExhaustStream ((oapi::ParticleStream*)ch);
}

PSTREAM_HANDLE VESSEL::AddReentryStream (PARTICLESTREAMSPEC *pss) const
{
	return (PSTREAM_HANDLE)vessel->AddReentryStream (pss);
}

// Airfoil functions

void VESSEL::CreateAirfoil (AIRFOIL_ORIENTATION align, const VECTOR3 &ref, AirfoilCoeffFunc cf, double c, double S, double A) const
{
	Vector r(MakeVector(ref));
	vessel->CreateAirfoil (align, r, cf, c, S, A);
}

AIRFOILHANDLE VESSEL::CreateAirfoil2 (AIRFOIL_ORIENTATION align, const VECTOR3 &ref, AirfoilCoeffFunc cf, double c, double S, double A) const
{
	Vector r(MakeVector(ref));
	return (AIRFOILHANDLE)vessel->CreateAirfoil (align, r, cf, c, S, A);
}

AIRFOILHANDLE VESSEL::CreateAirfoil3 (AIRFOIL_ORIENTATION align, const VECTOR3 &ref, AirfoilCoeffFuncEx cf, void *context, double c, double S, double A) const
{
	Vector r(MakeVector(ref));
	return (AIRFOILHANDLE)vessel->CreateAirfoil (align, r, cf, context, c, S, A);
}

AIRFOILHANDLE VESSEL::CreateAirfoil4 (const VECTOR3& ref, AirfoilCoeffFuncEx2 cf, void* context, double c, double S, double A) const
{
	Vector r(MakeVector(ref));
	return (AIRFOILHANDLE)vessel->CreateAirfoil(FORCE_AND_MOMENT, r, cf, context, c, S, A);
}

bool VESSEL::GetAirfoilParam (AIRFOILHANDLE hAirfoil, VECTOR3 *ref, AirfoilCoeffFunc *cf, void **context, double *c, double *S, double *A) const
{
	return vessel->GetAirfoilParam ((AirfoilSpec*)hAirfoil, ref, cf, context, c, S, A);
}

void VESSEL::EditAirfoil (AIRFOILHANDLE hAirfoil, DWORD flag, const VECTOR3 &ref, AirfoilCoeffFunc cf, double c, double S, double A) const
{
	vessel->EditAirfoil ((AirfoilSpec*)hAirfoil, flag, MakeVector(ref), cf, c, S, A);
}

bool VESSEL::DelAirfoil (AIRFOILHANDLE hAirfoil) const
{
	return vessel->DelAirfoil ((AirfoilSpec*)hAirfoil);
}

void VESSEL::ClearAirfoilDefinitions () const
{
	vessel->ClearAirfoilDefinitions();
}

void VESSEL::CreateControlSurface (AIRCTRL_TYPE type, double area, double dCl, const VECTOR3 &ref, int axis, UINT anim) const
{
	vessel->CreateControlSurface (type, area, dCl, MakeVector(ref), axis, 1.0, anim);
}

CTRLSURFHANDLE VESSEL::CreateControlSurface2 (AIRCTRL_TYPE type, double area, double dCl, const VECTOR3 &ref, int axis, UINT anim) const
{
	return vessel->CreateControlSurface (type, area, dCl, MakeVector(ref), axis, 1.0, anim);
}

CTRLSURFHANDLE VESSEL::CreateControlSurface3 (AIRCTRL_TYPE type, double area, double dCl, const VECTOR3 &ref, int axis, double delay, UINT anim) const
{
	return vessel->CreateControlSurface (type, area, dCl, MakeVector(ref), axis, delay, anim);
}

bool VESSEL::DelControlSurface (CTRLSURFHANDLE hCtrlSurf) const
{
	return vessel->DelControlSurface ((CtrlsurfSpec*)hCtrlSurf);
}

void VESSEL::ClearControlSurfaceDefinitions () const
{
	vessel->ClearControlSurfaceDefinitions();
}

void VESSEL::SetControlSurfaceLevel (AIRCTRL_TYPE type, double level) const
{
	vessel->SetControlSurfaceLevel (type, min (1.0, max (-1.0, level)), false);
}

void VESSEL::SetControlSurfaceLevel (AIRCTRL_TYPE type, double level, bool direct) const
{
	vessel->SetControlSurfaceLevel (type, min (1.0, max (-1.0, level)), false, direct);
}

double VESSEL::GetControlSurfaceLevel (AIRCTRL_TYPE type) const
{
	return vessel->GetControlSurfaceLevel (type);
}

void VESSEL::CreateVariableDragElement (double *drag, double factor, const VECTOR3 &ref) const
{
	LOGOUT_OBSOLETE;
	vessel->CreateVariableDragElement (drag, factor, MakeVector(ref));
}

void VESSEL::CreateVariableDragElement (const double *drag, double factor, const VECTOR3 &ref) const
{
	vessel->CreateVariableDragElement (drag, factor, MakeVector(ref));
}

void VESSEL::ClearVariableDragElements () const
{
	vessel->ClearVariableDragElements ();
}

void VESSEL::SetNosewheelSteering (bool activate) const
{
	vessel->nosesteering = activate;
}

bool VESSEL::GetNosewheelSteering () const
{
	return vessel->nosesteering;
}

void VESSEL::SetSurfaceFrictionCoeff (double mu_lng, double mu_lat) const
{
	vessel->SetSurfaceFrictionCoeff (mu_lng, mu_lat);
}

void VESSEL::SetMaxWheelbrakeForce (double f) const
{
	vessel->max_wbrake_F = f;
}

void VESSEL::SetWheelbrakeLevel (double level, int which, bool permanent) const
{
	vessel->SetWBrakeLevel (level, which, permanent);
}

double VESSEL::GetWheelbrakeLevel (int which) const
{
	if (!which) {
		double w1 = vessel->wbrake[0]; //(vessel->wbrake_override[0] ? vessel->wbrake_override[0] : vessel->wbrake_permanent[0]);
		double w2 = vessel->wbrake[1]; //(vessel->wbrake_override[1] ? vessel->wbrake_override[0] : vessel->wbrake_permanent[1]);
		return 0.5*(w1+w2);
	} else {
		which--;
		return vessel->wbrake[which]; //(vessel->wbrake_override[which] ? vessel->wbrake_override[which] : vessel->wbrake_permanent[which]);
	}
}

void VESSEL::InitNavRadios (DWORD nnav) const
{
	vessel->InitNavRadios (nnav);
}

DWORD VESSEL::GetNavCount () const
{
	return vessel->nnav;
}

bool VESSEL::SetNavChannel (DWORD n, DWORD step) const
{
	return vessel->SetNavChannel (n, step);
}

DWORD VESSEL::GetNavChannel (DWORD n) const
{
	return vessel->GetNavChannel (n);
}

float VESSEL::GetNavRecvFreq (DWORD n) const
{
	return vessel->GetNavFreq (n);
}

bool VESSEL::SetTransponderChannel (DWORD ch) const
{
	return vessel->SetXpdrChannel (ch);
}

bool VESSEL::SetIDSChannel (DOCKHANDLE hDock, DWORD ch) const
{
	return vessel->SetIDSChannel ((PortSpec*)hDock, ch);
}

void VESSEL::EnableTransponder (bool enable) const
{
	if (enable) {
		if (!vessel->xpdr) { vessel->xpdr = new Nav_XPDR (vessel, NAV_RADIO_FREQ_MIN); TRACENEW }
	} else {
		if (vessel->xpdr) delete vessel->xpdr, vessel->xpdr = 0;
	}
}

void VESSEL::EnableIDS (DOCKHANDLE hDock, bool bEnable) const
{
	PortSpec *ps = (PortSpec*)hDock;
	if (bEnable) {
		if (!ps->ids) { ps->ids = new Nav_IDS (vessel, ps, NAV_RADIO_FREQ_MIN); TRACENEW }
	} else {
		g_psys->BroadcastVessel (MSG_KILLNAVSENDER, ps->ids);
		if (ps->ids) delete ps->ids, ps->ids = 0;
	}
}

NAVHANDLE VESSEL::GetTransponder () const
{
	return (NAVHANDLE)vessel->xpdr;
}

NAVHANDLE VESSEL::GetIDS (DOCKHANDLE hDock) const
{
	PortSpec *dock = (PortSpec*)hDock;
	return (NAVHANDLE)dock->ids;
}

NAVHANDLE VESSEL::GetNavSource (DWORD n) const
{
	return (n < vessel->nnav ? (NAVHANDLE)vessel->nav[n].sender : NULL);
}

bool VESSEL::GroundContact () const
{
	return vessel->bSurfaceContact;
}

bool VESSEL::OrbitStabilised () const
{
	return vessel->isOrbitStabilised();
}

bool VESSEL::NonsphericalGravityEnabled () const
{
	return vessel->bGPerturb;
}

int VESSEL::SendBufferedKey (DWORD key, bool down, char *kstate)
{
	static char def_kstate[256] = {0};
	if (!kstate) kstate = def_kstate;
	return vessel->ConsumeBufferedKey (key, down, kstate);
}

bool VESSEL::GetEditorModule (char *fname) const
{
	return vessel->EditorModule (fname);
}

bool VESSEL::MeshgroupTransform (VISHANDLE vis, const MESHGROUP_TRANSFORM &mt) const
{
	return false; // not supported yet
}

// ==============================================================
// Obsolete VESSEL methods

bool VESSEL::SetNavRecv (DWORD n, DWORD step) const
{
	LOGOUT_OBSOLETE;
	return vessel->SetNavChannel (n, step);
}

DWORD VESSEL::GetNavRecv (DWORD n) const
{
	LOGOUT_OBSOLETE;
	return vessel->GetNavChannel (n);
}

// =======================================================================
// =======================================================================
// class VESSEL2: module interface to vessel class (extended)

VESSEL2::VESSEL2 (OBJHANDLE hVessel, int fmodel): VESSEL (hVessel, fmodel)
{
	version = 1;
}

void VESSEL2::clbkSetClassCaps (FILEHANDLE cfg)
{
}

void VESSEL2::clbkSaveState (FILEHANDLE scn)
{
	vessel->WriteDefault (*(ostream*)scn);
}

void VESSEL2::clbkLoadStateEx (FILEHANDLE scn, void *status)
{
	vessel->ParseScenarioEx (*(ifstream*)scn, status);
}

void VESSEL2::clbkSetStateEx (const void *status)
{
	vessel->SetStateEx (status);
}

void VESSEL2::clbkPostCreation ()
{
}

void VESSEL2::clbkFocusChanged (bool getfocus, OBJHANDLE hNewVessel, OBJHANDLE hOldVessel)
{
}

void VESSEL2::clbkPreStep (double simt, double simdt, double mjd)
{
}

void VESSEL2::clbkPostStep (double simt, double simdt, double mjd)
{
}

bool VESSEL2::clbkPlaybackEvent (double simt, double event_t, const char *event_type, const char *event)
{
	return false;
}

void VESSEL2::clbkVisualCreated (VISHANDLE vis, int refcount)
{
}

void VESSEL2::clbkVisualDestroyed (VISHANDLE vis, int refcount)
{
}

void VESSEL2::clbkDrawHUD (int mode, const HUDPAINTSPEC *hps, HDC hDC)
{
	if (vessel->hudskp && vessel->hudskp->GetDC() == hDC)
		g_pane->DrawDefaultHUD (vessel->hudskp);
}

void VESSEL2::clbkRCSMode (int mode)
{
}

void VESSEL2::clbkADCtrlMode (DWORD mode)
{
}

void VESSEL2::clbkHUDMode (int mode)
{
}

void VESSEL2::clbkMFDMode (int mfd, int mode)
{
}

void VESSEL2::clbkNavMode (int mode, bool active)
{
}

void VESSEL2::clbkDockEvent (int dock, OBJHANDLE mate)
{
}

void VESSEL2::clbkAnimate (double simt)
{
}

int VESSEL2::clbkConsumeDirectKey (char *keystate)
{
	return 0;
}

int VESSEL2::clbkConsumeBufferedKey (DWORD key, bool down, char *keystate)
{
	return 0;
}

bool VESSEL2::clbkLoadGenericCockpit ()
{
	SetCameraDefaultDirection (_V(0,0,1));
	return true;
}

bool VESSEL2::clbkLoadPanel (int id)
{
	return false;
}

bool VESSEL2::clbkPanelMouseEvent (int id, int event, int mx, int my)
{
	return false;
}

bool VESSEL2::clbkPanelRedrawEvent (int id, int event, SURFHANDLE surf)
{
	return false;
}

bool VESSEL2::clbkLoadVC (int id)
{
	return false;
}

bool VESSEL2::clbkVCMouseEvent (int id, int event, VECTOR3 &p)
{
	return false;
}

bool VESSEL2::clbkVCRedrawEvent (int id, int event, SURFHANDLE surf)
{
	return false;
}


// =======================================================================
// =======================================================================
// class VESSEL3: module interface to vessel class (extended)

VESSEL3::VESSEL3 (OBJHANDLE hVessel, int fmodel): VESSEL2 (hVessel, fmodel)
{
	version = 2;
}

int VESSEL3::SetPanelBackground (PANELHANDLE hPanel, SURFHANDLE *hSurf, DWORD nsurf, MESHHANDLE hMesh, DWORD width, DWORD height, DWORD baseline, DWORD scrollflag)
{
	return ((Panel2D*)hPanel)->SetBackground (hSurf, nsurf, hMesh, width, height, baseline, scrollflag);
}

int VESSEL3::SetPanelScaling (PANELHANDLE hPanel, double defscale, double extscale)
{
	return ((Panel2D*)hPanel)->SetScaling (defscale, extscale);
}

int VESSEL3::RegisterPanelMFDGeometry (PANELHANDLE hPanel, int MFD_id, int nmesh, int ngroup)
{
	return ((Panel2D*)hPanel)->RegisterMFDGeometry (MFD_id, nmesh, ngroup);
}

int VESSEL3::RegisterPanelArea (PANELHANDLE hPanel, int id, const RECT &pos, const RECT &texpos, int draw_event, int mouse_event, int bkmode)
{
	return ((Panel2D*)hPanel)->DefineArea (id, pos, 0, texpos, draw_event | PANEL_REDRAW_GDI | PANEL_REDRAW_SKETCHPAD, mouse_event, bkmode);
}

int VESSEL3::RegisterPanelArea (PANELHANDLE hPanel, int id, const RECT &pos, int draw_event, int mouse_event, SURFHANDLE surf, void *context)
{
	return ((Panel2D*)hPanel)->DefineArea (id, pos, draw_event, mouse_event, surf, context);
}

bool VESSEL3::clbkPanelMouseEvent (int id, int event, int mx, int my, void *context)
{
	return false;
}

bool VESSEL3::clbkPanelRedrawEvent (int id, int event, SURFHANDLE surf, void *context)
{
	return false;
}

int VESSEL3::clbkGeneric (int msgid, int prm, void *context)
{
	return 0;
}

bool VESSEL3::clbkLoadPanel2D (int id, PANELHANDLE hPanel, DWORD viewW, DWORD viewH)
{
	return false;
}

bool VESSEL3::clbkDrawHUD (int mode, const HUDPAINTSPEC *hps, oapi::Sketchpad *skp)
{
	g_pane->DrawDefaultHUD (skp);
	return true;
}

void VESSEL3::clbkRenderHUD (int mode, const HUDPAINTSPEC *hps, SURFHANDLE hDefaultTex)
{
	g_pane->RenderDefaultHUD ();
}

void VESSEL3::clbkGetRadiationForce (const VECTOR3 &mflux, VECTOR3 &F, VECTOR3 &pos)
{
	double size = vessel->size;
	double cs = size*size;  // simplified cross section
	double albedo = 1.5;    // simplistic albedo (mixture of absorption, reflection)

	F = mflux * (cs*albedo);
	pos = _V(0,0,0);        // don't induce torque
}



// =======================================================================
// =======================================================================
// class VESSEL4: module interface to vessel class (extended)

VESSEL4::VESSEL4 (OBJHANDLE hVessel, int fmodel) : VESSEL3 (hVessel, fmodel)
{
	version = 3;
}

int VESSEL4::RegisterPanelArea (PANELHANDLE hPanel, int id, const RECT &pos, int texidx, const RECT &texpos, int draw_event, int mouse_event, int bkmode)
{
	return ((Panel2D*)hPanel)->DefineArea (id, pos, texidx, texpos, draw_event, mouse_event, bkmode);
}

int VESSEL4::RegisterMFDMode(const MFDMODESPECEX &spec)
{
	return vessel->RegisterMFDMode (&spec);
}

bool VESSEL4::UnregisterMFDMode (int mode)
{
	return vessel->UnregisterMFDMode (mode);
}

int VESSEL4::clbkNavProcess (int mode)
{
	return mode;
}

