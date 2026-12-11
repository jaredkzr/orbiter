// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Vessel definitions, stage 2 (behaviour as data): channel expressions,
// key names, mesh group labels. Pure: no Orbiter dependency (used by the
// validator, the tool and the unit tests as well as the runtime).
//
// A *channel* is one named value of a vessel: anim:<id>, switch:<id>,
// state:<id>, thruster:<id>, group:<name>, tank:<id>, dock:<id>, and the
// flight values landed, contact, dynp, alt, mach, airspeed.
//
// An *expression* combines channels: numbers, true/false, channel names,
// arithmetic (+ - * /, unary minus; [m0]), the functions min(a, b, ...),
// max(a, b, ...), abs(x), clamp(x, lo, hi) [m0], comparisons (< <= > >=
// == !=), ! (not), && (and), || (or), parentheses. Its value is a number;
// a comparison or a logical operator gives 0 or 1, and a number is true
// when it is not 0. A bare channel name gives the channel's value (e.g. a
// drag element bound to "anim:gear"). Division by 0 gives 0. A '-' right
// after a channel with an id ("tank:s2-1") is part of the id: write
// "tank:s2 - 1".
// =======================================================================

#ifndef __VESSELDEFEXPR_H
#define __VESSELDEFEXPR_H

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace vdef {

struct VesselDef;

class Expr {
public:
	// Parse: false (and a reason) on a syntax error. An empty text is an
	// empty expression (Empty()).
	bool Parse (const std::string &text, std::string &err);
	bool Empty () const { return root < 0; }
	const std::string &Text () const { return text; }

	// The channel names the expression reads, each once; Eval asks for
	// their values by index into this list
	const std::vector<std::string> &Channels () const { return channels; }
	double Eval (const std::function<double(int)> &value) const;
	bool True (const std::function<double(int)> &value) const { return Eval(value) != 0.0; }

private:
	enum Op { NUM, CH, NOT, NEG, AND, OR, LT, LE, GT, GE, EQ, NE,
		ADD, SUB, MUL, DIV, ABS, MIN, MAX, CLAMP }; // ([m0] arithmetic)
	struct Node { Op op; double v; int a, b; std::vector<int> args; }; // (args: MIN, MAX, CLAMP)
	double EvalNode (int n, const std::function<double(int)> &value) const;
	std::vector<Node> nodes;
	std::vector<std::string> channels;
	std::string text;
	int root = -1;
	friend struct ExprParser;
};

// The flight values a channel name may be (landed, contact, dynp, ...;
// [m0] vspeed, pitch, bank, heading, load, loadz, apoapsis, periapsis, met, dv)
extern const char *const FLIGHT_CHANNELS[];

// Is `name` a channel of this definition? (false: `why` says why not)
bool CheckChannel (const VesselDef &def, const std::string &name, std::string &why);

// Parse and check an expression against a definition (empty is fine)
bool CheckExpr (const VesselDef &def, const std::string &text, std::string &why);

// ---------------------------------------------------------------------
// The state values a definition declares (states: [{id, type, initial,
// saved}]): readable as state:<id>, saved as STATE <id> <v>

struct StateDecl {
	std::string id;
	std::string type = "number"; // number | int | bool
	double value = 0;            // its default
	bool saved = true;
};
std::vector<StateDecl> States (const VesselDef &def);

// ---------------------------------------------------------------------
// Key names: "G", "Ctrl+B", "Shift+Num 0", "Alt+F1", "Num .", "Space".
// Orbiter's keymap names (NUMPAD0, DECIMAL, LBRACKET ...) are accepted
// too, case-insensitive. The code is a DirectInput scan code (OAPI_KEY_*).

struct Key {
	int code = 0;
	bool ctrl = false, alt = false, shift = false;
	bool operator== (const Key &k) const { return code == k.code && ctrl == k.ctrl && alt == k.alt && shift == k.shift; }
};
bool ParseKey (const std::string &text, Key &key, std::string &err);
std::string KeyLabel (const Key &key); // "Ctrl+B", "Num 0" (the key sheet's style)
// The Orbiter function a key has in the default keymap (nullptr: none)
const char *OrbiterKeyFunction (const Key &key);

// ---------------------------------------------------------------------
// Mesh group labels: the LABEL lines of a .msh file, label -> group index
// (the first group of a label wins). Empty if the file cannot be read.

std::map<std::string, int> ReadMeshGroupLabels (const std::string &mshPath);

} // namespace vdef

#endif // !__VESSELDEFEXPR_H
