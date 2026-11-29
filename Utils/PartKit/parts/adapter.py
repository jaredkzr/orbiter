# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Interstage adapter: a hollow conical shell from one ladder diameter down
to the next (3.0 to 2.0 m, 2.0 to 1.3 m), long enough to house the vacuum
bell of the stage above; the standard joint ring at both ends.

Built as interstages are: a stiffened skin (external hat stringers, one to
a side) between two end frames, ring frames inside, the wall in primer;
outside a cable tunnel in line with the tanks', an access door, two vent
ports. Open at both ends: the upper stage's engine hangs into it and pulls
out at separation (the decoupler sits on its forward ring). A big skin:
shared tiling materials and decal quads.
"""

import math
import partlib as pl
import kitdefs as kd
import structlib as sl

TYPE = {
	'type': 'adapter', 'title': 'Interstage adapter', 'category': 'Structure', 'class': 'medium',
	'surface': 'host',
	'hollow': True,
}

# what the proportions and details were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Launch vehicle stage adapter moved: a conical shell in primer, end frames', 'https://images.nasa.gov/details/MSFC-1701239'),
	('Stage adapter on its transporter: a short conical ring structure, flanges', 'https://images.nasa.gov/details/MSFC-1700823'),
	('Launch vehicle stage adapter in build: panels, frames and stringers from inside', 'https://images.nasa.gov/details/MSFC-1501362'),
	('Delta II interstage lifted for mating: painted shell, access doors', 'https://images.nasa.gov/details/VAFB-20180612-PH_MNM01_0042'),
	('Delta II interstage hoisted up the tower', 'https://images.nasa.gov/details/VAFB-20180612-PH_MNM01_0060'),
]

WALL = 0.025     # the skin, to its inner surface [m]

def sizes ():
	return [
		{'id': '30x20', 'title': '3.0 to 2.0 m', 'diameter': 3.0, 'diameterFwd': 2.0, 'length': 2.6},
		{'id': '20x13', 'title': '2.0 to 1.3 m', 'diameter': 2.0, 'diameterFwd': 1.3, 'length': 1.8},
	]

WHITE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PRIMER = pl.shared ('kit_stiffened', (0.62, 0.60, 0.22), 'primer')
FRAME = pl.shared ('kit_metal', (0.66, 0.66, 0.30), 'frame_primer')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')

def build (part, sz, look):
	d0, d1, L = sz['diameter'], sz['diameterFwd'], sz['length']
	R0, R1 = d0 / 2, d1 / 2
	n = kd.sides (d0)                     # (the shell has the larger end's sides all along; the small ring its own)
	lip = kd.RING_PROFILE[-1][1]
	fl = kd.RING_PROFILE[0][0]            # the ring flange's inner edge, from the skin line
	za, zb = lip, L - lip                 # the cone runs between the rings' lips
	def rf (z): return R0 + (R1 - R0) * min (max ((z - za) / (zb - za), 0.0), 1.0)
	k = pl.tiles_about ((R0 + R1) / 2)

	for z, up, d in ((0.0, True, d0), (L, False, d1)):
		ring, bolts = pl.joint_ring (d, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)
	# the end frames: a doubler band over each end of the cone (the forward one also covers the change of
	# sides to the smaller ring's)
	bw = 0.085
	part.add (sl.band (rf, za - 0.004, za + bw, n, k), METAL, 'end_frames', smooth=30)
	part.add (sl.band (rf, zb - bw, zb + 0.004, n, k), METAL, 'end_frames', smooth=30)
	# the skin with its stringers, in quarters (as the tanks' skirts), in two tiers spliced at a mid frame:
	# a doubler band with a rivet row each side. The skin material's weld seam (every 2 m along v) is put
	# under the band
	zm = (za + zb) / 2
	mw = 0.06
	slant = math.hypot (1.0, (R0 - R1) / (zb - za))
	for (z0, z1) in ((za + bw - 0.01, zm - mw + 0.01), (zm + mw - 0.01, zb - bw + 0.01)):
		v0 = 1.0 - (zm - z0) * slant / pl.T
		for q in range (4):
			part.add (sl.stringer_cone (rf, z0, z1, n, k, q * n // 4, (q + 1) * n // 4, v0=v0), WHITE, 'skin', smooth=30)
	part.add (sl.band (rf, zm - mw, zm + mw, n, k, proud=0.010), METAL, 'end_frames', smooth=30)
	for dz in (-0.032, 0.032):
		part.add (pl.uv_box (pl.bolts_on_circle ((rf (zm + dz) + 0.010) * math.cos (math.pi / n), n, zm + dz, r=0.006, h=0.004, outward=True, a0=180.0 / n)), METAL, 'frame_rivets', lod=False)

	# inside: the wall in primer, three ring frames, the end flanges
	def ri (z): return rf (z) - WALL
	part.add (pl.lathe ([(R1 + fl, L - 0.025), (ri (zb), L - 0.025), (ri (za), 0.025), (R0 + fl, 0.025)], n, tiles=k), PRIMER, 'inside')
	nf = 3 if L > 2.2 else 2
	for j in range (nf):
		zf = za + (zb - za) * (j + 1) / (nf + 1)
		r = ri (zf)
		# (a Z frame: a web standing in from the wall, a cap flange)
		part.add (pl.lathe ([(r + 0.004, zf + 0.02), (r - 0.075, zf + 0.02), (r - 0.075, zf + 0.055), (r - 0.085, zf + 0.055), (r - 0.085, zf + 0.008), (r + 0.004, zf + 0.008)], n, tiles=k), FRAME, 'frames', smooth=30, lod=(j == 0))

	# outside: the cable tunnel in line with the tanks' (azimuth 90), strapped
	zr0, zr1 = za + bw + 0.03, zb - bw - 0.03
	part.add (sl.raceway (rf, zr0, zr1), WHITE, 'raceway', smooth=20)
	ns = max (2, int (round ((zr1 - zr0 - 0.5) / 0.7)) + 1)
	part.add (sl.straps (rf, [zr0 + 0.25 + (zr1 - zr0 - 0.5) * i / (ns - 1) for i in range (ns)]), METAL, 'straps', detail=True, lod=False)
	# an access door, two vent ports, an umbilical plate
	zd = za + 0.30 * (zb - za)
	dr, bl = sl.door (rf, zd, 135.0, 0.50, 0.40)
	part.add (dr, METAL, 'doors', smooth=30)
	part.add (bl, METAL, 'door_bolts', lod=False)
	zv = za + 0.72 * (zb - za)
	part.add (pl.join (sl.port (rf, zv, 250.0, 0.055), sl.port (rf, zv, 70.0, 0.055)), METAL, 'ports', detail=True)
	umb = pl.join (pl.box (0.30, 0.22, 0.06, (0, 0, 0.03), bevel=0.01),
		pl.along (pl.lathe ([(0.04, 0), (0.04, 0.045), (0.027, 0.045), (0.027, 0.06), (0, 0.06)], 12), (-0.07, 0, 0.06), (-0.07, 0, 1)),
		pl.along (pl.lathe ([(0.04, 0), (0.04, 0.045), (0.027, 0.045), (0.027, 0.06), (0, 0.06)], 12), (0.07, 0, 0.06), (0.07, 0, 1)))
	zu = za + 0.22 * (zb - za)
	part.add (pl.uv_box (sl.on_skin (umb, rf, 200.0, zu, lift=-0.012)), DARK, 'fittings', smooth=30, detail=True)

	# markings: on the door, and on a placard under the vent
	part.add (pl.decal_cyl ('txt_caution', rf (zd - 0.03), zd - 0.03, 0.06, 135.0, lift=0.031, R1=rf (zd + 0.03)), pl.DECAL, 'decals')
	pc, _ = sl.door (rf, zv - 0.17, 250.0, 0.30, 0.10, proud=0.027, m=4, rows=1)
	part.add (pc, WHITE, 'placards', smooth=30, detail=True)
	part.add (pl.decal_cyl ('txt_vent', rf (zv - 0.20), zv - 0.20, 0.06, 250.0, lift=0.030, R1=rf (zv - 0.14)), pl.DECAL, 'decals')

	part.node ('fwd', 'stack', (0, 0, L), (0, 0, 1), d1, up=(0, 1, 0))
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), d0, up=(0, 1, 0))
	part.hull_lathe ([(R0 + 0.012, 0.0), (R0 + 0.012, lip), (R1 + 0.012, L)], 24)
	part.hull ([(x, rf (z) + y, z) for x in (-0.11, 0.11) for z in (zr0 + 0.1, zr1 - 0.1) for y in (-0.05, 0.065)])

	# the numbers: mass = the shell's area x 14 kg/m2 (skin, stringers, frames) + 5 % fittings
	area = math.pi * (R0 + R1) * math.hypot (L, R0 - R1)
	mass = round (area * 14.0 * 1.05 / 5.0) * 5.0
	return {
		'mass': mass, 'massRule': 'shell area %.1f m2 x 14 kg/m2 + 5 %% fittings' % area,
		'cg': [0, 0, pl.rnd (L * (R0 + 2 * R1) / (3 * (R0 + R1)), 3)], 'inertia': 'auto',
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * R0 * R0, 3)},
		'structure': {'loadFactor': 6},
		'inside': {'clearRadiusAft': pl.rnd (R0 + fl - 0.01, 3), 'clearRadiusFwd': pl.rnd (R1 + fl - 0.01, 3), 'length': L},
	}
