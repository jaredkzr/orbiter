# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Hydrogen landing engine: a deep-throttling liquid hydrogen / liquid
oxygen descent engine of the 60 kN class for landers, under a 1.3 m thrust
frame. Low, wide and wrapped.

Cycle: a closed expander. The fuel pump sends hydrogen down every other
tube of the chamber's tube wall to the turnaround manifold at the
extension's joint and back up; the warmed gas drives the fuel pump's
turbine, crosses to the oxidiser pump's turbine and enters the injector's
fuel manifold through the shutoff valve. Throttling is by a pintle injector
(a sleeve moved by the actuator on top of the head) with a throttle valve
in the oxidiser line.

Built as a lander's descent engine is: the chamber sits up inside the
thrust frame and gimbals at the throat's plane in a gimbal ring (the frame's
pins on +-y, the engine's trunnions on +-x), so the engine is short. Four
bipods of swaged tubes run from the ring frame under the standard joint
ring down to the mount ring that carries the gimbal's pins. Under the mount
ring a foil-covered heat shield collar (fixed, taped gores) closes the bay,
a cloth boot joins it to the bell. Above it: the engine's thrust cone, the
blanketed chamber with its two manifolds, the injector head with the pintle
housing and throttle actuator, two small turbopumps on brackets (cast
housings), ducts with flanges, foil-wrapped and lagged cryogenic lines,
inlet ducts from the stage above with gimbal bellows, valves with
actuators, two gimbal actuators, the igniter and its exciter, a harness on
clamps, pneumatic lines. Below it: a short, wide bell, tube wall above
(the shared kit_nozzle, heat tinted in two pieces) and a thin composite
extension skirt (kit_composite) with stiffening bands and a rim.

A baked hero part: its zones go into the engine's quarter of the family
sheet eng_small. An original, generic design.

Frame: the forward node is at the origin, the engine hangs below (z < 0),
the nozzle's exit plane is z = -1.00, the gimbal's centre (0, 0, -0.385).
The fuel turbopump is on +x, the oxidiser turbopump on -y, the gimbal
actuators on +y and -x.

Labels. Fixed with the stage: frame_ring, frame_ring_bolts, frame_box,
frame, frame_shield, frame_truss, frame_lines, frame_decals. The gimbal
ring (turns about the frame's pins only): gimbal. Gimballed: engine,
engine_struts, engine_lines, engine_decals, bell (the tube wall's two
groups, the skirt), bell_inner. Between the two: actuators, flex (the
inlet ducts' bellows, the boot), flex_lines (hoses, the harness's slack
loop). Thin detail without hulls (flagged): frame_truss, frame_lines,
engine_struts, engine_lines, flex_lines.
"""

import math
import numpy as np
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd
import proplib as pp
from proplib import S, P, V, unit

KEY = 'engine_h2_land'
E = pp.ENGINES[KEY]
FAM = kd.FAMILIES[E['family']]
THRUST, GIMBAL = E['thrust'], E['gimbal']

TYPE = {
	'type': KEY, 'title': 'Hydrogen landing engine', 'category': 'Engines', 'class': 'hero',
	'family': 'hydrogen', 'throttle': list (E['throttle']),
	'makes': {'thruster': {'group': 'main', 'gimbal': GIMBAL, 'plume': FAM['plume']}},
}

# what the construction, proportions and finish were taken from (public domain; linked, not copied)
REFS = [
	('Apollo lunar module descent engine (museum object): a compact powerhead over a dark extension skirt with a bolted joint and a rim',
		'https://commons.wikimedia.org/wiki/File:Rocket_Engine,_Liquid_Fuel,_Apollo_Lunar_Module_Descent_Engine_-_DPLA_-_d2d67eaa5d8479765e8eeb81276037d9_(page_1).jpg'),
	('Apollo lunar module descent engine, looking up the bell: the injector face with its central pintle',
		'https://commons.wikimedia.org/wiki/File:Rocket_Engine,_Liquid_Fuel,_Apollo_Lunar_Module_Descent_Engine_-_DPLA_-_d2d67eaa5d8479765e8eeb81276037d9_(page_2).jpg'),
	('Lunar module descent stage in manufacturing: foil and blanket wrapped structure about the engine bay', 'https://images.nasa.gov/details/S70-39998'),
	('An RL10 engine in a vacuum chamber: tube-wall bell with bands, compact powerhead, ducts, harness', 'https://images.nasa.gov/details/KSC-20160812-PH_DNG01_0078'),
	('RL-10 engine in the Propulsion Systems Laboratory: turbopump, ducts and small lines of a hydrogen expander engine', 'https://images.nasa.gov/details/GRC-1962-C-60071'),
	('Nozzle extension being attached to an RL-10 engine under its stage: thrust structure, lines, the extension', 'https://images.nasa.gov/details/05pd0034'),
	('Rocket engines displayed for the 1966 inspection: tube-wall chambers with stiffening bands', 'https://images.nasa.gov/details/GRC-1966-C-03899'),
	('Project Morpheus prototype lander: a lander with its single engine between the tanks', 'https://images.nasa.gov/details/KSC-2014-4807'),
	('Project Morpheus lander engine on the test stand: gimbal mount, lagged cryogenic feed lines', 'https://images.nasa.gov/details/SSC-20121108-S01645P'),
]

def sizes ():
	return [{'id': '13', 'title': '1.3 m mount', 'diameter': 1.3, 'length': E['length']}]

D = 1.3
ZE = -E['length']   # the exit plane
ZG = -0.385         # the gimbal's plane
NB = 48             # the bell's sides
A_SEAM = 205.0      # where the tube wall's tiling closes (under the bleed line)

# the chamber's and bell's contour (s = -z)
BL = pp.Bell (0.17, 0.30, 0.42, -ZE, 0.15, 0.09, E['exit'], wall=0.008, tn=38.0, te=15.0)
S_TUBE0, S_STEP, S_JOINT = 0.50, 0.60, 0.70      # the visible tube wall: from under the boot to the extension's joint
WS = 0.004                                       # the skirt's wall

# shared (tiling) surfaces
BELL = [pl.shared ('kit_nozzle', (0.66, 0.77, 1.0), 'bell_throat'), pl.shared ('kit_nozzle', (1.0, 0.93, 0.76), 'bell_mid')]
BELL_IN = pl.shared ('kit_nozzle', (0.46, 0.44, 0.44), 'bell_inside')
SKIRT = pl.shared ('kit_composite', (1.45, 1.42, 1.40), 'skirt')
SKIRT_IN = pl.shared ('kit_composite', (1.15, 1.10, 1.05), 'skirt_inside')
RING = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PRIMER = pl.shared ('kit_skin', (0.50, 0.56, 0.30), 'primer')

# the baked surfaces (metalness by hand, as the large engine's: a full metal in the shade goes black in the game)
PAINT = pl.zone ('base_paint', S (0.76, 0.78, 0.76), 'frame_paint')
MACH = pl.zone ('base_metal', (0.92, 0.93, 0.95), 'machined', metal=0.6)
CAST = pl.zone ('base_steel', (1.95, 1.96, 2.0), 'cast', rough=0.12, metal=0.25)
DOME = pl.zone ('base_steel', (1.70, 1.72, 1.78), 'dome', rough=0.05, metal=0.3)
STEEL = pl.zone ('base_metal', (0.88, 0.88, 0.90), 'stainless', metal=0.65)
BAND = pl.zone ('base_metal', (0.90, 0.88, 0.82), 'band', metal=0.6, grad=(-0.55, -1.0, (0.62, 0.58, 0.56)))
JACKET = pl.zone ('base_steel', (1.35, 1.34, 1.40), 'jacket', metal=0.4)
TURB = pl.zone ('base_steel', (1.80, 1.62, 1.30), 'turbine', metal=0.4)     # (an expander's turbine runs warm, not hot: a light straw)
FACE = pl.zone ('base_steel', (0.62, 0.60, 0.58), 'face', rough=0.1)        # (the injector face and chamber: new, unfired)
CLOTH = pl.zone ('base_cloth', (1.0, 0.99, 0.96), 'lagging')
BOOT = pl.zone ('base_cloth', (0.80, 0.81, 0.84), 'boot', metal=0.15, rough=-0.1)   # (aluminised glass cloth)
QUILT = pl.zone ('base_cloth', (0.93, 0.90, 0.80), 'blanket')
RUBBER = pl.zone ('base_rubber', (1, 1, 1), 'rubber')
BLACK = pl.zone ('base_paint', S (0.10, 0.10, 0.11), 'black')
CHROME = pl.zone ('base_metal', (1.0, 1.0, 1.0), 'chrome', metal=0.9)
AN_BLUE = pl.zone ('base_metal', S (0.16, 0.30, 0.72), 'an_blue', metal=0.5)
AN_RED = pl.zone ('base_metal', S (0.75, 0.13, 0.10), 'an_red', metal=0.5)
CADMIUM = pl.zone ('base_metal', S (0.88, 0.78, 0.48), 'cadmium', metal=0.5)
FOIL = pl.zone ('base_foil', (1.0, 0.62, 0.17), 'foil', metal=0.80, rough=0.08)
FOIL_S = pl.zone ('base_foil', (0.93, 0.94, 0.96), 'foil_silver', metal=0.85, rough=0.06)
TAPE = pl.zone ('base_metal', (0.93, 0.93, 0.95), 'tape', rough=-0.2, metal=0.8, bump=0.3)
TAPE_K = pl.zone ('base_paint', (0.80, 0.42, 0.10), 'tape_amber', rough=-0.2)


def foil_material (zone):
	"""a foil's Blender material (as parts/leg.py's): mattex's base_foil colour map comes out all but black,
	which would bake a black foil whatever the tint: while that is so, the tint alone is the colour (the
	map's crinkles still come through its height and smoothness maps)"""
	bm_ = pl.blender_material (zone)
	nt = bm_.node_tree
	for nd in nt.nodes:
		if nd.type == 'TEX_IMAGE' and nd.image and nd.image.name.split ('.')[0] == 'base_foil':
			a = np.empty (nd.image.size[0] * nd.image.size[1] * 4, np.float32)
			nd.image.pixels.foreach_get (a)
			if float (a.reshape (-1, 4)[:, :3].mean ()) < 0.1:
				for l in list (nt.links):
					if l.from_node == nd and l.to_node.type == 'MIX':
						sock = l.to_socket
						nt.links.remove (l)
						sock.default_value = (1.0, 1.0, 1.0, 1.0)
	return bm_

def tiles_for (s0, s1, r):
	"""kit_nozzle tiles about a piece of the wall between s0 and s1 (r (s) its radius): the whole number of
	sixteenths (8 tubes) that brings its texels nearest 512 per metre at the piece's area-median radius"""
	ss = [s0 + (s1 - s0) * (k + 0.5) / 40 for k in range (40)]
	w = [r (s) for s in ss]
	half, acc = sum (w) / 2, 0.0
	for s, a in zip (ss, w):
		acc += a
		if acc >= half: break
	return max (1, round (2 * math.pi * r (s) / pl.T * 16)) / 16.0

def box_at (sx, sy, sz, p0, p1, side=(0, 0, 1), off=0.0):
	"""a box sx (towards side) by sy, sz long from p0 towards p1"""
	return pp.place (pl.box (sx, sy, sz, (off, 0, sz / 2)), p0, p1, side)

def strap (p, d, r, w=0.014, h=0.003, n=10):
	"""a strap or tape about a line at p (the line along d): bake detail"""
	return pl.along (pp.ring_band (r, -w / 2, w / 2, n, h), V (p), V (p) + unit (d))

def straps_on (pts, r, pitch, **kw):
	"""straps along a path, pitch apart"""
	out = []
	for a, b in zip (pts[:-1], pts[1:]):
		a, b = V (a), V (b)
		L = (b - a).length
		k = max (1, int (L / pitch))
		for i in range (k): out.append (strap (a + (b - a) * ((i + 0.5) / k), b - a, r, **kw))
	return pl.join (*out)


def build (part, sz, look):
	R = D / 2
	highs = {}
	def high (bm, mat): highs.setdefault (mat, []).append (bm)
	foil_material (FOIL); foil_material (FOIL_S)
	r_in, r_out = BL.r_in, BL.r_out

	def duct (pts, r, mat, label, n=10, bend=0.06, fl=(True, True), frf=0.022, fmat=None, detail=False, segs=3, dens=1.0, inset=0.018):
		"""a duct through the points with a bolted flange a little inside each end"""
		q = pp.rounded (pts, bend, segs)
		part.add (pl.tube (q, r, n=n, caps=False, dens=dens), mat, label, smooth=60, detail=detail)
		(pa, da), (pb, db) = pp.path_frames (pts)
		for on, c, d in ((fl[0], pa + da * inset, da), (fl[1], pb - db * inset, db)):
			if not on: continue
			lo, hi = pp.flange (c, d, r - 0.003, r + frf, 0.016, n, 8, br=0.0045, bh=0.004, dens=dens)
			part.add (lo, fmat or mat if (fmat or mat) not in (CLOTH, FOIL_S) else STEEL, label, bevel=0.002, detail=detail)
			high (hi, CADMIUM)
		return q

	# ------------------------------------------------------------------
	# the thrust frame (fixed): joint ring, ring frame, four bipods, the mount ring with the gimbal's fixed pins
	ring, bolts = pl.joint_ring (D, 0.0, up=False)
	part.add (ring, RING, 'frame_ring')
	part.add (bolts, RING, 'frame_ring_bolts', lod=False)
	e = kd.RING_PROFILE[0]
	RB, ZB = R - 0.065, -0.13
	box = [(R + e[0], -e[1]), (RB, -e[1]), (RB, ZB), (R, ZB), (R, -kd.RING_PROFILE[-1][1])]
	part.add (pl.lathe (box, kd.sides (D), tiles=pl.tiles_about (R)), PRIMER, 'frame_box', smooth=30)

	RM, RT = 0.415, 0.022            # the mount ring: a tube
	part.add (pp.torus (RM, RT, n=48, m=8, z=ZG, dens=0.8), PAINT, 'frame', smooth=60)
	RL, ZL = R - 0.062, ZB - 0.028   # the struts' upper pins
	struts, lugs, lug_hi, strut_hi, nodes = [], [], [], [], []
	for i in range (4):
		A = 45.0 + 90.0 * i
		# the node on the mount ring: a machined saddle with two clevises
		nodes.append (pl.rot (pl.join (pl.box (0.075, 0.12, 0.062, (RM + 0.004, 0, ZG)), pl.box (0.03, 0.13, 0.03, (RM + 0.03, 0, ZG + 0.035))), 'z', A))
		for sg in (-1, 1):
			az = A + sg * 22.0
			p0 = V (P (RM + 0.028, A, ZG + 0.045)) + V (P (1.0, A + 90.0, 0.0)) * (sg * 0.04)
			p1 = V (P (RL, az, ZL))
			L = (p1 - p0).length
			prof = [(0.010, 0.0), (0.010, 0.035), (0.0185, 0.075), (0.0185, L - 0.075), (0.010, L - 0.035), (0.010, L)]
			struts.append (pl.along (pl.lathe (prof, 10, caps=(True, True)), p0, p1))
			for zz in (0.075, L - 0.075): strut_hi.append (pl.along (pp.bead (0.0185, zz, 10, 0.002), p0, p1))
			for zz in (0.018, L - 0.018): strut_hi.append (pl.along (pp.ring_band (0.010, zz - 0.008, zz + 0.008, 8, 0.004), p0, p1))
			lug = pl.join (pl.box (0.07, 0.075, 0.022, (R - 0.04, 0, ZB - 0.011)), pl.box (0.036, 0.010, 0.044, (RL, 0.019, ZL - 0.004)), pl.box (0.036, 0.010, 0.044, (RL, -0.019, ZL - 0.004)))
			lugs.append (pl.rot (lug, 'z', az))
			lh = [pl.along (pl.bolt (0.006, 0.004), (R - 0.04 + sx * 0.022, sy * 0.026, ZB - 0.022), (R - 0.04 + sx * 0.022, sy * 0.026, -1.0)) for sx in (-1, 1) for sy in (-1, 1)]
			lh += [pl.along (pl.bolt (0.008, 0.005), (RL, sy * 0.024, ZL), (RL, sy * 1.0, ZL)) for sy in (-1, 1)]
			lug_hi.append (pl.rot (pl.join (*lh), 'z', az))
	part.add (pl.join (*struts), PAINT, 'frame_truss', bevel=0.002, detail=True)
	part.add (pl.join (*lugs), MACH, 'frame_truss', bevel=0.003, detail=True)
	part.add (pl.join (*nodes), MACH, 'frame', bevel=0.004)
	high (pl.join (*strut_hi), PAINT)
	high (pl.join (*lug_hi), CADMIUM)
	def node_hi (i, a): return pl.join (*[pl.along (pl.bolt (0.007, 0.005), (RM + 0.03, sy * 0.066, ZG + 0.037), (RM + 0.03, sy, ZG + 0.037)) for sy in (-1, 1)])
	high (pl.ring_of (4, node_hi, a0=45.0), CADMIUM)

	# the gimbal: bearing blocks on the mount ring at +-y, the gimbal ring, the engine's trunnions at +-x
	RG = 0.325
	for sy in (-1, 1):
		part.add (pl.box (0.085, 0.06, 0.07, (0, sy * (RM - 0.012), ZG)), MACH, 'frame', bevel=0.005)
		part.add (pl.rod ((0, sy * (RG - 0.03), ZG), (0, sy * (RM + 0.028), ZG), 0.017, n=12), CHROME, 'frame', bevel=0.002)
		high (pl.along (pl.lathe ([(0.027, 0), (0.027, 0.005), (0.017, 0.005)], 12), (0, sy * (RM + 0.019), ZG), (0, sy, ZG)), CADMIUM)
		high (pl.join (*[pl.along (pl.bolt (0.006, 0.004), (sx * 0.03, sy * (RM - 0.012), ZG + 0.035), (sx * 0.03, sy * (RM - 0.012), 1)) for sx in (-1, 1)]), CADMIUM)
	gring = [(RG - 0.02, ZG - 0.024), (RG + 0.02, ZG - 0.024), (RG + 0.02, ZG + 0.024), (RG - 0.02, ZG + 0.024), (RG - 0.02, ZG - 0.024)]
	part.add (pl.lathe (gring, 48, sectors=2), MACH, 'gimbal', smooth=30, bevel=0.003)
	def pocket (i, a): return pl.box (0.003, 0.11, 0.026, (RG + 0.0205, 0, ZG))     # (lightening pockets' lands, baked)
	high (pl.ring_of (12, pocket, a0=15.0), MACH)
	gb = [pl.rot (pl.box (0.066, 0.07, 0.066, (RG, 0, ZG)), 'z', a) for a in (0, 90, 180, 270)]
	part.add (pl.join (*gb), MACH, 'gimbal', bevel=0.004)
	for sx in (-1, 1):
		part.add (pl.rod ((sx * 0.265, 0, ZG), (sx * (RG + 0.045), 0, ZG), 0.017, n=12), CHROME, 'engine', bevel=0.002)
		high (pl.along (pl.lathe ([(0.027, 0), (0.027, 0.005), (0.017, 0.005)], 12), (sx * (RG + 0.036), 0, ZG), (sx, 0, ZG)), CADMIUM)

	# ------------------------------------------------------------------
	# the heat shield collar (fixed): a foil-covered dish under the mount ring, hung on eight brackets; a boot to the bell
	DI, DO = 0.25, 0.575
	zt = lambda r: -0.474 + (r - DI) * 0.135          # the dish's upper face
	dish = [(DI, zt (DI) - 0.016), (DO - 0.015, zt (DO - 0.015) - 0.014), (DO, zt (DO) - 0.008), (DO, zt (DO) + 0.004), (DO - 0.015, zt (DO - 0.015)), (DI, zt (DI)), (DI, zt (DI) - 0.016)]
	part.add (pl.lathe (dish, 48, sectors=4), FOIL, 'frame_shield', smooth=50)
	tapes = []
	for i in range (12):
		for z_off, sd in ((0.0, 1), (-0.015, -1)):
			a = pl.rot (box_at (0.003, 0.034, DO - DI - 0.03, (DI + 0.008, 0, zt (DI + 0.008) + z_off), (DO - 0.022, 0, zt (DO - 0.022) + z_off), (0, 0, sd)), 'z', 30.0 * i + (0 if sd > 0 else 15))
			tapes.append (a)
	high (pl.join (*tapes), TAPE)
	high (pl.join (pp.ring_band (DO, zt (DO) - 0.012, zt (DO) + 0.008, 48, 0.003), pl.lathe ([(DO - 0.05, zt (DO - 0.05)), (DO - 0.05, zt (DO - 0.05) + 0.003), (DO - 0.02, zt (DO - 0.02) + 0.003), (DO - 0.02, zt (DO - 0.02))], 48),
		pl.lathe ([(DI + 0.035, zt (DI + 0.035)), (DI + 0.035, zt (DI + 0.035) + 0.003), (DI, zt (DI) + 0.003), (DI, zt (DI))], 48)), TAPE)
	def stud (i, a): return pl.join (pl.along (pl.bolt (0.007, 0.004), (DO - 0.035, 0, zt (DO - 0.035) + 0.002), (DO - 0.035, 0, 1)), pl.along (pl.bolt (0.007, 0.004), (DO - 0.035, 0, zt (DO - 0.035) - 0.015), (DO - 0.035, 0, -2)))
	high (pl.ring_of (24, stud, a0=7.5), CADMIUM)
	def hanger (i, a): return pl.join (pl.box (0.012, 0.03, ZG - zt (RM) + 0.006, (RM, 0, (ZG + zt (RM)) / 2)), pl.box (0.04, 0.03, 0.005, (RM, 0, zt (RM) + 0.0025)))
	part.add (pl.ring_of (8, hanger, a0=22.5), MACH, 'frame_truss', bevel=0.002, detail=True)
	s_b = 0.545                                       # the boot's clamp on the bell
	boot = [(r_out (s_b + 0.012) + 0.004, -(s_b + 0.012)), (r_out (s_b) + 0.007, -s_b), (r_out (s_b) + 0.045, -s_b + 0.012), (r_out (s_b) + 0.030, -s_b + 0.026), (DI - 0.035, -s_b + 0.036),
		(DI - 0.05, -s_b + 0.049), (DI - 0.008, zt (DI) - 0.022), (DI - 0.02, zt (DI) - 0.010), (DI + 0.004, zt (DI) - 0.004)]
	part.add (pl.lathe (boot, 32, sectors=2), BOOT, 'flex', smooth=70)
	high (pl.join (pp.ring_band (r_out (s_b + 0.004) + 0.006, -(s_b + 0.010), -(s_b - 0.004), 32, 0.004), *[pl.rot (pl.box (0.004, 0.004, 0.05, ((DI + r_out (s_b)) / 2 + 0.012, 0, -s_b + 0.03)), 'z', 10.0 * k) for k in range (0, 36, 3)]), TAPE)

	# ------------------------------------------------------------------
	# the engine: thrust cone on the trunnions, the chamber (blanketed) with its two manifolds, injector flange, head
	cone = [(0.262, ZG - 0.030), (0.295, ZG - 0.030), (0.295, ZG + 0.022), (0.205, -0.292), (0.172, -0.292), (0.172, -0.302), (0.198, -0.302), (0.262, ZG + 0.010), (0.262, ZG - 0.030)]
	part.add (pl.lathe (cone, 48, sectors=2), MACH, 'engine', smooth=30, bevel=0.003)
	for sx in (-1, 1): part.add (pl.box (0.05, 0.075, 0.06, (sx * 0.285, 0, ZG)), MACH, 'engine', bevel=0.004)
	def cone_hi (i, a):
		# (lightening pockets between ribs up the cone: the ribs are baked)
		return box_at (0.006, 0.010, 0.105, (0.287, 0, ZG + 0.024), (0.207, 0, -0.294), (1, 0, 1), off=0.003)
	high (pl.ring_of (16, cone_hi, a0=11.25), MACH)
	high (pl.join (pl.bolts_on_circle (0.188, 16, -0.292, r=0.006, h=0.005), pp.ring_band (0.295, ZG - 0.012, ZG + 0.012, 48, 0.003)), CADMIUM)
	# the chamber under the cone (hidden but for glimpses) and its blanket above it
	part.add (pl.lathe ([(r_out (s) + 0.012, -s) for s in (0.53, 0.47, 0.42, 0.36, 0.30)], 24, dens=0.4), JACKET, 'engine', smooth=60)
	part.add (pl.lathe ([(0.172, -0.292), (0.172, -0.262)], 32, dens=0.6), JACKET, 'engine')
	part.add (pl.lathe ([(0.176, -0.252), (0.180, -0.248), (0.180, -0.236), (0.176, -0.232)], 32, sectors=2), QUILT, 'engine', smooth=60)
	part.add (pl.lathe ([(0.172, -0.215), (0.172, -0.200)], 32, dens=0.6), JACKET, 'engine')
	# the inlet manifold (cold: from the fuel pump) and the outlet manifold (warm: to the turbines)
	part.add (pp.torus (0.200, 0.026, n=32, m=8, z=-0.270), FOIL_S, 'engine', smooth=60)
	part.add (pp.torus (0.196, 0.021, n=32, m=8, z=-0.222), STEEL, 'engine', smooth=60)
	for a in range (0, 360, 30): high (pl.rot (pl.along (pp.ring_band (0.026, -0.008, 0.008, 8, 0.003), (0.200, 0, -0.270), (0.200, 1, -0.270)), 'z', a + 15.0), TAPE)
	for a in range (0, 360, 60): high (pl.rot (pl.along (pp.bead (0.021, 0.0, 8, 0.0025), (0.196, 0, -0.222), (0.196, 1, -0.222)), 'z', a + 10.0), STEEL)
	high (pl.join (pp.ring_band (0.180, -0.246, -0.238, 32, 0.003), *[pl.rot (pl.box (0.004, 0.003, 0.02, (0.181, 0, -0.242)), 'z', a) for a in range (0, 360, 20)]), TAPE)
	# the injector flange and the head: a dome with the pintle's housing, the sleeve's actuator across the top
	ZF = -0.170
	fl = [(0.170, ZF - 0.030), (0.218, ZF - 0.030), (0.218, ZF - 0.017), (0.210, ZF - 0.015), (0.210, ZF - 0.011), (0.218, ZF - 0.009), (0.218, ZF + 0.004), (0.188, ZF + 0.004)]
	part.add (pl.lathe (fl, 48, sectors=2), MACH, 'engine', smooth=30, bevel=0.002)
	part.add (pl.bolts_on_circle (0.204, 30, ZF + 0.004, r=0.0055, h=0.007), CADMIUM, 'engine', lod=False)
	high (pl.bolts_on_circle (0.204, 30, ZF - 0.030, r=0.0055, h=0.006, down=True), CADMIUM)
	dome = [(0.188, ZF + 0.004)] + [(0.085 + 0.103 * math.cos (math.radians (t)), ZF + 0.004 + 0.052 * math.sin (math.radians (t))) for t in (20, 40, 60, 80)] + [(0.078, ZF + 0.058), (0.078, -0.078), (0.060, -0.072), (0.0, -0.072)]
	part.add (pl.lathe (dome, 40, sectors=2), DOME, 'engine', smooth=50, bevel=0.002)
	def dome_rib (i, a):
		pts = [(0.085 + 0.103 * math.cos (math.radians (t)), ZF + 0.004 + 0.052 * math.sin (math.radians (t))) for t in (8, 32, 56, 80)]
		return pl.join (*[pl.rod ((r0 + 0.001, 0, z0), (r1 + 0.001, 0, z1), 0.004, n=4, caps=False) for (r0, z0), (r1, z1) in zip (pts[:-1], pts[1:])])
	high (pl.ring_of (12, dome_rib, a0=15.0), DOME)
	high (pl.join (pl.bolts_on_circle (0.064, 10, -0.0745, r=0.0045, h=0.004), pp.ring_band (0.078, -0.105, -0.092, 24, 0.003)), CADMIUM)
	# the throttle actuator: a motor and screw jack across the head, a crank to the sleeve
	ta0, ta1 = V ((0.038, -0.075, -0.049)), V ((0.038, 0.165, -0.049))
	act_t = [(0.0, 0.0), (0.022, 0.0), (0.022, 0.012), (0.027, 0.016), (0.027, 0.10), (0.022, 0.104), (0.022, 0.115), (0.018, 0.118), (0.018, 0.20), (0.024, 0.204), (0.024, 0.225), (0.016, 0.24), (0.0, 0.24)]
	part.add (pl.along (pl.lathe (act_t, 12), ta0, ta1), BLACK, 'engine', smooth=40, bevel=0.002)
	part.add (pl.join (pl.box (0.07, 0.05, 0.02, (0.01, 0.0, -0.062)), pl.box (0.03, 0.022, 0.03, (-0.012, 0.0, -0.048))), MACH, 'engine', bevel=0.003)
	high (pl.along (pl.join (pp.ring_band (0.027, 0.03, 0.04, 12, 0.002), pp.ring_band (0.027, 0.08, 0.09, 12, 0.002), pl.bolts_on_circle (0.019, 6, 0.24 - 0.016, r=0.004, h=0.003)), ta0, ta1), BLACK)

	# the injector's face and pintle, seen up the bell; the chamber's inner wall is the tube wall
	part.add (pl.lathe ([(0.0, -0.215), (0.030, -0.215), (0.034, -0.205), (0.034, -BL.s_inj), (r_in (BL.s_inj) + 0.001, -BL.s_inj)], 24, dens=0.5), FACE, 'engine', lod=False, smooth=40)
	for rr in (0.06, 0.09, 0.12): high (pl.lathe ([(rr - 0.008, -BL.s_inj), (rr - 0.005, -BL.s_inj - 0.003), (rr + 0.005, -BL.s_inj - 0.003), (rr + 0.008, -BL.s_inj)], 24), FACE)
	high (pl.join (*[pl.rot (pl.box (0.004, 0.006, 0.014, (0.035, 0, -0.196)), 'z', 30.0 * k) for k in range (12)]), FACE)

	# ------------------------------------------------------------------
	# the bell: tube wall from under the boot to the joint, in two heat-tinted pieces; the extension skirt; inside
	def wall (s0, s1, n_seg): return [(r_out (s0 + (s1 - s0) * k / n_seg), -(s0 + (s1 - s0) * k / n_seg)) for k in range (n_seg, -1, -1)]
	v = 0.0
	for k, (s0, s1) in enumerate (((S_STEP, S_JOINT), (S_TUBE0, S_STEP))):
		prof = wall (s0, s1, 3)
		part.add (pl.lathe (prof, NB, tiles=tiles_for (s0, s1, r_out), v0=v, a0=A_SEAM, a1=A_SEAM + 360.0), BELL[1 - k], 'bell', smooth=60)
		v += sum (math.hypot (prof[i + 1][0] - prof[i][0], prof[i + 1][1] - prof[i][1]) for i in range (len (prof) - 1)) / pl.T
	sk = [1.0 - 0.010, 0.93, 0.86, 0.79, S_JOINT + 0.012]
	part.add (pl.lathe ([(r_in (s) + WS, -s) for s in sk], NB, tiles=1, v0=0.03), SKIRT, 'bell', smooth=60)
	ins = [BL.s_inj, 0.30, 0.34, 0.38, 0.42, BL.sn, 0.50, 0.56, 0.63, S_JOINT]
	part.add (pl.lathe ([(r_in (s), -s) for s in ins], NB, tiles=tiles_for (BL.s_inj, S_JOINT, r_in), v0=0.0, a0=A_SEAM, a1=A_SEAM + 360.0), BELL_IN, 'bell_inner', smooth=60)
	part.add (pl.lathe ([(r_in (s), -s) for s in (S_JOINT, 0.79, 0.86, 0.93, 1.0 - 0.004)], NB, tiles=1, v0=0.03), SKIRT_IN, 'bell_inner', smooth=60)
	# hat bands on the tube wall
	for s, w in ((s_b + 0.045, 0.022), (0.645, 0.022)):
		prof = [(r_out (s + w / 2) - 0.001, -(s + w / 2)), (r_out (s + w / 2 - 0.006) + 0.008, -(s + w / 2 - 0.006)), (r_out (s - w / 2 + 0.006) + 0.008, -(s - w / 2 + 0.006)), (r_out (s - w / 2) - 0.001, -(s - w / 2))]
		part.add (pl.lathe (prof, NB, sectors=2), BAND, 'engine', smooth=50, bevel=0.002)
		high (pl.rot (pl.box (0.016, 0.045, w * 0.8, (r_out (s) + 0.012, 0, -s)), 'z', 60.0 + 400.0 * s), BAND)
	# the turnaround manifold and the extension's bolted joint
	rj = r_out (S_JOINT)
	man = [(rj - 0.001, -(S_JOINT + 0.002))] + [(rj + 0.016 + 0.019 * math.cos (math.radians (t)), -(S_JOINT - 0.022) + 0.021 * math.sin (math.radians (t))) for t in (-90, -45, 0, 45, 90, 135)] + [(rj - 0.006, -(S_JOINT - 0.034))]
	part.add (pl.lathe (man, NB, sectors=3), STEEL, 'engine', smooth=60)
	jf = [(r_in (S_JOINT + 0.012) + WS - 0.001, -(S_JOINT + 0.016)), (rj + 0.030, -(S_JOINT + 0.016)), (rj + 0.030, -(S_JOINT + 0.002)), (rj - 0.001, -(S_JOINT + 0.002))]
	part.add (pl.lathe (jf, NB, sectors=3), BAND, 'engine', smooth=30, bevel=0.002)
	high (pl.join (pl.bolts_on_circle (rj + 0.019, 48, -(S_JOINT + 0.016), r=0.0045, h=0.004, down=True, a0=3.75), pl.lathe ([(rj + 0.030, -(S_JOINT + 0.010)), (rj + 0.032, -(S_JOINT + 0.010)), (rj + 0.032, -(S_JOINT + 0.008)), (rj + 0.030, -(S_JOINT + 0.008))], NB)), CADMIUM)
	for a in range (0, 360, 45): high (pl.rot (pl.along (pp.bead (0.019, 0.0, 8, 0.0025), (rj + 0.016, 0, -(S_JOINT - 0.022)), (rj + 0.016, 1, -(S_JOINT - 0.022))), 'z', a + 8.0), STEEL)
	# the skirt's stiffening bands (hat sections) and its rim: the exit plane is the rim's flat lip
	for s in (0.80, 0.895):
		w, rs = 0.020, (lambda q: r_in (q) + WS)
		prof = [(rs (s + w / 2) - 0.001, -(s + w / 2)), (rs (s + w / 2 - 0.005) + 0.010, -(s + w / 2 - 0.005)), (rs (s - w / 2 + 0.005) + 0.010, -(s - w / 2 + 0.005)), (rs (s - w / 2) - 0.001, -(s - w / 2))]
		part.add (pl.lathe (prof, NB, sectors=3), BAND, 'engine', smooth=50, bevel=0.002)
		def rivet (i, a, s=s): return pl.along (pl.bolt (0.004, 0.0025, n=6), (rs (s) + 0.010, 0, -s), (rs (s) + 1, 0, -s + 0.27))
		high (pl.ring_of (36, rivet, a0=5.0), BAND)
	rim = [(r_in (1.0), ZE), (r_in (1.0) + 0.014, ZE), (r_in (1.0) + 0.016, ZE + 0.008), (r_in (0.985) + 0.016, -0.985), (r_in (0.975) + WS + 0.001, -0.972), (r_in (0.99) + WS - 0.001, -0.990), (r_in (0.996), -0.996), (r_in (1.0), ZE)]
	part.add (pl.lathe (rim, NB, sectors=3), BAND, 'engine', smooth=50, bevel=0.002)

	# ------------------------------------------------------------------
	# the turbopumps (cast housings): fuel on +x (its axis along y), oxidiser on -y (its axis along x)
	XF, ZP = 0.385, -0.178
	f0, f1 = V ((XF, -0.125, ZP)), V ((XF, 0.115, ZP))
	def volute (tc, ht, r0, r1): return [(r0 + (r1 - r0) * math.sin (math.radians (t)), tc - ht * math.cos (math.radians (t))) for t in range (0, 181, 30)]
	vf = volute (0.165, 0.038, 0.058, 0.090)
	tp_f = [(0.030, 0.0), (0.060, 0.0), (0.072, 0.012), (0.072, 0.060), (0.080, 0.060), (0.080, 0.070), (0.050, 0.070), (0.050, 0.112), (0.070, 0.112), (0.070, 0.122)] + vf + [(0.046, 0.210), (0.046, 0.228), (0.064, 0.228), (0.064, 0.240), (0.040, 0.240)]
	k_t = 5
	part.add (pl.along (pl.lathe (tp_f[:k_t], 24, sectors=2), f0, f1), TURB, 'engine', smooth=50, bevel=0.002)
	part.add (pl.along (pl.lathe (tp_f[k_t - 1:], 24, sectors=2), f0, f1), CAST, 'engine', smooth=50, bevel=0.002)
	fh = [pl.bolts_on_circle (0.074, 14, 0.070, r=0.0045, h=0.004), pl.bolts_on_circle (0.062, 12, 0.112, r=0.0045, h=0.004, down=True), pl.bolts_on_circle (0.056, 10, 0.228, r=0.0045, h=0.004, down=True)]
	def rib_f (i, a): return pl.join (pl.box (0.007, 0.007, 0.040, (0.051, 0, 0.091)), *[pl.rod ((r0 + 0.001, 0, t0), (r1 + 0.001, 0, t1), 0.0035, n=4, caps=False) for (r0, t0), (r1, t1) in zip (vf[:-1], vf[1:])])
	high (pl.along (pl.join (*fh), f0, f1), CADMIUM)
	high (pl.along (pl.join (pl.ring_of (8, rib_f, a0=22.5), pp.bead (0.072, 0.036, 24, 0.0025)), f0, f1), CAST)
	YL, ZP2 = -0.375, -0.172
	o0, o1 = V ((0.105, YL, ZP2)), V ((-0.105, YL, ZP2))
	vo = volute (0.145, 0.032, 0.050, 0.076)
	tp_o = [(0.026, 0.0), (0.052, 0.0), (0.062, 0.010), (0.062, 0.052), (0.070, 0.052), (0.070, 0.061), (0.043, 0.061), (0.043, 0.098), (0.060, 0.098), (0.060, 0.107)] + vo + [(0.040, 0.183), (0.040, 0.198), (0.056, 0.198), (0.056, 0.210), (0.034, 0.210)]
	part.add (pl.along (pl.lathe (tp_o[:k_t], 24, sectors=2), o0, o1), TURB, 'engine', smooth=50, bevel=0.002)
	part.add (pl.along (pl.lathe (tp_o[k_t - 1:], 24, sectors=2), o0, o1), CAST, 'engine', smooth=50, bevel=0.002)
	oh = [pl.bolts_on_circle (0.064, 12, 0.061, r=0.0045, h=0.004), pl.bolts_on_circle (0.053, 10, 0.098, r=0.0045, h=0.004, down=True), pl.bolts_on_circle (0.049, 10, 0.198, r=0.0045, h=0.004, down=True)]
	def rib_o (i, a): return pl.join (pl.box (0.006, 0.006, 0.035, (0.044, 0, 0.080)), *[pl.rod ((r0 + 0.001, 0, t0), (r1 + 0.001, 0, t1), 0.003, n=4, caps=False) for (r0, t0), (r1, t1) in zip (vo[:-1], vo[1:])])
	high (pl.along (pl.join (*oh), o0, o1), CADMIUM)
	high (pl.along (pl.join (pl.ring_of (8, rib_o, a0=22.5), pp.bead (0.062, 0.030, 24, 0.0025)), o0, o1), CAST)
	# their brackets: two legs each to the injector flange, one to the thrust cone
	br = []
	for pa, pb in (((XF - 0.050, -0.030, ZP + 0.002), (0.216, -0.050, ZF - 0.012)), ((XF - 0.050, 0.060, ZP + 0.002), (0.214, 0.075, ZF - 0.012)), ((XF - 0.03, 0.02, ZP - 0.045), (0.268, 0.03, -0.345)),
			((0.035, YL + 0.043, ZP2 + 0.002), (0.045, -0.213, ZF - 0.012)), ((-0.045, YL + 0.043, ZP2 + 0.002), (-0.06, -0.209, ZF - 0.012)), ((0.0, YL + 0.03, ZP2 - 0.035), (0.02, -0.262, -0.342))):
		br.append (pl.rod (pa, pb, 0.009, n=6))
		for q, o in ((pa, pb), (pb, pa)): br.append (pl.along (pl.lathe ([(0.016, -0.006), (0.016, 0.010), (0.009, 0.018)], 6, caps=(True, False)), q, o))
	part.add (pl.join (*br), MACH, 'engine_struts', bevel=0.002, detail=True)

	# ------------------------------------------------------------------
	# the inlet ducts from the stage above: a flange under the joint plane, a gimbal bellows, an elbow into the pump
	def inlet (end, d_in, r, txt):
		"""end: the pump's inlet flange face, d_in: the direction out of it"""
		c = V (end) + V (d_in) * 0.125
		q = [V (end), c, V ((c.x, c.y, -0.150))]
		part.add (pl.tube (pp.rounded (q, 0.055, 4), r, n=14, caps=False), STEEL, 'engine', smooth=60)
		lo, hi = pp.flange (V (end) + V (d_in) * 0.008, d_in, r - 0.003, r + 0.020, 0.016, 14, 10, br=0.0045, bh=0.004)
		part.add (lo, STEEL, 'engine', bevel=0.002); high (hi, CADMIUM)
		part.add (pl.move (pp.bellows (r, 0.090, 4, amp=0.012, n=14), (c.x, c.y, -0.150)), STEEL, 'flex', smooth=75)
		part.add (pl.move (pl.lathe ([(r, -0.060), (r, -0.036)], 14), (c.x, c.y, 0)), STEEL, 'frame')
		lo, hi = pp.flange ((c.x, c.y, -0.030), (0, 0, 1), r - 0.003, r + 0.026, 0.016, 14, 10, br=0.005, bh=0.004, both=False)
		part.add (lo, STEEL, 'frame', bevel=0.002); high (hi, CADMIUM)
		high (pl.move (pp.bead (r, -0.040, 14, 0.0025), (c.x, c.y, 0)), STEEL)
		pp.hull_cyl (part, (c.x, c.y, -0.024), (c.x, c.y, -0.150), r + 0.012)
		pp.hull_path (part, pp.rounded (q, 0.055, 4), r + 0.006)
		return c
	cf = inlet (f1, (0, 1, 0), 0.044, 'txt_lh2')
	co = inlet (o1, (-1, 0, 0), 0.038, 'txt_lox')

	# ------------------------------------------------------------------
	# ducts. Cold: the fuel pump's discharge to the inlet manifold (foil wrapped), the oxidiser pump's discharge through
	# the throttle valve to the pintle (lagged). Warm (bare): outlet manifold to the fuel turbine, the crossover to the
	# oxidiser turbine, on through the shutoff valve to the injector's fuel manifold
	fd = [(XF - 0.012, 0.045, ZP - 0.080), (XF - 0.03, 0.048, -0.292), (0.300, 0.050, -0.300), (0.222, 0.050, -0.272)]
	duct (fd, 0.024, FOIL_S, 'engine_lines', bend=0.04, detail=True, frf=0.016, fmat=STEEL, inset=0.012)
	high (straps_on (fd, 0.024, 0.05, w=0.012), TAPE)
	od = [(-0.040, YL, ZP2 + 0.070), (-0.040, YL + 0.02, -0.085), (-0.040, -0.250, -0.072), (-0.040, -0.140, -0.072), (-0.034, -0.070, -0.100)]
	duct (od, 0.026, CLOTH, 'engine_lines', bend=0.05, detail=True, frf=0.016, inset=0.012)
	high (straps_on (od, 0.026, 0.045, w=0.010, h=0.004), MACH)
	# the throttle valve in it: a body with a flat-topped actuator
	tv = V ((-0.040, -0.195, -0.072))
	part.add (pl.along (pl.lathe ([(0.024, -0.045), (0.040, -0.045), (0.040, -0.037), (0.034, -0.033), (0.040, -0.012), (0.040, 0.012), (0.034, 0.033), (0.040, 0.037), (0.040, 0.045), (0.024, 0.045)], 12), tv - V ((0, 0, 0)), tv + V ((0, 1, 0))),
		CAST, 'engine_lines', smooth=40, bevel=0.002, detail=True)
	part.add (pl.along (pl.lathe ([(0.022, 0.0), (0.022, 0.085), (0.026, 0.085), (0.026, 0.094), (0.0, 0.094)], 10), tv + V ((-0.03, 0, 0)), tv + V ((-1, 0, -0.25))), BLACK, 'engine_lines', smooth=40, bevel=0.002, detail=True)
	valve_o = tv + V ((-0.115, 0, -0.03))
	wd = [(0.186, -0.088, -0.222), (0.262, -0.090, -0.214), (XF - 0.070, -0.090, ZP)]
	duct (wd, 0.024, STEEL, 'engine_lines', bend=0.03, detail=True, frf=0.015, inset=0.010)
	xo = [(XF, -0.125, ZP), (XF, YL, ZP), (0.105, YL, ZP2)]
	duct (xo, 0.030, STEEL, 'engine', bend=0.075, frf=0.018, segs=4)
	pp.hull_path (part, pp.rounded (xo, 0.075, 4), 0.034)
	sd = [(0.060, YL + 0.060, ZP2), (0.085, -0.262, ZP2 - 0.005), (0.075, -0.205, ZF - 0.013)]
	duct (sd, 0.024, STEEL, 'engine_lines', bend=0.03, detail=True, frf=0.015, inset=0.010, fl=(True, False))
	# the shutoff valve on it: a ball valve's body, its pneumatic actuator pointing outwards and up
	sv = V ((0.082, -0.262, ZP2 - 0.004))
	part.add (pl.along (pl.lathe ([(0.022, -0.032), (0.038, -0.032), (0.038, -0.024), (0.040, -0.010), (0.040, 0.010), (0.038, 0.024), (0.038, 0.032), (0.022, 0.032)], 12), sv, sv + V ((0.1, 0.6, -0.05))),
		CAST, 'engine_lines', smooth=40, bevel=0.002, detail=True)
	sva = unit ((0.75, -0.25, 0.6))
	part.add (pl.along (pl.lathe ([(0.020, 0.0), (0.020, 0.085), (0.025, 0.085), (0.025, 0.095), (0.0, 0.095)], 10), sv + sva * 0.03, sv + sva), BLACK, 'engine_lines', smooth=40, bevel=0.002, detail=True)
	valve_f = sv + sva * 0.125

	# ------------------------------------------------------------------
	# the gimbal actuators (azimuths 90 and 180): electric screw jacks from a lug under the ring frame to a lug on the
	# injector flange, a motor beside each
	act_b, act_r, act_m, motors = [], [], [], []
	for az in (90.0, 180.0):
		p0 = V (P (RL - 0.012, az, ZL - 0.004))
		p1 = V (P (0.262, az, ZF - 0.013))
		L = (p1 - p0).length
		lug = pl.join (pl.box (0.085, 0.085, 0.022, (R - 0.05, 0, ZB - 0.011)), pl.box (0.04, 0.010, 0.05, (RL - 0.012, 0.021, ZL - 0.006)), pl.box (0.04, 0.010, 0.05, (RL - 0.012, -0.021, ZL - 0.006)))
		part.add (pl.rot (lug, 'z', az), MACH, 'frame_truss', bevel=0.003, detail=True)
		elug = pl.join (pl.box (0.05, 0.07, 0.022, (0.238, 0, ZF - 0.013)), pl.box (0.035, 0.009, 0.04, (0.262, 0.019, ZF - 0.013)), pl.box (0.035, 0.009, 0.04, (0.262, -0.019, ZF - 0.013)))
		part.add (pl.rot (elug, 'z', az), MACH, 'engine', bevel=0.003)
		high (pl.rot (pl.join (*[pl.along (pl.bolt (0.008, 0.005), (rr, sy * 0.026, zz), (rr, sy, zz)) for sy in (-1, 1) for rr, zz in ((RL - 0.012, ZL - 0.004), (0.262, ZF - 0.013))]), 'z', az), CADMIUM)
		side = V ((0, 0, 1))
		body = pl.lathe ([(0.0, -0.022), (0.016, -0.022), (0.016, 0.018), (0.012, 0.028), (0.012, 0.040), (0.030, 0.046), (0.030, 0.056), (0.026, 0.060), (0.026, 0.185), (0.030, 0.189), (0.030, 0.200), (0.018, 0.206), (0.018, 0.218)], 12)
		act_b.append (pp.place (body, p0, p1, side))
		rod = pl.lathe ([(0.011, 0.214), (0.011, L - 0.045), (0.016, L - 0.040), (0.016, L - 0.026), (0.011, L - 0.020), (0.016, L - 0.016), (0.016, L + 0.020), (0.0, L + 0.020)], 10)
		act_r.append (pp.place (rod, p0, p1, side))
		mot = pl.join (pl.lathe ([(0.0, 0.050), (0.021, 0.050), (0.021, 0.150), (0.017, 0.154), (0.017, 0.170), (0.0, 0.170)], 10), pl.box (0.03, 0.04, 0.03, (-0.02, 0, 0.068)))
		act_m.append (pp.place (pl.move (mot, (0.048, 0, 0)), p0, p1, side))
		w = (p1 - p0).normalized (); u = (side - w * side.dot (w)).normalized ()
		motors.append (p0 + w * 0.170 + u * 0.048)
		high (pp.place (pl.join (pp.ring_band (0.026, 0.085, 0.095, 12, 0.002), pp.ring_band (0.026, 0.150, 0.160, 12, 0.002), pl.bolts_on_circle (0.024, 6, 0.056, r=0.004, h=0.003, down=True)), p0, p1, side), BLACK)
		pp.hull_cyl (part, p0 - w * 0.02, p1 + w * 0.02, 0.031)
	part.add (pl.join (*act_b), BLACK, 'actuators', smooth=40, bevel=0.002)
	part.add (pl.join (*act_r), CHROME, 'actuators', smooth=40, bevel=0.0015)
	part.add (pl.join (*act_m), MACH, 'actuators', smooth=40, bevel=0.002)

	# ------------------------------------------------------------------
	# the igniter in the dome and its exciter on the flange; the harness; pneumatic lines; the bleed line down the bell
	ig0 = V (P (0.150, 128.0, ZF + 0.030)); igd = unit (P (0.55, 128.0, 0.80))
	part.add (pl.along (pl.lathe ([(0.014, -0.01), (0.014, 0.022), (0.018, 0.022), (0.018, 0.034), (0.010, 0.034), (0.010, 0.060), (0.0, 0.060)], 8), ig0, ig0 + igd), MACH, 'engine_lines', bevel=0.0015, detail=True)
	exc = pl.rot (pl.join (pl.box (0.05, 0.085, 0.05, (0.250, 0, ZF - 0.005)), pl.rod ((0.250, -0.022, ZF + 0.02), (0.250, -0.022, ZF + 0.034), 0.010, n=8), pl.rod ((0.250, 0.022, ZF + 0.02), (0.250, 0.022, ZF + 0.034), 0.010, n=8)), 'z', 150.0)
	part.add (exc, BLACK, 'engine_lines', bevel=0.003, detail=True)
	e_top = [V (P (0.250, 150.0, ZF + 0.034)) + V (P (1.0, 240.0, 0.0)) * sgn * 0.022 for sgn in (-1, 1)]
	lead = [ig0 + igd * 0.058, ig0 + igd * 0.10, V (P (0.235, 140.0, ZF + 0.075)), e_top[0] + V ((0, 0, 0.04)), e_top[0]]
	part.add (pp.line (lead, 0.006, bend=0.03), RUBBER, 'engine_lines', smooth=60, detail=True)
	# the harness: a connector box inside the ring frame (azimuth 135), down a strut to the mount ring, a slack loop
	# over the gimbal to the injector flange, round it on clamps (azimuths 150 to 300), branches to the exciter, the
	# valves and the throttle actuator
	cb = pl.rot (pl.box (0.045, 0.15, 0.075, (RB - 0.0225, 0, -0.075)), 'z', 135.0)
	part.add (cb, PAINT, 'frame', bevel=0.004)
	high (pl.rot (pl.join (*[pl.along (pl.lathe ([(0.014, 0), (0.014, 0.010), (0.010, 0.010), (0.010, 0.020)], 10), (RB - 0.045, sy * 0.045, -0.075), (0, sy * 0.045, -0.075)) for sy in (-1, 0, 1)]), 'z', 135.0), MACH)
	sA, sB = V (P (RL, 157.0, ZL)), V (P (RM + 0.028, 135.0, ZG + 0.045)) - V (P (1.0, 225.0, 0.0)) * 0.04
	up = V ((0, 0, 0.030))
	h1 = [V (P (RB - 0.055, 137.0, -0.075)), V (P (RB - 0.085, 142.0, -0.095)), sA + (sB - sA) * 0.15 + up, sA + (sB - sA) * 0.5 + up, sA + (sB - sA) * 0.85 + up, V (P (RM - 0.01, 141.0, ZG + 0.05))]
	part.add (pp.line (h1, 0.008, bend=0.04), RUBBER, 'frame_lines', smooth=60, detail=True)
	cl = []
	for f in (0.25, 0.55, 0.82):
		q = sA + (sB - sA) * f
		cl.append (pl.along (pl.lathe ([(0.0185, -0.007), (0.023, -0.007), (0.023, 0.007), (0.0185, 0.007)], 10, dens=0.6), q, q + (sB - sA)))
		cl.append (pl.box (0.012, 0.012, 0.016, tuple (q + up * 0.8)))
	part.add (pl.join (*cl), MACH, 'frame_lines', detail=True, lod=False)
	RH, ZH = 0.232, ZF - 0.034
	h2 = [V (P (RM - 0.01, 141.0, ZG + 0.05)), V (P (0.355, 146.0, -0.300)), V (P (0.300, 150.0, -0.215)), V (P (0.262, 152.0, ZH - 0.02)), V (P (RH, 156.0, ZH))]
	part.add (pp.line (h2, 0.008, bend=0.05), RUBBER, 'flex_lines', smooth=60, detail=True)
	h3 = [V (P (RH, a, ZH)) for a in range (156, 301, 16)]
	part.add (pp.line (h3, 0.008, bend=0.02), RUBBER, 'engine_lines', smooth=60, detail=True)
	part.add (pl.join (*[pl.along (pl.box (0.022, 0.010, 0.022, (0.006, 0, 0)), P (RH - 0.008, a, ZH), P (RH - 0.008, a, 0.0)) for a in (172, 204, 236, 268, 300)]), MACH, 'engine_lines', detail=True, lod=False)
	branches = [
		[V (P (RH, 156.0, ZH)), V (P (0.262, 153.0, ZF + 0.02)), e_top[1] + V ((0, 0, 0.035)), e_top[1]],
		[V (P (RH, 220.0, ZH)), V (P (0.25, 222.0, ZF + 0.01)), valve_o + V ((-0.02, 0.0, 0.03)), valve_o],
		[V (P (RH, 300.0, ZH)), V (P (0.25, 302.0, ZH + 0.01)), valve_f + V ((0.0, -0.03, 0.03)), valve_f],
		[V (P (RH, 172.0, ZH)), V (P (0.215, 172.0, ZF + 0.03)), V (P (0.12, 150.0, -0.06)), V ((0.0, 0.10, -0.03)), V ((0.038, 0.120, -0.030)), V ((0.038, 0.120, -0.024))],
	]
	part.add (pl.join (*[pp.line (b, 0.0055, bend=0.03) for b in branches]), RUBBER, 'engine_lines', smooth=60, detail=True)
	# the frame's wiring to the gimbal actuators' motors
	fw = []
	for az, m in zip ((90.0, 180.0), motors):
		a0 = 131.0 if az < 135 else 139.0
		mid = [V (P (RB - 0.012, a0 + (az - a0) * f, -0.105)) for f in (0.0, 0.3, 0.6, 0.85)]
		fw.append (pp.line ([V (P (RB - 0.05, a0, -0.075))] + mid + [m + V ((0, 0, 0.06)), m + V ((0, 0, 0.018))], 0.006, bend=0.03))
	part.add (pl.join (*fw), RUBBER, 'frame_lines', smooth=60, detail=True)
	# pneumatics: a manifold block inside the ring frame (azimuth 250), two hoses over the gimbal to the valves' actuators
	mb = pl.rot (pl.box (0.04, 0.11, 0.06, (RB - 0.02, 0, -0.085)), 'z', 250.0)
	part.add (mb, MACH, 'frame', bevel=0.004)
	high (pl.rot (pl.join (*[pl.along (pl.bolt (0.005, 0.004), (RB - 0.04, sy * 0.04, -0.085 + sz_ * 0.02), (0, sy * 0.04, -0.085 + sz_ * 0.02)) for sy in (-1, 1) for sz_ in (-1, 1)]), 'z', 250.0), CADMIUM)
	hoses, nb_, nr_ = [], [], []
	for k, (tgt, daz) in enumerate (((valve_o, -4.0), (valve_f, 4.0))):
		a = V (P (RB - 0.04, 250.0 + daz, -0.085))
		pts = [a, a + V (P (0.05, 70.0, 0.0)), V (P (0.44, 250.0 + daz * 3, -0.20)), tgt + V ((0.0, -0.05, -0.02)) if k else tgt + V ((-0.03, -0.05, 0.0)), tgt]
		hoses.append (pp.line (pts, 0.0055, bend=0.05))
		for q, d in ((a + V (P (0.008, 70.0, 0.0)), V (P (1.0, 70.0, 0.0))), (tgt, pts[-2] - tgt)):
			(nb_ if k == 0 else nr_).append (pl.along (pl.lathe ([(0.009, -0.007), (0.009, 0.007)], 6, caps=(True, True), dens=0.7), q, q + d))
	part.add (pl.join (*hoses), RUBBER, 'flex_lines', smooth=60, detail=True)
	part.add (pl.join (*nb_), AN_BLUE, 'flex_lines', detail=True, lod=False)
	part.add (pl.join (*nr_), AN_RED, 'flex_lines', detail=True, lod=False)
	# the manifold's bleed line down the tube wall on clamps (over the tiling's seam), a pressure tap beside it
	sl = [0.575, 0.60, 0.635, 0.665]
	bl = [V (P (r_out (s) + 0.014, A_SEAM, -s)) for s in sl] + [V (P (rj + 0.030, A_SEAM, -(S_JOINT - 0.030)))]
	part.add (pp.line (bl, 0.006, bend=0.02), STEEL, 'engine_lines', smooth=60, detail=True)
	part.add (pl.join (*[pp.clamp_block (p, V ((0, 0, -1)), 0.006) for p in bl[1:4]]), MACH, 'engine_lines', detail=True, lod=False)
	part.add (pl.join (pl.along (pl.lathe ([(0.010, -0.008), (0.010, 0.010)], 6, caps=(True, True)), bl[0], bl[0] + V ((0, 0, 1))), pl.along (pl.lathe ([(0.010, -0.008), (0.010, 0.008)], 6, caps=(True, True)), bl[-1], bl[-1] + V (P (1, A_SEAM, 0)))),
		AN_BLUE, 'engine_lines', detail=True, lod=False)

	# ------------------------------------------------------------------
	# bake-only detail, by surface; the bake into the engine's quarter of eng_small
	for mat, bms in highs.items (): part.add_high (pl.join (*bms), mat, bevel=0.001)
	pp.bake (part, KEY, ao_dist=0.25)

	# markings: stencils on the inlet ducts' elbows
	for c, r, txt, az in ((cf, 0.044, 'txt_lh2', 20.0), (co, 0.038, 'txt_lox', 235.0)):
		part.add (pl.move (pl.decal_cyl (txt, r, -0.058, 0.021, az, lift=0.002), (c.x, c.y, 0)), pl.DECAL, 'frame_decals')

	# ------------------------------------------------------------------
	# the node, the thruster, collision shapes
	part.node ('fwd', 'stack', (0, 0, 0), (0, 0, 1), D, up=(0, 1, 0))
	part.thruster ('main', (0, 0, ZE), (0, 0, -1))
	part.hull_lathe ([(R + 0.014, 0.0), (R + 0.014, ZB)], 24)                                                                # the ring frame (a disc)
	part.hull_lathe ([(RM + RT, ZG + RT), (DO, zt (DO) + 0.004), (DO, zt (DO) - 0.008), (DI, zt (DI) - 0.016)], 24)          # mount ring, gimbal, collar
	part.hull_lathe ([(0.080, -0.072), (0.215, ZF + 0.004), (0.215, ZF - 0.030), (0.295, ZG + 0.022), (0.295, ZG - 0.030)], 20)   # head, chamber, thrust cone
	part.hull_lathe ([(DI - 0.008, zt (DI) - 0.022), (r_in (1.0) + 0.014, ZE)], 24)                                          # boot and bell
	pp.hull_rev (part, [(0.060, 0.0), (0.090, 0.07), (0.090, 0.20), (0.064, 0.24)], f0, f1, 12)                              # the fuel turbopump
	pp.hull_rev (part, [(0.052, 0.0), (0.076, 0.06), (0.076, 0.18), (0.056, 0.21)], o0, o1, 12)                              # the oxidiser turbopump

	for sx in (-1, 1):
		for sy in (-1, 1):                                                                                                     # the truss nodes on the mount ring
			part.hull ([(sx * a, sy * b, z) for a, b in ((0.258, 0.371), (0.279, 0.371), (0.371, 0.258), (0.371, 0.279)) for z in (-0.354, -0.335)])

	# the numbers
	mass, rule = pp.engine_mass (KEY)
	return {
		'family': E['family'], 'thrust': THRUST,
		'mass': mass, 'massRule': rule,
		'cg': [0, 0, -0.42], 'inertia': 'auto',
		'gimbal': {'range': GIMBAL, 'rate': 20},
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 8},
	}
