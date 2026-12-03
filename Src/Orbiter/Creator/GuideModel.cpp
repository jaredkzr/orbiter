// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [guided] The guide's steps and conditions (GuideModel.h).

#include "GuideModel.h"
#include "Kit.h"
#include "Model.h" // [impl13] (ComputeAuthority)
#include "StageModel.h" // [impl16] (DropOrder)
#include "PartsAero.h" // [r19] (a spaceplane's balance step)
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace creator {
namespace guide {

using vdef::json;
using vdef::VesselDef;

namespace {
	// what the ship's kit parts are: by their type's category and what it makes
	struct KitView {
		bool any = false, command = false, tank = false, engine = false, steer = false, stand = false, joint = false;
	};
	KitView Look (const VesselDef &def, const kit::Catalogue *cat)
	{
		KitView k;
		if (!cat) return k;
		for (const vdef::Part &p : def.parts) {
			vdef::Vec3 cv;
			if (p.mirrorOf.empty () && kit::CabinView (p.extra.value ("kit", json ()), cv)) k.command = true; // [r19] (task 5.2: a shape's cabin is the crew's place, as a pod)
			const kit::Type *t = cat->Find (kit::KitType (def, p.id));
			if (!t) continue;
			k.any = true;
			std::string c = t->category;
			std::transform (c.begin (), c.end (), c.begin (), ::tolower);
			const json &mk = t->data.contains ("makes") && t->data["makes"].is_object () ? t->data["makes"] : json::object ();
			if (c == "command") k.command = true;
			if (mk.contains ("tank") || c == "tanks") k.tank = true;
			if (c == "engines" || mk.contains ("thruster")) k.engine = true;
			if (mk.contains ("surface") || mk.contains ("airfoil") || (c == "thrusters")) k.steer = true;
			if (mk.contains ("touchdown")) k.stand = true;
			if (mk.contains ("joint")) k.joint = true;
		}
		return k;
	}
	std::string Fmt (const char *f, double x) { char b[128]; snprintf (b, sizeof (b), f, x); return b; }

	// [r19] what a spaceplane's steps ask of the ship (design 19, 7.6), read from the definition
	struct PlaneView {
		bool fuselage = false, wings = false, tail = false, engines = false, gear = false;
	};
	PlaneView LookPlane (const VesselDef &def, const kit::Catalogue *cat)
	{
		PlaneView v;
		auto twinned = [&](const std::string &id) {
			for (const vdef::Part &q : def.parts) if (q.mirrorOf == id) return true;
			return false;
		};
		for (const vdef::Part &p : def.parts) {
			if (!p.mirrorOf.empty ()) continue;
			const json k = p.extra.value ("kit", json ());
			if (!k.is_object ()) continue;
			const std::string shape = k.value ("shape", std::string ());
			vdef::Vec3 cv;
			if (shape == "loft" && kit::CabinView (k, cv)) v.fuselage = true; // a fuselage with a cabin (the camera, the crew)
			if (shape == "panel") {
				// what the panel began as (its starter): the Airframe type holding it (tail, canard, wing), or the plain
				// "Shapes" panel's own starters ("tail", "canard"); anything else is a wing
				const std::string starter = k.value ("starter", std::string ());
				const kit::Type *t = cat ? kit::StarterType (*cat, "panel", starter) : nullptr;
				const std::string role = t && t->category == "Airframe" ? t->id : starter;
				if (role == "tail") v.tail = true;
				else if (role != "canard" && twinned (p.id)) v.wings = true; // a pair: the panel and its mirror twin
			}
		}
		// a main engine fed: a main-group thruster with a tank it can reach, its own (with propellant room, and the
		// propellant it burns: kit::UnfedEngines) or a docked member's (a crossfeed)
		std::set<std::string> unfed;
		if (cat) for (const kit::Unfed &u : kit::UnfedEngines (def, *cat)) unfed.insert (u.thruster);
		for (const std::string &id : def.groups.main) {
			const vdef::Thruster *th = nullptr;
			for (const vdef::Thruster &t : def.thrusters) if (t.id == id) th = &t;
			if (!th || th->tank.empty () || unfed.count (id)) continue;
			std::string mem, tid;
			const vdef::Tank *tk = def.FindTank (th->tank);
			if (vdef::SplitMemberTank (th->tank, mem, tid) || (tk && tk->capacity > 0)) v.engines = true;
		}
		// gear: three touchdown points (in one set) made by parts that make touchdown points (legs, wheels) - not
		// the hull's fallback base
		for (const vdef::TouchdownSet &ts : def.gear.sets) {
			int n = 0;
			for (const vdef::TouchdownPoint &pt : ts.points) {
				if (pt.part.empty () || !def.FindPart (pt.part) || !cat) continue;
				const kit::Type *t = cat->Find (kit::KitType (def, pt.part));
				if (t && t->data.contains ("makes") && t->data["makes"].is_object () && t->data["makes"].contains ("touchdown")) n++;
			}
			if (n >= 3) v.gear = true;
		}
		return v;
	}

	/// [r19] a spaceplane's steps (design 19, 7.6)
	void PlaneSteps (std::vector<Step> &s, const VesselDef &def, const kit::Catalogue *cat, const Facts &f)
	{
		PlaneView v = LookPlane (def, cat);
		bool balanced = false;
		if (f.balanced >= 0) balanced = f.balanced > 0;
		else { partsaero::Balance b = partsaero::Check (def); balanced = b.valid && b.share >= partsaero::BALANCED; }
		auto add = [&](const char *id, const char *title, const char *text, int where, bool done) {
			Step st;
			st.id = id; st.title = title; st.text = text; st.where = where; st.done = done;
			s.push_back (st);
		};
		add ("plane.fuselage", "A fuselage (with a cabin)",
			"Pick a fuselage in the bin (Airframe) and click in the view: the first part is the root of the ship. Its cabin "
			"(between two stations, in Shape mode) is the pilot's place: the cockpit camera, the crew and the panel.", BUILD, v.fuselage);
		add ("plane.wings", "Wings",
			"Pick a wing (Airframe) and drag it onto the fuselage's side: Mirror makes the other one. Shape mode sets the "
			"span, the sweep and the chords.", BUILD, v.wings);
		add ("plane.tail", "A tail",
			"A fin on the fuselage's back, or fins on the wing tips (Airframe, Tail): they keep it pointing into the wind and steer it in yaw.",
			BUILD, v.tail);
		add ("plane.engines", "Engines (in nacelles or on the fuselage)",
			"Pick an engine (Engines) and put it on the back of the fuselage or of a nacelle. It burns from a tank: one "
			"inside the fuselage (Shape mode: a tank between two stations) or a tank part.", BUILD, v.engines);
		add ("plane.gear", "Gear",
			"A nose wheel and a pair of main wheels (Ground): three points to roll on, the main pair a little behind the centre of gravity.",
			BUILD, v.gear);
		add ("plane.balance", "Balance",
			"The wings' lift must act behind the centre of gravity by 5 % of their mean chord or more (Checks). Slide the wings "
			"aft, or Balance it for me in Systems, Aerodynamics.", SYSTEMS, balanced);
		add ("plane.fly", "Fly from the runway",
			"Fly: it starts on the runway at Cape Canaveral (SLF 33). Open the throttle (Ctrl+Num+), pull up gently at take-off "
			"speed. Every flight is recorded; Back to the hangar shows its report.", NONE, f.flights >= 1);
		add ("plane.again", "Change one thing and fly again",
			"Flights shows the report: how high, how fast, where the fuel went. Change one thing (the wings' size, a bigger "
			"tank), then Fly again: the report compares the two flights.", FLIGHTS, f.versions >= 2);
	}
}

std::string Title (const VesselDef &def, const kit::Catalogue *cat)
{
	if (Spaceplane (def)) return "Building a spaceplane"; // [r19]
	return Look (def, cat).any || def.parts.empty () ? "Building from parts" : "A ship from a mesh";
}

std::vector<Step> Steps (const VesselDef &def, const kit::Catalogue *cat, const Facts &f)
{
	std::vector<Step> s;
	if (Spaceplane (def)) { // [r19] (design 19, 7.6: a spaceplane's own steps; a rocket's below, unchanged)
		PlaneSteps (s, def, cat, f);
		std::set<std::string> sk = Skipped (def);
		for (Step &st : s) st.skipped = sk.count (st.id) > 0;
		return s;
	}
	KitView k = Look (def, cat);
	bool kitShip = k.any || def.parts.empty ();
	bool engines = !def.thrusters.empty () && !def.tanks.empty () && (!def.groups.main.empty () || !def.groups.hover.empty ());
	// [impl13] something to steer with: attitude thrusters turning it about all three axes (an
	// engine's gimbal turns it only while it burns, and never in roll), or control surfaces on a
	// ship with wings (in air)
	Authority au = ComputeAuthority (def);
	bool steer = (au.rcs[0] > 0 && au.rcs[1] > 0 && au.rcs[2] > 0) || (!def.aero.surfaces.empty () && !def.aero.airfoils.empty ());
	bool panels = def.cockpit.extra.contains ("panels") && def.cockpit.extra["panels"].is_array () && !def.cockpit.extra["panels"].empty ();
	bool staged = f.staged || def.extra.contains ("sequence") || def.extra.contains ("stack"); // (a stack: kit decouplers alone make none yet)
	bool sequence = def.extra.contains ("sequence") && def.extra["sequence"].is_array () && !def.extra["sequence"].empty ();
	auto add = [&](const char *id, const std::string &title, const std::string &text, int where, bool done, bool optional = false) {
		Step st;
		st.id = id; st.title = title; st.text = text; st.where = where; st.done = done; st.optional = optional;
		s.push_back (st);
	};
	if (kitShip) {
		add ("crew", "A place for the crew, or a probe core",
			"Pick a pod or a probe core in the bin (Command) and click in the view: the first part is the root of the ship.", BUILD, k.command);
		add ("propulsion", "Tanks and engines",
			"Pick a tank: it snaps under the pod. Then an engine: it snaps under the tank, burns from it and joins the main engines. "
			"[ and ] step a part through its sizes; a second tank stacks under the first.", BUILD, k.tank && k.engine && engines);
		add ("steer", "Something to steer with",
			"RCS blocks (pick x4 for four at once) turn it in pitch, yaw and roll, with the engines off too; the editor makes the "
			"attitude groups from them. An engine's gimbal steers only while it burns, and not in roll; fins only in air. "
			"Checks says how fast it turns.", BUILD, steer);
		if (f.twr > 0 && f.twr < 1.3 && k.engine)
			add ("push", "More push at lift-off",
				"Thrust is only " + Fmt ("%.2f", f.twr) + " times the weight: it will climb slowly and waste fuel. "
				"A bigger engine, a smaller tank, or boosters on the sides help: pick one and click a side node; its twin goes on the other side.",
				BUILD, f.twr >= 1.3, true);
		if (!k.stand)
			add ("stand", "Something to stand on (optional)",
				"Legs or wheels, if it should land again. A rocket can do without: it stands on the launch stand on the pad.", BUILD, k.stand, true);
		if (staged || (k.joint && !stages::DropOrder (def).empty ())) // [impl16] (a decoupler that splits the ship)
			add ("stages", "Set up the stages",
				"Each decoupler makes a stage: as you place one, the editor writes a step that drops it and all that hangs from it "
				"(boosters first, then the stages from the bottom up). Read the steps in Stages: Space runs them in flight, one per press. "
				"If a decoupler does not split the ship, Checks says why.", STAGES, sequence);
		// [impl16] the user's rule: on the pad the stand holds a rocket until the step that releases it
		bool rocket = engines && def.aero.airfoils.empty ();
		if (rocket)
			add ("release", "Let go of the launch stand",
				"On the launch pad the stand holds the rocket until Space runs the step \"Release from the stand\" (Checks: Fix it adds "
				"it as the first step). Then open the throttle (Ctrl+Num+): it lifts off once the thrust passes its weight. The next Space runs the rest.",
				STAGES, PadReleaseStep (def) >= 0 && PadFirstStepOk (def));
	} else {
		add ("engines", "Engines and a tank",
			"In Systems: thrusters on the mesh (Place on mesh), a tank they burn from, and the main group. Checks' Fix it does some of it.",
			SYSTEMS, engines);
		add ("stand", "Something to stand on",
			"Touchdown points: Gear, From the mesh (or Fix it in Checks).", SYSTEMS, !def.gear.sets.empty ());
		add ("steer", "Something to steer with",
			"Attitude thrusters: Groups, Auto RCS fills the twelve groups from the thrusters. Or control surfaces for flying in air.", SYSTEMS, steer);
	}
	add ("fly", "Fly it",
		"Fly, then where it starts (from the pad for a rocket: Space releases the stand). Space runs the next step. Every flight is recorded; Back to the hangar shows its report.",
		NONE, f.flights >= 1);
	add ("again", "Change one thing and fly again",
		"Flights shows the report: how high, how fast, where the fuel went. Change one thing (a bigger tank), then Fly again: "
		"the report compares the two flights.", FLIGHTS, f.flights >= 2);
	add ("cockpit", "A look at the cockpit (optional)",
		panels ? "The ship has a panel: in flight F8 shows it. In Cockpit, drag a gauge on and tie it to a tank."
		       : "In Cockpit, + Panel: drag a dial on and tie it to a tank. In flight F8 shows the panel.", COCKPIT, panels, true);
	std::set<std::string> sk = Skipped (def);
	for (Step &st : s) st.skipped = sk.count (st.id) > 0;
	return s;
}

int Current (const std::vector<Step> &steps)
{
	// [impl18] an optional step does not hold the guide up once the ship has flown (its "fly" step, after it,
	// met): the card moves on (the tester's stayed on "Something to stand on (optional)" through five
	// flights). Before that it comes in its turn, with Skip on the card's line
	for (size_t i = 0; i < steps.size (); i++) {
		if (steps[i].done || steps[i].skipped) continue;
		bool passed = false;
		if (steps[i].optional) for (size_t j = i + 1; j < steps.size (); j++) if (steps[j].done && (steps[j].id == "fly" || steps[j].id == "again")) passed = true;
		if (!passed) return (int)i;
	}
	return -1;
}

// ---- [r19] a spaceplane ----------------------------------------------------------------

bool Spaceplane (const VesselDef &def)
{
	auto it = def.extra.find ("creator");
	return it != def.extra.end () && it->is_object () && it->value ("kind", std::string ()) == "spaceplane";
}

void SetSpaceplane (VesselDef &def, bool plane)
{
	if (plane) {
		if (!def.extra.contains ("creator") || !def.extra["creator"].is_object ()) def.extra["creator"] = json::object ();
		def.extra["creator"]["kind"] = "spaceplane";
		return;
	}
	if (!def.extra.contains ("creator") || !def.extra["creator"].is_object ()) return;
	def.extra["creator"].erase ("kind");
	if (def.extra["creator"].empty ()) def.extra.erase ("creator");
}

// ---- kept with the ship ------------------------------------------------------------

namespace {
	const json *Guide (const VesselDef &def)
	{
		auto it = def.meta.extra.find ("guide");
		return it != def.meta.extra.end () && it->is_object () ? &*it : nullptr;
	}
	json &GuideW (VesselDef &def)
	{
		if (!def.meta.extra.contains ("guide") || !def.meta.extra["guide"].is_object ()) def.meta.extra["guide"] = json::object ();
		return def.meta.extra["guide"];
	}
}

std::set<std::string> Skipped (const VesselDef &def)
{
	std::set<std::string> r;
	if (const json *g = Guide (def))
		if (g->contains ("skipped") && (*g)["skipped"].is_array ())
			for (const json &x : (*g)["skipped"]) if (x.is_string ()) r.insert (x.get<std::string> ());
	return r;
}

bool Hidden (const VesselDef &def)
{
	const json *g = Guide (def);
	return g && g->value ("hidden", false);
}

void Skip (VesselDef &def, const std::string &id, bool skip)
{
	std::set<std::string> s = Skipped (def);
	if (skip) s.insert (id); else s.erase (id);
	json &g = GuideW (def);
	if (s.empty ()) g.erase ("skipped");
	else g["skipped"] = json (std::vector<std::string> (s.begin (), s.end ()));
	if (g.empty ()) def.meta.extra.erase ("guide");
}

void Hide (VesselDef &def, bool hide)
{
	json &g = GuideW (def);
	if (hide) g["hidden"] = true; else g.erase ("hidden");
	if (g.empty ()) def.meta.extra.erase ("guide");
}

} // namespace guide
} // namespace creator
