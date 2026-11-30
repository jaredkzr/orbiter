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
#include "zlib.h"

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
	CHECK (goals::Describe (g[7]) == "10 % of the launch fuel left in the ship at the end"); // ([impl18] what the per cent is of)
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
			unsigned char b[8]; // (by byte plane; a plain file reads as well as a gzipped one)
			for (int k = 0; k < 2; k++) for (int j = 0; j < 4; j++) b[j * 2 + k] = ((unsigned char*)v)[4 * k + j];
			std::fwrite (hdr, sizeof(hdr), 1, f);
			std::fwrite (&t, sizeof(t), 1, f);
			std::fwrite (b, 1, 8, f);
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

TEST_CASE ("flights folder: data.bin gzipped, a docked member's rows made from the ship's", "[flight]")
{
	fs::path d = fs::temp_directory_path () / ("creator_flight_exp_" + std::to_string (::getpid ()));
	fs::remove_all (d);
	fs::create_directories (d);
	std::ofstream (d / "flight.json") << R"({ "vessels": [
		{ "name": "R", "member": "ship", "columns": ["lat", "alt", "orbspeed", "mass", "tank:main"] },
		{ "name": "R-s1", "member": "s1", "columns": ["lat", "alt", "orbspeed", "mass", "thrust", "tank:main"],
		  "dockedColumns": ["dalt", "mass", "thrust", "flags", "tank:main"] } ] })";
	gzFile g = gzopen ((d / "data.bin").string ().c_str (), "wb6");
	gzwrite (g, flightfolder::MAGIC, 8);
	auto rec = [&](uint32_t v, uint32_t n, double t, std::vector<float> x) {
		uint32_t h[2] = { v, n };
		gzwrite (g, h, sizeof(h)); gzwrite (g, &t, sizeof(t));
		std::vector<unsigned char> b (4 * x.size ()); // (by byte plane, as the recorder writes)
		const unsigned char *p = (const unsigned char*)x.data ();
		for (size_t k = 0; k < x.size (); k++) for (int j = 0; j < 4; j++) b[j * x.size () + k] = p[4 * k + j];
		gzwrite (g, b.data (), (unsigned)b.size ());
	};
	rec (0, 5, 0.0, { 28.5f, 40.0f, 410.0f, 15000.0f, 1.0f });
	rec (1, 5 | 0x80000000u, 0.0, { -25.0f, 66000.0f, 1.6e6f, 1.0f, 1.0f }); // (docked: under the ship)
	rec (0, 5, 0.1, { 28.5f, 45.0f, 412.0f, 15000.0f, 1.0f });
	rec (1, 6, 0.1, { 28.49f, 19.0f, 405.0f, 65000.0f, 0.0f, 0.5f }); // (on its own)
	gzclose (g);
	std::vector<flightfolder::Table> T;
	std::string err;
	REQUIRE (flightfolder::ReadFlight (d.string (), T, err));
	REQUIRE (T.size () == 2);
	REQUIRE (T[1].rows.size () == 2);
	CHECK (T[1].docked[0] == 1);
	CHECK (T[1].rows[0][T[1].Col ("lat")] == 28.5f);      // (the ship's)
	CHECK (T[1].rows[0][T[1].Col ("alt")] == 15.0f);      // (the ship's + dalt)
	CHECK (T[1].rows[0][T[1].Col ("orbspeed")] == 410.0f);
	CHECK (T[1].rows[0][T[1].Col ("mass")] == 66000.0f);  // (its own)
	CHECK (T[1].rows[0][T[1].Col ("thrust")] == 1.6e6f);
	CHECK (T[1].rows[1][T[1].Col ("tank:main")] == 0.5f);
	CHECK (T[1].docked[1] == 0);
	fs::remove_all (d);
}

// =======================================================================
// [flights] the Flights workbench's model (Src/Orbiter/Creator/FlightsModel.h, design 5, M8)
#include "Creator/FlightsModel.h"
#include <cmath>
namespace {
	// a canned flight: flight.json (the ship's columns: alt, airspeed, pitch, in_main, in_pitch, in_warp, mass,
	// thrust, tank:main), its events, and data.bin at 1 s: a climb pitching over from turn [m] at rate dpitch
	// [deg/km], a cut-off at tcut
	void Canned (const fs::path &dir, int n, const std::string &hash, std::vector<std::pair<std::string, double>> events,
		double turn, double tcut, const std::string &outcome, double dvUsed, double fuelLeft = 0.05, const std::string &def = "{}", double h0 = 0,
		double thrust = 1.5e6, double ramp = 0)
	{
		fs::path d = dir / std::to_string (n);
		fs::create_directories (d / "def");
		std::ofstream (d / "def" / "vessel.def") << def;
		flights::json ev = flights::json::array ();
		for (auto &e : events) {
			flights::json x{ { "t", e.second }, { "vessel", "R" } };
			std::string k = e.first;
			if (k.rfind ("step:", 0) == 0) x["type"] = "step", x["id"] = k.substr (5), x["label"] = "Separate " + k.substr (5);
			else if (k.rfind ("jettison:", 0) == 0) x["type"] = "jettison", x["id"] = k.substr (9);
			else x["type"] = k;
			ev.push_back (x);
		}
		flights::json head{ { "flight", n }, { "ship", "R" }, { "hash", hash }, { "outcome", outcome }, { "starred", false },
			{ "summary", { { "duration", tcut + 20 }, { "highest", 150000 }, { "dvUsed", dvUsed }, { "topLoad", 3.1 }, { "fuelLeft", { { "ship", fuelLeft } } } } },
			{ "dv", { { "delivered", dvUsed }, { "gained", dvUsed - 1500 }, { "gravity", 1200 }, { "drag", 150 }, { "steering", 150 } } },
			{ "events", ev }, { "restarts", { { { "name", "liftoff" }, { "event", "liftoff" }, { "t", 0 }, { "file", "restart/liftoff.scn" } } } },
			{ "vessels", { { { "name", "R" }, { "member", "ship" }, { "columns", { "alt", "airspeed", "pitch", "in_main", "in_pitch", "in_warp", "mass", "thrust", "tank:main" } } } } } };
		std::ofstream (d / "flight.json") << head.dump (1);
		gzFile g = gzopen ((d / "data.bin").string ().c_str (), "wb6");
		gzwrite (g, flightfolder::MAGIC, 8);
		for (int s = 0; s <= (int)(tcut + 20); s++) {
			double t = s, h = h0 + 0.5 * 30 * t * t / (1 + t / 60);   // (a climb)
			double pitch = h < turn ? 90 : std::max (0.0, 90 - (h - turn) / 1000 * 2.5);
			std::vector<float> x = { (float)h, (float)(30 * t), (float)pitch, t < tcut ? 1.0f : 0.0f, 0.0f, 1.0f, (float)(100000 - 200 * std::min (t, tcut)), t < tcut ? (float)(thrust * (ramp > 0 ? std::min (1.0, t / ramp) : 1.0)) : 0.0f, (float)std::max (0.0, 80000 - 200 * t) };
			uint32_t hd[2] = { 0, (uint32_t)x.size () };
			gzwrite (g, hd, sizeof(hd)); gzwrite (g, &t, sizeof(t));
			std::vector<unsigned char> b (4 * x.size ());
			const unsigned char *p = (const unsigned char*)x.data ();
			for (size_t k = 0; k < x.size (); k++) for (int j = 0; j < 4; j++) b[j * x.size () + k] = p[4 * k + j];
			gzwrite (g, b.data (), (unsigned)b.size ());
		}
		gzclose (g);
	}
}

TEST_CASE ("flights: the list, stars, alignment at shared events", "[flights]")
{
	fs::path d = fs::temp_directory_path () / ("creator_flights_" + std::to_string (::getpid ()));
	fs::remove_all (d);
	Canned (d, 1, "v1", { { "liftoff", 0 }, { "step:sep1", 100 }, { "cutoff", 300 } }, 1000, 300, "in orbit", 9000);
	Canned (d, 2, "v1", { { "liftoff", 0 }, { "step:sep1", 120 }, { "jettison:fairing", 150 }, { "cutoff", 280 } }, 1000, 280, "in orbit", 9050);
	std::vector<flights::Row> rows = flights::List (d.string ());
	REQUIRE (rows.size () == 2);
	CHECK (rows[0].n == 2);   // (newest first)
	CHECK (rows[0].outcome == "in orbit");
	REQUIRE (flights::SetStarred (d.string (), 1, true));
	CHECK (flights::List (d.string ())[1].starred);
	flights::Flight a, b;
	REQUIRE (flights::Load (d.string (), 1, a, true));
	REQUIRE (flights::Load (d.string (), 2, b, true));
	REQUIRE (a.Ship ());
	CHECK (a.Ship ()->rows.size () == 321);
	flights::Align al = flights::Shared (a, &b);
	REQUIRE (al.keys.size () == 3);   // (lift-off, the step, cut-off: the fairing is flight 2's alone)
	CHECK (al.keys[1] == "step:sep1");
	// event to event: each stretch between shared events over the same width
	CHECK (flights::AcrossT (a, 0, al, flights::EVENTS, 100) == Approx (1.0));
	CHECK (flights::AcrossT (b, 1, al, flights::EVENTS, 120) == Approx (1.0));
	CHECK (flights::AcrossT (b, 1, al, flights::EVENTS, 200) == Approx (1.5));
	CHECK (flights::AcrossT (a, 0, al, flights::EVENTS, 200) == Approx (1.5));
	CHECK (flights::AcrossT (a, 0, al, flights::TIME, 50) == Approx (50));
	// over altitude: the climb, then the descent folded back past the highest point
	std::vector<double> x = flights::Across (a, 0, al, flights::ALTITUDE);
	CHECK (x.size () == a.Ship ()->rows.size ());
	CHECK (flights::At (a, "alt", 10) == Approx (0.5 * 30 * 100 / (1 + 10.0 / 60)).epsilon (1e-5));
	CHECK (!flights::Channel (a, "fuel").empty ());
	// the summary's differences, and at a shared event
	std::vector<flights::Figure> s = flights::Summary (b, &a);
	CHECK (s[4].key == "dvUsed");
	CHECK (s[4].a - s[4].b == Approx (50));
	CHECK (flights::AtShared (b, a, al, 1).find ("at Separate sep1:") == 0);
	fs::remove_all (d);
}

TEST_CASE ("flights: changed on the ship, flown differently, spread, findings", "[flights]")
{
	fs::path d = fs::temp_directory_path () / ("creator_flights2_" + std::to_string (::getpid ()));
	fs::remove_all (d);
	std::string d1 = R"({"format": 1, "class": "R", "parts": [{"id": "tank", "mass": 500, "kit": {"type": "Stock/tank", "size": "20x04"}}],
		"tanks": [{"id": "s2", "capacity": 4400}], "thrusters": [{"id": "e", "thrust": 100000, "isp": 3000}]})";
	std::string d2 = R"({"format": 1, "class": "R", "parts": [{"id": "tank", "mass": 900, "kit": {"type": "Stock/tank", "size": "20x08"}}],
		"tanks": [{"id": "s2", "capacity": 8800}], "thrusters": [{"id": "e", "thrust": 100000, "isp": 3000}, {"id": "e2", "thrust": 100000, "isp": 3000}]})";
	std::vector<std::string> diff = flights::DefDiff (d1, d2);
	auto has = [&](const std::string &s) { for (const auto &l : diff) if (l.find (s) != std::string::npos) return true; return false; };
	CHECK (has ("parts/tank: size 20x04 > 20x08"));
	CHECK (has ("parts/tank: mass 500 > 900"));
	CHECK (has ("tanks/s2: capacity 4400 > 8800"));
	CHECK (has ("thrusters/e2: added"));
	CHECK (flights::DefDiff (d1, d1).empty ());
	// three flights of one version, flown alike; a fourth of another, turned late
	Canned (d, 1, "v1", { { "liftoff", 0 }, { "cutoff", 300 } }, 1000, 300, "in orbit", 9000, 0.25, d1);
	Canned (d, 2, "v1", { { "liftoff", 0 }, { "cutoff", 300 } }, 1100, 300, "in orbit", 9050, 0.25, d1);
	Canned (d, 3, "v1", { { "liftoff", 0 }, { "cutoff", 300 } }, 1000, 300, "in orbit", 9085, 0.25, d1);
	Canned (d, 4, "v2", { { "liftoff", 0 }, { "cutoff", 300 } }, 4000, 300, "in flight", 9500, 0.0, d2);
	flights::Flight f1, f2, f4;
	REQUIRE (flights::Load (d.string (), 1, f1, true));
	REQUIRE (flights::Load (d.string (), 2, f2, true));
	REQUIRE (flights::Load (d.string (), 4, f4, true));
	flights::Flown alike = flights::FlownDifferently (f2, f1);
	CHECK (alike.alike);
	CHECK (alike.verdict == "Flown alike");
	flights::Flown diffr = flights::FlownDifferently (f4, f1);
	CHECK_FALSE (diffr.alike);
	CHECK (diffr.verdict.find ("Flown differently") == 0);
	bool turn = false;
	for (const auto &m : diffr.measures) if (m.name == "Where the turn began" && m.differs) turn = true;
	CHECK (turn);
	// the pilot's own spread over the version's flights
	flights::Spread sp = flights::SpreadOf (d.string (), "v1", "dvUsed");
	CHECK (sp.flights == 3);
	CHECK (sp.hi - sp.lo == Approx (85));
	// findings: orbit with propellant to spare (the ship's: no caveat)
	std::vector<std::string> fi = flights::Findings (f1, true);
	REQUIRE (!fi.empty ());
	CHECK (fi[0].find ("Reached orbit with 25 per cent") == 0);
	CHECK (fi[0].find ("may be the flying") == std::string::npos);
	// the ship and the flying
	std::vector<std::string> sf = flights::ShipAndFlying (f4, &f1);
	REQUIRE (sf.size () == 5);
	CHECK (sf[0].find ("(+500)") != std::string::npos);
	CHECK (sf[4].find ("the flying") != std::string::npos);
	CHECK (flights::Restarts (f1).size () == 1);
	// [impl13] lift-off thrust to weight at the most thrust after lift-off, not while the throttle
	// still opens (the playtest: 1.27 read 1 s after lift-off for a ship of 3.07 at full thrust)
	auto twrFinding = [&](const flights::Flight &f) { for (const auto &x : flights::Findings (f, true)) if (x.find ("Lift-off thrust to weight") == 0) return x; return std::string (); };
	Canned (d, 5, "v1", { { "liftoff", 0 }, { "cutoff", 300 } }, 1000, 300, "in flight", 9000, 0.0, d1, 0, 3.0e6, 10);
	Canned (d, 6, "v1", { { "liftoff", 0 }, { "cutoff", 300 } }, 1000, 300, "in flight", 9000, 0.0, d1, 0, 1.1e6, 10);
	flights::Flight f5, f6;
	REQUIRE (flights::Load (d.string (), 5, f5, true));
	REQUIRE (flights::Load (d.string (), 6, f6, true));
	CHECK (twrFinding (f5).empty ());   // (3.1 at full thrust: 0.3 a second after lift-off)
	std::string tw = twrFinding (f6);
	CHECK (tw.find ("Lift-off thrust to weight 1.14 at full throttle") == 0);
	fs::remove_all (d);
}

TEST_CASE ("flights: a flight from a restart point is compared from that point on", "[flights]")
{
	fs::path d = fs::temp_directory_path () / ("creator_flights3_" + std::to_string (::getpid ()));
	fs::remove_all (d);
	// flight 1 flown whole, turned at 1 km; flight 2 began at its restart point (100 s in, 20 km up, turned)
	Canned (d, 1, "v1", { { "liftoff", 0 }, { "step:stage1", 100 }, { "cutoff", 300 } }, 1000, 300, "in orbit", 9000);
	Canned (d, 2, "v1", { { "cutoff", 200 } }, 1000, 200, "in orbit", 7000, 0.05, "{}", 20000);
	{
		flights::json h1 = flights::json::parse (std::ifstream (d / "1" / "flight.json"));
		h1["restarts"] = flights::json::array ({ { { "name", "step-stage1" }, { "event", "step" }, { "t", 100 }, { "file", "restart/step-stage1.scn" } } });
		std::ofstream (d / "1" / "flight.json") << h1.dump (1);
		flights::json h2 = flights::json::parse (std::ifstream (d / "2" / "flight.json"));
		h2["fromRestart"] = true, h2["from"] = { { "flight", 1 }, { "restart", "step-stage1" } };
		std::ofstream (d / "2" / "flight.json") << h2.dump (1);
	}
	flights::Flight f1, f2;
	REQUIRE (flights::Load (d.string (), 1, f1, true));
	REQUIRE (flights::Load (d.string (), 2, f2, true));
	for (const flights::Flown &fl : { flights::FlownDifferently (f2, f1), flights::FlownDifferently (f1, f2) }) {
		for (const auto &m : fl.measures) {
			INFO (m.name << ": " << m.a << " against " << m.b);
			CHECK (m.name != "Where the turn began");   // (the turn was before the point)
			CHECK (m.name.rfind ("Pitch at", 0) != 0);   // (every height below it, or past it before it)
		}
		CHECK (fl.verdict.find ("turn") == std::string::npos);
	}
	fs::remove_all (d);
}

// [impl16] A goal met during the flight stays met (the tester's orbit goal: green in orbit, "failed"
// after splashdown): an orbit or a height reached is latched with its time; limits are not
TEST_CASE ("goals: an orbit reached stays reached after landing", "[flight][impl16]")
{
	std::vector<goals::Goal> g;
	std::string err;
	REQUIRE (goals::Read (R"({ "goals": [ { "kind": "orbit", "periapsis": 150000 }, { "kind": "maxLoad", "g": 4.0 }, { "kind": "highest", "altitude": 2000000 } ] })", g, err));
	goals::Facts f;
	f.t = 300, f.body = "Earth";
	goals::Latch (g, f);
	CHECK (goals::Evaluate (g[0], f).status == goals::PENDING);
	f.t = 625, f.orbit = true, f.periapsis = 693000, f.maxLoad = 3.0, f.maxAlt = 2.7e6;
	goals::Latch (g, f);
	CHECK (goals::Evaluate (g[0], f).status == goals::MET);
	CHECK (goals::Evaluate (g[0], f).value == "reached at T+625 s");
	// down in the sea: no orbit now, the flight over; 8.6 g at the chute
	f.t = 3758, f.orbit = false, f.periapsis = -6000000, f.ended = true, f.touched = true, f.maxLoad = 8.6;
	goals::Latch (g, f);
	CHECK (goals::Evaluate (g[0], f).status == goals::MET);
	CHECK (goals::Evaluate (g[0], f).value == "reached at T+625 s");
	CHECK (goals::Evaluate (g[2], f).status == goals::MET);
	CHECK (goals::Evaluate (g[1], f).status == goals::FAILED); // (a limit: passed once, broken)
}

// [impl18] (9, 10, 11) The third acceptance playtest's goals: "10 % fuel left in the ship" was of the fuel at
// launch (a staged rocket cannot keep it) and showed "0.1" beside "10 %"; the orbit goal's 150 km showed as
// "1.5e+05"; a flight from a restart point after orbit had to reach orbit again
TEST_CASE ("goals: what the per cent is of, the last stage, the player's units, met before a restart", "[flight][impl18]")
{
	std::vector<goals::Goal> g;
	std::string err;
	REQUIRE (goals::Read (R"({ "goals": [ { "kind": "orbit", "periapsis": 150000 }, { "kind": "stageLeft", "stage": "ship", "fuel": 0.1, "at": "end" },
		{ "kind": "stageLeft", "stage": "last", "fuel": 0.1, "at": "end" }, { "kind": "maxLoad", "g": 4.0 }, { "kind": "maxQ", "pa": 35000 },
		{ "kind": "duration", "seconds": 600 }, { "kind": "land", "within": 2000, "speed": 5 } ] })", g, err));
	CHECK (goals::Describe (g[1]) == "10 % of the launch fuel left in the ship at the end");
	CHECK (goals::Describe (g[2]) == "10 % fuel left in the last stage at the end");
	// shown and edited in km, %, g ... never as 1.5e+05 or 0.1
	CHECK (goals::Shown (g[0]) == "150 km");
	CHECK (goals::Shown (g[1]) == "10 %");
	CHECK (goals::Shown (g[3]) == "4.0 g");
	CHECK (goals::Shown (g[4]) == "35 kPa");
	CHECK (goals::Shown (g[5]) == "10.0 min");
	CHECK (goals::Shown (g[6]) == "2.0 km");
	goals::Unit u = goals::UnitOf (g[1]);
	CHECK (u.scale == 100.0);
	// the last stage's fuel: what is still attached (the pod's own store, full)
	goals::Facts f;
	f.t = 6000, f.ended = true;
	f.at["end"]["ship"] = { 0.0, 0.001 };
	f.at["end"]["last"] = { 0.0, 1.0 };
	CHECK (goals::Evaluate (g[1], f).status == goals::FAILED);
	CHECK (goals::Evaluate (g[2], f).status == goals::MET);
	CHECK (goals::Evaluate (g[2], f).value == "100 %");
	// a flight from a restart point: the orbit met before it stays met
	goals::Facts r;
	r.t = 10;
	r.carried[goals::Key (g[0])] = "met in flight 4 at T+574 s";
	goals::Latch (g, r);
	CHECK (goals::Evaluate (g[0], r).status == goals::MET);
	CHECK (goals::Evaluate (g[0], r).value == "met in flight 4 at T+574 s");
	CHECK (r.reached.empty ());
	r.ended = true;
	CHECK (goals::Evaluate (g[0], r).status == goals::MET);
}

// [impl18] (11) "How it was flown" compared the throttle of an engineless capsule (flown on from the pod's
// separation): "Throttle below full (2490 s against 0 s)". No throttle and no main engine in the stretch:
// left out
TEST_CASE ("flights: no throttle comparison for a flight with no engine lit", "[flights][impl18]")
{
	fs::path d = fs::temp_directory_path () / ("creator_flights4_" + std::to_string (::getpid ()));
	fs::remove_all (d);
	Canned (d, 1, "v1", { { "liftoff", 0 }, { "cutoff", 300 } }, 1000, 300, "in orbit", 9000);
	Canned (d, 2, "v1", { }, 1000, 0, "landed", 0, 0.05, "{}", 20000, 0.0); // (its throttle closed all along)
	{
		flights::json h2 = flights::json::parse (std::ifstream (d / "2" / "flight.json"));
		h2["fromRestart"] = true, h2["from"] = { { "flight", 1 }, { "restart", "liftoff" } };
		std::ofstream (d / "2" / "flight.json") << h2.dump (1);
	}
	flights::Flight f1, f2;
	REQUIRE (flights::Load (d.string (), 1, f1, true));
	REQUIRE (flights::Load (d.string (), 2, f2, true));
	for (const flights::Flown &fl : { flights::FlownDifferently (f2, f1), flights::FlownDifferently (f1, f2) })
		for (const auto &m : fl.measures) {
			INFO (m.name << ": " << m.a << " against " << m.b);
			CHECK (m.name != "Throttle below full");
		}
	fs::remove_all (d);
}
