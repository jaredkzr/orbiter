// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [4.3] Shape mode's panes for the other kinds (design 19, 7.3 and 7.4; task 4.3), beside a loft's
// (ShapePanesLoft.cpp):
// - a wing, tail or canard (panel): its planform in Side, Top and Front, the tip and root handles in Top (M4b's,
//   ShapePanes.cpp), the selected panel's dihedral from its tip in Front, the control surfaces' ends and depth in
//   Top, its airfoil at the selected panel's tip in Section (its thickness from the top);
// - a body of revolution: its profile points in Side (a drawn curve's each; else the base, the top, a two-cone's
//   break), its rings in Front and Section;
// - a fairing: its shoulder (the cylinder's length) and its tip (the nose's) in Side;
// - a plate: a corner in Top (width, length), in Side (thickness, length) and in Front (width, thickness).
// Each drawn from the live parameters (the shape made again as they change: the outlines follow a drag), each grip
// dragged on the grid's 0.1 m (Shift: free) by its move, a click moving nothing; one edit on release.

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

namespace {
	// the shape as its live parameters make it (kept while they stand)
	const shapegen::Result *Live (const std::string &kind, const json &params)
	{
		static std::string key;
		static shapegen::Result r;
		static bool ok = false;
		std::string k = kind + ":" + params.dump ();
		if (k != key) { key = k; r = shapegen::Result (); ok = shapegen::Generate (kind, params, r); }
		return ok ? &r : nullptr;
	}
	double Hand (const json &p) { return p.value ("hand", std::string ()) == "left" ? -1.0 : 1.0; }
	void Grip1 (ImDrawList *dl, Pane p, int kind, int idx, const ImVec2 &at, const Vec3 &pt, const char *anchor, bool on)
	{
		PGrips ().push_back (PGrip{ p, kind, shapeedit::S().sec, idx, false, true, at, pt });
		Grab (dl, at, on, false);
		uianchor::Set (anchor, at.x, at.y);
	}
	bool Held (int kind, int idx) { return T().drag == D_KIND && T().kindGrip == kind && T().kindIdx == idx; }
	std::string Name (Pane p, const char *what, int idx = -1)
	{
		return std::string ("shape.grip.") + NAMES[p] + "." + what + (idx >= 0 ? "." + std::to_string (idx + 1) : std::string ());
	}

	// ---- a wing --------------------------------------------------------------------------------------------

	// the selected panel's tip station (the airfoil drawn there), its chord
	void TipOf (const json &P, int sec, shapeedit::PanelStation &st)
	{
		auto ss = shapeedit::PanelStations (P);
		int k = std::clamp (sec, 0, (int)ss.size () - 2);
		st = ss[(size_t)k + 1];
	}
	void DrawWing (ImDrawList *dl, Pane p, const vdef::Placement &pl, const json &P)
	{
		shapeedit::State &s = shapeedit::S();
		double hy = Hand (P);
		auto ss = shapeedit::PanelStations (P);
		if (ss.size () < 2) return;
		int k = std::clamp (s.sec, 0, (int)ss.size () - 2);
		if (p == SECTION) {
			// the airfoil at the selected panel's tip: (along the chord, up), the leading edge on the left
			const shapeedit::PanelStation &t = ss[(size_t)k + 1];
			auto a = shapeedit::Airfoil (P, t.c);
			std::vector<P2> q;
			for (const auto &v : a) q.push_back (P2{ t.zle - v[0], v[1] });
			Filled (dl, p, Hull2 (q), ui::Col32 (ui::ACCENT, 0.08f));
			Poly (dl, p, q, ui::Col32 (ui::ACCENT), 2.0f, true);
			Dashed (dl, Scr (p, P2{ t.zle + 0.1 * t.c, 0 }), Scr (p, P2{ t.zle - 1.1 * t.c, 0 }), ui::Col32 (ui::TEXT_FAINT, 0.7f), 1.0f, ui::Px (5));
			// its thickness from the top (the thickest point)
			double xt = 0, yt = 0;
			for (const auto &v : a) if (v[1] > yt) yt = v[1], xt = v[0];
			if (yt > 0)
				Grip1 (dl, p, G_THICK, 0, Scr (p, P2{ t.zle - xt, yt }), Vec3{ t.zle - xt, yt, 0 }, Name (p, "thick").c_str (), Held (G_THICK, 0));
			char b[96];
			snprintf (b, sizeof (b), "chord %.2f m   thickness %.0f %%   %s", t.c, 100 * Num (P, "thickness", 0.1), P.value ("family", std::string ("symmetric")).c_str ());
			ImVec2 lo = Scr (p, P2{ t.zle - 0.5 * t.c, -std::max (yt, 0.05 * t.c) });
			Label (dl, ImVec2 (lo.x - ui::Px (60), lo.y + ui::Px (16)), ui::Col32 (ui::TEXT_DIM), b);
			return;
		}
		// the planform's panels (the selected one bright)
		auto loops = shapeedit::PanelLoops (P);
		for (size_t i = 0; i < loops.size (); i++) {
			std::vector<P2> q;
			for (const Vec3 &v : loops[i]) q.push_back (InPane (p, pl, v));
			bool on = (int)i == k;
			if (p == FacePane ()) Filled (dl, p, Hull2 (q), ui::Col32 (ui::ACCENT, on ? 0.14f : 0.06f)); // ([fix1] where it is face-on)
			Poly (dl, p, q, ui::Col32 (ui::ACCENT, on ? 0.95f : 0.5f), on ? 2.0f : 1.2f, true);
		}
		if (p == FRONT) {
			// the selected panel's dihedral: its tip up or down
			const shapeedit::PanelStation &t = ss[(size_t)k + 1];
			Vec3 tip{ t.x, hy * t.y, t.zle };
			Grip1 (dl, p, G_DIHEDRAL, k, Scr (p, InPane (p, pl, tip)), pl.Apply (tip), Name (p, "dihedral").c_str (), Held (G_DIHEDRAL, k));
		}
		if (p == FacePane ()) {
			// [fix1] the trailing edge (a drag out of it where there is no control surface makes one): anchors every 5 %
			for (int pct = 5; pct <= 95; pct += 5) {
				double x, zle, ch, y;
				shapeedit::SpanStation (P, pct / 100.0, x, zle, ch, y);
				ImVec2 a = Scr (p, InPane (p, pl, Vec3{ x, hy * y, zle - ch }));
				uianchor::Set ((std::string ("shape.te.") + NAMES[p] + "." + std::to_string (pct)).c_str (), a.x, a.y);
				uianchor::Set (("shape.te.face." + std::to_string (pct)).c_str (), a.x, a.y); // (tests: wherever it is face-on)
			}
		}
		if (p == FacePane () && P.contains ("controls")) { // ([fix1] was Top: a vertical fin is face-on in Side)
			// the control surfaces: filled; their inboard and outboard ends and their depth on the hinge line
			for (int c = 0; c < (int)P["controls"].size (); c++) {
				const json &cs = P["controls"][c];
				double f = Num (cs, "from", 0.1), to = Num (cs, "to", 0.9), d = Num (cs, "chord", 0.25);
				std::vector<P2> poly;
				Vec3 hinge[3];
				double sh[3] = { f, to, 0.5 * (f + to) };
				for (int j = 0; j < 3; j++) {
					double x, zle, ch, y;
					shapeedit::SpanStation (P, sh[j], x, zle, ch, y);
					hinge[j] = Vec3{ x, hy * y, zle - ch * (1 - d) };
				}
				for (int j = 0; j < 2; j++) {
					double x, zle, ch, y;
					shapeedit::SpanStation (P, sh[j], x, zle, ch, y);
					poly.push_back (InPane (p, pl, Vec3{ x, hy * y, zle - ch * (1 - d) }));
				}
				for (int j = 1; j >= 0; j--) {
					double x, zle, ch, y;
					shapeedit::SpanStation (P, sh[j], x, zle, ch, y);
					poly.push_back (InPane (p, pl, Vec3{ x, hy * y, zle - ch }));
				}
				Filled (dl, p, poly, ui::Col32 (ui::CAUTION, 0.25f));
				Poly (dl, p, poly, ui::Col32 (ui::CAUTION, 0.8f), 1.2f, true);
				Grip1 (dl, p, G_CTRL_FROM, c, Scr (p, InPane (p, pl, hinge[0])), pl.Apply (hinge[0]), Name (p, "ctrl.from", c).c_str (), Held (G_CTRL_FROM, c));
				Grip1 (dl, p, G_CTRL_TO, c, Scr (p, InPane (p, pl, hinge[1])), pl.Apply (hinge[1]), Name (p, "ctrl.to", c).c_str (), Held (G_CTRL_TO, c));
				Grip1 (dl, p, G_CTRL_DEPTH, c, Scr (p, InPane (p, pl, hinge[2])), pl.Apply (hinge[2]), Name (p, "ctrl.depth", c).c_str (), Held (G_CTRL_DEPTH, c));
			}
		}
	}

	// ---- a body of revolution, a fairing, a plate -------------------------------------------------------------

	void DrawRevolution (ImDrawList *dl, Pane p, const vdef::Placement &pl, const json &P, bool fairing)
	{
		if (p == SECTION || p == FRONT) {
			// its rings: the base's, the top's (Section: the selected profile point's, bright)
			auto pp = fairing ? std::vector<std::array<double, 2>> { { 0.0, Num (P, "diameter", 3) / 2 } } : shapeedit::ProfilePoints (P);
			int sel = std::clamp (shapeedit::S().sec, 0, (int)pp.size () - 1);
			for (size_t i = 0; i < pp.size (); i++) {
				std::vector<P2> q;
				for (int j = 0; j < 64; j++) {
					double a = 2 * PI * j / 64;
					Vec3 v{ pp[i][1] * std::cos (a), pp[i][1] * std::sin (a), pp[i][0] };
					q.push_back (p == SECTION ? P2{ v[0], v[1] } : InPane (p, pl, v));
				}
				bool on = (int)i == sel || p == FRONT;
				Poly (dl, p, q, ui::Col32 (ui::ACCENT, on ? 0.9f : 0.3f), on ? 1.8f : 1.0f, true);
			}
			return;
		}
		if (p != SIDE) return;
		if (fairing) {
			double r = Num (P, "diameter", 3) / 2, cyl = Num (P, "cylinder", 4), nose = Num (P, "nose", 4);
			Vec3 sh{ 0, r, cyl }, tip{ 0, 0, cyl + nose };
			Grip1 (dl, p, G_FAIR_CYL, 0, Scr (p, InPane (p, pl, sh)), pl.Apply (sh), Name (p, "cylinder").c_str (), Held (G_FAIR_CYL, 0));
			Grip1 (dl, p, G_FAIR_NOSE, 0, Scr (p, InPane (p, pl, tip)), pl.Apply (tip), Name (p, "nose").c_str (), Held (G_FAIR_NOSE, 0));
			return;
		}
		auto pp = shapeedit::ProfilePoints (P);
		for (size_t i = 0; i < pp.size (); i++) {
			Vec3 v{ 0, pp[i][1], pp[i][0] };
			Grip1 (dl, p, G_PROFILE, (int)i, Scr (p, InPane (p, pl, v)), pl.Apply (v), Name (p, "profile", (int)i).c_str (), Held (G_PROFILE, (int)i) || (int)i == shapeedit::S().sec);
		}
	}

	void DrawPlate (ImDrawList *dl, Pane p, const vdef::Placement &pl, const json &P)
	{
		if (p == SECTION || !P.contains ("size") || !P["size"].is_array () || P["size"].size () != 3) return;
		double W = P["size"][0].get<double> (), Ht = P["size"][1].get<double> (), L = P["size"][2].get<double> ();
		Vec3 c = p == TOP ? Vec3{ W / 2, Ht, L / 2 } : p == SIDE ? Vec3{ 0, Ht, L / 2 } : Vec3{ W / 2, Ht, 0 };
		Grip1 (dl, p, G_PLATE, (int)p, Scr (p, InPane (p, pl, c)), pl.Apply (c), Name (p, "corner").c_str (), Held (G_PLATE, (int)p));
	}
}

// =======================================================================

void DrawKind (ImDrawList *dl, Pane p, const vdef::Placement &pl, const vdef::Part &sp)
{
	std::string kind = shapeedit::Kind ();
	const json &P = shapeedit::Params ();
	// the shape as it stands (live: it follows a drag), its pieces' outlines in the pane
	const shapegen::Result *r = Live (kind, P);
	const std::vector<std::vector<Vec3>> &hulls = r ? r->hulls : sp.hulls;
	if (!(kind == "panel" && p == SECTION))
		for (const auto &hl : hulls) {
			std::vector<P2> q;
			for (const Vec3 &v : hl) q.push_back (InPane (p, pl, v));
			std::vector<P2> h = Hull2 (q);
			Filled (dl, p, h, ui::Col32 (ui::ACCENT, 0.06f));
			Poly (dl, p, h, ui::Col32 (ui::ACCENT, 0.35f), 1.0f, true);
		}
	if (kind == "panel") DrawWing (dl, p, pl, P);
	else if (kind == "revolution") DrawRevolution (dl, p, pl, P, false);
	else if (kind == "fairing") DrawRevolution (dl, p, pl, P, true);
	else if (kind == "plate") DrawPlate (dl, p, pl, P);
}

bool KindBox (Pane p, double b[4])
{
	std::string kind = shapeedit::Kind ();
	const json &P = shapeedit::Params ();
	const vdef::Part *sp = Shaped ();
	if (!sp) return false;
	vdef::Placement pl = vdef::PlacementOf (H().doc.def, *sp);
	auto grow = [&](const P2 &q) { b[0] = std::min (b[0], q[0]), b[1] = std::min (b[1], q[1]), b[2] = std::max (b[2], q[0]), b[3] = std::max (b[3], q[1]); };
	if (kind == "panel" && p == SECTION) {
		shapeedit::PanelStation t;
		TipOf (P, shapeedit::S().sec, t);
		for (const auto &v : shapeedit::Airfoil (P, t.c)) grow (P2{ t.zle - v[0], v[1] });
		return b[0] <= b[2];
	}
	const shapegen::Result *r = Live (kind, P);
	if (!r) return false;
	for (const auto &hl : r->hulls) for (const Vec3 &v : hl) grow (InPane (p, pl, v));
	return b[0] <= b[2];
}

std::string KindTitle ()
{
	std::string kind = shapeedit::Kind ();
	const json &P = shapeedit::Params ();
	if (kind == "panel") {
		auto ss = shapeedit::PanelStations (P);
		if (ss.size () < 2) return "";
		int k = std::clamp (shapeedit::S().sec, 0, (int)ss.size () - 2);
		return "AIRFOIL   \xc2\xb7   panel " + std::to_string (k + 1) + "'s tip, " + Fmt ("%.2f m", ss[(size_t)k + 1].x) + " out";
	}
	if (kind == "revolution") return "SECTION   \xc2\xb7   its rings";
	return "";
}

Pane FacePane ()
{
	// (a panel's face: its frame's y, its thickness; Side looks along x, Top along y)
	const vdef::Part *sp = Shaped ();
	if (!sp) return TOP;
	Vec3 n = vdef::PlacementOf (H().doc.def, *sp).ApplyDir (Vec3{ 0, 1, 0 });
	return std::fabs (n[0]) > std::fabs (n[1]) ? SIDE : TOP;
}

namespace {
	// a grip's kind for the pure drag (ShapeOps' KindGrip)
	int KG (int g)
	{
		switch (g) {
		case G_DIHEDRAL: return shapeedit::KG_DIHEDRAL;
		case G_THICK: return shapeedit::KG_THICK;
		case G_CTRL_FROM: return shapeedit::KG_CTRL_FROM;
		case G_CTRL_TO: return shapeedit::KG_CTRL_TO;
		case G_CTRL_DEPTH: return shapeedit::KG_CTRL_DEPTH;
		case G_CTRL_NEW: return shapeedit::KG_CTRL_NEW;
		case G_PROFILE: return shapeedit::KG_PROFILE;
		case G_FAIR_CYL: return shapeedit::KG_FAIR_CYL;
		case G_FAIR_NOSE: return shapeedit::KG_FAIR_NOSE;
		default: return shapeedit::KG_PLATE;
		}
	}
	// [fix1] a press on a wing's trailing edge, where it has no control surface (its face-on pane): the edge's point
	bool OnTrailingEdge (Pane p, const ImVec2 &mp, Vec3 &at)
	{
		const json &P = shapeedit::Params ();
		const vdef::Part *sp = Shaped ();
		if (!sp || shapeedit::Kind () != "panel" || p != FacePane ()) return false;
		vdef::Placement pl = vdef::PlacementOf (H().doc.def, *sp);
		double hy = Hand (P), best = ui::Px (8), share = -1;
		Vec3 pt{};
		for (int i = 0; i <= 200; i++) {
			double x, zle, ch, y;
			shapeedit::SpanStation (P, i / 200.0, x, zle, ch, y);
			Vec3 v{ x, hy * y, zle - ch };
			ImVec2 a = Scr (p, InPane (p, pl, v));
			double d = std::hypot (a.x - mp.x, a.y - mp.y);
			if (d < best) best = d, share = i / 200.0, pt = v;
		}
		if (share < 0) return false;
		if (P.contains ("controls"))
			for (const json &c : P["controls"]) if (share >= Num (c, "from") - 0.005 && share <= Num (c, "to") + 0.005) return false;
		at = pl.Apply (pt);
		return true;
	}
}

bool KindClick (Pane p, const ImVec2 &mp)
{
	const PGrip *hit = nullptr;
	float bd = ui::Px (10) * ui::Px (10);
	for (const PGrip &g : PGrips ()) {
		if (g.pane != p || g.kind < G_DIHEDRAL) continue;
		float dx = g.at.x - mp.x, dy = g.at.y - mp.y;
		if (dx * dx + dy * dy < bd) bd = dx * dx + dy * dy, hit = &g;
	}
	Vec3 te;
	bool edge = !hit && OnTrailingEdge (p, mp, te);
	if (!hit && !edge) return false;
	if (H().doc.readOnly) { H().status = "An example ship: duplicate it to change it", H().statusError = true, H().statusT = 0; return true; }
	State &t = T();
	Begin (D_KIND, p, mp);
	if (edge) { t.kindGrip = G_CTRL_NEW, t.kindIdx = 0, t.grip = te; return true; } // ([fix1] a control surface dragged out of it)
	t.kindGrip = hit->kind, t.kindIdx = hit->idx, t.grip = hit->pt;
	if (hit->kind == G_PROFILE || hit->kind == G_DIHEDRAL) shapeedit::S().sec = hit->idx;
	return true;
}

void KDrag ()
{
	State &t = T();
	shapeedit::State &s = shapeedit::S();
	if (t.drag != D_KIND) return;
	ImGuiIO &io = ImGui::GetIO ();
	if (!io.MouseDown[0]) {
		if (s.live != s.start) shapeedit::Apply (s.live);
		t.drag = D_NONE, s.dragging = false, t.said.clear ();
		return;
	}
	if (!Moved ()) return; // (a click moves nothing)
	const vdef::Part *sp = Shaped ();
	if (!sp) { t.drag = D_NONE, s.dragging = false; return; }
	vdef::Placement pl = vdef::PlacementOf (H().doc.def, *sp);
	// the grip where the drag began and where the mouse has it now, in the part's frame (Section: the airfoil's own);
	// the parameter it sets, snapped in its own unit (ShapeOps' DragGrip)
	double da, db;
	Delta (t.dragPane, da, db);
	int ia, ib;
	Axes (t.dragPane, ia, ib);
	Vec3 w = t.grip;
	w[ia] += da, w[ib] += db;
	shapeedit::GripMove m;
	m.grip = KG (t.kindGrip), m.idx = t.kindIdx, m.sec = s.sec;
	Vec3 g0 = t.dragPane == SECTION ? t.grip : pl.Unapply (t.grip), g1 = t.dragPane == SECTION ? w : pl.Unapply (w);
	m.g0 = { g0[0], g0[1], g0[2] }, m.g1 = { g1[0], g1[1], g1[2] };
	m.snap = s.grid && !io.KeyShift;
	json P = s.start;
	if (shapeedit::DragGrip (P, shapeedit::Kind (), m, &t.said)) s.live = P, s.liveValid = true;
}

} // namespace in
} // namespace panes
} // namespace creator
