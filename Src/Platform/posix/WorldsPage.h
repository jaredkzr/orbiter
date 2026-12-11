// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [basebuilder] The launchpad's Worlds page: named, continuing games
// (Src/Orbiter/WorldStore.h). The worlds, the one played last first; the
// selected world's saves (autosaves, quicksaves and its start, newest
// first, with their time and picture); Continue (its newest save), Load (a
// save chosen), New world (from a scenario, or a fresh start: a date, a
// base's pad and a first ship, from the scenario builder), Rename and
// Delete (asked first).
// =======================================================================

#ifndef __WORLDSPAGE_H
#define __WORLDSPAGE_H

#include "OrbiterAPI.h"
#include "WorldStore.h"
#include <memory>
#include <string>
#include <vector>

class Orbiter;
class ScenarioBuilder;

class WorldsPage {
public:
	enum Result { NONE, LAUNCH };

	explicit WorldsPage (Orbiter *orbiter);
	~WorldsPage ();

	/// Draw the page in the rectangle given; LAUNCH: start Launch()
	Result Draw (float x, float y, float w, float h);
	/// The save to launch (absolute path, with its extension)
	const std::string &Launch () const { return launch; }

	/// Release graphics resources (before a session starts)
	void ReleaseResources ();
	/// Read the worlds again (after a session, which saved into its world)
	void Refresh () { scanned = false; }

private:
	void Scan ();
	void ScanScenarios ();
	void DrawList (Result &res);
	void DrawWorld (Result &res);
	void DrawNew (Result &res);
	void DrawImage (float w, const std::string &file);
	void DrawRename ();
	void DrawDelete ();
	const worlds::WorldInfo *Selected () const;

	Orbiter *orbiter;
	std::string root;
	bool scanned = false;
	std::vector<worlds::WorldInfo> list;
	std::string sel;                         // the selected world's name
	std::vector<worlds::SaveInfo> saves;     // its saves
	std::string selSave;                     // the selected save's stem ("" the newest)
	std::string launch, launchError;

	// a new world
	bool creating = false;
	int startKind = 0;                       // 0 from a scenario, 1 a fresh start
	char newName[72] = "";
	char filter[128] = "";
	std::vector<std::string> scenarios;      // relative to the scenario folder, without extension
	bool scenariosScanned = false;
	std::string newScenario;
	std::string newError;
	std::unique_ptr<ScenarioBuilder> builder; // (the fresh start's ship, base and date)

	// rename, delete
	bool renaming = false, deleting = false;
	char renameName[72] = "";
	std::string renameError, deleteError;

	// the selected save's picture
	SURFHANDLE image = NULL;
	std::string imageFor;
	DWORD imageW = 0, imageH = 0;
};

#endif // !__WORLDSPAGE_H
