# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Blender helpers for the DG-V hull (run inside Blender): the scene, materials, meshes from lists,
cutting panels out of a skin, wells behind them, bodies of revolution.

All design numbers are in Orbiter's frame (x right, y up, z forward, metres). Blender's frame is
(x right, y forward, z up): B() converts a point, and the .msh exporter swaps y and z back."""

import math
import numpy as np
import bpy, bmesh
from mathutils import Vector, Matrix

def B (p): return Vector ((p[0], p[2], p[1]))        # Orbiter (x, y, z) -> Blender (x, z, y), and back
def V (p): return Vector (p)

# ---------------------------------------------------------------- scene

def reset_scene ():
	for o in list (bpy.data.objects): bpy.data.objects.remove (o, do_unlink=True)
	for c in list (bpy.data.collections): bpy.data.collections.remove (c)
	for blk in (bpy.data.meshes, bpy.data.materials, bpy.data.curves, bpy.data.cameras, bpy.data.lights):
		for d in list (blk):
			if d.users == 0: blk.remove (d)

def collection (name, parent=None):
	c = bpy.data.collections.get (name)
	if c is None:
		c = bpy.data.collections.new (name)
		(parent or bpy.context.scene.collection).children.link (c)
	return c

GLASS_ALPHA = 0.55     # the panes: tinted, the cabin shows through
# what the Vulkan client is told about the plain materials (Config/GC, dgv_export.export_materials): smoothness, metalness
PBR = {'metal': (0.66, 1.0), 'dark': (0.48, 0.85), 'glass': (0.93, 0.0), 'tyre': (0.22, 0.0), 'seat': (0.3, 0.0), 'cabin': (0.25, 0.0),
       'lamp_land': (0.92, 0.0), 'lamp_dock': (0.92, 0.0), 'lamp_flood': (0.92, 0.0), 'lamp_area': (0.80, 0.0), 'lamp_bay': (0.80, 0.0), 'lamp_well': (0.80, 0.0), 'lamp_cabin': (0.70, 0.0)}
MATS = {  # name: (diffuse rgb, specular, power) - plain greys: this is the grey model
	'skin':  ((0.42, 0.43, 0.45), 0.25, 30.0),
	'tps':   ((0.13, 0.135, 0.15), 0.15, 20.0),
	'panel': ((0.36, 0.37, 0.39), 0.25, 30.0),
	'inner': ((0.27, 0.28, 0.30), 0.10, 10.0),
	'glass': ((0.04, 0.05, 0.07), 0.90, 80.0),
	'metal': ((0.60, 0.61, 0.63), 0.60, 50.0),
	'dark':  ((0.15, 0.145, 0.14), 0.20, 20.0),
	'tyre':  ((0.05, 0.05, 0.05), 0.05, 10.0),
	'rad':   ((0.52, 0.53, 0.54), 0.30, 30.0),
	'blanket': ((0.80, 0.80, 0.78), 0.10, 10.0),          # the docking tunnel's insulation (painted: its own class)
	'tps2':  ((0.19, 0.195, 0.21), 0.15, 20.0),
	# what a break shows: the structure inside the skin
	'struct':  ((0.23, 0.24, 0.26), 0.20, 20.0),
	'tank':    ((0.50, 0.48, 0.42), 0.30, 30.0),
	'reactor': ((0.16, 0.17, 0.20), 0.50, 40.0),
	'shell':   ((0.34, 0.36, 0.37), 0.20, 20.0),
	# the cabin seen through the windows
	'cabin':   ((0.52, 0.53, 0.52), 0.10, 10.0),
	'seat':    ((0.09, 0.10, 0.13), 0.10, 10.0),
}

def material (name):
	m = bpy.data.materials.get (name)
	if m: return m
	rgb, spec, power = MATS[name]
	m = bpy.data.materials.new (name)
	m.use_nodes = True
	bsdf = next (n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
	bsdf.inputs['Base Color'].default_value = (*rgb, 1.0)
	bsdf.inputs['Roughness'].default_value = 0.25 if name == 'glass' else 0.6
	bsdf.inputs['Metallic'].default_value = 0.6 if name == 'metal' else 0.0
	m.diffuse_color = (*rgb, 1.0)
	# (what the .msh exporter writes)
	m["orb_mat_name"] = name
	m["orb_mat_diffuse"] = [*rgb, GLASS_ALPHA if name == 'glass' else 1.0]
	m["orb_mat_ambient"] = [*rgb, 1.0]
	m["orb_mat_specular"] = [spec, spec, spec, 1.0]
	m["orb_mat_power"] = power
	m["orb_mat_emissive"] = [0.0, 0.0, 0.0, 1.0]
	return m

def new_object (name, bm, col, mat='skin', smooth=True, sharp=40.0):
	"""a mesh object from a bmesh (which is freed)"""
	me = bpy.data.meshes.new (name)
	bm.normal_update ()
	bm.to_mesh (me); bm.free ()
	ob = bpy.data.objects.new (name, me)
	col.objects.link (ob)
	if mat: me.materials.append (material (mat))
	shade (ob, smooth, sharp)
	return ob

def shade (ob, smooth=True, sharp=40.0):
	me = ob.data
	me.polygons.foreach_set ('use_smooth', [smooth] * len (me.polygons))
	if smooth and sharp is not None and len (me.edges):
		me.set_sharp_from_angle (angle=math.radians (sharp))
	me.update ()

def mesh_bm (verts, faces):
	"""a bmesh from Orbiter-frame points and index lists"""
	bm = bmesh.new ()
	vs = [bm.verts.new (B (p)) for p in verts]
	for f in faces:
		try: bm.faces.new ([vs[i] for i in f])
		except ValueError: pass
	bm.normal_update ()
	return bm

def bm_of (ob):
	bm = bmesh.new (); bm.from_mesh (ob.data)
	bm.verts.ensure_lookup_table (); bm.faces.ensure_lookup_table (); bm.edges.ensure_lookup_table ()
	return bm

def put (bm, ob):
	bm.normal_update (); bm.to_mesh (ob.data); ob.data.update ()

def applied (ob, name, col, mat=None):
	"""a new object: ob with its modifiers applied"""
	dg = bpy.context.evaluated_depsgraph_get (); dg.update ()
	me = bpy.data.meshes.new_from_object (ob.evaluated_get (dg), depsgraph=dg)
	me.name = name
	nb = bpy.data.objects.new (name, me)
	nb.matrix_world = ob.matrix_world.copy ()
	col.objects.link (nb)
	if mat is not None:
		me.materials.clear (); me.materials.append (material (mat))
	return nb

# ---------------------------------------------------------------- cutting panels out of a skin

def _near (bm, c, R, out=None, mind=0.15):
	fs = []
	R2 = R * R
	for f in bm.faces:
		d = f.calc_center_median () - c
		if d.length_squared > R2: continue
		if out is not None and f.normal.dot (out) < mind: continue
		fs.append (f)
	return fs

def cut_patch (bm, poly, out, reach=1.0, mind=0.15):
	"""cut a convex polygon (Orbiter points, any order around) into the skin, projected along `out`
	(the Orbiter direction the panel faces). Returns the faces inside. `reach`: how far along `out`
	from the polygon's plane the skin may lie."""
	pts = [B (p) for p in poly]
	o = B (out).normalized ()
	c = sum (pts, Vector ()) / len (pts)
	R = max ((p - c).length for p in pts) * 1.25 + 0.05
	planes = []
	for i, p in enumerate (pts):
		q = pts[(i + 1) % len (pts)]
		n = (q - p).cross (o)
		if n.length < 1e-9: continue
		n.normalize ()
		if n.dot (c - p) > 0: n = -n            # (outward of the polygon)
		planes.append ((p, n))
	def frad (f, fc): return max ((v.co - fc).length for v in f.verts)
	pool = {}          # (a dict, not a set: the order must not depend on memory addresses)
	for f in bm.faces:
		fc = f.calc_center_median ()
		d = fc - c
		lat = (d - o * d.dot (o)).length
		if lat > R * 1.6 + 3.0 or abs (d.dot (o)) > reach + R + 3.0: continue
		if lat > R * 1.6 + frad (f, fc): continue
		pool[f] = None
	def cand ():
		r = []
		for f in pool:
			if not f.is_valid: continue
			fc = f.calc_center_median ()
			d = fc - c
			if f.normal.dot (o) < mind: continue
			fr = frad (f, fc)
			if abs (d.dot (o)) > reach + fr: continue
			if (d - o * d.dot (o)).length > R + fr: continue
			r.append (f)
		return r
	for p, n in planes:
		fs = cand ()
		geom = dict.fromkeys (fs)
		for f in fs:
			geom.update (dict.fromkeys (f.edges)); geom.update (dict.fromkeys (f.verts))
		res = bmesh.ops.bisect_plane (bm, geom=list (geom), dist=1e-5, plane_co=p, plane_no=n)
		for g in res['geom_cut']:
			if isinstance (g, bmesh.types.BMVert): pool.update (dict.fromkeys (g.link_faces))
	inside = []
	for f in cand ():
		fc = f.calc_center_median ()
		if abs ((fc - c).dot (o)) <= reach and all ((fc - p).dot (n) < 1e-6 for p, n in planes): inside.append (f)
	return inside

def take (bm, faces, name, col, mat='skin', keep=False):
	"""move faces out of bm into a new object (keep: leave them in bm as well)"""
	nb = bmesh.new ()
	vm = {}
	for f in faces:
		vs = []
		for v in f.verts:
			if v not in vm: vm[v] = nb.verts.new (v.co)
			vs.append (vm[v])
		nf = nb.faces.new (vs)
		nf.smooth = True
	if not keep: bmesh.ops.delete (bm, geom=faces, context='FACES')
	return new_object (name, nb, col, mat)

def boundary_loops (bm):
	"""the open edges of a bmesh as ordered vertex loops"""
	edges = [e for e in bm.edges if e.is_boundary]
	nxt = {}
	for e in edges:
		# (walk with the face's winding, so the loops are consistently ordered)
		l = e.link_loops[0]
		nxt[l.vert] = l.link_loop_next.vert
	loops, seen = [], set ()
	for v0 in list (nxt):
		if v0 in seen: continue
		loop, v = [], v0
		while v not in seen and v in nxt:
			seen.add (v); loop.append (v); v = nxt[v]
		if len (loop) > 2: loops.append (loop)
	return loops

def well (patch, name, col, depth, mat='inner', floor=None, taper=0.0):
	"""the cavity behind a panel: the panel's outline carried inward and closed.
	depth: an Orbiter vector (the walls' direction and length); floor (y, Orbiter): the walls end
	at this height instead."""
	src = bm_of (patch)
	d = B (depth)
	nb = bmesh.new ()
	for loop in boundary_loops (src):
		top = [nb.verts.new (v.co) for v in loop]
		c = sum ((v.co for v in loop), Vector ()) / len (loop)
		bot = []
		for v in loop:
			p = v.co + d
			if floor is not None: p = Vector ((v.co.x, v.co.y, floor))
			if taper: p = p + (c + d - p) * taper
			bot.append (nb.verts.new (p))
		n = len (top)
		for i in range (n):
			j = (i + 1) % n
			# (the patch's loop runs counter-clockwise seen from outside: the walls face the cavity)
			nb.faces.new ((top[i], top[j], bot[j], bot[i]))
		nb.faces.new (bot)
	src.free ()
	return new_object (name, nb, col, mat, smooth=False)

def solidify (ob, t):
	m = ob.modifiers.new ('thick', 'SOLIDIFY')
	m.thickness = t; m.offset = -1.0; m.use_even_offset = True; m.use_rim = True
	return m

def revolve (profile, name, col, mat, origin, n=32, axis=(0, 0, 1)):
	"""a body of revolution about an axis through `origin` (Orbiter frame, default the z axis):
	profile = [(r, z)], from front to back as seen from outside (outward faces)"""
	bm = bmesh.new ()
	ax = Vector (axis).normalized ()
	u = Vector ((1, 0, 0)) if abs (ax.x) < 0.9 else Vector ((0, 1, 0))
	u = (u - ax * u.dot (ax)).normalized (); w = ax.cross (u)
	O = Vector (origin)
	rings = []
	for r, z in profile:
		if r < 1e-6:
			rings.append ([bm.verts.new (B (O + ax * z))])
		else:
			rings.append ([bm.verts.new (B (O + ax * z + (u * math.cos (2 * math.pi * k / n) + w * math.sin (2 * math.pi * k / n)) * r)) for k in range (n)])
	for a, b in zip (rings, rings[1:]):
		for k in range (n):
			k2 = (k + 1) % n
			if len (a) == 1 and len (b) == 1: continue
			if len (a) == 1: f = (a[0], b[k], b[k2])
			elif len (b) == 1: f = (a[k], b[0], a[k2])
			else: f = (a[k], b[k], b[k2], a[k2])
			try: bm.faces.new (f)
			except ValueError: pass
	bmesh.ops.recalc_face_normals (bm, faces=bm.faces)
	return new_object (name, bm, col, mat)

def box (name, col, mat, lo, hi):
	x0, y0, z0 = lo; x1, y1, z1 = hi
	v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
	bm = mesh_bm (v, [(0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)])
	bmesh.ops.recalc_face_normals (bm, faces=bm.faces)
	return new_object (name, bm, col, mat, smooth=False)

def tube (name, col, mat, a, b, r, n=12):
	"""a capped cylinder between two Orbiter points"""
	a = Vector (a); b = Vector (b)
	ax = b - a; L = ax.length
	return revolve ([(0, 0), (r, 0), (r, L), (0, L)], name, col, mat, a, n=n, axis=ax)

def join (obs, name):
	"""join mesh objects into the first (same material)"""
	bm = bmesh.new ()
	for o in obs:
		me = o.data
		tmp = bmesh.new (); tmp.from_mesh (me); tmp.transform (o.matrix_world)
		t = bpy.data.meshes.new ('tmp'); tmp.to_mesh (t); tmp.free ()
		bm.from_mesh (t); bpy.data.meshes.remove (t)
	first = obs[0]
	first.matrix_world = Matrix.Identity (4)
	bm.to_mesh (first.data); bm.free ()
	for o in obs[1:]: bpy.data.objects.remove (o, do_unlink=True)
	first.name = name; first.data.name = name
	shade (first)
	return first

# ---------------------------------------------------------------- more helpers

from mathutils.bvhtree import BVHTree

class Surf:
	"""queries on a skin (Orbiter frame)"""
	def __init__ (self, bm): self.t = BVHTree.FromBMesh (bm)
	def top (self, x, z):
		h = self.t.ray_cast (B ((x, 20.0, z)), Vector ((0, 0, -1)))
		return h[0].z if h[0] is not None else None
	def bottom (self, x, z):
		h = self.t.ray_cast (B ((x, -20.0, z)), Vector ((0, 0, 1)))
		return h[0].z if h[0] is not None else None
	def nearest (self, p):
		loc, n, i, d = self.t.find_nearest (B (p))
		return B (loc), B (n)
	def ray (self, p, d):
		h = self.t.ray_cast (B (p), B (d).normalized ())
		return (B (h[0]), B (h[1])) if h[0] is not None else (None, None)

def centroid (ob):
	"""an object's mean vertex, Orbiter frame"""
	c = Vector ()
	for v in ob.data.vertices: c += v.co
	return B (c / max (1, len (ob.data.vertices)))

def hinge (ob, anim, ref, axis, angle, toward=None, parent=None, rest=0.0, t=None, rng=None):
	"""record a part's hinge (Orbiter frame; the angle turns right-handed about the axis in Orbiter's
	coordinates as written, as in hull.json). toward: the way the part's middle first moves as the
	state goes up; the angle's sign is set to match. rest: the state the part is modelled at."""
	ref = Vector (ref); axis = Vector (axis).normalized ()
	if toward is not None:
		v = axis.cross (centroid (ob) - ref)
		if v.dot (Vector (toward)) < 0: angle = -angle
	ob["dgv_anim"] = anim
	ob["dgv_ref"] = [round (x, 4) for x in ref]
	ob["dgv_axis"] = [round (x, 5) for x in axis]
	ob["dgv_angle"] = float (round (angle, 3))
	ob["dgv_rest"] = float (rest)
	if parent: ob["dgv_parent"] = parent
	if t: ob["dgv_t"] = [float (t[0]), float (t[1])]
	if rng: ob["dgv_range"] = [float (rng[0]), float (rng[1])]
	return ob

def slide (ob, anim, shift, t=None, rest=0.0):
	"""record a part that slides: by `shift` (an Orbiter vector) as the state goes from 0 to 1"""
	ob["dgv_anim"] = anim
	ob["dgv_shift"] = [round (x, 4) for x in shift]
	ob["dgv_rest"] = float (rest)
	if t: ob["dgv_t"] = [float (t[0]), float (t[1])]
	return ob

def same_hinge (ob, src):
	for k in src.keys ():
		if k.startswith ('dgv_'): ob[k] = src[k]

def _hinge_matrix (ob, states):
	s = float (states.get (ob["dgv_anim"], 0.0))
	if "dgv_chain" in ob:          # (a jack or a brace: dgv_kit)
		import dgv_kit
		return dgv_kit.chain_matrix (ob, s)
	if "dgv_t" in ob:
		t0, t1 = ob["dgv_t"]
		s = min (1.0, max (0.0, (s - t0) / (t1 - t0)))
	if "dgv_close" in ob:
		c0, c1 = ob["dgv_close"]
		s -= min (1.0, max (0.0, (float (states.get (ob["dgv_anim"], 0.0)) - c0) / (c1 - c0)))
	if "dgv_shift" in ob:
		return Matrix.Translation (B (ob["dgv_shift"]) * (s - ob["dgv_rest"]))
	a = math.radians (ob["dgv_angle"]) * (s - ob["dgv_rest"])
	O = B (ob["dgv_ref"])
	# (Blender's frame is Orbiter's with y and z swapped: a mirror image, so the angle's sign flips)
	M = Matrix.Translation (O) @ Matrix.Rotation (-a, 4, B (ob["dgv_axis"])) @ Matrix.Translation (-O)
	if "dgv_parent" in ob:
		M = _hinge_matrix (bpy.data.objects[ob["dgv_parent"]], states) @ M
	return M

def pose (states=None):
	"""set every hinged part to the animation states {anim: 0..1} (none: all at 0)"""
	states = states or {}
	for ob in bpy.data.objects:
		if "dgv_anim" in ob: ob.matrix_world = _hinge_matrix (ob, states)
	bpy.context.view_layer.update ()

def mirrored (ob, name, col):
	"""the left-hand copy of a right-hand part (hinge included)"""
	bm = bm_of (ob)
	for v in bm.verts: v.co.x = -v.co.x
	bmesh.ops.reverse_faces (bm, faces=bm.faces)
	me = bpy.data.meshes.new (name); bm.normal_update (); bm.to_mesh (me); bm.free ()
	nb = bpy.data.objects.new (name, me); col.objects.link (nb)
	for g in list (GIVEN):
		if all (_key (v.co) in g for v in ob.data.vertices):
			GIVEN.append ({(-k[0] if k[0] else 0.0, k[1], k[2]): Vector ((-n.x, n.y, n.z)) for k, n in g.items ()}); break
	for m in ob.data.materials: me.materials.append (m)
	for i, p in enumerate (ob.data.polygons): me.polygons[i].use_smooth = p.use_smooth
	shade (nb, any (p.use_smooth for p in ob.data.polygons))
	if "dgv_anim" in ob:
		same_hinge (nb, ob)
		r = list (ob["dgv_ref"]); a = list (ob["dgv_axis"])
		nb["dgv_ref"] = [-r[0], r[1], r[2]]
		nb["dgv_axis"] = [-a[0], a[1], a[2]] if abs (a[0]) < 0.9 else [a[0], -a[1], -a[2]]
		nb["dgv_angle"] = -ob["dgv_angle"] if abs (a[0]) < 0.9 else ob["dgv_angle"]
		if "dgv_parent" in ob: nb["dgv_parent"] = ob["dgv_parent"][:-1] + 'L' if ob["dgv_parent"].endswith ('R') else ob["dgv_parent"].replace ('R_', 'L_').replace ('R1', 'L1')
	return nb

def thicken (ob, t, edge=0.0):
	"""give a skin panel thickness t, inward; edge: the outer rim's chamfer [m]"""
	bm = bm_of (ob)
	outer = {_key (v.co) for v in bm.verts}
	c0 = sum ((f.calc_center_median () for f in bm.faces), Vector ()) / len (bm.faces)
	n0 = sum ((f.normal * f.calc_area () for f in bm.faces), Vector ()).normalized ()
	src = bm.copy ()
	bmesh.ops.solidify (bm, geom=list (bm.faces), thickness=t)
	c1 = sum ((f.calc_center_median () for f in bm.faces), Vector ()) / len (bm.faces)
	if (c1 - c0).dot (n0) > 0:          # (it grew outward: do it the other way)
		bm.free (); bm = src
		bmesh.ops.solidify (bm, geom=list (bm.faces), thickness=-t)
		bmesh.ops.recalc_face_normals (bm, faces=bm.faces)
	else: src.free ()
	if edge > 0:
		bm.normal_update ()
		rim = [e for e in bm.edges if len (e.link_faces) == 2 and e.calc_face_angle (0.0) > math.radians (55) and all (_key (v.co) in outer for v in e.verts)]
		bmesh.ops.bevel (bm, geom=rim, offset=edge, segments=1, profile=0.5, affect='EDGES', clamp_overlap=True)
		bmesh.ops.remove_doubles (bm, verts=bm.verts, dist=1e-5)
	for f in bm.faces: f.smooth = True
	put (bm, ob); bm.free ()
	shade (ob)
	return ob

def split_side (ob, names, col):
	"""an object cut in two at x = 0: (right, left)"""
	out = []
	for s, name in zip ((1, -1), names):
		bm = bm_of (ob)
		bmesh.ops.delete (bm, geom=[f for f in bm.faces if f.calc_center_median ().x * s < 0], context='FACES')
		nb = new_object (name, bm, col, None)
		for m in ob.data.materials: nb.data.materials.append (m)
		out.append (nb)
	bpy.data.objects.remove (ob, do_unlink=True)
	return out

def split_plane (ob, co, no, names, col):
	"""an object cut in two by a plane (Orbiter point and normal): (the part on the normal's side, the other);
	the hinge is copied"""
	out = []
	for s, name in zip ((1, -1), names):
		bm = bm_of (ob)
		geom = list (bm.verts) + list (bm.edges) + list (bm.faces)
		bmesh.ops.bisect_plane (bm, geom=geom, dist=1e-5, plane_co=B (co), plane_no=B (no))
		bmesh.ops.delete (bm, geom=[f for f in bm.faces if (f.calc_center_median () - B (co)).dot (B (no)) * s < 0], context='FACES')
		nb = new_object (name, bm, col, None)
		for m in ob.data.materials: nb.data.materials.append (m)
		for k in ob.keys ():
			if k.startswith ('dgv_'): nb[k] = ob[k]
		out.append (nb)
	bpy.data.objects.remove (ob, do_unlink=True)
	return out

def split_materials (ob, names, col):
	"""one object per material slot (names: slot index -> object name); ob is removed"""
	out = {}
	for i, name in names.items ():
		bm = bm_of (ob)
		bmesh.ops.delete (bm, geom=[f for f in bm.faces if f.material_index != i], context='FACES')
		if not bm.faces: bm.free (); continue
		for f in bm.faces: f.material_index = 0
		nb = new_object (name, bm, col, None)
		nb.data.materials.append (ob.data.materials[i])
		for k in ob.keys ():
			if k.startswith ('dgv_'): nb[k] = ob[k]
		out[i] = nb
	bpy.data.objects.remove (ob, do_unlink=True)
	return out

def rounded_rect (c, u, v, w, h, r, k=3):
	"""a rounded rectangle's points about c in the plane of unit vectors u, v"""
	c = Vector (c); u = Vector (u); v = Vector (v)
	pts = []
	for cx, cy, a0 in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)):
		for i in range (k + 1):
			a = math.radians (a0 + 90 * i / k)
			pts.append (c + u * (cx + r * math.cos (a)) + v * (cy + r * math.sin (a)))
	return pts

def disc (c, u, v, r, k=10):
	c = Vector (c); u = Vector (u); v = Vector (v)
	return [c + (u * math.cos (2 * math.pi * i / k) + v * math.sin (2 * math.pi * i / k)) * r for i in range (k)]

def frame (n, hint=(0, 0, 1)):
	"""unit vectors u, v spanning the plane with normal n (u close to hint)"""
	n = Vector (n).normalized (); h = Vector (hint)
	u = (h - n * h.dot (n)).normalized ()
	return u, n.cross (u)

# ---------------------------------------------------------------- fillets

class Solid:
	"""a closed skin for distance queries (Blender frame): signed distance (< 0 inside) and the smooth normal"""
	def __init__ (self, bm):
		bm.normal_update ()
		self.bm = bm
		bm.faces.ensure_lookup_table ()
		self.t = BVHTree.FromBMesh (bm)
	def near (self, p):
		q, n, i, d = self.t.find_nearest (p)
		f = self.bm.faces[i]
		# the smooth normal at q: the corners' normals weighted by closeness (flat across sharp creases is fine here)
		ws = [1.0 / ((v.co - q).length + 1e-4) for v in f.verts]
		sn = sum ((v.normal * w for v, w in zip (f.verts, ws)), Vector ())
		sn = sn.normalized () if sn.length > 1e-9 and sn.dot (n) > 0.3 else n
		s = d if (p - q).dot (n) >= 0 else -d
		return q, sn, s

def crossings (A, sol, step=0.1):
	"""where the skin of bmesh A passes through the Solid: ordered polylines of points (closed: flag)"""
	sd = {v: sol.near (v.co)[2] for v in A.verts}
	pt = {}
	for e in A.edges:
		a, b = e.verts
		if (sd[a] < 0) == (sd[b] < 0): continue
		lo, hi = (a.co, b.co) if sd[a] < 0 else (b.co, a.co)
		for _ in range (18):
			m = (lo + hi) / 2
			if sol.near (m)[2] < 0: lo = m
			else: hi = m
		pt[e] = (lo + hi) / 2
	link = {}
	for f in A.faces:
		es = [e for e in f.edges if e in pt]
		if len (es) == 2:
			link.setdefault (es[0], []).append (es[1]); link.setdefault (es[1], []).append (es[0])
	lines, seen = [], set ()
	ends = [e for e in sorted (link, key=lambda e: e.index) if len (link[e]) == 1]
	for e0 in ends + sorted (link, key=lambda e: e.index):
		if e0 in seen: continue
		line, e, prev = [], e0, None
		while e is not None and e not in seen:
			seen.add (e); line.append (pt[e])
			nx = [x for x in link[e] if x is not prev and x not in seen]
			prev, e = e, (nx[0] if nx else None)
		closed = len (link[e0]) == 2 and len (line) > 2
		if len (line) > 2: lines.append ((line, closed))
	# resampled at even steps
	out = []
	for line, closed in lines:
		p = line + ([line[0]] if closed else [])
		s = [0.0]
		for a, b in zip (p, p[1:]): s.append (s[-1] + (b - a).length)
		n = max (4, int (round (s[-1] / step)))
		res = []
		j = 0
		for i in range (n + (0 if closed else 1)):
			t = s[-1] * i / n
			while j < len (s) - 2 and s[j + 1] < t: j += 1
			u = (t - s[j]) / max (1e-9, s[j + 1] - s[j])
			res.append (p[j].lerp (p[j + 1], u))
		out.append ((res, closed))
	return out

def fillet (name, col, A, sol, r, mat='skin', seg=5, step=0.1, taper=4, keep=None, square=None, cut=None):
	"""a rolling-ball fillet (radius r) in the corner between the skin of bmesh A and the Solid `sol`, both
	seen from outside: a strip that touches both. keep (p): leave out where it is false. An open line's
	ends run out to nothing, but an end for which square (its point, the point before it) is true keeps
	its full section to the very end and is closed there by a flat face. cut = (normal, offset, back): the
	fillet stops at that plane (kept where p . normal > offset); its section `back` metres before the plane
	is carried straight to it and closed there by a flat face. Returns the object."""
	solA = Solid (A)
	nb = bmesh.new ()
	nrm = []          # (per vertex, in the order they are made)
	for line, closed in crossings (A, sol, step):
		rows = []
		n = len (line)
		flat = [False, False]
		if not closed and square is not None and n >= 3: flat = [bool (square (line[0], line[1])), bool (square (line[-1], line[-2]))]
		for i, p in enumerate (line):
			rr = r
			if not closed:
				dd = min (1e9 if flat[0] else i, 1e9 if flat[1] else n - 1 - i)
				rr = r * math.sin (math.pi / 2 * min (1.0, (dd + 0.35) / taper)) ** 2          # (the ends run out gently)
			if keep is not None and not keep (p): rows.append (None); continue
			q1, n1, _ = solA.near (p); q2, n2, _ = sol.near (p)
			k = n1.dot (n2)
			if k > 0.985 or k < -0.9: rows.append (None); continue        # (tangent, or a knife edge: nothing to fill)
			c = p + (n1 + n2) * (rr / (1.0 + k))
			ok = True
			for _ in range (12):
				q1, m1, d1 = solA.near (c); q2, m2, d2 = sol.near (c)
				if d1 <= 1e-6 or d2 <= 1e-6: ok = False; break
				c = c + (c - q1).normalized () * (rr - d1) * 0.7 + (c - q2).normalized () * (rr - d2) * 0.7
			if not ok or (c - p).length > 6 * rr: rows.append (None); continue
			q1, m1, d1 = solA.near (c); q2, m2, d2 = sol.near (c)
			u1 = (q1 - c).normalized (); u2 = (q2 - c).normalized ()
			ang = u1.angle (u2)
			ax = u1.cross (u2)
			if ax.length < 1e-6: rows.append (None); continue
			ax.normalize ()
			e = 0.12                                                     # (a little past the contact, into the skins)
			row = [c + (Matrix.Rotation (-e + (ang + 2 * e) * j / seg, 3, ax) @ u1) * rr for j in range (seg + 1)]
			rows.append ((row, c, [-(Matrix.Rotation (min (ang, max (0.0, -e + (ang + 2 * e) * j / seg)), 3, ax) @ u1) for j in range (seg + 1)]))
		m = len (rows)
		# (a square end: the section one station in, carried straight to the end)
		ends = []
		for e, (i0, i1) in enumerate (((0, 1), (m - 1, m - 2))):
			if flat[e] and rows[i1] is not None:
				d = line[i0] - line[i1]
				rows[i0] = ([q + d for q in rows[i1][0]], rows[i1][1] + d, rows[i1][2])
				ends.append ((i0, d.normalized (), line[i0]))
		if cut is not None:
			cn, cv0, back = cut
			cn = Vector (cn).normalized ()
			h = [p.dot (cn) - cv0 for p in line]
			for i in range (m):
				if h[i] <= 0: rows[i] = None
			for i in range (m):
				for sg in (1, -1):
					j = i + sg
					if closed: j %= m
					if h[i] <= 0 or j < 0 or j >= m or h[j] > 0: continue
					k = i; steps = 0          # (back to a sound section, clear of the end)
					while steps < m and 0 <= k < m and (rows[k] is None or h[k] < back): k = (k - sg) % m if closed else k - sg; steps += 1
					if steps >= m or not 0 <= k < m or rows[k] is None: continue
					t = k
					while t != i:
						t = (t + sg) % m if closed else t + sg
						d = -cn * (h[k] - (h[t] if t != i else 0.0))
						rows[t] = ([q + d for q in rows[k][0]], rows[k][1] + d, rows[k][2])
					ends.append ((i, -cn, line[k] - cn * h[k]))
		vr = [None if rw is None else [nb.verts.new (q) for q in rw[0]] for rw in rows]
		# (the ball's own normals; past the contact lines, the skins')
		for rw in rows:
			if rw is not None: nrm += rw[2]
		for i in range (m if closed else m - 1):
			a, b = vr[i], vr[(i + 1) % m]
			if a is None or b is None: continue
			c = (rows[i][1] + rows[(i + 1) % m][1]) / 2
			for j in range (seg):
				f = nb.faces.new ((a[j], a[j + 1], b[j + 1], b[j]))
				f.normal_update ()
				if f.normal.dot (c - f.calc_center_median ()) < 0: f.normal_flip ()
		# (the flat faces that close the square ends: their own vertices, a hair off the strip's, facing along the line)
		for i0, d, pc in ends:
			cv = [nb.verts.new (q + d * 0.0004) for q in rows[i0][0]] + [nb.verts.new (pc + d * 0.0004)]
			nrm += [d] * len (cv)
			for j in range (seg):
				f = nb.faces.new ((cv[-1], cv[j], cv[j + 1]))
				f.normal_update ()
				if f.normal.dot (d) < 0: f.normal_flip ()
	ob = new_object (name, nb, col, mat, sharp=None)
	give_normals (ob, nrm)
	return ob

# ---------------------------------------------------------------- normals from the uncut body

class RefSkin:
	"""the body before anything was cut out of it, finely subdivided (the same limit surface as the model's
	skin): where the shading normals of every skin-derived face come from. Cutting panels out of the skin
	leaves n-gons and slivers whose own averaged normals shade blotchily, and a door's rim would shade unlike
	the skin beside it; with the body's normals a closed door shows by its seam alone."""
	def __init__ (self, ob, soft=5.0, hard=12.0):
		me = ob.data
		self.co = [v.co.copy () for v in me.vertices]
		self.vn = [v.normal.copy () for v in me.vertices]
		self.polys = [tuple (p.vertices) for p in me.polygons]
		self.fn = [p.normal.copy () for p in me.polygons]
		self.t = BVHTree.FromPolygons (self.co, self.polys)
		self.soft, self.hard = math.radians (soft), math.radians (hard)
		# how sharp the body is at each of its vertices: the most its faces there turn from its smooth normal.
		# On a full crease that is half the angle between the facets, however fine the body; on a rounded
		# (semi-sharp) crease it is next to nothing at this fineness
		self.dev = [0.0] * len (self.co)
		for pi, vs in enumerate (self.polys):
			for vi in vs:
				if self.vn[vi].length > 1e-9: self.dev[vi] = max (self.dev[vi], self.vn[vi].angle (self.fn[pi]))
	def normal (self, p, q):
		"""(distance to the body, its face's normal, the shading normal) for a face's corner at p; q: a point
		a little into that face (which side of an edge it is on). The shading normal is the body's smooth one
		at p, but on a crease (where that leaves the normal of the body's face at q by more than `soft` ..
		`hard` degrees) it turns into that face's own: a creased edge stays an edge, a crease that fades out
		fades out, and every corner at one point on one side of it gets the same normal."""
		from mathutils.interpolate import poly_3d_calc
		loc, n, i, d = self.t.find_nearest (p)
		w = poly_3d_calc ([self.co[k] for k in self.polys[i]], loc)
		sn = Vector (); dev = 0.0
		for wk, vi in zip (w, self.polys[i]): sn += self.vn[vi] * wk; dev += self.dev[vi] * wk
		fn = self.fn[self.t.find_nearest (q)[2]]
		if sn.length < 1e-9: return d, fn, fn
		sn.normalize ()
		k = min (1.0, max (0.0, (dev - self.soft) / (self.hard - self.soft)))
		k = k * k * (3 - 2 * k)
		return d, fn, (sn * (1 - k) + fn * k).normalized ()

GIVEN = []          # (object name, {rounded vertex position: normal}): normals known by construction (fillets)

def _key (p): return (round (p[0], 4), round (p[1], 4), round (p[2], 4))

def give_normals (ob, normals):
	"""remember the normals of an object's vertices (in order), for custom_normals after it has been joined"""
	GIVEN.append ({_key (v.co): Vector (n) for v, n in zip (ob.data.vertices, normals)})

def custom_normals (col, refs, tol=0.004, agree=0.55):
	"""custom normals for every mesh of the collection: a corner on the body's skin (within tol, its face
	looking the way the body does) takes the body's normal; a corner of a face made with known normals
	(give_normals) takes those; every other corner keeps its own. Returns the corners set."""
	done = 0
	for ob in col.all_objects:
		if ob.type != 'MESH' or ob.get ('dgv_inside') or ob.get ('orb_flag'): continue
		me = ob.data
		cos = [v.co for v in me.vertices]
		out = [(0.0, 0.0, 0.0)] * len (me.loops)
		hit = 0
		for p in me.polygons:
			c = p.center
			given = None
			for g in GIVEN:
				ns = [g.get (_key (cos[vi])) for vi in p.vertices]
				if all (n is not None for n in ns): given = ns; break
			if given is not None:
				if sum (given, Vector ()).dot (p.normal) < 0: given = [-n for n in given]
				for li, n in zip (p.loop_indices, given): out[li] = tuple (n)
				hit += len (given)
				continue
			if not p.use_smooth: continue
			for li, vi in zip (p.loop_indices, p.vertices):
				e = (c - cos[vi]).length          # (5 mm into the face: the right side of a sharp edge)
				q = cos[vi].lerp (c, min (0.9, max (0.03, 0.005 / max (e, 1e-6))))
				for ref in refs:
					d, fn, sn = ref.normal (cos[vi], q)
					if d > tol or fn.dot (p.normal) < agree: continue
					out[li] = tuple (sn); hit += 1
					break
		if hit:
			me.normals_split_custom_set (out)
			me.update ()
			done += hit
	return done

def ringed (poly, n, prof, r=0.028, k=4):
	"""a frame round the flat convex polygon `poly` (Orbiter points, facing n): the section prof [(d outward from the
	polygon's edge, h along n)] carried round it, its corners rounded (radius r at d = 0). Returns a bmesh"""
	P = [Vector (p) for p in poly]; n = Vector (n).normalized (); N = len (P); C = sum (P, Vector ()) / N
	out = []          # (each edge's outward direction)
	for i in range (N):
		e = (P[(i + 1) % N] - P[i]).normalized (); o = e.cross (n)
		out.append (o if o.dot (P[i] - C) > 0 else -o)
	st = []          # (the stations round the corners: centre, direction)
	for i in range (N):
		a, b = out[i - 1], out[i]; c = P[i] - (a + b) * (r / (1.0 + a.dot (b)))
		for j in range (k + 1):
			t = j / k; ang = a.angle (b); w = math.sin (ang)
			st.append ((c, (a * math.sin ((1 - t) * ang) + b * math.sin (t * ang)) / w if w > 1e-6 else a))
	bm = bmesh.new ()
	vs = [[bm.verts.new (B (c + d * max (0.0005, r + q) + n * h)) for q, h in prof] for c, d in st]
	M = len (st)
	for i in range (M):
		a, b = vs[i], vs[(i + 1) % M]
		for j in range (len (prof) - 1): bm.faces.new ((a[j], a[j + 1], b[j + 1], b[j]))
	bm.normal_update ()
	top = max (bm.faces, key=lambda f: abs (B (f.normal).dot (n)) * f.calc_area ())
	if B (top.normal).dot (n) < 0: bmesh.ops.reverse_faces (bm, faces=bm.faces)
	return bm

def inside_polygon (P, r, n):
	"""does r lie inside the convex polygon P (seen along n)"""
	s = [(b - a).cross (r - a).dot (n) for a, b in zip (P, P[1:] + P[:1])]
	return all (x > 1e-6 for x in s) or all (x < -1e-6 for x in s)

class _Pt:
	def __init__ (self, co): self.co = co

def port (patch, name, col, p, n, mat='dark', collar=0.024, proud=0.005, depth=0.13, sides=32):
	"""a thruster port behind a round patch cut out of a skin (centre p, facing n, Orbiter frame): a collar
	standing a little proud of the skin round the hole, a chamfered lip, and the nozzle's cone down to its
	throat. Returns the object (the patch is left alone)."""
	src = bm_of (patch)
	P = B (p); N = B (n).normalized ()
	nb = bmesh.new ()
	for loop in boundary_loops (src):
		# (the collar rounder than the hole it covers: `sides` points on the circle, at the height of the hole's rim there)
		u0 = N.orthogonal ().normalized (); w0 = N.cross (u0); rim = []
		for v in loop: d = v.co - P; rim.append ((math.atan2 (d.dot (w0), d.dot (u0)), d.dot (N), (d - N * d.dot (N)).length))
		ccw = sum (((b[0] - a[0] + math.pi) % (2 * math.pi)) - math.pi for a, b in zip (rim, rim[1:] + rim[:1])) > 0
		rr = max (q[2] for q in rim); rim.sort (); an = [q[0] for q in rim]; hs = [q[1] for q in rim]
		if sides: loop = [_Pt (P + (u0 * math.cos (t) + w0 * math.sin (t)) * rr + N * float (np.interp (t, an, hs, period=2 * math.pi))) for t in [(2 * math.pi * i / sides) * (1 if ccw else -1) for i in range (sides)]]
		def ring (f, dn, grow=0.0):
			"""the loop's points drawn to the axis by factor f, moved dn along the normal (inward: negative), and
			grow [m] outward"""
			out = []
			for v in loop:
				d = v.co - P; h = d.dot (N); r = d - N * h
				out.append (nb.verts.new (P + N * (h + dn) + r * f + r.normalized () * grow))
			return out
		rows = [ring (1.0, -0.012, collar + 0.006), ring (1.0, proud, collar), ring (1.0, proud, 0.004), ring (0.93, -0.004),
		        ring (0.84, -0.03), ring (0.30, -depth), ring (0.12, -depth)]
		m = len (loop)
		for a, b in zip (rows, rows[1:]):
			for i in range (m):
				j = (i + 1) % m
				nb.faces.new ((a[i], a[j], b[j], b[i]))
		nb.faces.new (rows[-1][::-1])
	src.free ()
	nb.normal_update ()
	# (the collar's top looks along n; if not, the loop ran the other way round)
	top = max (nb.faces, key=lambda f: abs (f.normal.dot (N)) * (1 if len (f.verts) == 4 else 0))
	if top.normal.dot (N) < 0: bmesh.ops.reverse_faces (nb, faces=nb.faces)
	return new_object (name, nb, col, mat, smooth=True, sharp=35.0)
