// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The DeltaGlider V's modelled main panel (Meshes/DeltaGliderV/dgvp.msh): its groups, controls and displays.
// Written by Utils/VesselKit/DeltaGliderV/blender/dgv_panel.py. Do not edit by hand.
//
// Vessel frame, metres. A control moves from the pose it is modelled in: levers at 0, toggles down, the guard shut, the knob at
// its middle (12 o'clock: 0.5), keys out. Levers and keys slide `travel` metres along `axis`; toggles, the guard, the knob and the
// wheel turn `travel` radians about `axis` through `pivot`, by v' = v cos a + (axis x v) sin a + axis (axis . v)(1 - cos a) with
// the cross product written out in these components (as DgvHull.h's hinges).
// Main levers: `travel` up to MAX, MAIN_RETRO down to full retro. Toggles: from down to up. Knob: `travel` is its whole range, half
// of it to each side, clockwise more. Wheel: `travel` is one turn, a positive turn moves its front to the left (+); it looks the
// same every WHEEL_STEP. quad: top left, top right, bottom left, bottom right as the pilot sees them.

#ifndef __DGVPANEL_H
#define __DGVPANEL_H

#include "Orbitersdk.h"

namespace dgvpanel {

const UINT NGRP = 58;
const UINT G_Panel = 0;
const UINT G_Panel2 = 1;
const UINT G_Panel3 = 2;
const UINT G_Surround = 3;
const UINT G_SurroundFrame = 4;
const UINT G_LeverMainL = 5;
const UINT G_LeverMainR = 6;
const UINT G_LeverHover = 7;
const UINT G_TogRetro = 8;
const UINT G_KeyLevel = 9;
const UINT G_KeyHoldVS = 10;
const UINT G_KeyHoldAlt = 11;
const UINT G_KeyKillR = 12;
const UINT G_KeyHrlvl = 13;
const UINT G_KeyProG = 14;
const UINT G_KeyRetG = 15;
const UINT G_KeyNmlP = 16;
const UINT G_KeyNmlM = 17;
const UINT G_KeyLanding = 18;
const UINT G_KeyCabin = 19;
const UINT G_MfdL1 = 20;
const UINT G_MfdL2 = 21;
const UINT G_MfdL3 = 22;
const UINT G_MfdL4 = 23;
const UINT G_MfdL5 = 24;
const UINT G_MfdL6 = 25;
const UINT G_MfdR1 = 26;
const UINT G_MfdR2 = 27;
const UINT G_MfdR3 = 28;
const UINT G_MfdR4 = 29;
const UINT G_MfdR5 = 30;
const UINT G_MfdR6 = 31;
const UINT G_MfdPwr = 32;
const UINT G_MfdSel = 33;
const UINT G_MfdMnu = 34;
const UINT G_WheelVS = 35;
const UINT G_TogBay = 36;
const UINT G_GuardBay = 37;
const UINT G_KnobPanel = 38;
const UINT G_LitKeyLevel = 39;
const UINT G_LitKeyHoldVS = 40;
const UINT G_LitKeyHoldAlt = 41;
const UINT G_LitKeyKillR = 42;
const UINT G_LitKeyHrlvl = 43;
const UINT G_LitKeyProG = 44;
const UINT G_LitKeyRetG = 45;
const UINT G_LitKeyNmlP = 46;
const UINT G_LitKeyNmlM = 47;
const UINT G_LitKeyLanding = 48;
const UINT G_LitKeyCabin = 49;
const UINT G_WinRetroOpen = 50;
const UINT G_WinRetroClosed = 51;
const UINT G_MfdLabels = 52;
const UINT G_MfdDisplay = 53;
const UINT G_ReadVS = 54;
const UINT G_ReadAlt = 55;
const UINT G_Backlight = 56;
const UINT G_Glass = 57;

// textures (1-based, as in the mesh file)
const UINT T_Dyn = 4;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.93102, 6.17980}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; };
const Control CONTROL[] = {
	{"LeverMainL", G_LeverMainL, {-0.56051, 0.82100, 6.13675}, {0.00000, 0.95630, 0.29237}, 0.10416, {{-0.56823, 0.93394, 6.17024}, {-0.55279, 0.93394, 6.17024}, {-0.56823, 0.77623, 6.12202}, {-0.55279, 0.77623, 6.12202}}},
	{"LeverMainR", G_LeverMainR, {-0.54433, 0.82100, 6.13675}, {0.00000, 0.95630, 0.29237}, 0.10416, {{-0.55205, 0.93394, 6.17024}, {-0.53661, 0.93394, 6.17024}, {-0.55205, 0.77623, 6.12202}, {-0.53661, 0.77623, 6.12202}}},
	{"LeverHover", G_LeverHover, {-0.48980, 0.78898, 6.12696}, {0.00000, 0.95630, 0.29237}, 0.13764, {{-0.50344, 0.93394, 6.17024}, {-0.47616, 0.93394, 6.17024}, {-0.50344, 0.77623, 6.12202}, {-0.47616, 0.77623, 6.12202}}},
	{"TogRetro", G_TogRetro, {-0.41788, 0.87605, 6.16027}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.43276, 0.89481, 6.15827}, {-0.40300, 0.89481, 6.15827}, {-0.43276, 0.86042, 6.14776}, {-0.40300, 0.86042, 6.14776}}},
	{"KeyLevel", G_KeyLevel, {-0.55428, 0.73001, 6.11416}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.58342, 0.74424, 6.11851}, {-0.52514, 0.74424, 6.11851}, {-0.58342, 0.71578, 6.10981}, {-0.52514, 0.71578, 6.10981}}},
	{"KeyHoldVS", G_KeyHoldVS, {-0.48608, 0.73001, 6.11416}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.51522, 0.74424, 6.11851}, {-0.45694, 0.74424, 6.11851}, {-0.51522, 0.71578, 6.10981}, {-0.45694, 0.71578, 6.10981}}},
	{"KeyHoldAlt", G_KeyHoldAlt, {-0.41788, 0.73001, 6.11416}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.44702, 0.74424, 6.11851}, {-0.38874, 0.74424, 6.11851}, {-0.44702, 0.71578, 6.10981}, {-0.38874, 0.71578, 6.10981}}},
	{"KeyKillR", G_KeyKillR, {-0.34968, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.36859, 0.67428, 6.09712}, {-0.33077, 0.67428, 6.09712}, {-0.36859, 0.64582, 6.08842}, {-0.33077, 0.64582, 6.08842}}},
	{"KeyHrlvl", G_KeyHrlvl, {-0.30721, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.32612, 0.67428, 6.09712}, {-0.28830, 0.67428, 6.09712}, {-0.32612, 0.64582, 6.08842}, {-0.28830, 0.64582, 6.08842}}},
	{"KeyProG", G_KeyProG, {-0.26474, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.28365, 0.67428, 6.09712}, {-0.24583, 0.67428, 6.09712}, {-0.28365, 0.64582, 6.08842}, {-0.24583, 0.64582, 6.08842}}},
	{"KeyRetG", G_KeyRetG, {-0.22227, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.24118, 0.67428, 6.09712}, {-0.20336, 0.67428, 6.09712}, {-0.24118, 0.64582, 6.08842}, {-0.20336, 0.64582, 6.08842}}},
	{"KeyNmlP", G_KeyNmlP, {-0.17980, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.19871, 0.67428, 6.09712}, {-0.16089, 0.67428, 6.09712}, {-0.19871, 0.64582, 6.08842}, {-0.16089, 0.64582, 6.08842}}},
	{"KeyNmlM", G_KeyNmlM, {-0.13733, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.15624, 0.67428, 6.09712}, {-0.11842, 0.67428, 6.09712}, {-0.15624, 0.64582, 6.08842}, {-0.11842, 0.64582, 6.08842}}},
	{"KeyLanding", G_KeyLanding, {-0.07719, 0.79167, 6.13301}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.10106, 0.80471, 6.13700}, {-0.05332, 0.80471, 6.13700}, {-0.10106, 0.77863, 6.12903}, {-0.05332, 0.77863, 6.12903}}},
	{"KeyCabin", G_KeyCabin, {-0.07719, 0.75728, 6.12250}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.10106, 0.77033, 6.12649}, {-0.05332, 0.77033, 6.12649}, {-0.10106, 0.74424, 6.11851}, {-0.05332, 0.74424, 6.11851}}},
	{"MfdL1", G_MfdL1, {-0.36332, 0.90966, 6.16909}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.91737, 6.17144}, {-0.35340, 0.91737, 6.17144}, {-0.37324, 0.90195, 6.16673}, {-0.35340, 0.90195, 6.16673}}},
	{"MfdL2", G_MfdL2, {-0.36332, 0.88073, 6.16024}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.88843, 6.16260}, {-0.35340, 0.88843, 6.16260}, {-0.37324, 0.87302, 6.15788}, {-0.35340, 0.87302, 6.15788}}},
	{"MfdL3", G_MfdL3, {-0.36332, 0.85179, 6.15139}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.85950, 6.15375}, {-0.35340, 0.85950, 6.15375}, {-0.37324, 0.84408, 6.14904}, {-0.35340, 0.84408, 6.14904}}},
	{"MfdL4", G_MfdL4, {-0.36332, 0.82286, 6.14255}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.83057, 6.14491}, {-0.35340, 0.83057, 6.14491}, {-0.37324, 0.81515, 6.14019}, {-0.35340, 0.81515, 6.14019}}},
	{"MfdL5", G_MfdL5, {-0.36332, 0.79392, 6.13370}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.80163, 6.13606}, {-0.35340, 0.80163, 6.13606}, {-0.37324, 0.78622, 6.13135}, {-0.35340, 0.78622, 6.13135}}},
	{"MfdL6", G_MfdL6, {-0.36332, 0.76499, 6.12486}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.77270, 6.12721}, {-0.35340, 0.77270, 6.12721}, {-0.37324, 0.75728, 6.12250}, {-0.35340, 0.75728, 6.12250}}},
	{"MfdR1", G_MfdR1, {-0.12276, 0.90966, 6.16909}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.91737, 6.17144}, {-0.11284, 0.91737, 6.17144}, {-0.13268, 0.90195, 6.16673}, {-0.11284, 0.90195, 6.16673}}},
	{"MfdR2", G_MfdR2, {-0.12276, 0.88073, 6.16024}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.88843, 6.16260}, {-0.11284, 0.88843, 6.16260}, {-0.13268, 0.87302, 6.15788}, {-0.11284, 0.87302, 6.15788}}},
	{"MfdR3", G_MfdR3, {-0.12276, 0.85179, 6.15139}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.85950, 6.15375}, {-0.11284, 0.85950, 6.15375}, {-0.13268, 0.84408, 6.14904}, {-0.11284, 0.84408, 6.14904}}},
	{"MfdR4", G_MfdR4, {-0.12276, 0.82286, 6.14255}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.83057, 6.14491}, {-0.11284, 0.83057, 6.14491}, {-0.13268, 0.81515, 6.14019}, {-0.11284, 0.81515, 6.14019}}},
	{"MfdR5", G_MfdR5, {-0.12276, 0.79392, 6.13370}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.80163, 6.13606}, {-0.11284, 0.80163, 6.13606}, {-0.13268, 0.78622, 6.13135}, {-0.11284, 0.78622, 6.13135}}},
	{"MfdR6", G_MfdR6, {-0.12276, 0.76499, 6.12486}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.77270, 6.12721}, {-0.11284, 0.77270, 6.12721}, {-0.13268, 0.75728, 6.12250}, {-0.11284, 0.75728, 6.12250}}},
	{"MfdPwr", G_MfdPwr, {-0.32984, 0.72408, 6.11235}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.34162, 0.73119, 6.11452}, {-0.31806, 0.73119, 6.11452}, {-0.34162, 0.71696, 6.11017}, {-0.31806, 0.71696, 6.11017}}},
	{"MfdSel", G_MfdSel, {-0.18104, 0.72408, 6.11235}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.19282, 0.73119, 6.11452}, {-0.16926, 0.73119, 6.11452}, {-0.19282, 0.71696, 6.11017}, {-0.16926, 0.71696, 6.11017}}},
	{"MfdMnu", G_MfdMnu, {-0.15500, 0.72408, 6.11235}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.16678, 0.73119, 6.11452}, {-0.14322, 0.73119, 6.11452}, {-0.16678, 0.71696, 6.11017}, {-0.14322, 0.71696, 6.11017}}},
	{"WheelVS", G_WheelVS, {-0.42904, 0.66969, 6.13546}, {0.00000, 0.95630, 0.29237}, 6.28319, {{-0.46252, 0.68969, 6.10184}, {-0.39556, 0.68969, 6.10184}, {-0.46252, 0.67190, 6.09640}, {-0.39556, 0.67190, 6.09640}}},
	{"TogBay", G_TogBay, {-0.07719, 0.86893, 6.15810}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.08959, 0.89125, 6.15719}, {-0.06479, 0.89125, 6.15719}, {-0.08959, 0.84975, 6.14450}, {-0.06479, 0.84975, 6.14450}}},
	{"GuardBay", G_GuardBay, {-0.07719, 0.88897, 6.16255}, {1.00000, 0.00000, 0.00000}, 1.85000, {{-0.09021, 0.89419, 6.14972}, {-0.06417, 0.89419, 6.14972}, {-0.09021, 0.85090, 6.13648}, {-0.06417, 0.85090, 6.13648}}},
	{"KnobPanel", G_KnobPanel, {-0.07719, 0.67488, 6.10149}, {0.00000, 0.29237, -0.95630}, 4.71239, {{-0.09455, 0.69382, 6.09892}, {-0.05983, 0.69382, 6.09892}, {-0.09455, 0.66062, 6.08877}, {-0.05983, 0.66062, 6.08877}}},
};
const int NCONTROL = 34;
const double MAIN_RETRO = 0.03348;     // the main levers' way down from 0 to full retro [m]
const double WHEEL_STEP = 0.092400;    // one tooth of the wheel [rad]

// the displays' width / height as they stand on the panel
const double ASPECT_MFD = 1.0;
const double ASPECT_READ = 3.8000;
const double ASPECT_LABEL = 1.5467;     // (each of the 12 fields of MfdLabels, 128 x 83 texels)
//     and their fields on the dynamic texture (1024 x 512): MfdL1..6 x 0..128, MfdR1..6 x 128..256, rows of 83; ReadVS x 512..1024 y 0..135, ReadAlt y 135..270

} // namespace dgvpanel

#endif // !__DGVPANEL_H
