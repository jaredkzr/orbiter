// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shapeops19] Shape mode's edits of a freeform loft (ShapeOps.h): pure on the loft's parameters.

#include "ShapeOps.h"
#include "ShapeGen.h"
#include <algorithm>
#include <cmath>

namespace creator {
namespace shapeedit {

namespace {
	constexpr double PI = 3.14159265358979323846;
	double R4 (double x) { double r = std::round (x * 1e4) / 1e4; return r == 0 ? 0.0 : r; }
	double R6 (double x) { double r = std::round (x * 1e6) / 1e6; return r == 0 ? 0.0 : r; }
	double Num (const json &j, const char *k, double d = 0) { return j.is_object () && j.contains (k) && j[k].is_number () ? j[k].get<double> () : d; }
	bool Mirror (const json &p) { return !(p.contains ("mirror") && p["mirror"].is_boolean () && !p["mirror"].get<bool> ()); }
	int Sections (const json &p) { return p.contains ("sections") && p["sections"].is_array () ? (int)p["sections"].size () : 0; }
	int Points (const json &p) { return IsPoints (p) && p["sections"][0]["points"].is_array () ? (int)p["sections"][0]["points"].size () : 0; }
	double Sharp (const json &a)
	{
		if (!a.is_object () || !a.contains ("sharp")) return 0;
		if (a["sharp"].is_boolean ()) return a["sharp"].get<bool> () ? 1 : 0;
		return a["sharp"].is_number () ? a["sharp"].get<double> () : 0;
	}
	// a point set where it may be (mirror: on the right, the centre points on the centre line)
	void Put (json &pt, double x, double y, bool mirror, int idx, int np)
	{
		if (mirror) { x = std::max (0.0, x); if (idx == 0 || idx == np - 1) x = 0; }
		pt["x"] = R6 (x), pt["y"] = R6 (y);
	}
	// the edit kept only if the generator still makes the loft (an outline crossing itself is refused), unless it
	// could not before either (then the edit may be what mends it)
	bool Keep (json &p, json q)
	{
		Touched (p, q);
		json c;
		if (!shapegen::Canonical ("loft", q, c) && shapegen::Canonical ("loft", p, c)) return false;
		p = q;
		return true;
	}
	// the falloff of soft select at distance d along the spine
	double Falloff (double d, double radius) { return radius > 0 && d < radius ? 0.5 * (1 + std::cos (PI * d / radius)) : 0.0; }
}

bool IsPoints (const json &p) { return Sections (p) > 0 && p["sections"][0].is_object () && p["sections"][0].contains ("points"); }

void Touched (const json &before, json &after)
{
	const int n = Sections (after);
	// a section on the skin that the edit changed shapes the skin from now on; [4.3] unless what changed is only that
	// it follows the skin (its neighbours moved: an op's own Touched made it the skin there again, Apply's sees a change)
	json ca;
	bool caTried = false;
	auto onSkinThere = [&](const json &s) {
		if (!caTried) { caTried = true; if (!shapegen::Canonical ("loft", after, ca)) ca = json (); }
		json ns;
		if (!ca.is_object () || !ca.contains ("sections") || !shapegen::LoftSectionAt (ca, Num (s, "at"), ns) || !ns.contains ("points") || ns["points"].size () != s["points"].size ()) return false;
		if (std::fabs (Num (ns, "raise") - Num (s, "raise")) > 1e-4) return false;
		for (size_t i = 0; i < ns["points"].size (); i++)
			if (std::fabs (Num (ns["points"][i], "x") - Num (s["points"][i], "x")) > 1e-4 || std::fabs (Num (ns["points"][i], "y") - Num (s["points"][i], "y")) > 1e-4) return false;
		return true;
	};
	if (Sections (before) == n)
		for (int k = 0; k < n; k++) {
			json &s = after["sections"][k];
			if (!s.is_object () || !s.contains ("onSkin")) continue;
			const json &b = before["sections"][k];
			if (b.value ("at", json ()) != s.value ("at", json ()) || b.value ("raise", json ()) != s.value ("raise", json ()) || b.value ("points", json ()) != s.value ("points", json ()))
				if (b.value ("at", json ()) != s.value ("at", json ()) || !onSkinThere (s)) s.erase ("onSkin");
		}
	// [fix1] those still on it: the skin there again (the other sections may have moved; the generator makes the skin
	// without them, so their points follow it - else a first edit would make a knot of points the skin has left)
	bool any = false;
	for (int k = 0; k < n; k++) any |= after["sections"][k].is_object () && after["sections"][k].contains ("onSkin");
	if (!any) return;
	json c;
	if (!shapegen::Canonical ("loft", after, c)) return;
	for (int k = 0; k < n; k++) {
		json &s = after["sections"][k];
		if (!s.is_object () || !s.contains ("onSkin")) continue;
		json ns;
		if (shapegen::LoftSectionAt (c, Num (s, "at"), ns) && ns.contains ("points") && ns["points"].size () == s["points"].size ()) {
			s["raise"] = ns["raise"];
			s["points"] = ns["points"];
		} else s.erase ("onSkin");
	}
}

bool FittedSection (const json &p, int sec)
{
	int n = Sections (p);
	return (sec == 0 && p.contains ("aft") && p["aft"].value ("end", std::string ()) == "ring") || (sec == n - 1 && n > 0 && p.contains ("fwd") && p["fwd"].value ("end", std::string ()) == "ring");
}

bool ToPoints (json &p, int perHalf)
{
	if (Sections (p) < 2 || IsPoints (p)) return false;
	json q = p;
	for (json &s : q["sections"]) {
		json o;
		if (!shapegen::SectionToPoints (s, perHalf, o)) return false;
		s = o;
	}
	p = q;
	return true;
}

bool MovePoint (json &p, int sec, int idx, double x, double y, double softRadius)
{
	int n = Sections (p), np = Points (p);
	if (!np || sec < 0 || sec >= n || idx < 0 || idx >= np) return false;
	const bool m = Mirror (p);
	json q = p;
	json &pt = q["sections"][sec]["points"][idx];
	double x0 = Num (pt, "x"), y0 = Num (pt, "y");
	Put (pt, x, y, m, idx, np);
	double dx = Num (pt, "x") - x0, dy = Num (pt, "y") - y0;
	double z0 = Num (q["sections"][sec], "at");
	for (int k = 0; k < n && softRadius > 0; k++) {
		if (k == sec || FittedSection (q, k)) continue;
		double w = Falloff (std::fabs (Num (q["sections"][k], "at") - z0), softRadius);
		if (w <= 0) continue;
		json &o = q["sections"][k]["points"][idx];
		Put (o, Num (o, "x") + w * dx, Num (o, "y") + w * dy, m, idx, np);
	}
	return Keep (p, q);
}

namespace {
	// one section stretched: Side, the half above (or below) its centre by f; Top, the half-widths (or one side) by f
	void Stretch (json &s, int view, bool positive, double f)
	{
		for (json &pt : s["points"]) {
			if (view == SIL_SIDE) { double y = Num (pt, "y"); if (positive ? y > 0 : y < 0) pt["y"] = R6 (y * f); }
			else { double x = Num (pt, "x"); if (positive ? x > 0 : x < 0) pt["x"] = R6 (x * f); }
		}
	}
	// the extreme of a section's points that way (Side: y, Top: x), 0 if none
	double Extreme (const json &s, int view, bool positive)
	{
		double e = 0;
		for (const json &pt : s["points"]) {
			double v = Num (pt, view == SIL_SIDE ? "y" : "x");
			e = positive ? std::max (e, v) : std::min (e, v);
		}
		return e;
	}
}

bool MoveSilhouette (json &p, int view, int sec, double value, double softRadius)
{
	int n = Sections (p);
	if (!Points (p) || sec < 0 || sec >= n || (view != SIL_SIDE && view != SIL_TOP) || FittedSection (p, sec)) return false;
	json q = p;
	json &s = q["sections"][sec];
	double v = view == SIL_SIDE ? value - Num (s, "raise") : value;
	bool positive = view == SIL_TOP && Mirror (p) ? true : v > 0;
	if (view == SIL_TOP && Mirror (p)) v = std::fabs (v);
	v = positive ? std::max (v, 0.005) : std::min (v, -0.005);   // (half a centimetre at least: the section keeps a size)
	double e = Extreme (s, view, positive);
	if (std::fabs (e) < 1e-6) return false;
	double f = v / e;
	Stretch (s, view, positive, f);
	double z0 = Num (s, "at");
	for (int k = 0; k < n && softRadius > 0; k++) {
		if (k == sec || FittedSection (q, k)) continue;
		double w = Falloff (std::fabs (Num (q["sections"][k], "at") - z0), softRadius);
		if (w > 0) Stretch (q["sections"][k], view, positive, 1 + w * (f - 1));
	}
	return Keep (p, q);
}

bool MoveStation (json &p, int sec, double at)
{
	int n = Sections (p);
	if (sec < 0 || sec >= n || !std::isfinite (at)) return false;
	auto ring = [&](const char *e) { return p.contains (e) && p[e].value ("end", std::string ()) == "ring"; };
	// (the generator's gap before section i: 15 cm beside a fitted end, else 2 cm)
	auto gap = [&](int i) { return (i == 1 && ring ("aft")) || (i == n - 1 && ring ("fwd")) ? 0.15 : 0.02; };
	double lo = sec > 0 ? Num (p["sections"][sec - 1], "at") + gap (sec) + 1e-4 : -1e3;
	double hi = sec + 1 < n ? Num (p["sections"][sec + 1], "at") - gap (sec + 1) - 1e-4 : 1e3;
	if (lo > hi) return false;
	json q = p;
	q["sections"][sec]["at"] = R6 (std::clamp (at, lo, hi));
	return Keep (p, q);
}

bool ToggleSharp (json &p, int idx)
{
	int np = Points (p);
	if (!np || idx < 0 || idx >= np) return false;
	bool any = false;
	for (const json &s : p["sections"]) any |= Sharp (s["points"][idx]) >= 0.5;
	json q = p;
	for (json &s : q["sections"]) {
		json &pt = s["points"][idx];
		if (any) pt.erase ("sharp"); else pt["sharp"] = true;
	}
	return Keep (p, q);
}

bool ScalePoints (json &p, int sec, const std::vector<int> &idx, double sx, double sy)
{
	int n = Sections (p), np = Points (p);
	if (!np || sec < 0 || sec >= n || idx.empty () || !std::isfinite (sx) || !std::isfinite (sy)) return false;
	json q = p;
	json &pts = q["sections"][sec]["points"];
	double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
	for (int k : idx) {
		if (k < 0 || k >= np) return false;
		x0 = std::min (x0, Num (pts[k], "x")), x1 = std::max (x1, Num (pts[k], "x")), y0 = std::min (y0, Num (pts[k], "y")), y1 = std::max (y1, Num (pts[k], "y"));
	}
	double cx = 0.5 * (x0 + x1), cy = 0.5 * (y0 + y1);
	for (int k : idx) Put (pts[k], cx + (Num (pts[k], "x") - cx) * sx, cy + (Num (pts[k], "y") - cy) * sy, Mirror (p), k, np);
	return Keep (p, q);
}

bool CopyOutline (const json &p, int sec, json &clip)
{
	if (!Points (p) || sec < 0 || sec >= Sections (p)) return false;
	clip = json{ { "mirror", Mirror (p) }, { "points", p["sections"][sec]["points"] } };
	return true;
}

bool PasteOutline (json &p, int sec, const json &clip)
{
	int np = Points (p);
	if (!np || sec < 0 || sec >= Sections (p) || !clip.is_object () || !clip.contains ("points") || !clip["points"].is_array ()) return false;
	if ((int)clip["points"].size () != np || clip.value ("mirror", true) != Mirror (p)) return false;
	json q = p;
	q["sections"][sec]["points"] = clip["points"];
	return Keep (p, q);
}

bool BlendSections (json &p, int from, int to)
{
	int n = Sections (p), np = Points (p);
	if (!np || from < 0 || to >= n || to - from < 2) return false;
	json q = p;
	const json &A = p["sections"][from], &B = p["sections"][to];
	double za = Num (A, "at"), zb = Num (B, "at");
	if (zb <= za) return false;
	for (int k = from + 1; k < to; k++) {
		json &s = q["sections"][k];
		double t = std::clamp ((Num (s, "at") - za) / (zb - za), 0.0, 1.0);
		s["raise"] = R6 (Num (A, "raise") + (Num (B, "raise") - Num (A, "raise")) * t);
		for (int i = 0; i < np; i++) {
			const json &a = A["points"][i], &b = B["points"][i];
			Put (s["points"][i], Num (a, "x") + (Num (b, "x") - Num (a, "x")) * t, Num (a, "y") + (Num (b, "y") - Num (a, "y")) * t, Mirror (p), i, np);
		}
	}
	return Keep (p, q);
}

bool MatchNeighbour (json &p, int endSec, const std::vector<std::array<double, 2>> &outline)
{
	int n = Sections (p), np = Points (p);
	if (!np || (endSec != 0 && endSec != n - 1) || FittedSection (p, endSec) || outline.size () < 3) return false;
	json q = p;
	json &s = q["sections"][endSec];
	double ra = Num (s, "raise");
	for (int i = 0; i < np; i++) {
		json &pt = s["points"][i];
		double dx = Num (pt, "x"), dy = Num (pt, "y"), l = std::hypot (dx, dy);
		if (l < 1e-9) { double a = PI / 2 - 2 * PI * i / np; dx = std::cos (a), dy = std::sin (a), l = 1; }
		dx /= l, dy /= l;
		// the ray from the centre (0, ra) along (dx, dy): its nearest meeting with the outline's edges
		double best = -1;
		for (size_t k = 0; k < outline.size (); k++) {
			const auto &a = outline[k], &b = outline[(k + 1) % outline.size ()];
			double ex = b[0] - a[0], ey = b[1] - a[1], wx = a[0], wy = a[1] - ra;
			double den = dx * ey - dy * ex;
			if (std::fabs (den) < 1e-12) continue;
			double t = (wx * ey - wy * ex) / den, u = (wx * dy - wy * dx) / den;
			if (t > 1e-9 && u >= -1e-9 && u <= 1 + 1e-9 && (best < 0 || t < best)) best = t;
		}
		if (best < 0) return false;
		Put (pt, dx * best, dy * best, Mirror (p), i, np);
	}
	return Keep (p, q);
}

bool InsertPoint (json &p, int after, double t)
{
	if (!Points (p)) return false;
	json q = p;
	return shapegen::InsertPoint (q, after, t) && Keep (p, q);
}

bool DeletePoint (json &p, int idx)
{
	if (!Points (p)) return false;
	json q = p;
	return shapegen::DeletePoint (q, idx) && Keep (p, q);
}

bool SetMirror (json &p, bool mirror)
{
	int np = Points (p);
	if (!np) return false;
	if (Mirror (p) == mirror) return true;
	json q = p;
	for (json &s : q["sections"]) {
		json &pts = s["points"];
		json out = json::array ();
		if (!mirror) {
			// the whole outline, clockwise from the top centre: the right half, then the left made from it
			for (int k = 0; k < np; k++) out.push_back (pts[k]);
			for (int k = np - 2; k >= 1; k--) { json a = pts[k]; a["x"] = R6 (-Num (a, "x")); out.push_back (a); }
		} else {
			// the right half again: the outline must be symmetric about the centre line (within 1 mm)
			if (np % 2) return false;
			int h = np / 2;
			for (int k = 1; k < h; k++) {
				const json &a = pts[k], &b = pts[np - k];
				if (std::fabs (Num (a, "x") + Num (b, "x")) > 0.001 || std::fabs (Num (a, "y") - Num (b, "y")) > 0.001) return false;
			}
			if (std::fabs (Num (pts[0], "x")) > 0.001 || std::fabs (Num (pts[h], "x")) > 0.001) return false;
			for (int k = 0; k <= h; k++) out.push_back (pts[k]);
		}
		pts = out;
	}
	if (mirror) q.erase ("mirror"); else q["mirror"] = false;
	return Keep (p, q);
}

bool AddSection (json &p, int sec, bool split)
{
	if (!p.contains ("sections")) return false;
	json &S_ = p["sections"];
	int n = (int)S_.size ();
	if (sec < 0 || sec >= n) return false;
	int a = sec, b = sec + 1;
	if (b >= n) a = n - 2, b = n - 1;   // (after the last: between the last two)
	double z = 0.5 * (Num (S_[a], "at") + Num (S_[b], "at"));
	json c;
	if (!shapegen::Canonical ("loft", p, c)) return false;
	json ns;
	if (IsPoints (p)) {
		// [shapeops19] a points loft: the skin there (its part-way sharp points keep their part; on the skin, the
		// section is not a knot of the splines until it is edited: the shape is kept), or (in a pointed end's nose)
		// halfway between the two
		if (shapegen::LoftSectionAt (c, z, ns)) ns["onSkin"] = true;
		else {
			ns = S_[a];
			ns.erase ("sharp");
			ns["at"] = R4 (z);
			ns["raise"] = R6 (0.5 * (Num (S_[a], "raise") + Num (S_[b], "raise")));
			for (size_t i = 0; i < ns["points"].size () && i < S_[b]["points"].size (); i++)
				for (const char *k : { "x", "y" }) ns["points"][i][k] = R6 (0.5 * (Num (S_[a]["points"][i], k) + Num (S_[b]["points"][i], k)));
		}
	} else if (split && shapegen::LoftSectionAt (c, z, ns)) {}
	else {
		ns = S_[a];
		ns.erase ("sharp");
		ns["at"] = R4 (z);
		if (!shapegen::LoftSectionAt (c, z, ns)) {
			// (in a pointed end's nose: halfway in size)
			ns = S_[a];
			ns["at"] = R4 (z);
			for (const char *k : { "width", "upper", "lower" }) ns[k] = R4 (0.5 * (Num (S_[a], k) + Num (S_[b], k)));
		}
	}
	S_.insert (S_.begin () + b, ns);
	return true;
}

bool DeleteSection (json &p, int sec)
{
	if (!p.contains ("sections")) return false;
	int n = (int)p["sections"].size ();
	if (n <= 2 || sec <= 0 || sec >= n - 1) return false;   // (the ends stay: change their ends instead)
	p["sections"].erase (p["sections"].begin () + sec);
	return true;
}


// ---- [shapeops19] Task 4.3: a wing, a body of revolution, a fairing, a plate ----------------------------------

namespace {
	// the edit kept only if the generator still makes the shape (as Keep, for the other kinds)
	bool KeepKind (const char *kind, json &p, const json &q)
	{
		json c;
		if (!shapegen::Canonical (kind, q, c) && shapegen::Canonical (kind, p, c)) return false;
		p = q;
		return true;
	}
	double R2 (double x) { double r = std::round (x * 100) / 100; return r == 0 ? 0.0 : r; }
}

std::vector<PanelStation> PanelStations (const json &p)
{
	std::vector<PanelStation> st;
	if (!p.contains ("panels") || !p["panels"].is_array ()) return st;
	double cr = Num (p, "rootChord", 1);
	st.push_back ({ 0, cr / 2, cr, 0 });
	for (const json &q : p["panels"]) {
		const PanelStation a = st.back ();
		double b = Num (q, "span", 1);
		st.push_back ({ a.x + b, a.zle - b * std::tan (Num (q, "sweep") * PI / 180), Num (q, "tipChord", 1), a.y + b * std::tan (Num (q, "dihedral") * PI / 180) });
	}
	return st;
}

double DihedralFromTip (const json &p, int panel, double rise)
{
	if (!p.contains ("panels") || panel < 0 || panel >= (int)p["panels"].size ()) return 0;
	return std::atan2 (rise, std::max (1e-6, Num (p["panels"][panel], "span", 1))) * 180 / PI;
}

bool SetDihedral (json &p, int panel, double deg)
{
	if (!p.contains ("panels") || panel < 0 || panel >= (int)p["panels"].size () || !std::isfinite (deg)) return false;
	json q = p;
	q["panels"][panel]["dihedral"] = R2 (std::clamp (deg, -30.0, 30.0));
	return KeepKind ("panel", p, q);
}

bool DragControl (json &p, int ctrl, double s0, double s1, double chordFrac)
{
	if (!p.contains ("controls") || !p["controls"].is_array () || ctrl < 0 || ctrl >= (int)p["controls"].size ()) return false;
	if (!std::isfinite (s0) || !std::isfinite (s1) || !std::isfinite (chordFrac)) return false;
	double a = std::clamp (std::min (s0, s1), 0.0, 1.0), b = std::clamp (std::max (s0, s1), 0.0, 1.0);
	if (b - a < 0.02) { if (b + 0.02 <= 1) b = a + 0.02; else a = b - 0.02; }   // (the generator's least: 1 % of the span)
	json q = p;
	json &c = q["controls"][ctrl];
	c["from"] = R4 (a), c["to"] = R4 (b), c["chord"] = R4 (std::clamp (chordFrac, 0.05, 0.6));
	return KeepKind ("panel", p, q);
}

bool SpanStation (const json &p, double share, double &x, double &zle, double &chord, double &y)
{
	std::vector<PanelStation> st = PanelStations (p);
	if (st.size () < 2) return false;
	x = std::clamp (share, 0.0, 1.0) * st.back ().x;
	size_t k = 1;
	while (k + 1 < st.size () && x > st[k].x) k++;
	const PanelStation &a = st[k - 1], &b = st[k];
	double u = (x - a.x) / std::max (1e-9, b.x - a.x);
	zle = a.zle + (b.zle - a.zle) * u, chord = a.c + (b.c - a.c) * u, y = a.y + (b.y - a.y) * u;
	return true;
}

bool SetThickness (json &p, double t)
{
	if (!p.contains ("panels") || !std::isfinite (t)) return false;
	json q = p;
	q["thickness"] = R4 (std::clamp (t, 0.01, 0.4));
	return KeepKind ("panel", p, q);
}

std::vector<std::array<double, 2>> Airfoil (const json &p, double chord, int n)
{
	std::vector<std::array<double, 2>> up, lo;
	std::string family = p.value ("family", std::string ("symmetric")), edge = p.value ("edge", std::string ("blunt"));
	double t = Num (p, "thickness", 0.1);
	n = std::max (4, n);
	for (int i = 0; i <= n; i++) {
		double x = 0.5 * (1 - std::cos (PI * i / n)), yt, yc;   // (closer at the edges)
		shapegen::AirfoilAt (family, edge, t, x, yt, yc);
		up.push_back ({ x * chord, (yc + yt) * chord });
		lo.push_back ({ x * chord, (yc - yt) * chord });
	}
	for (int i = n - 1; i >= 1; i--) up.push_back (lo[(size_t)i]);
	return up;
}

std::vector<std::array<double, 2>> ProfilePoints (const json &p)
{
	std::vector<std::array<double, 2>> v;
	std::string prof = p.value ("profile", std::string ("cone"));
	if (prof == "curve") {
		if (p.contains ("points") && p["points"].is_array ())
			for (const json &q : p["points"]) if (q.is_array () && q.size () == 2) v.push_back ({ q[1].get<double> (), q[0].get<double> () });
		return v;
	}
	double r0 = Num (p, "diameter", 2) / 2, r1 = Num (p, "top", 0) / 2, L = Num (p, "length", 2);
	if (prof == "spherecap") r1 = 0, L = std::min (L, r0);
	v.push_back ({ 0.0, r0 });
	v.push_back ({ L, r1 });
	if (prof == "twocone") {
		double br = 0.6, bz = 0.4;
		if (p.contains ("break") && p["break"].is_array () && p["break"].size () == 2) br = p["break"][0].get<double> (), bz = p["break"][1].get<double> ();
		v.push_back ({ bz * L, r1 + (r0 - r1) * br });
	}
	return v;
}

bool MoveProfilePoint (json &p, int idx, double z, double r)
{
	std::vector<std::array<double, 2>> pp = ProfilePoints (p);
	if (idx < 0 || idx >= (int)pp.size () || !std::isfinite (z) || !std::isfinite (r)) return false;
	json q = p;
	std::string prof = p.value ("profile", std::string ("cone"));
	r = std::max (0.0, r);
	if (prof == "curve") {
		// (up the axis: between its neighbours, a millimetre and more apart; the first at z = 0)
		int n = (int)pp.size ();
		if (idx == 0) z = 0;
		else z = std::clamp (z, pp[(size_t)idx - 1][0] + 0.002, idx + 1 < n ? pp[(size_t)idx + 1][0] - 0.002 : 1e3);
		q["points"][idx] = json::array ({ R6 (r), R6 (z) });
	} else if (idx == 0) q["diameter"] = R6 (2 * std::max (0.01, r));
	else if (idx == 1) {
		q["length"] = R6 (std::max (0.02, z));
		if (prof != "spherecap") q["top"] = R6 (2 * r);
	} else {
		double r0 = pp[0][1], r1 = pp[1][1], L = pp[1][0];
		double bz = std::clamp (z / std::max (1e-6, L), 0.05, 0.95);
		double br = std::fabs (r0 - r1) > 1e-9 ? std::clamp ((r - r1) / (r0 - r1), 0.0, 1.5) : 0.6;
		q["break"] = json::array ({ R4 (br), R4 (bz) });
	}
	return KeepKind ("revolution", p, q);
}

bool SetFairing (json &p, double cylinder, double nose)
{
	if (!std::isfinite (cylinder) || !std::isfinite (nose)) return false;
	json q = p;
	q["cylinder"] = R4 (std::max (0.1, cylinder)), q["nose"] = R4 (std::max (0.2, nose));
	return KeepKind ("fairing", p, q);
}

bool SetPlateSize (json &p, double w, double t, double l)
{
	if (!std::isfinite (w) || !std::isfinite (t) || !std::isfinite (l)) return false;
	json q = p;
	q["size"] = json::array ({ R4 (std::clamp (w, 0.005, 100.0)), R4 (std::clamp (t, 0.005, 100.0)), R4 (std::clamp (l, 0.005, 100.0)) });
	return KeepKind ("plate", p, q);
}

// ---- [4.3 fix1] a control surface from the trailing edge; a grip's drag, snapped in its unit ------------------

bool AddControl (json &p, double s0, double s1, double chordFrac)
{
	if (!p.contains ("panels") || !std::isfinite (s0) || !std::isfinite (s1) || !std::isfinite (chordFrac)) return false;
	double a = std::clamp (std::min (s0, s1), 0.0, 1.0), b = std::clamp (std::max (s0, s1), 0.0, 1.0);
	if (b - a < 0.02) { if (b + 0.02 <= 1) b = a + 0.02; else a = b - 0.02; }
	json q = p;
	if (!q.contains ("controls") || !q["controls"].is_array ()) q["controls"] = json::array ();
	q["controls"].push_back (json{ { "from", R4 (a) }, { "to", R4 (b) }, { "chord", R4 (std::clamp (chordFrac, 0.05, 0.6)) } });
	return KeepKind ("panel", p, q);
}

bool DragGrip (json &p, const std::string &kind, const GripMove &m, std::string *said)
{
	// (lengths move by the metre grid's 0.1 m; the rest snap in their own units)
	auto len = [&](double d) { return m.snap ? std::round (d / 0.1) * 0.1 : d; };
	auto in = [&](double v, double step) { return m.snap ? std::round (v / step) * step : v; };
	P3 q;
	for (int i = 0; i < 3; i++) q[i] = m.g0[i] + len (m.g1[i] - m.g0[i]);
	json P = p;
	bool ok = false;
	char b[160];
	b[0] = 0;
	const double hand = P.value ("hand", std::string ()) == "left" ? -1.0 : 1.0;
	auto st = PanelStations (P);
	const double span = st.empty () ? 1.0 : std::max (1e-6, st.back ().x);
	switch (m.grip) {
	case KG_DIHEDRAL: {
		int k = m.idx;
		if (k < 0 || k + 1 >= (int)st.size ()) break;
		double rise = m.g1[1] * hand - st[(size_t)k].y;
		ok = SetDihedral (P, k, in (DihedralFromTip (P, k, rise), 0.5));
		if (ok) snprintf (b, sizeof (b), "dihedral %.1f deg", Num (P["panels"][k], "dihedral"));
		break;
	}
	case KG_THICK: {
		if (st.size () < 2) break;
		int k = std::clamp (m.sec, 0, (int)st.size () - 2);
		double yt0 = 0;
		for (const auto &v : Airfoil (P, st[(size_t)k + 1].c)) yt0 = std::max (yt0, v[1]);
		if (yt0 <= 0) break;
		ok = SetThickness (P, in (Num (P, "thickness", 0.1) * std::max (0.0, m.g1[1]) / yt0, 0.01));
		if (ok) snprintf (b, sizeof (b), "thickness %.0f %% of the chord", 100 * Num (P, "thickness", 0.1));
		break;
	}
	case KG_CTRL_FROM: case KG_CTRL_TO: case KG_CTRL_DEPTH: {
		if (!P.contains ("controls") || m.idx < 0 || m.idx >= (int)P["controls"].size ()) break;
		const json &c = P["controls"][m.idx];
		double f = Num (c, "from"), to = Num (c, "to"), d = Num (c, "chord", 0.25);
		if (m.grip == KG_CTRL_FROM) f = in (m.g1[0] / span, 0.01);
		else if (m.grip == KG_CTRL_TO) to = in (m.g1[0] / span, 0.01);
		else {
			double x, zle, ch, y;
			SpanStation (P, 0.5 * (f + to), x, zle, ch, y);
			d = in ((m.g1[2] - (zle - ch)) / std::max (1e-6, ch), 0.01);
		}
		ok = DragControl (P, m.idx, f, to, d);
		const json &c1 = P["controls"][m.idx];
		snprintf (b, sizeof (b), "control %d: %.0f to %.0f %% of the span, %.0f %% of the chord%s", m.idx + 1, 100 * Num (c1, "from"), 100 * Num (c1, "to"), 100 * Num (c1, "chord"), ok ? "" : "   (not made: it would meet another, or leave the wing)");
		break;
	}
	case KG_CTRL_NEW: {
		double x, zle, ch, y;
		SpanStation (P, m.g1[0] / span, x, zle, ch, y);
		double d = std::max (0.05, in ((m.g1[2] - (zle - ch)) / std::max (1e-6, ch), 0.01));
		ok = AddControl (P, in (m.g0[0] / span, 0.01), in (m.g1[0] / span, 0.01), d);
		if (ok) { const json &c1 = P["controls"].back (); snprintf (b, sizeof (b), "a new control surface: %.0f to %.0f %% of the span, %.0f %% of the chord", 100 * Num (c1, "from"), 100 * Num (c1, "to"), 100 * Num (c1, "chord")); }
		else snprintf (b, sizeof (b), "no control surface here: it would meet another");
		break;
	}
	case KG_PROFILE: {
		ok = MoveProfilePoint (P, m.idx, q[2], std::fabs (q[1]));
		auto pp = ProfilePoints (P);
		if (m.idx < (int)pp.size ()) snprintf (b, sizeof (b), "station %.2f m   diameter %.2f m%s", pp[(size_t)m.idx][0], 2 * pp[(size_t)m.idx][1], ok ? "" : "   (not a shape it can make)");
		break;
	}
	case KG_FAIR_CYL: case KG_FAIR_NOSE: {
		double cyl = Num (P, "cylinder", 4), nose = Num (P, "nose", 4);
		if (m.grip == KG_FAIR_CYL) nose = cyl + nose - q[2], cyl = q[2];   // (the shoulder moved: the tip stays)
		else nose = q[2] - cyl;
		ok = SetFairing (P, cyl, nose);
		snprintf (b, sizeof (b), "cylinder %.2f m   nose %.2f m", Num (P, "cylinder"), Num (P, "nose"));
		break;
	}
	case KG_PLATE: {
		if (!P.contains ("size") || !P["size"].is_array () || P["size"].size () != 3) break;
		double W = P["size"][0].get<double> (), Ht = P["size"][1].get<double> (), L = P["size"][2].get<double> ();
		// (its sizes snapped, not its corner: a corner's 5 cm is 10 cm of width; [4.4] was the corner, 0.2 m steps)
		if (m.idx == 0) Ht = in (m.g1[1], 0.01), L = in (2 * std::fabs (m.g1[2]), 0.1);                // (Side: its thickness by 1 cm)
		else if (m.idx == 1) W = in (2 * std::fabs (m.g1[0]), 0.1), L = in (2 * std::fabs (m.g1[2]), 0.1); // (Top)
		else W = in (2 * std::fabs (m.g1[0]), 0.1), Ht = in (m.g1[1], 0.01);                           // (Front)
		ok = SetPlateSize (P, W, Ht, L);
		snprintf (b, sizeof (b), "%.2f x %.3f x %.2f m", P["size"][0].get<double> (), P["size"][1].get<double> (), P["size"][2].get<double> ());
		break;
	}
	}
	if (said) *said = b;
	if (ok) p = P;
	return ok;
}

} // namespace shapeedit
} // namespace creator
