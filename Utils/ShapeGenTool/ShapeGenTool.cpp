// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shapes] ShapeGenTool: the shape generators (Src/Orbiter/ShapeGen.h) without Orbiter.
//   ShapeGenTool gen <kind> <params.json | -> <dir>   bake one shape into <dir>/gen/ and print its entry
//   ShapeGenTool starters <dir>                       every starter of every primitive baked, entries in <dir>/shapes.json
//   ShapeGenTool part <kind> <params.json | ->        the shape's part entry (as a .part file's size) on stdout
//   ShapeGenTool bake <vessel.def>...                 [shape-edit] every shape part's mesh baked into gen/ beside its definition
// An entry is what a part file's size carries (mesh, mass, cg, inertia, hulls, nodes with their kind,
// tris, groups) plus the shape's figures (volume, area, massRule, controls, planform): the format
// Utils/PartKit/part_check.py reads (Utils/PartKit/shape_check.py runs its checks on them).

#include "ShapeGen.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace shapegen;

static int Usage ()
{
	fprintf (stderr, "usage: ShapeGenTool gen <kind> <params.json|-> <dir> | starters <dir> | part <kind> <params.json|->\n");
	return 2;
}

static json V (const Vec3 &v) { return json::array ({ v[0], v[1], v[2] }); }

static json Entry (const Result &r)
{
	json e = json::object ();
	e["shape"] = r.kind;
	e["params"] = r.params;
	e["mesh"] = r.MeshName ();
	e["mass"] = r.mass, e["massRule"] = r.massRule;
	e["cg"] = V (r.cg), e["inertia"] = V (r.inertia);
	e["volume"] = r.volume, e["area"] = r.area;
	json nodes = json::array ();
	for (const Node &n : r.nodes)
		nodes.push_back (json{ { "id", n.id }, { "kind", n.kind }, { "pos", V (n.pos) }, { "dir", V (n.dir) }, { "up", V (n.up) }, { "size", n.size } });
	e["nodes"] = nodes;
	json hulls = json::array ();
	for (const auto &h : r.hulls) { json l = json::array (); for (const Vec3 &p : h) l.push_back (V (p)); hulls.push_back (l); }
	e["hulls"] = hulls;
	e["tris"] = r.mesh.Triangles ();
	json groups = json::array ();
	for (const Group &g : r.mesh.groups) if (!g.tri.empty ()) groups.push_back (g.label);
	e["groups"] = groups;
	if (!r.controls.empty ()) {
		json cl = json::array ();
		for (const Control &c : r.controls) cl.push_back (json{ { "id", c.id }, { "group", c.group }, { "hinge", json::array ({ V (c.hinge0), V (c.hinge1) }) }, { "area", c.area } });
		e["controls"] = cl;
	}
	if (r.planform) {
		const Planform &p = *r.planform;
		e["planform"] = json{ { "area", p.area }, { "span", p.span }, { "mac", p.mac }, { "aspect", p.aspect }, { "sweep", p.sweep }, { "cp", V (p.cp) }, { "normal", V (p.normal) } };
	}
	if (r.copies > 1) e["copies"] = r.copies;
	return e;
}

static bool ReadParams (const std::string &f, json &j)
{
	try {
		if (f == "-") j = json::parse (std::cin);
		else { std::ifstream in (f); if (!in) return false; j = json::parse (in, nullptr, true, true); } // [m2a] (a definition may carry comments)
	} catch (const std::exception &e) { fprintf (stderr, "%s\n", e.what ()); return false; }
	return true;
}

int main (int argc, char **argv)
{
	if (argc < 2) return Usage ();
	std::string cmd = argv[1];
	if ((cmd == "gen" && argc == 5) || (cmd == "part" && argc == 4)) {
		json p;
		if (!ReadParams (argv[3], p)) { fprintf (stderr, "cannot read %s\n", argv[3]); return 1; }
		Result r;
		std::string err;
		if (!Generate (argv[2], p, r, &err)) { fprintf (stderr, "%s\n", err.c_str ()); return 1; }
		if (cmd == "gen" && !Bake (r, argv[4], nullptr, &err)) { fprintf (stderr, "%s\n", err.c_str ()); return 1; }
		std::cout << Entry (r).dump (1) << "\n";
		return 0;
	}
	if (cmd == "bake" && argc >= 3) { // [shape-edit]
		for (int i = 2; i < argc; i++) {
			std::string path = argv[i];
			std::string dir = path.substr (0, path.find_last_of ('/'));
			json d;
			if (!ReadParams (path, d)) { fprintf (stderr, "cannot read %s\n", path.c_str ()); return 1; }
			int n = 0;
			for (const json &p : d.value ("parts", json::array ())) {
				if (!p.contains ("kit") || !p["kit"].contains ("shape")) continue;
				Result r;
				std::string err;
				if (!Generate (p["kit"]["shape"].get<std::string> (), p["kit"].value ("params", json::object ()), r, &err)) { fprintf (stderr, "%s: %s\n", p.value ("id", std::string ()).c_str (), err.c_str ()); return 1; }
				if (p.value ("mesh", std::string ()) != r.MeshName ()) { fprintf (stderr, "%s: names %s, its shape makes %s\n", p.value ("id", std::string ()).c_str (), p.value ("mesh", std::string ()).c_str (), r.MeshName ().c_str ()); return 1; }
				bool wrote = false;
				if (!Bake (r, dir, &wrote, &err)) { fprintf (stderr, "%s\n", err.c_str ()); return 1; }
				n += wrote;
			}
			printf ("%s: %d mesh(es) written\n", path.c_str (), n);
		}
		return 0;
	}
	if (cmd == "starters" && argc == 3) {
		json all = json::array ();
		for (const char *k : KINDS)
			for (const auto &s : Starters (k)) {
				Result r;
				std::string err;
				if (!Generate (k, Starter (k, s.first), r, &err)) { fprintf (stderr, "%s %s: %s\n", k, s.first.c_str (), err.c_str ()); return 1; }
				if (!Bake (r, argv[2], nullptr, &err)) { fprintf (stderr, "%s\n", err.c_str ()); return 1; }
				json e = Entry (r);
				e["starter"] = s.first;
				all.push_back (e);
				printf ("%-10s %-8s %s  %6zu tris  %3zu hulls  V %8.3f m3  A %8.3f m2  m %8.1f kg\n", k, s.first.c_str (), r.MeshName ().c_str (), r.mesh.Triangles (), r.hulls.size (), r.volume, r.area, r.mass);
			}
		std::ofstream o (std::string (argv[2]) + "/shapes.json");
		o << all.dump (1) << "\n";
		return 0;
	}
	return Usage ();
}
