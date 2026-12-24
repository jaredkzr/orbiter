// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The suit lockers in the nose's airlock (Meshes/DeltaGliderV/dgvp_lockers.msh), vessel frame. Written by
// Utils/VesselKit/DeltaGliderV/blender/dgv_lockers.py. Do not edit by hand.

#pragma once
#include "DgvMove.h"

namespace dgvlockers {

static UINT Body[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
const UINT NBody = 12;
static UINT SuitL[] = {12, 13, 14, 15, 16, 17, 24};
const UINT NSuitL = 7;
static UINT SuitR[] = {18, 19, 20, 21, 22, 23, 25};
const UINT NSuitR = 7;

const dgvmove::Move MOVE[] = {
	{"SuitR", "Open the suit locker", "Close the suit locker", SuitR, NSuitR, 1, {0.5460, 0.0000, 7.2600}, {0.0000, 1.0000, 0.0000}, 1.74533, 0.9, -1},
	{"SuitL", "Open the suit locker", "Close the suit locker", SuitL, NSuitL, 1, {-0.5460, 0.0000, 7.2600}, {0.0000, 1.0000, 0.0000}, -1.74533, 0.9, -1},
};
const int NMOVE = 2;

} // namespace dgvlockers
