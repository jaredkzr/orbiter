// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [stages] A ship held on a launch stand (design 5, 4.6; Vessels/
// LaunchStand), in flight: a definition ship whose scenario block says
//   STAND <the stand vessel's name>
// is set on the stand (its lowest touchdown points, or its docked stack's,
// on the stand's first attachment point, "hold", as the pad hangar shows
// it) and kept there: landed on the stand's top, whatever its engines do,
// until it is released. A docked stack is held as one: the hold is a
// clamp on the whole composite (Vessel::standHold, honoured by
// Vessel::Update and SuperVessel::Update), not an Orbiter attachment (a
// docked vessel cannot hang from one).
//
// Release (hold-down): [impl16] it is held until it is released: by the
// step that releases the stand ({"release": "stand"}, the editor's "Release
// from the stand"); a sequence without such a step, by its first step; a
// ship without a sequence, by Space. Never by the thrust alone. Released,
// the hold lets go when the thrust along the local vertical has stayed at
// or above the held weight for RELEASE_DELAY seconds (the thrust building:
// the plumes show first).
// Below the weight it stays held, so a step at a closed throttle never
// drops the ship off the stand. Released, it is an ordinary landed
// vessel: it rises on its thrust.
//
// The ship saves "STAND <name>" while held (loaded, it is set on the
// stand again); released, nothing.
// =======================================================================

#ifndef __STANDHOLD_H
#define __STANDHOLD_H

#include "OrbiterAPI.h"
#include <string>

class VESSEL4;

class StandHold {
public:
	static constexpr double RELEASE_DELAY = 1.0; // [s] the thrust at or above the weight before it lets go

	StandHold (VESSEL4 *ship, const std::string &stand);
	/// The scenario line "STAND <name>" (name: the stand's)
	static bool ParseLine (const char *line, std::string &name);

	void PostCreation ();            // set on the stand, held
	void PostStep (double simt, double simdt);
	void SaveState (FILEHANDLE scn); // STAND <name> while held
	bool ConsumeKey (DWORD key, bool down, char *kstate); // [impl16] Space releases a ship with no sequence
	bool Held () const { return held; }

private:
	VESSEL4 *v;
	std::string stand;
	bool held = false;
	double over = 0.0;               // [s] the thrust at or above the weight so far
	bool spaced = false;             // [impl16] Space pressed (a ship with no sequence: its release)
	bool waiting = false;            // [impl16] (said once: the thrust passes the weight, still held)
	bool Place ();
	void SetHold (bool on);
};

#endif // !__STANDHOLD_H
