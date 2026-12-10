// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "WorldSession.h"
#include "WorldStore.h"
#include "ShipDefs.h"
#include "GenericVessel.h"
#include "Orbiter.h"
#include "Log.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
extern Orbiter *g_pOrbiter;

namespace {

std::string Trim (const std::string &s)
{
	size_t a = s.find_first_not_of (" \t\r\n");
	if (a == std::string::npos) return std::string ();
	return s.substr (a, s.find_last_not_of (" \t\r\n") - a + 1);
}

/// The classes of the save's ships, one per ship ("name:class"; a ship without a class is its own)
std::vector<std::string> ShipClasses (std::istream &is)
{
	std::vector<std::string> v;
	std::string line;
	bool in = false, block = false;
	while (std::getline (is, line)) {
		std::string t = Trim (line);
		if (!in) { if (t == "BEGIN_SHIPS") in = true; continue; }
		if (t == "END_SHIPS") break;
		if (block) { if (t == "END") block = false; continue; }
		if (t.empty ()) continue;
		size_t c = t.find (':');
		v.push_back (Trim (c == std::string::npos ? t : t.substr (c + 1)));
		block = true;
	}
	return v;
}

/// a path relative to the Orbiter folder where it can be (meshes beside a
/// definition are named relative to Meshes/)
std::string Relative (const std::string &p)
{
	std::error_code ec;
	fs::path r = fs::relative (p, fs::current_path (ec), ec);
	if (ec || r.empty () || *r.begin () == "..") return fs::path (p).generic_string ();
	return r.generic_string ();
}

} // namespace

bool WorldSession::Begin (const std::string &scnPath, std::string &err)
{
	End ();
	std::string w = worlds::WorldOfSave (scnPath);
	if (w.empty ()) return true; // (an ordinary scenario)
	worlds::WorldInfo info;
	worlds::Read (w, info);
	dir = Relative (w);
	name = info.name;
	const char *e = std::getenv ("ORBITER_WORLD_AUTOSAVE_MIN");
	intervalMin = e && *e ? std::atof (e) : g_pOrbiter->Cfg ()->CfgLogicPrm.WorldAutosaveMin;
	lastSave = std::chrono::steady_clock::now ();

	std::ifstream ifs (scnPath);
	std::vector<shipdefs::Entry> defs;
	shipdefs::ReadSection (ifs, defs);
	for (const shipdefs::Entry &d : defs) {
		std::string snap = shipdefs::SnapshotDir (dir, d.cls, d.hash);
		std::error_code ec;
		if (fs::is_regular_file (fs::path (snap) / "vessel.def", ec)) {
			generic_vessel::SetClassOverride (d.cls, fs::path (snap).generic_string () + "/vessel.def");
			hashes[d.cls] = d.hash;
		} else {
			skippedClasses.insert (d.cls);
			LOGOUT_WARN ("World %s: no design %s@%s in its ShipDefs: its ships are left out", name.c_str (), d.cls.c_str (), d.hash.c_str ());
		}
	}
	LOGOUT ("World: %s (%s), %d ship design(s) from its snapshots", name.c_str (), dir.c_str (), (int)hashes.size ());

	if (!skippedClasses.empty ()) {
		ifs.clear ();
		ifs.seekg (0);
		std::vector<std::string> cls = ShipClasses (ifs);
		bool left = std::any_of (cls.begin (), cls.end (), [this](const std::string &c) { return !skippedClasses.count (c); });
		if (!left) {
			std::string list;
			for (const std::string &c : skippedClasses) list += (list.empty () ? "" : ", ") + c;
			err = "World: no ship left in this save: the designs of " + list + " are missing from the world's ShipDefs";
			End ();
			return false;
		}
	}
	return true;
}

void WorldSession::End ()
{
	if (!dir.empty () || !hashes.empty ()) generic_vessel::ClearClassOverrides ();
	dir.clear ();
	name.clear ();
	saving.clear ();
	hashes.clear ();
	skippedClasses.clear ();
	skipped.clear ();
}

void WorldSession::ReportSkipped (const std::vector<std::string> &vessels)
{
	skipped = vessels;
	if (vessels.empty ()) return;
	std::string list;
	for (const std::string &v : vessels) list += (list.empty () ? "" : ", ") + v;
	LOGOUT_WARN ("World %s: ships left out of this save (their designs are missing): %s", name.c_str (), list.c_str ());
	oapiAddNotification (OAPINOTIF_WARNING, "Ships left out of this save", ("Their designs are missing from the world: " + list).c_str ());
}

void WorldSession::WriteSections (std::ostream &os, const std::vector<std::string> &classes)
{
	if (!Active () || saving.empty ()) return;
	worlds::WriteWorldSection (os, name, saving, std::time (nullptr));
	std::set<std::string> uniq (classes.begin (), classes.end ());
	std::vector<shipdefs::Entry> defs;
	for (const std::string &cls : uniq) {
		auto it = hashes.find (cls);
		if (it == hashes.end ()) {
			std::string def = generic_vessel::DefPath (cls.c_str ());
			if (def.empty ()) continue; // (a stock class: not copied)
			std::string hash, err;
			if (!shipdefs::Snapshot (dir, cls, fs::path (def).parent_path ().string (), hash, err)) {
				LOGOUT_WARN ("World %s: design of %s not kept: %s", name.c_str (), cls.c_str (), err.c_str ());
				continue;
			}
			generic_vessel::SetClassOverride (cls, fs::path (shipdefs::SnapshotDir (dir, cls, hash)).generic_string () + "/vessel.def");
			it = hashes.emplace (cls, hash).first;
		}
		defs.push_back ({ cls, it->second });
	}
	shipdefs::WriteSection (os, defs);
}

bool WorldSession::AutosaveDue () const
{
	if (!Active () || intervalMin <= 0.0) return false;
	return std::chrono::steady_clock::now () - lastSave >= std::chrono::duration<double> (intervalMin * 60.0);
}

void WorldSession::Saved ()
{
	lastSave = std::chrono::steady_clock::now ();
}
