# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Coarse meshes (sent to Direct3D-V3) and detailed versions (rendered for its images)
of Utils/AssetGen test entries, in Blender's background mode:
  blender -b --python Utils/AssetGen/coarse_export.py -- <testset.json> <id|all> <out dir>
Writes <out>/<id>_coarse.glb and <id>_detail.glb (frame: up +z, front towards -y,
origin on the ground at the centre; glTF's +z front after export), and for kit
entries <id>_orig.msh, the kit piece as it ships (built in memory: blender_kit's
main () would rewrite Utils/BaseKit/kit_lights.json and kit_snaps.json)."""

import json, os, random, sys, zlib
import bpy, bmesh
from mathutils import Matrix

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, "..", ".."))
sys.path.insert (0, HERE)
sys.path.insert (0, os.path.join (ROOT, "Utils", "ScatterAssets"))
sys.path.insert (0, os.path.join (ROOT, "Utils", "BaseKit"))
import assetlib as al
import blockouts

COARSE_ROCK_TRIS = 300  # a rough rock: the model adds the rest
COARSE_KIT_SHARE = 1.0  # kit pieces go in as they are (drawn groups)

# Orbiter (x, y up, z front) -> Blender (x, z up, y), then a half turn about z: the front to -y
ORB_TO_WORK = Matrix.Rotation (3.14159265358979, 4, 'Z') @ Matrix (((1, 0, 0, 0), (0, 0, 1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))


def export_glb (obj, path):
	al.select_only (obj)
	bpy.ops.export_scene.gltf (filepath=path, use_selection=True, export_apply=True, export_materials='NONE')


def rock (body, index):
	"""the rocks.py rock body/index: the same random sequence as its run, so the same shape"""
	import rocks
	rocks.BODY = body
	rng = random.Random (zlib.crc32 (body.encode ()))
	for i, (kind, size, tris, tile) in enumerate (rocks.SETS[body][:index + 1]):
		high = rocks.shape (kind, size, rng)
		if kind == "split": high = rocks.split_pieces (high, rng, size)
		if i < index: bpy.data.objects.remove (high); continue
		rocks.settle (high, rocks.BURY[kind])
		low = al.game_mesh (high, COARSE_ROCK_TRIS)
		return low, high


def kit (kitname, asset, orig_path):
	import blender_kit as bk, kitlib as kl
	A = bk.KITS[kitname][asset] ()
	os.makedirs (os.path.dirname (orig_path), exist_ok=True)
	kl.write (A, orig_path)
	bm = bmesh.new ()
	for p in A.parts:
		if p.role == 'proxy': continue
		me = bpy.data.meshes.new ("tmp")
		p.bm.to_mesh (me)
		bm.from_mesh (me)
		bpy.data.meshes.remove (me)
	bmesh.ops.transform (bm, matrix=ORB_TO_WORK, verts=bm.verts)
	bmesh.ops.reverse_faces (bm, faces=bm.faces)  # the axis swap mirrors
	me = bpy.data.meshes.new (asset)
	bm.to_mesh (me)
	bm.free ()
	ob = bpy.data.objects.new (asset, me)
	bpy.context.scene.collection.objects.link (ob)
	return ob, ob


def build (entry, out):
	c = entry["coarse"]
	if "rock" in c: return rock (*c["rock"])
	if "kit" in c: return kit (c["kit"][0], c["kit"][1], os.path.join (out, entry["id"] + "_orig.msh"))
	return blockouts.coarse (c["blockout"]), blockouts.detail (c["blockout"])


def main ():
	args = sys.argv[sys.argv.index ("--") + 1:]
	entries = json.load (open (args[0]))
	which, out = args[1], args[2]
	os.makedirs (out, exist_ok=True)
	for e in entries:
		if which not in ("all", e["id"]): continue
		al.reset ()
		low, high = build (e, out)
		export_glb (low, os.path.join (out, e["id"] + "_coarse.glb"))
		export_glb (high, os.path.join (out, e["id"] + "_detail.glb"))
		print ("COARSE %s: coarse %d, detail %d triangles" % (e["id"], al.tri_count (low), al.tri_count (high)), flush=True)


if __name__ == "__main__":
	main ()
