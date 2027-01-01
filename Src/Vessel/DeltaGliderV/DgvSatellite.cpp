// A satellite of the DeltaGlider V's bay (see DgvSatellite.h).
#include "DgvSatellite.h"
#include "DgvSatelliteMesh.h"
#include "SystemsHostMfd.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
const double UNFOLD_TIME = 40, TURN_RATE = 3 * RAD, WAIT = 60;   // [s], [rad/s], [s] from the release to the wings
const double WHEEL_FORCE = 2.5;                                  // [N] at 1 m, a couple: 5 N m
const double WHEEL_TANK = 0.001;                                 // [kg]
const double WING_MASS = 25;                                     // [kg] each, for the moments of inertia
}

DgvSatellite::DgvSatellite (VESSEL4 &v_, UINT mesh, const char *systems, double mass_, double size_): v (v_), host (&v_), mass (mass_), size (size_)
{
	using namespace dgvsat;
	host.Load (systems);
	auto turned = [&](Part &p, const VECTOR3 &at, const VECTOR3 &axis, double angle) {
		parts.emplace_back (new MGROUP_ROTATE (mesh, p.grp, p.n, at, axis, (float)angle));
		return parts.back ().get ();
	};
	unfold = v.CreateAnimation (0), drive = v.CreateAnimation (0);
	for (int i = 0; i < 2; i++) {
		const VECTOR3 z = _V(0, 0, i ? -1 : 1);
		ANIMATIONCOMPONENT_HANDLE on = v.AddAnimationComponent (drive, 0, 1, turned (PART[i][0], AXIS, _V(1,0,0), PI2));
		on = v.AddAnimationComponent (unfold, 0, 0.35, turned (PART[i][1], HINGE[i][0], z, -PI05), on);
		for (int k = 0; k < 3; k++) on = v.AddAnimationComponent (unfold, 0.35, 1, turned (PART[i][2 + k], HINGE[i][1 + k], z, k % 2 ? -PI : PI), on);
	}
	Wheels ();
	v.SetCameraOffset (_V(0, 0.2, 0.75));
	SystemsHostMfd::Of of;
	of.host = &host, of.derived = {"ext_power", "wings_out"}, of.status = [this] { return Status (); };
	SystemsHostMfd::Register (&v, of);
}

DgvSatellite::~DgvSatellite () { SystemsHostMfd::Forget (&v); }

void DgvSatellite::Wheels ()
{
	spin = v.CreatePropellantResource (WHEEL_TANK);
	auto pair = [&](THGROUP_TYPE type, const VECTOR3 &at, const VECTOR3 &dir) {
		THRUSTER_HANDLE th[2] = {v.CreateThruster (at, dir, WHEEL_FORCE, spin, 1e9), v.CreateThruster (at * -1.0, dir * -1.0, WHEEL_FORCE, spin, 1e9)};
		v.CreateThrusterGroup (th, 2, type);
	};
	pair (THGROUP_ATT_PITCHUP, _V(0,0,1), _V(0,1,0)), pair (THGROUP_ATT_PITCHDOWN, _V(0,0,1), _V(0,-1,0));
	pair (THGROUP_ATT_YAWLEFT, _V(0,0,1), _V(-1,0,0)), pair (THGROUP_ATT_YAWRIGHT, _V(0,0,1), _V(1,0,0));
	pair (THGROUP_ATT_BANKLEFT, _V(1,0,0), _V(0,1,0)), pair (THGROUP_ATT_BANKRIGHT, _V(1,0,0), _V(0,-1,0));
}

void DgvSatellite::Step (double simt, double simdt, OBJHANDLE ship)
{
	const OBJHANDLE focus = oapiGetFocusObject ();
	double feed = 0, doors = 1, wall = 0;
	if (ship) {
		oapiVesselChannel (ship, "sys:load:sat_feed1", &feed), oapiVesselChannel (ship, "dgv:bay", &doors);
		if (doors < 0.5 && !oapiVesselChannel (ship, "sys:node:hull_up", &wall)) wall = 285;
	}
	host.SetDerived ("ext_power", feed > 0.5);
	host.Enclose (wall);
	host.PreStep (simt, simdt, mass, focus == (ship ? ship : v.GetHandle ()));
	Wings (simdt, ship != nullptr);
	if (host.Active ()) v.SetPropellantMass (spin, host.Sys ().Elec ().LoadPowered ("wheels") ? WHEEL_TANK : 0);
	v.SetEnableFocus (!ship && !v.GroundContact ());
}

void DgvSatellite::Wings (double simdt, bool aboard)
{
	if (!host.Active ()) return;
	const bool held = aboard || v.GroundContact ();
	const double soc = host.Sys ().Elec ().BatterySoc ("bat");
	if (held) alone = 0, host.SetDerived ("wings", 0);
	else if (alone >= 0 && (alone += simdt) >= WAIT && soc > 0) {
		alone = -1;
		for (const char *id : {"wings", "wheels", "radio", "camera"}) host.SetDerived (id, 1);
	}
	const bool want = host.Sys ().Control ("wings") != 0;
	const double wasOut = out, wasTurn = turn;
	auto toward = [&](double angle) {                             // [rad]
		const double d = std::remainder (angle - turn * PI2, PI2), step = TURN_RATE * simdt;
		turn = posangle (turn * PI2 + std::clamp (d, -step, step)) / PI2;
		if (std::fabs (d) <= step && !angle) turn = 0;
	};
	if (soc > 0 || host.Sys ().Elec ().BusPowered ("main")) {
		if (want) out = std::min (1.0, out + simdt / UNFOLD_TIME);
		else if (turn) toward (0);                                // (folded only square to the body)
		else out = std::max (0.0, out - simdt / UNFOLD_TIME);
		if (want && out >= 1) {                                   // the cells look up (+y) with the drives at 0
			VECTOR3 sun, here, s;
			v.GetGlobalPos (here), sun = here;
			if (const OBJHANDLE star = oapiGetLightSource (here)) oapiGetGlobalPos (star, &sun);
			MATRIX3 R;
			v.GetRotationMatrix (R);
			s = unit (tmul (R, sun - here));
			if (std::hypot (s.y, s.z) > 0.02) toward (std::atan2 (s.z, s.y));
			facing = std::max (0.0, s.y * std::cos (turn * PI2) + s.z * std::sin (turn * PI2));
		}
	}
	host.SetDerived ("wings_out", out >= 1);
	if (out != wasOut || fresh) {
		v.SetAnimation (unfold, out);
		const double span = out * dgvsat::SPAN, k = 2 * WING_MASS * span * span / 3 / mass;
		VECTOR3 pmi;
		if (fresh) v.GetPMI (body);
		pmi = body, pmi.y += k, pmi.z += k;
		v.SetPMI (pmi);
		v.SetSize (std::max (size, span + 0.1));
	}
	if (turn != wasTurn || fresh) v.SetAnimation (drive, turn);
	fresh = false;
}

std::string DgvSatellite::Status () const
{
	char s[64];
	if (out <= 0 && alone > 0) std::snprintf (s, sizeof s, "wings     out in %.0f s", WAIT - alone);
	else if (out >= 1) std::snprintf (s, sizeof s, "wings     out, facing %.0f%%", 100 * facing);
	else std::snprintf (s, sizeof s, "wings     %s", out <= 0 ? "folded" : "moving");
	return s;
}

void DgvSatellite::Created ()
{
	if (!host.Active () || sawLines) return;
	host.Sys ().ApplyPreset ("stowed", oapiGetSimTime ());
	host.Sys ().TakeEvents ();
}

bool DgvSatellite::ParseLine (const char *line)
{
	double a, b, c;
	if (std::sscanf (line, "WINGS %lf %lf %lf", &a, &b, &c) == 3) {
		out = std::clamp (a, 0.0, 1.0), turn = b >= 0 && b < 1 ? b : 0, alone = std::min (c, WAIT);
		return true;
	}
	if (!host.ParseLine (line)) return false;
	return sawLines = true;
}

void DgvSatellite::Save (FILEHANDLE scn) const
{
	char s[96];
	std::snprintf (s, sizeof s, "%.6f %.6f %.2f", out, turn, alone);
	oapiWriteScenario_string (scn, (char*)"WINGS", s);
	host.SaveState (scn);
}

int DgvSatellite::Generic (int msgid, void *context)
{
	if (msgid == VMSG_ACTION) return host.Action ((const char*)context) ? 1 : 0;
	VESSELCHANNEL *c = (VESSELCHANNEL*)context;
	if (msgid == VMSG_CHANNEL_SET) return host.SetChannel (c->name, c->value) ? 1 : 0;
	if (msgid != VMSG_CHANNEL_GET) return 0;
	const std::string name = c->name;
	if (name == "sat:wings") { c->value = out; return 1; }
	if (name == "sat:turn") { c->value = turn * PI2; return 1; }
	return host.Channel (name, c->value) ? 1 : 0;
}
