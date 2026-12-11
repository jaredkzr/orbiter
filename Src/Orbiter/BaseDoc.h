// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [basebuilder] A scenario's BEGIN_BASES section: the bases a save carries
// (docs/superpowers/specs/2026-12-08-base-builder-design.md, section 1).
// Pure text, no Orbiter dependencies (the unit test Bases.Doc uses it).
//
//   BEGIN_BASES
//   NEW                      (or EDIT: replaces a stock base; REMOVE: deletes one)
//     PLANET Moon            (rest of the line: names may have spaces)
//     NAME Test Outpost
//   BEGIN_BASEFILE           (NEW and EDIT: the BASE-V2.0 text, kept as is)
//   ...
//   END_BASEFILE
//   BEGIN_VKLIGHTS           (optional: Config/VK/Bases-style lines)
//   ...
//   END_VKLIGHTS
//   END
//   END_BASES
// =======================================================================

#ifndef __BASEDOC_H
#define __BASEDOC_H

#include <iosfwd>
#include <string>
#include <vector>

namespace basedoc {

	enum class Kind { New, Edit, Remove };

	struct Entry {
		Kind kind;
		std::string planet, name;
		std::string baseText; // BASE-V2.0 text ("\n" line ends; empty for Remove)
		std::string vkLights; // the Vulkan client's lights for it ("" = none of its own)
	};

	/// Reads entries from is (just after its "BEGIN_BASES" line) through
	/// "END_BASES". False on a structural error (err: which line); the
	/// entries read before it are in out, and rawTail gets the text from the
	/// entry that could not be read through END_BASES (not included), to be
	/// written back as it was
	bool ParseSection (std::istream &is, std::vector<Entry> &out, std::string *err = nullptr, std::string *rawTail = nullptr);

	/// Writes BEGIN_BASES..END_BASES, a failed parse's rawTail after the
	/// entries (nothing when both are empty)
	void WriteSection (std::ostream &os, const std::vector<Entry> &entries, const std::string &rawTail = std::string ());

	/// Finds a scenario's "BEGIN_BASES" line and parses the section after it;
	/// true with out empty if there is none
	bool ReadFromScenario (std::istream &is, std::vector<Entry> &out, std::string *err = nullptr, std::string *rawTail = nullptr);

} // namespace basedoc

#endif // !__BASEDOC_H
