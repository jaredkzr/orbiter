// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [basebuilder] The base-kit piece catalogue (docs/superpowers/specs/
// 2026-12-08-base-builder-design.md, sections 4, 7 and 9):
// Config/BaseKit/Catalogue.cfg, made by Utils/BaseKit/catalogue.py from the
// offline tools' footprints.json and kit_lights.json. Each piece: its mesh
// (Meshes/BaseKit), display name, category, footprint box and lights, and
// for pieces made in body versions (habs, ISRU plants, pad berms) their
// group and variant. Pure text, no Orbiter headers (the unit test Bases.Kit
// uses it).
//
// Piece frame as the base files: x south, y up, z east [m].
// =======================================================================

#ifndef __BASEKIT_H
#define __BASEKIT_H

#include "BaseText.h"
#include <map>
#include <string>
#include <vector>

namespace basekit {

/// A light of a piece (its frame), as kit_lights.json
struct Light { double x, y, z, r, g, b, size; };

struct Piece {
	std::string mesh;     ///< file name under Meshes/BaseKit, without .msh
	std::string name;     ///< display name
	std::string category; ///< launch, earth, offworld, floating or hidden
	std::string group;    ///< e.g. "hab" (pieces made in body versions), else ""
	std::string variant;  ///< e.g. "moon", else ""
	bool hasBox = false;
	double lo[3] = { 0, 0, 0 }, hi[3] = { 0, 0, 0 }; ///< footprint box [m]
	std::vector<Light> lights;
};

class Catalogue {
public:
	/// False: not a catalogue (err: "line N: why"); nothing kept
	bool Parse (const std::string &text, std::string *err = nullptr);
	bool Load (const std::string &path, std::string *err = nullptr);
	const std::vector<Piece> &Pieces () const { return pieces; }
	/// a piece by its mesh name (any case); null: none
	const Piece *Find (const std::string &mesh) const;
	/// The mesh of a group's version for a body: by the body's name, then
	/// its procedural surface class (Rock, Ocean, Ice, Desert, Lava, Gas;
	/// "" none), then the default; "" if there is no such group
	std::string Resolve (const std::string &group, const std::string &body, const std::string &surfaceClass) const;

private:
	std::vector<Piece> pieces;
	std::map<std::string, size_t> index;            // (lower-case mesh -> piece)
	std::map<std::string, std::string> byBody, byClass; // (lower-case name -> variant)
	std::string defVariant;
};

/// A base's Vulkan lights text (Config/VK/Bases format; "" none) with its
/// kit lights made again from its objects: the "; BEGIN kitlights" ...
/// "; END kitlights" block, each MESH with FILE BaseKit\<piece> giving
/// its piece's lights placed by its POS, ROT and SCALE (LIGHTABS for a
/// floating base: an Altitude header), as Utils/BaseKit/kitlights.py
/// writes them. Other lines kept. No block and no lights: unchanged; an
/// empty text and lights: kitlights.py's header line first.
std::string SetKitLights (const std::string &vk, const basetext::Doc &d, const Catalogue &c);

/// (lower case, for lookups)
std::string Lower (std::string s);

} // namespace basekit

#endif // !__BASEKIT_H
