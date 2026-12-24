// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A page of the DeltaGlider V's modelled panel (Meshes/DeltaGliderV/dgvp.msh): its groups, controls and displays.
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
// Frost: over the windscreen; its material's opacity (diffuse a, 0 .. 0.99) is how far it has grown.
// DISPLAY: flat pieces of black glass, all on texture T_Dyn (DYN_W x DYN_H), each at its rectangle there [texels; x1, y1 exclusive],
// v down, equally scaled in both directions. The Mfd..Display groups have uv 0..1. Lit.. and Lamp.. groups are shown only while lit.
// Ink: the plates' lettering; its material's emission is the light behind it (not additive).

#ifndef __DGVPANEL_H
#define __DGVPANEL_H

#include "Orbitersdk.h"

namespace dgvpanel {

const UINT NGRP = 111;
const UINT G_Parts = 0;
const UINT G_Face_strip = 1;
const UINT G_Face_plate = 2;
const UINT G_Surround = 3;
const UINT G_SurroundPanels = 4;
const UINT G_SurroundSoft = 5;
const UINT G_SurroundFrame = 6;
const UINT G_BtnMasterWarning = 7;
const UINT G_BtnMasterCaution = 8;
const UINT G_KeyHudOff = 9;
const UINT G_KeyHudOrbit = 10;
const UINT G_KeyHudSurf = 11;
const UINT G_KeyHudDock = 12;
const UINT G_KeyHudColour = 13;
const UINT G_KeyLanding = 14;
const UINT G_KeyNav = 15;
const UINT G_KeyStrobe = 16;
const UINT G_KeyCabin = 17;
const UINT G_KnobHudBrt = 18;
const UINT G_KnobPanel = 19;
const UINT G_KeyStartStop = 20;
const UINT G_KeyReset = 21;
const UINT G_KeyCallouts = 22;
const UINT G_LeverMainL = 23;
const UINT G_LeverMainR = 24;
const UINT G_LeverHover = 25;
const UINT G_TogRetro = 26;
const UINT G_KeyLevel = 27;
const UINT G_KeyHoldVS = 28;
const UINT G_KeyHoldAlt = 29;
const UINT G_WheelVS = 30;
const UINT G_MfdLL1 = 31;
const UINT G_MfdLL2 = 32;
const UINT G_MfdLL3 = 33;
const UINT G_MfdLL4 = 34;
const UINT G_MfdLL5 = 35;
const UINT G_MfdLL6 = 36;
const UINT G_MfdLR1 = 37;
const UINT G_MfdLR2 = 38;
const UINT G_MfdLR3 = 39;
const UINT G_MfdLR4 = 40;
const UINT G_MfdLR5 = 41;
const UINT G_MfdLR6 = 42;
const UINT G_MfdLPwr = 43;
const UINT G_MfdLSel = 44;
const UINT G_MfdLMnu = 45;
const UINT G_MfdRL1 = 46;
const UINT G_MfdRL2 = 47;
const UINT G_MfdRL3 = 48;
const UINT G_MfdRL4 = 49;
const UINT G_MfdRL5 = 50;
const UINT G_MfdRL6 = 51;
const UINT G_MfdRR1 = 52;
const UINT G_MfdRR2 = 53;
const UINT G_MfdRR3 = 54;
const UINT G_MfdRR4 = 55;
const UINT G_MfdRR5 = 56;
const UINT G_MfdRR6 = 57;
const UINT G_MfdRPwr = 58;
const UINT G_MfdRSel = 59;
const UINT G_MfdRMnu = 60;
const UINT G_KeyKillR = 61;
const UINT G_KeyHrlvl = 62;
const UINT G_KeyProG = 63;
const UINT G_KeyRetG = 64;
const UINT G_KeyNmlP = 65;
const UINT G_KeyNmlM = 66;
const UINT G_RotRcsMode = 67;
const UINT G_RotAfCtrl = 68;
const UINT G_KeyExtViewer = 69;
const UINT G_LeverGear = 70;
const UINT G_LeverAirbrake = 71;
const UINT G_WheelTrim = 72;
const UINT G_LeverBrakeL = 73;
const UINT G_LeverBrakeR = 74;
const UINT G_TogParkBrk = 75;
const UINT G_LampMasterWarning = 76;
const UINT G_LampMasterCaution = 77;
const UINT G_LitKeyHudOff = 78;
const UINT G_LitKeyHudOrbit = 79;
const UINT G_LitKeyHudSurf = 80;
const UINT G_LitKeyHudDock = 81;
const UINT G_LitKeyHudColour = 82;
const UINT G_LitKeyLanding = 83;
const UINT G_LitKeyNav = 84;
const UINT G_LitKeyStrobe = 85;
const UINT G_LitKeyCabin = 86;
const UINT G_LitKeyStartStop = 87;
const UINT G_LitKeyReset = 88;
const UINT G_LitKeyCallouts = 89;
const UINT G_LitKeyLevel = 90;
const UINT G_LitKeyHoldVS = 91;
const UINT G_LitKeyHoldAlt = 92;
const UINT G_LitKeyKillR = 93;
const UINT G_LitKeyHrlvl = 94;
const UINT G_LitKeyProG = 95;
const UINT G_LitKeyRetG = 96;
const UINT G_LitKeyNmlP = 97;
const UINT G_LitKeyNmlM = 98;
const UINT G_LitKeyExtViewer = 99;
const UINT G_LampGearNose = 100;
const UINT G_LampGearLeft = 101;
const UINT G_LampGearRight = 102;
const UINT G_MfdLDisplay = 103;
const UINT G_MfdRDisplay = 104;
const UINT G_Displays = 105;
const UINT G_Wear = 106;
const UINT G_Ink = 107;
const UINT G_Glass = 108;
const UINT G_Hud = 109;
const UINT G_Frost = 110;

// textures (1-based, as in the mesh file)
const UINT T_Dyn = 7;
const int DYN_W = 1024, DYN_H = 1024;
const UINT T_Hud = 11;
const double ASPECT_HUD = 2.8421;     // width / height
// the quad's place in the pilot's picture of 1920 x 1080, 40 degrees high: left, top, right, bottom
const int HUD_X0 = 420, HUD_Y0 = 24, HUD_X1 = 1500, HUD_Y1 = 404;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.95640, 6.48840}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};
const double SCALE = 0.800;     // of the page: its drawing's pixel is 0.62 mm times this

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"BtnMasterWarning", G_BtnMasterWarning, {-0.44342, 0.98660, 6.49479}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.46674, 0.99751, 6.49813}, {-0.42011, 0.99751, 6.49813}, {-0.46674, 0.97569, 6.49145}, {-0.42011, 0.97569, 6.49145}}, 0},
	{"BtnMasterCaution", G_BtnMasterCaution, {-0.39085, 0.98660, 6.49479}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.41416, 0.99751, 6.49813}, {-0.36754, 0.99751, 6.49813}, {-0.41416, 0.97569, 6.49145}, {-0.36754, 0.97569, 6.49145}}, 0},
	{"KeyHudOff", G_KeyHudOff, {-0.34323, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.35786, 0.99433, 6.49665}, {-0.32860, 0.99433, 6.49665}, {-0.35786, 0.97441, 6.49056}, {-0.32860, 0.97441, 6.49056}}, 0},
	{"KeyHudOrbit", G_KeyHudOrbit, {-0.30950, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.32414, 0.99433, 6.49665}, {-0.29487, 0.99433, 6.49665}, {-0.32414, 0.97441, 6.49056}, {-0.29487, 0.97441, 6.49056}}, 0},
	{"KeyHudSurf", G_KeyHudSurf, {-0.27578, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.29041, 0.99433, 6.49665}, {-0.26114, 0.99433, 6.49665}, {-0.29041, 0.97441, 6.49056}, {-0.26114, 0.97441, 6.49056}}, 0},
	{"KeyHudDock", G_KeyHudDock, {-0.24205, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.25668, 0.99433, 6.49665}, {-0.22742, 0.99433, 6.49665}, {-0.25668, 0.97441, 6.49056}, {-0.22742, 0.97441, 6.49056}}, 0},
	{"KeyHudColour", G_KeyHudColour, {-0.20832, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.22295, 0.99433, 6.49665}, {-0.19369, 0.99433, 6.49665}, {-0.22295, 0.97441, 6.49056}, {-0.19369, 0.97441, 6.49056}}, 0},
	{"KeyLanding", G_KeyLanding, {-0.11011, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.12946, 0.99433, 6.49665}, {-0.09077, 0.99433, 6.49665}, {-0.12946, 0.97441, 6.49056}, {-0.09077, 0.97441, 6.49056}}, 0},
	{"KeyNav", G_KeyNav, {-0.06646, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.08581, 0.99433, 6.49665}, {-0.04712, 0.99433, 6.49665}, {-0.08581, 0.97441, 6.49056}, {-0.04712, 0.97441, 6.49056}}, 0},
	{"KeyStrobe", G_KeyStrobe, {-0.02282, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.04216, 0.99433, 6.49665}, {-0.00347, 0.99433, 6.49665}, {-0.04216, 0.97441, 6.49056}, {-0.00347, 0.97441, 6.49056}}, 0},
	{"KeyCabin", G_KeyCabin, {0.02083, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.00149, 0.99433, 6.49665}, {0.04018, 0.99433, 6.49665}, {0.00149, 0.97441, 6.49056}, {0.04018, 0.97441, 6.49056}}, 0},
	{"KnobHudBrt", G_KnobHudBrt, {-0.16765, 0.98533, 6.49725}, {0.00000, 0.29237, -0.95630}, 4.71239, {{-0.17707, 0.99622, 6.49388}, {-0.15822, 0.99622, 6.49388}, {-0.17707, 0.97819, 6.48837}, {-0.15822, 0.97819, 6.48837}}, 0},
	{"KnobPanel", G_KnobPanel, {0.07539, 0.98533, 6.49725}, {0.00000, 0.29237, -0.95630}, 4.71239, {{0.06597, 0.99622, 6.49388}, {0.08482, 0.99622, 6.49388}, {0.06597, 0.97819, 6.48837}, {0.08482, 0.97819, 6.48837}}, 0},
	{"KeyStartStop", G_KeyStartStop, {0.31843, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.30157, 0.99433, 6.49665}, {0.33530, 0.99433, 6.49665}, {0.30157, 0.97441, 6.49056}, {0.33530, 0.97441, 6.49056}}, 0},
	{"KeyReset", G_KeyReset, {0.35811, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.34125, 0.99433, 6.49665}, {0.37498, 0.99433, 6.49665}, {0.34125, 0.97441, 6.49056}, {0.37498, 0.97441, 6.49056}}, 0},
	{"KeyCallouts", G_KeyCallouts, {0.42954, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.40622, 0.99433, 6.49665}, {0.45285, 0.99433, 6.49665}, {0.40622, 0.97441, 6.49056}, {0.45285, 0.97441, 6.49056}}, 0},
	{"LeverMainL", G_LeverMainL, {-0.44841, 0.86838, 6.45396}, {0.00000, 0.95630, 0.29237}, 0.08333, {{-0.45458, 0.95874, 6.48075}, {-0.44223, 0.95874, 6.48075}, {-0.45458, 0.83257, 6.44218}, {-0.44223, 0.83257, 6.44218}}, 0},
	{"LeverMainR", G_LeverMainR, {-0.43546, 0.86838, 6.45396}, {0.00000, 0.95630, 0.29237}, 0.08333, {{-0.44164, 0.95874, 6.48075}, {-0.42929, 0.95874, 6.48075}, {-0.44164, 0.83257, 6.44218}, {-0.42929, 0.83257, 6.44218}}, 0},
	{"LeverHover", G_LeverHover, {-0.39184, 0.84277, 6.44613}, {0.00000, 0.95630, 0.29237}, 0.11011, {{-0.40275, 0.95874, 6.48075}, {-0.38093, 0.95874, 6.48075}, {-0.40275, 0.83257, 6.44218}, {-0.38093, 0.83257, 6.44218}}, 0},
	{"TogRetro", G_TogRetro, {-0.33430, 0.91242, 6.47278}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.34621, 0.92743, 6.47118}, {-0.32240, 0.92743, 6.47118}, {-0.34621, 0.89992, 6.46277}, {-0.32240, 0.89992, 6.46277}}, 0},
	{"KeyLevel", G_KeyLevel, {-0.44342, 0.79559, 6.43589}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.46674, 0.80697, 6.43937}, {-0.42011, 0.80697, 6.43937}, {-0.46674, 0.78421, 6.43241}, {-0.42011, 0.78421, 6.43241}}, 0},
	{"KeyHoldVS", G_KeyHoldVS, {-0.38886, 0.79559, 6.43589}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.41218, 0.80697, 6.43937}, {-0.36555, 0.80697, 6.43937}, {-0.41218, 0.78421, 6.43241}, {-0.36555, 0.78421, 6.43241}}, 0},
	{"KeyHoldAlt", G_KeyHoldAlt, {-0.33430, 0.79559, 6.43589}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.35762, 0.80697, 6.43937}, {-0.31099, 0.80697, 6.43937}, {-0.35762, 0.78421, 6.43241}, {-0.31099, 0.78421, 6.43241}}, 0},
	{"WheelVS", G_WheelVS, {-0.34323, 0.74768, 6.45178}, {0.00000, 0.95630, 0.29237}, 6.28319, {{-0.37002, 0.76334, 6.42603}, {-0.31645, 0.76334, 6.42603}, {-0.37002, 0.74911, 6.42168}, {-0.31645, 0.74911, 6.42168}}, 0},
	{"MfdLL1", G_MfdLL1, {-0.29066, 0.93931, 6.47983}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.94548, 6.48171}, {-0.28272, 0.94548, 6.48171}, {-0.29859, 0.93315, 6.47794}, {-0.28272, 0.93315, 6.47794}}, 0},
	{"MfdLL2", G_MfdLL2, {-0.29066, 0.91616, 6.47275}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.92233, 6.47464}, {-0.28272, 0.92233, 6.47464}, {-0.29859, 0.91000, 6.47087}, {-0.28272, 0.91000, 6.47087}}, 0},
	{"MfdLL3", G_MfdLL3, {-0.29066, 0.89302, 6.46568}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.89918, 6.46756}, {-0.28272, 0.89918, 6.46756}, {-0.29859, 0.88685, 6.46379}, {-0.28272, 0.88685, 6.46379}}, 0},
	{"MfdLL4", G_MfdLL4, {-0.29066, 0.86987, 6.45860}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.87604, 6.46048}, {-0.28272, 0.87604, 6.46048}, {-0.29859, 0.86370, 6.45671}, {-0.28272, 0.86370, 6.45671}}, 0},
	{"MfdLL5", G_MfdLL5, {-0.29066, 0.84672, 6.45152}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.85289, 6.45341}, {-0.28272, 0.85289, 6.45341}, {-0.29859, 0.84056, 6.44964}, {-0.28272, 0.84056, 6.44964}}, 0},
	{"MfdLL6", G_MfdLL6, {-0.29066, 0.82358, 6.44445}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.82974, 6.44633}, {-0.28272, 0.82974, 6.44633}, {-0.29859, 0.81741, 6.44256}, {-0.28272, 0.81741, 6.44256}}, 0},
	{"MfdLR1", G_MfdLR1, {-0.09821, 0.93931, 6.47983}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.94548, 6.48171}, {-0.09027, 0.94548, 6.48171}, {-0.10614, 0.93315, 6.47794}, {-0.09027, 0.93315, 6.47794}}, 0},
	{"MfdLR2", G_MfdLR2, {-0.09821, 0.91616, 6.47275}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.92233, 6.47464}, {-0.09027, 0.92233, 6.47464}, {-0.10614, 0.91000, 6.47087}, {-0.09027, 0.91000, 6.47087}}, 0},
	{"MfdLR3", G_MfdLR3, {-0.09821, 0.89302, 6.46568}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.89918, 6.46756}, {-0.09027, 0.89918, 6.46756}, {-0.10614, 0.88685, 6.46379}, {-0.09027, 0.88685, 6.46379}}, 0},
	{"MfdLR4", G_MfdLR4, {-0.09821, 0.86987, 6.45860}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.87604, 6.46048}, {-0.09027, 0.87604, 6.46048}, {-0.10614, 0.86370, 6.45671}, {-0.09027, 0.86370, 6.45671}}, 0},
	{"MfdLR5", G_MfdLR5, {-0.09821, 0.84672, 6.45152}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.85289, 6.45341}, {-0.09027, 0.85289, 6.45341}, {-0.10614, 0.84056, 6.44964}, {-0.09027, 0.84056, 6.44964}}, 0},
	{"MfdLR6", G_MfdLR6, {-0.09821, 0.82358, 6.44445}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.82974, 6.44633}, {-0.09027, 0.82974, 6.44633}, {-0.10614, 0.81741, 6.44256}, {-0.09027, 0.81741, 6.44256}}, 0},
	{"MfdLPwr", G_MfdLPwr, {-0.26387, 0.79085, 6.43444}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.27330, 0.79654, 6.43618}, {-0.25445, 0.79654, 6.43618}, {-0.27330, 0.78516, 6.43270}, {-0.25445, 0.78516, 6.43270}}, 0},
	{"MfdLSel", G_MfdLSel, {-0.14483, 0.79085, 6.43444}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.15426, 0.79654, 6.43618}, {-0.13541, 0.79654, 6.43618}, {-0.15426, 0.78516, 6.43270}, {-0.13541, 0.78516, 6.43270}}, 0},
	{"MfdLMnu", G_MfdLMnu, {-0.12400, 0.79085, 6.43444}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.13342, 0.79654, 6.43618}, {-0.11458, 0.79654, 6.43618}, {-0.13342, 0.78516, 6.43270}, {-0.11458, 0.78516, 6.43270}}, 0},
	{"MfdRL1", G_MfdRL1, {0.09920, 0.93931, 6.47983}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.94548, 6.48171}, {0.10714, 0.94548, 6.48171}, {0.09126, 0.93315, 6.47794}, {0.10714, 0.93315, 6.47794}}, 0},
	{"MfdRL2", G_MfdRL2, {0.09920, 0.91616, 6.47275}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.92233, 6.47464}, {0.10714, 0.92233, 6.47464}, {0.09126, 0.91000, 6.47087}, {0.10714, 0.91000, 6.47087}}, 0},
	{"MfdRL3", G_MfdRL3, {0.09920, 0.89302, 6.46568}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.89918, 6.46756}, {0.10714, 0.89918, 6.46756}, {0.09126, 0.88685, 6.46379}, {0.10714, 0.88685, 6.46379}}, 0},
	{"MfdRL4", G_MfdRL4, {0.09920, 0.86987, 6.45860}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.87604, 6.46048}, {0.10714, 0.87604, 6.46048}, {0.09126, 0.86370, 6.45671}, {0.10714, 0.86370, 6.45671}}, 0},
	{"MfdRL5", G_MfdRL5, {0.09920, 0.84672, 6.45152}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.85289, 6.45341}, {0.10714, 0.85289, 6.45341}, {0.09126, 0.84056, 6.44964}, {0.10714, 0.84056, 6.44964}}, 0},
	{"MfdRL6", G_MfdRL6, {0.09920, 0.82358, 6.44445}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.82974, 6.44633}, {0.10714, 0.82974, 6.44633}, {0.09126, 0.81741, 6.44256}, {0.10714, 0.81741, 6.44256}}, 0},
	{"MfdRR1", G_MfdRR1, {0.29165, 0.93931, 6.47983}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.94548, 6.48171}, {0.29958, 0.94548, 6.48171}, {0.28371, 0.93315, 6.47794}, {0.29958, 0.93315, 6.47794}}, 0},
	{"MfdRR2", G_MfdRR2, {0.29165, 0.91616, 6.47275}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.92233, 6.47464}, {0.29958, 0.92233, 6.47464}, {0.28371, 0.91000, 6.47087}, {0.29958, 0.91000, 6.47087}}, 0},
	{"MfdRR3", G_MfdRR3, {0.29165, 0.89302, 6.46568}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.89918, 6.46756}, {0.29958, 0.89918, 6.46756}, {0.28371, 0.88685, 6.46379}, {0.29958, 0.88685, 6.46379}}, 0},
	{"MfdRR4", G_MfdRR4, {0.29165, 0.86987, 6.45860}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.87604, 6.46048}, {0.29958, 0.87604, 6.46048}, {0.28371, 0.86370, 6.45671}, {0.29958, 0.86370, 6.45671}}, 0},
	{"MfdRR5", G_MfdRR5, {0.29165, 0.84672, 6.45152}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.85289, 6.45341}, {0.29958, 0.85289, 6.45341}, {0.28371, 0.84056, 6.44964}, {0.29958, 0.84056, 6.44964}}, 0},
	{"MfdRR6", G_MfdRR6, {0.29165, 0.82358, 6.44445}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.82974, 6.44633}, {0.29958, 0.82974, 6.44633}, {0.28371, 0.81741, 6.44256}, {0.29958, 0.81741, 6.44256}}, 0},
	{"MfdRPwr", G_MfdRPwr, {0.12598, 0.79085, 6.43444}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.11656, 0.79654, 6.43618}, {0.13541, 0.79654, 6.43618}, {0.11656, 0.78516, 6.43270}, {0.13541, 0.78516, 6.43270}}, 0},
	{"MfdRSel", G_MfdRSel, {0.24502, 0.79085, 6.43444}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.23560, 0.79654, 6.43618}, {0.25445, 0.79654, 6.43618}, {0.23560, 0.78516, 6.43270}, {0.25445, 0.78516, 6.43270}}, 0},
	{"MfdRMnu", G_MfdRMnu, {0.26586, 0.79085, 6.43444}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.25643, 0.79654, 6.43618}, {0.27528, 0.79654, 6.43618}, {0.25643, 0.78516, 6.43270}, {0.27528, 0.78516, 6.43270}}, 0},
	{"KeyKillR", G_KeyKillR, {-0.27974, 0.73962, 6.41878}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.29487, 0.75100, 6.42226}, {-0.26462, 0.75100, 6.42226}, {-0.29487, 0.72824, 6.41530}, {-0.26462, 0.72824, 6.41530}}, 0},
	{"KeyHrlvl", G_KeyHrlvl, {-0.24577, 0.73962, 6.41878}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.26090, 0.75100, 6.42226}, {-0.23064, 0.75100, 6.42226}, {-0.26090, 0.72824, 6.41530}, {-0.23064, 0.72824, 6.41530}}, 0},
	{"KeyProG", G_KeyProG, {-0.21179, 0.73962, 6.41878}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.22692, 0.75100, 6.42226}, {-0.19666, 0.75100, 6.42226}, {-0.22692, 0.72824, 6.41530}, {-0.19666, 0.72824, 6.41530}}, 0},
	{"KeyRetG", G_KeyRetG, {-0.17782, 0.73962, 6.41878}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.19294, 0.75100, 6.42226}, {-0.16269, 0.75100, 6.42226}, {-0.19294, 0.72824, 6.41530}, {-0.16269, 0.72824, 6.41530}}, 0},
	{"KeyNmlP", G_KeyNmlP, {-0.14384, 0.73962, 6.41878}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.15897, 0.75100, 6.42226}, {-0.12871, 0.75100, 6.42226}, {-0.15897, 0.72824, 6.41530}, {-0.12871, 0.72824, 6.41530}}, 0},
	{"KeyNmlM", G_KeyNmlM, {-0.10986, 0.73962, 6.41878}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.12499, 0.75100, 6.42226}, {-0.09474, 0.75100, 6.42226}, {-0.12499, 0.72824, 6.41530}, {-0.09474, 0.72824, 6.41530}}, 0},
	{"RotRcsMode", G_RotRcsMode, {0.12499, 0.72778, 6.41850}, {0.00000, 0.29237, -0.95630}, 1.39626, {{0.11110, 0.74387, 6.41506}, {0.13888, 0.74387, 6.41506}, {0.11110, 0.71683, 6.40679}, {0.13888, 0.71683, 6.40679}}, 3},
	{"RotAfCtrl", G_RotAfCtrl, {0.19046, 0.72778, 6.41850}, {0.00000, 0.29237, -0.95630}, 1.39626, {{0.17658, 0.74387, 6.41506}, {0.20435, 0.74387, 6.41506}, {0.17658, 0.71683, 6.40679}, {0.20435, 0.71683, 6.40679}}, 2},
	{"KeyExtViewer", G_KeyExtViewer, {0.23610, 0.73013, 6.41588}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.22072, 0.74152, 6.41936}, {0.25147, 0.74152, 6.41936}, {0.22072, 0.71875, 6.41240}, {0.25147, 0.71875, 6.41240}}, 0},
	{"LeverGear", G_LeverGear, {0.33331, 0.84656, 6.44729}, {0.00000, 0.95630, 0.29237}, 0.07738, {{0.32488, 0.93218, 6.47263}, {0.34174, 0.93218, 6.47263}, {0.32488, 0.83541, 6.44305}, {0.34174, 0.83541, 6.44305}}, 0},
	{"LeverAirbrake", G_LeverAirbrake, {0.39829, 0.93574, 6.47455}, {0.00000, -0.95630, -0.29237}, 0.05853, {{0.38886, 0.94641, 6.47698}, {0.40771, 0.94641, 6.47698}, {0.38886, 0.87051, 6.45378}, {0.40771, 0.87051, 6.45378}}, 0},
	{"WheelTrim", G_WheelTrim, {0.45334, 0.89337, 6.51472}, {1.00000, 0.00000, 0.00000}, 6.28319, {{0.44640, 0.94405, 6.48128}, {0.46029, 0.94405, 6.48128}, {0.44640, 0.87006, 6.45866}, {0.46029, 0.87006, 6.45866}}, 0},
	{"LeverBrakeL", G_LeverBrakeL, {0.35018, 0.79344, 6.43105}, {0.00000, -0.95630, -0.29237}, 0.05754, {{0.33827, 0.81739, 6.43753}, {0.36208, 0.81739, 6.43753}, {0.33827, 0.71494, 6.40621}, {0.36208, 0.71494, 6.40621}}, 0},
	{"LeverBrakeR", G_LeverBrakeR, {0.37994, 0.79344, 6.43105}, {0.00000, -0.95630, -0.29237}, 0.05754, {{0.36803, 0.81739, 6.43753}, {0.39184, 0.81739, 6.43753}, {0.36803, 0.71494, 6.40621}, {0.39184, 0.71494, 6.40621}}, 0},
	{"TogParkBrk", G_TogParkBrk, {0.43946, 0.76728, 6.42840}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.42755, 0.78229, 6.42680}, {0.45136, 0.78229, 6.42680}, {0.42755, 0.75478, 6.41839}, {0.45136, 0.75478, 6.41839}}, 0},
};
const int NCONTROL = 69;
const double MAIN_RETRO = 0.02678;     // the main levers' way down from 0 to full retro [m]
const double STEP_WheelVS = 0.092400;     // one tooth of the wheel [rad]
const double STEP_WheelTrim = 0.062832;     // one tooth of the wheel [rad]

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"ClockMet", G_Displays, 0, 690, 228, 754},
	{"ClockElapsed", G_Displays, 230, 690, 434, 754},
	{"WinRetro", G_Displays, 285, 880, 449, 924},
	{"ReadVS", G_Displays, 436, 690, 664, 750},
	{"ReadAlt", G_Displays, 666, 690, 894, 750},
	{"LabelMfdLL1", G_Displays, 896, 690, 989, 750},
	{"LabelMfdLL2", G_Displays, 0, 756, 93, 816},
	{"LabelMfdLL3", G_Displays, 95, 756, 188, 816},
	{"LabelMfdLL4", G_Displays, 190, 756, 283, 816},
	{"LabelMfdLL5", G_Displays, 285, 756, 378, 816},
	{"LabelMfdLL6", G_Displays, 380, 756, 473, 816},
	{"LabelMfdLR1", G_Displays, 475, 756, 568, 816},
	{"LabelMfdLR2", G_Displays, 570, 756, 663, 816},
	{"LabelMfdLR3", G_Displays, 665, 756, 758, 816},
	{"LabelMfdLR4", G_Displays, 760, 756, 853, 816},
	{"LabelMfdLR5", G_Displays, 855, 756, 948, 816},
	{"LabelMfdLR6", G_Displays, 0, 818, 93, 878},
	{"LabelMfdRL1", G_Displays, 95, 818, 188, 878},
	{"LabelMfdRL2", G_Displays, 190, 818, 283, 878},
	{"LabelMfdRL3", G_Displays, 285, 818, 378, 878},
	{"LabelMfdRL4", G_Displays, 380, 818, 473, 878},
	{"LabelMfdRL5", G_Displays, 475, 818, 568, 878},
	{"LabelMfdRL6", G_Displays, 570, 818, 663, 878},
	{"LabelMfdRR1", G_Displays, 665, 818, 758, 878},
	{"LabelMfdRR2", G_Displays, 760, 818, 853, 878},
	{"LabelMfdRR3", G_Displays, 855, 818, 948, 878},
	{"LabelMfdRR4", G_Displays, 0, 880, 93, 940},
	{"LabelMfdRR5", G_Displays, 95, 880, 188, 940},
	{"LabelMfdRR6", G_Displays, 190, 880, 283, 940},
	{"Attitude", G_Displays, 0, 0, 590, 418},
	{"TapeAoa", G_Displays, 610, 420, 788, 654},
	{"TapeVs", G_Displays, 790, 420, 968, 654},
	{"Compass", G_Displays, 318, 420, 608, 662},
	{"Engines", G_Displays, 0, 420, 316, 688},
	{"Surfaces", G_Displays, 592, 0, 724, 284},
	{"WinParkBrk", G_Displays, 451, 880, 615, 924},
};
const int NDISPLAY = 36;

// the lit parts: shown only while lit
struct LitGroup { const char *name; UINT group; };
const LitGroup LIT[] = {
	{"LampMasterWarning", G_LampMasterWarning},
	{"LampMasterCaution", G_LampMasterCaution},
	{"LitKeyHudOff", G_LitKeyHudOff},
	{"LitKeyHudOrbit", G_LitKeyHudOrbit},
	{"LitKeyHudSurf", G_LitKeyHudSurf},
	{"LitKeyHudDock", G_LitKeyHudDock},
	{"LitKeyHudColour", G_LitKeyHudColour},
	{"LitKeyLanding", G_LitKeyLanding},
	{"LitKeyNav", G_LitKeyNav},
	{"LitKeyStrobe", G_LitKeyStrobe},
	{"LitKeyCabin", G_LitKeyCabin},
	{"LitKeyStartStop", G_LitKeyStartStop},
	{"LitKeyReset", G_LitKeyReset},
	{"LitKeyCallouts", G_LitKeyCallouts},
	{"LitKeyLevel", G_LitKeyLevel},
	{"LitKeyHoldVS", G_LitKeyHoldVS},
	{"LitKeyHoldAlt", G_LitKeyHoldAlt},
	{"LitKeyKillR", G_LitKeyKillR},
	{"LitKeyHrlvl", G_LitKeyHrlvl},
	{"LitKeyProG", G_LitKeyProG},
	{"LitKeyRetG", G_LitKeyRetG},
	{"LitKeyNmlP", G_LitKeyNmlP},
	{"LitKeyNmlM", G_LitKeyNmlM},
	{"LitKeyExtViewer", G_LitKeyExtViewer},
	{"LampGearNose", G_LampGearNose},
	{"LampGearLeft", G_LampGearLeft},
	{"LampGearRight", G_LampGearRight},
};
const int NLIT = 27;

} // namespace dgvpanel

#endif // !__DGVPANEL_H
