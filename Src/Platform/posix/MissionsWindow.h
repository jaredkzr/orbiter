// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [start] The missions (scenarios) a player can open from the world: the
// scenario folder's files by folder, without the tests, the saves and the
// recordings' leftovers (Hidden). The world waits meanwhile: it is saved
// before, and the mission's end returns to it.
// =======================================================================

#ifndef __MISSIONSWINDOW_H
#define __MISSIONSWINDOW_H

#include "LaunchpadPosix.h"
#include "WorldsWindow.h"
#include <string>
#include <vector>

class MissionsWindow {
public:
	enum Result { NONE, CLOSED, FLY };
	explicit MissionsWindow (Orbiter *orbiter): orbiter (orbiter), pics (orbiter) {}
	Result Draw ();
	/// the scenario to open (relative to the scenario folder, no extension)
	const std::string &Path () const { return sel; }
	void Release () { pics.Release (); }

	/// Not for players: tests, saves, leftovers (a path relative to the scenario folder)
	static bool Hidden (const std::string &rel);

private:
	void Scan ();
	Orbiter *orbiter;
	bool scanned = false;
	std::string dir, sel, described;
	struct Mission { std::string rel; bool recording; };
	std::vector<Mission> list;
	std::string missing; // (the chosen one's ships that are not installed)
	bool recording = false; // (the chosen one flies itself)
	std::vector<PosixLaunchpad::TextBlock> desc;
	PosixLaunchpad::ScenarioInfo info;
	char filter[64] = "";
	PictureCache pics;
};

#endif // !__MISSIONSWINDOW_H
