# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Tank: a propellant tank between two skirts, in three lengths per
diameter and two looks (white paint; sprayed foam insulation).

Built as tanks are: a welded barrel with weld lands, an elliptical dome
at each end nested in a stiffened skirt, the standard joint ring at both
ends; outside a cable raceway, a pressurisation line on standoffs, fill and
drain and vent fittings, an access door in each skirt. A big skin: shared
tiling materials, its individuality from geometry and decal quads.
"""

import math
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'tank', 'title': 'Tank', 'category': 'Tanks', 'class': 'medium',
	'looks': {'painted': 'White paint', 'insulated': 'Foam insulation'},
	'propellant': {'choices': ['kerosene', 'hydrogen', 'fusion'], 'byLook': {'painted': 'kerosene', 'insulated': 'hydrogen'}},
	'surface': 'host',
	'makes': {'tank': {'fill': 0.96}},
}

# what the proportions and details were taken from (public domain, NASA; linked, not copied)
REFS = [
	('S-IVB stage in assembly: skirts, weld lands, tunnel', 'https://images.nasa.gov/details/6754387'),
	('Saturn V S-II stage: stiffened skirts, systems tunnel', 'https://images.nasa.gov/details/6864561'),
	('External tank: sprayed foam, ribbed intertank, lines on standoffs', 'https://images.nasa.gov/details/KSC-08pd1296'),
	('Delta II first stage: painted tank, raceway', 'https://images.nasa.gov/details/KSC-07pd2298'),
]

SKIRT = 0.60     # each skirt's length [m]
DOME = 0.55      # a dome's depth [m]
WALL = 0.025     # skirt and tank wall, to the inner surface [m]

def sizes ():
	out = []
	for d in (3.0,):
		for mult, word in ((1, 'short'), (2, 'medium'), (4, 'long')):
			L = d * mult
			out.append ({'id': '%02dx%02d' % (round (d * 10), round (L)), 'title': '%.1f m, %s' % (d, word), 'diameter': d, 'length': L})
	return out

WHITE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
FOAM = pl.shared ('kit_foam', (1, 1, 1), 'foam')
FOAM_RIB = pl.shared ('kit_stiffened', (0.80, 0.42, 0.16), 'foam_ribbed')
FOAM_SKIN = pl.shared ('kit_skin', (0.80, 0.42, 0.16), 'foam_smooth')
STIFF = pl.shared ('kit_stiffened', (0.93, 0.93, 0.92), 'white_stiffened')
METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PRIMER = pl.shared ('kit_stiffened', (0.50, 0.56, 0.30), 'primer')
DOME_METAL = pl.shared ('kit_skin', (0.52, 0.57, 0.34), 'dome')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')

def dome_profile (R, z_rim, depth, n=9):
	"""an elliptical dome from its apex (on the axis) to its rim at z_rim; depth < 0: the apex below the rim"""
	return [(R * math.sin (math.pi / 2 * k / n), z_rim - depth * math.cos (math.pi / 2 * k / n)) for k in range (n + 1)]

def build (part, sz, look):
	d, L = sz['diameter'], sz['length']
	R, n = d / 2, kd.sides (d)
	k = pl.tiles_about (R)
	foam = look == 'insulated'
	skin, skirt = (FOAM, FOAM_RIB) if foam else (WHITE, STIFF)
	Ri = R - WALL

	# the outer skin, aft to forward: ring, skirt, barrel with weld lands, skirt, ring
	for z, up in ((0.0, True), (L, False)):
		ring, bolts = pl.joint_ring (d, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)
	lip = kd.RING_PROFILE[-1][1]
	part.add (pl.lathe ([(R, lip), (R, SKIRT - 0.08)], n, tiles=k, v0=0.0), skirt, 'skirts')
	part.add (pl.lathe ([(R, L - SKIRT + 0.08), (R, L - lip)], n, tiles=k, v0=0.0), skirt, 'skirts')
	prof = []
	nseg = max (1, round ((L - 2 * SKIRT) / 2.0))
	lands = [SKIRT + (L - 2 * SKIRT) * i / nseg for i in range (nseg + 1)]
	h = 0.004 if not foam else 0.012     # (a weld land; under foam a faired ramp)
	w = 0.08 if not foam else 0.14
	for zl in lands:
		prof += [(R, zl - w), (R + h, zl - w + (0.006 if not foam else 0.05)), (R + h, zl + w - (0.006 if not foam else 0.05)), (R, zl + w)]
	part.add (pl.lathe (prof, n, tiles=k, v0=(SKIRT - w) / pl.T), skin, 'barrel', smooth=30)

	# inside the skirts: the wall (primer over stringers), the domes
	part.add (pl.lathe ([(Ri, SKIRT), (Ri, 0.025), (R + kd.RING_PROFILE[0][0], 0.025)], n, tiles=k), PRIMER, 'skirt_inside')
	part.add (pl.lathe ([(R + kd.RING_PROFILE[0][0], L - 0.025), (Ri, L - 0.025), (Ri, L - SKIRT)], n, tiles=k), PRIMER, 'skirt_inside')
	dome_mat = FOAM if foam else DOME_METAL
	part.add (pl.lathe (dome_profile (Ri, SKIRT, DOME), n, tiles=k), dome_mat, 'domes')
	part.add (pl.lathe (dome_profile (Ri, L - SKIRT, -DOME)[::-1], n, tiles=k), dome_mat, 'domes')
	# the aft dome's outlet (a flanged sump) and the forward dome's manhole cover, each on its bolt circle
	sump = pl.lathe ([(0.0, 0.005), (0.20, 0.005), (0.20, 0.03), (0.16, 0.03), (0.16, SKIRT - DOME + 0.03)], 24, tiles=1)
	part.add (sump, METAL, 'fittings')
	part.add (pl.uv_box (pl.bolts_on_circle (0.18, 12, 0.03, r=0.008, h=0.006, down=False)), METAL, 'fitting_bolts', lod=False)
	cover = pl.lathe ([(0.30, L - SKIRT + DOME - 0.045), (0.30, L - SKIRT + DOME + 0.0), (0.0, L - SKIRT + DOME + 0.0)], 24, tiles=1)
	part.add (cover, METAL, 'fittings')
	part.add (pl.uv_box (pl.bolts_on_circle (0.27, 16, L - SKIRT + DOME, r=0.008, h=0.006)), METAL, 'fitting_bolts', lod=False)

	# the cable raceway along +y: a shallow tunnel with ramped ends, strapped every 0.75 m
	z0, z1 = 0.20, L - 0.20
	rw, rh = 0.11, 0.065
	def tunnel (za, zb, hw, hh):
		a = math.asin (hw / R)
		pts = [(R * math.sin (-a) , R * math.cos (a) - 0.004), (R * math.sin (a), R * math.cos (a) - 0.004), (hw * 0.8, R + hh), (-hw * 0.8, R + hh)]
		b = pl.prism ([(x, y) for x, y in pts], zb - za)
		return pl.move (b, (0, 0, za))
	race = tunnel (z0 + 0.12, z1 - 0.12, rw, rh)
	for za, zb, zt in ((z0, z0 + 0.12, z0 + 0.12), (z1, z1 - 0.12, z1 - 0.12)):
		# (a ramp: the tunnel's end section drawn in to the skin)
		a = math.asin (rw / R)
		tip = [(-rw * 0.8, R * math.cos (a) - 0.004, za), (rw * 0.8, R * math.cos (a) - 0.004, za)]
		end = [(-rw, R * math.cos (a) - 0.004, zb), (rw, R * math.cos (a) - 0.004, zb), (rw * 0.8, R + rh, zb), (-rw * 0.8, R + rh, zb)]
		b = pl.new_bm ()
		vt = [b.verts.new (p) for p in tip]; ve = [b.verts.new (p) for p in end]
		b.faces.new ([vt[0], vt[1], ve[2], ve[3]]); b.faces.new ([vt[0], ve[3], ve[0]]); b.faces.new ([vt[1], ve[1], ve[2]])
		import bmesh
		bmesh.ops.recalc_face_normals (b, faces=b.faces[:])
		race = pl.join (race, b)
	part.add (pl.uv_box (race), FOAM_SKIN if foam else WHITE, 'raceway', smooth=20)
	straps = []
	zs = z0 + 0.5
	while zs < z1 - 0.3:
		straps.append (pl.move (pl.box (2 * rw + 0.05, 0.012, 0.04, (0, R + rh + 0.004, 0)), (0, 0, zs)))
		for sx in (-1, 1): straps.append (pl.move (pl.box (0.012, rh + 0.02, 0.04, (sx * (rw + 0.02), R + rh / 2 - 0.012, 0)), (0, 0, zs)))
		zs += 0.75
	part.add (pl.uv_box (pl.join (*straps)), METAL, 'straps', detail=True, lod=False)

	# the pressurisation line on standoffs, from the forward skirt to the aft one (azimuth 250 deg)
	az = math.radians (250.0)
	ca, sa = math.cos (az), math.sin (az)
	def at (r, z): return (r * ca, r * sa, z)
	rl, off = 0.032, 0.075
	line = pl.tube ([at (R - 0.01, L - 0.34), at (R + off, L - 0.34), at (R + off, 0.34), at (R - 0.01, 0.34)], rl, n=10, bend=0.09)
	clamps = []
	zc = 0.9
	while zc < L - 0.6:
		clamps.append (pl.rod (at (R - 0.005, zc), at (R + off - rl * 0.5, zc), 0.012, n=6))
		clamps.append (pl.along (pl.lathe ([(rl + 0.006, 0), (rl + 0.006, 0.03)], 10, caps=(True, True)), at (R + off, zc - 0.015), at (R + off, zc + 0.015)))
		zc += 1.0
	for zf in (L - 0.34, 0.34):
		clamps.append (pl.along (pl.lathe ([(0.07, 0), (0.07, 0.012), (0.045, 0.012), (0.045, 0.03)], 12, caps=(False, False)), at (R - 0.002, zf), at (R + 0.1, zf)))
	part.add (pl.uv_box (line), METAL, 'lines', detail=True)
	part.add (pl.uv_box (pl.join (*clamps)), METAL, 'line_clamps', detail=True, lod=False)

	# fill and drain (aft) and vent (forward) fittings at azimuth 180: a flanged port with a cap; an access door on each skirt
	def port (zp, rp, azd):
		b = pl.lathe ([(rp * 1.5, 0.0), (rp * 1.5, 0.012), (rp, 0.012), (rp, 0.05), (rp * 0.6, 0.06), (0.0, 0.06)], 16, tiles=1)
		bl = pl.bolts_on_circle (rp * 1.27, 8, 0.012, r=0.006, h=0.005)
		b = pl.join (b, pl.uv_box (bl))
		a = math.radians (azd)
		return pl.along (b, (math.cos (a) * (R - 0.004), math.sin (a) * (R - 0.004), zp), (math.cos (a) * (R + 1), math.sin (a) * (R + 1), zp))
	part.add (pl.join (port (SKIRT + 0.45, 0.07, 180.0), port (SKIRT + 0.45, 0.05, 168.0), port (L - SKIRT - 0.40, 0.06, 180.0)), METAL, 'ports', detail=True)
	def door (zc, azd, w, hgt):
		"""a bolted cover plate following the skin"""
		m = 6
		a0 = math.radians (azd) - w / (2 * R)
		pts_lo, pts_hi = [], []
		b = pl.new_bm ()
		uvl, chl, _ = pl._layers (b)
		rows = []
		for zz in (zc - hgt / 2, zc + hgt / 2):
			rows.append ([b.verts.new (((R + 0.006) * math.cos (a0 + w / R * i / m), (R + 0.006) * math.sin (a0 + w / R * i / m), zz)) for i in range (m + 1)])
		for i in range (m):
			f = b.faces.new ([rows[0][i], rows[0][i + 1], rows[1][i + 1], rows[1][i]])
			f[chl] = 2
			for loop, (u, v) in zip (f.loops, ((i, 0), (i + 1, 0), (i + 1, 1), (i, 1))): loop[uvl].uv = (0.1 + u * w / m / pl.T, 0.1 + v * hgt / pl.T)
		# its edge: a rim down to the skin
		import bmesh
		ext = bmesh.ops.extrude_edge_only (b, edges=[e for e in b.edges if e.is_boundary])
		for v in [g for g in ext['geom'] if isinstance (g, bmesh.types.BMVert)]:
			r = math.hypot (v.co.x, v.co.y)
			v.co.x *= (R - 0.002) / r; v.co.y *= (R - 0.002) / r
		bmesh.ops.recalc_face_normals (b, faces=b.faces[:])
		bl = []
		for i in range (m + 1):
			for zz in (zc - hgt / 2 + 0.025, zc + hgt / 2 - 0.025):
				a = a0 + (0.025 + (w - 0.05) * i / m) / R
				bl.append (pl.along (pl.bolt (0.006, 0.004), ((R + 0.006) * math.cos (a), (R + 0.006) * math.sin (a), zz), ((R + 1) * math.cos (a), (R + 1) * math.sin (a), zz)))
		return b, pl.uv_box (pl.join (*bl))
	for zc, azd in ((0.33, 135.0), (L - 0.33, 315.0)):
		dr, bl = door (zc, azd, 0.50, 0.34)
		part.add (dr, METAL if not foam else FOAM_SKIN, 'doors', smooth=30)
		part.add (bl, METAL, 'door_bolts', lod=False)

	# markings: a flag, stencils at the fittings, roll marks; streaks below the ports
	ztop = L - SKIRT - 0.95
	flag_r = R + 0.004 + (0.0 if True else 0)
	part.add (pl.decal_cyl ('flag_us', R, ztop, 0.50, 0.0, lift=0.004), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_vent', R, L - SKIRT - 0.62, 0.07, 180.0, lift=0.004), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_fill', R, SKIRT + 0.60, 0.06, 181.0, lift=0.004), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_drain', R, SKIRT + 0.585, 0.055, 167.0, lift=0.004), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('stain', R, SKIRT + 0.02, 0.46, 180.0, width=0.30, lift=0.0035), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('stain', R, L - SKIRT - 0.92, 0.50, 180.0, width=0.26, lift=0.0035), pl.DECAL, 'decals')
	if not foam:
		for azd in (45.0, 225.0):
			part.add (pl.decal_cyl ('checker', R, L - SKIRT - 0.42, 0.24, azd, lift=0.004), pl.DECAL, 'decals')
		part.add (pl.decal_cyl ('black', R, SKIRT + 0.10, 0.045, 0.0, wrap=True, lift=0.004), pl.DECAL, 'decals')
		part.add (pl.decal_cyl ('txt_nostep', R, L - 0.40, 0.06, 20.0, lift=0.004), pl.DECAL, 'decals')

	# nodes, collision shapes, the propellant volume
	part.node ('fwd', 'stack', (0, 0, L), (0, 0, 1), d, up=(0, 1, 0))
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), d, up=(0, 1, 0))
	part.hull_lathe ([(R + 0.004, 0.0), (R + 0.004, L)], 24)
	part.hull ([(x, y, z) for x in (-rw, rw) for y in (R - 0.05, R + rh) for z in (z0 + 0.1, z1 - 0.1)])
	vol = dome_profile (Ri, SKIRT, DOME) + dome_profile (Ri, L - SKIRT, -DOME)[::-1]
	part.volume ('tank', pl.lathe (vol, 32))

	# the numbers: mass = wall area x 15 kg/m2 (20 with foam) + 4 % fittings
	area = 2 * math.pi * R * L + 2 * 1.15 * math.pi * R * R
	mass = round (area * (17.5 if foam else 15.0) * 1.04 / 10.0) * 10.0
	return {
		'mass': mass, 'massRule': 'wall area %.1f m2 x %s kg/m2 + 4 %% fittings' % (area, '17.5 (foam)' if foam else '15'),
		'cg': [0, 0, pl.rnd (L / 2)], 'inertia': 'auto',
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 6},
	}
