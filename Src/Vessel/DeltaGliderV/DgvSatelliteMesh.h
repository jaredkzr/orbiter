// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The satellite's wings (Meshes/DeltaGliderV/Payloads/satellite.msh): groups and hinges in its frame, as modelled: folded.
// Out: the drive turns all of it about x, the yoke 90 degrees out about HINGE[side][0], the panels 180 to and fro about [1] to [3].
// Written by Utils/VesselKit/DeltaGliderV/blender/dgv_payloads.py. Do not edit by hand.

#pragma once
#include "Orbitersdk.h"

namespace dgvsat {
struct Part { UINT grp[8]; UINT n; };
// right, left: drive, yoke, panels 1 to 3
static Part PART[2][5] = {
	{{{15, 16}, 2}, {{51, 52, 53, 54}, 4}, {{32, 33, 34, 35, 36, 59}, 6}, {{37, 38, 39, 40, 41, 60}, 6}, {{42, 43, 44, 45, 46, 61}, 6}},
	{{{13, 14}, 2}, {{47, 48, 49, 50}, 4}, {{17, 18, 19, 20, 21, 56}, 6}, {{22, 23, 24, 25, 26, 57}, 6}, {{27, 28, 29, 30, 31, 58}, 6}},
};
const VECTOR3 HINGE[2][4] = {
	{{0.5280, -0.3600, 0.0000}, {0.5470, 0.3730, 0.0000}, {0.5850, -0.3730, 0.0000}, {0.6190, 0.3730, 0.0000}},
	{{-0.5280, -0.3600, 0.0000}, {-0.5470, 0.3730, 0.0000}, {-0.5850, -0.3730, 0.0000}, {-0.6190, 0.3730, 0.0000}},
};
const VECTOR3 AXIS = {0.0000, -0.3600, 0.0000};     // a point of the drives' axis
const double SPAN = 3.49;     // [m] from the middle to a wing's tip
}
