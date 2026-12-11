# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Kerosene engine, large: a gas-generator kerosene / liquid-oxygen booster
engine of the 1 MN class under a 3.0 m thrust frame.

Built as such engines are: a thrust frame (four bipods of swaged tubes from
a ring frame under the standard joint ring down to a machined thrust block),
a cross-type gimbal bearing, the oxidiser dome and injector flanges, a
tube-wall thrust chamber (brazed coolant tubes, hat bands, a turnaround
manifold at the exit), the fuel inlet manifold about the chamber, a
turbopump beside the chamber (oxidiser pump over fuel pump over turbine) on
struts, a gas generator, high-pressure ducts with flanges, lagged oxidiser
ducts, propellant inlet ducts from the stage above with gimbal bellows, a
turbine exhaust duct with a heat exchanger dumped alongside the bell, two
gimbal actuators on outriggers, a harness, hoses and small lines on clamps.

A baked hero part: the bell's tube wall is the shared tiling material
(kit_nozzle) in heat-tinted pieces; everything else is baked into the family
sheet eng_kero_l. An original, generic design.

Frame: the forward node is at the origin, the engine hangs below (z < 0),
the nozzle's exit plane is z = -2.75. The turbopump is on +x.

Labels. Fixed with the stage: frame_ring, frame_ring_bolts, frame_box,
frame, frame_truss, frame_lines, frame_decals. Gimballed (everything below
the gimbal bearing at (0, 0, -0.70)): engine, engine_struts, engine_lines,
engine_decals, bell (four groups), bell_inner (two). Between the two:
actuators and actuator_valves (the rods bridge frame and engine), flex (the
inlet ducts' bellows), flex_lines (hoses, the harness's slack loop).
Thin detail without hulls (flagged): frame_truss, frame_lines,
engine_struts, engine_lines, actuator_valves, flex_lines.
"""

import math
import bmesh
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd

FAM = kd.FAMILIES['kerosene']
THRUST = 1.1e6      # vacuum [N]
GIMBAL = 6.0        # [deg]

TYPE = {
	'type': 'engine_kero_l', 'title': 'Kerosene engine, large', 'category': 'Engines', 'class': 'hero',
	'family': 'kerosene',
	'makes': {'thruster': {'group': 'main', 'gimbal': GIMBAL, 'plume': FAM['plume']}},
}

# what the construction, proportions and finish were taken from (public domain, NASA; linked, not copied)
REFS = [
	('A complete F-1 engine on its stand: tube-wall chamber with bands, turbopump, lagged ducts, wrap-around exhaust manifold', 'https://images.nasa.gov/details/6862832'),
	('H-1 engine installed on a Saturn IB stage: weathered tube-wall bell, turbine exhaust duct beside it, lines in the engine bay', 'https://images.nasa.gov/details/MSFC-1601398'),
	('H-1 engine being aligned: turbopump over the chamber, gimbal, exhaust duct with bellows along the bell', 'https://images.nasa.gov/details/6005818'),
	('H-1 engine major components: banded thrust chamber, oxidiser dome, pump and high-pressure duct', 'https://images.nasa.gov/details/0100532'),
	('Saturn I stage with eight H-1 engines: thrust structure, outriggers, actuators', 'https://images.nasa.gov/details/6100433'),
	('H-1 engines being installed in a stage: frame, inlet ducts with bellows', 'https://images.nasa.gov/details/6757861'),
]

def sizes ():
	return [{'id': '30', 'title': '3.0 m mount', 'diameter': 3.0, 'length': 2.75}]

D = 3.0
ZE = -2.75          # the exit plane
ZG = -0.70          # the gimbal's centre
XP = 0.68           # the turbopump's axis (x; y = 0)
NB = 64             # the bell's sides (kd.sides of its exit diameter)
TILES = (1, 2)      # kit_nozzle tiles about the bell above and below the band at s = 2.00, where each tube forks in two (128, 256 tubes)
S_FORK = 2.00

def S (r, g, b):
	"""an sRGB colour as the linear tint a zone wants"""
	f = lambda c: c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
	return (f (r), f (g), f (b))

# the bell's tube wall (shared, tiling), by station
BELL = [
	pl.shared ('kit_nozzle', (0.64, 0.76, 1.0), 'bell_throat'),     # heat-blued
	pl.shared ('kit_nozzle', (1.0, 0.94, 0.78), 'bell_mid'),        # straw
	pl.shared ('kit_nozzle', (0.88, 0.76, 0.62), 'bell_low'),       # brown
	pl.shared ('kit_nozzle', (0.78, 0.70, 0.60), 'bell_exit'),      # tan (new: no soot)
]
BELL_IN = [pl.shared ('kit_nozzle', (0.50, 0.46, 0.42), 'bell_inside'), pl.shared ('kit_nozzle', (0.36, 0.38, 0.46), 'bell_inside_deep')]
RING = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PRIMER = pl.shared ('kit_skin', (0.50, 0.56, 0.30), 'primer')

# the baked surfaces (metalness is set by hand: in the game a full metal in the shade of a crowded powerhead goes
# black, where the photographs show light grey castings and bright ducts)
PAINT = pl.zone ('base_paint', S (0.74, 0.76, 0.74), 'frame_paint', wear=0.55, dirt=0.45)
MACH = pl.zone ('base_metal', (0.92, 0.93, 0.95), 'machined', wear=0.2, dirt=0.4, metal=0.6)
CAST = pl.zone ('base_steel', (1.95, 1.96, 2.0), 'cast', rough=0.12, dirt=0.45, wear=0.25, metal=0.25)
DOME = pl.zone ('base_steel', (1.70, 1.72, 1.78), 'dome', rough=0.05, dirt=0.45, wear=0.3, metal=0.3)
STEEL = pl.zone ('base_metal', (0.88, 0.88, 0.90), 'stainless', dirt=0.4, metal=0.65)
BAND = pl.zone ('base_metal', (0.86, 0.85, 0.80), 'band', dirt=0.45, wear=0.3, metal=0.6, grad=(-1.3, -2.75, (0.52, 0.47, 0.42)))
JACKET = pl.zone ('base_steel', (1.35, 1.34, 1.40), 'jacket', dirt=0.45, wear=0.3, metal=0.4)
TURB = pl.zone ('base_steel', (1.75, 1.32, 0.95), 'turbine', dirt=0.45, wear=0.2, metal=0.45, grad=(-1.40, -1.70, (1.05, 0.98, 1.40)))
HOT = pl.zone ('base_steel', (1.85, 1.45, 0.98), 'exhaust', dirt=0.4, wear=0.15, metal=0.45, grad=(-1.75, -2.65, (0.72, 0.64, 0.72)))
SOOT = pl.zone ('base_steel', (0.55, 0.52, 0.50), 'soot', rough=0.1)   # (the injector face and duct mouths: new, unfired)
CLOTH = pl.zone ('base_cloth', (1.0, 0.99, 0.96), 'lagging', dirt=0.6)
RUBBER = pl.zone ('base_rubber', (1, 1, 1), 'rubber', dirt=0.2)
BLACK = pl.zone ('base_paint', S (0.10, 0.10, 0.11), 'black', wear=0.6, dirt=0.3)
CHROME = pl.zone ('base_metal', (1.0, 1.0, 1.0), 'chrome', dirt=0.3, metal=0.9)
AN_BLUE = pl.zone ('base_metal', S (0.16, 0.30, 0.72), 'an_blue', dirt=0.3, metal=0.5)
AN_RED = pl.zone ('base_metal', S (0.75, 0.13, 0.10), 'an_red', dirt=0.3, metal=0.5)
CADMIUM = pl.zone ('base_metal', S (0.88, 0.78, 0.48), 'cadmium', dirt=0.4, metal=0.5)


# ----------------------------------------------------------------------
# the chamber's and bell's contour: s = -z from the injector face (1.00) to the exit (2.75)

S_INJ, S_CH, S_TH, S_EX = 1.00, 1.20, 1.40, -ZE
R_CH, R_TH, R_EX = 0.29, 0.185, 0.733
WALL = 0.012
_RA, _TN, _TE = 0.07, math.radians (32.0), math.radians (10.0)
_SN, _RN = S_TH + _RA * math.sin (_TN), R_TH + _RA * (1 - math.cos (_TN))
_SQ = (R_EX - _RN + math.tan (_TN) * _SN - math.tan (_TE) * S_EX) / (math.tan (_TN) - math.tan (_TE))
_RQ = _RN + math.tan (_TN) * (_SQ - _SN)

def r_in (s):
	"""the inner wall's radius at s = -z"""
	if s <= S_CH: return R_CH
	if s <= S_TH: return R_TH + (R_CH - R_TH) * (1 + math.cos (math.pi * (s - S_CH) / (S_TH - S_CH))) / 2
	if s <= _SN: return R_TH + _RA * (1 - math.cos (math.asin ((s - S_TH) / _RA)))
	# (a parabola from the throat's arc to the exit: a quadratic Bezier, solved for its parameter)
	a, b, c = _SN - 2 * _SQ + S_EX, 2 * (_SQ - _SN), _SN - s
	t = (-b + math.sqrt (max (0.0, b * b - 4 * a * c))) / (2 * a) if abs (a) > 1e-9 else -c / b
	return (1 - t) ** 2 * _RN + 2 * t * (1 - t) * _RQ + t * t * R_EX

def r_out (s): return r_in (s) + WALL

BANDS = [1.20, 1.30, 1.40, 1.52, 1.66, 1.82, 2.00, 2.20, 2.42, 2.62]     # hat bands (s)
BAND_W = {1.20: 0.050, 1.40: 0.056}
SPLITS = [1.52, 2.00, 2.42]                                             # where the wall's tint steps (under a band)
STATIONS = [1.20, 1.25, 1.30, 1.35, 1.40, _SN, 1.48, 1.52, 1.59, 1.66, 1.74, 1.82, 1.91, 2.00, 2.10, 2.20, 2.31, 2.42, 2.52, 2.62, 2.70]


# ----------------------------------------------------------------------
# helpers (candidates for partlib: P, place, flange, bellows, ring_band, pipe)

def P (r, az, z):
	a = math.radians (az)
	return (r * math.cos (a), r * math.sin (a), z)

def V (p): return Vector (p)

def unit (p): return Vector (p).normalized ()

def place (bm, p0, p1, side=(0, 0, 1)):
	"""a shape built along +z from the origin laid from p0 towards p1, its local x turned towards side"""
	w = (V (p1) - V (p0)).normalized ()
	u = V (side) - w * V (side).dot (w)
	u = u.normalized () if u.length > 1e-6 else w.orthogonal ().normalized ()
	v = w.cross (u)
	M = Matrix ((u, v, w)).transposed ().to_4x4 ()
	M.translation = V (p0)
	return pl.transform (bm, M)

def flange (p, d, rp, rf, t, n=16, nb=12, br=0.0065, bh=0.006, dens=1.0, both=True):
	"""a bolted flange (pair) about the point p on a pipe along d: (the drawn disc, its bolt heads for the bake)"""
	low = pl.lathe ([(rp, -t / 2), (rf, -t / 2), (rf, t / 2), (rp, t / 2)], n, dens=dens)
	rb = (rp + rf) / 2 + 0.004
	hi = pl.bolts_on_circle (rb, nb, t / 2, r=br, h=bh)
	if both: hi = pl.join (hi, pl.bolts_on_circle (rb, nb, -t / 2, r=br, h=bh, down=True))
	# (the pair's seam: a groove cannot be cut, so a proud gasket line)
	hi = pl.join (hi, pl.lathe ([(rf, -0.002), (rf + 0.0025, -0.002), (rf + 0.0025, 0.002), (rf, 0.002)], n))
	q = V (p) + unit (d)
	return pl.along (low, p, q), pl.along (hi, p, q)

def ring_band (r, z0, z1, n=24, h=0.005):
	"""a strap or weld land about z (bake detail)"""
	e = min (0.004, (z1 - z0) / 3)
	return pl.lathe ([(r - 0.002, z0), (r + h, z0 + e), (r + h, z1 - e), (r - 0.002, z1)], n)

def torus (R, r, n=48, m=10, z=0.0, dens=1.0):
	"""a torus about z, its outside out (pl.torus comes inside out: its profile already runs the outer way and is then flipped)"""
	prof = [(R + r * math.cos (2 * math.pi * k / m), z + r * math.sin (2 * math.pi * k / m)) for k in range (m + 1)]
	return pl.lathe (prof, n, dens=dens)

def bead (r, z, n=24, rr=0.004):
	"""a weld bead about z (bake detail)"""
	return torus (r, rr, n=n, m=6, z=z)

def bellows (r, L, conv, amp=0.016, n=16, dens=1.0):
	"""a metal bellows along +z from the origin: end collars and conv convolutions"""
	c = 0.035
	prof = [(r, 0.0), (r + 0.008, 0.004), (r + 0.008, c - 0.004), (r, c)]
	pitch = (L - 2 * c) / conv
	for i in range (conv):
		z = c + pitch * i
		prof += [(r + amp, z + pitch * 0.25), (r + amp, z + pitch * 0.55), (r, z + pitch * 0.8)]
	prof += [(r, L - c), (r + 0.008, L - c + 0.004), (r + 0.008, L - 0.004), (r, L)]
	return pl.lathe (prof, n, dens=dens)

def path_frames (pts):
	"""(point, direction) at the ends of a path"""
	return (V (pts[0]), unit (V (pts[1]) - V (pts[0]))), (V (pts[-1]), unit (V (pts[-1]) - V (pts[-2])))

def clamp_block (p, d, r, pad=0.012):
	"""a line's clamp: a cushioned loop about the line at p (the line along d) on a foot towards the axis"""
	loop = pl.lathe ([(r + 0.001, -0.009), (r + 0.007, -0.009), (r + 0.007, 0.009), (r + 0.001, 0.009)], 8, dens=0.6)
	return pl.along (loop, V (p) - unit (d) * 0.0, V (p) + unit (d))

def line (points, r, bend=0.05, n=5, dens=0.6, segs=2):
	"""a thin line or hose: pl.tube with each corner rounded in a few segments only"""
	return pl.tube (rounded (points, bend, segs), r, n=n, dens=dens)

def rounded (points, bend, segs=5):
	"""a path with its corners rounded as pl.tube rounds them (segs = 5), or in fewer segments"""
	pts = [V (p) for p in points]
	out = [pts[0]]
	for k in range (1, len (pts) - 1):
		a, b, c = pts[k - 1], pts[k], pts[k + 1]
		d0, d1 = (a - b).normalized (), (c - b).normalized ()
		ang = d0.angle (d1)
		t = min (bend / math.tan (ang / 2), 0.45 * (a - b).length, 0.45 * (c - b).length) if ang < math.pi - 1e-3 else 0
		if t < 1e-6: out.append (b); continue
		p0, p1 = b + d0 * t, b + d1 * t
		for i in range (segs + 1):
			f = i / segs
			out.append ((1 - f) ** 2 * p0 + 2 * f * (1 - f) * b + f * f * p1)
	out.append (pts[-1])
	return out

def hull_path (part, points, r, n=8):
	"""a bent duct's hull: rings about the path's points (every vertex on the duct)"""
	pts = [V (p) for p in points]
	out = []
	for k, p in enumerate (pts):
		w = (pts[min (k + 1, len (pts) - 1)] - pts[max (k - 1, 0)]).normalized ()
		u = w.orthogonal ().normalized (); v = w.cross (u)
		out += [tuple (p + (u * math.cos (2 * math.pi * i / n) + v * math.sin (2 * math.pi * i / n)) * r) for i in range (n)]
	part.hull (out)

def hull_rev (part, prof, p0, p1, n=12):
	"""a body of revolution's hull about the axis from p0 towards p1: prof [(r, distance along the axis from p0)]"""
	w = (V (p1) - V (p0)).normalized ()
	u = w.orthogonal ().normalized (); v = w.cross (u)
	part.hull ([tuple (V (p0) + w * t + (u * math.cos (2 * math.pi * i / n) + v * math.sin (2 * math.pi * i / n)) * (r / math.cos (math.pi / n))) for r, t in prof for i in range (n)])

def hull_cyl (part, p0, p1, r, n=10):
	"""a (slanted) cylinder's hull"""
	w = (V (p1) - V (p0)).normalized ()
	u = w.orthogonal ().normalized (); v = w.cross (u)
	rr = r / math.cos (math.pi / n)
	part.hull ([tuple (V (p) + (u * math.cos (2 * math.pi * i / n) + v * math.sin (2 * math.pi * i / n)) * rr) for p in (p0, p1) for i in range (n)])


def build (part, sz, look):
	R = D / 2
	hi_frame, hi_eng = [], []      # bake-only detail, joined at the end by material
	highs = {}
	def high (bm, mat): highs.setdefault (mat, []).append (bm)

	# ------------------------------------------------------------------
	# the thrust frame (fixed)
	ring, bolts = pl.joint_ring (D, 0.0, up=False)
	part.add (ring, RING, 'frame_ring')
	part.add (bolts, RING, 'frame_ring_bolts', lod=False)
	# the ring frame under the joint ring: a box section, primed
	kf = pl.tiles_about (R)
	e = kd.RING_PROFILE[0]
	box = [(R + e[0], -e[1]), (R - 0.10, -e[1]), (R - 0.10, -0.20), (R, -0.20), (R, -kd.RING_PROFILE[-1][1])]
	part.add (pl.lathe (box, kd.sides (D), tiles=kf), PRIMER, 'frame_box', smooth=30)

	# the thrust block: a machined hub with four arms, a bipod of swaged tubes from each arm's end to the ring frame
	hub = pl.lathe ([(0.0, -0.62), (0.17, -0.62), (0.20, -0.59), (0.20, -0.51), (0.14, -0.47), (0.0, -0.47)], 24)
	part.add (hub, MACH, 'frame', bevel=0.004)
	high (pl.bolts_on_circle (0.09, 8, -0.47, r=0.011, h=0.008), CADMIUM)
	high (ring_band (0.20, -0.575, -0.525, 24, 0.004), MACH)
	ZA, RA_, RL = -0.555, 0.43, 1.365
	def arm (i, a):
		b = pl.box (0.30, 0.10, 0.10, (0.30, 0, ZA))
		# (lightening pockets are baked: a raised land round each side's edge)
		c = pl.box (0.05, 0.19, 0.075, (0.445, 0, ZA))          # the clevis block the two struts pin into
		return pl.join (b, c)
	part.add (pl.ring_of (4, arm, a0=45.0), MACH, 'frame', bevel=0.006)
	def arm_high (i, a):
		out = []
		for sy in (-1, 1):
			out.append (pl.box (0.20, 0.004, 0.06, (0.29, sy * 0.051, ZA)))
			out.append (pl.along (pl.bolt (0.012, 0.008), (0.445, sy * 0.06, ZA + 0.0375), (0.445, sy * 0.06, ZA + 1)))
			out.append (pl.along (pl.bolt (0.012, 0.008), (0.445, sy * 0.06, ZA - 0.0375), (0.445, sy * 0.06, ZA - 1)))
		return pl.join (*out)
	high (pl.ring_of (4, arm_high, a0=45.0), MACH)
	struts, lugs, lug_hi, strut_hi = [], [], [], []
	for i in range (4):
		A = 45.0 + 90.0 * i
		for sg in (-1, 1):
			az = A + sg * 28.0
			t = V (P (1.0, A + 90.0, 0.0)) * (sg * 0.06)
			p0 = V (P (RA_ + 0.015, A, ZA)) + t
			p1 = V (P (RL, az, -0.245))
			L = (p1 - p0).length
			prof = [(0.020, 0.0), (0.020, 0.07), (0.043, 0.17), (0.043, L - 0.17), (0.020, L - 0.07), (0.020, L)]
			struts.append (pl.along (pl.lathe (prof, 12, caps=(True, True)), p0, p1))
			for zz in (0.17, L - 0.17): strut_hi.append (pl.along (bead (0.043, zz, 12, 0.0035), p0, p1))
			for zz in (0.035, L - 0.035): strut_hi.append (pl.along (ring_band (0.020, zz - 0.012, zz + 0.012, 8, 0.006), p0, p1))
			# the lug under the ring frame
			lug = pl.join (pl.box (0.13, 0.11, 0.045, (R - 0.075, 0, -0.2225)), pl.box (0.06, 0.016, 0.07, (RL, 0.034, -0.265)), pl.box (0.06, 0.016, 0.07, (RL, -0.034, -0.265)))
			lugs.append (pl.rot (lug, 'z', az))
			lh = [pl.along (pl.bolt (0.010, 0.007), (R - 0.075 + sx * 0.045, sy * 0.038, -0.245), (R - 0.075 + sx * 0.045, sy * 0.038, -1.0)) for sx in (-1, 1) for sy in (-1, 1)]
			lh += [pl.along (pl.bolt (0.013, 0.008), (RL, sy * 0.042, -0.268), (RL, sy * 1.0, -0.268)) for sy in (-1, 1)]
			lug_hi.append (pl.rot (pl.join (*lh), 'z', az))
	part.add (pl.join (*struts), PAINT, 'frame_truss', bevel=0.003, detail=True)
	part.add (pl.join (*lugs), MACH, 'frame_truss', bevel=0.004, detail=True)
	high (pl.join (*strut_hi), PAINT)
	high (pl.join (*lug_hi), CADMIUM)

	# the gimbal bearing: the frame's yoke (ears on +-y carrying the y pin), the cross, the engine's yoke (ears on +-x)
	yoke_f = pl.join (pl.box (0.15, 0.036, 0.17, (0, 0.10, -0.695)), pl.box (0.15, 0.036, 0.17, (0, -0.10, -0.695)))
	part.add (yoke_f, MACH, 'frame', bevel=0.006)
	part.add (pl.rod ((0, -0.135, ZG), (0, 0.135, ZG), 0.034, n=12), CHROME, 'frame', bevel=0.003)
	for sy in (-1, 1): high (pl.along (pl.lathe ([(0.050, 0), (0.050, 0.006), (0.034, 0.006)], 12), (0, sy * 0.118, ZG), (0, sy, ZG)), CADMIUM)
	cross = pl.box (0.125, 0.125, 0.105, (0, 0, ZG))
	part.add (cross, JACKET, 'engine', bevel=0.008)
	part.add (pl.rod ((-0.135, 0, ZG), (0.135, 0, ZG), 0.034, n=12), CHROME, 'engine', bevel=0.003)
	for sx in (-1, 1): high (pl.along (pl.lathe ([(0.050, 0), (0.050, 0.006), (0.034, 0.006)], 12), (sx * 0.118, 0, ZG), (sx, 0, ZG)), CADMIUM)
	yoke_e = pl.join (pl.box (0.036, 0.15, 0.155, (0.10, 0, -0.7025)), pl.box (0.036, 0.15, 0.155, (-0.10, 0, -0.7025)))
	part.add (yoke_e, MACH, 'engine', bevel=0.006)
	part.add (pl.lathe ([(0.0, -0.80), (0.19, -0.80), (0.19, -0.775), (0.0, -0.775)], 24), MACH, 'engine', bevel=0.004)
	high (pl.bolts_on_circle (0.16, 12, -0.775, r=0.010, h=0.008), CADMIUM)

	# ------------------------------------------------------------------
	# the oxidiser dome, injector flanges, chamber jacket, fuel manifold
	dome = [(0.35, -0.94)] + [(0.19 + 0.16 * math.cos (math.radians (t)), -0.94 + 0.14 * math.sin (math.radians (t))) for t in (15, 30, 45, 60, 75)] + [(0.19, -0.80), (0.10, -0.80)]
	part.add (pl.lathe (dome, 40, sectors=2), DOME, 'engine', smooth=50)
	def dome_rib (i, a):
		# (cast ribs up the dome: thin blades following it, baked)
		pts = [(0.19 + 0.16 * math.cos (math.radians (t)), -0.94 + 0.14 * math.sin (math.radians (t))) for t in (8, 30, 52, 74)]
		out = []
		for (r0, z0), (r1, z1) in zip (pts[:-1], pts[1:]):
			out.append (pl.rod ((r0 + 0.002, 0, z0), (r1 + 0.002, 0, z1), 0.006, n=4, caps=False))
		return pl.join (*out)
	high (pl.ring_of (16, dome_rib, a0=11.25), DOME)
	fl = [(0.33, -1.005), (0.375, -1.005), (0.375, -0.978), (0.362, -0.975), (0.362, -0.965), (0.375, -0.962), (0.375, -0.935), (0.345, -0.935)]
	part.add (pl.lathe (fl, 48, sectors=2), MACH, 'engine', smooth=30, bevel=0.003)
	part.add (pl.bolts_on_circle (0.3605, 36, -0.935, r=0.0085, h=0.011), CADMIUM, 'engine', lod=False, high=True)
	high (pl.bolts_on_circle (0.3605, 36, -1.005, r=0.0085, h=0.009, down=True), CADMIUM)
	part.add (pl.lathe ([(r_out (S_CH) + 0.004, -S_CH), (0.312, -1.17), (0.312, -1.005)], 48, sectors=2), JACKET, 'engine', smooth=30)
	high (ring_band (0.312, -1.175, -1.155, 48), JACKET)
	part.add (torus (0.352, 0.050, n=40, m=8, z=-1.085), STEEL, 'engine', smooth=60)
	for a in range (0, 360, 45): high (pl.rot (pl.along (bead (0.050, 0.0, 10, 0.003), (0.352, 0, -1.085), (0.352, 1, -1.085)), 'z', a + 20.0), STEEL)
	# the injector's face, seen up the bell
	part.add (pl.lathe ([(0.0, -S_INJ), (R_CH + 0.002, -S_INJ)], 32, dens=0.5), SOOT, 'engine', lod=False)
	for rr in (0.05, 0.10, 0.15, 0.20, 0.25): high (ring_band (rr, 0, 0.004, 32, 0.003).copy () if False else pl.lathe ([(rr - 0.012, -S_INJ), (rr - 0.008, -S_INJ - 0.004), (rr + 0.008, -S_INJ - 0.004), (rr + 0.012, -S_INJ)], 32), SOOT)

	# ------------------------------------------------------------------
	# the tube wall: outside in four heat-tinted pieces (exit to chamber), inside dark; hat bands over it
	arcs = {}
	sts = sorted (STATIONS, reverse=True)       # from the exit up: z increasing
	acc, prev = 0.0, None
	for s in sts:
		if prev is not None: acc += math.hypot (r_out (s) - r_out (prev), s - prev)
		arcs[s] = acc; prev = s
	edges = [sts[0]] + sorted (SPLITS, reverse=True) + [sts[-1]]
	for k in range (len (edges) - 1):
		seg = [s for s in sts if edges[k + 1] <= s <= edges[k]]
		part.add (pl.lathe ([(r_out (s), -s) for s in seg], NB, tiles=TILES[1 if seg[0] > S_FORK else 0], v0=arcs[seg[0]] / pl.T), BELL[3 - k], 'bell', smooth=60)
	ins = [S_INJ, 1.20, 1.30, 1.40, _SN, 1.52, 1.66, 1.82, 2.00, 2.20, 2.42, 2.62, S_EX]
	for k, (a, b) in enumerate (((S_INJ, S_FORK), (S_FORK, S_EX))):
		seg = [s for s in ins if a <= s <= b]
		part.add (pl.lathe ([(r_in (s), -s) for s in seg], NB, tiles=TILES[k], v0=seg[0] / pl.T), BELL_IN[1 - k], 'bell_inner', smooth=60)
	for s in BANDS:
		w, h = BAND_W.get (s, 0.034), 0.012
		prof = [(r_out (s + w / 2) - 0.001, -(s + w / 2)), (r_out (s + w / 2 - 0.008) + h, -(s + w / 2 - 0.008)), (r_out (s - w / 2 + 0.008) + h, -(s - w / 2 + 0.008)), (r_out (s - w / 2) - 0.001, -(s - w / 2))]
		rm = r_out (s)
		part.add (pl.lathe (prof, NB, sectors=max (1, round (2 * math.pi * rm / 1.6))), BAND, 'engine', smooth=50, bevel=0.003)
		# the band's buckle: a bolted joint
		bk = pl.box (0.024, 0.07, w * 0.8, (rm + h + 0.008, 0, -s))
		high (pl.rot (bk, 'z', 97.0 + 40.0 * BANDS.index (s)), BAND)
	# the turnaround manifold at the exit: the exit plane is its flat lip
	rim = [(r_in (S_EX), ZE), (r_out (S_EX) + 0.020, ZE), (r_out (S_EX) + 0.024, ZE + 0.012), (r_out (2.71) + 0.024, -2.71), (r_out (2.70) + 0.012, -2.695), (r_out (2.70) - 0.001, -2.69)]
	part.add (pl.lathe (rim, NB, sectors=3), BAND, 'engine', smooth=50, bevel=0.003)

	# ------------------------------------------------------------------
	# the turbopump beside the chamber (axis parallel to the engine's, at x = XP): oxidiser pump, fuel pump, turbine
	def volute (zc, hz, r0, r1): return [(r0 + (r1 - r0) * math.sin (math.radians (t)), zc - hz * math.cos (math.radians (t))) for t in range (0, 181, 30)]
	vol_f, vol_o = volute (-1.32, 0.07, 0.20, 0.275), volute (-1.04, 0.09, 0.205, 0.285)
	pump = [(0.20, -1.41)] + vol_f + [(0.17, -1.24), (0.17, -1.16), (0.21, -1.16), (0.21, -1.14)] + vol_o + [(0.13, -0.92), (0.13, -0.88), (0.17, -0.88), (0.17, -0.86), (0.10, -0.86)]
	part.add (pl.move (pl.lathe (pump, 32, sectors=2), (XP, 0, 0)), CAST, 'engine', smooth=50, bevel=0.003)
	turb = [(0.105, -1.66), (0.14, -1.66), (0.14, -1.645), (0.115, -1.64), (0.20, -1.56), (0.23, -1.53), (0.23, -1.445), (0.255, -1.445), (0.255, -1.425), (0.19, -1.425), (0.19, -1.40)]
	part.add (pl.move (pl.lathe (turb, 32, sectors=2), (XP, 0, 0)), TURB, 'engine', smooth=50, bevel=0.003)
	ph = [pl.bolts_on_circle (0.238, 20, -1.425, r=0.008, h=0.008), pl.bolts_on_circle (0.238, 20, -1.445, r=0.008, h=0.008, down=True),
		pl.bolts_on_circle (0.193, 16, -1.14, r=0.008, h=0.008), pl.bolts_on_circle (0.193, 16, -1.16, r=0.008, h=0.008, down=True),
		pl.bolts_on_circle (0.152, 12, -0.88, r=0.007, h=0.007, down=True)]
	high (pl.move (pl.join (*ph), (XP, 0, 0)), CADMIUM)
	def body_rib (i, a): return pl.box (0.012, 0.012, 0.078, (0.172, 0, -1.20))
	high (pl.move (pl.ring_of (12, body_rib, a0=15.0), (XP, 0, 0)), CAST)
	def vol_rib (i, a):
		out = []
		for pts in (vol_f, vol_o):
			for (r0, z0), (r1, z1) in zip (pts[:-1], pts[1:]): out.append (pl.rod ((r0 + 0.002, 0, z0), (r1 + 0.002, 0, z1), 0.005, n=4, caps=False))
		return pl.join (*out)
	high (pl.move (pl.ring_of (10, vol_rib, a0=18.0), (XP, 0, 0)), CAST)
	high (pl.move (pl.join (ring_band (0.23, -1.50, -1.48, 24, 0.004), bead (0.20, -1.56, 24), bead (0.118, -1.638, 24)), (XP, 0, 0)), TURB)
	# the turbine's inlet manifold and the gas generator on -y: a combustor with a domed injector head
	part.add (pl.move (torus (0.245, 0.042, n=24, m=8, z=-1.49), (XP, 0, 0)), TURB, 'engine', smooth=60)
	g0, g1 = (XP + 0.10, -0.23, -1.49), (XP + 0.10, -0.60, -1.49)
	gg = [(0.060, 0.0), (0.060, 0.03), (0.075, 0.07), (0.075, 0.25), (0.095, 0.25), (0.095, 0.27), (0.075, 0.27), (0.07, 0.31), (0.045, 0.345), (0.0, 0.355)]
	part.add (pl.along (pl.lathe (gg, 14), g0, g1), TURB, 'engine', smooth=40, bevel=0.003)
	high (pl.along (pl.join (pl.bolts_on_circle (0.086, 10, 0.25, r=0.006, h=0.006, down=True), pl.bolts_on_circle (0.086, 10, 0.27, r=0.006, h=0.006), bead (0.075, 0.075, 14)), g0, g1), CADMIUM)

	# the pump's mounts: struts to the injector flange and to the throat's band
	mounts, mh = [], []
	for sy in (-1, 1):
		for pa, pb in (((XP - 0.205, sy * 0.06, -1.15), (0.365, sy * 0.13, -0.99)), ((XP - 0.225, sy * 0.10, -1.435), (r_out (1.30) + 0.012, sy * 0.10, -1.30)),
				((XP - 0.16, sy * 0.05, -1.20), (r_out (1.20) + 0.02, sy * 0.16, -1.20))):
			mounts.append (pl.rod (pa, pb, 0.020, n=8))
			for q, o in ((pa, pb), (pb, pa)):
				mounts.append (pl.along (pl.lathe ([(0.034, -0.012), (0.034, 0.02), (0.020, 0.035)], 8, caps=(True, False)), q, o))
	part.add (pl.join (*mounts), MACH, 'engine_struts', bevel=0.002, detail=True)

	# ------------------------------------------------------------------
	# the propellant inlet ducts from the stage above: a flange under the joint plane, a gimbal bellows, a spool to the pump
	def inlet (x, y, r, z_bel, z_end, conv):
		top = pl.move (pl.lathe ([(r, z_bel), (r, -0.045)], 16), (x, y, 0))
		lo, hi = flange ((x, y, -0.035), (0, 0, 1), r - 0.004, r + 0.045, 0.022, 16, 12, both=False)
		hi2 = pl.move (pl.join (bead (r, -0.05, 16), bead (r, z_bel + 0.03, 16), ring_band (r, (z_bel - 0.05) / 2 - 0.02, (z_bel - 0.05) / 2 + 0.02, 16, 0.004)), (x, y, 0))
		part.add (pl.join (top, lo), STEEL, 'frame', bevel=0.003)
		high (pl.join (pl.rot (hi, 'z', 0), hi2), STEEL)
		L = 0.24
		part.add (pl.move (bellows (r, L, conv), (x, y, z_bel - L)), STEEL, 'flex', smooth=75)
		return z_bel - L
	zb = inlet (XP, 0.0, 0.11, -0.50, -0.86, 7)
	spool = pl.move (pl.lathe ([(0.17, -0.86), (0.17, -0.84), (0.11, -0.84), (0.11, zb)], 16), (XP, 0, 0))
	part.add (spool, STEEL, 'engine', bevel=0.003)
	high (pl.move (pl.join (pl.bolts_on_circle (0.152, 12, -0.84, r=0.007, h=0.007), pl.lathe ([(0.17, -0.862), (0.173, -0.862), (0.173, -0.858), (0.17, -0.858)], 16)), (XP, 0, 0)), CADMIUM)
	FX, FY, RF = 0.57, 0.57, 0.09
	zb = inlet (FX, FY, RF, -0.52, -0.76, 7)
	fpts = [(FX, FY, zb), (FX, FY, -1.12), (XP, 0.50, -1.315), (XP, 0.255, -1.315)]
	part.add (pl.tube (fpts, RF, n=14, bend=0.14, caps=False), STEEL, 'engine', smooth=50)
	lo, hi = flange ((XP, 0.31, -1.315), (0, 1, 0), RF - 0.004, RF + 0.04, 0.036, 14, 12)
	part.add (lo, STEEL, 'engine', bevel=0.003); high (hi, CADMIUM)
	high (pl.move (pl.join (bead (RF, zb - 0.03, 14), ring_band (RF, -0.95, -0.91, 14, 0.004)), (FX, FY, 0)), STEEL)

	# ------------------------------------------------------------------
	# high-pressure ducts: two lagged oxidiser ducts from the pump's volute to the dome; the fuel duct through the main
	# fuel valve to the inlet manifold
	for sy in (-1, 1):
		pts = [(XP - 0.06, sy * 0.265, -1.04), (0.42, sy * 0.37, -1.03), (0.30, sy * 0.40, -0.87), (0.15, sy * 0.265, -0.875)]
		part.add (pl.tube (pts, 0.068, n=12, bend=0.11, caps=False), CLOTH, 'engine', smooth=50)
		(pa, da), (pb, db) = path_frames (pts)
		for q, d in ((pa + da * 0.05, da), (pb - db * 0.085, db)):
			lo, hi = flange (q, d, 0.06, 0.102, 0.03, 16, 10)
			part.add (lo, MACH, 'engine', bevel=0.003); high (hi, CADMIUM)
		# the lagging's straps and lacing, baked
		for f in (0.25, 0.5, 0.75):
			q = V (pts[1]) * (1 - f) + V (pts[2]) * f
			high (pl.along (ring_band (0.068, -0.011, 0.011, 12, 0.006), q, q + (V (pts[2]) - V (pts[1]))), MACH)
	fuel = [(XP - 0.05, -0.262, -1.315), (0.47, -0.45, -1.315), (0.30, -0.50, -1.15), (0.155, -0.345, -1.09)]
	part.add (pl.tube (fuel, 0.055, n=12, bend=0.10, caps=False), STEEL, 'engine', smooth=50)
	(pa, da), (pb, db) = path_frames (fuel)
	for q, d in ((pa + da * 0.05, da), (pb - db * 0.07, db)):
		lo, hi = flange (q, d, 0.05, 0.088, 0.03, 16, 10)
		part.add (lo, STEEL, 'engine', bevel=0.003); high (hi, CADMIUM)
	# the main fuel valve: a ball valve's body in the duct, its actuator on top
	vq = V (fuel[1]) * 0.45 + V (fuel[2]) * 0.55
	vd = unit (V (fuel[2]) - V (fuel[1]))
	body = pl.lathe ([(0.050, -0.10), (0.092, -0.10), (0.092, -0.085), (0.075, -0.08), (0.092, -0.03), (0.092, 0.03), (0.075, 0.08), (0.092, 0.085), (0.092, 0.10), (0.050, 0.10)], 12)
	part.add (pl.along (body, vq, vq + vd), CAST, 'engine', smooth=40, bevel=0.003)
	high (pl.along (pl.join (pl.bolts_on_circle (0.080, 8, 0.10, r=0.006, h=0.006), pl.bolts_on_circle (0.080, 8, -0.10, r=0.006, h=0.006, down=True)), vq, vq + vd), CADMIUM)
	vu = unit (V ((0.5, -0.6, 0.62)) - vd * V ((0.5, -0.6, 0.62)).dot (vd))
	act_v = pl.lathe ([(0.035, 0.07), (0.05, 0.085), (0.05, 0.10), (0.042, 0.10), (0.042, 0.22), (0.048, 0.22), (0.048, 0.235), (0.0, 0.235)], 10)
	part.add (pl.along (act_v, vq, vq + vu), BLACK, 'engine_lines', smooth=40, bevel=0.003, detail=True)
	valve_top = vq + vu * 0.20

	# ------------------------------------------------------------------
	# the turbine's exhaust: a heat exchanger under the turbine, then a duct dumped alongside the bell
	ex = [(XP, 0, -1.66), (XP + 0.01, 0, -1.90), (r_out (2.25) + 0.165, 0, -2.25), (r_out (2.60) + 0.165, 0, -2.60)]
	part.add (pl.tube (ex, 0.10, n=16, bend=0.30, caps=False), HOT, 'engine', smooth=50)
	hx = pl.lathe ([(0.10, -1.875), (0.145, -1.85), (0.145, -1.70), (0.10, -1.675)], 16)
	part.add (pl.move (hx, (XP + 0.004, 0, 0)), HOT, 'engine', smooth=40, bevel=0.003)
	high (pl.move (pl.join (ring_band (0.145, -1.84, -1.82, 16, 0.004), ring_band (0.145, -1.73, -1.71, 16, 0.004), bead (0.10, -1.88, 16)), (XP + 0.004, 0, 0)), HOT)
	(pa, da), (pb, db) = path_frames (ex)
	lip = pl.lathe ([(0.100, -0.03), (0.104, -0.03), (0.104, 0.0), (0.090, 0.0), (0.090, -0.22), (0.0, -0.22)], 16)
	part.add (pl.along (pl.lathe ([(0.100, -0.03), (0.104, -0.03), (0.104, 0.0), (0.090, 0.0)], 16), pb, pb + db), HOT, 'engine', bevel=0.002)
	part.add (pl.along (pl.lathe ([(0.090, 0.0), (0.090, -0.22), (0.0, -0.22)], 16, dens=0.5), pb, pb + db), SOOT, 'engine', lod=False)
	ex_end = pb
	# its straps: a band about the duct on two legs to the bell's hat band, at three bands
	straps = []
	for s in (2.00, 2.20, 2.42):
		# (the duct's centre at this station, by its path's last two legs)
		f = (s - 1.90) / (2.25 - 1.90) if s < 2.25 else None
		c = V (ex[1]) * (1 - f) + V (ex[2]) * f if f is not None else V (ex[2]) + (V (ex[3]) - V (ex[2])) * ((s - 2.25) / 0.35)
		d = unit (V (ex[2]) - V (ex[1])) if f is not None else unit (V (ex[3]) - V (ex[2]))
		straps.append (pl.along (pl.lathe ([(0.100, -0.016), (0.108, -0.016), (0.108, 0.016), (0.100, 0.016)], 16), c, c + d))
		for sy in (-1, 1):
			straps.append (pl.rod ((c.x - 0.02, sy * 0.10, c.z), (r_out (s) + 0.012, sy * 0.13, -s), 0.011, n=6, dens=0.7))
	part.add (pl.join (*straps), BAND, 'engine_struts', bevel=0.002, detail=True)

	# ------------------------------------------------------------------
	# the gimbal actuators (azimuths 135 and 225): from a lug under the ring frame to an outrigger on the chamber
	act, act_blk, act_rod, outr = [], [], [], []
	servo = []
	for az in (135.0, 225.0):
		p0 = V (P (RL - 0.005, az, -0.265))
		p1 = V (P (0.55, az, -1.21))
		L = (p1 - p0).length
		# the frame's lug
		lug = pl.join (pl.box (0.15, 0.13, 0.045, (R - 0.085, 0, -0.2225)), pl.box (0.07, 0.018, 0.085, (RL - 0.005, 0.040, -0.262)), pl.box (0.07, 0.018, 0.085, (RL - 0.005, -0.040, -0.262)))
		part.add (pl.rot (lug, 'z', az), MACH, 'frame_truss', bevel=0.004, detail=True)
		high (pl.rot (pl.join (*[pl.along (pl.bolt (0.014, 0.008), (RL - 0.005, sy * 0.049, -0.265), (RL - 0.005, sy, -0.265)) for sy in (-1, 1)]), 'z', az), CADMIUM)
		side = V (P (1.0, az + 90.0, 0.0))
		body = pl.lathe ([(0.0, -0.035), (0.03, -0.035), (0.03, 0.03), (0.022, 0.05), (0.022, 0.09), (0.066, 0.10), (0.066, 0.115), (0.058, 0.12), (0.058, 0.60), (0.066, 0.605), (0.066, 0.63), (0.04, 0.64), (0.04, 0.67), (0.03, 0.675)], 14)
		act_blk.append (place (body, p0, p1, side))
		rodp = pl.lathe ([(0.024, 0.66), (0.024, L - 0.09), (0.034, L - 0.08), (0.034, L - 0.05), (0.022, L - 0.04), (0.03, L - 0.03), (0.03, L + 0.035), (0.0, L + 0.035)], 12)
		act_rod.append (place (rodp, p0, p1, side))
		sv = pl.join (pl.box (0.085, 0.07, 0.15, (0.092, 0, 0.30)), pl.box (0.05, 0.05, 0.06, (0.092, 0, 0.405)), pl.rod ((0.06, 0, 0.52), (0.10, 0, 0.52), 0.02, n=8), pl.rod ((0.10, 0, 0.52), (0.10, 0, 0.43), 0.012, n=6))
		act.append (place (sv, p0, p1, side))
		w = (p1 - p0).normalized ()
		u = (side - w * side.dot (w)).normalized ()
		servo.append ((p0 + w * 0.405 + u * 0.092, w, u))
		high (place (pl.join (ring_band (0.058, 0.20, 0.215, 14, 0.003), ring_band (0.058, 0.50, 0.515, 14, 0.003), pl.bolts_on_circle (0.052, 8, 0.115, r=0.006, h=0.005, down=True)), p0, p1, side), BLACK)
		# the outrigger: four tubes from the injector flange and the chamber's band to a lug
		for da in (-14.0, 14.0):
			outr.append (pl.rod (P (0.37, az + da, -0.99), p1 + V ((0, 0, 0.02)), 0.017, n=8))
			outr.append (pl.rod (P (r_out (1.30) + 0.012, az + da * 1.3, -1.30), p1 - V ((0, 0, 0.02)), 0.017, n=8))
		outr.append (pl.rot (pl.join (pl.box (0.07, 0.018, 0.10, (0.55, 0.040, -1.21)), pl.box (0.07, 0.018, 0.10, (0.55, -0.040, -1.21))), 'z', az))
		high (pl.rot (pl.join (*[pl.along (pl.bolt (0.014, 0.008), (0.55, sy * 0.049, -1.21), (0.55, sy, -1.21)) for sy in (-1, 1)]), 'z', az), CADMIUM)
		hull_cyl (part, p0 - w * 0.03, p1 + w * 0.03, 0.068)
	part.add (pl.join (*act_blk), BLACK, 'actuators', smooth=40, bevel=0.003)
	part.add (pl.join (*act_rod), CHROME, 'actuators', smooth=40, bevel=0.002)
	part.add (pl.join (*act), MACH, 'actuator_valves', bevel=0.004, detail=True)
	part.add (pl.join (*outr), PAINT, 'engine_struts', bevel=0.003, detail=True)

	# ------------------------------------------------------------------
	# lines, hoses and the harness
	# the hydraulic manifold on the ring frame between the actuators, two hoses and a cable to each servo valve
	mb = pl.box (0.07, 0.26, 0.11, (-(R - 0.135), 0, -0.125))
	part.add (mb, MACH, 'frame', bevel=0.005)
	high (pl.join (*[pl.along (pl.bolt (0.009, 0.006), (-(R - 0.17), sy * 0.11, -0.125 + sz_ * 0.04), (0, sy * 0.11, -0.125 + sz_ * 0.04)) for sy in (-1, 1) for sz_ in (-1, 1)]), CADMIUM)
	hoses, nuts_b, nuts_r = [], [], []
	for (ps, w, u), sy in zip (servo, (1, -1)):
		for k, off in enumerate ((-0.018, 0.018)):
			a = V ((-(R - 0.17), sy * (0.05 + 0.04 * k), -0.125 + off * 2))
			b = ps + w * off + u * 0.025
			pts = [a, a + V ((0.07, 0, 0)), a + V ((0.16, sy * 0.10, -0.10)), b + u * 0.14 - w * 0.05, b + u * 0.05, b]
			hoses.append (line (pts, 0.011, bend=0.06))
			for q, d in ((a + V ((0.012, 0, 0)), V ((1, 0, 0))), (b + u * 0.012, u)):
				(nuts_b if k == 0 else nuts_r).append (pl.along (pl.lathe ([(0.016, -0.012), (0.016, 0.012)], 6, caps=(True, True), dens=0.7), q, q + d))
	part.add (pl.join (*hoses), RUBBER, 'flex_lines', smooth=60, detail=True)
	part.add (pl.join (*nuts_b), AN_BLUE, 'flex_lines', detail=True, lod=False)
	part.add (pl.join (*nuts_r), AN_RED, 'flex_lines', detail=True, lod=False)

	# the harness: a connector box on the ring frame (azimuth 205), down a strut to the thrust block, a slack loop over
	# the gimbal, round the injector flange, to the main fuel valve and the gas generator's igniter
	cb = pl.rot (pl.box (0.06, 0.20, 0.12, (R - 0.13, 0, -0.12)), 'z', 205.0)
	part.add (cb, PAINT, 'frame', bevel=0.005)
	high (pl.rot (pl.join (*[pl.along (pl.lathe ([(0.022, 0), (0.022, 0.014), (0.016, 0.014), (0.016, 0.03)], 10), (R - 0.16, sy * 0.05, -0.12), (0, sy * 0.05, -0.12)) for sy in (-1, 0, 1)]), 'z', 205.0), MACH)
	sA, sB = V (P (RL, 197.0, -0.245)), V (P (RA_ + 0.015, 225.0, ZA))
	up = V ((0, 0, 0.058))
	h1 = [V (P (R - 0.165, 205.0, -0.12)), V (P (R - 0.23, 204.0, -0.13)), sA + (sB - sA) * 0.12 + up, sA + (sB - sA) * 0.5 + up, sA + (sB - sA) * 0.88 + up, V (P (0.30, 225.0, -0.495)), V (P (0.215, 212.0, -0.50))]
	part.add (line (h1, 0.014, bend=0.05), RUBBER, 'frame_lines', smooth=60, detail=True)
	cl = []
	for f in (0.2, 0.5, 0.8):
		q = sA + (sB - sA) * f
		cl.append (pl.along (pl.lathe ([(0.043, -0.01), (0.048, -0.01), (0.048, 0.01), (0.043, 0.01)], 12, dens=0.6), q, q + (sB - sA)))
		cl.append (pl.box (0.02, 0.02, 0.03, tuple (q + up * 0.85)))
	part.add (pl.join (*cl), MACH, 'frame_lines', detail=True, lod=False)
	h2 = [V (P (0.215, 212.0, -0.50)), V (P (0.30, 205.0, -0.56)), V (P (0.36, 198.0, -0.70)), V (P (0.33, 192.0, -0.84)), V (P (0.385, 190.0, -0.915))]
	part.add (line (h2, 0.014, bend=0.07), RUBBER, 'flex_lines', smooth=60, detail=True)
	h3 = [V (P (0.385, 190.0, -0.915))] + [V (P (0.392, a, -0.9475)) for a in range (206, 296, 22)] + [V (P (0.44, 304.0, -0.99)), valve_top + V ((0, 0, 0.05)), valve_top + V ((0, 0, 0.005))]
	part.add (line (h3, 0.014, bend=0.03), RUBBER, 'engine_lines', smooth=60, detail=True)
	high (pl.join (*[pl.along (pl.box (0.036, 0.012, 0.03, (0.012, 0, 0)), P (0.380, a, -0.9475), P (0.380, a, 0.0)) for a in (212, 248, 284)]), MACH)
	# the igniter's lead: from the harness at the flange down to the gas generator's head
	gg_head = V (g0) + (V (g1) - V (g0)).normalized () * 0.33
	h4 = [V (P (0.392, 284.0, -0.9475)), V (P (0.46, 286.0, -1.00)), V ((XP + 0.19, -0.52, -1.20)), gg_head + V ((0.03, 0, 0.11)), gg_head + V ((0.0, 0, 0.05))]
	part.add (line (h4, 0.009, bend=0.05), RUBBER, 'engine_lines', smooth=60, detail=True)
	part.add (pl.along (pl.lathe ([(0.02, 0.0), (0.02, 0.03), (0.014, 0.03), (0.014, 0.075)], 8, caps=(False, True)), gg_head + V ((0, 0, -0.02)), gg_head + V ((0, 0, 1))), MACH, 'engine_lines', detail=True, lod=False)

	# the gas generator's feeds: a fuel line from the fuel duct's flange, an oxidiser line from the -y oxidiser duct,
	# through the generator's valve block to its head
	vb_c = V ((XP + 0.215, -0.50, -1.33))
	part.add (pl.box (0.07, 0.10, 0.11, tuple (vb_c)), CAST, 'engine_lines', bevel=0.005, detail=True)
	high (pl.join (*[pl.along (pl.bolt (0.007, 0.005), tuple (vb_c + V ((0.035, sy * 0.035, sz_ * 0.04))), tuple (vb_c + V ((1, sy * 0.035, sz_ * 0.04)))) for sy in (-1, 1) for sz_ in (-1, 1)]), CADMIUM)
	gl = []
	gl.append (line ([V (fuel[0]) + V ((-0.01, -0.05, 0.055)), V ((XP + 0.06, -0.40, -1.24)), V ((XP + 0.20, -0.42, -1.26)), vb_c + V ((0, 0.05, 0.03))], 0.015, bend=0.05))
	gl.append (line ([V ((XP - 0.02, -0.33, -1.035)), V ((XP + 0.10, -0.40, -1.05)), V ((XP + 0.215, -0.47, -1.10)), vb_c + V ((0, 0.0, 0.055))], 0.015, bend=0.05))
	end = V (g1) + V ((0, 0.015, 0))
	gl.append (line ([vb_c + V ((0, -0.05, -0.02)), vb_c + V ((0, -0.13, -0.03)), end + V ((0.115, -0.03, 0.03)), end + V ((0, -0.05, 0.0)), end], 0.015, bend=0.04))
	gl.append (line ([vb_c + V ((0, -0.05, 0.02)), vb_c + V ((-0.02, -0.16, 0.0)), end + V ((0.0, -0.06, 0.10)), end + V ((0, 0.04, 0.07)), end + V ((0, 0.055, 0.02))], 0.012, bend=0.04))
	part.add (pl.join (*gl), STEEL, 'engine_lines', smooth=60, detail=True)

	# lines down the bell on clamps at the hat bands: a drain from the fuel manifold (azimuth 172) to a port on the
	# last band, a pressure line from the throat band's tap (azimuth 150) up to a transducer on the injector flange
	def bell_line (az, s0, s1, off, top=None, r=0.009):
		pts = ([top] if top is not None else []) + [V (P (r_out (s) + 0.016 + off, az, -s)) for s in BANDS if s0 <= s <= s1]
		clamps = [clamp_block (p, V ((0, 0, -1)), r) for p in pts[(1 if top is not None else 0):]]
		return line (pts, r, bend=0.05), pl.join (*clamps)
	l1, c1 = bell_line (172.0, 1.20, 2.62, 0.018, top=V (P (0.352 + 0.045, 172.0, -1.085)))
	l2, c2 = bell_line (150.0, 1.20, 1.66, 0.018, top=V (P (0.385, 150.0, -1.00)), r=0.007)
	part.add (pl.join (l1, l2), STEEL, 'engine_lines', smooth=60, detail=True)
	part.add (pl.join (c1, c2), MACH, 'engine_lines', detail=True, lod=False)
	part.add (pl.join (pl.along (pl.lathe ([(0.014, -0.012), (0.014, 0.014)], 6, caps=(True, True)), P (r_out (2.62) + 0.034, 172.0, -2.62), P (r_out (2.62) + 0.034, 172.0, -3.0)),
		pl.along (pl.lathe ([(0.012, -0.012), (0.012, 0.014)], 6, caps=(True, True)), P (r_out (1.66) + 0.034, 150.0, -1.66), P (r_out (1.66) + 0.034, 150.0, -3.0))), AN_BLUE, 'engine_lines', detail=True, lod=False)
	tr = pl.rot (pl.join (pl.box (0.05, 0.06, 0.07, (0.405, 0, -0.985)), pl.rod ((0.405, 0, -0.95), (0.405, 0, -0.91), 0.016, n=8)), 'z', 150.0)
	part.add (tr, BLACK, 'engine_lines', bevel=0.004, detail=True, lod=False)
	# the heat exchanger's coil lines: up from the exchanger to fittings on the pump's turbine flange
	hl = []
	for sy in (-1, 1):
		hl.append (line ([(XP + 0.004 + 0.10, sy * 0.105, -1.80), (XP + 0.20, sy * 0.15, -1.80), (XP + 0.27, sy * 0.17, -1.62), (XP + 0.20, sy * 0.14, -1.45), (XP + 0.17, sy * 0.125, -1.435)], 0.012, bend=0.05))
	part.add (pl.join (*hl), STEEL, 'engine_lines', smooth=60, detail=True)

	# ------------------------------------------------------------------
	# bake-only detail, by surface
	for mat, bms in highs.items (): part.add_high (pl.join (*bms), mat, bevel=0.0015)
	pl.bake (part, 'eng_kero_l', 2048, pl._work, ao_dist=0.3)

	# markings: stencils on the inlet ducts
	part.add (pl.move (pl.decal_cyl ('txt_lox', 0.11, -0.33, 0.07, 0.0, lift=0.003), (XP, 0, 0)), pl.DECAL, 'frame_decals')
	part.add (pl.move (pl.decal_cyl ('txt_caution', 0.145, -1.80, 0.045, 0.0, lift=0.003), (XP + 0.004, 0, 0)), pl.DECAL, 'engine_decals')
	part.add (pl.move (pl.decal_cyl ('txt_rp1', RF, -0.33, 0.06, 45.0, lift=0.003), (FX, FY, 0)), pl.DECAL, 'frame_decals')

	# ------------------------------------------------------------------
	# the node, the thruster, collision shapes
	part.node ('fwd', 'stack', (0, 0, 0), (0, 0, 1), D, up=(0, 1, 0))
	part.thruster ('main', (0, 0, ZE), (0, 0, -1))
	# hulls: every one convex with its corners on the drawn mesh. The frame's truss, the engine's struts, lines, hoses
	# and the servo valves are thin detail (their groups are flagged) and have none
	part.hull_lathe ([(R + 0.014, 0.0), (R + 0.014, -0.20)], 24)                                   # the ring frame (a disc)
	blk = [P (rr, 15.0 * i, zz) for rr, zz in ((0.14, -0.47), (0.20, -0.51), (0.20, -0.59), (0.17, -0.62)) for i in range (24)]
	for i in range (4):
		m = Matrix.Rotation (math.radians (45.0 + 90.0 * i), 3, 'Z')
		blk += [tuple (m @ V ((x, sy * y, ZA + sz_ * dz))) for x, y, dz in ((0.47, 0.095, 0.0375), (0.45, 0.05, 0.05)) for sy in (-1, 1) for sz_ in (-1, 1)]
	part.hull (blk)                                                                                 # the thrust block and its arms
	part.hull_lathe ([(0.19, -0.63), (0.20, -0.80), (0.31, -0.84), (0.385, -0.935), (0.385, -1.005), (0.41, -1.085), (r_out (1.40) + 0.018, -1.40)], 20)   # gimbal, dome, chamber
	part.hull_lathe ([(r_out (s) + 0.014, -s) for s in (1.40, 1.66, 2.00, 2.42)] + [(r_out (S_EX) + 0.022, ZE)], 20)   # the bell
	hull_rev (part, [(0.19, 0.86), (0.325, 1.04), (0.325, 1.49), (0.17, 1.66)], (XP, 0, 0), (XP, 0, -1), 16)   # the turbopump
	hull_rev (part, [(0.08, 0.0), (0.092, 0.26), (0.05, 0.345)], g0, g1, 10)                             # the gas generator
	hull_cyl (part, (XP, 0, -0.024), (XP, 0, -0.86), 0.13)                                          # the oxidiser inlet duct
	hull_cyl (part, (FX, FY, -0.024), (FX, FY, zb), RF + 0.02)                                      # the fuel inlet duct
	hull_path (part, rounded (fpts, 0.14), RF + 0.012)
	for sy in (-1, 1): hull_path (part, rounded ([(XP - 0.06, sy * 0.265, -1.04), (0.42, sy * 0.37, -1.03), (0.30, sy * 0.40, -0.87), (0.15, sy * 0.265, -0.875)], 0.11), 0.09)
	hull_path (part, rounded (fuel, 0.10), 0.08)
	hull_rev (part, [(0.11, 1.675), (0.15, 1.70), (0.15, 1.85), (0.11, 1.875)], (XP + 0.004, 0, 0), (XP + 0.004, 0, -1), 12)   # the heat exchanger
	hull_path (part, rounded (ex, 0.30), 0.106)                                                     # the exhaust duct

	# the numbers
	g = kd.G0
	engine = THRUST / (FAM['twr'] * g)
	frame = 0.12 * THRUST / 1000.0
	mass = round ((engine + frame) / 10.0) * 10.0
	return {
		'family': 'kerosene', 'thrust': THRUST,
		'mass': mass, 'massRule': 'engine: thrust / (%d x g0) = %.0f kg; thrust frame: 0.12 kg per kN = %.0f kg' % (FAM['twr'], engine, frame),
		'cg': [0, 0, -1.15], 'inertia': 'auto',
		'gimbal': {'range': GIMBAL, 'rate': 20},
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 8},
	}
