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
	struct Profiles { bool loaded = false; json data = json::object (); };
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

const char *Key (Level level) { return level == REAL ? "real" : level == FUTURE ? "future" : ""; }
const char *Name (Level level) { return level == REAL ? "Real" : level == FUTURE ? "Future" : "Legacy"; }

bool Load (const std::string &root, std::string *err)
{
	Profiles &p = P ();
	p.loaded = true;
	p.data = json::object ();
	const std::string path = root + "/Parts/Stock/tech.json";
	std::ifstream f (path, std::ios::binary);
	if (!f) { if (err) *err = "cannot read " + path; return false; }
	std::stringstream ss;
	ss << f.rdbuf ();
	try { p.data = json::parse (ss.str ()); }
	catch (const std::exception &e) { if (err) *err = path + ": " + e.what (); p.data = json::object (); return false; }
	if (!p.data.is_object ()) { if (err) *err = path + ": not an object"; p.data = json::object (); return false; }
	return true;
}

const json *Profile (Level level)
{
	if (level == LEGACY) return nullptr;
	Profiles &p = P ();
	if (!p.loaded) Load (".");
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

json Family (Level level, const kit::Catalogue &cat, const kit::Type &type, const json &entry)
{
	json fam = cat.Family (type, entry);
	const json *pr = Profile (level);
	if (fam.is_null () || !pr || !pr->contains ("families") || !(*pr)["families"].is_object ()) return fam;
	std::string f = entry.is_object () && entry.contains ("family") && entry["family"].is_string () ? entry["family"].get<std::string> () : type.family;
	const json &over = (*pr)["families"];
	if (!over.contains (f) || !over[f].is_object ()) return fam;
	for (const char *k : { "thrust", "ispVac", "ispSl", "twr" })
		if (over[f].contains (k)) fam[k] = over[f][k];
	return fam;
}

double Density (Level level, const kit::Catalogue &cat, const std::string &kitId, const std::string &propellant)
{
	(void)level;
	return cat.Density (kitId, propellant);
}

double MaxTemp (Level level, const std::string &build)
{
	const json *pr = Profile (level);
	return pr && pr->contains ("maxTemp") ? Num ((*pr)["maxTemp"], build.c_str (), 0) : 0;
}

} // namespace tech
} // namespace creator
