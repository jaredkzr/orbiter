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
	std::string KeyOf (const kit::Attach &a)
	{
		char b[512];
		snprintf (b, sizeof(b), "%d|%s|%s|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.1f|%s|%s|%s|%d|%zu", (int)a.mode, a.parent.c_str(), a.parentNode.c_str(),
			a.pos[0], a.pos[1], a.pos[2], a.normal[0], a.normal[1], a.normal[2], a.roll, S().hand.type.c_str(), S().hand.size.c_str(),
			S().hand.look.c_str(), S().sym, H().doc.Text ().size ());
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

	// where the part in hand would go with the mouse at mp
	void FindCandidate (const View &v, const Vector &cg, const ImVec2 &mp, bool overView)
	{
		State &s = S();
		Hangar &h = H();
		const vdef::VesselDef &d = h.doc.def;
		s.candValid = false, s.candText.clear ();
		const kit::Type *t = Cat ().Find (s.hand.type);
		if (!t) return;
		if (d.parts.empty ()) {
			s.cand = kit::Attach ();
			s.candValid = true, s.candText = "The first part: the root of the ship";
			return;
		}
		nlohmann::ordered_json e = Cat ().Entry (*t, s.hand.size.empty () ? t->sizes.front ().id : s.hand.size, s.hand.look);
		// a free node of a kind it fits, within 40 px of the mouse
		float best = ui::Px (40) * ui::Px (40);
		if (overView && e.contains ("nodes"))
			for (const kit::FreeNode &f : kit::FreeNodes (d, Cat (), true)) {
				if (!kit::NodeAccepts (f, kit::IsHollow (*t))) continue; // [flights] (a hollow part and the part inside it share a node)
				bool fits = false;
				for (const auto &n : e["nodes"]) { // [impl15] (a node without a kind, or not an object: a stack node)
					std::string k = n.is_object () && n.contains ("kind") && n["kind"].is_string () ? n["kind"].get<std::string> () : std::string ("stack");
					if (kit::NodesFit (k, f.kind)) fits = true;
				}
				if (!fits || (t->surface == "attach" && f.kind != "mount")) continue;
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
		if (s.candValid) return;
		// on the hull under the mouse (a part that mounts on a surface)
		if (overView && t->surface == "attach") {
			Vector hit, n;
			if (PickMesh (v.Eye () + cg, v.Ray (mp), hit, n)) {
				std::string host = kit::PartAt (d, W(hit));
				if (const vdef::Part *hp = d.FindPart (host)) {
					vdef::Placement pl = vdef::PlacementOf (d, *hp);
					s.cand = kit::Attach ();
					s.cand.mode = kit::Attach::SURFACE;
					s.cand.parent = host;
					s.cand.pos = pl.Unapply (W(hit));
					s.cand.normal = pl.UnapplyDir (W(n));
					s.cand.roll = s.roll;
					s.candValid = true;
					s.candText = "On " + host + "'s surface";
				}
			}
			if (!s.candValid) s.candText = "Point at the hull to mount it";
			return;
		}
		// else where it goes by itself
		kit::Attach a;
		if (kit::Suggest (d, Cat (), s.hand, a, s.sel)) { // [impl18] (under the part selected or placed last)
			a.roll = s.roll;
			s.cand = a, s.candValid = true;
			s.candText = "Goes under " + a.parent + ": " + a.parentNode + " (or point at another node)";
		} else s.candText = "No free node it fits";
	}

	void DrawViewMarks (const stages::Layout &)
	{
		State &s = S();
		Hangar &h = H();
		Vessel *ship = Ship ();
		View v;
		if (!ship || !v.Begin (ship)) return;
		const vdef::VesselDef &d = h.doc.def;
		Vector cg = V(Cg ());
		ImDrawList *dl = ImGui::GetBackgroundDrawList ();
		ImGuiContext &g = *GImGui;
		bool overView = g.HoveredWindow == nullptr && !g.ActiveId;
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
		}
		if (!s.sel.empty () && d.FindPart (s.sel))
			for (const std::string &id : kit::SymGroup (d, s.sel))
				if (const vdef::Part *p = d.FindPart (id)) HullWire (v, dl, d, *p, cg, ui::Col32 (ui::ACCENT, id == s.sel ? 0.55f : 0.3f), 1.0f);

		if (shapeedit::Active ()) shapeedit::DrawView (v, cg, dl, overView, mp); // [shape-edit] (outlines, handles, a drag)
		// the part in hand: where it would go, its ghost
		if (s.inHand) {
			FindCandidate (v, cg, mp, overView);
			Ghost &gh = G();
			if (s.candValid) {
				std::string key = KeyOf (s.cand);
				if (key != gh.key) {
					gh.key = key;
					gh.def = d;
					int n; bool mirror;
					SymOf (s.sym, n, mirror);
					std::string err;
					kit::NewPart np = s.hand;
					gh.ids = kit::AddParts (gh.def, Cat (), np, s.cand, n, mirror, &err);
					gh.ok = !gh.ids.empty ();
				}
				if (gh.ok)
					for (const std::string &id : gh.ids)
						if (const vdef::Part *p = gh.def.FindPart (id)) HullWire (v, dl, gh.def, *p, cg, ui::Col32 (ui::ACCENT, 0.6f), 1.2f);
			}
			// the label at the mouse
			if (overView) {
				std::string t = s.candText.empty () ? "Nowhere to put it here" : s.candText;
				Label (dl, ImVec2(mp.x + ui::Px (18), mp.y + ui::Px (14)), s.candValid ? ui::Col32 (ui::ACCENT) : ui::Col32 (ui::CAUTION), t.c_str());
			}
		}

		// the free nodes (those the part in hand fits brighter); [impl18] a node grows under the mouse, and with
		// an interstage adapter in hand the nodes an engine hangs from show too ("on the engine")
		const kit::Type *ht = s.inHand ? Cat ().Find (s.hand.type) : nullptr;
		bool hollow = ht && kit::IsHollow (*ht);
		for (const kit::FreeNode &f : kit::FreeNodes (d, Cat (), hollow)) {
			if (hollow && !kit::NodeAccepts (f, true)) continue;
			ImVec2 sp;
			if (!v.Project (V(f.pos) - cg, sp)) continue;
			bool on = s.inHand && s.candValid && s.cand.mode == kit::Attach::NODE && s.cand.parent == f.part && s.cand.parentNode == f.node;
			float dx = sp.x - mp.x, dy = sp.y - mp.y;
			bool hov = overView && dx * dx + dy * dy < ui::Px (16) * ui::Px (16);
			float r = ui::Px (on || hov ? 9 : s.inHand ? 6 : 5);
			dl->AddCircleFilled (sp, r, ui::Col32 (on || hov ? ui::ACCENT : ui::TEXT, on ? 0.9f : hov ? 0.75f : 0.35f), 16);
			dl->AddCircle (sp, r + ui::Px (2), ui::Col32 (ui::WINDOW, 0.8f), 16, 1.5f);
			uianchor::Set (("build.node." + f.part + "." + f.node).c_str(), sp.x, sp.y);
			if (!s.inHand && hov)
				Label (dl, ImVec2(sp.x + ui::Px (12), sp.y), ui::Col32 (ui::TEXT), ("Free node: " + f.part + " " + f.node).c_str());
		}
		ui::PopFont ();
	}
}

// =======================================================================

const char *const SYM_LABELS[6] = { "Single", "Mirror", "x2", "x3", "x4", "x6" };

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
	kit::Attach a;
	if (!hold && kit::Suggest (h.doc.def, Cat (), s.hand, a, s.sel)) { // (where it goes by itself: placed at once, alone; [impl18] under the part selected or placed last)
		s.inHand = true;
		int keep = s.sym;
		s.sym = 0;
		Place (a);
		s.sym = keep;
		return;
	}
	s.inHand = true;
	G().key.clear ();
	Say ("In hand: " + t->title + (kit::IsHollow (*t) ? ": it goes on the engine (the node the engine hangs from)" : std::string ()) + ". Click to place it; Esc puts it back"); // [impl18]
}

bool Place (const kit::Attach &at)
{
	State &s = S();
	Hangar &h = H();
	if (!s.inHand) return false;
	int n; bool mirror;
	SymOf (s.sym, n, mirror);
	std::string err;
	std::vector<std::string> ids = kit::AddParts (h.doc.def, Cat (), s.hand, at, n, mirror, &err);
	if (ids.empty ()) { Say ("Not placed: " + err, true); return false; }
	const kit::Type *t = Cat ().Find (s.hand.type);
	std::string what = (t ? t->title : s.hand.type) + (ids.size () > 1 ? " x" + std::to_string (ids.size ()) : std::string ());
	std::string where = at.mode == kit::Attach::ROOT ? " as the ship's first part" : at.mode == kit::Attach::NODE ? " on " + at.parent + ": " + at.parentNode
		: at.mode == kit::Attach::SURFACE ? " on " + at.parent + "'s surface" : "";
	s.inHand = false;
	s.sel = ids[0];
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
	vdef::VesselDef before = h.doc.def;
	std::string err;
	for (const std::string &id : kit::SymGroup (h.doc.def, part)) {
		const vdef::Part *p = h.doc.def.FindPart (id);
		if (!p || !p->mirrorOf.empty ()) continue; // (a mirror twin follows its source)
		if (!f (id, err)) { ReplaceDef (h.doc.def, std::move (before)); Say (err, true); return false; }
	}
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

void RemoveSelected (bool confirm, bool reroot, bool only)
{
	State &s = S();
	Hangar &h = H();
	if (s.sel.empty () || !h.doc.def.FindPart (s.sel) || h.doc.readOnly) return;
	std::vector<std::string> group = kit::SymGroup (h.doc.def, s.sel);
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
	Vessel *ship = Ship ();
	View v;
	if (!ship || !v.Begin (ship)) return false;
	Vector cg = V(Cg ()), hit, n;
	if (!PickMesh (v.Eye () + cg, v.Ray (mp), hit, n)) { s.sel.clear (); return false; }
	std::string id = kit::PartAt (h.doc.def, W(hit));
	if (id.empty ()) return false;
	s.sel = id;
	return true;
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
	if (s.inHand && ImGui::IsKeyPressed (ImGuiKey_R, false)) s.roll = std::fmod (s.roll + (io.KeyShift ? 5.0 : 15.0), 360.0);
	if (s.inHand && ImGui::IsKeyPressed (ImGuiKey_X, false)) s.sym = (s.sym + 1) % 6;
	if (!s.inHand && ImGui::IsKeyPressed (ImGuiKey_Delete, false)) RemoveSelected ();
	if (ImGui::IsKeyPressed (ImGuiKey_Escape, false) && s.inHand) {
		s.inHand = false;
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
	shapeedit::Leave (); // [shape-edit]
	s.frame = 0, s.framedSize = h.doc.def.size.value_or (0); // (the hangar frames it as it opens)
	bool kitShip = h.doc.def.parts.empty ();
	for (const vdef::Part &p : h.doc.def.parts) if (kit::IsKitPart (h.doc.def, p.id)) kitShip = true;
	if (kitShip && stages::GetBench () != stages::STAGES) stages::SetBench (stages::BUILD);
}

void BeforeCommit ()
{
	Hangar &h = H();
	for (const vdef::Part &p : h.doc.def.parts)
		if (kit::IsKitPart (h.doc.def, p.id)) {
			kit::TrackEdits (h.doc.def, Cat ());
			// [impl16] the steps written from the decouplers, while the sequence is the editor's own: a
			// decoupler placed (or removed) shows its stage at once
			if (!h.doc.Text ().empty () && stages::Active ().empty ()) {
				vdef::VesselDef before;
				std::vector<vdef::Finding> f;
				if (vdef::Parse (h.doc.Text (), before, f) && stages::UpdateDecouplerSequence (before, h.doc.def))
					printf ("Creator: build: the steps written from the decouplers again (%zu)\n", h.doc.def.extra["sequence"].size ());
			}
			return;
		}
}

void Close ()
{
	ReleasePictures ();
	G() = Ghost ();
	S().inHand = false;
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
		if (ui::ModalDim ("##bdeldim")) { s.askDel.clear (); return; }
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
		if (s.askCount > 1) ImGui::Text ("Remove %s and %d more parts?", name.c_str (), s.askCount - 1);
		else ImGui::Text ("Remove %s?", name.c_str ());
		ui::PopFont ();
		ImGui::PushTextWrapPos (0);
		ui::TextDim ("Everything that hangs from it goes with it. Ctrl+Z brings it back.");
		if (!s.askRoot.empty ())
			ui::TextDim ("Or keep the rest: %s becomes the ship's first part, and only %s goes%s.", the (s.askRoot).c_str (), name.c_str (),
				s.askKeep > 1 ? (" with what is fixed to it (" + std::to_string (s.askKeep) + " parts)").c_str () : "");
		ImGui::PopTextWrapPos ();
		ImGui::Dummy (ImVec2(0, ui::Px (10)));
		if (s.askOnly > 0)
			ui::TextDim ("Or only %s%s: the parts below it join the part above.", name.c_str (),
				s.askOnly > 1 ? (" with what is fixed to it (" + std::to_string (s.askOnly) + " parts)").c_str () : "");
		int nb = 2 + (s.askRoot.empty () ? 0 : 1) + (s.askOnly > 0 ? 1 : 0);
		float bh = ImGui::GetFrameHeight () * 1.4f, sp = ImGui::GetStyle().ItemSpacing.x;
		float bw = (ImGui::GetContentRegionAvail().x - (nb - 1) * sp) / nb;
		if (ui::SecondaryButton ("Cancel", ImVec2(bw, bh))) s.askDel.clear ();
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
		ImGui::SameLine ();
		if (ui::PrimaryButton (("Remove all " + std::to_string (s.askCount)).c_str (), ImVec2(bw, bh))) { s.sel = s.askDel; RemoveSelected (true, false); }
		uianchor::SetItem ("build.delete.all");
		ImGui::End ();
	}
}

void Draw (const stages::Layout &l)
{
	State &s = S();
	if (!s.sel.empty () && !H().doc.def.FindPart (s.sel)) s.sel.clear ();
	{ // (framed again when the ship has grown or shrunk by a quarter); [camera19] only if it is out of view
		// (was: the view reset, upright on the ground - it undid a switch to the ship's axes)
		double sz = H().doc.def.size.value_or (0);
		if (sz > 0 && s.frame == 0 && s.framedSize > 0 && std::fabs (sz - s.framedSize) > 0.25 * s.framedSize) s.framedSize = sz, H().keepInView = 3;
		if (sz > 0 && s.frame == 0 && s.framedSize <= 0) s.frame = 3;
		if (s.frame == 1) s.framedSize = sz;
	}
	if (s.frame > 0 && !H().respawn && --s.frame == 0) { if (H().env != ORBIT) SetCameraUpright (true); else FrameShip (); } // (upright: it frames the ship too)
	DrawViewMarks (l);
	void DrawPanels (const stages::Layout &l); // (BuildUI.cpp)
	DrawPanels (l);
	DrawAskDelete (); // [impl16]
}

} // namespace build
} // namespace creator
