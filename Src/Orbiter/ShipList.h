// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [start] The ships a player can put into the world: the prebuilt ones, as
// Config/Launchpad/Ships.cfg lists them (its format is in the file), then
// those of add-ons (vessel configurations in neither of its lists). Ships
// defined by data (Vessels/<Class>/vessel.def, made in the hangar) are not
// offered; a save that holds one loads as ever.
// =======================================================================

#ifndef __SHIPLIST_H
#define __SHIPLIST_H

#include <iosfwd>
#include <string>
#include <vector>

namespace shiplist {

	enum Where { PAD = 1, RUNWAY = 2, GROUND = 4, ORBIT = 8 };

	struct Ship {
		std::string cls;      // as scenarios name it
		std::string prefix;   // of its ships' names (GL: GL-01, GL-02, ...)
		std::string title, line;
		int where = 0;        // the places it can stand at
		std::vector<std::string> ground; // its lines in a save when it stands on the ground (the gear down)
		std::vector<std::string> first;  // its lines in a new world's first save (the DG-V's checklist at hand)
		std::string picture;  // the file ("" none)
		bool addon = false;
	};

	struct Lists { std::vector<Ship> ships; std::vector<std::string> hidden; };
	/// Ships.cfg's text (lines it cannot read are left out)
	Lists Parse (std::istream &is);
	/// The ships offered of the classes there are: the list's in its order, then the others
	std::vector<Ship> Offered (const Lists &l, const std::vector<std::string> &classes);
	/// Both, from the configuration folder ('/'-separated)
	std::vector<Ship> Load (const std::string &cfgDir);
	/// The list's entry of a class (null: none)
	const Ship *Find (const std::vector<Ship> &l, const std::string &cls);

}

#endif // !__SHIPLIST_H
