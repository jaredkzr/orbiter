// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shapeops19] Shape mode's panes: a points loft's editing (moved from ShapePanes.cpp): the points in Section (pick,
// Shift, Box, scale, Add point, Smooth/sharp), the silhouettes and stations in Side and Top, their drags and ruler.

#include "ShapePanesInt.h"
#include "ShapeGen.h"
#include "Viewport.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>

namespace creator {
namespace panes {
namespace in {

	std::vector<int> Selection ()
	{
		std::vector<int> v;
		for (const json &k : shapeedit::S().selPoints) if (k.is_number_integer ()) v.push_back (k.get<int> ());
		return v;
	}
	bool Selected (int k) { for (int j : Selection ()) if (j == k) return true; return false; }
	double SharpOf (const json &a)
	{
		if (!a.is_object () || !a.contains ("sharp")) return 0;
		return a["sharp"].is_boolean () ? (a["sharp"].get<bool> () ? 1 : 0) : a["sharp"].is_number () ? a["sharp"].get<double> () : 0;
	}

	// [shapeops19] Section: the selected section's points (and their mirror images) as grips; the selection's box
	void PointGrips (ImDrawList *dl, const vdef::Placement &)
	{
		shapeedit::State &s = shapeedit::S();
		const json &P = shapeedit::Params ();
		if (s.sec < 0 || s.sec >= (int)P["sections"].size () || shapeedit::FittedSection (P, s.sec)) return;
		const json &sec = P["sections"][s.sec];
		bool mirror = !(P.contains ("mirror") && P["mirror"].is_boolean () && !P["mirror"].get<bool> ());
		double ra = Num (sec, "raise");
		int n = (int)sec["points"].size ();
		double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
		for (int k = 0; k < n; k++) {
			const json &a = sec["points"][k];
			double x = Num (a, "x"), y = Num (a, "y") + ra;
			bool on = Selected (k), sharp = SharpOf (a) >= 0.5;
			for (int m = 0; m < (mirror && x > 1e-9 ? 2 : 1); m++) {
				PGrip g{ SECTION, G_POINT, s.sec, k, m == 1, true, Scr (SECTION, P2{ m ? -x : x, y }), Vec3{ m ? -x : x, y, Num (sec, "at") } };
				PGrips ().push_back (g);
				Grab (dl, g.at, on, sharp, m ? 0.55f : 1.0f);
				std::string id = "shape.point." + std::to_string (k + 1) + (m ? "m" : "");
				uianchor::Set (id.c_str (), g.at.x, g.at.y);
			}
			if (on) x0 = std::min (x0, x), x1 = std::max (x1, x), y0 = std::min (y0, y), y1 = std::max (y1, y);
		}
		// two points or more: their box, with corner grips to scale them
		if (Selection ().size () >= 2 && x1 > x0 - 1e-9 && y1 > y0 - 1e-9) {
			ImVec2 a = Scr (SECTION, P2{ x1, y1 }), b = Scr (SECTION, P2{ x0, y0 });
			float px = ui::Px (8);
			ImVec2 lo (std::min (a.x, b.x) - px, std::min (a.y, b.y) - px), hi (std::max (a.x, b.x) + px, std::max (a.y, b.y) + px);
			Dashed (dl, lo, ImVec2 (hi.x, lo.y), ui::Col32 (ui::ACCENT, 0.7f), 1.0f, ui::Px (4));
			Dashed (dl, ImVec2 (hi.x, lo.y), hi, ui::Col32 (ui::ACCENT, 0.7f), 1.0f, ui::Px (4));
			Dashed (dl, hi, ImVec2 (lo.x, hi.y), ui::Col32 (ui::ACCENT, 0.7f), 1.0f, ui::Px (4));
			Dashed (dl, ImVec2 (lo.x, hi.y), lo, ui::Col32 (ui::ACCENT, 0.7f), 1.0f, ui::Px (4));
			ImVec2 cs[4] = { lo, ImVec2 (hi.x, lo.y), hi, ImVec2 (lo.x, hi.y) };
			for (int i = 0; i < 4; i++) {
				dl->AddRectFilled (ImVec2 (cs[i].x - ui::Px (4), cs[i].y - ui::Px (4)), ImVec2 (cs[i].x + ui::Px (4), cs[i].y + ui::Px (4)), ui::Col32 (ui::ACCENT));
				PGrips ().push_back (PGrip{ SECTION, G_CORNER, s.sec, i, false, true, cs[i], Vec3{} });
				uianchor::Set (("shape.corner." + std::to_string (i + 1)).c_str (), cs[i].x, cs[i].y);
			}
			State &t = T();
			if (t.drag != D_SCALE) t.scx = 0.5 * (x0 + x1), t.scy = 0.5 * (y0 + y1), t.shx = std::max (0.005, 0.5 * (x1 - x0)), t.shy = std::max (0.005, 0.5 * (y1 - y0));
		}
	}

	// [shapeops19] Side and Top: each section's silhouette points (Side: its top and bottom; Top: its widest)
	void SilGrips (ImDrawList *dl, Pane p, const vdef::Placement &pl)
	{
		shapeedit::State &s = shapeedit::S();
		const json &P = shapeedit::Params ();
		bool mirror = !(P.contains ("mirror") && P["mirror"].is_boolean () && !P["mirror"].get<bool> ());
		for (int k = 0; k < (int)P["sections"].size (); k++) {
			if (shapeedit::FittedSection (P, k)) continue;
			const json &sec = P["sections"][k];
			double ra = Num (sec, "raise"), z = Num (sec, "at");
			const json *hi = nullptr, *lo = nullptr;
			for (const json &a : sec["points"]) {
				double v = Num (a, p == SIDE ? "y" : "x");
				if (!hi || v > Num (*hi, p == SIDE ? "y" : "x")) hi = &a;
				if (!lo || v < Num (*lo, p == SIDE ? "y" : "x")) lo = &a;
			}
			if (!hi) continue;
			for (int u = 0; u < 2; u++) {
				const json &a = u == 0 ? *hi : *lo;
				Vec3 q{ Num (a, "x"), Num (a, "y") + ra, z };
				if (p == TOP && u == 1 && mirror) q = Vec3{ -Num (*hi, "x"), Num (*hi, "y") + ra, z }; // (the mirror image of the widest)
				if (p == SIDE) q[0] = 0;
				Vec3 w = pl.Apply (q);
				PGrip g{ p, G_SIL, k, 0, false, u == 0, Scr (p, InPane (p, pl, q)), w };
				PGrips ().push_back (g);
				bool on = k == s.sec;
				Grab (dl, g.at, on && T().drag == D_SIL && T().dragSec == k && T().dragUp == (u == 0), false, on ? 1.0f : 0.6f);
				uianchor::Set (("shape.sil." + std::string (NAMES[p]) + "." + (p == SIDE ? (u == 0 ? "top" : "bottom") : (u == 0 ? "wide" : "wide2")) + "." + std::to_string (k + 1)).c_str (), g.at.x, g.at.y);
			}
		}
	}

	// a point put on the section's outline where it was clicked (Add point); false: not near it
	bool AddPointAt (const ImVec2 &mp)
	{
		shapeedit::State &s = shapeedit::S();
		json P = shapeedit::Params ();
		const json &sec = P["sections"][s.sec];
		int n = (int)sec["points"].size ();
		bool mirror = Mirrored (P);
		int spans = mirror ? n - 1 : n, per = 16;
		auto o = shapegen::Outline (sec, mirror, spans * per);
		double a, b;
		T().o[SECTION].ToWorld (mp, a, b);
		if (mirror) a = std::fabs (a);
		int best = -1;
		double bd = 1e30;
		for (int i = 0; i < std::min ((int)o.size (), spans * per); i++) {
			double d = std::hypot (o[(size_t)i][0] - a, o[(size_t)i][1] - b);
			if (d < bd) bd = d, best = i;
		}
		if (best < 0 || bd * T().o[SECTION].ppm > ui::Px (10)) return false;
		int span = best / per, q = best % per;
		if (!shapeedit::InsertPoint (P, span, std::max (q, 1) / (double)per)) { H().status = "No point put there", H().statusError = true, H().statusT = 0; return true; }
		s.selPoints = json::array ({ span + 1 });
		shapeedit::Apply (P);
		return true;
	}
	// a click on a points loft's grip (or, with the tools, on the section): a drag begun, a point added or made sharp,
	// a box begun. False: not taken (the section picks as before)
	bool PointClick (Pane p, const ImVec2 &mp)
	{
		shapeedit::State &s = shapeedit::S();
		State &t = T();
		const PGrip *hit = nullptr;
		float bd = ui::Px (10) * ui::Px (10);
		for (const PGrip &g : PGrips ()) {
			if (g.pane != p) continue;
			float dx = g.at.x - mp.x, dy = g.at.y - mp.y;
			if (dx * dx + dy * dy < bd) bd = dx * dx + dy * dy, hit = &g;
		}
		bool shift = ImGui::GetIO ().KeyShift;
		if (H().doc.readOnly && (hit || (p == SECTION && s.tool != shapeedit::T_SELECT))) { H().status = "An example ship: duplicate it to change it", H().statusError = true, H().statusT = 0; return true; }
		if (p == SECTION) {
			if (hit && hit->kind == G_CORNER) { Begin (D_SCALE, p, mp); t.dragSec = s.sec, t.dragIdx = hit->idx; return true; }
			if (hit && hit->kind == G_POINT) {
				if (s.tool == shapeedit::T_SHARP) {
					json P = shapeedit::Params ();
					if (shapeedit::ToggleSharp (P, hit->idx)) shapeedit::Apply (P);
					else H().status = "Not done: the outline would cross itself", H().statusError = true, H().statusT = 0;
					return true;
				}
				if (shift) { // (Shift: in or out of the selection)
					json sel = json::array ();
					bool was = Selected (hit->idx);
					for (int k : Selection ()) if (k != hit->idx) sel.push_back (k);
					if (!was) sel.push_back (hit->idx);
					s.selPoints = sel;
					return true;
				}
				if (!Selected (hit->idx)) s.selPoints = json::array ({ hit->idx });
				Begin (D_POINT, p, mp);
				t.dragSec = s.sec, t.dragIdx = hit->idx, t.dragMirror = hit->mirror, t.grip = hit->pt, t.moved = Selection ();
				return true;
			}
			if (s.tool == shapeedit::T_ADD) return AddPointAt (mp) || true;
			if (s.tool == shapeedit::T_BOX) { t.drag = D_BOX, t.dragPane = p, t.box0 = t.box1 = mp, t.armed = false; s.dragging = true; return true; }
			if (!shift) s.selPoints = json::array ();
			return false;
		}
		if (!hit) return false;
		if (hit->kind == G_SIL) {
			if (s.sec != hit->sec) s.selPoints = json::array ();
			s.sec = hit->sec;
			Begin (D_SIL, p, mp);
			t.dragSec = hit->sec, t.dragUp = hit->up, t.grip = hit->pt, t.dragView = p == SIDE ? shapeedit::SIL_SIDE : shapeedit::SIL_TOP;
			return true;
		}
		if (hit->kind == G_STATION) {
			if (s.sec != hit->sec) s.selPoints = json::array ();
			s.sec = hit->sec;
			Begin (D_STATION, p, mp);
			t.dragSec = hit->sec, t.grip = hit->pt;
			return true;
		}
		return false;
	}

	// a points loft's drag: the live parameters follow (every pane draws them); one edit on release
	void PDrag ()
	{
		shapeedit::State &s = shapeedit::S();
		State &t = T();
		if (t.drag == D_NONE || t.drag == D_KIND) return; // ([4.3] the other kinds': KDrag)
		ImGuiIO &io = ImGui::GetIO ();
		ImVec2 mp = io.MousePos;
		const vdef::Part *sp = Shaped ();
		if (!sp || !s.start.contains ("sections") || t.dragSec >= (int)s.start["sections"].size ()) { t.drag = D_NONE, s.dragging = false; return; }
		vdef::Placement pl = vdef::PlacementOf (H().doc.def, *sp);
		if (!io.MouseDown[0]) {
			// let go: one edit (the box: its points selected)
			if (t.drag == D_BOX) {
				ImVec2 lo (std::min (t.box0.x, t.box1.x), std::min (t.box0.y, t.box1.y)), hi (std::max (t.box0.x, t.box1.x), std::max (t.box0.y, t.box1.y));
				json sel = io.KeyShift ? s.selPoints : json::array ();
				for (const PGrip &g : PGrips ())
					if (g.kind == G_POINT && g.at.x >= lo.x && g.at.x <= hi.x && g.at.y >= lo.y && g.at.y <= hi.y) { // ([fix1] the picked ones too)
						bool have = false;
						for (const json &k : sel) have |= k == g.idx;
						if (!have) sel.push_back (g.idx);
					}
				s.selPoints = sel;
			} else if (s.live != s.start) shapeedit::Apply (s.live);
			t.drag = D_NONE, s.dragging = false, t.said.clear ();
			return;
		}
		if (t.drag != D_BOX && !Moved ()) return; // ([4.3] a press moves nothing until the mouse moves)
		const json &S0 = s.start["sections"][t.dragSec];
		double ra = Num (S0, "raise");
		char b[160];
		b[0] = 0;
		switch (t.drag) {
		case D_POINT: {
			double da, db;
			Delta (SECTION, da, db);
			if (t.dragMirror) da = -da;
			double dx = Snap (da), dy = Snap (db);   // ([4.3] the move on the grid, not the point: a point off it stays off it)
			json q = s.start;
			bool ok = true;
			for (int k : t.moved) {
				if (k < 0 || k >= (int)S0["points"].size ()) continue;
				const json &a0 = S0["points"][k];
				ok = ok && shapeedit::MovePoint (q, t.dragSec, k, Num (a0, "x") + dx, Num (a0, "y") + dy, shapeedit::SoftRadius ());
			}
			if (ok) s.live = q, s.liveValid = true;
			const json &g1 = s.live["sections"][t.dragSec]["points"][t.dragIdx];
			snprintf (b, sizeof (b), "across %.2f  up %.2f m   (%+.2f, %+.2f)%s%s", Num (g1, "x"), Num (g1, "y") + ra, dx, dy,
				t.moved.size () > 1 ? "   all picked" : "", ok ? "" : "   the outline would cross: kept");
			break;
		}
		case D_SIL: {
			double da, db;
			Delta (t.dragPane, da, db);
			int ia, ib;
			Axes (t.dragPane, ia, ib);
			Vec3 w = t.grip;
			w[ib] += db;
			Vec3 q3 = pl.Unapply (w), g3 = pl.Unapply (t.grip);
			int c = t.dragView == shapeedit::SIL_SIDE ? 1 : 0;
			double value = g3[c] + Snap (q3[c] - g3[c]);   // ([4.3] the move on the grid)
			bool mirror = Mirrored (s.start);
			if (t.dragView == shapeedit::SIL_SIDE) value = t.dragUp ? std::max (value, ra + 0.01) : std::min (value, ra - 0.01);
			else if (!mirror) value = t.dragUp ? std::max (value, 0.01) : std::min (value, -0.01);
			json q = s.start;
			if (shapeedit::MoveSilhouette (q, t.dragView, t.dragSec, value, shapeedit::SoftRadius ())) s.live = q, s.liveValid = true;
			double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
			for (const json &pt : s.live["sections"][t.dragSec]["points"]) x0 = std::min (x0, Num (pt, "x")), x1 = std::max (x1, Num (pt, "x")), y0 = std::min (y0, Num (pt, "y")), y1 = std::max (y1, Num (pt, "y"));
			if (t.dragView == shapeedit::SIL_SIDE) snprintf (b, sizeof (b), "%s %.2f m   height %.2f m", t.dragUp ? "top" : "bottom", value, y1 - y0);
			else snprintf (b, sizeof (b), "half-width %.2f m   width %.2f m", std::fabs (value), mirror ? 2 * x1 : x1 - x0);
			break;
		}
		case D_STATION: {
			double da, db;
			Delta (t.dragPane, da, db);
			int ia, ib;
			Axes (t.dragPane, ia, ib);
			Vec3 w = t.grip;
			w[ia] += da;
			double z0 = pl.Unapply (t.grip)[2], z = z0 + Snap (pl.Unapply (w)[2] - z0);   // ([4.3] the move on the grid)
			json q = s.start;
			if (shapeedit::MoveStation (q, t.dragSec, z)) s.live = q, s.liveValid = true;
			snprintf (b, sizeof (b), "station %.2f m", Num (s.live["sections"][t.dragSec], "at"));
			break;
		}
		case D_BOX: t.box1 = mp; break;
		case D_SCALE: {
			double a, y;
			t.o[SECTION].ToWorld (mp, a, y);
			double sx = std::max (0.05, std::fabs (a - t.scx) / t.shx), sy = std::max (0.05, std::fabs (y - t.scy) / t.shy);
			if (io.KeyShift) sx = sy = std::max (sx, sy);   // (Shift: in proportion)
			json q = s.start;
			if (shapeedit::ScalePoints (q, t.dragSec, Selection (), sx, sy)) s.live = q, s.liveValid = true;
			snprintf (b, sizeof (b), "scale %.2f x %.2f", sx, sy);
			break;
		}
		}
		t.said = b;
	}

	// [shapeops19] the ruler of a points loft's drag (what it reads; soft select's reach), and the box being drawn
	void PReadout (ImDrawList *dl, const ImVec2 &mp)
	{
		State &t = T();
		if (t.drag == D_BOX) {
			dl->AddRectFilled (t.box0, t.box1, ui::Col32 (ui::ACCENT, 0.08f));
			dl->AddRect (t.box0, t.box1, ui::Col32 (ui::ACCENT, 0.8f), 0, 0, 1.2f);
			return;
		}
		if (t.drag == D_NONE || t.said.empty ()) return;
		std::string w = t.said;
		double R = shapeedit::SoftRadius ();
		if ((t.drag == D_POINT || t.drag == D_SIL) && R > 0) { char b[48]; snprintf (b, sizeof (b), "   soft %.1f m", R); w += b; }
		ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL);
		Label (dl, ImVec2 (mp.x + ui::Px (18), mp.y + ui::Px (14)), ui::Col32 (ui::ACCENT), w.c_str ());
		ui::PopFont ();
	}

} // namespace in
} // namespace panes
} // namespace creator
