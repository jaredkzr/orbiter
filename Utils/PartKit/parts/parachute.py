# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Parachute pack: a canister on the 0.9 m ring (a crew pod's forward ring)
holding one round canopy 20 m across.

Packed: a canister with a real wall (the canopy's bay inside it, a bridle
post on its floor), a domed cover held by a clamp band with its release
housings, a harness plug, stencils. Deployed (animation `deploy`, 0 packed
to 1 open; the mesh is modelled open): the cover leaves, a single riser
runs from the bridle post to the confluence, 24 suspension lines from there
to the skirt of a gored canopy in orange and white with a vent at its
crown, its skirt scalloped between the lines.

The canopy, lines, riser and cover are scale components (about the bridle
post: first stretched out along the axis as a streamer, then opened), and
are flagged as detail: the collision hull is the canister. Shared tiling
materials and decal quads.
"""

import math
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'parachute', 'title': 'Parachute pack', 'category': 'Aero', 'class': 'medium',
	'makes': {'dragElement': {'channel': 'anim:deploy'}, 'animation': {'id': 'deploy', 'initial': 1, 'start': 0, 'duration': 4.0},
		'action': {'id': 'chute', 'label': 'Deploy parachute', 'key': 'P', 'do': {'set': 'deploy', 'value': 1}, 'event': 'CHUTE', 'once': True},
		'step': 'deploy'},
}

REFS = [
	('Forward Bay Cover jettison test at the Space Environments Complex', 'https://images.nasa.gov/details/GRC-2024-C-13918'),
	('KSC-2013-4356', 'https://images.nasa.gov/details/KSC-2013-4356'),
	('KSC-2013-4357', 'https://images.nasa.gov/details/KSC-2013-4357'),
	('KSC-2013-4365', 'https://images.nasa.gov/details/KSC-2013-4365'),
	('Launching a Mars Parachute', 'https://images.nasa.gov/details/PIA23888'),
	("Orion's parachutes measure up in high pressure test", 'https://images.nasa.gov/details/jsc2022e045309'),
	('Preparing for final drop test in Yuma', 'https://images.nasa.gov/details/jsc2022e045526'),
	('Apollo 14 Command Module approaches touchdown in South Pacific Ocean', 'https://images.nasa.gov/details/s71-19472'),
]

D = 0.9
HC = 0.44        # the canister's rim [m]
HD = 0.14        # the cover's dome over it
ZQ = 0.40        # the bridle post's eye: what the canopy grows from
RC = 10.0        # the open canopy's radius
ZS, ZT = 19.5, 26.0   # its skirt and crown
ZF = 7.0         # the lines' confluence
GORES = 24
SZ, SXY, SCOV = 200.0, 40.0, 50.0    # the scale components' factors
PCOV = (0.0, 0.0, 6.0)               # where the cover shrinks to

def sizes ():
	return [{'id': '09', 'title': '0.9 m', 'diameter': D, 'length': HC + HD}]

WHITE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
BAND = pl.shared ('kit_metal', (0.80, 0.78, 0.72), 'band')
INSIDE = pl.shared ('kit_blanket', (0.80, 0.80, 0.78), 'bay_cloth')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')
ORANGE = pl.shared ('kit_blanket', (1.0, 0.36, 0.06), 'canopy_orange')
CLOTH = pl.shared ('kit_blanket', (1.0, 1.0, 0.98), 'canopy_white')
LINE = pl.shared ('kit_blanket', (0.92, 0.90, 0.84), 'lines')
COVER = pl.plain ('cover_white', (0.93, 0.93, 0.92), power=20.0)    # (untextured: the cover is modelled shrunk, where no texel density holds)

def two_sided (bm):
	"""the same faces again, turned over (cloth is seen from both sides)"""
	import bmesh
	b2 = pl.copy (bm)
	bmesh.ops.reverse_faces (b2, faces=b2.faces[:])
	return pl.join (bm, b2)

def build (part, sz, look):
	R, n = D / 2, kd.sides (D)
	k = pl.tiles_about (R)
	lip = kd.RING_PROFILE[-1][1]
	fl = kd.RING_PROFILE[0][0]
	ring, bolts = pl.joint_ring (D, 0.0, True)
	part.add (ring, METAL, 'rings')
	part.add (bolts, METAL, 'ring_bolts', lod=False)
	# the canister: outer wall, rim, the bay's wall and floor, the base closed under the floor
	wall = 0.028
	part.add (pl.lathe ([(R, lip), (R, HC - 0.05)], n, tiles=k, v0=0.1), WHITE, 'canister', smooth=30)
	part.add (pl.lathe ([(R, HC - 0.05), (R + 0.004, HC - 0.046), (R + 0.004, HC), (R - wall, HC), (R - wall, 0.10), (0.0, 0.10)], n, tiles=k), METAL, 'rim', smooth=30)
	part.add (pl.uv_box (pl.lathe ([(0.0, 0.025), (R + fl + 0.004, 0.025)], n)), METAL, 'floor')
	# (the bay's lining: cloth)
	part.add (pl.lathe ([(R - wall - 0.002, HC - 0.03), (R - wall - 0.002, 0.102), (0.05, 0.102)], n, tiles=k), INSIDE, 'bay')
	# the bridle post on the floor, its eye at ZQ
	post = pl.join (pl.lathe ([(0.07, 0.10), (0.07, 0.125), (0.032, 0.14), (0.032, ZQ - 0.03), (0.0, ZQ - 0.03)], 14),
		pl.rot (pl.torus (0.030, 0.011, 14, 6), 'x', 90, (0, 0, 0)))
	eye = pl.move (pl.rot (pl.torus (0.030, 0.011, 14, 6), 'x', 90), (0, 0, ZQ - 0.005))
	part.add (pl.uv_box (pl.join (pl.lathe ([(0.07, 0.10), (0.07, 0.125), (0.032, 0.14), (0.032, ZQ - 0.03), (0.0, ZQ - 0.03)], 14), eye)), METAL, 'post', smooth=40)
	part.add (pl.uv_box (pl.bolts_on_circle (0.055, 6, 0.125, r=0.007, h=0.005)), METAL, 'post_bolts', lod=False)
	# the clamp band's lower half stays on the rim, with four release housings; a harness plug; a vent
	part.add (pl.lathe ([(R + 0.003, HC - 0.040), (R + 0.016, HC - 0.030), (R + 0.016, HC - 0.004), (R + 0.003, HC)], n, tiles=k), BAND, 'band', smooth=50)
	def housing (i, a):
		return pl.join (pl.box (0.05, 0.09, 0.06, (R + 0.035, 0, HC - 0.035), bevel=0.006), pl.rod ((R + 0.035, -0.065, HC - 0.035), (R + 0.035, 0.065, HC - 0.035), 0.012, n=6))
	part.add (pl.uv_box (pl.ring_of (4, housing, a0=45.0)), DARK, 'housings', smooth=30, detail=True)
	plug = pl.join (pl.box (0.11, 0.05, 0.09, (0, R + 0.02, 0.20), bevel=0.006), pl.rod ((0, R + 0.04, 0.20), (0, R + 0.075, 0.20), 0.022, n=10))
	part.add (pl.uv_box (plug), DARK, 'plug', smooth=30, detail=True)
	part.add (pl.decal_cyl ('hazard', R, lip + 0.012, 0.045, 0.0, wrap=True, reps=round (2 * math.pi * R / (0.045 * 16)), lift=0.003), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_caution', R, 0.24, 0.05, 215.0, lift=0.003), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('arrow', R, 0.22, 0.05, 300.0, lift=0.003), pl.DECAL, 'decals')

	# the cover (packed: a dome over the rim with the band's upper half; modelled where it ends: shrunk to a
	# speck 6 m up)
	dome = [(R + 0.003, HC + 0.002), (R + 0.016, HC + 0.006), (R + 0.016, HC + 0.03), (R + 0.002, HC + 0.04)] + \
		[(R * math.cos (math.radians (a)), HC + 0.04 + (HD - 0.04) * math.sin (math.radians (a))) for a in (0, 15, 30, 45, 60, 75)] + [(0.0, HC + HD)]
	cov = pl.join (pl.lathe (dome, n, tiles=k), pl.uv_box (pl.lathe ([(0.0, HC + 0.002), (R + 0.003, HC + 0.002)], n)),
		pl.uv_box (pl.lathe ([(0.10, HC + HD - 0.012), (0.10, HC + HD + 0.012), (0.0, HC + HD + 0.012)], 16)))
	for v in cov.verts:
		v.co = pl.Vector (PCOV) + (v.co - pl.Vector (PCOV)) / SCOV
	part.add (cov, COVER, 'cover', smooth=40, detail=True)

	# the canopy: gores between the lines, bulged, the skirt scalloped; a vent at the crown
	G, RINGS = GORES, 7
	rv = 0.9
	def cp (g2, j):
		"""a canopy point: g2 in half gores about (even: on a line), ring j from the skirt (0) to the vent"""
		t = j / RINGS
		a = math.pi * g2 / G
		r = RC * math.cos (t * math.pi / 2 * 0.93)
		z = ZS + (ZT - ZS) * math.sin (t * math.pi / 2 * 0.93) / math.sin (math.pi / 2 * 0.93)
		if j == RINGS: r = rv
		mid = g2 % 2 == 1
		bulge = (0.045 * r * (1.0 - 0.6 * t)) if mid else 0.0
		if j == 0 and mid: z += 0.45
		return ((r + bulge) * math.cos (a), (r + bulge) * math.sin (a), z)
	cols = {0: pl.new_bm (), 1: pl.new_bm ()}
	for gi in range (G):
		b = cols[gi % 2]
		vs = [[b.verts.new (cp (2 * gi + h, j)) for h in range (3)] for j in range (RINGS + 1)]
		for j in range (RINGS):
			for h in range (2): b.faces.new ([vs[j][h], vs[j][h + 1], vs[j + 1][h + 1], vs[j + 1][h]])
	for ci, mat, lab in ((0, ORANGE, 'canopy_orange'), (1, CLOTH, 'canopy_white')):
		b = cols[ci]
		b.normal_update ()
		part.add (two_sided (pl.uv_box (b)), mat, lab, smooth=60, detail=True)
	# (the vent's band and the skirt's band)
	vb = pl.new_bm ()
	lo = [vb.verts.new (cp (g2, RINGS)) for g2 in range (2 * G)]
	hi = [vb.verts.new ((p.co.x * 0.86, p.co.y * 0.86, p.co.z + 0.05)) for p in lo]
	for i in range (2 * G): vb.faces.new ([lo[i], lo[(i + 1) % (2 * G)], hi[(i + 1) % (2 * G)], hi[i]])
	vb.normal_update ()
	part.add (two_sided (pl.uv_box (vb)), LINE, 'canopy_bands', smooth=60, detail=True)
	# the lines: from the skirt at each gore's edge to the confluence; the riser from there to the post
	lines = [pl.rod (cp (2 * gi, 0), (0, 0, ZF), 0.012, n=3, caps=False) for gi in range (G)]
	lines += [pl.rod (cp (2 * gi, RINGS), (0, 0, ZT - 1.2), 0.008, n=3, caps=False) for gi in range (0, G, 4)]
	part.add (pl.uv_box (pl.join (*lines)), LINE, 'lines', smooth=60, detail=True)
	riser = pl.join (pl.rod ((0, 0, ZQ), (0, 0, ZF), 0.028, n=6, caps=False), pl.lathe ([(0.028, ZF - 0.25), (0.07, ZF - 0.12), (0.07, ZF + 0.10), (0.02, ZF + 0.22)], 8))
	part.add (pl.uv_box (riser), LINE, 'riser', smooth=60, detail=True)

	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), D, up=(0, 1, 0))
	moving = ['canopy_orange', 'canopy_white', 'canopy_bands', 'lines', 'riser']
	part.pivot ('deploy', 'cover', ['cover'], PCOV, (0, 0, 1), scale=(1 / SCOV, 1 / SCOV, 1 / SCOV), range_=(0.0, 0.12))
	part.pivot ('deploy', 'stretch', moving, (0, 0, ZQ), (0, 0, 1), scale=(1, 1, SZ), range_=(0.04, 0.50))
	part.pivot ('deploy', 'open', moving, (0, 0, ZQ), (0, 0, 1), scale=(SXY, SXY, 1), range_=(0.40, 1.0))
	part.hull_lathe ([(R + 0.010, 0.0), (R + 0.010, HC)], 24)

	# the numbers. Mass: the canopy's cloth area x 0.045 kg/m2 x 1.6 (lines, riser, tapes) + the canister 24 kg
	cloth = 2 * math.pi * RC * RC * 0.72
	mass = round (cloth * 0.045 * 1.6 + 24.0)
	area = math.pi * RC * RC
	return {
		'mass': mass, 'massRule': 'cloth %.0f m2 x 0.045 kg/m2 x 1.6 (lines, riser, tapes) + canister 24 kg' % cloth,
		'cg': [0, 0, 0.24], 'inertia': 'auto',
		'drag': {'cw': 0.6, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 6},
		'chute': {'area': pl.rnd (area, 1), 'cd': 1.5, 'factor': pl.rnd (1.5 * area, 1), 'ref': [0, 0, ZF], 'channel': 'anim:deploy', 'diameter': 2 * RC, 'crown': ZT},
		'animationStates': {'deploy': {'show': 0.0}},
		'showBounds': [[-R - 0.02, -R - 0.02, 0.0], [R + 0.02, R + 0.02, HC + HD]],
	}
