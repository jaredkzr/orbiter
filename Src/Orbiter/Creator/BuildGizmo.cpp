// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [gizmo19] Creator mode: moving placed parts in the Build workbench
// (design 19, 6.3; Build.h). One Select tool:
// - a click selects a part (hidden parts are passed through); the selected
//   part has a gizmo (Gizmo.h): three move arrows, three move planes and
//   three rotate rings about its box centre; Ctrl snaps to 0.1 m and 5 deg,
//   Shift to 1 m and 15 deg; the drag shows where the part goes (its
//   outline) and is one edit when let go;
// - a part on a surface dragged by its body (not by the gizmo) slides over
//   its host's skin (kit::MoveOnSurface);
// - the arrows nudge it 0.1 m (Shift: 1 m) along the axes nearest the
//   screen's right and up, PgUp and PgDn along the third;
// - each move takes the parts of its symmetry with it (each its own image
//   of the move: mirrored, or turned about the host's axis), and what hangs
//   from them; a part on a node keeps its node (moved off it, it keeps that
//   offset when its parent changes);
// - Ctrl+D duplicates the part with its symmetry, H hides it, Alt+H shows
//   every part, X-ray (the top bar's chip) draws the parts' meshes faint
//   with their outlines over them.
// =======================================================================

#include "Build.h"
#include "Gizmo.h"
#include "KitSession.h"
#include "GenericVessel.h"
#include "ConvexGeometry.h"
#include "Vessel.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace creator {
namespace build {

using vdef::Mat3;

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
	const Mat3 I3{ 1, 0, 0, 0, 1, 0, 0, 0, 1 }, S3{ -1, 0, 0, 0, 1, 0, 0, 0, 1 }; // (S3: the mirror in x = 0)
	Mat3 Mul (const Mat3 &a, const Mat3 &b)
	{
		Mat3 r{};
		for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) r[i * 3 + j] += a[i * 3 + k] * b[k * 3 + j];
		return r;
	}
	Mat3 Tr (const Mat3 &a) { return Mat3{ a[0], a[3], a[6], a[1], a[4], a[7], a[2], a[5], a[8] }; }
	Vec3 MV (const Mat3 &m, const Vec3 &v) { return Vec3{ m[0] * v[0] + m[1] * v[1] + m[2] * v[2], m[3] * v[0] + m[4] * v[1] + m[5] * v[2], m[6] * v[0] + m[7] * v[1] + m[8] * v[2] }; }
	Vec3 Add (const Vec3 &a, const Vec3 &b) { return Vec3{ a[0] + b[0], a[1] + b[1], a[2] + b[2] }; }
	Vec3 Sub (const Vec3 &a, const Vec3 &b) { return Vec3{ a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
	double Rn (double x, double q) { double r = std::round (x * q) / q; return r == 0 ? 0.0 : r; }
	// x -> R (x - c) + c + t
	Vec3 Rigid (const Mat3 &R, const Vec3 &c, const Vec3 &t, const Vec3 &x) { return Add (Add (MV (R, Sub (x, c)), c), t); }
	// the turn by a [rad] about the unit axis k (gizmo::Turn's: its columns the axes turned)
	Mat3 AxisAngle (const Vector &k, double a)
	{
		Vector c[3] = { gizmo::Turn (Vector (1, 0, 0), k, a), gizmo::Turn (Vector (0, 1, 0), k, a), gizmo::Turn (Vector (0, 0, 1), k, a) };
		return Mat3{ c[0].x, c[1].x, c[2].x, c[0].y, c[1].y, c[2].y, c[0].z, c[1].z, c[2].z };
	}
	Vec3 J3 (const vdef::json &j, const Vec3 &def)
	{
		if (!j.is_array () || j.size () != 3) return def;
		Vec3 r;
		for (int i = 0; i < 3; i++) r[i] = j[i].is_number () ? j[i].get<double> () : def[i];
		return r;
	}
	vdef::json KitOf (const vdef::Part &p)
	{
		if (p.extra.is_object () && p.extra.contains ("kit") && p.extra["kit"].is_object ()) return p.extra["kit"];
		return vdef::json::object ();
	}
	// the part a move of part is made on: itself, or the source of a mirror twin
	const vdef::Part *SourceOf (const vdef::VesselDef &d, const std::string &part)
	{
		const vdef::Part *p = d.FindPart (part);
		if (p && !p->mirrorOf.empty ()) p = d.FindPart (p->mirrorOf);
		return p;
	}
	bool OnSurface (const vdef::Part &p) { return !p.parent.empty () && p.attachExtra.contains ("surface"); }

	// a part's box (its frame: hulls; none, a metre about its cg) and its centre (design frame)
	bool PartBoxOf (const vdef::VesselDef &d, const vdef::Part &p, Vec3 &lo, Vec3 &hi)
	{
		const vdef::Part &src = vdef::DataOf (d, p);
		lo = { 1e30, 1e30, 1e30 }, hi = { -1e30, -1e30, -1e30 };
		for (const auto &h : src.hulls) for (const Vec3 &q : h) for (int i = 0; i < 3; i++) lo[i] = std::min (lo[i], q[i]), hi[i] = std::max (hi[i], q[i]);
		if (lo[0] > hi[0]) { Vec3 c = src.cg.value_or (Vec3{ 0, 0, 0 }); lo = { c[0] - 0.5, c[1] - 0.5, c[2] - 0.5 }, hi = { c[0] + 0.5, c[1] + 0.5, c[2] + 0.5 }; }
		return true;
	}
	bool Centre (const vdef::VesselDef &d, const std::string &id, Vector &c)
	{
		const vdef::Part *p = d.FindPart (id);
		if (!p) return false;
		Vec3 lo, hi;
		PartBoxOf (d, *p, lo, hi);
		c = V(vdef::PlacementOf (d, *p).Apply (Vec3{ (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2 }));
		return true;
	}

	// ---- the state ------------------------------------------------------------

	// hidden parts and X-ray: for the ship being edited, in this session, on the Build bench only (cleared
	// when another ship is opened or the session ends; taken off the live ship elsewhere and for its picture)
	struct Look {
		std::set<std::string> hidden;
		bool xray = false;
		std::string doc;           // the document they are for (its path)
		std::string applied;       // what is on the live ship ("": nothing; its serial, the hidden parts, X-ray)
		int serial = -1;           // the ship it was put on (the hangar's respawn serial)
		std::vector<std::pair<UINT, WORD>> vis; // what it changed, as it was: meshes' visibility,
		struct Mat { UINT mesh; DWORD idx; MATERIAL m; };
		std::vector<Mat> mats;     //   materials
		std::string primary;       // [fix1] the selection's first part as this file last set it (else: set elsewhere)
	};
	Look &Lk () { static Look l; return l; }

	// the live ship's meshes as they were made (what ApplyLook changed, put back while it is the same ship)
	void TakeOff (Look &L)
	{
		Vessel *ship = Ship ();
		if (ship && L.serial == H().serial && !L.applied.empty ()) {
			VESSEL *vi = ship->GetModuleInterface ();
			VISHANDLE *vp = oapiObjectVisualPtr ((OBJHANDLE)ship);
			for (const auto &x : L.vis) vi->SetMeshVisibilityMode (x.first, x.second);
			if (vp && *vp)
				for (const auto &x : L.mats) if (DEVMESHHANDLE dm = vi->GetDevMesh (*vp, x.mesh)) oapiSetMaterial (dm, x.idx, &x.m);
		}
		L.vis.clear (), L.mats.clear (), L.applied.clear ();
	}

	struct Drag {
		enum Mode { NONE, GIZMO, BODY_ARMED, BODY } mode = NONE;
		gizmo::Part part = gizmo::NONE;
		std::string id;            // the part dragged
		Vector start, origin;      // its position (its frame's origin) and box centre when the drag began (design frame)
		ImVec2 m0, last;           // the mouse then, last frame
		double angle = 0, shown = 0; // a ring's angle so far, applied (snapped) [rad]
		Vector moved;              // a move's offset so far (design frame)
		vdef::VesselDef before, ghost; // the ship when the drag began; with the move (ghostOk)
		std::string key;           // the move the ghost has
		bool ghostOk = false;
		// a body's slide: its mount point (design frame) when it began, the mouse's offset from it on the screen
		Vector s0;
		ImVec2 off;
		Vector slideTo;            // [r19] (task 5.2) the last point it was slid to (design frame): its root buried there on letting go
	};
	Drag &D () { static Drag d; return d; }

	// a ray (design frame) into a part's hulls: the nearest entry (false: misses)
	bool RayHulls (const vdef::VesselDef &d, const vdef::Part &host, const Vector &org, const Vector &dir, Vector &hit)
	{
		const vdef::Part &src = vdef::DataOf (d, host);
		vdef::Placement pl = vdef::PlacementOf (d, host);
		double best = 1e30;
		for (const auto &hl : src.hulls) {
			std::vector<Vector> pts;
			for (const Vec3 &q : hl) pts.push_back (V(pl.Apply (q)));
			convex::Polytope P;
			if (pts.size () < 4 || !convex::Build (pts, P)) continue;
			double t0 = 0, t1 = 1e30;
			bool miss = false;
			for (const convex::Face &f : P.f) {
				double dn = dotp (f.n, dir), num = f.d - dotp (f.n, org);
				if (std::fabs (dn) < 1e-12) { if (num < 0) { miss = true; break; } continue; }
				double t = num / dn;
				if (dn < 0) t0 = std::max (t0, t); else t1 = std::min (t1, t);
			}
			if (miss || t0 > t1 || t0 <= 0) continue;
			if (t0 < best) best = t0;
		}
		if (best >= 1e29) return false;
		hit = org + dir * best;
		return true;
	}

	// the visible part nearest a design-frame point (inside several boxes: the smallest) - kit::PartAt with the
	// hidden parts left out
	std::string PartAtVisible (const vdef::VesselDef &d, const Vec3 &w)
	{
		std::string best;
		double bd = 1e30, bv = 1e30;
		for (const vdef::Part &p : d.parts) {
			if (Hidden (p.id)) continue;
			Vec3 lo, hi;
			PartBoxOf (d, p, lo, hi);
			Vec3 q = vdef::PlacementOf (d, p).Unapply (w);
			double dd = 0;
			for (int i = 0; i < 3; i++) { double o = std::max ({ lo[i] - q[i], 0.0, q[i] - hi[i] }); dd += o * o; }
			double vol = (hi[0] - lo[0]) * (hi[1] - lo[1]) * (hi[2] - lo[2]);
			if (dd < bd - 1e-9 || (dd <= bd + 1e-9 && vol < bv)) bd = dd, bv = vol, best = p.id;
		}
		return best;
	}

	std::string MoveKey (const Mat3 &R, const Vec3 &t)
	{
		char b[256];
		snprintf (b, sizeof (b), "%.5f %.5f %.5f|%.6f %.6f %.6f %.6f", t[0], t[1], t[2], R[0], R[1], R[5], R[7]);
		return b;
	}

	// the part's position (its frame's origin, design frame) as the inspector shows it
	Vector PosOf (const vdef::VesselDef &d, const std::string &id)
	{
		const vdef::Part *p = d.FindPart (id);
		return p ? V(vdef::PlacementOf (d, *p).pos) : Vector ();
	}

	void Commit (vdef::VesselDef &&def, const std::string &what)
	{
		Hangar &h = H();
		ReplaceDef (h.doc.def, std::move (def));
		Edited ();
		Say (what);
		printf ("Creator: build: %s\n", what.c_str ());
	}

	// [fix1] the selected parts a move applies to: one of each symmetry (the others follow it), none that
	// hangs from another one moved (it moves with it)
	std::vector<std::string> MoveSet (const vdef::VesselDef &d)
	{
		std::vector<std::string> pick, covered;
		auto in = [](const std::vector<std::string> &v, const std::string &x) { return std::find (v.begin (), v.end (), x) != v.end (); };
		for (const std::string &id : Selected ()) {
			if (in (covered, id)) continue;
			for (const std::string &q : kit::SymGroup (d, id)) covered.push_back (q);
			pick.push_back (id);
		}
		std::vector<std::string> out;
		for (const std::string &id : pick) {
			bool under = false;
			std::vector<std::string> own = kit::SymGroup (d, id);
			for (const vdef::Part *p = d.FindPart (id); p && !p->parent.empty () && !under; p = d.FindPart (p->parent))
				if (in (covered, p->parent) && !in (own, p->parent)) under = true;
			if (!under) out.push_back (id);
		}
		return out;
	}
	// one rigid move of every selected part (each with its symmetry), into d
	bool MoveAll (vdef::VesselDef &d, const Mat3 &R, const Vec3 &c, const Vec3 &t, std::string *err, bool rebury = true)
	{
		for (const std::string &id : MoveSet (d)) if (!MovePart (d, id, R, c, t, err, rebury)) return false;
		return true;
	}
	// the selection's box centre (design frame; every selected part's box)
	bool SelCentre (const vdef::VesselDef &d, Vector &c)
	{
		Vector lo (1e30, 1e30, 1e30), hi (-1e30, -1e30, -1e30);
		bool any = false;
		for (const std::string &id : Selected ()) {
			const vdef::Part *p = d.FindPart (id);
			if (!p) continue;
			Vec3 a, b;
			PartBoxOf (d, *p, a, b);
			vdef::Placement pl = vdef::PlacementOf (d, *p);
			for (int i = 0; i < 8; i++) {
				Vector q = V(pl.Apply (Vec3{ i & 1 ? b[0] : a[0], i & 2 ? b[1] : a[1], i & 4 ? b[2] : a[2] }));
				lo.x = std::min (lo.x, q.x), lo.y = std::min (lo.y, q.y), lo.z = std::min (lo.z, q.z);
				hi.x = std::max (hi.x, q.x), hi.y = std::max (hi.y, q.y), hi.z = std::max (hi.z, q.z);
			}
			any = true;
		}
		if (any) c = (lo + hi) * 0.5;
		return any;
	}
	// the first part's id as this file sets it (Selected: set elsewhere, the selection is that part alone)
	void SetPrimary (const std::string &id) { S().sel = id; Lk ().primary = id; }

	// a copy of a part (with its symmetry) on the same host, one part's length along the host's axis; a part
	// on a node: false, with what to take in hand (a node holds one part)
	bool DupOn (vdef::VesselDef &d, const std::string &part, std::vector<std::string> &ids, std::string &err, kit::NewPart &hand, int &handSym)
	{
		const vdef::Part *sp = SourceOf (d, part);
		if (!sp) { err = "no part"; return false; }
		vdef::json k = KitOf (*sp);
		kit::NewPart np;
		if (k.contains ("shape") && k["shape"].is_string ()) {
			np.type = std::string (kit::SHAPES_KIT) + "/" + k["shape"].get<std::string> ();
			if (k.contains ("params")) np.params = k["params"];
		} else if (k.contains ("type") && k["type"].is_string ()) {
			np.type = k["type"].get<std::string> ();
			if (k.contains ("size") && k["size"].is_string ()) np.size = k["size"].get<std::string> ();
			if (k.contains ("look") && k["look"].is_string ()) np.look = k["look"].get<std::string> ();
		} else { err = sp->id + " is not a kit part: duplicate it in Systems"; return false; }
		if (!Cat ().Find (np.type)) { err = sp->id + "'s part type is not installed"; return false; }
		int n = 0;
		bool mirror = false;
		for (const std::string &id : kit::SymGroup (d, sp->id)) if (const vdef::Part *q = d.FindPart (id)) { if (q->mirrorOf.empty ()) n++; else mirror = true; }
		if (!OnSurface (*sp)) {
			hand = np;
			handSym = mirror ? 1 : n == 2 ? 2 : n == 3 ? 3 : n == 4 ? 4 : n >= 6 ? 5 : 0;
			err = "on a node";
			return false;
		}
		const vdef::Part *host = d.FindPart (sp->parent);
		if (!host) { err = "no host"; return false; }
		kit::Attach at;
		at.mode = kit::Attach::SURFACE;
		at.parent = sp->parent;
		at.pos = J3 (sp->attachExtra["surface"].value ("pos", vdef::json ()), Vec3{ 0, 0, 0 });
		at.normal = J3 (sp->attachExtra["surface"].value ("normal", vdef::json ()), Vec3{ 0, 0, 1 });
		Vec3 hlo, hhi, lo, hi;
		PartBoxOf (d, *host, hlo, hhi);
		PartBoxOf (d, *sp, lo, hi);
		vdef::Placement Ph = vdef::PlacementOf (d, *host), Pp = vdef::PlacementOf (d, *sp);
		double zlo = 1e30, zhi = -1e30; // (the part's extent along the host's axis)
		for (int i = 0; i < 8; i++) {
			Vec3 q = Ph.Unapply (Pp.Apply (Vec3{ i & 1 ? hi[0] : lo[0], i & 2 ? hi[1] : lo[1], i & 4 ? hi[2] : lo[2] }));
			zlo = std::min (zlo, q[2]), zhi = std::max (zhi, q[2]);
		}
		double len = std::max (0.2, zhi - zlo) * 1.1, mid = 0.5 * (hlo[2] + hhi[2]);
		double z = at.pos[2] + (at.pos[2] > mid ? -len : len);
		if (z < hlo[2] || z > hhi[2]) z = at.pos[2] + (at.pos[2] > mid ? len : -len);
		at.pos[2] = z;
		ids = kit::AddParts (d, Cat (), np, at, std::max (1, n), mirror, &err);
		return !ids.empty ();
	}

	// Ctrl+D: each selected part (one of each symmetry) copied with its symmetry, one edit; one part alone on a
	// node: its copy in hand
	void Duplicate ()
	{
		State &s = S();
		Hangar &h = H();
		if (h.doc.readOnly) { Say ("An example ship: duplicate it to change it", true); return; }
		std::vector<std::string> set = MoveSet (h.doc.def);
		if (set.empty ()) return;
		vdef::VesselDef d = h.doc.def;
		std::vector<std::string> firsts, skipped;
		int made = 0;
		for (const std::string &id : set) {
			std::vector<std::string> ids;
			std::string err;
			kit::NewPart hand;
			int hs = 0;
			if (DupOn (d, id, ids, err, hand, hs)) { firsts.push_back (ids[0]); made += (int)ids.size (); continue; }
			if (err == "on a node" && set.size () == 1) {
				Pick (hand.type, true);
				s.hand = hand;
				s.sym = hs, s.symAuto = false;
				Say ("A copy of " + id + " in hand: click a node to place it; Esc puts it back");
				return;
			}
			if (err == "on a node") { skipped.push_back (id); continue; }
			Say ("Not duplicated: " + err, true);
			return;
		}
		if (firsts.empty ()) { Say ("Not duplicated: parts on a node take one part each - duplicate them one at a time", true); return; }
		std::string what = "Duplicated " + (set.size () > 1 ? std::to_string (set.size ()) + " parts" : set[0]) + (made > (int)firsts.size () ? " with their symmetry (" + std::to_string (made) + " parts)" : std::string ())
			+ " as " + firsts[0] + (skipped.empty () ? std::string () : "; not the parts on a node (one at a time)");
		Commit (std::move (d), what);
		SetPrimary (firsts[0]);
		s.more.assign (firsts.begin () + 1, firsts.end ());
	}
}

// =======================================================================

bool MovePart (vdef::VesselDef &def, const std::string &part, const Mat3 &R, const Vec3 &c, const Vec3 &t, std::string *err, bool rebury)
{
	return kit::MovePart (def, Cat (), part, R, c, t, err, rebury);
}

bool Hidden (const std::string &part) { return Lk ().hidden.count (part) > 0; }
int HiddenCount ()
{
	int n = 0;
	for (const std::string &id : Lk ().hidden) if (H().doc.def.FindPart (id)) n++;
	return n;
}
bool XRay () { return Lk ().xray; }
void SetXRay (bool on)
{
	Look &L = Lk ();
	if (L.xray == on) return;
	L.xray = on;
	Say (on ? "X-ray: the hull drawn see-through" : "X-ray off");
}

void ResetLook ()
{
	Look &L = Lk ();
	TakeOff (L);
	L.hidden.clear (), L.xray = false, L.doc = H().doc.path;
	S().more.clear ();
}

void ApplyLook ()
{
	Look &L = Lk ();
	Hangar &h = H();
	if (L.doc != h.doc.path) ResetLook (); // (another ship: nothing of the last one's look)
	for (auto it = L.hidden.begin (); it != L.hidden.end (); ) it = h.doc.def.FindPart (*it) ? std::next (it) : L.hidden.erase (it); // (gone: an id used again is not hidden)
	Vessel *ship = Ship ();
	if (!ship || h.respawn) return;
	// (Build's only: not on the other benches, not in the ship's picture)
	bool want = stages::GetBench () == stages::BUILD && !h.hideUi && h.shot == 0 && (L.xray || !L.hidden.empty ());
	std::string key;
	if (want) {
		key = std::to_string (h.serial) + (L.xray ? "|x|" : "||");
		for (const std::string &id : L.hidden) key += id + ",";
	}
	if (key == L.applied && (key.empty () || L.serial == h.serial)) return;
	TakeOff (L);
	if (!want) return;
	VESSEL *vi = ship->GetModuleInterface ();
	VISHANDLE *vp = oapiObjectVisualPtr ((OBJHANDLE)ship);
	if (L.xray && (!vp || !*vp)) return; // (no visual yet: next frame)
	for (const vdef::Part &p : h.doc.def.parts) {
		int idx = generic_vessel::PartMeshIndex ((OBJHANDLE)ship, p.id);
		if (idx < 0) continue;
		if (Hidden (p.id)) {
			L.vis.push_back ({ (UINT)idx, vi->GetMeshVisibilityMode ((UINT)idx) });
			vi->SetMeshVisibilityMode ((UINT)idx, MESHVIS_NEVER);
			continue;
		}
		if (!L.xray) continue;
		DEVMESHHANDLE dm = vi->GetDevMesh (*vp, (UINT)idx);
		if (!dm) continue;
		for (DWORD i = 0; i < 256; i++) {
			MATERIAL m;
			if (oapiMeshMaterial (dm, i, &m)) break;
			L.mats.push_back ({ (UINT)idx, i, m });
			m.diffuse.a = std::min (m.diffuse.a, 0.22f);
			oapiSetMaterial (dm, i, &m);
		}
	}
	L.applied = key, L.serial = h.serial;
}

// =======================================================================

void DrawGizmo (const View &v0, const Vector &cg, ImDrawList *dl, bool overView, const ImVec2 &mp)
{
	State &s = S();
	Hangar &h = H();
	Drag &g = D();
	std::vector<std::string> sel = Selected ();
	(void)s;
	if (sel.empty ()) return;
	View v = DesignView (v0, cg);
	bool dragging = g.mode == Drag::GIZMO || g.mode == Drag::BODY;
	const vdef::VesselDef &d = dragging && g.ghostOk ? g.ghost : h.doc.def;
	if (dragging && g.ghostOk) // (where they go: their outlines and their symmetry's)
		for (const std::string &sid : sel)
			for (const std::string &id : kit::SymGroup (g.ghost, sid)) DrawPartWire (v0, dl, g.ghost, id, cg, ui::Col32 (ui::ACCENT, 0.95f), 2.0f);
	Vector o;
	if (!SelCentre (d, o)) return;
	gizmo::Part hot = g.mode == Drag::NONE && overView ? gizmo::HitTest (v, o, mp) : gizmo::NONE;
	gizmo::Draw (v, dl, o, gizmo::ALL, hot, g.mode == Drag::GIZMO ? g.part : gizmo::NONE);
	if (dragging) {
		char t[96];
		if (g.mode == Drag::GIZMO && gizmo::IsRing (g.part)) snprintf (t, sizeof (t), "%+.1f°", g.shown * DEG);
		else snprintf (t, sizeof (t), "%+.2f  %+.2f  %+.2f m", g.moved.x, g.moved.y, g.moved.z);
		ui::PushFont (ui::GetFonts ().mono, ui::SIZE_SMALL);
		Label (dl, ImVec2(mp.x + ui::Px (18), mp.y + ui::Px (14)), ui::Col32 (ui::TEXT), t);
		ui::PopFont ();
	}
	ImVec2 c;
	if (gizmo::Project (v, o, c)) uianchor::Set ("build.gizmo", c.x, c.y);
}

bool GizmoClick (const ImVec2 &mp)
{
	State &s = S();
	Hangar &h = H();
	Drag &g = D();
	Vessel *ship = Ship ();
	View v0;
	if (!ship || !v0.Begin (ship)) return false;
	Vector cg = V(Cg ());
	View v = DesignView (v0, cg);
	ImGuiIO &io = ImGui::GetIO ();
	std::vector<std::string> sel = Selected ();
	if (!sel.empty ()) { // ([fix2] whatever Shift does: held from the start, Shift snaps the drag to 1 m and 15 deg)
		Vector o;
		gizmo::Part gp = SelCentre (h.doc.def, o) ? gizmo::HitTest (v, o, mp) : gizmo::NONE;
		if (gp != gizmo::NONE) {
			if (h.doc.readOnly) { Say ("An example ship: duplicate it to change it", true); return true; }
			g = Drag ();
			g.mode = Drag::GIZMO, g.part = gp, g.id = sel[0];
			g.start = PosOf (h.doc.def, sel[0]), g.origin = o;
			g.m0 = g.last = mp;
			g.before = h.doc.def;
			return true;
		}
	}
	Vector hit, n;
	// (nothing there: one click clears the selection; with Shift it is kept and the drag pans)
	if (!PickMesh (v0.Eye () + cg, v0.Ray (mp), hit, n)) { if (!io.KeyShift) SetPrimary (""), s.more.clear (); return false; }
	std::string id = PartAtVisible (h.doc.def, W(hit));
	if (id.empty ()) return false;
	if (io.KeyShift) { // [fix1] Shift-click (not on the gizmo): the part in or out of the selection
		auto it = std::find (sel.begin (), sel.end (), id);
		if (it != sel.end ()) sel.erase (it); else sel.push_back (id);
		SetPrimary (sel.empty () ? std::string () : sel[0]);
		s.more.assign (sel.empty () ? sel.end () : sel.begin () + 1, sel.end ());
		return true;
	}
	SetPrimary (id);
	s.more.clear ();
	const vdef::Part *sp = SourceOf (h.doc.def, id);
	if (sp && OnSurface (*sp) && !h.doc.readOnly) { // (it may be dragged by its body: over its host's skin)
		g = Drag ();
		g.mode = Drag::BODY_ARMED, g.id = id, g.m0 = g.last = mp;
	}
	return true;
}

bool GizmoDrag ()
{
	Drag &g = D();
	if (g.mode == Drag::NONE) return false;
	Hangar &h = H();
	ImGuiIO &io = ImGui::GetIO ();
	ImVec2 mp = io.MousePos;
	Vessel *ship = Ship ();
	View v0;
	if (!ship || !v0.Begin (ship) || !h.doc.def.FindPart (g.id)) { g.mode = Drag::NONE; return false; }
	Vector cg = V(Cg ());
	View v = DesignView (v0, cg);
	if (g.mode == Drag::BODY_ARMED) {
		if (!io.MouseDown[0]) { g.mode = Drag::NONE; return true; } // (a click: selected, nothing moved)
		float dx = mp.x - g.m0.x, dy = mp.y - g.m0.y;
		if (dx * dx + dy * dy < ui::Px (5) * ui::Px (5)) return true;
		// (the slide begins: the mount point under the mouse, less where the mouse took hold)
		const vdef::Part *sp = SourceOf (h.doc.def, g.id);
		const vdef::Part *p = h.doc.def.FindPart (g.id);
		const vdef::Part *host = sp ? h.doc.def.FindPart (sp->parent) : nullptr;
		if (!sp || !p || !host) { g.mode = Drag::NONE; return true; }
		Vec3 spv = J3 (sp->attachExtra["surface"].value ("pos", vdef::json ()), Vec3{ 0, 0, 0 });
		Vec3 S0 = vdef::PlacementOf (h.doc.def, *host).Apply (spv);
		if (!p->mirrorOf.empty ()) S0 = MV (S3, S0);
		g.s0 = V(S0);
		ImVec2 ss;
		g.off = gizmo::Project (v, g.s0, ss) ? ImVec2(ss.x - g.m0.x, ss.y - g.m0.y) : ImVec2(0, 0);
		g.before = h.doc.def;
		g.mode = Drag::BODY;
	}
	if (io.MouseDown[0]) {
		Mat3 R = I3;
		Vec3 t{ 0, 0, 0 };
		std::string key;
		if (g.mode == Drag::GIZMO) {
			if (gizmo::IsMove (g.part)) {
				Vector np = gizmo::DragMove (g.part, v, g.start, g.m0, mp, gizmo::SnapMove (io.KeyCtrl, io.KeyShift), g.origin);
				g.moved = np - g.start;
				t = W(g.moved);
			} else {
				g.angle += gizmo::DragAngle (g.part, v, g.origin, g.last, mp, 0.0);
				g.shown = gizmo::Snap (g.angle, gizmo::SnapAngle (io.KeyCtrl, io.KeyShift));
				R = AxisAngle (gizmo::Axis (g.part), g.shown);
			}
			g.last = mp;
			key = MoveKey (R, t);
			if (key != g.key) {
				g.key = key;
				g.ghost = g.before;
				g.ghostOk = MoveAll (g.ghost, R, W(g.origin), t, nullptr, false); // ([r19] task 5.2 fix2: the roots buried on letting go)
			}
		} else { // BODY: the host's skin under the mouse (its hulls)
			const vdef::Part *sp = SourceOf (g.before, g.id);
			const vdef::Part *host = sp ? g.before.FindPart (sp->parent) : nullptr;
			Vector hit;
			ImVec2 at (mp.x + g.off.x, mp.y + g.off.y);
			Vector org = gizmo::Eye (v), dir = gizmo::Ray (v, at);
			if (host) {
				const vdef::Part *p = g.before.FindPart (g.id);
				bool twin = p && !p->mirrorOf.empty ();
				// (a twin slides on the host's mirror image: the ray mirrored onto the source's side)
				Vector o2 = twin ? Vector (-org.x, org.y, org.z) : org, d2 = twin ? Vector (-dir.x, dir.y, dir.z) : dir;
				if (RayHulls (g.before, *host, o2, d2, hit)) {
					if (twin) hit.x = -hit.x;
					g.moved = hit - g.s0;
					char b[96];
					snprintf (b, sizeof (b), "%.3f %.3f %.3f", hit.x, hit.y, hit.z);
					if (b != g.key) {
						g.key = b;
						g.ghost = g.before;
						g.ghostOk = kit::SlideOnSurface (g.ghost, Cat (), g.id, W(hit), nullptr, false); // (the root buried on letting go)
						g.slideTo = hit;
					}
				}
			}
		}
		return true;
	}
	// let go: one edit
	Drag::Mode mode = g.mode;
	g.mode = Drag::NONE;
	bool moved = mode == Drag::GIZMO ? (gizmo::IsRing (g.part) ? std::fabs (g.shown) > 1e-4 : g.moved.length () > 1e-5) : g.moved.length () > 1e-4;
	if (g.ghostOk && moved) {
		char b[160];
		size_t ns = mode == Drag::GIZMO ? Selected ().size () : 1;
		std::string who = ns > 1 ? std::to_string (ns) + " parts" : g.id;
		if (mode == Drag::GIZMO && gizmo::IsRing (g.part)) snprintf (b, sizeof (b), "Turned %s %+.1f° about %c", who.c_str (), g.shown * DEG, "xyz"[gizmo::AxisIndex (g.part)]);
		else snprintf (b, sizeof (b), "%s %s by %.2f, %.2f, %.2f m", mode == Drag::BODY ? "Slid" : "Moved", who.c_str (), g.moved.x, g.moved.y, g.moved.z);
		vdef::VesselDef nd = std::move (g.ghost);
		if (mode == Drag::BODY) { // [r19] (task 5.2) the slide made again with the roots buried (once, not on every move)
			vdef::VesselDef r = g.before;
			if (kit::SlideOnSurface (r, Cat (), g.id, W(g.slideTo), nullptr, true)) nd = std::move (r);
		} else // [fix2] a gizmo move or turn: the moved parts' roots (and their copies') buried once
			for (const std::string &id : MoveSet (nd)) for (const std::string &q : kit::SymGroup (nd, id)) kit::ReburyRoots (nd, Cat (), q);
		g = Drag ();
		Commit (std::move (nd), b);
	} else g = Drag ();
	return true;
}

bool GizmoKeys ()
{
	State &s = S();
	Hangar &h = H();
	Drag &g = D();
	ImGuiIO &io = ImGui::GetIO ();
	if (g.mode != Drag::NONE && ImGui::IsKeyPressed (ImGuiKey_Escape, false)) { g = Drag (); Say ("Not moved"); return true; } // (a drag given up)
	if (io.WantTextInput || ImGui::IsAnyItemActive ()) return false;
	Look &L = Lk ();
	if (ImGui::IsKeyPressed (ImGuiKey_H, false) && io.KeyAlt && !io.KeyCtrl) {
		if (!L.hidden.empty ()) { L.hidden.clear (); Say ("Every part shown"); printf ("Creator: build: every part shown\n"); }
		return true;
	}
	std::vector<std::string> sel = Selected ();
	if (sel.empty ()) return false;
	std::string who = sel.size () > 1 ? std::to_string (sel.size ()) + " parts" : sel[0];
	if (ImGui::IsKeyPressed (ImGuiKey_H, false) && !io.KeyAlt && !io.KeyCtrl) {
		for (const std::string &id : sel) L.hidden.insert (id);
		Say ("Hidden: " + who + " (Alt+H shows every part)");
		printf ("Creator: build: hid %s\n", who.c_str ());
		SetPrimary ("");
		s.more.clear ();
		return true;
	}
	if (io.KeyCtrl && !io.KeyAlt && ImGui::IsKeyPressed (ImGuiKey_D, false)) { Duplicate (); return true; }
	Vector step;
	if (g.mode == Drag::NONE && NudgeStep (step)) {
		if (h.doc.readOnly) { Say ("An example ship: duplicate it to change it", true); return true; }
		vdef::VesselDef d = h.doc.def;
		std::string err;
		if (!MoveAll (d, I3, Vec3{ 0, 0, 0 }, W(step), &err)) { Say ("Not moved: " + err, true); return true; }
		char b[160];
		snprintf (b, sizeof (b), "Nudged %s %+.1f, %+.1f, %+.1f m", who.c_str (), step.x, step.y, step.z);
		Commit (std::move (d), b);
		return true;
	}
	return false;
}

// [fix1] the selection: its first part and the ones Shift-click added
std::vector<std::string> Selected ()
{
	State &s = S();
	Look &L = Lk ();
	const vdef::VesselDef &d = H().doc.def;
	if (s.sel != L.primary) s.more.clear (), L.primary = s.sel; // (set elsewhere - the tree, a placement: that part alone)
	std::vector<std::string> out;
	auto ok = [&](const std::string &id) { return !id.empty () && d.FindPart (id) && !Hidden (id) && std::find (out.begin (), out.end (), id) == out.end (); };
	if (ok (s.sel)) out.push_back (s.sel);
	for (const std::string &id : s.more) if (ok (id)) out.push_back (id);
	return out;
}

void RemoveSelection (bool confirm)
{
	State &s = S();
	Hangar &h = H();
	if (h.doc.readOnly) return;
	std::vector<std::string> sel = Selected ();
	if (sel.empty ()) return;
	std::vector<std::string> all; // (each selected part's symmetry)
	for (const std::string &id : sel) for (const std::string &q : kit::SymGroup (h.doc.def, id)) if (std::find (all.begin (), all.end (), q) == all.end ()) all.push_back (q);
	vdef::VesselDef c = h.doc.def;
	size_t n0 = c.parts.size ();
	for (const std::string &id : all) if (c.FindPart (id)) kit::RemovePart (c, Cat (), id);
	int gone = (int)(n0 - c.parts.size ());
	if (!confirm) { // (several parts: always asked first)
		s.askDel = sel[0], s.askCount = gone, s.askMulti = (int)sel.size (), s.askRoot.clear (), s.askKeep = 0, s.askOnly = 0;
		return;
	}
	s.askDel.clear (), s.askMulti = 0;
	h.NoteRemoval (all);
	ReplaceDef (h.doc.def, std::move (c));
	Say ("Removed " + std::to_string (sel.size ()) + " selected parts" + (gone > (int)sel.size () ? " and " + std::to_string (gone - (int)sel.size ()) + " more" : std::string ()));
	printf ("Creator: build: removed %zu selected parts (%d in all)\n", sel.size (), gone);
	SetPrimary ("");
	s.more.clear ();
	Edited ();
}

} // namespace build
} // namespace creator
