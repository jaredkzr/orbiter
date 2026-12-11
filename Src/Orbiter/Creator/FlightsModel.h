// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [flights] Creator mode: the Flights workbench's model (design 5, 5.3 to
// 5.6; milestone M8), over M7's flight log (FlightLog.h, FlightFolder.h):
// - the list: each flight with its outcome, duration, goals met, stage bars
//   and star (the last 20 kept, starred ones always);
// - the axes the plots share: event to event (the default with a flight
//   compared: the stretch between two events both flights have is drawn
//   over the same width), over altitude (climb, then descent), over time,
//   downrange, speed;
// - comparing flights flown by hand (5.6): the summary's differences taken
//   at shared events, "Changed on the ship" (the definitions' difference in
//   plain words), "Flown differently" (fixed measures of the pilot's
//   inputs, each shown only when it differs by more than its band, and a
//   verdict), the ship as flown against the flying (what the engines
//   delivered, what the losses took), the pilot's own spread over flights
//   of the same version, and at most three findings from fixed rules (a
//   finding the flying could explain says so when the verdict is "Flown
//   differently").
// Pure (files only): unit tested in Creator.Flight.
// =======================================================================

#ifndef __CREATOR_FLIGHTSMODEL_H
#define __CREATOR_FLIGHTSMODEL_H

#include "FlightFolder.h"
#include "nlohmann/json.hpp"
#include <string>
#include <vector>

namespace creator {
namespace flights {

	using json = nlohmann::ordered_json;

	/// An event the plots and the alignment use: its key (one per kind and id: "liftoff", "step:sep1",
	/// "separate:sep1", "cutoff", "max q", "apoapsis", "orbit", "touchdown", "jettison:fairing"), time, label
	struct Ev { std::string key, label; double t = 0; };

	/// A flight read back
	struct Flight {
		int n = 0;
		std::string dir;                         // flights/<n>
		json head;                               // flight.json
		std::vector<flightfolder::Table> tables; // data.bin (when read)
		std::vector<Ev> events;                  // the ship's keyed events, in time
		std::string def;                         // def/vessel.def as flown
		const flightfolder::Table *Ship () const;
		double End () const;                     // its last time [s]
		std::string Title () const;              // "Flight 7"
	};
	bool Load (const std::string &flightsDir, int n, Flight &f, bool withData, std::string *err = nullptr);
	/// A flight's keyed events from its flight.json (the ship's own and the steps; one of each key)
	std::vector<Ev> Events (const json &head);

	// ---- the list --------------------------------------------------------------------

	struct Row {
		int n = 0;
		std::string title, outcome, when, hash;
		double duration = 0;
		int goalsMet = 0, goals = 0;
		bool starred = false, fromRestart = false;
		json bars;                               // the stage bars (title, colour)
	};
	/// The flights, newest first
	std::vector<Row> List (const std::string &flightsDir);
	bool SetStarred (const std::string &flightsDir, int n, bool starred);

	// ---- the axes --------------------------------------------------------------------

	enum Axis { EVENTS, ALTITUDE, TIME, DOWNRANGE, SPEED };
	extern const char *const AXIS_NAMES[5];
	/// The events two flights share, in order (b null: the flight's own), and their times in each
	struct Align { std::vector<std::string> keys, labels; std::vector<double> ta, tb; };
	Align Shared (const Flight &a, const Flight *b);
	/// Where a row of a flight's ship table goes across (which: 0 the shown flight, 1 the compared);
	/// EVENTS: shared event k is at x = k, a stretch before the first and after the last one wide; TIME:
	/// seconds since the first shared event (lift-off); ALTITUDE: the height on the climb, past the
	/// highest point the descent folds back (x = 2 hmax - h)
	std::vector<double> Across (const Flight &f, int which, const Align &al, Axis ax);
	/// The same for a time (EVENTS, TIME)
	double AcrossT (const Flight &f, int which, const Align &al, Axis ax, double t);
	/// A channel's values on the ship's rows ("alt", "airspeed", "load", "dynp", "pitch", "in_main",
	/// "mass", "thrust" ... or "fuel": the tanks' sum); empty if there is none
	std::vector<double> Channel (const Flight &f, const std::string &ch);
	/// A channel at a time (interpolated; NAN: none)
	double At (const Flight &f, const std::string &ch, double t);

	// ---- comparing -------------------------------------------------------------------

	/// The summary's numbers (highest, topLoad, topQ, hottest, dvUsed, fuel left, duration)
	struct Figure { std::string key, label, unit; double a = NAN, b = NAN; };
	std::vector<Figure> Summary (const Flight &a, const Flight *b);
	/// At a shared event: height and speed of each ("at Stage 1 off: +140 m/s, +3.1 km")
	std::string AtShared (const Flight &a, const Flight &b, const Align &al, size_t k);

	/// The definitions' difference, element by element, in plain words ("tanks/s2: capacity 4400 > 8800")
	std::vector<std::string> DefDiff (const std::string &before, const std::string &after);

	/// "Flown differently": the measures that differ by more than their bands, and the verdict
	struct Measure { std::string name, a, b; double diff = 0, band = 1; bool differs = false; };
	struct Flown { std::vector<Measure> measures; bool alike = true; std::string verdict; };
	Flown FlownDifferently (const Flight &a, const Flight &b);

	/// The ship as flown against the flying: delivered (the ship's) and the losses (the flying's)
	std::vector<std::string> ShipAndFlying (const Flight &a, const Flight *b);
	/// The pilot's own spread: a summary number's range over the flights of a version (its hash)
	struct Spread { int flights = 0; double lo = 0, hi = 0; };
	Spread SpreadOf (const std::string &flightsDir, const std::string &hash, const std::string &key);

	/// At most three findings from fixed rules; flying: the verdict was "Flown differently" (findings the
	/// flying could explain end with "this may be the flying")
	std::vector<std::string> Findings (const Flight &a, bool flyingDiffers);

	/// The restart points of a flight: (name, event, t)
	struct Restart { std::string name, event, file; double t = 0; };
	std::vector<Restart> Restarts (const Flight &f);

} // namespace flights
} // namespace creator

#endif // !__CREATOR_FLIGHTSMODEL_H
