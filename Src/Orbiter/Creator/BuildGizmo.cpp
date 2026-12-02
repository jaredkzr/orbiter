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

	struct Look {
		std::set<std::string> hidden;
		bool xray = false;
		std::string applied;       // what was put on the live ship (its serial, the hidden parts, X-ray)
	};
	Look &Lk () { static Look l; return l; }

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

	// the parts a move of src applies to: src and the others of its symmetry (not mirror twins: they follow)
	std::vector<std::string> Movers (const vdef::VesselDef &d, const std::string &src)
	{
		std::vector<std::string> out{ src };
		for (const std::string &id : kit::SymGroup (d, src)) {
			const vdef::Part *p = d.FindPart (id);
			if (p && p->mirrorOf.empty () && id != src) out.push_back (id);
		}
		return out;
	}

	// a body's slide: the selected part's mount point to S2 (design frame), the parts of its symmetry with it
	// (radial copies on the same host: turned about its axis; others: the move's image), by kit::MoveOnSurface
	bool Slide (vdef::VesselDef &d, const std::string &part, const Vector &S2in, std::string *err)
	{
		const vdef::Part *p = d.FindPart (part);
		const vdef::Part *sp = SourceOf (d, part);
		if (!p || !sp || !OnSurface (*sp)) { if (err) *err = "not on a surface"; return false; }
		Vec3 S2 = W(S2in);
		if (!p->mirrorOf.empty ()) S2 = MV (S3, S2);
		const vdef::Part *host = d.FindPart (sp->parent);
		if (!host) return false;
		vdef::Placement Ph = vdef::PlacementOf (d, *host);
		Vec3 old = J3 (sp->attachExtra["surface"].value ("pos", vdef::json ()), Vec3{ 0, 0, 0 });
		Vec3 nl = Ph.Unapply (S2);
		Vec3 dS = Sub (S2, Ph.Apply (old));
		double a0 = std::atan2 (old[1], old[0]);
		Mat3 Rs = vdef::RotationDeg (sp->rot);
		std::string src = sp->id, hostId = sp->parent;
		vdef::VesselDef before = d;
		for (const std::string &id : Movers (before, src)) {
			const vdef::Part *q = before.FindPart (id);
			if (!q || !OnSurface (*q)) continue;
			Vec3 qs = J3 (q->attachExtra["surface"].value ("pos", vdef::json ()), Vec3{ 0, 0, 0 });
			Vec3 target;
			if (id == src) target = nl;
			else if (q->parent == hostId) {
				double th = std::atan2 (qs[1], qs[0]) - a0, c = std::cos (th), s = std::sin (th);
				target = Vec3{ c * nl[0] - s * nl[1], s * nl[0] + c * nl[1], nl[2] };
			} else {
				const vdef::Part *qh = before.FindPart (q->parent);
				if (!qh) continue;
				vdef::Placement Pq = vdef::PlacementOf (before, *qh);
				Mat3 M = Mul (vdef::RotationDeg (q->rot), Tr (Rs));
				target = Pq.Unapply (Add (Pq.Apply (qs), MV (M, dS)));
			}
			if (!kit::MoveOnSurface (d, Cat (), id, target, err)) { ReplaceDef (d, std::move (before)); return false; }
		}
		return true;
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

	void Duplicate ()
	{
		State &s = S();
		Hangar &h = H();
		if (h.doc.readOnly) { Say ("An example ship: duplicate it to change it", true); return; }
		const vdef::Part *sp = SourceOf (h.doc.def, s.sel);
		if (!sp) return;
		vdef::json k = KitOf (*sp);
		kit::NewPart np;
		if (k.contains ("shape") && k["shape"].is_string ()) {
			np.type = std::string (kit::SHAPES_KIT) + "/" + k["shape"].get<std::string> ();
			if (k.contains ("params")) np.params = k["params"];
		} else if (k.contains ("type") && k["type"].is_string ()) {
			np.type = k["type"].get<std::string> ();
			if (k.contains ("size") && k["size"].is_string ()) np.size = k["size"].get<std::string> ();
			if (k.contains ("look") && k["look"].is_string ()) np.look = k["look"].get<std::string> ();
		} else { Say ("Not a kit part: duplicate it in Systems", true); return; }
		if (!Cat ().Find (np.type)) { Say ("Its part type is not installed", true); return; }
		std::vector<std::string> group = kit::SymGroup (h.doc.def, sp->id);
		int n = 0;
		bool mirror = false;
		for (const std::string &id : group) if (const vdef::Part *q = h.doc.def.FindPart (id)) { if (q->mirrorOf.empty ()) n++; else mirror = true; }
		if (!OnSurface (*sp)) { // (a node holds one part: the copy in hand, to click onto a node)
			Pick (np.type, true);
			s.hand = np;
			s.sym = mirror ? 1 : n == 2 ? 2 : n == 3 ? 3 : n == 4 ? 4 : n >= 6 ? 5 : 0;
			Say ("A copy of " + sp->id + " in hand: click a node to place it; Esc puts it back");
			return;
		}
		// on a surface: on the same host, one part's length along the host's axis (towards its middle)
		const vdef::Part *host = h.doc.def.FindPart (sp->parent);
		if (!host) return;
		kit::Attach at;
		at.mode = kit::Attach::SURFACE;
		at.parent = sp->parent;
		at.pos = J3 (sp->attachExtra["surface"].value ("pos", vdef::json ()), Vec3{ 0, 0, 0 });
		at.normal = J3 (sp->attachExtra["surface"].value ("normal", vdef::json ()), Vec3{ 0, 0, 1 });
		Vec3 hlo, hhi, lo, hi;
		PartBoxOf (h.doc.def, *host, hlo, hhi);
		PartBoxOf (h.doc.def, *sp, lo, hi);
		vdef::Placement Ph = vdef::PlacementOf (h.doc.def, *host), Pp = vdef::PlacementOf (h.doc.def, *sp);
		double zlo = 1e30, zhi = -1e30; // (the part's extent along the host's axis)
		for (int i = 0; i < 8; i++) {
			Vec3 q = Ph.Unapply (Pp.Apply (Vec3{ i & 1 ? hi[0] : lo[0], i & 2 ? hi[1] : lo[1], i & 4 ? hi[2] : lo[2] }));
			zlo = std::min (zlo, q[2]), zhi = std::max (zhi, q[2]);
		}
		double len = std::max (0.2, zhi - zlo) * 1.1, mid = 0.5 * (hlo[2] + hhi[2]);
		double z = at.pos[2] + (at.pos[2] > mid ? -len : len);
		if (z < hlo[2] || z > hhi[2]) z = at.pos[2] + (at.pos[2] > mid ? len : -len);
		at.pos[2] = z;
		vdef::VesselDef d = h.doc.def;
		std::string err;
		std::vector<std::string> ids = kit::AddParts (d, Cat (), np, at, std::max (1, n), mirror, &err);
		if (ids.empty ()) { Say ("Not duplicated: " + err, true); return; }
		std::string was = s.sel;
		Commit (std::move (d), "Duplicated " + was + (ids.size () > 1 ? " with its symmetry (" + std::to_string (ids.size ()) + " parts)" : std::string ()) + " as " + ids[0]);
		s.sel = ids[0];
	}
}

// =======================================================================

bool MovePart (vdef::VesselDef &def, const std::string &part, const Mat3 &R0, const Vec3 &c0, const Vec3 &t0, std::string *err)
{
	const vdef::Part *p = def.FindPart (part);
	const vdef::Part *sp = SourceOf (def, part);
	if (!p || !sp) { if (err) *err = "no part \"" + part + "\""; return false; }
	Mat3 R = R0;
	Vec3 c = c0, t = t0;
	if (!p->mirrorOf.empty ()) R = Mul (S3, Mul (R0, S3)), c = MV (S3, c0), t = MV (S3, t0); // (a mirror twin: its source, mirrored)
	std::string src = sp->id;
	vdef::VesselDef before = def;
	Mat3 Rs = vdef::RotationDeg (sp->rot);
	Vec3 Ps = sp->pos;
	std::vector<std::string> movers = Movers (before, src);
	for (const std::string &id : movers) {
		vdef::Part *q = nullptr;
		for (vdef::Part &x : def.parts) if (x.id == id) q = &x;
		if (!q) continue;
		Mat3 Rq = vdef::RotationDeg (q->rot);
		Mat3 M = Mul (Rq, Tr (Rs)); // (src's frame to q's: its image in the symmetry)
		Mat3 Rm = Mul (M, Mul (R, Tr (M)));
		Vec3 cm = Add (q->pos, MV (M, Sub (c, Ps))), tm = MV (M, t);
		Vec3 np = Rigid (Rm, cm, tm, q->pos);
		Vec3 rot;
		double sc = 1;
		if (!vdef::FromLinear (Mul (Rm, Rq), rot, sc)) { ReplaceDef (def, std::move (before)); if (err) *err = "the turn could not be made"; return false; }
		for (int i = 0; i < 3; i++) q->pos[i] = Rn (np[i], 1e5), q->rot[i] = Rn (rot[i], 1e4);
		if (OnSurface (*q)) { // (its place on the host's surface follows: kit::MoveOnSurface and a resize keep it)
			const vdef::Part *host = before.FindPart (q->parent);
			if (host) {
				vdef::Placement Ph = vdef::PlacementOf (before, *host);
				vdef::json &sf = q->attachExtra["surface"];
				Vec3 spv = J3 (sf.value ("pos", vdef::json ()), Vec3{ 0, 0, 0 }), sn = J3 (sf.value ("normal", vdef::json ()), Vec3{ 0, 0, 1 });
				Vec3 s2 = Ph.Unapply (Rigid (Rm, cm, tm, Ph.Apply (spv)));
				Vec3 n2 = Ph.UnapplyDir (MV (Rm, Ph.ApplyDir (sn)));
				double nl = std::sqrt (n2[0] * n2[0] + n2[1] * n2[1] + n2[2] * n2[2]);
				if (nl > 1e-9) for (double &x : n2) x /= nl;
				sf["pos"] = vdef::json::array ({ Rn (s2[0], 1e5), Rn (s2[1], 1e5), Rn (s2[2], 1e5) });
				sf["normal"] = vdef::json::array ({ Rn (n2[0], 1e6), Rn (n2[1], 1e6), Rn (n2[2], 1e6) });
			}
		}
	}
	for (const std::string &id : movers) kit::PlaceChildren (def, id, before);
	bool kitShip = false;
	for (const vdef::Part &x : def.parts) if (kit::IsKitPart (def, x.id) || kit::IsShapePart (def, x.id)) kitShip = true;
	if (kitShip) kit::Rewire (def, Cat ()); // (the elements the parts made, moved with them)
	return true;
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
	if (!on) H().respawn = true; // (the meshes as made: the ship spawned again)
	Say (on ? "X-ray: the hull drawn see-through" : "X-ray off");
}

void ApplyLook ()
{
	Look &L = Lk ();
	Hangar &h = H();
	Vessel *ship = Ship ();
	if (!ship || h.respawn) return;
	std::string key = std::to_string (h.serial) + (L.xray ? "|x|" : "||");
	for (const std::string &id : L.hidden) key += id + ",";
	if (key == L.applied) return;
	VESSEL *vi = ship->GetModuleInterface ();
	VISHANDLE *vp = oapiObjectVisualPtr ((OBJHANDLE)ship);
	if (L.xray && (!vp || !*vp)) return; // (no visual yet: next frame)
	for (const vdef::Part &p : h.doc.def.parts) {
		int idx = generic_vessel::PartMeshIndex ((OBJHANDLE)ship, p.id);
		if (idx < 0) continue;
		if (Hidden (p.id)) { vi->SetMeshVisibilityMode ((UINT)idx, MESHVIS_NEVER); continue; }
		if (!L.xray) continue;
		DEVMESHHANDLE dm = vi->GetDevMesh (*vp, (UINT)idx);
		if (!dm) continue;
		for (DWORD i = 0; i < 256; i++) {
			MATERIAL m;
			if (oapiMeshMaterial (dm, i, &m)) break;
			m.diffuse.a = std::min (m.diffuse.a, 0.22f);
			oapiSetMaterial (dm, i, &m);
		}
	}
	L.applied = key;
}

// =======================================================================

void DrawGizmo (const View &v0, const Vector &cg, ImDrawList *dl, bool overView, const ImVec2 &mp)
{
	State &s = S();
	Hangar &h = H();
	Drag &g = D();
	if (s.sel.empty () || Hidden (s.sel) || !h.doc.def.FindPart (s.sel)) return;
	View v = DesignView (v0, cg);
	bool dragging = g.mode == Drag::GIZMO || g.mode == Drag::BODY;
	const vdef::VesselDef &d = dragging && g.ghostOk ? g.ghost : h.doc.def;
	if (dragging && g.ghostOk) // (where it goes: its outline and its symmetry's)
		for (const std::string &id : kit::SymGroup (g.ghost, g.id)) DrawPartWire (v0, dl, g.ghost, id, cg, ui::Col32 (ui::ACCENT, 0.95f), 2.0f);
	Vector o;
	if (!Centre (d, s.sel, o)) return;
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
	if (!s.sel.empty () && !Hidden (s.sel) && h.doc.def.FindPart (s.sel)) {
		Vector o;
		gizmo::Part gp = Centre (h.doc.def, s.sel, o) ? gizmo::HitTest (v, o, mp) : gizmo::NONE;
		if (gp != gizmo::NONE) {
			if (h.doc.readOnly) { Say ("An example ship: duplicate it to change it", true); return true; }
			g = Drag ();
			g.mode = Drag::GIZMO, g.part = gp, g.id = s.sel;
			g.start = PosOf (h.doc.def, s.sel), g.origin = o;
			g.m0 = g.last = mp;
			g.before = h.doc.def;
			return true;
		}
	}
	Vector hit, n;
	if (!PickMesh (v0.Eye () + cg, v0.Ray (mp), hit, n)) { s.sel.clear (); return false; }
	std::string id = PartAtVisible (h.doc.def, W(hit));
	if (id.empty ()) return false;
	s.sel = id;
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
				g.ghostOk = MovePart (g.ghost, g.id, R, W(g.origin), t);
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
						g.ghostOk = Slide (g.ghost, g.id, hit, nullptr);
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
		if (mode == Drag::GIZMO && gizmo::IsRing (g.part)) snprintf (b, sizeof (b), "Turned %s %+.1f° about %c", g.id.c_str (), g.shown * DEG, "xyz"[gizmo::AxisIndex (g.part)]);
		else snprintf (b, sizeof (b), "%s %s by %.2f, %.2f, %.2f m", mode == Drag::BODY ? "Slid" : "Moved", g.id.c_str (), g.moved.x, g.moved.y, g.moved.z);
		vdef::VesselDef nd = std::move (g.ghost);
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
		if (!L.hidden.empty ()) { L.hidden.clear (); h.respawn = true; Say ("Every part shown"); printf ("Creator: build: every part shown\n"); }
		return true;
	}
	if (s.sel.empty () || !h.doc.def.FindPart (s.sel)) return false;
	if (ImGui::IsKeyPressed (ImGuiKey_H, false) && !io.KeyAlt && !io.KeyCtrl) {
		L.hidden.insert (s.sel);
		Say ("Hidden: " + s.sel + " (Alt+H shows every part)");
		printf ("Creator: build: hid %s\n", s.sel.c_str ());
		s.sel.clear ();
		return true;
	}
	if (io.KeyCtrl && !io.KeyAlt && ImGui::IsKeyPressed (ImGuiKey_D, false)) { Duplicate (); return true; }
	Vector step;
	if (g.mode == Drag::NONE && NudgeStep (step)) {
		if (h.doc.readOnly) { Say ("An example ship: duplicate it to change it", true); return true; }
		vdef::VesselDef d = h.doc.def;
		std::string err;
		if (!MovePart (d, s.sel, I3, Vec3{ 0, 0, 0 }, W(step), &err)) { Say ("Not moved: " + err, true); return true; }
		char b[128];
		snprintf (b, sizeof (b), "Nudged %s %+.1f, %+.1f, %+.1f m", s.sel.c_str (), step.x, step.y, step.z);
		Commit (std::move (d), b);
		return true;
	}
	return false;
}

} // namespace build
} // namespace creator
