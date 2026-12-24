# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The cabin's lining, drawn by dgv_panel.surround into the main page's mesh: moulded panels and headliner on the smoothed inner skin,
shoulder rail, waist trim, bulkhead, window rings, the glare shield's cover. Vessel frame, metres (x right, y up, z ahead).

Light moulded panels aft, matt dark ones round the windscreen (no reflections there), cloth overhead; between them reveals of 6 mm, in
which the old lining shows as a dark ground. Every panel is one piece that could be taken out: its fasteners hold its corners."""

import math
import numpy as np
from mathutils import Vector
from dgv_cabin_kit import *
from dgv_panel_kit import Grp, CLS, unplace, ORIGIN, V_AXIS, W_AXIS, PS, S
from dgv_seat import Fr, A3, BACK, FLOOR, Pad, slab, tube, turned, smooth

CY = .80          # the lining is measured round this height
def eased (xs, ys, s=.09):
	"""a line through the points whose corners are drawn as curves of 2 s"""
	q = np.linspace (-s, s, 25); k = 1 - (q / s) ** 2 * .98; k /= k.sum (); return lambda z: float (np.interp (z + q, xs, ys) @ k)
X_BAND = eased ((BACK, 4.6, 5.3, 6.22, 6.40), (.55, .545, .50, .447, .440))          # the ceiling's two bands
SHOULDER = eased ((3.9, 5.0, 5.4, 5.8, 6.0, 6.12, 6.2, 6.3), (1.285, 1.275, 1.262, 1.268, 1.292, 1.318, 1.345, 1.379))          # the rail over the windows
WAIST = .772; CHAIR = .385
CROSS = (6.16, 5.50, 5.02, 4.46)          # strips across the ceiling
J1 = lambda y: 4.955 - 1.30 * (y - .915)          # the joints between the side panels, slanted as the windows are
J2 = lambda y: 5.80 - 1.21 * (y - .858)
J3 = lambda y: 6.17 - 1.57 * (y - .892)
GAP = .003          # half a reveal

class Wall:
	"""the lining as a smooth surface: (angle from the right [degrees], z) -> (place, way in)"""
	def __init__ (s, bvh):
		s.th = np.arange (-26, 91, 2.0); s.zs = np.arange (3.90, 7.02, .04); R = np.full ((len (s.th), len (s.zs)), np.nan)
		for i, t in enumerate (np.radians (s.th)):
			for j, z in enumerate (s.zs):
				h = bvh.ray_cast (Vector ((0, CY, max (z, 3.93))), Vector ((math.cos (t), math.sin (t), 0)))
				if h[0] is not None: R[i, j] = h[3]
		ok = np.isfinite (R); F = np.where (ok, R, 0); idx = np.argwhere (ok)
		for i, j in np.argwhere (~ok): k = np.abs (idx - (i, j)).sum (1).argmin (); F[i, j] = R[tuple (idx[k])]
		pad = lambda F: np.pad (np.concatenate ([F, F[-2:-8:-1]], 0), ((6, 0), (6, 6)), 'edge')
		def blur (F, k): G = pad (F); w = np.array ([1, 4, 6, 4, 1]) / 16; [G := sum (np.roll (np.roll (G, a, 0), b, 1) * w[a + 2] * w[b + 2] for a in range (-2, 3) for b in range (-2, 3)) for _ in range (k)]; return G[6:6 + len (s.th), 6:-6]
		for _ in range (400): G = blur (F, 1); F = np.where (ok, F, G)          # (the windows' openings bridged)
		s.R = blur (F, 2); print ('lining: smoothed by %.1f mm at most, %.1f on average' % (1e3 * np.abs (s.R - R)[ok].max (), 1e3 * np.abs (s.R - R)[ok].mean ())); s.G = np.pad (np.concatenate ([s.R, s.R[-2::-1]], 0), ((1, 1), (1, 1)), 'edge'); s.c = {}
	def r (s, t, z):          # (Catmull-Rom between the measured places)
		i, j = (min (max (t, -26), 206) + 26) / 2.0, min (max ((z - 3.90) / .04, 0), len (s.zs) - 1.001); a, b = min (int (i), s.G.shape[0] - 4), min (int (j), s.G.shape[1] - 4); u, v = i - a, j - b
		w = lambda x: np.array ([-.5 * x + x * x - .5 * x ** 3, 1 - 2.5 * x * x + 1.5 * x ** 3, .5 * x + 2 * x * x - 1.5 * x ** 3, -.5 * x * x + .5 * x ** 3]); return float (w (u) @ s.G[a:a + 4, b:b + 4] @ w (v))
	def p (s, t, z): q = math.radians (t); r = s.r (t, z); return A3 (math.cos (q) * r, CY + math.sin (q) * r, z)
	def __call__ (s, t, z):
		k = (round (t, 5), round (z, 6))
		if k not in s.c: n = unit (np.cross (s.p (t + .6, z) - s.p (t - .6, z), s.p (t, z + .02) - s.p (t, z - .02))); p = s.p (t, z); n = n if n @ (A3 (0, CY, z) - p) > 0 else -n; s.c[k] = (p, n)
		return s.c[k]
	def side (s, sx):
		if sx > 0: return s
		f = A3 (-1, 1, 1); return lambda t, z: tuple (q * f for q in s (t, z))
	def ty (s, y, z):          # where it is y high (the right side)
		a, b = -26.0, 89.0
		for _ in range (30): m = (a + b) / 2; a, b = (m, b) if s.p (m, z)[1] < y else (a, m)
		return a
	def tx (s, x, z):          # where it is x wide, overhead
		a, b = 25.0, 155.0
		for _ in range (30): m = (a + b) / 2; a, b = (m, b) if s.p (m, z)[0] > x else (a, m)
		return a

def sheet (g, P, to, cls, seam=None, m=None, dens=None):
	"""a surface of points [rows, columns] as one chart, seen from `to`; its long edges are known to the painter"""
	P = np.asarray (P, float); u = np.concatenate ([[0], np.cumsum (np.linalg.norm (np.diff (P, axis=1), axis=2).max (0))]); v = np.concatenate ([[0], np.cumsum (np.linalg.norm (np.diff (P, axis=0), axis=2).max (1))]); ch = chart (); m = {} if m is None else m; to = A (to)
	f = (lambda i, j: (v[i], u[j]) if seam == 'v' else (u[j], min (v[i], v[-1] - v[i]))) if seam else (lambda i, j: (0., .5))
	for i in range (P.shape[0] - 1):
		for j in range (P.shape[1] - 1): c = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]; face (g, m, [P[k] for k in c], to if to.ndim == 1 else to[i, j], cls, [(u[b], v[a]) for a, b in c], ch, [f (*k) for k in c])
	return ch

class Lining:
	def __init__ (s, page, bvh, panes, rounded):
		s.w = getattr (page, 'wall', None) or Wall (bvh); s.bvh, s.panes = bvh, panes; s.hard, s.soft = Grp ('SurroundPanels', 'cabhard'), Grp ('SurroundSoft', 'cabsoft'); s.ring = Grp ('SurroundFrame', 'cabhard'); s.rounded = rounded; page.wall = s.w
		s.rings (); s.walls (); s.roof (); s.bulkhead ()
	def hole (s, k, o=.052):
		"""a pane's outline in the wall's terms (right side), pushed out by o, dense"""
		L, c, n = s.panes[k]; R = s.rounded (L, .03, 6); M = s.out (R, c, n); q = R + M * o + n * .036; q = q * (np.sign (c[0]) or 1, 1, 1); d = []
		for i in range (len (q)): a, b = q[i], q[(i + 1) % len (q)]; e = max (1, math.ceil (math.dist (a, b) / .05)); d += [a + (b - a) * t / e for t in range (e)]
		return np.array ([(math.degrees (math.atan2 (p[1] - CY, p[0])), p[2]) for p in d])
	def out (s, R, c, n):
		N = len (R); M = []
		for i in range (N): a, b = R[i] - R[i - 1], R[(i + 1) % N] - R[i]; t = unit (unit (a) + unit (b)); m = unit (np.cross (t, n)); M.append (m if m @ (R[i] - c) > 0 else -m)
		return np.array (M)
	# ---- the panes' rings: seal, retainer, moulded surround
	PROF = [(-.0112, .0020, 'seal'), (-.0116, .0060, 'seal'), (-.0102, .0100, 'seal'), (-.0048, .0127, 'seal'), (.0005, .0108, 'seal'), (.0010, .0122, 'retain'), (.0020, .0130, 'retain'), (.0140, .0130, 'retain'), (.0150, .0120, 'retain'), (.0152, .0098, 'seal'), (.0166, .0098, 'seal'),
		(.0172, .0130, 'reveal'), (.0290, .0330, 'reveal'), (.0325, .0408, 'reveal'), (.0390, .0474, 'reveal'), (.0490, .0496, 'reveal'), (.0610, .0482, 'reveal'), (.0685, .0428, 'reveal'), (.0708, .0355, 'reveal'), (.0710, .0270, 'reveal')]
	def rings (s):
		s.lip = {}
		for k, (L, c, n) in enumerate (s.panes):
			R = s.rounded (L, .03, 9); M = s.out (R, c, n); q = []
			for i in range (len (R)): a, b = R[i], R[(i + 1) % len (R)]; e = max (1, round (math.dist (a, b) / .16)); q += [a + (b - a) * t / e for t in range (e)]
			R = np.array (q); M = s.out (R, c, n); u = np.cross (unit (R[1] - R[-1]), n); strip (s.ring, R, [n] * len (R), [(o, d) for o, d, _ in s.PROF], [q[2] for q in s.PROF[1:]], closed=True, flip=u @ M[0] < 0)
			s.lip[k] = R + M * .0700 + n * .036
			def along (o, d, gap, r, kind, near=None):
				C = R + M * o + n * d; ln = np.linalg.norm (np.roll (C, -1, 0) - C, axis=1); tot = ln.sum (); cum = np.concatenate ([[0], np.cumsum (ln)]); ns = round (tot / gap)
				for j in range (ns): x = (j + .5) * tot / ns; i = min (len (C) - 1, int (np.searchsorted (cum, x, 'right')) - 1); fast (s.ring, C[i] + (C[(i + 1) % len (C)] - C[i]) * ((x - cum[i]) / ln[i]), n, r, kind, j * 1.7, k=7 if r < .003 else 12)
			along (.0080, .0130, .088, .0027, 'flush'); along (.0530, .0495, .36, .0060, 'quarter')
	# ---- the walls
	def walls (s):
		w = s.w; zi = lambda f, a, b, n=9: [(f (y), y) for y in np.linspace (a, b, n)]; line = lambda f, a, b, n=9: [(w.ty (f (z) if callable (f) else f, z), z) for z in np.linspace (a, b, n)]
		joint = lambda J, a, b, d, n=7: [(w.ty (y, J (y) + d), J (y) + d) for y in np.linspace (a, b, n)]
		pane = {k: s.hole (k) for k, (L, c, n) in enumerate (s.panes) if c[0] > .2}; ks = sorted (pane, key=lambda k: s.panes[k][1][2]); lo, up = WAIST + .012, lambda z: SHOULDER (z) - .010; za = 3.916
		for sx in (1, -1):
			at = w.side (sx); ho = lambda k: [pane[k]]; g = s.hard
			top = lambda J, d: next (z for z in np.linspace (5.0 if J is not J1 else 4.2, 6.4, 600) if z - (J (up (z)) + d) > 0)
			z1, z2, z3 = top (J1, 0), top (J2, 0), top (J3, 0)
			p0 = line (lo, za, J1 (lo) - GAP) + joint (J1, lo, up (z1), -GAP)[1:-1] + line (up, z1 - GAP, za); panel (g, at, p0, 'mould', b=.0035, r=.016, holes=[pane[ks[0]]], rim=.012, h=.002)
			p1 = line (lo, J1 (lo) + GAP, J2 (lo) - GAP) + joint (J2, lo, up (z2), -GAP)[1:-1] + line (up, z2 - GAP, z1 + GAP) + joint (J1, up (z1), lo, GAP)[1:-1]; panel (g, at, p1, 'mould', b=.0035, r=.016, holes=[pane[ks[1]]], rim=.012, h=.002)
			# beside the pilot: stuffed, sewn, in a moulded frame
			p2 = line (lo, J2 (lo) + GAP, J3 (lo) - GAP) + joint (J3, lo, up (z3), -GAP)[1:-1] + line (up, z3 - GAP, z2 + GAP) + joint (J2, up (z2), lo, GAP)[1:-1]; panel (s.soft, at, p2, 'fabdark', prof=roll (.007, .012), r=.015, puff=.006, wide=.07, step=.045)
			# round the windscreen's side pane: matt dark
			h = pane[ks[2]]; pq = np.array ([w.p (*q) for q in h]); i0 = int (np.argmin (np.abs (h[:, 1] - 6.55) + 9 * (pq[:, 1] > .95))); i1 = int (np.argmin (np.abs (h[:, 1] - 6.33) + 9 * (pq[:, 1] < 1.1))); n = len (h); f = [h[(i0 + k) % n] for k in range ((i1 - i0) % n + 1)]; b = [h[(i0 - k) % n] for k in range ((i0 - i1) % n + 1)]; aft = min (f, b, key=lambda q: min (p[1] for p in q))
			zt = 6.235; p3 = joint (J3, up (z3), lo, GAP) + line (lo, J3 (lo) + GAP, 6.56)[1:] + [tuple (q) for q in aft] + [(w.tx (X_BAND (6.33) + .028, 6.33), 6.33)] + line (up, zt - .02, z3 + GAP)[1:]; panel (g, at, p3, 'matt', b=.003, r=.010, rim=.010, h=.002)
			# over the windows, up to the ceiling's band
			hi = lambda a, b, n=8: [(w.tx (X_BAND (z) + .026, z), z) for z in np.linspace (a, b, n)]; lw = lambda z: SHOULDER (z) + .010; Z = (za, 4.46, 5.02, 5.50, 6.17)
			for a, b in zip (Z, Z[1:]): panel (g, at, line (lw, a + GAP, b - GAP) + hi (b - GAP, a + GAP), 'mould' if b < 5.6 else 'matt', b=.0035, r=.014, rim=.012, h=.002)
			for z in (4.46, 5.02, 5.50):
				for d in (-.030, .030): t = w.tx (X_BAND (z) + .070, z); p, q = at (t, z + d); fast (g, p + q * .002, q, .0050, 'quarter', .6); t = w.ty (SHOULDER (z) + .038, z); p, q = at (t, z + d); fast (g, p + q * .002, q, .0050, 'quarter', .2)
			for y, z in ((WAIST + .034, 3.945), (WAIST + .034, J1 (lo) - .045), (WAIST + .034, J1 (lo) + .045), (WAIST + .034, J2 (lo) - .040), (SHOULDER (3.95) - .034, 3.945)): p, q = at (w.ty (y, z), z); fast (g, p + q * .002, q, .0050, 'quarter', y * 9)
			# the shoulder rail: a track of dark anodised aluminium, a groove along it
			zs = np.linspace (za, 6.25, 54); W = [at (w.ty (SHOULDER (z), z), z) for z in zs]; strip (g, [p for p, n in W], [n for p, n in W], [(-.0165, -.006), (-.0165, .0050), (-.0145, .0075), (-.0062, .0080), (-.0055, .0072), (-.0050, .0025), (.0050, .0025), (.0055, .0072), (.0062, .0080), (.0145, .0075), (.0165, .0050), (.0165, -.006)], 'anod')
			for z in np.arange (4.03, 6.05, .24): p, q = at (w.ty (SHOULDER (z), z), z); fast (g, p + q * .0025, q, .0033, 'flush', z * 7, k=10)
			# the waist: a soft moulded ledge, from the bulkhead to the console
			zs = np.linspace (za, 6.44, 38); W = [at (w.ty (WAIST, z), z) for z in zs]; strip (g, [p for p, n in W], [n for p, n in W], [(-.026, -.008), (-.026, .006), (-.0235, .0125), (-.017, .0175), (-.006, .0200), (.006, .0196), (.015, .0165), (.0215, .0105), (.024, .003), (.024, -.008)], 'trim')
			for z in (4.25, 4.90, 5.42): p, q = at (w.ty (WAIST, z), z); fast (g, p + q * .0200, q, .0048, 'quarter', z)
			# ahead of the stuffed panels, over the side console: matt too
			panel (g, at, line (.412, 5.640, 6.44) + line (WAIST - .030, 6.44, 5.640), 'matt', b=.003, r=.012, rim=.010, h=.002)
			for y, z in ((.70, 5.665), (.70, 6.05)): p, q = at (w.ty (y, z), z); fast (g, p + q * .002, q, .0050, 'quarter', z * 3)
			s.service (at, sx)
			# below the stuffed panels: the rail where the wall turns upright
			zs = np.linspace (za, 5.70, 26); W = [at (w.ty (CHAIR, z), z) for z in zs]; strip (g, [p for p, n in W], [n for p, n in W], [(-.030, -.010), (-.030, .006), (-.027, .010), (-.020, .0115), (.020, .0115), (.027, .010), (.030, .006), (.030, -.010)], 'trim')
	def on_wall (s, at, y, z, sx, lift=.002):
		"""a frame on the wall: z (fr) the way in, x as one reads it, y up"""
		p, n = at (s.w.ty (y, z), z); u = unit (A3 (0, 0, sx * -1.0) - n * n[2] * sx * -1.0); v = np.cross (n, u); v = v if v[1] > 0 else -v; return Fr (p + n * lift, u, v, n)
	def service (s, at, sx):
		"""what the passengers have to hand: over each seat an air outlet, a reading lamp, the call key; patches of hook and loop; the panels' numbers"""
		g, side = s.hard, 'R' if sx > 0 else 'L'
		for i, z in enumerate ((4.80, 4.20)):
			f = s.on_wall (at, 1.500, z, sx); flat = Flat (Fr (f.o, f.x, f.y, f.z)); on = panel (g, flat, [(-.115, -.036), (.115, -.036), (.115, .036), (-.115, .036)], 'trim', h=.010, b=.004, r=.018, rim=.012, step=.08, drop=.012); q = lambda x, y: Fr (f (x, y, .010), f.x, f.y, f.z)
			turned (g, q (-.070, 0), [(.0265, -.002), (.0265, .003), (.0245, .0050), (.0215, .0050), (.0200, .0020)], 'anod', 26, (0, 0)); d = unit (f.z - f.y * .45); e = Fr (f (-.070, 0, .012), f.x, unit (np.cross (d, f.x)), d); turned (g, e, [(.0185, -.010), (.0190, .003), (.0170, .0075), (.0110, .0085), (.0100, .0020), (.001, .0020)], 'black', 22); turned (g, e, [(.0052, .001), (.0052, .0090), (.0040, .0100), (.0005, .0102)], 'steel', 12)
			turned (g, q (.0, 0), [(.0225, -.002), (.0225, .003), (.0205, .0048), (.0175, .0048), (.0165, .0015)], 'anod', 26, (0, 0)); turned (g, q (0, 0), [(.0168, .0008), (.0120, .0028), (.0005, .0034)], 'white', 20)
			slab (g, q (.066, .004), .030, .022, -.001, .0035, 'key', .004, .0012); decal (g, Fr (f (.066, -.018, .0102), f.x, f.y, f.z), .030, .0090, 'call', [('CALL', .0052, True)], look='black')
			for x in (-.104, .104): fast (g, f (x, -.024, .010), f.z, .0030, 'flush', z)
		for i, (y, z) in enumerate (((.832, 4.02), (1.185, 5.08), (1.225, 4.63))):          # (hook and loop: where one hangs a tablet, a bag, a light)
			f = s.on_wall (at, y, z, sx, .0028); panel (s.soft, Flat (f), [(-.032, -.020), (.032, -.020), (.032, .020), (-.032, .020)], 'loop', h=.0016, b=.0012, r=.005, rim=.002, step=.05, drop=.001) if i else None
		for i, (y, z) in enumerate (((1.325, 4.38), (1.325, 4.94), (1.322, 5.42))): f = s.on_wall (at, y, z, sx, .0024); decal (g, f, .052, .011, 'liner%d%s' % (i, side), [('LINER PNL  501-%d%s' % (41 + i, side), .0052, True)], look='grey')
		f = s.on_wall (at, .80 + .022, 3.990, sx, .0024)
	# ---- overhead
	def roof (s):
		w = s.w; g = s.hard; x = lambda z: X_BAND (z) - .026; edge = lambda sx, a, b, n=8: [(w.tx (sx * x (z), z), z) for z in np.linspace (a, b, n)]
		cut = [(3.916, 4.46 - .014), (4.46 + .014, 5.02 - .014), (5.02 + .014, 5.50 - .014), (5.50 + .014, 6.16 - .014), (6.16 + .014, 6.352)]
		for i, (a, b) in enumerate (cut):
			q = edge (1, a, b) + [(w.tx (x (b) * t, b), b) for t in np.linspace (.9, -.9, 11)] + edge (-1, b, a) + [(w.tx (x (a) * t, a), a) for t in np.linspace (-.9, .9, 11)]
			if i == 4: panel (g, w, q, 'matt', b=.003, r=.006, h=.002, rim=.010)
			else: panel (s.soft, w, q, 'fab', prof=roll (.003, .010, .006), r=.008, puff=.003, wide=.09, step=.055)
		# the two bands: one extruded section from the windscreen's posts to the bulkhead
		for sx in (1, -1):
			zs = np.linspace (6.355, BACK + .004, 44); at = w.side (sx); W = [at (w.tx (X_BAND (z), z), z) for z in zs]; P = np.array ([p for p, n in W]); N = np.array ([n for p, n in W]); P[0] -= N[0] * .014; P[1] -= N[1] * .006
			N = np.array ([unit (N[max (0, i - 2):i + 3].sum (0)) for i in range (len (N))]); strip (g, P, N, [(-.036, -.014), (-.036, .010), (-.0345, .0150), (-.0305, .0190), (-.0250, .0205), (-.0125, .0208), (-.0112, .0200), (-.0105, .0165), (.0105, .0165), (.0112, .0200), (.0125, .0208), (.0250, .0205), (.0305, .0190), (.0345, .0150), (.036, .010), (.036, -.014)], 'anod')
			for z in np.arange (4.02, 6.3, .185): p, n = at (w.tx (X_BAND (z), z), z); fast (g, p + n * .0165, n, .0044, 'flush', z * 5)
		for z in CROSS:
			X = X_BAND (z) - .034; W = [w (w.tx (t, z), z) for t in np.linspace (X, -X, 25)]; strip (g, [p for p, n in W], [n for p, n in W], [(-.020, -.008), (-.020, .0060), (-.0185, .0088), (-.0150, .0100), (.0150, .0100), (.0185, .0088), (.020, .0060), (.020, -.008)], 'anod', ends=False)
			for t in (-.72, -.24, .24, .72): p, n = w (w.tx (X * t, z), z); fast (g, p + n * .0100, n, .0040, 'flush', t * 9)
	# ---- the bulkhead behind, round the airlock's door: moulded panels to the lining all round
	def bulkhead (s):
		w = s.w; f = Flat (Fr ((0, 0, BACK), (1, 0, 0), (0, 1, 0), (0, 0, 1))); rim = lambda a, b, n: [(lambda p: (p[0] * k (p), CY + (p[1] - CY) * k (p))) (w.p (t, 3.93)) for t in np.linspace (a, b, n)]; k = lambda p: 1 - .012 / math.hypot (p[0], p[1] - CY); g = s.hard
		ta, tb = w.tx (.300, 3.93), w.ty (1.055, 3.93); door = [(x, .640 + y) for x, y in ((.383, .55), (.372, .575), (.340, .600), (.300, .612))]
		top = rim (ta, 180 - ta, 11) + [(-.300, .640 + .614), (.300, .640 + .614)]; panel (g, f, top, 'mould', h=.004, b=.0025, r=.012, dir=(1, 0, 0))
		for sx in (1, -1):
			q = [(.306, .640 + .614)] + [(.345, .640 + .606), (.374, .640 + .585), (.386, .640 + .545), (.386, .020)] + [(1.60, .020), (1.60, CHAIR - .03)] + rim (w.ty (CHAIR + .02, 3.93), ta - .8, 22); q = [(sx * x, y) for x, y in q]; panel (g, f, q, 'mould', h=.004, b=.0025, r=.008, dir=(1, 0, 0))
			for x, y in ((.33, 1.300), (.33, 1.560)): fast (g, A3 (sx * x, y, BACK + .004), (0, 0, 1), .0050, 'quarter', y * 9)
			fast (g, A3 (sx * .275, 1.290, BACK + .004), (0, 0, 1), .0050, 'quarter', .4)

# ---------------------------------------------------------------- the glare shield

def shield (page, s, base):
	"""the padded brow over the main page, the deck from it to the windscreen's frames, and the cover on either side of the page"""
	k = S * 1e-3 * PS; V, W, O_ = A3 (*V_AXIS), A3 (*W_AXIS), A3 (*ORIGIN); at = lambda x, y, h=0.0: O_ + A3 ((x - 960) * k, 0, 0) + V * (540 - y) * k + W * h * 1e-3; g = s.soft; x0 = at (1921, 0)[0]; Y0 = 441.2
	# the brow
	pr = [(1.0, -3.0), (1.0, 4.0), (1.4, 12.0), (2.2, 18.0), (3.4, 21.8), (4.8, 23.0), (6.1, 22.0), (7.0, 18.5), (7.4, 12.0), (7.3, 4.0), (6.6, -4.0), (5.2, -12.0)]; xs = np.concatenate ([[-x0, -x0 + .0015, -x0 + .005], np.linspace (-x0 + .012, x0 - .012, 13), [x0 - .005, x0 - .0015, x0]]); P = [A3 (x, 0, 0) + at (960, Y0) for x in xs]
	sec = []          # (rounded at its ends)
	for i, x in enumerate (xs): q = {0: .45, 1: .74, 2: .93}.get (min (i, len (xs) - 1 - i), 1.0); sec.append ([A3 (x, 0, 0) + at (960, Y0) + V * (4.2 + (a - 4.2) * q) * 1e-3 + W * (b * q) * 1e-3 for a, b in pr])
	sec = np.array (sec); cen = sec.mean (1); ac = np.concatenate ([[0], np.cumsum (np.linalg.norm (np.diff (sec[5], axis=0), axis=1))]); ch = chart (); m = {}
	for i in range (len (xs) - 1):
		for j in range (len (pr) - 1): q = [sec[i, j], sec[i + 1, j], sec[i + 1, j + 1], sec[i, j + 1]]; c = np.mean (q, 0); face (g, m, q, (c - (cen[i] + cen[i + 1]) / 2) * (0, 1, 1), 'hidedark', [(xs[i], ac[j]), (xs[i + 1], ac[j]), (xs[i + 1], ac[j + 1]), (xs[i], ac[j + 1])], ch, [(xs[i], ac[j]), (xs[i + 1], ac[j]), (xs[i + 1], ac[j + 1]), (xs[i], ac[j + 1])])
	for i in (0, -1):
		q = sec[i]; c = q.mean (0); n = A3 (-1 if i == 0 else 1, 0, 0); f = lambda p: ((p - c) @ W, (p - c) @ V); c2 = chart ()
		for a, b in zip (q, list (q[1:]) + [q[0]]): face (g, {}, [c, a, b], n, 'hidedark', [f (c), f (a), f (b)], c2)
	# where the frames end below: the middle pane's, the side panes'
	mid = next (i for i, (L, c, n) in enumerate (s.panes) if abs (c[0]) < .1); sid = max ((i for i, (L, c, n) in enumerate (s.panes) if c[0] > .2), key=lambda i: s.panes[i][1][2]); lm = s.lip[mid]; lm = lm[(lm[:, 1] < .90) & (np.abs (lm[:, 0]) < .40)]; zf, yf = lm[:, 2].mean (), lm[:, 1].mean ()
	ls = s.lip[sid]; ls = ls[ls[:, 1] < .93]; ls = ls[np.argsort (ls[:, 2])]; edge = lambda z: A3 (np.interp (z, ls[:, 2], ls[:, 0]), np.interp (z, ls[:, 2], ls[:, 1]), z); q0 = sec[5][-1]; top = A3 (0, q0[1], q0[2]); ease = lambda t: t * t * (3 - 2 * t)
	zs = np.concatenate ([[top[2]], np.linspace (top[2] + .03, zf - .02, 7), [zf + .004]]); yc = lambda z: float (np.interp (z, (top[2], 6.62, 6.75, zf), (top[1], .966, .915, yf + .002)))
	row = lambda z: [A3 (x, yc (z), z) for x in np.linspace (-x0, x0, 13)]; sheet (g, [row (z) for z in zs], (0, 1, 0), 'cover')
	T = np.linspace (0, 1, 15); slope = V[2] / V[1]; xw = lambda y, z: float (s.w.p (s.w.ty (max (y, .40), z), z)[0]) + .004
	for sx in (1, -1):
		cols = []
		for t in T:
			D = []
			for z in zs[::-1]: e = edge (min (z, 6.93)); e = A3 (e[0] + .004, e[1] + .002, z); D.append (A3 (x0 + (e[0] - x0) * t, yc (z) + (e[1] - yc (z)) * ease (min (1, t / .85)), z))
			c = D[-1]; bot = .700 - .27 * (c[1] - .700) / .3; R = []
			for u in np.linspace (0, 1, 9)[1:]: y = c[1] + (bot - c[1]) * u; z = top[2] + .004 + (y - top[1]) * slope - .010 * math.sin (math.pi * u) * math.sin (math.pi * min (1, t * 1.2)); x1 = xw (y, z); R.append (A3 (x0 - .002 + (x1 - x0) * t ** (1 - .15 * u), y, z))
			a, b = D[-2], R[0]; r = .30          # (the crest rounded)
			L = D[:-1] + [(1 - q) ** 2 * (c + (a - c) * r) + 2 * q * (1 - q) * c + q * q * (c + (b - c) * r) for q in np.linspace (0, 1, 6)] + R; cols.append (L)
		G = np.array (cols).transpose (1, 0, 2) * (sx, 1, 1); n = np.cross (np.gradient (G, axis=0), np.gradient (G, axis=1)); eye = A3 (0, 1.4, 5.9); n *= np.sign ((n * (eye - G)).sum (2))[..., None]; sheet (g, G, n, 'cover', 'v'); page.cover = getattr (page, 'cover', {}); page.cover[sx] = G
		i = len (zs) - 2; tube (g, [p + A3 (-sx * .001, 0, 0) + n[j, 0] * .0015 for j, p in enumerate (G[:, 0]) if j >= i], .0042, 'hidedark', 8)          # (piping along the page's edge)

# ---------------------------------------------------------------- what dgv_seat's shapes become on these pages

class Hero:
	def __init__ (s): import dgv_cabin_kit, dgv_seat; dgv_cabin_kit.AT = dgv_seat.AT          # (one offset for both kits)
	fine = 1.0
	def rect (s, w, l, dx=0.0): return [(-w / 2, -l / 2), (w / 2, -l / 2), (w / 2 - dx, l / 2), (-w / 2 + dx, l / 2)]
	def pad (s, p, g, piping):
		"""a cushion: its edge rolled over, bent as a body is, sewn across"""
		w, l, h = p.w, p.l, p.h; small = min (w, l) < .2; fine = Pad.thin if max (w, l) > .15 else 1;          # (the small ones stand at a passer-by's eye)
		back = getattr (p, 'back', False); r = .36 * min (w, l) if small else .034; st = (.030 if small else .036) / fine
		def bend (x, y):
			if small: return -.10 * h * (2 * y / l) ** 4
			u = 2 * x / w; v = 2 * y / l; return .010 * u * u + (.013 * math.exp (-((v + .42) / .36) ** 2) - .006 * v * v if back else .008 * (v - .2) ** 2 - .010 * max (0, v - .55) ** 2 * 4)
		near = lambda y: sum (math.exp (-abs ((y - q) / .0085) ** 1.25) for q in p.sew); p.sunk = lambda x, y: p.depth * near (y); ln = lambda y, e: [(x, y) for x in np.linspace (-w / 2 + e, w / 2 - e, 2 + math.ceil (w / st))]
		p.on = panel (g, Flat (p.fr, bend), s.rect (w, l, .012 if back else 0), 'lip', prof=roll (h * (.80 if small else .72), r, n=7 if fine == 1 else 5, e=2.0), r=(.40 if small else .15) * min (w, l), puff=h * .16, wide=.10 if not small else .05, step=st, cut=.030 / fine, n=8 if fine == 1 else 5, up=(lambda x, y: -p.depth * near (y)) if p.sew else None, lines=[ln (y, .040) for y in p.sew], rows=[ln (y + d, .040) for y in p.sew for d in ((-.018, -.008, .008, .018) if fine == 1 else (-.012, .012))])
		if piping: L = p.on.outline; tube (piping, [Flat (p.fr, bend) (*q)[0] + p.fr.z * .003 for q in L], .0036, 'rubber', 7 if fine == 1 else 5, closed=True)
	def screw (s, g, p, n, r): fast (g, A (p) - 0, n, min (r, .0055), 'flush' if r < .0036 else 'quarter' if r > .0052 else 'hex', (p[0] * 31 + p[2] * 17) % 6.3, k=10 if r < .0045 else 12)
	def belt (s, g, P, N, w):
		P = [A (p) for p in P]; N = [unit (A (n)) for n in N]
		if len (P) > 3:          # (drawn tight: small dips bridged)
			Q = [p.copy () for p in P]
			for _ in range (2):
				for i in range (2, len (P) - 2): Q[i] = (Q[i - 1] + 2 * Q[i] + Q[i + 1]) / 4 if (Q[i - 1] + Q[i + 1] - 2 * Q[i]) @ N[i] > 0 else Q[i]
			P = Q
		if len (P) > 2:          # (round where it folds, no more points than that takes)
			P, N = smooth (P, 5), [unit (n) for n in smooth (N, 5)]; keep = [0]
			for i in range (1, len (P) - 1):
				k = keep[-1]; bent = math.degrees (math.acos (min (1, unit (P[i + 1] - P[i]) @ unit (P[k + 1] - P[k])))) + .5 * math.degrees (math.acos (min (1, N[i] @ N[k])))
				if (bent > 9 and math.dist (P[i], P[k]) > .0022) or math.dist (P[i], P[k]) > .026: keep.append (i)
			P, N = [P[i] for i in keep + [len (P) - 1]], [N[i] for i in keep + [len (P) - 1]]
		web (g, [p + n * .0005 for p, n in zip (P, N)], N, w)
	def plate_on (s, sh, g, surf, w, l, h, cls, r, b, screws, puff):
		f = lambda x, y: surf (x / w, y / l); soft_ = puff > 0
		on = panel (g, f, s.rect (w, l), cls, prof=roll (h, .012, .006) if soft_ else None, h=h, b=min (b, .003), r=max (r, .014), puff=puff, wide=.09, step=.05, rim=.010, drop=.006)
		if screws:
			for x in (-1, 1):
				for y in (-1, 1): p, n = on (x * (w / 2 - screws), y * (l / 2 - screws)); fast (sh.parts, p, n, .0050, 'quarter', x + 2 * y)
	def fairing (s, sh, at, w, l, sd, top, M, F, G):
		"""between Main and a side page: a knee pad sewn on its board (port with a pocket for the charts), rolls in the joints round it, and
		a screwed plate in the corner beside the Systems page. The seat's switches sit on the starboard one: its height there is the old plate's"""
		D, f = sh.dark, lambda x, y: at (x / w, y / l); X, Y = .462 * w, .440 * l; q = (-.17 * l, .13 * l); crease = lambda x, y: -.0022 * sum (math.exp (-((y - c) / .0045) ** 2) for c in q)
		pad = panel (D, f, s.rect (2 * X, 2 * Y), 'hidedark', prof=roll (.0050, .011, .006, n=6), r=.026, step=.05, cut=.04, puff=.0 if sd > 0 else .004, wide=.05, up=crease, lines=[[(x, c) for x in np.linspace (-X + .016, X - .016, 9)] for c in q], rows=[[(x, c + e) for x in np.linspace (-X + .016, X - .016, 9)] for c in q for e in (-.007, .007)])
		if sd < 0:
			x0, x1, y0, y1 = -.60 * X, .60 * X, -.86 * Y, -.12 * Y; pk = panel (D, lambda x, y: pad (x, y), [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], 'lip', prof=roll (.0085, .010, .004, n=5), r=.012, step=.05, puff=.004, wide=.04)
			L = [pk (x, y1 - .011) for x in np.linspace (x0 + .012, x1 - .012, 9)]; web (D, [p + n * .0006 for p, n in L], [n for p, n in L], .016)
		roll_ = lambda g, P, r, c, n: tube (g, smooth ([A (p) for p in P], 3), r, c, n)
		d0, d1, up_ = unit (top[1] - top[0]), unit (top[4] - top[3]), A ((0, .002, 0)); roll_ (D, [top[0] + d0 * .004 - A (W_AXIS) * .034, top[0] + d0 * .013 - A (W_AXIS) * .010, top[0] + d0 * .026 + up_] + [p + up_ for p in top[1:4]] + [top[4] - d1 * .010, top[4] + d1 * .012 - A ((0, .022, 0))], .0095, 'lip', 10)          # (its ends go in behind the page and under the bezel); roll_ (sh.parts, [M + (G - M) * t for t in (0, .5, 1)], .0040, 'rubber', 8)
		n = unit (np.cross (F - M, G - M)); n = n if n[2] < 0 else -n; c = (M + F + G) / 3; u = unit (F - M); v = np.cross (n, u); T = [((p - c) @ u, (p - c) @ v) for p in (M, F, G)]; ar = sum (a[0] * b[1] - a[1] * b[0] for a, b in zip (T, T[1:] + T[:1])); T = T if ar > 0 else T[::-1]
		T = [(x * .70, y * .70) for x, y in T]; pl = panel (sh.body, Flat (Fr (c, u, v, n)), T, 'plate', h=.0035, b=.002, r=.014, step=.09, rim=.008)
		for x, y in T: p, k = pl (x * .72, y * .72); fast (sh.parts, p, k, .0042, 'quarter', x * 20)
	def bent (s, P, r, n=7):
		"""a line through the points, its corners bent round by r"""
		P = [A (p) for p in P]; out = [P[0]]
		for i in range (1, len (P) - 1):
			a, b = unit (P[i - 1] - P[i]), unit (P[i + 1] - P[i]); h = math.acos (max (-1, min (1, a @ b))) / 2; k = min (r / math.tan (h), .48 * np.linalg.norm (P[i - 1] - P[i]), .48 * np.linalg.norm (P[i + 1] - P[i])); w = math.sin (h); p, q = P[i] + a * k, P[i] + b * k
			out += [((1 - t) ** 2 * p + 2 * w * t * (1 - t) * P[i] + t * t * q) / ((1 - t) ** 2 + 2 * w * t * (1 - t) + t * t) for t in np.linspace (0, 1, n)] if h < 1.5 else [P[i]]
		return out + [P[-1]]
	def rail (s, W, P, n): m = n[0]; d = A3 (0, 0, .024); a, b = P[0] - d, P[-1] + d; return s.bent ([a + (W[0][0] - P[0]) * .97, a] + list (P[1:-1]) + [b, b + (W[-1][0] - P[-1]) * .97], .026)
	def shells (s, sh, pan, bk, part, own, pilot):
		"""the back's shell: a moulding, crowned, narrower at the shoulders, its edge rolled; in it a recessed service panel, a pocket, the data plate"""
		part ('Back'); B, T, P, C, Dk = own (); f = Fr (bk (0, .31, 0), bk.x, bk.y, -bk.z); crown = lambda x, y: .010 - .016 * (2 * x / .53) ** 2 - .012 * (2 * y / .66) ** 4; st = .05 if pilot else .08
		pts = [(-.262, -.33), (.262, -.33), (.262, .12), (.215, .33), (-.215, .33), (-.262, .12)]; pr = [(.030, -.004), (.008, -.004), (.0015, .0005), (0, .006), (0, .018)] + [(.026 * (1 - math.cos (t)), .018 + .026 * math.sin (t)) for t in np.linspace (.25, math.pi / 2, 6 if pilot else 4)]
		on = panel (B, Flat (f, crown), pts, 'trim', prof=pr, r=.060, step=st, cut=.05, n=7 if pilot else 4); face_ = lambda x, y: (on (x, y)[0], Flat (f, crown) (x, y)[1])
		panel (B, face_, [(-.150, -.02), (.150, -.02), (.150, .20), (.125, .245), (-.125, .245), (-.150, .20)], 'strip', h=.0035, b=.002, r=.022, step=.08, rim=.006)
		for x in (-.132, .132):
			for y in (.0, .19): p, n = face_ (x, y); fast (P, p + n * .0035, n, .0050, 'quarter', x * 9 + y)
		panel (Dk, face_, [(-.165, -.250), (.165, -.250), (.165, -.055), (-.165, -.055)], 'lip', prof=roll (.012, .012, n=5), r=.024, step=.07, puff=.006, wide=.06)          # (a stowage pocket)
		p, n = face_ (0, .222); y = unit (f.y - n * (f.y @ n)); decal (P, Fr (p + n * .0036, f.x, y, n), .075, .030, 'seat_%s' % ('pilot' if pilot else 'pax'), [('SEAT ASSY  %s' % ('PILOT' if pilot else 'PASSENGER'), .0050, True), ('P/N 501-25-%s   16 g FWD' % ('1100' if pilot else '2100'), .0040, False), ('INSPECT HARNESS EVERY 100 FLIGHTS', .0032, False)])
	def headrest (s, sh, h, C, Dk, B, P):
		w, l = .292, .172; b = lambda x, y: .040 * min (1, max (0, (abs (x) - .070) / .075)) ** 1.6 - .010 * (2 * y / l) ** 2; b2 = lambda x, y: .002 - b (x, y) - .010 * (2 * y / l) ** 2; fine = Pad.thin
		panel (C, Flat (h, b, True), s.rect (w, l, .012), 'lip', prof=roll (.046, .030, .006, n=7 if fine == 1 else 5), r=.048, step=.026 / fine, cut=.026 / fine, n=8 if fine == 1 else 5, puff=.008, wide=.05, up=lambda x, y: -.006 * math.exp (-abs ((abs (x) - .082) / .006) ** 1.3), lines=[[(sx * .082, y) for y in np.linspace (-.062, .062, 9)] for sx in (-1, 1)], rows=[[(sx * (.082 + d), y) for y in np.linspace (-.062, .062, 9)] for sx in (-1, 1) for d in (-.010, .010)])
		g = Fr (h.o, -h.x, h.y, -h.z); panel (B, Flat (g, b2, True), s.rect (w - .012, l - .012, .012), 'trim', prof=[(.006, -.012), (0, -.008), (0, .010)] + [(.018 * (1 - math.cos (t)), .008 + .018 * math.sin (t)) for t in np.linspace (.3, math.pi / 2, 5)], r=.048, step=.06, cut=.035, n=6)
	def lock_signs (s, k, IN, OUT, ZF, ZA, X, BAYZ):
		"""the airlock: kick plates round its foot, its placards"""
		P = k.parts; T = k.trim
		for z, w, x, a, b in ((ZF, -1, .56, 'CABIN', 'EQUALISE BEFORE OPENING'), (ZA, 1, -.60, 'PAYLOAD BAY', 'VACUUM   -   SUIT PRESSURE CHECKED')): decal (P, Fr ((x, .905, z + w * .0028), (-w, 0, 0), (0, 1, 0), (0, 0, w)), .20, .044, 'lock_%d' % w, [(a, .0125, True), (b, .0066, False)], look='yellow' if w > 0 else 'grey')
		for sx in (1, -1):
			for i, (y, t) in enumerate (((.070, 'TETHERS'), (.590, 'EVA TOOLS'), (1.170, 'PLSS SERVICE'))): decal (P, Fr ((sx * (X - .0124), y, (ZF + ZA) / 2 + sx * .19), (0, 0, -sx), (0, 1, 0), (-sx, 0, 0)), .11, .020, 'lock_%d%d' % (i, sx > 0), [('%s  %d' % (t, 1 + (sx > 0)), .0088, True)], look='black')
	def leaf_signs (s, P, d, z0, z1, signs):
		"""a door says where it leads, on either side"""
		for (z, w), t in zip (((z1, 1), (z0, -1)), signs): decal (P, Fr ((0, d['y'] + d['win'] + .148, z + w * .0004), (-w, 0, 0), (0, 1, 0), (0, 0, w)), .20 if len (t) < 9 else .26, .034, 'door_' + t + '%.1f' % z1, [(t, .0190, True)], look='grey' if t != 'PAYLOAD BAY' or w < 0 else 'yellow')
	def floor (s, sh):
		"""deck plates with a raised grip, between them the seats' tracks"""
		f = Flat (Fr ((0, FLOOR, 0), (1, 0, 0), (0, 0, 1), (0, 1, 0))); T, P = sh.trim, sh.parts
		for x0, x1 in ((-.335, .335), (.341, 1.36), (-1.36, -.341)):
			for z0, z1 in ((3.93, 4.62), (4.626, 5.30), (5.306, 5.915 if abs (x0 + x1) < .1 else 6.00)) + (((6.006, 6.68),) if abs (x0 + x1) > .1 else ()):
				if abs (x0 + x1) > .1 and z0 > 5.3: x0, x1 = (.341, 1.12 if z0 < 6 else .86) if x0 > 0 else (-1.12 if z0 < 6 else -.86, -.341)
				on = panel (T, f, [(x0, z0), (x1, z0), (x1, z1), (x0, z1)], 'grip2', h=.005, b=.002, r=.014, step=.20, cut=.2, rim=.010, n=4)
				for a in (x0 + .024, x1 - .024):
					for b in (z0 + .024, z1 - .024): fast (P, on (a, b)[0], (0, 1, 0), .0068, 'quarter', a * 7 + b)
		for sx in (-1, 1):          # the passengers' tracks: machined rails with their lock holes
			for x in (sx * .445, sx * .795):
				zs = np.linspace (3.96, 5.30, 8); strip (P, [A3 (x, FLOOR + .005, z) for z in zs], [(0, 1, 0)] * 8, [(-.019, -.002), (-.019, .0045), (-.017, .0062), (.017, .0062), (.019, .0045), (.019, -.002)], 'track')
		decal (P, Fr ((0, FLOOR + .0056, 4.00), (-1, 0, 0), (0, 0, -1), (0, 1, 0)), .30, .030, 'step', [('AIRLOCK   -   MIND THE SILL', .016, True)], look='yellow')

# ---------------------------------------------------------------- the seat, lock and nose pages: from tiling textures to the cabin's atlases

GROUND = {'face_plate': ('cabhard', {'plate': 'mould'}), 'face_slate': ('cabhard', {'plate': 'slate'}), 'face_strip': ('cabhard', {'plate': 'strip'}), 'parts': ('cabhard', {}), 'pads': ('cabsoft', {'lip': 'hide'}), 'padsdark': ('cabsoft', {'lip': 'hidedark'}), 'belt': ('cabsoft', {'lip': 'web'})}
def adopt (page):
	"""the page's groups on the atlases with places of their own"""
	for g in page.groups.values ():
		if g.mat not in GROUND: continue
		g.mat, m = GROUND[g.mat]; m = {CLS[a]: CLS[b] for a, b in m.items ()}; g.f = [(q, m.get (c, c), e, i) for q, c, e, i in g.f]; g.uvq = None
		if g.mat == 'cabsoft': g.smooth = 75
		for k in ('tile', 'dens', 'cap'):
			if hasattr (g, k): delattr (g, k)
	return page
