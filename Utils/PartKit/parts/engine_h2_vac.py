# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Hydrogen vacuum engine: an expander-cycle liquid-hydrogen / liquid-oxygen
upper-stage engine of the 180 kN class with a large vacuum nozzle, under a
2.0 m thrust frame.

Built as such engines are. The cycle is a closed expander: the hydrogen pump
feeds the coolant inlet manifold at the lower end of the tube-wall nozzle,
the hydrogen runs up the tubes, is collected in a manifold about the
chamber, drives the hydrogen pump's turbine, crosses over (a duct round the
nozzle) to the oxygen pump's turbine and returns to the injector. There is
no gas generator and nothing hot outside the chamber: the only heat tint is
on the chamber's jacket and the tube wall.

The parts: a thrust frame (four bipods of swaged tubes from a ring frame
under the standard joint ring to a machined thrust block), a cross-type
gimbal bearing, the oxygen dome and injector flanges, a jacketed chamber and
throat, a brazed tube-wall nozzle with hat bands and its coolant inlet
manifold, a bolted joint, and below it a thin dark composite nozzle
extension with metal stiffening bands and a rim at the exit plane; a
two-stage hydrogen turbopump and a smaller oxygen turbopump beside the
chamber (cast housings) on struts; the propellant inlet ducts from the stage
above with gimbal bellows (the hydrogen duct lagged in cloth with straps,
the oxygen duct wrapped in foil); the lagged pump discharge duct down to the
manifold through the fuel valve; the oxidiser valve on the oxygen riser; two
electromechanical gimbal actuators on outriggers; an igniter with its
exciter and lead; a valve pack with its small lines; chilldown bleed lines
with hoses across the gimbal; a pressure line and a drain down the tube
wall on clamps; a harness on clamps.

A baked hero part: the tube wall (kit_nozzle, heat tinted in pieces) and the
extension (kit_composite, with kit_metal bands) are shared tiling materials;
the powerhead is baked into this engine's quarter of the family sheet
eng_small. An original, generic design.

Frame: the forward node is at the origin, the engine hangs below (z < 0),
the nozzle's exit plane is z = -2.00. The hydrogen pump is on +x, the oxygen
pump on -x, the warm-gas ducts on +y, igniter and valve pack on -y.

Labels. Fixed with the stage: frame_ring, frame_ring_bolts, frame_box,
frame, frame_truss, frame_lines, frame_decals. Gimballed (everything below
the gimbal bearing at (0, 0, -0.46)): engine, engine_struts, engine_ducts,
engine_lines, engine_decals, bell (the tube wall's three pieces, the
extension, its bands), bell_inner (two). Between the two: actuators and
actuator_lines (the rods bridge frame and engine; motors and cables), flex
(the inlet ducts' bellows), flex_lines (hoses, the harness's slack loop).
Thin detail without hulls (flagged): frame_truss, frame_lines,
engine_struts, engine_ducts, engine_lines, actuator_lines, flex_lines.
"""

import math
import numpy as np
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd
import proplib as pp
from proplib import S, P, V, unit, place, flange, ring_band, torus, bead, bellows, path_frames, clamp_block, rounded, line

KEY = 'engine_h2_vac'
E = pp.ENGINES[KEY]
FAM = kd.FAMILIES[E['family']]
THRUST, GIMBAL = E['thrust'], E['gimbal']

TYPE = {
	'type': KEY, 'title': 'Hydrogen vacuum engine', 'category': 'Engines', 'class': 'hero',
	'family': 'hydrogen',
	'makes': {'thruster': {'group': 'main', 'gimbal': GIMBAL, 'plume': FAM['plume']}},
}

# what the construction, proportions and finish were taken from (public domain, NASA; linked, not copied)
REFS = [
	('An RL10 engine in a vacuum chamber test stand: bright tube-wall nozzle with band straps, small crowded powerhead, harness', 'https://images.nasa.gov/details/KSC-20160812-PH_DNG01_0078'),
	('RL10 engine on the test stand, close: stainless ducts with bolted flanges, foil-wrapped cryogenic lines, the manifold at the nozzle', 'https://images.nasa.gov/details/KSC-20160812-PH_DNG01_0012'),
	('RL10 engine on the test stand: ducts, flanges, the injector region', 'https://images.nasa.gov/details/KSC-20160812-PH_DNG01_0034'),
	('An RL10 thrust chamber and nozzle on display: tube wall, bands, manifolds', 'https://images.nasa.gov/details/KSC-20160812-PH_DNG01_0258'),
	('A nozzle extension guided onto the engine of an upper stage: thrust truss, dark composite extension cones, actuators', 'https://images.nasa.gov/details/05pd0034'),
	('NASA researchers examine an RL-10 engine: powerhead plumbing, braided hoses, foil-wrapped lines', 'https://images.nasa.gov/details/GRC-1962-C-60071'),
	('RL-10 engine characteristics: overall proportions of powerhead and nozzle', 'https://images.nasa.gov/details/9801769'),
	('A J-2X engine lifted onto its test stand: powerhead density, ducts, lagging, the manifold at the nozzle', 'https://images.nasa.gov/details/SSC-20110610-S00972'),
]

def sizes ():
	return [{'id': '20', 'title': '2.0 m mount', 'diameter': 2.0, 'length': E['length']}]

D = 2.0
ZE = -E['length']   # the exit plane
ZG = -0.46          # the gimbal's centre
XH, XO = 0.44, -0.46   # the hydrogen and the oxygen turbopump's axes (x; y = 0)
NB = 48   # the bell's sides (not at a joint; 64 put the mesh over the hero budget)

# the chamber's and bell's contour by s = -z: the injector face, the chamber, the throat, the exit
C = pp.Bell (0.655, 0.74, 0.84, -ZE, 0.155, 0.095, E['exit'], wall=0.010, tn=38.0, te=14.0)
r_in, r_out = C.r_in, C.r_out
S_T0 = 0.94         # the tube wall begins (the chamber and throat above it are jacketed)
S_X = 1.365         # the tube wall ends: the coolant inlet manifold and the extension's joint
S_E0 = 1.39         # the extension begins
TUBE = [S_T0, 0.98, 1.02, 1.06, 1.11, 1.16, 1.21, 1.26, 1.31, S_X]      # stations of the tube wall
TUBE_SPLITS = [1.06, 1.21]                                              # where its tint steps (under a band)
TUBE_BANDS = [S_T0, 1.06, 1.135, 1.21, 1.285]                           # hat bands (s)
EXT = [S_E0, 1.45, 1.52, 1.60, 1.68, 1.76, 1.84, 1.90, 1.95]            # stations of the extension (to the rim)
EXT_BANDS = [1.52, 1.68, 1.84]

# the shared, tiling surfaces: the tube wall by station (heat tint only: blued at the throat end, straw, then bright), the
# extension's composite, its metal bands and rim
BELL = [
	pl.shared ('kit_nozzle', (0.70, 0.80, 1.0), 'bell_throat'),
	pl.shared ('kit_nozzle', (1.0, 0.93, 0.78), 'bell_mid'),
	pl.shared ('kit_nozzle', (1.0, 0.98, 0.92), 'bell_low'),
]
BELL_IN = pl.shared ('kit_nozzle', (0.40, 0.40, 0.45), 'bell_inside')
EXT_OUT = pl.shared ('kit_composite', (1.25, 1.25, 1.28), 'extension')
EXT_IN = pl.shared ('kit_composite', (0.80, 0.80, 0.84), 'extension_inside')
EXT_BAND = pl.shared ('kit_metal', (0.78, 0.76, 0.72), 'extension_band')
RING = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PRIMER = pl.shared ('kit_skin', (0.50, 0.56, 0.30), 'primer')

# the baked surfaces (metalness by hand, as the large engine's: a full metal in the shade of a crowded powerhead goes
# black in the game, where the photographs show light castings and bright ducts)
PAINT = pl.zone ('base_paint', S (0.74, 0.76, 0.74), 'frame_paint')
MACH = pl.zone ('base_metal', (0.92, 0.93, 0.95), 'machined', metal=0.6)
CAST = pl.zone ('base_steel', (1.95, 1.96, 2.0), 'cast', rough=0.12, metal=0.25)
CAST_O = pl.zone ('base_steel', (1.72, 1.76, 1.86), 'cast_ox', rough=0.10, metal=0.3)
DOME = pl.zone ('base_steel', (1.70, 1.72, 1.78), 'dome', rough=0.05, metal=0.3)
STEEL = pl.zone ('base_metal', (0.88, 0.88, 0.90), 'stainless', metal=0.65)
BAND = pl.zone ('base_metal', (0.88, 0.86, 0.80), 'band', metal=0.6)
# (the chamber's jacket: straw at the throat, running out to plain steel at the injector end and at the tube wall)
JACKET = pl.zone ('base_steel', (1.60, 1.36, 0.98), 'jacket', metal=0.4, grad=(-0.84, -0.69, (1.42, 1.42, 1.48)))
TURB = pl.zone ('base_steel', (1.50, 1.50, 1.58), 'turbine', metal=0.4)
FACE = pl.zone ('base_steel', (0.55, 0.52, 0.50), 'injector_face', rough=0.1)
CLOTH = pl.zone ('base_cloth', (1.0, 0.99, 0.96), 'lagging')
FOIL_G = pl.zone ('base_foil', (1.0, 0.66, 0.20), 'foil_gold', metal=0.85, rough=0.06)
FOIL_S = pl.zone ('base_foil', (0.93, 0.94, 0.96), 'foil_silver', metal=0.85, rough=0.05)
RUBBER = pl.zone ('base_rubber', (1, 1, 1), 'rubber')
BLACK = pl.zone ('base_paint', S (0.10, 0.10, 0.11), 'black')
GREY = pl.zone ('base_paint', S (0.42, 0.45, 0.47), 'box_grey')
CHROME = pl.zone ('base_metal', (1.0, 1.0, 1.0), 'chrome', metal=0.9)
AN_BLUE = pl.zone ('base_metal', S (0.16, 0.30, 0.72), 'an_blue', metal=0.5)
AN_RED = pl.zone ('base_metal', S (0.75, 0.13, 0.10), 'an_red', metal=0.5)
CADMIUM = pl.zone ('base_metal', S (0.88, 0.78, 0.48), 'cadmium', metal=0.5)
AMBER = pl.zone ('base_paint', S (0.80, 0.50, 0.14), 'harness_tape', rough=-0.2)


def foil_material (zone):
	"""a foil's Blender material (as the landing leg's builder: mattex's base_foil colour map comes out all but
	black, which would bake a black wrap whatever the tint; while that is so, the tint alone is the colour and
	the map's crinkles come through its height and smoothness maps)"""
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

def volute (zc, hz, r0, r1):
	"""a pump's volute in section: a half round bulge from (r0, zc - hz) to (r0, zc + hz), out to r1"""
	return [(r0 + (r1 - r0) * math.sin (math.radians (t)), zc - hz * math.cos (math.radians (t))) for t in range (0, 181, 30)]

def sleeve (r0, r1, L, n=12, dens=0.8):
	"""a wrap (lagging, foil) over a straight pipe of radius r0, along +z from the origin"""
	return pl.lathe ([(r0, 0.0), (r1, 0.012), (r1, L - 0.012), (r0, L)], n, dens=dens)

def nut (q, d, r=0.012, h=0.022, dens=0.6):
	"""a line's union nut about q, along d"""
	return pl.along (pl.lathe ([(r, -h / 2), (r, h / 2)], 6, caps=(True, True), dens=dens), V (q), V (q) + unit (d))

def box_at (sx, sy, sz, r, az, z, bevel=0.0, dens=1.0):
	"""a box (radial, tangential, axial sizes) at radius r, azimuth az"""
	return pl.rot (pl.box (sx, sy, sz, (r, 0, z), dens=dens), 'z', az)


def build (part, sz, look):
	R = D / 2
	highs = {}
	def high (bm, mat): highs.setdefault (mat, []).append (bm)
	for f in (FOIL_G, FOIL_S): foil_material (f)

	# ------------------------------------------------------------------
	# the thrust frame (fixed)
	ring, bolts = pl.joint_ring (D, 0.0, up=False)
	part.add (ring, RING, 'frame_ring')
	part.add (bolts, RING, 'frame_ring_bolts', lod=False)
	# the ring frame under the joint ring: a box section, primed
	e = kd.RING_PROFILE[0]
	box = [(R + e[0], -e[1]), (R - 0.09, -e[1]), (R - 0.09, -0.155), (R, -0.155), (R, -kd.RING_PROFILE[-1][1])]
	part.add (pl.lathe (box, kd.sides (D), tiles=pl.tiles_about (R)), PRIMER, 'frame_box', smooth=30)

	# the thrust block: a machined hub with four arms, a bipod of swaged tubes from each arm's end to the ring frame
	hub = pl.lathe ([(0.0, -0.40), (0.135, -0.40), (0.16, -0.375), (0.16, -0.30), (0.115, -0.265), (0.0, -0.265)], 24)
	part.add (hub, MACH, 'frame', bevel=0.004)
	high (pl.bolts_on_circle (0.075, 8, -0.265, r=0.010, h=0.007), CADMIUM)
	high (ring_band (0.16, -0.36, -0.315, 24, 0.004), MACH)
	ZA, RA_, RL, ZL = -0.34, 0.36, 0.895, -0.205
	def arm (i, a):
		return pl.join (pl.box (0.24, 0.085, 0.085, (0.24, 0, ZA)), pl.box (0.045, 0.16, 0.065, (0.372, 0, ZA)))    # the arm, the clevis block the two struts pin into
	part.add (pl.ring_of (4, arm, a0=45.0), MACH, 'frame', bevel=0.005)
	def arm_high (i, a):
		out = []
		for sy in (-1, 1):
			out.append (pl.box (0.16, 0.004, 0.05, (0.235, sy * 0.0435, ZA)))        # (lightening pockets: a raised land on each side)
			for sz_ in (-1, 1): out.append (pl.along (pl.bolt (0.010, 0.007), (0.372, sy * 0.052, ZA + sz_ * 0.0325), (0.372, sy * 0.052, ZA + sz_)))
		return pl.join (*out)
	high (pl.ring_of (4, arm_high, a0=45.0), MACH)
	struts, lugs, lug_hi, strut_hi = [], [], [], []
	for i in range (4):
		A = 45.0 + 90.0 * i
		for sg in (-1, 1):
			az = A + sg * 28.0
			t = V (P (1.0, A + 90.0, 0.0)) * (sg * 0.05)
			p0 = V (P (RA_ + 0.012, A, ZA)) + t
			p1 = V (P (RL, az, ZL))
			L = (p1 - p0).length
			prof = [(0.016, 0.0), (0.016, 0.05), (0.033, 0.13), (0.033, L - 0.13), (0.016, L - 0.05), (0.016, L)]
			struts.append (pl.along (pl.lathe (prof, 12, caps=(True, True), dens=0.6), p0, p1))
			for zz in (0.13, L - 0.13): strut_hi.append (pl.along (bead (0.033, zz, 12, 0.003), p0, p1))
			for zz in (0.027, L - 0.027): strut_hi.append (pl.along (ring_band (0.016, zz - 0.010, zz + 0.010, 8, 0.005), p0, p1))
			# the lug under the ring frame
			lug = pl.join (pl.box (0.10, 0.10, 0.04, (R - 0.055, 0, -0.175)), pl.box (0.055, 0.014, 0.065, (RL, 0.029, -0.21)), pl.box (0.055, 0.014, 0.065, (RL, -0.029, -0.21)))
			lugs.append (pl.rot (lug, 'z', az))
			lh = [pl.along (pl.bolt (0.009, 0.006), (R - 0.055 + sx * 0.034, sy * 0.034, -0.195), (R - 0.055 + sx * 0.034, sy * 0.034, -1.0)) for sx in (-1, 1) for sy in (-1, 1)]
			lh += [pl.along (pl.bolt (0.011, 0.007), (RL, sy * 0.036, ZL), (RL, sy * 1.0, ZL)) for sy in (-1, 1)]
			lug_hi.append (pl.rot (pl.join (*lh), 'z', az))
	part.add (pl.join (*struts), PAINT, 'frame_truss', bevel=0.003, detail=True)
	part.add (pl.join (*lugs), MACH, 'frame_truss', bevel=0.004, detail=True)
	high (pl.join (*strut_hi), PAINT)
	high (pl.join (*lug_hi), CADMIUM)

	# the gimbal bearing: the frame's yoke (ears on +-y carrying the y pin), the cross, the engine's yoke (ears on +-x)
	yoke_f = pl.join (pl.box (0.12, 0.03, 0.13, (0, 0.085, -0.445)), pl.box (0.12, 0.03, 0.13, (0, -0.085, -0.445)))
	part.add (yoke_f, MACH, 'frame', bevel=0.005)
	part.add (pl.rod ((0, -0.114, ZG), (0, 0.114, ZG), 0.028, n=12), CHROME, 'frame', bevel=0.003)
	for sy in (-1, 1): high (pl.along (pl.lathe ([(0.042, 0), (0.042, 0.006), (0.028, 0.006)], 12), (0, sy * 0.100, ZG), (0, sy, ZG)), CADMIUM)
	part.add (pl.box (0.105, 0.105, 0.085, (0, 0, ZG)), JACKET, 'engine', bevel=0.007)
	part.add (pl.rod ((-0.114, 0, ZG), (0.114, 0, ZG), 0.028, n=12), CHROME, 'engine', bevel=0.003)
	for sx in (-1, 1): high (pl.along (pl.lathe ([(0.042, 0), (0.042, 0.006), (0.028, 0.006)], 12), (sx * 0.100, 0, ZG), (sx, 0, ZG)), CADMIUM)
	yoke_e = pl.join (pl.box (0.03, 0.12, 0.115, (0.085, 0, -0.4775)), pl.box (0.03, 0.12, 0.115, (-0.085, 0, -0.4775)))
	part.add (yoke_e, MACH, 'engine', bevel=0.005)
	part.add (pl.lathe ([(0.0, -0.555), (0.15, -0.555), (0.15, -0.535), (0.0, -0.535)], 24), MACH, 'engine', bevel=0.004)
	high (pl.bolts_on_circle (0.128, 12, -0.535, r=0.008, h=0.007), CADMIUM)

	# ------------------------------------------------------------------
	# the oxygen dome, the injector flanges, the chamber's jacket, the coolant collector
	dome = [(0.228, -0.630), (0.224, -0.612), (0.205, -0.590), (0.175, -0.572), (0.135, -0.560), (0.10, -0.556)]
	part.add (pl.lathe (dome, 40, sectors=2), DOME, 'engine', smooth=50)
	def dome_rib (i, a):
		out = []
		for (r0, z0), (r1, z1) in zip (dome[1:-1], dome[2:]): out.append (pl.rod ((r0 + 0.002, 0, z0), (r1 + 0.002, 0, z1), 0.005, n=4, caps=False))
		return pl.join (*out)
	high (pl.ring_of (12, dome_rib, a0=15.0), DOME)
	fl = [(0.21, -0.676), (0.25, -0.676), (0.25, -0.657), (0.241, -0.655), (0.241, -0.649), (0.25, -0.647), (0.25, -0.628), (0.222, -0.628)]
	part.add (pl.lathe (fl, 48, sectors=2), MACH, 'engine', smooth=30, bevel=0.003)
	part.add (pl.bolts_on_circle (0.2385, 30, -0.628, r=0.0075, h=0.010), CADMIUM, 'engine', lod=False)
	high (pl.bolts_on_circle (0.2385, 30, -0.676, r=0.0075, h=0.008, down=True), CADMIUM)
	jk = [0.955, 0.92, 0.89, C.sn, 0.84, 0.815, 0.79, 0.765, 0.74, 0.676]
	part.add (pl.lathe ([(r_out (s) + 0.007, -s) for s in jk], 40, sectors=2), JACKET, 'engine', smooth=50)
	for s in (0.80, 0.84, 0.88): high (ring_band (r_out (s) + 0.007, -s - 0.009, -s + 0.009, 40, 0.005), JACKET)
	high (ring_band (r_out (0.70) + 0.007, -0.70, -0.682, 40, 0.004), JACKET)
	# the collector about the chamber: the warmed hydrogen from the tubes, on its way to the turbines
	part.add (torus (0.212, 0.036, n=40, m=8, z=-0.725, dens=0.7), STEEL, 'engine', smooth=60)
	for a in range (0, 360, 60): high (pl.rot (pl.along (bead (0.036, 0.0, 10, 0.003), (0.212, 0, -0.725), (0.212, 1, -0.725)), 'z', a + 25.0), STEEL)
	# the injector's face, seen up the bell
	part.add (pl.lathe ([(0.0, -C.s_inj), (C.r_ch + 0.002, -C.s_inj)], 32, dens=0.4), FACE, 'engine', lod=False)
	for rr in (0.035, 0.07, 0.105, 0.135): high (pl.lathe ([(rr - 0.010, -C.s_inj), (rr - 0.007, -C.s_inj - 0.004), (rr + 0.007, -C.s_inj - 0.004), (rr + 0.010, -C.s_inj)], 32), FACE)

	# ------------------------------------------------------------------
	# the tube wall: outside in three heat-tinted pieces, hat bands over it; the coolant inlet manifold; the
	# extension's bolted joint
	def arcs_of (sts):
		arcs, acc, prev = {}, 0.0, None
		for s in sts:
			if prev is not None: acc += math.hypot (r_out (s) - r_out (prev), s - prev)
			arcs[s] = acc; prev = s
		return arcs
	sts = sorted (TUBE, reverse=True)           # from the manifold up: z increasing
	arcs = arcs_of (sts)
	edges = [sts[0]] + sorted (TUBE_SPLITS, reverse=True) + [sts[-1]]
	for k in range (len (edges) - 1):
		seg = [s for s in sts if edges[k + 1] <= s <= edges[k]]
		part.add (pl.lathe ([(r_out (s), -s) for s in seg], NB, tiles=1, v0=arcs[seg[0]] / pl.T), BELL[2 - k], 'bell', smooth=60)
	for s in TUBE_BANDS:
		w, h = (0.040 if s == S_T0 else 0.028), 0.010
		prof = [(r_out (s + w / 2) - 0.001, -(s + w / 2)), (r_out (s + w / 2 - 0.007) + h, -(s + w / 2 - 0.007)), (r_out (s - w / 2 + 0.007) + h, -(s - w / 2 + 0.007)), (r_out (s - w / 2) - 0.001, -(s - w / 2))]
		part.add (pl.lathe (prof, NB, dens=0.5), BAND, 'engine', smooth=50, bevel=0.003)
		bk = pl.box (0.020, 0.06, w * 0.8, (r_out (s) + h + 0.007, 0, -s))        # the band's buckle
		high (pl.rot (bk, 'z', 247.0 + 37.0 * TUBE_BANDS.index (s)), BAND)
	ZM = -(S_X - 0.030)
	RM = r_out (-ZM) + 0.040
	part.add (torus (RM, 0.036, n=48, m=8, z=ZM, dens=0.6), STEEL, 'engine', smooth=60)
	for a in range (0, 360, 45): high (pl.rot (pl.along (bead (0.036, 0.0, 10, 0.003), (RM, 0, ZM), (RM, 1, ZM)), 'z', a + 12.0), STEEL)
	jf = [(r_out (S_E0) - 0.002, -S_E0), (r_out (S_E0) + 0.032, -S_E0), (r_out (S_E0) + 0.032, -S_E0 + 0.011), (r_out (S_X) + 0.030, -S_X - 0.003), (r_out (S_X) + 0.030, -S_X + 0.008), (r_out (S_X) - 0.002, -S_X + 0.008)]
	part.add (pl.lathe (jf, NB, dens=0.5), MACH, 'engine', smooth=30, bevel=0.002)
	high (pl.bolts_on_circle (r_out (S_E0) + 0.019, 64, -S_E0, r=0.006, h=0.006, down=True), CADMIUM)
	high (pl.bolts_on_circle (r_out (S_X) + 0.018, 64, -S_X + 0.008, r=0.006, h=0.005), CADMIUM)

	# the extension: a thin composite shell with bonded metal stiffening bands and a rim at the exit plane
	sts = sorted (EXT, reverse=True)
	arcs = arcs_of (sts)
	ke = pl.tiles_about (r_out (1.70))
	part.add (pl.lathe ([(r_out (s), -s) for s in sts], NB, tiles=ke, v0=arcs[sts[0]] / pl.T), EXT_OUT, 'bell', smooth=60)
	for s in EXT_BANDS:
		w, h = 0.044, 0.014
		prof = [(r_out (s + w / 2) - 0.001, -(s + w / 2)), (r_out (s + w / 2 - 0.010) + h, -(s + w / 2 - 0.010)), (r_out (s - w / 2 + 0.010) + h, -(s - w / 2 + 0.010)), (r_out (s - w / 2) - 0.001, -(s - w / 2))]
		part.add (pl.lathe (prof, NB, tiles=pl.tiles_about (r_out (s))), EXT_BAND, 'bell', smooth=50)
	rim = [(r_in (-ZE), ZE), (r_out (-ZE) + 0.020, ZE), (r_out (-ZE) + 0.024, ZE + 0.010), (r_out (1.955) + 0.024, -1.955), (r_out (1.95) + 0.010, -1.942), (r_out (1.945) - 0.001, -1.936)]
	part.add (pl.lathe (rim, NB, tiles=pl.tiles_about (r_out (1.97))), EXT_BAND, 'bell', smooth=50)
	# the inside: the chamber and the tube wall dark, the extension's composite
	ins = [C.s_inj, 0.74, 0.765, 0.79, 0.815, 0.84, C.sn, 0.89, S_T0, 1.0, 1.06, 1.16, 1.26, S_X]
	part.add (pl.lathe ([(r_in (s), -s) for s in ins], NB, tiles=1, v0=ins[0] / pl.T), BELL_IN, 'bell_inner', smooth=60)
	ins = [S_X, 1.45, 1.60, 1.76, 1.90, -ZE]
	part.add (pl.lathe ([(r_in (s), -s) for s in ins], NB, tiles=ke, v0=ins[0] / pl.T), EXT_IN, 'bell_inner', smooth=60)

	# ------------------------------------------------------------------
	# the hydrogen turbopump (axis parallel to the engine's, at x = XH): inlet at the top, two pump stages, the turbine
	vol1, vol2 = volute (-0.70, 0.045, 0.110, 0.155), volute (-0.83, 0.045, 0.115, 0.165)
	pump = vol2 + [(0.10, -0.785), (0.10, -0.745)] + vol1 + [(0.075, -0.655), (0.075, -0.625), (0.105, -0.625), (0.105, -0.61), (0.06, -0.61)]
	part.add (pl.move (pl.lathe (pump, 28, sectors=2), (XH, 0, 0)), CAST, 'engine', smooth=50, bevel=0.003)
	turb = [(0.06, -1.03), (0.095, -1.03), (0.095, -1.015), (0.075, -1.01), (0.12, -0.965), (0.14, -0.945), (0.14, -0.905), (0.155, -0.905), (0.155, -0.89), (0.115, -0.89), (0.115, -0.875)]
	part.add (pl.move (pl.lathe (turb, 28, sectors=2), (XH, 0, 0)), TURB, 'engine', smooth=50, bevel=0.003)
	ph = [pl.bolts_on_circle (0.142, 18, -0.89, r=0.0065, h=0.007), pl.bolts_on_circle (0.142, 18, -0.905, r=0.0065, h=0.007, down=True),
		pl.bolts_on_circle (0.092, 12, -0.61, r=0.006, h=0.006), pl.bolts_on_circle (0.092, 12, -0.625, r=0.006, h=0.006, down=True),
		pl.bolts_on_circle (0.084, 10, -1.03, r=0.006, h=0.006, down=True)]
	high (pl.move (pl.join (*ph), (XH, 0, 0)), CADMIUM)
	def body_rib (i, a): return pl.box (0.010, 0.010, 0.038, (0.102, 0, -0.765))
	high (pl.move (pl.ring_of (10, body_rib, a0=18.0), (XH, 0, 0)), CAST)
	def vol_rib (pts):
		def f (i, a):
			return pl.join (*[pl.rod ((r0 + 0.002, 0, z0), (r1 + 0.002, 0, z1), 0.0045, n=4, caps=False) for (r0, z0), (r1, z1) in zip (pts[:-1], pts[1:])])
		return f
	high (pl.move (pl.join (pl.ring_of (9, vol_rib (vol1), a0=20.0), pl.ring_of (9, vol_rib (vol2), a0=0.0)), (XH, 0, 0)), CAST)
	high (pl.move (pl.join (ring_band (0.14, -0.935, -0.918, 24, 0.004), bead (0.12, -0.965, 24, 0.003)), (XH, 0, 0)), TURB)
	# the turbine's inlet scroll
	part.add (pl.move (torus (0.15, 0.030, n=24, m=8, z=-0.925, dens=0.8), (XH, 0, 0)), TURB, 'engine', smooth=60)

	# the oxygen turbopump (at x = XO): one stage, its turbine below
	volo = volute (-0.775, 0.05, 0.095, 0.13)
	pump_o = volo + [(0.065, -0.725), (0.065, -0.66), (0.088, -0.66), (0.088, -0.645), (0.05, -0.645)]
	part.add (pl.move (pl.lathe (pump_o, 24, sectors=2), (XO, 0, 0)), CAST_O, 'engine', smooth=50, bevel=0.003)
	turb_o = [(0.05, -0.95), (0.08, -0.95), (0.08, -0.937), (0.063, -0.932), (0.10, -0.895), (0.115, -0.88), (0.115, -0.85), (0.128, -0.85), (0.128, -0.837), (0.095, -0.837), (0.095, -0.825)]
	part.add (pl.move (pl.lathe (turb_o, 24, sectors=2), (XO, 0, 0)), TURB, 'engine', smooth=50, bevel=0.003)
	ph = [pl.bolts_on_circle (0.117, 14, -0.837, r=0.006, h=0.006), pl.bolts_on_circle (0.117, 14, -0.85, r=0.006, h=0.006, down=True),
		pl.bolts_on_circle (0.077, 10, -0.645, r=0.0055, h=0.006), pl.bolts_on_circle (0.077, 10, -0.66, r=0.0055, h=0.006, down=True),
		pl.bolts_on_circle (0.069, 8, -0.95, r=0.0055, h=0.006, down=True)]
	high (pl.move (pl.join (*ph), (XO, 0, 0)), CADMIUM)
	high (pl.move (pl.join (pl.ring_of (8, vol_rib (volo), a0=22.5), pl.ring_of (8, lambda i, a: pl.box (0.009, 0.009, 0.06, (0.067, 0, -0.6925)), a0=0.0)), (XO, 0, 0)), CAST_O)
	high (pl.move (pl.join (ring_band (0.115, -0.874, -0.858, 24, 0.004), bead (0.10, -0.895, 24, 0.003)), (XO, 0, 0)), TURB)
	part.add (pl.move (torus (0.125, 0.026, n=24, m=8, z=-0.866, dens=0.8), (XO, 0, 0)), TURB, 'engine', smooth=60)

	# the pumps' mounts: links to the injector flange, struts to the tube wall's first band
	mounts = []
	def strut (pa, pb, r=0.011):
		mounts.append (pl.rod (pa, pb, r, n=6, dens=0.5))
		for q, o in ((pa, pb), (pb, pa)):
			mounts.append (pl.along (pl.lathe ([(r * 1.7, -0.008), (r * 1.7, 0.014), (r, 0.024)], 6, caps=(True, False), dens=0.5), q, o))
	rb = r_out (S_T0) + 0.012
	for sy in (-1, 1):
		strut ((XH - 0.0525, sy * 0.091, -0.6175), P (0.245, sy * 28.0, -0.640))
		strut ((XH - 0.155 * math.cos (math.radians (70)), sy * 0.146, -0.8975), P (rb, sy * 40.0, -S_T0))
		strut ((XO + 0.044, sy * 0.076, -0.6525), P (0.245, 180.0 - sy * 22.0, -0.652), 0.010)
		strut ((XO + 0.128 * math.cos (math.radians (75)), sy * 0.124, -0.8435), P (rb, 180.0 - sy * 42.0, -S_T0))
	part.add (pl.join (*mounts), MACH, 'engine_struts', bevel=0.002, detail=True)

	# ------------------------------------------------------------------
	# the propellant inlet ducts from the stage above: a flange under the joint plane, the wrapped duct, a gimbal bellows,
	# a spool to the pump
	def inlet (x, r, rf, z_bel, z_pump, conv, wrap, rw, nstraps):
		top = pl.move (pl.lathe ([(r, z_bel), (r, -0.045)], 16, dens=0.6), (x, 0, 0))
		lo, hi = flange ((x, 0, -0.035), (0, 0, 1), r - 0.004, rf, 0.022, 16, 12, both=False)
		part.add (pl.join (top, lo), STEEL, 'frame', bevel=0.003)
		high (pl.join (hi, pl.move (pl.join (bead (r, -0.052, 16), bead (r, z_bel + 0.012, 16)), (x, 0, 0))), STEEL)
		L = 0.20
		part.add (pl.move (bellows (r, L, conv, amp=0.014), (x, 0, z_bel - L)), STEEL, 'flex', smooth=75)
		# the wrap above the bellows, with its straps
		z0, z1 = z_bel + 0.025, -0.060
		part.add (pl.move (sleeve (r, rw, z1 - z0, 16), (x, 0, z0)), wrap, 'frame', smooth=50)
		for k in range (nstraps):
			zz = z0 + (z1 - z0) * (k + 0.5) / nstraps
			high (pl.move (ring_band (rw, zz - 0.008, zz + 0.008, 16, 0.004), (x, 0, 0)), MACH)
		# the spool below it
		zs = z_bel - L
		part.add (pl.move (pl.lathe ([(rf, z_pump), (rf, z_pump + 0.015), (r, z_pump + 0.015), (r, zs)], 16, dens=0.8), (x, 0, 0)), STEEL, 'engine', bevel=0.003)
		high (pl.move (pl.join (pl.bolts_on_circle ((r + rf) / 2 + 0.004, 12, z_pump + 0.015, r=0.006, h=0.006), pl.lathe ([(rf, z_pump - 0.002), (rf + 0.0025, z_pump - 0.002), (rf + 0.0025, z_pump + 0.002), (rf, z_pump + 0.002)], 16)), (x, 0, 0)), CADMIUM)
		if zs - z_pump > 0.10:
			part.add (pl.move (sleeve (r, rw, zs - z_pump - 0.045, 16), (x, 0, z_pump + 0.03)), wrap, 'engine', smooth=50)
			high (pl.move (ring_band (rw, (zs + z_pump) / 2 - 0.004, (zs + z_pump) / 2 + 0.012, 16, 0.004), (x, 0, 0)), MACH)
	inlet (XH, 0.065, 0.105, -0.27, -0.61, 6, CLOTH, 0.085, 3)
	inlet (XO, 0.050, 0.086, -0.29, -0.645, 6, FOIL_G, 0.062, 3)
	# the lagging's lacing: a seam along the duct, baked
	high (pl.box (0.006, 0.014, 0.19, (XH - 0.086, 0.0, -0.155)), CLOTH)

	# ------------------------------------------------------------------
	# the ducts (thin detail: no hulls). Flanged joints at their ends.
	ducts, duct_fl = {}, []
	def duct (pts, r, mat, bend, n=10, ends=(True, True), rf=None, dens=0.7, segs=3):
		ducts.setdefault (mat, []).append (pl.tube (rounded (pts, bend, segs), r, n=n, caps=False, dens=dens))
		(pa, da), (pb, db) = path_frames (pts)
		rf = rf or r + 0.026
		for on, q, d in ((ends[0], pa + da * 0.035, da), (ends[1], pb - db * 0.035, db)):
			if not on: continue
			lo, hi = flange (q, d, r - 0.004, rf, 0.022, 12, 8, br=0.0055, bh=0.005, dens=0.6)
			duct_fl.append (lo); high (hi, CADMIUM)
	# the pump's discharge: out of the second stage, through the fuel valve, down to the coolant inlet manifold (lagged)
	dis = [(XH + 0.135, 0, -0.83), (0.625, 0, -0.83), (0.625, 0, -1.17), (RM + 0.030, 0, ZM + 0.022)]
	duct (dis, 0.034, STEEL, 0.06, ends=(True, False))
	ducts.setdefault (CLOTH, []).append (pl.move (sleeve (0.034, 0.050, 0.17, 12, dens=0.8), (0.625, 0, -1.15)))
	for zz in (-1.11, -1.02): high (pl.move (ring_band (0.050, zz - 0.007, zz + 0.007, 12, 0.004), (0.625, 0, 0)), MACH)
	part.add (pl.along (pl.lathe ([(0.030, -0.01), (0.052, -0.01), (0.052, 0.012), (0.040, 0.035)], 12, dens=0.7), (RM + 0.030, 0, ZM + 0.022) , V ((RM + 0.030, 0, ZM + 0.022)) + unit (V (dis[2]) - V (dis[3]))), STEEL, 'engine_ducts', bevel=0.002, detail=True)   # its boss on the manifold
	# the collector's outlet to the hydrogen turbine's scroll
	duct ([(0.135, 0.19, -0.725), (0.21, 0.30, -0.73), (0.50, 0.30, -0.80), (0.50, 0.30, -0.925), (0.50, 0.168, -0.925)], 0.034, STEEL, 0.07, ends=(False, True))
	# the crossover: from the hydrogen turbine's outlet round the tube wall to the oxygen turbine's inlet
	cross = [(XH, 0, -1.03), (XH, 0, -1.135)] + [P (0.445, a, -1.135) for a in range (20, 161, 20)] + [(XO, 0, -1.135), (XO, 0, -0.95)]
	duct (cross, 0.040, STEEL, 0.06, n=12, segs=2)
	for a in (60.0, 120.0):       # its brackets to the band below it
		q = V (P (0.445, a, -1.135))
		ducts.setdefault (BAND, []).append (pl.join (pl.along (pl.lathe ([(0.040, -0.012), (0.046, -0.012), (0.046, 0.012), (0.040, 0.012)], 12, dens=0.5), q, q + V (P (1.0, a + 90.0, 0.0))),
			pl.rod (q + V (P (-0.03, a, -0.02)), P (r_out (1.21) + 0.010, a, -1.21), 0.009, n=6, dens=0.5)))
	# the oxygen turbine's outlet: the return to the injector, a riser between pump and chamber
	ret = [(XO + 0.135, 0.04, -0.866), (-0.293, 0.04, -0.866), (-0.293, 0.04, -0.652), (-0.255, 0.04, -0.652)]
	duct (ret, 0.026, STEEL, 0.04, ends=(False, False))
	part.add (pl.box (0.05, 0.075, 0.046, (-0.262, 0.04, -0.652)), MACH, 'engine', bevel=0.004)      # its boss on the flange
	# the oxygen pump's discharge: a riser through the oxidiser valve into the dome (foil wrapped)
	oxr = [(XO + 0.125, -0.042, -0.775), (-0.295, -0.042, -0.775), (-0.295, -0.042, -0.598), (-0.205, -0.035, -0.588)]
	duct (oxr, 0.026, FOIL_S, 0.04, ends=(False, False), dens=0.8)
	part.add (pl.along (pl.lathe ([(0.024, -0.01), (0.042, -0.01), (0.042, 0.010), (0.032, 0.03)], 10, dens=0.7), (-0.205, -0.035, -0.588), (-0.30, -0.042, -0.598)), DOME, 'engine', bevel=0.002)   # the dome's inlet boss
	for mat, bms in ducts.items (): part.add (pl.join (*bms), mat, 'engine_ducts', smooth=50, detail=True)
	part.add (pl.join (*duct_fl), STEEL, 'engine_ducts', bevel=0.002, detail=True)

	# the valves: a ball valve's body in the duct, its actuator beside it
	def valve (q, d, u, rp, rb_, mat_act=BLACK):
		q, d, u = V (q), unit (d), unit (u)
		body = pl.lathe ([(rp, -0.075), (rb_, -0.075), (rb_, -0.062), (rp + 0.012, -0.056), (rb_ + 0.006, -0.028), (rb_ + 0.006, 0.028), (rp + 0.012, 0.056), (rb_, 0.062), (rb_, 0.075), (rp, 0.075)], 12)
		part.add (pl.along (body, q, q + d), CAST, 'engine_ducts', smooth=40, bevel=0.003, detail=True)
		high (pl.along (pl.join (pl.bolts_on_circle (rb_ - 0.010, 8, 0.075, r=0.005, h=0.005), pl.bolts_on_circle (rb_ - 0.010, 8, -0.075, r=0.005, h=0.005, down=True)), q, q + d), CADMIUM)
		a0 = rb_ * 0.8
		act = pl.lathe ([(0.024, a0), (0.036, a0 + 0.012), (0.036, a0 + 0.026), (0.030, a0 + 0.026), (0.030, a0 + 0.125), (0.035, a0 + 0.125), (0.035, a0 + 0.138), (0.0, a0 + 0.138)], 10)
		part.add (pl.along (act, q, q + u), mat_act, 'engine_lines', smooth=40, bevel=0.003, detail=True)
		high (pl.along (pl.join (ring_band (0.030, a0 + 0.05, a0 + 0.062, 10, 0.003), pl.bolts_on_circle (0.027, 6, a0 + 0.138, r=0.005, h=0.004)), q, q + u), mat_act)
		return q + u * (a0 + 0.138)
	mfv_top = valve ((0.625, 0, -0.925), (0, 0, -1), (0, -1, 0), 0.034, 0.058)
	mov_top = valve ((-0.295, -0.042, -0.69), (0, 0, 1), (0, -1, 0), 0.026, 0.044)

	# ------------------------------------------------------------------
	# the gimbal actuators (azimuths 135 and 225): electromechanical, from a lug under the ring frame to an outrigger on
	# the engine; their controller on the ring frame between them
	act_blk, act_rod, act_mot, outr, motors = [], [], [], [], []
	for az in (135.0, 225.0):
		p0 = V (P (RL - 0.005, az, ZL - 0.005))
		p1 = V (P (0.40, az, -0.72))
		L = (p1 - p0).length
		lug = pl.join (pl.box (0.12, 0.11, 0.04, (R - 0.065, 0, -0.175)), pl.box (0.06, 0.016, 0.075, (RL - 0.005, 0.033, -0.207)), pl.box (0.06, 0.016, 0.075, (RL - 0.005, -0.033, -0.207)))
		part.add (pl.rot (lug, 'z', az), MACH, 'frame_truss', bevel=0.004, detail=True)
		high (pl.rot (pl.join (*[pl.along (pl.bolt (0.012, 0.007), (RL - 0.005, sy * 0.041, ZL - 0.005), (RL - 0.005, sy, ZL - 0.005)) for sy in (-1, 1)]), 'z', az), CADMIUM)
		side = V (P (1.0, az + 90.0, 0.0)) * (1 if az < 180 else -1)
		body = pl.lathe ([(0.0, -0.030), (0.024, -0.030), (0.024, 0.024), (0.018, 0.040), (0.018, 0.070), (0.050, 0.080), (0.050, 0.094), (0.044, 0.098), (0.044, 0.40), (0.050, 0.404), (0.050, 0.424), (0.030, 0.434), (0.030, 0.455), (0.022, 0.46)], 14)
		act_blk.append (place (body, p0, p1, side))
		rodp = pl.lathe ([(0.018, 0.45), (0.018, L - 0.070), (0.026, L - 0.062), (0.026, L - 0.040), (0.016, L - 0.032), (0.022, L - 0.024), (0.022, L + 0.026), (0.0, L + 0.026)], 12)
		act_rod.append (place (rodp, p0, p1, side))
		# the motor beside the body on its gearbox
		mt = pl.join (pl.box (0.105, 0.070, 0.075, (0.050, 0, 0.135)), pl.move (pl.lathe ([(0.0, 0.17), (0.036, 0.17), (0.036, 0.33), (0.030, 0.336), (0.030, 0.352), (0.0, 0.352)], 12), (0.092, 0, 0)))
		act_mot.append (place (mt, p0, p1, side))
		w = (p1 - p0).normalized ()
		u = (side - w * side.dot (w)).normalized ()
		motors.append ((p0 + w * 0.352 + u * 0.092, w, u))
		high (place (pl.join (ring_band (0.044, 0.19, 0.203, 14, 0.003), ring_band (0.044, 0.30, 0.313, 14, 0.003), pl.bolts_on_circle (0.045, 8, 0.094, r=0.005, h=0.004, down=True),
			pl.move (pl.join (ring_band (0.036, 0.20, 0.21, 12, 0.003), ring_band (0.036, 0.29, 0.30, 12, 0.003)), (0.092, 0, 0))), p0, p1, side), BLACK)
		# the outrigger: four tubes from the injector flange and the tube wall's first band to a lug
		for da in (-12.0, 12.0):
			outr.append (pl.rod (P (0.247, az + da, -0.652), p1 + V ((0, 0, 0.016)), 0.013, n=6, dens=0.5))
		for da in (-26.0, 26.0):
			outr.append (pl.rod (P (rb, az + da, -S_T0), p1 - V ((0, 0, 0.016)), 0.013, n=6, dens=0.5))
		outr.append (pl.rot (pl.join (pl.box (0.06, 0.016, 0.085, (0.40, 0.033, -0.72)), pl.box (0.06, 0.016, 0.085, (0.40, -0.033, -0.72))), 'z', az))
		high (pl.rot (pl.join (*[pl.along (pl.bolt (0.012, 0.007), (0.40, sy * 0.041, -0.72), (0.40, sy, -0.72)) for sy in (-1, 1)]), 'z', az), CADMIUM)
		pp.hull_cyl (part, p0 - w * 0.025, p1 + w * 0.025, 0.054)
	part.add (pl.join (*act_blk), BLACK, 'actuators', smooth=40, bevel=0.003)
	part.add (pl.join (*act_rod), CHROME, 'actuators', smooth=40, bevel=0.002)
	part.add (pl.join (*act_mot), GREY, 'actuator_lines', smooth=40, bevel=0.004, detail=True)
	part.add (pl.join (*outr), PAINT, 'engine_struts', bevel=0.003, detail=True)
	# the controller: a finned box on the ring frame at azimuth 180, a cable to each motor
	part.add (box_at (0.07, 0.26, 0.115, R - 0.125, 180.0, -0.108), GREY, 'frame', bevel=0.005)
	high (pl.rot (pl.join (*[pl.box (0.006, 0.012, 0.10, (R - 0.162, -0.10 + 0.025 * k, -0.108)) for k in range (9)]), 'z', 180.0), GREY)
	high (pl.rot (pl.join (*[pl.along (pl.lathe ([(0.017, 0), (0.017, 0.012), (0.012, 0.012), (0.012, 0.026)], 10), (R - 0.125, sy * 0.105, -0.166), (R - 0.125, sy * 0.105, -1.0)) for sy in (-1, 1)]), 'z', 180.0), MACH)
	cables = []
	for (pm, w, u), sy in zip (motors, (-1, 1)):
		a = V (P (R - 0.125, 180.0, -0.19)) + V ((0, sy * 0.105, 0))
		cables.append (line ([a + V ((0, 0, 0.02)), a + V ((0.01, sy * 0.02, -0.07)), pm + w * 0.10 + u * 0.03, pm + w * 0.035, pm], 0.009, bend=0.05))
		cables.append (nut (pm + w * 0.006, w, 0.014, 0.024))
	part.add (pl.join (*cables), RUBBER, 'actuator_lines', smooth=60, detail=True)

	# ------------------------------------------------------------------
	# the igniter in the injector's side (azimuth 270), its exciter on a bracket, the lead between them
	ig0, ig1 = V (P (0.215, 270.0, -0.600)), V (P (0.35, 270.0, -0.552))
	ig = pl.lathe ([(0.022, 0.0), (0.022, 0.030), (0.016, 0.035), (0.016, 0.085), (0.024, 0.090), (0.024, 0.118), (0.012, 0.123), (0.012, 0.143), (0.0, 0.143)], 10, dens=0.8)
	part.add (pl.along (ig, ig0, ig1), MACH, 'engine_lines', smooth=40, bevel=0.002, detail=True)
	igd = unit (ig1 - ig0)
	part.add (box_at (0.075, 0.115, 0.095, 0.325, 296.0, -0.705), GREY, 'engine_lines', bevel=0.005, detail=True)
	part.add (pl.join (box_at (0.05, 0.03, 0.012, 0.268, 296.0, -0.682, dens=0.5), box_at (0.012, 0.03, 0.06, 0.283, 296.0, -0.705, dens=0.5)), MACH, 'engine_lines', detail=True, lod=False)
	high (pl.rot (pl.join (*[pl.along (pl.bolt (0.006, 0.004), (0.3625, sy * 0.045, -0.705 + sz_ * 0.035), (1.0, sy * 0.045, -0.705 + sz_ * 0.035)) for sy in (-1, 1) for sz_ in (-1, 1)]), 'z', 296.0), CADMIUM)
	ex_top = V (P (0.325, 296.0, -0.6575))
	lead = [ig0 + igd * 0.143, ig0 + igd * 0.19, V (P (0.40, 281.0, -0.57)), V (P (0.37, 293.0, -0.61)), ex_top + V ((0, 0, 0.03)), ex_top]
	part.add (line (lead, 0.0075, bend=0.04), AMBER, 'engine_lines', smooth=60, detail=True)
	part.add (pl.join (nut (ig0 + igd * 0.150, igd, 0.013, 0.02), nut (ex_top + V ((0, 0, 0.008)), (0, 0, 1), 0.013, 0.02)), MACH, 'engine_lines', detail=True, lod=False)

	# the valve pack (azimuth 320): a block of solenoid valves on the flange, a small line to each main valve's actuator and
	# a purge line into the dome
	vp = V (P (0.31, 320.0, -0.652))
	part.add (box_at (0.065, 0.11, 0.055, 0.31, 320.0, -0.652), MACH, 'engine_lines', bevel=0.004, detail=True)
	sol = [pl.along (pl.lathe ([(0.016, 0.0), (0.016, 0.05), (0.011, 0.055), (0.011, 0.065), (0.0, 0.065)], 8, dens=0.6), V (P (0.31, 320.0, -0.6245)) + V (P (1.0, 50.0, 0.0)) * (k * 0.034), V (P (0.31, 320.0, 0.0)) + V (P (1.0, 50.0, 0.0)) * (k * 0.034)) for k in (-1, 0, 1)]
	part.add (pl.join (*sol), BLACK, 'engine_lines', smooth=40, detail=True, lod=False)
	high (pl.rot (pl.join (*[pl.along (pl.bolt (0.005, 0.004), (0.3425, sy * 0.042, -0.652 + sz_ * 0.016), (1.0, sy * 0.042, -0.652 + sz_ * 0.016)) for sy in (-1, 1) for sz_ in (-1, 1)]), 'z', 320.0), CADMIUM)
	small, nuts = [], []
	l1 = [vp + V (P (0.034, 320.0, -0.015)), V (P (0.40, 328.0, -0.675)), V ((0.56, -0.20, -0.74)), mfv_top + V ((0, -0.03, 0.03)), mfv_top + V ((0, -0.004, 0))]
	small.append (line (l1, 0.005, bend=0.04))
	nuts += [nut (l1[0], P (1.0, 320.0, 0.0), 0.009, 0.014), nut (l1[-1] + V ((0, -0.006, 0)), (0, 1, 0), 0.009, 0.014)]
	l2 = [vp + V (P (0.0, 320.0, -0.0275)) + V (P (1.0, 230.0, 0.0)) * 0.03, V (P (0.270, 314.0, -0.700))] + [V (P (0.262, a, -0.700)) for a in (300, 280, 260, 240, 222)] + [mov_top + V ((0.03, -0.03, -0.01)), mov_top + V ((0, -0.004, 0))]
	small.append (line (l2, 0.005, bend=0.03))
	nuts += [nut (l2[-1] + V ((0, -0.006, 0)), (0, 1, 0), 0.009, 0.014)]
	l3 = [vp + V (P (-0.0325, 320.0, 0.01)), V (P (0.262, 322.0, -0.61)), V (P (0.19, 326.0, -0.575)), V (P (0.165, 327.0, -0.568))]
	small.append (line (l3, 0.005, bend=0.03))
	nuts += [nut (l3[-1], unit (l3[-1] - l3[-2]), 0.009, 0.014)]

	# chilldown bleeds: a line up from each pump, a hose across the gimbal to a fitting on the ring frame
	hoses, nuts_b, nuts_r = [], [], []
	for (x0, y0, z0), az, col in (((XH + 0.07, -0.118, -0.70), 338.0, nuts_b), ((XO - 0.055, -0.078, -0.775), 203.0, nuts_r)):
		top = V (P (R - 0.105, az, -0.166))
		mid = V (P (0.60 if x0 > 0 else 0.58, az, -0.50))
		small.append (line ([V ((x0, y0, z0)), V ((x0 * 1.06, y0 * 1.5, z0 + 0.04)), V ((x0 * 1.13, y0 * 1.9, -0.58)), mid], 0.008, bend=0.05))
		hoses.append (line ([mid, mid + (top - mid) * 0.45 + V ((0, 0, -0.06)), top + V ((0, 0, -0.10)), top], 0.011, bend=0.06))
		col += [nut (mid, unit (top - mid) + V ((0, 0, -0.3)), 0.014, 0.024), nut (top + V ((0, 0, -0.012)), (0, 0, 1), 0.014, 0.024)]
		nuts.append (nut (V ((x0, y0, z0)), V ((0.06 * x0, 0.5 * y0, 0.04)), 0.011, 0.016))
	part.add (pl.join (*hoses), RUBBER, 'flex_lines', smooth=60, detail=True)
	part.add (pl.join (*nuts_b), AN_BLUE, 'flex_lines', detail=True, lod=False)
	part.add (pl.join (*nuts_r), AN_RED, 'flex_lines', detail=True, lod=False)

	# lines down the tube wall on clamps at the hat bands: a pressure line from the manifold (azimuth 250) up to a
	# transducer on the injector flange, a drain from the collector (azimuth 285) down to a port at the manifold
	def wall_line (az, s0, s1, off, top=None, r=0.006):
		pts = ([top] if top is not None else []) + [V (P (r_out (s) + 0.014 + off, az, -s)) for s in TUBE_BANDS if s0 <= s <= s1]
		clamps = [clamp_block (p, V ((0, 0, -1)), r) for p in pts[(1 if top is not None else 0):]]
		return pts, pl.join (*clamps)
	p1_, c1 = wall_line (250.0, S_T0, 1.30, 0.012, top=V (P (0.268, 250.0, -0.70)))
	p1_.append (V (P (RM, 250.0, ZM + 0.036)))
	p2_, c2 = wall_line (285.0, S_T0, 1.30, 0.012, top=V (P (0.252, 285.0, -0.74)), r=0.007)
	p2_.append (V (P (RM + 0.01, 285.0, ZM + 0.05)))
	small += [line (p1_, 0.006, bend=0.04), line (p2_, 0.007, bend=0.04)]
	nuts += [nut (p1_[-1], (0, 0, 1), 0.010, 0.016), nut (p2_[-1], (0, 0, 1), 0.011, 0.018)]
	part.add (pl.join (c1, c2), MACH, 'engine_lines', detail=True, lod=False)
	part.add (pl.join (box_at (0.04, 0.05, 0.055, 0.275, 250.0, -0.672), pl.rod (P (0.275, 250.0, -0.645), P (0.275, 250.0, -0.615), 0.013, n=8)), BLACK, 'engine_lines', bevel=0.003, detail=True, lod=False)   # the transducer
	part.add (pl.join (*small), STEEL, 'engine_lines', smooth=60, detail=True)
	part.add (pl.join (*nuts), AN_BLUE, 'engine_lines', detail=True, lod=False)

	# the harness: a connector box on the ring frame (azimuth 270), down a strut to the thrust block, a slack loop over the
	# gimbal, round the injector flange on clamps, with drops to the exciter, the valve pack, the pumps' sensors
	part.add (box_at (0.055, 0.18, 0.10, R - 0.118, 270.0, -0.105), PAINT, 'frame', bevel=0.005)
	high (pl.rot (pl.join (*[pl.along (pl.lathe ([(0.019, 0), (0.019, 0.012), (0.014, 0.012), (0.014, 0.028)], 10), (R - 0.1455, sy * 0.05, -0.105), (0, sy * 0.05, -0.105)) for sy in (-1, 0, 1)]), 'z', 270.0), MACH)
	sA, sB = V (P (RL, 287.0, ZL)), V (P (RA_ + 0.012, 315.0, ZA)) - V (P (1.0, 45.0, 0.0)) * 0.05
	up = V ((0, 0, 0.046))
	h1 = [V (P (R - 0.150, 270.0, -0.105)), V (P (R - 0.21, 273.0, -0.12)), sA + (sB - sA) * 0.12 + up, sA + (sB - sA) * 0.5 + up, sA + (sB - sA) * 0.88 + up, V (P (0.27, 318.0, -0.285)), V (P (0.19, 300.0, -0.29))]
	part.add (line (h1, 0.012, bend=0.05), RUBBER, 'frame_lines', smooth=60, detail=True)
	cl = []
	for f in (0.2, 0.5, 0.8):
		q = sA + (sB - sA) * f
		cl.append (pl.along (pl.lathe ([(0.033, -0.009), (0.038, -0.009), (0.038, 0.009), (0.033, 0.009)], 12, dens=0.5), q, q + (sB - sA)))
		cl.append (pl.box (0.018, 0.018, 0.024, tuple (q + up * 0.82), dens=0.5))
	part.add (pl.join (*cl), MACH, 'frame_lines', detail=True, lod=False)
	h2 = [V (P (0.19, 300.0, -0.29)), V (P (0.25, 292.0, -0.36)), V (P (0.33, 286.0, -0.47)), V (P (0.31, 282.0, -0.585)), V (P (0.268, 280.0, -0.652))]
	part.add (line (h2, 0.012, bend=0.07), RUBBER, 'flex_lines', smooth=60, detail=True)
	hz = -0.652
	run_a = [V (P (0.268, a, hz)) for a in (280, 300, 320, 340, 0, 20, 40)]
	run_b = [V (P (0.268, a, hz)) for a in (280, 262, 244, 226)]
	har = [line (run_a, 0.011, bend=0.03), line (run_b, 0.011, bend=0.03)]
	har.append (line ([run_a[1], V (P (0.30, 298.0, -0.648)), ex_top + V (P (0.0, 0, 0.03)) + V (P (1.0, 26.0, 0.0)) * 0.03, ex_top + V (P (1.0, 26.0, 0.0)) * 0.03], 0.007, bend=0.03))       # to the exciter
	har.append (line ([run_a[2], V (P (0.29, 322.0, -0.60)), V (P (0.31, 320.0, -0.59)) + V (P (1.0, 50.0, 0.0)) * 0.034], 0.007, bend=0.03))                                            # to the valve pack
	har.append (line ([run_a[-1], V (P (0.30, 40.0, -0.70)), V ((XH - 0.115, 0.115, -0.76)), V ((XH - 0.085, 0.085, -0.765))], 0.007, bend=0.04))                                         # the hydrogen pump's speed pickup
	har.append (line ([run_b[-1], V (P (0.30, 215.0, -0.70)), V ((XO + 0.085, -0.12, -0.80)), V ((XO + 0.062, -0.088, -0.80))], 0.007, bend=0.04))                                        # the oxygen pump's
	part.add (pl.join (*har), RUBBER, 'engine_lines', smooth=60, detail=True)
	high (pl.join (*[pl.along (pl.box (0.030, 0.012, 0.026, (0.010, 0, 0)), P (0.255, a, hz), P (0.255, a, 0.0)) for a in (290, 330, 10, 253, 235)]), MACH)
	part.add (pl.join (nut (V ((XH - 0.092, 0.092, -0.764)), (1, -1, 0), 0.012, 0.03), nut (V ((XO + 0.066, -0.093, -0.80)), (-1, 1, 0), 0.012, 0.03)), MACH, 'engine_lines', detail=True, lod=False)

	# ------------------------------------------------------------------
	# bake-only detail, by surface
	for mat, bms in highs.items (): part.add_high (pl.join (*bms), mat, bevel=0.0015)
	pp.bake (part, KEY, ao_dist=0.3)

	# markings: stencils on the inlet ducts' wraps, a caution on the controller
	part.add (pl.move (pl.decal_cyl ('txt_lh2', 0.085, -0.20, 0.06, 0.0, lift=0.003), (XH, 0, 0)), pl.DECAL, 'frame_decals')
	part.add (pl.move (pl.decal_cyl ('txt_lox', 0.062, -0.21, 0.05, 180.0, lift=0.003), (XO, 0, 0)), pl.DECAL, 'frame_decals')
	part.add (pl.move (pl.decal_cyl ('arrow', 0.050, -1.10, 0.035, 0.0, lift=0.003), (0.625, 0, 0)), pl.DECAL, 'engine_decals')

	# ------------------------------------------------------------------
	# the node, the thruster, collision shapes
	part.node ('fwd', 'stack', (0, 0, 0), (0, 0, 1), D, up=(0, 1, 0))
	part.thruster ('main', (0, 0, ZE), (0, 0, -1))
	# hulls: every one convex with its corners on the drawn mesh. The frame's truss, struts, ducts, lines, hoses and the
	# actuators' motors are thin detail (their groups are flagged) and have none
	part.hull_lathe ([(R + 0.014, 0.0), (R + 0.014, -0.155)], 24)                                   # the ring frame (a disc)
	blk = [P (rr, 15.0 * i, zz) for rr, zz in ((0.115, -0.265), (0.16, -0.30), (0.16, -0.375), (0.135, -0.40)) for i in range (24)]
	for i in range (4):
		m = Matrix.Rotation (math.radians (45.0 + 90.0 * i), 3, 'Z')
		blk += [tuple (m @ V ((x, sy * y, ZA + sz_ * dz))) for x, y, dz in ((0.394, 0.08, 0.0325), (0.36, 0.0425, 0.0425)) for sy in (-1, 1) for sz_ in (-1, 1)]
	part.hull (blk)                                                                                 # the thrust block and its arms
	part.hull_lathe ([(0.125, -0.42), (0.155, -0.535), (0.26, -0.63), (0.26, -0.76), (r_out (S_T0) + 0.016, -S_T0)], 20)   # gimbal, dome, chamber
	part.hull_lathe ([(r_out (s) + 0.012, -s) for s in (S_T0, 1.10, 1.28)], 20)                    # the tube wall
	part.hull_lathe ([(r_out (1.28) + 0.012, -1.28), (RM + 0.040, ZM + 0.02), (RM + 0.040, -S_E0), (r_out (1.44) + 0.012, -1.44)], 24)   # the manifold and the joint
	part.hull_lathe ([(r_out (s) + 0.014, -s) for s in (1.44, 1.60, 1.80)] + [(r_out (-ZE) + 0.022, ZE)], 24)   # the extension
	pp.hull_rev (part, [(0.105, 0.61), (0.15, 0.655), (0.168, 0.70), (0.168, 0.86), (0.16, 0.935), (0.095, 1.03)], (XH, 0, 0), (XH, 0, -1), 14)   # the hydrogen turbopump
	pp.hull_rev (part, [(0.088, 0.645), (0.133, 0.745), (0.133, 0.875), (0.08, 0.95)], (XO, 0, 0), (XO, 0, -1), 12)                             # the oxygen turbopump
	pp.hull_cyl (part, (XH, 0, -0.024), (XH, 0, -0.61), 0.088)                                      # the inlet ducts
	pp.hull_cyl (part, (XO, 0, -0.024), (XO, 0, -0.645), 0.066)
	part.hull_box ((-0.290, 0.030, -0.680), (-0.228, 0.098, -0.627))                                 # the oxygen pump's discharge stub

	# the numbers
	mass, rule = pp.engine_mass (KEY)
	return {
		'family': E['family'], 'thrust': THRUST,
		'mass': mass, 'massRule': rule,
		'cg': [0, 0, -0.85], 'inertia': 'auto',
		'gimbal': {'range': GIMBAL, 'rate': 15},
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 8},
	}
