# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Engine plate, 3.0 m: a thrust structure that carries five engines under
a 3 m stage, one in the centre and four about it; the standard joint ring
at both ends of its skirt.

Built as multi-engine thrust structures are: a short stiffened skirt, two
deep cross beams and a ring beam inside it, five machined mount pads on
their bolt circles (the centre one under the beams' crossing, the four
others under the ring beam between the cross beams), the propellant feed:
a manifold under the tank's outlet with a branch to each pad. Outside the
tanks' cable tunnel runs on, with an access door and an umbilical plate.
Shared tiling materials and decal quads.
"""

import math
import partlib as pl
import kitdefs as kd
import structlib as sl

TYPE = {
	'type': 'engine_plate', 'title': 'Engine plate', 'category': 'Structure', 'class': 'medium',
	'surface': 'host',
}

# what the proportions and details were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Saturn IB first stage thrust structure: ring, spider beams, engine mount points', 'https://images.nasa.gov/details/6974932'),
	('Thrust structure assembly hoisted: a short stiffened barrel around the beams', 'https://images.nasa.gov/details/6974931'),
	('First stage thrust structure in its assembly fixture, from above', 'https://images.nasa.gov/details/6973027'),
	('Saturn V first stage thrust structure mock-up with an engine in place', 'https://images.nasa.gov/details/6319300'),
	('Engines installed on a first stage thrust structure: mounts, feed lines', 'https://images.nasa.gov/details/6521876'),
]

H = 0.70        # the skirt's height [m]
ZP = 0.20       # the mount pads' lower face (the engines' mount plane)
RM = 1.00       # the four outer mounts' circle [m]: five small kerosene engines (0.45 m envelope each) with a hand's breadth between them
PAD = 0.27      # a pad's radius
MOUNT_SIZE = 0.9

def sizes ():
	return [{'id': '30', 'title': '3.0 m, five mounts', 'diameter': 3.0, 'length': H}]

WHITE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PRIMER = pl.shared ('kit_stiffened', (0.62, 0.60, 0.22), 'primer')
BEAM = pl.shared ('kit_metal', (0.66, 0.66, 0.30), 'beam_primer')
PIPE = pl.shared ('kit_metal', (0.86, 0.87, 0.90), 'pipe')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')

def ibeam (length, depth, width, web=0.022, flange=0.022):
	"""an I beam along x about the origin: its web in the x-z plane"""
	return pl.join (pl.box (length, web, depth - 2 * flange + 0.002), pl.box (length, width, flange, (0, 0, depth / 2 - flange / 2)), pl.box (length, width, flange, (0, 0, -depth / 2 + flange / 2)))

def build (part, sz, look):
	d = sz['diameter']
	R, n = d / 2, kd.sides (d)
	k = pl.tiles_about (R)
	lip = kd.RING_PROFILE[-1][1]
	fl = kd.RING_PROFILE[0][0]
	rf = lambda z: R
	for z, up in ((0.0, True), (H, False)):
		ring, bolts = pl.joint_ring (d, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)
	for q in range (4):
		part.add (sl.stringer_cone (rf, lip, H - lip, n, k, q * n // 4, (q + 1) * n // 4, ramp=0.05, v0=0.1), WHITE, 'skirt', smooth=30)
	Ri = R - 0.025
	part.add (pl.lathe ([(R + fl, H - 0.025), (Ri, H - 0.025), (Ri, 0.025), (R + fl, 0.025)], n, tiles=k), PRIMER, 'inside')

	# the thrust structure: two cross beams (along x and y), a ring beam on the outer mounts' circle
	zb0, zb1 = ZP + 0.055, 0.585
	zb = (zb0 + zb1) / 2
	beams = [ibeam (2 * Ri - 0.02, zb1 - zb0, 0.13), pl.rot (ibeam (2 * Ri - 0.02, zb1 - zb0, 0.13), 'z', 90)]
	part.add (pl.uv_box (pl.move (pl.join (*beams), (0, 0, zb))), BEAM, 'beams', smooth=30)
	rw = 0.065
	ringb = [(RM + rw, zb0), (RM + rw, zb1), (RM - rw, zb1), (RM - rw, zb0), (RM + rw, zb0)]
	part.add (pl.lathe (ringb, 48, tiles=pl.tiles_about (RM)), BEAM, 'beams', smooth=30)
	# (gussets where the cross beams meet the skirt's wall)
	def gusset (i, a):
		return pl.box (0.16, 0.20, 0.012, (Ri - 0.08, 0, zb1 - 0.006))
	part.add (pl.uv_box (pl.ring_of (4, gusset)), BEAM, 'beams', lod=False)

	# the five mount pads: a machined disc under the beams, its bolt circle, the engine's inlet flange
	def pad_at (x, y):
		disc = pl.lathe ([(0.075, ZP), (PAD, ZP), (PAD, ZP + 0.04), (PAD - 0.05, ZP + 0.058), (0.075, ZP + 0.058)], 28)
		neck = pl.lathe ([(0.075, ZP - 0.012), (0.105, ZP - 0.012), (0.105, ZP + 0.002)], 16)
		inner = pl.lathe ([(0.075, ZP + 0.058), (0.075, ZP - 0.012)], 16)
		bl = pl.bolts_on_circle (PAD - 0.045, 10, ZP, r=0.011, h=0.008, down=True)
		return pl.move (pl.join (disc, neck, inner, bl), (x, y, 0))
	mounts = [('centre', 0.0, 0.0)] + [('e%d' % (i + 1), RM * math.cos (math.radians (45 + 90 * i)), RM * math.sin (math.radians (45 + 90 * i))) for i in range (4)]
	part.add (pl.uv_box (pl.join (*[pad_at (x, y) for _, x, y in mounts])), METAL, 'pads', smooth=40)

	# the feed: a manifold under the tank's outlet, a branch over the beams to each outer pad, one straight down
	zm = 0.635
	man = pl.lathe ([(0.0, zm - 0.07), (0.15, zm - 0.07), (0.17, zm - 0.045), (0.17, zm + 0.045), (0.12, H - 0.012), (0.19, H - 0.012), (0.19, H), (0.0, H)], 24)
	lines = [man, pl.rod ((0, 0, zm - 0.07), (0, 0, ZP + 0.05), 0.065, n=14, caps=False)]
	for _, x, y in mounts[1:]:
		ux, uy = x / RM, y / RM
		lines.append (pl.tube ([(0.12 * ux, 0.12 * uy, zm), (0.60 * ux, 0.60 * uy, zm), (0.74 * ux, 0.74 * uy, zb0 + 0.02), (RM * ux, RM * uy, zb0 - 0.01), (RM * ux, RM * uy, ZP + 0.05)], 0.05, n=12, bend=0.10, caps=False))
	part.add (pl.uv_box (pl.join (*lines)), PIPE, 'feed', smooth=50)
	clamps = []
	for _, x, y in mounts[1:]:
		ux, uy = x / RM, y / RM
		clamps.append (pl.along (pl.lathe ([(0.05, 0), (0.062, 0), (0.062, 0.03), (0.05, 0.03)], 12), (0.36 * ux, 0.36 * uy, zm), (0.40 * ux, 0.40 * uy, zm)))
	part.add (pl.uv_box (pl.join (*clamps)), METAL, 'feed_clamps', lod=False)

	# outside: the cable tunnel in line with the tanks', an access door each side, an umbilical plate
	part.add (sl.raceway (rf, lip + 0.02, H - lip - 0.02, ramp=0.08), WHITE, 'raceway', smooth=20)
	part.add (sl.straps (rf, [0.22, 0.48]), METAL, 'straps', detail=True, lod=False)
	for azd in (150.0, 330.0):
		dr, bl = sl.door (rf, H / 2, azd, 0.46, 0.30, rows=1)
		part.add (dr, METAL, 'doors', smooth=30)
		part.add (bl, METAL, 'door_bolts', lod=False)
	umb = pl.join (pl.box (0.30, 0.22, 0.06, (0, 0, 0.03), bevel=0.01),
		pl.along (pl.lathe ([(0.04, 0), (0.04, 0.045), (0.027, 0.045), (0.027, 0.06), (0, 0.06)], 12), (-0.07, 0, 0.06), (-0.07, 0, 1)),
		pl.along (pl.lathe ([(0.04, 0), (0.04, 0.045), (0.027, 0.045), (0.027, 0.06), (0, 0.06)], 12), (0.07, 0, 0.06), (0.07, 0, 1)))
	part.add (pl.uv_box (sl.on_skin (umb, rf, 240.0, H / 2, lift=-0.012)), DARK, 'fittings', smooth=30, detail=True)
	part.add (pl.decal_cyl ('txt_caution', R, H / 2 - 0.03, 0.06, 150.0, lift=0.031), pl.DECAL, 'decals')

	part.node ('fwd', 'stack', (0, 0, H), (0, 0, 1), d, up=(0, 1, 0))
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), d, up=(0, 1, 0))
	for mid, x, y in mounts:
		part.node (mid, 'mount', (x, y, ZP), (0, 0, -1), MOUNT_SIZE, up=(0, 1, 0))
	part.hull_lathe ([(R + 0.012, 0.0), (R + 0.012, H)], 24)
	part.hull ([(xx, R + yy, zz) for xx in (-0.11, 0.11) for zz in (lip + 0.1, H - lip - 0.1) for yy in (-0.05, 0.065)])

	# the numbers: skirt area x 15 kg/m2, beams 260 kg, 30 kg a mount pad, 60 kg feed lines
	area = 2 * math.pi * R * H
	mass = round ((area * 15.0 + 260.0 + 5 * 30.0 + 60.0) / 10.0) * 10.0
	return {
		'mass': mass, 'massRule': 'skirt %.1f m2 x 15 kg/m2 + beams 260 kg + 5 pads x 30 kg + feed 60 kg' % area,
		'cg': [0, 0, pl.rnd (0.40, 3)], 'inertia': 'auto',
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 6},
		'mounts': {'circle': RM, 'plane': ZP, 'padRadius': PAD, 'spacing': pl.rnd (RM, 3), 'spacingOuter': pl.rnd (RM * math.sqrt (2), 3)},
	}
