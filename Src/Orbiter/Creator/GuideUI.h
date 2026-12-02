// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [guided] Creator mode: the guide card of the Guided level (GuideUI.cpp;
// design 5, 1.1; M11). Its steps: GuideModel.h.

#ifndef __CREATOR_GUIDEUI_H
#define __CREATOR_GUIDEUI_H

#include "Stages.h"
#include "GuideModel.h"

namespace creator {
namespace guideui {

	/// The guide card, over the checks (Guided only, unless hidden): the steps
	/// and the one to do now, with Go there, Skip this step, Hide the guide
	void Draw (const stages::Layout &l);
	/// In the checks bar (Stages, Cockpit): the step to do now and Show
	void ChecksLine ();
	/// The steps as they stand for the open ship (with the hangar's facts)
	std::vector<guide::Step> Steps ();
	/// The steps' list, ticked (for a panel of its own: the Build workbench's)
	void DrawSteps (const std::vector<guide::Step> &steps);
	/// [layout19] The guide's one-line strip as drawn last frame: its height at 1080 lines (0: not drawn,
	/// or opened to the card); the space it takes above the checks [pixels] (strip or card, 0 none)
	float StripHeight ();
	float Height ();

} // namespace guideui
} // namespace creator

#endif // !__CREATOR_GUIDEUI_H
