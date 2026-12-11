// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [flightlog] Creator mode: a ship's flights folder (FlightFolder.h)

#include "FlightFolder.h"
#include "nlohmann/json.hpp"
#include "zlib.h"
#include <map>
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
	gzFile f = gzopen (path.c_str (), "rb"); // (reads a plain file as well)
	if (!f) { err = "cannot read " + path; return false; }
	char magic[8];
	if (gzread (f, magic, 8) != 8 || memcmp (magic, MAGIC, 8)) {
		gzclose (f);
		err = path + " is not a flight's data";
		return false;
	}
	bool ok = true;
	for (;;) {
		uint32_t hdr[2];
		double t;
		int got = gzread (f, hdr, sizeof(hdr));
		if (got == 0) break;
		if (got != (int)sizeof(hdr) || gzread (f, &t, sizeof(t)) != (int)sizeof(t)) { err = "a record cut short"; ok = false; break; }
		Record r;
		r.vessel = hdr[0], r.t = t;
		r.docked = (hdr[1] & 0x80000000u) != 0;
		uint32_t n = hdr[1] & 0x7fffffffu;
		r.v.resize (n);
		std::vector<unsigned char> b (4 * n);
		if (n > 4096 || gzread (f, b.data (), (unsigned)b.size ()) != (int)b.size ()) { err = "a record cut short"; ok = false; break; }
		unsigned char *p = (unsigned char*)r.v.data ();
		for (size_t k = 0; k < n; k++) for (int j = 0; j < 4; j++) p[4 * k + j] = b[j * n + k]; // (written by byte plane)
		out.push_back (std::move (r));
	}
	gzclose (f);
	return ok;
}

int Table::Col (const std::string &c) const
{
	for (size_t i = 0; i < cols.size (); i++) if (cols[i] == c) return (int)i;
	return -1;
}

bool Expand (const std::string &flightJson, const std::vector<Record> &recs, std::vector<Table> &out, std::string &err)
{
	out.clear ();
	auto j = nlohmann::json::parse (flightJson, nullptr, false);
	if (j.is_discarded () || !j.contains ("vessels") || !j["vessels"].is_array ()) { err = "flight.json has no vessels"; return false; }
	std::vector<std::vector<std::string>> dcols;
	int ship = -1;
	for (const auto &v : j["vessels"]) {
		Table t;
		t.name = v.value ("name", ""), t.member = v.value ("member", "");
		if (v.contains ("columns")) for (const auto &c : v["columns"]) t.cols.push_back (c.get<std::string> ());
		std::vector<std::string> d;
		if (v.contains ("dockedColumns")) for (const auto &c : v["dockedColumns"]) d.push_back (c.get<std::string> ());
		if (t.member == "ship" && ship < 0) ship = (int)out.size ();
		out.push_back (t);
		dcols.push_back (d);
	}
	std::map<double, size_t> shipRow; // (the ship's row by its time)
	for (const Record &r : recs) {
		if (r.vessel >= out.size ()) { err = "a record of no vessel"; return false; }
		Table &T = out[r.vessel];
		if (!r.docked) {
			if (r.v.size () != T.cols.size ()) { err = T.name + ": a row of the wrong length"; return false; }
			if ((int)r.vessel == ship) shipRow[r.t] = T.rows.size ();
			T.t.push_back (r.t), T.rows.push_back (r.v), T.docked.push_back (0);
			continue;
		}
		const std::vector<std::string> &D = dcols[r.vessel];
		if (r.v.size () != D.size () || ship < 0) { err = T.name + ": a docked row that cannot be read"; return false; }
		auto it = shipRow.find (r.t);
		if (it == shipRow.end ()) continue; // (no ship's row of that time: nothing to make it from)
		const Table &S = out[ship];
		const std::vector<float> &sr = S.rows[it->second];
		std::vector<float> row (T.cols.size (), 0.0f);
		for (size_t c = 0; c < T.cols.size (); c++) {
			const std::string &name = T.cols[c];
			int sc = S.Col (name);
			if (sc >= 0) row[c] = sr[sc];                 // (its motion: the ship's)
			for (size_t k = 0; k < D.size (); k++) if (D[k] == name) row[c] = r.v[k]; // (its own)
			if (name == "alt") {
				for (size_t k = 0; k < D.size (); k++) if (D[k] == "dalt") row[c] = (sc >= 0 ? sr[sc] : 0.0f) + r.v[k];
			}
		}
		T.t.push_back (r.t), T.rows.push_back (row), T.docked.push_back (1);
	}
	return true;
}

bool ReadFlight (const std::string &flightDir, std::vector<Table> &out, std::string &err)
{
	std::ifstream f (flightDir + "/flight.json");
	if (!f) { err = "cannot read " + flightDir + "/flight.json"; return false; }
	std::stringstream ss;
	ss << f.rdbuf ();
	std::vector<Record> recs;
	if (!ReadData (flightDir + "/data.bin", recs, err)) return false;
	return Expand (ss.str (), recs, out, err);
}

} // namespace flightfolder
} // namespace creator
