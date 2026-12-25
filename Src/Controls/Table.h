// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The one table of functions: what the game and its ships can do, the keys of
// both layouts, the keys the player has set, and which ship has what.
//
// - Functions: Config/Controls/Functions.cfg (a copy is built in, for a broken file)
// - Ships: Config/Vessels/<class>.controls
// - The player's keys: Controls.cfg, only what differs from the layout
//
// Pure C++ (no Orbiter), so that it is tested offline; see README.md.

#ifndef __CONTROLS_TABLE_H
#define __CONTROLS_TABLE_H

#include "Keys.h"
#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace controls {

enum Layout { KERBAL, ORBITER, NLAYOUT };
extern const char *const LAYOUT_NAME[NLAYOUT];    // "Kerbal", "Orbiter"

enum class Kind { Press, Hold, With };            // With: held together with a key that goes elsewhere (the MFDs)

/// Where a key counts
enum Place : unsigned { PANELS = 1, SEAT = 2, OUTSIDE = 4, CABIN = 8, MAP = 16, BUILDER = 32,
	COCKPIT = PANELS | SEAT, SEATED = COCKPIT | OUTSIDE | MAP, FLIGHT = SEATED | CABIN };

/// The RCS mode, for a layout which has the same keys for turning and moving
enum class Rcs { Any, Turn, Move };

typedef std::array<Combo, 2> Keys;                // the key and the second key; empty ones are none

struct Function {
	std::string id, label, group;
	Kind kind = Kind::Press;
	unsigned places = FLIGHT;
	Rcs rcs = Rcs::Any;
	bool ofShip = false;                          // only for a ship that has it
	Keys keys[NLAYOUT];                           // as delivered
	std::string oldName;                          // in keymap.cfg
	Combo oldKey;                                 // its key there, as delivered then
};

/// How a ship is told
struct Drive {
	enum How { Key, Held, Event, Action, Channel } how = Key;
	Combo key;                                    // Key: pressed once; Held: down as long as the function is
	std::string name;                             // Event: the recorder event; Action, Channel: its name
	std::vector<std::string> words;               // Event: what it says for each state, from 0 to 1 ("CLOSE", "OPEN")
	std::string label;                            // the ship's own word for it; empty: the table's
	std::string state;                            // what tells whether it is on: "anim 3", "channel dgv:gear"; empty: unknown
	/// Event: the word for the state after the present one (0..1), round again after the last
	const std::string &Next (double now) const;
};

struct Ship {
	std::string name;                             // the vessel class
	std::map<std::string, Drive> has;             // by function id
	std::set<std::string> lacks;                  // a function every ship has, but not this one (a suit has no wheel brakes)
	bool Has (const std::string &id) const { return has.count (id) != 0; }
};

struct Finding { int line = 0; std::string text; };
typedef std::vector<Finding> Findings;

struct Clashing { std::string a, b, ship; Combo key; };  // ship empty: in every ship

class Table {
public:
	/// The table as delivered. False if not one function could be read (the table is then as it was).
	bool Parse (const std::string &text, Findings &f);
	/// The copy built into the program
	static const char *BuiltIn ();
	/// Read a file; the built-in table if it is missing or broken
	void Load (const std::string &path, Findings &f);
	/// Read a ship's file; null if there is none
	const Ship *LoadShip (const std::string &name, const std::string &path, Findings &f);

	/// A ship's file. What cannot be read is left out and named in f. Replaces an earlier ship of that name.
	const Ship &ParseShip (const std::string &name, const std::string &text, Findings &f);
	const Ship *FindShip (const std::string &name) const;
	const std::map<std::string, Ship> &Ships () const { return ships; }

	const std::vector<Function> &Functions () const { return functions; }
	const Function *Find (const std::string &id) const;
	const Function *FindOld (const std::string &oldName) const;

	// ---- the player's keys
	Layout Current () const { return layout; }
	void Use (Layout l) { layout = l; }
	Keys KeysOf (const std::string &id) const { return KeysOf (id, layout); }
	Keys KeysOf (const std::string &id, Layout l) const;
	bool HasKey (const std::string &id) const { const Keys k = KeysOf (id); return k[0] || k[1]; }
	bool Changed (const std::string &id) const { return own[layout].count (id) != 0; }
	/// Give a function its key (slot 0) or second key (1); an empty one takes it away
	bool Set (const std::string &id, int slot, Combo key);
	/// Two functions change their keys: a gets the key, and b what a had there
	bool Swap (const std::string &a, int slot, const std::string &b, Combo key);
	void Reset (const std::string &id) { own[layout].erase (id); }
	void ResetAll () { own[layout].clear (); }

	/// Who has this key already where the function would meet it (in some ship)
	std::vector<Clashing> Taken (const std::string &id, Combo key) const;
	/// Everything that clashes now
	std::vector<Clashing> Clashes () const;
	/// Keys which a special place (map, out of the seat) takes from another function: allowed
	std::vector<Clashing> Shadowed () const;

	/// The player's file: write, and read what can be read of it
	std::string Write () const;
	void Read (const std::string &text, Findings &f);
	/// Take over a keymap.cfg: keys changed there go to the Orbiter layout, which is chosen if there are any.
	/// Returns their number.
	int ReadOld (const std::string &text, Findings &f);

	// ---- what is pressed
	struct Context {
		unsigned place = SEAT;                    // one of the places
		bool moving = false;                      // the RCS mode is "move" (counts where the layout uses it)
		const Ship *ship = nullptr;               // null: a ship nobody has described
	};
	/// The function of a key that went down (never one of kind Hold or With); null if it has none
	const Function *Pressed (uint8_t key, const char *kstate, const Context &c) const;
	/// Is a function's key held?
	bool Held (const Function &f, const char *kstate, const Context &c) const;
	/// All functions of kind Hold whose keys are held
	std::vector<const Function*> HeldNow (const char *kstate, const Context &c) const;
	/// Is this key the game's in this place, for any function? (a ship nobody has described gets the others)
	bool Uses (uint8_t key, const char *kstate, const Context &c) const;
	/// The modifiers held are those of the key; free: those which do not count
	static bool Matches (const Combo &k, uint16_t down, uint16_t free);
	/// Do turning and moving share keys, so that the RCS mode decides?
	bool UsesRcsMode () const;

private:
	bool Active (const Function &f, const Context &c) const;
	uint16_t OwnMods (unsigned place) const;      // modifiers which are the key of a function there (Shift, the throttle)
	bool Meet (const Function &a, const Function &b, std::string &ship) const;
	static bool Special (const Function &f) { return f.places == CABIN || f.places == MAP; }
	std::vector<Clashing> Compare (bool shadowed) const;

	std::vector<Function> functions;
	std::map<std::string, size_t> index;
	std::map<std::string, Ship> ships;
	Layout layout = KERBAL;
	std::map<std::string, Keys> own[NLAYOUT];     // the player's
	std::vector<std::string> kept;                // lines of the player's file about functions which are not here now
};

} // namespace controls

#endif // !__CONTROLS_TABLE_H
