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

/// [basebuilder] M9: a snap point of a piece (its frame): where a corridor
/// end mates, (dx, dz) its outward direction (unit)
struct Port { double x, y, z, dx, dz; };

struct Piece {
	std::string mesh;     ///< file name under Meshes/BaseKit, without .msh
	std::string name;     ///< display name
	std::string category; ///< launch, earth, offworld, floating or hidden
	std::string group;    ///< e.g. "hab" (pieces made in body versions), else ""
	std::string variant;  ///< e.g. "moon", else ""
	bool hasBox = false;
	double lo[3] = { 0, 0, 0 }, hi[3] = { 0, 0, 0 }; ///< footprint box [m]
	std::vector<Light> lights;
	std::vector<Port> ports; ///< [basebuilder] M9 (PORT x y z dx dz)
	/// [basebuilder] M9: a launch mount's raised pad (PAD r h scale): its
	/// table a deck of radius padR, padH over the ground, a pad of padScale
	bool hasPad = false;
	double padR = 0.0, padH = 0.0, padScale = 1.0;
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

/// [basebuilder] M9: the piece of a MESH object (FILE BaseKit\\<piece>); null: none
const Piece *PieceOf (const basetext::Object &o, const Catalogue &c);

/// [basebuilder] M9: every launch mount (a MESH whose piece has a PAD) gets
/// exactly one raised pad at its POS and ROT (basetext::MakeMountPad, its
/// piece's scale, h and r). A pad already there (within 0.01 m) is kept; a
/// mount without one takes a raised pad at no mount (a moved mount's: its
/// place in the list, so its number, kept), else a new one at the end; raised
/// pads left at no mount are removed. Other objects are never touched
void SyncMounts (basetext::Doc &d, const Catalogue &c);

/// A base's Vulkan lights text (Config/VK/Bases format; "" none) with its
/// kit lights made again from its objects: the "; BEGIN kitlights" ...
/// "; END kitlights" block, each MESH with FILE BaseKit\<piece> giving
/// its piece's lights placed by its POS, ROT and SCALE (LIGHTABS for a
/// floating base: an Altitude header), as Utils/BaseKit/kitlights.py
/// writes them. Other lines kept. No block and no lights: unchanged; an
/// empty text and lights: kitlights.py's header line first.
std::string SetKitLights (const std::string &vk, const basetext::Doc &d, const Catalogue &c);

/// The ground an object covers: a rectangle of the base frame (centre x,
/// z, half extents hx along its turned x, hz along its turned z, turned by
/// rotDeg as the base files turn a piece) [m]
struct Rect { double x, z, hx, hz, rotDeg; };
/// a kit mesh with a footprint: its box (turned and scaled about its POS);
/// a pad (LPADn): its square, half side 40 x SCALE; a RUNWAY: END1-END2 by
/// WIDTH (its RUNWAYLIGHTS: nothing of their own); any other placed
/// object: a square of half side its largest SCALE x or z, else MESH_REACH
std::vector<Rect> Footprints (const basetext::Doc &d, const Catalogue &c, std::vector<int> *owner = nullptr);
/// (owner: each rectangle's object index in d.objects)
/// distance [m] from a point of the base frame to the nearest rectangle (0
/// inside; very large for none)
double Distance (const std::vector<Rect> &r, double x, double z);
/// two footprints overlap (separating axes; touching edges do not)
bool Overlap (const Rect &a, const Rect &b);

/// [basebuilder] M8: convex polygons in the base frame (x, z), cut about what lies
/// on the ground (a road's mesh about the pads it crosses)
struct Pt { double x, z; };
typedef std::vector<Pt> Poly;
/// a footprint's corners (turned as Footprints turns a piece)
Poly RectPoly (const Rect &r);
/// a convex polygon less another: the convex pieces left (none: covered; a itself: apart)
std::vector<Poly> Subtract (const Poly &a, const Poly &b);
/// [basebuilder] M8: the ground patches' areas (basetext::GroundPatch): each
/// kit piece's box (MESH BaseKit\<piece> with a box; not an aerostat) grown
/// by margin about it; group: per area its cluster (overlapping areas share
/// one, numbered from 1), to share one level. None for a floating base
std::vector<Rect> PatchAreas (const basetext::Doc &d, const Catalogue &c, double margin, std::vector<int> *group = nullptr);
const double MESH_REACH = 50.0; ///< [m] (as BaseText's)

/// (lower case, for lookups)
std::string Lower (std::string s);

} // namespace basekit

#endif // !__BASEKIT_H
