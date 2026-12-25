// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Keys and their combinations, as text and as Orbiter's codes. No Orbiter in here.

#ifndef __CONTROLS_KEYS_H
#define __CONTROLS_KEYS_H

#include <cstdint>
#include <string>

namespace controls {

/// Modifiers, as Orbiter's Keymap has them (KMOD_*). Both sides set: either will do.
enum Mod : uint16_t {
	LSHIFT = 0x0100, RSHIFT = 0x0200, SHIFT = LSHIFT | RSHIFT,
	LCTRL  = 0x0400, RCTRL  = 0x0800, CTRL  = LCTRL | RCTRL,
	LALT   = 0x1000, RALT   = 0x2000, ALT   = LALT | RALT
};

/// One key with its modifiers; the same 16 bits as in Orbiter's Keymap
struct Combo {
	uint8_t key = 0;    // OAPI_KEY_*; 0: none
	uint16_t mod = 0;
	explicit operator bool () const { return key != 0; }
	bool operator== (const Combo &c) const { return key == c.key && mod == c.mod; }
	bool operator!= (const Combo &c) const { return !(*this == c); }
	uint16_t Code () const { return key | mod; }
	static Combo Of (uint16_t code) { return Combo{(uint8_t)(code & 0xFF), (uint16_t)(code & 0xFF00)}; }

	/// "Ctrl+Num +", "Alt+-", "LShift"; empty if there is none
	std::string Text () const;
	/// false if it is no key (c is none then)
	static bool Parse (const std::string &text, Combo &c);
	/// the way keymap.cfg writes it: "ADD CTRL"
	static bool ParseOld (const std::string &text, Combo &c);
};

/// A key's name ("Num +", "G", "PgUp"); empty for a code that is no key
std::string KeyName (uint8_t key);

/// The modifier a key is itself (LSHIFT for left Shift ...), or 0
uint16_t ModOfKey (uint8_t key);

/// What is held down: 256 key states as Orbiter passes them (0x80: down)
uint16_t ModsDown (const char *kstate);

/// Could one press mean both? (left Ctrl+A and Ctrl+A: yes)
bool Clash (const Combo &a, const Combo &b);

} // namespace controls

#endif // !__CONTROLS_KEYS_H
