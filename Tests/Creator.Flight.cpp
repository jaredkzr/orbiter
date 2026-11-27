// [flightlog] Creator mode's flight log, its pure parts (no Orbiter): the goals
// (Src/Orbiter/Creator/FlightGoals.h) and the flights folder (FlightFolder.h)

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Creator/FlightGoals.h"
#include "Creator/FlightFolder.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace creator;
using Catch::Approx;

TEST_CASE ("goals: read, write, describe", "[flight]")
{
	const char *text = R"({ "goals": [
		{ "kind": "orbit", "periapsis": 180000, "body": "Earth" },
		{ "kind": "highest", "altitude": 100000 },
		{ "kind": "land", "lat": 28.6, "lng": -80.6, "within": 2000, "speed": 5, "place": "the Cape" },
		{ "kind": "maxLoad", "g": 4.0 },
		{ "kind": "maxQ", "pa": 35000 },
		{ "kind": "maxTemp", "k": 1500 },
		{ "kind": "stageLeft", "stage": "s2", "dv": 200, "at": "orbit" },
		{ "kind": "stageLeft", "stage": "ship", "fuel": 0.1 },
		{ "kind": "attached", "part": "payload" },
		{ "kind": "duration", "seconds": 600, "label": "Ten minutes at most" } ] })";
	std::vector<goals::Goal> g;
	std::string err;
	REQUIRE (goals::Read (text, g, err));
	REQUIRE (g.size () == 10);
	CHECK (goals::Describe (g[0]) == "Orbit: lowest point above 180 km round Earth");
	CHECK (goals::Describe (g[1]) == "Highest point at least 100 km");
	CHECK (goals::Describe (g[2]) == "Down within 2.0 km of the Cape, slower than 5 m/s");
	CHECK (goals::Describe (g[3]) == "No more than 4.0 g");
	CHECK (goals::Describe (g[4]) == "Air pressure never above 35 kPa");
	CHECK (goals::Describe (g[5]) == "Skin never hotter than 1500 K");
	CHECK (goals::Describe (g[6]) == "200 m/s left in s2 at orbit");
	CHECK (goals::Describe (g[7]) == "10 % fuel left in the ship at the end");
	CHECK (goals::Describe (g[8]) == "payload still attached at the end");
	CHECK (goals::Describe (g[9]) == "Ten minutes at most");
	// written and read back: the same goals
	std::vector<goals::Goal> h;
	REQUIRE (goals::Read (goals::Write (g), h, err));
	REQUIRE (h.size () == g.size ());
	for (size_t i = 0; i < g.size (); i++) CHECK (goals::Describe (h[i]) == goals::Describe (g[i]));
	CHECK (!goals::Read ("{ not json", h, err));
	CHECK (!goals::Read ("{ \"other\": 1 }", h, err));
}

TEST_CASE ("goals: checked as the flight goes and at its end", "[flight]")
{
	std::vector<goals::Goal> g;
	std::string err;
	REQUIRE (goals::Read (R"([
		{ "kind": "orbit", "periapsis": 150000 },
		{ "kind": "highest", "altitude": 100000 },
		{ "kind": "maxLoad", "g": 4.0 },
		{ "kind": "stageLeft", "stage": "ship", "dv": 200, "at": "orbit" },
		{ "kind": "attached", "part": "payload" },
		{ "kind": "duration", "seconds": 600 },
		{ "kind": "land", "lat": 0, "lng": 0, "within": 2000, "speed": 5 },
		{ "kind": "maxTemp", "k": 1500 } ])", g, err));
	goals::Facts f;
	f.t = 100, f.maxLoad = 1.6, f.maxAlt = 50000, f.body = "Earth", f.dvLeft["ship"] = 4380, f.fuelLeft["ship"] = 0.9;
	CHECK (goals::Evaluate (g[0], f).status == goals::PENDING);
	CHECK (goals::Evaluate (g[0], f).value == "not yet");
	CHECK (goals::Evaluate (g[1], f).status == goals::PENDING);
	CHECK (goals::Evaluate (g[2], f).status == goals::HOLDING);
	CHECK (goals::Evaluate (g[2], f).value == "1.6 g so far");
	CHECK (goals::Evaluate (g[3], f).status == goals::PENDING);
	CHECK (goals::Evaluate (g[3], f).value == "4.38 km/s");
	CHECK (goals::Evaluate (g[4], f).status == goals::HOLDING);
	CHECK (goals::Evaluate (g[5], f).value == "1:40 so far");
	CHECK (goals::Evaluate (g[7], f).value == "not measured");
	// later: over 4 g, in orbit, the stage's figures at orbit kept
	f.maxLoad = 4.2, f.maxAlt = 180000, f.orbit = true, f.periapsis = 160000;
	f.at["orbit"]["ship"] = { 150.0, 0.05 };
	CHECK (goals::Evaluate (g[0], f).status == goals::MET);
	CHECK (goals::Evaluate (g[1], f).status == goals::MET);
	CHECK (goals::Evaluate (g[2], f).status == goals::FAILED);
	CHECK (goals::Evaluate (g[3], f).status == goals::FAILED);
	CHECK (goals::Evaluate (g[3], f).value == "150 m/s");
	// the end: what held is met; what was never done failed
	f.ended = true, f.t = 700;
	f.partsLost.insert ("payload");
	CHECK (goals::Evaluate (g[4], f).status == goals::FAILED);
	CHECK (goals::Evaluate (g[5], f).status == goals::FAILED);
	CHECK (goals::Evaluate (g[6], f).status == goals::FAILED);
	CHECK (goals::Evaluate (g[6], f).value == "never came down");
	CHECK (goals::Evaluate (g[7], f).status == goals::MET);
	// a landing: within the distance and slow enough
	goals::Facts l;
	l.touched = true, l.touchLat = 0.01, l.touchLng = 0, l.touchSpeed = 3, l.bodyRadius = 6.371e6, l.ended = true;
	CHECK (goals::Evaluate (g[6], l).status == goals::MET);
	l.touchSpeed = 6;
	CHECK (goals::Evaluate (g[6], l).status == goals::FAILED);
	CHECK (goals::Distance (0, 0, 0, 1, 6.371e6) == Approx (111194.9).epsilon (1e-4));
}

TEST_CASE ("flights folder: numbers, the last 20 kept, starred ones always", "[flight]")
{
	fs::path d = fs::temp_directory_path () / ("creator_flight_test_" + std::to_string (::getpid ()));
	fs::remove_all (d);
	fs::create_directories (d);
	CHECK (flightfolder::Next (d.string ()) == 1);
	for (int n = 1; n <= 25; n++) {
		fs::create_directories (d / std::to_string (n));
		std::ofstream (d / std::to_string (n) / "flight.json") << "{ \"flight\": " << n << ", \"starred\": " << (n == 2 || n == 3 ? "true" : "false") << " }";
	}
	fs::create_directories (d / "notes"); // (not a flight)
	CHECK (flightfolder::Next (d.string ()) == 26);
	CHECK (flightfolder::Starred (d.string (), 2));
	CHECK (!flightfolder::Starred (d.string (), 4));
	std::vector<int> gone = flightfolder::Prune (d.string (), 20);
	CHECK (gone == std::vector<int>{ 1, 4, 5 }); // (23 plain ones: the 3 oldest go; 2 and 3 are starred)
	std::vector<int> left = flightfolder::Numbers (d.string ());
	CHECK (left.size () == 22);
	CHECK (left.front () == 2);
	CHECK (fs::exists (d / "notes"));
	fs::remove_all (d);
}

TEST_CASE ("flights folder: the definitions' hash, data.bin read back", "[flight]")
{
	std::string a = flightfolder::Hash ({ {"vessel.def", "{ \"class\": \"A\" }"}, {"S1/vessel.def", "{}"} });
	CHECK (a.size () == 16);
	CHECK (a == flightfolder::Hash ({ {"vessel.def", "{ \"class\": \"A\" }"}, {"S1/vessel.def", "{}"} }));
	CHECK (a != flightfolder::Hash ({ {"vessel.def", "{ \"class\": \"A\" } "}, {"S1/vessel.def", "{}"} }));
	CHECK (a != flightfolder::Hash ({ {"vessel.def", "{ \"class\": \"A\" }{}"} })); // (where one file ends counts)

	fs::path p = fs::temp_directory_path () / ("creator_flight_data_" + std::to_string (::getpid ()) + ".bin");
	{
		std::FILE *f = std::fopen (p.string ().c_str (), "wb");
		std::fwrite (flightfolder::MAGIC, 1, 8, f);
		for (uint32_t i = 0; i < 3; i++) {
			uint32_t hdr[2] = { i % 2, 2 };
			double t = 0.1 * i;
			float v[2] = { (float)i, (float)(i * 2) };
			std::fwrite (hdr, sizeof(hdr), 1, f);
			std::fwrite (&t, sizeof(t), 1, f);
			std::fwrite (v, sizeof(float), 2, f);
		}
		std::fclose (f);
	}
	std::vector<flightfolder::Record> r;
	std::string err;
	REQUIRE (flightfolder::ReadData (p.string (), r, err));
	REQUIRE (r.size () == 3);
	CHECK (r[1].vessel == 1);
	CHECK (r[2].t == Approx (0.2));
	CHECK (r[2].v[1] == 4.0f);
	fs::remove (p);
}
