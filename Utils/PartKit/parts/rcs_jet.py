# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""RCS jet: a single attitude thruster of the 400 N class on its own small
base, firing straight away from the host's skin. The same thruster as the
RCS block's (rcs_block.py: its injector head with a valve pair, a coated
refractory-metal chamber, throat and bell).

Built as single thrusters are mounted: a base plate bolted to the skin (its
skirt sinks 3 cm into it), a short conversion-coated pedestal, the thruster
on it with its two solenoid valves, a small heat shield collar under the
bell, two feed lines and a harness lead up from fittings on the base.
Factory clean: the nozzle carries heat tint only.

Frame: surface-mounted. The mount plane is y = 0, +y away from the host,
+z towards the host's nose; the mount node is at the origin; the jet's
exhaust goes along +y.

Labels: block (base, pedestal, collar), nozzles, valves, lines (valves and
lines are thin detail: flagged, no hulls), base_bolts.
"""

import math
from mathutils import Vector
import partlib as pl
import kitdefs as kd
import proplib as pp
import rcs_block as rb

TYPE = {
	'type': 'rcs_jet', 'title': 'RCS jet', 'category': 'Thrusters', 'class': 'small',
	'surface': 'attach',
	'makes': {'rcs': dict (kd.ATTITUDE)},
}

REFS = rb.REFS

def sizes ():
	return [{'id': 's', 'title': 'Single jet'}]

YB = 0.050          # the pedestal's top (the thruster's mounting face) above the mount plane

MACH = pl.zone ('base_metal', (0.92, 0.93, 0.95), 'machined', metal=0.6)
STEEL = pl.zone ('base_metal', (0.86, 0.87, 0.90), 'stainless', metal=0.65)
ALODINE = pl.zone ('base_steel', (1.30, 1.10, 0.62), 'alodine', rough=-0.05, metal=0.6, bump=0.5)
PAINT = pl.zone ('base_paint', (0.86, 0.87, 0.86), 'paint')
BLACK = pl.zone ('base_paint', pp.S (0.10, 0.10, 0.11), 'black')
CADMIUM = pl.zone ('base_metal', pp.S (0.88, 0.78, 0.48), 'cadmium', metal=0.5)
RUBBER = pl.zone ('base_rubber', (1, 1, 1), 'rubber')
AN_BLUE = pl.zone ('base_metal', pp.S (0.16, 0.30, 0.72), 'an_blue', metal=0.5)
SHIELD = pl.zone ('base_metal', (1.0, 0.99, 0.95), 'heat_shield', metal=0.55)

def build (part, sz, look):
	highs = {}
	def high (bm, mat): highs.setdefault (mat, []).append (bm)

	# the base: a plate bolted to the skin, its skirt sunk 3 cm into it; a machined pad on it
	part.add (rb.yprism (rb.rrect (0.150, 0.150, 0.028), -0.030, 0.006, dens=0.6, hidden=0.1), PAINT, 'block', bevel=0.002)
	part.add (rb.yprism (rb.rrect (0.134, 0.134, 0.020), 0.004, 0.012), MACH, 'block', bevel=0.0015)
	bolts = [(sx * 0.052, sz_ * 0.052) for sx in (-1, 1) for sz_ in (-1, 1)]
	part.add (pl.join (*[rb.ybolt (x, z, 0.012, 0.006) for x, z in bolts]), CADMIUM, 'base_bolts', lod=False, high=True)
	high (pl.join (*[pl.move (rb.up (pl.lathe ([(0.0105, 0.0), (0.0105, 0.0015), (0.0, 0.0015)], 12)), (x, 0.012, z)) for x, z in bolts]), STEEL)
	# the pedestal: a short coated post with a foot flange, the thruster's mounting face on top
	ped = pl.lathe ([(0.050, 0.012), (0.050, 0.018), (0.043, 0.020), (0.043, YB), (0.0, YB)], 16)
	part.add (rb.up (ped), ALODINE, 'block', smooth=40, bevel=0.0015)
	high (rb.up (pl.bolts_on_circle (0.0465, 8, 0.018, r=0.003, h=0.0025)), CADMIUM)

	# the thruster: its axis +y, its mounting face on the pedestal (the block's thruster starts at s = S0)
	C = Vector ((0, YB - rb.S0, 0))
	e = Vector ((0, 1, 0))
	n = Vector ((0, 0, 1))
	mats = rb.nozzle_mats (C, e, 'j1')
	for m in mats: rb.axis_grad (m, e)
	ex, tips = rb.thruster (part, C, e, n, mats, high, spread=28.0)
	# a heat shield collar under the bell: a dished disc on three standoffs from the chamber's flange
	ys = C.y + 0.158
	col = pl.lathe ([(rb.r_out (0.158) + 0.004, ys), (rb.r_out (0.158) + 0.004, ys - 0.004), (0.060, ys - 0.012), (0.064, ys - 0.012), (0.064, ys - 0.009), (rb.r_out (0.158) + 0.009, ys + 0.002)], 16)
	part.add (rb.up (pl.move (col, (0, 0, 0))), SHIELD, 'block', smooth=50, bevel=0.0008)
	st = []
	for a in (30.0, 150.0, 270.0):
		h = rb.hdir (a)
		st.append (pl.rod (h * 0.034 + Vector ((0, C.y + rb.S_INJ - 0.002, 0)), h * 0.052 + Vector ((0, ys - 0.011, 0)), 0.0028, n=5, dens=0.6))
	part.add (pl.join (*st), STEEL, 'lines', detail=True, lod=False)

	# the harness: a connector on the base's -x, -z corner, a lead to each valve; two feed lines from fittings on
	# the +x, -z corner into the pedestal's foot
	uA = Vector ((-1, 0, -1)).normalized ()
	def dA (d, y): return uA * d + Vector ((0, y, 0))
	con = pl.lathe ([(0.010, 0.0), (0.010, 0.010), (0.0075, 0.012), (0.0075, 0.020), (0.0, 0.020)], 8)
	part.add (pl.move (rb.up (con), dA (0.070, 0.012)), CADMIUM, 'lines', smooth=40, bevel=0.001, detail=True)
	leads = []
	for p, d in tips:
		leads.append (pp.line ([p - d * 0.002, p + d * 0.014, Vector ((p.x * 1.25, 0.062, p.z * 1.25 - 0.012)), dA (0.070, 0.058), dA (0.070, 0.030)], 0.003, bend=0.014, n=4, dens=0.6))
	part.add (pl.join (*leads), RUBBER, 'lines', smooth=60, detail=True, lod=False)
	uB, tB = Vector ((1, 0, -1)).normalized (), Vector ((1, 0, 1)).normalized ()
	feed, nuts = [], []
	for sg in (-1, 1):
		o = tB * (sg * 0.012)
		def dB (d, y): return uB * d + o + Vector ((0, y, 0))
		feed.append (pp.line ([dB (0.068, 0.014), dB (0.068, 0.034), dB (0.040, 0.034)], 0.004, bend=0.012, n=5, dens=0.7, segs=3))
		nuts.append (pl.move (rb.up (pl.lathe ([(0.0075, 0.0), (0.0075, 0.007), (0.0, 0.007)], 6, dens=0.7)), dB (0.068, 0.012)))
	part.add (pl.join (*feed), STEEL, 'lines', smooth=60, detail=True)
	part.add (pl.join (*nuts), AN_BLUE, 'lines', detail=True, lod=False)

	# bake-only detail, by surface; the bake
	for mat, bms in highs.items (): part.add_high (pl.join (*bms), mat, bevel=0.0006)
	pp.bake (part, 'rcs_jet', extrusion=0.006, ray=0.02, ao_dist=0.15)

	# the node, the thruster, collision shapes
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), 0.15, up=(0, 0, 1))
	part.thruster ('j1', ex, e, group='rcs', radius=rb.R_EX)
	part.hull ([(x, y, z) for x, z in rb.rrect (0.150, 0.150, 0.028, 2) for y in (-0.030, 0.012)])              # the base
	pp.hull_rev (part, [(0.050, 0.012), (0.043, YB), (rb.R_FL, YB + 0.007)], (0, 0, 0), (0, 1, 0), 10)        # the pedestal
	pp.hull_rev (part, [(rb.R_FL, rb.S0), (0.064, 0.150), (rb.r_out (rb.S_EX) + 0.002, rb.S_EX)], C, C + e, 10)   # the thruster and its collar

	# the numbers: the thruster with its valves 1.4 kg, pedestal, base, collar and leads 1.1 kg
	return {
		'mass': 2.5, 'massRule': 'thruster with valves 1.4 kg + pedestal, base, collar and leads 1.1 kg',
		'cg': [0, 0.09, 0], 'inertia': 'auto',
		'structure': {'loadFactor': 8},
	}
