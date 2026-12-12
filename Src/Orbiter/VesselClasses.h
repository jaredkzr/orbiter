// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// [basebuilder] M6 The vessel classes a new ship can be made of, as the
// launchpad's scenario builder and the launch dialog offer them: the
// configuration files below Config/Vessels (not those marked
// EditorCreate = FALSE: parts of other vessels), by their path there,
// and the data-defined classes (Vessels/<name>/vessel.def; a definition
// wins over a file of the same name), by their title. A staged ship's
// members (in its folder's sub-folders) are not listed: they are made
// with it.
// =======================================================================

#ifndef __VESSELCLASSES_H
#define __VESSELCLASSES_H

#include <string>
#include <vector>

namespace vesselclasses {

	struct Class {
		std::string name;   // as scenarios name it
		std::string label;  // as a list shows it (a definition's title and its name)
		std::string file;   // its configuration file, or its vessel.def
		bool def = false;   // defined by data
		std::string description, thumbnail; // (a definition's meta; the thumbnail's path)
		bool staged = false; // (a definition with a stack: its members are made with it)
	};

	/// The classes, sorted by name (cfgDir: the configuration folder, '/'-separated)
	std::vector<Class> List (const std::string &cfgDir);

	/// Case-insensitive match of a class name
	bool Same (const std::string &a, const std::string &b);

}

#endif // !__VESSELCLASSES_H
