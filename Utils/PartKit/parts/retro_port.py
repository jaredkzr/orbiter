# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Retro port: a reverse-thrust engine under a low flat round blister
blended into a spaceplane's skin (a nose side), firing forward through a
port that one visor door closes, as a delta-glider's retro engines do.

Built as flush fairings and hinged covers are (rework 1, the user's look
review U14): a painted fairing whose section is a lens meeting the skin
tangentially (its skirt sinks 3 cm into the skin), 16 cm high and 0.8 m wide
at its front, its aft end round (rework 2, U15: flatter and rounder); a bulkhead across its front with the port; ahead of
it the rounded nose of the blister is the visor, one shell (painted outside,
bare aluminium with stiffeners inside) hinged along the fairing's crown at
the bulkhead: it lifts 75 degrees, up and forward, clear of the plume. A band
round the bulkhead's edge frames the visor. The two families differ at a
glance:

- look fusion (fictional): a dark ceramic heat-shield nose on the visor and
  a dark ceramic frame band; inside, a copper coil hoop round the port, a
  ceramic liner, a tungsten emitter;
- look hydrogen: an all-painted visor and a bright, heat-tinted tube-wall
  cooling band; inside, a cooled bell with a rolled lip.

Factory clean: heat tint only. Two sizes: m (a delta-glider's retro: 34 kN on
a Future ship) and s (m scaled 0.58, a third of the thrust), one bake (s is
m's model and texels scaled).

Frame: surface-mounted. The mount plane is y = 0, +y away from the host,
+z towards the host's nose; the mount node is at the origin; the exhaust
goes along +z (the thrust is aft). The mesh is modelled with the visor open
(the animation doors at 1); a ship starts with it shut.
The port can fire with its visor shut: the definition format cannot tie a
thruster to an animation state.

Labels: housing (fairing, bulkhead, band, hinge), nozzle, visor (the moving
shell: flagged, no hulls).
"""

import math, os
import bmesh
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd
import proplib as pp
import rcs_block as rb
import hover_grille as hg

KEY = 'retro_port'
OPEN = 75.0      # the visor's lift [deg]

TYPE = {
	'type': KEY, 'title': 'Retro port', 'category': 'Engines', 'class': 'medium',
	'surface': 'attach',
	'looks': {'fusion': 'Fusion (fictional)', 'hydrogen': 'Hydrogen'},
	'makes': {
		'thruster': {'group': 'retro'},
		'animation': {'id': 'doors', 'initial': 0, 'start': 0, 'duration': 3, 'sound': 'gear'},
		'action': {'id': 'retro_doors', 'label': 'Retro doors', 'key': 'O', 'do': {'toggle': 'doors'}, 'once': True},
	},
}

# what the construction and proportions were taken from (public domain, NASA; linked, not copied)
REFS = [
	('A shuttle orbiter\'s forward reaction control module being installed: thruster ports flush in the nose\'s side', 'https://images.nasa.gov/details/KSC-2009-6720'),
	('The forward reaction control module on its handling fixture: the ports\' spacing and their bulkhead', 'https://images.nasa.gov/details/KSC-2009-6716'),
	('An orbiter\'s external tank door open: its hinge arms, the bare structure inside, the seal', 'https://images.nasa.gov/details/KSC-2010-1070'),
	('An orbiter\'s side seen in orbit: flush doors and panels on a smooth skin', 'https://images.nasa.gov/details/iss016e005885'),
	('An orbital maneuvering pod opened up in the processing facility: engine bay structure', 'https://images.nasa.gov/details/KSC-2012-3416'),
	('A reaction control thruster in the laboratory: coated chamber and nozzle, bolted flange', 'https://images.nasa.gov/details/GRC-2005-C-01164'),
	('A Hall thruster on its mount: magnet poles about the exit, harness', 'https://images.nasa.gov/details/GRC-2017-C-01056'),
]

def sizes ():
	return [{'id': 'm', 'title': 'Standard'}, {'id': 's', 'title': 'Small'}]

# kit thrust (Legacy ships); Real and Future ships take tech.json's groups.retro thrust for size m (Future: the DG's
# 34 kN, Real: the OMS's 26.7 kN) and the kit's ratio for s
THRUST = {'m': 42.5e3, 's': 13.75e3}
SCALE = {'m': 1.0, 's': 0.58}

# the fairing (m): half width W2 and height H at the bulkhead ZB, the tail's length LT behind it, the visor's
# length LV ahead of it; the port's centre height and radii; the visor's shell
W2, H, ZB, LT, LV = 0.40, 0.16, 0.20, 0.70, 0.24
YC, R_EX, R_LIP = 0.080, 0.058, 0.066
ZE = ZB + 0.008           # the exit plane: the lip (or the hoop) stands 8 mm proud of the bulkhead
D = 0.008
NT = 25                   # points across the lens
YH = H - 0.004            # the visor's hinge line (along x, on the crown at the bulkhead)

def lens (sw, sh, t):
	"""a point of the section scaled (sw, sh), at t in [0, pi] (t = 0: x = +w, on the skin): the lens meets the skin
	tangentially (y = h (1 - (x/w)^2)^1.5)"""
	return (W2 * sw * math.cos (t), H * sh * math.sin (t) ** 3)

def section (sw, sh, z, skirt=True):
	pts = [(W2 * sw, -0.03)] if skirt else []
	pts += [lens (sw, sh, math.pi * j / (NT - 1)) for j in range (NT)]
	if skirt: pts.append ((-W2 * sw, -0.03))
	return [(x, y, z) for x, y in pts]

def inside_lens (x, y, skirt=-0.03):
	if y < skirt - 1e-9 or abs (x) > W2 + 1e-9: return False
	return y <= 0 or y <= H * max (0.0, 1 - (x / W2) ** 2) ** 1.5

def tail_stations (n=10):
	"""(sw, sh, z) behind the bulkhead: the blister's round aft end (an ellipse in plan and side view), the stations
	closer towards the end"""
	out = []
	for k in range (n):
		u = math.sin (math.pi / 2 * k / n)
		sw = math.sqrt (max (0.0, 1 - u * u))
		out.append ((sw, sw, ZB - LT * u))
	return out

def nose_stations (n=9):
	"""(s, z) of the visor's nose, from the bulkhead to just short of its tip"""
	return [(math.cos (math.pi / 2 * k / n * 0.97), ZB + LV * math.sin (math.pi / 2 * k / n * 0.97)) for k in range (n + 1)]

def loft (secs, tip=None, expect=None):
	"""quads between consecutive sections (the same point count), a fan to tip; all wound alike, the middle face
	facing expect (c -> a direction; default away from the section's foot)"""
	bm = pl.new_bm ()
	uvl, chl, dnl = pl._layers (bm)
	rings = [[bm.verts.new (p) for p in s] for s in secs]
	n = len (rings[0])
	fs = []
	for k in range (len (rings) - 1):
		for i in range (n - 1):
			f = bm.faces.new ([rings[k][i], rings[k][i + 1], rings[k + 1][i + 1], rings[k + 1][i]]); f[dnl] = 1.0; fs.append (f)
	if tip is not None:
		tv = bm.verts.new (tip)
		for i in range (n - 1):
			f = bm.faces.new ([rings[-1][i], rings[-1][i + 1], tv]); f[dnl] = 1.0; fs.append (f)
	bm.normal_update ()
	f = fs[(n - 1) // 2]
	c = f.calc_center_median ()
	want = expect (c) if expect else Vector ((c.x, c.y, 0))
	if f.normal.dot (want) < 0: bmesh.ops.reverse_faces (bm, faces=bm.faces[:])
	bm.normal_update ()
	return bm

def d_ray (a):
	"""the bulkhead's outline from the port's centre in the direction a: the distance to the section's edge"""
	dx, dy = math.cos (a), math.sin (a)
	lo, hi = 0.0, 1.0
	for _ in range (50):
		m = (lo + hi) / 2
		if inside_lens (dx * m, YC + dy * m): lo = m
		else: hi = m
	return lo

# ----------------------------------------------------------------------
# materials (zones: baked into the sheet flush, retro_port's quarters)

PAINT, MACH, STEEL, COPPER, TUNGSTEN, THROAT, CERAMIC, LIP = hg.PAINT, hg.MACH, hg.STEEL, hg.COPPER, hg.TUNGSTEN, hg.THROAT, hg.EMITTER, hg.LIP
ALU = pl.zone ('base_metal', (0.78, 0.80, 0.83), 'aluminium', metal=0.55)
COOLBAND = pl.zone ('base_tubes', (1.30, 1.06, 0.66), 'cooling_band', rough=0.1, metal=0.55)

def housing (part, high, look):
	secs = [section (sw, sh, z) for sw, sh, z in tail_stations ()]
	part.add (loft (secs, tip=(0.0, -0.01, ZB - LT)), PAINT, 'housing', smooth=50, bevel=0.002)
	# the band round the bulkhead's edge, 2 mm proud, and its aft step: dark ceramic (fusion) or a heat-tinted
	# cooling band (hydrogen)
	band = CERAMIC if look == 'fusion' else COOLBAND
	part.add (loft ([section (1.008, 1.012, ZB, skirt=False), section (1.008, 1.012, ZB - 0.035, skirt=False)]), band, 'housing', smooth=50, bevel=0.001)
	part.add (loft ([section (1.008, 1.012, ZB - 0.035, skirt=False), section (1.0, 1.0, ZB - 0.035, skirt=False)], expect=lambda c: Vector ((0, 0, -1))), band, 'housing', smooth=30)
	# the bulkhead: the section's outline to the port's lip, facing forward
	bm = pl.new_bm ()
	uvl, chl, dnl = pl._layers (bm)
	n = 48
	vo, vi, fs = [], [], []
	for i in range (n):
		a = -math.pi / 2 + 2 * math.pi * i / n
		r = d_ray (a)
		vo.append (bm.verts.new ((r * math.cos (a), YC + r * math.sin (a), ZB)))
		vi.append (bm.verts.new ((R_LIP * math.cos (a), YC + R_LIP * math.sin (a), ZB)))
	for i in range (n):
		j = (i + 1) % n
		f = bm.faces.new ([vo[i], vo[j], vi[j], vi[i]]); f[dnl] = 1.0; fs.append (f)
	bm.normal_update ()
	if fs[0].normal.z < 0: bmesh.ops.reverse_faces (bm, faces=bm.faces[:])
	part.add (bm, MACH, 'housing', smooth=30, bevel=0.0015)
	for i in range (12):
		a = 2 * math.pi * (i + 0.5) / 12
		high (pl.move (pl.bolt (0.0045, 0.003), ((R_LIP + 0.009) * math.cos (a), YC + (R_LIP + 0.009) * math.sin (a), ZB)), STEEL)
	# the hinge's fixed knuckles on the crown, either side of the visor's
	for x0, x1 in ((-0.08, -0.032), (0.032, 0.08)):
		part.add (pl.move (pl.rot (pl.lathe ([(0.007, 0.0), (0.007, x1 - x0)], 12, caps=(True, True)), 'y', 90), (x0, YH, ZB)), STEEL, 'housing', smooth=40)
	# fastener rows along the fairing's flanks (bake only)
	for sx in (-1, 1):
		for sw, sh, z in tail_stations ()[1:8]:
			t = 0.55 if sx > 0 else math.pi - 0.55
			x, y = lens (sw, sh, t)
			nrm = lens_normal (sw, sh, t)
			p = Vector ((x, y, z))
			high (pl.along (pl.bolt (0.0045, 0.003), p - nrm * 0.001, p + nrm), STEEL)
	# (no access panel outlines: on the round blister they baked as grey patches; rework 2)

def lens_normal (sw, sh, t):
	"""the section's outward normal (in x, y) at t"""
	dx, dy = -W2 * sw * math.sin (t), 3 * H * sh * math.sin (t) ** 2 * math.cos (t)
	v = Vector ((dy, -dx, 0))
	return v.normalized () if v.length > 1e-9 else Vector ((0, 1, 0))

def panel_plate (t0, t1, z0, z1, lift=0.0015, n=6):
	"""a thin plate on the fairing (as at the bulkhead's section) between t0..t1 and z0..z1 (bake detail: its edges
	are the panel's seams)"""
	def surf (t, z, o):
		x, y = lens (1.0, 1.0, t)
		return Vector ((x, y, z)) + lens_normal (1.0, 1.0, t) * o
	bm = pl.new_bm ()
	ts = [t0 + (t1 - t0) * i / n for i in range (n + 1)]
	top = [[bm.verts.new (surf (t, z, lift)) for t in ts] for z in (z0, z1)]
	bot = [[bm.verts.new (surf (t, z, -0.002)) for t in ts] for z in (z0, z1)]
	for i in range (n):
		bm.faces.new ([top[0][i], top[0][i + 1], top[1][i + 1], top[1][i]])
		bm.faces.new ([bot[0][i + 1], bot[0][i], bot[1][i], bot[1][i + 1]])
		bm.faces.new ([bot[0][i], bot[0][i + 1], top[0][i + 1], top[0][i]])
		bm.faces.new ([top[1][i], top[1][i + 1], bot[1][i + 1], bot[1][i]])
	bm.faces.new ([bot[0][0], top[0][0], top[1][0], bot[1][0]])
	bm.faces.new ([top[0][n], bot[0][n], bot[1][n], top[1][n]])
	bmesh.ops.recalc_face_normals (bm, faces=bm.faces[:])
	return bm

def nozzle (part, high, look):
	put = lambda b: pl.move (b, (0, YC, 0))
	if look == 'hydrogen':
		part.add (put (pl.lathe ([(R_LIP, ZB - 0.002), (R_LIP, ZE - 0.003), (R_LIP - 0.003, ZE), (R_EX + 0.003, ZE), (R_EX, ZE - 0.002)], 48)), LIP, 'nozzle', smooth=50, bevel=0.001)
		bell = pl.zone ('base_tubes', (0.50, 0.60, 1.00), 'retro_bell', rough=0.12, metal=0.45, grad=(ZB - 0.20, ZE, (1.42, 1.12, 0.62)))
		z0 = ZB - 0.20
		zs = [ZE - 0.002 - (ZE - 0.002 - z0) * (k / 12) ** 1.2 for k in range (13)]
		prof = [(0.026 + (R_EX - 0.026) * ((z - z0) / (ZE - 0.002 - z0)) ** 0.62, z) for z in zs]
		part.add (put (pl.lathe (prof, 48)), bell, 'nozzle', smooth=60)
		part.add (put (pl.lathe ([(0.026, z0), (0.036, z0 - 0.03), (0.0, z0 - 0.03)], 24)), THROAT, 'nozzle', smooth=40)
	else:
		part.add (put (pl.lathe ([(R_LIP + 0.003, ZB - 0.002), (R_LIP + 0.003, ZE - 0.002), (R_LIP, ZE), (R_EX + 0.002, ZE), (R_EX, ZE - 0.002), (R_EX, ZB - 0.020)], 48)), COPPER, 'nozzle', smooth=50, bevel=0.0015)
		liner = pl.zone ('base_steel', (0.50, 0.60, 1.00), 'retro_liner', rough=0.12, metal=0.45, grad=(ZB - 0.07, ZB - 0.02, (1.42, 1.12, 0.62)))
		part.add (put (pl.lathe ([(R_EX, ZB - 0.020), (R_EX - 0.006, ZB - 0.040), (0.055, ZB - 0.07)], 48)), liner, 'nozzle', smooth=60)
		part.add (put (pl.lathe ([(0.055, ZB - 0.07), (0.040, ZB - 0.13), (0.028, ZB - 0.17), (0.0, ZB - 0.18)], 32)), CERAMIC, 'nozzle', smooth=50)
		part.add (put (pl.lathe ([(0.013, ZB - 0.175), (0.009, ZB - 0.12), (0.0, ZB - 0.105)], 16)), TUNGSTEN, 'nozzle', smooth=50)
		for i in range (10):
			a = 2 * math.pi * (i + 0.5) / 10
			high (put (pl.box (0.007, 0.010, 0.006, centre=((R_LIP + 0.004) * math.cos (a), (R_LIP + 0.004) * math.sin (a), ZE - 0.004))), STEEL)

def visor (look):
	"""the visor, shut: an outer and an inner shell joined at their edges, each face wound explicitly. Returns bmeshes
	by material: (paint, nose (ceramic on fusion, else paint), inside)"""
	ts = [math.pi * j / (NT - 1) for j in range (NT)]
	st = nose_stations ()
	tipz = ZB + LV
	def outer (s, z, t):
		x, y = lens (s, s, t)
		return Vector ((x, max (y, 0.004), z))
	def inner (p):
		return Vector ((p.x * (1 - D / W2), 0.004 + (p.y - 0.004) * (1 - D / H), ZB + (p.z - ZB) * (1 - D / LV)))
	bm = pl.new_bm ()
	uvl, chl, dnl = pl._layers (bm)
	O = [[bm.verts.new (outer (s, z, t)) for t in ts] for s, z in st]
	I = [[bm.verts.new (inner (outer (s, z, t))) for t in ts] for s, z in st]
	to = bm.verts.new ((0, 0.012, tipz)); ti = bm.verts.new (inner (Vector ((0, 0.012, tipz))))
	c0 = Vector ((0, 0, ZB))
	kind = {}
	def F (vs, want, key):
		f = bm.faces.new (vs)
		f.normal_update ()
		c = f.calc_center_median ()
		w = (c - c0) if want == 'out' else (c0 - c) if want == 'in' else Vector (want)
		if f.normal.dot (w) < 0: f.normal_flip ()
		f[dnl] = 1.0
		kind[f] = key
	nk, nt = len (st), len (ts)
	nose_k = nk // 2      # (from here forward the outer shell is the nose)
	for k in range (nk - 1):
		ok = 'nose' if k >= nose_k else 'paint'
		for j in range (nt - 1):
			F ([O[k][j], O[k][j + 1], O[k + 1][j + 1], O[k + 1][j]], 'out', ok)
			F ([I[k][j + 1], I[k][j], I[k + 1][j], I[k + 1][j + 1]], 'in', 'inside')
		F ([O[k][0], O[k + 1][0], I[k + 1][0], I[k][0]], (0, -1, 0), 'paint')
		F ([O[k][-1], I[k][-1], I[k + 1][-1], O[k + 1][-1]], (0, -1, 0), 'paint')
	for j in range (nt - 1):
		F ([O[-1][j], O[-1][j + 1], to], 'out', 'nose'); F ([I[-1][j + 1], I[-1][j], ti], 'in', 'inside')
		F ([O[0][j + 1], O[0][j], I[0][j], I[0][j + 1]], (0, 0, -1), 'paint')      # the aft rim, at the bulkhead
	F ([O[-1][0], to, ti, I[-1][0]], (0, -1, 0), 'paint'); F ([O[-1][-1], I[-1][-1], ti, to], (0, -1, 0), 'paint')
	bm.normal_update ()
	bm.faces.index_update ()
	keys = [kind[f] for f in bm.faces]
	out = {}
	for key in ('paint', 'nose', 'inside'):
		b = pl.copy (bm)
		b.faces.ensure_lookup_table ()
		bmesh.ops.delete (b, geom=[b.faces[i] for i, kk in enumerate (keys) if kk != key], context='FACES_ONLY')
		for v in [v for v in b.verts if not v.link_faces]: b.verts.remove (v)
		out[key] = b
	bm.free ()
	return out

def visor_ribs ():
	"""stiffeners inside the visor (bake detail): ribs across it on its inner shell"""
	out = []
	for s, z in nose_stations ()[1:8:2]:
		pts = []
		for j in range (2, NT - 2):
			x, y = lens (s, s, math.pi * j / (NT - 1))
			pts.append (Vector ((x * (1 - D / W2), 0.004 + (max (y, 0.004) - 0.004) * (1 - D / H) - 0.005, ZB + (z - ZB) * (1 - D / LV))))
		out.append (pp.line (pts, 0.0045, bend=0.015, n=4, dens=0.6))
	return pl.join (*out)

def build (part, sz, look):
	k = SCALE[sz['id']]
	highs = {}
	def high (bm, mat): highs.setdefault (mat, []).append (bm)
	housing (part, high, look)
	nozzle (part, high, look)
	# the visor, shut, then lifted about its hinge (the mesh is modelled open)
	v = visor (look)
	ribs = visor_ribs ()
	hinge = (0.0, YH, ZB)
	knuckle = pl.move (pl.rot (pl.lathe ([(0.007, 0.0), (0.007, 0.060)], 12, caps=(True, True)), 'y', 90), (-0.030, YH, ZB))
	for b in list (v.values ()) + [ribs, knuckle]: pl.rot (b, (1, 0, 0), -OPEN, about=hinge)
	part.add (v['paint'], PAINT, 'visor', smooth=40, bevel=0.002, detail=True)
	part.add (v['nose'], CERAMIC if look == 'fusion' else PAINT, 'visor', smooth=40, bevel=0.002, detail=True)
	part.add (v['inside'], ALU, 'visor', smooth=40, detail=True)
	part.add (knuckle, STEEL, 'visor', smooth=40, detail=True)
	high (ribs, ALU)
	for mat, bms in highs.items (): part.add_high (pl.join (*bms), mat, bevel=0.0006)
	hg.bake (part, look, extrusion=0.004, ray=0.007, ao_dist=0.25)
	if k != 1.0:
		M = Matrix.Scale (k, 4)
		for o in part.col.objects:
			if o.type == 'MESH': o.data.transform (M)

	# the visor's hinge: along x on the crown (the mesh is modelled open: the angle is what it turns from shut)
	part.pivot ('doors', 'visor', ['visor'], (0.0, YH * k, ZB * k), (1, 0, 0), angle=-OPEN)
	# the node, the thruster, the hull (the fairing; the visor is a thin moving shell: no hulls)
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), round (0.6 * k, 2), up=(0, 0, 1))
	part.thruster ('retro', (0, YC * k, ZE * k), (0, 0, 1), group='retro', radius=(R_EX + 0.002) * k)
	pts = [(0.0, -0.01 * k, (ZB - LT) * k)]
	for sw, sh, z in [tail_stations ()[i] for i in (0, 2, 4, 6, 8)] + [(1.012, 1.012, ZE)]:
		pts += [(x * k, y * k, z * k) for x, y, z in section (sw, sh, z)]
	part.hull (pts)

	m, rule = hg.mass (THRUST[sz['id']], look, extra=6.0 * k * k, what='fairing and bulkhead')
	return {
		'thrust': THRUST[sz['id']], 'family': look,
		'mass': m, 'massRule': rule,
		'cg': [0, round (0.07 * k, 4), round (-0.05 * k, 4)], 'inertia': 'auto',
		'drag': {'cw': 0.1, 'area': round (0.09 * k * k, 4)},
		'structure': {'loadFactor': 8},
	}
