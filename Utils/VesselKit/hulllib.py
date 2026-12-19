# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Whole-vessel geometry without Blender (DG-V M3, docs/superpowers/plans/2026-12-19-dgv-m3-hull.md).

A hull is made of sweeps: closed rings of points with the same count, joined ring to
ring by quads. The fuselage is a loft of cross-sections along z, a wing a loft of
airfoils along its span, a nozzle a lathe. Every vertex carries a uv in metres
(u: along the ring, v: along the sweep), so painted texture layers can be drawn in
real units; the atlas packing scales them later.

Frame: Orbiter's (left-handed: x right, y up, z forward; metres). Polygons are listed so that
the cross product of their edges, taken as numbers, points out of the surface, as in the stock
meshes.
"""

import math, os, sys
import numpy as np

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
import orbiter_msh as om


# ----------------------------------------------------------------------
# meshes

class Mesh:
	"""vertices (positions, uvs) and polygons (index lists, counter-clockwise seen from outside in a
	right-handed sense of the coordinates as given), each polygon with a tag"""
	def __init__ (self):
		self.v, self.uv, self.f, self.tag = [], [], [], []

	def add_v (self, p, uv=(0.0, 0.0)):
		self.v.append (tuple (float (c) for c in p)); self.uv.append ((float (uv[0]), float (uv[1])))
		return len (self.v) - 1

	def add_f (self, idx, tag=None):
		self.f.append (tuple (idx)); self.tag.append (tag)

	def extend (self, m, tag=None):
		n = len (self.v)
		self.v += m.v; self.uv += m.uv
		for f, t in zip (m.f, m.tag):
			self.f.append (tuple (i + n for i in f)); self.tag.append (t if tag is None else tag)
		return self

	def select (self, pred):
		"""a new mesh of the polygons whose tag passes pred (vertices compacted)"""
		out = Mesh (); remap = {}
		for f, t in zip (self.f, self.tag):
			if not pred (t): continue
			idx = []
			for i in f:
				if i not in remap: remap[i] = out.add_v (self.v[i], self.uv[i])
				idx.append (remap[i])
			out.add_f (idx, t)
		return out

	def split (self, pred):
		"""(polygons whose (centroid, tag) passes pred, the rest)"""
		V = np.array (self.v, float)
		keep = [pred (V[list (f)].mean (0), t) for f, t in zip (self.f, self.tag)]
		a, b = Mesh (), Mesh ()
		for out, want in ((a, True), (b, False)):
			remap = {}
			for f, t, k in zip (self.f, self.tag, keep):
				if k != want: continue
				idx = []
				for i in f:
					if i not in remap: remap[i] = out.add_v (self.v[i], self.uv[i])
					idx.append (remap[i])
				out.add_f (idx, t)
		return a, b

	def transformed (self, fn):
		m = Mesh (); m.v = [tuple (fn (np.array (p))) for p in self.v]; m.uv = list (self.uv); m.f = list (self.f); m.tag = list (self.tag)
		return m

	def mirrored_x (self):
		m = self.transformed (lambda p: (-p[0], p[1], p[2]))
		m.f = [tuple (reversed (f)) for f in m.f]
		return m

	def flipped (self):
		m = Mesh (); m.v = list (self.v); m.uv = list (self.uv); m.tag = list (self.tag)
		m.f = [tuple (reversed (f)) for f in self.f]
		return m

	def bounds (self):
		a = np.array (self.v); return a.min (0), a.max (0)

	def triangles (self):
		return sum (len (f) - 2 for f in self.f)


def _face_normal (P):
	n = np.zeros (3)
	for i in range (len (P)):
		a, b = P[i], P[(i + 1) % len (P)]
		n += np.cross (a, b)
	l = np.linalg.norm (n)
	return n / l if l > 1e-12 else None


def to_group (m, label, crease=40.0, uvscale=(1.0, 1.0), uvofs=(0.0, 0.0)):
	"""an om.Group: triangles in the stock meshes' order, normals smoothed across edges flatter than crease [deg]"""
	V = np.array (m.v, float)
	fn = [_face_normal (V[list (f)]) for f in m.f]
	cosc = math.cos (math.radians (crease))
	inc = [[] for _ in m.v]   # the faces about each vertex
	for k, f in enumerate (m.f):
		if fn[k] is None: continue
		for i in f: inc[i].append (k)
	g = om.Group (); g.label = label; g.mat = g.tex = -1; g.flag = 0
	g.vtx, g.tri = [], []
	key = {}
	def vert (i, k):
		# (the normal at vertex i seen from face k: the faces about i within the crease of face k,
		# weighted by their corner angles)
		acc = np.zeros (3)
		for j in inc[i]:
			if np.dot (fn[j], fn[k]) >= cosc:
				f = m.f[j]; q = f.index (i)
				a = V[f[q - 1]] - V[i]; b = V[f[(q + 1) % len (f)]] - V[i]
				la, lb = np.linalg.norm (a), np.linalg.norm (b)
				w = math.acos (max (-1.0, min (1.0, np.dot (a, b) / (la * lb)))) if la > 1e-12 and lb > 1e-12 else 0.0
				acc += fn[j] * w
		n = acc / np.linalg.norm (acc) if np.linalg.norm (acc) > 1e-12 else fn[k]
		u = m.uv[i][0] * uvscale[0] + uvofs[0]; v = m.uv[i][1] * uvscale[1] + uvofs[1]
		kk = (i, round (n[0], 3), round (n[1], 3), round (n[2], 3))
		if kk not in key:
			key[kk] = len (g.vtx)
			p = V[i]
			g.vtx.append ((p[0], p[1], p[2], n[0], n[1], n[2], u, v))
		return key[kk]
	for k, f in enumerate (m.f):
		if fn[k] is None: continue
		idx = [vert (i, k) for i in f]
		for t in range (1, len (idx) - 1):
			a, b, c = idx[0], idx[t], idx[t + 1]
			# (Orbiter's meshes keep (b - a) x (c - a), taken as numbers, pointing out of the surface)
			pa, pb, pc = (np.array (g.vtx[x][:3]) for x in (a, b, c))
			if np.linalg.norm (np.cross (pb - pa, pc - pa)) < 1e-9: continue
			g.tri.append ((a, b, c))
	return g


# ----------------------------------------------------------------------
# rings and sweeps

def fillet_polyline (pts, k=4, closed=False):
	"""points [(x, y, r)...]: each interior corner (or every corner, closed) rounded by an arc of
	radius r in k segments; every corner gives k + 1 points (all at the corner when r = 0), so that
	rings made from polylines of the same length have the same count. Returns [(x, y, corner index)]"""
	n = len (pts)
	out = []
	for i in range (n):
		x, y, r = pts[i]
		P = np.array ((x, y), float)
		inner = closed or 0 < i < n - 1
		if not inner:
			out.append ((P[0], P[1], i)); continue
		A = np.array (pts[(i - 1) % n][:2], float); C = np.array (pts[(i + 1) % n][:2], float)
		da, dc = A - P, C - P
		la, lc = np.linalg.norm (da), np.linalg.norm (dc)
		if r <= 0 or la < 1e-9 or lc < 1e-9:
			for _ in range (k + 1): out.append ((P[0], P[1], i))
			continue
		ua, uc = da / la, dc / lc
		th = math.acos (max (-1.0, min (1.0, float (np.dot (ua, uc)))))
		if th > math.pi - 1e-4:     # (straight: no corner)
			for _ in range (k + 1): out.append ((P[0], P[1], i))
			continue
		d = min (r / math.tan (th / 2), 0.45 * la, 0.45 * lc)
		rr = d * math.tan (th / 2)
		T1, T2 = P + ua * d, P + uc * d
		bis = (ua + uc); bis /= np.linalg.norm (bis)
		O = P + bis * (rr / math.sin (th / 2))
		a1 = math.atan2 (*(T1 - O)[::-1]); a2 = math.atan2 (*(T2 - O)[::-1])
		da_ = (a2 - a1 + math.pi) % (2 * math.pi) - math.pi
		for s in range (k + 1):
			a = a1 + da_ * s / k
			out.append ((O[0] + rr * math.cos (a), O[1] + rr * math.sin (a), i))
	return out


def half_section (pts, k=4):
	"""a cross-section's right half (x >= 0) from the top centre down to the bottom centre,
	[(x, y, r)], made a closed ring: [(x, y, seg)] where seg is the polyline edge the point lies on or
	after (the left side's segs are negative - 1 - seg)"""
	right = fillet_polyline (pts, k)
	left = [(-x, y, -1 - s) for x, y, s in reversed (right[1:-1])]
	return right + left


def sweep (rings, closed=True, cap0=False, cap1=False, tagf=None, uv_v=None):
	"""rings: a list of [(p (3), ring tag)] of equal length; quads from ring to ring. tagf (ring tag a, ring
	tag b, sweep index i, ring index j) -> the quad's tag. uv: u = arc length along the ring (from its
	first point), v = distance along the sweep (or uv_v[i])"""
	m = Mesh ()
	R = [np.array ([p for p, _ in r], float) for r in rings]
	n = len (R[0])
	assert all (len (r) == n for r in R)
	if uv_v is None:
		c = [r.mean (0) for r in R]
		uv_v = [0.0]
		for i in range (1, len (R)): uv_v.append (uv_v[-1] + float (np.linalg.norm (c[i] - c[i - 1])))
	ids = []
	for i, r in enumerate (R):
		u = 0.0; row = []
		for j in range (n):
			if j: u += float (np.linalg.norm (r[j] - r[j - 1]))
			row.append (m.add_v (r[j], (u, uv_v[i])))
		if closed:
			u += float (np.linalg.norm (r[0] - r[-1]))
			row.append (m.add_v (r[0], (u, uv_v[i])))   # (a seam column so that u runs on)
		ids.append (row)
	cols = n if closed else n - 1
	for i in range (len (R) - 1):
		for j in range (cols):
			jn = j + 1
			ta, tb = rings[i][j % n][1], rings[i][jn % n][1]
			t = tagf (ta, tb, i, j) if tagf else None
			m.add_f ((ids[i][j], ids[i][jn], ids[i + 1][jn], ids[i + 1][j]), t)
	for cap, i, rev in ((cap0, 0, True), (cap1, len (R) - 1, False)):
		if not cap: continue
		c = R[i].mean (0)
		ci = m.add_v (c, (0, 0))
		for j in range (n):
			a, b = ids[i][j], ids[i][(j + 1) % n] if not closed else ids[i][j + 1]
			m.add_f ((ci, b, a) if rev else (ci, a, b), cap if isinstance (cap, str) else 'cap')
	return m


def catmull (P, divs):
	"""a smooth path through the points P (n, d), each span cut into divs[i] (uniform Catmull-Rom; ends
	repeat). Returns (points, span index of each point, fraction)"""
	P = np.asarray (P, float)
	out, span = [], []
	for i in range (len (P) - 1):
		p0 = P[max (i - 1, 0)]; p1 = P[i]; p2 = P[i + 1]; p3 = P[min (i + 2, len (P) - 1)]
		nd = divs[i]
		for s in range (nd):
			t = s / nd
			t2, t3 = t * t, t * t * t
			q = 0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3)
			out.append (q); span.append (i)
	out.append (P[-1]); span.append (len (P) - 2)
	return np.array (out), span


def loft (stations, k=4, smooth=True):
	"""the fuselage: stations [{z, pts [(x, y, r)], div}] (pts: a half-section, top centre to bottom
	centre); between stations the section points move on smooth paths (smooth) or straight lines.
	Returns (mesh, z of each ring); quad tags (seg, z mid, side) with side +1 right, -1 left"""
	secs = [half_section (s['pts'], k) for s in stations]
	n = len (secs[0])
	assert all (len (s) == n for s in secs), 'every station needs the same number of points'
	zs = [s['z'] for s in stations]
	divs = [max (1, int (s.get ('div', 1))) for s in stations[:-1]]
	tracks = np.array ([[(x, y, z) for x, y, _ in sec] for sec, z in zip (secs, zs)])   # (stations, n, 3)
	# (a span between two stations both marked smooth follows a Catmull-Rom path through the smooth
	# run's stations; any other span is straight)
	sm = [bool (s.get ('smooth', False)) and smooth for s in stations]
	rings_p = []
	for j in range (n):
		path = []
		i = 0
		while i < len (zs) - 1:
			if sm[i] and sm[i + 1]:
				e = i + 1
				while e + 1 < len (zs) and sm[e + 1]: e += 1
				pts, _ = catmull (tracks[i:e + 1, j, :], divs[i:e])
				path.extend (pts[:-1]); i = e
			else:
				for s in range (divs[i]): path.append (tracks[i, j] + (tracks[i + 1, j] - tracks[i, j]) * s / divs[i])
				i += 1
		path.append (tracks[-1, j])
		rings_p.append (np.array (path))
	nr = len (rings_p[0])
	segs = [s for _, _, s in secs[0]]
	rings = [[(rings_p[j][i], segs[j]) for j in range (n)] for i in range (nr)]
	zr = [float (rings_p[0][i][2]) for i in range (nr)]
	def tagf (ta, tb, i, j):
		# (a quad lies on the polyline edge after the lower of its two corners; the left side's corners
		# are stored as -1 - corner)
		side = 1 if ta >= 0 and tb >= 0 else -1
		ca = ta if ta >= 0 else -1 - ta
		cb = tb if tb >= 0 else -1 - tb
		return ('fus', min (ca, cb), 0.5 * (zr[i] + zr[i + 1]), side)
	return sweep (rings, closed=True, tagf=tagf), zr


def airfoil (chord, t, le=0.12, te=0.8, r=0.0, k=2):
	"""a rugged symmetric wing section in its own (c, y) plane: c 0 at the leading edge .. chord at the
	trailing edge, a flat top between le and te fractions, wedges before and after; r rounds the corners.
	Returns a closed ring [(c, y, seg)] starting at the trailing edge, over the top"""
	h = t / 2
	pts = [(chord, 0.0, 0.0), (te * chord, h, r), (le * chord, h, r), (0.0, 0.0, r * 0.5), (le * chord, -h, r), (te * chord, -h, r)]
	return fillet_polyline (pts, k, closed=True)


def wing (sections, tag='wing', cap_root=True, cap_tip=True):
	"""sections [{pos (leading edge, 3), chord, t, dir (chord direction, default -z), up (default +y),
	le, te, r}] from root to tip"""
	rings = []
	for s in sections:
		d = np.array (s.get ('dir', (0, 0, -1)), float); d /= np.linalg.norm (d)
		up = np.array (s.get ('up', (0, 1, 0)), float); up -= d * np.dot (up, d); up /= np.linalg.norm (up)
		le = np.array (s['pos'], float)
		ring = airfoil (s['chord'], s['t'], s.get ('le', 0.12), s.get ('te', 0.8), s.get ('r', 0.0))
		rings.append ([(le + d * c + up * y, sg) for c, y, sg in ring])
	m = sweep (rings, closed=True, cap0='root' if cap_root else False, cap1='tip' if cap_tip else False,
		tagf=lambda a, b, i, j: (tag, i, j))
	# (a wing given root to tip along +x turns the right way; one along -x is the mirror)
	return m


def lathe (profile, n=32, axis_pos=(0, 0, 0), axis='z', tag='lathe', cap0=False, cap1=False, a0=0.0, a1=360.0):
	"""a surface of revolution: profile [(r, s)] along the axis (s) at radius r"""
	O = np.array (axis_pos, float)
	full = abs (a1 - a0) >= 359.999
	m_ = n if full else n + 1
	rings = []
	for r, s in profile:
		ring = []
		for i in range (m_):
			a = math.radians (a0 + (a1 - a0) * i / n)
			if axis == 'z': p = O + (r * math.cos (a), r * math.sin (a), s)
			elif axis == 'x': p = O + (s, r * math.cos (a), r * math.sin (a))
			else: p = O + (r * math.sin (a), s, r * math.cos (a))
			ring.append ((p, 0))
		rings.append (ring)
	m = sweep (rings, closed=full, cap0=cap0, cap1=cap1, tagf=lambda a, b, i, j: (tag, i, j))
	# (rings turning counter-clockwise about +z, swept toward +s, face inward: turn them out)
	return m.flipped () if axis in ('z', 'x') else m


def box (c, size, tag='box'):
	c = np.array (c, float); h = np.array (size, float) / 2
	m = Mesh ()
	P = [c + h * np.array (s) for s in ((-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1), (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1))]
	ids = [m.add_v (p) for p in P]
	for f in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (0, 4, 7, 3)):
		m.add_f ([ids[i] for i in f], tag)
	return m


def orient (m, ref=None):
	"""m with its polygons turned to face away from ref (default: the vertices' mean) on the whole, for
	solids that are roughly convex about ref"""
	V = np.array (m.v, float)
	c = V.mean (0) if ref is None else np.array (ref, float)
	acc = 0.0
	for f in m.f:
		P = V[list (f)]
		n = np.zeros (3)
		for i in range (len (P)): n += np.cross (P[i], P[(i + 1) % len (P)])
		acc += float (np.dot (n, P.mean (0) - c))
	return m if acc >= 0 else m.flipped ()


def thicken (m, t, tag_in=None, tag_edge=None):
	"""a sheet given a thickness t behind its faces (against their normals), with its open edges closed"""
	V = np.array (m.v, float)
	vn = np.zeros_like (V)
	for f in m.f:
		n = _face_normal (V[list (f)])
		if n is None: continue
		for i in f: vn[i] += n
	l = np.linalg.norm (vn, axis=1); l[l < 1e-12] = 1
	vn /= l[:, None]
	out = Mesh ().extend (m)
	n0 = len (out.v)
	for i, p in enumerate (V): out.add_v (p - vn[i] * t, m.uv[i])
	for f, tg in zip (m.f, m.tag): out.add_f ([n0 + i for i in reversed (f)], tag_in or tg)
	edges = {}
	for f in m.f:
		for a, b in zip (f, f[1:] + f[:1]): edges[(a, b)] = edges.get ((a, b), 0) + 1
	for (a, b) in edges:
		if (b, a) in edges: continue
		out.add_f ((b, a, n0 + a, n0 + b), tag_edge or 'edge')
	return out


def rotate (m, ref, axis, deg):
	"""m turned about the axis through ref by deg (right hand about axis in the coordinates as given)"""
	ax = np.array (axis, float); ax /= np.linalg.norm (ax)
	a = math.radians (deg); c, s = math.cos (a), math.sin (a)
	K = np.array (((0, -ax[2], ax[1]), (ax[2], 0, -ax[0]), (-ax[1], ax[0], 0)))
	R = np.eye (3) + s * K + (1 - c) * K @ K
	O = np.array (ref, float)
	return m.transformed (lambda p: O + R @ (p - O))


def translate (m, d):
	d = np.array (d, float); return m.transformed (lambda p: p + d)


# ----------------------------------------------------------------------
# writing

def write (path, groups, materials, textures=()):
	"""groups [(label, mesh, material name, texture index or -1, crease, flag)] -> a .msh"""
	mf = om.MeshFile ()
	mats = {}
	for name, (d, s, power, e) in materials.items ():
		mt = om.Material (name)
		mt.diffuse = list (d); mt.ambient = list (d); mt.specular = list (s); mt.power = power; mt.emissive = list (e)
		mats[name] = len (mf.materials); mf.materials.append (mt)
	mf.textures = [(t, '') for t in textures]
	ntri = 0
	for label, mesh, mat, tex, crease, flag in groups:
		g = to_group (mesh, label, crease)
		if not g.tri: continue
		g.mat = mats[mat]; g.tex = tex; g.flag = flag
		if len (g.vtx) > 65000: raise SystemExit ('%s: %d vertices' % (label, len (g.vtx)))
		mf.groups.append (g); ntri += len (g.tri)
	om.write_msh (path, mf)
	return ntri, [g.label for g in mf.groups]
