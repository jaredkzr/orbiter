// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [flightlog] Creator mode: the flight log (design 5, M7, section 5.1).
// Every flight started from the hangar is recorded into the ship's folder,
// Vessels/<Class>/flights/<n>/:
//
//   flight.json      when, where it started, how it ended, the events with
//                    their times, the summary, the goals' results, the
//                    delta-v book, the restart points, the vessels followed
//                    and the columns of data.bin, the definitions' hash
//   data.bin         10 samples a second for every vessel of the stack
//                    (and for stages after they leave, until they come
//                    down, break up or fall 50 km behind), the pilot's
//                    inputs on the ship's rows
//   def/             the definitions as flown (the ship's, its members')
//   start.scn        the scenario it started from
//   restart/*.scn    restart points: the whole state at lift-off, at each
//                    sequence step, at cut-off and at the first apoapsis
//
// The last 20 flights are kept; a flight starred in its flight.json
// ("starred": true) is never dropped. Goals: flights/goals.json
// (FlightGoals.h). In flight the test-flight card (FlightCard.cpp) shows
// the goals, the stages' fuel, the next step and Start over.
//
// data.bin: "ORBFLOG1", then records: uint32 vessel (its index in
// flight.json's "vessels"), uint32 n, float64 t [s since the start],
// n float32 values (that vessel's "columns", in order).
//
// This header is light (the runtime's VesselStack.cpp and
// GenericBehaviour.cpp include it for Note).
// =======================================================================

#ifndef __CREATOR_FLIGHTLOG_H
#define __CREATOR_FLIGHTLOG_H

#include "OrbiterAPI.h"
#include <string>
#include <vector>

namespace creator {
namespace flightlog {

	// ---- the session loop's (HangarSession.cpp, Orbiter.cpp) ---------------

	/// The sessions from here on are a hangar flight's (until Disarm): the
	/// ship's class, its folder (Vessels/<Class>)
	void Arm (const std::string &cls, const std::string &shipDir);
	void Disarm ();
	/// A session has started (creator::SessionStarted): a flight's recording begins
	void SessionStarted ();
	/// After each time step (Orbiter::ModulePostStep)
	void Step ();
	/// The session ends (Orbiter::CloseSession, before anything goes): the log is finished
	void SessionEnding ();

	// ---- the runtime's (marked [flightlog] hooks) -----------------------------

	enum NoteKind { STEP, SEPARATE, JETTISON, ACTION };
	/// Something the ship did that the log names: a sequence step (id, label;
	/// byKey: the Stage key ran it, else its condition or an action), a joint
	/// separated, a part jettisoned, an action run by its key. Nothing
	/// happens unless a flight is being recorded.
	void Note (OBJHANDLE vessel, NoteKind kind, const std::string &id, const std::string &label, bool byKey);

	// ---- the test-flight card's (FlightCard.cpp) -----------------------------

	bool Recording ();
	struct Live {
		int number = 0;                          // the flight's number
		std::string title;                       // the ship's
		bool fromRestart = false;                // it began at a restart point
		std::string fromWhat;                    // ("flight 3, Separate stage 1")
		struct GoalRow { std::string text, value; int status = 0; }; // goals::Status
		std::vector<GoalRow> goals;
		struct StageRow {
			std::string label;                   // "Boosters", "Stage 1", "Stage 2"
			double fill = 0;                     // fuel left, 0..1
			std::string value;                   // "3.22 km/s", "66 s left", "separated"
			bool gone = false;                   // left the ship
			bool burning = false;
			unsigned rgb = 0x4FC3F7;             // the Stages workbench's colour for it (sRGB)
			double fuel = 0, cap = 0;            // [kg] (its pieces together)
		};
		std::vector<StageRow> stages;
		bool hasSequence = false;
		std::string nextKey;                     // "Space"
		std::string next;                        // "2  Drop the boosters"
		std::string nextHow;                     // "(by itself when empty)"
		std::vector<std::string> armed;          // [impl13] "Chute armed, opens below 180 m/s and 5.0 km"
	};
	/// The card's rows, refreshed a few times a second
	const Live &Current ();
	/// The card's buttons: the same flight from its start (or restart point);
	/// the hangar
	void StartOver ();
	void BackToHangar ();

	// ---- the Flights workbench's (M8) and the tests' ----------------------------

	/// A ship's flights folder (Vessels/<Class>/flights)
	std::string FlightsDir (const std::string &shipDir);
	/// Start a flight from a scenario of the ship's (a restart point:
	/// flights/<n>/restart/<event>.scn) from the hangar; false: no hangar
	/// open, or no such file. (Test automation: ORBITER_CREATOR_FLY_FROM=<file>
	/// does it when the hangar first opens.)
	bool FlyFrom (const std::string &scenario);

} // namespace flightlog
} // namespace creator

#endif // !__CREATOR_FLIGHTLOG_H
