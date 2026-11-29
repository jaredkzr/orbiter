# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Solar panel: a folding wing of three rigid panels on a yoke, surface
mounted.

Deployed (the modelled pose) the wing stands straight out of the host
(+y): a root fitting on the base plate (two lugs carrying the yoke's
shaft, a spring motor on one, a damper on the other, two rests for the
stowed yoke), a yoke of carbon tubes 0.4 m long, then three panels of
0.8 x 1.5 m, 3.6 m2 of cells. The panels' hinge lines lie on alternate
faces, standing 1 cm off them, so the wing folds as an accordion: the
yoke turns 90 degrees down along the host (towards +x), each panel 180
degrees back over the one before, and the stowed stack lies flat over the
root fitting, 2 cm between its leaves, its outermost panel's cells
outwards. All hinges turn together, as the closed cable loops of real
wings make them: every panel rises as it unfolds and none comes near the
host.

Cells on the +x face: three modules a panel, 7 x 6 dark blue cells each
on a pale face sheet, a bus strip at the top. The back is a white face
sheet over an edge frame and two ribs, with four hold-down bushings, a
harness under amber tape and its connector.

Baked into the family sheet 'utility' (1024 px, a region). Only ONE cell
module and ONE panel body are baked: the other two modules of the panel,
and the other two panels, are copies that share their texels (made after
the bake). The hinge fittings are each baked on their own.
"""

import json, math, os
import bpy, bmesh
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'solar', 'title': 'Solar panel', 'category': 'Utility', 'class': 'medium',
	'surface': 'attach',
	'makes': {
		# (folded at the start: a wing is launched folded; the ship's author may start it open)
		'animation': {'id': 'deploy', 'initial': 0, 'start': 0, 'duration': 12.0, 'sound': 'gear'},
		'action': {'id': 'solar', 'label': 'Solar panels fold/unfold', 'key': 'P', 'do': {'toggle': 'deploy'}, 'once': True},
		'power': {'when': 'anim:deploy >= 1', 'note': 'electrical power is not simulated yet: the figure is for the ship\'s sheet'},
	},
}

REFS = [
	("Juno solar wing deployment test: rigid panels on hinges, the cells' face", 'https://images.nasa.gov/details/PIA13926'),
	('TESS solar panel deployment test: a small folding wing, its yoke and hinges', 'https://images.nasa.gov/details/KSC-20180221-PH_LCH01_0114'),
	("A solar panel close up: cells, bus strips, the panel's edge", 'https://images.nasa.gov/details/PIA25133'),
]

SHEET = 'utility'
REGION = (0.004, 0.004, 0.596, 0.596)

T = 0.022            # a panel's thickness
GAP = 0.020          # between the faces of two folded panels
D = T / 2 + GAP / 2  # a hinge line's distance from the panels' middle plane
H0 = 0.105           # the root hinge's height over the mount plane
LY = 0.40            # the yoke: root hinge to the first panel hinge
L = 0.80             # hinge line to hinge line
W = 1.50             # a panel's width (along z)
E = 0.012            # a panel's edge stands this far from its hinge lines
NP = 3
TOP = 0.012          # the base plate's top
ZH = 0.50            # the panel hinges' places along z (two a line)
ZL = 0.33            # the root lugs

def sizes ():
	return [{'id': 'm', 'title': '3.6 m2, three panels', 'area': round (NP * (L - 2 * E) * W, 2)}]

PAINT = pl.zone ('base_paint', (0.90, 0.90, 0.89), 'paint', rough=0.05)
ALU = pl.zone ('base_metal', (0.83, 0.84, 0.86), 'alu')
BRIGHT = pl.zone ('base_metal', (0.93, 0.94, 0.96), 'machined', rough=-0.12)
DARK = pl.zone ('base_metal', (0.12, 0.125, 0.14), 'anodised', rough=0.12)
STEEL = pl.zone ('base_steel', (0.78, 0.78, 0.80), 'steel')
CARBON = pl.zone ('base_composite', (1.0, 1.0, 1.0), 'carbon')
SHEETF = pl.zone ('base_paint', (0.42, 0.43, 0.45), 'facesheet', rough=-0.1)          # the face sheet between the cells
CELL = [pl.zone ('base_paint', c, 'cell%d' % i, rough=-0.5, bump=0.0, metal=0.25) for i, c in enumerate (((0.008, 0.011, 0.030), (0.010, 0.013, 0.034), (0.007, 0.010, 0.027)))]
BUS = pl.zone ('base_metal', (0.92, 0.92, 0.94), 'bus', rough=-0.2)
BACK = pl.zone ('base_paint', (0.92, 0.92, 0.905), 'back', rough=0.04)
RIB = pl.zone ('base_paint', (0.86, 0.86, 0.85), 'rib', rough=0.04)
AMBER = pl.zone ('base_paint', (0.92, 0.56, 0.13), 'tape', rough=-0.25, metal=0.2)
RUBBER = pl.zone ('base_rubber', (0.7, 0.7, 0.7), 'cable')

def quad (pts, n, dens=1.0):
	"""one flat face through the points, its outside towards n"""
	bm = pl.new_bm ()
	f = bm.faces.new ([bm.verts.new (p) for p in pts])
	bm.normal_update ()
	if f.normal.dot (Vector (n)) < 0: bmesh.ops.reverse_faces (bm, faces=[f])
	f[bm.faces.layers.float['dens']] = dens
	return bm

def yk (k): return H0 + LY + (k - 1) * L            # the hinge line inboard of panel k (1 ..)
def side (k): return -1.0 if k % 2 else 1.0          # ... lies on this side (x) of the panels' plane

def build (part, sz, look):
	highs = []
	# ---- the base: a plate whose skirt reaches 3 cm below the mount plane, the root fitting
	part.add (pl.box (0.30, TOP + 0.030, 0.86, (0, (TOP - 0.030) / 2, 0)), PAINT, 'base', smooth=30, bevel=0.003)
	for sx in (-1, 1):
		for z in (-0.40, -0.14, 0.14, 0.40):
			highs.append ((pl.along (pl.bolt (0.006, 0.003), (sx * 0.125, TOP, z), (sx * 0.125, TOP + 1, z)), STEEL))
	for s in (-1, 1):
		# a lug: a foot, a web up to the shaft's eye
		part.add (pl.box (0.110, 0.012, 0.050, (0, TOP + 0.006, s * ZL)), ALU, 'base', smooth=30, bevel=0.002)
		part.add (pl.box (0.060, H0 - TOP, 0.022, (0, (H0 + TOP) / 2, s * ZL)), ALU, 'base', smooth=30, bevel=0.002)
		part.add (pl.rod ((0, H0, s * (ZL - 0.014)), (0, H0, s * (ZL + 0.014)), 0.030, n=14), ALU, 'base', smooth=40, bevel=0.002)
		for sx in (-1, 1): highs.append ((pl.along (pl.bolt (0.005, 0.003), (sx * 0.042, TOP + 0.012, s * ZL), (sx * 0.042, TOP + 1, s * ZL)), STEEL))
	# the spring motor on one lug, the damper on the other
	part.add (pl.rod ((0, H0, ZL + 0.014), (0, H0, ZL + 0.075), 0.036, n=16), DARK, 'base', smooth=40, bevel=0.002)
	highs.append ((pl.along (pl.bolts_on_circle (0.026, 6, 0.0, r=0.004, h=0.003), (0, H0, ZL + 0.075), (0, H0, ZL + 1.0)), STEEL))
	part.add (pl.rod ((0, H0, -ZL - 0.014), (0, H0, -ZL - 0.055), 0.024, n=14), BRIGHT, 'base', smooth=40, bevel=0.002)
	# rests for the stowed yoke's arms (it lies along +x), each a post with a cup
	for s in (-1, 1):
		zr = s * (0.30 + (0.52 - 0.30) * 0.115 / (LY - 0.02))
		part.add (pl.rod ((0.115, TOP, zr), (0.115, H0 - 0.030, zr), 0.011, n=10), ALU, 'base', smooth=40, bevel=0.001)
		part.add (pl.box (0.040, 0.012, 0.040, (0.115, H0 - 0.024, zr)), DARK, 'base', smooth=30, bevel=0.002)
	# the harness connector on the plate and its cable up to the lug
	part.add (pl.box (0.060, 0.030, 0.090, (-0.085, TOP + 0.015, 0.0)), DARK, 'base', smooth=30, bevel=0.003)
	part.add (pl.tube ([(-0.085, TOP + 0.020, 0.045), (-0.085, TOP + 0.020, 0.20), (-0.040, TOP + 0.020, 0.27), (-0.040, TOP + 0.020, ZL - 0.030)], 0.006, n=6, bend=0.03),
		RUBBER, 'harness', smooth=50, detail=True, lod=False)

	# ---- the yoke: a shaft between the lugs, two arms out to a cross tube, two struts; carbon tubes in metal ends
	YT = H0 + LY - 0.022          # the cross tube
	R = 0.014
	part.add (pl.rod ((0, H0, -ZL + 0.012), (0, H0, ZL - 0.012), 0.016, n=10), BRIGHT, 'yoke', smooth=50)
	for s in (-1, 1):
		part.add (pl.rod ((0, H0, s * 0.30), (0, YT, s * 0.52), R, n=8), CARBON, 'yoke', smooth=50)
		part.add (pl.rod ((0, H0, s * 0.05), (0, YT, s * 0.30), R * 0.8, n=8), CARBON, 'yoke', smooth=50)
		part.add (pl.rod ((0, H0, s * 0.275), (0, H0, s * 0.318), 0.022, n=10), ALU, 'yoke', smooth=40, bevel=0.001)
	part.add (pl.rod ((0, YT, -0.60), (0, YT, 0.60), R, n=8), CARBON, 'yoke', smooth=50)
	part.add (pl.rod ((0, H0, -0.08), (0, H0, 0.08), 0.022, n=10), ALU, 'yoke', smooth=40, bevel=0.001)
	for s in (-1, 1):
		for z in (0.30, 0.52): part.add (pl.rod ((0, YT, s * z - 0.03), (0, YT, s * z + 0.03), 0.019, n=10), ALU, 'yoke', smooth=40, bevel=0.001)

	# ---- the hinges between the leaves: at each line two hinges, a barrel and a leaf on the inboard piece,
	# a leaf on the outboard panel
	for k in range (1, NP + 1):
		s, y = side (k), yk (k)
		xa = s * D
		inb = 'yoke' if k == 1 else 'panel%d' % (k - 1)
		for zs in (-1, 1):
			zc = zs * ZH
			part.add (pl.rod ((xa, y, zc - 0.046), (xa, y, zc + 0.046), 0.0095, n=10), BRIGHT, inb, smooth=50)
			highs.append ((pl.rod ((xa, y, zc - 0.050), (xa, y, zc + 0.050), 0.004, n=6), STEEL))
			x0, x1 = (s * (D + 0.007), s * T / 2) if k > 1 else (s * (D + 0.007), 0.0)
			y0 = y - 0.055 if k > 1 else YT - 0.012
			part.add (pl.box (abs (x1 - x0), y + 0.004 - y0, 0.042, ((x0 + x1) / 2, (y + 0.004 + y0) / 2, zc - 0.024)), ALU, inb, smooth=30, bevel=0.0015)
			x0, x1 = s * (D + 0.007), s * T / 2
			part.add (pl.box (abs (x1 - x0), 0.059, 0.042, ((x0 + x1) / 2, y - 0.004 + 0.0295, zc + 0.024)), ALU, 'panel%d' % k, smooth=30, bevel=0.0015)

	# ---- panel 1's body: the module of cells that is baked (the first third of the front), the back, the edges
	ya, yb = yk (1) + E, yk (1) + L - E
	WM = W / 3
	xf, xb = T / 2, -T / 2
	part.add (quad ([(xf, ya, -W / 2), (xf, yb, -W / 2), (xf, yb, -W / 2 + WM), (xf, ya, -W / 2 + WM)], (1, 0, 0)), SHEETF, 'slab', smooth=None)
	part.add (quad ([(xb, ya, -W / 2), (xb, yb, -W / 2), (xb, yb, W / 2), (xb, ya, W / 2)], (-1, 0, 0), 0.5), BACK, 'slab', smooth=None)
	for (p, n) in ((((xb, ya, -W / 2), (xf, ya, -W / 2), (xf, ya, W / 2), (xb, ya, W / 2)), (0, -1, 0)), (((xb, yb, -W / 2), (xf, yb, -W / 2), (xf, yb, W / 2), (xb, yb, W / 2)), (0, 1, 0)),
			(((xb, ya, -W / 2), (xf, ya, -W / 2), (xf, yb, -W / 2), (xb, yb, -W / 2)), (0, 0, -1)), (((xb, ya, W / 2), (xf, ya, W / 2), (xf, yb, W / 2), (xb, yb, W / 2)), (0, 0, 1))):
		part.add (quad (p, n, 0.6), ALU, 'slab', smooth=None)
	# the cells (bake only): 7 x 6 on the module, a bus strip above them
	M, NX, NY, G, BUSH = 0.012, 7, 6, 0.004, 0.008
	pz = (WM - 2 * M + G) / NX
	py = (yb - ya - 2 * M - BUSH - G + G) / NY
	cells = [[], [], []]
	for i in range (NX):
		for j in range (NY):
			zc = -W / 2 + M + pz * i + (pz - G) / 2
			yc = ya + M + py * j + (py - G) / 2
			cells[(i * 5 + j * 3 + (i * j) % 2) % 3].append (pl.box (0.0008, py - G, pz - G, (xf + 0.0003, yc, zc)))
	for c, m in zip (cells, CELL):
		if c: highs.append ((pl.join (*c), m))
	highs.append ((pl.box (0.0010, BUSH, WM - 2 * M, (xf + 0.0004, yb - M - BUSH / 2, -W / 2 + WM / 2)), BUS))
	# the back (bake only): an edge frame and two ribs, hold-down bushings, the harness under tape
	ym = (ya + yb) / 2
	for (sy_, sz_, c) in (((0.030, W - 0.004, (0, ya + 0.017, 0))), (0.030, W - 0.004, (0, yb - 0.017, 0)), (yb - ya - 0.004, 0.030, (0, ym, -W / 2 + 0.017)), (yb - ya - 0.004, 0.030, (0, ym, W / 2 - 0.017)),
			(yb - ya - 0.06, 0.024, (0, ym, -W / 6)), (yb - ya - 0.06, 0.024, (0, ym, W / 6))):
		highs.append ((pl.box (0.0016, sy_, sz_, (xb - 0.0006, c[1], c[2])), RIB))
	for zz in (-0.50, 0.50):
		for yy in (ya + 0.17, yb - 0.17):
			highs.append ((pl.along (pl.lathe ([(0.030, 0.0), (0.030, 0.0025), (0.014, 0.0025), (0.014, 0.0008), (0.0, 0.0008)], 16), (xb, yy, zz), (xb - 1, yy, zz)), BRIGHT))
	highs.append ((pl.box (0.0012, yb - ya - 0.07, 0.030, (xb - 0.0005, ym, 0.045)), AMBER))
	highs.append ((pl.box (0.0012, 0.030, 0.36, (xb - 0.0005, ya + 0.060, 0.225)), AMBER))
	highs.append ((pl.box (0.006, 0.040, 0.060, (xb - 0.002, ya + 0.060, 0.40)), DARK))
	for bm_, mat in highs: part.add_high (bm_, mat, bevel=0.0)

	# ---- the bake, then the copies that share the baked panel's texels
	if not os.environ.get ('UTIL_NOBAKE'):
		at = pl.bake (part, SHEET, 1024, pl._work, samples=6 if os.environ.get ('UTIL_FAST') else 24, region=REGION, extrusion=0.006, ray=0.016, ao_dist=0.3)
		labels = json.loads (at['orb_groups'])
		slab = labels.index ('slab')
		def copy (name, label, keep, shift):
			"""the atlas's faces of the baked body that keep (centre) picks, moved by shift (the part frame)"""
			bm = bmesh.new ()
			bm.from_mesh (at.data)
			lab = bm.faces.layers.int['label']
			bmesh.ops.delete (bm, geom=[f for f in bm.faces if f[lab] != slab or not keep (pl.B (f.calc_center_median ()))], context='FACES')
			for f in bm.faces: f[lab] = 0
			bmesh.ops.translate (bm, vec=pl.B (shift), verts=bm.verts)
			me = bpy.data.meshes.new (name)
			bm.to_mesh (me); bm.free ()
			me.materials.append (at.data.materials[0])
			ob = bpy.data.objects.new (name, me)
			part.col.objects.link (ob)
			ob['orb_groups'] = json.dumps ([label]); ob['orb_group_flags'] = json.dumps ([0])
			ob['orb_kind'] = 'sheet'; ob['orb_index'] = 100; ob['orb_label'] = label
			return ob
		front = lambda c: c[0] > xf - 1e-4
		for k in range (1, NP + 1):
			for m in range (3):
				if k == 1 and m == 0: continue
				copy ('cells.%d.%d' % (k, m), 'panel%d' % k, front, (0, (k - 1) * L, m * WM))
			if k > 1: copy ('body.%d' % k, 'panel%d' % k, lambda c: not front (c), (0, (k - 1) * L, 0))
		labels[slab] = 'panel1'
		at['orb_groups'] = json.dumps (labels)

	# ---- the mechanism: the yoke turns up 90 degrees about the root shaft, each panel 180 degrees about its
	# hinge line, all together; each rides on the one before
	part.pivot ('deploy', 'root', ['yoke'], (0, H0, 0), (0, 0, 1), angle=90.0)
	for k in range (1, NP + 1):
		part.pivot ('deploy', 'hinge%d' % k, ['panel%d' % k], (side (k) * D, yk (k), 0), (0, 0, 1), angle=180.0 * side (k), parent='root' if k == 1 else 'hinge%d' % (k - 1))

	part.hull_exempt = True
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), 0.3, up=(0, 0, 1))
	part.hull_box ((-0.15, -0.03, -0.43), (0.15, TOP, 0.43))
	part.hull ([(sx * 0.03, y, sz_ * z) for sx in (-1, 1) for sz_ in (-1, 1) for y, z in ((TOP, ZL + 0.02), (H0 + 0.03, ZL + 0.07), (YT, 0.60))])
	part.hull_box ((-D - 0.01, yk (1), -W / 2), (D + 0.01, yk (NP) + L - E, W / 2))
	area = NP * (L - 2 * E) * W
	mass = round (area * 3.6 + 9.0, 1)
	return {
		'mass': mass, 'massRule': 'panels 3.6 kg/m2 x %.2f m2 + yoke, hinges and root fitting 9 kg' % area,
		'cg': [0, pl.rnd (H0 + LY + NP * L / 2 * 0.8, 2), 0], 'inertia': 'auto',
		'drag': {'cw': 1.2, 'area': pl.rnd (area, 2)},
		'structure': {'loadFactor': 3},
		'power': {'area': pl.rnd (area, 2), 'watts': int (round (area * 300.0, -1)), 'rule': '300 W per m2 of cells at 1 au, facing the sun'},
		'span': pl.rnd (yk (NP) + L - E, 3), 'stowed': {'height': pl.rnd (H0 + 2 * D * NP + T / 2, 3), 'footprint': [pl.rnd (L, 2), W]},
	}
