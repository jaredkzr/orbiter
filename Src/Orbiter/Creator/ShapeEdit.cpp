// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shape-edit] Shape editing (ShapeEdit.h): state, the view's outlines and handles, the edits.

#include "ShapeEdit.h"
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
	bool Fitted (const json &p, int sec)
	{
		int n = (int)p["sections"].size ();
		return (sec == 0 && p["aft"].value ("end", std::string ()) == "ring") || (sec == n - 1 && p["fwd"].value ("end", std::string ()) == "ring");
	}
	// a panel's stations: x, leading edge z, chord, y (as the generator lays them out; its frame, right hand)
	struct St { double x, zle, c, y; };
	std::vector<St> Stations (const json &p)
	{
		double cr = Num (p, "rootChord", 1);
		std::vector<St> st{ { 0, cr / 2, cr, 0 } };
		for (const json &q : p["panels"]) {
			const St &a = st.back ();
			double b = Num (q, "span", 1);
			st.push_back ({ a.x + b, a.zle - b * std::tan (Num (q, "sweep") * PI / 180), Num (q, "tipChord", 1), a.y + b * std::tan (Num (q, "dihedral") * PI / 180) });
		}
		return st;
	}
	double Hand (const json &p) { return p.value ("hand", std::string ()) == "left" ? -1.0 : 1.0; }
}

const char *const HANDLE_NAMES[H_COUNT] = { "side", "top", "bottom", "corner", "along", "raise", "tiple", "tipte", "rootte" };

State &S () { static State s; return s; }
bool Active () { return !S().part.empty () && Part (); }

void Enter (const std::string &part)
{
	State &s = S();
	s = State ();
	if (!kit::IsShapePart (H().doc.def, part)) return;
	s.part = part;
	Say ("Shaping " + part + ": drag the handles, or the numbers on the right; Done shaping (Esc) to go back");
	printf ("Creator: shape: editing %s\n", part.c_str ());
}

void Leave ()
{
	if (!S().part.empty ()) printf ("Creator: shape: done %s\n", S().part.c_str ());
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
	}
	return s.live;
}

bool Apply (const json &params)
{
	State &s = S();
	vdef::VesselDef &d = H().doc.def;
	std::string kind = Kind ();
	bool ok = build::ForGroup (s.part, [&](const std::string &id, std::string &err) {
		const vdef::Part *p = d.FindPart (id);
		json q = params;
		// (each keeps its own hand: a left wing stays left)
		if (p && kind == "panel") {
			std::string hand = KitOf (*p).value ("params", json::object ()).value ("hand", std::string ());
			if (hand == "left") q["hand"] = "left"; else q.erase ("hand");
		}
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
	if (split && shapegen::LoftSectionAt (c, z, ns)) {}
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

// =======================================================================
// the view

namespace {
	void Outline (const View &v, ImDrawList *dl, const vdef::Placement &pl, const Vector &cg, const json &s, ImU32 col, float th)
	{
		Vector prev;
		for (int i = 0; i <= 48; i++) {
			Vector q = V(pl.Apply (SecPoint (s, 2 * PI * i / 48))) - cg;
			if (i) Line (v, dl, prev, q, col, th);
			prev = q;
		}
	}
	const int LOFT_HANDLES[] = { H_SIDE, H_TOP, H_BOTTOM, H_CORNER, H_ALONG, H_RAISE };
	const int PANEL_HANDLES[] = { H_TIP_LE, H_TIP_TE, H_ROOT_TE };
	bool Shown (int h)
	{
		if (stages::Full () || S().more) return true;
		return h == H_SIDE || h == H_TOP || h == H_BOTTOM || h == H_ALONG || h == H_TIP_LE || h == H_TIP_TE || h == H_ROOT_TE;
	}
	// a handle's axis on the screen: its direction and pixels per metre
	bool ScreenAxis (const View &v, const Vector &p, const Vector &axis, ImVec2 &dir, float &ppm)
	{
		ImVec2 a, b;
		if (!v.Project (p, a) || !v.Project (p + axis * 0.5, b)) return false;
		float dx = b.x - a.x, dy = b.y - a.y, l = std::sqrt (dx * dx + dy * dy);
		if (l < 1) return false;
		dir = ImVec2(dx / l, dy / l), ppm = l / 0.5f;
		return true;
	}
}

void DrawView (const View &v, const Vector &cg, ImDrawList *dl, bool overView, const ImVec2 &mp)
{
	State &s = S();
	const vdef::Part *p = Part ();
	if (!p) { s = State (); return; }
	vdef::Placement pl = vdef::PlacementOf (H().doc.def, *p);
	std::string kind = Kind ();
	ImGuiIO &io = ImGui::GetIO ();
	// a handle being dragged in the view: along its axes on the screen
	if (s.handle >= 0 && !s.inPanel) {
		if (io.MouseDown[0]) {
			float px = (mp.x - s.mouse0.x) * s.dirA.x + (mp.y - s.mouse0.y) * s.dirA.y;
			float py = (mp.x - s.mouse0.x) * s.dirB.x + (mp.y - s.mouse0.y) * s.dirB.y;
			double da = px / std::max (1e-3f, s.ppmA), db = s.ppmB > 0 ? py / std::max (1e-3f, s.ppmB) : 0;
			if (io.KeyShift) (std::fabs (da) > std::fabs (db) ? db : da) = 0;   // (Shift: one axis only)
			DragTo (s.handle, s.sec, s.start, da, db, s.live);
			s.liveValid = true;
		} else {
			json params = s.live;
			s.handle = -1;
			Apply (params);
		}
	}
	const json &P = Params ();
	ImU32 faint = ui::Col32 (ui::TEXT, 0.35f), acc = ui::Col32 (ui::ACCENT);
	if (kind == "loft" && P.contains ("sections")) {
		for (int k = 0; k < (int)P["sections"].size (); k++) {
			const json &sec = P["sections"][k];
			Outline (v, dl, pl, cg, sec, k == s.sec ? acc : faint, k == s.sec ? 2.5f : 1.2f);
			ImVec2 sp; // (tests: a section's top)
			if (v.Project (V(pl.Apply (SecPoint (sec, PI / 2))) - cg, sp)) uianchor::Set (("shape.section." + std::to_string (k + 1)).c_str (), sp.x, sp.y);
		}
	}
	if (kind == "panel" && P.contains ("panels")) {
		std::vector<St> st = Stations (P);
		double hy = Hand (P);
		for (size_t k = 0; k + 1 < st.size (); k++) {
			const St &a = st[k], &b = st[k + 1];
			ImU32 c = (int)k == s.sec ? acc : faint;
			float th = (int)k == s.sec ? 2.5f : 1.2f;
			auto L = [&](double x, double y, double z) { return V(pl.Apply (Vec3{ x, hy * y, z })) - cg; };
			Line (v, dl, L (a.x, a.y, a.zle), L (b.x, b.y, b.zle), c, th);
			Line (v, dl, L (b.x, b.y, b.zle), L (b.x, b.y, b.zle - b.c), c, th);
			Line (v, dl, L (b.x, b.y, b.zle - b.c), L (a.x, a.y, a.zle - a.c), c, th);
			Line (v, dl, L (a.x, a.y, a.zle - a.c), L (a.x, a.y, a.zle), c, th);
		}
	}
	// the handles
	const int *hs = kind == "loft" ? LOFT_HANDLES : PANEL_HANDLES;
	int nh = kind == "loft" ? 6 : kind == "panel" ? 3 : 0;
	bool fit = kind == "loft" && P.contains ("sections") && s.sec < (int)P["sections"].size () && Fitted (P, s.sec);
	for (int i = 0; i < nh; i++) {
		int h = hs[i];
		if (!Shown (h)) continue;
		if (fit && h != H_ALONG && h != H_RAISE) continue;
		Vec3 pos, A, B;
		if (!HandleAt (kind, P, s.sec, h, pos, A, B)) continue;
		ImVec2 sp;
		Vector q = V(pl.Apply (pos)) - cg;
		if (!v.Project (q, sp)) continue;
		bool hot = s.handle == h;
		float dx = sp.x - mp.x, dy = sp.y - mp.y;
		bool near = overView && dx * dx + dy * dy < ui::Px (12) * ui::Px (12);
		dl->AddCircleFilled (sp, ui::Px (hot || near ? 8 : 6), ui::Col32 (ui::ACCENT, hot ? 1.0f : 0.9f), 16);
		dl->AddCircle (sp, ui::Px (hot || near ? 10 : 8), ui::Col32 (ui::WINDOW, 0.9f), 16, 2.0f);
		// (its axis, a short line)
		Vector qa = V(pl.Apply (Vec3{ pos[0] + A[0] * 0.4, pos[1] + A[1] * 0.4, pos[2] + A[2] * 0.4 })) - cg;
		Line (v, dl, q, qa, ui::Col32 (ui::ACCENT, 0.7f), 1.5f);
		uianchor::Set ((std::string ("shape.handle.") + HANDLE_NAMES[h]).c_str (), sp.x, sp.y);
		if (near && s.handle < 0) {
			static const char *what[H_COUNT] = { "width", "height above", "height below", "round to square", "station along the spine", "raise", "span and sweep (Shift: one)", "tip chord", "root chord" };
			Label (dl, ImVec2(sp.x + ui::Px (14), sp.y - ui::Px (8)), ui::Col32 (ui::TEXT), what[h]);
		}
	}
	if (s.handle >= 0 && !s.inPanel) {
		char t[96];
		const json &L = s.live;
		if (kind == "loft" && s.sec < (int)L["sections"].size ()) {
			const json &q = L["sections"][s.sec];
			snprintf (t, sizeof (t), "%.2f x %.2f m, at %.2f m, n %.1f", Num (q, "width"), Num (q, "upper") + Num (q, "lower"), Num (q, "at"), Num (q, "exponent", 2));
		} else if (kind == "panel") {
			int k = std::max (0, std::min (s.sec, (int)L["panels"].size () - 1));
			snprintf (t, sizeof (t), "span %.2f m, sweep %.1f deg, tip %.2f m, root %.2f m", Num (L["panels"][k], "span"), Num (L["panels"][k], "sweep"), Num (L["panels"][k], "tipChord"), Num (L, "rootChord"));
		} else t[0] = 0;
		Label (dl, ImVec2(mp.x + ui::Px (18), mp.y + ui::Px (14)), ui::Col32 (ui::ACCENT), t);
	}
	if (s.placing && overView) Label (dl, ImVec2(mp.x + ui::Px (18), mp.y + ui::Px (14)), ui::Col32 (ui::ACCENT), "Click on the shape to place a node (Esc: no)");
}

bool ViewClick (const ImVec2 &mp)
{
	State &s = S();
	const vdef::Part *p = Part ();
	if (!p) return false;
	Vessel *ship = Ship ();
	View v;
	if (!ship || !v.Begin (ship)) return false;
	Vector cg = V(Cg ());
	vdef::Placement pl = vdef::PlacementOf (H().doc.def, *p);
	if (s.placing) {
		Vector hit, n;
		s.placing = false;
		if (!PickMesh (v.Eye () + cg, v.Ray (mp), hit, n) || kit::PartAt (H().doc.def, W(hit)) != s.part) { Say ("That is not on " + s.part, true); return true; }
		std::string err, id;
		vdef::VesselDef before = H().doc.def;
		id = kit::AddShapeNode (H().doc.def, Cat (), s.part, pl.Unapply (W(hit)), pl.UnapplyDir (W(n)), &err);
		if (id.empty ()) { ReplaceDef (H().doc.def, std::move (before)); Say (err, true); return true; }
		s.liveValid = false;
		Edited ();
		Say ("Placed node " + id + " on " + s.part + ": kit parts snap to it");
		return true;
	}
	// a handle under the mouse
	std::string kind = Kind ();
	const json &P = Params ();
	const int *hs = kind == "loft" ? LOFT_HANDLES : PANEL_HANDLES;
	int nh = kind == "loft" ? 6 : kind == "panel" ? 3 : 0;
	bool fit = kind == "loft" && P.contains ("sections") && s.sec < (int)P["sections"].size () && Fitted (P, s.sec);
	int best = -1;
	float bd = ui::Px (12) * ui::Px (12);
	Vec3 bpos, bA, bB;
	for (int i = 0; i < nh; i++) {
		int h = hs[i];
		if (!Shown (h) || (fit && h != H_ALONG && h != H_RAISE)) continue;
		Vec3 pos, A, B;
		ImVec2 sp;
		if (!HandleAt (kind, P, s.sec, h, pos, A, B) || !v.Project (V(pl.Apply (pos)) - cg, sp)) continue;
		float dx = sp.x - mp.x, dy = sp.y - mp.y;
		if (dx * dx + dy * dy < bd) bd = dx * dx + dy * dy, best = h, bpos = pos, bA = A, bB = B;
	}
	if (best >= 0) {
		if (H().doc.readOnly) { Say ("An example ship: duplicate it to change it", true); return true; }
		Vector q = V(pl.Apply (bpos)) - cg;
		s.handle = best, s.inPanel = false, s.mouse0 = mp;
		s.start = P;
		s.live = P, s.liveValid = true;
		if (!ScreenAxis (v, q, V(pl.ApplyDir (bA)), s.dirA, s.ppmA)) { s.handle = -1; return true; }
		s.ppmB = 0, s.dirB = ImVec2(0, 0);
		if (bB[0] != 0 || bB[1] != 0 || bB[2] != 0) ScreenAxis (v, q, V(pl.ApplyDir (bB)), s.dirB, s.ppmB);
		return true;
	}
	// a click on another section's outline (a fuselage): select it
	if (kind == "loft" && P.contains ("sections")) {
		for (int k = 0; k < (int)P["sections"].size (); k++) {
			for (int i = 0; i < 24; i++) {
				ImVec2 sp;
				if (!v.Project (V(pl.Apply (SecPoint (P["sections"][k], 2 * PI * i / 24))) - cg, sp)) continue;
				float dx = sp.x - mp.x, dy = sp.y - mp.y;
				if (dx * dx + dy * dy < ui::Px (8) * ui::Px (8)) { s.sec = k; return true; }
			}
		}
	}
	return false;
}

bool Keys ()
{
	State &s = S();
	if (!Active ()) return false;
	ImGuiIO &io = ImGui::GetIO ();
	if (io.WantTextInput) return false;
	if (ImGui::IsKeyPressed (ImGuiKey_Escape, false)) {
		if (s.placing) { s.placing = false; return true; }
		std::string p = s.part;
		Leave ();
		build::S().sel = p;
		Say ("Done shaping " + p);
		return true;
	}
	if (ImGui::IsKeyPressed (ImGuiKey_Delete, false) && Kind () == "loft") {
		json p = Params ();
		if (DeleteSection (p, s.sec)) { Apply (p); s.sec = std::max (0, s.sec - 1); }
		else Say ("An end section stays: change the end instead", true);
		return true;
	}
	return false;
}

} // namespace shapeedit
} // namespace creator
