# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Docking port: an androgynous port on the 0.9 m ring (the crew pod's and
the lander cabin's forward ring), in the manner of current international
docking systems; an original design.

From the joint ring a short body flares out to the hard-mate ring: a
machined flange whose face is the mating plane, with two concentric seals,
six hooks standing through the plane and six slots that take the other
port's hooks, two guide pins and their sockets, and two umbilical
connector blocks. Inside it, retracted just below the plane, the capture
ring with three guide petals leaning inwards and three capture latches
between them. Down the tunnel the hatch: a white dished door with a small
window, a handle, latch dogs and a stand-off alignment target. The body is
dressed in white cloth covers under a clamp band; three reflector brackets
stand on the flange for the approach sensors.

Two such ports meet face to face with one turned half a turn about the
line of sight (as the game's docks meet): petals (azimuths 0, 120, 240)
pass between the other's, hooks (15 + 60 k) into the other's slots
(45 + 60 k), pins into sockets, connector to connector.

Baked into the family sheet 'dock' (1024 px): the body, rings, petals and
hatch are real geometry; cover panels, seals, bolts, slots, sockets and
connector faces exist only in the bake.
"""

import math, os
import bmesh
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'dock', 'title': 'Docking port', 'category': 'Utility', 'class': 'medium',
	'makes': {
		'dock': {'ids': True},
	},
}

# what the construction and the surfaces were taken from (public domain, NASA; linked, not copied)
REFS = [
	('International Docking Adapter 3: capture ring, guide petals, hard-mate ring and hooks', 'https://images.nasa.gov/details/KSC-20190620-PH_ILW01_0050'),
	('International Docking Adapter 3 on its lift: body, covers, the petals from the side', 'https://images.nasa.gov/details/KSC-20190620-PH_ILW01_0072'),
	('International Docking Adapter 2 from below: the tunnel and the ring\'s inside', 'https://images.nasa.gov/details/KSC-20160713-PH_SPX01_0004'),
	('Crew capsule docking system: the entry cover\'s centre hatch, the ring about it', 'https://images.nasa.gov/details/KSC-20210102-PH-BOE01_0002'),
	('Crew capsule docking system cover, open, on the capsule\'s nose', 'https://images.nasa.gov/details/KSC-20210102-PH-BOE01_0001'),
]

def sizes ():
	return [{'id': '09', 'title': '0.9 m', 'diameter': 0.9, 'length': LEN}]

NOBAKE = bool (os.environ.get ('DOCK_NOBAKE'))
FAST = bool (os.environ.get ('DOCK_FAST'))

LEN = 0.36                       # the mating plane
R_BODY, R_FL = 0.555, 0.565      # the body under its covers; the hard-mate flange's rim
R_HM = 0.455                     # the hard-mate ring's inner edge
R_CO, R_CI, Z_C = 0.435, 0.372, 0.348   # the capture ring: outer and inner radius, its top (retracted)
R_T, Z_H = 0.36, 0.10            # the tunnel's wall; the hatch's seat
R_HOOK = 0.512

METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
SEAM = pl.zone ('base_paint', (0.66, 0.67, 0.69), 'seam', rough=-0.1)              # the tape between the covers (the body's own surface)
COVERS = [pl.zone ('base_cloth', t, 'cover%d' % i, rough=0.05) for i, t in enumerate (((0.93, 0.93, 0.91), (0.905, 0.91, 0.90), (0.94, 0.935, 0.92)))]
ALU = pl.zone ('base_metal', (0.88, 0.89, 0.91), 'machined', rough=-0.05)
CAPT = pl.zone ('base_metal', (0.74, 0.76, 0.80), 'capture', rough=0.10, metal=0.7)
PETAL = pl.zone ('base_metal', (0.82, 0.83, 0.86), 'petal', rough=0.12, metal=0.8)
HOOK = pl.zone ('base_steel', (1.22, 1.04, 0.60), 'hook', rough=-0.1, metal=0.9, bump=0.5)   # chromate conversion coat
DARK = pl.zone ('base_metal', (0.10, 0.11, 0.13), 'anodised', rough=0.15)
SEAL = pl.zone ('base_rubber', (0.45, 0.45, 0.45), 'seal')
PAINT = pl.zone ('base_paint', (0.93, 0.93, 0.92), 'paint')
HATCH = pl.zone ('base_paint', (0.90, 0.905, 0.91), 'hatch_paint', rough=0.04)
OPT = pl.zone ('base_paint', (0.03, 0.035, 0.05), 'glass', rough=-0.45)
STUD = pl.zone ('base_metal', (0.42, 0.43, 0.45), 'stud')
RED = pl.zone ('base_paint', (0.70, 0.08, 0.06), 'red')

def planar_uv (bm, off=(0.0, 0.0)):
	"""a chart in metres seen along the axis (flat and dished faces)"""
	uvl, chl, _ = pl._layers (bm)
	for f in bm.faces:
		f[chl] = 1
		for l in f.loops: l[uvl].uv = (l.vert.co.x + off[0], l.vert.co.y + off[1])
	return bm

def at (bm, az): return pl.rot (bm, 'z', az)

def petal_matrix ():
	"""a petal built flat (x across, y up it, z its thickness) stood on the capture ring at azimuth 0,
	leaning 40 degrees inwards"""
	s, c = math.sin (math.radians (40.0)), math.cos (math.radians (40.0))
	M = Matrix (((0, 1, 0), (-s, 0, c), (c, 0, s))).transposed ().to_4x4 ()
	M.translation = Vector ((0.402, 0.0, Z_C))
	return M

PETAL_OUT = [(-0.150, 0.0), (0.150, 0.0), (0.088, 0.150), (0.066, 0.172), (-0.066, 0.172), (-0.088, 0.150)]
PETAL_T = 0.012

def build (part, sz, look):
	n = kd.sides (0.9)
	highs = []      # (bmesh, material): bake-only detail
	Z = lambda bm, m, label='port', **k: part.add (bm, m, label, **dict (dict (smooth=40), **k))

	# ---- the joint ring
	ring, bolts = pl.joint_ring (0.9, 0.0, True)
	part.add (ring, METAL, 'rings')
	part.add (bolts, METAL, 'ring_bolts', lod=False)
	lip = kd.RING_PROFILE[-1][1]

	# ---- the body: a flare from the ring to the mechanism's housing, dressed in cloth covers (bake only)
	# over taped joints, a clamp band where the flare ends
	ZF = 0.150
	Z (pl.lathe ([(0.45, lip), (0.452, lip + 0.006), (R_BODY, ZF), (R_BODY, 0.325)], n, sectors=3), SEAM, 'body')
	Z (pl.lathe ([(R_BODY - 0.001, ZF - 0.004), (R_BODY + 0.007, ZF), (R_BODY + 0.007, ZF + 0.018), (R_BODY - 0.001, ZF + 0.022)], n, sectors=3), ALU, 'body', bevel=0.002)
	highs.append ((pl.bolts_on_circle (R_BODY + 0.007, 24, ZF + 0.009, r=0.005, h=0.003, outward=True, a0=7.5), STUD))
	fl = math.hypot (R_BODY - 0.452, ZF - lip - 0.006)
	nf = ((R_BODY - 0.452) / fl, (ZF - lip - 0.006) / fl)       # (along the flare; its normal is (nf[1], -nf[0]))
	for i in range (6):
		a0, a1 = 60.0 * i + 2.0 + 10.0, 60.0 * (i + 1) - 2.0 + 10.0
		m = COVERS[(i * 2 + i // 3) % 3]
		h = 0.0016
		highs.append ((pl.lathe ([(R_BODY + h, ZF + 0.030), (R_BODY + h, 0.319)], 8, a0=a0, a1=a1), m))
		p0 = (0.452 + nf[0] * 0.012 + nf[1] * h, lip + 0.006 + nf[1] * 0.012 - nf[0] * h)
		p1 = (R_BODY - nf[0] * 0.012 + nf[1] * h, ZF - nf[1] * 0.012 - nf[0] * h)
		highs.append ((pl.lathe ([p0, p1], 8, a0=a0, a1=a1), m))
		# (snap fasteners inside the covers' corners)
		for a in (a0 + 2.2, a1 - 2.2):
			for z in (ZF + 0.045, 0.305):
				highs.append ((at (pl.move (pl.rot (pl.bolt (0.005, 0.002, 8), 'y', 90), (R_BODY + h, 0, z)), a), STUD))

	# ---- the hard-mate ring: a machined flange, its face the mating plane
	Z (pl.lathe ([(R_BODY, 0.325), (R_FL, 0.331), (R_FL, LEN)], n, sectors=3), ALU, 'flange', bevel=0.002)
	Z (pl.lathe ([(R_FL, LEN), (R_HM, LEN)], n, sectors=3), ALU, 'flange', bevel=0.002)
	Z (pl.lathe ([(R_HM, LEN), (R_HM, 0.31), (R_CO, 0.31)], n, sectors=2), DARK, 'flange')
	# two seals, a bolt circle
	for r in (0.468, 0.483): highs.append ((pl.torus (r, 0.0035, 96, 8, LEN + 0.0005), SEAL))
	highs.append ((pl.bolts_on_circle (0.551, 36, LEN, r=0.0045, h=0.0025, a0=5.0), STUD))
	# six hooks through the plane, six slots for the other port's; pockets about both
	hooks = []
	for k in range (6):
		hk = pl.join (pl.box (0.022, 0.044, 0.044, (R_HOOK, 0, LEN + 0.004)), pl.box (0.022, 0.030, 0.012, (R_HOOK, 0.022, LEN + 0.020)))
		hooks.append (at (hk, 15.0 + 60.0 * k))
		highs.append ((at (pl.box (0.036, 0.074, 0.0012, (R_HOOK, 0.006, LEN)), 15.0 + 60.0 * k), DARK))
		highs.append ((at (pl.box (0.036, 0.074, 0.0012, (R_HOOK, -0.006, LEN)), 45.0 + 60.0 * k), DARK))
		highs.append ((at (pl.box (0.022, 0.052, 0.0020, (R_HOOK, -0.006, LEN)), 45.0 + 60.0 * k), OPT))
	Z (pl.join (*hooks), HOOK, 'hooks', bevel=0.002, lod=False)
	# guide pins and their sockets
	pins = [at (pl.move (pl.lathe ([(0.011, 0.0), (0.011, 0.018), (0.005, 0.030), (0.0, 0.030)], 10), (0.538, 0, LEN)), a) for a in (75.0, 255.0)]
	Z (pl.join (*pins), ALU, 'hooks', lod=False)
	for a in (105.0, 285.0):
		highs.append ((at (pl.move (pl.lathe ([(0.016, 0.0), (0.016, 0.0015), (0.011, 0.0015), (0.011, 0.0)], 14), (0.538, 0, LEN)), a), STUD))
		highs.append ((at (pl.move (pl.lathe ([(0.011, 0.0), (0.011, 0.0008), (0.0, 0.0008)], 14), (0.538, 0, LEN)), a), OPT))
	# umbilical connector blocks: ears on the flange (they meet the other port's)
	ears = []
	for a in (60.0, 120.0):
		ears.append (at (pl.box (0.060, 0.105, 0.052, (R_FL + 0.022, 0, LEN - 0.026), bevel=0.004), a))
		highs.append ((at (pl.box (0.036, 0.074, 0.0015, (R_FL + 0.024, 0, LEN)), a), DARK))
		for j in range (4):
			highs.append ((at (pl.move (pl.lathe ([(0.0065, 0.0), (0.0065, 0.003), (0.0, 0.003)], 8), (R_FL + 0.024, (j - 1.5) * 0.017, LEN)), a), ALU))
	Z (pl.join (*ears), ALU, 'umbilicals', bevel=0.002, detail=True)
	cond = [at (pl.tube ([(R_FL + 0.030, 0, LEN - 0.050), (R_FL + 0.030, 0, ZF + 0.06), (R_BODY + 0.012, 0, ZF + 0.03), (0.50, 0, 0.115)], 0.011, n=6, bend=0.02), a) for a in (60.0, 120.0)]
	Z (pl.join (*cond), DARK, 'conduits', detail=True, lod=False, smooth=60)
	# reflector brackets for the approach sensors
	tg, tl = [], []
	for a in (20.0, 200.0, 290.0):
		tg.append (at (pl.join (pl.box (0.060, 0.085, 0.008, (R_FL + 0.026, 0, 0.300)), pl.box (0.010, 0.085, 0.040, (R_FL + 0.004, 0, 0.300))), a))
		tl.append (at (pl.move (pl.lathe ([(0.024, 0.0), (0.024, 0.022), (0.019, 0.022), (0.019, 0.016), (0.0, 0.016)], 12), (R_FL + 0.030, 0, 0.304)), a))
	Z (pl.join (*tg), ALU, 'targets', bevel=0.002, detail=True)
	Z (pl.join (*tl), DARK, 'target_lenses', detail=True, lod=False)

	# ---- the capture ring, retracted: three guide petals leaning inwards, three capture latches
	Z (pl.lathe ([(R_CO, 0.31), (R_CO, Z_C), (R_CI, Z_C), (R_CI, 0.30), (R_T, 0.30)], n, sectors=2), CAPT, 'capture', bevel=0.002)
	highs.append ((pl.bolts_on_circle (0.421, 24, Z_C, r=0.004, h=0.002, a0=7.5), STUD))
	M = petal_matrix ()
	pets, roots, lat = [], [], []
	for k in range (3):
		a = 120.0 * k
		pets.append (at (pl.transform (pl.prism (PETAL_OUT, PETAL_T), M), a))
		roots.append (at (pl.box (0.030, 0.330, 0.016, (0.418, 0, Z_C + 0.008), bevel=0.003), a))
		for y in (-0.12, -0.04, 0.04, 0.12): highs.append ((at (pl.move (pl.bolt (0.005, 0.003), (0.422, y, Z_C + 0.016)), a), STUD))
		# (a lightening pocket's outline on the petal's inner face, and a wear strip up its middle)
		pk = pl.prism ([(-0.085, 0.030), (0.085, 0.030), (0.050, 0.120), (-0.050, 0.120)], 0.0012)
		highs.append ((at (pl.transform (pl.move (pk, (0, 0, -0.0012)), M), a), CAPT))
		lat.append (at (pl.join (pl.box (0.040, 0.060, 0.020, (0.404, 0, Z_C + 0.010), bevel=0.003), pl.box (0.014, 0.030, 0.016, (0.385, 0, Z_C + 0.022))), a + 60.0))
	Z (pl.join (*pets), PETAL, 'petals', bevel=0.002)
	Z (pl.join (*roots), ALU, 'capture', bevel=0.002, lod=False)
	Z (pl.join (*lat), HOOK, 'capture', bevel=0.002, lod=False)

	# ---- the tunnel and the hatch: a dished white door on a dark seal, a small window, a handle, latch
	# dogs, a stand-off alignment target
	Z (pl.lathe ([(R_T, 0.30), (R_T, Z_H)], n, sectors=2), PAINT, 'tunnel')
	for z in (0.16, 0.23): highs.append ((pl.lathe ([(R_T - 0.0015, z + 0.010), (R_T - 0.0015, z - 0.010)], n), ALU))    # (two ring frames' flanges)
	Z (planar_uv (pl.lathe ([(R_T, Z_H), (0.335, Z_H)], n), (2.0, 0.0)), SEAL, 'hatch')
	Z (planar_uv (pl.lathe ([(0.335, Z_H), (0.335, Z_H + 0.016), (0.31, Z_H + 0.024), (0.20, Z_H + 0.034), (0.105, Z_H + 0.038)], n), (2.0, 0.0)), HATCH, 'hatch', bevel=0.002)
	Z (planar_uv (pl.lathe ([(0.105, Z_H + 0.038), (0.105, Z_H + 0.046), (0.082, Z_H + 0.046), (0.082, Z_H + 0.036)], 32), (2.0, 0.0)), DARK, 'hatch', bevel=0.0015)
	Z (planar_uv (pl.lathe ([(0.082, Z_H + 0.036), (0.0, Z_H + 0.036)], 32), (2.0, 0.0)), OPT, 'hatch')
	highs.append ((pl.bolts_on_circle (0.094, 12, Z_H + 0.046, r=0.003, h=0.0015), STUD))
	dogs = pl.ring_of (6, lambda i, a: pl.box (0.040, 0.034, 0.014, (0.322, 0, Z_H + 0.026), bevel=0.003), a0=30.0)
	Z (dogs, HOOK, 'hatch', bevel=0.0015, lod=False)
	zt = Z_H + 0.032
	hd = pl.tube ([(-0.09, -0.20, zt - 0.006), (-0.09, -0.20, zt + 0.040), (0.09, -0.20, zt + 0.040), (0.09, -0.20, zt - 0.006)], 0.009, n=8, bend=0.02)
	Z (hd, ALU, 'hatch', smooth=60, lod=False)
	highs.append ((pl.move (pl.lathe ([(0.020, 0.0), (0.020, 0.004), (0.012, 0.004), (0.012, 0.007), (0.0, 0.007)], 14), (-0.20, 0.07, zt)), ALU))     # (a pressure equalisation valve)
	# the target: a black disc on a post, a white cross on it, a red bar behind on the door
	tz = zt + 0.075
	Z (pl.join (pl.rod ((0, 0.20, zt - 0.006), (0, 0.20, tz), 0.007, 8), pl.move (pl.lathe ([(0.0, tz), (0.040, tz), (0.040, tz + 0.006), (0.0, tz + 0.006)], 20), (0, 0.20, 0))), DARK, 'hatch', lod=False)
	highs.append ((pl.join (pl.box (0.064, 0.007, 0.0012, (0, 0.20, tz + 0.006)), pl.box (0.007, 0.064, 0.0012, (0, 0.20, tz + 0.006))), PAINT))
	highs.append ((pl.join (pl.box (0.15, 0.010, 0.0012, (0, 0.20, zt)), pl.box (0.010, 0.15, 0.0012, (0, 0.20, zt))), RED))

	for bm_, mat in highs:
		if len (bm_.faces): part.add_high (bm_, mat, bevel=0.0006 if mat in COVERS else 0.0)

	# ---- markings
	D = lambda bm_: part.add (bm_, pl.DECAL, 'decals')
	D (pl.decal_cyl ('txt_dock', R_BODY + 0.002, 0.215, 0.05, 90.0, lift=0.003))
	D (pl.decal_cyl ('arrow', R_BODY + 0.002, 0.225, 0.045, 78.0, lift=0.003))
	D (pl.decal_cyl ('txt_caution', R_BODY + 0.002, 0.22, 0.035, 270.0, lift=0.003))
	D (pl.decal_flat ('txt_hatch', (0.075, -0.155, Z_H + 0.031), (-1, 0, 0.0), (0, 1, 0.07), 0.04, lift=0.004))

	# ---- the bake
	if not NOBAKE:
		away = [o for o in part.col.objects if o.type == 'MESH' and o.get ('orb_kind') in ('decal', 'plain')]
		for o in away: o.hide_render = True
		pl.bake (part, 'dock', 512 if FAST else 1024, pl._work, samples=6 if FAST else 24, extrusion=0.012, ray=0.03)
		for o in away: o.hide_render = False

	# ---- node, dock, hulls
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), 0.9, up=(0, 1, 0))
	part.dock ((0, 0, LEN), (0, 0, 1), up=(0, 1, 0))
	part.hull_lathe ([(0.468, 0.0), (R_FL + 0.010, ZF), (R_FL + 0.010, LEN + 0.015)], 20)
	for k in range (3):
		Rz = Matrix.Rotation (math.radians (120.0 * k), 4, 'Z')
		pts = []
		for (x, y) in ((-0.150, 0.0), (0.150, 0.0), (0.088, 0.150), (0.066, 0.172), (-0.066, 0.172), (-0.088, 0.150)):
			for t in (0.0, PETAL_T): pts.append (Rz @ M @ Vector ((x, y, t)))
		part.hull (pts)
	return {
		'mass': 180, 'massRule': 'capture and hard-mate mechanism 120 + hatch 35 + tunnel and covers 25 kg',
		'cg': [0, 0, 0.2], 'inertia': 'auto',
		'drag': {'cw': 0.6, 'area': pl.rnd (math.pi * R_FL * R_FL, 3)},
		'structure': {'loadFactor': 8},
		'passage': 2 * R_T,
	}
