# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The inside of the airlock in the nose (dgv_panel.py exports it as page 'nose'): the chamber (its shape: dgv_nosevessel.py), the
passage from the cabin's footwell, the inner hatch that swings up under the chamber's roof, the openings of the two suit lockers in its sides (the lockers: dgv_lockers.py). The outer
hatch and the collar are the hull's (dgv_mech.dock). Vessel frame, metres (x right, y up, z ahead)."""

import math
import numpy as np
import dgv_nosevessel as NV
from dgv_panel_kit import *
from dgv_seat import Fr, A3, loop, slab, turned, tube, smooth, screw, grid, emit, PTILE, PS, unplace

WALLZ, HY, HR = 6.700, NV.HATCH_Y, NV.HATCH_R          # the cabin's footwell wall; the inner hatch's opening
HZ, HT = 6.905, .036          # the hatch: its near face, how thick
HINGE = (0, HY + HR + .022, HZ + .010); TURN = 76          # [deg] about x: up, under the roof
DECK, DZ, DX = -.262, 5.93, .335          # the lowered deck before it: its height, where it begins, half its width
LK = dict (y=.015, z=7.135, h=.62, w=.25)          # a locker's door: its middle, height, width

FINE = 22          # (points to a corner: seen from half a metre; the hull's shell has 10)

def circle (r, n=80, y=HY): return [(r * math.cos (2 * math.pi * i / n), y + r * math.sin (2 * math.pi * i / n)) for i in range (n)]

class Nose:
	def __init__ (s):
		def g (n, m, tile=None, dens=None):
			q = Grp (n, m)
			if tile: q.tile = tile
			if dens: q.dens, q.cap = dens, 32          # (the shared atlas is nearly full)
			return q
		s.walls, s.trim, s.parts = g ('NoseWalls', 'face_plate', PTILE), g ('NoseTrim', 'face_strip', PTILE), g ('NoseParts', 'parts', None, .045 * PS)
		s.hb, s.hp = g ('NoseHatchBody', 'face_slate', PTILE), g ('NoseHatchParts', 'parts', None, .045 * PS)
		s.lamp = g ('LampNose', 'cabinlamp'); s.lamp.uvq = {}
	def skin (s, g, rings, inward=True, cls='plate', hole=False):
		"""rings of points joined, seen from their axis (or from outside)"""
		m = {}
		for a, b in zip (rings, rings[1:]):
			ca, cb = np.mean (a, 0), np.mean (b, 0)
			for i in range (len (a)):
				j = (i + 1) % len (a); q = [a[i], b[i], b[j], a[j]]
				if hole and abs (abs (q[0][0]) - .55) < .002 and abs (abs (q[3][0]) - .55) < .002 and min (p[2] for p in q) > LK['z'] - LK['w'] / 2 - 1e-4 and max (p[2] for p in q) < LK['z'] + LK['w'] / 2 + 1e-4 and abs (q[0][1] - q[3][1]) > LK['h']:
					# (the lockers' openings)
					y0, y1 = LK['y'] - LK['h'] / 2, LK['y'] + LK['h'] / 2; at = lambda p, y: A3 (p[0], y, p[2]); lo, hi = (0, 3) if q[0][1] < q[3][1] else (3, 0); L, H = [q[lo], q[1 if lo == 0 else 2]], [q[hi], q[2 if hi == 3 else 1]]
					for k in ([L[0], L[1], at (L[1], y0), at (L[0], y0)], [at (H[0], y1), at (H[1], y1), H[1], H[0]]): n = np.cross (k[1] - k[0], k[2] - k[0]); emit (g, {}, k if n @ ((ca + cb) / 2 - sum (k) / 4) < 0 else k[::-1], cls)
					continue
				n = np.cross (q[1] - q[0], q[3] - q[0]) + np.cross (q[2] - q[1], q[3] - q[1]); to = (ca + cb) / 2 - sum (q) / 4; to = inward if isinstance (inward, np.ndarray) else to if inward else -to; emit (g, m, q if n @ to < 0 else q[::-1], cls)
	def ring (s, z, cy, cr, side):
		"""an end wall between the outline and a round opening, seen from `side` (z)"""
		m = {}; W = [(A3 (x, y, z), A3 (cr * math.cos (a), cy + cr * math.sin (a), z)) for x, y in NV.section (z, 0, FINE) for a in (math.atan2 (y - cy, x),)]
		for (a, b), (c, d) in zip (W, W[1:] + W[:1]): q = [a, c, d, b]; n = np.cross (q[1] - q[0], q[2] - q[0]) + np.cross (q[2] - q[0], q[3] - q[0]); emit (s.walls, m, q if n[2] * side < 0 else q[::-1], 'plate')
	def hoop (s, z, w=.030, h=.020):
		"""a rib round the inside"""
		R = [[A3 (x, y, z + dz) for x, y in NV.section (z, -d, FINE)] for dz, d in ((-w / 2, -.001), (-w / 2 + .003, h), (w / 2 - .003, h), (w / 2, -.001))]; s.skin (s.trim, R)
	def chamber (s):
		from dgv_seat import HERO as H; from dgv_cabin_kit import decal, fast, panel, Flat
		decal (s.parts, Fr ((.405, -.232, NV.Z0 + .0012), (-1, 0, 0), (0, 1, 0), (0, 0, 1)), .125, .026, 'nose_eq', [('CABIN PRESSURE', .0072, True), ('EQUALISE BEFORE OPENING', .0050, False)], look='grey')
		W, T, P = s.walls, s.trim, s.parts; zs = sorted ({p[0] for p in NV.PROF} | {7.03, 7.15, 7.48, 8.0, LK['z'] - LK['w'] / 2, LK['z'] + LK['w'] / 2}); s.skin (W, [[A3 (x, y, z) for x, y in NV.section (z, 0, FINE)] for z in zs], hole=True)
		s.ring (NV.Z0, HY, HR + .02, 1); s.ring (NV.Z1, NV.DOCK_Y, NV.MOUTH, -1)
		for z in (7.29, 7.60, 7.95): s.hoop (z)
		# moulded panels between the ribs, held by studs
		for sx in (1, -1):
			fr = Fr ((sx * .55, 0, 7.6), (0, 0, sx), (0, 1, 0), (-sx, 0, 0)); at = Flat (fr, lambda x, y, k=sx: .55 - NV.at (7.6 + k * x)[2])
			for j, (O, S) in enumerate (((((7.312, -.565), (7.578, -.565), (7.578, .195), (7.312, .195)), ((7.330, -.545), (7.560, -.545), (7.560, .175), (7.330, .175))), (((7.622, -.545), (7.928, -.475), (7.928, -.185), (7.622, .075)), ((7.640, -.518), (7.910, -.455), (7.910, -.195), (7.640, .035))))):
				panel (W, at, [(sx * (z - 7.6), y) for z, y in O][::sx], 'matt', b=.0035, r=.016, rim=.012, h=.004)
				for z, y in S: p, n = at (sx * (z - 7.6), y); fast (P, p + n * .004, n, .0050, 'quarter', z * 5 + y)
			decal (P, Fr (fr (sx * (7.500 - 7.6), -.535, .0044), fr.x, fr.y, fr.z), .060, .014, 'nose_p%d' % sx, [('LINER PNL N%d' % (1 + (sx < 0)), .0052, True)], look='plate')
		# the passage from the footwell: its lining, the rim on the cabin's side, the hatch's seat
		s.skin (T, [[A3 (x, y, z) for x, y in circle (HR)] for z in (WALLZ - .004, NV.Z0 + .002)])
		s.skin (T, [[A3 (x, y, WALLZ + z) for x, y in circle (r)] for r, z in ((HR, -.004), (HR + .001, -.018), (HR + .006, -.022))])          # (its lip faces the opening, its flange the cabin, its outer edge away)
		s.skin (T, [[A3 (x, y, WALLZ - .022) for x, y in circle (r)] for r in (HR + .006, HR + .040)], A3 (0, 0, -1)); s.skin (T, [[A3 (x, y, WALLZ + z) for x, y in circle (r)] for r, z in ((HR + .040, -.022), (HR + .046, -.016), (HR + .048, .002))], False)
		for i in range (24): a = 2 * math.pi * (i + .5) / 24; screw (P, (math.cos (a) * (HR + .023), HY + math.sin (a) * (HR + .023), WALLZ - .022), (0, 0, -1), .0055)
		tube (P, [A3 (x, y, NV.Z0 + .002) for x, y in circle (HR + .008)], .008, 'rubber', 8, closed=True)
		for sx in (1, -1): tube (P, H.bent ([A3 (sx * (HR + d), HY + y, 6.79) for d, y in ((.004, -.10), (-.046, -.10), (-.046, .10), (.004, .10))], .024), .009, 'placard', 12)
		# foot plates, with rubber treads, down the floor
		for z0, z1 in ((7.24, 7.56), (7.64, 7.76)):
			y0, y1 = NV.floor (z0), NV.floor (z1); d = A3 (0, y1 - y0, z1 - z0); L = np.linalg.norm (d); d = d / L; f = Fr (A3 (0, (y0 + y1) / 2, (z0 + z1) / 2), (1, 0, 0), d, np.cross (d, (1, 0, 0))); slab (T, f, .42, L, -.002, .006, 'plate', .012, .002)
			for k in range (int (L / .055)): slab (P, Fr (f (0, -L / 2 + .035 + k * .055, .005), f.x, f.y, f.z), .34, .020, -.001, .003, 'rubber', .004, .0012, 1, 2)
		for sx in (1, -1):
			f = Fr ((sx * .55, LK['y'], LK['z']), (0, 0, sx), (0, 1, 0), (-sx, 0, 0)); w, h = LK['w'], LK['h']
			# a suit locker: the frame round its opening (inside and door: dgv_lockers.py)
			for x, y, a, b in ((-(w / 2 + .011), 0, .022, h + .044), (w / 2 + .011, 0, .022, h + .044), (0, -(h / 2 + .011), w, .022), (0, h / 2 + .011, w, .022)): slab (T, Fr (f (x, y, 0), f.x, f.y, f.z), a, b, -.004, .008, 'plate', .004, .003)
			# grab rails ahead of it, and a gauge with its valve
			e = lambda z, y, d: A3 (sx * (.55 - d), y, z); tube (P, H.bent ([e (7.42, -.36, -.004), e (7.42, -.36, .055), e (7.42, .15, .055), e (7.42, .15, -.004)], .028), .011, 'placard', 14)
			tube (P, H.bent ([e (7.68, -.30, -.004), e (7.68, -.30, .055), e (8.01, -.32, .052), e (8.01, -.32, -.010)], .028), .011, 'placard', 14)
		for x, z, sd in ((-.42, NV.Z0, 1),):          # beside the inner hatch
			f = Fr ((.405, -.34, z), (-1, 0, 0), (0, 1, 0), (0, 0, 1)); slab (T, f, .13, .17, -.001, .022, 'plate', .015, .004); turned (P, Fr (f (0, .030, .022), f.x, f.y, f.z), [(.040, 0), (.040, .012), (.036, .016), (.031, .016), (.030, .010)], 'frame', 32, (0, 0)); turned (P, Fr (f (0, .030, .022), f.x, f.y, f.z), [(.0305, .0105), (.008, .011)], 'lens', 32)
			q = Fr (f (0, -.050, .022), f.x, f.y, f.z); turned (P, q, [(.015, 0), (.015, .010), (.008, .014), (.008, .030)], 'steel', 20); slab (P, Fr (q (0, 0, .024), f.x, f.y, f.z), .075, .014, 0, .010, 'red', .006, .003)
		# a lamp in the roof, ahead of where the open hatch folds up
		z = 7.99; n = A3 (0, -1, 0); y = NV.at (z)[1]; f = Fr ((0, y, z), (1, 0, 0), (0, 0, -1), n); slab (T, f, .50, .085, -.004, .012, 'plate', .018, .004); a, b = .215, .026; i = len (s.lamp.v); q = [f (-a, -b, .0132), f (a, -b, .0132), f (a, b, .0132), f (-a, b, .0132)]; s.lamp.v += [unplace (p) for p in q]; c = np.cross (q[1] - q[0], q[2] - q[0]); k = [i, i + 1, i + 2, i + 3]; s.lamp.f.append ((k if c[1] > 0 else k[::-1], CLS['lens'], 0, 0))
		for j, t in enumerate (((0, 0), (0, 1), (1, 1), (1, 0))): s.lamp.uvq[i + j] = t
	def hatch (s):
		B, P = s.hb, s.hp; r = HR + .018
		for sd in (1, -1):
			f = Fr ((0, HY, HZ + HT / 2), (sd, 0, 0), (0, 1, 0), (0, 0, sd)); t = HT / 2; turned (B, f, [(r, 0), (r, t - .006), (r - .006, t), (r - .050, t), (r - .056, t - .008), (.115, t - .008), (.110, t + .003)], 'plate', 64, (0, 0))
			for i in range (8): a = math.pi * (i + .5) / 4; slab (B, Fr (f (math.cos (a) * .235, math.sin (a) * .235, t - .009), (f.x * math.cos (a) + f.y * math.sin (a)), (f.y * math.cos (a) - f.x * math.sin (a)), f.z), .230, .022, 0, .010, 'plate', .006, .002, 2, 3)
			turned (P, f, [(.110, t - .002), (.110, t + .005), (.104, t + .009), (.086, t + .009), (.082, t + .001)], 'frame', 48, (0, 0)); turned (P, f, [(.0825, t + .0015), (.02, t + .002)], 'lens', 48)          # (its window)
			for i in range (16): a = 2 * math.pi * (i + .5) / 16; screw (P, f (math.cos (a) * (r - .028), math.sin (a) * (r - .028), t), f.z, .0055)
			for i in range (4):          # latches at the rim, joined by rods to the lever
				a = math.pi / 4 + math.pi / 2 * i; q = Fr (f (math.cos (a) * (r - .075), math.sin (a) * (r - .075), t - .008), f.x * math.cos (a) + f.y * math.sin (a), f.y * math.cos (a) - f.x * math.sin (a), f.z); slab (P, q, .050, .036, 0, .016, 'steel', .005, .003); tube (P, [q (-.02, 0, .009), f (math.cos (a) * .150, math.sin (a) * .150, t + .002)], .0055, 'steel', 8)
			tube (P, [f (math.cos (a) * .146, math.sin (a) * .146, t + .006) for a in np.arange (40) * math.pi / 20], .0065, 'yellow' if 'yellow' in CLS else 'red', 10, closed=True)          # (the ring that turns them, a handle too)
	def deck (s):
		"""the deck lowered before the passage: its floor and walls"""
		T, P = s.trim, s.parts; f = Fr ((0, DECK, (DZ + WALLZ) / 2), (1, 0, 0), (0, 0, 1), (0, 1, 0)); L = WALLZ - DZ; slab (T, f, 2 * DX - .012, L - .010, -.002, .005, 'plate', .012, .002); grid (P, [[A3 (x, DECK - .0018, z) for x in (-DX - .002, DX + .002)] for z in (DZ - .002, WALLZ + .002)], 'rubber', (0, 1, 0))          # (and under its joint)
		for k in range (9): slab (P, Fr (f (0, -L / 2 + .06 + k * .080, .005), f.x, f.y, f.z), .48, .026, -.001, .003, 'rubber', .004, .0012, 1, 2)
		for a, b, to in ((A3 (-DX, 0, DZ), A3 (DX, 0, DZ), (0, 0, 1)), (A3 (DX, 0, DZ), A3 (DX, 0, WALLZ), (-1, 0, 0)), (A3 (-DX, 0, DZ), A3 (-DX, 0, WALLZ), (1, 0, 0))):
			grid (s.walls, [[p + A3 (0, y, 0) for p in (a, (a + b) / 2, b)] for y in (DECK - .004, -.017)], 'plate', to)
		R = HR + .042; X = np.linspace (-DX, DX, 41); lo = DECK - .004          # (and ahead, in the corners below the round passage: outside showed there)
		grid (s.walls, [[A3 (x, y, WALLZ - .0004) for x, y in zip (X, Y)] for Y in ([lo] * 41, [max (lo + 1e-4, HY - math.sqrt (R * R - x * x)) for x in X])], 'plate', (0, 0, -1))
		tube (P, [A3 (-DX, -.016, WALLZ), A3 (-DX, -.016, DZ), A3 (DX, -.016, DZ), A3 (DX, -.016, WALLZ)], .008, 'steel', 8)          # (its edge)

def nose_page ():
	import dgv_seat, dgv_cabin; dgv_seat.HERO = dgv_cabin.Hero ()
	p = Page ('nose'); s = Nose (); p.places, p.dyn, p.inkn, p.cells = [], None, None, []; s.chamber (); s.hatch (); s.deck (); dgv_seat.HERO = None; return dgv_cabin.adopt (p)
