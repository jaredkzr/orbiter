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

	/// [accfixA] Whether the ship's stages drop through decouplers: a part of the kit's decoupler or side decoupler (a
	/// mirror twin by its source's type) with a part hanging from it. The hangar's stack: one ship, its stages dropped
	/// as debris ("stages as docked vessels" at run time), not the calibration file's stack members
	inline bool DecouplerStages (const vdef::VesselDef &def)
	{
		for (const auto &p : def.parts) {
			const vdef::Part &d = vdef::DataOf (def, p);
			auto k = d.extra.find ("kit");
			if (k == d.extra.end () || !k->is_object ()) continue;
			const std::string t = k->value ("type", std::string ());
			const size_t sl = t.rfind ('/');
			const std::string n = sl == std::string::npos ? t : t.substr (sl + 1);
			if (n != "decoupler" && n != "decoupler_side") continue;
			for (const auto &q : def.parts) if (q.parent == p.id) return true;
		}
		return false;
	}

	/// [r19] (task 6.4) A Real or Future ship that is a stack launch (vdef::StackLaunch: members, and a sequence that
	/// lifts it off): it stands upright on its tail and flies from the launch pad. A Legacy ship keeps its stance and start.
	/// [accfixA] Stages dropping through decouplers count as members do (DecouplerStages, and a sequence that lifts it off:
	/// vdef::LiftsOff) - the stack a player builds in the hangar: a winged orbiter on side decouplers stands on its tail
	/// too, nose up. A spaceplane with no stage to drop keeps the belly rule
	inline bool StackLaunch (const vdef::VesselDef &def)
	{
		if (Of (def) == LEGACY) return false;
		return vdef::StackLaunch (def) || (DecouplerStages (def) && vdef::LiftsOff (def));
	}

} // namespace tech
} // namespace creator

#endif // !__CREATOR_TECHLEVEL_H
