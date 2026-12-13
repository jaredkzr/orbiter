# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Kit mode of bake_game.py: a refined base-kit piece that still drops into the kits.
The piece is rebuilt with its blender_kit builder; its collision proxies are kept, its
drawn and detail parts replaced by the refined surface, each face taking the material
of the nearest original part, with kitlib's planar world-unit mapping and writer (same
file name, groups by material). Lights and snap points live outside the mesh and stay.
The footprint is checked with msh_check --bounds-json against Utils/BaseKit/footprints.json.
--baked instead: one unwrapped group with its own normal and AO maps (a look trial; no
proxies)."""

import json, os, subprocess, sys
import bpy, bmesh
import numpy as np
from mathutils import Matrix
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, "..", ".."))
sys.path.insert (0, os.path.join (ROOT, "Utils", "BaseKit"))
import assetlib as al

BUDGET_FACTOR, BUDGET_MIN, BUDGET_MAX = 10, 5000, 30000  # triangles: the original's drawn ones x factor, clamped


def work_to_orbiter ():
	"""inverse of coarse_export.ORB_TO_WORK (Orbiter -> Blender swap, then a half turn about z)"""
	from coarse_export import ORB_TO_WORK
	return ORB_TO_WORK.inverted ()


def budget (A):
	n = sum (len (p.bm.faces) for p in A.parts if p.role != 'proxy')
	return max (BUDGET_MIN, min (BUDGET_MAX, BUDGET_FACTOR * n))


def bake (entry, high, src, d, orig_path, baked):
	import blender_kit as bk, kitlib as kl
	kit, asset = entry["target"]["kit"], entry["target"]["asset"]
	A = bk.KITS[kit][asset] ()
	tris = budget (A)
	low = al.game_mesh (src, tris)
	path = os.path.join (d, asset + ".msh")
	if baked: res = _bake_textured (A, high, low, d, asset)
	else: res = _kit_groups (A, kl, low, path)
	res["budget"] = tris
	res.update (check_bounds (path))
	return res


def _orbiter_bm (obj):
	"""obj's mesh in Orbiter's frame (and winding)"""
	bm = bmesh.new ()
	bm.from_mesh (obj.data)
	bmesh.ops.transform (bm, matrix=work_to_orbiter (), verts=bm.verts)
	bmesh.ops.reverse_faces (bm, faces=bm.faces)
	return bm


def _kit_groups (A, kl, low, path):
	originals = [p for p in A.parts if p.role != 'proxy']
	verts, polys, owner = [], [], []
	for i, p in enumerate (originals):
		b = p.bm.copy ()
		bmesh.ops.triangulate (b, faces=b.faces[:])
		base = len (verts)
		verts.extend (v.co.copy () for v in b.verts)
		b.verts.index_update ()
		for f in b.faces:
			polys.append ([base + v.index for v in f.verts])
			owner.append (i)
		b.free ()
	tree = BVHTree.FromPolygons (verts, polys)
	bm = _orbiter_bm (low)
	bm.faces.ensure_lookup_table ()
	by_part = {}
	for f in bm.faces:
		hit = tree.find_nearest (f.calc_center_median ())
		by_part.setdefault (owner[hit[2]] if hit[2] is not None else 0, []).append (f.index)
	B = kl.Asset (A.name)
	B.lights, B.ports, B.pad = A.lights, A.ports, A.pad
	for i, faces in sorted (by_part.items ()):
		keep = set (faces)
		part_bm = bm.copy ()
		part_bm.faces.ensure_lookup_table ()
		bmesh.ops.delete (part_bm, geom=[f for f in part_bm.faces if f.index not in keep], context='FACES')
		B.add (part_bm, originals[i].mat, role=originals[i].role)
	bm.free ()
	for p in A.parts:
		if p.role == 'proxy': B.parts.append (p)
	n = kl.write (B, path)
	return {"tris": [n], "materials": len (by_part)}


def _bake_textured (A, high, low, d, asset):
	high.data.materials.clear ()
	m = bpy.data.materials.new ("kitgrey")
	m.use_nodes = True
	tint = max ((p for p in A.parts if p.role != 'proxy'), key=lambda p: len (p.bm.faces)).mat.tint
	m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = tuple (tint) + (1,)
	high.data.materials.append (m)
	al.unwrap (low, (0.0, 0.0, 1.0))
	from bake_game import bake_maps
	size = 2048
	ext = max (low.dimensions)
	col, nrm = bake_maps (high, low, size, 0.01 * ext)
	al.write_dds (os.path.join (d, asset + ".dds"), col, 'DXT1')
	al.write_dds (os.path.join (d, asset + "_norm.dds"), nrm, 'BC5U')
	# into Orbiter's frame for write_msh (which maps Blender (x, y, z) to Orbiter (x, z, y))
	low.data.transform (Matrix.Rotation (3.14159265358979, 4, 'Z'))
	n = al.write_msh (os.path.join (d, asset + ".msh"), low, "AssetGen\\%s.dds" % asset)[1]
	return {"tris": [n], "baked": True}


def check_bounds (path):
	r = subprocess.run (["python3", os.path.join (ROOT, "Utils", "BlenderMsh", "msh_check.py"), path,
	                     "--bounds-json", os.path.join (ROOT, "Utils", "BaseKit", "footprints.json")],
	                    capture_output=True, text=True)
	report = r.stdout + r.stderr
	return {"bounds_ok": r.returncode == 0, "bounds_report": report.strip ()[-2000:]}
