// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A page of the DeltaGlider V's modelled panel (Meshes/DeltaGliderV/dgvp_seat.msh): its groups, controls and displays.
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

#ifndef __DGVPANELSEAT_H
#define __DGVPANELSEAT_H

#include "Orbitersdk.h"

namespace dgvseat {

const UINT NGRP = 24;
const UINT G_SeatBody = 0;
const UINT G_SeatTrim = 1;
const UINT G_SeatPadsDark = 2;
const UINT G_SeatParts = 3;
const UINT G_PaxBody = 4;
const UINT G_PaxTrim = 5;
const UINT G_PaxPads = 6;
const UINT G_PaxPadsDark = 7;
const UINT G_PaxBelts = 8;
const UINT G_PaxParts = 9;
const UINT G_PilotSlideBody = 10;
const UINT G_PilotSlideTrim = 11;
const UINT G_PilotPanBody = 12;
const UINT G_PilotPanTrim = 13;
const UINT G_PilotPanPads = 14;
const UINT G_PilotPanPadsDark = 15;
const UINT G_PilotPanBelts = 16;
const UINT G_PilotPanParts = 17;
const UINT G_PilotBackBody = 18;
const UINT G_PilotBackPads = 19;
const UINT G_PilotBackPadsDark = 20;
const UINT G_PilotBackBelts = 21;
const UINT G_PilotBackParts = 22;
const UINT G_LampCabin = 23;

// textures (1-based, as in the mesh file)
const UINT T_Dyn = 0;     // (no displays)
const int DYN_W = 1, DYN_H = 1;

// the panel's place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)
const VECTOR3 ORIGIN = {0.00000, 0.95640, 6.48840}, V_AXIS = {0.00000, 0.95630, 0.29237}, W_AXIS = {0.00000, 0.29237, -0.95630};
const double SCALE = 0.800;     // of the page: its drawing's pixel is 0.62 mm times this

struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };
const Control CONTROL[] = {
	{0},     // (none)
};
const int NCONTROL = 0;

struct Display { const char *name; UINT group; int x0, y0, x1, y1; };
const Display DISPLAY[] = {{0, 0, 0, 0, 0, 0}};     // (none)
const int NDISPLAY = 0;

// the lit parts: shown only while lit
struct LitGroup { const char *name; UINT group; };
const LitGroup LIT[] = {
	{"LampCabin", G_LampCabin},
};
const int NLIT = 1;

// where the pages stand (whole meshes, about the page's middle on its face): middle [m], yaw, pitch [degrees], scale (to the mesh as it is); Main's is its own place
struct Place { const char *page; VECTOR3 middle; double yaw, pitch, scale; };
const Place PLACE[] = {
	{"main", {0.00000, 0.95640, 6.48840}, 0.0, 17.0, 1.000},
	{"sys", {0.00000, 0.62500, 6.21500}, 0.0, 75.0, 0.688},
	{"dock", {-0.80000, 0.50000, 5.98000}, -73.0, 48.0, 0.688},
	{"rx", {0.80000, 0.50000, 5.98000}, 73.0, 48.0, 0.688},
};
const int NPLACE = 4;

} // namespace dgvseat

#endif // !__DGVPANELSEAT_H
