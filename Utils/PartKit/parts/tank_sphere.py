# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Spherical tank, 1.3 m: a bare metal pressure sphere carried in an open
cage between two 1.3 m joint rings, as landers and service stages carry
their tanks.

Built as such tanks are: two spun hemispheres welded at a girth land, a
flanged boss at each pole (outlet below, fill and vent above), a machined
girth ring with eight lugs, bipods of swaged tubes from the lugs to a box
ring frame under each joint ring; an outlet line with a valve down to a
bulkhead fitting on the aft frame, a pressurant line from a fitting on the
forward frame, a level-sensor harness. A big skin: shared tiling materials
only. An original, generic design.

Frame: the aft node at the origin, the forward node at z = 1.3; the
sphere's centre on the axis at z = 0.65.
"""

import math
import partlib as pl
import kitdefs as kd
import proplib as pp

D, L = 1.3, 1.3
RS = 0.585          # the sphere's outer radius [m]
ZC = L / 2

TYPE = {
	'type': 'tank_sphere', 'title': 'Spherical tank', 'category': 'Tanks', 'class': 'medium',
	'propellant': {'choices': ['kerosene', 'hydrogen', 'fusion'], 'default': 'hydrogen'},
	'makes': {'tank': {'fill': 0.96}},
}

# what the proportions and details were taken from (public domain, NASA; linked, not copied)
REFS = [
	('A spacecraft in assembly: three spherical propellant tanks in its structure', 'https://images.nasa.gov/details/PIA13923'),
	('A descent stage: spherical fuel tanks on their struts', 'https://images.nasa.gov/details/PIA11426'),
	('Spherical tanks being instrumented: weld lands, bosses', 'https://images.nasa.gov/details/GRC-1961-C-57509'),
]

def sizes ():
	return [{'id': '13', 'title': '1.3 m', 'diameter': D, 'length': L}]

SPHERE = pl.shared ('kit_metal', (0.93, 0.90, 0.84), 'sphere')          # titanium: a warm satin grey
LAND = pl.shared ('kit_metal', (0.74, 0.73, 0.71), 'weld_land')
METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PRIMER = pl.shared ('kit_skin', (0.50, 0.56, 0.30), 'primer')
TUBE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
LINE = pl.shared ('kit_metal', (1.05, 1.05, 1.08), 'line')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')
BLANKET = pl.shared ('kit_blanket', (1, 1, 1), 'blanket')

def build (part, sz, look):
	R, n = D / 2, kd.sides (D)
	k = pl.tiles_about (R)
	e = kd.RING_PROFILE[0]
	lip = kd.RING_PROFILE[-1][1]

	# the joint rings, each on a box ring frame (primed), open in the middle
	for z, up in ((0.0, True), (L, False)):
		s = 1 if up else -1
		ring, bolts = pl.joint_ring (D, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)
		box = [(R + e[0], z + s * e[1]), (R - 0.085, z + s * e[1]), (R - 0.085, z + s * 0.15), (R, z + s * 0.15), (R, z + s * lip)]
		part.add (pl.lathe (box if up else box[::-1], n, tiles=k, flip=True), PRIMER, 'frames', smooth=30)

	# the sphere: two hemispheres, a girth land, weld lands about the polar bosses
	ks = 2
	nr = 16
	prof = [(RS * math.sin (math.pi * i / nr), ZC - RS * math.cos (math.pi * i / nr)) for i in range (nr + 1)]
	prof[0] = (0.0, ZC - RS); prof[-1] = (0.0, ZC + RS)
	part.add (pl.lathe (prof, n, tiles=ks), SPHERE, 'sphere', smooth=60)
	gw, gh = 0.045, 0.014
	part.add (pl.lathe ([(RS - 0.002, ZC - gw - 0.02), (RS + gh, ZC - gw), (RS + gh, ZC + gw), (RS - 0.002, ZC + gw + 0.02)], n, tiles=ks), LAND, 'girth', smooth=30)
	def r_at (z): return math.sqrt (max (0.0, RS * RS - (z - ZC) ** 2))
	for s in (-1, 1):
		zp = ZC + s * RS
		# a weld land round the boss, the boss with its flange and bolt circle, a blind cap
		zl0, zl1 = ZC + s * RS * math.cos (math.radians (22)), ZC + s * RS * math.cos (math.radians (17))
		band = [(r_at (zl0) + 0.001, zl0), (r_at (zl0) + 0.006, zl0 + s * 0.004), (r_at (zl1) + 0.006, zl1 - s * 0.004), (r_at (zl1) + 0.001, zl1)]
		part.add (pl.lathe (band if s > 0 else band[::-1], n, tiles=ks, flip=(s > 0)), LAND, 'girth', smooth=40)
		boss = [(0.115, zp - s * 0.012), (0.115, zp + s * 0.010), (0.085, zp + s * 0.010), (0.085, zp + s * 0.034), (0.11, zp + s * 0.034), (0.11, zp + s * 0.050), (0.0, zp + s * 0.050)]
		part.add (pl.uv_box (pl.lathe (boss if s > 0 else boss[::-1], 24, flip=(s > 0))), METAL, 'bosses', smooth=30)
		part.add (pl.uv_box (pl.bolts_on_circle (0.098, 10, zp + s * 0.050, r=0.008, h=0.006, down=(s < 0))), METAL, 'boss_bolts', lod=False)

	# the cage: eight lugs on the girth ring, a bipod of swaged tubes from each to the frames above and below
	lugs, lug_bolts, struts = [], [], []
	RL = RS + gh + 0.028
	for i in range (8):
		az = 22.5 + 45.0 * i
		lugs.append (pl.rot (pl.join (pl.box (0.07, 0.085, 0.085, (RS + gh + 0.022, 0, ZC), bevel=0.006), pl.box (0.05, 0.016, 0.12, (RL, 0.030, ZC)), pl.box (0.05, 0.016, 0.12, (RL, -0.030, ZC))), 'z', az))
		lug_bolts.append (pl.rot (pl.join (*[pl.along (pl.bolt (0.011, 0.007), (RL, sy * 0.038, ZC + sz_ * 0.035), (RL, sy, ZC + sz_ * 0.035)) for sy in (-1, 1) for sz_ in (-1, 1)]), 'z', az))
		for s in (-1, 1):
			for da in (-15.0, 15.0):
				p0 = pp.V (pp.P (RL, az, ZC + s * 0.035))
				zf = (0.105 if s < 0 else L - 0.105)
				p1 = pp.V (pp.P (R - 0.045, az + da, zf))
				Ls = (p1 - p0).length
				struts.append (pl.along (pl.lathe ([(0.012, 0.0), (0.012, 0.045), (0.021, 0.10), (0.021, Ls - 0.10), (0.012, Ls - 0.045), (0.012, Ls)], 8, caps=(True, True)), p0, p1))
				# the frame's clevis
				lugs.append (pl.rot (pl.box (0.05, 0.05, 0.06, (R - 0.05, 0, zf + s * 0.01), bevel=0.004), 'z', az + da))
	part.add (pl.uv_box (pl.join (*lugs)), METAL, 'lugs', smooth=30, detail=True)
	part.add (pl.uv_box (pl.join (*lug_bolts)), METAL, 'lug_bolts', lod=False, detail=True)
	part.add (pl.uv_box (pl.join (*struts)), TUBE, 'struts', smooth=40, detail=True)

	# the outlet: from the lower boss through a shutoff valve to a bulkhead fitting on the aft frame (azimuth 270)
	zb = ZC - RS - 0.050
	out = [(0, 0, zb + 0.004), (0, 0, zb - 0.045), (0, -0.20, zb - 0.045 + 0.0), (0, -(R - 0.13), 0.075), (0, -(R - 0.088), 0.075)]
	out = [(0, 0, zb + 0.004), (0, 0, 0.060), (0, -0.30, 0.060), (0, -(R - 0.088), 0.075)]
	part.add (pl.uv_box (pl.tube (out, 0.028, n=10, bend=0.045)), LINE, 'lines', smooth=50, detail=True)
	valve = pl.join (pl.along (pl.lathe ([(0.028, -0.07), (0.05, -0.07), (0.05, -0.055), (0.04, -0.05), (0.052, -0.02), (0.052, 0.02), (0.04, 0.05), (0.05, 0.055), (0.05, 0.07), (0.028, 0.07)], 10), (0, -0.20, 0.060), (0, -1, 0.060)),
		pl.along (pl.lathe ([(0.022, 0.03), (0.03, 0.045), (0.03, 0.12), (0.0, 0.12)], 8), (0, -0.20, 0.060), (1, -0.20, 0.060)))
	part.add (pl.uv_box (valve), METAL, 'valves', smooth=40, detail=True)
	fit = pl.along (pl.lathe ([(0.055, -0.004), (0.055, 0.014), (0.036, 0.014), (0.036, 0.032), (0.028, 0.032)], 10), (0, -(R - 0.085), 0.075), (0, 0, 0.075))
	part.add (pl.uv_box (fit), METAL, 'valves', smooth=30, detail=True)
	# the pressurant line: from a fitting on the forward frame (azimuth 90) to the upper boss; a vent stub beside it
	zt = ZC + RS + 0.050
	prs = [(0, R - 0.088, L - 0.075), (0, 0.24, L - 0.060), (0.0, 0.035, L - 0.060), (0.0, 0.035, zt - 0.004)]
	part.add (pl.uv_box (pl.tube (prs, 0.013, n=8, bend=0.04)), LINE, 'lines', smooth=50, detail=True)
	fit2 = pl.along (pl.lathe ([(0.036, -0.004), (0.036, 0.012), (0.022, 0.012), (0.022, 0.028), (0.013, 0.028)], 8), (0, R - 0.085, L - 0.075), (0, 0, L - 0.075))
	part.add (pl.uv_box (fit2), METAL, 'valves', smooth=30, detail=True)
	vent = pl.join (pl.rod ((-0.04, -0.03, zt - 0.004), (-0.04, -0.03, zt + 0.045), 0.016, n=8), pl.along (pl.lathe ([(0.024, 0), (0.024, 0.022), (0.0, 0.022)], 6), (-0.04, -0.03, zt + 0.040), (-0.04, -0.03, zt + 1)))
	part.add (pl.uv_box (vent), METAL, 'valves', smooth=30, detail=True)
	# the level sensor's harness: from a connector on the girth ring (azimuth 0) up a strut's line to the forward frame
	con = pl.along (pl.lathe ([(0.022, 0), (0.022, 0.03), (0.015, 0.03), (0.015, 0.05)], 8), (RS + gh - 0.002, 0, ZC), (RS + 1, 0, ZC))
	part.add (pl.uv_box (con), METAL, 'valves', smooth=30, detail=True)
	h = [(RS + gh + 0.05, 0, ZC), (RS + gh + 0.075, 0, ZC + 0.03), (RS + 0.06, 0.0, ZC + 0.30), (R - 0.10, 0.0, L - 0.16), (R - 0.092, 0.0, L - 0.11)]
	part.add (pl.uv_box (pl.tube (h, 0.008, n=6, bend=0.04)), DARK, 'harness', detail=True)
	part.add (pl.uv_box (pl.box (0.035, 0.07, 0.05, (R - 0.105, 0, L - 0.105), bevel=0.004)), DARK, 'harness', detail=True)

	# markings
	part.add (pl.decal_cyl ('txt_caution', r_at (ZC + 0.16) , ZC + 0.16, 0.05, 250.0, lift=0.004, R1=r_at (ZC + 0.21)), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_vent', r_at (ZC + 0.40), ZC + 0.40, 0.04, 200.0, lift=0.004, R1=r_at (ZC + 0.44)), pl.DECAL, 'decals')

	# nodes, the collision shape (the cage's envelope), the propellant volume
	part.node ('fwd', 'stack', (0, 0, L), (0, 0, 1), D, up=(0, 1, 0))
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), D, up=(0, 1, 0))
	part.hull_lathe ([(R + 0.008, 0.0), (R + 0.008, L)], 24)
	ri = RS - 0.006
	vp = [(ri * math.sin (math.pi * i / 16), ZC - ri * math.cos (math.pi * i / 16)) for i in range (17)]
	vp[0] = (0.0, ZC - ri); vp[-1] = (0.0, ZC + ri)
	part.volume ('tank', pl.lathe (vp, 32))

	# the numbers: the sphere's wall at 9 kg/m2, bosses and lines 6 kg, the cage (two ring frames, girth ring, 32 tubes) 30 kg
	area = 4 * math.pi * RS * RS
	mass = round ((area * 9.0 + 6.0 + 30.0) / 5.0) * 5.0
	return {
		'mass': mass, 'massRule': 'sphere wall %.1f m2 x 9 kg/m2 + bosses and lines 6 kg + cage 30 kg' % area,
		'cg': [0, 0, pl.rnd (ZC)], 'inertia': 'auto',
		'drag': {'cw': 0.6, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 6},
	}
