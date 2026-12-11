// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [r19] Creator mode: a ship's tech level, read from its definition alone
// (header only: Tech.h's other functions need the kit catalogue; this needs
// nothing more than the definition, so the Stages model - and its test,
// which links no catalogue - read the level here too, never a copy of it).
// =======================================================================

#ifndef __CREATOR_TECHLEVEL_H
#define __CREATOR_TECHLEVEL_H

#include "VesselDef.h"
#include "KitType.h" // [accfixA] (a part's kit tag)
#include <cmath>
#include <string>

namespace creator {
namespace tech {

	enum Level { LEGACY, REAL, FUTURE };

	/// A ship's level: its extra creator.tech ("real", "future"); LEGACY without it (or with another word)
	inline Level Of (const vdef::VesselDef &def)
	{
		auto c = def.extra.find ("creator");
		if (c == def.extra.end () || !c->is_object ()) return LEGACY;
		auto t = c->find ("tech");
		if (t == c->end () || !t->is_string ()) return LEGACY;
		const std::string w = t->get<std::string> ();
		return w == "real" ? REAL : w == "future" ? FUTURE : LEGACY;
	}

	/// [accfixA] Whether the ship's stages drop through decouplers: a part of the kit's decoupler or side decoupler type
	/// (KitType.h: PartKind's test too; a mirror twin by its source's type) with a part hanging from it. The hangar's stack:
	/// one ship, its stages dropped as debris ("stages as docked vessels" at run time), not the calibration file's members
	inline bool DecouplerStages (const vdef::VesselDef &def)
	{
		for (const auto &p : def.parts) {
			if (!kittag::IsDecouplerName (kittag::Name (def, p))) continue;
			for (const auto &q : def.parts) if (q.parent == p.id) return true;
		}
		return false;
	}
	/// [accfixA] Stack members (extra.stack.members, the calibration file's form)
	inline bool StackMembers (const vdef::VesselDef &def)
	{
		auto s = def.extra.find ("stack");
		if (s == def.extra.end () || !s->is_object ()) return false;
		auto m = s->find ("members");
		return m != s->end () && m->is_array () && !m->empty ();
	}
	/// [accfixA] The ship's kind as the "New ship" card set it: a spaceplane (extra creator.kind; Tech.h's Spaceplane)
	inline bool KindSpaceplane (const vdef::VesselDef &def)
	{
		auto c = def.extra.find ("creator");
		return c != def.extra.end () && c->is_object () && c->value ("kind", std::string ()) == "spaceplane";
	}
	/// [accfixA] The player's launch choice (extra creator.launch: "upright", from the pad; "level", from the runway; ""
	/// none - the rule decides). Kept by the reader (the creator bag), ignored by the run time
	inline std::string LaunchChoice (const vdef::VesselDef &def)
	{
		auto c = def.extra.find ("creator");
		if (c == def.extra.end () || !c->is_object ()) return std::string ();
		const std::string w = c->value ("launch", std::string ());
		return w == "upright" || w == "level" ? w : std::string ();
	}
	inline void SetLaunchChoice (vdef::VesselDef &def, const std::string &w)
	{
		if (w.empty ()) {
			auto c = def.extra.find ("creator");
			if (c != def.extra.end () && c->is_object ()) c->erase ("launch");
			return;
		}
		if (!def.extra.contains ("creator") || !def.extra["creator"].is_object ()) def.extra["creator"] = vdef::json::object ();
		def.extra["creator"]["launch"] = w;
	}
	/// [accfixA] fix 2: the axis of the thrust that lifts it off - the net thrust (design frame, part frames placed) of every
	/// engine that burns at lift-off: the main and hover groups and the solid motors (a thruster with a solid plume), not the
	/// RCS or the retros. 1: within 45 deg of +z, the axis a stack stands on; -1: further off (a root turned by hand: the
	/// tester's orbiter at rot -90, its SSME - pushing along +y - in Hover, its boosters in Main); 0: no such engine
	inline int LiftAxis (const vdef::VesselDef &def)
	{
		auto in = [](const std::vector<std::string> &l, const std::string &id) { for (const auto &x : l) if (x == id) return true; return false; };
		auto rcs = [&](const std::string &id) { for (const auto &g : def.groups.rcs) if (in (g.second, id)) return true; return false; };
		double F[3] = { 0, 0, 0 };
		for (const auto &t : def.thrusters) {
			bool solid = false;
			auto pl = t.extra.find ("plume");
			if (pl != t.extra.end () && pl->is_object ()) solid = pl->value ("type", std::string ()) == "solid";
			if (!(in (def.groups.main, t.id) || in (def.groups.hover, t.id) || solid) || in (def.groups.retro, t.id) || rcs (t.id)) continue;
			vdef::Vec3 d = t.dir;
			if (!t.part.empty ()) {
				const vdef::Part *p = def.FindPart (t.part);
				if (!p) continue; // (its part removed: the kit drops it as it rewires - the stance is made before that)
				d = vdef::PlacementOf (def, *p).ApplyDir (d);
			}
			for (int i = 0; i < 3; i++) F[i] += t.thrust * d[i];
		}
		const double l = std::sqrt (F[0] * F[0] + F[1] * F[1] + F[2] * F[2]);
		if (!(l > 0)) return 0;
		return F[2] / l >= 0.70710678118654752 ? 1 : -1; // (cos 45 deg)
	}
	/// [accfixA] The lift-off thrust more than 45 deg off +z (LiftAxis -1: Checks' tip "turn the root in Build")
	inline bool ThrustOffAxis (const vdef::VesselDef &def) { return LiftAxis (def) < 0; }

	/// [accfixB] (B2) Whether a thruster burns at lift-off (LiftAxis' engines: the main and hover groups and the solid
	/// motors, not the RCS or the retros)
	inline bool LiftsOffWith (const vdef::VesselDef &def, const vdef::Thruster &t, bool *solid = nullptr)
	{
		auto in = [](const std::vector<std::string> &l, const std::string &id) { for (const auto &x : l) if (x == id) return true; return false; };
		bool s = false;
		auto pl = t.extra.find ("plume");
		if (pl != t.extra.end () && pl->is_object ()) s = pl->value ("type", std::string ()) == "solid";
		if (solid) *solid = s;
		if (in (def.groups.retro, t.id)) return false;
		for (const auto &g : def.groups.rcs) if (in (g.second, t.id)) return false;
		return in (def.groups.main, t.id) || in (def.groups.hover, t.id) || s;
	}
	/// [accfixB] (B2) The lift-off thrust line against the centre of gravity: the engines that burn at lift-off (LiftsOffWith)
	/// at their sea-level thrust (the vacuum thrust times the Isp at pRef over the vacuum Isp, as Orbiter's falls), in the
	/// design frame (part frames placed); the CG the parts' (vdef::ComputeMassProps: the run time's - the propellant has no
	/// place of its own there). miss: from the CG to the nearest point of the line the thrust acts along [m]; dir: the thrust's
	/// direction. False: no engine burns at lift-off
	inline bool LiftThrustMiss (const vdef::VesselDef &def, vdef::Vec3 &miss, vdef::Vec3 &dir, const vdef::AutoInertia &autoInertia = nullptr)
	{
		const vdef::Vec3 cg = vdef::ComputeMassProps (def, autoInertia).cg;
		double F[3] = { 0, 0, 0 }, T[3] = { 0, 0, 0 };
		for (const auto &t : def.thrusters) {
			if (!LiftsOffWith (def, t)) continue;
			vdef::Vec3 p = t.pos, d = t.dir;
			if (!t.part.empty ()) {
				const vdef::Part *pp = def.FindPart (t.part);
				if (!pp) continue;
				const vdef::Placement pl = vdef::PlacementOf (def, *pp);
				p = pl.Apply (p), d = pl.ApplyDir (d);
			}
			const double l = std::sqrt (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
			if (!(l > 0)) continue;
			const double f = (t.ispRef && t.isp > 0 ? t.thrust * (*t.ispRef / t.isp) : t.thrust) / l;
			const double fv[3] = { f * d[0], f * d[1], f * d[2] }, r[3] = { p[0] - cg[0], p[1] - cg[1], p[2] - cg[2] };
			for (int i = 0; i < 3; i++) F[i] += fv[i];
			T[0] += r[1] * fv[2] - r[2] * fv[1], T[1] += r[2] * fv[0] - r[0] * fv[2], T[2] += r[0] * fv[1] - r[1] * fv[0];
		}
		const double F2 = F[0] * F[0] + F[1] * F[1] + F[2] * F[2];
		if (!(F2 > 0)) return false;
		// (the line's nearest point to the CG: F x T / |F|^2 - for one force the part of its lever across it)
		miss = vdef::Vec3{ (F[1] * T[2] - F[2] * T[1]) / F2, (F[2] * T[0] - F[0] * T[2]) / F2, (F[0] * T[1] - F[1] * T[0]) / F2 };
		const double l = std::sqrt (F2);
		dir = vdef::Vec3{ F[0] / l, F[1] / l, F[2] / l };
		return true;
	}
	/// [accfixB] (B2) The engines Checks' "Point the main engines through the centre of gravity" turns: the parts of the
	/// liquid engines that burn at lift-off (not a solid motor), each once (a mirror twin follows its source)
	inline std::vector<std::string> AimableEngines (const vdef::VesselDef &def)
	{
		std::vector<std::string> out;
		for (const auto &t : def.thrusters) {
			bool solid = false;
			if (t.part.empty () || !LiftsOffWith (def, t, &solid) || solid) continue;
			const vdef::Part *p = def.FindPart (t.part);
			if (!p) continue;
			if (!p->mirrorOf.empty ()) p = def.FindPart (p->mirrorOf);
			if (!p || !p->extra.contains ("kit") || p->extra["kit"].contains ("shape")) continue; // (a kit engine, not a shape's motor)
			bool seen = false;
			for (const auto &x : out) if (x == p->id) seen = true;
			if (!seen) out.push_back (p->id);
		}
		return out;
	}
	/// [accfixB] (B2) A stack launch whose lift-off thrust misses the CG by more than this gets Checks' tip [m]
	constexpr double THRUST_MISS_TIP = 0.1;
	/// [accfixA] The launch the ship would have, its main thrust's axis aside: the player's choice; else (the rule) a ship
	/// that is not a spaceplane, with stages to drop (members or decoupler stages), whose sequence lifts it off (a stand
	/// release, or an ignite before any drop: vdef::LiftsOff). A Legacy ship: none
	inline bool UprightLaunch (const vdef::VesselDef &def)
	{
		if (Of (def) == LEGACY) return false;
		const std::string c = LaunchChoice (def);
		if (!c.empty ()) return c == "upright";
		return !KindSpaceplane (def) && (StackMembers (def) || DecouplerStages (def)) && vdef::LiftsOff (def);
	}
	/// [accfixA] A ship launched level, from the runway: the player's choice, or (no choice) a spaceplane. The hangar's
	/// sequence then has no "Release from the stand" (StageModel DecouplerSequence)
	inline bool LevelLaunch (const vdef::VesselDef &def)
	{
		if (Of (def) == LEGACY) return false;
		const std::string c = LaunchChoice (def);
		return c.empty () ? KindSpaceplane (def) : c == "level";
	}
	/// [accfixA] Whether the launch is the player's to choose: a Real or Future ship with stages to drop
	inline bool LaunchChoosable (const vdef::VesselDef &def)
	{
		return Of (def) != LEGACY && (StackMembers (def) || DecouplerStages (def));
	}

	/// [r19] (task 6.4) A Real or Future ship that is a stack launch: it stands upright on its tail (design -z) and flies
	/// from the launch pad. A Legacy ship keeps its stance and start. [accfixA] UprightLaunch (the player's choice, else the
	/// rule: not a spaceplane, stages to drop, a sequence that lifts it off) - unless the thrust that lifts it off does not push along
	/// +z (LiftAxis: a root turned by hand - the hangar says so in Checks, its stance left as it is - or no such engine)
	inline bool StackLaunch (const vdef::VesselDef &def) { return UprightLaunch (def) && LiftAxis (def) > 0; } // ([accfixA] fix 2: none lifting it: not stood up either)
	/// [accfixB] fix 1: whether Checks' thrust-line tip and its fix-it apply: a stack launch that is one ship, its stages on
	/// decouplers. A stack of docked members (extra.stack.members: CalibShuttleStack) is not - its members' mass and thrust
	/// are in their own files, and its main engines' cant is aimed through the whole stack's CG (CalibShuttle's 15 deg)
	inline bool ThrustLineChecked (const vdef::VesselDef &def) { return tech::StackLaunch (def) && DecouplerStages (def) && !StackMembers (def); }
	/// [accfixA] The Fly card's start until the player picks one (HangarSession DefaultFlyStart): a stack launch the launch pad
	/// (2, on the stand), a spaceplane or a ship the player launches level the runway (1), else where it stands (0)
	inline int FlyStartDefault (const vdef::VesselDef &def)
	{
		if (tech::StackLaunch (def)) return 2;
		// ([accfixA] fix 2: a ship whose launch is the player's to choose, not launched upright, is shown "Level from the runway"
		// on the Fly card: it starts there too)
		if (KindSpaceplane (def) || LaunchChoice (def) == "level" || LaunchChoosable (def)) return 1;
		return 0;
	}

} // namespace tech
} // namespace creator

#endif // !__CREATOR_TECHLEVEL_H
