// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// [edit] A ship of the world changed where it is (ShipEdit.h)

#include "ShipEdit.h"
#include "LaunchSpawn.h"
#include "Orbiter.h"
#include "Psys.h"
#include "Planet.h"
#include "Base.h"
#include "Vessel.h"
#include "Relativity.h"
#include "RelTravel.h"
#include "Element.h"
#include "Util.h"
#include "Log.h"
#include <algorithm>
#include <cmath>
#include <cstring>

extern PlanetarySystem *g_psys;
extern TimeData td;
extern Orbiter *g_pOrbiter;

namespace shipedit {
namespace {

VESSEL *Interface (const Vessel *v) { return oapiGetVesselInterface ((OBJHANDLE)v); }

/// VMSG_GEAR to the ship's module (1 down, 0 up, -1 asked)
int Gear (const Vessel *v, int prm)
{
	VESSEL *i = Interface (v);
	return i->Version () >= 2 ? ((VESSEL3*)i)->clbkGeneric (VMSG_GEAR, prm, nullptr) : 0;
}

/// VMSG_DOCKCOVER to the ship's module (1 open, 0 closed, -1 asked)
int Cover (const Vessel *v, int port, int prm)
{
	VESSEL *i = Interface (v);
	return i->Version () >= 2 ? ((VESSEL3*)i)->clbkGeneric (VMSG_DOCKCOVER, prm, &port) : 0;
}

/// a ship and what it carries: how far they reach from its middle [m]
double Reach (const Vessel *v)
{
	double r = v->Size ();
	for (DWORD j = 0; j < v->nAttachChild (); j++)
		if (const Vessel *c = v->AttachChild (j)) r = std::max (r, v->GPos ().dist (c->GPos ()) + Reach (c));
	return r;
}

/// the ships docked together with o, but for v (which is to leave them)
std::vector<const Vessel*> Complex (const Vessel *o, const Vessel *v)
{
	std::vector<const Vessel*> l { o };
	for (size_t i = 0; i < l.size (); i++)
		for (DWORD n = 0; n < l[i]->nDock (); n++) {
			const Vessel *m = l[i]->DockMate (n);
			if (m && m != v && std::find (l.begin (), l.end (), m) == l.end ()) l.push_back (m);
		}
	return l;
}

/// how far they reach from o in a direction [m]
double Reach (const std::vector<const Vessel*> &l, const Vector &dir)
{
	double r = 0.0;
	for (const Vessel *m : l) r = std::max (r, dotp (m->GPos () - l[0]->GPos (), dir) + Reach (m));
	return r;
}

/// it is carried by v, or by what v carries
bool Carried (const Vessel *c, const Vessel *v)
{
	for (DWORD j = 0; j < v->nAttachChild (); j++)
		if (const Vessel *a = v->AttachChild (j)) if (a == c || Carried (c, a)) return true;
	return false;
}

double Gm (const Planet *pl) { return GGRAV * pl->Mass (); }

/// the vector ground speed is made of: the ground's velocity at p (the body's turning frame) [m/s]
Vector Turning (const Planet *pl, const Vector &p)
{
	const double w = pl->RotT () ? 2.0 * PI / pl->RotT () : 0.0;
	return Vector (-w * p.z, 0.0, w * p.x);
}

/// the body's horizon at a place (from its middle, global frame)
void Horizon (const CelestialBody *pl, const Vector &r, Vector &north, Vector &up, Vector &east)
{
	up = r.unit ();
	const Vector pole (mul (pl->GRot (), Vector (0, 1, 0)));
	Vector e (crossp (up, pole)); // (left-handed: up x north = east)
	if (e.length () < 1e-9) e = crossp (up, mul (pl->GRot (), Vector (1, 0, 0))); // (at a pole)
	east = e.unit ();
	north = crossp (east, up);
}

/// a ship's axes in the global frame: nose along f, its top as near to u as that allows
Matrix Look (const Vector &f, const Vector &u)
{
	Vector z (f.unit ()), x (crossp (u, z));
	if (x.length () < 1e-9) x = crossp (std::fabs (z.y) < 0.9 ? Vector (0, 1, 0) : Vector (1, 0, 0), z);
	x = x.unit ();
	const Vector y (crossp (z, x));
	return Matrix (x.x, y.x, z.x, x.y, y.y, z.y, x.z, y.z, z.z);
}

Matrix Make (const CelestialBody *pl, const Vector &r, const Attitude &a)
{
	Vector n, u, e;
	Horizon (pl, r, n, u, e);
	const Vector h (n * cos (a.heading) + e * sin (a.heading));
	const Matrix R (Look (h * cos (a.pitch) + u * sin (a.pitch), u * cos (a.pitch) - h * sin (a.pitch)));
	const double c = cos (a.bank), s = sin (a.bank);
	return R * Matrix (c, s, 0, -s, c, 0, 0, 0, 1); // (right wing down: its top goes to the right)
}

/// off where it is: undocked, all that would act on the old place stopped
void Leave (Vessel *v)
{
	v->Undock (ALLDOCKS, nullptr, 0.0);
	if (v->RelTripIf ()) v->RelTrip ()->Abort ("moved");
	if (v->GetRelDrive ().on) v->SetRelDrive (v->GetRelDrive ().accel, false);
	v->ClearManeuverNodes ();
	VESSEL *i = Interface (v);
	for (int m = NAVMODE_KILLROT; m <= NAVMODE_HOLDATT; m++) if (i->GetNavmodeState (m)) i->DeactivateNavmode (m);
	for (size_t p = 0; p < g_psys->nPlanet (); p++) {
		Planet *pl = g_psys->GetPlanet ((int)p);
		for (DWORD b = 0; b < pl->nBase (); b++) pl->GetBase (b)->ClearPad (v);
	}
}

void Clear (VESSELSTATUS2 &vs, const CelestialBody *pl)
{
	memset (&vs, 0, sizeof (vs));
	vs.version = 2;
	vs.flag = VS_THRUSTRESET;
	vs.rbody = (OBJHANDLE)pl;
}

std::string SetDown (Vessel *v, VESSELSTATUS2 &vs)
{
	Leave (v);
	Gear (v, 1); // (its wheels are what it is set down on)
	vs.status = 1;
	vs.arot.x = 10.0; // (no orientation given: set down level)
	v->SetAngVel (Vector (0, 0, 0));
	v->SetState2 (&vs);
	LOGOUT ("Edit: %s set down on %s, %.5f %.5f", v->Name (), ((Planet*)vs.rbody)->Name (), vs.surf_lng * DEG, vs.surf_lat * DEG);
	return "";
}

/// set free at r, w from the body's middle (global frame), turned as R says
std::string SetFree (Vessel *v, const CelestialBody *b, const Vector &r, const Vector &w, const Matrix &R)
{
	VESSELSTATUS2 vs;
	Leave (v);
	Clear (vs, b);
	vs.rpos = _V(r.x, r.y, r.z), vs.rvel = _V(w.x, w.y, w.z);
	EulerAngles (R, vs.arot);
	v->SetState2 (&vs);
	LOGOUT ("Edit: %s set at %s, %.3f km up, %.1f m/s", v->Name (), b->Name (), (r.length () - b->Size ()) * 1e-3, w.length ());
	return "";
}

/// its nose along its way
std::string SetFree (Vessel *v, const Planet *pl, const Vector &r, const Vector &w)
{
	return SetFree (v, pl, r, w, w.length () > 1e-3 ? Look (w, r) : Make (pl, r, Attitude ()));
}

} // namespace

std::string Held (const Vessel *v)
{
	if (v->Destroyed () || v->KillPending ()) return std::string (v->Name ()) + " was destroyed";
	if (v->isAttached ()) return "carried by another ship";
	if (v->standHold) return "held on its launch stand";
	return "";
}

std::string ToPad (Vessel *v, Planet *pl, const std::string &base, int pad)
{
	std::string err = Held (v);
	if (err.empty ()) err = launch::PadRefusal (pl, base, pad, v->ClassName () ? v->ClassName () : "", v);
	if (!err.empty ()) return err;
	VESSELSTATUS2 vs;
	Clear (vs, pl);
	Base *b = pl->GetBase (base.c_str ());
	vs.base = (OBJHANDLE)b;
	vs.port = pad;
	b->Pad_EquPos (pad, vs.surf_lng, vs.surf_lat);
	return SetDown (v, vs);
}

std::string ToRunway (Vessel *v, Planet *pl, const std::string &base, int rwy, int end)
{
	std::string err = Held (v);
	if (err.empty ()) err = launch::RunwayRefusal (pl, base, rwy, end, v->ClassName () ? v->ClassName () : "", v);
	if (!err.empty ()) return err;
	VESSELSTATUS2 vs;
	Clear (vs, pl);
	launch::RunwayPlace (pl, base, rwy, end, v->Size (), vs.surf_lng, vs.surf_lat, vs.surf_hdg);
	return SetDown (v, vs);
}

std::string ToGround (Vessel *v, Planet *pl, double lng, double lat, double hdg)
{
	std::string err = Held (v);
	if (err.empty ()) err = launch::GroundRefusal (pl, lng, lat, v->ClassName () ? v->ClassName () : "", v);
	if (!err.empty ()) return err;
	VESSELSTATUS2 vs;
	Clear (vs, pl);
	vs.surf_lng = lng, vs.surf_lat = lat;
	vs.surf_hdg = posangle (hdg);
	return SetDown (v, vs);
}

std::string ToOrbit (Vessel *v, Planet *pl, const launch::OrbitRequest &q)
{
	std::string err = Held (v);
	if (!err.empty ()) return err;
	if (!pl) return "no body selected";
	Vector p, w;
	if (!launch::OrbitState (Gm (pl), pl->Size (), q, p, w, err)) return err;
	return SetFree (v, pl, mul (pl->RotObliq (), p), mul (pl->RotObliq (), w)); // (the body's equator, not turning, in the global frame)
}

std::string ToState (Vessel *v, Planet *pl, Frame f, const Vector &pos, const Vector &vel)
{
	std::string err = Held (v);
	if (!err.empty ()) return err;
	if (!pl) return "no body selected";
	for (double x : pos.data) if (!std::isfinite (x)) return "invalid position";
	for (double x : vel.data) if (!std::isfinite (x)) return "invalid velocity";
	Vector r (pos), w (vel);
	if (f == GROUND) w += Turning (pl, pos);
	if (f != ECLIPTIC) {
		const Matrix &R = f == GROUND ? pl->GRot () : pl->RotObliq ();
		r = mul (R, r), w = mul (R, w);
	}
	if (w.length () >= relativity::C) return "velocity exceeds the speed of light";
	double ground = 0.0;
	if (pl->HasGround ()) {
		double lng, lat, rad;
		pl->GlobalToEquatorial (pl->GPos () + r, lng, lat, rad);
		ground = pl->GroundElevation (lng, lat);
	}
	if (r.length () < pl->Size () + ground + v->Size ()) return "position is below ground";
	return SetFree (v, pl, r, w);
}

std::string Beside (Vessel *v, const Vessel *o, Side s, double gap)
{
	std::string err = Held (v);
	if (!err.empty ()) return err;
	if (!o || o == v || o->Destroyed () || o->KillPending () || Carried (o, v)) return "no ship selected";
	const std::vector<const Vessel*> theirs (Complex (o, v));
	if (o->GetStatus () == FLIGHTSTATUS_LANDED) {
		const SurfParam *sp = o->GetSurfParam ();
		if (!sp || !sp->ref || sp->ref->Type () != OBJTP_PLANET || s == ABOVE || s == BELOW) return "not possible here";
		Planet *pl = (Planet*)sp->ref;
		const double hdg = AttitudeOf (o, pl).heading;
		const double az = hdg + (s == BEHIND ? PI : s == LEFT ? -0.5 * PI : s == RIGHT ? 0.5 * PI : 0.0);
		Vector n, u, e;
		Horizon (pl, o->GPos () - pl->GPos (), n, u, e);
		const double d = (Reach (theirs, n * cos (az) + e * sin (az)) + gap + Reach (v)) / pl->Size ();
		// (along the great circle: near a pole too)
		const double lat = asin (std::clamp (sin (sp->lat) * cos (d) + cos (sp->lat) * sin (d) * cos (az), -1.0, 1.0));
		const double lng = sp->lng + atan2 (sin (az) * sin (d) * cos (sp->lat), cos (d) - sin (sp->lat) * sin (lat));
		return ToGround (v, pl, remainder (lng, 2.0 * PI), lat, hdg);
	}
	if (s == LEFT || s == RIGHT) return "not possible here";
	const CelestialBody *b = o->ElRef ();
	if (!b) return "no body selected";
	const Vector r0 (o->GPos () - b->GPos ()), w0 (o->GVel () - b->GVel ());
	const Vector up (r0.unit ());
	const double wr = dotp (w0, up);
	const Vector flat (w0 - up * wr); // (its way over the ground)
	const double wt = flat.length ();
	const Vector way (w0.length () > 1e-3 ? w0.unit () : mul (o->GRot (), Vector (0, 0, 1)));
	Vector r (r0), w (w0);
	if (s == ABOVE || s == BELOW) {
		const Vector dir (s == ABOVE ? up : -up);
		r += dir * (Reach (theirs, dir) + gap + Reach (v));
	} else {
		const Vector dir (s == AHEAD ? way : -way);
		const double d = Reach (theirs, dir) + gap + Reach (v);
		if (wt > 0.7 * w0.length () && wt > 1e-3) { // on the same orbit: turned about the body's middle, so that it stays there
			const Vector t (flat / wt);
			const double a = (s == AHEAD ? d : -d) / r0.length (), c = cos (a), sn = sin (a);
			const Vector u1 (up * c + t * sn), t1 (t * c - up * sn);
			r = u1 * r0.length (), w = u1 * wr + t1 * wt;
		} else r += dir * d;
	}
	const Vector g (b->GPos () + r);
	if (b->Type () == OBJTP_PLANET) {
		const Planet *pl = (const Planet*)b;
		double ground = 0.0, lng, lat, rad;
		if (pl->HasGround ()) pl->GlobalToEquatorial (g, lng, lat, rad), ground = pl->GroundElevation (lng, lat);
		if (r.length () < pl->Size () + ground + Reach (v)) return "position is below ground";
	}
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		const Vessel *x = g_psys->GetVessel (i);
		if (x == v || x->Destroyed () || x->KillPending () || Carried (x, v) || std::find (theirs.begin (), theirs.end (), x) != theirs.end ()) continue;
		bool on = false; // (carried by one of them: in their reach)
		for (const Vessel *m : theirs) on = on || Carried (x, m);
		if (!on && x->GPos ().dist (g) < x->Size () + Reach (v)) return std::string ("blocked by ") + x->Name ();
	}
	err = SetFree (v, b, r, w, Look (r0 - r, s == ABOVE || s == BELOW ? way : up));
	// (light years from that body its place is known to some metres: there from the other ship's own)
	if (Orbiter::DeepSpace (o->GPos ())) v->RPlace (o->GPos () + (s == AHEAD ? way : s == BEHIND ? -way : s == ABOVE ? up : -up)
		* (Reach (theirs, s == AHEAD ? way : s == BEHIND ? -way : s == ABOVE ? up : -up) + gap + Reach (v)), o->GVel ());
	return err;
}

std::vector<int> Ports (const Vessel *o, const Vessel *v)
{
	std::vector<int> l;
	for (DWORD n = 0; n < o->nDock (); n++)
		if (!o->DockBroken (n) && (o == v || !o->DockMate (n) || o->DockMate (n) == v)) l.push_back ((int)n);
	return l;
}

std::string ToDock (Vessel *v, Vessel *o, int port, int theirs)
{
	std::string err = Held (v);
	if (!err.empty ()) return err;
	if (!o || o == v || o->Destroyed () || o->KillPending () || Carried (o, v)) return "no ship selected";
	const std::string name (o->Name ());
	if (o->isAttached ()) return name + " is carried by another ship";
	if (o->standHold) return name + " is held on its launch stand";
	if (o->GetStatus () == FLIGHTSTATUS_LANDED) return name + " is landed";
	const std::vector<int> a (Ports (v, v)), b (Ports (o, v));
	if (a.empty ()) return "no docking port";
	if (b.empty ()) return name + " has no free docking port";
	if (std::find (a.begin (), a.end (), port) == a.end ()) return "docking port damaged";
	if (std::find (b.begin (), b.end (), theirs) == b.end ()) return "port already in use";
	const CelestialBody *body = o->ElRef ();
	if (!body) return "no body selected";
	// free and at its velocity first, then drawn to the port
	SetFree (v, body, o->GPos () - body->GPos (), o->GVel () - body->GVel (), o->GRot ());
	Cover (v, port, 1);
	Cover (o, theirs, 1);
	if (v->Dock (o, port, theirs, 2)) return "docking failed";
	LOGOUT ("Edit: %s docked at port %d to %s, port %d", v->Name (), port + 1, name.c_str (), theirs + 1);
	return "";
}

std::string DateRefusal ()
{
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		const Vessel *v = g_psys->GetVessel (i);
		if (!v->GetEnableFocus () || v->Destroyed () || v->KillPending () || v->isAttached ()) continue;
		if (v->RelTripIf () && v->RelTripIf ()->Engaged ()) return std::string (v->Name ()) + " is in relativistic flight";
		if (v->GetStatus () == FLIGHTSTATUS_LANDED || Interface (v)->GroundContact ()) continue; // (or rests there, afloat)
		const CelestialBody *b = v->ElRef ();
		if (!b) continue;
		Elements el;
		el.Setup (v->Mass (), b->Mass (), 0.0);
		el.Calculate (v->GPos () - b->GPos (), v->GVel () - b->GVel (), td.SimT0);
		if (el.PeDist () < b->Size ()) return std::string (v->Name ()) + " is in flight: land or enter orbit first";
		if (el.e >= 1.0 && b->Type () == OBJTP_PLANET) return std::string (v->Name ()) + " is leaving " + b->Name ();
	}
	return "";
}

void ToDate (double mjd)
{
	g_pOrbiter->Timejump (mjd, PROP_ORBITAL_ELEMENTS | PROP_SORBITAL_FIXEDSTATE);
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		Vessel *v = g_psys->GetVessel (i);
		const std::vector<maneuver::Node> nodes (v->ManeuverNodes ());
		if (std::none_of (nodes.begin (), nodes.end (), [&](const maneuver::Node &n) { return n.mjd <= mjd; })) continue;
		v->ClearManeuverNodes ();
		for (const maneuver::Node &n : nodes) if (n.mjd > mjd) v->AddManeuverNode (n);
	}
}

void StateOf (const Vessel *v, const Planet *pl, Frame f, Vector &pos, Vector &vel)
{
	pos = v->GPos () - pl->GPos (), vel = v->GVel () - pl->GVel ();
	if (f == ECLIPTIC) return;
	const Matrix &R = f == GROUND ? pl->GRot () : pl->RotObliq ();
	pos = tmul (R, pos), vel = tmul (R, vel);
	if (f == GROUND) vel -= Turning (pl, pos);
}

bool OrbitOf (const Vessel *v, const Planet *pl, launch::OrbitRequest &q)
{
	if (v->GetStatus () == FLIGHTSTATUS_LANDED || v->ElRef () != pl) return false;
	Vector p, w;
	StateOf (v, pl, EQUATOR, p, w);
	return launch::OrbitOf (Gm (pl), pl->Size (), p, w, q);
}

Attitude AttitudeOf (const Vessel *v, const CelestialBody *pl)
{
	Vector n, u, e;
	Horizon (pl, v->GPos () - pl->GPos (), n, u, e);
	const Vector f (mul (v->GRot (), Vector (0, 0, 1))), y (mul (v->GRot (), Vector (0, 1, 0)));
	Attitude a;
	a.pitch = asin (std::clamp (dotp (f, u), -1.0, 1.0));
	a.heading = posangle (atan2 (dotp (f, e), dotp (f, n)));
	const Vector h (n * cos (a.heading) + e * sin (a.heading)), right (crossp (u, h));
	a.bank = atan2 (dotp (y, right), dotp (y, u * cos (a.pitch) - h * sin (a.pitch)));
	return a;
}

std::string Turn (Vessel *v, const CelestialBody *pl, const Attitude &a)
{
	std::string err = Held (v);
	if (!err.empty ()) return err;
	if (v->GetStatus () != FLIGHTSTATUS_LANDED) {
		v->SetRotationMatrix (Make (pl, v->GPos () - pl->GPos (), a));
		return "";
	}
	for (DWORD n = 0; n < v->nDock (); n++) if (v->DockMate (n)) return "ship is docked";
	VESSELSTATUS2 vs;
	Clear (vs, nullptr);
	v->GetState2 (&vs);
	vs.flag = 0;
	vs.surf_hdg = posangle (a.heading);
	vs.arot = _V(10, 0, 0);
	v->SetState2 (&vs);
	return "";
}

std::string Face (Vessel *v, const CelestialBody *pl, Way way)
{
	std::string err = Held (v);
	if (err.empty () && v->GetStatus () == FLIGHTSTATUS_LANDED) err = "ship is landed";
	if (!err.empty ()) return err;
	const Vector r (v->GPos () - pl->GPos ()), w (v->GVel () - pl->GVel ());
	Vector n (crossp (w, r));
	if (w.length () < 1e-3 || n.length () < 1e-9 * r.length () * w.length ()) return "ship is not in orbit";
	switch (way) {
	case PROGRADE:   v->SetRotationMatrix (Look (w, r)); break;
	case RETROGRADE: v->SetRotationMatrix (Look (-w, r)); break;
	case NORMAL:     v->SetRotationMatrix (Look (n, r)); break;
	case ANTINORMAL: v->SetRotationMatrix (Look (-n, r)); break;
	case OUTWARD:    v->SetRotationMatrix (Look (r, -w)); break;
	case INWARD:     v->SetRotationMatrix (Look (-r, w)); break;
	}
	return "";
}

std::string Spin (Vessel *v, const Vector &rate)
{
	std::string err = Held (v);
	if (err.empty () && v->GetStatus () == FLIGHTSTATUS_LANDED) err = "ship is landed";
	if (!err.empty ()) return err;
	v->SetAngVel (Vector (rate.x, -rate.y, rate.z)); // (about y, the nose goes left)
	return "";
}

Vector SpinOf (const Vessel *v)
{
	VECTOR3 w;
	Interface (v)->GetAngularVel (w);
	return Vector (w.x, -w.y, w.z);
}

Before Keep (const Vessel *v, Before::What what, const Vessel *mate)
{
	Before b;
	b.what = what;
	b.ship = v->Name ();
	b.simt = td.SimT0;
	memset (&b.vs, 0, sizeof (b.vs));
	b.vs.version = 2;
	const_cast<Vessel*> (v)->GetState2 (&b.vs); // (no lists asked: none made)
	WATERSTATE ws;
	VESSEL *i = Interface (v);
	b.afloat = i->GetWaterState (&ws) && ws.afloat;
	b.gear = Gear (v, -1);
	for (DWORD n = 0; n < i->GetPropellantCount (); n++) b.fuel.push_back (i->GetPropellantMass (i->GetPropellantHandleByIndex (n)));
	b.nodes = v->ManeuverNodes ();
	for (DWORD n = 0; n < v->nDock (); n++)
		if (const Vessel *m = v->DockMate (n)) b.docks.push_back ({ (int)n, (int)v->GetDockParams (n)->matedock, m->Name () });
	for (const Vessel *c : { v, mate })
		if (c) for (DWORD n = 0; n < c->nDock (); n++)
			if (const int st = Cover (c, (int)n, -1)) b.covers.push_back ({ c->Name (), (int)n, st });
	return b;
}

std::string Restore (const Before &b)
{
	Vessel *v = g_psys->GetVessel (b.ship.c_str ());
	if (!v) return b.ship + " no longer exists";
	std::string err = Held (v);
	if (!err.empty ()) return err;
	VESSELSTATUS2 vs = b.vs;
	const bool landed = vs.status == 1;
	if (b.what == Before::FUEL) {
		VESSEL *i = Interface (v);
		for (DWORD n = 0; n < i->GetPropellantCount () && n < b.fuel.size (); n++) i->SetPropellantMass (i->GetPropellantHandleByIndex (n), b.fuel[n]);
		return "";
	}
	if (b.what == Before::TURN && !landed) {
		Matrix R;
		R.Set (MakeVector (vs.arot));
		v->SetRotationMatrix (R);
		v->SetAngVel (Vector (vs.vrot.x, vs.vrot.y, vs.vrot.z));
		return "";
	}
	Planet *pl = (Planet*)vs.rbody;
	// (the base kept may be one edited since: a new object)
	Base *base = nullptr;
	if (landed && vs.base) for (DWORD n = 0; n < pl->nBase () && !base; n++) if (pl->GetBase (n) == (Base*)vs.base) base = pl->GetBase (n);
	vs.base = (OBJHANDLE)base;
	if (landed && base && vs.port >= 0 && vs.port < (int)base->nPad ()) {
		err = launch::PadRefusal (pl, base->Name (), vs.port, "", v);
		if (!err.empty ()) return err;
	}
	if (!landed) { // (where it would be by now: the others have moved on since)
		const double dt = td.SimT0 - b.simt;
		const Vector r (vs.rpos.x, vs.rpos.y, vs.rpos.z), g (r * (-GGRAV * ((const CelestialBody*)vs.rbody)->Mass () / pow (r.length (), 3.0)));
		vs.rpos.x += (vs.rvel.x + 0.5 * g.x * dt) * dt, vs.rpos.y += (vs.rvel.y + 0.5 * g.y * dt) * dt, vs.rpos.z += (vs.rvel.z + 0.5 * g.z * dt) * dt;
		vs.rvel.x += g.x * dt, vs.rvel.y += g.y * dt, vs.rvel.z += g.z * dt;
	}
	if (b.what == Before::MOVE) Leave (v);
	if (landed) {
		vs.rpos = _V(0, 0, 0); // (the orientation is this place's)
		if (b.afloat) vs.arot = _V(10, 0, 0);
	}
	if (b.gear) Gear (v, b.gear == 2 ? 1 : 0);
	vs.flag = 0;
	v->SetState2 (&vs);
	if (b.what != Before::MOVE) return "";
	for (const maneuver::Node &n : b.nodes) v->AddManeuverNode (n);
	for (const Before::Cover &c : b.covers) {
		const Vessel *m = g_psys->GetVessel (c.ship.c_str ());
		if (m && !m->KillPending () && c.port < (int)m->nDock () && Cover (m, c.port, -1) != c.state) Cover (m, c.port, c.state == 2 ? 1 : 0);
	}
	for (const Before::Dock &d : b.docks) {
		Vessel *m = g_psys->GetVessel (d.mate.c_str ());
		if (m && !m->KillPending () && d.theirs < (int)m->nDock () && !m->DockMate (d.theirs) && !v->DockMate (d.port)) v->Dock (m, d.port, d.theirs, 2);
	}
	return "";
}

} // namespace shipedit
