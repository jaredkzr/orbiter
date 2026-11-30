// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [flightlog] Creator mode: a test flight's goals (design 5, section 5.4).
// A goal is a condition the author typed, checked live in the flight (the
// test-flight card) and written with each flight's result. They are kept
// beside the flights, Vessels/<Class>/flights/goals.json, not in the
// definition:
//
//   { "goals": [
//     { "kind": "orbit",     "periapsis": 180000, "body": "Earth" },
//     { "kind": "highest",   "altitude": 100000 },
//     { "kind": "land",      "lat": 28.6, "lng": -80.6, "within": 2000, "speed": 5, "place": "the Cape" },
//     { "kind": "maxLoad",   "g": 4.0 },
//     { "kind": "maxQ",      "pa": 35000 },
//     { "kind": "maxTemp",   "k": 1500 },
//     { "kind": "stageLeft", "stage": "ship", "dv": 200, "at": "orbit" },   (or "fuel": 0.1; at: an event;
//                                                                           [impl18] stage "last": what is still attached)
//     { "kind": "attached",  "part": "payload" },
//     { "kind": "duration",  "seconds": 600 } ] }
//
// Any goal may carry a "label" of its own. Pure data, as the definition
// code: no Orbiter dependency (the unit test, Creator.Flight, uses it).
// =======================================================================

#ifndef __CREATOR_FLIGHTGOALS_H
#define __CREATOR_FLIGHTGOALS_H

#include <map>
#include <set>
#include <string>
#include <vector>

namespace creator {
namespace goals {

	struct Goal {
		std::string kind;            // orbit | highest | land | maxLoad | maxQ | maxTemp | stageLeft | attached | duration
		double value = 0;            // its number: periapsis, altitude [m]; g; [Pa]; [K]; [m/s] or a fill 0..1; [s]
		double speed = 0;            // land: touchdown slower than [m/s]
		double lat = 0, lng = 0;     // land: the place [deg]
		std::string body;            // orbit, land: round / on this body ("" any)
		std::string place;           // land: the place's name (for the label)
		std::string stage;           // stageLeft: "ship" or a stack member's id
		bool fuel = false;           // stageLeft: value is a fill (0..1), not delta-v
		std::string at;              // stageLeft: the event ("orbit", "cutoff", "end", or a sequence step's id)
		std::string part;            // attached: the part
		std::string label;           // the author's own wording ("" the standard one)
	};

	/// goals.json's text -> goals (false: err says why; unknown kinds are kept, never met)
	bool Read (const std::string &text, std::vector<Goal> &goals, std::string &err);
	std::string Write (const std::vector<Goal> &goals);

	/// The goal in words: "Orbit: lowest point above 180 km"
	std::string Describe (const Goal &g);

	/// What a flight has done so far (the recorder keeps it up to date)
	struct Facts {
		double t = 0;                        // [s] since the flight began
		bool ended = false;                  // the flight is over: what is pending now failed
		double maxLoad = 0;                  // [g] the largest load felt
		double maxQ = 0;                     // [Pa]
		double maxTemp = 0;                  // [K] the hottest part (0: not known: the damage model is off)
		double maxAlt = 0;                   // [m] the highest point
		std::string body;                    // the body it flies round now
		bool orbit = false;                  // in orbit round body: the lowest point above its air
		double periapsis = 0, apoapsis = 0;  // [m] above the surface, now
		bool touched = false;                // came down (the first touchdown after flying)
		double touchLat = 0, touchLng = 0, touchSpeed = 0, bodyRadius = 0; // [deg], [m/s], [m]
		std::string touchBody;
		std::map<std::string, double> dvLeft, fuelLeft; // stage -> now ([m/s], fill 0..1)
		std::map<std::string, std::map<std::string, std::pair<double, double>>> at; // event -> stage -> (dv, fill) when it happened
		std::set<std::string> partsLost;     // the ship's parts that are gone
		std::map<std::string, double> reached; // [impl16] an achievement goal (Key) -> when it was first met [s]
		std::map<std::string, std::string> carried; // [impl18] met before the restart point the flight began at: Key -> the words ("met in flight 4 at T+574 s")
	};

	enum Status { PENDING, MET, FAILED, HOLDING }; // not yet; done; broken (or never reached); kept so far
	struct Result {
		Status status = PENDING;
		std::string value;                   // "1.6 g so far", "not yet", "4.38 km/s"
	};
	Result Evaluate (const Goal &g, const Facts &f);
	/// [impl16] Goals met once stay met: an achievement (an orbit, a height) reached during the
	/// flight is latched with its time (Facts::reached), so the end of the flight - landed, the
	/// orbit left - does not undo it ("reached at T+625 s"). Limits ("never above") and end-state
	/// goals ("still attached at the end") are not latched. Call after each update of the facts
	void Latch (const std::vector<Goal> &goals, Facts &f);
	bool Latched (const Goal &g);            // its kind is latched (orbit, highest)
	std::string Key (const Goal &g);         // (Facts::reached's key)
	const char *StatusName (Status s);       // "pending", "met", "failed", "holding"

	/// [impl18] A goal's number as the player sees and edits it: stored value x scale, shown with format
	/// (km, %, g, kPa, K, m/s, min; never in scientific notation), a drag's step in those units
	struct Unit { double scale = 1.0; const char *format = "%.0f"; double step = 1.0; };
	Unit UnitOf (const Goal &g);
	std::string Shown (const Goal &g);       // "150 km", "10 %", "4.0 g"

	/// The great-circle distance [m] between two places on a sphere of radius r ([deg])
	double Distance (double lat1, double lng1, double lat2, double lng2, double r);

} // namespace goals
} // namespace creator

#endif // !__CREATOR_FLIGHTGOALS_H
