// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [basebuilder] The bases a session's scenario carries (WorldBases.h)

#include "WorldBases.h"
#include "Base.h"
#include "Planet.h"
#include "Psys.h"
#include "Log.h"
#include <fstream>
#include <sstream>

using basedoc::Entry;
using basedoc::Kind;

namespace {

	const char *KindName (Kind k) { return k == Kind::New ? "NEW" : k == Kind::Edit ? "EDIT" : "REMOVE"; }

	// applies one entry; "" or why not
	std::string ApplyOne (const Entry &e, PlanetarySystem *psys)
	{
		Planet *pl = psys->GetPlanet (e.planet.c_str (), true);
		if (!pl) return "no planet " + e.planet;
		Base *old = pl->GetBase (e.name.c_str (), true);
		switch (e.kind) {
		case Kind::New:
			if (old) return "a base of that name exists";
			break;
		case Kind::Edit:
			if (!old) return "no such base";
			if (!pl->RemoveBase (old)) return "the base is in use";
			break;
		case Kind::Remove:
			if (!old) return "no such base";
			if (!pl->RemoveBase (old)) return "the base is in use";
			return "";
		}
		std::istringstream text (e.baseText);
		Base *b = new Base (e.name.c_str (), pl, text, e.vkLights);
		if (!pl->AddBase (b)) { delete b; return "a base of that name exists"; }
		return "";
	}

} // namespace

int WorldBases::Load (const char *scnPath, PlanetarySystem *psys)
{
	std::ifstream ifs (scnPath);
	if (!ifs) return 0;
	std::vector<Entry> read;
	std::string err;
	if (!basedoc::ReadFromScenario (ifs, read, &err))
		LOGOUT_WARN ("Bases: %s (the entries before it are applied)", err.c_str ());
	return Apply (read, psys);
}

int WorldBases::Apply (const std::vector<Entry> &in, PlanetarySystem *psys)
{
	int failed = 0;
	for (const Entry &e : in) {
		std::string why = ApplyOne (e, psys);
		if (!why.empty ()) {
			LOGOUT_WARN ("Bases: %s %s/%s not applied: %s", KindName (e.kind), e.planet.c_str (), e.name.c_str (), why.c_str ());
			failed++;
		}
		entries.push_back (e); // (kept either way: written back on save)
	}
	if (failed) {
		std::string n = std::to_string (failed) + (failed == 1 ? " entry" : " entries") + ", see Orbiter.log";
		oapiAddNotification (OAPINOTIF_WARNING, "Some saved bases could not be placed", n.c_str ());
	}
	return failed;
}

void WorldBases::Write (std::ostream &os) const
{
	if (entries.empty ()) return;
	basedoc::WriteSection (os, entries);
	os << '\n';
}
