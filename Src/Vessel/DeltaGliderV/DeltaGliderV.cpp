// DeltaGlider V (see DeltaGliderV.h).
//
// The hull (mesh, hinges, engines, lights, touchdown points, cross-sections,
// inertia and aerodynamics) is the ship's own: DgvHull.h, written from the Blender
// model. Mass and thrust are the stock Delta-glider's (Src/Vessel/DeltaGlider).
#define ORBITER_MODULE
#include "DeltaGliderV.h"
#include "DgvCockpit.h"
#include "DgvPayloadWindow.h"
#include "DgvGimbalPanel.h"
#include "DgvHint.h"
#include "DgvHull.h"
#include "DgvLockerMesh.h"
#include "DgvPanelLock.h"
#include "DgvPanelNose.h"
#include "DgvGlow.h"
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
const VECTOR3 ROT_DRAG = {0.30, 0.16, 0.11};       // resistance to turning (SetRotDrag)
const double RCS_PITCH = 4.0e4, RCS_YAW = 3.0e4, RCS_ROLL = 3.0e4;   // [Nm] its couples in pitch and yaw
const double ISP = 4e4;
const char *PAYLOAD_DIR = "Config/DeltaGliderV/Payloads";
const double RELEASE_SPEED = 0.3;                 // [m/s] the springs under a payload
const double BAY_FEED = 10;                       // [kg/s] hydrogen from a tank in the bay into the ship's (full thrust burns 8)
const double BAY_FRONT = 2.9;                     // [m] z of the bay's front wall
const double SET_DOWN_X = 12;                    // [m] payloads are set down this far to the side (the wing tips: 9.1)
const double SET_DOWN_Z[] = {1.5, -1.5, -4.5, -7.5};   // one behind the other, first on the left
const double REACH = 20;                         // [m] and taken up from this far away
const double GIMBAL_Z = -7.15;                    // [m] the main engines' gimbals: at the bells' throats
const double GIMBAL_SPEED = 10.0;                // [deg/s] (as the Shuttle's main engines)
const double VECTOR_SPEED = 30.0;                // [deg/s] steering with the thrust: the fast actuators' part of the travel
const double VECTOR_MAX = 8.0, VECTOR_SPACE = 3.0; // [deg] at most, in the air and out of it (full thrust turns the ship hard)
const double STROKE = 0.34;                      // [m] the landing gear's struts, from extended to the bump stops
const double GEAR_K[2] = {2.2e5, 4.5e5}, GEAR_C[2] = {3.5e4, 5.5e4}; // [N/m, N s/m] nose, main: 6 to 9 and 11 to 24 cm under the
                                                 // ship's weight, empty to full; damped at 0.4 to 0.5 of critical
const double RAD_MAX_DYNP = 5e3;                 // [Pa] the radiator and the bay doors will not open above this
const double HOVER_DOOR_SHUT = 5.0;              // [s] the hover doors shut this long after the hover engines were last asked for thrust
const double DUMP_FLOW = 20.0;                  // [kg/s] hydrogen through the dump valve: a full tank in 11 minutes
const double WARP_MANUAL = 100.0;                // manual reactor control goes back to automatic above this time acceleration

const char *SYSTEMS_FILE = "Config/DeltaGliderV/systems.json";

// ---- aerodynamics: the hull's own (DgvHull.h, measured by dgv_aero.py). One force-and-moment airfoil; the
// forces are placed where they act on the hull and the moments taken about the centre of mass (where the hull's
// masses put it: DeltaGliderV::AeroCentre), so they follow from the geometry:
// - subsonic (to Mach 0.9): the vortex lattice's lift slope at its aerodynamic centre, the leading edges' vortex
//   lift (rounded edges: about half a sharp delta's) at the planform's centroid; past 28-42 degrees the vortices
//   burst and the normal force falls to a stalled plate's, where Newtonian flow would put it;
// - supersonic (from Mach 1.2): linear theory's slope (4 / sqrt (M^2 - 1)) at the planform's centroid (an even
//   load) plus the cross-flow (Newtonian) force from the hull's table; above Mach 5 the linear part fades and
//   from Mach 6 the hull's Newtonian tables alone;
// - sideslip: the canted fins (their lift slope, stalling past 20-35 degrees), the body's cross-flow and its
//   Munk moment (a slender body in a sideways flow turns away from it), the swept wing's roll with slip;
// - axial: skin friction, the transonic wave drag, the Newtonian impact force; backwards, the base;
// - the elevons (the vortex lattice's lift and its centre; hypersonic, Newtonian impact on the face into the flow)
//   and the rudders (the fins' lift slope; hypersonic as the elevons, less in the wing's lee), as the flight computer sets them (DeltaGliderV::FlightControl).
// The centre of mass lies behind the subsonic aerodynamic centre: the airframe is unstable in pitch below
// Mach 1 and the flight computer flies it (fly-by-wire); hypersonic it trims near 40 degrees by itself.
const double KV = 1.6;                 // vortex lift factor (Polhamus: about 3.2 for a sharp 55-degree delta)
const double CA_FRICTION = 0.0085;     // subsonic skin friction, gaps and base, per planform area
const double CA_WAVE = 0.025;          // transonic peak wave drag (the hull's Newtonian axial force at 0: 0.017)
const double MUNK = 0.6;               // the Munk moment's share left by the real (viscous) cross-flow
const double ELEVON_EFF = 0.8;         // at full travel an elevon gives this much of the linear (small-angle) lift
const double RUDDER_TAU = 0.5;         // a rudder of a quarter of the fin's chord turns the fin's lift this much
const double RUDDER_SHARE = 0.25;      // of the fin's area
const double RUDDER_MAX = 25.0;        // [deg] the rudders' travel (DgvHull.h rudder hinges)
const double ROTATE_RATE = 5.0;        // [deg/s] the nose's rate on the main wheels at full stick
const double LIFT_MAX = 9.0;           // [g] the lift at full stick (the structure holds 12)
const double ROTATE_MAX = 12.0;        // [deg] the nose no higher on the wheels (the tail touches at 17)
const double AILERON_SHARE = 1.0 / 3;  // the elevons' travel the roll command may take (10 of 30 degrees)
const double AILERON_SLOW = 0.6;       // and slow (18 degrees)
const double TURN_FAST = 12.0;         // [deg/s] and the nose comes round to its angles
const double ROLL_FAST = 20.0;         // [deg/s] and above Mach 4 (the yaw that goes with it is the jets' and the rudders')
const double Q_FLY = 20.0;             // [Pa] the flight computer flies the ship from here
const double ALPHA_SLOW = 25.0;        // [deg] slow, the most the stick asks for
const double LIMIT_BUFFET = 0.55;      // the shake at that limit, a share of a full stall's
const double ROLL_SLOW = 60.0, ROLL_GEAR = 40.0; // [deg/s] slow, the roll rate at full stick, gear up and down

double SmoothStep (double a, double b, double x)
{
	double t = std::clamp ((x - a) / (b - a), 0.0, 1.0);
	return t * t * (3 - 2 * t);
}

template<class Row, class F> double Interp (const Row *t, int n, double x, F Row::*key, F Row::*val)
{
	if (x <= t[0].*key) return t[0].*val;
	for (int i = 1; i < n; i++)
		if (x <= t[i].*key) {
			double f = (x - t[i-1].*key) / (t[i].*key - t[i-1].*key);
			return t[i-1].*val + f * (t[i].*val - t[i-1].*val);
		}
	return t[n-1].*val;
}

struct AeroIn {
	double alpha, beta, M;          // [rad], Mach
	VECTOR3 g;                      // the centre of mass (vessel frame)
	double dR, dL, dr;              // elevons (trailing edge down +, a fraction of their travel), rudders (+: force to +x)
	const double *live;             // right and left elevon, right and left fin: 1 there, 0 broken off
};

// force per (q S) and moment per (q S C) about the centre of mass, as Orbiter adds them (F x r)
void AeroModel (const AeroIn &in, VECTOR3 &F, VECTOR3 &Mo)
{
	using namespace dgvhull;
	const double S = AERO_S, C = AERO_C, B = AERO_B, M = in.M;
	const double sa = sin (in.alpha), ca = cos (in.alpha), sb = sin (in.beta), cb = cos (in.beta);
	const double ad = in.alpha * DEG, bd = in.beta * DEG;
	F = _V(0, 0, 0); Mo = _V(0, 0, 0);
	auto add = [&](VECTOR3 f, VECTOR3 r, double w) { F += f * w; Mo += crossp (f, r) * (w / C); };

	// the shares of the flow's square in the ship's plane of symmetry and in its level plane, which the hull's Newtonian
	// numbers are for (1 without slip, and without an angle of attack: sideways to the flow, nothing meets the belly)
	const double vz2 = ca * ca * cb * cb, vy2 = sa * sa * cb * cb, vx2 = sb * sb * ca * ca, v2 = std::max (vx2 + vy2 + vz2, 1e-9);
	const double inPitch = (vy2 + vz2) / v2, inYaw = (vx2 + vz2) / v2;

	// the hull's Newtonian numbers at this angle of attack
	const double nCN = Interp (AERO_NEWTON, NAERO_NEWTON, ad, &AeroPitch::alpha, &AeroPitch::CN) * inPitch;
	const double nCA = Interp (AERO_NEWTON, NAERO_NEWTON, ad, &AeroPitch::alpha, &AeroPitch::CA) * inPitch;
	const double nCm = Interp (AERO_NEWTON, NAERO_NEWTON, ad, &AeroPitch::alpha, &AeroPitch::Cm) * inPitch;
	const double nz = fabs (nCN) > 0.1 ? nCm * C / nCN : AERO_ZC;       // where the Newtonian force acts (stalled: large)
	const double hyp = SmoothStep (3.0, 6.0, M);                         // the hypersonic share
	const double sup = SmoothStep (0.9, 1.2, M);                         // the supersonic share of the rest
	const double w_sub = (1 - sup) * (1 - hyp), w_sup = sup * (1 - hyp);

	// ---- normal force: subsonic and supersonic, blended through the transonic
	const double Ms = std::min (M, 0.9), Mp = std::max (M, 1.2);
	const double cla = Interp (AERO_SUB, NAERO_SUB, Ms, &AeroSub::M, &AeroSub::CLa);
	const double zac = Interp (AERO_SUB, NAERO_SUB, Ms, &AeroSub::M, &AeroSub::zac);
	const double cla9 = AERO_SUB[NAERO_SUB - 1].CLa;
	const double lin = std::min (cla9, 4.0 / sqrt (Mp * Mp - 1));       // supersonic slope (linear theory)
	const double fold = std::min (fabs (ad), 180.0 - fabs (ad));         // (flying backwards: the same stall)
	const double burst = SmoothStep (28.0, 42.0, fold);
	const double stalled = 1.3 * (sa < 0 ? -1 : 1) * (1 - (1 - fabs (sa)) * (1 - fabs (sa)));
	add (_V(0, cla * sa * ca, 0), _V(0, 0, zac), w_sub * (1 - burst));
	add (_V(0, KV * sa * fabs (sa), 0), _V(0, 0, AERO_ZC), w_sub * (1 - burst));
	add (_V(0, stalled, 0), _V(0, 0, nz), w_sub * burst);
	add (_V(0, lin * (1 - SmoothStep (5.0, 8.0, Mp)) * sa * ca, 0), _V(0, 0, AERO_ZC), w_sup);
	F.y += nCN * (w_sup + hyp); Mo.x += nCm * (w_sup + hyp);             // (its moment about the origin as measured)

	// ---- the elevons: per radian of one elevon (trailing edge down) its lift, subsonic at the vortex lattice's
	// centre for it, supersonic by linear theory's fall, hypersonic by impact on its face into the flow
	const double cle = (1 - sup) * Interp (AERO_SUB, NAERO_SUB, Ms, &AeroSub::M, &AeroSub::CLe) + sup * AERO_SUB[NAERO_SUB - 1].CLe * lin / cla9;
	const double zce = Interp (AERO_SUB, NAERO_SUB, Ms, &AeroSub::M, &AeroSub::zce);
	const double cre = Interp (AERO_SUB, NAERO_SUB, Ms, &AeroSub::M, &AeroSub::Cre);
	const double travel = ELEVON_MAX * RAD;
	for (int s = 0; s < 2; s++) {
		const double d = s ? in.dL : in.dR, side = s ? -1 : 1;
		if (!d || !in.live[s]) continue;
		const double xe = cre * B / (0.5 * cle);                        // where one elevon's lift acts
		const double sub_sup = 0.5 * cle * d * travel * ELEVON_EFF;
		// (impact: on whichever face the deflection turns into the flow; from ahead only)
		auto impact = [](double x) { const double sx = sin (std::clamp (x, -PI05, PI05)); return 1.84 * sx * fabs (sx); };
		const double hyp_f = ca > 0 ? inPitch * (impact (in.alpha + d * travel) - impact (in.alpha)) * ELEVON_AREA / S : 0;
		add (_V(0, (1 - hyp) * sub_sup + hyp * hyp_f, 0), _V(side * xe, -0.5, zce), in.live[s]);
		F.z -= 0.6 * fabs (d) * ELEVON_AREA / S * in.live[s];                // (its drag deflected)
	}

	// ---- sideslip (subsonic and supersonic): fins, body, wing
	const double side = 1 - hyp;
	const double finSlope = std::min (FIN_SLOPE, M > 1.2 ? 4.0 / sqrt (M * M - 1) : FIN_SLOPE);
	const double cc = cos (FIN_CANT * RAD), fins = 0.5 * (in.live[2] + in.live[3]);
	const double finStall = SmoothStep (20.0, 35.0, std::min (fabs (bd), 180.0 - fabs (bd)));
	const double finCY = 2 * FIN_AREA * cc * cc / S * (finSlope * sb * cb * (1 - finStall) + 1.1 * sb * fabs (sb) * finStall);
	add (_V(finCY, 0, 0), _V(0, FIN_Y, FIN_Z), side * fins);
	const double rud = 2 * finSlope * RUDDER_TAU * FIN_AREA * cc / S * in.dr * RUDDER_MAX * RAD * ELEVON_EFF;
	add (_V(rud, 0, 0), _V(0, FIN_Y, FIN_Z - 0.6), side * fins);
	add (_V(1.0 * BODY_SIDE / S * sb * fabs (sb), 0, 0), _V(0, 0, BODY_SIDE_Z), side);
	const double munk = MUNK * 2 * BODY_VLAT / S * sb * cb;               // a couple over 1 m, turning the nose away
	add (_V(munk, 0, 0), _V(0, 0, 1), side); add (_V(-munk, 0, 0), _V(0, 0, 0), side);
	const double dih = -0.2 * F.y * sb;                                    // the windward wing lifts more
	add (_V(0, dih, 0), _V(B / 4, 0, 0), side); add (_V(0, -dih, 0), _V(-B / 4, 0, 0), side);

	// ---- hypersonic, the rudders: impact on the face turned into the flow (as the elevons), less in the wing's lee
	if (hyp > 0 && ca > 0 && in.dr) {
		auto impact = [](double x) { const double sx = sin (std::clamp (x, -PI05, PI05)); return 1.84 * sx * fabs (sx); };
		const double lee = 1 - SmoothStep (15.0, 45.0, ad), a = 2 * RUDDER_SHARE * FIN_AREA * cc / S;
		add (_V(a * (impact (in.beta + in.dr * RUDDER_MAX * RAD) - impact (in.beta)), 0, 0), _V(0, FIN_Y, FIN_Z - 0.6), hyp * lee * fins);
	}

	// ---- hypersonic sideslip: the hull's Newtonian table (odd in beta; its moments are about the origin)
	const double sgn = in.beta < 0 ? -1 : 1, ab = std::min (fabs (bd), 90.0);
	F.x += hyp * inYaw * sgn * Interp (AERO_NEWTON_SIDE, NAERO_NEWTON_SIDE, ab, &AeroSide::beta, &AeroSide::CY);
	Mo.y += hyp * inYaw * sgn * Interp (AERO_NEWTON_SIDE, NAERO_NEWTON_SIDE, ab, &AeroSide::beta, &AeroSide::Cn) * B / C;
	Mo.z += hyp * inYaw * sgn * Interp (AERO_NEWTON_SIDE, NAERO_NEWTON_SIDE, ab, &AeroSide::beta, &AeroSide::Cl) * B / C;

	// ---- axial: friction (falling with Mach), wave drag, the Newtonian force; backwards, the base
	const double fric = CA_FRICTION * pow (1 + 0.144 * M * M, -0.65);
	const double wave = CA_WAVE * (M < 1.2 ? SmoothStep (0.85, 1.05, M) : sqrt ((1.2 * 1.2 - 1) / (M * M - 1)));
	double axial = (fric + (1 - hyp) * wave) * ca + hyp * nCA;
	if (ca < 0) axial += (1 - hyp) * nCA * -ca;
	F.z -= axial;

	// ---- the moments about the centre of mass (all forces above act at the airfoil's reference: the origin)
	Mo -= crossp (F, in.g) / C;
}

void AeroCoeff (VESSEL *v, VECTOR3 wind, double alpha, double beta, double gamma, double M, double Re, void *context,
                double *CA, double *CN, double *CY, double *Cl, double *Cm, double *Cn)
{
	const DeltaGliderV *dg = (const DeltaGliderV*)context;
	const DeltaGliderV::Surfaces &c = dg->Controls ();
	AeroIn in = {alpha, beta, M, dg->AeroCentre (), c.elevon[0], c.elevon[1], c.rudder, c.live};
	VECTOR3 F, Mo;
	AeroModel (in, F, Mo);
	*CA = -F.z; *CN = F.y; *CY = F.x;
	*Cm = Mo.x; *Cn = -Mo.y; *Cl = -Mo.z;         // (Orbiter adds Cm, takes away Cn and Cl)
}

// ---- touchdown points: the wheels or the belly first (DgvHull.h), then the hull's outermost points
const int NTDVTX = 6 + dgvhull::NHULLPT;          // (3 to 5: the struts' bump stops)
TOUCHDOWNVTX tdvtx_geardown[NTDVTX], tdvtx_gearup[NTDVTX];

void MakeTouchdownPoints ()
{
	static bool done = false;
	if (done) return;
	done = true;
	for (int i = 0; i < 3; i++) {
		// wheels on their struts, the stock DG's friction; the nose wheel, steered hard at speed, skids at 0.35 g sideways
		// (the ship tips over at 0.9 g). At the end of the stroke the bump stops
		tdvtx_geardown[i] = {dgvhull::WHEELS[i], GEAR_K[i > 0], GEAR_C[i > 0], i ? 3.0 : 0.35, i ? 0.2 : 0.1};
		tdvtx_geardown[3 + i] = {dgvhull::WHEELS[i] + _V(0, STROKE, 0), 2e6, 1e5, 0.1, 0.1};
		tdvtx_gearup[i] = tdvtx_gearup[3 + i] = {dgvhull::BELLY[i], 1e7, 1e5, 3.0, 3.0};
	}
	for (int i = 0; i < dgvhull::NHULLPT; i++)
		tdvtx_geardown[6 + i] = tdvtx_gearup[6 + i] = {dgvhull::HULLPT[i], 1e7, 1e5, 3.0};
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
	throatT[0] = throatT[1] = dgvglow::COLD;
	door[GEAR].pos = door[GEAR].target = 1; // (down, on the ground; a scenario says otherwise)
	MakeTouchdownPoints ();
	DefineAnimations ();
	SystemsMfd::Register (this);
	cameraMode = CameraMfd::Register (this);
	CabinMfd::Register (this);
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
			const dgvhull::Strut *strut = nullptr;               // (a leg: what slides and folds rides on it, below)
			if (d == GEAR) for (const auto &s : dgvhull::STRUT) if (std::find (h.grp, h.grp + h.ngrp, s.piston) != h.grp + h.ngrp) strut = &s;
			MGROUP_TRANSFORM *t;
			if (h.slide) {
				slides.emplace_back (new MGROUP_TRANSLATE (0, Groups (h.grp, h.ngrp), h.ngrp, h.vec));
				t = slides.back ().get ();
			} else {
				rotations.emplace_back (new MGROUP_ROTATE (0, Groups (h.grp, h.ngrp), h.ngrp, h.ref, h.vec, (float)(h.angle * RAD)));
				t = rotations.back ().get ();
			}
			ANIMATIONCOMPONENT_HANDLE parent = h.parent >= 0 && h.parent < (int)comp.size () ? comp[h.parent] : nullptr;
			if (strut) {
				const UINT moved[5] = {strut->piston, strut->linkU, strut->linkL, strut->turn[0], strut->turn[1]};
				t->ngrp = (UINT)(std::remove_if (t->grp, t->grp + t->ngrp, [&](UINT g) { return std::find (moved, moved + 5, g) != moved + 5; }) - t->grp);
			}
			comp.push_back (AddAnimationComponent (a, h.t0, h.t1, t, parent));
			if (strut) {
				StrutAnim &s = strutAnim[strut - dgvhull::STRUT];
				for (UINT *n : {&s.slide, &s.upper, &s.lower}) *n = CreateAnimation (n == &s.slide ? 0 : 0.5);
				slides.emplace_back (new MGROUP_TRANSLATE (0, Groups (&strut->piston, 1), 1, strut->dir * STROKE));
				ANIMATIONCOMPONENT_HANDLE piston = AddAnimationComponent (s.slide, 0, 1, slides.back ().get (), comp.back ());
				rotations.emplace_back (new MGROUP_ROTATE (0, Groups (&strut->linkU, 1), 1, strut->up, strut->axis, 2.0f));
				AddAnimationComponent (s.upper, 0, 1, rotations.back ().get (), comp.back ());
				rotations.emplace_back (new MGROUP_ROTATE (0, Groups (&strut->linkL, 1), 1, strut->lo, strut->axis, 2.0f));
				AddAnimationComponent (s.lower, 0, 1, rotations.back ().get (), piston);
				rotations.emplace_back (new MGROUP_ROTATE (0, Groups (strut->turn, 2), 2, strut->axle, strut->spin, (float)PI2));
				s.wheel = CreateAnimation (0);
				AddAnimationComponent (s.wheel, 0, 1, rotations.back ().get (), piston);
			}
			if (d == NOSE && std::find (h.grp, h.grp + h.ngrp, dgvhull::G_DockRing) != h.grp + h.ngrp) {      // the port's hatch rides on the ring: its petals
				const dgvhull::Anim &P = HullAnim ("nosehatch");
				anim_noseOut = CreateAnimation (0);
				oapiAudioAnimation (GetHandle (), anim_noseOut, AUDIO_ANIM_DOOR, 0.5);
				for (int k = 0; k < P.n; k++) {
					const dgvhull::Hinge &q = P.hinge[k];
					rotations.emplace_back (new MGROUP_ROTATE (0, Groups (q.grp, q.ngrp), q.ngrp, q.ref, q.vec, (float)(q.angle * RAD)));
					AddAnimationComponent (anim_noseOut, 0, 1, rotations.back ().get (), comp.back ());
				}
			}
		}
	}

	// control surfaces, as the flight computer sets them (FlightControl): the elevons' common part (+-30
	// degrees) and each one's own (+-18: the roll), the rudders (+-25). Neutral at 0.5; state 1: trailing edge
	// up (elevator, right aileron), to the right (rudder).
	const dgvhull::Hinge &eL = HullAnim ("elevonL").hinge[0], &eR = HullAnim ("elevonR").hinge[0];
	double up = eL.angle < 0 ? 1.0 : -1.0;          // (the hull's angle turns the trailing edge down)
	UINT both[2] = {eL.grp[0], eR.grp[0]};
	auto rot = [&](const dgvhull::Hinge &h, UINT *g, UINT n, double deg) {
		rotations.emplace_back (new MGROUP_ROTATE (0, Groups (g, n), n, h.ref, h.vec, (float)(deg * RAD)));
		return rotations.back ().get ();
	};
	anim_elevator = CreateAnimation (0.5);
	AddAnimationComponent (anim_elevator, 0, 1, rot (eL, both, 2, up * 60));
	anim_laileron = CreateAnimation (0.5);
	AddAnimationComponent (anim_laileron, 0, 1, rot (eL, both, 1, -up * 60 * AILERON_SLOW));
	anim_raileron = CreateAnimation (0.5);
	AddAnimationComponent (anim_raileron, 0, 1, rot (eR, both + 1, 1, up * 60 * AILERON_SLOW));
	const dgvhull::Hinge &rL = HullAnim ("rudderL").hinge[0], &rR = HullAnim ("rudderR").hinge[0];
	anim_rudder = CreateAnimation (0.5);
	UINT gl = rL.grp[0], gr = rR.grp[0];
	AddAnimationComponent (anim_rudder, 0, 1, rot (rL, &gl, 1, -50));
	AddAnimationComponent (anim_rudder, 0, 1, rot (rR, &gr, 1, -50));

	// the main engines' bells on their gimbals, with the throat's lining and what is fixed to them: yaw, riding on it
	// pitch; 0.5: straight aft, a full travel GIMBAL_MAX to either side
	const UINT bell[2][3] = {{dgvhull::G_BellL, dgvhull::G_ThroatL, dgvhull::G_MechBellL}, {dgvhull::G_BellR, dgvhull::G_ThroatR, dgvhull::G_MechBellR}};
	for (int i = 0; i < 2; i++) {
		const VECTOR3 at = _V(i ? 1.9 : -1.9, dgvhull::MAIN[0].pos.y, GIMBAL_Z);
		auto turn = [&](VECTOR3 axis) {
			rotations.emplace_back (new MGROUP_ROTATE (0, Groups (bell[i], 3), 3, at, axis, (float)(2 * GIMBAL_MAX * RAD)));
			return rotations.back ().get ();
		};
		anim_gimbalYaw[i] = CreateAnimation (0.5);
		anim_gimbalPitch[i] = CreateAnimation (0.5);
		MGROUP_ROTATE *yaw = turn (_V(0,-1,0)), *pitch = turn (_V(1,0,0));
		yaw->ngrp = 0;                                         // (its groups are the pitch's, which rides on it)
		AddAnimationComponent (anim_gimbalPitch[i], 0, 1, pitch, AddAnimationComponent (anim_gimbalYaw[i], 0, 1, yaw));
	}
}

// The struts as far in as the ground pushes them; off it they come out again. The torque links fold with them.
void DeltaGliderV::Struts (double simdt)
{
	for (int i = 0; i < 3; i++) {
		const double to = gearDownPoints ? std::min (GetTouchdownCompression (i), STROKE) : 0;
		double &c = strutIn[i];
		c = std::max (to, c - 0.8 * simdt);
		if (c == strutShown[i]) continue;
		strutShown[i] = c;
		// the links in their plane, along the strut and towards the knee: the knee stays as far from both pins
		const dgvhull::Strut &s = dgvhull::STRUT[i];
		const VECTOR3 n = crossp (s.axis, s.dir);
		struct P { double x, y; };
		auto flat = [&](const VECTOR3 &v) { return P {dotp (v - s.up, s.dir), dotp (v - s.up, n)}; };
		const P k = flat (s.knee), l0 = flat (s.lo), l = {l0.x + c, l0.y};
		const double a2 = k.x * k.x + k.y * k.y, b2 = (k.x - l0.x) * (k.x - l0.x) + (k.y - l0.y) * (k.y - l0.y), d = sqrt (l.x * l.x + l.y * l.y);
		const double along = (a2 - b2 + d * d) / (2 * d), out = sqrt (std::max (0.0, a2 - along * along));
		P u = {l.x / d, l.y / d}, o = {-u.y, u.x};
		if (o.y < 0) o = {-o.x, -o.y};
		const P q = {u.x * along + o.x * out, u.y * along + o.y * out};
		auto turned = [](double x0, double y0, double x1, double y1) { return atan2 (x0 * y1 - y0 * x1, x0 * x1 + y0 * y1); };
		SetAnimation (strutAnim[i].slide, c / STROKE);
		SetAnimation (strutAnim[i].upper, 0.5 + 0.5 * turned (k.x, k.y, q.x, q.y));
		SetAnimation (strutAnim[i].lower, 0.5 + 0.5 * turned (k.x - l0.x, k.y - l0.y, q.x - l.x, q.y - l.y));
	}
}

// The wheels, a pair on each leg: on the ground the tyres' friction brings them to the speed they roll at (the ship
// feels the spin-up as a push back at the axle, and its scrub until they have it) and the brakes let them slip a little,
// short of locking; in the air the bearings slow them, slowly. Raising the gear puts the brakes on (the nose wheels': a
// pad), as airliners do, so that nothing spins in the wells.
void DeltaGliderV::Wheels (double simdt)
{
	if (simdt <= 0) return;
	const bool raising = door[GEAR].target < 0.5 && Powered ("hydraulics");
	VECTOR3 v, w;
	GetGroundspeedVector (FRAME_LOCAL, v);
	GetAngularVel (w);
	const bool landed = (GetFlightStatus () & 1) != 0;
	for (int i = 0; i < 3; i++) {
		const double R = dgvhull::STRUT[i].radius, I = i ? 5.5 : 3.0;     // [kg m2] both wheels, with the brakes' rotors
		const double in = gearDownPoints ? GetTouchdownCompression (i) : 0;
		double &s = wheelSpin[i];
		const double pedal = i ? GetWheelbrakeLevel (i) : 0;
		if (landed) s = 0;
		else if (in > 0) {
			const double roll = (v.z + w.y * dgvhull::WHEELS[i].x) / R * (1 - 0.1 * pedal), was = s;   // (a yaw to the left: the right wheel ahead)
			const double most = 0.7 * GEAR_K[i > 0] * std::min (in, STROKE) * R / I * simdt;           // (dry tyres skidding)
			s += std::clamp (roll - s, -most, most);
			if (fabs (was - roll) * R > 3 && simdt < 0.1) AddForce (_V(0, 0, -(s - was) * I / (R * simdt)), dgvhull::WHEELS[i]);
		} else {
			const double brake = std::max (pedal * (i ? 4000.0 : 0), raising ? (i ? 1200.0 : 250.0) : 0) / I;      // [rad/s2]
			const double slow = (brake + 0.3 + 0.02 * fabs (s)) * simdt;
			s -= std::clamp (s, -slow, slow);
		}
		if (!s) continue;
		wheelTurn[i] += s * simdt / PI2;
		wheelTurn[i] -= floor (wheelTurn[i]);
		SetAnimation (strutAnim[i].wheel, wheelTurn[i]);
	}
}

// ==============================================================
// The main engines' gimbals

DeltaGliderV::Gimbal DeltaGliderV::GimbalSet (int engine) const
{
	const std::string c = engine ? "gimbal_r" : "gimbal_l";
	return host.Active () ? Gimbal {host.Sys ().Control (c + "_pitch"), host.Sys ().Control (c + "_yaw")} : Gimbal {};
}

bool DeltaGliderV::GimbalAuto () const { return !host.Active () || host.Sys ().Control ("gimbal_auto") != 0; }

void DeltaGliderV::SetGimbal (int engine, Gimbal to)
{
	const double r = sqrt (to.pitch * to.pitch + to.yaw * to.yaw), k = r > GIMBAL_MAX ? GIMBAL_MAX / r : 1;
	const std::string c = engine ? "gimbal_r" : "gimbal_l";
	const Gimbal was = GimbalSet (engine);
	const double p = std::round (to.pitch * k * 10) / 10, y = std::round (to.yaw * k * 10) / 10;
	if (p != was.pitch) host.SetControl (c + "_pitch", p);
	if (y != was.yaw) host.SetControl (c + "_yaw", y);
}

void DeltaGliderV::HandGimbal (int engine, Gimbal to)
{
	SetGimbal (engine, to);
	if (gimbalLink) SetGimbal (1 - engine, to);
}

void DeltaGliderV::SetGimbalAuto (bool on)
{
	if (!on && GimbalAuto ()) for (int i = 0; i < 2; i++) SetGimbal (i, gimbalBase[i]);
	host.SetControl ("gimbal_auto", on ? 1 : 0);
}

// The angles, the same for both engines, at which their thrust together passes through the centre of mass: equal
// thrust leaves them parallel, one engine alone points straight through it. The centre of mass is the vessel's origin,
// raised by the payloads.
DeltaGliderV::Gimbal DeltaGliderV::GimbalTrue () const
{
	double f = 0, fx = 0, fy = 0, fz = 0;
	for (int i = 0; i < 2; i++) {
		VECTOR3 at;
		GetThrusterRef (th_main[i], at);
		const double t = GetThrusterLevel (th_main[i]) * GetThrusterMax (th_main[i]) + 1e-3;   // (no thrust: as with equal thrust)
		f += t; fx += t * at.x; fy += t * at.y; fz += t * at.z;
	}
	const double arm = -fz / f, up = bay->MomentY () / GetMass ();
	Gimbal g {atan ((fy / f - up) / arm) * DEG, atan (fx / f / arm) * DEG};
	const double r = sqrt (g.pitch * g.pitch + g.yaw * g.yaw);
	if (r > GIMBAL_MAX) g.pitch *= GIMBAL_MAX / r, g.yaw *= GIMBAL_MAX / r;
	return g;
}

bool DeltaGliderV::Vectoring () const { return GimbalAuto () && (!host.Active () || host.Sys ().Control ("gimbal_vector") != 0); }
void DeltaGliderV::SetVectoring (bool on) { host.SetControl ("gimbal_vector", on ? 1 : 0); }

// Steering with the main engines: takes from a moment wanted [Nm] what they can give at their thrust, at most `most`
// degrees off: both up or down or to a side, one against the other to roll. Pitch goes first, then roll, then yaw.
void DeltaGliderV::Steer (VECTOR3 &want, double most)
{
	steer = {};
	if (!Vectoring () || !Powered ("hydraulics")) return;
	double T = 0, least = 1e30;
	for (int i = 0; i < 2; i++) { const double t = GetThrusterLevel (th_main[i]) * GetThrusterMax (th_main[i]); T += t; least = std::min (least, t); }
	if (T < 1e4) return;
	const double arm = -GIMBAL_Z * T * RAD, side = 2 * 1.9 * least * RAD;   // [Nm] per degree
	steer.pitch = std::clamp (want.x / arm, -most, most);
	if (least > 5e3) steer.roll = std::clamp (want.z / side, -(most - 0.6 * fabs (steer.pitch)), most - 0.6 * fabs (steer.pitch));
	const double left = most - std::max (fabs (steer.pitch), fabs (steer.roll));
	steer.yaw = std::clamp (-want.y / arm, -left, left);
	want.x -= steer.pitch * arm; want.y += steer.yaw * arm; want.z -= steer.roll * side;
}

void DeltaGliderV::Gimbals (double simdt, bool hydraulics)
{
	const bool aut = GimbalAuto ();
	const Gimbal cg = aut ? GimbalTrue () : Gimbal {};
	if (hydraulics) {
		auto follow = [&](double &x, double to) { x += std::clamp (to - x, -VECTOR_SPEED * simdt, VECTOR_SPEED * simdt); };
		follow (steered.pitch, steer.pitch); follow (steered.yaw, steer.yaw); follow (steered.roll, steer.roll);
	}
	for (int i = 0; i < 2; i++) {
		const Gimbal to = aut ? cg : GimbalSet (i);
		Gimbal &b = gimbalBase[i], &g = gimbal[i];
		const double dp = to.pitch - b.pitch, dy = to.yaw - b.yaw, d = sqrt (dp * dp + dy * dy), step = GIMBAL_SPEED * simdt;
		if (!gimbalSeen || (hydraulics && d <= step)) b = to;
		else if (hydraulics) b.pitch += dp / d * step, b.yaw += dy / d * step;
		g = {b.pitch + steered.pitch + (i ? steered.roll : -steered.roll), b.yaw + steered.yaw};
		const double r = sqrt (g.pitch * g.pitch + g.yaw * g.yaw);
		if (r > GIMBAL_MAX) g.pitch *= GIMBAL_MAX / r, g.yaw *= GIMBAL_MAX / r;
		VECTOR3 dir = _V(-tan (g.yaw * RAD), -tan (g.pitch * RAD), 1);
		dir /= length (dir);
		SetThrusterDir (th_main[i], dir);
		const VECTOR3 pivot = _V(i ? 1.9 : -1.9, dgvhull::MAIN[0].pos.y, GIMBAL_Z);
		flameDir[i] = dir;
		flameAt[i] = pivot - dir * (GIMBAL_Z - dgvhull::MAIN[0].pos.z);
		SetAnimation (anim_gimbalYaw[i], 0.5 + 0.5 * atan2 (-dir.x, dir.z) * DEG / GIMBAL_MAX);
		SetAnimation (anim_gimbalPitch[i], 0.5 + 0.5 * asin (-dir.y) * DEG / GIMBAL_MAX);
	}
	gimbalSeen = true;
	// payloads above (or below) the ship's axis raise the centre of mass, which the core leaves at the origin: the main
	// thrust's moment about where it is
	const double up = bay->MomentY () / GetMass ();
	if (up) {
		VECTOR3 F = _V(0,0,0);
		for (int i = 0; i < 2; i++) F += flameDir[i] * (GetThrusterLevel (th_main[i]) * GetThrusterMax (th_main[i]));
		AddForce (F, _V(0, -up, 0));
		AddForce (-F, _V(0, 0, 0));
	}
}

const DgvFit &DeltaGliderV::Fittings () const { return cockpit->Fit (); }
int DeltaGliderV::CockpitView () const { return cockpit && cockpit->Shown () ? cockpit->View () : -1; }

// ==============================================================
// Class capabilities: the stock DG's flight numbers (realistic model) with a
// separate RCS tank, on the hull's geometry

void DeltaGliderV::clbkSetClassCaps (FILEHANDLE cfg)
{
	char path[256];
	if (!oapiReadItem_string (cfg, (char*)"SystemsFile", path)) std::strcpy (path, SYSTEMS_FILE);
	std::vector<std::string> errors;
	bay = std::make_unique<osys::PayloadBay> (osys::LoadPayloadFolder (PAYLOAD_DIR, errors), BAY_FRONT, SECTIONS);
	for (auto &e : errors) oapiWriteLogV ("DeltaGliderV: payload %s", e.c_str ());
	for (int i = 0; i < SECTIONS; i++) slot[i] = CreateAttachment (false, _V(0, 0, BAY_FRONT - i - 0.5), _V(0,1,0), _V(0,0,1), "DGVBAY");
	IncludeAttachedMass (true);
	if (host.Load (path)) dryMass = EMPTY_MASS - host.Sys().TotalStoreMass();
	SetEmptyMass (EMPTY_MASS);
	SetSize (10.0);
	SetVisibilityLimit (7.5e-4, 1.5e-3);
	SetAlbedoRGB (_V(0.6,0.6,0.6));                     // (white above, black below)
	SetGravityGradientDamping (20.0);
	SetCrossSections (dgvhull::CROSS_SECTIONS);
	SetMaxWheelbrakeForce (2e5);
	SetPMI (dgvhull::PMI);
	SetDockParams (dgvhull::DOCK_POS, dgvhull::DOCK_DIR, dgvhull::DOCK_UP);
	SetTouchdownPoints (tdvtx_geardown, NTDVTX);
	SetNosewheelSteering (true);
	SetADCtrlMode (7);                      // the stick moves the surfaces from the start (a scenario's AFCMODE, read later, decides)
	EnableTransponder (true);
	InitNavRadios (4);

	ph_main = CreatePropellantResource (MAIN_TANK);
	ph_rcs  = CreatePropellantResource (RCS_TANK);
	SetDefaultPropellantResource (ph_main);
	double ispscale = (modelidx ? 0.8 : 1.0);

	DefineThrusters ();

	// the hull's aerodynamics (AeroModel); the elevons and rudders act in it, as the flight computer sets them
	// (FlightControl). Orbiter's control surfaces stay for the pilot's input (and the nose wheel's steering):
	// without area of their own, and the module moves the surfaces' animations.
	using namespace dgvhull;
	CreateAirfoil4 (_V(0, 0, 0), AeroCoeff, this, AERO_C, AERO_S, AERO_B * AERO_B / AERO_S);
	CreateControlSurface3 (AIRCTRL_ELEVATOR,     1e-6, 0, _V(0,0,0), AIRCTRL_AXIS_XPOS, 0.5, (UINT)-1);
	CreateControlSurface3 (AIRCTRL_ELEVATORTRIM, 1e-6, 0, _V(0,0,0), AIRCTRL_AXIS_XPOS, 1.0, (UINT)-1);
	CreateControlSurface3 (AIRCTRL_AILERON,      1e-6, 0, _V(0,0,0), AIRCTRL_AXIS_XPOS, 0.3, (UINT)-1);
	CreateControlSurface3 (AIRCTRL_RUDDER,       1e-6, 0, _V(0,0,0), AIRCTRL_AXIS_YPOS, 0.3, (UINT)-1);
	CreateVariableDragElement (&door[GEAR].pos, 0.8, _V(0,-2,3));
	CreateVariableDragElement (&door[RCOVER].pos, 0.2, _V(0,-0.8,7.9));
	CreateVariableDragElement (&door[NOSE].pos, 3, _V(0,-0.4,9.5));
	CreateVariableDragElement (&door[RADIATOR].pos, 1, _V(0,1.5,-4.7));
	CreateVariableDragElement (&door[BRAKE].pos, 6, _V(0,-0.5,-6.4));     // (four panels, 7.6 m2, at 40 degrees)
	CreateVariableDragElement (&door[BAY].pos, 2, _V(0,2,0.4));
	CreateVariableDragElement (&door[HOVER].pos, 0.3, _V(0,-1.6,0));
	// rotation damping: Orbiter's q x cs.y x k x omega, k matched at 300 m/s to the hull's pitch damping
	// (Cmq -1.5 on its chord), yaw (Cnr -0.3) and roll (Clp -0.2 on its span)
	SetRotDrag (ROT_DRAG);

	// navigation lights (on while the "lights" load has power): red on the left wing tip, green on the
	// right, white on the tail; strobes atop the fins
	static VECTOR3 bpos[5] = {dgvhull::LIGHT_LEFT, dgvhull::LIGHT_RIGHT, dgvhull::LIGHT_TAIL, dgvhull::STROBE_LEFT, dgvhull::STROBE_RIGHT};
	static VECTOR3 bcol[5] = {{1.0,0.5,0.5}, {0.5,1.0,0.5}, {1,1,1}, {1,1,1}, {1,1,1}};
	for (int i = 0; i < 5; i++) {
		beacon[i].shape = (i < 3 ? BEACONSHAPE_DIFFUSE : BEACONSHAPE_STAR);
		beacon[i].pos = bpos+i;
		beacon[i].col = bcol+i;
		beacon[i].size = (i < 2 ? 0.12 : i == 2 ? 0.04 : 0.25); // (its light reaches 8 times this: larger, it floods the wing; the tail's, close between the engines, their pods)
		beacon[i].falloff = (i < 3 ? 0.4 : 0.6);
		beacon[i].period = (i < 3 ? 0 : 1.13);
		beacon[i].duration = 0.05;
		beacon[i].tofs = (6-i)*0.2;
		beacon[i].active = false;
		AddBeacon (beacon+i);
	}

	MakeLights ();
	SetMeshVisibilityMode (AddMesh (oapiLoadMeshGlobal ("DeltaGliderV\\dgvb")), MESHVIS_EXTERNAL | MESHVIS_VC);
	SetCameraOffset (dgvhull::EYE);
	// the panel, in the virtual cockpit mode only
	cockpit = std::make_unique<DgvCockpit> (*this);
	const char *page[DgvCockpit::NPAGE] = {"dgvp", "dgvp_sys", "dgvp_dock", "dgvp_rx", "dgvp_bar"};
	for (int i = 0; i < DgvCockpit::NPAGE; i++) {
		const UINT panel = AddMesh (oapiLoadMeshGlobal ((std::string ("DeltaGliderV\\") + page[i]).c_str ()));
		SetMeshVisibilityMode (panel, i ? MESHVIS_NEVER : MESHVIS_VC);
		cockpit->Init (i, panel);
	}
	const UINT seat = AddMesh (oapiLoadMeshGlobal ("DeltaGliderV\\dgvp_seat"));
	SetMeshVisibilityMode (seat, MESHVIS_NEVER);
	cockpit->InitSeat (seat);
	// the airlock's chamber and its two doors: each draws back into the chamber, then slides aside
	lockMesh = AddMesh (oapiLoadMeshGlobal ("DeltaGliderV\\dgvp_lock"));
	SetMeshVisibilityMode (lockMesh, MESHVIS_VC);
	static UINT leaf[2][2] = {{dgvlock::G_DoorInBody, dgvlock::G_DoorInParts}, {dgvlock::G_DoorOutBody, dgvlock::G_DoorOutParts}};
	const VECTOR3 way[2][2] = {{dgvlock::IN_BACK, dgvlock::IN_SLIDE}, {dgvlock::OUT_BACK, dgvlock::OUT_SLIDE}};
	for (int d = 0; d < 2; d++) {
		const UINT a = (d ? anim_lockOut : anim_lockIn) = CreateAnimation (0);
		for (int i = 0; i < 2; i++) {
			slides.emplace_back (new MGROUP_TRANSLATE (lockMesh, leaf[d], 2, way[d][i]));
			AddAnimationComponent (a, i ? 0.25 : 0, i ? 1 : 0.25, slides.back ().get ());
		}
		oapiAudioAnimation (GetHandle (), a, AUDIO_ANIM_DOOR, 0.5);
	}
	// the inside of the airlock in the nose, and its inner hatch, which swings up under the roof
	noseMesh = AddMesh (oapiLoadMeshGlobal ("DeltaGliderV\\dgvp_nose"));
	SetMeshVisibilityMode (noseMesh, MESHVIS_VC);
	static UINT inner[2] = {dgvnose::G_NoseHatchBody, dgvnose::G_NoseHatchParts};
	anim_noseIn = CreateAnimation (0);
	rotations.emplace_back (new MGROUP_ROTATE (noseMesh, inner, 2, dgvnose::HATCH_HINGE, _V(1,0,0), (float)dgvnose::HATCH_TURN));
	AddAnimationComponent (anim_noseIn, 0, 1, rotations.back ().get ());
	oapiAudioAnimation (GetHandle (), anim_noseIn, AUDIO_ANIM_DOOR, 0.5);
	lockerMesh = AddMesh (oapiLoadMeshGlobal ("DeltaGliderV\\dgvp_lockers"));
	SetMeshVisibilityMode (lockerMesh, MESHVIS_VC);
	suits.Create (*this, lockerMesh, dgvlockers::MOVE, dgvlockers::NMOVE);
	cockpit->Loose ().Create ();
	cockpit->Safety ().Create ();
}

// ==============================================================
// Lights: the hull's lamps (DgvHull.h LAMP[]), each circuit with its switch and load in systems.json. The bay's
// lamps come on as its doors open, the wells' and the docking tunnel's with the gear and the nose, on the
// navigation lights' load; the landing lamps are on the nose leg and go out as it folds.

namespace {
struct CircuitSpec {
	const char *name, *load;
	double range, cd, umbra, penumbra;       // [m] how far it is reckoned; [cd] each lamp's intensity; [deg] 0: all round
	COLOUR4 col;
	double lens;                             // the lens's own light (mesh emission: 1 is about 300 cd/m2)
	int vis;
};
const CircuitSpec CIRCUIT[DeltaGliderV::NCIRCUIT] = {
	{"land",  "lt_land",  1500, 1.5e5, 18, 34, {1.00f, 0.96f, 0.90f, 0}, 60, LightEmitter::VIS_ALWAYS},
	{"dock",  "lt_dock",   300, 8000,  30, 60, {1.00f, 0.97f, 0.93f, 0}, 40, LightEmitter::VIS_ALWAYS},
	{"flood", "lt_flood",   60, 500,   40, 90, {1.00f, 0.95f, 0.88f, 0}, 20, LightEmitter::VIS_ALWAYS},
	{"area",  "lt_area",    20, 250,  120, 166, {1.00f, 0.95f, 0.88f, 0}, 12, LightEmitter::VIS_ALWAYS},   // (the ground about the parked ship: 15-45 lux beside it)
	{"cabin", "lt_cabin",    6, 200,    0,  0, {1.00f, 0.86f, 0.68f, 0}, 3.4, LightEmitter::VIS_ALWAYS},   // (a real light: not the client's spill of a cockpit-only one)
	{"bay",   "lights",     15, 1000,  70, 140, {1.00f, 0.95f, 0.88f, 0}, 15, LightEmitter::VIS_ALWAYS},
	{"well",  "lights",      8, 60,     0,  0, {1.00f, 0.93f, 0.84f, 0},  8, LightEmitter::VIS_EXTERNAL},
};
}

void DeltaGliderV::MakeLights ()
{
	const COLOUR4 none = {0, 0, 0, 0};
	for (int i = 0; i < dgvhull::NLAMP; i++) {
		const dgvhull::Lamp &l = dgvhull::LAMP[i];
		int c = 0;
		while (c < NCIRCUIT && std::strcmp (CIRCUIT[c].name, l.circuit)) c++;
		if (c == NCIRCUIT) { oapiWriteLogV ("DeltaGliderV: lamp '%s' on no known circuit '%s'", l.name, l.circuit); continue; }
		const CircuitSpec &s = CIRCUIT[c];
		// (the client's unit is sunlight, about 1.26e5 lux; inverse square, softened within 0.3 m)
		const float k = (float)(s.cd / 1.26e5);
		const COLOUR4 col = {k * s.col.r, k * s.col.g, k * s.col.b, 0};
		LightEmitter *e = s.umbra > 0
			? (LightEmitter*)AddSpotLight (l.pos, l.dir, s.range, 0.09, 0, 1, s.umbra * RAD, s.penumbra * RAD, col, col, none)
			: (LightEmitter*)AddPointLight (l.pos, s.range, 0.09, 0, 1, col, col, none);
		e->SetVisibility ((LightEmitter::VISIBILITY)s.vis);
		e->SetEnclosed (c >= AREA);       // (the cabin, the bay, the wells and the nose's tunnel: out through windows and doors only; the area lamps: not in)
		e->SetGroundLight (c == AREA);
		e->Activate (false);
		lamps.push_back ({e, c});
	}
}

void DeltaGliderV::Lights (double simdt)
{
	const double open[NCIRCUIT] = {door[GEAR].pos > 0.95 ? 1.0 : 0.0, 1, 1, 1, 1, door[BAY].pos > 0.02 ? 1.0 : 0.0,
		door[GEAR].pos > 0.02 || door[NOSE].pos > 0.02 ? 1.0 : 0.0};
	for (int c = 0; c < NCIRCUIT; c++) {
		double to = host.Active () && Powered (CIRCUIT[c].load) ? open[c] : 0;
		lampLevel[c] = to + (lampLevel[c] - to) * exp (-simdt / 0.08);
		if (fabs (lampLevel[c] - to) < 0.01) lampLevel[c] = to;
	}
	for (auto &l : lamps) {
		// (in the panel's view its own lamp stands for the cabin's)
		l.first->Activate (lampLevel[l.second] > 0 && !(l.second == CABIN && cockpit->Shown () && oapiCameraInternal () && oapiCameraTarget () == GetHandle ()));
		l.first->SetIntensity (lampLevel[l.second]);
	}
	cockpit->CabinLight (lampLevel[CABIN]);
	for (int i = 0; i < 2; i++)
		throatT[i] = dgvglow::Step (throatT[i], GetThrusterLevel (th_main[i]) * GetThrusterMax0 (th_main[i]) / mainMax, simdt);
	Glow (false);
	suits.Step (*this, oapiGetSimStep (), false);
	cockpit->Safety ().Ship (simdt, oapiGetTimeAcceleration () == 1 ? oapiGetSimStep () : oapiGetSysStep ());
	LockLook (false);
}

// the airlock's chamber: seen from outside through the open bay only, its lamp on the cabin lamps' circuit
void DeltaGliderV::LockLook (bool force)
{
	const bool seen = door[BAY].pos > 0, lit = lampLevel[CABIN] > 0;
	if (force || seen != lockSeen) SetMeshVisibilityMode (lockMesh, (lockSeen = seen) ? MESHVIS_EXTERNAL | MESHVIS_VC : MESHVIS_VC);
	const bool port = nose.Pos (osys::Airlock::OUTER) > 0;       // (and the nose's, through its outer hatch)
	if (force || port != noseShown) SetMeshVisibilityMode (noseMesh, (noseShown = port) ? MESHVIS_EXTERNAL | MESHVIS_VC : MESHVIS_VC), SetMeshVisibilityMode (lockerMesh, port ? MESHVIS_EXTERNAL | MESHVIS_VC : MESHVIS_VC);
	const bool cabin = oapiCameraInternal () && oapiCameraTarget () == GetHandle ();
	const bool open = suits.At (0) > 0 || suits.At (1) > 0;
	if (!force && lit == lockLit && cabin == lockCabin && open == suitsShown) return;
	lockLit = lit, lockCabin = cabin, suitsShown = open;
	auto flag = [this](UINT mesh, UINT group, DWORD f, bool on) {
		DEVMESHHANDLE dev = visual ? GetDevMesh (visual, mesh) : nullptr;
		if (!dev) return;
		GROUPEDITSPEC ge = {};
		ge.flags = on ? GRPEDIT_ADDUSERFLAG : GRPEDIT_DELUSERFLAG, ge.UsrFlag = f;
		oapiEditMeshGroup (dev, group, &ge);
	};
	flag (lockMesh, dgvlock::G_LampLock, 0x2, !lit);
	flag (noseMesh, dgvnose::G_LampNose, 0x2, !lit);
	flag (noseMesh, 0, 0x08000000, cabin);
	flag (0, dgvhull::G_CabinShell, 0x2, cabin && open);                // (the pressure hull's shell runs through the lockers' insides: out of sight from in here)
	flag (lockMesh, 0, 0x08000000, cabin);                              // (VkMesh::GRP_CABIN: from the seats the cabin's lamps light it)
}

void DeltaGliderV::Glow (bool force)
{
	DEVMESHHANDLE mesh = visual ? GetDevMesh (visual, 0) : nullptr;
	MESHHANDLE tpl = GetMeshTemplate (0);
	if (!mesh || !tpl) return;
	auto set = [&](UINT group, const float rgb[3]) {
		MESHGROUP *g = group < oapiMeshGroupCount (tpl) ? oapiMeshGroup (tpl, group) : nullptr;
		MATERIAL *t = g && g->MtrlIdx < oapiMeshMaterialCount (tpl) ? oapiMeshMaterial (tpl, g->MtrlIdx) : nullptr;
		if (!t) return;
		MATERIAL m = *t;
		m.emissive.r = rgb[0], m.emissive.g = rgb[1], m.emissive.b = rgb[2];
		oapiSetMaterial (mesh, g->MtrlIdx, &m);
	};
	const UINT lens[NCIRCUIT] = {dgvhull::G_LampLand, dgvhull::G_LampDock, dgvhull::G_LampFlood, dgvhull::G_LampArea, dgvhull::G_LampCabin,
		dgvhull::G_LampBay, dgvhull::G_LampWell};
	for (int c = 0; c < NCIRCUIT; c++) {
		if (!force && lampLevel[c] == lampShown[c]) continue;
		lampShown[c] = lampLevel[c];
		const CircuitSpec &s = CIRCUIT[c];
		float f = (float)(s.lens * lampLevel[c]), rgb[3] = {f * s.col.r, f * s.col.g, f * s.col.b};
		set (lens[c], rgb);
	}
	bool avionics = host.Active () && Powered ("avionics");
	if (force || avionics != screensShown) {
		screensShown = avionics;
		float f = avionics ? 1.0f : 0.0f, rgb[3] = {f, f, f};
		set (dgvhull::G_Console, rgb);
	}
	// (the throats and chambers only: the nozzles are cooled. Their texture fades the glow out towards the bell)
	const UINT throat[2] = {dgvhull::G_ThroatL, dgvhull::G_ThroatR};
	for (int i = 0; i < 2; i++) {
		if (!force && fabs (throatT[i] - throatShown[i]) < 2) continue;
		throatShown[i] = throatT[i];
		GROUPEDITSPEC ge = {};
		ge.flags = GRPEDIT_ADDUSERFLAG, ge.UsrFlag = 0x20000000;             // (VkMesh::GRP_HEAT: seen glowing by day too)
		oapiEditMeshGroup (mesh, throat[i], &ge);
		float rgb[3];
		dgvglow::Light (throatT[i], rgb);
		set (throat[i], rgb);
	}
}

void DeltaGliderV::clbkVisualCreated (VISHANDLE vis, int refcount)
{
	visual = vis;
	Glow (true);
	LockLook (true);
	cockpit->VisualCreated (vis);
}

bool DeltaGliderV::clbkLoadGenericCockpit ()
{
	cockpit->Leave ();
	SetCameraOffset (dgvhull::EYE);
	return true;
}

bool DeltaGliderV::clbkLoadVC (int id) { return cockpit->Load (id); }
bool DeltaGliderV::clbkVCMouseEvent (int id, int event, VECTOR3 &p) { return cockpit->Mouse (id, event, p); }

void DeltaGliderV::clbkMFDMode (int, int) { cockpit->KeysChanged (); }

void DeltaGliderV::clbkVisualDestroyed (VISHANDLE vis, int refcount)
{
	if (visual == vis) { visual = nullptr; cockpit->VisualDestroyed (); }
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
		// (the nozzles are 5 cm below the centre of mass: trimmed to push through it, or a burn pitches the ship; the
		// thrust acts at the gimbal)
		th_main[i] = CreateThruster (_V(j.pos.x, 0, GIMBAL_Z), -j.jet, mainMax, ph_main, ISP, ISP*ispscale);
		flameAt[i] = j.pos; flameDir[i] = -j.jet;             // (they turn with the bell: Gimbals)
		EXHAUSTSPEC es = {th_main[i], NULL, flameAt+i, flameDir+i, 8, 1.2 * j.r, 0, 0, NULL, 0};
		AddExhaust (&es);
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
		if (double c[3]; !std::strncmp (s, "CLOCK ", 6) && std::sscanf (s + 6, "%lf %lf %lf", c, c + 1, c + 2) == 3) { metFrom = c[0], swSum = c[1], swFrom = c[2]; continue; }   // (one number alone: the core's, the clock a relativistic ship carries along)
		if (!std::strncmp (s, "TRIM ", 5)) { SetControlSurfaceLevel (AIRCTRL_ELEVATORTRIM, std::clamp (std::atof (s + 5), -1.0, 1.0), true); continue; }
		if (!std::strncmp (s, "ATTPROG ", 8)) { program = std::atoi (s + 8); continue; }
		if (!std::strncmp (s, "FROST ", 6)) { std::sscanf (s + 6, "%lf %lf", &frost, &pane); frost = std::clamp (frost, 0.0, 1.0); continue; }
		if (suits.ParseLine (s) || cockpit->Loose ().ParseLine (s) || cockpit->Fit ().ParseLine (s) || cockpit->Knee ().ParseLine (s) || cockpit->Comfort ().ParseLine (s) || cockpit->Safety ().ParseLine (s)) continue;
		if (!std::strncmp (s, "POD ", 4)) {
			int l[2], v[2];
			VECTOR3 a[2];
			if (std::sscanf (s + 4, "%d %d %d %d %lf %lf %lf %lf %lf %lf", l, l + 1, v, v + 1, &a[0].x, &a[0].y, &a[0].z, &a[1].x, &a[1].y, &a[1].z) == 10)
				for (int i = 0; i < 2; i++) pod.lamp[i] = l[i] != 0, pod.vent[i] = v[i] != 0, pod.aim[i] = a[i];
			continue;
		}
		if (!std::strncmp (s, "PAYLOAD ", 8)) {
			std::string err;
			if (!bay->Load (s + 8, err)) oapiWriteLogV ("DeltaGliderV: %s: PAYLOAD %s", GetName (), err.c_str ());
			for (auto &i : bay->Items ()) PlaceSlot (i);         // (before the saved attachments are joined)
			bayPending = true;
			continue;
		}
		if (!std::strncmp (s, "WARPDRIVE ", 10)) {
			double way = 0, field = 0;
			int t = 0;
			if (std::sscanf (s + 10, "%lf %lf %d", &way, &field, &t) >= 1) warp.Restore (way, field, (DgvWarpDrive::Trouble)t);
			continue;
		}
		if (!std::strncmp (s, "WARPTARGET ", 11)) { warpTarget = s + 11; while (!warpTarget.empty () && std::isspace ((unsigned char)warpTarget.back ())) warpTarget.pop_back (); continue; }
		if (!std::strncmp (s, "PAYLOAD_LEFT ", 13)) {
			if (!bay->LoadContents (s + 13)) oapiWriteLogV ("DeltaGliderV: %s: line not used: %s", GetName (), s);
			continue;
		}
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

// The passengers breathe with the pilot (the systems' crew count, saved as SYS CREW). They come and go only where
// there is somewhere to go: on the ground or docked
int DeltaGliderV::Passengers () const
{
	return host.Active () ? std::clamp (host.Sys ().Air ().CrewCount () - 1, 0, MAX_PASSENGERS) : 0;
}

bool DeltaGliderV::Board (int n)
{
	if (!host.Active () || host.CrewLocked () || n < 0 || n > MAX_PASSENGERS) return false;
	if (!GroundContact () && !DockingStatus (0)) { Message ("Passengers can only board or leave when landed or docked"); return false; }
	host.Sys ().Air ().SetCrewCount (1 + n);
	if (Recording ()) RecordEvent ("CREW", std::to_string (1 + n).c_str ());
	return true;
}

void DeltaGliderV::clbkSaveState (FILEHANDLE scn)
{
	VESSEL4::clbkSaveState (scn);
	if (!GetADCtrlMode ()) oapiWriteLine (scn, (char*)"  AFCMODE 0");   // (the core writes only a mode that is on)
	char buf[64];
	for (int i = 0; i < NDOOR; i++) {
		std::snprintf (buf, sizeof buf, "%0.6f %d", door[i].pos, (int)door[i].target);
		oapiWriteScenario_string (scn, (char*)DOOR_EVENT[i], buf);
	}
	if (metFrom >= 0 || swFrom >= 0 || swSum > 0) {
		std::snprintf (buf, sizeof buf, "%.8f %.2f %.8f", metFrom, swSum, swFrom);
		oapiWriteScenario_string (scn, (char*)"CLOCK", buf);
	}
	if (const double trim = GetControlSurfaceLevel (AIRCTRL_ELEVATORTRIM); trim != 0) {
		std::snprintf (buf, sizeof buf, "%.4f", trim);
		oapiWriteScenario_string (scn, (char*)"TRIM", buf);
	}
	for (int m = NAVMODE_KILLROT; m <= NAVMODE_ANTINORMAL; m++) if (GetNavmodeState (m)) oapiWriteScenario_int (scn, (char*)"ATTPROG", m);
	if (frost > 0) {
		std::snprintf (buf, sizeof buf, "%.4f %.2f", frost, pane);
		oapiWriteScenario_string (scn, (char*)"FROST", buf);
	}
	if (!bay->Items ().empty ()) oapiWriteScenario_string (scn, (char*)"PAYLOAD", (char*)bay->Save ().c_str ());
	for (auto &l : bay->SaveContents ()) oapiWriteScenario_string (scn, (char*)"PAYLOAD_LEFT", (char*)l.c_str ());
	if (warp.Out ()) {
		std::snprintf (buf, sizeof buf, "%.6f %.6f %d", warp.Way (), warp.Field (), (int)warp.Why ());
		oapiWriteScenario_string (scn, (char*)"WARPDRIVE", buf);
	}
	if (!warpTarget.empty () && HasWarpDrive ()) oapiWriteScenario_string (scn, (char*)"WARPTARGET", (char*)warpTarget.c_str ());
	suits.Save (scn);
	cockpit->Loose ().Save (scn), cockpit->Fit ().Save (scn), cockpit->Knee ().Save (scn), cockpit->Comfort ().Save (scn), cockpit->Safety ().Save (scn);
	if (pod.lamp[0] || pod.lamp[1] || pod.vent[0] || pod.vent[1]) {
		std::snprintf (buf, sizeof buf, "%d %d %d %d  %.3f %.3f %.3f  %.3f %.3f %.3f", pod.lamp[0], pod.lamp[1], pod.vent[0], pod.vent[1], pod.aim[0].x, pod.aim[0].y, pod.aim[0].z, pod.aim[1].x, pod.aim[1].y, pod.aim[1].z);
		oapiWriteScenario_string (scn, (char*)"POD", buf);
	}
	host.SaveState (scn);
}

void DeltaGliderV::clbkPostCreation ()
{
	host.PostCreation ();
	PartsLost (!PrepareParts ()); // (a new ship: its parts made on a thread meanwhile)
	for (int i = 0; i < NDOOR; i++) SetAnimation (door[i].anim, door[i].pos);
	suits.Step (*this, 0, true);
	SetTouchdown (!(door[GEAR].pos < 1));
	ApplySystems (0, false);
	if (program >= NAVMODE_KILLROT && program <= NAVMODE_ANTINORMAL) ActivateNavmode (program);
}

// ==============================================================
// Payload bay

void DeltaGliderV::PlaceSlot (const osys::BayItem &item)
{
	const osys::PayloadType *t = bay->Type (item.type);
	const osys::PayloadBox b = osys::BodyBox (*t);
	SetAttachmentParams (slot[item.at], _V(0, 0.5 * (b.y0 + b.y1), BAY_FRONT - item.at - t->cg), _V(0,1,0), _V(0,0,1));
}

bool DeltaGliderV::MakePayload (const osys::BayItem &item)
{
	const std::string cls = "DGV_" + item.type, base = std::string (GetName ()) + "-" + item.type;
	std::string name = base;
	for (int n = 2; oapiGetVesselByName ((char*)name.c_str ()); n++) name = base + "-" + std::to_string (n);
	VESSELSTATUS2 vs;
	std::memset (&vs, 0, sizeof vs);
	vs.version = 2;
	GetStatusEx (&vs);
	vs.status = 0; vs.flag = 0; vs.nfuel = vs.nthruster = vs.ndockinfo = 0;
	vs.fuel = nullptr; vs.thruster = nullptr; vs.dockinfo = nullptr;
	OBJHANDLE h = oapiCreateVesselEx (name.c_str (), cls.c_str (), &vs);
	if (!h) { oapiWriteLogV ("DeltaGliderV: cannot make payload %s", cls.c_str ()); return false; }
	PlaceSlot (item);
	return AttachChild (h, slot[item.at], oapiGetVesselInterface (h)->GetAttachmentHandle (true, 0));
}

void DeltaGliderV::BurstBay ()
{
	PARTINFO pi;
	bool broke = false;
	for (DWORD i = 0, n = GetPartCount (); i < n; i++)
		if (GetPartInfo (i, &pi) && !(pi.flags & PART_LOST) && std::strstr (pi.name, "bay door")) broke = BreakPart (i, 3) || broke;
	if (broke) Message ("Payload torn loose through the bay doors");
}

void DeltaGliderV::CheckBay ()
{
	if (bayPending) {
		bayPending = false;
		for (auto &i : bay->Items ()) if (!Payload (i.at)) MakePayload (i);
	}
	bool module = false;
	int plugs = 0;
	for (int i = (int)bay->Items ().size () - 1; i >= 0; i--) {
		const osys::BayItem &item = bay->Items ()[i];
		OBJHANDLE h = Payload (item.at);
		if (!h) {
			// (gone though nobody let it go, and still about: torn loose. Through shut doors it takes them along)
			if (held[item.at] && oapiIsVessel (held[item.at]) && door[BAY].pos < 0.5) BurstBay ();
			held[item.at] = nullptr;
			bay->Remove (i);
			continue;
		}
		held[item.at] = h;
		VESSEL *p = oapiGetVesselInterface (h);
		const double m = bay->ItemMass (item);
		if (std::fabs (p->GetEmptyMass () - m) > 1e-6) p->SetEmptyMass (m);
		if (bay->Type (item.type)->atAirlock) module = true;
		if (!bay->Type (item.type)->systems.empty ()) plugs++;
	}
	for (int k = 1; k <= 4; k++) if (CargoArmed (k)) {      // (nothing there to let go, or no power for its latches: not armed)
		const int i = bay->ByKey (k);
		if (i < 0 || !bay->Type (bay->Items ()[i].type)->releasable || !Powered ("bay_power")) host.SetDerived ("cargo_arm" + std::to_string (k), 0);
	}
	host.SetDerived ("sat_feed1", plugs > 0), host.SetDerived ("sat_feed2", plugs > 1);
	if (host.Active () && (host.Sys().Control ("module") != 0) != module) {
		// come aboard, both airlock doors stand open to it (its air is the cabin's); gone, the outer one is shut
		host.SetDerived ("module", module ? 1 : 0);
		if (std::fabs (AirlockAir ().cabin - AirlockAir ().beyond) < osys::Airlock::SAFE || !module) {
			host.SetDerived ("outer_valve", module ? 1 : 0);
			airlock.Put (osys::Airlock::OUTER, module);
			if (module) { host.SetDerived ("inner_valve", 1); airlock.Put (osys::Airlock::INNER, true); }
		}
		AirlockDoors (0);
	}
}

void DeltaGliderV::FeedFromBay (double simdt)
{
	if (bay->Items ().empty () || !(simdt > 0)) return;
	if (host.Active ()) bay->Feed (host.Sys().Store ());
	const double have = GetPropellantMass (ph_main), room = std::min (GetPropellantMaxMass (ph_main) - have, BAY_FEED * simdt);
	if (room <= 0) return;
	const double got = bay->TakeHydrogen (room);
	if (got > 0) SetPropellantMass (ph_main, have + got);
}

// ---- the warp drive

int DeltaGliderV::WarpItem () const
{
	for (int i = 0; i < (int)bay->Items ().size (); i++) if (bay->Type (bay->Items ()[i].type)->warp) return i;
	return -1;
}

double DeltaGliderV::WarpEnergy () const { double e = 0; host.Channel ("sys:acc:warp", e); return e; }

DgvWarpDrive::Ship DeltaGliderV::WarpShip ()
{
	DgvWarpDrive::Ship s;
	const int i = WarpItem ();
	s.aboard = i >= 0 && host.Active ();
	if (!s.aboard) return s;
	const auto &el = host.Sys ().Elec ();
	double torn = 0;
	if (const OBJHANDLE h = Payload (bay->Items ()[i].at)) oapiVesselChannel (h, "ring:broken", &torn);
	s.power = Powered ("bay_power");
	s.air = GetDynPressure ();
	s.space = !GroundContact () && s.air < 1 && GetAltitude (ALTMODE_GROUND) > 1000;
	s.docked = Docked ();
	s.damaged = broken || torn > 0;
	s.thrust = std::max ({GetThrusterGroupLevel (THGROUP_MAIN), GetThrusterGroupLevel (THGROUP_HOVER), GetThrusterGroupLevel (THGROUP_RETRO)}) > 0;
	for (const char *rx : {"rx1", "rx2"}) s.reactors = s.reactors || el.ReactorState (rx) == osys::Electrical::RxState::On;
	s.doors = door[BAY].pos, s.radiator = door[RADIATOR].pos;
	s.energy = WarpEnergy (), s.feed = el.AccumulatorFeed ("warp");
	s.moving = trip.phase != 0;
	return s;
}

bool DeltaGliderV::WarpOrder (DgvWarpDrive::Order what, bool on)
{
	using Order = DgvWarpDrive::Order;
	if (host.CrewLocked ()) return false;
	const char *why = on ? WarpRefusal (what) : HasWarpDrive () ? nullptr : "not installed";
	if (why) { Message (std::string ("Warp drive: ") + why); return false; }
	if (what == Order::Charge || what == Order::Field) return host.SetControl (what == Order::Field ? "wd_field" : "wd_charge", on);
	return host.SetControl ("wd_unfold", (what == Order::Unfold) == on) && host.SetControl ("wd_hold", 0);
}

DeltaGliderV::WarpLack DeltaGliderV::WarpLacks ()
{
	using Order = DgvWarpDrive::Order;
	const DgvWarpDrive::Ship s = WarpShip ();
	if (!s.aboard || s.moving) return {};
	const osys::ShipSystems &sys = host.Sys ();
	const bool stowed = !warp.Out ();
	if (stowed && !s.space) return {"In space only"};
	const char *why = warp.Refusal (stowed ? Order::Unfold : warp.Way () < 1 ? Order::Fold : Order::Charge, s);
	const bool ill = warp.Why () != DgvWarpDrive::Trouble::None;      // (the state line names it: here only what mends it)
	if (!why || (!stowed && !ill && warp.Way () >= 1 && s.energy >= DgvWarpDrive::FULL && s.power)) return {};
	auto off = [&](const char *load, const char *name) {     // (switched on without effect: its bus is dead)
		return sys.Control (load) != 0 ? WarpLack {name} : WarpLack {name, "Turn on", load};
	};
	auto shut = [&](DoorId d, const char *in, const char *moves, const char *fix) {
		if (!Powered ("hydraulics")) return off ("hydraulics", "No hydraulic power");
		return (d == RADIATOR ? sys.Control ("rad_switch") != 0 : door[d].target > 0.5) ? WarpLack {moves} : WarpLack {in, fix, nullptr, d};
	};
	if (!s.power) return off ("bay_power", "No bay power");
	if (s.doors < 1) return shut (BAY, "Bay doors closed", "Bay doors opening", "Open");
	if (s.radiator < 1 && !s.docked && !(stowed && s.damaged)) return shut (RADIATOR, "Radiator stowed", "Radiator extending", "Extend");
	if (ill) return {};
	if (!stowed && !s.reactors) return {"Reactors off"};
	std::string t (why);
	t[0] = (char)std::toupper ((unsigned char)t[0]);
	return {t};
}

void DeltaGliderV::WarpMend (const WarpLack &l)
{
	if (l.control) host.SetControl (l.control, 1);
	else if (l.door >= 0) Command ((DoorId)l.door, true);
}

bool DeltaGliderV::WarpHold (bool on) { return HasWarpDrive () && host.SetControl ("wd_hold", on); }

bool DeltaGliderV::WarpRing ()
{
	using Order = DgvWarpDrive::Order;
	const bool unfold = host.Active () && host.Sys ().Control ("wd_unfold") != 0;
	if (warp.Now () == DgvWarpDrive::State::Deploying || warp.Now () == DgvWarpDrive::State::Folding) return WarpHold (true);
	return WarpOrder (unfold ? Order::Fold : Order::Unfold);
}

static const double WARP_FIELD_RADIUS = 9.0; // [m] of the flat space, the wall beyond it to 13.5: seen close about the ring

void DeltaGliderV::WarpStep (double simdt)
{
	if (!host.Active () || (warp.Out () && !sysRan)) return;    // (just loaded: nobody knows yet what has power)
	auto order = [&](const char *c) { return host.Sys ().Control (c) != 0; };
	const bool had = warp.Out ();
	const DgvWarpDrive::Trouble was = warp.Why ();
	oapiGetWarpState (GetHandle (), &trip);
	const DgvWarpDrive::Ship s = WarpShip ();
	if (had && s.aboard && s.air > DgvWarpDrive::AIR_TEARS) {      // (its hinges are made for space)
		const int i = WarpItem ();
		if (DetachChild (slot[bay->Items ()[i].at], RELEASE_SPEED)) { bay->Remove (i); Message ("Warp drive torn off by air pressure"); }
	}
	if (!HasWarpDrive ()) host.Sys ().Elec ().SetAccumulatorEnergy ("warp", 0);
	DgvWarpDrive::Orders o {order ("wd_unfold"), order ("wd_hold"), order ("wd_charge"), order ("wd_field"), order ("wd_go")};
	warp.Step (simdt, HasWarpDrive () ? s : DgvWarpDrive::Ship (), o);
	WarpTripStep (o, simdt);
	oapiSetWarpField (GetHandle (), warp.Field (), WARP_FIELD_RADIUS);
	host.SetDerived ("wd_unfold", o.unfold), host.SetDerived ("wd_hold", o.hold), host.SetDerived ("wd_charge", o.charge), host.SetDerived ("wd_field", o.field), host.SetDerived ("wd_go", o.go);
	host.SetDerived ("wd_feed", warp.Feeds ()), host.SetDerived ("wd_fault", warp.Why () != DgvWarpDrive::Trouble::None);
	if (warp.Why () != was && warp.Why () != DgvWarpDrive::Trouble::None) Message (std::string ("Warp drive: fault, ") + DgvWarpDrive::Name (warp.Why ()));
	else if (warp.Out () && !had) Message ("Warp drive unfolding: engines and docking port locked");
	if (warp.Out () != portShut && DockCount ()) portShut = warp.Out (), oapiSetAutoCapture (GetDockHandle (0), !portShut);
}

bool DeltaGliderV::CargoArmed (int key) const { return host.Active () && host.Sys().Control ("cargo_arm" + std::to_string (key)) != 0; }

bool DeltaGliderV::ArmCargo (int key, bool on)
{
	const std::string slot_ = "Slot " + std::to_string (key) + ": ";
	if (on) {
		const int i = bay->ByKey (key);
		if (i < 0) { Message (slot_ + "no payload"); return false; }
		const osys::PayloadType *t = bay->Type (bay->Items ()[i].type);
		if (!t->releasable) { Message (slot_ + t->name + " can't be released"); return false; }
		if (!Powered ("bay_power")) { Message (slot_ + "no bay power"); return false; }
	}
	return host.SetControl ("cargo_arm" + std::to_string (key), on ? 1 : 0);
}

bool DeltaGliderV::ReleaseCargo (int key)
{
	const std::string slot_ = "Slot " + std::to_string (key) + ": ";
	const int i = bay->ByKey (key);
	std::string why;
	if (host.CrewLocked ()) return false;
	if (i < 0) why = "no payload";
	else if (!CargoArmed (key)) why = "arm it first";
	else if (GroundContact ()) why = "released in flight only";
	else if (door[BAY].pos < 1) why = "open the bay doors first";
	if (!why.empty ()) { Message (slot_ + why); return false; }
	const osys::BayItem item = bay->Items ()[i];
	if (!DetachChild (slot[item.at], RELEASE_SPEED)) return false;
	bay->Remove (i);
	host.SetControl ("cargo_arm" + std::to_string (key), 0);
	Message (slot_ + bay->Type (item.type)->name + " released");
	return true;
}

// ---- the payload section

const osys::PayloadType *DeltaGliderV::CargoType (int key) const { const int i = bay->ByKey (key); return i < 0 ? nullptr : bay->Type (bay->Items ()[i].type); }

int DeltaGliderV::CargoSlot () const
{
	if (cargoSlot) return cargoSlot;
	for (int k = 1; k <= 4; k++) if (bay->ByKey (k) >= 0) return k;
	return 1;
}

bool DeltaGliderV::CargoValue (int key, const std::string &channel, double &v) const
{
	const int i = bay->ByKey (key);
	if (i < 0 || channel.empty ()) return false;
	const bool own = !channel.compare (0, 5, "ship:");
	const OBJHANDLE h = own ? GetHandle () : Payload (bay->Items ()[i].at);
	return h && oapiVesselChannel (h, channel.c_str () + (own ? 5 : 0), &v);
}

std::string DeltaGliderV::CargoText (const std::string &name)
{
	return !name.compare (0, 10, "ship:warp:") ? WarpText (name.substr (10)) : std::string ();
}

std::string DeltaGliderV::CargoLegend (int key, const osys::PayloadKey &k) const
{
	double v = 0;
	if (k.label.size () > 1) CargoValue (key, k.by, v);
	return k.label[(size_t)std::clamp (v, 0.0, (double)k.label.size () - 1)];
}

bool DeltaGliderV::CargoFunction (int key, int n)
{
	const osys::PayloadType *t = CargoType (key);
	if (host.CrewLocked () || !t || n < 1 || n > (int)t->keys.size ()) return false;
	const osys::PayloadKey &k = t->keys[n - 1];
	if (!k.action.compare (0, 5, "ship:")) return oapiVesselAction (GetHandle (), k.action.c_str () + 5);   // (the ship says why not)
	const std::string what = CargoLegend (key, k);
	const OBJHANDLE h = Payload (bay->Items ()[bay->ByKey (key)].at);
	if (h && oapiVesselAction (h, k.action.c_str ())) return true;
	Message ("Slot " + std::to_string (key) + ": " + t->name + ": " + what + " refused");
	return false;
}

std::string DeltaGliderV::BayLocked () const
{
	if (host.CrewLocked ()) return "the crew is incapacitated";
	if (!GroundContact () || GetGroundspeed () > 0.1) return "land and stop first";
	if (door[BAY].pos < 1) return Powered ("hydraulics") ? "open the bay doors first" : "open the bay doors first (hydraulic pump required)";
	return {};
}

bool DeltaGliderV::LoadBay (const osys::PayloadBay &next)
{
	const std::string why = BayLocked ();
	if (!why.empty ()) { Message ("Payload bay: " + why); return false; }
	if (Recording ()) RecordEvent ("PAYLOAD", next.SaveChange ().c_str ());
	ApplyLoad (next);
	return true;
}

void DeltaGliderV::ApplyLoad (const osys::PayloadBay &wanted)
{
	CheckBay ();
	osys::PayloadBay next = wanted;
	next.Follow (*bay);                                         // (a payload that stays aboard keeps what is left in it)
	auto module = [](const osys::PayloadBay &b) { for (auto &i : b.Items ()) if (b.Type (i.type)->atAirlock) return true; return false; };
	const bool hadModule = module (*bay);
	OBJHANDLE was[SECTIONS];
	for (int i = 0; i < SECTIONS; i++) was[i] = Payload (i);
	auto stays = [&](int at) { for (auto &i : next.Items ()) if (i.from == at) return i.at; return -1; };
	for (int i = 0; i < SECTIONS; i++) if (was[i] && stays (i) != i) {
		DetachChild (slot[i]);
		if (stays (i) < 0) oapiDeleteVessel (was[i]);
	}
	*bay = next;
	for (auto &i : next.Items ()) {
		if (i.from == i.at && was[i.at]) continue;
		OBJHANDLE h = i.from >= 0 && i.from < SECTIONS ? was[i.from] : nullptr;
		if (!h) { MakePayload (i); continue; }
		PlaceSlot (i);
		AttachChild (h, slot[i.at], oapiGetVesselInterface (h)->GetAttachmentHandle (true, 0));
	}
	if (module (*bay) && !hadModule && host.Active ()) host.Sys().Air ().SetGas ("module", 21000, 40, 80000);      // (it comes with fresh air)
	CheckBay ();
}

bool DeltaGliderV::SetDown (int i)
{
	if (i < 0 || i >= (int)bay->Items ().size ()) return false;
	const osys::BayItem item = bay->Items ()[i];
	const osys::PayloadType t = *bay->Type (item.type);
	std::string why = BayLocked ();
	OBJHANDLE h = Payload (item.at), planet = GetSurfaceRef ();
	if (why.empty () && !t.releasable) why = t.name + " can't be released";
	if (!why.empty () || !h || !planet) { Message ("Payload bay: " + why); return false; }

	const osys::PayloadBox b = osys::BodyBox (t);
	const double r = 0.5 * std::hypot (2 * b.half, b.u1 - b.u0);
	auto aboard = [&](OBJHANDLE o) { for (int k = 0; k < SECTIONS; k++) if (Payload (k) == o) return true; return false; };
	auto taken = [&](const VECTOR3 &at) {
		VECTOR3 g, p;
		for (DWORD k = 0; k < oapiGetVesselCount (); k++) {
			OBJHANDLE o = oapiGetVesselByIndex (k);
			if (o == GetHandle () || aboard (o)) continue;
			oapiGetGlobalPos (o, &g);
			Global2Local (g, p);
			if (std::hypot (p.x - at.x, p.z - at.z) < oapiGetSize (o) + r) return true;      // (seen from above)
		}
		return false;
	};
	VECTOR3 at = _V(0,0,0);
	for (double side : {-1.0, 1.0}) for (double z : SET_DOWN_Z) if (!at.x && !taken (_V(side * SET_DOWN_X, 0, z))) at = _V(side * SET_DOWN_X, 0, z);
	if (!at.x) { Message ("Payload bay: no free ground beside the ship"); return false; }

	if (Recording ()) {
		char event[64];
		std::snprintf (event, sizeof event, "%d %.3f %.3f", item.at, at.x, at.z);
		RecordEvent ("PAYLOAD_DOWN", event);
	}
	if (!PutDown (item.at, at)) return false;
	Message (t.name + " unloaded, " + (at.x < 0 ? "left" : "right"));
	return true;
}

bool DeltaGliderV::PutDown (int section, const VECTOR3 &at)
{
	OBJHANDLE h = Payload (section), planet = GetSurfaceRef ();
	if (!h || !planet) return false;
	VESSELSTATUS2 mine, vs;
	std::memset (&mine, 0, sizeof mine);
	std::memset (&vs, 0, sizeof vs);
	mine.version = vs.version = 2;
	GetStatusEx (&mine);
	double lng, lat, rad, hdg;
	GetEquPos (lng, lat, rad);
	oapiGetHeading (GetHandle (), &hdg);
	vs.rbody = planet;
	vs.base = mine.status == 1 ? mine.base : nullptr;
	vs.status = 1;
	vs.arot.x = 10;                                             // (upright on the ground, along its slope)
	vs.surf_hdg = hdg;
	vs.surf_lat = lat + (at.z * std::cos (hdg) - at.x * std::sin (hdg)) / rad;
	vs.surf_lng = lng + (at.z * std::sin (hdg) + at.x * std::cos (hdg)) / (rad * std::max (std::cos (lat), 1e-6));
	if (!DetachChild (slot[section])) return false;
	oapiGetVesselInterface (h)->DefSetStateEx (&vs);
	CheckBay ();                                                // (out of the bay's items)
	return true;
}

std::vector<DeltaGliderV::OnGround> DeltaGliderV::Nearby () const
{
	std::vector<OnGround> out;
	VECTOR3 me, p;
	GetGlobalPos (me);
	for (DWORD k = 0; k < oapiGetVesselCount (); k++) {
		OBJHANDLE h = oapiGetVesselByIndex (k);
		oapiGetGlobalPos (h, &p);
		const double d = length (p - me);
		if (d > REACH) continue;
		VESSEL *v = oapiGetVesselInterface (h);
		const char *cls = v->GetClassName ();
		if (!cls || std::strncmp (cls, "DGV_", 4)) continue;
		const osys::PayloadType *t = bay->Type (cls + 4);
		if (!t || !t->releasable || v->GetAttachmentStatus (v->GetAttachmentHandle (true, 0))) continue;
		if (!v->GroundContact () || v->GetGroundspeed () > 0.1) continue;
		out.push_back ({h, t->id, d});
	}
	std::sort (out.begin (), out.end (), [](const OnGround &a, const OnGround &b) { return a.dist < b.dist; });
	return out;
}

bool DeltaGliderV::TakeUp (OBJHANDLE h)
{
	const std::string why = BayLocked ();
	if (!why.empty ()) { Message ("Payload bay: " + why); return false; }
	for (auto &o : Nearby ()) if (o.h == h) {
		if (Recording ()) RecordEvent ("PAYLOAD_UP", oapiGetVesselInterface (h)->GetName ());
		return PutAboard (h, o.type);
	}
	return false;
}

bool DeltaGliderV::PutAboard (OBJHANDLE h, const std::string &type)
{
	CheckBay ();
	const int at = bay->Place (type);
	const std::string name = bay->Type (type) ? bay->Type (type)->name : type;
	if (at < 0) { Message ("Payload bay: no room for " + name); return false; }
	bay->Add (type, at);
	for (auto &i : bay->Items ()) if (i.at == at) PlaceSlot (i);
	const bool ok = AttachChild (h, slot[at], oapiGetVesselInterface (h)->GetAttachmentHandle (true, 0));
	CheckBay ();                                                // (not attached: out of the bay again)
	if (ok) Message (name + " on board");
	return ok;
}

double DeltaGliderV::EmptyMass () const
{
	return std::max (GetMass () - GetPropellantMass (ph_main) - GetPropellantMass (ph_rcs) - bay->Mass (), dgvhull::MASS_PARTS + 1.0);
}

double DeltaGliderV::TanksMax () const { return GetPropellantMaxMass (ph_main) + GetPropellantMaxMass (ph_rcs); }
double DeltaGliderV::MassWith (const osys::PayloadBay &load, double hydrogen) const { return EmptyMass () + TanksMax () * hydrogen + load.Mass (); }

// the empty ship's (its parts and the core), the hydrogen's (in the tanks) and the payloads' together
double DeltaGliderV::CentreZ (const osys::PayloadBay &load, double hydrogen) const
{
	using namespace dgvhull;
	return (MASS_PARTS * MASS_PARTS_Z + (EmptyMass () - MASS_PARTS) * MASS_CORE_Z + TanksMax () * hydrogen * MASS_TANKS_Z + load.MomentZ ()) / MassWith (load, hydrogen);
}

void DeltaGliderV::PayloadWindow ()
{
	if (!window) window.reset (new DgvPayloadWindow (*this));
	if (window->IsActive ()) window->Deactivate (); else oapiOpenDialog (window.get ());
}

bool DeltaGliderV::PayloadWindowOpen () const { return window && window->IsActive (); }

// ==============================================================
// The airlock: the chamber between the cabin and the bay

osys::Airlock::Air DeltaGliderV::AirlockAir () const
{
	const osys::Cabin &air = host.Sys ().Air ();
	return {air.Pressure ("cabin"), air.Pressure ("airlock"), host.Sys ().Control ("module") != 0 ? air.Pressure ("module") : GetAtmPressure ()};
}

bool DeltaGliderV::ToggleAirlock (osys::Airlock::Door d)
{
	if (!host.Active ()) return false;
	const char *id[2] = {"inner_valve", "outer_valve"};
	const bool on[2] = {host.Sys ().Control (id[0]) != 0, host.Sys ().Control (id[1]) != 0};
	if (!on[d] && !host.CrewLocked ()) {
		const std::string why = airlock.Refusal (d, on, AirlockAir ());
		if (!why.empty ()) { Message ("Airlock: " + why); return false; }
	}
	return host.Toggle (id[d]);
}

void DeltaGliderV::AirlockDoors (double simdt)
{
	if (!host.Active ()) return;
	const bool on[2] = {host.Sys ().Control ("inner_valve") != 0, host.Sys ().Control ("outer_valve") != 0}, module = host.Sys ().Control ("module") != 0;
	airlock.Step (airlockSeen ? simdt : 1e3, on, AirlockAir ());
	airlockSeen = true;
	SetAnimation (anim_lockIn, airlock.Pos (osys::Airlock::INNER));
	SetAnimation (anim_lockOut, airlock.Pos (osys::Airlock::OUTER));
	const bool in = airlock.Open (osys::Airlock::INNER), out = airlock.Open (osys::Airlock::OUTER);
	const struct { const char *id; bool on; } set[] = {{"lock_vent", on[1] && !module}, {"lock_mod", on[1] && module}, {"open_in", in},
		{"open_out", out && !module}, {"open_mod", out && module}, {"open_through", in && out && module}};
	for (auto &s : set) if ((host.Sys ().Control (s.id) != 0) != s.on) host.SetDerived (s.id, s.on ? 1 : 0);
}

// ==============================================================
// The airlock in the nose: the chamber behind the docking ring, the inner hatch behind the panel, the outer one the docking
// port's own. Its outer hatch opens only with the nosecone open and nothing docked

osys::Airlock::Air DeltaGliderV::NoseAir () const
{
	const osys::Cabin &air = host.Sys ().Air ();
	return {air.Pressure ("cabin"), air.Pressure ("nose"), GetAtmPressure ()};
}

bool DeltaGliderV::ToggleNose (osys::Airlock::Door d)
{
	if (!host.Active ()) return false;
	const char *id[2] = {"nose_in", "nose_out"};
	const bool on[2] = {host.Sys ().Control (id[0]) != 0, host.Sys ().Control (id[1]) != 0};
	if (!on[d] && !host.CrewLocked ()) {
		std::string why = nose.Refusal (d, on, NoseAir ());
		if (d == osys::Airlock::OUTER && Docked ()) why = "a ship is docked";
		else if (d == osys::Airlock::OUTER && door[NOSE].pos < 1) why = "open the nose cone first";
		if (!why.empty ()) { Message ("Nose airlock: " + why); return false; }
	}
	return host.Toggle (id[d]);
}

void DeltaGliderV::NoseHatches (double simdt)
{
	if (!host.Active ()) return;
	if (host.Sys ().Control ("nose_out") != 0 && (Docked () || door[NOSE].pos < 1)) host.SetDerived ("nose_out", 0);
	const bool on[2] = {host.Sys ().Control ("nose_in") != 0, host.Sys ().Control ("nose_out") != 0};
	nose.Step (noseSeen ? simdt : 1e3, on, NoseAir ());
	noseSeen = true;
	SetAnimation (anim_noseIn, nose.Pos (osys::Airlock::INNER));
	SetAnimation (anim_noseOut, nose.Pos (osys::Airlock::OUTER));
	const struct { const char *id; bool on; } set[] = {{"nose_vent", on[1]}, {"nose_in_open", nose.Open (osys::Airlock::INNER)}, {"nose_out_open", nose.Open (osys::Airlock::OUTER)}};
	for (auto &s : set) if ((host.Sys ().Control (s.id) != 0) != s.on) host.SetDerived (s.id, s.on ? 1 : 0);
}

// Two suits are aboard: with more people than that the others wait in the living module, behind the airlock's inner door
bool DeltaGliderV::ToggleCabinVent ()
{
	if (!host.Active ()) return false;
	if (host.Sys ().Control ("cab_vent") == 0 && !host.CrewLocked ()) {
		std::string why;
		if (airlock.Open (osys::Airlock::INNER) || host.Sys ().Control ("inner_valve") != 0) why = "close the airlock's inner door first";
		else if (1 + Passengers () > SUITS && host.Sys ().Control ("module") == 0) why = "two suits for " + std::to_string (1 + Passengers ()) + " people";
		if (!why.empty ()) { Message ("Cabin vent: " + why); return false; }
	}
	return host.Toggle ("cab_vent");
}

// suits on as the vent is opened, off when the cabin can be breathed in again
void DeltaGliderV::CabinSuits ()
{
	if (!host.Active ()) return;
	const osys::Cabin &air = host.Sys ().Air ();
	const bool vent = host.Sys ().Control ("cab_vent") != 0, on = host.Sys ().Control ("suited") != 0;
	const bool want = vent || (on && !(air.Pressure ("cabin") > 70e3 && air.PO2 ("cabin") > 19e3));
	if (want == on) return;
	host.SetDerived ("suited", want ? 1 : 0);
	Message (want ? "Cabin vent: suits on" : "Cabin pressure restored: suits off");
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
	if ((door[d].target > 0.5) != open && d != HOVER && !Powered ("hydraulics")) {
		static const char *const NAME[NDOOR] = {"Landing gear", "Nose cone", "Top hatch", "Retro doors", "Radiator", "Airbrake", "Bay doors", "Hover doors"};
		Message (std::string (NAME[d]) + (open ? " set to open" : " set to close") + ", waiting for hydraulic pump");
	}
	if (d == RADIATOR && !open && warp.Out ()) { Message ("Radiator: fold the warp drive first"); return false; }
	if (d == RADIATOR) { // the radiator is a systems switch: the animation follows it
		if (open && GetDynPressure () > RAD_MAX_DYNP && door[RADIATOR].pos < 1) {
			Message ("Radiator: dynamic pressure too high to deploy (above 5 kPa)");
			return false;
		}
		if (host.Active ()) return host.SetControl ("rad_switch", open ? 1 : 0);
	}
	if (d == GEAR && !open && GroundContact ()) {
		Message ("Landing gear: locked by weight on wheels");
		return false;
	}
	if (d == NOSE && !open && (nose.Open (osys::Airlock::OUTER) || (host.Active () && host.Sys ().Control ("nose_out") != 0))) {
		Message ("Nose cone: close the airlock's outer hatch first");
		return false;
	}
	if (d == BAY && !open && warp.Out ()) { Message ("Bay doors: fold the warp drive first"); return false; }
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

static const double BRAKE_FORCE = 150e3; // [N] the drag the airbrake's rams hold (all of it out up to 25 kPa)
void DeltaGliderV::MoveDoors (double simdt, bool hydraulics)
{
	if (warp.Out ()) door[RADIATOR].target = door[BAY].target = 1;      // (its ring stands between them)
	else if (host.Active ()) door[RADIATOR].target = host.Sys().Control ("rad_switch") != 0 ? 1 : 0;
	for (int i = 0; i < NDOOR; i++) {
		DgvDoor &d = door[i];
		// (the airbrake's rams hold BRAKE_FORCE: in faster air it opens less, and is pressed back)
		const double most = i == BRAKE ? BRAKE_FORCE / std::max (6 * GetDynPressure (), BRAKE_FORCE) : 1, to = std::min (d.target, most);
		if (d.pos == to || !hydraulics) continue;
		double step = d.speed * simdt;
		d.pos = to > d.pos ? std::min (to, d.pos + step) : std::max (to, d.pos - step);
		SetAnimation (d.anim, d.pos);
	}
	bool down = !(door[GEAR].pos < 1);
	if (down != gearDownPoints) SetTouchdown (down);
	if (host.Active ()) host.SetDerived ("rad_deployed", door[RADIATOR].pos >= 0.99 ? 1 : 0);
}

// a throttle opened with nothing behind it: said once, until it is closed again
void DeltaGliderV::WhyNoThrust ()
{
	const bool mains = std::max (GetThrusterLevel (th_main[0]), GetThrusterLevel (th_main[1])) > 0.05, hover = GetThrusterGroupLevel (THGROUP_HOVER) > 0.05;
	const bool ringed = warp.Out () && (mains || hover || GetThrusterGroupLevel (THGROUP_RETRO) > 0.05);
	if (!mains && !hover && !ringed) { idleThrottle = false; return; }
	if (idleThrottle || !host.Active () || host.CrewLocked ()) return;
	bool on = false, starting = false, thrust = false;
	for (const char *id : {"rx1", "rx2"}) {
		const auto s = host.Sys ().Elec ().ReactorState (id);
		starting = starting || s == osys::Electrical::RxState::Starting;
		if (s == osys::Electrical::RxState::On) on = true, thrust = thrust || ((int)host.Sys ().Control (std::string (id) + "_mode") & 1);
	}
	std::string why;
	if (ringed) why = "fold the warp drive first";
	else if (!on) why = starting ? "the reactors are still starting" : "the reactors are off";
	else if (!thrust) why = "the reactors are not in thrust mode";
	else if (mains && !Powered ("main_valves")) why = "the main engine valves are closed";
	else if (hover && !Powered ("aux_valves")) why = "the hover engine valves are closed";
	if (why.empty ()) return;
	idleThrottle = true;
	Message ("No thrust: " + why);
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
			const int mode = (int)host.Sys().Control (std::string (ids[i]) + "_mode");
			if (!stepped) { rx[i] = host.Sys().Elec().ReactorState (ids[i]) == osys::Electrical::RxState::On && (mode & 1) ? 1.0 : 0.0; continue; } // (not in focus: not stepped)
			double got = host.Sys().Elec().ThrustAvailable (ids[i]);
			bool on = host.Sys().Elec().ReactorState (ids[i]) == osys::Electrical::RxState::On;
			rx[i] = want > 1e-6 ? std::min (1.0, got / want) : (on && (mode & 1) ? 1.0 : 0.0); // (cold standby and power: no thrust)
		}
	}
	if (locked) rx[0] = rx[1] = 0, rcsV = false;
	if (warp.Out ()) rx[0] = rx[1] = 0;                       // (the warp drive's ring stands round the ship: only the RCS)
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
	const bool nav = Powered ("lights"), strobe = Powered ("lt_strobe");
	for (int i = 0; i < 5; i++) beacon[i].active = i < 3 ? nav : strobe;
}

// Hydrogen leaves the main tank for the emergency core cooling (the engine says how much; the tank dry, the valve
// shuts) and through the dump valve (DUMP_FLOW).
void DeltaGliderV::Hydrogen (double simdt, bool stepped)
{
	if (!host.Active () || !stepped) return;
	const auto &el = host.Sys().Elec ();
	double use = (el.CoolFlow ("rx1") + el.CoolFlow ("rx2")) * simdt;
	const bool dump = host.Sys().Control ("h2_dump") != 0 && Powered ("aux_valves");
	if (dump) use += DUMP_FLOW * simdt;
	if (use <= 0) return;
	const double have = GetPropellantMass (ph_main);
	SetPropellantMass (ph_main, std::max (0.0, have - use));
	if (have <= use) for (const char *c : {"rx1_cool", "rx2_cool", "h2_dump"}) if (host.Sys().Control (c) != 0) host.SetControl (c, 0);
}

// Manual reactor control needs a pilot's eye: above WARP_MANUAL times it goes back to automatic.
void DeltaGliderV::WarpGuard ()
{
	if (!host.Active () || oapiGetTimeAcceleration () <= WARP_MANUAL || Playback ()) return;
	bool any = false;
	for (const char *c : {"rx1_manual", "rx2_manual", "rx1_mstart", "rx2_mstart"})
		if (host.Sys().Control (c) != 0) any |= host.SetControl (c, 0);
	if (any) Message ("Reactor control: automatic (time warp above 100\xC3\x97)");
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

DgvComfort &DeltaGliderV::Comfort () { return cockpit->Comfort (); }
DgvSafety &DeltaGliderV::Safety () { return cockpit->Safety (); }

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

// Ice on the inside of the windscreen: the cabin's moisture freezes on it when its inner pane is below freezing. It is the
// innermost of several panes: near the cabin's temperature, so a heated cabin keeps it clear, with the hull at 170 K after hours
// far out too, and a cold one ices it, with a caution as it begins. WINDSHIELD HEAT warms it by 45 K
void DeltaGliderV::Frost (double dt)
{
	if (!host.Active () || dt <= 0) return;
	const auto &sys = host.Sys ();
	const double cab = sys.Therm ().Temp ("cabin"), hull = sys.Therm ().Temp ("hull_up");
	const double blown = Blows () ? 0.5 * (pod.vent[0] + pod.vent[1]) : 0;   // (the overhead outlets' air sweeps the panes)
	const double to = hull + (0.90 + 0.05 * blown) * (cab - hull) + (Powered ("windshield") ? 45 : 0);
	pane = pane < 0 ? to : to + (pane - to) * std::exp (-dt / 60);
	const double moist = std::clamp (sys.Air ().Pressure ("cabin") / 101325.0, 0.0, 1.0);
	double rate = 0;                                          // [1/s]
	if (pane < 271) rate = moist * std::min (1.0, (271 - pane) / 25) / 240;
	else if (pane > 273.15) rate = -std::min (1.0, (pane - 273.15) / 10) / 60 * (1 + 0.8 * blown);
	if (moist < 0.05) rate -= 1.0 / 300;                      // (no air: it sublimes)
	frost = std::clamp (frost + rate * dt, 0.0, 1.0);
	const double ice = frost > (sys.Control ("ws_ice") != 0 ? 0.01 : 0.03) ? 1 : 0;
	if (sys.Control ("ws_ice") != ice) host.SetDerived ("ws_ice", ice);
}

// The skin's temperatures are the core's (HEATPOINT, Config/Damage/DeltaGliderV.cfg): what the crew reads is what burns
// through. The doors that open behind the heat shield, and the alerts: near what a point stands, or burnt through already
void DeltaGliderV::SkinTemps ()
{
	OpenHeatPoint ("docking port", door[NOSE].pos > 0.02);
	OpenHeatPoint ("gear wells", door[GEAR].pos > 0.02);
	OpenHeatPoint ("payload bay", door[BAY].pos > 0.02);
	const DWORD n = GetHeatPointCount ();
	skin.resize (n);
	double worst = 0, belly = 0;
	bool burnt = false;
	for (DWORD i = 0; i < n; i++) {
		HEATPOINTINFO &h = skin[i];
		GetHeatPoint (i, &h);
		if (h.flags & HEATPOINT_LOST) continue;
		if (h.flags & HEATPOINT_BURNT) { burnt = true; continue; }
		worst = std::max (worst, h.temp / h.maxtemp);
		if (!(h.flags & HEATPOINT_COVERED)) belly = std::max (belly, h.temp);
	}
	skinWorst = worst, skinHottest = belly;
	if (!host.Active ()) return;
	auto &sys = host.Sys ();
	auto set = [&](const char *id, bool on) { if ((sys.Control (id) != 0) != on) host.SetDerived (id, on ? 1 : 0); };
	const bool over = burnt || worst > (sys.Control ("hull_over") != 0 ? 0.90 : 0.93);
	set ("hull_over", over);
	set ("hull_hot", !over && worst > (sys.Control ("hull_hot") != 0 ? 0.78 : 0.82));
}

// What the cabin sounds like follows the systems: the air handling is the cabin pump's and the scrubber's fans, running up and
// down with their power, thinner as the air is; the crew's call-outs have a switch; the count rate of the reactors, if wanted
void DeltaGliderV::CabinSound (double dt)
{
	if (!host.Active ()) return;
	const double run = 0.6 * Powered ("cab_pump") + 0.4 * Powered ("scrubber");
	fans = dt > 0 ? run + (fans - run) * std::exp (-dt / (run > fans ? 1.2 : 2.5)) : fans;
	if (std::fabs (fans - run) < 1e-3) fans = run;
	const double air = std::clamp (host.Sys ().Air ().Pressure ("cabin") / 101325.0, 0.0, 1.2);
	const double tune[3] = {std::pow (fans, 1.5) * air, 0.5 + 0.5 * fans, host.Sys ().Control ("callouts") != 0 ? 1.0 : 0.0};
	const char *key[3] = {"cabin_level", "cabin_pitch", "callouts"};
	for (int i = 0; i < 3; i++) if (std::fabs (tune[i] - tuned[i]) > 1e-3) { oapiAudioTune (GetHandle (), key[i], tune[i]); tuned[i] = tune[i]; }

	// the counts, by the logarithm of the stronger neutron flux: one now and then with both reactors off, 20 a second at full power
	if (host.Sys ().Control ("rx_count") == 0 || !Powered ("avionics") || oapiGetFocusObject () != GetHandle () || !oapiCameraInternal () || dt <= 0 || dt > 0.2) { countIn = -1; return; }
	const auto &el = host.Sys ().Elec ();
	const double flux = std::max (el.NeutronPower ("rx1"), el.NeutronPower ("rx2"));
	const double rate = 0.4 * std::pow (50.0, std::clamp (1 + std::log10 (std::max (flux, 1e-9)) / 9, 0.0, 1.0));
	auto wait = [&]() { countRng = countRng * 1664525u + 1013904223u; return -std::log ((countRng / 4294967296.0) * 0.999 + 0.001) / rate; };
	if (countIn < 0) countIn = wait ();
	if ((countIn -= dt) > 0) return;
	oapiAudioPlayOn (AUDIO_BUS_COCKPIT, "Sound/Generated/count_click.flac", 0.02 * AUDIO_LEVEL_PA / 0.1, false); // (0.02 Pa; the file's level -20 dBFS)
	countIn = wait ();
}

void DeltaGliderV::clbkPreStep (double simt, double simdt, double mjd)
{
	// (near c the ship's clock runs slow: her systems, stores and crew live by it)
	RELSTATE rel;
	if (oapiGetRelState (GetHandle (), &rel) && (rel.flags & RELSTATE_RELATIVISTIC) && rel.clockRate > 0 && rel.clockRate < 1) simdt *= rel.clockRate;

	// thrust demand per reactor from what the throttles ask (in units of one main engine's full flow)
	double hoverAll = hoverMax[0] + hoverMax[1] + hoverMax[2];
	const char *ids[2] = {"rx1", "rx2"};
	for (int i = 0; i < 2; i++) {
		demand[i] = sysenv::ThrustDemand (GetThrusterLevel (th_main[i]), mainMax, GetThrusterGroupLevel (THGROUP_HOVER), hoverAll,
			GetThrusterGroupLevel (THGROUP_RETRO), 2 * retroMax, 0.5);
		if (warp.Out ()) demand[i] = 0;
		host.SetThrustDemand (ids[i], demand[i]);
	}
	FeedFromBay (simdt);
	CheckBay ();
	WarpGuard ();
	// (the systems of a ship out of focus stand still; one loaded with its ring out needs to know once what has power)
	const bool first = warp.Out () && !sysRan;
	bool stepped = host.PreStep (simt, simdt, dryMass, first || oapiGetFocusObject () == GetHandle ());
	sysRan = sysRan || stepped;
	Hydrogen (simdt, stepped);
	WarpStep (simdt);
	// the hover doors open when the hover engines are asked for thrust and shut a while after
	if (GetThrusterGroupLevel (THGROUP_HOVER) > 0) hoverIdle = 0; else hoverIdle += simdt;
	if (!host.CrewLocked ()) door[HOVER].target = hoverIdle < HOVER_DOOR_SHUT ? 1 : 0;
	MoveDoors (simdt, Powered ("hydraulics"));
	Struts (simdt);
	Wheels (simdt);
	AirlockDoors (simdt);
	NoseHatches (simdt);
	CabinSuits ();
	FlightControl (simdt, Powered ("hydraulics"));
	HoverControl (simdt);
	PlumeLook ();
	ApplySystems (simdt, stepped);
	WhyNoThrust ();
	Gimbals (simdt, Powered ("hydraulics"));
	if (visual) {                                             // the gimbal panel: always there, it shows itself on the HUD
		if (!gimbalPanel) gimbalPanel.reset (new DgvGimbalPanel (*this));
		if (!gimbalPanel->IsActive ()) oapiOpenDialog (gimbalPanel.get ());
		if (!hint) hint.reset (new DgvHint (*this, *cockpit));
		if (!hint->IsActive ()) oapiOpenDialog (hint.get ());
	}
	if (metFrom < 0 && !GroundContact () && GetAltitude (ALTMODE_GROUND) > 10) metFrom = mjd;
	const bool park = host.Active () && host.Sys ().Control ("park_brk") != 0; // (mechanical: it holds without power)
	if (park || parked) SetWheelbrakeLevel (park ? 1 : 0);
	parked = park;
	SkinTemps ();
	Lights (simdt);
	CabinSound (simdt);
	Frost (simdt);
	cockpit->Step (oapiGetSysStep ());
	CameraMfd::Step (this);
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

int DeltaGliderV::clbkConsumeDirectKey (char *kstate)
{
	cockpit->Keys (kstate);
	return 0;
}

int DeltaGliderV::clbkConsumeBufferedKey (DWORD key, bool down, char *kstate)
{
	if (cockpit->Free () && oapiCameraInternal () && !KEYMOD_CONTROL (kstate) && !KEYMOD_ALT (kstate))
		for (DWORD k : {OAPI_KEY_W, OAPI_KEY_A, OAPI_KEY_S, OAPI_KEY_D, OAPI_KEY_Q, OAPI_KEY_E}) if (key == k) return 1;   // (they move the pilot)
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
	if (!alt && key == OAPI_KEY_B) { if (!Command (BRAKE, !ctrl) && host.CrewLocked ()) Message (host.LockMessage ()); return 1; }   // (B: out, Ctrl+B: in)
	if (alt && !ctrl && key == OAPI_KEY_R) return toggle (RCOVER);
	const char *lamp = key == OAPI_KEY_L ? (ctrl && alt ? "lt_flood" : ctrl ? "lt_land" : alt ? "lt_dock" : nullptr)
		: key == OAPI_KEY_K && alt && !ctrl ? "lt_cabin" : nullptr;
	if (lamp) { if (!host.Toggle (lamp) && host.CrewLocked ()) Message (host.LockMessage ()); return 1; }
	if (alt && !ctrl && key == OAPI_KEY_B) return toggle (BAY);
	if (alt && !ctrl && key == OAPI_KEY_G) { if (gimbalPanel) gimbalPanel->Toggle (); return 1; }
	if (alt && !ctrl && key == OAPI_KEY_W && oapiCameraInternal () && cockpit->Shown ()) { cockpit->GetUp (); return 1; }
	if (alt && !ctrl && key == OAPI_KEY_P) { PayloadWindow (); return 1; }
	if (alt && !ctrl && key == OAPI_KEY_Q) { if (!host.QuickStart () && host.CrewLocked ()) Message (host.LockMessage ()); return 1; }
	return 0;
}

double DeltaGliderV::HoverThrust () const
{
	double now = 0, full = 0;
	for (int i = 0; i < 3; i++) now += GetThrusterLevel (th_hover[i]) * GetThrusterMax0 (th_hover[i]), full += hoverMax[i];
	return full > 0 ? now / full : 0;
}

double DeltaGliderV::Supplies () const
{
	auto kg = [&](const char *id) { double x = 0; host.Channel (std::string ("sys:store:") + id, x); return x; };
	return bay->SupplyDays (1 + Passengers (), kg ("food"), kg ("o2"));
}

void DeltaGliderV::GimbalWindow () { if (gimbalPanel) gimbalPanel->Toggle (); }
bool DeltaGliderV::GimbalWindowOpen () const { return gimbalPanel && gimbalPanel->Open (); }

bool DeltaGliderV::MasterShutdown ()
{
	if (host.CrewLocked ()) { Message (host.LockMessage ()); return false; }
	if (!GroundContact () && !DockingStatus (0)) { Message ("Master shutdown: only when landed or docked"); return false; }
	return host.ColdDark ();
}

bool DeltaGliderV::clbkPlaybackEvent (double simt, double event_t, const char *event_type, const char *event)
{
	if (host.PlaybackEvent (event_t, event_type, event)) return true;
	for (int i = 0; i < NDOOR; i++)
		if (!std::strcmp (event_type, DOOR_EVENT[i])) { door[i].target = !std::strcmp (event, "OPEN") ? 1 : 0; return true; }
	if (!std::strcmp (event_type, "PAYLOAD")) {
		osys::PayloadBay next = *bay;
		std::string err;
		if (next.LoadChange (event, err)) ApplyLoad (next);
		else oapiWriteLogV ("DeltaGliderV: recorded payload: %s", err.c_str ());
		return true;
	}
	if (!std::strcmp (event_type, "PAYLOAD_DOWN")) {
		int section;
		VECTOR3 at = _V(0,0,0);
		if (std::sscanf (event, "%d%lf%lf", &section, &at.x, &at.z) == 3 && section >= 0 && section < SECTIONS) PutDown (section, at);
		return true;
	}
	if (!std::strcmp (event_type, "PAYLOAD_UP")) {
		OBJHANDLE h = oapiGetVesselByName ((char*)event);
		const char *cls = h ? oapiGetVesselInterface (h)->GetClassName () : nullptr;
		if (cls && !std::strncmp (cls, "DGV_", 4)) PutAboard (h, cls + 4);
		return true;
	}
	if (!std::strcmp (event_type, "CREW")) { if (host.Active ()) host.Sys ().Air ().SetCrewCount (std::clamp (std::atoi (event), 1, 1 + MAX_PASSENGERS)); return true; }
	return false;
}

// ==============================================================
// Channels and actions (Lua v:get_channel / v:set_channel / v:do_action)

// ==============================================================
// Flight control (fly-by-wire). The centre of mass lies behind the subsonic aerodynamic centre, so the airframe
// alone is unstable in pitch below Mach 1; the flight computer holds an angle of attack instead. Hands off it is
// the angle whose lift carries the weight (the path stays straight), at most 5 degrees (12 below Mach 0.6: a full ship
// at take-off speed); the trim adds up to 40 degrees or takes 10 off, the stick up to 25 either way (with the gear
// down 8, to at most 16 degrees, rising at 5 degrees a second, between 0.3 and 1.6 g: take-off and landing); within +9 g and -3 g (hands off +4 g), and at an angle the elevons can
// balance with a tenth of their travel to spare. In pitch it asks for the acceleration of a damped spring towards
// that angle (following the path as it curves) and sets the elevons to give it on top of the airframe's own moment
// (AeroModel); in yaw the same with the rudders, towards no slip or the pedals' (up to 10 degrees). The springs are
// softer in long time steps (time acceleration), which would overshoot. The roll stick takes up to a third of the
// elevons' travel. Above Mach 3 the RCS adds what the surfaces lack (the fins in the lee), in the
// stick's place, and the stick asks for a gentle rate of roll about the path: hypersonic the airframe is unstable in
// yaw, and lost past a few degrees of slip. On the wheels
// the stick asks for a rate of the nose and the pedals for a turn. With next to no air stick and pedals
// move the surfaces directly. Slow (below about 5 kPa) it asks for
// a rate of roll (about the path) and at most ALPHA_SLOW, the pitch served first, and what the elevons cannot give comes from the main engines' gimbals (Steer) and the RCS. In thick air below Mach 2.5 the stick leaves the RCS alone, unless the hover engines run. Without hydraulics they trail (neutral) and nothing
// holds the ship. The surfaces move at most 2 travels a second.
void DeltaGliderV::FlightControl (double simdt, bool hydraulics)
{
	using namespace dgvhull;
	const double m = GetMass ();
	aeroCentre = _V(0, 0, CentreZ (*bay, (GetPropellantMass (ph_main) + GetPropellantMass (ph_rcs)) / TanksMax ()));

	const double e = GetControlSurfaceLevel (AIRCTRL_ELEVATOR), t = GetControlSurfaceLevel (AIRCTRL_ELEVATORTRIM);
	const double a = GetControlSurfaceLevel (AIRCTRL_AILERON), r = GetControlSurfaceLevel (AIRCTRL_RUDDER);
	const double q = GetDynPressure (), M = GetMachNumber (), V = GetAirspeed ();
	double sym, dif = -a * AILERON_SHARE, rud = -r;         // (bank right: the right elevon's trailing edge up;
	                                                        //  yaw right: a force to the left at the fins)
	const bool wheels = GroundContact () && gearDownPoints;
	VECTOR3 push = _V(0, 0, 0);                             // [Nm] what the surfaces lack: the engines' and the jets'
	double most = VECTOR_MAX, buffet = 0;                   // (buffet: at the limit, oapiSetVesselLimitBuffet)
	surf.fbw = hydraulics && q > Q_FLY && !GroundContact () && !levRan; // (LEVEL holds the ship by the jets: the surfaces neutral)
	// the jets rest where the surfaces fly the ship: the stick's share only (a script's levels and the autopilots stay)
	bool navmode = false;
	for (int i = NAVMODE_KILLROT; i <= NAVMODE_ANTINORMAL; i++) navmode |= GetNavmodeState (i);
	if (navmode && surf.fbw && M > 2.5 && q > 400) {        // (against a fast flow an attitude program only burns propellant: off)
		for (int i = NAVMODE_KILLROT; i <= NAVMODE_ANTINORMAL; i++) if (GetNavmodeState (i)) DeactivateNavmode (i);
		navmode = false;
	}
	const bool quiet = GetAttitudeMode () == RCS_NONE;      // (the jets switched off: the surfaces alone, and the stick within what they hold)
	if (hydraulics && GetADCtrlMode () == 7 && GetAttitudeMode () == RCS_ROT && !navmode
		&& GetThrusterGroupLevel (THGROUP_HOVER) == 0 && (GroundContact () ? GetAtmDensity () > 0.2 : q > (M < 2.5 ? 600 : 80)))
		for (int i = 0; i < nrcs; i++) SetThrusterLevel_SingleStep (th_rcs[i], 0);

	if (hydraulics && wheels && q > 50) {
		// on the wheels: the nose turns about the main wheels at the stick's rate. The weight ahead of them and their
		// rolling friction below hold it down, less as the wing takes the weight; the elevons make up the rest (all
		// they have until the speed is there). Let go, the nose comes down gently.
		const double aoa = GetAOA (), span = 1 - fabs (dif), pitch = GetPitch ();
		VECTOR3 w, W, I, F, Mo; GetAngularVel (w); GetWeightVector (W); GetPMI (I);
		AeroIn in = {aoa, 0.0, M, aeroCentre, 0, 0, 0, surf.live};
		const double perA = q * AERO_S * AERO_C / (m * I.x), k = std::min (4.0, 0.35 / std::max (simdt, 1e-3));
		const double arm = -tdvtx_geardown[1].pos.z - tdvtx_geardown[1].mu_lng * tdvtx_geardown[1].pos.y;
		auto turn = [&](double d) {                          // the pitch acceleration, both elevons at d [rad/s2]
			in.dR = in.dL = d; AeroModel (in, F, Mo);
			return Mo.x * perA - std::max (0.0, -W.y - F.y * q * AERO_S) * arm / (m * I.x);
		};
		const bool up = pitch > 1.5 * RAD;                   // (the nose wheel off the ground)
		if (e > 0 || up) {
			double rate = e > 0 ? e * ROTATE_RATE * RAD : e < 0 ? e * ROTATE_RATE * RAD : -1.5 * RAD;
			rate = std::min (rate, 1.5 * (ROTATE_MAX * RAD - pitch));
			const double want = k * (rate - w.x) + 1.5 * alphaErr;
			double lo = -span, hi = span;
			if (turn (lo) <= want) { sym = lo; if (e > 0) push.x = 0.4 * SmoothStep (2500, 4500, q) * (want - turn (lo)) * m * I.x; } // (the engines help once the wing carries)
			else if (turn (hi) >= want) sym = hi;
			else {
				for (int i = 0; i < 12; i++) (turn (0.5 * (lo + hi)) > want ? lo : hi) = 0.5 * (lo + hi);
				sym = 0.5 * (lo + hi);
				alphaErr = std::clamp (alphaErr + (rate - w.x) * simdt, -0.1, 0.1);
			}
		} else {
			sym = -std::clamp (e + 0.5 * t, -1.0, 1.0);
			alphaErr = 0;
		}
		// the rudders turn it with the nose wheel (at most 0.2 g sideways) and damp the swing
		VECTOR3 F1, M1;
		in.dR = in.dL = sym; in.beta = GetSlipAngle (); in.dr = 0; AeroModel (in, F, Mo);
		in.dr = 1; AeroModel (in, F1, M1);
		const double perB = q * AERO_S * AERO_C / (m * I.y), yaw1 = (M1.y - Mo.y) * perB;
		const double wantYaw = std::min (2.0, 0.35 / std::max (simdt, 1e-3)) * (-r * std::min (6 * RAD, 2.0 / std::max (V, 1.0)) - w.y) - Mo.y * perB;
		rud = fabs (yaw1) > 1e-6 ? std::clamp (wantYaw / yaw1, -1.0, 1.0) : -r;
		elevonMean = sym;
		alphaRef = surf.alphaCmd = aoa;
	} else if (!surf.fbw) {
		sym = -std::clamp (e + 0.5 * t, -1.0, 1.0);         // direct: stick back, trailing edges up
		alphaErr = elevonMean = 0;
		surf.alphaCmd = alphaRef = GetAOA ();
		// next to no air: the engines, while they burn, turn the ship at the rate the pilot's stick asks for, and stop
		// the turn when it is let go (only one they began: the jets' turns, the autopilots and scripts are left alone)
		if (!GroundContact () && !levRan && !navmode && q <= Q_FLY && simdt > 0) {
			auto stick = [&](THGROUP_TYPE plus, THGROUP_TYPE minus) { return std::clamp (GetManualControlLevel (plus, MANCTRL_ROTMODE) - GetManualControlLevel (minus, MANCTRL_ROTMODE), -1.0, 1.0); };
			const double s[3] = {stick (THGROUP_ATT_PITCHUP, THGROUP_ATT_PITCHDOWN), stick (THGROUP_ATT_YAWLEFT, THGROUP_ATT_YAWRIGHT), stick (THGROUP_ATT_BANKRIGHT, THGROUP_ATT_BANKLEFT)};
			const double top[3] = {10 * RAD, 10 * RAD, 20 * RAD}, k = std::min (1.5, 0.35 / simdt);
			VECTOR3 w, I; GetAngularVel (w); GetPMI (I);
			for (int i = 0; i < 3; i++) {
				if (s[i]) steering[i] = true;
				else if (fabs (w.data[i]) < 0.05 * RAD) steering[i] = false;
				const double to = s[i] * top[i];
				if (!steering[i] || (s[i] && w.data[i] * s[i] > fabs (to))) continue;   // (faster already, by the jets: left)
				push.data[i] = k * (to - w.data[i]) * m * I.data[i];
			}
			most = VECTOR_SPACE;
			if (GetThrusterGroupLevel (THGROUP_MAIN) < 0.05 || !Vectoring ()) steering[0] = steering[1] = steering[2] = false;
		} else steering[0] = steering[1] = steering[2] = false;
	} else {
		if (!wasFbw) alphaErr = 0, alphaRef = GetAOA ();
		const double aoa = GetAOA (), down = door[GEAR].pos;
		AeroIn in = {aoa, 0.0, M, aeroCentre, 0, 0, 0, surf.live};
		VECTOR3 F, Mo;
		VECTOR3 w, W, I; GetAngularVel (w); GetWeightVector (W); GetPMI (I);
		// (Orbiter's rotational drag, SetRotDrag, resists every turn, fast and low several times harder than the springs'
		// own damping: given back. In long steps only what the turn along the path meets)
		auto drag = [&](double coeff, double inertia) { return std::min (0.5 * GetAtmDensity () * (V + 30) * (V + 30) * CROSS_SECTIONS.y * coeff / (m * inertia), 1 / std::max (simdt, 1e-3)); };

		// roll: fast, the stick moves the elevons (half as far with the gear down) and a rate damper steadies the ship.
		// Slow, where they have little air, it asks for a rate, and they may take more of their travel for it
		dif *= 1 - 0.5 * down * (1 - SmoothStep (0.8, 1.0, M));
		dif = std::clamp (dif + 0.15 * std::min (1.0, 1e4 / q) * std::min (1.0, 0.1 / std::max (simdt, 1e-3)) * w.z, -AILERON_SHARE, AILERON_SHARE);
		// And so it does above Mach 4, gently
		const double slow = (1 - SmoothStep (5e3, 1.2e4, q)) * (1 - SmoothStep (1.2, 2.0, M)), high = SmoothStep (2.5, 4.0, M);
		double rollPer = 0;                                    // [rad/s2] of roll per unit of the elevons' difference
		if (slow > 0 || high > 0) {
			const double d0 = 0.5 * (surf.elevon[0] + surf.elevon[1]), perR = q * AERO_S * AERO_C / (m * I.z);
			in.beta = GetSlipAngle (); in.dr = surf.rudder; in.dR = in.dL = d0;
			AeroModel (in, F, Mo);
			const double roll0 = Mo.z * perR;
			in.dR = d0 + 0.5; in.dL = d0 - 0.5;
			AeroModel (in, F, Mo);
			const double per = 2 * (Mo.z * perR - roll0), to = a * (high > 0 ? (quiet ? (1 - 0.8 * SmoothStep (10 * RAD, 18 * RAD, aoa)) * (1 - 0.8 * SmoothStep (0.5 * RAD, 2 * RAD, fabs (in.beta))) : 1) * std::min (ROLL_FAST, 4.0 / std::max (tan (std::clamp (fabs (aoa), 0.0, 80 * RAD)), 0.1)) : std::min (ROLL_SLOW + (ROLL_GEAR - ROLL_SLOW) * down, 12.0 / std::max (tan (std::clamp (fabs (aoa), 0.0, 80 * RAD)), 0.1)) * (1 - 0.8 * SmoothStep (8 * RAD, 20 * RAD, fabs (in.beta)))) * RAD;
			const double want = std::min (high > 0 ? 1.5 : 4.0, 0.35 / std::max (simdt, 1e-3)) * (to - w.z) + drag (ROT_DRAG.z, I.z) * to - roll0;
			const double lim = high > 0 ? AILERON_SHARE : AILERON_SLOW, d = fabs (per) > 1e-6 ? std::clamp (want / per, -lim, lim) : 0;
			dif += std::max (slow, high) * (d - dif);
			push.z = std::max (slow, high) * (want - d * per) * m * I.z;
			rollPer = per;
			in.beta = in.dr = 0;
		}
		const double span = 1 - (slow > 0 ? std::min (fabs (dif), 0.15) : fabs (dif)); // (the pitch's share of the travel: slow, it comes first)
		auto moment = [&](double alpha, double d) {          // pitching moment, both elevons at d
			in.alpha = alpha; in.dR = in.dL = d;
			AeroModel (in, F, Mo);
			return Mo.x;
		};
		auto angleFor = [&](double force) {                  // the angle of attack for a normal force [N] (with the elevons'), within 40 degrees
			const double cn = force / (q * AERO_S), sgn = cn < 0 ? -1 : 1;
			double lo = 0, hi = 40 * RAD;
			moment (sgn * hi, elevonMean);
			if (sgn * F.y < sgn * cn) return sgn * hi;
			for (int k = 0; k < 12; k++) { const double mid = 0.5 * (lo + hi); moment (sgn * mid, elevonMean); (sgn * F.y < sgn * cn ? lo : hi) = mid; }
			return sgn * 0.5 * (lo + hi);
		};
		const double clear = SmoothStep (4, 25, GetAltitude (ALTMODE_GROUND)); // (near the ground, gear down: the tail and a gentle hand)
		const double gear = down * (1 - SmoothStep (0.8, 1.0, M)), range = (25 - (17 - 6 * clear) * gear) * RAD;  // (take-off and landing)
		const double least = angleFor ((3.3 * gear - 3.0) * m * G), most = angleFor ((LIFT_MAX - (LIFT_MAX - 1.6) * gear) * m * G);
		const double held = std::min (most, angleFor ((4.0 - 2.4 * gear) * m * G)); // (hands off, by the trim)
		const double level = std::clamp (angleFor (std::max (0.0, -(W.y * cos (aoa) + W.z * sin (aoa)))), 0.0, (12 - 7 * SmoothStep (0.6, 0.9, M)) * RAD);
		double cmd = level + (t > 0 ? 40 * t : 10 * t) * RAD;
		if (cmd > held && held < 40 * RAD) cmd = held;
		if (cmd < least) cmd = least;
		const double rest = cmd;                               // (hands off)
		const double asked = std::min (cmd + std::max (0.0, e) * range, most < 40 * RAD ? most : 60 * RAD); // (within the load limit alone)
		if (e > 0) cmd += e * std::max (0.0, std::min ({range, (most < 40 * RAD ? most : 60 * RAD) - cmd, (60 - (44 - 6 * clear) * gear) * RAD - cmd}));
		else cmd += e * std::max (0.0, std::min (range, cmd - least));
		if (slow > 0) cmd = std::min (cmd, std::max (level, ALPHA_SLOW * RAD) * slow + cmd * (1 - slow));
		if (quiet && M > 2.5 && cmd > rest) {                  // (fast, past some angle only the jets bring the nose down again)
			double top = rest;
			while (top < cmd + 2 * RAD && moment (top, 0.8) <= 0) top += 1 * RAD;
			cmd = std::min (cmd, std::max (rest, top - 2 * RAD));
		}
		auto balanced = [&](double alpha) { return moment (alpha, -0.9) >= 0 && moment (alpha, 0.9) <= 0; };
		// (below the speed of sound there are some past the stall too, near 35 degrees: nearly empty they would be the nearer
		// ones to a full stick. Not there: the next one down)
		bool found = balanced (cmd);
		if (!found && M < 1.2)
			for (double x = cmd - 1 * RAD; !found && x >= 0; x -= 1 * RAD) if (balanced (x)) cmd = x, found = true;
		if (!found)
			for (int k = 1; k <= 45; k++) {                  // the nearest angle that is (none: as asked)
				if (balanced (cmd - k * RAD)) { cmd -= k * RAD; break; }
				if (balanced (cmd + k * RAD)) { cmd += k * RAD; break; }
			}
		if (M > 2.5) {
			// (fast, below some angle the elevons cannot raise the nose again until far below: not near it)
			double low = 12;
			while (low > -30 && moment (low * RAD, -0.7) >= 0) low -= 1;
			if (low < 12) cmd = std::max (cmd, (low + 3) * SmoothStep (2.5, 4.0, M) * RAD + std::min (0.0, cmd) * (1 - SmoothStep (2.5, 4.0, M)));
		}
		const double limited = cmd;
		if (gear > 0) {                                     // (gently, from the angle it left the ground at)
			const double d = (5 + 10 * clear + 45 * (1 - gear)) * RAD * simdt;
			cmd = alphaRef + std::clamp (cmd - alphaRef, -3 * d, d);
		}
		surf.alphaCmd = alphaRef = cmd;
		// slow, at the most it gives, the stick asking for more: a faint shake says so (not in the flare, nor on the hover engines)
		if (e > 0 && GetThrusterGroupLevel (THGROUP_HOVER) == 0)
			buffet = LIMIT_BUFFET * slow * SmoothStep (300, 600, q) * (1 - gear * (1 - clear)) * SmoothStep (0.5 * RAD, 3 * RAD, std::min (asked - limited, e * range))
				* SmoothStep (5 * RAD, 10 * RAD, limited) * SmoothStep (limited - 3 * RAD, limited - 0.5 * RAD, aoa); // (nearly empty the limit is 13 degrees)

		// the pitch acceleration wanted: the turn of the path taken off the pitch rate
		const double perA = q * AERO_S * AERO_C / (m * I.x);  // [rad/s2] per unit of moment
		moment (aoa, 0.5 * (surf.elevon[0] + surf.elevon[1])); // (as the elevons stand)
		const double path = ((F.y * q * AERO_S + W.y) * cos (aoa) + (F.z * q * AERO_S + W.z) * sin (aoa)) / (m * std::max (V, 50.0));
		const double wn = std::min (3 + 2.5 * SmoothStep (2000, 10000, q), 0.35 / std::max (simdt, 1e-3)); // (quick where the elevons have the air for it)
		const double rot = drag (ROT_DRAG.x, I.x), back = 1 - SmoothStep (0.3, 0.7, rot * simdt);
		// (fast, a nose far off comes round no quicker than the jets can stop it: a tumbling ship stops turning first)
		const double calm = SmoothStep (2.5, 4.0, M), back1 = wn / 1.6 * (cmd - aoa), pull = back1 + calm * (std::clamp (back1, -TURN_FAST * RAD, TURN_FAST * RAD) - back1);
		const double want = (1.6 * wn * pull - 1.6 * wn * (w.x - path) + rot * (path + back * (w.x - path)) + 0.4 * wn * wn * wn * alphaErr) / perA;
		double lo = -span, hi = span;                         // (trailing edges up: nose up)
		if (moment (aoa, lo) <= want) sym = lo;
		else if (moment (aoa, hi) >= want) sym = hi;
		else {
			for (int k = 0; k < 12; k++) (moment (aoa, 0.5 * (lo + hi)) > want ? lo : hi) = 0.5 * (lo + hi);
			sym = 0.5 * (lo + hi);
			// (takes out what the model lacks; only near the angle, so a pull does not wind it up)
			if (fabs (cmd - aoa) < 0.7 * RAD) alphaErr = std::clamp (alphaErr + (cmd - aoa) * simdt, -0.1, 0.1);
			else alphaErr -= alphaErr * std::min (1.0, simdt);
		}
		push.x = (want - moment (aoa, sym)) * perA * m * I.x;
		if (slow > 0) {                                      // (what the pitch leaves to the roll; the engines and the jets do the rest)
			const double left = std::max (1 - fabs (sym), 0.15), d = std::clamp (dif, -left, left);
			push.z += (dif - d) * rollPer * m * I.z;
			dif = d;
		}

		// yaw, the same way: a damped spring towards the pedals' slip (up to 10 degrees, less at high dynamic
		// pressure), the rudders giving it on top of the airframe's own moment
		const double slip = GetSlipAngle ();
		double slipCmd = r * 10 * RAD * std::min (1.0, 1e4 / q);
		const double perB = q * AERO_S * AERO_C / (m * I.y), wy = std::min (2.0, 0.35 / std::max (simdt, 1e-3));
		in.alpha = aoa; in.beta = slip; in.dR = in.dL = sym;
		AeroModel (in, F, Mo);
		const double yaw0 = Mo.y, drift = (F.x * q * AERO_S + W.x) / (m * std::max (V, 50.0));
		in.dr = 1; AeroModel (in, F, Mo);
		const double yaw1 = Mo.y - yaw0;
		// (fast: the airframe turns away from the flow, and past a few degrees neither rudders nor jets hold it: the pedals
		// ask for little slip, and for none with the nose high, the rudders in the wing's lee; and the roll, nose up,
		// brings slip of its own: the nose turns with it, about the path)
		const double fast = SmoothStep (2.5, 4.0, M);
		slipCmd += fast * (r * 1.5 * RAD * std::min (1.0, 5e3 / q) * (1 - SmoothStep (12 * RAD, 25 * RAD, std::max (aoa, cmd))) - slipCmd);
		const double about = std::max (fast, slow), turn = w.y + about * (1 - SmoothStep (20 * RAD, 40 * RAD, fabs (slip))) * (w.y * (cos (aoa) - 1) + w.z * sin (aoa));
		const double rotY = drag (ROT_DRAG.y, I.y), backY = 1 - SmoothStep (0.3, 0.7, rotY * simdt);
		const double off = wy / 1.8 * (slip - slipCmd), swing = off + fast * (std::clamp (off, -TURN_FAST * RAD, TURN_FAST * RAD) - off);
		const double wantYaw = (1.8 * wy * swing - 1.8 * wy * (turn + drift) + backY * rotY * w.y) / perB;
		rud = fabs (yaw1) > 1e-6 ? std::clamp ((wantYaw - yaw0) / yaw1, -1.0, 1.0) : 0;
		double got = yaw0 + rud * yaw1;
		if (fast > 0 && rud) {                               // (impact goes with the square of the angle)
			auto yaw = [&](double d) { in.beta = slip; in.dr = d; AeroModel (in, F, Mo); return Mo.y; };
			const double end = rud > 0 ? 1 : -1;
			double lo = 0, hi = end;
			if ((yaw (end) - wantYaw) * (yaw0 - wantYaw) < 0) {
				for (int k = 0; k < 10; k++) { const double mid = 0.5 * (lo + hi); ((yaw (mid) - wantYaw) * (yaw0 - wantYaw) > 0 ? lo : hi) = mid; }
				rud = 0.5 * (lo + hi);
			} else rud = end;
			got = yaw (rud);
		}
		push.y = (wantYaw - got) * perB * m * I.y;

	}
	Steer (push, most);                                     // (leaves in push what the engines cannot give)
	if (surf.fbw) {
		// the RCS: what is lacking still, added to the pilot's own commands, above Mach 3 and slow (there with the
		// jets set to rotate and no hover engines, whose pilot flies by the jets)
		const bool jets = GetAttitudeMode () == RCS_ROT && !navmode && GetThrusterGroupLevel (THGROUP_HOVER) == 0;
		bool stick = false;                                  // (with less air the pilot's own jets work too: his alone while he uses them)
		for (int i = THGROUP_ATT_PITCHUP; i <= THGROUP_ATT_BANKRIGHT; i++) stick |= GetManualControlLevel ((THGROUP_TYPE)i, MANCTRL_ROTMODE) > 0;
		// (switched off, they only catch a ship that is turning away from the flow)
		// (once at it until it is straight again: leaning on them at a few degrees, they burned without end)
		const double slip = fabs (GetSlipAngle ()), off = fabs (GetAOA () - surf.alphaCmd);
		VECTOR3 w; GetAngularVel (w);
		if (!quiet) rescue = false;
		else if (slip > 4 * RAD || off > 20 * RAD) rescue = true;
		else if (slip < 0.3 * RAD && off < 5 * RAD && fabs (w.y) < 0.1 * RAD) rescue = false;
		const double lost = !quiet || rescue ? 1 : 0;
		const double fast = navmode ? 0 : lost * SmoothStep (2.5, 4.0, M) * SmoothStep (Q_FLY, 80, q), slow = jets && M < 1 && (q > 600 || !stick) ? SmoothStep (Q_FLY, 100, q) * (1 - SmoothStep (5e3, 8e3, q)) : 0;
		auto jet = [&](double part, double least, THGROUP_TYPE plus, THGROUP_TYPE minus) {
			const double x = std::clamp (part, -1.0, 1.0);
			if (fabs (x) > least) IncThrusterGroupLevel_SingleStep (x > 0 ? plus : minus, fabs (x));
		};
		const double k = std::max (fast, slow), least = 0.1;
		if (k > 0) {
			jet (k * push.x / RCS_PITCH, least, THGROUP_ATT_PITCHUP, THGROUP_ATT_PITCHDOWN);
			jet (k * push.y / RCS_YAW, least, THGROUP_ATT_YAWLEFT, THGROUP_ATT_YAWRIGHT);
		}
		if (k > 0) jet (k * push.z / RCS_ROLL, 0.1, THGROUP_ATT_BANKRIGHT, THGROUP_ATT_BANKLEFT);
	}
	wasFbw = surf.fbw;
	oapiSetVesselLimitBuffet (GetHandle (), buffet);
	if (!hydraulics || levRan) sym = dif = rud = 0;
	sym = std::clamp (sym, -1 + fabs (dif), 1 - fabs (dif));
	auto slew = [&](double &x, double to) { double d = 2.0 * simdt; x += std::clamp (to - x, -d, d); };
	double cur = 0.5 * (surf.elevon[0] + surf.elevon[1]), cd = 0.5 * (surf.elevon[0] - surf.elevon[1]);
	slew (cur, sym); slew (cd, dif); slew (surf.rudder, rud);
	surf.elevon[0] = cur + cd; surf.elevon[1] = cur - cd;
	elevonMean += (cur - elevonMean) * std::min (1.0, simdt / 0.3);
	SetAnimation (anim_elevator, 0.5 - 0.5 * cur);
	SetAnimation (anim_raileron, 0.5 - 0.5 * cd / AILERON_SLOW);
	SetAnimation (anim_laileron, 0.5 - 0.5 * cd / AILERON_SLOW);            // (its rotation is the mirror of the right one)
	SetAnimation (anim_rudder, 0.5 - 0.5 * surf.rudder);
}

// ==============================================================
// Hover stabilisation. LEVEL: the stick sets the tilt (up to 20 degrees) and the pedals the turn (15 degrees a second);
// let go, the ship comes level and stops turning, by the RCS (rotational or linear mode; off, nothing). In fast air
// (above 1.5 kPa) the surfaces fly the ship and LEVEL waits. HOLD V/S: the hover engines hold the vertical speed set,
// whatever the tilt; touching down at none or a descent, they stop and it goes off. Moving the hover throttle takes it
// back, and HOLD ALT (the core's) and V/S, or LEVEL and an attitude program, put each other off.
void DeltaGliderV::HoverControl (double simdt)
{
	if (!host.Active () || simdt <= 0 || Playback ()) return;
	const auto &s = host.Sys ();
	const bool power = Powered ("avionics") && !host.CrewLocked ();
	bool level = s.Control ("hov_level") != 0, vs = s.Control ("hov_vs") != 0;
	int program = 0;
	for (int i = NAVMODE_KILLROT; i <= NAVMODE_ANTINORMAL; i++) if (GetNavmodeState (i)) program = i;
	if (level && program) {
		if (!levelOn) for (int i = NAVMODE_KILLROT; i <= NAVMODE_ANTINORMAL; i++) DeactivateNavmode (i);
		else { host.SetControl ("hov_level", 0); level = false; }
	}
	const bool alt = GetNavmodeState (NAVMODE_HOLDALT);
	if (vs && alt) {
		if (altOn) DeactivateNavmode (NAVMODE_HOLDALT);
		else { host.SetControl ("hov_vs", 0); vs = false; }
	}
	levelOn = level; altOn = alt;

	VECTOR3 up;                                               // straight up, in the ship's frame
	HorizonInvRot (_V(0, 1, 0), up);
	const double m = GetMass ();
	const bool ground = GroundContact ();
	if (level && power && !ground && simdt < 1 && GetAttitudeMode () != RCS_NONE && GetDynPressure () < 1500) {
		auto stick = [&](AIRCTRL_TYPE c, THGROUP_TYPE plus, THGROUP_TYPE minus) {
			const double a = GetControlSurfaceLevel (c), b = GetManualControlLevel (plus, MANCTRL_ROTMODE) - GetManualControlLevel (minus, MANCTRL_ROTMODE);
			return std::clamp (fabs (a) > fabs (b) ? a : b, -1.0, 1.0);
		};
		const double pitch = stick (AIRCTRL_ELEVATOR, THGROUP_ATT_PITCHUP, THGROUP_ATT_PITCHDOWN) * 20 * RAD;
		const double bank = stick (AIRCTRL_AILERON, THGROUP_ATT_BANKRIGHT, THGROUP_ATT_BANKLEFT) * 20 * RAD;
		const double turn = stick (AIRCTRL_RUDDER, THGROUP_ATT_YAWRIGHT, THGROUP_ATT_YAWLEFT) * 15 * RAD;
		VECTOR3 want = _V(-sin (bank), 0, sin (pitch)), w, I;
		want.y = sqrt (1 - want.x * want.x - want.z * want.z);
		GetAngularVel (w); GetPMI (I);
		VECTOR3 e = crossp (up, want);                         // the turn that brings it there [rad]
		if (up.y < 0 && length (e) < 0.2) e = _V(0, 0, 0.2);   // (on its back: over the side)
		const double top[3] = {RCS_PITCH / (m * I.x), RCS_YAW / (m * I.y), RCS_ROLL / (m * I.z)};
		const double k = std::min (2.0, 0.35 / simdt);
		auto rate = [&](double err, double acc) {              // no faster than half the RCS can stop
			const double r = std::min ({0.7 * fabs (err), sqrt (acc * fabs (err)), 15 * RAD});
			return err < 0 ? -r : r;
		};
		// what else turns the ship (rising flat through air, a drift): the turn it made less what the jets gave it,
		// smoothed over half a second, and taken off
		const double ww[3] = {w.x, w.y, w.z}, to[3] = {rate (e.x, top[0]), -turn * up.y, rate (e.z, top[2])};
		double cmd[3];
		for (int i = 0; i < 3; i++) {
			if (!levRan) levOut[i] = 0;
			else levOut[i] += std::min (1.0, simdt / 0.5) * (std::clamp ((ww[i] - levW[i]) / simdt / top[i] - levCmd[i], -3.0, 3.0) - levOut[i]);
			cmd[i] = std::clamp (k * (to[i] - ww[i]) / top[i] - levOut[i], -1.0, 1.0);
			if (fabs (cmd[i]) <= 0.01) cmd[i] = 0;
			levW[i] = ww[i], levCmd[i] = cmd[i];
		}
		levRan = true;
		static const THGROUP_TYPE grp[3][2] = {{THGROUP_ATT_PITCHUP, THGROUP_ATT_PITCHDOWN}, {THGROUP_ATT_YAWLEFT, THGROUP_ATT_YAWRIGHT}, {THGROUP_ATT_BANKRIGHT, THGROUP_ATT_BANKLEFT}};
		if (GetAttitudeMode () == RCS_ROT) for (int i = 0; i < nrcs; i++) SetThrusterLevel_SingleStep (th_rcs[i], 0); // (the stick's own jets)
		for (int i = 0; i < 3; i++)
			if (cmd[i] != 0) IncThrusterGroupLevel_SingleStep (grp[i][cmd[i] < 0], fabs (cmd[i]));
	} else levRan = false;

	if (!vs || !power) { hovOn = hovFlown = false; hovSum = 0; hovMoved = 0; return; }
	const double now = GetThrusterGroupLevel (THGROUP_HOVER), set = s.Control ("hov_set");
	if (hovOn) {
		hovMoved = fabs (now - hovLast) > 1e-3 ? hovMoved + 1 : 0;
		if (hovMoved >= 5) { host.SetControl ("hov_vs", 0); hovOn = false; return; }
	}
	hovOn = true;
	if (ground && set <= 0) {
		SetThrusterGroupLevel (THGROUP_HOVER, hovLast = 0);
		hovSum = 0;
		if (hovFlown) { host.SetControl ("hov_vs", 0); hovFlown = false; }
		return;
	}
	if (!ground) hovFlown = true;
	VECTOR3 W, v;
	GetWeightVector (W);
	GetGroundspeedVector (FRAME_HORIZON, v);
	OBJHANDLE ref = GetSurfaceRef ();
	const double r = ref ? oapiGetSize (ref) + GetAltitude () : 1e12, k = std::min (1.0, 0.35 / simdt), err = set - v.y;
	if (GetThrusterMax0 (th_hover[0]) > 0) hovAir = GetThrusterMax (th_hover[0]) / GetThrusterMax0 (th_hover[0]);
	const double force = (hoverMax[0] + hoverMax[1] + hoverMax[2]) * hovAir * std::max (0.3, up.y);
	const double lvl = m * (length (W) / m - (v.x * v.x + v.z * v.z) / r + std::clamp (k * err, -3.0, 3.0) + hovSum) / force;
	if (!ground && fabs (err) < 2 && lvl > 0 && lvl < 1) hovSum = std::clamp (hovSum + 0.2 * k * err * simdt, -3.0, 3.0);
	SetThrusterGroupLevel (THGROUP_HOVER, hovLast = std::clamp (lvl, 0.0, 1.0));
}

// ==============================================================
// the parts broken off (VMSG_PARTLOST; a scenario's lost parts at the start). The aerodynamics see the elevons and
// fins gone; the systems the radiator's halves (each half of its area) and the reactors' pods (the reactor scrams
// for good). Derived controls, not pilot inputs: rad_lost, rx1_lost (the left pod), rx2_lost (the right)
void DeltaGliderV::PartsLost (bool any)
{
	auto lost = [this, any](const char *name) {
		if (!any) return false;
		PARTINFO pi;
		for (DWORD i = 0, n = GetPartCount (); i < n; i++)
			if (GetPartInfo (i, &pi) && !std::strcmp (pi.name, name)) return (pi.flags & PART_LOST) != 0;
		return false;
	};
	broken = false;
	PARTINFO part;
	for (DWORD i = 0, n = any ? GetPartCount () : 0; i < n && !broken; i++) broken = GetPartInfo (i, &part) && (part.flags & PART_LOST);
	surf.live[0] = lost ("right elevon") || lost ("right outer wing") ? 0 : 1;
	surf.live[1] = lost ("left elevon") || lost ("left outer wing") ? 0 : 1;
	surf.live[2] = lost ("right fin") ? 0 : 1;
	surf.live[3] = lost ("left fin") ? 0 : 1;
	if (!host.Active ()) return;
	host.SetDerived ("rad_lost", 0.5 * lost ("left radiator") + 0.5 * lost ("right radiator"));
	host.SetDerived ("rx1_lost", lost ("left reactor pod") ? 1 : 0);
	host.SetDerived ("rx2_lost", lost ("right reactor pod") ? 1 : 0);
}

int DeltaGliderV::clbkGeneric (int msgid, int prm, void *context)
{
	if (msgid == VMSG_PANELKEY) return cockpit->PanelKey (prm) ? 1 : 0;
	if (msgid == VMSG_PARTLOST) { PartsLost (); return 0; }
	if (msgid == VMSG_GEAR) {
		if (prm >= 0) {
			door[GEAR].pos = door[GEAR].target = prm ? 1 : 0;
			SetAnimation (door[GEAR].anim, door[GEAR].pos);
			SetTouchdown (prm != 0);
		}
		return door[GEAR].pos < 1 ? 1 : 2;
	}
	if (msgid == VMSG_DOCKCOVER) {
		if (*(const int*)context != 0) return 0;
		if (prm >= 0) {
			door[NOSE].pos = door[NOSE].target = prm ? 1 : 0;
			SetAnimation (door[NOSE].anim, door[NOSE].pos);
		}
		return door[NOSE].pos < 1 ? 1 : 2;
	}
	if (msgid == VMSG_CHANNEL_GET || msgid == VMSG_CHANNEL_SET) {
		VESSELCHANNEL *c = (VESSELCHANNEL*)context;
		std::string name = c->name;
		for (int i = 0; i < NDOOR; i++) {
			if (name == std::string ("dgv:") + door[i].name) {
				if (msgid == VMSG_CHANNEL_GET) { c->value = door[i].pos; return 1; }
				return Command ((DoorId)i, c->value > 0.5) ? 1 : 0;
			}
		}
		if (msgid == VMSG_CHANNEL_SET && name == "dgv:touch_only") { cockpit->TouchOnly (c->value != 0); return 1; }
		if (!name.compare (0, 8, "dgv:fit:")) return (msgid == VMSG_CHANNEL_SET ? cockpit->Fit ().Set (name.substr (8), c->value) : cockpit->Fit ().Get (name.substr (8), c->value)) ? 1 : 0;   // dgv:fit:shade:L0, visor, seat:slide
		if (!name.compare (0, 9, "dgv:knee:")) return (msgid == VMSG_CHANNEL_SET ? cockpit->Knee ().Set (name.substr (9), c->value) : cockpit->Knee ().Get (name.substr (9), c->value)) ? 1 : 0;
		if (!name.compare (0, 10, "dgv:cabin:")) return (msgid == VMSG_CHANNEL_SET ? cockpit->Comfort ().Set (name.substr (10), c->value) : cockpit->Comfort ().Get (name.substr (10), c->value)) ? 1 : 0;
		if (!name.compare (0, 11, "dgv:safety:")) return (msgid == VMSG_CHANNEL_SET ? cockpit->Safety ().Set (name.substr (11), c->value) : cockpit->Safety ().Get (name.substr (11), c->value)) ? 1 : 0;
		if (msgid == VMSG_CHANNEL_SET && name == "dgv:passengers") return Board ((int)std::lround (c->value)) ? 1 : 0;
		if (msgid == VMSG_CHANNEL_SET && name == "sys:ctrl:rad_switch") return Command (RADIATOR, c->value > 0.5) ? 1 : 0; // (the dynamic-pressure check)
		if (msgid == VMSG_CHANNEL_SET && !name.compare (0, 12, "sys:ctrl:wd_")) {   // (what the warp drive can do now)
			using Order = DgvWarpDrive::Order;
			const std::string id = name.substr (12);
			const bool on = c->value > 0.5;
			if (id == "unfold") return WarpOrder (on ? Order::Unfold : Order::Fold) ? 1 : 0;
			if (id == "hold") return WarpHold (on) ? 1 : 0;
			if (id == "go") return WarpGo (on) ? 1 : 0;
			if (id == "charge" || id == "field") return WarpOrder (id == "field" ? Order::Field : Order::Charge, on) ? 1 : 0;
			return 0;
		}
		if (msgid == VMSG_CHANNEL_GET) {
			for (int i = 0; i < NCIRCUIT; i++) if (name == std::string ("dgv:lamp:") + CIRCUIT[i].name) { c->value = lampLevel[i]; return 1; }
			if (name == "dgv:throat_l" || name == "dgv:throat_r") { c->value = throatT[name == "dgv:throat_r"]; return 1; }
			if (name == "dgv:met" || name == "dgv:stopwatch") { c->value = name == "dgv:met" ? MissionTime () : Stopwatch (); return 1; }
			if (name == "dgv:frost" || name == "dgv:pane") { c->value = name == "dgv:frost" ? frost : pane; return 1; }
			if (name == "dgv:camera") { c->value = cameras.at; return 1; }
			if (name == "dgv:pictures") { c->value = cameras.asked; return 1; }
			if (name == "dgv:passengers") { c->value = Passengers (); return 1; }
			if (name == "dgv:cg") { c->value = aeroCentre.z; return 1; }
			if (name == "dgv:alpha_cmd") { c->value = surf.alphaCmd * DEG; return 1; }                 // [deg] the angle of attack the flight computer holds
			if (name == "dgv:elevons") { c->value = 0.5 * (surf.elevon[0] + surf.elevon[1]); return 1; } // (trailing edges down +)
			if (!name.compare (0, 9, "dgv:warp:")) {
				const std::string q = name.substr (9);
				if (q == "way") c->value = warp.Way ();              // 0 stowed .. 1 the ring closed
				else if (q == "field") c->value = warp.Field ();     // 0..1
				else if (q == "energy") c->value = WarpEnergy ();    // 0..1
				else if (q == "state") c->value = (int)warp.Now ();  // DgvWarpDrive::State
				else if (q == "trouble") c->value = (int)warp.Why ();
				// for the payload section: what the ring's key does next (0 unfold, 1 stop, 2 fold), and which orders the drive would take
				else if (q == "moving") c->value = warp.Now () == DgvWarpDrive::State::Deploying || warp.Now () == DgvWarpDrive::State::Folding;
				else if (q == "next") c->value = warp.Now () == DgvWarpDrive::State::Deploying || warp.Now () == DgvWarpDrive::State::Folding ? 1 : host.Active () && host.Sys ().Control ("wd_unfold") != 0 ? 2 : 0;
				else if (q == "can_ring") {
					const bool moves = warp.Now () == DgvWarpDrive::State::Deploying || warp.Now () == DgvWarpDrive::State::Folding;
					c->value = moves || !WarpRefusal (host.Active () && host.Sys ().Control ("wd_unfold") != 0 ? DgvWarpDrive::Order::Fold : DgvWarpDrive::Order::Unfold);
				}
				else if (q == "can_charge") c->value = (host.Active () && host.Sys ().Control ("wd_charge") != 0) || !WarpRefusal (DgvWarpDrive::Order::Charge);
				else if (q == "can_field") c->value = (host.Active () && host.Sys ().Control ("wd_field") != 0) || !WarpRefusal (DgvWarpDrive::Order::Field);
				else return WarpStrip (q, c->value) ? 1 : 0;
				return 1;
			}
			if (name == "dgv:payload") { c->value = bay->Mass (); return 1; }
			if (name == "dgv:supplies") {                          // [days] food, water and oxygen last for those aboard
				c->value = Supplies ();
				return 1;
			}
			for (int i = 0; i < 2; i++) for (int k = 0; k < 2; k++) if (name == std::string ("dgv:gimbal_") + (i ? "r" : "l") + (k ? "_yaw" : "_pitch")) { c->value = k ? gimbal[i].yaw : gimbal[i].pitch; return 1; }
			for (int i = 0; i < 3; i++) if (name == std::string ("dgv:strut_") + "nlr"[i]) { c->value = strutIn[i]; return 1; }   // [m] pushed in
			for (int i = 0; i < 3; i++) if (name == std::string ("dgv:wheel_") + "nlr"[i]) { c->value = wheelSpin[i]; return 1; }   // [rad/s]
			if (!name.compare (0, 3, "at:") || !name.compare (0, 3, "on:")) {   // (a suit locker, or something in the living module: DgvPayload)
				const int i = suits.Find (name.c_str () + 3);
				if (i >= 0) { c->value = name[0] == 'a' ? suits.At (i) : suits.Goal (i); return 1; }
				const OBJHANDLE m = cockpit->LivingModule ();
				return m && oapiVesselChannel (m, name.c_str (), &c->value) ? 1 : 0;
			}
			if (!name.compare (0, 10, "dgv:loose:")) {              // dgv:loose:pen:x, :y, :z, :out, :held
				const DgvLoose &l = cockpit->Loose ();
				const size_t k = name.find (':', 10);
				const int i = k == std::string::npos ? -1 : l.Find (name.substr (10, k - 10).c_str ());
				if (i < 0) return 0;
				const std::string q = name.substr (k + 1);
				const VECTOR3 p = l.At (i);
				c->value = q == "x" ? p.x : q == "y" ? p.y : q == "z" ? p.z : q == "out" ? l.Out (i) : l.Held () == i;
				return 1;
			}
			for (int i = 0; i < 2; i++) if (name == (i ? "dgv:pod_lamp_r" : "dgv:pod_lamp_l") || name == (i ? "dgv:pod_vent_r" : "dgv:pod_vent_l")) { c->value = name[8] == 'l' ? pod.lamp[i] : pod.vent[i]; return 1; }
			if (name == "dgv:touched") { c->value = cockpit->Touched (); return 1; }
			if (name == "dgv:view") { c->value = CockpitView (); return 1; }
			if (name.size () == 9 && !name.compare (0, 8, "dgv:eye_")) { const VECTOR3 e = cockpit->Head (); c->value = name[8] == 'x' ? e.x : name[8] == 'y' ? e.y : e.z; return 1; }
			if (name == "dgv:out") { c->value = cockpit->Free () ? 1 : 0; return 1; }   // out of the seat, with weight or without
			if (name == "dgv:on_foot") { c->value = cockpit->Free () && cockpit->Walks () ? 1 : 0; return 1; }
			if (name == "dgv:steering") { c->value = Steering () ? 1 : 0; return 1; }                // the main engines steer the ship (thrust vectoring)
			if (name == "dgv:gimbal_panel") { c->value = gimbalPanel && gimbalPanel->Open () ? 1 : 0; return 1; }
			if (name == "dgv:lock_inner") { c->value = airlock.Pos (osys::Airlock::INNER); return 1; }
			if (name == "dgv:nose_inner") { c->value = nose.Pos (osys::Airlock::INNER); return 1; }
			if (name == "dgv:nose_outer") { c->value = nose.Pos (osys::Airlock::OUTER); return 1; }
			if (name == "dgv:lock_outer") { c->value = airlock.Pos (osys::Airlock::OUTER); return 1; }
			if (name == "dgv:payload_window") { c->value = PayloadWindowOpen () ? 1 : 0; return 1; }
			if (name == "dgv:nearby") { c->value = (double)Nearby ().size (); return 1; }
			if (name == "dgv:payload_slot") { c->value = CargoSlot (); return 1; }
			if (name == "dgv:payloads") { c->value = (double)bay->Items ().size (); return 1; }
			if (name == "dgv:locked") { c->value = host.CrewLocked () ? 1 : 0; return 1; }
			return host.Channel (name, c->value) ? 1 : 0;
		}
		return host.SetChannel (name, c->value) ? 1 : 0;
	}
	if (msgid == VMSG_ACTION) {
		if (!std::strcmp ((const char*)context, "toggle:inner_valve")) return ToggleAirlock (osys::Airlock::INNER) ? 1 : 0;
		if (!std::strcmp ((const char*)context, "toggle:outer_valve")) return ToggleAirlock (osys::Airlock::OUTER) ? 1 : 0;
		if (!std::strcmp ((const char*)context, "toggle:nose_in")) return ToggleNose (osys::Airlock::INNER) ? 1 : 0;
		if (!std::strcmp ((const char*)context, "toggle:nose_out")) return ToggleNose (osys::Airlock::OUTER) ? 1 : 0;
		if (!std::strcmp ((const char*)context, "use")) return cockpit->UseInFront () ? 1 : 0;   // (the use key: DgvHint shows on what)
		if (!std::strncmp ((const char*)context, "use:", 4)) {   // (as a click on it: DgvRoam)
			const OBJHANDLE m = cockpit->LivingModule ();
			return suits.Toggle ((const char*)context + 4) || (m && oapiVesselAction (m, (const char*)context)) ? 1 : 0;
		}
		if (!std::strcmp ((const char*)context, "toggle:cab_vent")) return ToggleCabinVent () ? 1 : 0;
		if (!std::strcmp ((const char*)context, "toggle:wd_unfold")) return WarpRing () ? 1 : 0;
		if (!std::strcmp ((const char*)context, "toggle:wd_hold")) return WarpHold (host.Active () && host.Sys ().Control ("wd_hold") == 0) ? 1 : 0;
		if (!std::strcmp ((const char*)context, "toggle:wd_charge")) return WarpOrder (DgvWarpDrive::Order::Charge, host.Active () && host.Sys ().Control ("wd_charge") == 0) ? 1 : 0;
		if (!std::strcmp ((const char*)context, "toggle:wd_field")) return WarpOrder (DgvWarpDrive::Order::Field, host.Active () && host.Sys ().Control ("wd_field") == 0) ? 1 : 0;
		if (!std::strcmp ((const char*)context, "toggle:wd_go")) return WarpGo (trip.phase == 0) ? 1 : 0;
		if (!std::strncmp ((const char*)context, "warp_target:", 12)) return SetWarpTarget ((const char*)context + 12) ? 1 : 0;
		if (!std::strcmp ((const char*)context, "warp_burn")) return WarpPassAhead () && oapiWarpPlanBurn (GetHandle ()) ? 1 : 0;
		if (!std::strcmp ((const char*)context, "toggle:rad_switch")) return ToggleRadiator () ? 1 : 0;
		if (!std::strncmp ((const char*)context, "payload:", 8)) {      // (as a scenario's PAYLOAD line; for scripts and tests)
			osys::PayloadBay next = *bay;
			std::string err;
			if (next.Load ((const char*)context + 8, err)) { next.Keep (*bay); return LoadBay (next) ? 1 : 0; }
			oapiWriteLogV ("DeltaGliderV: payload: %s", err.c_str ());
			return 0;
		}
		if (!std::strncmp ((const char*)context, "take_up:", 8)) return TakeUp (oapiGetVesselByName ((char*)context + 8)) ? 1 : 0;
		if (!std::strcmp ((const char*)context, "checklist")) return cockpit->Checklist () ? 1 : 0;
		if (!std::strcmp ((const char*)context, "window:payload")) { PayloadWindow (); return 1; }
		int key = 0;
		if (std::sscanf ((const char*)context, "payload_slot:%d", &key) == 1) { if (key < 1 || key > 4) return 0; ChooseCargo (key); return 1; }
		if (std::sscanf ((const char*)context, "payload_key:%d", &key) == 1) return CargoFunction (CargoSlot (), key) ? 1 : 0;
		if (std::sscanf ((const char*)context, "arm:%d", &key) == 1) return ArmCargo (key, true) ? 1 : 0;
		if (std::sscanf ((const char*)context, "set_down:%d", &key) == 1) return SetDown (bay->ByKey (key)) ? 1 : 0;
		if (std::sscanf ((const char*)context, "release:%d", &key) == 1) return ReleaseCargo (key) ? 1 : 0;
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
