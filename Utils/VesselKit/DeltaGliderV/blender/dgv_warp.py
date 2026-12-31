# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The warp drive: a payload that fills the DG-V's bay and folds out into a ring round the ship. Drawn folded, in the ship's frame; how it
moves: dgv_warp_ring.py; its textures: dgv_warp_paint.py. Called by dgv_payloads.py, which also writes DgvWarpMesh.h with header ().

Parts that move as one: Mast1-4 (the first stage stands on the base), Hub (with the feeder's rails), R1-R12 and L1-L12 (the links), each of these
with two emitter leaves (..p, ..m), TrayR, PostR0, PostR1 (a magazine: what lifts the stack, its two pairs of posts), TruckR (the two carriages that run the links out), BoomRC (the carriage), BoomR0-3, and the left ones. Body is what stays in the bay: base, mast foot, flywheels, tanks, power, pipes."""

import math
import numpy as np
import dgv_seat as S
from dgv_seat import A3, unit, Fr, loop, smooth
from dgv_payload_kit import *
import dgv_payload_kit as Kit
import dgv_warp_ring as W
from dgv_warp_paint import SW, SH, LEAF_LEN, LEAF_W, FRONT, BACK, PLAIN, SEAMS, SEAM, COLS, CROSS, RIM, PLATES

MATS.update ({'warp': ((1, 1, 1), .35, 30, 0, 'dgvl_warp', None), 'coil': ((1, 1, 1), .5, 40, 0, 'dgvl_wind', .04), 'ceramic': T ('poly', '#30343b', .8, .3, 35), 'he': T ('chrome', '#c9a45c', 1, .8, 70)})
MATS.update ({'glow%d' % i: ((.035, .055, .10), .5, 60, 0, 'dgvl_warpglow', None) for i in range (W.K + 1)})          # (each link's own: DgvWarpRing lights them)
R = W.Ring ()
L = R.L
A0, A1 = .055, L - .055                    # a link's body and leaves end here, short of the pins
LO, HI = -.056, .036                       # its faces, inner and outer
CW = .455                                  # half its width

# ---------------------------------------------------------------- helpers

class At:
	"""a link's frame: points by (a, c, n), and frames on its faces"""
	def __init__ (s, frame): s.o, s.a, s.c, s.n = frame
	def __call__ (s, a, c, n): return s.o + s.a * a + s.c * c + s.n * n
	def up (s, a, c, n, sg=1): return Fr (s (a, c, n), s.a, s.c * -sg, s.n * sg)          # readable from outside, x along a
	def side (s, a, c, n, sg): return Fr (s (a, c, n), s.a * sg, s.n, s.c * sg)           # looking along +-c
	def end (s, a, c, n, sg): return Fr (s (a, c, n), s.c * -sg, s.n, s.a * sg)
def plate_uv (n): x, y, w, h, _ = PLATES[n]; return x / SW, y / SH, (x + w) / SW, (y + h) / SH
def plate (M, n, f, w=None, part='Body', out=.0008): _, _, a, b, mm = PLATES[n]; w = w or mm * 1e-3; quad (M ('warp', part), f, w, w * b / a, plate_uv (n), out)
def mapped (g, i0, uv):
	"""gives the points drawn since i0 their places on the sheet"""
	if g.uvq is None: g.uvq = {}
	for i in range (i0, len (g.v)): g.uvq[i] = uv (np.array (g.v[i]))
def plain (name, f):
	"""places on a plain patch: a metre is a fifth of it, whichever way a face looks"""
	x, y, w, h = PLAIN[name]
	def uv (p): d = p - f.o; a, b = d @ f.x + .37 * (d @ f.z), d @ f.y + .61 * (d @ f.z); return (x + w * (.5 + .42 * math.sin (a * 2.3))) / SW, (y + h * (.5 + .42 * math.sin (b * 2.9 + .4))) / SH
	return uv
def beam (g, f, w, h, z0, z1, b=.004): slab (g, f, w, h, z0, z1, 'plate', min (.008, w * .3, h * .3), min (b, (z1 - z0) * .4), 1, 1, low=True, caps=(1, 1))
def bar_ (g, a, b, w, h, up=Y, r=.006):
	"""a square bar from a to b"""
	a, b = np.array (a, float), np.array (b, float); d = unit (b - a); x = unit (np.cross (up, d)); y = np.cross (d, x); q = loop (w, h, r, 1) (0); solid (g, [[p + x * u + y * v for u, v in q] for p in (a, b)], 'plate')
def rod (g, a, b, r, n=8, caps=(0, 0)): i = len (g.v); S.tube (g, [a, b], r, 'plate', n, caps); Kit._mark (g, i, 'path', np.array ([a, b], float), None)
def pipe (g, P, r, n=8, k=5): q = smooth (P, k); i = len (g.v); S.tube (g, q, r, 'plate', n, (1, 1)); Kit._mark (g, i, 'path', np.array (q), None)
def hull (P):
	"""the convex outline of points in a plane"""
	P = sorted (tuple (map (float, p)) for p in P); o = []
	for Q in (P, P[::-1]):
		h = []
		for p in Q:
			while len (h) > 1 and (h[-1][0] - h[-2][0]) * (p[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (p[0] - h[-2][0]) <= 1e-12: h.pop ()
			h.append (p)
		o += h[:-1]
	return o
def flat (g, f, w, h, out=.0006): S.grid (g, [[f (x, y, out) for x in (-w / 2, w / 2)] for y in (-h / 2, h / 2)], 'plate', f.z)
def fold (M, part, into):
	"""puts groups of small things on the sheet's plain patches: one group less each. into: {material: patch}"""
	to = M ('warp', part)
	if to.uvq is None: to.uvq = {}
	for mat, patch in into.items ():
		g = M.g.pop ('%s_%s' % (part, mat), None)
		if not g or not g.f: continue
		n = len (to.v); uv = plain (patch, Fr (np.mean (g.v, 0))); to.v += g.v; to.f += [([i + n for i in q[0]], *q[1:]) for q in g.f]
		for i, p in enumerate (g.v): to.uvq[n + i] = uv (np.array (p))
def lug (g, f, body, pin, r, t):
	"""a lug t thick, in the plane of f's x and y: from its foot (a list of points) round the pin's boss"""
	P = [np.array (p, float) for p in body]; c = np.array (pin, float); m = sum (P) / len (P); d = unit (c - m); a0 = math.atan2 (d[1], d[0]); q = P + [c + r * np.array ((math.cos (a0 + k), math.sin (a0 + k))) for k in np.linspace (-1.75, 1.75, 6)]
	h = hull (q); solid (g, [[f (*p, z) for p in h] for z in (-t / 2, t / 2)], 'plate')
def glowstrip (g, f, w, l, out=.0009, flip=False):
	"""what shines: l long along f.x, w wide, bright along its middle"""
	quad (g, f, l, w, (0, 0, 1, 1), out)
def band (g, f, w, h, r, z0, z1, proud=0.0, k=2, rep=None, rim=.0):
	"""a band round a flat duct, f.z along the duct; its texture runs round it: rep: one repeat [m], or None: once across"""
	q = loop (w, h, r, k); rings = [(rim, z0), (-proud, z0 + min (.004, proud + .001)), (-proud, z1 - min (.004, proud + .001)), (rim, z1)] if proud else [(0, z0), (0, z1)]; i = len (g.v)
	if g.uvq is None: g.uvq = {}
	N = len (q (0)); pts = [np.array ([f (x, y, z) for x, y in q (d)]) for d, z in rings]; mid = f (0, 0, (z0 + z1) / 2); run = np.r_[0, np.cumsum (np.linalg.norm (np.diff (np.vstack ([pts[-1], pts[-1][:1]]), axis=0), axis=1))]
	for (d, z), P in zip (rings, pts):
		for j in range (N + 1): g.uvq[len (g.v)] = (run[j] / rep, z / rep) if rep else (run[j] / .3, (z - z0) / (z1 - z0)); g.v.append (tuple (P[j % N]))
	for a in range (len (rings) - 1):
		for j in range (N):
			F = [i + a * (N + 1) + j, i + (a + 1) * (N + 1) + j, i + (a + 1) * (N + 1) + j + 1, i + a * (N + 1) + j + 1]; p = [np.array (g.v[v]) for v in F]; n = np.cross (p[1] - p[0], p[3] - p[0]) + np.cross (p[2] - p[1], p[3] - p[1]); c = sum (p) / 4; out = c - mid; out = out - f.z * (out @ f.z)
			if a == 0 and len (rings) > 2: out = out - f.z * .2
			g.f.append ((F if n @ out < 0 else F[::-1], 1, 0, 0))

# ---------------------------------------------------------------- a link

def leaf (M, part, f, e, glow, a0=A0, a1=A1):
	"""an emitter leaf lying on the outer face, its hinge at c = e * ..: a sandwich plate, tiles above, ribs below"""
	lx, ly, n0, n1 = a1 - a0, LEAF_W, .0425, .0755; c0 = CW - .006; o = Fr (f ((a0 + a1) / 2, e * (c0 - ly / 2), n0), f.a, f.c * -e, f.n); t = n1 - n0; g = M ('warp', part); q = loop (lx, ly, .016, 1); sc = LEAF_LEN / lx if lx > 1 else 1.0
	def on_ (box): x, y, w, h = box; return lambda p: (lambda d: ((x + 1 + (w - 2) * min (1, max (0, (d @ o.x + lx / 2) * sc / LEAF_LEN))) / SW, (y + 1 + (h - 2) * min (1, max (0, (d @ o.y + ly / 2) / LEAF_W))) / SH)) (p - o.o)
	i = len (g.v); S.solid (g, [[o (x, y, z) for x, y in q (d)] for d, z in ((0, t - .003), (.003, t))], 'plate', (0, 1)); mapped (g, i, on_ (FRONT))
	i = len (g.v); S.solid (g, [[o (x, y, z) for x, y in q (d)] for d, z in ((.002, 0), (0, .002), (0, t - .003))], 'plate', (0, 0)); mapped (g, i, plain ('white', o))
	i = len (g.v); S.grid (g, [[o (x, y, .0) for x in (-lx / 2 + .004, lx / 2 - .004)] for y in (-ly / 2 + .004, ly / 2 - .004)], 'plate', -o.z); mapped (g, i, on_ (BACK))
	base = part[:-1]; bk = M ('warp', base)          # its hinge's other half, on the link: brackets between the knuckles, the first with the drive
	for k in range (4 if lx > 1 else 2):
		a = (a0 + a1) / 2 - lx / 2 + lx * (k + .5) / (4 if lx > 1 else 2); l = .115 if k == 0 else .030
		i = len (bk.v); b = Fr (f (a + .0565, e * W.LEAF_AT[0], W.LEAF_AT[1]), f.n, f.c, f.a); S.turned (bk, b, [(.0085, 0), (.0085, l)], 'plate', 10, (1, 1)); mapped (bk, i, plain ('white' if k == 0 else 'steel', b))
		for q in (.004, l - .018) if k == 0 else (.008,): i = len (bk.v); b = Fr (f (a + .0565 + q + .007, e * .4415, 0), f.a, f.c, f.n); S.slab (bk, b, .014, .053, .030, .0412, 'plate', .002, .0005, 1, 1); mapped (bk, i, plain ('steel', b))
	h = M (glow, part); v = lambda b: b - ly / 2
	for b in SEAMS: glowstrip (h, on (o, 0, v (b), t), SEAM, lx - 2 * RIM)
	p = (LEAF_LEN - 2 * RIM) / COLS / sc
	for k in range (1, COLS if lx > 1 else 2): glowstrip (h, Fr (o (-lx / 2 + RIM / sc + p * k, v ((SEAMS[0] + SEAMS[1]) / 2), t), o.y, -o.x, o.z), CROSS, SEAMS[1] - SEAMS[0] - SEAM)
	glowstrip (h, Fr (o (0, ly / 2, t * .47), o.x, o.z * -1, o.y), .020, lx - .05)          # (along its free edge: the ring's rim)
	n = 4 if lx > 1 else 2
	for k in range (n):          # its hinge: knuckles, two of them geared
		a = -lx / 2 + lx * (k + .5) / n; i = len (g.v); b = Fr (f ((a0 + a1) / 2 + a - .055, e * W.LEAF_AT[0], W.LEAF_AT[1]), f.n, f.c, f.a); S.turned (g, b, [(.0085, 0), (.0085, .110)], 'plate', 8, (1, 1)); mapped (g, i, plain ('steel', b))
		i = len (g.v); S.slab (g, Fr (f ((a0 + a1) / 2 + a, e * (CW - .010), .0445), f.a, f.c, f.n), .10, .030, -.0015, .0, 'plate', .004, .0005, 1, 1); mapped (g, i, plain ('steel', b))

def hook (g, f, keeper):
	"""half a hinge, open below: the next link's pin comes up into it, past a sprung keeper that shuts behind it"""
	for P in (((-.013, -.0490), (.058, -.0490), (.058, HI - .004), (.046, HI - .004), (-.004, -.026)), ((.0132, -.080), (.020, -.0855), (.040, -.0855), (.052, -.060), (.052, -.040), (.0132, -.040))): solid (g, [[f (*p, z) for p in P] for z in (-.010, .010)], 'plate')
	for P in (((-.0190, -.0400), (-.0132, -.0400), (-.0132, -.0830), (-.0190, -.0830)), ((-.0140, -.0830), (-.0140, -.0768), (-.0040, -.0768), (-.0070, -.0830))): solid (keeper, [[f (*p, z) for p in P] for z in (-.0070, .0070)], 'plate')
def body (M, part, f, i, side, glow):
	"""a link's frame, coils, pipes and hinges: open hooks where it begins, the pin and its drive where it ends, both under the inner face"""
	wh, dk, an, mi, cu, gl = M ('white', part), M ('anodark', part), M ('anod', part), M ('milled', part), M ('coil', part), M (glow, part)
	mid = (LO + HI) / 2; dep = HI - LO; duct = Fr (f (0, 0, -.008), f.c, f.n, f.a); DW_, DH_, DR = .43, .074, .034
	for e in (1, -1):          # longerons: composite boxes, their joints sleeved
		bar_ (wh, f (A0 + .05, e * .432, mid), f (A1 - .05, e * .432, mid), .044, dep, f.n, .009)
		for a in (.36, L / 2, L - .36): beam (an, Fr (f (a, e * .432, mid), f.c, f.n, f.a), .050, dep + .003, -.022, .022, .002)
	for a, s in ((A0, 1), (A1, -1)):          # end frames, pocketed
		beam (an, Fr (f (a, 0, mid), f.c, f.n, f.a * s), 2 * CW - .004, dep, 0, .062)
		for sg in (1, -1):
			for c in (-.345, -.115, .115, .345): flat (dk, f.up (a + s * .031, c, HI if sg > 0 else LO, sg), .040, .19)
			fast (M, [f (a + s * .031, c, (HI if sg > 0 else LO)) for c in (-.440, -.23, 0, .23, .440)], f.n * sg, 'hexa', .015, up=f.a, part=part)
	for k in range (7):          # cross ribs that hold the duct, and diagonals between them
		a = .19 + (L - .38) * k / 6
		for e in (1, -1):
			bar_ (dk, f (a, e * .205, -.008), f (a, e * .412, mid), .014, .062, f.n, .003)
			if k < 6: b = .19 + (L - .38) * (k + 1) / 6; p, q = (a, b) if (k + (e > 0)) % 2 else (b, a); rod (dk, f (p, e * .222, -.030), f (q, e * .405, .012), .0095, 6)
	z0, z1 = .150, L - .150; n = 6; p = (z1 - z0) / n          # the duct: a flat ring segment, coils round it, between them it shines
	S_ = lambda a: loop (DW_, DH_, DR, 2); ce = M ('ceramic', part)
	for a, s in ((z0, 1), (z1, -1)): solid (ce, [[duct (x, y, a - s * t) for x, y in loop (DW_, DH_, DR, 2) (d)] for d, t in ((.0, -.045), (.0, .010), (.010, .030), (.024, .034))], 'plate', (0, 1))
	for k in range (n):
		a = z0 + p * k; c0, c1 = a + .048, a + p - .008 + (.0 if k < n - 1 else -.036)
		band (gl, duct, DW_ - .010, DH_ - .010, DR - .004, a - .006, c0 + .004)
		band (cu, duct, DW_, DH_, DR, c0 + .010, c1 - .010, .004, 2, .04)
		for q in (c0, c1 - .012): hoop (ce, Fr (duct (0, 0, q), duct.x, duct.y, duct.z), DW_, DH_, DR, [(.006, 0), (-.0075, .0005), (-.0075, .0115), (.006, .012)], 1)
	# pipes along one side (coolant, supply and return), cables along the other, clamped at the ribs
	for c, r, mt in ((.262, .0085, 'he'), (.286, .0085, 'he'), (-.258, .0070, 'orange'), (-.276, .0070, 'orange'), (-.294, .0055, 'rubber')):
		g = M (mt, part); q = .024; P = [f (A0 + .005, c, q - .012), f (A0 + .10, c, q), f (A1 - .10, c, q), f (A1 - .005, c, q - .012)]; j = len (g.v); S.tube (g, P, r, 'plate', 6, (0, 0)); Kit._mark (g, j, 'path', np.array (P), None)
	for k in range (7): [bar_ (mi, f (.19 + (L - .38) * k / 6, c - .031, .0252), f (.19 + (L - .38) * k / 6, c + .031, .0252), .016, .021, f.n, .003) for c in (.274, -.276)]
	# the hinges: hooks at its beginning; at its end lugs, the pin and the drive
	for a, s, off in ((0.0, 1, .024), (L, -1, 0.0))[:1 if i == W.K else 2]:
		n_ = -W.EI; foot = [(s * .058, LO + .006), (s * .058, HI - .004)]
		for c in (-.392, -.205, .181, .368):
			fr = Fr (f (a, c + off, 0), f.a, f.n, f.c)
			if s > 0: hook (an, fr, mi)
			else: lug (an, fr, foot, (0, n_), .027, .020)
		if s < 0:
			ax = Fr (f (a, 0, n_), f.a, f.n, f.c); turned (mi, Fr (f (a, -.425, n_), f.a, f.n, f.c), [(.0105, 0), (.0125, .003), (.0125, .847), (.0105, .850)], 'plate', 10, (1, 1))
			rr = min (.0395, .0395); turned (M ('white', part), Fr (f (a, -.118, n_), f.a, f.n, f.c), [(rr - .005, 0), (rr, .004), (rr, .100), (rr - .006, .106), (rr - .006, .130), (rr, .136), (rr, .232), (rr - .005, .236)], 'plate', 18, (1, 1)); turned (dk, Fr (f (a, -.012, n_), f.a, f.n, f.c), [(rr - .0055, .001), (rr - .0015, .004), (rr - .0015, .020), (rr - .0055, .023)], 'plate', 18, (0, 0))
			for c, mt in ((.262, 'he'), (-.300, 'orange')): turned (M (mt, part), Fr (f (a, c - .0, n_), f.a, f.n, f.c), [(.019, 0), (.022, .003), (.022, .034), (.019, .037)], 'plate', 12, (1, 1))          # (pipes and cables turn with it)
	for a in (.041, L - .041):          # what they rest on each other with in the stack: blocks before the longerons' ends
		for e in (1, -1): beam (wh, Fr (f (a, e * .432, 0), f.a, f.c, f.n), .026, .028, LO, HI + .0475 if i < W.K else HI, .002)
	for e in (1, -1):          # the carriages take it here: a pin on each side, in line with the hinge
		b = Fr (f (0, e * .4562, 0), f.a, f.n, f.c * e); solid (an, [[b (*p, z) for p in ((-.016, -.074), (-.004, -.080), (.012, -.078), (.150, -.030), (.150, .012), (.060, .012), (-.016, -.052))] for z in (0, .0052)], 'plate')
		turned (mi, on (b, 0, -W.EI, .005), [(.0115, 0), (.0115, .0125), (.0150, .0128), (.0150, .0150), (.0130, .0160)], 'plate', 14)
		fast (M, [b (a, n, .0052) for a, n in ((.075, -.030), (.075, -.004), (.130, -.018))], f.c * e, 'hexa', .012, up=f.n, part=part)
	nm = '%s%d' % (side, i)
	for sg in (1, -1):          # what is written on it
		plate (M, nm, f.side (.62, sg * .4543, mid, sg), .110, part); plate (M, 'pinch', f.side (L - .235, sg * .4543, mid, sg), .120, part); plate (M, 'emitter', f.side (L / 2 + .30, sg * .4543, mid, sg), .125, part)
		fast (M, [f (a, sg * .4541, mid + q) for a in np.arange (.16, L - .1, .245) for q in (-.030, .030)], f.c * sg, 'torx', .012, up=f.n, part=part)
	if i == 1:          # the last one in: two tongues that come up into the hub's forks
		for x in (-.27, .27): beam (mi, Fr (f (0, x, -.012), f.c, f.n, f.a), .056, .024, -.0365, A0 + .004, .002)
	if i == W.K:          # the ring's lock: two blocks that meet the other half's, on the right with probes, on the left with their cups
		for x in (-.30, .30):
			q = Fr (f (A1, x, mid), f.c, f.n, f.a); beam (an, q, .16, .080, -.004, L - A1 - .0045, .004)
			if side == 'R': turned (mi, on (q, 0, 0, L - A1 - .0055), [(.030, 0), (.028, .006), (.012, .026), (0, .029)], 'plate', 16)
			else: turned (mi, on (q, 0, 0, L - A1 - .0055), [(.038, 0), (.038, .0022), (.031, .0026)], 'plate', 16, (0, 0)); turned (dk, on (q, 0, 0, L - A1 - .0055), [(.031, .0024), (0, .0025)], 'plate', 16)
	if i == W.BOOM_LINK:          # where a boom takes hold
		b = f.up (L - W.BOOM_A, 0, LO, -1); 
		for c in (-.11, .11): turned (mi, on (b, 0, c, -.004), [(.050, 0), (.050, .0070), (.046, .0090), (.036, .0090), (.036, .004), (0, .003)], 'plate', 20)
	fold (M, part, {'milled': 'steel', 'he': 'gold', 'orange': 'orange', 'rubber': 'black', 'ceramic': 'black', 'anodark': 'dark'})

# ---------------------------------------------------------------- hub, mast, booms

def hub (M):
	f = At (R.hub ()); h = 'Hub'; wh, dk, an, mi = M ('white', h), M ('anodark', h), M ('anod', h), M ('milled', h); e_ = .258
	beam (wh, Fr (f (0, 0, -.052), f.a, f.c, f.n), 2 * e_, 2 * CW - .06, 0, HI + .052, .010); beam (dk, Fr (f (0, 0, -.030), f.a, f.c, f.n), 2 * e_ + .006, 2 * CW - .04, 0, .030, .003)
	for s in (1, -1):
		for c in (-.27, .27): b = Fr (f (s * e_, c, -.012), f.c, f.n, f.a * s); beam (an, b, .17, .062, 0, .024, .004); [beam (mi, on (b, x, -.004), .012, .044, .022, .056, .002) for x in (-.0350, .0350)]; beam (mi, on (b, 0, .0185), .082, .012, .022, .056, .002)          # (forks, open below: they take the last link's tongues, the carriages keep it up)
		for c in (1, -1): plate (M, 'emitter', f.side (.0, c * (CW - .0299), -.004, c), .13, h, .0012)
	for e, n in ((1, 'p'), (-1, 'm')): leaf (M, 'Hub' + n, f, e, 'glow0', -e_ + .004, e_ - .004)
	# the feeder: a rail on each side for the carriages, with their guide and rack, and the brackets the magazines' posts hang from
	for e in (1, -1):
		q = RAIL + W.S0; beam (wh, Fr (f (0, e * .506, -.020), f.c, f.n, f.a), .026, .070, -q, q, .004)
		for sg in (1, -1):
			beam (an, Fr (f (sg * .17, e * .424, -.022), f.a, f.n, f.c * e), .11, .046, 0, .070, .003)
			for a, c in W.POSTS: [beam (mi, Fr (f (sg * (W.S0 + a) + d, e * .4990, -.0620), f.a, f.c, f.n), .014, .010, -.0068, .0080, .001) for d in (-.054, .054)]          # (strikers for the lifting frame's catches)
			beam (an, Fr (f (sg * (q + .003), e * .513, -.020), f.c, f.n, f.a * sg), .044, .074, -.003, .005, .002)          # (its end stop)
			for a, c in W.POSTS:
				b = Fr (f (sg * (W.S0 + a), e * .4925, 0), f.a, f.n, f.c * e); solid (an, [[b (x, y, z) for x, y in ((-.045, -.050), (.045, -.050), (.022, W.POST_N - .018), (-.022, W.POST_N - .018))] for z in (0, .012)], 'plate')
				turned (mi, Fr (f (sg * (W.S0 + a), e * (c - .009), W.POST_N), f.a, f.n, f.c * e), [(.008, 0), (.010, .002), (.010, .5135 - c), (.008, .5155 - c)], 'plate', 12, (1, 1)); turned (wh, Fr (f (sg * (W.S0 + a), e * .5045, W.POST_N), f.a, f.n, f.c * e), [(.017, 0), (.017, .022), (.013, .026)], 'plate', 16)
		g = Fr (f (0, e * .519, -.020), f.a, f.n, f.c * e); beam (mi, Fr (g.o, g.y, g.z, g.x), .016, .012, -q + .004, q - .004, .001)          # the guide the carriages' wheels hold
		S.grid (dk, [[g (x, y, .0066) for x in np.linspace (-q + .01, q - .01, 2)] for y in (-.0045, .0045)], 'plate', g.z)
		for x in np.arange (-q + .02, q - .015, .030): S.grid (mi, [[g (x + a, y, .0075) for a in (0, .015)] for y in (-.0040, .0040)], 'plate', g.z)
	# its outer face: two screwed covers over the ring's cross connections, flat: the folded leaves lie 6 mm above it
	u = f.up (0, 0, HI)
	for c in (1, -1): t = on (u, 0, c * .205); slab (an, t, .40, .36, 0, .0026, 'plate', .016, .0008, 1, 2); fast (M, [t (a, b, .0026) for a, b in frame_line (.40, .36, .016, .09)], u.z, 'torx', .0105, up=u.x, part=h)
	fast (M, [u (a, b, 0) for a, b in frame_line (2 * e_, 2 * CW - .06, .018, .11)], u.z, 'hexa', .013, up=u.x, part=h)
	plate (M, 'hv', on (u, .10, .305, .0026), .13, h); plate (M, 'emitter', on (u, -.10, -.305, .0026), .13, h)
	# the turntable below it: a ring gear, its two drives
	b = Fr (f (0, 0, -.052), X, Z, -Y); turned (an, b, [(.205, 0), (.205, .020), (.198, .024), (.198, .050), (.190, .054), (.120, .054)], 'plate', 40, (0, 0)); k = 48
	i = len (dk.v); S.solid (dk, [[b ((.199 + .006 * (j % 2)) * math.cos (2 * math.pi * j / (2 * k)), (.199 + .006 * (j % 2)) * math.sin (2 * math.pi * j / (2 * k)), z) for j in range (2 * k)] for z in (.026, .048)], 'plate', (1, 1)); Kit._mark (dk, i, 'free')
	for s in (1, -1): d = Fr (f (0, s * .30, -.052), X, Z, -Y); slab (an, d, .13, .13, 0, .016, 'plate', .02, .003, 1, 2); turned (M ('white', h), d, [(.050, .012), (.050, .060), (.046, .066), (.034, .070), (.034, .120), (.030, .125)], 'plate', 24); pipe (M ('orange', h), [d (.0, .045, .05), d (.0, .085, .055), d (.03, .10, .03), d (.05, .10, .0)], .006, 6)

RAIL = 1.99                                # how far the rails reach beyond the first hinge
def truck (M, side):
	"""the two carriages of a side, drawn at the feeder's beginning: each hangs on its rail's guide by four wheels, a motor drives it along the rack, and
	a jaw takes the pin at the link's tail: a fixed stop ahead of it, a sprung pawl behind it that lets the next pin in"""
	f = At (R.link (side, W.K)); t = 'Truck' + side; an, mi, dk, wh, rd = (M (n, t) for n in ('anod', 'milled', 'anodark', 'white', 'orange'))
	for e in (1, -1):
		o = Fr (f (0, 0, 0), f.a, f.n, f.c * e)          # x out along the rail, y up, z away from the link
		beam (an, on (o, -.135, -.0095), .330, .074, .5345, .5405, .002)          # the cheek
		beam (an, on (o, -.135, .0230), .330, .0085, .4880, .5405, .002)          # over the rail
		for x in (-.262, -.062):
			for y in (-.020 + .0205, -.020 - .0205): turned (mi, on (o, x, y), [(.0120, .5210), (.0120, .5290), (.0060, .5292), (.0060, .5350)], 'plate', 16, (1, 0)); turned (dk, on (o, x, y), [(.0075, .5400), (.0075, .5440), (.005, .5450)], 'plate', 10)
		beam (wh, on (o, -.085, -.018), .062, .050, .5400, .5700, .004); turned (mi, on (o, -.085, -.020), [(.0100, .5262), (.0100, .5350)], 'plate', 12, (1, 0))          # its gearbox, the pinion on the rack
		turned (wh, Fr (o (-.115, -.018, .5610), o.y, o.z, -o.x), [(.0205, 0), (.0205, .125), (.0185, .130), (.0185, .150), (.0150, .154)], 'plate', 20); turned (dk, Fr (o (-.150, -.018, .5610), o.y, o.z, -o.x), [(.0208, 0), (.0225, .002), (.0225, .010), (.0208, .012)], 'plate', 20, (0, 0))
		pipe (rd, [o (-.262, -.018, .5610), o (-.285, -.018, .5600), o (-.292, .002, .5520), o (-.286, .020, .5400)], .005, 6)
		beam (an, on (o, .001, .0230), .058, .0085, .4635, .4900, .001)          # the arm in to the link's side, the jaw below it
		beam (an, on (o, .0215, -.0270), .013, .108, .4635, .4730, .001)
		beam (an, on (o, .0005, -.0120), .044, .064, .4635, .4730, .001)
		beam (rd, on (o, -.0165, -.0620), .007, .030, .4640, .4725, .001); turned (mi, on (o, -.0165, -.0400), [(.0050, .4730), (.0050, .4750), (.003, .4756)], 'plate', 10)

def magazine (M, side):
	"""what a stack stands in: the tray that lifts it, two pairs of posts it climbs, each with its rack; drawn folded, the tray at the bottom"""
	top, f = At (R.link (side, W.K)), At (R.link (side, 1)); t = 'Tray' + side; an, mi, dk, wh = (M (n, t) for n in ('anod', 'milled', 'anodark', 'polyw'))
	for k, (a, c) in enumerate (W.POSTS):
		beam (an, Fr (f (a, 0, LO - .017), f.n, f.a, f.c), .022, .056, -(c - .0085), c - .0085, .003)
		for x in (-.4235, .4235): beam (wh, f.up (a, x, LO - .007, 1), .050, .050, 0, .0066, .002)
		for e in (1, -1):
			for s in (1, -1): beam (an, Fr (f (a + s * .0245, e * (c - .010), LO - .017), f.n, f.a, f.c * e), .022, .007, 0, .017, .001)
			turned (dk, Fr (f (a - .050, e * (c - .070), LO - .017), f.n, f.a * -1, f.c * e), [(.011, 0), (.011, .050), (.007, .053), (.007, .062)], 'plate', 12)          # (its climbing drive)
		for e in (1, -1):          # its catches: at the top they snap onto the rail's hangers, and the posts can go
			for s in (1, -1): beam (an, Fr (f (a + s * .054, e * .4745, LO - .019), f.a, f.n, f.c * e), .014, .012, -.030, .0275, .001); beam (an, Fr (f (a + s * .040, e * .446, LO - .019), f.a, f.n, f.c * e), .040, .012, -.004, .004, .001)
		p = 'Post%s%d' % (side, k); pa, pm, pd = M ('white', p), M ('milled', p), M ('anodark', p); d = -1 if k == 0 else 1
		for e in (1, -1):
			q = Fr (top (a, e * c, W.POST_N), top.a, top.c, -top.n); beam (pa, q, .038, .011, .012, W.POST_LEN, .002); turned (pm, Fr (top (a, e * c - .0055, W.POST_N), top.a, top.n, top.c), [(.019, 0), (.019, .011)], 'plate', 16)
			for y in np.arange (.05, W.POST_LEN - .05, .024): flat (pd, Fr (q (0, -e * .0055, y), top.a, -top.n, top.c * -e), .020, .011, .0005)
		beam (pa, Fr (top (a + d * .027, 0, W.POST_N - W.POST_LEN + .009), top.a, top.n, top.c), .016, .016, -c - .0055, c + .0055, .002)
	bar_ (an, f (W.POSTS[0][0], 0, LO - .017), f (W.POSTS[1][0], 0, LO - .017), .07, .020, f.n, .004)
MS, MC = (.232, .207, .182, .157, .132), (.300, .272, .244, .216, .188)          # the mast's stages: half their depth and width
MB, MTOP = -.505, .955
def mast (M):
	for k in range (W.STAGES):
		p = 'Mast%d' % k if k else 'Body'; s, c = MS[k], MC[k]; y0, y1 = MB + (.018 + .003 * k if k else 0), MTOP + .008 * k; H = y1 - y0; an, dk, mi, wh = M ('anod', p), M ('anodark', p), M ('milled', p), M ('white', p); q = lambda x, y, z: A3 (x, y, W.Z0 + z)
		for u in (1, -1):
			for v in (1, -1):          # corner posts: angles
				x0, z0, l, t = c, s, .046, .013; solid (wh if k % 2 == 0 else an, [[q (u * a, y, v * b) for a, b in ((x0, z0), (x0 - l, z0), (x0 - l, z0 - t), (x0 - t, z0 - t), (x0 - t, z0 - l), (x0, z0 - l))] for y in (y0, y1)], 'plate')
		f = Fr (q (0, 0, 0), X, Z, Y)
		for y, h in [(y0, .05), (y1 - .055, .055)]: hoop (an, f, 2 * c + .002, 2 * s + .002, .008, [(.013, y), (0, y), (0, y + h), (.013, y + h), (.013, y)], 1)          # collars
		n = 4; Y_ = np.linspace (y0 + .05, y1 - .055, n + 1)
		for j in range (n):
			a, b = Y_[j], Y_[j + 1]
			for v in (1, -1):
				for d in (1, -1): rod (dk, q (-d * (c - .03), a, v * (s - .0065)), q (d * (c - .03), b, v * (s - .0065)), .0060, 6); rod (dk, q (v * (c - .0065), a, -d * (s - .03)), q (v * (c - .0065), b, d * (s - .03)), .0060, 6)
				if j: bar_ (an, q (-(c - .02), a, v * (s - .0065)), q (c - .02, a, v * (s - .0065)), .012, .018, Y, .002); bar_ (an, q (v * (c - .0065), a, -(s - .02)), q (v * (c - .0065), a, s - .02), .012, .018, Y, .002)
		fast (M, [q (u * (c - .023), y, v * (s + .001)) for u in (1, -1) for v in (1,) for y in np.linspace (y0 + .025, y1 - .027, 5)], Z, 'hexa', .013, part=p); fast (M, [q (u * (c - .023), y, -(s + .001)) for u in (1, -1) for y in np.linspace (y0 + .025, y1 - .027, 5)], -Z, 'hexa', .013, part=p)
		pw = M ('polyw', p)          # slide pads: at its foot on the stage outside it, at its head on the one inside
		for u in (1, -1):
			for v in (1, -1):
				if k: D = MC[k - 1] - c - .0142, MS[k - 1] - s - .0142; beam (pw, Fr (q (u * c, y0 + .026, v * (s - .008)), Z, Y, X * u), .020, .040, -.002, D[0], .001); beam (pw, Fr (q (u * (c - .008), y0 + .026, v * s), X, Y, Z * v), .020, .040, -.002, D[1], .001)
				if k < W.STAGES - 1: D = c - MC[k + 1] - .0125, s - MS[k + 1] - .0125; beam (pw, Fr (q (u * (c - .012), y1 - .030, v * (MS[k + 1] - .013)), Z, Y, X * -u), .020, .034, -.002, D[0] - .0015, .001); beam (pw, Fr (q (u * (MC[k + 1] - .013), y1 - .030, v * (s - .012)), X, Y, Z * -v), .020, .034, -.002, D[1] - .0015, .001)
		r = (.098, .087, .076, .065, .054)[k]; turned (M (('he', 'milled')[k % 2], p), Fr (q (0, y0 + .02, 0), X, Z, Y), [(r - .003, 0), (r, .004), (r, H - .06), (r + .004, H - .055), (r + .004, H - .02), (r - .003, H - .017)], 'plate', 24, (0, 0))          # the trunk: power and coolant for the ring go up in it
		if k: plate (M, 'mast', Fr (q (0, y1 - .028, s + .0014), -X, Y, Z), .085, p) if k == 4 else None
	p = 'Mast4'; b = Fr (A3 (0, MTOP + .036, W.Z0), X, Z, Y); slab (M ('anod', p), b, 2 * MC[4], 2 * MS[4], 0, .014, 'plate', .01, .003, 1, 1); turned (M ('white', p), b, [(.125, .012), (.125, .020), (.170, .052), (.186, .054)], 'plate', 32, (0, 0)); turned (M ('milled', p), b, [(.186, .054), (.190, .057), (.190, .079), (.186, .082), (.11, .082)], 'plate', 40, (0, 0))
BR = .056, .046, .037, .028          # a boom's tubes
def booms (M):
	for side, s in (('R', 1), ('L', -1)):
		x, y = s * W.BOOM[0], W.BOOM[1]; c = 'Boom%sC' % side; an, mi, dk = M ('anod', c), M ('milled', c), M ('anodark', c)
		# the carriage on its two rails: a yoke with the pivot, a drive
		for z in (.185, -.185):
			beam (an, Fr (A3 (s * .815, y + .05, W.Z0 + z), Z, Y, X * s), .060, .26, -.036, .036); 
			lug (an, Fr (A3 (x, y, W.Z0 + z), X * s, Y, Z), [(.13, -.075), (.13, .165)], (0, 0), .042, .024)
			turned (mi, Fr (A3 (x, y, W.Z0 + z + .014 * np.sign (z)), X, Y, Z * np.sign (z)), [(.030, 0), (.030, .006), (.018, .010), (.018, .016), (0, .016)], 'plate', 16)
		beam (an, Fr (A3 (s * .815, y + .05, W.Z0), Y, Z, X * s), .17, .35, -.020, .012); turned (mi, Fr (A3 (x, y, W.Z0 - .185), X, Y, Z), [(.022, 0), (.022, .37)], 'plate', 16)
		turned (M ('white', c), Fr (A3 (s * .775, y + .125, W.Z0 - .10), X, Y, Z), [(.030, 0), (.034, .004), (.034, .13), (.026, .136), (.026, .20), (.022, .204)], 'plate', 18, (1, 1)); plate (M, 'boom', Fr (A3 (s * .7945, y + .045, W.Z0), Z * s, Y, -X * s), .10, c)
		for k in range (4):
			p = 'Boom%s%d' % (side, k); r = BR[k]; wh, an, mi, dk = M ('white', p), M ('anod', p), M ('milled', p), M ('anodark', p); y0, y1 = y + (.035 if k == 0 else .05 + .006 * k), y + W.BOOM_LEN - (.075, .062, .049, .036)[k]
			for z in (.11, -.11):
				f = Fr (A3 (x, 0, W.Z0 + z), X, Z, Y); turned (wh if k % 2 == 0 else M ('he', p), f, [(r - .005, y0), (r, y0 + .004), (r, y1 - .05)], 'plate', 24, (1, 0)); turned (an, f, [(r, y1 - .062), (r + .007, y1 - .060), (r + .007, y1 - .006), (r + .003, y1), (r - .008, y1)], 'plate', 24, (0, 0))
			beam (an, Fr (A3 (x, y1 - .034, W.Z0), X, Z, Y), .046, .22 - 2 * r + .02, -.022, .022); 
			if k == 0:          # its foot on the pivot; ties between the two tubes
				beam (an, Fr (A3 (x, y - .036, W.Z0), X, Z, Y), .080, .325, 0, .085); 
				for a, b in ((.22, .62), (.62, 1.02), (1.02, 1.42)):
					for d in (1, -1): rod (dk, A3 (x, y + a, W.Z0 + d * .066), A3 (x, y + b, W.Z0 - d * .066), .009, 6)
				for a in (.22, .62, 1.02): beam (an, Fr (A3 (x, y + a, W.Z0), X, Z, Y), .030, .13, -.014, .014, .003)
			if k == 3:          # the head: two plungers for the link's cups
				for z in (.11, -.11): turned (mi, Fr (A3 (x, y1, W.Z0 + z), X, Z, Y), [(.022, -.004), (.022, .010), (.034, .014), (.034, .022), (.028, .030), (.016, .036), (0, .036)], 'plate', 18, (0, 1))

# ---------------------------------------------------------------- what stays in the bay

FL, DK = -.545, -.485          # the bay's floor; the base's top
def tank (M, o, r, l, mt, straps=3, name=None, s=1):
	"""a cold tank along z, its middle at o: domed, blanketed, held by straps on two saddles; s: which way its plate looks"""
	x, y, z = o; d = r * .55; f = Fr (A3 (x, y, z - l / 2), X, Y, Z); D = [(r * math.sin (q), d * (1 - math.cos (q))) for q in np.linspace (.18, math.pi / 2, 7)]; turned (M (mt), f, D + [(r, l * .33), (r * .996, l * .5), (r, l * .67)] + [(a, l - b) for a, b in D[::-1]], 'plate', 36, (1, 1))
	for k in range (straps): z_ = d + .03 + (l - 2 * d - .06) * k / max (1, straps - 1); turned (M ('milled'), f, [(r + .0005, z_ - .016), (r + .0032, z_ - .015), (r + .0032, z_ + .015), (r + .0005, z_ + .016)], 'plate', 36, (0, 0)); slab (M ('anod'), Fr (f (0, r + .002, z_), Z, X, Y), .040, .060, 0, .014, 'plate', .005, .002, 1, 2)
	for q, t in ((0, -1), (l, 1)): g = Fr (f (0, 0, q), X * t, Y, Z * t); turned (M ('anod'), g, [(r * .36, -.012), (r * .36, .004), (r * .33, .007), (r * .16, .008), (r * .15, .020), (r * .10, .022), (0, .022)], 'plate', 24, (0, 1)); fast (M, [g (r * .29 * math.cos (a), r * .29 * math.sin (a), .0074) for a in np.arange (8) * math.pi / 4], g.z, 'torx', .009)
	if name: q = 11; a, b, c, h, mm = PLATES[name]; w = .15; ht = w * h / c; g = M ('warp'); T_ = np.linspace (-ht / 2, ht / 2, 6) / r; at = math.radians (50); P = [[f (-s * (r + .0012) * math.cos (at - t), (r + .0012) * math.sin (at - t), l * .5 + v) for v in (-w / 2 * s, w / 2 * s)] for t in T_]; sheet (g, P, [[((a + c * u) / SW, (b + h * k / 5) / SH) for u in (0, 1)] for k in range (6)], A3 (-s, 1, 0))
def saddle (M, x, y, z, r, foot):
	"""a cradle under a tank at height y, on a foot"""
	al = M ('anod'); q = [(math.cos (a), math.sin (a)) for a in np.linspace (math.pi * 1.12, math.pi * 1.88, 9)]; solid (al, [[A3 (x + (r + .004) * a, y + (r + .004) * b, z + t) for a, b in q] + [A3 (x + a * r * .99, foot, z + t) for a in (.8, -.8)] for t in (-.018, .018)], 'plate')
def wheel (M, x, z, s, i):
	"""a flywheel unit, its axis upright: the vacuum housing, its flange, the motor on top, the leads"""
	r = .196; y = DK + .012; f = Fr (A3 (x, y, z), X, Z, Y); an, mi, dk, wh = M ('anod'), M ('milled'), M ('anodark'), M ('white')
	turned (wh, f, [(r * .86, 0), (r * .93, .006), (r * .95, .02), (r * .95, .150), (r * .93, .158)], 'plate', 44, (1, 0)); turned (an, f, [(r * .93, .156), (r * 1.0, .160), (r * 1.0, .182), (r * .985, .186), (r * 1.0, .190), (r * 1.0, .212), (r * .93, .216)], 'plate', 44, (0, 0)); turned (wh, f, [(r * .93, .214), (r * .95, .222), (r * .95, .345), (r * .90, .372), (r * .74, .392), (r * .50, .400)], 'plate', 44, (0, 0))
	bolts (mi, [f (r * .975 * math.cos (a), r * .975 * math.sin (a), .212) for a in np.arange (16) * math.pi / 8], Y, .0065)
	for a in np.arange (8) * math.pi / 4 + .2: d = f.x * math.cos (a) + f.y * math.sin (a); solid (wh, [[f.o + d * (r * q) + np.cross (Y, d) * t + Y * h for t in (-.006, .006)] + [f.o + d * (r * q2) + np.cross (Y, d) * t + Y * h2 for t in (.006, -.006)] for q, h, q2, h2 in ((.96, .25, .90, .25), (.96, .34, .90, .34), (.72, .405, .70, .385), (.52, .412, .52, .39))], 'plate')
	turned (dk, f, [(r * .52, .396), (r * .52, .410), (r * .46, .414), (r * .46, .470), (r * .42, .478), (r * .20, .480), (r * .20, .492), (0, .492)], 'plate', 32, (0, 1)); [turned (an, f, [(r * .46, .420 + .012 * k), (r * .50, .421 + .012 * k), (r * .50, .425 + .012 * k), (r * .46, .426 + .012 * k)], 'plate', 32, (0, 0)) for k in range (4)]
	b = Fr (A3 (x - s * r * .962, y + .085, z), Z * s, Y, -X * s); 
	q = 7; w, a, c0, cw, ch, _ = .15, *PLATES['wheel']; T_ = np.linspace (-w / 2, w / 2, q) / (r * .95); P = [[f (-s * (r * .95 + .0012) * math.cos (t), (r * .95 + .0012) * math.sin (t) * s, h) for t in T_] for h in (.080 + w * ch / cw / 2 + .01, .080 - w * ch / cw / 2 + .01)]; sheet (M ('warp'), P, [[((a + cw * k / (q - 1)) / SW, (c0 + ch * v) / SH) for k in range (q)] for v in (0, 1)], A3 (-s, 0, 0))
	return f
def power (M, x, z0, z1, s, y0, y1):
	"""the power conditioner: a box with its cooling fins on top, covers, connectors, busbars"""
	w = .40; zc, l = (z0 + z1) / 2, z1 - z0; wh, an, dk, mi, cu = M ('white'), M ('anod'), M ('anodark'), M ('milled'), M ('copper'); box (wh, (x - w / 2, y0, z0), (x + w / 2, y1, z1), .012, .006, 2); t = Fr (A3 (x, y1, zc), Z, X, Y)
	slab (an, on (t, -l * .20, 0), l * .52, w - .05, 0, .012, 'plate', .008, .002, 1, 2); n = 15; [slab (an, on (t, -l * .20, (k - (n - 1) / 2) * (w - .08) / n, .011), l * .50, .0035, 0, .048, 'plate', .001, .0008, 1, 1) for k in range (n)]
	slab (dk, on (t, l * .28, 0), l * .36, w - .05, 0, .014, 'plate', .010, .002, 1, 2); fast (M, [on (t, l * .28, 0) (a, b, .014) for a, b in frame_line (l * .36, w - .05, .012, .11)], Y, 'torx', .010, up=Z); plate (M, 'hv', Fr (t (l * .28, .055 * s, .0145), Z * s, X * -s, Y), .19)
	for k in range (3): c = on (t, l * .28 + (k - 1) * .085, -.095 * s, .013); turned (M ('orange'), c, [(.022, 0), (.022, .012), (.016, .016), (.016, .034), (.012, .038)], 'plate', 18); turned (cu, c, [(.008, .036), (.008, .056), (.005, .058)], 'plate', 12)
	f = Fr (A3 (x - s * w / 2, (y0 + y1) / 2, zc), Z * s, Y, -X * s); plate (M, 'pcu', on (f, 0, 0, .0002), .19); [plug (M, on (f, a, -.05, 0), .020, k) for a, k in ((-.20, None), (.20, 'red'))]
	return t
def frame (M, z, s, tops):
	"""an upright frame at z: posts inboard and at the wall, beams at the heights `tops`, braces"""
	an, dk, mi = M ('anod'), M ('anodark'), M ('milled'); x0, x1 = s * .510, s * .915
	for x in (x0, x1): bar_ (an, A3 (x, DK, z), A3 (x, max (tops), z), .036, .046, Z, .004)
	for y in tops: bar_ (an, A3 (x0, y - .02, z), A3 (x1, y - .02, z), .040, .036, Y, .004); fast (M, [A3 (x + a, y, z) for x in (x0 + s * .03, x1 - s * .03) for a in (0,)], Y, 'hexa', .015, up=Z)
	Q = [DK, *sorted (tops)]; [rod (dk, A3 (x0, a + .02, z), A3 (x1, b - .04, z), .010, 8) for a, b in zip (Q, Q[1:]) if b - a > .15]
	for x in (x0, x1): box (mi, (x - .034, DK - .002, z - .045), (x + .034, DK + .012, z + .045), .005, .003, 1); fast (M, [A3 (x + a, DK + .012, z + b) for a in (-.022, .022) for b in (-.034, .034)], Y, 'hexa', .013, up=Z)
def guides (M):
	"""what holds the folded links: posts on both sides of each stack with sliding pads, and the snubbers under it"""
	an, dk, wh = M ('anod'), M ('anodark'), M ('polyw'); top = 1.10
	for z in (W.Z0 + .62, W.Z0 + 1.75, W.Z0 - .62, W.Z0 - 1.75):
		for s in (1, -1):
			x = s * .492; bar_ (an, A3 (x, DK, z), A3 (x, top, z), .014, .060, Z, .003); slab (wh, Fr (A3 (s * .4850, (DK + top) / 2 + .06, z), Z, Y, -X * s), .044, top - DK - .20, 0, .0065, 'plate', .004, .002, 1, 1)
		b = R.link ('R', 1)[0][1] + LO + .005; [box (wh, (x - .045, b - .034, z - .05), (x + .045, b - .006, z + .05), .010, .006, 2) for x in (-.36, .36)]; [turned (dk, Fr (A3 (x, DK, z), X, Z, Y), [(.030, 0), (.030, .008), (.018, .012), (.018, b - .034 - DK)], 'plate', 18, (0, 0)) for x in (-.36, .36)]
		bar_ (an, A3 (-.49, DK + .02, z), A3 (.49, DK + .02, z), .05, .04, Y, .005)
def stores (M):
	an, dk, mi, wh, cu, he, orng, ru, al = (M (n) for n in ('anod', 'anodark', 'milled', 'white', 'copper', 'he', 'orange', 'rubber', 'alu')); T1, T2 = .075, .640
	# the base: two sills on the bay's hard points, cross beams, a honeycomb deck, the mast's foot
	for s in (1, -1):
		for x in (.545, .880): bar_ (al, A3 (s * x, -.518, 2.80), A3 (s * x, -.518, -1.97), .060, .054, Y, .006)
		for z in (2.70, 1.78, 1.02, -.22, -1.08, -1.86): box (mi, (s * .575, -.5505, z - .055), (s * .665, -.530, z + .055), .008, .004, 2); fast (M, [A3 (s * .62 + a, -.4908, z + b) for a in (-.025, .025) for b in (-.03, .03)], Y, 'hexa', .016, up=Z)
	for z in (2.78, 2.15, 1.45, .70, .10, -.60, -1.30, -1.95): bar_ (al, A3 (-.85, -.518, z), A3 (.85, -.518, z), .050, .046, Y, .005)
	for z0, z1 in ((2.75, .73), (.07, -1.92)):
		for s in (1, -1): f = Fr (A3 (s * .713, -.493, (z0 + z1) / 2), Z, X, Y); slab (M ('wall'), f, z0 - z1, .275, 0, .008, 'plate', .01, .002, 1, 1)
		f = Fr (A3 (0, -.500, (z0 + z1) / 2), Z, X, Y); slab (M ('wall'), f, z0 - z1, 1.02, 0, .010, 'plate', .01, .002, 1, 1); fast (M, [f (a, b, .010) for a, b in frame_line (z0 - z1, 1.02, .02, .24)], Y, 'dzus', .018, up=Z)
	box (an, (-.46, -.545, W.Z0 - .29), (.46, -.492, W.Z0 + .29), .02, .008, 2)
	for u in (1, -1):
		for v in (1, -1): solid (an, [[A3 (u * (.300 + a), y, W.Z0 + v * (.205 + t)) for a, y in ((0, -.495), (.125, -.495), (.125, -.480), (.020, -.26), (0, -.26))] for t in (0, .014)], 'plate'); solid (an, [[A3 (u * (.250 + t), y, W.Z0 + v * (.232 + a)) for a, y in ((0, -.495), (.05, -.495), (.05, -.485), (.012, -.30), (0, -.30))] for t in (0, .014)], 'plate')
	for s in (1, -1):          # the mast's drives
		g = Fr (A3 (s * .385, -.49, W.Z0 - s * .13), X, Z, Y); slab (an, g, .12, .12, 0, .012, 'plate', .02, .003, 1, 2); turned (wh, g, [(.046, .010), (.046, .070), (.040, .076), (.040, .20), (.034, .206)], 'plate', 24); turned (dk, g, [(.0402, .10), (.043, .102), (.043, .115), (.0402, .117)], 'plate', 24, (0, 0)); pipe (orng, [g (0, 0, .205), g (0, 0, .24), g (s * .05, -s * .03, .22), g (s * .075, -s * .05, .05), g (s * .075, -s * .05, .0)], .007, 6)
	guides (M)
	for s in (1, -1):          # the booms' rails, tied to the base and to the frames beside them
		for z in (.185, -.185):
			bar_ (mi, A3 (s * .885, DK - .01, W.Z0 + z), A3 (s * .885, 1.235, W.Z0 + z), .048, .040, X, .004); bar_ (dk, A3 (s * .861, DK + .05, W.Z0 + z), A3 (s * .861, 1.20, W.Z0 + z), .010, .014, X, .001)
		for y in (.20, .70, 1.225): bar_ (an, A3 (s * .900, y, W.Z0 - .21), A3 (s * .900, y, W.Z0 + .21), .030, .040, Y, .004)
		for d in (1, -1): rod (dk, A3 (s * .905, .22, W.Z0 - d * .17), A3 (s * .905, .69, W.Z0 + d * .17), .009, 6); rod (dk, A3 (s * .905, -.46, W.Z0 - d * .17), A3 (s * .905, .19, W.Z0 + d * .17), .009, 6)
	x = .713
	for s in (1, -1):
		for z in (2.76, 1.80, .72): frame (M, z, s, (T1, T2))
		for z in (.08, -.95, -1.93): frame (M, z, s, (T1, T2))
		for z0, z1 in ((.74, 2.74), (-1.91, .06)):
			for q in (.510, .915): [bar_ (an, A3 (s * q, y - .02, z0), A3 (s * q, y - .02, z1), .030, .036, Y, .004) for y in (T1, T2)]
		# below, ahead: two flywheels; a cold tank before them
		w = [wheel (M, s * x, z, s, i) for i, z in enumerate ((.965, 1.455))]
		tank (M, (s * x, -.265, 2.27), .190, .90, 'he', 3, 'cold', s); [saddle (M, s * x, -.265, z, .190, DK) for z in (2.02, 2.52)]
		# above them the power conditioner, then the big cold tanks
		t = power (M, s * x, .80, 1.72, s, T1 + .004, .43)
		tank (M, (s * x, .885, 1.90), .197, 1.72, 'blanket', 4, 'cold', s); [saddle (M, s * x, .885, z, .197, T2) for z in (1.30, 1.90, 2.50)]
		tank (M, (s * x, .315, 2.27), .190, .90, 'foil', 3, 'coolant', s); [saddle (M, s * x, .315, z, .190, T1) for z in (2.02, 2.52)]
		tank (M, (s * x, .885, -.93), .197, 1.86, 'blanket', 4, 'cold', s); [saddle (M, s * x, .885, z, .197, T2) for z in (-.32, -.93, -1.55)]
		tank (M, (s * x, -.265, -1.43), .190, .90, 'he', 3, 'cold', s); [saddle (M, s * x, -.265, z, .190, DK) for z in (-1.18, -1.68)]
		tank (M, (s * x, .315, -1.43), .190, .90, 'foil', 3, 'coolant', s); [saddle (M, s * x, .315, z, .190, T1) for z in (-1.18, -1.68)]
		# behind the booms: the cryocooler, its compressor above, the pump that takes heat to the ship's loop
		f = Fr (A3 (s * x, DK + .012, -.24), X, Z, Y); turned (wh, f, [(.150, 0), (.158, .008), (.158, .10), (.150, .112), (.150, .30), (.135, .335), (.08, .352)], 'plate', 36); turned (an, f, [q for k in range (7) for q in ((.150, .125 + .024 * k), (.176, .127 + .024 * k), (.176, .131 + .024 * k), (.150, .133 + .024 * k))], 'plate', 36, (0, 0)); turned (mi, f, [(.070, .345), (.070, .40), (.050, .41), (.050, .46), (0, .465)], 'plate', 24)
		f = Fr (A3 (s * x, DK + .012, -.66), X, Z, Y); slab (an, f, .30, .30, 0, .02, 'plate', .02, .004, 1, 2); turned (dk, f, [(.115, .018), (.125, .03), (.125, .13), (.115, .15), (.075, .158), (.075, .33), (.068, .34)], 'plate', 32); turned (mi, f, [(.127, .070), (.135, .072), (.135, .086), (.127, .088)], 'plate', 32, (0, 0)); [turned (an, f, [(.075, .19 + .022 * k), (.090, .192 + .022 * k), (.090, .195 + .022 * k), (.075, .197 + .022 * k)], 'plate', 28, (0, 0)) for k in range (6)]
		box (wh, (s * x - .19, T1 + .004, -.86), (s * x + .19, .40, -.02), .012, .006, 2); t2 = Fr (A3 (s * x, .40, -.44), Z, X, Y); slab (an, t2, .78, .32, 0, .010, 'plate', .010, .002, 1, 2); fast (M, [t2 (a, b, .010) for a, b in frame_line (.78, .32, .014, .125)], Y, 'dzus', .018, up=Z); f = Fr (A3 (s * (x - .19), .24, -.44), Z * s, Y, -X * s); plate (M, 'coolant', on (f, .10, .06, .0002), .16); [plug (M, on (f, a, -.06, 0), .020, k) for a, k in ((-.24, 'blue'), (-.12, None), (.24, None))]; [latch (M, 'Body', on (f, a, .10, .0002), .016) for a in (-.34, .34)]
		# pipes: from the tanks along the inner edge to the mast's trunk; the high voltage in its trunking to the wheels
		X_ = lambda v: s * v
		pipe (he, [A3 (X_ (x), .885, 1.03), A3 (X_ (x), .885, .94), A3 (X_ (.60), .80, .80), A3 (X_ (.525), .55, .665), A3 (X_ (.515), .0, .655), A3 (X_ (.50), -.40, .650), A3 (X_ (.42), -.455, .640), A3 (X_ (.33), -.462, .62)], .017, 12, 6); pipe (he, [A3 (X_ (x), .885, .02), A3 (X_ (x), .885, .08), A3 (X_ (.60), .80, .11), A3 (X_ (.525), .55, .135), A3 (X_ (.515), .0, .145), A3 (X_ (.50), -.40, .150), A3 (X_ (.42), -.455, .160), A3 (X_ (.33), -.462, .18)], .017, 12, 6)
		for y, mt, r in ((.655, 'he', .013), (.690, 'orange', .011)): q = X_ (.520 if mt == 'he' else .517); [pipe (M (mt), [A3 (q, y, z0), A3 (q, y, (z0 + z1) / 2), A3 (q, y, z1)], r, 10, 3) for z0, z1 in ((2.70, .76), (.05, -1.90))]
		for z in (2.4, 1.9, 1.5, 1.1, -.2, -.6, -1.2, -1.7): box (mi, (X_ (.503) - .008, .645, z - .012), (X_ (.503) + .034 * s + .008, .708, z + .012), .003, .002, 1)
		for i, z in enumerate ((.965, 1.455)): pipe (orng, [A3 (X_ (x), DK + .50, z), A3 (X_ (x - .02), -.0, z), A3 (X_ (.60), .03, z + .02), A3 (X_ (.535), .11, z + .04), A3 (X_ (.505), .20, z + .05)], .011, 10, 6); plate (M, 'bus%d' % (i + 1 + (0 if s > 0 else 2)), Fr (A3 (X_ (.4905), .058, z + .12), Z * s, Y, -X * s), .058)
	plate (M, 'title', Fr (A3 (0, -.4895, 2.55), -X, Z, Y), .26); plate (M, 'step', Fr (A3 (0, -.4895, -1.72), X, -Z, Y), .16)

def warp (M):
	keep = Kit.TOL[0]; Kit.TOL[0] = .0007
	stores (M); mast (M); hub (M); booms (M)
	for side in 'RL':
		magazine (M, side); truck (M, side)
		for i in range (1, W.K + 1):
			f = At (R.link (side, i)); n = '%s%d' % (side, i); body (M, n, f, i, side, 'glow%d' % i)
			for e, k in ((1, 'p'), (-1, 'm')): leaf (M, n + k, f, e, 'glow%d' % i)
	Kit.TOL[0] = keep

# what it weighs: kg, z [m] of each thing's middle
MASS = {'base, frames, guides': (500, .40), 'mast': (330, .40), 'hub, magazines': (150, .40), 'links': (24 * 70, .40), 'booms, rails': (190, .40), 'pipes, cables': (100, .40), 'flywheels': (4 * 130, 1.21), 'power conditioners': (190, 1.26),
	'tanks ahead, above': (220, 1.90), 'tanks ahead, below': (240, 2.27), 'tanks behind, above': (230, -.93), 'tanks behind, below': (240, -1.43), 'cryocoolers': (120, -.24), 'pumps': (90, -.66), 'heat exchangers': (100, -.44)}
def weight (): m = sum (a for a, _ in MASS.values ()); return m, sum (a * z for a, z in MASS.values ()) / m
def header (g, mats, move):
	"""DgvWarpMesh.h: what moves, how and when. g: group numbers by name; mats: material numbers; move: the ship's frame to the payload's"""
	parts = {}
	for n, i in g.items (): parts.setdefault (n.split ('_')[0], []).append (i)
	v = lambda p: '{%.4f, %.4f, %.4f}' % tuple (np.asarray (p, float) + move + 0.0); d = lambda p: '{%g, %g, %g}' % tuple (np.asarray (p, float) + 0.0); most = max (len (l) for n, l in parts.items () if n != 'Body')
	P = lambda n: '{{%s}, %d}' % (', '.join (map (str, parts[n])), len (parts[n])); J = lambda at, ax, an: '{%s, %s, %.5f}' % (v (at), d (ax), an); T_ = lambda n: '{%.4f, %.4f}' % W.TIMES[n]
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '', "// The warp drive's moving parts (Meshes/DeltaGliderV/Payloads/warp_drive.msh): groups, hinges, places and times, in its frame, as modelled:", '// folded. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_payloads.py from dgv_warp_ring.py. Do not edit by hand.', '', '#pragma once', '#include "Orbitersdk.h"', '', 'namespace dgvwarp {',
		'struct Part { UINT grp[%d]; UINT n; };' % most, 'struct Hinge { VECTOR3 at, axis; double angle; };     // [rad]', 'struct Leaf { Part part; Hinge hinge; };', 'struct Link { Part part; VECTOR3 pin, axis; Leaf leaf[2]; };     // pin: at its beginning, in the stack; a turn about the axis heads it down', 'struct Magazine { Part tray, post[2], truck; Hinge fold[2]; double out; };     // truck: the carriages that run its links out; out: which way, along z', 'struct Boom { Part carriage, stage[4]; Hinge tilt; double reach; };     // [m] how much longer it gets', 'struct Span { double from, to; };     // shares of the whole way; of one link\'s turn',
		'const int LINKS = %d, STAGES = %d;' % (W.K, W.STAGES - 1), 'const double LIFT = %.4f, FIRST_LIFT = %.4f, BOOM_RISE = %.4f;     // [m] the mast, before the hub turns; the booms\' carriages' % (R.lift, W.FIRST_LIFT, W.BOOM_RISE)]
	o += ['static Part MAST[STAGES] = {%s};' % ', '.join (P ('Mast%d' % k) for k in range (1, W.STAGES)), 'static Part HUB = %s;' % P ('Hub'), 'const Hinge TURN = %s;' % J ((0, 0, W.Z0), (0, 1, 0), math.pi / 2)]
	leaf_ = lambda n, fr, e, k: '{%s, %s}' % (P (n + k), J (*R.leaf (fr, e))); two = lambda n, fr: '{%s, %s}' % (leaf_ (n, fr, 1, 'p'), leaf_ (n, fr, -1, 'm'))
	o += ['static Leaf HUB_LEAF[2] = %s;' % two ('Hub', R.hub ()), 'static Link LINK[2][LINKS] = {     // right, left']
	for s in 'RL': o += ['	{'] + ['		{%s, %s, %s},' % (P ('%s%d' % (s, i)), v (R.pin (s, i)[0]) + ', ' + d (R.pin (s, i)[1]), two ('%s%d' % (s, i), R.link (s, i))) for i in range (1, W.K + 1)] + ['	},']
	o += ['};', 'static Boom BOOM[2] = {'] + ['	{%s, {%s}, %s, %.4f},' % (P ('Boom%sC' % s), ', '.join (P ('Boom%s%d' % (s, k)) for k in range (4)), J (R.boom (s)[0], (0, 0, 1), R.boom (s)[1]), R.boom (s)[2]) for s in 'RL'] + ['};']
	o += ['static Magazine MAGAZINE[2] = {'] + ['	{%s, {%s, %s}, %s, {%s, %s}, %d},' % (P ('Tray' + s), P ('Post%s0' % s), P ('Post%s1' % s), P ('Truck' + s), J (*R.post (s, 0)), J (*R.post (s, 1)), 1 if s == 'R' else -1) for s in 'RL'] + ['};']
	o += ['const double LINK_LENGTH = %.4f, PITCH = %.4f, BEND = %.2f;     // [m] from pin to pin, from link to link in the stack; so much of a place a link runs straight' % (R.L, W.PITCH, W.BEND), 'const double HEADING[LINKS] = {%s};     // [rad] of the ring\'s places, from the feeder on' % ', '.join ('%.6f' % h for h in R.head), 'const Span FEED_AT = {%.6f, %.6f}, SLIDE = {%g, %g}, RISE = {%g, %g}, BACK = {%g, %g};     // BACK: the carriages, for the next link' % (*W.FEED, *W.SLIDE, *W.RISE, *W.BACK)]
	o += ['const Span %s = %s;' % (a, T_ (b)) for a, b in (('POSTS_AT', 'posts'), ('LIFT1_AT', 'lift1'), ('TURN_AT', 'turn'), ('LIFT2_AT', 'lift2'), ('RISE_AT', 'rise'), ('TILT_AT', 'tilt'), ('REACH_AT', 'reach'))] + ['const Span LEAF_AT[LINKS + 1] = {%s};     // the hub\'s, the links\'' % ', '.join (T_ ('leaf%d' % i) for i in range (W.K + 1))]
	C = R._chain (R.head); q = [C[i - 1][0] + C[i - 1][1] * R.L / 2 + C[i - 1][2] * .30 for i in (2, 6, 10)]
	o += ['const UINT GLOW[LINKS + 1] = {%s};     // the materials that shine: the hub\'s, the links\'' % ', '.join (str (mats['glow%d' % i]) for i in range (W.K + 1)), 'const VECTOR3 LIGHT[6] = {%s};     // the open ring\'s light on the ship' % ', '.join (v ((s * a, b, W.Z0)) for s in (1, -1) for a, b in q), 'const double REACH = %.2f;     // [m] from its middle to the open ring\'s far side' % (max (float (np.hypot (o_[0] + R.L, 0)) for o_, _, _ in C) if 0 else 10.75), '', '} // namespace dgvwarp', '']
	return '\n'.join (o)
