// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The living module's inside (Meshes/DeltaGliderV/Payloads/living_module_in.msh): its parts' groups and where they turn, in
// the module's frame. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_payloads.py. Do not edit by hand.

#pragma once

namespace dgvliving {

static UINT Bedding[] = {0, 1};
const UINT NBedding = 2;
static UINT Body[] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 61};
const UINT NBody = 16;
static UINT BunkL[] = {17, 18, 19, 20, 21, 22, 23, 24, 62};
const UINT NBunkL = 9;
static UINT BunkR[] = {25, 26, 27, 28, 29, 30, 31, 32, 63};
const UINT NBunkR = 9;
static UINT Day[] = {33};
const UINT NDay = 1;
static UINT Emer[] = {34};
const UINT NEmer = 1;
static UINT ExtL[] = {35, 36, 37};
const UINT NExtL = 3;
static UINT ExtR[] = {38, 39, 40};
const UINT NExtR = 3;
static UINT Leg[] = {41, 42};
const UINT NLeg = 2;
static UINT Night[] = {43, 44};
const UINT NNight = 2;
static UINT Off[] = {45, 46};
const UINT NOff = 2;
static UINT Panel[] = {47};
const UINT NPanel = 1;
static UINT StrapsL[] = {48, 49};
const UINT NStrapsL = 2;
static UINT StrapsR[] = {50, 51};
const UINT NStrapsR = 2;
static UINT TableA[] = {52, 53, 54};
const UINT NTableA = 3;
static UINT TableB[] = {55, 56, 57};
const UINT NTableB = 3;
static UINT Things[] = {58, 59, 60};
const UINT NThings = 3;

// as modelled: beds down, table up. By day a bed stands up against the wall (90 degrees about z at BUNK_), a bench's second half is
// down (EXT_DOWN) and in (EXT_IN, to the right side's wall); by night the leg shortens (about LEG) and folds, leaf B turns over onto A, both hang down
const VECTOR3 BUNK_R = {0.8100, 0.2000, -1.4000}, BUNK_L = {-0.8100, 0.2000, -1.4000};
const VECTOR3 EXT_DOWN = {0, -0.125, 0}, EXT_IN = {0.175, 0, 0};
const VECTOR3 TABLE_A = {0.0000, -0.1090, -1.4040}, TABLE_B = {0.0000, -0.0940, -0.7100}, LEG = {0.0000, -0.1350, -0.3800};
const VECTOR3 KEY[3] = {{-0.7350, 0.3300, 0.5050}, {-0.6000, 0.3300, 0.5050}, {-0.4650, 0.3300, 0.5050}};     // the panel's keys: day or night, lamps, emergency lamps
const VECTOR3 EMER[2] = {{0.0000, 0.4300, -0.8000}, {0.0000, 0.4300, 0.5600}};     // the emergency lamps
const VECTOR3 ORIGIN = {-0.0000, 0.3100, 1.4000};     // of this frame in the ship, the module aboard
const UINT T_Screen = 6;     // (1-based)

} // namespace dgvliving
