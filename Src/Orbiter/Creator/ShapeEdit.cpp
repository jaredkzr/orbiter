// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shape-edit] Shape editing (ShapeEdit.h): state, the edits; [panes19] the outlines and handles are drawn in
// the flat panes (ShapePanes.cpp).

#include "ShapeEdit.h"
#include "ShapePanes.h" // [panes19]
#include "Hangar.h"
#include "Build.h"
#include "KitSession.h"
#include "Viewport.h"
#include "ShapeGen.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>

namespace creator {
namespace shapeedit {

namespace {
	constexpr double PI = 3.14159265358979323846;
	Vector V (const Vec3 &a) { return Vector (a[0], a[1], a[2]); }
	Vec3 W (const Vector &a) { return Vec3{ a.x, a.y, a.z }; }
	const kit::Catalogue &Cat () { return kit::Installed (); }
	void Say (const std::string &s, bool error = false)
	{
		Hangar &h = H();
		h.status = s, h.statusError = error, h.statusT = 0;
	}
	double R4 (double x) { double r = std::round (x * 1e4) / 1e4; return r == 0 ? 0.0 : r; }
	double Num (const json &j, const char *k, double d = 0) { return j.is_object () && j.contains (k) && j[k].is_number () ? j[k].get<double> () : d; }
	const vdef::Part *Part () { return H().doc.def.FindPart (S().part); }
	json KitOf (const vdef::Part &p) { return p.extra.contains ("kit") && p.extra["kit"].is_object () ? p.extra["kit"] : json::object (); }

	// a loft section's outline point (the shape's frame)
	Vec3 SecPoint (const json &s, double th)
	{
		double a = Num (s, "width", 1) / 2, bu = Num (s, "upper", 0.5), bl = Num (s, "lower", 0.5), ra = Num (s, "raise"), n = Num (s, "exponent", 2);
		double nl = s.value ("flatBottom", false) ? 12.0 : n;
		double c = std::cos (th), sn = std::sin (th);
		double nn = sn >= 0 ? n : nl;
		double x = a * (c < 0 ? -1 : 1) * std::pow (std::fabs (c), 2.0 / nn);
		double y = ra + (sn >= 0 ? bu * std::pow (std::fabs (sn), 2.0 / n) : -bl * std::pow (std::fabs (sn), 2.0 / nl));
		return Vec3{ x, y, Num (s, "at") };
	}
	// a panel's stations: x, leading edge z, chord, y ([4.3] ShapeOps' PanelStations: as the generator lays them out)
	using St = PanelStation;
	std::vector<St> Stations (const json &p) { return PanelStations (p); }
	double Hand (const json &p) { return p.value ("hand", std::string ()) == "left" ? -1.0 : 1.0; }
}

bool Fitted (const json &p, int sec)
{
	if (!p.contains ("sections") || !p["sections"].is_array ()) return false;
	int n = (int)p["sections"].size ();
	return (sec == 0 && p.contains ("aft") && p["aft"].value ("end", std::string ()) == "ring") || (sec == n - 1 && p.contains ("fwd") && p["fwd"].value ("end", std::string ()) == "ring");
}

bool Shown (int h)
{
	if (stages::Full () || S().more) return true;
	return h == H_SIDE || h == H_TOP || h == H_BOTTOM || h == H_ALONG || h == H_TIP_LE || h == H_TIP_TE || h == H_ROOT_TE;
}

std::vector<std::vector<Vec3>> PanelLoops (const json &p)
{
	std::vector<std::vector<Vec3>> out;
	if (!p.contains ("panels") || !p["panels"].is_array ()) return out;
	std::vector<St> st = Stations (p);
	double hy = Hand (p);
	for (size_t k = 0; k + 1 < st.size (); k++) {
		const St &a = st[k], &b = st[k + 1];
		out.push_back ({ Vec3{ a.x, hy * a.y, a.zle }, Vec3{ b.x, hy * b.y, b.zle }, Vec3{ b.x, hy * b.y, b.zle - b.c }, Vec3{ a.x, hy * a.y, a.zle - a.c } });
	}
	return out;
}

const char *const HANDLE_NAMES[H_COUNT] = { "side", "top", "bottom", "corner", "along", "raise", "tiple", "tipte", "rootte" };

State &S () { static State s; return s; }
bool Active () { return !S().part.empty () && Part (); }
double SoftRadius () { return S().softOn ? S().softRadius : 0.0; }

namespace {
	// [shapeops19] the soft radius kept with the ship (an editor key: the runtime ignores it)
	const json *KeptSoft (const vdef::VesselDef &d, const std::string &part)
	{
		auto c = d.extra.find ("creator");
		if (c == d.extra.end () || !c->is_object () || !c->contains ("softSelect") || !(*c)["softSelect"].is_object ()) return nullptr;
		const json &ss = (*c)["softSelect"];
		return ss.contains (part) && ss[part].is_number () ? &ss[part] : nullptr;
	}
	bool KeepSoft (vdef::VesselDef &d, const std::string &part, double r)
	{
		const json *k = KeptSoft (d, part);
		double r0 = k ? k->get<double> () : 5.0;
		if (std::fabs (r0 - r) < 1e-6) return false;
		d.extra["creator"]["softSelect"][part] = std::round (r * 100) / 100;
		return true;
	}
}

void Enter (const std::string &part)
{
	State &s = S();
	s = State ();
	if (!kit::IsShapePart (H().doc.def, part)) return;
	s.part = part;
	{ // [4.3 fix1] a fairing's other petal: its first one is the one shaped ([4.4 fix1] its own fairing's)
		std::string first = kit::FirstPetal (H().doc.def, part);
		if (!first.empty ()) s.part = first;
	}
	if (const json *k = KeptSoft (H().doc.def, part)) s.softRadius = (float)k->get<double> ();
	panes::Entered (); // [panes19] (the flat panes; the Assemble camera kept)
	Say ("Shaping " + part + ": drag the handles in the panes, or the numbers on the right; Done shaping (Esc) to go back");
	printf ("Creator: shape: editing %s\n", part.c_str ());
	// [shapeops19] a superellipse loft shown as points (16 a half) to be shaped point by point; [fix1] the definition
	// untouched until the first edit, which takes them with it (one undo step): entering and leaving change nothing
	if (Kind () == "loft" && !H().doc.readOnly) {
		s.asPoints = true;
		s.liveValid = false;
		if (IsPoints (Params ())) printf ("Creator: shape: %s shown as points, %d a half\n", part.c_str (), shapegen::POINTS_PER_HALF);
		// (the first section not fitted to a kit ring: its points can be dragged)
		const json &P = Params ();
		for (int k = 0; P.contains ("sections") && k < (int)P["sections"].size (); k++) if (!FittedSection (P, k)) { s.sec = k; break; }
	}
}

void Done ()
{
	State &s = S();
	std::string id = s.part;
	if (!id.empty () && !H().doc.readOnly && KeepSoft (H().doc.def, id, s.softRadius)) Edited ();
	Leave ();
	build::S ().sel = id;
	Say ("Done shaping " + id);
}

void EditRef (const std::string &view, const std::function<void (json &)> &f)
{
	if (H().doc.readOnly) { Say ("An example ship: duplicate it to change it", true); return; }
	json &ex = H().doc.def.extra;
	json &refs = ex["creator"]["refImages"];
	if (!refs.is_object ()) refs = json::object ();
	json e = refs.contains (view) ? refs[view] : json::object ();
	f (e);
	if (e.is_null ()) refs.erase (view); else refs[view] = e;
	if (refs.empty ()) ex["creator"].erase ("refImages");
	if (ex["creator"].empty ()) ex.erase ("creator");
	Edited ();
}

void Check ()
{
	if (!S().part.empty () && !Part ()) { printf ("Creator: shape: %s is gone, back to the assembly\n", S().part.c_str ()); Leave (); }
}

void Leave ()
{
	if (!S().part.empty ()) {
		printf ("Creator: shape: done %s\n", S().part.c_str ());
		panes::Left (); // [panes19] (the Assemble camera back)
	}
	S() = State ();
}

std::string Kind ()
{
	const vdef::Part *p = Part ();
	return p ? KitOf (vdef::DataOf (H().doc.def, *p)).value ("shape", std::string ()) : std::string ();
}

json &Params ()
{
	State &s = S();
	static json none = json::object ();
	const vdef::Part *p = Part ();
	if (!p) return none;
	if (!s.liveValid) {
		s.live = KitOf (vdef::DataOf (H().doc.def, *p)).value ("params", json::object ());
		s.liveValid = true;
		// [fix1] a superellipse loft as points (kept while its parameters stand: the conversion is not cheap)
		if (s.asPoints && !IsPoints (s.live) && s.live.contains ("sections")) {
			static std::string key;
			static json conv;
			std::string k = s.live.dump ();
			if (k != key) { conv = s.live; if (!ToPoints (conv, shapegen::POINTS_PER_HALF)) conv = s.live; key = k; }
			s.live = conv;
		}
	}
	return s.live;
}

bool Apply (const json &params0, bool insetByHand)
{
	State &s = S();
	vdef::VesselDef &d = H().doc.def;
	std::string kind = Kind ();
	json params = params0;
	if (const vdef::Part *p0 = Part ()) Touched (KitOf (vdef::DataOf (d, *p0)).value ("params", json::object ()), params); // [shapeops19] (an edited split section shapes the skin)
	KeepSoft (d, s.part, s.softRadius); // [shapeops19] (the soft radius with the same edit)
	bool ok = build::ForGroup (s.part, [&](const std::string &id, std::string &err) {
		const vdef::Part *p = d.FindPart (id);
		// [4.3 fix1] a fairing: its first petal only (SetShape makes the others again from it; they refuse a change)
		if (kind == "fairing" && (!p || KitOf (*p).value ("petal", 0) != 0)) return true;
		json q = params;
		// (each keeps its own hand: a left wing stays left)
		if (p && kind == "panel") {
			std::string hand = KitOf (*p).value ("params", json::object ()).value ("hand", std::string ());
			if (hand == "left") q["hand"] = "left"; else q.erase ("hand");
		}
		if (insetByHand) kit::SetInsetByHand (d, id, true); // [r19] (task 5.2 fix2: the author's inset, its root left as typed)
		return kit::SetShape (d, Cat (), id, q, &err);
	});
	s.liveValid = false;
	if (ok) {
		const vdef::Part *p = Part ();
		if (p) printf ("Creator: shape: %s now %s, %.0f kg, %zu hulls\n", s.part.c_str (), p->mesh.c_str (), p->mass, p->hulls.size ());
	}
	return ok;
}

// =======================================================================
// the edits

bool HandleAt (const std::string &kind, const json &p, int sec, int h, Vec3 &pos, Vec3 &A, Vec3 &B)
{
	B = Vec3{ 0, 0, 0 };
	if (kind == "loft") {
		if (!p.contains ("sections") || sec < 0 || sec >= (int)p["sections"].size ()) return false;
		const json &s = p["sections"][sec];
		double at = Num (s, "at"), ra = Num (s, "raise"), bu = Num (s, "upper"), bl = Num (s, "lower"), a = Num (s, "width") / 2;
		switch (h) {
		case H_SIDE: pos = { a, ra, at }; A = { 1, 0, 0 }; return true;
		case H_TOP: pos = { 0, ra + bu, at }; A = { 0, 1, 0 }; return true;
		case H_BOTTOM: pos = { 0, ra - bl, at }; A = { 0, -1, 0 }; return true;
		case H_CORNER: {
			pos = SecPoint (s, PI / 4);
			double l = std::hypot (pos[0], pos[1] - ra);
			A = { pos[0] / l, (pos[1] - ra) / l, 0 };
			return true;
		}
		case H_ALONG: pos = { 0, ra + bu + std::max (0.3, 0.25 * a), at }; A = { 0, 0, 1 }; return true;
		case H_RAISE: pos = { 0, ra, at }; A = { 0, 1, 0 }; return true;
		}
		return false;
	}
	if (kind == "panel") {
		std::vector<St> st = Stations (p);
		int k = std::max (0, std::min (sec, (int)st.size () - 2));
		double hy = Hand (p);
		const St &t = st[k + 1];
		switch (h) {
		case H_TIP_LE: pos = { t.x, hy * t.y, t.zle }; A = { 1, 0, 0 }; B = { 0, 0, 1 }; return true;
		case H_TIP_TE: pos = { t.x, hy * t.y, t.zle - t.c }; A = { 0, 0, -1 }; return true;
		case H_ROOT_TE: pos = { 0, 0, st[0].zle - st[0].c }; A = { 0, 0, -1 }; return true;
		}
	}
	return false;
}

void DragTo (int h, int sec, const json &start, double da, double db, json &out)
{
	out = start;
	if (h <= H_RAISE) {
		json &s = out["sections"][sec];
		const json &s0 = start["sections"][sec];
		int n = (int)start["sections"].size ();
		bool fit = Fitted (start, sec);
		switch (h) {
		case H_SIDE: if (!fit) s["width"] = R4 (std::max (0.05, Num (s0, "width") + 2 * da)); break;
		case H_TOP: if (!fit) s["upper"] = R4 (std::max (0.02, Num (s0, "upper") + da)); break;
		case H_BOTTOM: if (!fit) s["lower"] = R4 (std::max (0.02, Num (s0, "lower") + da)); break;
		case H_CORNER: if (!fit) s["exponent"] = std::round (std::clamp (Num (s0, "exponent", 2) + 6 * da / std::max (0.1, std::min (Num (s0, "width") / 2, Num (s0, "upper"))), 2.0, 8.0) * 100) / 100; break;
		case H_RAISE: s["raise"] = R4 (Num (s0, "raise") + da); break;
		case H_ALONG: {
			double lo = sec > 0 ? Num (start["sections"][sec - 1], "at") + (Fitted (start, sec - 1) || fit ? 0.15 : 0.05) : -1e3;
			double hi = sec + 1 < n ? Num (start["sections"][sec + 1], "at") - (Fitted (start, sec + 1) || fit ? 0.15 : 0.05) : 1e3;
			s["at"] = R4 (std::clamp (Num (s0, "at") + da, lo, hi));
			break;
		}
		}
		return;
	}
	// a wing's planform
	std::vector<St> st = Stations (start);
	int k = std::max (0, std::min (sec, (int)st.size () - 2));
	json &q = out["panels"][k];
	const json &q0 = start["panels"][k];
	if (h == H_TIP_LE) {
		double span0 = Num (q0, "span"), span = std::max (0.1, span0 + da);
		double back0 = span0 * std::tan (Num (q0, "sweep") * PI / 180);   // (how far the tip's leading edge is aft of the root's)
		double sweep = std::atan2 (back0 - db, span) * 180 / PI;
		q["span"] = R4 (span);
		q["sweep"] = std::round (std::clamp (sweep, -60.0, 80.0) * 100) / 100;
	} else if (h == H_TIP_TE) q["tipChord"] = R4 (std::max (0.05, Num (q0, "tipChord") + da));
	else if (h == H_ROOT_TE) out["rootChord"] = R4 (std::max (0.1, Num (start, "rootChord") + da));
}

// =======================================================================
// [panes19] the 3D view: Shape mode's preview corner (the outlines and handles: ShapePanes.cpp)

bool ViewClick (const ImVec2 &mp)
{
	State &s = S();
	const vdef::Part *p = Part ();
	if (!p || !s.placing) return false;
	Vessel *ship = Ship ();
	View v;
	if (!ship || !v.Begin (ship)) return false;
	Vector hit, n;
	s.placing = false;
	if (!PickMesh (v.Eye () + V(Cg ()), v.Ray (mp), hit, n) || kit::PartAt (H().doc.def, W(hit)) != s.part) { Say ("That is not on " + s.part, true); return true; }
	PlaceNodeAt (W(hit), W(n));
	return true;
}

namespace {
	// [accfixB] a pane's ray, design frame: Side seen from the ship's left (-x), Top from above (+y), Front from in front (+z);
	// Section (a, b: the shaped part's x, y) along the part's spine, from the end nearer the selected section
	bool PaneRay (int pane, double a, double b, const vdef::Part &p, Vec3 &org, Vec3 &dir)
	{
		const vdef::Placement pl = vdef::PlacementOf (H().doc.def, p);
		const double REACH = 1e3;
		if (pane == panes::SECTION) {
			double z0 = 1e30, z1 = -1e30;
			for (const auto &h : vdef::DataOf (H().doc.def, p).hulls) for (const Vec3 &q : h) z0 = std::min (z0, q[2]), z1 = std::max (z1, q[2]);
			if (z0 > z1) return false;
			double at = 0.5 * (z0 + z1);
			const json &P = Params ();
			if (Kind () == "loft" && P.contains ("sections") && P["sections"].is_array () && S().sec >= 0 && S().sec < (int)P["sections"].size ())
				at = P["sections"][S().sec].value ("at", at);
			const bool aft = at <= 0.5 * (z0 + z1);
			org = pl.Apply (Vec3{ a, b, aft ? z0 - REACH : z1 + REACH });
			dir = pl.ApplyDir (Vec3{ 0, 0, aft ? 1.0 : -1.0 });
			return true;
		}
		int ia, ib;
		panes::Axes ((panes::Pane)pane, ia, ib);
		const int ic = 3 - ia - ib;
		const double from = pane == panes::SIDE ? -1 : 1; // (the side the pane is seen from along its third axis)
		org = Vec3{ 0, 0, 0 }, dir = Vec3{ 0, 0, 0 };
		org[ia] = a, org[ib] = b, org[ic] = from * REACH;
		dir[ic] = -from;
		return true;
	}
}

bool PaneClick (int pane, double a, double b)
{
	State &s = S();
	const vdef::Part *p = Part ();
	if (!p || !s.placing) return false;
	s.placing = false;
	Vec3 org, dir;
	Vector hit, n;
	if (!PaneRay (pane, a, b, *p, org, dir) || !PickMesh (V(org), V(dir), s.part, hit, n)) { Say ("That is not on " + s.part + ": click on its outline", true); return true; }
	PlaceNodeAt (W(hit), W(n));
	return true;
}

void PlaceNodeAt (const Vec3 &hit, const Vec3 &normal)
{
	State &s = S();
	const vdef::Part *p = Part ();
	if (!p) return;
	vdef::Placement pl = vdef::PlacementOf (H().doc.def, *p);
	std::string err, id;
	vdef::VesselDef before = H().doc.def;
	id = kit::AddShapeNode (H().doc.def, Cat (), s.part, pl.Unapply (hit), pl.UnapplyDir (normal), s.nodeKind, s.nodeSize, &err); // [accfixB] (its kind)
	if (id.empty ()) { ReplaceDef (H().doc.def, std::move (before)); Say (err, true); return; }
	s.liveValid = false;
	Edited ();
	Say ("Placed " + std::string (s.nodeKind == "engine" ? "engine node " : "node ") + id + " on " + s.part + (s.nodeKind == "engine" ? ": an engine of its size hangs from it" : ": kit parts snap to it"));
}

bool Keys ()
{
	State &s = S();
	if (!Active ()) return false;
	ImGuiIO &io = ImGui::GetIO ();
	if (io.WantTextInput) return false;
	if (panes::Keys ()) return true; // [panes19] (F: fit a pane)
	if (ImGui::IsKeyPressed (ImGuiKey_Escape, false)) {
		if (s.placing) { s.placing = false; return true; }
		if (s.refCalib > 0) { s.refCalib = 0; return true; } // [refimg19] (the scale's clicks given up)
		Done ();
		return true;
	}
	// [shapeops19] a points loft: S sharp or smooth, Delete the selected points, Ctrl+C / Ctrl+V a section's outline
	const bool pts = Kind () == "loft" && IsPoints (Params ());
	std::vector<int> sel;
	for (const json &k : s.selPoints) if (k.is_number_integer ()) sel.push_back (k.get<int> ());
	std::sort (sel.rbegin (), sel.rend ());
	if (pts && !io.KeyCtrl && ImGui::IsKeyPressed (ImGuiKey_S, false)) {
		if (sel.empty ()) { Say ("Pick a point first (the Section pane), then S", true); return true; }
		json p = Params ();
		bool ok = true;
		for (int k : sel) ok &= ToggleSharp (p, k);
		if (ok) Apply (p); else Say ("Not done: the outline would cross itself", true);
		return true;
	}
	if (pts && io.KeyCtrl && ImGui::IsKeyPressed (ImGuiKey_C, false)) {
		if (CopyOutline (Params (), s.sec, s.clip)) Say ("Section " + std::to_string (s.sec + 1) + "'s outline copied: Ctrl+V on another section");
		return true;
	}
	if (pts && io.KeyCtrl && ImGui::IsKeyPressed (ImGuiKey_V, false)) {
		json p = Params ();
		if (PasteOutline (p, s.sec, s.clip)) Apply (p);
		else Say (s.clip.is_null () ? "Nothing copied yet (Ctrl+C on a section)" : "Not pasted: another number of points, or the outline would cross itself", true);
		return true;
	}
	if (ImGui::IsKeyPressed (ImGuiKey_Delete, false) && Kind () == "loft") {
		json p = Params ();
		if (pts && !sel.empty ()) { // [shapeops19] the selected points, from every section
			bool ok = true;
			for (int k : sel) ok &= DeletePoint (p, k);
			if (ok) { Apply (p); s.selPoints = json::array (); }
			else Say ("Not removed: a centre point stays, at least 3 points stay", true);
			return true;
		}
		if (DeleteSection (p, s.sec)) { Apply (p); s.sec = std::max (0, s.sec - 1); }
		else Say ("An end section stays: change the end instead", true);
		return true;
	}
	return false;
}

} // namespace shapeedit
} // namespace creator
