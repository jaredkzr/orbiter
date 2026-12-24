# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Small machinery for the DG-V (run inside Blender; used by dgv_mech.py): a mesh builder with turned parts,
pipes, plates, boxes and bolts, each face with a finish out of one palette texture, and jacks and folding
braces that follow the part they drive.

All points in Orbiter's frame (x right, y up, z forward, metres)."""

import json, math, re
import bpy, bmesh
from mathutils import Vector, Matrix
from mathutils.geometry import tessellate_polygon
import dgv_lib as L
from dgv_lib import B

# the finishes: name: (sRGB colour, smoothness, metalness). A face remembers its finish as a square of a palette
# (PALETTE a side, in this order) until dgv_mech_uv gives it its place in the atlas; dgv_mech_paint.py paints it
PALETTE = 8
FINISH = {
	'white':  ((214, 216, 214), 0.48, 0.0), 'grey':   ((118, 122, 127), 0.42, 0.0), 'dark':   ((44, 45, 48), 0.40, 0.3),  'rubber': ((22, 22, 23), 0.28, 0.0),
	'steel':  ((158, 160, 163), 0.64, 1.0), 'chrome': ((214, 217, 221), 0.90, 1.0), 'alu':    ((186, 189, 193), 0.52, 1.0), 'titan': ((137, 128, 119), 0.55, 1.0),
	'brass':  ((186, 150, 92), 0.62, 1.0),  'copper': ((178, 108, 76), 0.60, 1.0),  'blue':   ((52, 82, 142), 0.60, 0.7),  'red':   ((158, 34, 28), 0.42, 0.0),
	'yellow': ((206, 162, 40), 0.40, 0.0),  'primer': ((112, 122, 86), 0.30, 0.0),  'gold':   ((196, 158, 88), 0.74, 1.0), 'cloth': ((206, 204, 196), 0.15, 0.0),
	'seal':   ((30, 31, 33), 0.22, 0.0),    'carbon': ((38, 37, 38), 0.35, 0.1),    'hot':    ((112, 96, 92), 0.50, 0.9),   'blued': ((84, 86, 112), 0.58, 0.95),
	'black':  ((9, 9, 10), 0.30, 0.0),      'panel':  ((70, 74, 80), 0.36, 0.0),    'orange': ((176, 92, 34), 0.30, 0.0),   'mirror': ((226, 228, 230), 0.95, 1.0),
	'whitemark': ((238, 239, 238), 0.40, 0.0), 'silicone': ((120, 52, 40), 0.35, 0.0), 'pale': ((188, 190, 193), 0.50, 0.85),
	'machined': ((168, 170, 173), 0.62, 1.0), 'nozzle': ((74, 70, 68), 0.45, 0.85), 'lining': ((150, 152, 148), 0.25, 0.0), 'seat': ((46, 50, 60), 0.25, 0.0),          # (for the plain materials of dgv_mech_uv.PLAIN)
	# surfaces with a drawing of their own (dgv_mech_paint.py): beta cloth, machined frame, beaded sheet, radiator's face, foil blanket,
	# the bell's tube wall, a placard (what it says: Kit.label), a braided hose, a cast forging, a lens's reflector
	'quilt': ((206, 203, 194), 0.18, 0.0), 'web': ((150, 156, 128), 0.34, 0.0), 'sheet': ((112, 122, 86), 0.30, 0.0), 'honey': ((214, 215, 212), 0.46, 0.0),
	'mli': ((190, 152, 88), 0.70, 0.9), 'jacket': ((128, 108, 84), 0.52, 1.0), 'placard': ((190, 190, 188), 0.40, 0.2), 'braid': ((120, 122, 124), 0.45, 0.8),
	'cast': ((203, 204, 198), 0.46, 0.0), 'reflect': ((226, 228, 230), 0.96, 1.0),
}
LABELS = []          # the placards: {p, n, up, w, h, text} (Kit.label), painted by dgv_mech_paint.py
CELL_OF = {n: i for i, n in enumerate (FINISH)}

def mech_material ():
	m = bpy.data.materials.get ('mech')
	if m: return m
	m = bpy.data.materials.new ('mech'); m.use_nodes = True
	m.diffuse_color = (0.6, 0.6, 0.6, 1.0)
	m["orb_mat_name"] = 'mech'
	m["orb_mat_diffuse"] = [1.0, 1.0, 1.0, 1.0]
	m["orb_mat_ambient"] = [1.0, 1.0, 1.0, 1.0]
	m["orb_mat_specular"] = [0.3, 0.3, 0.3, 1.0]
	m["orb_mat_power"] = 40.0
	m["orb_mat_emissive"] = [0.0, 0.0, 0.0, 1.0]
	m["orb_tex"] = 'DeltaGliderV/dgvb_mech.dds'
	return m

def ortho (d, hint=None):
	"""unit u, v with u x v = d"""
	d = Vector (d).normalized ()
	h = Vector (hint) if hint is not None else (Vector ((0, 1, 0)) if abs (d.y) < 0.9 else Vector ((1, 0, 0)))
	u = (h - d * h.dot (d))
	if u.length < 1e-6: h = Vector ((0, 0, 1)); u = h - d * h.dot (d)
	u.normalize ()
	return u, d.cross (u)

class Kit:
	"""one mesh in the making"""
	def __init__ (self):
		self.bm = bmesh.new ()
		self.uv = self.bm.loops.layers.uv.new ('UVMap')
		self.fin = 'steel'; self.thin = self.bm.faces.layers.int.new ('thin')          # (thin: a face of a line too slender for texels of its own)

	def tris (self): return sum (len (f.verts) - 2 for f in self.bm.faces)

	def face (self, vs, fin=None):
		vs = [v for i, v in enumerate (vs) if v is not vs[i - 1]]
		if len (vs) < 3: return
		try: f = self.bm.faces.new (vs)
		except ValueError: return
		i = CELL_OF[fin or self.fin]
		uv = ((i % PALETTE + 0.5) / PALETTE, 1.0 - (i // PALETTE + 0.5) / PALETTE)
		for l in f.loops: l[self.uv].uv = uv
		return f

	def V (self, p): return self.bm.verts.new (B (p))

	# ---- turned parts
	def turn (self, a, axis, prof, n=16, fin=None, closed=False, exact=False, fine=False, inward=False):
		"""a turned part about the line from a along axis: prof = [(radius, distance along the axis [m][, finish of
		the piece that ends here])]; closed: the profile is a loop (a hoop); exact: n sides, whatever its size; fine: none of them saved; inward: an open barrel seen from its axis"""
		a = Vector (a); d = Vector (axis).normalized (); u, v = ortho (d)
		n = n if exact else min (n, self.sides (max (p[0] for p in prof)))
		pts = [tuple (p) + (fin,) * (3 - len (p)) for p in prof]; big = max (p[0] for p in pts)
		if big < .2 and n >= 12 and not fine: n = max (10, round (n * .82))
		i = 1          # (a step nobody can see from a metre costs a whole ring)
		while not closed and i < len (pts) - 1 and len (pts) > 3:
			(r0, h0, _), (r, h, f), (r1, h1, f1) = pts[i - 1:i + 2]; ln = math.hypot (r1 - r0, h1 - h0)
			if ln > 1e-9 and f == f1 and abs ((r - r0) * (h1 - h0) - (h - h0) * (r1 - r0)) / ln < min (.0012, .0005 + .012 * big): pts.pop (i)
			else: i += 1
		rows = []
		for r, h, _ in pts:
			if r < 1e-6: rows.append ([self.V (a + d * h)] * n)
			else: rows.append ([self.V (a + d * h + (u * math.cos (2 * math.pi * i / n) + v * math.sin (2 * math.pi * i / n)) * r) for i in range (n)])
		m = len (rows)
		new = []
		for k in range (m if closed else m - 1):
			A, C = rows[k], rows[(k + 1) % m]
			if abs (pts[k][1] - pts[(k + 1) % m][1]) < 1e-7 and (pts[k][0] < 1e-6 or pts[(k + 1) % m][0] < 1e-6):          # (a flat end: one face)
				f = self.face (C if pts[k][0] < 1e-6 else A, pts[(k + 1) % m][2])
				if f: new.append (f)
				continue
			for i in range (n):
				j = (i + 1) % n
				f = self.face ([A[i], A[j], C[j], C[i]], pts[(k + 1) % m][2])
				if f: new.append (f)
		self._outward (new)
		dome = pts[0][0] > 1e-6 and pts[-1][0] < 1e-6 and pts[-1][1] - pts[0][1] > .008 and pts[-1][1] >= max (p[1] for p in pts) - .003          # (a cap that rises along the axis from its open rim: likewise)
		if inward or dome or not closed and pts[0][0] > 1e-6 and pts[-1][0] > 1e-6 and big > max (pts[0][0], pts[-1][0]) + 1e-6:          # (a body open at both ends is seen from outside)
			f = 0.0
			for q in new: q.normal_update (); c = q.calc_center_median () - B (a); w = B (d); f += q.calc_area () * q.normal.dot (w if dome and not inward else (c - w * c.dot (w)).normalized ())
			if (f > 0) if inward else (f < 0):
				for q in new: q.normal_flip ()
		return self

	@staticmethod
	def _away (f, p):
		if f is None: return
		f.normal_update ()
		if f.normal.dot (f.calc_center_median () - B (p)) < 0: f.normal_flip ()

	def absorb (self, b, fin):
		"""take over a dgv_bells.Bld in one finish"""
		vs = [self.V (p) for p in b.v]
		self._outward ([f for f in (self.face ([vs[i] for i in q], fin) for q in b.f) if f is not None])
		return self

	def _outward (self, faces):
		if faces: bmesh.ops.recalc_face_normals (self.bm, faces=faces)

	@staticmethod
	def sides (r):
		"""enough sides for a round part of this radius seen from a metre away"""
		for lim, n in ((.0045, 5), (.0075, 6), (.0125, 8), (.018, 10), (.026, 12), (.040, 16), (.062, 24), (.09, 28), (.16, 32), (.24, 36), (.36, 44)):
			if r <= lim: return n
		return 64

	def cyl (self, a, b, r, n=12, fin=None, ch=None, r1=None):
		"""a rod between two points, its ends chamfered (the thicker ones)"""
		if r < .040 and r1 is None and ch is None:
			a = Vector (a); d = Vector (b) - a
			return self.turn (a, d, [(0, 0), (r, 0), (r, d.length), (0, d.length)], n, fin)
		a = Vector (a); b = Vector (b); h = (b - a).length
		r1 = r if r1 is None else r1
		c = min (0.15 * r, 0.003, h / 4) if ch is None else ch
		return self.turn (a, b - a, [(0, 0), (r - c, 0), (r, c), (r1, h - c), (r1 - c, h), (0, h)], n, fin)

	def hoop (self, c, axis, R, r, n=32, m=8, fin=None):
		m = min (m, 5 if r < .0075 else 6 if r < .012 else 8 if r < .02 else 10)
		return self.turn (c, axis, [(R + r * math.cos (2 * math.pi * i / m), r * math.sin (2 * math.pi * i / m)) for i in range (m)], n, fin, closed=True)

	def band (self, c, axis, r0, r1, h0, h1, n=32, fin=None, ch=0.002, inner=False, back=False):
		"""a ring of rectangular section, without its inner face unless inner (it sits on something); back: nor its face at h0"""
		if inner: return self.turn (c, axis, [(r0, h0), (r1, h0), (r1, h1), (r0, h1)], n, fin, closed=True)
		p = [(r0, h0), (r1, h0), (r1, h1), (r0, h1)]
		return self.turn (c, axis, p[1:] if back else p, n, fin)

	# ---- swept parts
	def pipe (self, pts, r, n=8, fin=None, bend=None, seg=3, caps=True):
		"""a pipe through the points, its corners rounded (bend: their radius)"""
		P = [Vector (p) for p in pts]
		bend = 4 * r if bend is None else bend
		n = min (n, 5 if r < .005 else 6 if r < .009 else 8 if r < .016 else 10 if r < .03 else 14); seg = min (seg, 4 if r > .012 or bend > .08 else 3)
		path = [P[0]]
		for a, b, c in zip (P, P[1:], P[2:]):
			d0 = (b - a); d1 = (c - b)
			ang = d0.angle (d1, 0.0)
			if ang < 0.05: path.append (b); continue
			t = min (bend * math.tan (ang / 2), 0.48 * d0.length, 0.48 * d1.length)
			p0 = b - d0.normalized () * t; p1 = b + d1.normalized () * t
			for i in range (seg + 1):
				s = i / seg
				path.append (p0 * (1 - s) ** 2 + b * 2 * s * (1 - s) + p1 * s * s)
		path.append (P[-1])
		q = [path[0]]
		for p in path[1:]:
			if (p - q[-1]).length > 1e-5: q.append (p)
		path = q
		rows = []; u = None
		for i, p in enumerate (path):
			d = ((path[i + 1] - p).normalized () if i + 1 < len (path) else Vector ()) + ((p - path[i - 1]).normalized () if i else Vector ())
			d.normalize ()
			if u is None: u, v = ortho (d)
			else: u = (u - d * u.dot (d)).normalized (); v = d.cross (u)
			rows.append ([self.V (p + (u * math.cos (2 * math.pi * k / n) + v * math.sin (2 * math.pi * k / n)) * r) for k in range (n)])
		new = []
		for A, C in zip (rows, rows[1:]):
			for k in range (n): new.append (self.face ([A[k], A[(k + 1) % n], C[(k + 1) % n], C[k]], fin))
		if caps: new += [self.face (rows[0][::-1], fin), self.face (rows[-1], fin)]
		self._outward ([f for f in new if f])
		if r < .0062:
			for f in new:
				if f: f[self.thin] = 1
		return self

	def strip (self, pts, ups, w, h, fin=None, ch=0.003, lip=0.0, ends=True, big=False):
		"""a stiffener along points on a surface: ups the direction it stands (one, or one a point), w wide, h high;
		lip: a flange of that much each side at its foot"""
		P = [Vector (p) for p in pts]
		U = [Vector (u).normalized () for u in (ups if isinstance (ups, list) else [ups] * len (P))]
		ch = min (ch, h * 0.4, w * 0.3)
		k = [0]          # (stations of a straight run that bend it by less than a millimetre are dropped)
		for i in range (1, len (P) - 1):
			a = P[k[-1]]; d = (P[-1] - a).normalized ()
			if max (((q - a) - d * (q - a).dot (d)).length for q in P[k[-1]:]) > .001: k.append (i)
		k.append (len (P) - 1); P = [P[i] for i in k]; U = [U[i] for i in k]
		sec = [(-w / 2, h), (w / 2, h)] if h < .003 else [(-w / 2, 0.0), (-w / 2, h - ch), (-w / 2 + ch, h), (w / 2 - ch, h), (w / 2, h - ch), (w / 2, 0.0)] if big else [(-w / 2, 0.0), (-w / 2, h), (w / 2, h), (w / 2, 0.0)]
		if lip and h > .0165:          # (its flange: a flat strip under it, wider)
			o = .0015
			self.strip ([p + u * o * 0 for p, u in zip (P, U)], U, w + 2 * lip, .0025, fin, ends=False)
		rows = []
		for i, p in enumerate (P):
			d = (P[min (i + 1, len (P) - 1)] - P[max (i - 1, 0)]).normalized ()
			up = (U[i] - d * U[i].dot (d)).normalized (); s = d.cross (up)
			rows.append ([self.V (p + s * x + up * y) for x, y in sec])
		new = []
		for A, C in zip (rows, rows[1:]):
			for k in range (len (sec) - 1): new.append (self.face ([A[k], A[k + 1], C[k + 1], C[k]], fin))
		if ends: new += [self.face (rows[0][::-1], fin), self.face (rows[-1], fin)]
		# (open at the foot, where it stands on its surface: each face is turned away from the middle of its own section)
		mid = [sum ((B (v.co) for v in r), Vector ()) / len (r) for r in rows]
		k = 0
		for i in range (len (rows) - 1):
			for _ in range (len (sec) - 1): self._away (new[k], (mid[i] + mid[i + 1]) / 2 - (U[i] * h * .25)); k += 1
		for f in new[k:]: self._away (f, sum (mid, Vector ()) / len (mid) if len (mid) > 2 else (mid[0] + mid[-1]) / 2)
		return self

	# ---- plates, boxes
	def plate (self, outline, o, u, v, t, fin=None, holes=(), ch=0.002, back=True):
		"""a flat plate: its outline (and holes) as points (a, b) at o + u a + v b, t thick about that plane;
		back: without it the face towards -u x v is left out (it lies against something)"""
		o = Vector (o); u = Vector (u).normalized (); v = Vector (v).normalized (); n = u.cross (v)
		loops = [[Vector ((a, b, 0)) for a, b in lp] for lp in [outline] + list (holes)]
		def area (lp): return 0.5 * sum (p.x * q.y - q.x * p.y for p, q in zip (lp, lp[1:] + lp[:1]))
		loops = [lp if (area (lp) > 0) == (i == 0) else lp[::-1] for i, lp in enumerate (loops)]
		def inset (lp, c):          # (towards the plate's material)
			out = []
			for i, p in enumerate (lp):
				d0 = (p - lp[i - 1]).normalized (); d1 = (lp[(i + 1) % len (lp)] - p).normalized ()
				n0 = Vector ((-d0.y, d0.x, 0)); n1 = Vector ((-d1.y, d1.x, 0))
				m = n0 + n1; k = max (0.3, 1.0 + n0.dot (n1))
				out.append (p + m * (c / k))
			return out
		ch = min (ch, t * 0.35) if t >= .0125 else 0.0
		W = lambda p, h: self.V (o + u * p.x + v * p.y + n * h)
		inl = [inset (lp, ch) for lp in loops] if ch else loops
		flat = [p for lp in inl for p in lp]
		tri = tessellate_polygon (inl)
		new = []
		top = [W (p, t / 2) for p in flat]; bot = [W (p, -t / 2) for p in flat]
		for a, b, c in tri:
			new.append (self.face ([top[a], top[b], top[c]], fin))
			if back: new.append (self.face ([bot[c], bot[b], bot[a]], fin))
		k0 = 0
		for lp, il in zip (loops, inl):
			m = len (lp)
			if ch: s1 = [W (p, t / 2 - ch) for p in lp]; s0 = [W (p, -t / 2 + ch) for p in lp]
			for i in range (m):
				j = (i + 1) % m
				if not ch: new.append (self.face ([bot[k0 + i], bot[k0 + j], top[k0 + j], top[k0 + i]], fin)); continue
				new.append (self.face ([s0[i], s0[j], s1[j], s1[i]], fin))
				new.append (self.face ([s1[i], s1[j], top[k0 + j], top[k0 + i]], fin))
				if back: new.append (self.face ([bot[k0 + i], bot[k0 + j], s0[j], s0[i]], fin))
			k0 += m
		self._outward ([f for f in new if f])
		if not back: self.bm.verts.index_update (); [self.bm.verts.remove (q) for q in bot + ([] if not ch else []) if q.is_valid and not q.link_faces]
		return self

	def box (self, c, size, fin=None, u=(1, 0, 0), v=(0, 1, 0), ch=0.004):
		"""a box about c, its edges chamfered: size along u, v and u x v"""
		c = Vector (c); u = Vector (u).normalized (); v = Vector (v); v = (v - u * v.dot (u)).normalized (); w = u.cross (v)
		h = [s / 2 for s in size]; ch = min (ch, min (h) * 0.5)
		if max (size) < .15 or min (size) < .025:          # (small: plain)
			q = [[[self.V (c + u * a * h[0] + v * b * h[1] + w * e * h[2]) for e in (-1, 1)] for b in (-1, 1)] for a in (-1, 1)]
			new = [self.face (f, fin) for f in ([q[0][0][0], q[0][0][1], q[0][1][1], q[0][1][0]], [q[1][0][0], q[1][1][0], q[1][1][1], q[1][0][1]], [q[0][0][0], q[1][0][0], q[1][0][1], q[0][0][1]],
			                                    [q[0][1][0], q[0][1][1], q[1][1][1], q[1][1][0]], [q[0][0][0], q[0][1][0], q[1][1][0], q[1][0][0]], [q[0][0][1], q[1][0][1], q[1][1][1], q[0][1][1]])]
			self._outward (new)
			return self
		P = {}
		S = (-1, 1)
		for sx in S:
			for sy in S:
				for sz in S:
					for k in range (3):
						q = [h[i] - (0 if i == k else ch) for i in range (3)]
						P[(sx, sy, sz, k)] = self.V (c + u * sx * q[0] + v * sy * q[1] + w * sz * q[2])
		new = []
		for k in range (3):
			i, j = (k + 1) % 3, (k + 2) % 3
			def key (s, a, b, f):
				t = [0, 0, 0]; t[k] = s; t[i] = a; t[j] = b; return (*t, f)
			for s in S: new.append (self.face ([P[key (s, -1, -1, k)], P[key (s, 1, -1, k)], P[key (s, 1, 1, k)], P[key (s, -1, 1, k)]], fin))
			for a in S:          # (the edges along axis k, between the faces of i and j)
				for b in S: new.append (self.face ([P[key (-1, a, b, i)], P[key (1, a, b, i)], P[key (1, a, b, j)], P[key (-1, a, b, j)]], fin))
		for sx in S:
			for sy in S:
				for sz in S: new.append (self.face ([P[(sx, sy, sz, k)] for k in range (3)], fin))
		self._outward ([f for f in new if f])
		return self

	# ---- fittings
	def bolt (self, p, n, r=0.007, h=0.005, fin='steel'):
		p = Vector (p); n = Vector (n).normalized (); u, v = ortho (n)
		m = 6
		ring = lambda rr, hh: [self.V (p + n * hh + (u * math.cos (2 * math.pi / m * i) + v * math.sin (2 * math.pi / m * i)) * rr) for i in range (m)]
		a, c = ring (r, -0.001), ring (r * .85, h)
		new = [self.face ([a[i], a[(i + 1) % m], c[(i + 1) % m], c[i]], fin) for i in range (m)]
		new.append (self.face (c, fin))
		# (open below: the faces are turned to look away from the bolt's middle)
		m = B (p + n * h * 0.3)
		for f in new:
			f.normal_update ()
			if f.normal.dot (f.calc_center_median () - m) < 0: f.normal_flip ()
		return self

	def bolts (self, c, axis, R, n, r=0.007, h=0.005, fin='steel', a0=0.0):
		c = Vector (c); d = Vector (axis).normalized (); u, v = ortho (d)
		for i in range (n):
			a = a0 + 2 * math.pi * i / n
			self.bolt (c + (u * math.cos (a) + v * math.sin (a)) * R, d, r, h, fin)
		return self

	def eye (self, p, pin, r, w, fin='steel', n=14):
		"""a rod end round a pin"""
		p = Vector (p); d = Vector (pin).normalized ()
		if r < .02: return self.turn (p - d * w / 2, d, [(0, 0), (r, 0), (r, w), (0, w)], n, fin)
		c = 0.12 * r
		return self.turn (p - d * w / 2, d, [(0, 0), (r - c, 0), (r, c), (r, w - c), (r - c, w), (0, w)], n, fin)

	def clevis (self, p, pin, base, r=0.02, gap=0.02, t=0.008, fin='alu', foot=True, pinfin='steel'):
		"""a fork about a pin at p: base = the vector from the pin to the surface it is bolted to"""
		p = Vector (p); d = Vector (pin).normalized (); b = Vector (base); h = b.length; e = b.normalized (); s = d.cross (e)
		out = [(-r * 1.35, h), (-r, 0.25 * r)] + [(-r * math.cos (a), -r * math.sin (a)) for a in (0.5, 1.05, math.pi / 2, math.pi - 1.05, math.pi - 0.5)] + [(r, 0.25 * r), (r * 1.35, h)]
		for k in (1, -1): self.plate (out, p + d * (k * (gap + t) / 2), s, e, t, fin)
		self.cyl (p - d * (gap / 2 + t * 1.6), p + d * (gap / 2 + t * 1.6), r * 0.42, 10, pinfin)
		if foot:
			self.box (p + b, (r * 4.0, 0.008, gap + 4 * t), fin, u=s, v=e, ch=0.002)
		return self

	def clamp (self, p, d, n, r, fin='alu'):
		"""a pipe clip at p on a surface facing n; d the pipe's direction"""
		d = Vector (d).normalized (); n = Vector (n).normalized (); s = d.cross (n)
		self.box (Vector (p), (2.6 * r + 0.004, 2.3 * r, 0.012), fin, u=s, v=n, ch=0.002)
		return self

	def line (self, pts, r, n_dir, fin='alu', every=0.35, clip='dark', n=8, off=None):
		"""a hydraulic line along points on a surface (facing n_dir), clipped down every so often"""
		nd = Vector (n_dir).normalized (); off = r * 1.25 if off is None else off
		P = [Vector (p) + nd * off for p in pts]
		self.pipe (P, r, n, fin)
		for a, b in zip (P, P[1:]):
			m = int ((b - a).length / every + 0.5)
			for i in range (m): self.clamp (a.lerp (b, (i + 0.5) / m), b - a, nd, r, clip)
		return self

	def gooseneck (self, H, axis, door, inward, w=0.016, h=0.028, fin='alu', eye=0.013, straight=False):
		"""a door's hinge arm: from its eye at the hinge H in under the seal and along the door's inner face through
		the points `door`"""
		H = Vector (H); q = [Vector (p) for p in door]; i = Vector (inward).normalized ()
		ax = Vector (axis).normalized ()
		self.eye (H + i * eye, ax, eye * .9, w * 1.05, fin)          # (its eye is just under the skin: nothing stands out of the closed door)
		self.strip ([H + i * eye * .6] + q if straight else [H + i * eye * 1.2, H + i * (eye + h * 1.1) + (q[0] - H) * 0.25] + q, i, w, h, fin, ch=0.003)
		for p in q[-1:]:
			self.box (p + i * 0.004, (w * 3.2, 0.007, 0.05), fin, u=ax, v=i, ch=0.002)
		return self

	# ---- surfaces and marks
	def pad (self, o, u, v, w, h, t, fin='quilt', bev=None, hole=None, n=None):
		"""a low panel on a surface: w along u, h along v about o, t high, open below; n: the way it faces (else u x v);
		hole: (a0, a1, b0, b1) left open in it, along u and v from o"""
		o = Vector (o); u = Vector (u).normalized (); v = Vector (v).normalized (); n = u.cross (v).normalized () if n is None else Vector (n).normalized ()
		bev = .3 * t if bev is None else bev
		def rect (a0, a1, b0, b1, z): return [self.V (o + u * a + v * b + n * z) for a, b in ((a0, b0), (a1, b0), (a1, b1), (a0, b1))]
		R = (-w / 2, w / 2, -h / 2, h / 2)
		if hole is None: boxes = [R]
		else: a0, a1, b0, b1 = hole; boxes = [(R[0], a0, R[2], R[3]), (a1, R[1], R[2], R[3]), (a0, a1, R[2], b0), (a0, a1, b1, R[3])]
		for a0, a1, b0, b1 in boxes:
			if a1 - a0 < 2 * bev + .002 or b1 - b0 < 2 * bev + .002: continue
			lo = rect (a0, a1, b0, b1, 0); hi = rect (a0 + bev, a1 - bev, b0 + bev, b1 - bev, t); c = o + u * (a0 + a1) / 2 + v * (b0 + b1) / 2 - n * .01
			for f in [self.face (hi, fin)] + [self.face ([lo[i], lo[(i + 1) % 4], hi[(i + 1) % 4], hi[i]], fin) for i in range (4)]: self._away (f, c)
		return self

	def shell (self, P, N, t, fin='honey', bev=.002):
		"""a panel t high over a grid of points P[i][j] on a curved surface with its normals N, its edges closed down to it"""
		m, n = len (P), len (P[0]); mid = lambda a, b: (a + b) / 2
		top = [[self.V (P[i][j] + N[i][j] * t) for j in range (n)] for i in range (m)]; new = []
		for i in range (m - 1):
			for j in range (n - 1): f = self.face ([top[i][j], top[i][j + 1], top[i + 1][j + 1], top[i + 1][j]], fin); self._away (f, (P[i][j] + P[i + 1][j + 1]) / 2 - N[i][j] * .05)
		c = sum ((p for r in P for p in r), Vector ()) / (m * n) - N[m // 2][n // 2] * .02
		rim = [(i, 0) for i in range (m)] + [(m - 1, j) for j in range (1, n)] + [(i, n - 1) for i in range (m - 2, -1, -1)] + [(0, j) for j in range (n - 2, 0, -1)]
		bot = [self.V (P[i][j]) for i, j in rim]
		for a in range (len (rim)):
			b = (a + 1) % len (rim); f = self.face ([bot[a], bot[b], top[rim[b][0]][rim[b][1]], top[rim[a][0]][rim[a][1]]], fin); self._away (f, c)
		return self

	def label (self, p, n, up, w, h, text, fg='black', bg='alu', frame=False):
		"""a placard on a surface at p facing n, its top towards up; text: its lines. Painted the right way round on both sides of the ship"""
		p = Vector (p); n = Vector (n).normalized (); up = Vector (up); up = (up - n * up.dot (n)).normalized (); s = n.cross (up)
		f = self.face ([self.V (p + n * .0006 + s * a * w / 2 + up * b * h / 2) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], 'placard'); self._away (f, p - n)
		LABELS.append (dict (p=list (p), n=list (n), up=list (up), w=w, h=h, text=list (text) if isinstance (text, (list, tuple)) else [text], fg=fg, bg=bg, frame=frame))
		return self

	def hose (self, pts, r, fin='braid', bend=None, end='steel', nut='blue', seg=4):
		"""a flexible line with its swaged ends and nuts"""
		P = [Vector (p) for p in pts]; self.pipe (P, r, 10, fin, bend=bend, seg=seg)
		for a, b in ((P[0], P[1]), (P[-1], P[-2])):
			d = (b - a).normalized (); self.turn (a, d, [(r * 1.05, -.2 * r), (r * 1.55, 0), (r * 1.55, 1.5 * r, nut), (r * 1.25, 1.6 * r), (r * 1.25, 4.2 * r, end), (r, 4.5 * r, end)], 8, nut)
		return self

	def pclip (self, p, d, n, r, fin='alu'):
		"""a cushioned loop clamp round a pipe at p (its middle), its foot on the surface facing n; d: along the pipe"""
		p = Vector (p); d = Vector (d).normalized (); n = Vector (n).normalized (); s = d.cross (n)
		self.turn (p - d * .006, d, [(r * 1.02, 0), (r * 1.02 + .0028, 0), (r * 1.02 + .0028, .012), (r * 1.02, .012)], 10, fin)
		q = p - n * (r + .0008) + s * (r * .6 + .011); self.box (q, (.026 + r * .8, .003, .012), fin, u=s, v=n, ch=0); self.bolt (q + s * .005 + n * .0015, n, .0042, .0035)
		return self

	def ribbed_hole (self, c, n, r, h=.006, w=.010, fin='web', dark='black', m=20):
		"""a flanged lightening hole drawn on a sheet: a raised rim round a dark disc"""
		c = Vector (c); self.turn (c, n, [(0, .0006, dark), (r, .0006, dark), (r + .001, h, fin), (r + w * .45, h, fin), (r + w, .0002, fin)], m, fin)
		return self

	# ----
	def object (self, name, col, sharp=62.0, flag=True, like=None):
		"""the finished object: like: a part whose hinge it shares"""
		me = bpy.data.meshes.new (name)
		self.bm.normal_update ()
		self.bm.to_mesh (me); self.bm.free ()
		ob = bpy.data.objects.new (name, me); col.objects.link (ob)
		me.materials.append (mech_material ())
		L.shade (ob, True, sharp)
		if like is not None:
			L.same_hinge (ob, like); ob["dgv_like"] = like.name
			for k in ('dgv_class', 'dgv_mat', 'dgv_inside'):
				if k in ob: del ob[k]
		if flag: ob["orb_flag"] = 0x100           # (thin detail: no collision hull of its own, and not measured as skin)
		ob["dgv_mech"] = 1
		return ob

# ---------------------------------------------------------------- linkages

LINKS = []          # what was made, for the report

def _steps (ob, anim, chain):
	"""record a linkage's motion on an object: steps = [{ref, axis, t: [...], deg: [...]} or {dir, t, m: [...]}],
	each riding on the one before, as the group stands at state 0"""
	ob["dgv_anim"] = anim
	ob["dgv_chain"] = json.dumps (chain)
	ob["dgv_rest"] = 0.0
	return ob

def interp (t, T, X):
	if t <= T[0]: return X[0]
	for a, b, xa, xb in zip (T, T[1:], X, X[1:]):
		if t <= b: return xa + (xb - xa) * (t - a) / (b - a)
	return X[-1]

def chain_matrix (ob, s):
	M = Matrix.Identity (4)
	for st in json.loads (ob["dgv_chain"]):
		if 'deg' in st:
			a = math.radians (interp (s, st['t'], st['deg'])); O = B (st['ref'])
			M = M @ Matrix.Translation (O) @ Matrix.Rotation (-a, 4, B (st['axis'])) @ Matrix.Translation (-O)
		else: M = M @ Matrix.Translation (B (st['dir']) * interp (s, st['t'], st['m']))
	return M

def driven (ob, p):
	"""where a point of a moving part (given as the part is modelled) is at animation state s"""
	an = ob["dgv_anim"]
	q = B (p)
	return lambda s: B (L._hinge_matrix (ob, {an: s}) @ q)

def _angle (a, b, ax):
	return math.degrees (math.atan2 (ax.dot (a.cross (b)), a.dot (b)))

def _knots (ob):
	"""the states at which the part's motion starts, bends or stops"""
	t = list (ob["dgv_t"]) if "dgv_t" in ob else [0.0, 1.0]
	if "dgv_close" in ob: t += list (ob["dgv_close"])
	return sorted (set (round (x, 4) for x in t))

def _sample (ob, tol, solve):
	"""state knots dense enough that linear motion between them stays within tol of the true linkage:
	solve (T) -> (steps, error at s)"""
	K = _knots (ob)
	for n in range (3, 19):
		T = []
		for a, b in zip (K, K[1:]): T += [a + (b - a) * i / n for i in range (n)]
		T.append (K[-1])
		steps, err = solve (T)
		w = max (err (K[0] + (K[-1] - K[0]) * i / 200) for i in range (201))
		if w <= tol: break
	return steps, w

def _r (v, n=5): return [round (c, n) for c in v]

def jack (col, name, ob, F, M, axis, r=0.018, body='white', rod='chrome', n=14, tol=0.002):
	"""a hydraulic jack between a fixed pin F and a pin M on the moving part ob (M as ob is modelled), both square to
	`axis`: two objects, <name>_cyl (turns about F) and <name>_rod (slides in it)"""
	F = Vector (F); ax = Vector (axis).normalized (); m = driven (ob, M)
	flat = lambda v: v - ax * v.dot (ax)
	u0 = flat (m (0.0) - F).normalized ()
	ang = lambda s: _angle (u0, flat (m (s) - F), ax)
	ln = lambda s: flat (m (s) - F).length
	S = [i / 200 for i in range (201)]
	lo, hi = min (map (ln, S)), max (map (ln, S))
	def solve (T):
		A = [ang (t) for t in T]; X = [ln (t) - ln (0.0) for t in T]
		def err (s):
			a = math.radians (interp (s, T, A)); x = ln (0.0) + interp (s, T, X)
			return flat (m (s) - (F + (Matrix.Rotation (a, 3, ax) @ u0) * x)).length
		return ([{'ref': _r (F), 'axis': _r (ax), 't': _r (T, 4), 'deg': _r (A, 3)}, {'dir': _r (u0, 6), 't': _r (T, 4), 'm': _r (X)}], err)
	steps, w = _sample (ob, tol, solve)
	barrel = lo - 2.2 * r                                   # (the barrel ends behind the rod's eye when shortest)
	rodlen = lo - 1.4 * r
	over = barrel + rodlen - hi
	LINKS.append ('jack %-16s %-9s length %.3f to %.3f, rod still %.3f in the barrel, off its pin by up to %.1f mm, %d steps' % (name, ob["dgv_anim"], lo, hi, over, w * 1000, len (steps[0]['t']) - 1))
	if over < 0.5 * r: print ('JACK %s: the rod leaves its barrel: shortest %.3f longest %.3f' % (name, lo, hi))
	k = Kit ()
	k.eye (F, ax, 0.95 * r, 1.1 * r, 'steel')
	k.turn (F, u0, [(0.62 * r, 0.55 * r), (0.62 * r, 1.3 * r), (r, 1.7 * r)] + ([] if r < .02 else [(1.12 * r, 1.7 * r), (1.12 * r, 2.8 * r), (r, 2.8 * r)]) + [ (r, barrel - 2.1 * r, body), (1.14 * r, barrel - 2.1 * r),
	                (1.14 * r, barrel - 0.4 * r, 'steel'), (0.8 * r, barrel), (0.46 * r, barrel, 'dark')], n, 'steel')
	# (its two ports and the line between them)
	pv = ax.cross (u0)
	if r >= .016:
	 for h in (2.2 * r, barrel - 1.3 * r): k.cyl (F + u0 * h + pv * r * 0.9, F + u0 * h + pv * r * 1.55, 0.26 * r, 6, 'blue')
	 k.pipe ([F + u0 * (barrel - 1.3 * r) + pv * r * 1.4, F + u0 * (2.2 * r) + pv * r * 1.4], 0.14 * r, 6, 'steel')
	a = _steps (k.object (name + '_cyl', col), ob["dgv_anim"], steps[:1])
	k = Kit ()
	e = F + u0 * ln (0.0)
	k.eye (e, ax, 0.95 * r, 1.0 * r, 'steel')
	k.turn (e, -u0, [(0, 0.6 * r), (0.5 * r, 0.6 * r), (0.62 * r, 1.0 * r), (0.62 * r, 1.5 * r), (0.46 * r, 1.5 * r, 'steel'), (0.46 * r, rodlen - 0.05 * r), (0, rodlen)], n, rod)
	return a, _steps (k.object (name + '_rod', col), ob["dgv_anim"], steps)

def brace (col, name, ob, F, M, axis, L1, L2, side, make1, make2, tol=0.003):
	"""a folding brace: an upper link (length L1) from the fixed pin F, a lower one (L2) to the pin M on the moving
	part ob; side: which way the knee goes. make (kit, a, b, axis): builds a link between its pins at state 0.
	Two objects, <name>_up and <name>_lo"""
	F = Vector (F); ax = Vector (axis).normalized (); m = driven (ob, M)
	flat = lambda v: v - ax * v.dot (ax)
	def knee (s):
		d = flat (m (s) - F); D = d.length; e = d / D
		if D > L1 + L2: raise ValueError ('brace %s: too short at %.2f: %.3f > %.3f' % (name, s, D, L1 + L2))
		x = (D * D + L1 * L1 - L2 * L2) / (2 * D); h = math.sqrt (max (0.0, L1 * L1 - x * x))
		return F + e * x + ax.cross (e) * (h if side > 0 else -h)
	E0 = knee (0.0); u0 = (E0 - F); m0 = F + flat (m (0.0) - F); w0 = m0 - E0
	def un (T, f):
		out = [0.0]
		for t in T[1:]:
			a = f (t)
			while a - out[-1] > 180: a -= 360
			while a - out[-1] < -180: a += 360
			out.append (a)
		return out
	def solve (T):
		A = un (T, lambda s: _angle (u0, knee (s) - F, ax))
		C = un (T, lambda s: _angle (w0, flat (m (s) - F) + F - knee (s), ax) - _angle (u0, knee (s) - F, ax))
		def err (s):
			a = math.radians (interp (s, T, A)); c = math.radians (interp (s, T, C))
			return flat (m (s) - (F + Matrix.Rotation (a, 3, ax) @ (u0 + Matrix.Rotation (c, 3, ax) @ w0))).length
		return ([{'ref': _r (F), 'axis': _r (ax), 't': _r (T, 4), 'deg': _r (A, 3)}, {'ref': _r (E0), 'axis': _r (ax), 't': _r (T, 4), 'deg': _r (C, 3)}], err)
	steps, w = _sample (ob, tol, solve)
	LINKS.append ('brace %-15s %-9s knee from %s to %s, off its pin by up to %.1f mm, %d steps' % (name, ob["dgv_anim"], _r (E0, 2), _r (knee (1.0), 2), w * 1000, len (steps[0]['t']) - 1))
	k = Kit (); make1 (k, F, E0, ax); a = _steps (k.object (name + '_up', col), ob["dgv_anim"], steps[:1])
	k = Kit (); make2 (k, E0, m0, ax); b = _steps (k.object (name + '_lo', col), ob["dgv_anim"], steps)
	return a, b

def left (name): return re.sub (r'R(?=(_|$))', 'L', name)

def mirror (ob, col):
	"""the left-hand copy of a right-hand part of machinery, its motion included"""
	name = left (ob.name)
	if name == ob.name: raise ValueError ('no left-hand name for ' + name)
	bm = L.bm_of (ob)
	for v in bm.verts: v.co.x = -v.co.x
	bmesh.ops.reverse_faces (bm, faces=bm.faces)
	me = bpy.data.meshes.new (name); bm.normal_update (); bm.to_mesh (me); bm.free ()
	nb = bpy.data.objects.new (name, me); col.objects.link (nb)
	for m in ob.data.materials: me.materials.append (m)
	L.shade (nb, True, 38.0)
	for k in ob.keys (): nb[k] = ob[k]
	if "dgv_chain" in ob:
		ch = json.loads (ob["dgv_chain"])
		for st in ch:
			if 'deg' in st: st['ref'][0] *= -1; st['axis'] = [st['axis'][0], -st['axis'][1], -st['axis'][2]]
			else: st['dir'][0] *= -1
		nb["dgv_chain"] = json.dumps (ch)
	elif "dgv_anim" in ob:          # (as its panel's own left-hand copy)
		tw = bpy.data.objects.get (left (ob.get ("dgv_like", '')))
		if tw is None or tw.name == ob.get ("dgv_like"): raise ValueError ('%s: no left-hand part to move with' % name)
		for k in [k for k in nb.keys () if k.startswith ('dgv_')]: del nb[k]
		L.same_hinge (nb, tw)
		for k in ('dgv_class', 'dgv_mat', 'dgv_inside'):
			if k in nb: del nb[k]
		nb["dgv_like"] = tw.name; nb["dgv_mech"] = 1
	return nb
