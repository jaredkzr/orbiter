// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [shapes] The shape generators (design 5, section 3; milestone M4a):
// hull shapes made in code from a handful of parameters, to sit beside the
// authored parts of the kit as one ship (2.3.8).
//
// Five primitives:
// - loft: a fuselage, lifting body, nacelle or nose section: superellipse
//   cross-sections along a straight spine (z), skinned with a monotone
//   spline (no overshoot between sections); ends: point, flat bulkhead,
//   open, or fitted to a kit diameter ("ring"). [v2] Or freeform sections:
//   points around the outline (mirrored by default), the same number on
//   every section, resampled by a curve that keeps sharp points as corners
//   (design 19, section 11; generator version 2);
// - panel: a wing, tail, canard or fin: one or more trapezoid panels
//   (root chord; per panel span, tip chord, sweep, dihedral, twist),
//   a section family (symmetric, cambered, wedge, flat), blunt or sharp
//   leading edge, control surface cuts (span range, chord fraction);
// - revolution: a nose cone, tank, adapter, skirt or shroud: a profile
//   turned about z (cone, ogive, parabola, sphere cap, two-cone, a drawn
//   curve), hollow or closed;
// - fairing: a body of revolution split in 2 or 3 petals (one mesh, the
//   petals are turned copies);
// - plate: a plate, box or beam with chamfered edges.
//
// What comes out (the same parameters give the same of each, to the byte):
// - the mesh (.msh text), skinned from the kit's eight shared materials at
//   its texel density (512 per metre: kitdefs.py), tinted from the kit's
//   palette, in zones (a loft's belly and nose, a wing's lower side and
//   leading edge, bands);
// - ends fitted to a kit diameter finished with the kit's standard joint
//   ring (Parts/Stock/rings.json: the same profile, the same number of
//   sides, the same bolt row), so a generated hull meets an authored part
//   as two kit parts meet;
// - convex hulls (collision, water, structure) with no decomposition: each
//   piece of skin between two rings of the mesh close enough to straight
//   is one convex hull;
// - volume and area (from the closed skin), mass (area x the build's
//   areal mass + frames + fittings), CG and inertia (from the shell);
// - nodes (stack nodes at the ends, mount nodes on a flat bulkhead, a
//   wing root or a plate's faces), control surfaces and a wing's planform
//   figures (M4b's aerodynamics).
// Baked on Save into the ship's folder (Vessels/<Class>/gen/<kind>-<hash>.msh)
// and from then on an ordinary part; the part's editor key
// kit: {shape, params} holds the parameters it was made from.
//
// Pure: no Orbiter dependency (unit tested: Tests/Shapes.Gen.cpp). The
// rules and parameters are in Doc/PartKit.md ("Shapes").
// =======================================================================

#ifndef __SHAPEGEN_H
#define __SHAPEGEN_H

#include "nlohmann/json.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace shapegen {

	using json = nlohmann::ordered_json;
	using Vec3 = std::array<double, 3>;

	/// The generators' version: part of every mesh's name (a changed generator makes new names).
	/// [v2] Version 2 (design 19) adds freeform loft sections (points); parameters without them are
	/// made as version 1, to the byte, under their version 1 names (VersionOf)
	constexpr int VERSION = 2;
	/// [v2] The points per half a superellipse section is turned into by default (SectionToPoints)
	constexpr int POINTS_PER_HALF = 16;

	// ---- the kit's shared values (Utils/PartKit/kitdefs.py, Parts/Stock/rings.json) -----------

	constexpr double TILE = 2.0;          ///< a shared material's tile [m]
	constexpr double TEXELS = 1024.0;     ///< its pixels across
	constexpr double DENSITY = TEXELS / TILE; ///< texels per metre
	extern const double LADDER[7];        ///< the kit's diameters [m]
	bool OnLadder (double diameter);
	int Sides (double diameter);          ///< a round part's number of sides at that diameter
	struct RingPoint { double dr, dz; };
	extern const RingPoint RING_PROFILE[6]; ///< the standard joint ring's section (dr out from the skin line, dz back from the joint plane)
	constexpr double RING_BOLT_DZ = 0.022;  ///< its bolt row, from the joint plane
	constexpr double RING_LIP = 0.070;      ///< where the ring meets the skin, from the joint plane
	constexpr double RING_FLANGE = 0.025;   ///< the flange's inner face, from the joint plane

	/// The shared materials' short names (the texture is Kit\Stock\kit_<finish>.dds)
	extern const char *const FINISHES[8];
	/// The tint palette (as the authored looks use): name, colour
	struct Tint { const char *name; double rgb[3]; };
	extern const Tint PALETTE[10];
	/// Areal masses of the builds [kg/m^2]: light alloy, with tiles, heavy
	struct Build { const char *name; double areal; };
	extern const Build BUILDS[3];

	// ---- the mesh --------------------------------------------------------------------------

	struct Vertex { Vec3 p, n; double u, v; };
	struct Material { std::string name, texture; Vec3 rgb; };  // texture: Kit\Stock\kit_<finish>.dds
	struct Group {
		std::string label;
		int material = 0;
		unsigned flag = 0;                       // MESHGRP flags (0x100: no collision, thin detail)
		std::vector<Vertex> vtx;
		std::vector<std::array<int, 3>> tri;     // (b - a) x (c - a) points out of the solid
	};
	struct Mesh {
		std::vector<Material> materials;
		std::vector<Group> groups;
		std::string Text () const;               ///< the .msh file (MSHX1, as Utils/BlenderMsh writes it)
		size_t Triangles () const;
		const Group *Find (const std::string &label) const;
	};

	// ---- what a shape gives -------------------------------------------------------------------

	struct Node {
		std::string id, kind;                    // kind: stack | mount
		Vec3 pos{}, dir{ 0, 0, 1 }, up{ 0, 1, 0 };
		double size = 0;                         // [m] a stack node's diameter (on the ladder when fitted)
	};
	/// A control surface cut in a panel: its mesh group and hinge line (the part's frame)
	struct Control {
		std::string id, group;
		Vec3 hinge0{}, hinge1{};
		double area = 0;                         // [m^2] its planform
	};
	/// A panel's planform figures (one side)
	struct Planform {
		double area = 0;                         // [m^2] exposed planform (the inset not counted)
		double span = 0;                         // [m] root to tip
		double mac = 0;                          // [m] mean aerodynamic chord
		double aspect = 0;                       // span^2 / area (one side; a mirrored pair has twice this)
		double sweep = 0;                        // [deg] quarter-chord sweep (area-weighted)
		Vec3 cp{};                               // the quarter chord of the mean chord (the part's frame)
		Vec3 centroid{};                         // [r19] (accfix C) a lifting body's: its planform area's centroid (the part's frame; z the one read)
		Vec3 normal{ 0, 1, 0 };                  // its lift direction (the part's frame)
	};

	struct Result {
		std::string kind;                        // loft | panel | revolution | fairing | plate
		json params;                             // canonical: every parameter, defaults filled, rounded
		std::string hash;                        // 8 hex digits of the canonical parameters and VERSION
		Mesh mesh;
		std::vector<std::vector<Vec3>> hulls;    // convex point sets (the part's frame)
		std::vector<Node> nodes;
		double area = 0;                         // [m^2] the skin's area (fittings not counted)
		double volume = 0;                       // [m^3] enclosed (open ends closed flat)
		double mass = 0;                         // [kg]
		Vec3 cg{};                               // the part's frame
		Vec3 inertia{};                          // [m^2] principal moments per unit mass about the CG, the part's axes
		std::string massRule;                    // how the mass was made, in words
		std::vector<Control> controls;
		std::optional<Planform> planform;
		std::vector<std::array<double, 2>> areaAlong; // [shape-edit] loft, revolution: (z, the envelope's cross-section area) at each ring
		int copies = 1;                          // fairing: the petals (the mesh is one; petal k is turned k * 360 / copies about z)
		int version = 1;                         // [v2] the generator version that made it (VersionOf the parameters)
		// [regions] (design 19) inside regions of a loft or a body of revolution, and a lifting body's planform
		std::optional<std::array<double, 2>> cabin; // (z0, z1): the cabin's stations ("cabin": {from, to})
		struct Solid { double z0, z1, volume; };     // a solid motor's stations and the envelope's volume between them [m^3]
		std::optional<Solid> solid;                  // ("solid": {from, to, burn})
		std::optional<Planform> body;                // a loft flagged "liftingBody": its top-view planform

		std::string MeshName () const { return "gen/" + kind + "-" + hash; }
	};

	/// The primitives' names
	extern const char *const KINDS[5];
	bool IsKind (const std::string &kind);

	/// The parameters with their defaults filled in, checked and rounded (lengths to 0.1 mm,
	/// angles to 0.01 deg). False: err says what is wrong.
	bool Canonical (const std::string &kind, const json &params, json &out, std::string *err = nullptr);
	/// Make a shape. False: err says why (bad parameters). [v2] version: the newest generator to use;
	/// a shape is made as VersionOf its parameters (1 unless a loft has points sections), refused if
	/// that is newer than version
	bool Generate (const std::string &kind, const json &params, Result &r, std::string *err = nullptr, int version = VERSION);
	/// The 8-hex-digit name hash of canonical parameters (and the version they are made as)
	std::string Hash (const std::string &kind, const json &canonical);
	/// [v2] The generator version parameters are made as: 2 for a loft with points sections, else 1
	int VersionOf (const std::string &kind, const json &params);

	/// A primitive's starters (the bin offers them): ids and titles, the first the default; [r19] after the M4a
	/// starters design 19's airframe templates ("dg_body", "Fuselage: DG lifting body"; the bin's Airframe group)
	std::vector<std::pair<std::string, std::string>> Starters (const std::string &kind);
	/// A starter's parameters (null: no such starter)
	json Starter (const std::string &kind, const std::string &id);

	/// [shapeops19] A wing section's half thickness yt and camber yc at x (0 the leading edge .. 1 the trailing edge),
	/// per unit chord, as the panel generator makes them (family, edge, thickness as its parameters)
	void AirfoilAt (const std::string &family, const std::string &edge, double thickness, double x, double &yt, double &yc);
	/// [shape-edit] The envelope's volume between two stations (loft, revolution: from areaAlong) [m^3]
	double VolumeBetween (const Result &r, double z0, double z1);
	/// [shape-edit] A loft's section as the skin has it at station z (between two sections: the spline's
	/// values; the parameters canonical): {at, width, upper, lower, exponent, raise (, flatBottom)}. False:
	/// z outside the skin, or in a pointed end's nose. [v2] A points loft's: {at, raise, points} (each
	/// point's track the spline's; [shapeops19] its sharpness there, part-way as a number)
	bool LoftSectionAt (const json &canonical, double z, json &section);

	// ---- [v2] freeform loft sections (design 19, section 11) -----------------------------------
	//
	// A section {at, raise, points: [{x, y, sharp?}, ...]} (y from the raise). With the loft's
	// "mirror": true (the default) the points are the right half, top centre (x = 0) to bottom centre
	// (x = 0), x >= 0; with "mirror": false the whole outline, clockwise from top centre. Every section
	// of a loft has the same number of points; the loft skins point to point. [shapeops19] "sharp" is true
	// (a corner), or part-way (a number 0 .. 1: between a sharp and a smooth section the skin is part-way
	// sharp, and a section put there keeps that part). A section with "onSkin": true (one put on the
	// skin by a split; not an end, not "sharp") is not a knot of the splines along the spine: it lies
	// on the others' skin, so a split does not change the shape until it is edited (the editor then
	// takes the key off).

	/// A superellipse section {at, width (or height, upper, lower), exponent, raise, flatBottom} as
	/// perHalf points from top centre to bottom centre (on the curve, spaced by length and turning).
	/// False: not a superellipse section, or perHalf < 3
	bool SectionToPoints (const json &superSection, int perHalf, json &out);
	/// A points section's closed outline, resampled (centripetal Catmull-Rom between smooth points, a
	/// corner at each sharp point; each span between two points gets the same share of the samples):
	/// clockwise from top centre, the raise added; samples rounded up to at least one per span (and
	/// even, mirrored). Empty: not a points section
	std::vector<std::array<double, 2>> Outline (const json &section, bool mirror, int samples);
	/// A point put on every section of a points loft after point afterIndex, on the outline's curve at
	/// t (0 .. 1) of the span to the next point. False: no points sections, no such span
	bool InsertPoint (json &loftParams, int afterIndex, double t);
	/// A point taken off every section of a points loft. False: no such point, a mirrored outline's
	/// centre point, or too few points left (3)
	bool DeletePoint (json &loftParams, int index);

	/// The shape's mesh written to <dir>/<MeshName ()>.msh (dir: the ship's folder) unless the file
	/// there has those bytes already. False: err says why.
	bool Bake (const Result &r, const std::string &dir, bool *written = nullptr, std::string *err = nullptr);

	/// A fairing's parameters fitted round points (the fairing's frame: its base ring at z = 0):
	/// the cylinder made long enough that every point is inside with clearance [m] to spare.
	/// False: a point is wider than the fairing.
	bool FitFairing (json &params, const std::vector<Vec3> &points, double clearance = 0.15, std::string *err = nullptr);

} // namespace shapegen

#endif // !__SHAPEGEN_H
