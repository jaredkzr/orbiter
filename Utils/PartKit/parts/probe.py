# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Probe core ring: the uncrewed command unit of a stack, in two diameters
(1.3 and 2.0 m). A short ring between two standard joint rings, in the
manner of launchers' instrument units: a white painted skin with flush
access doors, two mirror radiators, patch antennas, blade antennas, two
star trackers and an umbilical plate; inside, on a blanket-covered deck,
the equipment stands against the wall on cold plates (computers, power
units, batteries, an inertial platform's sphere, two gas bottles) with a
harness ring above it. The top is open, as an instrument unit's is: the
part above closes it.

Shared tiling materials only (no baked sheet): geometry, tints, decals.
"""

import math
from mathutils import Matrix
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'probe', 'title': 'Probe core ring', 'category': 'Command', 'class': 'medium',
	'makes': {
		'control': {'crew': 0},
		'camera': {'view': 'nav'},
	},
}

# what the construction was taken from (public domain, NASA; linked, not copied)
REFS = [
	('Saturn instrument units in assembly: a short ring, equipment on cold plates inside', 'https://images.nasa.gov/details/6759444'),
	('Saturn V instrument unit: the outer skin, access door, umbilical plate, antennas', 'https://images.nasa.gov/details/6861934'),
	('Instrument unit on its stage: proportions of the ring in the stack', 'https://images.nasa.gov/details/6755795'),
	('Instrument unit lowered onto the third stage', 'https://images.nasa.gov/details/6974207'),
	('Saturn V instrument unit: what the ring carries (drawing)', 'https://images.nasa.gov/details/0100984'),
]

def sizes ():
	return [{'id': '13', 'title': '1.3 m', 'diameter': 1.3, 'length': 0.36},
		{'id': '20', 'title': '2.0 m', 'diameter': 2.0, 'length': 0.42}]

METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
SKIN = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'skin')
DOOR = pl.shared ('kit_skin', (0.86, 0.87, 0.88), 'door')
RADIATOR = pl.shared ('kit_metal', (1.25, 1.27, 1.32), 'radiator')
WALL = pl.shared ('kit_stiffened', (0.80, 0.82, 0.80), 'wall')
DECK = pl.shared ('kit_blanket', (1.0, 0.90, 0.66), 'deck')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')
BLACK = pl.shared ('kit_composite', (0.45, 0.45, 0.48), 'black')
GREY = pl.shared ('kit_skin', (0.55, 0.57, 0.60), 'grey')
CREAM = pl.shared ('kit_skin', (0.84, 0.80, 0.68), 'dielectric')
GOLD = pl.shared ('kit_skin', (0.95, 0.72, 0.30), 'gold')
BOXW = pl.shared ('kit_skin', (0.88, 0.89, 0.90), 'box_white')
BOXK = pl.shared ('kit_skin', (0.13, 0.14, 0.16), 'box_black')
PLATE = pl.shared ('kit_metal', (0.80, 0.82, 0.85), 'plate')

# a blade's or a box's own axes to the part's: (radial out, up the axis, tangential)
RAD = Matrix (((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))

def build (part, sz, look):
	d, H = sz['diameter'], sz['length']
	R, n = d / 2, kd.sides (d)
	k = pl.tiles_about (R)
	lip = kd.RING_PROFILE[-1][1]
	big = d > 1.5
	for z, up in ((0.0, True), (H, False)):
		ring, bolts = pl.joint_ring (d, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)
	part.add (pl.lathe ([(R, lip), (R, H - lip)], n, tiles=k), SKIN, 'skin')

	def at (bm, az): return pl.rot (bm, 'z', az)
	def plate (az, w, z0, z1, h=0.004):
		"""a curved plate on the skin, centred at the azimuth"""
		half = math.degrees (w / 2 / R)
		seg = max (2, math.ceil (2 * half / (360.0 / n)))
		return pl.lathe ([(R - 0.002, z0), (R + h, z0 + 0.003), (R + h, z1 - 0.003), (R - 0.002, z1)], seg, tiles=k, a0=az - half, a1=az + half)
	def studs (az, w, z0, z1, m=0.022, h=0.004, nx=2):
		"""bolt heads inside a plate's corners (and along its long edges)"""
		half = math.degrees ((w / 2 - m) / R)
		out = []
		for i in range (nx):
			a = az - half + 2 * half * i / (nx - 1)
			for z in (z0 + m, z1 - m):
				out.append (at (pl.move (pl.rot (pl.bolt (0.006, 0.004), 'y', 90), (R + h, 0, z)), a))
		return pl.uv_box (pl.join (*out))

	# ---- outside: access doors, radiators, patch antennas
	z0, z1 = lip + 0.022, H - lip - 0.022
	dw, rw = (0.46, 0.52) if big else (0.36, 0.40)
	bolts = []
	for az in (90.0, 262.0):
		part.add (plate (az, dw, z0, z1), DOOR, 'doors', smooth=30)
		bolts.append (studs (az, dw, z0, z1, nx=4))
	for az in (0.0, 180.0):
		part.add (plate (az, rw, z0 - 0.008, z1 + 0.008, 0.007), RADIATOR, 'radiators', smooth=30)
		bolts.append (studs (az, rw + 0.05, z0 - 0.008, z1 + 0.008, m=0.012, h=0.002, nx=2))
		# (a frame's two rails beside the mirror)
		for s in (-1, 1):
			part.add (plate (az + s * math.degrees ((rw / 2 + 0.014) / R), 0.026, z0 - 0.012, z1 + 0.012, 0.004), PLATE, 'frames', smooth=30)
	zc = H / 2
	for az in (33.0, 150.0, 212.0, 337.0):
		part.add (plate (az, 0.12, zc - 0.06, zc + 0.06, 0.010), CREAM, 'antennas', smooth=30)
		bolts.append (studs (az, 0.12, zc - 0.06, zc + 0.06, m=0.013, h=0.010))
	part.add (pl.join (*bolts), METAL, 'studs', lod=False)

	# ---- the umbilical plate (azimuth 300): a machined plate, capped connectors
	ub = pl.box (0.028, 0.26, 0.15, (R + 0.011, 0, zc), bevel=0.004)
	part.add (pl.uv_box (at (ub, 300.0)), PLATE, 'umbilical', smooth=30)
	cs = []
	for y, z, r in ((-0.085, 0.03, 0.022), (-0.03, 0.03, 0.022), (0.03, 0.03, 0.022), (0.09, 0.02, 0.030), (-0.07, -0.035, 0.016), (-0.025, -0.035, 0.016), (0.02, -0.035, 0.016)):
		c = pl.lathe ([(r, 0.0), (r, 0.020), (r * 0.8, 0.024), (0.0, 0.024)], 10)
		cs.append (pl.move (pl.rot (c, 'y', 90), (R + 0.025, y, zc + z)))
	part.add (pl.uv_box (at (pl.join (*cs), 300.0)), DARK, 'connectors', smooth=40, detail=True, lod=False)

	# ---- star trackers (two): a housing on a bracket, a baffle looking up and out
	def tracker (az):
		hs = pl.box (0.085, 0.10, 0.11, (R + 0.050, 0, zc - 0.01), bevel=0.006)
		ft = pl.box (0.012, 0.14, 0.15, (R + 0.006, 0, zc - 0.01), bevel=0.003)
		e = (math.cos (math.radians (35.0)), 0.0, math.sin (math.radians (35.0)))
		p0 = (R + 0.065, 0.0, zc + 0.02)
		p1 = tuple (p0[i] + e[i] * 0.15 for i in range (3))
		p2 = tuple (p0[i] + e[i] * 0.02 for i in range (3))
		baffle = pl.rod (p0, p1, 0.034, 14, r2=0.052, caps=False)
		inner = pl.lathe ([(0.050, 0.15), (0.032, 0.0)], 14)     # (the baffle's inside, and its dark floor)
		inner = pl.along (pl.join (inner, pl.lathe ([(0.033, 0.02), (0.0, 0.02)], 14)), p0, p1)
		return at (pl.uv_box (pl.join (hs, ft)), az), at (pl.uv_box (baffle), az), at (pl.uv_box (inner), az)
	for az in (56.0, 236.0):
		a, b, c = tracker (az)
		part.add (a, PLATE, 'trackers', smooth=30, detail=True)
		part.add (b, GREY, 'tracker_baffles', smooth=50, detail=True)
		part.add (c, BLACK, 'tracker_baffles', smooth=50, detail=True, lod=False)

	# ---- blade antennas (two): a swept blade on a small foot
	def blade (az):
		b = pl.prism ([(0.0, -0.055), (0.0, 0.050), (0.085, 0.015), (0.115, -0.020), (0.115, -0.045)], 0.008)
		b = pl.transform (pl.move (b, (0, 0, -0.004)), RAD)
		ft = pl.box (0.010, 0.05, 0.15, (0.004, 0, -0.003), bevel=0.003)
		return at (pl.uv_box (pl.move (pl.join (b, ft), (R, 0, zc))), az)
	for az in (122.0, 318.0):
		part.add (blade (az), DOOR, 'blades', smooth=30, detail=True)

	# ---- inside: the wall, a blanket-covered deck, the equipment on its cold plates, the harness
	Ri = R + kd.RING_PROFILE[0][0]
	Rw = R - 0.022
	part.add (pl.lathe ([(Ri, H - 0.025), (Rw, H - 0.025), (Rw, 0.025), (Ri, 0.025)], n, tiles=k), WALL, 'wall', smooth=30)
	zd = 0.034
	part.add (pl.uv_box (pl.lathe ([(Ri, 0.025), (Ri, zd), (0.0, zd)], n)), DECK, 'deck', smooth=30)
	part.add (pl.uv_box (pl.lathe ([(0.0, 0.026), (Ri + 0.002, 0.026)], n)), DARK, 'deck_under', smooth=30, lod=False)
	# (the equipment: (kind, tangential width, radial depth, height) about the wall, deterministic)
	kinds = [('dark', 0.26, 0.17, 0.20), ('metal', 0.20, 0.15, 0.15), ('grey', 0.30, 0.18, 0.22), ('sphere', 0.22, 0.0, 0.0), ('dark', 0.18, 0.14, 0.18), ('metal', 0.28, 0.16, 0.13),
		('bottle', 0.20, 0.0, 0.0), ('grey', 0.22, 0.16, 0.19), ('dark', 0.30, 0.15, 0.16), ('metal', 0.18, 0.17, 0.21), ('bottle', 0.20, 0.0, 0.0), ('grey', 0.26, 0.14, 0.14),
		('dark', 0.22, 0.18, 0.21), ('metal', 0.24, 0.15, 0.17), ('grey', 0.18, 0.16, 0.20), ('dark', 0.28, 0.16, 0.15), ('metal', 0.22, 0.17, 0.19), ('grey', 0.24, 0.15, 0.22)]
	hmax = H - 0.10 - zd                  # (a capsule's shield dips into the ring from above)
	room = 2 * math.pi * (Rw - 0.10)
	nb = 0
	while nb < len (kinds) and sum (kd_[1] + 0.07 for kd_ in kinds[:nb + 1]) <= room: nb += 1
	gap = (room - sum (kd_[1] for kd_ in kinds[:nb])) / nb
	groups = {'dark': [], 'metal': [], 'grey': [], 'gold': [], 'plates': [], 'feet': []}
	s = 0.0
	for kind, w, dp, h in kinds[:nb]:
		az = math.degrees ((s + w / 2) / (Rw - 0.10)) + 12.0
		s += w + gap
		if kind == 'sphere':
			r = min (0.105, hmax / 2 - 0.01)
			groups['gold'].append (at (pl.sphere (r, (Rw - 0.035 - r, 0, zd + 0.035 + r), 20, 10), az))
			groups['feet'].append (at (pl.move (pl.lathe ([(r * 0.8, zd), (r * 0.8, zd + 0.02), (r * 0.5, zd + 0.05)], 12), (Rw - 0.035 - r, 0, 0)), az))
			continue
		if kind == 'bottle':
			r = min (0.085, hmax / 2 - 0.01)
			groups['metal'].append (at (pl.sphere (r, (Rw - 0.03 - r, 0, zd + 0.03 + r), 18, 9), az))
			groups['feet'].append (at (pl.move (pl.lathe ([(r * 0.7, zd), (r * 0.7, zd + 0.04)], 10), (Rw - 0.03 - r, 0, 0)), az))
			continue
		h = min (h, hmax)
		rc = Rw - 0.022 - dp / 2
		groups[kind].append (at (pl.box (dp, w, h, (rc, 0, zd + 0.018 + h / 2), bevel=0.006), az))
		groups['plates'].append (at (pl.box (dp + 0.03, w + 0.03, 0.018, (rc, 0, zd + 0.009)), az))
		# (a connector row on the box's inner face)
		for j in range (3):
			c = pl.lathe ([(0.013, 0.0), (0.013, 0.018), (0.0, 0.018)], 8)
			groups['feet'].append (at (pl.move (pl.rot (c, 'y', -90), (rc - dp / 2, (j - 1) * w * 0.28, zd + 0.018 + h * 0.72)), az))
	for name, mat in (('dark', BOXK), ('metal', BOXW), ('grey', GREY), ('gold', GOLD), ('plates', PLATE), ('feet', BLACK)):
		if groups[name]: part.add (pl.uv_box (pl.join (*groups[name])), mat, 'equip_' + name, smooth=40, lod=name not in ('feet', 'plates'))
	# the harness: a cable ring over the equipment, clipped to the wall, and one along the deck
	hz = min (H - 0.060, zd + hmax + 0.045)
	part.add (pl.uv_box (pl.join (pl.torus (Rw - 0.022, 0.014, n, 6, hz), pl.torus (Rw - 0.050, 0.010, n, 6, hz - 0.004), pl.torus (Rw - 0.26, 0.012, n, 6, zd + 0.012))), BLACK, 'harness', smooth=50, lod=False)
	clips = pl.ring_of (12, lambda i, a: pl.box (0.050, 0.03, 0.045, (Rw - 0.022, 0, hz)), a0=15.0)
	part.add (pl.uv_box (clips), PLATE, 'equip_plates', smooth=30, lod=False)

	# ---- markings
	part.add (pl.decal_cyl ('txt_caution', R + 0.004, zc + 0.02, 0.035, 283.0, lift=0.003), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('arrow', R, zc - 0.02, 0.04, 20.0 if big else 27.0, lift=0.003), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_nostep', R + 0.007, zc - 0.02, 0.035, 180.0, lift=0.003), pl.DECAL, 'decals')

	part.node ('fwd', 'stack', (0, 0, H), (0, 0, 1), d, up=(0, 1, 0))
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), d, up=(0, 1, 0))
	part.view ('nav', (0.0, R + 0.08, zc), (0.0, 0.0, 1.0))
	part.hull_lathe ([(R + 0.012, 0.0), (R + 0.012, H)], 24)
	mass = round (60.0 + 45.0 * d * d)     # (avionics, batteries and reaction wheels 60 kg; the ring, deck and harness with the diameter)
	return {
		'mass': mass, 'massRule': 'avionics 60 kg + 45 kg x diameter squared',
		'cg': [0, 0, pl.rnd (H / 2)], 'inertia': 'auto',
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 8},
		'control': {'crew': 0, 'power': 'battery'},
	}
