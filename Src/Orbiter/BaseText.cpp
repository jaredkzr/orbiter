// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// [basebuilder] A base's BASE-V2.0 text as objects (BaseText.h).

#include "BaseText.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace basetext {

namespace {

const double PI = 3.14159265358979323846;
const double MESH_REACH = 50.0;   // (a kit mesh's assumed reach without a SCALE [m])
const double PAD_REACH = 56.57;   // (a square pad's reach at scale 1: Lpad::Reach)

std::string Trim (const std::string &s)
{
	size_t a = s.find_first_not_of (" \t\r");
	if (a == std::string::npos) return std::string ();
	return s.substr (a, s.find_last_not_of (" \t\r") - a + 1);
}

std::string Upper (std::string s)
{
	for (char &c : s) c = (char)std::toupper ((unsigned char)c);
	return s;
}

/// a line's first word
std::string First (const std::string &line)
{
	std::istringstream is (line);
	std::string w;
	is >> w;
	return w;
}

bool Loose (const std::string &line)
{
	std::string t = Trim (line);
	return t.empty () || t[0] == ';';
}

std::string Num (double v)
{
	if (std::fabs (v) < 5e-5) v = 0.0;
	char buf[64];
	snprintf (buf, sizeof (buf), "%.4f", v);
	std::string s (buf);
	s.erase (s.find_last_not_of ('0') + 1);
	if (!s.empty () && s.back () == '.') s.pop_back ();
	return s;
}

/// the numbers after an object's line of a key; false: no such line
bool Values (const Object &o, const std::string &key, std::vector<double> &v, int *at = nullptr)
{
	for (size_t i = 0; i < o.lines.size (); i++) {
		std::istringstream is (o.lines[i]);
		std::string k;
		is >> k;
		if (Upper (k) != key) continue;
		v.clear ();
		double x;
		while (is >> x) v.push_back (x);
		if (at) *at = (int)i;
		return true;
	}
	return false;
}

/// sets an object's line of a key (added at `insertAt` when it has none)
void SetLine (Object &o, const std::string &key, const std::string &values, size_t insertAt)
{
	std::vector<double> v;
	int at;
	std::string line = "\t" + key + " " + values;
	if (Values (o, key, v, &at)) o.lines[at] = line;
	else o.lines.insert (o.lines.begin () + std::min (insertAt, o.lines.size ()), line);
}

bool Runway (const Object &o) // (and roads: placed by their ends)
{
	std::string k = Upper (o.keyword);
	return k == "RUNWAY" || k == "RUNWAYLIGHTS" || k == "ROAD";
}

Object RunwayObject (const char *keyword, double x, double z, double h, double len, double width)
{
	double c = std::cos (h * PI / 180.0) * 0.5 * len, s = std::sin (h * PI / 180.0) * 0.5 * len;
	Object o;
	o.keyword = keyword;
	o.lines.push_back ("\tEND1 " + Num (x - c) + " 0 " + Num (z - s));
	o.lines.push_back ("\tEND2 " + Num (x + c) + " 0 " + Num (z + s));
	o.lines.push_back ("\tWIDTH " + Num (width));
	return o;
}

} // namespace

bool Parse (const std::string &text, Doc &out, std::string *err)
{
	out = Doc ();
	std::vector<std::string> lines;
	{
		size_t p = 0;
		while (p < text.size ()) {
			size_t e = text.find ('\n', p);
			if (e == std::string::npos) { lines.push_back (text.substr (p)); p = text.size (); break; }
			lines.push_back (text.substr (p, e - p));
			p = e + 1;
		}
		out.finalNewline = !text.empty () && text.back () == '\n';
	}
	size_t i = 0;
	bool base = false;
	for (; i < lines.size (); i++) {
		std::string w = Upper (First (lines[i]));
		if (w == "BASE-V2.0") base = true;
		out.head.push_back (lines[i]);
		if (w == "BEGIN_OBJECTLIST") { out.hasList = true; i++; break; }
	}
	if (!base) { if (err) *err = "not a base's text (no BASE-V2.0 line)"; return false; }
	if (!out.hasList) return true;
	std::vector<std::string> pending;
	for (; i < lines.size (); i++) {
		const std::string &l = lines[i];
		if (Loose (l)) { pending.push_back (l); continue; }
		std::string w = Upper (First (l));
		if (w == "END_OBJECTLIST") {
			out.tail = pending;
			out.tail.insert (out.tail.end (), lines.begin () + i, lines.end ());
			return true;
		}
		Object o;
		o.keyword = First (l);
		if (l != o.keyword) o.keywordLine = l;
		o.pre.swap (pending);
		size_t j = i + 1;
		for (; j < lines.size () && Upper (First (lines[j])) != "END"; j++) o.lines.push_back (lines[j]);
		if (j == lines.size ()) {
			if (err) *err = "object " + o.keyword + " (line " + std::to_string (i + 1) + ") has no END";
			return false;
		}
		if (lines[j] != "END") o.endLine = lines[j];
		out.objects.push_back (std::move (o));
		i = j;
	}
	out.tail = pending; // (a list that is never closed)
	return true;
}

std::string Write (const Doc &d)
{
	std::vector<std::string> lines (d.head);
	bool open = !d.hasList && !d.objects.empty ();
	if (open) lines.push_back ("BEGIN_OBJECTLIST");
	for (const Object &o : d.objects) {
		lines.insert (lines.end (), o.pre.begin (), o.pre.end ());
		lines.push_back (o.keywordLine.empty () ? o.keyword : o.keywordLine);
		lines.insert (lines.end (), o.lines.begin (), o.lines.end ());
		lines.push_back (o.endLine.empty () ? "END" : o.endLine);
	}
	lines.insert (lines.end (), d.tail.begin (), d.tail.end ());
	if (open) lines.push_back ("END_OBJECTLIST");
	std::string s;
	for (size_t i = 0; i < lines.size (); i++) {
		s += lines[i];
		if (i + 1 < lines.size () || d.finalNewline) s += '\n';
	}
	return s;
}

std::string ObjectsText (const std::vector<Object> &objs)
{
	std::string s;
	for (const Object &o : objs) {
		for (const std::string &l : o.pre) s += l + '\n';
		s += (o.keywordLine.empty () ? o.keyword : o.keywordLine) + '\n';
		for (const std::string &l : o.lines) s += l + '\n';
		s += (o.endLine.empty () ? std::string ("END") : o.endLine) + '\n';
	}
	return s;
}

bool ParseObjects (const std::string &text, std::vector<Object> &out, std::string *err)
{
	Doc d;
	out.clear ();
	std::string t = text;
	if (!t.empty () && t.back () != '\n') t += '\n';
	if (!Parse ("BASE-V2.0\nBEGIN_OBJECTLIST\n" + t + "END_OBJECTLIST\n", d, err)) return false;
	out = d.objects;
	return true;
}

std::string Header (const Doc &d, const std::string &key)
{
	for (const std::string &l : d.head) {
		size_t eq = l.find ('=');
		if (eq == std::string::npos) continue;
		if (Upper (Trim (l.substr (0, eq))) == Upper (key)) return Trim (l.substr (eq + 1));
	}
	return std::string ();
}

void SetHeader (Doc &d, const std::string &key, const std::string &value)
{
	std::string line = key + " = " + value;
	for (std::string &l : d.head) {
		size_t eq = l.find ('=');
		if (eq != std::string::npos && Upper (Trim (l.substr (0, eq))) == Upper (key)) { l = line; return; }
	}
	// (after the last header line: before the object list and any block)
	size_t at = d.head.size ();
	for (size_t i = 0; i < d.head.size (); i++) {
		std::string w = Upper (First (d.head[i]));
		if (w.compare (0, 6, "BEGIN_") == 0) { at = i; break; }
	}
	while (at > 0 && Trim (d.head[at - 1]).empty ()) at--;
	d.head.insert (d.head.begin () + at, line);
}

bool Place (const Object &o, double &x, double &z, double &rotDeg)
{
	std::vector<double> a, b;
	if (Runway (o)) {
		if (!Values (o, "END1", a) || !Values (o, "END2", b) || a.size () < 3 || b.size () < 3) return false;
		x = 0.5 * (a[0] + b[0]);
		z = 0.5 * (a[2] + b[2]);
		rotDeg = std::atan2 (b[2] - a[2], b[0] - a[0]) * 180.0 / PI;
		return true;
	}
	if (!Values (o, "POS", a) || a.size () < 3) return false;
	x = a[0], z = a[2];
	rotDeg = Values (o, "ROT", b) && !b.empty () ? b[0] : 0.0;
	return true;
}

void SetPlace (Object &o, double x, double z, double rotDeg)
{
	std::vector<double> a, b;
	if (Runway (o)) {
		if (!Values (o, "END1", a) || !Values (o, "END2", b) || a.size () < 3 || b.size () < 3) return;
		double half = 0.5 * std::hypot (b[0] - a[0], b[2] - a[2]);
		double c = std::cos (rotDeg * PI / 180.0) * half, s = std::sin (rotDeg * PI / 180.0) * half;
		SetLine (o, "END1", Num (x - c) + " " + Num (a[1]) + " " + Num (z - s), 0);
		SetLine (o, "END2", Num (x + c) + " " + Num (b[1]) + " " + Num (z + s), 1);
		return;
	}
	double y = Values (o, "POS", a) && a.size () >= 2 ? a[1] : 0.0;
	SetLine (o, "POS", Num (x) + " " + Num (y) + " " + Num (z), 0);
	int at = 0;
	Values (o, "POS", a, &at);
	SetLine (o, "ROT", Num (rotDeg), (size_t)at + 1);
}

Object MakeMesh (const std::string &file, double x, double z, double rotDeg)
{
	Object o;
	o.keyword = "MESH";
	o.lines = { "\tFILE " + file, "\tPOS " + Num (x) + " 0 " + Num (z), "\tROT " + Num (rotDeg), "\tOWNMATERIAL" };
	return o;
}

Object MakePad (PadSize s, double x, double z, double rotDeg)
{
	double k = s == PadSize::Small ? 0.6 : s == PadSize::Large ? 1.6 : 1.0;
	Object o;
	o.keyword = "LPAD2";
	o.lines = { "\tPOS " + Num (x) + " 0 " + Num (z), "\tROT " + Num (rotDeg), "\tSCALE " + Num (k) + " " + Num (k) + " " + Num (k) };
	return o;
}

Object MakeMountPad (double x, double z, double rotDeg, double scale, double h, double r)
{
	Object o;
	o.keyword = "LPAD2";
	o.lines = { "\tPOS " + Num (x) + " 0 " + Num (z), "\tROT " + Num (rotDeg), "\tSCALE " + Num (scale) + " " + Num (scale) + " " + Num (scale),
		"\tRAISED " + Num (h) + " " + Num (r) };
	return o;
}

bool RaisedPad (const Object &o, double *h, double *r)
{
	if (Upper (o.keyword).compare (0, 4, "LPAD") != 0) return false;
	std::vector<double> v;
	if (!Values (o, "RAISED", v) || v.size () < 2) return false;
	if (h) *h = v[0];
	if (r) *r = v[1];
	return true;
}

Object MakeRunway (double x, double z, double headingDeg, double length, double width)
{
	return RunwayObject ("RUNWAY", x, z, headingDeg, length, width);
}

Object MakeRunwayLights (double x, double z, double headingDeg, double length, double width)
{
	Object o = RunwayObject ("RUNWAYLIGHTS", x, z, headingDeg, length, width);
	o.lines.push_back ("\tCOUNT1 " + std::to_string (std::max (2, (int)std::lround (length / 50.0))));
	return o;
}

Object MakeRoad (double x, double z, double headingDeg, double length, double width)
{
	return RunwayObject ("ROAD", x, z, headingDeg, length, width);
}

std::string NewBase (const std::string &name, double lngDeg, double latDeg)
{
	char loc[96];
	snprintf (loc, sizeof (loc), "%+.6f %+.6f", lngDeg, latDeg);
	return "BASE-V2.0\nName = " + name + "\nLocation = " + loc + "\nSize = 200\nMapObjectsToSphere = TRUE\n"
		"GroundPatch = " + Num (PATCH_MARGIN) + "\n\nBEGIN_OBJECTLIST\nEND_OBJECTLIST\n";
}

double GroundPatch (const Doc &d)
{
	if (Floating (d)) return 0.0;
	std::string v = Header (d, "GroundPatch");
	return v.empty () ? 0.0 : std::max (0.0, atof (v.c_str ()));
}

double Footprint (const Doc &d)
{
	double r = 0.0;
	for (const Object &o : d.objects) {
		double x, z, rot;
		if (!Place (o, x, z, rot)) continue;
		double reach = MESH_REACH;
		std::vector<double> v;
		if (Runway (o)) {
			std::vector<double> a, b;
			Values (o, "END1", a), Values (o, "END2", b);
			reach = 0.5 * std::hypot (b[0] - a[0], b[2] - a[2]);
		} else if (Values (o, "SCALE", v) && !v.empty ()) {
			double s = std::fabs (v[0]);
			if (v.size () >= 3) s = std::max (s, std::fabs (v[2]));
			reach = Upper (o.keyword).compare (0, 4, "LPAD") == 0 ? PAD_REACH * std::fabs (v[0]) : s;
		} else if (Upper (o.keyword).compare (0, 4, "LPAD") == 0) reach = PAD_REACH;
		r = std::max (r, std::hypot (x, z) + reach);
	}
	return r;
}

// [basebuilder] M7: floating bases

std::string NewFloatingBase (const std::string &name, double lngDeg, double latDeg, double altitude)
{
	char loc[96];
	snprintf (loc, sizeof (loc), "%+.6f %+.6f", lngDeg, latDeg);
	Doc d;
	Parse ("BASE-V2.0\nName = " + name + "\nLocation = " + loc + "\nSize = 300\n"
		"; a floating base: its decks " + Num (altitude) + " m up\nAltitude = " + Num (altitude) + "\n\n"
		"BEGIN_OBJECTLIST\nEND_OBJECTLIST\n", d);
	d.objects.push_back (MakeMesh ("BaseKit\\space_aerostat", 0, 0, 0));
	SyncDecks (d);
	return Write (d);
}

bool Floating (const Doc &d, double *altitude)
{
	std::string v = Header (d, "Altitude");
	if (v.empty ()) return false;
	if (altitude) *altitude = atof (v.c_str ());
	return true;
}

bool IsAerostat (const Object &o)
{
	if (Upper (o.keyword) != "MESH") return false;
	for (const std::string &l : o.lines) {
		std::string t = Trim (l);
		if (Upper (t.substr (0, 4)) != "FILE") continue;
		std::string f = Trim (t.substr (4));
		size_t sl = f.find_last_of ("\\/");
		return Upper (sl == std::string::npos ? f : f.substr (sl + 1)) == "SPACE_AEROSTAT";
	}
	return false;
}

std::vector<Deck> Decks (const Doc &d)
{
	std::vector<Deck> v;
	bool in = false;
	for (const std::string &l : d.head) {
		std::string t = Upper (Trim (l));
		if (t == "BEGIN_DECKS") { in = true; continue; }
		if (t == "END_DECKS") { in = false; continue; }
		Deck k;
		if (in && !t.empty () && t[0] != ';' && sscanf (t.c_str (), "%lf %lf %lf %lf", &k.x, &k.z, &k.r, &k.h) == 4) v.push_back (k);
	}
	return v;
}

void SyncDecks (Doc &d)
{
	if (!Floating (d)) return;
	std::vector<std::string> lines;
	for (const Object &o : d.objects) {
		double x, z, rot;
		if (IsAerostat (o) && Place (o, x, z, rot)) lines.push_back (Num (x) + " " + Num (z) + " " + Num (DECK_RADIUS) + " 0");
	}
	size_t b = d.head.size (), e = d.head.size ();
	for (size_t i = 0; i < d.head.size (); i++) {
		std::string t = Upper (Trim (d.head[i]));
		if (t == "BEGIN_DECKS") b = i;
		else if (t == "END_DECKS" && b < d.head.size ()) { e = i; break; }
	}
	if (b < d.head.size () && e < d.head.size ()) {
		d.head.erase (d.head.begin () + b + 1, d.head.begin () + e);
		d.head.insert (d.head.begin () + b + 1, lines.begin (), lines.end ());
		return;
	}
	// (none yet: before the object list's BEGIN line, or at the head's end)
	size_t at = d.head.size ();
	if (d.hasList && at && Upper (Trim (d.head.back ())) == "BEGIN_OBJECTLIST") at--;
	std::vector<std::string> block { "BEGIN_DECKS" };
	block.insert (block.end (), lines.begin (), lines.end ());
	block.push_back ("END_DECKS");
	block.push_back ("");
	d.head.insert (d.head.begin () + at, block.begin (), block.end ());
}

} // namespace basetext
