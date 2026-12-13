# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""A Direct3D-V3 result baked to a game mesh (Blender, background mode):
  blender -b --python Utils/AssetGen/bake_game.py -- <testset.json> <id> <high.glb> <out dir>
      [--mode rock|hero|kit] [--coarse <id>_coarse.glb] [--orig <id>_orig.msh] [--baked]
Writes <out>/<id>_s<seed>/: the .msh file(s), textures and bake.json (ok, reasons,
triangles, time). A mesh that fails meshcheck writes only bake.json (ok false).
rock: three levels of detail at the triangle tiers of the rock it replaces, colour
from rocks.py's material of the body, 1024 textures (colour x AO BC1, normals BC5).
hero: one level, 2048 textures, flat grey colour x AO. kit: see bake_kit ()."""

import json, math, os, re, sys, time
import bpy
import numpy as np

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, "..", ".."))
sys.path.insert (0, HERE)
sys.path.insert (0, os.path.join (ROOT, "Utils", "ScatterAssets"))
import assetlib as al
import meshcheck

CHECK_TRIS = 300000  # the high mesh is decimated to this for the checks and as the source of the low one
CRUMB_SHARE = 0.01  # rock and hero: loose parts under this share of the area are dropped (kit pieces have real loose parts)
WATERTIGHT_VOXELS = 300  # rock and hero: the working copy remeshed at the size / this before decimation
TEX = {"rock": 1024, "hero": 2048, "kit": 2048}


def import_joined (path):
	before = set (bpy.data.objects)
	bpy.ops.import_scene.gltf (filepath=path)
	obs = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
	if not obs: return None
	for o in bpy.context.selected_objects: o.select_set (False)
	for o in obs: o.select_set (True)
	bpy.context.view_layer.objects.active = obs[0]
	if len (obs) > 1: bpy.ops.object.join ()
	o = bpy.context.view_layer.objects.active
	bpy.ops.object.transform_apply (location=True, rotation=True, scale=True)
	return o


def bounds_size (o):
	co = np.zeros (len (o.data.vertices) * 3)
	o.data.vertices.foreach_get ("co", co)
	co = co.reshape (-1, 3)
	return float ((co.max (0) - co.min (0)).max ()) if len (co) else 0.0


def decimated_copy (o, tris):
	al.select_only (o)
	bpy.ops.object.duplicate ()
	d = bpy.context.active_object
	n = al.tri_count (d)
	if n > tris:
		m = d.modifiers.new ("dec", 'DECIMATE')
		m.ratio = tris / n
		m.use_collapse_triangulate = True
		al.apply_modifiers (d)
	return d


def rock_material (entry):
	import rocks
	if "rock" in entry["coarse"]:
		body, index = entry["coarse"]["rock"]
		kind = rocks.SETS[body][index][0]
	else:
		body, kind = entry["target"].get ("body", "Moon"), "block"
	rocks.BODY = body
	return rocks.material_for (kind)


def grey_material ():
	m = bpy.data.materials.new ("grey")
	m.use_nodes = True
	m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.45, 0.45, 0.45, 1)
	return m


def bake_maps (high, low, size, extrusion):
	col = al.bake_image ("col", size, True)
	nrm = al.bake_image ("nrm", size, False)
	ao = al.bake_image ("ao", size, False)
	ao.generated_color = (1, 1, 1, 1)
	al.bake_target_material (low, col)
	al.bake ([(high, low)], col, 'DIFFUSE', extrusion, 1)
	al.bake ([(high, low)], nrm, 'NORMAL', extrusion, 1)
	al.bake ([(high, low)], ao, 'AO', extrusion, 32)
	c = al.pixels (col)
	a = al.pixels (ao)[..., :1]
	c[..., :3] = al.to_srgb (c[..., :3] * (0.35 + 0.65 * a))
	return c, al.pixels (nrm)


def bake_rock_or_hero (entry, mode, high, src, d, stem, size_m):
	tris = entry["target"]["tris"]
	tris = tris if isinstance (tris, list) else [tris]
	high.data.materials.clear ()
	high.data.materials.append (rock_material (entry) if mode == "rock" else grey_material ())
	low = al.game_mesh (src, tris[0], 30.0 if mode == "rock" else 35.0)
	al.unwrap (low, (0.0, 0.0, 1.0))
	size = TEX[mode]
	col, nrm = bake_maps (high, low, size, 0.03 * size_m)
	texdir = "Scatter\\Gen" if mode == "rock" else "AssetGen"
	al.write_dds (os.path.join (d, stem + ".dds"), col, 'DXT1')
	al.write_dds (os.path.join (d, stem + "_norm.dds"), nrm, 'BC5U')
	lods = [low] + ([al.lod (low, tris[1] / tris[0], 1), al.lod (low, tris[2] / tris[0], 2)] if len (tris) == 3 else [])
	counts = []
	for k, o in enumerate (lods):
		name = "%s_lod%d.msh" % (stem, k) if len (lods) > 1 else stem + ".msh"
		counts.append (al.write_msh (os.path.join (d, name), o, "%s\\%s.dds" % (texdir, stem))[1])
	xs = [v.co for v in low.data.vertices]
	return {"tris": counts, "radius": max (math.hypot (c.x, c.y) for c in xs), "height": max (c.z for c in xs)}


def main ():
	a = sys.argv[sys.argv.index ("--") + 1:]
	entries = {e["id"]: e for e in json.load (open (a[0]))}
	eid, high_path, out = a[1], a[2], a[3]
	opt = lambda k, dflt=None: a[a.index (k) + 1] if k in a else dflt
	entry = entries[eid]
	mode = opt ("--mode", {"scatter": "rock", "hero": "hero", "kit": "kit"}[entry["area"]])
	seed = re.search (r"_s(\d+)", os.path.basename (high_path))
	stem = "%s_s%s" % (eid, seed.group (1) if seed else "0")
	d = os.path.join (out, stem)
	os.makedirs (d, exist_ok=True)
	t0 = time.time ()
	result = {"id": eid, "high": os.path.abspath (high_path), "mode": mode, "ok": False, "reasons": [], "tris": []}
	al.reset ()
	coarse = import_joined (opt ("--coarse", os.path.join (os.path.dirname (high_path), "..", "coarse", eid + "_coarse.glb")))
	expect = bounds_size (coarse) if coarse else 1.0
	if coarse: bpy.data.objects.remove (coarse)
	high = import_joined (high_path)
	if high is None: result["reasons"] = ["no faces"]
	else:
		src = decimated_copy (high, CHECK_TRIS)
		if mode != "kit": result["dropped_faces"] = meshcheck.drop_small_islands (src, CRUMB_SHARE)
		result["reasons"] = meshcheck.check (src, expect, islands=mode != "kit")
		if mode != "kit" and not result["reasons"]:
			result["holes"] = meshcheck.boundary_edges (src)
			if result["holes"]: meshcheck.make_watertight (src, expect / WATERTIGHT_VOXELS)
		result["high_tris"] = al.tri_count (high)
	if not result["reasons"]:
		if mode == "kit":
			import bake_kit
			result.update (bake_kit.bake (entry, high, src, d, opt ("--orig"), "--baked" in a))
		else:
			result.update (bake_rock_or_hero (entry, mode, high, src, d, stem, expect))
		result["ok"] = True
	result["time_s"] = round (time.time () - t0, 1)
	json.dump (result, open (os.path.join (d, "bake.json"), "w"), indent=1)
	print ("BAKE %s: %s" % (stem, "ok %s" % result["tris"] if result["ok"] else "rejected: " + ", ".join (result["reasons"])), flush=True)


if __name__ == "__main__":
	main ()
