// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [parts] A definition vessel built from parts (stage 5 of the vessel
// definition plan): the parts' solids for "inertia": "auto", and the part
// tree as the vessel's structure (structure::Explicit). Used by
// GenericVessel.cpp; includes the JSON definition.

#ifndef __GENERICPARTS_H
#define __GENERICPARTS_H

#include "VesselDef.h"
#include "Structure.h"
#include "ConvexGeometry.h"
#include <map>
#include <string>
#include <vector>

namespace generic_parts {

/// Volume, centroid and inertia tensor per unit mass about the centroid
/// (row-major) of a union of convex solids (overlaps counted twice); false
/// if they have no volume
bool SolidInertia (const std::vector<convex::Polytope> &solids, vdef::Vec3 &centroid, vdef::Mat3 &inertia, double *volume = nullptr);

/// "inertia": "auto" for a part: its collision hulls as solids (the given
/// hulls, else those made from its mesh; the part's own frame, unscaled).
/// meshName: the name its mesh is loaded by ("" none).
bool PartInertia (const vdef::Part &part, const std::string &meshName, vdef::Vec3 &centroid, vdef::Mat3 &inertia);

/// The part tree as the vessel's structure: each part with mass and an
/// external mesh is a structural part (its joint to its parent's), the
/// others belong to the nearest such part above them. Positions about the
/// centre of gravity (mp.cg). False (no explicit structure: the automatic
/// partition) unless there are at least two structural parts.
bool MakeStructure (const vdef::VesselDef &def, const vdef::MassProps &mp,
	const std::map<std::string, unsigned> &meshIdx, structure::Explicit &ex);

/// [aero] A part's silhouette in the flow along a ship's axis: its hulls'
/// points in a common frame whose +z points forward (the flow comes from +z).
struct Silhouette { std::vector<std::vector<vdef::Vec3>> hulls; };

/// [aero] The share of each silhouette's frontal area (its outline on the xy
/// plane) that the flow reaches: what no hull further forward hides (a hull's
/// front is its largest z). A grid of cells over all the outlines; 1 for an
/// empty silhouette. This is a simple shielding rule along the stack or
/// fuselage axis, so a stack or a plane gets its real frontal area.
std::vector<double> Exposure (const std::vector<Silhouette> &s, int cells = 192);

} // namespace generic_parts

#endif // !__GENERICPARTS_H
