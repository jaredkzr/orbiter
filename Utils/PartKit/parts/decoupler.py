# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Stack decoupler: two frames held by a clamp band at the separation
plane, the standard joint ring at both ends; one per ladder diameter of
the first kit.

Built as separation systems are: a lower and an upper frame (short
stiffened shells), a tensioned V-band over their meeting flanges with bolt
cutter housings at its joints, pusher springs in cups inside, an umbilical
plug bridging the plane. Shared tiling materials and decal quads.
"""

import math
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'decoupler', 'title': 'Stack decoupler', 'category': 'Structure', 'class': 'small',
	'makes': {'joint': {'separable': True, 'push': 1.0}, 'step': 'separate'},
}

REFS = [
	('Spacecraft separation clamp band (Marman band) being fitted', 'https://images.nasa.gov/details/KSC-97PC1374'),
	('Payload attach fitting and clamp band, Delta II', 'https://images.nasa.gov/details/KSC-04pd1466'),
	('Orion stage adapter: ring frames and bolt circles', 'https://images.nasa.gov/details/KSC-20200714-PH-KLS01_0027'),
]

H = 0.26   # the decoupler's height [m]

def sizes ():
	return [{'id': '%02d' % round (d * 10), 'title': '%.1f m' % d, 'diameter': d, 'length': H} for d in (1.3, 2.0, 3.0)]

METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
FRAME = pl.shared ('kit_stiffened', (0.36, 0.37, 0.38), 'frame')
BAND = pl.shared ('kit_metal', (0.80, 0.78, 0.72), 'band')
INSIDE = pl.shared ('kit_skin', (0.50, 0.56, 0.30), 'primer')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')
YELLOW = pl.shared ('kit_skin', (0.80, 0.56, 0.05), 'yellow')

def build (part, sz, look):
	d = sz['diameter']
	R, n = d / 2, kd.sides (d)
	k = pl.tiles_about (R)
	lip = kd.RING_PROFILE[-1][1]
	zs = H / 2
	for z, up in ((0.0, True), (H, False)):
		ring, bolts = pl.joint_ring (d, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)
	# the two frames, their flanges meeting at the separation plane under the clamp band
	part.add (pl.lathe ([(R, lip), (R, zs - 0.034)], n, tiles=k), FRAME, 'frames')
	part.add (pl.lathe ([(R, zs + 0.034), (R, H - lip)], n, tiles=k), FRAME, 'frames')
	band = [(R, zs - 0.034), (R + 0.012, zs - 0.028), (R + 0.020, zs - 0.012), (R + 0.020, zs + 0.012), (R + 0.012, zs + 0.028), (R, zs + 0.034)]
	part.add (pl.lathe (band, n, tiles=k), BAND, 'band', smooth=50)
	# inside: the frames' wall, the flange pair at the plane
	Ri = R + kd.RING_PROFILE[0][0]
	inner = [(Ri, H - 0.025), (R - 0.022, H - 0.025), (R - 0.022, zs + 0.012), (R - 0.07, zs + 0.012), (R - 0.07, zs - 0.012), (R - 0.022, zs - 0.012), (R - 0.022, 0.025), (Ri, 0.025)]
	part.add (pl.lathe (inner, n, tiles=k), INSIDE, 'inside', smooth=30)
	# bolt cutter housings on the band's joints, each with its cable stub
	nh = 4 if d < 1.9 else 6 if d < 2.9 else 8
	def housing (i, a):
		b = pl.box (0.060, 0.11, 0.075, (R + 0.040, 0, zs), bevel=0.008)
		c = pl.rod ((R + 0.040, -0.085, zs), (R + 0.040, 0.085, zs), 0.014, n=8)
		return pl.join (b, c)
	part.add (pl.uv_box (pl.ring_of (nh, housing, a0=180.0 / n)), DARK, 'housings', smooth=30, detail=True)
	def cable (i, a):
		return pl.tube ([(R + 0.045, 0.0, zs - 0.035), (R + 0.045, 0.0, zs - 0.085), (R + 0.004, 0.0, zs - 0.10)], 0.008, n=6, bend=0.02)
	part.add (pl.uv_box (pl.ring_of (nh, cable, a0=180.0 / n)), DARK, 'cables', detail=True, lod=False)
	# pusher springs in cups, inside the lower frame
	def spring (i, a):
		cup = pl.lathe ([(0.034, 0.0), (0.034, 0.075), (0.026, 0.075), (0.026, 0.012)], 12, caps=(True, False))
		rod_ = pl.lathe ([(0.014, 0.012), (0.014, 0.10), (0.022, 0.10), (0.022, 0.112), (0.0, 0.112)], 10)
		return pl.move (pl.join (cup, rod_), (R - 0.105, 0, zs - 0.012 - 0.075))
	part.add (pl.uv_box (pl.ring_of (nh, spring, a0=180.0 / n + 180.0 / nh)), METAL, 'springs', lod=False)
	# the umbilical plug across the plane (azimuth 90)
	plug = pl.join (pl.box (0.12, 0.05, 0.10, (0, R + 0.022, zs + 0.085), bevel=0.006), pl.box (0.10, 0.045, 0.05, (0, R + 0.020, zs - 0.07), bevel=0.006))
	part.add (pl.uv_box (plug), DARK, 'housings', smooth=30, detail=True)
	# markings: hazard stripes on the lower frame beside each housing, arrows to the plane
	hz = zs - 0.034 - 0.060
	for i in range (nh):
		az = 180.0 / n + 360.0 * i / nh + 360.0 / nh / 2
		part.add (pl.decal_cyl ('hazard', R, max (lip + 0.004, hz), 0.05, az, width=min (0.6, 2 * math.pi * R / nh * 0.5), lift=0.003), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_caution', R, zs + 0.045, 0.04, 20.0, lift=0.003), pl.DECAL, 'decals')

	part.node ('fwd', 'stack', (0, 0, H), (0, 0, 1), d, up=(0, 1, 0))
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), d, up=(0, 1, 0))
	part.hull_lathe ([(R + 0.012, 0.0), (R + 0.012, H)], 24)
	mass = round (20.0 * d * d)   # (a frame pair, band and springs: about 20 kg per square metre of diameter squared)
	return {
		'mass': mass, 'massRule': '20 kg x diameter squared',
		'cg': [0, 0, pl.rnd (H / 2)], 'inertia': 'auto',
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 6},
		'separation': {'plane': [0, 0, pl.rnd (zs)], 'staysWith': 'aft', 'push': 1.0},
	}
