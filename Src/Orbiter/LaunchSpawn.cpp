// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// [basebuilder] M6: ships made at run time (LaunchSpawn.h)

#include "LaunchSpawn.h"
#include "Orbiter.h"
#include "Psys.h"
#include "Planet.h"
#include "Base.h"
#include "Vessel.h"
#include "Camera.h"
#include "Log.h"
#include "ShipList.h"
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

extern Orbiter *g_pOrbiter;
extern PlanetarySystem *g_psys;

namespace launch {

bool focusNow = true;
namespace {

std::map<std::string, double> sizes;
const double RUNWAY_HALF = 40.0;  ///< [start] a ship this near its middle line stands on it [m]
const double RUNWAY_CLEAR = 60.0; ///< a runway start: this far from its end, and this clear of other ships [m]

std::string Fmt (const char *f, ...)
{
	char buf[512];
	va_list ap;
	va_start (ap, f);
	vsnprintf (buf, sizeof (buf), f, ap);
	va_end (ap);
	return buf;
}

bool Surface (Planet *pl, std::string &err)
{
	if (!pl) { err = "no body selected"; return false; }
	if (!pl->HasGround ()) { err = std::string (pl->Name ()) + " has no surface"; return false; } // (a gas giant: its floating bases' decks)
	return true;
}

/// a ship at the ground of the body within reach [m] of a place - landed, or not
/// yet (touching down, standing with an engine on, hovering low: within its
/// size and a margin of the ground); null: none
const Vessel *LandedNear (const Planet *pl, const Base *b, double lng, double lat, double reach, const Vessel *self)
{
	const double ground = b->Floating () ? b->Elevation () : pl->GroundElevation (lng, lat); // (the pad's: its deck, or the ground)
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		const Vessel *v = g_psys->GetVessel (i);
		const SurfParam *sp = v->GetSurfParam ();
		if (v == self || !sp || sp->ref != pl || v->KillPending () || v->Destroyed ()) continue;
		if (v->GetStatus () != FLIGHTSTATUS_LANDED && sp->alt > v->Size () + 10.0) continue;
		if (std::fabs (sp->alt0 - ground) > v->Size () + 50.0) continue; // [basebuilder] M7 (on another level: a deck over or under it)
		double dn = (sp->lat - lat) * pl->Size (), de = remainder (sp->lng - lng, 2.0 * PI) * pl->Size () * cos (lat);
		if (std::hypot (dn, de) < reach) return v;
	}
	return nullptr;
}

std::string Name (const std::string &cls, const std::string &name)
{
	if (!name.empty ()) return name;
	return UniqueName (cls, [](const std::string &n) { return g_psys->GetVessel (n.c_str (), true) != nullptr; });
}

/// [start] the lines a ship of the class has in a save when it stands on the ground (Ships.cfg: the gear down)
std::vector<std::string> GroundLines (const std::string &cls)
{
	std::ifstream ifs (std::string (g_pOrbiter->Cfg ()->CfgDirPrm.ConfigDir) + "/Launchpad/Ships.cfg");
	const shiplist::Lists l = shiplist::Parse (ifs);
	const shiplist::Ship *s = shiplist::Find (l.ships, cls);
	return s ? s->ground : std::vector<std::string> ();
}

/// [start] a ship on the ground made as a save makes it, with its own lines
Vessel *FromLines (const std::string &n, const std::string &cls, const VESSELSTATUS2 &vs, const std::vector<std::string> &lines)
{
	std::string text = std::string ("STATUS Landed ") + ((Planet*)vs.rbody)->Name () + "\n";
	if (vs.base) text += std::string ("BASE ") + ((Base*)vs.base)->Name () + Fmt (":%d\n", (int)vs.port + 1);
	else text += Fmt ("POS %.8f %.8f\nHEADING %.4f\n", vs.surf_lng * DEG, vs.surf_lat * DEG, vs.surf_hdg * DEG);
	for (const std::string &s : lines) text += s + "\n";
	std::stringbuf buf (text + "FUEL 1\nEND\n");
	std::ifstream in;
	static_cast<std::ios&> (in).rdbuf (&buf); // (the save's reader takes a file stream)
	Vessel *v = new Vessel (g_psys, n.c_str (), cls.c_str (), in); TRACENEW
	return v;
}

Result Make (const std::string &cls, const std::string &name, VESSELSTATUS2 &vs)
{
	Result r;
	if (name.find_first_of (" \t:") != std::string::npos) { r.err = "names can't contain spaces or colons"; return r; } // (a save could not read it back)
	std::string n = Name (cls, name);
	if (g_psys->GetVessel (n.c_str (), true)) { r.err = "a ship named " + n + " already exists"; return r; }
	std::vector<std::string> lines;
	if (vs.status == 1 && !(vs.base && strchr (((Base*)vs.base)->Name (), ':'))) lines = GroundLines (cls); // (a base's name with a colon could not be read back)
	if (!lines.empty ()) r.v = FromLines (n, cls, vs, lines);
	else { r.v = new Vessel (g_psys, n.c_str (), cls.c_str (), &vs); TRACENEW }
	g_pOrbiter->InsertVessel (r.v);
	if (focusNow) g_pOrbiter->SetFocusObject (r.v);
	LOGOUT ("Launch: %s (%s)", n.c_str (), cls.c_str ());
	g_pOrbiter->LaunchDone ();
	return r;
}

} // namespace

double ClassSize (const std::string &cls)
{
	auto it = sizes.find (cls);
	if (it != sizes.end ()) return it->second;
	VESSELSTATUS2 vs;
	memset (&vs, 0, sizeof (vs));
	vs.version = 2;
	vs.rbody = (OBJHANDLE)g_psys->GetGravObj (0); // (the system's star: a place far from anything; never put in the world)
	vs.rpos = _V(1e13, 0, 0);
	vs.status = 0;
	Vessel *v = new Vessel (g_psys, "launch-size-probe", cls.c_str (), &vs); TRACENEW
	double s = v->Size ();
	delete v;
	return sizes[cls] = s;
}

void Forget ()
{
	sizes.clear ();
}

std::string PadRefusal (Planet *pl, const std::string &base, int pad, const std::string &cls, const Vessel *self)
{
	std::string err;
	if (!Surface (pl, err)) return err;
	Base *b = pl->GetBase (base.c_str ());
	if (!b) return "no base " + base;
	if (pad < 0 || pad >= (int)b->nPad ()) return Fmt ("no pad %d", pad + 1);
	PADSPEC ps;
	double scale = b->GetPadSpec (pad, &ps) ? ps.scale : 1.0;
	const LpadSpec *ls = b->PadStatus (pad);
	double lng, lat;
	b->Pad_EquPos (pad, lng, lat);
	const Vessel *on = LandedNear (pl, b, lng, lat, PAD_HALF * scale, self);
	const Vessel *w = dynamic_cast<const Vessel*> (ls->vessel);
	if (ls->status && !(self && w == self)) {
		return Fmt ("pad %d taken by %s", pad + 1, w ? w->Name () : on ? on->Name () : "a ship");
	}
	if (on) return Fmt ("pad %d taken by %s", pad + 1, on->Name ());
	if (cls.empty ()) return "";
	if (!Vessel::ClassExists (cls.c_str ())) return "ship class " + cls + " not installed";
	double s = ClassSize (cls);
	if (!Fits (s, scale)) return Fmt ("%s is too big for pad %d (%.0f m, pad %.0f m)", cls.c_str (), pad + 1, s, PAD_HALF * scale);
	return "";
}

std::string RunwayRefusal (Planet *pl, const std::string &base, int rwy, int end, const std::string &cls, const Vessel *self)
{
	std::string err;
	if (!Surface (pl, err)) return err;
	Base *b = pl->GetBase (base.c_str ());
	if (!b) return "no base " + base;
	if (rwy < 0 || rwy >= (int)b->nRwy () || end < 0 || end > 1) return Fmt ("no runway %d", rwy + 1);
	if (!cls.empty () && !Vessel::ClassExists (cls.c_str ())) return "ship class " + cls + " not installed";
	const RwySpec *r = b->RwyStatus (rwy);
	double lng, lat, hdg;
	if (end == 0) RunwayStart (r->lng1, r->lat1, r->lng2, r->lat2, pl->Size (), RUNWAY_CLEAR, lng, lat, hdg);
	else RunwayStart (r->lng2, r->lat2, r->lng1, r->lat1, pl->Size (), RUNWAY_CLEAR, lng, lat, hdg);
	if (const Vessel *on = LandedNear (pl, b, lng, lat, RUNWAY_CLEAR, self)) return std::string ("runway taken by ") + on->Name ();
	// [start] (or a ship farther along it: in the way of a takeoff, up to the middle; from there it is the other end's)
	if (end == 0) RunwayStart (r->lng1, r->lat1, r->lng2, r->lat2, pl->Size (), 0.0, lng, lat, hdg);
	else RunwayStart (r->lng2, r->lat2, r->lng1, r->lat1, pl->Size (), 0.0, lng, lat, hdg);
	const double ground = pl->GroundElevation (lng, lat);
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		const Vessel *v = g_psys->GetVessel (i);
		const SurfParam *sp = v->GetSurfParam ();
		if (v == self || !sp || sp->ref != pl || v->GetStatus () != FLIGHTSTATUS_LANDED || v->KillPending () || v->Destroyed ()) continue;
		const double dn = (sp->lat - lat) * pl->Size (), de = remainder (sp->lng - lng, 2.0 * PI) * pl->Size () * cos (lat);
		const double along = dn * cos (hdg) + de * sin (hdg), across = de * cos (hdg) - dn * sin (hdg);
		if (along > 0.0 && along < 0.5 * r->length && std::fabs (across) < RUNWAY_HALF && std::fabs (sp->alt0 - ground) < v->Size () + 50.0)
			return std::string ("runway taken by ") + v->Name ();
	}
	return "";
}

Result OnPad (Planet *pl, const std::string &base, int pad, const std::string &cls, const std::string &name)
{
	Result r;
	if (!(r.err = PadRefusal (pl, base, pad, cls)).empty ()) return r;
	if (cls.empty ()) { r.err = "no ship selected"; return r; }
	Base *b = pl->GetBase (base.c_str ());
	VESSELSTATUS2 vs;
	memset (&vs, 0, sizeof (vs));
	vs.version = 2;
	vs.rbody = (OBJHANDLE)pl;
	vs.base = (OBJHANDLE)b;
	vs.port = pad;
	vs.status = 1;
	b->Pad_EquPos (pad, vs.surf_lng, vs.surf_lat);
	vs.arot.x = 10.0; // (no orientation given: set down level)
	return Make (cls, name, vs);
}

void RunwayPlace (const Planet *pl, const std::string &base, int rwy, int end, double size, double &lng, double &lat, double &hdg)
{
	const RwySpec *rs = const_cast<Planet*> (pl)->GetBase (base.c_str ())->RwyStatus (rwy);
	const double inset = RUNWAY_CLEAR + size;
	if (end == 0) RunwayStart (rs->lng1, rs->lat1, rs->lng2, rs->lat2, pl->Size (), inset, lng, lat, hdg);
	else RunwayStart (rs->lng2, rs->lat2, rs->lng1, rs->lat1, pl->Size (), inset, lng, lat, hdg);
	if (hdg < 0.0) hdg += 2.0 * PI;
}

Result OnRunway (Planet *pl, const std::string &base, int rwy, int end, const std::string &cls, const std::string &name)
{
	Result r;
	if (!(r.err = RunwayRefusal (pl, base, rwy, end, cls)).empty ()) return r;
	if (cls.empty ()) { r.err = "no ship selected"; return r; }
	VESSELSTATUS2 vs;
	memset (&vs, 0, sizeof (vs));
	vs.version = 2;
	vs.rbody = (OBJHANDLE)pl;
	vs.status = 1;
	RunwayPlace (pl, base, rwy, end, ClassSize (cls), vs.surf_lng, vs.surf_lat, vs.surf_hdg);
	vs.arot.x = 10.0;
	return Make (cls, name, vs);
}

std::string GroundRefusal (Planet *pl, double lng, double lat, const std::string &cls, const Vessel *self)
{
	std::string err;
	if (!Surface (pl, err)) return err;
	if (oapiIsWater ((OBJHANDLE)pl, lng, lat)) return "location is on water";
	const double reach = 30.0 + (cls.empty () ? 0.0 : ClassSize (cls));
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		const Vessel *v = g_psys->GetVessel (i);
		const SurfParam *sp = v->GetSurfParam ();
		if (v == self || !sp || sp->ref != pl || v->KillPending () || v->Destroyed () || sp->alt > v->Size () + 10.0) continue;
		double dn = (sp->lat - lat) * pl->Size (), de = remainder (sp->lng - lng, 2.0 * PI) * pl->Size () * cos (lat);
		if (std::hypot (dn, de) < reach + v->Size ()) return std::string ("too close to ") + v->Name ();
	}
	if (!cls.empty () && !Vessel::ClassExists (cls.c_str ())) return "ship class " + cls + " not installed";
	return "";
}

Result OnGround (Planet *pl, double lng, double lat, double hdg, const std::string &cls, const std::string &name)
{
	Result r;
	if (!(r.err = GroundRefusal (pl, lng, lat, cls)).empty ()) return r;
	if (cls.empty ()) { r.err = "no ship selected"; return r; }
	VESSELSTATUS2 vs;
	memset (&vs, 0, sizeof (vs));
	vs.version = 2;
	vs.rbody = (OBJHANDLE)pl;
	vs.status = 1;
	vs.surf_lng = lng, vs.surf_lat = lat;
	vs.surf_hdg = hdg - 2.0 * PI * floor (hdg / (2.0 * PI)); // (0 to 360 deg)
	vs.arot.x = 10.0; // (no orientation given: set down level)
	return Make (cls, name, vs);
}

Result ToOrbit (Planet *pl, const OrbitRequest &q, const std::string &cls, const std::string &name)
{
	Result r;
	if (!pl) { r.err = "no body selected"; return r; }
	if (cls.empty () || !Vessel::ClassExists (cls.c_str ())) { r.err = "ship class " + cls + " not installed"; return r; }
	Vector p, v;
	if (!OrbitState (GGRAV * pl->Mass (), pl->Size (), q, p, v, r.err)) return r;
	Vector gp (mul (pl->RotObliq (), p)), gv (mul (pl->RotObliq (), v)); // (the body's equator, not turning, in the global frame)
	VESSELSTATUS2 vs;
	memset (&vs, 0, sizeof (vs));
	vs.version = 2;
	vs.rbody = (OBJHANDLE)pl;
	vs.status = 0;
	vs.rpos = _V(gp.x, gp.y, gp.z);
	vs.rvel = _V(gv.x, gv.y, gv.z);
	return Make (cls, name, vs);
}

} // namespace launch
