// An airlock's two doors: the inner to the cabin, the outer to what lies beyond (outside, or a module docked to it). Each
// has a switch: on, its valve evens out the pressure across it, and the door opens once the two sides are equal; off, it
// shuts. No Orbiter: the ship moves the gas (Cabin) and its models by what this says.
#pragma once
#include <string>

namespace osys {

class Airlock {
public:
	enum Door { INNER, OUTER };
	static constexpr double EVEN = 1000;       // [Pa] a door opens against no more than this
	static constexpr double SAFE = 5000;       // [Pa] both may be open if beyond and cabin differ by no more
	static constexpr double TIME = 3;          // [s] to open or shut

	struct Air { double cabin = 0, lock = 0, beyond = 0; };   // [Pa]

	void Step (double dt, const bool on[2], const Air &p);
	double Pos (Door d) const { return pos[d]; }
	bool Open (Door d) const { return pos[d] > 0; }           // air passes
	void Put (Door d, bool open) { pos[d] = target[d] = open ? 1 : 0; }
	// why a door's switch may not go on now (empty: it may): never both ways open from the cabin to a lower pressure
	static std::string Refusal (Door d, const bool on[2], const double pos[2], const Air &p);
	std::string Refusal (Door d, const bool on[2], const Air &p) const { return Refusal (d, on, pos, p); }

private:
	double pos[2] = {0, 0}, target[2] = {0, 0};
};

} // namespace osys
