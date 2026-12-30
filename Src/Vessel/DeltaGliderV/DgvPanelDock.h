// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A page of the DeltaGlider V's modelled panel (Meshes/DeltaGliderV/dgvp_dock.msh): its groups, controls and displays.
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

#ifndef __DGVPANELDOCK_H
#define __DGVPANELDOCK_H

#include "Orbitersdk.h"

namespace dgvdock {

const UINT NGRP = 42;
const UINT G_Parts = 0;
const UINT G_Face_slate = 1;
const UINT G_Face_plate = 2;
const UINT G_Back = 3;
const UINT G_LeverNosecone = 4;
const UINT G_LeverDockRelease = 5;
const UINT G_DockStrut = 6;
const UINT G_DockRod = 7;
const UINT G_ViewerDisplay = 8;
const UINT G_KeyCamOff = 9;
const UINT G_KeyCamApproach = 10;
const UINT G_KeyCamNose = 11;
const UINT G_KeyCamBelly = 12;
const UINT G_KeyCamBay = 13;
const UINT G_KeyCamTail = 14;
const UINT G_WheelZoom = 15;
const UINT G_TogBay = 16;
const UINT G_TogBayPower = 17;
const UINT G_KeyPayload = 18;
const UINT G_KeyArm1 = 19;
const UINT G_BtnRelease1 = 20;
const UINT G_KeyArm2 = 21;
const UINT G_BtnRelease2 = 22;
const UINT G_KeyArm3 = 23;
const UINT G_BtnRelease3 = 24;
const UINT G_KeyArm4 = 25;
const UINT G_BtnRelease4 = 26;
const UINT G_LitKeyCamOff = 27;
const UINT G_LitKeyCamApproach = 28;
const UINT G_LitKeyCamNose = 29;
const UINT G_LitKeyCamBelly = 30;
const UINT G_LitKeyCamBay = 31;
const UINT G_LitKeyCamTail = 32;
const UINT G_LitKeyPayload = 33;
const UINT G_LitKeyArm1 = 34;
const UINT G_LitKeyArm2 = 35;
const UINT G_LitKeyArm3 = 36;
const UINT G_LitKeyArm4 = 37;
const UINT G_Displays = 38;
const UINT G_Wear = 39;
const UINT G_Ink = 40;
const UINT G_Glass = 41;

// textures (1-based, as in the mesh file)
const UINT T_View = 4;
const UINT T_Dyn = 5;
const int DYN_W = 1024, DYN_H = 1024;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.95640, 6.48840}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};
const double SCALE = 0.800;     // of the page: its drawing's pixel is 0.62 mm times this

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"LeverNosecone", G_LeverNosecone, {-0.41168, 0.93763, 6.47513}, {0.00000, 0.95630, 0.29237}, 0.18848, {{-0.42011, 1.12950, 6.53296}, {-0.40325, 1.12950, 6.53296}, {-0.42011, 0.92648, 6.47089}, {-0.40325, 0.92648, 6.47089}}, 0},
	{"LeverDockRelease", G_LeverDockRelease, {-0.30008, 0.94515, 6.48279}, {-1.00000, 0.00000, 0.00000}, 1.22173, {{-0.31942, 1.11789, 6.53359}, {-0.28074, 1.11789, 6.53359}, {-0.31942, 0.94144, 6.47964}, {-0.28074, 0.94144, 6.47964}}, 0},
	{"KeyCamOff", G_KeyCamOff, {0.38490, 1.16983, 6.55031}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.33232, 1.18311, 6.55437}, {0.43747, 1.18311, 6.55437}, {0.33232, 1.15655, 6.54625}, {0.43747, 1.15655, 6.54625}}, 0},
	{"KeyCamApproach", G_KeyCamApproach, {0.38490, 1.13473, 6.53958}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.33232, 1.14801, 6.54364}, {0.43747, 1.14801, 6.54364}, {0.33232, 1.12145, 6.53552}, {0.43747, 1.12145, 6.53552}}, 0},
	{"KeyCamNose", G_KeyCamNose, {0.38490, 1.09963, 6.52884}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.33232, 1.11291, 6.53290}, {0.43747, 1.11291, 6.53290}, {0.33232, 1.08635, 6.52478}, {0.43747, 1.08635, 6.52478}}, 0},
	{"KeyCamBelly", G_KeyCamBelly, {0.38490, 1.06453, 6.51811}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.33232, 1.07781, 6.52217}, {0.43747, 1.07781, 6.52217}, {0.33232, 1.05125, 6.51405}, {0.43747, 1.05125, 6.51405}}, 0},
	{"KeyCamBay", G_KeyCamBay, {0.38490, 1.02943, 6.50738}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.33232, 1.04271, 6.51144}, {0.43747, 1.04271, 6.51144}, {0.33232, 1.01615, 6.50332}, {0.43747, 1.01615, 6.50332}}, 0},
	{"KeyCamTail", G_KeyCamTail, {0.38490, 0.99433, 6.49665}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.33232, 1.00761, 6.50071}, {0.43747, 1.00761, 6.50071}, {0.33232, 0.98105, 6.49259}, {0.43747, 0.98105, 6.49259}}, 0},
	{"WheelZoom", G_WheelZoom, {0.38490, 0.92370, 6.51730}, {0.00000, 0.95630, 0.29237}, 6.28319, {{0.34918, 0.94548, 6.48171}, {0.42061, 0.94548, 6.48171}, {0.34918, 0.92556, 6.47562}, {0.42061, 0.92556, 6.47562}}, 0},
	{"TogBay", G_TogBay, {-0.40672, 0.82799, 6.44697}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.41862, 0.84300, 6.44537}, {-0.39482, 0.84300, 6.44537}, {-0.41862, 0.81549, 6.43695}, {-0.39482, 0.81549, 6.43695}}, 0},
	{"TogBayPower", G_TogBayPower, {-0.29264, 0.82799, 6.44697}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.30454, 0.84300, 6.44537}, {-0.28074, 0.84300, 6.44537}, {-0.30454, 0.81549, 6.43695}, {-0.28074, 0.81549, 6.43695}}, 0},
	{"KeyPayload", G_KeyPayload, {0.39085, 0.87670, 6.46069}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.33331, 0.88951, 6.46460}, {0.44838, 0.88951, 6.46460}, {0.33331, 0.86389, 6.45677}, {0.44838, 0.86389, 6.45677}}, 0},
	{"KeyArm1", G_KeyArm1, {-0.17856, 0.74816, 6.42139}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.21080, 0.76334, 6.42603}, {-0.14632, 0.76334, 6.42603}, {-0.21080, 0.73298, 6.41675}, {-0.14632, 0.73298, 6.41675}}, 0},
	{"BtnRelease1", G_BtnRelease1, {-0.09821, 0.74792, 6.42215}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.12797, 0.76310, 6.42679}, {-0.06845, 0.76310, 6.42679}, {-0.12797, 0.73275, 6.41751}, {-0.06845, 0.73275, 6.41751}}, 0},
	{"KeyArm2", G_KeyArm2, {-0.00496, 0.74816, 6.42139}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.03720, 0.76334, 6.42603}, {0.02728, 0.76334, 6.42603}, {-0.03720, 0.73298, 6.41675}, {0.02728, 0.73298, 6.41675}}, 0},
	{"BtnRelease2", G_BtnRelease2, {0.07539, 0.74792, 6.42215}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.04563, 0.76310, 6.42679}, {0.10515, 0.76310, 6.42679}, {0.04563, 0.73275, 6.41751}, {0.10515, 0.73275, 6.41751}}, 0},
	{"KeyArm3", G_KeyArm3, {0.16864, 0.74816, 6.42139}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.13640, 0.76334, 6.42603}, {0.20088, 0.76334, 6.42603}, {0.13640, 0.73298, 6.41675}, {0.20088, 0.73298, 6.41675}}, 0},
	{"BtnRelease3", G_BtnRelease3, {0.24899, 0.74792, 6.42215}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.21923, 0.76310, 6.42679}, {0.27875, 0.76310, 6.42679}, {0.21923, 0.73275, 6.41751}, {0.27875, 0.73275, 6.41751}}, 0},
	{"KeyArm4", G_KeyArm4, {0.34224, 0.74816, 6.42139}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.31000, 0.76334, 6.42603}, {0.37448, 0.76334, 6.42603}, {0.31000, 0.73298, 6.41675}, {0.37448, 0.73298, 6.41675}}, 0},
	{"BtnRelease4", G_BtnRelease4, {0.42259, 0.74792, 6.42215}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.39283, 0.76310, 6.42679}, {0.45235, 0.76310, 6.42679}, {0.39283, 0.73275, 6.41751}, {0.45235, 0.73275, 6.41751}}, 0},
};
const int NCONTROL = 20;
const double STEP_WheelZoom = 0.069813;     // one tooth of the wheel [rad]

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"WinNosecone", G_Displays, 750, 680, 894, 732},
	{"WinSeal", G_Displays, 0, 680, 256, 744},
	{"WinBay", G_Displays, 258, 680, 502, 740},
	{"WinBayPower", G_Displays, 504, 680, 748, 740},
	{"ReadInterlock", G_Displays, 582, 510, 818, 586},
	{"WinCargo1", G_Displays, 0, 0, 580, 168},
	{"WinCargo2", G_Displays, 0, 170, 580, 338},
	{"WinCargo3", G_Displays, 0, 340, 580, 508},
	{"WinCargo4", G_Displays, 0, 510, 580, 678},
};
const int NDISPLAY = 9;

// the lit parts: shown only while lit
struct LitGroup { const char *name; UINT group; };
const LitGroup LIT[] = {
	{"LitKeyCamOff", G_LitKeyCamOff},
	{"LitKeyCamApproach", G_LitKeyCamApproach},
	{"LitKeyCamNose", G_LitKeyCamNose},
	{"LitKeyCamBelly", G_LitKeyCamBelly},
	{"LitKeyCamBay", G_LitKeyCamBay},
	{"LitKeyCamTail", G_LitKeyCamTail},
	{"LitKeyPayload", G_LitKeyPayload},
	{"LitKeyArm1", G_LitKeyArm1},
	{"LitKeyArm2", G_LitKeyArm2},
	{"LitKeyArm3", G_LitKeyArm3},
	{"LitKeyArm4", G_LitKeyArm4},
};
const int NLIT = 11;

// LeverDockRelease turns (as the toggles do). Its gas strut's ends as modelled: the foot in the slot, the head on the handle; DockStrut turns about the
// foot, DockRod is drawn out of it
const VECTOR3 STRUT_FOOT = {-0.30008, 1.06770, 6.56375}, STRUT_HEAD = {-0.30008, 0.99048, 6.50417};

} // namespace dgvdock

#endif // !__DGVPANELDOCK_H
