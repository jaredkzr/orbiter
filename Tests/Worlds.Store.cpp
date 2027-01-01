// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [basebuilder] Worlds on disk (Src/Orbiter/WorldStore.h): world folders,
// their world.cfg, save names, autosave rotation, BEGIN_WORLD.

#include <catch2/catch_test_macros.hpp>
#include "WorldStore.h"
#include "WorldStart.h"
#include "ShipList.h"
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
	// (two in one second: by their time in full, not by their kinds)
	fs::last_write_time (s / "autosave-0002.scn", fs::last_write_time (s / "quick-0003.scn") - std::chrono::milliseconds (1));
	CHECK (Saves (w.dir)[0].stem == "quick-0003");
	fs::last_write_time (s / "autosave-0002.scn", fs::last_write_time (s / "quick-0003.scn") + std::chrono::milliseconds (1));
	CHECK (Saves (w.dir)[0].stem == "autosave-0002");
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

static const char *GOOD = "BEGIN_ENVIRONMENT\n  System Sol\nEND_ENVIRONMENT\n\nBEGIN_SHIPS\nGL-01:DeltaGlider\n  STATUS Landed Earth\nEND\nEND_SHIPS\n";

static void At (const fs::path &p, int secondsAgo)
{
	fs::last_write_time (p, fs::file_time_type::clock::now () - std::chrono::seconds (secondsAgo));
}

TEST_CASE ("WrittenWholeOrNotAtAll", "[worlds]")
{
	TempRoot r;
	std::string err;
	const fs::path p = r.dir / "a.scn";
	REQUIRE (WriteWhole (p.string (), "one", err));
	REQUIRE (WriteWhole (p.string (), "two", err));
	CHECK (Slurp (p) == "two");
	CHECK_FALSE (fs::exists (p.string () + ".tmp"));

	// a write that cannot be finished leaves the file that was there
	fs::create_directories (p.string () + ".tmp"); // (its place beside is taken)
	CHECK_FALSE (WriteWhole (p.string (), "three", err));
	CHECK_FALSE (err.empty ());
	CHECK (Slurp (p) == "two");

	err.clear ();
	CHECK_FALSE (Commit ((r.dir / "none.tmp").string (), p.string (), err));
	CHECK (Slurp (p) == "two");
}

TEST_CASE ("DamagedSavesFound", "[worlds]")
{
	TempRoot r;
	std::string err;
	const std::string good (GOOD);
	auto check = [&](const std::string &text) { Touch (r.dir / "s.scn", text); err.clear (); return CheckSave ((r.dir / "s.scn").string (), err); };
	CHECK (check (good));
	CHECK_FALSE (check (""));
	CHECK_FALSE (err.empty ());
	CHECK_FALSE (check (good.substr (0, good.size () / 2)));   // cut short
	CHECK_FALSE (check (good.substr (0, good.size () - 12)));  // its last line missing
	CHECK_FALSE (check (good + std::string (64, '\0')));       // (blocks never written)
	CHECK_FALSE (check ("not a scenario\n"));
	std::string crlf;
	for (char c : good) { if (c == '\n') crlf += '\r'; crlf += c; }
	CHECK (check (crlf));
	CHECK_FALSE (CheckSave ((r.dir / "gone.scn").string (), err));
	CHECK (err == "The save is missing.");
}

TEST_CASE ("NewestSaveThatOpens", "[worlds]")
{
	TempRoot r;
	WorldInfo w;
	std::string err;
	REQUIRE (Create (r.str (), "W", "fresh", GOOD, w, err));
	const fs::path s = fs::path (w.dir) / "Saves";
	Touch (s / "autosave-0001.scn", GOOD);
	Touch (s / "autosave-0002.scn", "BEGIN_ENVIR");
	Touch (s / "quick-0001.scn", "");
	At (s / "start.scn", 400), At (s / "autosave-0001.scn", 300), At (s / "autosave-0002.scn", 200), At (s / "quick-0001.scn", 100);
	std::vector<SaveInfo> bad;
	CHECK (EndsWith (NewestGood (w.dir, &bad), "autosave-0001.scn"));
	REQUIRE (bad.size () == 2);
	CHECK (bad[0].stem == "quick-0001");
	Touch (s / "autosave-0001.scn", "x"), Touch (s / "start.scn", "x");
	CHECK (NewestGood (w.dir).empty ());
}

TEST_CASE ("Duplicated", "[worlds]")
{
	TempRoot r;
	WorldInfo w, d;
	std::string err;
	REQUIRE (Create (r.str (), "One", "fresh", GOOD, w, err));
	const fs::path s = fs::path (w.dir) / "Saves";
	Touch (s / "quick-0001.scn", GOOD);
	At (s / "start.scn", 50), At (s / "quick-0001.scn", 500); // (the start is the newer one)
	Touch (fs::path (w.dir) / "ShipDefs" / "A" / "vessel.def", "def");
	CHECK_FALSE (Duplicate (r.str (), "One", "one", d, err));    // taken
	CHECK_FALSE (Duplicate (r.str (), "None", "Two", d, err));
	CHECK_FALSE (fs::exists (r.dir / "Two"));
	REQUIRE (Duplicate (r.str (), "One", " Two ", d, err));
	CHECK (d.name == "Two");
	CHECK (List (r.str ()).size () == 2);
	auto a = Saves (w.dir), b = Saves (d.dir);
	REQUIRE (b.size () == 2);
	CHECK (b[0].stem == a[0].stem);
	CHECK (Slurp (fs::path (d.dir) / "ShipDefs" / "A" / "vessel.def") == "def");
	// apart from each other
	REQUIRE (Remove (r.str (), "One", err));
	CHECK (Saves (d.dir).size () == 2);
}

TEST_CASE ("BranchedForSaveAs", "[worlds]")
{
	TempRoot r;
	WorldInfo w, b;
	std::string err;
	REQUIRE (Create (r.str (), "One", "fresh", GOOD, w, err));
	Touch (fs::path (w.dir) / "ShipDefs" / "A" / "vessel.def", "def");
	CHECK_FALSE (Branch (r.str (), w.dir, "One", b, err));
	REQUIRE (Branch (r.str (), w.dir, "Two", b, err));
	CHECK (Saves (b.dir).empty ());
	CHECK (fs::exists (fs::path (b.dir) / "ShipDefs" / "A" / "vessel.def"));
	CHECK (b.start == "One");
	CHECK (Saves (w.dir).size () == 1); // (the first as it was)
}

TEST_CASE ("RenameKeepsSaves", "[worlds]")
{
	TempRoot r;
	WorldInfo w;
	std::string err;
	REQUIRE (Create (r.str (), "One", "fresh", GOOD, w, err));
	REQUIRE (Rename (r.str (), "One", "Two", err));
	CHECK_FALSE (fs::exists (r.dir / "One"));
	CHECK (NewestGood ((r.dir / "Two").string ()).size () > 0);
	REQUIRE (Rename (r.str (), "Two", "two", err)); // (its case only)
	auto l = List (r.str ());
	REQUIRE (l.size () == 1);
	CHECK (l[0].name == "two");
}

TEST_CASE ("FreeNames", "[worlds]")
{
	TempRoot r;
	CHECK (FreeName (r.str (), "My world") == "My world");
	Make (r, "My world"), Make (r, "my World 2");
	CHECK (FreeName (r.str (), "My world") == "My world 3");
}

TEST_CASE ("OldWorldsIgnored", "[worlds]")
{
	TempRoot r;
	Make (r, "New");
	Touch (r.dir / "Old" / "world.cfg", "Name = Old\nCreated = 2026-12-10 10:00\nStart = fresh\nLastPlayed = 2026-12-10 10:00\n"); // (before Format)
	Touch (r.dir / "Old" / "Saves" / "start.scn", GOOD);
	auto l = List (r.str ());
	REQUIRE (l.size () == 1);
	CHECK (l[0].name == "New");
	std::string err;
	CHECK_FALSE (ValidName ("Old", r.str (), err)); // (its folder is left alone: the name is taken)
}

// ---- [start] a player's worlds: how one begins, which one opens -------------

TEST_CASE ("PlayerStateKept", "[start]")
{
	TempRoot r;
	worldstart::State s = worldstart::ReadState ((r.dir / "none").string ());
	CHECK ((s.world.empty () && !s.opening));
	s.world = "My world 2", s.opening = true;
	worldstart::WriteState ((r.dir / "none").string (), s); // (the folder is made)
	s = worldstart::ReadState ((r.dir / "none").string ());
	CHECK ((s.world == "My world 2" && s.opening));
	CHECK (List ((r.dir / "none").string ()).empty ()); // (no world itself)
}

TEST_CASE ("AWorldBeginsByDay", "[start]")
{
	TempRoot r;
	for (const worldstart::Place &p : worldstart::Places ()) {
		for (double mjd : { 61398.0, 61398.3, 61398.72, 61411.9 }) {
			double t = worldstart::DayTime (p, mjd);
			CHECK (t >= mjd);
			CHECK (t < mjd + 30.0);
			CHECK (std::fabs (worldstart::DayTime (p, t) - t) < 1e-9); // (day already: at once)
		}
		const std::string text = worldstart::Text (p, "Deltaglider", "GL-01", 61398.7, { "GEAR 1 1.0000" }, { "KNEE 1" });
		std::string err;
		Touch (r.dir / "s.scn", text);
		INFO (p.id);
		CHECK (CheckSave ((r.dir / "s.scn").string (), err));
		CHECK (worldstart::SystemOf ((r.dir / "s.scn").string ()) == "Sol");
		CHECK (text.find ("GL-01:Deltaglider\n  STATUS ") != std::string::npos);
		CHECK (text.find ("\n  KNEE 1\n  FUEL 1\n") != std::string::npos); // (in the air and on the ground)
		CHECK (text.find ("  FUEL 1\nEND\n") != std::string::npos); // (without it the tanks are empty)
		CHECK ((text.find ("  GEAR 1 1.0000\n") != std::string::npos) == !p.status.empty ()); // (up on an orbit)
	}
	// (at the Cape, 80.7 deg west: the morning is in the afternoon, UTC)
	double t = worldstart::DayTime (worldstart::Places ()[0], 61398.0);
	CHECK (t - std::floor (t) > 0.55);
	CHECK (t - std::floor (t) < 0.80);
}

TEST_CASE ("ShipNames", "[start]")
{
	CHECK (worldstart::ShipName ("GL", {}) == "GL-01");
	CHECK (worldstart::ShipName ("GL", { "gl-01", "GL-02" }) == "GL-03");
	CHECK (worldstart::ShipName ("My ship:", {}) == "Myship-01"); // (a save could not read blanks and colons back)
	CHECK (worldstart::ShipName ("", {}) == "Ship-01");
}

TEST_CASE ("TheShippedList", "[start]")
{
	std::ifstream is (fs::path (SHIPS_CFG));
	shiplist::Lists l = shiplist::Parse (is);
	auto s = shiplist::Offered (l, { "Deltaglider", "DeltaGliderV", "VkTest_Atlantis" });
	REQUIRE (s.size () == 2); // (no test ship)
	CHECK (s[0].cls == "DeltaGliderV"); // (a new world's first ship)
	CHECK (s[0].ground.empty ());
	CHECK (s[0].first == std::vector<std::string> ({ "KNEE 1" })); // (its checklist at hand)
}

TEST_CASE ("PrebuiltShipsOnly", "[start]")
{
	std::istringstream is ("; a note\nShip = Deltaglider | GL | Delta-glider | A line | pad runway ground orbit | GEAR 1 1.0000; X 2\n"
		"Ship = Gone | GO | Not installed | x | pad\nShip = broken\nHide = Wheel\nHide = DGV_*\n");
	shiplist::Lists l = shiplist::Parse (is);
	CHECK (l.ships.size () == 2);
	auto s = shiplist::Offered (l, { "Addon/XR2", "deltaglider", "DGV_tank", "wheel" });
	REQUIRE (s.size () == 2);
	CHECK (s[0].title == "Delta-glider");
	CHECK (s[0].ground == std::vector<std::string> ({ "GEAR 1 1.0000", "X 2" }));
	CHECK (s[0].where == (shiplist::PAD | shiplist::RUNWAY | shiplist::GROUND | shiplist::ORBIT));
	CHECK ((s[1].title == "XR2" && s[1].addon && s[1].cls == "Addon/XR2"));
	CHECK (shiplist::Find (s, "DELTAGLIDER") == &s[0]);
	CHECK (shiplist::Find (s, "Gone") == nullptr);
}

// [edit] a mission opened as a world
TEST_CASE ("A mission's text as a world's first save")
{
	const std::string scn = "BEGIN_DESC\r\nScript of the day\r\nEND_DESC\r\nBEGIN_ENVIRONMENT\r\n  System Sol\r\n  Date MJD 51982.5\r\n  Help tut,/a.htm\r\n  Script Tut/one\r\n  Playback Some flight\r\nEND_ENVIRONMENT\r\n"
		"BEGIN_SHIPS\r\nGL-01:DeltaGlider\r\n  Script kept\r\nEND\r\nEND_SHIPS\r\n";
	const std::string t = StartText (scn);
	REQUIRE (t.find ("Script of the day") != std::string::npos);
	REQUIRE (t.find ("Script kept") != std::string::npos);
	REQUIRE (t.find ("Date MJD 51982.5") != std::string::npos);
	REQUIRE (t.find ("Tut/one") == std::string::npos);
	REQUIRE (t.find ("Playback") == std::string::npos);
	REQUIRE (t.find ("Help") == std::string::npos);
	TempRoot r;
	WorldInfo w;
	std::string err;
	REQUIRE (NameFrom (r.str (), "# Welcome: to Orbiter?") == "Welcome to Orbiter");
	REQUIRE (NameFrom (r.str (), "///") == "My world");
	const std::string lng = NameFrom (r.str (), std::string (55, 'a') + "\xC3\xA9\xC3\xA9 and more of it");
	REQUIRE (lng == std::string (55, 'a')); // (not half a letter)
	REQUIRE (Create (r.str (), "Landing", "mission", t, w, err));
	REQUIRE (NameFrom (r.str (), "Landing") == "Landing 2");
	REQUIRE (CheckSave ((fs::path (w.dir) / "Saves" / "start.scn").string (), err));
}
