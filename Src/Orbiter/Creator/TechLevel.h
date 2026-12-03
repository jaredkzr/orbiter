// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [r19] Creator mode: a ship's tech level, read from its definition alone
// (header only: Tech.h's other functions need the kit catalogue; this needs
// nothing more than the definition, so the Stages model - and its test,
// which links no catalogue - read the level here too, never a copy of it).
// =======================================================================

#ifndef __CREATOR_TECHLEVEL_H
#define __CREATOR_TECHLEVEL_H

#include "VesselDef.h"
#include <string>

namespace creator {
namespace tech {

	enum Level { LEGACY, REAL, FUTURE };

	/// A ship's level: its extra creator.tech ("real", "future"); LEGACY without it (or with another word)
	inline Level Of (const vdef::VesselDef &def)
	{
		auto c = def.extra.find ("creator");
		if (c == def.extra.end () || !c->is_object ()) return LEGACY;
		auto t = c->find ("tech");
		if (t == c->end () || !t->is_string ()) return LEGACY;
		const std::string w = t->get<std::string> ();
		return w == "real" ? REAL : w == "future" ? FUTURE : LEGACY;
	}

	/// [r19] (task 6.4) A Real or Future ship that is a stack launch (vdef::StackLaunch: members, and a sequence that
	/// lifts it off): it stands upright on its tail and flies from the launch pad. A Legacy ship keeps its stance and start
	inline bool StackLaunch (const vdef::VesselDef &def) { return Of (def) != LEGACY && vdef::StackLaunch (def); }

} // namespace tech
} // namespace creator

#endif // !__CREATOR_TECHLEVEL_H
