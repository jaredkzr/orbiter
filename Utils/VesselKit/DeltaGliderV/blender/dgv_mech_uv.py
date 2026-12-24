# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The texture atlas of the DG-V's machinery (run inside Blender, after the parts are made).

    unwrap (col)          a place in the atlas `dgvb_mech` for every face of the machinery (done by dgv_build.build)
    bake (<work dir>)     per texel: its place on the ship, its normals, its finish, how far the part's edges are, how
                          open it lies (atlas_mech.npz); dgv_mech_paint.py paints by them

Each part is cut into islands of faces that look about the same way, each laid flat along its own mean normal and
turned to its longest side. A part and its mirror image share their texels (but the tyres do not: their marks
would read backwards); bolts and the like, under 28 mm, share one small patch for each finish."""

import json, math, os
import bpy
import numpy as np
from mathutils import Vector
import dgv_lib as L
import dgv_kit as K
from dgv_lib import B

SIZE = 4096
PAD = 2
SMALL = 0.028          # parts under this size: a patch of plain finish
SWATCH = 32            # texels: the patches, two for each finish (sides, tops), along the atlas's last rows
REACH = 0.42           # an island's faces lie within this of its first [m]
WHOLE = ('quilt', 'sheet', 'honey', 'mli', 'web')          # finishes drawn over a whole panel: it stays in one piece
PLAIN = {'metal': 'machined', 'dark': 'nozzle', 'cabin': 'lining', 'seat': 'seat'}          # plain materials that move into the atlas
DENSITY = {'primer': 0.6, 'copper': 0.7, 'blue': 0.7, 'orange': 0.8, 'lining': 0.3, 'seat': 0.4, 'nozzle': 0.6, 'pale': 0.8, 'panel': 0.8,
           'quilt': 0.85, 'web': 0.8, 'sheet': 0.9, 'honey': 0.7, 'mli': 0.75, 'jacket': 3.0, 'alu': 0.85, 'placard': 2.8, 'reflect': 0.5}

def _finishes (o):
	"""each polygon's finish (index into dgv_kit.FINISH), kept on the mesh as the attribute `fin`"""
	me = o.data
	a = me.attributes.get ('fin')
	if a is None:
		a = me.attributes.new ('fin', 'INT', 'FACE')
		name = me.materials[0].name
		if name in PLAIN: f = [K.CELL_OF[PLAIN[name]]] * len (me.polygons)
		else:
			uv = me.uv_layers.active.data; f = []
			for p in me.polygons:
				u, v = uv[p.loop_start].uv; f.append (int (u * K.PALETTE) + K.PALETTE * int ((1.0 - v) * K.PALETTE))
		a.data.foreach_set ('value', f)
	out = np.zeros (len (me.polygons), np.int32); a.data.foreach_get ('value', out)
	return out

def parts (col):
	return sorted ([o for o in col.all_objects if o.type == 'MESH' and o.data.materials and (o.data.materials[0].name == 'mech' or o.data.materials[0].name in PLAIN)], key=lambda o: o.name)

def _islands (o, fin):
	"""[(faces, normal, small)]"""
	me = o.data; P = me.polygons; names = list (K.FINISH)
	co = [B (v.co) for v in me.vertices]
	nb = {}
	for p in P:
		for e in p.edge_keys: nb.setdefault (e, []).append (p.index)
	N = [B (p.normal) for p in P]; C = [B (p.center) for p in P]
	seen = set (); comps = []; th = me.attributes.get ('thin'); thin = np.zeros (len (P), np.int32)
	if th is not None: th.data.foreach_get ('value', thin)
	for p in P:
		if p.index in seen: continue
		seen.add (p.index); c = [p.index]
		for i in c:
			for e in P[i].edge_keys:
				for j in nb[e]:
					if j not in seen: seen.add (j); c.append (j)
		comps.append (c)
	out = []
	for ci, c in enumerate (comps):
		vs = {v for i in c for v in P[i].vertices}
		ext = [max (co[v][k] for v in vs) - min (co[v][k] for v in vs) for k in range (3)]
		if thin[c[0]]: out.append ((c, None, True, ci)); continue          # (a slender line: a plain patch)
		if max (ext) < SMALL and fin[c[0]] != K.CELL_OF['placard']: out.append ((c, None, True, ci)); continue
		left = set (c)
		if fin[c[0]] == K.CELL_OF['jacket']: out += _sectors (co, P, c, ci); continue
		for s in sorted (c, key=lambda i: (-round (P[i].area, 7), round (C[i].y, 3), round (C[i].z, 3), round (abs (C[i].x), 3))):
			if s not in left: continue
			left.discard (s); isl = [s]; one = names[fin[s]] in WHOLE
			for i in isl:
				for e in P[i].edge_keys:
					for j in nb[e]:
						if j in left and fin[j] == fin[s] and N[j].dot (N[s]) > .5 and (one or (C[j] - C[s]).length < REACH): left.discard (j); isl.append (j)
			n = sum ((N[i] * P[i].area for i in isl), Vector ()).normalized ()
			if one: out.append ((isl, n, False, ci)); continue
			stack = [isl]
			while stack:          # (an arc wastes its box: halved until it fills it better)
				q = stack.pop (); vs = {v for i in q for v in P[i].vertices}
				e1, _, lo, w, h = _flatten ([co[v] for v in vs], n)
				if len (q) > 1 and w > .05 and sum (P[i].area * max (.2, N[i].dot (n)) for i in q) < .55 * (w + .012) * (h + .012):
					d = sorted (q, key=lambda i: (C[i].dot (e1), i)); m = len (d) // 2
					if w * h > 1.1 * sum ((lambda f: f[3] * f[4]) (_flatten ([co[v] for v in {v for i in x for v in P[i].vertices}], n)) for x in (d[:m], d[m:])) + .012 * h: stack += [d[:m], d[m:]]; continue
				out.append ((q, n, False, ci))
	return out, co

SECT = 12          # the bells' tube wall: so many equal sectors, all with the texels of one
def _sector (p, k):
	"""a point of either bell turned into the sector the texels are made for"""
	import dgv_build as D
	a = -2 * math.pi * k / SECT; c, s = math.cos (a), math.sin (a); x, y = abs (p.x) - D.ENG['x'], p.y - D.ENG['y']
	return Vector ((D.ENG['x'] + x * c - y * s, D.ENG['y'] + x * s + y * c, p.z))

def _sectors (co, P, c, ci):
	"""the tube wall's faces as islands, one a sector and stretch of its length: [(faces, normal, sector, piece)]"""
	import dgv_build as D
	box = {}
	for i in c:
		m = sum ((co[v] for v in P[i].vertices), Vector ()) / len (P[i].vertices); a = math.atan2 (m.y - D.ENG['y'], abs (m.x) - D.ENG['x']) % (2 * math.pi)
		z = [co[v].z for v in P[i].vertices]; box.setdefault ((int (a / (2 * math.pi) * SECT), round (min (z), 3)), []).append (i)
	return [(f, None, ('sector', k, z), ci) for (k, z), f in sorted (box.items (), key=lambda q: ((q[0][0] - 5) % SECT, q[0][1]))]          # (sector 5 first: nothing but hoops crosses it)

def _flatten (pts, n):
	"""axes in the plane square to n, turned so that the points' box is smallest; (e1, e2, lo, w, h)"""
	e1, e2 = K.ortho (n)
	q = np.array ([(p.dot (e1), p.dot (e2)) for p in pts])
	best = None
	for a in range (0, 90, 6):
		c, s = math.cos (math.radians (a)), math.sin (math.radians (a))
		r = q @ np.array (((c, -s), (s, c)))
		lo, hi = r.min (0), r.max (0); A = (hi[0] - lo[0] + .004) * (hi[1] - lo[1] + .004)
		if best is None or A < best[0] - 1e-9: best = (A, c, s, lo, hi)
	_, c, s, lo, hi = best
	f1 = e1 * c + e2 * s; f2 = e2 * c - e1 * s
	w, h = hi - lo
	if h > w: f1, f2, lo, w, h = f2, -f1, (lo[1], -hi[0]), h, w
	return f1, f2, (float (lo[0]), float (lo[1])), float (w), float (h)

def _shelves (boxes, s, H):
	"""(w, h) boxes in metres at s texels a metre on shelves; None if they do not fit"""
	out = []; x = y = 0; row = 0
	for w, h, d in boxes:
		pw, ph = int (math.ceil (w * d * s)) + 2 * PAD + 1, int (math.ceil (h * d * s)) + 2 * PAD + 1
		if pw > SIZE: return None
		if x + pw > SIZE: y += row; x = 0; row = 0
		row = max (row, ph)
		if y + row > H: return None
		out.append ((x, y)); x += pw
	return out

def unwrap (col):
	names = list (K.FINISH); shared = {}; todo = []; plan = []
	for o in parts (col):
		fin = _finishes (o); isl, co = _islands (o, fin)
		if not o.data.uv_layers: o.data.uv_layers.new (name='UVMap')
		one = o.name.endswith ('_tyre')
		for faces, n, small, ci in isl:
			if isinstance (small, tuple):
				P = o.data.polygons; k = small[1]; turn = (lambda k: lambda p: _sector (p, k)) (k); vs = sorted ({v for i in faces for v in P[i].vertices}); key = ('jacket', round (small[2], 3))
				if key in shared: plan.append ((o, faces, shared[key][0], shared[key][1] (k))); continue
				n = sum ((B (P[i].normal) * P[i].area for i in faces), Vector ()).normalized (); e2 = Vector ((0, 0, 1)); e2 = (e2 - n * n.z).normalized (); e1 = n.cross (e2); q = [(co[v].dot (e1), co[v].dot (e2)) for v in vs]; lo = tuple (map (min, zip (*q))); hi = tuple (map (max, zip (*q)))
				k0 = k; shared[key] = (len (todo), lambda k, k0=k0: (lambda p: _sector (p, k - k0))); plan.append ((o, faces, len (todo), False))
				todo.append (dict (e1=e1, e2=e2, lo=lo, w=hi[0] - lo[0], h=hi[1] - lo[1], d=DENSITY['jacket'], fin='jacket', o=o.name, comp=ci)); continue
			if small: plan.append ((o, faces, None, None)); continue
			P = o.data.polygons
			vs = sorted ({v for i in faces for v in P[i].vertices})
			key = None if one or names[fin[faces[0]]] == 'placard' else (names[fin[faces[0]]], tuple (sorted ((round (abs (co[v].x), 4), round (co[v].y, 4), round (co[v].z, 4)) for v in vs)), round (abs (n.x), 2), round (n.y, 2), round (n.z, 2))
			x = sum (co[v].x for v in vs)
			if key in shared:
				i, x0 = shared[key]; plan.append ((o, faces, i, x * x0 < 0)); continue
			e1, e2, lo, w, h = _flatten ([co[v] for v in vs], n)
			if key is not None: shared[key] = (len (todo), x)
			plan.append ((o, faces, len (todo), False))
			todo.append (dict (e1=e1, e2=e2, lo=lo, w=w, h=h, d=DENSITY.get (names[fin[faces[0]]], 1.0), fin=names[fin[faces[0]]], o=o.name, comp=ci))
	order = sorted (range (len (todo)), key=lambda i: (-todo[i]['h'] * todo[i]['d'], -todo[i]['w'], i))
	boxes = [(todo[i]['w'], todo[i]['h'], todo[i]['d']) for i in order]
	H = SIZE - SWATCH * (1 + 2 * len (names) // (SIZE // SWATCH) + 1)
	a, b = 40.0, 1600.0; got = None
	for _ in range (16):
		t = (a + b) / 2; g = _shelves (boxes, t, H)
		if g is None: b = t
		else: a, got = t, g
	for i, xy in zip (order, got): todo[i]['at'] = xy; todo[i]['s'] = a * todo[i]['d']
	owner = {}
	for o, faces, i, mir in plan:
		me = o.data; uv = me.uv_layers.active.data; P = me.polygons
		a_ = me.attributes.get ('isl') or me.attributes.new ('isl', 'INT', 'FACE')
		if i is None:
			fin = me.attributes['fin'].data
			vs = {v for f in faces for v in P[f].vertices}; c = sum ((me.vertices[v].co for v in vs), Vector ()) / len (vs)
			big = 0 if (me.attributes.get ('thin') and me.attributes['thin'].data[faces[0]].value) else max (P[f].area for f in faces)
			for f in faces:
				k = 2 * fin[f].value + (1 if P[f].area > .9 * big else 0)
				u = ((k % (SIZE // SWATCH)) + .5) * SWATCH; v = SIZE - (k // (SIZE // SWATCH) + .5) * SWATCH
				for li in P[f].loop_indices: uv[li].uv = (u / SIZE, 1.0 - v / SIZE)
				a_.data[f].value = -1
			continue
		t = todo[i]; first = i not in owner; owner.setdefault (i, o.name)
		for f in faces:
			a_.data[f].value = i if first else -2 - i
			for li in P[f].loop_indices:
				p = B (me.vertices[me.loops[li].vertex_index].co)
				if callable (mir): p = mir (p)
				elif mir: p.x = -p.x
				px = t['at'][0] + PAD + .5 + (p.dot (t['e1']) - t['lo'][0]) * t['s']; py = t['at'][1] + PAD + .5 + (p.dot (t['e2']) - t['lo'][1]) * t['s']
				uv[li].uv = (px / SIZE, 1.0 - py / SIZE)
	for o in parts (col):
		if o.data.materials[0].name != 'mech': o.data.materials.clear (); o.data.materials.append (K.mech_material ())
	ISL[:] = todo
	return {'islands': len (todo), 'texelsPerMetre': round (a, 1), 'fill': round (sum (w * h * d * d for w, h, d in boxes) * a * a / (SIZE * H), 3), 'smallParts': sum (1 for p in plan if p[2] is None), 'shared': sum (1 for p in plan if p[2] is not None) - len (todo)}

ISL = []

def bake (out, col=None, ao_step=5, rays=36, reach=0.34):
	"""atlas_mech.npz: pos, nrm, tu and tv (the directions of the texture's axes), fin (finish + 1), part (a number for
	each separate piece), ed and en (distance to the nearest outer edge and the normal beyond it), ei (to an inner
	corner), ao; all in Orbiter's frame, as modelled"""
	col = col or bpy.data.collections['DGV']
	L.pose ({'gear': 1})
	S = SIZE
	pos = np.zeros ((S, S, 3), np.float32); nrm = np.zeros ((S, S, 3), np.float32); en = np.zeros ((S, S, 3), np.float32)
	ed = np.full ((S, S), .05, np.float32); ei = np.full ((S, S), .05, np.float32)
	fin = np.zeros ((S, S), np.uint8); obj = np.zeros ((S, S), np.uint8); isl = np.full ((S, S), -1, np.int32); own = np.zeros ((S, S), bool)
	names = []; seeds = []
	tri_of = {}
	for oi, o in enumerate (parts (col)):
		names.append (o.name)
		me = o.data; me.calc_loop_triangles (); uvl = me.uv_layers.active.data
		fi = me.attributes['fin'].data; ii = me.attributes['isl'].data
		nb = {}
		for p in me.polygons:
			for e in p.edge_keys: nb.setdefault (e, []).append (p.index)
		co = np.array ([B (v.co) for v in me.vertices], np.float64)
		N = np.array ([B (p.normal) for p in me.polygons], np.float64); C = np.array ([B (p.center) for p in me.polygons], np.float64)
		sharp = {}
		for p in me.polygons:
			if ii[p.index].value < 0: continue
			es = []
			for e in p.edge_keys:
				q = [j for j in nb[e] if j != p.index]
				if not q: continue
				j = q[0]; d = float (N[p.index] @ N[j])
				if d > .82: continue
				convex = float ((C[j] - C[p.index]) @ N[p.index]) < 0
				es.append ((co[e[0]], co[e[1]], convex, N[j]))
			sharp[p.index] = es
		for t in me.loop_triangles:
			k = ii[t.polygon_index].value
			if k < 0: continue
			T = np.array ([(uvl[l].uv[0] * S, (1.0 - uvl[l].uv[1]) * S) for l in t.loops], np.float64)
			x0, y0 = np.maximum (np.floor (T.min (0) - 1.5).astype (int), 0); x1, y1 = np.minimum (np.ceil (T.max (0) + 1.5).astype (int), S)
			a = (T[1, 0] - T[0, 0]) * (T[2, 1] - T[0, 1]) - (T[1, 1] - T[0, 1]) * (T[2, 0] - T[0, 0])
			if abs (a) < 1e-7: continue
			X, Y = np.meshgrid (np.arange (x0, x1) + .5, np.arange (y0, y1) + .5)
			w1 = ((X - T[0, 0]) * (T[2, 1] - T[0, 1]) - (Y - T[0, 1]) * (T[2, 0] - T[0, 0])) / a
			w2 = ((T[1, 0] - T[0, 0]) * (Y - T[0, 1]) - (T[1, 1] - T[0, 1]) * (X - T[0, 0])) / a
			w0 = 1.0 - w1 - w2
			h = abs (a) / max (np.linalg.norm (T[1] - T[0]), np.linalg.norm (T[2] - T[1]), np.linalg.norm (T[0] - T[2]), 1e-9); m = -1.3 / max (h, .05)
			st = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
			g = (w0 >= m) & (w1 >= m) & (w2 >= m)
			# (the margin: within 1.4 texels of the triangle's box, never over another's own)
			sl = np.s_[y0:y1, x0:x1]
			put = st | (g & (isl[sl] < 0))
			if not put.any (): continue
			V = co[list (t.vertices)]; SN = np.array ([B (s) for s in t.split_normals])
			w = np.stack ((w0[put], w1[put], w2[put]), 1); p = w @ V
			n = np.clip (w, 0, 1) @ SN; n /= np.maximum (np.linalg.norm (n, axis=1, keepdims=True), 1e-9)
			dmin = np.full (len (p), .05); imin = dmin.copy (); dn = n.copy ()
			for A, Bb, convex, nj in sharp[t.polygon_index]:
				ab = Bb - A; q = np.clip (((p - A) @ ab) / max (ab @ ab, 1e-12), 0, 1); d = np.linalg.norm (p - A - q[:, None] * ab, axis=1)
				if convex: c = d < dmin; dmin[c] = d[c]; dn[c] = nj
				else: imin = np.minimum (imin, d)
			for arr, val in ((pos, p), (nrm, n), (en, dn), (ed, dmin), (ei, imin), (fin, fi[t.polygon_index].value + 1), (obj, oi), (isl, k), (own, st[put])): arr[sl][put] = val
	# how open each place lies, the doors open and the gear down: on every few texels, and at least once on every island
	from mathutils.bvhtree import BVHTree
	import random
	L.pose ({a: 1 for a in ('gear', 'bay', 'brake', 'hover', 'nose', 'radiator', 'hatch', 'retro')})
	vs, fs = [], []
	for o in col.all_objects:
		if o.type != 'MESH' or o.name in ('Glass',): continue
		n0 = len (vs); w = [o.matrix_world @ v.co for v in o.data.vertices]; vs += w; o.data.calc_loop_triangles (); t = [list (q.vertices) for q in o.data.loop_triangles]
		if o.name == 'BayTub': t = [q for q in t if max (w[i].z for i in q) > -.59]          # (its floor cuts across the main wells close under their roofs)
		fs += [[n0 + i for i in q] for q in t]
	tree = BVHTree.FromPolygons (vs, fs)
	pick = np.zeros ((S, S), bool); pick[2::ao_step, 2::ao_step] = True; pick &= own
	have = np.unique (isl[pick]); ys, xs = np.nonzero (own & ~np.isin (isl, have))
	_, first = np.unique (isl[ys, xs], return_index=True); pick[ys[first], xs[first]] = True
	mats = [bpy.data.objects[n].matrix_world.copy () for n in names]; rots = [m.to_3x3 () for m in mats]
	rnd = random.Random (5); sets = []
	for k in range (16):
		ph = rnd.random () * math.tau; ds = []
		for i in range (rays): r = math.sqrt ((i + rnd.random ()) / rays); a = ph + i * 2.399963; ds.append ((r * math.cos (a), r * math.sin (a), math.sqrt (max (0.0, 1 - r * r))))
		sets.append (ds)
	ao = np.zeros ((S, S), np.float32)
	ys, xs = np.nonzero (pick)
	for y, x in zip (ys, xs):
		oi = obj[y, x]; p = mats[oi] @ Vector (B (pos[y, x])); n = (rots[oi] @ Vector (B (nrm[y, x]))).normalized ()
		t = n.orthogonal ().normalized (); b = n.cross (t); q = p + n * .0025; s = 0.0
		for dx, dy, dz in sets[(x * 7 + y * 13) % 16]:
			h = tree.ray_cast (q, t * dx + b * dy + n * dz, reach)[3]
			s += 1.0 if h is None else (h / reach) ** .7
		ao[y, x] = s / rays
	L.pose ({'gear': 1})
	E1 = np.array ([tuple (t['e1']) for t in ISL], np.float32); E2 = np.array ([tuple (t['e2']) for t in ISL], np.float32)
	os.makedirs (out, exist_ok=True)
	np.savez (os.path.join (out, 'atlas_mech.npz'), pos=pos, nrm=nrm, en=en, ed=ed, ei=ei, fin=fin, obj=obj, isl=isl, ao=ao, pick=pick, e1=E1, e2=E2, comp=np.array ([t['comp'] for t in ISL], np.int32),
	          names=np.array (names), labels=np.array (json.dumps (K.LABELS)), finish=np.array (list (K.FINISH)), scale=np.array ([t['s'] for t in ISL], np.float32))
	return {'mech': round (float (own.mean ()), 3), 'ao samples': int (pick.sum ())}
