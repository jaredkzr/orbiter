// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// The behaviour of a vessel definition (stage 2, Doc/VesselDef.md):
// channels, animation state machines, actions bound to keys, recorded
// and played back, the scenario lines ANIM / SWITCH / STATE, and the
// bindings that follow channels every step: drag elements, the
// touchdown set in use, docks that capture only when allowed, lights.
//
// A GenericVessel (GenericVessel.cpp) owns one Behaviour and forwards
// its callbacks. Bindings the core reads through a pointer (the drag
// elements' double*) point at slots the GenericVessel owns; the Behaviour
// writes them each step, so nothing outside the vessel dangles.
// =======================================================================

#ifndef __GENERICBEHAVIOUR_H
#define __GENERICBEHAVIOUR_H

#include <deque>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "OrbiterAPI.h"
#include "VesselAPI.h"
#include "VesselDef.h"
#include "VesselDefExpr.h"

namespace generic_vessel {

// A level the core reads by pointer (an exhaust's, a particle stream's),
// driven by a channel expression: the slot is the GenericVessel's
struct LevelSlot {
	std::string expr;                // the channel expression
	std::string what;                // its path in the definition (for log lines)
	double *slot;
	int part = -1;                   // [m0] the definition's part (index) its thruster is on: 0 once lost (-1 none)
};

// The GenericVessel's id -> handle tables the behaviour reads
struct Tables {
	const std::map<std::string, UINT> *animIdx;
	const std::map<std::string, PROPELLANT_HANDLE> *tankH;
	const std::map<std::string, THRUSTER_HANDLE> *thrusterH;
	const std::map<std::string, DOCKHANDLE> *dockH;
	const std::map<std::string, BEACONLIGHTSPEC*> *beaconH;
	const std::map<std::string, LightEmitter*> *lightH;
	const std::map<std::string, THGROUP_HANDLE> *userGroupH;
	std::deque<double> *dragValue;   // one slot per aero.dragElements entry, in order
	const std::vector<LevelSlot> *levels; // exhausts and streams with a "level" expression
	vdef::Vec3 cg;                   // the design frame's CG (positions are about it)
	// [m0] parts lost (by the definition's part index; 1: broken off) and the
	// part each light is on (light id -> part index); nullptr: none
	const std::vector<char> *partLost = nullptr;
	const std::map<std::string, int> *lightPart = nullptr;
	const std::vector<int> *dragPart = nullptr; // (as aero.dragElements: the part each is on, -1 none)
};

class Behaviour {
public:
	Behaviour (VESSEL4 *v, const vdef::VesselDef &def, const Tables &t);

	void SetClassCaps ();            // after the elements exist: animation sounds
	void PostCreation ();            // after the scenario state: apply it all
	void PostStep (double simt, double simdt);
	int ConsumeBufferedKey (DWORD key, bool down, char *kstate);
	bool PlaybackEvent (const char *type, const char *event);
	void SaveState (FILEHANDLE scn);
	bool ParseLine (const char *line); // ANIM, SWITCH, STATE, an animation's legacy key: true if taken

	// channels by name (anim:gear, switch:nav, landed, ...): false if unknown
	bool Channel (const std::string &name, double &v) const;
	// set: anim:<id> (its target: it moves there at its speed), switch:<id>,
	// state:<id>, thruster:<id> and group:<name> (level 0..1), tank:<id>
	// (fill 0..1); false if unknown or read-only
	bool SetChannel (const std::string &name, double v);
	// run an action as if its key were pressed (enabledWhen applies): false
	// if there is no such action or it is not enabled now
	bool RunAction (const std::string &id);
	// [impl13] the actions armed and waiting, in words ("Deploy parachute: armed, opens below
	// 180 m/s and 5 km")
	std::vector<std::string> ArmedWords () const;

	// the key sheet: label, keys ("Ctrl+B  B")
	std::vector<std::pair<std::string, std::string>> KeyHelp () const;

	// [logic] runs an action's {"lua": fn} effect: the logic script's
	// function, the action's id, whether a recording plays it back
	std::function<void (const std::string &fn, const std::string &action, bool playback)> luaAction;

	// [stacks] the stack's channels (stack:<member>.<channel>, stage:step)
	// and the staging effects of actions (VesselStack.cpp)
	std::function<bool (const std::string &name, double &v)> stackChannel;
	std::function<bool (const std::string &name, double v)> stackSetChannel;
	std::function<void (const vdef::ActionEffect &e, bool playback)> stackEffect;

	// [panels] expressions watched by the panels (GenericPanel.cpp): compiled
	// once (a bad one is logged: -1), evaluated against the channels
	int Watch (const std::string &text, const std::string &what);
	double WatchValue (int watch) const;

private:
	// a channel compiled to what it reads
	struct Ref {
		enum Kind { NONE, ANIM, SWITCH, STATE, THRUSTER, GROUP, TANK, DOCK, LANDED, CONTACT, DYNP, ALT, MACH, AIRSPEED,
			GROUNDSPEED, AOA,
			VSPEED, PITCH, BANK, HEADING, LOAD, LOADZ, APOAPSIS, PERIAPSIS, MET, DV, PART, // ([m0] from VSPEED)
			STACK /* [stacks] */, NAV, RCSMODE /* [panels] */ } kind = NONE;
		int i = -1;                  // animation, switch or state index; a standard group's THGROUP_TYPE
		void *h = nullptr;           // thruster, tank, dock, group handle
	};
	Ref Resolve (const std::string &name) const;
	mutable std::vector<std::string> stackNames; // [stacks] (the STACK channels' names, by Ref::i)
	double Value (const Ref &r) const;

	struct Bound {                   // an expression with its channels resolved
		vdef::Expr e;
		std::vector<Ref> refs;
		bool Empty () const { return e.Empty(); }
	};
	bool Compile (const std::string &text, Bound &b, const std::string &what);
	double Eval (const Bound &b) const;
	std::deque<Bound> watches; // [panels] (Watch)

	struct Anim {
		const vdef::Animation *def = nullptr;
		UINT idx = 0;
		bool operated = false;       // the core runs it (duration, actions, ANIM lines)
		double state = 0, target = 0;
		double speed = 0;            // [1/s]; 0: instantaneous
		bool playing = false;        // a looping animation that runs
		double shown = -1;           // the state last given to SetAnimation
	};
	void SetTarget (Anim &a, double target);
	int Dir (const Anim &a) const;   // +1 opening, -1 closing, 0 at rest
	const char *Status (const Anim &a) const;
	void Show (Anim &a, bool force = false);
	Anim *FindAnim (const std::string &id);

	struct Act {
		const vdef::Action *def = nullptr;
		std::vector<vdef::Key> keys;
		Bound enabled;
		// [impl13] "arm": {"speed": v, "alt": h}: its key or a step only arms it; it runs by itself
		// once the airspeed is below v [m/s] and the height over the ground below h [m] (a parachute)
		double armSpeed = 0, armAlt = 0;
		bool armed = false;
		bool Arms () const { return armSpeed > 0 || armAlt > 0; }
	};
	// resolve the effects to values, apply them, record them
	void Run (const Act &a);
	// [impl13] a key's, a step's or a panel's: run, or arm an action that waits for safe conditions
	void Trigger (Act &a);
	bool Safe (const Act &a) const;
	static std::string ArmedWords (const Act &a);
	void Apply (const vdef::ActionEffect &e, double v);
	double Resolve (const vdef::ActionEffect &e);
	THGROUP_HANDLE Group (const std::string &name) const;

	void UpdateBindings (bool force);
	void SelectTouchdownSet (bool force);

	void ChuteNavmodesOff ();         // [impl16] (the chute opens: the attitude autopilots off)
	void ChuteStep ();                // [impl18] (out: the warp's limit; let go on touchdown or splashdown)
	static bool IsChuteDrag (const std::string &id);
	bool chuteCut = false;            // [impl18] the canopy let go: its drag 0
	VESSEL4 *v;
	const vdef::VesselDef &def;
	Tables t;
	std::vector<Anim> anims;
	std::vector<double> switches;    // values, as def.switches
	std::vector<vdef::StateDecl> states; // values in .value
	std::vector<Act> actions;
	std::map<std::string, double> refusedShown; // [creator] action id -> when "not available now" was last shown [s, steady clock]

	// bindings
	std::vector<Bound> drag;         // as def.aero.dragElements
	std::vector<std::pair<Bound, double*>> levels; // exhaust and stream levels
	std::vector<int> levelPart;      // [m0] as levels: the part each is on (-1 none)
	struct GearSet { Bound when; bool fallback; std::vector<TOUCHDOWNVTX> vtx; };
	std::vector<GearSet> gearSets;
	int gearSet = -1;                // the set in use
	struct DockGate { DOCKHANDLE h; Bound req; int open = -1; };
	std::vector<DockGate> docks;
	struct LightBind { BEACONLIGHTSPEC *beacon = nullptr; LightEmitter *le = nullptr; Bound on, intensity; int part = -1; }; // ([m0] part: off once lost)
	std::vector<LightBind> lights;
	bool warnedLua = false;
	// [m0] mission elapsed time: since lift-off (or creation in flight); MET <s> in the scenario
	double metStart = 0;             // [s] the simulation time it started
	bool metOn = false;              // (started)
	double metLoaded = -1;           // [s] a scenario's MET, applied at the first step
	double simNow = 0;
	// [m0b] the felt acceleration (load, loadz): from the velocity's change over a step
	VECTOR3 Felt () const;
	void StepFelt (double simdt);
	VECTOR3 feltVel{0, 0, 0}, feltDv{0, 0, 0};
	double feltT = -1;
	double feltWarp = 0;             // [flightlog] the time acceleration of the last step (a step that changes it is not measured)
	bool feltOk = false;
	bool Lost (int part) const { return part >= 0 && t.partLost && part < (int)t.partLost->size() && (*t.partLost)[part]; }
	const std::string *runningAction = nullptr; // [logic] (the action Apply works for)
	bool playingBack = false;
};

} // namespace generic_vessel

#endif // !__GENERICBEHAVIOUR_H
