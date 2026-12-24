# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Whole-vessel geometry without Blender (DG-V M3, docs/superpowers/plans/2026-12-19-dgv-m3-hull.md).

A hull is made of sweeps: closed rings of points with the same count, joined ring to
ring by quads, or of a blended body's skins: a height over a plan form (field_skin). The fuselage is a loft of cross-sections along z, a wing a loft of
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
	"""vertices (position, uv [m] in the chart of the polygons that use it, a surface parameter pair
	for the painter) and polygons (index lists; each with a tag and the name of its texture chart)"""
	def __init__ (self):
		self.v, self.uv, self.pr, self.f, self.tag, self.ch = [], [], [], [], [], []

	def add_v (self, p, uv=(0.0, 0.0), pr=(0.0, 0.0)):
		self.v.append ((float (p[0]), float (p[1]), float (p[2]))); self.uv.append ((float (uv[0]), float (uv[1])))
		self.pr.append ((float (pr[0]), float (pr[1])))
		return len (self.v) - 1

	def add_f (self, idx, tag=None, ch=None):
		self.f.append (tuple (idx)); self.tag.append (tag); self.ch.append (ch)

	def copy (self):
		m = Mesh (); m.v = list (self.v); m.uv = list (self.uv); m.pr = list (self.pr)
		m.f = list (self.f); m.tag = list (self.tag); m.ch = list (self.ch)
		return m

	def extend (self, m, tag=None):
		n = len (self.v)
		self.v += m.v; self.uv += m.uv; self.pr += m.pr
		for f, t, c in zip (m.f, m.tag, m.ch):
			self.f.append (tuple (i + n for i in f)); self.tag.append (t if tag is None else tag); self.ch.append (c)
		return self

	def chart (self, name, pred=None):
		"""the polygons (those whose tag passes pred) given to the texture chart name; returns self"""
		self.ch = [name if (pred is None or pred (t)) else c for t, c in zip (self.tag, self.ch)]
		return self

	def _pick (self, keep):
		out = Mesh (); remap = {}
		for f, t, c, k in zip (self.f, self.tag, self.ch, keep):
			if not k: continue
			idx = []
			for i in f:
				if i not in remap: remap[i] = out.add_v (self.v[i], self.uv[i], self.pr[i])
				idx.append (remap[i])
			out.add_f (idx, t, c)
		return out

	def select (self, pred):
		"""a new mesh of the polygons whose tag passes pred (vertices compacted)"""
		return self._pick ([bool (pred (t)) for t in self.tag])

	def split (self, pred):
		"""(polygons whose (centroid, tag) passes pred, the rest)"""
		V = np.array (self.v, float)
		keep = [bool (pred (V[list (f)].mean (0), t)) for f, t in zip (self.f, self.tag)]
		return self._pick (keep), self._pick ([not k for k in keep])

	def transformed (self, fn):
		m = self.copy (); m.v = [tuple (float (c) for c in fn (np.array (p))) for p in self.v]
		return m

	def mirrored_x (self):
		m = self.copy (); m.v = [(-p[0], p[1], p[2]) for p in self.v]
		m.f = [tuple (reversed (f)) for f in m.f]
		return m

	def flipped (self):
		m = self.copy (); m.f = [tuple (reversed (f)) for f in self.f]
		return m

	def uv_planar (self, O, U, V):
		"""uv from the positions: ((p - O) . U, (p - O) . V) [m]; returns self"""
		O, U, V = (np.array (a, float) for a in (O, U, V))
		P = np.array (self.v, float).reshape (-1, 3) - O
		self.uv = [(float (a), float (b)) for a, b in zip (P @ U, P @ V)]
		return self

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


def to_group (m, label, crease=40.0, layout=None):
	"""an om.Group: triangles in the stock meshes' order ((b - a) x (c - a) out of the surface), normals
	smoothed across edges flatter than crease [deg] between polygons that meet at a position (whether
	or not they share the vertex). layout {chart: (M 2x2, t)}: a polygon's uv [m] -> texture coordinates"""
	g = om.Group (); g.label = label; g.mat = g.tex = -1; g.flag = 0
	g.vtx, g.tri = [], []
	if not m.f: return g
	V = np.array (m.v, float); UV = np.array (m.uv, float)
	tv, tf = [], []
	for k, f in enumerate (m.f):
		for t in range (1, len (f) - 1): tv.append ((f[0], f[t], f[t + 1])); tf.append (k)
	tv = np.array (tv, int); tf = np.array (tf, int)
	A, B, C = V[tv[:, 0]], V[tv[:, 1]], V[tv[:, 2]]
	N = np.cross (B - A, C - A); l = np.linalg.norm (N, axis=1)
	ok = l > 1e-9
	tv, tf, N, l = tv[ok], tf[ok], N[ok], l[ok]
	N /= l[:, None]
	nt = len (tv)
	if not nt: return g
	_, pid = np.unique (np.round (V / 2e-5).astype (np.int64), axis=0, return_inverse=True)
	pid = pid.reshape (-1)
	# corners: (triangle, vertex), weighted by the corner's angle
	ct = np.repeat (np.arange (nt), 3); cv = tv.reshape (-1)
	P0 = V[cv]; P1 = V[np.roll (tv, -1, 1).reshape (-1)]; P2 = V[np.roll (tv, 1, 1).reshape (-1)]
	a, b = P1 - P0, P2 - P0
	cosang = (a * b).sum (1) / np.maximum (np.linalg.norm (a, axis=1) * np.linalg.norm (b, axis=1), 1e-20)
	w = np.arccos (np.clip (cosang, -1, 1))
	cp = pid[cv]
	order = np.argsort (cp, kind='stable')
	sp, st, sw = cp[order], ct[order], w[order]
	acc = N[st] * sw[:, None]
	cosc = math.cos (math.radians (crease))
	s = 1
	while True:
		same = sp[s:] == sp[:-s]
		if not same.any (): break
		i = np.nonzero (same)[0]; j = i + s
		sm = (N[st[i]] * N[st[j]]).sum (1) >= cosc
		i, j = i[sm], j[sm]
		np.add.at (acc, i, N[st[j]] * sw[j][:, None])
		np.add.at (acc, j, N[st[i]] * sw[i][:, None])
		s += 1
	la = np.linalg.norm (acc, axis=1)
	nrm = np.where ((la > 1e-12)[:, None], acc / np.maximum (la, 1e-12)[:, None], N[st])
	cn = np.empty_like (nrm); cn[order] = nrm
	cuv = UV[cv].copy ()
	if layout is not None:
		chs = [m.ch[k] for k in tf]
		for name in sorted (set (chs), key=lambda x: (x is None, x or '')):
			if name is None or name not in layout: continue
			M, t = layout[name]
			sel = np.repeat (np.array ([c == name for c in chs]), 3)
			cuv[sel] = cuv[sel] @ np.array (M, float).T + np.array (t, float)
	key = np.concatenate ((cp[:, None].astype (float), np.round (cn, 3), np.round (cuv, 6)), 1)
	uq, first, inv = np.unique (key, axis=0, return_index=True, return_inverse=True)
	inv = inv.reshape (-1)
	# (vertices in the order of their first use)
	rank = np.argsort (np.argsort (first, kind='stable'), kind='stable')
	firsts = np.sort (first)
	for c in firsts:
		p = V[cv[c]]; n = cn[c]; t = cuv[c]
		g.vtx.append ((p[0], p[1], p[2], n[0], n[1], n[2], t[0], t[1]))
	idx = rank[inv].reshape (-1, 3)
	g.tri = [tuple (int (x) for x in r) for r in idx]
	return g


# ----------------------------------------------------------------------
# rings and sweeps

def fillet_polyline (pts, k=4, closed=False):
	"""points [(x, y, r)...]: each interior corner (or every corner, closed) rounded by an arc of
	radius r in k segments; every corner gives k + 1 points (all at the corner when r = 0), so that
	rings made from polylines of the same length have the same count. Returns [(x, y, s)]: s is the
	corner's index, running from -0.2 to +0.2 about it across its arc"""
	n = len (pts)
	out = []
	for i in range (n):
		x, y, r = pts[i]
		P = np.array ((x, y), float)
		inner = closed or 0 < i < n - 1
		if not inner:
			out.append ((P[0], P[1], float (i))); continue
		A = np.array (pts[(i - 1) % n][:2], float); C = np.array (pts[(i + 1) % n][:2], float)
		da, dc = A - P, C - P
		la, lc = np.linalg.norm (da), np.linalg.norm (dc)
		flat = r <= 0 or la < 1e-9 or lc < 1e-9
		if not flat:
			ua, uc = da / la, dc / lc
			th = math.acos (max (-1.0, min (1.0, float (np.dot (ua, uc)))))
			flat = th > math.pi - 1e-4
		if flat:
			for s in range (k + 1): out.append ((P[0], P[1], i - 0.2 + 0.4 * s / k))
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
			out.append ((O[0] + rr * math.cos (a), O[1] + rr * math.sin (a), i - 0.2 + 0.4 * s / k))
	return out


def sweep (rings, closed=True, cap0=False, cap1=False, tagf=None, uv_v=None, prs=None):
	"""rings: a list of [(p (3), ring tag)] of equal length; quads from ring to ring. tagf (ring tag a, ring
	tag b, sweep index i, ring index j) -> the quad's tag. uv: u = arc length along the ring (from its
	first point), v = distance along the sweep (or uv_v[i]). prs[i][j]: the painter's parameter pairs"""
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
			row.append (m.add_v (r[j], (u, uv_v[i]), prs[i][j] if prs else (j, i)))
		if closed:
			u += float (np.linalg.norm (r[0] - r[-1]))
			row.append (m.add_v (r[0], (u, uv_v[i]), prs[i][0] if prs else (n, i)))   # (a seam column so that u runs on)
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
		# (the cap's uv: its own plane, about the centre)
		e1 = R[i][0] - c; e1 /= max (np.linalg.norm (e1), 1e-12)
		nn = _face_normal (R[i]); nn = nn if nn is not None else np.array ((0, 0, 1.0))
		e2 = np.cross (nn, e1)
		ci = m.add_v (c, (0, 0))
		cid = [m.add_v (p, (float ((p - c) @ e1), float ((p - c) @ e2))) for p in R[i]]
		for j in range (n):
			a, b = cid[j], cid[(j + 1) % n]
			if not closed and j == n - 1: break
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


def loft (stations, k=4, smooth=True, tag='fus'):
	"""the fuselage's right half (mirror it for the left): stations [{z, pts [(x, y, r)], div}] (pts: a
	half-section, top centre to bottom centre); between stations the section points move on smooth paths
	(stations marked smooth) or straight lines. Returns (mesh, z of each ring); quad tags (tag, seg, z mid):
	seg is the polyline edge the quad lies on (a corner's arc belongs half to each side: s rounds to the
	edge). The painter's parameters: (s, z) with s the section coordinate (corner index, see fillet_polyline)"""
	secs = [fillet_polyline (s['pts'], k) for s in stations]
	n = len (secs[0])
	assert all (len (s) == n for s in secs), 'every station needs the same number of points'
	zs = [s['z'] for s in stations]
	divs = [max (1, int (s.get ('div', 1))) for s in stations[:-1]]
	tracks = np.array ([[(x, y, z) for x, y, _ in sec] for sec, z in zip (secs, zs)])   # (stations, n, 3)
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
	ss = [s for _, _, s in secs[0]]
	rings = [[(rings_p[j][i], ss[j]) for j in range (n)] for i in range (nr)]
	zr = [float (rings_p[0][i][2]) for i in range (nr)]
	prs = [[(ss[j], zr[i]) for j in range (n)] for i in range (nr)]
	def tagf (sa, sb, i, j):
		return (tag, int (math.floor (0.5 * (sa + sb) + 1e-9)), 0.5 * (zr[i] + zr[i + 1]))
	# (v: the station's z, so that the chart is true along the hull)
	m = sweep (rings, closed=False, tagf=tagf, uv_v=[-z for z in zr], prs=prs)
	return m, zr


def airfoil (chord, t, fh=1.0, nose=0.10, aft=0.55, te=0.12, kn=7):
	"""a rugged wing section in its own (c, y) plane: an elliptical nose over the first nose of the chord, a
	slab to aft, then a taper to te x t at the trailing edge; cut off at fh of the chord (a hinge line).
	Returns the open polyline [(c, y, s)] from the cut's upper corner around the nose to its lower corner;
	s: the chord fraction, positive on top, negative below"""
	def half (f):
		if f < nose: return math.sqrt (max (0.0, 1 - (1 - f / nose) ** 2))
		if f <= aft: return 1.0
		return 1.0 + (te - 1.0) * (f - aft) / (1.0 - aft)
	fs = [nose * (1 - math.cos (0.5 * math.pi * i / kn)) for i in range (kn + 1)]   # (close at the nose)
	fs += [f for f in (0.3, aft) if nose < f < fh - 1e-6] + [fh]
	top = [(f * chord, 0.5 * t * half (f), f) for f in fs]
	return top[::-1] + [(c, -y, -s) for c, y, s in top[1:]]


def wing (sections, tag='wing', cap_root=True, cap_tip=True, base=True):
	"""sections [{pos (leading edge, 3), chord, t, dir (chord direction, default -z), up (default +y),
	fh, nose, aft, te, span (the painter's second parameter)}] from root to tip. Quad tags (tag, 'top' | 'le' | 'bot' |
	'base'); parameters (s, span)"""
	rings, prs = [], []
	for q, s in enumerate (sections):
		d = np.array (s.get ('dir', (0, 0, -1)), float); d /= np.linalg.norm (d)
		up = np.array (s.get ('up', (0, 1, 0)), float); up -= d * np.dot (up, d); up /= np.linalg.norm (up)
		le = np.array (s['pos'], float)
		ring = airfoil (s['chord'], s['t'], s.get ('fh', 1.0), s.get ('nose', 0.10), s.get ('aft', 0.55), s.get ('te', 0.12), s.get ('kn', 7))
		rings.append ([(le + d * c + up * y, sg) for c, y, sg in ring])
		prs.append ([(sg, s.get ('span', q)) for c, y, sg in ring])
	def tagf (sa, sb, i, j):
		sm = 0.5 * (sa + sb)
		return (tag, 'le' if abs (sm) < 0.045 else 'top' if sm > 0 else 'bot')
	m = sweep (rings, closed=False, cap0=False, cap1=False, tagf=tagf, prs=prs)
	if base:   # (the cut's face, closing the section)
		ids = []
		for i, r in enumerate (rings):
			a, b = np.array (r[-1][0]), np.array (r[0][0])
			h = float (np.linalg.norm (b - a))
			ids.append ((m.add_v (a, (0, m.uv[i * len (r)][1])), m.add_v (b, (h, m.uv[i * len (r)][1]))))
		for i in range (len (rings) - 1):
			m.add_f ((ids[i][0], ids[i][1], ids[i + 1][1], ids[i + 1][0]), (tag, 'base'))
	for cap, i, rev in ((cap_root, 0, True), (cap_tip, len (rings) - 1, False)):
		if not cap: continue
		R = np.array ([p for p, _ in rings[i]])
		c = R.mean (0)
		d = R[0] - R[len (R) // 2]; d /= np.linalg.norm (d)
		nn = _face_normal (R); e2 = np.cross (nn, d)
		ci = m.add_v (c, (0, 0))
		cid = [m.add_v (p, (float ((p - c) @ d), float ((p - c) @ e2))) for p in R]
		for j in range (len (R)):
			a, b = cid[j], cid[(j + 1) % len (R)]
			m.add_f ((ci, b, a) if rev else (ci, a, b), (tag, 'end'))
	return m


def lathe (profile, n=32, axis_pos=(0, 0, 0), axis='z', tag='lathe', cap0=False, cap1=False, a0=0.0, a1=360.0):
	"""a surface of revolution: profile [(r, s)] along the axis (s) at radius r. uv: (arc length about the
	axis at the largest radius, length along the profile); parameters (angle [deg], profile index)"""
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
	uv_v = [0.0]
	for (r0, s0), (r1, s1) in zip (profile, profile[1:]): uv_v.append (uv_v[-1] + math.hypot (r1 - r0, s1 - s0))
	prs = [[(a0 + (a1 - a0) * i / n, q) for i in range (m_)] for q in range (len (profile))]
	m = sweep (rings, closed=full, cap0=cap0, cap1=cap1, tagf=lambda a, b, i, j: (tag, i, j), uv_v=uv_v, prs=prs)
	# (u: the same for every ring, so that the chart is a rectangle)
	rmax = max (r for r, _ in profile)
	cnt = m_ + (1 if full else 0)
	for q in range (len (profile)):
		for i in range (cnt):
			k = q * cnt + i
			m.uv[k] = (math.radians (abs (a1 - a0)) * rmax * i / n, m.uv[k][1])
			if full and i == cnt - 1: m.pr[k] = (a0 + (a1 - a0), q)
	# (rings turning counter-clockwise about +z, swept toward +s, face inward: turn them out)
	return m.flipped () if axis in ('z', 'x') else m


def box (c, size, tag='box'):
	"""a box; each face's uv its own plane [m]"""
	c = np.array (c, float); h = np.array (size, float) / 2
	m = Mesh ()
	P = [c + h * np.array (s) for s in ((-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1), (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1))]
	u0 = 0.0
	for f in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (0, 4, 7, 3)):
		Q = [P[i] for i in f]
		w = float (np.linalg.norm (Q[1] - Q[0])); hh = float (np.linalg.norm (Q[3] - Q[0]))
		ids = [m.add_v (q, uv) for q, uv in zip (Q, ((u0, 0), (u0 + w, 0), (u0 + w, hh), (u0, hh)))]
		m.add_f (ids, tag); u0 += w + 0.02
	return m


def orient (m, ref=None, inward=False):
	"""m with its polygons turned to face away from ref (default: the vertices' mean) on the whole (toward
	it: inward), for solids and sheets that are roughly convex about ref"""
	V = np.array (m.v, float)
	c = V.mean (0) if ref is None else np.array (ref, float)
	acc = 0.0
	for f in m.f:
		P = V[list (f)]
		n = np.zeros (3)
		for i in range (len (P)): n += np.cross (P[i], P[(i + 1) % len (P)])
		acc += float (np.dot (n, P.mean (0) - c))
	return m if (acc >= 0) != inward else m.flipped ()


def face_dir (m, d):
	"""m with its polygons turned to face along d on the whole (sheets)"""
	V = np.array (m.v, float); d = np.array (d, float)
	acc = 0.0
	for f in m.f:
		P = V[list (f)]
		n = np.zeros (3)
		for i in range (len (P)): n += np.cross (P[i], P[(i + 1) % len (P)])
		acc += float (np.dot (n, d))
	return m if acc >= 0 else m.flipped ()


def vertex_normals (m):
	V = np.array (m.v, float).reshape (-1, 3)
	_, pid = np.unique (np.round (V / 2e-5).astype (np.int64), axis=0, return_inverse=True)
	pid = pid.reshape (-1)
	acc = np.zeros ((pid.max () + 1 if len (pid) else 0, 3))
	for f in m.f:
		n = _face_normal (V[list (f)])
		if n is None: continue
		for i in f: acc[pid[i]] += n
	vn = acc[pid]
	l = np.linalg.norm (vn, axis=1); l[l < 1e-12] = 1
	return vn / l[:, None]


def thicken (m, t, tag_in=None, tag_edge=None, ch_in=None, ch_edge=None):
	"""a sheet given a thickness t behind its faces (against their normals), with its open edges closed.
	The back keeps the front's uv (give it its own chart with ch_in); the edges' uv: (length along the edge, depth)"""
	V = np.array (m.v, float)
	vn = vertex_normals (m)
	out = m.copy ()
	n0 = len (out.v)
	for i, p in enumerate (V): out.add_v (p - vn[i] * t, m.uv[i], m.pr[i])
	for f, tg, c in zip (m.f, m.tag, m.ch): out.add_f ([n0 + i for i in reversed (f)], tag_in or tg, ch_in or c)
	_, pid = np.unique (np.round (V / 2e-5).astype (np.int64), axis=0, return_inverse=True)
	pid = pid.reshape (-1)
	edges = {}
	for f in m.f:
		for a, b in zip (f, f[1:] + f[:1]):
			if pid[a] != pid[b]: edges[(pid[a], pid[b])] = (a, b)
	u = 0.0
	for (pa, pb), (a, b) in edges.items ():
		if (pb, pa) in edges: continue
		l = float (np.linalg.norm (V[a] - V[b]))
		ids = [out.add_v (V[b], (u, 0)), out.add_v (V[a], (u + l, 0)), out.add_v (V[a] - vn[a] * t, (u + l, t)), out.add_v (V[b] - vn[b] * t, (u, t))]
		out.add_f (ids, tag_edge or 'edge', ch_edge)
		u += l
	return out


def offset (m, d):
	"""m with every vertex moved d along its (position-shared) normal"""
	vn = vertex_normals (m)
	o = m.copy (); o.v = [tuple (np.array (p) + vn[i] * d) for i, p in enumerate (m.v)]
	return o


def rotate (m, ref, axis, deg):
	"""m turned about the axis through ref by deg (right hand about axis in the coordinates as given)"""
	ax = np.array (axis, float); ax /= np.linalg.norm (ax)
	a = math.radians (deg); c, s = math.cos (a), math.sin (a)
	K = np.array (((0, -ax[2], ax[1]), (ax[2], 0, -ax[0]), (-ax[1], ax[0], 0)))
	R = np.eye (3) + s * K + (1 - c) * K @ K
	O = np.array (ref, float)
	o = m.copy ()
	if m.v: o.v = [tuple (r) for r in ((np.array (m.v, float) - O) @ R.T + O).tolist ()]
	return o


def translate (m, d):
	o = m.copy (); d = np.array (d, float)
	if m.v: o.v = [tuple (r) for r in (np.array (m.v, float) + d).tolist ()]
	return o


def frame (axis, hint=(0, 0, 1)):
	"""(U, V, W): W along axis, U as near hint as may be, V = W x U"""
	W = np.array (axis, float); W /= np.linalg.norm (W)
	U = np.array (hint, float); U = U - W * (U @ W)
	if np.linalg.norm (U) < 1e-6: U = np.array ((1.0, 0, 0)) - W * W[0]
	U /= np.linalg.norm (U)
	return U, np.cross (W, U), W


def align (m, O, U, V, W):
	"""m (modelled about the origin with its axes x, y, z) placed at O with x -> U, y -> V, z -> W"""
	R = np.array ((U, V, W), float).T; O = np.array (O, float)
	o = m.copy ()
	if m.v: o.v = [tuple (r) for r in (np.array (m.v, float) @ R.T + O).tolist ()]
	if np.linalg.det (R) < 0: o.f = [tuple (reversed (f)) for f in o.f]
	return o


def tube (path, r, n=8, tag='tube', caps=True):
	"""a round tube of radius r along the points of path"""
	P = np.array (path, float)
	T = np.gradient (P, axis=0); T /= np.linalg.norm (T, axis=1)[:, None]
	U, V, _ = frame (T[0], (0, 1, 0) if abs (T[0][1]) < 0.9 else (1, 0, 0))
	rings = []
	for i in range (len (P)):
		U = U - T[i] * (U @ T[i]); U /= np.linalg.norm (U); V = np.cross (T[i], U)
		rings.append ([(P[i] + r * (math.cos (2 * math.pi * j / n) * U + math.sin (2 * math.pi * j / n) * V), 0) for j in range (n)])
	m = sweep (rings, closed=True, cap0=caps, cap1=caps, tagf=lambda a, b, i, j: tag)
	return orient (m, P.mean (0) if len (P) == 2 else None) if len (P) == 2 else _tube_out (m, P, rings)

def _tube_out (m, P, rings):
	# (a bent tube is not convex about a point: test the first band against the path)
	V = np.array (m.v, float); f = m.f[0]
	n = _face_normal (V[list (f)]); c = V[list (f)].mean (0)
	return m if n @ (c - P[0]) >= 0 else m.flipped ()


def rrect (w, h, r, k=3):
	"""a rounded rectangle about the origin, counter-clockwise: [(x, y)]"""
	return [(x, y) for x, y, _ in fillet_polyline ([(w / 2, -h / 2, r), (w / 2, h / 2, r), (-w / 2, h / 2, r), (-w / 2, -h / 2, r)], k, closed=True)] if r > 0 else \
		[(w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2), (-w / 2, -h / 2)]


def ngon (r, n=16, ry=None):
	return [(r * math.cos (2 * math.pi * i / n), (ry or r) * math.sin (2 * math.pi * i / n)) for i in range (n)]


def plate (poly, O, U, V, tag='plate'):
	"""the flat polygon poly [(u, v)] in the plane (O; U, V) as a fan about its centre, facing U x V"""
	O, U, V = (np.array (a, float) for a in (O, U, V))
	m = Mesh ()
	c = np.mean (np.array (poly, float), 0)
	ci = m.add_v (O + U * c[0] + V * c[1], c)
	ids = [m.add_v (O + U * a + V * b, (a, b)) for a, b in poly]
	for j in range (len (ids)): m.add_f ((ci, ids[j], ids[(j + 1) % len (ids)]), tag)
	return face_dir (m, np.cross (U, V))


def prism (poly, O, U, V, h, tag='prism'):
	"""the polygon poly in the plane (O; U, V) extruded by h along U x V: a closed solid"""
	W = np.cross (np.array (U, float), np.array (V, float))
	top = plate (poly, np.array (O, float) + W * h, U, V, tag)
	bot = plate (poly, O, U, V, tag).flipped ()
	loop = [np.array (O, float) + np.array (U, float) * a + np.array (V, float) * b for a, b in poly]
	side = wall ([loop], W * h, tag, inward=False)
	return Mesh ().extend (top).extend (bot).extend (side)


# ----------------------------------------------------------------------
# blended bodies: a skin as a height y (x, z) over a plan form

def smin (a, b, k):
	"""the smaller of a and b, the corner between them rounded over the range k (a soft radius where two
	panels meet); arrays broadcast"""
	k = np.maximum (k, 1e-9)
	h = np.maximum (k - np.abs (a - b), 0.0) / k
	return np.minimum (a, b) - h * h * k * 0.25

def smax (a, b, k):
	"""the larger of a and b with a fillet of range k between them"""
	return -smin (-np.asarray (a, float), -np.asarray (b, float), k)

def sstep (t):
	t = np.clip (t, 0.0, 1.0)
	return t * t * (3.0 - 2.0 * t)

def field_skin (zs, width, height, n, tag='skin', up=1.0, samples=500, curv=0.55, even=0.12):
	"""one side's skin of a blended body (the right half; mirror it): rings at the stations zs, each from the
	centreline x = 0 out to the edge x = width (z), the surface y = height (x, z) (arrays in, arrays out).
	The n columns of a ring are spaced by the section's arc length and its turning (share curv) with a part
	even in x, so they gather on creases and round the edge. up: +1 an upper skin (faces +y), -1 a lower.
	uv (x, -z) [m]; the painter's parameters (x, z); quad tags (tag, z mid, x mid). Returns (mesh, rings [(n, 3)])"""
	rings = []
	t = np.linspace (0.0, 1.0, samples)
	s = 1.0 - (1.0 - t) ** 2          # (fine toward the edge, where the section turns over)
	for z in zs:
		w = float (width (z))
		xf = w * s
		yf = np.asarray (height (xf, np.full (samples, float (z))), float)
		dx, dy = np.diff (xf), np.diff (yf)
		ds = np.hypot (dx, dy)
		ang = np.arctan2 (dy, np.maximum (dx, 1e-12))
		turn = np.abs (np.diff (ang)); turn = np.concatenate (([turn[0] if len (turn) else 0.0], turn))
		turn = np.minimum (turn, 0.35)
		def share (a):
			tot = a.sum ()
			return a / tot if tot > 1e-12 else np.full (len (a), 1.0 / len (a))
		wgt = (1.0 - curv - even) * share (ds) + curv * share (turn * (ds > 1e-9)) + even * share (np.maximum (dx, 0) + 1e-12)
		# (the turning's weight spread a little, so that the columns do not jump from ring to ring)
		ker = np.array ((1, 2, 3, 2, 1), float); ker /= ker.sum ()
		wgt = np.convolve (np.pad (wgt, 2, mode='edge'), ker, mode='valid')
		cum = np.concatenate (([0.0], np.cumsum (wgt))); cum /= cum[-1]
		xj = np.interp (np.linspace (0.0, 1.0, n), cum, xf)
		xj[0] = 0.0; xj[-1] = w
		yj = np.asarray (height (xj, np.full (n, float (z))), float)
		rings.append (np.stack ((xj, yj, np.full (n, float (z))), 1))
	m = Mesh ()
	ids = [[m.add_v (p, (p[0], -p[2]), (p[0], p[2])) for p in r] for r in rings]
	for i in range (len (rings) - 1):
		for j in range (n - 1):
			zm = 0.5 * (zs[i] + zs[i + 1]); xm = 0.25 * (rings[i][j][0] + rings[i][j + 1][0] + rings[i + 1][j][0] + rings[i + 1][j + 1][0])
			m.add_f ((ids[i][j], ids[i][j + 1], ids[i + 1][j + 1], ids[i + 1][j]), (tag, zm, xm))
	return face_dir (m, (0, up, 0)), rings


def curtain (A, B, key, tag='wall', uv=None):
	"""the wall between two polylines A, B (points (n, 3)) that both run the same way along the coordinate
	key (0 x, 1 y, 2 z): a strip with a vertex pair at every point of either, so it closes on both without
	a gap. uv: the two coordinates (indices) to take as uv [m] (default: key and the next)"""
	A, B = np.asarray (A, float), np.asarray (B, float)
	if A[0][key] > A[-1][key]: A = A[::-1]
	if B[0][key] > B[-1][key]: B = B[::-1]
	lo, hi = max (A[0][key], B[0][key]), min (A[-1][key], B[-1][key])
	ts = np.unique (np.round (np.concatenate ((A[:, key], B[:, key], [lo, hi])), 7))
	ts = ts[(ts >= lo - 1e-9) & (ts <= hi + 1e-9)]
	def at (P, t): return np.array ([np.interp (t, P[:, key], P[:, c]) for c in range (3)])
	ua, ub = uv if uv else (key, (key + 1) % 3)
	m = Mesh (); ia, ib = [], []
	for t in ts:
		p, q = at (A, t), at (B, t)
		ia.append (m.add_v (p, (p[ua], p[ub]))); ib.append (m.add_v (q, (q[ua], q[ub])))
	for j in range (len (ts) - 1): m.add_f ((ia[j], ia[j + 1], ib[j + 1], ib[j]), tag)
	return m


def rim_points (m, pred, key):
	"""the points on m's open edges that pass pred, in the order of their coordinate key: (n, 3)"""
	pts = [p for L in rim_loops (m) for p in L if pred (p)]
	if not pts: return np.zeros ((0, 3))
	P = np.array (pts)
	P = P[np.argsort (P[:, key], kind='stable')]
	keep = np.concatenate (([True], np.abs (np.diff (P[:, key])) > 1e-6))
	return P[keep]


# ----------------------------------------------------------------------
# cutting openings

def cut (m, O, U, V, poly, sel=None, closed=True):
	"""m cut by the prism of the convex polygon poly [(u, v)] (counter-clockwise in the plane through O
	with the unit axes U, V), which runs along U x V without end. sel (centroid, normal, tag) -> whether a
	polygon may be cut (e.g. only those facing the cutter, within a depth). Returns (outside, inside)"""
	O, U, V = (np.array (a, float) for a in (O, U, V))
	P = np.array (m.v, float).reshape (-1, 3)
	Q = np.stack (((P - O) @ U, (P - O) @ V), 1) if len (P) else np.zeros ((0, 2))
	poly = [np.array (p, float) for p in poly]
	pmin = np.min (poly, 0); pmax = np.max (poly, 0)
	out, ins = Mesh (), Mesh ()
	ro, ri = {}, {}
	def put (dst, remap, rec):
		# rec: an old vertex index, or (p, uv, pr, q)
		if isinstance (rec, int):
			if rec not in remap: remap[rec] = dst.add_v (m.v[rec], m.uv[rec], m.pr[rec])
			return remap[rec]
		return dst.add_v (rec[0], rec[1], rec[2])
	def q_of (rec): return Q[rec] if isinstance (rec, int) else rec[3]
	def lerp (a, b, t):
		ra = (np.array (m.v[a]), np.array (m.uv[a]), np.array (m.pr[a]), Q[a]) if isinstance (a, int) else a
		rb = (np.array (m.v[b]), np.array (m.uv[b]), np.array (m.pr[b]), Q[b]) if isinstance (b, int) else b
		return tuple (x + (y - x) * t for x, y in zip (ra, rb))
	for f, tg, c in zip (m.f, m.tag, m.ch):
		q = Q[list (f)]
		hit = (not closed) or not ((q.max (0) < pmin).any () or (q.min (0) > pmax).any ())
		if hit and sel is not None:
			pp = P[list (f)]; n = _face_normal (pp)
			hit = n is not None and bool (sel (pp.mean (0), n, tg))
		if not hit:
			out.add_f ([put (out, ro, i) for i in f], tg, c); continue
		cur = list (f)
		for e in range (len (poly) if closed else len (poly) - 1):
			a, b = poly[e], poly[(e + 1) % len (poly)]
			ed = b - a
			d = [float (ed[0] * (q_of (r)[1] - a[1]) - ed[1] * (q_of (r)[0] - a[0])) for r in cur]   # (>= 0: inside this edge)
			if all (x >= -1e-9 for x in d): continue
			if all (x <= 1e-9 for x in d):
				out.add_f ([put (out, ro, r) for r in cur], tg, c); cur = []; break
			pin, pout = [], []
			nn = len (cur)
			for i in range (nn):
				r0, r1 = cur[i], cur[(i + 1) % nn]; d0, d1 = d[i], d[(i + 1) % nn]
				(pin if d0 >= 0 else pout).append (r0)
				if (d0 > 1e-9 and d1 < -1e-9) or (d0 < -1e-9 and d1 > 1e-9):
					x = lerp (r0, r1, d0 / (d0 - d1)); pin.append (x); pout.append (x)
				elif abs (d0) <= 1e-9 and d0 < 0: pin.append (r0)
				elif abs (d0) <= 1e-9 and d0 >= 0: pout.append (r0)
			if len (pout) >= 3: out.add_f ([put (out, ro, r) for r in pout], tg, c)
			cur = pin
			if len (cur) < 3: cur = []; break
		if cur: ins.add_f ([put (ins, ri, r) for r in cur], tg, c)
	return out, ins


def clip (m, point, normal):
	"""(the part of m on the side of the plane the normal points to, the rest)"""
	U, V, W = frame (normal)
	# (cut's inside is the left of the edge a -> b in the plane (U', V'): take U' = W, V' = U, the edge along V')
	o, i = cut (m, point, W, U, [(0.0, 1.0), (0.0, -1.0)], closed=False)
	return i, o


def swatch (m, name):
	"""m as a part of one plain material: every polygon in the chart 'sw_' + name, at one point of it"""
	o = m.copy (); o.uv = [(0.03, 0.03)] * len (o.v); o.ch = ['sw_' + name] * len (o.f)
	return o


def rim_loops (m):
	"""the open edges of m as closed loops of points [(n, 3) arrays], each in the direction of its polygons' edges"""
	V = np.array (m.v, float).reshape (-1, 3)
	if not len (V): return []
	_, pid = np.unique (np.round (V / 2e-5).astype (np.int64), axis=0, return_inverse=True)
	pid = pid.reshape (-1)
	pos = {}
	for i, p in enumerate (pid): pos.setdefault (int (p), V[i])
	edges = set ()
	for f in m.f:
		for a, b in zip (f, f[1:] + f[:1]):
			if pid[a] != pid[b]: edges.add ((int (pid[a]), int (pid[b])))
	nxt = {}
	for a, b in sorted (edges):
		if (b, a) not in edges: nxt.setdefault (a, []).append (b)
	loops = []
	while nxt:
		a0 = min (nxt); loop = [a0]; a = a0
		while True:
			bs = nxt.get (a)
			if not bs: break
			b = bs.pop (0)
			if not bs: del nxt[a]
			if b == a0: break
			loop.append (b); a = b
		if len (loop) >= 3: loops.append (np.array ([pos[i] for i in loop]))
	return loops


def wall (loops, d, tag='wall', inward=True, taper=1.0, v0=0.0, level=None):
	"""walls from each loop to the loop moved by the vector d (shrunk about its centre by taper), facing
	the loop's inside (inward: a recess seen from within) or its outside. uv: (length along the loop, depth)"""
	d = np.array (d, float); depth = float (np.linalg.norm (d))
	m = Mesh (); u = 0.0
	for L in loops:
		L = np.array (L, float); c = L.mean (0)
		L2 = c + (L - c) * taper + d
		if level is not None: L2[:, level[0]] = level[1]   # (a flat end: (axis, value))
		part = Mesh ()
		n = len (L)
		us = [u]
		for j in range (n): us.append (us[-1] + float (np.linalg.norm (L[(j + 1) % n] - L[j])))
		a = [part.add_v (L[j], (us[j], v0), (j, 0)) for j in range (n)] + [part.add_v (L[0], (us[n], v0), (n, 0))]
		b = [part.add_v (L2[j], (us[j], v0 + depth), (j, 1)) for j in range (n)] + [part.add_v (L2[0], (us[n], v0 + depth), (n, 1))]
		for j in range (n): part.add_f ((a[j], a[j + 1], b[j + 1], b[j]), tag)
		# (facing the loop's axis or away from it)
		acc = 0.0
		PV = np.array (part.v)
		for f in part.f:
			P = PV[list (f)]; nn = _face_normal (P)
			if nn is not None: acc += float (nn @ (P.mean (0) - (c + 0.5 * d)))
		if (acc < 0) != inward: part = part.flipped ()
		m.extend (part); u = us[-1] + 0.02
	return m


def fan (loop, facing, tag='cap', O=None, U=None, V=None):
	"""the loop closed by a fan about its centre, facing along facing; uv planar"""
	L = np.array (loop, float); c = L.mean (0)
	facing = np.array (facing, float)
	if U is None: U, V, _ = frame (facing, L[0] - c)
	m = Mesh ()
	ci = m.add_v (c, (0, 0))
	ids = [m.add_v (p, (float ((p - c) @ U), float ((p - c) @ V))) for p in L]
	for j in range (len (ids)): m.add_f ((ci, ids[j], ids[(j + 1) % len (ids)]), tag)
	return face_dir (m, facing)


def nearest (m, pts):
	"""for each point: (the nearest point on m's surface, that polygon's normal, its index)"""
	V = np.array (m.v, float)
	tri, own = [], []
	for k, f in enumerate (m.f):
		for t in range (1, len (f) - 1): tri.append ((f[0], f[t], f[t + 1])); own.append (k)
	tri = np.array (tri, int)
	A, B, C = V[tri[:, 0]], V[tri[:, 1]], V[tri[:, 2]]
	N = np.cross (B - A, C - A); l = np.linalg.norm (N, axis=1); good = l > 1e-12
	A, B, C, N, own = A[good], B[good], C[good], N[good] / l[good][:, None], np.array (own)[good]
	out = []
	for p in np.array (pts, float).reshape (-1, 3):
		# (closest point on each triangle: clamp the barycentric projection edge by edge)
		best = None
		ab, ac, ap = B - A, C - A, p - A
		d1 = (ab * ap).sum (1); d2 = (ac * ap).sum (1)
		d00 = (ab * ab).sum (1); d01 = (ab * ac).sum (1); d11 = (ac * ac).sum (1)
		den = d00 * d11 - d01 * d01
		v = (d11 * d1 - d01 * d2) / den; w = (d00 * d2 - d01 * d1) / den
		ins = (v >= 0) & (w >= 0) & (v + w <= 1)
		q = A + ab * v[:, None] + ac * w[:, None]
		def seg (P0, P1):
			e = P1 - P0; t = np.clip (((p - P0) * e).sum (1) / np.maximum ((e * e).sum (1), 1e-20), 0, 1)
			return P0 + e * t[:, None]
		cands = [seg (A, B), seg (B, C), seg (C, A)]
		dist = np.where (ins, np.linalg.norm (q - p, axis=1), 1e9)
		bestq = q.copy ()
		for cq in cands:
			dd = np.linalg.norm (cq - p, axis=1)
			better = dd < dist
			bestq[better] = cq[better]; dist = np.where (better, dd, dist)
		k = int (np.argmin (dist))
		out.append ((bestq[k], N[k], int (own[k])))
	return out


# ----------------------------------------------------------------------
# writing

def write (path, groups, materials, textures=(), layout=None, chart_tex=None, suffix=None):
	"""groups [(label, mesh, material name for its polygons without a chart, crease, flag)] -> a .msh.
	A part's polygons are split by texture: chart_tex {chart: texture index}; the group of texture i is
	labelled label + '_' + suffix[i], the polygons without a chart keep the label. Textured groups use
	the material 'tex'. Returns (triangles, [(label, vertices, triangles)])"""
	mf = om.MeshFile ()
	mats = {}
	for name, (d, s, power, e) in materials.items ():
		mt = om.Material (name)
		mt.diffuse = list (d); mt.ambient = list (d); mt.specular = list (s); mt.power = power; mt.emissive = list (e)
		mats[name] = len (mf.materials); mf.materials.append (mt)
	mf.textures = [(t, '') for t in textures]
	ntri = 0; table = []
	chart_tex = chart_tex or {}
	for label, mesh, mat, crease, flag in groups:
		texs = sorted (set (chart_tex.get (c, -1) for c in mesh.ch))
		for ti in texs:
			part = mesh._pick ([chart_tex.get (c, -1) == ti for c in mesh.ch]) if len (texs) > 1 else mesh
			lab = label if (ti < 0 or not suffix[ti]) else '%s_%s' % (label, suffix[ti])
			g = to_group (part, lab, crease, layout)
			if not g.tri: continue
			if ti < 0 and mat is None: raise SystemExit ('%s: polygons without a chart or a material (tags %s)' % (label, sorted (set (str (t) for t, c in zip (part.tag, part.ch) if c not in chart_tex))[:5]))
			g.mat = mats[mat.lstrip ('!')] if (ti < 0 or (mat and mat.startswith ('!'))) else mats['tex']; g.tex = ti; g.flag = flag
			if len (g.vtx) > 65000: raise SystemExit ('%s: %d vertices' % (lab, len (g.vtx)))
			mf.groups.append (g); ntri += len (g.tri); table.append ((lab, len (g.vtx), len (g.tri)))
	om.write_msh (path, mf)
	return ntri, table
