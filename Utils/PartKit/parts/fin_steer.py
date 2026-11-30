# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Steerable fin: an all-moving fin on a spindle, surface-mounted, in two
sizes (the fixed fins' planforms).

Chosen over a hinged rudder because small launchers' and missiles' control
fins are built so: the whole blade turns on one spindle at 38 % of its root
chord, over a fixed root fairing that houses the actuator. The fairing is a
low pedestal with the blade's own section (a bolted base plate whose skirt
reaches 3 cm below the mount plane, a fillet, a flat machined top), with an
actuator cover and a harness plug on its side; the spindle's collar shows
in the gap under the blade's root rib. The blade is the fixed fin's
(fin.py: skins over ribs and spars, bare leading edge, tip cap).

The blade is its own mesh groups (labels blade_*), turned by the animation
`steer` about the spindle: modelled neutral at state 0.5, 20 degrees either
way. Shared tiling materials and decal quads.
"""

import math
import partlib as pl
import kitdefs as kd
import fin as fn

TYPE = {
	'type': 'fin_steer', 'title': 'Steerable fin', 'category': 'Aero', 'class': 'medium',
	'surface': 'attach',
	'makes': {'airfoil': {'model': 'flatplate'}, 'surface': {'anim': 'steer', 'type': 'auto', 'delay': 0.5},
		'animation': {'id': 'steer', 'initial': 0.5, 'start': 0.5}},
}

# [aero] the design dynamic pressure the joint holds full control at [Pa]: a small launcher's max-q
# (Pegasus, the refs' missiles), a plane at 220 m/s at sea level
Q_DESIGN = 30000.0

REFS = [
	('KSC-06pd0262', 'https://images.nasa.gov/details/KSC-06pd0262'),
	('X-15 Configurations ', 'https://images.nasa.gov/details/LRC-1958-B701_P-01975'),
	('Pegasus XL CYGNSS Fin Installation', 'https://images.nasa.gov/details/VAFB-20160921-PH_RNB01_0030'),
	('Pegasus ICON Fin Installation', 'https://images.nasa.gov/details/VAFB-20170708-PH_RNB02_0004'),
	('Pegasus ICON Fin Installation', 'https://images.nasa.gov/details/VAFB-20170708-PH_RNB02_0008'),
	('Pegasus ICON Fin Arrival and Installation', 'https://images.nasa.gov/details/VAFB-20180730-PH_RKB01_0007'),
]

DEFL = 20.0      # full deflection either way [deg]
US = 0.38        # the spindle's place along the root chord
GAP = 0.014      # between the fairing's top and the blade's root rib [m]

def sizes ():
	return [{'id': k, 'title': fn.SIZES[k]['title']} for k in ('s', 'l')]

ACT = pl.shared ('kit_metal', (0.42, 0.43, 0.45), 'actuator')

def build (part, sz, look):
	g = dict (fn.SIZES[sz['id']])
	D, fh = g['D'], g['fh']
	hp = fh + 0.9 * g['hf']                    # the pedestal's top
	y0 = hp + GAP
	stub = fn.Blade (g['cr'], g['ct'], g['span'], g['off'], g['tr'] * 1.25, g['tt'])    # the pedestal: the root section, a little fatter
	bl = fn.Blade (g['cr'], g['ct'], g['span'], g['off'], g['tr'], g['tt'], y0=y0)
	bl.span = g['span'] - y0; bl.y1 = g['span']                                          # (the same tip as the fixed fin's)
	bl.off = g['off'] * bl.span / g['span']; bl.ct = g['ct']
	bl.cr = g['cr'] + (g['ct'] - g['cr']) * y0 / g['span']; bl.zle = g['cr'] / 2 - g['off'] * y0 / g['span']
	bl.tr = g['tr']
	g['fh'], g['hf'] = 0.0, 0.0
	labels = fn.blade_pieces (part, bl, g, label='blade_', root_rib=True)

	# the pedestal: skirt, base plate with its bolts, fillet, a flat top
	rows = [(-0.030, D), (fh, D), (fh, D * 0.50), (fh + 0.25 * (hp - fh), D * 0.30), (fh + 0.6 * (hp - fh), D * 0.20), (hp - 0.004, D * 0.16), (hp, D * 0.16 - 0.004)]
	fn.base_loft (part, stub, g, rows, [(0, 2, fn.PLATE), (2, 6, fn.FILLET)], ['base_plate', 'fairing'])
	top = pl.new_bm ()
	us = fn.US_ALL
	loop = [stub.pt (hp, u, 1, D * 0.16 - 0.004) for u in reversed (us)] + [stub.pt (hp, u, -1, D * 0.16 - 0.004) for u in us[1:-1]]
	top.faces.new ([top.verts.new ((p[0], hp, p[2])) for p in loop])
	top.normal_update ()
	if top.faces[:][0].normal[1] < 0:
		import bmesh
		bmesh.ops.reverse_faces (top, faces=top.faces[:])
	part.add (pl.uv_box (top), fn.PLATE, 'fairing_top', smooth=None)
	bolts = fn.flange_bolts (stub, fh, D * 0.76, 0.085 if D < 0.07 else 0.12)
	bb = pl.new_bm ()
	fn.studs (bb, [(p - pl.Vector ((0, 0.0005, 0)), (0, 1, 0)) for p in bolts], g['bolt'] * 1.55, 0.0025, n=10)
	fn.studs (bb, [(p + pl.Vector ((0, 0.002, 0)), (0, 1, 0)) for p in bolts], g['bolt'], g['bolt'] * 0.75, n=6)
	part.add (pl.uv_box (bb), fn.METAL, 'bolts', smooth=30, lod=False)

	# the spindle: its collar on the pedestal's top, the shaft up into the blade
	zs = g['cr'] / 2 - US * g['cr']
	rs = 0.30 * g['cr'] * g['tr']
	col = pl.lathe ([(rs * 1.5, hp - 0.002), (rs * 1.5, hp + GAP * 0.45), (rs, hp + GAP * 0.45), (rs, y0 + 0.004)], 20)
	part.add (pl.uv_box (pl.move (pl.rot (col, 'x', -90), (0, 0, zs))), fn.METAL, 'spindle', smooth=40)

	# the actuator's cover on the pedestal's side (+x), bolted; a harness plug behind it
	f = g['cr']
	zc = zs - 0.02 * f
	ya, yb = fh + 0.22 * (hp - fh), fh + 0.80 * (hp - fh)
	def side_x (y, z, lift):
		u = (stub.at (y)[0] - z) / stub.at (y)[1]
		return stub.pt (y, u, 1, lift), stub.normal (y, u, 1)
	dfil = lambda y: D * (0.30 + (0.16 - 0.30) * (y - ya) / (hp - ya)) + 0.004
	zz = fn.frange (zc - 0.16 * f, zc + 0.16 * f, 0.04 * f)
	cov = pl.new_bm ()
	rows_c = [[side_x (y, z, dfil (y))[0] for z in zz] for y in (ya, yb)]
	fn.grid (rows_c, bm=cov)
	per = rows_c[0] + rows_c[1][::-1]
	low = [pl.Vector ((p[0] - 0.012, p[1], p[2])) for p in per]
	vp = [cov.verts.new (p) for p in per]; vl = [cov.verts.new (p) for p in low]
	for q in range (len (per)):
		q1 = (q + 1) % len (per)
		cov.faces.new ([vp[q], vp[q1], vl[q1], vl[q]])
	import bmesh
	bmesh.ops.remove_doubles (cov, verts=cov.verts[:], dist=1e-7)
	fn.orient (cov, lambda p: pl.Vector ((0.0, p[1], p[2])))
	part.add (pl.uv_box (cov), ACT, 'actuator_cover', smooth=30)
	ci = []
	for z in fn.frange (zz[0] + 0.012, zz[-1] - 0.012, 0.05 * f):
		for y in (ya + 0.008, yb - 0.008):
			P, nv = side_x (y, z, dfil (y))
			ci.append ((P, (1, 0, 0)))
	part.add (pl.uv_box (fn.studs (pl.new_bm (), ci, g['rivet'] * 1.1, g['rivet'] * 0.5)), fn.RIVET, 'bolts', smooth=60, lod=False)
	P, nv = side_x ((ya + yb) / 2, zz[0] - 0.05 * f, dfil ((ya + yb) / 2) - 0.004)
	plug = pl.lathe ([(0.016 * f + 0.006, 0.0), (0.016 * f + 0.006, 0.018), (0.012 * f + 0.004, 0.022), (0.012 * f + 0.004, 0.035), (0.0, 0.035)], 12)
	part.add (pl.uv_box (pl.along (plug, P - pl.Vector ((0.006, 0, 0)), P + pl.Vector ((1, 0, 0)))), fn.DARK, 'plug', smooth=40, detail=True)

	# a stencil on the pedestal's other side; the hinge mark on the blade
	P, nv = side_x ((ya + yb) / 2 - 0.015 - 0.01 * f, zc, 0.0)
	hgt = 0.03 if f < 1.5 else 0.05
	part.add (pl.decal_flat ('txt_caution', (-abs (P[0]) - dfil ((ya + yb) / 2), (ya + yb) / 2 - hgt / 2, zc + hgt * 2.5), (0, 0, -1), (0, 1, 0), hgt, lift=0.004), pl.DECAL, 'decals')

	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), g['node'], up=(0, 0, 1))
	part.pivot ('steer', 'blade', labels, (0, y0, zs), (0, 1, 0), angle=2 * DEFL, range_=(0.0, 1.0))
	fn.blade_hull (part, bl, bl.y1 + 0.5 * bl.at (bl.y1)[2])
	ush = [0.0, 0.008, 0.03, 0.065, 0.12, 0.35, 0.7, 1.0]
	hpts = [tuple (p) for p in stub.outline (-0.030, D, ush) + stub.outline (fh, D, ush)] + [(p[0], hp, p[2]) for p in stub.outline (hp, D * 0.16, ush)]
	part.hull (hpts)

	pf, d = fn.numbers (bl, g, 0.0, '30 % for the pedestal, spindle and actuator')
	d['mass'] = round (pf['area'] * 24.0 * 1.30, 1)
	lam = bl.ct / bl.cr
	yc = y0 + bl.span / 3.0 * (1 + 2 * lam) / (1 + lam) * 0.8
	d['cg'] = [0, pl.rnd (yc, 3), pl.rnd (bl.at (yc)[0] - 0.45 * bl.at (yc)[1], 3)]
	# the control: the whole blade. dcl: a flat plate's lift slope at this aspect (Helmbold, the pair's
	# aspect 2 b2 / S) times the deflection
	A = 2 * pf['aspect']
	slope = 2 * math.pi * A / (2 + math.sqrt (4 + A * A))
	d['control'] = {'area': pf['area'], 'dcl': pl.rnd (slope * math.radians (DEFL), 3), 'dclRule': 'Helmbold lift slope %.2f per rad at the pair\'s aspect %.2f x %g deg' % (slope, A, DEFL),
		'ref': pf['cp'], 'axis': [0, 1, 0], 'hinge': [0, pl.rnd (y0, 4), pl.rnd (zs, 4)], 'deflectionDeg': DEFL}
	# [aero] the joint holds the blade's own control load: full deflection plus 10 degrees of incidence
	# (the slope above) at the design dynamic pressure, as a load factor on the part's own mass (the
	# structure's lowest spread, 0.9; its safety factor comes on top). Aero loads, not the blade's weight,
	# size a control fin: the factor is far above a tank's 6.
	cl = slope * math.radians (DEFL + 10.0)
	load = Q_DESIGN * pf['area'] * cl
	lf = 5 * math.ceil (load / (9.81 * d['mass'] * 0.9) / 5)
	items = list (d.items ())
	k = [n for n, _ in items].index ('structure')
	items[k] = ('structure', {'loadFactor': lf})
	items.insert (k + 1, ('loadRule', 'full deflection + 10 deg (CL %.2f) at %g kPa (%.0f m/s at sea level): %.1f kN on %.1f kg' % (cl, Q_DESIGN / 1000, math.sqrt (2 * Q_DESIGN / 1.225), load / 1000, d['mass'])))
	d = dict (items)
	d['animationStates'] = {'steer': {'modelled': 0.5, 'show': 0.5}}
	d.update ({'span': g['span'], 'rootChord': g['cr'], 'tipChord': g['ct'], 'footHalfWidth': pl.rnd (stub.cr * stub.tr / 2 + D, 3)})
	return d
