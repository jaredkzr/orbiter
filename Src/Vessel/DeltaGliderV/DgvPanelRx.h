// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A page of the DeltaGlider V's modelled panel (Meshes/DeltaGliderV/dgvp_rx.msh): its groups, controls and displays.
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

#ifndef __DGVPANELRX_H
#define __DGVPANELRX_H

#include "Orbitersdk.h"

namespace dgvrx {

const UINT NGRP = 47;
const UINT G_Parts = 0;
const UINT G_Face_slate = 1;
const UINT G_Face_plate = 2;
const UINT G_RotRx1Mode = 3;
const UINT G_BtnRx1Scram = 4;
const UINT G_BtnRx1Hold = 5;
const UINT G_TogRx1Manual = 6;
const UINT G_GuardRx1Manual = 7;
const UINT G_TogRx1Start = 8;
const UINT G_GuardRx1Start = 9;
const UINT G_TogRx1Inhibit = 10;
const UINT G_GuardRx1Inhibit = 11;
const UINT G_LeverRx1Drums = 12;
const UINT G_RotRx2Mode = 13;
const UINT G_BtnRx2Scram = 14;
const UINT G_BtnRx2Hold = 15;
const UINT G_TogRx2Manual = 16;
const UINT G_GuardRx2Manual = 17;
const UINT G_TogRx2Start = 18;
const UINT G_GuardRx2Start = 19;
const UINT G_TogRx2Inhibit = 20;
const UINT G_GuardRx2Inhibit = 21;
const UINT G_LeverRx2Drums = 22;
const UINT G_TogXfeed = 23;
const UINT G_GuardXfeed = 24;
const UINT G_TogRxPump = 25;
const UINT G_TogRadiator = 26;
const UINT G_KeyCountAudio = 27;
const UINT G_TogGimbalAuto = 28;
const UINT G_WheelGimbalLPitch = 29;
const UINT G_WheelGimbalLYaw = 30;
const UINT G_WheelGimbalRPitch = 31;
const UINT G_WheelGimbalRYaw = 32;
const UINT G_TogGimbalLink = 33;
const UINT G_KeyGimbalCentre = 34;
const UINT G_LampRx1Scram = 35;
const UINT G_LampRx1Hold = 36;
const UINT G_LampRx2Scram = 37;
const UINT G_LampRx2Hold = 38;
const UINT G_LitKeyCountAudio = 39;
const UINT G_LitKeyGimbalCentre = 40;
const UINT G_Displays = 41;
const UINT G_Wear = 42;
const UINT G_Ink = 43;
const UINT G_Glass = 44;
const UINT G_SideParts = 45;
const UINT G_SideFace_slate = 46;

// textures (1-based, as in the mesh file)
const UINT T_Dyn = 4;
const int DYN_W = 2048, DYN_H = 2048;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.95640, 6.48840}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};
const double SCALE = 0.800;     // of the page: its drawing's pixel is 0.62 mm times this

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"RotRx1Mode", G_RotRx1Mode, {-0.40176, 0.92984, 6.48028}, {0.00000, 0.29237, -0.95630}, 3.49066, {{-0.41813, 0.94830, 6.47756}, {-0.38539, 0.94830, 6.47756}, {-0.41813, 0.91652, 6.46784}, {-0.38539, 0.91652, 6.46784}}, 5},
	{"BtnRx1Scram", G_BtnRx1Scram, {-0.29562, 0.93253, 6.47826}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.31794, 0.95387, 6.48478}, {-0.27330, 0.95387, 6.48478}, {-0.31794, 0.91119, 6.47173}, {-0.27330, 0.91119, 6.47173}}, 0},
	{"BtnRx1Hold", G_BtnRx1Hold, {-0.21923, 0.93528, 6.47943}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.24354, 0.94714, 6.48306}, {-0.19493, 0.94714, 6.48306}, {-0.24354, 0.92342, 6.47581}, {-0.19493, 0.92342, 6.47581}}, 0},
	{"TogRx1Manual", G_TogRx1Manual, {-0.42557, 0.83084, 6.44784}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.43747, 0.84585, 6.44624}, {-0.41366, 0.84585, 6.44624}, {-0.43747, 0.81834, 6.43783}, {-0.41366, 0.81834, 6.43783}}, 0},
	{"GuardRx1Manual", G_GuardRx1Manual, {-0.42557, 0.84402, 6.45053}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.43598, 0.84738, 6.44294}, {-0.41515, 0.84738, 6.44294}, {-0.43598, 0.81939, 6.43438}, {-0.41515, 0.81939, 6.43438}}, 0},
	{"TogRx1Start", G_TogRx1Start, {-0.42557, 0.75874, 6.42579}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.43747, 0.77375, 6.42419}, {-0.41366, 0.77375, 6.42419}, {-0.43747, 0.74624, 6.41578}, {-0.41366, 0.74624, 6.41578}}, 0},
	{"GuardRx1Start", G_GuardRx1Start, {-0.42557, 0.77192, 6.42849}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.43598, 0.77528, 6.42090}, {-0.41515, 0.77528, 6.42090}, {-0.43598, 0.74729, 6.41234}, {-0.41515, 0.74729, 6.41234}}, 0},
	{"TogRx1Inhibit", G_TogRx1Inhibit, {-0.29760, 0.83084, 6.44784}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.30950, 0.84585, 6.44624}, {-0.28570, 0.84585, 6.44624}, {-0.30950, 0.81834, 6.43783}, {-0.28570, 0.81834, 6.43783}}, 0},
	{"GuardRx1Inhibit", G_GuardRx1Inhibit, {-0.29760, 0.84402, 6.45053}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.30802, 0.84738, 6.44294}, {-0.28718, 0.84738, 6.44294}, {-0.30802, 0.81939, 6.43438}, {-0.28718, 0.81939, 6.43438}}, 0},
	{"LeverRx1Drums", G_LeverRx1Drums, {-0.35910, 0.73178, 6.41220}, {0.00000, 0.95630, 0.29237}, 0.13293, {{-0.37002, 0.86577, 6.45233}, {-0.34819, 0.86577, 6.45233}, {-0.37002, 0.72347, 6.40882}, {-0.34819, 0.72347, 6.40882}}, 0},
	{"RotRx2Mode", G_RotRx2Mode, {0.24106, 0.92984, 6.48028}, {0.00000, 0.29237, -0.95630}, 3.49066, {{0.22469, 0.94830, 6.47756}, {0.25742, 0.94830, 6.47756}, {0.22469, 0.91652, 6.46784}, {0.25742, 0.91652, 6.46784}}, 5},
	{"BtnRx2Scram", G_BtnRx2Scram, {0.34720, 0.93253, 6.47826}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.32488, 0.95387, 6.48478}, {0.36952, 0.95387, 6.48478}, {0.32488, 0.91119, 6.47173}, {0.36952, 0.91119, 6.47173}}, 0},
	{"BtnRx2Hold", G_BtnRx2Hold, {0.42358, 0.93528, 6.47943}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.39928, 0.94714, 6.48306}, {0.44789, 0.94714, 6.48306}, {0.39928, 0.92342, 6.47581}, {0.44789, 0.92342, 6.47581}}, 0},
	{"TogRx2Manual", G_TogRx2Manual, {0.21725, 0.83084, 6.44784}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.20534, 0.84585, 6.44624}, {0.22915, 0.84585, 6.44624}, {0.20534, 0.81834, 6.43783}, {0.22915, 0.81834, 6.43783}}, 0},
	{"GuardRx2Manual", G_GuardRx2Manual, {0.21725, 0.84402, 6.45053}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.20683, 0.84738, 6.44294}, {0.22766, 0.84738, 6.44294}, {0.20683, 0.81939, 6.43438}, {0.22766, 0.81939, 6.43438}}, 0},
	{"TogRx2Start", G_TogRx2Start, {0.21725, 0.75874, 6.42579}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.20534, 0.77375, 6.42419}, {0.22915, 0.77375, 6.42419}, {0.20534, 0.74624, 6.41578}, {0.22915, 0.74624, 6.41578}}, 0},
	{"GuardRx2Start", G_GuardRx2Start, {0.21725, 0.77192, 6.42849}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.20683, 0.77528, 6.42090}, {0.22766, 0.77528, 6.42090}, {0.20683, 0.74729, 6.41234}, {0.22766, 0.74729, 6.41234}}, 0},
	{"TogRx2Inhibit", G_TogRx2Inhibit, {0.34522, 0.83084, 6.44784}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.33331, 0.84585, 6.44624}, {0.35712, 0.84585, 6.44624}, {0.33331, 0.81834, 6.43783}, {0.35712, 0.81834, 6.43783}}, 0},
	{"GuardRx2Inhibit", G_GuardRx2Inhibit, {0.34522, 0.84402, 6.45053}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.33480, 0.84738, 6.44294}, {0.35563, 0.84738, 6.44294}, {0.33480, 0.81939, 6.43438}, {0.35563, 0.81939, 6.43438}}, 0},
	{"LeverRx2Drums", G_LeverRx2Drums, {0.28371, 0.73178, 6.41220}, {0.00000, 0.95630, 0.29237}, 0.13293, {{0.27280, 0.86577, 6.45233}, {0.29462, 0.86577, 6.45233}, {0.27280, 0.72347, 6.40882}, {0.29462, 0.72347, 6.40882}}, 0},
	{"TogXfeed", G_TogXfeed, {-0.08928, 0.85645, 6.45567}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.10118, 0.87146, 6.45407}, {-0.07738, 0.87146, 6.45407}, {-0.10118, 0.84395, 6.44566}, {-0.07738, 0.84395, 6.44566}}, 0},
	{"GuardXfeed", G_GuardXfeed, {-0.08928, 0.86963, 6.45836}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.09970, 0.87299, 6.45077}, {-0.07886, 0.87299, 6.45077}, {-0.09970, 0.84500, 6.44221}, {-0.07886, 0.84500, 6.44221}}, 0},
	{"TogRxPump", G_TogRxPump, {0.01190, 0.85645, 6.45567}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.00000, 0.87146, 6.45407}, {0.02381, 0.87146, 6.45407}, {0.00000, 0.84395, 6.44566}, {0.02381, 0.84395, 6.44566}}, 0},
	{"TogRadiator", G_TogRadiator, {0.05853, 0.85645, 6.45567}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.04662, 0.87146, 6.45407}, {0.07043, 0.87146, 6.45407}, {0.04662, 0.84395, 6.44566}, {0.07043, 0.84395, 6.44566}}, 0},
	{"KeyCountAudio", G_KeyCountAudio, {0.12450, 0.86579, 6.45735}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.09424, 0.87907, 6.46141}, {0.15475, 0.87907, 6.46141}, {0.09424, 0.85251, 6.45329}, {0.15475, 0.85251, 6.45329}}, 0},
	{"TogGimbalAuto", G_TogGimbalAuto, {-0.14285, 0.75589, 6.42492}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.15475, 0.77091, 6.42332}, {-0.13094, 0.77091, 6.42332}, {-0.15475, 0.74340, 6.41491}, {-0.13094, 0.74340, 6.41491}}, 0},
	{"WheelGimbalLPitch", G_WheelGimbalLPitch, {-0.09523, 0.75243, 6.45323}, {1.00000, 0.00000, 0.00000}, 6.28319, {{-0.10218, 0.78184, 6.43168}, {-0.08829, 0.78184, 6.43168}, {-0.10218, 0.74009, 6.41892}, {-0.08829, 0.74009, 6.41892}}, 0},
	{"WheelGimbalLYaw", G_WheelGimbalLYaw, {-0.09523, 0.71263, 6.44260}, {0.00000, 0.95630, 0.29237}, 6.28319, {{-0.11259, 0.72776, 6.41515}, {-0.07787, 0.72776, 6.41515}, {-0.11259, 0.71543, 6.41138}, {-0.07787, 0.71543, 6.41138}}, 0},
	{"WheelGimbalRPitch", G_WheelGimbalRPitch, {0.09523, 0.75243, 6.45323}, {1.00000, 0.00000, 0.00000}, 6.28319, {{0.08829, 0.78184, 6.43168}, {0.10218, 0.78184, 6.43168}, {0.08829, 0.74009, 6.41892}, {0.10218, 0.74009, 6.41892}}, 0},
	{"WheelGimbalRYaw", G_WheelGimbalRYaw, {0.09523, 0.71263, 6.44260}, {0.00000, 0.95630, 0.29237}, 6.28319, {{0.07787, 0.72776, 6.41515}, {0.11259, 0.72776, 6.41515}, {0.07787, 0.71543, 6.41138}, {0.11259, 0.71543, 6.41138}}, 0},
	{"TogGimbalLink", G_TogGimbalLink, {0.14186, 0.76253, 6.42695}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.12995, 0.77755, 6.42535}, {0.15376, 0.77755, 6.42535}, {0.12995, 0.75004, 6.41694}, {0.15376, 0.75004, 6.41694}}, 0},
	{"KeyGimbalCentre", G_KeyGimbalCentre, {0.14186, 0.72824, 6.41530}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.12499, 0.73677, 6.41791}, {0.15872, 0.73677, 6.41791}, {0.12499, 0.71970, 6.41269}, {0.15872, 0.71970, 6.41269}}, 0},
};
const int NCONTROL = 32;
const double STEP_WheelGimbalLPitch = 0.092400;     // one tooth of the wheel [rad]
const double STEP_WheelGimbalLYaw = 0.092400;     // one tooth of the wheel [rad]
const double STEP_WheelGimbalRPitch = 0.092400;     // one tooth of the wheel [rad]
const double STEP_WheelGimbalRYaw = 0.092400;     // one tooth of the wheel [rad]

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"WinRx1Off", G_Displays, 850, 1336, 1030, 1384},
	{"WinRx1Starting", G_Displays, 1032, 1336, 1212, 1384},
	{"WinRx1On", G_Displays, 1214, 1336, 1394, 1384},
	{"WinRx1Scram", G_Displays, 1396, 1336, 1576, 1384},
	{"ReadRx1Time", G_Displays, 550, 1336, 698, 1392},
	{"GaugesRx1", G_Displays, 0, 779, 837, 1334},
	{"WinRx1Cooling", G_Displays, 364, 1642, 552, 1686},
	{"WinRx1Manual", G_Displays, 554, 1642, 734, 1686},
	{"WinRx1Inhibited", G_Displays, 736, 1642, 916, 1686},
	{"IntegrityRx1", G_Displays, 914, 0, 1166, 588},
	{"WinRx2Off", G_Displays, 1578, 1336, 1758, 1384},
	{"WinRx2Starting", G_Displays, 1760, 1336, 1940, 1384},
	{"WinRx2On", G_Displays, 0, 1642, 180, 1690},
	{"WinRx2Scram", G_Displays, 182, 1642, 362, 1690},
	{"ReadRx2Time", G_Displays, 700, 1336, 848, 1392},
	{"GaugesRx2", G_Displays, 839, 779, 1676, 1334},
	{"WinRx2Cooling", G_Displays, 918, 1642, 1106, 1686},
	{"WinRx2Manual", G_Displays, 1108, 1642, 1288, 1686},
	{"WinRx2Inhibited", G_Displays, 1290, 1642, 1470, 1686},
	{"IntegrityRx2", G_Displays, 1168, 0, 1420, 588},
	{"MasterSystems", G_Displays, 0, 0, 912, 777},
	{"WinXfeed", G_Displays, 1472, 1642, 1652, 1682},
	{"WinRadiator", G_Displays, 1654, 1642, 1834, 1682},
	{"WinRadRequired", G_Displays, 0, 1692, 264, 1732},
	{"WinGimbal", G_Displays, 266, 1692, 406, 1732},
	{"Gimbals", G_Displays, 0, 1336, 548, 1640},
};
const int NDISPLAY = 26;

// the lit parts: shown only while lit
struct LitGroup { const char *name; UINT group; };
const LitGroup LIT[] = {
	{"LampRx1Scram", G_LampRx1Scram},
	{"LampRx1Hold", G_LampRx1Hold},
	{"LampRx2Scram", G_LampRx2Scram},
	{"LampRx2Hold", G_LampRx2Hold},
	{"LitKeyCountAudio", G_LitKeyCountAudio},
	{"LitKeyGimbalCentre", G_LitKeyGimbalCentre},
};
const int NLIT = 6;

// what lies beyond the page, for the flat view: hidden in the 3D cockpit
const UINT SIDE_GRP[] = {G_SideParts, G_SideFace_slate};
const int NSIDE_GRP = 2;

} // namespace dgvrx

#endif // !__DGVPANELRX_H
