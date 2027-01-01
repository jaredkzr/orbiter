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
#include <sstream>

extern TimeData td;
extern PlanetarySystem *g_psys;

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
			q.radius = b->Size ();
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
		if (vessel->IsComponent ()) return "undock first";
		const CelestialBody *near_ = vessel->ElRef (), *sun = g_psys->nStar () ? g_psys->GetStar (0) : nullptr;
		if (!near_ || near_->Root () != sun || tgt->Root () != sun || g_psys->Origin ().length2 () > 0.0) return "in the Solar System only";
		if (tgt == sun || tgt->Type () != OBJTP_PLANET) return "planets and moons only";
		if (vessel->Relativistic () || vessel->GetRelDrive ().on) return "too fast";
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
		const double mu = Ggrav * tgt->Mass (), R = tgt->Size ();
		const double rp = R + PassHeight (R, AirTop (tgt));
		const World w (Around (tgt, t0));
		// the gravity of its planet and the Sun on the way down to it
		std::vector<Source> src;
		std::vector<double> radius;
		double t1 = t0;
		for (const CelestialBody *b = tgt; b; b = b->Primary ()) {
			src.push_back ({ Ggrav * b->Mass (), [b, &t1](double t) { Vector x, v; reltravel::Controller::BodyState (b, t1 + t, x, v); return x; } });
			radius.push_back (b->Size ());
			if (b == b->Root ()) break;
		}
		const std::vector<Source> alone (src.begin (), src.begin () + 1);
		warppath::State s;
		s.pos = x0;
		Trip trip;
		double time = 150.0, burn = 0.0;
		Vector ofs;
		Pass pass;
		const Vector spin (Spin (tgt));
		for (int k = 0; k < 4; k++) {
			t1 = t0 + time;
			Vector tx, tv;
			reltravel::Controller::BodyState (tgt, t1, tx, tv);
			const Vector rel (v0 - tv);
			double lead = std::max (600.0, n.prep + (n.accel > 0.0 ? 0.5 * burn / n.accel : 0.0));
			bool ok = false;
			for (int side = 0; side < 8 && !ok; side++) {
				// (its planet in the way: round the other side, then from nearer)
				double to;
				if (!DropPoint (rel, mu, rp, CLEAR * R, lead, side & 1 ? -spin : spin, ofs, to)) return false;
				const Pass want = Coast (tx + ofs, v0, 0.0, alone, 0, 1.5 * to + 100.0);
				const Vector u (rel.unit ());
				for (int i = 0; i < 20; i++) {
					pass = Coast (tx + ofs, v0, 0.0, src, 0, 1.5 * to + 100.0);
					Vector miss (pass.at - want.at);
					miss -= u * dotp (miss, u);
					if (miss.length () < 1e-3 * rp) break;
					ofs -= miss;
				}
				ok = std::fabs (pass.at.length () - rp) < 0.03 * rp;
				for (size_t i = 1; i < src.size () && ok; i++) for (double f = 0.0; f < 1.0 && ok; f += 0.02) {
					// (straight on, near enough, for whether the planet is there)
					const Vector x (tx + ofs + v0 * (f * pass.t));
					ok = x.dist (src[i].pos (f * pass.t)) > 1.05 * radius[i];
				}
				if (side & 1) lead *= 0.5;
			}
			if (!ok) return false;
			p.burn = burn = pass.vel.length () - std::sqrt (mu / pass.at.length ());
			trip = Ahead (s, v0, w.body, w.target, ofs);
			if (!trip.ok) return false;
			const bool same = std::fabs (trip.time - time) < 0.2;
			time = trip.time;
			if (same && k > 1) break;
		}
		p.time = trip.time, p.length = trip.length, p.top = trip.top;
		p.height = pass.at.length () - R, p.toPass = pass.t;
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
		const double mt = Ggrav * tgt->Mass (), rp = tgt->Size () + p.height, rd = p.ofs.length ();
		const int N = 90;
		double best = 1e300, now = 0.0;
		for (int i = 0; i < N; i++) {
			const double t = td.SimT0 + turn + period * i / N;
			Vector tx, tv;
			reltravel::Controller::BodyState (vessel, t, x, v);
			reltravel::Controller::BodyState (tgt, t + p.time, tx, tv);
			const double b = ArrivalBurn (std::sqrt (std::max (0.0, (v - tv).length2 () - 2.0 * mt / rd)), mt, rp);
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
		ofs = p.ofs, path = p.path;
		phase = TURN;
		LOGOUT ("Warp drive: %s to %s: %.0f s, arrival burn %.0f m/s at %.0f km", vessel->Name (), tgt->Name (), p.time, p.burn, p.height * 1e-3);
		Posted ();
		return nullptr;
	}

	void Drive::Drop ()
	{
		if (phase == IDLE) return;
		phase = IDLE, arrived = false;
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

	Vector Drive::DropOut () const { return target ? target->GPos () + ofs : Vector (); }

	bool Drive::Resolve ()
	{
		if (target) return true;
		target = dynamic_cast<const CelestialBody*> (g_psys->GetObj (name.c_str (), true));
		if (!target) { phase = IDLE; LOGOUT_WARN ("Warp drive: %s: no target %s", vessel->Name (), name.c_str ()); return false; }
		if (phase == CARRY) { // (read from a scenario: the way still ahead)
			const World w (Around (target, td.SimT0));
			state.pos = vessel->GPos ();
			const Trip t = Ahead (state, vel, w.body, w.target, ofs);
			total = state.t + t.time, path = t.path;
		}
		return true;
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
		turned += td.SimDT;
		Rotate (s1, td.SimDT);
		if (std::acos (std::clamp (dotp (mul (s1.R, Vector (0, 0, 1)), state.dir), -1.0, 1.0)) < ALIGNED && turned > 2.0) Go (s1);
	}

	void Drive::Go (StateVectors &s1)
	{
		Plan p;
		if (!Solve (target, needs, td.SimT1, s1.pos, s1.vel, p)) { Drop (); return; }
		vel = s1.vel, ofs = p.ofs, path = p.path, total = p.time;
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
			phase = IDLE, arrived = true;
			path.clear ();
			vessel->WarpReleased ();
			LOGOUT ("Warp drive: %s at %s, %.0f km from it", vessel->Name (), target->Name (), ofs.length () * 1e-3);
			Posted ();
		} else s1.pos = state.pos;
	}

	// ===================================================================

	void Drive::Write (std::ostream &o) const
	{
		if (phase == IDLE) return;
		std::string tn (target ? target->Name () : name);
		std::replace (tn.begin (), tn.end (), ' ', '_');
		const Vector &v = phase == CARRY ? vel : vessel->GVel ();
		o << "  WARP " << (int)phase << ' ' << tn << std::setprecision (15) << ' ' << state.t << ' ' << total << ' ' << ofs.x << ' ' << ofs.y << ' ' << ofs.z
			<< ' ' << v.x << ' ' << v.y << ' ' << v.z << ' ' << state.dir.x << ' ' << state.dir.y << ' ' << state.dir.z << ' ' << needs.prep << ' ' << needs.accel << std::endl;
	}

	void Drive::Read (const char *line)
	{
		std::istringstream is (line);
		int ph;
		std::string tn;
		Vector d;
		if (!(is >> ph >> tn >> state.t >> total >> ofs.x >> ofs.y >> ofs.z >> vel.x >> vel.y >> vel.z >> d.x >> d.y >> d.z >> needs.prep >> needs.accel)) return;
		if ((ph != TURN && ph != CARRY) || !(d.length () > 0.5)) return;
		std::replace (tn.begin (), tn.end (), '_', ' ');
		phase = (Phase)ph, name = tn, target = nullptr, state.dir = d.unit (), turned = 0.0;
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
		const CelestialBody *b = vessel->ElRef ();
		if (!b || b == b->Root () || phase != IDLE) return false;
		const double mu = Ggrav * b->Mass ();
		Vector r (vessel->GPos () - b->GPos ()), v (vessel->GVel () - b->GVel ());
		if (dotp (r, v) >= 0.0) return false;
		// (the time to the lowest point: where r v changes its sign)
		auto at = [&](double t, Vector &x, Vector &w) { return maneuver::Kepler (r, v, mu, t, x, w) && dotp (x, w) >= 0.0; };
		Vector x, w;
		double lo = 0.0, hi = 60.0;
		for (int i = 0; i < 30 && !at (hi, x, w); i++) lo = hi, hi *= 1.6;
		if (!at (hi, x, w)) return false;
		for (int i = 0; i < 60; i++) { const double m = 0.5 * (lo + hi); (at (m, x, w) ? hi : lo) = m; }
		maneuver::Node n;
		n.mjd = td.MJD0 + hi / 86400.0;
		n.dv = maneuver::FromGlobal (w.unit () * (std::sqrt (mu / x.length ()) - w.length ()), x, w);
		vessel->ClearManeuverNodes ();
		vessel->AddManeuverNode (n);
		return true;
	}

} // namespace warpflight
