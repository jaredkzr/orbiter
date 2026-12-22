// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A page of the DeltaGlider V's modelled panel (Meshes/DeltaGliderV/dgvp_sys.msh): its groups, controls and displays.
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

#ifndef __DGVPANELSYS_H
#define __DGVPANELSYS_H

#include "Orbitersdk.h"

namespace dgvsys {

const UINT NGRP = 54;
const UINT G_Parts = 0;
const UINT G_Parts1 = 1;
const UINT G_Face_slate = 2;
const UINT G_TogBattery = 3;
const UINT G_TogTieAB = 4;
const UINT G_TogTieBE = 5;
const UINT G_TogTieAE = 6;
const UINT G_TogAvionics = 7;
const UINT G_TogHud = 8;
const UINT G_TogDispL = 9;
const UINT G_TogDispR = 10;
const UINT G_BtnAutoStart = 11;
const UINT G_BtnMasterShutdown = 12;
const UINT G_KeyLampTest = 13;
const UINT G_BrkAvionics = 14;
const UINT G_BrkHud = 15;
const UINT G_BrkDispL = 16;
const UINT G_BrkDispR = 17;
const UINT G_BrkO2 = 18;
const UINT G_BrkScrubber = 19;
const UINT G_BrkRcsV = 20;
const UINT G_BrkMainV = 21;
const UINT G_BrkRxPump = 22;
const UINT G_BrkBay = 23;
const UINT G_BrkAuxV = 24;
const UINT G_BrkHydraulic = 25;
const UINT G_BrkCabinPump = 26;
const UINT G_BrkLights = 27;
const UINT G_BrkHeater = 28;
const UINT G_BrkWindshield = 29;
const UINT G_TogMainV = 30;
const UINT G_TogHoverV = 31;
const UINT G_TogRcsV = 32;
const UINT G_TogHydraulic = 33;
const UINT G_TogDump = 34;
const UINT G_GuardDump = 35;
const UINT G_TogRadiator = 36;
const UINT G_TogRxPump = 37;
const UINT G_TogCabinPump = 38;
const UINT G_TogHeater = 39;
const UINT G_TogWindshield = 40;
const UINT G_RotCabinTemp = 41;
const UINT G_TogO2 = 42;
const UINT G_TogScrubber = 43;
const UINT G_TogLockInner = 44;
const UINT G_TogLockOuter = 45;
const UINT G_GuardLockOuter = 46;
const UINT G_LitKeyLampTest = 47;
const UINT G_Displays = 48;
const UINT G_Wear = 49;
const UINT G_Ink = 50;
const UINT G_Glass = 51;
const UINT G_SideParts = 52;
const UINT G_SideFace_slate = 53;

// textures (1-based, as in the mesh file)
const UINT T_Dyn = 4;
const int DYN_W = 2048, DYN_H = 2048;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.93102, 6.17980}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"TogBattery", G_TogBattery, {-0.51150, 1.14997, 6.24402}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.52638, 1.16873, 6.24202}, {-0.49662, 1.16873, 6.24202}, {-0.52638, 1.13435, 6.23151}, {-0.49662, 1.13435, 6.23151}}, 0},
	{"TogTieAB", G_TogTieAB, {-0.31930, 1.14997, 6.24402}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.33418, 1.16873, 6.24202}, {-0.30442, 1.16873, 6.24202}, {-0.33418, 1.13435, 6.23151}, {-0.30442, 1.13435, 6.23151}}, 0},
	{"TogTieBE", G_TogTieBE, {-0.17670, 1.14997, 6.24402}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.19158, 1.16873, 6.24202}, {-0.16182, 1.16873, 6.24202}, {-0.19158, 1.13435, 6.23151}, {-0.16182, 1.13435, 6.23151}}, 0},
	{"TogTieAE", G_TogTieAE, {-0.03410, 1.14997, 6.24402}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.04898, 1.16873, 6.24202}, {-0.01922, 1.16873, 6.24202}, {-0.04898, 1.13435, 6.23151}, {-0.01922, 1.13435, 6.23151}}, 0},
	{"TogAvionics", G_TogAvionics, {-0.55428, 1.07289, 6.22046}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.56916, 1.09166, 6.21845}, {-0.53940, 1.09166, 6.21845}, {-0.56916, 1.05727, 6.20794}, {-0.53940, 1.05727, 6.20794}}, 0},
	{"TogHud", G_TogHud, {-0.49724, 1.07289, 6.22046}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.51212, 1.09166, 6.21845}, {-0.48236, 1.09166, 6.21845}, {-0.51212, 1.05727, 6.20794}, {-0.48236, 1.05727, 6.20794}}, 0},
	{"TogDispL", G_TogDispL, {-0.44020, 1.07289, 6.22046}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.45508, 1.09166, 6.21845}, {-0.42532, 1.09166, 6.21845}, {-0.45508, 1.05727, 6.20794}, {-0.42532, 1.05727, 6.20794}}, 0},
	{"TogDispR", G_TogDispR, {-0.38316, 1.07289, 6.22046}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.39804, 1.09166, 6.21845}, {-0.36828, 1.09166, 6.21845}, {-0.39804, 1.05727, 6.20794}, {-0.36828, 1.05727, 6.20794}}, 0},
	{"BtnAutoStart", G_BtnAutoStart, {-0.28520, 1.07657, 6.22116}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.31806, 1.09257, 6.22606}, {-0.25234, 1.09257, 6.22606}, {-0.31806, 1.06056, 6.21627}, {-0.25234, 1.06056, 6.21627}}, 0},
	{"BtnMasterShutdown", G_BtnMasterShutdown, {-0.18600, 1.07657, 6.22116}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.21886, 1.09257, 6.22606}, {-0.15314, 1.09257, 6.22606}, {-0.21886, 1.06056, 6.21627}, {-0.15314, 1.06056, 6.21627}}, 0},
	{"KeyLampTest", G_KeyLampTest, {-0.09300, 1.07686, 6.22020}, {0.00000, -0.29237, 0.95630}, 0.00180, {{-0.12586, 1.09287, 6.22510}, {-0.06014, 1.09287, 6.22510}, {-0.12586, 1.06085, 6.21531}, {-0.06014, 1.06085, 6.21531}}, 0},
	{"BrkAvionics", G_BrkAvionics, {-0.55800, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.56730, 1.03001, 6.20379}, {-0.54870, 1.03001, 6.20379}, {-0.56730, 1.01222, 6.19835}, {-0.54870, 1.01222, 6.19835}}, 0},
	{"BrkHud", G_BrkHud, {-0.51522, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.52452, 1.03001, 6.20379}, {-0.50592, 1.03001, 6.20379}, {-0.52452, 1.01222, 6.19835}, {-0.50592, 1.01222, 6.19835}}, 0},
	{"BrkDispL", G_BrkDispL, {-0.47244, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.48174, 1.03001, 6.20379}, {-0.46314, 1.03001, 6.20379}, {-0.48174, 1.01222, 6.19835}, {-0.46314, 1.01222, 6.19835}}, 0},
	{"BrkDispR", G_BrkDispR, {-0.42966, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.43896, 1.03001, 6.20379}, {-0.42036, 1.03001, 6.20379}, {-0.43896, 1.01222, 6.19835}, {-0.42036, 1.01222, 6.19835}}, 0},
	{"BrkO2", G_BrkO2, {-0.38688, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.39618, 1.03001, 6.20379}, {-0.37758, 1.03001, 6.20379}, {-0.39618, 1.01222, 6.19835}, {-0.37758, 1.01222, 6.19835}}, 0},
	{"BrkScrubber", G_BrkScrubber, {-0.34410, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.35340, 1.03001, 6.20379}, {-0.33480, 1.03001, 6.20379}, {-0.35340, 1.01222, 6.19835}, {-0.33480, 1.01222, 6.19835}}, 0},
	{"BrkRcsV", G_BrkRcsV, {-0.30132, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.31062, 1.03001, 6.20379}, {-0.29202, 1.03001, 6.20379}, {-0.31062, 1.01222, 6.19835}, {-0.29202, 1.01222, 6.19835}}, 0},
	{"BrkMainV", G_BrkMainV, {-0.25854, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.26784, 1.03001, 6.20379}, {-0.24924, 1.03001, 6.20379}, {-0.26784, 1.01222, 6.19835}, {-0.24924, 1.01222, 6.19835}}, 0},
	{"BrkRxPump", G_BrkRxPump, {-0.21576, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.22506, 1.03001, 6.20379}, {-0.20646, 1.03001, 6.20379}, {-0.22506, 1.01222, 6.19835}, {-0.20646, 1.01222, 6.19835}}, 0},
	{"BrkBay", G_BrkBay, {-0.17298, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.18228, 1.03001, 6.20379}, {-0.16368, 1.03001, 6.20379}, {-0.18228, 1.01222, 6.19835}, {-0.16368, 1.01222, 6.19835}}, 0},
	{"BrkAuxV", G_BrkAuxV, {-0.13020, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.13950, 1.03001, 6.20379}, {-0.12090, 1.03001, 6.20379}, {-0.13950, 1.01222, 6.19835}, {-0.12090, 1.01222, 6.19835}}, 0},
	{"BrkHydraulic", G_BrkHydraulic, {-0.08742, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.09672, 1.03001, 6.20379}, {-0.07812, 1.03001, 6.20379}, {-0.09672, 1.01222, 6.19835}, {-0.07812, 1.01222, 6.19835}}, 0},
	{"BrkCabinPump", G_BrkCabinPump, {-0.04464, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.05394, 1.03001, 6.20379}, {-0.03534, 1.03001, 6.20379}, {-0.05394, 1.01222, 6.19835}, {-0.03534, 1.01222, 6.19835}}, 0},
	{"BrkLights", G_BrkLights, {-0.00186, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{-0.01116, 1.03001, 6.20379}, {0.00744, 1.03001, 6.20379}, {-0.01116, 1.01222, 6.19835}, {0.00744, 1.01222, 6.19835}}, 0},
	{"BrkHeater", G_BrkHeater, {0.04092, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{0.03162, 1.03001, 6.20379}, {0.05022, 1.03001, 6.20379}, {0.03162, 1.01222, 6.19835}, {0.05022, 1.01222, 6.19835}}, 0},
	{"BrkWindshield", G_BrkWindshield, {0.08370, 1.02112, 6.20107}, {0.00000, -0.29237, 0.95630}, 0.00450, {{0.07440, 1.03001, 6.20379}, {0.09300, 1.03001, 6.20379}, {0.07440, 1.01222, 6.19835}, {0.09300, 1.01222, 6.19835}}, 0},
	{"TogMainV", G_TogMainV, {0.16120, 1.17369, 6.25127}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.14632, 1.19245, 6.24927}, {0.17608, 1.19245, 6.24927}, {0.14632, 1.15806, 6.23876}, {0.17608, 1.15806, 6.23876}}, 0},
	{"TogHoverV", G_TogHoverV, {0.22816, 1.17369, 6.25127}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.21328, 1.19245, 6.24927}, {0.24304, 1.19245, 6.24927}, {0.21328, 1.15806, 6.23876}, {0.24304, 1.15806, 6.23876}}, 0},
	{"TogRcsV", G_TogRcsV, {0.29512, 1.17369, 6.25127}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.28024, 1.19245, 6.24927}, {0.31000, 1.19245, 6.24927}, {0.28024, 1.15806, 6.23876}, {0.31000, 1.15806, 6.23876}}, 0},
	{"TogHydraulic", G_TogHydraulic, {0.36208, 1.17369, 6.25127}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.34720, 1.19245, 6.24927}, {0.37696, 1.19245, 6.24927}, {0.34720, 1.15806, 6.23876}, {0.37696, 1.15806, 6.23876}}, 0},
	{"TogDump", G_TogDump, {0.51460, 1.17369, 6.25127}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.49972, 1.19245, 6.24927}, {0.52948, 1.19245, 6.24927}, {0.49972, 1.15806, 6.23876}, {0.52948, 1.15806, 6.23876}}, 0},
	{"GuardDump", G_GuardDump, {0.51460, 1.19016, 6.25464}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.50158, 1.19436, 6.24515}, {0.52762, 1.19436, 6.24515}, {0.50158, 1.15938, 6.23445}, {0.52762, 1.15938, 6.23445}}, 0},
	{"TogRadiator", G_TogRadiator, {-0.55056, 0.91518, 6.17224}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.56544, 0.93394, 6.17024}, {-0.53568, 0.93394, 6.17024}, {-0.56544, 0.89956, 6.15972}, {-0.53568, 0.89956, 6.15972}}, 0},
	{"TogRxPump", G_TogRxPump, {-0.49352, 0.91518, 6.17224}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.50840, 0.93394, 6.17024}, {-0.47864, 0.93394, 6.17024}, {-0.50840, 0.89956, 6.15972}, {-0.47864, 0.89956, 6.15972}}, 0},
	{"TogCabinPump", G_TogCabinPump, {-0.43648, 0.91518, 6.17224}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.45136, 0.93394, 6.17024}, {-0.42160, 0.93394, 6.17024}, {-0.45136, 0.89956, 6.15972}, {-0.42160, 0.89956, 6.15972}}, 0},
	{"TogHeater", G_TogHeater, {-0.37944, 0.91518, 6.17224}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.39432, 0.93394, 6.17024}, {-0.36456, 0.93394, 6.17024}, {-0.39432, 0.89956, 6.15972}, {-0.36456, 0.89956, 6.15972}}, 0},
	{"TogWindshield", G_TogWindshield, {-0.32240, 0.91518, 6.17224}, {1.00000, 0.00000, 0.00000}, 1.57080, {{-0.33728, 0.93394, 6.17024}, {-0.30752, 0.93394, 6.17024}, {-0.33728, 0.89956, 6.15972}, {-0.30752, 0.89956, 6.15972}}, 0},
	{"RotCabinTemp", G_RotCabinTemp, {-0.24800, 0.91205, 6.17400}, {0.00000, 0.29237, -0.95630}, 3.83972, {{-0.26536, 0.93216, 6.16969}, {-0.23064, 0.93216, 6.16969}, {-0.26536, 0.89837, 6.15936}, {-0.23064, 0.89837, 6.15936}}, 5},
	{"TogO2", G_TogO2, {0.04092, 0.91518, 6.17224}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.02604, 0.93394, 6.17024}, {0.05580, 0.93394, 6.17024}, {0.02604, 0.89956, 6.15972}, {0.05580, 0.89956, 6.15972}}, 0},
	{"TogScrubber", G_TogScrubber, {0.10044, 0.91518, 6.17224}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.08556, 0.93394, 6.17024}, {0.11532, 0.93394, 6.17024}, {0.08556, 0.89956, 6.15972}, {0.11532, 0.89956, 6.15972}}, 0},
	{"TogLockInner", G_TogLockInner, {0.16740, 0.91518, 6.17224}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.15252, 0.93394, 6.17024}, {0.18228, 0.93394, 6.17024}, {0.15252, 0.89956, 6.15972}, {0.18228, 0.89956, 6.15972}}, 0},
	{"TogLockOuter", G_TogLockOuter, {0.23436, 0.91518, 6.17224}, {1.00000, 0.00000, 0.00000}, 1.57080, {{0.21948, 0.93394, 6.17024}, {0.24924, 0.93394, 6.17024}, {0.21948, 0.89956, 6.15972}, {0.24924, 0.89956, 6.15972}}, 0},
	{"GuardLockOuter", G_GuardLockOuter, {0.23436, 0.93166, 6.17560}, {1.00000, 0.00000, 0.00000}, 1.85000, {{0.22134, 0.93585, 6.16611}, {0.24738, 0.93585, 6.16611}, {0.22134, 0.90087, 6.15542}, {0.24738, 0.90087, 6.15542}}, 0},
};
const int NCONTROL = 44;

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {
	{"Battery", G_Displays, 586, 1020, 882, 1064},
	{"WinBusA", G_Displays, 884, 1020, 1100, 1064},
	{"WinBusB", G_Displays, 1102, 1020, 1318, 1064},
	{"WinBusEss", G_Displays, 1320, 1020, 1536, 1064},
	{"ReactorOutput", G_Displays, 0, 1020, 308, 1268},
	{"WinDump", G_Displays, 1538, 1020, 1718, 1064},
	{"Propellant", G_Displays, 1334, 697, 2036, 1012},
	{"WinRadiator", G_Displays, 1720, 1020, 1900, 1064},
	{"Temperatures", G_Displays, 0, 0, 375, 372},
	{"ReadCabin", G_Displays, 310, 1020, 446, 1072},
	{"ReadLock", G_Displays, 448, 1020, 584, 1072},
	{"Atmosphere", G_Displays, 377, 0, 1058, 372},
	{"Caution", G_Displays, 0, 374, 1314, 695},
	{"StartUp", G_Displays, 0, 697, 1332, 1018},
};
const int NDISPLAY = 14;

// the lit parts: shown only while lit
struct LitGroup { const char *name; UINT group; };
const LitGroup LIT[] = {
	{"LitKeyLampTest", G_LitKeyLampTest},
};
const int NLIT = 1;

// what lies beyond the page, for the flat view: hidden in the 3D cockpit
const UINT SIDE_GRP[] = {G_SideParts, G_SideFace_slate};
const int NSIDE_GRP = 2;

} // namespace dgvsys

#endif // !__DGVPANELSYS_H
