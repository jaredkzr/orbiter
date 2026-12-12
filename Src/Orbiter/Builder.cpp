// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// [basebuilder] M5: the builder mode's pure parts (Builder.h).

#include "Builder.h"
#include <set>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>

namespace builder {

namespace {
const double PI = 3.14159265358979323846;

// a footprint's corners in the base frame (x, z)
void Corners (const basekit::Rect &r, double cx[4], double cz[4])
{
	double a = r.rotDeg * PI / 180.0, c = std::cos (a), s = std::sin (a);
	const double sx[4] = { -1, 1, 1, -1 }, sz[4] = { -1, -1, 1, 1 };
	for (int i = 0; i < 4; i++) {
		double lx = sx[i] * r.hx, lz = sz[i] * r.hz;
		cx[i] = r.x + c * lx - s * lz; // (as basekit::Footprints turns a piece)
		cz[i] = r.z + s * lx + c * lz;
	}
}


// [basebuilder] M8: a road joins pads, runways and other roads (it may
// overlap them, either way); not pieces
bool Joins (const basetext::Object &a, const basetext::Object &b)
{
	{ // [basebuilder] M9: a walkway's pieces butt and overlap each other
		std::string ta = basetext::WalkwayTag (a);
		if (!ta.empty () && ta == basetext::WalkwayTag (b)) return true;
	}
	auto kind = [](const basetext::Object &o) {
		std::string k;
		for (char ch : o.keyword) k += (char)std::toupper ((unsigned char)ch);
		return k == "ROAD" ? 1 : (k == "RUNWAY" || k.compare (0, 4, "LPAD") == 0) ? 2 : 0;
	};
	int ka = kind (a), kb = kind (b);
	return (ka == 1 && kb > 0) || (kb == 1 && ka > 0);
}

std::string Label (const basetext::Object &o)
{
	for (const std::string &l : o.lines) {
		size_t p = l.find_first_not_of (" \t");
		if (p == std::string::npos || l.compare (p, 4, "FILE") != 0) continue;
		std::string f = l.substr (p + 4);
		f.erase (0, f.find_first_not_of (" \t"));
		f.erase (f.find_last_not_of (" \t\r") + 1);
		size_t sl = f.find_last_of ("\\/");
		return sl == std::string::npos ? f : f.substr (sl + 1);
	}
	return o.keyword;
}
} // namespace

bool Overlap (const basekit::Rect &a, const basekit::Rect &b)
{
	return basekit::Overlap (a, b);
}

Check Rules (const basetext::Doc &d, int index, const basekit::Catalogue &c, const Ground &g, const std::vector<Ship> &ships,
	const basetext::Doc *before)
{
	Check k;
	std::vector<int> owner;
	std::vector<basekit::Rect> r = basekit::Footprints (d, c, &owner);
	std::vector<basekit::Rect> mine;
	for (size_t i = 0; i < r.size (); i++) if (owner[i] == index) mine.push_back (r[i]);
	if (mine.empty ()) return k; // (nothing on the ground of its own: a runway's lights)
	const bool floating = basetext::Floating (d);
	const bool aero = floating && basetext::IsAerostat (d.objects[index]);
	const bool walk = floating && !basetext::WalkwayTag (d.objects[index]).empty (); // [basebuilder] M9 (between the decks, over their rims)
	if (aero && before && index < (int)before->objects.size ()) { // (M9: a walkway's aerostats stay where it lands on them)
		double x0, z0, r0, x1, z1, r1;
		if (basetext::Place (before->objects[index], x0, z0, r0) && basetext::Place (d.objects[index], x1, z1, r1)
			&& (x0 != x1 || z0 != z1 || r0 != r1))
			for (const basetext::Object &o : before->objects) {
				double x, z, rot;
				if (basetext::WalkwayTag (o).empty () || !basetext::Place (o, x, z, rot)) continue;
				if (o.lines.end () == std::find_if (o.lines.begin (), o.lines.end (), [](const std::string &l) { return l.find ("space_walkway_end") != std::string::npos; })) continue;
				if (std::fabs (std::hypot (x - x0, z - z0) - basetext::DECK_RADIUS) <= 1.0) { k.v = BAD, k.why = "a walkway is attached"; return k; }
			}
	}
	std::vector<bool> aeroOf (d.objects.size (), false); // (on a floating base: which objects are aerostats)
	if (floating) {
		if (const basekit::Piece *pc = basekit::PieceOf (d.objects[index], c); pc && pc->hasPad) { k.v = BAD, k.why = "a launch mount needs the ground"; return k; } // [basebuilder] M9 (its table: a ground base's)
		for (size_t i = 0; i < d.objects.size (); i++) aeroOf[i] = basetext::IsAerostat (d.objects[i]);
		if (!aero && !walk) {
			std::vector<basetext::Deck> decks = AerostatDecks (d);
			for (const basekit::Rect &m : mine)
				if (!OnDeck (m, decks)) { k.v = BAD, k.why = "off the deck"; return k; }
		}
	}
	std::set<int> had; // (the objects it overlapped before a move or turn)
	if (before && index < (int)before->objects.size ()) {
		std::vector<int> ob;
		std::vector<basekit::Rect> rb = basekit::Footprints (*before, c, &ob);
		for (size_t a = 0; a < rb.size (); a++) {
			if (ob[a] != index) continue;
			for (size_t b = 0; b < rb.size (); b++)
				if (ob[b] != index && builder::Overlap (rb[a], rb[b])) had.insert (ob[b]);
		}
	}
	for (const basekit::Rect &m : mine) {
		for (size_t i = 0; i < r.size (); i++)
			if (owner[i] != index && !had.count (owner[i]) && (!floating || aeroOf[owner[i]] == aero)
				&& !Joins (d.objects[index], d.objects[owner[i]]) && builder::Overlap (m, r[i])) {
				k.v = BAD, k.why = "overlaps " + Label (d.objects[owner[i]]);
				return k;
			}
		for (const Ship &s : ships) {
			basekit::Rect grown = s.rect;
			grown.hx += SHIP_MARGIN, grown.hz += SHIP_MARGIN;
			if (builder::Overlap (m, grown)) { k.v = BAD, k.why = "a ship is there: " + s.name; return k; }
		}
		if (!floating && g.Water (m.x, m.z)) { k.v = BAD, k.why = "open sea"; return k; }
	}
	if (floating) return k; // (the ground far below)
	double slope = 0.0;
	for (const basekit::Rect &m : mine) slope = std::max (slope, g.SlopeDeg (m));
	if (slope > SLOPE_WARN) {
		char buf[64];
		snprintf (buf, sizeof (buf), "steep ground (%.0f deg)", slope);
		k.v = WARN, k.why = buf;
	}
	return k;
}

Check RulesFrom (const basetext::Doc &d, int first, const basekit::Catalogue &c, const Ground &g, const std::vector<Ship> &ships)
{
	Check worst;
	for (int i = std::max (0, first); i < (int)d.objects.size (); i++) {
		Check k = Rules (d, i, c, g, ships);
		if (k.v == BAD) return k;
		if (k.v > worst.v) worst = k;
	}
	return worst;
}

bool OnDeck (const basekit::Rect &r, const std::vector<basetext::Deck> &decks)
{
	double cx[4], cz[4];
	Corners (r, cx, cz);
	for (const basetext::Deck &k : decks) {
		if (std::hypot (r.x - k.x, r.z - k.z) > k.r) continue;
		bool in = true;
		for (int i = 0; i < 4 && in; i++) in = std::hypot (cx[i] - k.x, cz[i] - k.z) <= k.r + DECK_OVERHANG;
		if (in) return true;
	}
	return false;
}

std::vector<basetext::Deck> AerostatDecks (const basetext::Doc &d)
{
	std::vector<basetext::Deck> v;
	for (const basetext::Object &o : d.objects) {
		double x, z, rot;
		if (basetext::IsAerostat (o) && basetext::Place (o, x, z, rot)) v.push_back ({ x, z, basetext::DECK_RADIUS, 0.0 });
	}
	return v;
}

Check DeckCheck (const basetext::Doc &after, const basekit::Catalogue &c)
{
	Check k;
	if (!basetext::Floating (after)) return k;
	std::vector<basetext::Deck> decks = AerostatDecks (after);
	if (decks.empty ()) { k.v = BAD, k.why = "a floating base keeps one aerostat"; return k; }
	for (const basetext::Object &o : after.objects) // [basebuilder] M9
		if (const basekit::Piece *pc = basekit::PieceOf (o, c); pc && pc->hasPad) { k.v = BAD, k.why = "a launch mount needs the ground"; return k; }
	std::vector<int> owner;
	std::vector<basekit::Rect> r = basekit::Footprints (after, c, &owner);
	for (size_t i = 0; i < r.size (); i++)
		if (!basetext::IsAerostat (after.objects[owner[i]]) && basetext::WalkwayTag (after.objects[owner[i]]).empty () // (a walkway: between the decks, M9)
			&& !OnDeck (r[i], decks)) { k.v = BAD, k.why = "pieces would be off a deck"; return k; }
	return k;
}

double OneBarAltitude (const std::function<double (double alt)> &pressure, double maxAlt)
{
	const double P1 = 101325.0;
	if (!(pressure (0.0) >= P1)) return -1.0;
	if (pressure (maxAlt) >= P1) return maxAlt;
	double lo = 0.0, hi = maxAlt;
	for (int i = 0; i < 60; i++) {
		double m = 0.5 * (lo + hi);
		(pressure (m) >= P1 ? lo : hi) = m;
	}
	return 0.5 * (lo + hi);
}

Check ShipCheck (const basetext::Doc &before, const basetext::Doc &after, const basekit::Catalogue &c, const std::vector<Ship> &ships)
{
	Check k;
	if (ships.empty ()) return k;
	auto text = [](const basetext::Object &o) { return basetext::ObjectsText ({ o }); };
	std::multiset<std::string> tb, ta;
	for (const basetext::Object &o : before.objects) tb.insert (text (o));
	for (const basetext::Object &o : after.objects) ta.insert (text (o));
	auto test = [&](const basetext::Doc &d, const std::multiset<std::string> &other) {
		basetext::Doc one;
		for (const basetext::Object &o : d.objects) {
			auto it = other.find (text (o));
			if (it != other.end ()) continue; // (the same in both)
			one.objects.assign (1, o);
			for (const basekit::Rect &m : basekit::Footprints (one, c))
				for (const Ship &s : ships) {
					basekit::Rect grown = s.rect;
					grown.hx += SHIP_MARGIN, grown.hz += SHIP_MARGIN;
					if (builder::Overlap (m, grown)) { k.v = BAD, k.why = "a ship is there: " + s.name; return true; }
				}
		}
		return false;
	};
	if (!test (before, ta)) test (after, tb); // (removed or changed, then added or changed)
	return k;
}

double ShipRange (const std::vector<basekit::Rect> &r)
{
	double reach = 0.0;
	for (const basekit::Rect &q : r) reach = std::max (reach, std::hypot (q.x, q.z) + std::hypot (q.hx, q.hz));
	return reach + 1000.0;
}

void Middle (const std::vector<basekit::Rect> &r, double &x, double &z)
{
	x = z = 0.0;
	for (const basekit::Rect &q : r) x += q.x, z += q.z;
	if (!r.empty ()) x /= r.size (), z /= r.size ();
}

int RunwayLights (const basetext::Doc &d, int rwy)
{
	auto upper = [](std::string k) { for (char &c : k) c = (char)std::toupper ((unsigned char)c); return k; };
	if (rwy < 0 || rwy >= (int)d.objects.size () || upper (d.objects[rwy].keyword) != "RUNWAY") return -1;
	double x, z, r;
	if (!basetext::Place (d.objects[rwy], x, z, r)) return -1;
	for (int i = 0; i < (int)d.objects.size (); i++) {
		if (upper (d.objects[i].keyword) != "RUNWAYLIGHTS") continue;
		double lx, lz, lr;
		if (basetext::Place (d.objects[i], lx, lz, lr) && std::hypot (lx - x, lz - z) < 0.01 && std::fabs (lr - r) < 0.01) return i;
	}
	return -1;
}

void Stack::Push (const std::string &objectsText)
{
	if (!states.empty () && states.back () == objectsText) return;
	states.push_back (objectsText);
	if ((int)states.size () > UNDO_MAX) states.erase (states.begin ());
	redo.clear ();
}

std::string Stack::Undo (const std::string &current)
{
	if (states.empty () || states.back () != current) Push (current); // (changed outside the builder: kept)
	if (states.size () < 2) return current;
	redo.push_back (states.back ());
	states.pop_back ();
	return states.back ();
}

std::string Stack::Redo (const std::string &current)
{
	if (redo.empty ()) return current;
	states.push_back (redo.back ());
	redo.pop_back ();
	return states.back ();
}

bool PickGround (const Vector &eye, const Vector &dir, const std::function<double (const Vector &p)> &height, double maxDist, Vector &hit)
{
	double t0 = 0.0, h0 = height (eye);
	if (h0 <= 0.0) { hit = eye; return true; }
	double t = 0.0;
	while (t < maxDist) {
		double step = std::max (0.25, std::min (0.5 * h0, 0.01 * t + 0.5)); // (never past the ground at the height above it, nor too far ahead)
		double t1 = std::min (t + step, maxDist);
		double h1 = height (eye + dir * t1);
		if (h1 <= 0.0) {
			double a = t, b = t1;
			while (b - a > 0.05) {
				double m = 0.5 * (a + b);
				if (height (eye + dir * m) <= 0.0) b = m; else a = m;
			}
			hit = eye + dir * b;
			return true;
		}
		t = t1, h0 = h1;
		if (t1 >= maxDist) break;
	}
	(void)t0;
	return false;
}

void Normalise (basetext::Doc &d, const basekit::Catalogue &c)
{
	basekit::SyncMounts (d, c);
	basetext::DropOrphanWalkways (d);
}

namespace {
struct WPort { double x, y, z, dx, dz; int owner; };
// every port of every object but skip, in the base frame
std::vector<WPort> WorldPorts (const basetext::Doc &d, const basekit::Catalogue &c, int skip)
{
	std::vector<WPort> v;
	for (size_t i = 0; i < d.objects.size (); i++) {
		if ((int)i == skip) continue;
		const basekit::Piece *p = basekit::PieceOf (d.objects[i], c);
		double x, z, rot;
		if (!p || p->ports.empty () || !basetext::Place (d.objects[i], x, z, rot)) continue;
		const double a = rot * 3.14159265358979323846 / 180.0, ca = std::cos (a), sa = std::sin (a);
		for (const basekit::Port &q : p->ports)
			v.push_back ({ x + ca * q.x - sa * q.z, q.y, z + sa * q.x + ca * q.z, ca * q.dx - sa * q.dz, sa * q.dx + ca * q.dz, (int)i });
	}
	return v;
}
} // namespace

bool Snap (const basetext::Doc &d, int index, const basekit::Catalogue &c, double &x, double &z, double &rotDeg, double maxTurn)
{
	if (index < 0 || index >= (int)d.objects.size ()) return false;
	const basekit::Piece *me = basekit::PieceOf (d.objects[index], c);
	if (!me || me->ports.empty ()) return false;
	const double PI = 3.14159265358979323846;
	std::vector<WPort> others = WorldPorts (d, c, index);
	// (a port another object's port already sits on is taken)
	std::vector<bool> taken (others.size (), false);
	for (size_t a = 0; a < others.size (); a++)
		for (size_t b = 0; b < others.size (); b++)
			if (others[a].owner != others[b].owner && std::hypot (others[a].x - others[b].x, others[a].z - others[b].z) < 0.01
				&& std::fabs (others[a].y - others[b].y) <= 0.1) taken[a] = true;
	double best = SNAP_DIST, bestTurn = 1e9, bx = 0, bz = 0, br = 0;
	bool found = false;
	for (const basekit::Port &p : me->ports)
		for (size_t k = 0; k < others.size (); k++) {
			const WPort &q = others[k];
			if (taken[k] || std::fabs (p.y - q.y) > 0.1) continue;
			// (the turn that points p along -q's direction)
			double phi = (std::atan2 (-q.dz, -q.dx) - std::atan2 (p.dz, p.dx)) * 180.0 / PI;
			double diff = std::remainder (phi - rotDeg, 360.0);
			if (std::fabs (diff) > maxTurn) continue;
			const double r = rotDeg + diff, a = r * PI / 180.0, ca = std::cos (a), sa = std::sin (a);
			const double nx = q.x - (ca * p.x - sa * p.z), nz = q.z - (sa * p.x + ca * p.z);
			const double move = std::hypot (nx - x, nz - z);
			if (move < best - 1e-6 || (move <= best + 1e-6 && std::fabs (diff) < bestTurn))
				best = move, bestTurn = std::fabs (diff), bx = nx, bz = nz, br = r, found = true;
		}
	if (!found) return false;
	x = bx, z = bz, rotDeg = br;
	return true;
}

} // namespace builder
