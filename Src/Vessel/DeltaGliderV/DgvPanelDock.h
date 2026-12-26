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

const UINT NGRP = 49;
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
const UINT G_KeyPayload = 25;
const UINT G_TogNoseInner = 26;
const UINT G_TogNoseOuter = 27;
const UINT G_GuardNoseOuter = 28;
const UINT G_KeyArea = 29;
const UINT G_LitKeyDockLight = 30;
const UINT G_LitKeyFlood = 31;
const UINT G_LitKeyCamOff = 32;
const UINT G_LitKeyCamNose = 33;
const UINT G_LitKeyCamBelly = 34;
const UINT G_LitKeyCamBay = 35;
const UINT G_LitKeyCamTail = 36;
const UINT G_LitKeyArm1 = 37;
const UINT G_LitKeyArm2 = 38;
const UINT G_LitKeyArm3 = 39;
const UINT G_LitKeyArm4 = 40;
const UINT G_LitKeyPayload = 41;
const UINT G_LitKeyArea = 42;
const UINT G_Displays = 43;
const UINT G_Wear = 44;
const UINT G_Ink = 45;
const UINT G_Glass = 46;
const UINT G_SideParts = 47;
const UINT G_SideFace_slate = 48;

// textures (1-based, as in the mesh file)
const UINT T_View = 4;
const UINT T_Dyn = 5;
const int DYN_W = 1024, DYN_H = 1024;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.95640, 6.48840}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};
const double SCALE = 0.800;     // of the page: its drawing's pixel is 0.62 mm times this

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"LeverNosecone", G_LeverNosecone, {-0.43152, 1.04388, 6.50762}, {0.00000, 0.95630, 0.29237}, 0.10416, {{-0.43995, 1.15511, 6.54079}, {-0.42309, 1.15511, 6.54079}, {-0.43995, 1.03273, 6.50337}, {-0.42309, 1.03273, 6.50337}}, 0},
	{"LeverDockRelease", G_LeverDockRelease, {-0.34621, 1.07615, 6.52083}, {0.00000, -0.29237, 0.95630}, 0.01760, {{-0.36307, 1.14825, 6.54287}, {-0.32934, 1.14825, 6.54287}, {-0.36307, 1.03251, 6.50749}, {-0.32934, 1.03251, 6.50749}}, 0},
	{"KeyDockLight", G_KeyDockLight, {-0.25197, 1.15513, 6.54581}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.28966, 1.16746, 6.54958}, {-0.21427, 1.16746, 6.54958}, {-0.28966, 1.14280, 6.54204}, {-0.21427, 1.14280, 6.54204}}, 0},
	{"KeyFlood", G_KeyFlood, {-0.25197, 1.12287, 6.53595}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.28966, 1.13521, 6.53972}, {-0.21427, 1.13521, 6.53972}, {-0.28966, 1.11054, 6.53218}, {-0.21427, 1.11054, 6.53218}}, 0},
	{"KeyCamOff", G_KeyCamOff, {0.40077, 1.16130, 6.54770}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.36059, 1.17363, 6.55147}, {0.44094, 1.17363, 6.55147}, {0.36059, 1.14896, 6.54393}, {0.44094, 1.14896, 6.54393}}, 0},
	{"KeyCamNose", G_KeyCamNose, {0.40077, 1.12714, 6.53726}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.36059, 1.13948, 6.54103}, {0.44094, 1.13948, 6.54103}, {0.36059, 1.11481, 6.53348}, {0.44094, 1.11481, 6.53348}}, 0},
	{"KeyCamBelly", G_KeyCamBelly, {0.40077, 1.09299, 6.52681}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.36059, 1.10532, 6.53058}, {0.44094, 1.10532, 6.53058}, {0.36059, 1.08066, 6.52304}, {0.44094, 1.08066, 6.52304}}, 0},
	{"KeyCamBay", G_KeyCamBay, {0.40077, 1.05884, 6.51637}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.36059, 1.07117, 6.52014}, {0.44094, 1.07117, 6.52014}, {0.36059, 1.04651, 6.51260}, {0.44094, 1.04651, 6.51260}}, 0},
	{"KeyCamTail", G_KeyCamTail, {0.40077, 1.02469, 6.50593}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.36059, 1.03702, 6.50970}, {0.44094, 1.03702, 6.50970}, {0.36059, 1.01236, 6.50216}, {0.44094, 1.01236, 6.50216}}, 0},
	{"WheelZoom", G_WheelZoom, {0.40077, 0.95975, 6.52832}, {0.00000, 0.95630, 0.29237}, 6.28319, {{0.37002, 0.98058, 6.49245}, {0.43152, 0.98058, 6.49245}, {0.37002, 0.96255, 6.48694}, {0.43152, 0.96255, 6.48694}}, 0},
	{"TogHatch", G_TogHatch, {-0.43648, 0.83084, 6.44784}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.44838, 0.84585, 6.44624}, {-0.42458, 0.84585, 6.44624}, {-0.44838, 0.81834, 6.43783}, {-0.42458, 0.81834, 6.43783}}, 0},
	{"TogBay", G_TogBay, {-0.27578, 0.83084, 6.44784}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.28768, 0.84585, 6.44624}, {-0.26387, 0.84585, 6.44624}, {-0.28768, 0.81834, 6.43783}, {-0.26387, 0.81834, 6.43783}}, 0},
	{"TogBayPower", G_TogBayPower, {-0.22221, 0.83084, 6.44784}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.23411, 0.84585, 6.44624}, {-0.21030, 0.84585, 6.44624}, {-0.23411, 0.81834, 6.43783}, {-0.21030, 0.81834, 6.43783}}, 0},
	{"KeyArm1", G_KeyArm1, {-0.13392, 0.74104, 6.41921}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.16170, 0.75385, 6.42313}, {-0.10614, 0.75385, 6.42313}, {-0.16170, 0.72824, 6.41530}, {-0.10614, 0.72824, 6.41530}}, 0},
	{"BtnRelease1", G_BtnRelease1, {-0.06051, 0.74081, 6.41998}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.08829, 0.75362, 6.42389}, {-0.03274, 0.75362, 6.42389}, {-0.08829, 0.72800, 6.41606}, {-0.03274, 0.72800, 6.41606}}, 0},
	{"KeyArm2", G_KeyArm2, {0.02579, 0.74104, 6.41921}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.00198, 0.75385, 6.42313}, {0.05357, 0.75385, 6.42313}, {-0.00198, 0.72824, 6.41530}, {0.05357, 0.72824, 6.41530}}, 0},
	{"BtnRelease2", G_BtnRelease2, {0.09920, 0.74081, 6.41998}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.07142, 0.75362, 6.42389}, {0.12698, 0.75362, 6.42389}, {0.07142, 0.72800, 6.41606}, {0.12698, 0.72800, 6.41606}}, 0},
	{"KeyArm3", G_KeyArm3, {0.18550, 0.74104, 6.41921}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.15773, 0.75385, 6.42313}, {0.21328, 0.75385, 6.42313}, {0.15773, 0.72824, 6.41530}, {0.21328, 0.72824, 6.41530}}, 0},
	{"BtnRelease3", G_BtnRelease3, {0.25891, 0.74081, 6.41998}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.23114, 0.75362, 6.42389}, {0.28669, 0.75362, 6.42389}, {0.23114, 0.72800, 6.41606}, {0.28669, 0.72800, 6.41606}}, 0},
	{"KeyArm4", G_KeyArm4, {0.34522, 0.74104, 6.41921}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.31744, 0.75385, 6.42313}, {0.37299, 0.75385, 6.42313}, {0.31744, 0.72824, 6.41530}, {0.37299, 0.72824, 6.41530}}, 0},
	{"BtnRelease4", G_BtnRelease4, {0.41862, 0.74081, 6.41998}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.39085, 0.75362, 6.42389}, {0.44640, 0.75362, 6.42389}, {0.39085, 0.72800, 6.41606}, {0.44640, 0.72800, 6.41606}}, 0},
	{"KeyPayload", G_KeyPayload, {0.17757, 0.86437, 6.45692}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.13739, 0.87670, 6.46069}, {0.21774, 0.87670, 6.46069}, {0.13739, 0.85204, 6.45315}, {0.21774, 0.85204, 6.45315}}, 0},
	{"TogNoseInner", G_TogNoseInner, {-0.38291, 0.83084, 6.44784}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.39482, 0.84585, 6.44624}, {-0.37101, 0.84585, 6.44624}, {-0.39482, 0.81834, 6.43783}, {-0.37101, 0.81834, 6.43783}}, 0},
	{"TogNoseOuter", G_TogNoseOuter, {-0.32934, 0.83084, 6.44784}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.34125, 0.84585, 6.44624}, {-0.31744, 0.84585, 6.44624}, {-0.34125, 0.81834, 6.43783}, {-0.31744, 0.81834, 6.43783}}, 0},
	{"GuardNoseOuter", G_GuardNoseOuter, {-0.32934, 0.84402, 6.45053}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.33976, 0.84738, 6.44294}, {-0.31893, 0.84738, 6.44294}, {-0.33976, 0.81939, 6.43438}, {-0.31893, 0.81939, 6.43438}}, 0},
	{"KeyArea", G_KeyArea, {-0.25197, 1.09062, 6.52609}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.28966, 1.10295, 6.52986}, {-0.21427, 1.10295, 6.52986}, {-0.28966, 1.07829, 6.52232}, {-0.21427, 1.07829, 6.52232}}, 0},
};
const int NCONTROL = 26;
const double STEP_WheelZoom = 0.069813;     // one tooth of the wheel [rad]

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"WinNosecone", G_Displays, 876, 374, 984, 450},
	{"WinSeal", G_Displays, 356, 500, 520, 544},
	{"WinLtTunnel", G_Displays, 522, 500, 638, 544},
	{"WinLtBay", G_Displays, 640, 500, 756, 544},
	{"WinLtWell", G_Displays, 758, 500, 874, 544},
	{"Proximity", G_Displays, 0, 0, 756, 246},
	{"WinHatch", G_Displays, 0, 558, 180, 602},
	{"WinBay", G_Displays, 182, 558, 362, 602},
	{"WinBayPower", G_Displays, 364, 558, 544, 602},
	{"ReadInterlock", G_Displays, 0, 500, 176, 556},
	{"WinCargo1", G_Displays, 0, 248, 436, 372},
	{"WinCargo2", G_Displays, 438, 248, 874, 372},
	{"WinCargo3", G_Displays, 0, 374, 436, 498},
	{"WinCargo4", G_Displays, 438, 374, 874, 498},
	{"WinNoseInner", G_Displays, 546, 558, 726, 602},
	{"WinNoseOuter", G_Displays, 728, 558, 908, 602},
	{"ReadNose", G_Displays, 178, 500, 354, 556},
};
const int NDISPLAY = 17;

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
	{"LitKeyPayload", G_LitKeyPayload},
	{"LitKeyArea", G_LitKeyArea},
};
const int NLIT = 13;

// what lies beyond the page, for the flat view: hidden in the 3D cockpit
const UINT SIDE_GRP[] = {G_SideParts, G_SideFace_slate};
const int NSIDE_GRP = 2;

} // namespace dgvdock

#endif // !__DGVPANELDOCK_H
