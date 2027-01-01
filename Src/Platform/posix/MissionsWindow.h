// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [start] The missions (scenarios) a player can open from the world, in
// collections (Config/Launchpad/Missions.cfg): without the tests and the
// saves and those with a ship that is not installed, copies shown once,
// recordings marked. The world waits meanwhile: it is saved before, and the
// mission's end returns to it.
// =======================================================================

#ifndef __MISSIONSWINDOW_H
#define __MISSIONSWINDOW_H

#include "LaunchpadPosix.h"
#include "WorldsWindow.h"
#include <map>
#include <string>
#include <vector>

class MissionsWindow {
public:
	enum Result { NONE, CLOSED, FLY, WORLD };
	explicit MissionsWindow (Orbiter *orbiter): orbiter (orbiter), pics (orbiter) {}
	Result Draw ();
	/// the scenario to open (relative to the scenario folder, no extension)
	const std::string &Path () const { return sel; }
	/// the save to open (WORLD: a world made of a mission)
	const std::string &World () const { return world; }
	/// the list is out of date (a mission made)
	void Rescan () { scanned = false; }
	void Release () { pics.Release (); }

private:
	struct Mission { std::string rel, title; bool recording; int coll; };
	struct Collection { std::string tab, title; std::vector<std::string> what; };
	void Scan ();
	/// how well a list's entries fit a scenario (the longest one's length, 0: none)
	static size_t Fit (const std::vector<std::string> &what, const std::string &rel);
	const PosixLaunchpad::ScenarioInfo &Info (const std::string &rel);
	std::string Type (const PosixLaunchpad::ScenarioInfo &inf) const;
	bool Row (const Mission &m, bool &open);
	Orbiter *orbiter;
	bool scanned = false, deleting = false;
	std::string world, error;
	std::string dir, sel, described;
	std::vector<Collection> colls;
	std::vector<std::string> tabs;
	int tab = 0;
	std::vector<Mission> list;     // by collection, then title
	std::map<std::string, PosixLaunchpad::ScenarioInfo> infos;
	std::map<std::string, std::string> types; // what a class is called (its name in small letters)
	bool recording = false;        // (the chosen one flies itself)
	bool whole = false;            // (its long text shown to the end)
	std::vector<PosixLaunchpad::TextBlock> desc;
	char filter[64] = "";
	PictureCache pics;
};

#endif // !__MISSIONSWINDOW_H
