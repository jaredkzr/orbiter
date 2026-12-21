// DgvHull.h: written by Utils/VesselKit/DeltaGliderV/blender/dgv_hull_h.py from hinges.json and
// Meshes/DeltaGliderV/dgvb.msh (the hull modelled in Blender). Do not edit by hand: change the hull, export it
// and run the script again (ctest VesselKit.DGVHull checks this file is current).
// Orbiter frame: x right, y up, z forward; metres; origin at the centre of mass.
#pragma once
#include "Orbitersdk.h"

namespace dgvhull {

// ---- mesh groups
const UINT G_Hull = 0;
const UINT G_HullTps = 1;
const UINT G_BayDoorL_a = 2;
const UINT G_BayDoorL_b = 3;
const UINT G_BayDoorR_a = 4;
const UINT G_BayDoorR_b = 5;
const UINT G_BrakeDownL = 6;
const UINT G_BrakeDownR = 7;
const UINT G_BrakeUpL = 8;
const UINT G_BrakeUpR = 9;
const UINT G_CabinLining = 10;
const UINT G_CabinSeats = 11;
const UINT G_CabinShell = 12;
const UINT G_Dark = 13;
const UINT G_DockCollar1 = 14;
const UINT G_DockCollar2 = 15;
const UINT G_DockHatch = 16;
const UINT G_DockRing = 17;
const UINT G_ElevonL = 18;
const UINT G_ElevonR = 19;
const UINT G_GearDoorMainInL = 20;
const UINT G_GearDoorMainInR = 21;
const UINT G_GearDoorMainOutL = 22;
const UINT G_GearDoorMainOutR = 23;
const UINT G_GearDoorNoseL = 24;
const UINT G_GearDoorNoseR = 25;
const UINT G_GearMainL = 26;
const UINT G_GearMainL_tyre = 27;
const UINT G_GearMainR = 28;
const UINT G_GearMainR_tyre = 29;
const UINT G_GearNose = 30;
const UINT G_GearNose_tyre = 31;
const UINT G_Hatch = 32;
const UINT G_HoverDoorAftL_a = 33;
const UINT G_HoverDoorAftL_b = 34;
const UINT G_HoverDoorAftR_a = 35;
const UINT G_HoverDoorAftR_b = 36;
const UINT G_HoverDoorFwd_a = 37;
const UINT G_HoverDoorFwd_b = 38;
const UINT G_Inner = 39;
const UINT G_NoseL = 40;
const UINT G_NoseL_tps = 41;
const UINT G_NoseR = 42;
const UINT G_NoseR_tps = 43;
const UINT G_Radiator1L_a = 44;
const UINT G_Radiator1L_b = 45;
const UINT G_Radiator1R_a = 46;
const UINT G_Radiator1R_b = 47;
const UINT G_Radiator2L_a = 48;
const UINT G_Radiator2L_b = 49;
const UINT G_Radiator2R_a = 50;
const UINT G_Radiator2R_b = 51;
const UINT G_Reactors = 52;
const UINT G_RetroCoverL = 53;
const UINT G_RetroCoverR = 54;
const UINT G_RudderL = 55;
const UINT G_RudderR = 56;
const UINT G_Structure = 57;
const UINT G_Tanks = 58;
const UINT G_Tps2 = 59;
const UINT G_Glass = 60;
const UINT NGROUP = 61;

// ---- hinges: every moving part as the hull models it. A hinge turns its groups by angle [deg] about the
// axis through ref (right-handed in these coordinates) or slides them by shift, as the animation runs
// over [t0, t1]; parent: the index of the hinge in the same list it rides on (-1: none). The mesh is
// stored with every animation at 0.
struct Hinge { bool slide; double t0, t1; VECTOR3 ref, vec; double angle; int parent; const UINT *grp; UINT ngrp; };
struct Anim { const char *name; const Hinge *hinge; int n; double lo, hi; };   // lo, hi: a control surface's range [deg] (0, 0: none)
static const UINT g_bay_0[] = {G_BayDoorL_a, G_BayDoorL_b};
static const UINT g_bay_1[] = {G_BayDoorR_a, G_BayDoorR_b};
static const Hinge h_bay[] = {
	{false, 0.000, 1.000, _V(-1.2500, 1.3054, 0.0000), _V(0.0000, 0.0000, 1.0000), 150.00, -1, g_bay_0, 2},
	{false, 0.000, 1.000, _V(1.2500, 1.3054, 0.0000), _V(0.0000, 0.0000, 1.0000), -150.00, -1, g_bay_1, 2},
};
static const UINT g_brake_0[] = {G_BrakeDownL};
static const UINT g_brake_1[] = {G_BrakeDownR};
static const UINT g_brake_2[] = {G_BrakeUpL};
static const UINT g_brake_3[] = {G_BrakeUpR};
static const Hinge h_brake[] = {
	{false, 0.000, 1.000, _V(-2.6200, -0.5700, -6.0000), _V(1.0000, -0.0000, -0.0000), -40.00, -1, g_brake_0, 1},
	{false, 0.000, 1.000, _V(2.6200, -0.5700, -6.0000), _V(1.0000, 0.0000, 0.0000), -40.00, -1, g_brake_1, 1},
	{false, 0.000, 1.000, _V(-2.6200, -0.4300, -6.0000), _V(1.0000, -0.0000, -0.0000), 40.00, -1, g_brake_2, 1},
	{false, 0.000, 1.000, _V(2.6200, -0.4300, -6.0000), _V(1.0000, 0.0000, 0.0000), 40.00, -1, g_brake_3, 1},
};
static const UINT g_elevonL_0[] = {G_ElevonL};
static const Hinge h_elevonL[] = {
	{false, 0.000, 1.000, _V(-4.8200, -0.5000, -6.0000), _V(1.0000, -0.0000, -0.0000), -30.00, -1, g_elevonL_0, 1},
};
static const UINT g_elevonR_0[] = {G_ElevonR};
static const Hinge h_elevonR[] = {
	{false, 0.000, 1.000, _V(4.8200, -0.5000, -6.0000), _V(1.0000, 0.0000, 0.0000), -30.00, -1, g_elevonR_0, 1},
};
static const UINT g_gear_0[] = {G_GearDoorMainInL};
static const UINT g_gear_1[] = {G_GearDoorMainInR};
static const UINT g_gear_2[] = {G_GearDoorMainOutL};
static const UINT g_gear_3[] = {G_GearDoorMainOutR};
static const UINT g_gear_4[] = {G_GearDoorNoseL};
static const UINT g_gear_5[] = {G_GearDoorNoseR};
static const UINT g_gear_6[] = {G_GearMainL, G_GearMainL_tyre};
static const UINT g_gear_7[] = {G_GearMainR, G_GearMainR_tyre};
static const UINT g_gear_8[] = {G_GearNose, G_GearNose_tyre};
static const UINT g_gear_9[] = {G_GearDoorMainInL};
static const UINT g_gear_10[] = {G_GearDoorMainInR};
static const Hinge h_gear[] = {
	{false, 0.000, 0.300, _V(-0.5500, -1.3700, -0.6000), _V(0.0000, 0.0000, 1.0000), 95.00, -1, g_gear_0, 1},
	{false, 0.000, 0.300, _V(0.5500, -1.3700, -0.6000), _V(0.0000, 0.0000, 1.0000), -95.00, -1, g_gear_1, 1},
	{false, 0.000, 0.300, _V(-3.1500, -0.6973, -0.6000), _V(0.0000, 0.0000, 1.0000), -80.00, -1, g_gear_2, 1},
	{false, 0.000, 0.300, _V(3.1500, -0.6973, -0.6000), _V(0.0000, 0.0000, 1.0000), 80.00, -1, g_gear_3, 1},
	{false, 0.000, 0.300, _V(-0.3300, -1.3216, 6.0000), _V(0.0000, 0.0000, 1.0000), -92.00, -1, g_gear_4, 1},
	{false, 0.000, 0.300, _V(0.3300, -1.3216, 6.0000), _V(0.0000, 0.0000, 1.0000), 92.00, -1, g_gear_5, 1},
	{false, 0.200, 1.000, _V(-3.0000, -0.6800, -0.6000), _V(-0.0000, 0.0000, 1.0000), -84.00, -1, g_gear_6, 2},
	{false, 0.200, 1.000, _V(3.0000, -0.6800, -0.6000), _V(0.0000, 0.0000, 1.0000), 84.00, -1, g_gear_7, 2},
	{false, 0.200, 1.000, _V(0.0000, -0.9500, 7.0000), _V(1.0000, 0.0000, 0.0000), -95.00, -1, g_gear_8, 2},
	{false, 0.800, 1.000, _V(-0.5500, -1.3700, -0.6000), _V(0.0000, 0.0000, 1.0000), -95.00, -1, g_gear_9, 1},
	{false, 0.800, 1.000, _V(0.5500, -1.3700, -0.6000), _V(0.0000, 0.0000, 1.0000), 95.00, -1, g_gear_10, 1},
};
static const UINT g_hatch_0[] = {G_Hatch};
static const Hinge h_hatch[] = {
	{false, 0.000, 1.000, _V(0.0000, 1.7092, 4.3300), _V(1.0000, 0.0000, 0.0000), -110.00, -1, g_hatch_0, 1},
};
static const UINT g_hover_0[] = {G_HoverDoorAftL_a};
static const UINT g_hover_1[] = {G_HoverDoorAftL_b};
static const UINT g_hover_2[] = {G_HoverDoorAftR_a};
static const UINT g_hover_3[] = {G_HoverDoorAftR_b};
static const UINT g_hover_4[] = {G_HoverDoorFwd_a};
static const UINT g_hover_5[] = {G_HoverDoorFwd_b};
static const Hinge h_hover[] = {
	{false, 0.000, 1.000, _V(-0.3900, -1.3321, -2.9000), _V(0.0000, 0.0000, 1.0000), 95.00, -1, g_hover_0, 1},
	{false, 0.000, 1.000, _V(-1.1100, -1.3182, -2.9000), _V(0.0000, 0.0000, 1.0000), -95.00, -1, g_hover_1, 1},
	{false, 0.000, 1.000, _V(1.1100, -1.3182, -2.9000), _V(0.0000, 0.0000, 1.0000), 95.00, -1, g_hover_2, 1},
	{false, 0.000, 1.000, _V(0.3900, -1.3321, -2.9000), _V(0.0000, 0.0000, 1.0000), -95.00, -1, g_hover_3, 1},
	{false, 0.000, 1.000, _V(0.3600, -1.3697, 4.2000), _V(0.0000, 0.0000, 1.0000), 95.00, -1, g_hover_4, 1},
	{false, 0.000, 1.000, _V(-0.3600, -1.3697, 4.2000), _V(0.0000, 0.0000, 1.0000), -95.00, -1, g_hover_5, 1},
};
static const UINT g_nose_0[] = {G_DockCollar1};
static const UINT g_nose_1[] = {G_DockCollar2, G_DockHatch, G_DockRing};
static const UINT g_nose_2[] = {G_NoseL, G_NoseL_tps};
static const UINT g_nose_3[] = {G_NoseR, G_NoseR_tps};
static const Hinge h_nose[] = {
	{true, 0.450, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0000, 0.0000, 0.5500), 0.00, -1, g_nose_0, 1},
	{true, 0.450, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0000, 0.0000, 1.1500), 0.00, -1, g_nose_1, 3},
	{false, 0.000, 0.550, _V(-0.8586, -0.5000, 8.8200), _V(0.0000, 1.0000, 0.0000), -165.00, -1, g_nose_2, 2},
	{false, 0.000, 0.550, _V(0.8586, -0.5000, 8.8200), _V(0.0000, 1.0000, 0.0000), 165.00, -1, g_nose_3, 2},
};
static const UINT g_radiator_0[] = {G_Radiator1L_a, G_Radiator1L_b};
static const UINT g_radiator_1[] = {G_Radiator1R_a, G_Radiator1R_b};
static const UINT g_radiator_2[] = {G_Radiator2L_a, G_Radiator2L_b};
static const UINT g_radiator_3[] = {G_Radiator2R_a, G_Radiator2R_b};
static const Hinge h_radiator[] = {
	{false, 0.000, 1.000, _V(-0.0300, 0.8621, -4.7500), _V(0.0000, 0.2317, 0.9728), -42.00, -1, g_radiator_0, 2},
	{false, 0.000, 1.000, _V(0.0300, 0.8621, -4.7500), _V(0.0000, 0.2317, 0.9728), 42.00, -1, g_radiator_1, 2},
	{false, 0.000, 1.000, _V(-1.0600, 0.8154, -4.7389), _V(0.0000, 0.2317, 0.9728), -180.00, 0, g_radiator_2, 2},
	{false, 0.000, 1.000, _V(1.0600, 0.8154, -4.7389), _V(0.0000, 0.2317, 0.9728), 180.00, 1, g_radiator_3, 2},
};
static const UINT g_retro_0[] = {G_RetroCoverL};
static const UINT g_retro_1[] = {G_RetroCoverR};
static const Hinge h_retro[] = {
	{false, 0.000, 1.000, _V(-0.9681, -0.6882, 7.8993), _V(0.1102, 0.1322, 0.9851), -100.00, -1, g_retro_0, 1},
	{false, 0.000, 1.000, _V(0.9681, -0.6882, 7.8993), _V(-0.1102, 0.1322, 0.9851), 100.00, -1, g_retro_1, 1},
};
static const UINT g_rudderL_0[] = {G_RudderL};
static const Hinge h_rudderL[] = {
	{false, 0.000, 1.000, _V(-8.2000, -0.2200, -6.4150), _V(-0.3286, 0.8583, -0.3940), 25.00, -1, g_rudderL_0, 1},
};
static const UINT g_rudderR_0[] = {G_RudderR};
static const Hinge h_rudderR[] = {
	{false, 0.000, 1.000, _V(8.2000, -0.2200, -6.4150), _V(0.3286, 0.8583, -0.3940), -25.00, -1, g_rudderR_0, 1},
};
static const Anim ANIMS[] = {
	{"bay", h_bay, 2, 0.0, 0.0},
	{"brake", h_brake, 4, 0.0, 0.0},
	{"elevonL", h_elevonL, 1, -30.0, 30.0},
	{"elevonR", h_elevonR, 1, -30.0, 30.0},
	{"gear", h_gear, 11, 0.0, 0.0},
	{"hatch", h_hatch, 1, 0.0, 0.0},
	{"hover", h_hover, 6, 0.0, 0.0},
	{"nose", h_nose, 4, 0.0, 0.0},
	{"radiator", h_radiator, 4, 0.0, 0.0},
	{"retro", h_retro, 2, 0.0, 0.0},
	{"rudderL", h_rudderL, 1, -25.0, 25.0},
	{"rudderR", h_rudderR, 1, -25.0, 25.0},
};
const int NANIM = 12;

// ---- engines (pos: the nozzle exit; jet: the direction the exhaust leaves in)
struct Jet { const char *name; VECTOR3 pos, jet; double r; };
static const Jet MAIN[] = {
	{"MainR", _V(1.9000, -0.0500, -8.4500), _V(0.0000, 0.0000, -1.0000), 0.750},
	{"MainL", _V(-1.9000, -0.0500, -8.4500), _V(0.0000, 0.0000, -1.0000), 0.750},
};
const int NMAIN = 2;
static const Jet HOVER[] = {
	{"HoverFwd", _V(0.0000, -1.3700, 4.2000), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"HoverAftR", _V(0.7500, -1.3320, -2.9000), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"HoverAftL", _V(-0.7500, -1.3320, -2.9000), _V(0.0000, -1.0000, 0.0000), 0.000},
};
const int NHOVER = 3;
static const Jet RETRO[] = {
	{"RetroR", _V(0.8380, -0.7970, 7.8990), _V(0.2490, -0.2000, 0.9480), 0.000},
	{"RetroL", _V(-0.8380, -0.7970, 7.8990), _V(-0.2490, -0.2000, 0.9480), 0.000},
};
const int NRETRO = 2;
static const Jet RCS[] = {
	{"NoseUpR", _V(0.2200, 0.4150, 8.3500), _V(0.0000, 1.0000, 0.0000), 0.000},
	{"NoseUpL", _V(-0.2200, 0.4150, 8.3500), _V(0.0000, 1.0000, 0.0000), 0.000},
	{"NoseDownR", _V(0.2200, -1.0610, 8.3500), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"NoseDownL", _V(-0.2200, -1.0610, 8.3500), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"NoseSideR", _V(0.9290, 0.0070, 7.7500), _V(0.9700, 0.2430, 0.0000), 0.000},
	{"NoseSideL", _V(-0.9290, 0.0070, 7.7500), _V(-0.9700, 0.2430, 0.0000), 0.000},
	{"NoseFwdR", _V(0.4370, 0.4810, 7.9650), _V(0.3000, 0.4500, 0.8410), 0.000},
	{"NoseFwdL", _V(-0.4370, 0.4810, 7.9650), _V(-0.3000, 0.4500, 0.8410), 0.000},
	{"TipUpFR", _V(7.2000, -0.4250, -4.6000), _V(0.0000, 1.0000, 0.0000), 0.000},
	{"TipUpFL", _V(-7.2000, -0.4250, -4.6000), _V(0.0000, 1.0000, 0.0000), 0.000},
	{"TipUpAR", _V(7.2000, -0.4260, -4.9500), _V(0.0000, 1.0000, 0.0000), 0.000},
	{"TipUpAL", _V(-7.2000, -0.4260, -4.9500), _V(0.0000, 1.0000, 0.0000), 0.000},
	{"TipDownFR", _V(7.2000, -0.5710, -4.6000), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"TipDownFL", _V(-7.2000, -0.5710, -4.6000), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"TipDownAR", _V(7.2000, -0.5690, -4.9500), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"TipDownAL", _V(-7.2000, -0.5690, -4.9500), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"TailUpR", _V(3.9000, -0.3770, -5.3000), _V(0.0000, 1.0000, 0.0000), 0.000},
	{"TailUpL", _V(-3.9000, -0.3770, -5.3000), _V(0.0000, 1.0000, 0.0000), 0.000},
	{"TailDownR", _V(3.9000, -0.6140, -5.3000), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"TailDownL", _V(-3.9000, -0.6140, -5.3000), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"TailAftR", _V(0.8000, -0.0500, -6.9000), _V(0.0000, 0.0000, -1.0000), 0.000},
	{"TailAftL", _V(-0.8000, -0.0500, -6.9000), _V(0.0000, 0.0000, -1.0000), 0.000},
	{"TailSideR", _V(2.6920, 0.0610, -6.0000), _V(0.9900, 0.1390, 0.0000), 0.000},
	{"TailSideL", _V(-2.6920, 0.0610, -6.0000), _V(-0.9900, 0.1390, 0.0000), 0.000},
};
const int NRCS = 24;

// ---- docking port (the ring slid out, as the nose animation leaves it at 1) and the pilot's eye
const VECTOR3 DOCK_POS = _V(0.0000, -0.3850, 9.8900), DOCK_DIR = _V(0.0000, 0.0000, 1.0000), DOCK_UP = _V(0.0000, 1.0000, 0.0000);
const VECTOR3 EYE = _V(0.4500, 1.1700, 6.0000);

// ---- touchdown: the wheels (gear down) or the belly (gear up) first, then the hull's outermost points
static const VECTOR3 WHEELS[3] = {_V(0.0000, -3.0700, 7.0000), _V(-3.0000, -3.0700, -0.6000), _V(3.0000, -3.0700, -0.6000)};
static const VECTOR3 BELLY[3] = {_V(0.0000, -1.3700, 4.0560), _V(-1.0430, -1.3610, -2.0330), _V(1.0430, -1.3610, -2.0330)};
static const VECTOR3 HULLPT[] = {
	_V(0.0000, -0.5000, 10.4830),
	_V(-2.6500, -0.0500, -8.4500),
	_V(2.6500, -0.0500, -8.4500),
	_V(9.0870, 1.9850, -6.7860),
	_V(-9.0870, 1.9850, -6.7860),
	_V(9.0590, 1.9960, -7.9200),
	_V(-9.0590, 1.9960, -7.9200),
	_V(8.1390, -0.4430, -5.0260),
	_V(-8.1390, -0.4430, -5.0260),
	_V(8.1420, -0.3250, -4.1660),
	_V(-8.1420, -0.3250, -4.1660),
	_V(0.0000, 1.7200, 4.9440),
	_V(-1.4590, 0.5570, -8.4500),
	_V(1.4590, 0.5570, -8.4500),
	_V(-1.4800, -0.6280, -8.4500),
	_V(1.4800, -0.6280, -8.4500),
};
const int NHULLPT = 16;

// ---- measured from the mesh: the skin's cross-sections [m2] (seen along x, y, z), the principal moments
// of inertia per unit mass [m2] of the hull as a uniform solid (its volume 130.2 m3, centroid [0.002, -0.132, -0.061]),
// the bounding box
const VECTOR3 CROSS_SECTIONS = _V(45.4000, 154.0000, 16.3000);
const VECTOR3 PMI = _V(15.4300, 19.3200, 4.7700);
const VECTOR3 BOX_MIN = _V(-9.0870, -3.0700, -8.4500), BOX_MAX = _V(9.0870, 2.0150, 10.4830);

// ---- navigation lights: on the wing tips, the tail, atop the fins
const VECTOR3 LIGHT_LEFT = _V(-8.2700, -0.2480, -5.1950), LIGHT_RIGHT = _V(8.2700, -0.2480, -5.1950), LIGHT_TAIL = _V(-0.1500, -0.3780, -6.9000);
const VECTOR3 STROBE_LEFT = _V(-9.0130, 2.0150, -6.7860), STROBE_RIGHT = _V(9.0130, 2.0150, -6.7860);

} // namespace dgvhull
