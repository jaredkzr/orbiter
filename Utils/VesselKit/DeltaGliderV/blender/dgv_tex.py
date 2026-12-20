# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DG-V's texture atlases (run inside Blender, after dgv_build.build ()).

    import dgv_tex
    dgv_tex.unwrap ()                 texture coordinates for every painted group (done by build ())
    dgv_tex.bake ('<work dir>')       per texel: its place on the ship, its normal, its surface class
    (then, outside Blender)           dgv_paint.py <work dir> <Textures dir>   paints and writes the DDS files
    dgv_tex.preview ('<work dir>')    shows the painted PNGs on the model in Blender

The painter draws by rules in the ship's own coordinates (a tile seam every 0.3 m, a panel line where a
frame stands), so the charts need no care: each painted group is cut into islands of faces that look the
same way (one of the six axis directions) and each island is laid flat along that axis, at one scale.
Two atlases: `top` (the white upper skin, group Hull) and `low` (everything else that is painted)."""

import math, os
import bpy, bmesh
import numpy as np
from mathutils import Vector
import dgv_lib as L
from dgv_lib import B

COLLECTION = 'DGV'
# surface classes (the grey model's materials): what the painter starts from
CLASS = {'skin': 1, 'tps': 2, 'panel': 3, 'tps2': 4, 'rad': 5, 'inner': 6}
ATLAS = {'top': dict (size=4096, tex='DeltaGliderV/dgvb_top.dds'), 'low': dict (size=4096, tex='DeltaGliderV/dgvb_low.dds')}
DENSITY = {'inner': 0.55}          # texel density relative to the atlas's (the wells need less)
PAD = 3                            # texels around each island
DIRS = [Vector (d) for d in ((0, 1, 0), (0, -1, 0), (1, 0, 0), (-1, 0, 0), (0, 0, 1), (0, 0, -1))]   # Orbiter axes

def atlas_of (ob): return 'top' if ob.name == 'Hull' else 'low'

def _flat (p, d):
	"""an Orbiter point laid flat for direction d: (u, v) in metres"""
	if d < 2: return (p.x, p.z)
	if d < 4: return (p.z, p.y)
	return (p.x, p.y)

def painted (col=None):
	col = col or bpy.data.collections[COLLECTION]
	obs = [o for o in col.all_objects if o.type == 'MESH' and o.get ('dgv_class')]
	return sorted (obs, key=lambda o: o.name)

def _islands (bm):
	"""faces grouped into islands that look the same way: [(direction, [faces])]"""
	fd = {}
	for f in bm.faces:
		n = B (f.normal)
		fd[f] = max (range (6), key=lambda k: n.dot (DIRS[k]))
	seen = set (); out = []
	for f in bm.faces:
		if f in seen: continue
		d = fd[f]; stack = [f]; seen.add (f); isl = []
		while stack:
			g = stack.pop (); isl.append (g)
			for e in g.edges:
				for h in e.link_faces:
					if h not in seen and fd[h] == d: seen.add (h); stack.append (h)
		out.append ((d, isl))
	return out

class _Packer:
	"""rectangles into a square, each at the free place that leaves the least room over on its short side"""
	def __init__ (self, size): self.free = [(0, 0, size, size)]
	def place (self, w, h):
		best = None
		for i, (x, y, fw, fh) in enumerate (self.free):
			if w <= fw and h <= fh:
				s = (min (fw - w, fh - h), y, x)
				if best is None or s < best[0]: best = (s, i)
		if best is None: return None
		x, y, fw, fh = self.free.pop (best[1])
		# (split what is left along the shorter cut)
		if fw - w > fh - h:
			self.free += [(x + w, y, fw - w, fh), (x, y + h, w, fh - h)]
		else:
			self.free += [(x, y + h, fw, fh - h), (x + w, y, fw - w, h)]
		return x, y

def unwrap (col=None):
	"""texture coordinates for the painted groups, and their textured materials. Returns {atlas: texels per metre}"""
	col = col or bpy.data.collections[COLLECTION]
	for o in col.all_objects:
		if o.type != 'MESH': continue
		name = o.data.materials[0].name if o.data.materials else ''
		if name in CLASS and not o.get ('dgv_inside'): o["dgv_class"] = CLASS[name]; o["dgv_mat"] = name
	items = {k: [] for k in ATLAS}          # atlas: [(ob, direction, faces, lo, w, h, density)]
	bms = {}
	for o in painted (col):
		bm = bms[o.name] = L.bm_of (o)
		bm.faces.ensure_lookup_table ()
		for d, faces in _islands (bm):
			pts = [_flat (B (v.co), d) for f in faces for v in f.verts]
			lo = (min (p[0] for p in pts), min (p[1] for p in pts)); hi = (max (p[0] for p in pts), max (p[1] for p in pts))
			items[atlas_of (o)].append ((o, d, [f.index for f in faces], lo, hi[0] - lo[0], hi[1] - lo[1], DENSITY.get (o["dgv_mat"], 1.0)))
	ppm_of = {}
	place = {}
	for key, its in items.items ():
		size = ATLAS[key]['size']
		its.sort (key=lambda it: (-max (it[4], it[5]) * it[6], it[0].name, it[1], it[2][0]))
		ppm = 260.0
		while True:
			pk = _Packer (size); ok = True; got = []
			for it in its:
				s = ppm * it[6]
				w = int (math.ceil (it[4] * s)) + 2 * PAD; h = int (math.ceil (it[5] * s)) + 2 * PAD
				xy = pk.place (w, h)
				if xy is None: ok = False; break
				got.append (xy)
			if ok: break
			ppm *= 0.97
		ppm_of[key] = round (ppm, 1)
		for it, xy in zip (its, got): place[(it[0].name, it[1], it[2][0])] = (xy, ppm * it[6], it)
	for (name, d, _), ((x0, y0), s, it) in place.items ():
		bm = bms[name]
		uv = bm.loops.layers.uv.verify ()
		size = ATLAS[atlas_of (it[0])]['size']
		for fi in it[2]:
			for lp in bm.faces[fi].loops:
				u, v = _flat (B (lp.vert.co), d)
				px = x0 + PAD + (u - it[3][0]) * s; py = y0 + PAD + (v - it[3][1]) * s          # (py: rows from the top)
				lp[uv].uv = (px / size, 1.0 - py / size)
	for o in painted (col):
		bm = bms[o.name]; L.put (bm, o); bm.free ()
		o.data.materials.clear (); o.data.materials.append (tex_material (atlas_of (o)))
	return ppm_of

def tex_material (key):
	name = 'tex_' + key
	m = bpy.data.materials.get (name)
	if m: return m
	m = bpy.data.materials.new (name)
	m.use_nodes = True
	bsdf = next (n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
	bsdf.inputs['Base Color'].default_value = (0.6, 0.6, 0.6, 1.0)
	bsdf.inputs['Roughness'].default_value = 0.55
	m.diffuse_color = (0.6, 0.6, 0.6, 1.0)
	m["orb_mat_name"] = name
	m["orb_mat_diffuse"] = [1.0, 1.0, 1.0, 1.0]
	m["orb_mat_ambient"] = [1.0, 1.0, 1.0, 1.0]
	m["orb_mat_specular"] = [0.18, 0.18, 0.18, 1.0]
	m["orb_mat_power"] = 25.0
	m["orb_mat_emissive"] = [0.0, 0.0, 0.0, 1.0]
	m["orb_tex"] = ATLAS[key]['tex']
	return m

def bake (out, col=None):
	"""<out>/atlas_<key>.npz: per texel pos (Orbiter, as modelled), nrm, cls (0: empty), grp (index into names)"""
	col = col or bpy.data.collections[COLLECTION]
	L.pose ({'gear': 1})
	os.makedirs (out, exist_ok=True)
	obs = painted (col)
	res = {}
	for key, A in ATLAS.items ():
		size = A['size']
		pos = np.zeros ((size, size, 3), np.float32); nrm = np.zeros ((size, size, 3), np.float32)
		cls = np.zeros ((size, size), np.uint8); grp = np.zeros ((size, size), np.uint8)
		names = []
		for o in obs:
			if atlas_of (o) != key: continue
			names.append (o.name)
			me = o.data; me.calc_loop_triangles ()
			uvl = me.uv_layers.active.data
			c = int (o["dgv_class"])
			for t in me.loop_triangles:
				P = np.array ([B (me.vertices[v].co) for v in t.vertices], np.float64)
				T = np.array ([(uvl[l].uv[0] * size, (1.0 - uvl[l].uv[1]) * size) for l in t.loops], np.float64)
				n = B (t.normal)
				x0 = max (0, int (math.floor (T[:, 0].min () - 1.5))); x1 = min (size, int (math.ceil (T[:, 0].max () + 1.5)))
				y0 = max (0, int (math.floor (T[:, 1].min () - 1.5))); y1 = min (size, int (math.ceil (T[:, 1].max () + 1.5)))
				if x1 <= x0 or y1 <= y0: continue
				a = (T[1, 0] - T[0, 0]) * (T[2, 1] - T[0, 1]) - (T[1, 1] - T[0, 1]) * (T[2, 0] - T[0, 0])
				if abs (a) < 1e-9: continue
				xs = np.arange (x0, x1) + 0.5; ys = np.arange (y0, y1) + 0.5
				X, Y = np.meshgrid (xs, ys)
				w1 = ((X - T[0, 0]) * (T[2, 1] - T[0, 1]) - (Y - T[0, 1]) * (T[2, 0] - T[0, 0])) / a
				w2 = ((T[1, 0] - T[0, 0]) * (Y - T[0, 1]) - (T[1, 1] - T[0, 1]) * (X - T[0, 0])) / a
				w0 = 1.0 - w1 - w2
				# (a texel's margin: about one texel outside each edge, so the charts' rims are covered)
				h = abs (a) / max (np.linalg.norm (T[1] - T[0]), np.linalg.norm (T[2] - T[1]), np.linalg.norm (T[0] - T[2]), 1e-9)
				m = -1.2 / max (h, 1e-6)
				inside = (w0 >= m) & (w1 >= m) & (w2 >= m)
				strict = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
				sub_c = cls[y0:y1, x0:x1]
				put = strict | (inside & (sub_c == 0))          # (the margin never overwrites a texel that is someone's own)
				if not put.any (): continue
				pp = w0[..., None] * P[0] + w1[..., None] * P[1] + w2[..., None] * P[2]
				pos[y0:y1, x0:x1][put] = pp[put]
				nrm[y0:y1, x0:x1][put] = (n.x, n.y, n.z)
				sub_c[put] = c
				grp[y0:y1, x0:x1][put] = len (names)
		np.savez_compressed (os.path.join (out, 'atlas_%s.npz' % key), pos=pos, nrm=nrm, cls=cls, grp=grp, names=np.array (names))
		res[key] = round (float ((cls > 0).mean ()), 3)
	return res

def preview (work):
	"""the painted PNGs (dgv_paint.py) on the textured materials, for Blender's own views"""
	for key in ATLAS:
		path = os.path.join (work, 'dgvb_%s.png' % key)
		if not os.path.exists (path): continue
		m = tex_material (key)
		nt = m.node_tree
		node = next ((n for n in nt.nodes if n.type == 'TEX_IMAGE'), None) or nt.nodes.new ('ShaderNodeTexImage')
		old = bpy.data.images.get (os.path.basename (path))
		if old: bpy.data.images.remove (old)
		node.image = bpy.data.images.load (path)
		bsdf = next (n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED')
		nt.links.new (node.outputs['Color'], bsdf.inputs['Base Color'])
