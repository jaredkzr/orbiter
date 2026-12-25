// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Keys.h"
#include <cctype>

namespace controls {

namespace {

	// name, name in keymap.cfg, OAPI_KEY_* (Orbitersdk/include/OrbiterAPI.h; Tests/Controls checks them against it)
	struct KeyDef { const char *name, *old; uint8_t code; };
	const KeyDef KEYS[] = {
		{"Esc", "ESC", 0x01}, {"1", "1", 0x02}, {"2", "2", 0x03}, {"3", "3", 0x04}, {"4", "4", 0x05}, {"5", "5", 0x06}, {"6", "6", 0x07},
		{"7", "7", 0x08}, {"8", "8", 0x09}, {"9", "9", 0x0A}, {"0", "0", 0x0B}, {"-", "MINUS", 0x0C}, {"=", "EQUALS", 0x0D},
		{"Backspace", "BACK", 0x0E}, {"Tab", "TAB", 0x0F}, {"Q", "Q", 0x10}, {"W", "W", 0x11}, {"E", "E", 0x12}, {"R", "R", 0x13},
		{"T", "T", 0x14}, {"Y", "Y", 0x15}, {"U", "U", 0x16}, {"I", "I", 0x17}, {"O", "O", 0x18}, {"P", "P", 0x19}, {"[", "LBRACKET", 0x1A},
		{"]", "RBRACKET", 0x1B}, {"Enter", "RETURN", 0x1C}, {"LCtrl", "LCONTROL", 0x1D}, {"A", "A", 0x1E}, {"S", "S", 0x1F}, {"D", "D", 0x20},
		{"F", "F", 0x21}, {"G", "G", 0x22}, {"H", "H", 0x23}, {"J", "J", 0x24}, {"K", "K", 0x25}, {"L", "L", 0x26}, {";", "SEMICOLON", 0x27},
		{"'", "APOSTROPHE", 0x28}, {"`", "GRAVE", 0x29}, {"LShift", "LSHIFT", 0x2A}, {"\\", "BACKSLASH", 0x2B}, {"Z", "Z", 0x2C}, {"X", "X", 0x2D},
		{"C", "C", 0x2E}, {"V", "V", 0x2F}, {"B", "B", 0x30}, {"N", "N", 0x31}, {"M", "M", 0x32}, {",", "COMMA", 0x33}, {".", "PERIOD", 0x34},
		{"/", "SLASH", 0x35}, {"RShift", "RSHIFT", 0x36}, {"Num *", "MULTIPLY", 0x37}, {"LAlt", "LALT", 0x38}, {"Space", "SPACE", 0x39},
		{"Caps", "CAPITAL", 0x3A}, {"F1", "F1", 0x3B}, {"F2", "F2", 0x3C}, {"F3", "F3", 0x3D}, {"F4", "F4", 0x3E}, {"F5", "F5", 0x3F},
		{"F6", "F6", 0x40}, {"F7", "F7", 0x41}, {"F8", "F8", 0x42}, {"F9", "F9", 0x43}, {"F10", "F10", 0x44}, {"Num Lock", "NUMLOCK", 0x45},
		{"Scroll", "SCROLL", 0x46}, {"Num 7", "NUMPAD7", 0x47}, {"Num 8", "NUMPAD8", 0x48}, {"Num 9", "NUMPAD9", 0x49}, {"Num -", "SUBTRACT", 0x4A},
		{"Num 4", "NUMPAD4", 0x4B}, {"Num 5", "NUMPAD5", 0x4C}, {"Num 6", "NUMPAD6", 0x4D}, {"Num +", "ADD", 0x4E}, {"Num 1", "NUMPAD1", 0x4F},
		{"Num 2", "NUMPAD2", 0x50}, {"Num 3", "NUMPAD3", 0x51}, {"Num 0", "NUMPAD0", 0x52}, {"Num .", "DECIMAL", 0x53}, {"<", "OEM_102", 0x56},
		{"F11", "F11", 0x57}, {"F12", "F12", 0x58}, {"Num Enter", "NUMPADENTER", 0x9C}, {"RCtrl", "RCONTROL", 0x9D}, {"Num /", "DIVIDE", 0xB5},
		{"Print", "SYSRQ", 0xB7}, {"RAlt", "RALT", 0xB8}, {"Pause", "PAUSE", 0xC5}, {"Home", "HOME", 0xC7}, {"Up", "UP", 0xC8},
		{"PgUp", "PGUP", 0xC9}, {"Left", "LEFT", 0xCB}, {"Right", "RIGHT", 0xCD}, {"End", "END", 0xCF}, {"Down", "DOWN", 0xD0},
		{"PgDn", "PGDOWN", 0xD1}, {"Ins", "INSERT", 0xD2}, {"Del", "DELETE", 0xD3}
	};
	struct ModDef { const char *name; uint16_t bits; };
	const ModDef MODS[] = {   // (in the order they are written)
		{"Ctrl", CTRL}, {"LCtrl", LCTRL}, {"RCtrl", RCTRL}, {"Alt", ALT}, {"LAlt", LALT}, {"RAlt", RALT},
		{"Shift", SHIFT}, {"LShift", LSHIFT}, {"RShift", RSHIFT}
	};
	const uint16_t KINDS[3] = {CTRL, ALT, SHIFT};

	bool Same (const std::string &a, const char *b)
	{
		size_t i = 0;
		for (; i < a.size () && b[i]; i++) if (std::tolower ((unsigned char)a[i]) != std::tolower ((unsigned char)b[i])) return false;
		return i == a.size () && !b[i];
	}
}

std::string KeyName (uint8_t key)
{
	for (const KeyDef &k : KEYS) if (k.code == key) return k.name;
	return std::string ();
}

uint16_t ModOfKey (uint8_t key)
{
	switch (key) {
	case 0x2A: return LSHIFT; case 0x36: return RSHIFT;
	case 0x1D: return LCTRL;  case 0x9D: return RCTRL;
	case 0x38: return LALT;   case 0xB8: return RALT;
	}
	return 0;
}

uint16_t ModsDown (const char *kstate)
{
	uint16_t m = 0;
	for (uint8_t k : {0x2A, 0x36, 0x1D, 0x9D, 0x38, 0xB8}) if (kstate[k] & 0x80) m |= ModOfKey (k);
	return m;
}

std::string Combo::Text () const
{
	const std::string k = KeyName (key);
	if (k.empty ()) return k;
	std::string t;
	for (const ModDef &m : MODS) for (uint16_t kind : KINDS) if ((mod & kind) == m.bits) t += std::string (m.name) + "+";
	return t + k;
}

bool Combo::Parse (const std::string &text, Combo &c)
{
	c = Combo ();
	uint16_t mod = 0;
	size_t at = 0;
	for (bool more = true; more;) {   // (a "+" is also part of a key's name: only what is known in front of one is a modifier)
		more = false;
		const size_t plus = text.find ('+', at);
		if (plus == std::string::npos || plus + 1 >= text.size ()) break;
		for (const ModDef &m : MODS) if (Same (text.substr (at, plus - at), m.name)) {
			for (uint16_t kind : KINDS) if ((m.bits & kind) && (mod & kind)) return false;   // (twice the same)
			mod |= m.bits, at = plus + 1, more = true;
			break;
		}
	}
	for (const KeyDef &k : KEYS) if (Same (text.substr (at), k.name)) { c.key = k.code, c.mod = mod; return true; }
	return false;
}

bool Combo::ParseOld (const std::string &text, Combo &c)
{
	c = Combo ();
	uint8_t key = 0;
	uint16_t mod = 0;
	for (size_t i = 0; i < text.size ();) {
		if (std::isspace ((unsigned char)text[i])) { i++; continue; }
		size_t e = i;
		while (e < text.size () && !std::isspace ((unsigned char)text[e])) e++;
		const std::string w = text.substr (i, e - i);
		i = e;
		if (!key) {
			for (const KeyDef &k : KEYS) if (Same (w, k.old)) key = k.code;
			if (!key) return false;
		} else for (const ModDef &m : MODS) if (Same (w, m.name)) mod |= m.bits;   // (a word it does not know: passed over, as Orbiter did)
	}
	c.key = key, c.mod = key ? mod : 0;
	return key != 0;
}

bool Clash (const Combo &a, const Combo &b)
{
	if (!a.key || a.key != b.key) return false;
	for (uint16_t kind : KINDS) {
		const uint16_t x = a.mod & kind, y = b.mod & kind;
		if (!x != !y) return false;            // one wants it held, the other not
		if (x && !(x & y)) return false;       // left against right
	}
	return true;
}

} // namespace controls
