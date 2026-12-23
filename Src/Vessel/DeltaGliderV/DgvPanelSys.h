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

const UINT NGRP = 56;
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
const UINT G_BtnMasterShutdown = 12;
const UINT G_KeyLampTest = 13;
const UINT G_BrkAvionics = 14;
const UINT G_BrkHud = 15;
const UINT G_BrkDispL = 16;
const UINT G_BrkDispR = 17;
const UINT G_BrkO2 = 18;
const UINT G_BrkScrubber = 19;
const UINT G_BrkRcsV = 20;
const UINT G_BrkMainV = 21;
const UINT G_BrkRxPump = 22;
const UINT G_BrkBay = 23;
const UINT G_BrkAuxV = 24;
const UINT G_BrkHydraulic = 25;
const UINT G_BrkCabinPump = 26;
const UINT G_BrkLights = 27;
const UINT G_BrkHeater = 28;
const UINT G_BrkWindshield = 29;
const UINT G_TogMainV = 30;
const UINT G_TogHoverV = 31;
const UINT G_TogRcsV = 32;
const UINT G_TogHydraulic = 33;
const UINT G_TogDump = 34;
const UINT G_GuardDump = 35;
const UINT G_TogRadiator = 36;
const UINT G_TogRxPump = 37;
const UINT G_TogCabinPump = 38;
const UINT G_TogHeater = 39;
const UINT G_TogWindshield = 40;
const UINT G_RotCabinTemp = 41;
const UINT G_TogO2 = 42;
const UINT G_TogScrubber = 43;
const UINT G_TogLockInner = 44;
const UINT G_TogLockOuter = 45;
const UINT G_GuardLockOuter = 46;
const UINT G_TogCabVent = 47;
const UINT G_GuardCabVent = 48;
const UINT G_LitKeyLampTest = 49;
const UINT G_Displays = 50;
const UINT G_Wear = 51;
const UINT G_Ink = 52;
const UINT G_Glass = 53;
const UINT G_SideParts = 54;
const UINT G_SideFace_slate = 55;

// textures (1-based, as in the mesh file)
const UINT T_Dyn = 4;
const int DYN_W = 2048, DYN_H = 2048;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.95640, 6.48840}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};
const double SCALE = 0.800;     // of the page: its drawing's pixel is 0.62 mm times this

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"TogBattery", G_TogBattery, {-0.40920, 1.13156, 6.53978}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.42110, 1.14657, 6.53818}, {-0.39730, 1.14657, 6.53818}, {-0.42110, 1.11906, 6.52976}, {-0.39730, 1.11906, 6.52976}}, 0},
	{"TogTieAB", G_TogTieAB, {-0.25544, 1.13156, 6.53978}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.26734, 1.14657, 6.53818}, {-0.24354, 1.14657, 6.53818}, {-0.26734, 1.11906, 6.52976}, {-0.24354, 1.11906, 6.52976}}, 0},
	{"TogTieBE", G_TogTieBE, {-0.14136, 1.13156, 6.53978}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.15326, 1.14657, 6.53818}, {-0.12946, 1.14657, 6.53818}, {-0.15326, 1.11906, 6.52976}, {-0.12946, 1.11906, 6.52976}}, 0},
	{"TogTieAE", G_TogTieAE, {-0.02728, 1.13156, 6.53978}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.03918, 1.14657, 6.53818}, {-0.01538, 1.14657, 6.53818}, {-0.03918, 1.11906, 6.52976}, {-0.01538, 1.11906, 6.52976}}, 0},
	{"TogAvionics", G_TogAvionics, {-0.44342, 1.06990, 6.52092}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.45533, 1.08491, 6.51932}, {-0.43152, 1.08491, 6.51932}, {-0.45533, 1.05740, 6.51091}, {-0.43152, 1.05740, 6.51091}}, 0},
	{"TogHud", G_TogHud, {-0.39779, 1.06990, 6.52092}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.40970, 1.08491, 6.51932}, {-0.38589, 1.08491, 6.51932}, {-0.40970, 1.05740, 6.51091}, {-0.38589, 1.05740, 6.51091}}, 0},
	{"TogDispL", G_TogDispL, {-0.35216, 1.06990, 6.52092}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.36406, 1.08491, 6.51932}, {-0.34026, 1.08491, 6.51932}, {-0.36406, 1.05740, 6.51091}, {-0.34026, 1.05740, 6.51091}}, 0},
	{"TogDispR", G_TogDispR, {-0.30653, 1.06990, 6.52092}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.31843, 1.08491, 6.51932}, {-0.29462, 1.08491, 6.51932}, {-0.31843, 1.05740, 6.51091}, {-0.29462, 1.05740, 6.51091}}, 0},
	{"BtnAutoStart", G_BtnAutoStart, {-0.22816, 1.07284, 6.52149}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.25445, 1.08564, 6.52540}, {-0.20187, 1.08564, 6.52540}, {-0.25445, 1.06003, 6.51757}, {-0.20187, 1.06003, 6.51757}}, 0},
	{"BtnMasterShutdown", G_BtnMasterShutdown, {-0.14880, 1.07284, 6.52149}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.17509, 1.08564, 6.52540}, {-0.12251, 1.08564, 6.52540}, {-0.17509, 1.06003, 6.51757}, {-0.12251, 1.06003, 6.51757}}, 0},
	{"KeyLampTest", G_KeyLampTest, {-0.07440, 1.07307, 6.52072}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.10069, 1.08588, 6.52464}, {-0.04811, 1.08588, 6.52464}, {-0.10069, 1.06026, 6.51681}, {-0.04811, 1.06026, 6.51681}}, 0},
	{"BrkAvionics", G_BrkAvionics, {-0.44640, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.45384, 1.03559, 6.50759}, {-0.43896, 1.03559, 6.50759}, {-0.45384, 1.02136, 6.50324}, {-0.43896, 1.02136, 6.50324}}, 0},
	{"BrkHud", G_BrkHud, {-0.41218, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.41962, 1.03559, 6.50759}, {-0.40474, 1.03559, 6.50759}, {-0.41962, 1.02136, 6.50324}, {-0.40474, 1.02136, 6.50324}}, 0},
	{"BrkDispL", G_BrkDispL, {-0.37795, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.38539, 1.03559, 6.50759}, {-0.37051, 1.03559, 6.50759}, {-0.38539, 1.02136, 6.50324}, {-0.37051, 1.02136, 6.50324}}, 0},
	{"BrkDispR", G_BrkDispR, {-0.34373, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.35117, 1.03559, 6.50759}, {-0.33629, 1.03559, 6.50759}, {-0.35117, 1.02136, 6.50324}, {-0.33629, 1.02136, 6.50324}}, 0},
	{"BrkO2", G_BrkO2, {-0.30950, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.31694, 1.03559, 6.50759}, {-0.30206, 1.03559, 6.50759}, {-0.31694, 1.02136, 6.50324}, {-0.30206, 1.02136, 6.50324}}, 0},
	{"BrkScrubber", G_BrkScrubber, {-0.27528, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.28272, 1.03559, 6.50759}, {-0.26784, 1.03559, 6.50759}, {-0.28272, 1.02136, 6.50324}, {-0.26784, 1.02136, 6.50324}}, 0},
	{"BrkRcsV", G_BrkRcsV, {-0.24106, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.24850, 1.03559, 6.50759}, {-0.23362, 1.03559, 6.50759}, {-0.24850, 1.02136, 6.50324}, {-0.23362, 1.02136, 6.50324}}, 0},
	{"BrkMainV", G_BrkMainV, {-0.20683, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.21427, 1.03559, 6.50759}, {-0.19939, 1.03559, 6.50759}, {-0.21427, 1.02136, 6.50324}, {-0.19939, 1.02136, 6.50324}}, 0},
	{"BrkRxPump", G_BrkRxPump, {-0.17261, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.18005, 1.03559, 6.50759}, {-0.16517, 1.03559, 6.50759}, {-0.18005, 1.02136, 6.50324}, {-0.16517, 1.02136, 6.50324}}, 0},
	{"BrkBay", G_BrkBay, {-0.13838, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.14582, 1.03559, 6.50759}, {-0.13094, 1.03559, 6.50759}, {-0.14582, 1.02136, 6.50324}, {-0.13094, 1.02136, 6.50324}}, 0},
	{"BrkAuxV", G_BrkAuxV, {-0.10416, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.11160, 1.03559, 6.50759}, {-0.09672, 1.03559, 6.50759}, {-0.11160, 1.02136, 6.50324}, {-0.09672, 1.02136, 6.50324}}, 0},
	{"BrkHydraulic", G_BrkHydraulic, {-0.06994, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.07738, 1.03559, 6.50759}, {-0.06250, 1.03559, 6.50759}, {-0.07738, 1.02136, 6.50324}, {-0.06250, 1.02136, 6.50324}}, 0},
	{"BrkCabinPump", G_BrkCabinPump, {-0.03571, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.04315, 1.03559, 6.50759}, {-0.02827, 1.03559, 6.50759}, {-0.04315, 1.02136, 6.50324}, {-0.02827, 1.02136, 6.50324}}, 0},
	{"BrkLights", G_BrkLights, {-0.00149, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{-0.00893, 1.03559, 6.50759}, {0.00595, 1.03559, 6.50759}, {-0.00893, 1.02136, 6.50324}, {0.00595, 1.02136, 6.50324}}, 0},
	{"BrkHeater", G_BrkHeater, {0.03274, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{0.02530, 1.03559, 6.50759}, {0.04018, 1.03559, 6.50759}, {0.02530, 1.02136, 6.50324}, {0.04018, 1.02136, 6.50324}}, 0},
	{"BrkWindshield", G_BrkWindshield, {0.06696, 1.02848, 6.50542}, {0.00000, -0.29237, 0.95630}, 0.00360, {{0.05952, 1.03559, 6.50759}, {0.07440, 1.03559, 6.50759}, {0.05952, 1.02136, 6.50324}, {0.07440, 1.02136, 6.50324}}, 0},
	{"TogMainV", G_TogMainV, {0.12896, 1.15053, 6.54558}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.11706, 1.16554, 6.54398}, {0.14086, 1.16554, 6.54398}, {0.11706, 1.13803, 6.53557}, {0.14086, 1.13803, 6.53557}}, 0},
	{"TogHoverV", G_TogHoverV, {0.18253, 1.15053, 6.54558}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.17062, 1.16554, 6.54398}, {0.19443, 1.16554, 6.54398}, {0.17062, 1.13803, 6.53557}, {0.19443, 1.13803, 6.53557}}, 0},
	{"TogRcsV", G_TogRcsV, {0.23610, 1.15053, 6.54558}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.22419, 1.16554, 6.54398}, {0.24800, 1.16554, 6.54398}, {0.22419, 1.13803, 6.53557}, {0.24800, 1.13803, 6.53557}}, 0},
	{"TogHydraulic", G_TogHydraulic, {0.28966, 1.15053, 6.54558}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.27776, 1.16554, 6.54398}, {0.30157, 1.16554, 6.54398}, {0.27776, 1.13803, 6.53557}, {0.30157, 1.13803, 6.53557}}, 0},
	{"TogDump", G_TogDump, {0.41168, 1.15053, 6.54558}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.39978, 1.16554, 6.54398}, {0.42358, 1.16554, 6.54398}, {0.39978, 1.13803, 6.53557}, {0.42358, 1.13803, 6.53557}}, 0},
	{"GuardDump", G_GuardDump, {0.41168, 1.16371, 6.54827}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.40126, 1.16707, 6.54068}, {0.42210, 1.16707, 6.54068}, {0.40126, 1.13909, 6.53212}, {0.42210, 1.13909, 6.53212}}, 0},
	{"TogRadiator", G_TogRadiator, {-0.44045, 0.94373, 6.48235}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.45235, 0.95874, 6.48075}, {-0.42854, 0.95874, 6.48075}, {-0.45235, 0.93123, 6.47234}, {-0.42854, 0.93123, 6.47234}}, 0},
	{"TogRxPump", G_TogRxPump, {-0.39482, 0.94373, 6.48235}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.40672, 0.95874, 6.48075}, {-0.38291, 0.95874, 6.48075}, {-0.40672, 0.93123, 6.47234}, {-0.38291, 0.93123, 6.47234}}, 0},
	{"TogCabinPump", G_TogCabinPump, {-0.34918, 0.94373, 6.48235}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.36109, 0.95874, 6.48075}, {-0.33728, 0.95874, 6.48075}, {-0.36109, 0.93123, 6.47234}, {-0.33728, 0.93123, 6.47234}}, 0},
	{"TogHeater", G_TogHeater, {-0.30355, 0.94373, 6.48235}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.31546, 0.95874, 6.48075}, {-0.29165, 0.95874, 6.48075}, {-0.31546, 0.93123, 6.47234}, {-0.29165, 0.93123, 6.47234}}, 0},
	{"TogWindshield", G_TogWindshield, {-0.25792, 0.94373, 6.48235}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.26982, 0.95874, 6.48075}, {-0.24602, 0.95874, 6.48075}, {-0.26982, 0.93123, 6.47234}, {-0.24602, 0.93123, 6.47234}}, 0},
	{"RotCabinTemp", G_RotCabinTemp, {-0.19840, 0.94122, 6.48376}, {0.00000, 0.29237, -0.95630}, 3.83972, {{-0.21229, 0.95732, 6.48031}, {-0.18451, 0.95732, 6.48031}, {-0.21229, 0.93028, 6.47205}, {-0.18451, 0.93028, 6.47205}}, 5},
	{"TogO2", G_TogO2, {0.02778, 0.94373, 6.48235}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.01587, 0.95874, 6.48075}, {0.03968, 0.95874, 6.48075}, {0.01587, 0.93123, 6.47234}, {0.03968, 0.93123, 6.47234}}, 0},
	{"TogScrubber", G_TogScrubber, {0.07341, 0.94373, 6.48235}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.06150, 0.95874, 6.48075}, {0.08531, 0.95874, 6.48075}, {0.06150, 0.93123, 6.47234}, {0.08531, 0.93123, 6.47234}}, 0},
	{"TogLockInner", G_TogLockInner, {0.11706, 0.94373, 6.48235}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.10515, 0.95874, 6.48075}, {0.12896, 0.95874, 6.48075}, {0.10515, 0.93123, 6.47234}, {0.12896, 0.93123, 6.47234}}, 0},
	{"TogLockOuter", G_TogLockOuter, {0.16070, 0.94373, 6.48235}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.14880, 0.95874, 6.48075}, {0.17261, 0.95874, 6.48075}, {0.14880, 0.93123, 6.47234}, {0.17261, 0.93123, 6.47234}}, 0},
	{"GuardLockOuter", G_GuardLockOuter, {0.16070, 0.95691, 6.48504}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.15029, 0.96027, 6.47745}, {0.17112, 0.96027, 6.47745}, {0.15029, 0.93228, 6.46890}, {0.17112, 0.93228, 6.46890}}, 0},
	{"TogCabVent", G_TogCabVent, {0.21427, 0.94373, 6.48235}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.20237, 0.95874, 6.48075}, {0.22618, 0.95874, 6.48075}, {0.20237, 0.93123, 6.47234}, {0.22618, 0.93123, 6.47234}}, 0},
	{"GuardCabVent", G_GuardCabVent, {0.21427, 0.95691, 6.48504}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.20386, 0.96027, 6.47745}, {0.22469, 0.96027, 6.47745}, {0.20386, 0.93228, 6.46890}, {0.22469, 0.93228, 6.46890}}, 0},
};
const int NCONTROL = 46;

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"Battery", G_Displays, 586, 1020, 882, 1064},
	{"WinBusA", G_Displays, 884, 1020, 1100, 1064},
	{"WinBusB", G_Displays, 1102, 1020, 1318, 1064},
	{"WinBusEss", G_Displays, 1320, 1020, 1536, 1064},
	{"ReactorOutput", G_Displays, 0, 1020, 308, 1268},
	{"WinDump", G_Displays, 1538, 1020, 1718, 1064},
	{"Propellant", G_Displays, 1334, 697, 2036, 1012},
	{"WinRadiator", G_Displays, 1720, 1020, 1900, 1064},
	{"Temperatures", G_Displays, 0, 0, 375, 372},
	{"ReadCabin", G_Displays, 310, 1020, 446, 1072},
	{"ReadLock", G_Displays, 448, 1020, 584, 1072},
	{"Atmosphere", G_Displays, 377, 0, 1058, 372},
	{"Caution", G_Displays, 0, 374, 1314, 695},
	{"StartUp", G_Displays, 0, 697, 1332, 1018},
};
const int NDISPLAY = 14;

// the lit parts: shown only while lit
struct LitGroup { const char *name; UINT group; };
const LitGroup LIT[] = {
	{"LitKeyLampTest", G_LitKeyLampTest},
};
const int NLIT = 1;

// what lies beyond the page, for the flat view: hidden in the 3D cockpit
const UINT SIDE_GRP[] = {G_SideParts, G_SideFace_slate};
const int NSIDE_GRP = 2;

} // namespace dgvsys

#endif // !__DGVPANELSYS_H
