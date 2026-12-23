// Things to use in reach: each a box in the frame of the body it is part of, with an action's name and the words for it.
// Look () says what a glance or the pointer's ray meets; what to do with it is the user's.
#pragma once
#include "Solids.h"
#include <string>

namespace person {

struct Thing {
	std::string id, words;     // "bed_l"; "Fold the bed away"
	int body = -1;             // of the Solids: the thing moves with it
	Vec lo, hi;                // in that body's frame
	double reach = 1.2;        // [m] from the eye
	bool on = true;
};

struct Seen { int thing = -1, body = -1; double dist = -1; Vec at; };

class Things {
public:
	std::vector<Thing> all;
	Seen Look (const Solids &around, const Vec &eye, const Vec &dir, double far = 3) const;   // the smallest box round the surface met
	Thing *Find (const std::string &id) { for (auto &t : all) if (t.id == id) return &t; return nullptr; }
};

} // namespace person
