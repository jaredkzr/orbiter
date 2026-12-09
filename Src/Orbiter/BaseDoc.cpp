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

	// reads a section line by line, keeping the current entry's raw text, so
	// that a failure keeps what cannot be read (written back as it was)
	struct Reader {
		std::istream &is;
		int lineNo = 0;
		std::string raw;      // the current entry's lines so far
		bool endSeen = false; // END_BASES read

		bool Next (std::string &line)
		{
			if (endSeen || !GetLine (is, line, lineNo)) return false;
			if (Is (Trim (line), "END_BASES")) { endSeen = true; return false; }
			raw += line;
			raw += '\n';
			return true;
		}

		// a failure: the entry's text and the rest through END_BASES into tail
		bool Fail (std::string *err, std::string *tail, const std::string &msg)
		{
			if (err) *err = "BEGIN_BASES line " + std::to_string (lineNo) + ": " + msg;
			std::string line;
			while (Next (line));
			if (tail) *tail = raw;
			return false;
		}
	};

	// a block's body, through the line "endKw" (only that line, trimmed, ends
	// it; END_BASES too, as a failure: the scenario's next sections are not
	// base text)
	bool ReadBody (Reader &r, const char *endKw, std::string &body)
	{
		std::string line;
		body.clear ();
		while (r.Next (line)) {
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

bool ParseSection (std::istream &is, std::vector<Entry> &out, std::string *err, std::string *rawTail)
{
	Reader r{ is };
	std::string line;
	if (rawTail) rawTail->clear ();
	for (;;) {
		r.raw.clear ();
		if (!r.Next (line)) {
			if (r.endSeen) return true;
			return r.Fail (err, rawTail, "no END_BASES");
		}
		std::string t = Trim (line);
		if (t.empty ()) continue;
		Entry e{};
		if (Is (t, "NEW")) e.kind = Kind::New;
		else if (Is (t, "EDIT")) e.kind = Kind::Edit;
		else if (Is (t, "REMOVE")) e.kind = Kind::Remove;
		else return r.Fail (err, rawTail, "expected NEW, EDIT, REMOVE or END_BASES, not \"" + t + "\"");
		bool haveBody = false, ended = false;
		while (!ended && r.Next (line)) {
			t = Trim (line);
			std::string v;
			if (t.empty ()) continue;
			if (Is (t, "END")) ended = true;
			else if (Item (t, "PLANET", v)) e.planet = v;
			else if (Item (t, "NAME", v)) e.name = v;
			else if (Is (t, "BEGIN_BASEFILE")) {
				if (e.kind == Kind::Remove) return r.Fail (err, rawTail, "REMOVE takes no BEGIN_BASEFILE");
				if (!ReadBody (r, "END_BASEFILE", e.baseText)) return r.Fail (err, rawTail, "no END_BASEFILE");
				haveBody = true;
			} else if (Is (t, "BEGIN_VKLIGHTS")) {
				if (e.kind == Kind::Remove) return r.Fail (err, rawTail, "REMOVE takes no BEGIN_VKLIGHTS");
				if (!ReadBody (r, "END_VKLIGHTS", e.vkLights)) return r.Fail (err, rawTail, "no END_VKLIGHTS");
			} else return r.Fail (err, rawTail, "unexpected \"" + t + "\" in an entry");
		}
		if (!ended) return r.Fail (err, rawTail, "no END for the entry");
		if (e.planet.empty () || e.name.empty ()) return r.Fail (err, rawTail, "an entry needs PLANET and NAME");
		if (e.kind != Kind::Remove && !haveBody) return r.Fail (err, rawTail, "NEW and EDIT need a BEGIN_BASEFILE");
		out.push_back (std::move (e));
	}
}

void WriteSection (std::ostream &os, const std::vector<Entry> &entries, const std::string &rawTail)
{
	if (entries.empty () && rawTail.empty ()) return;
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
	os << rawTail;
	if (!rawTail.empty () && rawTail.back () != '\n') os << '\n';
	os << "END_BASES\n";
}

bool ReadFromScenario (std::istream &is, std::vector<Entry> &out, std::string *err, std::string *rawTail)
{
	std::string line;
	int lineNo = 0;
	while (GetLine (is, line, lineNo))
		if (Is (Trim (line), "BEGIN_BASES")) return ParseSection (is, out, err, rawTail);
	return true;
}

} // namespace basedoc
