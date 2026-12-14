# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Tank: a propellant tank between two skirts, in three lengths (1, 2 and 4
diameters) at each of three diameters (3.0, 2.0, 1.3 m) and three looks
(white paint; the same with a roll pattern; sprayed foam insulation).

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
	'looks': {'painted': 'White paint', 'roll': 'White paint, roll pattern', 'insulated': 'Foam insulation'},
	'propellant': {'choices': ['kerosene', 'hydrogen', 'fusion', 'krypton'], 'byLook': {'painted': 'kerosene', 'roll': 'kerosene', 'insulated': 'hydrogen'}},
	'surface': 'host',
	'makes': {'tank': {'fill': 0.96}},
}

# what the proportions and details were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Saturn S-IVB stage hoisted: painted tank, stiffened skirts, tunnel', 'https://images.nasa.gov/details/6758383'),
	('S-IVB aft end in assembly: aft skirt, dome, thrust structure', 'https://images.nasa.gov/details/6757813'),
	("Shuttle stack on the pad: the external tank's sprayed foam, ribbed intertank, lines", 'https://images.nasa.gov/details/KSC-2009-5437'),
	('A liquid oxygen tank barrel in production: weld lands, bare metal', 'https://images.nasa.gov/details/MAF_20220210_CS3_LoxAftBarrel12'),
	('Delta II first stage erected: painted tank, raceway, skirts', 'https://images.nasa.gov/details/VAFB-20180608-PH_PNC01_0171'),
]

SKIRT = 0.60     # each skirt's length [m] (the 3.0 m tank's; the others: SIZES)
DOME = 0.55      # a dome's depth [m]
# by diameter: (skirt length, dome depth, the scale of the fittings - doors, ports, raceway, lines - and of their
# stations, wall mass [kg/m2]: a pressure wall's gauge goes with the diameter)
SIZES = {3.0: (SKIRT, DOME, 1.0, 15.0), 2.0: (0.46, 0.37, 0.8, 10.0), 1.3: (0.34, 0.24, 0.62, 7.0)}
WALL = 0.025     # skirt and tank wall, to the inner surface [m]
DOOR = 0.028     # an access door's cover stands this proud of the skin (over the stringers) [m]

def sizes ():
	out = []
	for d in (3.0, 2.0, 1.3):
		for mult, word in ((1, 'short'), (2, 'medium'), (4, 'long')):
			L = d * mult
			out.append ({'id': '%02dx%02d' % (round (d * 10), round (L)), 'title': '%.1f m, %s' % (d, word), 'diameter': d, 'length': L})
	return out

WHITE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
FOAM = pl.shared ('kit_foam', (1, 1, 1), 'foam')
FOAM_RIB = pl.shared ('kit_foam', (0.92, 0.88, 0.84), 'foam_ribbed')
FOAM_SKIN = pl.shared ('kit_skin', (0.80, 0.42, 0.16), 'foam_smooth')
SKIRT_WHITE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'skirt_white')
SKIRT_BLACK = pl.shared ('kit_skin', (0.05, 0.05, 0.055), 'skirt_black')
METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PRIMER = pl.shared ('kit_stiffened', (0.62, 0.60, 0.22), 'primer')
DOME_METAL = pl.shared ('kit_metal', (0.92, 0.92, 0.95), 'dome')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')

def stringer_skirt (R, z0, z1, n, k, i0, i1, ramp_hi, h=0.024):
	"""a skirt's skin from side i0 to side i1 of the n-sided round, a hat stringer on each side's middle
	(5 cm crown, sloped walls; its end ramped down at the barrel's end, z1 with ramp_hi, else z0; blunt
	at the ring); mapped for a shared material, k tiles about"""
	bm = pl.new_bm ()
	uvl, chl, _ = pl._layers (bm)
	fr = [0.26, 0.34, 0.66, 0.74, 1.26]
	up = [0.0, 1.0, 1.0, 0.0, 0.0]
	ramp = 0.06
	zs = [(z0, 1.0), (z1 - ramp, 1.0), (z1, 0.0)] if ramp_hi else [(z0, 0.0), (z0 + ramp, 1.0), (z1, 1.0)]
	def pt (i, f, z, lift):
		if f > 1.0: i, f = i + 1, f - 1.0
		a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
		x = R * ((1 - f) * math.cos (a0) + f * math.cos (a1)); y = R * ((1 - f) * math.sin (a0) + f * math.sin (a1))
		am = 2 * math.pi * (i + f) / n
		return (x + lift * math.cos (am), y + lift * math.sin (am), z)
	for i in range (i0, i1):
		rows = [[bm.verts.new (pt (i, f, z, h * u * sc)) for f, u in zip (fr, up)] for z, sc in zs]
		for r in range (2):
			for c in range (4):
				f = bm.faces.new ([rows[r][c], rows[r][c + 1], rows[r + 1][c + 1], rows[r + 1][c]])
				f[chl] = 2
				for loop, (cc, rr) in zip (f.loops, ((c, r), (c + 1, r), (c + 1, r + 1), (c, r + 1))):
					loop[uvl].uv = ((i + fr[cc]) / n * k, zs[rr][0] / pl.T)
	import bmesh
	bmesh.ops.remove_doubles (bm, verts=bm.verts[:], dist=1e-6)
	# (the stringers' blunt ends at the ring)
	bm.normal_update ()
	return bm

def orient_out (bm, centre):
	"""an open shell's faces turned to face away from a point inside it (recalc_face_normals is free to
	choose either side of an open shell, and does not choose the same one every run)"""
	c = pl.Vector (centre)
	bm.normal_update ()
	flip = [f for f in bm.faces if f.normal.dot (f.calc_center_median () - c) < 0]
	if flip:
		import bmesh
		bmesh.ops.reverse_faces (bm, faces=flip)
	bm.normal_update ()
	return bm

def dome_profile (R, z_rim, depth, n=7):
	"""an elliptical dome from its apex (on the axis) to its rim at z_rim; depth < 0: the apex below the rim"""
	return [(R * math.sin (math.pi / 2 * k / n), z_rim - depth * math.cos (math.pi / 2 * k / n)) for k in range (n + 1)]

def build (part, sz, look):
	d, L = sz['diameter'], sz['length']
	SKIRT, DOME, f, wall_kg = SIZES[d]      # (f = 1 for the 3.0 m tank: its numbers are the ones written here)
	DOOR = globals ()['DOOR'] * f
	R, n = d / 2, kd.sides (d)
	k = pl.tiles_about (R)
	foam = look == 'insulated'
	skin, skirt = (FOAM, FOAM_RIB) if foam else (WHITE, SKIRT_WHITE)
	Ri = R - WALL

	# the outer skin, aft to forward: ring, skirt, barrel with weld lands, skirt, ring
	for z, up in ((0.0, True), (L, False)):
		ring, bolts = pl.joint_ring (d, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)
	lip = kd.RING_PROFILE[-1][1]
	# the skirts: external hat stringers, one to a side (real geometry: they show in the outline); the
	# painted look carries its roll pattern on them, black quarters
	for za, zb, black, hi in ((lip, SKIRT - 0.07, (1, 3), True), (L - SKIRT + 0.07, L - lip, (0, 2), False)):
		for q in range (4):
			m = skirt if foam else (SKIRT_BLACK if (q in black and look == 'roll') else SKIRT_WHITE)
			part.add (stringer_skirt (R, za, zb, n, k, q * n // 4, (q + 1) * n // 4, hi, h=0.024 * f), m, 'skirts', smooth=30)
		# (a plain band joins the stringers' ends to the barrel)
	part.add (pl.lathe ([(R, SKIRT - 0.07), (R, SKIRT)], n, tiles=k), skin, 'barrel')
	part.add (pl.lathe ([(R, L - SKIRT), (R, L - SKIRT + 0.07)], n, tiles=k), skin, 'barrel')
	# the barrel: its weld lands are the material's (a seam every 2 m, from the aft joint up)
	nseg = max (1, round ((L - 2 * SKIRT) / 2.0))
	prof = [(R, SKIRT + (L - 2 * SKIRT) * i / nseg) for i in range (nseg + 1)]
	part.add (pl.lathe (prof, n, tiles=k, v0=0.0), skin, 'barrel', smooth=30)

	# inside the skirts: the wall (primer over stringers), the domes
	part.add (pl.lathe ([(Ri, SKIRT), (Ri, 0.025), (R + kd.RING_PROFILE[0][0], 0.025)], n, tiles=k), PRIMER, 'skirt_inside')
	part.add (pl.lathe ([(R + kd.RING_PROFILE[0][0], L - 0.025), (Ri, L - 0.025), (Ri, L - SKIRT)], n, tiles=k), PRIMER, 'skirt_inside')
	dome_mat = FOAM if foam else DOME_METAL
	part.add (pl.lathe (dome_profile (Ri, SKIRT, DOME), n, tiles=k), dome_mat, 'domes')
	part.add (pl.lathe (dome_profile (Ri, L - SKIRT, -DOME)[::-1], n, tiles=k), dome_mat, 'domes')
	# the aft dome's outlet (a flanged sump) and the forward dome's manhole cover, each on its bolt circle
	sump = pl.uv_box (pl.lathe ([(0.0, 0.005), (0.20 * f, 0.005), (0.20 * f, 0.03), (0.16 * f, 0.03), (0.16 * f, SKIRT - DOME + 0.03)], 24))
	part.add (sump, METAL, 'fittings')
	part.add (pl.uv_box (pl.bolts_on_circle (0.18 * f, 8, 0.03, r=0.009, h=0.006, down=False)), METAL, 'fitting_bolts', lod=False)
	cover = pl.uv_box (pl.lathe ([(0.30 * f, L - SKIRT + DOME - 0.045), (0.30 * f, L - SKIRT + DOME + 0.0), (0.0, L - SKIRT + DOME + 0.0)], 24))
	part.add (cover, METAL, 'fittings')
	part.add (pl.uv_box (pl.bolts_on_circle (0.27 * f, 12, L - SKIRT + DOME, r=0.009, h=0.006)), METAL, 'fitting_bolts', lod=False)

	# the cable raceway along +y: a shallow tunnel with ramped ends, strapped every 0.75 m
	z0, z1 = 0.20 * f, L - 0.20 * f
	rw, rh = 0.11 * f, 0.065 * f
	rp_ = 0.12 * f      # (the ramps' length)
	def tunnel (za, zb, hw, hh):
		a = math.asin (hw / R)
		pts = [(R * math.sin (-a) , R * math.cos (a) - 0.004), (R * math.sin (a), R * math.cos (a) - 0.004), (hw * 0.8, R + hh), (-hw * 0.8, R + hh)]
		b = pl.prism ([(x, y) for x, y in pts], zb - za)
		return pl.move (b, (0, 0, za))
	race = tunnel (z0 + rp_, z1 - rp_, rw, rh)
	for za, zb, zt in ((z0, z0 + rp_, z0 + rp_), (z1, z1 - rp_, z1 - rp_)):
		# (a ramp: the tunnel's end section drawn in to the skin)
		a = math.asin (rw / R)
		tip = [(-rw * 0.8, R * math.cos (a) - 0.004, za), (rw * 0.8, R * math.cos (a) - 0.004, za)]
		end = [(-rw, R * math.cos (a) - 0.004, zb), (rw, R * math.cos (a) - 0.004, zb), (rw * 0.8, R + rh, zb), (-rw * 0.8, R + rh, zb)]
		b = pl.new_bm ()
		vt = [b.verts.new (p) for p in tip]; ve = [b.verts.new (p) for p in end]
		b.faces.new ([vt[0], vt[1], ve[2], ve[3]]); b.faces.new ([vt[0], ve[3], ve[0]]); b.faces.new ([vt[1], ve[1], ve[2]])
		orient_out (b, (0.0, 0.0, (za + zb) / 2))
		race = pl.join (race, b)
	part.add (pl.uv_box (race), FOAM_SKIN if foam else WHITE, 'raceway', smooth=20)
	straps = []
	zs = z0 + 0.5 * f
	while zs < z1 - 0.3 * f:
		straps.append (pl.move (pl.box (2 * rw + 0.05, 0.012, 0.04, (0, R + rh + 0.004, 0)), (0, 0, zs)))
		for sx in (-1, 1): straps.append (pl.move (pl.box (0.012, rh + 0.02, 0.04, (sx * (rw + 0.02), R + rh / 2 - 0.012, 0)), (0, 0, zs)))
		zs += 0.75 * f
	part.add (pl.uv_box (pl.join (*straps)), METAL, 'straps', detail=True, lod=False)

	# the pressurisation line on standoffs, from the forward skirt to the aft one (azimuth 250 deg)
	az = math.radians (250.0)
	ca, sa = math.cos (az), math.sin (az)
	def at (r, z): return (r * ca, r * sa, z)
	rl, off = 0.032 * f, 0.075 * f
	zl = 0.34 * f
	line = pl.tube ([at (R - 0.01, L - zl), at (R + off, L - zl), at (R + off, zl), at (R - 0.01, zl)], rl, n=10, bend=0.09 * f)
	clamps = []
	zc = 0.9 * f
	while zc < L - 0.6 * f:
		clamps.append (pl.rod (at (R - 0.005, zc), at (R + off - rl * 0.5, zc), 0.012, n=5, caps=False))
		clamps.append (pl.along (pl.lathe ([(rl, 0), (rl + 0.006, 0), (rl + 0.006, 0.03), (rl, 0.03)], 10), at (R + off, zc - 0.015), at (R + off, zc + 0.015)))
		zc += 1.2 * f
	for zf in (L - zl, zl):
		clamps.append (pl.along (pl.lathe ([(0.07 * f, 0), (0.07 * f, 0.012), (0.045 * f, 0.012), (0.045 * f, 0.03)], 12, caps=(False, False)), at (R - 0.002, zf), at (R + 0.1, zf)))
	part.add (pl.uv_box (line), METAL, 'lines', detail=True)
	part.add (pl.uv_box (pl.join (*clamps)), METAL, 'line_clamps', detail=True, lod=False)

	# fill and drain (aft) and vent (forward) fittings at azimuth 180: a flanged port with a cap; an access door on each skirt
	def port (zp, rp, azd):
		b = pl.uv_box (pl.lathe ([(rp * 1.5, 0.0), (rp * 1.5, 0.012), (rp, 0.012), (rp, 0.05), (rp * 0.6, 0.06), (0.0, 0.06)], 12))
		bl = pl.bolts_on_circle (rp * 1.27, 6, 0.012, r=0.007, h=0.005)
		b = pl.join (b, pl.uv_box (bl))
		a = math.radians (azd)
		return pl.along (b, (math.cos (a) * (R - 0.004), math.sin (a) * (R - 0.004), zp), (math.cos (a) * (R + 1), math.sin (a) * (R + 1), zp))
	# (a barrel under a metre long: the vent beside the fill port, not above it)
	vaz = 180.0 if L - 2 * SKIRT >= 1.0 else 195.0
	part.add (pl.join (port (SKIRT + 0.45 * f, 0.07 * f, 180.0), port (SKIRT + 0.45 * f, 0.05 * f, 168.0), port (L - SKIRT - 0.40 * f, 0.06 * f, vaz)), METAL, 'ports', detail=True)
	def door (zc, azd, w, hgt):
		"""a bolted cover plate following the skin"""
		m = 6
		a0 = math.radians (azd) - w / (2 * R)
		pts_lo, pts_hi = [], []
		b = pl.new_bm ()
		uvl, chl, _ = pl._layers (b)
		rows = []
		for zz in (zc - hgt / 2, zc + hgt / 2):
			rows.append ([b.verts.new (((R + DOOR) * math.cos (a0 + w / R * i / m), (R + DOOR) * math.sin (a0 + w / R * i / m), zz)) for i in range (m + 1)])
		for i in range (m):
			f = b.faces.new ([rows[0][i], rows[0][i + 1], rows[1][i + 1], rows[1][i]])
			f[chl] = 2
			for loop, (u, v) in zip (f.loops, ((i, 0), (i + 1, 0), (i + 1, 1), (i, 1))): loop[uvl].uv = (0.1 + u * w / m / pl.T, 0.1 + v * hgt / pl.T)
		# its edge: a rim down to the skin (each face wound by hand: the same bytes every build)
		per = rows[0] + rows[1][::-1]
		low = [b.verts.new ((v.co.x * (R - 0.002) / math.hypot (v.co.x, v.co.y), v.co.y * (R - 0.002) / math.hypot (v.co.x, v.co.y), v.co.z)) for v in per]
		for q in range (len (per)):
			q1 = (q + 1) % len (per)
			b.faces.new ([per[q1], per[q], low[q], low[q1]])
		b.normal_update ()
		bl = []
		for i in range (0, m + 1, 2):
			for zz in (zc - hgt / 2 + 0.025, zc + hgt / 2 - 0.025):
				a = a0 + (0.025 + (w - 0.05) * i / m) / R
				bl.append (pl.along (pl.bolt (0.007, 0.005), ((R + DOOR) * math.cos (a), (R + DOOR) * math.sin (a), zz), ((R + 1) * math.cos (a), (R + 1) * math.sin (a), zz)))
		return b, pl.uv_box (pl.join (*bl))
	for zc, azd in ((0.33 * f, 135.0), (L - 0.33 * f, 315.0)):
		dr, bl = door (zc, azd, 0.50 * f, 0.34 * f)
		part.add (dr, METAL if not foam else FOAM_SKIN, 'doors', smooth=30)
		part.add (bl, METAL, 'door_bolts', lod=False)

	# on the skirts: an umbilical plate with two connectors (forward, azimuth 180), two blister fairings
	# over fittings (aft), a blade antenna
	def on_skin (b, azd, z, r=None):
		"""a shape built about the origin with +z outwards and +y up the tank, set on the skin"""
		pl.transform (b, pl.Matrix (((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))))   # (x, y, z) -> (z, x, y): out along +x
		pl.move (b, ((r or R), 0, z))
		return pl.rot (b, 'z', azd)
	umb = pl.join (pl.box (0.34 * f, 0.24 * f, 0.07 * f, (0, 0, 0.035 * f), bevel=0.01 * f),
		pl.along (pl.lathe ([(0.045 * f, 0), (0.045 * f, 0.05 * f), (0.03 * f, 0.05 * f), (0.03 * f, 0.065 * f), (0, 0.065 * f)], 12), (-0.08 * f, 0, 0.07 * f), (-0.08 * f, 0, 1)),
		pl.along (pl.lathe ([(0.045 * f, 0), (0.045 * f, 0.05 * f), (0.03 * f, 0.05 * f), (0.03 * f, 0.065 * f), (0, 0.065 * f)], 12), (0.08 * f, 0, 0.07 * f), (0.08 * f, 0, 1)))
	part.add (pl.uv_box (on_skin (umb, 180.0, L - 0.30 * f)), METAL, 'fairings', smooth=30, detail=True)
	def blister (length, width, height):
		"""a half teardrop fairing lying on the skin, its long axis up the tank"""
		b = pl.new_bm ()
		rings = []
		for i in range (7):
			t = i / 6.0
			y = (t - 0.4) * length
			sc = math.sin (math.pi * min (1.0, t / 0.4) / 2) if t < 0.4 else math.cos (math.pi * (t - 0.4) / 1.2) ** 0.8
			sc = max (sc, 0.02)
			rings.append ([b.verts.new ((width / 2 * sc * math.cos (math.pi * j / 6), y, -0.01 + (height + 0.01) * sc * math.sin (math.pi * j / 6))) for j in range (7)])
		for i in range (6):
			for j in range (6): b.faces.new ([rings[i][j], rings[i][j + 1], rings[i + 1][j + 1], rings[i + 1][j]])
		orient_out (b, (0.0, 0.0, -0.3))
		return b
	fair = SKIRT_WHITE if not foam else FOAM_SKIN
	for azd in (60.0, 240.0):
		part.add (pl.uv_box (on_skin (blister (0.75 * f, 0.26 * f, 0.13 * f), azd, 0.36 * f, R + 0.02)), fair, 'fairing_blisters', smooth=50, detail=True)
	blade = pl.prism ([(-0.10 * f, 0.0), (0.10 * f, 0.0), (0.03 * f, 0.16 * f), (-0.07 * f, 0.16 * f)], 0.012)
	pl.transform (blade, pl.Matrix (((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))))    # (the outline's y out of the skin)
	blade = pl.rot (pl.move (pl.transform (blade, pl.Matrix (((0, 1, 0, 0), (0, 0, 1, 0), (1, 0, 0, 0), (0, 0, 0, 1)))), (R + 0.02, 0, L - 0.33 * f)), 'z', 100.0)
	part.add (pl.uv_box (blade), DARK, 'antenna', detail=True, smooth=20)

	# markings: a flag, stencils at the fittings; the roll pattern look: black quarters on the skirts, roll marks
	ztop = L - SKIRT - 0.95
	flag_r = R + 0.004 + (0.0 if True else 0)
	# (no flag: a ship's own choice later)
	part.add (pl.decal_cyl ('txt_vent', R, L - SKIRT - 0.62 * f, 0.07 * f, vaz, lift=0.004), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_fill', R, SKIRT + 0.60 * f, 0.06 * f, 181.0, lift=0.004), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_drain', R, SKIRT + 0.585 * f, 0.055 * f, 167.0, lift=0.004), pl.DECAL, 'decals')
	if not foam:
		for azd in ((45.0, 225.0) if look == 'roll' else ()):
			part.add (pl.decal_cyl ('checker', R, L - SKIRT - 0.42 * f, 0.24 * f, azd, lift=0.004), pl.DECAL, 'decals')
		part.add (pl.decal_cyl ('txt_nostep', R, L - 0.40 * f, 0.06 * f, 20.0, lift=0.004), pl.DECAL, 'decals')

	# nodes, collision shapes, the propellant volume
	part.node ('fwd', 'stack', (0, 0, L), (0, 0, 1), d, up=(0, 1, 0))
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), d, up=(0, 1, 0))
	part.hull_lathe ([(R + 0.004, 0.0), (R + 0.004, L)], 24)
	part.hull ([(x, y, z) for x in (-rw, rw) for y in (R - 0.05, R + rh) for z in (z0 + 0.1 * f, z1 - 0.1 * f)])
	vol = dome_profile (Ri, SKIRT, DOME) + dome_profile (Ri, L - SKIRT, -DOME)[::-1]
	part.volume ('tank', pl.lathe (vol, 32))

	# the numbers: mass = wall area x the wall's mass (15 kg/m2 at 3.0 m, 10 at 2.0 m, 7 at 1.3 m; 2.5 more with
	# foam) + 4 % fittings
	area = 2 * math.pi * R * L + 2 * 1.15 * math.pi * R * R
	rate = wall_kg + (2.5 if foam else 0.0)
	mass = round (area * rate * 1.04 / 10.0) * 10.0
	return {
		'mass': mass, 'massRule': 'wall area %.1f m2 x %s kg/m2 + 4 %% fittings' % (area, ('%g (foam)' % rate) if foam else '%g' % rate),
		'cg': [0, 0, pl.rnd (L / 2)], 'inertia': 'auto',
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 6},
	}
