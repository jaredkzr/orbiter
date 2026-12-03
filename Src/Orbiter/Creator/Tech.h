// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [r19] Creator mode: a ship's tech level (design 19, section 9).
//
// One per ship, in the definition's editor key creator.tech ("real" or
// "future"; kept by the reader, ignored by the runtime). A ship without it
// is LEGACY: today's rules and numbers, unchanged (every ship made before
// tech levels). Real and Future take their defaults from
// Parts/Stock/tech.json: the build classes' areal masses, the engine
// families' thrust, Isp and thrust-to-weight (over kit.json's families),
// the families offered first, heat limits and gear sizing.
//
// Pure: no session, no Orbiter dependency (Tests/Creator.Kit.cpp).
// =======================================================================

#ifndef __CREATOR_TECH_H
#define __CREATOR_TECH_H

#include "VesselDef.h"
#include <string>
#include <vector>

namespace creator {
namespace kit { class Catalogue; struct Type; }
namespace tech {

	using vdef::json;

	enum Level { LEGACY, REAL, FUTURE };

	/// A ship's level: its extra creator.tech ("real", "future"); LEGACY without it (or with another word)
	Level Of (const vdef::VesselDef &def);
	/// Set a ship's level (LEGACY: the key erased, and an empty creator bag with it)
	void Set (vdef::VesselDef &def, Level level);
	/// The key's word for a level ("" for LEGACY), and its name for people ("Legacy", "Real", "Future")
	const char *Key (Level level);
	const char *Name (Level level);

	/// [r19] (task 8.1) The ship's kind, beside its level in the same editor's bag: creator.kind "spaceplane" (New ship's
	/// Spaceplane; a rocket has none). The kit model reads it (a spaceplane rests level on its belly from its first part),
	/// the guide too (its steps: GuideModel.h). SetSpaceplane false: the key erased, and an empty bag with it
	bool Spaceplane (const vdef::VesselDef &def);
	void SetSpaceplane (vdef::VesselDef &def, bool plane = true);
	/// [r19] (task 6.4) A Real or Future ship that is a stack launch (vdef::StackLaunch: members, and a sequence that
	/// lifts it off): it stands upright on its tail and flies from the launch pad. A Legacy ship keeps its stance and start
	bool StackLaunch (const vdef::VesselDef &def);

	/// Read <root>/Parts/Stock/tech.json (the profiles; the hangar loads it beside the kit catalogue,
	/// from the same root). False: err (and LastError) says why; the profiles are then empty and the
	/// next Profile tries again from that root ("." before any Load)
	bool Load (const std::string &root, std::string *err = nullptr);
	/// Why the last Load failed ("" when it did not)
	const std::string &LastError ();
	/// A level's profile in tech.json ({areal, families, first, maxTemp, gear}); nullptr for LEGACY (today's code paths) or none loaded
	const json *Profile (Level level);
	/// The areal mass of a build class [kg/m^2] ("light", "tiles", "heavy"): LEGACY the shape generator's
	/// (shapegen::BUILDS), else the profile's (the generator's when the profile has none)
	double Areal (Level level, const std::string &build);
	/// An engine family's values: the kit's (kit.json families; Catalogue::Family), with the profile's
	/// overrides (thrust, ispVac, ispSl, twr) on a Real or Future ship. Null: no family
	json Family (Level level, const kit::Catalogue &cat, const kit::Type &type, const json &entry);
	/// [r19] (task 7.1) An engine's family name: its size entry's (a family per look: the flush parts), else its type's
	std::string FamilyName (const kit::Type &type, const json &entry);
	/// [r19] Whether a part is fictional: its entry's family's flag when the entry names one, else its type's
	bool Fictional (const kit::Catalogue &cat, const kit::Type &type, const json &entry);
	/// [r19] A family by name (a kit's kit.json "families"), with the profile's overrides as Family's. Null: none
	json FamilyOf (Level level, const kit::Catalogue &cat, const std::string &kitId, const std::string &family);
	/// A propellant's density [kg/m^3]: [r19] (task 5.3) a Real or Future profile's "densities" where it names the propellant,
	/// else the kit's (always the kit's on LEGACY)
	double Density (Level level, const kit::Catalogue &cat, const std::string &kitId, const std::string &propellant);
	/// [r19] (task 5.3) A Real or Future profile's attitude jets {thrust [N], isp [s], perJet [kg of attitude propellant a jet
	/// brings]}: each given number over the kit's (kit.json "attitude"; kit::RCS_PER_JET). Null: LEGACY, or none given
	json Attitude (Level level);
	/// A build class's heat limit [K] on a Real or Future ship (0: none given, or LEGACY: the part's own)
	double MaxTemp (Level level, const std::string &build);

	/// [r19] A tip in the checks list (Task 3.3): a part of Future tech (its type or family is fictional,
	/// the fusion engine) on a Real ship; text "<part> is Future tech on a Real ship"
	struct Tip { std::string part, text; };
	/// The ship's tips: none unless it is Real
	std::vector<Tip> FutureOnReal (const vdef::VesselDef &def, const kit::Catalogue &cat);

} // namespace tech
} // namespace creator

#endif // !__CREATOR_TECH_H
