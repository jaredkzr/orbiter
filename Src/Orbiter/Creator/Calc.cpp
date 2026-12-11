// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [r19] Creator mode: calculated numbers on Real and Future ships (Calc.h; design 19, sections 8, 9).

#include "Calc.h"
#include "Kit.h"
#include "BoundedCache.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace creator {
namespace calc {

namespace {
	double ProfileSolid (tech::Level level, const char *key, double legacy)
	{
		if (level == tech::LEGACY) return legacy;
		const vdef::json *pr = tech::Profile (level);
		if (!pr || !pr->contains ("solid") || !(*pr)["solid"].is_object ()) return legacy;
		const vdef::json &s = (*pr)["solid"];
		return s.contains (key) && s[key].is_number () ? s[key].get<double> () : legacy;
	}
}

double SolidLoad (tech::Level level) { return ProfileSolid (level, "loadFraction", SOLID_FILL); }
double SolidCaseFraction (tech::Level level) { return ProfileSolid (level, "caseFraction", 0.0); }

namespace {
	using vdef::json;
	using vdef::Vec3;
	constexpr double G0 = 9.80665;
	constexpr double FILL = 0.95;                               // a part type's tank fill when it gives none
	constexpr double SHAPE_FILL = 0.85;                         // a shape's inside tank: its own default, at every level (KitShapes)

	double Num (const json &j, const char *k, double def = 0)
	{
		return j.is_object () && j.contains (k) && j[k].is_number () ? j[k].get<double> () : def;
	}
	std::string Str (const json &j, const char *k)
	{
		return j.is_object () && j.contains (k) && j[k].is_string () ? j[k].get<std::string> () : std::string ();
	}
	double Rn (double x, double q) { return std::round (x * q) / q; }
	std::vector<std::string> List (const json &j)
	{
		std::vector<std::string> l;
		if (j.is_string ()) l.push_back (j.get<std::string> ());
		else if (j.is_array ()) for (const json &x : j) if (x.is_string ()) l.push_back (x.get<std::string> ());
		return l;
	}
	/// a field tagged edited in a bag ("edited": a part's kit key, an element's own)
	bool Pinned (const json &bag, const std::string &field)
	{
		for (const std::string &f : List (bag.is_object () ? bag.value ("edited", json ()) : json ())) if (f == field) return true;
		return false;
	}
	json KitKey (const vdef::Part &p) { return p.extra.contains ("kit") && p.extra["kit"].is_object () ? p.extra["kit"] : json (); }

	/// a kit part: the part, its kit key (a mirror image's: its original's), type and size entry
	struct KP { vdef::Part *p = nullptr; json k; const kit::Type *t = nullptr; json e; };
	bool KitPart (const vdef::VesselDef &def, const kit::Catalogue &cat, vdef::Part &p, KP &kp)
	{
		kp.p = &p;
		kp.k = KitKey (vdef::DataOf (def, p));
		if (kp.k.is_null () || kp.k.contains ("shape")) return false;
		kp.t = cat.Find (Str (kp.k, "type"));
		if (!kp.t || kp.t->sizes.empty ()) return false;
		std::string size = Str (kp.k, "size");
		if (size.empty ()) size = kp.t->sizes.front ().id;
		kp.e = cat.Entry (*kp.t, size, Str (kp.k, "look"));
		return !kp.e.is_null ();
	}
	/// the kit's thrust of each of an engine's thrusters, in the order the part makes them (-1: an attitude jet)
	std::vector<double> KitThrusts (const json &e)
	{
		std::vector<double> out;
		if (!e.contains ("thrusters") || !e["thrusters"].is_array ()) return out;
		int nMain = 0;
		for (const json &te : e["thrusters"]) if (Str (te, "group") != "rcs") nMain++;
		for (const json &te : e["thrusters"]) {
			if (Str (te, "group") == "rcs") { out.push_back (-1); continue; }
			double t = Num (te, "thrust");
			out.push_back (t > 0 ? t : (nMain ? Num (e, "thrust") / nMain : 0));
		}
		return out;
	}
	/// the thrusters a part made (its id in their "from"), in order
	std::vector<vdef::Thruster *> MadeBy (vdef::VesselDef &def, const std::string &part)
	{
		std::vector<vdef::Thruster *> out;
		for (vdef::Thruster &t : def.thrusters) if (t.extra.value ("from", json ()) == part) out.push_back (&t);
		return out;
	}
	/// a type's thruster group (makes.thruster.group; "" when not given)
	std::string GroupOf (const kit::Type &t)
	{
		const json mk = t.data.value ("makes", json::object ());
		return mk.contains ("thruster") && mk["thruster"].is_object () ? mk["thruster"].value ("group", std::string ()) : std::string ();
	}
	/// a family's reference size: of all the kit's sizes of that family's main engines, the kit thrust nearest the
	/// profile's ([r19] task 7.1: hover and retro engines scale by it but are not candidates)
	double RefThrust (const kit::Catalogue &cat, const std::string &family, double profile)
	{
		double best = 0, bd = 1e300;
		for (const kit::Type &t : cat.Types ()) {
			const json mk = t.data.value ("makes", json::object ());
			if (mk.contains ("thruster") && mk["thruster"].is_object ()) {
				std::string g = mk["thruster"].value ("group", std::string ());
				if (!g.empty () && g != "main") continue;
			}
			// [r19] (task 7.1) every look's entry: a type may give its family per look
			std::vector<std::string> looks;
			for (const auto &l : t.looks) looks.push_back (l.first);
			if (looks.empty ()) looks.push_back (std::string ());
			for (const kit::Size &s : t.sizes)
				for (const std::string &l : looks) {
					json e = cat.Entry (t, s.id, l);
					if (tech::FamilyName (t, e) != family) continue;
					double th = Num (e, "thrust");
					if (th > 0 && std::fabs (th - profile) < bd) bd = std::fabs (th - profile), best = th;
				}
		}
		return best;
	}
	/// a shape's mass as its generator makes it (the Legacy rule), kept per parameters
	double ShapeMass (const json &k)
	{
		static BoundedCache<double> cache (256);   // (the last 256 shapes)
		std::string key = Str (k, "shape") + ":" + k.value ("params", json::object ()).dump ();
		if (const double *m = cache.Find (key)) return *m;
		return cache.Put (key, Num (kit::ShapeEntryOf (k), "mass"));
	}
	/// [r19] (task 5.3) a shape's centre of gravity as its generator makes it (its shell's), kept per parameters
	Vec3 ShapeCg (const json &k)
	{
		static BoundedCache<Vec3> cache (256);
		std::string key = Str (k, "shape") + ":" + k.value ("params", json::object ()).dump ();
		if (const Vec3 *c = cache.Find (key)) return *c;
		const json e = kit::ShapeEntryOf (k);
		Vec3 c{};
		if (e.contains ("cg") && e["cg"].is_array () && e["cg"].size () == 3) c = Vec3{ e["cg"][0].get<double> (), e["cg"][1].get<double> (), e["cg"][2].get<double> () };
		return cache.Put (key, c);
	}
	std::string ShapeBuild (const json &k)
	{
		std::string b = Str (k.value ("params", json::object ()), "build");
		return b.empty () ? std::string ("light") : b;
	}
	/// a gear set: one the kit's landing gear made (from parts whose type makes touchdown points)
	bool IsGear (const vdef::VesselDef &def, const kit::Catalogue &cat, const vdef::TouchdownSet &s)
	{
		for (const std::string &f : List (s.extra.value ("from", json ()))) {
			const vdef::Part *p = def.FindPart (f);
			if (!p) continue;
			const kit::Type *t = cat.Find (Str (KitKey (vdef::DataOf (def, *p)), "type"));
			if (t && t->data.value ("makes", json::object ()).contains ("touchdown")) return true;
		}
		return false;
	}

	/// The rules, in order (each from the ship as the rules before it left it): engines' thrust, tanks'
	/// capacity, solids' thrust, engines' mass, shapes' mass, gear. Pinned fields kept; out: every value
	int Run (vdef::VesselDef &def, const kit::Catalogue &cat, std::vector<Value> *out)
	{
		const tech::Level lvl = tech::Of (def);
		if (lvl == tech::LEGACY) return 0;
		const json *prof = tech::Profile (lvl);
		int changed = 0;
		auto put = [&](const std::string &path, const char *field, double v, bool pinned, double &slot) {
			if (out) out->push_back (Value{ path, field, v, pinned });
			if (pinned || slot == v) return;
			slot = v;
			changed++;
		};
		std::vector<KP> kps;
		for (vdef::Part &p : def.parts) { KP kp; if (KitPart (def, cat, p, kp)) kps.push_back (kp); }

		// engines: the profile family's thrust, scaled by the kit's ratio to the family's reference size
		for (KP &kp : kps) {
			const std::string f = tech::FamilyName (*kp.t, kp.e);   // [r19] (task 7.1) a family per look
			if (f.empty () || f == "solid" || !prof) continue;
			const json fams = prof->value ("families", json::object ());
			double Tp = fams.contains (f) ? Num (fams[f], "thrust") : 0;
			double ref = 0;
			// [r19] (task 7.1 fix 1) a hover or retro engine: the profile's thrust for its group, scaled by the kit's
			// ratio to the type's own size m (else its first size); the family's rule when the profile has none
			const std::string grp = GroupOf (*kp.t);
			const json grps = prof->value ("groups", json::object ());
			if (!grp.empty () && grp != "main" && grps.contains (grp) && Num (grps[grp], "thrust") > 0) {
				Tp = Num (grps[grp], "thrust");
				const kit::Size *zm = kp.t->FindSize ("m");
				if (!zm) zm = &kp.t->sizes.front ();
				ref = Num (cat.Entry (*kp.t, zm->id, Str (kp.k, "look")), "thrust");
			}
			else ref = Tp > 0 ? RefThrust (cat, f, Tp) : 0;
			if (ref <= 0) continue;
			std::vector<double> kt = KitThrusts (kp.e);
			std::vector<vdef::Thruster *> th = MadeBy (def, kp.p->id);
			for (size_t i = 0; i < th.size () && i < kt.size (); i++)
				if (kt[i] > 0) put ("thrusters/" + th[i]->id, "thrust", Rn (kt[i] * Tp / ref, 1), Pinned (th[i]->extra, "thrust"), th[i]->thrust);
		}
		// tanks: inside volume x fill x density (a solid's: volume x 0.9 x 1750)
		for (vdef::Tank &tk : def.tanks) {
			std::vector<std::string> from = List (tk.extra.value ("from", json ()));
			if (from.empty ()) continue;
			double cap = 0;
			bool any = false;
			for (const std::string &f : from) {
				vdef::Part *p = nullptr;
				for (vdef::Part &q : def.parts) if (q.id == f) p = &q;
				if (!p) continue;
				json k = KitKey (vdef::DataOf (def, *p));
				if (k.contains ("shape") && k.value ("params", json::object ()).contains ("solid")) { // [r19] (task 6.1) a solid region
					// (a shape with a tank as well - refused by the editor, but a file may say so: its stores cannot be
					// told apart here, so not calculated: the kit model's numbers stand)
					if (k.contains ("inside")) continue;
					const json &sr = k["params"]["solid"];
					cap += SolidPropellant (lvl, kit::ShapeVolumeBetween (Str (k, "shape"), k["params"], Num (sr, "from"), Num (sr, "to")));
					any = true;
					continue;
				}
				if (k.contains ("shape")) { // a shape's inside tank
					if (!k.contains ("inside") || !k["inside"].contains ("tank")) continue;
					const json &it = k["inside"]["tank"];
					std::string kind = Str (it, "propellant");
					if (kind.empty ()) kind = "kerosene";
					double vol = kit::ShapeVolumeBetween (Str (k, "shape"), k.value ("params", json::object ()), Num (it, "from"), Num (it, "to"));
					cap += kind == "solid" ? SolidPropellant (vol) : vol * Num (it, "fill", SHAPE_FILL) * tech::Density (lvl, cat, "Stock", kind);
					any = true;
					continue;
				}
				KP kp;
				if (!KitPart (def, cat, *p, kp)) continue;
				const json mk = kp.t->data.value ("makes", json::object ());
				double vol = kp.e.contains ("volumes") ? Num (kp.e["volumes"], "tank") : 0;
				if (!mk.contains ("tank") || vol <= 0) continue;
				std::string kind = kit::TankKind (def, cat, tk);
				if (kind.empty () || kind == "attitude") continue;
				cap += kind == "solid" ? SolidPropellant (vol) : vol * Num (mk["tank"], "fill", FILL) * tech::Density (lvl, cat, kp.t->kit, kind);
				any = true;
			}
			if (any) put ("tanks/" + tk.id, "capacity", std::round (cap), Pinned (tk.extra, "capacity"), tk.capacity);   // (to the kg, as the kit model rounds a store)
		}
		// solids: propellant x Isp (vacuum) / burn time
		for (KP &kp : kps) {
			if (tech::FamilyName (*kp.t, kp.e) != "solid") continue;
			double burn = Num (kp.e, "burn");
			if (burn <= 0) for (const kit::Size &s : kp.t->sizes) if (s.id == Str (kp.k, "size")) burn = s.burn;
			double isp = Num (tech::Family (lvl, cat, *kp.t, kp.e), "ispVac");
			double prop = 0;
			for (const vdef::Tank &tk : def.tanks)
				for (const std::string &f : List (tk.extra.value ("from", json ()))) if (f == kp.p->id) prop += tk.capacity;
			if (burn <= 0 || isp <= 0 || prop <= 0) continue;
			std::vector<double> kt = KitThrusts (kp.e);
			std::vector<vdef::Thruster *> th = MadeBy (def, kp.p->id);
			int nMain = 0;
			for (size_t i = 0; i < th.size () && i < kt.size (); i++) if (kt[i] > 0) nMain++;
			for (size_t i = 0; i < th.size () && i < kt.size (); i++)
				if (kt[i] > 0) put ("thrusters/" + th[i]->id, "thrust", Rn (SolidThrust (prop, isp * G0, burn) / nMain, 1), Pinned (th[i]->extra, "thrust"), th[i]->thrust);
		}
		// [r19] (task 6.1) a shape's solid region: the same rule (its thruster made by the kit model; burn from its parameters)
		for (vdef::Part &p : def.parts) {
			if (!p.mirrorOf.empty ()) continue;
			json k = KitKey (p);
			const json pr = k.value ("params", json::object ());
			if (!k.contains ("shape") || !pr.contains ("solid") || k.contains ("inside")) continue;   // (with a tank too: see above)
			double burn = Num (pr["solid"], "burn");
			double isp = Num (tech::FamilyOf (lvl, cat, "Stock", "solid"), "ispVac");
			double prop = 0;
			for (const vdef::Tank &tk : def.tanks)
				for (const std::string &f : List (tk.extra.value ("from", json ()))) if (f == p.id) prop += tk.capacity;
			if (burn <= 0 || isp <= 0 || prop <= 0) continue;
			for (vdef::Thruster *t : MadeBy (def, p.id)) put ("thrusters/" + t->id, "thrust", Rn (SolidThrust (prop, isp * G0, burn), 1), Pinned (t->extra, "thrust"), t->thrust);
		}
		// engines' mass: thrust / (twr x g0)
		for (KP &kp : kps) {
			if (tech::FamilyName (*kp.t, kp.e).empty () || !kp.p->mirrorOf.empty ()) continue;
			double twr = Num (tech::Family (lvl, cat, *kp.t, kp.e), "twr");
			if (twr <= 0) continue;
			std::vector<double> kt = KitThrusts (kp.e);
			std::vector<vdef::Thruster *> th = MadeBy (def, kp.p->id);
			double T = 0;
			for (size_t i = 0; i < th.size () && i < kt.size (); i++) if (kt[i] > 0) T += th[i]->thrust;
			if (T <= 0) continue;
			put ("parts/" + kp.p->id, "mass", Rn (T / (twr * G0), 10), Pinned (kp.k, "mass"), kp.p->mass);
		}
		// shapes' structure mass: area x the level's areal mass + frames (the generator's rule); [r19] (task 5.3) the crew
		// cabin's fittings (crew, avionics, life support: its volume x the profile's cabin.fittingsPerM3) added, at the
		// cabin's centre, as a pod's mass holds its own
		const std::string crew = CrewCabin (def, cat);
		const double perM3 = prof && prof->contains ("cabin") ? Num ((*prof)["cabin"], "fittingsPerM3") : 0;
		for (vdef::Part &p : def.parts) {
			if (!p.mirrorOf.empty ()) continue;
			json k = KitKey (p);
			if (!k.contains ("shape")) continue;
			double m1 = ShapeMass (k);
			std::string b = ShapeBuild (k);
			if (m1 <= 0) continue;
			double m = Rn (m1 * tech::Areal (lvl, b) / tech::Areal (tech::LEGACY, b), 10);
			// [r19] (task 6.3 fix 1) a solid motor's case and nozzle: the profile's caseFraction x its propellant, when more than
			// the shell (the Shuttle booster's steel case: 87.6 t inert for 501.7 t)
			if (k.value ("params", json::object ()).contains ("solid") && !k.contains ("inside")) {
				double prop = 0;
				for (const vdef::Tank &tk : def.tanks)
					for (const std::string &f : List (tk.extra.value ("from", json ()))) if (f == p.id) prop += tk.capacity;
				m = std::max (m, Rn (SolidCaseFraction (lvl) * prop, 10));
			}
			Vec3 cc;
			double vol = 0;
			if (p.id == crew && perM3 > 0 && kit::CabinCentroid (k, cc, vol)) {
				json &kk = p.extra["kit"];
				const bool fp = Pinned (k, "fittings") && k.contains ("fittings") && k["fittings"].is_number ();
				const double F = fp ? k["fittings"].get<double> () : Rn (vol * perM3, 10);
				if (out) out->push_back (Value{ "parts/" + p.id, "fittings", F, fp });
				if (!kk.contains ("fittings") || !kk["fittings"].is_number () || kk["fittings"].get<double> () != F) kk["fittings"] = F, changed++;
				if (!Pinned (k, "mass") && m + F > 0) {
					const Vec3 cs = ShapeCg (k);
					Vec3 cg;
					for (int i = 0; i < 3; i++) cg[i] = std::round ((cs[i] * m + cc[i] * F) / (m + F) * 1e4) / 1e4;
					if (!p.cg || *p.cg != cg) p.cg = cg, changed++;
				}
				m = Rn (m + F, 10);
			}
			else if (k.contains ("fittings")) {
				// (no longer the crew's place - a pod came aboard - or no cabin now: its fittings go, its own cg again)
				json &kk = p.extra["kit"];
				kk.erase ("fittings");
				std::vector<std::string> ed = List (kk.value ("edited", json ()));
				ed.erase (std::remove (ed.begin (), ed.end (), std::string ("fittings")), ed.end ());
				if (ed.empty ()) kk.erase ("edited");
				else kk["edited"] = ed;
				if (!Pinned (k, "cg")) p.cg = ShapeCg (k);
				changed++;
			}
			put ("parts/" + p.id, "mass", m, Pinned (k, "mass"), p.mass);
		}
		// landing gear: spring and damping from the ship's full mass, shared by the set's points
		if (prof && prof->contains ("gear")) {
			const double spk = Num ((*prof)["gear"], "springPerKg"), dpk = Num ((*prof)["gear"], "dampPerKg");
			double M = vdef::ComputeMassProps (def).mass;
			for (const vdef::Tank &t : def.tanks) M += t.capacity * t.initial;
			for (vdef::TouchdownSet &s : def.gear.sets) {
				if (s.points.empty () || !IsGear (def, cat, s)) continue;
				const double n = (double)s.points.size ();
				const double S = Rn (M * spk / n, 1), D = Rn (M * dpk / n, 1);
				const bool pinned = Pinned (s.extra, "points");
				if (out) { out->push_back (Value{ "gear/sets/" + s.id, "stiffness", S, pinned }); out->push_back (Value{ "gear/sets/" + s.id, "damping", D, pinned }); }
				if (pinned) continue;
				bool ch = false;
				for (vdef::TouchdownPoint &q : s.points) {
					if (q.stiffness != S) q.stiffness = S, ch = true;
					if (q.damping != D) q.damping = D, ch = true;
				}
				if (ch) changed++;
			}
		}
		return changed;
	}
}

std::vector<Value> Values (const vdef::VesselDef &def, const kit::Catalogue &cat)
{
	std::vector<Value> out;
	if (tech::Of (def) == tech::LEGACY) return out;
	vdef::VesselDef copy = def;
	Run (copy, cat, &out);
	return out;
}

int Apply (vdef::VesselDef &def, const kit::Catalogue &cat)
{
	return Run (def, cat, nullptr);
}

bool IsCalculated (const vdef::VesselDef &def, const kit::Catalogue &cat, const std::string &path, const std::string &field)
{
	for (const Value &v : Values (def, cat)) if (v.path == path && v.field == field) return true;
	return false;
}

bool SetLevel (vdef::VesselDef &def, const kit::Catalogue &cat, tech::Level level)
{
	if (tech::Of (def) == level) return false;
	if (level == tech::LEGACY) {
		// [r19] (task 5.3) a cabin's fittings go: the shape's own centre of gravity again
		for (vdef::Part &p : def.parts) {
			if (!p.extra.contains ("kit") || !p.extra["kit"].is_object () || !p.extra["kit"].contains ("fittings")) continue;
			json &k = p.extra["kit"];
			k.erase ("fittings");
			std::vector<std::string> ed = List (k.value ("edited", json ()));
			ed.erase (std::remove (ed.begin (), ed.end (), std::string ("fittings")), ed.end ());
			if (ed.empty ()) k.erase ("edited");
			else k["edited"] = ed;
			if (!Pinned (k, "cg")) p.cg = ShapeCg (k);
		}
		// the calculated part values back to the kit's (the elements' are made again from the kit by Rewire); pinned ones stay
		for (const Value &v : Values (def, cat)) {
			if (v.pinned || v.path.rfind ("parts/", 0) != 0 || v.field != "mass") continue;
			for (vdef::Part &p : def.parts) {
				if ("parts/" + p.id != v.path) continue;
				json k = KitKey (p);
				KP kp;
				if (k.contains ("shape")) p.mass = ShapeMass (k);
				else if (KitPart (def, cat, p, kp)) p.mass = Num (kp.e, "mass", p.mass);
			}
		}
	}
	tech::Set (def, level);
	kit::Rewire (def, cat);
	return true;
}

std::string SetLevelQuestion (tech::Level level)
{
	if (level == tech::LEGACY) return "Go back to Legacy tech: the kit's numbers for every calculated one? Pinned numbers stay.";
	return std::string ("Recalculate every calculated number for ") + tech::Name (level) + " tech? Pinned numbers stay.";
}

std::string CrewCabin (const vdef::VesselDef &def, const kit::Catalogue &cat)
{
	if (tech::Of (def) == tech::LEGACY) return std::string ();
	// a kit part that makes the crew's place (a pod, the lander cabin) has its own fittings in its mass: it wins
	for (const vdef::Part &p : def.parts) {
		const json k = KitKey (vdef::DataOf (def, p));
		const kit::Type *t = k.is_object () && k.contains ("type") ? cat.Find (Str (k, "type")) : nullptr;
		if (t && t->data.value ("makes", json::object ()).contains ("crew")) return std::string ();
	}
	for (const vdef::Part &p : def.parts) {
		if (!p.mirrorOf.empty ()) continue;
		Vec3 c;
		double v;
		if (kit::CabinCentroid (KitKey (p), c, v)) return p.id;
	}
	return std::string ();
}

bool PinFittings (vdef::VesselDef &def, const kit::Catalogue &cat, const std::string &part, double kg)
{
	if (part.empty () || CrewCabin (def, cat) != part || !(kg >= 0)) return false;
	for (vdef::Part &p : def.parts) {
		if (p.id != part) continue;
		json &k = p.extra["kit"];
		k["fittings"] = Rn (kg, 10);
		std::vector<std::string> ed = List (k.value ("edited", json ()));
		if (std::find (ed.begin (), ed.end (), std::string ("fittings")) == ed.end ()) ed.push_back ("fittings");
		k["edited"] = ed;
	}
	kit::Rewire (def, cat);
	return true;
}

} // namespace calc
} // namespace creator
