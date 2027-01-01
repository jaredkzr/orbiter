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
#include "Util.h"
#include "Log.h"
#include <algorithm>
#include <cmath>
#include <cstring>

extern PlanetarySystem *g_psys;

namespace shipedit {
namespace {

VESSEL *Interface (const Vessel *v) { return oapiGetVesselInterface ((OBJHANDLE)v); }

/// VMSG_GEAR to the ship's module (1 down, 0 up, -1 asked)
int Gear (const Vessel *v, int prm)
{
	VESSEL *i = Interface (v);
	return i->Version () >= 2 ? ((VESSEL3*)i)->clbkGeneric (VMSG_GEAR, prm, nullptr) : 0;
}

double Gm (const Planet *pl) { return GGRAV * pl->Mass (); }

/// the vector ground speed is made of: the ground's velocity at p (the body's turning frame) [m/s]
Vector Turning (const Planet *pl, const Vector &p)
{
	const double w = pl->RotT () ? 2.0 * PI / pl->RotT () : 0.0;
	return Vector (-w * p.z, 0.0, w * p.x);
}

/// the body's horizon at a place (from its middle, global frame)
void Horizon (const Planet *pl, const Vector &r, Vector &north, Vector &up, Vector &east)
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

Matrix Make (const Planet *pl, const Vector &r, const Attitude &a)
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

void Clear (VESSELSTATUS2 &vs, Planet *pl)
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

/// set free at r, w from the body's middle (global frame), its nose along its way
std::string SetFree (Vessel *v, Planet *pl, const Vector &r, const Vector &w)
{
	VESSELSTATUS2 vs;
	Leave (v);
	Clear (vs, pl);
	vs.rpos = _V(r.x, r.y, r.z), vs.rvel = _V(w.x, w.y, w.z);
	EulerAngles (w.length () > 1e-3 ? Look (w, r) : Make (pl, r, Attitude ()), vs.arot);
	v->SetState2 (&vs);
	LOGOUT ("Edit: %s set at %s, %.3f km up, %.1f m/s", v->Name (), pl->Name (), (r.length () - pl->Size ()) * 1e-3, w.length ());
	return "";
}

} // namespace

std::string Held (const Vessel *v)
{
	if (v->Destroyed () || v->KillPending ()) return std::string (v->Name ()) + " is lost";
	if (v->isAttached ()) return "another ship carries it";
	if (v->standHold) return "it is held on its launch stand";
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
	if (!pl) return "no body";
	Vector p, w;
	if (!launch::OrbitState (Gm (pl), pl->Size (), q, p, w, err)) return err;
	return SetFree (v, pl, mul (pl->RotObliq (), p), mul (pl->RotObliq (), w)); // (the body's equator, not turning, in the global frame)
}

std::string ToState (Vessel *v, Planet *pl, Frame f, const Vector &pos, const Vector &vel)
{
	std::string err = Held (v);
	if (!err.empty ()) return err;
	if (!pl) return "no body";
	for (double x : pos.data) if (!std::isfinite (x)) return "the position is not a number";
	for (double x : vel.data) if (!std::isfinite (x)) return "the velocity is not a number";
	Vector r (pos), w (vel);
	if (f == GROUND) w += Turning (pl, pos);
	if (f != ECLIPTIC) {
		const Matrix &R = f == GROUND ? pl->GRot () : pl->RotObliq ();
		r = mul (R, r), w = mul (R, w);
	}
	if (w.length () >= relativity::C) return "faster than light";
	double ground = 0.0;
	if (pl->HasGround ()) {
		double lng, lat, rad;
		pl->GlobalToEquatorial (pl->GPos () + r, lng, lat, rad);
		ground = pl->GroundElevation (lng, lat);
	}
	if (r.length () < pl->Size () + ground + v->Size ()) return "that is under the ground";
	return SetFree (v, pl, r, w);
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

Attitude AttitudeOf (const Vessel *v, const Planet *pl)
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

std::string Turn (Vessel *v, const Planet *pl, const Attitude &a)
{
	std::string err = Held (v);
	if (!err.empty ()) return err;
	if (v->GetStatus () != FLIGHTSTATUS_LANDED) {
		v->SetRotationMatrix (Make (pl, v->GPos () - pl->GPos (), a));
		return "";
	}
	for (DWORD n = 0; n < v->nDock (); n++) if (v->DockMate (n)) return "it is docked";
	VESSELSTATUS2 vs;
	Clear (vs, nullptr);
	v->GetState2 (&vs);
	vs.flag = 0;
	vs.surf_hdg = posangle (a.heading);
	vs.arot = _V(10, 0, 0);
	v->SetState2 (&vs);
	return "";
}

std::string Face (Vessel *v, const Planet *pl, Way way)
{
	std::string err = Held (v);
	if (err.empty () && v->GetStatus () == FLIGHTSTATUS_LANDED) err = "it stands on the ground";
	if (!err.empty ()) return err;
	const Vector r (v->GPos () - pl->GPos ()), w (v->GVel () - pl->GVel ());
	Vector n (crossp (w, r));
	if (w.length () < 1e-3 || n.length () < 1e-9 * r.length () * w.length ()) return "it is not on an orbit";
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
	if (err.empty () && v->GetStatus () == FLIGHTSTATUS_LANDED) err = "it stands on the ground";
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

Before Keep (const Vessel *v, Before::What what)
{
	Before b;
	b.what = what;
	b.ship = v->Name ();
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
	return b;
}

std::string Restore (const Before &b)
{
	Vessel *v = g_psys->GetVessel (b.ship.c_str ());
	if (!v) return b.ship + " is gone";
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
	for (const Before::Dock &d : b.docks) {
		Vessel *m = g_psys->GetVessel (d.mate.c_str ());
		if (m && !m->KillPending () && d.theirs < (int)m->nDock () && !m->DockMate (d.theirs) && !v->DockMate (d.port)) v->Dock (m, d.port, d.theirs, 2);
	}
	return "";
}

} // namespace shipedit
