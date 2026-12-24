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
CLASS = {'skin': 1, 'tps': 2, 'panel': 3, 'tps2': 4, 'rad': 5, 'inner': 6, 'blanket': 7}
ATLAS = {'top': dict (size=4096, tex='DeltaGliderV/dgvb_top.dds'), 'low': dict (size=4096, tex='DeltaGliderV/dgvb_low.dds')}
DENSITY = {'inner': 0.55}          # texel density relative to the atlas's (the wells need less)
FIN_DENSITY = 1.1
PATCH_DENSITY = 5.0                # the panel under the fins' registration (dgv_build.fin_plates): faces whose layer `fine` is 1
                                   # (2 and more: that many times the atlas's density: placards, the panes' frames)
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
	fine = bm.faces.layers.int.get ('fine')          # (a patch with texels of its own: the registration)
	if fine:
		for f in bm.faces:
			if f[fine]: fd[f] += 10 * f[fine]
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

CELL = 8            # texels: the packing grid
SRC = 0.02          # metres: the islands' outlines are kept at this grain

def _outline (tris, w, h):
	"""an island's shape on a grid of SRC metres: [rows (v), columns (u)], true where a triangle lies
	(tris: (n, 3, 2) flat coordinates from the island's low corner)"""
	W = int (math.ceil (w / SRC)) + 1; H = int (math.ceil (h / SRC)) + 1
	m = np.zeros ((H, W), bool)
	T = tris / SRC
	lo = np.floor (T.min (axis=1)).astype (int); hi = np.floor (T.max (axis=1)).astype (int)
	small = ((hi - lo).max (axis=1) <= 1)
	for (x0, y0), (x1, y1) in zip (lo[small], hi[small]): m[y0:y1 + 1, x0:x1 + 1] = True
	for t, (x0, y0), (x1, y1) in zip (T[~small], lo[~small], hi[~small]):
		xs = np.arange (x0, x1 + 1) + 0.5; ys = np.arange (y0, y1 + 1) + 0.5
		X, Y = np.meshgrid (xs, ys)
		ins = np.ones (X.shape, bool)
		a2 = (t[1, 0] - t[0, 0]) * (t[2, 1] - t[0, 1]) - (t[1, 1] - t[0, 1]) * (t[2, 0] - t[0, 0])
		sg = 1.0 if a2 >= 0 else -1.0
		for i in range (3):
			p, q = t[i], t[(i + 1) % 3]
			e = q - p; ln = max (1e-9, math.hypot (e[0], e[1]))
			ins &= ((e[0] * (Y - p[1]) - e[1] * (X - p[0])) * sg / ln) > -0.75          # (and the cells its edges touch)
		m[y0:y1 + 1, x0:x1 + 1] |= ins
	return m

def _cells (sat, s):
	"""the outline at s texels a metre on the packing grid: a cell is taken if the island, with PAD texels
	round it, reaches into it (the island's low corner PAD texels into the first cell)"""
	H, W = sat.shape[0] - 1, sat.shape[1] - 1
	def rng (n_src):
		n = int (math.ceil (((n_src - 1) * SRC * s + 2 * PAD) / CELL)) or 1
		j = np.arange (n)
		a = np.clip (np.floor ((j * CELL - 2 * PAD) / s / SRC).astype (int), 0, n_src)
		b = np.clip (np.ceil ((j + 1) * CELL / s / SRC).astype (int) + 1, 0, n_src)
		return a, np.maximum (b, a + 1).clip (0, n_src)
	r0, r1 = rng (H); c0, c1 = rng (W)
	cnt = sat[np.ix_ (r1, c1)] - sat[np.ix_ (r0, c1)] - sat[np.ix_ (r1, c0)] + sat[np.ix_ (r0, c0)]
	return cnt > 0

def _nest (sats, dens, ppm, size):
	"""place every island (in order) at the lowest, then leftmost free place of the packing grid, its
	outline nested among the others'. Returns the places [(x, y) texels], or None if one does not fit."""
	N = size // CELL
	occ = np.zeros ((N, N), np.float32)
	out = []
	for sat, k in zip (sats, dens):
		M = _cells (sat, ppm * k)
		h, w = M.shape
		if h > N or w > N: return None
		if M.all () or h * w <= 16:          # (a box: by sums)
			S = np.zeros ((N + 1, N + 1), np.float32); S[1:, 1:] = occ.cumsum (0).cumsum (1)
			corr = S[h:, w:] - S[:-h, w:] - S[h:, :-w] + S[:-h, :-w]
			M = np.ones ((h, w), bool)
		else:
			K = np.zeros ((N, N), np.float32); K[:h, :w] = M
			corr = np.fft.irfft2 (np.fft.rfft2 (occ) * np.conj (np.fft.rfft2 (K)), s=(N, N))[:N - h + 1, :N - w + 1]
		free = corr < 0.5
		if not free.any (): return None
		i = int (np.argmax (free)); y, x = divmod (i, free.shape[1])
		occ[y:y + h, x:x + w] = np.maximum (occ[y:y + h, x:x + w], M)
		out.append ((x * CELL, y * CELL))
	return out

def unwrap (col=None):
	"""texture coordinates for the painted groups, and their textured materials. Returns {atlas: texels per metre}"""
	import hashlib, json
	col = col or bpy.data.collections[COLLECTION]
	for o in col.all_objects:
		if o.type != 'MESH': continue
		name = o.data.materials[0].name if o.data.materials else ''
		if name in CLASS and not o.get ('dgv_inside'): o["dgv_class"] = CLASS[name]; o["dgv_mat"] = name
	items = {k: [] for k in ATLAS}          # atlas: [(ob, direction, faces, lo, w, h, density, outline)]
	bms = {}
	for o in painted (col):
		bm = bms[o.name] = L.bm_of (o)
		bm.faces.ensure_lookup_table ()
		ft = {}
		for lt in bm.calc_loop_triangles (): ft.setdefault (lt[0].face.index, []).append ([l.vert.co for l in lt])
		for d, faces in _islands (bm):
			patch = d // 10; d %= 10
			pts = [_flat (B (v.co), d) for f in faces for v in f.verts]
			lo = (min (p[0] for p in pts), min (p[1] for p in pts)); hi = (max (p[0] for p in pts), max (p[1] for p in pts))
			tris = np.array ([[_flat (B (c), d) for c in t] for f in faces for t in ft.get (f.index, [])], np.float64).reshape (-1, 3, 2) - np.array (lo)
			m = _outline (tris, hi[0] - lo[0], hi[1] - lo[1])
			sat = np.zeros ((m.shape[0] + 1, m.shape[1] + 1), np.int32); sat[1:, 1:] = m.cumsum (0).cumsum (1)
			dens = DENSITY.get (o["dgv_mat"], 1.0)
			if d in (2, 3) and min (abs (v.co.x) for f in faces for v in f.verts) > 8.0: dens = FIN_DENSITY
			if patch: dens = PATCH_DENSITY if patch == 1 else float (patch)
			items[atlas_of (o)].append ((o, d, [f.index for f in faces], lo, hi[0] - lo[0], hi[1] - lo[1], dens, sat))
	ppm_of = {}
	place = {}
	cache_path = os.path.join (os.path.dirname (os.path.abspath (__file__)), '__pycache__', 'dgv_pack.json')
	try: cache = json.load (open (cache_path))
	except Exception: cache = {}
	for key, its in items.items ():
		size = ATLAS[key]['size']
		its.sort (key=lambda it: (-max (it[4], it[5]) * it[6], it[0].name, it[1], it[2][0]))
		sats = [it[7] for it in its]; dens = [it[6] for it in its]
		# the densest scale at which all islands nest: by halving between one that fits and one that does not
		# (remembered for the same set of islands: a rebuild that changes no outline packs once)
		sig = hashlib.sha1 (repr ([(it[0].name, it[1], round (it[4], 3), round (it[5], 3), int (it[7][-1, -1])) for it in its]).encode ()).hexdigest ()
		ppm = cache.get (key, {}).get (sig)
		got = _nest (sats, dens, ppm, size) if ppm else None
		if got is None:
			hi = (size - 2 * PAD - CELL) / max (max (it[4], it[5]) * it[6] for it in its)
			lo_p, got = 60.0, None
			while got is None:
				lo_p *= 0.9; got = _nest (sats, dens, lo_p, size)
				if got is None and lo_p < 5: raise ValueError ('atlas %s: the islands do not fit' % key)
				if got is None: continue
			t = hi
			g2 = _nest (sats, dens, t, size)
			if g2 is not None: lo_p, got = t, g2
			else:
				a, b = lo_p, hi
				for _ in range (7):
					t = (a + b) / 2
					g2 = _nest (sats, dens, t, size)
					if g2 is not None: a, got = t, g2
					else: b = t
				lo_p = a
			ppm = lo_p
			cache.setdefault (key, {}); cache[key] = {sig: ppm}
			try:
				os.makedirs (os.path.dirname (cache_path), exist_ok=True); json.dump (cache, open (cache_path, 'w'))
			except Exception: pass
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
		o.data.materials.clear (); o.data.materials.append (tex_material (atlas_of (o), OWN.get (o.name)))
	return ppm_of

OWN = {'BellL': 'bell_l', 'BellR': 'bell_r'}          # groups with a material of their own on the atlas (each engine's glow)

def tex_material (key, name=None):
	name = name or 'tex_' + key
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

BODY = {}

def body (sol):
	"""keep what the painter wants to know of the uncut body: GIRTH, the skin's place seen from the axis (x 0, y Y0) at
	stations along the ship: r[station, angle], and the body itself (the depth of the doors' rims below the skin)"""
	Y0, zs, an = -0.45, np.arange (-6.85, 10.36, 0.05), np.arange (-90.0, 90.5, 1.0)
	r = np.zeros ((len (zs), len (an)), np.float32)
	for i, z in enumerate (zs):
		o = B ((0, Y0, float (z)))
		for j, a in enumerate (an):
			t = math.radians (a); h = sol.t.ray_cast (o, B ((max (math.cos (t), 1e-6), math.sin (t), 0)))
			r[i, j] = h[3] if h[0] is not None else 0.0
	BODY.update (sol=sol, y0=Y0, z=zs.astype (np.float32), a=an.astype (np.float32), r=r)

def bake (out, col=None):
	"""<out>/atlas_<key>.npz: per texel pos (Orbiter, as modelled), nrm, cls (0: empty), grp (index into names)"""
	col = col or bpy.data.collections[COLLECTION]
	L.pose ({'gear': 1})
	os.makedirs (out, exist_ok=True)
	obs = painted (col)
	res = {}
	so = bpy.data.objects.get (SEAMS)
	if so is not None:
		sp = np.zeros (len (so.data.vertices) * 3, np.float32); so.data.vertices.foreach_get ('co', sp)
		sp = sp.reshape (-1, 3)[:, [0, 2, 1]]          # (Orbiter frame)
		at = so.data.attributes.get ('arc')
		if at is not None:
			ar = np.zeros (len (sp), np.float32); at.data.foreach_get ('value', ar)
			kd = np.zeros (len (sp), np.float32); so.data.attributes['kind'].data.foreach_get ('value', kd)
			sp = np.concatenate ([sp, ar[:, None], kd[:, None]], 1)
		np.save (os.path.join (out, 'seams.npy'), sp)
	if BODY: np.savez (os.path.join (out, 'girth.npz'), **{k: v for k, v in BODY.items () if k != 'sol'})
	for key, A in ATLAS.items ():
		size = A['size']; dep = np.zeros ((size, size), np.float16)
		fil = np.zeros ((size, size), np.uint8)
		pos = np.zeros ((size, size, 3), np.float32); nrm = np.zeros ((size, size, 3), np.float32)
		cls = np.zeros ((size, size), np.uint8); grp = np.zeros ((size, size), np.uint8)
		names = []
		for o in obs:
			if atlas_of (o) != key: continue
			names.append (o.name)
			me = o.data; me.calc_loop_triangles ()
			uvl = me.uv_layers.active.data
			c = int (o["dgv_class"])
			below = [BODY['sol'].t.find_nearest (v.co)[3] for v in me.vertices] if BODY and "dgv_anim" in o else None
			# (the nacelles' fillets: a fairing strip of its own on the skin)
			gv = [any (L._key (v.co) in g for g in L.GIVEN) for v in me.vertices] if o.name in ('Hull', 'HullTps') else None
			for t in me.loop_triangles:
				SN = np.array ([B (s) for s in t.split_normals], np.float64)          # (the shading normals: smooth across the facets)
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
				nn = np.clip (w0, 0, 1)[..., None] * SN[0] + np.clip (w1, 0, 1)[..., None] * SN[1] + np.clip (w2, 0, 1)[..., None] * SN[2]
				nn /= np.maximum (np.linalg.norm (nn, axis=2, keepdims=True), 1e-9)
				nrm[y0:y1, x0:x1][put] = nn[put]
				sub_c[put] = c
				if gv: fil[y0:y1, x0:x1][put] = all (gv[v] for v in t.vertices)
				if below:
					q = [below[v] for v in t.vertices]; dep[y0:y1, x0:x1][put] = (w0 * q[0] + w1 * q[1] + w2 * q[2])[put]
				grp[y0:y1, x0:x1][put] = len (names)
		ao = _occlusion (col, pos, nrm, cls)
		np.savez_compressed (os.path.join (out, 'atlas_%s.npz' % key), pos=pos, nrm=nrm, cls=cls, grp=grp, ao=ao, dep=dep, fil=fil, names=np.array (names))
		res[key] = round (float ((cls > 0).mean ()), 3)
	return res

def _occlusion (col, pos, nrm, cls, step=4, rays=20, reach=2.0):
	"""ambient occlusion (0 shut .. 255 open) of the wells' texels and of the bells' insides, on every
	step-th texel (the painter smooths it): the share of rays over the texel's hemisphere that leave
	without meeting the fixed parts within `reach`. The doors and the gear do not count: a well is lit
	as it is when open."""
	from mathutils.bvhtree import BVHTree
	import random
	vs, fs = [], []
	for o in col.all_objects:
		if o.type != 'MESH' or "dgv_anim" in o or o.name in ('Structure', 'Tanks', 'Reactors', 'CabinShell', 'CabinLining', 'CabinSeats'): continue
		n0 = len (vs)
		vs += [o.matrix_world @ v.co for v in o.data.vertices]
		fs += [[n0 + i for i in p.vertices] for p in o.data.polygons]
	tree = BVHTree.FromPolygons (vs, fs)
	ao = np.full (cls.shape, 255, np.uint8)
	sel = (cls == CLASS['inner']) | ((cls == CLASS['tps2']) & (pos[..., 2] < -6.9) & (np.abs (pos[..., 0]) > 0.9))
	rnd = random.Random (7)
	dirs = []
	for i in range (rays):          # (cosine-weighted, about +z)
		u, v = (i + 0.5) / rays, rnd.random ()
		r = math.sqrt (u); a = 2 * math.pi * v
		dirs.append ((r * math.cos (a), r * math.sin (a), math.sqrt (1 - u)))
	ys, xs = np.nonzero (sel[::step, ::step])
	for y, x in zip (ys * step, xs * step):
		p = Vector (B (pos[y, x])); n = Vector (B (nrm[y, x]))
		if n.length < 0.5: continue
		t = n.orthogonal ().normalized (); b = n.cross (t)
		o = p + n * 0.012
		free = 0
		for dx, dy, dz in dirs:
			if tree.ray_cast (o, t * dx + b * dy + n * dz, reach)[0] is None: free += 1
		blk = ao[y:y + step, x:x + step]
		blk[sel[y:y + step, x:x + step]] = int (255 * free / rays)
	return ao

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

# ---------------------------------------------------------------- seams: where two parts of the skin meet

SEAMS = 'Seams'

def seams (col, ref, src, step=0.003):
	"""the outlines of everything cut out of the skin, found on the mesh itself: the open edges of the fixed
	skin (but not where the white skin and the heat shield meet, one surface in two groups, nor the fillets'
	rims) and the rims of the moving panels that lie in the skin. Kept as the vertices of the object `Seams`
	(collection src), a point every `step` metres; bake () writes them for the painter, which draws the gaps
	(and the fasteners beside them) by each texel's distance to the nearest."""
	def key (p): return (round (p[0], 4), round (p[1], 4), round (p[2], 4))
	fixed = {}; soft = []
	from mathutils.bvhtree import BVHTree
	hb = L.bm_of (col.objects['Hull']); skin_t = BVHTree.FromBMesh (hb); hb.free ()
	def given (p, g):          # (a coordinate halfway between two roundings may fall either way)
		return any (L._key ((p[0] + i, p[1] + j, p[2] + k)) in g for i in (0, 4e-5, -4e-5) for j in (0, 4e-5, -4e-5) for k in (0, 4e-5, -4e-5))
	for name in ('Hull', 'HullTps'):
		ob = col.objects.get (name)
		if ob is None: continue
		bm = L.bm_of (ob)
		for e in bm.edges:
			if not e.is_boundary: continue
			a, b = e.verts[0].co.copy (), e.verts[1].co.copy ()
			if any (given (a, g) and given (b, g) for g in L.GIVEN): soft.append ((a, b)); continue          # (a fairing's own joint)
			fixed.setdefault (key ((a + b) / 2), []).append ((name, a, b))
		bm.free ()
	segs = [v[0][1:] for v in fixed.values () if len ({n for n, a, b in v}) == 1]
	rims = {}
	for ob in col.all_objects:
		if ob.type != 'MESH' or "dgv_anim" not in ob or not ob.get ('dgv_class'): continue
		bm = L.bm_of (ob)
		fam = ob.name.replace ('_tps', '')
		for e in bm.edges:
			if len (e.link_faces) != 2 or e.calc_face_angle (0.0) < math.radians (36): continue          # (the rims are chamfered)
			a, b = e.verts[0].co.copy (), e.verts[1].co.copy ()
			m = (a + b) / 2
			if ref.t.find_nearest (m)[3] > 0.004: continue
			rims.setdefault (key (m), []).append ((fam, ob.name, a, b))
		bm.free ()
	for v in rims.values ():
		if len (v) > 1 and len ({f for f, n, a, b in v}) == 1 and len ({n for f, n, a, b in v}) > 1: continue   # (one petal in two groups)
		segs.append (v[0][2:])
	n_hard = len (segs); segs += soft
	# the segments chained end to end, and the length along each chain kept with its points (scaled so a
	# whole number of 9 cm pitches fits the chain): the painter spaces the fasteners evenly by it
	ends = {}
	for i, (a, b) in enumerate (segs):
		for q in (a, b): ends.setdefault (key (q) + (i >= n_hard,), []).append (i)
	def far (i, k):
		a, b = segs[i]
		return b if key (a) == k else a
	used = set (); pts = []; arcs = []; kinds = []
	order = sorted (range (len (segs)), key=lambda i: (min (len (ends[key (segs[i][0]) + (i >= n_hard,)]), len (ends[key (segs[i][1]) + (i >= n_hard,)])) != 1, i))
	for i0 in order:
		if i0 in used: continue
		sf = (i0 >= n_hard,)
		used.add (i0)
		chain = list (segs[i0])
		for front in (False, True):
			k = key (chain[0] if front else chain[-1])
			while len (ends[k + sf]) == 2:
				nx = [i for i in ends[k + sf] if i not in used]
				if not nx: break
				used.add (nx[0]); q = far (nx[0], k); k = key (q)
				if front: chain.insert (0, q)
				else: chain.append (q)
		if sf[0]:          # (a fairing's joint is a fair curve: the rim's own small waves are smoothed out)
			for _ in range (60): chain = [chain[0]] + [(a + b * 2 + c) / 4 for a, b, c in zip (chain, chain[1:], chain[2:])] + [chain[-1]]
			chain = [skin_t.find_nearest (q)[0] for q in chain]
		total = sum ((b - a).length for a, b in zip (chain, chain[1:]))
		k9 = max (1, round (total / 0.09)) * 0.09 / max (total, 1e-6)
		s = 0.0
		for a, b in zip (chain, chain[1:]):
			ln = (b - a).length
			n = max (1, int (math.ceil (ln / step)))
			for i in range (n + 1): pts.append (a.lerp (b, i / n)); arcs.append ((s + ln * i / n) * k9 + 0.045); kinds.append (float (i0 >= n_hard))
			s += ln
	old = bpy.data.objects.get (SEAMS)
	if old: me = old.data; bpy.data.objects.remove (old, do_unlink=True); bpy.data.meshes.remove (me)
	me = bpy.data.meshes.new (SEAMS)
	me.from_pydata ([tuple (p) for p in pts], [], [])
	me.attributes.new ('arc', 'FLOAT', 'POINT').data.foreach_set ('value', arcs)
	me.attributes.new ('kind', 'FLOAT', 'POINT').data.foreach_set ('value', kinds)          # (1: a fairing's rim, no gap)
	src.objects.link (bpy.data.objects.new (SEAMS, me))
	return len (segs), len (pts)
