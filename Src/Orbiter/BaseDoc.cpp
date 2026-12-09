// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [basebuilder] A scenario's BEGIN_BASES section (BaseDoc.h)

#include "BaseDoc.h"
#include <cctype>
#include <istream>
#include <ostream>

namespace basedoc {

namespace {

	bool GetLine (std::istream &is, std::string &line, int &lineNo)
	{
		if (!std::getline (is, line)) return false;
		if (!line.empty () && line.back () == '\r') line.pop_back ();
		lineNo++;
		return true;
	}

	std::string Trim (const std::string &s)
	{
		size_t a = 0, b = s.size ();
		while (a < b && std::isspace ((unsigned char)s[a])) a++;
		while (b > a && std::isspace ((unsigned char)s[b - 1])) b--;
		return s.substr (a, b - a);
	}

	// case-insensitive: the first n characters of a and b (n < 0: all, same length)
	bool SameCI (const char *a, const char *b, long n = -1)
	{
		for (long i = 0; n < 0 || i < n; i++) {
			if (std::tolower ((unsigned char)a[i]) != std::tolower ((unsigned char)b[i])) return false;
			if (!a[i]) return true;
		}
		return true;
	}

	bool Is (const std::string &trimmed, const char *kw) { return SameCI (trimmed.c_str (), kw); }

	// "KEY rest of line" (case-insensitive key): the rest, trimmed
	bool Item (const std::string &trimmed, const char *key, std::string &value)
	{
		size_t n = 0;
		while (key[n]) n++;
		if (trimmed.size () <= n || !SameCI (trimmed.c_str (), key, (long)n) || !std::isspace ((unsigned char)trimmed[n])) return false;
		value = Trim (trimmed.substr (n));
		return true;
	}

	bool Fail (std::string *err, int lineNo, const std::string &msg)
	{
		if (err) *err = "BEGIN_BASES line " + std::to_string (lineNo) + ": " + msg;
		return false;
	}

	// a block's body, through the line "endKw" (only that line, trimmed, ends it)
	bool ReadBody (std::istream &is, const char *endKw, std::string &body, int &lineNo)
	{
		std::string line;
		body.clear ();
		while (GetLine (is, line, lineNo)) {
			if (Is (Trim (line), endKw)) return true;
			body += line;
			body += '\n';
		}
		return false;
	}

	void WriteBody (std::ostream &os, const char *begin, const char *end, const std::string &body)
	{
		os << begin << '\n' << body;
		if (!body.empty () && body.back () != '\n') os << '\n';
		os << end << '\n';
	}

} // namespace

bool ParseSection (std::istream &is, std::vector<Entry> &out, std::string *err)
{
	std::string line;
	int lineNo = 0;
	while (GetLine (is, line, lineNo)) {
		std::string t = Trim (line);
		if (t.empty ()) continue;
		if (Is (t, "END_BASES")) return true;
		Entry e{};
		if (Is (t, "NEW")) e.kind = Kind::New;
		else if (Is (t, "EDIT")) e.kind = Kind::Edit;
		else if (Is (t, "REMOVE")) e.kind = Kind::Remove;
		else return Fail (err, lineNo, "expected NEW, EDIT, REMOVE or END_BASES, not \"" + t + "\"");
		bool haveBody = false, ended = false;
		while (!ended && GetLine (is, line, lineNo)) {
			t = Trim (line);
			std::string v;
			if (t.empty ()) continue;
			if (Is (t, "END")) ended = true;
			else if (Item (t, "PLANET", v)) e.planet = v;
			else if (Item (t, "NAME", v)) e.name = v;
			else if (Is (t, "BEGIN_BASEFILE")) {
				if (e.kind == Kind::Remove) return Fail (err, lineNo, "REMOVE takes no BEGIN_BASEFILE");
				if (!ReadBody (is, "END_BASEFILE", e.baseText, lineNo)) return Fail (err, lineNo, "no END_BASEFILE");
				haveBody = true;
			} else if (Is (t, "BEGIN_VKLIGHTS")) {
				if (e.kind == Kind::Remove) return Fail (err, lineNo, "REMOVE takes no BEGIN_VKLIGHTS");
				if (!ReadBody (is, "END_VKLIGHTS", e.vkLights, lineNo)) return Fail (err, lineNo, "no END_VKLIGHTS");
			} else return Fail (err, lineNo, "unexpected \"" + t + "\" in an entry");
		}
		if (!ended) return Fail (err, lineNo, "no END for the entry");
		if (e.planet.empty () || e.name.empty ()) return Fail (err, lineNo, "an entry needs PLANET and NAME");
		if (e.kind != Kind::Remove && !haveBody) return Fail (err, lineNo, "NEW and EDIT need a BEGIN_BASEFILE");
		out.push_back (std::move (e));
	}
	return Fail (err, lineNo, "no END_BASES");
}

void WriteSection (std::ostream &os, const std::vector<Entry> &entries)
{
	if (entries.empty ()) return;
	os << "BEGIN_BASES\n";
	for (const Entry &e : entries) {
		os << (e.kind == Kind::New ? "NEW" : e.kind == Kind::Edit ? "EDIT" : "REMOVE") << '\n';
		os << "  PLANET " << e.planet << '\n';
		os << "  NAME " << e.name << '\n';
		if (e.kind != Kind::Remove) {
			WriteBody (os, "BEGIN_BASEFILE", "END_BASEFILE", e.baseText);
			if (!e.vkLights.empty ()) WriteBody (os, "BEGIN_VKLIGHTS", "END_VKLIGHTS", e.vkLights);
		}
		os << "END\n";
	}
	os << "END_BASES\n";
}

bool ReadFromScenario (std::istream &is, std::vector<Entry> &out, std::string *err)
{
	std::string line;
	int lineNo = 0;
	while (GetLine (is, line, lineNo))
		if (Is (Trim (line), "BEGIN_BASES")) return ParseSection (is, out, err);
	return true;
}

} // namespace basedoc
