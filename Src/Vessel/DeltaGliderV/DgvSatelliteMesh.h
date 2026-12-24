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
	{{{7, 8}, 2}, {{29, 30}, 2}, {{18, 19, 20}, 3}, {{21, 22, 23}, 3}, {{24, 25, 26}, 3}},
	{{{5, 6}, 2}, {{27, 28}, 2}, {{9, 10, 11}, 3}, {{12, 13, 14}, 3}, {{15, 16, 17}, 3}},
};
const VECTOR3 HINGE[2][4] = {
	{{0.5280, -0.3600, 0.0000}, {0.5470, 0.3730, 0.0000}, {0.5850, -0.3730, 0.0000}, {0.6190, 0.3730, 0.0000}},
	{{-0.5280, -0.3600, 0.0000}, {-0.5470, 0.3730, 0.0000}, {-0.5850, -0.3730, 0.0000}, {-0.6190, 0.3730, 0.0000}},
};
const VECTOR3 AXIS = {0.0000, -0.3600, 0.0000};     // a point of the drives' axis
const double SPAN = 3.49;     // [m] from the middle to a wing's tip
}
