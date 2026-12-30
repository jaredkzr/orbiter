// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Structure of a vessel, for damage: its parts (pieces that can break off)
// and the joints between them.
//
// The parts are made from the triangles of the vessel's external meshes:
// their surface is sampled into the cells of a grid, and the cells are
// clustered into parts of similar size which are connected (cells next to
// each other); vessels symmetric about their x = 0 plane get symmetric
// parts. Each triangle belongs to the part of the cell of its centre (the
// triangles of a small mesh group, such as a door, all to one part), each
// collision hull (CollisionHull.h) to the part nearest its centre. The parts form a tree, rooted at the core
// part (the one at the vessel's origin, its centre of gravity): each part
// hangs from its parent by a joint, which carries the loads of the part
// and of all the parts beyond it. The empty mass is shared out by the
// parts' surface area (thin shells).
//
// A joint's strength is the largest force it carries in the design load
// cases, times the safety factor (each joint varied a little, so that
// symmetric parts do not fail together): the parts beyond it accelerated
// at the design load factor, and the cases of the vessel's own forces
// (Vessel::Structure: aerodynamic, thrust, landing on the gear).
//
// Config/Damage/<class>.cfg overrides the defaults (see the README there).
// =======================================================================

#ifndef __STRUCTURE_H
#define __STRUCTURE_H

#include "Vecmat.h"
#include "ConvexGeometry.h"
#include "HeatPoints.h"
#include <string>
#include <memory>
#include <vector>
#include <unordered_map>
#include <cstdint>

namespace structure {

	const double G0 = 9.81;              ///< [m/s^2] standard gravity (load factors)
	const double LOADFACTOR = 6.0;       ///< design load factor [g], by default
	const double SAFETY = 1.5;           ///< safety factor, by default
	const double LANDING_LF = 3.0;       ///< [g] design landing on the gear, by default
	const double STRENGTH_SPREAD = 0.1;  ///< joints' strengths vary by up to this fraction
	const double CRUSH_STROKE = 0.3;     ///< [m] rigid impacts decelerate the structure over this distance
	const double CORE_FACTOR = 3.0;      ///< the core part loaded beyond this times what it is built to carry (its share of the design load, its joints' strengths): the vessel breaks up
	const double MAXTEMP = 1800.0;       ///< [K] a part this hot fails (by default)
	const double SMALL_GROUP = 0.3;      ///< mesh groups smaller than this times the vessel's size are not cut (all in one part)

	/// Whether vessels can be damaged: the damage model is on (Orbiter.cfg
	/// DamageModel, Launchpad option) or ORBITER_DAMAGE=1 is set (tests;
	/// does not change the configuration)
	bool DamageEnabled ();

	/// A part of a vessel
	struct Part {
		std::string name;
		std::vector<int> hulls;  ///< indices into the vessel's hulls
		double area = 0.0;       ///< [m^2] surface area of its triangles
		double mass = 0.0;       ///< [kg]
		Vector cg;               ///< [m] its centre of gravity (vessel frame)
		double radius = 0.0;     ///< [m] bounding radius about cg
		Vector proj;             ///< [m^2] projected area along x, y, z (planform: y)
		Vector projc[3];         ///< centres of those projections (vessel frame)
		int parent = -1;         ///< the part it hangs from (-1: the core part)
		double loadFactor = LOADFACTOR; ///< [g] design load factor of the joint to the parent
		double subtreeMass = 0.0;///< [kg] its mass and that of the parts beyond it
		double strength = 0.0;   ///< [N] the joint's strength (0: core part)
		double spread = 1.0;     ///< (its variation)
		bool fixed = false;      ///< (strength given in the class's configuration)
		double maxTemp = MAXTEMP;///< [K] it fails this hot ([parts]: its own, or the class's)
		double coreRef = 0.0;    ///< [N] [parts] a given (weak-link) joint: the load the core's side of it is built for (in the core's design load; 0: its strength)
		std::vector<int> children;
	};

	/// [parts] A structure given as parts and joints (a vessel definition's
	/// part tree), instead of the automatic partition: each part is the
	/// triangles and hulls of its meshes; it hangs from its parent by a joint
	struct ExplicitPart {
		std::string name;        ///< the definition's part id (stable: scenarios name lost parts by it)
		int parent = -1;         ///< index of its parent (parents before children; the root first, -1)
		std::vector<int> meshes; ///< the vessel's meshes that are this part
		double mass = 0.0;       ///< [kg] (the parts' masses are scaled to the empty mass)
		Vector cg;               ///< [m] vessel frame
		double loadFactor = 0.0; ///< [g] (0: the class's)
		double strength = 0.0;   ///< [N] the joint's strength (0: from the design load cases)
		double maxTemp = 0.0;    ///< [K] (0: the class's)
		bool leaf = false;       ///< (recorded; the tree is given)
	};
	struct Explicit {
		std::vector<ExplicitPart> parts;
	};

	/// Settings of a vessel class (Config/Damage/<class>.cfg)
	struct ClassConfig {
		double loadFactor = LOADFACTOR;
		double safety = SAFETY;
		double landingLoad = LANDING_LF; ///< [g] design landing on the gear (0: never lands, a station)
		double strength = 0.0;       ///< [N] least strength of a joint not given its own (0: from the design load cases alone)
		int nparts = 0;              ///< number of automatic parts (0: from the vessel's size)
		bool indestructible = false;
		double crushPressure = 0.0;  ///< [Pa] external pressure the vessel withstands (0: the planet's GGCrushPressure)
		double maxTemp = MAXTEMP;    ///< [K] temperature at which a part fails
		struct Named {
			std::string name;
			bool box = false;
			Vector lo, hi;               ///< BOX: hulls whose centre lies in it
			std::vector<std::pair<int,int>> groups; ///< GROUPS mesh:group: hulls mostly made of these
			double loadFactor = 0.0;     ///< (0: the class's)
			double strength = 0.0;       ///< [N] (0: from the load factor)
			double mass = 0.0;           ///< [kg] (0: its share of the empty mass by area)
			bool leaf = false;           ///< nothing hangs from it (an array wing between modules)
		};
		std::vector<Named> parts;
		std::vector<heatpoints::Point> heat; ///< points of its skin whose temperature is followed
		bool found = false;
	};

	/// Reads Config/Damage/<classname>.cfg (defaults if there is none)
	ClassConfig ReadClassConfig (const char *classname);

	/// A triangle of the vessel's external meshes, for building
	struct Triangle {
		Vector a, b, c;     ///< vessel frame (mesh offset applied)
		int mesh, group;
	};

	/// Where the parts lie: the cells of a model's surface, as they were when
	/// it was made (never changed after: read on any thread)
	class PartMap {
	public:
		PartMap (const std::vector<Vector> &cells, const std::vector<int> &cellPart, double cellSize, bool gridded, bool noParts);
		int PartAt (const Vector &p) const; ///< (as Model::PartAt)
	private:
		std::vector<Vector> cells;
		std::vector<int> cellPart;
		double cellSize;
		bool noParts;
		int lo[3] = {0,0,0}, n[3] = {0,0,0};
		std::vector<int> at;        // (the cell in each place of the grid, -1: none; empty: all are searched)
	};

	/// The structure of a vessel
	class Model {
	public:
		/// Built from the vessel's hulls (vessel frame) and the triangles of
		/// its external meshes. emass: the empty mass to share out; size: the
		/// vessel's size (radius) [m]; seed: for the variation of strengths.
		void Build (const std::vector<convex::Polytope> &hulls, const std::vector<Triangle> &tris,
			double emass, double size, const ClassConfig &cfg, uint64_t seed);

		/// [parts] Built from given parts and joints (Explicit): hulls and
		/// their meshes (hullMesh: -1 for a hull not made from a mesh), the
		/// triangles (each the part of its mesh), as Build otherwise
		void BuildExplicit (const std::vector<convex::Polytope> &hulls, const std::vector<int> &hullMesh,
			const std::vector<Triangle> &tris, double emass, double size, const ClassConfig &cfg, uint64_t seed,
			const Explicit &ex);
		bool IsExplicit () const { return explicit_; } ///< [parts] built by BuildExplicit
		/// [parts] the part named so (-1 if none)
		int PartNamed (const std::string &name) const;

		const std::vector<Part> &Parts () const { return parts; }
		bool Indestructible () const { return indestructible; }
		double CrushPressure () const { return crushPressure; } ///< (0: the planet's)
		double MaxTemp () const { return maxTemp; }             ///< [K]
		double MaxTemp (int j) const { return j >= 0 && j < (int)parts.size() ? parts[j].maxTemp : maxTemp; } ///< [K] part j's

		/// A design load case: forces F on the parts (vessel frame; one per
		/// part) while the vessel accelerates at a (without gravity); extra:
		/// mass at the core part besides the structure (propellant). The
		/// joints are made strong enough to carry it, times the safety factor.
		void DesignCase (const std::vector<Vector> &F, const Vector &a, double extra);

		/// The air's force F and moment M (vessel frame, about the origin, as
		/// F x r) on the parts, added to 'on' (one per part): a pressure over
		/// each projected area that changes linearly along the vessel, so that
		/// the parts' shares together give both. A wing that damps or drives a
		/// roll carries its share of it itself; its joint does not. lost: the
		/// parts broken off (may be empty)
		void AirLoads (const Vector &F, const Vector &M, const std::vector<char> &lost, std::vector<Vector> &on) const;

		double LoadFactor () const { return loadFactor; } ///< [g] the class's design load factor
		double Safety () const { return safety; }
		double LandingLoad () const { return landingLoad; } ///< [g] design landing on the gear (0: none)

		/// The part nearest to p (vessel frame; -1 if none)
		int PartAt (const Vector &p) const;

		/// A copy of where the parts lie
		std::shared_ptr<const PartMap> Map () const;

		/// The part of hull h (-1 if none)
		int PartOfHull (int h) const { return h >= 0 && h < (int)hullPart.size() ? hullPart[h] : -1; }

		/// The part of each triangle of the triangle list it was built from
		const std::vector<int> &TrianglePart () const { return triPart; }

		/// Parts next to a triangle (bit i: part i, for i < 64; its own part
		/// too): a triangle next to a part that broke off is at the fracture
		uint64_t TriangleNeighbours (size_t t) const { return t < triCell.size() ? cellNbr[triCell[t]] : 0; }

	private:
		std::vector<Part> parts; // (parents before children; the core part first)
		std::vector<int> hullPart;
		std::vector<int> triPart;
		std::vector<Vector> cells;  // centres of the cells of the surface (Build)
		std::vector<int> cellPart;  // the part of each
		std::vector<uint64_t> cellNbr; // the parts in and next to each
		std::vector<int> triCell;   // the cell of each triangle
		std::unordered_map<uint64_t,int> cellIndex; // (PartAt: the cell in each place of the grid)
		double cellSize = 0.0;
		bool indestructible = false;
		double crushPressure = 0.0;
		double loadFactor = LOADFACTOR, safety = SAFETY, landingLoad = LANDING_LF;
		double maxTemp = MAXTEMP;
		bool explicit_ = false;
	};

	/// Signed distance of p from a convex polytope (< 0 inside; outside: a
	/// lower bound, exact along the faces' normals)
	double SignedDistance (const convex::Polytope &h, const Vector &p);

} // namespace structure

#endif // !__STRUCTURE_H
