// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [basebuilder] Creator ship design snapshots (Src/Orbiter/ShipDefs.h): a
// world keeps a copy of each design its saves use, by content hash.

#include <catch2/catch_test_macros.hpp>
#include "ShipDefs.h"
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace fs = std::filesystem;
using namespace shipdefs;

namespace {

struct Temp {
	fs::path dir;
	Temp () {
		std::random_device rd;
		dir = fs::temp_directory_path () / ("shipdefs-test-" + std::to_string (rd ()));
		fs::create_directories (dir);
	}
	~Temp () { std::error_code ec; fs::remove_all (dir, ec); }
};

void Put (const fs::path &p, const std::string &text)
{
	fs::create_directories (p.parent_path ());
	std::ofstream (p, std::ios::binary) << text;
}

fs::path MakeClass (const Temp &t)
{
	fs::path c = t.dir / "Vessels" / "Cls";
	Put (c / "vessel.def", "{\"format\": 1, \"class\": \"Cls\"}");
	Put (c / "gen" / "a.msh", "MSHX1\n");
	Put (c / "flights" / "1" / "log.txt", "flight 1");
	Put (c / "hangar.cfg", "view 1");
	return c;
}

} // namespace

TEST_CASE ("HashIgnoresWorkingState", "[shipdefs]")
{
	Temp t;
	fs::path c = MakeClass (t);
	std::string h = HashDir (c.string ());
	REQUIRE (h.size () == 16);
	CHECK (h.find_first_not_of ("0123456789abcdef") == std::string::npos);
	Put (c / "flights" / "2" / "log.txt", "flight 2");
	Put (c / "hangar.cfg", "view 2");
	CHECK (HashDir (c.string ()) == h);
	Put (c / "gen" / "a.msh", "MSHX1\nGROUPS 1\n");
	CHECK (HashDir (c.string ()) != h);
	fs::remove (c / "vessel.def");
	CHECK (HashDir (c.string ()).empty ());
}

TEST_CASE ("SnapshotCopiesOnce", "[shipdefs]")
{
	Temp t;
	fs::path c = MakeClass (t);
	fs::path world = t.dir / "World";
	fs::create_directories (world);
	std::string h1, err;
	REQUIRE (Snapshot (world.string (), "Cls", c.string (), h1, err));
	fs::path s1 = SnapshotDir (world.string (), "Cls", h1);
	CHECK (s1 == world / "ShipDefs" / ("Cls@" + h1));
	CHECK (fs::exists (s1 / "vessel.def"));
	CHECK (fs::exists (s1 / "gen" / "a.msh"));
	CHECK_FALSE (fs::exists (s1 / "flights"));
	CHECK_FALSE (fs::exists (s1 / "hangar.cfg"));
	CHECK (HashDir (s1.string ()) == h1);

	auto mt = fs::last_write_time (s1 / "vessel.def");
	std::string again;
	REQUIRE (Snapshot (world.string (), "Cls", c.string (), again, err));
	CHECK (again == h1);
	CHECK (fs::last_write_time (s1 / "vessel.def") == mt);

	Put (c / "vessel.def", "{\"format\": 1, \"class\": \"Cls\", \"size\": 12}");
	std::string h2;
	REQUIRE (Snapshot (world.string (), "Cls", c.string (), h2, err));
	CHECK (h2 != h1);
	CHECK (fs::exists (fs::path (SnapshotDir (world.string (), "Cls", h2)) / "vessel.def"));
	std::ifstream f (s1 / "vessel.def");
	std::string first ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char> ());
	CHECK (first.find ("\"size\"") == std::string::npos);

	std::string none;
	CHECK_FALSE (Snapshot (world.string (), "Nope", (t.dir / "Vessels" / "Nope").string (), none, err));
	CHECK_FALSE (err.empty ());
}

TEST_CASE ("SectionRoundTrip", "[shipdefs]")
{
	std::vector<Entry> in = { { "Cls", "0123456789abcdef" }, { "My Ship", "fedcba9876543210" } };
	std::stringstream ss;
	ss << "BEGIN_SHIPS\nEND_SHIPS\n";
	WriteSection (ss, in);
	CHECK (ss.str ().find ("  SHIP My Ship fedcba9876543210") != std::string::npos);
	std::vector<Entry> out;
	REQUIRE (ReadSection (ss, out));
	REQUIRE (out.size () == 2);
	CHECK (out[0].cls == "Cls");
	CHECK (out[0].hash == "0123456789abcdef");
	CHECK (out[1].cls == "My Ship");
	CHECK (out[1].hash == "fedcba9876543210");

	std::stringstream empty;
	WriteSection (empty, {});
	CHECK (empty.str ().empty ());
	std::stringstream none ("BEGIN_SHIPS\nEND_SHIPS\n");
	CHECK_FALSE (ReadSection (none, out));
}

TEST_CASE ("StartSnapshots", "[shipdefs]")
{
	// a world's save 0: the Creator designs its ships use, snapshotted and
	// listed; a stock class is not; a member class (Cls/S1) is part of its ship's
	Temp t;
	fs::path c = MakeClass (t);
	Put (c / "S1" / "vessel.def", "{\"format\": 1, \"class\": \"Cls/S1\"}");
	fs::path world = t.dir / "World";
	fs::create_directories (world);
	auto defPath = [&](const std::string &cls) -> std::string {
		if (cls == "Cls") return (c / "vessel.def").string ();
		if (cls == "Cls/S1") return (c / "S1" / "vessel.def").string ();
		return std::string ();
	};
	std::string text =
		"BEGIN_ENVIRONMENT\n  System Sol\nEND_ENVIRONMENT\n"
		"BEGIN_SHIPS\nA:Cls\n  STATUS Landed Moon\nEND\nA-S1:Cls/S1\n  STATUS Landed Moon\nEND\nB:DeltaGlider\n  STATUS Landed Moon\nEND\nEND_SHIPS\n";
	std::string out, err;
	REQUIRE (AddSnapshots (world.string (), text, defPath, out, err));
	std::stringstream ss (out);
	std::vector<Entry> e;
	REQUIRE (ReadSection (ss, e));
	REQUIRE (e.size () == 1);
	CHECK (e[0].cls == "Cls");
	CHECK (fs::exists (fs::path (SnapshotDir (world.string (), "Cls", e[0].hash)) / "S1" / "vessel.def"));
	CHECK (out.find ("BEGIN_SHIPDEFS") < out.find ("BEGIN_SHIPS"));
	CHECK (out.find ("B:DeltaGlider") != std::string::npos);
	CHECK_FALSE (fs::exists (world / "ShipDefs" / "Cls"));          // (no folder of the member's own)
	// nothing to snapshot: the text as it was
	std::string plain = "BEGIN_SHIPS\nB:DeltaGlider\nEND\nEND_SHIPS\n", out2;
	REQUIRE (AddSnapshots (world.string (), plain, defPath, out2, err));
	CHECK (out2 == plain);
}

TEST_CASE ("ClassRoot", "[shipdefs]")
{
	CHECK (ClassRoot ("Cls") == "Cls");
	CHECK (ClassRoot ("Cls/S1") == "Cls");
	CHECK (ClassRoot ("Cls/S1/Booster") == "Cls");
	CHECK (MemberPath ("Cls/S1/Booster") == "S1/Booster");
	CHECK (MemberPath ("Cls").empty ());
}
