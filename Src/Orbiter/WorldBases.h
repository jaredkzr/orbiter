// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [basebuilder] The bases a session's scenario carries (BEGIN_BASES,
// BaseDoc.h): applied to the planets before the vessels are read, and
// written back on every save. Entries that cannot be applied (an unknown
// planet, a missing base, a name taken) are logged and kept, so a save
// never drops them.
// =======================================================================

#ifndef __WORLDBASES_H
#define __WORLDBASES_H

#include "BaseDoc.h"
#include <iosfwd>
#include <vector>

class PlanetarySystem;

class WorldBases {
public:
	/// Reads the scenario's BEGIN_BASES and applies it in file order (before
	/// the vessels are read). Returns the number of entries not applied
	int Load (const char *scnPath, PlanetarySystem *psys);
	/// Applies entries in order and appends them to Entries(); the number not applied
	int Apply (const std::vector<basedoc::Entry> &entries, PlanetarySystem *psys);
	/// The section (nothing if there are no entries)
	void Write (std::ostream &os) const;
	const std::vector<basedoc::Entry> &Entries () const { return entries; }
	void Clear () { entries.clear (); }

private:
	std::vector<basedoc::Entry> entries;
};

#endif // !__WORLDBASES_H
