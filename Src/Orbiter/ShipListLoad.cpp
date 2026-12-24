// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// [start] The ship list read from the installation (ShipList.h; apart from
// its model, which is tested without Orbiter)

#include "ShipList.h"
#include "VesselClasses.h"
#include <filesystem>
#include <fstream>

namespace shiplist {

std::vector<Ship> Load (const std::string &cfgDir)
{
	const std::string dir = cfgDir + "/Launchpad/";
	std::ifstream ifs (dir + "Ships.cfg");
	std::vector<std::string> classes;
	for (const vesselclasses::Class &c : vesselclasses::List (cfgDir)) if (!c.def) classes.push_back (c.name);
	std::vector<Ship> l = Offered (Parse (ifs), classes);
	std::error_code ec;
	for (Ship &s : l) {
		const std::string p = dir + "Ships/" + s.cls + ".jpg";
		if (std::filesystem::exists (p, ec)) s.picture = p;
	}
	return l;
}

} // namespace shiplist
