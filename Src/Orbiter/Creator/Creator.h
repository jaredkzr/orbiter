// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode (the vessel editor): the core's entry points.
//
// Stage 4, phase A: a design mockup of the hangar, shown over a session
// when ORBITER_CREATOR_MOCKUP names one of its screens (thruster, gear,
// fly) - for screenshots, before the editor is built.
// =======================================================================

#ifndef __CREATOR_H
#define __CREATOR_H

namespace creator {

	/// A session has been set up (Orbiter::Launch): the hangar's user
	/// interface starts here when the session is the hangar's
	void SessionStarted ();

} // namespace creator

#endif // !__CREATOR_H
