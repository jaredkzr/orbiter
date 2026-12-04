// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [build] Creator mode: the Build workbench (Build.h) - its state, the
// actions on the kit model, the part in hand and where it would go, the
// marks in the 3D view (free nodes, the selected part, the part in hand's
// ghost), clicks in the view and the keys.
// =======================================================================

#include "Build.h"
#include "ShapeEdit.h" // [shape-edit]
#include "GuideModel.h" // [r19] (a spaceplane)
#include "KitSession.h"
#include "Viewport.h"
#include "Vessel.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

namespace creator {
namespace build {

void ReleasePictures (); // (BuildUI.cpp)

namespace {
	float SnapRadius () { return ui::Px (64); } // [r19] the snap's reach (64 px at 1080 lines; design 19, 6.3)
	Vector V (const Vec3 &a) { return Vector (a[0], a[1], a[2]); }
	Vec3 W (const Vector &a) { return Vec3{ a.x, a.y, a.z }; }
	const kit::Catalogue &Cat () { return kit::Installed (); }
	void Say (const std::string &s, bool error = false)
	{
		Hangar &h = H();
		h.status = s, h.statusError = error, h.statusT = 0;
		S().hint = s;
	}

	// the ghost of the part in hand where it would go (made on a copy, kept while the place is the same)
	struct Ghost {
		std::string key;
		vdef::VesselDef def;
		std::vector<std::string> ids;
		bool ok = false;
	};
	Ghost &G () { static Ghost g; return g; }
	// [r19] the symmetry used where a part would go: a Mirror set by itself (a wing or tail shape, design 19, 6.4)
	// only off the centre plane (|x| > 0.05 m); else what is chosen
	int EffSym (const kit::Attach &at)
	{
		State &s = S();
		if (!(s.symAuto && s.sym == 1)) return s.sym;
		const vdef::VesselDef &d = H().doc.def;
		double x = 0;
		if (const vdef::Part *hp = d.FindPart (at.parent)) {
			vdef::Placement pl = vdef::PlacementOf (d, *hp);
			if (at.mode == kit::Attach::SURFACE) x = pl.Apply (at.pos)[0];
			else if (at.mode == kit::Attach::NODE)
				for (const vdef::Node &nd : vdef::DataOf (d, *hp).nodes) if (nd.id == at.parentNode) x = pl.Apply (nd.pos)[0];
		}
		const kit::Type *t = Cat ().Find (s.hand.type);
		return t && kit::MirrorsByDefault (*t, x) ? 1 : 0;
	}

	std::string KeyOf (const kit::Attach &a)
	{
		char b[512];
		snprintf (b, sizeof(b), "%d|%s|%s|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.1f|%s|%s|%s|%d|%zu", (int)a.mode, a.parent.c_str(), a.parentNode.c_str(),
			a.pos[0], a.pos[1], a.pos[2], a.normal[0], a.normal[1], a.normal[2], a.roll, S().hand.type.c_str(), S().hand.size.c_str(),
			S().hand.look.c_str(), EffSym (a), H().doc.Text ().size ());
		return b;
	}

	// a part's hulls as lines (the view: design frame minus the CG): each hull's rings of equal z
	// joined at their extremes; a hull with no rings, its box
	void HullWire (const View &v, ImDrawList *dl, const vdef::VesselDef &d, const vdef::Part &p, const Vector &cg, ImU32 col, float th)
	{
		const vdef::Part &src = vdef::DataOf (d, p);
		vdef::Placement pl = vdef::PlacementOf (d, p);
		auto L = [&](const Vec3 &q) { return V(pl.Apply (q)) - cg; };
		for (const auto &h : src.hulls) {
			std::map<long, std::vector<Vec3>> levels;
			for (const Vec3 &q : h) levels[std::lround (q[2] * 50)].push_back (q);
			bool rings = h.size () >= 6 && levels.size () * 3 <= h.size ();
			if (!rings) {
				Vec3 lo = h[0], hi = h[0];
				for (const Vec3 &q : h) for (int i = 0; i < 3; i++) { lo[i] = std::min (lo[i], q[i]); hi[i] = std::max (hi[i], q[i]); }
				for (int e = 0; e < 12; e++) {
					int a = e < 4 ? e : e < 8 ? e - 4 : e - 8;
					Vec3 p0, p1;
					if (e < 8) { // (the bottom and top squares)
						double z = e < 4 ? lo[2] : hi[2];
						Vec3 c[4] = { { lo[0], lo[1], z }, { hi[0], lo[1], z }, { hi[0], hi[1], z }, { lo[0], hi[1], z } };
						p0 = c[a], p1 = c[(a + 1) % 4];
					} else {
						Vec3 c[4] = { { lo[0], lo[1], 0 }, { hi[0], lo[1], 0 }, { hi[0], hi[1], 0 }, { lo[0], hi[1], 0 } };
						p0 = c[a], p1 = c[a]; p0[2] = lo[2], p1[2] = hi[2];
					}
					Line (v, dl, L(p0), L(p1), col, th);
				}
				continue;
			}
			std::vector<std::array<Vec3, 4>> ext;
			for (auto &lv : levels) {
				auto &pts = lv.second;
				if (pts.size () < 3) continue;
				double cx = 0, cy = 0;
				for (const Vec3 &q : pts) cx += q[0], cy += q[1];
				cx /= pts.size (), cy /= pts.size ();
				std::sort (pts.begin (), pts.end (), [&](const Vec3 &a, const Vec3 &b) { return std::atan2 (a[1] - cy, a[0] - cx) < std::atan2 (b[1] - cy, b[0] - cx); });
				for (size_t i = 0; i < pts.size (); i++) Line (v, dl, L(pts[i]), L(pts[(i + 1) % pts.size ()]), col, th);
				std::array<Vec3, 4> x{ pts[0], pts[0], pts[0], pts[0] };
				for (const Vec3 &q : pts) {
					if (q[0] > x[0][0]) x[0] = q;
					if (q[0] < x[1][0]) x[1] = q;
					if (q[1] > x[2][1]) x[2] = q;
					if (q[1] < x[3][1]) x[3] = q;
				}
				ext.push_back (x);
			}
			for (size_t i = 1; i < ext.size (); i++) for (int k = 0; k < 4; k++) Line (v, dl, L(ext[i - 1][k]), L(ext[i][k]), col, th);
		}
	}

	// a part's box in its frame (its hulls; none: about its cg)
	void PartBox (const vdef::VesselDef &d, const vdef::Part &p, Vec3 &lo, Vec3 &hi)
	{
		const vdef::Part &src = vdef::DataOf (d, p);
		lo = { 1e30, 1e30, 1e30 }, hi = { -1e30, -1e30, -1e30 };
		for (const auto &h : src.hulls) for (const Vec3 &q : h) for (int i = 0; i < 3; i++) { lo[i] = std::min (lo[i], q[i]); hi[i] = std::max (hi[i], q[i]); }
		if (lo[0] > hi[0]) { Vec3 c = src.cg.value_or (Vec3{ 0, 0, 0 }); lo = { c[0] - 0.5, c[1] - 0.5, c[2] - 0.5 }, hi = { c[0] + 0.5, c[1] + 0.5, c[2] + 0.5 }; }
	}

	PlaceInfo placeInfo; // [r19] (last frame's)

	// [r19] the free nodes the part in hand fits (its nodes' kinds; a part that mounts on a surface: mount
	// nodes only - [r19] (task 5.2) a canopy or nacelle none: it sticks where it is dropped; a hollow part: where
	// it may share)
	std::vector<kit::FreeNode> FittingNodes (const kit::Type &t, const nlohmann::ordered_json &e)
	{
		std::vector<kit::FreeNode> out;
		if (!e.contains ("nodes")) return out;
		const bool surface = kit::SurfaceMounted (t, e);
		if (surface && kit::ShapeKind (t) == "loft") return out;
		for (const kit::FreeNode &f : kit::FreeNodes (H().doc.def, Cat (), true)) {
			if (!kit::NodeAccepts (f, kit::IsHollow (t))) continue; // [flights] (a hollow part and the part inside it share a node)
			bool fits = false;
			for (const auto &n : e["nodes"]) { // [impl15] (a node without a kind, or not an object: a stack node)
				std::string k = n.is_object () && n.contains ("kind") && n["kind"].is_string () ? n["kind"].get<std::string> () : std::string ("stack");
				if (kit::NodesFit (k, f.kind)) fits = true;
			}
			if (!fits || (surface && f.kind != "mount")) continue;
			out.push_back (f);
		}
		return out;
	}

	// [accfixD] (M4) a part held as one (Single; a Mirror by itself is Single on the centre plane) dropped near the ship's centre
	// plane snaps onto it: the hull's point at x = 0 on the side the hit faces (its normal turned into the centre plane), when
	// that point is on the same part, within the snap's reach of the mouse on the screen (design 19, 6.3: 64 px), and its
	// surface faces within 70 deg of the hit's. A click on the top or bottom edge in a side view hits the shoulder beside the
	// ridge or the keel: the tester's single fin at x 1.5 m rolled 60 deg, the nose gear at x 1.8 m turned 33 deg, the
	// decoupler under the orbiter 43 deg round
	// [accfixD] fix 1 the part in hand is a tail (its template a tail's: the Airframe "tail" set, or the plain panel's "tail" starter)
	bool TailInHand ()
	{
		const State &s = S();
		const kit::Type *t = Cat ().Find (s.hand.type);
		if (!t || kit::ShapeKind (*t) != "panel" || t->sizes.empty ()) return false;
		const std::string size = s.hand.size.empty () ? t->sizes.front ().id : s.hand.size;
		const kit::Type *st = kit::StarterType (Cat (), "panel", size);
		return (st && st->category == "Airframe" ? st->id : size) == "tail";
	}

	bool CentreSnap (const View &v, const Vector &cg, const ImVec2 &mp, const vdef::VesselDef &d, Vector &hit, Vector &nn)
	{
		const State &s = S();
		// ([fix 1] held as one by choice; Mirror by itself only for a tail - a low wing, canard or nacelle clicked on a flank is
		// meant as a pair, and the snap turned it into one centre panel)
		if (!(s.sym == 0 || (s.symAuto && s.sym == 1 && TailInHand ()))) return false;
		if (std::fabs (hit.x) < 1e-4) return false;
		Vector c (0, nn.y, nn.z);
		if (c.length () < 0.3) return false; // (a side facing sideways: not by the centre plane)
		c = c.unit ();
		Vector h2, n2;
		bool got = false;
		for (double x : { 0.0, 1e-4, -1e-4 }) // (the centre line may run along the mesh's seam: just beside it)
			if (!got && PickMesh (Vector (x, hit.y, hit.z) + c * 1e3, -c, h2, n2)) got = true;
		if (!got || std::fabs (h2.x) > 0.01 || dotp (n2, nn) < 0.342) return false;
		h2.x = 0, n2.x = 0; // (on the centre plane of a ship made symmetric: its surface faces along it - the mesh's facet beside the
		n2 = n2.unit ();     // seam leans a degree or so)
		if (kit::PartAt (d, W(h2)) != kit::PartAt (d, W(hit))) return false;
		ImVec2 sp;
		if (!v.Project (h2 - cg, sp)) return false;
		const float dx = sp.x - mp.x, dy = sp.y - mp.y;
		if (dx * dx + dy * dy > SnapRadius () * SnapRadius ()) return false;
		hit = h2, nn = n2;
		return true;
	}

	// where the part in hand would go with the mouse at mp ([r19] design 19, 6.3: the nearest fitting free
	// node within 64 px; off them a surface part sticks to the hull under the mouse, a stack part goes
	// where it goes by itself - or else on the nearest fitting free node - shown by its ghost and a dashed
	// line, placed only by a click; xN that cannot be made says what is missing)
	void FindCandidate (const View &v, const Vector &cg, const ImVec2 &mp, bool overView)
	{
		State &s = S();
		Hangar &h = H();
		const vdef::VesselDef &d = h.doc.def;
		s.candValid = false, s.candText.clear ();
		placeInfo.fallback = false;
		const kit::Type *t = Cat ().Find (s.hand.type);
		if (!t) return;
		if (d.parts.empty ()) {
			s.cand = kit::Attach ();
			s.candValid = true, s.candText = "The first part: the root of the ship. Click to place it";
			return;
		}
		nlohmann::ordered_json e = Cat ().Entry (*t, s.hand.size.empty () ? t->sizes.front ().id : s.hand.size, s.hand.look);
		std::vector<kit::FreeNode> fit = FittingNodes (*t, e);
		int n; bool mirror;
		SymOf (s.sym, n, mirror);
		// xN on a node: the host's symmetric set must have N free places (else: what is missing)
		auto shortfall = [&](const std::string &host) {
			std::string why = n > 1 && !mirror ? kit::RadialShortfall (d, Cat (), s.hand, n, host) : std::string ();
			if (!why.empty ()) s.candValid = false, s.candText = why;
		};
		// a free node it fits, within 64 px of the mouse (the nearest on the screen)
		float best = SnapRadius () * SnapRadius ();
		if (overView)
			for (const kit::FreeNode &f : fit) {
				ImVec2 sp;
				if (!v.Project (V(f.pos) - cg, sp)) continue;
				float dx = sp.x - mp.x, dy = sp.y - mp.y;
				if (dx * dx + dy * dy < best) {
					best = dx * dx + dy * dy;
					s.cand = kit::Attach ();
					s.cand.mode = kit::Attach::NODE;
					s.cand.parent = f.part, s.cand.parentNode = f.node;
					s.cand.roll = s.roll;
					s.candValid = true;
					s.candText = "Snaps to " + f.part + ": " + f.node + (f.occupant.empty () ? std::string () : ", around " + f.occupant); // [impl18]
				}
			}
		if (s.candValid) { shortfall (s.cand.parent); return; }
		// on the hull under the mouse (a part that mounts on a surface; [r19] (task 5.2) the Airframe group's wings,
		// tails, canards, flaps, nacelles and canopies too)
		if (overView && kit::SurfaceMounted (*t, e)) {
			Vector hit, nn;
			if (PickMesh (v.Eye () + cg, v.Ray (mp), hit, nn)) {
				CentreSnap (v, cg, mp, d, hit, nn); // [accfixD]
				std::string host = kit::PartAt (d, W(hit));
				if (const vdef::Part *hp = d.FindPart (host)) {
					vdef::Placement pl = vdef::PlacementOf (d, *hp);
					s.cand = kit::Attach ();
					s.cand.mode = kit::Attach::SURFACE;
					s.cand.parent = host;
					s.cand.pos = pl.Unapply (W(hit));
					s.cand.normal = pl.UnapplyDir (W(nn));
					s.cand.roll = s.roll;
					kit::Natural (d, Cat (), s.hand, s.cand); // [accfixD] (M4: gear plumb, a side decoupler square to its host)
					s.candValid = true;
					s.candText = "On " + host + "'s surface";
				}
			}
			if (!s.candValid) s.candText = "Point at the hull to mount it";
			return;
		}
		// else the fallback: where it goes by itself (kit::Suggest: a free node of its own ring size) - never
		// placed without a click. [r19] (the controller's ruling: the fallback never changes what is placed -
		// only a node of the same ring, and one part unless xN or Mirror is chosen: not a node of a symmetric
		// set, where it would go on each. None: no ghost, and it says so; pointing at a node by hand still works)
		kit::Attach a;
		bool one = n <= 1 && !mirror;
		if (kit::Suggest (d, Cat (), s.hand, a, s.sel) && !(one && kit::SymGroup (d, a.parent).size () > 1)) { // [impl18] (under the part selected or placed last)
			a.roll = s.roll;
			s.cand = a, s.candValid = true;
			s.candText = "Goes under " + a.parent + ": " + a.parentNode + ". Click to place it here, or point at another node";
		} else if (fit.empty ()) s.candText = "No free node it fits";
		else {
			double ring = 0; // (the part's own ring: its first stack node's size)
			if (e.contains ("nodes")) for (const auto &nd : e["nodes"]) {
				std::string k = nd.is_object () && nd.contains ("kind") && nd["kind"].is_string () ? nd["kind"].get<std::string> () : std::string ("stack");
				if (k == "stack" && nd.is_object () && nd.contains ("size") && nd["size"].is_number ()) { ring = nd["size"].get<double> (); break; }
			}
			char b[64];
			if (ring > 0) snprintf (b, sizeof (b), "No free %.1f m node here", ring);
			else snprintf (b, sizeof (b), "No free node of its kind here");
			s.candText = std::string (b) + " \xe2\x80\x94 point at a node";
		}
		if (s.candValid) placeInfo.fallback = true, shortfall (s.cand.parent);
	}


	void DrawViewMarks (const stages::Layout &)
	{
		placeInfo = PlaceInfo ();
		if (shapeedit::Active ()) return; // [panes19] (Shape mode: the flat panes; the preview corner shows the ship bare)
		State &s = S();
		Hangar &h = H();
		Vessel *ship = Ship ();
		View v;
		if (!ship || !v.Begin (ship)) return;
		const vdef::VesselDef &d = h.doc.def;
		Vector cg = V(Cg ());
		ImDrawList *dl = ImGui::GetBackgroundDrawList ();
		ImGuiContext &g = *GImGui;
		bool overView = g.HoveredWindow == nullptr && (!g.ActiveId || s.dragging); // [r19] (a drag from a tile: its button is active)
		ImVec2 mp = ImGui::GetIO ().MousePos;
		ui::PushFont (ui::GetFonts ().medium, ui::SIZE_SMALL);

		// the parts: anchors for tests (the centre, a point low on it); the selected part's hulls
		for (const vdef::Part &p : d.parts) {
			Vec3 lo, hi;
			PartBox (d, p, lo, hi);
			vdef::Placement pl = vdef::PlacementOf (d, p);
			ImVec2 c;
			Vec3 mid{ (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2 };
			if (v.Project (V(pl.Apply (mid)) - cg, c)) uianchor::Set (("build.part." + p.id).c_str(), c.x, c.y);
			Vec3 low{ mid[0], mid[1], lo[2] + 0.125 * (hi[2] - lo[2]) };
			if (v.Project (V(pl.Apply (low)) - cg, c)) uianchor::Set (("build.part." + p.id + ".low").c_str(), c.x, c.y);
			// [accfixD] (its box's bottom, top and +x side at its middle: a click on its outline, as a player clicks an edge)
			const Vec3 edge[3] = { { mid[0], lo[1], mid[2] }, { mid[0], hi[1], mid[2] }, { hi[0], mid[1], mid[2] } };
			static const char *const EDGE[3] = { ".bottom", ".top", ".right" };
			for (int k = 0; k < 3; k++) if (v.Project (V(pl.Apply (edge[k])) - cg, c)) uianchor::Set (("build.part." + p.id + EDGE[k]).c_str(), c.x, c.y);
		}
		if (XRay ()) // [gizmo19] (see-through: every part's outline)
			for (const vdef::Part &p : d.parts) if (!Hidden (p.id)) HullWire (v, dl, d, p, cg, ui::Col32 (ui::TEXT, 0.45f), 1.0f);
		for (const std::string &sid : Selected ()) // ([gizmo19] each selected part, Shift-click's too)
			for (const std::string &id : kit::SymGroup (d, sid))
				if (const vdef::Part *p = d.FindPart (id)) HullWire (v, dl, d, *p, cg, ui::Col32 (ui::ACCENT, id == sid ? 0.55f : 0.3f), 1.0f);
		if (!s.inHand && !shapeedit::Active ()) DrawGizmo (v, cg, dl, overView, mp); // [gizmo19]

		// the part in hand: where it would go, its ghost; [r19] every free node it fits drawn, the one it snaps to
		// lit; off them the fallback's ghost and a dashed line to its node (design 19, 6.3)
		if (s.inHand) {
			FindCandidate (v, cg, mp, overView);
			Ghost &gh = G();
			if (s.candValid) {
				std::string key = KeyOf (s.cand);
				if (key != gh.key) {
					gh.key = key;
					gh.def = d;
					int n; bool mirror;
					SymOf (EffSym (s.cand), n, mirror); // [r19]
					std::string err;
					kit::NewPart np = s.hand;
					gh.ids = kit::AddParts (gh.def, Cat (), np, s.cand, n, mirror, &err);
					gh.ok = !gh.ids.empty ();
				}
				placeInfo.ghost = gh.ok, placeInfo.ghostParts = gh.ok ? (int)gh.ids.size () : 0; // [r19]
				if (gh.ok)
					for (const std::string &id : gh.ids)
						if (const vdef::Part *p = gh.def.FindPart (id)) HullWire (v, dl, gh.def, *p, cg, ui::Col32 (ui::ACCENT, 0.9f), 1.8f);
			}
			const kit::Type *t = Cat ().Find (s.hand.type);
			std::vector<kit::FreeNode> fit;
			if (t) fit = FittingNodes (*t, Cat ().Entry (*t, s.hand.size.empty () ? t->sizes.front ().id : s.hand.size, s.hand.look));
			std::vector<ImVec2> marks;
			ImVec2 candAt;
			bool candSeen = false;
			for (const kit::FreeNode &f : fit) {
				ImVec2 sp;
				if (!v.Project (V(f.pos) - cg, sp)) continue;
				placeInfo.markers++;
				marks.push_back (sp);
				bool on = s.candValid && s.cand.mode == kit::Attach::NODE && s.cand.parent == f.part && s.cand.parentNode == f.node;
				if (on) candAt = sp, candSeen = true;
				if (on && !placeInfo.fallback) { // (snapped: lit, with its reach)
					dl->AddCircle (sp, SnapRadius (), ui::Col32 (ui::ACCENT, 0.18f), 48, 1.0f);
					dl->AddCircleFilled (sp, ui::Px (16), ui::Col32 (ui::ACCENT, 0.22f), 24);
					dl->AddCircleFilled (sp, ui::Px (8), ui::Col32 (ui::ACCENT), 20);
					dl->AddCircle (sp, ui::Px (10), ui::Col32 (ui::WINDOW, 0.9f), 20, 2.0f);
				} else {
					dl->AddCircleFilled (sp, ui::Px (7), ui::Col32 (ui::WINDOW, 0.75f), 20);
					dl->AddCircle (sp, ui::Px (7), ui::Col32 (ui::ACCENT, 0.95f), 20, 2.0f);
					dl->AddCircleFilled (sp, ui::Px (2.5f), ui::Col32 (ui::ACCENT), 12);
					char b[32];
					snprintf (b, sizeof(b), "%.1f", f.size);
					ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL - 2);
					Label (dl, ImVec2(sp.x + ui::Px (11), sp.y), ui::Col32 (ui::TEXT, 0.8f), b);
					ui::PopFont ();
				}
			}
			// the fallback: a dashed line from the mouse to the node it would use
			if (placeInfo.fallback && candSeen && overView) {
				float dx = candAt.x - mp.x, dy = candAt.y - mp.y, L = std::sqrt (dx * dx + dy * dy);
				int nd = std::max (1, (int)(L / ui::Px (9)));
				for (int i = 0; i < nd; i += 2) {
					float a0 = (float)i / nd, a1 = (float)std::min (i + 1, nd) / nd;
					dl->AddLine (ImVec2(mp.x + dx * a0, mp.y + dy * a0), ImVec2(mp.x + dx * a1, mp.y + dy * a1), ui::Col32 (ui::ACCENT, 0.9f), 1.6f);
				}
				dl->AddCircleFilled (candAt, ui::Px (8), ui::Col32 (ui::ACCENT, 0.9f), 20);
			}
			// the label at the mouse
			if (overView) {
				std::string tx = s.candText.empty () ? "Nowhere to put it here" : s.candText;
				Label (dl, ImVec2(mp.x + ui::Px (18), mp.y + ui::Px (14)), s.candValid ? ui::Col32 (ui::ACCENT) : ui::Col32 (ui::CAUTION), tx.c_str());
			}
			// (for the input tests: a point in the view away from every marker - where a click takes the fallback)
			{
				ImVec4 r = h.viewRect;
				float reach = 1.6f * SnapRadius ();
				bool found = false;
				for (float yy = r.y + (r.w - r.y) * 0.2f; yy < r.w - (r.w - r.y) * 0.15f && !found; yy += ui::Px (40))
					for (float xx = r.x + (r.z - r.x) * 0.1f; xx < r.z - (r.z - r.x) * 0.25f && !found; xx += ui::Px (40)) {
						bool clear = true;
						for (const ImVec2 &m : marks) if ((m.x - xx) * (m.x - xx) + (m.y - yy) * (m.y - yy) < reach * reach) { clear = false; break; }
						if (clear) uianchor::Set ("build.drop", xx, yy), found = true;
					}
			}
			// [r19] a drag from a tile: released over the view, it is placed where it would go; over a panel, put back
			if (s.dragging && !ImGui::GetIO ().MouseDown[0]) {
				s.dragging = false;
				if (g.HoveredWindow == nullptr && s.candValid) Place (s.cand);
				else {
					s.inHand = false;
					Say (g.HoveredWindow ? "Not placed: let go over a panel" : "Not placed: " + (s.candText.empty () ? std::string ("nowhere to put it there") : s.candText), true);
				}
			}
		}

		// the free nodes when nothing is in hand (faintly); [impl18] a node grows under the mouse. In hand, the
		// nodes it does not fit are not drawn (their anchors are set for the tests)
		const kit::Type *ht = s.inHand ? Cat ().Find (s.hand.type) : nullptr;
		bool hollow = ht && kit::IsHollow (*ht);
		for (const kit::FreeNode &f : kit::FreeNodes (d, Cat (), hollow)) {
			if (hollow && !kit::NodeAccepts (f, true)) continue;
			ImVec2 sp;
			if (!v.Project (V(f.pos) - cg, sp)) continue;
			uianchor::Set (("build.node." + f.part + "." + f.node).c_str(), sp.x, sp.y);
			if (s.inHand) continue;
			float dx = sp.x - mp.x, dy = sp.y - mp.y;
			bool hov = overView && dx * dx + dy * dy < ui::Px (16) * ui::Px (16);
			float r = ui::Px (hov ? 9 : 5);
			dl->AddCircleFilled (sp, r, ui::Col32 (hov ? ui::ACCENT : ui::TEXT, hov ? 0.75f : 0.35f), 16);
			dl->AddCircle (sp, r + ui::Px (2), ui::Col32 (ui::WINDOW, 0.8f), 16, 1.5f);
			if (hov) Label (dl, ImVec2(sp.x + ui::Px (12), sp.y), ui::Col32 (ui::TEXT), ("Free node: " + f.part + " " + f.node).c_str());
		}
		ui::PopFont ();
	}
}

void DrawPartWire (const View &v, ImDrawList *dl, const vdef::VesselDef &d, const std::string &part, const Vector &cg, ImU32 col, float th)
{
	if (const vdef::Part *p = d.FindPart (part)) HullWire (v, dl, d, *p, cg, col, th);
}

// =======================================================================

const char *const SYM_LABELS[6] = { "Single", "Mirror", "x2", "x3", "x4", "x6" };

PlaceInfo Placing ()
{
	PlaceInfo p = placeInfo;
	State &s = S();
	p.candMode = !s.inHand || !s.candValid ? 0 : s.cand.mode == kit::Attach::ROOT ? 1 : s.cand.mode == kit::Attach::NODE ? 2 : s.cand.mode == kit::Attach::SURFACE ? 3 : 4;
	p.fitting = 0;
	if (s.inHand) if (const kit::Type *t = Cat ().Find (s.hand.type)) { // (the kinds the part's nodes fit: [r19] (task 5.2) as FittingNodes)
		nlohmann::ordered_json e = Cat ().Entry (*t, s.hand.size.empty () ? t->sizes.front ().id : s.hand.size, s.hand.look);
		p.fitting = (int)FittingNodes (*t, e).size ();
	}
	return p;
}

void SymOf (int mode, int &n, bool &mirror)
{
	static const int ns[6] = { 1, 1, 2, 3, 4, 6 };
	mode = std::max (0, std::min (5, mode));
	n = ns[mode];
	mirror = mode == 1;
}

State &S () { static State s; return s; }

bool Empty () { return H().doc.def.parts.empty (); }

vdef::VesselDef StandIn ()
{
	vdef::VesselDef d = H().doc.def;
	vdef::Part p;
	p.id = "_nothing_yet";
	p.mass = 1.0;
	p.collision = "none";
	p.inertia = Vec3{ 0.1, 0.1, 0.1 };
	d.parts.push_back (p);
	d.size = 2.0;
	return d;
}

void Pick (const std::string &type, bool hold)
{
	State &s = S();
	Hangar &h = H();
	if (h.doc.readOnly) { Say ("An example ship: duplicate it to change it", true); return; }
	const kit::Type *t = Cat ().Find (type);
	if (!t) return;
	s.hand = kit::NewPart ();
	s.hand.type = type;
	s.roll = 0;
	if (s.symAuto) s.sym = 0, s.symAuto = false; // [r19] (the last part's Mirror by itself: not this one's)
	if (s.sym == 0 && kit::MirrorType (*t)) s.sym = 1, s.symAuto = true; // (a wing or tail shape: Mirror, off the centre plane)
	(void)hold; // [r19] (a click holds it: it is placed by a click in the view, never by itself - design 19, 6.3)
	s.inHand = true;
	G().key.clear ();
	Say ("In hand: " + t->title + (kit::IsHollow (*t) ? ": it goes on the engine (the node the engine hangs from)" : std::string ()) + ". Click a node, or where its ghost shows, to place it; Esc puts it back"); // [impl18]
}

bool Place (const kit::Attach &at)
{
	State &s = S();
	Hangar &h = H();
	if (!s.inHand) return false;
	int n; bool mirror;
	SymOf (EffSym (at), n, mirror); // [r19] (a wing or tail shape: Mirror by itself off the centre plane)
	std::string err;
	std::vector<std::string> ids = kit::AddParts (h.doc.def, Cat (), s.hand, at, n, mirror, &err);
	if (ids.empty ()) { Say ("Not placed: " + err, true); return false; }
	const kit::Type *t = Cat ().Find (s.hand.type);
	std::string what = (t ? t->title : s.hand.type) + (ids.size () > 1 ? " x" + std::to_string (ids.size ()) : std::string ());
	std::string where = at.mode == kit::Attach::ROOT ? " as the ship's first part" : at.mode == kit::Attach::NODE ? " on " + at.parent + ": " + at.parentNode
		: at.mode == kit::Attach::SURFACE ? " on " + at.parent + "'s surface" : "";
	s.inHand = false;
	s.sel = ids[0];
	s.more.clear (); // [gizmo19]
	G().key.clear ();
	if (at.mode == kit::Attach::ROOT || h.doc.def.parts.size () <= 3) s.frame = 3; // (the view frames the ship as it grows from nothing)
	Edited ();
	Say ("Placed " + what + where);
	printf ("Creator: build: placed %s (%s)%s\n", ids[0].c_str(), s.hand.type.c_str(), ids.size () > 1 ? (" and " + std::to_string (ids.size () - 1) + " more").c_str() : "");
	return true;
}

bool ForGroup (const std::string &part, const std::function<bool (const std::string &, std::string &)> &f)
{
	Hangar &h = H();
	if (h.doc.readOnly) { Say ("An example ship: duplicate it to change it", true); return false; }
	std::string err;
	if (!kit::ForSymmetry (h.doc.def, part, f, &err)) { Say (err, true); return false; } // [r19] (every copy, one edit)
	Edited ();
	return true;
}

namespace {
	// [impl16] the parts a removal of these would take (them, what hangs from them)
	int Gone (const vdef::VesselDef &d, const std::vector<std::string> &group)
	{
		vdef::VesselDef c = d;
		size_t n0 = c.parts.size ();
		for (const std::string &id : group) if (c.FindPart (id)) kit::RemovePart (c, Cat (), id);
		return (int)(n0 - c.parts.size ());
	}
	// the root's child to become the first part instead: on a node, the most hanging from it
	std::string NextRoot (const vdef::VesselDef &d, const std::string &root)
	{
		std::string best;
		size_t most = 0;
		for (const vdef::Part &p : d.parts) {
			if (p.parent != root || p.attachNode.empty () || !p.mirrorOf.empty ()) continue;
			size_t n = stages::PartsBelow (d, p.id).size ();
			if (n > most) most = n, best = p.id;
		}
		return best;
	}
}

void RemoveSelected (bool confirm, bool reroot, bool only, bool everyCopy)
{
	State &s = S();
	Hangar &h = H();
	if (s.sel.empty () || !h.doc.def.FindPart (s.sel) || h.doc.readOnly) return;
	if (Selected ().size () > 1) { RemoveSelection (confirm); return; } // [gizmo19] (several: asked first)
	std::vector<std::string> group = kit::SymGroup (h.doc.def, s.sel);
	if (kit::InferredSym (h.doc.def, s.sel)) { // [r19] a set by where its copies hang: the part alone unless all are asked for
		int n = (int)group.size ();
		if (!everyCopy) {
			const vdef::Part *p = h.doc.def.FindPart (s.sel);
			std::string src = p && !p->mirrorOf.empty () ? p->mirrorOf : s.sel;
			std::vector<std::string> own{ src };
			for (const vdef::Part &q : h.doc.def.parts) if (q.mirrorOf == src) own.push_back (q.id);
			group = own;
		}
		if (!confirm) { // (asked: this part, or every copy)
			s.askDel = s.sel, s.askCount = Gone (h.doc.def, group), s.askRoot.clear (), s.askKeep = 0, s.askOnly = 0, s.askMulti = 0, s.askInferred = n;
			return;
		}
	}
	s.askInferred = 0;
	if (only) { // [impl18] the part alone, the stack joined again under it
		h.NoteRemoval ({ s.sel }); // [camera19] (the camera close on it: framed again after)
		std::string err;
		std::vector<std::string> gone = kit::RemoveOnly (h.doc.def, Cat (), s.sel, &err);
		s.askDel.clear ();
		if (gone.empty ()) { Say ("Not removed alone: " + err, true); return; }
		Say ("Removed " + s.sel + (gone.size () > 1 ? " and " + std::to_string (gone.size () - 1) + " part(s) fixed to it" : std::string ()) + "; the parts below joined up");
		s.sel.clear ();
		Edited ();
		return;
	}
	if (!confirm) { // [impl16] more than three others go with it: asked first
		int n = Gone (h.doc.def, group);
		int alone = 0;
		if (group.size () == 1) { // [impl18] (a part in the middle of the stack: "Only this part", asked whenever it is offered)
			vdef::VesselDef c = h.doc.def;
			alone = (int)kit::RemoveOnly (c, Cat (), s.sel).size ();
		}
		if (n > 4 || (alone > 0 && alone < n)) {
			s.askDel = s.sel, s.askCount = n, s.askRoot.clear (), s.askKeep = 0;
			s.askOnly = alone < n ? alone : 0;
			const vdef::Part *p = h.doc.def.FindPart (s.sel);
			if (p && p->parent.empty () && group.size () == 1) {
				s.askRoot = NextRoot (h.doc.def, s.sel);
				if (!s.askRoot.empty ()) {
					vdef::VesselDef c = h.doc.def;
					if (kit::Reroot (c, Cat (), s.askRoot)) s.askKeep = Gone (c, group);
					else s.askRoot.clear ();
				}
			}
			return;
		}
	}
	s.askDel.clear ();
	if (reroot) {
		const vdef::Part *p = h.doc.def.FindPart (s.sel);
		std::string next = p && p->parent.empty () ? NextRoot (h.doc.def, s.sel) : std::string ();
		std::string err;
		if (next.empty () || !kit::Reroot (h.doc.def, Cat (), next, &err)) { Say ("Not re-rooted" + (err.empty () ? std::string () : ": " + err), true); return; }
	}
	size_t n0 = h.doc.def.parts.size ();
	h.NoteRemoval (group); // [camera19] (the camera close on them: framed again after)
	for (const std::string &id : group) if (h.doc.def.FindPart (id)) kit::RemovePart (h.doc.def, Cat (), id);
	size_t gone = n0 - h.doc.def.parts.size ();
	Say ("Removed " + s.sel + (gone > 1 ? " and " + std::to_string (gone - 1) + " more part(s)" : std::string ()));
	s.sel.clear ();
	Edited ();
}

bool ViewClick (const ImVec2 &mp)
{
	State &s = S();
	Hangar &h = H();
	if (shapeedit::Active ()) return shapeedit::ViewClick (mp); // [shape-edit]
	if (s.inHand) {
		if (s.candValid) Place (s.cand);
		else Say (s.candText.empty () ? "Nowhere to put it here" : s.candText, true);
		return true;
	}
	if (Empty ()) return false;
	(void)h;
	return GizmoClick (mp); // [gizmo19] (the gizmo, else a part picked: hidden ones passed through)
}

bool Keys ()
{
	State &s = S();
	Hangar &h = H();
	ImGuiIO &io = ImGui::GetIO ();
	if (io.WantTextInput) return false;
	if (ImGui::IsKeyPressed (ImGuiKey_Tab, false) && !io.KeyCtrl && !io.KeyAlt) SetFolded (!Folded ()); // [layout19]
	if (shapeedit::Keys ()) return true; // [shape-edit]
	if (shapeedit::Active ()) return false;
	if (!s.sel.empty () && !h.doc.def.FindPart (s.sel)) s.sel.clear (); // (undone)
	if (!s.inHand && !s.sel.empty () && ImGui::IsKeyPressed (ImGuiKey_E, false) && kit::IsShapePart (h.doc.def, s.sel)) { // [shape-edit]
		const vdef::Part *sp = h.doc.def.FindPart (s.sel);
		shapeedit::Enter (vdef::DataOf (h.doc.def, *sp).id);
		return true;
	}
	bool up = ImGui::IsKeyPressed (ImGuiKey_RightBracket, false), down = ImGui::IsKeyPressed (ImGuiKey_LeftBracket, false);
	if (up || down) {
		if (s.inHand) {
			const kit::Type *t = Cat ().Find (s.hand.type);
			if (t) {
				int i = 0;
				std::string cur = s.hand.size.empty () ? t->sizes.front ().id : s.hand.size;
				while (i < (int)t->sizes.size () && t->sizes[i].id != cur) i++;
				int j = std::max (0, std::min ((int)t->sizes.size () - 1, i + (up ? 1 : -1)));
				s.hand.size = t->sizes[j].id;
				Say ("In hand: " + t->title + ", " + t->sizes[j].title);
			}
		} else if (!s.sel.empty () && kit::IsKitPart (h.doc.def, s.sel)) {
			std::string size0;
			kit::KitType (h.doc.def, s.sel, &size0);
			if (ForGroup (s.sel, [&](const std::string &id, std::string &err) { return kit::StepSize (h.doc.def, Cat (), id, up ? 1 : -1, &err); })) {
				std::string size1;
				const kit::Type *t = Cat ().Find (kit::KitType (h.doc.def, s.sel, &size1));
				const kit::Size *z = t ? t->FindSize (size1) : nullptr;
				Say (s.sel + ": " + (z ? z->title : size1));
				printf ("Creator: build: %s %s -> %s\n", s.sel.c_str(), size0.c_str(), size1.c_str());
			}
		}
	}
	if (!s.inHand && GizmoKeys ()) return false; // [gizmo19] (nudge, Ctrl+D, H, Alt+H)
	if (s.inHand && ImGui::IsKeyPressed (ImGuiKey_R, false)) s.roll = std::fmod (s.roll + (io.KeyShift ? 5.0 : 15.0), 360.0);
	if (s.inHand && ImGui::IsKeyPressed (ImGuiKey_X, false)) s.sym = (s.sym + 1) % 6, s.symAuto = false;
	if (!s.inHand && ImGui::IsKeyPressed (ImGuiKey_Delete, false)) RemoveSelected ();
	if (ImGui::IsKeyPressed (ImGuiKey_Escape, false) && s.inHand) {
		if (s.dragging) s.dragCancelled = true; // [r19] (not picked up again while the button is down)
		s.inHand = false, s.dragging = false; // [r19] (Esc during a drag: put back)
		Say ("Put back");
		return true;
	}
	return false;
}

void Opened ()
{
	Hangar &h = H();
	State &s = S();
	s.inHand = false, s.sel.clear (), s.hint.clear (), s.catAuto = true, s.category.clear ();
	ResetLook (); // [gizmo19] (no part of the last ship hidden; X-ray off)
	shapeedit::Leave (); // [shape-edit]
	s.frame = 0, s.framedSize = h.doc.def.size.value_or (0); // (the hangar frames it as it opens)
	bool kitShip = h.doc.def.parts.empty ();
	for (const vdef::Part &p : h.doc.def.parts) if (kit::IsKitPart (h.doc.def, p.id)) kitShip = true;
	if (kitShip && stages::GetBench () != stages::STAGES) stages::SetBench (stages::BUILD);
	// [r19] a spaceplane opens on the bin's Airframe group (design 19, 7.6; Guided: the guide's group follows it)
	if (guide::Spaceplane (h.doc.def)) s.binOpen = true, s.tab = 0, s.category = "Airframe";
}

void BeforeCommit ()
{
	Hangar &h = H();
	for (const vdef::Part &p : h.doc.def.parts)
		if (kit::IsKitPart (h.doc.def, p.id)) {
			{ // [merge] (with the ship as last committed: a parts edit rewires before its elements are compared)
				vdef::VesselDef last;
				std::vector<vdef::Finding> lf;
				bool haveLast = !h.doc.Text ().empty () && vdef::Parse (h.doc.Text (), last, lf);
				kit::TrackEdits (h.doc.def, Cat (), haveLast ? &last : nullptr);
			}
			// [impl16] the steps written from the decouplers, while the sequence is the editor's own: a
			// decoupler placed (or removed) shows its stage at once
			if (!h.doc.Text ().empty () && stages::Active ().empty ()) {
				vdef::VesselDef before;
				std::vector<vdef::Finding> f;
				const vdef::VesselDef pre = h.doc.def;
				if (vdef::Parse (h.doc.Text (), before, f) && stages::UpdateDecouplerSequence (before, h.doc.def)) {
					printf ("Creator: build: the steps written from the decouplers again (%zu)\n", h.doc.def.extra["sequence"].size ());
					// [accfixA] the steps written make it a stack launch (or no longer one): its stance turns with them now - the
					// base the rule made (on its belly) was compared before the steps came, and read as the author's edit after
					kit::StanceAfterSteps (h.doc.def, Cat (), pre);
				}
			}
			return;
		}
}

void Close ()
{
	ReleasePictures ();
	G() = Ghost ();
	S().inHand = false;
	ResetLook (); // [gizmo19]
	shapeedit::Leave (); // [shape-edit]
}

namespace {
	// [impl16] the question before a removal that takes more than three other parts
	void DrawAskDelete ()
	{
		State &s = S();
		Hangar &h = H();
		if (s.askDel.empty ()) return;
		if (!h.doc.def.FindPart (s.askDel)) { s.askDel.clear (); return; }
		const ui::Fonts &f = ui::GetFonts ();
		ImVec2 ds = ImGui::GetIO ().DisplaySize;
		if (ui::ModalDim ("##bdeldim")) { s.askDel.clear (); s.askMulti = 0; s.askInferred = 0; return; }
		ImGui::SetNextWindowPos (ImVec2(ds.x * 0.5f, ds.y * 0.42f), 0, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize (ImVec2(ui::Px (560), 0));
		ImGui::PushStyleColor (ImGuiCol_WindowBg, ui::Col (ui::WINDOW, 1.0f));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, ImVec2(ui::Px (24), ui::Px (20)));
		ImGui::PushStyleVar (ImGuiStyleVar_WindowRounding, ui::Px (12));
		ImGui::Begin ("##bdel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
		ui::BringToFront ();
		ImGui::PopStyleVar (2);
		ImGui::PopStyleColor ();
		auto the = [&](const std::string &id) { // ("the pod", "tank 2 of 3", "the RCS block")
			std::string n = stages::PartName (h.doc.def, id);
			if (n.size () > 1 && !std::isupper ((unsigned char)n[1])) n[0] = (char)std::tolower ((unsigned char)n[0]);
			return n.find (" of ") == std::string::npos ? "the " + n : n;
		};
		std::string name = the (s.askDel);
		ui::PushFont (f.strong, ui::SIZE_TITLE);
		if (s.askInferred > 1) ImGui::Text ("Remove %s, or all %d like it?", name.c_str (), s.askInferred); // [r19]
		else if (s.askMulti > 1) ImGui::Text ("Remove the %d selected parts%s?", s.askMulti, s.askCount > s.askMulti ? (" and " + std::to_string (s.askCount - s.askMulti) + " more").c_str () : ""); // [gizmo19]
		else if (s.askCount > 1) ImGui::Text ("Remove %s and %d more parts?", name.c_str (), s.askCount - 1);
		else ImGui::Text ("Remove %s?", name.c_str ());
		ui::PopFont ();
		ImGui::PushTextWrapPos (0);
		if (s.askInferred > 1) ui::TextDim ("They hang the same way on a symmetric set and are alike, so an edit reaches all of them; a removal takes only this one unless you ask for all."); // [r19]
		ui::TextDim ("Everything that hangs from it goes with it. Ctrl+Z brings it back.");
		if (!s.askRoot.empty ())
			ui::TextDim ("Or keep the rest: %s becomes the ship's first part, and only %s goes%s.", the (s.askRoot).c_str (), name.c_str (),
				s.askKeep > 1 ? (" with what is fixed to it (" + std::to_string (s.askKeep) + " parts)").c_str () : "");
		ImGui::PopTextWrapPos ();
		ImGui::Dummy (ImVec2(0, ui::Px (10)));
		if (s.askOnly > 0)
			ui::TextDim ("Or only %s%s: the parts below it join the part above.", name.c_str (),
				s.askOnly > 1 ? (" with what is fixed to it (" + std::to_string (s.askOnly) + " parts)").c_str () : "");
		int nb = 2 + (s.askRoot.empty () ? 0 : 1) + (s.askOnly > 0 ? 1 : 0) + (s.askInferred > 1 ? 1 : 0);
		float bh = ImGui::GetFrameHeight () * 1.4f, sp = ImGui::GetStyle().ItemSpacing.x;
		float bw = (ImGui::GetContentRegionAvail().x - (nb - 1) * sp) / nb;
		if (ui::SecondaryButton ("Cancel", ImVec2(bw, bh))) s.askDel.clear (), s.askMulti = 0, s.askInferred = 0;
		uianchor::SetItem ("build.delete.cancel");
		if (!s.askRoot.empty ()) {
			ImGui::SameLine ();
			std::string k = stages::PartKind (h.doc.def, s.askDel);
			if (!k.empty ()) k[0] = (char)std::tolower ((unsigned char)k[0]);
			if (ui::SecondaryButton (("Only the " + k).c_str (), ImVec2(bw, bh))) { s.sel = s.askDel; RemoveSelected (true, true); }
			uianchor::SetItem ("build.delete.reroot");
		}
		if (s.askOnly > 0) { // [impl18]
			ImGui::SameLine ();
			if (ui::SecondaryButton ("Only this part", ImVec2(bw, bh))) { s.sel = s.askDel; RemoveSelected (true, false, true); }
			uianchor::SetItem ("build.delete.only");
		}
		if (s.askInferred > 1) { // [r19] this one (the default), or every copy
			ImGui::SameLine ();
			if (ui::PrimaryButton ("Only this part", ImVec2(bw, bh))) { s.sel = s.askDel; RemoveSelected (true, false, false, false); }
			uianchor::SetItem ("build.delete.one");
			ImGui::SameLine ();
			if (ui::SecondaryButton (("Remove all " + std::to_string (s.askInferred)).c_str (), ImVec2(bw, bh))) { s.sel = s.askDel; RemoveSelected (true, false, false, true); }
			uianchor::SetItem ("build.delete.all");
		} else {
			ImGui::SameLine ();
			if (ui::PrimaryButton (("Remove all " + std::to_string (s.askCount)).c_str (), ImVec2(bw, bh))) { s.sel = s.askDel; RemoveSelected (true, false); }
			uianchor::SetItem ("build.delete.all");
		}
		ImGui::End ();
	}
}

void Draw (const stages::Layout &l)
{
	State &s = S();
	if (!ImGui::GetIO ().MouseDown[0]) s.dragCancelled = false; // [r19] (a drag Esc put back: over once the button is up)
	if (!s.sel.empty () && !H().doc.def.FindPart (s.sel)) s.sel.clear ();
	{ // (framed again when the ship has grown or shrunk by a quarter); [camera19] only if it is out of view
		// (was: the view reset, upright on the ground - it undid a switch to the ship's axes)
		double sz = H().doc.def.size.value_or (0);
		if (sz > 0 && s.frame == 0 && s.framedSize > 0 && std::fabs (sz - s.framedSize) > 0.25 * s.framedSize) s.framedSize = sz, H().keepInView = 3;
		if (sz > 0 && s.frame == 0 && s.framedSize <= 0) s.frame = 3;
		if (s.frame == 1) s.framedSize = sz;
	}
	if (s.frame > 0 && !H().respawn && --s.frame == 0) { // (upright: it frames the ship too)
		// [r19] (task 8.1 fix 1) a spaceplane, level on its belly from its first part: framed in its own axes
		if (H().env != ORBIT) SetCameraUpright (!guide::Spaceplane (H().doc.def)); else FrameShip ();
	}
	DrawViewMarks (l);
	void DrawPanels (const stages::Layout &l); // (BuildUI.cpp)
	DrawPanels (l);
	DrawAskDelete (); // [impl16]
}

} // namespace build
} // namespace creator
