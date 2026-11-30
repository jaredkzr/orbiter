// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [flightlog] Creator mode: the flight log - the recorder of flights
// started from the hangar (FlightLog.h).
//
// Each step (after the vessels' post-steps): the delta-v book, the pilot's
// inputs, the events; ten times a second a row of data for every vessel
// followed. The delta-v book (design 5.1): with the stack's thrust T, its
// other forces A (air), its mass M, gravity g (with the centrifugal pull of
// the turning frame) and its velocity v over the ground (the classic ascent
// book, in the frame turning with the body: the Coriolis force is across v),
//     delivered += |T|/M dt                 (what the engines gave)
//     gained    += d|v|                     (the speed it gained over the ground)
//     gravity   += -g.v^ dt                 (lost to gravity)
//     drag      += -A/M.v^ dt               (lost to the air)
//     steering  += (|T|/M - T/M.v^) dt      (thrust off the velocity)
// so that the four make up the delivered sum (exactly, but for what the
// integrator and separation pushes add). Standing on the ground, the
// thrust is all lost to gravity.
// =======================================================================

#include "FlightLog.h"
#include "FlightFolder.h"
#include "FlightGoals.h"
#include "FlightCard.h"
#include "Hangar.h"
#include "Orbiter.h"
#include "Vessel.h"
#include "SuperVessel.h"
#include "Psys.h"
#include "TimeData.h"
#include "GenericVessel.h"
#include "VesselDefStack.h"
#include "StageModel.h" // (read only: the stage groups, their titles and colours)
#include "Log.h"
#include "zlib.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

extern Orbiter *g_pOrbiter;
extern PlanetarySystem *g_psys;
extern Vessel *g_focusobj;
extern TimeData td;
extern char ScenarioName[256];

namespace creator {
namespace flightlog {

namespace {

using json = nlohmann::ordered_json;

constexpr double SAMPLE_DT = 0.1;          // [s] 10 samples a second
constexpr double FOLLOW_MAX = 50e3;        // [m] a stage further behind is no longer followed
constexpr double LIFTOFF_RISE = 2.0;       // [m] lift-off: this far above where it stood
constexpr double CUTOFF_HOLD = 3.0;        // [s] the stack's engines off this long: a cut-off (a staging gap is shorter)
constexpr double LIVE_DT = 0.25;           // [s] the card's rows
constexpr double KARMAN = 100e3;           // [m] the Karman line: the Earth's edge of space
constexpr double KARMAN_RHO = 5.6e-7;      // [kg/m3] the air at the Earth's Karman line (US Standard Atmosphere 1976)
constexpr double AIRLESS_ORBIT = 10e3;     // [m] in orbit over an airless body: the lowest point at least this high

// the columns every vessel has, then tank:<id> for each tank, then (the ship) SHIP_COLS
const char *const COMMON_COLS[] = {
	"lat", "lng", "alt", "downrange", "airspeed", "groundspeed", "orbspeed", "vspeed",
	"pitch", "bank", "heading", "aoa", "slip", "mass", "thrust", "drag", "lift", "dynp", "mach",
	"load", "loadz", "skintemp", "apoapsis", "periapsis", "main", "retro", "hover" };
const char *const SHIP_COLS[] = {
	"dv_delivered", "dv_gained", "dv_gravity", "dv_drag", "dv_steering",
	"in_main", "in_retro", "in_hover", "in_pitch", "in_yaw", "in_bank", "in_trim", "in_rcsmode", "in_nav", "in_warp" };
// a stack member's rows while it is docked: only what differs from the ship (its motion
// is the ship's: a reader takes the ship's row of the same time, and dalt for its height),
// then tank:<id> for each tank
const char *const DOCKED_COLS[] = { "dalt", "mass", "thrust", "drag", "lift", "skintemp", "main", "retro", "hover", "flags" };
constexpr uint32_t DOCKED_BIT = 0x80000000u; // (a record's count with it: a docked row)
// flags: 1 docked, 2 its engines burn, 4 on the ground, 8 a part of it lost
const char *const NAV_NAMES[8] = { "", "killrot", "hlevel", "prograde", "retrograde", "normal", "antinormal", "holdalt" };

Vessel *Core (OBJHANDLE h) { return h && g_psys && g_psys->isVessel ((Vessel*)h) ? (Vessel*)h : nullptr; }
VECTOR3 V3 (const Vector &a) { return _V(a.x, a.y, a.z); }
Vector Vc (const VECTOR3 &a) { return Vector (a.x, a.y, a.z); }
double Fin (double x) { return std::isfinite (x) ? x : 0.0; }

std::string ReadFile (const std::string &path)
{
	std::ifstream f (path, std::ios::binary);
	std::stringstream ss;
	ss << f.rdbuf ();
	return ss.str ();
}

bool WriteFile (const std::string &path, const std::string &text)
{
	std::string tmp = path + ".tmp";
	{
		std::ofstream f (tmp, std::ios::binary);
		if (!f) return false;
		f << text;
		if (!f.good ()) return false;
	}
	std::error_code ec;
	fs::rename (tmp, path, ec);
	return !ec;
}

// ---------------------------------------------------------------------------
// A vessel followed: the ship, its stack's members (and they after they leave)

struct Track {
	std::string name, member, cls;           // member: "ship" or the stack member's id
	OBJHANDLE h = nullptr;
	bool active = true;                      // sampled (till it comes down, breaks up or falls behind)
	bool gone = false;                       // destroyed or deleted
	bool docked = true;                      // part of the ship's stack
	std::vector<std::string> cols;
	std::vector<std::string> dockedCols;     // (a member: its rows while docked)
	std::vector<PROPELLANT_HANDLE> tanks;    // (the tank:<id> columns, in order)
	double startLat = 0, startLng = 0;       // [deg]
	double startAltGround = 0;               // [m] its height above the ground at the start
	bool airborne = false;                   // has flown (risen well clear of where it stood)
	bool contact = true;
	double lastSpeed = 0, lastVs = 0;
	bool burning = false;
	std::vector<char> lost;                  // parts lost already
	// staging (for the card's bars and the stage goals)
	int ignite = -1, separate = 1 << 20;     // the steps that light it and drop it
	bool parallel = false;                   // burns beside a stage that outlasts it (a booster)
	// its stage group in the Stages workbench (StageModel): one bar per group
	int group = -1;
	bool side = false;                       // a group at the side of a stage (boosters)
	std::string barTitle;                    // its own title, else the workbench's generic name
	unsigned rgb = 0x4FC3F7;                 // the workbench's colour for the group (sRGB)
};

struct Note_ { double t; OBJHANDLE v; NoteKind kind; std::string id, label; bool key; };

struct Flight {
	bool active = false;
	int number = 0;
	std::string flightsDir, dir;             // (relative to the Orbiter folder)
	double t0 = 0;                           // [s] the simulation time it began at
	double simt = 0;
	OBJHANDLE ship = nullptr;
	std::string shipName, title;
	std::vector<Track> tracks;
	gzFile data = nullptr;                   // data.bin (gzip)
	double nextSample = 0, nextFlush = 0, nextWrite = 0, nextLive = 0;
	json head;                               // what is known from the start
	json events = json::array ();
	json restarts = json::array ();
	json resumed;                            // a restart point's state against the one loaded
	std::set<std::string> restartNames;
	// the delta-v book [m/s]
	double dvDel = 0, dvGain = 0, dvGrav = 0, dvDrag = 0, dvSteer = 0;
	double prevSpeed = -1;
	double inSpeed0 = -1, inSpeed = 0;       // [m/s] the speed about the body's centre (not turning with it) at the start, now
	// lift-off, the stack's engines
	bool startedLanded = false, lifted = false;
	double startAltGround = 0;
	bool stackBurning = false, cutPending = false;
	double stackOffT = 0;
	// apoapsis, orbit
	bool climbing = false, inOrbit = false;
	int apoapsides = 0;
	// the pilot's inputs (each step)
	int nav = -1, rcs = -1;
	double warp = -1;
	double thr[3] = {-1, -1, -1};            // main, retro, hover as last logged
	// the summary
	double maxQ = 0, tMaxQ = 0, maxLoad = 0, tMaxLoad = 0, maxAlt = -1e9, maxTemp = 0, maxSpeed = 0;
	bool touched = false, destroyed = false;
	std::string destroyReason;
	bool startOver = false, backToHangar = false;
	// the sequence (for the card, the stage goals)
	std::vector<vdef::stack::Step> steps;
	std::string nextKey = "Space";
	// goals
	std::vector<goals::Goal> goals;
	goals::Facts facts;
	std::set<std::string> jettisoned;
	std::vector<Note_> notes;
	Live live;
};

struct State {
	bool armed = false;
	std::string cls, shipDir;
	Flight f;
	bool flyFromChecked = false;
} S;

Track *Find (OBJHANDLE h)
{
	for (auto &k : S.f.tracks) if (k.h == h) return &k;
	return nullptr;
}

double Now () { return td.SimT1 - S.f.t0; }

// ---------------------------------------------------------------------------
// The vessels' state

// thrust of a vessel's engines (thrusters with at least a fifth of its strongest one's thrust: not its RCS) [N]
double EngineThrust (VESSEL *vi, bool *empty = nullptr)
{
	DWORD n = vi->GetThrusterCount ();
	double fmax = 0;
	for (DWORD i = 0; i < n; i++) fmax = std::max (fmax, vi->GetThrusterMax0 (vi->GetThrusterHandleByIndex (i)));
	double f = 0;
	bool any = false, dry = true;
	for (DWORD i = 0; i < n; i++) {
		THRUSTER_HANDLE th = vi->GetThrusterHandleByIndex (i);
		double f0 = vi->GetThrusterMax0 (th);
		if (f0 <= 0 || f0 < 0.2 * fmax) continue;
		any = true;
		PROPELLANT_HANDLE ph = vi->GetThrusterResource (th);
		if (ph && vi->GetPropellantMass (ph) > 1e-3) dry = false;
		f += vi->GetThrusterLevel (th) * vi->GetThrusterMax (th);
	}
	if (empty) *empty = any && dry;
	return f;
}

// the composite the ship is part of (the ship itself if it is alone)
std::vector<Vessel*> Composite (Vessel *s)
{
	std::vector<Vessel*> c;
	if (!s) return c;
	if (!s->SuperStruct ()) { c.push_back (s); return c; }
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		Vessel *v = g_psys->GetVessel (i);
		if (v->SuperStruct () == s->SuperStruct ()) c.push_back (v);
	}
	return c;
}

bool Docked (Vessel *a, Vessel *b) { return a && b && (a == b || (a->SuperStruct () && a->SuperStruct () == b->SuperStruct ())); }

double SkinTemp (Vessel *v)
{
	VESSEL *vi = v->GetModuleInterface ();
	double t = 0;
	PARTINFO pi;
	for (DWORD i = 0; i < vi->GetPartCount (); i++) if (vi->GetPartInfo (i, &pi) && !(pi.flags & PART_LOST)) t = std::max (t, pi.temp);
	return t;
}

double OrbSpeed (VESSEL *vi)
{
	OBJHANDLE ref = vi->GetGravityRef ();
	if (!ref) return 0;
	VECTOR3 v;
	vi->GetRelativeVel (ref, v);
	return length (v);
}

double Chan (OBJHANDLE h, const char *name)
{
	double x = 0;
	generic_vessel::GetChannel (h, name, x);
	return Fin (x);
}

// the stage's figures for the card and the goals: fuel left (fill), delta-v left [m/s], burn time [s]
struct StageNow { double fuel = 0, cap = 0, dv = 0, burn = 0; bool burning = false; };
StageNow StageFigures (const Track &k, double pushed)
{
	StageNow s;
	Vessel *v = Core (k.h);
	if (!v) return s;
	VESSEL *vi = v->GetModuleInterface ();
	for (PROPELLANT_HANDLE ph : k.tanks) // (its definition's tanks: not the stack's command tank)
		s.fuel += vi->GetPropellantMass (ph), s.cap += vi->GetPropellantMaxMass (ph);
	// its engines (as EngineThrust): the thrust-weighted Isp here, the flow at full thrust
	DWORD n = vi->GetThrusterCount ();
	double fmax = 0, F = 0, mdot = 0;
	for (DWORD i = 0; i < n; i++) fmax = std::max (fmax, vi->GetThrusterMax0 (vi->GetThrusterHandleByIndex (i)));
	for (DWORD i = 0; i < n; i++) {
		THRUSTER_HANDLE th = vi->GetThrusterHandleByIndex (i);
		double f0 = vi->GetThrusterMax0 (th);
		if (f0 <= 0 || f0 < 0.2 * fmax || !vi->GetThrusterResource (th)) continue;
		double f = vi->GetThrusterMax (th), isp = vi->GetThrusterIsp (th);
		if (isp <= 0) continue;
		F += f, mdot += f / isp;
	}
	double isp = mdot > 0 ? F / mdot : 0;
	if (pushed > s.fuel && s.fuel > 0 && isp > 0) s.dv = isp * std::log (pushed / (pushed - s.fuel));
	s.burn = mdot > 0 ? s.fuel / mdot : 0;
	s.burning = k.burning;
	return s;
}

// ---------------------------------------------------------------------------
// flight.json

json VesselState (const Track &k)
{
	json j;
	j["name"] = k.name;
	Vessel *v = Core (k.h);
	if (!v) return j;
	VESSEL *vi = v->GetModuleInterface ();
	double lng = 0, lat = 0, rad = 0;
	vi->GetEquPos (lng, lat, rad);
	j["mass"] = vi->GetMass ();
	j["speed"] = OrbSpeed (vi);
	j["airspeed"] = Fin (vi->GetAirspeed ());
	j["groundspeed"] = Fin (vi->GetGroundspeed ());
	j["lat"] = lat * DEG, j["lng"] = lng * DEG, j["alt"] = Fin (vi->GetAltitude ());
	json tanks = json::object ();
	for (DWORD i = 0; i < vi->GetPropellantCount (); i++) {
		PROPELLANT_HANDLE ph = vi->GetPropellantHandleByIndex (i);
		tanks[std::to_string (i)] = vi->GetPropellantMass (ph);
	}
	j["tanks"] = tanks;
	j["docked"] = k.docked;
	return j;
}

// what the body's turning gives the speed now, for nothing: the speed about its centre
// (inertial) less the speed over the ground (the book's); eastwards from the Cape about
// +400 m/s, northwards little, westwards a loss. Speed over the ground + this = inertial
double FreeFromRotation ()
{
	const Flight &f = S.f;
	return f.inSpeed0 < 0 || f.prevSpeed < 0 ? 0.0 : f.inSpeed - f.prevSpeed;
}

json Summary ()
{
	Flight &f = S.f;
	json s;
	s["duration"] = f.simt - f.t0;
	s["highest"] = f.maxAlt;
	s["topLoad"] = f.maxLoad;
	s["topQ"] = f.maxQ;
	s["hottest"] = f.maxTemp;
	s["topSpeed"] = f.maxSpeed;
	s["dvUsed"] = f.dvDel;
	s["freeFromRotation"] = FreeFromRotation ();   // [m/s] the body's turning's share of the speed
	s["speedInertial"] = f.inSpeed;                // [m/s] about the body's centre, at the end
	s["speedGround"] = f.prevSpeed < 0 ? 0.0 : f.prevSpeed; // [m/s] over the ground, at the end
	s["periapsis"] = f.facts.periapsis;
	s["apoapsis"] = f.facts.apoapsis;
	json fuel = json::object ();
	for (const auto &kv : f.facts.fuelLeft) fuel[kv.first] = kv.second;
	s["fuelLeft"] = fuel;
	return s;
}

std::string Outcome ()
{
	Flight &f = S.f;
	if (f.startOver) return "started over";
	if (f.destroyed) return "destroyed";
	if (f.inOrbit) return "in orbit";
	if (f.touched) return "landed";
	if (f.startedLanded && !f.lifted) return "never left the ground";
	return "in flight";
}

void WriteJson (bool final)
{
	Flight &f = S.f;
	json j = f.head;
	j["status"] = final ? "finished" : "flying";
	j["outcome"] = Outcome ();
	j["ended"] = final;
	json dv;
	dv["delivered"] = f.dvDel, dv["gained"] = f.dvGain, dv["gravity"] = f.dvGrav, dv["drag"] = f.dvDrag, dv["steering"] = f.dvSteer;
	dv["rotation"] = FreeFromRotation (); // (the speed over the ground + rotation: the speed about the body's centre)
	j["dv"] = dv;
	j["summary"] = Summary ();
	j["events"] = f.events;
	j["restarts"] = f.restarts;
	if (!f.resumed.is_null ()) j["resumed"] = f.resumed;
	json gl = json::array ();
	for (const auto &g : f.goals) {
		goals::Result r = goals::Evaluate (g, f.facts);
		json x;
		x["goal"] = goals::Describe (g);
		x["kind"] = g.kind;
		x["status"] = goals::StatusName (r.status);
		x["value"] = r.value;
		gl.push_back (x);
	}
	j["goals"] = gl;
	json tr = json::array ();
	for (const auto &k : f.tracks) {
		json x;
		x["name"] = k.name, x["member"] = k.member, x["class"] = k.cls;
		x["followed"] = k.active, x["docked"] = k.docked, x["gone"] = k.gone;
		x["columns"] = k.cols;
		if (!k.dockedCols.empty ()) x["dockedColumns"] = k.dockedCols;
		tr.push_back (x);
	}
	j["vessels"] = tr;
	WriteFile (f.dir + "/flight.json", j.dump (1) + "\n");
}

void Event (const std::string &type, const Track *k, json extra = json::object ())
{
	Flight &f = S.f;
	json e;
	e["t"] = std::round (Now () * 1000.0) / 1000.0;
	e["type"] = type;
	if (k) e["vessel"] = k->name;
	for (auto it = extra.begin (); it != extra.end (); ++it) e[it.key ()] = it.value ();
	f.events.push_back (e);
	f.nextWrite = 0; // (flight.json soon)
}

// ---------------------------------------------------------------------------
// Restart points: the whole state as a scenario, and each vessel's mass and speed then

void Restart (const std::string &base, const std::string &event)
{
	Flight &f = S.f;
	std::string name = base;
	for (int i = 2; f.restartNames.count (name); i++) name = base + "-" + std::to_string (i);
	f.restartNames.insert (name);
	std::error_code ec;
	std::string rel = f.dir + "/restart/" + name + ".scn";
	std::string path = fs::absolute (rel, ec).string ();
	char desc[256];
	snprintf (desc, sizeof(desc), "Test flight %d of %s: restart point \"%s\" at %.1f s", f.number, S.cls.c_str(), name.c_str(), Now ());
	if (!g_pOrbiter->SaveScenario (path.c_str (), desc, 0)) { LOGOUT_WARN ("Flight log: cannot write the restart point %s", rel.c_str ()); return; }
	json r;
	r["name"] = name, r["event"] = event, r["t"] = std::round (Now () * 1000.0) / 1000.0;
	r["file"] = "restart/" + name + ".scn";
	json vs = json::array ();
	for (const auto &k : f.tracks) if (!k.gone && Core (k.h)) vs.push_back (VesselState (k));
	r["vessels"] = vs;
	f.restarts.push_back (r);
	f.nextWrite = 0;
}

// the stages' figures now, at an event (the stage goals)
void Snapshot (const std::string &event)
{
	auto &at = S.f.facts.at[event];
	for (const auto &kv : S.f.facts.dvLeft) at[kv.first] = { kv.second, S.f.facts.fuelLeft[kv.first] };
}

// ---------------------------------------------------------------------------
// The live figures: the stages, the goals' facts, the card's rows

void UpdateStages ()
{
	Flight &f = S.f;
	Vessel *ship = Core (f.ship);
	// what each docked stage pushes: itself, what leaves after it, the ship
	std::vector<double> mass (f.tracks.size (), 0.0);
	for (size_t i = 0; i < f.tracks.size (); i++) if (Vessel *v = Core (f.tracks[i].h)) mass[i] = v->GetModuleInterface ()->GetMass ();
	f.live.stages.clear ();
	f.facts.dvLeft.clear (), f.facts.fuelLeft.clear ();
	// order: by the step that drops them, the ship last
	std::vector<size_t> order;
	for (size_t i = 0; i < f.tracks.size (); i++) order.push_back (i);
	std::stable_sort (order.begin (), order.end (), [&](size_t a, size_t b) {
		auto key = [&](size_t i) { return f.tracks[i].member == "ship" ? (1 << 30) : f.tracks[i].separate; };
		return key (a) < key (b);
	});
	// one bar per stage group of the Stages workbench (StageModel: boosters of one class
	// at one stage together), in its title and colour
	std::map<int, size_t> grouped;
	char buf[64];
	for (size_t i : order) {
		const Track &k = f.tracks[i];
		double pushed = 0;
		if (k.docked && !k.gone)
			for (size_t j = 0; j < f.tracks.size (); j++) {
				const Track &o = f.tracks[j];
				if (!o.docked || o.gone) continue;
				if (j == i || o.member == "ship" || (k.member != "ship" && o.separate > k.separate)) pushed += mass[j];
			}
		StageNow s = StageFigures (k, k.docked ? pushed : mass[i]);
		f.facts.dvLeft[k.member] = s.dv;
		f.facts.fuelLeft[k.member] = s.cap > 0 ? s.fuel / s.cap : 0;
		if (k.member == "ship") { // [impl18] "the last stage": the ship's stores still attached (its dropped stages' left out)
			const vdef::VesselDef *def = generic_vessel::DefOf (k.h);
			Vessel *v = Core (k.h);
			double fu = 0, ca = 0;
			for (size_t t = 0; v && def && t < k.tanks.size () && t < def->tanks.size (); t++) {
				std::vector<std::string> from;
				auto fr = def->tanks[t].extra.find ("from");
				if (fr != def->tanks[t].extra.end () && fr->is_array ()) for (const auto &x : *fr) if (x.is_string ()) from.push_back (x.get<std::string> ());
				bool gone = !from.empty ();
				for (const auto &x : from) if (!f.facts.partsLost.count (x)) gone = false;
				if (gone) continue;
				VESSEL *vi = v->GetModuleInterface ();
				fu += vi->GetPropellantMass (k.tanks[t]), ca += vi->GetPropellantMaxMass (k.tanks[t]);
			}
			f.facts.fuelLeft["last"] = ca > 0 ? fu / ca : 0;
			f.facts.dvLeft["last"] = s.dv;
		}
		if (s.cap <= 0) continue; // (nothing to burn: no bar)
		bool timed = k.parallel || k.side; // (boosters: burn time, they burn beside a stage that outlasts them)
		if (k.group >= 0 && grouped.count (k.group)) { // (the group's other pieces: one bar, their fuel together)
			Live::StageRow &r = f.live.stages[grouped[k.group]];
			r.fuel += s.fuel, r.cap += s.cap;
			r.fill = r.cap > 0 ? r.fuel / r.cap : 0;
			r.burning = r.burning || s.burning;
			continue;
		}
		Live::StageRow r;
		r.label = k.barTitle;
		r.rgb = k.rgb;
		r.fuel = s.fuel, r.cap = s.cap;
		r.fill = s.cap > 0 ? s.fuel / s.cap : 0;
		r.burning = s.burning;
		r.gone = !k.docked || k.gone;
		if (r.gone) r.value = k.gone ? "broke up" : "separated";
		else if (s.fuel <= 1e-3) r.value = "empty";
		else if (timed) { snprintf (buf, sizeof(buf), "%.0f s left", s.burn); r.value = buf; }
		else { snprintf (buf, sizeof(buf), s.dv >= 1000 ? "%.2f km/s" : "%.0f m/s", s.dv >= 1000 ? s.dv / 1000 : s.dv); r.value = buf; }
		if (k.group >= 0) grouped[k.group] = f.live.stages.size ();
		f.live.stages.push_back (r);
	}
	(void)ship;
}

std::string HowItRuns (const std::string &expr)
{
	// a few plain words for the common conditions, the expression itself else
	double x = 0;
	char ch[128];
	if (expr.find ("tank:") != std::string::npos && (expr.find ("<= 0") != std::string::npos || expr.find ("< 0.0") != std::string::npos || expr.find ("== 0") != std::string::npos))
		return "(by itself when empty)";
	if (sscanf (expr.c_str (), " alt > %lf", &x) == 1) { snprintf (ch, sizeof(ch), "(by itself above %.0f km)", x / 1000); return ch; }
	return "(or by itself: " + expr + ")";
}

void UpdateLive ()
{
	Flight &f = S.f;
	UpdateStages ();
	f.facts.t = Now ();
	goals::Latch (f.goals, f.facts); // [impl16]
	f.live.goals.clear ();
	for (const auto &g : f.goals) {
		goals::Result r = goals::Evaluate (g, f.facts);
		f.live.goals.push_back ({ goals::Describe (g), r.value, (int)r.status });
	}
	f.live.armed = f.ship ? generic_vessel::ArmedActions (f.ship) : std::vector<std::string> (); // [impl13]
	f.live.hasSequence = !f.steps.empty ();
	if (f.live.hasSequence) {
		int next = (int)Chan (f.ship, "stage:step");
		f.live.nextKey = f.nextKey;
		if (next >= (int)f.steps.size ()) { f.live.next = "Sequence done"; f.live.nextHow.clear (); }
		else {
			const auto &st = f.steps[next];
			f.live.next = std::to_string (next + 1) + "  " + (st.label.empty () ? st.id : st.label);
			f.live.nextHow = st.autoWhen.empty () ? "" : HowItRuns (st.autoWhen);
		}
	}
}

// ---------------------------------------------------------------------------
// Each step

void Book (Vessel *ship)
{
	// (in the frame turning with the body it flies over: the classic ascent book;
	// there the Coriolis force is across the velocity and adds nothing to its
	// speed, the centrifugal one joins gravity)
	Flight &f = S.f;
	VESSEL *si = ship->GetModuleInterface ();
	OBJHANDLE ref = si->GetSurfaceRef ();
	if (!ref) return;
	double dt = td.SimDT;
	VECTOR3 vr, vi;
	if (!si->GetGroundspeedVector (FRAME_GLOBAL, vr)) return;
	Vector v = Vc (vr);
	double speed = v.length ();
	si->GetRelativeVel (ref, vi); // (inertial: for the summary's "free from the body's rotation")
	f.inSpeed = length (vi);
	if (f.inSpeed0 < 0) f.inSpeed0 = f.inSpeed;
	if (f.prevSpeed < 0) { f.prevSpeed = speed; return; }
	// the stack's thrust and other forces (global frame), its mass
	Vector T, A;
	double M = 0;
	for (Vessel *c : Composite (ship)) {
		Vector t;
		c->GetThrustVector (t);
		T += mul (c->GRot (), t);
		A += mul (c->GRot (), c->Flin_induced () - t);
		M += c->GetModuleInterface ()->GetMass ();
	}
	if (M <= 0) return;
	Vector aT = T / M, aA = A / M;
	double del = aT.length () * dt;
	f.dvDel += del;
	bool onGround = (si->GetFlightStatus () & 1) || (f.startedLanded && !f.lifted);
	if (onGround || speed < 1e-3) {
		f.dvGrav += del; // (held against its weight)
	} else {
		Vector vh = v / speed;
		VECTOR3 rp;
		si->GetRelativePos (ref, rp);
		Vector r = Vc (rp);
		double rl = r.length ();
		Vector g = r * (-GGRAV * oapiGetMass (ref) / (rl * rl * rl));
		double per = oapiGetPlanetPeriod (ref);
		if (per != 0) { // (the centrifugal acceleration of the turning frame)
			MATRIX3 R;
			oapiGetRotationMatrix (ref, &R);
			Vector w = Vc (mul (R, _V(0, 1, 0))) * (2.0 * PI / per);
			g -= crossp (w, crossp (w, r));
		}
		f.dvGain += speed - f.prevSpeed;
		f.dvGrav -= dotp (g, vh) * dt;
		f.dvDrag -= dotp (aA, vh) * dt;
		f.dvSteer += (aT.length () - dotp (aT, vh)) * dt;
	}
	f.prevSpeed = speed;
}

void Inputs (Vessel *ship)
{
	Flight &f = S.f;
	VESSEL *si = ship->GetModuleInterface ();
	// navigation modes, the RCS mode, time acceleration: each change
	int nav = 0;
	for (int m = 1; m <= 7; m++) if (si->GetNavmodeState (m)) nav |= 1 << m;
	if (f.nav >= 0 && nav != f.nav)
		for (int m = 1; m <= 7; m++) {
			bool a = (f.nav >> m) & 1, b = (nav >> m) & 1;
			if (a != b) Event ("input", nullptr, {{"what", "nav"}, {"mode", NAV_NAMES[m]}, {"on", b}});
		}
	f.nav = nav;
	int rcs = si->GetAttitudeMode ();
	if (f.rcs >= 0 && rcs != f.rcs) {
		static const char *R[3] = { "off", "rotation", "translation" };
		Event ("input", nullptr, {{"what", "rcs"}, {"mode", R[std::clamp (rcs, 0, 2)]}});
	}
	f.rcs = rcs;
	// (a change and the steps of a ramp that follows it: one event, its time when it began)
	auto coalesce = [&](const char *what, double value) {
		if (!f.events.empty ()) {
			json &last = f.events.back ();
			if (last.value ("type", "") == "input" && last.value ("what", "") == what && Now () - last.value ("tEnd", last.value ("t", 0.0)) < 0.5) {
				last["value"] = value;
				last["tEnd"] = std::round (Now () * 1000.0) / 1000.0;
				return;
			}
		}
		Event ("input", nullptr, {{"what", what}, {"value", value}});
	};
	double warp = oapiGetTimeAcceleration ();
	if (f.warp >= 0 && std::fabs (warp - f.warp) > 1e-6 * f.warp) coalesce ("warp", warp);
	f.warp = warp;
	static const THGROUP_TYPE G[3] = { THGROUP_MAIN, THGROUP_RETRO, THGROUP_HOVER };
	static const char *GN[3] = { "main", "retro", "hover" };
	for (int i = 0; i < 3; i++) {
		double x = si->GetThrusterGroupLevel (G[i]);
		if (f.thr[i] < 0) { f.thr[i] = x; continue; }
		if (std::fabs (x - f.thr[i]) >= 0.05 || ((x == 0 || x == 1) && x != f.thr[i])) {
			coalesce (GN[i], x);
			f.thr[i] = x;
		}
	}
}

// Orbit reached: the lowest point at or above the edge of space. The Earth's is the
// Karman line, 100 km above its mean radius; another body with air has the height
// where its air is as thin as the Earth's at the Karman line (found once per body);
// an airless body, 10 km
double SpaceLine (OBJHANDLE body)
{
	static std::map<OBJHANDLE, double> known;
	if (!body) return KARMAN;
	auto it = known.find (body);
	if (it != known.end ()) return it->second;
	char nm[64] = "";
	oapiGetObjectName (body, nm, sizeof(nm));
	double h = AIRLESS_ORBIT;
	if (!strcmp (nm, "Earth")) h = KARMAN;
	else if (oapiPlanetHasAtmosphere (body)) {
		const double R = oapiGetSize (body);
		ATMPARAM prm;
		double lo = 0, hi = 2000e3; // (bisect: the density falls with height)
		oapiGetPlanetAtmParams (body, R + hi, &prm);
		if (prm.rho >= KARMAN_RHO) h = hi;
		else {
			for (int i = 0; i < 60; i++) {
				double mid = 0.5 * (lo + hi);
				oapiGetPlanetAtmParams (body, R + mid, &prm);
				(prm.rho > KARMAN_RHO ? lo : hi) = mid;
			}
			h = std::max (hi, AIRLESS_ORBIT);
		}
	}
	known[body] = h;
	return h;
}

void Detect (Vessel *ship)
{
	Flight &f = S.f;
	double t = Now ();
	for (auto &k : f.tracks) {
		if (!k.active) continue;
		Vessel *v = Core (k.h);
		if (!v || v->Destroyed ()) {
			k.gone = true, k.active = false;
			json x;
			if (v) x["reason"] = v->DestroyReason ();
			Event (k.member == "ship" ? "destroyed" : "broke up", &k, x);
			if (k.member == "ship") f.destroyed = true, f.destroyReason = v ? v->DestroyReason () : "";
			continue;
		}
		VESSEL *vi = v->GetModuleInterface ();
		bool docked = Docked (v, Core (f.ship));
		if (k.docked && !docked && k.member != "ship") { k.docked = false; Event ("left", &k, {{"detail", "no longer docked to the ship"}}); }
		// parts lost (jettisons are their own events)
		DWORD np = vi->GetPartCount ();
		if (k.lost.size () != np) k.lost.assign (np, 0);
		PARTINFO pi;
		for (DWORD i = 0; i < np; i++) {
			if (k.lost[i] || !vi->GetPartInfo (i, &pi) || !(pi.flags & PART_LOST)) continue;
			k.lost[i] = 1;
			if (k.member == "ship") f.facts.partsLost.insert (pi.name);
			if (!f.jettisoned.count (k.name + "/" + pi.name)) Event ("part lost", &k, {{"part", pi.name}});
		}
		// engines out
		bool empty = false;
		double F = EngineThrust (vi, &empty);
		bool burning = F > 1.0;
		if (k.burning && !burning) Event ("engine out", &k, {{"detail", empty ? "out of propellant" : "shut down"}});
		if (!k.burning && burning && k.member != "ship") Event ("engine on", &k);
		k.burning = burning;
		// down: touchdown or splashdown (the first contact after flying), and its speed
		bool contact = vi->GroundContact () || (vi->GetFlightStatus () & 1);
		double altg = vi->GetAltitude (ALTMODE_GROUND);
		if (!contact && altg > k.startAltGround + 10.0) k.airborne = true;
		bool own = k.member == "ship" || !k.docked; // (a stage still docked comes down with the ship)
		if (contact && !k.contact && k.airborne && own) {
			double elev = vi->GetAltitude () - altg; // (the ground's height: under the sea, a splashdown)
			double lng = 0, lat = 0, rad = 0;
			vi->GetEquPos (lng, lat, rad);
			json x;
			x["speed"] = k.lastSpeed, x["vspeed"] = k.lastVs, x["lat"] = lat * DEG, x["lng"] = lng * DEG;
			Event (elev < -1.0 && std::fabs (vi->GetAltitude ()) < 20.0 ? "splashdown" : "touchdown", &k, x);
			if (k.member == "ship" && !f.touched) {
				f.touched = true;
				f.facts.touched = true;
				f.facts.touchLat = lat * DEG, f.facts.touchLng = lng * DEG, f.facts.touchSpeed = k.lastSpeed;
				OBJHANDLE sr = vi->GetSurfaceRef ();
				f.facts.bodyRadius = sr ? oapiGetSize (sr) : 6.371e6;
				char nm[64] = "";
				if (sr) oapiGetObjectName (sr, nm, sizeof(nm));
				f.facts.touchBody = nm;
			}
			if (k.member != "ship") { k.active = false; Event ("came down", &k, x); }
		}
		k.contact = contact;
		VECTOR3 gs;
		k.lastSpeed = vi->GetGroundspeed ();
		k.lastVs = vi->GetGroundspeedVector (FRAME_HORIZON, gs) ? gs.y : 0.0;
		// a stage gone far behind
		if (k.member != "ship" && !k.docked && ship && v->GPos ().dist (ship->GPos ()) > FOLLOW_MAX) {
			k.active = false;
			Event ("left behind", &k, {{"distance", v->GPos ().dist (ship->GPos ())}});
		}
	}
	if (!ship || ship->Destroyed ()) return;
	VESSEL *si = ship->GetModuleInterface ();
	// lift-off
	if (f.startedLanded && !f.lifted && !(si->GetFlightStatus () & 1) && si->GetAltitude (ALTMODE_GROUND) > f.startAltGround + LIFTOFF_RISE) {
		f.lifted = true;
		Event ("liftoff", Find (f.ship));
		Snapshot ("liftoff");
		Restart ("liftoff", "liftoff");
	}
	// the stack's engines: cut-off once they have been off a while
	double F = 0;
	for (Vessel *c : Composite (ship)) F += EngineThrust (c->GetModuleInterface ());
	bool burning = F > 1.0;
	if (f.stackBurning && !burning) { f.cutPending = true; f.stackOffT = t; }
	if (burning) f.cutPending = false;
	if (f.cutPending && t - f.stackOffT >= CUTOFF_HOLD) {
		f.cutPending = false;
		json x;
		x["t"] = std::round (f.stackOffT * 1000.0) / 1000.0; // (when they went off)
		Event ("cutoff", Find (f.ship), x);
		Snapshot ("cutoff");
		Restart ("cutoff", "cutoff");
	}
	f.stackBurning = burning;
	// apoapsis (coasting), orbit
	double vs = 0;
	VECTOR3 gs;
	if (si->GetGroundspeedVector (FRAME_HORIZON, gs)) vs = gs.y;
	bool flying = !(si->GetFlightStatus () & 1) && si->GetAltitude () > 1000.0;
	if (vs > 2.0) f.climbing = true;
	if (f.climbing && vs <= 0.0 && flying && !burning) {
		f.climbing = false;
		Event ("apoapsis", Find (f.ship), {{"alt", si->GetAltitude ()}});
		if (f.apoapsides++ == 0) { Snapshot ("apoapsis"); Restart ("apoapsis", "apoapsis"); }
	}
	double pe = Chan (f.ship, "periapsis"), ap = Chan (f.ship, "apoapsis");
	OBJHANDLE ref = si->GetGravityRef ();
	bool orbit = flying && ap > 0 && pe >= SpaceLine (ref);
	if (orbit && !f.inOrbit) {
		Event ("orbit", Find (f.ship), {{"periapsis", pe}, {"apoapsis", ap}});
		Snapshot ("orbit");
	}
	f.inOrbit = orbit;
	char nm[64] = "";
	if (ref) oapiGetObjectName (ref, nm, sizeof(nm));
	f.facts.body = nm;
	f.facts.orbit = orbit;
	f.facts.periapsis = pe, f.facts.apoapsis = ap;
	// the summary's maxima (the ship)
	double q = si->GetDynPressure (), load = std::hypot (Chan (f.ship, "load"), Chan (f.ship, "loadz"));
	if (q > f.maxQ) f.maxQ = q, f.tMaxQ = t;
	if (f.lifted || !f.startedLanded) if (load > f.maxLoad) f.maxLoad = load, f.tMaxLoad = t;
	f.maxAlt = std::max (f.maxAlt, si->GetAltitude ());
	f.maxTemp = std::max (f.maxTemp, SkinTemp (ship));
	f.maxSpeed = std::max (f.maxSpeed, OrbSpeed (si));
	f.facts.maxQ = f.maxQ, f.facts.maxLoad = f.maxLoad, f.facts.maxAlt = f.maxAlt, f.facts.maxTemp = f.maxTemp;
	f.facts.t = Now ();
	goals::Latch (f.goals, f.facts); // [impl16] (an orbit reached stays reached: "reached at T+625 s")
}

void Notes ()
{
	Flight &f = S.f;
	std::vector<Note_> notes;
	notes.swap (f.notes);
	for (const auto &n : notes) {
		Track *k = Find (n.v);
		json x;
		x["id"] = n.id;
		if (!n.label.empty ()) x["label"] = n.label;
		x["key"] = n.key;
		switch (n.kind) {
		case STEP: {
			int i = 0;
			for (size_t j = 0; j < f.steps.size (); j++) if (f.steps[j].id == n.id) i = (int)j + 1;
			x["step"] = i;
			x["by"] = n.key ? "key" : "itself";
			if (n.key) x["keyName"] = f.nextKey;
			Event ("step", k, x);
			Snapshot (n.id);
			Restart ("step-" + n.id, "step");
			break;
		}
		case SEPARATE: Event ("separate", k, x); break;
		case JETTISON:
			if (k) f.jettisoned.insert (k->name + "/" + n.id);
			Event ("jettison", k, x);
			break;
		case ACTION: Event ("action", k, x); break;
		}
	}
}

void Write (uint32_t vessel, uint32_t n, const std::vector<float> &out)
{
	uint32_t hdr[2] = { vessel, n };
	double t = Now ();
	gzwrite (S.f.data, hdr, sizeof(hdr));
	gzwrite (S.f.data, &t, sizeof(t));
	// (the values' bytes by plane: every value's first byte, then their second ...: the
	// exponents side by side compress far better)
	std::vector<unsigned char> b (4 * out.size ());
	const unsigned char *p = (const unsigned char*)out.data ();
	for (size_t k = 0; k < out.size (); k++) for (int j = 0; j < 4; j++) b[j * out.size () + k] = p[4 * k + j];
	gzwrite (S.f.data, b.data (), (unsigned)b.size ());
}

void Sample (Track &k)
{
	Flight &f = S.f;
	Vessel *v = Core (k.h);
	if (!v) return;
	VESSEL *vi = v->GetModuleInterface ();
	std::vector<float> out;
	out.reserve (k.cols.size ());
	auto put = [&](double x) { out.push_back ((float)Fin (x)); };
	Vessel *ship = Core (f.ship);
	if (k.member != "ship" && k.docked && ship && !ship->Destroyed ()) { // (docked: what differs from the ship)
		VECTOR3 th;
		vi->GetThrustVector (th);
		put (vi->GetAltitude () - ship->GetModuleInterface ()->GetAltitude ());
		put (vi->GetMass ()); put (length (th)); put (vi->GetDrag ()); put (vi->GetLift ()); put (SkinTemp (v));
		put (vi->GetThrusterGroupLevel (THGROUP_MAIN)); put (vi->GetThrusterGroupLevel (THGROUP_RETRO)); put (vi->GetThrusterGroupLevel (THGROUP_HOVER));
		int flags = 1 | (k.burning ? 2 : 0) | ((vi->GroundContact () || (vi->GetFlightStatus () & 1)) ? 4 : 0);
		for (char l : k.lost) if (l) flags |= 8;
		put (flags);
		for (PROPELLANT_HANDLE ph : k.tanks) {
			double m = ph ? vi->GetPropellantMaxMass (ph) : 0;
			put (m > 0 ? vi->GetPropellantMass (ph) / m : 0.0);
		}
		if (out.size () == k.dockedCols.size ()) Write ((uint32_t)(&k - f.tracks.data ()), (uint32_t)out.size () | DOCKED_BIT, out);
		return;
	}
	double lng = 0, lat = 0, rad = 0;
	OBJHANDLE sr = vi->GetEquPos (lng, lat, rad);
	put (lat * DEG); put (lng * DEG); put (vi->GetAltitude ());
	put (goals::Distance (k.startLat, k.startLng, lat * DEG, lng * DEG, sr ? oapiGetSize (sr) : 6.371e6));
	put (vi->GetAirspeed ()); put (vi->GetGroundspeed ()); put (OrbSpeed (vi));
	VECTOR3 gs;
	put (vi->GetGroundspeedVector (FRAME_HORIZON, gs) ? gs.y : 0.0);
	put (vi->GetPitch () * DEG); put (vi->GetBank () * DEG);
	double hdg = 0;
	put (oapiGetHeading (k.h, &hdg) ? hdg * DEG : 0.0);
	put (vi->GetAOA () * DEG); put (vi->GetSlipAngle () * DEG);
	put (vi->GetMass ());
	VECTOR3 th;
	vi->GetThrustVector (th);
	put (length (th)); put (vi->GetDrag ()); put (vi->GetLift ());
	put (vi->GetDynPressure ()); put (vi->GetMachNumber ());
	put (Chan (k.h, "load")); put (Chan (k.h, "loadz"));
	put (SkinTemp (v));
	put (Chan (k.h, "apoapsis")); put (Chan (k.h, "periapsis"));
	put (vi->GetThrusterGroupLevel (THGROUP_MAIN)); put (vi->GetThrusterGroupLevel (THGROUP_RETRO)); put (vi->GetThrusterGroupLevel (THGROUP_HOVER));
	for (PROPELLANT_HANDLE ph : k.tanks) {
		double m = ph ? vi->GetPropellantMaxMass (ph) : 0;
		put (m > 0 ? vi->GetPropellantMass (ph) / m : 0.0);
	}
	if (k.member == "ship") {
		put (f.dvDel); put (f.dvGain); put (f.dvGrav); put (f.dvDrag); put (f.dvSteer);
		put (vi->GetThrusterGroupLevel (THGROUP_MAIN)); put (vi->GetThrusterGroupLevel (THGROUP_RETRO)); put (vi->GetThrusterGroupLevel (THGROUP_HOVER));
		auto axis = [&](THGROUP_TYPE a, THGROUP_TYPE b) { return vi->GetThrusterGroupLevel (a) - vi->GetThrusterGroupLevel (b); };
		put (axis (THGROUP_ATT_PITCHUP, THGROUP_ATT_PITCHDOWN));
		put (axis (THGROUP_ATT_YAWRIGHT, THGROUP_ATT_YAWLEFT));
		put (axis (THGROUP_ATT_BANKRIGHT, THGROUP_ATT_BANKLEFT));
		put (vi->GetControlSurfaceLevel (AIRCTRL_ELEVATORTRIM));
		put (vi->GetAttitudeMode ());
		put (f.nav < 0 ? 0 : f.nav);
		put (oapiGetTimeAcceleration ());
	}
	if (out.size () != k.cols.size ()) return; // (cannot happen: the columns are made with the same rules)
	Write ((uint32_t)(&k - f.tracks.data ()), (uint32_t)out.size (), out);
}

Track MakeTrack (Vessel *v, const std::string &member)
{
	Track k;
	k.h = (OBJHANDLE)v;
	k.name = v->Name ();
	k.cls = v->ClassName ();
	k.member = member;
	VESSEL *vi = v->GetModuleInterface ();
	for (const char *c : COMMON_COLS) k.cols.push_back (c);
	const vdef::VesselDef *def = generic_vessel::DefOf (k.h);
	for (DWORD i = 0; i < vi->GetPropellantCount (); i++) {
		std::string id = def && i < def->tanks.size () ? def->tanks[i].id : std::to_string (i);
		if (def && i >= def->tanks.size ()) continue; // (the stack's command tank: not the ship's)
		k.cols.push_back ("tank:" + id);
		k.tanks.push_back (vi->GetPropellantHandleByIndex (i));
	}
	if (member != "ship") {
		for (const char *c : DOCKED_COLS) k.dockedCols.push_back (c);
		for (const auto &c : k.cols) if (c.compare (0, 5, "tank:") == 0) k.dockedCols.push_back (c);
	}
	if (member == "ship") for (const char *c : SHIP_COLS) k.cols.push_back (c);
	double lng = 0, lat = 0, rad = 0;
	vi->GetEquPos (lng, lat, rad);
	k.startLat = lat * DEG, k.startLng = lng * DEG;
	k.contact = vi->GroundContact () || (vi->GetFlightStatus () & 1);
	k.startAltGround = vi->GetAltitude (ALTMODE_GROUND);
	k.airborne = !k.contact && k.startAltGround > 50.0; // (made in flight: it has flown)
	k.burning = EngineThrust (vi) > 1.0;
	k.docked = true;
	return k;
}

// a member's place in the sequence: the step that lights it, the one that drops it; boosters
void Staging (Flight &f, const vdef::stack::Stack &stack)
{
	// how deep each member sits under the ship (the joints as a tree)
	std::map<std::string, int> depth{{"ship", 0}};
	for (size_t pass = 0; pass < stack.joints.size () + 1; pass++)
		for (const auto &j : stack.joints) {
			if (depth.count (j.a.member) && !depth.count (j.b.member)) depth[j.b.member] = depth[j.a.member] + 1;
			else if (depth.count (j.b.member) && !depth.count (j.a.member)) depth[j.a.member] = depth[j.b.member] + 1;
		}
	// a joint's leaving end, and what hangs from it
	auto below = [&](const std::string &top) {
		std::set<std::string> s{top};
		for (bool grew = true; grew; ) {
			grew = false;
			for (const auto &j : stack.joints) {
				const std::string &a = j.a.member, &b = j.b.member;
				if (s.count (a) && !s.count (b) && depth[b] > depth[a]) s.insert (b), grew = true;
				if (s.count (b) && !s.count (a) && depth[a] > depth[b]) s.insert (a), grew = true;
			}
		}
		return s;
	};
	for (size_t i = 0; i < f.steps.size (); i++)
		for (const auto &e : f.steps[i].effects) {
			if (e.op == "ignite")
				for (const auto &t : e.targets)
					for (auto &k : f.tracks) if (k.member == t && k.ignite < 0) k.ignite = (int)i;
			if (e.op == "separate")
				for (const auto &t : e.targets)
					if (const vdef::stack::Joint *j = stack.FindJoint (t)) {
						std::string leaving = depth[j->a.member] > depth[j->b.member] ? j->a.member : j->b.member;
						for (const std::string &m : below (leaving))
							for (auto &k : f.tracks) if (k.member == m) k.separate = std::min (k.separate, (int)i);
					}
		}
	for (auto &k : f.tracks) {
		if (k.member == "ship" || k.ignite < 0) continue;
		for (const auto &o : f.tracks)
			if (&o != &k && o.member != "ship" && o.ignite == k.ignite && o.separate > k.separate) k.parallel = true;
	}
}

// the bars' titles and colours: the Stages workbench's stage groups (StageModel), each
// under its own title (a member's meta.title, "<ship's title>: " left off), the
// workbench's generic name ("Stage 1", "Boosters") only for an untitled one, in the
// workbench's colour (StageModel's ColourRgb, by Group::colour: the cards' own)

std::string OwnTitle (std::string t, const std::string &shipTitle)
{
	if (!shipTitle.empty () && t.size () > shipTitle.size () && t.compare (0, shipTitle.size (), shipTitle) == 0) {
		size_t k = shipTitle.size ();
		while (k < t.size () && (t[k] == ':' || t[k] == '-' || t[k] == ' ' || t[k] == ',')) k++;
		if (k > shipTitle.size () && k < t.size ()) t = t.substr (k);
	}
	if (!t.empty () && t[0] >= 'a' && t[0] <= 'z') t[0] = (char)(t[0] - 'a' + 'A');
	return t;
}

void Titles (Flight &f, const vdef::VesselDef &def)
{
	std::map<std::string, const vdef::VesselDef*> members;
	for (const auto &k : f.tracks)
		if (k.member != "ship") if (const vdef::VesselDef *d = generic_vessel::DefOf (k.h)) members[k.member] = d;
	stages::Model m = stages::Build (def, members); // (its pointers live only here: the members may go)
	for (auto &k : f.tracks) {
		const vdef::VesselDef *d = generic_vessel::DefOf (k.h);
		std::string own = d ? d->meta.title : std::string ();
		if (!m.Staged ()) { k.barTitle = "Fuel", k.rgb = stages::ColourRgb (0); continue; } // (one vessel: its fuel; [stages] StageModel's palette)
		int g = m.GroupOfMember (k.member);
		if (g < 0 || g >= (int)m.groups.size ()) { k.barTitle = own.empty () ? k.member : OwnTitle (own, f.title); continue; }
		const stages::Group &G = m.groups[g];
		k.group = g;
		k.side = !G.axial && !G.ship;
		k.rgb = stages::ColourRgb (G.colour); // [stages] (StageModel's palette)
		if (own.empty ()) k.barTitle = G.title;
		else {
			k.barTitle = k.member == "ship" ? own : OwnTitle (own, f.title);
			if (G.pieces.size () > 1) k.barTitle += " x" + std::to_string (G.pieces.size ());
		}
	}
}

// the definitions as flown: the ship's file and its members' (def/<sub>/vessel.def)
json CopyDefs (Flight &f, const vdef::stack::Stack &stack)
{
	std::vector<std::pair<std::string, std::string>> files;
	std::string shipPath = generic_vessel::DefPath (S.cls.c_str ());
	files.push_back ({ "vessel.def", ReadFile (shipPath) });
	std::set<std::string> done;
	for (const auto &m : stack.members) {
		if (!done.insert (m.cls).second) continue;
		std::string sub = m.cls.compare (0, S.cls.size () + 1, S.cls + "/") == 0 ? m.cls.substr (S.cls.size () + 1) : m.cls;
		std::string p = generic_vessel::DefPath (m.cls.c_str ());
		if (!p.empty ()) files.push_back ({ sub + "/vessel.def", ReadFile (p) });
	}
	json list = json::array ();
	std::error_code ec;
	for (const auto &fl : files) {
		std::string p = f.dir + "/def/" + fl.first;
		fs::create_directories (fs::path (p).parent_path (), ec);
		WriteFile (p, fl.second);
		list.push_back (fl.first);
	}
	json d;
	d["files"] = list;
	d["hash"] = flightfolder::Hash (files);
	return d;
}

// a restart point's state against the state just loaded (flown on from it)
void Resumed (Flight &f, const std::string &scn)
{
	// .../flights/<n>/restart/<name>.scn
	fs::path p (scn);
	if (p.parent_path ().filename () != "restart") return;
	std::string name = p.stem ().string ();
	fs::path fdir = p.parent_path ().parent_path ();
	int from = atoi (fdir.filename ().string ().c_str ());
	json src = json::parse (ReadFile ((fdir / "flight.json").string ()), nullptr, false);
	json fr;
	fr["flight"] = from, fr["restart"] = name;
	f.head["from"] = fr;
	f.live.fromRestart = true;
	if (src.is_discarded () || !src.contains ("restarts")) return;
	for (const auto &r : src["restarts"]) {
		if (r.value ("name", "") != name) continue;
		fr["event"] = r.value ("event", ""), fr["t"] = r.value ("t", 0.0);
		f.head["from"] = fr;
		f.live.fromWhat = "flight " + std::to_string (from) + ", " + name;
		json cmp = json::array ();
		for (const auto &rv : r["vessels"]) {
			json x;
			x["name"] = rv.value ("name", "");
			x["massThen"] = rv.value ("mass", 0.0), x["speedThen"] = rv.value ("speed", 0.0);
			for (const auto &k : f.tracks)
				if (k.name == x["name"].get<std::string> () && Core (k.h)) {
					json now = VesselState (k);
					x["mass"] = now["mass"], x["speed"] = now["speed"];
				}
			cmp.push_back (x);
		}
		f.resumed = cmp;
		// [impl18] the goals met before this point stay met (an orbit reached before the pod's separation)
		double tr = r.value ("t", 0.0);
		for (const auto &sg : src.value ("goals", json::array ())) {
			if (sg.value ("status", std::string ()) != "met") continue;
			std::string was = sg.value ("value", std::string ());
			double at = -1;
			if (sscanf (was.c_str (), "reached at T+%lf", &at) != 1 && was.rfind ("met in flight", 0) != 0) continue;
			if (at > tr + 1e-6) continue; // (met after the point: this flight must meet it again)
			for (const auto &g : f.goals)
				if (goals::Latched (g) && goals::Describe (g) == sg.value ("goal", std::string ()))
					f.facts.carried[goals::Key (g)] = at >= 0 ? "met in flight " + std::to_string (from) + " at T+" + std::to_string ((int)std::lround (at)) + " s" : was;
		}
	}
}

void Begin ()
{
	Flight &f = S.f;
	Vessel *ship = g_focusobj;
	if (!ship || !generic_vessel::DefOf ((OBJHANDLE)ship)) { LOGOUT_WARN ("Flight log: the focus is not a definition ship: not recorded"); return; }
	f = Flight ();
	f.flightsDir = FlightsDir (S.shipDir);
	std::error_code ec;
	fs::create_directories (f.flightsDir, ec);
	f.number = flightfolder::Next (f.flightsDir);
	f.dir = f.flightsDir + "/" + std::to_string (f.number);
	fs::create_directories (f.dir + "/restart", ec);
	if (ec) { LOGOUT_ERR ("Flight log: cannot make %s", f.dir.c_str ()); return; }
	std::vector<int> pruned = flightfolder::Prune (f.flightsDir);
	f.ship = (OBJHANDLE)ship;
	f.shipName = ship->Name ();
	f.t0 = td.SimT1;
	f.simt = td.SimT1;
	const vdef::VesselDef *def = generic_vessel::DefOf (f.ship);
	f.title = def->meta.title.empty () ? S.cls : def->meta.title;
	// the vessels: the ship, its stack's members (named <ship>-<id>)
	vdef::stack::Stack stack;
	vdef::stack::Read (*def, stack, f.steps);
	f.tracks.push_back (MakeTrack (ship, "ship"));
	for (const auto &m : stack.members) {
		OBJHANDLE h = oapiGetVesselByName ((char*)(f.shipName + "-" + m.id).c_str ());
		if (Vessel *v = Core (h)) {
			f.tracks.push_back (MakeTrack (v, m.id));
			f.tracks.back ().docked = Docked (v, ship);
		}
	}
	for (const auto &a : def->actions) for (const auto &e : a.effects) if (e.op == "stage") f.nextKey = a.keys.empty () ? "" : a.keys[0];
	Staging (f, stack);
	Titles (f, *def);
	// where it stands, the goals
	VESSEL *si = ship->GetModuleInterface ();
	f.startedLanded = (si->GetFlightStatus () & 1) != 0;
	f.startAltGround = si->GetAltitude (ALTMODE_GROUND);
	f.maxAlt = si->GetAltitude ();
	std::string gtext = ReadFile (f.flightsDir + "/goals.json");
	if (!gtext.empty ()) {
		std::string err;
		if (!goals::Read (gtext, f.goals, err)) LOGOUT_WARN ("Flight log: %s/goals.json: %s", f.flightsDir.c_str (), err.c_str ());
	}
	// flight.json's fixed part
	std::string scn = g_pOrbiter->ScnPath (ScenarioName);
	time_t now = time (nullptr);
	char when[32];
	strftime (when, sizeof(when), "%Y-%m-%dT%H:%M:%S", localtime (&now));
	f.head["format"] = 1;
	f.head["flight"] = f.number;
	f.head["class"] = S.cls;
	f.head["title"] = f.title;
	f.head["ship"] = f.shipName;
	f.head["when"] = when;
	f.head["mjd"] = td.MJD1;
	f.head["simt0"] = f.t0;
	f.head["scenario"] = scn;
	f.head["starred"] = false;
	f.head["defs"] = CopyDefs (f, stack);
	f.head["hash"] = f.head["defs"]["hash"];
	json start;
	json vs = json::array ();
	for (const auto &k : f.tracks) vs.push_back (VesselState (k));
	start["vessels"] = vs;
	start["landed"] = f.startedLanded;
	start["step"] = (int)Chan (f.ship, "stage:step");
	char nm[64] = "";
	if (OBJHANDLE sr = si->GetSurfaceRef ()) oapiGetObjectName (sr, nm, sizeof(nm));
	start["body"] = nm;
	f.head["start"] = start;
	f.head["sampleRate"] = 1.0 / SAMPLE_DT;
	{ // the card's stage bars: their titles and colours (the Stages workbench's groups)
		json st = json::array ();
		std::map<int, size_t> seen;
		for (const auto &k : f.tracks) {
			if (k.group >= 0 && seen.count (k.group)) { st[seen[k.group]]["members"].push_back (k.member); continue; }
			char rgb[8];
			snprintf (rgb, sizeof(rgb), "#%06X", k.rgb & 0xFFFFFF);
			json x;
			x["title"] = k.barTitle, x["colour"] = rgb, x["members"] = json::array ({ k.member });
			if (k.group >= 0) seen[k.group] = st.size ();
			st.push_back (x);
		}
		f.head["stages"] = st;
	}
	f.head["fromRestart"] = false;
	fs::copy_file (scn, f.dir + "/start.scn", fs::copy_options::overwrite_existing, ec);
	Resumed (f, scn);
	if (f.head.contains ("from")) f.head["fromRestart"] = true;
	if (!pruned.empty ()) {
		json pr = json::array ();
		for (int n : pruned) pr.push_back (n);
		f.head["pruned"] = pr;
	}
	f.data = gzopen ((f.dir + "/data.bin").c_str (), "wb6");
	if (!f.data) { LOGOUT_ERR ("Flight log: cannot write %s/data.bin", f.dir.c_str ()); return; }
	gzwrite (f.data, flightfolder::MAGIC, 8);
	f.active = true;
	f.live = Live ();
	f.live.number = f.number;
	f.live.title = f.title;
	if (f.head.contains ("from")) {
		f.live.fromRestart = true;
		f.live.fromWhat = "flight " + std::to_string (f.head["from"].value ("flight", 0)) + ", " + f.head["from"].value ("restart", std::string ());
	}
	Event ("start", &f.tracks[0], {{"landed", f.startedLanded}});
	for (auto &k : f.tracks) Sample (k);
	f.nextSample = SAMPLE_DT;
	UpdateLive ();
	WriteJson (false);
	LOGOUT ("Flight log: recording test flight %d of %s into %s", f.number, S.cls.c_str (), f.dir.c_str ());
	ShowCard ();
}

void Finish ()
{
	Flight &f = S.f;
	if (!f.active) return;
	HideCard ();
	f.simt = td.SimT1;
	if (f.maxQ > 0) Event ("max q", Find (f.ship), {{"t", f.tMaxQ}, {"q", f.maxQ}});
	if (f.maxLoad > 0) Event ("max load", Find (f.ship), {{"t", f.tMaxLoad}, {"g", f.maxLoad}});
	// (the events in time order: max q and max load were found after the fact)
	std::stable_sort (f.events.begin (), f.events.end (), [](const json &a, const json &b) { return a.value ("t", 0.0) < b.value ("t", 0.0); });
	Snapshot ("end");
	f.facts.ended = true;
	f.facts.t = f.simt - f.t0;
	Event ("end", Find (f.ship), {{"outcome", Outcome ()}});
	if (f.data) { gzclose (f.data); f.data = nullptr; }
	WriteJson (true);
	LOGOUT ("Flight log: test flight %d ended (%s), %.1f s; delta-v delivered %.1f m/s = gained %.1f + gravity %.1f + drag %.1f + steering %.1f",
		f.number, Outcome ().c_str (), f.simt - f.t0, f.dvDel, f.dvGain, f.dvGrav, f.dvDrag, f.dvSteer);
	f.active = false;
}

} // namespace

// =======================================================================

std::string FlightsDir (const std::string &shipDir) { return shipDir + "/flights"; }

void Arm (const std::string &cls, const std::string &shipDir)
{
	S.armed = true;
	S.cls = cls;
	S.shipDir = shipDir;
}

void Disarm ()
{
	if (S.f.active) Finish ();
	S.armed = false;
}

bool Recording () { return S.f.active; }

const Live &Current () { return S.f.live; }

void SessionStarted ()
{
	if (H().inSession) {
		// (test automation: ORBITER_CREATOR_FLY_FROM=<scenario>, once, when the hangar first opens)
		if (!S.flyFromChecked) {
			S.flyFromChecked = true;
			if (const char *e = getenv ("ORBITER_CREATOR_FLY_FROM")) if (*e) FlyFrom (e);
		}
		return;
	}
	if (!S.armed) return;
	Begin ();
}

void Step ()
{
	Flight &f = S.f;
	if (!f.active) return;
	f.simt = td.SimT1;
	Vessel *ship = Core (f.ship);
	if (ship && ship->Destroyed ()) ship = nullptr;
	if (ship) {
		Book (ship);
		Inputs (ship);
	}
	Notes ();
	Detect (ship);
	double t = Now ();
	if (t >= f.nextSample - 1e-6) {
		for (auto &k : f.tracks) if (k.active && !k.gone) Sample (k);
		f.nextSample += SAMPLE_DT;
		if (f.nextSample <= t + 1e-6) f.nextSample = t + SAMPLE_DT; // (large steps: time acceleration)
	}
	if (t >= f.nextLive) { UpdateLive (); f.nextLive = t + LIVE_DT; }
	if (t >= f.nextFlush) { gzflush (f.data, Z_SYNC_FLUSH); f.nextFlush = t + 5.0; } // (a log readable up to here if Orbiter stops)
	if (t >= f.nextWrite) { WriteJson (false); f.nextWrite = t + 5.0; }
}

void SessionEnding ()
{
	Finish ();
}

void Note (OBJHANDLE vessel, NoteKind kind, const std::string &id, const std::string &label, bool byKey)
{
	if (!S.f.active) return;
	S.f.notes.push_back ({ Now (), vessel, kind, id, label, byKey });
}

void StartOver ()
{
	if (!S.f.active || g_pOrbiter->RootScenario ().empty ()) return;
	S.f.startOver = true;
	g_pOrbiter->RequestRelaunch (g_pOrbiter->RootScenario ()); // (the flight's start, or its restart point)
}

void BackToHangar ()
{
	if (!S.f.active) return;
	S.f.backToHangar = true;
	g_pOrbiter->PlatformCloseRequest ();
}

bool FlyFrom (const std::string &scenario)
{
	Hangar &h = H();
	std::error_code ec;
	if (!h.inSession || !fs::exists (scenario, ec)) { LOGOUT_WARN ("Flight log: cannot fly from %s", scenario.c_str ()); return false; }
	h.flight = fs::absolute (scenario, ec).string ();
	h.outcome = Hangar::FLY;
	LOGOUT ("Flight log: flying on from %s", h.flight.c_str ());
	return true;
}

} // namespace flightlog
} // namespace creator
