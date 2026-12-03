// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [r19] Creator mode: a ship's tech level (Tech.h; design 19, section 9).

#include "Tech.h"
#include "Kit.h"
#include "ShapeGen.h"
#include <fstream>
#include <sstream>

namespace creator {
namespace tech {

namespace {
	struct Profiles { bool loaded = false; json data = json::object (); std::string root = ".", error; };
	Profiles &P () { static Profiles p; return p; }
	double Num (const json &j, const char *k, double def = 0)
	{
		return j.is_object () && j.contains (k) && j[k].is_number () ? j[k].get<double> () : def;
	}
}

Level Of (const vdef::VesselDef &def)
{
	if (!def.extra.contains ("creator") || !def.extra["creator"].is_object ()) return LEGACY;
	const json &c = def.extra["creator"];
	if (!c.contains ("tech") || !c["tech"].is_string ()) return LEGACY;
	const std::string t = c["tech"].get<std::string> ();
	return t == "real" ? REAL : t == "future" ? FUTURE : LEGACY;
}

void Set (vdef::VesselDef &def, Level level)
{
	if (level == LEGACY) {
		if (!def.extra.contains ("creator") || !def.extra["creator"].is_object ()) return;
		def.extra["creator"].erase ("tech");
		if (def.extra["creator"].empty ()) def.extra.erase ("creator");
		return;
	}
	if (!def.extra.contains ("creator") || !def.extra["creator"].is_object ()) def.extra["creator"] = json::object ();
	def.extra["creator"]["tech"] = Key (level);
}

bool Spaceplane (const vdef::VesselDef &def) // [r19] (task 8.1)
{
	auto it = def.extra.find ("creator");
	return it != def.extra.end () && it->is_object () && it->value ("kind", std::string ()) == "spaceplane";
}

bool StackLaunch (const vdef::VesselDef &def) { return Of (def) != LEGACY && vdef::StackLaunch (def); } // [r19] (task 6.4)

void SetSpaceplane (vdef::VesselDef &def, bool plane)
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

const char *Key (Level level) { return level == REAL ? "real" : level == FUTURE ? "future" : ""; }
const char *Name (Level level) { return level == REAL ? "Real" : level == FUTURE ? "Future" : "Legacy"; }

bool Load (const std::string &root, std::string *err)
{
	// (only a good read counts as loaded: after a failure the profiles are empty and the next
	// Profile tries again, so a Real or Future ship is never quietly given the kit's values for good)
	Profiles &p = P ();
	p.loaded = false;
	p.data = json::object ();
	p.root = root;
	const std::string path = root + "/Parts/Stock/tech.json";
	auto fail = [&](const std::string &m) { p.error = m; if (err) *err = m; return false; };
	std::ifstream f (path, std::ios::binary);
	if (!f) return fail ("cannot read " + path);
	std::stringstream ss;
	ss << f.rdbuf ();
	json d;
	try { d = json::parse (ss.str ()); }
	catch (const std::exception &e) { return fail (path + ": " + e.what ()); }
	if (!d.is_object ()) return fail (path + ": not an object");
	p.data = d;
	p.loaded = true;
	p.error.clear ();
	return true;
}

const std::string &LastError () { return P ().error; }

const json *Profile (Level level)
{
	if (level == LEGACY) return nullptr;
	Profiles &p = P ();
	if (!p.loaded) Load (p.root);   // (the root last asked for, "." at first; LastError says why when it fails)
	const char *k = Key (level);
	return p.data.contains (k) && p.data[k].is_object () ? &p.data[k] : nullptr;
}

double Areal (Level level, const std::string &build)
{
	double legacy = shapegen::BUILDS[0].areal;
	for (const shapegen::Build &b : shapegen::BUILDS) if (build == b.name) legacy = b.areal;
	const json *pr = Profile (level);
	if (!pr || !pr->contains ("areal")) return legacy;
	return Num ((*pr)["areal"], build.c_str (), legacy);
}

namespace {
	json Overlay (Level level, json fam, const std::string &f)
	{
		const json *pr = Profile (level);
		if (fam.is_null () || !pr || !pr->contains ("families") || !(*pr)["families"].is_object ()) return fam;
		const json &over = (*pr)["families"];
		if (!over.contains (f) || !over[f].is_object ()) return fam;
		for (const char *k : { "thrust", "ispVac", "ispSl", "twr", "gimbal" }) // [r19] (task 6.3 fix 1: gimbal, a thruster's range)
			if (over[f].contains (k)) fam[k] = over[f][k];
		return fam;
	}
}

json FamilyOf (Level level, const kit::Catalogue &cat, const std::string &kitId, const std::string &family)
{
	const kit::KitInfo *k = cat.FindKit (kitId);
	if (!k || !k->data.contains ("families") || !k->data["families"].contains (family)) return json ();
	return Overlay (level, k->data["families"][family], family);
}

std::string FamilyName (const kit::Type &type, const json &entry)
{
	if (entry.is_object () && entry.contains ("family") && entry["family"].is_string () && !entry["family"].get<std::string> ().empty ())
		return entry["family"].get<std::string> ();
	return type.family;
}

bool Fictional (const kit::Catalogue &cat, const kit::Type &type, const json &entry)
{
	if (!(entry.is_object () && entry.contains ("family") && entry["family"].is_string ())) return type.fictional;
	return type.data.value ("fictional", false) || cat.Family (type, entry).value ("fictional", false);
}

json Family (Level level, const kit::Catalogue &cat, const kit::Type &type, const json &entry)
{
	json fam = cat.Family (type, entry);
	const json *pr = Profile (level);
	if (fam.is_null () || !pr || !pr->contains ("families") || !(*pr)["families"].is_object ()) return fam;
	std::string f = FamilyName (type, entry);
	const json &over = (*pr)["families"];
	if (!over.contains (f) || !over[f].is_object ()) return fam;
	for (const char *k : { "thrust", "ispVac", "ispSl", "twr", "gimbal" }) // [r19] (task 6.3 fix 1: gimbal, a thruster's range)
		if (over[f].contains (k)) fam[k] = over[f][k];
	return fam;
}

double Density (Level level, const kit::Catalogue &cat, const std::string &kitId, const std::string &propellant)
{
	// [r19] (task 5.3) a Real or Future profile's "densities" (design 19, 9); the kit's where it names none, and always on Legacy
	const json *pr = level == LEGACY ? nullptr : Profile (level);
	if (pr && pr->contains ("densities") && (*pr)["densities"].is_object ()) {
		const double d = Num ((*pr)["densities"], propellant.c_str (), 0);
		if (d > 0) return d;
	}
	return cat.Density (kitId, propellant);
}

json Attitude (Level level)
{
	const json *pr = level == LEGACY ? nullptr : Profile (level);
	return pr && pr->contains ("attitude") && (*pr)["attitude"].is_object () ? (*pr)["attitude"] : json ();
}

double MaxTemp (Level level, const std::string &build)
{
	const json *pr = Profile (level);
	return pr && pr->contains ("maxTemp") ? Num ((*pr)["maxTemp"], build.c_str (), 0) : 0;
}

std::vector<Tip> FutureOnReal (const vdef::VesselDef &def, const kit::Catalogue &cat)
{
	std::vector<Tip> out;
	if (Of (def) != REAL) return out;
	for (const vdef::Part &p : def.parts) {
		const vdef::Part &d = vdef::DataOf (def, p);
		if (!d.extra.contains ("kit") || !d.extra["kit"].is_object ()) continue;
		const json &k = d.extra["kit"];
		const kit::Type *t = k.contains ("type") && k["type"].is_string () ? cat.Find (k["type"].get<std::string> ()) : nullptr;
		if (!t) continue;
		// (task 7.1: a family per look decides for that look)
		std::string size = k.value ("size", std::string ());
		if (size.empty () && !t->sizes.empty ()) size = t->sizes.front ().id;
		if (Fictional (cat, *t, cat.Entry (*t, size, k.value ("look", std::string ())))) out.push_back (Tip{ p.id, p.id + " is Future tech on a Real ship" });
	}
	return out;
}

} // namespace tech
} // namespace creator
