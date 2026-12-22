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
const UINT G_LeverNosecone = 3;
const UINT G_LeverDockRelease = 4;
const UINT G_KeyDockLight = 5;
const UINT G_KeyFlood = 6;
const UINT G_ViewerDisplay = 7;
const UINT G_KeyCamOff = 8;
const UINT G_KeyCamNose = 9;
const UINT G_KeyCamBelly = 10;
const UINT G_KeyCamBay = 11;
const UINT G_KeyCamTail = 12;
const UINT G_WheelZoom = 13;
const UINT G_TogHatch = 14;
const UINT G_TogBay = 15;
const UINT G_TogBayPower = 16;
const UINT G_KeyArm1 = 17;
const UINT G_BtnRelease1 = 18;
const UINT G_KeyArm2 = 19;
const UINT G_BtnRelease2 = 20;
const UINT G_KeyArm3 = 21;
const UINT G_BtnRelease3 = 22;
const UINT G_KeyArm4 = 23;
const UINT G_BtnRelease4 = 24;
const UINT G_LitKeyDockLight = 25;
const UINT G_LitKeyFlood = 26;
const UINT G_LitKeyCamOff = 27;
const UINT G_LitKeyCamNose = 28;
const UINT G_LitKeyCamBelly = 29;
const UINT G_LitKeyCamBay = 30;
const UINT G_LitKeyCamTail = 31;
const UINT G_LitKeyArm1 = 32;
const UINT G_LitKeyArm2 = 33;
const UINT G_LitKeyArm3 = 34;
const UINT G_LitKeyArm4 = 35;
const UINT G_Displays = 36;
const UINT G_Wear = 37;
const UINT G_Ink = 38;
const UINT G_Glass = 39;
const UINT G_SideParts = 40;
const UINT G_SideFace_slate = 41;

// textures (1-based, as in the mesh file)
const UINT T_View = 4;
const UINT T_Dyn = 5;
const int DYN_W = 1024, DYN_H = 512;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.93102, 6.17980}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"LeverNosecone", G_LeverNosecone, {-0.53940, 1.04037, 6.20382}, {0.00000, 0.95630, 0.29237}, 0.13020, {{-0.54994, 1.17941, 6.24528}, {-0.52886, 1.17941, 6.24528}, {-0.54994, 1.02644, 6.19852}, {-0.52886, 1.02644, 6.19852}}, 0},
	{"LeverDockRelease", G_LeverDockRelease, {-0.43276, 1.08071, 6.22034}, {0.00000, -0.29237, 0.95630}, 0.02200, {{-0.45384, 1.17083, 6.24789}, {-0.41168, 1.17083, 6.24789}, {-0.45384, 1.02616, 6.20366}, {-0.41168, 1.02616, 6.20366}}, 0},
	{"KeyDockLight", G_KeyDockLight, {-0.31496, 1.17943, 6.25156}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.36208, 1.19485, 6.25628}, {-0.26784, 1.19485, 6.25628}, {-0.36208, 1.16402, 6.24685}, {-0.26784, 1.16402, 6.24685}}, 0},
	{"KeyFlood", G_KeyFlood, {-0.31496, 1.13911, 6.23924}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.36208, 1.15453, 6.24395}, {-0.26784, 1.15453, 6.24395}, {-0.36208, 1.12370, 6.23452}, {-0.26784, 1.12370, 6.23452}}, 0},
	{"KeyCamOff", G_KeyCamOff, {0.50096, 1.18714, 6.25392}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.45074, 1.20255, 6.25863}, {0.55118, 1.20255, 6.25863}, {0.45074, 1.17172, 6.24921}, {0.55118, 1.17172, 6.24921}}, 0},
	{"KeyCamNose", G_KeyCamNose, {0.50096, 1.14445, 6.24087}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.45074, 1.15987, 6.24558}, {0.55118, 1.15987, 6.24558}, {0.45074, 1.12903, 6.23616}, {0.55118, 1.12903, 6.23616}}, 0},
	{"KeyCamBelly", G_KeyCamBelly, {0.50096, 1.10176, 6.22782}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.45074, 1.11718, 6.23253}, {0.55118, 1.11718, 6.23253}, {0.45074, 1.08635, 6.22310}, {0.55118, 1.08635, 6.22310}}, 0},
	{"KeyCamBay", G_KeyCamBay, {0.50096, 1.05907, 6.21477}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.45074, 1.07449, 6.21948}, {0.55118, 1.07449, 6.21948}, {0.45074, 1.04366, 6.21005}, {0.55118, 1.04366, 6.21005}}, 0},
	{"KeyCamTail", G_KeyCamTail, {0.50096, 1.01638, 6.20172}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.45074, 1.03180, 6.20643}, {0.55118, 1.03180, 6.20643}, {0.45074, 1.00097, 6.19700}, {0.55118, 1.00097, 6.19700}}, 0},
	{"WheelZoom", G_WheelZoom, {0.50096, 0.93521, 6.22971}, {0.00000, 0.95630, 0.29237}, 6.28319, {{0.46252, 0.96124, 6.18486}, {0.53940, 0.96124, 6.18486}, {0.46252, 0.93871, 6.17797}, {0.53940, 0.93871, 6.17797}}, 0},
	{"TogHatch", G_TogHatch, {-0.52700, 0.77407, 6.12910}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.54188, 0.79283, 6.12709}, {-0.51212, 0.79283, 6.12709}, {-0.54188, 0.75844, 6.11658}, {-0.51212, 0.75844, 6.11658}}, 0},
	{"TogBay", G_TogBay, {-0.41416, 0.77407, 6.12910}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.42904, 0.79283, 6.12709}, {-0.39928, 0.79283, 6.12709}, {-0.42904, 0.75844, 6.11658}, {-0.39928, 0.75844, 6.11658}}, 0},
	{"TogBayPower", G_TogBayPower, {-0.30132, 0.77407, 6.12910}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.31620, 0.79283, 6.12709}, {-0.28644, 0.79283, 6.12709}, {-0.31620, 0.75844, 6.11658}, {-0.28644, 0.75844, 6.11658}}, 0},
	{"KeyArm1", G_KeyArm1, {-0.16740, 0.66182, 6.09332}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.20212, 0.67783, 6.09821}, {-0.13268, 0.67783, 6.09821}, {-0.20212, 0.64582, 6.08842}, {-0.13268, 0.64582, 6.08842}}, 0},
	{"BtnRelease1", G_BtnRelease1, {-0.07564, 0.66153, 6.09427}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.11036, 0.67754, 6.09917}, {-0.04092, 0.67754, 6.09917}, {-0.11036, 0.64552, 6.08938}, {-0.04092, 0.64552, 6.08938}}, 0},
	{"KeyArm2", G_KeyArm2, {0.03224, 0.66182, 6.09332}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.00248, 0.67783, 6.09821}, {0.06696, 0.67783, 6.09821}, {-0.00248, 0.64582, 6.08842}, {0.06696, 0.64582, 6.08842}}, 0},
	{"BtnRelease2", G_BtnRelease2, {0.12400, 0.66153, 6.09427}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.08928, 0.67754, 6.09917}, {0.15872, 0.67754, 6.09917}, {0.08928, 0.64552, 6.08938}, {0.15872, 0.64552, 6.08938}}, 0},
	{"KeyArm3", G_KeyArm3, {0.23188, 0.66182, 6.09332}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.19716, 0.67783, 6.09821}, {0.26660, 0.67783, 6.09821}, {0.19716, 0.64582, 6.08842}, {0.26660, 0.64582, 6.08842}}, 0},
	{"BtnRelease3", G_BtnRelease3, {0.32364, 0.66153, 6.09427}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.28892, 0.67754, 6.09917}, {0.35836, 0.67754, 6.09917}, {0.28892, 0.64552, 6.08938}, {0.35836, 0.64552, 6.08938}}, 0},
	{"KeyArm4", G_KeyArm4, {0.43152, 0.66182, 6.09332}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.39680, 0.67783, 6.09821}, {0.46624, 0.67783, 6.09821}, {0.39680, 0.64582, 6.08842}, {0.46624, 0.64582, 6.08842}}, 0},
	{"BtnRelease4", G_BtnRelease4, {0.52328, 0.66153, 6.09427}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.48856, 0.67754, 6.09917}, {0.55800, 0.67754, 6.09917}, {0.48856, 0.64552, 6.08938}, {0.55800, 0.64552, 6.08938}}, 0},
};
const int NCONTROL = 21;
const double STEP_WheelZoom = 0.069813;     // one tooth of the wheel [rad]

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"WinNosecone", G_Displays, 758, 0, 866, 76},
	{"WinSeal", G_Displays, 178, 248, 342, 292},
	{"WinLtTunnel", G_Displays, 344, 248, 460, 292},
	{"WinLtBay", G_Displays, 462, 248, 578, 292},
	{"WinLtWell", G_Displays, 580, 248, 696, 292},
	{"Proximity", G_Displays, 0, 0, 756, 246},
	{"WinHatch", G_Displays, 698, 248, 878, 292},
	{"WinBay", G_Displays, 0, 306, 180, 350},
	{"WinBayPower", G_Displays, 182, 306, 362, 350},
	{"ReadInterlock", G_Displays, 0, 248, 176, 304},
};
const int NDISPLAY = 10;

// the lit parts: shown only while lit
struct LitGroup { const char *name; UINT group; };
const LitGroup LIT[] = {
	{"LitKeyDockLight", G_LitKeyDockLight},
	{"LitKeyFlood", G_LitKeyFlood},
	{"LitKeyCamOff", G_LitKeyCamOff},
	{"LitKeyCamNose", G_LitKeyCamNose},
	{"LitKeyCamBelly", G_LitKeyCamBelly},
	{"LitKeyCamBay", G_LitKeyCamBay},
	{"LitKeyCamTail", G_LitKeyCamTail},
	{"LitKeyArm1", G_LitKeyArm1},
	{"LitKeyArm2", G_LitKeyArm2},
	{"LitKeyArm3", G_LitKeyArm3},
	{"LitKeyArm4", G_LitKeyArm4},
};
const int NLIT = 11;

// what lies beyond the page, for the flat view: hidden in the 3D cockpit
const UINT SIDE_GRP[] = {G_SideParts, G_SideFace_slate};
const int NSIDE_GRP = 2;

} // namespace dgvdock

#endif // !__DGVPANELDOCK_H
