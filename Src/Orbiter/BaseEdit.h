// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [basebuilder] Live base edits (docs/superpowers/specs/2026-12-08-base-
// builder-design.md, section 3): bases made, renamed and deleted, objects
// added, moved and removed while the session runs.
//
// An edit changes the base's text (BaseText.h). Calls check it at once
// against the base's pending text (the live text and the edits queued
// before) and queue it; once a frame (Apply, after the state update) each
// base's pending text becomes a new Base swapped into its planet's slot
// (Planet::ReplaceBase), and what depends on the base follows: ships on its
// pads (moved to the matching pad of the new base), their nav receivers,
// cached pointers (proxy base, landing target, camera, map selections),
// vessel collisions; then the hooks of the other parts (levelling, hulls,
// saves). The old Base is kept a few frames before it is freed (the
// graphics client drops its visual meanwhile).
//
// A base's handle changes with every edit: bases are named. Ships on its
// pads keep their pad only if the new base has a pad at the same place
// (within PAD_MATCH) and reach; otherwise the edit is refused.
// =======================================================================

#ifndef __BASEEDIT_H
#define __BASEEDIT_H

#include "BaseText.h"
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

class Planet;
class Base;

namespace baseedit {

const double PAD_MATCH = 1.0; // [m]

struct Result {
	bool ok = false;
	std::string err; // (why not)
	int index = -1;  // (an added object's place in the list)
};

class Editor {
public:
	/// altitude >= 0: a floating base that high over the mean radius [m]
	/// (one aerostat, its deck); a body without a surface takes only those
	Result CreateBase (Planet *pl, const std::string &name, double lng, double lat, double altitude = -1.0);
	Result DeleteBase (Planet *pl, const std::string &name);
	Result RenameBase (Planet *pl, const std::string &name, const std::string &newName);
	/// add an object (index: its place)
	Result AddObject (Planet *pl, const std::string &base, const basetext::Object &o);
	Result MoveObject (Planet *pl, const std::string &base, int index, double x, double z, double rotDeg);
	Result RemoveObject (Planet *pl, const std::string &base, int index);
	/// [basebuilder] M9: a walkway between the aerostats at objects i and j
	/// (basetext::MakeWalkway; index: its first object)
	Result AddWalkway (Planet *pl, const std::string &base, int i, int j);
	/// [basebuilder] M5: a base's whole object list (one edit: the builder's
	/// commits and undo); a ship's pad must stay (as the others)
	Result SetObjects (Planet *pl, const std::string &base, const std::vector<basetext::Object> &objs);
	/// [basebuilder] M5: a stock base back to its Config/ file (Planet::StockBaseFile):
	/// a base made by the file constructor (stock, its own VK lights file, the wide
	/// clearing circles); its save entry dropped (WorldBases::Record)
	Result ResetBase (Planet *pl, const std::string &name);
	/// a base's objects as they will be (the pending text); false: no such base
	bool Objects (Planet *pl, const std::string &base, std::vector<basetext::Object> &out);

	/// edits waiting for the next Apply
	int Pending () const { return (int)order.size (); }

	/// once a frame, outside the state update: the queued edits made
	void Apply ();
	/// the session ends: nothing queued, the old bases freed (until then an old
	/// base's handle stays readable: its contents go 3 frames after the edit)
	void Clear ();

	/// (the other parts' work for a base that changed: old and nw either may
	/// be null - a base made or deleted; called after the swap)
	typedef std::function<void (Planet *pl, const Base *old, Base *nw)> Hook;
	void OnApplied (Hook h) { hooks.push_back (h); }

private:
	struct State {
		Planet *pl = nullptr;
		std::string liveName;     // the base's name now ("" a new base)
		std::string name;         // its name when applied
		bool deleted = false;
		bool stock = false;       // (a stock base's: kept as an edit of it)
		std::string text, vk;     // its text when applied
		bool reset = false;       // (back to its stock file: made from it, not from text)
		std::string file;         // (that file, as the Base file constructor takes it)
		double flng = 0.0, flat = 0.0; // (its place as the planet's list gives it; 0: the file's)
	};
	typedef std::pair<Planet*, std::string> Key; // (planet, the name the calls use)
	bool Find (Planet *pl, const std::string &name, State &out, std::string *err) const; // (the base's pending state, or one made from the live base; nothing queued)
	void Store (const State &s); // (an edit that passed: queued)
	bool Lookup (Planet *pl, const std::string &name, State &out) const; // (as Find, nothing queued)
	bool Exists (Planet *pl, const std::string &name) const { State s; return Lookup (pl, name, s); }
	void Fixup (Planet *pl, const Base *old, Base *nw);
	void Ground (Planet *pl, const Base *old, const Base *nw);
	Result Commit (State &s, const basetext::Doc &d);
	bool PadsKept (const State &s, const basetext::Doc &d, std::string &err) const;
	void ApplyOne (State &s);

	std::map<Key, State> states;
	std::vector<Key> order;
	std::vector<std::pair<Base*, int>> graveyard; // (old bases: frames left until their contents go)
	std::vector<Base*> retired;                   // (old bases' shells: freed when the session ends)
	std::vector<Hook> hooks;
};

} // namespace baseedit

#endif // !__BASEEDIT_H
