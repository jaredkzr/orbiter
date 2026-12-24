// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The cabin's fuse and access panels, mask boxes and the extinguisher's bracket (Meshes/DeltaGliderV/dgvp_safety.msh, the living
// module's panel: dgvp_safety_mod.msh), in the vessel's frame. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_safety.py. Do not edit by hand.

#pragma once
#include "DgvMove.h"
#include "Loose.h"

namespace dgvsafety {

static UINT Body[] = {14, 15, 16, 17, 18, 19, 20, 21, 22, 66}, BodyMod[] = {4, 5, 6, 7, 8, 9, 10, 11, 12};
const UINT NBody = sizeof Body / sizeof *Body, NBodyMod = sizeof BodyMod / sizeof *BodyMod;
static UINT Access1[] = {0, 1, 2, 3, 64};
static UINT Access2[] = {4, 5, 6, 7, 65};
static UINT MasksL[] = {50, 51, 52, 68};
static UINT MasksR[] = {53, 54, 55, 69};
static UINT MaskP[] = {47, 48, 49, 67};
static UINT Access3[] = {0, 1, 2, 3, 13};

// what opens (DgvMove.h); the last: in the living module
const dgvmove::Move MOVE[] = {
	{"Access1", "Open the access panel", "Close the access panel", Access1, sizeof Access1 / sizeof *Access1, 1, {0.2140, 1.4350, 3.9520}, {0.0000, 1.0000, 0.0000}, 2.05949, 0.80, -1},
	{"Access2", "Open the access panel", "Close the access panel", Access2, sizeof Access2 / sizeof *Access2, 1, {-1.0540, 1.0200, 3.9470}, {0.0000, 1.0000, 0.0000}, -2.05949, 0.80, -1},
	{"MasksL", "Let the oxygen masks down", "Stow the oxygen masks", MasksL, sizeof MasksL / sizeof *MasksL, 1, {-0.1800, 1.6220, 4.5500}, {0.0000, 0.0000, 1.0000}, -1.83260, 0.35, -1},
	{"MasksR", "Let the oxygen masks down", "Stow the oxygen masks", MasksR, sizeof MasksR / sizeof *MasksR, 1, {0.1800, 1.6220, 4.5500}, {0.0000, 0.0000, 1.0000}, 1.83260, 0.35, -1},
	{"MaskP", "Let the oxygen mask down", "Stow the oxygen mask", MaskP, sizeof MaskP / sizeof *MaskP, 1, {-0.3000, 1.3040, 6.2772}, {-1.0000, -0.0000, -0.0000}, 1.83260, 0.35, -1},
	{"Access3", "Open the access panel", "Close the access panel", Access3, sizeof Access3 / sizeof *Access3, 1, {0.1690, 0.3850, 0.0180}, {0.0000, 1.0000, 0.0000}, 2.05949, 0.80, -1},
};
enum { ACCESS1, ACCESS2, MASKSL, MASKSR, MASKP, ACCESS3, NMOVE };

// the fuse panel: each fuse, its lamp green, red, dark; the spares
const int NFUSE = 6, NSPARE = 4;
inline const std::vector<unsigned> FUSE[6] = {{29, 30}, {31, 32}, {33, 34}, {35, 36}, {37, 38}, {39, 40}};
inline const std::vector<unsigned> GOOD[6] = {{41}, {42}, {43}, {44}, {45}, {46}};
inline const std::vector<unsigned> BAD[6] = {{8}, {9}, {10}, {11}, {12}, {13}};
inline const std::vector<unsigned> DARK[6] = {{23}, {24}, {25}, {26}, {27}, {28}};
inline const std::vector<unsigned> SPARE[4] = {{56, 57}, {58, 59}, {60, 61}, {62, 63}};
const person::Vec FUSE_AT[NFUSE] = {{0.1700, 1.4430, 3.9255}, {0.1230, 1.4430, 3.9255}, {0.0760, 1.4430, 3.9255}, {0.0290, 1.4430, 3.9255}, {-0.0180, 1.4430, 3.9255}, {-0.0650, 1.4430, 3.9255}};

// the louvres of the three access panels: where smoke comes out
const person::Vec VENT[3] = {{0.0086, 1.3940, 3.9608}, {-0.9666, 0.9680, 3.9558}, {0.0068, 0.3490, 0.0268}};

// the masks: four over the passengers, the pilot's; they hang from here, by their own point
const int NMASK = 5;
const person::Vec MASK_HOOK[NMASK] = {{-0.0950, 1.6360, 4.6100}, {-0.0950, 1.6360, 4.4900}, {0.0950, 1.6360, 4.6100}, {0.0950, 1.6360, 4.4900}, {-0.3000, 1.3486, 6.2347}}, MASK_EYE = {0.0000, 0.0620, 0.0040};
inline const std::vector<person::Ball> MASK_SHAPE = {{{0.0000, 0.0000, 0.0000}, 0.0440}, {{0.0000, -0.0980, 0.0340}, 0.0260}, {{0.0000, -0.0600, 0.0360}, 0.0140}};
const double MASK_GYR = 0.050, MASK_BOUNCE = 0.18, HOSE_R = 0.0032;
const int HOSE_RINGS = 17;

// dgvp_smoke.msh: groups and how many quads; a vertex x = -1.75 + 0.125 i, y > 0: right, z > 0: down
const unsigned G_SMOKE = 2, G_MIST = 1, G_FLAME = 0;
const int NQ[3] = {28, 24, 4};

} // namespace dgvsafety
