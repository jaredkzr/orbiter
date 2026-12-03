// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// The behaviour of a vessel definition: channels, animations, actions,
// bindings, scenario lines (see GenericBehaviour.h, Doc/VesselDef.md).

#include "GenericBehaviour.h"
#include "VesselDefCockpit.h" // [panels] (nav:<mode>)
#include "VesselDefStack.h" // [stacks]
#include "Log.h"
#include "MenuInfoBar.h" // [creator] (flightevent: a refused key's message)
#include "Creator/FlightLog.h" // [flightlog] (the test flight's log: action keys)
#include "Vessel.h" // [impl18] (chuteOpen: the time acceleration's limit)
#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

using namespace vdef;

namespace generic_vessel {

// (the key table of VesselDefExpr is in DirectInput scan codes, as OAPI_KEY_*)
static_assert(OAPI_KEY_G == 0x22 && OAPI_KEY_NUMPAD0 == 0x52 && OAPI_KEY_DECIMAL == 0x53 && OAPI_KEY_F12 == 0x58 && OAPI_KEY_DELETE == 0xD3,
	"VesselDefExpr's key codes are OAPI_KEY_* codes");

namespace {

int AnimSound (const std::string &s)
{
	if (s == "motor") return AUDIO_ANIM_MOTOR;
	if (s == "door") return AUDIO_ANIM_DOOR;
	if (s == "gear") return AUDIO_ANIM_GEAR;
	return AUDIO_ANIM_NONE;
}

bool IEq (const char *a, const char *b)
{
	for (; *a && *b; a++, b++) if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
	return *a == *b;
}

} // namespace

// =======================================================================

Behaviour::Behaviour (VESSEL4 *v, const VesselDef &def, const Tables &t)
: v(v), def(def), t(t)
{
	// animations: which ones the core runs
	std::map<std::string, bool> acted;
	for (const auto &a : def.actions)
		for (const auto &e : a.effects) {
			if (e.op == "thrusterGroup" || e.op == "lua") continue;
			std::string tg = e.target;
			if (tg.compare(0, 5, "anim:") == 0) tg = tg.substr(5);
			acted[tg] = true;
		}
	for (const auto &a : def.animations) {
		Anim x;
		x.def = &a;
		auto it = t.animIdx->find(a.id);
		x.idx = it != t.animIdx->end() ? it->second : 0;
		x.operated = a.duration || a.start || acted.count(a.id) || !a.legacyKey.empty();
		x.state = x.target = a.start ? *a.start : a.initial;
		x.speed = a.duration && *a.duration > 0 ? 1.0 / *a.duration : 0.0;
		anims.push_back(x);
	}
	for (const auto &w : def.switches) switches.push_back(w.initial);
	states = States(def);

	// actions
	for (const auto &a : def.actions) {
		Act x;
		x.def = &a;
		for (const auto &k : a.keys) {
			Key key; std::string err;
			if (ParseKey(k, key, err)) x.keys.push_back(key);
			else LOGOUT_WARN("Vessel class %s: action %s: %s", def.className.c_str(), a.id.c_str(), err.c_str());
		}
		Compile(a.enabledWhen, x.enabled, "actions/" + a.id + "/enabledWhen");
		auto arm = a.extra.find("arm"); // [impl13]
		if (arm != a.extra.end() && arm->is_object()) {
			x.armSpeed = arm->value("speed", 0.0);
			x.armAlt = arm->value("alt", 0.0);
		}
		actions.push_back(std::move(x));
	}

	// bindings
	for (const auto &d : def.aero.dragElements) {
		Bound b;
		Compile(d.channel, b, "aero/dragElements/" + d.id + "/channel");
		drag.push_back(std::move(b));
	}
	if (t.levels)
		for (const auto &l : *t.levels) {
			Bound b;
			if (Compile(l.expr, b, l.what)) { levels.push_back({std::move(b), l.slot}); levelPart.push_back(l.part); } // ([m0] its part)
		}
	for (const auto &s : def.gear.sets) {
		GearSet g;
		g.fallback = s.when.empty() || s.when == "default";
		if (!g.fallback) Compile(s.when, g.when, "gear/sets/" + s.id + "/when");
		for (const auto &p : s.points) {
			TOUCHDOWNVTX tv;
			tv.pos = _V(p.pos[0] - t.cg[0], p.pos[1] - t.cg[1], p.pos[2] - t.cg[2]);
			tv.stiffness = p.stiffness; tv.damping = p.damping; tv.mu = p.mu; tv.mu_lng = p.muLng;
			g.vtx.push_back(tv);
		}
		gearSets.push_back(std::move(g));
	}
	for (const auto &d : def.docks) {
		if (d.requires_.empty()) continue;
		auto it = t.dockH->find(d.id);
		if (it == t.dockH->end()) continue;
		DockGate g;
		g.h = it->second;
		if (Compile(d.requires_, g.req, "docks/" + d.id + "/requires")) docks.push_back(std::move(g));
	}
	for (const auto &l : def.lights) {
		if (l.onWhen.empty() && l.intensityChannel.empty()) continue;
		LightBind b;
		auto bi = t.beaconH->find(l.id);
		if (bi != t.beaconH->end()) b.beacon = bi->second;
		auto li = t.lightH->find(l.id);
		if (li != t.lightH->end()) b.le = li->second;
		if (!b.beacon && !b.le) continue;
		if (t.lightPart) { auto lp = t.lightPart->find(l.id); if (lp != t.lightPart->end()) b.part = lp->second; } // [m0]
		Compile(l.onWhen, b.on, "lights/" + l.id + "/on");
		Compile(l.intensityChannel, b.intensity, "lights/" + l.id + "/intensity");
		lights.push_back(std::move(b));
	}
}

// -----------------------------------------------------------------------
// [m0b] The felt acceleration (vessel frame) [m/s^2], as an accelerometer
// reads it: the change of velocity over the last step less gravity's. (The
// core's force vector misses the ground's push while the contact solver
// holds a vessel on its points.) At rest on the ground the ground carries
// the weight: minus gravity's acceleration.

VECTOR3 Behaviour::Felt () const
{
	VECTOR3 W;
	double m = v->GetMass();
	if (m <= 0 || !v->GetWeightVector(W)) return _V(0, 0, 0);
	VECTOR3 g = W / m;
	if ((v->GetFlightStatus() & 1) || !feltOk) return -g;
	return feltDv - g;
}

void Behaviour::StepFelt (double simdt)
{
	// [flightlog] the step in which time acceleration changes is not measured: the
	// core integrates its state over another length than the clock moves (at rest in
	// orbit the felt load jumped to 8.6 g going from 10x to 1x, 0.9 g from 1x to 10x);
	// the last measurement holds, the next step measures again
	VECTOR3 vel;
	v->GetGlobalVel(vel);
	double warp = oapiGetTimeAcceleration();
	bool warped = feltWarp > 0 && std::fabs(warp - feltWarp) > 1e-9 * warp;
	if (feltT >= 0 && simdt > 0 && (!warped || !feltOk)) {
		MATRIX3 R;
		v->GetRotationMatrix(R);
		feltDv = tmul(R, (vel - feltVel) / simdt); // (global -> vessel frame)
		feltOk = true;
	}
	feltVel = vel;
	feltT = simdt;
	feltWarp = warp;
}

// -----------------------------------------------------------------------
// Channels

Behaviour::Ref Behaviour::Resolve (const std::string &name) const
{
	Ref r;
	static const struct { const char *n; Ref::Kind k; } flight[] = {
		{"landed", Ref::LANDED}, {"contact", Ref::CONTACT}, {"dynp", Ref::DYNP},
		{"alt", Ref::ALT}, {"mach", Ref::MACH}, {"airspeed", Ref::AIRSPEED},
		{"groundspeed", Ref::GROUNDSPEED}, {"aoa", Ref::AOA},
		// [m0]
		{"vspeed", Ref::VSPEED}, {"pitch", Ref::PITCH}, {"bank", Ref::BANK}, {"heading", Ref::HEADING},
		{"load", Ref::LOAD}, {"loadz", Ref::LOADZ}, {"apoapsis", Ref::APOAPSIS}, {"periapsis", Ref::PERIAPSIS},
		{"met", Ref::MET}, {"dv", Ref::DV}
	};
	for (const auto &f : flight) if (name == f.n) { r.kind = f.k; return r; }
	if (name == "rcsmode") { r.kind = Ref::RCSMODE; return r; } // [panels]
	if (name == "stage:step" || name.compare(0, 6, "stack:") == 0 || name.compare(0, 10, "crossfeed:") == 0) { // [stacks] (VesselStack.cpp's) [r19] crossfeed:<thruster>
		r.kind = Ref::STACK;
		r.i = (int)(std::find(stackNames.begin(), stackNames.end(), name) - stackNames.begin());
		if (r.i == (int)stackNames.size()) stackNames.push_back(name);
		return r;
	}
	size_t c = name.find(':');
	if (c == std::string::npos) return r;
	std::string kind = name.substr(0, c), id = name.substr(c + 1);
	if (kind == "anim") {
		for (size_t i = 0; i < anims.size(); i++) if (anims[i].def->id == id) { r.kind = Ref::ANIM; r.i = (int)i; }
	} else if (kind == "switch") {
		for (size_t i = 0; i < def.switches.size(); i++) if (def.switches[i].id == id) { r.kind = Ref::SWITCH; r.i = (int)i; }
	} else if (kind == "state") {
		for (size_t i = 0; i < states.size(); i++) if (states[i].id == id) { r.kind = Ref::STATE; r.i = (int)i; }
	} else if (kind == "thruster") {
		auto it = t.thrusterH->find(id);
		if (it != t.thrusterH->end()) { r.kind = Ref::THRUSTER; r.h = it->second; }
	} else if (kind == "tank") {
		auto it = t.tankH->find(id);
		if (it != t.tankH->end()) { r.kind = Ref::TANK; r.h = it->second; }
	} else if (kind == "dock") {
		auto it = t.dockH->find(id);
		if (it != t.dockH->end()) { r.kind = Ref::DOCK; r.h = it->second; }
	} else if (kind == "nav") { // [panels] a navigation mode (1 while on)
		if (int m = vdef::cockpit::NavMode(id)) { r.kind = Ref::NAV; r.i = m; }
	} else if (kind == "part") { // [m0] 1 while attached
		for (size_t i = 0; i < def.parts.size(); i++) if (def.parts[i].id == id) { r.kind = Ref::PART; r.i = (int)i; }
	} else if (kind == "group") {
		if (Group(id)) { r.kind = Ref::GROUP; r.h = Group(id); }
		// (a standard group is set by its type: the core's attitude commands, gimbals)
		if (id == "main") r.i = THGROUP_MAIN;
		else if (id == "retro") r.i = THGROUP_RETRO;
		else if (id == "hover") r.i = THGROUP_HOVER;
		else for (int g = 0; g < 12; g++) if (id == RCS_GROUPS[g]) r.i = THGROUP_ATT_PITCHUP + g;
	}
	return r;
}

THGROUP_HANDLE Behaviour::Group (const std::string &name) const
{
	if (name == "main") return v->GetThrusterGroupHandle(THGROUP_MAIN);
	if (name == "retro") return v->GetThrusterGroupHandle(THGROUP_RETRO);
	if (name == "hover") return v->GetThrusterGroupHandle(THGROUP_HOVER);
	for (int i = 0; i < 12; i++) if (name == RCS_GROUPS[i]) return v->GetThrusterGroupHandle((THGROUP_TYPE)(THGROUP_ATT_PITCHUP + i));
	auto it = t.userGroupH->find(name);
	return it != t.userGroupH->end() ? it->second : NULL;
}

double Behaviour::Value (const Ref &r) const
{
	switch (r.kind) {
	case Ref::ANIM:     return anims[r.i].state;
	case Ref::SWITCH:   return switches[r.i];
	case Ref::STATE:    return states[r.i].value;
	case Ref::THRUSTER: return v->GetThrusterLevel((THRUSTER_HANDLE)r.h);
	case Ref::GROUP:    return v->GetThrusterGroupLevel((THGROUP_HANDLE)r.h);
	case Ref::TANK: {
		double m = v->GetPropellantMaxMass((PROPELLANT_HANDLE)r.h);
		return m > 0 ? v->GetPropellantMass((PROPELLANT_HANDLE)r.h) / m : 0.0;
	}
	case Ref::DOCK:     return v->GetDockStatus((DOCKHANDLE)r.h) ? 1.0 : 0.0;
	case Ref::LANDED:   return (v->GetFlightStatus() & 1) ? 1.0 : 0.0;
	case Ref::CONTACT:  return v->GroundContact() ? 1.0 : 0.0;
	case Ref::DYNP:     return v->GetDynPressure();
	case Ref::ALT:      return v->GetAltitude();
	case Ref::MACH:     return v->GetMachNumber();
	case Ref::AIRSPEED: return v->GetAirspeed();
	case Ref::GROUNDSPEED: return v->GetGroundspeed();
	// [m0]
	case Ref::VSPEED: {
		VECTOR3 g;
		return v->GetGroundspeedVector(FRAME_HORIZON, g) ? g.y : 0.0;
	}
	case Ref::PITCH:    return v->GetPitch() * DEG;
	case Ref::BANK:     return v->GetBank() * DEG;
	case Ref::HEADING: {
		double h = 0;
		return oapiGetHeading(v->GetHandle(), &h) ? h * DEG : 0.0;
	}
	case Ref::LOAD: case Ref::LOADZ: { // (the felt acceleration, as an accelerometer: Felt)
		VECTOR3 a = Felt();
		return (r.kind == Ref::LOAD ? a.y : a.z) / 9.80665; // (standard g)
	}
	case Ref::AOA:      return v->GetAOA() * DEG; // ([m0b] degrees, as the other angles)
	case Ref::APOAPSIS: case Ref::PERIAPSIS: {
		double d = 0;
		OBJHANDLE ref = r.kind == Ref::APOAPSIS ? v->GetApDist(d) : v->GetPeDist(d);
		if (!ref) return 0.0;
		if (r.kind == Ref::APOAPSIS) {
			ELEMENTS el;
			if (!v->GetElements(ref, el) || el.e >= 1.0 || !std::isfinite(d) || d <= 0) return -1.0; // (an open orbit)
		}
		return d - oapiGetSize(ref);
	}
	case Ref::MET:      return metOn ? simNow - metStart : 0.0;
	case Ref::DV: { // (the main engines: their tanks burnt, at their vacuum Isp)
		DWORD n = v->GetGroupThrusterCount(THGROUP_MAIN);
		double fsum = 0, msum = 0, prop = 0;
		std::vector<PROPELLANT_HANDLE> seen;
		for (DWORD i = 0; i < n; i++) {
			THRUSTER_HANDLE th = v->GetGroupThruster(THGROUP_MAIN, i);
			double f = v->GetThrusterMax0(th), isp = v->GetThrusterIsp0(th);
			if (f <= 0 || isp <= 0) continue;
			PROPELLANT_HANDLE ph = v->GetThrusterResource(th);
			if (!ph) continue;
			fsum += f, msum += f / isp;
			if (std::find(seen.begin(), seen.end(), ph) == seen.end()) { seen.push_back(ph); prop += v->GetPropellantMass(ph); }
		}
		double m = v->GetMass();
		if (msum <= 0 || prop <= 0 || m <= prop) return 0.0;
		return fsum / msum * std::log(m / (m - prop));
	}
	case Ref::PART:     return Lost(r.i) ? 0.0 : 1.0;
	case Ref::STACK: { double x = 0.0; if (stackChannel) stackChannel(stackNames[r.i], x); return x; } // [stacks]
	case Ref::NAV:      return v->GetNavmodeState(r.i) ? 1.0 : 0.0; // [panels]
	case Ref::RCSMODE:  return (double)v->GetAttitudeMode(); // [panels]
	default:            return 0.0;
	}
}

bool Behaviour::Compile (const std::string &text, Bound &b, const std::string &what)
{
	std::string err;
	if (!b.e.Parse(text, err)) {
		LOGOUT_WARN("Vessel class %s: %s: %s", def.className.c_str(), what.c_str(), err.c_str());
		return false;
	}
	b.refs.clear();
	for (const auto &ch : b.e.Channels()) {
		Ref r = Resolve(ch);
		if (r.kind == Ref::NONE) LOGOUT_WARN("Vessel class %s: %s: unknown channel \"%s\" (reads 0)", def.className.c_str(), what.c_str(), ch.c_str());
		b.refs.push_back(r);
	}
	return true;
}

double Behaviour::Eval (const Bound &b) const
{
	return b.e.Eval([&](int i) { return Value(b.refs[i]); });
}

// [panels] the panels' expressions
int Behaviour::Watch (const std::string &text, const std::string &what)
{
	watches.emplace_back();
	if (!Compile(text, watches.back(), what)) { watches.pop_back(); return -1; }
	return (int)watches.size() - 1;
}

double Behaviour::WatchValue (int watch) const
{
	if (watch < 0 || watch >= (int)watches.size()) return 0.0;
	return Eval(watches[watch]);
}

bool Behaviour::Channel (const std::string &name, double &val) const
{
	Ref r = Resolve(name);
	if (r.kind == Ref::NONE) return false;
	if (r.kind == Ref::STACK) return stackChannel && stackChannel(name, val); // [stacks] (false: no such member)
	val = Value(r);
	return true;
}

bool Behaviour::SetChannel (const std::string &name, double val)
{
	if (!std::isfinite(val)) return false;
	Ref r = Resolve(name);
	const double l = std::min(1.0, std::max(0.0, val));
	switch (r.kind) {
	case Ref::THRUSTER:
		v->SetThrusterLevel((THRUSTER_HANDLE)r.h, l);
		return true;
	case Ref::GROUP:
		if (r.i >= 0) v->SetThrusterGroupLevel((THGROUP_TYPE)r.i, l);
		else v->SetThrusterGroupLevel((THGROUP_HANDLE)r.h, l);
		return true;
	case Ref::TANK:
		v->SetPropellantMass((PROPELLANT_HANDLE)r.h, l * v->GetPropellantMaxMass((PROPELLANT_HANDLE)r.h));
		return true;
	case Ref::ANIM:
		anims[r.i].operated = true;
		anims[r.i].playing = false;
		SetTarget(anims[r.i], std::min(1.0, std::max(0.0, val)));
		return true;
	case Ref::SWITCH:
		switches[r.i] = val;
		UpdateBindings(false);
		return true;
	case Ref::STATE:
		states[r.i].value = val;
		UpdateBindings(false);
		return true;
	case Ref::STACK: // [stacks]
		return stackSetChannel && stackSetChannel(stackNames[r.i], val);
	case Ref::NAV: // [panels] on (>= 0.5) or off
		if (val >= 0.5) v->ActivateNavmode(r.i);
		else v->DeactivateNavmode(r.i);
		return true;
	case Ref::RCSMODE: // [panels] 0 off, 1 rotation, 2 translation
		v->SetAttitudeMode(std::min(2, std::max(0, (int)std::floor(val + 0.5))));
		return true;
	default:
		return false;
	}
}

// -----------------------------------------------------------------------
// Animations

Behaviour::Anim *Behaviour::FindAnim (const std::string &id)
{
	std::string a = id.compare(0, 5, "anim:") == 0 ? id.substr(5) : id;
	for (auto &x : anims) if (x.def->id == a) return &x;
	return nullptr;
}

void Behaviour::SetTarget (Anim &a, double target)
{
	a.target = target;
	if (a.speed <= 0.0) { a.state = target; Show(a); } // (instantaneous)
}

int Behaviour::Dir (const Anim &a) const
{
	if (a.playing) return 1;
	return a.target > a.state ? 1 : a.target < a.state ? -1 : 0;
}

const char *Behaviour::Status (const Anim &a) const
{
	if (a.playing) return "PLAYING";
	int d = Dir(a);
	if (d > 0) return "OPENING";
	if (d < 0) return "CLOSING";
	return a.state >= 1.0 ? "OPEN" : a.state <= 0.0 ? "CLOSED" : "STOPPED";
}

void Behaviour::Show (Anim &a, bool force)
{
	if (!force && a.state == a.shown) return;
	v->SetAnimation(a.idx, a.state);
	a.shown = a.state;
}

// -----------------------------------------------------------------------
// Actions

double Behaviour::Resolve (const ActionEffect &e)
{
	const std::string &tg = e.target;
	if (e.op == "thrusterGroup") {
		THGROUP_HANDLE g = Group(tg);
		double l = g ? v->GetThrusterGroupLevel(g) : 0.0;
		if (e.value) l = *e.value;
		if (e.add) l += *e.add;
		return std::min(1.0, std::max(0.0, l));
	}
	if (e.op == "lua" || vdef::stack::IsOp(e.op)) return 0.0; // ([stacks] a staging effect: no value)
	if (tg.find(':') != std::string::npos && tg.compare(0, 5, "anim:") != 0) { // (switch:, state:, thruster:, group:, tank:)
		Ref r = Resolve(tg);
		if (r.kind == Ref::NONE) return 0.0;
		double cur = Value(r);
		if (e.op == "set") return e.value ? *e.value : cur;
		if (r.kind == Ref::SWITCH) { // toggle: the next position, round
			int n = std::max(2, def.switches[r.i].positions);
			return std::fmod(std::floor(cur + 0.5) + 1.0, (double)n);
		}
		return cur != 0.0 ? 0.0 : 1.0;
	}
	Anim *a = FindAnim(tg);
	if (!a) return 0.0;
	if (e.op == "toggle") return (Dir(*a) > 0 || (Dir(*a) == 0 && a->state >= 1.0)) ? 0.0 : 1.0; // (as the DG's gear: open or opening -> close)
	if (e.op == "set") return e.value ? *e.value : a->target;
	if (e.op == "play") return 1.0;
	if (e.op == "stop") return a->state;
	return 0.0;
}

void Behaviour::Apply (const ActionEffect &e, double val)
{
	const std::string &tg = e.target;
	if (e.op == "thrusterGroup") {
		if (THGROUP_HANDLE g = Group(tg)) v->SetThrusterGroupLevel(g, val);
		return;
	}
	if (vdef::stack::IsOp(e.op)) { // [stacks] a staging effect (VesselStack.cpp)
		if (stackEffect) stackEffect(e, playingBack);
		return;
	}
	if (e.op == "lua") { // [logic] a function of the logic script (GenericVesselLogic.cpp)
		if (luaAction) luaAction(e.target, runningAction ? *runningAction : std::string(), playingBack);
		else if (!warnedLua) LOGOUT_WARN("Vessel %s (%s): a Lua action, but the vessel has no logic script", v->GetName(), def.className.c_str());
		warnedLua = true;
		return;
	}
	if (tg.find(':') != std::string::npos && tg.compare(0, 5, "anim:") != 0) { // (switch:, state:, thruster:, group:, tank:)
		SetChannel(tg, val);
		return;
	}
	Anim *a = FindAnim(tg);
	if (!a) return;
	a->operated = true;
	if (e.op == "play" && a->def->loop) { a->playing = true; return; }
	if (e.op == "stop") { a->playing = false; a->target = a->state; return; }
	a->playing = false;
	SetTarget(*a, std::min(1.0, std::max(0.0, val)));
}

void Behaviour::Run (const Act &a)
{
	std::ostringstream rec;
	rec << a.def->id;
	runningAction = &a.def->id; // [logic]
	for (const auto &e : a.def->effects) {
		double val = Resolve(e);
		Apply(e, val);
		char buf[32];
		snprintf(buf, sizeof(buf), " %.6g", val);
		rec << buf;
	}
	runningAction = nullptr;
	UpdateBindings(false);
	if (a.def->event == "CHUTE") { ChuteNavmodesOff(); chuteCut = false; } // [impl16] ([impl18] a new canopy)
	std::string type = a.def->event.empty() ? "ACTION" : a.def->event;
	v->RecordEvent(type.c_str(), rec.str().c_str()); // (only while the recorder runs)
}

// [impl18] a parachute's drag element (the kit's: <part>_chute)
bool Behaviour::IsChuteDrag (const std::string &id)
{
	return id.size() > 6 && id.compare(id.size() - 6, 6, "_chute") == 0;
}

// [impl18] the parachute: while it is out the core holds the time acceleration to the air's limit
// (Vessel::chuteOpen); on touchdown or splashdown it is let go (dragged by its canopy, a capsule
// slid down a hillside for minutes and never came to rest)
void Behaviour::ChuteStep ()
{
	bool open = false;
	for (size_t i = 0; i < def.aero.dragElements.size() && t.dragValue && i < t.dragValue->size(); i++)
		if (IsChuteDrag(def.aero.dragElements[i].id) && (*t.dragValue)[i] > 0.0) open = true;
	if (open && !chuteCut && !v->Playback() && (v->GroundContact() || (v->GetFlightStatus() & 1))) {
		chuteCut = true;
		open = false;
		std::ostringstream rec;
		for (const auto &a : actions) {
			if (a.def->event != "CHUTE") continue;
			rec.str(""); rec << a.def->id;
			for (const auto &e : a.def->effects) { Apply(e, 0.0); rec << " 0"; }
			v->RecordEvent("CHUTE", rec.str().c_str());
		}
		double alt = v->GetAltitude(), elev = alt - v->GetAltitude(ALTMODE_GROUND);
		bool water = elev < -1.0 && std::fabs(alt) < 20.0;
		LOGOUT("Vessel %s: the parachute is let go (%s)", v->GetName(), water ? "splashdown" : "touchdown");
		if (oapiGetFocusObject() == v->GetHandle())
			flightevent::Post(flightevent::INFO, "Parachute released", water ? "on the water: it would drag the capsule" : "on the ground: it would drag the capsule", nullptr, nullptr, 4.0);
	}
	if (Vessel *cv = (Vessel*)v->GetHandle()) cv->chuteOpen = open && !chuteCut;
}

// [impl16] the parachute opens: the attitude autopilots (prograde, retrograde, kill rotation ...)
// fight the swing under the canopy and drain the RCS (the tester's flight 4: 106 kg of it); they
// are switched off, with a banner naming them
void Behaviour::ChuteNavmodesOff ()
{
	if (v->Playback()) return;
	static const char *const NAMES[8] = { "", "Kill rotation", "Level horizon", "Prograde", "Retrograde", "Normal", "Anti-normal", "Hold altitude" };
	std::string off;
	for (int m = NAVMODE_KILLROT; m <= NAVMODE_HOLDALT; m++)
		if (v->GetNavmodeState(m)) {
			v->DeactivateNavmode(m);
			off += (off.empty() ? "" : ", ") + std::string(NAMES[m]);
		}
	if (off.empty()) return;
	LOGOUT("Vessel %s: the parachute opens: %s off", v->GetName(), off.c_str());
	if (oapiGetFocusObject() == v->GetHandle())
		flightevent::Post(flightevent::INFO, ("Autopilot off: " + off).c_str(), "the parachute is open: it would fight the swing and burn the RCS", nullptr, nullptr, 5.0);
}

bool Behaviour::RunAction (const std::string &id)
{
	for (auto &a : actions) {
		if (a.def->id != id) continue;
		if (!a.enabled.Empty() && !a.enabled.e.True([&](int i) { return Value(a.enabled.refs[i]); })) return false;
		Trigger(a);
		return true;
	}
	return false;
}

// [impl13] arming: a parachute opened at Mach 18 burned off; armed, it opens by itself once the
// speed and the height are safe for it
bool Behaviour::Safe (const Act &a) const
{
	if (a.armSpeed > 0 && v->GetAirspeed() >= a.armSpeed) return false;
	if (a.armAlt > 0 && v->GetAltitude(ALTMODE_GROUND) >= a.armAlt) return false;
	return true;
}

void Behaviour::Trigger (Act &a)
{
	if (!a.Arms() || Safe(a)) { a.armed = false; Run(a); return; }
	if (a.armed) return;
	a.armed = true;
	LOGOUT("Vessel %s: %s armed (runs below %.0f m/s and %.0f m over the ground)", v->GetName(), a.def->id.c_str(), a.armSpeed, a.armAlt);
	flightevent::Post(flightevent::INFO, ArmedWords(a).c_str(), nullptr, nullptr, nullptr, 4.0);
}

std::string Behaviour::ArmedWords (const Act &a)
{
	std::string s = a.def->event == "CHUTE" ? std::string("Chute armed, opens below ")
		: (a.def->label.empty() ? a.def->id : a.def->label) + ": armed, runs below ";
	char b[96];
	if (a.armSpeed > 0 && a.armAlt > 0) snprintf(b, sizeof(b), "%.0f m/s and %.1f km", a.armSpeed, a.armAlt / 1000.0);
	else if (a.armSpeed > 0) snprintf(b, sizeof(b), "%.0f m/s", a.armSpeed);
	else snprintf(b, sizeof(b), "%.1f km", a.armAlt / 1000.0);
	return s + b;
}

std::vector<std::string> Behaviour::ArmedWords () const
{
	std::vector<std::string> out;
	for (const auto &a : actions) if (a.armed) out.push_back(ArmedWords(a));
	return out;
}

int Behaviour::ConsumeBufferedKey (DWORD key, bool down, char *kstate)
{
	if (!down || actions.empty()) return 0;
	Key k;
	k.code = (int)key;
	k.ctrl = KEYMOD_CONTROL(kstate);
	k.alt = KEYMOD_ALT(kstate);
	k.shift = KEYMOD_SHIFT(kstate);
	for (const auto &a : actions) {
		bool match = false;
		for (const auto &x : a.keys) if (x == k) match = true;
		if (!match) continue;
		if (!a.enabled.Empty() && !a.enabled.e.True([&](int i) { return Value(a.enabled.refs[i]); })) {
			LOGOUT_FINE("Vessel %s: action %s is not enabled now (%s)", v->GetName(), a.def->id.c_str(), a.def->enabledWhen.c_str());
			// [creator] a short message, at most every 2 s per action (a held key repeats)
			double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
			auto it = refusedShown.find(a.def->id);
			if (it == refusedShown.end() || now - it->second > 2.0) {
				refusedShown[a.def->id] = now;
				std::string title = (a.def->label.empty() ? a.def->id : a.def->label) + ": not available now";
				flightevent::Post(flightevent::INFO, title.c_str(), nullptr, nullptr, nullptr, 2.5);
			}
			return 1; // (the key is the vessel's all the same)
		}
		creator::flightlog::Note(v->GetHandle(), creator::flightlog::ACTION, a.def->id, a.def->label, true); // [flightlog]
		Trigger(const_cast<Act &>(a));
		return 1;
	}
	return 0;
}

bool Behaviour::PlaybackEvent (const char *type, const char *event)
{
	std::istringstream ss(event ? event : "");
	std::string id;
	if (!(ss >> id)) return false;
	for (const auto &a : actions) {
		if (a.def->id != id) continue;
		std::string t = a.def->event.empty() ? "ACTION" : a.def->event;
		if (!IEq(t.c_str(), type)) continue;
		runningAction = &a.def->id, playingBack = true; // [logic]
		for (const auto &e : a.def->effects) { // (the recorded values: no enabledWhen, no toggling)
			double val;
			if (!(ss >> val)) break;
			Apply(e, val);
		}
		runningAction = nullptr, playingBack = false;
		UpdateBindings(false);
		return true;
	}
	return false;
}

std::vector<std::pair<std::string, std::string>> Behaviour::KeyHelp () const
{
	std::vector<std::pair<std::string, std::string>> rows;
	for (const auto &a : actions) {
		if (a.keys.empty()) continue;
		std::string keys;
		for (const auto &k : a.keys) keys += (keys.empty() ? "" : "  ") + KeyLabel(k);
		rows.push_back({a.def->label.empty() ? a.def->id : a.def->label, keys});
	}
	return rows;
}

// -----------------------------------------------------------------------
// Per step

void Behaviour::SetClassCaps ()
{
	for (const auto &a : anims) {
		int kind = AnimSound(a.def->sound);
		if (kind != AUDIO_ANIM_NONE) oapiAudioAnimation(v->GetHandle(), a.idx, kind, a.def->soundLevel);
	}
}

void Behaviour::PostCreation ()
{
	for (auto &a : anims) if (a.operated || a.state != a.def->initial) Show(a, true);
	UpdateBindings(true);
}

void Behaviour::PostStep (double simt, double simdt)
{
	// [m0] mission elapsed time: from lift-off (or the first step in flight)
	simNow = simt;
	if (metLoaded >= 0) { metStart = simt - metLoaded; metLoaded = -1; metOn = true; }
	if (!metOn && !(v->GetFlightStatus() & 1)) { metStart = simt; metOn = true; }
	StepFelt(simdt); // [m0b]
	for (auto &a : actions) if (a.armed && Safe(a)) { a.armed = false; Run(a); } // [impl13] (an armed action, now safe)
	ChuteStep(); // [impl18]
	for (auto &a : anims) {
		if (!a.operated) continue;
		if (a.playing) {
			a.state = a.speed > 0 ? std::fmod(a.state + simdt * a.speed, 1.0) : 1.0;
			a.target = a.state;
		} else if (a.state != a.target) {
			double d = a.speed > 0 ? simdt * a.speed : 1.0;
			if (a.target > a.state) a.state = std::min(a.target, a.state + d);
			else a.state = std::max(a.target, a.state - d);
		}
		Show(a);
	}
	UpdateBindings(false);
}

void Behaviour::UpdateBindings (bool force)
{
	// drag elements: the slots the core reads
	for (size_t i = 0; i < drag.size() && i < t.dragValue->size(); i++) {
		if (!drag[i].Empty()) (*t.dragValue)[i] = Eval(drag[i]);
		if (chuteCut && i < def.aero.dragElements.size() && IsChuteDrag(def.aero.dragElements[i].id)) (*t.dragValue)[i] = 0.0; // [impl18] (let go)
		if (t.dragPart && i < t.dragPart->size() && Lost((*t.dragPart)[i])) (*t.dragValue)[i] = 0.0; // [m0] broken off
	}
	// exhaust and stream levels (0..1)
	for (size_t i = 0; i < levels.size(); i++) {
		auto &l = levels[i];
		double x = Eval(l.first);
		*l.second = std::isfinite(x) ? std::min(1.0, std::max(0.0, x)) : 0.0;
		if (Lost(levelPart[i])) *l.second = 0.0; // [m0] on a part broken off
	}

	SelectTouchdownSet(force);

	for (auto &d : docks) {
		int open = Eval(d.req) != 0.0 ? 1 : 0;
		if (open != d.open || force) {
			oapiSetAutoCapture(d.h, open != 0);
			d.open = open;
		}
	}

	for (auto &l : lights) {
		if (Lost(l.part)) { // [m0] on a part broken off: out
			if (l.beacon) l.beacon->active = false;
			if (l.le && l.le->IsActive()) l.le->Activate(false);
			continue;
		}
		if (!l.on.Empty()) {
			bool on = Eval(l.on) != 0.0;
			if (l.beacon) l.beacon->active = on;
			if (l.le && (l.le->IsActive() != on || force)) l.le->Activate(on);
		}
		if (!l.intensity.Empty() && l.le)
			l.le->SetIntensity(std::min(1.0, std::max(0.0, Eval(l.intensity))));
	}
}

void Behaviour::SelectTouchdownSet (bool force)
{
	if (gearSets.size() < 2 && !(force && gearSets.size() == 1)) return;
	int sel = -1, fallback = -1;
	for (size_t i = 0; i < gearSets.size(); i++) {
		if (gearSets[i].fallback) { if (fallback < 0) fallback = (int)i; continue; }
		if (Eval(gearSets[i].when) != 0.0) { sel = (int)i; break; }
	}
	if (sel < 0) sel = fallback;
	if (sel < 0) sel = gearSet >= 0 ? gearSet : 0; // (no set holds and none is the fallback: keep the one in use)
	if (sel == gearSet && !force) return;
	const GearSet &g = gearSets[sel];
	if (g.vtx.size() >= 3) v->SetTouchdownPoints(g.vtx.data(), (DWORD)g.vtx.size());
	const auto &s = def.gear.sets[sel];
	if (s.nosewheelSteering) v->SetNosewheelSteering(*s.nosewheelSteering);
	gearSet = sel;
}

// -----------------------------------------------------------------------
// Scenario lines

void Behaviour::SaveState (FILEHANDLE scn)
{
	char line[256];
	for (const auto &a : anims) {
		if (!a.operated) continue;
		int d = Dir(a);
		if (d != 0 && !a.playing && a.target != (d > 0 ? 1.0 : 0.0))
			snprintf(line, sizeof(line), "  ANIM %s %.4f %s %.4f", a.def->id.c_str(), a.state, Status(a), a.target);
		else
			snprintf(line, sizeof(line), "  ANIM %s %.4f %s", a.def->id.c_str(), a.state, Status(a));
		oapiWriteLine(scn, line);
	}
	for (size_t i = 0; i < switches.size(); i++) {
		snprintf(line, sizeof(line), "  SWITCH %s %.6g", def.switches[i].id.c_str(), switches[i]);
		oapiWriteLine(scn, line);
	}
	for (const auto &s : states) {
		if (!s.saved) continue;
		snprintf(line, sizeof(line), "  STATE %s %.10g", s.id.c_str(), s.value);
		oapiWriteLine(scn, line);
	}
	if (metOn || metLoaded >= 0) { // [m0]
		snprintf(line, sizeof(line), "  MET %.3f", metLoaded >= 0 ? metLoaded : simNow - metStart);
		oapiWriteLine(scn, line);
	}
}

bool Behaviour::ParseLine (const char *line)
{
	char key[64] = "", id[128] = "", w3[32] = "";
	double val = 0, val4 = 0;
	int n = sscanf(line, " %63s %127s %lf %31s %lf", key, id, &val, w3, &val4);
	if (n < 2) return false;
	const char *cls = def.className.c_str();
	if (!strcmp(key, "MET")) { metLoaded = std::max(0.0, atof(id)); return true; } // [m0]
	if (!strcmp(key, "ANIM")) {
		if (n < 3) return true;
		Anim *a = FindAnim(id);
		if (!a) { // (an old line by index)
			char *end;
			long i = strtol(id, &end, 10);
			if (*end == '\0' && i >= 0 && i < (long)anims.size()) a = &anims[i];
		}
		if (!a) { LOGOUT_WARN("Vessel %s (%s): no animation \"%s\" in the definition (line skipped)", v->GetName(), cls, id); return true; }
		a->operated = true;
		a->state = a->target = std::min(1.0, std::max(0.0, val));
		a->playing = false;
		if (n >= 4) {
			if (!strcmp(w3, "OPENING")) a->target = 1.0;
			else if (!strcmp(w3, "CLOSING")) a->target = 0.0;
			else if (!strcmp(w3, "PLAYING")) a->playing = true;
			if (n >= 5 && (!strcmp(w3, "OPENING") || !strcmp(w3, "CLOSING"))) a->target = std::min(1.0, std::max(0.0, val4));
		}
		return true;
	}
	if (!strcmp(key, "SWITCH") || !strcmp(key, "STATE")) {
		if (n < 3) return true;
		bool sw = key[1] == 'W';
		Ref r = Resolve(std::string(sw ? "switch:" : "state:") + id);
		if (r.kind == Ref::NONE) LOGOUT_WARN("Vessel %s (%s): no %s \"%s\" in the definition (line skipped)", v->GetName(), cls, sw ? "switch" : "state", id);
		else if (sw) switches[r.i] = val;
		else states[r.i].value = val;
		return true;
	}
	// a module's own keyword for an animation: "<KEY> <state> <speed>" (as AnimState2)
	for (auto &a : anims) {
		if (a.def->legacyKey.empty() || strcmp(key, a.def->legacyKey.c_str())) continue;
		double st = 0, sp = 0;
		sscanf(line, " %*s %lf %lf", &st, &sp);
		a.operated = true;
		a.playing = false;
		a.state = std::min(1.0, std::max(0.0, st));
		a.target = sp > 0 ? 1.0 : sp < 0 ? 0.0 : a.state;
		return true;
	}
	return false;
}

} // namespace generic_vessel
