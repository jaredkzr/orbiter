// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [basebuilder] Worlds on disk (Src/Orbiter/WorldStore.h): world folders,
// their world.cfg, save names, autosave rotation, BEGIN_WORLD.

#include <catch2/catch_test_macros.hpp>
#include "WorldStore.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace fs = std::filesystem;
using namespace worlds;

namespace {

struct TempRoot {
	fs::path dir;
	TempRoot () {
		std::random_device rd;
		dir = fs::temp_directory_path () / ("worlds-test-" + std::to_string (rd ()));
		fs::create_directories (dir);
	}
	~TempRoot () { std::error_code ec; fs::remove_all (dir, ec); }
	std::string str () const { return dir.string (); }
};

void Touch (const fs::path &p, const std::string &text = "x")
{
	fs::create_directories (p.parent_path ());
	std::ofstream (p) << text;
}

std::string Slurp (const fs::path &p)
{
	std::ifstream f (p);
	std::stringstream ss;
	ss << f.rdbuf ();
	return ss.str ();
}

bool EndsWith (const std::string &s, const std::string &e)
{
	return s.size () >= e.size () && s.compare (s.size () - e.size (), e.size (), e) == 0;
}

WorldInfo Make (const TempRoot &r, const std::string &name)
{
	WorldInfo w;
	std::string err;
	REQUIRE (Create (r.str (), name, "Tests/Start", "BEGIN_ENVIRONMENT\nEND_ENVIRONMENT\n", w, err));
	return w;
}

} // namespace

TEST_CASE ("NamesRefused", "[worlds]")
{
	TempRoot r;
	std::string err;
	for (const std::string &bad : { std::string (""), std::string ("  "), std::string ("a/b"), std::string ("a\\b"),
			std::string ("a:b"), std::string ("."), std::string (".."), std::string (65, 'x') }) {
		err.clear ();
		CHECK_FALSE (ValidName (bad, r.str (), err));
		CHECK_FALSE (err.empty ());
	}
	CHECK (ValidName ("Moon Base 1", r.str (), err));
	Make (r, "Alpha");
	CHECK_FALSE (ValidName ("alpha", r.str (), err));
	CHECK (ValidName ("alpha", r.str (), err, "Alpha"));
}

TEST_CASE ("CreateListRenameRemove", "[worlds]")
{
	TempRoot r;
	WorldInfo w = Make (r, "Alpha");
	CHECK (Slurp (r.dir / "Alpha" / "world.cfg").find ("Name = Alpha") != std::string::npos);
	CHECK (Slurp (r.dir / "Alpha" / "Saves" / "start.scn") == "BEGIN_ENVIRONMENT\nEND_ENVIRONMENT\n");
	REQUIRE (List (r.str ()).size () == 1);

	std::string err;
	REQUIRE (Rename (r.str (), "Alpha", "Beta", err));
	CHECK (fs::exists (r.dir / "Beta" / "world.cfg"));
	CHECK_FALSE (fs::exists (r.dir / "Alpha"));
	REQUIRE (List (r.str ()).size () == 1);
	CHECK (List (r.str ())[0].name == "Beta");
	CHECK (Slurp (r.dir / "Beta" / "world.cfg").find ("Name = Beta") != std::string::npos);

	Make (r, "Gamma");
	CHECK_FALSE (Rename (r.str (), "Gamma", "beta", err));
	CHECK (fs::exists (r.dir / "Gamma" / "world.cfg"));
	CHECK (List (r.str ()).size () == 2);

	REQUIRE (Remove (r.str (), "Beta", err));
	REQUIRE (Remove (r.str (), "Gamma", err));
	CHECK (List (r.str ()).empty ());
	CHECK_FALSE (Remove (r.str (), "Nobody", err));
}

TEST_CASE ("Numbering", "[worlds]")
{
	TempRoot r;
	WorldInfo w = Make (r, "Alpha");
	CHECK (EndsWith (NextSavePath (w.dir, "autosave"), "Saves/autosave-0001.scn"));
	Touch (fs::path (w.dir) / "Saves" / "autosave-0001.scn");
	Touch (fs::path (w.dir) / "Saves" / "autosave-0007.scn");
	CHECK (EndsWith (NextSavePath (w.dir, "autosave"), "Saves/autosave-0008.scn"));
	CHECK (EndsWith (NextSavePath (w.dir, "quick"), "Saves/quick-0001.scn"));
}

TEST_CASE ("Rotation", "[worlds]")
{
	TempRoot r;
	WorldInfo w = Make (r, "Alpha");
	fs::path s = fs::path (w.dir) / "Saves";
	for (int i = 1; i <= 7; i++) {
		char n[32];
		snprintf (n, sizeof (n), "autosave-%04d.scn", i);
		Touch (s / n);
	}
	Touch (s / "autosave-0002.jpg");
	Touch (s / "quick-0001.scn");
	CHECK (RotateAutosaves (w.dir, 5) == 2);
	CHECK_FALSE (fs::exists (s / "autosave-0001.scn"));
	CHECK_FALSE (fs::exists (s / "autosave-0002.scn"));
	CHECK_FALSE (fs::exists (s / "autosave-0002.jpg"));
	for (int i = 3; i <= 7; i++) {
		char n[32];
		snprintf (n, sizeof (n), "autosave-%04d.scn", i);
		CHECK (fs::exists (s / n));
	}
	CHECK (fs::exists (s / "start.scn"));
	CHECK (fs::exists (s / "quick-0001.scn"));
}

TEST_CASE ("SavesNewestFirst", "[worlds]")
{
	TempRoot r;
	WorldInfo w = Make (r, "Alpha");
	fs::path s = fs::path (w.dir) / "Saves";
	Touch (s / "quick-0003.scn");
	Touch (s / "autosave-0002.scn");
	auto now = fs::file_time_type::clock::now ();
	fs::last_write_time (s / "start.scn", now - std::chrono::seconds (30));
	fs::last_write_time (s / "autosave-0002.scn", now - std::chrono::seconds (20));
	fs::last_write_time (s / "quick-0003.scn", now - std::chrono::seconds (10));
	auto v = Saves (w.dir);
	REQUIRE (v.size () == 3);
	CHECK (v[0].kind == "quick");    CHECK (v[0].number == 3); CHECK (v[0].stem == "quick-0003");
	CHECK (v[1].kind == "autosave"); CHECK (v[1].number == 2);
	CHECK (v[2].kind == "start");    CHECK (v[2].number == 0);
	CHECK (v[0].when > v[1].when);
}

TEST_CASE ("WorldOfSave", "[worlds]")
{
	TempRoot r;
	WorldInfo w = Make (r, "Alpha");
	std::string save = (r.dir / "Alpha" / "Saves" / "quick-0001.scn").string ();
	CHECK (fs::path (WorldOfSave (save)) == r.dir / "Alpha");
	CHECK (WorldOfSave ("Scenarios/Tests/Foo.scn").empty ());
	Touch (r.dir / "Loose" / "Saves" / "a.scn");
	CHECK (WorldOfSave ((r.dir / "Loose" / "Saves" / "a.scn").string ()).empty ());
}

TEST_CASE ("WorldSectionRoundTrip", "[worlds]")
{
	std::stringstream ss;
	ss << "BEGIN_DESC\nEND_DESC\n";
	WriteWorldSection (ss, "Alpha", "quick", 1765300000);
	ss << "BEGIN_SHIPS\nEND_SHIPS\n";
	std::string text = ss.str ();
	CHECK (text.find ("BEGIN_WORLD") != std::string::npos);
	CHECK (text.find ("END_WORLD") != std::string::npos);
	std::string name, kind;
	std::time_t when = 0;
	REQUIRE (ReadWorldSection (ss, name, kind, when));
	CHECK (name == "Alpha");
	CHECK (kind == "quick");
	CHECK (when == 1765300000);
	std::stringstream none ("BEGIN_SHIPS\nEND_SHIPS\n");
	CHECK_FALSE (ReadWorldSection (none, name, kind, when));
}

TEST_CASE ("RotationKeepsProtected", "[worlds]")
{
	// (the save the session was loaded from stays: Restart goes back to it)
	TempRoot r;
	WorldInfo w = Make (r, "Alpha");
	fs::path s = fs::path (w.dir) / "Saves";
	for (int i = 1; i <= 7; i++) {
		char n[32];
		snprintf (n, sizeof (n), "autosave-%04d.scn", i);
		Touch (s / n);
	}
	// (kept besides the newest five)
	CHECK (RotateAutosaves (w.dir, 5, (s / "autosave-0001.scn").string ()) == 1);
	CHECK (fs::exists (s / "autosave-0001.scn"));
	CHECK_FALSE (fs::exists (s / "autosave-0002.scn"));
	CHECK (fs::exists (s / "autosave-0003.scn"));
	CHECK (fs::exists (s / "autosave-0007.scn"));
}
