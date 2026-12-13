# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Sanity checks of a generated mesh before it is baked (Blender): check (obj,
expect_size_m) gives the reasons to reject it, an empty list if it is fine."""

import numpy as np

MIN_ISLAND_SHARE = 0.9  # the largest connected part: at least this share of the faces
MAX_SIZE_FACTOR = 2.0   # the bounding box's largest side: within this factor of the expected size


def _labels (nv, edges):
	"""connected-component label per vertex (min-label propagation with pointer jumping)"""
	lab = np.arange (nv)
	if len (edges) == 0: return lab
	a, b = edges[:, 0], edges[:, 1]
	while True:
		m = np.minimum (lab[a], lab[b])
		new = lab.copy ()
		np.minimum.at (new, a, m)
		np.minimum.at (new, b, m)
		new = new[new]
		while True:
			j = new[new]
			if np.array_equal (j, new): break
			new = j
		if np.array_equal (new, lab): return lab
		lab = new


def island_share (me):
	"""the largest connected part's share of the faces of mesh me"""
	nf = len (me.polygons)
	if nf == 0: return 0.0
	e = np.zeros (len (me.edges) * 2, dtype=np.int64)
	me.edges.foreach_get ("vertices", e)
	lab = _labels (len (me.vertices), e.reshape (-1, 2))
	first = np.zeros (nf, dtype=np.int64)
	me.polygons.foreach_get ("loop_start", first)
	lv = np.zeros (len (me.loops), dtype=np.int64)
	me.loops.foreach_get ("vertex_index", lv)
	_, counts = np.unique (lab[lv[first]], return_counts=True)
	return counts.max () / nf


def check (obj, expect_size_m, islands=True):
	"""islands: reject a fragmented result (off for kit pieces, built of loose parts)"""
	me = obj.data
	if len (me.polygons) == 0: return ["no faces"]
	co = np.zeros (len (me.vertices) * 3)
	me.vertices.foreach_get ("co", co)
	co = co.reshape (-1, 3)
	if not np.isfinite (co).all (): return ["non-finite coordinates"]
	why = []
	share = island_share (me) if islands else 1.0
	if share < MIN_ISLAND_SHARE: why.append ("largest island %d%%" % round (100 * share))
	size = float ((co.max (0) - co.min (0)).max ()) * max (obj.scale)
	f = size / expect_size_m
	if f > MAX_SIZE_FACTOR or f < 1 / MAX_SIZE_FACTOR: why.append ("size %.3gx expected" % f)
	return why


def drop_small_islands (obj, min_share=0.01):
	"""deletes the connected parts with less than min_share of the surface area
	(generated meshes carry floating crumbs: each keeps a few triangles through
	decimation); returns the number of faces removed"""
	import bmesh
	me = obj.data
	nf = len (me.polygons)
	if nf == 0: return 0
	e = np.zeros (len (me.edges) * 2, dtype=np.int64)
	me.edges.foreach_get ("vertices", e)
	lab = _labels (len (me.vertices), e.reshape (-1, 2))
	first = np.zeros (nf, dtype=np.int64)
	me.polygons.foreach_get ("loop_start", first)
	lv = np.zeros (len (me.loops), dtype=np.int64)
	me.loops.foreach_get ("vertex_index", lv)
	face_lab = lab[lv[first]]
	area = np.zeros (nf)
	me.polygons.foreach_get ("area", area)
	ids, inv = np.unique (face_lab, return_inverse=True)
	part_area = np.bincount (inv, weights=area)
	drop = (part_area < min_share * area.sum ())[inv]
	if not drop.any (): return 0
	bm = bmesh.new ()
	bm.from_mesh (me)
	bm.faces.ensure_lookup_table ()
	bmesh.ops.delete (bm, geom=[bm.faces[i] for i in np.nonzero (drop)[0]], context='FACES')
	bm.to_mesh (me)
	bm.free ()
	return int (drop.sum ())


def boundary_edges (obj):
	"""edges with one face (holes)"""
	me = obj.data
	e = np.zeros (len (me.edges) * 2, dtype=np.int64)
	me.edges.foreach_get ("vertices", e)
	lv = np.zeros (len (me.loops), dtype=np.int64)
	le = np.zeros (len (me.loops), dtype=np.int64)
	me.loops.foreach_get ("edge_index", le)
	return int ((np.bincount (le, minlength=len (me.edges)) == 1).sum ())


def make_watertight (obj, voxel):
	"""a closed surface (voxel remesh): Blender's decimation does not collapse
	boundary edges, so a generated surface with holes stops far above its target"""
	import bpy
	m = obj.modifiers.new ("remesh", 'REMESH')
	m.mode = 'VOXEL'
	m.voxel_size = voxel
	for o in bpy.context.selected_objects: o.select_set (False)
	obj.select_set (True)
	bpy.context.view_layer.objects.active = obj
	bpy.ops.object.modifier_apply (modifier=m.name)
