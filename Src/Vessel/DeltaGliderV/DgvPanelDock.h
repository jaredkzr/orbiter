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

const UINT NGRP = 51;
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
const UINT G_KeySlot1 = 19;
const UINT G_KeySlot2 = 20;
const UINT G_KeySlot3 = 21;
const UINT G_KeySlot4 = 22;
const UINT G_KeyFn1 = 23;
const UINT G_KeyFn2 = 24;
const UINT G_KeyFn3 = 25;
const UINT G_KeyFn4 = 26;
const UINT G_KeyFn5 = 27;
const UINT G_KeyArm = 28;
const UINT G_BtnRelease = 29;
const UINT G_LitKeyCamOff = 30;
const UINT G_LitKeyCamApproach = 31;
const UINT G_LitKeyCamNose = 32;
const UINT G_LitKeyCamBelly = 33;
const UINT G_LitKeyCamBay = 34;
const UINT G_LitKeyCamTail = 35;
const UINT G_LitKeyPayload = 36;
const UINT G_LitKeySlot1 = 37;
const UINT G_LitKeySlot2 = 38;
const UINT G_LitKeySlot3 = 39;
const UINT G_LitKeySlot4 = 40;
const UINT G_LitKeyFn1 = 41;
const UINT G_LitKeyFn2 = 42;
const UINT G_LitKeyFn3 = 43;
const UINT G_LitKeyFn4 = 44;
const UINT G_LitKeyFn5 = 45;
const UINT G_LitKeyArm = 46;
const UINT G_Displays = 47;
const UINT G_Wear = 48;
const UINT G_Ink = 49;
const UINT G_Glass = 50;

// textures (1-based, as in the mesh file)
const UINT T_View = 4;
const UINT T_Dyn = 5;
const int DYN_W = 2048, DYN_H = 1024;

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
	{"KeySlot1", G_KeySlot1, {-0.17955, 0.84350, 6.45054}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.20286, 0.85441, 6.45387}, {-0.15624, 0.85441, 6.45387}, {-0.20286, 0.83259, 6.44720}, {-0.15624, 0.83259, 6.44720}}, 0},
	{"KeySlot2", G_KeySlot2, {-0.17955, 0.80745, 6.43951}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.20286, 0.81836, 6.44285}, {-0.15624, 0.81836, 6.44285}, {-0.20286, 0.79654, 6.43618}, {-0.15624, 0.79654, 6.43618}}, 0},
	{"KeySlot3", G_KeySlot3, {-0.17955, 0.77140, 6.42849}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.20286, 0.78231, 6.43183}, {-0.15624, 0.78231, 6.43183}, {-0.20286, 0.76049, 6.42516}, {-0.15624, 0.76049, 6.42516}}, 0},
	{"KeySlot4", G_KeySlot4, {-0.17955, 0.73535, 6.41747}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.20286, 0.74626, 6.42081}, {-0.15624, 0.74626, 6.42081}, {-0.20286, 0.72444, 6.41414}, {-0.15624, 0.72444, 6.41414}}, 0},
	{"KeyFn1", G_KeyFn1, {0.25098, 0.84710, 6.45164}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.22766, 0.85801, 6.45497}, {0.27429, 0.85801, 6.45497}, {0.22766, 0.83619, 6.44830}, {0.27429, 0.83619, 6.44830}}, 0},
	{"KeyFn2", G_KeyFn2, {0.25098, 0.81826, 6.44282}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.22766, 0.82917, 6.44616}, {0.27429, 0.82917, 6.44616}, {0.22766, 0.80735, 6.43949}, {0.27429, 0.80735, 6.43949}}, 0},
	{"KeyFn3", G_KeyFn3, {0.25098, 0.78942, 6.43400}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.22766, 0.80033, 6.43734}, {0.27429, 0.80033, 6.43734}, {0.22766, 0.77852, 6.43067}, {0.27429, 0.77852, 6.43067}}, 0},
	{"KeyFn4", G_KeyFn4, {0.25098, 0.76059, 6.42519}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.22766, 0.77150, 6.42852}, {0.27429, 0.77150, 6.42852}, {0.22766, 0.74968, 6.42185}, {0.27429, 0.74968, 6.42185}}, 0},
	{"KeyFn5", G_KeyFn5, {0.25098, 0.73175, 6.41637}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.22766, 0.74266, 6.41971}, {0.27429, 0.74266, 6.41971}, {0.22766, 0.72084, 6.41304}, {0.27429, 0.72084, 6.41304}}, 0},
	{"KeyArm", G_KeyArm, {0.33728, 0.75764, 6.42429}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.30504, 0.77282, 6.42893}, {0.36952, 0.77282, 6.42893}, {0.30504, 0.74247, 6.41965}, {0.36952, 0.74247, 6.41965}}, 0},
	{"BtnRelease", G_BtnRelease, {0.41466, 0.75741, 6.42505}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.38490, 0.77259, 6.42969}, {0.44442, 0.77259, 6.42969}, {0.38490, 0.74223, 6.42041}, {0.44442, 0.74223, 6.42041}}, 0},
};
const int NCONTROL = 23;
const double STEP_WheelZoom = 0.069813;     // one tooth of the wheel [rad]

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"WinNosecone", G_Displays, 988, 606, 1132, 658},
	{"WinSeal", G_Displays, 238, 606, 494, 670},
	{"WinBay", G_Displays, 496, 606, 740, 666},
	{"WinBayPower", G_Displays, 742, 606, 986, 666},
	{"ReadInterlock", G_Displays, 0, 606, 236, 682},
	{"WinPayload", G_Displays, 0, 0, 1412, 604},
	{"WinLatch", G_Displays, 1414, 0, 1962, 108},
};
const int NDISPLAY = 7;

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
	{"LitKeySlot1", G_LitKeySlot1},
	{"LitKeySlot2", G_LitKeySlot2},
	{"LitKeySlot3", G_LitKeySlot3},
	{"LitKeySlot4", G_LitKeySlot4},
	{"LitKeyFn1", G_LitKeyFn1},
	{"LitKeyFn2", G_LitKeyFn2},
	{"LitKeyFn3", G_LitKeyFn3},
	{"LitKeyFn4", G_LitKeyFn4},
	{"LitKeyFn5", G_LitKeyFn5},
	{"LitKeyArm", G_LitKeyArm},
};
const int NLIT = 17;

// LeverDockRelease turns (as the toggles do). Its gas strut's ends as modelled: the foot in the slot, the head on the handle; DockStrut turns about the
// foot, DockRod is drawn out of it
const VECTOR3 STRUT_FOOT = {-0.30008, 1.06770, 6.56375}, STRUT_HEAD = {-0.30008, 0.99048, 6.50417};

} // namespace dgvdock

#endif // !__DGVPANELDOCK_H
