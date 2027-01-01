// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// The core's hook for vessels defined by data (Vessels/<Class>/vessel.def):
// the class is built by a GenericVessel (GenericVessel.cpp), no module.
// This header is light on purpose (no JSON): Vessel.cpp includes it.

#ifndef __GENERICVESSEL_H
#define __GENERICVESSEL_H

#include <string>
#include <utility>
#include <vector>
#include "OrbiterAPI.h"

class VESSEL;
namespace vdef { struct VesselDef; } // [stacks]

namespace generic_vessel {

// The class's definition file, if there is one ("" if not)
std::string DefPath (const char *classname);

// [basebuilder] A world session's ship design snapshots: while a class has
// an override, DefPath gives that definition file (a world's
// ShipDefs/<Class>@<hash>/vessel.def, relative to the Orbiter folder) instead
// of Vessels/<Class>/vessel.def. Cleared when the session ends.
void SetClassOverride (const std::string &cls, const std::string &defPath);
void ClearClassOverrides ();
bool HasClassOverride (const std::string &cls, std::string *defPath = nullptr);

// A GenericVessel for the definition: nullptr if the file cannot be read or
// is invalid (the reasons are logged; the caller falls back to a plain
// VESSEL, so a bad definition is not fatal)
VESSEL *Create (OBJHANDLE hVessel, int flightmodel, const std::string &defpath);

// [creator] The editor's unsaved definition of a class: vessels of the
// class made while it is set are built from this text, not from the file at
// defpath (meshes are still found beside the file). Empty text: none.
void SetDefOverride (const std::string &defpath, const std::string &text);

// Delete one made by Create (VESSEL has no virtual destructor)
void Destroy (VESSEL *v);

// A definition vessel's behaviour (stage 2; false if hVessel is not one,
// or the name is unknown): channels by name (anim:gear, switch:nav,
// landed, ...); setting anim:<id> sets its target (it moves at its
// speed), switch:<id> and state:<id> their values; actions by id
// (enabledWhen applies); the key sheet's rows (label, keys)
bool GetChannel (OBJHANDLE hVessel, const char *name, double &value);
bool SetChannel (OBJHANDLE hVessel, const char *name, double value);
bool RunAction (OBJHANDLE hVessel, const char *id);
bool KeyHelp (OBJHANDLE hVessel, std::vector<std::pair<std::string, std::string>> &rows);
// [impl13] the actions armed and waiting for safe conditions, in words ("Parachute armed, opens below ...")
std::vector<std::string> ArmedActions (OBJHANDLE hVessel);

// [stacks] a definition vessel's definition (nullptr: hVessel is not one)
const vdef::VesselDef *DefOf (OBJHANDLE hVessel);
// [gizmo19] the mesh index of a definition vessel's part (-1: not one, or the part has no mesh)
int PartMeshIndex (OBJHANDLE hVessel, const std::string &part);

} // namespace generic_vessel

#endif // !__GENERICVESSEL_H
