// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// =======================================================================
// [basebuilder] M5: the builder mode's pure parts (docs/superpowers/specs/
// 2026-12-08-base-builder-design.md, section 4): the placement rules a
// ghost's colour shows, the undo stack (whole object lists as text), and
// picking the ground under the mouse. No ImGui, no Orbiter state: the
// overlay (BuilderView) gives them the ground and the ships.
//
// Base frame as the base files: x south, y up, z east [m].
// =======================================================================

#ifndef __BUILDER_H
#define __BUILDER_H

#include "BaseKit.h"
#include "Vecmat.h"
#include <functional>
#include <string>
#include <vector>

namespace builder {

const double SHIP_MARGIN = 10.0; ///< nothing placed this near a landed ship's footprint [m]
const double SLOPE_WARN = 15.0;  ///< steeper ground under a piece: a warning [deg]
const int UNDO_MAX = 100;        ///< object lists kept for undo

/// two footprints overlap (separating axes; touching edges do not)
bool Overlap (const basekit::Rect &a, const basekit::Rect &b);

enum Verdict { OK = 0, WARN = 1, BAD = 2 };
struct Check { Verdict v = OK; std::string why; };

/// the ground about a base (its frame)
struct Ground {
	virtual bool Water (double x, double z) const = 0;     ///< open sea at a point
	virtual double SlopeDeg (const basekit::Rect &r) const = 0; ///< the ground's slope under a footprint [deg]
	virtual ~Ground () {}
};

/// a landed ship: its footprint (its size as a square, turned with it) and name
struct Ship { basekit::Rect rect; std::string name; };

/// the rules for the object at index of d where d places it: another piece's
/// footprint overlapped (BAD "overlaps <its mesh or keyword>"), a ship within
/// SHIP_MARGIN (BAD "a ship is there: <name>"), open sea under its centre (BAD
/// "open sea"), ground steeper than SLOPE_WARN (WARN "steep ground (N deg)");
/// on a floating base, a piece off the decks (BAD "off the deck"), no water
/// or slope rules. A road may overlap pads, runways and other roads (M8)
/// With before (the list before a move or turn of that object), overlaps
/// it already had there are not counted: stock bases stack their old objects.
Check Rules (const basetext::Doc &d, int index, const basekit::Catalogue &c, const Ground &g, const std::vector<Ship> &ships,
	const basetext::Doc *before = nullptr);
/// [basebuilder] M9: Rules for every object from index first on (pieces added
/// together: a walkway); the first refusal, else the worst warning
Check RulesFrom (const basetext::Doc &d, int first, const basekit::Catalogue &c, const Ground &g, const std::vector<Ship> &ships);

// [basebuilder] M7: floating bases. Their pieces stand on the aerostats'
// decks (basetext::Decks), not on the ground: no water or slope rules;
// aerostats overlap only other aerostats, other pieces only other pieces
const double DECK_OVERHANG = 10.0; ///< how far a piece may reach over a deck's rim [m]
/// a footprint on one of decks: its centre within the circle, its corners
/// within the radius + DECK_OVERHANG
bool OnDeck (const basekit::Rect &r, const std::vector<basetext::Deck> &decks);
/// the decks d's aerostats make (as basetext::SyncDecks writes them)
std::vector<basetext::Deck> AerostatDecks (const basetext::Doc &d);
/// a whole-list change to a floating base (a delete, an undo or redo): BAD
/// "a floating base keeps one aerostat" with none left, BAD "pieces would be
/// off a deck" when another piece is off every deck; OK for a ground base
Check DeckCheck (const basetext::Doc &after, const basekit::Catalogue &c);

/// a floating base's default altitude: where pressure (alt [m] -> [Pa])
/// falls to 1 bar (101325 Pa), at most maxAlt; negative where the air is
/// thinner than that even at the mean radius (none of that level)
double OneBarAltitude (const std::function<double (double alt)> &pressure, double maxAlt);

/// a whole-list change (a delete, an undo or redo) next to a ship: every
/// object added, changed or removed between before and after, its footprint
/// within SHIP_MARGIN of a ship (BAD "a ship is there: <name>")
Check ShipCheck (const basetext::Doc &before, const basetext::Doc &after, const basekit::Catalogue &c, const std::vector<Ship> &ships);

/// how far from a base's origin ships are looked for: its farthest footprint's
/// reach and 1 km more [m]
double ShipRange (const std::vector<basekit::Rect> &r);

/// the middle of a base's footprints (their centres' mean; 0 0 for none)
void Middle (const std::vector<basekit::Rect> &r, double &x, double &z);

/// a runway's lights (the RUNWAYLIGHTS object at its place and heading; -1 none, or
/// the object at index is not a runway): they move and go with it
int RunwayLights (const basetext::Doc &d, int index);

/// whole object lists (as text) for undo and redo: each accepted edit's list
/// pushed (the first: the list before any edit)
class Stack {
public:
	void Push (const std::string &objectsText);
	bool CanUndo () const { return states.size () >= 2; }
	bool CanRedo () const { return !redo.empty (); }
	/// the list to set (current: the list now; one that was never pushed is kept first)
	std::string Undo (const std::string &current);
	std::string Redo (const std::string &current);
	void Clear () { states.clear (), redo.clear (); }
	int Undos () const { return states.empty () ? 0 : (int)states.size () - 1; }
	int Redos () const { return (int)redo.size (); }
private:
	std::vector<std::string> states, redo;
};

/// the ground hit by a ray from eye along dir (unit): height (p) is p's height
/// over the ground (< 0 below it); marched in steps growing with distance,
/// then bisected to 0.05 m; false: no hit within maxDist
bool PickGround (const Vector &eye, const Vector &dir, const std::function<double (const Vector &p)> &height, double maxDist, Vector &hit);

// [basebuilder] M9: what a commit does to a list before it is checked (and
// what it then holds): a launch mount's pad put on it, orphan walkways dropped
void Normalise (basetext::Doc &d, const basekit::Catalogue &c);

// [basebuilder] M9: corridor snapping. A piece's ports (basekit::Port) mate
// with another object's free port at the same height (0.1 m): the piece turned
// so the two face each other (within 45 degrees of its turn) and moved so they
// meet, the candidate moving it least, if that is within SNAP_DIST
const double SNAP_DIST = 3.0;
/// x, z, rotDeg: the object at index's place to try; changed (true) when it snaps.
/// maxTurn [deg]: how far it may turn (a dragged piece 45; one being placed 180:
/// any door; of equal moves, the least turn)
bool Snap (const basetext::Doc &d, int index, const basekit::Catalogue &c, double &x, double &z, double &rotDeg, double maxTurn = 45.0);

} // namespace builder

#endif // !__BUILDER_H
