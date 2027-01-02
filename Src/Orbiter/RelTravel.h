// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Relativistic travel: the trip autopilot of the ideal drive (the
// Relativistic Travel MFD's). A trip to a celestial body or a vessel, to
// arrive at rest at an altitude above it, in a circular orbit, or passing
// it, by burns of constant proper acceleration (relativity::SolveTrip):
// as soon as possible, or arriving at a set time with a coast between the
// burns.
//
// Each step (before the forces) the trip is solved again from the
// vessel's state, the target followed along conics about its primaries:
// gravity and the attitude's lag are corrected as they arise. The drive
// pushes along the vessel's +z axis: the autopilot turns it towards the
// current burn's direction (attitude thrusters), less gravity (the
// planned trip is free of it), throttles it while the attitude is off,
// and cuts it off where a burn ends within a step. Time warp is lowered
// ahead of a burn's end.
// =======================================================================

#ifndef __RELTRAVEL_H
#define __RELTRAVEL_H

#include "Relativity.h"
#include <string>
#include <vector>

class CelestialBody;
class Vessel;
class Body;
class Star;

namespace reltravel {

	const double MAX_ACCEL = 1e6 * relativity::G0; ///< largest proper acceleration of a trip [m/s^2] (the drive keeps a quarter more for the autopilot)

	enum Arrival {
		ARRIVE_REST,  ///< at rest relative to the target, at an altitude above it
		ARRIVE_ORBIT, ///< in a circular orbit at an altitude (celestial bodies)
		ARRIVE_FLYBY  ///< passing the target at an altitude, at speed
	};

	enum Phase {
		PH_IDLE,     ///< not engaged
		PH_ALIGN,    ///< turning to the first burn, the drive off
		PH_BURN1,    ///< accelerating
		PH_COAST,    ///< coasting (between the burns; a flyby after its burn)
		PH_BURN2,    ///< decelerating
		PH_ARRIVED,  ///< done (the drive off)
		PH_FAILED,   ///< no trip found (the drive off)
		PH_HOLD      ///< arrived at rest by a celestial body: held there on the drive (until disengaged)
	};
	const char *PhaseName (int phase);

	struct Settings {
		const Body *target = nullptr;
		int star = -1;               ///< else a named star (StarTargets.h; arrival: at rest or passing)
		std::string targetName;      ///< (until resolved, e.g. read from a scenario; a star: "star:<name>")
		int arrival = ARRIVE_REST;
		double altitude = 1e6;       ///< above the target's surface [m] (a star: the distance from it)
		double accel = 1000.0 * relativity::G0; ///< proper acceleration [m/s^2]
		bool fastest = true;         ///< as soon as possible (else: after tripTime)
		double tripTime = 86400.0;   ///< trip time when not fastest [s] (Solar System time)
	};

	struct Plan {
		bool ok = false;
		relativity::TripSpec spec;   ///< (from the state when planned; target function valid while the controller lives)
		relativity::Trip trip;
		double planned = 0.0;        ///< simulation time of the plan
	};

	/// A trip in figures, on both clocks: a plan's, or the one flown (kept
	/// from the drive's start to after the arrival)
	struct Profile {
		bool ok = false;
		double t0 = 0.0, tau0 = 0.0;    ///< the start: simulation time, the vessel's clock [s]
		double time = 0.0, ship = 0.0;  ///< the trip's length, Solar System and vessel [s] (arrived: as flown)
		double burnEnd = 0.0;           ///< on the vessel's clock from the start [s]: the first burn's end,
		double brake = 0.0;             ///< the braking's start (a flyby: the arrival)
		double vmax = 0.0, gammaMax = 1.0;
		double properDv = 0.0;          ///< planned [m/s]
		double used = 0.0;              ///< driven so far [m/s] (gravity's cancelling and corrections with it)
	};

	/// Why there is no trip
	enum Problem { PROB_NONE, PROB_TARGET, PROB_DOCKED, PROB_TIME, PROB_TRIP };

	class Controller {
	public:
		Controller (Vessel *v);
		Settings settings;

		/// The trip from the vessel's current state (for display; the
		/// autopilot plans its own each step)
		const Plan &Preview ();
		/// The same, solved again at most every maxAge [s, wall clock]
		const Plan &RecentPreview (double maxAge);
		/// What keeps the trip last previewed from being flown
		int GetProblem () const { return problem; }
		/// PROB_TIME: the shortest trip time (Solar System) [s]
		double Soonest () const { return soonest; }
		/// The trip flown (or, before the drive starts, the plan) in figures
		Profile GetProfile () const;
		/// How far along it is, on the vessel's clock from the start [s]
		/// (within the phase it is in), of total
		double Progress (const Profile &p, double &total) const;
		/// The next event ahead ("Braking in"), and the time to it on both
		/// clocks [s]; false: none known
		bool Next (const char *&what, double &t, double &ship) const;
		/// Where the vessel will arrive and, if still ahead, where the first
		/// burn ends and the braking starts; the way there (global frame)
		struct Way {
			std::vector<Vector> path;
			bool hasTurn = false, hasBrake = false;
			Vector turn, brake, arrive;
		};
		bool GetWay (Way &w) const;
		/// The direction the drive is to push in (engaged)
		const Vector &PushDir () const { return pushDir; }

		/// Brake to rest relative to the target (none: the body the vessel is
		/// by) and stop there; a trip under way ends. False: refused
		bool BringToRest ();
		bool Resting () const { return resting; }
		const Body *RestBody () const { return restBody; }
		/// Done with an arrival, or a failed trip: ready for a new one
		void Reset ();
		/// Engage or disengage the autopilot (false: refused, e.g. no target)
		bool Engage (bool on);
		bool Engaged () const { return phase != PH_IDLE && phase != PH_ARRIVED && phase != PH_FAILED; }
		/// Each step, before the forces (from Vessel::UpdateThrustForces)
		void Update ();

		int GetPhase () const { return phase; }
		int Arrivals () const { return arrivals; } ///< trips that have arrived in this session
		const Plan &Current () const { return cur; } ///< the autopilot's plan of this step
		double AttitudeError () const { return attErr; }
		double ArriveT () const { return tArrive; }  ///< fixed arrival time when engaged not fastest (0: fastest)
		void SetArriveT (double t) { tArrive = t; }
		const std::string &Message () const { return message; }
		bool Alert () const { return alert; }        ///< (the message: something is wrong)
		bool WarpLimited () const;                   ///< the time warp is held down for the arrival
		/// Time to the arrival from now, Solar System and the vessel's clock
		/// [s] (engaged: the autopilot's estimate; else the preview's)
		bool Remaining (double &tSolar, double &tShip) const;
		void SetPhase (int ph) { phase = ph; aligned = guided = stopped = holdSet = trimming = resting = hovering = false; }
		void Abort (const char *msg); ///< stop the trip (e.g. on an impact)

		/// The target (resolved): a body, else a named star
		bool HasTarget () const { return settings.target || settings.star >= 0; }
		std::string TargetName () const;    ///< (a body: its identifier)
		std::string DisplayName () const;   ///< (a star of the world: its common name)
		static std::string DisplayName (const Body *b);
		static std::string SystemName (const CelestialBody *b); ///< the star system a body is in ("Solar System", "Alpha Centauri")
		/// The target's state at simulation time t (global frame)
		void TargetState (double t, Vector &x, Vector &v) const;
		void SetTarget (const Body *b);
		void SetStar (int i);          ///< (the arrival distance: the star's default; a star of the world: its body)
		/// The pilot's choice of a target: another one than now with the
		/// arrival that suits it (Arrival defaults), whatever was set for the
		/// last; the same again leaves what was set for it
		void ChooseTarget (const Body *b);
		void ChooseStar (int i);
		/// The arrival that suits target b: a planet or moon in orbit above
		/// its air and mountains (one without room for an orbit: at rest), a
		/// vessel or star at rest. altitude: unchanged for a star (SetTarget's)
		static void ArrivalDefaults (const Body *b, int &arrival, double &altitude);
		/// Where trips home go: the Earth (none: nullptr)
		static const Body *Home ();
		/// the star body of named star i (a star of Config/Systems), or none
		static const Star *StarBody (int i);

		/// State of a body (or vessel) at simulation time t, extrapolated
		/// from now along conics about its primaries (relativistic vessels:
		/// straight)
		static void BodyState (const Body *b, double t, Vector &x, Vector &v);

		/// Resolve a target known by name (read from a scenario); false: none
		bool Resolve ();

		/// (the trip flown, saved with the vessel)
		const Profile &Flown () const { return flown; }
		void SetFlown (const Profile &p) { flown = p; }
		void SetRestName (const std::string &n) { restName = n; }

	private:
		bool Solve (Plan &p, double tArr, const Plan *warm = nullptr);
		void Stop (int ph, const char *msg);
		double Point (const Vector &dir);              // the drive's axis towards dir: the attitude error
		bool IdealTurns () const;                      // turned by the ideal drive (no attitude thrusters, or steps too long for them)
		Vector FallOf (const Body *b) const; // a body's own acceleration, in free fall
		double Level () const;         // the drive's throttle by the attitude error
		void Drive (const Vector &alpha, double tEnd); // the drive at alpha (throttled by the attitude error), cut off at tEnd
		void LimitWarp (double tEvent);
		void Guide ();                                 // after the first burn: guided to the arrival
		void NewApproach (double miss);                // a rendezvous stopped off the arrival point: a fresh trip from here
		void Hold (const Body *by = nullptr);          // at rest by a celestial body (none given: the target): hovering on the drive
		bool FallsIn () const;                         // not in an orbit clear of the body it is by, nor on its ground
		bool hovering = false;                         // (held while it waits for its departure)
		void Trim ();                                  // in orbit by a black hole: trimmed to its circular orbit
		void Rest ();                                  // braking to rest (BringToRest)
		double ClearDeparture (const Vector &dir) const; // time until the way along dir is clear [s] (< 0: not known)
		double ShipClock () const;                     // the vessel's clock [s]
		void CountDrive ();                            // the last step's drive
		void ClearStale ();                            // settings changed after a trip's end: its message and figures go
		void EndWarp ();                               // back to real time
		bool resting = false;
		const Body *restBody = nullptr;
		std::string restName;          // (read from a scenario)
		Vector pushDir;
		Profile flown;
		int problem = PROB_NONE;
		double soonest = 0.0;
		double previewT = -1e10;       // when last previewed (wall clock)
		double clearAt = -1.0, clearCheck = -1e10; // the departure: when clear, when last looked ahead [simulation time]
		bool alert = false;
		bool late = false;             // the set arrival can't be made any more
		double limitT = -1e10;         // when the time warp was last held down (wall clock)
		bool trimming = false;
		double trimStart = 0.0;
		Vector Gravity (const Vector &x, const Vector &v) const; // what the drive takes out (a black hole's strong field: exact)
		Vector holdPos;                // where it holds (relative to the hole)
		int arrivals = 0;
		bool holdSet = false;          // (else: where it is)
		Vessel *vessel;
		int phase = PH_IDLE;
		bool aligned = false;
		bool guided = false;           // past the first burn
		bool stopped = false;          // braked to rest (a rendezvous)
		double tStop = 0.0;            // [s] time to rest, as of the last step
		double uRel = 0.0, aBrake = 0.0; // braking: proper speed relative to the arrival, the deceleration
		double tFinal = 0.0;           // the final braking's arrival time (fixed; 0: not in it)
		double tStopBy = 0.0;          // ... as first planned (past it, speed left is braked away: tFinal moves on)
		relativity::TargetFunc arrival; // the arrival state (fixed when guided)
		Vector lastAlpha;
		int fails = 0;
		int replans = 0;               // new approaches after stopping short
		double tArrive = 0.0;
		double attErr = 0.0;
		double driveSign = 1.0;        // the drive's end pointed: +z, or reversed (-z)
		double warpRestore = 0.0;      // the ship-time warp to return to after an event (0: none)
		double warpLastSet = 0.0;      // the ship-time warp as last left here
		Plan preview, cur;
		// (the current plan's first burn end [simulation time], and what it
		// was solved for: held between solutions while these stay)
		double nextTry = 0.0;      // no solution under way: the plan flown on until then [s]
		double curBurnEnd = 0.0;
		struct PlanKey {
			const void *target = nullptr; int star = -1, arrival = 0;
			double accel = 0.0, altitude = 0.0, tArrive = 0.0;
			bool operator== (const PlanKey &o) const {
				return target == o.target && star == o.star && arrival == o.arrival
					&& accel == o.accel && altitude == o.altitude && tArrive == o.tArrive;
			}
		} curKey;
		PlanKey Key (double tArr) const;
		PlanKey previewKey;
		PlanKey endKey;                // the settings a trip ended with
		std::string message;
	};

} // namespace reltravel

#endif // !__RELTRAVEL_H
