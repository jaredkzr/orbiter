# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Blockouts for Utils/AssetGen test entries without a generator of their own (Blender).
Frame: Blender, metres, up +z, front towards -y (the model's front camera), origin on
the ground at the centre. coarse (name) is the shape sent to the model; detail (name)
is a more detailed version, rendered for the conditioning images."""

import math, os, random, sys, zlib
import bpy, bmesh
from mathutils import Vector
sys.path.insert (0, os.path.join (os.path.dirname (os.path.abspath (__file__)), "..", "ScatterAssets"))
import assetlib as al

SIZES = {"asteroid_small_a": 3.0, "asteroid_small_b": 8.0, "asteroid_large": 1000.0, "rcs_pod": 1.2, "hull_small": 18.0}


def _asteroid (name, size, seed, detail):
	rng = random.Random (seed)
	radii = (size / 2, size / 2 * rng.uniform (0.55, 0.8), size / 2 * rng.uniform (0.45, 0.7))
	obj = al.fractured_blob (name, radii, al.random_cuts (rng, radii, rng.randint (5, 9), (-0.9, 0.9), (0.6, 0.9)), rng)
	al.remesh (obj, size / (120 if detail else 30))
	al.displace (obj, 'CLOUDS', size * 0.3, 0.06 * size, seed + 1, noise_depth=2)
	if detail:
		al.displace (obj, 'VORONOI', size * 0.08, -0.03 * size, seed + 2)
		al.displace (obj, 'CLOUDS', size * 0.02, 0.006 * size, seed + 3, noise_depth=2)
	return obj


def _box (bm, size, pos):
	r = bmesh.ops.create_cube (bm, size=1.0)
	bmesh.ops.scale (bm, vec=size, verts=r["verts"])
	bmesh.ops.translate (bm, vec=pos, verts=r["verts"])


def _cone (bm, r1, r2, h, pos, axis):
	r = bmesh.ops.create_cone (bm, cap_ends=True, segments=16, radius1=r1, radius2=r2, depth=h)
	rot = Vector ((0, 0, 1)).rotation_difference (Vector (axis)).to_matrix ()
	bmesh.ops.rotate (bm, matrix=rot, verts=r["verts"])
	bmesh.ops.translate (bm, vec=pos, verts=r["verts"])


def _greebles (bm, rng, n, box_lo, box_hi, scale):
	"""small boxes on the faces of the box (lo, hi): panels and fittings"""
	for _ in range (n):
		ax = rng.randrange (3)
		side = rng.choice ((0, 1))
		p = [rng.uniform (box_lo[i], box_hi[i]) for i in range (3)]
		p[ax] = box_hi[ax] if side else box_lo[ax]
		s = [scale * rng.uniform (0.3, 1.0) for _ in range (3)]
		s[ax] = scale * 0.15
		_box (bm, s, p)


def _object (name, bm):
	me = bpy.data.meshes.new (name)
	bm.to_mesh (me)
	bm.free ()
	ob = bpy.data.objects.new (name, me)
	bpy.context.scene.collection.objects.link (ob)
	return ob


def _rcs_pod (detail):
	bm = bmesh.new ()
	_box (bm, (1.2, 0.8, 0.6), (0, 0, 0.3))
	for d in ((1, 0, 0), (-1, 0, 0), (0, -1, 0), (0, 0, 1)):  # four thrusters
		c = Vector ((0.6 * d[0], 0.4 * d[1], 0.3 + 0.3 * d[2]))
		_cone (bm, 0.06, 0.12, 0.18, c + 0.09 * Vector (d), d)
	if detail: _greebles (bm, random.Random (11), 40, (-0.6, -0.4, 0.0), (0.6, 0.4, 0.6), 0.12)
	return _object ("rcs_pod", bm)


def _hull_small (detail):
	"""an 18 m spaceplane blockout: fuselage, delta wings, fin"""
	bm = bmesh.new ()
	r = bmesh.ops.create_uvsphere (bm, u_segments=24, v_segments=12, radius=1.0)
	bmesh.ops.scale (bm, vec=(1.6, 9.0, 1.3), verts=r["verts"])  # long axis y, nose to -y (front)
	bmesh.ops.translate (bm, vec=(0, 0, 1.6), verts=r["verts"])
	for s in (1, -1):  # wings: a thin wedge
		wv = [bm.verts.new (v) for v in ((s * 1.2, -2.0, 1.2), (s * 7.0, 4.5, 1.0), (s * 6.0, 6.5, 1.0), (s * 1.2, 6.5, 1.3))]
		top = [bm.verts.new ((v.co.x, v.co.y, v.co.z + 0.25)) for v in wv]
		bm.faces.new (wv if s < 0 else wv[::-1])
		bm.faces.new (top[::-1] if s < 0 else top)
		for i in range (4):
			q = (wv[i], wv[(i + 1) % 4], top[(i + 1) % 4], top[i])
			bm.faces.new (q if s > 0 else q[::-1])
	fv = [bm.verts.new (v) for v in ((-0.1, 3.5, 2.6), (-0.1, 8.0, 2.6), (-0.1, 8.5, 5.5), (-0.1, 7.0, 5.5))]
	fo = [bm.verts.new ((v.co.x + 0.2, v.co.y, v.co.z)) for v in fv]
	bm.faces.new (fv[::-1]); bm.faces.new (fo)
	for i in range (4): bm.faces.new ((fv[i], fv[(i + 1) % 4], fo[(i + 1) % 4], fo[i]))
	if detail:
		rng = random.Random (12)
		_greebles (bm, rng, 120, (-1.4, -6.0, 0.5), (1.4, 7.5, 2.8), 0.5)
		for s in (1, -1): _cone (bm, 0.45, 0.6, 0.9, Vector ((s * 0.7, 9.2, 1.6)), (0, 1, 0))  # engines
	ob = _object ("hull_small", bm)
	bmesh_ob = ob
	m = ob.modifiers.new ("weld", 'WELD'); m.merge_threshold = 0.001
	al.apply_modifiers (ob)
	return bmesh_ob


def coarse (name):
	if name.startswith ("asteroid"): return _decimated (_asteroid (name, SIZES[name], zlib.crc32 (name.encode ()) & 0xffff, False), 600 if "small" in name else 2000)
	if name == "rcs_pod": return _rcs_pod (False)
	if name == "hull_small": return _hull_small (False)
	raise KeyError (name)


def detail (name):
	if name.startswith ("asteroid"): return _asteroid (name, SIZES[name], zlib.crc32 (name.encode ()) & 0xffff, True)
	if name == "rcs_pod": return _rcs_pod (True)
	if name == "hull_small": return _hull_small (True)
	raise KeyError (name)


def _decimated (obj, tris):
	low = al.game_mesh (obj, tris)
	bpy.data.objects.remove (obj)
	return low
