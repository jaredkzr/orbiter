// The DeltaGlider V's trips on its warp drive: the target, what the trip costs there, setting off and letting go, and how
// that is shown. The motion, the drop-out point and the burn are the core's (oapiWarp...); the ring, its field and its
// flywheels: DgvWarpDrive.
#include "DeltaGliderV.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

const double PREPARE = DgvWarpDrive::FALL + DgvWarpDrive::TRAVEL + 115;   // [s] the field down, the ring folded, the ship turned for the burn
const double LIGHT = 299792458.0;

std::string Print (const char *format, double v) { char s[48]; std::snprintf (s, sizeof s, format, v); return s; }

std::string Grouped (double v)                         // 1,234,567
{
	std::string s = Print ("%.0f", v);
	for (int i = (int)s.size () - 3; i > 0; i -= 3) s.insert (i, ",");
	return s;
}

std::string Time (double t)
{
	const long s = std::lround (std::max (0.0, t));
	char b[48];
	if (s < 3600) std::snprintf (b, sizeof b, "%ld:%02ld", s / 60, s % 60);
	else if (s < 172800) std::snprintf (b, sizeof b, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
	else std::snprintf (b, sizeof b, "%.1f days", s / 86400.0);
	return b;
}

} // namespace

OBJHANDLE DeltaGliderV::WarpTarget () const
{
	return warpTarget.empty () ? nullptr : oapiGetGbodyByName ((char*)warpTarget.c_str ());
}

bool DeltaGliderV::SetWarpTarget (const std::string &name)
{
	const OBJHANDLE h = oapiGetGbodyByName ((char*)name.c_str ());
	if (!h || oapiGetObjectType (h) != OBJTP_PLANET || host.CrewLocked ()) return false;
	char s[64];
	oapiGetObjectName (h, s, sizeof s);
	warpTarget = s;
	return true;
}

double DeltaGliderV::DeltaVLeft () const
{
	double fuel = GetPropellantMass (ph_main), m = GetMass ();
	fuel += bay->Hydrogen ();
	return fuel > 0 && m > fuel ? GetThrusterIsp0 (th_main[0]) * std::log (m / (m - fuel)) : 0;
}

// [N] what the main engines give with the ring folded: those whose reactor runs (none: both, to be started for it)
double DeltaGliderV::ArrivalThrust () const
{
	int n = 0;
	for (const char *rx : {"rx1", "rx2"}) n += host.Sys ().Elec ().ReactorState (rx) == osys::Electrical::RxState::On;
	return (n ? n : 2) * mainMax;
}

const char *const DeltaGliderV::PLANNING = "planning";

const WARPPLAN &DeltaGliderV::WarpPlan (bool fresh)
{
	const double now = oapiGetSysTime (), simt = oapiGetSimTime (); // (every second; in fast time more often: the flight moves on)
	const OBJHANDLE h = WarpTarget ();
	const double age = now - planAt;
	if (!fresh && h == planFor && age >= 0 && age < (std::fabs (simt - planSimT) > 20 && !plan.why ? 0.3 : 1)) return plan;
	const double accel = ArrivalThrust () / GetMass (), exhaust = GetThrusterIsp0 (th_main[0]);
	if (fresh) oapiWarpPlan (GetHandle (), h, PREPARE, accel, exhaust, &plan);
	else if (!oapiWarpPlanAhead (GetHandle (), h, PREPARE, accel, exhaust, &plan)) { // (some 10 ms, none to be had up to 50: in the background)
		if (h != planFor || age < 0 || age > 3) plan = WARPPLAN {}, plan.why = PLANNING, planAt = -1e9;  // (the last one is another target's, or of long ago)
		return plan;
	}
	planAt = now, planSimT = simt, planFor = h;
	return plan;
}

const char *DeltaGliderV::WarpGoRefusal (bool fresh)
{
	if (trip.phase) return "under way";
	if (const char *why = WarpRefusal (DgvWarpDrive::Order::Go)) return why;
	if (!WarpTarget ()) return "choose a target";
	const WARPPLAN &p = WarpPlan (fresh);
	if (p.why) return p.why;
	return p.time > DgvWarpDrive::UNDER_WAY ? "out of range" : WarpEnergy () * DgvWarpDrive::UNDER_WAY < p.time ? "charge it first" : nullptr;
}

bool DeltaGliderV::WarpGo (bool on)
{
	if (host.CrewLocked () || Playback ()) return false;
	if (!on) {
		if (!trip.phase) return false;
		oapiWarpDrop (GetHandle ());
		oapiGetWarpState (GetHandle (), &trip);
		Message ("Warp drive: dropped out");
		return host.SetControl ("wd_go", 0);
	}
	const char *why = WarpGoRefusal (true);
	if (!why) why = oapiWarpEngage (GetHandle (), WarpTarget (), PREPARE, ArrivalThrust () / GetMass (), GetThrusterIsp0 (th_main[0]));
	if (why) { Message (std::string ("Warp drive: ") + why); return false; }
	oapiGetWarpState (GetHandle (), &trip);
	return host.SetControl ("wd_go", 1);
}

// each step, after the drive has had its say: what it lets go, the core lets go; what the trip takes, and its end
void DeltaGliderV::WarpTripStep (DgvWarpDrive::Orders &o, double simdt)
{
	auto &el = host.Sys ().Elec ();
	if (trip.phase) {
		const double full = el.AccumulatorCapacity ("warp"), left = el.AccumulatorEnergy ("warp") - full * simdt / DgvWarpDrive::UNDER_WAY;
		el.SetAccumulatorEnergy ("warp", std::max (0.0, left));
		if (!o.go && !Playback ()) {
			oapiWarpDrop (GetHandle ());
			oapiGetWarpState (GetHandle (), &trip);
			if (warp.Why () == DgvWarpDrive::Trouble::None) Message (left <= 0 ? "Warp drive: flywheels empty, dropped out" : "Warp drive: dropped out");
		}
	}
	if (underWay && !trip.phase && trip.arrived) Message ("Warp drive: arrived at " + WarpText ("target"));
	underWay = trip.phase != 0;
	if (!trip.phase && trip.arrived && trip.target && !Playback ()) {        // (past the lowest point: the arrival is over)
		VECTOR3 r, v;
		GetRelativePos (trip.target, r), GetRelativeVel (trip.target, v);
		if (dotp (r, v) >= 0) oapiWarpDrop (GetHandle ());
	}
}

bool DeltaGliderV::WarpPassAhead () const
{
	if (trip.phase || !trip.arrived || !trip.target) return false;
	VECTOR3 r, v;
	GetRelativePos (trip.target, r), GetRelativeVel (trip.target, v);     // (by a small moon its planet still is the reference)
	return dotp (r, v) < 0;
}

std::string DeltaGliderV::WarpText (const std::string &what)
{
	if (what == "target") {
		const OBJHANDLE h = trip.phase || (trip.arrived && warpTarget.empty ()) ? trip.target : WarpTarget ();
		char s[64] = "None";
		if (h) oapiGetObjectName (h, s, sizeof s);
		return s;
	}
	if (what == "distance") return trip.distance < 0.01 * AU ? Grouped (trip.distance * 1e-3) + " km" : Print (trip.distance < AU ? "%.3f AU" : "%.2f AU", trip.distance / AU);
	if (what == "left") return Time (trip.timeLeft);
	if (what == "speed") return trip.speed < 0.01 * LIGHT ? Grouped (trip.speed * 1e-3) + " km/s" : Print (trip.speed < LIGHT ? "%.3f c" : trip.speed < 100 * LIGHT ? "%.1f c" : "%.0f c", trip.speed / LIGHT);
	const WARPPLAN &p = WarpPlan ();
	if (what == "dv") return Print ("%.1f km/s", DeltaVLeft () * 1e-3);
	if (p.why) return WarpTarget () ? "- - -" : "";
	if (what == "burn") return Print ("%.1f km/s", p.burn * 1e-3);
	if (what == "time") return Time (p.time);
	if (what == "height") return Grouped (p.height * 1e-3) + " km";
	if (what == "best") return p.bestIn > 0 ? Print ("%.1f km/s in ", p.bestBurn * 1e-3) + Time (p.bestIn) : "Now";
	return {};
}

bool DeltaGliderV::WarpStrip (const std::string &q, double &v)
{
	const bool idle = !trip.phase;
	if (q == "under_way") v = !idle;
	else if (q == "phase") v = trip.phase;
	else if (q == "arrived") v = trip.arrived ? 1 : 0;
	else if (q == "distance") v = trip.distance;           // [m]
	else if (q == "left") v = trip.timeLeft;               // [s]
	else if (q == "speed") v = trip.speed;                 // [m/s]
	else if (q == "progress") v = trip.progress;
	else if (q == "strength") v = trip.strength;
	else if (q == "dv") v = DeltaVLeft ();                 // [m/s]
	else if (q == "can_go") v = !idle || !WarpGoRefusal ();
	else if (q == "can_target") v = idle;
	else if (q == "pass_ahead") v = WarpPassAhead ();
	// (which lines the payload section shows)
	else if (q == "idle") v = idle;
	else if (q == "ring_out") v = warp.Way () < 1;
	else if (q == "set") v = idle && warp.Way () >= 1;
	else {
		const WARPPLAN &p = WarpPlan ();
		if (q == "burn") v = p.burn;                       // [m/s]
		else if (q == "time") v = p.time;
		else if (q == "height") v = p.height;             // [m] the lowest with the burn flown; without it: pass_height
		else if (q == "pass_height") v = p.passHeight;
		else if (q == "match") v = p.match ? 1 : 0;
		else if (q == "pass") v = p.pass;
		else if (q == "best_in") v = p.bestIn;
		else if (q == "best_burn") v = p.bestBurn;
		else if (q == "short") v = !p.why && p.burn > DeltaVLeft ();   // more than the ship has left
		else return false;
	}
	return true;
}
