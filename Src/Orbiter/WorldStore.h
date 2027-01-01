// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [basebuilder] Worlds on disk: named, continuing games.
//
//   <root>/<Name>/world.cfg        Name, Created, Start, LastPlayed
//   <root>/<Name>/Saves/start.scn  save 0 (never rotated)
//                       autosave-NNNN.scn   the newest few kept
//                       quick-NNNN.scn      quicksaves (never deleted)
//                       change-NNNN.scn     before ships were changed on the map (the newest few kept)
//                       <stem>.jpg          a save's thumbnail (optional)
//   <root>/<Name>/ShipDefs/        Creator ship design snapshots (ShipDefs.h)
//
// Files are written whole or not at all: beside their place (<file>.tmp),
// flushed to the disk, then renamed over it. A write that is cut short
// leaves the file that was there.
//
// The root is "Worlds" (relative to the Orbiter folder) unless
// ORBITER_WORLDS_DIR names another. A save is part of a world when it lies
// in <world>/Saves and <world>/world.cfg exists. Plain file-system code:
// no Orbiter headers (unit tested on its own: Tests/Worlds.Store.cpp).
// =======================================================================

#ifndef __WORLDSTORE_H
#define __WORLDSTORE_H

#include <ctime>
#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

namespace worlds {

struct SaveInfo {
	std::string path;   // the file
	std::string stem;   // "quick-0003"
	std::string kind;   // "start", "autosave", "quick" (or "" for another .scn)
	int number = 0;     // (start: 0)
	std::time_t when = 0; // the file's time
	std::filesystem::file_time_type time {}; // [start] (in full: two saves in one second)
};

struct WorldInfo {
	std::string name, dir;            // its name; its folder
	std::string created, start, lastPlayed; // (as world.cfg has them)
	int format = 2;                   // [start] (0: made before the worlds began anew, December 2026: not listed, left alone)
};

/// The worlds folder: ORBITER_WORLDS_DIR or "Worlds"
std::string Root ();

/// Whether name can be a world's name in root (trimmed; err says why not).
/// except: the world being renamed (its own name, in any case, is allowed)
bool ValidName (const std::string &name, const std::string &root, std::string &err, const std::string &except = std::string ());

/// Make a world: its folder, world.cfg (Start = start) and Saves/start.scn (startText)
bool Create (const std::string &root, const std::string &name, const std::string &start,
	const std::string &startText, WorldInfo &out, std::string &err);

/// A scenario's text as a world's first save: without what ran it as a mission (its script, recording, help page)
std::string StartText (const std::string &scenario);
/// A name for a world made of a title: what cannot be in one left out, free in root
std::string NameFrom (const std::string &root, const std::string &title);

/// The worlds in root, the one played last first
std::vector<WorldInfo> List (const std::string &root);

/// Read one world's world.cfg (false: not a world)
bool Read (const std::string &worldDir, WorldInfo &out);

bool Rename (const std::string &root, const std::string &from, const std::string &to, std::string &err);
bool Remove (const std::string &root, const std::string &name, std::string &err);

/// A copy of a world under another name: its designs and all its saves
bool Duplicate (const std::string &root, const std::string &from, const std::string &to, WorldInfo &out, std::string &err);
/// A new world without saves, with the designs of the world in fromDir ("Save as": the session writes its save)
bool Branch (const std::string &root, const std::string &fromDir, const std::string &to, WorldInfo &out, std::string &err);
/// A name not taken in root: base, else "base 2", "base 3", ...
std::string FreeName (const std::string &root, const std::string &base);

/// Put a file written beside its place there: flushed to the disk, renamed over path.
/// False: tmp is removed, path is as it was
bool Commit (const std::string &tmp, const std::string &path, std::string &err);
/// Write a file whole or not at all
bool WriteWhole (const std::string &path, const std::string &text, std::string &err);

/// Whether a save can be opened: there, and complete (its environment and its ships). err says why not
bool CheckSave (const std::string &path, std::string &err);
/// A world's newest save that can be opened ("" none); damaged: the newer ones that cannot
std::string NewestGood (const std::string &worldDir, std::vector<SaveInfo> *damaged = nullptr);

/// A world's saves, newest first
std::vector<SaveInfo> Saves (const std::string &worldDir);

/// The path for the next save of a kind: Saves/<kind>-NNNN.scn, one past the highest present
std::string NextSavePath (const std::string &worldDir, const std::string &kind);

/// Remove all but the newest `keep` saves of a kind (and their thumbnails); returns
/// the number removed. protect: a save kept whatever its age (the one the
/// session was loaded from: Restart goes back to it)
int RotateAutosaves (const std::string &worldDir, int keep = 5, const std::string &protect = std::string (), const std::string &kind = "autosave");

/// The world a save belongs to ("" none)
std::string WorldOfSave (const std::string &scnPath);

/// Set the world's LastPlayed to now
void Touch (const std::string &worldDir);

/// BEGIN_WORLD .. END_WORLD: the world's name, the save's kind, its real time
void WriteWorldSection (std::ostream &os, const std::string &name, const std::string &kind, std::time_t when);
bool ReadWorldSection (std::istream &is, std::string &name, std::string &kind, std::time_t &when);

} // namespace worlds

#endif // !__WORLDSTORE_H
