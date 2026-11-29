// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [guided] Creator mode: conditions in plain words (design 5, M11). At the
// Guided level a field that takes a channel expression is a pick-list of
// sentences ("Main tank below 10 %", "Landed") instead; Full keeps the
// expression. The choices: CockpitModel.h's LampChoices, or a list of the
// caller's (a stage step's).

#ifndef __CREATOR_PLAINWORDS_H
#define __CREATOR_PLAINWORDS_H

#include "CockpitModel.h"
#include <string>
#include <vector>

namespace creator {
namespace plainwords {

	/// A condition picked in plain words (label above it; emptyWords: what no
	/// condition means, e.g. "always"); an expression not in the list is shown
	/// in its own words, kept until another is picked. True when it changed.
	bool Condition (const char *label, std::string &expr, const std::vector<cockpit::Choice> &choices,
		const vdef::VesselDef &def, const char *emptyWords, const char *anchor = nullptr);
	/// The same with the ship's conditions (tanks low, landed, gear down, switches, autopilot)
	bool Condition (const char *label, std::string &expr, const vdef::VesselDef &def, const char *emptyWords, const char *anchor = nullptr);
	/// What an animation, switch, state or group id means, in words ("gear", "Panel lights switch")
	std::string Target (const vdef::VesselDef &def, const std::string &target);

} // namespace plainwords
} // namespace creator

#endif // !__CREATOR_PLAINWORDS_H
