// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// A vessel's trip on a warp drive (see WarpFlight.h)

#include "WarpFlight.h"
#include "Orbiter.h"
#include "Vessel.h"
#include "Celbody.h"
#include "Planet.h"
#include "Psys.h"
#include "Astro.h"
#include "Maneuver.h"
#include "RelTravel.h"
#include "Log.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <iomanip>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>

extern TimeData td;
extern PlanetarySystem *g_psys;
extern Orbiter *g_pOrbiter;

namespace warpflight {

	using namespace warppath;

	namespace {
		const double ALIGNED = 0.02;        // [rad] the turn is done
		const double THIN = 1e-9;           // [kg/m^3] 0.03 Pa in a low orbit

		double AirTop (const CelestialBody *b)
		{
			const Planet *p = b->Type () == OBJTP_PLANET ? (const Planet*)b : nullptr;
			if (!p || !p->HasAtmosphere ()) return 0.0;
			// (where it is thin enough for anything folded out: the models go on far above that, Earth's to 2500 km)
			double lo = 0.0, hi = p->AtmAltLimit ();
			for (int i = 0; i < 12; i++) {
				const double h = 0.5 * (lo + hi);
				ATMPARAM a;
				(p->GetAtmParam (h, 0.0, 0.0, &a) && a.rho > THIN ? lo : hi) = h;
			}
			return hi;
		}
		// (the sense of its rotation, as place x velocity of something carried round with it)
		Vector Spin (const CelestialBody *b)
		{
			const Vector x (1, 0, 0), v (0, 0, b->RotT () < 0.0 ? -1 : 1);
			return mul (b->GRot (), crossp (x, v));
		}
		double Rings (const CelestialBody *b) // [m] out to their edge, 0: none
		{
			const Planet *p = b->Type () == OBJTP_PLANET ? (const Planet*)b : nullptr;
			return p && *(const bool*)p->GetParam (OBJPRM_PLANET_HASRINGS) ? *(const double*)p->GetParam (OBJPRM_PLANET_RINGMAXRAD) * b->Size () : 0.0;
		}
		// [m] how near a ship on its way may come: clear of the ground, the air and the rings
		double KeepOut (const CelestialBody *b) { return std::max ({ 1.05 * b->Size (), b->Size () + AirTop (b), 1.02 * Rings (b) }); }
		// [m] the radius up to which it holds an orbit about it (half its Hill sphere's)
		double Holds (const CelestialBody *b)
		{
			const CelestialBody *p = b->Primary ();
			return p && p != b ? 0.5 * b->GPos ().dist (p->GPos ()) * std::cbrt (b->Mass () / (3.0 * p->Mass ())) : 0.0;
		}
		// The bodies, a target among them, and the ship at a moment: all a plan is made from, on any thread
		struct Sight {
			struct Item {
				Vector x, v;
				double mass = 0.0, radius = 0.0;
				double keep = 0.0;              // (0: not asked for, a small one out of the way)
				int ref = -1;                   // what it goes round
				bool large = false, root = false;
			};
			double t0 = 0.0;
			std::vector<Item> body;             // (of the target's system)
			int target = -1, near_ = -1;        // (near_: the ship's reference body)
			Vector x, v, nose;                  // the ship
			bool straight = false;              // (relativistic: no orbit)
			double air = 0.0, rings = 0.0, hold = 0.0;  // the target's
			Vector spin;

			// ways: how near a ship may come to them as well
			Sight (const Vessel *vessel, const CelestialBody *tgt, bool ways = true): t0 (td.SimT0)
			{
				const CelestialBody *root = tgt->Root (), *el = vessel->ElRef ();
				std::unordered_map<const CelestialBody*, int> at;
				std::vector<const CelestialBody*> who;
				for (size_t i = 0; i < g_psys->nGrav (); i++) {
					const CelestialBody *b = g_psys->GetGravObj ((int)i);
					if (b->Root () != root) continue;
					at[b] = (int)who.size (), who.push_back (b);
				}
				for (const CelestialBody *b : who) {
					Item q;
					q.x = b->GPos (), q.v = b->GVel (), q.mass = b->Mass (), q.radius = b->Size ();
					const auto p = at.find (b->ElRef ());
					q.ref = p != at.end () && p->first != b ? p->second : -1;
					q.root = b == root;
					if (ways && (q.large = b->Size () >= LARGE || b == tgt || b == el)) q.keep = KeepOut (b);
					body.push_back (q);
				}
				target = at.at (tgt);
				for (int i = target; i >= 0 && ways; i = body[i].ref) if (!(body[i].keep > 0.0)) body[i].keep = KeepOut (who[i]);
				if (ways) air = AirTop (tgt), rings = Rings (tgt);
				hold = Holds (tgt), spin = Spin (tgt);
				if (const auto p = at.find (el); p != at.end ()) near_ = p->second;
				x = vessel->GPos (), v = vessel->GVel (), nose = mul (vessel->GRot (), Vector (0, 0, 1)), straight = vessel->Relativistic ();
			}

			// (as reltravel::Controller::BodyState)
			void Orbit (int ref, double mass, double t, Vector &p, Vector &w) const
			{
				const double dt = t - t0;
				if (dt == 0.0) return;
				if (ref < 0) { p += w * dt; return; }
				const Item &c = body[ref];
				const Vector r0 (p - c.x), v0 (w - c.v);
				Vector r, vv, cx, cv;
				if (!maneuver::Kepler (r0, v0, Ggrav * (c.mass + mass), dt, r, vv)) r = r0 + v0 * dt, vv = v0;
				At (ref, t, cx, cv);
				p = cx + r, w = cv + vv;
			}
			void At (int i, double t, Vector &p, Vector &w) const { p = body[i].x, w = body[i].v; Orbit (body[i].ref, body[i].mass, t, p, w); }
			void Ship (double t, Vector &p, Vector &w) const { p = x, w = v; Orbit (straight ? -1 : near_, 0.0, t, p, w); }
		};

		struct World { std::vector<warppath::Body> body; size_t target = 0; };
		World Around (const Sight &in, double t)
		{
			World w;
			for (size_t i = 0; i < in.body.size (); i++) {
				const Sight::Item &b = in.body[i];
				if (!b.large) continue;
				warppath::Body q;
				in.At ((int)i, t, q.pos, q.vel);
				q.radius = b.radius, q.keep = b.keep;
				if (b.root) q.clear = CLEAR_SUN;
				if ((int)i == in.target) w.target = w.body.size ();
				w.body.push_back (q);
			}
			return w;
		}

		// What pulls at a ship near the target: it, its planet, the Sun; times from t0 on (in outlives them)
		std::vector<Source> Pulls (const Sight &in, double t0)
		{
			std::vector<Source> src;
			for (int b = in.target; b >= 0; b = in.body[b].ref) {
				// (asked for thousands of times by one plan: worked out once each 60 s, in between by a cubic, to millimetres)
				struct At { Vector x, v; };
				auto known = std::make_shared<std::unordered_map<long, At>> ();
				src.push_back ({ Ggrav * in.body[b].mass, [&in, b, t0, known](double t) {
					const double H = 60.0;
					const long n = (long)std::floor (t / H);
					auto at = [&](long i) {
						auto f = known->find (i);
						if (f == known->end ()) { At a; in.At (b, t0 + i * H, a.x, a.v); f = known->emplace (i, a).first; }
						return f->second;
					};
					const At p (at (n)), q (at (n + 1));
					const double s = t / H - n, s2 = s * s, s3 = s2 * s;
					return p.x + (q.x - p.x) * (3 * s2 - 2 * s3) + p.v * ((s3 - 2 * s2 + s) * H) + q.v * ((s3 - s2) * H);
				} });
			}
			return src;
		}
		double TurnTime (double angle) { return angle / Drive::TURN_RATE + 4.0; }
	}

	const char *Drive::Refusal (const CelestialBody *tgt) const
	{
		if (!tgt) return "choose a target";
		if (vessel->Destroyed () || vessel->GetStatus () != FLIGHTSTATUS_FREEFLIGHT) return "in space only";
		if (vessel->attach) return "detach first";
		if (vessel->IsComponent ()) return "undock first";
		const CelestialBody *near_ = vessel->ElRef (), *sun = g_psys->nStar () ? g_psys->GetStar (0) : nullptr;
		if (!near_ || near_->Root () != sun || tgt->Root () != sun || g_psys->Origin ().length2 () > 0.0) return "in the Solar System only";
		if (tgt == sun || tgt->Type () != OBJTP_PLANET) return "planets and moons only";
		const reltravel::Controller *rel = vessel->RelTripIf ();
		if (vessel->GetRelDrive ().on || (rel && rel->Engaged ())) return "disengage the relativistic drive first";
		if (vessel->Relativistic ()) return "too fast";
		const Vector &x = vessel->GPos ();
		const CelestialBody *low = nullptr;
		double d = 1e300;
		for (size_t i = 0; i < g_psys->nGrav (); i++) {
			const CelestialBody *b = g_psys->GetGravObj ((int)i);
			const double h = x.dist (b->GPos ()) - b->Size ();
			if (h < d) d = h, low = b;
		}
		if (low && d < std::max (LOWEST * low->Size (), AirTop (low))) return "too low";
		if (x.dist (tgt->GPos ()) < 3.0 * CLEAR * tgt->Size ()) return "already there";
		return nullptr;
	}

	namespace {
	bool Trace (const Sight &in, const Needs &n, double t0, const Vector &x0, const Vector &v0, double &guess, Plan &p, const std::atomic<bool> *stop)
	{
		const double mu = Ggrav * in.body[in.target].mass, R = in.body[in.target].radius, rings = in.rings;
		const double safe = rings > 0.0 ? rings + 0.1 * R : R + PassHeight (R, in.air); // (outside its rings)
		const double hold = in.hold;
		const Engine engine { n.accel, n.exhaust };
		const World w (Around (in, t0));
		std::vector<double> keep;
		for (int b = in.target; b >= 0; b = in.body[b].ref) keep.push_back (in.body[b].keep);
		warppath::State s;
		s.pos = x0;
		Trip trip;
		double time = guess, half = 0.0;  // [s] the trip (as it was found last); half the burn
		Vector ofs;
		Arrival arr;
		const Vector spin (in.spin);
		// with its rotation rather than against it, then aslant: its planet may be in the way
		static const double SIDE[8] = { 0.0, Pi, 0.25 * Pi, -0.25 * Pi, 0.5 * Pi, -0.5 * Pi, 0.75 * Pi, -0.75 * Pi };
		int first = 0;
		for (int k = 0; k < 4; k++) {
			Vector tx, tv;
			in.At (in.target, t0 + time, tx, tv);
			const std::vector<Source> src (Pulls (in, t0 + time)), alone { { mu, [tx, tv](double t) { return tx + tv * t; } } }; // (alone: as DropPoint has it)
			const Vector rel (v0 - tv), u (rel.unit ()), axis (std::fabs (dotp (spin, u)) < 0.9999 ? spin : std::fabs (u.x) < 0.7 ? Vector (1, 0, 0) : Vector (0, 1, 0)), // (along its axis: any side is as good)
				a1 ((axis - u * dotp (axis, u)).unit ()), a2 (crossp (u, a1));
			// one way past it: on that side, its lowest point `lead` after the drop-out or as much as the fold and half the burn take
			bool tried[8] = {}, waited[8] = {}; // (on that side its lead counted: with less of it there may be a way)
			auto past = [&](int q) {
				const double side = SIDE[q % 8], lead = q < 8 ? 600.0 : 0.0;
				const Vector normal (a1 * std::cos (side) + a2 * std::sin (side));
				if (q < 8) tried[q] = true;
				double aim = safe, more = 0.0; // (more: its planet's pull brings it there sooner)
				for (int r = 0; r < 20; r++) {
					double to;
					const double need = n.prep + half;
					if (q < 8 && lead > need + more) waited[q] = true;
					if (!DropPoint (rel, mu, aim, std::max (CLEAR * R, 1.1 * aim), std::max (lead, need + more), normal, ofs, to)) return false;
					const double longest = 1.5 * to + 100.0;
					const Pass want = Coast (tx + ofs, v0, 0.0, alone, 0, longest);
					for (int i = 0; i < 20; i++) {
						const Pass pass = Coast (tx + ofs, v0, 0.0, src, 0, longest);
						Vector miss (pass.at - want.at);
						miss -= u * dotp (miss, u);
						if (miss.length () < 1e-3 * aim) break;
						ofs -= miss;
					}
					// (its planet, or what is round it, where it is let go)
					for (size_t i = 1; i < src.size (); i++) if ((tx + ofs).dist (src[i].pos (0.0)) < 1.01 * keep[i]) return false;
					// (first what the coast alone tells: the burn flown and aimed costs many times as much)
					const Pass pass = Coast (tx + ofs, v0, 0.0, src, 0, longest);
					if (std::fabs (pass.at.length () - aim) > 0.03 * aim) return false;
					bool match;
					const double least = 0.5 * BurnTime (PassBurn (pass, mu, hold, match).length (), engine);
					if (const double lacks = n.prep + least - pass.t; lacks > 2.0) {
						half = least;
						if (r) more += lacks;
						continue;
					}
					arr = Arrive (pass, tx + ofs, v0, 0.0, src, 0, hold, engine);
					half = 0.5 * BurnTime (arr.dv.length (), engine);
					if (const double lacks = n.prep + half - arr.mid; lacks > 2.0) { // (from farther off: time for the longer burn)
						if (r) more += lacks;
						continue;
					}
					const double low = std::min (arr.burn.low, arr.burn.after);
					if (low < 0.998 * safe) { aim += 1.1 * (safe - low) + 0.002 * safe; continue; } // (a long burn sinks: higher)
					for (size_t i = 1; i < src.size (); i++) if (arr.burn.near_[i] < keep[i]) return false;
					return true;
				}
				return false;
			};
			bool ok = false;
			for (int i = 0; i < 16 && !ok; i++) {
				const int q = (first + i) % 16;
				if (stop && *stop) return false;
				if (q >= 8 && tried[q - 8] && !waited[q - 8]) continue; // (a long burn: the same again)
				if ((ok = past (q))) first = q;
			}
			if (!ok) return false;
			trip = Ahead (s, v0, w.body, w.target, ofs);
			if (!trip.ok) return false;
			const bool same = std::fabs (trip.time - time) < 0.2;
			time = trip.time;
			if (same) break;
		}
		guess = time;
		p.time = trip.time, p.length = trip.length, p.top = trip.top;
		p.height = std::min (arr.burn.low, arr.burn.after) - R, p.passHeight = arr.pass.at.length () - R, p.toPass = arr.pass.t;
		p.burn = arr.dv.length (), p.match = arr.match;
		p.ofs = ofs, p.path = trip.path;
		p.course = warppath::Course (x0, w.body[w.target].pos + ofs, w.body);
		return true;
	}

	// A whole plan, for the ship as it was seen
	Plan Work (const Sight &in, const Needs &n, double &guess, const std::atomic<bool> *stop)
	{
		Plan p;
		if (!Trace (in, n, in.t0, in.x, in.v, guess, p, stop)) { p.why = "no safe approach"; return p; }
		// (again from where the turn will be done)
		const double turn = TurnTime (std::acos (std::clamp (dotp (in.nose, p.course), -1.0, 1.0)));
		Vector x, v;
		in.Ship (in.t0 + turn, x, v);
		if (!Trace (in, n, in.t0 + turn, x, v, guess, p, stop)) { p.why = "no safe approach"; return p; }
		p.time += turn;

		// the same from elsewhere on its orbit
		const Sight::Item &ref = in.body[in.near_], &tgt = in.body[in.target];
		const Vector r (in.x - ref.x), w (in.v - ref.v);
		const double mu = Ggrav * ref.mass, e = 0.5 * w.length2 () - mu / r.length ();
		if (ref.root || e >= 0.0) return p;
		const double a = -0.5 * mu / e, period = Pi2 * std::sqrt (a * a * a / mu);
		if (period > 60.0 * 86400.0) return p;
		const double mt = Ggrav * tgt.mass, rp = tgt.radius + p.passHeight, rd = p.ofs.length ();
		const int N = 90;
		double best = 1e300, now = 0.0;
		for (int i = 0; i < N; i++) {
			const double t = in.t0 + turn + period * i / N;
			Vector tx, tv;
			in.Ship (t, x, v);
			in.At (in.target, t + p.time, tx, tv);
			// (the speed at the lowest point, also of an ellipse: the drop-out within a giant's pull)
			const double b = std::fabs (std::sqrt (std::max (0.0, (v - tv).length2 () + 2.0 * mt * (1.0 / rp - 1.0 / rd))) - (p.match ? 0.0 : std::sqrt (mt / rp))); // (slower than a circular orbit there: a burn forward)
			if (!i) now = b;
			if (b < best) best = b, p.bestIn = period * i / N;
		}
		p.bestBurn = best + p.burn - now;
		if (now - best < std::max (30.0, 0.02 * now)) p.bestIn = 0.0, p.bestBurn = p.burn;
		return p;
	}
	}

	// ===================================================================

	// Plans worked out on a thread of their own, one at a time. It sees nothing but the Sight it is given.
	class Planner {
	public:
		using Clock = std::chrono::steady_clock;
		struct Job { Sight in; Needs needs; double guess; const CelestialBody *target; Clock::time_point at; };

		Planner (): worker (&Planner::Run, this) {}
		~Planner ()
		{
			{
				std::lock_guard<std::mutex> lock (mtx);
				quit = stop = true;
			}
			cv.notify_all ();
			worker.join ();
		}
		// one for this target is being worked out (one for another is given up)
		bool Busy (const CelestialBody *tgt)
		{
			std::lock_guard<std::mutex> lock (mtx);
			if (job && job->target == tgt) return true;
			if (job) stop = true;
			return false;
		}
		void Start (std::unique_ptr<Job> j)
		{
			{
				std::lock_guard<std::mutex> lock (mtx);
				job = std::move (j), fresh = true, done = false;
			}
			cv.notify_all ();
		}
		// the one worked out for this target; late: nobody came for it in time, it is of too long ago
		bool Take (const CelestialBody *tgt, Plan &p, double &guess, bool &late)
		{
			std::lock_guard<std::mutex> lock (mtx);
			if (!done) return false;
			done = false;
			if (plan.target != tgt || (late = Clock::now () - from > std::chrono::seconds (2))) return false;
			p = std::move (plan), guess = found;
			return true;
		}

	private:
		void Run ()
		{
			std::unique_lock<std::mutex> lock (mtx);
			for (;;) {
				cv.wait (lock, [&] { return quit || fresh; });
				if (quit) return;
				fresh = false, stop = false;
				const std::shared_ptr<const Job> j (job);
				lock.unlock ();
				double g = j->guess;
				Plan p (Work (j->in, j->needs, g, &stop));
				p.target = j->target;
				lock.lock ();
				if (job != j) continue; // (another was asked for meanwhile)
				job.reset ();
				if (!stop) plan = std::move (p), found = g, from = j->at, done = true;
			}
		}

		std::mutex mtx;
		std::condition_variable cv;
		std::shared_ptr<const Job> job;     // what is being worked out
		bool fresh = false, done = false, quit = false;
		std::atomic<bool> stop { false };
		Plan plan;                          // what was
		double found = 0.0;
		Clock::time_point from;
		std::thread worker;                 // (last: it starts with all of them there)
	};

	// ===================================================================

	Drive::Drive (Vessel *v): vessel (v) {}
	Drive::~Drive () = default;

	bool Drive::Solve (const CelestialBody *tgt, const Needs &n, double t0, const Vector &x0, const Vector &v0, Plan &p) const
	{
		double guess = Guess (tgt);
		if (!Trace (Sight (vessel, tgt), n, t0, x0, v0, guess, p, nullptr)) return false;
		lastFor = tgt, lastTime = guess;
		return true;
	}

	Plan Drive::Ask (const CelestialBody *tgt, const Needs &n) const
	{
		Plan p;
		if (!(p.why = Refusal (tgt))) {
			double guess = Guess (tgt);
			p = Work (Sight (vessel, tgt), n, guess, nullptr);
			if (!p.why) lastFor = tgt, lastTime = guess;
		}
		p.target = tgt;
		return p;
	}

	bool Drive::AskAhead (const CelestialBody *tgt, const Needs &n, Plan &plan)
	{
		if (td.FixedStep () > 0.0) { plan = Ask (tgt, n); return true; }
		if (planner && planner->Busy (tgt)) return false;
		Plan p;
		double guess;
		bool late = false;
		const bool there = planner && planner->Take (tgt, p, guess, late);
		if (const char *why = Refusal (tgt)) { plan = Plan (), plan.why = why, plan.target = tgt; return true; }
		if (there) {
			if (!p.why) lastFor = tgt, lastTime = guess;
			plan = std::move (p);
			return true;
		}
		if (late) { plan = Ask (tgt, n); return true; } // (asked now and then only: it would never be there in time)
		if (!planner) planner = std::make_unique<Planner> ();
		planner->Start (std::unique_ptr<Planner::Job> (new Planner::Job { Sight (vessel, tgt), n, Guess (tgt), tgt, Planner::Clock::now () }));
		return false;
	}

	void Drive::StopAhead () { planner.reset (); }

	const char *Drive::Engage (const CelestialBody *tgt, const Needs &n)
	{
		if (phase != IDLE) return "under way";
		Plan p (Ask (tgt, n));
		if (p.why) return p.why;
		target = tgt, needs = n, name.clear ();
		state = warppath::State ();
		state.dir = p.course, total = p.time, turned = 0.0, arrived = false;
		ofs = p.ofs, path = p.path, pathFrom = 0.0;
		phase = TURN;
		g_pOrbiter->CapWarp (TIME_ACC);
		LOGOUT ("Warp drive: %s to %s: %.0f s, arrival burn %.0f m/s at %.0f km", vessel->Name (), tgt->Name (), p.time, p.burn, p.height * 1e-3);
		Posted ();
		return nullptr;
	}

	void Drive::Drop ()
	{
		arrived = false;
		if (phase == IDLE) return;
		phase = IDLE;
		path.clear ();
		vessel->WarpReleased ();
		LOGOUT ("Warp drive: %s dropped out", vessel->Name ());
		Posted ();
	}

	double Drive::TimeLeft () const
	{
		if (phase == IDLE) return 0.0;
		return std::max (0.0, total - (phase == TURN ? turned : state.t));
	}

	double Drive::Progress () const
	{
		return phase == CARRY && total > 0.0 ? std::clamp (state.t / total, 0.0, 1.0) : 0.0;
	}

	double Drive::Strength () const
	{
		if (phase != CARRY) return 0.0;
		const double in = std::clamp (state.t / 8.0, 0.0, 1.0), out = std::clamp (TimeLeft () / 5.0, 0.0, 1.0);
		return in * in * (3.0 - 2.0 * in) * out * out * (3.0 - 2.0 * out);
	}

	double Drive::Field () const { return std::max (field, Strength ()); }

	size_t Drive::PathNext () const { return phase == CARRY ? (size_t)(std::max (0.0, state.t - pathFrom) / PATH_STEP) + 2 : 0; }

	Vector Drive::DropOut () const { return target ? target->GPos () + ofs : Vector (); }

	bool Drive::Resolve ()
	{
		if (target) return true;
		target = dynamic_cast<const CelestialBody*> (g_psys->GetObj (name.c_str (), true));
		if (!target) { LOGOUT_WARN ("Warp drive: %s: no target %s", vessel->Name (), name.c_str ()); phase = IDLE, arrived = false, name.clear (); return false; }
		if (phase == IDLE) return true;
		if (phase == TURN) {
			Plan p;
			if (Solve (target, needs, td.SimT0, vessel->GPos (), vessel->GVel (), p)) path = p.path, ofs = p.ofs;
		} else { // (read from a scenario: the way still ahead)
			const World w (Around (Sight (vessel, target), td.SimT0));
			state.pos = vessel->GPos ();
			const Trip t = Ahead (state, vel, w.body, w.target, ofs);
			total = state.t + t.time, path = t.path, pathFrom = state.t;
		}
		return true;
	}

	void Drive::Loaded ()
	{
		if (target || name.empty () || !Resolve () || phase == IDLE) return;
		if (td.Warp () > TIME_ACC) g_pOrbiter->CapWarp (TIME_ACC);
	}

	void Drive::Rotate (StateVectors &s1, double dt)
	{
		const Vector z (mul (s1.R, Vector (0, 0, 1)));
		const double c = std::clamp (dotp (z, state.dir), -1.0, 1.0), angle = std::acos (c);
		s1.omega.Set (0, 0, 0);
		if (angle < 1e-7) return;
		Vector ax (crossp (z, state.dir));
		ax = ax.length () > 1e-9 ? ax.unit () : mul (s1.R, Vector (0, 1, 0)); // (right behind: about the ship's own)
		const double rate = std::min ({ TURN_RATE, 0.9 * angle + 0.002, TURN_RATE * 0.5 * (turned + 0.1) });
		const double a = std::min (angle, rate * dt), ca = std::cos (a), sa = std::sin (a);
		Vector col[3];
		for (int i = 0; i < 3; i++) {
			const Vector e (mul (s1.R, Vector (i == 0, i == 1, i == 2)));
			col[i] = e * ca + crossp (ax, e) * sa + ax * (dotp (ax, e) * (1.0 - ca));
		}
		s1.R.Set (col[0].x, col[1].x, col[2].x, col[0].y, col[1].y, col[2].y, col[0].z, col[1].z, col[2].z);
		s1.Q.Set (s1.R);
		s1.Q.normalise (); // (or it drifts, step after step)
		s1.R.Set (s1.Q);
	}

	void Drive::Turn (StateVectors &s1)
	{
		if (!Resolve ()) return;
		const double dt = std::min (td.SimDT, TIME_ACC * td.UiDT ()); // (engaged within a step of fast time: the cap holds from the next)
		turned += dt;
		Rotate (s1, dt);
		if (std::acos (std::clamp (dotp (mul (s1.R, Vector (0, 0, 1)), state.dir), -1.0, 1.0)) < ALIGNED && turned > 2.0) Go (s1);
	}

	void Drive::Go (StateVectors &s1)
	{
		Plan p;
		if (!Solve (target, needs, td.SimT1, s1.pos, s1.vel, p)) { Drop (); return; }
		vel = s1.vel, ofs = p.ofs, path = p.path, pathFrom = 0.0, total = p.time;
		state = warppath::State ();
		state.pos = s1.pos, state.dir = p.course;
		phase = CARRY;
		Posted ();
	}

	void Drive::Carry (StateVectors &s1)
	{
		const double dt = td.SimDT;
		if (!Resolve ()) return;
		// (the bodies as they are, at the step's start; the ship's place: that of the state)
		World w (Around (Sight (vessel, target), td.SimT0));
		state.pos = s1.pos;
		const double used = warppath::Carry (state, vel, w.body, w.target, ofs, dt);
		s1.vel = vel;
		turned = 10.0;
		Rotate (s1, dt);
		if (state.there) {
			s1.pos = state.pos + vel * (dt - used);
			phase = IDLE, arrived = true, arrivals++;
			path.clear ();
			vessel->WarpReleased ();
			LOGOUT ("Warp drive: %s at %s, %.0f km from it", vessel->Name (), target->Name (), ofs.length () * 1e-3);
			Posted ();
		} else s1.pos = state.pos;
	}

	// ===================================================================

	void Drive::Write (std::ostream &o) const
	{
		if (phase == IDLE && !(arrived && target)) return; // (arrived: its burn may still be to plan)
		std::string tn (target ? target->Name () : name);
		std::replace (tn.begin (), tn.end (), ' ', '_');
		const Vector &v = phase == CARRY ? vel : vessel->GVel ();
		o << "  WARP " << (int)phase << ' ' << tn << std::setprecision (15) << ' ' << (phase == TURN ? turned : state.t) << ' ' << total << ' ' << ofs.x << ' ' << ofs.y << ' ' << ofs.z
			<< ' ' << v.x << ' ' << v.y << ' ' << v.z << ' ' << state.dir.x << ' ' << state.dir.y << ' ' << state.dir.z << ' ' << needs.prep << ' ' << needs.accel << ' ' << needs.exhaust << std::endl;
	}

	void Drive::Read (const char *line)
	{
		std::istringstream is (line);
		int ph;
		std::string tn;
		Vector d;
		if (!(is >> ph >> tn >> state.t >> total >> ofs.x >> ofs.y >> ofs.z >> vel.x >> vel.y >> vel.z >> d.x >> d.y >> d.z >> needs.prep >> needs.accel >> needs.exhaust)) return;
		if (ph < IDLE || ph > CARRY || !(d.length () > 0.5)) return;
		std::replace (tn.begin (), tn.end (), '_', ' ');
		phase = (Phase)ph, name = tn, target = nullptr, state.dir = d.unit (), turned = 0.0, arrived = ph == IDLE;
		if (ph == TURN) turned = state.t, state.t = 0.0;
	}

	std::string Drive::Event () const
	{
		char buf[160];
		std::string tn (target ? target->Name () : "-");
		std::replace (tn.begin (), tn.end (), ' ', '_');
		std::snprintf (buf, sizeof buf, "%d %s %.3f %.3f %d", (int)phase, tn.c_str (), phase == TURN ? turned : state.t, total, arrived ? 1 : 0);
		return buf;
	}

	void Drive::Posted () const { vessel->RecordWarp (Event ()); }

	void Drive::Play (const char *event)
	{
		int ph, arr = 0;
		char tn[128];
		double t, all;
		if (std::sscanf (event, "%d%127s%lf%lf%d", &ph, tn, &t, &all, &arr) < 4) return;
		std::string n (tn);
		std::replace (n.begin (), n.end (), '_', ' ');
		target = dynamic_cast<const CelestialBody*> (g_psys->GetObj (n.c_str (), true));
		phase = target ? (Phase)std::clamp (ph, 0, 2) : IDLE;
		state = warppath::State ();
		if (arr && !arrived) arrivals++;
		state.t = turned = t, total = all, arrived = arr != 0;
		path.clear ();
	}

	void Drive::Played (const Vector &moved, double dt)
	{
		if (phase == IDLE || !(dt > 0.0)) return;
		if (phase == TURN) { turned += dt; return; }
		state.t += dt, state.speed = moved.length () / dt;
		if (state.speed > 1.0) state.dir = moved.unit ();
	}

	bool Drive::PlanBurn () const
	{
		if (phase != IDLE || !arrived || !target) return false;
		const Vector r (vessel->GPos () - target->GPos ()), v (vessel->GVel () - target->GVel ());
		if (dotp (r, v) >= 0.0) return false;
		const double d = r.length (), longest = std::min (3.0 * d / v.length () + 2.0 * std::sqrt (d * d * d / (Ggrav * target->Mass ())), 30.0 * 86400.0);
		const Sight in (vessel, target, false);
		const Arrival a = Arrive (in.x, in.v, 0.0, Pulls (in, td.SimT0), 0, in.hold, { needs.accel, needs.exhaust }, longest);
		if (std::fabs (dotp (a.pass.at, a.pass.vel)) > 1e-3 * a.pass.at.length () * a.pass.vel.length ()) return false; // (none within that time)
		maneuver::Node n;
		const Burn c = Brake (in.x, in.v, 0.0, Pulls (in, td.SimT0), 0, a.mid, Vector (), Engine ()); // (the coast to there: UpdateBurn's axes)
		n.mjd = td.MJD0 + a.mid / 86400.0;
		n.dv = maneuver::FromGlobal (a.dv, c.at, c.vel);
		n.ref = target;
		vessel->ClearManeuverNodes ();
		vessel->AddManeuverNode (n);
		return true;
	}

	void CoastTo (const Vessel *v, const CelestialBody *b, double t, Vector &r, Vector &w)
	{
		const Sight in (v, b, false);
		const Burn c = Brake (in.x, in.v, 0.0, Pulls (in, td.SimT0), 0, t - td.SimT0, Vector (), Engine ());
		r = c.at, w = c.vel;
	}

} // namespace warpflight
