# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Shapes for the cabin's inside that carry texture places of their own: moulded and stuffed panels that follow a surface, extruded
trim, webbing, fasteners, placards. Each is one chart, laid flat in metres, and tells the painter (dgv_cabin_paint.py) how far a texel
is from its edge and along it, so that seams, stitches and weave run with the form. dgv_panel.py lays the charts out."""

import math
import numpy as np
from mathutils import Vector
from mathutils.geometry import delaunay_2d_cdt
from dgv_panel_kit import CLS, unplace

A = lambda p: np.asarray (p, float)
def unit (v): return v / (np.linalg.norm (v) + 1e-30)
AT = np.zeros (3)          # what is drawn next stands this much further on (dgv_seat's too)
COUNT = [0]
DECALS = {}          # what is lettered: key -> (w, h [m], lines)
SEAMS = []          # sewn lines: (chart, its points there [m])
IDS, NAMES = {}, {}          # charts that are shared by name
def chart (key=None):
	if key in IDS: return IDS[key]
	COUNT[0] += 1
	if key: IDS[key] = COUNT[0]; NAMES[COUNT[0]] = key
	return COUNT[0]
for n in 'mould matt fab fabdark hide hidedark cover trim anod retain reveal fast decal web slate strip grip2 track loop'.split (): CLS.setdefault (n, max (CLS.values ()) + 1)          # (classes of the cabin's own atlases, after the panel's)

def face (g, m, ps, n, cls, uv=None, ch=0, ad=None, edge=0):
	"""a facet seen from the side n; uv: its place on chart ch [m]; ad: along the part's edge and away from it [m]"""
	ps = [A (p) for p in ps]; c = np.cross (ps[1] - ps[0], ps[2] - ps[0]); c = c + np.cross (ps[2] - ps[0], ps[3] - ps[0]) if len (ps) > 3 else c
	if c @ A (n) > 0: ps = ps[::-1]; uv = uv[::-1] if uv is not None else None; ad = ad[::-1] if ad is not None else None
	ids = [g._i (m, unplace (p + AT)) for p in ps]; keep = [i for i in range (len (ids)) if ids[i] != ids[i - 1]]
	if len (keep) < 3: return
	if uv is not None:
		if not hasattr (g, 'x'): g.x = {}
		g.x[len (g.f)] = (ch, [tuple (uv[i]) for i in keep], [tuple (ad[i]) for i in keep] if ad is not None else [(0., .5)] * len (keep))
	g.f.append (([ids[i] for i in keep], CLS[cls], edge, 0))

class Flat:
	"""a plane as a surface: a frame (dgv_seat.Fr) and a bend: up (x, y) [m]"""
	def __init__ (s, fr, up=None, straight=False): s.fr, s.up, s.straight = fr, up or (lambda x, y: 0.0), straight          # (straight: heights along the frame's z, whatever the bend)
	def __call__ (s, x, y):
		f, e = s.fr, 1e-3; z = s.up (x, y); p = f (x, y, z)
		if s.straight or s.up (x + e, y) == z == s.up (x, y + e): return p, f.z
		n = np.cross (f (x + e, y, s.up (x + e, y)) - p, f (x, y + e, s.up (x, y + e)) - p); n = unit (n); return p, n if n @ f.z > 0 else -n

def dense (surf, pts, r=.012, step=.045, n=5):
	"""an outline on a surface: its corners rounded by r, its long sides in pieces"""
	pts = [A (p) for p in pts]; W = [surf (*p)[0] for p in pts]; N = len (pts); q = []
	for i in range (N):
		a, b = W[i - 1] - W[i], W[(i + 1) % N] - W[i]; la, lb = np.linalg.norm (a), np.linalg.norm (b)
		if a @ b / (la * lb) < -.93: q.append (pts[i]); continue
		c = a @ b / (la * lb); h = math.acos (max (-1, min (1, c))) / 2; k = min (r / math.tan (h), .45 * la, .45 * lb); p0, p1 = pts[i] + (pts[i - 1] - pts[i]) * k / la, pts[i] + (pts[(i + 1) % N] - pts[i]) * k / lb
		w = math.sin (h); q += [((1 - t) ** 2 * p0 + 2 * w * t * (1 - t) * pts[i] + t * t * p1) / ((1 - t) ** 2 + 2 * w * t * (1 - t) + t * t) for t in np.linspace (0, 1, n)]          # (a true arc)
	out = []; W = [surf (*p)[0] for p in q]
	for i in range (len (q)):
		j = (i + 1) % len (q); k = max (1, math.ceil (np.linalg.norm (W[j] - W[i]) / step - .15)); out += [q[i] + (q[j] - q[i]) * t / k for t in range (k)]
	return np.array (out)

def inside (P, q):
	"""which of the points P (n, 2) lie within the polygon q"""
	x, y = P[:, :1], P[:, 1:]; a, b = q, np.roll (q, -1, 0); c = (a[:, 1] > y) != (b[:, 1] > y); d = np.where (np.abs (b[:, 1] - a[:, 1]) > 1e-12, b[:, 1] - a[:, 1], 1e-12); return (c & (x < (b[:, 0] - a[:, 0]) * (y - a[:, 1]) / d + a[:, 0])).sum (1) % 2 == 1
def away (P, q):
	"""their distance to its outline"""
	a, b = q, np.roll (q, -1, 0) - q; ap = P[:, None] - a[None]; t = np.clip ((ap * b).sum (2) / np.maximum ((b * b).sum (1), 1e-12), 0, 1); return np.linalg.norm (ap - b * t[..., None], axis=2).min (1)

def bevel (h, b, drop=.010, rim=.020, n=3):
	"""the edge of a moulded panel: (inset, height)"""
	return [(0, -drop), (0, h - b)] + [(b * (1 - math.cos (math.pi / 2 * i / n)), h - b + b * math.sin (math.pi / 2 * i / n)) for i in range (1, n + 1)] + [(rim, h)]
def roll (h, r, drop=.004, n=6, e=2.0):
	"""the edge of a cushion: rolled over"""
	return [(0, -drop)] + [(r * (1 - math.cos (t)) ** 1.0, h * math.sin (t) ** (2 / e)) for t in np.linspace (0.12, math.pi / 2, n)]

def panel (g, surf, pts, cls, prof=None, h=.006, b=.003, r=.012, holes=(), step=.08, puff=0.0, wide=.06, up=None, cut=.045, drop=.010, rim=.020, lines=(), rows=(), key=None, dir=(0, 0, 1), edgecls=None, n=5):
	"""a panel on a surface: surf (a, b) -> (place, way out); pts: its corners there; holes: outlines (already dense); prof: its edge, by
	(inset, height), else a bevel; puff: how much higher at its middle, reached `wide` from the edge; up (a, b): more height; lines: polylines
	(a, b) that need points (sewn seams); key: charts of the same key share their texels. Gives the function that places things on it"""
	prof = prof or bevel (h, b, drop, rim); L = [dense (surf, pts, max (r, 1.12 * max (d for d, z in prof)), cut, n)] + [np.array (q) for q in holes]; ch = chart (key); top = max (range (len (prof)), key=lambda k: (prof[k][1], -k)); H = prof[-1][1]
	P0 = [np.array ([surf (*q)[0] for q in l]) for l in L]; N0 = [np.array ([surf (*q)[1] for q in l]) for l in L]; C = P0[0].mean (0); nc = unit (N0[0].mean (0)); u = A (dir) - nc * (A (dir) @ nc); u = u if np.linalg.norm (u) > .2 else A ((1, 0, 0)) - nc * nc[0]; u = unit (u); v = np.cross (nc, u)
	flat = lambda p: np.stack ([(p - C) @ u, (p - C) @ v], -1); hgt = lambda d: puff * (1 - (1 - np.minimum (d / wide, 1)) ** 2.2); more = up or (lambda a, b: 0.0); m = {}; last = []; e = 1e-4
	for k, l in enumerate (L):
		P, N = P0[k], N0[k]; F = flat (P); s = np.roll (F, -1, 0); ar = (F[:, 0] * s[:, 1] - s[:, 0] * F[:, 1]).sum (); sg = (1 if ar > 0 else -1) * (1 if k == 0 else -1); t = np.roll (P, -1, 0) - np.roll (P, 1, 0); t /= np.linalg.norm (t, axis=1)[:, None]
		M = np.cross (N, t) * sg; M /= np.linalg.norm (M, axis=1)[:, None]; tf = np.roll (F, -1, 0) - np.roll (F, 1, 0); tf /= np.linalg.norm (tf, axis=1)[:, None]; M2 = np.stack ([-tf[:, 1], tf[:, 0]], -1) * sg
		if ((M @ u) * M2[:, 0] + (M @ v) * M2[:, 1]).sum () < 0: M = -M
		q_ = L[0].mean (0); D = np.zeros ((len (l), 2))          # (a metre inwards, on the surface's own coordinates)
		for i, q in enumerate (l): e0, e1 = (e if q[c] < q_[c] else -e for c in (0, 1)); J = np.stack ([(surf (q[0] + e0, q[1])[0] - P[i]) / e0, (surf (q[0], q[1] + e1)[0] - P[i]) / e1], 1); D[i] = np.linalg.solve (J.T @ J, J.T @ M[i])
		al = np.concatenate ([[0], np.cumsum (np.linalg.norm (np.roll (P, -1, 0) - P, axis=1))]); cum = np.concatenate ([[0], np.cumsum ([math.dist (prof[i], prof[i + 1]) for i in range (len (prof) - 1)])]); R = []
		for i, (d, z) in enumerate (prof):
			q = l + D * d; S_ = [surf (*c) for c in q]; de = d if i >= top else prof[top][0] - (cum[top] - cum[i]); R.append ((np.array ([p + n * (z + float (hgt (d)) + more (*c) * min (1, max (0, z) / max (H, 1e-6))) for (p, n), c in zip (S_, q)]), F + M2 * de, de, np.array ([n for _, n in S_]), q))
		for i in range (len (R) - 1):
			(p, f, d0, na, _), (q, f1, d1, nb, _) = R[i], R[i + 1]; side = prof[i + 1][0] - prof[i][0] < abs (prof[i + 1][1] - prof[i][1])
			for j in range (len (l)):
				j1 = (j + 1) % len (l); to = -M[j] * (prof[i + 1][1] - prof[i][1]) + na[j] * (prof[i + 1][0] - prof[i][0])
				face (g, m, [p[j], p[j1], q[j1], q[j]], to, edgecls or cls, [f[j], f[j1], f1[j1], f1[j]], ch, [(al[j], d0), (al[j + 1], d0), (al[j + 1], d1), (al[j], d1)], int (0 < i <= top))
		last.append (R[-1])
	# the face: the rings' inner ends, points between them
	Q = [l[4] for l in last]; F = [l[1] for l in last]; W = [l[0] for l in last]; lo, hi = Q[0].min (0), Q[0].max (0); mid = (lo + hi) / 2; sz = [max (np.linalg.norm (surf (hi[0], mid[1])[0] - surf (lo[0], mid[1])[0]), 1e-3), max (np.linalg.norm (surf (mid[0], hi[1])[0] - surf (mid[0], lo[1])[0]), 1e-3)]
	na, nb = (max (2, math.ceil (z / step)) for z in sz); G = np.array ([(lo[0] + (hi[0] - lo[0]) * (i + (.5 if j % 2 else 0)) / na, lo[1] + (hi[1] - lo[1]) * j / nb) for i in range (na + 1) for j in range (nb + 1)]); X = [surf (*q) for q in G]; GF = flat (np.array ([p for p, n in X])) if len (G) else np.zeros ((0, 2))
	ok = inside (GF, F[0]) & (away (GF, F[0]) > step * .42)
	for f in F[1:]: ok &= ~inside (GF, f) & (away (GF, f) > step * .42)
	add = [(G[i], X[i], GF[i]) for i in np.flatnonzero (ok)]; n0 = len (add)
	for l in list (lines) + list (rows):
		for q in l:
			x = surf (*q); f = flat (x[0][None])[0]
			if inside (f[None], F[0])[0] and away (f[None], F[0])[0] > .003: add.append ((A (q), x, f))
	for l in lines: SEAMS.append ((ch, [tuple (map (float, flat (surf (*q)[0][None])[0])) for q in l]))
	if (lines or rows) and len (add):          # (no other points close to the seams)
		k = n0; S2 = np.array ([a[2] for a in add[max (0, k):]]); add = [a for i, a in enumerate (add) if i >= k or np.linalg.norm (S2 - a[2], axis=1).min () > step * .3]
	V2 = [Vector (p) for f in F for p in f] + [Vector (a[2]) for a in add]; E = []; o = 0
	for f in F: E += [(o + i, o + (i + 1) % len (f)) for i in range (len (f))]; o += len (f)
	dd = away (np.array ([a[2] for a in add]), F[0]) if add else []
	W3 = [p for w in W for p in w] + [x[0] + x[1] * (H + float (hgt (dd[i] + prof[-1][0])) + more (*q)) for i, (q, x, f) in enumerate (add)]; NN = [n for l in last for n in l[3]] + [x[1] for q, x, f in add]
	vs, es, fs, ov, oe, of = delaunay_2d_cdt (V2, E, [], 0, 1e-7); src = [o[0] if o else None for o in ov]; cen = np.array ([np.mean ([vs[i] for i in f], 0) for f in fs]) if fs else np.zeros ((0, 2)); ok = inside (cen, F[0])
	for f in F[1:]: ok &= ~inside (cen, f)
	for f, k in zip (fs, ok):
		if k and all (src[i] is not None for i in f): face (g, m, [W3[src[i]] for i in f], sum (NN[src[i]] for i in f), cls, [tuple (vs[i]) for i in f], ch, [(0., .5)] * len (f))
	def on (a, b, z=0.0): q = surf (a, b); f = flat (q[0][None]); return q[0] + q[1] * (H + float (hgt (away (f, F[0])[0] + prof[-1][0]) if inside (f, F[0])[0] else 0) + more (a, b) + z), q[1]
	on.outline = L[0]; return on

def strip (g, P, N, prof, cls, ends=True, closed=False, key=None, flip=False):
	"""a section drawn along the points P on a surface, N its way out: prof (across, height); cls: one, or one a side of the section"""
	P = [A (p) for p in P]; N = [unit (A (n)) for n in N]; n = len (P); R = []; ch = chart (key); m = {}; K = len (prof); cl = cls if isinstance (cls, (list, tuple)) else [cls] * (K - 1)
	for i in range (n):
		d = unit (P[(i + 1) % n if closed else min (n - 1, i + 1)] - P[(i - 1) % n if closed else max (0, i - 1)]); u = unit (np.cross (d, N[i])) * (-1 if flip else 1); w = unit (np.cross (u, d)); w = w if w @ N[i] > 0 else -w; R.append ([P[i] + u * x + w * y for x, y in prof])
	al = np.concatenate ([[0], np.cumsum ([np.linalg.norm (P[(i + 1) % n] - P[i]) for i in range (n)])]); ac = np.concatenate ([[0], np.cumsum ([math.dist (prof[i], prof[i + 1]) for i in range (K - 1)])]); tot = ac[-1]
	c = [np.mean ([r[0], r[-1]], 0) for r in R]
	for i in range (n if closed else n - 1):
		j = (i + 1) % n; d = P[j] - P[i]; ax = unit (R[i][-1] - R[i][0]); w = N[i]
		for k in range (K - 1):
			dx, dy = prof[k + 1][0] - prof[k][0], prof[k + 1][1] - prof[k][1]; e = unit (R[i][k + 1] - R[i][k]); to = unit (np.cross (d, e)); ref = ax * -dy + w * dx if prof[-1][0] > prof[0][0] else -(ax * -dy) - w * dx; to = to if to @ ref > 0 else -to
			face (g, m, [R[i][k], R[j][k], R[j][k + 1], R[i][k + 1]], to, cl[k], [(al[i], ac[k]), (al[i + 1], ac[k]), (al[i + 1], ac[k + 1]), (al[i], ac[k + 1])], ch, [(al[i], min (ac[k], tot - ac[k])), (al[i + 1], min (ac[k], tot - ac[k])), (al[i + 1], min (ac[k + 1], tot - ac[k + 1])), (al[i], min (ac[k + 1], tot - ac[k + 1]))])
	if ends and not closed:
		for r, d in ((R[0], P[0] - P[1]), (R[-1], P[-1] - P[-2])):
			q = np.mean (r, 0); c2 = chart (); X = unit (r[-1] - r[0]); Y = unit (np.cross (d, X)); f = lambda p: ((p - q) @ X, (p - q) @ Y)
			for a, b in zip (r, r[1:] + r[:1]): face (g, m, [q, a, b], d, cl[0], [f (q), f (a), f (b)], c2)
	return R

def web (g, P, N, w, t=.0028, cls='web', key=None):
	"""webbing along P, lying with its back to -N: rounded selvedges"""
	h = w / 2; strip (g, P, [-A (n) for n in N], [(-h + .0006, .0002), (h - .0006, .0002)], cls, ends=False)          # (its back, where it stands off)
	return strip (g, P, N, [(-h, 0), (-h + .0004, t * .75), (-h + .0025, t), (0, t * 1.02), (h - .0025, t), (h - .0004, t * .75), (h, 0)], cls, key=key)

def fast (g, p, n, r=.0042, kind='hex', turn=0.0, z=0.0, k=12):
	"""a fastener's head: hex: a low button head; flush: countersunk in a washer; quarter: a slotted quarter-turn stud. All of a kind share their texels"""
	p, n = A (p), unit (A (n)); u = unit (np.cross (n, (.31, .52, .79))); w = np.cross (n, u); ca, sa = math.cos (turn), math.sin (turn); u, w = u * ca + w * sa, w * ca - u * sa; m = {}; pr = {'hex': [(1.0, -.02), (.97, .22), (.78, .46), (.50, .52)], 'flush': [(1.0, -.02), (.94, .10), (.86, .12), (.80, .05)], 'quarter': [(1.0, -.02), (.96, .16), (.88, .22), (.80, .10)]}[kind]
	R = [[p + n * (z + y * r) + (u * math.cos (a) + w * math.sin (a)) * x * r for a in np.arange (k) * 2 * math.pi / k] for x, y in pr]; ef = [1.12, 1.0, .84, .55] if kind == 'hex' else [1.10, 1.0, .90, .82]; f = [[(x * r * math.cos (a), x * r * math.sin (a)) for a in np.arange (k + 1) * 2 * math.pi / k] for x in ef]; ch = chart ('fast:%s:%.4f' % (kind, r))
	for i in range (3):
		for j in range (k): q = (j + 1) % k; face (g, m, [R[i][j], R[i][q], R[i + 1][q], R[i + 1][j]], (R[i][j] - p) + n * r * (.4 if i else .1), 'fast', [f[i][j], f[i][j + 1], f[i + 1][j + 1], f[i + 1][j]], ch, [(ef[i] * r, {'hex': 0., 'flush': 1., 'quarter': 2.}[kind])] * 2 + [(ef[i + 1] * r, {'hex': 0., 'flush': 1., 'quarter': 2.}[kind])] * 2)
	c = p + n * (z + pr[3][1] * r)
	for j in range (k): q = (j + 1) % k; face (g, m, [c, R[3][j], R[3][q]], n, 'fast', [(0, 0), f[3][j], f[3][j + 1]], ch, [(0., {'hex': 0., 'flush': 1., 'quarter': 2.}[kind])] * 3)

def decal (g, fr, w, h, key, lines, t=.0006, look='plate'):
	"""a placard on a frame (z out): lines: (text, height [m], bold, x align) drawn by the painter; look: plate (metal foil), black, white, yellow, red, print (letters alone on the ground's own colour are not possible: a film)"""
	DECALS[key] = dict (w=w, h=h, lines=lines, look=look); m = {}; q = [fr (sx * w / 2, sy * h / 2, z) for z in (0, t) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; e = .0012; f = [(-w / 2, h / 2), (w / 2, h / 2), (w / 2, -h / 2), (-w / 2, -h / 2)]; ch = chart ('decal:' + key)
	face (g, m, q[4:], fr.z, 'decal', f, ch); c = fr (0, 0, 0)
	for i in range (4):
		j = (i + 1) % 4; o = lambda a: (a[0] * (1 + 2 * e / w), a[1] * (1 + 2 * e / h)); face (g, {}, [q[i], q[j], q[j + 4], q[i + 4]], (q[i] + q[j]) / 2 - c, 'decal', [o (f[i]), o (f[j]), f[j], f[i]], ch)
