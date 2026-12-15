// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// Creator mode: the kit model (Kit.h): kit parts made, resized, removed and
// wired into the ship. The rules are in Doc/PartKit.md, "Parts in a ship";
// Utils/PartKit/pilotdef.py follows the same rules.

#include "Kit.h"
#include "VesselDefStack.h" // [r19] (the stack's members: a crossfeed)
#include "Model.h" // [impl17] (ReplaceDef)
#include "CockpitModel.h" // [cockpit] (a pod's default panel)
#include "PartsAero.h" // [shape-edit]
#include "Tech.h" // [r19]
#include "Calc.h" // [r19]
#include <algorithm>
#include <cctype>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <set>

namespace creator {
namespace kit {

using vdef::VesselDef;
using vdef::Part;
using vdef::Placement;
using vdef::Mat3;

namespace {

	// ---- small helpers -------------------------------------------------------

	const char *const KIT_FIELDS[] = { "mesh", "mass", "cg", "inertia", "collision", "nodes", "drag", "structure" };
	const char *const EDITABLE[] = { "mass", "cg", "inertia", "drag", "structure" };
	const char *const LISTS[] = { "tanks", "thrusters", "lights", "docks", "animations", "actions" };

	std::string Str (const json &j, const char *k)
	{
		return j.is_object () && j.contains (k) && j[k].is_string () ? j[k].get<std::string> () : std::string ();
	}
	double Num (const json &j, const char *k, double def = 0)
	{
		return j.is_object () && j.contains (k) && j[k].is_number () ? j[k].get<double> () : def;
	}
	double Rn (double x, double q)
	{
		double r = std::round (x * q) / q;
		return r == 0 ? 0.0 : r;
	}
	Vec3 V3 (const json &a, const Vec3 &def = Vec3{ 0, 0, 0 })
	{
		if (!a.is_array () || a.size () < 3 || !a[0].is_number () || !a[1].is_number () || !a[2].is_number ()) return def;
		return { a[0].get<double> (), a[1].get<double> (), a[2].get<double> () };
	}
	json J3 (const Vec3 &v, double q) { return json::array ({ Rn (v[0], q), Rn (v[1], q), Rn (v[2], q) }); }

	Vec3 Add (const Vec3 &a, const Vec3 &b) { return { a[0] + b[0], a[1] + b[1], a[2] + b[2] }; }
	Vec3 Sub (const Vec3 &a, const Vec3 &b) { return { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
	Vec3 Mul (const Vec3 &a, double f) { return { a[0] * f, a[1] * f, a[2] * f }; }
	double Dot (const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
	Vec3 Cross (const Vec3 &a, const Vec3 &b) { return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }
	double Len (const Vec3 &a) { return std::sqrt (Dot (a, a)); }
	Vec3 Unit (const Vec3 &a) { double l = Len (a); return l > 0 ? Mul (a, 1.0 / l) : Vec3{ 0, 0, 1 }; }
	Vec3 MV (const Mat3 &m, const Vec3 &v)
	{
		return { m[0] * v[0] + m[1] * v[1] + m[2] * v[2], m[3] * v[0] + m[4] * v[1] + m[5] * v[2], m[6] * v[0] + m[7] * v[1] + m[8] * v[2] };
	}
	Mat3 MM (const Mat3 &a, const Mat3 &b)
	{
		Mat3 r{};
		for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
			double s = 0;
			for (int k = 0; k < 3; k++) s += a[i * 3 + k] * b[k * 3 + j];
			r[i * 3 + j] = s;
		}
		return r;
	}
	Mat3 Tr (const Mat3 &a) { return { a[0], a[3], a[6], a[1], a[4], a[7], a[2], a[5], a[8] }; }
	// a unit vector perpendicular to d
	Vec3 Perp (const Vec3 &d0)
	{
		Vec3 d = Unit (d0);
		Vec3 c = std::fabs (d[1]) < 0.9 ? Vec3{ 0, 1, 0 } : Vec3{ 0, 0, 1 };
		return Unit (Sub (c, Mul (d, Dot (c, d))));
	}
	// v turned about the unit axis a by deg
	Vec3 Turn (const Vec3 &v, const Vec3 &a, double deg)
	{
		double t = deg * 3.14159265358979323846 / 180.0, c = std::cos (t), s = std::sin (t);
		return Add (Add (Mul (v, c), Mul (Cross (a, v), s)), Mul (a, Dot (a, v) * (1 - c)));
	}
	// the rotation taking the frame (a1, a2) onto (b1, b2) (each made orthonormal, a1 and b1 kept)
	Mat3 Align (const Vec3 &a1_, const Vec3 &a2_, const Vec3 &b1_, const Vec3 &b2_)
	{
		Vec3 a1 = Unit (a1_), a2 = Unit (Sub (a2_, Mul (a1, Dot (a1, a2_)))), a3 = Cross (a1, a2);
		Vec3 b1 = Unit (b1_), b2 = Unit (Sub (b2_, Mul (b1, Dot (b1, b2_)))), b3 = Cross (b1, b2);
		Mat3 A{ a1[0], a2[0], a3[0], a1[1], a2[1], a3[1], a1[2], a2[2], a3[2] };
		Mat3 B{ b1[0], b2[0], b3[0], b1[1], b2[1], b3[1], b1[2], b2[2], b3[2] };
		return MM (B, Tr (A));
	}

	json Kit (const Part &p) { return p.extra.contains ("kit") && p.extra["kit"].is_object () ? p.extra["kit"] : json (); }
	bool Has (const std::vector<std::string> &v, const std::string &s) { return std::find (v.begin (), v.end (), s) != v.end (); }
	std::vector<std::string> StrList (const json &j)
	{
		std::vector<std::string> r;
		if (j.is_array ()) for (const json &x : j) if (x.is_string ()) r.push_back (x.get<std::string> ());
		if (j.is_string ()) r.push_back (j.get<std::string> ());
		return r;
	}

	json DocOf (const VesselDef &def) { return vdef::ToJson (def); }
	bool FromDoc (const json &doc, VesselDef &def)
	{
		VesselDef d;
		std::vector<vdef::Finding> f;
		if (!vdef::Parse (vdef::Dump (doc), d, f)) return false;
		ReplaceDef (def, std::move (d)); // [impl17] (the old parts kept to the panels' frame's end: they may point into them)
		return true;
	}
	// a document as the definition writes it (defaults left out, numbers as read)
	json Canon (const json &doc)
	{
		VesselDef d;
		std::vector<vdef::Finding> f;
		if (!vdef::Parse (vdef::Dump (doc), d, f)) return doc;
		return vdef::ToJson (d);
	}
	Part *FindPartMut (VesselDef &def, const std::string &id)
	{
		for (Part &p : def.parts) if (p.id == id) return &p;
		return nullptr;
	}
	int PartIndex (const VesselDef &def, const std::string &id)
	{
		for (size_t i = 0; i < def.parts.size (); i++) if (def.parts[i].id == id) return (int)i;
		return -1;
	}

	// a node of a part file's size, as a definition's
	vdef::Node NodeOf (const json &n)
	{
		vdef::Node r;
		r.id = Str (n, "id");
		r.pos = V3 (n.value ("pos", json ()));
		r.dir = V3 (n.value ("dir", json ()), Vec3{ 0, 0, 1 });
		if (n.contains ("up")) r.up = V3 (n["up"]);
		if (n.contains ("size") && n["size"].is_number ()) r.size = n["size"].get<double> ();
		return r;
	}
	const json *EntryNode (const json &e, const std::string &id)
	{
		if (!e.contains ("nodes")) return nullptr;
		for (const json &n : e["nodes"]) if (Str (n, "id") == id) return &n;
		return nullptr;
	}
	// a size's mount node (kind "mount", else its first)
	const json *MountNode (const json &e)
	{
		if (!e.contains ("nodes") || !e["nodes"].is_array () || e["nodes"].empty ()) return nullptr;
		for (const json &n : e["nodes"]) if (Str (n, "kind") == "mount") return &n;
		return &e["nodes"][0];
	}
	// [r19] (task 5.2; design 19, 6.3) the node a part is seated on a surface by: a loft tagged "surface" (a canopy, a
	// nacelle) by its base - its skin's lowest point half way along (of its hulls), facing down (-y), its axis (+z)
	// along the host's - so that it sticks where it is dropped (its own nodes are its ends: a nacelle's open end is
	// for an engine); any other part by its mount node (MountNode). False: none
	bool SurfaceNode (const json &e, bool loftBase, vdef::Node &out)
	{
		if (loftBase && e.contains ("hulls") && e["hulls"].is_array ()) {
			double ylo = 1e30, zlo = 1e30, zhi = -1e30;
			for (const json &h : e["hulls"]) for (const json &q : h) { Vec3 v = V3 (q); ylo = std::min (ylo, v[1]), zlo = std::min (zlo, v[2]), zhi = std::max (zhi, v[2]); }
			if (ylo < 1e29) {
				out = vdef::Node ();
				out.id = "base", out.pos = Vec3{ 0, ylo, 0.5 * (zlo + zhi) }, out.dir = Vec3{ 0, -1, 0 }, out.up = Vec3{ 0, 0, 1 };
				return true;
			}
		}
		const json *m = MountNode (e);
		if (!m) return false;
		out = NodeOf (*m);
		return true;
	}
	// [r19] (task 5.2) a loft that sits on a hull's surface by its base (its kit key or entry tagged "surface")
	bool LoftOnSurface (const json &keyOrEntry) { return Str (keyOrEntry, "shape") == "loft" && keyOrEntry.value ("surface", false); }

	// ---- a part's values from the kit ------------------------------------------

	// The kit's values of a part (2.7): its mesh, a copy of mass, cg, inertia, hulls, nodes, drag, structure
	json KitValues (const json &e)
	{
		json p = json::object ();
		if (e.contains ("mesh")) p["mesh"] = e["mesh"];
		if (e.contains ("mass")) p["mass"] = e["mass"];
		if (e.contains ("cg")) p["cg"] = e["cg"];
		p["inertia"] = e.contains ("inertia") ? e["inertia"] : json ("auto");
		if (e.contains ("hulls") && e["hulls"].is_array () && !e["hulls"].empty ()) p["collision"] = json{ { "hulls", e["hulls"] } };
		if (e.contains ("nodes") && e["nodes"].is_array () && !e["nodes"].empty ()) {
			json l = json::array ();
			for (const json &n : e["nodes"]) {
				json y = json::object ();
				for (const char *k : { "id", "pos", "dir", "up", "size" }) if (n.contains (k)) y[k] = n[k];
				l.push_back (y);
			}
			p["nodes"] = l;
		}
		if (e.contains ("drag")) p["drag"] = e["drag"];
		if (e.contains ("structure")) p["structure"] = e["structure"];
		return p;
	}
	// [accfixD] fix 1 a kit part's entry as its part has it: the size's, with the side node made when it was hung by its side
	// (its kit key's "side")
	json WithSide (json e, const json &k)
	{
		if (e.is_null () || !k.is_object () || !k.value ("side", false) || HasSideNode (e)) return e;
		json sn = SideNode (e);
		if (!sn.is_null ()) { if (!e.contains ("nodes")) e["nodes"] = json::array (); e["nodes"].push_back (sn); }
		return e;
	}
	json KitEntry (const Catalogue &cat, const Type &t, const json &k, const std::string &size, const std::string &look) { return WithSide (cat.Entry (t, size, look), k); }
	// [accfixD] fix 1 a body that may hang by its side on a side node: a body of revolution or a loft; a kit part with stack nodes
	// both ways along its axis (a tank, a booster's case; not a panel, plate or box)
	bool SideBody (const Type &t, const json &e)
	{
		if (IsShapeType (t)) { const std::string k = ShapeKind (t); return k == "revolution" || k == "loft"; }
		if (!e.contains ("nodes") || !e["nodes"].is_array ()) return false;
		bool aft = false, fwd = false;
		for (const json &n : e["nodes"]) {
			const std::string kind = Str (n, "kind");
			if (!kind.empty () && kind != "stack") continue;
			const Vec3 d = V3 (n.value ("dir", json ()), Vec3{ 0, 0, 1 });
			if (d[2] < -0.99) aft = true;
			if (d[2] > 0.99) fwd = true;
		}
		return aft && fwd;
	}

	// those values as the definition writes them (to compare with a part's)
	json CanonPart (const json &values)
	{
		json p = values;
		p["id"] = "x";
		json doc = json{ { "format", 1 }, { "class", "x" }, { "parts", json::array ({ p }) } };
		json c = Canon (doc);
		return c["parts"][0];
	}
	json KitKey (const Type &t, const json &e, const std::string &look, const std::string &sym)
	{
		json k = json::object ();
		k["type"] = t.Key ();
		k["size"] = Str (e, "id");
		k["version"] = t.version;
		if (!look.empty ()) k["look"] = look;
		if (!sym.empty ()) k["sym"] = sym;
		return k;
	}

	// ---- placing ---------------------------------------------------------------

	Mat3 RotOf (const Part &p) { return vdef::RotationDeg (p.rot); }
	void SetPlace (Part &p, const Vec3 &pos, const Mat3 &R)
	{
		Vec3 rot{};
		double s = 1;
		if (!vdef::FromLinear (R, rot, s)) rot = Vec3{ 0, 0, 0 };
		for (int i = 0; i < 3; i++) { p.pos[i] = Rn (pos[i], 1e5); p.rot[i] = Rn (rot[i], 1e4); }
	}
	// where a part sits whose node cn meets the parent's node pn (keepR: its rotation as it is)
	void SeatOnNode (const Placement &P, const vdef::Node &pn, const vdef::Node &cn, const Mat3 *keepR, double roll, Vec3 &pos, Mat3 &R)
	{
		Vec3 Np = P.Apply (pn.pos), Dp = Unit (P.ApplyDir (pn.dir));
		if (keepR) R = *keepR;
		else {
			Vec3 Up = Unit (P.ApplyDir (pn.up ? *pn.up : Perp (pn.dir)));
			Up = Unit (Sub (Up, Mul (Dp, Dot (Up, Dp))));
			if (roll != 0) Up = Turn (Up, Dp, roll);
			R = Align (cn.dir, cn.up ? *cn.up : Perp (cn.dir), Mul (Dp, -1), Up);
		}
		pos = Sub (Np, MV (R, cn.pos));
	}
	// where a part sits whose mount node m is on the parent's surface at sp, normal sn (the parent's frame)
	void SeatOnSurface (const Placement &P, const Vec3 &sp, const Vec3 &sn, const vdef::Node &m, const Mat3 *keepR, double roll, Vec3 &pos, Mat3 &R)
	{
		Vec3 S = P.Apply (sp), N = Unit (P.ApplyDir (sn));
		if (keepR) R = *keepR;
		else {
			Vec3 h = P.ApplyDir (Vec3{ 0, 0, 1 });
			h = Sub (h, Mul (N, Dot (h, N)));
			if (Len (h) < 1e-6) { h = P.ApplyDir (Vec3{ 0, 1, 0 }); h = Sub (h, Mul (N, Dot (h, N))); }
			h = Unit (h);
			if (roll != 0) h = Turn (h, N, roll);
			R = Align (m.dir, m.up ? *m.up : Perp (m.dir), Mul (N, -1), h);
		}
		pos = Sub (S, MV (R, m.pos));
	}
	const vdef::Node *PartNode (const Part &p, const std::string &id)
	{
		for (const vdef::Node &n : p.nodes) if (n.id == id) return &n;
		return nullptr;
	}

	// ---- the kit's elements of a ship ----------------------------------------

	// one element made, before its id is settled
	struct Made {
		json e;                  // the element ("from": a part id, or a list of them)
		std::vector<std::string> ids; // ids to try, in order
		json old;                // the element it replaces (null: a new one)
	};
	struct Derived {
		std::map<std::string, std::vector<Made>> lists; // tanks, thrusters, lights, docks, animations, actions, sets
		std::optional<Made> camera;
		json panel;                     // [cockpit] the first pod's default panel (null: none)
		std::vector<std::string> main, retro, hover;
		std::map<std::string, std::vector<std::string>> rcs;
		bool jets = false;
		std::set<std::string> frozen;   // kit parts whose type or size is not installed (their elements kept)
		std::set<std::string> kitThr;   // the kit's thrusters' ids (old and new)
	};

	bool FromFrozen (const json &el, const std::set<std::string> &frozen)
	{
		std::vector<std::string> f = StrList (el.value ("from", json ()));
		if (f.empty ()) return false;
		for (const std::string &s : f) if (!frozen.count (s)) return false;
		return true;
	}
	bool IsKitMade (const json &el, const std::set<std::string> &frozen)
	{
		return el.is_object () && el.contains ("from") && !FromFrozen (el, frozen);
	}

	// settle the ids of a list's made elements: each takes the id of the old element it
	// replaces (the k-th one a part made, or the shared one with most of the same parts),
	// the others the first free of their ids (then numbered)
	void Settle (std::vector<Made> &made, const json &oldList, const std::set<std::string> &frozen)
	{
		std::vector<json> old;
		std::set<std::string> taken;
		if (oldList.is_array ())
			for (const json &o : oldList) {
				if (IsKitMade (o, frozen)) old.push_back (o);
				else taken.insert (Str (o, "id"));
			}
		std::vector<bool> used (old.size (), false);
		for (Made &m : made) {
			const json &f = m.e["from"];
			int best = -1;
			if (f.is_string ()) { // (the next one the part made: the parts make theirs in order)
				for (size_t i = 0; i < old.size (); i++)
					if (!used[i] && old[i]["from"] == f) { best = (int)i; break; }
			} else {
				std::vector<std::string> a = StrList (f);
				size_t most = 0;
				for (size_t i = 0; i < old.size (); i++) {
					if (used[i]) continue;
					std::vector<std::string> b = StrList (old[i]["from"]);
					size_t n = 0;
					for (const std::string &s : a) if (Has (b, s)) n++;
					if (n > most) { most = n; best = (int)i; }
				}
			}
			if (best >= 0) {
				used[best] = true;
				m.old = old[best];
				m.e["id"] = old[best]["id"];
				taken.insert (Str (old[best], "id"));
			}
		}
		for (Made &m : made) {
			if (!m.old.is_null ()) continue;
			std::string id;
			for (const std::string &c : m.ids) if (!c.empty () && !taken.count (c)) { id = c; break; }
			if (id.empty ()) {
				std::string base = m.ids.empty () || m.ids[0].empty () ? "x" : m.ids[0];
				for (int n = 2; ; n++) if (!taken.count (base + std::to_string (n))) { id = base + std::to_string (n); break; }
			}
			m.e["id"] = id;
			taken.insert (id);
		}
	}

	// a part with the kit's data in hand
	struct KitPart {
		const Part *p;            // the part (a mirror image's id; its source's data)
		const Type *t;
		json e;                   // its size's entry, its look chosen
		json k;                   // its kit key
		Placement pl;
		std::string look;
	};

	std::string PropellantOf (const KitPart &kp)
	{
		std::string k = Str (kp.k, "propellant");               // (chosen per ship)
		if (!k.empty ()) return k;
		const json &pr = kp.t->data.value ("propellant", json ());
		if (pr.is_object ()) {
			if (pr.contains ("byLook") && pr["byLook"].contains (kp.look) && pr["byLook"][kp.look].is_string ()) return pr["byLook"][kp.look];
			if (pr.contains ("default") && pr["default"].is_string ()) return pr["default"];
			if (pr.contains ("choices") && pr["choices"].is_array () && !pr["choices"].empty () && pr["choices"][0].is_string ()) return pr["choices"][0];
		}
		const json &mk = kp.t->data.value ("makes", json ());
		if (mk.contains ("tank")) return Str (mk["tank"], "propellant");
		return std::string ();
	}

	// the radius of a nozzle's exit: the part's hull points in its exit plane
	double ExitRadius (const json &e, const json &te)
	{
		double r = Num (te, "radius");
		if (r > 0) return r;
		Vec3 p = V3 (te.value ("pos", json ())), d = Unit (V3 (te.value ("dir", json ()), Vec3{ 0, 0, 1 }));
		if (e.contains ("hulls"))
			for (const json &h : e["hulls"])
				for (const json &q : h) {
					Vec3 v = Sub (V3 (q), p);
					double a = Dot (v, d);
					if (std::fabs (a) < 0.01) r = std::max (r, Len (Sub (v, Mul (d, a))));
				}
		if (r > 0) return r;
		if (Num (e, "diameter") > 0) return Num (e, "diameter") / 4;
		return 0.1;
	}

	// "anim:<a>" in an expression turned into "anim:<b>" for every a -> b
	std::string RenameAnims (const std::string &x, const std::map<std::string, std::string> &ren)
	{
		std::string out;
		size_t i = 0;
		while (i < x.size ()) {
			size_t k = x.find ("anim:", i);
			if (k == std::string::npos) { out += x.substr (i); break; }
			out += x.substr (i, k + 5 - i);
			size_t j = k + 5;
			while (j < x.size () && (std::isalnum ((unsigned char)x[j]) || x[j] == '_')) j++;
			std::string id = x.substr (k + 5, j - k - 5);
			auto it = ren.find (id);
			out += it != ren.end () ? it->second : id;
			i = j;
		}
		return out;
	}

	std::optional<double> SizeOf (const VesselDef &def)
	{
		Vec3 lo{ 1e30, 1e30, 1e30 }, hi{ -1e30, -1e30, -1e30 };
		bool any = false;
		for (const Part &p : def.parts) {
			const Part &d = vdef::DataOf (def, p);
			Placement pl = vdef::PlacementOf (def, p);
			for (const auto &h : d.hulls)
				for (const Vec3 &q : h) {
					Vec3 w = pl.Apply (q);
					for (int i = 0; i < 3; i++) { lo[i] = std::min (lo[i], w[i]); hi[i] = std::max (hi[i], w[i]); }
					any = true;
				}
		}
		if (!any) return std::nullopt;
		double ext = std::max ({ hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2] });
		return std::ceil (ext / 2 / 0.5 - 1e-9) * 0.5;
	}

	// [cockpit] a kit's default panel (design 5, 6.1): the layout the part's "makes" names (mk: {panel, layout}) on its
	// mount rectangle (the entry's "panels": its width sets the plate's scale; none: the plate's default, 0.8 m);
	// null: the kit has no such layout. [r19] (task 5.2) a pod's and a shape's cabin's alike
	json KitPanel (const Catalogue &cat, const std::string &kitId, const json &mk, const json &e, const std::string &part)
	{
		const KitInfo *ki = cat.FindKit (kitId);
		std::string lay = Str (mk, "layout"), pid = Str (mk, "panel");
		const json *layouts = ki && ki->data.contains ("panelLayouts") ? &ki->data["panelLayouts"] : nullptr;
		if (!layouts || !layouts->contains (lay.empty () ? "default" : lay)) return json ();
		double mw = 0;
		if (e.is_object () && e.contains ("panels") && e["panels"].is_array ())
			for (const json &mr : e["panels"])
				if (pid.empty () || Str (mr, "id") == pid) { if (mr.contains ("size") && mr["size"].is_array ()) mw = mr["size"][0].get<double> (); break; }
		return cockpit::DefaultPanel ((*layouts)[lay.empty () ? "default" : lay], "main", mw, part);
	}

	Derived Derive (const VesselDef &def, const Catalogue &cat, const json &old)
	{
		Derived D;
		const tech::Level lvl = tech::Of (def);   // [r19] (Legacy: the kit's values, as before)
		std::vector<KitPart> kps;
		for (const Part &p : def.parts) {
			const Part &d = vdef::DataOf (def, p);
			json k = Kit (d);
			if (k.is_null ()) continue;
			if (k.contains ("shape")) continue; // [shape-edit] (a shape makes its own elements: its inside tank, below)
			KitPart kp{ &p, cat.Find (Str (k, "type")), json (), k, vdef::PlacementOf (def, p), Str (k, "look") };
			if (kp.t) kp.e = KitEntry (cat, *kp.t, k, Str (k, "size"), kp.look);
			if (!kp.t || kp.e.is_null ()) { D.frozen.insert (p.id); continue; }
			if (kp.look.empty ()) kp.look = Str (kp.e, "look");
			kps.push_back (kp);
		}
		auto makes = [](const KitPart &kp) -> const json & {
			static const json none = json::object ();
			const json &m = kp.t->data.contains ("makes") ? kp.t->data["makes"] : none;
			return m.is_object () ? m : none;
		};
		auto oldList = [&](const char *name) -> json {
			if (std::string (name) == "sets") return old.contains ("gear") && old["gear"].contains ("sets") ? old["gear"]["sets"] : json::array ();
			return old.contains (name) ? old[name] : json::array ();
		};

		// ---- [impl13] the parts' islands: the parts reachable from each other without crossing a
		// decoupler (a part that makes a joint). An engine feeds from the tanks of its island; a
		// dropped island takes its propellant with it
		std::map<std::string, std::string> islandOf; // part id -> its island (the first part found in it)
		std::map<std::string, int> hops;              // (filled per engine: BFS distance in its island)
		std::set<std::string> joints;
		for (const KitPart &kp : kps) if (makes (kp).contains ("joint")) joints.insert (kp.p->id);
		std::map<std::string, std::vector<std::string>> nbr;
		for (const Part &p : def.parts) if (!p.parent.empty ()) nbr[p.id].push_back (p.parent), nbr[p.parent].push_back (p.id);
		for (const Part &p : def.parts) {
			if (islandOf.count (p.id) || joints.count (p.id)) continue;
			std::vector<std::string> q{ p.id };
			islandOf[p.id] = p.id;
			for (size_t i = 0; i < q.size (); i++)
				for (const std::string &n : nbr[q[i]])
					if (!islandOf.count (n) && !joints.count (n)) islandOf[n] = p.id, q.push_back (n);
		}
		for (const std::string &j : joints) islandOf[j] = j; // (a decoupler: an island of its own)
		auto island = [&](const std::string &part) { auto it = islandOf.find (part); return it == islandOf.end () ? part : it->second; };
		// the parts of an island by their distance from one of them (an engine's feed order: farthest first)
		auto distances = [&](const std::string &from) {
			std::map<std::string, int> d{ { from, 0 } };
			std::vector<std::string> q{ from };
			for (size_t i = 0; i < q.size (); i++)
				for (const std::string &n : nbr[q[i]])
					if (!d.count (n) && !joints.count (n)) d[n] = d[q[i]] + 1, q.push_back (n);
			return d;
		};
		(void)hops;

		// ---- the propellant stores: [impl13] one per tank part (a solid's case is its own); the
		// attitude store one per island (the pod's own and the blocks' and bottles' on it)
		struct Store { std::string key, kind; double mass = 0; std::vector<std::string> from; };
		std::vector<Store> stores;
		auto give = [&](const std::string &key, const std::string &kind, double m, const std::string &part) {
			auto it = std::find_if (stores.begin (), stores.end (), [&](const Store &s) { return s.key == key; });
			if (it == stores.end ()) { stores.push_back (Store{ key, kind }); it = stores.end () - 1; }
			it->mass += m;
			if (!Has (it->from, part)) it->from.push_back (part);
		};
		for (const KitPart &kp : kps) {
			const json &mk = makes (kp);
			if (mk.contains ("tank") && kp.e.contains ("volumes") && Num (kp.e["volumes"], "tank") > 0) {
				std::string kind = PropellantOf (kp);
				double fill = Num (mk["tank"], "fill", 1.0);
				double m = Num (kp.e["volumes"], "tank") * fill * tech::Density (lvl, cat, kp.t->kit, kind); // [r19]
				std::string key = kind == "solid" ? "solid:" + kp.p->id : kind == "attitude" ? "attitude:" + island (kp.p->id) : kind + ":" + kp.p->id;
				give (key, kind, m, kp.p->id);
			}
			int jets = 0;
			if (kp.e.contains ("thrusters")) for (const json &te : kp.e["thrusters"]) if (Str (te, "group") == "rcs") jets++;
			if (jets) give ("attitude:" + island (kp.p->id), "attitude", Num (tech::Attitude (lvl), "perJet", RCS_PER_JET) * jets, kp.p->id); // [r19] (task 5.3: a level's store a jet)
		}
		for (const Part &sp : def.parts) { // [shape-edit] a shape's inside tank: its volume between two stations
			if (!sp.mirrorOf.empty ()) continue;
			json k = Kit (sp);
			if (!k.contains ("shape") || !k.contains ("inside") || !k["inside"].contains ("tank")) continue;
			const json &tk = k["inside"]["tank"];
			double vol = ShapeVolumeBetween (Str (k, "shape"), k.value ("params", json::object ()), Num (tk, "from"), Num (tk, "to"));
			std::string kind = Str (tk, "propellant");
			if (kind.empty ()) kind = "kerosene";
			double m = vol * Num (tk, "fill", 0.85) * tech::Density (lvl, cat, "Stock", kind); // [r19]
			if (m > 0) give (kind == "solid" ? "solid:" + sp.id : kind == "attitude" ? "attitude:" + island (sp.id) : kind + ":" + sp.id, kind, m, sp.id);
		}
		for (const Part &sp : def.parts) { // [r19] (task 6.1) a shape's solid region: its own solid store, volume x 0.9 x 1750 (calc's rule)
			json k = Kit (vdef::DataOf (def, sp));
			const json pr = k.value ("params", json::object ());
			if (!k.contains ("shape") || !pr.contains ("solid")) continue;
			double m = calc::SolidPropellant (lvl, ShapeVolumeBetween (Str (k, "shape"), pr, Num (pr["solid"], "from"), Num (pr["solid"], "to"))); // [r19] (task 6.3 fix 1: the level's grain load)
			if (m > 0) give ("region:" + sp.id, "solid", m, sp.id);   // (its own key: kept apart from any inside tank's)
		}
		std::map<std::string, std::string> storeId; // key -> id
		{
			std::vector<Made> made;
			bool mainGiven = false;
			for (const Store &s : stores) {
				Made m;
				m.e = json::object ();
				m.e["id"] = "";
				m.e["capacity"] = std::round (s.mass);
				m.e["from"] = s.from;
				if (s.kind == "attitude") m.ids = { "rcs", "attitude", s.from[0] + "_rcs" };
				else if (s.kind == "solid") m.ids = { s.from[0] + "_solid" };
				else if (!mainGiven) { m.ids = { "main", s.from[0] }; mainGiven = true; } // (the first keeps the old single store's id)
				else m.ids = { s.from[0], s.from[0] + "_" + s.kind };
				made.push_back (m);
			}
			Settle (made, oldList ("tanks"), D.frozen);
			for (size_t i = 0; i < stores.size (); i++) storeId[stores[i].key] = made[i].e["id"];
			D.lists["tanks"] = made;
		}

		// ---- animations: a type's animation is one for all its parts (their components together)
		std::map<std::string, std::map<std::string, std::string>> animRen; // type key -> (its animation id -> the ship's)
		std::set<std::string> gearAnims;
		{
			std::vector<Made> made;
			std::vector<std::string> keys; // type key + "|" + animation id
			for (const KitPart &kp : kps) {
				const json &mk = makes (kp);
				if (!mk.contains ("animation") || !mk["animation"].is_object ()) continue;
				const json &ma = mk["animation"];
				std::string aid = Str (ma, "id");
				const json *src = nullptr;
				if (kp.e.contains ("animations"))
					for (const json &a : kp.e["animations"]) if (Str (a, "id") == aid || (!src && aid.empty ())) src = &a;
				if (!src && kp.e.contains ("animations") && !kp.e["animations"].empty ()) src = &kp.e["animations"][0];
				if (!src) continue;
				if (aid.empty ()) aid = Str (*src, "id");
				std::string key = kp.t->Key () + "|" + aid;
				size_t i = std::find (keys.begin (), keys.end (), key) - keys.begin ();
				if (i == keys.size ()) {
					keys.push_back (key);
					Made m;
					m.e = json::object ();
					m.e["id"] = "";
					for (auto it = ma.begin (); it != ma.end (); ++it) if (it.key () != "id") m.e[it.key ()] = it.value ();
					m.e["components"] = json::array ();
					m.e["from"] = json::array ();
					m.ids = { aid, kp.t->id + "_" + aid };
					made.push_back (m);
				}
				Made &m = made[i];
				m.e["from"].push_back (kp.p->id);
				const std::string &pid = kp.p->id;
				if (src->contains ("components"))
					for (const json &c : (*src)["components"]) {
						json d = json::object ();
						d["id"] = pid + "_" + Str (c, "id");
						d["part"] = pid;
						if (c.contains ("groups")) d["groups"] = c["groups"];
						std::string ty = Str (c, "type");
						d["type"] = ty;
						if (ty == "rotate") { d["ref"] = c.value ("ref", json::array ({ 0, 0, 0 })); d["axis"] = c.value ("axis", json::array ({ 1, 0, 0 })); d["angle"] = c.value ("angle", json (0)); }
						else if (ty == "translate") d["shift"] = c.value ("shift", json::array ({ 0, 0, 0 }));
						else if (ty == "scale") { d["ref"] = c.value ("ref", json::array ({ 0, 0, 0 })); d["scale"] = c.value ("scale", json::array ({ 1, 1, 1 })); }
						d["range"] = c.value ("range", json::array ({ 0, 1 }));
						if (c.contains ("parent") && c["parent"].is_string ()) d["parent"] = pid + "_" + c["parent"].get<std::string> ();
						m.e["components"].push_back (d);
					}
			}
			Settle (made, oldList ("animations"), D.frozen);
			for (size_t i = 0; i < keys.size (); i++) {
				size_t b = keys[i].find ('|');
				animRen[keys[i].substr (0, b)][keys[i].substr (b + 1)] = made[i].e["id"];
			}
			D.lists["animations"] = made;
		}

		// ---- thrusters: an engine's at its nozzle in its own frame, fed by its kind's store; attitude jets
		struct Jet { std::string id; Vec3 pos, dir; };
		std::vector<std::pair<size_t, Jet>> jets; // (index in made, jet)
		std::vector<std::pair<size_t, int>> groupOf; // (index in made, 0 main 1 retro 2 hover)
		{
			// [accfixB] (B2) main, hover and retro by the thrust's direction in the ship's own axes - its root's - not the
			// design frame: a root turned by hand to stand the ship up (the tester's orbiter at rot -90 about x, its SSME then
			// pushing along design +y) keeps its main engines main. A root not turned: the design frame, as before
			Mat3 toShip{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
			if (lvl != tech::LEGACY) // ([accfixB] fix 1: a Legacy ship keeps today's rule, the design frame)
				for (const Part &rp : def.parts)
					if (rp.parent.empty () && rp.mirrorOf.empty ()) { toShip = Tr (vdef::PlacementOf (def, rp).rot); break; }
			std::vector<Made> made;
			for (const KitPart &kp : kps) {
				if (!kp.e.contains ("thrusters") || !kp.e["thrusters"].is_array ()) continue;
				const json &mk = makes (kp);
				const json &mt = mk.value ("thruster", json::object ());
				json fam = tech::Family (lvl, cat, *kp.t, kp.e); // [r19] (a Real or Future ship: the profile's numbers over the kit's)
				int nMain = 0;
				for (const json &te : kp.e["thrusters"]) if (Str (te, "group") != "rcs") nMain++;
				for (const json &te : kp.e["thrusters"]) {
					bool rcs = Str (te, "group") == "rcs";
					Made m;
					m.e = json::object ();
					m.e["id"] = "";
					m.e["part"] = kp.p->id;
					m.e["pos"] = te.value ("pos", json::array ({ 0, 0, 0 }));
					m.e["dir"] = te.value ("dir", json::array ({ 0, 0, 1 }));
					double thrust = Num (te, "thrust");
					if (thrust <= 0) thrust = rcs ? RCS_THRUST : (nMain ? Num (kp.e, "thrust") / nMain : 0);
					const json att = rcs ? tech::Attitude (lvl) : json (); // [r19] (task 5.3) a Real or Future level's jets
					if (Num (att, "thrust") > 0) thrust = Num (att, "thrust");
					m.e["thrust"] = thrust;
					if (rcs) m.e["isp"] = Rn (Num (att, "isp", RCS_ISP) * G0, 10);
					else if (Num (te, "isp") > 0) m.e["isp"] = Rn (Num (te, "isp") * G0, 10);
					else if (!fam.is_null ()) {
						m.e["isp"] = Rn (Num (fam, "ispVac") * G0, 10);
						if (Num (fam, "ispSl") > 0) m.e["ispRef"] = Rn (Num (fam, "ispSl") * G0, 10);
					}
					// [impl13] fed from the stores of its kind in its island, the farthest first (the one
					// beside the engine last); none there: the first of its kind anywhere (as before)
					std::string kind = rcs ? "attitude" : fam.is_null () ? std::string () : Str (fam, "propellant");
					std::vector<std::string> feed;
					if (kind == "solid") { if (storeId.count ("solid:" + kp.p->id)) feed.push_back (storeId["solid:" + kp.p->id]); }
					else if (kind == "attitude") {
						// [impl18] the attitude stores of the stages hanging below its own (they leave first: the
						// farthest first), then its own stage's: bottles on an upper stage steer the climb, and the
						// pod keeps its own for after separation
						const std::string mine = island (kp.p->id);
						std::vector<std::pair<int, std::string>> below;
						for (const Store &st : stores) {
							if (st.kind != "attitude" || st.from.empty () || island (st.from[0]) == mine) continue;
							int depth = 0;
							bool under = false;
							std::set<std::string> seen;
							for (std::string a = st.from[0]; !a.empty () && seen.insert (a).second; ) {
								if (joints.count (a)) depth++;
								else if (island (a) == mine) { under = true; break; }
								const Part *pp = def.FindPart (a);
								a = pp ? pp->parent : std::string ();
							}
							if (under && depth > 0) below.push_back ({ -depth, storeId[st.key] });
						}
						std::stable_sort (below.begin (), below.end (), [](const auto &a, const auto &b) { return a.first < b.first; });
						for (auto &x : below) feed.push_back (x.second);
						if (storeId.count ("attitude:" + mine)) feed.push_back (storeId["attitude:" + mine]);
					}
					else if (!kind.empty ()) {
						std::map<std::string, int> d = distances (kp.p->id);
						std::vector<std::pair<int, std::string>> near;
						for (const Store &st : stores) {
							if (st.kind != kind) continue;
							int best = -1;
							for (const std::string &f : st.from) if (d.count (f)) best = std::max (best, d[f]);
							if (best >= 0) near.push_back ({ -best, storeId[st.key] });
						}
						std::stable_sort (near.begin (), near.end (), [](const auto &a, const auto &b) { return a.first < b.first; });
						for (auto &x : near) feed.push_back (x.second);
						if (feed.empty ()) for (const Store &st : stores) if (st.kind == kind) { feed.push_back (storeId[st.key]); break; }
					}
					if (!feed.empty ()) m.e["tank"] = feed[0];
					if (feed.size () > 1) m.e["feed"] = feed;
					double w = 2 * ExitRadius (kp.e, te);
					m.e["exhausts"] = json::array ({ json{ { "length", Rn (EXHAUST_LENGTH * w, 1e3) }, { "width", Rn (w, 1e3) } } });
					std::string plume = rcs ? "rcs" : Str (mt, "plume");
					if (plume.empty () && !fam.is_null ()) plume = Str (fam, "plume");
					if (!plume.empty ()) m.e["plume"] = json{ { "type", plume } };
					if (!rcs && kp.e.contains ("gimbal")) {
						m.e["gimbal"] = kp.e["gimbal"];
						// [r19] (task 6.3 fix 1) a Real or Future family's gimbal range (Real hydrogen: the SSME's 10.5 deg)
						if (lvl != tech::LEGACY && Num (fam, "gimbal") > 0 && m.e["gimbal"].is_object ()) m.e["gimbal"]["range"] = Num (fam, "gimbal");
					}
					if (!rcs) { // [m2a] the lowest level it runs at: its type's throttle range (the families' are not applied)
						json tr = kp.t->data.value ("throttle", json ());
						if (tr.is_array () && !tr.empty () && tr[0].is_number () && tr[0].get<double> () > 0) m.e["minLevel"] = tr[0];
					}
					m.e["from"] = kp.p->id;
					std::string tid = Str (te, "id");
					if (tid.empty ()) tid = rcs ? "rcs" : "main";
					m.ids = { tid, kp.p->id + "_" + tid };
					Vec3 pw = kp.pl.Apply (V3 (m.e["pos"])), dw = kp.pl.ApplyDir (V3 (m.e["dir"]));
					if (rcs) jets.push_back ({ made.size (), Jet{ "", pw, dw } });
					else {
						Vec3 u = Unit (MV (toShip, dw)); // ([accfixB] in the root's axes)
						// [impl18] hover only on a ship with wings (a VTOL plane); on a rocket every engine is a main one
						bool winged = !def.aero.airfoils.empty ();
						groupOf.push_back ({ made.size (), u[2] < -0.7 ? 1 : (winged && u[1] > 0.7 && std::fabs (u[2]) < 0.7) ? 2 : 0 });
					}
					made.push_back (m);
				}
			}
			// [r19] (task 6.1) a shape's solid region: a motor at its aft end, fed by its own solid store, in the solid
			// family (its Isp the level's), thrust = propellant x Isp / burn (calc's rule), burning as the kit's solid does
			for (const Part &sp : def.parts) {
				const Part &sd = vdef::DataOf (def, sp);
				json k = Kit (sd);
				const json pr = k.value ("params", json::object ());
				if (!k.contains ("shape") || !pr.contains ("solid") || !storeId.count ("region:" + sp.id)) continue;
				double prop = 0;
				for (const Store &st : stores) if (st.key == "region:" + sp.id) prop = std::round (st.mass);
				json fam = tech::FamilyOf (lvl, cat, "Stock", "solid");
				const double ispV = Num (fam, "ispVac") * G0, ispS = Num (fam, "ispSl") * G0, burn = Num (pr["solid"], "burn");
				const vdef::Node *aft = PartNode (sd, "aft");
				Vec3 pos = aft ? aft->pos : Vec3{ 0, 0, Num (pr["solid"], "from") };
				double w = aft && aft->size ? 0.6 * *aft->size : 0.5;
				Made m;
				m.e = json::object ();
				m.e["id"] = "";
				m.e["part"] = sp.id;
				m.e["pos"] = json::array ({ pos[0], pos[1], pos[2] });
				m.e["dir"] = json::array ({ 0, 0, 1 });
				m.e["thrust"] = Rn (calc::SolidThrust (prop, ispV, burn), 1);
				m.e["isp"] = Rn (ispV, 10);
				if (ispS > 0) m.e["ispRef"] = Rn (ispS, 10);
				m.e["tank"] = storeId["region:" + sp.id];
				m.e["exhausts"] = json::array ({ json{ { "length", Rn (EXHAUST_LENGTH * w, 1e3) }, { "width", Rn (w, 1e3) } } });
				m.e["plume"] = json{ { "type", "solid" } };
				// [r19] (task 6.3 fix 1) its nozzle's gimbal: the region's (the srb template's 8 deg, the Shuttle booster's)
				if (Num (pr["solid"], "gimbal") > 0) m.e["gimbal"] = json{ { "range", Num (pr["solid"], "gimbal") }, { "rate", SOLID_GIMBAL_RATE } };
				m.e["from"] = sp.id;
				m.ids = { "main", sp.id + "_main" };
				Placement pl = vdef::PlacementOf (def, sp);
				Vec3 u = Unit (MV (toShip, pl.ApplyDir (Vec3{ 0, 0, 1 }))); // ([accfixB] in the root's axes)
				groupOf.push_back ({ made.size (), u[2] < -0.7 ? 1 : 0 });
				made.push_back (m);
			}
			Settle (made, oldList ("thrusters"), D.frozen);
			for (const json &o : oldList ("thrusters")) if (IsKitMade (o, D.frozen)) D.kitThr.insert (Str (o, "id"));
			for (const Made &m : made) D.kitThr.insert (m.e["id"].get<std::string> ());
			for (auto &g : groupOf) {
				std::string id = made[g.first].e["id"];
				(g.second == 0 ? D.main : g.second == 1 ? D.retro : D.hover).push_back (id);
			}
			// the attitude groups: a jet is in a group when it gives at least 35 % of the most any
			// kit jet gives to that motion (torque about the empty ship's centre of gravity)
			if (!jets.empty ()) {
				D.jets = true;
				double M = 0;
				Vec3 cg{};
				for (const Part &p : def.parts) {
					const Part &d = vdef::DataOf (def, p);
					Placement pl = vdef::PlacementOf (def, p);
					Vec3 c = pl.Apply (d.cg ? *d.cg : Vec3{ 0, 0, 0 });
					M += d.mass;
					cg = Add (cg, Mul (c, d.mass));
				}
				if (M > 0) cg = Mul (cg, 1.0 / M);
				std::vector<std::map<std::string, double>> eff;
				for (auto &j : jets) {
					j.second.id = made[j.first].e["id"];
					Vec3 r = Sub (j.second.pos, cg), f = j.second.dir;
					double pitch = r[2] * f[1] - r[1] * f[2], yaw = r[2] * f[0] - r[0] * f[2], bank = r[0] * f[1] - r[1] * f[0];
					eff.push_back ({ { "pitchup", pitch }, { "pitchdown", -pitch }, { "yawright", yaw }, { "yawleft", -yaw },
						{ "bankleft", bank }, { "bankright", -bank }, { "right", f[0] }, { "left", -f[0] }, { "up", f[1] },
						{ "down", -f[1] }, { "forward", f[2] }, { "back", -f[2] } });
				}
				for (const char *g : vdef::RCS_GROUPS) {
					double top = -1e30;
					for (auto &x : eff) top = std::max (top, x[g]);
					std::vector<std::string> &l = D.rcs[g];
					for (size_t i = 0; i < jets.size (); i++) if (top > 1e-6 && eff[i][g] >= 0.35 * top) l.push_back (jets[i].second.id);
				}
			}
			D.lists["thrusters"] = made;
		}

		// ---- touchdown points: the gear's (while its animation is out), fixed ones, and a fallback base
		{
			std::vector<Made> made;
			json gearPts = json::array (), fixedPts = json::array ();
			std::vector<std::string> gearFrom, fixedFrom, whens;
			for (const KitPart &kp : kps) {
				const json &mk = makes (kp);
				if (!mk.contains ("touchdown") || !kp.e.contains ("touchdown")) continue;
				const json &mt = mk["touchdown"];
				std::string point = Str (mt, "point");
				std::string when = RenameAnims (Str (mt, "when"), animRen[kp.t->Key ()]);
				const json &spec = kp.e.value ("touchdownSpec", json::object ());
				for (const json &td : kp.e["touchdown"]) {
					if (!point.empty () && Str (td, "id") != point) continue;
					json q = json::object ();
					q["part"] = kp.p->id;
					q["pos"] = td.value ("pos", json::array ({ 0, 0, 0 }));
					q["stiffness"] = Num (spec, "stiffness", 2e6);
					q["damping"] = Num (spec, "damping", 2e5);
					q["mu"] = Num (spec, "mu", 1.0);
					q["muLng"] = Num (spec, "muLng", Num (spec, "mu", 1.0));   // [kit-structure] a wheel rolls: its own friction along its track (legs give none: mu, as before)
					if (!when.empty ()) {
						gearPts.push_back (q);
						if (!Has (gearFrom, kp.p->id)) gearFrom.push_back (kp.p->id);
						if (!Has (whens, when)) whens.push_back (when);
					} else {
						fixedPts.push_back (q);
						if (!Has (fixedFrom, kp.p->id)) fixedFrom.push_back (kp.p->id);
					}
				}
				for (const auto &r : animRen[kp.t->Key ()]) if (Str (mt, "when").find ("anim:" + r.first) != std::string::npos) gearAnims.insert (r.second);
			}
			// [build] Orbiter takes the ground's plane from a set's first three points, in an order:
			// (p1 - p0) x (p2 - p0) points to the ground. Points made in another order (radial copies go
			// round the other way) are put in it: the ship's centre of gravity is on the side away from the ground
			auto order = [&](json &pts) {
				if (pts.size () < 3) return;
				double M = 0;
				Vec3 cg{};
				for (const Part &p : def.parts) {
					const Part &d = vdef::DataOf (def, p);
					cg = Add (cg, Mul (vdef::PlacementOf (def, p).Apply (d.cg ? *d.cg : Vec3{ 0, 0, 0 }), d.mass));
					M += d.mass;
				}
				if (M > 0) cg = Mul (cg, 1.0 / M);
				auto at = [&](const json &q) {
					Vec3 v = V3 (q["pos"]);
					if (q.contains ("part")) if (const Part *pp = def.FindPart (Str (q, "part"))) return vdef::PlacementOf (def, *pp).Apply (v);
					return v;
				};
				Vec3 p0 = at (pts[0]), p1 = at (pts[1]), p2 = at (pts[2]);
				{ // [m2a] a nose gear (a point well ahead of the other two) first: Orbiter's wheel brakes act on
				  // the second and third points, its nose wheel is the first
					double z[3] = { p0[2], p1[2], p2[2] };
					for (int k = 1; k < 3; k++)
						if (z[k] > z[(k + 1) % 3] + 0.5 && z[k] > z[(k + 2) % 3] + 0.5) {
							std::rotate (pts.begin (), pts.begin () + k, pts.begin () + 3);
							p0 = at (pts[0]), p1 = at (pts[1]), p2 = at (pts[2]);
						}
				}
				Vec3 n = Cross (Sub (p1, p0), Sub (p2, p0));
				Vec3 c = Mul (Add (Add (p0, p1), p2), 1.0 / 3);
				if (Dot (n, Sub (cg, c)) > 0) std::swap (pts[1], pts[2]);
			};
			order (gearPts);
			order (fixedPts);
			if (!gearPts.empty ()) {
				Made m;
				std::string w;
				for (const std::string &x : whens) w += (w.empty () ? "" : " && ") + (whens.size () > 1 ? "(" + x + ")" : x);
				m.e = json{ { "id", "" }, { "when", w }, { "points", gearPts }, { "from", gearFrom } };
				m.ids = { "gear" };
				made.push_back (m);
			}
			if (!fixedPts.empty ()) {
				Made m;
				m.e = json{ { "id", "" }, { "points", fixedPts }, { "from", fixedFrom } };
				m.ids = { "fixed" };
				made.push_back (m);
			}
			// [build] the base only for a ship that stands on its tail: no wheels (a part type whose id
			// names wheels, or whose touchdown says "wheel": true) and no wings
			bool tail = true;
			// [shapes] the shapes' hulls count too (design frame, with their parts)
			std::vector<std::pair<Vec3, std::string>> shapePts;
			for (const Part &sp : def.parts) {
				const Part &sd = vdef::DataOf (def, sp);
				if (!Kit (sd).contains ("shape")) continue;
				Placement spl = vdef::PlacementOf (def, sp);
				for (const auto &h : sd.hulls) for (const Vec3 &q : h) shapePts.push_back ({ spl.Apply (q), sp.id });
			}
			// [m2a] (not by its proportions: a ship as wide as it is long - a crew pod alone, a capsule under
			// its parachute - stands on its base too; only wheels or wings lay a ship on its belly, below)
			for (const KitPart &kp : kps) {
				const json &mt = makes (kp).value ("touchdown", json::object ());
				if (kp.t->id.find ("wheel") != std::string::npos || (mt.is_object () && mt.value ("wheel", false))) tail = false;
			}
			// [flights] a ship with wings (a wing shape not one of a radial set of fins) or with wheels rests
			// level on its belly; rockets stand on their tail
			bool belly = false;
			{
				bool wheels = false, wing = false;
				for (const KitPart &kp : kps) {
					const json &mt = makes (kp).value ("touchdown", json::object ());
					if (kp.t->id.find ("wheel") != std::string::npos || (mt.is_object () && mt.value ("wheel", false))) wheels = true;
				}
				for (const Part &sp : def.parts) {
					const Part &sd = vdef::DataOf (def, sp);
					json k = Kit (sd);
					if (Str (k, "shape") != "panel" || !sp.attachExtra.contains ("surface")) continue;
					int fins = 0;
					std::string tag = Str (k, "sym");
					if (!tag.empty ()) for (const Part &q : def.parts) if (q.mirrorOf.empty () && Str (Kit (q), "sym") == tag) fins++;
					if (fins >= 3) continue;   // (a radial set: a rocket's fins)
					// (its span out to the side: a wing; up or down: a fin)
					Vec3 n = vdef::PlacementOf (def, sp).ApplyDir (V3 (sp.attachExtra["surface"].value ("normal", json ())));
					if (std::fabs (n[0]) > std::fabs (n[1])) wing = true;
				}
				belly = wheels || wing || tech::Spaceplane (def); // [r19] (task 8.1: a spaceplane on its belly from its first part)
				// [r19] (task 6.4) a stack launch (tech::StackLaunch: a Real or Future ship with members, and a sequence that
				// lifts it off) stands on its tail, upright on the pad, whatever the root's wings or wheels: the Shuttle-like
				// stack's orbiter. A Legacy ship as before
				if (tech::StackLaunch (def)) belly = false, tail = true;
				if (belly) tail = false;
			}
			if (fixedPts.size () < 3 && belly) {
				// the belly: three points on the lowest hull points (along -y) of the parts that are not gear:
				// the nose, then left and right aft (Orbiter's order)
				std::set<std::string> gearParts (gearFrom.begin (), gearFrom.end ());
				gearParts.insert (fixedFrom.begin (), fixedFrom.end ());
				std::vector<std::pair<Vec3, std::string>> pts;
				for (const KitPart &kp : kps) {
					if (gearParts.count (kp.p->id) || !kp.e.contains ("hulls")) continue;
					for (const json &h : kp.e["hulls"]) for (const json &q : h) pts.push_back ({ kp.pl.Apply (V3 (q)), kp.p->id });
				}
				for (const auto &q : shapePts) pts.push_back (q);
				if (!pts.empty ()) {
					double ylo = 1e30, yhi = -1e30;
					for (const auto &q : pts) ylo = std::min (ylo, q.first[1]), yhi = std::max (yhi, q.first[1]);
					double band = std::max (0.15, 0.08 * (yhi - ylo));
					double xl = 1e30, xr = -1e30, zf = -1e30, za = 1e30;
					std::vector<std::string> from;
					for (const auto &q : pts)
						if (q.first[1] < ylo + band) {
							xl = std::min (xl, q.first[0]), xr = std::max (xr, q.first[0]), zf = std::max (zf, q.first[2]), za = std::min (za, q.first[2]);
							if (!Has (from, q.second)) from.push_back (q.second);
						}
					double xm = 0.5 * (xl + xr), hw = std::max (0.5 * (xr - xl), 0.3);
					json bp = json::array ();
					for (const Vec3 &p : { Vec3{ xm, ylo, zf }, Vec3{ xm - hw, ylo, za }, Vec3{ xm + hw, ylo, za } }) {
						json q = json::object ();
						q["pos"] = json::array ({ Rn (p[0], 1e4), Rn (p[1], 1e4), Rn (p[2], 1e4) });
						q["stiffness"] = BASE_STIFFNESS; q["damping"] = BASE_DAMPING; q["mu"] = 1.0; q["muLng"] = 1.0;
						bp.push_back (q);
					}
					order (bp);
					Made m;
					m.e = json{ { "id", "" }, { "points", bp }, { "from", from } };
					m.ids = { "base" };
					made.push_back (m);
				}
			}
			if (fixedPts.size () < 3 && tail) {
				// the base: three points on the lowest ring (along -z) of the hulls of the parts that are
				// not gear, where the ship rests with its gear in
				std::set<std::string> gearParts (gearFrom.begin (), gearFrom.end ());
				gearParts.insert (fixedFrom.begin (), fixedFrom.end ());
				double zlo = 1e30;
				std::vector<std::pair<Vec3, std::string>> pts;
				for (const KitPart &kp : kps) {
					if (gearParts.count (kp.p->id) || !kp.e.contains ("hulls")) continue;
					for (const json &h : kp.e["hulls"])
						for (const json &q : h) { Vec3 w = kp.pl.Apply (V3 (q)); pts.push_back ({ w, kp.p->id }); zlo = std::min (zlo, w[2]); }
				}
				for (const auto &q : shapePts) { pts.push_back (q); zlo = std::min (zlo, q.first[2]); } // [shapes]
				{
					// [gizmo19] the base sits at the lowest level of the parts on the ship's axis (the stack: their
					// footprint holds x = y = 0), not under a lone part off it reaching lower - a fin's tip below the
					// tank put a small base under the fin, the ship tipped as it was made and the view turned when
					// the fin moved. No part on the axis, or a lower level round the axis ([fix2]): as before
					std::map<std::string, std::array<double, 4>> fp; // (x lo, x hi, y lo, y hi)
					for (const auto &q : pts) {
						auto it = fp.find (q.second);
						if (it == fp.end ()) fp[q.second] = { q.first[0], q.first[0], q.first[1], q.first[1] };
						else {
							auto &b = it->second;
							b[0] = std::min (b[0], q.first[0]), b[1] = std::max (b[1], q.first[0]);
							b[2] = std::min (b[2], q.first[1]), b[3] = std::max (b[3], q.first[1]);
						}
					}
					auto onAxis = [&](const std::string &id) { const auto &b = fp[id]; return b[0] <= 1e-3 && b[1] >= -1e-3 && b[2] <= 1e-3 && b[3] >= -1e-3; };
					// (the axis parts' lowest level: off-axis points below it left out; those at it - the outer
					// engines of a plate beside its centre one - still count, as before)
					double za = 1e30;
					for (const auto &q : pts) if (onAxis (q.second)) za = std::min (za, q.first[2]);
					// [fix2] only when that lower level is lopsided (its points' middle off the axis by more than
					// their spread): a lone fin's tip. Round the axis - engines on a plate's outer mounts only, x3
					// or x4 fins or boosters reaching below the core - the ship rests on them, as before
					bool lopsided = false;
					{
						double cx = 0, cy = 0;
						int n = 0;
						for (const auto &q : pts) if (q.first[2] < zlo + 0.01) cx += q.first[0], cy += q.first[1], n++;
						if (n > 0) {
							cx /= n, cy /= n;
							double r = 0;
							for (const auto &q : pts) if (q.first[2] < zlo + 0.01) r = std::max (r, std::hypot (q.first[0] - cx, q.first[1] - cy));
							lopsided = std::hypot (cx, cy) > std::max (r, 0.05);
						}
					}
					// [accfixB] (B2) not for a stack launch whose stages hang on decouplers: its base is the ring round its CG at
					// the lowest level (below), which holds it up - the tail fin's tip of the orbiter lowest, its SSMEs off the axis,
					// the axis parts' level (the fuselage's end) left the tank, the boosters and the engines 2.4 m through the stand
					if (lopsided && za < 1e29 && za > zlo + 1e-9 && !(tech::StackLaunch (def) && tech::DecouplerStages (def))) {
						std::vector<std::pair<Vec3, std::string>> kept;
						for (const auto &q : pts) if (q.first[2] >= za - 1e-9) kept.push_back (q);
						pts.swap (kept);
						zlo = za;
					}
				}
				if (!pts.empty ()) {
					double cx = 0, cy = 0;
					int n = 0;
					std::vector<std::string> from;
					for (const auto &q : pts) if (q.first[2] < zlo + 0.01) { cx += q.first[0]; cy += q.first[1]; n++; if (!Has (from, q.second)) from.push_back (q.second); }
					cx /= n; cy /= n;
					double r = 0;
					for (const auto &q : pts) if (q.first[2] < zlo + 0.01) r = std::max (r, std::hypot (q.first[0] - cx, q.first[1] - cy));
					r = std::max (r, 0.1);
					// [accfixA] a stack launch whose stages hang on decouplers stands on its whole tail when its lowest ring
					// alone would not hold it up - the empty ship's centre of gravity off the ring's middle half (the tester's
					// orbiter's engine 2.8 m below the tank's and boosters' ends: a ring of 0.2 m under the engine, and the
					// stack fell over on the stand). Then the ring is round the centre of gravity, out to the lowest points of
					// each part reaching within a band of the lowest (the tank's and boosters' ends), let down to that level
					if (tech::StackLaunch (def) && tech::DecouplerStages (def)) {
						double M = 0;
						Vec3 cg{};
						for (const Part &p : def.parts) {
							const Part &d = vdef::DataOf (def, p);
							cg = Add (cg, Mul (vdef::PlacementOf (def, p).Apply (d.cg ? *d.cg : Vec3{ 0, 0, 0 }), d.mass));
							M += d.mass;
						}
						if (M > 0) cg = Mul (cg, 1.0 / M);
						if (M > 0 && std::hypot (cg[0] - cx, cg[1] - cy) > 0.5 * r) {
							double zhi = zlo;
							std::map<std::string, double> lowest; // (each part's lowest level)
							for (const auto &q : pts) {
								zhi = std::max (zhi, q.first[2]);
								auto it = lowest.find (q.second);
								if (it == lowest.end ()) lowest[q.second] = q.first[2];
								else it->second = std::min (it->second, q.first[2]);
							}
							const double band = std::max (1.0, 0.15 * (zhi - zlo));
							double rr = 0;
							std::vector<std::string> fr;
							for (const auto &q : pts) {
								const double lo = lowest[q.second];
								if (lo > zlo + band || q.first[2] > lo + 0.01) continue;
								rr = std::max (rr, std::hypot (q.first[0] - cg[0], q.first[1] - cg[1]));
								if (!Has (fr, q.second)) fr.push_back (q.second);
							}
							if (rr > 0.1) cx = cg[0], cy = cg[1], r = rr, from = fr;
						}
					}
					json bp = json::array ();
					for (double az : { 90.0, 330.0, 210.0 }) {
						double a = az * 3.14159265358979323846 / 180.0;
						json q = json::object ();
						q["pos"] = json::array ({ Rn (cx + r * std::cos (a), 1e4), Rn (cy + r * std::sin (a), 1e4), Rn (zlo, 1e4) });
						q["stiffness"] = BASE_STIFFNESS; q["damping"] = BASE_DAMPING; q["mu"] = 1.0; q["muLng"] = 1.0;
						bp.push_back (q);
					}
					Made m;
					m.e = json{ { "id", "" }, { "points", bp }, { "from", from } };
					m.ids = { "base" };
					made.push_back (m);
				}
			}
			Settle (made, oldList ("sets"), D.frozen);
			// [r19] (task 6.4) a stack launch is made standing on its base (Orbiter lands a ship as it is made on its first
			// set: GenericVessel), its gear in until the pilot lets it down (the gear's set holds then)
			if (tech::StackLaunch (def)) {
				std::stable_partition (made.begin (), made.end (), [](const Made &m) { return !m.ids.empty () && m.ids[0] == "base"; });
				for (Made &a : D.lists["animations"]) if (gearAnims.count (Str (a.e, "id"))) a.e["start"] = 0.0;
			}
			D.lists["sets"] = made;
		}

		// ---- actions: one per id (a key once for the ship), toggling each type's animation
		{
			std::vector<Made> made;
			std::vector<std::string> keys;
			for (const KitPart &kp : kps) {
				const json &mk = makes (kp);
				if (!mk.contains ("action") || !mk["action"].is_object ()) continue;
				const json &ma = mk["action"];
				std::string aid = Str (ma, "id");
				if (aid.empty ()) continue;
				json eff = ma.value ("do", json ());
				json effs = eff.is_array () ? eff : json::array ({ eff });
				const auto &ren = animRen[kp.t->Key ()];
				for (json &x : effs)
					if (x.is_object ())
						for (auto it = x.begin (); it != x.end (); ++it)
							if (it.value ().is_string ()) {
								std::string v = it.value ();
								bool pre = v.rfind ("anim:", 0) == 0;
								auto r = ren.find (pre ? v.substr (5) : v);
								if (r != ren.end ()) it.value () = pre ? "anim:" + r->second : r->second;
							}
				size_t i = std::find (keys.begin (), keys.end (), aid) - keys.begin ();
				if (i == keys.size ()) {
					keys.push_back (aid);
					Made m;
					m.e = json::object ();
					m.e["id"] = "";
					for (const char *k : { "label", "key", "enabledWhen", "event", "arm" }) if (ma.contains (k)) m.e[k] = ma[k]; // [impl13] arm
					m.e["do"] = json::array ();
					m.e["from"] = json::array ();
					m.ids = { aid };
					made.push_back (m);
				}
				Made &m = made[i];
				for (const json &x : effs) if (!x.is_null () && std::find (m.e["do"].begin (), m.e["do"].end (), x) == m.e["do"].end ()) m.e["do"].push_back (x);
				m.e["from"].push_back (kp.p->id);
			}
			for (Made &m : made) {
				bool gear = false;
				for (const json &x : m.e["do"]) for (auto it = x.begin (); it != x.end (); ++it)
					if (it.value ().is_string ()) {
						std::string v = it.value ();
						if (gearAnims.count (v.rfind ("anim:", 0) == 0 ? v.substr (5) : v)) gear = true;
					}
				if (gear && !m.e.contains ("enabledWhen")) m.e["enabledWhen"] = "!contact"; // (the gear stays out while the ship stands on it)
				if (m.e["do"].size () == 1) m.e["do"] = json (m.e["do"][0]);
			}
			Settle (made, oldList ("actions"), D.frozen);
			D.lists["actions"] = made;
		}

		// ---- lights, docks, the cockpit camera
		{
			std::vector<Made> lights, docks;
			for (const KitPart &kp : kps) {
				const json &mk = makes (kp);
				if (mk.contains ("lights") && kp.e.contains ("lights"))
					for (const json &l : kp.e["lights"]) {
						Made m;
						std::string kind = Str (l, "kind");
						if (kind.empty ()) kind = "point";
						m.e = json{ { "id", "" }, { "part", kp.p->id }, { "type", kind }, { "pos", l.value ("pos", json::array ({ 0, 0, 0 })) }, { "on", false } };
						Vec3 c = V3 (l.value ("colour", json ()), Vec3{ 1, 1, 1 });
						if (kind == "beacon") { m.e["colour"] = l.value ("colour", json::array ({ 1, 1, 1 })); if (l.contains ("size")) m.e["size"] = l["size"]; }
						else {
							if (kind == "spot") {
								m.e["dir"] = l.value ("dir", json::array ({ 0, 0, 1 }));
								double cone = Num (l, "cone", 45);
								m.e["umbra"] = Rn (cone * 0.75, 1e3);
								m.e["penumbra"] = cone;
							}
							if (l.contains ("range")) m.e["range"] = l["range"];
							m.e["diffuse"] = json::array ({ c[0], c[1], c[2], 0 });
						}
						m.e["from"] = kp.p->id;
						std::string lid = Str (l, "id");
						if (lid.empty ()) lid = "light";
						m.ids = { lid, kp.p->id + "_" + lid };
						lights.push_back (m);
					}
				json dl = kp.e.contains ("docks") ? kp.e["docks"] : kp.e.contains ("dock") ? json::array ({ kp.e["dock"] }) : json ();
				if (dl.is_array ())
					for (const json &d : dl) {
						if (!d.is_object ()) continue;
						Made m;
						m.e = json{ { "id", "" }, { "part", kp.p->id }, { "pos", d.value ("pos", json::array ({ 0, 0, 0 })) },
							{ "dir", d.value ("dir", json::array ({ 0, 0, 1 })) } };
						if (d.contains ("rot") || d.contains ("up")) m.e["rot"] = d.contains ("rot") ? d["rot"] : d["up"];
						if (d.contains ("ids")) m.e["ids"] = d["ids"];
						m.e["from"] = kp.p->id;
						std::string did = Str (d, "id");
						if (did.empty ()) did = "dock";
						m.ids = { did, kp.p->id + "_" + did };
						docks.push_back (m);
					}
				if (!D.camera && mk.contains ("camera") && kp.e.contains ("views") && kp.e["views"].is_array () && !kp.e["views"].empty ()) {
					std::string view = Str (mk["camera"], "view");
					const json *v = &kp.e["views"][0];
					for (const json &x : kp.e["views"]) if (Str (x, "id") == view) v = &x;
					Made m;
					m.e = json{ { "part", kp.p->id }, { "pos", v->value ("pos", json::array ({ 0, 0, 0 })) },
						{ "dir", v->value ("dir", json::array ({ 0, 0, 1 })) }, { "from", kp.p->id } };
					if (old.contains ("cockpit") && old["cockpit"].contains ("camera") && old["cockpit"]["camera"].contains ("from"))
						m.old = old["cockpit"]["camera"];
					D.camera = m;
				}
				// [cockpit] a pod's default panel (design 5, 6.1): the kit's layout on its mount rectangle
				if (D.panel.is_null () && mk.contains ("panel") && mk["panel"].is_object ()) D.panel = KitPanel (cat, kp.t->kit, mk["panel"], kp.e, kp.p->id);
			}
			// [r19] (task 5.2; design 19, 11) a shape's cabin makes the cockpit camera, at the cabin's forward third
			// looking forward, and the default panel, as a pod makes them (the stock kit's layout; a pod's come first)
			if (!D.camera || D.panel.is_null ())
				for (const Part &sp : def.parts) {
					if (!sp.mirrorOf.empty ()) continue;
					Vec3 cp;
					if (!CockpitEye (def, sp.id, cp)) continue; // [r19] (task 5.3: raised under a canopy)
					if (!D.camera) {
						Made m;
						m.e = json{ { "part", sp.id }, { "pos", json::array ({ cp[0], cp[1], cp[2] }) }, { "dir", json::array ({ 0, 0, 1 }) }, { "from", sp.id } };
						if (old.contains ("cockpit") && old["cockpit"].contains ("camera") && old["cockpit"]["camera"].contains ("from"))
							m.old = old["cockpit"]["camera"];
						D.camera = m;
					}
					if (D.panel.is_null ()) D.panel = KitPanel (cat, "Stock", json{ { "panel", "main" }, { "layout", "default" } }, json (), sp.id);
					break;
				}
			Settle (lights, oldList ("lights"), D.frozen);
			Settle (docks, oldList ("docks"), D.frozen);
			D.lists["lights"] = lights;
			D.lists["docks"] = docks;
		}
		return D;
	}

	// the keys the kit makes in an element of a list (any other key is the author's: kept)
	bool KitMakes (const std::string &list, const std::string &k)
	{
		static const std::map<std::string, std::set<std::string>> vocab = {
			{ "tanks", { "capacity" } },
			{ "thrusters", { "part", "pos", "dir", "thrust", "isp", "ispRef", "minLevel", "tank", "feed", "exhausts", "plume", "gimbal" } }, // [m2a] minLevel [impl13] feed
			{ "lights", { "part", "type", "pos", "on", "dir", "umbra", "penumbra", "range", "diffuse", "colour", "size" } },
			{ "docks", { "part", "pos", "dir", "rot", "ids" } },
			{ "animations", { "components", "initial", "start", "duration", "sound", "soundLevel", "loop", "legacyKey" } },
			{ "actions", { "label", "key", "do", "enabledWhen", "event", "arm" } }, // [impl13] arm
			{ "sets", { "when", "points" } },
			{ "camera", { "part", "pos", "dir" } } };
		auto it = vocab.find (list);
		return it != vocab.end () && it->second.count (k);
	}

	// an element made, with what the author edited or added to the one it replaces
	json Merge (const Made &m, const std::string &list)
	{
		json r = m.e;
		if (m.old.is_null ()) return r;
		for (auto it = m.old.begin (); it != m.old.end (); ++it)
			if (it.key () != "id" && it.key () != "from" && it.key () != "edited" && !r.contains (it.key ()) && !KitMakes (list, it.key ())) r[it.key ()] = it.value ();
		std::vector<std::string> ed = StrList (m.old.value ("edited", json ()));
		for (const std::string &f : ed) {
			if (f == "id" || f == "from") continue;
			if (m.old.contains (f)) r[f] = m.old[f];
			else r.erase (f);
		}
		if (!ed.empty ()) r["edited"] = ed;
		return r;
	}

	// the document with the kit's elements made again
	json Rebuild (const json &old, const Derived &D, bool pure)
	{
		json doc = old;
		auto put = [&](json &target, const json &oldList, const std::vector<Made> &made, const std::string &list) {
			json l = json::array ();
			if (oldList.is_array ()) for (const json &o : oldList) if (!IsKitMade (o, D.frozen)) l.push_back (o);
			for (const Made &m : made) l.push_back (pure ? m.e : Merge (m, list));
			target = l;
		};
		for (const char *name : LISTS) {
			json ol = old.contains (name) ? old[name] : json::array ();
			put (doc[name], ol, D.lists.at (name), name);
			if (doc[name].empty ()) doc.erase (name);
		}
		{
			json ol = old.contains ("gear") && old["gear"].contains ("sets") ? old["gear"]["sets"] : json::array ();
			if (!doc.contains ("gear")) doc["gear"] = json::object ();
			put (doc["gear"]["sets"], ol, D.lists.at ("sets"), "sets");
			if (doc["gear"]["sets"].empty ()) doc["gear"].erase ("sets");
			if (doc["gear"].empty ()) doc.erase ("gear");
		}
		{
			bool oldKit = old.contains ("cockpit") && old["cockpit"].contains ("camera") && IsKitMade (old["cockpit"]["camera"], D.frozen);
			bool oldOwn = old.contains ("cockpit") && old["cockpit"].contains ("camera") && !oldKit;
			bool views = old.contains ("cockpit") && old["cockpit"].contains ("views"); // [cockpit] (with views the camera is the first view)
			if (D.camera && !oldOwn && !views) doc["cockpit"]["camera"] = pure ? D.camera->e : Merge (*D.camera, "camera");
			else if (!D.camera && oldKit) {
				doc["cockpit"].erase ("camera");
				if (doc["cockpit"].empty ()) doc.erase ("cockpit");
			}
		}
		{ // [cockpit] the default panel: made while the ship has no panel of its own (one the author edited is theirs)
			json ol = old.contains ("cockpit") && old["cockpit"].contains ("panels") && old["cockpit"]["panels"].is_array () ? old["cockpit"]["panels"] : json::array ();
			json l = json::array ();
			bool own = false;
			for (const json &p : ol) if (!IsKitMade (p, D.frozen)) { l.push_back (p); own = true; }
			if (!own && !D.panel.is_null ()) l.push_back (D.panel);
			if (!l.empty ()) doc["cockpit"]["panels"] = l;
			else if (doc.contains ("cockpit") && doc["cockpit"].contains ("panels")) {
				doc["cockpit"].erase ("panels");
				if (doc["cockpit"].empty ()) doc.erase ("cockpit");
			}
		}
		{
			json g = old.contains ("groups") ? old["groups"] : json::object ();
			// [accfixB] (B2) a kit engine whose engine group the author chose (TrackEdits' "group" tag on it, an engine the kit
			// still makes): its groups as the author left them, not the kit's (pure: the kit's, to compare with)
			std::set<std::string> own;
			if (!pure) {
				std::set<std::string> madeIds;
				for (const Made &m : D.lists.at ("thrusters")) madeIds.insert (Str (m.e, "id"));
				if (old.contains ("thrusters") && old["thrusters"].is_array ())
					for (const json &t : old["thrusters"])
						if (madeIds.count (Str (t, "id")) && IsKitMade (t, D.frozen) && Has (StrList (t.value ("edited", json ())), "group")) own.insert (Str (t, "id"));
			}
			auto keep = [&](const json &l) {
				json r = json::array ();
				if (l.is_array ()) for (const json &x : l) if (!(x.is_string () && D.kitThr.count (x.get<std::string> ()) && !own.count (x.get<std::string> ()))) r.push_back (x);
				return r;
			};
			for (auto kv : { std::make_pair ("main", &D.main), std::make_pair ("retro", &D.retro), std::make_pair ("hover", &D.hover) }) {
				json l = keep (g.value (kv.first, json::array ()));
				for (const std::string &s : *kv.second) if (!own.count (s)) l.push_back (s);
				if (l.empty ()) g.erase (kv.first);
				else g[kv.first] = l;
			}
			json rcs = g.value ("rcs", json::object ());
			for (const char *n : vdef::RCS_GROUPS) {
				json l = keep (rcs.value (n, json::array ()));
				auto it = D.rcs.find (n);
				if (it != D.rcs.end ()) for (const std::string &s : it->second) l.push_back (s);
				if (l.empty () && !D.jets) rcs.erase (n);
				else rcs[n] = l;
			}
			if (rcs.empty ()) g.erase ("rcs");
			else g["rcs"] = rcs;
			if (g.empty ()) doc.erase ("groups");
			else doc["groups"] = g;
		}
		return doc;
	}

	// [flights] the ship's animation a part made (one of its type's: its id, or <type>_<id>)
	std::string AnimOf (const VesselDef &def, const std::string &part, const std::string &aid)
	{
		for (const auto &a : def.animations) {
			json f = a.extra.value ("from", json ());
			bool has = (f.is_string () && f.get<std::string> () == part) || (f.is_array () && std::find (f.begin (), f.end (), json (part)) != f.end ());
			if (has && (a.id == aid || (a.id.size () > aid.size () && a.id.compare (a.id.size () - aid.size () - 1, std::string::npos, "_" + aid) == 0))) return a.id;
		}
		return std::string ();
	}
	// [flights] what kit parts give the aerodynamics and the gear besides their elements: a parachute's
	// drag element driven by its deploy animation, the wheel gear's nose-wheel steering and brakes
	void KitExtras (VesselDef &def, const Catalogue &cat)
	{
		auto &de = def.aero.dragElements;
		de.erase (std::remove_if (de.begin (), de.end (), [](const vdef::DragElement &d) { return d.extra.value ("generated", std::string ()) == "kit"; }), de.end ());
		json made = def.gear.extra.value ("kitMade", json::array ());
		for (const json &k : made) {
			if (k == "wheelBrake") def.gear.wheelBrake.reset ();
			if (k == "nosewheelSteering") def.gear.nosewheelSteering.reset ();
		}
		bool steer = false;
		double brake = 0;
		for (const Part &p : def.parts) {
			const Part &d = vdef::DataOf (def, p);
			json k = Kit (d);
			const Type *t = k.is_null () ? nullptr : cat.Find (Str (k, "type"));
			if (!t) continue;
			json e = cat.Entry (*t, Str (k, "size"), Str (k, "look"));
			json mk = t->data.value ("makes", json::object ());
			if (mk.contains ("dragElement") && e.contains ("chute")) {
				const json &c = e["chute"];
				vdef::DragElement x;
				x.id = p.id + "_chute", x.part = p.id;
				x.factor = Num (c, "factor", Num (c, "cd") * Num (c, "area"));
				x.ref = V3 (c.value ("ref", json ()));
				std::string an = AnimOf (def, d.id, "deploy");
				x.channel = an.empty () ? Str (c, "channel") : "anim:" + an;
				// [impl16] reefed, as real main canopies are: a tenth of its drag area until half way
				// through its deploy (the canopy stretched, the speed falling), then the rest. Opened
				// at once from 180 m/s it gave 8.6 g and tore the RCS blocks off (the second acceptance
				// playtest); reefed, about 4.7 g on paper
				if (Num (c, "reef", 0.1) > 0 && x.channel.rfind ("anim:", 0) == 0) {
					double r = Num (c, "reef", 0.1);
					char b[256];
					snprintf (b, sizeof (b), "min(%s, 0.5) * %.4g + max(%s - 0.5, 0) * %.4g", x.channel.c_str (), 2 * r, x.channel.c_str (), 2 * (1 - r));
					x.channel = b;
				}
				x.extra["generated"] = "kit", x.extra["from"] = p.id;
				de.push_back (x);
			}
			json td = mk.value ("touchdown", json::object ());
			if (td.value ("nosewheelSteering", false)) steer = true;
			brake += Num (td, "wheelBrake", 0);
		}
		made = json::array ();
		if (steer && !def.gear.nosewheelSteering) def.gear.nosewheelSteering = true, made.push_back ("nosewheelSteering");
		if (brake > 0 && !def.gear.wheelBrake) def.gear.wheelBrake = brake, made.push_back ("wheelBrake");
		if (made.empty ()) def.gear.extra.erase ("kitMade"); else def.gear.extra["kitMade"] = made;
	}

	// [accfixB] fix 1: the parts' mass and mass-weighted centre (design frame), as the kit's CG ring is made round it
	std::array<double, 4> PartsCentre (const VesselDef &def)
	{
		double M = 0;
		Vec3 c{};
		for (const Part &p : def.parts) {
			const Part &d = vdef::DataOf (def, p);
			c = Add (c, Mul (vdef::PlacementOf (def, p).Apply (d.cg ? *d.cg : Vec3{ 0, 0, 0 }), d.mass));
			M += d.mass;
		}
		return { M, c[0], c[1], c[2] };
	}

	void SyncPetals (VesselDef &def);
	void RewireImpl (VesselDef &def, const Catalogue &cat, const VesselDef *before)
	{
		SyncPetals (def); // [shapes] (a fairing's petals where its first is)
		json old = DocOf (def);
		Derived D = Derive (def, cat, old);
		json doc = Rebuild (old, D, false);
		// the ship's size: from the parts, unless the author gave another
		std::optional<double> s = SizeOf (def);
		bool derivedBefore = before && before->size && SizeOf (*before) && std::fabs (*before->size - *SizeOf (*before)) < 1e-9;
		if (s && (!def.size || derivedBefore)) doc["size"] = *s;
		FromDoc (doc, def);
		const std::array<double, 4> centre = PartsCentre (def); // [accfixB] fix 1 (the parts' mass and centre the base ring was made round)
		calc::Apply (def, cat); // [r19] (a Real or Future ship's calculated numbers; Legacy: nothing)
		// [accfixB] (B2) a stack launch on decouplers stands on a ring round its CG (the kit's base), which the calculation just
		// made moves (the parts' centres): the elements made once more from them - else the next rewire moved the ring, and
		// TrackEdits read the base as the author's edit (its points kept from then on)
		if (tech::StackLaunch (def) && tech::DecouplerStages (def) && PartsCentre (def) != centre) { // ([accfixB] fix 1: only when it moved)
			json old2 = DocOf (def);
			Derived D2 = Derive (def, cat, old2);
			json doc2 = Rebuild (old2, D2, false);
			if (doc2 != old2) { FromDoc (doc2, def); calc::Apply (def, cat); }
		}
		KitExtras (def, cat); // [flights] (a parachute's drag, the wheels' brakes and steering)
		if (partsaero::Uses (def, &cat)) partsaero::Make (def, &cat); // [shape-edit] ("From the parts" aerodynamics follow the parts) [flights] (kit fins too)
		else { // [B1] (the last wing or fin gone: what the parts made for it goes too - an airfoil naming a removed part
			// made the definition invalid, and the saved ship was made without it: no mesh when opened again)
			auto orphan = [&](const std::string &part, const json &extra) { return extra.is_object () && extra.value ("generated", std::string ()) == "parts" && !part.empty () && !def.FindPart (part); };
			auto &af = def.aero.airfoils;
			af.erase (std::remove_if (af.begin (), af.end (), [&](const vdef::Airfoil &a) { return orphan (a.part, a.extra); }), af.end ());
			auto &sf = def.aero.surfaces;
			sf.erase (std::remove_if (sf.begin (), sf.end (), [&](const vdef::Surface &x) { return orphan (x.part, x.extra); }), sf.end ());
		}
	}

	// the parts hanging from part id placed again (before: the ship as it was)
	void PlaceChildrenImpl (VesselDef &def, const std::string &id, const VesselDef &before)
	{
		const Part *pp = def.FindPart (id);
		const Part *pb = before.FindPart (id);
		if (!pp || !pb) return;
		Placement P = vdef::PlacementOf (def, *pp), Pb = vdef::PlacementOf (before, *pb);
		std::vector<std::string> kids;
		for (const Part &c : def.parts) if (c.parent == id && c.mirrorOf.empty ()) kids.push_back (c.id);
		for (const std::string &cid : kids) {
			Part *c = FindPartMut (def, cid);
			const Part *cb = before.FindPart (cid);
			if (!c || !cb) continue;
			// its rotation as it was on the parent
			Mat3 R = MM (P.rot, MM (Tr (Pb.rot), RotOf (*cb)));
			Vec3 pos;
			const vdef::Node *pn = PartNode (vdef::DataOf (def, *pp), c->attachNode), *cn = PartNode (*c, c->attachAt); // [accfixD] (a twin's: its source's)
			if (pn && cn) {
				// [gizmo19] a part moved off its node by hand (the gizmo) keeps that offset (in its parent's frame)
				Vec3 off{ 0, 0, 0 };
				// (only where it hung the same way before: re-linked parts - RemoveOnly, Reroot - are seated afresh)
				bool same = cb->parent == id && cb->attachNode == c->attachNode && cb->attachAt == c->attachAt;
				const vdef::Node *pnb = same ? PartNode (vdef::DataOf (before, *pb), cb->attachNode) : nullptr, *cnb = same ? PartNode (*cb, cb->attachAt) : nullptr;
				if (pnb && cnb) {
					Mat3 Rb = RotOf (*cb);
					Vec3 posb;
					SeatOnNode (Pb, *pnb, *cnb, &Rb, 0, posb, Rb);
					Vec3 o = Sub (cb->pos, posb);
					if (Len (o) > 1e-4) off = MV (P.rot, MV (Tr (Pb.rot), o));
				}
				SeatOnNode (P, *pn, *cn, &R, 0, pos, R);
				for (int i = 0; i < 3; i++) pos[i] += off[i];
			}
			else pos = P.Apply (Pb.Unapply (cb->pos)); // (on its surface, or free: where it was on the parent)
			SetPlace (*c, pos, R);
			PlaceChildrenImpl (def, cid, before);
		}
	}

	// a part seated again on its parent (its own nodes changed): its rotation kept (fresh: from the
	// node or surface, for a part that gave no place)
	// [accfixD] (before: the ship before its nodes changed - a part moved off its node by hand keeps that offset, as
	// PlaceChildren keeps it: M6, a tank's typed length resized it where it was instead of moving it)
	void Reseat (VesselDef &def, const std::string &id, const json &entry, bool fresh = false, const VesselDef *before = nullptr)
	{
		Part *p = FindPartMut (def, id);
		if (!p || p->parent.empty ()) return;
		const Part *par = def.FindPart (p->parent);
		if (!par) return;
		Placement P = vdef::PlacementOf (def, *par);
		Mat3 R = RotOf (*p);
		Vec3 pos;
		if (!p->attachNode.empty () && !p->attachAt.empty ()) {
			const vdef::Node *pn = PartNode (vdef::DataOf (def, *par), p->attachNode), *cn = PartNode (*p, p->attachAt); // [accfixD] (a twin's: its source's)
			if (!pn || !cn) return;
			Vec3 off{ 0, 0, 0 };
			const Part *pb = before && !fresh ? before->FindPart (id) : nullptr;
			const Part *parb = pb ? before->FindPart (pb->parent) : nullptr;
			if (parb && pb->parent == p->parent && pb->attachNode == p->attachNode && pb->attachAt == p->attachAt) {
				const vdef::Node *pnb = PartNode (vdef::DataOf (*before, *parb), pb->attachNode), *cnb = PartNode (*pb, pb->attachAt);
				if (pnb && cnb) {
					Mat3 Rb = RotOf (*pb);
					Vec3 posb;
					SeatOnNode (vdef::PlacementOf (*before, *parb), *pnb, *cnb, &Rb, 0, posb, Rb);
					const Vec3 o = Sub (pb->pos, posb);
					if (Len (o) > 1e-4) off = o;
				}
			}
			SeatOnNode (P, *pn, *cn, fresh ? nullptr : &R, 0, pos, R);
			for (int i = 0; i < 3; i++) pos[i] += off[i];
		} else if (p->attachExtra.contains ("surface")) {
			const json &s = p->attachExtra["surface"];
			vdef::Node m;
			if (!SurfaceNode (entry, LoftOnSurface (Kit (vdef::DataOf (def, *p))), m)) return; // [r19] (a canopy, a nacelle: by its base)
			SeatOnSurface (P, V3 (s.value ("pos", json ())), V3 (s.value ("normal", json ()), Vec3{ 0, 0, 1 }), m, fresh ? nullptr : &R, 0, pos, R);
		} else return;
		SetPlace (*p, pos, R);
	}

	// a kit part's values replaced by those of an entry (its edited fields kept), its kit key updated
	void TakeValues (json &pj, const Type &t, const json &e)
	{
		json k = pj.value ("kit", json::object ());
		std::vector<std::string> ed = StrList (k.value ("edited", json ()));
		json v = KitValues (e);
		for (const char *f : KIT_FIELDS) {
			if (Has (ed, f)) continue;
			if (v.contains (f)) pj[f] = v[f];
			else pj.erase (f);
		}
		k["size"] = Str (e, "id");
		k["version"] = t.version;
		if (e.contains ("look")) k["look"] = e["look"];
		pj["kit"] = k;
	}

	json *PartJson (json &doc, const std::string &id)
	{
		if (!doc.contains ("parts")) return nullptr;
		for (json &p : doc["parts"]) if (Str (p, "id") == id) return &p;
		return nullptr;
	}

	void Rebury (VesselDef &def, const Catalogue &cat, const std::string &part); // [r19] (task 5.2; below AddPart)
	bool ChangeEntry (VesselDef &def, const Catalogue &cat, const std::string &part, const std::string &size, const std::string &look, std::string *err)
	{
		auto fail = [&](const std::string &s) { if (err) *err = s; return false; };
		const Part *p = def.FindPart (part);
		if (!p) return fail ("no part \"" + part + "\"");
		if (!p->mirrorOf.empty ()) return fail ("\"" + part + "\" is a mirror image: change " + p->mirrorOf);
		json k = Kit (*p);
		if (k.is_null ()) return fail ("\"" + part + "\" is not a kit part");
		const Type *t = cat.Find (Str (k, "type"));
		if (!t) return fail ("the part type " + Str (k, "type") + " is not installed");
		if (!t->FindSize (size)) return fail (t->title + " has no size \"" + size + "\"");
		if (!t->HasLook (look)) return fail (t->title + " has no look \"" + look + "\"");
		json e = KitEntry (cat, *t, k, size, look); // [accfixD] fix 1 (a side node made for it: made again for the size)
		// its own node on the parent must still be there
		if (!p->attachAt.empty () && !EntryNode (e, p->attachAt)) return fail ("the size has no node \"" + p->attachAt + "\" to hang from");
		VesselDef before = def;
		json doc = DocOf (def);
		json *pj = PartJson (doc, part);
		TakeValues (*pj, *t, e);
		if (!FromDoc (doc, def)) return fail ("the definition could not be read back");
		Reseat (def, part, e, false, &before); // [accfixD] (moved off its node by hand: kept so)
		PlaceChildrenImpl (def, part, before);
		RewireImpl (def, cat, &before);
		Rebury (def, cat, part); // [r19] (task 5.2: the roots on it)
		return true;
	}

	// the kit's elements as made from the parts (no edits), as the definition writes them
	json PureDoc (const VesselDef &def, const Catalogue &cat, Derived &D)
	{
		json old = DocOf (def);
		D = Derive (def, cat, old);
		return Canon (Rebuild (old, D, true));
	}

	// a kit part's type, its version as made and as installed
	bool Current (const VesselDef &def, const Catalogue &cat, const Part &p)
	{
		json k = Kit (vdef::DataOf (def, p));
		if (k.is_null ()) return false;
		const Type *t = cat.Find (Str (k, "type"));
		return t && (int)Num (k, "version") == t->version;
	}

	// [shapes] a shape part's kit key: its primitive and parameters (and symmetry tag)
	json ShapeKey (const json &e, const std::string &sym)
	{
		json k = json::object ();
		k["shape"] = e.value ("shape", json ());
		k["params"] = e.value ("params", json::object ());
		if (e.contains ("id") && e["id"].is_string ()) k["starter"] = e["id"]; // [shape-edit] (the starter it began as)
		if (e.contains ("inside") && e["inside"].is_object ()) k["inside"] = e["inside"]; // [r19] (a template's inside tank: the external tank's)
		if (e.contains ("kitNodes") && e["kitNodes"].is_array ()) k["nodes"] = e["kitNodes"]; // [accfixB] (a template's nodes on its surface: the orbiter's engine nodes)
		if (e.value ("surface", false)) k["surface"] = true; // [r19] (task 5.2: a template that sits on a hull's surface)
		if (!sym.empty ()) k["sym"] = sym;
		return k;
	}
	// [shapes] a fairing's other petals beside its first (id): the same parent, the same place, turned
	// about the fairing's axis; one symmetry tag for them all (the first's, made if it has none)
	bool AddPetals (VesselDef &def, const std::string &id, const json &e)
	{
		int n = (int)Num (e, "petals");
		if (n < 2) return true;
		const Part *p0 = def.FindPart (id);
		if (!p0) return false;
		json doc = DocOf (def);
		json *pj = PartJson (doc, id);
		std::string tag = Str ((*pj)["kit"], "sym");
		if (tag.empty ()) {
			tag = id + "_petals";
			(*pj)["kit"]["sym"] = tag;
		}
		(*pj)["kit"]["petal"] = 0;
		(*pj)["kit"]["petalOf"] = id; // [4.4] (its petals' own group: fairings in one symmetry keep theirs apart)
		Placement P = vdef::PlacementOf (def, *p0);
		for (int k = 1; k < n; k++) {
			json q = *pj;
			std::string pid = id + "_p" + std::to_string (k + 1);
			for (int m = 2; def.FindPart (pid); m++) pid = id + "_p" + std::to_string (k + 1) + "_" + std::to_string (m);
			q["id"] = pid;
			q.erase ("attach");
			q.erase ("nodes");
			if (!p0->parent.empty ()) q["parent"] = p0->parent;
			q["kit"]["petal"] = k;
			Mat3 R = MM (P.rot, vdef::RotationDeg (Vec3{ 0, 0, 360.0 * k / n }));
			Part tmp;
			SetPlace (tmp, p0->pos, R);
			q["pos"] = json::array ({ tmp.pos[0], tmp.pos[1], tmp.pos[2] });
			q["rot"] = json::array ({ tmp.rot[0], tmp.rot[1], tmp.rot[2] });
			doc["parts"].push_back (q);
		}
		return FromDoc (doc, def);
	}

	// [4.4] a fairing's petal's first petal (the part shaped): its group's (petalOf); an older ship's, by the
	// symmetry tag ([4.4 fix1] of a radial pair, the first where the petal stands); the part itself if a first
	const Part *FirstPetalOf (const VesselDef &def, const Part &p)
	{
		json k = Kit (p);
		if (!k.contains ("petal")) return nullptr;
		if ((int)Num (k, "petal") == 0) return &p;
		if (!Str (k, "petalOf").empty ()) return def.FindPart (Str (k, "petalOf"));
		if (Str (k, "sym").empty ()) return nullptr;
		const Part *first = nullptr;
		double best = 1e30;
		for (const Part &q : def.parts) {
			json kq = Kit (q);
			if (!kq.contains ("petal") || (int)Num (kq, "petal") != 0 || Str (kq, "sym") != Str (k, "sym")) continue;
			double d2 = 0;
			for (int i = 0; i < 3; i++) d2 += (q.pos[i] - p.pos[i]) * (q.pos[i] - p.pos[i]);
			if (d2 < best) best = d2, first = &q;
		}
		return first;
	}

	// [shapes] a fairing's other petals put where its first is (turned about its axis), with its values
	void SyncPetals (VesselDef &def)
	{
		for (Part &p : def.parts) {
			json k = Kit (p);
			if (!k.contains ("petal") || (int)Num (k, "petal") == 0 || (Str (k, "sym").empty () && Str (k, "petalOf").empty ())) continue;
			const Part *first = FirstPetalOf (def, p);
			if (!first) continue;
			int n = (int)Num (Kit (*first).value ("params", json::object ()), "petals");
			if (n < 2) continue;
			Placement P = vdef::PlacementOf (def, *first);
			Mat3 R = MM (P.rot, vdef::RotationDeg (Vec3{ 0, 0, 360.0 * Num (k, "petal") / n }));
			SetPlace (p, first->pos, R);
			p.mesh = first->mesh, p.mass = first->mass, p.cg = first->cg, p.inertia = first->inertia, p.inertiaAuto = first->inertiaAuto;
			p.hulls = first->hulls, p.collision = first->collision;
		}
	}

	json *ElementJson (json &doc, const std::string &path)
	{
		size_t s = path.find ('/');
		if (s == std::string::npos) return nullptr;
		std::string list = path.substr (0, s), id = path.substr (s + 1);
		if (path == "cockpit/camera") return doc.contains ("cockpit") && doc["cockpit"].contains ("camera") ? &doc["cockpit"]["camera"] : nullptr;
		json *l = nullptr;
		if (list == "gear" && id.rfind ("sets/", 0) == 0) { id = id.substr (5); if (doc.contains ("gear") && doc["gear"].contains ("sets")) l = &doc["gear"]["sets"]; }
		else if (list == "parts" || Has (std::vector<std::string> (std::begin (LISTS), std::end (LISTS)), list)) l = doc.contains (list) ? &doc[list] : nullptr;
		if (!l) return nullptr;
		for (json &x : *l) if (Str (x, "id") == id) return &x;
		return nullptr;
	}
}

// =======================================================================

bool IsKitPart (const VesselDef &def, const std::string &part)
{
	const Part *p = def.FindPart (part);
	return p && !Kit (vdef::DataOf (def, *p)).is_null ();
}

std::string KitType (const VesselDef &def, const std::string &part, std::string *size, std::string *look)
{
	const Part *p = def.FindPart (part);
	if (!p) return std::string ();
	json k = Kit (vdef::DataOf (def, *p));
	if (size) *size = Str (k, "size");
	if (look) *look = Str (k, "look");
	return Str (k, "type");
}

// [r19] (task 5.2; design 19, 6.3) buried roots: a wing, tail or canard of the Airframe group (its kit key's
// "surface") on a hull has its root extended inward until it is buried in the host (no gap at the root), as the
// panel's inset (kit::RootExtension) - when it is placed, slid over the skin, reshaped, or its host is reshaped or
// resized, or moved by the gizmo. An inset typed by hand is the author's: kit.insetByHand, set by the caller that
// knows (SetInsetByHand: Shape mode's field; cleared by Start again from), never inferred from an edit's parameters
namespace {
	bool SetShapeImpl (VesselDef &def, const Catalogue &cat, const std::string &part, const json &params, std::string *err, bool keepStarter);
	bool RootPanel (const Part &p) { json k = Kit (p); return Str (k, "shape") == "panel" && k.value ("surface", false); }
	bool BuriesItsRoot (const Part &p)
	{
		return p.mirrorOf.empty () && !p.parent.empty () && p.attachExtra.contains ("surface") && RootPanel (p) && !Kit (p).value ("insetByHand", false);
	}
	/// the part's root, and those of the panels on its surface, buried again (a mirror twin: its source's)
	void Rebury (VesselDef &def, const Catalogue &cat, const std::string &part)
	{
		const Part *p = def.FindPart (part);
		if (!p) return;
		const std::string src = p->mirrorOf.empty () ? part : p->mirrorOf;
		std::set<std::string> hosts{ part, src }; // [fix2] (and the part's mirror twins: a fin pair dropped on the twin wing)
		for (const Part &q : def.parts) if (q.mirrorOf == src) hosts.insert (q.id);
		std::vector<std::string> ids;
		for (const Part &q : def.parts) if ((q.id == src || hosts.count (q.parent)) && BuriesItsRoot (q)) ids.push_back (q.id);
		for (const std::string &id : ids) {
			double x = RootExtension (def, id);
			const Part *q = def.FindPart (id);
			json pp = q ? Kit (*q).value ("params", json::object ()) : json ();
			if (!q || x < 0 || std::fabs (x - pp.value ("inset", 0.0)) <= 1e-4) continue;
			pp["inset"] = x;
			SetShapeImpl (def, cat, id, pp, nullptr, true); // (still its template: the starter kept)
		}
	}
}

void ReburyRoots (VesselDef &def, const Catalogue &cat, const std::string &part) { Rebury (def, cat, part); } // [fix2]

std::string AddPart (VesselDef &def, const Catalogue &cat, const NewPart &np, const Attach &at, std::string *err)
{
	auto fail = [&](const std::string &s) { if (err) *err = s; return std::string (); };
	const Type *t = cat.Find (np.type);
	if (!t) return fail ("no part type \"" + np.type + "\" in the installed kits");
	std::string size = np.size.empty () ? t->sizes.front ().id : np.size;
	if (!t->FindSize (size)) return fail (t->title + " has no size \"" + size + "\"");
	std::string look = np.look.empty () ? t->DefaultLook () : np.look;
	if (!t->HasLook (look)) return fail (t->title + " has no look \"" + look + "\"");
	json e = cat.Entry (*t, size, look);
	if (IsShapeType (*t) && !np.params.is_null ()) { // [shapes] (a shape's own parameters)
		std::string se;
		e = ShapeEntry (ShapeKind (*t), np.params, &se); // [r19] (an Airframe type: its primitive)
		if (e.is_null ()) return fail (se);
	}
	if (IsShapeType (*t) && ShapeKind (*t) == "panel" && at.mode == Attach::SURFACE) { // [shape-edit] a wing on a left side is a left wing
		const Part *hp = def.FindPart (at.parent);
		Vec3 n = hp ? vdef::PlacementOf (def, *hp).ApplyDir (at.normal) : at.normal;
		json pp = e.value ("params", json::object ());
		bool left = n[0] < -0.3;
		if (left != (pp.value ("hand", std::string ()) == "left")) {
			if (left) pp["hand"] = "left"; else pp.erase ("hand");
			std::string se;
			json e2 = ShapeEntry (ShapeKind (*t), pp, &se);
			if (!e2.is_null ()) { for (const char *k : { "id", "title", "picture", "part", "surface", "inside" }) if (e.contains (k)) e2[k] = e[k]; e = e2; } // [r19] (its template's tags kept)
		}
	}
	std::string id = np.id;
	if (id.empty ()) { // ([build] the type's first word: engine_kero_l -> engine, engine2 ...)
		std::string base = t->id.substr (0, t->id.find ('_'));
		id = base;
		for (int n = 2; def.FindPart (id); n++) id = base + std::to_string (n);
	} else if (def.FindPart (id)) return fail ("a part \"" + id + "\" exists already");

	json pj = json::object ();
	pj["id"] = id;
	json v = KitValues (e);
	for (auto it = v.begin (); it != v.end (); ++it) pj[it.key ()] = it.value ();
	pj["kit"] = IsShapeType (*t) ? ShapeKey (e, np.sym) : KitKey (*t, e, look, np.sym); // [shapes]
	if (IsHollow (*t)) { pj["kit"]["hollow"] = true; if (e.contains ("inside")) pj["kit"]["inside"] = e["inside"]; } // [flights] (it may share a node with what sits inside it)

	Vec3 pos{};
	Mat3 R{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
	const Part *par = at.parent.empty () ? nullptr : def.FindPart (at.parent);
	switch (at.mode) {
	case Attach::ROOT:
		if (!def.parts.empty ()) return fail ("the ship has its first part: attach this one to it");
		break;
	case Attach::NODE: {
		if (!par) return fail ("no part \"" + at.parent + "\" to attach to");
		const vdef::Node *pn = PartNode (vdef::DataOf (def, *par), at.parentNode); // [accfixD] (M5: a mirror twin's nodes are its source's)
		if (!pn) return fail ("\"" + at.parent + "\" has no node \"" + at.parentNode + "\"");
		{ // [flights] a node holds one part, or a hollow part and the part inside it
			std::vector<const Part *> occ;
			for (const Part &o : def.parts) if (o.parent == at.parent && o.attachNode == at.parentNode) occ.push_back (&o);
			bool ok = occ.empty () || (occ.size () == 1 && Kit (vdef::DataOf (def, *occ[0])).value ("hollow", false) != IsHollow (*t));
			if (!ok) return fail ("the node \"" + at.parentNode + "\" of \"" + at.parent + "\" is taken by \"" + occ[0]->id + "\"");
		}
		const json *cn = nullptr;
		if (!at.node.empty ()) {
			cn = EntryNode (e, at.node);
			if (!cn) return fail (t->title + " has no node \"" + at.node + "\"");
		} else if (e.contains ("nodes")) {
			// (the node facing the parent's: of its kind if there is one, most nearly opposite)
			std::string kind;
			const json pe = Kit (vdef::DataOf (def, *par)).is_null () ? json () : [&] {
				json k = Kit (vdef::DataOf (def, *par));
				if (k.contains ("shape")) return ShapeEntryOf (k); // [shape-edit] (its nodes' kinds)
				const Type *pt = cat.Find (Str (k, "type"));
				return pt ? KitEntry (cat, *pt, k, Str (k, "size"), Str (k, "look")) : json (); // [accfixD] fix 1
			} ();
			if (const json *pnj = pe.is_null () ? nullptr : EntryNode (pe, at.parentNode)) kind = Str (*pnj, "kind");
			// [accfixD] (M4) a body on a side node (a side decoupler's) with no side node of its own hangs by its side, parallel
			// to the decoupler's host: a side node made on it (its kit key's "side" gives it again). [fix 1] A shaped body of
			// revolution or loft, or a kit body along its axis (a stock tank); not a panel, plate or box
			if (kind == "side" && !HasSideNode (e) && SideBody (*t, e)) {
				json sn = SideNode (e);
				if (!sn.is_null ()) {
					e["nodes"].push_back (sn);
					json y = json::object ();
					for (const char *k : { "id", "pos", "dir", "up", "size" }) y[k] = sn[k];
					pj["nodes"].push_back (y);
					pj["kit"]["side"] = true;
				}
			}
			double best = 2;
			for (int pass = 0; pass < 2 && !cn; pass++)
				for (const json &n : e["nodes"]) {
					if (pass == 0 && !kind.empty () && Str (n, "kind") != kind) continue;
					double d = Dot (Unit (V3 (n.value ("dir", json ()), Vec3{ 0, 0, 1 })), Unit (pn->dir));
					if (d < best) { best = d; cn = &n; }
				}
		}
		if (!cn) return fail (t->title + " has no node to attach by");
		SeatOnNode (vdef::PlacementOf (def, *par), *pn, NodeOf (*cn), nullptr, at.roll, pos, R);
		pj["attach"] = json{ { "to", at.parent }, { "node", at.parentNode }, { "at", Str (*cn, "id") } };
		break;
	}
	case Attach::SURFACE: {
		if (!par) return fail ("no part \"" + at.parent + "\" to attach to");
		vdef::Node m;
		if (!SurfaceNode (e, LoftOnSurface (e), m)) return fail (t->title + " has no node to mount it by"); // [r19] (a canopy, a nacelle: by its base)
		Vec3 n = Unit (at.normal);
		SeatOnSurface (vdef::PlacementOf (def, *par), at.pos, n, m, nullptr, at.roll, pos, R);
		pj["attach"] = json{ { "to", at.parent }, { "surface", json{ { "pos", J3 (at.pos, 1e5) }, { "normal", J3 (n, 1e6) } } } };
		break;
	}
	case Attach::FREE:
		if (!at.parent.empty ()) {
			if (!par) return fail ("no part \"" + at.parent + "\" to hang it from");
			pj["parent"] = at.parent;
		}
		pos = at.pos;
		R = vdef::RotationDeg (at.rot);
		break;
	}
	Part tmp;
	SetPlace (tmp, pos, R);
	if (tmp.pos != Vec3{ 0, 0, 0 }) pj["pos"] = json::array ({ tmp.pos[0], tmp.pos[1], tmp.pos[2] });
	if (tmp.rot != Vec3{ 0, 0, 0 }) pj["rot"] = json::array ({ tmp.rot[0], tmp.rot[1], tmp.rot[2] });

	VesselDef before = def;
	json doc = DocOf (def);
	doc["parts"].push_back (pj);
	if (!FromDoc (doc, def)) { ReplaceDef (def, std::move (before)); return fail ("the part could not be read back"); }
	if (IsShapeType (*t) && !AddPetals (def, id, e)) { ReplaceDef (def, std::move (before)); return fail ("the fairing's petals could not be made"); } // [shapes]
	RewireImpl (def, cat, &before);
	Rebury (def, cat, id); // [r19] (task 5.2) a wing, tail or canard dropped on a hull: its root buried in it
	return id;
}

bool SetSize (VesselDef &def, const Catalogue &cat, const std::string &part, const std::string &size, std::string *err)
{
	std::string look;
	KitType (def, part, nullptr, &look);
	return ChangeEntry (def, cat, part, size, look, err);
}

bool SetLook (VesselDef &def, const Catalogue &cat, const std::string &part, const std::string &look, std::string *err)
{
	std::string size;
	KitType (def, part, &size, nullptr);
	return ChangeEntry (def, cat, part, size, look, err);
}

bool StepSize (VesselDef &def, const Catalogue &cat, const std::string &part, int step, std::string *err)
{
	std::string size;
	const Type *t = cat.Find (KitType (def, part, &size));
	if (!t) { if (err) *err = "not a kit part of an installed type"; return false; }
	int i = 0;
	while (i < (int)t->sizes.size () && t->sizes[i].id != size) i++;
	int j = i + (step < 0 ? -1 : 1);
	if (i >= (int)t->sizes.size () || j < 0 || j >= (int)t->sizes.size ()) { if (err) *err = "no other size that way"; return false; }
	return SetSize (def, cat, part, t->sizes[j].id, err);
}

std::vector<std::string> RemovePart (VesselDef &def, const Catalogue &cat, const std::string &part)
{
	std::vector<std::string> gone;
	if (!def.FindPart (part)) return gone;
	gone.push_back (part);
	for (bool more = true; more; ) { // (what hangs from it, and the mirror images of all that)
		more = false;
		for (const Part &p : def.parts)
			if (!Has (gone, p.id) && (Has (gone, p.parent) || Has (gone, p.mirrorOf))) { gone.push_back (p.id); more = true; }
		for (const Part &p : def.parts) // [shapes] (a fairing's petals go together)
			if (!Has (gone, p.id) && Kit (p).contains ("petal"))
				for (const std::string &g : std::vector<std::string> (gone))
					if (const Part *q = def.FindPart (g))
						if (Kit (*q).contains ("shape") && (!Str (Kit (p), "petalOf").empty () ? Str (Kit (p), "petalOf") == q->id // [4.4] (its own fairing's)
							: !Str (Kit (p), "sym").empty () && Str (Kit (*q), "sym") == Str (Kit (p), "sym") && std::fabs (q->pos[0] - p.pos[0]) + std::fabs (q->pos[1] - p.pos[1]) + std::fabs (q->pos[2] - p.pos[2]) < 1e-4)) { gone.push_back (p.id); more = true; break; } // ([fix1] an older pair's: where it stands)
	}
	VesselDef before = def;
	def.parts.erase (std::remove_if (def.parts.begin (), def.parts.end (), [&](const Part &p) { return Has (gone, p.id); }), def.parts.end ());
	RewireImpl (def, cat, &before);
	return gone;
}

void Rewire (VesselDef &def, const Catalogue &cat)
{
	RewireImpl (def, cat, nullptr);
}

void PlaceChildren (VesselDef &def, const std::string &part, const VesselDef &before)
{
	PlaceChildrenImpl (def, part, before);
}

// =======================================================================
// Edited fields

std::vector<std::string> Edited (const VesselDef &def, const std::string &path)
{
	json doc = DocOf (def);
	json *x = ElementJson (doc, path);
	if (!x) return {};
	if (path.rfind ("parts/", 0) == 0) return StrList (x->value ("kit", json::object ()).value ("edited", json ()));
	return StrList (x->value ("edited", json ()));
}

namespace {
	// [impl15] TrackEdits' tags ("edited" in a part's kit and in the elements' bags) put into def
	// where they are, the rest of def left as it is: Edited () runs it before each commit, and the
	// hangar's panels hold pointers into def for the rest of the frame (Document::Commit). Def made
	// anew (its parts and elements freed) only if what the tags changed is more than their bags.
	template <typename T>
	bool SameIds (const std::vector<T> &a, const std::vector<T> &b)
	{
		if (a.size () != b.size ()) return false;
		for (size_t i = 0; i < a.size (); i++) if (a[i].id != b[i].id) return false;
		return true;
	}
	template <typename T>
	void TakeExtras (std::vector<T> &to, const std::vector<T> &from)
	{
		for (size_t i = 0; i < to.size (); i++) to[i].extra = from[i].extra;
	}
	void TagsFromDoc (const json &doc, VesselDef &def)
	{
		VesselDef nd;
		std::vector<vdef::Finding> f;
		if (!vdef::Parse (vdef::Dump (doc), nd, f)) return;
		if (SameIds (def.parts, nd.parts) && SameIds (def.tanks, nd.tanks) && SameIds (def.thrusters, nd.thrusters)
			&& SameIds (def.lights, nd.lights) && SameIds (def.docks, nd.docks) && SameIds (def.animations, nd.animations)
			&& SameIds (def.actions, nd.actions) && SameIds (def.gear.sets, nd.gear.sets)) {
			TakeExtras (def.parts, nd.parts);
			TakeExtras (def.tanks, nd.tanks);
			TakeExtras (def.thrusters, nd.thrusters);
			TakeExtras (def.lights, nd.lights);
			TakeExtras (def.docks, nd.docks);
			TakeExtras (def.animations, nd.animations);
			TakeExtras (def.actions, nd.actions);
			TakeExtras (def.gear.sets, nd.gear.sets);
			def.cockpit.cameraExtra = nd.cockpit.cameraExtra;
			if (vdef::Write (def) == vdef::Write (nd)) return;
		}
		ReplaceDef (def, std::move (nd)); // [impl17]
	}
}

int TrackEdits (VesselDef &def, const Catalogue &cat) { return TrackEdits (def, cat, nullptr); }

bool StanceAfterSteps (VesselDef &def, const Catalogue &cat, const VesselDef &before)
{
	if (tech::StackLaunch (def) == tech::StackLaunch (before)) return false;
	TrackEdits (def, cat, &before); // (the stance changed against before: rewired, the base made again)
	return true;
}

bool Restance (VesselDef &def, const Catalogue &cat)
{
	if (!tech::StackLaunch (def)) return false; // ([accfixA] fix 1: not when its main engines push across its axis either)
	auto base = std::find_if (def.gear.sets.begin (), def.gear.sets.end (), [](const vdef::TouchdownSet &s) { return s.id == "base"; });
	if (base == def.gear.sets.end () || !base->extra.contains ("from")) return false; // (none, or not the kit's)
	// (as the rule stands it: first, a ring across the axis at the tail - one z)
	bool ring = base == def.gear.sets.begin () && base->points.size () >= 3;
	for (const auto &q : base->points) ring = ring && std::fabs (q.pos[2] - base->points[0].pos[2]) < 1e-6;
	if (ring || !StrList (base->extra.value ("edited", json ())).empty ()) return false; // (the author's own, any field of it: kept)
	VesselDef was = def;
	def.gear.sets.erase (base);
	RewireImpl (def, cat, nullptr); // (the kit's base made again: on its tail, the first set)
	if (vdef::Write (def) == vdef::Write (was)) return false;
	return true;
}

int TrackEdits (VesselDef &def, const Catalogue &cat, const VesselDef *before)
{
	int changed = 0;
	auto tag = [&](json &x, json &holder, const std::string &f, bool on) {
		(void)x;
		std::vector<std::string> ed = StrList (holder.value ("edited", json ()));
		bool has = Has (ed, f);
		if (on == has) return;
		if (on) ed.push_back (f);
		else ed.erase (std::find (ed.begin (), ed.end (), f));
		if (ed.empty ()) holder.erase ("edited");
		else holder["edited"] = ed;
		changed++;
	};
	json doc = DocOf (def);
	// [r19] on a Real or Future ship a calculated number is compared with its calculation, not the kit's value
	std::vector<calc::Value> calcs = calc::Values (def, cat);
	// the parts' own fields
	for (json &pj : doc["parts"]) {
		const Part *p = def.FindPart (Str (pj, "id"));
		if (!p || !p->mirrorOf.empty () || !Current (def, cat, *p) || !pj.contains ("kit")) continue;
		json &k = pj["kit"];
		const Type *t = cat.Find (Str (k, "type"));
		json e = KitEntry (cat, *t, k, Str (k, "size"), Str (k, "look"));
		if (e.is_null ()) continue;
		json kv = CanonPart (KitValues (e));
		for (const calc::Value &v : calcs) if (v.path == "parts/" + Str (pj, "id")) kv[v.field] = v.value; // [r19]
		for (const char *f : EDITABLE) {
			json a = pj.contains (f) ? pj[f] : json (), b = kv.contains (f) ? kv[f] : json ();
			tag (pj, k, f, a != b);
		}
	}
	// [merge] an edit of the parts' own fields (before: the ship as last committed): the elements are still
	// worked out from the parts as they were (a Real ship's gear springs from the old ship mass), so they are not
	// compared yet - the parts' tags put in (a typed calculated mass pinned), the ship rewired from them, and
	// the elements then compared with what that makes (else the stale numbers read as the author's edits)
	if (before) {
		bool partsChanged = false;
		{
			json now = DocOf (def), was = DocOf (*before);
			auto field = [](const json &doc, const std::string &id, const char *f) -> json {
				if (doc.contains ("parts")) for (const json &pj : doc["parts"]) if (Str (pj, "id") == id) return pj.contains (f) ? pj[f] : json ();
				return json ();
			};
			for (const Part &p : def.parts) {
				if (!before->FindPart (p.id)) continue;
				for (const char *f : EDITABLE) if (field (now, p.id, f) != field (was, p.id, f)) partsChanged = true;
			}
		}
		// [r19] (task 6.4) likewise when the sequence or the stack made it a stack launch or no longer one: the base set the
		// stance rule made stands the other way now (tech::StackLaunch), the old one not the author's edit
		const bool stanceChanged = tech::StackLaunch (def) != tech::StackLaunch (*before);
		if (partsChanged || stanceChanged) {
			TagsFromDoc (doc, def);
			RewireImpl (def, cat, before);
			doc = DocOf (def);
			calcs = calc::Values (def, cat);
		}
	}
	// the elements' fields
	Derived D;
	json pure = PureDoc (def, cat, D);
	for (const calc::Value &v : calcs) { // [r19] (the elements' calculated numbers)
		size_t k = v.path.rfind ('/');
		std::string list = v.path.substr (0, k), id = v.path.substr (k + 1);
		json *l = list == "gear/sets" ? (pure.contains ("gear") && pure["gear"].contains ("sets") ? &pure["gear"]["sets"] : nullptr) : (pure.contains (list) ? &pure[list] : nullptr);
		if (!l || !l->is_array ()) continue;
		for (json &x : *l) {
			if (Str (x, "id") != id) continue;
			if (list == "gear/sets") { if (x.contains ("points")) for (json &q : x["points"]) q[v.field] = v.value; }
			else x[v.field] = v.value;
		}
	}
	std::set<std::string> stale;
	for (const Part &p : def.parts) {
		const json k = Kit (vdef::DataOf (def, p));
		// [r19] (task 6.3) a shape part (its kit key the primitive, no type) is not a stale kit part: the elements it makes
		// (an inside tank, a solid motor) are compared too, an author's edit of one kept
		if (!k.is_null () && !k.contains ("shape") && !Current (def, cat, p)) stale.insert (p.id);
	}
	auto track = [&](json &mine, const json &theirs, const std::string &list) {
		if (!IsKitMade (mine, D.frozen)) return;
		for (const std::string &f : StrList (mine["from"])) if (stale.count (f)) return;
		for (auto it = theirs.begin (); it != theirs.end (); ++it) {
			if (it.key () == "id" || it.key () == "from" || it.key () == "edited") continue;
			// [impl18] a feed the kit makes now that a ship saved before had not (its jets' feed through the
			// stages below): no feed and the kit's first tank is the old default, not the author's choice
			if (it.key () == "feed" && !mine.contains ("feed") && mine.value ("tank", json ()) == theirs.value ("tank", json ())
				&& !Has (StrList (mine.value ("edited", json ())), "feed")) continue;
			tag (mine, mine, it.key (), !mine.contains (it.key ()) || mine[it.key ()] != it.value ());
		}
		// [impl16] a key the kit makes in such an element but did not make in this one (an engine with
		// no tank of its kind: the author picked one in Systems) is the author's: tagged, so kept
		std::vector<std::string> extra;
		for (auto it = mine.begin (); it != mine.end (); ++it)
			if (!theirs.contains (it.key ()) && KitMakes (list, it.key ())) extra.push_back (it.key ());
		for (const std::string &k : extra) tag (mine, mine, k, true);
	};
	auto byId = [](const json &l, const std::string &id) -> const json * {
		if (l.is_array ()) for (const json &x : l) if (Str (x, "id") == id) return &x;
		return nullptr;
	};
	for (const char *name : LISTS)
		if (doc.contains (name))
			for (json &x : doc[name])
				if (const json *y = pure.contains (name) ? byId (pure[name], Str (x, "id")) : nullptr) track (x, *y, name);
	if (doc.contains ("gear") && doc["gear"].contains ("sets"))
		for (json &x : doc["gear"]["sets"])
			if (const json *y = pure.contains ("gear") && pure["gear"].contains ("sets") ? byId (pure["gear"]["sets"], Str (x, "id")) : nullptr) track (x, *y, "sets");
	if (doc.contains ("cockpit") && doc["cockpit"].contains ("camera") && pure.contains ("cockpit") && pure["cockpit"].contains ("camera"))
		track (doc["cockpit"]["camera"], pure["cockpit"]["camera"], "camera");
	{ // [accfixB] (B2) a kit engine's groups (main, hover, retro) the author changed against the last commit (Systems' Groups
		// chips), unlike the kit's: tagged "group" on the thruster, so Rewire keeps them (Save, the next edit). Tagged, it stays the
		// author's while it differs from the kit's; back at the kit's, untagged. With no last commit (before null) a tag is only
		// kept or dropped, never made: a ship saved with groups an older rule gave is not read as the author's choice
		auto inList = [](const json &l, const std::string &id) { if (l.is_array ()) for (const json &x : l) if (x.is_string () && x.get<std::string> () == id) return true; return false; };
		auto inVec = [](const std::vector<std::string> &l, const std::string &id) { return std::find (l.begin (), l.end (), id) != l.end (); };
		const json pg = pure.value ("groups", json::object ());
		if (doc.contains ("thrusters"))
			for (json &x : doc["thrusters"]) {
				if (!IsKitMade (x, D.frozen)) continue;
				bool skip = false;
				for (const std::string &f : StrList (x["from"])) if (stale.count (f)) skip = true;
				if (skip) continue;
				const std::string id = Str (x, "id");
				const int now = (inVec (def.groups.main, id) ? 1 : 0) | (inVec (def.groups.retro, id) ? 2 : 0) | (inVec (def.groups.hover, id) ? 4 : 0);
				const int kit = (inList (pg.value ("main", json ()), id) ? 1 : 0) | (inList (pg.value ("retro", json ()), id) ? 2 : 0) | (inList (pg.value ("hover", json ()), id) ? 4 : 0);
				const bool had = Has (StrList (x.value ("edited", json ())), "group");
				bool on = false;
				if (now != kit) {
					if (had) on = true;
					else if (before && before->FindThruster (id)) {
						const int was = (inVec (before->groups.main, id) ? 1 : 0) | (inVec (before->groups.retro, id) ? 2 : 0) | (inVec (before->groups.hover, id) ? 4 : 0);
						on = was != now;
					}
				}
				tag (x, x, "group", on);
			}
	}
	if (changed) TagsFromDoc (doc, def);
	return changed;
}

bool BackToKit (VesselDef &def, const Catalogue &cat, const std::string &path, const std::string &field)
{
	json doc = DocOf (def);
	json *x = ElementJson (doc, path);
	if (!x) return false;
	VesselDef before = def;
	if (path.rfind ("parts/", 0) == 0) {
		if (!x->contains ("kit")) return false;
		json k = (*x)["kit"]; // (a copy: x may grow below)
		if (k.is_object () && k.contains ("shape")) {
			// [r19] (task 5.3) a shape's pinned calculated number (its cabin's fittings, its mass): untagged, then worked
			// out again by the rewire's calculation
			std::vector<std::string> ed = StrList (k.value ("edited", json ()));
			const size_t n = ed.size ();
			if (field.empty ()) ed.clear ();
			else ed.erase (std::remove (ed.begin (), ed.end (), field), ed.end ());
			if (ed.size () == n) return false;
			if (ed.empty ()) k.erase ("edited");
			else k["edited"] = ed;
			(*x)["kit"] = k;
			if (!FromDoc (doc, def)) { ReplaceDef (def, std::move (before)); return false; }
			RewireImpl (def, cat, &before);
			return true;
		}
		const Type *t = cat.Find (Str (k, "type"));
		if (!t) return false;
		json e = KitEntry (cat, *t, k, Str (k, "size"), Str (k, "look"));
		if (e.is_null ()) return false;
		json kv = KitValues (e);
		std::vector<std::string> ed = StrList (k.value ("edited", json ()));
		for (const char *f : EDITABLE) {
			if (!field.empty () && field != f) continue;
			ed.erase (std::remove (ed.begin (), ed.end (), std::string (f)), ed.end ());
			if (kv.contains (f)) (*x)[f] = kv[f];
			else x->erase (f);
		}
		if (ed.empty ()) k.erase ("edited");
		else k["edited"] = ed;
		(*x)["kit"] = k;
	} else {
		std::vector<std::string> ed = StrList (x->value ("edited", json ()));
		if (field.empty ()) ed.clear ();
		else ed.erase (std::remove (ed.begin (), ed.end (), field), ed.end ());
		if (ed.empty ()) x->erase ("edited");
		else (*x)["edited"] = ed;
		// (made again by Rewire: a key the kit makes is the kit's again once untagged, so it stays until then - a
		// tank without its capacity, say, would not read back; [r19] - and any other key goes)
		std::string list = path.substr (0, path.find ('/'));
		if (list == "gear") list = "sets";
		if (path == "cockpit/camera") list = "camera";
		if (!field.empty () && !KitMakes (list, field)) x->erase (field);
	}
	if (!FromDoc (doc, def)) { ReplaceDef (def, std::move (before)); return false; }
	RewireImpl (def, cat, &before);
	return true;
}

// =======================================================================
// Saving, and a newer kit

int CopyKitValues (VesselDef &def, const Catalogue &cat, std::vector<std::string> *notes)
{
	int filled = 0;
	json doc = DocOf (def);
	std::vector<std::string> terse;
	for (json &pj : doc["parts"]) {
		if (!pj.contains ("kit") || pj.contains ("mirrorOf")) continue;
		if (pj["kit"].is_object () && pj["kit"].contains ("shape")) { // [shapes] (a shape's values are its generator's)
			// [m2a] a shape written by hand (its kit key and parameters, no mesh): its generator's values
			if (pj.contains ("mesh")) continue;
			std::string se, pid = Str (pj, "id");
			json e = ShapeEntryOf (pj["kit"], &se);
			if (e.is_null ()) { if (notes) notes->push_back ("parts/" + pid + ": " + se); continue; }
			json v = KitValues (e);
			for (auto it = v.begin (); it != v.end (); ++it) if (!pj.contains (it.key ())) pj[it.key ()] = it.value ();
			filled++;
			if (!pj.contains ("pos")) terse.push_back (pid);
			continue;
		}
		json k = pj["kit"]; // (a copy: pj grows below)
		const Type *t = cat.Find (Str (k, "type"));
		std::string pid = Str (pj, "id");
		if (!t) { if (notes) notes->push_back ("parts/" + pid + ": the part type " + Str (k, "type") + " is not installed: its values are the ship's own"); continue; }
		std::string size = Str (k, "size");
		if (size.empty ()) size = t->sizes.front ().id;
		json e = KitEntry (cat, *t, k, size, Str (k, "look"));
		if (e.is_null ()) { if (notes) notes->push_back ("parts/" + pid + ": " + t->title + " has no size \"" + size + "\""); continue; }
		json v = KitValues (e);
		bool any = false;
		for (auto it = v.begin (); it != v.end (); ++it) if (!pj.contains (it.key ())) { pj[it.key ()] = it.value (); any = true; }
		if (!k.contains ("size")) { k["size"] = size; any = true; }
		if (!k.contains ("version")) { k["version"] = t->version; any = true; }
		if (!k.contains ("look") && e.contains ("look")) { k["look"] = e["look"]; any = true; }
		pj["kit"] = k;
		if (any) { filled++; if (!pj.contains ("pos")) terse.push_back (pid); }
	}
	if (filled) {
		VesselDef before = def;
		FromDoc (doc, def);
		// a part that gave no place sits on its parent's node (or surface)
		for (const std::string &id : terse) {
			std::string size, look;
			const Part *sp = def.FindPart (id); // [m2a] (a shape: its generator's entry)
			json sk = sp ? Kit (vdef::DataOf (def, *sp)) : json ();
			if (!sk.is_null () && sk.contains ("shape")) { Reseat (def, id, ShapeEntryOf (sk), true); continue; }
			const Type *t = cat.Find (KitType (def, id, &size, &look));
			if (t) Reseat (def, id, KitEntry (cat, *t, sk, size, look), true);
		}
		(void)before;
	}
	TrackEdits (def, cat);
	RewireImpl (def, cat, nullptr);
	return filled;
}

std::vector<Newer> NewerKit (const VesselDef &def, const Catalogue &cat)
{
	std::vector<Newer> out;
	json doc = DocOf (def);
	for (const json &pj : doc["parts"]) {
		if (!pj.contains ("kit") || pj.contains ("mirrorOf")) continue;
		const json &k = pj["kit"];
		const Type *t = cat.Find (Str (k, "type"));
		if (!t || (int)Num (k, "version") >= t->version) continue;
		Newer n{ Str (pj, "id"), t->Key (), (int)Num (k, "version"), t->version, {} };
		json e = KitEntry (cat, *t, k, Str (k, "size"), Str (k, "look"));
		if (e.is_null ()) n.fields.push_back ("size");
		else {
			json kv = CanonPart (KitValues (e));
			std::vector<std::string> ed = StrList (k.value ("edited", json ()));
			for (const char *f : KIT_FIELDS) {
				if (Has (ed, f)) continue;
				json a = pj.contains (f) ? pj[f] : json (), b = kv.contains (f) ? kv[f] : json ();
				if (a != b) n.fields.push_back (f);
			}
		}
		out.push_back (n);
	}
	return out;
}

int TakeNewer (VesselDef &def, const Catalogue &cat)
{
	std::vector<Newer> nw = NewerKit (def, cat);
	if (nw.empty ()) return 0;
	VesselDef before = def;
	json doc = DocOf (def);
	int n = 0;
	std::vector<std::string> done;
	for (const Newer &x : nw) {
		json *pj = PartJson (doc, x.part);
		const Type *t = cat.Find (x.type);
		json e = KitEntry (cat, *t, (*pj)["kit"], Str ((*pj)["kit"], "size"), Str ((*pj)["kit"], "look"));
		if (e.is_null ()) continue; // (a size the newer kit no longer has: left as it is)
		TakeValues (*pj, *t, e);
		done.push_back (x.part);
		n++;
	}
	if (!FromDoc (doc, def)) { ReplaceDef (def, std::move (before)); return 0; }
	for (const std::string &id : done) {
		std::string size, look;
		const Type *t = cat.Find (KitType (def, id, &size, &look));
		const Part *rp = def.FindPart (id);
		if (t) Reseat (def, id, KitEntry (cat, *t, rp ? Kit (vdef::DataOf (def, *rp)) : json (), size, look));
	}
	// (a parent before its children: the parts are in tree order as the editor makes them)
	for (const Part &p : before.parts) if (p.parent.empty ()) PlaceChildrenImpl (def, p.id, before);
	RewireImpl (def, cat, &before);
	return n;
}

// =======================================================================
// [build] Placing in the Build workbench

bool IsHollow (const Type &t) { return t.data.value ("hollow", false); }

bool NodeAccepts (const FreeNode &f, bool hollow) { return f.occupant.empty () || f.occupantHollow != hollow; } // [flights]

std::vector<FreeNode> FreeNodes (const VesselDef &def, const Catalogue &cat, bool shared)
{
	std::vector<FreeNode> out;
	for (const Part &p : def.parts) {
		const Part &d = vdef::DataOf (def, p);
		Placement pl = vdef::PlacementOf (def, p);
		json k = Kit (d), e;
		if (!k.is_null () && k.contains ("shape")) e = ShapeEntryOf (k); // [shape-edit] (its nodes' kinds)
		else if (!k.is_null ())
			if (const Type *t = cat.Find (Str (k, "type"))) e = KitEntry (cat, *t, k, Str (k, "size"), Str (k, "look"));
		vdef::Node mounted; // [accfixD] (a part on a surface is mounted there by its mount node: not a free one - a main gear
		// clicked by the nose gear went on the nose gear's mount, upside down)
		const bool onSurface = !p.parent.empty () && d.attachExtra.contains ("surface") && !e.is_null () && SurfaceNode (e, LoftOnSurface (k), mounted);
		for (const vdef::Node &n : d.nodes) {
			if (p.attachAt == n.id && !p.parent.empty ()) continue; // (it hangs from its parent there)
			if (onSurface && n.id == mounted.id) continue;
			int taken = 0;
			const Part *occ = nullptr;
			for (const Part &c : def.parts) if (c.parent == p.id && c.attachNode == n.id) { taken++; occ = &c; }
			if (!taken && std::fabs (n.pos[0]) > 1e-3) // [accfixB] (a mirror twin sits on the node across the centre plane from its source's: the orbiter's
				// engine_l under the twin of an engine on engine_r)
				for (const Part &c : def.parts) {
					if (c.mirrorOf.empty () || c.parent != p.id) continue;
					const Part *src = def.FindPart (c.mirrorOf);
					const vdef::Node *m = src && src->parent == p.id && !src->attachNode.empty () ? PartNode (d, src->attachNode) : nullptr;
					if (m && std::fabs (m->pos[0] + n.pos[0]) < 1e-3 && std::fabs (m->pos[1] - n.pos[1]) < 1e-3 && std::fabs (m->pos[2] - n.pos[2]) < 1e-3) { taken++; occ = &c; }
				}
			if (taken > 1 || (taken == 1 && !shared)) continue;   // [flights] (shared: one part on it)
			FreeNode f;
			if (occ) f.occupant = occ->id, f.occupantHollow = Kit (vdef::DataOf (def, *occ)).value ("hollow", false);
			f.part = p.id, f.node = n.id;
			const json *en = e.is_null () ? nullptr : EntryNode (e, n.id);
			f.kind = en ? Str (*en, "kind") : std::string ();
			if (f.kind.empty ()) f.kind = "stack";
			f.pos = pl.Apply (n.pos);
			f.dir = Unit (pl.ApplyDir (n.dir));
			f.size = n.size.value_or (0);
			out.push_back (f);
		}
	}
	return out;
}

bool NodesFit (const std::string &a, const std::string &b)
{
	if (a == "mount" || b == "mount") return a == b;
	return true; // (stack and side nodes meet each other)
}

bool Suggest (const VesselDef &def, const Catalogue &cat, const NewPart &np, Attach &at)
{
	return Suggest (def, cat, np, at, std::string ());
}

bool Suggest (const VesselDef &def, const Catalogue &cat, const NewPart &np, Attach &at, const std::string &prefer0)
{
	// [impl18] (the preferred part only when it is on the ship's axis: not a booster at the side)
	std::string prefer = prefer0;
	if (const Part *pp = prefer.empty () ? nullptr : def.FindPart (prefer)) {
		Placement pl = vdef::PlacementOf (def, *pp);
		Vec3 c = pl.Apply (vdef::DataOf (def, *pp).cg.value_or (Vec3{ 0, 0, 0 }));
		if (std::hypot (c[0], c[1]) > 0.1) prefer.clear ();
	} else prefer.clear ();
	const Type *t = cat.Find (np.type);
	if (!t) return false;
	if (def.parts.empty ()) { at = Attach (); return true; }
	if (t->surface == "attach") return false;
	json e = cat.Entry (*t, np.size.empty () ? t->sizes.front ().id : np.size, np.look);
	if (IsShapeType (*t) && !np.params.is_null ()) e = ShapeEntry (ShapeKind (*t), np.params); // [r19]
	if (!e.contains ("nodes")) return false;
	// [flights] the free node and its own node that fit: the same ring size (within 1 cm; else it is held
	// in hand), and the part the way it is made to stand (its node's direction opposite the free one's
	// with the part unturned: a docking port goes on a node that points up or forward, an engine under);
	// then the free node that points most nearly down (a stack grows under what it has)
	double best = -1e30;
	bool any = false;
	for (const FreeNode &f : FreeNodes (def, cat, true)) {
		if (!NodeAccepts (f, IsHollow (*t))) continue; // [flights]
		for (const json &n : e["nodes"]) {
			std::string kind = Str (n, "kind");
			if (!NodesFit (kind.empty () ? "stack" : kind, f.kind)) continue;
			if (std::fabs (Num (n, "size") - f.size) > 0.01 && !(kind == "side" && f.kind == "side")) continue; // [m2a] (side nodes are no rings: any size meets)
			Vec3 nd = Unit (V3 (n.value ("dir", json ()), Vec3{ 0, 0, 1 }));
			double upright = -Dot (nd, f.dir);          // (1: no turn)
			double score = 10 * upright - f.dir[2] + (!prefer.empty () && f.part == prefer && f.dir[2] < -0.5 ? 5.0 : 0.0); // [impl18] (under it)
			if (score > best) {
				best = score, any = true;
				at = Attach ();
				at.mode = Attach::NODE;
				at.parent = f.part, at.parentNode = f.node, at.node = Str (n, "id");
			}
		}
	}
	return any;
}

std::vector<std::string> AddParts (VesselDef &def, const Catalogue &cat, const NewPart &np0, const Attach &at, int n, bool mirror, std::string *err)
{
	std::vector<std::string> ids;
	NewPart np = np0;
	n = std::max (1, std::min (8, n));
	if (at.mode != Attach::SURFACE) n = 1; // (radial copies go on a surface; a node takes one part)
	if ((n > 1 || mirror) && np.sym.empty ()) { // (a new symmetry tag)
		const Type *t = cat.Find (np.type);
		std::string base = (t ? t->id : std::string ("part")) + "s";
		std::string tag = base;
		for (int k = 2; ; k++) {
			bool used = false;
			for (const Part &p : def.parts) if (Str (Kit (p), "sym") == tag) used = true;
			if (!used) break;
			tag = base + std::to_string (k);
		}
		np.sym = tag;
	}
	VesselDef before = def;
	// [impl16] a node of one of a symmetric set of parts (x4 side decouplers): the same node of each
	// of them, where it is free - x4 boosters in one click
	std::vector<std::string> hosts;
	if (at.mode == Attach::NODE && !mirror) {
		const Part *pp = def.FindPart (at.parent);
		std::string tag = pp ? Str (Kit (*pp), "sym") : std::string ();
		if (!tag.empty () && pp->mirrorOf.empty ()) {
			std::vector<FreeNode> free = FreeNodes (def, cat);
			for (const Part &q : def.parts) {
				if (q.id == at.parent || !q.mirrorOf.empty () || Str (Kit (q), "sym") != tag) continue;
				for (const FreeNode &f : free) if (f.part == q.id && f.node == at.parentNode) { hosts.push_back (q.id); break; }
			}
			if (!hosts.empty () && np.sym.empty ()) { // (one symmetry tag for the parts made)
				const Type *t = cat.Find (np.type);
				std::string base = (t ? t->id : std::string ("part")) + "s", tag2 = base;
				for (int k = 2; ; k++) {
					bool used = false;
					for (const Part &p : def.parts) if (Str (Kit (p), "sym") == tag2) used = true;
					if (!used) break;
					tag2 = base + std::to_string (k);
				}
				np.sym = tag2;
			}
		}
	}
	for (int k = 0; k < n; k++) {
		Attach a = at;
		if (k > 0) {
			Mat3 Rz = vdef::RotationDeg (Vec3{ 0, 0, 360.0 * k / n });
			a.pos = MV (Rz, at.pos), a.normal = MV (Rz, at.normal);
			np.id.clear ();
		}
		std::string id = AddPart (def, cat, np, a, err);
		if (id.empty ()) { ReplaceDef (def, std::move (before)); return {}; }
		ids.push_back (id);
	}
	for (const std::string &h : hosts) {
		Attach a = at;
		a.parent = h;
		np.id.clear ();
		std::string id = AddPart (def, cat, np, a, err);
		if (id.empty ()) { ReplaceDef (def, std::move (before)); return {}; }
		ids.push_back (id);
	}
	if (mirror) {
		json doc = DocOf (def);
		std::string src = ids[0], twin = src + "_m";
		for (int k = 2; def.FindPart (twin); k++) twin = src + "_m" + std::to_string (k);
		json mp = json{ { "id", twin }, { "mirrorOf", src } };
		if (const Part *sp = def.FindPart (src)) if (!sp->parent.empty ()) {
			// [r19] (task 5.3) on a host with a mirror twin (a tip fin on a wing of a pair): the twin hangs on the host's
			// twin, where its image is (its root buried there); a host on the centre plane holds both
			std::string host = sp->parent;
			const Part *hp = def.FindPart (host);
			if (hp && !hp->mirrorOf.empty ()) host = hp->mirrorOf;
			else for (const Part &q : def.parts) if (q.mirrorOf == sp->parent) { host = q.id; break; }
			mp["parent"] = host;
		}
		doc["parts"].push_back (mp);
		VesselDef b2 = def;
		if (!FromDoc (doc, def)) { ReplaceDef (def, std::move (before)); if (err) *err = "the mirror twin could not be made"; return {}; }
		RewireImpl (def, cat, &b2);
		ids.push_back (twin);
	}
	return ids;
}

// [r19] xN on a part's nodes (design 19, 6.4): AddParts puts one copy on that node of each part of the
// host's symmetric set (a node takes one part) - so N copies need N free nodes it fits across the set
std::string RadialShortfall (const VesselDef &def, const Catalogue &cat, const NewPart &np, int copies, const std::string &host)
{
	if (copies <= 1) return std::string ();
	const Part *hp = def.FindPart (host);
	const Type *t = cat.Find (np.type);
	if (!hp || !t) return std::string ();
	json e = cat.Entry (*t, np.size.empty () ? t->sizes.front ().id : np.size, np.look);
	if (IsShapeType (*t) && !np.params.is_null ()) e = ShapeEntry (ShapeKind (*t), np.params); // [r19]
	std::vector<std::string> kinds;
	if (e.contains ("nodes")) for (const json &n : e["nodes"]) { std::string k = n.is_object () ? Str (n, "kind") : std::string (); kinds.push_back (k.empty () ? "stack" : k); }
	auto fits = [&](const std::string &k) { for (const std::string &x : kinds) if (NodesFit (x, k)) return true; return false; };
	// the host and the parts of its symmetric set (their mirror twins aside)
	std::string tag = Str (Kit (*hp), "sym");
	std::vector<const Part *> group;
	for (const Part &q : def.parts)
		if (q.mirrorOf.empty () && (q.id == host || (!tag.empty () && Str (Kit (q), "sym") == tag))) group.push_back (&q);
	std::vector<FreeNode> free = FreeNodes (def, cat);
	int have = 0;
	std::string kindName;
	std::vector<std::string> taken;
	for (const Part *q : group) {
		const Part &src = vdef::DataOf (def, *q);
		json k = Kit (src), qe;
		if (!k.is_null () && k.contains ("shape")) qe = ShapeEntryOf (k);
		else if (!k.is_null ()) if (const Type *qt = cat.Find (Str (k, "type"))) qe = KitEntry (cat, *qt, k, Str (k, "size"), Str (k, "look"));
		for (const vdef::Node &n : src.nodes) {
			if (q->attachAt == n.id && !q->parent.empty ()) continue; // (it hangs there)
			const json *en = qe.is_null () ? nullptr : EntryNode (qe, n.id);
			std::string kind = en ? Str (*en, "kind") : std::string ();
			if (kind.empty ()) kind = "stack";
			if (!fits (kind) || kind == "stack") continue; // (radial places: side and mount nodes)
			if (kindName.empty ()) kindName = kind;
			bool isFree = false;
			for (const FreeNode &f : free) if (f.part == q->id && f.node == n.id) isFree = true;
			if (isFree) have++;
			else taken.push_back (q->id + ": " + n.id);
		}
	}
	if (have >= copies) return std::string ();
	std::string where = host + (group.size () > 1 ? " and its " + std::to_string (group.size () - 1) + (group.size () > 2 ? " twins" : " twin") : std::string ());
	std::string s = "x" + std::to_string (copies) + " needs " + std::to_string (copies) + " free " + (kindName.empty () ? std::string ("side") : kindName) + " nodes on " + where
		+ "; it has " + std::to_string (have);
	if (!taken.empty ()) {
		s += " (";
		for (size_t i = 0; i < taken.size (); i++) s += (i ? ", " : "") + taken[i];
		s += " taken)";
	}
	return s;
}

std::vector<std::string> SymGroup (const VesselDef &def, const std::string &part)
{
	const Part *p = def.FindPart (part);
	if (!p) return {};
	const Part &d = vdef::DataOf (def, *p);
	std::string tag = Str (Kit (d), "sym");
	std::vector<std::string> out;
	if (tag.empty ()) {
		out.push_back (d.id);
		for (const Part &q : def.parts) if (q.mirrorOf == d.id) out.push_back (q.id);
		// [r19] copies by where they hang (a ship written by hand: four boosters on a symmetric set of side
		// decouplers): an untagged part on a node of a part of a symmetric set, with an untagged part of its
		// type, size and look on that node of each of the others (MakeIndependent tags such copies when one
		// leaves; InferredSym says a set is one of these)
		std::string type = Str (Kit (d), "type");
		const Part *host = d.parent.empty () || d.attachNode.empty () ? nullptr : def.FindPart (d.parent);
		if (host && !type.empty () && !Str (Kit (vdef::DataOf (def, *host)), "sym").empty ())
			for (const std::string &h : SymGroup (def, d.parent)) {
				if (h == d.parent) continue;
				for (const Part &q : def.parts)
					if (q.parent == h && q.attachNode == d.attachNode && q.mirrorOf.empty () && Str (Kit (q), "sym").empty () && Str (Kit (q), "type") == type
						&& Str (Kit (q), "size") == Str (Kit (d), "size") && Str (Kit (q), "look") == Str (Kit (d), "look")) { // [fix1] (identical: the same size and look)
						out.push_back (q.id);
						for (const Part &r : def.parts) if (r.mirrorOf == q.id) out.push_back (r.id);
					}
			}
		return out;
	}
	for (const Part &q : def.parts)
		if (Str (Kit (q), "sym") == tag) {
			out.push_back (q.id);
			for (const Part &r : def.parts) if (r.mirrorOf == q.id) out.push_back (r.id);
		}
	return out;
}

// [r19] symmetry (design 19, 6.4): make independent, edit all copies, the Mirror default

std::string FirstPetal (const VesselDef &def, const std::string &part)
{
	const Part *p = def.FindPart (part);
	const Part *f = p ? FirstPetalOf (def, *p) : nullptr;
	return f ? f->id : std::string ();
}

bool MakeIndependent (VesselDef &def, const std::string &part)
{
	const Part *p = def.FindPart (part);
	if (!p) return false;
	std::vector<std::string> group = SymGroup (def, part);
	std::string tag = Str (Kit (vdef::DataOf (def, *p)), "sym");
	std::string src = p->mirrorOf.empty () ? p->id : p->mirrorOf;
	// the twins to make plain copies: the part itself (a twin), or a source's twins
	std::vector<std::string> twins;
	if (!p->mirrorOf.empty ()) twins.push_back (p->id);
	else for (const Part &q : def.parts) if (q.mirrorOf == p->id) twins.push_back (q.id);
	// the others, still copies of each other: their sources (the part's own source aside when it is a twin)
	std::vector<std::string> others;
	for (const std::string &id : group) {
		const Part *q = def.FindPart (id);
		if (!q || !q->mirrorOf.empty () || id == p->id || (p->mirrorOf.empty () ? false : id == src)) continue;
		others.push_back (id);
	}
	VesselDef before = def;
	json doc = DocOf (def);
	auto partJson = [&](const std::string &id) -> json * { for (json &j : doc["parts"]) if (Str (j, "id") == id) return &j; return nullptr; };
	const Mat3 S{ -1, 0, 0, 0, 1, 0, 0, 0, 1 };
	for (const std::string &tid : twins) {
		const Part *t = before.FindPart (tid);
		const Part *sp = t ? before.FindPart (t->mirrorOf) : nullptr;
		json *tj = partJson (tid), *sj = sp ? partJson (sp->id) : nullptr;
		if (!t || !sp || !tj || !sj) continue;
		json c = *sj; // (the source's data, at the twin's place: its position mirrored, its turn S R S)
		c["id"] = tid;
		c.erase ("mirrorOf");
		if (c.contains ("kit") && c["kit"].is_object () && c["kit"].contains ("petalOf")) c["kit"]["petalOf"] = tid; // [4.4 fix1] (its own petals' group)
		Vec3 pos = vdef::PlacementOf (before, *t).pos, rot{};
		double sc = 1;
		Mat3 R = MM (S, MM (vdef::RotationDeg (sp->rot), S));
		// [fix1] a shape: its own mirror-image shape - a panel of the other hand (built mirrored in its frame's y:
		// the twin's turn is then S R My), so that a swept or handed wing keeps its hand
		json sk = Kit (*sp);
		if (sk.is_object () && Str (sk, "shape") == "panel") {
			json pp = sk.value ("params", json::object ());
			if (pp.value ("hand", std::string ()) == "left") pp.erase ("hand"); else pp["hand"] = "left";
			std::string se;
			json e2 = ShapeEntry ("panel", pp, &se);
			if (e2.is_null ()) return false; // [r19] (task 5.2: its mirror image cannot be made - no wrong-handed copy; def untouched)
			json v = KitValues (e2);
			for (const char *f : KIT_FIELDS) { if (v.contains (f)) c[f] = v[f]; else c.erase (f); }
			json k2 = ShapeKey (e2, std::string ());
			for (auto it = sk.begin (); it != sk.end (); ++it) if (!k2.contains (it.key ()) && it.key () != "sym") k2[it.key ()] = it.value (); // (its starter, nodes, inside kept)
			k2["params"] = pp;
			c["kit"] = k2;
			const Mat3 My{ 1, 0, 0, 0, -1, 0, 0, 0, 1 };
			R = MM (S, MM (vdef::RotationDeg (sp->rot), My));
		} else if (sk.is_object () && Str (sk, "shape") == "loft") {
			// [r19] (task 5.1) a loft: with its outline mirrored (the default) it is its own mirror image in its frame's
			// x, and the turn S R S makes the twin; a whole outline ("mirror": false: an OMS pod's) is made anew
			// mirrored (each section's points' x turned over, their order turned so that it still runs clockwise from
			// top centre), and the nodes placed on its surface are mirrored too
			json k2 = sk;
			k2.erase ("sym");
			json &pp = k2["params"];
			bool remake = false;
			if (pp.is_object () && !pp.value ("mirror", true) && pp.contains ("sections") && pp["sections"].is_array ())
				for (json &sec : pp["sections"]) {
					if (!sec.is_object () || !sec.contains ("points") || !sec["points"].is_array () || sec["points"].empty ()) continue;
					const json pts = sec["points"];
					json out = json::array ();
					for (size_t k = 0; k < pts.size (); k++) {
						json q = pts[k == 0 ? 0 : pts.size () - k];
						if (q.is_object () && q.contains ("x") && q["x"].is_number ()) q["x"] = -q["x"].get<double> ();
						out.push_back (q);
					}
					sec["points"] = out;
					remake = true;
				}
			if (k2.contains ("nodes") && k2["nodes"].is_array ())
				for (json &n : k2["nodes"])
					for (const char *f : { "pos", "normal" })
						if (n.is_object () && n.contains (f) && n[f].is_array () && n[f].size () == 3 && n[f][0].is_number ()) { n[f][0] = -n[f][0].get<double> (); remake = true; }
			if (remake) {
				std::string se;
				json e2 = ShapeEntryOf (k2, &se);
				if (e2.is_null ()) return false; // [r19] (task 5.2: as a panel's)
				json v = KitValues (e2);
				for (const char *f : KIT_FIELDS) { if (v.contains (f)) c[f] = v[f]; else c.erase (f); }
				c["kit"] = k2;
			}
		}
		if (!vdef::FromLinear (R, rot, sc)) rot = Vec3{ 0, 0, 0 };
		c["pos"] = J3 (pos, 1e5);
		c["rot"] = J3 (rot, 1e4);
		// [r19] (task 5.3 fix 1) the twin's own host: where it hangs (a tip fin on the left wing, not the source's right
		// wing); a twin made before AddParts hung twins on the host's twin, on the source's host: that host's twin then
		std::string twinHost = t->parent.empty () ? sp->parent : t->parent;
		if (twinHost == sp->parent && !twinHost.empty ()) {
			const Part *hp = before.FindPart (twinHost);
			if (hp && !hp->mirrorOf.empty ()) twinHost = hp->mirrorOf;
			else for (const Part &q : before.parts) if (q.mirrorOf == twinHost) { twinHost = q.id; break; }
		}
		if (c.contains ("parent") && c["parent"].is_string ()) c["parent"] = twinHost;
		if (c.contains ("attach") && c["attach"].is_object ()) {
			json &a = c["attach"];
			const Part *host = before.FindPart (Str (a, "to"));
			const Part *own = before.FindPart (twinHost);
			if (a.contains ("surface") && host && own) { // (its place on the host mirrored too, in its own host's frame)
				Placement Ph = vdef::PlacementOf (before, *host), Po = vdef::PlacementOf (before, *own);
				Vec3 sp0 = V3 (a["surface"].value ("pos", json ())), sn = V3 (a["surface"].value ("normal", json ()), Vec3{ 0, 0, 1 });
				Vec3 w = Ph.Apply (sp0), n = Ph.ApplyDir (sn);
				w[0] = -w[0], n[0] = -n[0];
				a["to"] = twinHost;
				a["surface"]["pos"] = J3 (Po.Unapply (w), 1e5);
				a["surface"]["normal"] = J3 (Unit (Po.UnapplyDir (n)), 1e6);
			} else c["attach"] = json{ { "to", twinHost } }; // (not on the source's node: hung from its parent where it is)
		}
		if (c.contains ("kit") && c["kit"].is_object ()) c["kit"].erase ("sym");
		*tj = c;
	}
	if (json *pj = partJson (p->id)) if (pj->contains ("kit") && (*pj)["kit"].is_object ()) (*pj)["kit"].erase ("sym");
	// the others: still a set - tagged together when only where they hang made them one; a tag left on one
	// part alone dropped
	if (others.size () >= 2 && tag.empty ()) {
		const Part *o = before.FindPart (others[0]);
		std::string base = (o ? Str (Kit (*o), "type") : std::string ("part"));
		base = base.substr (base.find ('/') == std::string::npos ? 0 : base.find ('/') + 1) + "s";
		std::string nt = base;
		for (int k = 2; ; k++) {
			bool used = false;
			for (const Part &q : before.parts) if (Str (Kit (q), "sym") == nt) used = true;
			if (!used) break;
			nt = base + std::to_string (k);
		}
		for (const std::string &id : others) if (json *oj = partJson (id)) if (oj->contains ("kit") && (*oj)["kit"].is_object ()) (*oj)["kit"]["sym"] = nt;
	} else if (others.size () == 1 && !tag.empty ())
		if (json *oj = partJson (others[0])) if (oj->contains ("kit") && (*oj)["kit"].is_object ()) (*oj)["kit"].erase ("sym");
	if (!FromDoc (doc, def)) { ReplaceDef (def, std::move (before)); return false; }
	return true;
}

bool ForSymmetry (VesselDef &def, const std::string &part, const std::function<bool (const std::string &, std::string &)> &f, std::string *err)
{
	VesselDef before = def;
	std::string e;
	for (const std::string &id : SymGroup (def, part)) {
		const Part *p = def.FindPart (id);
		if (!p || !p->mirrorOf.empty ()) continue; // (a mirror twin follows its source)
		if (!f (id, e)) { ReplaceDef (def, std::move (before)); if (err) *err = e; return false; }
	}
	return true;
}

bool InferredSym (const VesselDef &def, const std::string &part)
{
	const Part *p = def.FindPart (part);
	if (!p) return false;
	const Part &d = vdef::DataOf (def, *p);
	if (!Str (Kit (d), "sym").empty ()) return false;
	size_t own = 1;
	for (const Part &q : def.parts) if (q.mirrorOf == d.id) own++;
	return SymGroup (def, part).size () > own;
}

bool MirrorType (const Type &t)
{
	// the wing and tail shapes; [r19] (task 5.1) and the loft kinds whose templates go on a hull's surface (canopies,
	// nacelles: every size tagged "surface")
	const std::string k = ShapeKind (t);
	if (k == "panel") return true;
	if (k != "loft" || !t.data.contains ("sizes") || !t.data["sizes"].is_array () || t.data["sizes"].empty ()) return false;
	for (const json &z : t.data["sizes"]) if (!z.is_object () || !z.value ("surface", false)) return false;
	return true;
}
bool MirrorsByDefault (const Type &t, double x) { return MirrorType (t) && std::fabs (x) > 0.05; }

std::string PartAt (const VesselDef &def, const Vec3 &w)
{
	std::string best;
	double bd = 1e30;
	for (const Part &p : def.parts) {
		const Part &d = vdef::DataOf (def, p);
		Placement pl = vdef::PlacementOf (def, p);
		Vec3 q = pl.Unapply (w);
		for (const auto &h : d.hulls) {
			if (h.empty ()) continue;
			Vec3 lo = h[0], hi = h[0];
			for (const Vec3 &v : h) for (int i = 0; i < 3; i++) { lo[i] = std::min (lo[i], v[i]); hi[i] = std::max (hi[i], v[i]); }
			double dd = 0;
			for (int i = 0; i < 3; i++) { double o = std::max ({ lo[i] - q[i], 0.0, q[i] - hi[i] }); dd += o * o; }
			if (dd < bd) bd = dd, best = p.id;
		}
		if (d.hulls.empty ()) {
			double dd = Dot (Sub (q, d.cg.value_or (Vec3{ 0, 0, 0 })), Sub (q, d.cg.value_or (Vec3{ 0, 0, 0 })));
			if (dd < bd) bd = dd, best = p.id;
		}
	}
	return best;
}

bool Natural (const VesselDef &def, const Catalogue &cat, const NewPart &np, Attach &at) // [accfixD] (M4)
{
	if (at.mode != Attach::SURFACE) return false;
	const Part *hp = def.FindPart (at.parent);
	const Type *t = cat.Find (np.type);
	if (!hp || !t || t->sizes.empty ()) return false;
	const Placement pl = vdef::PlacementOf (def, *hp);
	const Vec3 n = Unit (at.normal);
	// wheel gear on the ground side: plumb (its strut down in the ship, its wheels along it)
	const json mk = t->data.value ("makes", json ());
	if (mk.is_object () && mk.contains ("touchdown") && mk["touchdown"].is_object () && mk["touchdown"].value ("wheel", false)) {
		if (pl.ApplyDir (n)[1] > -0.25) return false; // (on a side or on top: no ground side there)
		const Vec3 down = Unit (pl.UnapplyDir (Vec3{ 0, -1, 0 }));
		if (Len (Sub (down, n)) < 1e-9) return false;
		at.normal = down;
		return true;
	}
	// a part with a side node (a side decoupler): square to its host's axis (the host's z)
	const json e = cat.Entry (*t, np.size.empty () ? t->sizes.front ().id : np.size, np.look);
	bool side = false;
	if (e.contains ("nodes") && e["nodes"].is_array ())
		for (const json &nd : e["nodes"]) if (nd.is_object () && Str (nd, "kind") == "side") side = true;
	if (!side || !SurfaceMounted (*t, e)) return false;
	const Vec3 r{ n[0], n[1], 0 };
	if (Len (r) < 0.3) return false; // (an end face: no side to stand on)
	if (Len (Sub (Unit (r), n)) < 1e-9) return false;
	at.normal = Unit (r);
	return true;
}

// =======================================================================
// [shape-edit] a part moved on its parent's surface (Balance it for me slides wings)

bool MoveOnSurface (VesselDef &def, const Catalogue &cat, const std::string &part, const Vec3 &pos, std::string *err, bool rebury)
{
	Part *p = FindPartMut (def, part);
	if (!p || !p->attachExtra.contains ("surface")) { if (err) *err = "\"" + part + "\" is not on a surface"; return false; }
	VesselDef before = def;
	p->attachExtra["surface"]["pos"] = J3 (pos, 1e5);
	const Part *pp = def.FindPart (part);
	json k = Kit (*pp);
	json e = k.contains ("shape") ? ShapeEntryOf (k) : json ();
	if (e.is_null () && !k.is_null ())
		if (const Type *t = cat.Find (Str (k, "type"))) e = KitEntry (cat, *t, k, Str (k, "size"), Str (k, "look"));
	if (e.is_null ()) { ReplaceDef (def, std::move (before)); if (err) *err = "no entry for \"" + part + "\""; return false; }
	Reseat (def, part, e);
	PlaceChildrenImpl (def, part, before);
	RewireImpl (def, cat, &before);
	if (rebury) Rebury (def, cat, part); // [r19] (task 5.2: slid over the skin, its root buried there)
	return true;
}

// =======================================================================
// [shapes] a shape's parameters changed (M4b's editing; KitShapes.cpp has the rest)

bool SetInsetByHand (VesselDef &def, const std::string &part, bool byHand)
{
	// [r19] (task 5.2 fix2) set by the caller that knows (Shape mode's "Sunk into the hull" field; Start again from): an
	// edit's parameters are often another copy's or read before an earlier step (a radial set's edit, Balance it for
	// me's loop), so SetShape never infers it
	for (Part &q : def.parts)
		if (q.id == part) {
			if (!q.extra.contains ("kit") || !q.extra["kit"].is_object ()) return false;
			if (byHand) q.extra["kit"]["insetByHand"] = true; else q.extra["kit"].erase ("insetByHand");
			return true;
		}
	return false;
}

bool SetShape (VesselDef &def, const Catalogue &cat, const std::string &part, const json &params, std::string *err)
{
	if (!SetShapeImpl (def, cat, part, params, err, false)) return false;
	Rebury (def, cat, part); // [r19] (task 5.2) its root, and those of the panels on it (kit.insetByHand: left as typed)
	return true;
}

namespace {
bool SetShapeImpl (VesselDef &def, const Catalogue &cat, const std::string &part, const json &params0, std::string *err, bool keepStarter)
{
	auto fail = [&](const std::string &s) { if (err) *err = s; return false; };
	const Part *p = def.FindPart (part);
	if (!p) return fail ("no part \"" + part + "\"");
	if (!p->mirrorOf.empty ()) return fail ("\"" + part + "\" is a mirror image: change " + p->mirrorOf);
	json k = Kit (*p);
	if (!k.contains ("shape")) return fail ("\"" + part + "\" is not a shape");
	if (k.contains ("petal") && (int)Num (k, "petal") != 0) return fail ("change the fairing's first petal");
	std::string kind = Str (k, "shape");
	double lengthRatio = 1;
	const json params = TypedSize (kind, k.value ("params", json::object ()), params0, &lengthRatio); // [accfixD] (M6: a drawn profile's typed length)
	if (params.is_object () && params.contains ("solid") && k.contains ("inside")) // [r19] (task 6.1)
		return fail ("\"" + part + "\" holds a tank: a shape holds a solid motor or a tank, not both (remove its tank first)");
	json nk0 = k;
	nk0["params"] = params;
	json e = ShapeEntryOf (nk0, err); // [shape-edit] (with its nodes on the surface)
	if (e.is_null ()) return false;
	if (!p->attachAt.empty () && !EntryNode (e, p->attachAt)) return fail ("the shape no longer has the node \"" + p->attachAt + "\" it hangs from");
	VesselDef before = def;
	json doc = DocOf (def);
	// (a fairing's old petals out: they are made again)
	// [4.4] its own petals: their group (the first petal's id: [fix1] the part's own, so a copy that carries another's
	// key takes none of the other's); an older ship's (no group): the other petals of its symmetry tag where it stands
	// (a radial pair shares the tag; another fairing's first petal is never one)
	std::string tag = Str (k, "sym");
	const bool grouped = !Str (k, "petalOf").empty ();
	if (kind == "fairing" && (grouped || !tag.empty ()))
		for (auto it = doc["parts"].begin (); it != doc["parts"].end (); ) {
			bool mine = false;
			if (Str (*it, "id") != part && it->contains ("kit") && (*it)["kit"].contains ("petal")) {
				const json &kq = (*it)["kit"];
				if (grouped) mine = Str (kq, "petalOf") == part;
				else if ((int)Num (kq, "petal") != 0 && Str (kq, "sym") == tag && kq.value ("petalOf", std::string ()).empty ()) {
					const json pj2 = it->value ("pos", json ());
					mine = pj2.is_array () && pj2.size () == 3;
					for (int i = 0; mine && i < 3; i++) mine = pj2[i].is_number () && std::fabs (pj2[i].get<double> () - p->pos[i]) < 1e-4;
				}
			}
			if (mine) it = doc["parts"].erase (it);
			else ++it;
		}
	json *pj = PartJson (doc, part);
	std::vector<std::string> ed = StrList (k.value ("edited", json ()));
	json v = KitValues (e);
	for (const char *f : KIT_FIELDS) {
		if (Has (ed, f)) continue;
		if (v.contains (f)) (*pj)[f] = v[f];
		else pj->erase (f);
	}
	json nk = (*pj)["kit"];
	nk["params"] = e["params"];
	nk.erase ("petal");
	if (!keepStarter && nk.contains ("starter")) { // [shape-edit] (edited: no longer a starter as it was; [r19] a buried root: still it)
		nk["began"] = nk["starter"]; // [accfixD] (M6: what it began as: its "Start again from" stays its set)
		nk.erase ("starter");
	}
	if (std::fabs (lengthRatio - 1) > 1e-9 && nk.contains ("inside") && nk["inside"].is_object () && nk["inside"].contains ("tank") && nk["inside"]["tank"].is_object ()) {
		json &tk = nk["inside"]["tank"]; // [accfixD] (M6: its tank's stations with its length: the fuel follows)
		for (const char *f : { "from", "to" }) if (tk.contains (f) && tk[f].is_number ()) tk[f] = std::round (tk[f].get<double> () * lengthRatio * 1e4) / 1e4;
	}
	(*pj)["kit"] = nk;
	if (!FromDoc (doc, def)) { ReplaceDef (def, std::move (before)); return fail ("the definition could not be read back"); }
	Reseat (def, part, e, false, &before); // [accfixD] (M6: about its attach node, where it was put)
	PlaceChildrenImpl (def, part, before);
	if (!AddPetals (def, part, e)) { ReplaceDef (def, std::move (before)); return fail ("the fairing's petals could not be made"); }
	RewireImpl (def, cat, &before);
	return true;
}
} // namespace

// =======================================================================
// [impl16] Engines with nothing they can burn

namespace {
	// a kit part with its type and size's entry (false: not a kit part, or its type is not installed)
	bool KitPartOf (const VesselDef &def, const Catalogue &cat, const Part &p, KitPart &kp)
	{
		const Part &d = vdef::DataOf (def, p);
		json k = Kit (d);
		if (k.is_null () || k.contains ("shape")) return false;
		const Type *t = cat.Find (Str (k, "type"));
		if (!t) return false;
		kp = KitPart{ &p, t, json (), k, vdef::PlacementOf (def, p), Str (k, "look") };
		kp.e = KitEntry (cat, *t, k, Str (k, "size"), kp.look);
		if (kp.e.is_null ()) return false;
		if (kp.look.empty ()) kp.look = Str (kp.e, "look");
		return true;
	}
	// what a propellant store holds: its tank part's propellant ("attitude": the RCS store)
	std::string StoreKind (const VesselDef &def, const Catalogue &cat, const vdef::Tank &t)
	{
		for (const std::string &f : StrList (t.extra.value ("from", json ()))) {
			const Part *p = def.FindPart (f);
			if (p) { json sk = Kit (vdef::DataOf (def, *p)); if (sk.contains ("shape") && sk.value ("params", json::object ()).contains ("solid") && !sk.contains ("inside")) return "solid"; } // [r19] (a shape's solid region)
			if (p) { // [r19] (task 5.1) a shape's inside tank holds its propellant (the external tank template's hydrogen; was "attitude")
				json sk = Kit (vdef::DataOf (def, *p));
				if (sk.contains ("shape") && sk.contains ("inside") && sk["inside"].is_object () && sk["inside"].contains ("tank")) {
					std::string k = Str (sk["inside"]["tank"], "propellant");
					return k.empty () ? std::string ("kerosene") : k;
				}
			}
			KitPart kp;
			if (!p || !KitPartOf (def, cat, *p, kp)) continue;
			const json &mk = kp.t->data.value ("makes", json ());
			if (mk.is_object () && mk.contains ("tank")) return PropellantOf (kp);
		}
		return StrList (t.extra.value ("from", json ())).empty () ? std::string () : "attitude";
	}
	std::string EngineKind (const VesselDef &def, const Catalogue &cat, const vdef::Thruster &th, std::string *part = nullptr)
	{
		std::string from = th.extra.value ("from", json ()).is_string () ? th.extra["from"].get<std::string> () : std::string ();
		if (part) *part = from;
		const Part *p = def.FindPart (from);
		KitPart kp;
		if (!p || !KitPartOf (def, cat, *p, kp)) return std::string ();
		json fam = cat.Family (*kp.t, kp.e);
		return fam.is_null () ? std::string () : Str (fam, "propellant");
	}
}

std::string TankKind (const VesselDef &def, const Catalogue &cat, const vdef::Tank &t) { return StoreKind (def, cat, t); } // [r19]

std::vector<Unfed> UnfedEngines (const VesselDef &def, const Catalogue &cat)
{
	std::vector<Unfed> out;
	for (const vdef::Thruster &th : def.thrusters) {
		Unfed u;
		u.needs = EngineKind (def, cat, th, &u.part);
		if (u.needs.empty () || u.needs == "attitude") continue;
		u.thruster = th.id;
		for (const vdef::Tank &t : def.tanks) {
			std::string k = StoreKind (def, cat, t);
			if (!k.empty () && k != "attitude" && k != "solid" && std::find (u.has.begin (), u.has.end (), k) == u.has.end ()) u.has.push_back (k);
		}
		if (th.tank.empty ()) { out.push_back (u); continue; }
		{ std::string mem, tid; if (vdef::SplitMemberTank (th.tank, mem, tid)) continue; } // [r19] (fed from a docked member's tank: a crossfeed)
		const vdef::Tank *t = def.FindTank (th.tank);
		if (!t) { out.push_back (u); continue; }
		u.tank = th.tank;
		u.tankHolds = StoreKind (def, cat, *t);
		if (!u.tankHolds.empty () && u.tankHolds != u.needs) out.push_back (u);
	}
	return out;
}

int FeedEngines (VesselDef &def, const Catalogue &cat, const std::map<std::string, const VesselDef*> &members)
{
	int n = FeedEngines (def, cat);
	std::vector<Unfed> un = UnfedEngines (def, cat);
	if (un.empty ()) return n;
	// the members joined to the ship (a joint with an end at "ship:"), in the stack's order
	std::vector<std::string> joined;
	{
		vdef::stack::Stack st;
		std::vector<vdef::stack::Step> steps;
		vdef::stack::Read (def, st, steps, nullptr);
		for (const auto &m : st.members)
			for (const auto &j : st.joints)
				if ((j.a.member == "ship" && j.b.member == m.id) || (j.b.member == "ship" && j.a.member == m.id)) { joined.push_back (m.id); break; }
	}
	int k = 0;
	for (const Unfed &u : un) {
		std::string mem, tid;
		for (const std::string &id : joined) {
			auto it = members.find (id);
			if (it == members.end () || !it->second) continue;
			for (const vdef::Tank &t : it->second->tanks) if (StoreKind (*it->second, cat, t) == u.needs) { mem = id, tid = t.id; break; }
			if (!mem.empty ()) break;
		}
		if (mem.empty ()) continue;
		for (vdef::Thruster &th : def.thrusters) {
			if (th.id != u.thruster) continue;
			json feed = json::array ({ mem + "/" + tid });
			for (const vdef::Tank &t : def.tanks) if (StoreKind (def, cat, t) == u.needs) feed.push_back (t.id); // (its own after it)
			th.tank = mem + "/" + tid;
			th.extra["feed"] = feed;
			std::vector<std::string> ed = StrList (th.extra.value ("edited", json ()));
			for (const char *f : { "tank", "feed" }) if (!Has (ed, f)) ed.push_back (f);
			th.extra["edited"] = ed;
			k++;
		}
	}
	if (k) Rewire (def, cat);
	return n + k;
}

int FeedEngines (VesselDef &def, const Catalogue &cat)
{
	std::vector<Unfed> un = UnfedEngines (def, cat);
	if (un.empty ()) return 0;
	// (the parts reachable from each engine without crossing a decoupler: its island's tanks)
	std::map<std::string, std::vector<std::string>> nbr;
	for (const Part &p : def.parts) if (!p.parent.empty ()) nbr[p.id].push_back (p.parent), nbr[p.parent].push_back (p.id);
	auto joint = [&](const std::string &id) {
		const Part *p = def.FindPart (id);
		KitPart kp;
		if (!p || !KitPartOf (def, cat, *p, kp)) return false;
		const json &mk = kp.t->data.value ("makes", json ());
		return mk.is_object () && mk.contains ("joint");
	};
	int n = 0;
	for (const Unfed &u : un) {
		std::vector<std::string> q{ u.part };
		std::set<std::string> seen{ u.part };
		for (size_t i = 0; i < q.size (); i++)
			for (const std::string &x : nbr[q[i]])
				if (!seen.count (x) && !joint (x)) seen.insert (x), q.push_back (x);
		for (const std::string &id : q) {
			Part *p = nullptr;
			for (Part &x : def.parts) if (x.id == id) p = &x;
			if (!p || !p->mirrorOf.empty ()) continue;
			KitPart kp;
			if (!KitPartOf (def, cat, *p, kp)) continue;
			const json &mk = kp.t->data.value ("makes", json ());
			if (!mk.is_object () || !mk.contains ("tank") || PropellantOf (kp) == u.needs) continue;
			// (an attitude store feeds the jets: never taken for an engine, now a bottle can hold krypton)
			if (PropellantOf (kp) == "attitude") continue;
			const json &pr = kp.t->data.value ("propellant", json ());
			bool can = false;
			if (pr.is_object () && pr.contains ("choices") && pr["choices"].is_array ())
				for (const json &c : pr["choices"]) if (c == json (u.needs)) can = true;
			if (!can) continue;
			p->extra["kit"]["propellant"] = u.needs;
			n++;
		}
	}
	if (n) Rewire (def, cat);
	return n;
}

ThrustField ThrustFieldFor (double thrust)
{
	if (thrust < 1000) return { 1.0, "%.3f N", std::max (0.001, thrust * 0.005) };
	return { 1000.0, "%.2f kN", std::max (0.01, thrust / 1000 * 0.005) };
}

// [impl16] Another part as the ship's first (root) part
bool Reroot (VesselDef &def, const Catalogue &cat, const std::string &part, std::string *err)
{
	const Part *np = def.FindPart (part);
	if (!np) { if (err) *err = "no part " + part; return false; }
	if (np->parent.empty ()) return true;
	if (!np->mirrorOf.empty ()) { if (err) *err = "a mirror image cannot be the first part"; return false; }
	// the chain from it to the root
	std::vector<std::string> chain{ part };
	for (std::string a = np->parent; !a.empty (); ) {
		if (std::find (chain.begin (), chain.end (), a) != chain.end ()) { if (err) *err = "the parts' tree has a loop"; return false; }
		chain.push_back (a);
		const Part *q = def.FindPart (a);
		a = q ? q->parent : std::string ();
	}
	struct Link { std::string node, at; bool obj; json extra; };
	std::vector<Link> was;
	for (const std::string &id : chain) { const Part *q = def.FindPart (id); was.push_back ({ q->attachNode, q->attachAt, q->attachObj, q->attachExtra }); }
	auto P = [&](const std::string &id) -> Part & { for (Part &q : def.parts) if (q.id == id) return q; return def.parts[0]; };
	// each link turned round: the parent hangs from its child, at the same two nodes (a part on a
	// surface: its host hangs from it where it is, by no node)
	for (size_t i = 0; i + 1 < chain.size (); i++) {
		Part &up = P (chain[i + 1]);
		const Link &l = was[i];
		up.parent = chain[i];
		bool surface = l.extra.is_object () && l.extra.contains ("surface");
		up.attachNode = surface ? std::string () : l.at;
		up.attachAt = surface ? std::string () : l.node;
		up.attachObj = !surface && (!up.attachNode.empty () || !up.attachAt.empty ());
		up.attachExtra = json::object ();
	}
	Part &r = P (part);
	r.parent.clear (), r.attachNode.clear (), r.attachAt.clear (), r.attachObj = false, r.attachExtra = json::object ();
	// the parts listed from the root out (a parent before what hangs from it)
	std::vector<Part> order;
	std::set<std::string> in;
	order.push_back (r), in.insert (part);
	for (size_t k = 0; k < order.size (); k++)
		for (const Part &q : def.parts)
			if (!in.count (q.id) && q.parent == order[k].id) order.push_back (q), in.insert (q.id);
	for (const Part &q : def.parts) if (!in.count (q.id)) order.push_back (q), in.insert (q.id); // (anything not in the tree: as it was)
	def.parts = std::move (order);
	Rewire (def, cat);
	return true;
}

// [impl18] "Only this part"
std::vector<std::string> RemoveOnly (VesselDef &def, const Catalogue &cat, const std::string &part, std::string *err)
{
	auto fail = [&](const std::string &m) { if (err) *err = m; return std::vector<std::string> (); };
	const Part *p = def.FindPart (part);
	if (!p) return fail ("no part " + part);
	if (p->parent.empty ()) return fail ("it is the ship's first part");
	if (!p->mirrorOf.empty ()) return fail ("a mirror image goes with its twin");
	const Part *a = def.FindPart (p->parent);
	if (!a) return fail ("its parent is missing");
	const std::string above = a->id, aboveNode = p->attachNode;
	// the part under it: on one of its nodes, the one with most below it
	auto countBelow = [&](const std::string &id) {
		std::vector<std::string> l{ id };
		for (size_t k = 0; k < l.size (); k++) for (const Part &q : def.parts) if (q.parent == l[k]) l.push_back (q.id);
		return l.size ();
	};
	std::string below;
	size_t most = 0;
	for (const Part &c : def.parts)
		if (c.parent == part && !c.attachNode.empty () && !c.attachAt.empty () && c.mirrorOf.empty ()) {
			size_t n = countBelow (c.id);
			if (n > most) most = n, below = c.id;
		}
	if (below.empty () || aboveNode.empty ()) return fail ("nothing hangs under it by a node");
	const Part *c = def.FindPart (below);
	// the nodes meet: their kinds fit, their rings are the same size
	auto nodeOf = [&](const Part &q, const std::string &n, std::string &kind) -> const vdef::Node * {
		const Part &d = vdef::DataOf (def, q);
		kind = "stack";
		json k = Kit (d), e;
		if (!k.is_null () && k.contains ("shape")) e = ShapeEntryOf (k);
		else if (!k.is_null ()) if (const Type *t = cat.Find (Str (k, "type"))) e = KitEntry (cat, *t, k, Str (k, "size"), Str (k, "look"));
		if (const json *en = e.is_null () ? nullptr : EntryNode (e, n)) { std::string x = Str (*en, "kind"); if (!x.empty ()) kind = x; }
		return PartNode (d, n);
	};
	std::string ka, kc;
	const vdef::Node *na = nodeOf (*a, aboveNode, ka), *nc = nodeOf (*c, c->attachAt, kc);
	if (!na || !nc) return fail ("a node is missing");
	if (!NodesFit (ka, kc) || (std::fabs (na->size.value_or (0) - nc->size.value_or (0)) > 0.01 && !(ka == "side" && kc == "side")))
		return fail (below + "'s node (" + std::to_string ((int)std::lround (nc->size.value_or (0) * 100)) + " cm) does not fit " + above + "'s (" + std::to_string ((int)std::lround (na->size.value_or (0) * 100)) + " cm)");
	// another part on that node of the one above (an adapter beside it): it cannot take a second
	for (const Part &q : def.parts)
		if (q.parent == above && q.attachNode == aboveNode && q.id != part) return fail (above + "'s node " + aboveNode + " holds " + q.id + " too");
	VesselDef before = def;
	Part *cm = FindPartMut (def, below);
	cm->parent = above, cm->attachNode = aboveNode, cm->attachObj = true;
	std::vector<std::string> gone = RemovePart (def, cat, part);
	PlaceChildren (def, above, before);
	// the steps no longer name what went; a thruster's own pick of a tank that went is the kit's again
	auto it = def.extra.find ("sequence");
	if (it != def.extra.end () && it->is_array ())
		for (json &st : *it) {
			if (!st.is_object () || !st.contains ("do")) continue;
			json &dd = st["do"];
			auto prune = [&](json &e) {
				if (!e.is_object ()) return;
				for (const char *op : { "jettison", "ignite", "shutdown" }) {
					if (!e.contains (op)) continue;
					json &t = e[op];
					if (t.is_string () && Has (gone, t.get<std::string> ())) t = json::array ();
					else if (t.is_array ()) { json k = json::array (); for (const json &x : t) if (!(x.is_string () && Has (gone, x.get<std::string> ()))) k.push_back (x); t = k; }
				}
			};
			if (dd.is_array ()) for (json &e : dd) prune (e); else prune (dd);
		}
	for (vdef::Thruster &t : def.thrusters) {
		std::string mem, tid;
		if (vdef::SplitMemberTank (t.tank, mem, tid)) continue; // [r19] (a docked member's tank: a crossfeed, not a tank that went)
		if (!t.tank.empty () && !def.FindTank (t.tank)) {
			std::vector<std::string> ed = StrList (t.extra.value ("edited", json ())), keep;
			for (const std::string &f : ed) if (f != "tank" && f != "feed") keep.push_back (f);
			if (keep.empty ()) t.extra.erase ("edited"); else t.extra["edited"] = keep;
			t.tank.clear ();
		}
	}
	Rewire (def, cat);
	return gone;
}

} // namespace kit
} // namespace creator
