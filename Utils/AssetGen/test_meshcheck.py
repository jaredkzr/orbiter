# Copyright (c) Martin Schweiger
# Licensed under the MIT License

# blender -b --python Utils/AssetGen/test_meshcheck.py   (exit status 1 on failure)

import os, sys, traceback
import bpy, bmesh
sys.path.insert (0, os.path.dirname (os.path.abspath (__file__)))


def obj (name, build):
	bm = bmesh.new ()
	build (bm)
	me = bpy.data.meshes.new (name)
	bm.to_mesh (me)
	bm.free ()
	o = bpy.data.objects.new (name, me)
	bpy.context.scene.collection.objects.link (o)
	return o


def sphere (r, at=(0, 0, 0)):
	def b (bm):
		res = bmesh.ops.create_icosphere (bm, subdivisions=3, radius=r)
		bmesh.ops.translate (bm, vec=at, verts=res["verts"])
	return b


def two_spheres (bm):
	sphere (1.0, (-2, 0, 0)) (bm)
	sphere (1.0, (2, 0, 0)) (bm)


def run ():
	import meshcheck as mc
	cases = []
	def case (name, got, want):
		ok = any (want in r for r in got) if want else got == []
		cases.append ((name, ok, got))
	case ("no faces", mc.check (obj ("empty", lambda bm: None), 1.0), "no faces")
	case ("two islands", mc.check (obj ("two", two_spheres), 6.0), "largest island 50%")
	case ("too big", mc.check (obj ("big", sphere (100.0)), 2.0), "size 100x expected")
	case ("fine", mc.check (obj ("fine", sphere (1.0)), 2.0), None)
	o = obj ("nan", sphere (1.0)); o.data.vertices[0].co.x = float ("nan")
	case ("non-finite", mc.check (o, 2.0), "non-finite")
	o = obj ("bits", lambda bm: (sphere (1.0, (-2, 0, 0)) (bm), sphere (1.0, (2, 0, 0)) (bm), sphere (0.01, (0, 3, 0)) (bm)))
	nf = len (o.data.polygons)
	removed = mc.drop_small_islands (o, 0.1)
	cases.append (("drop small islands", removed == nf // 3 and len (o.data.polygons) == nf - nf // 3, (removed, nf)))
	o = obj ("open", sphere (1.0))
	bm = bmesh.new (); bm.from_mesh (o.data); bm.faces.ensure_lookup_table ()
	bmesh.ops.delete (bm, geom=bm.faces[:5], context='FACES'); bm.to_mesh (o.data); bm.free ()
	before = mc.boundary_edges (o)
	mc.make_watertight (o, 0.02)
	cases.append (("watertight", before > 0 and mc.boundary_edges (o) == 0, (before, mc.boundary_edges (o))))
	for name, ok, got in cases: print ("%s %s: %s" % ("PASS" if ok else "FAIL", name, got))
	return all (ok for _, ok, _ in cases)


try: good = run ()
except Exception: traceback.print_exc (); good = False
print ("RESULT", "OK" if good else "FAILED")
sys.exit (0 if good else 1)
