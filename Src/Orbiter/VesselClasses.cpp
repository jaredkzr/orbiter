// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "VesselClasses.h"
#include "VesselDef.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace vesselclasses {

	bool Same (const std::string &a, const std::string &b)
	{
		if (a.size () != b.size ()) return false;
		for (size_t i = 0; i < a.size (); i++) if (tolower ((unsigned char)a[i]) != tolower ((unsigned char)b[i])) return false;
		return true;
	}

	namespace {
		std::string Trim (const std::string &s)
		{
			size_t a = s.find_first_not_of (" \t\r\n"), b = s.find_last_not_of (" \t\r\n");
			return a == std::string::npos ? "" : s.substr (a, b - a + 1);
		}
		// the value of "Key = value" in a configuration file ("" none; comments after ';' dropped)
		std::string Item (const std::string &file, const char *key)
		{
			std::ifstream ifs (file);
			std::string line;
			while (std::getline (ifs, line)) {
				size_t c = line.find (';');
				if (c != std::string::npos) line.erase (c);
				size_t e = line.find ('=');
				if (e == std::string::npos) continue;
				if (Same (Trim (line.substr (0, e)), key)) return Trim (line.substr (e + 1));
			}
			return "";
		}
	}

	std::vector<Class> List (const std::string &cfgDir)
	{
		std::vector<Class> found;
		std::error_code ec;
		std::string root = cfgDir + "/Vessels";
		for (auto it = fs::recursive_directory_iterator (root, ec); !ec && it != fs::recursive_directory_iterator (); it.increment (ec)) {
			if (!it->is_regular_file (ec) || it->path ().extension () != ".cfg") continue;
			if (Same (Item (it->path ().string (), "EditorCreate"), "FALSE")) continue;
			std::string rel = fs::relative (it->path (), root, ec).replace_extension ("").generic_string ();
			if (rel.empty ()) continue;
			Class c;
			c.name = c.label = rel;
			c.file = it->path ().generic_string ();
			found.push_back (c);
		}
		// Vessels/<Class>/vessel.def (beside the Orbiter folder's Config)
		for (auto it = fs::directory_iterator ("Vessels", ec); !ec && it != fs::directory_iterator (); it.increment (ec)) {
			if (!it->is_directory (ec)) continue;
			fs::path file = it->path () / "vessel.def";
			if (!fs::exists (file, ec)) continue;
			vdef::VesselDef def;
			std::vector<vdef::Finding> f;
			if (!vdef::ParseFile (file.generic_string (), def, f)) continue; // (a broken definition: not offered)
			Class c;
			c.def = true;
			c.name = it->path ().filename ().generic_string ();
			c.label = def.meta.title.empty () ? c.name : def.meta.title + "  (" + c.name + ")";
			c.file = file.generic_string ();
			c.description = def.meta.description;
			auto st = def.extra.find ("stack");
			c.staged = st != def.extra.end () && st->is_object () && st->contains ("members") && (*st)["members"].is_array () && !(*st)["members"].empty ();
			if (!def.meta.thumbnail.empty ()) {
				fs::path t = it->path () / def.meta.thumbnail;
				if (fs::exists (t, ec)) c.thumbnail = t.generic_string ();
			}
			auto same = std::find_if (found.begin (), found.end (), [&](const Class &o) { return Same (o.name, c.name); });
			if (same != found.end ()) *same = c;
			else found.push_back (c);
		}
		// alphabetical as a player reads it: case-insensitive (byte order put "DeltaGliderV" before the stock
		// "Deltaglider", and every lower-case class after all upper-case ones); bytes break ties
		std::sort (found.begin (), found.end (), [](const Class &a, const Class &b) {
			auto lo = [](unsigned char ch) { return std::tolower (ch); };
			bool less = std::lexicographical_compare (a.name.begin (), a.name.end (), b.name.begin (), b.name.end (),
				[&](char x, char y) { return lo ((unsigned char)x) < lo ((unsigned char)y); });
			bool more = std::lexicographical_compare (b.name.begin (), b.name.end (), a.name.begin (), a.name.end (),
				[&](char x, char y) { return lo ((unsigned char)x) < lo ((unsigned char)y); });
			return less || (!more && a.name < b.name);
		});
		return found;
	}

}
