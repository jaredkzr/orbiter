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
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <memory>
#include <sstream>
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
		// What pulls at a ship near a body: it, its planet, the Sun; times from t0 on
		std::vector<Source> Pulls (const CelestialBody *tgt, double t0)
		{
			std::vector<Source> src;
			for (const CelestialBody *b = tgt; b; b = b->Primary ()) {
				// (asked for thousands of times by one plan: worked out once each 60 s, in between by a cubic, to millimetres)
				struct At { Vector x, v; };
				auto known = std::make_shared<std::unordered_map<long, At>> ();
				src.push_back ({ Ggrav * b->Mass (), [b, t0, known](double t) {
					const double H = 60.0;
					const long n = (long)std::floor (t / H);
					auto at = [&](long i) {
						auto f = known->find (i);
						if (f == known->end ()) { At a; reltravel::Controller::BodyState (b, t0 + i * H, a.x, a.v); f = known->emplace (i, a).first; }
						return f->second;
					};
					const At p (at (n)), q (at (n + 1));
					const double s = t / H - n, s2 = s * s, s3 = s2 * s;
					return p.x + (q.x - p.x) * (3 * s2 - 2 * s3) + p.v * ((s3 - 2 * s2 + s) * H) + q.v * ((s3 - s2) * H);
				} });
				if (b == b->Root ()) break;
			}
			return src;
		}
		double TurnTime (double angle) { return angle / Drive::TURN_RATE + 4.0; }
	}

	Drive::World Drive::Around (const CelestialBody *tgt, double t) const
	{
		World w;
		const CelestialBody *root = tgt->Root ();
		for (size_t i = 0; i < g_psys->nGrav (); i++) {
			const CelestialBody *b = g_psys->GetGravObj ((int)i);
			if (b->Root () != root || (b->Size () < LARGE && b != tgt && b != vessel->ElRef ())) continue;
			warppath::Body q;
			reltravel::Controller::BodyState (b, t, q.pos, q.vel);
			q.radius = b->Size (), q.keep = KeepOut (b);
			if (b == root) q.clear = CLEAR_SUN;
			if (b == tgt) w.target = w.body.size ();
			w.body.push_back (q), w.who.push_back (b);
		}
		return w;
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

	bool Drive::Solve (const CelestialBody *tgt, const Needs &n, double t0, const Vector &x0, const Vector &v0, Plan &p) const
	{
		const double mu = Ggrav * tgt->Mass (), R = tgt->Size (), rings = Rings (tgt);
		const double safe = rings > 0.0 ? rings + 0.1 * R : R + PassHeight (R, AirTop (tgt)); // (outside its rings)
		const double hold = Holds (tgt);
		const Engine engine { n.accel, n.exhaust };
		const World w (Around (tgt, t0));
		std::vector<double> keep;
		for (const CelestialBody *b = tgt; b; b = b->Primary ()) { keep.push_back (KeepOut (b)); if (b == b->Root ()) break; }
		warppath::State s;
		s.pos = x0;
		Trip trip;
		double time = tgt == lastFor ? lastTime : 150.0, half = 0.0;  // [s] the trip (as it was found last); half the burn
		Vector ofs;
		Arrival arr;
		const Vector spin (Spin (tgt));
		int first = 0;
		for (int k = 0; k < 4; k++) {
			Vector tx, tv;
			reltravel::Controller::BodyState (tgt, t0 + time, tx, tv);
			const std::vector<Source> src (Pulls (tgt, t0 + time)), alone { { mu, [tx, tv](double t) { return tx + tv * t; } } }; // (alone: as DropPoint has it)
			const Vector rel (v0 - tv), u (rel.unit ()), axis (std::fabs (dotp (spin, u)) < 0.9999 ? spin : std::fabs (u.x) < 0.7 ? Vector (1, 0, 0) : Vector (0, 1, 0)), // (along its axis: any side is as good)
				a1 ((axis - u * dotp (axis, u)).unit ()), a2 (crossp (u, a1));
			// one way past it: on that side, its lowest point `lead` after the drop-out or as much as the fold and half the burn take
			auto past = [&](double side, double lead) {
				const Vector normal (a1 * std::cos (side) + a2 * std::sin (side));
				double aim = safe, more = 0.0; // (more: its planet's pull brings it there sooner)
				for (int r = 0; r < 20; r++) {
					double to;
					const double need = n.prep + half;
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
			// with its rotation rather than against it, then aslant: its planet may be in the way
			static const double SIDE[8] = { 0.0, Pi, 0.25 * Pi, -0.25 * Pi, 0.5 * Pi, -0.5 * Pi, 0.75 * Pi, -0.75 * Pi };
			bool ok = false;
			for (int i = 0; i < 16 && !ok; i++) {
				const int q = (first + i) % 16;
				if (q >= 8 && first < 8 && n.prep + half >= 600.0) continue; // (a long burn: its lead was 600 s and more as it is)
				if ((ok = past (SIDE[q % 8], q < 8 ? 600.0 : 0.0))) first = q;
			}
			if (!ok) return false;
			trip = Ahead (s, v0, w.body, w.target, ofs);
			if (!trip.ok) return false;
			const bool same = std::fabs (trip.time - time) < 0.2;
			time = trip.time;
			if (same) break;
		}
		lastFor = tgt, lastTime = time;
		p.time = trip.time, p.length = trip.length, p.top = trip.top;
		p.height = std::min (arr.burn.low, arr.burn.after) - R, p.passHeight = arr.pass.at.length () - R, p.toPass = arr.pass.t;
		p.burn = arr.dv.length (), p.match = arr.match;
		p.ofs = ofs, p.path = trip.path;
		p.course = warppath::Course (x0, w.body[w.target].pos + ofs, w.body);
		return true;
	}

	Plan Drive::Ask (const CelestialBody *tgt, const Needs &n) const
	{
		Plan p;
		p.target = tgt;
		if ((p.why = Refusal (tgt))) return p;
		if (!Solve (tgt, n, td.SimT0, vessel->GPos (), vessel->GVel (), p)) { p.why = "no safe approach"; return p; }
		// (again from where the turn will be done)
		const double turn = TurnTime (std::acos (std::clamp (dotp (mul (vessel->GRot (), Vector (0, 0, 1)), p.course), -1.0, 1.0)));
		Vector x, v;
		reltravel::Controller::BodyState (vessel, td.SimT0 + turn, x, v);
		if (!Solve (tgt, n, td.SimT0 + turn, x, v, p)) { p.why = "no safe approach"; return p; }
		p.time += turn;

		// the same from elsewhere on its orbit
		const CelestialBody *ref = vessel->ElRef ();
		const Vector r (vessel->GPos () - ref->GPos ()), w (vessel->GVel () - ref->GVel ());
		const double mu = Ggrav * ref->Mass (), e = 0.5 * w.length2 () - mu / r.length ();
		if (ref == ref->Root () || e >= 0.0) return p;
		const double a = -0.5 * mu / e, period = Pi2 * std::sqrt (a * a * a / mu);
		if (period > 60.0 * 86400.0) return p;
		const double mt = Ggrav * tgt->Mass (), rp = tgt->Size () + p.passHeight, rd = p.ofs.length ();
		const int N = 90;
		double best = 1e300, now = 0.0;
		for (int i = 0; i < N; i++) {
			const double t = td.SimT0 + turn + period * i / N;
			Vector tx, tv;
			reltravel::Controller::BodyState (vessel, t, x, v);
			reltravel::Controller::BodyState (tgt, t + p.time, tx, tv);
			// (the speed at the lowest point, also of an ellipse: the drop-out within a giant's pull)
			const double b = std::fabs (std::sqrt (std::max (0.0, (v - tv).length2 () + 2.0 * mt * (1.0 / rp - 1.0 / rd))) - (p.match ? 0.0 : std::sqrt (mt / rp))); // (slower than a circular orbit there: a burn forward)
			if (!i) now = b;
			if (b < best) best = b, p.bestIn = period * i / N;
		}
		p.bestBurn = best + p.burn - now;
		if (now - best < std::max (30.0, 0.02 * now)) p.bestIn = 0.0, p.bestBurn = p.burn;
		return p;
	}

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
			const World w (Around (target, td.SimT0));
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
		World w (Around (target, td.SimT0));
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
		const Arrival a = Arrive (vessel->GPos (), vessel->GVel (), 0.0, Pulls (target, td.SimT0), 0, Holds (target), { needs.accel, needs.exhaust }, longest);
		if (std::fabs (dotp (a.pass.at, a.pass.vel)) > 1e-3 * a.pass.at.length () * a.pass.vel.length ()) return false; // (none within that time)
		maneuver::Node n;
		const Burn c = Brake (vessel->GPos (), vessel->GVel (), 0.0, Pulls (target, td.SimT0), 0, a.mid, Vector (), Engine ()); // (the coast to there: UpdateBurn's axes)
		n.mjd = td.MJD0 + a.mid / 86400.0;
		n.dv = maneuver::FromGlobal (a.dv, c.at, c.vel);
		n.ref = target;
		vessel->ClearManeuverNodes ();
		vessel->AddManeuverNode (n);
		return true;
	}

	void CoastTo (const Vessel *v, const CelestialBody *b, double t, Vector &r, Vector &w)
	{
		const Burn c = Brake (v->GPos (), v->GVel (), 0.0, Pulls (b, td.SimT0), 0, t - td.SimT0, Vector (), Engine ());
		r = c.at, w = c.vel;
	}

} // namespace warpflight
