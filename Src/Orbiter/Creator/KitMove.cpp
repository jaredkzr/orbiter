// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [gizmo19] Creator mode: the kit model's moves of placed parts (Kit.h; design 19, 6.3) - a rigid move of a
// part with the parts of its symmetry (each its own image of the move: a mirror twin's source mirrored,
// radial copies turned about their host's axis), what hangs from them with them, a part on a surface keeping
// its place on it; and a slide over a host's skin (MoveOnSurface) of a part and its symmetry. Pure: unit
// tested in Creator.Kit ("[gizmo19]"); the Build workbench's gizmo, nudge keys and body drag call them.
// =======================================================================

#include "Kit.h"
#include "Model.h" // (ReplaceDef)
#include <cmath>

namespace creator {
namespace kit {

using vdef::Mat3;

namespace {
	const Mat3 S3{ -1, 0, 0, 0, 1, 0, 0, 0, 1 }; // (the mirror in x = 0)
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
	Vec3 Rigid (const Mat3 &R, const Vec3 &c, const Vec3 &t, const Vec3 &x) { return Add (Add (MV (R, Sub (x, c)), c), t); }
	Vec3 J3 (const vdef::json &j, const Vec3 &def)
	{
		if (!j.is_array () || j.size () != 3) return def;
		Vec3 r;
		for (int i = 0; i < 3; i++) r[i] = j[i].is_number () ? j[i].get<double> () : def[i];
		return r;
	}
	const vdef::Part *SourceOf (const vdef::VesselDef &d, const std::string &part)
	{
		const vdef::Part *p = d.FindPart (part);
		if (p && !p->mirrorOf.empty ()) p = d.FindPart (p->mirrorOf);
		return p;
	}
	bool OnSurface (const vdef::Part &p) { return !p.parent.empty () && p.attachExtra.contains ("surface"); }

	// the parts a move of src applies to: src and the others of its symmetry (not mirror twins: they follow)
	std::vector<std::string> Movers (const vdef::VesselDef &d, const std::string &src)
	{
		std::vector<std::string> out{ src };
		for (const std::string &id : SymGroup (d, src)) {
			const vdef::Part *p = d.FindPart (id);
			if (p && p->mirrorOf.empty () && id != src) out.push_back (id);
		}
		return out;
	}

	// a body's slide: the selected part's mount point to S2 (design frame), the parts of its symmetry with it
	// (radial copies on the same host: turned about its axis; others: the move's image), by kit::MoveOnSurface
	bool SlideImpl (vdef::VesselDef &d, const Catalogue &cat, const std::string &part, const Vec3 &S2in, std::string *err, bool rebury)
	{
		const vdef::Part *p = d.FindPart (part);
		const vdef::Part *sp = SourceOf (d, part);
		if (!p || !sp || !OnSurface (*sp)) { if (err) *err = "not on a surface"; return false; }
		Vec3 S2 = S2in;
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
			if (!MoveOnSurface (d, cat, id, target, err, rebury)) { ReplaceDef (d, std::move (before)); return false; }
		}
		return true;
	}

}

bool SlideOnSurface (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const Vec3 &mount, std::string *err, bool rebury)
{
	return SlideImpl (def, cat, part, mount, err, rebury);
}

bool MovePart (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const Mat3 &R0, const Vec3 &c0, const Vec3 &t0, std::string *err, bool rebury)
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
	for (const std::string &id : movers) PlaceChildren (def, id, before);
	bool kitShip = false;
	for (const vdef::Part &x : def.parts) if (IsKitPart (def, x.id) || IsShapePart (def, x.id)) kitShip = true;
	if (kitShip) Rewire (def, cat); // (the elements the parts made, moved with them)
	if (rebury) for (const std::string &id : movers) ReburyRoots (def, cat, id); // [r19] (task 5.2 fix2: moved or turned, its root buried again)
	return true;
}

} // namespace kit
} // namespace creator
