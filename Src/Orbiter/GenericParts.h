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

} // namespace generic_parts

#endif // !__GENERICPARTS_H
