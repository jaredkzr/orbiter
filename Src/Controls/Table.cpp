// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Table.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace controls {

const char *const LAYOUT_NAME[NLAYOUT] = {"Kerbal", "Orbiter"};

namespace {

	std::string Trim (const std::string &t)
	{
		const char *ws = " \t\r\n";
		const size_t a = t.find_first_not_of (ws), b = t.find_last_not_of (ws);
		return a == std::string::npos ? std::string () : t.substr (a, b - a + 1);
	}

	bool Same (const std::string &a, const std::string &b)
	{
		return a.size () == b.size () && std::equal (a.begin (), a.end (), b.begin (), [](char x, char y) {
			return std::tolower ((unsigned char)x) == std::tolower ((unsigned char)y); });
	}

	std::vector<std::string> Fields (const std::string &line)
	{
		std::vector<std::string> v;
		size_t at = 0;
		for (;;) {
			const size_t bar = line.find ('|', at);
			v.push_back (Trim (line.substr (at, bar == std::string::npos ? bar : bar - at)));
			if (bar == std::string::npos) return v;
			at = bar + 1;
		}
	}

	std::vector<std::string> Words (const std::string &t)
	{
		std::istringstream is (t);
		std::vector<std::string> v;
		for (std::string w; is >> w;) v.push_back (w);
		return v;
	}

	/// words, "several in quotes" being one
	std::vector<std::string> Quoted (const std::string &t)
	{
		std::vector<std::string> v;
		for (size_t i = 0; i < t.size ();) {
			if (std::isspace ((unsigned char)t[i])) { i++; continue; }
			const bool q = t[i] == '"';
			const size_t a = i + q, e = q ? t.find ('"', a) : t.find_first_of (" \t", a);
			v.push_back (t.substr (a, e == std::string::npos ? e : e - a));
			i = e == std::string::npos ? t.size () : e + 1;
		}
		return v;
	}

	/// "Ctrl+U  Ctrl+1": two spaces between the keys (one is part of a name: "Num +")
	bool ReadKeys (const std::string &text, Keys &keys, std::string &bad)
	{
		keys = Keys ();
		size_t n = 0, at = 0;
		if (Same (text, "none")) return true;
		while (at < text.size ()) {
			size_t e = text.find ("  ", at);
			const std::string k = Trim (text.substr (at, e == std::string::npos ? e : e - at));
			at = e == std::string::npos ? text.size () : e + 2;
			if (k.empty ()) continue;
			if (n == keys.size ()) { bad = "more than two keys"; return false; }
			if (!Combo::Parse (k, keys[n++])) { bad = "no such key: " + k; return false; }
		}
		if (!n) { bad = "no key; write none"; return false; }
		return true;
	}

	bool ValidId (const std::string &id)
	{
		return !id.empty () && std::all_of (id.begin (), id.end (), [](unsigned char c) { return std::islower (c) || std::isdigit (c) || c == '_'; });
	}

	bool Comment (const std::string &line) { return line.empty () || line[0] == ';'; }
}

// ---- the table as delivered ------------------------------------------------

bool Table::Parse (const std::string &text, Findings &f)
{
	static const struct { const char *name; unsigned bits; } PLACES[] = {
		{"flight", FLIGHT}, {"seated", SEATED}, {"cockpit", COCKPIT}, {"panels", PANELS}, {"seat", SEAT}, {"outside", OUTSIDE},
		{"cabin", CABIN}, {"map", MAP}, {"builder", BUILDER}
	};
	std::vector<Function> got;
	std::map<std::string, size_t> at;
	std::istringstream is (text);
	std::string line, group;
	for (int n = 1; std::getline (is, line); n++) {
		line = Trim (line);
		if (Comment (line)) continue;
		if (line[0] == '[' && line.back () == ']') { group = Trim (line.substr (1, line.size () - 2)); continue; }
		auto wrong = [&](const std::string &why) { f.push_back ({n, why}); };
		const std::vector<std::string> v = Fields (line);
		if (v.size () < 6 || v.size () > 7) { wrong ("six or seven fields expected"); continue; }
		Function x;
		x.id = v[0], x.label = v[1], x.group = group;
		if (!ValidId (x.id)) { wrong ("a function's name has small letters, digits and _: " + v[0]); continue; }
		if (at.count (x.id)) { wrong (x.id + " is there twice"); continue; }
		if (x.label.empty () || group.empty ()) { wrong (x.id + " has no label or group"); continue; }
		if (Same (v[2], "press")) x.kind = Kind::Press;
		else if (Same (v[2], "hold")) x.kind = Kind::Hold;
		else if (Same (v[2], "with")) x.kind = Kind::With;
		else { wrong (x.id + ": press, hold or with expected"); continue; }
		x.places = 0;
		bool ok = true;
		for (const std::string &w : Words (v[3])) {
			bool known = true;
			if (Same (w, "ship")) x.ofShip = true;
			else if (Same (w, "turn")) x.rcs = Rcs::Turn;
			else if (Same (w, "move")) x.rcs = Rcs::Move;
			else {
				known = false;
				for (const auto &p : PLACES) if (Same (w, p.name)) x.places |= p.bits, known = true;
			}
			if (!known) { wrong (x.id + ": no such place: " + w); ok = false; }
		}
		if (!ok) continue;
		if (!x.places) x.places = FLIGHT;
		std::string bad;
		for (int l = 0; l < NLAYOUT; l++)      // (a key that is none: the function stays, without it)
			if (!ReadKeys (v[4 + l], x.keys[l], bad)) wrong (x.id + ": " + bad), x.keys[l] = Keys ();
		if (v.size () == 7) {
			const size_t eq = v[6].find (" = ");
			x.oldName = Trim (v[6].substr (0, eq));
			x.oldKey = x.keys[ORBITER][0];
			if (eq != std::string::npos && !Combo::Parse (Trim (v[6].substr (eq + 3)), x.oldKey)) wrong (x.id + ": no such key: " + v[6]);
		}
		at[x.id] = got.size ();
		got.push_back (x);
	}
	if (got.empty ()) { f.push_back ({0, "no functions in it"}); return false; }
	functions = std::move (got), index = std::move (at);
	return true;
}

void Table::Load (const std::string &path, Findings &f)
{
	std::ifstream ifs (path, std::ios::binary);
	std::stringstream ss;
	if (ifs) ss << ifs.rdbuf ();
	else f.push_back ({0, path + " cannot be read; the built-in table is used"});
	if (ifs && Parse (ss.str (), f)) {
		// a function that got lost in a broken file: from the built-in table, without its keys if they are taken
		Table whole;
		Findings none;
		whole.Parse (BuiltIn (), none);
		for (const Function &x : whole.functions) if (!index.count (x.id)) {
			index[x.id] = functions.size ();
			functions.push_back (x);
			f.push_back ({0, x.id + " is missing; the built-in one is used"});
		}
		return;
	}
	Findings none;
	Parse (BuiltIn (), none);
}

const Ship *Table::LoadShip (const std::string &name, const std::string &path, Findings &f)
{
	std::ifstream ifs (path, std::ios::binary);
	if (!ifs) return nullptr;
	std::stringstream ss;
	ss << ifs.rdbuf ();
	return &ParseShip (name, ss.str (), f);
}

const std::string &Drive::Next (double now) const
{
	static const std::string none;
	if (words.empty ()) return none;
	const int n = (int)words.size (), at = n > 1 ? (int)(std::clamp (now, 0.0, 1.0) * (n - 1) + 0.5) : 0;
	return words[(at + 1) % n];
}

const Function *Table::Find (const std::string &id) const
{
	const auto it = index.find (id);
	return it == index.end () ? nullptr : &functions[it->second];
}

const Function *Table::FindOld (const std::string &oldName) const
{
	for (const Function &x : functions) if (!x.oldName.empty () && Same (x.oldName, oldName)) return &x;
	return nullptr;
}

// ---- ships -----------------------------------------------------------------

const Ship &Table::ParseShip (const std::string &name, const std::string &text, Findings &f)
{
	Ship s;
	s.name = name;
	std::istringstream is (text);
	std::string line;
	for (int n = 1; std::getline (is, line); n++) {
		line = Trim (line);
		if (Comment (line)) continue;
		auto wrong = [&](const std::string &why) { f.push_back ({n, why}); };
		const bool own = line[0] == '+';      // + name | label | Kerbal | Orbiter | how ...: a function no table has
		std::vector<std::string> v = Fields (own ? line.substr (1) : line);
		const size_t how = own ? 4 : 1;
		if (v.size () <= how) { wrong ("too few fields"); continue; }
		const std::string id = v[0];
		if (s.has.count (id)) { wrong (id + " is there twice"); continue; }
		Function add;
		if (own) {
			if (!ValidId (id)) { wrong ("a function's name has small letters, digits and _: " + id); continue; }
			add.id = id, add.label = v[1], add.group = "Ship", add.ofShip = true;
			std::string bad;
			bool ok = !add.label.empty ();
			for (int l = 0; l < NLAYOUT && ok; l++) ok = ReadKeys (v[2 + l], add.keys[l], bad);
			if (!ok) { wrong (id + ": " + (bad.empty () ? "no label" : bad)); continue; }
		} else if (!index.count (id)) { wrong ("no such function: " + id); continue; }

		const std::string &t = v[how];
		if (!own && Same (t, "none")) { s.lacks.insert (id); continue; }
		Drive d;
		const size_t sp = t.find (' ');
		const std::string word = t.substr (0, sp), rest = sp == std::string::npos ? std::string () : Trim (t.substr (sp));
		bool ok = !rest.empty ();
		if (Same (word, "key") || Same (word, "held")) {
			d.how = Same (word, "key") ? Drive::Key : Drive::Held;
			ok = ok && Combo::Parse (rest, d.key);
		} else if (Same (word, "event")) {
			d.how = Drive::Event, d.words = Quoted (rest);
			ok = d.words.size () >= 2;
			if (ok) d.name = d.words[0], d.words.erase (d.words.begin ());
		} else if (Same (word, "action")) d.how = Drive::Action, d.name = rest;
		else if (Same (word, "channel")) d.how = Drive::Channel, d.name = rest;
		else ok = false;
		if (!ok) { wrong (id + ": key, held, event, action or channel expected: " + t); continue; }
		for (size_t i = how + 1; i < v.size (); i++) {
			const size_t b = v[i].find (' ');
			const std::string what = v[i].substr (0, b), arg = b == std::string::npos ? std::string () : Trim (v[i].substr (b));
			if (Same (what, "label") && !arg.empty ()) d.label = arg;
			else if (Same (what, "state") && !arg.empty ()) d.state = arg;
			else wrong (id + ": label or state expected: " + v[i]);
		}
		if (d.words.size () > 1 && d.state.empty ()) { wrong (id + ": an event with several words needs a state"); continue; }
		if (own && !index.count (id)) { index[id] = functions.size (); functions.push_back (add); }
		s.has[id] = d;
	}
	return ships[name] = s;
}

const Ship *Table::FindShip (const std::string &name) const
{
	for (const auto &s : ships) if (Same (s.first, name)) return &s.second;
	return nullptr;
}

// ---- the player's keys -----------------------------------------------------

Keys Table::KeysOf (const std::string &id, Layout l) const
{
	const auto it = own[l].find (id);
	if (it != own[l].end ()) return it->second;
	const Function *x = Find (id);
	return x ? x->keys[l] : Keys ();
}

bool Table::Set (const std::string &id, int slot, Combo key)
{
	const Function *x = Find (id);
	if (!x || slot < 0 || slot > 1) return false;
	Keys k = KeysOf (id);
	k[slot] = key;
	if (key && k[1 - slot] == key) k[1 - slot] = Combo ();
	if (k == x->keys[layout]) own[layout].erase (id);
	else own[layout][id] = k;
	return true;
}

bool Table::Swap (const std::string &a, int slot, const std::string &b, Combo key)
{
	if (a == b || !Find (a) || !Find (b) || slot < 0 || slot > 1) return false;
	const Combo had = KeysOf (a)[slot];
	const Keys other = KeysOf (b);
	bool gave = false;
	for (int i = 0; i < 2; i++) if (Clash (other[i], key)) {
		Set (b, i, gave ? Combo () : had);
		gave = true;
	}
	return Set (a, slot, key) && gave;
}

bool Table::UsesRcsMode () const { return (bool)KeysOf ("rcs_mode")[0]; }

uint16_t Table::OwnMods (unsigned place) const
{
	uint16_t m = 0;
	for (const Function &x : functions) if (x.kind != Kind::With && (x.places & place))
		for (const Combo &k : KeysOf (x.id)) m |= ModOfKey (k.key);
	return m;
}

bool Table::Meet (const Function &a, const Function &b, std::string &ship) const
{
	ship.clear ();
	if (!(a.places & b.places)) return false;
	if (a.rcs != b.rcs && a.rcs != Rcs::Any && b.rcs != Rcs::Any && UsesRcsMode ()) return false;
	if (!a.ofShip && !b.ofShip) return true;
	auto can = [](const Ship &s, const Function &f) { return f.ofShip ? s.Has (f.id) : !s.lacks.count (f.id); };
	for (const auto &s : ships) if (can (s.second, a) && can (s.second, b)) { ship = s.first; return true; }
	return false;
}

std::vector<Clashing> Table::Compare (bool shadowed) const
{
	std::vector<Clashing> r;
	std::vector<Keys> k;
	for (const Function &x : functions) k.push_back (KeysOf (x.id));
	for (size_t i = 0; i < functions.size (); i++) for (size_t j = i + 1; j < functions.size (); j++) {
		const Function &a = functions[i], &b = functions[j];
		const bool special = Special (a) != Special (b);
		if (special != shadowed) continue;
		Combo hit;
		for (const Combo &p : k[i]) for (const Combo &q : k[j]) {
			if (Clash (p, q)) hit = p;
			else if (!shadowed && p && q) {      // (Shift+F2 where Shift is the throttle)
				if (ModOfKey (p.key) & q.mod) hit = q;
				if (ModOfKey (q.key) & p.mod) hit = p;
			}
		}
		std::string ship;
		if (hit && Meet (a, b, ship)) r.push_back ({a.id, b.id, ship, hit});
	}
	return r;
}

std::vector<Clashing> Table::Clashes () const { return Compare (false); }
std::vector<Clashing> Table::Shadowed () const { return Compare (true); }

std::vector<Clashing> Table::Taken (const std::string &id, Combo key) const
{
	std::vector<Clashing> r;
	const Function *a = Find (id);
	if (!a || !key) return r;
	for (const Function &b : functions) {
		if (b.id == id || Special (*a) != Special (b)) continue;
		for (const Combo &q : KeysOf (b.id)) {
			std::string ship;
			if (q && (Clash (key, q) || (ModOfKey (key.key) & q.mod) || (ModOfKey (q.key) & key.mod)) && Meet (*a, b, ship)) {
				r.push_back ({id, b.id, ship, q});
				break;
			}
		}
	}
	return r;
}

// ---- the player's file -----------------------------------------------------

std::string Table::Write () const
{
	std::string t = "; Orbiter's keys: what differs from the layouts (Config/Controls/Functions.cfg)\nLayout = " + std::string (LAYOUT_NAME[layout]) + "\n";
	for (int l = 0; l < NLAYOUT; l++) {
		std::string part;
		for (const auto &x : own[l]) {
			part += x.first + " = ";
			for (int i = 0; i < 2; i++) part += std::string (i ? " | " : "") + (x.second[i] ? x.second[i].Text () : "none");
			part += "\n";
		}
		const std::string tag = std::string (LAYOUT_NAME[l]) + ":";
		for (const std::string &x : kept) if (!x.compare (0, tag.size (), tag)) part += x.substr (tag.size ()) + "\n";
		if (!part.empty ()) t += "[" + std::string (LAYOUT_NAME[l]) + "]\n" + part;
	}
	return t;
}

void Table::Read (const std::string &text, Findings &f)
{
	for (auto &x : own) x.clear ();
	kept.clear ();
	layout = KERBAL;
	std::istringstream is (text);
	std::string line;
	int in = -1;
	for (int n = 1; std::getline (is, line); n++) {
		line = Trim (line);
		if (Comment (line)) continue;
		if (line[0] == '[' && line.back () == ']') {
			in = -1;
			for (int l = 0; l < NLAYOUT; l++) if (Same (Trim (line.substr (1, line.size () - 2)), LAYOUT_NAME[l])) in = l;
			if (in < 0) f.push_back ({n, "no such layout: " + line});
			continue;
		}
		const size_t eq = line.find (" = ");
		if (eq == std::string::npos) { f.push_back ({n, "not understood: " + line}); continue; }
		const std::string id = Trim (line.substr (0, eq)), v = Trim (line.substr (eq + 3));
		if (Same (id, "Layout")) {
			bool ok = false;
			for (int l = 0; l < NLAYOUT; l++) if (Same (v, LAYOUT_NAME[l])) layout = (Layout)l, ok = true;
			if (!ok) f.push_back ({n, "no such layout: " + v});
			continue;
		}
		if (in < 0) { f.push_back ({n, "before a layout's name: " + line}); continue; }
		if (!Find (id)) {     // (an add-on's own function whose ship is not here now: kept as it is)
			f.push_back ({n, "no such function: " + id});
			if (ValidId (id)) kept.push_back (std::string (LAYOUT_NAME[in]) + ":" + line);
			continue;
		}
		const std::vector<std::string> w = Fields (v);
		Keys k;
		bool ok = w.size () <= 2;
		for (size_t i = 0; i < w.size () && ok; i++) ok = Same (w[i], "none") || Combo::Parse (w[i], k[i]);
		if (!ok) { f.push_back ({n, id + ": no such key: " + v + "; it keeps the layout's"}); continue; }
		if (k != Find (id)->keys[in]) own[in][id] = k;
	}
}

int Table::ReadOld (const std::string &text, Findings &f)
{
	std::istringstream is (text);
	std::string line;
	std::vector<std::string> changed;
	for (int n = 1; std::getline (is, line); n++) {
		line = Trim (line);
		if (Comment (line)) continue;
		const size_t eq = line.find ('=');
		if (eq == std::string::npos) { f.push_back ({n, "not understood: " + line.substr (0, 60)}); continue; }
		const Function *x = FindOld (Trim (line.substr (0, eq)));
		if (!x) { f.push_back ({n, "no such function: " + Trim (line.substr (0, eq)).substr (0, 60)}); continue; }
		const std::string v = Trim (line.substr (eq + 1));
		Combo k;
		if (!Combo::ParseOld (v, k) && !v.empty ()) { f.push_back ({n, x->oldName + ": no such key: " + v.substr (0, 60)}); continue; }
		if (k == x->oldKey) continue;
		Keys now = x->keys[ORBITER];
		now[0] = k;
		if (now[1] == k) now[1] = Combo ();
		own[ORBITER][x->id] = now;
		changed.push_back (x->id);
	}
	if (changed.empty ()) return 0;
	layout = ORBITER;
	for (const std::string &id : changed)     // the player's key wins over one that came with the layout since
		for (const Clashing &c : Taken (id, KeysOf (id)[0])) {
			if (std::find (changed.begin (), changed.end (), c.b) != changed.end ()) continue;
			const Keys k = KeysOf (c.b);
			for (int i = 0; i < 2; i++) if (k[i] == c.key) Set (c.b, i, Combo ());
			f.push_back ({0, c.b + " has lost " + c.key.Text () + " to " + id});
		}
	return (int)changed.size ();
}

// ---- what is pressed -------------------------------------------------------

bool Table::Active (const Function &x, const Context &c) const
{
	if (!(x.places & c.place)) return false;
	if (x.ofShip ? !(c.ship && c.ship->Has (x.id)) : c.ship && c.ship->lacks.count (x.id)) return false;
	if (x.rcs != Rcs::Any && UsesRcsMode () && (x.rcs == Rcs::Move) != c.moving) return false;
	return true;
}

bool Table::Matches (const Combo &k, uint16_t down, uint16_t free)
{
	if (!k) return false;
	if (ModOfKey (k.key)) return true;          // (the throttle on Shift: whatever else is held)
	for (uint16_t kind : {(uint16_t)CTRL, (uint16_t)ALT, (uint16_t)SHIFT}) {
		const uint16_t want = k.mod & kind, is = down & kind;
		if (want ? !(is & want) : (is & ~free) != 0) return false;
	}
	return true;
}

const Function *Table::Pressed (uint8_t key, const char *kstate, const Context &c) const
{
	const uint16_t down = ModsDown (kstate), free = OwnMods (c.place);
	const Function *hit = nullptr;
	for (const Function &x : functions) {
		if (!Active (x, c)) continue;
		for (const Combo &k : KeysOf (x.id)) if (k.key == key && Matches (k, down, free)) {
			if (Special (x)) return x.kind == Kind::Press ? &x : nullptr;   // (it wins, also when it is held)
			if (!hit && x.kind == Kind::Press) hit = &x;
		}
	}
	return hit;
}

bool Table::Held (const Function &x, const char *kstate, const Context &c) const
{
	if (!Active (x, c)) return false;
	const uint16_t down = ModsDown (kstate), free = OwnMods (c.place);
	for (const Combo &k : KeysOf (x.id)) {
		if (!k || !(kstate[k.key] & 0x80) || !Matches (k, down, free)) continue;
		if (Special (x)) return true;
		bool taken = false;
		for (const Function &y : functions) if (Special (y) && Active (y, c))
			for (const Combo &q : KeysOf (y.id)) if (q.key == k.key && Matches (q, down, free)) taken = true;
		if (!taken) return true;
	}
	return false;
}

std::vector<const Function*> Table::HeldNow (const char *kstate, const Context &c) const
{
	std::vector<const Function*> v;
	for (const Function &x : functions) if (x.kind == Kind::Hold && Held (x, kstate, c)) v.push_back (&x);
	return v;
}

bool Table::Uses (uint8_t key, const char *kstate, const Context &c) const
{
	const uint16_t down = ModsDown (kstate), free = OwnMods (c.place);
	for (const Function &x : functions) if (Active (x, c))
		for (const Combo &k : KeysOf (x.id)) if (k.key == key && Matches (k, down, free)) return true;
	return false;
}

} // namespace controls
