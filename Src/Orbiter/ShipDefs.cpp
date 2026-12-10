// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "ShipDefs.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <set>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace shipdefs {

namespace {

/// The design's files, relative to the folder (generic separators), sorted
std::vector<std::string> DesignFiles (const fs::path &dir)
{
	std::vector<std::string> v;
	std::error_code ec;
	for (auto it = fs::recursive_directory_iterator (dir, ec); !ec && it != fs::recursive_directory_iterator (); it.increment (ec)) {
		std::string rel = fs::relative (it->path (), dir, ec).generic_string ();
		if (it->is_directory (ec)) {
			if (rel == "flights") it.disable_recursion_pending ();
			continue;
		}
		if (!it->is_regular_file (ec) || rel == "hangar.cfg") continue;
		v.push_back (rel);
	}
	std::sort (v.begin (), v.end ());
	return v;
}

struct Fnv {
	uint64_t h = 1469598103934665603ull;
	void Add (const char *p, size_t n) { for (size_t i = 0; i < n; i++) { h ^= (unsigned char)p[i]; h *= 1099511628211ull; } }
};

std::string Trim (const std::string &s)
{
	size_t a = s.find_first_not_of (" \t\r\n");
	if (a == std::string::npos) return std::string ();
	return s.substr (a, s.find_last_not_of (" \t\r\n") - a + 1);
}

} // namespace

std::string HashDir (const std::string &classDir)
{
	fs::path dir (classDir);
	std::error_code ec;
	if (!fs::is_regular_file (dir / "vessel.def", ec)) return std::string ();
	Fnv f;
	char buf[65536];
	for (const std::string &rel : DesignFiles (dir)) {
		f.Add (rel.c_str (), rel.size () + 1); // (with its 0: names and contents kept apart)
		std::ifstream in (dir / rel, std::ios::binary);
		uint64_t n = 0;
		while (in.read (buf, sizeof (buf)) || in.gcount () > 0) {
			f.Add (buf, (size_t)in.gcount ());
			n += (uint64_t)in.gcount ();
		}
		f.Add ((const char *)&n, sizeof (n));
	}
	char hex[17];
	snprintf (hex, sizeof (hex), "%016llx", (unsigned long long)f.h);
	return hex;
}

std::string SnapshotDir (const std::string &worldDir, const std::string &cls, const std::string &hash)
{
	return (fs::path (worldDir) / "ShipDefs" / (cls + "@" + hash)).string ();
}

bool Snapshot (const std::string &worldDir, const std::string &cls, const std::string &classDir,
	std::string &hash, std::string &err)
{
	hash = HashDir (classDir);
	if (hash.empty ()) { err = "No design for " + cls + " in " + classDir; return false; }
	fs::path dst (SnapshotDir (worldDir, cls, hash));
	std::error_code ec;
	if (fs::is_regular_file (dst / "vessel.def", ec)) return true; // (that version is kept already)
	fs::path tmp = fs::path (worldDir) / "ShipDefs" / (".tmp-" + cls + "@" + hash);
	fs::remove_all (tmp, ec);
	for (const std::string &rel : DesignFiles (classDir)) {
		fs::create_directories ((tmp / rel).parent_path (), ec);
		fs::copy_file (fs::path (classDir) / rel, tmp / rel, fs::copy_options::overwrite_existing, ec);
		if (ec) { err = "Cannot copy " + rel + ": " + ec.message (); fs::remove_all (tmp, ec); return false; }
	}
	fs::remove_all (dst, ec); // (a broken copy without its vessel.def)
	fs::rename (tmp, dst, ec);
	if (ec) { err = "Cannot store the design: " + ec.message (); fs::remove_all (tmp, ec); return false; }
	return true;
}

void WriteSection (std::ostream &os, const std::vector<Entry> &entries)
{
	if (entries.empty ()) return;
	os << "BEGIN_SHIPDEFS\n";
	for (const Entry &e : entries) os << "  SHIP " << e.cls << " " << e.hash << "\n";
	os << "END_SHIPDEFS\n";
}

bool ReadSection (std::istream &is, std::vector<Entry> &entries)
{
	entries.clear ();
	std::string line;
	bool in = false, found = false;
	while (std::getline (is, line)) {
		std::string t = Trim (line);
		if (!in) {
			if (t == "BEGIN_SHIPDEFS") in = found = true;
			continue;
		}
		if (t == "END_SHIPDEFS") break;
		if (t.compare (0, 5, "SHIP ") != 0) continue;
		std::string rest = Trim (t.substr (5));
		size_t sp = rest.find_last_of (' ');
		if (sp == std::string::npos) continue;
		Entry e { Trim (rest.substr (0, sp)), rest.substr (sp + 1) };
		if (!e.cls.empty () && !e.hash.empty ()) entries.push_back (e);
	}
	return found;
}

std::string ClassRoot (const std::string &cls)
{
	size_t s = cls.find ('/');
	return s == std::string::npos ? cls : cls.substr (0, s);
}

std::string MemberPath (const std::string &cls)
{
	size_t s = cls.find ('/');
	return s == std::string::npos ? std::string () : cls.substr (s + 1);
}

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

bool AddSnapshots (const std::string &worldDir, const std::string &text,
	const std::function<std::string (const std::string &)> &defPath, std::string &out, std::string &err)
{
	std::istringstream is (text);
	std::set<std::string> roots;
	for (const std::string &c : ShipClasses (is)) roots.insert (ClassRoot (c));
	std::vector<Entry> entries;
	for (const std::string &cls : roots) {
		std::string def = defPath (cls);
		if (def.empty ()) continue; // (a stock class)
		std::string hash;
		if (!Snapshot (worldDir, cls, fs::path (def).parent_path ().string (), hash, err)) return false;
		entries.push_back ({ cls, hash });
	}
	if (entries.empty ()) { out = text; return true; }
	std::ostringstream sec;
	WriteSection (sec, entries);
	size_t at = text.find ("BEGIN_SHIPS");
	if (at == std::string::npos) at = text.size ();
	out = text.substr (0, at) + sec.str () + "\n" + text.substr (at);
	return true;
}

} // namespace shipdefs
