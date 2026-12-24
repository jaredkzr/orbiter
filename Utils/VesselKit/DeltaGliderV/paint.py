# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DeltaGlider V's painted texture layers (DG-V M3).

    out/assetvenv/bin/python Utils/VesselKit/DeltaGliderV/paint.py        -> paint/<atlas>_{mat,tone,height,marks}.png

The painter works on the hull itself: every texel of the atlases knows its place on the ship (atlas.bake),
and the layers are drawn by rules in the ship's own coordinates - a seam where a frame stands, tiles
where the air is hot on the way down, soot behind a thruster. The layers are the texture's source: they
are committed, build.py composites them over the base materials, and they can be touched up by hand
(a layer <atlas>_hand.png, RGBA, is laid over the colour last and is never written by this script;
paint.py redraws the other layers, so keep hand work in that one).

Layers (all in the atlas's layout, which paint/layout.json pins: build.py refuses layers of another layout):
  mat     the base material of each texel (an index into MATERIALS)
  tone    brightness of the base colour, 128 = as the material is (panels, dirt, heat)
  height  relief, 16 bit: 32768 = the skin, one step = 1 micrometre (seams, ribs, tubes, fasteners)
  marks   paint over the base: RGBA (stripes, stencils' fields, lenses)
"""

import fnmatch, hashlib, json, math, os, sys
import numpy as np
from PIL import Image
from scipy import ndimage

HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, os.path.dirname (HERE))
import atlas as at

# base materials: name -> (index, colour sRGB 0..255, smoothness, metalness, grain)
MATERIALS = {
	'none':     (0,  (0, 0, 0), 0.2, 0.0, None),
	'white':    (1,  (204, 206, 204), 0.34, 0.0, 'paint'),      # ceramic-coated blanket and panel paint, upper surfaces
	'ltgrey':   (2,  (174, 178, 182), 0.34, 0.0, 'paint'),      # access panels, replaced panels
	'rcc':      (3,  (104, 108, 114), 0.30, 0.0, 'paint'),      # grey carbon-composite hot structure: nose, leading edges, chines
	'tile':     (4,  (30, 31, 34),    0.45, 0.0, 'tile'),       # black glazed tiles, windward side
	'foil':     (5,  (236, 178, 66),  0.62, 0.75, 'foil'),       # gold multi-layer insulation
	'radiator': (6,  (238, 238, 234), 0.25, 0.0, 'paint'),      # white radiator coating
	'nozzle':   (7,  (118, 108, 98),  0.58, 1.0, 'metal'),      # nozzle tube wall
	'steel':    (8,  (168, 170, 174), 0.55, 0.7, 'metal'),
	'chrome':   (9,  (225, 226, 228), 0.92, 1.0, None),
	'alu':      (10, (196, 198, 202), 0.55, 1.0, 'metal'),
	'rubber':   (11, (20, 20, 21),    0.15, 0.0, 'paint'),
	'primer':   (12, (158, 168, 150), 0.30, 0.0, 'paint'),      # wells and door insides
	'frame':    (13, (50, 52, 56),    0.38, 0.0, 'paint'),      # window frames, seals, recess walls
	'soot':     (14, (9, 9, 9),       0.08, 0.0, None),
	'yellow':   (15, (226, 178, 26),  0.40, 0.0, 'paint'),      # handholds
	'lamp':     (16, (240, 240, 232), 0.92, 0.0, None),
	'lens':     (17, (8, 11, 16),     0.96, 0.0, None),
	'navred':   (18, (200, 24, 20),   0.90, 0.0, None),
	'navgreen': (19, (20, 170, 60),   0.90, 0.0, None),
	'rcs':      (20, (84, 74, 68),    0.50, 1.0, 'metal'),
	'duct':     (21, (58, 55, 53),    0.40, 0.8, 'metal'),
	'rccin':    (22, (64, 66, 70),    0.30, 0.0, 'paint'),
	'hub':      (23, (204, 205, 202), 0.45, 0.0, 'paint'),
	'foilrib':  (24, (226, 170, 62),  0.6, 0.75, 'foil'),
	'radedge':  (25, (228, 228, 224), 0.30, 0.0, 'paint'),
	'edge':     (26, (104, 108, 114), 0.30, 0.0, 'paint'),
	'nozmetal': (27, (104, 96, 88),   0.55, 1.0, 'metal'),
	'bulkhead': (28, (176, 179, 182), 0.34, 0.0, 'paint'),
	'tilegrey': (29, (72, 74, 78),    0.40, 0.0, 'tile'),       # weathered and replaced tiles
	'deck':     (30, (70, 72, 76),    0.35, 0.0, 'paint'),
	'black':    (31, (16, 16, 18),    0.30, 0.0, 'paint'),
	'cabin':    (32, (58, 62, 68),    0.25, 0.0, 'paint'),      # the cabin's lining, seen through the windows
	'seat':     (33, (38, 40, 46),    0.20, 0.0, 'paint'),
	'glare':    (34, (14, 14, 15),    0.10, 0.0, None),
	'panel':    (35, (26, 30, 34),    0.45, 0.0, None),
}
MID = {k: v[0] for k, v in MATERIALS.items ()}


def vnoise (x, y, seed=0):
	"""smooth value noise in -1..1 at the coordinates (arrays); one cell per unit"""
	xi = np.floor (x).astype (np.int64); yi = np.floor (y).astype (np.int64)
	fx = x - xi; fy = y - yi
	fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy)
	def h (a, b):
		n = (a * 374761393 + b * 668265263 + seed * 144269504) & 0xFFFFFFFF
		n = (n ^ (n >> 13)) * 1274126177 & 0xFFFFFFFF
		return ((n ^ (n >> 16)) & 0xFFFF) / 32767.5 - 1.0
	return (h (xi, yi) * (1 - fx) + h (xi + 1, yi) * fx) * (1 - fy) + (h (xi, yi + 1) * (1 - fx) + h (xi + 1, yi + 1) * fx) * fy

def hash01 (a, b=0, seed=0):
	n = (np.asarray (a, np.int64) * 374761393 + np.asarray (b, np.int64) * 668265263 + seed * 987654323) & 0xFFFFFFFF
	n = (n ^ (n >> 13)) * 1274126177 & 0xFFFFFFFF
	return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0


class Canvas:
	"""one atlas being painted"""
	def __init__ (self, B):
		self.B = B; n = B.size
		self.mat = np.zeros ((n, n), np.uint8)
		self.tone = np.ones ((n, n), np.float32)
		self.h = np.zeros ((n, n), np.float32)          # metres
		self.marks = np.zeros ((n, n, 4), np.float32)   # straight alpha, sRGB 0..1
		self.x = np.abs (B.pos[..., 0]); self.y = B.pos[..., 1]; self.z = B.pos[..., 2]
		self.s = B.pr[..., 0]; self.t = B.pr[..., 1]
		self.u = B.uv[..., 0]; self.v = B.uv[..., 1]

	def chart (self, pat):
		ids = [i for i, nme in enumerate (self.B.names) if fnmatch.fnmatchcase (nme, pat)]
		return np.isin (self.B.chart, ids)

	def dist (self, f, value):
		"""the distance [texels] of each texel from the line f = value"""
		gy, gx = np.gradient (f)
		g = np.sqrt (gx * gx + gy * gy)
		return np.where (g > 1e-9, np.abs (f - value) / np.maximum (g, 1e-9), 1e6)

	def line (self, f, value, width):
		"""coverage 0..1 of a line of width [m] along f = value"""
		return np.clip (0.5 + 0.5 * width * self.B.ppm - self.dist (f, value), 0, 1)

	def lines (self, f, values, width):
		c = np.zeros (f.shape, np.float32)
		for v in values: c = np.maximum (c, self.line (f, v, width))
		return c

	def set (self, mask, mat):
		self.mat[mask] = MID[mat]

	def groove (self, cov, mask, depth=0.0014, dark=0.62):
		c = cov * mask
		self.h -= c * depth; self.tone *= 1 - dark * c

	def raise_ (self, cov, mask, height):
		self.h += cov * mask * height

	def mark (self, cov, rgb, alpha=1.0):
		a = np.clip (cov * alpha, 0, 1)
		oa = self.marks[..., 3]
		na = a + oa * (1 - a)
		for i in range (3):
			self.marks[..., i] = np.where (na > 1e-6, (rgb[i] / 255.0 * a + self.marks[..., i] * oa * (1 - a)) / np.maximum (na, 1e-6), 0)
		self.marks[..., 3] = na

	def panels (self, mask, fa, va, fb, vb, amount=0.035, seed=1):
		"""a tone of its own for each panel of the grid fa = va[i], fb = vb[j]"""
		i = np.searchsorted (np.sort (va), fa); j = np.searchsorted (np.sort (vb), fb)
		r = hash01 (i, j, seed)
		self.tone[mask] *= (1 + amount * (2 * r - 1))[mask]
		return i, j, r


def poly_sd (q, poly):
	"""the signed distance [m] of the points q (..., 2) from the convex counter-clockwise polygon (negative inside)"""
	sd = np.full (q.shape[:-1], -1e9, np.float32)
	n = len (poly)
	for i in range (n):
		a, b = poly[i], poly[(i + 1) % n]
		e = (b - a) / max (np.linalg.norm (b - a), 1e-12)
		sd = np.maximum (sd, (q[..., 0] - a[0]) * e[1] - (q[..., 1] - a[1]) * e[0])
	return sd


def cut_field (C, cut, mirror=True):
	"""(signed distance [m] from the opening's outline, where the opening's side of the hull is)"""
	P = C.B.pos.astype (np.float32).copy ()
	N = C.B.nrm.copy ()
	if mirror:
		neg = P[..., 0] < 0
		P[..., 0] = np.abs (P[..., 0]); N[..., 0] = np.where (neg, -N[..., 0], N[..., 0])
	d = P - cut['O'].astype (np.float32)
	q = np.stack ((d @ cut['U'].astype (np.float32), d @ cut['V'].astype (np.float32)), -1)
	W = np.cross (cut['U'], cut['V'])
	near = (np.abs (d @ W.astype (np.float32)) < cut['depth'] + 0.05) & (N @ cut['facing'].astype (np.float32) > 0.25)
	return poly_sd (q, cut['poly']), near


# ----------------------------------------------------------------------
# the rules

FRAMES_F = [9.3, 8.9, 8.45, 7.55, 6.85, 6.2, 5.4, 4.6, 4.0, 3.4, 2.15, 0.9, -0.35, -1.6]
FRAMES_A = [-1.95, -2.95, -3.95, -4.95, -5.95]
STRINGERS = [1.24, 2.24, 3.24]

def weather (C, mask, amount=1.0, seed=3):
	"""dirt: soft blotches, and streaks running aft"""
	n1 = vnoise (C.z * 1.3, (C.y + C.x) * 1.3, seed) * 0.6 + vnoise (C.z * 4.1, (C.y - C.x) * 4.1, seed + 1) * 0.4
	st = vnoise (C.z * 0.6, (C.y * 0.7 + C.x) * 22.0, seed + 2)
	t = 1 - amount * (0.035 * (n1 * 0.5 + 0.5) + 0.03 * np.clip (st, 0, 1) ** 2)
	C.tone[mask] *= t[mask]

def tiles (C, mask, pitch=0.152, seed=5):
	"""black tiles in staggered rows across the flow, a few weathered or replaced; gaps as fine grooves"""
	row = np.floor (C.z / pitch)
	xs = C.x / pitch + 0.5 * (row % 2)
	col = np.floor (xs)
	r = hash01 (row, col, seed)
	C.set (mask, 'tile')
	C.tone[mask] *= (0.86 + 0.3 * hash01 (row, col, seed + 1))[mask]
	gap = np.maximum (C.line (C.z / pitch, 0, 0.0)[...] * 0, 0)
	fz = np.abs (C.z / pitch - np.round (C.z / pitch)) * pitch; fx = np.abs (xs - np.round (xs)) * pitch
	d = np.minimum (fz, fx)   # metres to the nearest gap
	cov = np.clip (0.6 + (0.002 - d) * C.B.ppm, 0, 1) * 0.8
	C.h -= cov * mask * 0.0012; C.tone[mask] *= (1 + 0.55 * cov)[mask]   # (the gap filler shows lighter than the glaze)
	# (weathered and replaced tiles: lighter, with soft edges so that rows askew to the texels do not stair-step)
	C.mark (np.clip ((d - 0.004) * C.B.ppm * 0.7, 0, 1) * (r > 0.955) * mask * 0.85, MATERIALS['tilegrey'][1])

def openings (C, cuts, mask):
	for cut in cuts:
		sd, near = cut_field (C, cut)
		m = mask & near
		if not m.any (): continue
		k = cut['kind']
		ring = lambda d, w: np.clip (0.5 + (0.5 * w - np.abs (sd - d)) * C.B.ppm, 0, 1)
		if k == 'window':
			C.mark (np.clip (0.5 + (0.03 - np.abs (sd - 0.026)) * C.B.ppm, 0, 1) * m, MATERIALS['frame'][1])
			C.groove (ring (0.057, 0.004), m, 0.001, 0.3)
			# (the retainer's fasteners)
			C.raise_ (ring (0.028, 0.012) * (np.cos ((C.u + C.v) * 2 * math.pi / 0.06) > 0.55), m, 0.0008)
		elif k == 'hatch':
			C.groove (ring (0.0, 0.008), m, 0.0025, 0.75)
			C.mark (ring (0.05, 0.022) * m, (226, 178, 26))
		elif k in ('geardoor', 'hoverdoor', 'retro'):
			C.groove (ring (0.0, 0.007), m, 0.002, 0.7)
			if k != 'geardoor':
				heat = m & (sd > 0) & (sd < 0.5)
				C.tone[heat] *= (0.72 + 0.28 * np.clip (sd / 0.5, 0, 1) ** 0.7)[heat]
		elif k == 'rcs':
			lip = m & (sd < 0.022)
			C.set (lip, 'rcs'); C.tone[lip] = 0.9
			sc = m & (sd >= 0.022) & (sd < 0.3)
			C.tone[sc] *= (0.62 + 0.38 * np.clip ((sd - 0.022) / 0.28, 0, 1) ** 0.6)[sc]
		elif k == 'port':
			C.mark (np.clip (0.5 + (0.02 - sd) * C.B.ppm, 0, 1) * m, MATERIALS['frame'][1])
		elif k == 'panel':
			C.groove (ring (0.0, 0.005), m, 0.0008, 0.45)
			C.raise_ (ring (-0.022, 0.011) * (np.cos ((C.u + C.v) * 2 * math.pi / 0.07) > 0.5), m, 0.0006)
			C.tone[m & (sd < 0)] *= 0.975
		if k == 'rcs' and abs (cut['facing'][2]) < 0.5:
			# (soot drawn aft by the air)
			d = C.B.pos - cut['O'].astype (np.float32); d[..., 0] = np.abs (C.B.pos[..., 0]) - cut['O'][0]
			along = -d[..., 2]; lat = np.sqrt (np.maximum ((d ** 2).sum (-1) - along ** 2, 0))
			st = m & (along > 0) & (along < 0.9) & (lat < 0.05 + 0.1 * along)
			C.tone[st] *= (1 - 0.22 * (1 - along / 0.9) * np.clip (1 - lat / (0.05 + 0.1 * along), 0, 1))[st]

def rivets (C, f, values, along, mask, off=0.02, pitch=0.05, r=0.0045, height=0.0005):
	"""fastener heads in rows either side of the seams f = values, spaced along the coordinate along [m]"""
	d = np.full (f.shape, 1e6, np.float32)
	for v in values: d = np.minimum (d, C.dist (f, v))
	dm = d / C.B.ppm
	a = np.abs (along / pitch - np.round (along / pitch)) * pitch
	rr = np.sqrt ((dm - off) ** 2 + a * a)
	cov = np.clip (0.5 + (r - rr) * C.B.ppm, 0, 1)
	C.h += cov * mask * height; C.tone[mask] *= (1 - 0.12 * cov)[mask]


def paint_hull (C, cuts, hard):
	fus = C.chart ('fus*'); belly = C.chart ('belly')
	s, z = C.s, C.z
	# upper surfaces: white; the chine and the nose ring grey hot structure; the tail's end heat-darkened
	C.set (fus, 'white')
	C.set (fus & (s > 3.62) & (z > -1.6), 'rcc')
	C.set (fus & (z > 9.46), 'rcc')
	C.set (fus & (z < -5.95), 'rcc')
	C.set (fus & (z > 8.47) & (z < 9.46) & (s < 1.82), 'frame')          # (the anti-glare panel ahead of the windscreen)
	zs = FRAMES_F + FRAMES_A
	i, j, r = C.panels (fus, z, zs, s, STRINGERS, 0.05, 2)
	C.set (fus & (r > 0.95) & (C.mat == MID['white']), 'ltgrey')
	tr = C.lines (z, zs, 0.006); lg = C.lines (s, STRINGERS + [3.62], 0.006)
	# (the bay doors' and the radiator's edges are wider gaps with seals)
	bayd = C.lines (z, [3.4, -1.6], 0.012) * (s < 1.0) + C.line (s, 0.985, 0.012) * (z < 3.4) * (z > -1.6) + C.line (s, 0.006, 0.012) * (z < 3.4) * (z > -1.6)
	C.groove (np.maximum (tr, lg), fus)
	# (lighter seams between the frames on the sides: skin panels are smaller than the frame bays)
	mids = [0.5 * (a + b) for a, b in zip (zs, zs[1:]) if abs (a - b) > 0.8]
	C.groove (C.lines (z, mids, 0.004) * (s > 1.24) * (s < 3.62), fus, 0.0006, 0.28)
	C.groove (C.line (s, 2.74, 0.004) * (z < 4.6), fus, 0.0006, 0.28)
	C.groove (np.clip (bayd, 0, 1), fus, 0.003, 0.8)
	rivets (C, z, zs, C.u, fus); rivets (C, s, STRINGERS, z, fus)
	weather (C, fus)
	# the belly: tiles; grey hot structure at the chine's edge
	tiles (C, belly)
	edge = belly & (s < 4.16) & (z > -1.6)
	C.set (edge, 'rcc'); C.tone[edge] = 1.0
	weather (C, belly, 1.6, 9)
	openings (C, cuts, fus | belly)
	# the nose petals: grey composite, a seam where they meet and ring seams
	nose = C.chart ('nose')
	C.set (nose, 'rcc')
	C.groove (C.line (C.y, -0.33, 0.012), nose, 0.003, 0.8)
	C.groove (C.lines (z, [10.05, 10.33], 0.006), nose)
	C.tone[nose] *= (1 - 0.1 * np.clip ((z - 10.2) / 0.35, 0, 1) + 0.04 * vnoise (C.u * 9, C.v * 9, 4))[nose]
	# the nacelles' ends: grey, heat-stained metal toward the nozzle; the close-out dark
	fair = C.chart ('fair'); fe = C.chart ('fairend'); cap = C.chart ('aftcap')
	C.set (fair, 'ltgrey'); C.set (fair & (z < -6.2), 'steel')
	C.tone[fair] *= np.where (z < -6.2, 0.62 + 0.25 * vnoise (C.u * 30, C.v * 3, 6), 1.0)[fair]
	C.groove (C.lines (z, [-5.95, -6.2], 0.006), fair)
	C.groove (C.lines (C.s, [0, 60, 120, 180, 240, 300], 0.006), fair)
	C.set (fe, 'nozmetal'); C.tone[fe] *= 0.55
	C.set (cap, 'rcc'); C.tone[cap] *= (0.8 + 0.1 * vnoise (C.u * 5, C.v * 5, 7))[cap]
	C.groove (C.lines (C.u, [0.6, 1.3], 0.006) + C.lines (C.v, [0.3, 0.9], 0.006), cap)
	swatches (C)


def paint_wing (C, cuts, hard, H):
	W = H['wing']; r, t = W['root'], W['tip']
	x, z, s = C.x, C.z, C.s
	lez = r['le'][2] + (x - r['le'][0]) / (t['le'][0] - r['le'][0]) * (t['le'][2] - r['le'][2])
	chord = lez - W['te']
	dle = np.abs (s) * chord                       # metres behind the leading edge along the chord
	top = C.chart ('wingT') | C.chart ('elevT') | C.chart ('brkT'); bot = C.chart ('wingB') | C.chart ('elevB') | C.chart ('brkB')
	surf = C.chart ('elev*') | C.chart ('brk*')
	C.set (top, 'white'); C.set (top & (dle < 0.42), 'rcc'); C.set (top & surf, 'rcc')
	ribs = [2.75, 3.56, 4.8, 6.05, 7.3, 8.3]; spars = [2.6, 0.9, -0.9, -2.7, -4.3]
	i, j, rr = C.panels (top & ~surf, z, spars, x, ribs, 0.05, 11)
	ln = np.maximum (C.lines (z, spars, 0.006), C.lines (x, ribs, 0.006))
	ln = np.maximum (ln, C.line (dle, 0.42, 0.008)); ln = np.maximum (ln, C.line (dle, 1.7, 0.006))
	C.groove (ln * (dle > 0.41), top & ~surf)
	# (the leading edge in segments, as carbon panels are made)
	C.groove (C.lines (x, [1.4 + 0.61 * k for k in range (1, 12)], 0.006) * (dle < 0.42), top | bot)
	rivets (C, z, spars, x, top & ~surf & (dle > 0.5)); rivets (C, x, ribs, z, top & ~surf & (dle > 0.5))
	C.groove (C.lines (x, [4.8, 6.05, 7.3], 0.006), surf & top, 0.001, 0.35)
	weather (C, top, 1.2, 12)
	tiles (C, bot)
	C.set (bot & (dle < 0.3), 'rcc'); C.tone[bot & (dle < 0.3)] = 1.0
	weather (C, bot, 1.6, 13)
	openings (C, cuts, top | bot)
	# fins: white, grey leading edges and rudders
	fin = C.chart ('fin*'); rud = C.chart ('rud*')
	C.set (fin, 'white'); C.set (fin & (np.abs (s) < 0.11), 'rcc'); C.set (rud, 'rcc')
	C.panels (fin, C.t, [0.33, 0.66], np.abs (s), [0.11, 0.45], 0.04, 14)
	C.groove (np.maximum (C.lines (C.t, [0.33, 0.66], 0.006), C.lines (np.abs (s), [0.11, 0.45], 0.006)), fin)
	C.groove (C.lines (C.t, [0.5], 0.006), rud, 0.001, 0.35)
	weather (C, fin | rud, 1.0, 15)
	we = C.chart ('wend*')
	C.set (we, 'rcc')
	swatches (C)


def paint_detail (C, cuts, hard, H):
	z, x, y = C.z, C.x, C.y
	# the radiator: white panels of flow tubes running from the root header to the outer edge, in a frame
	rad = C.chart ('radT') | C.chart ('radB')
	C.set (rad, 'radiator')
	R = H['radiator']; z0, z1 = R['z']
	inner = (z > z0 + 0.07) & (z < z1 - 0.07) & (x > 0.13) & (x < R['width'] - 0.07)
	mid = np.abs (z - 0.5 * (z0 + z1)) < 0.035
	tube = 0.5 + 0.5 * np.cos (z * 2 * math.pi / 0.05)
	C.h += (rad & inner & ~mid) * (tube ** 1.5) * 0.004
	C.tone[rad & inner & ~mid] *= (0.9 + 0.1 * tube)[rad & inner & ~mid]
	C.groove (C.lines (x, [0.7, 1.35], 0.012) * inner, rad, 0.002, 0.25)
	C.groove (C.lines (z, [z0 + 0.07, z1 - 0.07], 0.006) + C.lines (x, [0.13, R['width'] - 0.07], 0.006), rad, 0.001, 0.3)
	C.tone[rad] *= (1 - 0.03 * (vnoise (z * 2, x * 2, 21) * 0.5 + 0.5))[rad]
	bed = C.chart ('radbed')
	C.set (bed, 'deck')
	C.groove (C.lines (z, [-2.95, -3.95, -4.95], 0.008) + C.lines (x, [0.7, 1.35], 0.008), bed)
	C.tone[bed] *= (0.9 + 0.1 * vnoise (z * 3, x * 3, 22))[bed]
	# the bay: gold foil blankets, laced in panels between the frames
	bay = C.chart ('bay*') & ~C.chart ('baysill'); din = C.chart ('doorin')
	C.set (bay | din, 'foil')
	B = H['bay']; n = B['frames']
	fz = [B['z'][1] + (B['z'][0] - B['z'][1]) * k / n for k in range (n + 1)]
	C.groove (C.lines (z, fz, 0.01), (C.chart ('baywall') | C.chart ('bayfloor') | din), 0.003, 0.35)
	C.groove (C.lines (y, [0.55], 0.008), C.chart ('baywall'), 0.002, 0.3)
	C.groove (C.lines (x, [0.5], 0.008), C.chart ('bayfloor') | C.chart ('bayfwd') | C.chart ('bayaft'), 0.002, 0.3)
	C.tone[bay | din] *= (0.9 + 0.12 * vnoise (C.u * 2.5, C.v * 2.5, 23))[bay | din]
	# (the door's frames: white ribs standing off the foil, a seal land round the edge)
	ribz = [B['z'][1] + (B['z'][0] - B['z'][1]) * (k + 0.5) / n for k in range (n)]
	rib = (C.lines (z, ribz, 0.07) > 0.5) & din
	edge = din & ((C.s < 0.07) | (C.s > 0.93) | (z > B['z'][1] - 0.07) | (z < B['z'][0] + 0.07))
	C.set (rib | edge, 'white'); C.h += (rib | edge) * 0.004; C.tone[rib | edge] = 1.0
	# (the forward bulkhead: the airlock's hatch)
	fwd = C.chart ('bayfwd')
	rr = np.sqrt (x * x + (y - 0.55) ** 2)
	hatchm = fwd & (rr < 0.5)
	C.set (hatchm, 'bulkhead'); C.tone[hatchm] = 1.0
	C.groove (np.clip (0.5 + (0.006 - np.abs (rr - 0.43)) * C.B.ppm, 0, 1), fwd, 0.003, 0.8)
	C.set (fwd & (rr < 0.1), 'lens')
	C.mark ((np.abs (rr - 0.47) < 0.012) * fwd, (226, 178, 26))
	sill = C.chart ('baysill')
	C.set (sill, 'ltgrey')
	# nozzles: tube walls; the heat's colours toward the lip outside, soot within
	bell = C.chart ('bell'); bi = C.chart ('bellI')
	C.set (bell | bi, 'nozzle')
	tubes = 0.5 + 0.5 * np.cos (np.radians (C.s) * 180)
	C.h += (bell | bi) * tubes * 0.0025
	E = H['engines']
	f = np.clip ((E['throatZ'] - z) / (E['throatZ'] - E['exitZ']), 0, 1)
	C.tone[bell] *= (0.78 + 0.2 * tubes - 0.25 * f + 0.08 * vnoise (C.s / 12, f * 6, 31))[bell]
	C.mark (bell * np.clip (1 - np.abs (f - 0.55) / 0.3, 0, 1), (120, 84, 50), 0.35)      # (straw to brown)
	C.mark (bell * np.clip (1 - np.abs (f - 0.9) / 0.14, 0, 1), (60, 70, 110), 0.3)        # (blue at the lip)
	C.tone[bi] *= (0.25 + 0.45 * f + 0.1 * tubes)[bi]
	# the docking port
	dock = C.chart ('dock'); dh = C.chart ('dockhatch')
	C.set (dock, 'alu')
	D = H['nose']['dock']; dp = D['pos']
	rr = np.sqrt ((x - dp[0]) ** 2 + (y - dp[1]) ** 2); ang = np.degrees (np.arctan2 (y - dp[1], C.B.pos[..., 0] - dp[0]))
	face = dock & (z > dp[2] - 0.004)
	rm = 0.5 * (D['ringOuter'] + D['ringInner'])
	C.groove (np.clip (0.5 + (0.004 - np.abs (rr - (rm + 0.03))) * C.B.ppm, 0, 1) + np.clip (0.5 + (0.004 - np.abs (rr - (rm - 0.03))) * C.B.ppm, 0, 1), face, 0.002, 0.7)
	hook = face & (np.abs (rr - rm) < 0.02) & (np.abs ((ang % 30) - 15) < 4)
	C.set (hook, 'steel'); C.tone[hook] = 0.6
	C.groove (C.lines (z, [D['base'] + 0.16, D['base'] + 0.22], 0.006), dock & ~face, 0.001, 0.4)
	C.set (dh, 'bulkhead')
	rh = np.sqrt (C.u ** 2 + C.v ** 2)
	C.set (dh & (rh < 0.09), 'lens')
	C.groove (np.clip (0.5 + (0.004 - np.abs (rh - 0.34)) * C.B.ppm, 0, 1) + np.clip (0.5 + (0.003 - np.abs (rh - 0.12)) * C.B.ppm, 0, 1), dh, 0.002, 0.7)
	C.mark (dh * (rh > 0.14) * (rh < 0.3) * ((np.abs (C.u) < 0.006) | (np.abs (C.v) < 0.006)), (20, 20, 22))
	bulk = C.chart ('bulk')
	C.set (bulk, 'bulkhead')
	rb = np.sqrt (C.u ** 2 + C.v ** 2)
	C.tone[bulk] *= (0.85 + 0.1 * vnoise (C.u * 6, C.v * 6, 41))[bulk]
	C.raise_ ((np.abs (rb - 0.7) < 0.012) * (np.cos (np.arctan2 (C.v, C.u) * 24) > 0.6), bulk, 0.002)
	# tyres: tread grooves round the wheel
	ty = C.chart ('tyre')
	C.set (ty, 'rubber')
	C.groove (C.lines (C.t, [8.2, 8.5, 8.8], 0.012), ty, 0.004, 0.4)
	C.tone[ty] *= (1.25 - 0.25 * np.clip (np.abs (C.t - 8) / 2.5, 0, 1))[ty]
	hi = C.chart ('hatchIn')
	C.set (hi, 'frame')
	rh = np.sqrt (C.u ** 2 + C.v ** 2)
	C.set (hi & (rh < 0.3), 'bulkhead'); C.set (hi & (rh < 0.07), 'lens')
	swatches (C)


def swatches (C):
	for nme in C.B.names:
		if nme[:2] == 'sw' and '_' in nme and nme.split ('_', 1)[1] in MID:
			m = C.chart (nme)
			if m.any (): C.set (m, nme.split ('_', 1)[1]); C.tone[m] = 1.0; C.h[m] = 0


# ----------------------------------------------------------------------

def layout_hash (A, info):
	h = hashlib.sha256 ()
	for name in sorted (info):
		key, ppm, M, t = info[name][:4]
		h.update (('%s %s %g %s %s\n' % (name, key, ppm, np.round (M, 3).tolist (), np.round (t, 2).tolist ())).encode ())
	return h.hexdigest ()[:16]


def paint (parts, A, info, cuts, hard, H, out=None):
	out = out or os.path.join (HERE, 'paint')
	os.makedirs (out, exist_ok=True)
	bakes = at.bake ([parts.m[l] for l in parts.order], A, info)
	for key, B in bakes.items ():
		C = Canvas (B)
		{'h': lambda: paint_hull (C, cuts, hard), 'w': lambda: paint_wing (C, cuts, hard, H), 'd': lambda: paint_detail (C, cuts, hard, H)}[key] ()
		Image.fromarray (C.mat, 'L').save (os.path.join (out, key + '_mat.png'), optimize=True)
		Image.fromarray (np.clip (C.tone * 128 + 0.5, 0, 255).astype (np.uint8), 'L').save (os.path.join (out, key + '_tone.png'), optimize=True)
		Image.fromarray (np.clip (C.h * 1e6 + 32768.5, 0, 65535).astype (np.uint16)).save (os.path.join (out, key + '_height.png'), optimize=True)
		Image.fromarray (np.clip (C.marks * 255 + 0.5, 0, 255).astype (np.uint8), 'RGBA').save (os.path.join (out, key + '_marks.png'), optimize=True)
	with open (os.path.join (out, 'layout.json'), 'w', newline='\n') as f:
		json.dump ({'hash': layout_hash (A, info), 'materials': {k: v[0] for k, v in MATERIALS.items ()}}, f, indent=1, sort_keys=True); f.write ('\n')
	return bakes


if __name__ == '__main__':
	import build as bd
	parts = bd.geometry ()
	A, layout, info = bd.layout_of (parts)
	paint (parts, A, info, bd.CUTS, bd.HARD, bd.H)
	print ('PAINT layers written to', os.path.join (HERE, 'paint'))
