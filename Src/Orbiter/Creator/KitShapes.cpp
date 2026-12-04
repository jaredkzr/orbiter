// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shapes] Creator mode: generated hull shapes in the kit model (Kit.h, "generated hull shapes";
// design 5, 3; M4a). The primitives become the part types of a kit "Shapes" so the Build workbench
// offers and places them as it does any part; their meshes are baked into the ship's folder.
// SetShape (KitModel.cpp) changes a shape's parameters. Pure: no session.

#include "Kit.h"
#include "Tech.h" // [r19]
#include "BoundedCache.h" // [r19]
#include "Model.h" // [impl17] (ReplaceDef)
#include "ShapeGen.h"
#include "ConvexGeometry.h" // [r19] (task 5.2: a wing's root buried in its host's hulls)
#include <cmath>
#include <filesystem>
#include <set>

namespace creator {
namespace kit {

namespace fs = std::filesystem;

namespace {
	const char *TitleOf (const std::string &kind)
	{
		if (kind == "loft") return "Fuselage";
		if (kind == "panel") return "Wing or tail";
		if (kind == "revolution") return "Body of revolution";
		if (kind == "fairing") return "Fairing";
		if (kind == "plate") return "Plate or beam";
		return "Shape";
	}
	json V (const shapegen::Vec3 &v) { return json::array ({ v[0], v[1], v[2] }); }

	json EntryOf (const shapegen::Result &r)
	{
		json e = json::object ();
		e["shape"] = r.kind;
		e["params"] = r.params;
		e["mesh"] = r.MeshName ();
		e["mass"] = r.mass;
		e["massRule"] = r.massRule;
		e["cg"] = V (r.cg);
		e["inertia"] = V (r.inertia);
		json hulls = json::array ();
		for (const auto &h : r.hulls) {
			json l = json::array ();
			for (const shapegen::Vec3 &p : h) l.push_back (V (p));
			hulls.push_back (l);
		}
		e["hulls"] = hulls;
		json nodes = json::array ();
		for (const shapegen::Node &n : r.nodes)
			nodes.push_back (json{ { "id", n.id }, { "kind", n.kind }, { "pos", V (n.pos) }, { "dir", V (n.dir) }, { "up", V (n.up) }, { "size", n.size } });
		if (!nodes.empty ()) e["nodes"] = nodes;
		e["volume"] = r.volume;
		e["area"] = r.area;
		e["tris"] = r.mesh.Triangles ();
		if (r.copies > 1) e["petals"] = r.copies;
		for (const shapegen::Node &n : r.nodes) if (n.kind == "stack") { e["diameter"] = n.size; break; }
		if (r.kind == "revolution") { // [r19] (task 5.2) a body of revolution: its widest (the external tank's 8.4 m, not its aft dome's flat)
			double rmax = 0;
			for (const shapegen::Group &g : r.mesh.groups) for (const shapegen::Vertex &v : g.vtx) rmax = std::max (rmax, std::hypot (v.p[0], v.p[1]));
			if (rmax > 0) e["diameter"] = std::round (2 * rmax * 1e3) / 1e3;
		}
		return e;
	}
	json KitOf (const vdef::Part &p) { return p.extra.contains ("kit") && p.extra["kit"].is_object () ? p.extra["kit"] : json (); }
}

namespace {
	// [r19] (design 19, task 5.1) the bin's "Airframe" group: a part type per part kind, the templates of a
	// primitive (shapegen::Starters) its sizes. "surface": the kinds that go on a hull's surface (Task 5.2's
	// surface attach; canopies and nacelles also take Mirror by default off the centre plane: MirrorType)
	struct AirframePart { const char *type, *title, *shape; bool surface; std::vector<const char *> templates; };
	const std::vector<AirframePart> &Airframe ()
	{
		static const std::vector<AirframePart> parts = {
			{ "fuselage", "Fuselage", "loft", false, { "dg_body", "orbiter_body", "slim_tube", "cargo_body" } },
			{ "nose", "Nose", "loft", false, { "dg_nose", "blunt_nose", "pointed_nose" } },
			{ "canopy", "Canopy", "loft", true, { "dg_canopy", "orbiter_canopy" } },
			{ "nacelle", "Nacelle", "loft", true, { "dg_nacelle", "oms_pod", "slim_pod" } },
			{ "wing", "Wing", "panel", true, { "dg_delta", "double_delta", "straight", "swept" } },
			{ "tail", "Tail", "panel", true, { "fin", "dg_tipfins", "vtail" } },
			{ "canard", "Canard", "panel", true, { "canard_delta", "canard_straight" } },
			{ "flap", "Flap", "plate", true, { "body_flap" } },
			{ "et", "External tank", "revolution", false, { "ext_tank" } },
			{ "srb", "Solid booster", "revolution", false, { "srb" } },
		};
		return parts;
	}
	bool IsTemplate (const std::string &kind, const std::string &id)
	{
		for (const AirframePart &a : Airframe ()) if (kind == a.shape) for (const char *t : a.templates) if (id == t) return true;
		return false;
	}
	/// [r19] what a template brings inside besides its form (the kit model's inside tank): the external tank's
	/// propellant (hydrogen: the kit's hydrolox bulk density), from just above its aft dome to below its nose, filled
	/// to 0.9: [r19] (task 6.3) its 735 t, the Shuttle tank's 729 t (Atlantis.h TANK_MAX_PROPELLANT_MASS)
	json TemplateInside (const std::string &kind, const std::string &id)
	{
		if (kind == "revolution" && id == "ext_tank")
			return json{ { "tank", { { "from", 0.5 }, { "to", 44.0 }, { "propellant", "hydrogen" }, { "fill", 0.9 } } } };
		return json ();
	}
	/// [accfixB] (B2) what a template brings on its surface: nodes as Shape mode's "Place a node" makes them (kit.nodes).
	/// The Shuttle orbiter's aft bulkhead: three 2.0 m engine nodes where Atlantis's main engines are (x +-1.55, y -0.37;
	/// x 0, y 2.7: CalibShuttle's), facing aft - the kit's 2.0 m hydrogen engine hangs from each as from any stack node
	json TemplateNodes (const std::string &kind, const std::string &id)
	{
		if (kind == "loft" && id == "orbiter_body") {
			auto n = [](const char *nid, double x, double y) {
				return json{ { "id", nid }, { "kind", "engine" }, { "pos", json::array ({ x, y, 0.0 }) }, { "normal", json::array ({ 0.0, 0.0, -1.0 }) }, { "size", 2.0 } };
			};
			return json::array ({ n ("engine_r", 1.55, -0.37), n ("engine_l", -1.55, -0.37), n ("engine_top", 0.0, 2.7) });
		}
		return json ();
	}
	json StarterEntry (const char *kind, const std::string &id, const std::string &title)
	{
		json e = ShapeEntry (kind, shapegen::Starter (kind, id));
		if (e.is_null ()) return e;
		json tn = TemplateNodes (kind, id); // [accfixB] (its nodes on the surface: in the entry, and kept by the part's kit key)
		if (!tn.is_null ()) {
			json ek = ShapeEntryOf (json{ { "shape", kind }, { "params", e["params"] }, { "nodes", tn } });
			if (!ek.is_null ()) e = ek, e["kitNodes"] = tn;
		}
		e["id"] = id;
		e["title"] = title;
		e["picture"] = std::string (kind) + "_" + id + ".jpg"; // [shape-edit] (Parts/Shapes/pictures: Utils/PartKit/shapetiles.py)
		return e;
	}
}

void AddShapeTypes (Catalogue &cat)
{
	cat.AddKit (SHAPES_KIT, json{ { "kit", SHAPES_KIT }, { "title", "Generated shapes" }, { "version", shapegen::VERSION } });
	for (const char *kind : shapegen::KINDS) {
		json pf = json::object ();
		pf["type"] = kind;
		pf["title"] = TitleOf (kind);
		pf["category"] = "Shapes";
		pf["class"] = "hero";
		pf["surface"] = (std::string (kind) == "panel" || std::string (kind) == "plate") ? "attach" : "host";
		pf["version"] = shapegen::VERSION;
		pf["shape"] = kind;
		json sizes = json::array ();
		for (const auto &s : shapegen::Starters (kind)) {
			if (IsTemplate (kind, s.first)) continue; // [r19] (the airframe templates: the Airframe group's, below)
			json e = StarterEntry (kind, s.first, s.second);
			if (!e.is_null ()) sizes.push_back (e);
		}
		if (sizes.empty ()) continue;
		pf["sizes"] = sizes;
		cat.AddType (SHAPES_KIT, pf);
	}
	// [r19] the Airframe group: the templates by part, each tagged with its part ("part") and, for the kinds that
	// go on a hull's surface, "surface": true
	for (const AirframePart &a : Airframe ()) {
		json pf = json::object ();
		pf["type"] = a.type;
		pf["title"] = a.title;
		pf["category"] = "Airframe";
		pf["class"] = "hero";
		pf["surface"] = (std::string (a.shape) == "panel" || std::string (a.shape) == "plate") ? "attach" : "host";
		pf["version"] = shapegen::VERSION;
		pf["shape"] = a.shape;
		pf["part"] = a.title;
		json sizes = json::array ();
		for (const char *id : a.templates) {
			std::string title;
			for (const auto &s : shapegen::Starters (a.shape)) if (s.first == id) title = s.second;
			const std::string prefix = std::string (a.title) + ": ";   // ("Fuselage: DG lifting body": under Fuselage, "DG lifting body")
			if (title.rfind (prefix, 0) == 0 && title.size () > prefix.size ()) title = title.substr (prefix.size ());
			json e = StarterEntry (a.shape, id, title);
			if (e.is_null ()) continue;
			e["part"] = a.title;
			if (a.surface) e["surface"] = true;
			json in = TemplateInside (a.shape, id);
			if (!in.is_null ()) e["inside"] = in;
			sizes.push_back (e);
		}
		if (sizes.empty ()) continue;
		pf["sizes"] = sizes;
		cat.AddType (SHAPES_KIT, pf);
	}
}

bool IsShapeType (const Type &t) { return t.kit == SHAPES_KIT && t.data.contains ("shape"); }

std::string ShapeKind (const Type &t) // [r19]
{
	if (!IsShapeType (t)) return std::string ();
	const json &k = t.data["shape"];
	return k.is_string () ? k.get<std::string> () : t.id;
}

const Type *StarterType (const Catalogue &cat, const std::string &kind, const std::string &starter) // [r19]
{
	if (!starter.empty ())
		for (const Type &t : cat.Types ())
			if (IsShapeType (t) && ShapeKind (t) == kind && t.FindSize (starter)) return &t;
	return cat.Find (std::string (SHAPES_KIT) + "/" + kind);
}

std::string BeganAs (const json &k) // [accfixD]
{
	if (!k.is_object ()) return std::string ();
	const std::string s = k.value ("starter", std::string ());
	return s.empty () ? k.value ("began", std::string ()) : s;
}

bool IsShapePart (const vdef::VesselDef &def, const std::string &part)
{
	const vdef::Part *p = def.FindPart (part);
	return p && KitOf (vdef::DataOf (def, *p)).contains ("shape");
}

json ShapeEntry (const std::string &kind, const json &params, std::string *err)
{
	shapegen::Result r;
	if (!shapegen::Generate (kind, params, r, err)) return json ();
	return EntryOf (r);
}

std::string AddShape (vdef::VesselDef &def, const Catalogue &cat, const std::string &kind, const json &params, const Attach &at, const std::string &id, std::string *err)
{
	NewPart np;
	np.type = std::string (SHAPES_KIT) + "/" + kind;
	np.id = id;
	np.params = params.is_null () ? json::object () : params;
	if (!cat.Find (np.type)) { if (err) *err = "the shapes are not in this catalogue (AddShapeTypes)"; return std::string (); }
	return AddPart (def, cat, np, at, err);
}

int BakeShapes (const vdef::VesselDef &def, const std::string &dir, std::vector<std::string> *notes)
{
	int n = 0;
	std::set<std::string> done;
	for (const vdef::Part &p : def.parts) {
		if (!p.mirrorOf.empty ()) continue;
		json k = KitOf (p);
		if (!k.contains ("shape") || !k["shape"].is_string ()) continue;
		shapegen::Result r;
		std::string err;
		if (!shapegen::Generate (k["shape"].get<std::string> (), k.value ("params", json::object ()), r, &err)) {
			if (notes) notes->push_back ("parts/" + p.id + ": " + err);
			continue;
		}
		if (p.mesh != r.MeshName ()) {
			// (the part names another mesh: edited by hand, or made by another version of the generators)
			if (notes) notes->push_back ("parts/" + p.id + ": its mesh " + p.mesh + " is not its shape's (" + r.MeshName () + ")");
			if (!p.mesh.empty ()) continue;
		}
		if (!done.insert (r.MeshName ()).second) continue;
		bool wrote = false;
		if (!shapegen::Bake (r, dir, &wrote, &err)) { if (notes) notes->push_back ("parts/" + p.id + ": " + err); continue; }
		if (wrote) n++;
	}
	return n;
}

int PruneShapes (const vdef::VesselDef &def, const std::string &dir)
{
	std::set<std::string> used;
	for (const vdef::Part &p : def.parts) if (p.mesh.rfind ("gen/", 0) == 0) used.insert (p.mesh.substr (4) + ".msh");
	std::error_code ec;
	fs::path g = fs::path (dir) / "gen";
	if (!fs::is_directory (g, ec)) return 0;
	int n = 0;
	std::vector<fs::path> gone;
	for (const auto &e : fs::directory_iterator (g, ec)) {
		std::string f = e.path ().filename ().string ();
		bool ours = false;
		for (const char *k : shapegen::KINDS) if (f.rfind (std::string (k) + "-", 0) == 0) ours = true;
		if (ours && f.size () > 4 && f.substr (f.size () - 4) == ".msh" && !used.count (f)) gone.push_back (e.path ());
	}
	for (const fs::path &p : gone) if (fs::remove (p, ec)) n++;
	if (fs::is_empty (g, ec)) fs::remove (g, ec);
	return n;
}

// =======================================================================
// [shape-edit] what a shape carries beside its parameters

json SideNode (const json &e) // [accfixD]
{
	if (!e.contains ("hulls") || !e["hulls"].is_array ()) return json ();
	double z0 = 1e30, z1 = -1e30;
	for (const json &h : e["hulls"]) for (const json &q : h) z0 = std::min (z0, q[2].get<double> ()), z1 = std::max (z1, q[2].get<double> ());
	if (z0 > z1) return json ();
	const double zm = 0.5 * (z0 + z1);
	double r = 0;
	for (const json &h : e["hulls"]) { // (the hull pieces across the middle: their widest)
		double lo = 1e30, hi = -1e30, w = 0;
		for (const json &q : h) lo = std::min (lo, q[2].get<double> ()), hi = std::max (hi, q[2].get<double> ()), w = std::max (w, std::hypot (q[0].get<double> (), q[1].get<double> ()));
		if (lo <= zm + 1e-9 && hi >= zm - 1e-9) r = std::max (r, w);
	}
	if (r <= 0) return json ();
	auto r4 = [](double x) { double v = std::round (x * 1e4) / 1e4; return v == 0 ? 0.0 : v; };
	return json{ { "id", "side" }, { "kind", "side" }, { "pos", { 0.0, r4 (-r), r4 (zm) } }, { "dir", { 0.0, -1.0, 0.0 } }, { "up", { 0.0, 0.0, 1.0 } }, { "size", 0.5 } };
}

json TypedSize (const std::string &kind, const json &old, const json &params, double *ratio) // [accfixD]
{
	json p = params;
	if (ratio) *ratio = 1;
	if (kind != "revolution" || !old.is_object () || !p.is_object ()) return p;
	auto num = [](const json &j, const char *k) { return j.contains (k) && j[k].is_number () ? j[k].get<double> () : -1.0; };
	auto curve = [](const json &j) { return j.value ("profile", std::string ()) == "curve" && j.contains ("points") && j["points"].is_array () && j["points"].size () >= 2; };
	if (curve (p) && curve (old) && p["points"] == old["points"]) { // (the points as they were: the size fields typed)
		json &pts = p["points"];
		const double Lp = pts.back ()[1].get<double> (), Dp = 2 * pts[0][0].get<double> ();
		const double L = num (p, "length"), D = num (p, "diameter");
		if (L > 0 && Lp > 0 && std::fabs (L - Lp) > 1e-6) {
			for (json &q : pts) q[1] = q[1].get<double> () * L / Lp;
			if (ratio) *ratio = L / Lp; // ([fix 1] only a typed length stretches the tank's stations: not a point dragged or added)
		}
		if (D > 0 && Dp > 0 && std::fabs (D - Dp) > 1e-6) for (json &q : pts) q[0] = q[0].get<double> () * D / Dp;
	} else if (!curve (p) && !curve (old)) { // (a drawn profile's length is its points': only a plain one's is typed)
		const double L0 = num (old, "length"), L1 = num (p, "length");
		if (ratio && L0 > 0 && L1 > 0 && std::fabs (L1 - L0) > 1e-6) *ratio = L1 / L0;
	}
	return p;
}

bool HasSideNode (const json &e) // [accfixD] fix 1
{
	if (!e.is_object () || !e.contains ("nodes") || !e["nodes"].is_array ()) return false;
	for (const json &n : e["nodes"])
		if (n.is_object () && (n.value ("id", std::string ()) == "side" || n.value ("kind", std::string ()) == "side")) return true;
	return false;
}

json ShapeEntryOf (const json &k, std::string *err)
{
	if (!k.is_object () || !k.contains ("shape") || !k["shape"].is_string ()) { if (err) *err = "not a shape"; return json (); }
	json e = ShapeEntry (k["shape"].get<std::string> (), k.value ("params", json::object ()), err);
	if (!e.is_null () && k.value ("side", false)) { // [accfixD] (hung by its side: the side node made when it was placed)
		json sn = HasSideNode (e) ? json () : SideNode (e); // [fix 1] (the one test AddPart uses)
		if (!sn.is_null ()) { if (!e.contains ("nodes")) e["nodes"] = json::array (); e["nodes"].push_back (sn); }
	}
	if (e.is_null () || !k.contains ("nodes") || !k["nodes"].is_array ()) return e;
	if (!e.contains ("nodes")) e["nodes"] = json::array ();
	for (const json &n : k["nodes"]) {
		if (!n.is_object () || !n.contains ("pos") || !n.contains ("normal")) continue;
		shapegen::Vec3 d{ n["normal"][0].get<double> (), n["normal"][1].get<double> (), n["normal"][2].get<double> () };
		double l = std::sqrt (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		if (l < 1e-9) continue;
		for (double &x : d) x /= l;
		// (its "up": the shape's +z along the surface, or +y where the surface faces along z)
		shapegen::Vec3 z{ 0, 0, 1 };
		if (std::fabs (d[2]) > 0.9) z = shapegen::Vec3{ 0, 1, 0 };
		double dz = z[0] * d[0] + z[1] * d[1] + z[2] * d[2];
		shapegen::Vec3 up{ z[0] - dz * d[0], z[1] - dz * d[1], z[2] - dz * d[2] };
		double lu = std::sqrt (up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
		for (double &x : up) x /= lu;
		// [accfixB] (B2) its kind: "mount" (fittings, gear: the kind's own nodes), or "engine" - a stack node an engine's
		// top hangs from (any stack part fits it), its ring the size given (2.0 m when none)
		const bool engine = n.value ("kind", std::string ()) == "engine";
		e["nodes"].push_back (json{ { "id", n.value ("id", std::string ("node")) }, { "kind", engine ? "stack" : "mount" }, { "pos", n["pos"] },
			{ "dir", V (d) }, { "up", V (up) }, { "size", n.value ("size", engine ? 2.0 : 0.6) } });
	}
	return e;
}

double ShapeVolumeBetween (const std::string &kind, const json &params, double z0, double z1)
{
	if (kind != "loft" && kind != "revolution") return 0;
	// [r19] the envelope's areas along the spine kept per parameters (the kit model asks on every Rewire; the
	// last 64 shapes kept): only areaAlong is needed for VolumeBetween
	static BoundedCache<shapegen::Result> cache (64);
	const std::string key = kind + ":" + params.dump ();
	const shapegen::Result *r = cache.Find (key);
	if (!r) {
		shapegen::Result g;
		if (!shapegen::Generate (kind, params, g)) return 0;
		shapegen::Result a;
		a.areaAlong = std::move (g.areaAlong);
		r = &cache.Put (key, std::move (a));
	}
	return shapegen::VolumeBetween (*r, z0, z1);
}

namespace {
	vdef::Part *ShapePart (vdef::VesselDef &def, const std::string &part, std::string *err)
	{
		for (vdef::Part &p : def.parts)
			if (p.id == part) {
				if (!KitOf (p).contains ("shape")) { if (err) *err = "\"" + part + "\" is not a shape"; return nullptr; }
				return &p;
			}
		if (err) *err = "no part \"" + part + "\"";
		return nullptr;
	}
}

std::string AddShapeNode (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const Vec3 &pos, const Vec3 &normal, std::string *err)
{
	return AddShapeNode (def, cat, part, pos, normal, "mount", 0, err);
}

std::string AddShapeNode (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const Vec3 &pos, const Vec3 &normal,
	const std::string &kind, double size, std::string *err)
{
	if (kind != "mount" && kind != "engine") { if (err) *err = "a node is a mount or an engine node"; return std::string (); }
	vdef::Part *p = ShapePart (def, part, err);
	if (!p) return std::string ();
	vdef::VesselDef before = def;
	json k = p->extra["kit"];
	if (!k.contains ("nodes")) k["nodes"] = json::array ();
	std::set<std::string> ids;
	for (const vdef::Node &n : p->nodes) ids.insert (n.id);
	std::string id = kind; // ([accfixB] mount, mount2 ...; engine, engine2 ...)
	for (int i = 2; ids.count (id); i++) id = kind + std::to_string (i);
	auto r4 = [](double x) { return std::round (x * 1e4) / 1e4; };
	json nj{ { "id", id }, { "pos", { r4 (pos[0]), r4 (pos[1]), r4 (pos[2]) } }, { "normal", { r4 (normal[0]), r4 (normal[1]), r4 (normal[2]) } } };
	if (kind == "engine") nj["kind"] = "engine", nj["size"] = size > 0 ? size : 2.0; // [accfixB] (a mount node as before: no kind written)
	k["nodes"].push_back (nj);
	p->extra["kit"] = k;
	if (!SetShape (def, cat, part, k.value ("params", json::object ()), err)) { ReplaceDef (def, std::move (before)); return std::string (); }
	return id;
}

bool RemoveShapeNode (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const std::string &node, std::string *err)
{
	vdef::Part *p = ShapePart (def, part, err);
	if (!p) return false;
	json k = p->extra["kit"];
	if (!k.contains ("nodes")) { if (err) *err = "no such node"; return false; }
	json l = json::array ();
	bool found = false;
	for (const json &n : k["nodes"]) { if (n.value ("id", std::string ()) == node) found = true; else l.push_back (n); }
	if (!found) { if (err) *err = "no node \"" + node + "\" placed on " + part; return false; }
	// (what hangs from it goes first)
	std::vector<std::string> kids;
	for (const vdef::Part &c : def.parts) if (c.parent == part && c.attachNode == node) kids.push_back (c.id);
	for (const std::string &c : kids) RemovePart (def, cat, c);
	p = ShapePart (def, part, err);
	if (l.empty ()) k.erase ("nodes"); else k["nodes"] = l;
	p->extra["kit"] = k;
	return SetShape (def, cat, part, k.value ("params", json::object ()), err);
}

bool SetShapeTank (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const json &tank, std::string *err)
{
	vdef::Part *p = ShapePart (def, part, err);
	if (!p) return false;
	json k = p->extra["kit"];
	if (tank.is_null ()) k.erase ("inside");
	else if (k.value ("params", json::object ()).contains ("solid")) { // [r19] (task 6.1)
		if (err) *err = "\"" + part + "\" holds a solid motor: a shape holds a solid motor or a tank, not both";
		return false;
	} else {
		if (!tank.is_object () || !tank.contains ("from") || !tank.contains ("to")) { if (err) *err = "a tank needs from and to stations"; return false; }
		json t = tank;
		if (!t.contains ("propellant")) t["propellant"] = "kerosene";
		if (!t.contains ("fill")) t["fill"] = 0.85;
		if (t["to"].get<double> () <= t["from"].get<double> ()) { if (err) *err = "a tank ends forward of where it starts"; return false; }
		k["inside"] = json{ { "tank", t } };
	}
	p->extra["kit"] = k;
	Rewire (def, cat);
	return true;
}

double ShapeTankMass (const vdef::VesselDef &def, const Catalogue &cat, const std::string &part)
{
	const vdef::Part *p = def.FindPart (part);
	if (!p) return 0;
	json k = KitOf (*p);
	if (!k.contains ("inside") || !k["inside"].contains ("tank")) return 0;
	const json &t = k["inside"]["tank"];
	return ShapeVolumeBetween (k.value ("shape", std::string ()), k.value ("params", json::object ()), t.value ("from", 0.0), t.value ("to", 0.0))
		* t.value ("fill", 0.85) * tech::Density (tech::Of (def), cat, "Stock", t.value ("propellant", std::string ("kerosene"))); // [r19]
}

// =======================================================================
// [r19] surface attach for shaped parts (design 19, 6.3 and 11; task 5.2)

bool SurfaceMounted (const Type &t, const json &entry)
{
	return t.surface == "attach" || (entry.is_object () && entry.value ("surface", false));
}

namespace {
	// [r19] (task 5.2) a host's convex hulls (its frame) as polytopes, kept by the hulls' points (a slide asks again
	// every frame of a drag: the host's hulls are the same)
	const std::vector<convex::Polytope> &HostHulls (const vdef::Part &host)
	{
		static BoundedCache<std::vector<convex::Polytope>> cache (8);
		std::string key;
		for (const auto &h : host.hulls) {
			key.append (reinterpret_cast<const char *> (h.data ()), h.size () * sizeof (Vec3));
			key.push_back ('|');
		}
		if (const auto *v = cache.Find (key)) return *v;
		std::vector<convex::Polytope> hulls;
		for (const auto &h : host.hulls) {
			std::vector<Vector> pts;
			for (const Vec3 &q : h) pts.push_back (Vector (q[0], q[1], q[2]));
			convex::Polytope P;
			if (convex::Build (pts, P)) hulls.push_back (std::move (P));
		}
		return cache.Put (key, std::move (hulls));
	}
}

double RootExtension (const vdef::VesselDef &def, const std::string &wingPart)
{
	const vdef::Part *p = def.FindPart (wingPart);
	if (!p || p->parent.empty ()) return -1;
	const vdef::Part &d = vdef::DataOf (def, *p); // (a mirror twin: its source's, on the surface)
	if (!d.attachExtra.contains ("surface")) return -1;
	json k = KitOf (d);
	if (k.value ("shape", std::string ()) != "panel") return -1;
	const vdef::Part *host = def.FindPart (p->parent);
	if (!host) return -1;
	const std::vector<convex::Polytope> &hulls = HostHulls (vdef::DataOf (def, *host));
	if (hulls.empty ()) return -1;
	// the root chord's points: the root section's outline (the wing's hull points at its root's end, x = -inset),
	// moved to the mount (x = 0)
	const double inset = k.value ("params", json::object ()).value ("inset", 0.0);
	std::vector<Vec3> root;
	for (const auto &h : d.hulls) for (const Vec3 &q : h) if (std::fabs (q[0] + inset) < 1e-6) root.push_back (Vec3{ 0, q[1], q[2] });
	if (root.empty ()) return -1;
	const vdef::Placement Pw = vdef::PlacementOf (def, *p), Ph = vdef::PlacementOf (def, *host);
	const double MAX = 2.0, TOL = 1e-3, STEP = 0.02; // (the panel's inset reaches 2 m; a point within 1 mm of a hull is in it)
	auto in = [&](const Vec3 &q, double s) {
		Vec3 w = Ph.Unapply (Pw.Apply (Vec3{ q[0] - s, q[1], q[2] }));
		Vector v (w[0], w[1], w[2]);
		for (const convex::Polytope &P : hulls) {
			if (v.dist (P.centre) > P.radius + TOL) continue;
			double o = -1e30;
			for (const convex::Face &f : P.f) { o = std::max (o, dotp (f.n, v) - f.d); if (o > TOL) break; }
			if (o <= TOL) return true;
		}
		return false;
	};
	// [fix1] being inside is an interval of s for each point (a host thinner than 2 m along the span: the point comes
	// out of its far side), so it is sampled every 2 cm: the points inside at some depth are the ones to bury (the
	// others, off the host's ends, are left out); the depth is the first sample where all of them are inside (or, if
	// none holds them all, the first that holds the most), refined to 1 mm back towards the sample before
	const int N = (int)std::lround (MAX / STEP);
	std::vector<std::vector<char>> inside (root.size (), std::vector<char> (N + 1, 0));
	std::vector<Vec3> pts;
	std::vector<std::vector<char>> pin;
	for (size_t i = 0; i < root.size (); i++) {
		bool any = false;
		for (int j = 0; j <= N; j++) any |= (inside[i][j] = in (root[i], j * STEP)) != 0;
		if (any) pts.push_back (root[i]), pin.push_back (inside[i]);
	}
	if (pts.empty ()) return -1;
	int best = -1, bestCount = -1;
	for (int j = 0; j <= N; j++) {
		int cnt = 0;
		for (const auto &r : pin) cnt += r[j];
		if (cnt > bestCount) bestCount = cnt, best = j;
		if (cnt == (int)pts.size ()) break;
	}
	if (best == 0) return 0;
	// (between the sample before and the first that holds them: the least depth that holds as many)
	auto count = [&](double s) { int c = 0; for (const Vec3 &q : pts) c += in (q, s); return c; };
	double lo = (best - 1) * STEP, hi = best * STEP;
	while (hi - lo > 1e-3) {
		double mid = 0.5 * (lo + hi);
		if (count (mid) >= bestCount) hi = mid; else lo = mid;
	}
	return std::ceil (hi * 1e3 - 1e-9) / 1e3;
}

namespace {
	// the skin's top and bottom on the centre line at station zc: the line x = x0 (0: the centre line), z = zc through the
	// mesh's triangles
	bool SkinSpan (const shapegen::Result &r, double zc, double &ylo, double &yhi, double x0 = 0)
	{
		ylo = 1e30, yhi = -1e30;
		for (const shapegen::Group &g : r.mesh.groups) {
			if (g.flag & 0x100) continue; // (thin detail)
			for (const auto &t : g.tri) {
				const shapegen::Vec3 &a = g.vtx[t[0]].p, &b = g.vtx[t[1]].p, &c = g.vtx[t[2]].p;
				double e1x = b[0] - a[0], e1z = b[2] - a[2], e2x = c[0] - a[0], e2z = c[2] - a[2], px = x0 - a[0], pz = zc - a[2];
				double dd = e1x * e2z - e2x * e1z;
				if (std::fabs (dd) < 1e-12) continue;
				double u = (px * e2z - e2x * pz) / dd, w = (e1x * pz - px * e1z) / dd;
				if (u < -1e-9 || w < -1e-9 || u + w > 1 + 1e-9) continue;
				double y = a[1] + u * (b[1] - a[1]) + w * (c[1] - a[1]);
				ylo = std::min (ylo, y), yhi = std::max (yhi, y);
			}
		}
		return yhi > ylo;
	}
}

bool CabinCentroid (const json &kitKey, Vec3 &centre, double &volume)
{
	if (!kitKey.is_object () || !kitKey.contains ("shape") || !kitKey["shape"].is_string ()) return false;
	const json pr = kitKey.value ("params", json::object ());
	if (!pr.is_object () || !pr.contains ("cabin")) return false;
	struct C { bool ok = false; Vec3 c{}; double v = 0; };
	static BoundedCache<C> cache (32);
	const std::string kind = kitKey["shape"].get<std::string> ();
	const std::string key = kind + ":" + pr.dump ();
	const C *v = cache.Find (key);
	if (!v) {
		C nc;
		shapegen::Result r;
		if (shapegen::Generate (kind, pr, r) && r.cabin) {
			const double z0 = (*r.cabin)[0], z1 = (*r.cabin)[1];
			// the volume's centre along the axis (its cross-section areas between the cabin's stations)
			double vz = 0, vv = 0;
			const auto &A = r.areaAlong;
			for (size_t i = 1; i < A.size (); i++) {
				double a = std::max (A[i - 1][0], z0), b = std::min (A[i][0], z1);
				if (b <= a || A[i][0] <= A[i - 1][0]) continue;
				auto at = [&](double z) { return A[i - 1][1] + (A[i][1] - A[i - 1][1]) * (z - A[i - 1][0]) / (A[i][0] - A[i - 1][0]); };
				double dv = 0.5 * (at (a) + at (b)) * (b - a);
				vv += dv, vz += dv * 0.5 * (a + b);
			}
			double ylo, yhi;
			if (vv > 0) {
				const double zc = vz / vv;
				if (SkinSpan (r, zc, ylo, yhi)) {
					nc.ok = true;
					nc.c = Vec3{ 0, std::round (0.5 * (ylo + yhi) * 1e4) / 1e4, std::round (zc * 1e4) / 1e4 };
					nc.v = ShapeVolumeBetween (kind, pr, z0, z1);
				}
			}
		}
		v = &cache.Put (key, nc);
	}
	if (!v->ok) return false;
	centre = v->c, volume = v->v;
	return true;
}

bool CabinView (const json &kitKey, Vec3 &pos) { return CabinView (kitKey, pos, nullptr); }

bool CabinView (const json &kitKey, Vec3 &pos, double *bottom)
{
	if (!kitKey.is_object () || !kitKey.contains ("shape") || !kitKey["shape"].is_string ()) return false;
	const json pr = kitKey.value ("params", json::object ());
	if (!pr.is_object () || !pr.contains ("cabin")) return false;
	// (the kit model asks on every Rewire: the last shapes' views kept)
	struct View { bool ok = false; Vec3 pos{}; double ylo = 0; };
	static BoundedCache<View> cache (32);
	const std::string key = kitKey["shape"].get<std::string> () + ":" + pr.dump ();
	const View *v = cache.Find (key);
	if (!v) {
		View nv;
		shapegen::Result r;
		if (shapegen::Generate (kitKey["shape"].get<std::string> (), pr, r) && r.cabin) {
			const double z0 = (*r.cabin)[0], z1 = (*r.cabin)[1], zc = z1 - (z1 - z0) / 6;
			// the skin's top and bottom on the centre line there
			double ylo, yhi;
			if (SkinSpan (r, zc, ylo, yhi)) nv.ok = true, nv.ylo = ylo, nv.pos = Vec3{ 0, std::round ((ylo + 0.6 * (yhi - ylo)) * 1e4) / 1e4, std::round (zc * 1e4) / 1e4 };
		}
		v = &cache.Put (key, nv);
	}
	if (!v->ok) return false;
	pos = v->pos;
	if (bottom) *bottom = v->ylo;
	return true;
}

bool CockpitEye (const vdef::VesselDef &def, const std::string &part, Vec3 &pos)
{
	const vdef::Part *cp = def.FindPart (part);
	if (!cp) return false;
	const json k = cp->extra.value ("kit", json ());
	double bottom = 0;
	if (!CabinView (k, pos, &bottom)) return false;
	// a canopy on the cabin's part (a surface loft hanging from it, set upright) over the camera's station: its top on the
	// line through the eye there, and its crown (its highest point along that line); the highest of them
	const vdef::Placement Pc = vdef::PlacementOf (def, *cp);
	const Vec3 eye = Pc.Apply (pos), low = Pc.Apply (Vec3{ pos[0], bottom, pos[2] });
	double top = -1e30;
	Vec3 crown{ 0, -1e30, 0 };
	for (const vdef::Part &q : def.parts) {
		if (q.parent != part) continue;
		const vdef::Part &qd = vdef::DataOf (def, q);
		const json qk = qd.extra.value ("kit", json ());
		if (!qk.is_object () || qk.value ("shape", std::string ()) != "loft" || !qk.value ("surface", false)) continue;
		const vdef::Placement Pq = vdef::PlacementOf (def, q);
		if (Pq.ApplyDir (Vec3{ 0, 1, 0 })[1] < 0.99) continue;   // (upright: a canopy on top)
		struct Mesh { bool ok = false; shapegen::Result r; double zlo = 0, zhi = 0; double cx = 1e30; Vec3 crown{}; };
		static BoundedCache<Mesh> meshes (8);
		const std::string key = qk.value ("params", json::object ()).dump ();
		Mesh *m = const_cast<Mesh *> (meshes.Find (key));
		if (!m) {
			Mesh nm;
			nm.ok = shapegen::Generate ("loft", qk.value ("params", json::object ()), nm.r);
			nm.zlo = 1e30, nm.zhi = -1e30;
			for (const shapegen::Group &g : nm.r.mesh.groups) for (const auto &v : g.vtx) nm.zlo = std::min (nm.zlo, v.p[2]), nm.zhi = std::max (nm.zhi, v.p[2]);
			m = const_cast<Mesh *> (&meshes.Put (key, nm));
		}
		if (!m->ok) continue;
		const Vec3 l = Pq.Unapply (eye);
		double ylo, yhi;
		if (!SkinSpan (m->r, l[2], ylo, yhi, l[0])) continue;
		const double t = Pq.Apply (Vec3{ l[0], yhi, l[2] })[1];
		if (t <= top) continue;
		top = t;
		// (its crown on that line: the top every 1/64 of its length, kept per line)
		if (std::fabs (m->cx - l[0]) > 1e-3) {
			m->cx = l[0], m->crown = Vec3{ l[0], -1e30, 0 };
			for (int i = 1; i < 64; i++) {
				const double z = m->zlo + (m->zhi - m->zlo) * i / 64;
				if (SkinSpan (m->r, z, ylo, yhi, l[0]) && yhi > m->crown[1]) m->crown = Vec3{ l[0], yhi, z };
			}
		}
		crown = Pq.Apply (m->crown);
	}
	if (top <= eye[1]) return true;
	Vec3 raised{ eye[0], low[1] + CANOPY_EYE * (top - low[1]), eye[2] };
	// [r19] (task 5.3 fix 1) the station under the canopy's sloping front (its top there more than CANOPY_SLOPE below its
	// crown: a windscreen hump): the pilot sits under the crown, a head's clearance (CANOPY_HEAD) below it
	if (crown[1] - top > CANOPY_SLOPE) raised = Vec3{ eye[0], crown[1] - CANOPY_HEAD, crown[2] };
	const Vec3 p = Pc.Unapply (raised);
	pos = Vec3{ pos[0], std::round (p[1] * 1e4) / 1e4, std::round (p[2] * 1e4) / 1e4 };
	return true;
}

} // namespace kit
} // namespace creator
