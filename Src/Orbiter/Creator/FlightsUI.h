// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [flights] Creator mode: the Flights workbench (FlightsUI.cpp; design 5, 5.3 to 5.6, M8).

#ifndef __CREATOR_FLIGHTSUI_H
#define __CREATOR_FLIGHTSUI_H

#include "Stages.h"

namespace creator {
namespace flightsui {

	/// The workbench's panels (the rail's Flights)
	void Draw (const stages::Layout &l);
	/// Fly again: the last Fly's start and fuel, no popover (the button, Ctrl+F)
	bool FlyAgain ();
	/// A flight left the hangar from Fly (its choices kept for Fly again)
	void Flown (int where, double fuel);
	/// The hangar opened: back from a flight, Flights shows it
	void Opened ();
	/// Ctrl+F anywhere in the hangar
	bool Keys ();

} // namespace flightsui
} // namespace creator

#endif // !__CREATOR_FLIGHTSUI_H
