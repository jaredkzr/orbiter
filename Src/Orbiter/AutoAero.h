// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Aerodynamics from a vessel's shape (a prototype: see
// out/vessel-format/impl-aero/LOG.md for how it compares with the stock
// vessels' hand-tuned airfoils).
//
// From the triangles of the external meshes (vessel frame, origin at the
// centre of gravity):
//   - the silhouettes along x, y and z (rasterised): cross sections;
//   - the wetted area by Cauchy's formula (4 x the mean silhouette over 13
//     directions: interior faces do not count);
//   - the planform (silhouette along y) and the side view (along x) as thin
//     flat wings in a vortex lattice: their lift slope and aerodynamic centre;
//   - two flat-plate airfoils from those (vertical: the planform; horizontal:
//     the side view): lift slope and reference point from the lattice, the
//     stall from the aspect ratio, profile drag from the wetted area
//     (Raymer's equivalent skin friction), the centre of pressure moving to
//     mid-chord in separated flow, wave drag from the frontal area;
//   - rotational damping (Orbiter's SetRotDrag) from the lift of each part of
//     the silhouettes turning about the centre of gravity, at a reference
//     speed.
//
// No dependencies on the rest of the core but the vector maths.
// =======================================================================

#ifndef __AUTOAERO_H
#define __AUTOAERO_H

#include "Vecmat.h"
#include "OrbiterAPI.h"
#include <vector>

namespace aero {

struct AutoWing {
	Vector ref;                 // reference point [m]: the aerodynamic centre, or aft of the CG by the stable margin
	Vector ac;                  // the lattice's aerodynamic centre [m]
	double c = 0.0;             // mean aerodynamic chord [m]
	double S = 0.0;             // area (the silhouette's) [m^2]
	double A = 0.0;             // aspect ratio (span^2 / S)
	double span = 0.0;          // [m]
	double liftSlope = 0.0;     // the lattice's lift slope [1/rad]
	AIRFOILFLATPLATE model;     // the airfoil's model
};

struct AutoAeroResult {
	AutoWing wing;              // LIFT_VERTICAL: the planform
	AutoWing fin;               // LIFT_HORIZONTAL: the side view
	Vector cs;                  // silhouette areas along x, y, z [m^2] (SetCrossSections)
	Vector rotdrag;             // rotational damping (SetRotDrag)
	double wetted = 0.0;        // wetted area [m^2]
	double base = 0.0;          // base area (aft-facing, blunt) [m^2]
	Vector bbmin, bbmax;        // bounds of the shape [m]
};

struct AutoAeroOptions {
	double cellsPerSpan = 200;  // raster resolution: cells across the largest extent
	double cfe = 0.0040;        // equivalent skin friction (Raymer: 0.003 transports .. 0.0055 bombers)
	double vref = 150.0;        // reference airspeed of the rotational damping [m/s]
	double waveFrontal = 0.2;   // peak wave drag area per frontal area
	double cbase = 0.15;        // base drag area per base area (subsonic base pressure, Hoerner)
	double stableMargin = 0.03; // reference points at least this far aft of the CG [mean chords] (< 0: at the aerodynamic centre, wherever it is)
	int strips = 24, chordPanels = 8; // the lattice
};

/// tri: 3 vertices per triangle, vessel frame; nrm: an outward normal per
/// triangle (NULL: no base drag). false if there is no shape.
bool ComputeAutoAero (const std::vector<Vector> &tri, const std::vector<Vector> *nrm, const AutoAeroOptions &opt, AutoAeroResult *res);

/// A thin flat wing in a vortex lattice (planform in the plane of span
/// coordinate s and chord coordinate t, t increasing forward, the flow from
/// +t): for each spanwise strip [s0, s1] its leading and trailing edge.
/// Returns the lift slope [1/rad] (per the strips' area) and the
/// aerodynamic centre's t.
struct Strip { double s0, s1, le, te; };
void VortexLattice (const std::vector<Strip> &strips, int chordPanels, double *liftSlope, double *tac, double *area);

} // namespace aero

#endif // !__AUTOAERO_H
