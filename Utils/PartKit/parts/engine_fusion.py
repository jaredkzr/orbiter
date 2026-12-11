# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Fusion engine (fictional): the kit's one fictional engine, a high-Isp
engine of the 200 kN class on a 0.9 m mounting flange. Two or three sit side
by side on a spaceplane's aft bulkhead: nothing reaches beyond 0.65 m from
the axis.

Nobody has built one. It is designed as the shops that build the kit's
chemical engines would build it, from kinds of hardware that exist:

- a machined mounting flange and a thrust structure of swaged tubes down to
  a thrust block and a cross-type gimbal bearing (as the kerosene engines');
- a propellant turbopump under the flange, its inlet from the mount plane
  through a gimbal bellows, a discharge duct and valve into the vessel's
  head (a nuclear thermal rocket's top end: pump above the pressure vessel);
- the reaction chamber: a pressure vessel with a domed, bolted head and a
  dark overwrapped barrel, inside a stack of four magnet coils in banded
  vacuum cases (two heavier mirror coils at the ends), clamped between
  spider arms by six tie rods, as solenoid magnet stacks are;
- current bus bars (copper) from two capacitor banks down both sides of the
  stack, a terminal box on every coil; a lagged cryogen line with bayonet
  tees to every coil from a supply bottle; a warm-gas line from the nozzle's
  jacket up to the pump's turbine; a harness with a junction box;
- a short regeneratively cooled throat and liner (the shared tube-wall
  material, heat tinted), and the magnetic nozzle: an open cage of three
  coil hoops on six struts with tension braces. The exit plane is the last
  hoop's lower face.

A baked hero part: the liner's tube wall and the vessel's barrel are shared
tiling materials; everything else is baked into the engine's quarter of the
sheet eng_small. An original design; nothing here glows.

Frame: the mount node is at the origin in the flange's upper face (z = 0),
the engine hangs below, the exit plane is z = -2.40. The pump is on +x.

Labels. Fixed with the ship: frame (flange, thrust block, the gimbal's
yoke, the inlet stub, the connector box), frame_truss, frame_lines,
frame_decals. Gimballed (everything below the gimbal bearing at (0, 0,
-0.33)): engine, engine_struts, engine_lines, engine_decals, cage (the
hoops), bell, bell_inner. Between the two: actuators, flex (the inlet's
bellows), flex_lines (the harness's slack loop). Thin detail without hulls
(flagged): frame_truss, frame_lines, engine_struts, engine_lines, flex_lines.
"""

import math
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd
import proplib as pp
from proplib import S, P, V, unit, flange, ring_band, torus, bead, bellows, path_frames, clamp_block, rounded, line, hull_rev, hull_cyl

KEY = 'engine_fusion'
E = pp.ENGINES[KEY]
FAM = kd.FAMILIES[E['family']]

TYPE = {
	'type': KEY, 'title': 'Fusion engine (fictional)', 'category': 'Engines', 'class': 'hero',
	'family': 'fusion', 'fictional': True,
	'makes': {'thruster': {'group': 'main', 'gimbal': E['gimbal'], 'plume': FAM['plume']}},
}

# what the construction, proportions and finish were taken from (public domain; linked, not copied)
REFS = [
	('A nuclear rocket engine (cold-flow) in its test stand: pressure vessel under its head, lines down the side, nozzle', 'https://commons.wikimedia.org/wiki/File:XECF_-_GPN-2002-000142.jpg'),
	('Gasdynamic mirror fusion propulsion experiment: a row of copper coils clamped on a frame', 'https://images.nasa.gov/details/9903344'),
	('A space magnet\'s banded vacuum case in its support structure', 'https://images.nasa.gov/details/KSC-2010-4532'),
	('A spherical torus fusion experiment from above: coil cases, clamps, copper bus bars, feed lines', 'https://commons.wikimedia.org/wiki/File:U.S._Department_of_Energy_-_Science_-_114_007_003_(9952318996).jpg'),
	('A mirror-machine magnet coil in its welded case', 'https://commons.wikimedia.org/wiki/File:TMX_Baseball_Coils.jpg'),
	('A large superconducting mirror magnet in its stainless case', 'https://commons.wikimedia.org/wiki/File:Photo_of_the_Week-_The_Mirror_Fusion_Test_Facility_(9324124112).jpg'),
	('A nozzle for a nuclear rocket engine being made: regeneratively cooled wall, manifold, bands', 'https://images.nasa.gov/details/GRC-1964-C-69680'),
	('A travelling magnetic wave plasma engine: coil hoops about a tube, leads', 'https://images.nasa.gov/details/GRC-1964-C-68254'),
	('A Hall thruster on its mount: magnet poles, harness', 'https://images.nasa.gov/details/GRC-2017-C-01056'),
]

def sizes ():
	return [{'id': '09', 'title': '0.9 m mount', 'length': E['length']}]

ZE = -E['length']       # the exit plane
ZG = -0.33              # the gimbal's centre
RF0, RF1 = 0.35, 0.45   # the mounting flange (an annulus)
XP = 0.265              # the turbopump's axis (x; y = 0)
RS = 0.30               # the vessel's barrel
N = 48

# the coils: (centre s = -z, outer radius, half height); the end ones are the mirror coils
COILS = [(0.665, 0.52, 0.075), (0.870, 0.47, 0.060), (1.050, 0.47, 0.060), (1.255, 0.52, 0.075)]
R_TIE = 0.548           # the tie rods (azimuths 0, 60, ...)
S_TOP, S_BOT = 0.545, 1.37      # the spider arms' planes
AZ_BUS = (90.0, 270.0)
AZ_CRYO, AZ_GAS, AZ_HARN, AZ_SENSE = 150.0, 30.0, 210.0, 330.0

# the throat and liner (s = -z): the chamber's wall inside the barrel, a convergent, the throat, a short bell
BELL = pp.Bell (1.10, 1.385, 1.56, 1.90, 0.245, 0.13, 0.30, wall=0.012, ra=0.05, tn=34.0, te=14.0)
NB = 48
# the cage: struts from the aft ring's lugs to the exit hoop, on a cone; the hoops inside them
S_C0, R_C0, S_C1, R_C1 = 1.385, 0.375, 2.345, 0.615
def r_strut (s): return R_C0 + (R_C1 - R_C0) * (s - S_C0) / (S_C1 - S_C0)
HOOPS = [(1.72, 0.10, 0.045), (2.04, 0.10, 0.045), (2.365, 0.095, 0.035)]     # (centre s, radial width, half height)
AZ_STRUT = [30.0 + 60.0 * i for i in range (6)]

# shared (tiling) skins
LINER = [
	pl.shared ('kit_nozzle', (0.62, 0.74, 1.0), 'bell_throat'),      # heat-blued
	pl.shared ('kit_nozzle', (1.0, 0.93, 0.76), 'bell_mid'),         # straw
]
LINER_IN = pl.shared ('kit_nozzle', (0.50, 0.47, 0.46), 'bell_inside')
BARREL = pl.shared ('kit_composite', (1.15, 1.15, 1.2), 'barrel')

# the baked surfaces (metalness by hand, as the large engine: a full metal in the shade goes black in the game)
PAINT = pl.zone ('base_paint', S (0.74, 0.76, 0.74), 'frame_paint')
MACH = pl.zone ('base_metal', (0.92, 0.93, 0.95), 'machined', metal=0.6)
CASE = pl.zone ('base_metal', (0.90, 0.92, 0.96), 'coil_case', rough=0.10, metal=0.5)
CAST = pl.zone ('base_steel', (1.95, 1.96, 2.0), 'cast', rough=0.12, metal=0.25)
DOME = pl.zone ('base_steel', (1.70, 1.72, 1.78), 'dome', rough=0.05, metal=0.3)
STEEL = pl.zone ('base_metal', (0.88, 0.88, 0.90), 'stainless', metal=0.65)
JACKET = pl.zone ('base_steel', (1.35, 1.34, 1.40), 'jacket', metal=0.4)
HOT = pl.zone ('base_steel', (1.55, 1.50, 1.50), 'throat_jacket', metal=0.45, grad=(-1.40, -1.56, (1.02, 1.10, 1.55)))
BAND = pl.zone ('base_metal', (0.86, 0.85, 0.80), 'band', metal=0.6)
WALL = pl.zone ('base_steel', (0.95, 0.80, 0.70), 'first_wall', rough=0.1, metal=0.4, grad=(-1.10, -1.56, (0.62, 0.66, 0.95)))
COPPER = pl.zone ('base_metal', S (0.86, 0.50, 0.29), 'copper', rough=0.05, metal=0.6)
CLOTH = pl.zone ('base_cloth', (1.0, 0.99, 0.96), 'lagging')
CERAMIC = pl.zone ('base_paint', S (0.93, 0.92, 0.88), 'ceramic', rough=-0.2)
CAN = pl.zone ('base_paint', S (0.40, 0.46, 0.52), 'capacitor')
RUBBER = pl.zone ('base_rubber', (1, 1, 1), 'rubber')
BLACK = pl.zone ('base_paint', S (0.10, 0.10, 0.11), 'black')
CHROME = pl.zone ('base_metal', (1.0, 1.0, 1.0), 'chrome', metal=0.9)
AN_BLUE = pl.zone ('base_metal', S (0.16, 0.30, 0.72), 'an_blue', metal=0.5)
AN_RED = pl.zone ('base_metal', S (0.75, 0.13, 0.10), 'an_red', metal=0.5)
CADMIUM = pl.zone ('base_metal', S (0.88, 0.78, 0.48), 'cadmium', metal=0.5)


def radial (bm, az): return pl.rot (bm, 'z', az)

def rbox (r0, r1, w, h, az, z, t=0.0, dens=1.0):
	"""a box lying along a radius: from r0 to r1, w wide (tangential), h high, at azimuth az and height z, moved t sideways"""
	return radial (pl.box (r1 - r0, w, h, ((r0 + r1) / 2, t, z), dens=dens), az)

def case_section (r0, r1, z0, z1, c=0.025, closed=True):
	"""a coil case's section (chamfered corners), in lathe's order for an outer surface; closed: with its bore"""
	p = [(r0 + (c if closed else 0.0), z0), (r1 - c, z0), (r1, z0 + c), (r1, z1 - c), (r1 - c, z1), (r0 + (c if closed else 0.0), z1)]
	if closed: p += [(r0, z1 - c), (r0, z0 + c), (r0 + c, z0)]
	return p

def bolt_at (p, d, r=0.008, h=0.006):
	return pl.along (pl.bolt (r, h), V (p), V (p) + unit (d))


def build (part, sz, look):
	highs = {}
	def high (bm, mat): highs.setdefault (mat, []).append (bm)
	B = BELL

	# ------------------------------------------------------------------
	# the mounting flange (its upper face is the mount plane), the thrust structure, the gimbal bearing
	fl = [(RF0, -0.035), (RF1, -0.035), (RF1, -0.004), (RF1 - 0.004, 0.0), (RF0 + 0.004, 0.0), (RF0, -0.004), (RF0, -0.035)]
	part.add (pl.lathe (fl, N, sectors=2), MACH, 'frame', smooth=30, bevel=0.002)
	rb = (RF0 + RF1) / 2 + 0.012
	high (pl.bolts_on_circle (rb, 24, -0.035, r=0.011, h=0.009, down=True, a0=7.5), CADMIUM)        # the mounting bolts' nuts
	high (pl.lathe ([(RF0 + 0.012, -0.035), (RF0 + 0.030, -0.035), (RF0 + 0.026, -0.039), (RF0 + 0.016, -0.039)], N), MACH)   # a stiffening land under the flange
	high (pl.bolts_on_circle (rb, 24, 0.0, r=0.011, h=0.004, a0=7.5), CADMIUM)

	# the thrust block: a machined hub with four clevis arms; a bipod of swaged tubes from each to lugs under the flange
	hub = pl.lathe ([(0.0, -0.275), (0.09, -0.275), (0.115, -0.25), (0.115, -0.195), (0.085, -0.165), (0.0, -0.165)], 20)
	part.add (hub, MACH, 'frame', bevel=0.004)
	high (pl.bolts_on_circle (0.055, 6, -0.165, r=0.009, h=0.007), CADMIUM)
	high (ring_band (0.115, -0.24, -0.205, 20, 0.003), MACH)
	ZA = -0.222
	def arm (i, a): return pl.join (pl.box (0.10, 0.060, 0.050, (0.145, 0, ZA)), pl.box (0.030, 0.100, 0.040, (0.185, 0, ZA)))
	part.add (pl.ring_of (4, arm, a0=45.0), MACH, 'frame_truss', bevel=0.004, detail=True)
	struts, lugs, lug_hi, strut_hi = [], [], [], []
	for i in range (4):
		A = 45.0 + 90.0 * i
		for sg in (-1, 1):
			az = A + sg * 20.0
			t = V (P (1.0, A + 90.0, 0.0)) * (sg * 0.036)
			p0 = V (P (0.195, A, ZA)) + t
			p1 = V (P (0.397, az, -0.068))
			L = (p1 - p0).length
			prof = [(0.011, 0.0), (0.011, 0.035), (0.019, 0.075), (0.019, L - 0.075), (0.011, L - 0.035), (0.011, L)]
			struts.append (pl.along (pl.lathe (prof, 10, caps=(True, True), dens=0.8), p0, p1))
			for zz in (0.075, L - 0.075): strut_hi.append (pl.along (bead (0.019, zz, 10, 0.0025), p0, p1))
			lug = pl.join (pl.box (0.070, 0.064, 0.016, (0.398, 0, -0.043)), pl.box (0.036, 0.010, 0.044, (0.397, 0.019, -0.068)), pl.box (0.036, 0.010, 0.044, (0.397, -0.019, -0.068)))
			lugs.append (radial (lug, az))
			lh = [bolt_at ((0.398 + sx * 0.024, sy * 0.022, -0.051), (0, 0, -1), 0.006, 0.005) for sx in (-1, 1) for sy in (-1, 1)]
			lh += [bolt_at ((0.397, sy * 0.024, -0.070), (0, sy, 0), 0.009, 0.006) for sy in (-1, 1)]
			lug_hi.append (radial (pl.join (*lh), az))
	part.add (pl.join (*struts), PAINT, 'frame_truss', bevel=0.002, detail=True)
	part.add (pl.join (*lugs), MACH, 'frame_truss', bevel=0.003, detail=True)
	high (pl.join (*strut_hi), PAINT)
	high (pl.join (*lug_hi), CADMIUM)

	# the gimbal: the frame's yoke (ears on +-y), the cross, the engine's yoke (ears on +-x), the engine's top plate
	part.add (pl.join (pl.box (0.10, 0.026, 0.115, (0, 0.068, -0.318)), pl.box (0.10, 0.026, 0.115, (0, -0.068, -0.318))), MACH, 'frame', bevel=0.004)
	part.add (pl.rod ((0, -0.092, ZG), (0, 0.092, ZG), 0.024, n=12), CHROME, 'frame', bevel=0.002)
	for sy in (-1, 1): high (pl.along (pl.lathe ([(0.036, 0), (0.036, 0.005), (0.024, 0.005)], 12), (0, sy * 0.081, ZG), (0, sy, ZG)), CADMIUM)
	part.add (pl.box (0.085, 0.085, 0.075, (0, 0, ZG)), JACKET, 'engine', bevel=0.006)
	part.add (pl.rod ((-0.092, 0, ZG), (0.092, 0, ZG), 0.024, n=12), CHROME, 'engine', bevel=0.002)
	for sx in (-1, 1): high (pl.along (pl.lathe ([(0.036, 0), (0.036, 0.005), (0.024, 0.005)], 12), (sx * 0.081, 0, ZG), (sx, 0, ZG)), CADMIUM)
	part.add (pl.join (pl.box (0.026, 0.10, 0.11, (0.068, 0, -0.345)), pl.box (0.026, 0.10, 0.11, (-0.068, 0, -0.345))), MACH, 'engine', bevel=0.004)
	part.add (pl.lathe ([(0.0, -0.412), (0.135, -0.412), (0.135, -0.395), (0.0, -0.395)], 24), MACH, 'engine', bevel=0.003)
	high (pl.bolts_on_circle (0.112, 12, -0.395, r=0.008, h=0.007), CADMIUM)

	# ------------------------------------------------------------------
	# the vessel: a domed head bolted to the barrel's flange; the barrel (overwrapped, dark) inside the coils
	dome = [(0.31, -0.565), (0.31, -0.52)] + [(0.13 + 0.18 * math.cos (math.radians (t)), -0.52 + 0.11 * math.sin (math.radians (t))) for t in (15, 30, 45, 60, 75, 90)] + [(0.10, -0.41)]
	part.add (pl.lathe (dome, N, sectors=2), DOME, 'engine', smooth=50)
	def dome_rib (i, a):
		pts = [(0.13 + 0.18 * math.cos (math.radians (t)), -0.52 + 0.11 * math.sin (math.radians (t))) for t in (6, 28, 50, 72)]
		return pl.join (*[pl.rod ((r0 + 0.002, 0, z0), (r1 + 0.002, 0, z1), 0.006, n=4, caps=False) for (r0, z0), (r1, z1) in zip (pts[:-1], pts[1:])])
	high (pl.ring_of (12, dome_rib, a0=15.0), DOME)
	vf = [(0.30, -0.585), (0.348, -0.585), (0.348, -0.560), (0.340, -0.557), (0.340, -0.549), (0.348, -0.546), (0.348, -0.520), (0.309, -0.520)]
	part.add (pl.lathe (vf, N, sectors=2), MACH, 'engine', smooth=30, bevel=0.003)
	part.add (pl.bolts_on_circle (0.330, 36, -0.520, r=0.0075, h=0.010), CADMIUM, 'engine', lod=False)
	high (pl.bolts_on_circle (0.330, 36, -0.585, r=0.0075, h=0.008, down=True), CADMIUM)
	part.add (pl.lathe ([(RS, -(S_BOT - 0.01)), (RS, -0.58)], N, tiles=pl.tiles_about (RS)), BARREL, 'engine', smooth=60)

	# ------------------------------------------------------------------
	# the coil stack: four magnet coils in banded vacuum cases; spider arms above and below; six tie rods; saddles
	R0 = RS - 0.002
	for k, (sc, r1, hh) in enumerate (COILS):
		part.add (pl.lathe (case_section (R0, r1, -sc - hh, -sc + hh, closed=False), N, sectors=2), CASE, 'engine', smooth=40, bevel=0.004)
		# the case's lid bolts, band ribs and seam welds (baked)
		h = [pl.bolts_on_circle (r1 - 0.045, 48, -sc + hh, r=0.006, h=0.005), pl.bolts_on_circle (r1 - 0.045, 48, -sc - hh, r=0.006, h=0.005, down=True),
			pl.bolts_on_circle (R0 + 0.035, 36, -sc + hh, r=0.006, h=0.005, a0=5.0), pl.bolts_on_circle (R0 + 0.035, 36, -sc - hh, r=0.006, h=0.005, down=True, a0=5.0)]
		high (pl.join (*h), CADMIUM)
		h = [bead (r1 - 0.0125, -sc + hh - 0.0125, N, 0.003), bead (r1 - 0.0125, -sc - hh + 0.0125, N, 0.003)]
		nb_ = 3 if hh > 0.07 else 2
		for j in range (nb_):
			zc = -sc + (j - (nb_ - 1) / 2) * 0.034
			h.append (ring_band (r1, zc - 0.009, zc + 0.009, N, 0.004))
		# a raised lid land on each flat face
		for sg in (-1, 1):
			zf = -sc + sg * hh
			pr = [(R0 + 0.06, zf), (R0 + 0.064, zf + sg * 0.003), (r1 - 0.068, zf + sg * 0.003), (r1 - 0.064, zf)]
			h.append (pl.lathe (pr if sg < 0 else pr[::-1], N))
		high (pl.join (*h), CASE)
	# spider arms from the vessel's flange and from the aft ring out to the tie rods
	arms, arm_hi, rods, nuts, saddles = [], [], [], [], []
	for i in range (6):
		az = 60.0 * i
		arms.append (rbox (0.343, R_TIE + 0.022, 0.044, 0.030, az, -S_TOP))
		arms.append (rbox (0.355, R_TIE + 0.022, 0.044, 0.030, az, -S_BOT))
		for s_ in (S_TOP, S_BOT):
			arm_hi.append (radial (pl.join (pl.box (0.14, 0.004, 0.018, (0.44, 0.023, -s_)), pl.box (0.14, 0.004, 0.018, (0.44, -0.023, -s_)),
				bolt_at ((0.366, 0.012, -s_ + 0.015), (0, 0, 1), 0.006, 0.005), bolt_at ((0.366, -0.012, -s_ + 0.015), (0, 0, 1), 0.006, 0.005)), az))
		rods.append (pl.rod (P (R_TIE, az, -S_BOT - 0.034), P (R_TIE, az, -S_TOP + 0.034), 0.0105, n=8, dens=0.7))
		for zz, d in ((-S_TOP + 0.015, 1), (-S_BOT - 0.015, -1)):
			nuts.append (pl.along (pl.lathe ([(0.019, 0.0), (0.019, 0.014)], 6, caps=(True, True), dens=0.7), P (R_TIE, az, zz), P (R_TIE, az, zz + d)))
		for sc, r1, hh in COILS:
			# a saddle between the case and the rod: a block on the case, a cap over the rod
			saddles.append (rbox (r1 - 0.004, R_TIE + 0.016, 0.040, 0.050, az, -sc, dens=0.7))
			arm_hi.append (radial (pl.join (*[bolt_at ((R_TIE + 0.016, sy * 0.013, -sc + sz_ * 0.015), (1, 0, 0), 0.005, 0.004) for sy in (-1, 1) for sz_ in (-1, 1)]), az))
	part.add (pl.join (*arms), MACH, 'engine_struts', bevel=0.004, detail=True)
	part.add (pl.join (*rods), STEEL, 'engine_struts', smooth=60, detail=True)
	part.add (pl.join (*nuts), CADMIUM, 'engine_struts', detail=True, lod=False)
	part.add (pl.join (*saddles), MACH, 'engine_struts', bevel=0.003, detail=True)
	high (pl.join (*arm_hi), CADMIUM)
	# the aft ring: the barrel's lower flange, with the cage struts' lugs
	ar = [(0.20, -1.400), (0.362, -1.400), (0.362, -1.385), (0.352, -1.380), (0.352, -1.360), (0.362, -1.355), (0.362, -1.340), (RS - 0.002, -1.340)]
	part.add (pl.lathe (ar, N, sectors=2), MACH, 'engine', smooth=30, bevel=0.003)
	high (pl.join (pl.bolts_on_circle (0.340, 36, -1.340, r=0.007, h=0.007, a0=5.0), pl.bolts_on_circle (0.335, 36, -1.400, r=0.007, h=0.007, down=True, a0=5.0)), CADMIUM)

	# ------------------------------------------------------------------
	# the throat's jacket and coolant manifold; the liner (tube wall, heat tinted) with its bands and exit manifold
	conv = [(B.r_out (s) + 0.010, -s) for s in (1.56, 1.52, 1.48, 1.44, 1.40)]
	part.add (pl.lathe (conv, N, sectors=2), HOT, 'engine', smooth=50)
	for s in (1.44, 1.50): high (ring_band (B.r_out (s) + 0.010, -s - 0.012, -s + 0.012, N, 0.004), HOT)
	def conv_rib (i, a): return pl.join (*[pl.rod ((B.r_out (s0) + 0.011, 0, -s0), (B.r_out (s1) + 0.011, 0, -s1), 0.005, n=4, caps=False) for s0, s1 in ((1.555, 1.51), (1.51, 1.45), (1.45, 1.402))])
	high (pl.ring_of (24, conv_rib, a0=7.5), HOT)
	RM = B.r_out (1.43) + 0.052
	part.add (torus (RM, 0.034, n=N, m=8, z=-1.435), STEEL, 'engine', smooth=60)
	for a in range (0, 360, 60): high (radial (pl.along (bead (0.034, 0.0, 10, 0.003), (RM, 0, -1.435), (RM, 1, -1.435)), a + 12.0), STEEL)
	# the liner: outside in two heat-tinted pieces, the inside dark
	sts = sorted ([s for s in B.stations (8, 3) if s >= 1.56 - 1e-9] + [1.72], reverse=True)       # from the exit up
	arcs, acc, prev = {}, 0.0, None
	for s in sts:
		if prev is not None: acc += math.hypot (B.r_out (s) - B.r_out (prev), s - prev)
		arcs[s] = acc; prev = s
	for k, (a, b) in enumerate (((1.72, B.s_ex), (B.s_th, 1.72))):
		seg = [s for s in sts if a - 1e-9 <= s <= b + 1e-9]
		part.add (pl.lathe ([(B.r_out (s), -s) for s in seg], NB, tiles=0.5, v0=arcs[seg[0]] / pl.T), LINER[1 - k], 'bell', smooth=60)   # (half a tile about: 64 tubes)
	ins = sorted (set (sts))
	part.add (pl.lathe ([(B.r_in (s), -s) for s in ins], NB, tiles=0.5, v0=ins[0] / pl.T), LINER_IN, 'bell_inner', smooth=60)
	for s in (1.60, 1.66, 1.78):
		w, h = 0.030, 0.010
		prof = [(B.r_out (s + w / 2) - 0.001, -(s + w / 2)), (B.r_out (s + w / 2 - 0.007) + h, -(s + w / 2 - 0.007)), (B.r_out (s - w / 2 + 0.007) + h, -(s - w / 2 + 0.007)), (B.r_out (s - w / 2) - 0.001, -(s - w / 2))]
		part.add (pl.lathe (prof, NB, dens=0.8), BAND, 'engine', smooth=50, bevel=0.003)
		high (radial (pl.box (0.020, 0.06, w * 0.8, (B.r_out (s) + h + 0.006, 0, -s)), 75.0 + 110.0 * s), BAND)
	se = B.s_ex
	rim = [(B.r_in (se), -se), (B.r_out (se) + 0.022, -se), (B.r_out (se) + 0.026, -se + 0.010), (B.r_out (se - 0.035) + 0.026, -se + 0.035), (B.r_out (se - 0.045) + 0.010, -se + 0.048), (B.r_out (se - 0.05) - 0.001, -se + 0.052)]
	part.add (pl.lathe (rim, NB, sectors=2), BAND, 'engine', smooth=50, bevel=0.003)
	# the chamber's wall seen up the nozzle: the convergent, the first wall, its end
	cw = [(B.r_in (s), -s) for s in (1.10, 1.25, 1.385, 1.43, 1.475, 1.52, 1.56)]
	part.add (pl.lathe (cw, NB, dens=0.5), WALL, 'engine', smooth=60, lod=False)
	part.add (pl.lathe ([(0.0, -1.10), (B.r_ch + 0.002, -1.10)], 24, dens=0.4), WALL, 'engine', lod=False)
	for rr in (0.06, 0.12, 0.18): high (pl.lathe ([(rr - 0.012, -1.10), (rr - 0.008, -1.104), (rr + 0.008, -1.104), (rr + 0.012, -1.10)], 24), WALL)
	for s in (1.17, 1.30): high (pl.lathe ([(B.r_ch + 0.001, -s - 0.02), (B.r_ch - 0.004, -s - 0.016), (B.r_ch - 0.004, -s + 0.016), (B.r_ch + 0.001, -s + 0.02)][::-1], 24), WALL)

	# ------------------------------------------------------------------
	# the magnetic nozzle: three coil hoops in an open cage of six struts with tension braces
	hoop_r = []
	for k, (sc, w, hh) in enumerate (HOOPS):
		r1 = (r_strut (sc) - 0.020) if k < 2 else 0.595
		r0 = r1 - w
		hoop_r.append ((r0, r1))
		z0 = -sc - hh if k < 2 else ZE
		z1 = z0 + 2 * hh
		part.add (pl.lathe (case_section (r0, r1, z0, z1, c=0.018), N, sectors=2, dens=0.9), CASE, 'cage', smooth=40, bevel=0.004)
		h = [ring_band (r1, (z0 + z1) / 2 - 0.010, (z0 + z1) / 2 + 0.010, N, 0.004), bead (r1 - 0.009, z1 - 0.009, N, 0.003), bead (r1 - 0.009, z0 + 0.009, N, 0.003),
			bead (r0 + 0.009, z1 - 0.009, N, 0.003)]
		high (pl.join (*h), CASE)
		high (pl.join (pl.bolts_on_circle ((r0 + r1) / 2, 48, z1, r=0.0055, h=0.0045), pl.bolts_on_circle ((r0 + r1) / 2, 48, z0, r=0.0055, h=0.0045, down=True)), CADMIUM)
	cst, clugs, cl_hi, braces, cclamps = [], [], [], [], []
	for az in AZ_STRUT:
		p0, p1 = V (P (R_C0, az, -S_C0 - 0.012)), V (P (R_C1, az, -S_C1 - 0.012))
		L = (p1 - p0).length
		prof = [(0.010, 0.0), (0.010, 0.03), (0.017, 0.07), (0.017, L - 0.05), (0.012, L - 0.02), (0.012, L)]
		cst.append (pl.along (pl.lathe (prof, 8, caps=(True, True), dens=0.8), p0, p1))
		clugs.append (radial (pl.join (pl.box (0.050, 0.012, 0.050, (0.372, 0.018, -1.392)), pl.box (0.050, 0.012, 0.050, (0.372, -0.018, -1.392))), az))
		cl_hi.append (radial (pl.join (*[bolt_at ((0.376, sy * 0.024, -1.397), (0, sy, 0), 0.008, 0.006) for sy in (-1, 1)]), az))
		for k, (sc, w, hh) in enumerate (HOOPS):
			r1 = hoop_r[k][1]
			zc = -sc if k < 2 else ZE + hh
			rs = r_strut (-zc)
			cclamps.append (rbox (r1 - 0.004, rs + 0.022, 0.050, 0.044, az, zc, dens=0.7))
			cl_hi.append (radial (pl.join (*[bolt_at ((rs + 0.022, sy * 0.016, zc + sz_ * 0.013), (1, 0, 0), 0.005, 0.004) for sy in (-1, 1) for sz_ in (-1, 1)]), az))
	# tension braces in the upper bay (aft ring to the first hoop): crossed rods between neighbouring struts
	sb0, sb1 = S_C0 + 0.045, HOOPS[0][0] - 0.05
	for i, az in enumerate (AZ_STRUT):
		a2 = az + 60.0
		for (sa, sb), off in (((sb0, sb1), 0.004), ((sb1, sb0), -0.004)):
			braces.append (pl.rod (P (r_strut (sa) + off, az, -sa), P (r_strut (sb) + off, a2, -sb), 0.0055, n=5, dens=0.6))
	part.add (pl.join (*cst), PAINT, 'engine_struts', bevel=0.002, detail=True)
	part.add (pl.join (*clugs), MACH, 'engine_struts', bevel=0.003, detail=True)
	part.add (pl.join (*cclamps), MACH, 'engine_struts', bevel=0.003, detail=True)
	part.add (pl.join (*braces), STEEL, 'engine_struts', detail=True, lod=False)
	high (pl.join (*cl_hi), CADMIUM)

	# ------------------------------------------------------------------
	# the turbopump under the flange (axis parallel to the engine's, at x = XP): inlet, pump volute, turbine
	def volute (zc, hz, r0, r1): return [(r0 + (r1 - r0) * math.sin (math.radians (t)), zc - hz * math.cos (math.radians (t))) for t in range (0, 181, 30)]
	vol = volute (-0.245, 0.05, 0.075, 0.118)
	pump = [(0.0, -0.405), (0.05, -0.405), (0.075, -0.39), (0.075, -0.33), (0.092, -0.33), (0.092, -0.315), (0.07, -0.315), (0.07, -0.295)] + vol + [(0.062, -0.19), (0.062, -0.176), (0.088, -0.176), (0.088, -0.160), (0.05, -0.160)]
	part.add (pl.move (pl.lathe (pump, 28, sectors=2), (XP, 0, 0)), CAST, 'engine', smooth=50, bevel=0.003)
	ph = [pl.bolts_on_circle (0.083, 14, -0.315, r=0.006, h=0.006), pl.bolts_on_circle (0.083, 14, -0.33, r=0.006, h=0.006, down=True), pl.bolts_on_circle (0.076, 12, -0.176, r=0.006, h=0.006, down=True)]
	high (pl.move (pl.join (*ph), (XP, 0, 0)), CADMIUM)
	def vol_rib (i, a): return pl.join (*[pl.rod ((r0 + 0.002, 0, z0), (r1 + 0.002, 0, z1), 0.004, n=4, caps=False) for (r0, z0), (r1, z1) in zip (vol[:-1], vol[1:])])
	high (pl.move (pl.join (pl.ring_of (10, vol_rib, a0=18.0), ring_band (0.075, -0.375, -0.345, 20, 0.003)), (XP, 0, 0)), CAST)
	# the inlet from the mount plane: a stub and flange (fixed), a gimbal bellows, the pump's collar
	stub = pl.move (pl.lathe ([(0.052, -0.035), (0.052, 0.0)], 16), (XP, 0, 0))
	lo, hi = flange ((XP, 0, -0.012), (0, 0, 1), 0.050, 0.078, 0.018, 16, 10, br=0.005, bh=0.005, both=False)
	part.add (pl.join (stub, lo), STEEL, 'frame', bevel=0.002)
	high (hi, CADMIUM)
	part.add (pl.move (bellows (0.052, 0.125, 4, amp=0.011), (XP, 0, -0.160)), STEEL, 'flex', smooth=75)
	high (pl.move (pl.join (pl.bolts_on_circle (0.076, 12, -0.160, r=0.006, h=0.006), pl.lathe ([(0.088, -0.162), (0.091, -0.162), (0.091, -0.158), (0.088, -0.158)], 16)), (XP, 0, 0)), CADMIUM)
	# the pump's discharge: from the volute, through the main valve, into the head
	dis = [(XP, -0.105, -0.245), (XP + 0.005, -0.185, -0.245), (0.235, -0.205, -0.36), (0.19, -0.165, -0.468)]
	part.add (pl.tube (dis, 0.028, n=10, bend=0.05, caps=False), STEEL, 'engine', smooth=50)
	(pa, da), (pb, db) = path_frames (dis)
	lo, hi = flange (pa + da * 0.03, da, 0.026, 0.047, 0.016, 12, 8, br=0.0045, bh=0.004)
	part.add (lo, STEEL, 'engine', bevel=0.002); high (hi, CADMIUM)
	boss = pl.lathe ([(0.045, -0.012), (0.045, 0.02), (0.03, 0.035)], 12, caps=(False, False))
	part.add (pl.along (boss, pb + db * 0.02, pb - db), DOME, 'engine', bevel=0.003)
	vq = V (dis[1]) * 0.45 + V (dis[2]) * 0.55
	vd = unit (V (dis[2]) - V (dis[1]))
	body = pl.lathe ([(0.027, -0.05), (0.048, -0.05), (0.048, -0.042), (0.040, -0.038), (0.048, -0.015), (0.048, 0.015), (0.040, 0.038), (0.048, 0.042), (0.048, 0.05), (0.027, 0.05)], 12)
	part.add (pl.along (body, vq, vq + vd), CAST, 'engine', smooth=40, bevel=0.003)
	high (pl.along (pl.join (pl.bolts_on_circle (0.040, 8, 0.05, r=0.0045, h=0.004), pl.bolts_on_circle (0.040, 8, -0.05, r=0.0045, h=0.004, down=True)), vq, vq + vd), CADMIUM)
	vu = unit (V ((0.6, -0.8, 0.1)) - vd * V ((0.6, -0.8, 0.1)).dot (vd))
	act_v = pl.lathe ([(0.022, 0.04), (0.03, 0.05), (0.03, 0.06), (0.026, 0.06), (0.026, 0.13), (0.03, 0.13), (0.03, 0.14), (0.0, 0.14)], 10)
	part.add (pl.along (act_v, vq, vq + vu), BLACK, 'engine_lines', smooth=40, bevel=0.003, detail=True)
	valve_top = vq + vu * 0.14
	# the turbine's exhaust: straight down into the head
	part.add (pl.rod ((XP, 0, -0.405), (XP, 0, -0.455), 0.030, n=12, caps=False), STEEL, 'engine')
	lo, hi = flange ((XP, 0, -0.425), (0, 0, 1), 0.028, 0.050, 0.014, 12, 8, br=0.0045, bh=0.004)
	part.add (lo, STEEL, 'engine', bevel=0.002); high (hi, CADMIUM)
	# the pump's bracket to the engine's top plate
	part.add (pl.join (pl.rod ((XP - 0.07, 0.045, -0.36), (0.125, 0.045, -0.403), 0.010, n=6), pl.rod ((XP - 0.07, -0.045, -0.36), (0.125, -0.045, -0.403), 0.010, n=6)), MACH, 'engine_struts', detail=True)

	# the warm-gas line: from the throat's manifold up the stack (azimuth AZ_GAS) to the turbine
	gas = [P (RM + 0.02, AZ_GAS, -1.435), P (0.50, AZ_GAS, -1.435), P (0.582, AZ_GAS, -1.36), P (0.582, AZ_GAS, -0.56), P (0.46, AZ_GAS - 8.0, -0.44), (XP + 0.105, 0.075, -0.36), (XP + 0.066, 0.045, -0.36)]
	part.add (line (gas, 0.019, bend=0.07, n=8, segs=3), STEEL, 'engine_lines', smooth=60, detail=True)
	gn = []
	for q, d in ((V (gas[0]) + V (P (0.012, AZ_GAS, 0)), V (P (1, AZ_GAS, 0))), (V (gas[-1]) + V ((0.012, 0.009, 0)), V ((1, 0.75, 0)))):
		gn.append (pl.along (pl.lathe ([(0.027, -0.014), (0.027, 0.014)], 6, caps=(True, True), dens=0.7), q, q + d))
	part.add (pl.join (*gn), AN_RED, 'engine_lines', detail=True, lod=False)

	# ------------------------------------------------------------------
	# the cryogen supply for the coils: a bottle under the flange on -x, a lagged line down the stack (azimuth
	# AZ_CRYO) with a bayonet tee to every coil and hoop
	XB = -0.28
	bot = [(0.0, -0.415), (0.04, -0.410), (0.064, -0.390), (0.070, -0.362), (0.070, -0.205), (0.064, -0.177), (0.04, -0.157), (0.0, -0.152)]
	part.add (pl.move (pl.lathe (bot, 20), (XB, 0, 0)), CASE, 'engine', smooth=50)
	high (pl.move (pl.join (ring_band (0.070, -0.345, -0.325, 20, 0.004), ring_band (0.070, -0.245, -0.225, 20, 0.004), bead (0.066, -0.385, 20, 0.003), bead (0.066, -0.182, 20, 0.003)), (XB, 0, 0)), BAND)
	part.add (pl.join (rbox (0.125, 0.215, 0.030, 0.012, 180.0, -0.335), rbox (0.125, 0.215, 0.030, 0.012, 180.0, -0.235), pl.box (0.012, 0.05, 0.19, (-0.13, 0, -0.30))), MACH, 'engine_struts', bevel=0.002, detail=True)
	part.add (pl.move (pl.lathe ([(0.022, -0.152), (0.022, -0.135), (0.014, -0.130), (0.014, -0.115), (0.0, -0.115)], 8), (XB, 0, 0)), MACH, 'engine_lines', detail=True, lod=False)
	rc = 0.572
	cry = [(XB, 0, -0.412), (XB, 0, -0.455), P (0.40, 172.0, -0.50), P (rc, AZ_CRYO + 4.0, -0.55), P (rc, AZ_CRYO, -0.62), P (rc, AZ_CRYO, -1.42), P (r_strut (1.52) + 0.03, AZ_CRYO + 5.0, -1.52)]
	sc_end = HOOPS[2][0] - 0.02
	cry.append (P (r_strut (sc_end) + 0.03, AZ_CRYO + 3.5, -sc_end))
	part.add (line (cry, 0.018, bend=0.06, n=8, segs=3), CLOTH, 'engine_lines', smooth=60, detail=True)
	tees, tee_hi, bay = [], [], []
	for sc, r1, hh in COILS:
		tees.append (pl.rod (P (r1 - 0.003, AZ_CRYO, -sc), P (rc, AZ_CRYO, -sc), 0.012, n=6, dens=0.7))
		bay.append (pl.along (pl.lathe ([(0.022, 0.0), (0.022, 0.022), (0.017, 0.026)], 8, caps=(True, False), dens=0.7), P (r1 - 0.002, AZ_CRYO, -sc), P (1.0, AZ_CRYO, -sc)))
		bay.append (pl.along (pl.lathe ([(0.0245, -0.022), (0.0245, 0.022)], 8, caps=(True, True), dens=0.7), P (rc, AZ_CRYO, -sc), P (rc, AZ_CRYO, 0.0)))
	for k, (sc, w, hh) in enumerate (HOOPS):
		zc = -sc if k < 2 else ZE + hh
		a = AZ_CRYO + (5.0 if k == 0 else 4.0 if k == 1 else 3.5)
		q = V (P (r_strut (-zc) + 0.03, a, zc - (0.0 if k < 2 else 0.015)))
		tees.append (pl.rod (P (hoop_r[k][1] - 0.003, a - 2.5, zc), q, 0.010, n=6, dens=0.7))
		bay.append (pl.along (pl.lathe ([(0.019, 0.0), (0.019, 0.02)], 8, caps=(True, True), dens=0.7), P (hoop_r[k][1] - 0.002, a - 2.5, zc), V (P (hoop_r[k][1] + 1.0, a - 2.5, zc))))
	part.add (pl.join (*tees), STEEL, 'engine_lines', detail=True)
	part.add (pl.join (*bay), MACH, 'engine_lines', bevel=0.002, detail=True, lod=False)
	# the lagging's straps, baked
	for s in (0.76, 0.96, 1.15, 1.34): high (pl.along (ring_band (0.018, -0.008, 0.008, 8, 0.004), P (rc, AZ_CRYO, -s), P (rc, AZ_CRYO, 0.0)), MACH)

	# ------------------------------------------------------------------
	# pulsed power: a bank of three capacitors on each side under the flange; copper bus bars down both sides of
	# the stack, a terminal box on every coil; cables on to the hoops
	cans, tops, bush, shelf, bars, tbox, tb_hi, cables, glands = [], [], [], [], [], [], [], [], []
	RCAP = 0.292
	for az in AZ_BUS:
		for t in (-0.10, 0.0, 0.10):
			c = pl.lathe ([(0.0, -0.425), (0.044, -0.425), (0.044, -0.212), (0.040, -0.205), (0.0, -0.205)], 12, dens=0.8)
			cans.append (radial (pl.move (c, (RCAP, t, 0)), az))
			tops.append (radial (pl.move (pl.lathe ([(0.036, -0.205), (0.036, -0.200), (0.0, -0.200)], 12, dens=0.6), (RCAP, t, 0)), az))
			for dr in (-0.018, 0.018):
				b = pl.lathe ([(0.013, -0.200), (0.015, -0.192), (0.009, -0.188), (0.014, -0.182), (0.009, -0.176), (0.012, -0.170), (0.0, -0.170)], 6, dens=0.6)
				bush.append (radial (pl.move (b, (RCAP + dr, t, 0)), az))
			tb_hi.append (radial (pl.move (pl.join (ring_band (0.044, -0.39, -0.375, 12, 0.003), ring_band (0.044, -0.25, -0.235, 12, 0.003)), (RCAP, t, 0)), az))
		# the shelf the cans stand on, on two brackets from the head's flange
		shelf.append (radial (pl.join (pl.box (0.105, 0.31, 0.010, (RCAP, 0, -0.430)), pl.box (0.012, 0.31, 0.05, (RCAP + 0.05, 0, -0.41)),
			pl.box (0.010, 0.030, 0.095, (RCAP + 0.035, 0.12, -0.477)), pl.box (0.010, 0.030, 0.095, (RCAP + 0.035, -0.12, -0.477))), az))
		# two straps across the bushings, two bars: up from the straps, out over the first coil, down the stack
		rbar = COILS[0][1] + 0.024
		for sg, dr, zs in ((1, 0.018, -0.168), (-1, -0.018, -0.160)):
			t = sg * 0.032
			bars.append (radial (pl.box (0.022, 0.24, 0.006, (RCAP + dr, 0, zs)), az))
			bars.append (radial (pl.box (0.365 - (RCAP + dr) + 0.011, 0.030, 0.006, ((0.365 + RCAP + dr) / 2 + 0.0055, t, zs)), az))
			bars.append (radial (pl.box (0.007, 0.030, 0.50 + zs, (0.372, t, (zs - 0.50) / 2)), az))
			bars.append (radial (pl.box (rbar - 0.372 + 0.007, 0.030, 0.007, ((rbar + 0.372) / 2, t, -0.4985)), az))
			bars.append (radial (pl.box (0.007, 0.030, 1.325 - 0.495, (rbar, t, -(1.325 + 0.495) / 2)), az))
		for sc, r1, hh in COILS:
			tbox.append (rbox (r1 - 0.004, r1 + 0.020, 0.125, 0.085, az, -sc))
			for sg in (-1, 1):
				# the bar's lug onto the box (a jumper on the slimmer coils), with its bolts
				if r1 < rbar - 0.03: bars.append (radial (pl.box (rbar - r1 - 0.016, 0.026, 0.006, ((rbar + r1 + 0.016) / 2, sg * 0.032, -sc)), az))
				tb_hi.append (radial (pl.join (bolt_at ((rbar + 0.0035, sg * 0.032, -sc + 0.022), (1, 0, 0), 0.006, 0.005), bolt_at ((rbar + 0.0035, sg * 0.032, -sc - 0.022), (1, 0, 0), 0.006, 0.005)), az))
			tb_hi.append (radial (pl.join (*[bolt_at ((r1 + 0.020, sy * 0.054, -sc + sz_ * 0.034), (1, 0, 0), 0.004, 0.003) for sy in (-1, 1) for sz_ in (-1, 1)]), az))
		# cables from the bars' ends down a cage strut to a terminal box on every hoop
		for sg in (-1, 1):
			pts = [V (P (rbar, az, -1.30)) + V (P (sg * 0.032, az + 90.0, 0)), V (P (rbar, az, -1.40)) + V (P (sg * 0.032, az + 90.0, 0))]
			for s in (1.50, 1.70, 2.02, 2.33): pts.append (V (P (r_strut (s) + 0.004, az, -s)) + V (P (sg * 0.034, az + 90.0, 0)))
			cables.append (line (pts, 0.0095, bend=0.05, n=6))
			glands.append (pl.along (pl.lathe ([(0.014, 0.0), (0.014, 0.03)], 6, caps=(True, True), dens=0.6), pts[0] + V ((0, 0, -0.035)), pts[0] + V ((0, 0, -1))))
		for k, (sc, w, hh) in enumerate (HOOPS):
			zc = -sc if k < 2 else ZE + hh
			for sg in (-1, 1): tbox.append (rbox (hoop_r[k][1] - 0.004, hoop_r[k][1] + 0.016, 0.040, 0.050 if k < 2 else 0.044, az, zc, t=sg * 0.052))
	part.add (pl.join (*cans), CAN, 'engine', smooth=40, bevel=0.003)
	part.add (pl.join (*tops), BLACK, 'engine', smooth=40)
	part.add (pl.join (*bush), CERAMIC, 'engine_lines', smooth=50, detail=True, lod=False)
	part.add (pl.join (*shelf), MACH, 'engine_struts', bevel=0.002, detail=True)
	part.add (pl.join (*bars), COPPER, 'engine_lines', bevel=0.0015, detail=True)
	part.add (pl.join (*tbox), BLACK, 'engine_lines', bevel=0.004, detail=True)
	part.add (pl.join (*cables), RUBBER, 'engine_lines', smooth=60, detail=True)
	part.add (pl.join (*glands), MACH, 'engine_lines', detail=True, lod=False)
	high (pl.join (*tb_hi), CADMIUM)

	# ------------------------------------------------------------------
	# the gimbal actuators (azimuths 135 and 225): electric, from a lug under the flange to a lug on the head's flange
	act_blk, act_rod, act_lug, act_m = [], [], [], []
	for az in (135.0, 225.0):
		p0, p1 = V (P (0.405, az, -0.075)), V (P (0.385, az, -0.505))
		L = (p1 - p0).length
		side = V (P (1.0, az + 90.0, 0.0))
		part.add (radial (pl.join (pl.box (0.070, 0.070, 0.016, (0.405, 0, -0.043)), pl.box (0.040, 0.010, 0.050, (0.405, 0.021, -0.072)), pl.box (0.040, 0.010, 0.050, (0.405, -0.021, -0.072))), az), MACH, 'frame_truss', bevel=0.003, detail=True)
		high (radial (pl.join (*[bolt_at ((0.405, sy * 0.026, -0.075), (0, sy, 0), 0.009, 0.006) for sy in (-1, 1)]), az), CADMIUM)
		body = pl.lathe ([(0.0, -0.022), (0.016, -0.022), (0.016, 0.02), (0.013, 0.03), (0.013, 0.05), (0.033, 0.058), (0.033, 0.24), (0.027, 0.248), (0.027, 0.275), (0.0, 0.275)], 12)
		act_blk.append (pp.place (body, p0, p1, side))
		rodp = pl.lathe ([(0.012, 0.27), (0.012, L - 0.05), (0.018, L - 0.045), (0.018, L - 0.025), (0.016, L - 0.02), (0.016, L + 0.022), (0.0, L + 0.022)], 10)
		act_rod.append (pp.place (rodp, p0, p1, side))
		mot = pl.join (pl.along (pl.lathe ([(0.0, 0.0), (0.024, 0.0), (0.024, 0.11), (0.0, 0.11)], 10), (0.058, 0, 0.075), (0.058, 0, 1.0)), pl.box (0.04, 0.03, 0.03, (0.04, 0, 0.09)))
		act_m.append (pp.place (mot, p0, p1, side))
		act_lug.append (radial (pl.join (pl.box (0.060, 0.010, 0.046, (0.372, 0.021, -0.508)), pl.box (0.060, 0.010, 0.046, (0.372, -0.021, -0.508))), az))
		high (radial (pl.join (*[bolt_at ((0.385, sy * 0.026, -0.505), (0, sy, 0), 0.009, 0.006) for sy in (-1, 1)]), az), CADMIUM)
		w = (p1 - p0).normalized ()
		hull_cyl (part, p0 - w * 0.02, p1 + w * 0.02, 0.033)
	part.add (pl.join (*act_blk), BLACK, 'actuators', smooth=40, bevel=0.003)
	part.add (pl.join (*act_rod), CHROME, 'actuators', smooth=40, bevel=0.002)
	part.add (pl.join (*act_m), MACH, 'engine_lines', bevel=0.003, detail=True)
	part.add (pl.join (*act_lug), MACH, 'engine_struts', bevel=0.003, detail=True)

	# ------------------------------------------------------------------
	# the harness: a connector box under the flange (azimuth AZ_HARN), a slack loop over the gimbal, down the stack to
	# a junction box on the aft arm, branches to the main valve and a transducer; a sense line up from the throat
	cb = radial (pl.box (0.085, 0.13, 0.055, (0.398, 0, -0.064)), AZ_HARN - 8.0)
	part.add (cb, PAINT, 'frame', bevel=0.004)
	high (radial (pl.join (*[pl.along (pl.lathe ([(0.017, 0), (0.017, 0.012), (0.012, 0.012), (0.012, 0.024)], 10), (0.398, sy * 0.036, -0.0915), (0.398, sy * 0.036, -1.0)) for sy in (-1, 0, 1)]), AZ_HARN - 8.0), MACH)
	rh = 0.578
	h1 = [P (0.398, AZ_HARN - 8.0, -0.095), P (0.398, AZ_HARN - 8.0, -0.20), P (0.47, AZ_HARN - 3.0, -0.33), P (0.50, AZ_HARN, -0.46), P (rh, AZ_HARN, -0.56)]
	part.add (line (h1, 0.012, bend=0.07, n=6, segs=3), RUBBER, 'flex_lines', smooth=60, detail=True)
	h2 = [P (rh, AZ_HARN, -0.56), P (rh, AZ_HARN, -0.70), P (rh, AZ_HARN, -1.30), P (0.52, AZ_HARN + 4.0, -1.345)]
	part.add (line (h2, 0.012, bend=0.04, n=6), RUBBER, 'engine_lines', smooth=60, detail=True)
	jb = rbox (0.44, 0.535, 0.10, 0.045, AZ_HARN + 6.0, -1.3525)
	part.add (jb, PAINT, 'engine_lines', bevel=0.004, detail=True)
	stand = []
	for sc, r1, hh in COILS:
		for az_, rr, rad in ((AZ_HARN, rh, 0.012), (AZ_GAS, 0.582, 0.019), (AZ_SENSE, 0.56, 0.007)):
			stand.append (pl.rod (P (r1 - 0.003, az_, -sc), P (rr - rad, az_, -sc), 0.007, n=5, dens=0.6))
			stand.append (clamp_block (P (rr, az_, -sc), (0, 0, 1), rad))
	part.add (pl.join (*stand), MACH, 'engine_lines', detail=True, lod=False)
	# to the main valve's actuator, round the head's flange
	h3 = [P (0.50, AZ_HARN, -0.46)] + [P (0.365, a, -0.50) for a in (228, 252, 276, 296)] + [valve_top + V ((0.02, -0.02, 0.04)), valve_top + V ((0, 0, 0.004))]
	part.add (line (h3, 0.008, bend=0.03, n=5), RUBBER, 'engine_lines', smooth=60, detail=True)
	# the sense line: from a tap on the throat's jacket up the stack to a transducer on the head's flange
	sl = [P (B.r_out (1.50) + 0.012, AZ_SENSE, -1.50), P (0.40, AZ_SENSE, -1.47), P (0.56, AZ_SENSE, -1.40), P (0.56, AZ_SENSE, -0.60), P (0.40, AZ_SENSE, -0.535)]
	part.add (line (sl, 0.007, bend=0.05, n=5), STEEL, 'engine_lines', smooth=60, detail=True)
	part.add (pl.join (pl.along (pl.lathe ([(0.012, -0.012), (0.012, 0.012)], 6, caps=(True, True)), P (0.41, AZ_SENSE, -0.535), P (1.0, AZ_SENSE, -0.535)),
		pl.along (pl.lathe ([(0.012, -0.012), (0.012, 0.012)], 6, caps=(True, True)), P (B.r_out (1.50) + 0.022, AZ_SENSE, -1.50), P (1.0, AZ_SENSE, -1.50))), AN_BLUE, 'engine_lines', detail=True, lod=False)
	tr = radial (pl.join (pl.box (0.05, 0.05, 0.06, (0.375, 0, -0.535)), pl.rod ((0.375, 0, -0.505), (0.375, 0, -0.475), 0.013, n=8)), AZ_SENSE)
	part.add (tr, BLACK, 'engine_lines', bevel=0.003, detail=True, lod=False)

	# ------------------------------------------------------------------
	# bake-only detail by surface; the bake into the engine's region of the sheet
	for mat, bms in highs.items (): part.add_high (pl.join (*bms), mat, bevel=0.0015)
	pp.bake (part, KEY, ao_dist=0.3)

	# markings (stencils only)
	c0, c3 = COILS[0], COILS[3]
	part.add (pl.decal_cyl ('txt_caution', c0[1], -c0[0] - 0.052, 0.036, 0.0, lift=0.006), pl.DECAL, 'engine_decals')
	part.add (pl.decal_cyl ('txt_caution', c3[1], -c3[0] - 0.052, 0.036, 180.0, lift=0.006), pl.DECAL, 'engine_decals')
	part.add (pl.decal_cyl ('txt_caution', 0.595, ZE + 0.040, 0.022, 0.0, lift=0.006), pl.DECAL, 'engine_decals')
	part.add (pl.decal_cyl ('txt_caution', 0.595, ZE + 0.040, 0.022, 180.0, lift=0.006), pl.DECAL, 'engine_decals')
	for az in (300.0, 120.0):
		q = V (P (c0[1] + 0.004, az, -c0[0]))
		part.add (pl.decal_flat ('arrow', q + V (P (0.045, az + 90.0, 0)) + V ((0, 0, -0.018)), V (P (1.0, az - 90.0, 0)), (0, 0, 1), 0.036, lift=0.003), pl.DECAL, 'engine_decals')

	# ------------------------------------------------------------------
	# the node, the thruster, collision shapes
	part.node ('fwd', 'mount', (0, 0, 0), (0, 0, 1), 0.9, up=(0, 1, 0))
	# the thruster's point: the liner's exit (the chamber's exit), not the cage's last hoop: the plasma column is seen
	# inside the open cage, from the liner out through the hoops. radius: the validator looks for the exit plane
	# within the liner's lip (the hoops stand outside it)
	part.thruster ('main', (0, 0, -se), (0, 0, -1), radius=B.r_out (se) + 0.03)
	part.hull_lathe ([(RF1, 0.0), (RF1, -0.035)], 24)                                                 # the flange (a disc)
	part.hull_lathe ([(0.085, -0.165), (0.115, -0.20), (0.135, -0.41)], 16)                           # thrust block and gimbal
	part.hull_lathe ([(0.135, -0.40), (0.27, -0.445), (0.325, -0.49), (0.348, -0.52), (0.348, -0.585)], 24)   # the head
	part.hull_lathe ([(0.348, -0.585), (COILS[0][1], -COILS[0][0] + 0.05), (COILS[3][1], -COILS[3][0] - 0.05), (0.362, -1.40)], 24)   # the coil stack
	part.hull_lathe ([(0.32, -1.40), (B.r_out (1.56) + 0.01, -1.56)], 16)                              # the throat's jacket
	part.hull_lathe ([(B.r_out (s) + 0.004, -s) for s in (1.56, 1.66, 1.78)] + [(B.r_out (se) + 0.024, -se)], 16)   # the liner
	for k, (sc, w, hh) in enumerate (HOOPS):
		z0 = -sc - hh if k < 2 else ZE
		part.hull_lathe ([(hoop_r[k][1], z0 + 0.018), (hoop_r[k][1], z0 + 2 * hh - 0.018)], 24)      # the hoops
	hull_rev (part, [(0.06, 0.16), (0.118, 0.215), (0.118, 0.275), (0.075, 0.39)], (XP, 0, 0), (XP, 0, -1), 12)   # the turbopump
	hull_cyl (part, (XP, 0, -0.005), (XP, 0, -0.16), 0.062)                                           # its inlet
	hull_cyl (part, (XB, 0, -0.165), (XB, 0, -0.40), 0.066)                                           # the bottle
	for az in AZ_BUS:
		M = Matrix.Rotation (math.radians (az), 4, 'Z')
		part.hull_box ((RCAP - 0.042, -0.142, -0.425), (RCAP + 0.042, 0.142, -0.205), M)              # a capacitor bank

	part.hull_box ((0.3555, -0.065, -0.0915), (0.4405, 0.065, -0.0365), Matrix.Rotation (math.radians (AZ_HARN - 8.0), 4, 'Z'))   # the connector box
	part.hull_lathe ([(0.322, -1.435), (0.322, -1.469)], 24)                                          # the throat's flange
	part.hull_box ((0.215, -0.05, -0.432), (0.315, 0.05, -0.405))
	pp.hull_path (part, pp.rounded ([(XP, -0.105, -0.245), (XP + 0.005, -0.185, -0.245), (0.235, -0.205, -0.36), (0.19, -0.165, -0.468)], 0.05), 0.048)   # the pump's discharge duct and its valve

	mass, rule = pp.engine_mass (KEY, frame=False)
	return {
		'family': E['family'], 'thrust': E['thrust'],
		'mass': mass, 'massRule': rule + ' (the mount structure is part of the engine)',
		'cg': [0, 0, -1.0], 'inertia': 'auto',
		'gimbal': {'range': E['gimbal'], 'rate': 10},
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * 0.6 * 0.6, 3)},
		'structure': {'loadFactor': 8},
	}
