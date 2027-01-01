// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "WorldStore.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <cstring>
#include <fstream>
#include <sstream>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace worlds {

namespace {

std::string Trim (const std::string &s)
{
	size_t a = s.find_first_not_of (" \t\r\n");
	if (a == std::string::npos) return std::string ();
	size_t b = s.find_last_not_of (" \t\r\n");
	return s.substr (a, b - a + 1);
}

std::string Lower (std::string s)
{
	for (char &c : s) c = (char)std::tolower ((unsigned char)c);
	return s;
}

std::string NowText ()
{
	std::time_t t = std::time (nullptr);
	std::tm tm {};
#ifdef _WIN32
	gmtime_s (&tm, &t);
#else
	gmtime_r (&t, &tm);
#endif
	char buf[32];
	std::strftime (buf, sizeof (buf), "%Y-%m-%d %H:%M", &tm);
	return buf;
}

bool WriteCfg (const fs::path &dir, const WorldInfo &w)
{
	std::string err;
	return WriteWhole ((dir / "world.cfg").string (), "Name = " + w.name + "\nCreated = " + w.created +
		"\nStart = " + w.start + "\nLastPlayed = " + w.lastPlayed + "\n" + (w.format ? "Format = " + std::to_string (w.format) + "\n" : std::string ()), err);
}

std::time_t ToTimeT (fs::file_time_type t)
{
	using namespace std::chrono;
	auto sys = time_point_cast<system_clock::duration> (t - fs::file_time_type::clock::now () + system_clock::now ());
	return system_clock::to_time_t (sys);
}

/// "<kind>-NNNN" -> kind, number (false: not that form)
bool ParseStem (const std::string &stem, std::string &kind, int &number)
{
	if (stem == "start") { kind = "start"; number = 0; return true; }
	size_t d = stem.rfind ('-');
	if (d == std::string::npos || d + 1 >= stem.size ()) return false;
	for (size_t i = d + 1; i < stem.size (); i++) if (!std::isdigit ((unsigned char)stem[i])) return false;
	kind = stem.substr (0, d);
	if (kind != "autosave" && kind != "quick" && kind != "change") return false;
	number = std::atoi (stem.c_str () + d + 1);
	return true;
}

} // namespace

std::string Root ()
{
	const char *e = std::getenv ("ORBITER_WORLDS_DIR");
	return e && *e ? std::string (e) : std::string ("Worlds");
}

bool ValidName (const std::string &name0, const std::string &root, std::string &err, const std::string &except)
{
	std::string name = Trim (name0);
	if (name.empty ()) { err = "A world needs a name."; return false; }
	if (name.size () > 64) { err = "The name is too long (64 characters at most)."; return false; }
	if (name == "." || name == "..") { err = "That name cannot be used."; return false; }
	if (name.find_first_of ("/\\:*?\"<>|") != std::string::npos) { err = "A name cannot contain / \\ : * ? \" < > |"; return false; }
	for (char c : name) if ((unsigned char)c < 32) { err = "The name contains a control character."; return false; }
	std::string low = Lower (name);
	if (!except.empty () && Lower (except) == low) return true;
	std::error_code ec;
	for (const auto &e : fs::directory_iterator (root, ec)) {
		if (Lower (e.path ().filename ().string ()) == low) { err = "There is already a world called " + e.path ().filename ().string () + "."; return false; }
	}
	return true;
}

bool Create (const std::string &root, const std::string &name0, const std::string &start,
	const std::string &startText, WorldInfo &out, std::string &err)
{
	if (!ValidName (name0, root, err)) return false;
	std::string name = Trim (name0);
	fs::path dir = fs::path (root) / name;
	std::error_code ec;
	fs::create_directories (dir / "Saves", ec);
	if (ec) { err = "Cannot make the world's folder: " + ec.message (); return false; }
	WorldInfo w;
	w.name = name;
	w.dir = dir.string ();
	w.created = w.lastPlayed = NowText ();
	w.start = start;
	if (!WriteWhole ((dir / "Saves" / "start.scn").string (), startText, err) || !WriteCfg (dir, w)) {
		fs::remove_all (dir, ec);
		err = "Cannot write the world's files.";
		return false;
	}
	out = w;
	return true;
}

std::string StartText (const std::string &scenario)
{
	std::istringstream is (scenario);
	std::string out, line;
	bool env = false;
	while (std::getline (is, line)) {
		const std::string t = Trim (line), key = t.substr (0, t.find_first_of (" \t"));
		if (t == "BEGIN_ENVIRONMENT") env = true;
		else if (t == "END_ENVIRONMENT") env = false;
		if (env && (key == "Script" || key == "Playback" || key == "Help")) continue;
		out += line + "\n";
	}
	return out;
}

std::string NameFrom (const std::string &root, const std::string &title)
{
	std::string n;
	for (char c : title) if ((unsigned char)c >= 32 && !std::strchr ("/\\:*?\"<>|#", c)) n += c;
	n = Trim (n);
	if (n.size () > 56) { // (room for a number; not in the middle of a letter)
		size_t e = 56;
		while (e && ((unsigned char)n[e] & 0xC0) == 0x80) e--;
		n = Trim (n.substr (0, e));
	}
	if (n.empty () || n == "." || n == "..") n = "My world";
	return FreeName (root, n);
}

bool Read (const std::string &worldDir, WorldInfo &out)
{
	std::ifstream f (fs::path (worldDir) / "world.cfg");
	if (!f) return false;
	WorldInfo w;
	w.dir = worldDir;
	w.format = 0;
	std::string line;
	while (std::getline (f, line)) {
		size_t eq = line.find ('=');
		if (eq == std::string::npos) continue;
		std::string k = Trim (line.substr (0, eq)), v = Trim (line.substr (eq + 1));
		if      (k == "Name") w.name = v;
		else if (k == "Created") w.created = v;
		else if (k == "Start") w.start = v;
		else if (k == "LastPlayed") w.lastPlayed = v;
		else if (k == "Format") w.format = std::atoi (v.c_str ());
	}
	if (w.name.empty ()) w.name = fs::path (worldDir).filename ().string ();
	out = w;
	return true;
}

std::vector<WorldInfo> List (const std::string &root)
{
	std::vector<WorldInfo> v;
	std::error_code ec;
	for (const auto &e : fs::directory_iterator (root, ec)) {
		if (!e.is_directory (ec)) continue;
		WorldInfo w;
		if (Read (e.path ().string (), w) && w.format >= 2) v.push_back (w);
	}
	std::sort (v.begin (), v.end (), [](const WorldInfo &a, const WorldInfo &b) {
		if (a.lastPlayed != b.lastPlayed) return a.lastPlayed > b.lastPlayed; // (YYYY-MM-DD HH:MM sorts as text)
		return Lower (a.name) < Lower (b.name);
	});
	return v;
}

bool Rename (const std::string &root, const std::string &from, const std::string &to0, std::string &err)
{
	fs::path src = fs::path (root) / from;
	WorldInfo w;
	if (!Read (src.string (), w)) { err = "There is no world called " + from + "."; return false; }
	if (!ValidName (to0, root, err, from)) return false;
	std::string to = Trim (to0);
	fs::path dst = fs::path (root) / to;
	std::error_code ec;
	if (to != from) {
		if (Lower (to) == Lower (from)) { // (a case change: through a temporary name, for case-insensitive file systems)
			fs::path tmp = fs::path (root) / (from + ".renaming");
			fs::rename (src, tmp, ec);
			if (!ec) fs::rename (tmp, dst, ec);
		} else fs::rename (src, dst, ec);
		if (ec) { err = "Cannot rename the world's folder: " + ec.message (); return false; }
	}
	w.name = to;
	w.dir = dst.string ();
	if (!WriteCfg (dst, w)) { err = "Cannot write world.cfg."; return false; }
	return true;
}

bool Remove (const std::string &root, const std::string &name, std::string &err)
{
	fs::path dir = fs::path (root) / name;
	WorldInfo w;
	if (name.empty () || !Read (dir.string (), w)) { err = "There is no world called " + name + "."; return false; }
	std::error_code ec;
	fs::remove_all (dir, ec);
	if (ec) { err = "Cannot delete the world: " + ec.message (); return false; }
	return true;
}

bool Commit (const std::string &tmp, const std::string &path, std::string &err)
{
	std::error_code ec;
#ifndef _WIN32
	// (on the disk before it takes the old file's place: a power cut would leave an empty one)
	int fd = ::open (tmp.c_str (), O_RDONLY);
	if (fd < 0 || ::fsync (fd) != 0) {
		if (fd >= 0) ::close (fd);
		fs::remove (tmp, ec);
		err = "Cannot write " + path + ".";
		return false;
	}
	::close (fd);
#endif
	fs::rename (tmp, path, ec);
	if (ec) {
		err = "Cannot write " + path + ": " + ec.message ();
		fs::remove (tmp, ec);
		return false;
	}
	return true;
}

bool WriteWhole (const std::string &path, const std::string &text, std::string &err)
{
	const std::string tmp = path + ".tmp";
	std::ofstream f (tmp, std::ios::binary | std::ios::trunc);
	f << text;
	f.close ();
	if (!f) {
		std::error_code ec;
		fs::remove (tmp, ec);
		err = "Cannot write " + path + ".";
		return false;
	}
	return Commit (tmp, path, err);
}

bool Duplicate (const std::string &root, const std::string &from, const std::string &to0, WorldInfo &out, std::string &err)
{
	WorldInfo w;
	const fs::path src = fs::path (root) / from;
	if (from.empty () || !Read (src.string (), w)) { err = "There is no world called " + from + "."; return false; }
	if (!ValidName (to0, root, err)) return false;
	const std::string to = Trim (to0);
	const fs::path dst = fs::path (root) / to;
	std::error_code ec;
	fs::copy (src, dst, fs::copy_options::recursive, ec);
	if (!ec) { // (the saves keep their times: which is the newest)
		for (const auto &e : fs::directory_iterator (src / "Saves", ec)) {
			std::error_code e2;
			fs::last_write_time (dst / "Saves" / e.path ().filename (), fs::last_write_time (e.path (), e2), e2);
		}
	}
	w.name = to;
	w.dir = dst.string ();
	w.created = w.lastPlayed = NowText ();
	if (ec || !WriteCfg (dst, w)) {
		err = "Cannot copy the world" + (ec ? ": " + ec.message () : std::string ("."));
		fs::remove_all (dst, ec);
		return false;
	}
	out = w;
	return true;
}

bool Branch (const std::string &root, const std::string &fromDir, const std::string &to0, WorldInfo &out, std::string &err)
{
	if (!ValidName (to0, root, err)) return false;
	WorldInfo from, w;
	Read (fromDir, from);
	w.name = Trim (to0);
	const fs::path dst = fs::path (root) / w.name;
	w.dir = dst.string ();
	w.created = w.lastPlayed = NowText ();
	w.start = from.name;
	std::error_code ec;
	fs::create_directories (dst / "Saves", ec);
	if (!ec && fs::is_directory (fs::path (fromDir) / "ShipDefs")) fs::copy (fs::path (fromDir) / "ShipDefs", dst / "ShipDefs", fs::copy_options::recursive, ec);
	if (ec || !WriteCfg (dst, w)) {
		err = "Cannot make the world's folder" + (ec ? ": " + ec.message () : std::string ("."));
		fs::remove_all (dst, ec);
		return false;
	}
	out = w;
	return true;
}

std::string FreeName (const std::string &root, const std::string &base)
{
	std::string err;
	if (ValidName (base, root, err)) return base;
	for (int n = 2; n < 10000; n++) {
		std::string s = base + " " + std::to_string (n);
		if (ValidName (s, root, err)) return s;
	}
	return base;
}

bool CheckSave (const std::string &path, std::string &err)
{
	std::error_code ec;
	if (!fs::is_regular_file (path, ec)) { err = "The save is missing."; return false; }
	std::ifstream f (path, std::ios::binary);
	if (!f) { err = "The save cannot be read."; return false; }
	std::string line;
	bool env = false, ships = false, shipsEnd = false, envEnd = false;
	while (std::getline (f, line)) {
		if (line.find ('\0') != std::string::npos) { err = "The save is damaged."; return false; }
		const std::string t = Trim (line);
		if (t == "BEGIN_ENVIRONMENT") env = true;
		else if (t == "END_ENVIRONMENT") envEnd = env;
		else if (t == "BEGIN_SHIPS") ships = true;
		else if (t == "END_SHIPS") shipsEnd = ships;
	}
	if (f.bad ()) { err = "The save cannot be read."; return false; }
	if (!envEnd || !shipsEnd) { err = ships || env ? "The save is incomplete." : "The save is empty or damaged."; return false; }
	return true;
}

std::string NewestGood (const std::string &worldDir, std::vector<SaveInfo> *damaged)
{
	std::string err;
	for (const SaveInfo &s : Saves (worldDir)) {
		if (CheckSave (s.path, err)) return s.path;
		if (damaged) damaged->push_back (s);
	}
	return std::string ();
}

std::vector<SaveInfo> Saves (const std::string &worldDir)
{
	std::vector<SaveInfo> v;
	std::error_code ec;
	for (const auto &e : fs::directory_iterator (fs::path (worldDir) / "Saves", ec)) {
		if (!e.is_regular_file (ec) || e.path ().extension () != ".scn") continue;
		SaveInfo s;
		s.path = e.path ().string ();
		s.stem = e.path ().stem ().string ();
		if (!ParseStem (s.stem, s.kind, s.number)) s.kind.clear (), s.number = 0;
		s.time = e.last_write_time (ec), s.when = ToTimeT (s.time);
		v.push_back (s);
	}
	std::sort (v.begin (), v.end (), [](const SaveInfo &a, const SaveInfo &b) {
		if (a.time != b.time) return a.time > b.time;
		if (a.kind != b.kind) return a.kind == "start" ? false : b.kind == "start" ? true : a.kind < b.kind;
		return a.number > b.number;
	});
	return v;
}

std::string NextSavePath (const std::string &worldDir, const std::string &kind)
{
	int top = 0;
	for (const SaveInfo &s : Saves (worldDir))
		if (s.kind == kind) top = std::max (top, s.number);
	char name[64];
	snprintf (name, sizeof (name), "%s-%04d.scn", kind.c_str (), top + 1);
	return (fs::path (worldDir) / "Saves" / name).string ();
}

int RotateAutosaves (const std::string &worldDir, int keep, const std::string &protect, const std::string &kind)
{
	std::error_code ec;
	auto same = [&](const std::string &a) {
		return !protect.empty () && fs::weakly_canonical (fs::absolute (a, ec), ec) == fs::weakly_canonical (fs::absolute (protect, ec), ec);
	};
	std::vector<SaveInfo> autos;
	for (const SaveInfo &s : Saves (worldDir)) if (s.kind == kind && !same (s.path)) autos.push_back (s);
	// (by number: the newest are the highest, whatever the files' times)
	std::sort (autos.begin (), autos.end (), [](const SaveInfo &a, const SaveInfo &b) { return a.number > b.number; });
	int removed = 0;
	for (size_t i = (size_t)std::max (keep, 0); i < autos.size (); i++) {
		fs::path p (autos[i].path);
		if (fs::remove (p, ec)) removed++;
		fs::remove (fs::path (p).replace_extension (".jpg"), ec);
	}
	return removed;
}

std::string WorldOfSave (const std::string &scnPath)
{
	fs::path p (scnPath);
	fs::path saves = p.parent_path ();
	if (saves.filename () != "Saves") return std::string ();
	fs::path world = saves.parent_path ();
	std::error_code ec;
	if (!fs::is_regular_file (world / "world.cfg", ec)) return std::string ();
	return world.string ();
}

void Touch (const std::string &worldDir)
{
	WorldInfo w;
	if (!Read (worldDir, w)) return;
	w.lastPlayed = NowText ();
	WriteCfg (worldDir, w);
}

void WriteWorldSection (std::ostream &os, const std::string &name, const std::string &kind, std::time_t when)
{
	os << "BEGIN_WORLD\n"
	   << "  NAME " << name << "\n"
	   << "  KIND " << kind << "\n"
	   << "  SAVED " << (long long)when << "\n"
	   << "END_WORLD\n";
}

bool ReadWorldSection (std::istream &is, std::string &name, std::string &kind, std::time_t &when)
{
	std::string line;
	bool in = false, found = false;
	while (std::getline (is, line)) {
		std::string t = Trim (line);
		if (!in) {
			if (t == "BEGIN_WORLD") in = found = true;
			continue;
		}
		if (t == "END_WORLD") break;
		size_t sp = t.find (' ');
		std::string k = t.substr (0, sp), v = sp == std::string::npos ? std::string () : Trim (t.substr (sp + 1));
		if      (k == "NAME") name = v;
		else if (k == "KIND") kind = v;
		else if (k == "SAVED") when = (std::time_t)std::atoll (v.c_str ());
	}
	return found;
}

} // namespace worlds
