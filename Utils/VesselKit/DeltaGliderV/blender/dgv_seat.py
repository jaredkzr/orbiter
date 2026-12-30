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

HERO = None          # dgv_cabin: draws cushions, straps, screws and plates of the pages seat, lock and nose its own way
# ---------------------------------------------------------------- solids

AT = np.zeros (3)          # what is drawn next stands this much further on
def emit (g, m, ps, cls, edge=0):
	q = []
	for p in ps:
		i = g._i (m, unplace (p + AT))
		if i not in q: q.append (i)
	if len (q) > 2: g.f.append ((q, CLS[cls], edge, 0))
def solid (g, rings, cls, caps=(1, 1), closed=False, edge=(), inside=False):
	"""rings of points, skinned, its faces turned outwards by the volume; caps: which ends are shut (fans: convex ends); closed: the last ring joins the first;
	inside: an open skin seen from within (a bore, a mouth), which its volume alone would turn outwards"""
	R = [np.asarray (r, float) for r in rings]; N = len (R[0]); c0 = np.mean ([r.mean (0) for r in R], 0); F = []; K = len (R)
	cl = cls if isinstance (cls, (list, tuple)) else [cls] * K
	for k in range (K if closed else K - 1):
		a, b = R[k], R[(k + 1) % K]; F += [((a[i], b[i], b[(i + 1) % N], a[(i + 1) % N]), cl[k], int (k in edge), 1) for i in range (N)]
	if not closed:
		for r, s, on, c in ((R[0], 1, caps[0], cl[0]), (R[-1], -1, caps[1], cl[-1])): m = r.mean (0); F += [((m, r[i], r[(i + 1) % N])[::s], c, 0, on) for i in range (N)]
	vol = sum (np.dot (p[0] - c0, np.cross (p[k] - c0, p[k + 1] - c0)) for p, *_ in F for k in range (1, len (p) - 1)); m = {}
	for p, c, e, on in F:
		if on: emit (g, m, p if (vol < 0) != inside else p[::-1], c, e)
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
def turned (g, fr, pr, cls, n=24, caps=(0, 1), inside=False): solid (g, [[fr (r * math.cos (a), r * math.sin (a), z) for a in np.arange (n) * 2 * math.pi / n] for r, z in pr], cls, caps, inside=inside)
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
	def __init__ (s, fr, w, l, h, sew=(), depth=.012, hollow=0.0, m=5.0, e=2.6, round=.16): s.round = round; s.fr, s.w, s.l, s.h, s.sew, s.depth, s.hollow, s.m, s.e = fr, w, l, h, sew, depth, hollow, m, e
	on = None
	def hgt (s, x, y):
		if s.on: return float ((s.on (x, y)[0] - s.fr.o) @ s.fr.z) + s.sunk (x, y)
		u, v = min (1, abs (2 * x / s.w)), min (1, abs (2 * y / s.l)); k = ((1 - u ** s.m) * (1 - v ** s.m)) ** (1 / s.e); return k * (s.h - s.hollow * (1 - u * u) - s.depth * sum (math.exp (-abs ((y - q) / .0075) ** 1.3) for q in s.sew))
	def at (s, x, y, up=0.0): return s.fr (x, y, s.hgt (x, y) + up)
	thin = 1.0          # (fewer rows on seats seen from further off)
	def out (s, x, y):
		"""the place on the cushion for (x, y) of its rectangle: the corners drawn in to the round ones of its piping"""
		r = min (s.w, s.l) * s.round; a, b = (abs (x) - s.w / 2 + r) / r, (abs (y) - s.l / 2 + r) / r
		if a <= 0 or b <= 0: return x, y
		return math.copysign (s.w / 2 - r + r * a * math.sqrt (1 - b * b / 2), x), math.copysign (s.l / 2 - r + r * b * math.sqrt (1 - a * a / 2), y)
	def make (s, g, piping=None, nu=17, nv=23):
		if HERO: return HERO.pad (s, g, piping)
		nu, nv = (int (n * Pad.thin) // 2 * 2 + 1 for n in (nu, nv))
		ys = sorted ({round (q * s.l / 2, 5) for q in ease (nv)} | {round (q + d, 5) for q in s.sew for d in (-.022, -.013, -.007, -.003, 0, .003, .007, .013, .022) if abs (q + d) < s.l / 2}); xs = [q * s.w / 2 for q in ease (nu)]
		grid (g, [[s.fr (*s.out (x, y), s.hgt (x, y)) for x in xs] for y in ys], 'lip', s.fr.z)
		if piping: f = loop (s.w, s.l, min (s.w, s.l) * s.round, 6); tube (piping, [s.fr (x, y, .003) for x, y in f (0)], .0042, 'rubber', 7, closed=True)
def screw (g, p, n, r=.0045, cls='stud'):
	if HERO: return HERO.screw (g, p, n, r)
	n = unit (np.array (n, float)); u = unit (np.cross (n, (.3, .5, .8))); turned (g, Fr (p, u, np.cross (n, u), n), [(r, 0), (r * .88, r * .35), (r * .5, r * .55)], cls, 10)
def belt (g, P, N, w, t=.0024):
	"""webbing along the points P, lying with its back to -N"""
	if HERO: return HERO.belt (g, P, N, w)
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
		s.pilot = {k: [g ('Pilot' + k + n, *q) for n, *q in KINDS] for k in ('Slide', 'Pan', 'Back')}          # (the pilot's: what slides on its rails, what rises on that, what leans back on that)
	def use (s, k=None):
		"""what is drawn next goes with this part: of the pilot's seat, or 'Pax'; None: the shell"""
		s.body, s.trim, s.cloth, s.dark, s.web, s.parts = q = s.own if k is None else s.pax if k == 'Pax' else s.pilot[k]; return q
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
		for t in np.linspace (0, 1, 9): p = main (800 + 284 * t, 1.0); q = fr (-sd * (a + .0125), b + .006 - (2 * b + .012) * t, -.016); c = (p + q) / 2; rows.append ([p, (p + c) / 2 + (c - (p + q) / 2) * .25, c, (q + c) / 2 + (c - (p + q) / 2) * .25, q])
		grid (s.body, rows, 'plate', EYE - rows[4][2]); G2 = np.array (rows); n = np.cross (np.gradient (G2, axis=0), np.gradient (G2, axis=1)); n /= np.linalg.norm (n, axis=2)[..., None]; n = n if (n * (EYE - G2)).sum () > 0 else -n; at = s.sheet (G2, n)
		wd = lambda a, b, y: float (np.linalg.norm (at (a, y)[0] - at (b, y)[0])); ln = lambda x: float (np.linalg.norm (at (x, -.5)[0] - at (x, .5)[0]))
		for u0, u1 in () if HERO else ((-.47, -.02), (.02, .44)):          # (two plates on it, screwed down)
			s.plate_on (s.body, lambda x, y: at (u0 + (u1 - u0) * (x + .5), y * .86), max (.05, wd (u0, u1, 0)), max (.05, ln ((u0 + u1) / 2) * .86), .005, r=.014)
		D = unit (A3 (-fr.z[0], 0, -fr.z[2])); q = rows[0][-1]; top = rows[0] + [q + D * d for d in (.08, .18, .32)]; back = [A3 (p[0], p[1] - .004, O_[2] + (p[1] - O_[1]) * V[2] / V[1] + .012) for p in top]; grid (s.body, [top, back], 'plate', (0, 1, 0))          # (its cover, forward to the slope and out to the wall)
		lo = rows[-1]; grid (s.body, [lo, [A3 (p[0], FLOOR, p[2] + .01) for p in lo]], 'plate', A3 (-sd * .5, 0, -1))          # (and down to the floor)
		sy, a2, b2 = s.page ('sys'); F = sy (sd * (a2 + .0085), b2 + .0085, -.016); M = A3 (*ORIGIN) + A3 (sd * 966 * k, 0, 0) - V * 543 * k - W * .009; G = rows[-1][-1]
		grid (s.body, [[M + (F - M) * t, M + (G - M) * t] for t in np.linspace (.001, 1, 5)], 'plate', EYE - F)          # (the corner left beside the Systems page)
		if HERO: HERO.fairing (s, at, wd (-.5, .5, 0), ln (0), sd, top, M, F, G)
		A, B = sy (sd * (a2 + .0085), b2 * -.1, -.016), G - A3 (0, .10, 0); n = unit (np.cross (A - F, G - F)); D = B - n * ((B - F) @ n); D = D if np.linalg.norm (D - G) < .2 else B
		for q in ((F, A, G), (A, D, G)): emit (s.body, {}, q if np.cross (q[1] - q[0], q[2] - q[0]) @ (EYE - F) < 0 else q[::-1], 'plate')          # (and what one would see the footwell through: one flat piece)

	def under (s):
		"""the Systems page over the pilot's knees: its bezel, a flat box behind it, closed up to Main, and the two arms that carry it"""
		fr, a, b = s.page ('sys'); R = s.bezel (fr, a, b, .045); solid (s.body, R, 'plate', (0, 1)); k = S * 1e-3 * PS; V, W = A3 (*V_AXIS), A3 (*W_AXIS)
		lo = lambda x, h: A3 (*ORIGIN) + A3 (x, 0, 0) - V * 543 * k + W * h * 1e-3; e = a + .0085; m = 966 * k
		grid (s.body, [[fr (x * e, b + .0085, -.016) for x in np.linspace (-1, 1, 9)], [lo (x * m, -9) for x in np.linspace (-1, 1, 9)]], 'plate', EYE - fr.o)          # (from its far edge up to Main's lower one)
		for sd in (-1, 1):
			q = [fr (sd * e, b + .0085, -.016), lo (sd * m, -9), lo (sd * m, -40), fr (sd * e, b + .0085, -.055)]; solid (s.body, [q, [p + A3 (-sd * .004, -.002, .002) for p in q]], 'plate')
			P = [fr (sd * (a - .05), v, -.050) for v in (-.10, .10)]          # an arm forward and down to the footwell's wall
			solid (s.trim, [[p + A3 (d, 0, 0) for p in (P[0], P[1], A3 (P[1][0], .60, 6.70), A3 (P[1][0], .485, 6.70))] for d in (-.011, .011)], 'plate')
			for i in range (3): screw (s.parts, (P[1][0] - sd * .011, .55 - .03 * i, 6.36 + .10 * i), (-sd, 0, 0), .0055)
	def skin2 (s, g, rings, c, outward_down=False):
		"""an open skirt round c: faces turned away from it (or down)"""
		R = [np.array (r, float) for r in rings]; N = len (R[0]); m = {}
		for a, b in zip (R, R[1:]):
			for i in range (N):
				j = (i + 1) % N; q = [a[i], b[i], b[j], a[j]]; n = np.cross (q[1] - q[0], q[2] - q[0]) + np.cross (q[2] - q[0], q[3] - q[0]); to = (a[i] + b[j]) / 2 - np.array (c); to[1] = 0; to = unit (to) + (A3 (0, -1.5, 0) if outward_down else 0); emit (g, m, q if n @ to < 0 else q[::-1], 'plate')

	# ---------------------------------------------------------------- the seat
	def seat (s, at, pilot=True, lean=12, head=True):
		AT[:] = at; FLOOR_ = FLOOR - at[1]; Pad.thin = 1.0 if pilot else .6
		def part (k): nonlocal C, Dk, T, B, P; B, T, C, Dk, _, P = s.use (k if pilot else 'Pax')
		C = Dk = T = B = P = None; part ('Pan'); t1, t2 = math.radians (5), math.radians (lean)
		pan = Fr ((0, .468, 5.415), (1, 0, 0), (0, math.sin (t1), math.cos (t1)), (0, math.cos (t1), -math.sin (t1))); bk = Fr ((0, .50, 5.165), (1, 0, 0), (0, math.cos (t2), -math.sin (t2)), (0, math.sin (t2), math.cos (t2)))
		if HERO: HERO.shells (s, pan, bk, part, lambda: (B, T, P, C, Dk), pilot); part ('Pan')
		# shells
		slab (B, pan, .53, .50, -.045, .004, 'plate', .05, .012, 4, 6, low=True, caps=(1, 1)); part ('Back'); f = Fr (bk (0, .31, 0), bk.x, bk.y, -bk.z); HERO or slab (B, f, .53, .66, -.004, .050, 'plate', .07, .022, 4, 6, low=False, caps=(1, 1))
		HERO or slab (B, Fr (bk (0, .30, -.050), bk.x, bk.y, -bk.z), .34, .44, -.001, .012, 'plate', .04, .005)          # (a raised panel on its back)
		for x in (-.145, .145):
			for y in (-.19, .19): HERO or screw (P, f (x, y - .01, .062), -bk.z, .006)
		part ('Pan')
		for sx in (-1, 1):          # hinge plates
			slab (T, Fr ((sx * .262, .500, 5.185), (0, 0, 1), (0, 1, 0), (sx, 0, 0)), .10, .15, 0, .010, 'plate', .035, .003); turned (P, Fr ((sx * .272, .490, 5.185), (0, 0, 1), (0, 1, 0), (sx, 0, 0)), [(.022, 0), (.021, .004), (.017, .006), (.010, .006), (.008, .003)], 'steel')
		# base: rails, slides, a pedestal
		for sx in (-1, 1):
			part (None); slab (P, Fr ((sx * .175, 0, 5.36), (1, 0, 0), (0, 0, 1), (0, 1, 0)), .046, .86, FLOOR_, FLOOR_ + .022, 'frame', .004, .004); part ('Slide')
			slab (T, Fr ((sx * .175, 0, 5.40), (1, 0, 0), (0, 0, 1), (0, 1, 0)), .062, .40, FLOOR_ + .010, FLOOR_ + .048, 'plate', .01, .005); part (None)
			for z in (4.96, 5.10, 5.66, 5.77): screw (P, (sx * .175, FLOOR_ + .022, z), (0, 1, 0), .006)
		part ('Slide'); f = lambda w, l, y: [A3 (x, y, 5.40 + z) for x, z in loop (w, l, .03) (0)]; solid (B, [f (.42, .40, FLOOR_ + .045), f (.46, .44, .43)] if not pilot else [f (.42, .40, FLOOR_ + .045), f (.452, .432, .365), f (.440, .420, .365), f (.43, .41, FLOOR_ + .06)], 'plate', (0, 0)); part ('Pan')
		if pilot: solid (B, [f (.41, .39, FLOOR_ + .10), f (.425, .405, .43)], 'plate', (0, 0))          # (the column that rises out of it)
		tube (P, smooth ([(-.12, .425, 5.66), (-.12, .415, 5.70), (-.10, .413, 5.713), (.10, .413, 5.713), (.12, .415, 5.70), (.12, .425, 5.66)], 4), .007, 'steel', 8)          # (the bar that frees the slides)
		# cushions
		part ('Pan'); s.pan = Pad (Fr (pan (0, .0, .002), pan.x, pan.y, pan.z), .385, .47, .060, (-.075, .035, .135), .010, .010); s.pan.make (C, P); part ('Back'); s.bk = Pad (Fr (bk (0, .328, .002), bk.x, bk.y, bk.z), .385, .585, .056, (-.17, -.08, .01, .10, .19), .010, .010); s.bk.back = True; s.bk.make (C, P, nv=27)
		for sx in (-1, 1):
			part ('Pan'); q = Pad (Fr (pan (sx * .228, 0, 0), pan.x, pan.y, pan.z), .088, .47, .098, (), m=3.6, e=2.1, round=.30); q.make (Dk, P, 11, 17)
			if sx > 0: s.bol = q
			part ('Back')
			Pad (Fr (bk (sx * .226, .275, 0), unit (bk.x + bk.z * -.18 * sx), bk.y, unit (bk.z + bk.x * .18 * sx)), .092, .47, .112, (), m=3.6, e=2.1, round=.30).make (Dk, P, 11, 17)
			Pad (Fr (bk (sx * .215, .568, 0), bk.x, bk.y, bk.z), .082, .108, .070, (), m=3.6, e=2.1, round=.30).make (Dk, P, 11, 11)
		# headrest on its two posts
		h = Fr (bk (0, .755, -.012), bk.x, bk.y, bk.z); HERO and head and HERO.headrest (s, h, C, Dk, B, P); HERO or slab (B, Fr (h.o, h.x, h.y, -h.z), .27, .175, -.004, .036, 'plate', .06, .018, 6, 10); HERO or Pad (h, .205, .165, .080, (), hollow=.012, m=3.4, round=.26).make (C, P, 23, 21)
		for sx in (-1, 1): HERO or Pad (Fr (h (sx * .121, 0, -.002), unit (h.x - h.z * .35 * sx), h.y, unit (h.z + h.x * .35 * -sx)), .062, .165, .088, (), m=3.2, e=2.1, round=.40).make (Dk, P, 15, 21); head and tube (P, [bk (sx * .065, .55, -.026), bk (sx * .065, .70, -.026)], .0075, 'chrome', 12); turned (P, Fr (bk (sx * .065, .640, -.026), bk.x, bk.z, bk.y), [(.016, -.004), (.016, .006), (.013, .009), (.008, .009)], 'black', 16)
		s.harness (bk, part); part ('Pan')
		for sx in (-1, 1): s.arm (sx, pilot)
		AT[:] = 0; Pad.thin = 1.0; s.use ()
	def harness (s, bk, part):
		bk_, pan = s.bk, s.pan; cen = pan.at (0, -.105, .006); up = pan.fr.z
		for sx in (-1, 1):
			part ('Back'); G, P = s.web, s.parts
			q = [(sx * .070 - sx * .012 * t, .285 - .53 * t) for t in np.linspace (0, 1, 22)]; path = [bk (sx * .072, .56, -.0660), bk (sx * .072, .615, -.0640), bk (sx * .072, .640, -.0560), bk (sx * .072, .6480, -.040), bk (sx * .072, .6490, -.010), bk (sx * .071, .6450, .012)] + [bk_.at (x, y, .0022) for x, y in q]; nn = [-bk.z, -bk.z, bk.y - bk.z, bk.y, bk.y, bk.y + bk.z] + [bk.z] * len (q)
			e = [pan.at (sx * .050, -.190, .012), pan.at (sx * .040, -.165, .004), pan.at (sx * .027, -.135, .006)]; ne = [unit (bk.z + up), up, up]; belt (G, path + e[:1], nn + ne[:1], .044); part ('Pan'); belt (s.web, path[-1:] + e, nn[-1:] + ne, .044); part ('Back')          # (one strap; it folds where the back leans away)
			m = 17; d = unit (path[m + 1] - path[m - 1]); ad = Fr (path[m] + bk.z * .003, np.cross (d, bk.z), d, bk.z); s.ringbar (ad, .056, .036); belt (G, [path[m + 1] + bk.z * .004, path[m + 4] + bk.z * .006 + A3 (sx * .004, 0, 0), path[m + 6] + bk.z * .010 + A3 (sx * .012, 0, 0)], [bk.z] * 3, .040)          # (adjuster and the strap's loose end)
			part ('Pan'); G, P = s.web, s.parts; B2 = s.bol; w = lambda x, y, u=.0025: B2.fr (x, y, B2.hgt (x, y) + u); L = [w (.050, -.10, -.020), w (.040, -.10), w (.022, -.10), w (0, -.10), w (-.022, -.102), w (-.036, -.104)] + [pan.at (x, y, .003) for x, y in ((.165, -.106), (.12, -.107), (.075, -.107), (.032, -.106))]; n2 = [pan.fr.x] + [unit (up + pan.fr.x * k) for k in (1, .5, 0, -.5, -.8)] + [up] * 4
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

		# the bulkhead's own panels beside it
		for sx in (-1, 1):
			for x0, x1, y0, y1 in ((.43, 1.10, .10, .70), (.43, 1.10, .725, 1.02), (.43, 1.02, 1.045, 1.36)):
				r = Fr ((sx * (x0 + x1) / 2, (y0 + y1) / 2, BACK), f.x, f.y, f.z); slab (B, r, x1 - x0, y1 - y0, -.001, .007, 'plate', .018, .003, 3, 5)
				for a in (-1, 1):
					for b in (-1, 1): screw (P, r (a * ((x1 - x0) / 2 - .020), b * ((y1 - y0) / 2 - .020), .007), f.z, .0048)
			r = Fr ((sx * .765, .40, BACK + .007), f.x, f.y, f.z)
			for i in range (7): slab (T, Fr (r (0, -.075 + i * .024, 0), f.x, f.y, f.z), .34, .011, -.001, .002, 'plate', .005, .0012, 1, 3)          # (an air grille)
	def floor (s):
		if HERO: return HERO.floor (s)
		for x0, x1 in ((-.335, .335), (.341, 1.36), (-1.36, -.341)):
			for z0, z1 in ((3.93, 4.62), (4.626, 5.30), (5.306, 5.915 if abs (x0 + x1) < .1 else 6.00)) + (((6.006, 6.68),) if abs (x0 + x1) > .1 else ()):          # (ahead of the pilot's seat the deck is lowered: dgv_nose)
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
			tube (s.parts, HERO.rail (W, P, n) if HERO else smooth (ends (0, -1) + P[1:-1] + ends (11, 1)[::-1], 4), .0105, 'placard' if HERO else 'steel', 14 if HERO else 12)
			for i, d in ((0, -.024), (4, 0), (7, 0), (11, .024)):
				w = W[i][0] + A3 (0, 0, d); u = unit (np.cross (n[i], (0, 1, 0))); f = Fr (w, u, np.cross (n[i], u), n[i]); turned (s.parts, f, [(.026, -.002), (.026, .003), (.023, .006), (.012, .006)] + ([(.0085, .008), (.0085, float ((P[i] - w) @ n[i]))] if d == 0 else []), 'frame', 20)
				for a in (.6, .6 + 2 * math.pi / 3, .6 + 4 * math.pi / 3): screw (s.parts, f (.0185 * math.cos (a), .0185 * math.sin (a), .006), n[i], .0032)
	def band (s, P, N, hw, h, screws=(), step=2):
		"""a flat strip of trim along the points P on a surface, N its way out: hw half as wide, h high, screws across it at these places"""
		R = []; n = len (P)
		for i in range (n):
			d = unit (P[min (n - 1, i + 1)] - P[max (0, i - 1)]); u = unit (np.cross (d, N[i])); R.append ([P[i] + u * x + N[i] * y for x, y in ((-hw, -.02), (-hw + .002, h * .72), (-hw + .009, h), (hw - .009, h), (hw - .002, h * .72), (hw, -.02))])
		solid (s.trim, R, 'plate')
		for i in range (step, n - 1, step):
			for q in screws: d = unit (P[i + 1] - P[i - 1]); screw (s.parts, P[i] + unit (np.cross (d, N[i])) * q + N[i] * h, N[i], .0045)
	def roof (s, x, z):          # the ceiling over a place, and its way down (None: a window's opening)
		p, n = s.ray ((x, 1.0, z), (0, 1, 0)); return (p, n if n[1] < 0 else -n) if p[1] < 1.95 else None
	def ribs (s):
		"""the windscreen's posts carried on along the ceiling, to the bulkhead; strips across between them, where the lining's panels meet"""
		X = lambda z: float (np.interp (-z, (-6.40, -6.22, -5.3, -4.6, -BACK), (.440, .447, .50, .545, .55)))
		for sx in (-1, 1):
			zs = np.linspace (6.355, BACK + .004, 32); H = [s.roof (sx * X (z), z) for z in zs]; k = next (i for i, h in enumerate (H) if h and all (H[i:i + 3])); n0 = len (zs)
			for i in range (k - 1, -1, -1): a, c = H[i + 1], H[i + 2]; H[i] = (2 * a[0] - c[0], a[1])          # (on to the windscreen's frame, past the lining's edge)
			P = np.array ([h[0] for h in H]); N = np.array ([h[1] for h in H])
			for _ in range (2): P[1:-1, 1] = np.minimum (P[1:-1, 1], (P[:-2, 1] + 2 * P[1:-1, 1] + P[2:, 1]) / 4)
			N = np.array ([unit (N[max (0, i - 2):i + 3].sum (0)) for i in range (n0)]); P[0] -= N[0] * .014; P[1] -= N[1] * .004; s.band (P, N, .036, .030, (-.016, .016))
		for z in (6.16, 5.50, 5.02, 4.46):
			H = [s.roof (x, z) for x in np.linspace (-X (z) + .02, X (z) - .02, 21)]; P = np.array ([h[0] for h in H]); N = np.array ([unit (sum (h[1] for h in H[max (0, i - 2):i + 3])) for i in range (21)]); s.band (P, N, .020, .010, (0,), 4)
	def plate_on (s, g, surf, w, l, h, cls='plate', r=.02, b=.003, screws=.017, puff=0.0):
		"""a panel that follows a surface: surf (x, y) gives its place and way out, x and y from -.5 to .5; w x l its size [m]; puff: stuffed, so much higher at its middle"""
		if HERO: return HERO.plate_on (s, g, surf, w, l, h, cls, r, b, screws, puff)
		f = loop (w, l, r, 4); q = f (0); pts = []
		for i in range (len (q)):          # (its straight edges in short pieces, to follow the bend)
			a, c = np.array (q[i]), np.array (q[(i + 1) % len (q)]); k = max (1, int (np.linalg.norm (c - a) / .045)); pts += [(a + (c - a) * t / k, i, t / k) for t in range (k)]
		def ring (d, z): p = f (d); n = len (p); return [(lambda c: c[0] + c[1] * z) (surf (*((np.array (p[i]) * (1 - t) + np.array (p[(i + 1) % n]) * t) / (w, l)))) for _, i, t in pts]
		R = [ring (0, -.006), ring (0, h - b), ring (b * .3, h - b * .3), ring (b, h)]
		for k in (.88, .72, .5, .25, .02): R.append ([(lambda c: c[0] + c[1] * (h + puff * (1 - k ** 4))) (surf (*(np.array (p) * k / (w, l)))) for p in ((np.array (f (b)[i]) * (1 - t) + np.array (f (b)[(i + 1) % len (q)]) * t) for _, i, t in pts)])
		solid (g, R, cls, (0, 1))
		if screws:
			for x in (-1, 1):
				for y in (-1, 1): p, n = surf (x * (.5 - screws / w), y * (.5 - screws / l)); screw (s.parts, p + n * h, n, .0045)
	def sides (s):
		"""the side walls below the windows: stuffed panels on the lining, plates on the straight wall under them; a pocket by the pilot"""
		for sx in (-1, 1):
			def wall (z0, z1, y0, y1):
				def at (x, y):
					p, n = s.ray ((sx * .3, y0 + (y1 - y0) * (y + .5), z0 + (z1 - z0) * (x + .5)), (sx, 0, 0)); return p, n if n[0] * sx < 0 else -n
				zs = np.linspace (-.5, .5, 9); q = [[at (a, b) for b in zs] for a in zs]; P = np.array ([[c[0] for c in r] for r in q]); N = np.array ([[c[1] for c in r] for r in q])
				return s.sheet (P, N)
			for z0, z1 in ((3.99, 4.61), (4.64, 5.26), (5.29, 5.60)):
				s.plate_on (s.dark, wall (z0, z1, .42, .755), z1 - z0, .335, .008, 'lip', .03, .006, 0, .016)
				x = [s.ray ((sx * .3, .372, z), (sx, 0, 0))[0][0] - sx * .004 for z in (z0, z1)]; P = np.array ([[(x[0] + (x[1] - x[0]) * a, y, z0 + (z1 - z0) * a) for y in np.linspace (.035, .335, 5)] for a in np.linspace (0, 1, 5)])
				n = unit (A3 (-sx, 0, (x[1] - x[0]) * sx / (z1 - z0))); s.plate_on (s.body, s.sheet (P, np.broadcast_to (n, P.shape)), z1 - z0, .30, .006)
	def sheet (s, P, N):
		"""between points on a grid: the place and way out at (x, y), -.5 to .5"""
		P, N = np.asarray (P, float), np.asarray (N, float); a, b = P.shape[0] - 1, P.shape[1] - 1
		def at (x, y):
			u, v = min (max (x + .5, 0), 1) * a, min (max (y + .5, 0), 1) * b; i, j = min (int (u), a - 1), min (int (v), b - 1); u -= i; v -= j
			mix = lambda Q: (Q[i, j] * (1 - v) + Q[i, j + 1] * v) * (1 - u) + (Q[i + 1, j] * (1 - v) + Q[i + 1, j + 1] * v) * u; return mix (P), unit (mix (N))
		return at
	def overhead (s):
		"""the pod over the pilot: two air outlets, two reading lamps, the loudspeaker; a grab handle on either side of it"""
		p, n = s.roof (0, 5.86); z = unit (A3 (0, 0, 1) - n * n[2]); f = Fr (p, np.cross (n, z), z, n); slab (s.body, f, .46, .27, -.05, .030, 'trim' if HERO else 'plate', .05, .010, 4, 6); slab (s.trim, Fr (f (0, 0, .030), f.x, f.y, f.z), .150, .150, -.002, .003, 'plate', .02, .002)
		for i in range (8): slab (s.trim, Fr (f (0, -.056 + i * .016, .033), f.x, f.y, f.z), .118, .007, -.001, .0022, 'plate', .003, .001, 1, 2)
		for sx in (-1, 1):
			c = f (sx * .150, .058, .030); g = Fr (c, f.x, f.y, f.z); turned (s.parts, g, [(.034, -.002), (.034, .004), (.031, .007), (.026, .007), (.024, .003)], 'frame', 28); d = unit (f.z + f.y * -.35 - f.x * sx * .25); e = Fr (c + f.z * .004, unit (np.cross (f.y, d)), unit (np.cross (d, np.cross (f.y, d))), d)
			turned (s.parts, e, [(.021, -.012), (.0215, .008), (.019, .013), (.012, .013), (.0175, .006), (.002, .006)], 'black', 24)          # (an air outlet, turned to the pilot)
			turned (s.parts, e, [(.0065, .004), (.0065, .0115), (.0050, .0130), (.001, .0132)], 'frame', 16)
			for a in np.arange (6) * math.pi / 3 + .3: r = unit (e.x * math.cos (a) + e.y * math.sin (a)); slab (s.parts, Fr (e.o + r * .0120, r, np.cross (e.z, r), e.z), .0125, .0022, .004, .0105, 'frame', .0006, .0004, 1, 1)
			c = f (sx * .150, -.062, .030); g = Fr (c, f.x, f.y, f.z); turned (s.parts, g, [(.028, -.002), (.028, .008), (.025, .012), (.020, .012), (.018, .004)], 'frame', 28); turned (s.parts, g, [(.0185, 0), (.017, .0055), (.010, .0075), (.002, .0080)], 'white', 24)          # (a reading lamp)
			for x, y in ((.200, .105), (.200, -.105)): screw (s.parts, f (sx * x, y, .030), f.z, .0045)
			q = [s.roof (sx * .345, z) for z in (5.98, 5.70)]; m = unit (q[0][1] + q[1][1]); a, b = q[0][0], q[1][0]; k = unit (b - a)          # (the handle)
			tube (s.parts, HERO.bent ([a - m * .004, a + m * .046, b + m * .046, b - m * .004], .026) if HERO else smooth ([a - m * .004, a + m * .026, a + m * .036 + k * .004, a + m * .044 + k * .016, a + m * .046 + k * .034, b + m * .046 - k * .034, b + m * .044 - k * .016, b + m * .036 - k * .004, b + m * .026, b - m * .004], 5), .0085, 'placard' if HERO else 'steel', 12)
			for c in (a, b): u = unit (np.cross (m, k)); turned (s.parts, Fr (c, u, np.cross (m, u), m), [(.022, -.004), (.022, .003), (.019, .006), (.009, .006)], 'frame', 20)
	def lamps (s):
		g = Grp ('LampCabin', 'cabinlamp'); g.uvq = {}
		for sx in (-1, 1):
			p, n = s.ray ((sx * .34, 1.3, 4.86), (0, 1, 0)); n = n if n[1] < 0 else -n; z = unit (A3 (0, 0, 1) - n * n[2]); f = Fr (p, np.cross (n, z), z, n); q = lambda o, h: [f (x, y, h) for x, y in loop (.10 + 2 * o, .26 + 2 * o, .022 + o, 6) (0)]
			s.skin (s.trim, [q (*v) for v in ((-.001, .001), (-.001, .0045), (.002, .0075), (.015, .0075), (.020, .004), (.021, -.006))], f.o); slab (s.parts, f, .100, .260, -.004, .0030, 'white', .021, .001, 2, 6)
			for a, b in ((-.048, -.138), (.048, -.138), (-.048, .138), (.048, .138)): screw (s.parts, f (a * 1.13, b * .87, .0075), n, .0036)
			i = len (g.v); g.v += [unplace (f (a, b, .0036)) for a, b in ((-.047, -.127), (.047, -.127), (.047, .127), (-.047, .127))]; c = [np.array (v) for v in (f (-.047, -.127), f (.047, -.127), f (.047, .127))]; k = [i, i + 1, i + 2, i + 3]; g.f.append ((k if np.cross (c[1] - c[0], c[2] - c[0]) @ n < 0 else k[::-1], CLS['lens'], 0, 0))
			for j, t in zip (range (4), ((0, 0), (1, 0), (1, 1), (0, 1))): g.uvq[i + j] = t

def seat_page (bvh, wall=None):
	global HERO; import dgv_cabin; HERO = dgv_cabin.Hero ()
	p = Page ('seat'); s = Shell (bvh); p.places, p.dyn, p.inkn, p.cells = [], None, None, []
	s.wing ('rx'); s.wing ('dock'); s.under (); s.seat (PILOT)
	for q in PASSENGERS: s.seat (q if q[2] > -1 else (q[0], q[1], q[2] + .06), False, 12 if q[2] > -1 else 0, q[2] > -1)          # (the rear pair upright, against the bulkhead, and low: the racks above them must stay in reach)
	s.door (); s.floor (); s.rails (); s.overhead (); s.sides (); s.lamps ()
	for n in [n for n, g in p.groups.items () if not g.f]: del p.groups[n]
	HERO = None; return dgv_cabin.adopt (p)
