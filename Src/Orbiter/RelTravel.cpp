// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Relativistic travel: the trip autopilot (see RelTravel.h)
// =======================================================================

#include "RelTravel.h"
#include "WarpFlight.h"
#include "BlackHole.h"
#include "Orbiter.h"
#include "Vessel.h"
#include "Celbody.h"
#include "Planet.h"
#include "Psys.h"
#include "Astro.h"
#include "Maneuver.h"
#include "Log.h"
#include "StarTargets.h"
#include "Star.h"
#include "MenuInfoBar.h"
#include <algorithm>
#include <cmath>

extern Orbiter *g_pOrbiter;
extern TimeData td;
extern PlanetarySystem *g_psys;
extern Vessel *g_focusobj;

using namespace relativity;

namespace reltravel {

	namespace {
		const double ALIGN_LIMIT = 2.0 * RAD;  // attitude error of full drive
		const double CUT_LIMIT = 10.0 * RAD;   // attitude error beyond which the drive is off
		const double EPS_TAU = 1e-4;           // [s] a burn shorter than this is done
		const int MAX_FAILS = 100;             // steps without a trip before giving up
		const double EVENT_FRAMES = 30.0;      // time warp lowered when a burn's end is fewer steps ahead
		const double REPLAN_FRAC = 0.01;       // first burn: solved again once this part of its remaining time passed
		const double REPLAN_ETA = 0.2;         // ... or this rapidity: near c the first small part lasts nearly the whole burn on board
		const double FIX_GAMMA = 100.0;        // the soonest arrival is held to as a set time up to this Lorentz factor
		const double ALIGN_REPLAN = 5.0;       // [s] turning to the departure: solved again after this
		const double RESTORE_FRAMES = 100.0;   // a ship-time warp lowered for an event raised back when the next is more steps ahead (x10)
		const double IDEAL_TURN_RATE = 5.0 * RAD; // [rad/s] turns without attitude thrusters
		const double HOLD_TURN_RATE = 30.0 * RAD; // [rad/s] holding (falling while it turns)
		const double MAX_RCS_STEP = 10.0;      // [s] longer steps on the vessel's clock: turns without attitude thrusters
		const double FLIP_COAST = 10.0;        // [s] coast planned between the burns (the drive reverses: no turn; a margin)
		const double REVERSE_HYST = 0.5;       // the drive's end changes when the other is this much nearer (cosine)
		const double FREEZE_FRAMES = 3.0;      // the guidance is held over the last steps
		const double DRIVE_MARGIN = 1.25;      // the guidance may ask this much more than the set acceleration
		const double LAT_MAX = 0.2;            // braking: sideways corrections at most this part of the deceleration
		const double LAT_FADE = 10.0;          // [s] braking: sideways corrections fade out to this time before the stop
		const double BRAKE_START = 0.995;      // braking starts when the stop asks this much of the drive
		const double HOLD_MIN = 1e-7;          // coasting: gravity cancelled above this part of the drive,
		const double HOLD_LEAD = 300.0;        // [s] until this long before the braking
		const double STOP_DIST = 10.0;         // [m] arrived when this close to the point,
		const double STOP_SPEED = 1.0;         // [m/s] and this slow relative to it
		const double REPLAN_MISS = 1000.0;     // [m] stopped farther from the arrival: a new approach
		const int MAX_REPLANS = 5;
		const double FINAL_U = 0.01;           // [c] braking slower than this: to the arrival state at a fixed time
		const double GRAD_SHARE = 0.01;        // the target's gravity changes over a step by at most this part of the drive
		const double HOLD_CATCH = 1e-3;        // (at rest by a star: stopped this part of the distance short, held and drawn there)
		const double REPLAN_BRAKE = 0.01;      // (braking at less than this part of the drive)
		const double BH_ARRIVE_R = 20.0;       // [M] arrival by a black hole: at least this far out,
		const double BH_HOVER_SHARE = 0.25;    // and where staying at rest takes at most this part of the drive
		const double HOLD_TIME = 10.0;         // [s] holding at rest: the position's correction time
		const double HOLD_TIME_STAR = 30.0;    // [s] (by a star)
		const double STOP_MORE = 2.0;          // [s] the last of the speed braked away after the planned stop: for at most this long
		const double TRIM_TIME = 2.0;          // [s] an orbit by a black hole trimmed to circular: the velocity's correction time,
		const double TRIM_TOL = 1e-5;          // until within this part of the orbital speed,
		const double TRIM_MAX = 120.0;         // [s] or for at most this long
		const double FINE_AIM = 5.0;           // [s] the last of the braking: aimed by the ideal drive (a degree off at 1000 g left a hundred m/s)
		const double RCS_WARP = 10.0;          // time warp beyond which the ideal drive turns the vessel
		const double REST_SPEED = 1.0;         // [m/s] braking to rest: at rest
		const double CLEAR_LOOK = 10.0;        // [s] waiting for a clear departure: looked ahead again after this
		const double WARP_NOTE = 1.0;          // [s] the time warp reported as held down for this long
		const double ORBIT_CLEAR = 50e3;       // [m] an orbit chosen for the pilot: this far above the ground and its mountains,
		const double ORBIT_AIR = 1e-11;        // [kg/m^3] in air no denser than this,
		const double ORBIT_HILL = 1.0 / 3.0;   // and within this part of the body's Hill sphere
		const double HOLD_CATCH_UP = 4.0;      // (by a planet: pushed back up with at most this many times its weight)
		const double HOLD_MIN_CORR = 0.05;     // [m/s^2] (by a body of little gravity: corrections up to this)

		/// Arrival later than the soonest (T0 from now) by this, for a coast
		/// of FLIP_COAST between the burns: the coast grows as sqrt (2 T0 dT)
		double FlipMargin (double T0)
		{
			return std::clamp (FLIP_COAST * FLIP_COAST / (2.0 * std::max (T0, 1.0)), 0.5, FLIP_COAST);
		}

		/// A coast worth telling of (else the drive just reverses)
		bool LongCoast (const Trip &t)
		{
			double dtau = t.burns.size () > 1 ? t.burns[1].tau0 - t.burns[0].dtau : 0.0;
			return dtau > std::max (60.0, 0.03 * t.tauArrive);
		}

		/// Whether a straight burn from x along dir keeps clear of the bodies:
		/// it passes none closer than it is now, or than its radius and a
		/// margin (from a low orbit: the path must lead outwards). The trip's
		/// target aside (the arrival keeps clear of it).
		/// only: that body alone, where it is at simulation time t.
		bool ClearPath (const Vector &x, const Vector &dir, const Body *target, const Body *&blocker, const Body *only = nullptr, double t = 0.0)
		{
			for (size_t i = 0; i < g_psys->nGrav(); i++) {
				const CelestialBody *b = g_psys->GetGravObj ((int)i);
				if (b == target || (only && b != only)) continue;
				Vector bp (b->GPos()), bv;
				if (only) Controller::BodyState (b, t, bp, bv);
				Vector rel (x - bp);
				double s = -dotp (rel, dir);
				if (s <= 0.0) continue; // (heading away)
				double d = (rel + dir * s).length();
				double R = b->Size(), rc = R + std::max (200e3, 0.05 * R);
				if (d < std::min (rel.length(), rc)) { blocker = b; return false; }
			}
			return true;
		}
	}

	const char *PhaseName (int phase)
	{
		static const char *name[] = { "Idle", "Aligning", "Accelerating", "Coasting", "Decelerating", "Arrived", "No trip", "Holding" };
		return phase >= 0 && phase <= PH_HOLD ? name[phase] : "-";
	}

	Controller::Controller (Vessel *v): vessel (v) {}

	void Controller::BodyState (const Body *b, double t, Vector &x, Vector &v)
	{
		x = b->GPos(), v = b->GVel();
		double dt = t - td.SimT0;
		if (dt == 0.0) return;
		const Vessel *vs = dynamic_cast<const Vessel*> (b);
		const CelestialBody *p = b->ElRef();
		if ((vs && vs->Relativistic()) || !p || p == b) { x += v * dt; return; }
		Vector r0 (x - p->GPos()), v0 (v - p->GVel()), r, vv;
		double mu = Ggrav * (p->Mass() + (vs ? 0.0 : b->Mass()));
		if (!maneuver::Kepler (r0, v0, mu, dt, r, vv)) r = r0 + v0 * dt, vv = v0;
		Vector px, pv;
		BodyState (p, t, px, pv);
		x = px + r, v = pv + vv;
	}

	bool Controller::Resolve ()
	{
		if (!settings.target && settings.star < 0 && !settings.targetName.empty()) {
			const std::string &n = settings.targetName;
			if (!n.compare (0, 5, "star:")) {
				settings.star = startargets::Get ().Find (n.c_str() + 5);
				if (const Star *b = StarBody (settings.star)) settings.target = b, settings.star = -1; // (saved before it was a body)
			}
			else {
				settings.target = g_psys->GetObj (n.c_str(), true);
				if (!settings.target) { // (saved with '_' for ' ')
					std::string s (n);
					std::replace (s.begin (), s.end (), '_', ' ');
					settings.target = g_psys->GetObj (s.c_str (), true);
				}
			}
			if (HasTarget ()) settings.targetName.clear();
		}
		if (settings.star >= 0) return settings.star < (int)startargets::Get ().Stars ().size ();
		return settings.target && settings.target != vessel;
	}

	std::string Controller::TargetName () const
	{
		if (settings.star >= 0 && settings.star < (int)startargets::Get ().Stars ().size ())
			return startargets::Get ().Stars ()[settings.star].name;
		return settings.target ? settings.target->Name () : settings.targetName;
	}

	std::string Controller::DisplayName (const Body *b)
	{
		if (!b) return "";
		for (size_t k = 0; g_psys && k < g_psys->nStar (); k++) {
			const Star *st = g_psys->GetStar ((int)k);
			if (st != b) continue;
			int i = st->CatalogueIndex ();
			const auto &cat = startargets::Get ().Stars ();
			if (i >= 0 && i < (int)cat.size ()) return cat[i].name;
		}
		return b->Name ();
	}

	std::string Controller::SystemName (const CelestialBody *b)
	{
		const CelestialBody *s = b ? b->System () : nullptr;
		if (!s || s == g_psys->GetStar (0)) return "Solar System";
		const Star *st = dynamic_cast<const Star*> (s);
		return st && !st->SystemName ().empty () ? st->SystemName () : DisplayName (s) + " system";
	}

	std::string Controller::DisplayName () const
	{
		return settings.star < 0 && settings.target ? DisplayName (settings.target) : TargetName ();
	}

	void Controller::TargetState (double t, Vector &x, Vector &v) const
	{
		if (settings.star >= 0) startargets::Get ().State (settings.star, t, x, v);
		else if (settings.target) BodyState (settings.target, t, x, v);
		else x = v = Vector ();
	}

	void Controller::SetTarget (const Body *b)
	{
		settings.target = b, settings.star = -1, settings.targetName.clear ();
		if (settings.altitude > 1e12) settings.altitude = 1e6; // (from a star's distance)
		if (b && b->Type () == OBJTP_STAR) { // (a star's default distance; the Sun, of no catalogue: 1 AU)
			const Star *st = (const Star*)b;
			settings.altitude = std::max ((st->CatalogueIndex () >= 0 ? startargets::Get ().ArrivalDistance (st->CatalogueIndex ()) : AU) - b->Size (), b->Size ());
		}
		if (b && b->Type () == OBJTP_BLACKHOLE) {
			// (where the drive can hold the vessel: Newton's GM/r^2, a share of
			// the drive's acceleration; out of the strongest field)
			const kerr::Hole &K = ((const BlackHole*)b)->Kerr ();
			double r = std::max (BH_ARRIVE_R * K.M, std::sqrt (Ggrav * b->Mass () / (BH_HOVER_SHARE * settings.accel)));
			settings.altitude = r - b->Size ();
		}
	}

	void Controller::ArrivalDefaults (const Body *b, int &arrival, double &altitude)
	{
		arrival = ARRIVE_REST;
		if (!b) return;
		if (b->Type () != OBJTP_PLANET) {
			if (b->Type () != OBJTP_STAR && b->Type () != OBJTP_BLACKHOLE) altitude = 1e6; // (a vessel)
			return;
		}
		const Planet *p = (const Planet*)b;
		const double R = p->Size ();
		// (out of the air: where it is as thin as the Earth's some 350 km up)
		double air = 0.0;
		ATMPARAM prm;
		if (p->AtmParams ())
			for (air = 50e3; air < p->AtmAltLimit () && p->GetAtmParam (air, 0.0, 0.0, &prm) && prm.rho > ORBIT_AIR; air *= 1.05);
		double alt = std::max ({ 0.05 * R, ORBIT_CLEAR, air, p->MaxElevation () + ORBIT_CLEAR });
		const double step = 0.5 * std::pow (10.0, std::floor (std::log10 (alt)));
		altitude = std::ceil (alt / step - 1e-9) * step;
		// (room for an orbit: well within where the body's own gravity rules)
		double room = 1e300;
		if (const CelestialBody *c = p->ElRef (); c && c != p && c->Mass () > 0.0)
			room = ORBIT_HILL * (p->GPos () - c->GPos ()).length () * std::cbrt (p->Mass () / (3.0 * c->Mass ()));
		if (R + altitude < room) arrival = ARRIVE_ORBIT;
	}

	void Controller::ChooseTarget (const Body *b)
	{
		if (b && b == settings.target && settings.star < 0) return;
		SetTarget (b);
		ArrivalDefaults (b, settings.arrival, settings.altitude);
	}

	void Controller::ChooseStar (int i)
	{
		if (const Star *b = StarBody (i)) { ChooseTarget (b); return; }
		if (i >= 0 && i == settings.star) return;
		SetStar (i);
		settings.arrival = ARRIVE_REST;
	}

	const Body *Controller::Home ()
	{
		return g_psys ? g_psys->GetPlanet ("Earth", true) : nullptr;
	}

	Vector Controller::Gravity (const Vector &x, const Vector &v) const
	{
		if (const BlackHole *bh = vessel->StrongFieldHole ())
			return bh->FreeAccel (x - bh->GPos (), v - bh->GVel ());
		return g_psys->Gacc (x, vessel);
	}

	Vector Controller::FallOf (const Body *b) const
	{
		if (const BlackHole *bh = vessel->StrongFieldHole (); bh && b != (const Body*)bh)
			return bh->FreeAccel (b->GPos () - bh->GPos (), b->GVel () - bh->GVel ());
		return g_psys->Gacc (b->GPos (), b);
	}

	void Controller::Trim ()
	{
		// the velocity of the circular orbit through where the vessel is (in
		// the equatorial plane: Kerr's), the difference taken out over
		// TRIM_TIME; done when close enough
		const BlackHole *bh = vessel->StrongFieldHole ();
		Vector rp, rv, vc;
		char buf[128];
		snprintf (buf, sizeof (buf), "Arrived at %s", DisplayName ().c_str());
		if (bh) rp = vessel->GPos () - bh->GPos (), rv = vessel->GVel () - bh->GVel ();
		if (!bh || !bh->CircularVelocity (rp, vc)) { trimming = false; Stop (PH_ARRIVED, buf); return; }
		Vector dv (vc - rv);
		if (dv.length () < TRIM_TOL * vc.length () || td.SimT0 - trimStart > TRIM_MAX) {
			trimming = false;
			Stop (PH_ARRIVED, buf);
			return;
		}
		Vector alpha (dv / std::max (TRIM_TIME, td.SimDT));
		double amax = std::min (DRIVE_MARGIN * settings.accel, Vessel::RELDRIVE_MAX_ACCEL);
		if (alpha.length () > amax) alpha *= amax / alpha.length ();
		attErr = Point (alpha.unit ());
		Drive (alpha, td.SimT1 + 1.0);
		phase = PH_BURN2;
		message = "Trimming the orbit";
	}

	bool Controller::FallsIn () const
	{
		const CelestialBody *b = vessel->ElRef ();
		if (!b || b->Type () != OBJTP_PLANET || vessel->GroundContact ()) return false;
		Vector r (vessel->GPos () - b->GPos ()), v (vessel->GVel () - b->GVel ());
		const double mu = Ggrav * b->Mass (), d = r.length (), h2 = crossp (r, v).length2 ();
		if (d < b->Size ()) return false;
		const double en = 0.5 * v.length2 () - mu / d;
		if (en >= 0.0 && dotp (r, v) > 0.0) return false; // (leaving)
		const double e = std::sqrt (std::max (0.0, 1.0 + 2.0 * en * h2 / (mu * mu)));
		return h2 / (mu * (1.0 + e)) < b->Size ();
	}

	void Controller::Hold (const Body *by)
	{
		// at rest relative to the hole, at the arrival point: the drive's
		// acceleration of an observer at rest there, and corrections back to
		// the point (critically damped over HOLD_TIME); by a star: against
		// its gravity (Newton's); by a planet or a star: with it, as it falls
		// about its primary or its companion
		const BlackHole *field = vessel->StrongFieldHole ();
		const Body *tb = by ? by : settings.target;
		if (field && (!tb || tb->Type () != OBJTP_STAR)) tb = field;
		const BlackHole *bh = tb == (const Body*)field ? field : nullptr; // (by a star near a hole: with the star, as it falls about it)
		if (!tb || vessel->InsideHorizon ()) { Stop (PH_FAILED, "Can't hold position"); return; }
		Vector rp (vessel->GPos () - tb->GPos ()), rv (vessel->GVel () - tb->GVel ());
		if (!holdSet) holdPos = rp, holdSet = true;
		Vector hover;
		if (!bh) hover = -Gravity (vessel->GPos (), vessel->GVel ());
		else if (!bh->HoverAccel (rp, hover)) { Stop (PH_FAILED, "Can't hold position: within the ergosphere"); return; }
		// (by a star the hover is weak, the corrections would swing the
		// thrust about faster than the vessel turns: gentler, and at most
		// half the hover, the thrust within 30 deg of it)
		const bool planet = tb->Type () == OBJTP_PLANET;
		if (!bh) hover += FallOf (tb);
		double w = 2.0 / (bh || planet ? HOLD_TIME : HOLD_TIME_STAR);
		if (!bh) w = std::min (w, 0.25 / std::max (td.SimDT, 1e-9)); // (steady over a time warp's steps)
		Vector corr ((holdPos - rp) * (w * w) - rv * (2.0 * w));
		if (!bh) {
			// (towards the point at a speed it can stop from with the
			// correction available: sqrt (2 a d), else w d, then matched)
			double cmax = std::max (0.5 * hover.length (), HOLD_MIN_CORR);
			Vector dp (holdPos - rp);
			double d = dp.length ();
			Vector vd (d > 0.0 ? dp * (std::min (w * d, std::sqrt (cmax * d)) / d) : Vector ());
			corr = (vd - rv) * (2.0 * w);
			if (planet && hover.length () > 0.0) { // (up as hard as it takes: it fell while it turned)
				const Vector up (hover.unit ());
				const double c = std::clamp (dotp (corr, up), -cmax, HOLD_CATCH_UP * hover.length ());
				Vector side (corr - up * dotp (corr, up));
				if (side.length () > cmax) side *= cmax / side.length ();
				corr = up * c + side;
			} else if (corr.length () > cmax) corr *= cmax / corr.length ();
		}
		Vector alpha (hover + corr);
		attErr = Point (alpha.unit ());
		Drive (alpha, td.SimT1 + 1.0);
		char buf[128];
		snprintf (buf, sizeof (buf), "Holding at rest by %s: %.3g g", DisplayName (tb).c_str (), alpha.length () / G0);
		message = buf;
	}

	void Controller::SetStar (int i)
	{
		// a star of the world (Config/Systems): the body (its own place, a
		// binary's member's; an orbit about it), at the star's default distance
		if (const Star *b = StarBody (i)) {
			SetTarget (b);
			settings.altitude = std::max (startargets::Get ().ArrivalDistance (i) - b->Size (), b->Size ());
			return;
		}
		settings.target = nullptr, settings.star = i, settings.targetName.clear ();
		if (i >= 0) settings.altitude = startargets::Get ().ArrivalDistance (i);
		if (settings.arrival == ARRIVE_ORBIT) settings.arrival = ARRIVE_REST; // (a point: no orbit)
	}

	const Star *Controller::StarBody (int i)
	{
		for (size_t k = 0; i >= 0 && g_psys && k < g_psys->nStar (); k++)
			if (g_psys->GetStar ((int)k)->CatalogueIndex () == i) return g_psys->GetStar ((int)k);
		return nullptr;
	}

	bool Controller::Solve (Plan &p, double tArr, const Plan *warm)
	{
		p = Plan ();
		p.planned = td.SimT0;
		if (!Resolve ()) return false;
		const Body *tg = settings.target;
		const int star = settings.star;
		relativity::State &s = p.spec.start;
		s.t = td.SimT0, s.tau = 0.0;
		s.x = vessel->GPos(), s.u = vessel->ProperVel ();
		p.spec.accel = settings.accel;
		p.spec.mode = settings.arrival == ARRIVE_FLYBY ? TRIP_FLYBY : TRIP_RENDEZVOUS;
		p.spec.tArrive = tArr;
		// (warm start: the last step's plan, the proper time since)
		if (warm && warm->ok) {
			p.spec.warm = &warm->trip;
			p.spec.warmElapsed = (td.SimT0 - warm->planned) / GammaOfU (warm->spec.start.u);
		}

		// arrival: on the side the vessel comes from, at the altitude (a
		// flyby: beside the target, across the approach)
		Vector tx, tv;
		TargetState (td.SimT0, tx, tv);
		Vector a (vessel->GPos() - tx);
		a = a.length() > 1.0 ? a.unit() : Vector (1, 0, 0);
		if (settings.arrival == ARRIVE_FLYBY) {
			Vector n (crossp (a, Vector (0, 1, 0)));
			if (n.length() < 1e-3) n = crossp (a, Vector (1, 0, 0));
			a = n.unit();
		}
		double r = (tg ? tg->Size() : 0.0) + settings.altitude; // (a star: from its centre)
		const CelestialBody *cb = dynamic_cast<const CelestialBody*> (tg);
		bool orbit = settings.arrival == ARRIVE_ORBIT && cb && cb->Mass() > 0.0;
		Vector vorb;
		if (orbit && cb->Type() == OBJTP_BLACKHOLE) {
			// a black hole: in its equatorial plane (circular orbits are
			// there), prograde, at Kerr's orbital speed
			const BlackHole *bh = (const BlackHole*)cb;
			Vector ax (bh->SpinAxis()), q (a - ax * dotp (a, ax));
			a = q.length() > 1e-3 ? q.unit() : crossp (ax, Vector (1, 0, 0)).length() > 1e-3 ? crossp (ax, Vector (1, 0, 0)).unit() : Vector (1, 0, 0);
			if (!bh->CircularVelocity (a * r, vorb)) orbit = false;
		} else if (orbit) {
			// circular, about the rotation axis (equatorial when arriving over the equator)
			Vector t (crossp (cb->RotAxis(), a));
			if (t.length() < 1e-3) t = crossp (Vector (0, 1, 0), a);
			if (t.length() < 1e-3) t = crossp (Vector (1, 0, 0), a);
			vorb = t.unit() * std::sqrt (Ggrav * cb->Mass() / r);
		}
		p.spec.target = [tg, star, a, r, orbit, vorb](double t, Vector &x, Vector &v) {
			if (star >= 0) startargets::Get ().State (star, t, x, v);
			else BodyState (tg, t, x, v);
			x += a * r;
			if (orbit) v += vorb;
		};
		p.trip = SolveTrip (p.spec);
		p.ok = p.trip.ok;
		return p.ok;
	}

	bool Controller::Remaining (double &tSolar, double &tShip) const
	{
		double now = td.SimT0;
		if (Engaged () && guided) {
			if (settings.arrival == ARRIVE_FLYBY) {
				tSolar = tArrive - now;
				tShip = tSolar / GammaOfU (vessel->ProperVel ());
				return true;
			}
			// (coasting, then braking at a from proper speed u: u/a, on board (c/a) asinh (u/c))
			double coast = phase == PH_BURN2 ? 0.0 : std::max (0.0, tArrive - now - tStop);
			double a = std::max (aBrake, 1e-9);
			tSolar = coast + tStop;
			tShip = coast / std::sqrt (1.0 + uRel * uRel / (C * C)) + C / a * std::asinh (uRel / C);
			return true;
		}
		const Plan &p = Engaged () ? cur : preview;
		if (!p.ok) return false;
		tSolar = p.trip.tArrive - now;
		tShip = p.trip.tauArrive - (now - p.planned) / GammaOfU (p.spec.start.u);
		return true;
	}

	const Plan &Controller::Preview ()
	{
		ClearStale ();
		previewT = td.UiT0;
		previewKey = Key (settings.fastest ? 0.0 : settings.tripTime);
		soonest = 0.0;
		problem = PROB_NONE;
		if (!Solve (preview, settings.fastest ? 0.0 : td.SimT0 + settings.tripTime)) {
			problem = Resolve () ? PROB_TRIP : PROB_TARGET;
			Plan p;
			if (problem == PROB_TRIP && !settings.fastest && Solve (p, 0.0)) {
				soonest = p.trip.tArrive - td.SimT0;
				if (settings.tripTime < soonest * 1.001) problem = PROB_TIME;
			}
		}
		if (problem != PROB_TARGET && (vessel->SuperStruct () || vessel->isAttached ())) problem = PROB_DOCKED;
		return preview;
	}

	const Plan &Controller::RecentPreview (double maxAge)
	{
		// (other settings: at once)
		bool same = previewKey == Key (settings.fastest ? 0.0 : settings.tripTime);
		return !same || td.UiT0 - previewT > maxAge || td.UiT0 < previewT ? Preview () : preview;
	}

	void Controller::Reset ()
	{
		if (Engaged ()) return;
		phase = PH_IDLE;
		message.clear ();
		alert = false;
		flown = Profile ();
	}

	void Controller::ClearStale ()
	{
		if (Engaged () || (message.empty () && phase == PH_IDLE)) return;
		PlanKey k = Key (settings.fastest ? 0.0 : settings.tripTime);
		if (!(k == endKey)) Reset ();
	}

	double Controller::ShipClock () const
	{
		return td.SimT0 + vessel->ClockOffset ();
	}

	Profile Controller::GetProfile () const
	{
		if (flown.ok) return flown;
		const Plan &p = Engaged () ? cur : preview;
		Profile f;
		if (!(f.ok = p.ok)) return f;
		f.t0 = p.planned, f.tau0 = ShipClock () - (td.SimT0 - p.planned) / GammaOfU (p.spec.start.u);
		f.time = p.trip.tArrive - p.planned, f.ship = p.trip.tauArrive;
		f.burnEnd = p.trip.burns[0].dtau;
		f.brake = p.trip.burns.size () > 1 ? p.trip.burns[1].tau0 : f.ship;
		f.vmax = p.trip.vmax, f.gammaMax = p.trip.gammaMax, f.properDv = p.trip.properDv;
		return f;
	}

	double Controller::Progress (const Profile &p, double &total) const
	{
		total = p.ship;
		if (phase == PH_ARRIVED || phase == PH_HOLD) return total;
		if (!flown.ok || !Engaged ()) return 0.0;
		double e = std::max (0.0, ShipClock () - p.tau0), ts, tt;
		if (phase == PH_BURN1) e = std::min (e, p.burnEnd);
		else if (phase == PH_COAST) e = std::clamp (e, p.burnEnd, std::max (p.burnEnd, p.brake));
		else if (phase == PH_BURN2 && Remaining (ts, tt)) e = std::clamp (total - tt, std::min (p.brake, total), total);
		return std::min (e, total);
	}

	bool Controller::Next (const char *&what, double &t, double &ship) const
	{
		if (!Engaged () || phase == PH_HOLD) return false;
		double now = td.SimT0, gam = GammaOfU (vessel->ProperVel ()), ts, tt;
		if (resting) {
			what = "At rest in", t = tStop, ship = C / std::max (aBrake, 1e-9) * std::asinh (uRel / C);
			return true;
		}
		if (phase == PH_ALIGN) {
			if (clearAt <= now) return false;
			what = "Departure in", t = clearAt - now, ship = t / gam;
			return true;
		}
		if (trimming || !Remaining (ts, tt)) return false;
		if (phase == PH_BURN1) {
			if (!cur.ok) return false;
			bool two = cur.trip.burns.size () > 1;
			what = two && !LongCoast (cur.trip) ? "Drive reverses in" : "Coasting in";
			t = curBurnEnd - now;
			ship = cur.trip.burns[0].dtau - (now - cur.planned) / GammaOfU (cur.spec.start.u);
			// (the plan's age counted at its start's speed: near enough, it is
			// solved again every hundredth of the burn)
			t = std::max (t, 0.0), ship = std::max (ship, 0.0);
			return true;
		}
		if (phase == PH_COAST && settings.arrival != ARRIVE_FLYBY) {
			what = "Braking in", t = std::max (0.0, tArrive - now - tStop), ship = t / gam;
			return true;
		}
		what = settings.arrival == ARRIVE_FLYBY ? "Passing in" : "Arrival in", t = ts, ship = tt;
		return true;
	}

	bool Controller::GetWay (Way &w) const
	{
		w = Way ();
		if (!HasTarget () || resting) return false;
		const Vector x (vessel->GPos ());
		double now = td.SimT0;
		if (Engaged () && guided) {
			double ts, tt;
			if (!arrival || !Remaining (ts, tt)) return false;
			Vector v;
			arrival (now + ts, w.arrive, v);
			if (phase == PH_COAST && settings.arrival != ARRIVE_FLYBY)
				w.hasBrake = true, w.brake = x + vessel->GVel () * std::max (0.0, tArrive - now - tStop);
			// (straight: the burns are along the way but for their first and last moments)
			const int n = 200;
			for (int i = 0; i <= n; i++) {
				double f = (double)i / n;
				f = f < 0.5 ? 0.5 * std::pow (2.0 * f, 6.0) : 1.0 - 0.5 * std::pow (2.0 * (1.0 - f), 6.0);
				w.path.push_back (x + (w.arrive - x) * f);
			}
			return true;
		}
		const Plan &p = Engaged () ? cur : preview;
		if (!p.ok || phase == PH_ARRIVED || phase == PH_HOLD) return false;
		// (positions relative to where the plan has the vessel now: the
		// global frame's origin may have moved since)
		double e = std::max (0.0, now - p.planned) / GammaOfU (p.spec.start.u), T = p.trip.tauArrive;
		Vector o (x - TripState (p.spec, p.trip, e).x);
		// (sideways motion counts at low speed only: else straight)
		if (p.trip.gammaMax > 1.5) {
			w.arrive = o + TripState (p.spec, p.trip, T).x;
			for (int i = 0; i <= 200; i++) {
				double f = i / 200.0;
				f = f < 0.5 ? 0.5 * std::pow (2.0 * f, 6.0) : 1.0 - 0.5 * std::pow (2.0 * (1.0 - f), 6.0);
				w.path.push_back (x + (w.arrive - x) * f);
			}
		}
		const int n = 120;
		for (int i = 0; i <= n && p.trip.gammaMax <= 1.5; i++) {
			double f = (double)i / n;
			f = f < 0.5 ? 0.5 * std::pow (2.0 * f, 3.0) : 1.0 - 0.5 * std::pow (2.0 * (1.0 - f), 3.0);
			w.path.push_back (o + TripState (p.spec, p.trip, e + std::max (0.0, T - e) * f).x);
		}
		w.arrive = w.path.back ();
		const auto &b = p.trip.burns;
		if (b[0].dtau > e) w.hasTurn = true, w.turn = o + TripState (p.spec, p.trip, b[0].dtau).x;
		if (b.size () > 1 && LongCoast (p.trip)) w.hasBrake = true, w.brake = o + TripState (p.spec, p.trip, b[1].tau0).x;
		return true;
	}

	bool Controller::Engage (bool on)
	{
		if (!on) {
			if (Engaged ()) Stop (PH_IDLE, "Disengaged");
			return true;
		}
		// (a set time that can't be made, a stack: refused, and said why)
		Preview ();
		auto refuse = [&](const std::string &msg) {
			message = msg, alert = true;
			endKey = Key (settings.fastest ? 0.0 : settings.tripTime);
			return false;
		};
		if (vessel->WarpIf () && vessel->WarpIf ()->Now () != warpflight::IDLE) return refuse ("Warp drive engaged");
		if (problem == PROB_TARGET) return refuse ("No target");
		if (problem == PROB_DOCKED) return refuse ("Docked or attached: undock first");
		if (problem == PROB_TIME) return refuse ("Trip time too short");
		if (Engaged ()) vessel->SetRelDrive (settings.accel, false);
		flown = Profile ();
		resting = late = alert = false;
		clearAt = -1.0, clearCheck = -1e10;
		vessel->SetRelDrive (settings.accel, false);
		for (int i = NAVMODE_KILLROT; i <= NAVMODE_HOLDATT; i++)
			if (i != NAVMODE_HOLDALT) vessel->ClrNavMode (i);
		tArrive = settings.fastest ? 0.0 : td.SimT0 + settings.tripTime;
		phase = PH_ALIGN;
		aligned = guided = stopped = trimming = holdSet = hovering = false;
		fails = replans = 0;
		cur = Plan (), nextTry = 0.0, attErr = Pi;
		tFinal = 0.0;
		message = "Engaged";
		LOGOUT ("Relativistic travel: %s to %s, %.4g g, %s", vessel->Name(), TargetName ().c_str(),
			settings.accel / G0, settings.fastest ? "as soon as possible" : "at a set time");
		return true;
	}

	void Controller::Abort (const char *msg)
	{
		if (Engaged ()) Stop (PH_FAILED, msg);
	}

	void Controller::CountDrive ()
	{
		// (the drive as set for the last step, over it on the vessel's clock;
		// cut off within it: to there)
		const Vessel::RelDrive &d = vessel->GetRelDrive ();
		if (!flown.ok || !d.on) return;
		double dt = d.until > 0.0 ? std::clamp (d.until - (td.SimT0 - td.SimDT0), 0.0, td.SimDT0) : td.SimDT0;
		flown.used += fabs (d.accel) * dt / GammaOfU (vessel->ProperVel ());
	}

	void Controller::EndWarp ()
	{
		if (vessel != g_focusobj) return;
		if (g_pOrbiter->ShipWarp () > 0.0) g_pOrbiter->SetShipWarp (0.0);
		if (td.Warp () > 1.0) g_pOrbiter->SetWarpFactor (1.0);
		warpRestore = warpLastSet = 0.0;
	}

	bool Controller::BringToRest ()
	{
		Resolve ();
		const Body *b = settings.target ? settings.target : settings.star < 0 ? vessel->ElRef () : nullptr;
		const bool warp = vessel->WarpIf () && vessel->WarpIf ()->Now () != warpflight::IDLE;
		if (warp || vessel->SuperStruct () || vessel->isAttached ()) {
			message = warp ? "Warp drive engaged" : "Docked or attached: undock first", alert = true;
			endKey = Key (settings.fastest ? 0.0 : settings.tripTime);
			return false;
		}
		if ((!b && settings.star < 0) || vessel->StrongFieldHole ()) return false;
		for (int i = NAVMODE_KILLROT; i <= NAVMODE_HOLDATT; i++)
			if (i != NAVMODE_HOLDALT) vessel->ClrNavMode (i);
		vessel->SetRelDrive (settings.accel, false);
		restBody = b;
		resting = true, aligned = guided = stopped = trimming = holdSet = false, alert = false;
		flown = Profile ();
		cur = Plan ();
		attErr = Pi, tArrive = 0.0;
		tStop = uRel = aBrake = 0.0;
		phase = PH_BURN2;
		message = "Braking to rest";
		LOGOUT ("Relativistic travel: %s braking to rest relative to %s", vessel->Name (), b ? b->Name () : TargetName ().c_str ());
		return true;
	}

	void Controller::Rest ()
	{
		// against the velocity relative to the body, gravity cancelled; the
		// last steps at what stops the vessel within the step
		Vector xb, vb;
		if (restBody) BodyState (restBody, td.SimT0, xb, vb);
		else TargetState (td.SimT0, xb, vb);
		if (vessel->StrongFieldHole ()) { Stop (PH_FAILED, "Can't brake to rest by a black hole"); return; }
		Vector u (RelativeU (vb, vessel->ProperVel ()));
		double us = u.length ();
		if (us < REST_SPEED) {
			std::string msg = "At rest relative to " + (restBody ? DisplayName (restBody) : DisplayName ());
			Stop (PH_IDLE, msg.c_str ());
			return;
		}
		double a = settings.accel, dtau = td.SimDT / GammaOfU (vessel->ProperVel ());
		a = std::min (a, us / std::max (dtau, 1e-9));
		uRel = us, aBrake = a, tStop = us / a;
		Vector alpha (u * (-a / us) - Gravity (vessel->GPos (), vessel->GVel ()));
		attErr = Point (alpha.unit ());
		Drive (alpha, td.SimT1 + 1.0);
		phase = PH_BURN2;
		LimitWarp (td.SimT0 + us / settings.accel);
	}

	double Controller::ClearDeparture (const Vector &dir) const
	{
		// the vessel's orbit followed for up to one revolution, the way out
		// along dir (which hardly turns in that time) checked against the
		// body it is about
		const CelestialBody *b = vessel->ElRef ();
		if (!b || b == settings.target || vessel->GroundContact ()) return -1.0;
		Vector r (vessel->GPos () - b->GPos ()), v (vessel->GVel () - b->GVel ());
		double mu = Ggrav * b->Mass (), en = 0.5 * v.length2 () - mu / r.length ();
		if (en >= 0.0) return -1.0;
		double sma = -mu / (2.0 * en), T = 2.0 * Pi * std::sqrt (sma * sma * sma / mu);
		const int n = 180;
		for (int i = 1; i <= n; i++) {
			double dt = T * i / n;
			Vector x, vx;
			BodyState (vessel, td.SimT0 + dt, x, vx);
			const Body *blocker = nullptr;
			if (ClearPath (x, dir, settings.target, blocker, b, td.SimT0 + dt)) return dt;
		}
		return -1.0;
	}

	bool Controller::WarpLimited () const
	{
		return Engaged () && td.UiT0 - limitT < WARP_NOTE;
	}

	void Controller::Stop (int ph, const char *msg)
	{
		vessel->SetRelDrive (settings.accel, false);
		phase = ph;
		if (ph == PH_ARRIVED) arrivals++;
		message = msg;
		alert = ph == PH_FAILED;
		resting = trimming = false;
		restBody = nullptr;
		endKey = Key (settings.fastest ? 0.0 : settings.tripTime);
		if (ph == PH_ARRIVED && flown.ok) flown.time = td.SimT0 - flown.t0, flown.ship = ShipClock () - flown.tau0;
		else if (ph != PH_ARRIVED) flown = Profile ();
		EndWarp ();
		LOGOUT ("Relativistic travel: %s %s", vessel->Name(), msg);
		if (vessel == g_focusobj)
			flightevent::Post (ph == PH_ARRIVED ? flightevent::SUCCESS : ph == PH_FAILED ? flightevent::WARNING : flightevent::INFO,
				ph == PH_ARRIVED ? msg : "Relativistic travel", ph == PH_ARRIVED ? nullptr : msg);
	}

	double Controller::Point (const Vector &dir)
	{
		if (!std::isfinite (dir.x + dir.y + dir.z) || dir.length() < 0.5) {
			LOGOUT_WARN ("Relativistic travel: no direction to point at (phase %d)", phase);
			return attErr;
		}
		// (the drive pushes either way along z: the end nearer the direction,
		// kept unless the other is much nearer, so a reversal needs no turn)
		pushDir = dir;
		Vector zg (mul (vessel->GRot(), Vector (0, 0, 1)));
		double cz = dotp (zg, dir);
		if (cz < -REVERSE_HYST) driveSign = -1.0;
		else if (cz > REVERSE_HYST) driveSign = 1.0;
		// (-z towards dir: +z away from it; attitude thrusters if they can,
		// else the ideal drive turns the vessel)
		Vector tgt (dir * driveSign);
		if (!IdealTurns ()) return vessel->SteerTowards (tgt, Vector (0, 0, 1));
		return vessel->TurnTowards (tgt, Vector (0, 0, 1), (phase == PH_HOLD || hovering ? HOLD_TURN_RATE : IDEAL_TURN_RATE) * td.SimDT);
	}

	bool Controller::IdealTurns () const
	{
		// (attitude thrusters can't hold an attitude over steps this long on
		// the vessel's clock; under a ship-time warp the trip is the drive's
		// throughout, the final corrections too)
		// (nor over a time warp's steps beyond RCS_WARP times real time: the
		// attitude swung past the drive's limits, and it cut out)
		// (holding by a black hole, the drive's thousands of g want the
		// attitude exact: a hundredth of a degree off pushes sideways at tens
		// of m/s^2)
		double shipStep = td.SimDT / GammaOfU (vessel->ProperVel ());
		return !vessel->AttitudeThrustersUsable () || shipStep > MAX_RCS_STEP || g_pOrbiter->ShipWarp () > 0.0 || td.Warp () > RCS_WARP * 1.001 || phase == PH_HOLD || hovering
			|| (phase == PH_BURN2 && tFinal > 0.0 && tFinal - td.SimT0 < FINE_AIM);
	}

	double Controller::Level () const
	{
		return attErr <= ALIGN_LIMIT ? 1.0 : attErr >= CUT_LIMIT ? 0.0 : (CUT_LIMIT - attErr) / (CUT_LIMIT - ALIGN_LIMIT);
	}

	void Controller::Drive (const Vector &alpha, double tEnd)
	{
		if (!std::isfinite (alpha.x + alpha.y + alpha.z + tEnd)) {
			LOGOUT_WARN ("Relativistic travel: no drive command (phase %d, guided %d)", phase, (int)guided);
			vessel->SetRelDrive (settings.accel, false);
			return;
		}
		const double level = Level ();
		if (level > 0.0 && alpha.length() > 0.0) {
			vessel->SetRelDrive (driveSign * std::min (alpha.length() * level, Vessel::RELDRIVE_MAX_ACCEL), true);
			if (tEnd < td.SimT1) vessel->SetRelDriveCutoff (std::max (tEnd, td.SimT0));
		} else {
			vessel->SetRelDrive (settings.accel, false);
		}
	}

	void Controller::LimitWarp (double tEvent)
	{
		// time warp: lowered ahead of an event (a burn's end, the arrival). A ship-time warp lowered for an event is raised
		// back once the next is far (a trip of years spans many events' worth
		// of steps); one the user changed is left as set.
		double w = td.Warp();
		double frames = (tEvent - td.SimT0) / std::max (td.SimDT, 1e-9);
		// (and near the target: no closer to its centre than EVENT_FRAMES
		// steps at the speed relative to it. The guidance cancels its gravity
		// as at the step's start; steps crossing much of the distance, where
		// that changes steeply (a massive black hole's, a planet's on a short
		// hop), left the vessel short, or falling in)
		{
			Vector tx, tv;
			if (resting && restBody) BodyState (restBody, td.SimT0, tx, tv);
			else TargetState (td.SimT0, tx, tv);
			double r = (vessel->GPos () - tx).length (), vr = (vessel->GVel () - tv).length ();
			if (vr > 0.0) frames = std::min (frames, r / vr / std::max (td.SimDT, 1e-9));
			// (and its gravity's change over a step, ~2 g v dt / r, at most
			// GRAD_SHARE of the drive: approaching a massive hole at 1 g,
			// steps of minutes changed it by more than the drive)
			if (!resting && settings.target && vr > 0.0 && r > 0.0) {
				double g = Ggrav * settings.target->Mass () / (r * r);
				double dtMax = GRAD_SHARE * settings.accel * r / (2.0 * g * vr);
				if (g > 0.0) frames = std::min (frames, EVENT_FRAMES * dtMax / std::max (td.SimDT, 1e-9));
			}
		}
		double sw = g_pOrbiter->ShipWarp ();
		if (sw != warpLastSet) warpRestore = 0.0; // (the user's)
		if (w > 1.0 && frames < EVENT_FRAMES) {
			// (to the event in EVENT_FRAMES steps: approached geometrically)
			if (sw > 0.0 && warpRestore <= 0.0) warpRestore = sw;
			g_pOrbiter->CapWarp (std::max (1.0, w * std::max (0.1, frames / EVENT_FRAMES)));
			limitT = td.UiT0;
		} else if (sw > 0.0 && warpRestore > sw && frames > 10.0 * RESTORE_FRAMES) {
			g_pOrbiter->SetShipWarp (std::min (warpRestore, sw * 10.0));
		}
		if (warpRestore > 0.0 && g_pOrbiter->ShipWarp () >= warpRestore) warpRestore = 0.0;
		warpLastSet = g_pOrbiter->ShipWarp ();
	}

	void Controller::Update ()
	{
		if (!restName.empty ()) { // (read from a scenario)
			const Body *b = g_psys->GetObj (restName.c_str (), true);
			bool point = restName == "*"; // (the target, a star's point)
			restName.clear ();
			if ((b || point) && BringToRest () && b) restBody = b;
		}
		if (!Engaged ()) return;
		if (resting) { Rest (); return; }
		CountDrive ();
		if (!Resolve ()) { Stop (PH_FAILED, "No target"); return; }
		double now = td.SimT0;

		// arrived (a flyby: at the time; a rendezvous: braked to rest, Guide)
		if (phase == PH_HOLD) { Hold (); return; }
		if (trimming) { Trim (); return; }
		if (guided && now >= tArrive - 1e-6 && (settings.arrival == ARRIVE_FLYBY || stopped)) {
			// (a rendezvous stopped off the point: a new approach)
			// (not in a hole's strong field: there, held or trimmed where it stopped)
			if (settings.arrival != ARRIVE_FLYBY && replans < MAX_REPLANS && !vessel->StrongFieldHole ()) {
				Vector xt, vt;
				arrival (now, xt, vt);
				double miss = (xt - vessel->GPos ()).length ();
				// (far out by a star: a hundred-thousandth of its distance)
				double rt = settings.target ? (xt - settings.target->GPos ()).length () : 0.0;
				if (miss > std::max (REPLAN_MISS, 1e-5 * rt)) { NewApproach (miss); return; }
			}
			char buf[128];
			snprintf (buf, sizeof (buf), "Arrived at %s", DisplayName ().c_str());
			// (at rest by a black hole, a star or a planet (its gravity:
			// falling in else): held there)
			const BlackHole *bh = settings.target && settings.target->Type () == OBJTP_BLACKHOLE ? (const BlackHole*)settings.target : nullptr;
			bool body = settings.target && (settings.target->Type () == OBJTP_STAR || settings.target->Type () == OBJTP_PLANET);
			if (settings.arrival == ARRIVE_REST && ((bh && vessel->StrongFieldHole () == bh) || body)) {
				LOGOUT ("Relativistic travel: %s %s: holding there", vessel->Name(), buf);
				if (vessel == g_focusobj) flightevent::Post (flightevent::SUCCESS, buf, "Holding position");
				if (flown.ok) flown.time = now - flown.t0, flown.ship = ShipClock () - flown.tau0;
				phase = PH_HOLD, arrivals++;
				EndWarp ();
				holdPos = vessel->GPos () - settings.target->GPos (), holdSet = true;
				Hold ();
				return;
			}
			// (in orbit about a black hole: trimmed to its circular orbit there)
			if (bh && settings.arrival == ARRIVE_ORBIT && vessel->StrongFieldHole () == bh) {
				trimming = true, trimStart = now;
				Trim ();
				return;
			}
			Stop (PH_ARRIVED, buf);
			return;
		}
		if (guided) { Guide (); return; }

		// the departure and the first burn: the planned trip (arriving at a
		// fixed time: the user's, or once under way the soonest with a coast
		// between the burns for the turn; if that can't be made any more, as
		// soon as possible)
		double tArr = tArrive > now ? tArrive : 0.0;
		// (under way, the plan holds between solutions: the drive follows it,
		// gravity cancelled; solved again once a small part of the burn's
		// remaining time has passed, every step over its last steps. A
		// solution costs some 10^4 integration steps: every step, it was
		// most of an interstellar cruise's frame time)
		// (while it turns to the departure, too, for a few seconds at a time:
		// the way there hardly changes; solved again as the drive starts)
		const double replan = std::min (REPLAN_FRAC * (curBurnEnd - now), REPLAN_ETA * C / settings.accel * GammaOfU (vessel->ProperVel ()));
		bool hold = cur.ok && curKey == Key (tArr)
			&& curBurnEnd - now > EVENT_FRAMES * td.SimDT
			&& now - cur.planned < std::min (replan, aligned ? 1e30 : ALIGN_REPLAN);
		if (hold && !aligned && attErr <= ALIGN_LIMIT) hold = now - cur.planned < 0.1;
		// (no solution the last time: the plan goes on until the next try)
		if (!hold && aligned && cur.ok && curKey == Key (tArr) && now < nextTry && curBurnEnd - now > EVENT_FRAMES * td.SimDT) hold = true;
		if (!hold) {
			Plan p;
			if (!Solve (p, tArr, &cur) && !(tArr > 0.0 && Solve (p, 0.0, &cur))) {
				// (close to the arrival: guided the rest of the way)
				double ta = tArrive > now ? tArrive : cur.ok ? cur.trip.tArrive : 0.0;
				if (aligned && cur.ok && ta > now && ta - now < std::max (EVENT_FRAMES * td.SimDT, 60.0)) {
					guided = true, arrival = cur.spec.target, tArrive = ta, tStop = ta - now, tFinal = 0.0;
					Guide ();
					return;
				}
				// (under way: on by the plan it has, and another try once a part
				// of the burn has passed. After the burn it is guided, against
				// where it is then: near c, a set arrival time asks for a coast
				// lost in the rounding, no reason to give up a trip of years)
				if (aligned && cur.ok && curKey == Key (tArr) && curBurnEnd > now) {
					nextTry = now + replan;
					goto fly;
				}
				vessel->SetRelDrive (settings.accel, false);
				if (++fails > MAX_FAILS) Stop (PH_FAILED, "No trip found");
				return;
			}
			fails = 0;
			// (waiting for the departure, the set arrival went by)
			if (tArr > 0.0 && p.spec.tArrive <= 0.0 && !aligned) late = true, tArrive = tArr = 0.0;
			cur = p;
			curBurnEnd = TripState (cur.spec, cur.trip, cur.trip.burns[0].dtau).t;
			curKey = Key (tArr);
		}
	fly:
		const Trip &tr = cur.trip;
		Vector dir (tr.burns[0].dir);
		double tEnd = curBurnEnd;

		// the drive less gravity (the plan is free of it), the attitude towards it
		Vector g (Gravity (vessel->GPos(), vessel->GVel()));
		Vector alpha (dir * settings.accel - g);
		if (!hovering) attErr = Point (alpha.unit());
		if (!aligned) {
			phase = PH_ALIGN;
			// (waiting in no orbit - let go from a hold, or on the way up -
			// it would fall in: held where it is)
			auto wait = [&] {
				if (!hovering && !FallsIn ()) { vessel->SetRelDrive (settings.accel, false); return; }
				const std::string msg = message;
				if (!hovering) hovering = true, holdSet = false;
				Hold (vessel->ElRef ());
				if (Engaged ()) message = msg;
			};
			// (a clear departure: not through the body it starts from)
			const Body *blocker = nullptr;
			if (!ClearPath (vessel->GPos(), dir, settings.target, blocker)) {
				message = std::string ("Waiting for a clear departure (") + blocker->Name() + ")";
				if (now - clearCheck > CLEAR_LOOK || now < clearCheck) {
					double dt = ClearDeparture (dir);
					clearAt = dt >= 0.0 ? now + dt : -1.0, clearCheck = now;
				}
				wait ();
				return;
			}
			// (nor on through the body the target is about: a vessel in low
			// orbit, at the arrival on its far side. It comes round)
			const Body *tp = settings.target ? settings.target->ElRef () : nullptr;
			if (tp && tp != settings.target) {
				Vector xa, va;
				cur.spec.target (tr.tArrive, xa, va);
				if (!ClearPath (xa, (vessel->GPos () - xa).unit (), settings.target, blocker, tp, tr.tArrive)) {
					message = "Waiting for a clear arrival (" + DisplayName (tp) + ")";
					clearAt = -1.0, clearCheck = -1e10;
					wait ();
					return;
				}
			}
			if (hovering) hovering = false, attErr = Point (alpha.unit ());
			if (attErr > ALIGN_LIMIT) { message = "Aligning"; vessel->SetRelDrive (settings.accel, false); return; }
			aligned = true;
			message = late ? "Set arrival missed: as soon as possible" : "Under way";
			alert = late;
			if (!flown.ok) {
				flown = GetProfile ();
				flown.t0 = now, flown.tau0 = ShipClock ();
			}
			// (a rendezvous: the soonest arrival, and a margin, fixed; a flyby
			// at full drive has no slack: solved as soon as possible throughout.
			// Nor one far beyond a Lorentz factor of 100: half a second later
			// there is a coast over most of the way, days more on board)
			if (settings.fastest && tr.burns.size() > 1) {
				if (tr.gammaMax < FIX_GAMMA) tArrive = tr.tArrive + FlipMargin (tr.tArrive - now);
				else if (tArrive > 0.0) { tArrive = 0.0; return; } // (a saved flight's: solved anew)
			}
		}
		phase = PH_BURN1;
		Drive (alpha, tEnd);
		// (the time warp against the arrival: the burn's end falls within a
		// step exactly, the drive cut off there)
		LimitWarp (std::max (tEnd, tArrive > now ? tArrive : tr.tArrive));
		// the first burn ends in this step: guided from here to the arrival
		if (tEnd <= td.SimT1 || tr.burns[0].dtau <= EPS_TAU) {
			guided = true, tFinal = 0.0;
			arrival = cur.spec.target;
			if (tArrive <= now) tArrive = tr.tArrive;
			tStop = tArrive - now;
		}
	}

	void Controller::NewApproach (double miss)
	{
		replans++;
		LOGOUT ("Relativistic travel: %s stopped %.3g km off the arrival: a new approach", vessel->Name(), miss * 1e-3);
		guided = stopped = false;
		tArrive = tFinal = 0.0;
		phase = PH_BURN1;
		cur = Plan (), fails = 0; // (no warm start from the long trip's plan)
		vessel->SetRelDrive (settings.accel, false);
		// (the time warp down to the hop: ~2 sqrt (miss / a) long)
		double hop = 2.0 * std::sqrt (miss / settings.accel);
		g_pOrbiter->CapWarp (std::max (1.0, hop / (3.0 * EVENT_FRAMES * std::max (td.SimDT / std::max (td.Warp (), 1e-9), 1e-3))));
	}

	Controller::PlanKey Controller::Key (double tArr) const
	{
		PlanKey k;
		k.target = settings.target, k.star = settings.star, k.arrival = settings.arrival;
		k.accel = settings.accel, k.altitude = settings.altitude, k.tArrive = tArr;
		return k;
	}

	void Controller::Guide ()
	{
		// After the first burn, to the arrival state.
		// Rendezvous: braking to the arrival point in the frame moving with
		// the arrival velocity. Constant proper deceleration a stops a vessel
		// of Lorentz factor gamma within c^2 (gamma - 1) / a: the vessel
		// coasts (turned for the braking) until the deceleration this asks of
		// the remaining distance reaches the drive's, then brakes at exactly
		// that, its sideways miss taken out over the stopping time |u|/a
		// (proper speed falls linearly in coordinate time). Exact in
		// relativity, whatever the speed; gravity taken out at each step.
		// Flyby: zero-effort-miss corrections of the position.
		double now = td.SimT0, tgo = tArrive - now;
		bool fly = settings.arrival == ARRIVE_FLYBY;
		// (a rendezvous: the arrival state when the vessel will have stopped)
		if (!fly) tgo = phase == PH_BURN2 ? tStop : std::max (tArrive - now, tStop);
		Vector xt, vt;
		arrival (now + tgo, xt, vt);
		Vector x (vessel->GPos()), v (vessel->GVel());
		Vector g (Gravity (x, v));
		Vector alpha;
		double tEnd = tArrive;
		bool burn, more = false;
		if (fly) {
			if (tgo > FREEZE_FRAMES * td.SimDT) {
				Vector zem (xt - (x + v * tgo));
				alpha = ProperOfCoordAccel (zem * (3.0 / (tgo * tgo)), v);
				double amax = std::min (DRIVE_MARGIN * settings.accel, Vessel::RELDRIVE_MAX_ACCEL);
				if (alpha.length() > amax) alpha *= amax / alpha.length();
				lastAlpha = alpha;
			} else alpha = lastAlpha;
			if (alpha.length() < 0.01 * settings.accel) alpha = Vector (); // (no small corrections)
			alpha -= g; // (gravity cancelled: the planned coast is free of it)
			burn = alpha.length() > HOLD_MIN * settings.accel;
		} else {
			// (the arrival point, moving with the arrival velocity: where it is now)
			Vector r (xt - vt * tgo - x);
			Vector u (RelativeU (vt, vessel->ProperVel ())); // (relative: the arrival frame)
			double us = u.length(), gm1 = GammaMinus1OfU (u), gam = 1.0 + gm1;
			// braking against the velocity (its direction then stays: a steady
			// attitude), the miss across it taken out before the last seconds
			Vector n (us > 0.0 ? u / us : r.unit());
			double D = dotp (r, n);
			Vector side (r - n * D);
			double areq = D > 0.0 ? C * C * gm1 / D : DRIVE_MARGIN * settings.accel;
			double amax = std::min (DRIVE_MARGIN * settings.accel, Vessel::RELDRIVE_MAX_ACCEL);
			// (stopped short: the braking asks next to nothing of the drive, a
			// miss left that it doesn't take out: a fresh trip from here,
			// rather than creeping the rest)
			double miss = r.length();
			// (at rest by a star, stopped a little short: held, drawn to the
			// arrival point; its gravity would spoil a short new approach)
			bool starRest = settings.arrival == ARRIVE_REST && settings.target && settings.target->Type () == OBJTP_STAR;
			if (starRest && tFinal <= 0.0 && phase == PH_BURN2 && miss > STOP_DIST && miss < HOLD_CATCH * settings.altitude && areq < REPLAN_BRAKE * settings.accel) {
				char buf[128];
				snprintf (buf, sizeof (buf), "Arrived at %s", DisplayName ().c_str());
				LOGOUT ("Relativistic travel: %s %s (%.3g km short): holding there", vessel->Name(), buf, miss * 1e-3);
				if (vessel == g_focusobj) flightevent::Post (flightevent::SUCCESS, buf, "Holding position");
				if (flown.ok) flown.time = now - flown.t0, flown.ship = ShipClock () - flown.tau0;
				phase = PH_HOLD, guided = false, arrivals++;
				EndWarp ();
				holdPos = xt - vt * tgo - settings.target->GPos (), holdSet = true;
				Hold ();
				return;
			}
			if (tFinal <= 0.0 && phase == PH_BURN2 && miss > REPLAN_MISS && areq < REPLAN_BRAKE * settings.accel && replans < MAX_REPLANS) {
				NewApproach (miss);
				return;
			}
			if (phase == PH_BURN2 && (tFinal > 0.0 || (us < FINAL_U * C && !vessel->StrongFieldHole ()))) {
				// The final braking, slow: to the arrival state at a fixed
				// time, the last step's stop (zero-effort miss and velocity,
				// against where the arrival will be). The arrival frame's
				// point, extrapolated along its velocity over the time to
				// rest, ran off when that time grew (an orbit's velocity: by
				// 8 km/s times it): the braking eased, the point ran further,
				// the vessel fell on into the planet. (Newtonian: not in a
				// black hole's strong field.) Over the last steps, the
				// velocity matched (the gains grow as 1/t^2; the drive is cut
				// off at the arrival within the step)
				if (tFinal <= 0.0) tFinal = tStopBy = now + tStop;
				if (tFinal <= now) tFinal = now + std::max (us / settings.accel, 1e-6), more = true; // (not at rest yet, below)
				double t = tFinal - now;
				Vector xT, vT;
				arrival (tFinal, xT, vT);
				Vector zem (xT - (x + v * t)), zev (vT - v);
				alpha = ProperOfCoordAccel (t > FREEZE_FRAMES * td.SimDT && !more ? zem * (6.0 / (t * t)) - zev * (2.0 / t)
					: zev / std::max (t, 1e-9), v);
				if (alpha.length() > amax) alpha *= amax / alpha.length();
				tStop = std::max (t, 0.0), uRel = us, aBrake = us / std::max (t, 1e-9);
				alpha -= g;
				tEnd = tFinal;
				burn = true;
			} else {
				burn = phase == PH_BURN2 || areq >= BRAKE_START * settings.accel;
				double a = burn ? std::min (areq, amax) : settings.accel;
				double tstop = us / std::max (a, 1e-9);
				tStop = tstop, uRel = us, aBrake = a;
				double fade = std::clamp ((tstop - LAT_FADE) / LAT_FADE, 0.0, 1.0);
				Vector lat (fade > 0.0 ? side * (2.0 / (tstop * tstop) * gam * gam * fade) : Vector ());
				if (lat.length() > LAT_MAX * a) lat *= LAT_MAX * a / lat.length();
				alpha = -n * a + lat;
				if (alpha.length() > amax) alpha *= amax / alpha.length();
				alpha -= g;
				tEnd = now + tstop;
				// (there, at rest: done, rather than creeping the last metres)
				if (burn && r.length() < STOP_DIST && us < STOP_SPEED) tEnd = now;
			}
		}
		// coasting (a rendezvous before its braking): gravity cancelled, the
		// planned coast is free of it; turned for the braking in its last minutes
		bool hold = false;
		if (!burn && !fly && tArrive - now - tStop > HOLD_LEAD) {
			alpha = -g;
			hold = alpha.length() > HOLD_MIN * settings.accel;
		}
		if (alpha.length() > 0.0) attErr = Point (alpha.unit());
		if (burn) {
			phase = fly ? PH_COAST : PH_BURN2;
			// (at rest by a black hole: no cutoff within the step, the vessel
			// would fall for the rest of it; the braking up to the stop and the
			// hover after it averaged over the step (its velocity change
			// right), held from the next)
			bool holdNext = !fly && settings.arrival == ARRIVE_REST && settings.target && settings.target->Type () != OBJTP_VESSEL;
			// (the drive fades while the attitude lags behind the corrections:
			// speed left when it should have stopped is braked away first)
			const bool last = !fly && tEnd <= td.SimT1;
			const double left = last && tFinal > 0.0 ? uRel - Level () * alpha.length () * std::max (0.0, tEnd - now) : 0.0;
			const bool rest = last && (left < STOP_SPEED || (tFinal > 0.0 && now - tStopBy > STOP_MORE));
			if (holdNext && rest) {
				double f = std::clamp ((tEnd - now) / std::max (td.SimDT, 1e-9), 0.0, 1.0);
				Vector hover (-g);
				if (settings.target->Type () != OBJTP_BLACKHOLE) hover += FallOf (settings.target);
				alpha = alpha * f + hover * (1.0 - f);
				attErr = Point (alpha.unit());
			}
			Drive (alpha, fly ? tArrive : holdNext && (rest || !last) ? std::max (tEnd, td.SimT1 + 1.0) : tEnd);
			if (rest) tArrive = tEnd, stopped = true; // (stops within this step: arrived)
		} else if (hold) {
			phase = PH_COAST;
			Drive (alpha, tArrive);
		} else {
			phase = PH_COAST;
			vessel->SetRelDrive (settings.accel, false);
		}
		LimitWarp (fly ? tArrive : burn ? tEnd : tArrive);
	}

} // namespace reltravel
