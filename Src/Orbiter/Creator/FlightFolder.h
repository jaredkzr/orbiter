// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [flightlog] Creator mode: a ship's flights folder (Vessels/<Class>/
// flights/<n>/, FlightLog.h): numbering, keeping the last 20 (starred ones
// always), the definitions' hash, data.bin's format. Pure (files only: the
// unit test Creator.Flight uses it).
// =======================================================================

#ifndef __CREATOR_FLIGHTFOLDER_H
#define __CREATOR_FLIGHTFOLDER_H

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace creator {
namespace flightfolder {

	constexpr int KEEP = 20;                  // flights kept per ship
	constexpr const char *MAGIC = "ORBFLOG1"; // data.bin's first 8 bytes

	/// The flights' numbers in the folder, oldest first
	std::vector<int> Numbers (const std::string &flightsDir);
	/// The number for a new flight (one past the highest)
	int Next (const std::string &flightsDir);
	/// Whether flight n is starred (its flight.json: "starred": true)
	bool Starred (const std::string &flightsDir, int n);
	/// Keep the newest `keep` flights that are not starred (and every starred
	/// one): the numbers of the folders removed
	std::vector<int> Prune (const std::string &flightsDir, int keep = KEEP);
	/// FNV-1a 64 over (name, text) pairs, as 16 hex digits
	std::string Hash (const std::vector<std::pair<std::string, std::string>> &files);

	/// data.bin read back (tests, the Flights workbench): records of one
	/// vessel's values at a time
	struct Record { uint32_t vessel; double t; std::vector<float> v; };
	bool ReadData (const std::string &path, std::vector<Record> &out, std::string &err);

} // namespace flightfolder
} // namespace creator

#endif // !__CREATOR_FLIGHTFOLDER_H
