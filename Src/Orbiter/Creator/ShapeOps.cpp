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
	// a section on the skin that the edit changed shapes the skin from now on
	if (Sections (before) == n)
		for (int k = 0; k < n; k++) {
			json &s = after["sections"][k];
			if (!s.is_object () || !s.contains ("onSkin")) continue;
			const json &b = before["sections"][k];
			if (b.value ("at", json ()) != s.value ("at", json ()) || b.value ("raise", json ()) != s.value ("raise", json ()) || b.value ("points", json ()) != s.value ("points", json ()))
				s.erase ("onSkin");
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


} // namespace shapeedit
} // namespace creator
