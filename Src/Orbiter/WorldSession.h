// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [basebuilder] The world of the session (Orbiter owns one). A session is
// a world session when the file it loaded is one of a world's saves
// (WorldStore.h: <world>/Saves/<save>.scn). Then:
// - before the vessels are read, each Creator class the save lists in
//   BEGIN_SHIPDEFS is mapped to the world's snapshot of its design
//   (generic_vessel::SetClassOverride); a class whose snapshot is missing
//   is left out, its ships named in one message;
// - the saves made into the world (Orbiter::SaveWorld: quicksaves,
//   autosaves, the exit save) carry BEGIN_WORLD and BEGIN_SHIPDEFS, each
//   Creator class in use snapshotted into the world on its first save.
// Saves made elsewhere (oapi.savescenario, ordinary scenarios) carry no
// world sections.
// =======================================================================

#ifndef __WORLDSESSION_H
#define __WORLDSESSION_H

#include <chrono>
#include <iosfwd>
#include <map>
#include <set>
#include <string>
#include <vector>

class WorldSession {
public:
	/// Before the session is made: a world's save sets up its snapshots.
	/// False: the save would have no ship left (err says which were left out)
	bool Begin (const std::string &scnPath, std::string &err);
	/// The session ended: no world, no snapshots in use
	void End ();

	bool Active () const { return !dir.empty (); }
	/// The world's folder (relative to the Orbiter folder where it can be)
	const std::string &Dir () const { return dir; }
	const std::string &Name () const { return name; }

	/// Classes whose ships are left out (their snapshot is missing)
	const std::set<std::string> &SkippedClasses () const { return skippedClasses; }
	/// The ships left out (logged and shown once)
	void ReportSkipped (const std::vector<std::string> &vessels);
	const std::vector<std::string> &Skipped () const { return skipped; }

	/// A save into the world is being written (kind: "quick", "autosave")
	void BeginSave (const std::string &kind) { saving = kind; }
	void EndSave () { saving.clear (); }
	/// The world sections (only while a save into the world is written);
	/// classes: those of the vessels saved
	void WriteSections (std::ostream &os, const std::vector<std::string> &classes);

	/// Real time since the last save into the world is past the autosave interval
	bool AutosaveDue () const;
	/// (a save into the world was made: the interval starts again)
	void Saved ();

	/// [start] Something happened in the world since its last save (it was flown,
	/// a ship put, a base changed): only then the map's exit save is made
	void SetChanged () { changed = true; }
	bool Changed () const { return changed; }
	void ClearChanged () { changed = false; }

	/// [start] The session goes on in another folder of the store: the world
	/// renamed, or the new one of "Save as" (its designs are there already)
	void Rebind (const std::string &newDir, const std::string &newName);

	/// The last save into the world failed: why ("" it did not)
	const std::string &SaveError () const { return saveError; }
	void SetSaveError (const std::string &e) { saveError = e; }
	/// A timed autosave was made (ok) or failed: true if the player is to be
	/// told (the first failure of a run of them)
	bool AutosaveResult (bool ok) { bool tell = !ok && !autosaveFailing; autosaveFailing = !ok; return tell; }

private:
	std::string dir, name, saving;
	std::map<std::string, std::string> hashes; // class -> the snapshot in use
	std::set<std::string> skippedClasses;
	std::vector<std::string> skipped;
	std::chrono::steady_clock::time_point lastSave;
	double intervalMin = 5.0;
	std::string saveError;
	bool autosaveFailing = false;
	bool changed = false;
};

#endif // !__WORLDSESSION_H
