// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode (the vessel editor): its entry points for the rest of
// Orbiter. The launchpad's Create page asks for the hangar
// (RequestHangar); the session loop then runs the hangar and the flights
// started from it (Orbiter::RunCreator, Creator/HangarSession.cpp);
// Orbiter::Launch tells it when a session is ready (SessionStarted).
//
// Test automation (environment): ORBITER_CREATOR_HANGAR=<Class>[:orbit]
// opens the hangar at start, without the launchpad ([stages] :pad on the pad); ORBITER_CREATOR_DIR=<dir>
// (relative to the Orbiter folder) puts new ships there, not in Vessels/.
// =======================================================================

#ifndef __CREATOR_H
#define __CREATOR_H

#include <string>

namespace creator {

	/// Where the hangar stands ([stages] PAD: on the Cape Canaveral pad, upright on the launch stand)
	enum Env { GROUND, ORBIT, PAD };

	/// The launchpad's: open the hangar for this class when the launchpad closes
	void RequestHangar (const std::string &cls, Env env);
	/// [impl13] ... where it stood the last time (ground, pad or orbit: the ship's folder's
	/// hangar.cfg; on the ground the first time)
	void RequestHangar (const std::string &cls);
	/// A hangar is asked for (the launchpad's, or the environment's at start)
	bool Requested ();

	/// A session has been set up (Orbiter::Launch): the hangar's user
	/// interface starts here when the session is the hangar's
	void SessionStarted ();

	/// Where new ships go: Vessels (tests: ORBITER_CREATOR_DIR, e.g. TestVessels,
	/// which must be in ORBITER_VESSEL_PATH too)
	const std::string &ShipsDir ();

	/// A flight started from the hangar is running, and it ends back in the
	/// hangar (the flight menu says so)
	bool FlightFromHangar ();

	/// [cockpit] A session is ending: a hangar flight's MFDs (modes and settings) are kept,
	/// and the next flight from the hangar starts with them (the first: Orbit and Surface)
	void KeepMfds ();

	/// The class edited last ("" none): the launchpad's page selects it
	const std::string &LastClass ();

} // namespace creator

#endif // !__CREATOR_H
