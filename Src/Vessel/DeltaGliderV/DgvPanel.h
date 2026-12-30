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

const UINT NGRP = 123;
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
const UINT G_KeyDockLight = 17;
const UINT G_KeyFlood = 18;
const UINT G_KeyArea = 19;
const UINT G_KeyCabin = 20;
const UINT G_KnobHudBrt = 21;
const UINT G_KnobPanel = 22;
const UINT G_KeyStartStop = 23;
const UINT G_KeyReset = 24;
const UINT G_LeverMainL = 25;
const UINT G_LeverMainR = 26;
const UINT G_LeverHover = 27;
const UINT G_TogRetro = 28;
const UINT G_KeyVector = 29;
const UINT G_KeyGimbal = 30;
const UINT G_KeyLevel = 31;
const UINT G_KeyHoldVS = 32;
const UINT G_KeyHoldAlt = 33;
const UINT G_WheelVS = 34;
const UINT G_MfdLL1 = 35;
const UINT G_MfdLL2 = 36;
const UINT G_MfdLL3 = 37;
const UINT G_MfdLL4 = 38;
const UINT G_MfdLL5 = 39;
const UINT G_MfdLL6 = 40;
const UINT G_MfdLR1 = 41;
const UINT G_MfdLR2 = 42;
const UINT G_MfdLR3 = 43;
const UINT G_MfdLR4 = 44;
const UINT G_MfdLR5 = 45;
const UINT G_MfdLR6 = 46;
const UINT G_MfdLPwr = 47;
const UINT G_MfdLSel = 48;
const UINT G_MfdLMnu = 49;
const UINT G_MfdRL1 = 50;
const UINT G_MfdRL2 = 51;
const UINT G_MfdRL3 = 52;
const UINT G_MfdRL4 = 53;
const UINT G_MfdRL5 = 54;
const UINT G_MfdRL6 = 55;
const UINT G_MfdRR1 = 56;
const UINT G_MfdRR2 = 57;
const UINT G_MfdRR3 = 58;
const UINT G_MfdRR4 = 59;
const UINT G_MfdRR5 = 60;
const UINT G_MfdRR6 = 61;
const UINT G_MfdRPwr = 62;
const UINT G_MfdRSel = 63;
const UINT G_MfdRMnu = 64;
const UINT G_KeyKillR = 65;
const UINT G_KeyHoldAtt = 66;
const UINT G_KeyHrlvl = 67;
const UINT G_KeyProG = 68;
const UINT G_KeyRetG = 69;
const UINT G_KeyNmlP = 70;
const UINT G_KeyNmlM = 71;
const UINT G_RotRcsMode = 72;
const UINT G_RotAfCtrl = 73;
const UINT G_KeyExtViewer = 74;
const UINT G_KeyApproach = 75;
const UINT G_LeverGear = 76;
const UINT G_LeverAirbrake = 77;
const UINT G_WheelTrim = 78;
const UINT G_LeverBrakeL = 79;
const UINT G_LeverBrakeR = 80;
const UINT G_TogParkBrk = 81;
const UINT G_LampMasterWarning = 82;
const UINT G_LampMasterCaution = 83;
const UINT G_LitKeyHudOff = 84;
const UINT G_LitKeyHudOrbit = 85;
const UINT G_LitKeyHudSurf = 86;
const UINT G_LitKeyHudDock = 87;
const UINT G_LitKeyHudColour = 88;
const UINT G_LitKeyLanding = 89;
const UINT G_LitKeyNav = 90;
const UINT G_LitKeyStrobe = 91;
const UINT G_LitKeyDockLight = 92;
const UINT G_LitKeyFlood = 93;
const UINT G_LitKeyArea = 94;
const UINT G_LitKeyCabin = 95;
const UINT G_LitKeyStartStop = 96;
const UINT G_LitKeyReset = 97;
const UINT G_LitKeyVector = 98;
const UINT G_LitKeyGimbal = 99;
const UINT G_LitKeyLevel = 100;
const UINT G_LitKeyHoldVS = 101;
const UINT G_LitKeyHoldAlt = 102;
const UINT G_LitKeyKillR = 103;
const UINT G_LitKeyHoldAtt = 104;
const UINT G_LitKeyHrlvl = 105;
const UINT G_LitKeyProG = 106;
const UINT G_LitKeyRetG = 107;
const UINT G_LitKeyNmlP = 108;
const UINT G_LitKeyNmlM = 109;
const UINT G_LitKeyExtViewer = 110;
const UINT G_LitKeyApproach = 111;
const UINT G_LampGearNose = 112;
const UINT G_LampGearLeft = 113;
const UINT G_LampGearRight = 114;
const UINT G_MfdLDisplay = 115;
const UINT G_MfdRDisplay = 116;
const UINT G_Displays = 117;
const UINT G_Wear = 118;
const UINT G_Ink = 119;
const UINT G_Glass = 120;
const UINT G_Hud = 121;
const UINT G_Frost = 122;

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
	{"KeyHudOff", G_KeyHudOff, {-0.34422, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.35861, 0.99433, 6.49665}, {-0.32984, 0.99433, 6.49665}, {-0.35861, 0.97441, 6.49056}, {-0.32984, 0.97441, 6.49056}}, 0},
	{"KeyHudOrbit", G_KeyHudOrbit, {-0.31099, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.32538, 0.99433, 6.49665}, {-0.29661, 0.99433, 6.49665}, {-0.32538, 0.97441, 6.49056}, {-0.29661, 0.97441, 6.49056}}, 0},
	{"KeyHudSurf", G_KeyHudSurf, {-0.27776, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.29214, 0.99433, 6.49665}, {-0.26338, 0.99433, 6.49665}, {-0.29214, 0.97441, 6.49056}, {-0.26338, 0.97441, 6.49056}}, 0},
	{"KeyHudDock", G_KeyHudDock, {-0.24453, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.25891, 0.99433, 6.49665}, {-0.23014, 0.99433, 6.49665}, {-0.25891, 0.97441, 6.49056}, {-0.23014, 0.97441, 6.49056}}, 0},
	{"KeyHudColour", G_KeyHudColour, {-0.21130, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.22568, 0.99433, 6.49665}, {-0.19691, 0.99433, 6.49665}, {-0.22568, 0.97441, 6.49056}, {-0.19691, 0.97441, 6.49056}}, 0},
	{"KeyLanding", G_KeyLanding, {-0.13392, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.14880, 0.99433, 6.49665}, {-0.11904, 0.99433, 6.49665}, {-0.14880, 0.97441, 6.49056}, {-0.11904, 0.97441, 6.49056}}, 0},
	{"KeyNav", G_KeyNav, {-0.09970, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.11458, 0.99433, 6.49665}, {-0.08482, 0.99433, 6.49665}, {-0.11458, 0.97441, 6.49056}, {-0.08482, 0.97441, 6.49056}}, 0},
	{"KeyStrobe", G_KeyStrobe, {-0.06547, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.08035, 0.99433, 6.49665}, {-0.05059, 0.99433, 6.49665}, {-0.08035, 0.97441, 6.49056}, {-0.05059, 0.97441, 6.49056}}, 0},
	{"KeyDockLight", G_KeyDockLight, {-0.03125, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.04613, 0.99433, 6.49665}, {-0.01637, 0.99433, 6.49665}, {-0.04613, 0.97441, 6.49056}, {-0.01637, 0.97441, 6.49056}}, 0},
	{"KeyFlood", G_KeyFlood, {0.00298, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.01190, 0.99433, 6.49665}, {0.01786, 0.99433, 6.49665}, {-0.01190, 0.97441, 6.49056}, {0.01786, 0.97441, 6.49056}}, 0},
	{"KeyArea", G_KeyArea, {0.03720, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.02232, 0.99433, 6.49665}, {0.05208, 0.99433, 6.49665}, {0.02232, 0.97441, 6.49056}, {0.05208, 0.97441, 6.49056}}, 0},
	{"KeyCabin", G_KeyCabin, {0.07142, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.05654, 0.99433, 6.49665}, {0.08630, 0.99433, 6.49665}, {0.05654, 0.97441, 6.49056}, {0.08630, 0.97441, 6.49056}}, 0},
	{"KnobHudBrt", G_KnobHudBrt, {-0.17360, 0.98533, 6.49725}, {0.00000, 0.29237, -0.95630}, 4.71239, {{-0.18302, 0.99622, 6.49388}, {-0.16418, 0.99622, 6.49388}, {-0.18302, 0.97819, 6.48837}, {-0.16418, 0.97819, 6.48837}}, 0},
	{"KnobPanel", G_KnobPanel, {0.11110, 0.98533, 6.49725}, {0.00000, 0.29237, -0.95630}, 4.71239, {{0.10168, 0.99622, 6.49388}, {0.12053, 0.99622, 6.49388}, {0.10168, 0.97819, 6.48837}, {0.12053, 0.97819, 6.48837}}, 0},
	{"KeyStartStop", G_KeyStartStop, {0.37398, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.35563, 0.99433, 6.49665}, {0.39234, 0.99433, 6.49665}, {0.35563, 0.97441, 6.49056}, {0.39234, 0.97441, 6.49056}}, 0},
	{"KeyReset", G_KeyReset, {0.42259, 0.98437, 6.49361}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.40424, 0.99433, 6.49665}, {0.44094, 0.99433, 6.49665}, {0.40424, 0.97441, 6.49056}, {0.44094, 0.97441, 6.49056}}, 0},
	{"LeverMainL", G_LeverMainL, {-0.44841, 0.86838, 6.45396}, {0.00000, 0.95630, 0.29237}, 0.08333, {{-0.45458, 0.95874, 6.48075}, {-0.44223, 0.95874, 6.48075}, {-0.45458, 0.83257, 6.44218}, {-0.44223, 0.83257, 6.44218}}, 0},
	{"LeverMainR", G_LeverMainR, {-0.43546, 0.86838, 6.45396}, {0.00000, 0.95630, 0.29237}, 0.08333, {{-0.44164, 0.95874, 6.48075}, {-0.42929, 0.95874, 6.48075}, {-0.44164, 0.83257, 6.44218}, {-0.42929, 0.83257, 6.44218}}, 0},
	{"LeverHover", G_LeverHover, {-0.39184, 0.84277, 6.44613}, {0.00000, 0.95630, 0.29237}, 0.11011, {{-0.40275, 0.95874, 6.48075}, {-0.38093, 0.95874, 6.48075}, {-0.40275, 0.83257, 6.44218}, {-0.38093, 0.83257, 6.44218}}, 0},
	{"TogRetro", G_TogRetro, {-0.33430, 0.92475, 6.47655}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.34621, 0.93977, 6.47495}, {-0.32240, 0.93977, 6.47495}, {-0.34621, 0.91226, 6.46654}, {-0.32240, 0.91226, 6.46654}}, 0},
	{"KeyVector", G_KeyVector, {-0.33430, 0.86627, 6.45750}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.35563, 0.87717, 6.46083}, {-0.31298, 0.87717, 6.46083}, {-0.35563, 0.85536, 6.45416}, {-0.31298, 0.85536, 6.45416}}, 0},
	{"KeyGimbal", G_KeyGimbal, {-0.33430, 0.84065, 6.44967}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.35563, 0.85156, 6.45300}, {-0.31298, 0.85156, 6.45300}, {-0.35563, 0.82974, 6.44633}, {-0.31298, 0.82974, 6.44633}}, 0},
	{"KeyLevel", G_KeyLevel, {-0.44342, 0.79559, 6.43589}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.46674, 0.80697, 6.43937}, {-0.42011, 0.80697, 6.43937}, {-0.46674, 0.78421, 6.43241}, {-0.42011, 0.78421, 6.43241}}, 0},
	{"KeyHoldVS", G_KeyHoldVS, {-0.38886, 0.79559, 6.43589}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.41218, 0.80697, 6.43937}, {-0.36555, 0.80697, 6.43937}, {-0.41218, 0.78421, 6.43241}, {-0.36555, 0.78421, 6.43241}}, 0},
	{"KeyHoldAlt", G_KeyHoldAlt, {-0.33430, 0.79559, 6.43589}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.35762, 0.80697, 6.43937}, {-0.31099, 0.80697, 6.43937}, {-0.35762, 0.78421, 6.43241}, {-0.31099, 0.78421, 6.43241}}, 0},
	{"WheelVS", G_WheelVS, {-0.34323, 0.74768, 6.45178}, {0.00000, 0.95630, 0.29237}, 6.28319, {{-0.37002, 0.76334, 6.42603}, {-0.31645, 0.76334, 6.42603}, {-0.37002, 0.74911, 6.42168}, {-0.31645, 0.74911, 6.42168}}, 0},
	{"MfdLL1", G_MfdLL1, {-0.29066, 0.92508, 6.47548}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.93125, 6.47736}, {-0.28272, 0.93125, 6.47736}, {-0.29859, 0.91892, 6.47359}, {-0.28272, 0.91892, 6.47359}}, 0},
	{"MfdLL2", G_MfdLL2, {-0.29066, 0.90193, 6.46840}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.90810, 6.47029}, {-0.28272, 0.90810, 6.47029}, {-0.29859, 0.89577, 6.46652}, {-0.28272, 0.89577, 6.46652}}, 0},
	{"MfdLL3", G_MfdLL3, {-0.29066, 0.87879, 6.46133}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.88495, 6.46321}, {-0.28272, 0.88495, 6.46321}, {-0.29859, 0.87262, 6.45944}, {-0.28272, 0.87262, 6.45944}}, 0},
	{"MfdLL4", G_MfdLL4, {-0.29066, 0.85564, 6.45425}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.86181, 6.45613}, {-0.28272, 0.86181, 6.45613}, {-0.29859, 0.84947, 6.45236}, {-0.28272, 0.84947, 6.45236}}, 0},
	{"MfdLL5", G_MfdLL5, {-0.29066, 0.83249, 6.44717}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.83866, 6.44906}, {-0.28272, 0.83866, 6.44906}, {-0.29859, 0.82633, 6.44529}, {-0.28272, 0.82633, 6.44529}}, 0},
	{"MfdLL6", G_MfdLL6, {-0.29066, 0.80935, 6.44009}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.29859, 0.81551, 6.44198}, {-0.28272, 0.81551, 6.44198}, {-0.29859, 0.80318, 6.43821}, {-0.28272, 0.80318, 6.43821}}, 0},
	{"MfdLR1", G_MfdLR1, {-0.09821, 0.92508, 6.47548}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.93125, 6.47736}, {-0.09027, 0.93125, 6.47736}, {-0.10614, 0.91892, 6.47359}, {-0.09027, 0.91892, 6.47359}}, 0},
	{"MfdLR2", G_MfdLR2, {-0.09821, 0.90193, 6.46840}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.90810, 6.47029}, {-0.09027, 0.90810, 6.47029}, {-0.10614, 0.89577, 6.46652}, {-0.09027, 0.89577, 6.46652}}, 0},
	{"MfdLR3", G_MfdLR3, {-0.09821, 0.87879, 6.46133}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.88495, 6.46321}, {-0.09027, 0.88495, 6.46321}, {-0.10614, 0.87262, 6.45944}, {-0.09027, 0.87262, 6.45944}}, 0},
	{"MfdLR4", G_MfdLR4, {-0.09821, 0.85564, 6.45425}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.86181, 6.45613}, {-0.09027, 0.86181, 6.45613}, {-0.10614, 0.84947, 6.45236}, {-0.09027, 0.84947, 6.45236}}, 0},
	{"MfdLR5", G_MfdLR5, {-0.09821, 0.83249, 6.44717}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.83866, 6.44906}, {-0.09027, 0.83866, 6.44906}, {-0.10614, 0.82633, 6.44529}, {-0.09027, 0.82633, 6.44529}}, 0},
	{"MfdLR6", G_MfdLR6, {-0.09821, 0.80935, 6.44009}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.10614, 0.81551, 6.44198}, {-0.09027, 0.81551, 6.44198}, {-0.10614, 0.80318, 6.43821}, {-0.09027, 0.80318, 6.43821}}, 0},
	{"MfdLPwr", G_MfdLPwr, {-0.26387, 0.77662, 6.43009}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.27330, 0.78231, 6.43183}, {-0.25445, 0.78231, 6.43183}, {-0.27330, 0.77093, 6.42835}, {-0.25445, 0.77093, 6.42835}}, 0},
	{"MfdLSel", G_MfdLSel, {-0.14483, 0.77662, 6.43009}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.15426, 0.78231, 6.43183}, {-0.13541, 0.78231, 6.43183}, {-0.15426, 0.77093, 6.42835}, {-0.13541, 0.77093, 6.42835}}, 0},
	{"MfdLMnu", G_MfdLMnu, {-0.12400, 0.77662, 6.43009}, {0.00000, -0.29237, 0.95630}, 0.00096, {{-0.13342, 0.78231, 6.43183}, {-0.11458, 0.78231, 6.43183}, {-0.13342, 0.77093, 6.42835}, {-0.11458, 0.77093, 6.42835}}, 0},
	{"MfdRL1", G_MfdRL1, {0.09920, 0.92508, 6.47548}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.93125, 6.47736}, {0.10714, 0.93125, 6.47736}, {0.09126, 0.91892, 6.47359}, {0.10714, 0.91892, 6.47359}}, 0},
	{"MfdRL2", G_MfdRL2, {0.09920, 0.90193, 6.46840}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.90810, 6.47029}, {0.10714, 0.90810, 6.47029}, {0.09126, 0.89577, 6.46652}, {0.10714, 0.89577, 6.46652}}, 0},
	{"MfdRL3", G_MfdRL3, {0.09920, 0.87879, 6.46133}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.88495, 6.46321}, {0.10714, 0.88495, 6.46321}, {0.09126, 0.87262, 6.45944}, {0.10714, 0.87262, 6.45944}}, 0},
	{"MfdRL4", G_MfdRL4, {0.09920, 0.85564, 6.45425}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.86181, 6.45613}, {0.10714, 0.86181, 6.45613}, {0.09126, 0.84947, 6.45236}, {0.10714, 0.84947, 6.45236}}, 0},
	{"MfdRL5", G_MfdRL5, {0.09920, 0.83249, 6.44717}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.83866, 6.44906}, {0.10714, 0.83866, 6.44906}, {0.09126, 0.82633, 6.44529}, {0.10714, 0.82633, 6.44529}}, 0},
	{"MfdRL6", G_MfdRL6, {0.09920, 0.80935, 6.44009}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.09126, 0.81551, 6.44198}, {0.10714, 0.81551, 6.44198}, {0.09126, 0.80318, 6.43821}, {0.10714, 0.80318, 6.43821}}, 0},
	{"MfdRR1", G_MfdRR1, {0.29165, 0.92508, 6.47548}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.93125, 6.47736}, {0.29958, 0.93125, 6.47736}, {0.28371, 0.91892, 6.47359}, {0.29958, 0.91892, 6.47359}}, 0},
	{"MfdRR2", G_MfdRR2, {0.29165, 0.90193, 6.46840}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.90810, 6.47029}, {0.29958, 0.90810, 6.47029}, {0.28371, 0.89577, 6.46652}, {0.29958, 0.89577, 6.46652}}, 0},
	{"MfdRR3", G_MfdRR3, {0.29165, 0.87879, 6.46133}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.88495, 6.46321}, {0.29958, 0.88495, 6.46321}, {0.28371, 0.87262, 6.45944}, {0.29958, 0.87262, 6.45944}}, 0},
	{"MfdRR4", G_MfdRR4, {0.29165, 0.85564, 6.45425}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.86181, 6.45613}, {0.29958, 0.86181, 6.45613}, {0.28371, 0.84947, 6.45236}, {0.29958, 0.84947, 6.45236}}, 0},
	{"MfdRR5", G_MfdRR5, {0.29165, 0.83249, 6.44717}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.83866, 6.44906}, {0.29958, 0.83866, 6.44906}, {0.28371, 0.82633, 6.44529}, {0.29958, 0.82633, 6.44529}}, 0},
	{"MfdRR6", G_MfdRR6, {0.29165, 0.80935, 6.44009}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.28371, 0.81551, 6.44198}, {0.29958, 0.81551, 6.44198}, {0.28371, 0.80318, 6.43821}, {0.29958, 0.80318, 6.43821}}, 0},
	{"MfdRPwr", G_MfdRPwr, {0.12598, 0.77662, 6.43009}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.11656, 0.78231, 6.43183}, {0.13541, 0.78231, 6.43183}, {0.11656, 0.77093, 6.42835}, {0.13541, 0.77093, 6.42835}}, 0},
	{"MfdRSel", G_MfdRSel, {0.24502, 0.77662, 6.43009}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.23560, 0.78231, 6.43183}, {0.25445, 0.78231, 6.43183}, {0.23560, 0.77093, 6.42835}, {0.25445, 0.77093, 6.42835}}, 0},
	{"MfdRMnu", G_MfdRMnu, {0.26586, 0.77662, 6.43009}, {0.00000, -0.29237, 0.95630}, 0.00096, {{0.25643, 0.78231, 6.43183}, {0.27528, 0.78231, 6.43183}, {0.25643, 0.77093, 6.42835}, {0.27528, 0.77093, 6.42835}}, 0},
	{"KeyKillR", G_KeyKillR, {-0.28297, 0.73013, 6.41588}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.29586, 0.74152, 6.41936}, {-0.27007, 0.74152, 6.41936}, {-0.29586, 0.71875, 6.41240}, {-0.27007, 0.71875, 6.41240}}, 0},
	{"KeyHoldAtt", G_KeyHoldAtt, {-0.25346, 0.73013, 6.41588}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.26635, 0.74152, 6.41936}, {-0.24056, 0.74152, 6.41936}, {-0.26635, 0.71875, 6.41240}, {-0.24056, 0.71875, 6.41240}}, 0},
	{"KeyHrlvl", G_KeyHrlvl, {-0.22394, 0.73013, 6.41588}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.23684, 0.74152, 6.41936}, {-0.21105, 0.74152, 6.41936}, {-0.23684, 0.71875, 6.41240}, {-0.21105, 0.71875, 6.41240}}, 0},
	{"KeyProG", G_KeyProG, {-0.19443, 0.73013, 6.41588}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.20733, 0.74152, 6.41936}, {-0.18154, 0.74152, 6.41936}, {-0.20733, 0.71875, 6.41240}, {-0.18154, 0.71875, 6.41240}}, 0},
	{"KeyRetG", G_KeyRetG, {-0.16492, 0.73013, 6.41588}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.17782, 0.74152, 6.41936}, {-0.15202, 0.74152, 6.41936}, {-0.17782, 0.71875, 6.41240}, {-0.15202, 0.71875, 6.41240}}, 0},
	{"KeyNmlP", G_KeyNmlP, {-0.13541, 0.73013, 6.41588}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.14830, 0.74152, 6.41936}, {-0.12251, 0.74152, 6.41936}, {-0.14830, 0.71875, 6.41240}, {-0.12251, 0.71875, 6.41240}}, 0},
	{"KeyNmlM", G_KeyNmlM, {-0.10590, 0.73013, 6.41588}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.11879, 0.74152, 6.41936}, {-0.09300, 0.74152, 6.41936}, {-0.11879, 0.71875, 6.41240}, {-0.09300, 0.71875, 6.41240}}, 0},
	{"RotRcsMode", G_RotRcsMode, {0.12202, 0.72113, 6.41647}, {0.00000, 0.29237, -0.95630}, 1.39626, {{0.10813, 0.73723, 6.41303}, {0.13590, 0.73723, 6.41303}, {0.10813, 0.71019, 6.40476}, {0.13590, 0.71019, 6.40476}}, 3},
	{"RotAfCtrl", G_RotAfCtrl, {0.18699, 0.72113, 6.41647}, {0.00000, 0.29237, -0.95630}, 1.04720, {{0.17310, 0.73723, 6.41303}, {0.20088, 0.73723, 6.41303}, {0.17310, 0.71019, 6.40476}, {0.20088, 0.71019, 6.40476}}, 2},
	{"KeyExtViewer", G_KeyExtViewer, {0.23461, 0.74863, 6.42153}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.21774, 0.75954, 6.42487}, {0.25147, 0.75954, 6.42487}, {0.21774, 0.73772, 6.41820}, {0.25147, 0.73772, 6.41820}}, 0},
	{"KeyApproach", G_KeyApproach, {0.23461, 0.71922, 6.41254}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.21774, 0.73013, 6.41588}, {0.25147, 0.73013, 6.41588}, {0.21774, 0.70832, 6.40921}, {0.25147, 0.70832, 6.40921}}, 0},
	{"LeverGear", G_LeverGear, {0.33331, 0.84656, 6.44729}, {0.00000, 0.95630, 0.29237}, 0.07738, {{0.32488, 0.93218, 6.47263}, {0.34174, 0.93218, 6.47263}, {0.32488, 0.83541, 6.44305}, {0.34174, 0.83541, 6.44305}}, 0},
	{"LeverAirbrake", G_LeverAirbrake, {0.39829, 0.93574, 6.47455}, {0.00000, -0.95630, -0.29237}, 0.05853, {{0.38886, 0.94641, 6.47698}, {0.40771, 0.94641, 6.47698}, {0.38886, 0.87051, 6.45378}, {0.40771, 0.87051, 6.45378}}, 0},
	{"WheelTrim", G_WheelTrim, {0.45334, 0.89337, 6.51472}, {1.00000, 0.00000, 0.00000}, 6.28319, {{0.44640, 0.94405, 6.48128}, {0.46029, 0.94405, 6.48128}, {0.44640, 0.87006, 6.45866}, {0.46029, 0.87006, 6.45866}}, 0},
	{"LeverBrakeL", G_LeverBrakeL, {0.35018, 0.79344, 6.43105}, {0.00000, -0.95630, -0.29237}, 0.05754, {{0.33827, 0.81739, 6.43753}, {0.36208, 0.81739, 6.43753}, {0.33827, 0.71494, 6.40621}, {0.36208, 0.71494, 6.40621}}, 0},
	{"LeverBrakeR", G_LeverBrakeR, {0.37994, 0.79344, 6.43105}, {0.00000, -0.95630, -0.29237}, 0.05754, {{0.36803, 0.81739, 6.43753}, {0.39184, 0.81739, 6.43753}, {0.36803, 0.71494, 6.40621}, {0.39184, 0.71494, 6.40621}}, 0},
	{"TogParkBrk", G_TogParkBrk, {0.43946, 0.76728, 6.42840}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.42755, 0.78229, 6.42680}, {0.45136, 0.78229, 6.42680}, {0.42755, 0.75478, 6.41839}, {0.45136, 0.75478, 6.41839}}, 0},
};
const int NCONTROL = 75;
const double MAIN_RETRO = 0.02678;     // the main levers' way down from 0 to full retro [m]
const double STEP_WheelVS = 0.092400;     // one tooth of the wheel [rad]
const double STEP_WheelTrim = 0.062832;     // one tooth of the wheel [rad]

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"ClockMet", G_Displays, 790, 420, 1018, 484},
	{"ClockElapsed", G_Displays, 0, 664, 204, 728},
	{"WinRetro", G_Displays, 95, 854, 259, 898},
	{"ReadVS", G_Displays, 206, 664, 434, 724},
	{"ReadAlt", G_Displays, 436, 664, 664, 724},
	{"LabelMfdLL1", G_Displays, 666, 664, 759, 724},
	{"LabelMfdLL2", G_Displays, 761, 664, 854, 724},
	{"LabelMfdLL3", G_Displays, 856, 664, 949, 724},
	{"LabelMfdLL4", G_Displays, 0, 730, 93, 790},
	{"LabelMfdLL5", G_Displays, 95, 730, 188, 790},
	{"LabelMfdLL6", G_Displays, 190, 730, 283, 790},
	{"LabelMfdLR1", G_Displays, 285, 730, 378, 790},
	{"LabelMfdLR2", G_Displays, 380, 730, 473, 790},
	{"LabelMfdLR3", G_Displays, 475, 730, 568, 790},
	{"LabelMfdLR4", G_Displays, 570, 730, 663, 790},
	{"LabelMfdLR5", G_Displays, 665, 730, 758, 790},
	{"LabelMfdLR6", G_Displays, 760, 730, 853, 790},
	{"LabelMfdRL1", G_Displays, 855, 730, 948, 790},
	{"LabelMfdRL2", G_Displays, 0, 792, 93, 852},
	{"LabelMfdRL3", G_Displays, 95, 792, 188, 852},
	{"LabelMfdRL4", G_Displays, 190, 792, 283, 852},
	{"LabelMfdRL5", G_Displays, 285, 792, 378, 852},
	{"LabelMfdRL6", G_Displays, 380, 792, 473, 852},
	{"LabelMfdRR1", G_Displays, 475, 792, 568, 852},
	{"LabelMfdRR2", G_Displays, 570, 792, 663, 852},
	{"LabelMfdRR3", G_Displays, 665, 792, 758, 852},
	{"LabelMfdRR4", G_Displays, 760, 792, 853, 852},
	{"LabelMfdRR5", G_Displays, 855, 792, 948, 852},
	{"LabelMfdRR6", G_Displays, 0, 854, 93, 914},
	{"WarnRx1", G_Displays, 427, 854, 615, 894},
	{"WarnRx2", G_Displays, 617, 854, 805, 894},
	{"WarnElec", G_Displays, 807, 854, 995, 894},
	{"WarnHyd", G_Displays, 0, 916, 188, 956},
	{"WarnCabin", G_Displays, 190, 916, 378, 956},
	{"WarnDoors", G_Displays, 380, 916, 568, 956},
	{"WarnIce", G_Displays, 570, 916, 758, 956},
	{"WarnProp", G_Displays, 760, 916, 948, 956},
	{"Attitude", G_Displays, 0, 0, 590, 418},
	{"TapeAoa", G_Displays, 292, 420, 470, 654},
	{"TapeVs", G_Displays, 472, 420, 650, 654},
	{"Compass", G_Displays, 0, 420, 290, 662},
	{"Engines", G_Displays, 592, 0, 908, 268},
	{"Surfaces", G_Displays, 652, 420, 788, 640},
	{"WinParkBrk", G_Displays, 261, 854, 425, 898},
};
const int NDISPLAY = 44;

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
	{"LitKeyDockLight", G_LitKeyDockLight},
	{"LitKeyFlood", G_LitKeyFlood},
	{"LitKeyArea", G_LitKeyArea},
	{"LitKeyCabin", G_LitKeyCabin},
	{"LitKeyStartStop", G_LitKeyStartStop},
	{"LitKeyReset", G_LitKeyReset},
	{"LitKeyVector", G_LitKeyVector},
	{"LitKeyGimbal", G_LitKeyGimbal},
	{"LitKeyLevel", G_LitKeyLevel},
	{"LitKeyHoldVS", G_LitKeyHoldVS},
	{"LitKeyHoldAlt", G_LitKeyHoldAlt},
	{"LitKeyKillR", G_LitKeyKillR},
	{"LitKeyHoldAtt", G_LitKeyHoldAtt},
	{"LitKeyHrlvl", G_LitKeyHrlvl},
	{"LitKeyProG", G_LitKeyProG},
	{"LitKeyRetG", G_LitKeyRetG},
	{"LitKeyNmlP", G_LitKeyNmlP},
	{"LitKeyNmlM", G_LitKeyNmlM},
	{"LitKeyExtViewer", G_LitKeyExtViewer},
	{"LitKeyApproach", G_LitKeyApproach},
	{"LampGearNose", G_LampGearNose},
	{"LampGearLeft", G_LampGearLeft},
	{"LampGearRight", G_LampGearRight},
};
const int NLIT = 33;

} // namespace dgvpanel

#endif // !__DGVPANEL_H
