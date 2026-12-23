// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The living module's inside (Meshes/DeltaGliderV/Payloads/living_module_in.msh): its parts' groups and where they turn, in
// the module's frame. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_payloads.py. Do not edit by hand.

#pragma once
#include "DgvMove.h"

namespace dgvliving {

static UINT BeddingL[] = {0, 1};
const UINT NBeddingL = 2;
static UINT BeddingR[] = {2, 3};
const UINT NBeddingR = 2;
static UINT BenchL1[] = {4, 5, 6, 137};
const UINT NBenchL1 = 4;
static UINT BenchL2[] = {7, 8, 9, 138};
const UINT NBenchL2 = 4;
static UINT BenchL3[] = {10, 11, 12, 139};
const UINT NBenchL3 = 4;
static UINT BenchR1[] = {13, 14, 15, 140};
const UINT NBenchR1 = 4;
static UINT BenchR2[] = {16, 17, 18, 141};
const UINT NBenchR2 = 4;
static UINT BenchR3[] = {19, 20, 21, 142};
const UINT NBenchR3 = 4;
static UINT Blob[] = {22};
const UINT NBlob = 1;
static UINT Body[] = {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 143};
const UINT NBody = 23;
static UINT Book[] = {45, 46};
const UINT NBook = 2;
static UINT BunkL[] = {47, 48, 49, 50, 51, 52, 53, 54, 144};
const UINT NBunkL = 9;
static UINT BunkR[] = {55, 56, 57, 58, 59, 60, 61, 62, 145};
const UINT NBunkR = 9;
static UINT CupA[] = {63};
const UINT NCupA = 1;
static UINT CupB[] = {64};
const UINT NCupB = 1;
static UINT Day[] = {65};
const UINT NDay = 1;
static UINT Drawer1[] = {66, 67, 68, 69, 70, 71, 72};
const UINT NDrawer1 = 7;
static UINT Drawer2[] = {73, 74, 75, 76, 77, 78, 79};
const UINT NDrawer2 = 7;
static UINT Drawer3[] = {80, 81, 82, 83, 84, 85, 86};
const UINT NDrawer3 = 7;
static UINT Drawer4[] = {87, 88, 89, 90};
const UINT NDrawer4 = 4;
static UINT Emer[] = {91};
const UINT NEmer = 1;
static UINT ExtL[] = {92, 93, 94};
const UINT NExtL = 3;
static UINT ExtR[] = {95, 96, 97};
const UINT NExtR = 3;
static UINT Leg[] = {98, 99};
const UINT NLeg = 2;
static UINT Night[] = {100};
const UINT NNight = 1;
static UINT Off[] = {101, 102};
const UINT NOff = 2;
static UINT Over1[] = {103, 104, 105, 146};
const UINT NOver1 = 4;
static UINT Over2[] = {106, 107, 108, 147};
const UINT NOver2 = 4;
static UINT Panel[] = {109};
const UINT NPanel = 1;
static UINT ReadL1[] = {110};
const UINT NReadL1 = 1;
static UINT ReadL2[] = {111};
const UINT NReadL2 = 1;
static UINT ReadR1[] = {112};
const UINT NReadR1 = 1;
static UINT ReadR2[] = {113};
const UINT NReadR2 = 1;
static UINT StrapsL[] = {114, 115};
const UINT NStrapsL = 2;
static UINT StrapsR[] = {116, 117};
const UINT NStrapsR = 2;
static UINT Stream[] = {118};
const UINT NStream = 1;
static UINT TableA[] = {119, 120, 121};
const UINT NTableA = 3;
static UINT TableB[] = {122, 123, 124};
const UINT NTableB = 3;
static UINT Warmer[] = {125, 126, 127, 128, 148};
const UINT NWarmer = 5;
static UINT WcA[] = {129, 130, 131};
const UINT NWcA = 3;
static UINT WcB[] = {132, 133, 134, 135, 136, 149};
const UINT NWcB = 6;

// what a hand opens (DgvMove.h)
const dgvmove::Move MOVE[] = {
	{"BenchR1", "Open the locker", "Close the locker", BenchR1, NBenchR1, 1, {0.4680, -0.7325, -1.0867}, {0.0000, 0.0000, 1.0000}, 1.46608, 0.7, -1},
	{"BenchR2", "Open the locker", "Close the locker", BenchR2, NBenchR2, 1, {0.4680, -0.7325, -0.4400}, {0.0000, 0.0000, 1.0000}, 1.46608, 0.7, -1},
	{"BenchR3", "Open the locker", "Close the locker", BenchR3, NBenchR3, 1, {0.4680, -0.7325, 0.2067}, {0.0000, 0.0000, 1.0000}, 1.46608, 0.7, -1},
	{"BenchL1", "Open the locker", "Close the locker", BenchL1, NBenchL1, 1, {-0.4680, -0.7325, -1.0867}, {0.0000, 0.0000, -1.0000}, 1.46608, 0.7, -1},
	{"BenchL2", "Open the locker", "Close the locker", BenchL2, NBenchL2, 1, {-0.4680, -0.7325, -0.4400}, {0.0000, 0.0000, -1.0000}, 1.46608, 0.7, -1},
	{"BenchL3", "Open the locker", "Close the locker", BenchL3, NBenchL3, 1, {-0.4680, -0.7325, 0.2067}, {0.0000, 0.0000, -1.0000}, 1.46608, 0.7, -1},
	{"WcA", "Open the washroom", "Close the washroom", WcA, NWcA, 1, {-0.3540, -0.3100, 1.3065}, {0.0000, 1.0000, 0.0000}, -1.41372, 1.2, -1},
	{"WcB", "", "", WcB, NWcB, 1, {-0.3740, -0.3100, 0.9950}, {0.0000, 1.0000, 0.0000}, 2.82743, 1.2, 6},
	{"Drawer1", "Open the drawer", "Close the drawer", Drawer1, NDrawer1, 0, {0.0000, -0.3100, -1.4000}, {-1.0000, 0.0000, 0.0000}, 0.32000, 0.6, -1},
	{"Drawer2", "Open the drawer", "Close the drawer", Drawer2, NDrawer2, 0, {0.0000, -0.3100, -1.4000}, {-1.0000, 0.0000, 0.0000}, 0.32000, 0.6, -1},
	{"Drawer3", "Open the drawer", "Close the drawer", Drawer3, NDrawer3, 0, {0.0000, -0.3100, -1.4000}, {-1.0000, 0.0000, 0.0000}, 0.32000, 0.6, -1},
	{"Drawer4", "Open the drawer", "Close the drawer", Drawer4, NDrawer4, 0, {0.0000, -0.3100, -1.4000}, {-1.0000, 0.0000, 0.0000}, 0.32000, 0.6, -1},
	{"Warmer", "Open the food warmer", "Close the food warmer", Warmer, NWarmer, 1, {0.3980, -0.7180, -1.4000}, {0.0000, 0.0000, 1.0000}, 1.50098, 0.8, -1},
	{"Over1", "Open the locker", "Close the locker", Over1, NOver1, 1, {0.5890, -0.3100, 0.5440}, {0.0000, 1.0000, 0.0000}, -1.67552, 0.8, -1},
	{"Over2", "Open the locker", "Close the locker", Over2, NOver2, 1, {0.5890, -0.3100, 0.9720}, {0.0000, 1.0000, 0.0000}, -1.67552, 0.8, -1},
};
const int NMOVE = 15;
const struct { VECTOR3 at, dir; } READ[4] = {{{0.8044, 0.7032, -0.7800}, {-0.4819, -0.8762, 0.0000}}, {{0.8044, 0.7032, -0.1200}, {-0.4819, -0.8762, 0.0000}}, {{-0.8044, 0.7032, -0.7800}, {0.4819, -0.8762, 0.0000}}, {{-0.8044, 0.7032, -0.1200}, {0.4819, -0.8762, 0.0000}}};     // the reading lamps: R1, R2, L1, L2
const VECTOR3 TAP = {0.7220, 0.0920, 1.1900};     // (the water comes out of it)
const VECTOR3 LOOSE_AT[3] = {{0.1700, -0.0550, -0.8800}, {-0.1600, -0.0550, -0.4200}, {-0.1250, -0.0860, -1.0100}}, LOOSE_UP[3] = {{-0.05, 0.34, 0.10}, {0.06, 0.42, -0.04}, {0.04, 0.30, 0.06}};     // cups A and B, the book: their middles, and where they float

// as modelled: beds down, table up. By day a bed stands up against the wall (90 degrees about z at BUNK_), a bench's second half is
// down (EXT_DOWN) and in (EXT_IN, to the right side's wall); by night the leg shortens (about LEG) and folds, leaf B turns over onto A, both hang down
const VECTOR3 BUNK_R = {0.8100, 0.2000, -1.4000}, BUNK_L = {-0.8100, 0.2000, -1.4000};
const VECTOR3 EXT_DOWN = {0, -0.125, 0}, EXT_IN = {0.175, 0, 0};
const VECTOR3 TABLE_A = {0.0000, -0.1090, -1.4040}, TABLE_B = {0.0000, -0.0940, -0.7100}, LEG = {0.0000, -0.1350, -0.3800};
const VECTOR3 KEY[3] = {{-0.7350, 0.3300, 0.5050}, {-0.6000, 0.3300, 0.5050}, {-0.4650, 0.3300, 0.5050}};     // the panel's keys: day or night, lamps, emergency lamps
const VECTOR3 EMER[2] = {{0.0000, 0.4300, -0.8000}, {0.0000, 0.4300, 0.5600}};     // the emergency lamps
const VECTOR3 ORIGIN = {-0.0000, 0.3100, 1.4000};     // of this frame in the ship, the module aboard
const UINT T_Screen = 8;     // (1-based)

} // namespace dgvliving
