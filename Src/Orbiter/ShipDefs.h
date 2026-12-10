// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [basebuilder] Creator ship design snapshots. A world keeps a copy of
// each design (Vessels/<Class>/: vessel.def and the files beside it) that
// its saves use, by content hash, in <world>/ShipDefs/<Class>@<hash>/, so an
// old save flies the design it was saved with even after the ship is
// edited or deleted in Creator. A save lists the snapshots its vessels use
// in BEGIN_SHIPDEFS:
//
//   BEGIN_SHIPDEFS
//     SHIP <Class> <hash>
//   END_SHIPDEFS
//
// The hash (FNV-1a 64, 16 hex digits) covers every file of the class
// folder but Creator's working state (flights/, hangar.cfg); the copy
// holds the same files. Plain file-system code: no Orbiter headers.
// =======================================================================

#ifndef __SHIPDEFS_H
#define __SHIPDEFS_H

#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

namespace shipdefs {

/// The design's hash ("" when the folder has no vessel.def)
std::string HashDir (const std::string &classDir);

/// Copy the design in classDir into the world's ShipDefs unless that
/// version is there already; hash: its hash. False: err says why
bool Snapshot (const std::string &worldDir, const std::string &cls, const std::string &classDir,
	std::string &hash, std::string &err);

/// <worldDir>/ShipDefs/<cls>@<hash>
std::string SnapshotDir (const std::string &worldDir, const std::string &cls, const std::string &hash);

/// A member class of a staged ship ("Cls/S1": Vessels/Cls/S1/vessel.def) is
/// part of its ship's design: its root class, and its path in the design
std::string ClassRoot (const std::string &cls);  // "Cls/S1" -> "Cls"
std::string MemberPath (const std::string &cls); // "Cls/S1" -> "S1" ("" for a root class)

/// The class of each ship in a scenario's BEGIN_SHIPS ("name:class"; a ship without one is its own)
std::vector<std::string> ShipClasses (std::istream &is);

struct Entry { std::string cls, hash; };

/// The section (nothing when the list is empty)
void WriteSection (std::ostream &os, const std::vector<Entry> &entries);
/// False: the stream has no section
bool ReadSection (std::istream &is, std::vector<Entry> &entries);

/// A world's save 0 (made from a scenario or a fresh start): each design its
/// ships use (defPath: a class's vessel.def, "" for a stock class)
/// snapshotted into the world and listed in a BEGIN_SHIPDEFS put before
/// BEGIN_SHIPS; out: the text (as it was when there is none). False: err
bool AddSnapshots (const std::string &worldDir, const std::string &text,
	const std::function<std::string (const std::string &)> &defPath, std::string &out, std::string &err);

} // namespace shipdefs

#endif // !__SHIPDEFS_H
