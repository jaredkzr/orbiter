// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [stacks] A definition ship's stack and sequence at run time (VesselStack.h).

#include "VesselStack.h"
#include "VesselDefStack.h"
#include "VesselDefExpr.h"
#include "GenericVessel.h"
#include "Vessel.h"
#include "SuperVessel.h"
#include "Debris.h"
#include "Psys.h"
#include "Planet.h"
#include "Structure.h"
#include "MenuInfoBar.h" // (flightevent)
#include "Log.h"
#include "Util.h"
#include "Creator/FlightLog.h" // [flightlog] (the test flight's log: steps, separations, jettisons)
#include <algorithm>
#include <set>
#include <cctype>
#include <cmath>
#include <cstring>

extern PlanetarySystem *g_psys;
extern Vessel *g_focusobj;

using namespace vdef;
using namespace vdef::stack;

namespace {

// the torque each attitude group asks for (the core's and the gimbals'
// sense: VesselFx), and the translation groups' directions
const Vector ROT_AXIS[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,-1}, {0,0,1} }; // pitch up/down, yaw left/right, bank left/right
const Vector LIN_AXIS[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} }; // right, left, up, down, forward, back
const char *const STD_GROUPS[3] = {"main", "retro", "hover"};
const int NGROUP = 15; // THGROUP_MAIN .. THGROUP_ATT_BACK

Vessel *Core (OBJHANDLE h)
{
	return h && g_psys && g_psys->isVessel((Vessel*)h) ? (Vessel*)h : nullptr;
}

} // namespace

// =======================================================================

struct VesselStack::Impl {
	VesselStack *self = nullptr;
	VESSEL4 *v = nullptr;
	const VesselDef *def = nullptr;
	Handles h{};
	Stack stack;
	std::vector<Step> steps;

	struct MemberRt {
		const Member *def = nullptr;
		OBJHANDLE h = nullptr;
		bool ignited = false;
		bool docked = false;         // in the ship's composite now
	};
	std::vector<MemberRt> members;
	bool stackMade = false;          // STACK made: the members exist (or existed): never made again
	bool anyDocked = false;

	// the ship's own engine groups: lit by the sequence, or AUTO (lit when no member is docked)
	enum Lit { AUTO, ON, OFF };
	Lit lit[3] = {AUTO, AUTO, AUTO};
	double loadedCmd[3] = {-1, -1, -1};     // the command levels a scenario gave (STACK_SHIP)
	std::vector<ThrustSpec*> own[NGROUP];   // as the definition makes them
	std::vector<ThrustSpec*> cur[NGROUP];   // as they are now
	ThrustSpec *cmd[NGROUP] = {};           // the command thrusters (no thrust): the ship's commands while members are docked
	// [impl18] the ship's own engines a step fires (a thruster id, or a part id: its thrusters in
	// main, retro or hover): held out of their groups until that step, whatever the throttle
	std::map<std::string, std::vector<ThrustSpec*>> engines; // target -> its thrusters
	std::set<std::string> held;             // the targets still held
	bool Held (const ThrustSpec *t) const
	{
		for (const auto &h : held) {
			auto it = engines.find(h);
			if (it != engines.end() && std::find(it->second.begin(), it->second.end(), t) != it->second.end()) return true;
		}
		return false;
	}
	TankSpec *cmdTank = nullptr;

	// [r19] crossfeed (VesselStack.h): a thruster burning a docked member's tank
	struct Crossfeed {
		std::string thruster, member, tank;     // the member's tank, by id (found again every step)
		THRUSTER_HANDLE th = nullptr;
		PROPELLANT_HANDLE feed = nullptr;       // its own feed tank: 1 s of its full flow
		std::vector<PROPELLANT_HANDLE> own;     // the ship's own tanks it burns without the member (its "feed" after it), in turn
		double flow = 0.0;                      // its full flow [kg/s]
		bool active = false;
	};
	std::vector<Crossfeed> crossfeeds;
	// the member's tank of a crossfeed now (nullptr: the member gone, not docked, or no such tank)
	PROPELLANT_HANDLE Source (const Crossfeed &c, VESSEL *&mv)
	{
		mv = nullptr;
		MemberRt *m = Find(c.member);
		if (!m || !m->docked || !Core(m->h) || !IsClass(m->h, m->def->cls)) return nullptr;
		const VesselDef *md = generic_vessel::DefOf(m->h);
		mv = oapiGetVesselInterface(m->h);
		if (!md || !mv) return nullptr;
		for (size_t i = 0; i < md->tanks.size(); i++)
			if (md->tanks[i].id == c.tank) return mv->GetPropellantHandleByIndex((DWORD)i);
		return nullptr;
	}
	// before a step of simdt: the feed tank sized to hold all the thruster can burn in it (1 s of its full
	// flow, more in a longer step: time acceleration) and filled from the member's tank; any more than that
	// in it (a shorter step again) goes back to the member. Every kilogram moved comes out of the other
	void FillFeeds (double simdt)
	{
		for (auto &c : crossfeeds) {
			VESSEL *mv = nullptr;
			PROPELLANT_HANDLE src = Source(c, mv);
			if (!src) continue;
			const double cap = c.flow * std::max(1.0, 1.05 * simdt);
			double cur = v->GetPropellantMass(c.feed), have = mv->GetPropellantMass(src);
			if (cur > cap) { // (back to the member, as much as it takes)
				const double back = std::min(cur - cap, std::max(0.0, mv->GetPropellantMaxMass(src) - have));
				if (back > 0.0) { mv->SetPropellantMass(src, have + back); have += back; v->SetPropellantMass(c.feed, cur - back); cur -= back; }
			}
			if (std::fabs(v->GetPropellantMaxMass(c.feed) - std::max(cap, cur)) > 1e-9) v->SetPropellantMaxMass(c.feed, std::max(cap, cur));
			const double move = std::min(std::max(0.0, cap - cur), have);
			if (move > 0.0) {
				mv->SetPropellantMass(src, have - move);
				v->SetPropellantMass(c.feed, cur + move);
			}
			if (have > 0.0 || cur > 0.0) { c.active = true; if (v->GetThrusterResource(c.th) != c.feed) v->SetThrusterResource(c.th, c.feed); }
		}
	}
	// each step: the member's tank found again through the member (by its handle checked against the
	// simulation's vessels, docked to the ship, and of its class: never a cached pointer alone); while it is
	// docked and holds some, what the feed tank burnt is moved into it from there and the thruster burns
	// it; else the thruster burns the ship's own tanks
	void Crossfeeds ()
	{
		for (auto &c : crossfeeds) {
			VESSEL *mv = nullptr;
			PROPELLANT_HANDLE src = Source(c, mv);
			const double have = src ? mv->GetPropellantMass(src) : 0.0;
			c.active = src && have > 0.0;
			if (c.active) {
				const double cap = v->GetPropellantMaxMass(c.feed), cur = v->GetPropellantMass(c.feed);
				const double move = std::min(std::max(0.0, cap - cur), have);
				if (move > 0.0) {
					mv->SetPropellantMass(src, have - move);
					v->SetPropellantMass(c.feed, cur + move);
				}
				if (v->GetThrusterResource(c.th) != c.feed) v->SetThrusterResource(c.th, c.feed);
			} else {
				PROPELLANT_HANDLE o = nullptr;
				for (PROPELLANT_HANDLE x : c.own) if (v->GetPropellantMass(x) > 0.0) { o = x; break; }
				if (!o && !c.own.empty()) o = c.own.front();
				if (v->GetThrusterResource(c.th) != o) v->SetThrusterResource(c.th, o);
			}
		}
	}

	// the sequence
	int next = 0;                    // the step due (steps.size(): done)
	int running = -1;                // a step whose effects are under way (a wait)
	size_t runEffect = 0;            // its next effect
	double waitLeft = 0.0;
	std::vector<Expr> autoExpr, enabledExpr;
	bool stageAction = false;        // an action runs the sequence: the Stage key is the action's
	bool holdAuto = false;           // [stages] (the hangar's tests: no step runs by itself)
	int releaseStep = -1;            // [impl16] the step that releases the launch stand (-1 none)
	bool standLet = false;           // [impl16] it has run (StandHold lets go once the thrust holds the weight)
	double lastRefused = -1e9;

	Vessel *Ship () const { return (Vessel*)v->GetHandle(); }
	static bool Docked (const Vessel *a, const Vessel *b) { return a && b && a->supervessel && a->supervessel == b->supervessel; }
	std::string ShipName () const { return v->GetName(); }

	// ---------------------------------------------------------------
	MemberRt *Find (const std::string &id)
	{
		for (auto &m : members) if (m.def->id == id) return &m;
		return nullptr;
	}
	OBJHANDLE VesselOf (const std::string &member) const
	{
		if (member == "ship") return v->GetHandle();
		for (const auto &m : members) if (m.def->id == member) return m.h;
		return nullptr;
	}
	const std::string &ClassOf (const std::string &member) const
	{
		static const std::string none;
		if (member == "ship") return def->className;
		for (const auto &m : members) if (m.def->id == member) return m.def->cls;
		return none;
	}
	// a dock of a definition vessel by id: its index (the definition's order)
	static int DockIndex (OBJHANDLE hv, const std::string &id)
	{
		const VesselDef *vd = generic_vessel::DefOf(hv);
		Vessel *cv = Core(hv);
		if (!vd || !cv) return -1;
		for (size_t i = 0; i < vd->docks.size(); i++)
			if (vd->docks[i].id == id) return i < cv->ndock ? (int)i : -1;
		return -1;
	}
	static bool IsClass (OBJHANDLE hv, const std::string &cls)
	{
		Vessel *cv = Core(hv);
		return cv && cls == cv->ClassName();
	}
	bool Notify () const { return Ship() == g_focusobj; }

	// ---------------------------------------------------------------
	// The members: found through the joints' docks, else by name
	void Locate ()
	{
		for (auto &m : members) if (m.h && (!Core(m.h) || !IsClass(m.h, m.def->cls))) { m.h = nullptr; m.ignited = false; } // [r19] (and of its class: a handle reused by another vessel is not it)
		for (bool more = true; more; ) {
			more = false;
			for (const auto &j : stack.joints) {
				for (int side = 0; side < 2; side++) {
					const JointEnd &k = side ? j.b : j.a, &o = side ? j.a : j.b; // known end k, other end o
					OBJHANDLE hk = VesselOf(k.member);
					if (!hk || o.member == "ship" || VesselOf(o.member)) continue;
					int port = DockIndex(hk, k.dock);
					if (port < 0) continue;
					Vessel *mate = Core(hk)->dock[port]->mate;
					if (mate && IsClass((OBJHANDLE)mate, ClassOf(o.member))) {
						for (auto &m : members) if (m.def->id == o.member) m.h = (OBJHANDLE)mate;
						more = true;
					}
				}
			}
		}
		for (auto &m : members) {
			if (m.h) continue;
			OBJHANDLE x = oapiGetVesselByName((char*)(ShipName() + "-" + m.def->id).c_str());
			if (x && IsClass(x, m.def->cls)) m.h = x;
		}
		Vessel *s = Ship();
		anyDocked = false;
		for (auto &m : members) {
			m.docked = Docked(Core(m.h), s);
			anyDocked = anyDocked || m.docked;
		}
	}

	// The members made and docked at the joints (the ship made without them)
	void Build ()
	{
		static int depth = 0; // (a member with a stack of its own makes its own; never round in a circle)
		if (depth > 4) { LOGOUT_ERR("Vessel %s: stacks nested too deep: members not made", ShipName().c_str()); return; }
		depth++;
		VESSELSTATUS2 vs;
		memset(&vs, 0, sizeof(vs));
		vs.version = 2;
		v->GetStatusEx(&vs);
		vs.flag = 0;
		vs.nfuel = 0, vs.fuel = nullptr, vs.nthruster = 0, vs.thruster = nullptr, vs.ndockinfo = 0, vs.dockinfo = nullptr;
		int made = 0;
		const bool landed = Ship()->fstatus == FLIGHTSTATUS_LANDED;
		for (bool more = true; more; ) {
			more = false;
			for (const auto &j : stack.joints) {
				const JointEnd *pe = nullptr, *ne = nullptr;
				if (VesselOf(j.a.member) && !VesselOf(j.b.member)) pe = &j.a, ne = &j.b;
				else if (VesselOf(j.b.member) && !VesselOf(j.a.member)) pe = &j.b, ne = &j.a;
				if (!pe || ne->member == "ship") continue;
				MemberRt *m = Find(ne->member);
				if (!m) continue;
				OBJHANDLE hp = VesselOf(pe->member);
				int pp = DockIndex(hp, pe->dock);
				if (pp < 0) { LOGOUT_ERR("Vessel %s: joint %s: %s has no dock \"%s\"", ShipName().c_str(), j.id.c_str(), pe->member.c_str(), pe->dock.c_str()); continue; }
				Vessel *mate = Core(hp)->dock[pp]->mate;
				if (mate) { // (docked already: that one is it, if of its class)
					if (IsClass((OBJHANDLE)mate, m->def->cls)) m->h = (OBJHANDLE)mate, more = true;
					else LOGOUT_ERR("Vessel %s: joint %s: the dock is taken by %s", ShipName().c_str(), j.id.c_str(), mate->Name());
					continue;
				}
				std::string name = ShipName() + "-" + m->def->id;
				OBJHANDLE hn = oapiGetVesselByName((char*)name.c_str());
				if (!hn || !IsClass(hn, m->def->cls)) {
					if (hn) { // (the name is taken by another class: the next free one)
						std::string base = name;
						for (int k = 2; oapiGetVesselByName((char*)name.c_str()); k++) name = base + "_" + std::to_string(k);
					}
					hn = oapiCreateVesselEx(name.c_str(), m->def->cls.c_str(), &vs);
					if (!hn) { LOGOUT_ERR("Vessel %s: member %s (%s) could not be made", ShipName().c_str(), m->def->id.c_str(), m->def->cls.c_str()); continue; }
					made++;
				}
				int pn = DockIndex(hn, ne->dock);
				if (pn < 0) { LOGOUT_ERR("Vessel %s: joint %s: %s (%s) has no dock \"%s\"", ShipName().c_str(), j.id.c_str(), ne->member.c_str(), m->def->cls.c_str(), ne->dock.c_str()); m->h = hn; continue; }
				int r = Core(hp)->Dock(Core(hn), pp, pn, 1); // (mode 1: the new one is moved to its place)
				if (r) LOGOUT_ERR("Vessel %s: joint %s: docking %s failed (%d)", ShipName().c_str(), j.id.c_str(), name.c_str(), r);
				m->h = hn;
				more = true;
			}
		}
		depth--;
		Locate();
		if (made) LOGOUT("Vessel %s: stack made: %d members docked (%s)", ShipName().c_str(), made, def->className.c_str());
		if (made && landed) Reland();
	}

	// A landed ship made its stack: the stack stands on its lowest
	// touchdown points (the ship's own were where it stood alone)
	void Reland ()
	{
		Vessel *s = Ship();
		SuperVessel *sv = s->supervessel;
		Planet *pl = s->proxyplanet;
		if (!sv || !pl) return;
		double hmin = 1e30;
		for (DWORD i = 0; i < sv->nv; i++) {
			Vessel *c = sv->vlist[i].vessel;
			for (DWORD k = 0; k < c->ntouchdown_vtx && k < 3; k++) { // (the gear: the first three)
				Vector g (c->GPos() + mul(c->GRot(), c->touchdown_vtx[k].pos));
				double lng, lat, rad;
				pl->GlobalToEquatorial(g, lng, lat, rad);
				hmin = std::min(hmin, rad - pl->Size() - pl->ElevationUnder(lng, lat, rad - pl->Size())); // [basebuilder] M7 (its own level)
			}
		}
		if (hmin > 1e29 || std::fabs(hmin) < 1e-3) return;
		double lng, lat, rad;
		pl->GlobalToEquatorial(sv->GPos(), lng, lat, rad);
		double cgelev = rad - pl->Size() - pl->ElevationUnder(lng, lat, rad - pl->Size()) - hmin;
		if (!sv->proxybody) sv->proxybody = sv->proxyplanet = pl; // (a composite made just now has none yet)
		Matrix hrot (sv->GRot());
		hrot.tpremul(pl->GRot());
		sv->InitLanded(pl, lng, lat, sv->LandedHeading(lng, lat), &hrot, cgelev, false);
		LOGOUT("Vessel %s: the stack stands on its lowest touchdown points (moved %+.2f m)", ShipName().c_str(), -hmin);
	}

	// ---------------------------------------------------------------
	// The ship's engine groups: its own (when lit) and, while members are
	// docked, the command thrusters that keep its commands
	bool GroupLit (int g) const
	{
		if (g >= 3) return true;
		return lit[g] == ON || (lit[g] == AUTO && !anyDocked);
	}
	double lastLevel[3] = {0, 0, 0};       // [impl18] the level of the group's engines still on the ship, when last there were any
	double CommandLevel (int g) const
	{
		const auto &c = cur[g];
		if (std::find(c.begin(), c.end(), cmd[g]) != c.end()) return cmd[g]->level_permanent;
		// [impl18] (the engines on parts dropped are at 0: the throttle is what the ones left run at, and
		// with none left - the core dropped, the upper engine about to fire - what they ran at last)
		double l = 0.0;
		bool alive = false;
		Vessel *s = Ship();
		for (ThrustSpec *t : c) {
			if (s->ElementLost(t, MakeVector(t->ref))) continue;
			alive = true;
			l = std::max(l, t->level_permanent);
		}
		return alive || g >= 3 ? l : lastLevel[g];
	}
	void NoteLevels ()
	{
		Vessel *s = Ship();
		for (int g = 0; g < 3; g++) {
			bool alive = false;
			double l = 0.0;
			for (ThrustSpec *t : cur[g]) if (t != cmd[g] && !s->ElementLost(t, MakeVector(t->ref))) alive = true, l = std::max(l, t->level_permanent);
			if (alive) lastLevel[g] = l;
		}
	}
	void Compose (bool force)
	{
		Vessel *s = Ship();
		if (cmdTank) cmdTank->mass = cmdTank->maxmass; // (a scenario's fuel reset, a refuel: the commands keep their thrusters)
		for (int g = 0; g < NGROUP; g++) {
			std::vector<ThrustSpec*> want;
			if (GroupLit(g)) for (ThrustSpec *t : own[g]) if (g >= 3 || !Held(t)) want.push_back(t); // [impl18] (held engines left out)
			if (cmd[g] && (anyDocked || !GroupLit(g))) want.push_back(cmd[g]); // (and while its own engines wait: the throttle is kept)
			if (want == cur[g] && !force) continue;
			double level = g < 3 ? CommandLevel(g) : 0.0;
			for (ThrustSpec *t : cur[g])
				if (std::find(want.begin(), want.end(), t) == want.end()) s->SetThrusterLevel(t, 0.0);
			s->CreateThrusterGroup(want.data(), (DWORD)want.size(), (THGROUP_TYPE)g);
			cur[g] = want;
			if (g < 3) for (ThrustSpec *t : want) s->SetThrusterLevel(t, level);
		}
	}

	// ---------------------------------------------------------------
	// Effects
	void Ignite (const std::string &t, bool on)
	{
		Vessel *s = Ship();
		if (MemberRt *m = Find(t)) {
			Vessel *mv = Core(m->h);
			if (!mv) { LOGOUT_WARN("Vessel %s: %s %s: the member is gone", ShipName().c_str(), on ? "ignite" : "shutdown", t.c_str()); return; }
			if (on && !Docked(mv, s)) { LOGOUT_WARN("Vessel %s: ignite %s: not docked (on its own)", ShipName().c_str(), t.c_str()); return; }
			m->ignited = on;
			if (on) // (at the throttle the pilot has set: a closed throttle lights nothing yet)
				for (int g = 0; g < 3; g++) mv->SetThrusterGroupLevel((THGROUP_TYPE)g, CommandLevel(g));
			else
				for (int g = 0; g < 3; g++) mv->SetThrusterGroupLevel((THGROUP_TYPE)g, 0.0);
			return;
		}
		int g0 = -1, g1 = -1;
		if (t == "ship") g0 = 0, g1 = 2;
		for (int g = 0; g < 3; g++) if (t == STD_GROUPS[g]) g0 = g1 = g;
		if (g0 >= 0) {
			for (int g = g0; g <= g1; g++) lit[g] = on ? ON : OFF;
			Compose(false); // (lit at the throttle the pilot has set)
			return;
		}
		auto u = h.userGroups->find(t);
		if (u != h.userGroups->end() && u->second) { v->SetThrusterGroupLevel(u->second, on ? 1.0 : 0.0); return; }
		if (engines.count(t)) { // [impl18] one of the ship's engines: into its group, at the throttle the pilot has set
			if (on) held.erase(t); else held.insert(t);
			if (!on) for (ThrustSpec *x : engines[t]) Ship()->SetThrusterLevel(x, 0.0);
			Compose(false);
			LOGOUT("Vessel %s: %s %s", ShipName().c_str(), on ? "fired" : "shut down", t.c_str());
			return;
		}
		LOGOUT_WARN("Vessel %s: %s: no member nor group \"%s\"", ShipName().c_str(), on ? "ignite" : "shutdown", t.c_str());
	}

	// pieces that were joined overlap there (an engine bell in an interstage):
	// no contacts between them until they are apart
	// (the direction they came apart along: out of a's joint dock; should
	// they close in along it while they still overlap - a stage still
	// burning - they collide again)
	static void Released (Vessel *a, Vessel *b, int port)
	{
		VesselBase *pa = a->supervessel ? (VesselBase*)a->supervessel : (VesselBase*)a;
		VesselBase *pb = b->supervessel ? (VesselBase*)b->supervessel : (VesselBase*)b;
		if (pa == pb) return;
		Vector dir (port >= 0 && (DWORD)port < a->ndock ? mul(a->GRot(), a->dock[port]->dir) : b->GPos() - a->GPos());
		g_psys->Collider().Released(pa, pb, false, &dir);
	}
	// (loaded: joints apart may still overlap, as when they came apart)
	void ReleaseApart ()
	{
		for (const auto &j : stack.joints) {
			Vessel *a = Core(VesselOf(j.a.member)), *b = Core(VesselOf(j.b.member));
			if (a && b && !Docked(a, b)) Released(a, b, DockIndex(VesselOf(j.a.member), j.a.dock));
		}
	}

	// a joint (or a dock of the ship) comes apart: the piece without the
	// ship leaves, pushed off and turned; its stages' engines are cut
	void Separate (const std::string &t, double push, double spin)
	{
		Vessel *s = Ship();
		OBJHANDLE ha = nullptr, hb = nullptr;
		int pa = -1;
		if (const Joint *j = stack.FindJoint(t)) {
			ha = VesselOf(j->a.member), hb = VesselOf(j->b.member);
			if (ha) pa = DockIndex(ha, j->a.dock);
			if (push < 0) push = j->push;
			if (spin < 0) spin = j->spin;
		} else {
			auto it = h.docks->find(t);
			if (it == h.docks->end()) { LOGOUT_WARN("Vessel %s: separate: no joint nor dock \"%s\"", ShipName().c_str(), t.c_str()); return; }
			ha = v->GetHandle();
			pa = DockIndex(ha, t);
			if (pa >= 0 && s->dock[pa]->mate) hb = (OBJHANDLE)s->dock[pa]->mate;
			if (push < 0) push = 0.5;
			if (spin < 0) spin = 0.0;
		}
		Vessel *va = Core(ha), *vb = Core(hb);
		if (!va || !vb || pa < 0 || va->dock[pa]->mate != vb) { LOGOUT("Vessel %s: separate %s: not joined (already apart)", ShipName().c_str(), t.c_str()); return; }
		va->Undock(pa, nullptr, push);
		Vessel *leaving = (va == s || Docked(va, s)) ? vb : va;
		Released(va, vb, pa);
		// turned away: its nose (+z) towards where it goes (out from the ship); a
		// piece leaving along its length rolls
		if (spin > 0.0) {
			Vector out (tmul(leaving->GRot(), leaving->GPos() - s->GPos()));
			out.z = 0.0;
			Vector ax = out.length() > 1e-3 ? crossp(out.unit(), Vector(0, 0, 1)) : Vector(0, 0, 1);
			VESSEL *li = leaving->GetModuleInterface();
			VECTOR3 w;
			li->GetAngularVel(w);
			li->SetAngularVel(w + _V(ax.x, ax.y, ax.z) * (spin * RAD));
		}
		// on its own: its engines keep the levels they had (a booster still burning burns on
		// until it is empty or commanded), they no longer follow the ship; its fins go neutral
		for (auto &m : members) {
			Vessel *mv = Core(m.h);
			if (!mv || !(mv == leaving || Docked(mv, leaving))) continue;
			m.ignited = false;
			if (mv->nctrlsurf) {
				VESSEL *mi = mv->GetModuleInterface();
				for (AIRCTRL_TYPE c : {AIRCTRL_ELEVATOR, AIRCTRL_RUDDER, AIRCTRL_AILERON}) mi->SetControlSurfaceLevel(c, 0.0, true);
			}
		}
		LOGOUT("Vessel %s: separated %s (%s leaves, %.2f m/s, %.1f deg/s)", ShipName().c_str(), t.c_str(), leaving->Name(), push, spin);
		creator::flightlog::Note(v->GetHandle(), creator::flightlog::SEPARATE, t, leaving->Name(), false); // [flightlog]
		Locate();
		Compose(false);
	}

	// parts leave as debris bodies through the part-break system, whatever
	// the Damage option (a deliberate jettison: Vessel::jettison_break)
	void Jettison (const std::string &id, double push)
	{
		Vessel *s = Ship();
		const structure::Model &sm = s->Structure();
		int idx = -1;
		for (size_t i = 0; i < sm.Parts().size(); i++) if (sm.Parts()[i].name == id) idx = (int)i;
		if (idx <= 0) { LOGOUT_WARN("Vessel %s: jettison: \"%s\" is not a part of the structure that can leave", ShipName().c_str(), id.c_str()); return; }
		if (s->PartLost(idx)) return;
		double M = s->OwnMass();
		s->jettison_break = true;
		int n = s->BreakPart(idx, 0.0);
		s->jettison_break = false;
		Debris *d = n > 0 ? s->last_debris : nullptr;
		if (!d) { LOGOUT_WARN("Vessel %s: jettison %s: nothing left", ShipName().c_str(), id.c_str()); return; }
		// pushed off sideways (out from the ship's axis; along it when on the axis)
		Vector r (d->GPos() - s->GPos());
		Vector zg (mul(s->GRot(), Vector(0, 0, 1)));
		Vector side (r - zg * dotp(r, zg));
		Vector dir (side.length() > 0.05 * r.length() && side.length() > 1e-3 ? side.unit() : (r.length() > 1e-6 ? r.unit() : zg));
		double m = d->Mass();
		if (push > 0.0 && M > 0.0) {
			d->AddVelocity(dir * (push * (M - m) / M));
			s->AddVelocity(dir * (-push * m / M)); // (no change docked: the composite moves it)
		}
		if (SuperVessel *sv = s->supervessel) { sv->ResetMassAndCG(); sv->CalcPMI(); } // (its mass and inertia without the piece)
		if (!s->InPlayback()) { // (the flight recorder: played back, the part leaves again)
			char ev[160];
			snprintf(ev, sizeof(ev), "%s %.4g", id.c_str(), push);
			v->RecordEvent("JETTISON", ev);
		}
		LOGOUT("Vessel %s: jettisoned %s (%d parts, %.0f kg) as debris", ShipName().c_str(), id.c_str(), n, m);
		creator::flightlog::Note(v->GetHandle(), creator::flightlog::JETTISON, id, "", false); // [flightlog]
	}

	void Release (const std::string &id, double push)
	{
		auto it = h.attachments->find(id);
		if (it == h.attachments->end() || !it->second) return;
		ATTACHMENTHANDLE ah = it->second;
		OBJHANDLE other = v->GetAttachmentStatus(ah);
		if (!other) return;
		// a child hanging here: let go; this ship hanging from a parent: the parent lets go
		bool toParent = false;
		for (const auto &a : def->attachments) if (a.id == id) toParent = a.toParent;
		if (!toParent) v->DetachChild(ah, std::max(push, 0.0));
		else if (VESSEL *p = oapiGetVesselInterface(other)) {
			for (DWORD i = 0; i < p->AttachmentCount(false); i++) {
				ATTACHMENTHANDLE pa = p->GetAttachmentHandle(false, i);
				if (p->GetAttachmentStatus(pa) == v->GetHandle()) { p->DetachChild(pa, std::max(push, 0.0)); break; }
			}
		}
	}

	void Apply (const vdef::stack::Effect &e)
	{
		if (e.op == "ignite" || e.op == "shutdown") for (const auto &t : e.targets) Ignite(t, e.op == "ignite");
		else if (e.op == "separate") for (const auto &t : e.targets) Separate(t, e.push, e.spin);
		else if (e.op == "jettison") for (const auto &t : e.targets) Jettison(t, e.push >= 0 ? e.push : 1.0);
		else if (e.op == "release") for (const auto &t : e.targets) { if (t == "stand") standLet = true; else Release(t, e.push); } // [impl16] (the stand: StandHold)
		else if (e.op == "action") { if (!e.targets.empty()) generic_vessel::RunAction(v->GetHandle(), e.targets[0].c_str()); }
		else if (e.op == "stage") RunNext(false);
	}

	// ---------------------------------------------------------------
	// The sequence
	double Eval (const Expr &x) const
	{
		const auto &ch = x.Channels();
		return x.Eval([&](int i) {
			double val = 0.0;
			if (!self->Channel(ch[i], val)) generic_vessel::GetChannel(v->GetHandle(), ch[i].c_str(), val);
			return val;
		});
	}
	void Continue ()
	{
		while (running >= 0) {
			const Step &st = steps[running];
			if (runEffect >= st.effects.size()) { running = -1; break; }
			const auto &e = st.effects[runEffect++];
			if (e.op == "wait") {
				if (e.seconds > 0.0) { waitLeft = e.seconds; return; }
				continue;
			}
			Apply(e);
		}
	}
	void Run (int i, bool key = false)
	{
		const Step &st = steps[i];
		LOGOUT("Vessel %s: stage step %d of %d: %s", ShipName().c_str(), i + 1, (int)steps.size(), st.id.c_str());
		creator::flightlog::Note(v->GetHandle(), creator::flightlog::STEP, st.id, st.label, key); // [flightlog]
		if (Notify()) {
			std::string title = "Stage: " + (st.label.empty() ? st.id : st.label);
			std::string detail = "Step " + std::to_string(i + 1) + " of " + std::to_string(steps.size());
			flightevent::Post(flightevent::INFO, title.c_str(), detail.c_str());
		}
		next = i + 1;
		running = i;
		runEffect = 0;
		waitLeft = 0.0;
		Continue();
	}
	bool RunNext (bool key)
	{
		if (running >= 0) {
			if (key && Notify()) flightevent::Post(flightevent::INFO, "Stage: the step is still under way", nullptr, nullptr, nullptr, 2.0);
			return false;
		}
		if (next >= (int)steps.size()) {
			if (key && Notify()) flightevent::Post(flightevent::INFO, "Stage: no more steps", nullptr, nullptr, nullptr, 2.0);
			return false;
		}
		if (!enabledExpr[next].Empty() && Eval(enabledExpr[next]) == 0.0) {
			if (key && Notify()) {
				std::string title = (steps[next].label.empty() ? steps[next].id : steps[next].label) + ": not available now";
				flightevent::Post(flightevent::INFO, title.c_str(), nullptr, nullptr, nullptr, 2.5);
			}
			return false;
		}
		Run(next, key); // ([flightlog] key: the Stage key ran it)
		return true;
	}

	// ---------------------------------------------------------------
	// Forwarding: the ignited stages docked follow the ship's commands; the
	// fins of every docked stage follow its attitude commands from lift-off
	void Forward ()
	{
		Vessel *s = Ship();
		Fins();
		bool fwd = false;
		for (const auto &m : members) if (m.ignited && m.docked) fwd = true;
		if (!fwd) {
			if (self->forwarding) {
				self->forwarding = false;
				for (int g = 3; g < 9; g++) { // (the autopilots' authority: the ship's own again)
					Vector M;
					for (ThrustSpec *t : cur[g]) M += crossp(MakeVector(t->dir) * t->maxth0, MakeVector(t->ref));
					s->max_angular_moment[g - 3] = M.length();
				}
			}
			return;
		}
		self->forwarding = true;
		double lvl[3];
		for (int g = 0; g < 3; g++) lvl[g] = cmd[g] ? cmd[g]->level : 0.0;
		Vector T, L;
		for (int g = 0; g < 6; g++) {
			if (cmd[3 + g]) T += ROT_AXIS[g] * cmd[3 + g]->level;
			if (cmd[9 + g]) L += LIN_AXIS[g] * cmd[9 + g]->level;
		}
		Vector Tg (mul(s->GRot(), T)), Lg (mul(s->GRot(), L));
		for (auto &m : members) {
			if (!m.ignited || !m.docked) continue;
			Vessel *mv = Core(m.h);
			if (!mv) continue;
			for (int g = 0; g < 3; g++) mv->SetThrusterGroupLevel((THGROUP_TYPE)g, lvl[g]);
			Vector Tm (tmul(mv->GRot(), Tg)), Lm (tmul(mv->GRot(), Lg));
			for (int g = 0; g < 6; g++) {
				double a = dotp(Tm, ROT_AXIS[g]), b = dotp(Lm, LIN_AXIS[g]);
				if (a > 1e-9) mv->IncThrusterGroupOverride((THGROUP_TYPE)(THGROUP_ATT_PITCHUP + g), std::min(a, 1.0));
				if (b > 1e-9) mv->IncThrusterGroupOverride((THGROUP_TYPE)(THGROUP_ATT_RIGHT + g), std::min(b, 1.0));
			}
		}
		Authority();
	}

	// the control surfaces of every docked member (ignited or not): elevator,
	// rudder, ailerons, as the core's attitude controls, in the member's frame
	void Fins ()
	{
		if (!anyDocked) return;
		Vessel *s = Ship();
		Vector T;
		for (int g = 0; g < 6; g++) if (cmd[3 + g]) T += ROT_AXIS[g] * cmd[3 + g]->level;
		Vector Tg (mul(s->GRot(), T));
		for (auto &m : members) {
			Vessel *mv = m.docked ? Core(m.h) : nullptr;
			if (!mv || !mv->nctrlsurf) continue;
			Vector Tm (tmul(mv->GRot(), Tg));
			VESSEL *mi = mv->GetModuleInterface();
			mi->SetControlSurfaceLevel(AIRCTRL_ELEVATOR, std::max(-1.0, std::min(1.0, Tm.x)), true);
			mi->SetControlSurfaceLevel(AIRCTRL_RUDDER, std::max(-1.0, std::min(1.0, -Tm.y)), true);
			mi->SetControlSurfaceLevel(AIRCTRL_AILERON, std::max(-1.0, std::min(1.0, Tm.z)), true);
		}
	}

	// The autopilots' authority: the ship's own attitude thrusters and the
	// ignited stages' (thrusters, gimbals) about the stack's centre of
	// gravity, scaled to the inertia each autopilot assumes
	void Authority ()
	{
		Vessel *s = Ship();
		SuperVessel *sv = s->supervessel;
		if (!sv) return;
		Vector vcg, fpmi;
		sv->GetCG(s, vcg);
		sv->GetPMI(s, fpmi);
		int si = -1;
		for (DWORD i = 0; i < sv->nv; i++) if (sv->vlist[i].vessel == s) si = (int)i;
		if (si < 0) return;
		const Matrix &rr = sv->vlist[si].rrot;
		double Isv[3] = {sv->pmi.x * sv->mass, sv->pmi.y * sv->mass, sv->pmi.z * sv->mass};
		for (int i = 0; i < 6; i++) {
			Vector M;
			for (ThrustSpec *t : cur[3 + i]) M += crossp(MakeVector(t->dir) * t->maxth0, MakeVector(t->ref) - vcg);
			double total = M.length();
			for (const auto &m : members) {
				if (!m.ignited || !m.docked) continue;
				Vessel *mv = Core(m.h);
				if (!mv) continue;
				Vector am (tmul(mv->GRot(), mul(s->GRot(), ROT_AXIS[i])));
				for (int j = 0; j < 6; j++) {
					double c = dotp(am, ROT_AXIS[j]);
					if (c <= 1e-6) continue;
					double mm = mv->m_thrusterGroupDef[THGROUP_ATT_PITCHUP + j].ts.empty() ? mv->max_angular_moment[j] : mv->MaxAngularMoment(j);
					total += c * mm;
				}
			}
			int k = i / 2;
			double Ik = 0.0; // (the stack's inertia about the ship's axis k)
			for (int j = 0; j < 3; j++) { double x = rr.data[j * 3 + k]; Ik += x * x * Isv[j]; }
			if (Ik <= 0.0) continue;
			double used = fpmi.data[k] * s->mass;          // (kill rotation: the composite's inertia in this frame, times this vessel's mass)
			double usedOwn = s->pmi.data[k] * s->mass;     // (prograde, level: this vessel's own)
			self->mamCore[i] = total * used / Ik;
			s->max_angular_moment[i] = total * usedOwn / Ik;
		}
	}
};

// =======================================================================

VesselStack::VesselStack (): d (new Impl) {}

VesselStack::~VesselStack ()
{
	if (d && d->v) {
		Vessel *s = d->Ship();
		if (s && s->stack_rt == this) s->stack_rt = nullptr;
	}
}

VesselStack *VesselStack::Create (VESSEL4 *ship, const VesselDef &def, const Handles &h)
{
	Stack stack;
	std::vector<Step> steps;
	if (!Read(def, stack, steps, nullptr)) return nullptr;
	VesselStack *vs = new VesselStack;
	Impl &d = *vs->d;
	d.self = vs, d.v = ship, d.def = &def, d.h = h;
	d.stack = std::move(stack), d.steps = std::move(steps);
	for (const auto &m : d.stack.members) { Impl::MemberRt r; r.def = &m; d.members.push_back(r); }
	for (const auto &st : d.steps) {
		Expr a, e;
		std::string err;
		if (!a.Parse(st.autoWhen, err)) LOGOUT_WARN("Vessel class %s: sequence/%s/auto: %s", def.className.c_str(), st.id.c_str(), err.c_str());
		if (!e.Parse(st.enabledWhen, err)) LOGOUT_WARN("Vessel class %s: sequence/%s/enabledWhen: %s", def.className.c_str(), st.id.c_str(), err.c_str());
		d.autoExpr.push_back(std::move(a));
		d.enabledExpr.push_back(std::move(e));
	}
	for (const auto &a : def.actions) for (const auto &e : a.effects) if (e.op == "stage") d.stageAction = true;
	for (size_t i = 0; i < d.steps.size() && d.releaseStep < 0; i++) // [impl16]
		for (const auto &e : d.steps[i].effects)
			if (e.op == "release" && std::find(e.targets.begin(), e.targets.end(), "stand") != e.targets.end()) d.releaseStep = (int)i;

	Vessel *s = d.Ship();
	// the groups as the definition made them
	auto ids = [&](int g) -> std::vector<std::string> {
		if (g == 0) return def.groups.main;
		if (g == 1) return def.groups.retro;
		if (g == 2) return def.groups.hover;
		auto it = def.groups.rcs.find(RCS_GROUPS[g - 3]);
		return it != def.groups.rcs.end() ? it->second : std::vector<std::string>();
	};
	for (int g = 0; g < NGROUP; g++) {
		for (const auto &id : ids(g)) {
			auto it = h.thrusters->find(id);
			if (it != h.thrusters->end() && it->second) d.own[g].push_back((ThrustSpec*)it->second);
		}
		d.cur[g] = s->m_thrusterGroupDef[g].ts;
	}
	// the ship's own engines that a step ignites wait for it
	for (const auto &st : d.steps)
		for (const auto &e : st.effects) {
			if (e.op != "ignite") continue;
			for (const auto &t : e.targets) {
				if (t == "ship") d.lit[0] = d.lit[1] = d.lit[2] = Impl::OFF;
				for (int g = 0; g < 3; g++) if (t == STD_GROUPS[g]) d.lit[g] = Impl::OFF;
				// [impl18] a thruster or a part of the ship's: those engines held until the step
				if (t == "ship" || d.Find(t) || h.userGroups->count(t)) continue;
				bool isStd = false;
				for (int g = 0; g < 3; g++) if (t == STD_GROUPS[g]) isStd = true;
				if (isStd) continue;
				std::vector<ThrustSpec*> l;
				auto th = h.thrusters->find(t);
				if (th != h.thrusters->end() && th->second) l.push_back((ThrustSpec*)th->second);
				else
					for (const auto &x : def.thrusters) {
						std::string xp = x.part;
						if (xp.empty() && h.thrusterParts) { auto o = h.thrusterParts->find(x.id); if (o != h.thrusterParts->end()) xp = o->second; }
						if (xp.empty()) { auto f = x.extra.find("from"); if (f != x.extra.end() && f->is_string()) xp = f->get<std::string>(); }
						if (xp != t) continue;
						bool eng = false;
						for (int g = 0; g < 3; g++) for (const auto &id : ids(g)) if (id == x.id) eng = true;
						auto xh = h.thrusters->find(x.id);
						if (eng && xh != h.thrusters->end() && xh->second) l.push_back((ThrustSpec*)xh->second);
					}
				if (l.empty()) continue;
				d.engines[t] = l;
				d.held.insert(t);
			}
		}
	// the command thrusters: no thrust, a few grams of their own propellant
	// (a thruster keeps its level only while it has some); while members
	// are docked they are in the ship's groups and hold its commands
	if (!d.stack.members.empty()) {
		d.cmdTank = (TankSpec*)ship->CreatePropellantResource(1e-6, 1e-6);
		for (int g = 0; g < NGROUP; g++) // (an Isp as the group's own, for the instruments' figures)
			d.cmd[g] = (ThrustSpec*)ship->CreateThruster(_V(0, 0, 0), _V(0, 0, 1), 0.0, (PROPELLANT_HANDLE)d.cmdTank,
				d.own[g].empty() ? 3000.0 : d.own[g][0]->isp0);
	}
	// [r19] crossfeed: each thruster burning a member's tank gets a feed tank of its own (1 s of its full flow,
	// empty: filled from the member once it is found), its own tanks to fall back on
	for (const auto &t : def.thrusters) {
		std::string mem, tid;
		if (!vdef::SplitMemberTank(t.tank, mem, tid)) continue;
		auto th = h.thrusters->find(t.id);
		if (!d.Find(mem)) { LOGOUT_WARN("Vessel class %s: thruster %s: no member \"%s\" in the stack: no crossfeed", def.className.c_str(), t.id.c_str(), mem.c_str()); continue; }
		if (th == h.thrusters->end() || !th->second) continue;
		Impl::Crossfeed c;
		c.thruster = t.id, c.member = mem, c.tank = tid, c.th = th->second;
		const double flow = t.thrust / (t.isp > 0 ? t.isp : 5e4);
		c.flow = flow;
		c.feed = ship->CreatePropellantResource(std::max(flow * 1.0, 1e-6), 0.0);
		auto f = t.extra.find("feed");
		if (f != t.extra.end() && f->is_array() && h.tanks)
			for (const auto &x : *f) {
				if (!x.is_string()) continue;
				auto k = h.tanks->find(x.get<std::string>());
				if (k != h.tanks->end() && k->second) c.own.push_back(k->second);
			}
		ship->SetThrusterResource(c.th, c.feed);
		d.crossfeeds.push_back(c);
	}
	d.Compose(false);
	s->stack_rt = vs;
	return vs;
}

bool VesselStack::CrossfeedActive (const std::string &thrusterId) const
{
	for (const auto &c : d->crossfeeds) if (c.thruster == thrusterId) return c.active;
	return false;
}

void VesselStack::PostCreation ()
{
	Impl &x = *d;
	if (!x.stack.members.empty()) {
		x.Locate();
		if (!x.stackMade) x.Build();
		else x.ReleaseApart();
		x.stackMade = true;
	}
	x.Compose(false);
	x.Crossfeeds(); // [r19] (the feed tanks filled, or the own tanks taken, before the first step)
	// (the commands as saved: the throttle the stages follow)
	for (int g = 0; g < 3; g++)
		if (x.loadedCmd[g] >= 0.0) for (ThrustSpec *t : x.cur[g]) x.Ship()->SetThrusterLevel(t, x.loadedCmd[g]);
}

void VesselStack::PreStep (double simdt)
{
	if (!d->crossfeeds.empty()) d->FillFeeds(simdt); // [r19]
}

void VesselStack::PostStep (double simt, double simdt)
{
	Impl &x = *d;
	if (!x.stack.members.empty()) x.Locate();
	x.Crossfeeds(); // [r19] (propellant flows also in a recording played back: the burn is the physics')
	if (x.Ship()->InPlayback()) return; // (a recording plays: its own events stage it)
	x.NoteLevels(); // [impl18]
	x.Compose(false);
	// the sequence: a wait under way, else the step due when its condition holds
	if (x.running >= 0) {
		x.waitLeft -= simdt;
		if (x.waitLeft <= 0.0) { x.waitLeft = 0.0; x.Continue(); }
	} else if (!x.holdAuto && x.next < (int)x.steps.size() && !x.autoExpr[x.next].Empty() && x.Eval(x.autoExpr[x.next]) != 0.0) { // [stages] (held: not by itself)
		x.Run(x.next);
	}
	if (!x.stack.members.empty()) x.Forward();
}

void VesselStack::SaveState (FILEHANDLE scn)
{
	Impl &x = *d;
	char line[512];
	if (!x.stack.members.empty()) {
		oapiWriteLine(scn, (char*)"  STACK made");
		std::string lit;
		for (const auto &m : x.members) if (m.ignited) lit += " " + m.def->id;
		if (!lit.empty()) { snprintf(line, sizeof(line), "  STACK_LIT%s", lit.c_str()); oapiWriteLine(scn, line); }
	}
	static const char *L[3] = {"auto", "on", "off"};
	snprintf(line, sizeof(line), "  STACK_SHIP %s %s %s %.6g %.6g %.6g", L[x.lit[0]], L[x.lit[1]], L[x.lit[2]],
		x.CommandLevel(0), x.CommandLevel(1), x.CommandLevel(2));
	oapiWriteLine(scn, line);
	if (!x.engines.empty()) { // [impl18] the engines still held
		std::string l = "  STACK_HELD";
		for (const auto &t : x.held) l += " " + t;
		oapiWriteLine(scn, (char*)l.c_str());
	}
	for (const auto &c : x.crossfeeds) { // [r19] what a crossfed engine's feed tank holds (the rest is the member's)
		snprintf(line, sizeof(line), "  STACK_FEED %s %.6g", c.thruster.c_str(), x.v->GetPropellantMass(c.feed));
		oapiWriteLine(scn, line);
	}
	if (!x.steps.empty()) {
		if (x.running >= 0) snprintf(line, sizeof(line), "  STAGE_STEP %s %d %.4f", x.steps[x.running].id.c_str(), (int)x.runEffect, x.waitLeft);
		else snprintf(line, sizeof(line), "  STAGE_STEP %s", x.next < (int)x.steps.size() ? x.steps[x.next].id.c_str() : "end");
		oapiWriteLine(scn, line);
	}
}

bool VesselStack::ParseLine (const char *line)
{
	Impl &x = *d;
	char key[32] = "";
	if (sscanf(line, " %31s", key) != 1) return false;
	const char *rest = line + strspn(line, " \t") + strlen(key);
	if (!strcmp(key, "STACK")) { x.stackMade = true; return true; }
	if (!strcmp(key, "STACK_LIT")) {
		char id[128];
		int n = 0;
		while (sscanf(rest, " %127s%n", id, &n) == 1) {
			rest += n;
			if (auto *m = x.Find(id)) m->ignited = true;
			else LOGOUT_WARN("Vessel %s: STACK_LIT: no member \"%s\" (skipped)", x.ShipName().c_str(), id);
		}
		return true;
	}
	if (!strcmp(key, "STACK_HELD")) { // [impl18]
		x.held.clear();
		char id[128];
		int n = 0;
		while (sscanf(rest, " %127s%n", id, &n) == 1) {
			rest += n;
			if (x.engines.count(id)) x.held.insert(id);
		}
		return true;
	}
	if (!strcmp(key, "STACK_FEED")) { // [r19]
		char id[128] = "";
		double m = 0.0;
		if (sscanf(rest, " %127s %lf", id, &m) == 2)
			for (auto &c : x.crossfeeds) if (c.thruster == id) {
				m = std::max(0.0, m);
				if (m > x.v->GetPropellantMaxMass(c.feed)) x.v->SetPropellantMaxMass(c.feed, m); // (saved at time acceleration: more than 1 s of flow)
				x.v->SetPropellantMass(c.feed, m);
			}
		return true;
	}
	if (!strcmp(key, "STACK_SHIP")) {
		char w[3][16] = {"", "", ""};
		double c[3];
		if (sscanf(rest, " %15s %15s %15s %lf %lf %lf", w[0], w[1], w[2], c, c + 1, c + 2) == 6)
			for (int g = 0; g < 3; g++) x.loadedCmd[g] = std::max(0.0, std::min(1.0, c[g]));
		for (int g = 0; g < 3; g++)
			x.lit[g] = !strcmp(w[g], "on") ? Impl::ON : !strcmp(w[g], "off") ? Impl::OFF : !strcmp(w[g], "auto") ? Impl::AUTO : x.lit[g];
		return true;
	}
	if (!strcmp(key, "STAGE_STEP")) {
		char id[128] = "";
		int eff = -1;
		double left = 0.0;
		int n = sscanf(rest, " %127s %d %lf", id, &eff, &left);
		if (n < 1) return true;
		if (!strcmp(id, "end")) { x.next = (int)x.steps.size(); x.running = -1; return true; }
		int i = -1;
		for (size_t k = 0; k < x.steps.size(); k++) if (x.steps[k].id == id) i = (int)k;
		if (i < 0) { LOGOUT_WARN("Vessel %s: STAGE_STEP: no step \"%s\" in the sequence (skipped)", x.ShipName().c_str(), id); return true; }
		if (n >= 3 && eff >= 0) { x.running = i, x.next = i + 1, x.runEffect = (size_t)eff, x.waitLeft = std::max(0.0, left); }
		else { x.running = -1, x.next = i; }
		return true;
	}
	return false;
}

bool VesselStack::ConsumeKey (DWORD key, bool down, char *kstate)
{
	Impl &x = *d;
	if (!down || x.steps.empty() || x.stageAction) return false;
	if (key != OAPI_KEY_SPACE || KEYMOD_CONTROL(kstate) || KEYMOD_ALT(kstate) || KEYMOD_SHIFT(kstate)) return false;
	x.RunNext(true);
	return true;
}

// [stages] the hangar's tests
bool VesselStack::RunStep (int i)
{
	if (d->running >= 0 || i < 0 || i >= (int)d->steps.size()) return false;
	d->Run(i);
	return true;
}
bool VesselStack::Running () const { return d->running >= 0; }
int VesselStack::Due () const { return d->next; }
int VesselStack::Steps () const { return (int)d->steps.size(); }
void VesselStack::HoldAuto (bool hold) { d->holdAuto = hold; }
bool VesselStack::ReleasesStand () const { return d->releaseStep >= 0; }
bool VesselStack::StandReleased () const { return d->standLet || (d->releaseStep >= 0 && d->next > d->releaseStep); }

void VesselStack::KeyHelp (std::vector<std::pair<std::string, std::string>> &rows) const
{
	if (!d->steps.empty() && !d->stageAction) rows.push_back({"Next stage", "Space"});
}

void VesselStack::Effect (const ActionEffect &a, bool playback)
{
	if (playback) return;
	vdef::stack::Effect e;
	std::string err;
	if (!FromAction(a, e, err)) { LOGOUT_WARN("Vessel %s: %s: %s", d->ShipName().c_str(), a.op.c_str(), err.c_str()); return; }
	if (e.op == "wait") return;
	d->Apply(e);
}

bool VesselStack::PlaybackEvent (const char *type, const char *event)
{
	if (!type) return false;
	const char *k = "JETTISON";
	for (const char *p = type; *p || *k; p++, k++) if (toupper((unsigned char)*p) != *k) return false;
	char id[128] = "";
	double push = 1.0;
	if (sscanf(event ? event : "", " %127s %lf", id, &push) < 1) return true;
	d->Jettison(id, push);
	return true;
}

bool VesselStack::Channel (const std::string &name, double &val) const
{
	const Impl &x = *d;
	if (name == "stage:step") { val = x.next; return !x.steps.empty(); }
	if (name.compare(0, 10, "crossfeed:") == 0) { // [r19]
		for (const auto &c : x.crossfeeds) if (c.thruster == name.substr(10)) { val = c.active ? 1.0 : 0.0; return true; }
		return false;
	}
	if (name.compare(0, 6, "stack:") != 0) return false;
	size_t dot = name.find('.', 6);
	if (dot == std::string::npos) return false;
	std::string id = name.substr(6, dot - 6);
	for (const auto &m : x.members) {
		if (m.def->id != id) continue;
		val = 0.0;
		if (Core(m.h)) generic_vessel::GetChannel(m.h, name.c_str() + dot + 1, val);
		return true;
	}
	return false;
}

bool VesselStack::SetChannel (const std::string &name, double val)
{
	Impl &x = *d;
	if (name.compare(0, 6, "stack:") != 0) return false;
	size_t dot = name.find('.', 6);
	if (dot == std::string::npos) return false;
	std::string id = name.substr(6, dot - 6);
	for (const auto &m : x.members)
		if (m.def->id == id) return Core(m.h) && generic_vessel::SetChannel(m.h, name.c_str() + dot + 1, val);
	return false;
}
