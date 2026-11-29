// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [cockpit] Creator mode: the Cockpit workbench (CockpitUI.cpp; design 5, 6.4, M10).

#ifndef __CREATOR_COCKPITUI_H
#define __CREATOR_COCKPITUI_H

#include "Stages.h"

namespace creator {
namespace cockpitui {

	/// The workbench's panels (the rail's Cockpit)
	void Draw (const stages::Layout &l);
	/// The hangar's session closed: the bench's surface released
	void Close ();

} // namespace cockpitui
} // namespace creator

#endif // !__CREATOR_COCKPITUI_H
