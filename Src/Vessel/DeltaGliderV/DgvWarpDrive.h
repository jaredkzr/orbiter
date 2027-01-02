// The warp drive in the payload bay, as the ship works it: its ring unfolds about the ship, its flywheels are charged,
// its field comes up, and it carries the ship (DgvWarpTrip.cpp; the motion is the core's); what each of them needs, and
// what becomes of the drive when that is lost. No Orbiter in here (Tests/DGV.WarpDrive.cpp). The ring itself: DgvWarpRing.
#pragma once

class DgvWarpDrive {
public:
	enum class State { Stowed, Deploying, Deployed, Charging, Ready, FieldUp, Collapsing, Fault, Folding, Stopped, Warp };
	enum class Trouble { None, Damage, Air, Doors, Power };
	// the pilot's orders (the controls wd_unfold, wd_hold, wd_charge, wd_field, wd_go): the drive takes back what it cannot do
	struct Orders { bool unfold = false, hold = false, charge = false, field = false, go = false; };
	struct Ship {                                       // around it, this step
		bool aboard = false, power = false;             // the bay's power
		bool space = false, docked = false, damaged = false, thrust = false, reactors = false;
		double doors = 0, radiator = 0;                 // 0 shut .. 1 open
		double air = 0;                                 // [Pa] dynamic pressure
		double energy = 0, feed = 0;                    // its flywheels: 0..1, and [W] going in
		bool moving = false;                            // the field carries it
	};

	static constexpr double TRAVEL = 134;               // [s] the ring all the way
	static constexpr double RISE = 20, FALL = 12, DROP = 4;   // [s] the field up, down, and down in trouble
	static constexpr double UNDER_WAY = 330;            // [s] full flywheels last, carrying the ship
	static constexpr double FULL = 0.999;               // charged, as good as
	static constexpr double AIR_MOST = 20, AIR_TEARS = 500;   // [Pa] it must fold; it is torn off

	void Step (double dt, const Ship &ship, Orders &orders);
	// why the ship cannot do it now; nullptr: it can
	enum class Order { Unfold, Fold, Charge, Field, Go };
	const char *Refusal (Order what, const Ship &ship) const;

	State Now () const { return state; }
	Trouble Why () const { return trouble; }
	static const char *Name (State s);
	static const char *Name (Trouble t);
	bool Out () const { return way > 0; }               // something stands outside the bay: no main, hover or retro engines, no docking, doors and radiator stay
	double Way () const { return way; }                 // 0 stowed .. 1 the ring closed
	double Field () const { return field; }             // 0 .. 1
	bool Feeds () const { return feeds; }               // its flywheels take power
	void Restore (double way, double field, Trouble t); // (from a scenario)

private:
	State state = State::Stowed;
	Trouble trouble = Trouble::None;
	double way = 0, field = 0;
	bool feeds = false;
};
