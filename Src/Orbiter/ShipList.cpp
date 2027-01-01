// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "ShipList.h"
#include <algorithm>
#include <cctype>
#include <istream>
#include <sstream>

namespace shiplist {
namespace {

std::string Trim (const std::string &s)
{
	size_t a = s.find_first_not_of (" \t\r\n"), b = s.find_last_not_of (" \t\r\n");
	return a == std::string::npos ? "" : s.substr (a, b - a + 1);
}

bool Same (const std::string &a, const std::string &b)
{
	return a.size () == b.size () && std::equal (a.begin (), a.end (), b.begin (), [](unsigned char x, unsigned char y) { return tolower (x) == tolower (y); });
}

} // namespace

Lists Parse (std::istream &is)
{
	Lists l;
	std::string line;
	while (std::getline (is, line)) {
		line = Trim (line);
		if (line.empty () || line[0] == ';') continue;
		size_t e = line.find ('=');
		if (e == std::string::npos) continue;
		const std::string key = Trim (line.substr (0, e)), val = Trim (line.substr (e + 1));
		if (Same (key, "Hide") && !val.empty ()) l.hidden.push_back (val);
		if (!Same (key, "Ship")) continue;
		std::vector<std::string> f;
		std::istringstream ss (val);
		for (std::string s; std::getline (ss, s, '|');) f.push_back (Trim (s));
		if (f.size () < 5 || f[0].empty () || f[2].empty ()) continue;
		Ship s;
		s.cls = f[0], s.prefix = f[1], s.title = f[2], s.line = f[3];
		std::istringstream ws (f[4]);
		for (std::string w; ws >> w;)
			s.where |= Same (w, "pad") ? PAD : Same (w, "runway") ? RUNWAY : Same (w, "ground") ? GROUND : Same (w, "orbit") ? ORBIT : 0;
		for (size_t i : { 5, 6 }) if (f.size () > i) {
			std::istringstream gs (f[i]);
			for (std::string g; std::getline (gs, g, ';');) if (!(g = Trim (g)).empty ()) (i == 5 ? s.ground : s.first).push_back (g);
		}
		l.ships.push_back (s);
	}
	return l;
}

const Ship *Find (const std::vector<Ship> &l, const std::string &cls)
{
	for (const Ship &s : l) if (Same (s.cls, cls)) return &s;
	return nullptr;
}

std::vector<Ship> Offered (const Lists &l, const std::vector<std::string> &classes)
{
	std::vector<Ship> out;
	auto in = [](const std::vector<std::string> &v, const std::string &c) { return std::any_of (v.begin (), v.end (), [&](const std::string &x) { return Same (x, c); }); };
	for (const Ship &s : l.ships) if (in (classes, s.cls)) out.push_back (s);
	for (const std::string &c : classes) {
		if (Find (l.ships, c) || in (l.hidden, c) || std::any_of (l.hidden.begin (), l.hidden.end (), [&](const std::string &h) {
			return h.back () == '*' && c.size () >= h.size () - 1 && Same (h.substr (0, h.size () - 1), c.substr (0, h.size () - 1)); })) continue;
		Ship s;
		s.cls = c;
		s.title = c.substr (c.find_last_of ('/') + 1);
		s.line = "From an add-on";
		s.where = PAD | RUNWAY | GROUND | ORBIT;
		s.addon = true;
		out.push_back (s);
	}
	return out;
}

} // namespace shiplist
