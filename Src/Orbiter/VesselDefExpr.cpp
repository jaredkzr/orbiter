// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// Vessel definitions: channel expressions, key names, mesh group labels
// (see VesselDefExpr.h).

#include "VesselDefExpr.h"
#include "VesselDefCockpit.h" // [panels] (nav:<mode>)
#include "VesselDefStack.h" // [stacks]
#include "VesselDef.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace vdef {

// =====================================================================
// Expressions: a recursive-descent parser into a node list
//   or   := and ('||' and)*
//   and  := cmp ('&&' cmp)*
//   cmp  := sum (('<'|'<='|'>'|'>='|'=='|'!=') sum)?
//   sum  := prod (('+'|'-') prod)*                       [m0]
//   prod := unary (('*'|'/') unary)*                      [m0]
//   unary:= '!' unary | '-' unary | atom
//   atom := number | true | false | fn '(' or (',' or)* ')' | name | '(' or ')'
//   fn   := min | max | abs | clamp                       [m0]

struct ExprParser {
	Expr &e;
	const std::string &s;
	size_t i = 0;
	std::string err;

	void Skip () { while (i < s.size() && std::isspace((unsigned char)s[i])) i++; }
	bool Eat (const char *tok) {
		Skip();
		size_t n = strlen(tok);
		if (s.compare(i, n, tok) != 0) return false;
		// ('<' must not be the start of '<=', '!' of '!=', '=' alone is not an operator)
		if ((n == 1 && (tok[0] == '<' || tok[0] == '>' || tok[0] == '!')) && i + 1 < s.size() && s[i+1] == '=') return false;
		i += n;
		return true;
	}
	int Add (Expr::Op op, double v = 0, int a = -1, int b = -1) {
		e.nodes.push_back({op, v, a, b, {}});
		return (int)e.nodes.size() - 1;
	}
	static bool NameChar (char c) { return std::isalnum((unsigned char)c) || c == '_' || c == ':' || c == '.' || c == '-'; }

	int Or () {
		int a = And(); if (a < 0) return -1;
		while (Eat("||")) { int b = And(); if (b < 0) return -1; a = Add(Expr::OR, 0, a, b); }
		return a;
	}
	int And () {
		int a = Cmp(); if (a < 0) return -1;
		while (Eat("&&")) { int b = Cmp(); if (b < 0) return -1; a = Add(Expr::AND, 0, a, b); }
		return a;
	}
	int Cmp () {
		int a = Sum(); if (a < 0) return -1;
		static const struct { const char *t; Expr::Op op; } ops[] = {
			{"<=", Expr::LE}, {">=", Expr::GE}, {"==", Expr::EQ}, {"!=", Expr::NE}, {"<", Expr::LT}, {">", Expr::GT}
		};
		for (const auto &o : ops)
			if (Eat(o.t)) { int b = Sum(); if (b < 0) return -1; return Add(o.op, 0, a, b); }
		return a;
	}
	int Sum () { // [m0]
		int a = Prod(); if (a < 0) return -1;
		for (;;) {
			Expr::Op op;
			if (Eat("+")) op = Expr::ADD;
			else if (Eat("-")) op = Expr::SUB;
			else return a;
			int b = Prod(); if (b < 0) return -1;
			a = Add(op, 0, a, b);
		}
	}
	int Prod () { // [m0]
		int a = Unary(); if (a < 0) return -1;
		for (;;) {
			Expr::Op op;
			if (Eat("*")) op = Expr::MUL;
			else if (Eat("/")) op = Expr::DIV;
			else return a;
			int b = Unary(); if (b < 0) return -1;
			a = Add(op, 0, a, b);
		}
	}
	int Unary () {
		if (Eat("!")) { int a = Unary(); if (a < 0) return -1; return Add(Expr::NOT, 0, a); }
		Skip();
		if (i < s.size() && s[i] == '-' && !(i + 1 < s.size() && (std::isdigit((unsigned char)s[i+1]) || s[i+1] == '.'))) {
			i++; int a = Unary(); if (a < 0) return -1; return Add(Expr::NEG, 0, a);
		}
		return Atom();
	}
	int Atom () {
		Skip();
		if (i >= s.size()) { err = "unexpected end"; return -1; }
		if (Eat("(")) {
			int a = Or(); if (a < 0) return -1;
			if (!Eat(")")) { err = "missing ')'"; return -1; }
			return a;
		}
		char c = s[i];
		if (std::isdigit((unsigned char)c) || c == '.' || c == '-') {
			const char *p0 = s.c_str() + i;
			char *p1;
			double v = std::strtod(p0, &p1);
			if (p1 == p0) { err = "bad number at '" + s.substr(i) + "'"; return -1; }
			i += p1 - p0;
			return Add(Expr::NUM, v);
		}
		if (std::isalpha((unsigned char)c) || c == '_') {
			size_t j = i;
			bool colon = false;
			// ([m0] a '-' belongs to a name only after its ':' - an id may have
			// one; "alt-100" is alt minus 100)
			while (j < s.size() && NameChar(s[j]) && (s[j] != '-' || colon)) { if (s[j] == ':') colon = true; j++; }
			std::string name = s.substr(i, j - i);
			i = j;
			if (name == "true") return Add(Expr::NUM, 1);
			if (name == "false") return Add(Expr::NUM, 0);
			// [m0] functions
			static const struct { const char *n; Expr::Op op; int nmin, nmax; } fns[] = {
				{"min", Expr::MIN, 1, 64}, {"max", Expr::MAX, 1, 64}, {"abs", Expr::ABS, 1, 1}, {"clamp", Expr::CLAMP, 3, 3}
			};
			for (const auto &f : fns) {
				if (name != f.n) continue;
				if (!Eat("(")) { err = std::string(f.n) + " needs '(' (it is a function)"; return -1; }
				std::vector<int> args;
				for (;;) {
					int a = Or(); if (a < 0) return -1;
					args.push_back(a);
					if (Eat(",")) continue;
					if (Eat(")")) break;
					err = std::string("missing ')' after ") + f.n + "'s arguments"; return -1;
				}
				if ((int)args.size() < f.nmin || (int)args.size() > f.nmax) {
					err = std::string(f.n) + (f.nmin == f.nmax ? " takes " + std::to_string(f.nmin) + " argument" + (f.nmin > 1 ? "s" : "")
						: " takes at least " + std::to_string(f.nmin) + " argument");
					return -1;
				}
				int n = Add(f.op, 0, args[0]);
				e.nodes[n].args = args;
				return n;
			}
			int idx = -1;
			for (size_t k = 0; k < e.channels.size(); k++) if (e.channels[k] == name) idx = (int)k;
			if (idx < 0) { idx = (int)e.channels.size(); e.channels.push_back(name); }
			return Add(Expr::CH, idx);
		}
		err = std::string("unexpected '") + c + "'";
		return -1;
	}
};

bool Expr::Parse (const std::string &t, std::string &err)
{
	*this = Expr();
	text = t;
	bool blank = true;
	for (char c : t) if (!std::isspace((unsigned char)c)) blank = false;
	if (blank) return true;
	ExprParser p{*this, text};
	int r = p.Or();
	if (r >= 0) {
		p.Skip();
		if (p.i < text.size()) { p.err = "unexpected '" + text.substr(p.i) + "'"; r = -1; }
	}
	if (r < 0) {
		err = "expression \"" + t + "\": " + p.err;
		std::string keep = text;
		*this = Expr();
		text = keep;
		return false;
	}
	root = r;
	return true;
}

double Expr::EvalNode (int n, const std::function<double(int)> &value) const
{
	const Node &x = nodes[n];
	switch (x.op) {
	case NUM: return x.v;
	case CH:  return value((int)x.v);
	case NOT: return EvalNode(x.a, value) == 0.0 ? 1.0 : 0.0;
	case NEG: return -EvalNode(x.a, value);
	case AND: return (EvalNode(x.a, value) != 0.0 && EvalNode(x.b, value) != 0.0) ? 1.0 : 0.0;
	case OR:  return (EvalNode(x.a, value) != 0.0 || EvalNode(x.b, value) != 0.0) ? 1.0 : 0.0;
	case LT:  return EvalNode(x.a, value) <  EvalNode(x.b, value) ? 1.0 : 0.0;
	case LE:  return EvalNode(x.a, value) <= EvalNode(x.b, value) ? 1.0 : 0.0;
	case GT:  return EvalNode(x.a, value) >  EvalNode(x.b, value) ? 1.0 : 0.0;
	case GE:  return EvalNode(x.a, value) >= EvalNode(x.b, value) ? 1.0 : 0.0;
	case EQ:  return EvalNode(x.a, value) == EvalNode(x.b, value) ? 1.0 : 0.0;
	case NE:  return EvalNode(x.a, value) != EvalNode(x.b, value) ? 1.0 : 0.0;
	// [m0] arithmetic
	case ADD: return EvalNode(x.a, value) + EvalNode(x.b, value);
	case SUB: return EvalNode(x.a, value) - EvalNode(x.b, value);
	case MUL: return EvalNode(x.a, value) * EvalNode(x.b, value);
	case DIV: { double d = EvalNode(x.b, value); return d != 0.0 ? EvalNode(x.a, value) / d : 0.0; }
	case ABS: return std::fabs(EvalNode(x.a, value));
	case MIN: case MAX: {
		double r = EvalNode(x.args[0], value);
		for (size_t k = 1; k < x.args.size(); k++) {
			double q = EvalNode(x.args[k], value);
			r = x.op == MIN ? std::min(r, q) : std::max(r, q);
		}
		return r;
	}
	case CLAMP: {
		double v = EvalNode(x.args[0], value), lo = EvalNode(x.args[1], value), hi = EvalNode(x.args[2], value);
		return v < lo ? lo : v > hi ? hi : v;
	}
	}
	return 0.0;
}

double Expr::Eval (const std::function<double(int)> &value) const
{
	return root < 0 ? 0.0 : EvalNode(root, value);
}

// =====================================================================
// Channels

const char *const FLIGHT_CHANNELS[] = {
	"landed",    // 1 while landed (at rest on the ground)
	"contact",   // 1 while any touchdown point touches the ground
	"dynp",      // dynamic pressure [Pa]
	"alt",       // altitude above the surface [m]
	"mach",      // Mach number
	"airspeed",  // speed relative to the air [m/s]
	"groundspeed", // speed over the ground [m/s]
	"aoa",       // angle of attack [deg] ([m0b]: was rad)
	// [m0] (design 5, 7.4)
	"vspeed",    // vertical speed over the ground [m/s] (up: > 0)
	"pitch",     // pitch over the local horizon [deg]
	"bank",      // bank [deg]
	"heading",   // heading [deg] 0..360
	"load",      // the felt acceleration along the vessel's +y (an aircraft's load factor; 1 at rest on Earth) [g]
	"loadz",     // the felt acceleration along the vessel's +z (a rocket's axial load) [g]
	"apoapsis",  // apoapsis altitude over the reference body's mean radius [m]; -1 on an open orbit
	"periapsis", // periapsis altitude [m]
	"met",       // mission elapsed time: since lift-off (or creation in flight) [s]; 0 before
	"dv",        // delta-v left in the main engines' tanks, vacuum [m/s]
	nullptr
};

std::vector<StateDecl> States (const VesselDef &def)
{
	std::vector<StateDecl> r;
	for (const auto &st : def.states) {
		StateDecl d;
		d.id = st.id; d.type = st.type; d.value = st.initial; d.saved = st.saved;
		r.push_back(d);
	}
	return r;
}

bool CheckChannel (const VesselDef &def, const std::string &name, std::string &why)
{
	if (int r = stack::CheckChannel(def, name, why); r >= 0) return r != 0; // [stacks] stack:<member>.<channel>, stage:step
	for (int i = 0; FLIGHT_CHANNELS[i]; i++) if (name == FLIGHT_CHANNELS[i]) return true;
	if (name == "rcsmode") return true; // [panels] the RCS mode: 0 off, 1 rotation, 2 translation (settable)
	size_t c = name.find(':');
	if (c == std::string::npos) {
		why = "unknown channel \"" + name + "\" (anim:, switch:, state:, thruster:, group:, tank:, dock:, part:<id>, nav:<mode>, or rcsmode, landed, contact, dynp, alt, mach, airspeed, groundspeed, aoa, vspeed, pitch, bank, heading, load, loadz, apoapsis, periapsis, met, dv)";
		return false;
	}
	std::string kind = name.substr(0, c), id = name.substr(c + 1);
	bool found = false;
	if (kind == "anim") found = def.FindAnimation(id) != nullptr;
	else if (kind == "switch") found = def.FindSwitch(id) != nullptr;
	else if (kind == "state") { for (const auto &s : States(def)) if (s.id == id) found = true; }
	else if (kind == "thruster") found = def.FindThruster(id) != nullptr;
	else if (kind == "tank") found = def.FindTank(id) != nullptr;
	else if (kind == "dock") { for (const auto &d : def.docks) if (d.id == id) found = true; }
	else if (kind == "part") found = def.FindPart(id) != nullptr; // [m0] 1 while attached
	else if (kind == "nav") { // [panels] a navigation mode, 1 while on (settable)
		if (!cockpit::NavMode(id)) { why = "unknown navigation mode \"" + id + "\" (killrot, hlevel, prograde, retrograde, normal, antinormal, holdalt)"; return false; }
		found = true;
	} else if (kind == "group") {
		if (id == "main" || id == "retro" || id == "hover") found = true;
		for (const char *g : RCS_GROUPS) if (id == g) found = true;
		for (const auto &u : def.groups.user) if (id == u.first) found = true;
	} else {
		why = "unknown channel kind \"" + kind + ":\" in \"" + name + "\"";
		return false;
	}
	if (!found) why = "channel \"" + name + "\": no " + kind + " \"" + id + "\"";
	return found;
}

bool CheckExpr (const VesselDef &def, const std::string &text, std::string &why)
{
	Expr e;
	if (!e.Parse(text, why)) return false;
	for (const auto &ch : e.Channels())
		if (!CheckChannel(def, ch, why)) { why = "expression \"" + text + "\": " + why; return false; }
	return true;
}

// =====================================================================
// Keys (DirectInput scan codes, as OAPI_KEY_*)

namespace {

struct KeyName { int code; const char *name; const char *label; };
const KeyName KEYS[] = {
	{0x01, "ESC", "Esc"}, {0x02, "1", "1"}, {0x03, "2", "2"}, {0x04, "3", "3"}, {0x05, "4", "4"},
	{0x06, "5", "5"}, {0x07, "6", "6"}, {0x08, "7", "7"}, {0x09, "8", "8"}, {0x0A, "9", "9"}, {0x0B, "0", "0"},
	{0x0C, "MINUS", "-"}, {0x0D, "EQUALS", "="}, {0x0E, "BACK", "Backspace"}, {0x0F, "TAB", "Tab"},
	{0x10, "Q", "Q"}, {0x11, "W", "W"}, {0x12, "E", "E"}, {0x13, "R", "R"}, {0x14, "T", "T"}, {0x15, "Y", "Y"},
	{0x16, "U", "U"}, {0x17, "I", "I"}, {0x18, "O", "O"}, {0x19, "P", "P"},
	{0x1A, "LBRACKET", "["}, {0x1B, "RBRACKET", "]"}, {0x1C, "RETURN", "Enter"},
	{0x1E, "A", "A"}, {0x1F, "S", "S"}, {0x20, "D", "D"}, {0x21, "F", "F"}, {0x22, "G", "G"}, {0x23, "H", "H"},
	{0x24, "J", "J"}, {0x25, "K", "K"}, {0x26, "L", "L"},
	{0x27, "SEMICOLON", ";"}, {0x28, "APOSTROPHE", "'"}, {0x29, "GRAVE", "`"}, {0x2B, "BACKSLASH", "\\"},
	{0x2C, "Z", "Z"}, {0x2D, "X", "X"}, {0x2E, "C", "C"}, {0x2F, "V", "V"}, {0x30, "B", "B"}, {0x31, "N", "N"},
	{0x32, "M", "M"}, {0x33, "COMMA", ","}, {0x34, "PERIOD", "."}, {0x35, "SLASH", "/"},
	{0x37, "MULTIPLY", "Num *"}, {0x39, "SPACE", "Space"}, {0x3A, "CAPITAL", "Caps Lock"},
	{0x3B, "F1", "F1"}, {0x3C, "F2", "F2"}, {0x3D, "F3", "F3"}, {0x3E, "F4", "F4"}, {0x3F, "F5", "F5"},
	{0x40, "F6", "F6"}, {0x41, "F7", "F7"}, {0x42, "F8", "F8"}, {0x43, "F9", "F9"}, {0x44, "F10", "F10"},
	{0x45, "NUMLOCK", "Num Lock"}, {0x46, "SCROLL", "Scroll Lock"},
	{0x47, "NUMPAD7", "Num 7"}, {0x48, "NUMPAD8", "Num 8"}, {0x49, "NUMPAD9", "Num 9"}, {0x4A, "SUBTRACT", "Num -"},
	{0x4B, "NUMPAD4", "Num 4"}, {0x4C, "NUMPAD5", "Num 5"}, {0x4D, "NUMPAD6", "Num 6"}, {0x4E, "ADD", "Num +"},
	{0x4F, "NUMPAD1", "Num 1"}, {0x50, "NUMPAD2", "Num 2"}, {0x51, "NUMPAD3", "Num 3"}, {0x52, "NUMPAD0", "Num 0"},
	{0x53, "DECIMAL", "Num ."}, {0x57, "F11", "F11"}, {0x58, "F12", "F12"},
	{0x9C, "NUMPADENTER", "Num Enter"}, {0xB5, "DIVIDE", "Num /"}, {0xB7, "SYSRQ", "Print"},
	{0xC7, "HOME", "Home"}, {0xC8, "UP", "Up"}, {0xC9, "PGUP", "PgUp"}, {0xCB, "LEFT", "Left"},
	{0xCD, "RIGHT", "Right"}, {0xCF, "END", "End"}, {0xD0, "DOWN", "Down"}, {0xD1, "PGDOWN", "PgDn"},
	{0xD2, "INSERT", "Ins"}, {0xD3, "DELETE", "Del"},
};

bool IEq (const std::string &a, const char *b)
{
	size_t n = strlen(b);
	if (a.size() != n) return false;
	for (size_t i = 0; i < n; i++) if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
	return true;
}

std::string Trim (const std::string &t)
{
	size_t a = t.find_first_not_of(" \t"), b = t.find_last_not_of(" \t");
	return a == std::string::npos ? std::string() : t.substr(a, b - a + 1);
}

} // namespace

bool ParseKey (const std::string &text, Key &key, std::string &err)
{
	key = Key();
	std::string rest = Trim(text);
	// modifiers: "Ctrl+", "Alt+", "Shift+" (any order); a lone "+" is the key itself ("Num +")
	for (;;) {
		size_t p = rest.find('+');
		if (p == std::string::npos || p == 0 || p + 1 >= rest.size()) break;
		std::string m = Trim(rest.substr(0, p));
		if (IEq(m, "ctrl") || IEq(m, "control")) key.ctrl = true;
		else if (IEq(m, "alt")) key.alt = true;
		else if (IEq(m, "shift")) key.shift = true;
		else break; // ("Num +": not a modifier)
		rest = Trim(rest.substr(p + 1));
	}
	// "Num 0", "Num0", "Numpad 0"
	std::string k = rest;
	for (const char *pre : {"numpad ", "numpad", "num ", "num"}) {
		size_t n = strlen(pre);
		if (k.size() > n && IEq(k.substr(0, n), pre)) {
			std::string t = Trim(k.substr(n));
			k = "Num " + t;
			break;
		}
	}
	for (const auto &kn : KEYS)
		if (IEq(k, kn.name) || IEq(k, kn.label) || IEq(rest, kn.name)) { key.code = kn.code; return true; }
	// a few other spellings
	static const struct { const char *alias; int code; } alias[] = {
		{"Escape", 0x01}, {"Backspace", 0x0E}, {"Enter", 0x1C}, {"Return", 0x1C}, {"PageUp", 0xC9}, {"PageDown", 0xD1},
		{"Insert", 0xD2}, {"Delete", 0xD3}, {"Num Del", 0x53}, {"Num Minus", 0x4A}, {"Num Plus", 0x4E}
	};
	for (const auto &a : alias) if (IEq(k, a.alias) || IEq(rest, a.alias)) { key.code = a.code; return true; }
	err = "unknown key \"" + text + "\" (e.g. G, Ctrl+B, Shift+Num 0, F1, Space)";
	return false;
}

std::string KeyLabel (const Key &key)
{
	std::string m;
	if (key.ctrl) m += "Ctrl+";
	if (key.alt) m += "Alt+";
	if (key.shift) m += "Shift+";
	for (const auto &kn : KEYS) if (kn.code == key.code) return m + kn.label;
	char buf[16];
	snprintf(buf, sizeof(buf), "key 0x%02X", key.code);
	return m + buf;
}

// Orbiter's default keymap (Src/Orbiter/Keymap.cpp, lkeyspec), as key
// labels: a vessel's key shadows these (the focus vessel gets a key first)
namespace {
const struct { const char *key, *fn; } ORBITER_KEYS[] = {
	{"Alt+Left", "CockpitCamRotateLeft"},
	{"Alt+Right", "CockpitCamRotateRight"},
	{"Alt+Up", "CockpitCamRotateUp"},
	{"Alt+Down", "CockpitCamRotateDown"},
	{"Ctrl+Alt+Down", "CockpitCamDontLean"},
	{"Ctrl+Alt+Up", "CockpitCamLeanForward"},
	{"Ctrl+Alt+Left", "CockpitCamLeanLeft"},
	{"Ctrl+Alt+Right", "CockpitCamLeanRight"},
	{"Home", "CockpitResetCam"},
	{"Left", "PanelShiftLeft / GroundCamTiltLeft"},
	{"Right", "PanelShiftRight / GroundCamTiltRight"},
	{"Up", "PanelShiftUp / GroundCamTiltUp"},
	{"Down", "PanelShiftDown / GroundCamTiltDown"},
	{"Ctrl+Left", "PanelSwitchLeft / TrackCamRotateLeft"},
	{"Ctrl+Right", "PanelSwitchRight / TrackCamRotateRight"},
	{"Ctrl+Up", "PanelSwitchUp / TrackCamRotateUp"},
	{"Ctrl+Down", "PanelSwitchDown / TrackCamRotateDown"},
	{"PgDn", "TrackCamAdvance"},
	{"PgUp", "TrackCamRetreat"},
	{"Ctrl+Num +", "IncMainThrust"},
	{"Ctrl+Num -", "DecMainThrust"},
	{"Num *", "KillMainRetroThrust"},
	{"Num +", "OverrideFullMainThrust"},
	{"Num -", "OverrideFullRetroThrust"},
	{"Num 0", "IncHoverThrust"},
	{"Num .", "DecHoverThrust"},
	{"Ctrl+Num /", "RCSEnable"},
	{"Num /", "RCSMode"},
	{"Num 2", "RCSPitchUp / RCSUp"},
	{"Num 8", "RCSPitchDown / RCSDown"},
	{"Num 1", "RCSYawLeft / RCSLeft"},
	{"Num 3", "RCSYawRight / RCSRight"},
	{"Num 4", "RCSBankLeft"},
	{"Num 6", "RCSBankRight / RCSForward"},
	{"Num 9", "RCSBack"},
	{"Ctrl+Num 2", "LPRCSPitchUp / LPRCSUp"},
	{"Ctrl+Num 8", "LPRCSPitchDown / LPRCSDown"},
	{"Ctrl+Num 1", "LPRCSYawLeft / LPRCSLeft"},
	{"Ctrl+Num 3", "LPRCSYawRight / LPRCSRight"},
	{"Ctrl+Num 4", "LPRCSBankLeft"},
	{"Ctrl+Num 6", "LPRCSBankRight / LPRCSForward"},
	{"Ctrl+Num 9", "LPRCSBack"},
	{"A", "NMHoldAltitude"},
	{"L", "NMHLevel"},
	{"[", "NMPrograde"},
	{"]", "NMRetrograde"},
	{";", "NMNormal"},
	{"'", "NMAntinormal"},
	{"Num 5", "NMKillrot"},
	{"Ctrl+D", "Undock"},
	{"Del", "IncElevatorTrim"},
	{"Ins", "DecElevatorTrim"},
	{",", "WheelbrakeLeft"},
	{".", "WheelbrakeRight"},
	{"Ctrl+H", "HUD"},
	{"H", "HUDMode"},
	{"Ctrl+R", "HUDReference"},
	{"Ctrl+Alt+R", "HUDTarget"},
	{"Alt+H", "HUDColour"},
	{"T", "IncSimSpeed"},
	{"R", "DecSimSpeed"},
	{"X", "IncFOV"},
	{"Z", "DecFOV"},
	{"Ctrl+X", "StepIncFOV"},
	{"Ctrl+Z", "StepDecFOV"},
	{"F4", "MainMenu"},
	{"Alt+F1", "DlgHelp"},
	{"Ctrl+F1", "DlgCamera"},
	{"Ctrl+F2", "DlgSimspeed"},
	{"Ctrl+F4", "DlgCustomCmd"},
	{"Ctrl+F9", "DlgVisualHelpers"},
	{"Ctrl+F5", "DlgRecorder"},
	{"Ctrl+I", "DlgInfo"},
	{"Ctrl+M", "DlgMap"},
	{"F1", "ToggleCamInternal"},
	{"F2", "ToggleTrackMode"},
	{"F8", "TogglePanelMode"},
	{"F9", "TogglePlanetarium"},
	{"Alt+F9", "ToggleSurfaceLabels"},
	{"Ctrl+C", "ToggleRecPlay"},
	{"Ctrl+P", "Pause"},
	{"Ctrl+S", "Quicksave"},
	{"Ctrl+Q", "Quit"},
	{"F3", "DlgSelectVessel"},
	{"Ctrl+F3", "SelectPrevVessel"},
	{"Ctrl+Print", "DlgCapture"},
	{"F6", "DlgOptions"},
	{"M", "MapView"},
	{"F5", "Replay"},
};
} // namespace

const char *OrbiterKeyFunction (const Key &key)
{
	static std::vector<std::pair<Key, const char*>> keys;
	if (keys.empty())
		for (const auto &k : ORBITER_KEYS) {
			Key x; std::string err;
			if (ParseKey(k.key, x, err)) keys.push_back({x, k.fn});
		}
	for (const auto &k : keys) if (k.first == key) return k.second;
	return nullptr;
}

// =====================================================================
// Mesh group labels

std::map<std::string, int> ReadMeshGroupLabels (const std::string &mshPath)
{
	std::map<std::string, int> r;
	std::ifstream f(mshPath);
	if (!f) return r;
	std::string line;
	int group = 0;          // the group being described
	std::string label;
	bool inGroups = false;
	while (std::getline(f, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (!inGroups) {
			if (line.compare(0, 6, "GROUPS") == 0) inGroups = true;
			continue;
		}
		if (line.compare(0, 9, "MATERIALS") == 0) break;
		if (line.compare(0, 5, "LABEL") == 0) { label = Trim(line.substr(5)); continue; }
		if (line.compare(0, 4, "GEOM") == 0) {
			int nv = 0, nt = 0;
			if (sscanf(line.c_str() + 4, "%d%d", &nv, &nt) != 2) break;
			if (!label.empty() && !r.count(label)) r[label] = group;
			label.clear();
			// skip the group's vertices and triangles
			for (int i = 0; i < nv + nt && std::getline(f, line); i++) {}
			group++;
		}
	}
	return r;
}

} // namespace vdef
