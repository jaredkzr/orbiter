# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The airlock between the cabin and the payload bay (dgv_panel.py exports it as page 'lock'): the chamber and the leaves of its two
doors, which draw back into it and slide aside, the inner to the left, the outer to the right. Seen from the cabin and through the
open bay. The openings: the cabin's bulkhead (dgv_panel.py, Surround) and the bay's front wall (dgv_mech.airlock_opening).
In the vessel's frame, metres (x right, y up, z ahead)."""

import math
import numpy as np
from dgv_panel_kit import *
from dgv_seat import Fr, A3, loop, slab, solid, turned, tube, smooth, screw, grid, unit, BACK, FLOOR, PTILE, PS, unplace

IN = dict (y=.640, w=.66, h=1.12, r=.11)          # the inner door's opening (as its frame in dgv_seat.Shell.door)
OUT = dict (y=.305, w=.70, h=1.45, r=.11)          # the outer's, in the bay's front wall
BAYZ = 2.900
X, TOP, LOW = 1.12, 1.250, -.450          # the chamber: half its width, its ceiling, its floor
ZF, ZA = BACK - .052, BAYZ + .062          # its two end walls' faces
MOVES = {'IN_BACK': (0, 0, -.112), 'IN_SLIDE': (-.70, 0, 0), 'OUT_BACK': (0, 0, .092), 'OUT_SLIDE': (.735, 0, 0)}

def ring (d, o, n=8): return [(x, y + d['y']) for x, y in loop (d['w'] + 2 * o, d['h'] + 2 * o, d['r'] + o, n) (0)]
def wall (g, d, z, side, cls='plate'):
	"""an end wall with the door's opening, seen from `side`"""
	q = ring (d, .012); mid = d['y']; k = len (q); m = {}
	def edge (p):          # from the opening's middle through p, out to the wall's edge
		dx, dy = p[0], p[1] - mid; t = min ((X / abs (dx)) if dx else 9e9, ((TOP - mid) / dy) if dy > 0 else ((LOW - mid) / dy) if dy < 0 else 9e9); return (dx * t, mid + dy * t)
	q = sorted (q, key=lambda p: math.atan2 (p[1] - mid, p[0])); cor = [(sx * X, y) for sx in (1, -1) for y in (TOP, LOW)]; ang = lambda p: math.atan2 (p[1] - mid, p[0])
	for i in range (k):
		a, b = q[i], q[(i + 1) % k]; A, B = edge (a), edge (b); P = [a, b, B] + [c for c in cor if (ang (c) - ang (a)) % (2 * math.pi) < (ang (b) - ang (a)) % (2 * math.pi) and c not in (A, B)] + [A]
		P = [A3 (x, y, z) for x, y in P]
		from dgv_seat import emit
		n = np.cross (P[1] - P[0], P[2] - P[0]); emit (g, m, P if n[2] * side < 0 else P[::-1], cls)

class Lock:
	def __init__ (s):
		def g (n, m, tile=None, dens=None):
			q = Grp (n, m)
			if tile: q.tile = tile
			if dens: q.dens, q.cap = dens, 40          # (the shared atlas is full: few texels, for plain metal seen from further off)
			return q
		s.walls, s.trim, s.parts = g ('LockWalls', 'face_plate', PTILE), g ('LockTrim', 'face_strip', PTILE), g ('LockParts', 'parts', None, .06 * PS)
		s.inb, s.inp = g ('DoorInBody', 'face_slate', PTILE), g ('DoorInParts', 'parts', None, .06 * PS)
		s.outb, s.outp = g ('DoorOutBody', 'face_slate', PTILE), g ('DoorOutParts', 'parts', None, .06 * PS)
		s.lamp = g ('LampLock', 'cabinlamp'); s.lamp.uvq = {}
	def frame (s, d, z0, z1, lips):
		"""the opening's lining from face to face, and its raised rims: lips (z, which way they stand out)"""
		R = [[A3 (x, y, z) for x, y in ring (d, .012)] for z in (z0, z1)]; s.band (s.trim, R, d)
		for z, w in lips:
			pr = [(.0125, 0), (.0125, .016), (.017, .021), (.050, .021), (.055, .016), (.057, 0)]; s.band (s.trim, [[A3 (x, y, z + w * h) for x, y in ring (d, o)] for o, h in pr], d, True)
			q = ring (d, .034); n = len (q); ln = np.cumsum ([0] + [math.dist (q[i], q[(i + 1) % n]) for i in range (n)])
			for t in np.arange (.05, ln[-1], .15): i = int (np.searchsorted (ln, t, 'right')) - 1; k = (t - ln[i]) / (ln[i + 1] - ln[i]); a, b = q[i], q[(i + 1) % n]; screw (s.parts, A3 (a[0] + (b[0] - a[0]) * k, a[1] + (b[1] - a[1]) * k, z + w * .021), (0, 0, w), .0055)
	def band (s, g, R, d, out=False):
		"""an open band round the opening: facing its middle, or (out) away from the band's own core"""
		from dgv_seat import emit
		R = np.array (R, float); m = {}; c = A3 (0, d['y'], 0); core = R.mean (0)
		for a, b in zip (R, R[1:]):
			for i in range (len (a)):
				j = (i + 1) % len (a); q = [a[i], b[i], b[j], a[j]]; n = np.cross (q[1] - q[0], q[3] - q[0]) + np.cross (q[2] - q[1], q[3] - q[1]); mid = sum (q) / 4; to = mid - core[[i, j]].mean (0) if out else (c - mid) * (1, 1, 0); emit (g, m, q if n @ to < 0 else q[::-1], 'plate')
	def leaf (s, B, P, d, z0, z1, face, hinge):
		"""a door's leaf from z0 to z1; `face`: the side with its handle's lever (both have one); its window; seal"""
		w, h = d['w'] + .004, d['h'] + .004; mid = Fr ((0, d['y'], (z0 + z1) / 2)); t = (z1 - z0) / 2
		slab (B, mid, w, h, -t, t, 'plate', d['r'] + .002, .006, 3, 8, low=True, caps=(1, 1))
		for sd in (1, -1):
			f = Fr ((0, d['y'], (z1 if sd > 0 else z0)), (sd, 0, 0), (0, 1, 0), (0, 0, sd)); W = d['win']
			lo, hi = -h / 2 + .055, W - .16; slab (B, Fr (f (0, (lo + hi) / 2, -.001), f.x, f.y, f.z), w - .16, hi - lo, 0, .0075, 'plate', .035, .004, 3, 6)
			for k in range (3): slab (B, Fr (f (0, lo + (hi - lo) * (k + 1) / 4, .006), f.x, f.y, f.z), w - .23, .030, 0, .006, 'plate', .012, .003, 2, 4)
			v = Fr (f (0, W, 0), f.x, f.y, f.z); turned (P, v, [(.112, -.002), (.112, .010), (.107, .015), (.092, .015), (.085, .011), (.083, .002)], 'frame', 48, (0, 0)); turned (P, v, [(.0835, .0025), (.02, .0030)], 'lens', 48)
			for i in range (12): a = math.pi / 6 * (i + .5); screw (P, v (.0995 * math.cos (a), .0995 * math.sin (a), .015), f.z, .0042)
			# handle, on the edge that opens first (the same place on both sides)
			hx = hinge * (w / 2 - .090) * sd; q = Fr (f (hx, W - .30, .0065), f.x, f.y, f.z); slab (P, q, .062, .150, -.004, .007, 'frame', .014, .003); turned (P, Fr (q (0, .030, .007), f.x, f.y, f.z), [(.019, 0), (.0185, .012), (.013, .014), (.013, .034), (.010, .036)], 'steel', 24)
			e = -1 if hx > 0 else 1; tube (P, smooth ([q (0, .030, .033), q (e * .020, .030, .037), q (e * .060, .029, .038), q (e * .120, .026, .038), q (e * .142, .025, .036)], 5), [.0105] * 6 + [.0098] * 14 + [.0085], 'steel', 14)
			for x, y in ((-.021, -.063), (.021, -.063), (-.021, .063), (.021, .063)): screw (P, q (x, y, .007), f.z, .0035)
		rg = [A3 (x, y, (z0 + z1) / 2) for x, y in [(x, y + d['y']) for x, y in loop (w + .008, h + .008, d['r'] + .006, 8) (0)]]; tube (P, rg, .0090, 'rubber', 10, closed=True)
	def chamber (s):
		W, T, P = s.walls, s.trim, s.parts
		wall (W, IN, ZF, -1); wall (W, OUT, ZA, 1)
		for sx in (1, -1): grid (W, [[A3 (sx * X, y, z) for z in np.linspace (ZA, ZF, 4)] for y in np.linspace (LOW, TOP, 6)], 'plate', (-sx, 0, 0))
		xs = np.linspace (-X, X, 7); grid (W, [[A3 (x, TOP, z) for z in (ZA, ZF)] for x in xs], 'plate', (0, -1, 0)); grid (W, [[A3 (x, LOW, z) for z in (ZA, ZF)] for x in xs], 'plate', (0, 1, 0))
		s.frame (IN, BACK + .001, ZF - .001, [(ZF, -1)]); s.frame (OUT, BAYZ - .001, ZA + .001, [(ZA, 1), (BAYZ, -1)])
		# the bay side: a plate that closes the cut in the bay's wall round the opening's corners
		q = ring (OUT, .012); o = [(sx * (OUT['w'] / 2 + .062), OUT['y'] + sy * (OUT['h'] / 2 + .062)) for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1))]; from dgv_seat import emit; m = {}; n = len (q) // 4
		for k in range (4):
			arc = q[k * n:(k + 1) * n]
			for a, b in zip (arc, arc[1:]): V = [A3 (*a, BAYZ - .001), A3 (*b, BAYZ - .001), A3 (*o[k], BAYZ - .001)]; c = np.cross (V[1] - V[0], V[2] - V[0]); emit (T, m, V if c[2] > 0 else V[::-1], 'plate')
			a, b = arc[-1], q[((k + 1) * n) % len (q)]; V = [A3 (*a, BAYZ - .001), A3 (*b, BAYZ - .001), A3 (*o[(k + 1) % 4], BAYZ - .001), A3 (*o[k], BAYZ - .001)]; c = np.cross (V[1] - V[0], V[2] - V[0]); emit (T, m, V if c[2] > 0 else V[::-1], 'plate')
		# steps up to the cabin's door, with rubber treads
		sill = IN['y'] - IN['h'] / 2; n = 2; rise = (sill - LOW) / (n + 1)
		for i in range (n):
			z1 = ZF - .002; z0 = z1 - .21 * (n - i); y = LOW + rise * (i + 1); slab (T, Fr ((0, LOW, (z0 + z1) / 2), (1, 0, 0), (0, 0, 1), (0, 1, 0)), .58, z1 - z0, 0, y - LOW, 'plate', .02, .008)
			for k in range (4): slab (P, Fr ((0, y, z0 + .035 + k * .042), (1, 0, 0), (0, 0, 1), (0, 1, 0)), .50, .022, -.001, .003, 'rubber', .004, .0012, 1, 2)
		for x0, x1 in ((-X + .02, -.32), (.32, X - .02), (-.31, .31)):          # floor plates
			z1 = ZF - .02 if abs (x0 + x1) > .1 else ZF - .44; z0 = ZA + .02; r = Fr (((x0 + x1) / 2, LOW, (z0 + z1) / 2), (1, 0, 0), (0, 0, 1), (0, 1, 0)); slab (T, r, x1 - x0, z1 - z0, -.002, .006, 'plate', .012, .002)
			for a in (-1, 1):
				for b in (-1, 1): screw (P, r (a * ((x1 - x0) / 2 - .03), b * ((z1 - z0) / 2 - .03), .006), (0, 1, 0), .0055)
		zm = (ZA + ZF) / 2; L = ZF - ZA
		for sx in (1, -1):
			f = Fr ((sx * X, 0, zm), (0, 0, sx), (0, 1, 0), (-sx, 0, 0))
			for y0, y1 in ((-.42, .10), (.13, .62), (.65, 1.20)):          # lockers and panels along the side walls
				r = Fr (f (0, (y0 + y1) / 2, 0), f.x, f.y, f.z); slab (s.walls, r, L - .10, y1 - y0, -.001, .012, 'plate', .025, .005, 3, 6); slab (T, Fr (r (0, 0, .011), f.x, f.y, f.z), L - .22, y1 - y0 - .12, 0, .004, 'plate', .02, .002, 2, 5)
				for a in (-1, 1):
					for b in (-1, 1): screw (P, r (a * (L / 2 - .075), b * ((y1 - y0) / 2 - .025), .012), f.z, .0055)
				if y1 < .7: slab (P, Fr (r (0, (y1 - y0) / 2 - .10, .015), f.x, f.y, f.z), .11, .034, 0, .010, 'frame', .012, .003); slab (P, Fr (r (0, (y1 - y0) / 2 - .10, .025), f.x, f.y, f.z), .085, .014, -.004, .004, 'steel', .005, .002)          # (their latches)
			e = lambda y, h: f (.0, y, h); tube (P, smooth ([e (.70, .012), e (.70, .052), e (.725, .062), e (1.125, .062), e (1.15, .052), e (1.15, .012)], 5), .0125, 'steel', 12)          # a grab rail upright
			for y in (.70, 1.15): turned (P, Fr (e (y, .015), f.x, f.y, f.z), [(.028, 0), (.028, .005), (.022, .008), (.012, .008)], 'frame', 20)
			for z in (ZA + .035, ZF - .035): tube (P, [A3 (sx * (X - .035), y, z) for y in (LOW + .01, TOP - .01)], .013, 'steel', 10)          # (pipes in its corners)
		# beside each door, on the chamber's side, its valve: a wheel on a body
		for d, z, w, x in ((IN, ZF, -1, .56), (OUT, ZA, 1, -.60)):
			f = Fr ((x, .72, z), (w, 0, 0), (0, 1, 0), (0, 0, w)); slab (T, f, .17, .30, -.001, .030, 'plate', .02, .006); g = Fr (f (0, -.055, .030), f.x, f.y, f.z); turned (P, g, [(.030, 0), (.030, .012), (.013, .016), (.013, .042), (.018, .044), (.018, .052), (.010, .054)], 'steel', 24)
			tube (P, [g (.052 * math.cos (a), .052 * math.sin (a), .046) for a in np.arange (24) * math.pi / 12], .0075, 'red', 10, closed=True)
			for a in (0, 2 * math.pi / 3, 4 * math.pi / 3): tube (P, [g (.010 * math.cos (a), .010 * math.sin (a), .046), g (.050 * math.cos (a), .050 * math.sin (a), .046)], .0052, 'steel', 8)
			g = Fr (f (0, .080, .030), f.x, f.y, f.z); turned (P, g, [(.050, 0), (.050, .016), (.046, .020), (.040, .020), (.038, .014)], 'frame', 36, (0, 0)); turned (P, g, [(.0385, .0145), (.01, .0150)], 'lens', 36)          # (and its gauge)
			for a in (-1, 1):
				for b in (-1, 1): screw (P, f (a * .068, b * .133, .030), f.z, .005)
			tube (P, smooth ([f (0, -.15, .012), f (0, -.20, .012), f (.02, -.24, .012), f (.10, -.26, .012), f (.10, -1.10, .012)], 5), .009, 'steel', 10)
		# a lamp across the ceiling
		f = Fr ((0, TOP, zm), (1, 0, 0), (0, 0, -1), (0, -1, 0)); slab (T, f, 1.06, .16, -.001, .016, 'plate', .02, .005); a, b = .49, .055; i = len (s.lamp.v); q = [f (-a, -b, .0175), f (a, -b, .0175), f (a, b, .0175), f (-a, b, .0175)]; s.lamp.v += [unplace (p) for p in q]; n = np.cross (q[1] - q[0], q[2] - q[0]); k = [i, i + 1, i + 2, i + 3]; s.lamp.f.append ((k if n[1] > 0 else k[::-1], CLS['lens'], 0, 0))
		for j, t in enumerate (((0, 0), (0, 1), (1, 1), (1, 0))): s.lamp.uvq[i + j] = t

def lock_page ():
	p = Page ('lock'); s = Lock (); p.places, p.dyn, p.inkn, p.cells = [], None, None, []
	IN['win'], OUT['win'] = .330, .420
	s.chamber (); s.leaf (s.inb, s.inp, IN, BACK - .036, BACK + .014, 1, 1); s.leaf (s.outb, s.outp, OUT, BAYZ - .010, BAYZ + .040, 1, -1)
	return p
