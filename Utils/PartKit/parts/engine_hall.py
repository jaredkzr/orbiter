# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Hall-effect thruster: an electric thruster of the 20 kW class, built
inline on a 0.6 m stack node at the end of a spacecraft's stack. Fixed: it
does not gimbal, the ship's attitude jets steer.

Built as a nested-channel Hall thruster is (a flight unit, factory clean),
from the concept art the user picked (out/concept/hall_thruster/turnaround,
concept 6 with its fork gimbal replaced by an inline adapter):

- the face: two nested annular discharge channels with boron nitride walls
  (white ceramic) and the anode at each channel's floor, between the
  magnetic circuit's poles (inner pole, the middle pole between the
  channels, the outer pole's front plate); a centre-mounted hollow cathode
  in the inner pole's recess, its keeper's orifice at the front; the outer
  magnet coils in a bay round the outer channel, on axial cores between
  spokes of the outer pole's back iron;
- the body: a short cast drum with a bolted front bezel and a back flange,
  gold multilayer insulation blankets in quilted patches, the anode and
  magnet leads in bundles across the drum from a connector box;
- the back: the back plate and a tapered adapter cone up to the standard
  joint ring; the propellant (krypton) feed comes down the cone through a
  flow controller and its isolation valves into the body, the harness
  beside it.

A baked part: its zones go into the sheet electric. An original design.
Nothing glows: the plume is the client's (ion).

Frame: the forward node is at the origin (the joint plane), the thruster
hangs below, the channel face (the exit plane) is z = -0.60.

Labels (all fixed): frame_ring, frame_ring_bolts, body, face, coils,
lines, decals. Thin detail without hulls (flagged): coils, lines.
"""

import math
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd
import proplib as pp
from proplib import S, P, V, unit, flange, ring_band, bead, line, hull_cyl, clamp_block

KEY = 'engine_hall'
E = pp.ENGINES[KEY]
FAM = kd.FAMILIES[E['family']]

TYPE = {
	'type': KEY, 'title': 'Hall-effect thruster', 'category': 'Engines', 'class': 'medium',
	'family': 'electric', 'throttle': list (E['throttle']),
	'makes': {
		'thruster': {'group': 'main', 'plume': FAM['plume']},
		'power': {'note': 'electrical power is not simulated yet: the figure is for the ship\'s sheet'},
	},
}

# what the construction, proportions and finish were taken from (public domain; linked, not copied)
REFS = [
	('A high-power Hall thruster being readied for a vacuum-chamber test: face, poles, harness', 'https://images.nasa.gov/details/GRC-2017-C-01056'),
	('A flight Hall thruster beside one firing: body, face, centre cathode', 'https://images.nasa.gov/details/PIA24030'),
	('A Hall thruster with its power processing unit on a test stand', 'https://images.nasa.gov/details/GRC-2015-C-01191'),
]

def sizes ():
	return [{'id': '06', 'title': '0.6 m mount', 'diameter': D, 'length': E['length']}]

D = 0.6                 # the stack node
R = D / 2
ZE = -E['length']       # the channel face (the exit plane)
ZB = -0.30              # the body's back plate
RD = 0.415              # the drum
RF = 0.432              # its bezel and back flange
N = 64                  # the body's sides
F = ZE

# the face (r): the cathode's recess, inner pole, inner channel, middle pole, outer channel, outer pole, coil bay, bezel
R_REC = 0.052
CH_IN = (0.088, 0.115, 0.155, 0.180)     # inner channel: wall rim in, groove in, groove out, wall rim out
CH_OUT = (0.205, 0.235, 0.290, 0.318)    # outer channel
D_IN, D_OUT = 0.060, 0.075               # the channels' depths
R_BAY0, R_BAY1, D_BAY = 0.322, 0.388, 0.11   # the coil bay
POLE_DZ = 0.007                          # the poles stand back of the ceramic rims
NCOIL = 8

# shared (tiling) surfaces
RING = pl.shared ('kit_metal', (1, 1, 1), 'metal')

# the baked surfaces
CAST = pl.zone ('base_steel', (1.95, 1.96, 2.0), 'cast', rough=0.12, metal=0.25)
MACH = pl.zone ('base_metal', (0.92, 0.93, 0.95), 'machined', metal=0.6)
POLE = pl.zone ('base_metal', (0.62, 0.63, 0.66), 'pole', rough=0.05, metal=0.6)
BN = pl.zone ('base_paint', S (0.95, 0.95, 0.93), 'boron_nitride', rough=0.25)
ANODE = pl.zone ('base_metal', (0.45, 0.45, 0.47), 'anode', metal=0.5)
BAY = pl.zone ('base_paint', S (0.28, 0.29, 0.31), 'bay')
COIL = pl.zone ('base_metal', S (0.52, 0.52, 0.54), 'coil', rough=0.05, metal=0.45)
STEEL = pl.zone ('base_metal', (0.88, 0.88, 0.90), 'stainless', metal=0.65)
FOIL = pl.zone ('base_foil', (1.0, 0.62, 0.17), 'foil', metal=0.80, rough=0.08)
WIRE = pl.zone ('base_cloth', (0.96, 0.96, 0.94), 'wire_bundle')
BLACK = pl.zone ('base_paint', S (0.10, 0.10, 0.11), 'black')
CADMIUM = pl.zone ('base_metal', S (0.88, 0.78, 0.48), 'cadmium', metal=0.5)
TUNGSTEN = pl.zone ('base_metal', S (0.40, 0.40, 0.42), 'tungsten', metal=0.7)


def radial (bm, az): return pl.rot (bm, 'z', az)

def r_cone (z):
	"""the adapter cone's radius at height z (from the joint ring's foot down to the back plate)"""
	z0, z1, r0, r1 = -0.070, ZB, R, 0.360
	return r0 + (r1 - r0) * (z - z0) / (z1 - z0)

def bolt_at (p, d, r=0.007, h=0.005):
	return pl.along (pl.bolt (r, h), V (p), V (p) + unit (d))


def build (part, sz, look):
	highs = {}
	def high (bm, mat): highs.setdefault (mat, []).append (bm)

	# ------------------------------------------------------------------
	# the joint ring, a bulkhead closing it, the adapter cone, the back plate
	ring, bolts = pl.joint_ring (D, 0.0, up=False)
	part.add (ring, RING, 'frame_ring')
	part.add (bolts, RING, 'frame_ring_bolts', lod=False)
	part.add (pl.lathe ([(R - 0.060, -0.025), (0.0, -0.025)], 32), MACH, 'body')
	cone = [(0.360, ZB - 0.002), (0.360, ZB + 0.012)] + [(r_cone (z), z) for z in (ZB + 0.03, -0.20, -0.12, -0.070)]
	part.add (pl.lathe (cone, N, sectors=2), CAST, 'body', smooth=30)
	for z in (-0.12, -0.20): high (ring_band (r_cone (z), z - 0.008, z + 0.008, N, 0.003), CAST)
	high (pl.bolts_on_circle (0.345, 24, ZB + 0.012, r=0.007, h=0.006, a0=7.5), CADMIUM)
	bp = [(RF, ZB - 0.025), (RF, ZB), (0.360, ZB)]
	part.add (pl.lathe (bp, N, sectors=2), MACH, 'body', smooth=30, bevel=0.003)
	high (pl.bolts_on_circle (0.400, 36, ZB, r=0.007, h=0.006, a0=5.0), CADMIUM)

	# ------------------------------------------------------------------
	# the drum and its front bezel
	part.add (pl.lathe ([(RD, ZE + 0.050), (RD, ZB - 0.025)], N, sectors=2), CAST, 'body', smooth=60)
	bz = [(R_BAY1, F + 0.020), (R_BAY1 + 0.004, F), (0.420, F), (RF, F + 0.010), (RF, F + 0.050), (RD - 0.002, F + 0.050)]
	part.add (pl.lathe (bz, N, sectors=2), MACH, 'body', smooth=30, bevel=0.002)
	high (pl.bolts_on_circle (0.406, 36, F, r=0.0065, h=0.005, down=True, a0=5.0), CADMIUM)
	for z in (F + 0.10, ZB - 0.07): high (ring_band (RD, z - 0.006, z + 0.006, N, 0.003), CAST)

	# ------------------------------------------------------------------
	# the face, from the axis out: cathode recess, poles (metal), channels (ceramic walls, anode floors), coil bay
	part.add (pl.lathe ([(0.0, F + 0.055), (R_REC, F + 0.055), (R_REC, F + POLE_DZ)], 32), POLE, 'face', smooth=30)
	def pole (r0, r1): return pl.lathe ([(r0, F + POLE_DZ), (r1, F + POLE_DZ)], N)
	def channel (c, depth):
		w0, g0, g1, w1 = c
		walls = pl.lathe ([(w0, F + POLE_DZ), (w0, F + 0.002), (w0 + 0.003, F), (g0 - 0.002, F), (g0, F + 0.003), (g0, F + depth)], N)
		walls = pl.join (walls, pl.lathe ([(g1, F + depth), (g1, F + 0.003), (g1 + 0.002, F), (w1 - 0.003, F), (w1, F + 0.002), (w1, F + POLE_DZ)], N))
		floor = pl.lathe ([(g0, F + depth), (g1, F + depth)], N)
		return walls, floor
	part.add (pole (R_REC, CH_IN[0]), POLE, 'face', smooth=30)
	part.add (pole (CH_IN[3], CH_OUT[0]), POLE, 'face', smooth=30)
	part.add (pole (CH_OUT[3], R_BAY0), POLE, 'face', smooth=30)
	for c, dep in ((CH_IN, D_IN), (CH_OUT, D_OUT)):
		walls, floor = channel (c, dep)
		part.add (walls, BN, 'face', smooth=30)
		part.add (floor, ANODE, 'face')
		high (pl.join (bead ((c[1] + c[2]) / 2, F + dep - 0.002, N, 0.0025)), ANODE)      # the anode's gas distributor lip
	# the poles' screw rings, baked
	high (pl.join (pl.bolts_on_circle ((R_REC + CH_IN[0]) / 2, 8, F + POLE_DZ, r=0.005, h=0.003, down=True),
		pl.bolts_on_circle ((CH_IN[3] + CH_OUT[0]) / 2, 12, F + POLE_DZ, r=0.005, h=0.003, down=True, a0=15.0),
		pl.bolts_on_circle ((CH_OUT[3] + R_BAY0) / 2, 16, F + POLE_DZ, r=0.005, h=0.003, down=True, a0=11.25)), CADMIUM)
	# the coil bay: walls and floor (dark), spokes of the back iron, a coil on an axial core between each pair
	bay = [(R_BAY0, F + POLE_DZ), (R_BAY0, F + D_BAY), (R_BAY1, F + D_BAY), (R_BAY1, F + 0.020)]
	part.add (pl.lathe (bay, N), BAY, 'face')
	RC = (R_BAY0 + R_BAY1) / 2
	spokes, coils, cores = [], [], []
	for i in range (NCOIL):
		az = 360.0 / NCOIL * i
		spokes.append (radial (pl.box (R_BAY1 - R_BAY0 + 0.004, 0.026, D_BAY - 0.012, (RC, 0, F + 0.012 + (D_BAY - 0.012) / 2)), az))
		c = V (P (RC, az + 180.0 / NCOIL, 0.0))
		coils.append (pl.move (pl.lathe ([(0.0, F + D_BAY), (0.026, F + D_BAY), (0.026, F + 0.030), (0.0, F + 0.030)], 12, dens=0.8), (c.x, c.y, 0)))
		cores.append (pl.move (pl.lathe ([(0.012, F + 0.030), (0.012, F + 0.016), (0.0, F + 0.016)], 8, dens=0.6), (c.x, c.y, 0)))
		high (pl.move (pl.join (*[ring_band (0.026, F + z - 0.003, F + z + 0.003, 12, 0.0025) for z in (0.042, 0.056, 0.070, 0.084, 0.098)]), (c.x, c.y, 0)), COIL)
	part.add (pl.join (*spokes), POLE, 'face', bevel=0.002)
	part.add (pl.join (*coils), COIL, 'coils', smooth=40, detail=True)
	part.add (pl.join (*cores), POLE, 'coils', detail=True, lod=False)

	# the hollow cathode: a tube on the axis in the recess, its heater sleeve, the keeper with its orifice
	cat = [(0.0, F + 0.010), (0.010, F + 0.010), (0.022, F + 0.014), (0.026, F + 0.020), (0.026, F + 0.034), (0.017, F + 0.036), (0.017, F + 0.055)]
	part.add (pl.lathe (cat, 20), TUNGSTEN, 'face', smooth=40)
	high (pl.lathe ([(0.0035, F + 0.0095), (0.0, F + 0.0095)], 12), BLACK)
	high (ring_band (0.017, F + 0.040, F + 0.048, 20, 0.003), STEEL)
	part.add (pl.join (*[radial (pl.box (0.020, 0.006, 0.006, (0.036, 0, F + 0.032)), a) for a in (0.0, 120.0, 240.0)]), STEEL, 'face', lod=False)

	# ------------------------------------------------------------------
	# the blankets: quilted gold patches on the drum, between the harness runs
	zc, hh = (ZB + ZE + 0.025) / 2, (ZB - 0.025) - (ZE + 0.050) - 0.03
	for az, w in ((95.0, 0.36), (205.0, 0.42), (330.0, 0.30)):
		da = math.degrees (w / RD) / 2
		z0, z1 = zc - hh / 2, zc + hh / 2
		pillow = [(RD - 0.002, z0), (RD + 0.007, z0 + 0.004), (RD + 0.010, z0 + 0.014), (RD + 0.010, z1 - 0.014), (RD + 0.007, z1 - 0.004), (RD - 0.002, z1)]
		part.add (pl.lathe (pillow, 16, a0=az - da, a1=az + da), FOIL, 'body', smooth=50)
		# the quilting: stitched seams across the patch
		for k in (1, 2):
			a = az - math.degrees (w / RD) / 2 + math.degrees (w / RD) * k / 3
			high (pl.rod (P (RD + 0.011, a, zc - hh / 2 + 0.01), P (RD + 0.011, a, zc + hh / 2 - 0.01), 0.002, n=4), FOIL)

	# ------------------------------------------------------------------
	# the harness: a connector box on the back plate's edge (az AZ_H); bundles across the drum to the bezel, up the cone
	AZ_H = 270.0
	cb = radial (pl.box (0.060, 0.11, 0.050, (0.395, 0, ZB + 0.030)), AZ_H)
	part.add (cb, CAST, 'body', bevel=0.004)
	high (radial (pl.join (*[pl.along (pl.lathe ([(0.012, 0), (0.012, 0.010), (0.009, 0.010), (0.009, 0.020)], 10), (0.395, sy * 0.032, ZB + 0.055), (0.395, sy * 0.032, 1.0)) for sy in (-1, 0, 1)]), AZ_H), MACH)
	wires = []
	for k, da in enumerate ((-6.0, 0.0, 6.0)):
		a = AZ_H + da
		pts = [P (0.395, AZ_H + da * 0.5, ZB + 0.005), P (RD + 0.014, a, ZB - 0.045), P (RD + 0.014, a, F + 0.075), P (0.40, a, F + 0.055)]
		wires.append (line (pts, 0.009 if k == 1 else 0.007, bend=0.03, n=6))
		up = [P (0.395, AZ_H + da * 0.5, ZB + 0.055)] + [P (r_cone (z) + 0.014, AZ_H + da * 0.7, z) for z in (ZB + 0.08, -0.15, -0.09)] + [P (R - 0.02, AZ_H + da * 0.7, -0.075)]
		wires.append (line (up, 0.007, bend=0.03, n=6))
	part.add (pl.join (*wires), WIRE, 'lines', smooth=60, detail=True)
	clamps = []
	for a in (AZ_H - 6.0, AZ_H, AZ_H + 6.0):
		for z in (ZB - 0.10, F + 0.14):
			clamps.append (clamp_block (P (RD + 0.014, a, z), (0, 0, 1), 0.009))
	part.add (pl.join (*clamps), MACH, 'lines', detail=True, lod=False)

	# ------------------------------------------------------------------
	# the propellant feed: down the cone (az AZ_P) to the flow controller on the back plate, two isolation valves,
	# into the body; a branch to the cathode under the back plate
	AZ_P = 40.0
	feed = [P (R - 0.020, AZ_P, -0.075)] + [P (r_cone (z) + 0.016, AZ_P, z) for z in (-0.10, -0.18, ZB + 0.06)] + [P (0.385, AZ_P, ZB + 0.040)]
	part.add (line (feed, 0.006, bend=0.03, n=6), STEEL, 'lines', smooth=60, detail=True)
	fc = radial (pl.box (0.07, 0.10, 0.045, (0.390, 0, ZB + 0.0225)), AZ_P + 12.0)
	part.add (fc, CAST, 'body', bevel=0.004)
	high (radial (pl.join (*[bolt_at ((0.390 + sx * 0.026, sy * 0.040, ZB + 0.045), (0, 0, 1), 0.005, 0.004) for sx in (-1, 1) for sy in (-1, 1)]), AZ_P + 12.0), CADMIUM)
	valves = []
	for k, da in enumerate ((-4.0, 4.0)):
		q = V (P (0.392, AZ_P + 12.0 + da * 2.5, ZB + 0.058))
		valves.append (pl.move (pl.lathe ([(0.0, 0.0), (0.014, 0.0), (0.014, 0.030), (0.010, 0.034), (0.0, 0.034)], 10), (q.x, q.y, q.z - 0.012)))
	part.add (pl.join (*valves), BLACK, 'lines', smooth=40, detail=True)
	out = [P (0.395, AZ_P + 22.0, ZB + 0.020), P (RD + 0.012, AZ_P + 26.0, ZB - 0.02), P (RD + 0.012, AZ_P + 26.0, ZB - 0.06)]
	part.add (line (out, 0.006, bend=0.02, n=6), STEEL, 'lines', smooth=60, detail=True)
	high (pl.along (pl.lathe ([(0.011, -0.008), (0.011, 0.008)], 8, caps=(True, True)), out[-1], V (out[-1]) + V ((0, 0, -1))), STEEL)

	# ------------------------------------------------------------------
	# bake-only detail by surface; the bake into the sheet electric
	for mat, bms in highs.items (): part.add_high (pl.join (*bms), mat, bevel=0.001)
	pp.bake (part, KEY, ao_dist=0.12)

	# markings (stencils only)
	part.add (pl.decal_cyl ('txt_caution', RD, ZB - 0.05, 0.024, 150.0, lift=0.004), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_caution', RD, ZB - 0.05, 0.024, 20.0, lift=0.004), pl.DECAL, 'decals')

	# ------------------------------------------------------------------
	# the node, the thruster, collision shapes
	part.node ('fwd', 'stack', (0, 0, 0), (0, 0, 1), D, up=(0, 1, 0))
	part.thruster ('main', (0, 0, ZE), (0, 0, -1), radius=CH_OUT[3] + 0.01)
	part.hull_lathe ([(R + 0.014, 0.0), (R + 0.014, -0.070)], 24)                       # the joint ring (a disc)
	part.hull_lathe ([(R, -0.070), (0.360, ZB + 0.012)], 24)                             # the cone
	part.hull_lathe ([(RF, ZB), (RF, ZE)], 32)                                           # the drum, bezel to back plate
	part.hull_box ((0.365, -0.055, ZB), (0.425, 0.055, ZB + 0.055), Matrix.Rotation (math.radians (AZ_H), 4, 'Z'))       # the connector box
	part.hull_box ((0.355, -0.05, ZB), (0.425, 0.05, ZB + 0.07), Matrix.Rotation (math.radians (AZ_P + 12.0), 4, 'Z'))   # the flow controller

	mass, rule = pp.engine_mass (KEY, frame=False)
	eff = 0.45
	watts = int (round (E['thrust'] * FAM['ispVac'] * kd.G0 / (2 * eff), -3))
	return {
		'family': E['family'], 'thrust': E['thrust'],
		'mass': mass, 'massRule': rule + ' (the adapter is part of the thruster)',
		'cg': [0, 0, -0.38], 'inertia': 'auto',
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * RF * RF, 3)},
		'structure': {'loadFactor': 6},
		'power': {'watts': watts, 'rule': 'thrust x exhaust velocity / (2 x %.2f efficiency), Real' % eff,
			'note': 'electrical power is not simulated yet: the figure is for the ship\'s sheet'},
	}
