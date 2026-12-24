// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The small things in the cabin and the rack on its bulkhead (Meshes/DeltaGliderV/loose_*.msh, dgvp_rack.msh). Written by
// Utils/VesselKit/DeltaGliderV/blender/dgv_loose.py. Do not edit by hand.

#pragma once
#include "Loose.h"

namespace dgvloose {

const unsigned LENS = 5;                  // (of loose_torch.msh: its glowing face)
const person::Vec BEAM = {0, 0, 0.060};    // where its light leaves it, along its z

// a thing: its balls and radius of gyration, how it bounces, where it is kept (its z up the wall, y out of it)
struct Kind { const char *id, *name; std::vector<person::Ball> shape; double gyr, bounce; person::Vec home; };
inline const std::vector<Kind> KIND = {
	{"pen", "pen", {{{0.0000, 0.0000, -0.0590}, 0.0056}, {{0.0000, 0.0000, -0.0397}, 0.0056}, {{0.0000, 0.0000, -0.0203}, 0.0056}, {{0.0000, 0.0000, -0.0010}, 0.0056}, {{0.0000, 0.0000, 0.0183}, 0.0056}, {{0.0000, 0.0000, 0.0377}, 0.0056}, {{0.0000, 0.0000, 0.0570}, 0.0056}}, 0.036, 0.30, {0.5050, 1.1940, 3.9270}},
	{"torch", "torch", {{{0.0000, 0.0000, -0.0500}, 0.0125}, {{0.0000, 0.0000, -0.0260}, 0.0125}, {{0.0000, 0.0000, -0.0020}, 0.0125}, {{0.0000, 0.0000, 0.0220}, 0.0130}, {{0.0000, 0.0000, 0.0440}, 0.0180}}, 0.036, 0.30, {0.5600, 1.1940, 3.9400}},
	{"tool", "multitool", {{{0.0075, 0.0000, -0.0480}, 0.0095}, {{0.0075, 0.0000, -0.0120}, 0.0095}, {{0.0075, 0.0000, 0.0240}, 0.0095}, {{-0.0075, 0.0000, -0.0480}, 0.0095}, {{-0.0075, 0.0000, -0.0120}, 0.0095}, {{-0.0075, 0.0000, 0.0240}, 0.0095}, {{0.0000, 0.0000, 0.0580}, 0.0065}}, 0.037, 0.30, {0.6250, 1.1940, 3.9315}},
	{"tape", "tape", {{{0.0400, 0.0000, 0.0000}, 0.0120}, {{0.0283, 0.0000, 0.0283}, 0.0120}, {{0.0000, 0.0000, 0.0400}, 0.0120}, {{-0.0283, 0.0000, 0.0283}, 0.0120}, {{-0.0400, 0.0000, 0.0000}, 0.0120}, {{-0.0283, 0.0000, -0.0283}, 0.0120}, {{-0.0000, 0.0000, -0.0400}, 0.0120}, {{0.0283, 0.0000, -0.0283}, 0.0120}}, 0.038, 0.25, {0.7010, 1.1820, 3.9340}},
	{"drink", "drink", {{{0.0240, 0.0000, -0.0560}, 0.0125}, {{0.0240, 0.0000, -0.0120}, 0.0125}, {{0.0240, 0.0000, 0.0320}, 0.0125}, {{-0.0240, 0.0000, -0.0560}, 0.0125}, {{-0.0240, 0.0000, -0.0120}, 0.0125}, {{-0.0240, 0.0000, 0.0320}, 0.0125}, {{0.0000, 0.0040, 0.0740}, 0.0060}}, 0.040, 0.18, {0.7850, 1.1940, 3.9360}},
};

const unsigned RACK_GROUPS = 11;
const unsigned LAMP[2] = {7, 8}, SHUT[2] = {9, 10}, DEAD[2] = {5, 6};      // (of the rack: the pod's lamps lit, its outlets shut, its lamps out; left, right)
const person::Vec LAMP_AT[2] = {{-0.1500, 1.5205, 5.7910}, {0.1500, 1.5205, 5.7910}}, VENT_AT[2] = {{-0.1500, 1.4843, 5.9054}, {0.1500, 1.4843, 5.9054}}, POD_DOWN = {0.0000, -0.9536, -0.3011};
const person::Vec HOOK = {0.3000, 1.3615, 6.2432};       // the mascot hangs from here
const double CORD = 0.035;                 // [m] its cord (loose_cord.msh: from 0 down)

} // namespace dgvloose
