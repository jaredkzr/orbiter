# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Side decoupler: holds a booster (or any part) off a stage's side and lets
it go. Surface-mounted: its foot on the host, a `side` node on its outer
face.

Built as strap-on attach fittings are: a foot plate bolted to the host (its
skirt 3 cm below the mount plane, narrow enough to sit on a 2 m round), two
bracket frames carrying a housing, and across a visible gap the release
head: a plate with two resilient pads that the booster bears on, held by
one separation bolt through the housing (its nut on the head, the bolt
cutter on the housing's side with its cable) and steadied by two shear
cones; two pusher pistons in the housing kick the booster away. Shared
tiling materials and decal quads.
"""

import math
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'decoupler_side', 'title': 'Side decoupler', 'category': 'Structure', 'class': 'small',
	'surface': 'attach',
	'makes': {'joint': {'separable': True, 'push': 2.0}, 'step': 'separate'},
}

# what the proportions and details were taken from (public domain, NASA; linked, not copied)
REFS = [
	('A main separation bolt fitting between tank and vehicle: machined fitting, primer structure', 'https://images.nasa.gov/details/KSC-2010-4648'),
	('A technician at a separation bolt fitting', 'https://images.nasa.gov/details/KSC-2010-4647'),
	('Technicians at a strap-on motor attach point on the stage', 'https://images.nasa.gov/details/VAFB-20160719-PH_JND01_0066'),
	('Strap-on solid rocket motors mated to a first stage', 'https://images.nasa.gov/details/KSC-2014-2146'),
	('Solid rocket boosters mated to a first stage: attach struts', 'https://images.nasa.gov/details/KSC-20191107-PH-FWM01_0223'),
]

HW, HZ = 0.17, 0.45      # the foot's half width (x) and half height (z) [m]
YT = 0.020               # the foot plate's upper face
YH = 0.170               # the housing's outer face
YP0, YP1 = 0.192, 0.214  # the release head's plate
YN = 0.226               # the pads' face: the side node

def sizes ():
	return [{'id': 'm', 'title': 'Standard', 'length': 2 * HZ}]

METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
FRAME = pl.shared ('kit_metal', (0.42, 0.43, 0.45), 'frame')
WHITE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')
YELLOW = pl.shared ('kit_skin', (0.80, 0.56, 0.05), 'yellow')
STEEL = pl.shared ('kit_metal', (0.80, 0.78, 0.72), 'steel')

def xprism (outline, x0, x1):
	"""an outline [(y, z), ...] extruded from x0 to x1"""
	b = pl.prism (outline, x1 - x0)
	return pl.transform (b, pl.Matrix (((0, 0, 1, x0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))))

def ybolt (x, z, y, r=0.009):
	return pl.move (pl.rot (pl.bolt (r, r * 0.8, washer=True), 'x', -90), (x, y, z))

def ycyl (prof, x, z, n=16):
	"""a lathe profile [(r, y), ...] about the line (x, ., z) along +y"""
	return pl.move (pl.rot (pl.lathe (prof, n), 'x', -90), (x, 0, z))

def build (part, sz, look):
	# the foot: a skirt into the host, the plate, its bolts
	part.add (pl.uv_box (pl.box (2 * HW + 0.03, 0.036, 2 * HZ + 0.03, (0, -0.012, 0), bevel=0.012)), WHITE, 'foot', smooth=30)
	part.add (pl.uv_box (pl.box (2 * HW, YT - 0.004, 2 * HZ, (0, (YT + 0.004) / 2, 0), bevel=0.008)), WHITE, 'foot', smooth=30)
	part.add (pl.uv_box (pl.join (*[ybolt (sx * (HW - 0.03), sz_ * zz, YT) for sx in (-1, 1) for sz_ in (-1, 1) for zz in (HZ - 0.035, HZ - 0.17, 0.10)])), METAL, 'bolts', lod=False)
	# two bracket frames (webs in the y-z plane, lightened), carrying the housing
	web = [(YT - 0.002, -0.40), (YT - 0.002, 0.40), (0.075, 0.31), (YH - 0.02, 0.24), (YH - 0.02, -0.24), (0.075, -0.31)]
	for sx in (-1, 1):
		part.add (pl.uv_box (xprism (web, sx * 0.105 - 0.009, sx * 0.105 + 0.009)), FRAME, 'frames', smooth=30)
		# (a flange along each web's foot)
		part.add (pl.uv_box (pl.box (0.05, 0.012, 0.80, (sx * 0.125, YT + 0.006, 0))), FRAME, 'frames', lod=False)
	part.add (pl.uv_box (pl.box (0.21, YH - 0.075, 0.44, (0, (YH + 0.075) / 2, 0), bevel=0.008)), FRAME, 'housing', smooth=30)
	# (the housing's cover on its upper end, bolted; a cross tube through the brackets)
	part.add (pl.uv_box (pl.box (0.17, 0.07, 0.012, (0, 0.12, 0.226), bevel=0.003)), METAL, 'housing_cover', smooth=30)
	part.add (pl.uv_box (pl.join (*[pl.move (pl.bolt (0.006, 0.005), (sx * 0.065, 0.12 + sy * 0.022, 0.232)) for sx in (-1, 1) for sy in (-1, 1)])), METAL, 'bolts', lod=False)
	for zz in (-0.33, 0.33):
		part.add (pl.uv_box (pl.rod ((-0.125, 0.05, zz), (0.125, 0.05, zz), 0.014, n=10)), METAL, 'frames', lod=False)

	# the release head across the gap: a plate, two resilient pads
	part.add (pl.uv_box (pl.box (0.30, YP1 - YP0, 0.80, (0, (YP0 + YP1) / 2, 0), bevel=0.006)), METAL, 'head', smooth=30)
	for sx in (-1, 1):
		part.add (pl.uv_box (pl.box (0.07, YN - YP1 + 0.002, 0.70, (sx * 0.095, (YN + YP1) / 2 - 0.001, 0), bevel=0.004)), DARK, 'pads', smooth=30)
	# the separation bolt (its nut on the head), two shear cones, two pusher pistons
	gap = [ycyl ([(0.020, YH - 0.004), (0.020, YP0 + 0.002)], 0, 0, 12)]
	gap.append (ycyl ([(0.034, YP1 - 0.001), (0.034, YP1 + 0.008), (0.026, YP1 + 0.008), (0.026, YP1 + 0.011)], 0, 0, 6))
	for zz in (-0.16, 0.16):
		gap.append (ycyl ([(0.040, YH - 0.002), (0.024, YP0 + 0.002)], 0, zz, 14))
	for zz in (-0.31, 0.31):
		gap.append (ycyl ([(0.030, 0.10), (0.030, YH + 0.008), (0.022, YH + 0.008), (0.022, YP0 + 0.002)], 0, zz, 14))
		gap.append (ycyl ([(0.045, 0.085), (0.045, 0.10), (0.030, 0.10)], 0, zz, 14))
	part.add (pl.uv_box (pl.join (*gap)), STEEL, 'release', smooth=40)
	# the bolt cutter on the housing's side, its cable down to a plug on the foot
	cut = pl.join (pl.rod ((0.105, 0.125, 0.0), (0.185, 0.125, 0.0), 0.030, n=14), pl.rod ((0.185, 0.125, 0.0), (0.200, 0.125, 0.0), 0.022, n=6))
	part.add (pl.uv_box (cut), YELLOW, 'cutter', smooth=40)
	part.add (pl.uv_box (pl.tube ([(0.155, 0.125, -0.028), (0.155, 0.125, -0.13), (0.150, 0.06, -0.20), (0.150, YT + 0.03, -0.27)], 0.008, n=6, bend=0.03)), DARK, 'cable', detail=True, lod=False)
	part.add (pl.uv_box (pl.box (0.035, 0.035, 0.05, (0.150, YT + 0.0175, -0.285), bevel=0.004)), DARK, 'cable', detail=True, lod=False)

	# markings: hazard stripes on the housing's sides, a stencil on the foot
	for sx in (-1, 1):
		o = (sx * 0.106, 0.085, -0.20 * sx)
		part.add (pl.decal_flat ('hazard', o, (0, 0, sx), (0, 1, 0), 0.05, width=0.40, lift=0.002) if sx > 0 else pl.decal_flat ('hazard', o, (0, 0, sx), (0, 1, 0), 0.05, width=0.40, lift=0.002), pl.DECAL, 'decals')
	part.add (pl.decal_flat ('txt_caution', (-0.13, YT, -0.415), (1, 0, 0), (0, 0, 1), 0.05, lift=0.003), pl.DECAL, 'decals')

	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), 0.3, up=(0, 0, 1))
	part.node ('side', 'side', (0, YN, 0), (0, 1, 0), 0.3, up=(0, 0, 1))
	part.hull ([(sx * (HW + 0.015), yy, sz_ * (HZ + 0.015)) for sx in (-1, 1) for sz_ in (-1, 1) for yy in (-0.03, YT)])
	part.hull ([(sx * 0.17, yy, sz_ * 0.40) for sx in (-1, 1) for sz_ in (-1, 1) for yy in (YT, YN - 0.012)])

	mass = 28.0
	return {
		'mass': mass, 'massRule': 'foot, frames and housing 20 kg, release head and bolt 8 kg',
		'cg': [0, 0.09, 0], 'inertia': 'auto',
		'drag': {'cw': 0.6, 'area': 0.07},
		'structure': {'loadFactor': 6},
		'separation': {'plane': [0, YN, 0], 'normal': [0, 1, 0], 'staysWith': 'mount', 'push': 2.0},
		'standoff': YN,
	}
