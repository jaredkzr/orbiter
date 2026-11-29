# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Kerosene engine, small: a gas-generator kerosene / liquid-oxygen engine
of the 250 kN class, the large engine's small sibling, in two sizes: on a
1.3 m thrust frame (under a 1.3 m tank), and bare on its mounting flange
(under an engine plate's mount, five to a 3.0 m plate, or on a bulkhead).

Built as small engines of this kind are: a machined mounting flange, a cast
thrust cone down to a cross-type gimbal bearing; the oxidiser dome and the
injector's flanges; a tube-wall chamber and bell (brazed coolant tubes, hat
bands, the fuel manifold about the chamber, a turnaround manifold at the
exit); one turbopump upright beside the throat (oxidiser pump over fuel
pump over turbine) on struts, its gas generator beside it; the turbine's
exhaust in one duct down the bell's side; the two propellant inlets from
the mount plane, each through a gimbal bellows; a lagged oxidiser duct to
the dome, the fuel duct through the main fuel valve to the manifold; two
gimbal actuators from arms of the thrust cone to lugs at the throat; a
harness, igniter leads and small lines on clamps.

A baked hero part: the tube wall is the shared tiling material (kit_nozzle,
heat tinted in pieces); the powerhead is baked into this engine's quarter
of the family sheet eng_small. Both sizes are the same engine and share the
same texels: the 1.3 m thrust frame is built from shared tiling materials
only and added after the bake. An original, generic design.

Frame: the forward node is at the origin, the engine hangs below (z < 0),
the exit plane is z = -1.45. The turbopump is on +x; nothing below the
mount reaches beyond 0.45 m from the axis.

Labels. Fixed with the stage: frame (flange, thrust cone, the gimbal's
upper yoke, the inlet stubs, the actuators' arms), frame_lines,
frame_decals; size 13 only: frame_ring, frame_ring_bolts, frame_box,
frame_truss. Gimballed (below the gimbal's centre at (0, 0, -0.215)):
engine, engine_struts, engine_lines, engine_decals, bell, bell_inner.
Between the two: actuators, flex (the inlets' bellows), flex_lines. Thin
detail without hulls (flagged): frame_truss, frame_lines, engine_struts,
engine_lines, actuator_valves, flex_lines.
"""

import math
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd
import proplib as pp
from proplib import P, V, unit, S

KEY = 'engine_kero_s'
E = pp.ENGINES[KEY]
FAM = kd.FAMILIES[E['family']]

TYPE = {
	'type': KEY, 'title': 'Kerosene engine, small', 'category': 'Engines', 'class': 'hero',
	'family': 'kerosene',
	'makes': {'thruster': {'group': 'main', 'gimbal': E['gimbal'], 'plume': FAM['plume']}},
}

# what the construction, proportions and finish were taken from (public domain, NASA; linked, not copied)
REFS = [
	('H-1 engine on its handling stand, pump side: banded tube-wall chamber, turbopump low beside the chamber, wrapped ducts', 'https://images.nasa.gov/details/6005247'),
	('H-1 engine on its handling stand, other side: turbopump, gas generator, turbine exhaust duct, lines', 'https://images.nasa.gov/details/6005249'),
	('H-1 engine on display (colour): heat-tinted banded chamber, bright ducts, red covers, gimbal mount', 'https://images.nasa.gov/details/6871412'),
	('Engine for the Jupiter rocket in its frame: a single gas-generator kerosene engine with a tubular thrust frame', 'https://images.nasa.gov/details/6864659'),
	('H-1 engine major components with callouts (chart)', 'https://images.nasa.gov/details/0100533'),
]

def sizes ():
	return [{'id': '13', 'title': '1.3 m mount', 'diameter': 1.3, 'length': E['length']},
		{'id': 'm', 'title': 'Plate mount', 'for': 'engine plate', 'length': E['length']}]

ZE = -E['length']
ZG = -0.215          # the gimbal's centre
XP = 0.305           # the turbopump's axis (x; y = 0)
RFL = 0.22           # the mounting flange's radius
B = pp.Bell (0.40, 0.53, 0.67, -ZE, 0.140, 0.090, E['exit'], wall=0.010, tn=30.0, te=9.0)
S_FORK = 0.95        # where each tube forks in two: half a tile of kit_nozzle about the bell above, a whole one below
BANDS = [0.53, 0.60, 0.67, 0.76, 0.86, 0.95, 1.07, 1.20, 1.33]
SPLITS = [0.76, 0.95, 1.20]

BELL = [
	pl.shared ('kit_nozzle', (0.64, 0.76, 1.0), 'bell_throat'),     # heat-blued
	pl.shared ('kit_nozzle', (1.0, 0.94, 0.78), 'bell_mid'),        # straw
	pl.shared ('kit_nozzle', (0.88, 0.76, 0.62), 'bell_low'),       # brown
	pl.shared ('kit_nozzle', (0.78, 0.70, 0.60), 'bell_exit'),      # tan
]
BELL_IN = [pl.shared ('kit_nozzle', (0.50, 0.46, 0.42), 'bell_inside'), pl.shared ('kit_nozzle', (0.36, 0.38, 0.46), 'bell_inside_deep')]
RING = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PRIMER = pl.shared ('kit_skin', (0.50, 0.56, 0.30), 'primer')
TRUSS = pl.shared ('kit_skin', (0.74, 0.76, 0.74), 'truss_paint')

# the baked surfaces: the large engine's (metalness by hand: a full metal in shade goes black in the game)
PAINT = pl.zone ('base_paint', S (0.74, 0.76, 0.74), 'frame_paint')
MACH = pl.zone ('base_metal', (0.92, 0.93, 0.95), 'machined', metal=0.6)
CAST = pl.zone ('base_steel', (1.95, 1.96, 2.0), 'cast', rough=0.12, metal=0.25)
DOME = pl.zone ('base_steel', (1.70, 1.72, 1.78), 'dome', rough=0.05, metal=0.3)
STEEL = pl.zone ('base_metal', (0.88, 0.88, 0.90), 'stainless', metal=0.65)
BAND = pl.zone ('base_metal', (0.86, 0.85, 0.80), 'band', metal=0.6, grad=(-0.70, ZE, (0.52, 0.47, 0.42)))
JACKET = pl.zone ('base_steel', (1.35, 1.34, 1.40), 'jacket', metal=0.4)
TURB = pl.zone ('base_steel', (1.75, 1.32, 0.95), 'turbine', metal=0.45, grad=(-0.78, -0.92, (1.05, 0.98, 1.40)))
HOT = pl.zone ('base_steel', (1.85, 1.45, 0.98), 'exhaust', metal=0.45, grad=(-0.95, -1.38, (0.72, 0.64, 0.72)))
FACE = pl.zone ('base_steel', (0.55, 0.52, 0.50), 'injector_face', rough=0.1)
CLOTH = pl.zone ('base_cloth', (1.0, 0.99, 0.96), 'lagging')
RUBBER = pl.zone ('base_rubber', (1, 1, 1), 'rubber')
BLACK = pl.zone ('base_paint', S (0.10, 0.10, 0.11), 'black')
CHROME = pl.zone ('base_metal', (1.0, 1.0, 1.0), 'chrome', metal=0.9)
AN_BLUE = pl.zone ('base_metal', S (0.16, 0.30, 0.72), 'an_blue', metal=0.5)
AN_RED = pl.zone ('base_metal', S (0.75, 0.13, 0.10), 'an_red', metal=0.5)
CADMIUM = pl.zone ('base_metal', S (0.88, 0.78, 0.48), 'cadmium', metal=0.5)


def build (part, sz, look):
	r_in, r_out = B.r_in, B.r_out
	highs = {}
	def high (bm, mat): highs.setdefault (mat, []).append (bm)

	# ------------------------------------------------------------------
	# fixed: the mounting flange, the thrust cone, the gimbal's upper yoke
	fl = [(0.0, 0.0), (RFL, 0.0), (RFL, -0.028), (0.175, -0.034), (0.118, -0.150), (0.118, -0.170), (0.0, -0.170)]
	part.add (pl.lathe (fl[::-1], 32, sectors=2), CAST, 'frame', smooth=40, bevel=0.004)
	high (pl.bolts_on_circle (0.197, 16, -0.028, r=0.009, h=0.008, down=True), CADMIUM)
	high (pp.ring_band (0.118, -0.168, -0.152, 24, 0.004), CAST)
	def cone_rib (i, a): return pl.rod ((0.176, 0, -0.036), (0.120, 0, -0.150), 0.009, n=4, caps=False)
	high (pl.ring_of (8, cone_rib, a0=22.5), CAST)
	yoke_f = pl.join (pl.box (0.105, 0.028, 0.105, (0, 0.074, -0.205)), pl.box (0.105, 0.028, 0.105, (0, -0.074, -0.205)))
	part.add (yoke_f, MACH, 'frame', bevel=0.005)
	part.add (pl.rod ((0, -0.100, ZG), (0, 0.100, ZG), 0.025, n=12), CHROME, 'frame', bevel=0.002)
	for sy in (-1, 1): high (pl.along (pl.lathe ([(0.037, 0), (0.037, 0.005), (0.025, 0.005)], 12), (0, sy * 0.088, ZG), (0, sy, ZG)), CADMIUM)
	# gimballed: the cross, the engine's yoke and its plate
	part.add (pl.box (0.092, 0.092, 0.078, (0, 0, ZG)), JACKET, 'engine', bevel=0.006)
	part.add (pl.rod ((-0.100, 0, ZG), (0.100, 0, ZG), 0.025, n=12), CHROME, 'engine', bevel=0.002)
	for sx in (-1, 1): high (pl.along (pl.lathe ([(0.037, 0), (0.037, 0.005), (0.025, 0.005)], 12), (sx * 0.088, 0, ZG), (sx, 0, ZG)), CADMIUM)
	yoke_e = pl.join (pl.box (0.028, 0.105, 0.11, (0.074, 0, -0.228)), pl.box (0.028, 0.105, 0.11, (-0.074, 0, -0.228)))
	part.add (yoke_e, MACH, 'engine', bevel=0.005)
	part.add (pl.lathe ([(0.0, -0.300), (0.135, -0.300), (0.135, -0.282), (0.0, -0.282)], 24), MACH, 'engine', bevel=0.003)
	high (pl.bolts_on_circle (0.115, 10, -0.282, r=0.008, h=0.006), CADMIUM)

	# ------------------------------------------------------------------
	# the oxidiser dome, the injector's flanges, the chamber's jacket, the fuel manifold
	zd = -0.395
	dome = [(0.185, zd)] + [(0.095 + 0.09 * math.cos (math.radians (t)), zd + 0.085 * math.sin (math.radians (t))) for t in (15, 30, 45, 60, 75)] + [(0.095, -0.300), (0.06, -0.300)]
	part.add (pl.lathe (dome, 32, sectors=2), DOME, 'engine', smooth=50)
	def dome_rib (i, a):
		pts = [(0.095 + 0.09 * math.cos (math.radians (t)), zd + 0.085 * math.sin (math.radians (t))) for t in (8, 30, 52, 74)]
		return pl.join (*[pl.rod ((r0 + 0.002, 0, z0), (r1 + 0.002, 0, z1), 0.0045, n=4, caps=False) for (r0, z0), (r1, z1) in zip (pts[:-1], pts[1:])])
	high (pl.ring_of (12, dome_rib, a0=15.0), DOME)
	flp = [(0.170, -0.430), (0.200, -0.430), (0.200, -0.413), (0.192, -0.411), (0.192, -0.405), (0.200, -0.403), (0.200, -0.386), (0.180, -0.386)]
	part.add (pl.lathe (flp, 40, sectors=2), MACH, 'engine', smooth=30, bevel=0.002)
	part.add (pl.bolts_on_circle (0.1905, 24, -0.386, r=0.0065, h=0.008), CADMIUM, 'engine', lod=False)
	high (pl.bolts_on_circle (0.1905, 24, -0.430, r=0.0065, h=0.007, down=True), CADMIUM)
	part.add (pl.lathe ([(r_out (B.s_ch) + 0.004, -B.s_ch), (0.160, -0.515), (0.160, -0.430)], 40, sectors=2), JACKET, 'engine', smooth=30)
	high (pp.ring_band (0.160, -0.518, -0.503, 40), JACKET)
	ZMF = -0.470
	part.add (pp.torus (0.188, 0.030, n=32, m=8, z=ZMF), STEEL, 'engine', smooth=60)
	for a in range (0, 360, 60): high (pl.rot (pl.along (pp.bead (0.030, 0.0, 8, 0.0025), (0.188, 0, ZMF), (0.188, 1, ZMF)), 'z', a + 25.0), STEEL)
	# the injector's face, seen up the bell
	part.add (pl.lathe ([(0.0, -B.s_inj), (B.r_ch + 0.002, -B.s_inj)], 24, dens=0.5), FACE, 'engine', lod=False)
	for rr in (0.03, 0.06, 0.09, 0.12): high (pl.lathe ([(rr - 0.008, -B.s_inj), (rr - 0.005, -B.s_inj - 0.003), (rr + 0.005, -B.s_inj - 0.003), (rr + 0.008, -B.s_inj)], 24), FACE)

	# ------------------------------------------------------------------
	# the tube wall: outside in four heat-tinted pieces, inside dark; hat bands; the turnaround manifold at the exit
	sts = sorted (set (round (s, 4) for s in B.stations (12) + BANDS + SPLITS), reverse=True)
	sts = [s for s in sts if s < -ZE - 0.045] + [B.s_ch]
	sts = sorted (set (sts), reverse=True)
	arcs, acc, prev = {}, 0.0, None
	for s in sts:
		if prev is not None: acc += math.hypot (r_out (s) - r_out (prev), s - prev)
		arcs[s] = acc; prev = s
	edges = [sts[0]] + sorted (SPLITS, reverse=True) + [sts[-1]]
	NB = 48
	for k in range (len (edges) - 1):
		seg = [s for s in sts if edges[k + 1] - 1e-9 <= s <= edges[k] + 1e-9]
		part.add (pl.lathe ([(r_out (s), -s) for s in seg], NB, tiles=(1 if seg[0] > S_FORK + 1e-9 else 0.5), v0=arcs[seg[0]] / pl.T), BELL[3 - k], 'bell', smooth=60)
	ins = [B.s_inj, 0.53, 0.60, 0.67, B.sn, 0.76, 0.86, 0.95, 1.07, 1.20, 1.33, -ZE]
	for k, (a, b) in enumerate (((B.s_inj, S_FORK), (S_FORK, -ZE))):
		seg = [s for s in ins if a <= s <= b]
		part.add (pl.lathe ([(r_in (s), -s) for s in seg], NB, tiles=(0.5, 1)[k], v0=seg[0] / pl.T), BELL_IN[1 - k], 'bell_inner', smooth=60)
	for i, s in enumerate (BANDS):
		w, h = (0.034 if s in (0.53, 0.67) else 0.024), 0.008
		prof = [(r_out (s + w / 2) - 0.001, -(s + w / 2)), (r_out (s + w / 2 - 0.006) + h, -(s + w / 2 - 0.006)), (r_out (s - w / 2 + 0.006) + h, -(s - w / 2 + 0.006)), (r_out (s - w / 2) - 0.001, -(s - w / 2))]
		part.add (pl.lathe (prof, NB, sectors=max (1, round (2 * math.pi * r_out (s) / 0.9))), BAND, 'engine', smooth=50, bevel=0.002)
		high (pl.rot (pl.box (0.016, 0.05, w * 0.8, (r_out (s) + h + 0.005, 0, -s)), 'z', 205.0 + 40.0 * i), BAND)
	sx_ = -ZE
	rim = [(r_in (sx_), ZE), (r_out (sx_) + 0.014, ZE), (r_out (sx_) + 0.017, ZE + 0.009), (r_out (sx_ - 0.03) + 0.017, ZE + 0.03), (r_out (sx_ - 0.04) + 0.008, ZE + 0.042), (r_out (sx_ - 0.045) - 0.001, ZE + 0.045)]
	part.add (pl.lathe (rim, NB, sectors=2), BAND, 'engine', smooth=50, bevel=0.002)

	# ------------------------------------------------------------------
	# the turbopump, upright beside the throat (x = XP): oxidiser pump, fuel pump, turbine; the gas generator on -y
	def volute (zc, hz, r0, r1): return [(r0 + (r1 - r0) * math.sin (math.radians (t)), zc - hz * math.cos (math.radians (t))) for t in range (0, 181, 30)]
	vol_f, vol_o = volute (-0.685, 0.036, 0.092, 0.128), volute (-0.545, 0.044, 0.094, 0.132)
	pump = [(0.092, -0.735)] + vol_f + [(0.080, -0.645), (0.080, -0.605), (0.098, -0.605), (0.098, -0.595)] + vol_o + [(0.062, -0.488), (0.062, -0.468), (0.082, -0.468), (0.082, -0.458), (0.048, -0.458)]
	part.add (pl.move (pl.lathe (pump, 28, sectors=2), (XP, 0, 0)), CAST, 'engine', smooth=50, bevel=0.002)
	turb = [(0.050, -0.862), (0.066, -0.862), (0.066, -0.853), (0.055, -0.850), (0.094, -0.810), (0.108, -0.795), (0.108, -0.752), (0.120, -0.752), (0.120, -0.742), (0.090, -0.742), (0.090, -0.730)]
	part.add (pl.move (pl.lathe (turb, 28, sectors=2), (XP, 0, 0)), TURB, 'engine', smooth=50, bevel=0.002)
	ph = [pl.bolts_on_circle (0.112, 14, -0.742, r=0.006, h=0.006), pl.bolts_on_circle (0.112, 14, -0.752, r=0.006, h=0.006, down=True),
		pl.bolts_on_circle (0.090, 12, -0.595, r=0.006, h=0.006), pl.bolts_on_circle (0.090, 12, -0.605, r=0.006, h=0.006, down=True),
		pl.bolts_on_circle (0.073, 10, -0.468, r=0.0055, h=0.006, down=True)]
	high (pl.move (pl.join (*ph), (XP, 0, 0)), CADMIUM)
	def body_rib (i, a): return pl.box (0.008, 0.008, 0.038, (0.081, 0, -0.625))
	high (pl.move (pl.ring_of (10, body_rib, a0=18.0), (XP, 0, 0)), CAST)
	def vol_rib (i, a):
		out = []
		for pts in (vol_f, vol_o):
			for (r0, z0), (r1, z1) in zip (pts[:-1], pts[1:]): out.append (pl.rod ((r0 + 0.0015, 0, z0), (r1 + 0.0015, 0, z1), 0.0035, n=4, caps=False))
		return pl.join (*out)
	high (pl.move (pl.ring_of (8, vol_rib, a0=22.5), (XP, 0, 0)), CAST)
	high (pl.move (pl.join (pp.ring_band (0.108, -0.783, -0.770, 20, 0.003), pp.bead (0.094, -0.810, 20, 0.003)), (XP, 0, 0)), TURB)
	g0, g1 = (XP + 0.02, -0.105, -0.775), (XP + 0.02, -0.300, -0.775)
	gg = [(0.030, 0.0), (0.030, 0.015), (0.040, 0.035), (0.040, 0.125), (0.052, 0.125), (0.052, 0.137), (0.040, 0.137), (0.037, 0.158), (0.024, 0.176), (0.0, 0.182)]
	part.add (pl.along (pl.lathe (gg, 12), g0, g1), TURB, 'engine', smooth=40, bevel=0.002)
	high (pl.along (pl.join (pl.bolts_on_circle (0.046, 8, 0.125, r=0.0045, h=0.005, down=True), pl.bolts_on_circle (0.046, 8, 0.137, r=0.0045, h=0.005), pp.bead (0.040, 0.04, 12, 0.003)), g0, g1), CADMIUM)
	# the pump's mounts: struts to the injector's flange and to the throat's band
	mounts = []
	for sy in (-1, 1):
		for pa, pb in (((XP - 0.090, sy * 0.045, -0.600), (0.196, sy * 0.060, -0.425)), ((XP - 0.105, sy * 0.050, -0.748), (r_out (0.67) + 0.008, sy * 0.060, -0.670)),
				((XP - 0.076, sy * 0.030, -0.625), (r_out (0.60) + 0.010, sy * 0.085, -0.600))):
			mounts.append (pl.rod (pa, pb, 0.011, n=6))
			for q, o in ((pa, pb), (pb, pa)): mounts.append (pl.along (pl.lathe ([(0.019, -0.006), (0.019, 0.012), (0.011, 0.02)], 6, caps=(True, False)), q, o))
	part.add (pl.join (*mounts), MACH, 'engine_struts', bevel=0.0015, detail=True)

	# ------------------------------------------------------------------
	# the propellant inlets from the mount plane, each through a gimbal bellows: the oxidiser's straight into the
	# pump's top, the fuel's (on +y, beside it) down and round into the fuel pump's volute
	def inlet (x, y, r, z_bel, conv, L=0.135):
		top = pl.move (pl.lathe ([(r, z_bel), (r, -0.024)], 14), (x, y, 0))
		lo, hi = pp.flange ((x, y, -0.012), (0, 0, 1), r - 0.003, r + 0.028, 0.024, 14, 10, br=0.005, bh=0.005, both=False)
		part.add (pl.join (top, lo), STEEL, 'frame', bevel=0.002)
		high (pl.join (hi, pl.move (pl.join (pp.bead (r, -0.03, 14, 0.003), pp.bead (r, z_bel + 0.012, 14, 0.003)), (x, y, 0))), STEEL)
		part.add (pl.move (pp.bellows (r, L, conv, amp=0.010, n=14), (x, y, z_bel - L)), STEEL, 'flex', smooth=75)
		return z_bel - L
	RO, RF = 0.052, 0.042
	zb = inlet (XP, 0.0, RO, -0.150, 5)
	spool = pl.move (pl.lathe ([(0.082, -0.458), (0.082, -0.448), (RO, -0.448), (RO, zb)], 14), (XP, 0, 0))
	part.add (spool, STEEL, 'engine', bevel=0.002)
	high (pl.move (pl.bolts_on_circle (0.070, 10, -0.448, r=0.005, h=0.005), (XP, 0, 0)), CADMIUM)
	FX, FY = 0.225, 0.275
	zbf = inlet (FX, FY, RF, -0.160, 5)
	fpts = [(FX, FY, zbf), (FX, FY, -0.560), (XP, 0.215, -0.685), (XP, 0.126, -0.685)]
	part.add (pl.tube (fpts, RF, n=12, bend=0.075, caps=False), STEEL, 'engine', smooth=50)
	lo, hi = pp.flange ((XP, 0.150, -0.685), (0, 1, 0), RF - 0.003, RF + 0.024, 0.022, 12, 10, br=0.005, bh=0.005)
	part.add (lo, STEEL, 'engine', bevel=0.002); high (hi, CADMIUM)
	high (pl.move (pl.join (pp.bead (RF, zbf - 0.015, 12, 0.003), pp.ring_band (RF, -0.44, -0.415, 12, 0.003)), (FX, FY, 0)), STEEL)

	# ------------------------------------------------------------------
	# high-pressure ducts: the lagged oxidiser duct from the pump's volute to the dome; the fuel duct through the
	# main fuel valve to the manifold
	lox = [(XP - 0.035, 0.128, -0.545), (0.215, 0.215, -0.535), (0.150, 0.215, -0.385), (0.075, 0.105, -0.352)]
	part.add (pl.tube (lox, 0.034, n=10, bend=0.06, caps=False), CLOTH, 'engine', smooth=50)
	(pa, da), (pb, db) = pp.path_frames (lox)
	for q, d in ((pa + da * 0.025, da), (pb - db * 0.035, db)):
		lo, hi = pp.flange (q, d, 0.030, 0.054, 0.018, 12, 8, br=0.0045, bh=0.005)
		part.add (lo, MACH, 'engine', bevel=0.002); high (hi, CADMIUM)
	for f in (0.3, 0.7):
		q = V (lox[1]) * (1 - f) + V (lox[2]) * f
		high (pl.along (pp.ring_band (0.034, -0.007, 0.007, 10, 0.004), q, q + (V (lox[2]) - V (lox[1]))), MACH)
	fuel = [(XP - 0.030, -0.126, -0.685), (0.240, -0.230, -0.685), (0.165, -0.265, -0.560), (0.105, -0.185, -0.485)]
	part.add (pl.tube (fuel, 0.028, n=10, bend=0.055, caps=False), STEEL, 'engine', smooth=50)
	(pa, da), (pb, db) = pp.path_frames (fuel)
	for q, d in ((pa + da * 0.025, da), (pb - db * 0.03, db)):
		lo, hi = pp.flange (q, d, 0.025, 0.046, 0.018, 12, 8, br=0.0045, bh=0.005)
		part.add (lo, STEEL, 'engine', bevel=0.002); high (hi, CADMIUM)
	vq = V (fuel[1]) * 0.45 + V (fuel[2]) * 0.55
	vd = unit (V (fuel[2]) - V (fuel[1]))
	body = pl.lathe ([(0.026, -0.052), (0.048, -0.052), (0.048, -0.044), (0.039, -0.041), (0.048, -0.016), (0.048, 0.016), (0.039, 0.041), (0.048, 0.044), (0.048, 0.052), (0.026, 0.052)], 10)
	part.add (pl.along (body, vq, vq + vd), CAST, 'engine', smooth=40, bevel=0.002)
	high (pl.along (pl.join (pl.bolts_on_circle (0.042, 8, 0.052, r=0.004, h=0.004), pl.bolts_on_circle (0.042, 8, -0.052, r=0.004, h=0.004, down=True)), vq, vq + vd), CADMIUM)
	vu = unit (V ((-0.3, -0.7, 0.62)) - vd * V ((-0.3, -0.7, 0.62)).dot (vd))
	act_v = pl.lathe ([(0.019, 0.036), (0.027, 0.045), (0.027, 0.054), (0.023, 0.054), (0.023, 0.118), (0.026, 0.118), (0.026, 0.126), (0.0, 0.126)], 8)
	part.add (pl.along (act_v, vq, vq + vu), BLACK, 'engine_lines', smooth=40, bevel=0.002, detail=True)
	valve_top = vq + vu * 0.108

	# ------------------------------------------------------------------
	# the turbine's exhaust: one duct from under the turbine down the bell's side to a dump near the exit
	ex = [(XP, 0, -0.862), (XP + 0.004, 0, -0.985), (r_out (1.20) + 0.062, 0, -1.20), (r_out (1.37) + 0.062, 0, -1.37)]
	part.add (pl.tube (ex, 0.045, n=14, bend=0.16, caps=False), HOT, 'engine', smooth=50)
	high (pl.move (pl.join (pp.ring_band (0.045, -0.915, -0.900, 14, 0.004), pp.bead (0.045, -0.868, 14, 0.003)), (XP, 0, 0)), HOT)
	(pa, da), (pb, db) = pp.path_frames (ex)
	part.add (pl.along (pl.lathe ([(0.045, -0.016), (0.048, -0.016), (0.048, 0.0), (0.040, 0.0)], 14), pb, pb + db), HOT, 'engine', bevel=0.0015)
	part.add (pl.along (pl.lathe ([(0.040, 0.0), (0.040, -0.10), (0.0, -0.10)], 14, dens=0.5), pb, pb + db), FACE, 'engine', lod=False)
	straps = []
	for s in (1.07, 1.20, 1.33):
		f = (s - 0.985) / (1.20 - 0.985) if s < 1.20 else None
		c = V (ex[1]) * (1 - f) + V (ex[2]) * f if f is not None else V (ex[2]) + (V (ex[3]) - V (ex[2])) * ((s - 1.20) / 0.17)
		d = unit (V (ex[2]) - V (ex[1])) if f is not None else unit (V (ex[3]) - V (ex[2]))
		straps.append (pl.along (pl.lathe ([(0.045, -0.009), (0.050, -0.009), (0.050, 0.009), (0.045, 0.009)], 14), c, c + d))
		for sy in (-1, 1): straps.append (pl.rod ((c.x - 0.012, sy * 0.046, c.z), (r_out (s) + 0.008, sy * 0.062, -s), 0.006, n=6, dens=0.7))
	part.add (pl.join (*straps), BAND, 'engine_struts', bevel=0.0015, detail=True)

	# ------------------------------------------------------------------
	# the gimbal actuators (azimuths 135 and 225): from an arm of the thrust cone to a lug on the throat's band
	arms, act_blk, act_rod, lugs, servo, servo_blk = [], [], [], [], [], []
	for az in (135.0, 225.0):
		p0 = V (P (0.345, az, -0.085))
		p1 = V (P (r_out (0.67) + 0.062, az, -0.655))
		L = (p1 - p0).length
		# the arm: a box beam from the cone's wall out to a clevis
		arm = pl.join (pl.box (0.215, 0.050, 0.060, (0.245, 0, -0.078)), pl.box (0.042, 0.012, 0.062, (0.345, 0.026, -0.085)), pl.box (0.042, 0.012, 0.062, (0.345, -0.026, -0.085)))
		arms.append (pl.rot (arm, 'z', az))
		high (pl.rot (pl.join (*([pl.along (pl.bolt (0.009, 0.006), (0.345, sy * 0.032, -0.085), (0.345, sy, -0.085)) for sy in (-1, 1)] +
			[pl.box (0.15, 0.003, 0.036, (0.235, sy * 0.0255, -0.078)) for sy in (-1, 1)])), 'z', az), MACH)
		side = V (P (1.0, az + 90.0, 0.0))
		body = pl.lathe ([(0.0, -0.022), (0.019, -0.022), (0.019, 0.018), (0.014, 0.03), (0.014, 0.05), (0.040, 0.058), (0.040, 0.066), (0.035, 0.070), (0.035, 0.330), (0.040, 0.334), (0.040, 0.348), (0.025, 0.354), (0.025, 0.372), (0.019, 0.375)], 12)
		act_blk.append (pp.place (body, p0, p1, side))
		rodp = pl.lathe ([(0.015, 0.365), (0.015, L - 0.055), (0.021, L - 0.048), (0.021, L - 0.030), (0.014, L - 0.024), (0.019, L - 0.018), (0.019, L + 0.022), (0.0, L + 0.022)], 10)
		act_rod.append (pp.place (rodp, p0, p1, side))
		sv = pl.join (pl.box (0.052, 0.044, 0.090, (0.057, 0, 0.17)), pl.box (0.032, 0.032, 0.036, (0.057, 0, 0.235)))
		servo_blk.append (pp.place (sv, p0, p1, side))
		w = (p1 - p0).normalized ()
		u = (side - w * side.dot (w)).normalized ()
		servo.append ((p0 + w * 0.235 + u * 0.057, w, u))
		high (pp.place (pl.join (pp.ring_band (0.035, 0.12, 0.13, 12, 0.002), pp.ring_band (0.035, 0.27, 0.28, 12, 0.002)), p0, p1, side), BLACK)
		lugs.append (pl.rot (pl.join (pl.box (0.062, 0.012, 0.060, (r_out (0.67) + 0.040, 0.026, -0.660)), pl.box (0.062, 0.012, 0.060, (r_out (0.67) + 0.040, -0.026, -0.660))), 'z', az))
		pp.hull_cyl (part, p0 - w * 0.02, p1 + w * 0.02, 0.042)
	part.add (pl.join (*arms), CAST, 'frame', bevel=0.004)
	part.add (pl.join (*act_blk), BLACK, 'actuators', smooth=40, bevel=0.002)
	part.add (pl.join (*act_rod), CHROME, 'actuators', smooth=40, bevel=0.0015)
	part.add (pl.join (*servo_blk), MACH, 'actuator_valves', bevel=0.003, detail=True)
	part.add (pl.join (*lugs), MACH, 'engine_struts', bevel=0.003, detail=True)

	# ------------------------------------------------------------------
	# lines, hoses and the harness
	# a connector box on the thrust cone's arm side (azimuth 180), a hose pair and a cable to each actuator
	cb = pl.rot (pl.box (0.040, 0.105, 0.065, (0.215, 0, -0.068)), 'z', 180.0)
	part.add (cb, PAINT, 'frame', bevel=0.004)
	high (pl.rot (pl.join (*[pl.along (pl.lathe ([(0.012, 0), (0.012, 0.008), (0.009, 0.008), (0.009, 0.018)], 8), (0.235, sy * 0.030, -0.068), (1, sy * 0.030, -0.068)) for sy in (-1, 0, 1)]), 'z', 180.0), MACH)
	hoses, nuts_b, nuts_r = [], [], []
	for (ps, w, u), sy in zip (servo, (1, -1)):
		for k, off in enumerate ((-0.011, 0.011)):
			a = V ((-0.237, sy * (0.018 + 0.022 * k), -0.068 + off))
			b = ps + w * off + u * 0.016
			pts = [a, a + V ((-0.035, 0, 0)), a + V ((-0.075, sy * 0.05, -0.05)), b + u * 0.07 - w * 0.03, b + u * 0.03, b]
			hoses.append (pp.line (pts, 0.0065, bend=0.035))
			for q, d in ((a + V ((-0.007, 0, 0)), V ((-1, 0, 0))), (b + u * 0.007, u)):
				(nuts_b if k == 0 else nuts_r).append (pl.along (pl.lathe ([(0.0095, -0.007), (0.0095, 0.007)], 6, caps=(True, True), dens=0.7), q, q + d))
	part.add (pl.join (*hoses), RUBBER, 'flex_lines', smooth=60, detail=True)
	part.add (pl.join (*nuts_b), AN_BLUE, 'flex_lines', detail=True, lod=False)
	part.add (pl.join (*nuts_r), AN_RED, 'flex_lines', detail=True, lod=False)
	# the harness: from the connector box down past the gimbal (a slack loop), round the injector's flange, to
	# the main fuel valve and the gas generator's igniter
	h1 = [V ((-0.237, 0.0, -0.045)), V ((-0.255, 0.0, -0.110)), V (P (0.215, 188.0, -0.215)), V (P (0.225, 196.0, -0.330)), V (P (0.212, 200.0, -0.395))]
	part.add (pp.line (h1, 0.008, bend=0.045), RUBBER, 'flex_lines', smooth=60, detail=True)
	h2 = [V (P (0.212, 200.0, -0.395))] + [V (P (0.210, a, -0.4445)) for a in range (212, 300, 22)] + [valve_top + V ((0, 0, 0.035)), valve_top + V ((0, 0, 0.004))]
	part.add (pp.line (h2, 0.008, bend=0.02), RUBBER, 'engine_lines', smooth=60, detail=True)
	high (pl.join (*[pl.along (pl.box (0.022, 0.008, 0.018, (0.007, 0, 0)), P (0.203, a, -0.4445), P (0.203, a, 0.0)) for a in (220, 256, 290)]), MACH)
	gg_head = V (g0) + (V (g1) - V (g0)).normalized () * 0.170
	h3 = [V (P (0.210, 278.0, -0.4445)), V (P (0.255, 285.0, -0.50)), V ((XP + 0.10, -0.255, -0.64)), gg_head + V ((0.02, 0, 0.07)), gg_head + V ((0.0, 0, 0.03))]
	part.add (pp.line (h3, 0.0055, bend=0.035), RUBBER, 'engine_lines', smooth=60, detail=True)
	part.add (pl.along (pl.lathe ([(0.012, 0.0), (0.012, 0.018), (0.0085, 0.018), (0.0085, 0.042)], 8, caps=(False, True)), gg_head + V ((0, 0, -0.010)), gg_head + V ((0, 0, 1))), MACH, 'engine_lines', detail=True, lod=False)
	# the gas generator's feeds: a fuel line from the fuel duct, an oxidiser line from the pump's oxidiser volute
	end = V (g1) + V ((0, 0.008, 0))
	gl = [pp.line ([V (fuel[0]) + V ((0.0, -0.02, 0.03)), V ((XP + 0.075, -0.20, -0.655)), V ((XP + 0.095, -0.30, -0.70)), end + V ((0.05, -0.02, 0.02)), end + V ((0, -0.028, 0.0)), end], 0.008, bend=0.03),
		pp.line ([V ((XP + 0.02, -0.130, -0.545)), V ((XP + 0.10, -0.215, -0.56)), V ((XP + 0.11, -0.32, -0.68)), end + V ((0.0, -0.035, 0.05)), end + V ((0, 0.018, 0.038)), end + V ((0, 0.028, 0.010))], 0.007, bend=0.03)]
	part.add (pl.join (*gl), STEEL, 'engine_lines', smooth=60, detail=True)
	# lines down the bell on clamps at the hat bands: a drain from the fuel manifold (azimuth 150) to a port on the
	# last band, a pressure line from the throat's band (azimuth 120) up to a transducer on the injector's flange
	def bell_line (az, s0, s1, off, top=None, r=0.0055):
		pts = ([top] if top is not None else []) + [V (P (r_out (s) + 0.011 + off, az, -s)) for s in BANDS if s0 <= s <= s1]
		clamps = [pp.clamp_block (p, V ((0, 0, -1)), r) for p in pts[(1 if top is not None else 0):]]
		return pp.line (pts, r, bend=0.03), pl.join (*clamps)
	l1, c1 = bell_line (150.0, 0.53, 1.33, 0.010, top=V (P (0.188 + 0.028, 150.0, ZMF)))
	l2, c2 = bell_line (120.0, 0.53, 0.86, 0.010, top=V (P (0.205, 120.0, -0.44)), r=0.0045)
	part.add (pl.join (l1, l2), STEEL, 'engine_lines', smooth=60, detail=True)
	part.add (pl.join (c1, c2), MACH, 'engine_lines', detail=True, lod=False)
	part.add (pl.join (pl.along (pl.lathe ([(0.009, -0.008), (0.009, 0.009)], 6, caps=(True, True)), P (r_out (1.33) + 0.021, 150.0, -1.33), P (r_out (1.33) + 0.021, 150.0, -2.0)),
		pl.along (pl.lathe ([(0.008, -0.008), (0.008, 0.009)], 6, caps=(True, True)), P (r_out (0.86) + 0.021, 120.0, -0.86), P (r_out (0.86) + 0.021, 120.0, -2.0))), AN_BLUE, 'engine_lines', detail=True, lod=False)
	tr = pl.rot (pl.join (pl.box (0.030, 0.036, 0.042, (0.215, 0, -0.435)), pl.rod ((0.215, 0, -0.414), (0.215, 0, -0.390), 0.010, n=8)), 'z', 120.0)
	part.add (tr, BLACK, 'engine_lines', bevel=0.003, detail=True, lod=False)

	# ------------------------------------------------------------------
	# bake-only detail by surface, then the bake (the same in both sizes)
	for mat, bms in highs.items (): part.add_high (pl.join (*bms), mat, bevel=0.001)
	pp.bake (part, KEY, ao_dist=0.2)

	# markings: stencils on the inlet stubs
	part.add (pl.move (pl.decal_cyl ('txt_lox', RO, -0.115, 0.034, 0.0, lift=0.002), (XP, 0, 0)), pl.DECAL, 'frame_decals')
	part.add (pl.move (pl.decal_cyl ('txt_rp1', RF, -0.120, 0.030, 60.0, lift=0.002), (FX, FY, 0)), pl.DECAL, 'frame_decals')

	# ------------------------------------------------------------------
	# the mount: a 1.3 m thrust frame (shared tiling materials only, after the bake), or the bare flange
	if sz['id'] == '13':
		D = 1.3
		R = D / 2
		ring, bolts = pl.joint_ring (D, 0.0, up=False)
		part.add (ring, RING, 'frame_ring')
		part.add (bolts, RING, 'frame_ring_bolts', lod=False)
		e = kd.RING_PROFILE[0]
		box = [(R + e[0], -e[1]), (R - 0.085, -e[1]), (R - 0.085, -0.150), (R, -0.150), (R, -kd.RING_PROFILE[-1][1])]
		part.add (pl.lathe (box, kd.sides (D), tiles=pl.tiles_about (R)), PRIMER, 'frame_box', smooth=30)
		# a spider of four bipods: swaged tubes from lugs under the ring frame in to the mounting flange's rim
		struts, lugs2 = [], []
		for i in range (4):
			A = 45.0 + 90.0 * i
			lugs2.append (pl.rot (pl.box (0.060, 0.115, 0.050, (RFL + 0.022, 0, -0.030), bevel=0.004), 'z', A))
			for sg in (-1, 1):
				az = A + sg * 30.0
				p0 = V (P (RFL + 0.030, A, -0.030)) + V (P (1.0, A + 90.0, 0.0)) * (sg * 0.036)
				p1 = V (P (R - 0.105, az, -0.105))
				Ls = (p1 - p0).length
				struts.append (pl.along (pl.lathe ([(0.013, 0.0), (0.013, 0.04), (0.026, 0.10), (0.026, Ls - 0.10), (0.013, Ls - 0.04), (0.013, Ls)], 10, caps=(True, True)), p0, p1))
				lugs2.append (pl.rot (pl.join (pl.box (0.09, 0.08, 0.035, (R - 0.085, 0, -0.1675)), pl.box (0.05, 0.05, 0.05, (R - 0.105, 0, -0.118), bevel=0.004)), 'z', az))
		part.add (pl.uv_box (pl.join (*struts)), TRUSS, 'frame_truss', smooth=40, detail=True)
		part.add (pl.uv_box (pl.join (*lugs2)), RING, 'frame_truss', smooth=30, detail=True)
		part.node ('fwd', 'stack', (0, 0, 0), (0, 0, 1), D, up=(0, 1, 0))
		part.hull_lathe ([(R + 0.014, 0.0), (R + 0.014, -0.150)], 24)
	else:
		part.node ('fwd', 'mount', (0, 0, 0), (0, 0, 1), 0.9, up=(0, 1, 0))
	part.thruster ('main', (0, 0, ZE), (0, 0, -1))

	# hulls: convex, their corners on the drawn mesh; struts, lines and hoses are thin detail and have none
	part.hull_lathe ([(RFL, 0.0), (RFL, -0.028), (0.118, -0.170)], 20)                                         # flange and thrust cone
	for az in (135.0, 225.0):
		M = Matrix.Rotation (math.radians (az), 4, 'Z')
		part.hull_box ((0.14, -0.032, -0.108), (0.366, 0.032, -0.048), M)                                    # the actuators' arms
	part.hull_box ((-0.235, -0.0525, -0.1005), (-0.195, 0.0525, -0.0355))                                     # the connector box
	part.hull_lathe ([(0.105, -0.165), (0.135, -0.290), (0.185, -0.395), (0.218, -0.47), (0.200, -0.43), (r_out (0.67) + 0.012, -0.67)], 20)   # gimbal, dome, chamber
	part.hull_lathe ([(r_out (s) + 0.010, -s) for s in (0.67, 0.86, 1.07, 1.25)] + [(r_out (-ZE) + 0.016, ZE)], 20)   # the bell
	pp.hull_rev (part, [(0.082, 0.458), (0.134, 0.545), (0.134, 0.75), (0.066, 0.862)], (XP, 0, 0), (XP, 0, -1), 14)   # the turbopump
	pp.hull_rev (part, [(0.040, 0.0), (0.052, 0.13), (0.026, 0.18)], g0, g1, 10)                              # the gas generator
	pp.hull_cyl (part, (XP, 0, -0.002), (XP, 0, -0.458), RO + 0.022)                                          # the oxidiser inlet
	pp.hull_cyl (part, (FX, FY, -0.002), (FX, FY, zbf), RF + 0.022)                                           # the fuel inlet
	pp.hull_path (part, pp.rounded (fpts, 0.075), RF + 0.008)
	pp.hull_path (part, pp.rounded (lox, 0.06), 0.045)
	pp.hull_path (part, pp.rounded (fuel, 0.055), 0.042)
	pp.hull_path (part, pp.rounded (ex, 0.16), 0.050)                                                         # the exhaust duct

	mass, rule = pp.engine_mass (KEY, frame=(sz['id'] == '13'))
	return {
		'family': E['family'], 'thrust': E['thrust'],
		'mass': mass, 'massRule': rule,
		'cg': [0, 0, -0.62], 'inertia': 'auto',
		'gimbal': {'range': E['gimbal'], 'rate': 20},
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * (0.65 if sz['id'] == '13' else 0.40) ** 2, 3)},
		'structure': {'loadFactor': 8},
	}
