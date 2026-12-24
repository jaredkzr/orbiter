// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The living module's inside (Meshes/DeltaGliderV/Payloads/living_module_in.msh): its parts' groups and where they turn, in
// the module's frame. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_payloads.py. Do not edit by hand.

#pragma once
#include "DgvMove.h"

namespace dgvliving {

static UINT BeddingL[] = {0, 1, 2, 3, 4, 5, 6, 253, 276};
const UINT NBeddingL = 9;
static UINT BeddingR[] = {7, 8, 9, 10, 11, 12, 13, 254, 277};
const UINT NBeddingR = 9;
static UINT BenchL1[] = {14, 15, 16, 17, 18, 19, 20, 21, 233, 263, 278};
const UINT NBenchL1 = 11;
static UINT BenchL2[] = {22, 23, 24, 25, 26, 27, 28, 29, 234, 264, 279};
const UINT NBenchL2 = 11;
static UINT BenchL3[] = {30, 31, 32, 33, 34, 35, 36, 37, 235, 265, 280};
const UINT NBenchL3 = 11;
static UINT BenchR1[] = {38, 39, 40, 41, 42, 43, 44, 45, 236, 266, 281};
const UINT NBenchR1 = 11;
static UINT BenchR2[] = {46, 47, 48, 49, 50, 51, 52, 53, 237, 267, 282};
const UINT NBenchR2 = 11;
static UINT BenchR3[] = {54, 55, 56, 57, 58, 59, 60, 61, 238, 268, 283};
const UINT NBenchR3 = 11;
static UINT Blob[] = {298};
const UINT NBlob = 1;
static UINT Body[] = {62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 239, 255, 269, 284, 300};
const UINT NBody = 37;
static UINT Book[] = {94, 95, 96, 97, 98, 285};
const UINT NBook = 6;
static UINT BunkL[] = {99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 240, 256, 270, 286};
const UINT NBunkL = 17;
static UINT BunkR[] = {112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 241, 257, 271, 287};
const UINT NBunkR = 17;
static UINT CupA[] = {125, 126, 127, 288};
const UINT NCupA = 4;
static UINT CupB[] = {128, 129, 130, 289};
const UINT NCupB = 4;
static UINT Day[] = {131};
const UINT NDay = 1;
static UINT Drawer1[] = {132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 242, 290};
const UINT NDrawer1 = 12;
static UINT Drawer2[] = {142, 143, 144, 145, 146, 147, 148, 243, 291};
const UINT NDrawer2 = 9;
static UINT Drawer3[] = {149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 244, 292};
const UINT NDrawer3 = 12;
static UINT Drawer4[] = {159, 160, 161, 162, 163, 164, 165, 245, 293};
const UINT NDrawer4 = 9;
static UINT Emer[] = {166};
const UINT NEmer = 1;
static UINT ExtL[] = {167, 168, 169};
const UINT NExtL = 3;
static UINT ExtR[] = {170, 171, 172};
const UINT NExtR = 3;
static UINT Leg[] = {173, 174, 175, 258};
const UINT NLeg = 4;
static UINT Night[] = {176};
const UINT NNight = 1;
static UINT Off[] = {177, 178};
const UINT NOff = 2;
static UINT Over1[] = {179, 180, 181, 182, 183, 184, 185, 186, 187, 246, 272, 294};
const UINT NOver1 = 12;
static UINT Over2[] = {188, 189, 190, 191, 192, 193, 194, 195, 196, 247, 273, 295};
const UINT NOver2 = 12;
static UINT Panel[] = {197};
const UINT NPanel = 1;
static UINT ReadL1[] = {198};
const UINT NReadL1 = 1;
static UINT ReadL2[] = {199};
const UINT NReadL2 = 1;
static UINT ReadR1[] = {200};
const UINT NReadR1 = 1;
static UINT ReadR2[] = {201};
const UINT NReadR2 = 1;
static UINT StrapsL[] = {202, 203};
const UINT NStrapsL = 2;
static UINT StrapsR[] = {204, 205};
const UINT NStrapsR = 2;
static UINT Stream[] = {299};
const UINT NStream = 1;
static UINT TableA[] = {206, 207, 208, 209, 210, 211, 248, 259};
const UINT NTableA = 8;
static UINT TableB[] = {212, 213, 214, 215, 216, 217, 249, 260, 296};
const UINT NTableB = 9;
static UINT Warmer[] = {218, 219, 220, 221, 250, 274, 297};
const UINT NWarmer = 7;
static UINT WcA[] = {222, 223, 224, 225, 251, 261};
const UINT NWcA = 6;
static UINT WcB[] = {226, 227, 228, 229, 230, 231, 232, 252, 262, 275};
const UINT NWcB = 10;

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
const UINT T_Screen = 14;     // (1-based)

} // namespace dgvliving
