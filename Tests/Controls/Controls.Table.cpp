// The table of functions, both layouts, the ships' files and the player's keys

#include <catch2/catch_test_macros.hpp>
#include "Table.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <regex>
#include <set>
#include <sstream>

using namespace controls;

namespace {

std::string File (const std::string &path)
{
	std::ifstream ifs (std::string (SOURCE) + "/" + path, std::ios::binary);
	std::stringstream ss;
	ss << ifs.rdbuf ();
	return ss.str ();
}

const char *const STOCK[] = {"DeltaGlider", "DG-S", "DeltaGliderV", "ShuttleA", "ShuttlePB", "Atlantis", "nasa_mmu", "HST", "Quadcopter", "DGDef"};

std::string Text (const Findings &f)
{
	std::string t;
	for (const Finding &x : f) t += std::to_string (x.line) + ": " + x.text + "\n";
	return t;
}

std::string Text (const std::vector<Clashing> &c)
{
	std::string t;
	for (const Clashing &x : c) t += x.a + " / " + x.b + " " + x.key.Text () + (x.ship.empty () ? "" : " (" + x.ship + ")") + "\n";
	return t;
}

/// The table and all stock ships, as delivered
Table Whole ()
{
	Table t;
	Findings f;
	t.Load (std::string (SOURCE) + "/Config/Controls/Functions.cfg", f);
	for (const char *s : STOCK) REQUIRE (t.LoadShip (s, std::string (SOURCE) + "/Config/Vessels/" + s + ".controls", f));
	INFO (Text (f));
	REQUIRE (f.empty ());
	return t;
}

Combo K (const char *text) { Combo c; REQUIRE (Combo::Parse (text, c)); return c; }

/// Keys held down
struct Down {
	char k[256];
	Down (std::initializer_list<const char*> keys) { std::memset (k, 0, sizeof k); for (const char *x : keys) k[K (x).key] = (char)0x80; }
};

std::string At (const Table &t, const char *key, std::initializer_list<const char*> with, Place place, const char *ship = nullptr, bool moving = false)
{
	Down d (with);
	d.k[K (key).key] = (char)0x80;
	Table::Context c;
	c.place = place, c.moving = moving, c.ship = ship ? t.FindShip (ship) : nullptr;
	const Function *f = t.Pressed (K (key).key, d.k, c);
	return f ? f->id : "";
}

std::set<std::string> Held (const Table &t, std::initializer_list<const char*> keys, Place place, const char *ship = nullptr, bool moving = false)
{
	Table::Context c;
	c.place = place, c.moving = moving, c.ship = ship ? t.FindShip (ship) : nullptr;
	std::set<std::string> r;
	for (const Function *f : t.HeldNow (Down (keys).k, c)) r.insert (f->id);
	return r;
}
typedef std::set<std::string> Set;

/// name -> key of the old key map, read from its source
std::map<std::string, uint16_t> OldKeys ()
{
	std::map<std::string, uint16_t> codes, r;
	const std::string api = File ("Orbitersdk/include/OrbiterAPI.h"), src = File ("Src/Orbiter/Keymap.cpp");
	const std::regex def ("#define\\s+(OAPI_KEY_\\w+)\\s+(0x[0-9A-Fa-f]+)");
	for (std::sregex_iterator i (api.begin (), api.end (), def), e; i != e; ++i) codes[(*i)[1]] = (uint16_t)std::stoul ((*i)[2], nullptr, 16);
	codes["KMOD_LSHIFT"] = LSHIFT, codes["KMOD_RSHIFT"] = RSHIFT, codes["KMOD_SHIFT"] = SHIFT;
	codes["KMOD_LCTRL"] = LCTRL, codes["KMOD_RCTRL"] = RCTRL, codes["KMOD_CTRL"] = CTRL;
	codes["KMOD_LALT"] = LALT, codes["KMOD_RALT"] = RALT, codes["KMOD_ALT"] = ALT;
	const std::string body = src.substr (src.find ("lkeyspec[LKEY_COUNT] = {"));
	const std::regex row ("\\{([^{}\"]+),\\s*\"(\\w+)\"\\}"), word ("\\w+");
	const std::string rows = body.substr (0, body.find ("};"));
	for (std::sregex_iterator i (rows.begin (), rows.end (), row), e; i != e; ++i) {
		const std::string v = (*i)[1];
		uint16_t code = 0;
		for (std::sregex_iterator j (v.begin (), v.end (), word); j != e; ++j) {
			INFO (j->str ());
			REQUIRE ((codes.count (j->str ()) || j->str () == "0"));
			code |= codes[j->str ()];
		}
		r[(*i)[2]] = code;
	}
	return r;
}

} // namespace

TEST_CASE ("Keys as text", "[keys]")
{
	for (int code = 0; code < 256; code++) if (!KeyName ((uint8_t)code).empty ())
		for (uint16_t mod : {0, (int)CTRL, (int)ALT, (int)SHIFT, (int)LCTRL, (int)RSHIFT, CTRL | ALT, LCTRL | ALT | SHIFT}) {
			const Combo c {(uint8_t)code, mod};
			Combo back;
			INFO (c.Text ());
			REQUIRE (Combo::Parse (c.Text (), back));
			CHECK (back == c);
		}
	Combo c;
	CHECK (K ("ctrl+num +").Text () == "Ctrl+Num +");
	CHECK (K ("Alt+Shift+-").Text () == "Alt+Shift+-");
	for (const char *bad : {"", "Ctrl+", "+", "Ctrl", "Num", "Alt+Alt+A", "LShift+RShift+A", "Q W", "F13", "Ctrl+Ctrl"}) {
		INFO (bad);
		CHECK (!Combo::Parse (bad, c));
		CHECK (!c);
	}
	CHECK (Combo::ParseOld ("ADD CTRL ALT", c)); CHECK (c.Text () == "Ctrl+Alt+Num +");
	CHECK (Combo::ParseOld (" ADD  LCTRL ", c)); CHECK (c.Text () == "LCtrl+Num +");
	CHECK (!Combo::ParseOld ("CTRL", c));
	CHECK (Clash (K ("LCtrl+A"), K ("Ctrl+A")));
	CHECK (!Clash (K ("LCtrl+A"), K ("RCtrl+A")));
	CHECK (!Clash (K ("Ctrl+A"), K ("Ctrl+Alt+A")));
}

TEST_CASE ("Key codes are Orbiter's", "[keys]")
{
	const std::string api = File ("Orbitersdk/include/OrbiterAPI.h");
	const std::regex def ("#define\\s+OAPI_KEY_(\\w+)\\s+(0x[0-9A-Fa-f]+)");
	const std::set<std::string> other = {"SYSRQ", "PAUSE", "PRIOR", "NEXT", "RETURN", "LMENU", "RMENU", "LWIN", "RWIN", "APPS"};
	int n = 0;
	for (std::sregex_iterator i (api.begin (), api.end (), def), e; i != e; ++i) {
		const uint8_t code = (uint8_t)std::stoul ((*i)[2], nullptr, 16);
		INFO ((*i)[1]);
		if (!other.count ((*i)[1])) CHECK (!KeyName (code).empty ());
		n++;
	}
	CHECK (n > 90);
	const std::string src = File ("Src/Orbiter/Keymap.cpp");
	const std::regex name ("\\{OAPI_KEY_(\\w+),\\s*\"(\\w+)\"\\}");
	for (std::sregex_iterator i (src.begin (), src.begin () + src.find ("lkeyspec["), name), e; i != e; ++i) {
		std::smatch m;
		REQUIRE (std::regex_search (api, m, std::regex ("#define\\s+OAPI_KEY_" + (*i)[1].str () + "\\s+(0x[0-9A-Fa-f]+)")));
		Combo c;
		INFO ((*i)[2]);
		CHECK (Combo::ParseOld ((*i)[2], c));
		CHECK (c.key == std::stoul (m[1], nullptr, 16));
	}
}

TEST_CASE ("Every function has a name, a group and a ship", "[table]")
{
	const Table t = Whole ();
	CHECK (t.Functions ().size () > 180);
	std::set<std::string> labels;
	// no ship takes this yet: the DG-V and the Shuttle-A choose the load first
	const Set nobody = {"payload_release"};
	for (const Function &f : t.Functions ()) {
		INFO (f.id);
		CHECK (!f.label.empty ());
		CHECK (!f.group.empty ());
		CHECK (f.label.size () <= 40);
		CHECK (labels.insert (f.group + "/" + f.label).second);
		bool has = !f.ofShip;
		for (const auto &s : t.Ships ()) if (s.second.Has (f.id)) has = true;
		CHECK (has != (nobody.count (f.id) == 1));
	}
}

TEST_CASE ("The built-in table is the file's", "[table]")
{
	CHECK (std::string (Table::BuiltIn ()) == File ("Config/Controls/Functions.cfg"));
}

TEST_CASE ("No key means two things in one ship", "[table]")
{
	Table t = Whole ();
	for (Layout l : {KERBAL, ORBITER}) {
		t.Use (l);
		INFO (LAYOUT_NAME[l] << "\n" << Text (t.Clashes ()));
		CHECK (t.Clashes ().empty ());
	}
	t.Use (KERBAL);
	// out of the seat the attitude and throttle keys move the pilot; attitude and throttle do not count there
	INFO (Text (t.Shadowed ()));
	CHECK (t.Shadowed ().empty ());
}

TEST_CASE ("A clash is found", "[table]")
{
	Table t = Whole ();
	const std::string text = File ("Config/Controls/Functions.cfg");
	Findings f;
	auto with = [&](const std::string &line) { Table x = t; REQUIRE (x.Parse (text + "\n[More]\n" + line + "\n", f)); return Text (x.Clashes ()); };
	CHECK (with ("a | A | press | flight | G | none") == "gear / a G (Atlantis)\n");
	CHECK (with ("a | A | hold | flight | LAlt+X | none") == "trim_zero / a Alt+X\n");
	CHECK (with ("a | A | press | flight | Ctrl+F8 | none") == "throttle_down / a Ctrl+F8\nmfd_left / a Ctrl+F8\n");
	CHECK (with ("a | A | press | builder | G | none").empty ());
	CHECK (with ("a | A | press | seat | Alt+[ | none") == "lean_left / a Alt+[\n");
	CHECK (with ("a | A | press | cabin | G | none").empty ());
}

TEST_CASE ("The desktop's keys are left alone", "[table]")
{
	std::set<std::string> desk = {"Alt+Space", "Alt+F2", "Alt+F4", "Alt+F6", "Alt+F7", "Alt+F8", "Alt+F10", "Alt+Tab", "Alt+Esc", "Alt+`",
		"Print", "Shift+Print", "Alt+Print", "Ctrl+Alt+Left", "Ctrl+Alt+Right", "Ctrl+Alt+Up", "Ctrl+Alt+Down", "Ctrl+Alt+T", "Ctrl+Alt+D",
		"Ctrl+Alt+Del", "Ctrl+Alt+Esc", "Ctrl+Alt+Tab"};
	for (int i = 1; i <= 12; i++) desk.insert ("Ctrl+Alt+F" + std::to_string (i));
	const Table t = Whole ();
	for (const Function &f : t.Functions ()) for (const Keys &k : f.keys) for (const Combo &c : k) {
		INFO (f.id << " " << c.Text ());
		CHECK (!desk.count (c.Text ()));
	}
}

TEST_CASE ("Every function of the old key map is there, with its old key", "[old]")
{
	const Table t = Whole ();
	const auto old = OldKeys ();
	CHECK (old.size () == 108);
	std::set<std::string> names;
	for (const Function &f : t.Functions ()) if (!f.oldName.empty ()) {
		INFO (f.id << " " << f.oldName);
		CHECK (names.insert (f.oldName).second);
		REQUIRE (old.count (f.oldName));
		CHECK (f.oldKey.Text () == Combo::Of (old.at (f.oldName)).Text ());
	}
	for (const auto &o : old) { INFO (o.first); CHECK (names.count (o.first)); }
}

TEST_CASE ("What is pressed", "[press]")
{
	Table t = Whole ();
	CHECK (At (t, "G", {}, SEAT, "DeltaGliderV") == "gear");
	CHECK (At (t, "G", {}, SEAT, "ShuttlePB") == "");
	CHECK (At (t, "G", {}, SEAT) == "");
	CHECK (At (t, "G", {}, OUTSIDE, "ShuttleA") == "gear");
	CHECK (At (t, "G", {"LAlt"}, SEAT, "DeltaGliderV") == "gimbals");
	CHECK (At (t, "G", {"LShift"}, SEAT, "DeltaGliderV") == "gear");      // (Shift is the throttle: it can be held)
	CHECK (At (t, "G", {"LCtrl"}, SEAT, "DeltaGliderV") == "gear");
	CHECK (At (t, "G", {"RCtrl"}, SEAT, "DeltaGliderV") == "");           // (the left MFD's)
	CHECK (At (t, "O", {}, SEAT, "DeltaGliderV") == "leave_seat");
	CHECK (At (t, "O", {}, CABIN, "DeltaGliderV") == "leave_seat");
	CHECK (At (t, "7", {}, SEAT, "Atlantis") == "arm_grapple");
	CHECK (At (t, "7", {}, SEAT, "DeltaGlider") == "airlock_outer");
	CHECK (At (t, "F8", {}, SEAT) == "cockpit_mode");
	CHECK (At (t, "F8", {}, OUTSIDE) == "");
	CHECK (At (t, "V", {}, OUTSIDE) == "camera_next");
	CHECK (At (t, "V", {}, SEAT) == "camera_next");                       // (the next view, inside too)
	CHECK (At (t, "V", {}, CABIN) == "");
	CHECK (Held (t, {"A"}, SEAT) == Set {"roll_left"});
	CHECK (Held (t, {"Q"}, SEAT) == Set {"yaw_left"});
	CHECK (At (t, "B", {}, OUTSIDE, "nasa_mmu") == "suit_in");
	CHECK (Held (t, {"B"}, OUTSIDE, "nasa_mmu") == Set {});
	CHECK (Held (t, {"B"}, OUTSIDE, "HST") == Set {"brakes"});
	CHECK (At (t, "W", {}, SEAT) == "");                                  // (held, not pressed)
	CHECK (At (t, "Del", {}, MAP) == "node_delete");

	CHECK (At (t, "Q", {}, BUILDER) == "build_left");
	CHECK (At (t, "Q", {"LShift"}, BUILDER) == "build_left_fine");       // (no throttle there)
	CHECK (At (t, "Z", {"LCtrl"}, BUILDER) == "build_undo");
	CHECK (At (t, "Z", {}, BUILDER) == "");

	CHECK (Held (t, {"W", "D", "LShift"}, SEAT) == Set {"pitch_down", "roll_right", "throttle_up"});
	CHECK (Held (t, {"W", "LShift", "Q"}, CABIN, "DeltaGliderV") == Set {"turn_left", "walk_ahead", "walk_up"});
	CHECK (Held (t, {"H", "W"}, SEAT) == Set {"move_forward", "pitch_down"});
	CHECK (Held (t, {"LAlt", "W"}, SEAT) == Set {"trim_down"});
	CHECK (Held (t, {"RShift"}, SEAT) == Set {});
	CHECK (Held (t, {"LAlt", "PgUp"}, SEAT, "DG-S") == Set {"scramjet_up"});
	CHECK (Held (t, {"LAlt", "PgUp"}, SEAT, "ShuttleA") == Set {"pods_up"});
	CHECK (Held (t, {"LAlt", "PgUp"}, SEAT, "DeltaGlider") == Set {});

	t.Use (ORBITER);
	CHECK (Held (t, {"Num 8"}, SEAT) == Set {"pitch_down"});
	CHECK (Held (t, {"Num 8"}, SEAT, nullptr, true) == Set {"move_down"});
	CHECK (Held (t, {"Num 8", "LCtrl"}, SEAT) == Set {"fine_pitch_down"});
	CHECK (At (t, "G", {"LShift"}, SEAT, "DeltaGliderV") == "");          // (here Shift is the MFD's)
	CHECK (At (t, "D", {}, SEAT, "DeltaGliderV") == "radiator");
	CHECK (At (t, "D", {}, CABIN, "DeltaGliderV") == "");                 // (it moves the pilot)
	CHECK (Held (t, {"D"}, CABIN, "DeltaGliderV") == Set {"walk_right"});
	CHECK (At (t, "U", {"LCtrl"}, SEAT, "Atlantis") == "antenna");
	CHECK (At (t, "1", {"LCtrl"}, SEAT, "HST") == "antenna");
	CHECK (At (t, "Del", {}, MAP) == "node_delete");
	CHECK (Held (t, {"Del"}, SEAT) == Set {"trim_up"});
	CHECK (Held (t, {"Del"}, MAP) == Set {});
}

TEST_CASE ("The player's keys", "[own]")
{
	Table t = Whole ();
	CHECK (Text (t.Taken ("hud", K ("G"))) == "hud / gear G (Atlantis)\n");
	CHECK (t.Taken ("hud", K ("F2")).empty ());
	CHECK (t.Taken ("node_delete", K ("G")).empty ());

	REQUIRE (t.Swap ("hud", 0, "gear", K ("G")));
	CHECK (t.KeysOf ("hud")[0] == K ("G"));
	CHECK (t.KeysOf ("gear")[0] == K ("F2"));
	CHECK (t.Clashes ().empty ());
	REQUIRE (t.Set ("prograde", 1, K ("Num 5")));
	REQUIRE (t.Set ("quit", 0, K ("Ctrl+Q")));
	REQUIRE (t.Set ("save", 0, Combo ()));
	t.Use (ORBITER);
	REQUIRE (t.Set ("map", 0, K ("Alt+M")));

	const std::string text = t.Write ();
	Table u = Whole ();
	Findings f;
	u.Read (text, f);
	INFO (text << Text (f));
	CHECK (f.empty ());
	CHECK (u.Current () == ORBITER);
	CHECK (u.Write () == text);
	CHECK (u.KeysOf ("map")[0] == K ("Alt+M"));
	CHECK (u.KeysOf ("hud")[0] == K ("Ctrl+H"));
	u.Use (KERBAL);
	CHECK (u.KeysOf ("hud")[0] == K ("G"));
	CHECK (u.KeysOf ("prograde")[0] == K ("="));
	CHECK (u.KeysOf ("prograde")[1] == K ("Num 5"));
	CHECK (!u.KeysOf ("save")[0]);
	CHECK (u.Changed ("save"));
	u.Reset ("save");
	CHECK (u.KeysOf ("save")[0] == K ("F5"));
	u.Set ("gear", 0, K ("G"));           // (back by hand: no longer a change)
	CHECK (!u.Changed ("gear"));
	u.ResetAll ();
	CHECK (u.KeysOf ("hud")[0] == K ("F2"));
	CHECK (!u.Set ("nothing", 0, K ("A")));
}

TEST_CASE ("The player's file with mistakes in it", "[own][broken]")
{
	Table t = Whole ();
	Findings f;
	t.Read ("hud = A\nLayout = Kerbal\n[Kerbal]\nhud = Hyper+A\ngear = F2 | none | F3\nwarp_core = Alt+Z\nnonsense\npause = Alt+Z\n[Klingon]\npause = A\n", f);
	INFO (Text (f));
	CHECK (f.size () == 7);
	CHECK (t.KeysOf ("hud")[0] == K ("F2"));
	CHECK (t.KeysOf ("gear")[0] == K ("G"));
	CHECK (t.KeysOf ("pause")[0] == K ("Alt+Z"));
	CHECK (t.Write ().find ("warp_core = Alt+Z") != std::string::npos);   // (an add-on's: it may come back)
}

TEST_CASE ("An old keymap.cfg", "[old]")
{
	// as Orbiter wrote it, nothing changed: the Kerbal layout stays
	std::string same;
	const auto old = OldKeys ();
	for (const auto &o : old) {
		const Combo c = Combo::Of (o.second);
		std::string k;
		for (const char *name : {"ESC", "MINUS", "EQUALS", "LBRACKET", "RBRACKET", "SEMICOLON", "APOSTROPHE", "COMMA", "PERIOD", "MULTIPLY", "SUBTRACT", "ADD", "DECIMAL", "DIVIDE", "SYSRQ",
			"PGUP", "PGDOWN", "INSERT", "DELETE", "LEFT", "RIGHT", "UP", "DOWN", "HOME", "END"}) {
			Combo x;
			if (Combo::ParseOld (name, x) && x.key == c.key) k = name;
		}
		if (k.empty ()) k = KeyName (c.key).compare (0, 4, "Num ") ? KeyName (c.key) : "NUMPAD" + KeyName (c.key).substr (4);
		if (c.mod & CTRL) k += " CTRL";
		if (c.mod & ALT) k += " ALT";
		if (c.mod & SHIFT) k += " SHIFT";
		same += o.first + " = " + k + "\n";
	}
	Table t = Whole ();
	Findings f;
	CHECK (t.ReadOld (same, f) == 0);
	INFO (Text (f) << same);
	CHECK (f.empty ());
	CHECK (t.Current () == KERBAL);

	// two keys changed: they are taken over, and with them the layout
	CHECK (t.ReadOld (same + "Pause = P\nMapView = F12 ALT\n", f) == 2);
	CHECK (t.Current () == ORBITER);
	CHECK (t.KeysOf ("pause")[0] == K ("P"));
	CHECK (t.KeysOf ("map")[0] == K ("Alt+F12"));
	CHECK (t.KeysOf ("hud")[0] == K ("Ctrl+H"));
	CHECK (t.Clashes ().empty ());

	// a changed key that a newer function has: the player's wins
	Table u = Whole ();
	f.clear ();
	CHECK (u.ReadOld ("Pause = F7\n", f) == 1);
	CHECK (u.KeysOf ("pause")[0] == K ("F7"));
	CHECK (!u.KeysOf ("builder")[0]);
	CHECK (f.size () == 1);
	CHECK (u.Clashes ().empty ());
}

TEST_CASE ("A broken old keymap.cfg", "[old][broken]")
{
	Table t = Whole ();
	Findings f;
	CHECK (t.ReadOld ("Pause\nPause = HYPER\nWarp = A\n= \n====\n; Pause = A\n\nQuit = Q ALT WHATEVER\nHUD =\n", f) == 2);
	CHECK (t.KeysOf ("quit")[0] == K ("Alt+Q"));
	CHECK (!t.KeysOf ("hud")[0]);
	CHECK (t.KeysOf ("pause")[0] == K ("Ctrl+P"));
	CHECK (f.size () >= 5);
}

TEST_CASE ("Broken tables and ships", "[broken]")
{
	Table t = Whole ();
	Findings f;
	const size_t n = t.Functions ().size ();
	CHECK (!t.Parse ("", f));
	CHECK (!t.Parse ("nothing | to | see | here", f));
	CHECK (t.Functions ().size () == n);

	// missing file, or one that lost functions: the built-in ones are there
	Table u;
	f.clear ();
	u.Load ("/nowhere/Functions.cfg", f);
	CHECK (f.size () == 1);
	Table whole;
	Findings none;
	whole.Parse (Table::BuiltIn (), none);
	CHECK (u.Functions ().size () == whole.Functions ().size ());
	const std::string half = std::filesystem::temp_directory_path ().string () + "/controls-table-test.cfg";
	std::ofstream (half) << "[Attitude]\npitch_down | Nose down | hold | seated turn | Hyper+W | Num 8\nx | X | press | nowhere | A | A\npitch_up | Up | sometimes | flight | A | A\n";
	u = Table ();
	f.clear ();
	u.Load (half, f);
	std::filesystem::remove (half);
	CHECK (u.Functions ().size () == whole.Functions ().size ());
	CHECK (!u.KeysOf ("pitch_down")[0]);
	CHECK (u.KeysOf ("pitch_up")[0] == K ("S"));
	CHECK (f.size () == whole.Functions ().size () - 1 + 3);

	f.clear ();
	const Ship &s = t.ParseShip ("Broken", "gear\ngear | push G\ngear | key Hyper\ngear | event GEAR UP DOWN\nwarp | key W\nhatch | key U | colour red\n"
		"+ Laser | L | none | none | key L\n+ laser | Laser | L | none | key L\n+ laser | Laser | L | none | key L\nradiator | action\n", f);
	INFO (Text (f));
	CHECK (s.has.size () == 2);
	CHECK (s.Has ("hatch"));
	CHECK (s.Has ("laser"));
	CHECK (f.size () == 9);
	CHECK (t.Find ("laser")->group == "Ship");
	CHECK (Text (t.Clashes ()) == "move_right / laser L (Broken)\n");
	CHECK (t.LoadShip ("Nobody", "/nowhere/Nobody.controls", f) == nullptr);
}

TEST_CASE ("Nothing a file holds stops the program", "[broken]")
{
	std::mt19937 rnd (7);
	const std::string table = File ("Config/Controls/Functions.cfg"), ship = File ("Config/Vessels/DeltaGliderV.controls");
	Table t = Whole ();
	t.Set ("hud", 0, K ("G"));
	const std::string own = t.Write (), old = "Pause = P CTRL\nHUD = H CTRL\nMapView = M ALT\n";
	for (int i = 0; i < 300; i++) {
		auto spoil = [&](std::string s) {
			for (int k = 0; k < 1 + (int)(rnd () % 20); k++) {
				const size_t at = rnd () % s.size ();
				switch (rnd () % 4) {
				case 0: s[at] = (char)rnd (); break;
				case 1: s.erase (at, rnd () % 40); break;
				case 2: s.insert (at, std::string (rnd () % 9, "|=[]\n \"+;"[rnd () % 9])); break;
				case 3: s.insert (at, s.substr (rnd () % s.size (), rnd () % 60)); break;
				}
				if (s.empty ()) s = "x";
			}
			return s;
		};
		Table x = t;
		Findings f;
		x.Parse (spoil (table), f);
		x.ParseShip ("DeltaGliderV", spoil (ship), f);
		x.Read (spoil (own), f);
		x.ReadOld (spoil (old), f);
		x.Clashes ();
		At (x, "G", {"LAlt"}, SEAT, "DeltaGliderV");
		Findings g;
		Table y = x;
		y.Read (x.Write (), g);
		CHECK (y.Write () == x.Write ());
	}
}

TEST_CASE ("How a ship is told", "[ship]")
{
	const Table t = Whole ();
	const Drive &r = t.FindShip ("DeltaGlider")->has.at ("retro_doors");
	CHECK (r.how == Drive::Event);
	CHECK (r.name == "RCOVER");
	CHECK (r.Next (0) == "OPEN");
	CHECK (r.Next (1) == "CLOSE");
	const Drive &p = t.FindShip ("shuttlea")->has.at ("pod_angle");
	CHECK (p.Next (0) == "3 SET 1.570796");
	CHECK (p.Next (0.5) == "3 SET 3.141593");
	CHECK (p.Next (1) == "3 SET 0");
	CHECK (t.FindShip ("DeltaGliderV")->has.at ("floodlights").key == K ("Ctrl+Alt+L"));
	for (const auto &s : t.Ships ()) for (const auto &d : s.second.has) {   // (a held key for a held function)
		INFO (s.first << " " << d.first);
		CHECK ((d.second.how == Drive::Held) == (t.Find (d.first)->kind == Kind::Hold));
	}
}
