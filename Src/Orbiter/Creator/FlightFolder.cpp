// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [flightlog] Creator mode: a ship's flights folder (FlightFolder.h)

#include "FlightFolder.h"
#include "nlohmann/json.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace creator {
namespace flightfolder {

std::vector<int> Numbers (const std::string &flightsDir)
{
	std::vector<int> n;
	std::error_code ec;
	if (!fs::is_directory (flightsDir, ec)) return n;
	for (const auto &e : fs::directory_iterator (flightsDir, ec)) {
		if (!e.is_directory (ec)) continue;
		std::string s = e.path().filename().string();
		if (s.empty() || s.find_first_not_of ("0123456789") != std::string::npos || s.size() > 8) continue;
		n.push_back (atoi (s.c_str()));
	}
	std::sort (n.begin(), n.end());
	return n;
}

int Next (const std::string &flightsDir)
{
	std::vector<int> n = Numbers (flightsDir);
	return n.empty() ? 1 : n.back() + 1;
}

bool Starred (const std::string &flightsDir, int n)
{
	std::ifstream f (flightsDir + "/" + std::to_string (n) + "/flight.json");
	if (!f) return false;
	std::stringstream ss;
	ss << f.rdbuf ();
	auto j = nlohmann::json::parse (ss.str(), nullptr, false);
	if (j.is_discarded () || !j.is_object ()) return false;
	auto it = j.find ("starred");
	return it != j.end() && it->is_boolean() && it->get<bool>();
}

std::vector<int> Prune (const std::string &flightsDir, int keep)
{
	std::vector<int> removed, plain;
	for (int n : Numbers (flightsDir)) if (!Starred (flightsDir, n)) plain.push_back (n);
	for (size_t i = 0; i + keep < plain.size(); i++) {
		std::error_code ec;
		fs::remove_all (flightsDir + "/" + std::to_string (plain[i]), ec);
		if (!ec) removed.push_back (plain[i]);
	}
	return removed;
}

std::string Hash (const std::vector<std::pair<std::string, std::string>> &files)
{
	uint64_t h = 1469598103934665603ULL;
	auto add = [&](const std::string &s) {
		for (unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
		h ^= 0xff; h *= 1099511628211ULL; // (between the pieces)
	};
	for (const auto &f : files) { add (f.first); add (f.second); }
	char b[24];
	snprintf (b, sizeof(b), "%016llx", (unsigned long long)h);
	return b;
}

bool ReadData (const std::string &path, std::vector<Record> &out, std::string &err)
{
	out.clear ();
	std::ifstream f (path, std::ios::binary);
	if (!f) { err = "cannot read " + path; return false; }
	char magic[8];
	if (!f.read (magic, 8) || memcmp (magic, MAGIC, 8)) { err = path + " is not a flight's data"; return false; }
	for (;;) {
		uint32_t hdr[2];
		double t;
		if (!f.read ((char*)hdr, sizeof(hdr))) break;
		if (!f.read ((char*)&t, sizeof(t))) { err = "a record cut short"; return false; }
		Record r;
		r.vessel = hdr[0], r.t = t;
		r.v.resize (hdr[1]);
		if (hdr[1] > 4096 || !f.read ((char*)r.v.data(), hdr[1] * sizeof(float))) { err = "a record cut short"; return false; }
		out.push_back (std::move (r));
	}
	return true;
}

} // namespace flightfolder
} // namespace creator
