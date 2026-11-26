// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// A vessel definition's logic block (Doc/VesselDef.md, "Logic"): the
// optional Lua script beside the definition and the hooks it implements
// (its state is the top-level "states" list's). Reading and checking only (no Lua, no Orbiter):
// the unit tests and VesselDefTool use it as the core does. The runtime is
// GenericVesselLogic.cpp.
//
// The block stays in VesselDef::extra["logic"] (written back unchanged).

#ifndef __VESSELDEFLOGIC_H
#define __VESSELDEFLOGIC_H

#include "VesselDef.h"

namespace vdef {

// The hooks a logic script may implement (logic.hooks lists the ones it
// does; a hook not listed is not called)
enum LogicHook {
	HOOK_SETCLASSCAPS, HOOK_POSTCREATION, HOOK_PRESTEP, HOOK_POSTSTEP,
	HOOK_NAVPROCESS, HOOK_DRAWHUD, HOOK_RENDERHUD, HOOK_CONSUMEBUFFEREDKEY,
	HOOK_CONSUMEDIRECTKEY, HOOK_SAVESTATE, HOOK_LOADSTATE, HOOK_DOCKEVENT,
	HOOK_PARTLOST, HOOK_SPLASHDOWN, HOOK_DESTROY,
	HOOK_COUNT
};
extern const char *const LOGIC_HOOK_NAMES[HOOK_COUNT];
int LogicHookIndex (const std::string &name); // -1: unknown

struct Logic {
	bool present = false;             // the definition has a logic block
	std::string script;               // file beside the definition ("" : none, no interpreter)
	bool hooks[HOOK_COUNT] = {};
	std::vector<std::string> hookList; // as written
};

// The logic block of a definition (def.extra["logic"]). Returns false on
// errors (findings say where); no block: true and present = false.
bool ParseLogic (const VesselDef &def, Logic &out, std::vector<Finding> &findings);

// Check the logic block and what refers to it (airfoil models and action
// effects of type "lua"); called by Validate.
void ValidateLogic (const VesselDef &def, std::vector<Finding> &findings);

} // namespace vdef

#endif // !__VESSELDEFLOGIC_H
