// DeltaGlider V (see DeltaGliderV.h).
//
// Flight numbers, touchdown points, aero functions and animation transforms are
// the stock Delta-glider's (Src/Vessel/DeltaGlider: DeltaGlider.cpp clbkSetClassCaps,
// VLiftCoeff, HLiftCoeff, DefineAnimations; GearSubsys, DockingSubsys,
// PressureSubsys, MainRetroSubsys, ThermalSubsys, AerodynSubsys), copied so this
// ship flies as the DG does on the DG's mesh until it has its own hull.
#define ORBITER_MODULE
#include "DeltaGliderV.h"
#include "SystemsEnv.h"
#include "SystemsMfd.h"
#include "meshres.h"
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
const double MAX_RCS_THRUST = 2.5e3;
const double ISP = 4e4;
const double RAD_MAX_DYNP = 5e3;                 // [Pa] the radiator will not deploy above this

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

// ---- touchdown points (the stock DG's)
TOUCHDOWNVTX tdvtx_geardown[13] = {
	{_V( 0   ,-2.57,10   ), 1e6, 1e5, 1.6, 0.1},
	{_V(-3.5 ,-2.57,-1   ), 1e6, 1e5, 3.0, 0.2},
	{_V( 3.5 ,-2.57,-1   ), 1e6, 1e5, 3.0, 0.2},
	{_V(-8.5 ,-0.3 ,-7.05), 1e7, 1e5, 3.0},
	{_V( 8.5 ,-0.3 ,-7.05), 1e7, 1e5, 3.0},
	{_V(-8.5 ,-0.4 ,-3   ), 1e7, 1e5, 3.0},
	{_V( 8.5 ,-0.4 ,-3   ), 1e7, 1e5, 3.0},
	{_V(-8.85, 2.3 ,-5.05), 1e7, 1e5, 3.0},
	{_V( 8.85, 2.3 ,-5.05), 1e7, 1e5, 3.0},
	{_V(-8.85, 2.3 ,-7.05), 1e7, 1e5, 3.0},
	{_V( 8.85, 2.3 ,-7.05), 1e7, 1e5, 3.0},
	{_V( 0   , 2   , 6.2 ), 1e7, 1e5, 3.0},
	{_V( 0   ,-0.6 ,10.65), 1e7, 1e5, 3.0}
};
TOUCHDOWNVTX tdvtx_gearup[13] = {
	{_V( 0   ,-1.5 ,9),     1e7, 1e5, 3.0, 3.0},
	{_V(-6   ,-0.8 ,-5),    1e7, 1e5, 3.0, 3.0},
	{_V( 3   ,-1.2 ,-5),    1e7, 1e5, 3.0, 3.0},
	{_V(-8.5 ,-0.3 ,-7.05), 1e7, 1e5, 3.0},
	{_V( 8.5 ,-0.3 ,-7.05), 1e7, 1e5, 3.0},
	{_V(-8.5 ,-0.4 ,-3   ), 1e7, 1e5, 3.0},
	{_V( 8.5 ,-0.4 ,-3   ), 1e7, 1e5, 3.0},
	{_V(-8.85, 2.3 ,-5.05), 1e7, 1e5, 3.0},
	{_V( 8.85, 2.3 ,-5.05), 1e7, 1e5, 3.0},
	{_V(-8.85, 2.3 ,-7.05), 1e7, 1e5, 3.0},
	{_V( 8.85, 2.3 ,-7.05), 1e7, 1e5, 3.0},
	{_V( 0   , 2   , 6.2 ), 1e7, 1e5, 3.0},
	{_V( 0   ,-0.6 ,10.65), 1e7, 1e5, 3.0}
};

const char *DOOR_EVENT[DeltaGliderV::NDOOR] = {"GEAR", "NOSECONE", "HATCH", "RCOVER", "RADIATOR", "AIRBRAKE"};

} // namespace

DeltaGliderV::DeltaGliderV (OBJHANDLE hVessel, int flightmodel)
: VESSEL4 (hVessel, flightmodel), host (this)
{
	modelidx = flightmodel ? 1 : 0;
	dryMass = EMPTY_MASS;
	const char *names[NDOOR] = {"gear", "nose", "hatch", "rcover", "radiator", "brake"};
	const double speeds[NDOOR] = {0.15, 0.05, 0.15, 0.3, 0.02, 0.3};
	for (int i = 0; i < NDOOR; i++) { door[i].name = names[i]; door[i].speed = speeds[i]; }
	door[GEAR].pos = door[GEAR].target = 1; // (down, on the ground; a scenario says otherwise)
	DefineAnimations ();
	SystemsMfd::Register (this);
}

DeltaGliderV::~DeltaGliderV ()
{
	if (note) oapiDelAnnotation (note);
}

// ==============================================================
// Animations (transforms from the stock DG; its virtual-cockpit parts left out)

void DeltaGliderV::DefineAnimations ()
{
	// control surfaces (DeltaGlider.cpp)
	static UINT RRudderGrp[2] = {GRP_RRudder1,GRP_RRudder2};
	static MGROUP_ROTATE RRudder (0, RRudderGrp, 2, _V( 8.668,0.958,-6.204), _V( 0.143,0.975,-0.172), (float)(-60*RAD));
	static UINT LRudderGrp[2] = {GRP_LRudder1,GRP_LRudder2};
	static MGROUP_ROTATE LRudder (0, LRudderGrp, 2, _V(-8.668,0.958,-6.204), _V(-0.143,0.975,-0.172), (float)(-60*RAD));
	anim_rudder = CreateAnimation (0.5);
	AddAnimationComponent (anim_rudder, 0, 1, &RRudder);
	AddAnimationComponent (anim_rudder, 0, 1, &LRudder);

	static UINT ElevatorGrp[8] = {GRP_LUAileron1,GRP_LUAileron2,GRP_LLAileron1,GRP_LLAileron2,GRP_RUAileron1,GRP_RUAileron2,GRP_RLAileron1,GRP_RLAileron2};
	static MGROUP_ROTATE Elevator (0, ElevatorGrp, 8, _V(0,-0.4,-6.0), _V(1,0,0), (float)(40*RAD));
	anim_elevator = CreateAnimation (0.5);
	AddAnimationComponent (anim_elevator, 0, 1, &Elevator);
	static MGROUP_ROTATE ElevatorTrim (0, ElevatorGrp, 8, _V(0,-0.4,-6.0), _V(1,0,0), (float)(10*RAD));
	anim_elevatortrim = CreateAnimation (0.5);
	AddAnimationComponent (anim_elevatortrim, 0, 1, &ElevatorTrim);

	static UINT LAileronGrp[4] = {GRP_LUAileron1,GRP_LUAileron2,GRP_LLAileron1,GRP_LLAileron2};
	static MGROUP_ROTATE LAileron (0, LAileronGrp, 4, _V(0,-0.4,-6.0), _V(1,0,0), (float)(-20*RAD));
	anim_laileron = CreateAnimation (0.5);
	AddAnimationComponent (anim_laileron, 0, 1, &LAileron);
	static UINT RAileronGrp[4] = {GRP_RUAileron1,GRP_RUAileron2,GRP_RLAileron1,GRP_RLAileron2};
	static MGROUP_ROTATE RAileron (0, RAileronGrp, 4, _V(0,-0.4,-6.0), _V(1,0,0), (float)(20*RAD));
	anim_raileron = CreateAnimation (0.5);
	AddAnimationComponent (anim_raileron, 0, 1, &RAileron);

	// landing gear (GearSubsys.cpp)
	static UINT NWheelStrutGrp[2] = {GRP_NWheelStrut1,GRP_NWheelStrut2};
	static MGROUP_ROTATE NWheelStrut (0, NWheelStrutGrp, 2, _V(0,-1.048,8.561), _V(1,0,0), (float)(-95*RAD));
	static UINT NWheelFCoverGrp[2] = {GRP_NWheelFCover1,GRP_NWheelFCover2};
	static MGROUP_ROTATE NWheelFCover (0, NWheelFCoverGrp, 2, _V(0,-1.145,8.65), _V(1,0,0), (float)(-90*RAD));
	static UINT NWheelLCoverGrp[2] = {GRP_NWheelLCover1,GRP_NWheelLCover2};
	static MGROUP_ROTATE NWheelLCover1 (0, NWheelLCoverGrp, 2, _V(-0.3,-1.222,7.029), _V(0,0.052,0.999), (float)(-90*RAD));
	static MGROUP_ROTATE NWheelLCover2 (0, NWheelLCoverGrp, 2, _V(-0.3,-1.222,7.029), _V(0,0.052,0.999), (float)( 90*RAD));
	static UINT NWheelRCoverGrp[2] = {GRP_NWheelRCover1,GRP_NWheelRCover2};
	static MGROUP_ROTATE NWheelRCover1 (0, NWheelRCoverGrp, 2, _V( 0.3,-1.222,7.029), _V(0,0.052,0.999), (float)( 90*RAD));
	static MGROUP_ROTATE NWheelRCover2 (0, NWheelRCoverGrp, 2, _V( 0.3,-1.222,7.029), _V(0,0.052,0.999), (float)(-90*RAD));
	static UINT LWheelStrutGrp[2] = {GRP_LWheelStrut1,GRP_LWheelStrut2};
	static MGROUP_ROTATE LWheelStrut (0, LWheelStrutGrp, 2, _V(-3.607,-1.137,-3.08), _V(0,0,1), (float)(-90*RAD));
	static UINT RWheelStrutGrp[2] = {GRP_RWheelStrut1,GRP_RWheelStrut2};
	static MGROUP_ROTATE RWheelStrut (0, RWheelStrutGrp, 2, _V( 3.607,-1.137,-3.08), _V(0,0,1), (float)(90*RAD));
	static UINT LWheelOCoverGrp[4] = {GRP_LWheelOCover1,GRP_LWheelOCover2,GRP_LWheelOCover3,GRP_LWheelOCover4};
	static MGROUP_ROTATE LWheelOCover (0, LWheelOCoverGrp, 4, _V(-3.658,-1.239,-3.038), _V(0,0,1), (float)(-110*RAD));
	static UINT LWheelICoverGrp[2] = {GRP_LWheelICover1,GRP_LWheelICover2};
	static MGROUP_ROTATE LWheelICover1 (0, LWheelICoverGrp, 2, _V(-2.175,-1.178,-3.438), _V(0,0,1), (float)(90*RAD));
	static MGROUP_ROTATE LWheelICover2 (0, LWheelICoverGrp, 2, _V(-2.175,-1.178,-3.438), _V(0,0,1), (float)(-90*RAD));
	static UINT RWheelOCoverGrp[4] = {GRP_RWheelOCover1,GRP_RWheelOCover2,GRP_RWheelOCover3,GRP_RWheelOCover4};
	static MGROUP_ROTATE RWheelOCover (0, RWheelOCoverGrp, 4, _V( 3.658,-1.239,-3.038), _V(0,0,1), (float)( 110*RAD));
	static UINT RWheelICoverGrp[2] = {GRP_RWheelICover1,GRP_RWheelICover2};
	static MGROUP_ROTATE RWheelICover1 (0, RWheelICoverGrp, 2, _V( 2.175,-1.178,-3.438), _V(0,0,1), (float)(-90*RAD));
	static MGROUP_ROTATE RWheelICover2 (0, RWheelICoverGrp, 2, _V( 2.175,-1.178,-3.438), _V(0,0,1), (float)( 90*RAD));
	UINT a = door[GEAR].anim = CreateAnimation (1);
	oapiAudioAnimation (GetHandle(), a, AUDIO_ANIM_GEAR, 1.0);
	AddAnimationComponent (a, 0.3, 1, &NWheelStrut);
	AddAnimationComponent (a, 0.3, 0.9, &NWheelFCover);
	AddAnimationComponent (a, 0, 0.3, &NWheelLCover1);
	AddAnimationComponent (a, 0.7, 1.0, &NWheelLCover2);
	AddAnimationComponent (a, 0, 0.3, &NWheelRCover1);
	AddAnimationComponent (a, 0.7, 1.0, &NWheelRCover2);
	AddAnimationComponent (a, 0, 1, &LWheelStrut);
	AddAnimationComponent (a, 0, 1, &RWheelStrut);
	AddAnimationComponent (a, 0, 1, &LWheelOCover);
	AddAnimationComponent (a, 0, 0.3, &LWheelICover1);
	AddAnimationComponent (a, 0.7, 1, &LWheelICover2);
	AddAnimationComponent (a, 0, 1, &RWheelOCover);
	AddAnimationComponent (a, 0, 0.3, &RWheelICover1);
	AddAnimationComponent (a, 0.7, 1, &RWheelICover2);

	// nose cone (DockingSubsys.cpp)
	static UINT NConeTLGrp[2] = {GRP_NConeTL1,GRP_NConeTL2};
	static MGROUP_ROTATE NConeTL (0, NConeTLGrp, 2, _V(-0.424,-0.066,9.838), _V(-0.707,-0.707,0), (float)(150*RAD));
	static UINT NConeTRGrp[2] = {GRP_NConeTR1,GRP_NConeTR2};
	static MGROUP_ROTATE NConeTR (0, NConeTRGrp, 2, _V( 0.424,-0.066,9.838), _V(-0.707, 0.707,0), (float)(150*RAD));
	static UINT NConeBLGrp[2] = {GRP_NConeBL1,GRP_NConeBL2};
	static MGROUP_ROTATE NConeBL (0, NConeBLGrp, 2, _V(-0.424,-0.914,9.838), _V( 0.707,-0.707,0), (float)(150*RAD));
	static UINT NConeBRGrp[2] = {GRP_NConeBR1,GRP_NConeBR2};
	static MGROUP_ROTATE NConeBR (0, NConeBRGrp, 2, _V( 0.424,-0.914,9.838), _V( 0.707, 0.707,0), (float)(150*RAD));
	static UINT NConeDockGrp[1] = {GRP_NConeDock};
	static MGROUP_TRANSLATE NConeDock (0, NConeDockGrp, 1, _V(0,0,0.06));
	a = door[NOSE].anim = CreateAnimation (0);
	oapiAudioAnimation (GetHandle(), a, AUDIO_ANIM_DOOR, 1.0);
	AddAnimationComponent (a, 0.01, 0.92, &NConeTL);
	AddAnimationComponent (a, 0.02, 0.925, &NConeTR);
	AddAnimationComponent (a, 0, 0.91, &NConeBL);
	AddAnimationComponent (a, 0.015, 0.915, &NConeBR);
	AddAnimationComponent (a, 0.8, 1, &NConeDock);

	// top hatch (PressureSubsys.cpp)
	static UINT HatchGrp[2] = {GRP_Hatch1,GRP_Hatch2};
	static MGROUP_ROTATE Hatch (0, HatchGrp, 2, _V(0,2.069,5.038), _V(1,0,0), (float)(110*RAD));
	static UINT RearLadderGrp[2] = {GRP_RearLadder1,GRP_RearLadder2};
	static MGROUP_ROTATE RearLadder1 (0, RearLadderGrp, 2, _V(0,1.7621,4.0959), _V(1,0,0), (float)(-20*RAD));
	static MGROUP_ROTATE RearLadder2 (0, RearLadderGrp+1, 1, _V(0,1.1173,4.1894), _V(1,0,0), (float)(180*RAD));
	a = door[HATCH].anim = CreateAnimation (0);
	oapiAudioAnimation (GetHandle(), a, AUDIO_ANIM_DOOR, 1.0);
	AddAnimationComponent (a, 0, 1, &Hatch);
	AddAnimationComponent (a, 0, 0.25, &RearLadder1);
	AddAnimationComponent (a, 0.25, 0.8, &RearLadder2);

	// retro covers (MainRetroSubsys.cpp)
	static UINT RCoverTLGrp[2] = {GRP_RCoverTL1,GRP_RCoverTL2};
	static MGROUP_ROTATE RCoverTL (0, RCoverTLGrp, 2, _V(-2.156,-0.49,6.886), _V(-0.423,0.23,-0.877), (float)( 70*RAD));
	static UINT RCoverBLGrp[2] = {GRP_RCoverBL1,GRP_RCoverBL2};
	static MGROUP_ROTATE RCoverBL (0, RCoverBLGrp, 2, _V(-2.156,-0.49,6.886), _V(-0.434,-0.037,-0.9), (float)(-70*RAD));
	static UINT RCoverTRGrp[2] = {GRP_RCoverTR1,GRP_RCoverTR2};
	static MGROUP_ROTATE RCoverTR (0, RCoverTRGrp, 2, _V( 2.156,-0.49,6.886), _V( 0.423,0.23,-0.877), (float)(-70*RAD));
	static UINT RCoverBRGrp[2] = {GRP_RCoverBR1,GRP_RCoverBR2};
	static MGROUP_ROTATE RCoverBR (0, RCoverBRGrp, 2, _V( 2.156,-0.49,6.886), _V( 0.434,-0.037,-0.9), (float)( 70*RAD));
	a = door[RCOVER].anim = CreateAnimation (0);
	oapiAudioAnimation (GetHandle(), a, AUDIO_ANIM_DOOR, 1.0);
	AddAnimationComponent (a, 0, 1, &RCoverTL);
	AddAnimationComponent (a, 0, 1, &RCoverBL);
	AddAnimationComponent (a, 0, 1, &RCoverTR);
	AddAnimationComponent (a, 0, 1, &RCoverBR);

	// radiator (ThermalSubsys.cpp): the DG's spine radiator stands in for the V's two-panel one
	static UINT RaddoorGrp[3] = {GRP_Raddoor1,GRP_Raddoor2,GRP_Radiator4};
	static MGROUP_ROTATE Raddoor (0, RaddoorGrp, 3, _V(0,1.481,-3.986), _V(1,0,0), (float)(175*RAD));
	static UINT FRadiatorGrp[1] = {GRP_Radiator4};
	static MGROUP_ROTATE FRadiator (0, FRadiatorGrp, 1, _V(0,1.91,-2.965), _V(1,0,0), (float)(185*RAD));
	static UINT RadiatorGrp[7] = {GRP_Radiator1,GRP_Radiator1a,GRP_Radiator1b, GRP_Radiator2,GRP_Radiator2a,GRP_Radiator2b,GRP_Radiator3};
	static MGROUP_TRANSLATE Radiator (0, RadiatorGrp, 7, _V(0,0.584,-0.157));
	static UINT LRadiatorGrp[3] = {GRP_Radiator1,GRP_Radiator1a,GRP_Radiator1b};
	static MGROUP_ROTATE LRadiator (0, LRadiatorGrp, 3, _V(-0.88,1.94,-4.211), _V(0,0.260,0.966), (float)(145*RAD));
	static UINT RRadiatorGrp[3] = {GRP_Radiator2,GRP_Radiator2a,GRP_Radiator2b};
	static MGROUP_ROTATE RRadiator (0, RRadiatorGrp, 3, _V(0.93,1.91,-4.211), _V(0,0.260,0.966), (float)(-145*RAD));
	static VECTOR3 axis1 = {cos(145*RAD),sin(145*RAD)*cos(0.26292),sin(145*RAD)*sin(-0.26292)};
	static UINT LaRadiatorGrp[1] = {GRP_Radiator1a};
	static MGROUP_ROTATE LaRadiator (0, LaRadiatorGrp, 1, _V(-0.91, 1.86, -5.055), axis1, (float)(180*RAD));
	static UINT LbRadiatorGrp[1] = {GRP_Radiator1b};
	static MGROUP_ROTATE LbRadiator (0, LbRadiatorGrp, 1, _V(-0.91, 2.075, -4.315), axis1, (float)(-180*RAD));
	static VECTOR3 axis2 = {cos(-145*RAD),sin(-145*RAD)*cos(0.26292),sin(-145*RAD)*sin(-0.26292)};
	static UINT RaRadiatorGrp[1] = {GRP_Radiator2a};
	static MGROUP_ROTATE RaRadiator (0, RaRadiatorGrp, 1, _V(0.91, 1.675, -5.01), axis2, (float)(180*RAD));
	static UINT RbRadiatorGrp[1] = {GRP_Radiator2b};
	static MGROUP_ROTATE RbRadiator (0, RbRadiatorGrp, 1, _V(0.91, 1.89, -4.27), axis2, (float)(-180*RAD));
	a = door[RADIATOR].anim = CreateAnimation (0);
	oapiAudioAnimation (GetHandle(), a, AUDIO_ANIM_MOTOR, 1.0);
	AddAnimationComponent (a, 0, 0.25, &Raddoor);
	AddAnimationComponent (a, 0.28, 0.53, &FRadiator);
	AddAnimationComponent (a, 0.20, 0.4, &Radiator);
	AddAnimationComponent (a, 0.4, 0.6, &RRadiator);
	AddAnimationComponent (a, 0.6, 0.8, &LRadiator);
	AddAnimationComponent (a, 0.9, 1.0, &LaRadiator);
	AddAnimationComponent (a, 0.8, 0.9, &LbRadiator);
	AddAnimationComponent (a, 0.9, 1.0, &RaRadiator);
	AddAnimationComponent (a, 0.8, 0.9, &RbRadiator);

	// airbrake (AerodynSubsys.cpp)
	static UINT UpperBrakeGrp[4] = {GRP_RUAileron1,GRP_LUAileron1,GRP_LUAileron2,GRP_RUAileron2};
	static MGROUP_ROTATE UpperBrake (0, UpperBrakeGrp, 4, _V(0,-0.4,-6.0), _V(1,0,0), (float)(50*RAD));
	static UINT LowerBrakeGrp[4] = {GRP_LLAileron1,GRP_RLAileron1,GRP_LLAileron2,GRP_RLAileron2};
	static MGROUP_ROTATE LowerBrake (0, LowerBrakeGrp, 4, _V(0,-0.4,-6.0), _V(1,0,0), (float)(-50*RAD));
	static MGROUP_ROTATE RRudderBrake (0, RRudderGrp, 2, _V( 8.668,0.958,-6.204), _V( 0.143,0.975,-0.172), (float)( 25*RAD));
	static MGROUP_ROTATE LRudderBrake (0, LRudderGrp, 2, _V(-8.668,0.958,-6.204), _V(-0.143,0.975,-0.172), (float)(-25*RAD));
	a = door[BRAKE].anim = CreateAnimation (0);
	oapiAudioAnimation (GetHandle(), a, AUDIO_ANIM_MOTOR, 1.0);
	AddAnimationComponent (a, 0, 1, &UpperBrake);
	AddAnimationComponent (a, 0, 1, &LowerBrake);
	AddAnimationComponent (a, 0, 1, &RRudderBrake);
	AddAnimationComponent (a, 0, 1, &LRudderBrake);
}

// ==============================================================
// Class capabilities: the stock DG's (realistic model) with a separate RCS tank

void DeltaGliderV::clbkSetClassCaps (FILEHANDLE cfg)
{
	char path[256];
	if (!oapiReadItem_string (cfg, (char*)"SystemsFile", path)) std::strcpy (path, SYSTEMS_FILE);
	if (host.Load (path)) dryMass = EMPTY_MASS - host.Sys().TotalStoreMass();
	SetEmptyMass (EMPTY_MASS);
	SetSize (10.0);
	SetVisibilityLimit (7.5e-4, 1.5e-3);
	SetAlbedoRGB (_V(0.77,0.20,0.13));
	SetGravityGradientDamping (20.0);
	SetCW (0.09, 0.09, 2, 1.4);
	SetWingAspect (0.7);
	SetWingEffectiveness (2.5);
	SetCrossSections (_V(53.0,186.9,25.9));
	SetMaxWheelbrakeForce (2e5);
	SetPMI (_V(15.5,22.1,7.7));
	SetDockParams (_V(0,-0.49,10.076), _V(0,0,1), _V(0,1,0));
	SetTouchdownPoints (tdvtx_geardown, 13);
	SetNosewheelSteering (true);
	EnableTransponder (true);
	InitNavRadios (4);

	ph_main = CreatePropellantResource (MAIN_TANK);
	ph_rcs  = CreatePropellantResource (RCS_TANK);
	SetDefaultPropellantResource (ph_main);
	double ispscale = (modelidx ? 0.8 : 1.0);

	// nuclear engines: hot hydrogen, nearly invisible (a faint exhaust, no smoke)
	mainMax = MAX_MAIN_THRUST[modelidx];
	th_main[0] = CreateThruster (_V(-1,0.0,-7.7), _V(0,0,1), mainMax, ph_main, ISP, ISP*ispscale);
	th_main[1] = CreateThruster (_V( 1,0.0,-7.7), _V(0,0,1), mainMax, ph_main, ISP, ISP*ispscale);
	CreateThrusterGroup (th_main, 2, THGROUP_MAIN);
	for (int i = 0; i < 2; i++) AddExhaust (th_main[i], 8, 0.7, 0.1);

	retroMax = MAX_RETRO_THRUST;
	th_retro[0] = CreateThruster (_V(-3,-0.236,5.6), _V(0,0.04210548,-0.99911317), retroMax, ph_main, ISP, ISP*ispscale);
	th_retro[1] = CreateThruster (_V( 3,-0.236,5.6), _V(0,0.04210548,-0.99911317), retroMax, ph_main, ISP, ISP*ispscale);
	CreateThrusterGroup (th_retro, 2, THGROUP_RETRO);
	for (int i = 0; i < 2; i++) AddExhaust (th_retro[i], 2, 0.3, 0.1);

	hoverMax[0] = MAX_HOVER_THRUST[modelidx];
	hoverMax[1] = hoverMax[2] = 3.0/4.55*0.5*MAX_HOVER_THRUST[modelidx];
	th_hover[0] = CreateThruster (_V(0,0,3), _V(0,1,0), hoverMax[0], ph_main, ISP, ISP*ispscale);
	th_hover[1] = CreateThruster (_V(-3,0,-4.55), _V(0,1,0), hoverMax[1], ph_main, ISP, ISP*ispscale);
	th_hover[2] = CreateThruster (_V( 3,0,-4.55), _V(0,1,0), hoverMax[2], ph_main, ISP, ISP*ispscale);
	CreateThrusterGroup (th_hover, 3, THGROUP_HOVER);
	static VECTOR3 hoverp[3] = {{0,-1.5,3}, {-3,-1.3,-4.55}, {3,-1.3,-4.55}}, hoverd = {0,1,0};
	for (int i = 0; i < 3; i++) {
		EXHAUSTSPEC es = {th_hover[i], NULL, hoverp+i, &hoverd, 4, 0.4, 0, 0.1, NULL, EXHAUST_CONSTANTPOS|EXHAUST_CONSTANTDIR};
		AddExhaust (&es);
	}

	// chemical RCS on its own tank (the DG's layout)
	THRUSTER_HANDLE r[4], l[4];
	auto rcs = [&](VECTOR3 p, VECTOR3 d, double f) { THRUSTER_HANDLE t = CreateThruster (p, d, f, ph_rcs, ISP); rcsMax[nrcs] = f; th_rcs[nrcs++] = t; return t; };
	r[0] = l[0] = rcs (_V(0,0, 8), _V(0, 1,0), MAX_RCS_THRUST);
	r[1] = l[3] = rcs (_V(0,0,-8), _V(0,-1,0), MAX_RCS_THRUST);
	r[2] = l[2] = rcs (_V(0,0, 8), _V(0,-1,0), MAX_RCS_THRUST);
	r[3] = l[1] = rcs (_V(0,0,-8), _V(0, 1,0), MAX_RCS_THRUST);
	CreateThrusterGroup (r,   2, THGROUP_ATT_PITCHUP);
	CreateThrusterGroup (r+2, 2, THGROUP_ATT_PITCHDOWN);
	CreateThrusterGroup (l,   2, THGROUP_ATT_UP);
	CreateThrusterGroup (l+2, 2, THGROUP_ATT_DOWN);
	AddExhaust (r[0], 0.6,  0.078, _V(-0.816081,-0.616431, 9.594813), _V(0,-1,0));
	AddExhaust (r[0], 0.6,  0.078, _V( 0.816081,-0.616431, 9.594813), _V(0,-1,0));
	AddExhaust (r[1], 0.79, 0.103, _V(-0.120063, 0.409999,-7.357354), _V(0, 1,0));
	AddExhaust (r[1], 0.79, 0.103, _V( 0.120063, 0.409999,-7.357354), _V(0, 1,0));
	AddExhaust (r[2], 0.6,  0.078, _V(-0.816081,-0.35857, 9.594813), _V(0, 1,0));
	AddExhaust (r[2], 0.6,  0.078, _V( 0.816081,-0.35857, 9.594813), _V(0, 1,0));
	AddExhaust (r[3], 0.79, 0.103, _V(-0.120063,-0.409999,-7.357354), _V(0,-1,0));
	AddExhaust (r[3], 0.79, 0.103, _V( 0.120063,-0.409999,-7.357354), _V(0,-1,0));
	r[0] = l[0] = rcs (_V(0,0, 6), _V(-1,0,0), MAX_RCS_THRUST);
	r[1] = l[3] = rcs (_V(0,0,-6), _V( 1,0,0), MAX_RCS_THRUST);
	r[2] = l[2] = rcs (_V(0,0, 6), _V( 1,0,0), MAX_RCS_THRUST);
	r[3] = l[1] = rcs (_V(0,0,-6), _V(-1,0,0), MAX_RCS_THRUST);
	CreateThrusterGroup (r,   2, THGROUP_ATT_YAWLEFT);
	CreateThrusterGroup (r+2, 2, THGROUP_ATT_YAWRIGHT);
	CreateThrusterGroup (l,   2, THGROUP_ATT_LEFT);
	CreateThrusterGroup (l+2, 2, THGROUP_ATT_RIGHT);
	AddExhaust (r[0], 0.6,  0.078, _V( 0.888971,-0.488177, 9.3408), _V( 1,0,0));
	AddExhaust (r[1], 0.94, 0.122, _V(-2.029295, 0.182903,-6.043046), _V(-1,0,0));
	AddExhaust (r[2], 0.6,  0.078, _V(-0.888971,-0.488177, 9.3408), _V(-1,0,0));
	AddExhaust (r[3], 0.94, 0.122, _V( 2.029295, 0.182903,-6.043046), _V( 1,0,0));
	r[0] = rcs (_V( 6,0,0), _V(0, 1,0), MAX_RCS_THRUST);
	r[1] = rcs (_V(-6,0,0), _V(0,-1,0), MAX_RCS_THRUST);
	r[2] = rcs (_V(-6,0,0), _V(0, 1,0), MAX_RCS_THRUST);
	r[3] = rcs (_V( 6,0,0), _V(0,-1,0), MAX_RCS_THRUST);
	CreateThrusterGroup (r,   2, THGROUP_ATT_BANKLEFT);
	CreateThrusterGroup (r+2, 2, THGROUP_ATT_BANKRIGHT);
	AddExhaust (r[0], 1.03, 0.134, _V(-5.121185,-0.073903, 0.375386), _V(0, 1,0));
	AddExhaust (r[1], 1.03, 0.134, _V( 5.121185,-0.654322, 0.375386), _V(0,-1,0));
	AddExhaust (r[2], 1.03, 0.134, _V( 5.121185,-0.073903, 0.375386), _V(0, 1,0));
	AddExhaust (r[3], 1.03, 0.134, _V(-5.121185,-0.654322, 0.375386), _V(0,-1,0));
	l[0] = rcs (_V(0,0,-7), _V(0,0, 1), 2*MAX_RCS_THRUST);
	l[1] = rcs (_V(0,0, 7), _V(0,0,-1), 2*MAX_RCS_THRUST);
	CreateThrusterGroup (l,   1, THGROUP_ATT_FORWARD);
	CreateThrusterGroup (l+1, 1, THGROUP_ATT_BACK);
	AddExhaust (l[0], 0.6, 0.078, _V( 0.0,-0.228914,-7.462329), _V(0,0,-1));
	AddExhaust (l[0], 0.6, 0.078, _V( 0.0, 0.229,   -7.462329), _V(0,0,-1));
	AddExhaust (l[1], 0.6, 0.078, _V(-0.817096,-0.488177, 9.729635), _V(0,0,1));
	AddExhaust (l[1], 0.6, 0.078, _V( 0.817096,-0.488177, 9.729635), _V(0,0,1));

	CreateAirfoil3 (LIFT_VERTICAL, _V(0,0,-0.3), VLiftCoeff, 0, 5, 90, 1.5);
	CreateAirfoil3 (LIFT_HORIZONTAL, _V(0,0,-4), HLiftCoeff, 0, 5, 15, 1.5);
	CreateControlSurface3 (AIRCTRL_ELEVATOR,     1.4, 1.7, _V(   0,0,-7.2), AIRCTRL_AXIS_XPOS, 1.0, anim_elevator);
	CreateControlSurface3 (AIRCTRL_RUDDER,       0.8, 1.7, _V(   0,0,-7.2), AIRCTRL_AXIS_YPOS, 1.0, anim_rudder);
	CreateControlSurface3 (AIRCTRL_AILERON,      0.3, 1.7, _V( 7.5,0,-7.2), AIRCTRL_AXIS_XPOS, 1.0, anim_raileron);
	CreateControlSurface3 (AIRCTRL_AILERON,      0.3, 1.7, _V(-7.5,0,-7.2), AIRCTRL_AXIS_XNEG, 1.0, anim_laileron);
	CreateControlSurface3 (AIRCTRL_ELEVATORTRIM, 0.3, 1.7, _V(   0,0,-7.2), AIRCTRL_AXIS_XPOS, 1.0, anim_elevatortrim);
	CreateVariableDragElement (&door[GEAR].pos, 0.8, _V(0,-1,0));
	CreateVariableDragElement (&door[RCOVER].pos, 0.2, _V(0,-0.5,6.5));
	CreateVariableDragElement (&door[NOSE].pos, 3, _V(0,0,8));
	CreateVariableDragElement (&door[RADIATOR].pos, 1, _V(0,1.5,-4));
	CreateVariableDragElement (&door[BRAKE].pos, 4, _V(0,0,-8));
	SetRotDrag (_V(0.10,0.13,0.04));

	// navigation lights (on while the "lights" load has power)
	static VECTOR3 bpos[5] = {{-8.6,0,-3.3}, {8.6,0,-3.3}, {0,0.5,-7.5}, {-8.9,2.5,-5.4}, {8.9,2.5,-5.4}};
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

	SetMeshVisibilityMode (AddMesh (oapiLoadMeshGlobal ("DG\\deltaglider_ns")), MESHVIS_EXTERNAL | MESHVIS_VC);
	SetCameraOffset (_V(0,1.467,6.782));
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
	for (int i = 0; i < NDOOR; i++) SetAnimation (door[i].anim, door[i].pos);
	gearDownPoints = !(door[GEAR].pos < 1);
	SetTouchdownPoints (gearDownPoints ? tdvtx_geardown : tdvtx_gearup, 13);
	SetNosewheelSteering (gearDownPoints);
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
	if (down != gearDownPoints) {
		gearDownPoints = down;
		SetTouchdownPoints (down ? tdvtx_geardown : tdvtx_gearup, 13);
		SetNosewheelSteering (down);
	}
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
	for (int i = 0; i < 3; i++) SetThrusterMax0 (th_hover[i], hoverMax[i] * share);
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
	MoveDoors (simdt, Powered ("hydraulics"));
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

int DeltaGliderV::clbkGeneric (int msgid, int prm, void *context)
{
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
