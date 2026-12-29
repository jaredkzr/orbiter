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
const UINT G_BayDoorL_a_mech = 3;
const UINT G_BayDoorL_b = 4;
const UINT G_BayDoorL_b_mech = 5;
const UINT G_BayDoorR_a = 6;
const UINT G_BayDoorR_a_mech = 7;
const UINT G_BayDoorR_b = 8;
const UINT G_BayDoorR_b_mech = 9;
const UINT G_BayTub = 10;
const UINT G_BellL = 11;
const UINT G_BellR = 12;
const UINT G_BrakeDownJack1L_cyl = 13;
const UINT G_BrakeDownJack1L_rod = 14;
const UINT G_BrakeDownJack1R_cyl = 15;
const UINT G_BrakeDownJack1R_rod = 16;
const UINT G_BrakeDownJack2L_cyl = 17;
const UINT G_BrakeDownJack2L_rod = 18;
const UINT G_BrakeDownJack2R_cyl = 19;
const UINT G_BrakeDownJack2R_rod = 20;
const UINT G_BrakeDownL = 21;
const UINT G_BrakeDownL_mech = 22;
const UINT G_BrakeDownR = 23;
const UINT G_BrakeDownR_mech = 24;
const UINT G_BrakeUpJack1L_cyl = 25;
const UINT G_BrakeUpJack1L_rod = 26;
const UINT G_BrakeUpJack1R_cyl = 27;
const UINT G_BrakeUpJack1R_rod = 28;
const UINT G_BrakeUpJack2L_cyl = 29;
const UINT G_BrakeUpJack2L_rod = 30;
const UINT G_BrakeUpJack2R_cyl = 31;
const UINT G_BrakeUpJack2R_rod = 32;
const UINT G_BrakeUpL = 33;
const UINT G_BrakeUpL_mech = 34;
const UINT G_BrakeUpR = 35;
const UINT G_BrakeUpR_mech = 36;
const UINT G_CabinLining = 37;
const UINT G_CabinMech = 38;
const UINT G_CabinSeats = 39;
const UINT G_CabinShell = 40;
const UINT G_Console = 41;
const UINT G_Dark = 42;
const UINT G_DockCollar1 = 43;
const UINT G_DockCollar2 = 44;
const UINT G_DockMech = 45;
const UINT G_DockPetal1 = 46;
const UINT G_DockPetal2 = 47;
const UINT G_DockPetal3 = 48;
const UINT G_DockPetal4 = 49;
const UINT G_DockPetal5 = 50;
const UINT G_DockPetal6 = 51;
const UINT G_DockPetal7 = 52;
const UINT G_DockPetal8 = 53;
const UINT G_DockRing = 54;
const UINT G_ElevonL = 55;
const UINT G_ElevonR = 56;
const UINT G_GearDoorMainInL = 57;
const UINT G_GearDoorMainInL_mech = 58;
const UINT G_GearDoorMainInR = 59;
const UINT G_GearDoorMainInR_mech = 60;
const UINT G_GearDoorMainOutL = 61;
const UINT G_GearDoorMainOutL_mech = 62;
const UINT G_GearDoorMainOutR = 63;
const UINT G_GearDoorMainOutR_mech = 64;
const UINT G_GearDoorNoseL = 65;
const UINT G_GearDoorNoseL_mech = 66;
const UINT G_GearDoorNoseR = 67;
const UINT G_GearDoorNoseR_mech = 68;
const UINT G_GearMainL = 69;
const UINT G_GearMainL_linkL = 70;
const UINT G_GearMainL_linkU = 71;
const UINT G_GearMainL_piston = 72;
const UINT G_GearMainL_tyre = 73;
const UINT G_GearMainL_wheel = 74;
const UINT G_GearMainR = 75;
const UINT G_GearMainR_linkL = 76;
const UINT G_GearMainR_linkU = 77;
const UINT G_GearMainR_piston = 78;
const UINT G_GearMainR_tyre = 79;
const UINT G_GearMainR_wheel = 80;
const UINT G_GearNose = 81;
const UINT G_GearNose_linkL = 82;
const UINT G_GearNose_linkU = 83;
const UINT G_GearNose_piston = 84;
const UINT G_GearNose_tyre = 85;
const UINT G_GearNose_wheel = 86;
const UINT G_Hatch = 87;
const UINT G_Hatch_mech = 88;
const UINT G_HoverDoorAftL_a = 89;
const UINT G_HoverDoorAftL_a_mech = 90;
const UINT G_HoverDoorAftL_b = 91;
const UINT G_HoverDoorAftL_b_mech = 92;
const UINT G_HoverDoorAftR_a = 93;
const UINT G_HoverDoorAftR_a_mech = 94;
const UINT G_HoverDoorAftR_b = 95;
const UINT G_HoverDoorAftR_b_mech = 96;
const UINT G_HoverDoorFwd_a = 97;
const UINT G_HoverDoorFwd_a_mech = 98;
const UINT G_HoverDoorFwd_b = 99;
const UINT G_HoverDoorFwd_b_mech = 100;
const UINT G_Inner = 101;
const UINT G_LampArea = 102;
const UINT G_LampBay = 103;
const UINT G_LampCabin = 104;
const UINT G_LampDock = 105;
const UINT G_LampFlood = 106;
const UINT G_LampLand = 107;
const UINT G_LampWell = 108;
const UINT G_MainBraceL_lo = 109;
const UINT G_MainBraceL_up = 110;
const UINT G_MainBraceR_lo = 111;
const UINT G_MainBraceR_up = 112;
const UINT G_MainDoorInJackL_cyl = 113;
const UINT G_MainDoorInJackL_rod = 114;
const UINT G_MainDoorInJackR_cyl = 115;
const UINT G_MainDoorInJackR_rod = 116;
const UINT G_MainDoorOutJackL_cyl = 117;
const UINT G_MainDoorOutJackL_rod = 118;
const UINT G_MainDoorOutJackR_cyl = 119;
const UINT G_MainDoorOutJackR_rod = 120;
const UINT G_MainGearJackL_cyl = 121;
const UINT G_MainGearJackL_rod = 122;
const UINT G_MainGearJackR_cyl = 123;
const UINT G_MainGearJackR_rod = 124;
const UINT G_MechAft = 125;
const UINT G_MechBay = 126;
const UINT G_MechBellL = 127;
const UINT G_MechBellR = 128;
const UINT G_MechFwd = 129;
const UINT G_MechNose = 130;
const UINT G_NoseBraceL_lo = 131;
const UINT G_NoseBraceL_up = 132;
const UINT G_NoseBraceR_lo = 133;
const UINT G_NoseBraceR_up = 134;
const UINT G_NoseDoorJackL_cyl = 135;
const UINT G_NoseDoorJackL_rod = 136;
const UINT G_NoseDoorJackR_cyl = 137;
const UINT G_NoseDoorJackR_rod = 138;
const UINT G_NoseGearJack_cyl = 139;
const UINT G_NoseGearJack_rod = 140;
const UINT G_NoseL = 141;
const UINT G_NoseL_mech = 142;
const UINT G_NoseL_tps = 143;
const UINT G_NoseLinkL_lo = 144;
const UINT G_NoseLinkL_up = 145;
const UINT G_NoseLinkR_lo = 146;
const UINT G_NoseLinkR_up = 147;
const UINT G_NoseR = 148;
const UINT G_NoseR_mech = 149;
const UINT G_NoseR_tps = 150;
const UINT G_Radiator1L_a = 151;
const UINT G_Radiator1L_a_mech = 152;
const UINT G_Radiator1L_b = 153;
const UINT G_Radiator1L_b_mech = 154;
const UINT G_Radiator1R_a = 155;
const UINT G_Radiator1R_a_mech = 156;
const UINT G_Radiator1R_b = 157;
const UINT G_Radiator1R_b_mech = 158;
const UINT G_Radiator2L_a = 159;
const UINT G_Radiator2L_a_mech = 160;
const UINT G_Radiator2L_b = 161;
const UINT G_Radiator2L_b_mech = 162;
const UINT G_Radiator2R_a = 163;
const UINT G_Radiator2R_a_mech = 164;
const UINT G_Radiator2R_b = 165;
const UINT G_Radiator2R_b_mech = 166;
const UINT G_Reactors = 167;
const UINT G_RetroCoverL = 168;
const UINT G_RetroCoverL_mech = 169;
const UINT G_RetroCoverR = 170;
const UINT G_RetroCoverR_mech = 171;
const UINT G_RudderL = 172;
const UINT G_RudderR = 173;
const UINT G_Structure = 174;
const UINT G_Tanks = 175;
const UINT G_ThroatL = 176;
const UINT G_ThroatR = 177;
const UINT G_Tps2 = 178;
const UINT G_Glass = 179;
const UINT NGROUP = 180;

// ---- hinges: every moving part as the hull models it. A hinge turns its groups by angle [deg] about the
// axis through ref (right-handed in these coordinates) or slides them by shift, as the animation runs
// over [t0, t1]; parent: the index of the hinge in the same list it rides on (-1: none). The mesh is
// stored with every animation at 0.
struct Hinge { bool slide; double t0, t1; VECTOR3 ref, vec; double angle; int parent; const UINT *grp; UINT ngrp; };
struct Anim { const char *name; const Hinge *hinge; int n; double lo, hi; };   // lo, hi: a control surface's range [deg] (0, 0: none)
static const UINT g_bay_0[] = {G_BayDoorL_a, G_BayDoorL_a_mech, G_BayDoorL_b, G_BayDoorL_b_mech};
static const UINT g_bay_1[] = {G_BayDoorR_a, G_BayDoorR_a_mech, G_BayDoorR_b, G_BayDoorR_b_mech};
static const Hinge h_bay[] = {
	{false, 0.000, 1.000, _V(-1.2500, 1.3054, 0.0000), _V(0.0000, 0.0000, 1.0000), 150.000, -1, g_bay_0, 4},
	{false, 0.000, 1.000, _V(1.2500, 1.3054, 0.0000), _V(0.0000, 0.0000, 1.0000), -150.000, -1, g_bay_1, 4},
};
static const UINT g_brake_0[] = {G_BrakeDownL, G_BrakeDownL_mech};
static const UINT g_brake_1[] = {G_BrakeDownR, G_BrakeDownR_mech};
static const UINT g_brake_2[] = {G_BrakeUpL, G_BrakeUpL_mech};
static const UINT g_brake_3[] = {G_BrakeUpR, G_BrakeUpR_mech};
static const UINT g_brake_none[] = {0};
static const UINT g_brake_6[] = {G_BrakeDownJack1L_cyl};
static const UINT g_brake_9[] = {G_BrakeDownJack1L_rod};
static const UINT g_brake_12[] = {G_BrakeDownJack1R_cyl};
static const UINT g_brake_15[] = {G_BrakeDownJack1R_rod};
static const UINT g_brake_18[] = {G_BrakeDownJack2L_cyl};
static const UINT g_brake_21[] = {G_BrakeDownJack2L_rod};
static const UINT g_brake_24[] = {G_BrakeDownJack2R_cyl};
static const UINT g_brake_27[] = {G_BrakeDownJack2R_rod};
static const UINT g_brake_30[] = {G_BrakeUpJack1L_cyl};
static const UINT g_brake_33[] = {G_BrakeUpJack1L_rod};
static const UINT g_brake_36[] = {G_BrakeUpJack1R_cyl};
static const UINT g_brake_39[] = {G_BrakeUpJack1R_rod};
static const UINT g_brake_42[] = {G_BrakeUpJack2L_cyl};
static const UINT g_brake_45[] = {G_BrakeUpJack2L_rod};
static const UINT g_brake_48[] = {G_BrakeUpJack2R_cyl};
static const UINT g_brake_51[] = {G_BrakeUpJack2R_rod};
static const Hinge h_brake[] = {
	{false, 0.000, 1.000, _V(-2.6200, -0.5700, -6.0000), _V(1.0000, -0.0000, -0.0000), -40.000, -1, g_brake_0, 2},
	{false, 0.000, 1.000, _V(2.6200, -0.5700, -6.0000), _V(1.0000, 0.0000, 0.0000), -40.000, -1, g_brake_1, 2},
	{false, 0.000, 1.000, _V(-2.6200, -0.4300, -6.0000), _V(1.0000, -0.0000, -0.0000), 40.000, -1, g_brake_2, 2},
	{false, 0.000, 1.000, _V(2.6200, -0.4300, -6.0000), _V(1.0000, 0.0000, 0.0000), 40.000, -1, g_brake_3, 2},
	{false, 0.000, 0.333, _V(-3.0500, -0.4650, -6.0020), _V(1.0000, -0.0000, -0.0000), -12.348, -1, g_brake_none, 0},
	{false, 0.333, 0.667, _V(-3.0500, -0.4650, -6.0020), _V(1.0000, -0.0000, -0.0000), -11.453, 4, g_brake_none, 0},
	{false, 0.667, 1.000, _V(-3.0500, -0.4650, -6.0020), _V(1.0000, -0.0000, -0.0000), -10.802, 5, g_brake_6, 1},
	{true, 0.000, 0.333, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0023, -0.0239), 0.000, 6, g_brake_none, 0},
	{true, 0.333, 0.667, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0022, -0.0224), 0.000, 7, g_brake_none, 0},
	{true, 0.667, 1.000, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0020, -0.0202), 0.000, 8, g_brake_9, 1},
	{false, 0.000, 0.333, _V(3.0500, -0.4650, -6.0020), _V(1.0000, 0.0000, 0.0000), -12.348, -1, g_brake_none, 0},
	{false, 0.333, 0.667, _V(3.0500, -0.4650, -6.0020), _V(1.0000, 0.0000, 0.0000), -11.453, 10, g_brake_none, 0},
	{false, 0.667, 1.000, _V(3.0500, -0.4650, -6.0020), _V(1.0000, 0.0000, 0.0000), -10.802, 11, g_brake_12, 1},
	{true, 0.000, 0.333, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0023, -0.0239), 0.000, 12, g_brake_none, 0},
	{true, 0.333, 0.667, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0022, -0.0224), 0.000, 13, g_brake_none, 0},
	{true, 0.667, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0020, -0.0202), 0.000, 14, g_brake_15, 1},
	{false, 0.000, 0.333, _V(-4.2100, -0.4650, -6.0020), _V(1.0000, -0.0000, -0.0000), -12.348, -1, g_brake_none, 0},
	{false, 0.333, 0.667, _V(-4.2100, -0.4650, -6.0020), _V(1.0000, -0.0000, -0.0000), -11.453, 16, g_brake_none, 0},
	{false, 0.667, 1.000, _V(-4.2100, -0.4650, -6.0020), _V(1.0000, -0.0000, -0.0000), -10.802, 17, g_brake_18, 1},
	{true, 0.000, 0.333, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0023, -0.0239), 0.000, 18, g_brake_none, 0},
	{true, 0.333, 0.667, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0022, -0.0224), 0.000, 19, g_brake_none, 0},
	{true, 0.667, 1.000, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0020, -0.0202), 0.000, 20, g_brake_21, 1},
	{false, 0.000, 0.333, _V(4.2100, -0.4650, -6.0020), _V(1.0000, 0.0000, 0.0000), -12.348, -1, g_brake_none, 0},
	{false, 0.333, 0.667, _V(4.2100, -0.4650, -6.0020), _V(1.0000, 0.0000, 0.0000), -11.453, 22, g_brake_none, 0},
	{false, 0.667, 1.000, _V(4.2100, -0.4650, -6.0020), _V(1.0000, 0.0000, 0.0000), -10.802, 23, g_brake_24, 1},
	{true, 0.000, 0.333, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0023, -0.0239), 0.000, 24, g_brake_none, 0},
	{true, 0.333, 0.667, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0022, -0.0224), 0.000, 25, g_brake_none, 0},
	{true, 0.667, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0020, -0.0202), 0.000, 26, g_brake_27, 1},
	{false, 0.000, 0.333, _V(-3.1900, -0.5350, -6.0020), _V(1.0000, -0.0000, -0.0000), 12.348, -1, g_brake_none, 0},
	{false, 0.333, 0.667, _V(-3.1900, -0.5350, -6.0020), _V(1.0000, -0.0000, -0.0000), 11.453, 28, g_brake_none, 0},
	{false, 0.667, 1.000, _V(-3.1900, -0.5350, -6.0020), _V(1.0000, -0.0000, -0.0000), 10.802, 29, g_brake_30, 1},
	{true, 0.000, 0.333, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, 0.0023, -0.0239), 0.000, 30, g_brake_none, 0},
	{true, 0.333, 0.667, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, 0.0022, -0.0224), 0.000, 31, g_brake_none, 0},
	{true, 0.667, 1.000, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, 0.0020, -0.0202), 0.000, 32, g_brake_33, 1},
	{false, 0.000, 0.333, _V(3.1900, -0.5350, -6.0020), _V(1.0000, 0.0000, 0.0000), 12.348, -1, g_brake_none, 0},
	{false, 0.333, 0.667, _V(3.1900, -0.5350, -6.0020), _V(1.0000, 0.0000, 0.0000), 11.453, 34, g_brake_none, 0},
	{false, 0.667, 1.000, _V(3.1900, -0.5350, -6.0020), _V(1.0000, 0.0000, 0.0000), 10.802, 35, g_brake_36, 1},
	{true, 0.000, 0.333, _V(0.0000, 0.0000, 0.0000), _V(0.0000, 0.0023, -0.0239), 0.000, 36, g_brake_none, 0},
	{true, 0.333, 0.667, _V(0.0000, 0.0000, 0.0000), _V(0.0000, 0.0022, -0.0224), 0.000, 37, g_brake_none, 0},
	{true, 0.667, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0000, 0.0020, -0.0202), 0.000, 38, g_brake_39, 1},
	{false, 0.000, 0.333, _V(-4.3500, -0.5350, -6.0020), _V(1.0000, -0.0000, -0.0000), 12.348, -1, g_brake_none, 0},
	{false, 0.333, 0.667, _V(-4.3500, -0.5350, -6.0020), _V(1.0000, -0.0000, -0.0000), 11.453, 40, g_brake_none, 0},
	{false, 0.667, 1.000, _V(-4.3500, -0.5350, -6.0020), _V(1.0000, -0.0000, -0.0000), 10.802, 41, g_brake_42, 1},
	{true, 0.000, 0.333, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, 0.0023, -0.0239), 0.000, 42, g_brake_none, 0},
	{true, 0.333, 0.667, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, 0.0022, -0.0224), 0.000, 43, g_brake_none, 0},
	{true, 0.667, 1.000, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, 0.0020, -0.0202), 0.000, 44, g_brake_45, 1},
	{false, 0.000, 0.333, _V(4.3500, -0.5350, -6.0020), _V(1.0000, 0.0000, 0.0000), 12.348, -1, g_brake_none, 0},
	{false, 0.333, 0.667, _V(4.3500, -0.5350, -6.0020), _V(1.0000, 0.0000, 0.0000), 11.453, 46, g_brake_none, 0},
	{false, 0.667, 1.000, _V(4.3500, -0.5350, -6.0020), _V(1.0000, 0.0000, 0.0000), 10.802, 47, g_brake_48, 1},
	{true, 0.000, 0.333, _V(0.0000, 0.0000, 0.0000), _V(0.0000, 0.0023, -0.0239), 0.000, 48, g_brake_none, 0},
	{true, 0.333, 0.667, _V(0.0000, 0.0000, 0.0000), _V(0.0000, 0.0022, -0.0224), 0.000, 49, g_brake_none, 0},
	{true, 0.667, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0000, 0.0020, -0.0202), 0.000, 50, g_brake_51, 1},
};
static const UINT g_elevonL_0[] = {G_ElevonL};
static const Hinge h_elevonL[] = {
	{false, 0.000, 1.000, _V(-4.8200, -0.5000, -6.0000), _V(1.0000, -0.0000, -0.0000), -30.000, -1, g_elevonL_0, 1},
};
static const UINT g_elevonR_0[] = {G_ElevonR};
static const Hinge h_elevonR[] = {
	{false, 0.000, 1.000, _V(4.8200, -0.5000, -6.0000), _V(1.0000, 0.0000, 0.0000), -30.000, -1, g_elevonR_0, 1},
};
static const UINT g_gear_0[] = {G_GearDoorMainInL, G_GearDoorMainInL_mech};
static const UINT g_gear_1[] = {G_GearDoorMainInR, G_GearDoorMainInR_mech};
static const UINT g_gear_2[] = {G_GearDoorMainOutL, G_GearDoorMainOutL_mech};
static const UINT g_gear_3[] = {G_GearDoorMainOutR, G_GearDoorMainOutR_mech};
static const UINT g_gear_4[] = {G_GearDoorNoseL, G_GearDoorNoseL_mech};
static const UINT g_gear_5[] = {G_GearDoorNoseR, G_GearDoorNoseR_mech};
static const UINT g_gear_6[] = {G_GearMainL, G_GearMainL_linkL, G_GearMainL_linkU, G_GearMainL_piston, G_GearMainL_tyre, G_GearMainL_wheel};
static const UINT g_gear_7[] = {G_GearMainR, G_GearMainR_linkL, G_GearMainR_linkU, G_GearMainR_piston, G_GearMainR_tyre, G_GearMainR_wheel};
static const UINT g_gear_8[] = {G_GearNose, G_GearNose_linkL, G_GearNose_linkU, G_GearNose_piston, G_GearNose_tyre, G_GearNose_wheel, G_LampLand};
static const UINT g_gear_9[] = {G_GearDoorMainInL, G_GearDoorMainInL_mech};
static const UINT g_gear_10[] = {G_GearDoorMainInR, G_GearDoorMainInR_mech};
static const UINT g_gear_none[] = {0};
static const UINT g_gear_28[] = {G_MainBraceL_up};
static const UINT g_gear_46[] = {G_MainBraceL_lo};
static const UINT g_gear_64[] = {G_MainBraceR_up};
static const UINT g_gear_82[] = {G_MainBraceR_lo};
static const UINT g_gear_103[] = {G_MainDoorInJackL_cyl};
static const UINT g_gear_124[] = {G_MainDoorInJackL_rod};
static const UINT g_gear_145[] = {G_MainDoorInJackR_cyl};
static const UINT g_gear_166[] = {G_MainDoorInJackR_rod};
static const UINT g_gear_177[] = {G_MainDoorOutJackL_cyl};
static const UINT g_gear_188[] = {G_MainDoorOutJackL_rod};
static const UINT g_gear_199[] = {G_MainDoorOutJackR_cyl};
static const UINT g_gear_210[] = {G_MainDoorOutJackR_rod};
static const UINT g_gear_216[] = {G_MainGearJackL_cyl};
static const UINT g_gear_222[] = {G_MainGearJackL_rod};
static const UINT g_gear_228[] = {G_MainGearJackR_cyl};
static const UINT g_gear_234[] = {G_MainGearJackR_rod};
static const UINT g_gear_249[] = {G_NoseBraceL_up};
static const UINT g_gear_264[] = {G_NoseBraceL_lo};
static const UINT g_gear_279[] = {G_NoseBraceR_up};
static const UINT g_gear_294[] = {G_NoseBraceR_lo};
static const UINT g_gear_300[] = {G_NoseDoorJackL_cyl};
static const UINT g_gear_306[] = {G_NoseDoorJackL_rod};
static const UINT g_gear_312[] = {G_NoseDoorJackR_cyl};
static const UINT g_gear_318[] = {G_NoseDoorJackR_rod};
static const UINT g_gear_327[] = {G_NoseGearJack_cyl};
static const UINT g_gear_336[] = {G_NoseGearJack_rod};
static const Hinge h_gear[] = {
	{false, 0.000, 0.300, _V(-0.5500, -1.3700, -0.6000), _V(0.0000, 0.0000, 1.0000), 95.000, -1, g_gear_0, 2},
	{false, 0.000, 0.300, _V(0.5500, -1.3700, -0.6000), _V(0.0000, 0.0000, 1.0000), -95.000, -1, g_gear_1, 2},
	{false, 0.000, 0.300, _V(-3.1500, -0.6973, -0.6000), _V(0.0000, 0.0000, 1.0000), -80.000, -1, g_gear_2, 2},
	{false, 0.000, 0.300, _V(3.1500, -0.6973, -0.6000), _V(0.0000, 0.0000, 1.0000), 80.000, -1, g_gear_3, 2},
	{false, 0.000, 0.300, _V(-0.3300, -1.3216, 6.0000), _V(0.0000, 0.0000, 1.0000), -92.000, -1, g_gear_4, 2},
	{false, 0.000, 0.300, _V(0.3300, -1.3216, 6.0000), _V(0.0000, 0.0000, 1.0000), 92.000, -1, g_gear_5, 2},
	{false, 0.200, 1.000, _V(-3.0000, -0.6800, -0.6000), _V(-0.0000, 0.0000, 1.0000), -84.000, -1, g_gear_6, 6},
	{false, 0.200, 1.000, _V(3.0000, -0.6800, -0.6000), _V(0.0000, 0.0000, 1.0000), 84.000, -1, g_gear_7, 6},
	{false, 0.200, 1.000, _V(0.0000, -0.9500, 7.0000), _V(1.0000, 0.0000, 0.0000), -95.000, -1, g_gear_8, 7},
	{false, 0.800, 1.000, _V(-0.5500, -1.3700, -0.6000), _V(0.0000, 0.0000, 1.0000), -95.000, -1, g_gear_9, 2},
	{false, 0.800, 1.000, _V(0.5500, -1.3700, -0.6000), _V(0.0000, 0.0000, 1.0000), 95.000, -1, g_gear_10, 2},
	{false, 0.200, 0.244, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 2.766, -1, g_gear_none, 0},
	{false, 0.244, 0.289, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 4.398, 11, g_gear_none, 0},
	{false, 0.289, 0.333, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 4.951, 12, g_gear_none, 0},
	{false, 0.333, 0.378, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 5.217, 13, g_gear_none, 0},
	{false, 0.378, 0.422, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 5.377, 14, g_gear_none, 0},
	{false, 0.422, 0.467, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 5.495, 15, g_gear_none, 0},
	{false, 0.467, 0.511, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 5.593, 16, g_gear_none, 0},
	{false, 0.511, 0.556, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 5.689, 17, g_gear_none, 0},
	{false, 0.556, 0.600, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 5.787, 18, g_gear_none, 0},
	{false, 0.600, 0.644, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 5.899, 19, g_gear_none, 0},
	{false, 0.644, 0.689, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 6.029, 20, g_gear_none, 0},
	{false, 0.689, 0.733, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 6.189, 21, g_gear_none, 0},
	{false, 0.733, 0.778, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 6.395, 22, g_gear_none, 0},
	{false, 0.778, 0.822, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 6.672, 23, g_gear_none, 0},
	{false, 0.822, 0.867, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 7.065, 24, g_gear_none, 0},
	{false, 0.867, 0.911, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 7.684, 25, g_gear_none, 0},
	{false, 0.911, 0.956, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 8.838, 26, g_gear_none, 0},
	{false, 0.956, 1.000, _V(-2.3720, -0.6040, -0.7150), _V(0.0000, -0.0000, -1.0000), 12.378, 27, g_gear_28, 1},
	{false, 0.200, 0.244, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -6.476, 28, g_gear_none, 0},
	{false, 0.244, 0.289, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -6.518, 29, g_gear_none, 0},
	{false, 0.289, 0.333, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -6.559, 30, g_gear_none, 0},
	{false, 0.333, 0.378, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -6.611, 31, g_gear_none, 0},
	{false, 0.378, 0.422, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -6.676, 32, g_gear_none, 0},
	{false, 0.422, 0.467, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -6.755, 33, g_gear_none, 0},
	{false, 0.467, 0.511, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -6.854, 34, g_gear_none, 0},
	{false, 0.511, 0.556, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -6.975, 35, g_gear_none, 0},
	{false, 0.556, 0.600, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -7.125, 36, g_gear_none, 0},
	{false, 0.600, 0.644, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -7.311, 37, g_gear_none, 0},
	{false, 0.644, 0.689, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -7.546, 38, g_gear_none, 0},
	{false, 0.689, 0.733, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -7.846, 39, g_gear_none, 0},
	{false, 0.733, 0.778, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -8.240, 40, g_gear_none, 0},
	{false, 0.778, 0.822, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -8.778, 41, g_gear_none, 0},
	{false, 0.822, 0.867, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -9.556, 42, g_gear_none, 0},
	{false, 0.867, 0.911, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -10.784, 43, g_gear_none, 0},
	{false, 0.911, 0.956, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -13.085, 44, g_gear_none, 0},
	{false, 0.956, 1.000, _V(-1.9246, -0.6684, -0.7150), _V(0.0000, -0.0000, -1.0000), -20.159, 45, g_gear_46, 1},
	{false, 0.200, 0.244, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 2.766, -1, g_gear_none, 0},
	{false, 0.244, 0.289, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 4.398, 47, g_gear_none, 0},
	{false, 0.289, 0.333, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 4.951, 48, g_gear_none, 0},
	{false, 0.333, 0.378, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 5.217, 49, g_gear_none, 0},
	{false, 0.378, 0.422, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 5.377, 50, g_gear_none, 0},
	{false, 0.422, 0.467, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 5.495, 51, g_gear_none, 0},
	{false, 0.467, 0.511, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 5.593, 52, g_gear_none, 0},
	{false, 0.511, 0.556, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 5.689, 53, g_gear_none, 0},
	{false, 0.556, 0.600, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 5.787, 54, g_gear_none, 0},
	{false, 0.600, 0.644, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 5.899, 55, g_gear_none, 0},
	{false, 0.644, 0.689, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 6.029, 56, g_gear_none, 0},
	{false, 0.689, 0.733, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 6.189, 57, g_gear_none, 0},
	{false, 0.733, 0.778, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 6.395, 58, g_gear_none, 0},
	{false, 0.778, 0.822, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 6.672, 59, g_gear_none, 0},
	{false, 0.822, 0.867, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 7.065, 60, g_gear_none, 0},
	{false, 0.867, 0.911, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 7.684, 61, g_gear_none, 0},
	{false, 0.911, 0.956, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 8.838, 62, g_gear_none, 0},
	{false, 0.956, 1.000, _V(2.3720, -0.6040, -0.7150), _V(0.0000, 0.0000, 1.0000), 12.378, 63, g_gear_64, 1},
	{false, 0.200, 0.244, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -6.476, 64, g_gear_none, 0},
	{false, 0.244, 0.289, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -6.518, 65, g_gear_none, 0},
	{false, 0.289, 0.333, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -6.559, 66, g_gear_none, 0},
	{false, 0.333, 0.378, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -6.611, 67, g_gear_none, 0},
	{false, 0.378, 0.422, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -6.676, 68, g_gear_none, 0},
	{false, 0.422, 0.467, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -6.755, 69, g_gear_none, 0},
	{false, 0.467, 0.511, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -6.854, 70, g_gear_none, 0},
	{false, 0.511, 0.556, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -6.975, 71, g_gear_none, 0},
	{false, 0.556, 0.600, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -7.125, 72, g_gear_none, 0},
	{false, 0.600, 0.644, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -7.311, 73, g_gear_none, 0},
	{false, 0.644, 0.689, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -7.546, 74, g_gear_none, 0},
	{false, 0.689, 0.733, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -7.846, 75, g_gear_none, 0},
	{false, 0.733, 0.778, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -8.240, 76, g_gear_none, 0},
	{false, 0.778, 0.822, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -8.778, 77, g_gear_none, 0},
	{false, 0.822, 0.867, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -9.556, 78, g_gear_none, 0},
	{false, 0.867, 0.911, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -10.784, 79, g_gear_none, 0},
	{false, 0.911, 0.956, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -13.085, 80, g_gear_none, 0},
	{false, 0.956, 1.000, _V(1.9246, -0.6684, -0.7150), _V(0.0000, 0.0000, 1.0000), -20.159, 81, g_gear_82, 1},
	{false, 0.000, 0.043, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), -1.238, -1, g_gear_none, 0},
	{false, 0.043, 0.086, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), -2.251, 83, g_gear_none, 0},
	{false, 0.086, 0.129, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), -2.956, 84, g_gear_none, 0},
	{false, 0.129, 0.171, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), -3.450, 85, g_gear_none, 0},
	{false, 0.171, 0.214, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), -3.795, 86, g_gear_none, 0},
	{false, 0.214, 0.257, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), -4.031, 87, g_gear_none, 0},
	{false, 0.257, 0.300, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), -4.180, 88, g_gear_none, 0},
	{false, 0.300, 0.371, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 0.000, 89, g_gear_none, 0},
	{false, 0.371, 0.443, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 0.000, 90, g_gear_none, 0},
	{false, 0.443, 0.514, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 0.000, 91, g_gear_none, 0},
	{false, 0.514, 0.586, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 0.000, 92, g_gear_none, 0},
	{false, 0.586, 0.657, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 0.000, 93, g_gear_none, 0},
	{false, 0.657, 0.729, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 0.000, 94, g_gear_none, 0},
	{false, 0.729, 0.800, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 0.000, 95, g_gear_none, 0},
	{false, 0.800, 0.829, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 4.180, 96, g_gear_none, 0},
	{false, 0.829, 0.857, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 4.031, 97, g_gear_none, 0},
	{false, 0.857, 0.886, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 3.795, 98, g_gear_none, 0},
	{false, 0.886, 0.914, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 3.450, 99, g_gear_none, 0},
	{false, 0.914, 0.943, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 2.956, 100, g_gear_none, 0},
	{false, 0.943, 0.971, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 2.251, 101, g_gear_none, 0},
	{false, 0.971, 1.000, _V(-0.6120, -0.6450, -0.2050), _V(0.0000, -0.0000, -1.0000), 1.238, 102, g_gear_103, 1},
	{true, 0.000, 0.043, _V(0.0000, 0.0000, 0.0000), _V(-0.0297, -0.0718, 0.0000), 0.000, 103, g_gear_none, 0},
	{true, 0.043, 0.086, _V(0.0000, 0.0000, 0.0000), _V(-0.0278, -0.0674, 0.0000), 0.000, 104, g_gear_none, 0},
	{true, 0.086, 0.129, _V(0.0000, 0.0000, 0.0000), _V(-0.0251, -0.0607, 0.0000), 0.000, 105, g_gear_none, 0},
	{true, 0.129, 0.171, _V(0.0000, 0.0000, 0.0000), _V(-0.0216, -0.0523, 0.0000), 0.000, 106, g_gear_none, 0},
	{true, 0.171, 0.214, _V(0.0000, 0.0000, 0.0000), _V(-0.0176, -0.0427, 0.0000), 0.000, 107, g_gear_none, 0},
	{true, 0.214, 0.257, _V(0.0000, 0.0000, 0.0000), _V(-0.0133, -0.0321, 0.0000), 0.000, 108, g_gear_none, 0},
	{true, 0.257, 0.300, _V(0.0000, 0.0000, 0.0000), _V(-0.0086, -0.0208, 0.0000), 0.000, 109, g_gear_none, 0},
	{true, 0.300, 0.371, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0000, 0.0000), 0.000, 110, g_gear_none, 0},
	{true, 0.371, 0.443, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0000, 0.0000), 0.000, 111, g_gear_none, 0},
	{true, 0.443, 0.514, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0000, 0.0000), 0.000, 112, g_gear_none, 0},
	{true, 0.514, 0.586, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0000, 0.0000), 0.000, 113, g_gear_none, 0},
	{true, 0.586, 0.657, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0000, 0.0000), 0.000, 114, g_gear_none, 0},
	{true, 0.657, 0.729, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0000, 0.0000), 0.000, 115, g_gear_none, 0},
	{true, 0.729, 0.800, _V(0.0000, 0.0000, 0.0000), _V(-0.0000, -0.0000, 0.0000), 0.000, 116, g_gear_none, 0},
	{true, 0.800, 0.829, _V(0.0000, 0.0000, 0.0000), _V(0.0086, 0.0208, -0.0000), 0.000, 117, g_gear_none, 0},
	{true, 0.829, 0.857, _V(0.0000, 0.0000, 0.0000), _V(0.0133, 0.0321, -0.0000), 0.000, 118, g_gear_none, 0},
	{true, 0.857, 0.886, _V(0.0000, 0.0000, 0.0000), _V(0.0176, 0.0427, -0.0000), 0.000, 119, g_gear_none, 0},
	{true, 0.886, 0.914, _V(0.0000, 0.0000, 0.0000), _V(0.0216, 0.0523, -0.0000), 0.000, 120, g_gear_none, 0},
	{true, 0.914, 0.943, _V(0.0000, 0.0000, 0.0000), _V(0.0251, 0.0607, -0.0000), 0.000, 121, g_gear_none, 0},
	{true, 0.943, 0.971, _V(0.0000, 0.0000, 0.0000), _V(0.0278, 0.0674, -0.0000), 0.000, 122, g_gear_none, 0},
	{true, 0.971, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0297, 0.0718, -0.0000), 0.000, 123, g_gear_124, 1},
	{false, 0.000, 0.043, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), -1.238, -1, g_gear_none, 0},
	{false, 0.043, 0.086, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), -2.251, 125, g_gear_none, 0},
	{false, 0.086, 0.129, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), -2.956, 126, g_gear_none, 0},
	{false, 0.129, 0.171, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), -3.450, 127, g_gear_none, 0},
	{false, 0.171, 0.214, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), -3.795, 128, g_gear_none, 0},
	{false, 0.214, 0.257, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), -4.031, 129, g_gear_none, 0},
	{false, 0.257, 0.300, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), -4.180, 130, g_gear_none, 0},
	{false, 0.300, 0.371, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 0.000, 131, g_gear_none, 0},
	{false, 0.371, 0.443, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 0.000, 132, g_gear_none, 0},
	{false, 0.443, 0.514, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 0.000, 133, g_gear_none, 0},
	{false, 0.514, 0.586, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 0.000, 134, g_gear_none, 0},
	{false, 0.586, 0.657, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 0.000, 135, g_gear_none, 0},
	{false, 0.657, 0.729, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 0.000, 136, g_gear_none, 0},
	{false, 0.729, 0.800, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 0.000, 137, g_gear_none, 0},
	{false, 0.800, 0.829, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 4.180, 138, g_gear_none, 0},
	{false, 0.829, 0.857, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 4.031, 139, g_gear_none, 0},
	{false, 0.857, 0.886, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 3.795, 140, g_gear_none, 0},
	{false, 0.886, 0.914, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 3.450, 141, g_gear_none, 0},
	{false, 0.914, 0.943, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 2.956, 142, g_gear_none, 0},
	{false, 0.943, 0.971, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 2.251, 143, g_gear_none, 0},
	{false, 0.971, 1.000, _V(0.6120, -0.6450, -0.2050), _V(0.0000, 0.0000, 1.0000), 1.238, 144, g_gear_145, 1},
	{true, 0.000, 0.043, _V(0.0000, 0.0000, 0.0000), _V(0.0297, -0.0718, 0.0000), 0.000, 145, g_gear_none, 0},
	{true, 0.043, 0.086, _V(0.0000, 0.0000, 0.0000), _V(0.0278, -0.0674, 0.0000), 0.000, 146, g_gear_none, 0},
	{true, 0.086, 0.129, _V(0.0000, 0.0000, 0.0000), _V(0.0251, -0.0607, 0.0000), 0.000, 147, g_gear_none, 0},
	{true, 0.129, 0.171, _V(0.0000, 0.0000, 0.0000), _V(0.0216, -0.0523, 0.0000), 0.000, 148, g_gear_none, 0},
	{true, 0.171, 0.214, _V(0.0000, 0.0000, 0.0000), _V(0.0176, -0.0427, 0.0000), 0.000, 149, g_gear_none, 0},
	{true, 0.214, 0.257, _V(0.0000, 0.0000, 0.0000), _V(0.0133, -0.0321, 0.0000), 0.000, 150, g_gear_none, 0},
	{true, 0.257, 0.300, _V(0.0000, 0.0000, 0.0000), _V(0.0086, -0.0208, 0.0000), 0.000, 151, g_gear_none, 0},
	{true, 0.300, 0.371, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0000, 0.0000), 0.000, 152, g_gear_none, 0},
	{true, 0.371, 0.443, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0000, 0.0000), 0.000, 153, g_gear_none, 0},
	{true, 0.443, 0.514, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0000, 0.0000), 0.000, 154, g_gear_none, 0},
	{true, 0.514, 0.586, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0000, 0.0000), 0.000, 155, g_gear_none, 0},
	{true, 0.586, 0.657, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0000, 0.0000), 0.000, 156, g_gear_none, 0},
	{true, 0.657, 0.729, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0000, 0.0000), 0.000, 157, g_gear_none, 0},
	{true, 0.729, 0.800, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0000, 0.0000), 0.000, 158, g_gear_none, 0},
	{true, 0.800, 0.829, _V(0.0000, 0.0000, 0.0000), _V(-0.0086, 0.0208, -0.0000), 0.000, 159, g_gear_none, 0},
	{true, 0.829, 0.857, _V(0.0000, 0.0000, 0.0000), _V(-0.0133, 0.0321, -0.0000), 0.000, 160, g_gear_none, 0},
	{true, 0.857, 0.886, _V(0.0000, 0.0000, 0.0000), _V(-0.0176, 0.0427, -0.0000), 0.000, 161, g_gear_none, 0},
	{true, 0.886, 0.914, _V(0.0000, 0.0000, 0.0000), _V(-0.0216, 0.0523, -0.0000), 0.000, 162, g_gear_none, 0},
	{true, 0.914, 0.943, _V(0.0000, 0.0000, 0.0000), _V(-0.0251, 0.0607, -0.0000), 0.000, 163, g_gear_none, 0},
	{true, 0.943, 0.971, _V(0.0000, 0.0000, 0.0000), _V(-0.0278, 0.0674, -0.0000), 0.000, 164, g_gear_none, 0},
	{true, 0.971, 1.000, _V(0.0000, 0.0000, 0.0000), _V(-0.0297, 0.0718, -0.0000), 0.000, 165, g_gear_166, 1},
	{false, 0.000, 0.027, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), -4.860, -1, g_gear_none, 0},
	{false, 0.027, 0.054, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), -4.401, 167, g_gear_none, 0},
	{false, 0.054, 0.082, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), -3.752, 168, g_gear_none, 0},
	{false, 0.082, 0.109, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), -3.018, 169, g_gear_none, 0},
	{false, 0.109, 0.136, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), -2.280, 170, g_gear_none, 0},
	{false, 0.136, 0.164, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), -1.591, 171, g_gear_none, 0},
	{false, 0.164, 0.191, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), -0.979, 172, g_gear_none, 0},
	{false, 0.191, 0.218, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), -0.449, 173, g_gear_none, 0},
	{false, 0.218, 0.245, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), 0.002, 174, g_gear_none, 0},
	{false, 0.245, 0.273, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), 0.383, 175, g_gear_none, 0},
	{false, 0.273, 0.300, _V(-1.8600, -0.6120, -0.2620), _V(0.0000, -0.0000, -1.0000), 0.703, 176, g_gear_177, 1},
	{true, 0.000, 0.027, _V(0.0000, 0.0000, 0.0000), _V(-0.0150, -0.0017, 0.0000), 0.000, 177, g_gear_none, 0},
	{true, 0.027, 0.054, _V(0.0000, 0.0000, 0.0000), _V(-0.0281, -0.0033, 0.0000), 0.000, 178, g_gear_none, 0},
	{true, 0.054, 0.082, _V(0.0000, 0.0000, 0.0000), _V(-0.0395, -0.0046, 0.0000), 0.000, 179, g_gear_none, 0},
	{true, 0.082, 0.109, _V(0.0000, 0.0000, 0.0000), _V(-0.0488, -0.0056, 0.0000), 0.000, 180, g_gear_none, 0},
	{true, 0.109, 0.136, _V(0.0000, 0.0000, 0.0000), _V(-0.0559, -0.0065, 0.0000), 0.000, 181, g_gear_none, 0},
	{true, 0.136, 0.164, _V(0.0000, 0.0000, 0.0000), _V(-0.0610, -0.0071, 0.0000), 0.000, 182, g_gear_none, 0},
	{true, 0.164, 0.191, _V(0.0000, 0.0000, 0.0000), _V(-0.0644, -0.0075, 0.0000), 0.000, 183, g_gear_none, 0},
	{true, 0.191, 0.218, _V(0.0000, 0.0000, 0.0000), _V(-0.0662, -0.0077, 0.0000), 0.000, 184, g_gear_none, 0},
	{true, 0.218, 0.245, _V(0.0000, 0.0000, 0.0000), _V(-0.0668, -0.0077, 0.0000), 0.000, 185, g_gear_none, 0},
	{true, 0.245, 0.273, _V(0.0000, 0.0000, 0.0000), _V(-0.0663, -0.0077, 0.0000), 0.000, 186, g_gear_none, 0},
	{true, 0.273, 0.300, _V(0.0000, 0.0000, 0.0000), _V(-0.0648, -0.0075, 0.0000), 0.000, 187, g_gear_188, 1},
	{false, 0.000, 0.027, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), -4.860, -1, g_gear_none, 0},
	{false, 0.027, 0.054, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), -4.401, 189, g_gear_none, 0},
	{false, 0.054, 0.082, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), -3.752, 190, g_gear_none, 0},
	{false, 0.082, 0.109, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), -3.018, 191, g_gear_none, 0},
	{false, 0.109, 0.136, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), -2.280, 192, g_gear_none, 0},
	{false, 0.136, 0.164, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), -1.591, 193, g_gear_none, 0},
	{false, 0.164, 0.191, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), -0.979, 194, g_gear_none, 0},
	{false, 0.191, 0.218, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), -0.449, 195, g_gear_none, 0},
	{false, 0.218, 0.245, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), 0.002, 196, g_gear_none, 0},
	{false, 0.245, 0.273, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), 0.383, 197, g_gear_none, 0},
	{false, 0.273, 0.300, _V(1.8600, -0.6120, -0.2620), _V(0.0000, 0.0000, 1.0000), 0.703, 198, g_gear_199, 1},
	{true, 0.000, 0.027, _V(0.0000, 0.0000, 0.0000), _V(0.0150, -0.0017, 0.0000), 0.000, 199, g_gear_none, 0},
	{true, 0.027, 0.054, _V(0.0000, 0.0000, 0.0000), _V(0.0281, -0.0033, 0.0000), 0.000, 200, g_gear_none, 0},
	{true, 0.054, 0.082, _V(0.0000, 0.0000, 0.0000), _V(0.0395, -0.0046, 0.0000), 0.000, 201, g_gear_none, 0},
	{true, 0.082, 0.109, _V(0.0000, 0.0000, 0.0000), _V(0.0488, -0.0056, 0.0000), 0.000, 202, g_gear_none, 0},
	{true, 0.109, 0.136, _V(0.0000, 0.0000, 0.0000), _V(0.0559, -0.0065, 0.0000), 0.000, 203, g_gear_none, 0},
	{true, 0.136, 0.164, _V(0.0000, 0.0000, 0.0000), _V(0.0610, -0.0071, 0.0000), 0.000, 204, g_gear_none, 0},
	{true, 0.164, 0.191, _V(0.0000, 0.0000, 0.0000), _V(0.0644, -0.0075, 0.0000), 0.000, 205, g_gear_none, 0},
	{true, 0.191, 0.218, _V(0.0000, 0.0000, 0.0000), _V(0.0662, -0.0077, 0.0000), 0.000, 206, g_gear_none, 0},
	{true, 0.218, 0.245, _V(0.0000, 0.0000, 0.0000), _V(0.0668, -0.0077, 0.0000), 0.000, 207, g_gear_none, 0},
	{true, 0.245, 0.273, _V(0.0000, 0.0000, 0.0000), _V(0.0663, -0.0077, 0.0000), 0.000, 208, g_gear_none, 0},
	{true, 0.273, 0.300, _V(0.0000, 0.0000, 0.0000), _V(0.0648, -0.0075, 0.0000), 0.000, 209, g_gear_210, 1},
	{false, 0.200, 0.333, _V(-1.8400, -0.6060, -0.3380), _V(0.0000, -0.0000, -1.0000), -3.103, -1, g_gear_none, 0},
	{false, 0.333, 0.467, _V(-1.8400, -0.6060, -0.3380), _V(0.0000, -0.0000, -1.0000), -3.005, 211, g_gear_none, 0},
	{false, 0.467, 0.600, _V(-1.8400, -0.6060, -0.3380), _V(0.0000, -0.0000, -1.0000), -2.610, 212, g_gear_none, 0},
	{false, 0.600, 0.733, _V(-1.8400, -0.6060, -0.3380), _V(0.0000, -0.0000, -1.0000), -2.008, 213, g_gear_none, 0},
	{false, 0.733, 0.867, _V(-1.8400, -0.6060, -0.3380), _V(0.0000, -0.0000, -1.0000), -1.300, 214, g_gear_none, 0},
	{false, 0.867, 1.000, _V(-1.8400, -0.6060, -0.3380), _V(0.0000, -0.0000, -1.0000), -0.586, 215, g_gear_216, 1},
	{true, 0.200, 0.333, _V(0.0000, 0.0000, 0.0000), _V(0.0030, 0.0001, -0.0000), 0.000, 216, g_gear_none, 0},
	{true, 0.333, 0.467, _V(0.0000, 0.0000, 0.0000), _V(-0.0123, -0.0003, 0.0000), 0.000, 217, g_gear_none, 0},
	{true, 0.467, 0.600, _V(0.0000, 0.0000, 0.0000), _V(-0.0263, -0.0007, 0.0000), 0.000, 218, g_gear_none, 0},
	{true, 0.600, 0.733, _V(0.0000, 0.0000, 0.0000), _V(-0.0377, -0.0010, 0.0000), 0.000, 219, g_gear_none, 0},
	{true, 0.733, 0.867, _V(0.0000, 0.0000, 0.0000), _V(-0.0458, -0.0012, 0.0000), 0.000, 220, g_gear_none, 0},
	{true, 0.867, 1.000, _V(0.0000, 0.0000, 0.0000), _V(-0.0504, -0.0013, 0.0000), 0.000, 221, g_gear_222, 1},
	{false, 0.200, 0.333, _V(1.8400, -0.6060, -0.3380), _V(0.0000, 0.0000, 1.0000), -3.103, -1, g_gear_none, 0},
	{false, 0.333, 0.467, _V(1.8400, -0.6060, -0.3380), _V(0.0000, 0.0000, 1.0000), -3.005, 223, g_gear_none, 0},
	{false, 0.467, 0.600, _V(1.8400, -0.6060, -0.3380), _V(0.0000, 0.0000, 1.0000), -2.610, 224, g_gear_none, 0},
	{false, 0.600, 0.733, _V(1.8400, -0.6060, -0.3380), _V(0.0000, 0.0000, 1.0000), -2.008, 225, g_gear_none, 0},
	{false, 0.733, 0.867, _V(1.8400, -0.6060, -0.3380), _V(0.0000, 0.0000, 1.0000), -1.300, 226, g_gear_none, 0},
	{false, 0.867, 1.000, _V(1.8400, -0.6060, -0.3380), _V(0.0000, 0.0000, 1.0000), -0.586, 227, g_gear_228, 1},
	{true, 0.200, 0.333, _V(0.0000, 0.0000, 0.0000), _V(-0.0030, 0.0001, -0.0000), 0.000, 228, g_gear_none, 0},
	{true, 0.333, 0.467, _V(0.0000, 0.0000, 0.0000), _V(0.0123, -0.0003, 0.0000), 0.000, 229, g_gear_none, 0},
	{true, 0.467, 0.600, _V(0.0000, 0.0000, 0.0000), _V(0.0263, -0.0007, 0.0000), 0.000, 230, g_gear_none, 0},
	{true, 0.600, 0.733, _V(0.0000, 0.0000, 0.0000), _V(0.0377, -0.0010, 0.0000), 0.000, 231, g_gear_none, 0},
	{true, 0.733, 0.867, _V(0.0000, 0.0000, 0.0000), _V(0.0458, -0.0012, 0.0000), 0.000, 232, g_gear_none, 0},
	{true, 0.867, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0504, -0.0013, 0.0000), 0.000, 233, g_gear_234, 1},
	{false, 0.200, 0.253, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 4.853, -1, g_gear_none, 0},
	{false, 0.253, 0.307, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 3.577, 235, g_gear_none, 0},
	{false, 0.307, 0.360, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 2.806, 236, g_gear_none, 0},
	{false, 0.360, 0.413, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 2.317, 237, g_gear_none, 0},
	{false, 0.413, 0.467, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.999, 238, g_gear_none, 0},
	{false, 0.467, 0.520, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.794, 239, g_gear_none, 0},
	{false, 0.520, 0.573, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.668, 240, g_gear_none, 0},
	{false, 0.573, 0.627, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.604, 241, g_gear_none, 0},
	{false, 0.627, 0.680, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.597, 242, g_gear_none, 0},
	{false, 0.680, 0.733, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.647, 243, g_gear_none, 0},
	{false, 0.733, 0.787, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.766, 244, g_gear_none, 0},
	{false, 0.787, 0.840, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.987, 245, g_gear_none, 0},
	{false, 0.840, 0.893, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 2.381, 246, g_gear_none, 0},
	{false, 0.893, 0.947, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 3.168, 247, g_gear_none, 0},
	{false, 0.947, 1.000, _V(-0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 5.427, 248, g_gear_249, 1},
	{false, 0.200, 0.253, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -6.743, 249, g_gear_none, 0},
	{false, 0.253, 0.307, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -6.946, 250, g_gear_none, 0},
	{false, 0.307, 0.360, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.093, 251, g_gear_none, 0},
	{false, 0.360, 0.413, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.218, 252, g_gear_none, 0},
	{false, 0.413, 0.467, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.338, 253, g_gear_none, 0},
	{false, 0.467, 0.520, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.464, 254, g_gear_none, 0},
	{false, 0.520, 0.573, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.607, 255, g_gear_none, 0},
	{false, 0.573, 0.627, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.778, 256, g_gear_none, 0},
	{false, 0.627, 0.680, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.992, 257, g_gear_none, 0},
	{false, 0.680, 0.733, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -8.272, 258, g_gear_none, 0},
	{false, 0.733, 0.787, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -8.654, 259, g_gear_none, 0},
	{false, 0.787, 0.840, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -9.211, 260, g_gear_none, 0},
	{false, 0.840, 0.893, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -10.096, 261, g_gear_none, 0},
	{false, 0.893, 0.947, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -11.745, 262, g_gear_none, 0},
	{false, 0.947, 1.000, _V(-0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -16.327, 263, g_gear_264, 1},
	{false, 0.200, 0.253, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 4.853, -1, g_gear_none, 0},
	{false, 0.253, 0.307, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 3.577, 265, g_gear_none, 0},
	{false, 0.307, 0.360, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 2.806, 266, g_gear_none, 0},
	{false, 0.360, 0.413, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 2.317, 267, g_gear_none, 0},
	{false, 0.413, 0.467, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.999, 268, g_gear_none, 0},
	{false, 0.467, 0.520, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.794, 269, g_gear_none, 0},
	{false, 0.520, 0.573, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.668, 270, g_gear_none, 0},
	{false, 0.573, 0.627, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.604, 271, g_gear_none, 0},
	{false, 0.627, 0.680, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.597, 272, g_gear_none, 0},
	{false, 0.680, 0.733, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.647, 273, g_gear_none, 0},
	{false, 0.733, 0.787, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.766, 274, g_gear_none, 0},
	{false, 0.787, 0.840, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 1.987, 275, g_gear_none, 0},
	{false, 0.840, 0.893, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 2.381, 276, g_gear_none, 0},
	{false, 0.893, 0.947, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 3.168, 277, g_gear_none, 0},
	{false, 0.947, 1.000, _V(0.1280, -0.5250, 6.2600), _V(1.0000, 0.0000, 0.0000), 5.427, 278, g_gear_279, 1},
	{false, 0.200, 0.253, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -6.743, 279, g_gear_none, 0},
	{false, 0.253, 0.307, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -6.946, 280, g_gear_none, 0},
	{false, 0.307, 0.360, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.093, 281, g_gear_none, 0},
	{false, 0.360, 0.413, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.218, 282, g_gear_none, 0},
	{false, 0.413, 0.467, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.338, 283, g_gear_none, 0},
	{false, 0.467, 0.520, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.464, 284, g_gear_none, 0},
	{false, 0.520, 0.573, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.607, 285, g_gear_none, 0},
	{false, 0.573, 0.627, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.778, 286, g_gear_none, 0},
	{false, 0.627, 0.680, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -7.992, 287, g_gear_none, 0},
	{false, 0.680, 0.733, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -8.272, 288, g_gear_none, 0},
	{false, 0.733, 0.787, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -8.654, 289, g_gear_none, 0},
	{false, 0.787, 0.840, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -9.211, 290, g_gear_none, 0},
	{false, 0.840, 0.893, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -10.096, 291, g_gear_none, 0},
	{false, 0.893, 0.947, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -11.745, 292, g_gear_none, 0},
	{false, 0.947, 1.000, _V(0.1280, -0.6305, 6.9338), _V(1.0000, 0.0000, 0.0000), -16.327, 293, g_gear_294, 1},
	{false, 0.000, 0.050, _V(-0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), 2.113, -1, g_gear_none, 0},
	{false, 0.050, 0.100, _V(-0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), 0.747, 295, g_gear_none, 0},
	{false, 0.100, 0.150, _V(-0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), -0.404, 296, g_gear_none, 0},
	{false, 0.150, 0.200, _V(-0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), -1.315, 297, g_gear_none, 0},
	{false, 0.200, 0.250, _V(-0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), -2.006, 298, g_gear_none, 0},
	{false, 0.250, 0.300, _V(-0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), -2.511, 299, g_gear_300, 1},
	{true, 0.000, 0.050, _V(0.0000, 0.0000, 0.0000), _V(0.0046, -0.0369, 0.0000), 0.000, 300, g_gear_none, 0},
	{true, 0.050, 0.100, _V(0.0000, 0.0000, 0.0000), _V(0.0051, -0.0406, 0.0000), 0.000, 301, g_gear_none, 0},
	{true, 0.100, 0.150, _V(0.0000, 0.0000, 0.0000), _V(0.0051, -0.0410, 0.0000), 0.000, 302, g_gear_none, 0},
	{true, 0.150, 0.200, _V(0.0000, 0.0000, 0.0000), _V(0.0048, -0.0387, 0.0000), 0.000, 303, g_gear_none, 0},
	{true, 0.200, 0.250, _V(0.0000, 0.0000, 0.0000), _V(0.0043, -0.0343, 0.0000), 0.000, 304, g_gear_none, 0},
	{true, 0.250, 0.300, _V(0.0000, 0.0000, 0.0000), _V(0.0035, -0.0282, 0.0000), 0.000, 305, g_gear_306, 1},
	{false, 0.000, 0.050, _V(0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), -2.113, -1, g_gear_none, 0},
	{false, 0.050, 0.100, _V(0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), -0.747, 307, g_gear_none, 0},
	{false, 0.100, 0.150, _V(0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), 0.404, 308, g_gear_none, 0},
	{false, 0.150, 0.200, _V(0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), 1.315, 309, g_gear_none, 0},
	{false, 0.200, 0.250, _V(0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), 2.006, 310, g_gear_none, 0},
	{false, 0.250, 0.300, _V(0.2750, -0.7350, 5.7000), _V(0.0000, 0.0000, 1.0000), 2.511, 311, g_gear_312, 1},
	{true, 0.000, 0.050, _V(0.0000, 0.0000, 0.0000), _V(-0.0046, -0.0369, 0.0000), 0.000, 312, g_gear_none, 0},
	{true, 0.050, 0.100, _V(0.0000, 0.0000, 0.0000), _V(-0.0051, -0.0406, 0.0000), 0.000, 313, g_gear_none, 0},
	{true, 0.100, 0.150, _V(0.0000, 0.0000, 0.0000), _V(-0.0051, -0.0410, 0.0000), 0.000, 314, g_gear_none, 0},
	{true, 0.150, 0.200, _V(0.0000, 0.0000, 0.0000), _V(-0.0048, -0.0387, 0.0000), 0.000, 315, g_gear_none, 0},
	{true, 0.200, 0.250, _V(0.0000, 0.0000, 0.0000), _V(-0.0043, -0.0343, 0.0000), 0.000, 316, g_gear_none, 0},
	{true, 0.250, 0.300, _V(0.0000, 0.0000, 0.0000), _V(-0.0035, -0.0282, 0.0000), 0.000, 317, g_gear_318, 1},
	{false, 0.200, 0.289, _V(0.0000, -0.5250, 5.8400), _V(1.0000, 0.0000, 0.0000), 3.545, -1, g_gear_none, 0},
	{false, 0.289, 0.378, _V(0.0000, -0.5250, 5.8400), _V(1.0000, 0.0000, 0.0000), 3.315, 319, g_gear_none, 0},
	{false, 0.378, 0.467, _V(0.0000, -0.5250, 5.8400), _V(1.0000, 0.0000, 0.0000), 2.869, 320, g_gear_none, 0},
	{false, 0.467, 0.556, _V(0.0000, -0.5250, 5.8400), _V(1.0000, 0.0000, 0.0000), 2.283, 321, g_gear_none, 0},
	{false, 0.556, 0.644, _V(0.0000, -0.5250, 5.8400), _V(1.0000, 0.0000, 0.0000), 1.639, 322, g_gear_none, 0},
	{false, 0.644, 0.733, _V(0.0000, -0.5250, 5.8400), _V(1.0000, 0.0000, 0.0000), 1.000, 323, g_gear_none, 0},
	{false, 0.733, 0.822, _V(0.0000, -0.5250, 5.8400), _V(1.0000, 0.0000, 0.0000), 0.407, 324, g_gear_none, 0},
	{false, 0.822, 0.911, _V(0.0000, -0.5250, 5.8400), _V(1.0000, 0.0000, 0.0000), -0.120, 325, g_gear_none, 0},
	{false, 0.911, 1.000, _V(0.0000, -0.5250, 5.8400), _V(1.0000, 0.0000, 0.0000), -0.574, 326, g_gear_327, 1},
	{true, 0.200, 0.289, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0018, 0.0051), 0.000, 327, g_gear_none, 0},
	{true, 0.289, 0.378, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0064, 0.0180), 0.000, 328, g_gear_none, 0},
	{true, 0.378, 0.467, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0106, 0.0295), 0.000, 329, g_gear_none, 0},
	{true, 0.467, 0.556, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0140, 0.0391), 0.000, 330, g_gear_none, 0},
	{true, 0.556, 0.644, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0166, 0.0463), 0.000, 331, g_gear_none, 0},
	{true, 0.644, 0.733, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0183, 0.0511), 0.000, 332, g_gear_none, 0},
	{true, 0.733, 0.822, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0192, 0.0536), 0.000, 333, g_gear_none, 0},
	{true, 0.822, 0.911, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0194, 0.0541), 0.000, 334, g_gear_none, 0},
	{true, 0.911, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0000, -0.0189, 0.0528), 0.000, 335, g_gear_336, 1},
};
static const UINT g_hatch_0[] = {G_Hatch, G_Hatch_mech};
static const Hinge h_hatch[] = {
	{false, 0.000, 1.000, _V(0.0000, 1.7093, 4.3300), _V(1.0000, 0.0000, 0.0000), -110.000, -1, g_hatch_0, 2},
};
static const UINT g_hover_0[] = {G_HoverDoorAftL_a, G_HoverDoorAftL_a_mech};
static const UINT g_hover_1[] = {G_HoverDoorAftL_b, G_HoverDoorAftL_b_mech};
static const UINT g_hover_2[] = {G_HoverDoorAftR_a, G_HoverDoorAftR_a_mech};
static const UINT g_hover_3[] = {G_HoverDoorAftR_b, G_HoverDoorAftR_b_mech};
static const UINT g_hover_4[] = {G_HoverDoorFwd_a, G_HoverDoorFwd_a_mech};
static const UINT g_hover_5[] = {G_HoverDoorFwd_b, G_HoverDoorFwd_b_mech};
static const Hinge h_hover[] = {
	{false, 0.000, 1.000, _V(-0.3900, -1.3321, -2.9000), _V(0.0000, 0.0000, 1.0000), 95.000, -1, g_hover_0, 2},
	{false, 0.000, 1.000, _V(-1.1100, -1.3182, -2.9000), _V(0.0000, 0.0000, 1.0000), -95.000, -1, g_hover_1, 2},
	{false, 0.000, 1.000, _V(1.1100, -1.3182, -2.9000), _V(0.0000, 0.0000, 1.0000), 95.000, -1, g_hover_2, 2},
	{false, 0.000, 1.000, _V(0.3900, -1.3321, -2.9000), _V(0.0000, 0.0000, 1.0000), -95.000, -1, g_hover_3, 2},
	{false, 0.000, 1.000, _V(0.3600, -1.3697, 4.2000), _V(0.0000, 0.0000, 1.0000), 95.000, -1, g_hover_4, 2},
	{false, 0.000, 1.000, _V(-0.3600, -1.3697, 4.2000), _V(0.0000, 0.0000, 1.0000), -95.000, -1, g_hover_5, 2},
};
static const UINT g_nose_0[] = {G_DockCollar1};
static const UINT g_nose_1[] = {G_DockCollar2, G_DockMech, G_DockRing};
static const UINT g_nose_2[] = {G_NoseL, G_NoseL_mech, G_NoseL_tps};
static const UINT g_nose_3[] = {G_NoseR, G_NoseR_mech, G_NoseR_tps};
static const UINT g_nose_none[] = {0};
static const UINT g_nose_14[] = {G_NoseLinkL_up};
static const UINT g_nose_25[] = {G_NoseLinkL_lo};
static const UINT g_nose_36[] = {G_NoseLinkR_up};
static const UINT g_nose_47[] = {G_NoseLinkR_lo};
static const Hinge h_nose[] = {
	{true, 0.450, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0000, 0.0000, 0.5500), 0.000, -1, g_nose_0, 1},
	{true, 0.450, 1.000, _V(0.0000, 0.0000, 0.0000), _V(0.0000, 0.0000, 1.1500), 0.000, -1, g_nose_1, 3},
	{false, 0.000, 0.550, _V(-0.8586, -0.5000, 8.8200), _V(0.0000, 1.0000, 0.0000), -165.000, -1, g_nose_2, 3},
	{false, 0.000, 0.550, _V(0.8586, -0.5000, 8.8200), _V(0.0000, 1.0000, 0.0000), 165.000, -1, g_nose_3, 3},
	{false, 0.000, 0.050, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), -20.231, -1, g_nose_none, 0},
	{false, 0.050, 0.100, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), -0.476, 4, g_nose_none, 0},
	{false, 0.100, 0.150, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), 5.768, 5, g_nose_none, 0},
	{false, 0.150, 0.200, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), 8.097, 6, g_nose_none, 0},
	{false, 0.200, 0.250, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), 9.056, 7, g_nose_none, 0},
	{false, 0.250, 0.300, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), 9.391, 8, g_nose_none, 0},
	{false, 0.300, 0.350, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), 9.376, 9, g_nose_none, 0},
	{false, 0.350, 0.400, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), 9.118, 10, g_nose_none, 0},
	{false, 0.400, 0.450, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), 8.675, 11, g_nose_none, 0},
	{false, 0.450, 0.500, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), 8.081, 12, g_nose_none, 0},
	{false, 0.500, 0.550, _V(-0.7380, -0.5000, 8.8050), _V(0.0000, -1.0000, -0.0000), 7.372, 13, g_nose_14, 1},
	{false, 0.000, 0.050, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -6.563, 14, g_nose_none, 0},
	{false, 0.050, 0.100, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -8.397, 15, g_nose_none, 0},
	{false, 0.100, 0.150, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -8.681, 16, g_nose_none, 0},
	{false, 0.150, 0.200, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -8.514, 17, g_nose_none, 0},
	{false, 0.200, 0.250, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -8.109, 18, g_nose_none, 0},
	{false, 0.250, 0.300, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -7.511, 19, g_nose_none, 0},
	{false, 0.300, 0.350, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -6.720, 20, g_nose_none, 0},
	{false, 0.350, 0.400, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -5.733, 21, g_nose_none, 0},
	{false, 0.400, 0.450, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -4.544, 22, g_nose_none, 0},
	{false, 0.450, 0.500, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -3.171, 23, g_nose_none, 0},
	{false, 0.500, 0.550, _V(-0.6674, -0.5000, 8.9574), _V(0.0000, -1.0000, -0.0000), -1.649, 24, g_nose_25, 1},
	{false, 0.000, 0.050, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), -20.231, -1, g_nose_none, 0},
	{false, 0.050, 0.100, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), -0.476, 26, g_nose_none, 0},
	{false, 0.100, 0.150, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), 5.768, 27, g_nose_none, 0},
	{false, 0.150, 0.200, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), 8.097, 28, g_nose_none, 0},
	{false, 0.200, 0.250, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), 9.056, 29, g_nose_none, 0},
	{false, 0.250, 0.300, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), 9.391, 30, g_nose_none, 0},
	{false, 0.300, 0.350, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), 9.376, 31, g_nose_none, 0},
	{false, 0.350, 0.400, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), 9.118, 32, g_nose_none, 0},
	{false, 0.400, 0.450, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), 8.675, 33, g_nose_none, 0},
	{false, 0.450, 0.500, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), 8.081, 34, g_nose_none, 0},
	{false, 0.500, 0.550, _V(0.7380, -0.5000, 8.8050), _V(0.0000, 1.0000, 0.0000), 7.372, 35, g_nose_36, 1},
	{false, 0.000, 0.050, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -6.563, 36, g_nose_none, 0},
	{false, 0.050, 0.100, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -8.397, 37, g_nose_none, 0},
	{false, 0.100, 0.150, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -8.681, 38, g_nose_none, 0},
	{false, 0.150, 0.200, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -8.514, 39, g_nose_none, 0},
	{false, 0.200, 0.250, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -8.109, 40, g_nose_none, 0},
	{false, 0.250, 0.300, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -7.511, 41, g_nose_none, 0},
	{false, 0.300, 0.350, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -6.720, 42, g_nose_none, 0},
	{false, 0.350, 0.400, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -5.733, 43, g_nose_none, 0},
	{false, 0.400, 0.450, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -4.544, 44, g_nose_none, 0},
	{false, 0.450, 0.500, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -3.171, 45, g_nose_none, 0},
	{false, 0.500, 0.550, _V(0.6674, -0.5000, 8.9574), _V(0.0000, 1.0000, 0.0000), -1.649, 46, g_nose_47, 1},
};
static const UINT g_nosehatch_0[] = {G_DockPetal1};
static const UINT g_nosehatch_1[] = {G_DockPetal2};
static const UINT g_nosehatch_2[] = {G_DockPetal3};
static const UINT g_nosehatch_3[] = {G_DockPetal4};
static const UINT g_nosehatch_4[] = {G_DockPetal5};
static const UINT g_nosehatch_5[] = {G_DockPetal6};
static const UINT g_nosehatch_6[] = {G_DockPetal7};
static const UINT g_nosehatch_7[] = {G_DockPetal8};
static const Hinge h_nosehatch[] = {
	{false, 0.000, 1.000, _V(0.1408, -0.0450, 8.5200), _V(0.9239, -0.3827, 0.0000), -86.000, -1, g_nosehatch_0, 1},
	{false, 0.000, 1.000, _V(0.3400, -0.2442, 8.5200), _V(0.3827, -0.9239, 0.0000), -86.000, -1, g_nosehatch_1, 1},
	{false, 0.000, 1.000, _V(0.3400, -0.5258, 8.5200), _V(-0.3827, -0.9239, -0.0000), -86.000, -1, g_nosehatch_2, 1},
	{false, 0.000, 1.000, _V(0.1408, -0.7250, 8.5200), _V(-0.9239, -0.3827, -0.0000), -86.000, -1, g_nosehatch_3, 1},
	{false, 0.000, 1.000, _V(-0.1408, -0.7250, 8.5200), _V(-0.9239, 0.3827, 0.0000), -86.000, -1, g_nosehatch_4, 1},
	{false, 0.000, 1.000, _V(-0.3400, -0.5258, 8.5200), _V(-0.3827, 0.9239, 0.0000), -86.000, -1, g_nosehatch_5, 1},
	{false, 0.000, 1.000, _V(-0.3400, -0.2442, 8.5200), _V(0.3827, 0.9239, 0.0000), -86.000, -1, g_nosehatch_6, 1},
	{false, 0.000, 1.000, _V(-0.1408, -0.0450, 8.5200), _V(0.9239, 0.3827, 0.0000), -86.000, -1, g_nosehatch_7, 1},
};
static const UINT g_radiator_none[] = {0};
static const UINT g_radiator_1[] = {G_Radiator1L_a, G_Radiator1L_a_mech, G_Radiator1L_b, G_Radiator1L_b_mech};
static const UINT g_radiator_3[] = {G_Radiator1R_a, G_Radiator1R_a_mech, G_Radiator1R_b, G_Radiator1R_b_mech};
static const UINT g_radiator_4[] = {G_Radiator2L_a, G_Radiator2L_a_mech, G_Radiator2L_b, G_Radiator2L_b_mech};
static const UINT g_radiator_5[] = {G_Radiator2R_a, G_Radiator2R_a_mech, G_Radiator2R_b, G_Radiator2R_b_mech};
static const Hinge h_radiator[] = {
	{false, 0.000, 0.400, _V(-0.0300, 0.8621, -4.7500), _V(0.0000, 0.2317, 0.9728), -82.000, -1, g_radiator_none, 0},
	{false, 0.800, 1.000, _V(-0.0300, 0.8621, -4.7500), _V(0.0000, 0.2317, 0.9728), 40.000, 0, g_radiator_1, 4},
	{false, 0.000, 0.400, _V(0.0300, 0.8621, -4.7500), _V(0.0000, 0.2317, 0.9728), 82.000, -1, g_radiator_none, 0},
	{false, 0.800, 1.000, _V(0.0300, 0.8621, -4.7500), _V(0.0000, 0.2317, 0.9728), -40.000, 2, g_radiator_3, 4},
	{false, 0.300, 0.820, _V(-1.0600, 0.8154, -4.7389), _V(0.0000, 0.2317, 0.9728), -180.000, 1, g_radiator_4, 4},
	{false, 0.300, 0.820, _V(1.0600, 0.8154, -4.7389), _V(0.0000, 0.2317, 0.9728), 180.000, 3, g_radiator_5, 4},
};
static const UINT g_retro_0[] = {G_RetroCoverL, G_RetroCoverL_mech};
static const UINT g_retro_1[] = {G_RetroCoverR, G_RetroCoverR_mech};
static const Hinge h_retro[] = {
	{false, 0.000, 1.000, _V(-0.9681, -0.6882, 7.8993), _V(0.1102, 0.1322, 0.9851), -100.000, -1, g_retro_0, 2},
	{false, 0.000, 1.000, _V(0.9681, -0.6882, 7.8993), _V(-0.1102, 0.1322, 0.9851), 100.000, -1, g_retro_1, 2},
};
static const UINT g_rudderL_0[] = {G_RudderL};
static const Hinge h_rudderL[] = {
	{false, 0.000, 1.000, _V(-8.2000, -0.2200, -6.4150), _V(-0.3286, 0.8583, -0.3940), 25.000, -1, g_rudderL_0, 1},
};
static const UINT g_rudderR_0[] = {G_RudderR};
static const Hinge h_rudderR[] = {
	{false, 0.000, 1.000, _V(8.2000, -0.2200, -6.4150), _V(0.3286, 0.8583, -0.3940), -25.000, -1, g_rudderR_0, 1},
};
static const Anim ANIMS[] = {
	{"bay", h_bay, 2, 0.0, 0.0},
	{"brake", h_brake, 52, 0.0, 0.0},
	{"elevonL", h_elevonL, 1, -30.0, 30.0},
	{"elevonR", h_elevonR, 1, -30.0, 30.0},
	{"gear", h_gear, 337, 0.0, 0.0},
	{"hatch", h_hatch, 1, 0.0, 0.0},
	{"hover", h_hover, 6, 0.0, 0.0},
	{"nose", h_nose, 48, 0.0, 0.0},
	{"nosehatch", h_nosehatch, 8, 0.0, 0.0},
	{"radiator", h_radiator, 6, 0.0, 0.0},
	{"retro", h_retro, 2, 0.0, 0.0},
	{"rudderL", h_rudderL, 1, -25.0, 25.0},
	{"rudderR", h_rudderR, 1, -25.0, 25.0},
};
const int NANIM = 13;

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
	{"NoseUpR", _V(0.2200, 0.4100, 8.3500), _V(0.0000, 1.0000, 0.0000), 0.000},
	{"NoseUpL", _V(-0.2200, 0.4100, 8.3500), _V(0.0000, 1.0000, 0.0000), 0.000},
	{"NoseDownR", _V(0.2200, -1.0610, 8.3500), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"NoseDownL", _V(-0.2200, -1.0610, 8.3500), _V(0.0000, -1.0000, 0.0000), 0.000},
	{"NoseSideR", _V(0.9290, 0.0070, 7.7500), _V(0.9700, 0.2430, 0.0000), 0.000},
	{"NoseSideL", _V(-0.9290, 0.0070, 7.7500), _V(-0.9700, 0.2430, 0.0000), 0.000},
	{"NoseFwdR", _V(0.4360, 0.4790, 7.9610), _V(0.3000, 0.4500, 0.8410), 0.000},
	{"NoseFwdL", _V(-0.4360, 0.4790, 7.9610), _V(-0.3000, 0.4500, 0.8410), 0.000},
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

// ---- lamps (pos: the lens, on the ship with the gear down; dir: the way it points; circuit: land, dock, flood, area,
// cabin, bay or well). Lamps of a circuit light together: their lenses are the groups G_Lamp*
struct Lamp { const char *name, *circuit; VECTOR3 pos, dir; };
static const Lamp LAMP[] = {
	{"LandingR", "land", _V(0.1500, -1.7950, 7.1500), _V(0.0497, -0.0994, 0.9938)},
	{"LandingL", "land", _V(-0.1500, -1.7950, 7.1500), _V(-0.0497, -0.0994, 0.9938)},
	{"Taxi", "land", _V(0.0000, -1.6800, 7.1400), _V(0.0000, -0.2149, 0.9766)},
	{"NoseWellR", "well", _V(0.2770, -0.4700, 6.6200), _V(-0.4104, -0.9119, 0.0000)},
	{"NoseWellL", "well", _V(-0.2770, -0.4700, 5.4500), _V(0.4104, -0.9119, 0.0000)},
	{"MainWellOutR", "well", _V(1.5500, -0.5900, -0.1850), _V(0.0000, -0.8575, -0.5145)},
	{"MainWellOutL", "well", _V(-1.5500, -0.5900, -0.1850), _V(-0.0000, -0.8575, -0.5145)},
	{"MainWellInR", "well", _V(0.8000, -0.5900, -1.0150), _V(0.0000, -0.8575, 0.5145)},
	{"MainWellInL", "well", _V(-0.8000, -0.5900, -1.0150), _V(-0.0000, -0.8575, 0.5145)},
	{"Bay1R", "bay", _V(1.1900, 0.5980, -1.2670), _V(-0.8000, -0.6000, 0.0000)},
	{"Bay1L", "bay", _V(-1.1900, 0.5980, -1.2670), _V(0.8000, -0.6000, 0.0000)},
	{"Bay2R", "bay", _V(1.1900, 0.5980, 0.4000), _V(-0.8000, -0.6000, 0.0000)},
	{"Bay2L", "bay", _V(-1.1900, 0.5980, 0.4000), _V(0.8000, -0.6000, 0.0000)},
	{"Bay3R", "bay", _V(1.1900, 0.5980, 2.0670), _V(-0.8000, -0.6000, 0.0000)},
	{"Bay3L", "bay", _V(-1.1900, 0.5980, 2.0670), _V(0.8000, -0.6000, 0.0000)},
	{"Tunnel1", "well", _V(0.4580, -0.0820, 8.3700), _V(-0.3727, -0.2471, 0.8944)},
	{"Tunnel2", "well", _V(0.3030, -0.8430, 8.3700), _V(-0.2471, 0.3727, 0.8944)},
	{"Tunnel3", "well", _V(-0.4580, -0.6880, 8.3700), _V(0.3727, 0.2471, 0.8944)},
	{"Tunnel4", "well", _V(-0.3030, 0.0730, 8.3700), _V(0.2471, -0.3727, 0.8944)},
	{"DockR", "dock", _V(0.6780, -0.5620, 8.7860), _V(-0.1386, 0.0297, 0.9899)},
	{"DockL", "dock", _V(-0.6780, -0.5620, 8.7860), _V(0.1386, 0.0297, 0.9899)},
	{"FloodWingR", "flood", _V(1.7980, 0.6300, 0.3500), _V(0.7902, -0.1949, -0.5811)},
	{"FloodWingL", "flood", _V(-1.7980, 0.6300, 0.3500), _V(-0.7902, -0.1949, -0.5811)},
	{"FloodFinR", "flood", _V(2.6490, 0.2840, -5.3500), _V(0.9937, 0.0957, -0.0583)},
	{"FloodFinL", "flood", _V(-2.6490, 0.2840, -5.3500), _V(-0.9937, 0.0957, -0.0583)},
	{"AreaCabinR", "area", _V(1.6770, -0.7240, 5.6240), _V(0.3940, -0.8660, 0.3078)},
	{"AreaCabinL", "area", _V(-1.6770, -0.7240, 5.6240), _V(-0.3940, -0.8660, 0.3078)},
	{"AreaRootR", "area", _V(3.5090, -0.7370, 0.9040), _V(0.1735, -0.9613, -0.2142)},
	{"AreaRootL", "area", _V(-3.5090, -0.7370, 0.9040), _V(-0.1735, -0.9613, -0.2142)},
	{"AreaWingR", "area", _V(5.5030, -0.7210, -3.6000), _V(0.1549, -0.9563, -0.2479)},
	{"AreaWingL", "area", _V(-5.5030, -0.7210, -3.6000), _V(-0.1549, -0.9563, -0.2479)},
	{"AreaEngineR", "area", _V(2.2370, -0.8840, -5.3500), _V(0.1299, -0.3584, -0.9245)},
	{"AreaEngineL", "area", _V(-2.2370, -0.8840, -5.3500), _V(-0.1299, -0.3584, -0.9245)},
	{"CabinR1", "cabin", _V(0.4930, 1.4650, 4.9980), _V(-0.2429, -0.9686, -0.0523)},
	{"CabinR2", "cabin", _V(0.4930, 1.4680, 4.3510), _V(-0.2427, -0.9693, 0.0385)},
	{"CabinL1", "cabin", _V(-0.4930, 1.4660, 4.9980), _V(0.2428, -0.9688, -0.0503)},
	{"CabinL2", "cabin", _V(-0.4930, 1.4680, 4.3510), _V(0.2427, -0.9693, 0.0384)},
};
const int NLAMP = 37;

// ---- docking port (the ring slid out, as the nose animation leaves it at 1) and the pilot's eye
const VECTOR3 DOCK_POS = _V(0.0000, -0.3850, 9.8900), DOCK_DIR = _V(0.0000, 0.0000, 1.0000), DOCK_UP = _V(0.0000, 1.0000, 0.0000);
const VECTOR3 EYE = _V(0.0000, 1.1700, 5.7500);

// ---- touchdown: the wheels (gear down) or the belly (gear up) first, then the hull's outermost points
static const VECTOR3 WHEELS[3] = {_V(0.0000, -3.0700, 7.0000), _V(-3.0000, -3.0700, -0.6000), _V(3.0000, -3.0700, -0.6000)};
// the legs, in the order of WHEELS, as the mesh stands (gear up): the groups that slide with the wheel and the torque
// links, their pins on the cylinder (up), on the piston (lo) and between them (knee), the way the piston slides in (dir)
// and the links' axis (dir x the side the knee is on); the axle, about which wheel and tyre turn (+: rolling ahead)
struct Strut { UINT piston, linkU, linkL, turn[2]; VECTOR3 up, lo, knee, dir, axis, axle, spin; double radius; };
static const Strut STRUT[3] = {
	{G_GearNose_piston, G_GearNose_linkU, G_GearNose_linkL, {G_GearNose_tyre, G_GearNose_wheel}, _V(0.0000, -0.7984, 6.1851), _V(0.0000, -0.7525, 5.5919), _V(0.0000, -0.6172, 5.8923), _V(0.0000, -0.0872, 0.9962), _V(-1.0000, 0.0000, 0.0000), _V(0.0000, -0.7940, 5.2168), _V(1.0000, 0.0000, 0.0000), 0.33},
	{G_GearMainL_piston, G_GearMainL_linkU, G_GearMainL_linkL, {G_GearMainL_tyre, G_GearMainL_wheel}, _V(-2.0261, -0.7417, -0.5180), _V(-1.4021, -0.8319, -0.5240), _V(-1.7042, -0.7882, -0.3650), _V(-0.9898, 0.1428, 0.0000), _V(0.1428, 0.9898, 0.0000), _V(-0.9911, -0.8911, -0.6000), _V(0.1045, 0.9945, 0.0000), 0.37},
	{G_GearMainR_piston, G_GearMainR_linkU, G_GearMainR_linkL, {G_GearMainR_tyre, G_GearMainR_wheel}, _V(2.0261, -0.7417, -0.5180), _V(1.4021, -0.8319, -0.5240), _V(1.7042, -0.7882, -0.3650), _V(0.9898, 0.1428, 0.0000), _V(0.1428, -0.9898, 0.0000), _V(0.9911, -0.8911, -0.6000), _V(0.1045, -0.9945, 0.0000), 0.37},
};
static const VECTOR3 BELLY[3] = {_V(0.0040, -1.3700, 4.0560), _V(-1.0430, -1.3610, -2.0330), _V(1.0430, -1.3610, -2.0330)};
static const VECTOR3 HULLPT[] = {
	_V(0.0000, -0.5000, 10.4830),
	_V(-2.6600, -0.0500, -8.4560),
	_V(2.6600, -0.0500, -8.4560),
	_V(9.0870, 1.9850, -6.7860),
	_V(-9.0870, 1.9850, -6.7860),
	_V(9.0580, 1.9960, -7.9200),
	_V(-9.0580, 1.9960, -7.9200),
	_V(8.1390, -0.4430, -5.1450),
	_V(-8.1390, -0.4430, -5.1450),
	_V(8.2070, -0.2970, -4.5410),
	_V(-8.2070, -0.2970, -4.5410),
	_V(0.0000, 1.7190, 4.9290),
	_V(-1.4370, 0.5530, -8.4560),
	_V(1.4370, 0.5530, -8.4560),
	_V(-1.4500, -0.6370, -8.4560),
	_V(1.4500, -0.6370, -8.4560),
};
const int NHULLPT = 16;

// ---- measured from the mesh: the skin's cross-sections [m2] (seen along x, y, z), the principal moments
// of inertia per unit mass [m2] of the hull as a uniform solid (its volume 130.2 m3, centroid [0.001, -0.128, -0.049]),
// the bounding box
const VECTOR3 CROSS_SECTIONS = _V(45.2000, 153.7000, 16.2000);
const VECTOR3 PMI = _V(15.3400, 19.1800, 4.7300);
const VECTOR3 BOX_MIN = _V(-9.0870, -3.0700, -8.4600), BOX_MAX = _V(9.0870, 2.0150, 10.4830);

// ---- navigation lights: on the wing tips, the tail, atop the fins
const VECTOR3 LIGHT_LEFT = _V(-8.2700, -0.2480, -5.2880), LIGHT_RIGHT = _V(8.2700, -0.2480, -5.2880), LIGHT_TAIL = _V(-0.1500, -0.3780, -6.9000);
const VECTOR3 STROBE_LEFT = _V(-9.0130, 2.0150, -6.7860), STROBE_RIGHT = _V(9.0130, 2.0150, -6.7860);

// ---- where the masses are along z (the centre of mass the aerodynamics turn about): the break parts that have
// a mass of their own (Config/Damage/DeltaGliderV.cfg: their sum and its centre), the core part (the rest of
// the empty mass) and the hydrogen tanks (the Tanks group)
const double MASS_PARTS = 8580.0, MASS_PARTS_Z = -1.751, MASS_CORE_Z = 0.541, MASS_TANKS_Z = -0.838;

// ---- aerodynamics, measured from the hull (dgv_aero.py). Reference: the planform (the skin's shadow from
// above): area S, span B, mean aerodynamic chord C, its centroid at z = ZC. Moments are Orbiter's (F x r,
// about the origin): pitch positive nose up, per S C; yaw and roll per S B.
const double AERO_S = 153.660, AERO_B = 18.150, AERO_C = 11.013, AERO_ZC = -1.737;
// subsonic, a vortex lattice on the flat planform (Goethert rule for Mach): per radian of angle of attack the
// lift CLa, acting at z = zac; per radian of both elevons (trailing edge down) the lift CLe at z = zce; per
// radian of one elevon the rolling moment Cre
struct AeroSub { double M, CLa, zac, CLe, zce, Cre; };
static const AeroSub AERO_SUB[] = {
	{0.00, 2.3924, -0.4772, 0.3258, -4.2151, 0.0407},
	{0.30, 2.4293, -0.5006, 0.3342, -4.2560, 0.0416},
	{0.60, 2.5594, -0.5853, 0.3662, -4.4098, 0.0450},
	{0.80, 2.7445, -0.7135, 0.4199, -4.6562, 0.0505},
	{0.90, 2.9099, -0.8377, 0.4797, -4.9052, 0.0564},
};
const int NAERO_SUB = 5;
// hypersonic, Newtonian impact on the skin the flow reaches (Cp = 1.84 sin^2): over the angle of attack [deg]
// the normal force (+y), the axial force (-z) and the pitching moment about the origin; over the sideslip
// [deg] (Orbiter's beta, at zero angle of attack) the side force (+x), the axial force, yaw and roll
struct AeroPitch { double alpha, CN, CA, Cm; };
static const AeroPitch AERO_NEWTON[] = {
	{-180, -0.0017, -0.0603, 0.0004},
	{-170, -0.0698, -0.0632, 0.0245},
	{-160, -0.2065, -0.0669, 0.0624},
	{-150, -0.4043, -0.0684, 0.1107},
	{-140, -0.6439, -0.0662, 0.1628},
	{-130, -0.8930, -0.0562, 0.2109},
	{-120, -1.1312, -0.0396, 0.2525},
	{-110, -1.3228, -0.0231, 0.2794},
	{-100, -1.4483, -0.0053, 0.2896},
	{-90, -1.4898, 0.0109, 0.2805},
	{-80, -1.4518, 0.0256, 0.2604},
	{-70, -1.3240, 0.0393, 0.2225},
	{-60, -1.1352, 0.0469, 0.1784},
	{-50, -0.9008, 0.0497, 0.1297},
	{-40, -0.6470, 0.0490, 0.0794},
	{-30, -0.4086, 0.0455, 0.0378},
	{-20, -0.2105, 0.0357, 0.0063},
	{-10, -0.0776, 0.0242, -0.0084},
	{0, -0.0117, 0.0171, -0.0056},
	{10, 0.0572, 0.0147, -0.0001},
	{20, 0.2065, 0.0182, -0.0112},
	{30, 0.4262, 0.0197, -0.0388},
	{40, 0.6950, 0.0256, -0.0799},
	{50, 0.9802, 0.0222, -0.1263},
	{60, 1.2483, 0.0196, -0.1739},
	{70, 1.4683, 0.0136, -0.2172},
	{80, 1.6130, 0.0062, -0.2507},
	{90, 1.6620, -0.0033, -0.2706},
	{100, 1.6185, -0.0140, -0.2800},
	{110, 1.4778, -0.0258, -0.2687},
	{120, 1.2627, -0.0396, -0.2423},
	{130, 0.9999, -0.0525, -0.2046},
	{140, 0.7165, -0.0612, -0.1583},
	{150, 0.4479, -0.0697, -0.1095},
	{160, 0.2245, -0.0670, -0.0631},
	{170, 0.0733, -0.0609, -0.0255},
	{180, -0.0017, -0.0603, 0.0004},
};
const int NAERO_NEWTON = 37;
struct AeroSide { double beta, CY, CA, Cn, Cl; };
static const AeroSide AERO_NEWTON_SIDE[] = {
	{0, 0.0002, 0.0171, 0.0001, 0.0000},
	{10, 0.0345, 0.0190, -0.0041, 0.0007},
	{20, 0.0791, 0.0246, -0.0051, 0.0027},
	{30, 0.1280, 0.0315, -0.0062, 0.0043},
	{40, 0.1758, 0.0374, -0.0080, 0.0045},
	{50, 0.2302, 0.0423, -0.0059, 0.0071},
	{60, 0.2715, 0.0436, -0.0056, 0.0095},
	{70, 0.3011, 0.0416, -0.0039, 0.0128},
	{80, 0.3163, 0.0396, -0.0004, 0.0164},
	{90, 0.2893, 0.0374, -0.0041, 0.0114},
};
const int NAERO_NEWTON_SIDE = 10;
// a fin: its area [m2] (one face), span, cant from upright [deg], lift slope [/rad] (the wing an end plate at
// its root) and its quarter chord's place; the body inboard of the fins: the apparent volume for a sideways
// flow (sum of pi (h/2)^2 dz, h its height), its centre, its side area and that area's centre
const double FIN_AREA = 7.255, FIN_SPAN = 2.784, FIN_CANT = 22.71, FIN_SLOPE = 2.2072, FIN_Z = -5.683, FIN_Y = 0.585;
const double BODY_VLAT = 74.22, BODY_ZLAT = 1.472, BODY_SIDE = 40.25, BODY_SIDE_Z = 1.125;
const double ELEVON_MAX = 30.0, ELEVON_AREA = 2.295;     // [deg] travel; [m2] one elevon, from above

} // namespace dgvhull
