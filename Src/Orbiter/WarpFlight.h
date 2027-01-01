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
#include <string>

class Vessel;
class CelestialBody;
struct StateVectors;

namespace warpflight {

	enum Phase { IDLE, TURN, CARRY };

	/// What the ship needs after it is let go: [s] before it can burn (a ring to fold), [m/s^2] what its engines give
	struct Needs { double prep = 0.0, accel = 0.0; };

	struct Plan {
		const char *why = nullptr;   ///< it can't go (nullptr: it can), short, for a message
		const CelestialBody *target = nullptr;
		double time = 0.0;           ///< [s] the trip's, the turn with it
		double length = 0.0;         ///< [m]
		double top = 0.0;            ///< [m/s]
		double height = 0.0;         ///< [m] of the lowest point after it is let go
		double toPass = 0.0;         ///< [s] from there to it
		double burn = 0.0;           ///< [m/s] into the circular orbit at that height
		double bestIn = 0.0;         ///< [s] until the moment of this orbit at which that is least (0: now, or not in orbit)
		double bestBurn = 0.0;       ///< [m/s] then, about
		Vector course;               ///< unit vector, at the start
		Vector ofs;                  ///< the drop-out point, from the target
		std::vector<Vector> path;
	};

	class Drive {
	public:
		explicit Drive (Vessel *v): vessel (v) {}
		/// A trip to target from where the ship is now
		Plan Ask (const CelestialBody *target, const Needs &n) const;
		/// nullptr: it goes; else why not
		const char *Engage (const CelestialBody *target, const Needs &n);
		/// Let go here and now
		void Drop ();

		Phase Now () const { return phase; }
		bool Carried () const { return phase == CARRY; }
		const CelestialBody *Target () const { return target; }
		bool Arrived () const { return arrived; }   ///< the last trip ended at its drop-out point
		double Speed () const { return Carried () ? state.speed : 0.0; }
		const Vector &Course () const { return state.dir; }
		double TimeLeft () const;
		double Progress () const;                   ///< 0..1
		/// how strong the field's work is seen: 0 none .. 1 (eased in and out)
		double Strength () const;
		const std::vector<Vector> &Path () const { return path; }
		Vector DropOut () const;                    ///< the drop-out point (global, now)

		/// The step's motion, in CARRY: the whole of it
		void Carry (StateVectors &s1);
		/// The turn into the course, in TURN, on top of the step's motion
		void Turn (StateVectors &s1);

		void Write (std::ostream &ofs) const;
		void Read (const char *line);
		/// (a recorded flight played back: shown, not flown)
		std::string Event () const;
		void Play (const char *event);
		void Played (const Vector &moved, double dt);

		/// A manoeuvre node for the burn into the circular orbit at the lowest point ahead
		bool PlanBurn () const;
		static constexpr double TURN_RATE = 0.21;   ///< [rad/s]
		static constexpr double TIME_ACC = 10.0;    ///< the time acceleration held to

	private:
		struct World { std::vector<warppath::Body> body; std::vector<const CelestialBody*> who; size_t target = 0; };
		World Around (const CelestialBody *tgt, double t) const;
		const char *Refusal (const CelestialBody *tgt) const;
		bool Solve (const CelestialBody *tgt, const Needs &n, double t0, const Vector &x0, const Vector &v0, Plan &p) const;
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
		bool arrived = false;
		std::vector<Vector> path;
	};

} // namespace warpflight

#endif // !__WARPFLIGHT_H
