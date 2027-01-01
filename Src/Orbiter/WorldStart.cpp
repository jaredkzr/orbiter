// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "WorldStart.h"
#include "ShipList.h"
#include "WorldStore.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace worldstart {
namespace {

std::string Trim (const std::string &s)
{
	size_t a = s.find_first_not_of (" \t\r\n"), b = s.find_last_not_of (" \t\r\n");
	return a == std::string::npos ? "" : s.substr (a, b - a + 1);
}

const double PI = 3.14159265358979323846, RAD = PI / 180.0;

/// the length of the body's solar day [d], and the place's mean solar time [day fraction, 0.5: noon]
double SolarTime (const Place &p, double mjd, double &day)
{
	double t;
	if (p.body == "Moon") { // (full moon, noon at longitude 0: 21 January 2000, 4:40)
		day = 29.530589;
		t = (mjd - 51564.195) / day + 0.5;
	} else if (p.body == "Mars") { // (the airy mean time: Allison and McEwen 2000)
		day = 1.0274912517;
		t = (mjd - 51549.0) / day + 0.0009626;
	} else {
		day = 1.0;
		t = mjd;
	}
	t += p.lng / 360.0;
	return t - std::floor (t);
}

} // namespace

const std::vector<Place> &Places ()
{
	static const std::vector<Place> l = {
		{ "cape", "Cape Canaveral", "Earth, on runway 33", "Earth", shiplist::RUNWAY, -80.682494, 28.596794,
			"  STATUS Landed Earth\n  POS -80.6824940 28.5967940\n  HEADING 330.01\n", "  POS 3.2 145 -14\n" },
		{ "brighton", "Brighton Beach", "The Moon, on pad 1", "Moon", shiplist::PAD, -33.4375, 41.125,
			"  STATUS Landed Moon\n  BASE Brighton Beach:1\n", "  POS 3.2 145 -14\n" },
		{ "olympus", "Olympus", "Mars, on pad 1", "Mars", shiplist::PAD, -135.43, 12.74,
			"  STATUS Landed Mars\n  BASE Olympus:1\n", "  POS 3.2 145 -14\n" },
		{ "orbit", "Earth orbit", "300 km up, by day", "Earth", shiplist::ORBIT, 0, 0, "", "  POS 3.2 145 -14\n" },
	};
	return l;
}

double DayTime (const Place &p, double mjd)
{
	if (p.where & shiplist::ORBIT) return mjd;
	double day, t = SolarTime (p, mjd, day);
	const double from = 0.36, to = 0.56; // (about 8:40 to 13:30)
	if (t >= from && t <= to) return mjd;
	double wait = 0.40 - t;
	return mjd + (wait < 0.0 ? wait + 1.0 : wait) * day;
}

std::string Text (const Place &p, const std::string &cls, const std::string &ship, double mjd, const std::vector<std::string> &ground, const std::vector<std::string> &first)
{
	std::ostringstream os;
	char buf[256];
	snprintf (buf, sizeof (buf), "%.6f", mjd);
	os << "BEGIN_DESC\nThe start of a world: " << p.title << "\nEND_DESC\n\n"
	   << "BEGIN_ENVIRONMENT\n  System Sol\n  Date MJD " << buf << "\nEND_ENVIRONMENT\n\n"
	   << "BEGIN_FOCUS\n  Ship " << ship << "\nEND_FOCUS\n\n"
	   << "BEGIN_CAMERA\n  TARGET " << ship << "\n  MODE Extern\n" << p.camera << "  TRACKMODE Locked\n  FOV 50.00\nEND_CAMERA\n\n"
	   << "BEGIN_HUD\n  TYPE " << (p.status.empty () ? "Orbit\n  REF AUTO" : "Surface") << "\nEND_HUD\n\n"
	   << "BEGIN_MFD Left\n  TYPE Surface\nEND_MFD\n\nBEGIN_MFD Right\n  TYPE Orbit\n  PROJ Ship\n  REF " << p.body << "\nEND_MFD\n\n"
	   << "BEGIN_VC\nEND_VC\n\n" // (in the seat; a ship without a cabin: the glass cockpit)
	   << "BEGIN_SHIPS\n" << ship << ":" << cls << "\n";
	if (!p.status.empty ()) {
		os << p.status;
		for (const std::string &g : ground) os << "  " << g << "\n";
	} else {
		// a circular orbit, 50 deg before noon over the day side (the
		// sun's ecliptic longitude: the frame's x points to the equinox)
		const double n = mjd - 51544.5, g = (357.528 + 0.9856003 * n) * RAD;
		const double L = (280.460 + 0.9856474 * n + 1.915 * std::sin (g)) * RAD, a = L - 50.0 * RAD;
		const double r = 6371.01e3 + 300e3, v = std::sqrt (3.986004418e14 / r), inc = 28.0 * RAD;
		snprintf (buf, sizeof (buf), "  STATUS Orbiting %s\n  RPOS %.2f 0.00 %.2f\n", p.body.c_str (), r * std::cos (a), r * std::sin (a));
		os << buf;
		snprintf (buf, sizeof (buf), "  RVEL %.4f %.4f %.4f\n", -v * std::sin (a) * std::cos (inc), v * std::sin (inc), v * std::cos (a) * std::cos (inc));
		os << buf;
	}
	for (const std::string &f : first) os << "  " << f << "\n";
	os << "  FUEL 1\nEND\nEND_SHIPS\n"; // (all tanks: a save that names none has them empty)
	return os.str ();
}

std::string ShipName (const std::string &prefix, const std::vector<std::string> &taken)
{
	std::string pre;
	for (char c : prefix) if (isalnum ((unsigned char)c) || c == '_') pre += c;
	if (pre.empty ()) pre = "Ship";
	for (int n = 1;; n++) {
		char num[16];
		snprintf (num, sizeof (num), "-%02d", n);
		const std::string s = pre + num;
		if (std::none_of (taken.begin (), taken.end (), [&](const std::string &t) {
				return t.size () == s.size () && std::equal (t.begin (), t.end (), s.begin (), [](unsigned char x, unsigned char y) { return tolower (x) == tolower (y); }); }))
			return s;
	}
}

std::string SystemOf (const std::string &savePath)
{
	std::ifstream f (savePath);
	bool in = false;
	for (std::string line; std::getline (f, line);) {
		line = Trim (line);
		if (line == "BEGIN_ENVIRONMENT") in = true;
		else if (line == "END_ENVIRONMENT") break;
		else if (in && line.compare (0, 7, "System ") == 0) return Trim (line.substr (7));
	}
	return "";
}

State ReadState (const std::string &root)
{
	State s;
	std::ifstream f (fs::path (root) / "Player.cfg");
	for (std::string line; std::getline (f, line);) {
		size_t e = line.find ('=');
		if (e == std::string::npos) continue;
		const std::string k = Trim (line.substr (0, e)), v = Trim (line.substr (e + 1));
		if (k == "World") s.world = v;
		else if (k == "Opening") s.opening = v == "TRUE";
	}
	return s;
}

void WriteState (const std::string &root, const State &s)
{
	std::error_code ec;
	fs::create_directories (root, ec);
	std::string err;
	worlds::WriteWhole ((fs::path (root) / "Player.cfg").string (), "World = " + s.world + "\nOpening = " + (s.opening ? "TRUE" : "FALSE") + "\n", err);
}

} // namespace worldstart
