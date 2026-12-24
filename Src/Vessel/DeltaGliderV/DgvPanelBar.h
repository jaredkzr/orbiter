// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A page of the DeltaGlider V's modelled panel (Meshes/DeltaGliderV/dgvp_bar.msh): its groups, controls and displays.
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

#ifndef __DGVPANELBAR_H
#define __DGVPANELBAR_H

#include "Orbitersdk.h"

namespace dgvbar {

const UINT NGRP = 18;
const UINT G_Parts = 0;
const UINT G_Face_strip = 1;
const UINT G_KeyPageMain = 2;
const UINT G_KeyPageSys = 3;
const UINT G_KeyPageDock = 4;
const UINT G_KeyPageRx = 5;
const UINT G_KeyPageSeat = 6;
const UINT G_KeyChecklist = 7;
const UINT G_LitKeyPageMain = 8;
const UINT G_LitKeyPageSys = 9;
const UINT G_LitKeyPageDock = 10;
const UINT G_LitKeyPageRx = 11;
const UINT G_LitKeyPageSeat = 12;
const UINT G_LitKeyChecklist = 13;
const UINT G_Wear = 14;
const UINT G_Ink = 15;
const UINT G_SideParts = 16;
const UINT G_SideFace_strip = 17;

// textures (1-based, as in the mesh file)
const UINT T_Dyn = 0;     // (no displays)
const int DYN_W = 1, DYN_H = 1;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.95640, 6.48840}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};
const double SCALE = 0.800;     // of the page: its drawing's pixel is 0.62 mm times this

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{"KeyPageMain", G_KeyPageMain, {-0.17062, 0.68962, 6.40249}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.20832, 0.69674, 6.40466}, {-0.13293, 0.69674, 6.40466}, {-0.20832, 0.68251, 6.40031}, {-0.13293, 0.68251, 6.40031}}, 0},
	{"KeyPageSys", G_KeyPageSys, {-0.08531, 0.68962, 6.40249}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.12301, 0.69674, 6.40466}, {-0.04762, 0.69674, 6.40466}, {-0.12301, 0.68251, 6.40031}, {-0.04762, 0.68251, 6.40031}}, 0},
	{"KeyPageDock", G_KeyPageDock, {0.00000, 0.68962, 6.40249}, {0.00000, -0.29237, 0.95630}, 0.00144, {{-0.03770, 0.69674, 6.40466}, {0.03770, 0.69674, 6.40466}, {-0.03770, 0.68251, 6.40031}, {0.03770, 0.68251, 6.40031}}, 0},
	{"KeyPageRx", G_KeyPageRx, {0.08531, 0.68962, 6.40249}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.04762, 0.69674, 6.40466}, {0.12301, 0.69674, 6.40466}, {0.04762, 0.68251, 6.40031}, {0.12301, 0.68251, 6.40031}}, 0},
	{"KeyPageSeat", G_KeyPageSeat, {0.17062, 0.68962, 6.40249}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.13293, 0.69674, 6.40466}, {0.20832, 0.69674, 6.40466}, {0.13293, 0.68251, 6.40031}, {0.20832, 0.68251, 6.40031}}, 0},
	{"KeyChecklist", G_KeyChecklist, {0.31248, 0.68962, 6.40249}, {0.00000, -0.29237, 0.95630}, 0.00144, {{0.27478, 0.69674, 6.40466}, {0.35018, 0.69674, 6.40466}, {0.27478, 0.68251, 6.40031}, {0.35018, 0.68251, 6.40031}}, 0},
};
const int NCONTROL = 6;

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {{0, 0, 0, 0, 0, 0}};     // (none)
const int NDISPLAY = 0;

// the lit parts: shown only while lit
struct LitGroup { const char *name; UINT group; };
const LitGroup LIT[] = {
	{"LitKeyPageMain", G_LitKeyPageMain},
	{"LitKeyPageSys", G_LitKeyPageSys},
	{"LitKeyPageDock", G_LitKeyPageDock},
	{"LitKeyPageRx", G_LitKeyPageRx},
	{"LitKeyPageSeat", G_LitKeyPageSeat},
	{"LitKeyChecklist", G_LitKeyChecklist},
};
const int NLIT = 6;

// what lies beyond the page, for the flat view: hidden in the 3D cockpit
const UINT SIDE_GRP[] = {G_SideParts, G_SideFace_strip};
const int NSIDE_GRP = 2;

} // namespace dgvbar

#endif // !__DGVPANELBAR_H
