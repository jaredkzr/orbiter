// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The cabin's fittings (Meshes/DeltaGliderV/dgvp_shades.msh, dgvp_fit.msh, dgvp_knee.msh): shades, visors, the seat's panel, the
// kneeboard. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_fittings.py. Do not edit by hand.

#pragma once
#include "Orbitersdk.h"

namespace dgvfit {

// a shade, drawn down as modelled: its cloth, its bar (two groups); its corners in the plane of its pane (top left, top right, bottom
// left, bottom right, seen from inside) and the way in
struct Shade { const char *id; UINT cloth, bar[2]; VECTOR3 at[4], in; };
const Shade SHADE[] = {
	{"L0", 5, {6, 7}, {{-1.2653, 1.1728, 3.9516}, {-1.1898, 1.1315, 4.5520}, {-1.3460, 0.9249, 4.2806}, {-1.2700, 0.8847, 4.8807}}, {0.8702, -0.4718, -0.1418}},
	{"L1", 8, {9, 10}, {{-1.1551, 1.1642, 4.7546}, {-1.0458, 1.1119, 5.3482}, {-1.2056, 0.9051, 5.0799}, {-1.0966, 0.8518, 5.6742}}, {0.8836, -0.4233, -0.2000}},
	{"L2", 11, {12, 13}, {{-0.8598, 1.1557, 5.9321}, {-0.4674, 1.2584, 6.4092}, {-0.8685, 0.8846, 6.3592}, {-0.4943, 0.9143, 6.9256}}, {0.6518, -0.6462, -0.3969}},
	{"M", 14, {15, 16}, {{-0.4085, 1.2702, 6.4332}, {0.4085, 1.2702, 6.4332}, {-0.4345, 0.9168, 6.9638}, {0.4345, 0.9168, 6.9638}}, {0.0000, -0.8323, -0.5543}},
	{"R2", 23, {24, 25}, {{0.4674, 1.2584, 6.4092}, {0.8598, 1.1557, 5.9321}, {0.4943, 0.9143, 6.9256}, {0.8685, 0.8846, 6.3592}}, {-0.6518, -0.6462, -0.3969}},
	{"R1", 20, {21, 22}, {{1.0458, 1.1119, 5.3482}, {1.1551, 1.1642, 4.7546}, {1.0966, 0.8518, 5.6742}, {1.2056, 0.9051, 5.0799}}, {-0.8836, -0.4233, -0.2000}},
	{"R0", 17, {18, 19}, {{1.1898, 1.1315, 4.5520}, {1.2653, 1.1728, 3.9516}, {1.2700, 0.8847, 4.8807}, {1.3460, 0.9249, 4.2806}}, {-0.8702, -0.4718, -0.1418}},
};
const int NSHADE = 7;
const double SHADE_IN = 0.0300;     // [m] the cloth inside the pane

static UINT VisorL[] = {9, 10, 11, 19, 21, 12};
const UINT NVisorL = 6;
static UINT VisorR[] = {13, 14, 15, 20, 22, 16};
const UINT NVisorR = 6;
static UINT Rockslide[] = {7, 8};
const UINT NRockslide = 2;
static UINT Rockheight[] = {3, 4};
const UINT NRockheight = 2;
static UINT Rockrecline[] = {5, 6};
const UINT NRockrecline = 2;
static UINT Rest[] = {2};
const UINT NRest = 1;
// the visors: stowed along the ceiling as modelled; they turn down about the x axis through VISOR_HINGE
const VECTOR3 VISOR_HINGE = {0.0000, 1.2920, 6.3020}, VISOR_STOWED = {0.0000, 0.5593, -0.8290};
const double VISOR_TURN = -2.1643, VISOR_X0 = 0.006, VISOR_X1 = 0.246, VISOR_H = 0.170;     // [rad] until it hangs straight down; across (the right one), deep [m]

// the seat's panel: its middle, the ways right, up and out; the rockers' middles along the first (slide, height, recline), each a half up
// and a half down; the button that puts the seat back
const VECTOR3 PANEL = {0.5666, 0.5901, 6.3482}, PANEL_X = {0.8299, -0.4937, -0.2598}, PANEL_Y = {0.5519, 0.7947, 0.2528}, PANEL_Z = {-0.0816, 0.3532, -0.9320};
const double ROCKER_X[3] = {-0.0340, 0.0000, 0.0340}, ROCKER_W = 0.0190, ROCKER_H = 0.0340, REST_Y = -0.0355;

// the kneeboard: its page (a texture of its own), size and middle; the board; where its arm holds it; the length of the arm's two links
const UINT KNEE_PAGE = 7, KNEE_TEX = 6;
const double KNEE_W = 0.1600, KNEE_H = 0.2220, KNEE_Y = -0.0080, KNEE_BW = 0.1820, KNEE_BH = 0.2580, KNEE_BACK = 0.0245, KNEE_LINK = 0.2550;

} // namespace dgvfit
