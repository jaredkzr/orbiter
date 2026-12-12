// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [basebuilder] The bases a session's scenario carries (WorldBases.h)

#include "WorldBases.h"
#include "Base.h"
#include "Planet.h"
#include "Log.h"
#include <cctype>
#include <fstream>
#include <sstream>

using basedoc::Entry;
using basedoc::Kind;

WorldBases *WorldBases::making = nullptr;

namespace {

	const char *KindName (Kind k) { return k == Kind::New ? "NEW" : k == Kind::Edit ? "EDIT" : "REMOVE"; }

	bool SameName (const std::string &a, const std::string &b)
	{
		if (a.size () != b.size ()) return false;
		for (size_t i = 0; i < a.size (); i++)
			if (std::tolower ((unsigned char)a[i]) != std::tolower ((unsigned char)b[i])) return false;
		return true;
	}

	// applies one entry to its planet: "" or why not
	std::string ApplyOne (const Entry &e, Planet *pl)
	{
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
		Base *b = new Base (e.name.c_str (), pl, text, e.vkLights, e.kind == Kind::Edit); // (an edited stock base is still one)
		if (!pl->AddBase (b)) { delete b; return "a base of that name exists"; }
		return "";
	}

} // namespace

void WorldBases::Clear ()
{
	entries.clear ();
	state.clear ();
	rawTail.clear ();
	parseError.clear ();
	if (making == this) making = nullptr;
}

void WorldBases::Begin (const char *scnPath)
{
	Clear ();
	std::ifstream ifs (scnPath);
	if (ifs && !basedoc::ReadFromScenario (ifs, entries, &parseError, &rawTail))
		LOGOUT_WARN ("Bases: %s (the entries before it are applied; the rest is kept as it is)", parseError.c_str ());
	state.assign (entries.size (), 0);
	making = this;
}

void WorldBases::ApplyToPlanet (Planet *planet)
{
	if (making) making->Apply (planet);
}

void WorldBases::Apply (Planet *pl)
{
	for (size_t i = 0; i < entries.size (); i++) {
		const Entry &e = entries[i];
		if (state[i] || !SameName (e.planet, pl->Name ())) continue;
		std::string why = ApplyOne (e, pl);
		if (why.empty ()) state[i] = 1;
		else {
			state[i] = -1;
			LOGOUT_WARN ("Bases: %s %s/%s not applied: %s", KindName (e.kind), e.planet.c_str (), e.name.c_str (), why.c_str ());
		}
	}
}

int WorldBases::End ()
{
	if (making == this) making = nullptr;
	int failed = 0;
	for (size_t i = 0; i < entries.size (); i++) {
		if (state[i] == 0) {
			const Entry &e = entries[i];
			LOGOUT_WARN ("Bases: %s %s/%s not applied: no planet %s", KindName (e.kind), e.planet.c_str (), e.name.c_str (), e.planet.c_str ());
			state[i] = -1;
		}
		if (state[i] < 0) failed++;
	}
	if (failed || !parseError.empty ()) {
		std::string n = std::to_string (failed) + (failed == 1 ? " entry" : " entries");
		if (!parseError.empty ()) n += " and a damaged section (kept as it is)";
		n += ", see Orbiter.log";
		oapiAddNotification (OAPINOTIF_WARNING, "Some saved bases could not be placed", n.c_str ());
	}
	return failed;
}

void WorldBases::Record (const Planet *pl, const std::string &oldName, const Base *nw, bool stock)
{
	const std::string planet (pl->Name ());
	int at = -1;
	if (!oldName.empty ())
		for (size_t i = 0; i < entries.size (); i++)
			if (SameName (entries[i].planet, planet) && SameName (entries[i].name, oldName)) at = (int)i;
	if (!nw) { // deleted
		if (at >= 0 && entries[at].kind == Kind::New) { // (made in a session: nothing left of it)
			entries.erase (entries.begin () + at);
			state.erase (state.begin () + at);
			return;
		}
		if (!stock) { if (at >= 0) entries.erase (entries.begin () + at), state.erase (state.begin () + at); return; }
		Entry e{ Kind::Remove, planet, oldName, "", "" };
		if (at >= 0) entries[at] = e;
		else entries.push_back (e), state.push_back (1);
		return;
	}
	if (stock && nw->Stock () && !nw->FromText ()) { // [basebuilder] M5 (reset to its stock file: nothing to keep)
		if (at >= 0) entries.erase (entries.begin () + at), state.erase (state.begin () + at);
		return;
	}
	Entry e{ stock ? Kind::Edit : Kind::New, planet, nw->Name (), nw->SourceText (), nw->VkLightsText () };
	if (at >= 0) entries[at] = e;
	else entries.push_back (e), state.push_back (1);
}

void WorldBases::Write (std::ostream &os) const
{
	if (entries.empty () && rawTail.empty ()) return;
	basedoc::WriteSection (os, entries, rawTail);
	os << '\n';
}
