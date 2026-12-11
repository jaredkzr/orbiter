// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [accfixA] Creator mode: a part's kit tag, read from the definition alone
// (header only, as TechLevel.h): its type, its symmetry tag, the type's own
// name. A mirror twin has no tag of its own - its source's is read (DataOf).
// The Stages model's kinds (StageModel PartKind) and the stack launch rule
// (TechLevel.h) both read a decoupler here, never a copy of the test.
// =======================================================================

#ifndef __CREATOR_KITTYPE_H
#define __CREATOR_KITTYPE_H

#include "VesselDef.h"
#include <string>

namespace creator {
namespace kittag {

	/// The part's kit object (its mirror source's for a twin; null: none)
	inline const vdef::json *Of (const vdef::VesselDef &def, const vdef::Part &p)
	{
		const vdef::Part &s = vdef::DataOf (def, p);
		auto k = s.extra.find ("kit");
		return k == s.extra.end () || !k->is_object () ? nullptr : &*k;
	}
	/// Its kit type ("Stock/decoupler_side"; "" none)
	inline std::string Type (const vdef::VesselDef &def, const vdef::Part &p)
	{
		const vdef::json *k = Of (def, p);
		return k ? k->value ("type", std::string ()) : std::string ();
	}
	/// Its symmetry tag ("" none)
	inline std::string Sym (const vdef::VesselDef &def, const vdef::Part &p)
	{
		const vdef::json *k = Of (def, p);
		return k ? k->value ("sym", std::string ()) : std::string ();
	}
	/// The type's own name, without its kit ("decoupler_side"; "" none)
	inline std::string Name (const vdef::VesselDef &def, const vdef::Part &p)
	{
		const std::string t = Type (def, p);
		const size_t sl = t.rfind ('/');
		return sl == std::string::npos ? t : t.substr (sl + 1);
	}
	/// A decoupler type's name (a stack or a side decoupler)
	inline bool IsDecouplerName (const std::string &name) { return name == "decoupler" || name == "decoupler_side"; }

} // namespace kittag
} // namespace creator

#endif // !__CREATOR_KITTYPE_H
