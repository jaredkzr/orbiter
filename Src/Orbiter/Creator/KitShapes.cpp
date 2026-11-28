// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shapes] Creator mode: generated hull shapes in the kit model (Kit.h, "generated hull shapes";
// design 5, 3; M4a). The primitives become the part types of a kit "Shapes" so the Build workbench
// offers and places them as it does any part; their meshes are baked into the ship's folder.
// SetShape (KitModel.cpp) changes a shape's parameters. Pure: no session.

#include "Kit.h"
#include "ShapeGen.h"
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
		return e;
	}
	json KitOf (const vdef::Part &p) { return p.extra.contains ("kit") && p.extra["kit"].is_object () ? p.extra["kit"] : json (); }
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
			json e = ShapeEntry (kind, shapegen::Starter (kind, s.first));
			if (e.is_null ()) continue;
			e["id"] = s.first;
			e["title"] = s.second;
			sizes.push_back (e);
		}
		if (sizes.empty ()) continue;
		pf["sizes"] = sizes;
		cat.AddType (SHAPES_KIT, pf);
	}
}

bool IsShapeType (const Type &t) { return t.kit == SHAPES_KIT && t.data.contains ("shape"); }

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

} // namespace kit
} // namespace creator
