// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [basebuilder] The bases a session's scenario carries (BEGIN_BASES,
// BaseDoc.h), written back on every save.
//
// They are applied while the world is made: each planet, once it has read
// its stock bases and before it sets them up (Planet::Setup: their
// elevation, objects, decks and dry land; the terrain's levelling is made
// from the bases then), takes the entries for it (ApplyToPlanet). So a
// saved base is set up as a stock one, and nothing is made from a stock
// base an entry replaces or removes. Entries that cannot be applied (an
// unknown planet, a missing base, a name taken) are logged and kept, and so
// is the text of a damaged section: a save never drops them.
// =======================================================================

#ifndef __WORLDBASES_H
#define __WORLDBASES_H

#include "BaseDoc.h"
#include <iosfwd>
#include <string>
#include <vector>

class Planet;
class Base;

class WorldBases {
public:
	/// Before the world is made: reads the scenario's BEGIN_BASES (none: no
	/// entries) and makes this the set the planets take theirs from
	void Begin (const char *scnPath);
	/// A planet's entries, in file order (Planet constructor, before its Setup)
	static void ApplyToPlanet (Planet *planet);
	/// After the world is made: logs the entries whose planet never came,
	/// shows one notification if any entry or the section could not be
	/// used. Returns the number of entries not applied
	int End ();

	/// The section (nothing if there are no entries)
	void Write (std::ostream &os) const;
	const std::vector<basedoc::Entry> &Entries () const { return entries; }
	/// A live edit made (BaseEdit): the entries kept current. oldName: the
	/// base's name before (empty: made now); nw: the base now (null:
	/// deleted); stock: the base was made from Config/. A stock base edited
	/// or removed: EDIT / REMOVE; a base made in a session: NEW, updated by
	/// its edits, dropped when it is deleted
	void Record (const Planet *pl, const std::string &oldName, const Base *nw, bool stock);
	void Clear ();

private:
	void Apply (Planet *planet);
	std::vector<basedoc::Entry> entries;
	std::vector<int> state;    // per entry: 0 not yet, 1 applied, -1 failed
	std::string rawTail;       // a damaged section's unread text (written back)
	std::string parseError;    // ("" none)
	static WorldBases *making; // the set the planets take theirs from (while the world is made)
};

#endif // !__WORLDBASES_H
