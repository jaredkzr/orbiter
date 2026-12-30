// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A page of the DeltaGlider V's modelled panel (Meshes/DeltaGliderV/dgvp_sys.msh): its groups, controls and displays.
// Written by Utils/VesselKit/DeltaGliderV/blender/dgv_panel.py. Do not edit by hand.
//
// Vessel frame, metres. A control moves from the pose it is modelled in: toggles down, guards shut, keys out, knobs at their
// middle (12 o'clock: 0.5), rotaries at their first position (0), circuit breakers in, levers at 0 (LeverAirbrake and the wheel
// brakes at their upper end, axis down).
// Levers, keys, buttons and breakers slide `travel` metres along `axis`; toggles, guards, knobs, rotaries and wheels turn `travel`
// radians about `axis` through `pivot`, by v' = v cos a + (axis x v) sin a + axis (axis . v)(1 - cos a) with the cross product
// written out in these components (as DgvHull.h's hinges).
// Main levers: `travel` up to MAX, MAIN_RETRO down to full retro. Knobs: `travel` is the whole range, half of it to each side,
// clockwise more. Rotaries: `stops` positions evenly over `travel`, clockwise. Wheels: `travel` is one turn (WheelTrim:
// a positive turn moves its front up; WheelVS, WheelZoom: to the left); they look the same every STEP_. quad: top left, top right, bottom left, bottom right as
// the pilot sees them.
// DISPLAY: flat pieces of black glass, all on texture T_Dyn (DYN_W x DYN_H), each at its rectangle there [texels; x1, y1 exclusive],
// v down, equally scaled in both directions. The Mfd..Display groups have uv 0..1. Lit.. and Lamp.. groups are shown only while lit.
// Ink: the plates' lettering; its material's emission is the light behind it (not additive).

#ifndef __DGVPANELSYS_H
#define __DGVPANELSYS_H

#include "Orbitersdk.h"

namespace dgvsys {

const UINT NGRP = 61;
const UINT G_Parts = 0;
const UINT G_Parts1 = 1;
const UINT G_Face_slate = 2;
const UINT G_TogBattery = 3;
const UINT G_TogTieAB = 4;
const UINT G_TogTieBE = 5;
const UINT G_TogTieAE = 6;
const UINT G_TogAvionics = 7;
const UINT G_TogHud = 8;
const UINT G_TogDispL = 9;
const UINT G_TogDispR = 10;
const UINT G_BtnAutoStart = 11;
const UINT G_TogShutdown = 12;
const UINT G_GuardShutdown = 13;
const UINT G_KeyLampTest = 14;
const UINT G_KeyCallouts = 15;
const UINT G_BrkAvionics = 16;
const UINT G_BrkHud = 17;
const UINT G_BrkDispL = 18;
const UINT G_BrkDispR = 19;
const UINT G_BrkO2 = 20;
const UINT G_BrkScrubber = 21;
const UINT G_BrkRcsV = 22;
const UINT G_BrkMainV = 23;
const UINT G_BrkRxPump = 24;
const UINT G_BrkBay = 25;
const UINT G_BrkAuxV = 26;
const UINT G_BrkHydraulic = 27;
const UINT G_BrkCabinPump = 28;
const UINT G_BrkLights = 29;
const UINT G_BrkHeater = 30;
const UINT G_BrkWindshield = 31;
const UINT G_TogMainV = 32;
const UINT G_TogHoverV = 33;
const UINT G_TogRcsV = 34;
const UINT G_TogHydraulic = 35;
const UINT G_TogDump = 36;
const UINT G_GuardDump = 37;
const UINT G_TogRadiator = 38;
const UINT G_TogRxPump = 39;
const UINT G_TogCabinPump = 40;
const UINT G_TogHeater = 41;
const UINT G_TogWindshield = 42;
const UINT G_RotCabinTemp = 43;
const UINT G_TogO2 = 44;
const UINT G_TogScrubber = 45;
const UINT G_TogLockInner = 46;
const UINT G_TogLockOuter = 47;
const UINT G_GuardLockOuter = 48;
const UINT G_TogCabVent = 49;
const UINT G_GuardCabVent = 50;
const UINT G_TogHatch = 51;
const UINT G_TogNoseInner = 52;
const UINT G_TogNoseOuter = 53;
const UINT G_GuardNoseOuter = 54;
const UINT G_LitKeyLampTest = 55;
const UINT G_LitKeyCallouts = 56;
const UINT G_Displays = 57;
const UINT G_Wear = 58;
const UINT G_Ink = 59;
const UINT G_Glass = 60;

// textures (1-based, as in the mesh file)
const UINT T_Dyn = 4;
const int DYN_W = 2048, DYN_H = 1024;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.95640, 6.48840}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};
const double SCALE = 0.800;     // of the page: its drawing's pixel is 0.62 mm times this

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"TogBattery", G_TogBattery, {-0.40920, 1.03100, 6.50903}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.42110, 1.04601, 6.50743}, {-0.39730, 1.04601, 6.50743}, {-0.42110, 1.01850, 6.49902}, {-0.39730, 1.01850, 6.49902}}, 0},
	{"TogTieAB", G_TogTieAB, {-0.25544, 1.03100, 6.50903}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.26734, 1.04601, 6.50743}, {-0.24354, 1.04601, 6.50743}, {-0.26734, 1.01850, 6.49902}, {-0.24354, 1.01850, 6.49902}}, 0},
	{"TogTieBE", G_TogTieBE, {-0.14136, 1.03100, 6.50903}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.15326, 1.04601, 6.50743}, {-0.12946, 1.04601, 6.50743}, {-0.15326, 1.01850, 6.49902}, {-0.12946, 1.01850, 6.49902}}, 0},
	{"TogTieAE", G_TogTieAE, {-0.02728, 1.03100, 6.50903}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.03918, 1.04601, 6.50743}, {-0.01538, 1.04601, 6.50743}, {-0.03918, 1.01850, 6.49902}, {-0.01538, 1.01850, 6.49902}}, 0},
	{"TogAvionics", G_TogAvionics, {-0.44342, 0.96934, 6.49018}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.45533, 0.98435, 6.48858}, {-0.43152, 0.98435, 6.48858}, {-0.45533, 0.95684, 6.48017}, {-0.43152, 0.95684, 6.48017}}, 0},
	{"TogHud", G_TogHud, {-0.39779, 0.96934, 6.49018}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.40970, 0.98435, 6.48858}, {-0.38589, 0.98435, 6.48858}, {-0.40970, 0.95684, 6.48017}, {-0.38589, 0.95684, 6.48017}}, 0},
	{"TogDispL", G_TogDispL, {-0.35216, 0.96934, 6.49018}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.36406, 0.98435, 6.48858}, {-0.34026, 0.98435, 6.48858}, {-0.36406, 0.95684, 6.48017}, {-0.34026, 0.95684, 6.48017}}, 0},
	{"TogDispR", G_TogDispR, {-0.30653, 0.96934, 6.49018}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.31843, 0.98435, 6.48858}, {-0.29462, 0.98435, 6.48858}, {-0.31843, 0.95684, 6.48017}, {-0.29462, 0.95684, 6.48017}}, 0},
	{"BtnAutoStart", G_BtnAutoStart, {-0.22816, 0.97228, 6.49075}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.25445, 0.98509, 6.49466}, {-0.20187, 0.98509, 6.49466}, {-0.25445, 0.95947, 6.48683}, {-0.20187, 0.95947, 6.48683}}, 0},
	{"TogShutdown", G_TogShutdown, {-0.17558, 0.97029, 6.49047}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.18749, 0.98530, 6.48887}, {-0.16368, 0.98530, 6.48887}, {-0.18749, 0.95779, 6.48046}, {-0.16368, 0.95779, 6.48046}}, 0},
	{"GuardShutdown", G_GuardShutdown, {-0.17558, 0.98347, 6.49316}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.18600, 0.98683, 6.48557}, {-0.16517, 0.98683, 6.48557}, {-0.18600, 0.95884, 6.47702}, {-0.16517, 0.95884, 6.47702}}, 0},
	{"KeyLampTest", G_KeyLampTest, {-0.09920, 0.97251, 6.48998}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.12549, 0.98532, 6.49390}, {-0.07291, 0.98532, 6.49390}, {-0.12549, 0.95971, 6.48606}, {-0.07291, 0.95971, 6.48606}}, 0},
	{"KeyCallouts", G_KeyCallouts, {-0.02976, 0.97251, 6.48998}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.05605, 0.98532, 6.49390}, {-0.00347, 0.98532, 6.49390}, {-0.05605, 0.95971, 6.48606}, {-0.00347, 0.95971, 6.48606}}, 0},
	{"BrkAvionics", G_BrkAvionics, {-0.44640, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.45384, 0.93504, 6.47685}, {-0.43896, 0.93504, 6.47685}, {-0.45384, 0.92081, 6.47250}, {-0.43896, 0.92081, 6.47250}}, 0},
	{"BrkHud", G_BrkHud, {-0.41218, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.41962, 0.93504, 6.47685}, {-0.40474, 0.93504, 6.47685}, {-0.41962, 0.92081, 6.47250}, {-0.40474, 0.92081, 6.47250}}, 0},
	{"BrkDispL", G_BrkDispL, {-0.37795, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.38539, 0.93504, 6.47685}, {-0.37051, 0.93504, 6.47685}, {-0.38539, 0.92081, 6.47250}, {-0.37051, 0.92081, 6.47250}}, 0},
	{"BrkDispR", G_BrkDispR, {-0.34373, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.35117, 0.93504, 6.47685}, {-0.33629, 0.93504, 6.47685}, {-0.35117, 0.92081, 6.47250}, {-0.33629, 0.92081, 6.47250}}, 0},
	{"BrkO2", G_BrkO2, {-0.30950, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.31694, 0.93504, 6.47685}, {-0.30206, 0.93504, 6.47685}, {-0.31694, 0.92081, 6.47250}, {-0.30206, 0.92081, 6.47250}}, 0},
	{"BrkScrubber", G_BrkScrubber, {-0.27528, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.28272, 0.93504, 6.47685}, {-0.26784, 0.93504, 6.47685}, {-0.28272, 0.92081, 6.47250}, {-0.26784, 0.92081, 6.47250}}, 0},
	{"BrkRcsV", G_BrkRcsV, {-0.24106, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.24850, 0.93504, 6.47685}, {-0.23362, 0.93504, 6.47685}, {-0.24850, 0.92081, 6.47250}, {-0.23362, 0.92081, 6.47250}}, 0},
	{"BrkMainV", G_BrkMainV, {-0.20683, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.21427, 0.93504, 6.47685}, {-0.19939, 0.93504, 6.47685}, {-0.21427, 0.92081, 6.47250}, {-0.19939, 0.92081, 6.47250}}, 0},
	{"BrkRxPump", G_BrkRxPump, {-0.17261, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.18005, 0.93504, 6.47685}, {-0.16517, 0.93504, 6.47685}, {-0.18005, 0.92081, 6.47250}, {-0.16517, 0.92081, 6.47250}}, 0},
	{"BrkBay", G_BrkBay, {-0.13838, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.14582, 0.93504, 6.47685}, {-0.13094, 0.93504, 6.47685}, {-0.14582, 0.92081, 6.47250}, {-0.13094, 0.92081, 6.47250}}, 0},
	{"BrkAuxV", G_BrkAuxV, {-0.10416, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.11160, 0.93504, 6.47685}, {-0.09672, 0.93504, 6.47685}, {-0.11160, 0.92081, 6.47250}, {-0.09672, 0.92081, 6.47250}}, 0},
	{"BrkHydraulic", G_BrkHydraulic, {-0.06994, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.07738, 0.93504, 6.47685}, {-0.06250, 0.93504, 6.47685}, {-0.07738, 0.92081, 6.47250}, {-0.06250, 0.92081, 6.47250}}, 0},
	{"BrkCabinPump", G_BrkCabinPump, {-0.03571, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.04315, 0.93504, 6.47685}, {-0.02827, 0.93504, 6.47685}, {-0.04315, 0.92081, 6.47250}, {-0.02827, 0.92081, 6.47250}}, 0},
	{"BrkLights", G_BrkLights, {-0.00149, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.00893, 0.93504, 6.47685}, {0.00595, 0.93504, 6.47685}, {-0.00893, 0.92081, 6.47250}, {0.00595, 0.92081, 6.47250}}, 0},
	{"BrkHeater", G_BrkHeater, {0.03274, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{0.02530, 0.93504, 6.47685}, {0.04018, 0.93504, 6.47685}, {0.02530, 0.92081, 6.47250}, {0.04018, 0.92081, 6.47250}}, 0},
	{"BrkWindshield", G_BrkWindshield, {0.06696, 0.92792, 6.47467}, {0.00000, -0.29237, 0.95630}, 0.00360, {{0.05952, 0.93504, 6.47685}, {0.07440, 0.93504, 6.47685}, {0.05952, 0.92081, 6.47250}, {0.07440, 0.92081, 6.47250}}, 0},
	{"TogMainV", G_TogMainV, {0.13194, 1.04998, 6.51483}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.12003, 1.06499, 6.51323}, {0.14384, 1.06499, 6.51323}, {0.12003, 1.03748, 6.50482}, {0.14384, 1.03748, 6.50482}}, 0},
	{"TogHoverV", G_TogHoverV, {0.18848, 1.04998, 6.51483}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.17658, 1.06499, 6.51323}, {0.20038, 1.06499, 6.51323}, {0.17658, 1.03748, 6.50482}, {0.20038, 1.03748, 6.50482}}, 0},
	{"TogRcsV", G_TogRcsV, {0.24502, 1.04998, 6.51483}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.23312, 1.06499, 6.51323}, {0.25693, 1.06499, 6.51323}, {0.23312, 1.03748, 6.50482}, {0.25693, 1.03748, 6.50482}}, 0},
	{"TogHydraulic", G_TogHydraulic, {0.30157, 1.04998, 6.51483}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.28966, 1.06499, 6.51323}, {0.31347, 1.06499, 6.51323}, {0.28966, 1.03748, 6.50482}, {0.31347, 1.03748, 6.50482}}, 0},
	{"TogDump", G_TogDump, {0.41168, 1.04998, 6.51483}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.39978, 1.06499, 6.51323}, {0.42358, 1.06499, 6.51323}, {0.39978, 1.03748, 6.50482}, {0.42358, 1.03748, 6.50482}}, 0},
	{"GuardDump", G_GuardDump, {0.41168, 1.06316, 6.51753}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.40126, 1.06651, 6.50994}, {0.42210, 1.06651, 6.50994}, {0.40126, 1.03853, 6.50138}, {0.42210, 1.03853, 6.50138}}, 0},
	{"TogRadiator", G_TogRadiator, {-0.44541, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.45731, 0.85344, 6.44856}, {-0.43350, 0.85344, 6.44856}, {-0.45731, 0.82593, 6.44015}, {-0.43350, 0.82593, 6.44015}}, 0},
	{"TogRxPump", G_TogRxPump, {-0.40176, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.41366, 0.85344, 6.44856}, {-0.38986, 0.85344, 6.44856}, {-0.41366, 0.82593, 6.44015}, {-0.38986, 0.82593, 6.44015}}, 0},
	{"TogCabinPump", G_TogCabinPump, {-0.35811, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.37002, 0.85344, 6.44856}, {-0.34621, 0.85344, 6.44856}, {-0.37002, 0.82593, 6.44015}, {-0.34621, 0.82593, 6.44015}}, 0},
	{"TogHeater", G_TogHeater, {-0.31446, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.32637, 0.85344, 6.44856}, {-0.30256, 0.85344, 6.44856}, {-0.32637, 0.82593, 6.44015}, {-0.30256, 0.82593, 6.44015}}, 0},
	{"TogWindshield", G_TogWindshield, {-0.27082, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.28272, 0.85344, 6.44856}, {-0.25891, 0.85344, 6.44856}, {-0.28272, 0.82593, 6.44015}, {-0.25891, 0.82593, 6.44015}}, 0},
	{"RotCabinTemp", G_RotCabinTemp, {-0.21824, 0.83592, 6.45157}, {0.00000, 0.29237, -0.95630}, 3.83972, {{-0.23213, 0.85202, 6.44812}, {-0.20435, 0.85202, 6.44812}, {-0.23213, 0.82498, 6.43986}, {-0.20435, 0.82498, 6.43986}}, 5},
	{"TogO2", G_TogO2, {-0.04662, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.05853, 0.85344, 6.44856}, {-0.03472, 0.85344, 6.44856}, {-0.05853, 0.82593, 6.44015}, {-0.03472, 0.82593, 6.44015}}, 0},
	{"TogScrubber", G_TogScrubber, {-0.04662, 0.75779, 6.42550}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.05853, 0.77280, 6.42390}, {-0.03472, 0.77280, 6.42390}, {-0.05853, 0.74529, 6.41549}, {-0.03472, 0.74529, 6.41549}}, 0},
	{"TogLockInner", G_TogLockInner, {0.17062, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.15872, 0.85344, 6.44856}, {0.18253, 0.85344, 6.44856}, {0.15872, 0.82593, 6.44015}, {0.18253, 0.82593, 6.44015}}, 0},
	{"TogLockOuter", G_TogLockOuter, {0.22518, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.21328, 0.85344, 6.44856}, {0.23709, 0.85344, 6.44856}, {0.21328, 0.82593, 6.44015}, {0.23709, 0.82593, 6.44015}}, 0},
	{"GuardLockOuter", G_GuardLockOuter, {0.22518, 0.85161, 6.45285}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.21477, 0.85497, 6.44526}, {0.23560, 0.85497, 6.44526}, {0.21477, 0.82698, 6.43670}, {0.23560, 0.82698, 6.43670}}, 0},
	{"TogCabVent", G_TogCabVent, {0.27974, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.26784, 0.85344, 6.44856}, {0.29165, 0.85344, 6.44856}, {0.26784, 0.82593, 6.44015}, {0.29165, 0.82593, 6.44015}}, 0},
	{"GuardCabVent", G_GuardCabVent, {0.27974, 0.85161, 6.45285}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.26933, 0.85497, 6.44526}, {0.29016, 0.85497, 6.44526}, {0.26933, 0.82698, 6.43670}, {0.29016, 0.82698, 6.43670}}, 0},
	{"TogHatch", G_TogHatch, {0.33430, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.32240, 0.85344, 6.44856}, {0.34621, 0.85344, 6.44856}, {0.32240, 0.82593, 6.44015}, {0.34621, 0.82593, 6.44015}}, 0},
	{"TogNoseInner", G_TogNoseInner, {0.38886, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.37696, 0.85344, 6.44856}, {0.40077, 0.85344, 6.44856}, {0.37696, 0.82593, 6.44015}, {0.40077, 0.82593, 6.44015}}, 0},
	{"TogNoseOuter", G_TogNoseOuter, {0.44342, 0.83843, 6.45016}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.43152, 0.85344, 6.44856}, {0.45533, 0.85344, 6.44856}, {0.43152, 0.82593, 6.44015}, {0.45533, 0.82593, 6.44015}}, 0},
	{"GuardNoseOuter", G_GuardNoseOuter, {0.44342, 0.85161, 6.45285}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.43301, 0.85497, 6.44526}, {0.45384, 0.85497, 6.44526}, {0.43301, 0.82698, 6.43670}, {0.45384, 0.82698, 6.43670}}, 0},
};
const int NCONTROL = 52;

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"Caution", G_Displays, 0, 491, 2022, 647},
	{"Battery", G_Displays, 664, 649, 960, 693},
	{"WinBusA", G_Displays, 962, 649, 1178, 693},
	{"WinBusB", G_Displays, 1180, 649, 1396, 693},
	{"WinBusEss", G_Displays, 1398, 649, 1614, 693},
	{"ReactorOutput", G_Displays, 1404, 0, 1712, 248},
	{"WinDump", G_Displays, 1616, 649, 1796, 693},
	{"Propellant", G_Displays, 700, 0, 1402, 315},
	{"WinRadiator", G_Displays, 1798, 649, 1978, 693},
	{"Temperatures", G_Displays, 0, 0, 261, 489},
	{"Atmosphere", G_Displays, 263, 0, 698, 489},
	{"WinLockInner", G_Displays, 0, 707, 180, 751},
	{"WinLockOuter", G_Displays, 182, 707, 362, 751},
	{"WinCabVent", G_Displays, 364, 707, 544, 751},
	{"WinHatch", G_Displays, 546, 707, 726, 751},
	{"WinNoseInner", G_Displays, 728, 707, 908, 751},
	{"WinNoseOuter", G_Displays, 910, 707, 1090, 751},
	{"ReadCabin", G_Displays, 0, 649, 164, 705},
	{"ReadLock", G_Displays, 166, 649, 330, 705},
	{"ReadNose", G_Displays, 332, 649, 496, 705},
	{"ReadExt", G_Displays, 498, 649, 662, 705},
};
const int NDISPLAY = 21;

// the lit parts: shown only while lit
struct LitGroup { const char *name; UINT group; };
const LitGroup LIT[] = {
	{"LitKeyLampTest", G_LitKeyLampTest},
	{"LitKeyCallouts", G_LitKeyCallouts},
};
const int NLIT = 2;

} // namespace dgvsys

#endif // !__DGVPANELSYS_H
