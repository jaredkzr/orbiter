// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// A vessel's trip on a warp drive (the API's oapiWarp... functions; the
// DeltaGlider V's ring, and any ship's after it). Whether it can go, where
// it will be let go and what it has to burn there; its motion each step; its
// saved state. The way itself: WarpPath.h.
//
// The field moves the ship, the ship keeps its velocity (in the global
// frame, the Solar System's): nothing is felt on board, its clock runs on, and
// it is no relativistic flight. First the field turns the nose into the course,
// the ship still in its orbit; then it carries it.
// What makes the field, and what it takes, is the ship's own business.
// =======================================================================

#ifndef __WARPFLIGHT_H
#define __WARPFLIGHT_H

#include "WarpPath.h"
#include <iosfwd>
#include <memory>
#include <string>

class Vessel;
class CelestialBody;
struct StateVectors;

namespace warpflight {

	enum Phase { IDLE, TURN, CARRY };

	/// What the ship needs after it is let go: [s] before it can burn (a ring to fold), [m/s^2] what its engines
	/// give then, [m/s] of their exhaust
	struct Needs { double prep = 0.0, accel = 0.0, exhaust = 0.0; };

	struct Plan {
		const char *why = nullptr;   ///< it can't go (nullptr: it can), short, for a message
		const CelestialBody *target = nullptr;
		double time = 0.0;           ///< [s] the trip's, the turn with it
		double length = 0.0;         ///< [m]
		double top = 0.0;            ///< [m/s]
		double height = 0.0;         ///< [m] of the lowest point after it is let go, the arrival burn flown
		double passHeight = 0.0;     ///< [m] of the lowest point without the burn
		double toPass = 0.0;         ///< [s] from the drop-out to that
		double burn = 0.0;           ///< [m/s] into orbit there
		bool match = false;          ///< or to rest beside the body (none holds an orbit there)
		double bestIn = 0.0;         ///< [s] until the moment of this orbit at which that is least (0: now, or not in orbit)
		double bestBurn = 0.0;       ///< [m/s] then, about
		Vector course;               ///< unit vector, at the start
		Vector ofs;                  ///< the drop-out point, from the target
		std::vector<Vector> path;
	};

	class Planner;

	class Drive {
	public:
		explicit Drive (Vessel *v);
		~Drive ();
		/// A trip to target from where the ship is now (some 10 ms, up to 50)
		Plan Ask (const CelestialBody *target, const Needs &n) const;
		/// The same, worked out on a thread of its own from the bodies and the ship as they are at the first call: true once it
		/// is there, then it is given out once. Target null, or it can't go: at once; also in fixed-step runs (repeatable).
		bool AskAhead (const CelestialBody *target, const Needs &n, Plan &plan);
		/// Its thread ended (the next AskAhead starts another)
		void StopAhead ();
		/// nullptr: it goes; else why not
		const char *Engage (const CelestialBody *target, const Needs &n);
		/// Let go here and now
		void Drop ();

		Phase Now () const { return phase; }
		bool Carried () const { return phase == CARRY; }
		const CelestialBody *Target () const { return target; }
		const Needs &Brakes () const { return needs; } ///< what the last trip was planned for
		bool Arrived () const { return arrived; }   ///< the last trip ended at its drop-out point
		int Arrivals () const { return arrivals; }  ///< trips that have arrived in this session
		double Speed () const { return Carried () ? state.speed : 0.0; }
		const Vector &Course () const { return state.dir; }
		double TimeLeft () const;
		double Progress () const;                   ///< 0..1
		/// how strong the field's work is seen: 0 none .. 1 (eased in and out)
		double Strength () const;
		/// how far the field is up, 0..1: as the ship says (oapiSetWarpField), or the trip alone has it
		double Field () const;
		double FieldRadius () const { return radius; }
		void SetField (double f, double r) { field = f; if (r > 0.0) radius = r; }
		const std::vector<Vector> &Path () const { return path; }
		size_t PathNext () const;                   ///< the first point of it still ahead
		Vector DropOut () const;                    ///< the drop-out point (global, now)

		/// The step's motion, in CARRY: the whole of it
		void Carry (StateVectors &s1);
		/// The turn into the course, in TURN, on top of the step's motion
		void Turn (StateVectors &s1);

		/// Read from a scenario, all bodies and ships there: its target and its way found
		void Loaded ();
		void Write (std::ostream &ofs) const;
		void Read (const char *line);
		/// (a recorded flight played back: shown, not flown)
		std::string Event () const;
		void Play (const char *event);
		void Played (const Vector &moved, double dt);
		/// (instant replay: what is to be seen of it at a moment)
		struct View { Phase phase = IDLE; const CelestialBody *target = nullptr; warppath::State state; double total = 0.0, turned = 0.0, field = 0.0, radius = 12.0; bool arrived = false; };
		View Seen () const { return { phase, target, state, total, turned, field, radius, arrived }; }
		void Show (const View &v) { phase = v.phase, target = v.target, state = v.state, total = v.total, turned = v.turned, field = v.field, radius = v.radius, arrived = v.arrived; }

		/// A manoeuvre node for the arrival burn at the lowest point ahead over the trip's target
		bool PlanBurn () const;
		static constexpr double TURN_RATE = 0.21;   ///< [rad/s]
		static constexpr double TIME_ACC = 10.0;    ///< the time acceleration held to

	private:
		const char *Refusal (const CelestialBody *tgt) const;
		bool Solve (const CelestialBody *tgt, const Needs &n, double t0, const Vector &x0, const Vector &v0, Plan &p) const;
		double Guess (const CelestialBody *tgt) const { return tgt == lastFor ? lastTime : 150.0; }
		bool Resolve ();
		void Go (StateVectors &s1);
		void Rotate (StateVectors &s1, double dt);  // towards the course
		void Posted () const;                       // (to the flight recorder)

		Vessel *vessel;
		Phase phase = IDLE;
		const CelestialBody *target = nullptr;
		std::string name;                           // (read from a scenario, until resolved)
		Needs needs;
		warppath::State state;
		Vector ofs, vel;                            // the drop-out point from the target; the velocity kept
		double total = 0.0;                         // [s] the trip
		double turned = 0.0;                        // [s] into the turn
		double field = 0.0, radius = 12.0;          // (as the ship last said)
		bool arrived = false;
		int arrivals = 0;
		mutable const CelestialBody *lastFor = nullptr; // (the trip worked out last, where the next working out starts)
		mutable double lastTime = 150.0;
		std::vector<Vector> path;
		double pathFrom = 0.0;                      // [s] under way at its first point
		std::unique_ptr<Planner> planner;           // (AskAhead's)
	};

	/// Where a ship coasting from now on is at time t, and its velocity, relative to a body: under its pull, its planet's and the Sun's
	void CoastTo (const Vessel *v, const CelestialBody *b, double t, Vector &r, Vector &w);

} // namespace warpflight

#endif // !__WARPFLIGHT_H
