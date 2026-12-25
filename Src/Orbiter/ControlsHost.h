// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The game's side of the controls (Src/Controls): which table counts, what the
// focus ship has, where the player is, and what a function does.
//
// Two tables: the player's keys, and the Orbiter layout as delivered for keys
// a script or an add-on simulates (oapiSimulateBufferedKey ...), whose keys
// keep their meaning whatever the player has chosen.
//
// ORBITER_KEYS=Orbiter|Kerbal (tests): that layout as delivered, nothing read
// from or written to the player's file.

#ifndef __CONTROLSHOST_H
#define __CONTROLSHOST_H

#include "../Controls/Flight.h"
#include <map>
#include <string>
#include <vector>

class Config;
class Vessel;

class ControlsHost {
public:
	explicit ControlsHost (const Config *cfg);

	controls::Table player, script;

	/// The player's keys to Controls.cfg
	bool Save () const;

	struct ShipKeys {
		const controls::Ship *player = nullptr, *script = nullptr;  // null: a ship nobody has described
		bool own = false;                             // has a file of its own: all that it can do is in it
	};
	/// What a ship has (read once for a class)
	const ShipKeys &Of (Vessel *v);

	/// Where a key counts now (controls::Place) for the focus ship's crew
	unsigned Place (Vessel *v);

	/// The player's key of a function as text, "" if it has none; all: both of them
	std::string Key (const std::string &id, bool all = false) const;
	/// The layout in use has a key to hold the attitude (not one to stop the rotation)
	bool HasHold () const { return !player.HasKey ("stop_rotation"); }
	/// The key that makes the mouse wheel zoom instead of move is held: Ctrl, or Alt where Ctrl is the throttle
	bool ZoomHeld (const char *kstate) const;
	/// A text with the player's keys in it: "Lower the gear ({gear})" (a function's name; its label if it has no key)
	std::string KeysInText (const std::string &text) const;
	/// The ship's own word for a function, else the table's
	std::string Label (const std::string &id, Vessel *v = nullptr);
	/// Is a function of the ship on (1), off (0), between, or unknown (< 0)?
	double State (const std::string &id, Vessel *v);
	/// Tell the ship: false if it has no such function or did not take it
	bool Tell (const std::string &id, Vessel *v);

	// ---- a key being chosen in the settings: it goes there and nowhere else
	enum Ear { NOTHING, KEY, CANCEL };
	void Listen (bool on) { listening = on, heard = NOTHING, modifier = 0; }
	bool Listening () const { return listening; }
	Ear Heard (controls::Combo &c) const { c = said; return heard; }
	void Hear (unsigned key, bool down, const char *kstate);

	bool fine = false;                                // fine control
	double loadHeld = 0;                              // [s] how long quick load is held; < 0: done, until let go
	bool overlay = false;                             // this ship's keys are asked for (held)
	std::vector<std::string> held;                    // functions held in this frame

private:
	std::string ShipText (Vessel *v) const;
	const Config *cfg;
	bool listening = false;
	Ear heard = NOTHING;
	controls::Combo said;
	unsigned modifier = 0;                            // the modifier pressed last, and nothing with it so far
	bool fixed = false;                               // ORBITER_KEYS
	std::map<std::string, ShipKeys> ships;
};

#endif // !__CONTROLSHOST_H
