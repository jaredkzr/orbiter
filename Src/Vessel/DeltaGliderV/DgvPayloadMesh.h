// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The living module's inside (Meshes/DeltaGliderV/Payloads/living_module_in.msh): its parts' groups and where they turn, in
// the module's frame. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_payloads.py. Do not edit by hand.

#pragma once
#include "DgvMove.h"

namespace dgvliving {

static UINT BeddingL[] = {0, 1, 2, 3, 4, 5};
const UINT NBeddingL = 6;
static UINT BeddingR[] = {6, 7, 8, 9, 10, 11};
const UINT NBeddingR = 6;
static UINT BenchL1[] = {12, 13, 14, 15, 170};
const UINT NBenchL1 = 5;
static UINT BenchL2[] = {16, 17, 18, 19, 171};
const UINT NBenchL2 = 5;
static UINT BenchL3[] = {20, 21, 22, 23, 172};
const UINT NBenchL3 = 5;
static UINT BenchR1[] = {24, 25, 26, 27, 173};
const UINT NBenchR1 = 5;
static UINT BenchR2[] = {28, 29, 30, 31, 174};
const UINT NBenchR2 = 5;
static UINT BenchR3[] = {32, 33, 34, 35, 175};
const UINT NBenchR3 = 5;
static UINT Blob[] = {36};
const UINT NBlob = 1;
static UINT Body[] = {37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 176, 183};
const UINT NBody = 27;
static UINT Book[] = {62, 63, 64};
const UINT NBook = 3;
static UINT BunkL[] = {65, 66, 67, 68, 69, 70, 71, 177};
const UINT NBunkL = 8;
static UINT BunkR[] = {72, 73, 74, 75, 76, 77, 78, 178};
const UINT NBunkR = 8;
static UINT CupA[] = {79, 80, 81, 82, 83};
const UINT NCupA = 5;
static UINT CupB[] = {84, 85, 86, 87};
const UINT NCupB = 4;
static UINT Day[] = {88};
const UINT NDay = 1;
static UINT Drawer1[] = {89, 90, 91, 92, 93, 94, 95, 96};
const UINT NDrawer1 = 8;
static UINT Drawer2[] = {97, 98, 99, 100, 101, 102, 103, 104};
const UINT NDrawer2 = 8;
static UINT Drawer3[] = {105, 106, 107, 108, 109, 110, 111, 112};
const UINT NDrawer3 = 8;
static UINT Drawer4[] = {113, 114, 115, 116, 117};
const UINT NDrawer4 = 5;
static UINT Emer[] = {118};
const UINT NEmer = 1;
static UINT ExtL[] = {119, 120, 121};
const UINT NExtL = 3;
static UINT ExtR[] = {122, 123, 124};
const UINT NExtR = 3;
static UINT Leg[] = {125, 126};
const UINT NLeg = 2;
static UINT Night[] = {127};
const UINT NNight = 1;
static UINT Off[] = {128, 129};
const UINT NOff = 2;
static UINT Over1[] = {130, 131, 132, 133, 179};
const UINT NOver1 = 5;
static UINT Over2[] = {134, 135, 136, 137, 180};
const UINT NOver2 = 5;
static UINT Panel[] = {138};
const UINT NPanel = 1;
static UINT ReadL1[] = {139};
const UINT NReadL1 = 1;
static UINT ReadL2[] = {140};
const UINT NReadL2 = 1;
static UINT ReadR1[] = {141};
const UINT NReadR1 = 1;
static UINT ReadR2[] = {142};
const UINT NReadR2 = 1;
static UINT StrapsL[] = {143, 144};
const UINT NStrapsL = 2;
static UINT StrapsR[] = {145, 146};
const UINT NStrapsR = 2;
static UINT Stream[] = {147};
const UINT NStream = 1;
static UINT TableA[] = {148, 149, 150, 151, 152};
const UINT NTableA = 5;
static UINT TableB[] = {153, 154, 155, 156, 157};
const UINT NTableB = 5;
static UINT Warmer[] = {158, 159, 160, 161, 181};
const UINT NWarmer = 5;
static UINT WcA[] = {162, 163, 164};
const UINT NWcA = 3;
static UINT WcB[] = {165, 166, 167, 168, 169, 182};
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
const VECTOR3 TAP = {0.7300, 0.0950, 1.2200};     // (the water comes out of it)
const VECTOR3 LOOSE_AT[3] = {{0.1700, -0.0550, -0.8800}, {-0.1600, -0.0550, -0.4200}, {-0.1250, -0.0860, -1.0100}}, LOOSE_UP[3] = {{-0.05, 0.34, 0.10}, {0.06, 0.42, -0.04}, {0.04, 0.30, 0.06}};     // cups A and B, the book: their middles, and where they float

// as modelled: beds down, table up. By day a bed stands up against the wall (90 degrees about z at BUNK_), a bench's second half is
// down (EXT_DOWN) and in (EXT_IN, to the right side's wall); by night the leg shortens (about LEG) and folds, leaf B turns over onto A, both hang down
const VECTOR3 BUNK_R = {0.8100, 0.2000, -1.4000}, BUNK_L = {-0.8100, 0.2000, -1.4000};
const VECTOR3 EXT_DOWN = {0, -0.125, 0}, EXT_IN = {0.175, 0, 0};
const VECTOR3 TABLE_A = {0.0000, -0.1090, -1.4040}, TABLE_B = {0.0000, -0.0940, -0.7100}, LEG = {0.0000, -0.1350, -0.3800};
const VECTOR3 KEY[3] = {{-0.7350, 0.3300, 0.5050}, {-0.6000, 0.3300, 0.5050}, {-0.4650, 0.3300, 0.5050}};     // the panel's keys: day or night, lamps, emergency lamps
const VECTOR3 EMER[2] = {{0.0000, 0.4300, -0.8000}, {0.0000, 0.4300, 0.5600}};     // the emergency lamps
const VECTOR3 ORIGIN = {-0.0000, 0.3100, 1.4000};     // of this frame in the ship, the module aboard
const UINT T_Screen = 7;     // (1-based)

} // namespace dgvliving
