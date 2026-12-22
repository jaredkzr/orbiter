# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The 3D cockpit's shell (dgv_panel.py exports it as page 'seat'): the housings that carry the four pages, the pilot's seat, four seats
for passengers, the door behind them, floor, grab rails and ceiling lamps. In the vessel's frame, metres (left-handed: x right, y up, z ahead)."""

import math
import numpy as np
from dgv_panel_kit import *

EYE = np.array (EYE); FLOOR = -.02; BACK = 3.902          # the bulkhead's face
PILOT = (0, -.130, .43)          # the seats, moved from where the pilot's is drawn (pan's middle y .468, z 5.415)
PASSENGERS = [(sx * .62, -.09, z) for z in (-.52, -1.20) for sx in (-1, 1)]
A3 = lambda *p: np.array (p, float)
def unit (v): return v / np.linalg.norm (v)

# ---------------------------------------------------------------- solids

AT = np.zeros (3)          # what is drawn next stands this much further on
def emit (g, m, ps, cls, edge=0):
	q = []
	for p in ps:
		i = g._i (m, unplace (p + AT))
		if i not in q: q.append (i)
	if len (q) > 2: g.f.append ((q, CLS[cls], edge, 0))
def solid (g, rings, cls, caps=(1, 1), closed=False, edge=()):
	"""rings of points, skinned, its faces turned outwards by the volume; caps: which ends are shut (fans: convex ends); closed: the last ring joins the first"""
	R = [np.asarray (r, float) for r in rings]; N = len (R[0]); c0 = np.mean ([r.mean (0) for r in R], 0); F = []; K = len (R)
	cl = cls if isinstance (cls, (list, tuple)) else [cls] * K
	for k in range (K if closed else K - 1):
		a, b = R[k], R[(k + 1) % K]; F += [((a[i], b[i], b[(i + 1) % N], a[(i + 1) % N]), cl[k], int (k in edge), 1) for i in range (N)]
	if not closed:
		for r, s, on, c in ((R[0], 1, caps[0], cl[0]), (R[-1], -1, caps[1], cl[-1])): m = r.mean (0); F += [((m, r[i], r[(i + 1) % N])[::s], c, 0, on) for i in range (N)]
	vol = sum (np.dot (p[0] - c0, np.cross (p[k] - c0, p[k + 1] - c0)) for p, *_ in F for k in range (1, len (p) - 1)); m = {}
	for p, c, e, on in F:
		if on: emit (g, m, p if vol < 0 else p[::-1], c, e)
class Fr:
	"""a frame: a point and three directions"""
	def __init__ (s, o, x=(1, 0, 0), y=(0, 1, 0), z=(0, 0, 1)): s.o, s.x, s.y, s.z = (np.array (v, float) for v in (o, x, y, z))
	def __call__ (s, x, y, z=0.0): return s.o + s.x * x + s.y * y + s.z * z
def loop (w, h, r, n=4):
	"""a rectangle with round corners about 0, by its inset"""
	def f (d):
		a, b, q = w / 2 - d, h / 2 - d, max (r - d, 2e-4); return [(sx * (a - q) + q * math.cos (t), sy * (b - q) + q * math.sin (t)) for k, (sx, sy) in enumerate (((1, 1), (-1, 1), (-1, -1), (1, -1))) for t in (math.pi / 2 * (k + i / n) for i in range (n + 1))]
	return f
def slab (g, fr, w, h, z0, z1, cls, r=.01, b=.003, n=3, k=4, caps=(0, 1), low=False):
	"""a plate or box from z0 to z1, the edges of its far end rounded (low: of the near one too)"""
	pr = [(b * (1 - math.cos (math.pi / 2 * i / n)), z1 - b + b * math.sin (math.pi / 2 * i / n)) for i in range (n + 1)]; pr = ([(d, z0 + z1 - z) for d, z in pr[::-1]] if low else [(0, z0)]) + pr; f = loop (w, h, r, k); solid (g, [[fr (x, y, z) for x, y in f (d)] for d, z in pr], cls, caps)
def turned (g, fr, pr, cls, n=24, caps=(0, 1)): solid (g, [[fr (r * math.cos (a), r * math.sin (a), z) for a in np.arange (n) * 2 * math.pi / n] for r, z in pr], cls, caps)
def smooth (P, k=6):
	"""a curve through the points"""
	P = [np.array (p, float) for p in P]; out = []
	for i in range (len (P) - 1):
		a, b, c, d = P[max (0, i - 1)], P[i], P[i + 1], P[min (len (P) - 1, i + 2)]; out += [.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3) for t in np.arange (k) / k]
	return out + [P[-1]]
def tube (g, P, r, cls, n=10, caps=(1, 1), closed=False):
	P = [np.array (p, float) for p in P]; N = len (P); u = None; R = []
	for i in range (N):
		t = unit (P[(i + 1) % N] - P[i - 1]) if closed else unit (P[min (N - 1, i + 1)] - P[max (0, i - 1)]); u = unit (np.cross (t, (.31, .52, .79))) if u is None else unit (u - t * (u @ t)); w = np.cross (t, u); q = r[i] if isinstance (r, (list, tuple)) else r
		R.append ([P[i] + (u * math.cos (a) + w * math.sin (a)) * q for a in np.arange (n) * 2 * math.pi / n])
	solid (g, R, cls, caps, closed)
def grid (g, P, cls, to):
	"""a surface of points [rows, columns, 3], seen from the side `to`"""
	P = np.asarray (P, float); n = np.cross (P[1:, :-1] - P[:-1, :-1], P[:-1, 1:] - P[:-1, :-1]).sum ((0, 1)); m = {}; s = 1 if n @ np.array (to, float) < 0 else -1
	for i in range (P.shape[0] - 1):
		for j in range (P.shape[1] - 1): emit (g, m, [P[i, j], P[i + 1, j], P[i + 1, j + 1], P[i, j + 1]][::s], cls)
ease = lambda n: [(-1 if s < 0 else 1) * (1 - (1 - abs (s)) ** 1.9) for s in np.linspace (-1, 1, n)]
class Pad:
	"""a stuffed cushion on a frame (z: outwards): w x l, h high at its middle, sewn across at the places `sew` along y; `hollow`: sunk along the middle"""
	def __init__ (s, fr, w, l, h, sew=(), depth=.012, hollow=0.0, m=5.0, e=2.6): s.fr, s.w, s.l, s.h, s.sew, s.depth, s.hollow, s.m, s.e = fr, w, l, h, sew, depth, hollow, m, e
	def hgt (s, x, y):
		u, v = min (1, abs (2 * x / s.w)), min (1, abs (2 * y / s.l)); k = ((1 - u ** s.m) * (1 - v ** s.m)) ** (1 / s.e); return k * (s.h - s.hollow * (1 - u * u) - s.depth * sum (math.exp (-abs ((y - q) / .0075) ** 1.3) for q in s.sew))
	def at (s, x, y, up=0.0): return s.fr (x, y, s.hgt (x, y) + up)
	thin = 1.0          # (fewer rows on seats seen from further off)
	def make (s, g, piping=None, nu=17, nv=23):
		nu, nv = (int (n * Pad.thin) // 2 * 2 + 1 for n in (nu, nv))
		ys = sorted ({round (q * s.l / 2, 5) for q in ease (nv)} | {round (q + d, 5) for q in s.sew for d in (-.022, -.013, -.007, -.003, 0, .003, .007, .013, .022) if abs (q + d) < s.l / 2}); xs = [q * s.w / 2 for q in ease (nu)]
		grid (g, [[s.at (x, y) for x in xs] for y in ys], 'lip', s.fr.z)
		if piping: f = loop (s.w, s.l, min (s.w, s.l) * .16, 5); tube (piping, [s.fr (x, y, .003) for x, y in f (0)], .0042, 'rubber', 7, closed=True)
def screw (g, p, n, r=.0045, cls='stud'):
	n = unit (np.array (n, float)); u = unit (np.cross (n, (.3, .5, .8))); turned (g, Fr (p, u, np.cross (n, u), n), [(r, 0), (r * .88, r * .35), (r * .5, r * .55)], cls, 10)
def belt (g, P, N, w, t=.0024):
	"""webbing along the points P, lying with its back to -N"""
	P = [np.array (p, float) for p in P]; R = []
	for i in range (len (P)): d = unit (P[min (len (P) - 1, i + 1)] - P[max (0, i - 1)]); n = unit (np.array (N[i], float)); s = unit (np.cross (d, n)); n = np.cross (s, d); n = n if n @ N[i] > 0 else -n; R.append ([P[i] + s * w / 2, P[i] + s * (w / 2 - .003) + n * t, P[i] - s * (w / 2 - .003) + n * t, P[i] - s * w / 2])
	solid (g, R, 'lip')

# ---------------------------------------------------------------- the shell

KINDS = (('Body', 'face_slate', PTILE), ('Trim', 'face_strip', PTILE), ('Pads', 'pads', .22), ('PadsDark', 'padsdark', .22), ('Belts', 'belt', .05), ('Parts', 'parts', None, .13 * PS))          # name, material, repeat of a tiling texture [m], density on the atlas
class Shell:
	def __init__ (s, bvh):
		s.bvh = bvh; g = lambda n, m, tile=None, dens=None: s._g (n, m, tile, dens)
		s.body, s.trim, s.cloth, s.dark, s.web, s.parts = s.own = [g ('Seat' + n, *q) for n, *q in KINDS]
		s.pax = [g ('Pax' + n, *q) for n, *q in KINDS]          # (the passengers' seats: groups of their own)
	def _g (s, n, m, tile=None, dens=None):
		g = Grp (n, m)
		if tile: g.tile = tile
		if dens: g.dens = dens
		return g
	def ray (s, p, d, far=1.5):
		r = s.bvh.ray_cast (Vector (p), Vector (unit (np.array (d, float)))); return (np.array (r[0]), np.array (r[1])) if r[0] is not None else (np.array (p, float) + unit (np.array (d, float)) * far, -unit (np.array (d, float)))
	# ---- a page's frame: x right, y up on the page, z to the pilot
	def page (s, key): _, mid, yaw, pitch, k = next (q for q in PLACE if q[0] == key); X, V, W = axes (yaw, pitch); return Fr (mid, X, V, W), 960 * S * 1e-3 * k, 540 * S * 1e-3 * k
	def bezel (s, fr, a, b, depth):
		"""the raised, screwed frame round a page's edge, and the box behind it: gives the box's outline there"""
		f = loop (2 * a, 2 * b, .003, 5); g2 = lambda o: loop (2 * a + 2 * o, 2 * b + 2 * o, .003 + max (0, o), 5) (0)
		pr = [(-.0018, -.010), (-.0018, .0012), (-.0008, .0030), (.0012, .0040), (.0105, .0040), (.0122, .0033), (.0130, .0016), (.0130, -.0110), (.0112, -.0130), (.0085, -.0130)]
		solid (s.trim, [[fr (x, y, h) for x, y in g2 (o)] for o, h in pr] , 'plate', (0, 0)) if 0 else s.skin (s.trim, [[fr (x, y, h) for x, y in g2 (o)] for o, h in pr], fr.o)
		for n, L, along in ((round (2 * a / .10), 2 * a, 0), (round (2 * b / .10), 2 * b, 1)):
			for i in range (n):
				t = (i + .5) / n * L - L / 2
				for sd in (-1, 1): screw (s.parts, fr (*((t, sd * (b + .0060)) if along == 0 else (sd * (a + .0060), t)), .0040), fr.z, .0034)
		R = [[fr (x, y, h) for x, y in g2 (.0085)] for h in (-.0125, -depth)]
		return R
	def skin (s, g, rings, inside, flip=False):
		"""an open band round `inside`: every facet faces away from the band's own core (its middle line)"""
		R = np.array (rings, float); core = R.mean (0); m = {}; K, N = R.shape[:2]
		for k in range (K - 1):
			for i in range (N):
				j = (i + 1) % N; q = [R[k, i], R[k + 1, i], R[k + 1, j], R[k, j]]; n = np.cross (q[1] - q[0], q[3] - q[0]) + np.cross (q[2] - q[1], q[3] - q[1])
				out = R[[k, k + 1]][:, [i, j]].mean ((0, 1)) - core[[i, j]].mean (0); emit (g, m, q if n @ out < 0 else q[::-1], 'plate')

	def wing (s, key):
		"""a side page's housing on its console, which stands on the floor and reaches to the wall"""
		fr, a, b = s.page (key); D = unit (A3 (-fr.z[0], 0, -fr.z[2])); depth = .055; R = s.bezel (fr, a, b, depth); solid (s.body, R, 'plate', (0, 1)); e = a + .0085
		sp, cp = fr.y @ D, fr.y[1]          # (up the page goes outwards by sp and up by cp)
		low = lambda v, h: (v * sp + h * -cp * -1 if 0 else v * sp - h * cp, v * cp + h * sp)          # a place on the page (v up, h out) as (outwards, up) from its middle
		lo, hi = low (-b + .012, -.030), low (b + .0085, -.034); secs = []
		for u in np.linspace (-e + .004, e - .004, 7):
			o = fr.o + fr.x * u; P = lambda d, y: o + D * d + A3 (0, y, 0); ytop = fr.o[1] + hi[1] - .010
			def wall (y): p, n = s.ray (A3 (*(o + D * hi[0])[[0]], y, (o + D * hi[0])[2]), D, .4); return min ((p - o) @ D, hi[0] + .45) + .008
			front = lo[0] + .020; ys = [FLOOR + .006, FLOOR + .075]; yl = fr.o[1] + lo[1]
			q = [(front + .045, FLOOR), (front + .045, FLOOR + .070), (front, FLOOR + .078), (front, yl)] + [(lo[0] + (hi[0] - lo[0]) * t, yl + (ytop - yl) * t) for t in (.25, .5, .75, 1)] + [(hi[0] + .012, ytop - .003), (wall (ytop - .010), ytop - .010), (wall (.40), .40), (wall (.40), FLOOR)]
			secs.append ([A3 (*(o + D * d)[[0]], y, (o + D * d)[2]) for d, y in q])
		solid (s.body, secs, 'plate')
		# a panel on its front and one on its open end
		n = -D; f0 = fr.o + D * (lo[0] + .020); h = fr.o[1] + lo[1] - FLOOR - .078; slab (s.body, Fr (A3 (f0[0], FLOOR + .078 + h / 2 - .004, f0[2]), fr.x, (0, 1, 0), n), 2 * e - .06, max (.03, h - .030), -.001, .0045, 'plate', .012, .002) if h > .05 else None
		sd = 1 if key == 'rx' else -1; E = fr.o + fr.x * (e - .004) * sd; F = Fr (A3 (*(E + D * (hi[0] - .06))[[0]], .20, (E + D * (hi[0] - .06))[2]), D, (0, 1, 0), fr.x * sd); slab (s.body, F, .20, .30, -.001, .004, 'plate', .014, .002)
		for x in (-.085, .085):
			for y in (-.135, .135): screw (s.parts, F (x, y, .004), F.z)
		for i in range (5): slab (s.trim, Fr (F (0, -.055 + i * .016, .0035), F.x, F.y, F.z), .12, .007, 0, .0012, 'plate', .003, .0008, 1, 2)          # (a louvre)
		s.fillet (fr, a, b, sd)
	def fillet (s, fr, a, b, sd):
		"""the plain piece between Main's side and the wing's inner edge, below the slope that falls away beside Main"""
		O_, V, W = A3 (*ORIGIN), A3 (*V_AXIS), A3 (*W_AXIS); k = S * 1e-3 * PS; rows = []; main = lambda y, h: O_ + A3 (sd * 966.0 * k, 0, 0) + V * (540 - y) * k + W * h * PS * 1e-3
		for t in np.linspace (0, 1, 9): p = main (800 + 284 * t, 1.0); q = fr (-sd * (a + .0095 - .055 * t * t), b + .006 - (2 * b + .012) * t, -.016); c = (p + q) / 2; rows.append ([p, (p + c) / 2 + (c - (p + q) / 2) * .25, c, (q + c) / 2 + (c - (p + q) / 2) * .25, q])
		grid (s.body, rows, 'plate', EYE - rows[4][2])
		D = unit (A3 (-fr.z[0], 0, -fr.z[2])); q = rows[0][-1]; top = rows[0] + [q + D * d for d in (.08, .18, .32)]; back = [A3 (p[0], p[1] - .004, O_[2] + (p[1] - O_[1]) * V[2] / V[1] + .012) for p in top]; grid (s.body, [top, back], 'plate', (0, 1, 0))          # (its cover, forward to the slope and out to the wall)
		lo = rows[-1]; grid (s.body, [lo, [A3 (p[0], FLOOR, p[2] + .01) for p in lo]], 'plate', A3 (-sd * .5, 0, -1))          # (and down to the floor)
		sy, a2, b2 = s.page ('sys'); F = sy (sd * (a2 + .0085), b2 + .0085, -.016); M = A3 (*ORIGIN) + A3 (sd * 966 * k, 0, 0) - V * 543 * k - W * .009; G = rows[-1][-1]
		grid (s.body, [[M + (F - M) * t, M + (G - M) * t] for t in np.linspace (.001, 1, 5)], 'plate', EYE - F)          # (the corner left beside the Systems page)

	def under (s):
		"""the Systems page over the pilot's knees: its bezel, a flat box behind it, closed up to Main, and the two arms that carry it"""
		fr, a, b = s.page ('sys'); R = s.bezel (fr, a, b, .045); solid (s.body, R, 'plate', (0, 1)); k = S * 1e-3 * PS; V, W = A3 (*V_AXIS), A3 (*W_AXIS)
		lo = lambda x, h: A3 (*ORIGIN) + A3 (x, 0, 0) - V * 543 * k + W * h * 1e-3; e = a + .0085; m = 966 * k
		grid (s.body, [[fr (x * e, b + .0085, -.016) for x in np.linspace (-1, 1, 9)], [lo (x * m, -9) for x in np.linspace (-1, 1, 9)]], 'plate', EYE - fr.o)          # (from its far edge up to Main's lower one)
		for sd in (-1, 1):
			q = [fr (sd * e, b + .0085, -.016), lo (sd * m, -9), lo (sd * m, -40), fr (sd * e, b + .0085, -.055)]; solid (s.body, [q, [p + A3 (-sd * .004, -.002, .002) for p in q]], 'plate')
			P = [fr (sd * (a - .05), v, -.050) for v in (-.10, .10)]          # an arm forward and down to the footwell's wall
			solid (s.trim, [[p + A3 (d, 0, 0) for p in (P[0], P[1], A3 (P[1][0], .50, 6.70), A3 (P[1][0], .36, 6.70))] for d in (-.011, .011)], 'plate')
			for i in range (3): screw (s.parts, (P[1][0] - sd * .011, .55 - .03 * i, 6.36 + .10 * i), (-sd, 0, 0), .0055)
	def skin2 (s, g, rings, c, outward_down=False):
		"""an open skirt round c: faces turned away from it (or down)"""
		R = [np.array (r, float) for r in rings]; N = len (R[0]); m = {}
		for a, b in zip (R, R[1:]):
			for i in range (N):
				j = (i + 1) % N; q = [a[i], b[i], b[j], a[j]]; n = np.cross (q[1] - q[0], q[2] - q[0]) + np.cross (q[2] - q[0], q[3] - q[0]); to = (a[i] + b[j]) / 2 - np.array (c); to[1] = 0; to = unit (to) + (A3 (0, -1.5, 0) if outward_down else 0); emit (g, m, q if n @ to < 0 else q[::-1], 'plate')

	# ---------------------------------------------------------------- the seat
	def seat (s, at, pilot=True):
		AT[:] = at; FLOOR_ = FLOOR - at[1]; Pad.thin = 1.0 if pilot else .6; s.body, s.trim, s.cloth, s.dark, s.web, s.parts = s.own if pilot else s.pax
		C, Dk, T, B, P = s.cloth, s.dark, s.trim, s.body, s.parts; t1, t2 = math.radians (5), math.radians (12)
		pan = Fr ((0, .468, 5.415), (1, 0, 0), (0, math.sin (t1), math.cos (t1)), (0, math.cos (t1), -math.sin (t1))); bk = Fr ((0, .50, 5.165), (1, 0, 0), (0, math.cos (t2), -math.sin (t2)), (0, math.sin (t2), math.cos (t2)))
		# shells
		slab (B, pan, .53, .50, -.045, .004, 'plate', .05, .012, 4, 6, low=True, caps=(1, 1)); f = Fr (bk (0, .31, 0), bk.x, bk.y, -bk.z); slab (B, f, .53, .66, -.004, .050, 'plate', .07, .022, 4, 6, low=False, caps=(1, 1))
		slab (B, Fr (bk (0, .30, -.050), bk.x, bk.y, -bk.z), .34, .44, -.001, .012, 'plate', .04, .005)          # (a raised panel on its back)
		for x in (-.145, .145):
			for y in (-.19, .19): screw (P, f (x, y - .01, .062), -bk.z, .006)
		for sx in (-1, 1):          # hinge plates
			slab (T, Fr ((sx * .262, .500, 5.185), (0, 0, 1), (0, 1, 0), (sx, 0, 0)), .10, .15, 0, .010, 'plate', .035, .003); turned (P, Fr ((sx * .272, .490, 5.185), (0, 0, 1), (0, 1, 0), (sx, 0, 0)), [(.022, 0), (.021, .004), (.017, .006), (.010, .006), (.008, .003)], 'steel')
		# base: rails, slides, a pedestal
		for sx in (-1, 1):
			slab (P, Fr ((sx * .175, 0, 5.36), (1, 0, 0), (0, 0, 1), (0, 1, 0)), .046, .86, FLOOR_, FLOOR_ + .022, 'frame', .004, .004)
			slab (T, Fr ((sx * .175, 0, 5.40), (1, 0, 0), (0, 0, 1), (0, 1, 0)), .062, .40, FLOOR_ + .010, FLOOR_ + .048, 'plate', .01, .005)
			for z in (4.96, 5.10, 5.66, 5.77): screw (P, (sx * .175, FLOOR_ + .022, z), (0, 1, 0), .006)
		f = lambda w, l, y: [A3 (x, y, 5.40 + z) for x, z in loop (w, l, .03) (0)]; solid (B, [f (.42, .40, FLOOR_ + .045), f (.46, .44, .43)], 'plate', (0, 0))
		tube (P, smooth ([(-.12, .425, 5.66), (-.12, .415, 5.70), (-.10, .413, 5.713), (.10, .413, 5.713), (.12, .415, 5.70), (.12, .425, 5.66)], 4), .007, 'steel', 8)          # (the bar that frees the slides)
		# cushions
		s.pan = Pad (Fr (pan (0, .0, .002), pan.x, pan.y, pan.z), .385, .47, .060, (-.075, .035, .135), .010, .010); s.pan.make (C, P); s.bk = Pad (Fr (bk (0, .328, .002), bk.x, bk.y, bk.z), .385, .585, .056, (-.17, -.08, .01, .10, .19), .010, .010); s.bk.make (C, P, nv=27)
		for sx in (-1, 1):
			q = Pad (Fr (pan (sx * .228, 0, 0), pan.x, pan.y, pan.z), .088, .47, .098, (), m=4, e=2.1); q.make (Dk, P, 11, 17)
			if sx > 0: s.bol = q
			Pad (Fr (bk (sx * .226, .275, 0), unit (bk.x + bk.z * -.18 * sx), bk.y, unit (bk.z + bk.x * .18 * sx)), .092, .47, .112, (), m=4, e=2.1).make (Dk, P, 11, 17)
			Pad (Fr (bk (sx * .215, .568, 0), bk.x, bk.y, bk.z), .082, .108, .070, (), m=4, e=2.1).make (Dk, P, 11, 11)
		# headrest on its two posts
		h = Fr (bk (0, .755, -.012), bk.x, bk.y, bk.z); slab (B, Fr (h.o, h.x, h.y, -h.z), .27, .175, -.004, .036, 'plate', .05, .014, 4, 6); Pad (h, .205, .165, .080, (), hollow=.012, m=4).make (C, P, 15, 15)
		for sx in (-1, 1): Pad (Fr (h (sx * .121, 0, -.002), unit (h.x - h.z * .35 * sx), h.y, unit (h.z + h.x * .35 * -sx)), .062, .165, .088, (), m=4, e=2.1).make (Dk, P, 9, 13); tube (P, [bk (sx * .065, .55, -.026), bk (sx * .065, .70, -.026)], .0075, 'chrome', 12); turned (P, Fr (bk (sx * .065, .640, -.026), bk.x, bk.z, bk.y), [(.016, -.004), (.016, .006), (.013, .009), (.008, .009)], 'black', 16)
		s.harness (bk)
		for sx in (-1, 1): s.arm (sx, pilot)
		AT[:] = 0; Pad.thin = 1.0; s.body, s.trim, s.cloth, s.dark, s.web, s.parts = s.own
	def harness (s, bk):
		G, P, bk_, pan = s.web, s.parts, s.bk, s.pan; cen = pan.at (0, -.105, .006); up = pan.fr.z
		for sx in (-1, 1):
			q = [(sx * .070 - sx * .012 * t, .285 - .53 * t) for t in np.linspace (0, 1, 22)]; path = [bk (sx * .072, .56, -.0660), bk (sx * .072, .615, -.0640), bk (sx * .072, .640, -.0560), bk (sx * .072, .6480, -.040), bk (sx * .072, .6490, -.010), bk (sx * .071, .6450, .012)] + [bk_.at (x, y, .0022) for x, y in q]; nn = [-bk.z, -bk.z, bk.y - bk.z, bk.y, bk.y, bk.y + bk.z] + [bk.z] * len (q)
			e = [pan.at (sx * .050, -.190, .012), pan.at (sx * .040, -.165, .004), pan.at (sx * .027, -.135, .006)]; path += e; nn += [unit (bk.z + up), up, up]; belt (G, path, nn, .044)
			m = 17; d = unit (path[m + 1] - path[m - 1]); ad = Fr (path[m] + bk.z * .003, np.cross (d, bk.z), d, bk.z); s.ringbar (ad, .056, .036); belt (G, [path[m + 1] + bk.z * .004, path[m + 4] + bk.z * .006 + A3 (sx * .004, 0, 0), path[m + 6] + bk.z * .010 + A3 (sx * .012, 0, 0)], [bk.z] * 3, .040)          # (adjuster and the strap's loose end)
			B2 = s.bol; w = lambda x, y, u=.0025: B2.fr (x, y, B2.hgt (x, y) + u); L = [w (.050, -.10, -.020), w (.040, -.10), w (.022, -.10), w (0, -.10), w (-.022, -.102), w (-.036, -.104)] + [pan.at (x, y, .003) for x, y in ((.165, -.106), (.12, -.107), (.075, -.107), (.032, -.106))]; n2 = [pan.fr.x] + [unit (up + pan.fr.x * k) for k in (1, .5, 0, -.5, -.8)] + [up] * 4
			mir = A3 (sx, 1, 1); L = [p * mir for p in L]; belt (G, L, [n * mir for n in n2], .046); ad = Fr (L[7] + up * .003, (0, 0, 1), (1, 0, 0), up); s.ringbar (ad, .058, .036)
		L = [pan.at (0, y, .003) for y in (-.09, -.05, -.01, .03, .07, .095)]; belt (G, L + [pan.at (0, .108, -.012)], [up] * 7, .040); slab (P, Fr (pan.at (0, .106, -.006), pan.fr.x, pan.fr.y, up), .060, .020, 0, .009, 'black', .006, .002)
		F = Fr (cen, pan.fr.x, pan.fr.y, up); turned (P, F, [(.034, 0), (.0345, .010), (.033, .0125), (.030, .0135), (.0285, .0135), (.027, .0125)], 'steel', 32, (0, 0)); turned (P, F, [(.0272, .0120), (.0268, .0175), (.0245, .0190), (.010, .0195)], 'guard', 32); slab (P, Fr (F (0, 0, .019), F.x, F.y, F.z), .046, .010, 0, .006, 'guard', .003, .002)
	def ringbar (s, f, w, l):
		"""a strap's adjuster: a steel ring with a bar"""
		q = lambda o, z: [f (x, y, z) for x, y in loop (w + 2 * o, l + 2 * o, .006 + max (0, o), 3) (0)]; s.skin (s.parts, [q (*v) for v in ((-.0075, .0005), (-.0075, .0040), (-.006, .0052), (-.0015, .0052), (0, .0040), (0, .0005))], f.o); n0 = len (s.parts.f)
		for i in range (len (s.parts.f)):          # (its class: steel)
			if s.parts.f[i][1] == CLS['plate']: c = s.parts.f[i]; s.parts.f[i] = (c[0], CLS['steel'], 1, 0)
		tube (s.parts, [f (-w / 2 + .004, 0, .005), f (w / 2 - .004, 0, .005)], .0032, 'steel', 8)
	def arm (s, sx, pilot=True):
		T, B, P = s.trim, s.body, s.parts; x = sx * .348; U = lambda o, *a: Fr (o, (1, 0, 0), (0, 0, 1), (0, 1, 0))
		solid (B, [[A3 (x + d, y, z) for z, y in q] for d, q in ((sx * -.074, ((5.19, .43), (5.31, .43), (5.31, .47), (5.19, .47))), (sx * -.020, ((5.17, .46), (5.29, .46), (5.29, .53), (5.17, .53))), (sx * .006, ((5.15, .52), (5.27, .52), (5.27, .60), (5.15, .60))))], 'plate')          # (its arm, from the pan)
		slab (B, U ((x, 0, 5.235)), .066, .37, .588, .622, 'plate', .018, .006, low=True, caps=(1, 1)); Pad (Fr ((x, .6215, 5.225), (1, 0, 0), (0, 0, 1), (0, 1, 0)), .072, .335, .030, m=5, e=2.4).make (s.dark, P, 11, 17)
		if not pilot: return
		z = 5.475; slab (T, U ((x, 0, z)), .094, .140, .560, .634, 'plate', .022, .008, 4, 5, low=True, caps=(1, 1))
		for a in (-.034, .034):
			for b in (-.056, .056): screw (P, (x + a, .634, z + b), (0, 1, 0), .0034)
		if sx > 0:          # the side stick
			f = Fr ((x, .633, z), (1, 0, 0), (0, 0, 1), (0, 1, 0)); turned (P, f, [(.034, 0), (.034, .003), (.032, .005), (.030, .005)], 'black', 28, (0, 0)); turned (P, f, [(.030, .004), (.027, .008), (.0285, .011), (.023, .014), (.0245, .017), (.019, .020), (.0205, .023), (.0155, .026), (.0165, .029), (.012, .032)], 'rubber', 24)
			up = unit (A3 (-.10, 1, .10)); rt = unit (A3 (1, .10, 0)); fw = unit (np.cross (rt, up)); fw = fw if fw[2] > 0 else -fw; g = Fr (f.o + A3 (0, .026, 0), rt, fw, up); sec = [(0, .0105, .0105, 0), (.010, .0110, .0115, 0), (.013, .020, .026, -.002), (.017, .0215, .028, -.002), (.022, .0185, .023, -.001), (.034, .0165, .0205, 0), (.048, .0175, .0225, -.001), (.062, .0165, .0205, .001), (.076, .0160, .0205, .003), (.088, .0180, .0245, .003), (.099, .0195, .0275, .002), (.108, .0190, .0265, .000), (.113, .0160, .0225, -.001), (.1155, .0100, .0150, -.002)]
			solid (P, [[g (a * math.copysign (abs (math.cos (t)) ** .85, math.cos (t)), c + b * math.copysign (abs (math.sin (t)) ** .9, math.sin (t)), h) for t in np.arange (24) * math.pi / 12] for h, a, b, c in sec], 'grip', (0, 1), edge=(3, 10, 11))
			hd = Fr (g (-.004, -.0245, .099), rt, up, -fw); turned (P, hd, [(.0085, -.004), (.0085, .0015), (.0075, .003), (.004, .003)], 'black', 18); turned (P, hd, [(.0030, .002), (.0030, .006), (.0060, .0068), (.0060, .0085), (.0045, .0092)], 'knob', 14)          # (the hat)
			bt = Fr (g (.0065, -.004, .1145), rt, fw, up); turned (P, bt, [(.0062, -.003), (.0062, .0015), (.0052, .0022)], 'steel', 16); turned (P, bt, [(.0045, 0), (.0043, .0040), (.0030, .0048)], 'guard', 14)
			solid (P, [[g (d, *q) for q in ((.020, .074), (.028, .070), (.0315, .060), (.0290, .050), (.0255, .046), (.0245, .058), (.019, .068))] for d in (-.0050, .0050)], 'black')          # (the trigger)
		else:          # the throttle: a grip across a lever in its slot
			f = Fr ((x, .634, z), (1, 0, 0), (0, 0, 1), (0, 1, 0)); slab (P, f, .030, .108, -.001, .0022, 'steel', .008, .0008); slab (P, f, .014, .092, 0, .0026, 'black', .005, .0002, 1); a = unit (A3 (0, 1, .16)); b = unit (np.cross ((1, 0, 0), a)); L = Fr ((x, .630, z - .004), (1, 0, 0), b, a); slab (P, L, .0075, .018, 0, .078, 'steel', .003, .002)
			top = L (0, 0, .088); q = [(-.044, .0100), (-.0425, .0140), (-.039, .0162), (-.030, .0170), (-.012, .0160), (.010, .0163), (.028, .0170), (.038, .0162), (.0425, .0135), (.044, .0100)]
			solid (P, [[top + A3 (u, 0, 0) + b * r * 1.25 * math.cos (t) + a * r * (1 + (.12 if math.sin (t) > 0 else 0)) * math.sin (t) for t in np.arange (22) * math.pi / 11] for u, r in q], 'grip', edge=(1, 7))
			bt = Fr (top + A3 (.020, 0, 0) - b * .0185 * math.copysign (1, b[2]), (1, 0, 0), a, -b * math.copysign (1, b[2])); turned (P, bt, [(.0065, -.002), (.0065, .0025), (.0050, .0035)], 'knob', 16)
			slab (P, Fr (top + a * .0180 + A3 (-.012, 0, 0), (1, 0, 0), b, a), .012, .016, -.002, .0022, 'black', .003, .001)

	# ---------------------------------------------------------------- behind, below, above
	def door (s):
		T, B, P = s.trim, s.body, s.parts; f = Fr ((0, .640, BACK), (1, 0, 0), (0, 1, 0), (0, 0, 1)); w, h = .66, 1.12
		ring = lambda o, z: [f (x, y, z) for x, y in loop (w + 2 * o, h + 2 * o, .11 + o, 8) (0)]; s.skin (T, [ring (*q) for q in ((-.004, -.002), (-.004, .020), (.001, .026), (.040, .026), (.046, .021), (.050, .012), (.050, -.002))], f.o)
		m = np.array (ring (.022, .026)); N = len (m); ln = np.cumsum ([0] + [np.linalg.norm (m[(i + 1) % N] - m[i]) for i in range (N)])
		for t in np.arange (.04, ln[-1], .12): i = int (np.searchsorted (ln, t, 'right')) - 1; k = (t - ln[i]) / (ln[i + 1] - ln[i]); screw (P, m[i] * (1 - k) + m[(i + 1) % N] * k, f.z, .0055)
		tube (P, ring (-.0075, .008), .0055, 'rubber', 8, closed=True); slab (B, f, w - .030, h - .030, -.002, .014, 'plate', .095, .005, 3, 8)          # (its seal, its leaf)
		for y, hh in ((-.285, .44), (.330, .30)): slab (B, Fr (f (0, y, .013), f.x, f.y, f.z), w - .16, hh, 0, .0065, 'plate', .035, .004, 3, 6)
		# the window in its upper part: dark
		v = Fr (f (0, .330, .019), f.x, f.y, f.z); turned (P, v, [(.105, 0), (.105, .008), (.101, .012), (.088, .012), (.082, .009), (.080, .002)], 'frame', 48, (0, 0)); turned (P, v, [(.0805, .0025), (.02, .0030)], 'lens', 48)
		for i in range (12): a = math.pi / 6 * (i + .5); screw (P, v (.0945 * math.cos (a), .0945 * math.sin (a), .012), f.z, .0042)
		# handle, on the side it opens; hinges on the other
		q = Fr (f (.225, .030, .014), f.x, f.y, f.z); slab (P, q, .062, .150, 0, .007, 'frame', .014, .003); turned (P, Fr (q (0, .030, .007), f.x, f.y, f.z), [(.019, 0), (.0185, .012), (.013, .014), (.013, .034), (.010, .036)], 'steel', 24)
		tube (P, smooth ([q (0, .030, .033), q (-.020, .030, .037), q (-.060, .029, .038), q (-.120, .026, .038), q (-.142, .025, .036)], 5), [.0105] * 6 + [.0098] * 14 + [.0085], 'steel', 14); turned (P, Fr (q (0, -.040, .007), f.x, f.y, f.z), [(.010, 0), (.0095, .003), (.004, .003)], 'steel', 18)
		for x, y in ((-.021, -.063), (.021, -.063), (-.021, .063), (.021, .063)): screw (P, q (x, y, .007), f.z, .0035)
		for y in (-.36, 0, .36):
			e = f (-w / 2 + .006, y, .030); tube (P, [e + A3 (0, -.045, 0), e + A3 (0, .045, 0)], .0095, 'steel', 14)
			for dx, ww in ((.036, .05), (-.026, .034)): slab (P, Fr (e + A3 (dx, 0, -.013), f.x, f.y, f.z), ww, .075, 0 if dx < 0 else -.004, .010 if dx < 0 else .006, 'frame', .006, .002)
		# the bulkhead's own panels beside it
		for sx in (-1, 1):
			for x0, x1, y0, y1 in ((.43, 1.10, .10, .70), (.43, 1.10, .725, 1.02), (.43, 1.02, 1.045, 1.36)):
				r = Fr ((sx * (x0 + x1) / 2, (y0 + y1) / 2, BACK), f.x, f.y, f.z); slab (B, r, x1 - x0, y1 - y0, -.001, .007, 'plate', .018, .003, 3, 5)
				for a in (-1, 1):
					for b in (-1, 1): screw (P, r (a * ((x1 - x0) / 2 - .020), b * ((y1 - y0) / 2 - .020), .007), f.z, .0048)
			r = Fr ((sx * .765, .40, BACK + .007), f.x, f.y, f.z)
			for i in range (7): slab (T, Fr (r (0, -.075 + i * .024, 0), f.x, f.y, f.z), .34, .011, -.001, .002, 'plate', .005, .0012, 1, 3)          # (an air grille)
	def floor (s):
		for x0, x1 in ((-.335, .335), (.341, 1.36), (-1.36, -.341)):
			for z0, z1 in ((3.93, 4.62), (4.626, 5.30), (5.306, 6.00), (6.006, 6.68)):
				if abs (x0 + x1) > .1 and z0 > 5.3: x0, x1 = (.341, 1.12 if z0 < 6 else .86) if x0 > 0 else (-1.12 if z0 < 6 else -.86, -.341)
				r = Fr (((x0 + x1) / 2, FLOOR, (z0 + z1) / 2), (1, 0, 0), (0, 0, 1), (0, 1, 0)); slab (s.trim, r, x1 - x0, z1 - z0, -.002, .005, 'plate', .012, .002)
				for a in (-1, 1):
					for b in (-1, 1): screw (s.parts, r (a * ((x1 - x0) / 2 - .022), b * ((z1 - z0) / 2 - .022), .005), (0, 1, 0), .0055)
		for i in range (11): slab (s.parts, Fr ((-.25 + i * .05, FLOOR + .005, 4.45), (1, 0, 0), (0, 0, 1), (0, 1, 0)), .024, .78, -.001, .0022, 'rubber', .004, .0012, 1, 2)          # (treads before the door)
	def rails (s):
		for sx in (-1, 1):
			zs = np.linspace (4.12, 5.22, 12); y = 1.385; W = [s.ray ((sx * .3, y, z), (sx, 0, 0)) for z in zs]; n = [unit (q[1] if q[1] @ A3 (-sx, 0, 0) > 0 else -q[1]) for q in W]; P = np.array ([W[i][0] + n[i] * .042 for i in range (12)])
			for k in (0, 1): c = np.polyfit (zs, P[:, k], 2); P[:, k] = np.polyval (c, zs)          # (a fair curve, whatever the cloth does)
			P[:, 2] = zs; P = list (P); n = [unit (sum (n))] * 12
			ends = lambda i, d: [W[i][0] + n[i] * .004 + A3 (0, 0, d * .024), P[i] - n[i] * .018 + A3 (0, 0, d * .021), P[i] - n[i] * .004 + A3 (0, 0, d * .010)]
			tube (s.parts, smooth (ends (0, -1) + P[1:-1] + ends (11, 1)[::-1], 4), .0105, 'steel', 12)
			for i, d in ((0, -.024), (4, 0), (7, 0), (11, .024)):
				w = W[i][0] + A3 (0, 0, d); u = unit (np.cross (n[i], (0, 1, 0))); f = Fr (w, u, np.cross (n[i], u), n[i]); turned (s.parts, f, [(.026, -.002), (.026, .003), (.023, .006), (.012, .006)] + ([(.0085, .008), (.0085, float ((P[i] - w) @ n[i]))] if d == 0 else []), 'frame', 20)
				for a in (.6, .6 + 2 * math.pi / 3, .6 + 4 * math.pi / 3): screw (s.parts, f (.0185 * math.cos (a), .0185 * math.sin (a), .006), n[i], .0032)
	def ribs (s):
		"""the windscreen's posts carried on along the ceiling, to the bulkhead"""
		for sx in (-1, 1):
			zs = np.linspace (6.22, BACK + .004, 30); xs = np.interp (-zs, (-6.22, -5.3, -4.6, -BACK), (.447, .50, .545, .55)); H = [s.ray ((sx * x, 1.0, z), (0, 1, 0)) for x, z in zip (xs, zs)]; P = np.array ([h[0] for h in H]); N = np.array ([h[1] if h[1][1] < 0 else -h[1] for h in H])
			for _ in range (2): P[1:-1, 1] = np.minimum (P[1:-1, 1], (P[:-2, 1] + 2 * P[1:-1, 1] + P[2:, 1]) / 4)
			N = np.array ([unit (N[max (0, i - 2):i + 3].sum (0)) for i in range (30)]); R = []
			for i in range (30):
				d = unit (P[min (29, i + 1)] - P[max (0, i - 1)]); u = unit (np.cross (d, N[i])); h = .030; R.append ([P[i] + u * x + N[i] * y for x, y in ((-.036, -.02), (-.034, h * .72), (-.027, h), (.027, h), (.034, h * .72), (.036, -.02))])
			solid (s.trim, R, 'plate')
			for i in range (2, 29, 2):
				for q in (-.016, .016): d = unit (P[i + 1] - P[i - 1]); screw (s.parts, P[i] + unit (np.cross (d, N[i])) * q + N[i] * .030, N[i], .0045)
	def lamps (s):
		g = Grp ('LampCabin', 'cabinlamp'); g.uvq = {}
		for sx in (-1, 1):
			p, n = s.ray ((sx * .34, 1.3, 4.86), (0, 1, 0)); n = n if n[1] < 0 else -n; z = unit (A3 (0, 0, 1) - n * n[2]); f = Fr (p, np.cross (n, z), z, n); q = lambda o, h: [f (x, y, h) for x, y in loop (.10 + 2 * o, .26 + 2 * o, .022 + o, 6) (0)]
			s.skin (s.trim, [q (*v) for v in ((-.001, .001), (-.001, .0045), (.002, .0075), (.015, .0075), (.020, .004), (.021, -.006))], f.o); slab (s.parts, f, .100, .260, -.004, .0030, 'white', .021, .001, 2, 6)
			for a, b in ((-.048, -.138), (.048, -.138), (-.048, .138), (.048, .138)): screw (s.parts, f (a * 1.13, b * .87, .0075), n, .0036)
			i = len (g.v); g.v += [unplace (f (a, b, .0036)) for a, b in ((-.047, -.127), (.047, -.127), (.047, .127), (-.047, .127))]; c = [np.array (v) for v in (f (-.047, -.127), f (.047, -.127), f (.047, .127))]; k = [i, i + 1, i + 2, i + 3]; g.f.append ((k if np.cross (c[1] - c[0], c[2] - c[0]) @ n < 0 else k[::-1], CLS['lens'], 0, 0))
			for j, t in zip (range (4), ((0, 0), (1, 0), (1, 1), (0, 1))): g.uvq[i + j] = t

def seat_page (bvh):
	p = Page ('seat'); s = Shell (bvh); p.places, p.dyn, p.inkn, p.cells = [], None, None, []
	s.wing ('rx'); s.wing ('dock'); s.under (); s.seat (PILOT)
	for q in PASSENGERS: s.seat (q, False)
	s.door (); s.floor (); s.rails (); s.ribs (); s.lamps (); return p
