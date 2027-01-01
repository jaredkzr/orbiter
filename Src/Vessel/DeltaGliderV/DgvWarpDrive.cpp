// The warp drive's working (see DgvWarpDrive.h).
#include "DgvWarpDrive.h"
#include <algorithm>

const char *DgvWarpDrive::Name (State s)
{
	static const char *const N[] = {"stowed", "unfolding", "unfolded", "charging", "ready", "field up", "field collapsing", "fault", "folding", "stopped", "at warp"};
	return N[(int)s];
}

const char *DgvWarpDrive::Name (Trouble t)
{
	static const char *const N[] = {"", "the ship is damaged", "air about the ring", "the bay doors are not open", "no bay power"};
	return N[(int)t];
}

const char *DgvWarpDrive::Refusal (Order what, const Ship &s) const
{
	if (!s.aboard) return "not installed";
	if (!s.power) return "no bay power";
	if (s.moving && what != Order::Go && what != Order::Field) return "drop out first";
	if (what == Order::Unfold || what == Order::Fold) {
		if (s.doors < 1) return "open the bay doors first";
		if (what == Order::Fold) return nullptr;
		if (s.damaged) return Name (Trouble::Damage);
		if (!s.space) return "in space only";
		if (s.docked) return "undock first";
		if (s.radiator < 1) return "extend the radiator first";
		if (s.thrust) return "shut down the engines first";
		return trouble != Trouble::None ? Name (trouble) : nullptr;
	}
	if (way < 1) return "unfold the ring first";
	if (trouble != Trouble::None) return Name (trouble);
	if (what == Order::Go) return field < 1 ? "bring the field up first" : s.energy <= 0 ? "charge it first" : nullptr;
	if (what == Order::Field) return s.energy < FULL && field <= 0 ? "charge it first" : nullptr;
	if (s.energy >= 1) return "the flywheels are full";
	if (s.radiator < 1) return "extend the radiator first";
	return s.reactors ? nullptr : "the reactors are off";
}

void DgvWarpDrive::Step (double dt, const Ship &s, Orders &o)
{
	if (!s.aboard) { *this = {}; o = {}; return; }

	// trouble stays until the ring is stowed; no power only until it is back
	if (trouble == Trouble::Power && s.power && field <= 0) trouble = Trouble::None;
	if (!Out ()) trouble = Trouble::None;
	else if (s.damaged) trouble = Trouble::Damage;
	else if (trouble == Trouble::None || trouble == Trouble::Power) {
		if (s.air > AIR_MOST) trouble = Trouble::Air;
		else if (s.doors < 1) trouble = Trouble::Doors;
		else if (field > 0 && !s.power) trouble = Trouble::Power;
	}
	const bool ill = trouble != Trouble::None;

	// the ring: it folds only without its field, and unfolds no further in trouble
	if (o.unfold && !Out () && Refusal (Order::Unfold, s)) o.unfold = o.hold = false;
	if (o.unfold && Out () && way < 1 && ill) o.hold = true;
	const double to = o.unfold ? 1 : 0;
	if (way == to) o.hold = false;
	const bool moves = way != to && !o.hold && s.power && s.doors >= 1 && field <= 0;
	if (moves) way = o.unfold ? std::min (1.0, way + dt / TRAVEL) : std::max (0.0, way - dt / TRAVEL);

	// the field and the flywheels
	const bool open = way >= 1 && o.unfold;
	if (!open || ill) o.charge = o.field = false;
	if (o.field && Refusal (Order::Field, s)) o.field = false;
	if (o.charge && (s.radiator < 1 || s.energy >= 1)) o.charge = false;
	// under way: the flywheels hold the field. There, or let go by trouble, it comes down by itself (the ring can be folded);
	// the pilot who lets go keeps it up, and can go on
	if (o.go && !(s.moving && o.field && s.energy > 0)) o.go = o.field = false;
	if (o.field) field = std::min (1.0, field + dt / RISE);
	else field = std::max (0.0, field - dt / (ill ? DROP : FALL));
	feeds = o.charge && s.power && !s.moving;

	if (!Out () && !moves) trouble = Trouble::None;
	if (way <= 0) state = State::Stowed;
	else if (trouble != Trouble::None && !(moves && !o.unfold)) state = State::Fault;
	else if (moves) state = o.unfold ? State::Deploying : State::Folding;
	else if (o.go) state = State::Warp;
	else if (field > 0) state = o.field ? State::FieldUp : State::Collapsing;
	else if (way < 1 || !o.unfold) state = State::Stopped;
	else if (s.energy >= FULL) state = State::Ready;
	else state = feeds && s.feed > 0 ? State::Charging : State::Deployed;
}

void DgvWarpDrive::Restore (double w, double f, Trouble t)
{
	way = std::clamp (w, 0.0, 1.0), field = way < 1 ? 0 : std::clamp (f, 0.0, 1.0);
	trouble = way > 0 && t >= Trouble::None && t <= Trouble::Power ? t : Trouble::None;
}
