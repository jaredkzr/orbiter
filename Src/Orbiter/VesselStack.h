// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [stacks] A definition ship's stack and sequence at run time (design 5,
// M5; Doc/VesselDef.md "Stacks and staging"):
// - the stack: the member vessels, made and docked at the joints when the
//   ship is made without them (a scenario, the scenario builder,
//   oapiCreateVessel), found again by their docks when loaded;
// - command forwarding: while docked, the stages the sequence has ignited
//   follow the ship's main, retro and hover levels and its attitude
//   commands (gimbals, RCS groups, control surfaces), and the ship's
//   autopilots see their control authority;
// - the sequence: the steps the Stage key (Space) runs, or that run by
//   themselves on a condition, and their effects (ignite, shutdown,
//   separate, jettison as debris whatever the Damage option, wait,
//   release, action); STAGE_STEP and the stack's lines in the scenario;
// - the channels stack:<member>.<channel> and stage:step.
//
// A GenericVessel (GenericVessel.cpp) owns one, through small marked
// hooks; the core asks it for the autopilots' authority (Vessel.cpp's
// MaxAngularMoment). Light on purpose: Vessel.cpp includes it.
// =======================================================================

#ifndef __VESSELSTACK_H
#define __VESSELSTACK_H

#include "OrbiterAPI.h"
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class VESSEL4;
namespace vdef { struct VesselDef; struct ActionEffect; }

class VesselStack {
public:
	// The GenericVessel's id -> handle tables
	struct Handles {
		const std::map<std::string, THRUSTER_HANDLE> *thrusters;
		const std::map<std::string, DOCKHANDLE> *docks;
		const std::map<std::string, ATTACHMENTHANDLE> *attachments;
		const std::map<std::string, THGROUP_HANDLE> *userGroups;
		const std::map<std::string, std::string> *thrusterParts = nullptr; // [impl18] thruster id -> its part (its "part" is cleared once placed)
		const std::map<std::string, PROPELLANT_HANDLE> *tanks = nullptr;   // [r19] tank id -> handle (a crossfed engine's own tanks)
	};

	// One for a definition with a stack or a sequence (nullptr: neither).
	// Made at the end of clbkSetClassCaps (its command thrusters with it).
	static VesselStack *Create (VESSEL4 *ship, const vdef::VesselDef &def, const Handles &h);
	~VesselStack ();

	void PostCreation ();            // the members made and docked, or found
	void PreStep (double simdt);     // [r19] a crossfeed's feed tank sized and filled for the coming step
	void PostStep (double simt, double simdt);
	void SaveState (FILEHANDLE scn); // STACK, STACK_LIT, STACK_SHIP, STAGE_STEP
	bool ParseLine (const char *line);
	bool ConsumeKey (DWORD key, bool down, char *kstate); // the Stage key (Space), unless an action has it
	void KeyHelp (std::vector<std::pair<std::string, std::string>> &rows) const;

	// an action's staging effect (GenericBehaviour.cpp); played back: nothing
	// (the recording replays the undocking itself, and the jettisons by
	// their own events)
	void Effect (const vdef::ActionEffect &e, bool playback);
	// a recording's event played back: JETTISON <part> <push> (the part
	// leaves again; the recorder writes one for each jettison)
	bool PlaybackEvent (const char *type, const char *event);

	// stack:<member>.<channel>, stage:step (false: unknown)
	bool Channel (const std::string &name, double &v) const;
	bool SetChannel (const std::string &name, double v);

	// [stages] the hangar's tests (Creator/StagesSession.cpp): run a step now (as
	// the Stage key would, false while one is under way), whether one is under
	// way, the step due, and holding the steps that run by themselves (while
	// held, no "auto" step runs: the hangar runs them one by one)
	bool RunStep (int i);
	bool Running () const;
	int Due () const;
	int Steps () const;
	void HoldAuto (bool hold);
	// [impl16] the launch stand: a step releases it ({"release": "stand"}), and it has run
	bool ReleasesStand () const;
	bool StandReleased () const;

	// [r19] crossfeed: a thruster whose tank is a docked member's ("<member>/<tank>") burns from a small
	// feed tank of its own (1 s of its full flow), topped up each step from the member's tank with what it
	// burnt, while the member is docked and has some; else from the ship's own tanks (its "feed" after
	// the member's tank). Whether it draws on the member now (also the channel crossfeed:<thruster>)
	bool CrossfeedActive (const std::string &thrusterId) const;

	// (the core) ignited stages are docked and follow the ship: the
	// autopilots' authority is the stack's (Vessel::MaxAngularMoment)
	bool Forwarding () const { return forwarding; }
	double AngularMoment (int axis) const { return axis >= 0 && axis < 6 ? mamCore[axis] : 0.0; }

private:
	VesselStack ();
	struct Impl;
	std::unique_ptr<Impl> d;
	bool forwarding = false;
	double mamCore[6] = {0, 0, 0, 0, 0, 0};
};

#endif // !__VESSELSTACK_H
