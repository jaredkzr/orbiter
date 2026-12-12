// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [basebuilder] A base's BASE-V2.0 text as objects to add, move and remove
// (docs/superpowers/specs/2026-12-08-base-builder-design.md, section 3).
// Everything else in the text - its header, nav beacons, comments, an
// object's own lines - is kept as it was: Write (Parse (t)) == t. Pure
// text, no Orbiter headers (the unit test Bases.Text uses it).
//
// Base frame as the base files: x south, y up, z east; ROT in degrees.
// =======================================================================

#ifndef __BASETEXT_H
#define __BASETEXT_H

#include <string>
#include <vector>

namespace basetext {

/// An object of the list: its keyword line ("LPAD2", "MESH" ...) and the
/// lines up to its END (not included), as written; pre: the loose lines
/// before it (comments, blank lines)
struct Object {
	std::string keyword;
	std::vector<std::string> lines;
	std::vector<std::string> pre;
	std::string keywordLine; // (the keyword's own line as written; "" = the keyword)
	std::string endLine;     // (its END line as written; "" = "END")
};

struct Doc {
	std::vector<std::string> head; // up to and with BEGIN_OBJECTLIST
	std::vector<Object> objects;
	std::vector<std::string> tail; // after the last object's END (with END_OBJECTLIST)
	bool hasList = false;          // (no BEGIN_OBJECTLIST: one is written when objects are added)
	bool finalNewline = true;
};

/// False: not a base's text, or an object without END (err: why)
bool Parse (const std::string &text, Doc &out, std::string *err = nullptr);
std::string Write (const Doc &d);
/// [basebuilder] objects alone as text (each its comment lines, keyword line,
/// lines and END; newline-terminated), and back; false: an object with no END
std::string ObjectsText (const std::vector<Object> &objs);
bool ParseObjects (const std::string &text, std::vector<Object> &out, std::string *err = nullptr);

/// A header line's value ("Name = Brighton Beach": "Brighton Beach"; "" none)
std::string Header (const Doc &d, const std::string &key);
/// (added before the object list if missing)
void SetHeader (Doc &d, const std::string &key, const std::string &value);

/// An object's place in the base: position x, z [m] and heading [deg] (a
/// runway's or its lights': the midpoint of END1-END2 and the heading of
/// END1 to END2). False: it has none
bool Place (const Object &o, double &x, double &z, double &rotDeg);
/// Moves an object there (a runway as a rigid whole); y and other lines kept
void SetPlace (Object &o, double x, double z, double rotDeg);

enum class PadSize { Small, Medium, Large };

Object MakeMesh (const std::string &file, double x, double z, double rotDeg);
Object MakePad (PadSize s, double x, double z, double rotDeg);
/// [basebuilder] M9: a launch mount's pad: LPAD2 with "RAISED h r" (drawn by
/// nothing - its mount is - its top a deck of radius r, h over the ground)
Object MakeMountPad (double x, double z, double rotDeg, double scale, double h, double r);
/// [basebuilder] M9: a raised pad (an LPAD with a RAISED line): its h, r
bool RaisedPad (const Object &o, double *h = nullptr, double *r = nullptr);
Object MakeRunway (double x, double z, double headingDeg, double length, double width);
Object MakeRunwayLights (double x, double z, double headingDeg, double length, double width);
/// [basebuilder] M8: a road (ROAD: END1, END2, WIDTH, as a runway): laid on
/// the levelled ground, graded along its length; placed as a runway is
Object MakeRoad (double x, double z, double headingDeg, double length, double width);

/// A new base's text: no objects; its pieces' ground patches GroundPatch = PATCH_MARGIN
std::string NewBase (const std::string &name, double lngDeg, double latDeg);

/// [basebuilder] M8: a ground base's pieces each get a levelled, drawn patch
/// of ground (their footprint and this margin about it, [m]) when its text
/// has the header "GroundPatch = <margin>" (new ground bases do)
const double PATCH_MARGIN = 5.0;
/// the GroundPatch header's margin [m]; 0: none (or a floating base)
double GroundPatch (const Doc &d);

/// The farthest any object reaches from the base's origin [m] (its place
/// and its size: SCALE, a pad's reach, a runway's half length)
double Footprint (const Doc &d);

// [basebuilder] M7: floating bases (an "Altitude" header; its decks, the
// ground for vessels over them, one per aerostat: Config/Venus/Base/Aphrodite.cfg)
const double DECK_RADIUS = 75.0; ///< an aerostat's deck [m]
struct Deck { double x, z, r, h; }; ///< a deck circle, base frame [m]
/// A new floating base's text: its altitude [m] over the mean radius, one
/// aerostat at its origin and that aerostat's deck
std::string NewFloatingBase (const std::string &name, double lngDeg, double latDeg, double altitude);
/// An "Altitude" header (altitude: its value [m])
bool Floating (const Doc &d, double *altitude = nullptr);
/// A MESH of the aerostat (BaseKit\space_aerostat; not its terminal)
bool IsAerostat (const Object &o);
/// The head's BEGIN_DECKS circles ("x z radius height" lines)
std::vector<Deck> Decks (const Doc &d);
/// A floating base: its BEGIN_DECKS block rewritten, one DECK_RADIUS circle
/// per aerostat ("x z 75 0"; added before the object list when missing),
/// then one STRIP per walkway (M9). A ground base: unchanged
void SyncDecks (Doc &d);

// [basebuilder] M9: aerostat walkways. A walkway joins two decks along the
// line of their centres: an end on each rim (BaseKit\space_walkway_end, its
// +z away from its own deck), N spans between (space_walkway_span, 24 m,
// SCALE 1 1 k to fit), every object with the line "WALKWAY <tag>". Its strip
// of deck (BEGIN_DECKS "STRIP x0 z0 x1 z1 width height") runs from 1 m inside
// one rim to 1 m inside the other: ships and the camera stand on it
const double WALKWAY_WIDTH = 6.0;  ///< its strip [m]
const double WALKWAY_MIN = 26.0;   ///< edge to edge [m]
const double WALKWAY_MAX = 200.0;
const double WALKWAY_SPAN = 24.0;  ///< a span's length unstretched [m]
struct Strip { double x0, z0, x1, z1, w, h; }; ///< a strip of deck, base frame [m]
/// The head's BEGIN_DECKS strips
std::vector<Strip> Strips (const Doc &d);
/// A walkway between decks a and b (its tag the first "w<n>" d has not used);
/// false: the decks' edges closer than WALKWAY_MIN ("too short (N m)") or
/// farther than WALKWAY_MAX ("too long (N m)") apart, or already joined
/// ("those decks are already joined")
bool MakeWalkway (const Doc &d, const Deck &a, const Deck &b, std::vector<Object> &out, std::string *err = nullptr);
/// An object's walkway tag ("" none)
std::string WalkwayTag (const Object &o);
/// Walkways whose two ends are not both on an aerostat's rim (DECK_RADIUS
/// +- 1 m from its centre: an aerostat moved or removed) removed whole
void DropOrphanWalkways (Doc &d);

} // namespace basetext

#endif // !__BASETEXT_H
