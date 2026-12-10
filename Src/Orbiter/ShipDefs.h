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

struct Entry { std::string cls, hash; };

/// The section (nothing when the list is empty)
void WriteSection (std::ostream &os, const std::vector<Entry> &entries);
/// False: the stream has no section
bool ReadSection (std::istream &is, std::vector<Entry> &entries);

} // namespace shipdefs

#endif // !__SHIPDEFS_H
