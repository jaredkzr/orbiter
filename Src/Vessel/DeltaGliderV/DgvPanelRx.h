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

const UINT NGRP = 39;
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
const UINT G_LampRx1Scram = 28;
const UINT G_LampRx1Hold = 29;
const UINT G_LampRx2Scram = 30;
const UINT G_LampRx2Hold = 31;
const UINT G_LitKeyCountAudio = 32;
const UINT G_Displays = 33;
const UINT G_Wear = 34;
const UINT G_Ink = 35;
const UINT G_Glass = 36;
const UINT G_SideParts = 37;
const UINT G_SideFace_slate = 38;

// textures (1-based, as in the mesh file)
const UINT T_Dyn = 4;
const int DYN_W = 2048, DYN_H = 2048;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.93102, 6.17980}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"RotRx1Mode", G_RotRx1Mode, {-0.50220, 0.89782, 6.16965}, {0.00000, 0.29237, -0.95630}, 3.49066, {{-0.52266, 0.92090, 6.16625}, {-0.48174, 0.92090, 6.16625}, {-0.52266, 0.88118, 6.15410}, {-0.48174, 0.88118, 6.15410}}, 5},
	{"BtnRx1Scram", G_BtnRx1Scram, {-0.36952, 0.90118, 6.16712}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.39742, 0.92786, 6.17528}, {-0.34162, 0.92786, 6.17528}, {-0.39742, 0.87450, 6.15897}, {-0.34162, 0.87450, 6.15897}}, 0},
	{"BtnRx1Hold", G_BtnRx1Hold, {-0.27404, 0.90462, 6.16859}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.30442, 0.91945, 6.17312}, {-0.24366, 0.91945, 6.17312}, {-0.30442, 0.88980, 6.16406}, {-0.24366, 0.88980, 6.16406}}, 0},
	{"TogRx1Manual", G_TogRx1Manual, {-0.53196, 0.77407, 6.12910}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.54684, 0.79283, 6.12709}, {-0.51708, 0.79283, 6.12709}, {-0.54684, 0.75844, 6.11658}, {-0.51708, 0.75844, 6.11658}}, 0},
	{"GuardRx1Manual", G_GuardRx1Manual, {-0.53196, 0.79054, 6.13246}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.54498, 0.79474, 6.12297}, {-0.51894, 0.79474, 6.12297}, {-0.54498, 0.75976, 6.11228}, {-0.51894, 0.75976, 6.11228}}, 0},
	{"TogRx1Start", G_TogRx1Start, {-0.53196, 0.68395, 6.10154}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.54684, 0.70271, 6.09954}, {-0.51708, 0.70271, 6.09954}, {-0.54684, 0.66832, 6.08903}, {-0.51708, 0.66832, 6.08903}}, 0},
	{"GuardRx1Start", G_GuardRx1Start, {-0.53196, 0.70042, 6.10491}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.54498, 0.70462, 6.09542}, {-0.51894, 0.70462, 6.09542}, {-0.54498, 0.66964, 6.08472}, {-0.51894, 0.66964, 6.08472}}, 0},
	{"TogRx1Inhibit", G_TogRx1Inhibit, {-0.37200, 0.77407, 6.12910}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.38688, 0.79283, 6.12709}, {-0.35712, 0.79283, 6.12709}, {-0.38688, 0.75844, 6.11658}, {-0.35712, 0.75844, 6.11658}}, 0},
	{"GuardRx1Inhibit", G_GuardRx1Inhibit, {-0.37200, 0.79054, 6.13246}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.38502, 0.79474, 6.12297}, {-0.35898, 0.79474, 6.12297}, {-0.38502, 0.75976, 6.11228}, {-0.35898, 0.75976, 6.11228}}, 0},
	{"LeverRx1Drums", G_LeverRx1Drums, {-0.44888, 0.65024, 6.08455}, {0.00000, 0.95630, 0.29237}, 0.16616, {{-0.46252, 0.81773, 6.13471}, {-0.43524, 0.81773, 6.13471}, {-0.46252, 0.63986, 6.08033}, {-0.43524, 0.63986, 6.08033}}, 0},
	{"RotRx2Mode", G_RotRx2Mode, {0.30132, 0.89782, 6.16965}, {0.00000, 0.29237, -0.95630}, 3.49066, {{0.28086, 0.92090, 6.16625}, {0.32178, 0.92090, 6.16625}, {0.28086, 0.88118, 6.15410}, {0.32178, 0.88118, 6.15410}}, 5},
	{"BtnRx2Scram", G_BtnRx2Scram, {0.43400, 0.90118, 6.16712}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.40610, 0.92786, 6.17528}, {0.46190, 0.92786, 6.17528}, {0.40610, 0.87450, 6.15897}, {0.46190, 0.87450, 6.15897}}, 0},
	{"BtnRx2Hold", G_BtnRx2Hold, {0.52948, 0.90462, 6.16859}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.49910, 0.91945, 6.17312}, {0.55986, 0.91945, 6.17312}, {0.49910, 0.88980, 6.16406}, {0.55986, 0.88980, 6.16406}}, 0},
	{"TogRx2Manual", G_TogRx2Manual, {0.27156, 0.77407, 6.12910}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.25668, 0.79283, 6.12709}, {0.28644, 0.79283, 6.12709}, {0.25668, 0.75844, 6.11658}, {0.28644, 0.75844, 6.11658}}, 0},
	{"GuardRx2Manual", G_GuardRx2Manual, {0.27156, 0.79054, 6.13246}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.25854, 0.79474, 6.12297}, {0.28458, 0.79474, 6.12297}, {0.25854, 0.75976, 6.11228}, {0.28458, 0.75976, 6.11228}}, 0},
	{"TogRx2Start", G_TogRx2Start, {0.27156, 0.68395, 6.10154}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.25668, 0.70271, 6.09954}, {0.28644, 0.70271, 6.09954}, {0.25668, 0.66832, 6.08903}, {0.28644, 0.66832, 6.08903}}, 0},
	{"GuardRx2Start", G_GuardRx2Start, {0.27156, 0.70042, 6.10491}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.25854, 0.70462, 6.09542}, {0.28458, 0.70462, 6.09542}, {0.25854, 0.66964, 6.08472}, {0.28458, 0.66964, 6.08472}}, 0},
	{"TogRx2Inhibit", G_TogRx2Inhibit, {0.43152, 0.77407, 6.12910}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.41664, 0.79283, 6.12709}, {0.44640, 0.79283, 6.12709}, {0.41664, 0.75844, 6.11658}, {0.44640, 0.75844, 6.11658}}, 0},
	{"GuardRx2Inhibit", G_GuardRx2Inhibit, {0.43152, 0.79054, 6.13246}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.41850, 0.79474, 6.12297}, {0.44454, 0.79474, 6.12297}, {0.41850, 0.75976, 6.11228}, {0.44454, 0.75976, 6.11228}}, 0},
	{"LeverRx2Drums", G_LeverRx2Drums, {0.35464, 0.65024, 6.08455}, {0.00000, 0.95630, 0.29237}, 0.16616, {{0.34100, 0.81773, 6.13471}, {0.36828, 0.81773, 6.13471}, {0.34100, 0.63986, 6.08033}, {0.36828, 0.63986, 6.08033}}, 0},
	{"TogXfeed", G_TogXfeed, {-0.11160, 0.74798, 6.12112}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.12648, 0.76674, 6.11912}, {-0.09672, 0.76674, 6.11912}, {-0.12648, 0.73236, 6.10861}, {-0.09672, 0.73236, 6.10861}}, 0},
	{"GuardXfeed", G_GuardXfeed, {-0.11160, 0.76446, 6.12448}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.12462, 0.76865, 6.11500}, {-0.09858, 0.76865, 6.11500}, {-0.12462, 0.73367, 6.10430}, {-0.09858, 0.73367, 6.10430}}, 0},
	{"TogRxPump", G_TogRxPump, {0.04340, 0.74798, 6.12112}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.02852, 0.76674, 6.11912}, {0.05828, 0.76674, 6.11912}, {0.02852, 0.73236, 6.10861}, {0.05828, 0.73236, 6.10861}}, 0},
	{"TogRadiator", G_TogRadiator, {0.13640, 0.74798, 6.12112}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.12152, 0.76674, 6.11912}, {0.15128, 0.76674, 6.11912}, {0.12152, 0.73236, 6.10861}, {0.15128, 0.73236, 6.10861}}, 0},
	{"KeyCountAudio", G_KeyCountAudio, {-0.11160, 0.65649, 6.09168}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.15066, 0.67309, 6.09676}, {-0.07254, 0.67309, 6.09676}, {-0.15066, 0.63989, 6.08661}, {-0.07254, 0.63989, 6.08661}}, 0},
};
const int NCONTROL = 25;

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"WinRx1Off", G_Displays, 350, 1480, 530, 1528},
	{"WinRx1Starting", G_Displays, 532, 1480, 712, 1528},
	{"WinRx1On", G_Displays, 714, 1480, 894, 1528},
	{"WinRx1Scram", G_Displays, 896, 1480, 1076, 1528},
	{"ReadRx1Time", G_Displays, 1678, 923, 1826, 979},
	{"GaugesRx1", G_Displays, 0, 923, 837, 1478},
	{"WinRx1Cooling", G_Displays, 1806, 1480, 1994, 1524},
	{"WinRx1Manual", G_Displays, 0, 1534, 180, 1578},
	{"WinRx1Inhibited", G_Displays, 182, 1534, 362, 1578},
	{"IntegrityRx1", G_Displays, 914, 0, 1166, 588},
	{"WinRx2Off", G_Displays, 1078, 1480, 1258, 1528},
	{"WinRx2Starting", G_Displays, 1260, 1480, 1440, 1528},
	{"WinRx2On", G_Displays, 1442, 1480, 1622, 1528},
	{"WinRx2Scram", G_Displays, 1624, 1480, 1804, 1528},
	{"ReadRx2Time", G_Displays, 1828, 923, 1976, 979},
	{"GaugesRx2", G_Displays, 839, 923, 1676, 1478},
	{"WinRx2Cooling", G_Displays, 364, 1534, 552, 1578},
	{"WinRx2Manual", G_Displays, 554, 1534, 734, 1578},
	{"WinRx2Inhibited", G_Displays, 736, 1534, 916, 1578},
	{"IntegrityRx2", G_Displays, 1168, 0, 1420, 588},
	{"MasterSystems", G_Displays, 0, 0, 912, 921},
	{"WinXfeed", G_Displays, 918, 1534, 1098, 1578},
	{"WinRadiator", G_Displays, 1100, 1534, 1280, 1578},
	{"WinRadRequired", G_Displays, 0, 1480, 348, 1532},
};
const int NDISPLAY = 24;

// the lit parts: shown only while lit
struct LitGroup { const char *name; UINT group; };
const LitGroup LIT[] = {
	{"LampRx1Scram", G_LampRx1Scram},
	{"LampRx1Hold", G_LampRx1Hold},
	{"LampRx2Scram", G_LampRx2Scram},
	{"LampRx2Hold", G_LampRx2Hold},
	{"LitKeyCountAudio", G_LitKeyCountAudio},
};
const int NLIT = 5;

// what lies beyond the page, for the flat view: hidden in the 3D cockpit
const UINT SIDE_GRP[] = {G_SideParts, G_SideFace_slate};
const int NSIDE_GRP = 2;

} // namespace dgvrx

#endif // !__DGVPANELRX_H
