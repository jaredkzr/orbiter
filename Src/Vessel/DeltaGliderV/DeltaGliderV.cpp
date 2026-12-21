// DeltaGlider V (see DeltaGliderV.h).
//
// The hull (mesh, hinges, engines, lights, touchdown points, cross-sections and
// inertia) is the ship's own: DgvHull.h, written from the Blender model. The
// flight numbers (mass, thrust, aero functions, control-surface sizes) are the
// stock Delta-glider's (Src/Vessel/DeltaGlider: DeltaGlider.cpp clbkSetClassCaps,
// VLiftCoeff, HLiftCoeff), so it flies as the DG does.
#define ORBITER_MODULE
#include "DeltaGliderV.h"
#include "DgvHull.h"
#include "SystemsEnv.h"
#include "SystemsMfd.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

// ---- the stock DG's numbers (DeltaGlider.h), realistic flight model at index 1
const double EMPTY_MASS = 11000.0;               // [kg] with the systems' stores (O2) full
const double MAIN_TANK = 12900.0;                // [kg] metallic hydrogen (future tech: metastable at zero pressure, about
                                                 // ten times liquid hydrogen's density, about 700 kg/m3; Silvera & Cole 2010):
                                                 // about 18.4 m3 of the 41.15 m3 of tanks in the hull (the belly, beside the
                                                 // bay, under the cabin floor, aft, in the pods and wing roots; liquid hydrogen
                                                 // would fill them with only 2.8 t)
const double RCS_TANK = 600.0;                   // [kg] the chemical RCS's own tank
const double MAX_MAIN_THRUST[2] = {2.0e5, 1.6e5};
const double MAX_RETRO_THRUST = 3.4e4;
const double MAX_HOVER_THRUST[2] = {1.4e5, 1.1e5};
const double MAX_RCS_THRUST = 2.5e3;              // [N] the stock DG's jet (its couples: 40 kNm in pitch, 30 in yaw and roll)
const double ISP = 4e4;
const double RAD_MAX_DYNP = 5e3;                 // [Pa] the radiator and the bay doors will not open above this
const double HOVER_DOOR_SHUT = 5.0;              // [s] the hover doors shut this long after the hover engines were last asked for thrust

const char *SYSTEMS_FILE = "Config/DeltaGliderV/systems.json";

// ---- aero (copied from the stock DG: DeltaGlider.cpp VLiftCoeff/HLiftCoeff)
void VLiftCoeff (VESSEL *v, double aoa, double M, double Re, void *context, double *cl, double *cm, double *cd)
{
	const int nabsc = 9;
	static const double AOA[nabsc] = {-180*RAD,-60*RAD,-30*RAD, -2*RAD, 15*RAD,20*RAD,25*RAD,60*RAD,180*RAD};
	static const double CL[nabsc]  = {       0,      0,   -0.4,      0,    0.7,     1,   0.8,     0,      0};
	static const double CM[nabsc]  = {       0,      0,  0.014, 0.0039, -0.006,-0.008,-0.010,     0,      0};
	int i;
	for (i = 0; i < nabsc-1 && AOA[i+1] < aoa; i++);
	if (i < nabsc - 1) {
		double f = (aoa - AOA[i]) / (AOA[i + 1] - AOA[i]);
		*cl = CL[i] + (CL[i + 1] - CL[i]) * f;
		*cm = CM[i] + (CM[i + 1] - CM[i]) * f;
	} else {
		*cl = CL[nabsc - 1];
		*cm = CM[nabsc - 1];
	}
	double saoa = sin(aoa);
	double pd = 0.015 + 0.4*saoa*saoa;
	*cd = pd + oapiGetInducedDrag (*cl, 1.5, 0.7) + oapiGetWaveDrag (M, 0.75, 1.0, 1.1, 0.04);
}

void HLiftCoeff (VESSEL *v, double beta, double M, double Re, void *context, double *cl, double *cm, double *cd)
{
	int i;
	const int nabsc = 8;
	static const double BETA[nabsc] = {-180*RAD,-135*RAD,-90*RAD,-45*RAD,45*RAD,90*RAD,135*RAD,180*RAD};
	static const double CL[nabsc]   = {       0,    +0.3,      0,   -0.3,  +0.3,     0,   -0.3,      0};
	for (i = 0; i < nabsc-1 && BETA[i+1] < beta; i++);
	if (i < nabsc - 1) *cl = CL[i] + (CL[i + 1] - CL[i]) * (beta - BETA[i]) / (BETA[i + 1] - BETA[i]);
	else *cl = CL[nabsc - 1];
	*cm = 0.0;
	*cd = 0.015 + oapiGetInducedDrag (*cl, 1.5, 0.6) + oapiGetWaveDrag (M, 0.75, 1.0, 1.1, 0.04);
}

// ---- touchdown points: the wheels or the belly first (DgvHull.h), then the hull's outermost points
const int NTDVTX = 3 + dgvhull::NHULLPT;
TOUCHDOWNVTX tdvtx_geardown[NTDVTX], tdvtx_gearup[NTDVTX];

void MakeTouchdownPoints ()
{
	static bool done = false;
	if (done) return;
	done = true;
	for (int i = 0; i < 3; i++) {
		// wheels: the stock DG's springs and friction (the nose wheel rolls freer sideways)
		tdvtx_geardown[i] = {dgvhull::WHEELS[i], 1e6, 1e5, i ? 3.0 : 1.6, i ? 0.2 : 0.1};
		tdvtx_gearup[i] = {dgvhull::BELLY[i], 1e7, 1e5, 3.0, 3.0};
	}
	for (int i = 0; i < dgvhull::NHULLPT; i++)
		tdvtx_geardown[3 + i] = tdvtx_gearup[3 + i] = {dgvhull::HULLPT[i], 1e7, 1e5, 3.0};
}

const char *DOOR_EVENT[DeltaGliderV::NDOOR] = {"GEAR", "NOSECONE", "HATCH", "RCOVER", "RADIATOR", "AIRBRAKE", "BAY", "HOVERDOOR"};

// the hull's animation for each door (DgvHull.h ANIMS)
const char *DOOR_ANIM[DeltaGliderV::NDOOR] = {"gear", "nose", "hatch", "retro", "radiator", "brake", "bay", "hover"};

const dgvhull::Anim &HullAnim (const char *name)
{
	for (int i = 0; i < dgvhull::NANIM; i++) if (!std::strcmp (dgvhull::ANIMS[i].name, name)) return dgvhull::ANIMS[i];
	oapiWriteLogV ("DeltaGliderV: no animation '%s' in the hull", name);
	return dgvhull::ANIMS[0];
}

} // namespace

DeltaGliderV::DeltaGliderV (OBJHANDLE hVessel, int flightmodel)
: VESSEL4 (hVessel, flightmodel), host (this)
{
	modelidx = flightmodel ? 1 : 0;
	dryMass = EMPTY_MASS;
	const char *names[NDOOR] = {"gear", "nose", "hatch", "rcover", "radiator", "brake", "bay", "hover"};
	const double speeds[NDOOR] = {0.15, 0.05, 0.15, 0.3, 0.02, 0.3, 0.05, 0.5};
	for (int i = 0; i < NDOOR; i++) { door[i].name = names[i]; door[i].speed = speeds[i]; }
	door[GEAR].pos = door[GEAR].target = 1; // (down, on the ground; a scenario says otherwise)
	MakeTouchdownPoints ();
	DefineAnimations ();
	SystemsMfd::Register (this);
}

DeltaGliderV::~DeltaGliderV ()
{
	if (note) oapiDelAnnotation (note);
}

// ==============================================================
// Animations: the hull's hinges (DgvHull.h). The mesh is stored with every
// animation at 0 (gear up, everything shut, the control surfaces neutral).

UINT *DeltaGliderV::Groups (const UINT *g, UINT n)
{
	groupLists.emplace_back (new UINT[n]);
	std::copy (g, g + n, groupLists.back ().get ());
	return groupLists.back ().get ();
}

void DeltaGliderV::DefineAnimations ()
{
	// doors, gear, nose and dock, radiator, airbrake: each hinge of the hull's animation as it is modelled
	for (int d = 0; d < NDOOR; d++) {
		const dgvhull::Anim &A = HullAnim (DOOR_ANIM[d]);
		UINT a = door[d].anim = CreateAnimation (0);
		oapiAudioAnimation (GetHandle (), a, d == GEAR ? AUDIO_ANIM_GEAR : d == RADIATOR || d == BRAKE ? AUDIO_ANIM_MOTOR : AUDIO_ANIM_DOOR, 1.0);
		std::vector<ANIMATIONCOMPONENT_HANDLE> comp;
		for (int i = 0; i < A.n; i++) {
			const dgvhull::Hinge &h = A.hinge[i];
			MGROUP_TRANSFORM *t;
			if (h.slide) {
				slides.emplace_back (new MGROUP_TRANSLATE (0, Groups (h.grp, h.ngrp), h.ngrp, h.vec));
				t = slides.back ().get ();
			} else {
				rotations.emplace_back (new MGROUP_ROTATE (0, Groups (h.grp, h.ngrp), h.ngrp, h.ref, h.vec, (float)(h.angle * RAD)));
				t = rotations.back ().get ();
			}
			ANIMATIONCOMPONENT_HANDLE parent = h.parent >= 0 && h.parent < (int)comp.size () ? comp[h.parent] : nullptr;
			comp.push_back (AddAnimationComponent (a, h.t0, h.t1, t, parent));
		}
	}

	// control surfaces: the elevons (elevator and ailerons together, as the stock DG's) and the rudders,
	// neutral at 0.5; the stock DG's travel: elevator +-20 degrees, trim +-5, ailerons +-10, rudders +-30
	// (the hull's +-25). State 1: trailing edge up (elevator, right aileron), to the right (rudder).
	const dgvhull::Hinge &eL = HullAnim ("elevonL").hinge[0], &eR = HullAnim ("elevonR").hinge[0];
	double up = eL.angle < 0 ? 1.0 : -1.0;          // (the hull's angle turns the trailing edge down)
	UINT both[2] = {eL.grp[0], eR.grp[0]};
	auto rot = [&](const dgvhull::Hinge &h, UINT *g, UINT n, double deg) {
		rotations.emplace_back (new MGROUP_ROTATE (0, Groups (g, n), n, h.ref, h.vec, (float)(deg * RAD)));
		return rotations.back ().get ();
	};
	anim_elevator = CreateAnimation (0.5);
	AddAnimationComponent (anim_elevator, 0, 1, rot (eL, both, 2, up * 40));
	anim_elevatortrim = CreateAnimation (0.5);
	AddAnimationComponent (anim_elevatortrim, 0, 1, rot (eL, both, 2, up * 10));
	anim_laileron = CreateAnimation (0.5);
	AddAnimationComponent (anim_laileron, 0, 1, rot (eL, both, 1, -up * 20));
	anim_raileron = CreateAnimation (0.5);
	AddAnimationComponent (anim_raileron, 0, 1, rot (eR, both + 1, 1, up * 20));
	const dgvhull::Hinge &rL = HullAnim ("rudderL").hinge[0], &rR = HullAnim ("rudderR").hinge[0];
	anim_rudder = CreateAnimation (0.5);
	UINT gl = rL.grp[0], gr = rR.grp[0];
	AddAnimationComponent (anim_rudder, 0, 1, rot (rL, &gl, 1, -50));
	AddAnimationComponent (anim_rudder, 0, 1, rot (rR, &gr, 1, -50));
}

// ==============================================================
// Class capabilities: the stock DG's flight numbers (realistic model) with a
// separate RCS tank, on the hull's geometry

void DeltaGliderV::clbkSetClassCaps (FILEHANDLE cfg)
{
	char path[256];
	if (!oapiReadItem_string (cfg, (char*)"SystemsFile", path)) std::strcpy (path, SYSTEMS_FILE);
	if (host.Load (path)) dryMass = EMPTY_MASS - host.Sys().TotalStoreMass();
	SetEmptyMass (EMPTY_MASS);
	SetSize (10.0);
	SetVisibilityLimit (7.5e-4, 1.5e-3);
	SetAlbedoRGB (_V(0.6,0.6,0.6));                     // (white above, black below)
	SetGravityGradientDamping (20.0);
	SetCW (0.09, 0.09, 2, 1.4);
	SetWingAspect (0.7);
	SetWingEffectiveness (2.5);
	SetCrossSections (dgvhull::CROSS_SECTIONS);
	SetMaxWheelbrakeForce (2e5);
	SetPMI (dgvhull::PMI);
	SetDockParams (dgvhull::DOCK_POS, dgvhull::DOCK_DIR, dgvhull::DOCK_UP);
	SetTouchdownPoints (tdvtx_geardown, NTDVTX);
	SetNosewheelSteering (true);
	EnableTransponder (true);
	InitNavRadios (4);

	ph_main = CreatePropellantResource (MAIN_TANK);
	ph_rcs  = CreatePropellantResource (RCS_TANK);
	SetDefaultPropellantResource (ph_main);
	double ispscale = (modelidx ? 0.8 : 1.0);

	DefineThrusters ();

	CreateAirfoil3 (LIFT_VERTICAL, _V(0,0,-0.3), VLiftCoeff, 0, 5, 90, 1.5);
	CreateAirfoil3 (LIFT_HORIZONTAL, _V(0,0,-4), HLiftCoeff, 0, 5, 15, 1.5);
	// (the stock DG's surfaces and sizes, at the hull's elevons and fins)
	CreateControlSurface3 (AIRCTRL_ELEVATOR,     1.4, 1.7, _V(   0,0,-6.4), AIRCTRL_AXIS_XPOS, 1.0, anim_elevator);
	CreateControlSurface3 (AIRCTRL_RUDDER,       0.8, 1.7, _V(   0,0,-7.2), AIRCTRL_AXIS_YPOS, 1.0, anim_rudder);
	CreateControlSurface3 (AIRCTRL_AILERON,      0.3, 1.7, _V( 6.2,0,-6.4), AIRCTRL_AXIS_XPOS, 1.0, anim_raileron);
	CreateControlSurface3 (AIRCTRL_AILERON,      0.3, 1.7, _V(-6.2,0,-6.4), AIRCTRL_AXIS_XNEG, 1.0, anim_laileron);
	CreateControlSurface3 (AIRCTRL_ELEVATORTRIM, 0.3, 1.7, _V(   0,0,-6.4), AIRCTRL_AXIS_XPOS, 1.0, anim_elevatortrim);
	CreateVariableDragElement (&door[GEAR].pos, 0.8, _V(0,-2,3));
	CreateVariableDragElement (&door[RCOVER].pos, 0.2, _V(0,-0.8,7.9));
	CreateVariableDragElement (&door[NOSE].pos, 3, _V(0,-0.4,9.5));
	CreateVariableDragElement (&door[RADIATOR].pos, 1, _V(0,1.5,-4.7));
	CreateVariableDragElement (&door[BRAKE].pos, 4, _V(0,-0.5,-6.4));
	CreateVariableDragElement (&door[BAY].pos, 2, _V(0,2,0.4));
	CreateVariableDragElement (&door[HOVER].pos, 0.3, _V(0,-1.6,0));
	SetRotDrag (_V(0.10,0.13,0.04));

	// navigation lights (on while the "lights" load has power): red on the left wing tip, green on the
	// right, white on the tail; strobes atop the fins
	static VECTOR3 bpos[5] = {dgvhull::LIGHT_LEFT, dgvhull::LIGHT_RIGHT, dgvhull::LIGHT_TAIL, dgvhull::STROBE_LEFT, dgvhull::STROBE_RIGHT};
	static VECTOR3 bcol[5] = {{1.0,0.5,0.5}, {0.5,1.0,0.5}, {1,1,1}, {1,1,1}, {1,1,1}};
	for (int i = 0; i < 5; i++) {
		beacon[i].shape = (i < 3 ? BEACONSHAPE_DIFFUSE : BEACONSHAPE_STAR);
		beacon[i].pos = bpos+i;
		beacon[i].col = bcol+i;
		beacon[i].size = (i < 3 ? 0.3 : 0.55);
		beacon[i].falloff = (i < 3 ? 0.4 : 0.6);
		beacon[i].period = (i < 3 ? 0 : 1.13);
		beacon[i].duration = 0.05;
		beacon[i].tofs = (6-i)*0.2;
		beacon[i].active = false;
		AddBeacon (beacon+i);
	}

	SetMeshVisibilityMode (AddMesh (oapiLoadMeshGlobal ("DeltaGliderV\\dgvb")), MESHVIS_EXTERNAL | MESHVIS_VC);
	SetCameraOffset (_V(-dgvhull::EYE.x, dgvhull::EYE.y, dgvhull::EYE.z));   // (the pilot: the left seat)
}

// ==============================================================
// Engines at the hull's nozzles (DgvHull.h)

// the nuclear engines' look, after the air around: hot hydrogen as a hydrogen-oxygen engine's flame (the
// client's analogue: nearly invisible by day, a faint blue core, shock diamonds in air). In vacuum far
// fainter and shorter: hydrogen heated by a reactor, at about 2,800 K, has no burning in it and almost no
// bands to glow in (a hydrogen-oxygen flame's light is mostly its water's). In air the hot hydrogen burns
// as it mixes with it: brighter with the air's pressure, up to the hydrogen-oxygen flame at sea level,
// with steam. (The Isp alone would make the client draw its fictional plasma drive.)
void DeltaGliderV::PlumeLook ()
{
	double air = std::min (1.0, GetAtmPressure () / 101325.0);
	if (plumeAir >= 0 && fabs (air - plumeAir) < 0.01 + 0.05 * plumeAir) return;
	plumeAir = air;
	PLUMESPEC ps = {};
	ps.flags = PLUMEF_TYPE | PLUMEF_BRIGHTNESS | PLUMEF_LENGTH | PLUMEF_SMOKE;
	std::strcpy (ps.type, "hydrolox");
	// (its steam thinner than a launch's: a 146 kN hover, not a booster's meganewtons; no long trail)
	ps.smoke = PLUMESMOKE_SPEC;
	ps.smokeColour[0] = ps.smokeColour[1] = ps.smokeColour[2] = -1.0;
	ps.smokeOpacity = 0.08;
	ps.smokeLife = 5.0;
	ps.smokeTrail = 0.0;
	ps.brightness = 0.005 + 0.995 * air;
	ps.length = 0.5 + 0.5 * sqrt (air);
	for (THRUSTER_HANDLE t : {th_main[0], th_main[1], th_retro[0], th_retro[1], th_hover[0], th_hover[1], th_hover[2]})
		if (t) SetThrusterPlume (t, &ps);
}

void DeltaGliderV::DefineThrusters ()
{
	using namespace dgvhull;
	auto find = [](const Jet *j, int n, const char *name) -> const Jet & {
		for (int i = 0; i < n; i++) if (!std::strcmp (j[i].name, name)) return j[i];
		oapiWriteLogV ("DeltaGliderV: no jet '%s' in the hull", name);
		return j[0];
	};
	double ispscale = (modelidx ? 0.8 : 1.0);

	// nuclear engines: hot hydrogen, nearly invisible (a faint exhaust, no smoke)
	mainMax = MAX_MAIN_THRUST[modelidx];
	const char *mains[2] = {"MainL", "MainR"};                      // (reactor 1 drives the left engine, 2 the right)
	for (int i = 0; i < 2; i++) {
		const Jet &j = find (MAIN, NMAIN, mains[i]);
		th_main[i] = CreateThruster (j.pos, -j.jet, mainMax, ph_main, ISP, ISP*ispscale);
		AddExhaust (th_main[i], 8, 1.2 * j.r);
	}
	CreateThrusterGroup (th_main, 2, THGROUP_MAIN);

	// retro engines: their nozzles look forward and out; the thrust is taken through the centre of mass
	// (as the stock DG's), so a retro burn does not pitch the ship
	retroMax = MAX_RETRO_THRUST;
	const char *retros[2] = {"RetroL", "RetroR"};
	for (int i = 0; i < 2; i++) {
		const Jet &j = find (RETRO, NRETRO, retros[i]);
		th_retro[i] = CreateThruster (j.pos, -j.pos / length (j.pos), retroMax, ph_main, ISP, ISP*ispscale);
		static VECTOR3 rp[2], rd[2];
		rp[i] = j.pos; rd[i] = -j.jet;          // (an exhaust's ldir is the thrust's direction: the flame points the other way)
		EXHAUSTSPEC es = {th_retro[i], NULL, rp+i, rd+i, 2, 0.3, 0, 0.1, NULL, EXHAUST_CONSTANTPOS|EXHAUST_CONSTANTDIR};
		AddExhaust (&es);
	}
	CreateThrusterGroup (th_retro, 2, THGROUP_RETRO);

	// hover engines: one ahead of the centre of mass, two behind it, sized so that they balance about it; their
	// sum is the stock DG's
	const Jet &hf = find (dgvhull::HOVER, NHOVER, "HoverFwd"), &hl = find (dgvhull::HOVER, NHOVER, "HoverAftL"), &hr = find (dgvhull::HOVER, NHOVER, "HoverAftR");
	double total = MAX_HOVER_THRUST[modelidx] * (1.0 + 3.0/4.55);
	double zf = hf.pos.z, za = -0.5 * (hl.pos.z + hr.pos.z);
	hoverMax[0] = total * za / (zf + za);
	hoverMax[1] = hoverMax[2] = 0.5 * total * zf / (zf + za);
	const Jet *hj[3] = {&hf, &hl, &hr};
	static VECTOR3 hp[3], hd[3];
	for (int i = 0; i < 3; i++) {
		th_hover[i] = CreateThruster (hj[i]->pos, -hj[i]->jet, hoverMax[i], ph_main, ISP, ISP*ispscale);
		hp[i] = hj[i]->pos; hd[i] = -hj[i]->jet;
		EXHAUSTSPEC es = {th_hover[i], NULL, hp+i, hd+i, 4, 0.4, 0, 0.1, NULL, EXHAUST_CONSTANTPOS|EXHAUST_CONSTANTDIR};
		AddExhaust (&es);
	}
	CreateThrusterGroup (th_hover, 3, THGROUP_HOVER);

	PlumeLook ();

	// chemical RCS on its own tank: the hull's 24 jets (nose, wing tips, tail). Each jet's force is set so the
	// couples are the stock DG's (pitch 40 kNm, roll and yaw 30 kNm) and its translations near them (5 kN).
	// Yaw and sideways translation share the side jets: the nose's (z 7.75) and the tail's on the engine
	// fairings (z -6.0). The tail's push 1.27 times the nose's, so their couples cancel in a translation;
	// a yaw fires one of each on opposite sides (2.0 and 2.5 kN: 30 kNm), a translation both on one side (4.4 kN).
	struct Use { const char *name; double f; THGROUP_TYPE g1, g2; };
	static const Use use[] = {
		{"NoseUpR",   0.586, THGROUP_ATT_PITCHDOWN, THGROUP_ATT_DOWN},  {"NoseUpL",   0.586, THGROUP_ATT_PITCHDOWN, THGROUP_ATT_DOWN},
		{"NoseDownR", 0.586, THGROUP_ATT_PITCHUP,   THGROUP_ATT_UP},    {"NoseDownL", 0.586, THGROUP_ATT_PITCHUP,   THGROUP_ATT_UP},
		{"TailUpR",   0.586, THGROUP_ATT_PITCHUP,   THGROUP_ATT_DOWN},  {"TailUpL",   0.586, THGROUP_ATT_PITCHUP,   THGROUP_ATT_DOWN},
		{"TailDownR", 0.586, THGROUP_ATT_PITCHDOWN, THGROUP_ATT_UP},    {"TailDownL", 0.586, THGROUP_ATT_PITCHDOWN, THGROUP_ATT_UP},
		{"TipUpFR",   0.417, THGROUP_ATT_BANKRIGHT, THGROUP_USER},      {"TipUpAR",   0.417, THGROUP_ATT_BANKRIGHT, THGROUP_USER},
		{"TipDownFL", 0.417, THGROUP_ATT_BANKRIGHT, THGROUP_USER},      {"TipDownAL", 0.417, THGROUP_ATT_BANKRIGHT, THGROUP_USER},
		{"TipDownFR", 0.417, THGROUP_ATT_BANKLEFT,  THGROUP_USER},      {"TipDownAR", 0.417, THGROUP_ATT_BANKLEFT,  THGROUP_USER},
		{"TipUpFL",   0.417, THGROUP_ATT_BANKLEFT,  THGROUP_USER},      {"TipUpAL",   0.417, THGROUP_ATT_BANKLEFT,  THGROUP_USER},
		{"NoseSideR", 0.80,  THGROUP_ATT_YAWLEFT,   THGROUP_ATT_LEFT},  {"NoseSideL", 0.80,  THGROUP_ATT_YAWRIGHT,  THGROUP_ATT_RIGHT},
		{"TailSideR", 1.01,  THGROUP_ATT_YAWRIGHT,  THGROUP_ATT_LEFT},  {"TailSideL", 1.01,  THGROUP_ATT_YAWLEFT,   THGROUP_ATT_RIGHT},
		{"TailAftR",  1.0,   THGROUP_ATT_FORWARD,   THGROUP_USER},      {"TailAftL",  1.0,   THGROUP_ATT_FORWARD,   THGROUP_USER},
		{"NoseFwdR",  1.19,  THGROUP_ATT_BACK,      THGROUP_USER},      {"NoseFwdL",  1.19,  THGROUP_ATT_BACK,      THGROUP_USER},
	};
	const THGROUP_TYPE groups[] = {THGROUP_ATT_PITCHUP, THGROUP_ATT_PITCHDOWN, THGROUP_ATT_YAWLEFT, THGROUP_ATT_YAWRIGHT,
		THGROUP_ATT_BANKLEFT, THGROUP_ATT_BANKRIGHT, THGROUP_ATT_RIGHT, THGROUP_ATT_LEFT, THGROUP_ATT_UP, THGROUP_ATT_DOWN,
		THGROUP_ATT_FORWARD, THGROUP_ATT_BACK};
	static VECTOR3 rp[24], rd[24];
	for (const Use &u : use) {
		const Jet &j = find (RCS, NRCS, u.name);
		double f = u.f * MAX_RCS_THRUST;
		THRUSTER_HANDLE t = CreateThruster (j.pos, -j.jet, f, ph_rcs, ISP);
		rp[nrcs] = j.pos; rd[nrcs] = -j.jet;
		EXHAUSTSPEC es = {t, NULL, rp+nrcs, rd+nrcs, 0.6, 0.078, 0, 0.1, NULL, EXHAUST_CONSTANTPOS|EXHAUST_CONSTANTDIR};
		AddExhaust (&es);
		rcsMax[nrcs] = f; th_rcs[nrcs++] = t;
	}
	for (THGROUP_TYPE g : groups) {
		THRUSTER_HANDLE th[8]; int n = 0;
		for (int i = 0; i < nrcs; i++) if (use[i].g1 == g || use[i].g2 == g) th[n++] = th_rcs[i];
		CreateThrusterGroup (th, n, g);
	}
}

void DeltaGliderV::SetTouchdown (bool down)
{
	gearDownPoints = down;
	SetTouchdownPoints (down ? tdvtx_geardown : tdvtx_gearup, NTDVTX);
	SetNosewheelSteering (down);
}

// ==============================================================
// Scenario

void DeltaGliderV::clbkLoadStateEx (FILEHANDLE scn, void *status)
{
	char *line;
	while (oapiReadScenario_nextline (scn, line)) {
		const char *s = line;
		while (*s == ' ' || *s == '\t') s++;
		if (!std::strncmp (s, "SYS ", 4)) { host.ParseLine (s); continue; }
		bool used = false;
		for (int i = 0; i < NDOOR && !used; i++) {
			size_t n = std::strlen (DOOR_EVENT[i]);
			if (!std::strncmp (s, DOOR_EVENT[i], n) && s[n] == ' ') {
				double p = 0, t = 0;
				int k = std::sscanf (s + n, "%lf %lf", &p, &t);
				if (k >= 1) { door[i].pos = std::clamp (p, 0.0, 1.0); door[i].target = k >= 2 ? (t > 0.5 ? 1 : 0) : (p > 0.5 ? 1 : 0); }
				used = true;
			}
		}
		if (!used) ParseScenarioLineEx (line, status);
	}
}

void DeltaGliderV::clbkSaveState (FILEHANDLE scn)
{
	VESSEL4::clbkSaveState (scn);
	char buf[64];
	for (int i = 0; i < NDOOR; i++) {
		std::snprintf (buf, sizeof buf, "%0.6f %d", door[i].pos, (int)door[i].target);
		oapiWriteScenario_string (scn, (char*)DOOR_EVENT[i], buf);
	}
	host.SaveState (scn);
}

void DeltaGliderV::clbkPostCreation ()
{
	host.PostCreation ();
	PartsLost ();
	for (int i = 0; i < NDOOR; i++) SetAnimation (door[i].anim, door[i].pos);
	SetTouchdown (!(door[GEAR].pos < 1));
	ApplySystems (0, false);
}

// ==============================================================
// Doors and systems

bool DeltaGliderV::Powered (const char *load) const
{
	if (!host.Active ()) return true; // (no systems: everything works, as the stock DG)
	return host.Sys().Elec().LoadPowered (load);
}

bool DeltaGliderV::Command (DoorId d, bool open)
{
	if (host.CrewLocked ()) return false;
	if (d == RADIATOR) { // the radiator is a systems switch: the animation follows it
		if (open && GetDynPressure () > RAD_MAX_DYNP && door[RADIATOR].pos < 1) {
			Message ("Radiator: dynamic pressure too high to deploy (above 5 kPa)");
			return false;
		}
		if (host.Active ()) return host.SetControl ("rad_switch", open ? 1 : 0);
	}
	if (d == BAY && open && GetDynPressure () > RAD_MAX_DYNP && door[BAY].pos < 1) {
		Message ("Bay doors: dynamic pressure too high to open (above 5 kPa)");
		return false;
	}
	door[d].target = open ? 1 : 0;
	if (Recording ()) RecordEvent (DOOR_EVENT[d], open ? "OPEN" : "CLOSE");
	return true;
}

bool DeltaGliderV::ToggleRadiator ()
{
	bool on = host.Active () ? host.Sys().Control ("rad_switch") != 0 : door[RADIATOR].target > 0.5;
	return Command (RADIATOR, !on);
}

void DeltaGliderV::MoveDoors (double simdt, bool hydraulics)
{
	if (host.Active ()) door[RADIATOR].target = host.Sys().Control ("rad_switch") != 0 ? 1 : 0;
	for (int i = 0; i < NDOOR; i++) {
		DgvDoor &d = door[i];
		if (!d.Moving () || !hydraulics) continue;
		double step = d.speed * simdt;
		d.pos = d.target > d.pos ? std::min (d.target, d.pos + step) : std::max (d.target, d.pos - step);
		SetAnimation (d.anim, d.pos);
	}
	bool down = !(door[GEAR].pos < 1);
	if (down != gearDownPoints) SetTouchdown (down);
	if (host.Active ()) host.SetDerived ("rad_deployed", door[RADIATOR].pos >= 0.99 ? 1 : 0);
}

void DeltaGliderV::ApplySystems (double simdt, bool stepped)
{
	bool locked = host.CrewLocked ();
	double rx[2] = {1, 1};
	bool mainV = Powered ("main_valves"), auxV = Powered ("aux_valves"), rcsV = Powered ("rcs_valves");
	if (host.Active ()) {
		const char *ids[2] = {"rx1", "rx2"};
		for (int i = 0; i < 2; i++) {
			// the share of the flow asked for that this reactor gives (its ramp; nothing when it is not on)
			double want = demand[i];
			if (!stepped) { rx[i] = host.Sys().Elec().ReactorState (ids[i]) == osys::Electrical::RxState::On ? 1.0 : 0.0; continue; } // (not in focus: not stepped)
			double got = host.Sys().Elec().ThrustAvailable (ids[i]);
			bool on = host.Sys().Elec().ReactorState (ids[i]) == osys::Electrical::RxState::On;
			rx[i] = want > 1e-6 ? std::min (1.0, got / want) : (on ? 1.0 : 0.0);
		}
	}
	if (locked) rx[0] = rx[1] = 0, rcsV = false;
	double retroOpen = door[RCOVER].pos >= 1 ? 1 : 0;
	for (int i = 0; i < 2; i++) SetThrusterMax0 (th_main[i], mainMax * rx[i] * (mainV ? 1 : 0));
	double share = 0.5 * (rx[0] + rx[1]) * (auxV ? 1 : 0);
	for (int i = 0; i < 2; i++) SetThrusterMax0 (th_retro[i], retroMax * share * retroOpen);
	double hoverOpen = door[HOVER].pos >= 1 ? 1 : 0;
	for (int i = 0; i < 3; i++) SetThrusterMax0 (th_hover[i], hoverMax[i] * share * hoverOpen);
	for (int i = 0; i < nrcs; i++) SetThrusterMax0 (th_rcs[i], rcsMax[i] * (rcsV ? 1 : 0));
	if (locked) {
		SetThrusterGroupLevel (THGROUP_MAIN, 0);
		SetThrusterGroupLevel (THGROUP_HOVER, 0);
		SetThrusterGroupLevel (THGROUP_RETRO, 0);
	}
	bool lights = Powered ("lights");
	for (int i = 0; i < 5; i++) beacon[i].active = lights;
}

void DeltaGliderV::Instruments (bool hudOn, bool mfdL, bool mfdR)
{
	if (oapiGetFocusObject () != GetHandle ()) return;
	// put each instrument away while it has no power, and back as it was when power returns
	if (!hudOn) {
		int m = oapiGetHUDMode ();
		if (m != HUD_NONE) { if (hudSaved < 0) hudSaved = m; oapiSetHUDMode (HUD_NONE); }
	} else if (hudSaved >= 0) { oapiSetHUDMode (hudSaved); hudSaved = -1; }
	bool on[2] = {mfdL, mfdR};
	for (int k = 0; k < 2; k++) {
		if (!on[k]) {
			int m = oapiGetMFDMode (k);
			if (m != MFD_NONE) { if (mfdSaved[k] < 0) mfdSaved[k] = m; oapiOpenMFD (MFD_NONE, k); }
		} else if (mfdSaved[k] >= 0) { oapiOpenMFD (mfdSaved[k], k); mfdSaved[k] = -1; }
	}
}

void DeltaGliderV::Message (const std::string &text)
{
	oapiWriteLogV ("%s: %s", GetName (), text.c_str ());
	if (oapiGetFocusObject () != GetHandle ()) return;
	if (!note) note = oapiCreateAnnotation (true, 0.8, _V(1, 0.8, 0.3));
	if (!note) return;
	oapiAnnotationSetPos (note, 0.25, 0.08, 0.75, 0.2);
	oapiAnnotationSetText (note, (char*)text.c_str ());
	noteUntil = oapiGetSysTime () + 6;
}

void DeltaGliderV::clbkPreStep (double simt, double simdt, double mjd)
{
	// thrust demand per reactor from what the throttles ask (in units of one main engine's full flow)
	double hoverAll = hoverMax[0] + hoverMax[1] + hoverMax[2];
	const char *ids[2] = {"rx1", "rx2"};
	for (int i = 0; i < 2; i++) {
		demand[i] = sysenv::ThrustDemand (GetThrusterLevel (th_main[i]), mainMax, GetThrusterGroupLevel (THGROUP_HOVER), hoverAll,
			GetThrusterGroupLevel (THGROUP_RETRO), 2 * retroMax, 0.5);
		host.SetThrustDemand (ids[i], demand[i]);
	}
	bool stepped = host.PreStep (simt, simdt, dryMass);
	// the hover doors open when the hover engines are asked for thrust and shut a while after
	if (GetThrusterGroupLevel (THGROUP_HOVER) > 0) hoverIdle = 0; else hoverIdle += simdt;
	if (!host.CrewLocked ()) door[HOVER].target = hoverIdle < HOVER_DOOR_SHUT ? 1 : 0;
	MoveDoors (simdt, Powered ("hydraulics"));
	PlumeLook ();
	ApplySystems (simdt, stepped);
	Instruments (Powered ("hud"), Powered ("mfd_l"), Powered ("mfd_r"));

	if (host.CrewLocked ()) {
		if (!lockShown) { lockShown = true; Message (host.LockMessage ()); noteUntil = 1e30; }
	} else if (note && oapiGetSysTime () > noteUntil) {
		oapiAnnotationSetText (note, (char*)"");
		noteUntil = 1e30;
	}
}

// ==============================================================
// Keys (the stock DG's for the same items; see Doc/DeltaGliderV.md)

int DeltaGliderV::clbkConsumeBufferedKey (DWORD key, bool down, char *kstate)
{
	if (!down || KEYMOD_SHIFT (kstate)) return 0;
	bool ctrl = KEYMOD_CONTROL (kstate), alt = KEYMOD_ALT (kstate);
	auto toggle = [&](DoorId d) { if (!Command (d, door[d].target < 0.5) && host.CrewLocked ()) Message (host.LockMessage ()); return 1; };
	if (!ctrl && !alt) {
		switch (key) {
		case OAPI_KEY_G: return toggle (GEAR);
		case OAPI_KEY_K: return toggle (NOSE);
		case OAPI_KEY_U: return toggle (HATCH);
		case OAPI_KEY_D: ToggleRadiator (); return 1;
		}
	}
	if (ctrl && !alt && key == OAPI_KEY_B) return toggle (BRAKE);
	if (alt && !ctrl && key == OAPI_KEY_R) return toggle (RCOVER);
	if (alt && !ctrl && key == OAPI_KEY_B) return toggle (BAY);
	if (alt && !ctrl && key == OAPI_KEY_Q) { if (!host.QuickStart () && host.CrewLocked ()) Message (host.LockMessage ()); return 1; }
	return 0;
}

bool DeltaGliderV::clbkPlaybackEvent (double simt, double event_t, const char *event_type, const char *event)
{
	if (host.PlaybackEvent (event_t, event_type, event)) return true;
	for (int i = 0; i < NDOOR; i++)
		if (!std::strcmp (event_type, DOOR_EVENT[i])) { door[i].target = !std::strcmp (event, "OPEN") ? 1 : 0; return true; }
	return false;
}

// ==============================================================
// Channels and actions (Lua v:get_channel / v:set_channel / v:do_action)

// the systems see the parts broken off (VMSG_PARTLOST; a scenario's lost parts at the start): the radiator's
// halves (each half of its area) and the reactors' pods (the reactor scrams for good). Derived controls,
// not pilot inputs: rad_lost, rx1_lost (the left pod), rx2_lost (the right)
void DeltaGliderV::PartsLost ()
{
	if (!host.Active ()) return;
	auto lost = [this](const char *name) {
		PARTINFO pi;
		for (DWORD i = 0, n = GetPartCount (); i < n; i++)
			if (GetPartInfo (i, &pi) && !std::strcmp (pi.name, name)) return (pi.flags & PART_LOST) != 0;
		return false;
	};
	host.SetDerived ("rad_lost", 0.5 * lost ("left radiator") + 0.5 * lost ("right radiator"));
	host.SetDerived ("rx1_lost", lost ("left reactor pod") ? 1 : 0);
	host.SetDerived ("rx2_lost", lost ("right reactor pod") ? 1 : 0);
}

int DeltaGliderV::clbkGeneric (int msgid, int prm, void *context)
{
	if (msgid == VMSG_PARTLOST) { PartsLost (); return 0; }
	if (msgid == VMSG_CHANNEL_GET || msgid == VMSG_CHANNEL_SET) {
		VESSELCHANNEL *c = (VESSELCHANNEL*)context;
		std::string name = c->name;
		for (int i = 0; i < NDOOR; i++) {
			if (name == std::string ("dgv:") + door[i].name) {
				if (msgid == VMSG_CHANNEL_GET) { c->value = door[i].pos; return 1; }
				return Command ((DoorId)i, c->value > 0.5) ? 1 : 0;
			}
		}
		if (msgid == VMSG_CHANNEL_SET && name == "sys:ctrl:rad_switch") return Command (RADIATOR, c->value > 0.5) ? 1 : 0; // (the dynamic-pressure check)
		if (msgid == VMSG_CHANNEL_GET) {
			if (name == "dgv:locked") { c->value = host.CrewLocked () ? 1 : 0; return 1; }
			return host.Channel (name, c->value) ? 1 : 0;
		}
		return host.SetChannel (name, c->value) ? 1 : 0;
	}
	if (msgid == VMSG_ACTION) {
		if (!std::strcmp ((const char*)context, "toggle:rad_switch")) return ToggleRadiator () ? 1 : 0;
		return host.Action ((const char*)context) ? 1 : 0;
	}
	return 0;
}

// ==============================================================

DLLCLBK VESSEL *ovcInit (OBJHANDLE hvessel, int flightmodel)
{
	return new DeltaGliderV (hvessel, flightmodel);
}

DLLCLBK void ovcExit (VESSEL *vessel)
{
	if (vessel) delete (DeltaGliderV*)vessel;
}
