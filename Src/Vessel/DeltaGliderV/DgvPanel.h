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

const UINT NGRP = 109;
const UINT G_Parts = 0;
const UINT G_Face_strip = 1;
const UINT G_Face_plate = 2;
const UINT G_Surround = 3;
const UINT G_SurroundFrame = 4;
const UINT G_BtnMasterWarning = 5;
const UINT G_BtnMasterCaution = 6;
const UINT G_KeyHudOff = 7;
const UINT G_KeyHudOrbit = 8;
const UINT G_KeyHudSurf = 9;
const UINT G_KeyHudDock = 10;
const UINT G_KeyHudColour = 11;
const UINT G_KeyLanding = 12;
const UINT G_KeyNav = 13;
const UINT G_KeyStrobe = 14;
const UINT G_KeyCabin = 15;
const UINT G_KnobHudBrt = 16;
const UINT G_KnobPanel = 17;
const UINT G_KeyStartStop = 18;
const UINT G_KeyReset = 19;
const UINT G_KeyCallouts = 20;
const UINT G_LeverMainL = 21;
const UINT G_LeverMainR = 22;
const UINT G_LeverHover = 23;
const UINT G_TogRetro = 24;
const UINT G_KeyLevel = 25;
const UINT G_KeyHoldVS = 26;
const UINT G_KeyHoldAlt = 27;
const UINT G_WheelVS = 28;
const UINT G_MfdLL1 = 29;
const UINT G_MfdLL2 = 30;
const UINT G_MfdLL3 = 31;
const UINT G_MfdLL4 = 32;
const UINT G_MfdLL5 = 33;
const UINT G_MfdLL6 = 34;
const UINT G_MfdLR1 = 35;
const UINT G_MfdLR2 = 36;
const UINT G_MfdLR3 = 37;
const UINT G_MfdLR4 = 38;
const UINT G_MfdLR5 = 39;
const UINT G_MfdLR6 = 40;
const UINT G_MfdLPwr = 41;
const UINT G_MfdLSel = 42;
const UINT G_MfdLMnu = 43;
const UINT G_MfdRL1 = 44;
const UINT G_MfdRL2 = 45;
const UINT G_MfdRL3 = 46;
const UINT G_MfdRL4 = 47;
const UINT G_MfdRL5 = 48;
const UINT G_MfdRL6 = 49;
const UINT G_MfdRR1 = 50;
const UINT G_MfdRR2 = 51;
const UINT G_MfdRR3 = 52;
const UINT G_MfdRR4 = 53;
const UINT G_MfdRR5 = 54;
const UINT G_MfdRR6 = 55;
const UINT G_MfdRPwr = 56;
const UINT G_MfdRSel = 57;
const UINT G_MfdRMnu = 58;
const UINT G_KeyKillR = 59;
const UINT G_KeyHrlvl = 60;
const UINT G_KeyProG = 61;
const UINT G_KeyRetG = 62;
const UINT G_KeyNmlP = 63;
const UINT G_KeyNmlM = 64;
const UINT G_RotRcsMode = 65;
const UINT G_RotAfCtrl = 66;
const UINT G_KeyExtViewer = 67;
const UINT G_LeverGear = 68;
const UINT G_LeverAirbrake = 69;
const UINT G_WheelTrim = 70;
const UINT G_LeverBrakeL = 71;
const UINT G_LeverBrakeR = 72;
const UINT G_TogParkBrk = 73;
const UINT G_LampMasterWarning = 74;
const UINT G_LampMasterCaution = 75;
const UINT G_LitKeyHudOff = 76;
const UINT G_LitKeyHudOrbit = 77;
const UINT G_LitKeyHudSurf = 78;
const UINT G_LitKeyHudDock = 79;
const UINT G_LitKeyHudColour = 80;
const UINT G_LitKeyLanding = 81;
const UINT G_LitKeyNav = 82;
const UINT G_LitKeyStrobe = 83;
const UINT G_LitKeyCabin = 84;
const UINT G_LitKeyStartStop = 85;
const UINT G_LitKeyReset = 86;
const UINT G_LitKeyCallouts = 87;
const UINT G_LitKeyLevel = 88;
const UINT G_LitKeyHoldVS = 89;
const UINT G_LitKeyHoldAlt = 90;
const UINT G_LitKeyKillR = 91;
const UINT G_LitKeyHrlvl = 92;
const UINT G_LitKeyProG = 93;
const UINT G_LitKeyRetG = 94;
const UINT G_LitKeyNmlP = 95;
const UINT G_LitKeyNmlM = 96;
const UINT G_LitKeyExtViewer = 97;
const UINT G_LampGearNose = 98;
const UINT G_LampGearLeft = 99;
const UINT G_LampGearRight = 100;
const UINT G_MfdLDisplay = 101;
const UINT G_MfdRDisplay = 102;
const UINT G_Displays = 103;
const UINT G_Wear = 104;
const UINT G_Ink = 105;
const UINT G_Glass = 106;
const UINT G_Hud = 107;
const UINT G_Frost = 108;

// textures (1-based, as in the mesh file)
const UINT T_Dyn = 5;
const int DYN_W = 1024, DYN_H = 1024;
const UINT T_Hud = 9;
const double ASPECT_HUD = 2.8421;     // width / height
// the quad's place in the pilot's picture of 1920 x 1080, 40 degrees high: left, top, right, bottom
const int HUD_X0 = 420, HUD_Y0 = 24, HUD_X1 = 1500, HUD_Y1 = 404;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.93102, 6.17980}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"BtnMasterWarning", G_BtnMasterWarning, {-0.55428, 0.96877, 6.18779}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.58342, 0.98241, 6.19196}, {-0.52514, 0.98241, 6.19196}, {-0.58342, 0.95514, 6.18362}, {-0.52514, 0.95514, 6.18362}}, 0},
	{"BtnMasterCaution", G_BtnMasterCaution, {-0.48856, 0.96877, 6.18779}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.51770, 0.98241, 6.19196}, {-0.45942, 0.98241, 6.19196}, {-0.51770, 0.95514, 6.18362}, {-0.45942, 0.95514, 6.18362}}, 0},
	{"KeyHudOff", G_KeyHudOff, {-0.42904, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.44733, 0.97844, 6.19011}, {-0.41075, 0.97844, 6.19011}, {-0.44733, 0.95353, 6.18250}, {-0.41075, 0.95353, 6.18250}}, 0},
	{"KeyHudOrbit", G_KeyHudOrbit, {-0.38688, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.40517, 0.97844, 6.19011}, {-0.36859, 0.97844, 6.19011}, {-0.40517, 0.95353, 6.18250}, {-0.36859, 0.95353, 6.18250}}, 0},
	{"KeyHudSurf", G_KeyHudSurf, {-0.34472, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.36301, 0.97844, 6.19011}, {-0.32643, 0.97844, 6.19011}, {-0.36301, 0.95353, 6.18250}, {-0.32643, 0.95353, 6.18250}}, 0},
	{"KeyHudDock", G_KeyHudDock, {-0.30256, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.32085, 0.97844, 6.19011}, {-0.28427, 0.97844, 6.19011}, {-0.32085, 0.95353, 6.18250}, {-0.28427, 0.95353, 6.18250}}, 0},
	{"KeyHudColour", G_KeyHudColour, {-0.26040, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.27869, 0.97844, 6.19011}, {-0.24211, 0.97844, 6.19011}, {-0.27869, 0.95353, 6.18250}, {-0.24211, 0.95353, 6.18250}}, 0},
	{"KeyLanding", G_KeyLanding, {-0.13764, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.16182, 0.97844, 6.19011}, {-0.11346, 0.97844, 6.19011}, {-0.16182, 0.95353, 6.18250}, {-0.11346, 0.95353, 6.18250}}, 0},
	{"KeyNav", G_KeyNav, {-0.08308, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.10726, 0.97844, 6.19011}, {-0.05890, 0.97844, 6.19011}, {-0.10726, 0.95353, 6.18250}, {-0.05890, 0.95353, 6.18250}}, 0},
	{"KeyStrobe", G_KeyStrobe, {-0.02852, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.05270, 0.97844, 6.19011}, {-0.00434, 0.97844, 6.19011}, {-0.05270, 0.95353, 6.18250}, {-0.00434, 0.95353, 6.18250}}, 0},
	{"KeyCabin", G_KeyCabin, {0.02604, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.00186, 0.97844, 6.19011}, {0.05022, 0.97844, 6.19011}, {0.00186, 0.95353, 6.18250}, {0.05022, 0.95353, 6.18250}}, 0},
	{"KnobHudBrt", G_KnobHudBrt, {-0.20956, 0.96719, 6.19086}, {0.00000, 0.29237, -0.95630}, 4.71239, {{-0.22134, 0.98079, 6.18665}, {-0.19778, 0.98079, 6.18665}, {-0.22134, 0.95826, 6.17976}, {-0.19778, 0.95826, 6.17976}}, 0},
	{"KnobPanel", G_KnobPanel, {0.09424, 0.96719, 6.19086}, {0.00000, 0.29237, -0.95630}, 4.71239, {{0.08246, 0.98079, 6.18665}, {0.10602, 0.98079, 6.18665}, {0.08246, 0.95826, 6.17976}, {0.10602, 0.95826, 6.17976}}, 0},
	{"KeyStartStop", G_KeyStartStop, {0.39804, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.37696, 0.97844, 6.19011}, {0.41912, 0.97844, 6.19011}, {0.37696, 0.95353, 6.18250}, {0.41912, 0.95353, 6.18250}}, 0},
	{"KeyReset", G_KeyReset, {0.44764, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.42656, 0.97844, 6.19011}, {0.46872, 0.97844, 6.19011}, {0.42656, 0.95353, 6.18250}, {0.46872, 0.95353, 6.18250}}, 0},
	{"KeyCallouts", G_KeyCallouts, {0.53692, 0.96599, 6.18631}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.50778, 0.97844, 6.19011}, {0.56606, 0.97844, 6.19011}, {0.50778, 0.95353, 6.18250}, {0.56606, 0.95353, 6.18250}}, 0},
	{"LeverMainL", G_LeverMainL, {-0.56051, 0.82100, 6.13675}, {0.00000, 0.95630, 0.29237}, 0.10416, {{-0.56823, 0.93394, 6.17024}, {-0.55279, 0.93394, 6.17024}, {-0.56823, 0.77623, 6.12202}, {-0.55279, 0.77623, 6.12202}}, 0},
	{"LeverMainR", G_LeverMainR, {-0.54433, 0.82100, 6.13675}, {0.00000, 0.95630, 0.29237}, 0.10416, {{-0.55205, 0.93394, 6.17024}, {-0.53661, 0.93394, 6.17024}, {-0.55205, 0.77623, 6.12202}, {-0.53661, 0.77623, 6.12202}}, 0},
	{"LeverHover", G_LeverHover, {-0.48980, 0.78898, 6.12696}, {0.00000, 0.95630, 0.29237}, 0.13764, {{-0.50344, 0.93394, 6.17024}, {-0.47616, 0.93394, 6.17024}, {-0.50344, 0.77623, 6.12202}, {-0.47616, 0.77623, 6.12202}}, 0},
	{"TogRetro", G_TogRetro, {-0.41788, 0.87605, 6.16027}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.43276, 0.89481, 6.15827}, {-0.40300, 0.89481, 6.15827}, {-0.43276, 0.86042, 6.14776}, {-0.40300, 0.86042, 6.14776}}, 0},
	{"KeyLevel", G_KeyLevel, {-0.55428, 0.73001, 6.11416}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.58342, 0.74424, 6.11851}, {-0.52514, 0.74424, 6.11851}, {-0.58342, 0.71578, 6.10981}, {-0.52514, 0.71578, 6.10981}}, 0},
	{"KeyHoldVS", G_KeyHoldVS, {-0.48608, 0.73001, 6.11416}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.51522, 0.74424, 6.11851}, {-0.45694, 0.74424, 6.11851}, {-0.51522, 0.71578, 6.10981}, {-0.45694, 0.71578, 6.10981}}, 0},
	{"KeyHoldAlt", G_KeyHoldAlt, {-0.41788, 0.73001, 6.11416}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.44702, 0.74424, 6.11851}, {-0.38874, 0.74424, 6.11851}, {-0.44702, 0.71578, 6.10981}, {-0.38874, 0.71578, 6.10981}}, 0},
	{"WheelVS", G_WheelVS, {-0.42904, 0.67013, 6.13402}, {0.00000, 0.95630, 0.29237}, 6.28319, {{-0.46252, 0.68969, 6.10184}, {-0.39556, 0.68969, 6.10184}, {-0.46252, 0.67190, 6.09640}, {-0.39556, 0.67190, 6.09640}}, 0},
	{"MfdLL1", G_MfdLL1, {-0.36332, 0.90966, 6.16909}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.91737, 6.17144}, {-0.35340, 0.91737, 6.17144}, {-0.37324, 0.90195, 6.16673}, {-0.35340, 0.90195, 6.16673}}, 0},
	{"MfdLL2", G_MfdLL2, {-0.36332, 0.88073, 6.16024}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.88843, 6.16260}, {-0.35340, 0.88843, 6.16260}, {-0.37324, 0.87302, 6.15788}, {-0.35340, 0.87302, 6.15788}}, 0},
	{"MfdLL3", G_MfdLL3, {-0.36332, 0.85179, 6.15139}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.85950, 6.15375}, {-0.35340, 0.85950, 6.15375}, {-0.37324, 0.84408, 6.14904}, {-0.35340, 0.84408, 6.14904}}, 0},
	{"MfdLL4", G_MfdLL4, {-0.36332, 0.82286, 6.14255}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.83057, 6.14491}, {-0.35340, 0.83057, 6.14491}, {-0.37324, 0.81515, 6.14019}, {-0.35340, 0.81515, 6.14019}}, 0},
	{"MfdLL5", G_MfdLL5, {-0.36332, 0.79392, 6.13370}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.80163, 6.13606}, {-0.35340, 0.80163, 6.13606}, {-0.37324, 0.78622, 6.13135}, {-0.35340, 0.78622, 6.13135}}, 0},
	{"MfdLL6", G_MfdLL6, {-0.36332, 0.76499, 6.12486}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.37324, 0.77270, 6.12721}, {-0.35340, 0.77270, 6.12721}, {-0.37324, 0.75728, 6.12250}, {-0.35340, 0.75728, 6.12250}}, 0},
	{"MfdLR1", G_MfdLR1, {-0.12276, 0.90966, 6.16909}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.91737, 6.17144}, {-0.11284, 0.91737, 6.17144}, {-0.13268, 0.90195, 6.16673}, {-0.11284, 0.90195, 6.16673}}, 0},
	{"MfdLR2", G_MfdLR2, {-0.12276, 0.88073, 6.16024}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.88843, 6.16260}, {-0.11284, 0.88843, 6.16260}, {-0.13268, 0.87302, 6.15788}, {-0.11284, 0.87302, 6.15788}}, 0},
	{"MfdLR3", G_MfdLR3, {-0.12276, 0.85179, 6.15139}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.85950, 6.15375}, {-0.11284, 0.85950, 6.15375}, {-0.13268, 0.84408, 6.14904}, {-0.11284, 0.84408, 6.14904}}, 0},
	{"MfdLR4", G_MfdLR4, {-0.12276, 0.82286, 6.14255}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.83057, 6.14491}, {-0.11284, 0.83057, 6.14491}, {-0.13268, 0.81515, 6.14019}, {-0.11284, 0.81515, 6.14019}}, 0},
	{"MfdLR5", G_MfdLR5, {-0.12276, 0.79392, 6.13370}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.80163, 6.13606}, {-0.11284, 0.80163, 6.13606}, {-0.13268, 0.78622, 6.13135}, {-0.11284, 0.78622, 6.13135}}, 0},
	{"MfdLR6", G_MfdLR6, {-0.12276, 0.76499, 6.12486}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.13268, 0.77270, 6.12721}, {-0.11284, 0.77270, 6.12721}, {-0.13268, 0.75728, 6.12250}, {-0.11284, 0.75728, 6.12250}}, 0},
	{"MfdLPwr", G_MfdLPwr, {-0.32984, 0.72408, 6.11235}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.34162, 0.73119, 6.11452}, {-0.31806, 0.73119, 6.11452}, {-0.34162, 0.71696, 6.11017}, {-0.31806, 0.71696, 6.11017}}, 0},
	{"MfdLSel", G_MfdLSel, {-0.18104, 0.72408, 6.11235}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.19282, 0.73119, 6.11452}, {-0.16926, 0.73119, 6.11452}, {-0.19282, 0.71696, 6.11017}, {-0.16926, 0.71696, 6.11017}}, 0},
	{"MfdLMnu", G_MfdLMnu, {-0.15500, 0.72408, 6.11235}, {0.00000, -0.29237, 0.95630}, 0.00120, {{-0.16678, 0.73119, 6.11452}, {-0.14322, 0.73119, 6.11452}, {-0.16678, 0.71696, 6.11017}, {-0.14322, 0.71696, 6.11017}}, 0},
	{"MfdRL1", G_MfdRL1, {0.12400, 0.90966, 6.16909}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.11408, 0.91737, 6.17144}, {0.13392, 0.91737, 6.17144}, {0.11408, 0.90195, 6.16673}, {0.13392, 0.90195, 6.16673}}, 0},
	{"MfdRL2", G_MfdRL2, {0.12400, 0.88073, 6.16024}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.11408, 0.88843, 6.16260}, {0.13392, 0.88843, 6.16260}, {0.11408, 0.87302, 6.15788}, {0.13392, 0.87302, 6.15788}}, 0},
	{"MfdRL3", G_MfdRL3, {0.12400, 0.85179, 6.15139}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.11408, 0.85950, 6.15375}, {0.13392, 0.85950, 6.15375}, {0.11408, 0.84408, 6.14904}, {0.13392, 0.84408, 6.14904}}, 0},
	{"MfdRL4", G_MfdRL4, {0.12400, 0.82286, 6.14255}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.11408, 0.83057, 6.14491}, {0.13392, 0.83057, 6.14491}, {0.11408, 0.81515, 6.14019}, {0.13392, 0.81515, 6.14019}}, 0},
	{"MfdRL5", G_MfdRL5, {0.12400, 0.79392, 6.13370}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.11408, 0.80163, 6.13606}, {0.13392, 0.80163, 6.13606}, {0.11408, 0.78622, 6.13135}, {0.13392, 0.78622, 6.13135}}, 0},
	{"MfdRL6", G_MfdRL6, {0.12400, 0.76499, 6.12486}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.11408, 0.77270, 6.12721}, {0.13392, 0.77270, 6.12721}, {0.11408, 0.75728, 6.12250}, {0.13392, 0.75728, 6.12250}}, 0},
	{"MfdRR1", G_MfdRR1, {0.36456, 0.90966, 6.16909}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.35464, 0.91737, 6.17144}, {0.37448, 0.91737, 6.17144}, {0.35464, 0.90195, 6.16673}, {0.37448, 0.90195, 6.16673}}, 0},
	{"MfdRR2", G_MfdRR2, {0.36456, 0.88073, 6.16024}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.35464, 0.88843, 6.16260}, {0.37448, 0.88843, 6.16260}, {0.35464, 0.87302, 6.15788}, {0.37448, 0.87302, 6.15788}}, 0},
	{"MfdRR3", G_MfdRR3, {0.36456, 0.85179, 6.15139}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.35464, 0.85950, 6.15375}, {0.37448, 0.85950, 6.15375}, {0.35464, 0.84408, 6.14904}, {0.37448, 0.84408, 6.14904}}, 0},
	{"MfdRR4", G_MfdRR4, {0.36456, 0.82286, 6.14255}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.35464, 0.83057, 6.14491}, {0.37448, 0.83057, 6.14491}, {0.35464, 0.81515, 6.14019}, {0.37448, 0.81515, 6.14019}}, 0},
	{"MfdRR5", G_MfdRR5, {0.36456, 0.79392, 6.13370}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.35464, 0.80163, 6.13606}, {0.37448, 0.80163, 6.13606}, {0.35464, 0.78622, 6.13135}, {0.37448, 0.78622, 6.13135}}, 0},
	{"MfdRR6", G_MfdRR6, {0.36456, 0.76499, 6.12486}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.35464, 0.77270, 6.12721}, {0.37448, 0.77270, 6.12721}, {0.35464, 0.75728, 6.12250}, {0.37448, 0.75728, 6.12250}}, 0},
	{"MfdRPwr", G_MfdRPwr, {0.15748, 0.72408, 6.11235}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.14570, 0.73119, 6.11452}, {0.16926, 0.73119, 6.11452}, {0.14570, 0.71696, 6.11017}, {0.16926, 0.71696, 6.11017}}, 0},
	{"MfdRSel", G_MfdRSel, {0.30628, 0.72408, 6.11235}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.29450, 0.73119, 6.11452}, {0.31806, 0.73119, 6.11452}, {0.29450, 0.71696, 6.11017}, {0.31806, 0.71696, 6.11017}}, 0},
	{"MfdRMnu", G_MfdRMnu, {0.33232, 0.72408, 6.11235}, {0.00000, -0.29237, 0.95630}, 0.00120, {{0.32054, 0.73119, 6.11452}, {0.34410, 0.73119, 6.11452}, {0.32054, 0.71696, 6.11017}, {0.34410, 0.71696, 6.11017}}, 0},
	{"KeyKillR", G_KeyKillR, {-0.34968, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.36859, 0.67428, 6.09712}, {-0.33077, 0.67428, 6.09712}, {-0.36859, 0.64582, 6.08842}, {-0.33077, 0.64582, 6.08842}}, 0},
	{"KeyHrlvl", G_KeyHrlvl, {-0.30721, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.32612, 0.67428, 6.09712}, {-0.28830, 0.67428, 6.09712}, {-0.32612, 0.64582, 6.08842}, {-0.28830, 0.64582, 6.08842}}, 0},
	{"KeyProG", G_KeyProG, {-0.26474, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.28365, 0.67428, 6.09712}, {-0.24583, 0.67428, 6.09712}, {-0.28365, 0.64582, 6.08842}, {-0.24583, 0.64582, 6.08842}}, 0},
	{"KeyRetG", G_KeyRetG, {-0.22227, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.24118, 0.67428, 6.09712}, {-0.20336, 0.67428, 6.09712}, {-0.24118, 0.64582, 6.08842}, {-0.20336, 0.64582, 6.08842}}, 0},
	{"KeyNmlP", G_KeyNmlP, {-0.17980, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.19871, 0.67428, 6.09712}, {-0.16089, 0.67428, 6.09712}, {-0.19871, 0.64582, 6.08842}, {-0.16089, 0.64582, 6.08842}}, 0},
	{"KeyNmlM", G_KeyNmlM, {-0.13733, 0.66005, 6.09277}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.15624, 0.67428, 6.09712}, {-0.11842, 0.67428, 6.09712}, {-0.15624, 0.64582, 6.08842}, {-0.11842, 0.64582, 6.08842}}, 0},
	{"RotRcsMode", G_RotRcsMode, {0.15624, 0.64524, 6.09243}, {0.00000, 0.29237, -0.95630}, 1.39626, {{0.13888, 0.66536, 6.08812}, {0.17360, 0.66536, 6.08812}, {0.13888, 0.63156, 6.07779}, {0.17360, 0.63156, 6.07779}}, 3},
	{"RotAfCtrl", G_RotAfCtrl, {0.23808, 0.64524, 6.09243}, {0.00000, 0.29237, -0.95630}, 1.39626, {{0.22072, 0.66536, 6.08812}, {0.25544, 0.66536, 6.08812}, {0.22072, 0.63156, 6.07779}, {0.25544, 0.63156, 6.07779}}, 2},
	{"KeyExtViewer", G_KeyExtViewer, {0.29512, 0.64819, 6.08915}, {0.00000, -0.29237, 0.95630}, 0.00180, {{0.27590, 0.66242, 6.09350}, {0.31434, 0.66242, 6.09350}, {0.27590, 0.63396, 6.08480}, {0.31434, 0.63396, 6.08480}}, 0},
	{"LeverGear", G_LeverGear, {0.41664, 0.79373, 6.12841}, {0.00000, 0.95630, 0.29237}, 0.09672, {{0.40610, 0.90074, 6.16009}, {0.42718, 0.90074, 6.16009}, {0.40610, 0.77979, 6.12311}, {0.42718, 0.77979, 6.12311}}, 0},
	{"LeverAirbrake", G_LeverAirbrake, {0.49786, 0.90519, 6.16249}, {0.00000, -0.95630, -0.29237}, 0.07316, {{0.48608, 0.91853, 6.16552}, {0.50964, 0.91853, 6.16552}, {0.48608, 0.82366, 6.13652}, {0.50964, 0.82366, 6.13652}}, 0},
	{"WheelTrim", G_WheelTrim, {0.56668, 0.85224, 6.21270}, {1.00000, 0.00000, 0.00000}, 6.28319, {{0.55800, 0.91559, 6.17090}, {0.57536, 0.91559, 6.17090}, {0.55800, 0.82309, 6.14262}, {0.57536, 0.82309, 6.14262}}, 0},
	{"LeverBrakeL", G_LeverBrakeL, {0.43772, 0.72732, 6.10811}, {0.00000, -0.95630, -0.29237}, 0.07192, {{0.42284, 0.75726, 6.11622}, {0.45260, 0.75726, 6.11622}, {0.42284, 0.62919, 6.07706}, {0.45260, 0.62919, 6.07706}}, 0},
	{"LeverBrakeR", G_LeverBrakeR, {0.47492, 0.72732, 6.10811}, {0.00000, -0.95630, -0.29237}, 0.07192, {{0.46004, 0.75726, 6.11622}, {0.48980, 0.75726, 6.11622}, {0.46004, 0.62919, 6.07706}, {0.48980, 0.62919, 6.07706}}, 0},
	{"TogParkBrk", G_TogParkBrk, {0.54932, 0.69462, 6.10481}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.53444, 0.71338, 6.10280}, {0.56420, 0.71338, 6.10280}, {0.53444, 0.67899, 6.09229}, {0.56420, 0.67899, 6.09229}}, 0},
};
const int NCONTROL = 69;
const double MAIN_RETRO = 0.03348;     // the main levers' way down from 0 to full retro [m]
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
